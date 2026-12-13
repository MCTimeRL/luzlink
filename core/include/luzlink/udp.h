// LuzLink core: a non-blocking IPv4 UDP socket (Winsock). Polled from the script fiber every frame: no thread.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/link.h"

namespace luzlink {

class Udp {
public:
    Udp() = default;
    Udp(const Udp&) = delete;
    Udp& operator=(const Udp&) = delete;
    ~Udp() { close(); }

    // PORT 0: any free one. False with error() set.
    bool open(uint16_t port);
    void close();
    bool isOpen() const { return sock_ != ~uintptr_t{0}; }
    uint16_t port() const { return port_; }

    bool send(Addr to, const std::vector<uint8_t>& data);
    // The next waiting packet; false when none is.
    bool receive(Addr& from, std::vector<uint8_t>& out);

    const std::string& error() const { return error_; }

private:
    uintptr_t sock_ = ~uintptr_t{0};
    uint16_t port_ = 0;
    std::string error_;
};

// "1.2.3.4" or a host name, IPv4. 0 when it does not resolve.
Addr resolve(const std::string& host, uint16_t port);
// "host" or "host:port" (port DEF when none). 0 when it does not resolve.
Addr resolveTarget(const std::string& target, uint16_t def);

// Closes every socket still open. For a plugin's unload: its objects are never destroyed then, and a socket left
// open keeps its port until the game ends (T41, 2026-12-12: "port 27315 is taken" after a reload).
void closeAllSockets();

// This PC's IPv4 addresses worth telling the other player: LAN and virtual LANs (Tailscale 100.64/10 marked).
struct LocalAddress {
    std::string ip;
    std::string kind;  // "LAN", "Tailscale", "VPN/other"
};
std::vector<LocalAddress> localAddresses();

}  // namespace luzlink
