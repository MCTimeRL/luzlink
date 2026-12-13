#include "luzlink/udp.h"

#include <cwchar>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>

namespace luzlink {

namespace {

bool startup() {
    static const bool ok = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return ok;
}

std::mutex g_openMutex;
std::set<uintptr_t>& openSockets() {
    static std::set<uintptr_t> s;
    return s;
}

// The IPv6 table (udp.h).
using Key6 = std::array<uint8_t, 18>;  // ip, port
struct Entry6 {
    Key6 key{};
    uint64_t used = 0;
};
std::mutex g_v6Mutex;
struct Table6 {
    std::map<Key6, Addr> byKey;
    std::map<Addr, Entry6> byAddr;
    uint64_t next = 0, clock = 0;
};
Table6& table6() {
    static Table6 t;
    return t;
}
constexpr size_t kMax6 = 512;

sockaddr_in toV4(Addr to) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(addrIp(to));
    a.sin_port = htons(addrPort(to));
    return a;
}

// The adapters others can reach: up, not loopback, not a virtual switch of this PC (Hyper-V, WSL, VirtualBox,
// VMware: nobody else reaches you through them).
template <class F>
void forAdapters(ULONG family, ULONG flags, F&& f) {
    if (!startup()) return;
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buf(size);
    auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    flags |= GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG r = GetAdaptersAddresses(family, flags, nullptr, a, &size);
    if (r == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        r = GetAdaptersAddresses(family, flags, nullptr, a, &size);
    }
    if (r != NO_ERROR) return;
    for (; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        const auto has = [](const wchar_t* s, const wchar_t* part) { return s && std::wcsstr(s, part) != nullptr; };
        if (has(a->FriendlyName, L"vEthernet") || has(a->Description, L"Hyper-V") || has(a->Description, L"VirtualBox") ||
            has(a->Description, L"VMware") || has(a->Description, L"Virtual Ethernet"))
            continue;
        f(*a);
    }
}

uint32_t ipOf(const SOCKET_ADDRESS& s) {
    if (!s.lpSockaddr || s.lpSockaddr->sa_family != AF_INET) return 0;
    return ntohl(reinterpret_cast<const sockaddr_in*>(s.lpSockaddr)->sin_addr.s_addr);
}

}  // namespace

Addr internAddr6(const uint8_t ip[16], uint16_t port) {
    if (!ip || !port) return 0;
    if (std::all_of(ip, ip + 16, [](uint8_t b) { return b == 0; })) return 0;
    Key6 key{};
    std::memcpy(key.data(), ip, 16);
    key[16] = static_cast<uint8_t>(port >> 8);
    key[17] = static_cast<uint8_t>(port);
    std::lock_guard<std::mutex> l(g_v6Mutex);
    Table6& t = table6();
    if (const auto it = t.byKey.find(key); it != t.byKey.end()) {
        t.byAddr[it->second].used = ++t.clock;
        return it->second;
    }
    if (t.byAddr.size() >= kMax6) {
        const auto old = std::min_element(t.byAddr.begin(), t.byAddr.end(),
                                          [](const auto& x, const auto& y) { return x.second.used < y.second.used; });
        t.byKey.erase(old->second.key);
        t.byAddr.erase(old);
    }
    const Addr a = (1ull << 63) | ++t.next;
    t.byKey[key] = a;
    t.byAddr[a] = {key, ++t.clock};
    return a;
}

bool lookupAddr6(Addr a, uint8_t ip[16], uint16_t& port) {
    if (!isAddr6(a)) return false;
    std::lock_guard<std::mutex> l(g_v6Mutex);
    Table6& t = table6();
    const auto it = t.byAddr.find(a);
    if (it == t.byAddr.end()) return false;
    it->second.used = ++t.clock;
    std::memcpy(ip, it->second.key.data(), 16);
    port = static_cast<uint16_t>(it->second.key[16] << 8 | it->second.key[17]);
    return true;
}

