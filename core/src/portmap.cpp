#include "luzlink/portmap.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>

#include "luzlink/invite.h"
#include "luzlink/link.h"
#include "luzlink/udp.h"

namespace luzlink {

namespace {

bool stopped(const std::atomic<bool>* cancel) { return cancel && cancel->load(); }

sockaddr_in sockOf(uint32_t ip, uint16_t port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(ip);
    a.sin_port = htons(port);
    return a;
}

bool startup() {
    static const bool ok = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return ok;
}

struct Socket {
    SOCKET s = INVALID_SOCKET;
    explicit Socket(int type) {
        if (startup()) s = socket(AF_INET, type, 0);
    }
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    ~Socket() {
        if (s != INVALID_SOCKET) closesocket(s);
    }
    bool ok() const { return s != INVALID_SOCKET; }
    bool wait(bool write, uint32_t ms) const {
        fd_set set;
        FD_ZERO(&set);
        FD_SET(s, &set);
        fd_set err = set;
        timeval t{static_cast<long>(ms / 1000), static_cast<long>(ms % 1000) * 1000};
        const int n = select(0, write ? nullptr : &set, write ? &set : nullptr, &err, &t);
        return n > 0 && FD_ISSET(s, &set) && !FD_ISSET(s, &err);
    }
};

// One UDP question to IP:PORT, asked again after 250 and 500 ms; only an answer from there counts.
template <class Good>
bool ask(uint32_t ip, uint16_t port, const std::vector<uint8_t>& question, Good&& good, const std::atomic<bool>* cancel) {
    Socket s(SOCK_DGRAM);
    if (!s.ok()) return false;
    const sockaddr_in to = sockOf(ip, port);
    for (const uint32_t wait : {250u, 500u}) {
        if (stopped(cancel)) return false;
        sendto(s.s, reinterpret_cast<const char*>(question.data()), static_cast<int>(question.size()), 0,
               reinterpret_cast<const sockaddr*>(&to), sizeof(to));
        const ULONGLONG until = GetTickCount64() + wait;
        for (ULONGLONG t = GetTickCount64(); t < until; t = GetTickCount64()) {
            if (!s.wait(false, static_cast<uint32_t>(until - t))) break;
            uint8_t buf[64];
            sockaddr_in from{};
            int len = sizeof(from);
            const int n = recvfrom(s.s, reinterpret_cast<char*>(buf), sizeof(buf), 0, reinterpret_cast<sockaddr*>(&from), &len);
            if (n < 0) {
                if (WSAGetLastError() == WSAECONNRESET) return false;  // nothing listens there
                break;
            }
            if (from.sin_addr.s_addr == to.sin_addr.s_addr && from.sin_port == to.sin_port &&
                good(buf, static_cast<size_t>(n)))
                return true;
        }
    }
    return false;
}

bool tryNatPmp(const PortMapOptions& o, uint16_t port, uint32_t lease, const std::atomic<bool>* cancel,
               PortMapping& out) {
    const std::vector<uint32_t> gateways = o.gateways.empty() ? defaultGateways() : o.gateways;
    for (const uint32_t gw : gateways) {
        uint16_t external = 0;
        uint32_t granted = 0;
        const bool mapped = ask(gw, o.natpmpPort, nat::pmpMapRequest(port, port, lease), [&](const uint8_t* d, size_t n) {
            uint16_t in = 0;
            return nat::pmpMapResponse(d, n, in, external, granted) && in == port && external != 0;
        }, cancel);
        if (!mapped) continue;
        out.method = PortMapping::Method::NatPmp;
        out.internalPort = port;
        out.externalPort = external;
        out.lease = granted;
        out.gateway = gw;
        out.gatewayPort = o.natpmpPort;
        uint32_t ip = 0;
        ask(gw, o.natpmpPort, nat::pmpAddressRequest(),
            [&](const uint8_t* d, size_t n) { return nat::pmpAddressResponse(d, n, ip); }, cancel);
        out.externalIp = ip;
        out.note = "NAT-PMP: " + nat::ipv4Text(gw) + " forwards port " + std::to_string(external);
        return true;
    }
    return false;
}

// One HTTP request to URL: the whole answer (up to kMaxHttp), or false.
bool http(const nat::Url& url, const std::string& request, uint32_t timeoutMs, int& status, std::string& body) {
    Socket s(SOCK_STREAM);
    if (!s.ok()) return false;
    u_long nb = 1;
    ioctlsocket(s.s, FIONBIO, &nb);
    const sockaddr_in to = sockOf(url.ip, url.port);
    const ULONGLONG until = GetTickCount64() + timeoutMs;
    if (connect(s.s, reinterpret_cast<const sockaddr*>(&to), sizeof(to)) != 0 &&
        (WSAGetLastError() != WSAEWOULDBLOCK || !s.wait(true, timeoutMs)))
        return false;
    for (size_t sent = 0; sent < request.size();) {
        const int n = send(s.s, request.data() + sent, static_cast<int>(request.size() - sent), 0);
        if (n > 0) sent += static_cast<size_t>(n);
        else if (WSAGetLastError() != WSAEWOULDBLOCK || !s.wait(true, 200)) return false;
        if (GetTickCount64() > until) return false;
    }
    std::string raw;
    for (ULONGLONG t = GetTickCount64(); t < until; t = GetTickCount64()) {
        if (!s.wait(false, static_cast<uint32_t>(until - t))) break;
        char buf[4096];
        const int n = recv(s.s, buf, sizeof(buf), 0);
        if (n == 0) break;  // closed: that was all
        if (n < 0) {
            if (WSAGetLastError() == WSAEWOULDBLOCK) continue;
            break;
        }
        raw.append(buf, static_cast<size_t>(n));
        if (raw.size() > nat::kMaxHttp) return false;
        // A router that keeps the line open: stop once Content-Length is in.
        const size_t head = raw.find("\r\n\r\n");
        if (head == std::string::npos) continue;
        std::string h = raw.substr(0, head);
        for (char& c : h) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
        const size_t at = h.find("content-length:");
        if (at == std::string::npos) continue;
        const unsigned long long length = std::strtoull(h.c_str() + at + 15, nullptr, 10);
        if (raw.size() - head - 4 >= length) break;
    }
    return nat::httpAnswer(raw, status, body);
}

struct Igd {
    nat::Url control;
    std::string type;
    uint32_t internalIp = 0;
};

// SSDP: the descriptions the routers name, then the WAN connection service in one of them.
bool findIgd(const PortMapOptions& o, const std::atomic<bool>* cancel, Igd& out) {
    const Addr ssdp = o.ssdp ? o.ssdp : makeAddr(0xEFFFFFFAu, 1900);
    Socket s(SOCK_DGRAM);
    if (!s.ok()) return false;
    // Multicast leaves by one adapter only: the one towards the default gateway.
    const std::vector<uint32_t> gateways = defaultGateways();
    if ((addrIp(ssdp) >> 28) == 0xE && !gateways.empty()) {
        in_addr via{};
        via.s_addr = htonl(sourceIpFor(makeAddr(gateways[0], 9)));
        if (via.s_addr) setsockopt(s.s, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&via), sizeof(via));
    }
    const sockaddr_in to = sockOf(addrIp(ssdp), addrPort(ssdp));
    for (const char* target : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1",
                               "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
                               "urn:schemas-upnp-org:service:WANIPConnection:1"}) {
        const std::string q = nat::ssdpSearch(target);
        sendto(s.s, q.data(), static_cast<int>(q.size()), 0, reinterpret_cast<const sockaddr*>(&to), sizeof(to));
    }
    std::vector<std::string> tried;
    const ULONGLONG until = GetTickCount64() + o.timeoutMs;
    for (ULONGLONG t = GetTickCount64(); t < until && tried.size() < 4; t = GetTickCount64()) {
        if (stopped(cancel)) return false;
        if (!s.wait(false, static_cast<uint32_t>(std::min<ULONGLONG>(until - t, 200)))) continue;
        char buf[2048];
        sockaddr_in from{};
        int len = sizeof(from);
        const int n = recvfrom(s.s, buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&from), &len);
        if (n <= 0) continue;
        std::string location;
        nat::Url url;
        const uint32_t sender = ntohl(from.sin_addr.s_addr);
        // Only a router in this network, and only its own description: a location elsewhere is not followed.
        if (!nat::ssdpLocation(std::string(buf, static_cast<size_t>(n)), location) || !nat::parseUrl(location, url) ||
            url.ip != sender || !isPrivateV4(sender) || std::find(tried.begin(), tried.end(), location) != tried.end())
            continue;
        tried.push_back(location);
        const std::string get = "GET " + url.path + " HTTP/1.1\r\nHOST: " + nat::ipv4Text(url.ip) + ":" +
                                std::to_string(url.port) + "\r\nConnection: close\r\n\r\n";
        int status = 0;
        std::string body;
        nat::IgdService service;
        if (!http(url, get, o.timeoutMs, status, body) || status != 200 || !nat::findWanService(body, service) ||
            !nat::controlUrl(body, url, service, out.control))
            continue;
        out.type = service.type;
        out.internalIp = sourceIpFor(makeAddr(out.control.ip, out.control.port));
        if (out.internalIp) return true;
    }
    return false;
}

