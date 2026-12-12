#include "luzlink/simnet.h"

namespace luzlink {

uint32_t SimNet::next() {
    uint32_t x = rng_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return rng_ = x;
}

void SimNet::send(uint32_t nowMs, const std::vector<uint8_t>& packet) {
    sent_++;
    if (profile_.loss > 0 && (next() % 10000) < static_cast<uint32_t>(profile_.loss * 10000)) {
        lost_++;
        return;
    }
    const uint32_t jitter = profile_.jitterMs ? next() % (profile_.jitterMs + 1) : 0;
    queue_.push({nowMs + profile_.lagMs + jitter, order_++, packet});
}

bool SimNet::receive(uint32_t nowMs, std::vector<uint8_t>& out) {
    if (queue_.empty() || static_cast<int32_t>(nowMs - queue_.top().due) < 0) return false;
    out = queue_.top().data;
    queue_.pop();
    return true;
}

}  // namespace luzlink
