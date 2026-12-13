#include "luzlink/connect.h"

#include <algorithm>

#include "luzlink/nat.h"
#include "luzlink/udp.h"

namespace luzlink {

void Connector::reset(Role role, const Fingerprint& fp, uint16_t port, uint32_t now) {
    *this = Connector{};
    role_ = role;
    fp_ = fp;
    port_ = port;
    since_ = now;
    mapped_ = true;  // unless the caller asks the router (expectMapping)
}

void Connector::startHost(const Fingerprint& fp, uint16_t port, uint32_t now) { reset(Role::Host, fp, port, now); }
void Connector::startGuest(const Fingerprint& fp, uint16_t port, uint32_t now) { reset(Role::Guest, fp, port, now); }
void Connector::stop() { reset(Role::Off, Fingerprint{}, 0, 0); }

void Connector::askStun(Stun& s, uint32_t now) {
    crypto::random(s.id.data(), s.id.size());
    s.sentAt = now;
    s.tries++;
    out_.push_back({s.server, nat::stunRequest(s.id)});
    info_.stunSent++;
}

void Connector::setStunServers(std::vector<Addr> servers, uint32_t now) {
    stun_.clear();
    if (role_ == Role::Off) return;
    for (const Addr a : servers) {
        if (!a || stun_.size() >= 3) continue;
        stun_.push_back({a});
        askStun(stun_.back(), now);
    }
    info_.stunAsked = !stun_.empty();
}

void Connector::setMapping(uint32_t externalIp, uint16_t externalPort) {
    extIp_ = externalIp;
    extPort_ = externalPort;
    mapped_ = true;
}

void Connector::setRelay(Addr relay) {
    relay_ = relay;
    relayTried_ = false;
}

void Connector::setBeacon(const Beacon& b, std::vector<uint32_t> broadcasts, uint16_t beaconPort) {
    beacon_ = b;
    broadcasts_ = std::move(broadcasts);
    beaconPort_ = beaconPort;
}

bool Connector::onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now, Link& link) {
    if (!data || n == 0) return false;
    if (nat::isStun(data, n)) {
        for (Stun& s : stun_) {
            Addr seen = 0;
            if (from != s.server || !nat::stunResponse(data, n, s.id, seen)) continue;
            info_.stunAnswered++;
            // The first server's view stands; a second one that disagrees changes nothing (a symmetric NAT).
            if (!stunMapped_ || s.server == stun_.front().server) stunMapped_ = seen;
            stunAt_ = now;
            s.tries = 0;
            crypto::random(s.id.data(), s.id.size());  // a copy of this answer no longer counts
        }
        return true;  // never the link's, whether it was ours or not
    }
    switch (static_cast<Packet>(data[0])) {
    case Packet::Punch: {
        Punch p;
        if (decodePunch(data, n, p) && role_ == Role::Guest && !isZero(fp_) &&
            std::equal(p.tag.begin(), p.tag.end(), fp_.begin())) {
            info_.punchesIn++;
            link.addCandidate(from, kindOfAddr(from), now);
        }
        return true;
    }
    case Packet::RelayHello: {
        RelayHello h;
        if (relay_ && from == relay_ && decodeRelayHello(data, n, h) && h.role == RelayHello::Joined &&
            h.room == relayRoom(fp_)) {
            info_.relaySeen = true;
            info_.relayPaired = h.paired;
        }
        return true;
    }
    case Packet::Beacon: return true;
    default: return false;
    }
}

void Connector::tick(uint32_t now, bool connected) {
    if (role_ == Role::Off) return;
    if (connected) {  // the two found each other: nothing more to announce or to punch
        punchTo_.clear();
        return;
    }
    for (Stun& s : stun_) {
        const bool answered = stunMapped_ && now - stunAt_ < kStunRefreshMs;
        if (answered) continue;
        // Asked again quickly at first, then every 20 s (a silent server, or keeping the mapping warm).
        const uint32_t wait = s.tries < 4 ? kStunRetryMs : kStunRefreshMs;
        if (now - s.sentAt >= wait) askStun(s, now);
    }
    if (relay_ && !isZero(fp_) && (!relayTried_ || now - relayAt_ >= kRelayEveryMs)) {
        relayTried_ = true;
        relayAt_ = now;
        RelayHello h;
        h.role = role_ == Role::Host ? RelayHello::Host : RelayHello::Guest;
        h.room = relayRoom(fp_);
        out_.push_back({relay_, encodeRelayHello(h)});
    }
    if (role_ == Role::Host && beaconPort_ && !broadcasts_.empty() &&
        (!beaconTried_ || now - beaconAt_ >= kBeaconEveryMs)) {
        beaconTried_ = true;
        beaconAt_ = now;
        const std::vector<uint8_t> pkt = encodeBeacon(beacon_);
        for (const uint32_t ip : broadcasts_) out_.push_back({makeAddr(ip, beaconPort_), pkt});
        info_.beaconsSent++;
    }
    if (punching(now) && now - punchAt_ >= kPunchEveryMs) {
        punchAt_ = now;
        Punch p;
        std::copy_n(fp_.begin(), p.tag.size(), p.tag.begin());
        crypto::random(reinterpret_cast<uint8_t*>(&p.nonce), sizeof(p.nonce));
        const std::vector<uint8_t> pkt = encodePunch(p);
        for (const Addr a : punchTo_) out_.push_back({a, pkt});
        info_.punchesSent++;
    }
}