std::string addr6Text(Addr a) {
    uint8_t ip[16];
    uint16_t port = 0;
    if (!lookupAddr6(a, ip, port)) return "[?]";
    char b[INET6_ADDRSTRLEN] = {};
    in6_addr in{};
    std::memcpy(&in, ip, 16);
    inet_ntop(AF_INET6, &in, b, sizeof(b));
    return "[" + std::string(b) + "]:" + std::to_string(port);
}

void closeAllSockets() {
    std::lock_guard<std::mutex> l(g_openMutex);
    for (uintptr_t s : openSockets()) closesocket(static_cast<SOCKET>(s));
    openSockets().clear();
}

Udp::~Udp() {
    close();
    if (sockEvent_) {
        WSACloseEvent(static_cast<WSAEVENT>(sockEvent_));
        sockEvent_ = nullptr;
    }
}

void Udp::ensureEvent() {
    if (!sockEvent_ && startup()) sockEvent_ = WSACreateEvent();
}

bool Udp::open(uint16_t port, unsigned flags) {
    close();
    if (!startup()) {
        error_ = "Winsock did not start";
        return false;
    }
    ensureEvent();
    SOCKET s = INVALID_SOCKET;
    bool v6 = false;
    if (flags & DualStack) {
        s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
        if (s != INVALID_SOCKET) {
            DWORD only = 0;
            if (setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char*>(&only), sizeof(only)) == 0) {
                v6 = true;
            } else {
                closesocket(s);
                s = INVALID_SOCKET;
            }
        }
    }
    if (s == INVALID_SOCKET) s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        error_ = "no socket (" + std::to_string(WSAGetLastError()) + ")";
        return false;
    }
    BOOL on = TRUE;
    if (flags & Shared) setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&on), sizeof(on));
    if (flags & Broadcast) setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof(on));
    // Larger kernel socket buffers absorb burst traffic / short OS pauses without silent drops.
    int bufBytes = 256 * 1024;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&bufBytes), sizeof(bufBytes));
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&bufBytes), sizeof(bufBytes));
    int bound = 0;
    if (v6) {
        sockaddr_in6 a{};
        a.sin6_family = AF_INET6;
        a.sin6_port = htons(port);
        bound = bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a));
    } else {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_ANY);
        a.sin_port = htons(port);
        bound = bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a));
    }
    if (bound != 0) {
        error_ = "port " + std::to_string(port) + " is taken (" + std::to_string(WSAGetLastError()) + ")";
        closesocket(s);
        return false;
    }
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    if (sockEvent_) {
        WSAResetEvent(static_cast<WSAEVENT>(sockEvent_));
        WSAEventSelect(s, static_cast<WSAEVENT>(sockEvent_), FD_READ);
    }
    // Windows reports an ICMP "port unreachable" as WSAECONNRESET on the next receive: harmless here (the other
    // player is not up yet), so it is switched off.
    BOOL off = FALSE;
    DWORD ret = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &off, sizeof(off), nullptr, 0, &ret, nullptr, nullptr);
    sockaddr_storage bind_{};
    int len = sizeof(bind_);
    getsockname(s, reinterpret_cast<sockaddr*>(&bind_), &len);
    port_ = ntohs(v6 ? reinterpret_cast<sockaddr_in6*>(&bind_)->sin6_port
                     : reinterpret_cast<sockaddr_in*>(&bind_)->sin_port);
    v6_ = v6;
    sock_ = static_cast<uintptr_t>(s);
    {
        std::lock_guard<std::mutex> l(g_openMutex);
        openSockets().insert(sock_);
    }
    error_.clear();
    return true;
}

void Udp::close() {
    if (isOpen()) {
        const SOCKET s = static_cast<SOCKET>(sock_);
        WSAEventSelect(s, nullptr, 0);
        std::lock_guard<std::mutex> l(g_openMutex);
        if (openSockets().erase(sock_)) closesocket(s);
    }
    sock_ = ~uintptr_t{0};
    port_ = 0;
    v6_ = false;
    if (sockEvent_) WSASetEvent(static_cast<WSAEVENT>(sockEvent_));
}

