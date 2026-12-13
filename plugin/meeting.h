// LuzLink plugin: finding each other (S1.10, docs/verbinden.md). The core's Connector on the game's socket, the host's
// key on disk, the LAN list, and short-lived worker threads for what may block (name lookups, asking the router).
// Script fiber only (and, for onPacket and tick, LuzLink's pause beat under the Ghost's lock). No natives.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "luzlink/connect.h"
#include "luzlink/diag.h"
#include "luzlink/portmap.h"
#include "luzlink/udp.h"

namespace luzlink {

struct NetOptions {
    bool lan = true, upnp = true, ipv6 = true;  // [net] lan=, upnp=, ipv6=
    std::string stun;                           // [net] stun=: "" the public defaults, "off", or "host:port,…"
    std::string relay;                          // [net] relay=host:port of one's own tools/relay.py
};

// What the card and the diagnostics show.
struct MeetInfo {
    std::string code;        // host: the invite code (empty while STUN and the router are still asked)
    std::string returnCode;  // guest: once nothing answered for a few seconds
    bool preparing = false;  // host: the code is not ready yet
    std::string publicAddr;  // as STUN saw it
    std::string router;      // what the router said to the port request
    bool mapped = false;
    bool punching = false;
    bool relay = false, relaySeen = false, relayPaired = false;
    uint32_t stunSent = 0, stunAnswered = 0, punchesSent = 0, punchesIn = 0, beaconsSent = 0;
    struct LanHost {
        std::string name, addr;
        uint64_t model = 0;
        std::string lead;        // filled by the script for the card
        bool compatible = true;  // same protocol
    };
    std::vector<LanHost> lan;
};

class Meeting {
public:
    ~Meeting();
    void load(const std::wstring& dir, const std::wstring& ini);
    const NetOptions& options() const { return opt_; }
    void setLan(bool on);
    void setUpnp(bool on);
    void setIpv6(bool on);
    // The flags for the session's socket.
    unsigned socketFlags(bool hosting) const;

    // Hosting on PORT: the key (KEEPKEY: the one of the last session, so its code stays good) into LINK; then STUN,
    // the router and the beacon.
    void host(Link& link, uint16_t port, bool keepKey, bool dualStack, const Beacon& about, uint32_t now);
    // Joining with a code: STUN and, for the return code, this PC's addresses. RELAY from the code, or 0.
    void guest(const Fingerprint& fp, Addr relay, uint16_t port, bool dualStack, uint32_t now);
    // The session ends. The router keeps the port open (another host() follows) unless release().
    void end();
    void release();    // the port mapping back to the router (on leaving)
    void forgetKey();  // the next host() gets a new key and code

    // A packet on the session's socket: true when it was the connector's, not the link's.
    bool onPacket(Addr from, const std::vector<uint8_t>& data, uint32_t now, Link& link, TrafficLog& log);
    // Every frame of a session: what the workers found, what is due; packets to send go into SEND.
    void tick(Link& link, std::vector<Link::Out>& send, uint32_t now, TrafficLog& log);
    // The host pasted the guest's return code. False: not one, or for another session.
    bool punch(const std::string& code, uint32_t now);
    // Outside a session: listen for hosts on the LAN while WANT (the card is open).
    void listen(bool want, uint32_t now);

    const MeetInfo& info(uint32_t now);
    // The plugin is going away: the workers give up between steps.
    static void stopWorkers();

private:
    struct Job;
    struct Worker;
    void startWorker(bool resolve, bool map, uint16_t port);
    void takeResults(uint32_t now, TrafficLog& log);
    void fillLocal(uint16_t port, bool dualStack);

    std::wstring dir_, ini_;
    NetOptions opt_;
    Connector conn_;
    std::shared_ptr<Job> job_;
    PortMapping mapping_;
    uint32_t renewAt_ = 0;
    uint16_t port_ = 0;
    Addr relayAddr_ = 0;
    bool mapped_ = false;  // the mapping is usable from outside
    bool readyNoted_ = false, pairedNoted_ = false;
    uint32_t stunSeen_ = 0, punchesSeen_ = 0;
    std::string router_;
    MeetInfo info_;
    Udp lanSock_;
    LanDirectory lan_;
    uint32_t lanRetryAt_ = 0;
};

}  // namespace luzlink
