#include "skycam.h"

#include <algorithm>
#include <cmath>

#include "game.h"
#include "natives.h"

namespace luzlink {

namespace {

constexpr float kHops[] = {40.f, 220.f, 750.f};  // metres above the ground, the game's three hops
constexpr uint32_t kHopMove = 450, kHopPause = 200;
constexpr uint32_t kPan = 1400, kTopMin = 900, kTopMax = 15000;

float smooth(float t) {
    t = std::clamp(t, 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

// Height at T ms into a run of hops from FROM through LEVELS (each a move, then a pause).
float hopHeight(float from, const float* levels, int n, uint32_t t, bool& done) {
    float h = from;
    for (int i = 0; i < n; i++) {
        const uint32_t s = static_cast<uint32_t>(i) * (kHopMove + kHopPause);
        if (t < s) break;
        h = from + (levels[i] - from) * smooth(static_cast<float>(t - s) / kHopMove);
        from = levels[i];
        if (t < s + kHopMove) {
            done = false;
            return h;
        }
        h = levels[i];
    }
    done = t >= static_cast<uint32_t>(n) * (kHopMove + kHopPause);
    return h;
}

}  // namespace

void SkyCam::put(Vec3 p) {
    at_ = p;
    if (cam_ >= 0) CAM::SET_CAM_COORD(cam_, game::toGame(p), FALSE);
}

void SkyCam::go(Phase p) {
    phase_ = p;
    t0_ = game::nowMs();
}

void SkyCam::start(Vec3 from) {
    if (active()) return;
    origin_ = from;
    haveTarget_ = false;
    // Straight down (radians: the camera's rotation is read as radians in this build, T-W1).
    cam_ = CAM::CREATE_CAMERA_WITH_PARAMS(0x019286A9u /* joaat DEFAULT_SCRIPTED_CAMERA */,
                                          game::toGame(from + Vec3{0, 0, 8}), Vector3{-1.5f, 0, 0, 0}, 60.f, FALSE, 2);
    if (cam_ < 0) return;
    CAM::SET_CAM_ACTIVE(cam_, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 500, TRUE, FALSE, 0);
    startedAt_ = game::nowMs();
    put(from + Vec3{0, 0, 8});
    go(Phase::Up);
}

void SkyCam::land(Vec3 at) {
    target_ = at;
    haveTarget_ = true;
}

void SkyCam::abort() {
    if (!active() || phase_ == Phase::Down || phase_ == Phase::Exit) return;
    if (!haveTarget_) land(origin_);
}

void SkyCam::tick() {
    if (!active()) return;
    const uint32_t now = game::nowMs();
    const uint32_t t = now - t0_;
    blockGameInput(LH_BLOCK_KEYBOARD | LH_BLOCK_PAD_NAV | LH_BLOCK_MOUSE);  // you stay put while it flies
    bool done = false;
    switch (phase_) {
    case Phase::Up: {
        const float h = hopHeight(8.f, kHops, 3, t, done);
        put(origin_ + Vec3{0, 0, h});
        if (done) go(Phase::Top);
        break;
    }
    case Phase::Top:
        if (!haveTarget_ && now - t0_ > kTopMax) land(origin_);  // nobody answered: back down where you were
        if (haveTarget_ && t >= kTopMin) go(Phase::Pan);
        break;
    case Phase::Pan: {
        const Vec3 from{origin_.x, origin_.y, at_.z};
        const Vec3 to{target_.x, target_.y, target_.z + kHops[2]};
        const float span = lengthXY(to - from);
        const uint32_t len = span < 30.f ? 1 : kPan;
        put(lerp(from, to, smooth(static_cast<float>(t) / len)));
        if (t >= len) go(Phase::Down);
        break;
    }
    case Phase::Down: {
        const float levels[] = {kHops[1], kHops[0], 8.f};
        const float h = hopHeight(kHops[2], levels, 3, t, done);
        put(target_ + Vec3{0, 0, h});
        if (done) {
            CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 700, TRUE, FALSE, 0);  // eased back into your own camera
            go(Phase::Exit);
        }
        break;
    }
    case Phase::Exit:
        if (t > 800) {
            CAM::SET_CAM_ACTIVE(cam_, FALSE);
            CAM::DESTROY_CAM(cam_, FALSE);
            cam_ = -1;
            phase_ = Phase::Off;
        }
        break;
    default: break;
    }
}

}  // namespace luzlink
