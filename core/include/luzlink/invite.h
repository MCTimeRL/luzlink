// LuzLink core: the invite code, the return code, and the three clear-text packets of S1.10 (docs/verbinden.md).
// All of it is pure: strings and bytes in, values out, every read bounds-checked.
//
// Invite code ("LZ-…", Base32 after Crockford, CRC-16): the host's addresses and the fingerprint of the host's key.
// The guest checks the key against it in the handshake, so nobody can sit in between, and no safety code has to be
// read out. Return code ("LR-…"): the guest's addresses, for the host to punch back when the direct way is shut.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/path.h"

namespace luzlink {

constexpr uint16_t kBeaconPort = 27314;
constexpr size_t kMaxCodeCandidates = 8;

Fingerprint fingerprintOf(const uint8_t* publicKey, size_t n);
bool isZero(const Fingerprint& f);

struct Ip6 {
    std::array<uint8_t, 16> ip{};
    uint16_t port = 0;
};

// One address in a code: an IPv4 one (ip, port) or an IPv6 one.
struct CodeAddr {
    PathKind kind = PathKind::Unknown;  // Lan, Vpn, Direct, Upnp, Relay, Ipv6
    uint32_t ip = 0;
    uint16_t port = 0;
    std::array<uint8_t, 16> ip6{};
};

struct Invite {
    Fingerprint fp{};
    uint16_t port = 0;  // the host's own UDP port (addresses with the same one leave it out)
    std::vector<CodeAddr> addrs;
};

struct ReturnCode {
    std::array<uint8_t, 4> tag{};  // the first 4 bytes of the host's fingerprint: for which session
    uint16_t port = 0;
    std::vector<CodeAddr> addrs;
};

// "LZ-7K3QH-…", groups of five. Empty when there is nothing to put in.
std::string encodeInvite(const Invite& in);
std::string encodeReturn(const ReturnCode& in);
// Forgiving about spaces, dashes, case and O/0, I/L/1. False on anything else, a wrong checksum or junk inside.
bool decodeInvite(const std::string& code, Invite& out);
bool decodeReturn(const std::string& code, ReturnCode& out);
// Starts like a code (after spaces and dashes): the join field takes it as one, not as a host name.
bool looksLikeInvite(const std::string& text);
bool looksLikeReturn(const std::string& text);
// The code inside a pasted message ("here: LZ-7K3QH-… see you"): the first "LZ-" or "LR-" token. Empty: none.
std::string codeIn(const std::string& text);

// The addresses as candidates, the relay last (delayed by kRelayDelayMs).
std::vector<Candidate> candidatesOf(const std::vector<CodeAddr>& addrs);
// The CodeAddr of an endpoint (v4, or v6 through the table in udp.h). False for 0 or an unknown handle.
bool codeAddrOf(Addr a, PathKind kind, CodeAddr& out);

// Base32 (Crockford), for the codes and the tests.
std::string base32(const uint8_t* data, size_t n);
bool unbase32(const std::string& text, std::vector<uint8_t>& out);
uint16_t crc16(const uint8_t* data, size_t n);  // CCITT, 0xFFFF

// ---- Clear-text packets (link.h Packet: 0x13, 0x14, 0x15) ---------------------------------------------------------

// Hole punch: the session (the invite's tag) and a nonce, nothing else.
struct Punch {
    std::array<uint8_t, 4> tag{};
    uint64_t nonce = 0;
};
std::vector<uint8_t> encodePunch(const Punch& p);
bool decodePunch(const uint8_t* data, size_t n, Punch& out);

// What a waiting host broadcasts once a second on kBeaconPort.
struct Beacon {
    uint16_t protocol = 0;
    uint32_t version = 0, build = 0;
    uint16_t port = 0;  // the game port
    Fingerprint fp{};
    uint64_t model = 0;  // the lead the host plays
    std::string name;    // up to 32 bytes
};
std::vector<uint8_t> encodeBeacon(const Beacon& b);
bool decodeBeacon(const uint8_t* data, size_t n, Beacon& out);

// Sign-in at a self-hosted relay (tools/relay.py): the room both compute from the host's fingerprint.
struct RelayHello {
    enum : uint8_t { Host = 0, Guest = 1, Joined = 2 };
    uint8_t role = Host;
    bool paired = false;  // in the relay's answer: the other one is there
    std::array<uint8_t, 16> room{};
};
std::vector<uint8_t> encodeRelayHello(const RelayHello& h);
bool decodeRelayHello(const uint8_t* data, size_t n, RelayHello& out);
std::array<uint8_t, 16> relayRoom(const Fingerprint& fp);

}  // namespace luzlink
