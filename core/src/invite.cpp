#include "luzlink/invite.h"

#include <algorithm>
#include <cctype>
#include <cstring>

#include "luzlink/crypto.h"
#include "luzlink/link.h"
#include "luzlink/udp.h"
#include "luzlink/wire.h"

namespace luzlink {

namespace {

constexpr char kAlphabet[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";  // Crockford: no I, L, O, U
constexpr uint8_t kCodeVersion = 0;                               // the top two bits of the first byte
constexpr uint8_t kSamePort = 0x80;                               // an address with the code's base port

// The kinds as the code writes them.
enum : uint8_t { kLan = 1, kVpn = 2, kDirect = 3, kUpnp = 4, kIpv6 = 5, kRelay = 6 };

uint8_t wireKind(PathKind k) {
    switch (k) {
    case PathKind::Lan: return kLan;
    case PathKind::Vpn: return kVpn;
    case PathKind::Direct: return kDirect;
    case PathKind::Upnp: return kUpnp;
    case PathKind::Ipv6: return kIpv6;
    case PathKind::Relay: return kRelay;
    default: return 0;
    }
}

PathKind pathOfWire(uint8_t k) {
    switch (k) {
    case kLan: return PathKind::Lan;
    case kVpn: return PathKind::Vpn;
    case kDirect: return PathKind::Direct;
    case kUpnp: return PathKind::Upnp;
    case kIpv6: return PathKind::Ipv6;
    case kRelay: return PathKind::Relay;
    default: return PathKind::Unknown;
    }
}

void writeAddrs(Writer& w, const std::vector<CodeAddr>& addrs, uint16_t basePort) {
    size_t n = 0;
    for (const CodeAddr& a : addrs) {
        const uint8_t kind = wireKind(a.kind);
        if (!kind || !a.port || n >= kMaxCodeCandidates) continue;
        const bool same = a.port == basePort;
        w.u8(static_cast<uint8_t>(kind | (same ? kSamePort : 0)));
        if (kind == kIpv6) w.put(a.ip6.data(), a.ip6.size());
        else
            for (int s = 24; s >= 0; s -= 8) w.u8(static_cast<uint8_t>(a.ip >> s));
        if (!same) w.u16(a.port);
        n++;
    }
}

bool readAddrs(Reader& r, uint16_t basePort, std::vector<CodeAddr>& out) {
    out.clear();
    while (r.ok() && !r.atEnd()) {
        if (out.size() >= kMaxCodeCandidates) return false;
        const uint8_t head = r.u8();
        CodeAddr a;
        const uint8_t kind = head & 0x7F;
        a.kind = pathOfWire(kind);
        if (a.kind == PathKind::Unknown) return false;
        if (kind == kIpv6) {
            if (!r.get(a.ip6.data(), a.ip6.size())) return false;
        } else {
            for (int i = 0; i < 4; i++) a.ip = a.ip << 8 | r.u8();
            if (a.ip == 0) return false;
        }
        a.port = (head & kSamePort) ? basePort : r.u16();
        if (!r.ok() || !a.port) return false;
        out.push_back(a);
    }
    return r.ok();
}

// PREFIX, then the body with its checksum in Base32, in groups of five.
std::string group(const char* prefix, std::vector<uint8_t> body) {
    const uint16_t crc = crc16(body.data(), body.size());
    body.push_back(static_cast<uint8_t>(crc >> 8));
    body.push_back(static_cast<uint8_t>(crc));
    const std::string b = base32(body.data(), body.size());
    std::string out = prefix;
    for (size_t i = 0; i < b.size(); i++) {
        if (i % 5 == 0) out += '-';
        out += b[i];
    }
    return out;
}

// Upper case, without spaces and dashes. Empty when it has anything else a code cannot hold, or is too long.
std::string normalise(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == ' ' || c == '-' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z'))) return {};
        out += c;
        if (out.size() > 400) return {};
    }
    return out;
}

// The bytes of a code with PREFIX, checksum verified and removed.
bool openCode(const std::string& code, const char* prefix, std::vector<uint8_t>& out) {
    const std::string n = normalise(code);
    if (n.size() < 6 || n.compare(0, 2, prefix) != 0) return false;
    if (!unbase32(n.substr(2), out) || out.size() < 3) return false;
    const uint16_t crc = static_cast<uint16_t>(out[out.size() - 2] << 8 | out.back());
    out.resize(out.size() - 2);
    return crc16(out.data(), out.size()) == crc;
}

bool startsLike(const std::string& text, const char* prefix) {
    if (text.find('.') != std::string::npos || text.find(':') != std::string::npos) return false;
    const std::string n = normalise(text);
    return n.size() >= 16 && n.compare(0, 2, prefix) == 0;
}

bool isWrapWs(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

}  // namespace

const char* pathName(PathKind k, bool german) {
    switch (k) {
    case PathKind::Lan: return "LAN";
    case PathKind::Ipv6: return "IPv6";
    case PathKind::Direct: return german ? "Direkt" : "Direct";
    case PathKind::Upnp: return "UPnP";
    case PathKind::Relay: return "Relay";
    case PathKind::Vpn: return "VPN";
    default: return "";
    }
}

bool isPrivateV4(uint32_t ip) {
    return (ip >> 24) == 10 || (ip >> 24) == 127 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 || (ip >> 16) == 0xA9FE;
}

bool isSharedV4(uint32_t ip) { return (ip >> 22) == (0x64400000u >> 22); }

PathKind kindOfAddr(Addr a) {
    if (!a) return PathKind::Unknown;
    if (isAddr6(a)) return PathKind::Ipv6;
    const uint32_t ip = addrIp(a);
    if (isPrivateV4(ip)) return PathKind::Lan;
    if (isSharedV4(ip)) return PathKind::Vpn;
    return PathKind::Direct;
}

uint16_t crc16(const uint8_t* data, size_t n) {
    uint16_t c = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        c = static_cast<uint16_t>(c ^ (data[i] << 8));
        for (int b = 0; b < 8; b++) c = static_cast<uint16_t>(c & 0x8000 ? (c << 1) ^ 0x1021 : c << 1);
    }
    return c;
}

std::string base32(const uint8_t* data, size_t n) {
    std::string out;
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < n; i++) {
        acc = (acc << 8 | data[i]) & 0xFFFF;
        bits += 8;
        while (bits >= 5) {
            bits -= 5;
            out += kAlphabet[(acc >> bits) & 31];
        }
    }
    if (bits) out += kAlphabet[(acc << (5 - bits)) & 31];
    return out;
}

