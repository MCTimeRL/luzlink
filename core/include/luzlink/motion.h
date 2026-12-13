#pragma once
#include "luzlink/interp.h"

namespace luzlink {

// Running speed changes need no reliable traffic. A short action and its end do.
constexpr bool ground(Move m) { return m <= Move::Sprint; }
constexpr bool traversal(Move m) { return m == Move::Climb || m == Move::Vault; }
constexpr bool airborne(Move m) {
    return m == Move::Jump || m == Move::Fall || m == Move::FreeFall || m == Move::Parachute;
}
constexpr bool actionMove(Move m) {
    return !ground(m) && m != Move::Vehicle && m != Move::Dead && m < Move::Count;
}
constexpr bool motionEdge(Move before, Move after) {
    return before != after && (actionMove(before) || actionMove(after)) && after != Move::Vehicle;
}

inline bool motionInTime(const Playout& clock, uint32_t now, uint32_t stamp) {
    return !clock.ready() || timeDiff(stamp, clock.renderTime(now)) >= 0;
}

// Before the first sample and after a stall there is no fresh action to start.
inline void limitMotion(PedState& ped, Sample sample) {
    if (actionMove(ped.move) && (sample == Sample::Early || sample == Sample::Held)) {
        ped.move = Move::Still;
        ped.vel = {};
    }
}

enum class Order { None, Jump, Climb, Ladder, SkyDive, Parachute };
constexpr Order motionOrder(Move before, Move after) {
    if (ground(before) || before == Move::Duck || before == Move::Cover) {
        if (after == Move::Jump) return Order::Jump;
    }
    if (before == after) return Order::None;
    if (after == Move::Ladder) return Order::Ladder;
    if (after == Move::FreeFall && before != Move::Parachute) return Order::SkyDive;
    if (after == Move::Parachute) return Order::Parachute;
    if (traversal(after) && !traversal(before) && before != Move::Ladder) return Order::Climb;
    return Order::None;
}

inline float turnTowards(float from, float to, float dt, float speed) {
    const float limit = speed * std::clamp(dt, 0.f, 0.1f);
    return wrapAngle(from + std::clamp(wrapAngle(to - from), -limit, limit));
}

// Follow the full trajectory without feeding an unbounded correction into physics.
inline Vec3 follow3D(Vec3 velocity, Vec3 error) {
    const float distance = length(error);
    return velocity + error * (distance > 1.f ? 4.f / distance : 4.f);
}

}  // namespace luzlink
