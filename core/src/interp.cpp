#include "luzlink/interp.h"

namespace luzlink {

namespace {

// Discrete fields (move state, seat, vehicle, model) switch at the halfway point.
template <class S>
const S& nearer(const S& a, const S& b, float t) {
    return t < 0.5f ? a : b;
}

}  // namespace

PedState blend(const PedState& a, const PedState& b, float t, float dt) {
    PedState out = nearer(a, b, t);
    // Never start an action ahead of its timestamp, especially across a lost packet.
    if (a.move != Move::Vehicle && b.move != Move::Vehicle && t < 1.f) out.move = a.move;
    out.timeMs = a.timeMs + static_cast<uint32_t>(timeDiff(b.timeMs, a.timeMs) * t);
    // A jump in place (teleport, respawn, entering a vehicle far off): no smooth curve through it.
    const bool teleport = length(b.pos - a.pos) > 50.f;
    out.pos = teleport ? nearer(a, b, t).pos : (dt > 0 ? hermite(a.pos, a.vel, b.pos, b.vel, t, dt) : b.pos);
    out.vel = lerp(a.vel, b.vel, t);
    out.heading = lerpAngle(a.heading, b.heading, t);
    out.health = static_cast<uint8_t>(a.health + (b.health - a.health) * t + 0.5f);
    return out;
}

VehicleState blend(const VehicleState& a, const VehicleState& b, float t, float dt) {
    VehicleState out = nearer(a, b, t);
    out.timeMs = a.timeMs + static_cast<uint32_t>(timeDiff(b.timeMs, a.timeMs) * t);
    const bool teleport = length(b.pos - a.pos) > 150.f;
    out.pos = teleport ? nearer(a, b, t).pos : (dt > 0 ? hermite(a.pos, a.vel, b.pos, b.vel, t, dt) : b.pos);
    out.vel = lerp(a.vel, b.vel, t);
    constexpr float kDeg = kPi / 180.f;
    out.rot = {lerpAngle(a.rot.x * kDeg, b.rot.x * kDeg, t) / kDeg, lerpAngle(a.rot.y * kDeg, b.rot.y * kDeg, t) / kDeg,
               lerpAngle(a.rot.z * kDeg, b.rot.z * kDeg, t) / kDeg};
    return out;
}

PedState extrapolate(const PedState& s, float seconds) {
    PedState out = s;
    out.pos = s.pos + s.vel * seconds;
    out.timeMs = s.timeMs + static_cast<uint32_t>(seconds * 1000.f);
    return out;
}

VehicleState extrapolate(const VehicleState& s, float seconds) {
    VehicleState out = s;
    out.pos = s.pos + s.vel * seconds;
    out.timeMs = s.timeMs + static_cast<uint32_t>(seconds * 1000.f);
    return out;
}

PedState hold(const PedState& s) {
    PedState out = s;
    out.vel = {};
    if (out.move == Move::Walk || out.move == Move::Run || out.move == Move::Sprint) out.move = Move::Still;
    return out;
}

VehicleState hold(const VehicleState& s) {
    VehicleState out = s;
    out.vel = {};
    return out;
}

}  // namespace luzlink
