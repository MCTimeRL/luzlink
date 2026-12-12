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

    void send(uint32_t nowMs, const std::vector<uint8_t>& packet);
    // The next packet due by NOW, oldest due first; false when none is.
    bool receive(uint32_t nowMs, std::vector<uint8_t>& out);

    void setProfile(NetProfile p) { profile_ = p; }
    const NetProfile& profile() const { return profile_; }
    void clear() { queue_ = {}; }
    uint32_t sent() const { return sent_; }
    uint32_t lost() const { return lost_; }

private:
    struct InFlight {
        uint32_t due;
        uint32_t order;
        std::vector<uint8_t> data;
        bool operator>(const InFlight& o) const {
            const int32_t d = static_cast<int32_t>(due - o.due);
            return d != 0 ? d > 0 : order > o.order;
        }
    };
    uint32_t next();  // xorshift32

    NetProfile profile_;
    uint32_t rng_;
    uint32_t order_ = 0, sent_ = 0, lost_ = 0;
    std::priority_queue<InFlight, std::vector<InFlight>, std::greater<InFlight>> queue_;
};

}  // namespace luzlink
