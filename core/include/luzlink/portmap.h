// LuzLink core: asks the home router to forward the host's UDP port (S1.10): NAT-PMP first (one packet), then
// UPnP IGD (SSDP search, the device description, SOAP). BLOCKING: for a worker thread, never the script fiber.
// Only the router in this network is spoken to: an answer that names another machine is not followed.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/nat.h"

namespace luzlink {

constexpr uint32_t kMappingLeaseSec = 3600;

struct PortMapOptions {
    bool upnp = true, natpmp = true;
    Addr ssdp = 0;                   // where the SSDP search goes; 0: the standard 239.255.255.250:1900
    std::vector<uint32_t> gateways;  // for NAT-PMP; empty: this PC's default gateways
    uint16_t natpmpPort = nat::kNatPmpPort;
    uint32_t timeoutMs = 2000;  // for each step
};

struct PortMapping {
    enum class Method : uint8_t { None, NatPmp, Upnp };
    Method method = Method::None;
    uint16_t internalPort = 0, externalPort = 0;
    uint32_t externalIp = 0;  // 0 unknown
    uint32_t lease = 0;       // seconds; 0: until removed (or the router restarts)
    std::string note;         // what happened, for the log
    // To take it back.
    uint32_t gateway = 0;
    uint16_t gatewayPort = 0;
    nat::Url control;
    std::string serviceType;
    bool ok() const { return method != Method::None; }
    const char* name() const { return method == Method::NatPmp ? "NAT-PMP" : method == Method::Upnp ? "UPnP" : "none"; }
};

// Forwards PORT (this PC's UDP port) for LEASE seconds. CANCEL (may be null) gives up between steps.
PortMapping mapPort(const PortMapOptions& o, uint16_t port, uint32_t lease, const std::atomic<bool>* cancel);
bool unmapPort(const PortMapping& m, uint32_t timeoutMs = 2000);

}  // namespace luzlink
