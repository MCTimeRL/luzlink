#include "luzlink/udp.h"

#include <cwchar>

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>

#include <cstdio>
#include <cstdlib>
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

}  // namespace

void closeAllSockets() {
    std::lock_guard<std::mutex> l(g_openMutex);
    for (uintptr_t s : openSockets()) closesocket(static_cast<SOCKET>(s));
    openSockets().clear();
}

bool Udp::open(uint16_t port) {
    close();
    if (!startup()) {
        error_ = "Winsock did not start";
        return false;
    }
    const SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        error_ = "no socket (" + std::to_string(WSAGetLastError()) + ")";
        return false;
    }
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
        error_ = "port " + std::to_string(port) + " is taken (" + std::to_string(WSAGetLastError()) + ")";
        closesocket(s);
        return false;
    }
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    // Windows reports an ICMP "port unreachable" as WSAECONNRESET on the next receive: harmless here (the other
    // player is not up yet), so it is switched off.
    BOOL off = FALSE;
    DWORD ret = 0;
    WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &off, sizeof(off), nullptr, 0, &ret, nullptr, nullptr);
    int len = sizeof(a);
    getsockname(s, reinterpret_cast<sockaddr*>(&a), &len);
    port_ = ntohs(a.sin_port);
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
        std::lock_guard<std::mutex> l(g_openMutex);
        if (openSockets().erase(sock_)) closesocket(static_cast<SOCKET>(sock_));
    }
    sock_ = ~uintptr_t{0};
    port_ = 0;
}

bool Udp::send(Addr to, const std::vector<uint8_t>& data) {
    if (!isOpen() || !to || data.empty()) return false;
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(addrIp(to));
    a.sin_port = htons(addrPort(to));
    return sendto(static_cast<SOCKET>(sock_), reinterpret_cast<const char*>(data.data()), static_cast<int>(data.size()),
                  0, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == static_cast<int>(data.size());
}

bool Udp::receive(Addr& from, std::vector<uint8_t>& out) {
    if (!isOpen()) return false;
    for (;;) {
        char buf[1500];
        sockaddr_in a{};
        int len = sizeof(a);
        const int n = recvfrom(static_cast<SOCKET>(sock_), buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&a), &len);
        if (n < 0) {
            const int e = WSAGetLastError();
            if (e == WSAECONNRESET || e == WSAEMSGSIZE) continue;  // a stray ICMP, an oversized packet: skip
            return false;                                         // WSAEWOULDBLOCK: nothing waiting
        }
        from = makeAddr(ntohl(a.sin_addr.s_addr), ntohs(a.sin_port));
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
    ULONG size = 16 * 1024;
    std::vector<unsigned char> buf(size);
    auto* a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                             nullptr, a, &size) == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        a = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                                 nullptr, a, &size) != NO_ERROR)
            return out;
    }
    for (; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        // Virtual switches of this PC (Hyper-V, WSL, VirtualBox, VMware): nobody else reaches you through them.
        const auto has = [](const wchar_t* s, const wchar_t* part) { return s && std::wcsstr(s, part) != nullptr; };
        if (has(a->FriendlyName, L"vEthernet") || has(a->Description, L"Hyper-V") || has(a->Description, L"VirtualBox") ||
            has(a->Description, L"VMware") || has(a->Description, L"Virtual Ethernet"))
            continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto* sa = reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);
            const uint32_t ip = ntohl(sa->sin_addr.s_addr);
            if ((ip >> 16) == 0xA9FE) continue;  // 169.254: no network behind it
            char b[16];
            std::snprintf(b, sizeof(b), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
            const bool tailscale = (ip >> 22) == (0x64400000u >> 22);  // 100.64.0.0/10
            const bool lan = (ip >> 24) == 10 || (ip >> 20) == (0xAC100000u >> 20) || (ip >> 16) == 0xC0A8;
            out.push_back({b, tailscale ? "Tailscale" : lan ? "LAN" : "VPN/other"});
        }
    }
    return out;
}

}  // namespace luzlink
