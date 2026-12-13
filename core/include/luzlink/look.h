// LuzLink core: where the puppet looks (S2.5, docs/blick.md). The partner's camera comes in every CombatState as a
// point 50 m along it (aim); the puppet's head turns there smoothly without snapping, yielding to S5.3 aiming.
// Pure functions, tested offline.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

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
// S2.5 temporal smoothing limits: prevents robotic snaps and micro-jitter.
constexpr float kLookMaxYawRateRad = 2.8f;   // ~160 deg/s maximum head turn speed
constexpr float kLookDeadzoneRad = 0.045f;   // ~2.5 deg deadzone around current gaze
constexpr uint32_t kLookEyeStickMs = 350;    // eye-contact hysteresis so gaze doesn't flicker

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

struct LookStats {
    uint32_t updates = 0;
    uint32_t eyeContacts = 0;
    uint32_t yieldedToAim = 0;
    bool active = false;
    bool lookingAtYou = false;
};

// S2.5: Angular-velocity-clamped, deadzone-filtered gaze smoother with eye-contact hysteresis.
class LookSmoother {
public:
    void reset() {
        haveDir_ = false;
        dir_ = {0.f, 1.f, 0.f};
        lastAtMs_ = 0;
        eyeContactUntil_ = 0;
        stats_.active = false;
        stats_.lookingAtYou = false;
    }

    void noteYieldToAim() {
        stats_.yieldedToAim++;
        reset();
    }

    Look step(Vec3 head, float heading, Vec3 camera, Vec3 aim, const Vec3* you, uint32_t now) {
        Look raw = lookFor(head, heading, camera, aim, you);
        // Eye-contact stickiness: hold atYou for 350 ms if partner is still near front hemisphere.
        if (raw.on && raw.atYou) {
            eyeContactUntil_ = now + kLookEyeStickMs;
        } else if (you && raw.on && eyeContactUntil_ && static_cast<int32_t>(now - eyeContactUntil_) < 0) {
            const Vec3 dYou = *you - head;
            if (length(dYou) < kLookAtYouRange && (std::fabs(dYou.x) + std::fabs(dYou.y) >= 0.01f)) {
                const float yawYou = std::atan2(-dYou.x, dYou.y);
                if (std::fabs(wrapAngle(yawYou - heading)) <= kLookReach) {
                    raw.at = *you;
                    raw.atYou = true;
                }
            }
        }

        if (!raw.on) {
            haveDir_ = false;
            stats_.active = false;
            stats_.lookingAtYou = false;
            lastAtMs_ = now;
            return raw;
        }

        Vec3 targetVec = raw.at - head;
        const float targetDist = std::max(0.5f, length(targetVec));
        const Vec3 targetDir = targetVec * (1.f / targetDist);

        if (!haveDir_) {
            dir_ = targetDir;
            haveDir_ = true;
            lastAtMs_ = now;
        } else {
            const int32_t rawDt = static_cast<int32_t>(now - lastAtMs_);
            const float dt = std::clamp(rawDt > 0 ? static_cast<float>(rawDt) * 0.001f : 0.016f, 0.001f, 0.1f);
            lastAtMs_ = now;

            const float curYaw = std::atan2(-dir_.x, dir_.y);
            const float tgtYaw = std::atan2(-targetDir.x, targetDir.y);
            const float yawErr = wrapAngle(tgtYaw - curYaw);
            const float curPitch = std::asin(std::clamp(dir_.z, -0.95f, 0.95f));
            const float tgtPitch = std::asin(std::clamp(targetDir.z, -0.95f, 0.95f));
            const float pitchErr = tgtPitch - curPitch;

            const float totalErr = std::sqrt(yawErr * yawErr + pitchErr * pitchErr);
            if (totalErr > kLookDeadzoneRad) {
                const float maxStep = kLookMaxYawRateRad * dt;
                const float alpha = std::clamp(dt * 8.5f, 0.05f, 1.f);
                const float moveYaw = std::clamp(yawErr * alpha, -maxStep, maxStep);
                const float movePitch = std::clamp(pitchErr * alpha, -maxStep * 0.7f, maxStep * 0.7f);
                const float newYaw = curYaw + moveYaw;
                const float newPitch = std::clamp(curPitch + movePitch, -0.85f, 0.85f);
                const float cp = std::cos(newPitch);
                dir_ = {-std::sin(newYaw) * cp, std::cos(newYaw) * cp, std::sin(newPitch)};
            }
        }

        if (raw.atYou && !stats_.lookingAtYou) stats_.eyeContacts++;
        stats_.updates++;
        stats_.active = true;
        stats_.lookingAtYou = raw.atYou;

        Look out;
        out.on = true;
        out.atYou = raw.atYou;
        out.at = head + dir_ * (raw.atYou ? targetDist : 10.f);
        return out;
    }

    const LookStats& stats() const { return stats_; }

private:
    bool haveDir_ = false;
    Vec3 dir_{0.f, 1.f, 0.f};
    uint32_t lastAtMs_ = 0;
    uint32_t eyeContactUntil_ = 0;
    LookStats stats_{};
};

}  // namespace luzlink
