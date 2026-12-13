#include "luzlink/nat.h"

#include <cstdio>
#include <cstring>

#include "luzlink/udp.h"

namespace luzlink::nat {

namespace {

constexpr uint32_t kCookie = 0x2112A442u;

uint16_t be16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3];
}
void put16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v >> 8));
    out.push_back(static_cast<uint8_t>(v));
}
void put32(std::vector<uint8_t>& out, uint32_t v) {
    put16(out, static_cast<uint16_t>(v >> 16));
    put16(out, static_cast<uint16_t>(v));
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
std::string lowered(std::string s) {
    for (char& c : s) c = lower(c);
    return s;
}
std::string trimmed(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && static_cast<unsigned char>(s[a]) <= 32) a++;
    while (b > a && static_cast<unsigned char>(s[b - 1]) <= 32) b--;
    return s.substr(a, b - a);
}

// The next opening tag named TAG (with any "prefix:") from FROM; CONTENT is where its text starts.
size_t findTag(const std::string& xml, const std::string& tag, size_t from, size_t& content) {
    for (size_t at = xml.find('<', from); at != std::string::npos; at = xml.find('<', at + 1)) {
        size_t n = at + 1;
        size_t end = n;
        while (end < xml.size() && xml[end] != '>' && xml[end] != '/' && static_cast<unsigned char>(xml[end]) > 32) end++;
        const size_t colon = xml.rfind(':', end ? end - 1 : 0);
        if (colon != std::string::npos && colon >= n && colon < end) n = colon + 1;
        if (end - n != tag.size() || xml.compare(n, tag.size(), tag) != 0) continue;
        const size_t close = xml.find('>', end);
        if (close == std::string::npos) return std::string::npos;
        if (xml[close - 1] == '/') continue;  // <tag/>: nothing inside
        content = close + 1;
        return at;
    }
    return std::string::npos;
}

bool textFrom(const std::string& xml, const std::string& tag, size_t from, size_t limit, std::string& out) {
    size_t content = 0;
    const size_t at = findTag(xml, tag, from, content);
    if (at == std::string::npos || at >= limit) return false;
    const size_t end = xml.find('<', content);
    if (end == std::string::npos) return false;
    out = trimmed(xml.substr(content, end - content));
    return true;
}

}  // namespace

std::vector<uint8_t> stunRequest(const StunId& id) {
    std::vector<uint8_t> out;
    put16(out, 0x0001);  // Binding request
    put16(out, 0);       // no attributes
    put32(out, kCookie);
    out.insert(out.end(), id.begin(), id.end());
    return out;
}

bool isStun(const uint8_t* data, size_t n) { return data && n >= 20 && (data[0] & 0xC0) == 0 && be32(data + 4) == kCookie; }

bool stunResponse(const uint8_t* data, size_t n, const StunId& id, Addr& mapped) {
    if (!isStun(data, n) || n > 1200 || be16(data) != 0x0101 || std::memcmp(data + 8, id.data(), id.size()) != 0)
        return false;
    const size_t length = be16(data + 2);
    if (length + 20 != n) return false;
    Addr plain = 0;
    for (size_t at = 20; at + 4 <= n;) {
        const uint16_t type = be16(data + at);
        const size_t len = be16(data + at + 2);
        const uint8_t* v = data + at + 4;
        if (at + 4 + len > n) return false;
        if ((type == 0x0020 || type == 0x8020 || type == 0x0001) && len >= 8) {  // XOR-MAPPED- and MAPPED-ADDRESS
            const bool xored = type != 0x0001;
            const uint16_t port = static_cast<uint16_t>(be16(v + 2) ^ (xored ? kCookie >> 16 : 0));
            Addr a = 0;
            if (v[1] == 1) {
                const uint32_t ip = be32(v + 4) ^ (xored ? kCookie : 0);
                if (ip && port) a = makeAddr(ip, port);
            } else if (v[1] == 2 && len >= 20) {
                uint8_t ip6[16];
                std::memcpy(ip6, v + 4, 16);
                if (xored) {  // with the cookie and then the transaction id
                    uint8_t key[16];
                    for (int i = 0; i < 4; i++) key[i] = static_cast<uint8_t>(kCookie >> (24 - 8 * i));
                    std::memcpy(key + 4, id.data(), id.size());
                    for (int i = 0; i < 16; i++) ip6[i] ^= key[i];
                }
                if (port) a = internAddr6(ip6, port);
            }
            if (a && xored) {
                mapped = a;
                return true;
            }
            if (a) plain = a;  // an old server: used unless a XORed one follows
        }
        at += 4 + ((len + 3) & ~size_t{3});
    }
    if (!plain) return false;
    mapped = plain;
    return true;
}

