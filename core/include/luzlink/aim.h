// LuzLink core: the partner's aiming stance (S5.3, docs/kampf.md): which way the puppet raises its weapon, the
// arm targets for it, and the recoil after each shot. Pure core without game headers: tested in tests/coretest.cpp.
#pragma once
#include <cstdint>

#include "luzlink/state.h"
#include "luzlink/weapons.h"

namespace luzlink {

enum class AimMode : uint8_t {
    Off,       // weapon down
    Walking,   // moving: walk with the weapon raised (TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD)
    Standing,  // standing: face the point, arms by IK
    Vehicle,   // passenger: aim out of the car
};
const char* aimModeName(AimMode m);

struct AimFrame {
    bool aimFlag = false;   // kAiming of the latest CombatState
    uint32_t newShots = 0;  // shots that arrived with it
    bool seated = false;
    int seat = -1;          // -1 driver: the driver aims with the game's own driveby, not by us
    float speed = 0;        // horizontal speed of the partner, m/s
    WeaponClass weapon = WeaponClass::Unarmed;
};

class AimController {
public:
    // Aiming holds this long after the flag or a shot (20 Hz samples and lost packets must not flicker the arms).
    static constexpr uint32_t kHoldMs = 350;
    static constexpr uint32_t kShotHoldMs = 800;
    static constexpr float kWalkSpeed = 0.6f, kStandSpeed = 0.3f;  // hysteresis
    static constexpr float kMaxRecoil = 0.25f;                     // radians
    static constexpr float kRecoilTau = 0.12f;                     // seconds

    AimMode step(const AimFrame& f, uint32_t now, float dt);
    void reset() { *this = AimController{}; }
    AimMode mode() const { return mode_; }
    bool aiming() const { return mode_ != AimMode::Off; }
    float recoil() const { return recoil_; }

private:
    AimMode mode_ = AimMode::Off;
    uint32_t until_ = 0;
    bool held_ = false;
    bool walking_ = false;
    float recoil_ = 0;
};

// The arm and head targets of a standing puppet aiming at AIM (world coordinates, metres). PED is its position (the
// middle of the body), recoil lifts the muzzle. LEFT is the support hand.
struct ArmTargets {
    Vec3 right, left, head;
    bool useLeft = false;
};
ArmTargets armTargets(Vec3 ped, Vec3 aim, WeaponClass weapon, float recoil);

// Where the walk task of an aiming puppet heads: well ahead of its player, or at least 1.5 m towards AIM, so that the
// task does not finish (it only aims while walking, docs/research/combat.md §6).
Vec3 aimWalkGoal(Vec3 ped, Vec3 playerPos, Vec3 playerVel, Vec3 aim);

// The walk task takes about 1.5 s to raise the weapon, so it is not renewed every tick: only when it ran out, when the
// ped nears its goal, when the aim swung away, or when the game says it is still not aiming after a while.
struct AimWalkOrder {
    Vec3 goal, aim;
    uint32_t at = 0;
    bool active = false;
};
bool aimWalkStale(const AimWalkOrder& o, Vec3 ped, Vec3 aim, bool pedAiming, uint32_t now);

}  // namespace luzlink