Udp::WaitResult Udp::waitEvents(void* stopEvent, void* wakeEvent, uint32_t timeoutMs) {
    HANDLE handles[2]{};
    DWORD count = 0;
    const DWORD stopIdx = stopEvent ? count++ : ~DWORD{0};
    if (stopEvent) handles[stopIdx] = static_cast<HANDLE>(stopEvent);
    const DWORD wakeIdx = wakeEvent ? count++ : ~DWORD{0};
    if (wakeEvent) handles[wakeIdx] = static_cast<HANDLE>(wakeEvent);
    if (count == 0) {
        if (timeoutMs) Sleep(timeoutMs);
        return WaitResult::Timeout;
    }
    const DWORD r = WaitForMultipleObjects(count, handles, FALSE, timeoutMs);
    if (r == WAIT_TIMEOUT) return WaitResult::Timeout;
    if (r >= WAIT_OBJECT_0 && r < WAIT_OBJECT_0 + count) {
        const DWORD idx = r - WAIT_OBJECT_0;
        if (idx == stopIdx) return WaitResult::Stopped;
        if (idx == wakeIdx) return WaitResult::Woken;
    }
    return WaitResult::Timeout;
}

Udp::WaitResult Udp::waitReadable(void* stopEvent, void* wakeEvent, uint32_t timeoutMs) {
    if (!sockEvent_) return waitEvents(stopEvent, wakeEvent, timeoutMs);
    WSAEVENT handles[3]{};
    DWORD count = 0;
    const DWORD stopIdx = stopEvent ? count++ : ~DWORD{0};
    if (stopEvent) handles[stopIdx] = static_cast<WSAEVENT>(stopEvent);
    const DWORD wakeIdx = wakeEvent ? count++ : ~DWORD{0};
    if (wakeEvent) handles[wakeIdx] = static_cast<WSAEVENT>(wakeEvent);
    const DWORD sockIdx = count++;
    handles[sockIdx] = static_cast<WSAEVENT>(sockEvent_);
    const DWORD r = WSAWaitForMultipleEvents(count, handles, FALSE, timeoutMs, FALSE);
    if (r == WSA_WAIT_TIMEOUT) return WaitResult::Timeout;
    if (r >= WSA_WAIT_EVENT_0 && r < WSA_WAIT_EVENT_0 + count) {
        const DWORD idx = r - WSA_WAIT_EVENT_0;
        if (idx == stopIdx) return WaitResult::Stopped;
        if (idx == wakeIdx) return WaitResult::Woken;
        if (idx == sockIdx) {
            WSAResetEvent(static_cast<WSAEVENT>(sockEvent_));
            return isOpen() ? WaitResult::Readable : WaitResult::Closed;
        }
    }
    return WaitResult::Timeout;
}

bool Udp::send(Addr to, const std::vector<uint8_t>& data) {
    if (!isOpen() || !to || data.empty()) return false;
    const auto put = [&](const sockaddr* a, int len) {
        return sendto(static_cast<SOCKET>(sock_), reinterpret_cast<const char*>(data.data()),
                      static_cast<int>(data.size()), 0, a, len) == static_cast<int>(data.size());
    };
    if (v6_) {
        sockaddr_in6 a{};
        a.sin6_family = AF_INET6;
        if (isAddr6(to)) {
            uint16_t port = 0;
            if (!lookupAddr6(to, a.sin6_addr.u.Byte, port)) return false;
            a.sin6_port = htons(port);
        } else {  // v4-mapped: ::ffff:a.b.c.d
            const uint32_t ip = addrIp(to);
            a.sin6_addr.u.Byte[10] = a.sin6_addr.u.Byte[11] = 0xFF;
            for (int i = 0; i < 4; i++) a.sin6_addr.u.Byte[12 + i] = static_cast<uint8_t>(ip >> (24 - 8 * i));
            a.sin6_port = htons(addrPort(to));
        }
        return put(reinterpret_cast<const sockaddr*>(&a), sizeof(a));
    }
    if (isAddr6(to)) return false;
    const sockaddr_in a = toV4(to);
    return put(reinterpret_cast<const sockaddr*>(&a), sizeof(a));
}

