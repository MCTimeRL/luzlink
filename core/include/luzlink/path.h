// LuzLink core: the ways to reach the other player (S1.10, docs/verbinden.md). Addresses and their kinds, shared by
// the link (candidates, which one won), the invite code and the card.
#pragma once
#include <array>
#include <cstdint>

namespace luzlink {

// An endpoint: IPv4 as ip << 16 | port (link.h), or, with the top bit set, a handle for an IPv6 endpoint (udp.h).
using Addr = uint64_t;
// The first 8 bytes of SHA-256 of the host's public key: what an invite code and a beacon promise.
using Fingerprint = std::array<uint8_t, 8>;
inline bool isAddr6(Addr a) { return (a >> 63) != 0; }

// How a peer is reached: what the pill and F4 show.
enum class PathKind : uint8_t { Unknown = 0, Lan, Ipv6, Direct, Upnp, Relay, Vpn };

// One address to try, and how long to wait before trying it (the relay only when nothing direct answers).
struct Candidate {
    Addr addr = 0;
    PathKind kind = PathKind::Unknown;
    uint32_t delayMs = 0;
};

constexpr uint32_t kRelayDelayMs = 2500;

const char* pathName(PathKind k, bool german);  // "LAN", "IPv6", "Direct"/"Direkt", "UPnP", "Relay", "VPN"
// What an address is by itself: LAN (private v4, loopback, link-local), VPN (100.64/10: Tailscale), IPv6, else direct.
PathKind kindOfAddr(Addr a);
bool isPrivateV4(uint32_t ip);  // 10/8, 172.16/12, 192.168/16, 127/8, 169.254/16
bool isSharedV4(uint32_t ip);   // 100.64/10

}  // namespace luzlink