bool soap(const nat::Url& url, const std::string& type, const std::string& action, const std::string& args,
          uint32_t timeoutMs, int& status, std::string& body) {
    return http(url, nat::soapRequest(url, type, action, args), timeoutMs, status, body);
}

bool tryUpnp(const PortMapOptions& o, uint16_t port, uint32_t lease, const std::atomic<bool>* cancel, PortMapping& out) {
    Igd igd;
    if (!findIgd(o, cancel, igd)) {
        out.note = "no UPnP router answered";
        return false;
    }
    uint16_t external = port;
    uint32_t use = lease;
    for (int attempt = 0; attempt < 5; attempt++) {
        if (stopped(cancel)) return false;
        int status = 0;
        std::string body;
        if (!soap(igd.control, igd.type, "AddPortMapping", nat::addMappingArgs(external, port, igd.internalIp, use),
                  o.timeoutMs, status, body)) {
            out.note = "the router did not answer AddPortMapping";
            return false;
        }
        if (status == 200) {
            out.method = PortMapping::Method::Upnp;
            out.internalPort = port;
            out.externalPort = external;
            out.lease = use;
            out.control = igd.control;
            out.serviceType = igd.type;
            std::string text;
            if (soap(igd.control, igd.type, "GetExternalIPAddress", "", o.timeoutMs, status, body) && status == 200 &&
                nat::xmlText(body, "NewExternalIPAddress", text))
                nat::parseIpv4(text, out.externalIp);
            out.note = "UPnP: the router forwards port " + std::to_string(external);
            return true;
        }
        std::string code;
        nat::xmlText(body, "errorCode", code);
        if (code == "725" && use) use = 0;            // only permanent leases
        else if (code == "718" || code == "501") external++;  // the port is someone else's
        else {
            out.note = "the router refused the mapping (UPnP error " + (code.empty() ? std::to_string(status) : code) + ")";
            return false;
        }
    }
    out.note = "the router refused every port tried";
    return false;
}

}  // namespace

