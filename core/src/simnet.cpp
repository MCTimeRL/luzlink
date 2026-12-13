#include "luzlink/simnet.h"

namespace luzlink {

uint32_t SimNet::next() {
    uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_ = x;
}

bool SimNet::inBlackout(uint32_t nowMs) const {
    if (manualBlackout_) return true;
    if (!blackoutEvery_ || !blackoutFor_) return false;
    const uint32_t elapsed = nowMs - blackoutStart_;
    const uint32_t cycle = blackoutEvery_ + blackoutFor_;
    return cycle > 0 && (elapsed % cycle) >= blackoutEvery_;
}

void SimNet::sendTagged(uint32_t nowMs, uint64_t tag, const std::vector<uint8_t>& packet) {
    sent_++;
    if (inBlackout(nowMs)) {
        lost_++;
        blacked_++;
        return;
    }
    if (profile_.loss > 0 && (next() % 10000) < static_cast<uint32_t>(profile_.loss * 10000)) {
        lost_++;
        return;
    }
    const uint32_t jitter = profile_.jitterMs ? next() % (profile_.jitterMs + 1) : 0;
    queue_.push({nowMs + profile_.lagMs + jitter, order_++, tag, packet});
    if (profile_.dup > 0 && (next() % 10000) < static_cast<uint32_t>(profile_.dup * 10000)) {
        const uint32_t j2 = profile_.jitterMs ? next() % (profile_.jitterMs + 1) : 1;
        queue_.push({nowMs + profile_.lagMs + j2, order_++, tag, packet});
        duped_++;
    }
}

bool SimNet::receiveTagged(uint32_t nowMs, uint64_t& tag, std::vector<uint8_t>& out) {
    if (queue_.empty() || static_cast<int32_t>(nowMs - queue_.top().due) < 0) return false;
    tag = queue_.top().tag;
    out = queue_.top().data;
    queue_.pop();
    return true;
}

}  // namespace luzlink