std::vector<uint8_t> pmpAddressRequest() { return {0, 0}; }

std::vector<uint8_t> pmpMapRequest(uint16_t internalPort, uint16_t externalPort, uint32_t lifetime) {
    std::vector<uint8_t> out{0, 1, 0, 0};  // version 0, map UDP, reserved
    put16(out, internalPort);
    put16(out, externalPort);
    put32(out, lifetime);
    return out;
}

bool pmpAddressResponse(const uint8_t* data, size_t n, uint32_t& ip) {
    if (!data || n < 12 || data[0] != 0 || data[1] != 128 || be16(data + 2) != 0) return false;
    ip = be32(data + 8);
    return ip != 0;
}

bool pmpMapResponse(const uint8_t* data, size_t n, uint16_t& internalPort, uint16_t& externalPort, uint32_t& lifetime) {
    if (!data || n < 16 || data[0] != 0 || data[1] != 129 || be16(data + 2) != 0) return false;
    internalPort = be16(data + 8);
    externalPort = be16(data + 10);
    lifetime = be32(data + 12);
    return internalPort != 0;
}

std::string ssdpSearch(const std::string& target) {
    return "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: " + target +
           "\r\n\r\n";
}

bool ssdpLocation(const std::string& answer, std::string& url) {
    if (answer.size() > kMaxHttp || answer.compare(0, 9, "HTTP/1.1 ") != 0 || answer.compare(9, 3, "200") != 0)
        return false;
    for (size_t at = answer.find("\r\n"); at != std::string::npos; at = answer.find("\r\n", at + 2)) {
        const size_t line = at + 2;
        const size_t end = answer.find("\r\n", line);
        const std::string h = answer.substr(line, end == std::string::npos ? std::string::npos : end - line);
        if (h.size() > 9 && lowered(h.substr(0, 9)) == "location:") {
            url = trimmed(h.substr(9));
            return !url.empty();
        }
    }
    return false;
}

bool parseIpv4(const std::string& text, uint32_t& ip) {
    unsigned a = 0, b = 0, c = 0, d = 0;
    char extra = 0;
    if (text.size() > 15 || sscanf_s(text.c_str(), "%3u.%3u.%3u.%3u%c", &a, &b, &c, &d, &extra, 1) != 4) return false;
    if (a > 255 || b > 255 || c > 255 || d > 255) return false;
    ip = a << 24 | b << 16 | c << 8 | d;
    return true;
}