bool unbase32(const std::string& text, std::vector<uint8_t>& out) {
    out.clear();
    uint32_t acc = 0;
    int bits = 0;
    for (char c : text) {
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
        if (c == 'O') c = '0';
        if (c == 'I' || c == 'L') c = '1';
        const char* at = c ? std::strchr(kAlphabet, c) : nullptr;
        if (!at) return false;
        acc = (acc << 5 | static_cast<uint32_t>(at - kAlphabet)) & 0x1FFF;
        bits += 5;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>(acc >> bits));
        }
    }
    // What is left over are the padding zeros of the last character; anything else is not a whole code.
    return bits < 5 && (acc & ((1u << bits) - 1)) == 0;
}

Fingerprint fingerprintOf(const uint8_t* publicKey, size_t n) {
    const crypto::Hash h = crypto::sha256(publicKey, n);
    Fingerprint f{};
    std::copy_n(h.begin(), f.size(), f.begin());
    return f;
}

bool isZero(const Fingerprint& f) {
    return std::all_of(f.begin(), f.end(), [](uint8_t b) { return b == 0; });
}

std::string encodeInvite(const Invite& in) {
    if (isZero(in.fp) || !in.port || in.addrs.empty()) return {};
    Writer w;
    w.u8(kCodeVersion << 6);
    w.put(in.fp.data(), in.fp.size());
    w.u16(in.port);
    writeAddrs(w, in.addrs, in.port);
    return group("LZ", w.bytes());
}