PortMapping mapPort(const PortMapOptions& o, uint16_t port, uint32_t lease, const std::atomic<bool>* cancel) {
    PortMapping m;
    if (!port || !startup()) return m;
    if (o.natpmp && !stopped(cancel) && tryNatPmp(o, port, lease, cancel, m)) return m;
    if (o.upnp && !stopped(cancel) && tryUpnp(o, port, lease, cancel, m)) return m;
    if (m.note.empty()) m.note = "the router did not open the port";
    return m;
}

bool unmapPort(const PortMapping& m, uint32_t timeoutMs) {
    if (m.method == PortMapping::Method::NatPmp) {
        uint16_t external = 0;
        uint32_t lifetime = 1;
        return ask(m.gateway, m.gatewayPort, nat::pmpMapRequest(m.internalPort, 0, 0), [&](const uint8_t* d, size_t n) {
            uint16_t in = 0;
            return nat::pmpMapResponse(d, n, in, external, lifetime) && in == m.internalPort;
        }, nullptr);
    }
    if (m.method == PortMapping::Method::Upnp) {
        int status = 0;
        std::string body;
        return soap(m.control, m.serviceType, "DeletePortMapping", nat::deleteMappingArgs(m.externalPort), timeoutMs,
                    status, body) &&
               status == 200;
    }
    return false;
}

}  // namespace luzlink