bool Udp::receive(Addr& from, std::vector<uint8_t>& out) {
    if (!isOpen()) return false;
    for (;;) {
        char buf[1500];
        sockaddr_storage a{};
        int len = sizeof(a);
        const int n = recvfrom(static_cast<SOCKET>(sock_), buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&a), &len);
        if (n < 0) {
            const int e = WSAGetLastError();
            if (e == WSAECONNRESET || e == WSAEMSGSIZE) continue;  // a stray ICMP, an oversized packet: skip
            return false;                                         // WSAEWOULDBLOCK: nothing waiting
        }
        if (a.ss_family == AF_INET6) {
            const auto& six = *reinterpret_cast<const sockaddr_in6*>(&a);
            const uint8_t* b = six.sin6_addr.u.Byte;
            const uint16_t port = ntohs(six.sin6_port);
            if (IN6_IS_ADDR_V4MAPPED(&six.sin6_addr))
                from = makeAddr(static_cast<uint32_t>(b[12]) << 24 | b[13] << 16 | b[14] << 8 | b[15], port);
            else
                from = internAddr6(b, port);
        } else {
            const auto& four = *reinterpret_cast<const sockaddr_in*>(&a);
            from = makeAddr(ntohl(four.sin_addr.s_addr), ntohs(four.sin_port));
        }
        if (!from) continue;
        out.assign(buf, buf + n);
        return true;
    }
}

Addr resolve(const std::string& host, uint16_t port) {
    if (!startup() || host.empty()) return 0;
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) return 0;
    const auto* a = reinterpret_cast<const sockaddr_in*>(res->ai_addr);
    const Addr out = makeAddr(ntohl(a->sin_addr.s_addr), port);
    freeaddrinfo(res);
    return out;
}

Addr resolveTarget(const std::string& target, uint16_t def) {
    std::string host = target;
    uint16_t port = def;
    while (!host.empty() && host.back() == ' ') host.pop_back();
    while (!host.empty() && host.front() == ' ') host.erase(0, 1);
    // An IPv6 address: "[v6]:port", or one on its own.
    if (startup()) {
        std::string six = host;
        uint16_t p6 = def;
        if (!six.empty() && six.front() == '[') {
            const size_t end = six.find(']');
            if (end == std::string::npos) return 0;
            if (end + 1 < six.size()) {
                const int p = six[end + 1] == ':' ? std::atoi(six.c_str() + end + 2) : 0;
                if (p <= 0 || p > 65535) return 0;
                p6 = static_cast<uint16_t>(p);
            }
            six = six.substr(1, end - 1);
        }
        in6_addr in{};
        if (inet_pton(AF_INET6, six.c_str(), &in) == 1) return internAddr6(in.u.Byte, p6);
    }
    // The port after a space, comma, slash or semicolon too; and "a.b.c.d.port" (five numbers: the fifth is the port).
    for (char& c : host)
        if (c == ' ' || c == ',' || c == '/' || c == ';') c = ':';
    if (host.find(':') == std::string::npos) {
        int dots = 0;
        bool digits = true;
        for (char c : host) {
            if (c == '.') dots++;
            else if (c < '0' || c > '9') digits = false;
        }
        if (digits && dots == 4) host[host.rfind('.')] = ':';
    }
    const size_t colon = host.rfind(':');
    if (colon != std::string::npos) {
        const int p = std::atoi(host.c_str() + colon + 1);
        if (p <= 0 || p > 65535) return 0;
        port = static_cast<uint16_t>(p);
        host.resize(colon);
    }
    return resolve(host, port);
}

