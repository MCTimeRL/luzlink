// LuzLink core: where the puppet looks (S2.5, docs/blick.md). The partner's camera comes in every CombatState as a
// point 50 m along it (aim); the puppet's head turns there. Pure functions, tested offline.
#pragma once
#include <cmath>

#include "luzlink/interp.h"

namespace luzlink {

struct Look {
    bool on = false;    // false: the head is left alone (behind it, or nothing known)
    Vec3 at{};          // the point to look at
    bool atYou = false; // the partner looks at you: the head goes to yours
};

// The head turns at most this far from the body (radians, 100 degrees); further back it is left to the body.
constexpr float kLookReach = 1.75f;
// "Looking at you": your head within this many metres of the partner's view line, and nearer than kLookAtYouRange.
constexpr float kLookAtYouSlack = 1.5f;
constexpr float kLookAtYouRange = 25.f;

// HEAD: the puppet's head; HEADING: its body (radians, 0 = +y, turning left positive as the game); CAMERA: the
// partner's camera position; AIM: the point the camera looks at; YOU: your head (or none).
inline Look lookFor(Vec3 head, float heading, Vec3 camera, Vec3 aim, const Vec3* you) {
    Look l;
    Vec3 dir = aim - camera;
    const float len = length(dir);
    if (len < 0.01f) return l;
    dir = dir * (1.f / len);
    l.at = head + dir * 10.f;  // the camera's direction, from the puppet's own head
    if (you) {
        const Vec3 to = *you - camera;
        const float along = to.x * dir.x + to.y * dir.y + to.z * dir.z;
        const Vec3 off = to - dir * along;
        if (along > 0 && along < kLookAtYouRange && length(off) < kLookAtYouSlack) {
            l.at = *you;
            l.atYou = true;
        }
    }
    const Vec3 d = l.at - head;
    if (std::fabs(d.x) + std::fabs(d.y) < 0.01f) return l;  // straight up or down: nothing to turn
    const float yaw = std::atan2(-d.x, d.y);
    l.on = std::fabs(wrapAngle(yaw - heading)) <= kLookReach;
    return l;
}

}  // namespace luzlink
