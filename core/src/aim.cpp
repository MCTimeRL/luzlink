#include "luzlink/aim.h"

#include <algorithm>
#include <cmath>

#include "luzlink/interp.h"

namespace luzlink {
namespace {

float recoilPerShot(WeaponClass w) {
    switch (w) {
    case WeaponClass::Handgun: return 0.07f;
    case WeaponClass::Smg: return 0.03f;
    case WeaponClass::Rifle: return 0.045f;
    case WeaponClass::MachineGun: return 0.035f;
    case WeaponClass::Shotgun: return 0.15f;
    case WeaponClass::Sniper: return 0.18f;
    case WeaponClass::Launcher: return 0.2f;
    default: return 0.05f;
    }
}

bool finiteVec(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

Vec3 unit(Vec3 v, Vec3 fallback) {
    const float l = length(v);
    return l > 1e-4f && std::isfinite(l) ? v * (1.f / l) : fallback;
}

}  // namespace

const char* aimModeName(AimMode m) {
    switch (m) {
    case AimMode::Off: return "off";
    case AimMode::Walking: return "walking";
    case AimMode::Standing: return "standing";
    case AimMode::Vehicle: return "vehicle";
    }
    return "?";
}

AimMode AimController::step(const AimFrame& f, uint32_t now, float dt) {
    dt = std::isfinite(dt) ? std::clamp(dt, 0.f, 0.1f) : 0.f;
    recoil_ *= std::exp(-dt / kRecoilTau);
    if (recoil_ < 0.001f) recoil_ = 0;
    const bool able = canAim(f.weapon);
    if (f.newShots && able) {
        const float n = static_cast<float>(std::min(f.newShots, kMaxShotsPerState));
        recoil_ = std::min(kMaxRecoil, recoil_ + recoilPerShot(f.weapon) * n);
    }
    // Hold: the longer of what the flag and the shots ask for.
    const uint32_t want = f.newShots ? kShotHoldMs : f.aimFlag ? kHoldMs : 0;
    if (want && able) {
        const uint32_t end = now + want;
        if (!held_ || timeDiff(end, until_) > 0) until_ = end;
        held_ = true;
    }
    if (held_ && (!able || timeDiff(now, until_) >= 0)) held_ = false;

    const float speed = std::isfinite(f.speed) ? f.speed : 0.f;
    if (speed > kWalkSpeed) walking_ = true;
    else if (speed < kStandSpeed) walking_ = false;

    if (!held_) mode_ = AimMode::Off;
    else if (f.seated) mode_ = f.seat >= 0 ? AimMode::Vehicle : AimMode::Off;
    else mode_ = walking_ ? AimMode::Walking : AimMode::Standing;
    return mode_;
}

ArmTargets armTargets(Vec3 ped, Vec3 aim, WeaponClass weapon, float recoil) {
    ArmTargets t;
    if (!finiteVec(ped)) return t;
    const Vec3 chest = ped + Vec3{0, 0, 0.45f};
    Vec3 dir = unit(finiteVec(aim) ? aim - chest : Vec3{0, 1, 0}, Vec3{0, 1, 0});
    // The arms cannot reach straight up or down.
    dir.z = std::clamp(dir.z, -0.85f, 0.85f);
    dir = unit(dir, Vec3{0, 1, 0});
    const Vec3 flat = unit(Vec3{dir.x, dir.y, 0}, Vec3{0, 1, 0});
    const Vec3 right{flat.y, -flat.x, 0};  // x east, y north, z up
    const float kick = std::clamp(std::isfinite(recoil) ? recoil : 0.f, 0.f, AimController::kMaxRecoil);
    const Vec3 lifted = unit(dir + Vec3{0, 0, std::sin(kick)}, dir);
    const bool longGun = weapon == WeaponClass::Shotgun || weapon == WeaponClass::Rifle ||
                         weapon == WeaponClass::Sniper || weapon == WeaponClass::MachineGun ||
                         weapon == WeaponClass::Launcher;
    const float reach = (longGun ? 0.38f : 0.58f) - kick * 0.25f;  // a long gun's grip stays near the shoulder
    t.right = chest + lifted * reach + right * (longGun ? 0.14f : 0.08f) + Vec3{0, 0, longGun ? -0.08f : 0.f};
    t.useLeft = weapon != WeaponClass::Unarmed && canAim(weapon);
    t.left = longGun ? chest + lifted * 0.68f + right * 0.02f + Vec3{0, 0, -0.08f}
                     : t.right - right * 0.05f + Vec3{0, 0, -0.04f};
    t.head = chest + dir * 6.f + Vec3{0, 0, 0.2f};
    return t;
}

Vec3 aimWalkGoal(Vec3 ped, Vec3 playerPos, Vec3 playerVel, Vec3 aim) {
    Vec3 goal = playerPos + Vec3{playerVel.x, playerVel.y, 0} * 1.6f;
    const Vec3 flatGoal{goal.x - ped.x, goal.y - ped.y, 0};
    if (length(flatGoal) >= 1.5f) return goal;
    const Vec3 towards = unit(Vec3{aim.x - ped.x, aim.y - ped.y, 0}, Vec3{0, 1, 0});
    return Vec3{ped.x + towards.x * 1.5f, ped.y + towards.y * 1.5f, playerPos.z};
}

bool aimWalkStale(const AimWalkOrder& o, Vec3 ped, Vec3 aim, bool pedAiming, uint32_t now) {
    if (!o.active) return true;
    const int32_t age = timeDiff(now, o.at);
    if (age < 0 || age >= 4000) return true;
    if (age < 500) return false;
    if (lengthXY(o.goal - ped) < 0.6f) return true;  // about to arrive: it would stop aiming
    const Vec3 was = unit(o.aim - ped, Vec3{0, 1, 0}), is = unit(aim - ped, Vec3{0, 1, 0});
    if (was.x * is.x + was.y * is.y + was.z * is.z < std::cos(0.35f)) return true;
    return !pedAiming && age >= 1800;
}

}  // namespace luzlink