bool decodeInvite(const std::string& code, Invite& out) {
    std::vector<uint8_t> b;
    if (!openCode(code, "LZ", b)) return false;
    Reader r(b.data(), b.size());
    Invite in;
    if (r.u8() != (kCodeVersion << 6) || !r.get(in.fp.data(), in.fp.size())) return false;
    in.port = r.u16();
    if (!r.ok() || !in.port || isZero(in.fp) || !readAddrs(r, in.port, in.addrs) || in.addrs.empty()) return false;
    out = std::move(in);
    return true;
}

std::string encodeReturn(const ReturnCode& in) {
    if (!in.port || in.addrs.empty()) return {};
    Writer w;
    w.u8(kCodeVersion << 6);
    w.put(in.tag.data(), in.tag.size());
    w.u16(in.port);
    writeAddrs(w, in.addrs, in.port);
    return group("LR", w.bytes());
}

bool decodeReturn(const std::string& code, ReturnCode& out) {
    std::vector<uint8_t> b;
    if (!openCode(code, "LR", b)) return false;
    Reader r(b.data(), b.size());
    ReturnCode in;
    if (r.u8() != (kCodeVersion << 6) || !r.get(in.tag.data(), in.tag.size())) return false;
    in.port = r.u16();
    if (!r.ok() || !in.port || !readAddrs(r, in.port, in.addrs) || in.addrs.empty()) return false;
    out = std::move(in);
    return true;
}

bool looksLikeInvite(const std::string& text) { return startsLike(text, "LZ"); }
std::string codeIn(const std::string& text) {
    for (size_t i = 0; i + 3 <= text.size(); i++) {
        const char a = static_cast<char>(text[i] | 32), b = static_cast<char>(text[i + 1] | 32);
        if (a != 'l' || (b != 'z' && b != 'r') || text[i + 2] != '-') continue;
        if (i > 0 && std::isalnum(static_cast<unsigned char>(text[i - 1]))) continue;
        std::string code = text.substr(i, 3);
        size_t j = i + 3;
        while (j < text.size()) {
            const char c = text[j];
            if (std::isalnum(static_cast<unsigned char>(c)) || c == '-') {
                code += c;
                ++j;
                continue;
            }
            if (isWrapWs(c)) {
                size_t k = j;
                while (k < text.size() && isWrapWs(text[k])) ++k;
                if (k < text.size() &&
                    ((!code.empty() && code.back() == '-' && std::isalnum(static_cast<unsigned char>(text[k]))) ||
                     (text[k] == '-' && k + 1 < text.size() &&
                      std::isalnum(static_cast<unsigned char>(text[k + 1]))))) {
                    j = k;
                    continue;
                }
            }
            break;
        }
        if (b == 'z' ? looksLikeInvite(code) : looksLikeReturn(code)) return code;
    }
    return {};
}

bool looksLikeReturn(const std::string& text) { return startsLike(text, "LR"); }

std::vector<Candidate> candidatesOf(const std::vector<CodeAddr>& addrs) {
    std::vector<Candidate> out;
    for (const CodeAddr& a : addrs) {
        Candidate c;
        c.kind = a.kind;
        c.delayMs = a.kind == PathKind::Relay ? kRelayDelayMs : 0;
        c.addr = a.kind == PathKind::Ipv6 ? internAddr6(a.ip6.data(), a.port) : makeAddr(a.ip, a.port);
        if (!c.addr) continue;
        if (std::none_of(out.begin(), out.end(), [&](const Candidate& o) { return o.addr == c.addr; })) out.push_back(c);
    }
    std::stable_sort(out.begin(), out.end(), [](const Candidate& x, const Candidate& y) { return x.delayMs < y.delayMs; });
    return out;
}