std::string ipv4Text(uint32_t ip) {
    char b[16];
    std::snprintf(b, sizeof(b), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
    return b;
}

bool parseUrl(const std::string& url, Url& out) {
    if (url.size() > 512 || url.size() < 8 || lowered(url.substr(0, 7)) != "http://") return false;
    for (char c : url)
        if (static_cast<unsigned char>(c) <= 32 || c == 127) return false;  // nothing that could split a header
    const size_t slash = url.find('/', 7);
    std::string host = url.substr(7, slash == std::string::npos ? std::string::npos : slash - 7);
    Url u;
    const size_t colon = host.find(':');
    if (colon != std::string::npos) {
        unsigned p = 0;
        for (size_t i = colon + 1; i < host.size(); i++) {
            if (host[i] < '0' || host[i] > '9' || p > 65535) return false;
            p = p * 10 + static_cast<unsigned>(host[i] - '0');
        }
        if (!p || p > 65535) return false;
        u.port = static_cast<uint16_t>(p);
        host.resize(colon);
    }
    if (!parseIpv4(host, u.ip) || !u.ip) return false;
    u.path = slash == std::string::npos ? "/" : url.substr(slash);
    out = u;
    return true;
}

bool findWanService(const std::string& xml, IgdService& out) {
    if (xml.size() > kMaxHttp) return false;
    size_t content = 0;
    for (size_t at = findTag(xml, "service", 0, content); at != std::string::npos;
         at = findTag(xml, "service", at + 1, content)) {
        const size_t end = xml.find("service>", content);  // its closing tag
        IgdService s;
        if (!textFrom(xml, "serviceType", content, end, s.type) || !textFrom(xml, "controlURL", content, end, s.control))
            continue;
        if (s.type.rfind("urn:schemas-upnp-org:service:WANIPConnection:", 0) != 0 &&
            s.type.rfind("urn:schemas-upnp-org:service:WANPPPConnection:", 0) != 0)
            continue;
        if (s.type.size() > 80 || s.control.empty() || s.control.size() > 256) continue;
        out = s;
        return true;
    }
    return false;
}

bool controlUrl(const std::string& xml, const Url& description, const IgdService& service, Url& out) {
    Url base = description;
    std::string urlBase;
    Url named;
    if (xmlText(xml, "URLBase", urlBase) && parseUrl(urlBase, named) && named.ip == description.ip) base = named;
    if (service.control.rfind("http://", 0) == 0) {
        Url u;
        if (!parseUrl(service.control, u) || u.ip != description.ip) return false;  // never another machine
        out = u;
        return true;
    }
    for (char c : service.control)
        if (static_cast<unsigned char>(c) <= 32 || c == 127) return false;
    out = base;
    out.path = service.control[0] == '/' ? service.control : "/" + service.control;
    return true;
}

std::string soapRequest(const Url& url, const std::string& serviceType, const std::string& action,
                        const std::string& args) {
    const std::string body =
        "<?xml version=\"1.0\"?>\r\n"
        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body>"
        "<u:" + action + " xmlns:u=\"" + serviceType + "\">" + args + "</u:" + action + "></s:Body></s:Envelope>\r\n";
    return "POST " + url.path + " HTTP/1.1\r\nHOST: " + ipv4Text(url.ip) + ":" + std::to_string(url.port) +
           "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + serviceType + "#" + action +
           "\"\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
}

std::string addMappingArgs(uint16_t externalPort, uint16_t internalPort, uint32_t internalIp, uint32_t lease) {
    return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(externalPort) +
           "</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>" + std::to_string(internalPort) +
           "</NewInternalPort><NewInternalClient>" + ipv4Text(internalIp) +
           "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>LuzLink"
           "</NewPortMappingDescription><NewLeaseDuration>" + std::to_string(lease) + "</NewLeaseDuration>";
}

std::string deleteMappingArgs(uint16_t externalPort) {
    return "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(externalPort) +
           "</NewExternalPort><NewProtocol>UDP</NewProtocol>";
}

bool httpAnswer(const std::string& raw, int& status, std::string& body) {
    if (raw.size() < 12 || raw.size() > kMaxHttp || raw.compare(0, 7, "HTTP/1.") != 0) return false;
    const size_t sp = raw.find(' ');
    const size_t headers = raw.find("\r\n\r\n");
    if (sp == std::string::npos || headers == std::string::npos || sp + 3 >= headers) return false;
    status = 0;
    for (size_t i = sp + 1; i < sp + 4; i++) {
        if (raw[i] < '0' || raw[i] > '9') return false;
        status = status * 10 + (raw[i] - '0');
    }
    const std::string head = lowered(raw.substr(0, headers));
    body = raw.substr(headers + 4);
    if (head.find("transfer-encoding: chunked") == std::string::npos) return true;
    std::string joined;
    size_t at = 0;
    for (;;) {
        const size_t eol = body.find("\r\n", at);
        if (eol == std::string::npos) return false;
        size_t n = 0, digits = 0;
        for (size_t i = at; i < eol && body[i] != ';'; i++, digits++) {
            const char c = lower(body[i]);
            const int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (v < 0 || digits > 6) return false;
            n = n * 16 + static_cast<size_t>(v);
        }
        if (!digits) return false;
        if (n == 0) break;
        if (n > body.size() - eol - 2) return false;
        joined.append(body, eol + 2, n);
        at = eol + 2 + n + 2;
        if (at > body.size()) return false;
    }
    body = std::move(joined);
    return true;
}

bool xmlText(const std::string& xml, const std::string& tag, std::string& out) {
    return xml.size() <= kMaxHttp && textFrom(xml, tag, 0, std::string::npos, out);
}

}  // namespace luzlink::nat
