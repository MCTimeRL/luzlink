// LuzLink core: a pretend network for tests and for the ghost in game. Packets arrive after a lag plus jitter, some
// never, and with jitter some overtake others, as on a real line. Deterministic (seeded), so a test fails the same
// way every time.
#pragma once
#include <cstdint>
#include <queue>
#include <vector>

namespace luzlink {

struct NetProfile {
    const char* name;
    uint32_t lagMs;     // one way
    uint32_t jitterMs;  // up to this much more, evenly spread
    float loss;         // 0..1
    float dup = 0.f;    // 0..1: chance a packet arrives twice (S1.9)
};

// The ghost's profiles: from a perfect line to a poor one.
inline constexpr NetProfile kNetProfiles[] = {
    {"perfect", 0, 0, 0.f},
    {"LAN", 2, 2, 0.f},
    {"DSL", 30, 15, 0.01f},
    {"far", 90, 40, 0.03f},
    {"poor", 180, 120, 0.10f},
};
inline constexpr int kNetProfileCount = sizeof(kNetProfiles) / sizeof(kNetProfiles[0]);

class SimNet {
public:
    explicit SimNet(NetProfile p = kNetProfiles[0], uint32_t seed = 0x2545F491u) : profile_(p), rng_(seed ? seed : 1) {}

    void send(uint32_t nowMs, const std::vector<uint8_t>& packet) { sendTagged(nowMs, 0, packet); }
    // The next packet due by NOW, oldest due first; false when none is.
    bool receive(uint32_t nowMs, std::vector<uint8_t>& out) {
        uint64_t ignored = 0;
        return receiveTagged(nowMs, ignored, out);
    }
    // S1.9: tagged variants carry an address (e.g. Addr) alongside the bytes, for UDP simulation in fakepeer and plugin.
    void sendTagged(uint32_t nowMs, uint64_t tag, const std::vector<uint8_t>& packet);
    bool receiveTagged(uint32_t nowMs, uint64_t& tag, std::vector<uint8_t>& out);

    void setProfile(NetProfile p) { profile_ = p; }
    const NetProfile& profile() const { return profile_; }
    void setSeed(uint32_t seed) { rng_ = seed ? seed : 1; }
    // S1.9: periodic total outages (every EVERY_MS of normal traffic, drop all packets for FOR_MS). 0 disables.
    void setBlackout(uint32_t everyMs, uint32_t forMs, uint32_t startMs = 0) {
        blackoutEvery_ = everyMs;
        blackoutFor_ = forMs;
        blackoutStart_ = startMs;
    }
    void setManualBlackout(bool on) { manualBlackout_ = on; }
    bool inBlackout(uint32_t nowMs) const;
    void clear() { queue_ = {}; }
    void resetStats() { sent_ = lost_ = duped_ = blacked_ = 0; }
    uint32_t sent() const { return sent_; }
    uint32_t lost() const { return lost_; }
    uint32_t duplicated() const { return duped_; }
    uint32_t blackedOut() const { return blacked_; }

private:
    struct InFlight {
        uint32_t due;
        uint32_t order;
        uint64_t tag;
        std::vector<uint8_t> data;
        bool operator>(const InFlight& o) const {
            const int32_t d = static_cast<int32_t>(due - o.due);
            return d != 0 ? d > 0 : order > o.order;
        }
    };
    uint32_t next();  // xorshift32

    NetProfile profile_;
    uint32_t rng_;
    uint32_t order_ = 0, sent_ = 0, lost_ = 0, duped_ = 0, blacked_ = 0;
    uint32_t blackoutEvery_ = 0, blackoutFor_ = 0, blackoutStart_ = 0;
    bool manualBlackout_ = false;
    std::priority_queue<InFlight, std::vector<InFlight>, std::greater<InFlight>> queue_;
};

}  // namespace luzlink