bool codeAddrOf(Addr a, PathKind kind, CodeAddr& out) {
    out = CodeAddr{};
    out.kind = kind;
    if (!a) return false;
    if (isAddr6(a)) {
        out.kind = PathKind::Ipv6;
        return lookupAddr6(a, out.ip6.data(), out.port);
    }
    out.ip = addrIp(a);
    out.port = addrPort(a);
    return out.ip != 0 && out.port != 0;
}

std::vector<uint8_t> encodePunch(const Punch& p) {
    Writer w;
    w.u8(static_cast<uint8_t>(Packet::Punch));
    w.put(p.tag.data(), p.tag.size());
    w.u64(p.nonce);
    return w.bytes();
}

bool decodePunch(const uint8_t* data, size_t n, Punch& out) {
    if (!data || n != 13 || data[0] != static_cast<uint8_t>(Packet::Punch)) return false;
    Reader r(data + 1, n - 1);
    Punch p;
    r.get(p.tag.data(), p.tag.size());
    p.nonce = r.u64();
    if (!r.ok()) return false;
    out = p;
    return true;
}

std::vector<uint8_t> encodeBeacon(const Beacon& b) {
    Writer w;
    w.u8(static_cast<uint8_t>(Packet::Beacon));
    w.u32(kMagic);
    w.u8(1);
    w.u16(b.protocol);
    w.u32(b.version);
    w.u32(b.build);
    w.u16(b.port);
    w.put(b.fp.data(), b.fp.size());
    w.u64(b.model);
    w.str(b.name.substr(0, 32));
    return w.bytes();
}

bool decodeBeacon(const uint8_t* data, size_t n, Beacon& out) {
    if (!data || n < 1 || n > 128 || data[0] != static_cast<uint8_t>(Packet::Beacon)) return false;
    Reader r(data + 1, n - 1);
    if (r.u32() != kMagic || r.u8() != 1) return false;
    Beacon b;
    b.protocol = r.u16();
    b.version = r.u32();
    b.build = r.u32();
    b.port = r.u16();
    r.get(b.fp.data(), b.fp.size());
    b.model = r.u64();
    b.name = r.str();
    if (!r.ok() || !r.atEnd() || !b.port || isZero(b.fp) || b.name.size() > 32) return false;
    for (char c : b.name)
        if (static_cast<unsigned char>(c) < 32) return false;
    out = std::move(b);
    return true;
}

std::vector<uint8_t> encodeRelayHello(const RelayHello& h) {
    Writer w;
    w.u8(static_cast<uint8_t>(Packet::RelayHello));
    w.u32(kMagic);
    w.u8(1);
    w.u8(h.role);
    w.u8(h.paired ? 1 : 0);
    w.put(h.room.data(), h.room.size());
    return w.bytes();
}

bool decodeRelayHello(const uint8_t* data, size_t n, RelayHello& out) {
    if (!data || n != 24 || data[0] != static_cast<uint8_t>(Packet::RelayHello)) return false;
    Reader r(data + 1, n - 1);
    if (r.u32() != kMagic || r.u8() != 1) return false;
    RelayHello h;
    h.role = r.u8();
    const uint8_t paired = r.u8();
    r.get(h.room.data(), h.room.size());
    if (!r.ok() || h.role > RelayHello::Joined || paired > 1) return false;
    h.paired = paired != 0;
    out = h;
    return true;
}

std::array<uint8_t, 16> relayRoom(const Fingerprint& fp) {
    std::vector<uint8_t> in;
    const char label[] = "LuzLink relay";
    in.insert(in.end(), label, label + sizeof(label) - 1);
    in.insert(in.end(), fp.begin(), fp.end());
    const crypto::Hash h = crypto::sha256(in.data(), in.size());
    std::array<uint8_t, 16> room{};
    std::copy_n(h.begin(), room.size(), room.begin());
    return room;
}

}  // namespace luzlink