bool Connector::stunSettled(uint32_t now) const {
    return stun_.empty() || stunMapped_ != 0 || now - since_ >= kCollectMs;
}

// The public ways in: the router's mapping and what STUN saw (one entry when they agree), and IPv4 only here (IPv6
// is in local_).
std::vector<CodeAddr> Connector::publicAddrs() const {
    std::vector<CodeAddr> out;
    CodeAddr seen;
    const bool haveSeen = stunMapped_ && codeAddrOf(stunMapped_, PathKind::Direct, seen);
    if (extPort_) {
        const uint32_t ip = extIp_ && !isPrivateV4(extIp_) && !isSharedV4(extIp_) ? extIp_
                            : haveSeen && seen.kind != PathKind::Ipv6         ? seen.ip
                                                                              : 0;
        if (ip) out.push_back({PathKind::Upnp, ip, extPort_, {}});
    }
    if (haveSeen && std::none_of(out.begin(), out.end(),
                                 [&](const CodeAddr& a) { return a.ip == seen.ip && a.port == seen.port; }))
        out.push_back(seen);
    return out;
}

std::string Connector::inviteCode(uint32_t now) const {
    if (role_ != Role::Host || !port_) return {};
    if (now - since_ < kCollectMs && !(stunSettled(now) && mapped_)) return {};
    Invite in;
    in.fp = fp_;
    in.port = port_;
    for (const CodeAddr& a : local_)
        if (a.kind == PathKind::Lan) in.addrs.push_back(a);
    for (const CodeAddr& a : publicAddrs()) in.addrs.push_back(a);
    for (const CodeAddr& a : local_)
        if (a.kind != PathKind::Lan) in.addrs.push_back(a);
    if (relay_) {
        CodeAddr r;
        if (codeAddrOf(relay_, PathKind::Relay, r) && r.kind == PathKind::Relay) in.addrs.push_back(r);
    }
    if (in.addrs.size() > kMaxCodeCandidates) in.addrs.resize(kMaxCodeCandidates);
    return encodeInvite(in);
}

bool Connector::punch(const ReturnCode& code, uint32_t now) {
    if (role_ != Role::Host || !std::equal(code.tag.begin(), code.tag.end(), fp_.begin())) return false;
    punchTo_.clear();
    for (const Candidate& c : candidatesOf(code.addrs))
        if (c.kind != PathKind::Relay) punchTo_.push_back(c.addr);
    punchSince_ = now;
    punchAt_ = now - kPunchEveryMs;
    return !punchTo_.empty();
}

std::string Connector::returnCode(uint32_t now) const {
    if (role_ != Role::Guest || isZero(fp_) || !port_ || now - since_ < kReturnAfterMs || !stunSettled(now)) return {};
    ReturnCode r;
    std::copy_n(fp_.begin(), r.tag.size(), r.tag.begin());
    r.port = port_;
    for (const CodeAddr& a : publicAddrs()) r.addrs.push_back(a);
    for (const CodeAddr& a : local_) r.addrs.push_back(a);
    if (r.addrs.size() > kMaxCodeCandidates) r.addrs.resize(kMaxCodeCandidates);
    return encodeReturn(r);
}

Connector::Info Connector::info() const {
    Info i = info_;
    i.stunMapped = stunMapped_;
    i.relay = relay_ != 0;
    return i;
}

std::vector<CodeAddr> localCodeAddrs(uint16_t port, bool ipv6) {
    std::vector<CodeAddr> out;
    for (const LocalAddress& a : localAddresses()) {
        uint32_t ip = 0;
        if (!nat::parseIpv4(a.ip, ip)) continue;
        const PathKind kind = a.kind == "LAN" ? PathKind::Lan : PathKind::Vpn;
        out.push_back({kind, ip, port, {}});
    }
    // At most three of them: the public ways must fit into the code too.
    std::stable_sort(out.begin(), out.end(),
                     [](const CodeAddr& a, const CodeAddr& b) { return a.kind == PathKind::Lan && b.kind != PathKind::Lan; });
    if (out.size() > 3) out.resize(3);
    if (!ipv6) return out;
    size_t added = 0;
    for (const auto& ip : globalIpv6()) {
        CodeAddr a;
        a.kind = PathKind::Ipv6;
        a.port = port;
        a.ip6 = ip;
        out.push_back(a);
        if (++added == 2) break;
    }
    return out;
}

bool LanDirectory::onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now, const Fingerprint& mine) {
    Beacon b;
    if (isAddr6(from) || !decodeBeacon(data, n, b)) return false;
    if (!isZero(mine) && b.fp == mine) return true;
    const Addr game = makeAddr(addrIp(from), b.port);
    for (Entry& e : list_)
        if (e.beacon.fp == b.fp) {
            e = {b, game, now};
            return true;
        }
    if (list_.size() < kMax) list_.push_back({b, game, now});
    return true;
}

void LanDirectory::expire(uint32_t now) {
    std::erase_if(list_, [now](const Entry& e) { return now - e.seen > kForgetMs; });
}

}  // namespace luzlink
