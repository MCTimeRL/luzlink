// LuzLink core: how often what is sent (S1.8, docs/bandbreite.md). No sockets, no clock of its own: the plugin
// hands in the time and the link's measurements, so all of it is tested offline.
//
// Every kind of state has a channel with a rate by its importance: your own figure 30 Hz, the car you drive 30 Hz,
// things near you 20 Hz, far ones 2 Hz, the world once a second. One factor (scale) slows them all together:
// - congestion control: loss over 3 % or a round trip 150 ms above the best one seen means the line is full: the
//   rates drop to 70 % (at most once a second); a quiet second brings back 10 %, up to all of it. Never under 25 %,
//   and no channel under its least rate (your figure 10 Hz).
// - an upload cap (kB/s, 0: none): the link's state budget (Link::setStateBudget); what does not fit in a frame waits
//   for the next one, the less important first (Link: priorities).
#pragma once
#include <array>
#include <cstdint>

namespace luzlink {

enum class Channel : uint8_t { Self, Vehicle, Combat, Near, Far, World, Count };

// The priority a channel's states go with (Link::send): lower is more important, sent first when space runs out.
uint8_t priorityOf(Channel c);

class Pacer {
public:
    struct Rate {
        float hz, minHz;
    };
    static constexpr float kMinScale = 0.25f;
    static constexpr float kLossLimit = 0.03f;
    static constexpr float kRttRise = 150.f;  // ms over the best round trip
    static constexpr float kMinRttCeiling = 180.f;  // never treat low-latency LAN blips (< 180 ms) as congestion

    Pacer();
    // Your own figure's full rate (the [ghost] hz setting), the cap in bytes a second (0: none).
    void configure(float selfHz, uint32_t capBps);
    // Once a frame: the link's loss and round trip (0: none measured yet). Adjusts the scale.
    void observe(float loss, float rttMs, uint32_t now);
    // True when CHANNEL's next state is due (and takes the slot). Not due before the start, then at its rate.
    bool due(Channel c, uint32_t now);
    float hz(Channel c) const;  // the current rate
    float scale() const { return scale_; }
    bool congested() const { return congested_; }
    uint32_t capBps() const { return cap_; }
    uint32_t slowdowns() const { return slowdowns_; }
    void reset();

    // A shared thing's rate by its distance from you: 20 Hz within 50 m, 2 Hz from 300 m, in between straight.
    static float rateFor(float metres);

private:
    std::array<Rate, static_cast<size_t>(Channel::Count)> rates_{};
    std::array<uint32_t, static_cast<size_t>(Channel::Count)> next_{};
    float scale_ = 1.f, bestRtt_ = 0;
    bool congested_ = false;
    uint32_t cap_ = 0, lastCut_ = 0, lastGrow_ = 0, slowdowns_ = 0;
};

}  // namespace luzlink
