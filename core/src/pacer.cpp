#include "luzlink/pacer.h"

#include <algorithm>
#include <cmath>

namespace luzlink {

uint8_t priorityOf(Channel c) {
    switch (c) {
    case Channel::Self: return 0;
    case Channel::Vehicle: return 1;
    case Channel::Combat: return 2;
    case Channel::World: return 3;
    case Channel::Near: return 4;
    default: return 5;
    }
}

Pacer::Pacer() { configure(30.f, 0); }

void Pacer::configure(float selfHz, uint32_t capBps) {
    selfHz = std::clamp(selfHz, 5.f, 60.f);
    rates_[static_cast<size_t>(Channel::Self)] = {selfHz, std::min(10.f, selfHz)};
    rates_[static_cast<size_t>(Channel::Vehicle)] = {selfHz, std::min(10.f, selfHz)};
    rates_[static_cast<size_t>(Channel::Combat)] = {selfHz, std::min(10.f, selfHz)};
    rates_[static_cast<size_t>(Channel::Near)] = {20.f, 5.f};
    rates_[static_cast<size_t>(Channel::Far)] = {2.f, 1.f};
    rates_[static_cast<size_t>(Channel::World)] = {1.f, 1.f};
    cap_ = capBps;
}

void Pacer::reset() {
    next_.fill(0);
    scale_ = 1.f;
    bestRtt_ = 0;
    congested_ = false;
    lastCut_ = lastGrow_ = 0;
}

void Pacer::observe(float loss, float rttMs, uint32_t now) {
    if (rttMs > 0) bestRtt_ = bestRtt_ <= 0 ? rttMs : std::min(bestRtt_ + 0.01f, rttMs);  // slowly forgets
    const float rttCeiling = std::max(bestRtt_ + kRttRise, kMinRttCeiling);
    congested_ = loss > kLossLimit || (bestRtt_ > 0 && rttMs > rttCeiling);
    if (congested_) {
        if (!lastCut_ || now - lastCut_ >= 1000) {
            scale_ = std::max(kMinScale, scale_ * 0.7f);
            lastCut_ = lastGrow_ = now ? now : 1;
            slowdowns_++;
        }
    } else if (scale_ < 1.f && now - lastGrow_ >= 1000) {
        scale_ = std::min(1.f, scale_ + 0.1f);
        lastGrow_ = now;
    }
}

float Pacer::hz(Channel c) const {
    const Rate& r = rates_[static_cast<size_t>(c)];
    return std::max(r.minHz, r.hz * scale_);
}

bool Pacer::due(Channel c, uint32_t now) {
    uint32_t& next = next_[static_cast<size_t>(c)];
    if (next && static_cast<int32_t>(now - next) < 0) return false;
    const uint32_t every = static_cast<uint32_t>(std::lround(1000.f / hz(c)));
    // Kept on its grid when on time, so 30 Hz stays 30 Hz at 60 fps; restarted from now after a gap.
    next = next && now - next < every ? next + every : now + every;
    return true;
}

float Pacer::rateFor(float metres) {
    if (metres <= 50.f) return 20.f;
    if (metres >= 300.f) return 2.f;
    return 20.f - (metres - 50.f) / 250.f * 18.f;
}

}  // namespace luzlink
