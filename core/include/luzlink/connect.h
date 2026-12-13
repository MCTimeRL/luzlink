// LuzLink core: what helps two players find each other next to the link (S1.10, docs/verbinden.md), on the game's
// own UDP socket: STUN (the public address, and it keeps the router's mapping warm), the invite and return codes,
// hole punching, the relay sign-in and the LAN beacon. No sockets and no threads here: the caller feeds packets and
// time in and sends the outbox, so the tests drive it offline.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/invite.h"
#include "luzlink/link.h"
#include "luzlink/nat.h"

namespace luzlink {

class Connector {
public:
    enum class Role : uint8_t { Off, Host, Guest };

    static constexpr uint32_t kStunRetryMs = 500;
    static constexpr uint32_t kStunRefreshMs = 20000;  // a router forgets an idle mapping after 30 s and more
    static constexpr uint32_t kCollectMs = 3500;       // the invite code waits this long for STUN and the router
    static constexpr uint32_t kBeaconEveryMs = 1000;
    static constexpr uint32_t kPunchEveryMs = 250;
    static constexpr uint32_t kPunchForMs = 30000;
    static constexpr uint32_t kReturnAfterMs = 3000;  // the guest offers its return code after this silence
    static constexpr uint32_t kRelayEveryMs = 1000;

    struct Info {
        Addr stunMapped = 0;  // our public address as a STUN server saw it
        bool stunAsked = false;
        uint32_t stunSent = 0, stunAnswered = 0, punchesSent = 0, punchesIn = 0, beaconsSent = 0;
        bool relay = false, relaySeen = false, relayPaired = false;
    };

    // Host: FP of the key the link uses, PORT the socket is bound to.
    void startHost(const Fingerprint& fp, uint16_t port, uint32_t now);
    // Guest: FP from the invite code (zero: joined by address or beacon without a code).
    void startGuest(const Fingerprint& fp, uint16_t port, uint32_t now);
    void stop();
    Role role() const { return role_; }

    // LAN, VPN and IPv6 addresses of this PC, with the port.
    void setLocal(std::vector<CodeAddr> local) { local_ = std::move(local); }
    void setStunServers(std::vector<Addr> servers, uint32_t now);
    // From the router (portmap.h); IP 0 when it did not say (the STUN one is used).
    void setMapping(uint32_t externalIp, uint16_t externalPort);
    void mappingDone() { mapped_ = true; }  // there will be no mapping: the code need not wait
    void expectMapping() { mapped_ = false; }
    void setRelay(Addr relay);
    // What the beacon says, and where it goes.
    void setBeacon(const Beacon& b, std::vector<uint32_t> broadcasts, uint16_t beaconPort);

    // A packet on the game's socket: true when it was for the connector (STUN, punch, relay sign-in, beacon).
    bool onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now, Link& link);
    void tick(uint32_t now, bool connected);
    std::vector<Link::Out>& outbox() { return out_; }

    // Host: the invite code; empty until STUN and the router answered or kCollectMs passed.
    std::string inviteCode(uint32_t now) const;
    // Host: punches towards a guest's return code. False when it is for another session.
    bool punch(const ReturnCode& code, uint32_t now);
    bool punching(uint32_t now) const { return !punchTo_.empty() && now - punchSince_ < kPunchForMs; }
    // Guest with a code: its return code, once nothing has answered for kReturnAfterMs.
    std::string returnCode(uint32_t now) const;

    const Fingerprint& fingerprint() const { return fp_; }
    Info info() const;

private:
    struct Stun {
        Addr server = 0;
        nat::StunId id{};
        uint32_t sentAt = 0;
        int tries = 0;
    };
    void reset(Role role, const Fingerprint& fp, uint16_t port, uint32_t now);
    void askStun(Stun& s, uint32_t now);
    bool stunSettled(uint32_t now) const;
    std::vector<CodeAddr> publicAddrs() const;

    Role role_ = Role::Off;
    Fingerprint fp_{};
    uint16_t port_ = 0;
    uint32_t since_ = 0;
    std::vector<CodeAddr> local_;
    std::vector<Stun> stun_;
    Addr stunMapped_ = 0;
    uint32_t stunAt_ = 0;  // the last answer
    uint32_t extIp_ = 0;
    uint16_t extPort_ = 0;
    bool mapped_ = false;
    Addr relay_ = 0;
    uint32_t relayAt_ = 0;
    bool relayTried_ = false;
    Beacon beacon_;
    std::vector<uint32_t> broadcasts_;
    uint16_t beaconPort_ = 0;
    uint32_t beaconAt_ = 0;
    bool beaconTried_ = false;
    std::vector<Addr> punchTo_;
    uint32_t punchSince_ = 0, punchAt_ = 0;
    std::vector<Link::Out> out_;
    Info info_;
};

// This PC's addresses as a code carries them: up to three LAN and virtual-LAN ones, LAN first, and with IPV6 up to two
// lasting global IPv6 ones.
std::vector<CodeAddr> localCodeAddrs(uint16_t port, bool ipv6);

// The hosts heard on the LAN (their beacons), for the card.
class LanDirectory {
public:
    static constexpr uint32_t kForgetMs = 3500;
    static constexpr size_t kMax = 6;
    struct Entry {
        Beacon beacon;
        Addr game = 0;  // where to join it
        uint32_t seen = 0;
    };

    // A packet on the beacon port. MINE: our own fingerprint while hosting (not listed). True when it was a beacon.
    bool onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now, const Fingerprint& mine);
    void expire(uint32_t now);
    void clear() { list_.clear(); }
    const std::vector<Entry>& entries() const { return list_; }  // the first heard first

private:
    std::vector<Entry> list_;
};

}  // namespace luzlink