std::vector<LocalAddress> localAddresses() {
    std::vector<LocalAddress> out;
    forAdapters(AF_INET, 0, [&](const IP_ADAPTER_ADDRESSES& a) {
        for (auto* u = a.FirstUnicastAddress; u; u = u->Next) {
            const uint32_t ip = ipOf(u->Address);
            if (!ip || (ip >> 16) == 0xA9FE) continue;  // 169.254: no network behind it
            char b[16];
            std::snprintf(b, sizeof(b), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
            const bool tailscale = (ip >> 22) == (0x64400000u >> 22);  // 100.64.0.0/10
            const bool lan = (ip >> 24) == 10 || (ip >> 20) == (0xAC100000u >> 20) || (ip >> 16) == 0xC0A8;
            out.push_back({b, tailscale ? "Tailscale" : lan ? "LAN" : "VPN/other"});
        }
    });
    return out;
}

std::vector<std::array<uint8_t, 16>> globalIpv6() {
    std::vector<std::array<uint8_t, 16>> out;
    forAdapters(AF_INET6, 0, [&](const IP_ADAPTER_ADDRESSES& a) {
        for (auto* u = a.FirstUnicastAddress; u; u = u->Next) {
            if (!u->Address.lpSockaddr || u->Address.lpSockaddr->sa_family != AF_INET6) continue;
            if (u->DadState != IpDadStatePreferred || u->SuffixOrigin == IpSuffixOriginRandom) continue;
            const uint8_t* b = reinterpret_cast<const sockaddr_in6*>(u->Address.lpSockaddr)->sin6_addr.u.Byte;
            if ((b[0] & 0xE0) != 0x20) continue;                          // global unicast 2000::/3 only
            if (b[0] == 0x20 && b[1] == 0x02) continue;                   // 6to4
            if (b[0] == 0x20 && b[1] == 0x01 && b[2] == 0 && b[3] == 0) continue;  // Teredo
            std::array<uint8_t, 16> ip{};
            std::memcpy(ip.data(), b, 16);
            out.push_back(ip);
        }
    });
    return out;
}

std::vector<uint32_t> broadcastAddresses() {
    std::vector<uint32_t> out{0xFFFFFFFFu};
    forAdapters(AF_INET, 0, [&](const IP_ADAPTER_ADDRESSES& a) {
        for (auto* u = a.FirstUnicastAddress; u; u = u->Next) {
            const uint32_t ip = ipOf(u->Address);
            const unsigned bits = u->OnLinkPrefixLength;
            if (!ip || (ip >> 16) == 0xA9FE || bits < 8 || bits > 30) continue;  // a /32 VPN has no broadcast
            const uint32_t all = ip | (0xFFFFFFFFu >> bits);
            if (std::find(out.begin(), out.end(), all) == out.end()) out.push_back(all);
        }
    });
    return out;
}

std::vector<uint32_t> defaultGateways() {
    std::vector<uint32_t> out;
    forAdapters(AF_INET, GAA_FLAG_INCLUDE_GATEWAYS, [&](const IP_ADAPTER_ADDRESSES& a) {
        for (auto* g = a.FirstGatewayAddress; g; g = g->Next) {
            const uint32_t ip = ipOf(g->Address);
            if (ip && std::find(out.begin(), out.end(), ip) == out.end()) out.push_back(ip);
        }
    });
    return out;
}

uint32_t sourceIpFor(Addr to) {
    if (!startup() || !to || isAddr6(to)) return 0;
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return 0;
    uint32_t ip = 0;
    const sockaddr_in a = toV4(to);
    if (connect(s, reinterpret_cast<const sockaddr*>(&a), sizeof(a)) == 0) {  // no packet: only the route
        sockaddr_in mine{};
        int len = sizeof(mine);
        if (getsockname(s, reinterpret_cast<sockaddr*>(&mine), &len) == 0) ip = ntohl(mine.sin_addr.s_addr);
    }
    closesocket(s);
    return ip;
}

}  // namespace luzlink
