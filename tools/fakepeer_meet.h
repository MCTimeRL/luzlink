// fakepeer's side of S1.10 (--scenario invite, docs/verbinden.md): invite and return codes, STUN, the relay, hole
// punching, the LAN beacon and the router's port, used the way the plugin's meeting.cpp uses them.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "luzlink/connect.h"
#include "luzlink/crypto.h"
#include "luzlink/portmap.h"
#include "luzlink/room.h"
#include "luzlink/friendnet.h"
#include "luzlink/udp.h"

namespace fakepeer {

struct MeetOptions {
    std::string code;        // guest: the host's invite code
    std::string only;        // guest: take only these ways of the code: lan|direct|upnp|relay|none
    bool wrongKey = false;   // guest: expect another key than the code names (the host must be refused)
    std::string stun;        // "host:port"; empty: none asked
    std::string relay;       // host: "host:port" of tools/relay.py
    std::string returnFile;  // host: the guest's return code appears in this file
    std::string beaconTo;    // host: "ip:port" the LAN beacon goes to
    std::string natpmp;      // host: the router speaking NAT-PMP, "ip:port"
    std::string ssdp;        // host: where the UPnP search goes, "ip:port"
    uint16_t find = 0;       // guest: wait for a beacon on this port and join that host
    std::string room;        // S1.11: the six-digit room code (host with --listen, else looked for)
    std::string dht;         // S1.11: "ip:port" of the DHT node to start at (tools/test-room.py's)
    std::string friendSecret;  // S1.11b: 64 hex digits shared with the other fakepeer; the host (--listen) shows
                               // itself hosting, the other asks for its invite code and joins
};

class Meet {
public:
    ~Meet() {
        if (worker_.joinable()) worker_.join();
    }

