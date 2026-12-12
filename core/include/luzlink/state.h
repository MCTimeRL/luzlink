// LuzLink core: what one player looks like at one moment, and the small amount of math to blend two such moments.
//
// No game here: the plugin fills these from natives on the script fiber, the core sends, buffers and blends them,
// and the plugin applies the result to a puppet. Units are the game's: metres, metres per second, radians.
#pragma once
#include <cmath>
#include <cstdint>

namespace luzlink {

constexpr float kPi = 3.14159265358979f;

struct Vec3 {
    float x = 0, y = 0, z = 0;
};
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float length(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
inline float lengthXY(Vec3 a) { return std::sqrt(a.x * a.x + a.y * a.y); }
inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }

// An angle in (-pi, pi].
inline float wrapAngle(float a) {
    a = std::fmod(a + kPi, 2 * kPi);
    if (a < 0) a += 2 * kPi;
    return a - kPi;
}
// From A towards B the short way round.
inline float lerpAngle(float a, float b, float t) { return wrapAngle(a + wrapAngle(b - a) * t); }

// Cubic Hermite between P0 and P1 with velocities V0 and V1 over DT seconds: smooth, and it passes through both
// samples, so a puppet neither overshoots a corner nor cuts it much.
inline Vec3 hermite(Vec3 p0, Vec3 v0, Vec3 p1, Vec3 v1, float t, float dt) {
    const float t2 = t * t, t3 = t2 * t;
    const float h00 = 2 * t3 - 3 * t2 + 1, h10 = t3 - 2 * t2 + t, h01 = -2 * t3 + 3 * t2, h11 = t3 - t2;
    return p0 * h00 + v0 * (h10 * dt) + p1 * h01 + v1 * (h11 * dt);
}

// How a ped moves, as far as a puppet needs to copy it. Read from IS_PED_* natives on the sender.
enum class Move : uint8_t {
    Still = 0,
    Walk,
    Run,
    Sprint,
    Jump,
    Fall,
    Swim,
    Ragdoll,
    Vehicle,  // sitting in a vehicle: the vehicle's own state carries the motion
    Dead,
    Count
};

constexpr uint8_t kNoSeat = 0xFF;

// One player at one moment (sender's game timer).
struct PedState {
    uint32_t timeMs = 0;       // GET_GAME_TIMER on the sender
    Vec3 pos;                  // GET_ENTITY_COORDS
    Vec3 vel;                  // from the last two positions (the game has no velocity getter)
    float heading = 0;         // radians, GET_ENTITY_HEADING
    Move move = Move::Still;
    uint8_t health = 100;      // percent of maximum
    uint8_t seat = kNoSeat;    // vehicle seat, kNoSeat on foot
    uint16_t vehicle = 0;      // LuzLink's id of that vehicle, 0 on foot
    uint64_t model = 0;        // 64-bit model key
};

// A vehicle at one moment, sent by its driver.
struct VehicleState {
    uint32_t timeMs = 0;
    uint16_t id = 0;           // LuzLink's id, given by the owner
    uint64_t model = 0;        // 64-bit model key
    Vec3 pos;
    Vec3 vel;
    Vec3 rot;                  // GET_ENTITY_ROTATION order 2: pitch, roll, yaw in degrees
};

}  // namespace luzlink
