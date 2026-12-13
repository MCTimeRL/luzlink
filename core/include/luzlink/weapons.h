// LuzLink core: what kind of weapon a hash is, and how the partner's shots are replayed (S5.1, S5.2; docs/kampf.md).
// Pure core without game headers: tested offline in tests/coretest.cpp.
#pragma once
#include <cstdint>

#include "luzlink/state.h"

namespace luzlink {

enum class WeaponClass : uint8_t {
    Unarmed,
    Melee,     // knives, bats, golf clubs
    Handgun,   // pistols, revolvers, stun guns
    Smg,
    Shotgun,
    Rifle,
    Sniper,
    MachineGun,
    Launcher,  // grenade and rocket launchers: a projectile, never a bullet
    Thrown,    // grenades, molotov, sticky bomb, balls: a projectile, never a bullet
    Item,      // tools: nothing to fire
    Unknown,   // a hash not in the game's list (mod weapon): the plugin asks the game whether it is thrown
};

// HASH is the joaat of the weapon name (the game's selected weapon hash, data/lists/weaponlist.h). 0 is unarmed.
WeaponClass weaponClass(uint32_t hash);
const char* weaponClassName(WeaponClass c);

// Only these fire bullets on the partner's side. A projectile weapon fired with SHOOT_SINGLE_BULLET would create a
// real grenade or rocket there and explode a second time (docs/research/combat.md §5).
constexpr bool firesBullets(WeaponClass c) {
    return c == WeaponClass::Handgun || c == WeaponClass::Smg || c == WeaponClass::Shotgun ||
           c == WeaponClass::Rifle || c == WeaponClass::Sniper || c == WeaponClass::MachineGun ||
           c == WeaponClass::Unknown;
}
constexpr bool makesProjectile(WeaponClass c) { return c == WeaponClass::Launcher || c == WeaponClass::Thrown; }
// Weapons one aims with the arms raised (S5.3).
constexpr bool canAim(WeaponClass c) { return firesBullets(c) || c == WeaponClass::Launcher; }

// How one tick's new shots are replayed. A shotgun shot is several pellets, only the first of each shot audible;
// the total stays bounded so that a burst never exceeds the frame budget.
constexpr uint32_t kMaxShotsPerState = 6;
constexpr uint32_t kShotgunPellets = 8;
constexpr uint32_t kMaxBulletsPerState = 16;

struct ShotPlan {
    uint32_t shots = 0;    // trigger pulls replayed
    uint32_t pellets = 1;  // bullets per shot
    float spread = 0;      // half angle of the pellet cone, radians
    uint32_t bullets() const { return shots * pellets; }
};
ShotPlan planShots(uint32_t fired, WeaponClass c);

// Where pellet INDEX of a shot goes: index 0 flies straight at TO, the others inside the cone around it.
// Deterministic for SEED, so tests can check it.
Vec3 pelletTarget(Vec3 from, Vec3 to, float spread, uint32_t seed, uint32_t index);

// What S5.2-S5.4 did this session (diagnostics, F4, diag-*.txt).
struct GunplayStats {
    uint32_t shotsReplayed = 0;  // partner shots fired by the puppet
    uint32_t bulletsFired = 0;   // bullets (shotgun pellets counted)
    uint32_t silentShots = 0;    // of those, shots without a bang (silencer)
    uint32_t aimStarts = 0;      // times the puppet raised its weapon
    uint32_t throwsSent = 0;     // own projectiles reported
    uint32_t blastsSent = 0;     // of those, blasts sent as S3.7 explosions
    uint32_t throwsSeen = 0;     // partner projectiles shown
};

}  // namespace luzlink
