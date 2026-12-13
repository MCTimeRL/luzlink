// LuzLink core: what gets through a home router (S1.10, docs/verbinden.md). STUN (RFC 5389, Binding only), NAT-PMP
// (RFC 6886), and the parts of UPnP IGD LuzLink needs (SSDP search, the device description, three SOAP calls). Pure:
// text and bytes in, values out. Everything comes from the network and is untrusted: sizes are capped, reads checked.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/path.h"

namespace luzlink::nat {

// ---- STUN -----------------------------------------------------------------------------------------------------------

using StunId = std::array<uint8_t, 12>;
std::vector<uint8_t> stunRequest(const StunId& id);
// A packet on the game's socket that is STUN (its magic cookie), so the link never sees it.
bool isStun(const uint8_t* data, size_t n);
// A Binding success for ID: the address the server saw. A v6 one is interned (udp.h).
bool stunResponse(const uint8_t* data, size_t n, const StunId& id, Addr& mapped);

// ---- NAT-PMP --------------------------------------------------------------------------------------------------------

constexpr uint16_t kNatPmpPort = 5351;
std::vector<uint8_t> pmpAddressRequest();
std::vector<uint8_t> pmpMapRequest(uint16_t internalPort, uint16_t externalPort, uint32_t lifetime);  // UDP
// False on anything else than a success answer of that kind.
bool pmpAddressResponse(const uint8_t* data, size_t n, uint32_t& ip);
bool pmpMapResponse(const uint8_t* data, size_t n, uint16_t& internalPort, uint16_t& externalPort, uint32_t& lifetime);

// ---- UPnP IGD -------------------------------------------------------------------------------------------------------

constexpr size_t kMaxHttp = 64 * 1024;

std::string ssdpSearch(const std::string& target);  // the M-SEARCH datagram for one search target
// The LOCATION header of a "200 OK" answer.
bool ssdpLocation(const std::string& answer, std::string& url);

struct Url {
    uint32_t ip = 0;  // only literal IPv4 addresses: a router never needs a name
    uint16_t port = 80;
    std::string path = "/";
};
bool parseUrl(const std::string& url, Url& out);  // http only

struct IgdService {
    std::string type;     // urn:schemas-upnp-org:service:WANIPConnection:1 …
    std::string control;  // the control URL as written (absolute, or a path)
};
// The WAN connection service in a device description; false when there is none.
bool findWanService(const std::string& xml, IgdService& out);
// The control URL of SERVICE against the description's URL (and its URLBase, if it names the same host).
bool controlUrl(const std::string& xml, const Url& description, const IgdService& service, Url& out);

// The HTTP request (headers and body) of a SOAP call: ARGS are already XML.
std::string soapRequest(const Url& url, const std::string& serviceType, const std::string& action,
                        const std::string& args);
std::string addMappingArgs(uint16_t externalPort, uint16_t internalPort, uint32_t internalIp, uint32_t lease);
std::string deleteMappingArgs(uint16_t externalPort);
// The status of an HTTP answer and its body (chunked too). False when it is not one.
bool httpAnswer(const std::string& raw, int& status, std::string& body);
// The text of <TAG> (any namespace prefix), e.g. NewExternalIPAddress or errorCode.
bool xmlText(const std::string& xml, const std::string& tag, std::string& out);

bool parseIpv4(const std::string& text, uint32_t& ip);
std::string ipv4Text(uint32_t ip);

}  // namespace luzlink::nat
