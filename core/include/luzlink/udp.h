// LuzLink core: a non-blocking UDP socket (Winsock), IPv4, or both (S1.10). Polled from the script fiber every frame:
// no thread. And this PC's addresses, routers and broadcast addresses.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/link.h"

namespace luzlink {

class Udp {
public:
    enum : unsigned {
        DualStack = 1,  // IPv6 and IPv4 on one socket (IPv4 only when the system has no IPv6)
        Shared = 2,     // others may bind the port too (the beacon listener)
        Broadcast = 4,  // may send to broadcast addresses
    };

    enum class WaitResult : uint8_t { Timeout, Readable, Woken, Stopped, Closed };

    Udp() = default;
    Udp(const Udp&) = delete;
    Udp& operator=(const Udp&) = delete;
    ~Udp();

    // PORT 0: any free one. False with error() set.
    bool open(uint16_t port, unsigned flags = 0);
    void close();
    bool isOpen() const { return sock_ != ~uintptr_t{0}; }
    bool dualStack() const { return isOpen() && v6_; }
    uint16_t port() const { return port_; }

    bool send(Addr to, const std::vector<uint8_t>& data);
    // The next waiting packet; false when none is.
    bool receive(Addr& from, std::vector<uint8_t>& out);
    // Event-driven wait (WSAEventSelect FD_READ) without busy polling; safe to call while no lock is held
    // (sockEvent_ stays valid for the lifetime of this Udp object).
    void prepareEvent() { ensureEvent(); }
    WaitResult waitReadable(void* stopEvent, void* wakeEvent, uint32_t timeoutMs);
    // Wait on stop/wake events only (used when no socket is open yet).
    static WaitResult waitEvents(void* stopEvent, void* wakeEvent, uint32_t timeoutMs);

    const std::string& error() const { return error_; }

private:
    void ensureEvent();
    uintptr_t sock_ = ~uintptr_t{0};
    void* sockEvent_ = nullptr;  // persistent WSAEVENT, closed only in ~Udp()
    uint16_t port_ = 0;
    bool v6_ = false;
    std::string error_;
};

// "1.2.3.4" or a host name, IPv4. 0 when it does not resolve. May block for a name.
Addr resolve(const std::string& host, uint16_t port);
// "host", "host:port" (port DEF when none), an IPv6 address, or "[v6]:port". 0 when it does not resolve.
Addr resolveTarget(const std::string& target, uint16_t def);

// IPv6 endpoints live in a table: an Addr with the top bit is a handle into it (the same endpoint, the same handle).
// The least recently used of 512 go. 0 for the unspecified address.
Addr internAddr6(const uint8_t ip[16], uint16_t port);
bool lookupAddr6(Addr a, uint8_t ip[16], uint16_t& port);
std::string addr6Text(Addr a);  // "[2001:db8::1]:27315"

// Closes every socket still open. For a plugin's unload: its objects are never destroyed then, and a socket left
// open keeps its port until the game ends (T41, 2026-12-12: "port 27315 is taken" after a reload).
void closeAllSockets();

// This PC's IPv4 addresses worth telling the other player: LAN and virtual LANs (Tailscale 100.64/10 marked).
struct LocalAddress {
    std::string ip;
    std::string kind;  // "LAN", "Tailscale", "VPN/other"
};
std::vector<LocalAddress> localAddresses();

// The same adapters' global IPv6 addresses that stay (no temporary privacy ones, no Teredo or 6to4).
std::vector<std::array<uint8_t, 16>> globalIpv6();
// The adapters' broadcast addresses (and 255.255.255.255), as ip.
std::vector<uint32_t> broadcastAddresses();
// The adapters' IPv4 default gateways, as ip.
std::vector<uint32_t> defaultGateways();
// The local IPv4 address packets to TO leave from; 0 when there is no route.
uint32_t sourceIpFor(Addr to);

}  // namespace luzlink