    // Guest with --find: waits for a host's beacon; its address, or 0.
    static luzlink::Addr find(uint16_t port, uint32_t waitMs) {
        luzlink::Udp sock;
        if (!sock.open(port, luzlink::Udp::Shared)) return 0;
        std::printf("listening for hosts on port %u\n", unsigned(port));
        luzlink::LanDirectory dir;
        for (const ULONGLONG until = GetTickCount64() + waitMs; GetTickCount64() < until;) {
            luzlink::Addr from = 0;
            std::vector<uint8_t> pkt;
            while (sock.receive(from, pkt))
                dir.onPacket(from, pkt.data(), pkt.size(), static_cast<uint32_t>(GetTickCount64()), luzlink::Fingerprint{});
            if (!dir.entries().empty()) {
                const auto& e = dir.entries().front();
                std::printf("found host %s at %s\n", e.beacon.name.c_str(), luzlink::addrText(e.game).c_str());
                return e.game;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        std::printf("no host announced itself\n");
        return 0;
    }

    bool startHost(const MeetOptions& o, luzlink::Link& link, const luzlink::PeerInfo& me, uint16_t port, uint32_t now) {
        using namespace luzlink;
        o_ = o;
        auto key = std::make_shared<crypto::KeyPair>();
        if (!key->generate()) return false;
        link.setIdentity(key);
        link.start(Link::Role::Host, Addr{0}, me, now);
        const Fingerprint fp = fingerprintOf(key->publicKey().data(), crypto::kPublicKeySize);
        conn_.startHost(fp, port, now);
        conn_.setLocal(localCodeAddrs(port, false));
        stun(now);
        if (!o.relay.empty()) {
            relay_ = resolveTarget(o.relay, 27400);
            if (!relay_) return false;
            conn_.setRelay(relay_);
        }
        if (!o.beaconTo.empty()) {
            const Addr to = resolveTarget(o.beaconTo, kBeaconPort);
            if (!to) return false;
            Beacon b;
            b.protocol = kProtocol;
            b.version = me.version;
            b.build = me.build;
            b.port = port;
            b.fp = fp;
            b.model = me.model;
            b.name = me.name;
            conn_.setBeacon(b, {addrIp(to)}, addrPort(to));
        }
        if (!o.room.empty() && !startRoom(true, port, now)) return false;
        if (!o.friendSecret.empty() && !startFriends(true, now)) return false;
        if (!o.natpmp.empty() || !o.ssdp.empty()) {
            PortMapOptions m;
            m.timeoutMs = 1500;
            m.natpmp = !o.natpmp.empty();
            m.upnp = !o.ssdp.empty();
            if (m.natpmp) {
                const Addr a = resolveTarget(o.natpmp, 5351);
                if (!a) return false;
                m.gateways = {addrIp(a)};
                m.natpmpPort = addrPort(a);
            }
            if (m.upnp && !(m.ssdp = resolveTarget(o.ssdp, 1900))) return false;
            conn_.expectMapping();
            worker_ = std::thread([this, m, port] {
                mapping_ = mapPort(m, port, kMappingLeaseSec, nullptr);
                mapDone_ = true;
            });
        }
        return true;
    }

    bool startGuest(const MeetOptions& o, luzlink::Link& link, const luzlink::PeerInfo& me, uint16_t port, uint32_t now) {
        using namespace luzlink;
        o_ = o;
        if (!o.room.empty() || !o.friendSecret.empty()) {  // S1.11: nobody to call until the room/friend answers
            me_ = me;
            link.start(Link::Role::Guest, std::vector<Candidate>{}, me, now, nullptr);
            if (!o.friendSecret.empty()) return startFriends(false, now) && (o.room.empty() || startRoom(false, port, now));
            return startRoom(false, port, now);
        }
        Invite inv;
        if (!decodeInvite(o.code, inv)) {
            std::printf("that is not an invite code\n");
            return false;
        }
        std::vector<Candidate> ways;
        for (const Candidate& c : candidatesOf(inv.addrs)) {
            const bool take = o.only.empty() || (o.only == "lan" && c.kind == PathKind::Lan) ||
                              (o.only == "direct" && c.kind == PathKind::Direct) ||
                              (o.only == "upnp" && c.kind == PathKind::Upnp) || (o.only == "relay" && c.kind == PathKind::Relay);
            if (take) ways.push_back(c);
            if (take && c.kind == PathKind::Relay) conn_relay_ = c.addr;
        }
        // --only none: nowhere to call (the discard port), only the host's punch can open a way.
        if (ways.empty()) ways.push_back({makeAddr(0x7F000001u, 9), PathKind::Direct, 0});
        Fingerprint fp = inv.fp;
        if (o.wrongKey) fp[0] ^= 1;
        link.start(Link::Role::Guest, ways, me, now, &fp);
        conn_.startGuest(inv.fp, port, now);
        conn_.setLocal(localCodeAddrs(port, false));
        stun(now);
        if (conn_relay_) conn_.setRelay(conn_relay_);
        return true;
    }

    bool onPacket(luzlink::Addr from, const uint8_t* data, size_t n, uint32_t now, luzlink::Link& link) {
        if (room_.role() != luzlink::RoomFinder::Role::Off && room_.onPacket(from, data, n, now)) return true;
        return conn_.onPacket(from, data, n, now, link);
    }

    // Once a loop, before link.tick.
    void tick(luzlink::Link& link, luzlink::Udp& udp, uint32_t now) {
        using namespace luzlink;
        tickRoom(link, udp, now);
        tickFriends(link, udp, now);
        if (conn_.role() == Connector::Role::Off) return;
        const bool hosting = conn_.role() == Connector::Role::Host;
        if (mapDone_ && !mapTaken_) {
            worker_.join();
            mapTaken_ = true;
            std::printf("router: %s\n", mapping_.note.c_str());
            if (mapping_.ok()) conn_.setMapping(mapping_.externalIp, mapping_.externalPort);
            else conn_.mappingDone();
        }
        if (hosting) link.setHostPaths(relay_, mapTaken_ && mapping_.ok());
        conn_.tick(now, link.state() == Link::State::Connected);
        for (const Link::Out& o : conn_.outbox()) udp.send(o.to, o.data);
        conn_.outbox().clear();

        if (hosting && !printedInvite_) {
            const std::string code = conn_.inviteCode(now);
            if (!code.empty()) printedInvite_ = true, std::printf("invite code %s\n", code.c_str());
        }
        if (!hosting && !printedReturn_ && link.state() == Link::State::Waiting) {
            const std::string code = conn_.returnCode(now);
            if (!code.empty()) printedReturn_ = true, std::printf("return code %s\n", code.c_str());
        }
        if (hosting && !o_.returnFile.empty() && !punched_ && now - readAt_ >= 200) {
            readAt_ = now;
            char buf[512] = {};
            FILE* f = nullptr;
            if (fopen_s(&f, o_.returnFile.c_str(), "rb") == 0 && f) {
                const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
                std::fclose(f);
                ReturnCode r;
                if (n && decodeReturn(codeIn(std::string(buf, n)), r)) {
                    punched_ = conn_.punch(r, now);
                    std::printf(punched_ ? "punching towards the guest\n" : "that return code is for another session\n");
                }
            }
        }
        if (!connected_ && link.state() == Link::State::Connected) {
            connected_ = true;
            std::printf("connected via %s%s\n", pathName(link.path(), false), link.verified() ? ", key verified" : "");
        }
        if (!wrong_ && link.wrongKey()) wrong_ = true, std::printf("wrong key: that host is not the one the code names\n");
    }

    // At the end: the router's port is taken back.
    void finish() {
        if (worker_.joinable()) worker_.join();
        if (!mapping_.ok()) return;
        std::printf(luzlink::unmapPort(mapping_, 1500) ? "router: mapping released\n" : "router: release failed\n");
        mapping_ = luzlink::PortMapping{};
    }

private:
    // S1.11: the room under --room, found through the DHT node --dht.
    bool startRoom(bool host, uint16_t port, uint32_t now) {
        using namespace luzlink;
        const std::string digits = roomCodeIn(o_.room);
        if (digits.empty()) {
            std::printf("a room code has six digits\n");
            return false;
        }
        const RoomKey key = roomKeyOfCode(digits);
        if (host) room_.startHost(key, port, now);
        else room_.startGuest(key, port, now);
        if (!host) {  // a game on this PC hosting the room answers on its game port (27315 and the nine after it)
            std::vector<Addr> local;
            for (uint16_t p = kDefaultPort; p < kDefaultPort + 10; p++)
                if (p != port) local.push_back(makeAddr(0x7F000001u, p));
            room_.setLanTargets(std::move(local));
        }
        if (!o_.dht.empty()) {
            const Addr a = resolveTarget(o_.dht, 6881);
            if (!a) return false;
            room_.setBootstrap({a}, now);
        }
        std::printf(host ? "room %s open\n" : "looking for room %s\n", roomCodeText(digits).c_str());
        return true;
    }

    // S1.11b: two fakepeers as friends: ids 1 (the host) and 2, the secret from --friend-secret.
    bool startFriends(bool host, uint32_t now) {
        using namespace luzlink;
        const std::string& hex = o_.friendSecret;
        if (hex.size() != 64) {
            std::printf("--friend-secret takes 64 hex digits\n");
            return false;
        }
        Friend f;
        for (size_t i = 0; i < 32; i++) f.secret[i] = static_cast<uint8_t>(std::stoul(hex.substr(i * 2, 2), nullptr, 16));
        PlayerId me{};
        me[15] = host ? 1 : 2;
        f.id[15] = host ? 2 : 1;
        friendId_ = f.id;
        friendRoomKey_ = roomKeyOfSecret(f.secret.data(), f.secret.size());
        if (!friendUdp_.open(0)) return false;
        friends_.setFriends(me, {f}, now);
        friends_.setPort(friendUdp_.port());
        if (!o_.dht.empty()) {
            const Addr a = resolveTarget(o_.dht, 6881);
            if (!a) return false;
            friends_.setBootstrap({a});
        }
        friendsOn_ = true;
        std::printf("friends: online on port %u\n", unsigned(friendUdp_.port()));
        return true;
    }

    void tickFriends(luzlink::Link& link, luzlink::Udp& udp, uint32_t now) {
        using namespace luzlink;
        if (!friendsOn_) return;
        const bool hosting = conn_.role() == Connector::Role::Host;
        const bool connected = link.state() == Link::State::Connected;
        friends_.setSelf(connected ? FriendStatus::Playing : hosting ? FriendStatus::Hosting
                                                                     : friendJoined_ ? FriendStatus::Joining : FriendStatus::Online,
                         udp.port(), now);
        if (hosting) friends_.setInvite(conn_.inviteCode(now));
        Addr from = 0;
        std::vector<uint8_t> pkt;
        while (friendUdp_.receive(from, pkt)) friends_.onPacket(from, pkt.data(), pkt.size(), now);
        friends_.tick(now);
        for (const Link::Out& o : friends_.outbox()) friendUdp_.send(o.to, o.data);
        friends_.outbox().clear();
        for (const FriendNet::Event& e : friends_.takeEvents()) {
            using Kind = FriendNet::Event::Kind;
            if (e.kind == Kind::CameOnline || e.kind == Kind::Changed)
                std::printf("friend: %s\n", friendStatusName(e.status, false));
            else if (e.kind == Kind::WentOffline)
                std::printf("friend: offline\n");
            else if (e.kind == Kind::JoinAsked) {
                std::printf("friend: asked for the invite code\n");
                for (const Addr a : e.gameAddrs) udp.send(a, encodeRoomKnock(friendRoomKey_));
            } else if (e.kind == Kind::JoinCode && !friendJoined_) {
                friendJoined_ = true;
                Invite inv;
                if (!decodeInvite(e.code, inv)) {
                    std::printf("friend: damaged invite code\n");
                    continue;
                }
                std::vector<Candidate> ways;
                for (const Candidate& c : candidatesOf(inv.addrs))
                    if (!isAddr6(c.addr)) ways.push_back(c);
                std::printf("friend: invite code received\n");
                link.start(Link::Role::Guest, ways, me_, now, &inv.fp);
                conn_.startGuest(inv.fp, udp.port(), now);
            }
        }
        // The guest: once the friend hosts, ask for the code (again after a while if it did not come).
        if (!hosting && !friendJoined_ && friends_.statusOf(friendId_) == FriendStatus::Hosting &&
            (!askedAt_ || now - askedAt_ >= FriendNet::kAskForMs)) {
            askedAt_ = now;
            if (friends_.askJoin(friendId_, udp.port(), {}, now)) std::printf("friend: asking for the invite code\n");
        }
    }

    void tickRoom(luzlink::Link& link, luzlink::Udp& udp, uint32_t now) {
        using namespace luzlink;
        if (room_.role() == RoomFinder::Role::Off) return;
        if (room_.role() == RoomFinder::Role::Host) room_.setInvite(conn_.inviteCode(now));
        room_.tick(now, link.state() == Link::State::Connected);
        for (const Link::Out& o : room_.outbox()) udp.send(o.to, o.data);
        room_.outbox().clear();
        if (room_.role() != RoomFinder::Role::Guest || roomJoined_ || !room_.found()) return;
        roomJoined_ = true;
        Invite inv;
        if (!decodeInvite(room_.foundInvite(), inv)) {
            std::printf("the room answered with a damaged code\n");
            return;
        }
        std::vector<Candidate> ways{{room_.foundFrom(), kindOfAddr(room_.foundFrom()), 0}};
        for (const Candidate& c : candidatesOf(inv.addrs))
            if (c.addr != room_.foundFrom() && !isAddr6(c.addr)) ways.push_back(c);
        std::printf("room found: the host answered from %s\n", addrText(room_.foundFrom()).c_str());
        link.start(Link::Role::Guest, ways, me_, now, &inv.fp);
        conn_.startGuest(inv.fp, udp.port(), now);
    }

    void stun(uint32_t now) {
        if (o_.stun.empty()) return;
        const luzlink::Addr a = luzlink::resolveTarget(o_.stun, 3478);
        if (a) conn_.setStunServers({a}, now);
    }

    MeetOptions o_;
    luzlink::Connector conn_;
    luzlink::RoomFinder room_;  // S1.11
    luzlink::PeerInfo me_;
    bool roomJoined_ = false;
    luzlink::FriendNet friends_;  // S1.11b
    luzlink::Udp friendUdp_;
    luzlink::PlayerId friendId_{};
    luzlink::RoomKey friendRoomKey_{};
    bool friendsOn_ = false, friendJoined_ = false;
    uint32_t askedAt_ = 0;
    luzlink::Addr relay_ = 0, conn_relay_ = 0;
    std::thread worker_;
    luzlink::PortMapping mapping_;
    std::atomic<bool> mapDone_{false};
    bool mapTaken_ = false, printedInvite_ = false, printedReturn_ = false, punched_ = false, connected_ = false,
         wrong_ = false;
    uint32_t readAt_ = 0;
};

}  // namespace fakepeer
