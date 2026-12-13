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
        return conn_.onPacket(from, data, n, now, link);
    }

    // Once a loop, before link.tick.
    void tick(luzlink::Link& link, luzlink::Udp& udp, uint32_t now) {
        using namespace luzlink;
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
    void stun(uint32_t now) {
        if (o_.stun.empty()) return;
        const luzlink::Addr a = luzlink::resolveTarget(o_.stun, 3478);
        if (a) conn_.setStunServers({a}, now);
    }

    MeetOptions o_;
    luzlink::Connector conn_;
    luzlink::Addr relay_ = 0, conn_relay_ = 0;
    std::thread worker_;
    luzlink::PortMapping mapping_;
    std::atomic<bool> mapDone_{false};
    bool mapTaken_ = false, printedInvite_ = false, printedReturn_ = false, punched_ = false, connected_ = false,
         wrong_ = false;
    uint32_t readAt_ = 0;
};

}  // namespace fakepeer
