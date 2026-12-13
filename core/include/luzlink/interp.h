// LuzLink core: buffering and blending what the other player sent, so their puppet moves smoothly although the
// packets come late, unevenly and sometimes not at all.
//
// The puppet is drawn a little in the past (the playout delay, ~100 ms over the network): then there are nearly always
// two samples around the moment drawn, and it is blended between them. Past the newest sample it is extrapolated for a
// short while along the velocity, then held.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "luzlink/state.h"

namespace luzlink {

// Signed difference of two wrapping millisecond timers (GET_GAME_TIMER wraps after 24 days).
inline int32_t timeDiff(uint32_t a, uint32_t b) { return static_cast<int32_t>(a - b); }

enum class Sample : uint8_t {
    Empty,         // nothing received yet
    Interpolated,  // between two samples
    Extrapolated,  // past the newest, along its velocity
    Held,          // past the newest for too long: its position, velocity zero
    Early,         // before the oldest kept sample: the oldest
};

// The blends, one per state type (interp.cpp). T in 0..1 between A and B, DT the seconds between them.
PedState blend(const PedState& a, const PedState& b, float t, float dt);
VehicleState blend(const VehicleState& a, const VehicleState& b, float t, float dt);
// SECONDS past S along its velocity.
PedState extrapolate(const PedState& s, float seconds);
VehicleState extrapolate(const VehicleState& s, float seconds);
PedState hold(const PedState& s);
VehicleState hold(const VehicleState& s);

template <class S>
class StateBuffer {
public:
    static constexpr size_t kCapacity = 64;  // ~2 s at 30 Hz

    // Keeps the samples ordered by time; a duplicate time is dropped (false), as is one older than everything kept
    // when the buffer is full.
    bool push(const S& s) {
        auto it = std::lower_bound(items_.begin(), items_.end(), s,
                                   [](const S& a, const S& b) { return timeDiff(a.timeMs, b.timeMs) < 0; });
        if (it != items_.end() && it->timeMs == s.timeMs) return false;
        if (items_.size() >= kCapacity) {
            if (it == items_.begin()) return false;
            items_.erase(items_.begin());
            it = std::lower_bound(items_.begin(), items_.end(), s,
                                  [](const S& a, const S& b) { return timeDiff(a.timeMs, b.timeMs) < 0; });
        }
        items_.insert(it, s);
        return true;
    }

    // The state at sender time T.
    Sample sample(uint32_t t, S& out, uint32_t maxExtrapolateMs = 250) const {
        if (items_.empty()) return Sample::Empty;
        const S& first = items_.front();
        const S& last = items_.back();
        if (timeDiff(t, first.timeMs) < 0) {
            out = first;
            return Sample::Early;
        }
        const int32_t past = timeDiff(t, last.timeMs);
        if (past >= 0) {
            if (past <= static_cast<int32_t>(maxExtrapolateMs)) {
                out = extrapolate(last, past / 1000.f);
                return past == 0 ? Sample::Interpolated : Sample::Extrapolated;
            }
            out = hold(extrapolate(last, maxExtrapolateMs / 1000.f));
            return Sample::Held;
        }
        // First sample later than T; the one before it is at or before T.
        auto hi = std::upper_bound(items_.begin(), items_.end(), t,
                                   [](uint32_t v, const S& s) { return timeDiff(v, s.timeMs) < 0; });
        const S& b = *hi;
        const S& a = *(hi - 1);
        const int32_t span = timeDiff(b.timeMs, a.timeMs);
        const float u = span > 0 ? static_cast<float>(timeDiff(t, a.timeMs)) / span : 1.f;
        out = blend(a, b, u, span / 1000.f);
        return Sample::Interpolated;
    }

    // Drops samples older than T minus KEEP (they can no longer be drawn).
    void trim(uint32_t t, uint32_t keepMs = 1000) {
        while (items_.size() > 2 && timeDiff(t, items_[1].timeMs) > static_cast<int32_t>(keepMs))
            items_.erase(items_.begin());
    }

    size_t size() const { return items_.size(); }
    const S* newest() const { return items_.empty() ? nullptr : &items_.back(); }
    void clear() { items_.clear(); }

private:
    std::vector<S> items_;
};

// Maps local time to the sender's clock and picks the moment to draw. The offset estimate follows the fastest
// packets seen (the least delayed), so jitter only ever makes a packet look later, never the clock wrong; it drifts
// down slowly so a clock that runs a little differently is followed.
class Playout {
public:
    explicit Playout(uint32_t delayMs = 100) : delay_(delayMs) {}

    // A packet stamped REMOTE (sender's timer) arrived at LOCAL (our timer).
    void onReceive(uint32_t remote, uint32_t local) {
        const int32_t s = timeDiff(remote, local);
        if (!have_) {
            est_ = static_cast<double>(s);
            have_ = true;
        } else if (s > est_) {
            est_ = static_cast<double>(s);
        } else {
            est_ += (s - est_) * 0.002;  // ~500 packets to follow a drift fully
        }
    }

    // The sender time to draw at local time LOCAL.
    uint32_t renderTime(uint32_t local) const {
        return local + static_cast<uint32_t>(static_cast<int32_t>(est_)) - delay_;
    }

    bool ready() const { return have_; }
    uint32_t delay() const { return delay_; }
    void setDelay(uint32_t ms) { delay_ = ms; adaptAt_ = 0; }
    // Smoothly adapts playout delay toward TARGET without sudden visual jumps (steps down at <= 4 ms/s,
    // ramps up at <= 8 ms/s when jitter increases).
    void adaptTarget(uint32_t targetMs, uint32_t nowMs, uint32_t minMs = 60, uint32_t maxMs = 200) {
        targetMs = std::clamp(targetMs, minMs, maxMs);
        if (targetMs == delay_) {
            adaptAt_ = nowMs;
            return;
        }
        if (!adaptAt_) {
            adaptAt_ = nowMs;
            return;
        }
        const int32_t dt = timeDiff(nowMs, adaptAt_);
        if (targetMs > delay_) {
            if (dt < 125) return;
            const uint32_t steps = static_cast<uint32_t>(std::min<int32_t>(dt / 125, 4));
            delay_ = std::min(targetMs, delay_ + steps);
            adaptAt_ = nowMs;
        } else {
            if (dt < 250) return;
            const uint32_t steps = static_cast<uint32_t>(std::min<int32_t>(dt / 250, 4));
            delay_ = std::max(targetMs, delay_ > steps ? delay_ - steps : minMs);
            adaptAt_ = nowMs;
        }
    }
    void reset() { have_ = false; est_ = 0; adaptAt_ = 0; }

private:
    uint32_t delay_;
    uint32_t adaptAt_ = 0;
    double est_ = 0;
    bool have_ = false;
};

}  // namespace luzlink
