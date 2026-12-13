#include "luzlink/look.h"
#include "game.h"
#include "luzlink/motion.h"

#include <cstring>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace luzlink::game {

namespace {

constexpr uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull;
constexpr uint64_t kDeleteEntity = 0x42E65B68B32C7387ull;

// GET_ENTITY_HEADING answers radians (T05, 2026-12-12: 3.03 and 1.41), as LuzLink's states carry them; so
// SET_ENTITY_HEADING, SET_PED_DESIRED_HEADING and spawnPed take radians too. One place to change if not.
constexpr float kHeadingScale = 1.f;

// SET_ENTITY_COORDS lifts what it places (T10, 2026-12-12: the ghost car stood 0.91 m above where it was sent): the
// puppet goes through SET_ENTITY_COORDS_NO_OFFSET, and BIAS, learnt from what is still off a frame later, takes
// the rest.
void place(Entity e, Vec3 pos, float bias) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, toGame(Vec3{pos.x, pos.y, pos.z - bias}), FALSE, FALSE, FALSE, -1.f);
}

// The move blend ratio for a speed across the ground (m/s): 0 still, 1 walk, 2 run, 3 sprint, in between blended,
// so the puppet's gait follows the speed smoothly instead of jumping between the four flags (T09b).
float gaitFor(float speed) {
    if (speed < 0.25f) return 0;
    if (speed < 1.6f) return speed / 1.6f;
    if (speed < 4.5f) return 1 + (speed - 1.6f) / 2.9f;
    return std::fmin(3.f, 2 + (speed - 4.5f) / 2.5f);
}

}  // namespace

uint32_t nowMs() {
    return static_cast<uint32_t>(nowUs() / 1000);
}

uint64_t nowUs() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<uint64_t>((c.QuadPart * 1000000) / freq.QuadPart);
}

uint64_t modelOf(Entity e) { return lh::invoke<uint64_t>(kGetEntityModel, e); }

uint64_t otherLead(uint64_t model) { return model == kLeadA ? kLeadB : kLeadA; }

uint32_t leadCharacter(uint64_t model) {
    if (model == kLeadA) return 0xD058819Fu;  // PLAYER_LUCIA
    if (model == kLeadB) return 0x072B3FF4u;  // PLAYER_JASON
    return 0;
}

void wakeLead(Entity shell, uint64_t model) {
    const uint32_t character = leadCharacter(model);
    const Entity index = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(shell);
    if (!character || !index.valid()) return;
    PERSCHAR::_SET_PERSCHAR_SCHEDULE(character, 0);
    PERSCHAR::_FORCE_DESPAWN_PERSCHAR(index);
    PERSCHAR::_FORCE_SPAWN_PERSCHAR(index);
}

const char* leadName(uint64_t model) {
    return model == kLeadA ? "Lucia" : model == kLeadB ? "Jason" : "ped";  // T01
}

bool deleteEntity(Entity& e) {
    if (!e.valid()) return true;
    entityUntrack(e);  // LuzHook need not clean it up on a reload any more
    if (!ENTITY::DOES_ENTITY_EXIST(e)) {
        e = Entity{};
        return true;
    }
    Entity copy = e;
    lh::invoke<void>(kDeleteEntity, reinterpret_cast<uint64_t>(&copy));  // the game clears COPY when it deleted it
    if (!copy.valid() && !ENTITY::DOES_ENTITY_EXIST(e)) {
        e = Entity{};
        return true;
    }
    // Not ours to delete (the game checks the creating script): out of sight and released instead.
    ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_COORDS(e, Vector3{0, 0, -500.f, 0}, FALSE, FALSE, FALSE, FALSE, -1.f);
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<uint64_t>(&e));
    e = Entity{};
    return false;
}

// ---- The local player ---------------------------------------------------------------------------------------------

namespace {

Move moveOf(Entity p, bool inVehicle) {
    if (ENTITY::IS_ENTITY_DEAD(p)) return Move::Dead;
    if (inVehicle) return Move::Vehicle;
    if (PED::IS_PED_RAGDOLL(p)) return Move::Ragdoll;
    if (PED::IS_PED_SWIMMING_UNDER_WATER(p)) return Move::Dive;
    if (PED::IS_PED_SWIMMING(p)) return Move::Swim;
    if (PED::_IS_PED_CLIMBING_LADDER(p)) return Move::Ladder;
    if (PED::IS_PED_VAULTING(p)) return Move::Vault;
    if (PED::IS_PED_CLIMBING(p)) return Move::Climb;
    if (PED::IS_PED_IN_PARACHUTE_FREE_FALL(p)) return Move::FreeFall;
    const bool air = ENTITY::IS_ENTITY_IN_AIR(p);
    if (air && PED::GET_PED_PARACHUTE_STATE(p) == 2) return Move::Parachute;
    if (PED::IS_PED_JUMPING(p)) return Move::Jump;
    if (PED::IS_PED_FALLING(p)) return Move::Fall;
    if (air) return Move::Jump;  // IS_PED_JUMPING can stay false under larp
    if (PED::IS_PED_GOING_INTO_COVER(p) || PED::IS_PED_AIMING_FROM_COVER(p)) return Move::Cover;
    if (PED::IS_PED_DUCKING(p)) return Move::Duck;
    if (TASK::IS_PED_SPRINTING(p)) return Move::Sprint;
    if (TASK::IS_PED_RUNNING(p)) return Move::Run;
    if (TASK::IS_PED_WALKING(p)) return Move::Walk;
    return Move::Still;
}

// Velocity from two positions; zero across a gap (load, pause, teleport).
Vec3 velocity(Vec3 now, Vec3 before, uint32_t dtMs) {
    if (dtMs == 0 || dtMs > 250) return {};
    const Vec3 v = (now - before) * (1000.f / dtMs);
    return length(v) > 150.f ? Vec3{} : v;
}

}  // namespace

Move movementOf(Entity ped, bool inVehicle) { return moveOf(ped, inVehicle); }

WorldState readWorld(uint32_t now) {
    WorldState w;
    w.timeMs = now;
    w.hours = static_cast<uint8_t>(CLOCK::GET_CLOCK_HOURS());
    w.minutes = static_cast<uint8_t>(CLOCK::GET_CLOCK_MINUTES());
    w.seconds = static_cast<uint8_t>(CLOCK::GET_CLOCK_SECONDS());
    // prev, next and the blend between them; the getter writes 4-byte cells (16-byte buffers to be safe).
    alignas(16) uint32_t prev[4] = {}, next[4] = {};
    alignas(16) float pct[4] = {};
    MISC::GET_CURR_WEATHER_STATE(reinterpret_cast<uint64_t>(prev), reinterpret_cast<uint64_t>(next),
                                 reinterpret_cast<uint64_t>(pct));
    w.weatherPrev = prev[0] ? prev[0] : MISC::GET_PREV_WEATHER_TYPE_HASH_NAME();
    w.weatherNext = next[0] ? next[0] : static_cast<uint32_t>(MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME());
    w.weatherBlend = (pct[0] >= 0.f && pct[0] <= 1.f) ? pct[0] : 0.f;
    return w;
}

std::string applyWorld(const WorldState& w) {
    std::string did;
    // Time: only when more than 2 game minutes apart, so the clocks running side by side never jerk it.
    const int mine = CLOCK::GET_CLOCK_HOURS() * 60 + CLOCK::GET_CLOCK_MINUTES();
    const int theirs = w.hours * 60 + w.minutes;
    int d = std::abs(mine - theirs);
    d = std::min(d, 1440 - d);
    if (d > 2) {
        CLOCK::SET_CLOCK_TIME(w.hours, w.minutes, w.seconds, FALSE);
        char b[32];
        snprintf(b, sizeof(b), "time %02u:%02u", w.hours, w.minutes);
        did = b;
    }
    // Weather: the host's two types and the blend between them.
    static uint32_t lastPrev = 0, lastNext = 0;
    static float lastBlend = -1.f;
    if (w.weatherPrev && w.weatherNext &&
        (w.weatherPrev != lastPrev || w.weatherNext != lastNext || std::fabs(w.weatherBlend - lastBlend) > 0.02f)) {
        const bool changed = w.weatherPrev != lastPrev || w.weatherNext != lastNext;
        lastPrev = w.weatherPrev, lastNext = w.weatherNext, lastBlend = w.weatherBlend;
        MISC::SET_CURR_WEATHER_STATE(w.weatherPrev, w.weatherNext, w.weatherBlend, TRUE);
        if (changed) {
            char b[64];
            snprintf(b, sizeof(b), "%sweather 0x%08X>0x%08X", did.empty() ? "" : ", ", w.weatherPrev, w.weatherNext);
            did += b;
        }
    }
    return did;
}

ArmourZones readArmourZones(Entity ped) {
    ArmourZones z{};
    if (!ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return z;
    for (size_t i = 0; i < kArmourZones; i++) {
        z.cur[i] = PED::VI_GET_PED_VITAL(ped, static_cast<int>(i));
        z.max[i] = PED::VI_GET_PED_VITAL_MAX(ped, static_cast<int>(i));
    }
    return z;
}

void applyArmourZones(Entity ped, const ArmourZones& zones) {
    if (!ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return;
    for (size_t i = 0; i < kArmourZones; i++) {
        const float srcMax = zones.max[i];
        if (!std::isfinite(srcMax) || srcMax <= 0.f || srcMax >= 1e6f) continue;
        const float dstMax = PED::VI_GET_PED_VITAL_MAX(ped, static_cast<int>(i));
        if (!std::isfinite(dstMax) || dstMax <= 0.f || dstMax >= 1e6f) continue;
        const float ratio = std::isfinite(zones.cur[i]) ? std::clamp(zones.cur[i] / srcMax, 0.f, 1.f) : 0.f;
        PED::VI_SET_PED_VITAL(ped, ratio * dstMax, static_cast<int>(i));
    }
}

void LocalReader::frame() {
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (me.valid() && PED::IS_PED_SHOOTING(me)) {
        shots_++;
        if (!loggedShot_) {
            loggedShot_ = true;
            logLine("LuzLink: combat: your first shot seen (IS_PED_SHOOTING)");
        }
    }
}

bool LocalReader::readCombat(uint32_t now, CombatState& out) {
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) return false;
    out.timeMs = now;
    out.weapon = WEAPON::GET_SELECTED_PED_WEAPON(me);
    const uint32_t unarmed = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me);
    if (out.weapon == unarmed) out.weapon = 0;
    const int player = PLAYER::PLAYER_ID();
    // Aiming, by every getter there is (T50b: the puppet never aimed a whole second; which one holds is logged).
    const bool free = PLAYER::IS_PLAYER_FREE_AIMING(player), target = PLAYER::IS_PLAYER_TARGETTING_ANYTHING(player);
    const bool aimCam = CAM::IS_AIM_CAM_ACTIVE(), third = PLAYER::_IS_PLAYER_THIRD_PERSON_AIMING();
    const bool pedAim = PED::_IS_PED_AIMING(me);
    const int state = PLAYER::GET_LOCAL_PLAYER_AIM_STATE();
    const bool aiming = out.weapon && (free || target || aimCam || third || pedAim);
    const int sig = (free ? 1 : 0) | (target ? 2 : 0) | (aimCam ? 4 : 0) | (third ? 8 : 0) | (pedAim ? 16 : 0) | (state << 8);
    if (sig != aimSig_ && aimLogs_ < 60) {
        aimLogs_++;
        aimSig_ = sig;
        const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
        char b[220];
        snprintf(b, sizeof(b), "LuzLink: combat: you aim: free %d target %d cam %d third %d ped %d state %d; forward "
                 "(%.2f, %.2f)", free, target, aimCam, third, pedAim, state, f.x, f.y);
        logLine(b);
    }
    out.flags = static_cast<uint8_t>((out.weapon ? kArmed : 0) | (aiming ? kAiming : 0) |
                                     (PED::IS_PED_RELOADING(me) ? kReloading : 0));
    // The point aimed at: 50 m along the camera. Its rotation came as radians in T-W1 (pitch -0.39, yaw -1.00);
    // taken as degrees should it ever exceed a turn.
    const Vec3 cam = fromGame(CAM::GET_FINAL_RENDERED_CAM_COORD());
    Vec3 rot = fromGame(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    if (std::fabs(rot.x) > 6.3f || std::fabs(rot.z) > 6.3f) rot = rot * (kPi / 180.f);
    const float cp = std::cos(rot.x);
    out.aim = cam + Vec3{-std::sin(rot.z) * cp, std::cos(rot.z) * cp, std::sin(rot.x)} * 50.f;
    out.shots = shots_;
    if (out.weapon != loggedWeapon_) {
        loggedWeapon_ = out.weapon;
        char b[160];
        snprintf(b, sizeof(b), "LuzLink: combat: your weapon 0x%08X (unarmed is 0x%08X)", out.weapon, unarmed);
        logLine(b);
    }
    if (aiming && !loggedAim_) {
        loggedAim_ = true;
        const Vec3 d = out.aim - cam;
        char b[220];
        snprintf(b, sizeof(b), "LuzLink: combat: aiming; camera rot (%.2f, %.2f, %.2f), your heading %.2f, aim dir "
                 "(%.2f, %.2f, %.2f)", rot.x, rot.y, rot.z, ENTITY::GET_ENTITY_HEADING(me), d.x / 50, d.y / 50, d.z / 50);
        logLine(b);
    }
    return true;
}

bool LocalReader::readVitals(uint32_t now, VitalsState& out) {
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) return false;

    const int hp = ENTITY::GET_ENTITY_HEALTH(me);
    const int maxHp = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
    const bool isDead = ENTITY::IS_ENTITY_DEAD(me) != FALSE;
    const bool hpDropped = lastRawHp_ >= 0 && hp < lastRawHp_;
    lastRawHp_ = hp;

    // Stamina and body-part armour are sampled at ~5 Hz (or immediately on an HP drop).
    if (!slowVitalsAt_ || hpDropped || timeDiff(now, slowVitalsAt_) >= 200) {
        slowVitalsAt_ = now ? now : 1;
        lastStamina_ = PED::_GET_PED_STAMINA(me);
        lastStaminaMax_ = PED::_GET_PED_MAX_STAMINA(me);
        lastArmour_ = readArmourZones(me);

        // One-shot diagnostic probe log whenever GTA VI body-part armour slots change.
        const std::string probe = lastArmour_.probeString();
        if (probe != lastArmourProbe_ && armourProbeLogs_ < 32 &&
            (lastArmourProbe_.empty() || timeDiff(now, lastArmourLogAt_) >= 5000)) {
            lastArmourProbe_ = probe;
            lastArmourLogAt_ = now;
            armourProbeLogs_++;
            char b[256];
            std::snprintf(b, sizeof(b),
                          "LuzLink: vitals: armour zones: %s; hp %d/%d, stamina %.1f/%.1f",
                          probe.c_str(), hp, maxHp,
                          std::isfinite(lastStamina_) ? lastStamina_ : -1.f,
                          std::isfinite(lastStaminaMax_) ? lastStaminaMax_ : -1.f);
            logLine(b);
        }
    }

    const bool inv = ENTITY::GET_ENTITY_CAN_BE_DAMAGED(me) == FALSE;
    out = makeVitals(now, hp, maxHp, isDead, lastArmour_, lastStamina_, lastStaminaMax_, inv);
    return true;
}

bool LocalReader::read(uint32_t now, PedState& ped, VehicleState& veh, bool& hasVeh) {
    hasVeh = false;
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) {
        known_ = vehKnown_ = false;
        return false;
    }
    const Vec3 pos = fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
    ped.timeMs = now;
    ped.pos = pos;
    ped.vel = known_ ? velocity(pos, lastPos_, now - lastAt_) : Vec3{};
    lastPos_ = pos, lastAt_ = now, known_ = true;
    ped.heading = wrapAngle(ENTITY::GET_ENTITY_HEADING(me) / kHeadingScale);
    ped.model = modelOf(me);
    const int hp = ENTITY::GET_ENTITY_HEALTH(me), max = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
    ped.health = static_cast<uint8_t>(max > 0 ? std::fmin(100.f, std::fmax(0.f, 100.f * hp / max)) : 100);

    const bool inVehicle = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE);
    ped.move = moveOf(me, inVehicle);
    ped.seat = kNoSeat;
    ped.vehicle = 0;
    if (!inVehicle) {
        vehKnown_ = false;
        return true;
    }
    const Entity v = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!v.valid()) return true;
    if (v != lastVeh_) {  // another vehicle: a new id, so the puppet swaps its car too
        lastVeh_ = v;
        vehId_ = nextVehId_++;
        if (!nextVehId_) nextVehId_ = 1;
        vehKnown_ = false;
    }
    // Seat on the wire: the game's index + 1 (so the driver, -1 in GTA V, is 0); kNoSeat when unknown.
    const int seat = PED::GET_SEAT_PED_IS_USING(me);
    ped.seat = (seat >= -1 && seat < 0xFE) ? static_cast<uint8_t>(seat + 1) : kNoSeat;
    ped.vehicle = vehId_;

    const Vec3 vpos = fromGame(ENTITY::GET_ENTITY_COORDS(v, FALSE));
    veh.timeMs = now;
    veh.id = vehId_;
    veh.model = modelOf(v);
    veh.pos = vpos;
    veh.vel = vehKnown_ ? velocity(vpos, lastVehPos_, now - lastVehAt_) : Vec3{};
    lastVehPos_ = vpos, lastVehAt_ = now, vehKnown_ = true;
    veh.rot = fromGame(ENTITY::GET_ENTITY_ROTATION(v, 2));
    hasVeh = true;
    return true;
}

// ---- The puppet ---------------------------------------------------------------------------------------------------

const char* modeName(PuppetMode m) {
    switch (m) {
    case PuppetMode::Teleport: return "P1 teleport";
    case PuppetMode::Velocity: return "P2 velocity";
    default: return "?";
    }
}

bool Puppet::adopt(Entity ped, Vec3 pos, float heading) {
    destroy();
    if (!ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return false;
    ped_ = ped;
    borrowed_ = true;
    home_ = fromGame(ENTITY::GET_ENTITY_COORDS(ped_, FALSE));
    homeHeading_ = ENTITY::GET_ENTITY_HEADING(ped_);
    // Parked out of the world (T02: at 4000, 4000, 2500 when the story has it elsewhere): it goes back there on F9.
    // Beside you it stays where the puppet stopped, and the game's own following takes over again (2026-12-12:
    // sent back to where the ghost began, it looked wrong).
    // Unseen counts as parked too: a shell left beside you (after a reload, T25) is still the game's hidden one.
    parked_ = length(home_ - pos) > 150.f || !ENTITY::IS_ENTITY_VISIBLE(ped_);
    // Parked, the game keeps it hidden (T18, 2026-12-12: adopted and moved, but not seen). What it was is noted for
    // the log and given back on F9; meanwhile it is shown, unfrozen, with collision.
    wasVisible_ = ENTITY::IS_ENTITY_VISIBLE(ped_) != 0;
    wasNoCollision_ = ENTITY::GET_ENTITY_COLLISION_DISABLED(ped_) != 0;
    wasAlpha_ = ENTITY::GET_ENTITY_ALPHA(ped_);
    char note[160];
    std::snprintf(note, sizeof note, "%s: visible %d, alpha %d, collision %s, at %.0f %.0f %.0f",
                  parked_ ? "parked" : "beside you", wasVisible_, wasAlpha_, wasNoCollision_ ? "off" : "on", home_.x,
                  home_.y, home_.z);
    adoptNote_ = note;
    laterNote_.clear();
    adoptedAt_ = 0;
    rehidden_ = 0;
    reported_ = false;
    if (parked_) {
        ENTITY::FREEZE_ENTITY_POSITION(ped_, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(ped_, TRUE);
        ENTITY::RESET_ENTITY_ALPHA(ped_);
        ENTITY::SET_ENTITY_COLLISION(ped_, TRUE, TRUE, FALSE);
    }
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped_, TRUE);
    PED::SET_PED_KEEP_TASK(ped_, TRUE);
    keepInvincible();
    PED::SET_PED_CAN_RAGDOLL(ped_, FALSE);
    place(ped_, pos, 0);
    ENTITY::SET_ENTITY_HEADING(ped_, heading * kHeadingScale);
    return true;
}

Entity Puppet::release() {
    poses_.stop(ped_);
    const Entity e = ped_;
    if (e.valid()) entityUntrack(e);
    ped_ = Entity{};
    borrowed_ = false;
    destroy();  // its car and state; the ped is no longer its
    return e;
}

void Puppet::take(Entity body, Vec3 pos, float heading, bool keep) {
    destroy();
    if (!body.valid() || !ENTITY::DOES_ENTITY_EXIST(body)) return;
    ped_ = body;
    keep_ = keep;
    if (!keep) entityTrack(ped_);
    setupPed();
    place(ped_, pos, 0);
    ENTITY::SET_ENTITY_HEADING(ped_, heading * kHeadingScale);
}

bool Puppet::spawn(uint64_t model, Vec3 pos, float heading) {
    destroy();
    Ped p;
    if (!spawnPed(model, toGame(pos), heading * kHeadingScale, &p) || !p.valid()) return false;
    ped_ = p;
    entityTrack(ped_);  // gone with LuzLink on a reload (Insert), no puppet left standing
    setupPed();
    return true;
}

void Puppet::setupPed() {
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ped_, TRUE, TRUE);  // the game does not clean it up
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped_, TRUE);  // does not flee, fight or react on its own
    PED::SET_PED_KEEP_TASK(ped_, TRUE);
    keepInvincible();                                       // damage comes over the wire (S5.6), never subtracted locally
    PED::SET_PED_CAN_RAGDOLL(ped_, FALSE);                  // falls over only when the player does (below)
    // A spawned lead comes up hidden (visible off, alpha 0) but fully dressed: shown, it is the whole character
    // (T32, 2026-12-12). That was T07's "only the name tag".
    ENTITY::SET_ENTITY_VISIBLE(ped_, TRUE);
    ENTITY::SET_ENTITY_ALPHA(ped_, 255, FALSE);
}

void Puppet::keepInvincible() {
    if (!alive()) return;
    // Invincible prevents local death/HP loss, while CAN_BE_DAMAGED=TRUE keeps hit detection active for S5.6.
    ENTITY::SET_ENTITY_INVINCIBLE(ped_, TRUE);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(ped_, TRUE);
    const int maxHp = ENTITY::GET_ENTITY_MAX_HEALTH(ped_, FALSE);
    if (maxHp > 0 && ENTITY::GET_ENTITY_HEALTH(ped_) < maxHp)
        ENTITY::SET_ENTITY_HEALTH(ped_, maxHp, Entity{}, FALSE, FALSE);
}

void Puppet::setVitals(const VitalsState& v) {
    remoteVitals_ = v;
    haveVitals_ = true;
}

bool Puppet::pollHit(Entity local, uint32_t now, PuppetHit& out) {
    if (!alive()) return false;
    const bool byLocal =
        local.valid() && ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(ped_, local, FALSE, FALSE) != FALSE;
    const bool byAny = byLocal || ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ANY_PED(ped_) != FALSE;
    if (!byAny) return false;

    out = PuppetHit{};
    out.timeMs = now;
    out.byLocalPlayer = byLocal;
    const Entity damager = byLocal ? local : ENTITY::GET_LAST_ENTITY_TO_DAMAGE_ENTITY(ped_);
    alignas(16) uint32_t weaponBuf[4] = {};
    if (damager.valid()) {
        const float dmg =
            ENTITY::_GET_LAST_DAMAGE_DEALT_BY_ENTITY(ped_, damager, reinterpret_cast<uint64_t>(weaponBuf));
        if (std::isfinite(dmg) && dmg > 0.f && dmg < 1e6f) out.damage = dmg;
        out.weapon = weaponBuf[0];
    }
    alignas(16) int32_t boneBuf[4] = {};
    if (PED::GET_PED_LAST_DAMAGE_BONE(ped_, reinterpret_cast<uint64_t>(boneBuf))) out.bone = boneBuf[0];

    ENTITY::CLEAR_ENTITY_LAST_DAMAGE_ENTITY(ped_);
    PED::CLEAR_PED_LAST_DAMAGE_BONE(ped_);
    if (hitLogs_ < 16 && (!lastHitLogAt_ || timeDiff(now, lastHitLogAt_) >= 500)) {
        hitLogs_++;
        lastHitLogAt_ = now;
        char b[200];
        std::snprintf(b, sizeof(b),
                      "LuzLink: vitals: puppet hit observed (invincible, S5.6 hook): local=%d dmg=%.1f weapon=0x%08X bone=%d",
                      out.byLocalPlayer ? 1 : 0, out.damage, out.weapon, out.bone);
        logLine(b);
    }
    return true;
}

bool Puppet::alive() const { return ped_.valid() && ENTITY::DOES_ENTITY_EXIST(ped_); }

bool Puppet::ensureVehicle(const VehicleState& v) {
    if (veh_.valid() && vehId_ == v.id && vehModel_ == v.model && ENTITY::DOES_ENTITY_EXIST(veh_)) return true;
    if (seated_ && alive()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);  // out first: the old car goes
    if (veh_.valid() && !sharedCar_) deleteEntity(veh_);
    sharedCar_ = false;
    veh_ = {};
    seated_ = false;
    Vehicle car;
    if (!spawnVehicle(v.model, toGame(v.pos), v.rot.z, &car) || !car.valid()) return false;  // rot.z: degrees
    veh_ = car;
    entityTrack(veh_);
    vehModel_ = v.model;
    vehId_ = v.id;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh_, TRUE, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(veh_, TRUE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(veh_, TRUE, TRUE, FALSE);
    return true;
}

// P1 places the car every frame. P2 drives it by its velocity (plus a pull towards where it should be, at most 6 m/s)
// and places it only when it is 8 m off: placed every frame the wheels never turned and it slid (T10c, 2026-12-12).
// The handbrake stays off, as the puppet at the wheel has no driving task of its own.
bool Puppet::applyVehicle(const VehicleState& v, Vec3 at, PuppetMode mode) {
    VEHICLE::SET_VEHICLE_HANDBRAKE(veh_, FALSE);
    const Vec3 miss = v.pos - at;
    const bool distant = !haveTarget_ || length(miss) > 8.f;
    if (mode == PuppetMode::Teleport || distant) {
        if (mode != PuppetMode::Teleport && haveTarget_) snapped_ = true;
        place(veh_, v.pos, vehBias_);
        ENTITY::SET_ENTITY_ROTATION(veh_, toGame(v.rot), 2, FALSE);
        ENTITY::SET_ENTITY_VELOCITY(veh_, toGame(v.vel));
        return true;
    }
    Vec3 pull = miss * 2.f;
    const float p = length(pull);
    if (p > 6.f) pull = pull * (6.f / p);
    // At most 20 degrees a frame on each axis: one bad sample turned the car round for a frame (T10d, 2026-12-12).
    const Vec3 now = fromGame(ENTITY::GET_ENTITY_ROTATION(veh_, 2));
    auto step = [](float from, float to) {
        float d = std::fmod(to - from + 540.f, 360.f) - 180.f;
        return from + std::fmax(-20.f, std::fmin(20.f, d));
    };
    ENTITY::SET_ENTITY_ROTATION(veh_, toGame(Vec3{step(now.x, v.rot.x), step(now.y, v.rot.y), step(now.z, v.rot.z)}), 2,
                                FALSE);
    ENTITY::SET_ENTITY_VELOCITY(veh_, toGame(v.vel + pull));
    // Its turn comes from the rotation set above; a spin left from the physics would rock it until the next frame.
    ENTITY::SET_ENTITY_ANGULAR_VELOCITY(veh_, Vector3{});
    return false;
}

Vec3 Puppet::position() const {
    if (!alive()) return {};
    return fromGame(ENTITY::GET_ENTITY_COORDS(seated_ && veh_.valid() ? veh_ : ped_, FALSE));
}

void Puppet::apply(const PedState& s, const VehicleState* veh, PuppetMode mode, Entity local,
                   const Animation& pose, const GestureReader& gestures, Entity sharedCar) {
    if (!alive()) return;
    keepInvincible();
    if (sharedCar_ && (!ENTITY::DOES_ENTITY_EXIST(veh_) || (veh && sharedCar != veh_))) {
        veh_ = {};
        sharedCar_ = seated_ = false;
        leaving_ = 0;
    }
    if (sharedCar.valid() && veh && (!sharedCar_ || veh_ != sharedCar)) {
        if (veh_.valid() && !sharedCar_) deleteEntity(veh_);
        veh_ = sharedCar;
        vehId_ = veh->id;
        vehModel_ = veh->model;
        sharedCar_ = true;
        seated_ = false;
        leaving_ = 0;
    }
    // The parked lead stayed unseen though shown once (T18b: visible 0, collision off). Shown again every frame the
    // game hid it, and after 1.5 s the log says what came of it (visible now, and how often the game hid it again).
    if (!borrowed_ && !ENTITY::IS_ENTITY_VISIBLE(ped_)) {  // our own: shown again should anything hide it
        ENTITY::SET_ENTITY_VISIBLE(ped_, TRUE);
        ENTITY::SET_ENTITY_ALPHA(ped_, 255, FALSE);
    }
    if (borrowed_ && parked_) {
        if (!ENTITY::IS_ENTITY_VISIBLE(ped_)) {
            ENTITY::SET_ENTITY_VISIBLE(ped_, TRUE);
            ++rehidden_;
        }
        if (ENTITY::GET_ENTITY_COLLISION_DISABLED(ped_)) ENTITY::SET_ENTITY_COLLISION(ped_, TRUE, TRUE, FALSE);
        if (!adoptedAt_) adoptedAt_ = nowMs();
        if (!reported_ && nowMs() - adoptedAt_ > 1500) {
            reported_ = true;
            const Vec3 at = fromGame(ENTITY::GET_ENTITY_COORDS(ped_, FALSE));
            char note[200];
            std::snprintf(note, sizeof note,
                          "after 1.5 s: visible %d, to script %d, collision %s, hidden again %d times, at %.0f %.0f %.0f",
                          ENTITY::IS_ENTITY_VISIBLE(ped_) != 0, ENTITY::IS_ENTITY_VISIBLE_TO_SCRIPT(ped_) != 0,
                          ENTITY::GET_ENTITY_COLLISION_DISABLED(ped_) ? "off" : "on", rehidden_, at.x, at.y, at.z);
            laterNote_ = note;
        }
    }
    if (local.valid()) {  // the puppet drives your path a moment later: it must not hit you, nor your car
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(ped_, local, FALSE);
        if (veh_.valid()) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(veh_, local, FALSE);
        const Entity localVeh =
            PED::IS_PED_IN_ANY_VEHICLE(local, FALSE, FALSE, FALSE) ? PED::GET_VEHICLE_PED_IS_USING(local, FALSE) : Entity{};
        if (localVeh.valid() && localVeh != veh_) {
            ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(ped_, localVeh, FALSE);
            if (veh_.valid()) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(veh_, localVeh, FALSE);
        }
    }
    // How far the last order missed (for the HUD): where it stands now against where it was sent.
    const Vec3 at = fromGame(ENTITY::GET_ENTITY_COORDS(seated_ && veh_.valid() ? veh_ : ped_, FALSE));
    const Vec3 off = at - lastTarget_;
    error_ = haveTarget_ ? length(Vec3{off.x, off.y, 0}) : 0;  // across the ground
    errorZ_ = haveTarget_ ? off.z : 0;
    // What placing left over in height (only where it placed last frame, on level going): learnt into the bias.
    if (haveTarget_ && placed_ && std::fabs(lastVelZ_) < 1.f && std::fabs(off.z) < 2.f) {
        float& bias = seated_ ? vehBias_ : pedBias_;
        bias = std::fmax(-2.f, std::fmin(2.f, bias + 0.3f * off.z));
    }
    placed_ = false;
    snapped_ = false;

    if (!ground(s.move) || aiming_ || borrowed_ || seated_ || mode != PuppetMode::Velocity)
        poses_.stop(ped_);
    if (s.move == Move::Vehicle && veh && s.vehicle == veh->id) {
        lastMove_ = Move::Vehicle;
        if (!sharedCar_ && !ensureVehicle(*veh)) return;
        if (!seated_) {
            const int seat = s.seat == kNoSeat ? -1 : static_cast<int>(s.seat) - 1;
            if (sharedCar_ && (seat >= 15 || VEHICLE::GET_PED_IN_VEHICLE_SEAT(veh_, seat) == local)) return;
            // Our own puppet still had its go-to task: in a car that task drives (T36: the car shook all the time).
            if (!borrowed_) TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
            lastOrder_ = 0;
            PED::SET_PED_INTO_VEHICLE(ped_, veh_, seat);
            VEHICLE::SET_VEHICLE_ENGINE_ON(veh_, TRUE, TRUE, FALSE);
            seated_ = true;
        }
        placed_ = !sharedCar_ && applyVehicle(*veh, at, mode);
        lastVelZ_ = veh->vel.z;
        lastTarget_ = veh->pos;
        haveTarget_ = true;
        return;
    }
    if (seated_) {  // out of the car: it climbs out as you did (T10d: it was put out at once); the car stays
        const uint32_t now = nowMs();
        if (!leaving_) {
            TASK::TASK_LEAVE_VEHICLE(ped_, veh_, 0, Entity{}, 0, 0);
            leaving_ = now;
        }
        const bool inside = veh_.valid() && PED::IS_PED_IN_ANY_VEHICLE(ped_, FALSE, FALSE, FALSE);
        if (inside && now - leaving_ < 3000) {
            lastTarget_ = s.pos;
            haveTarget_ = true;
            return;  // still climbing out
        }
        if (inside) TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);  // three seconds and still in: out at once
        seated_ = false;
        leaving_ = 0;
    }

    const Vector3 target = toGame(s.pos);
    const float headingDeg = s.heading * kHeadingScale;  // in the game's unit
    switch (mode) {
    case PuppetMode::Teleport:
        place(ped_, s.pos, pedBias_);
        placed_ = true;
        lastVelZ_ = s.vel.z;
        ENTITY::SET_ENTITY_HEADING(ped_, headingDeg);
        ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(s.vel));
        break;
    case PuppetMode::Velocity: {
        const uint32_t now = nowMs();
        const float dt = lastApply_ ? (now - lastApply_) / 1000.f : 0.f;
        lastApply_ = now;
        const Vec3 miss = s.pos - at;
        const float missXY = lengthXY(miss);
        const bool rag = s.move == Move::Ragdoll;
        PED::SET_PED_CAN_RAGDOLL(ped_, rag ? TRUE : FALSE);
        const bool busy = PED::IS_PED_RAGDOLL(ped_) || TASK::IS_PED_GETTING_UP(ped_) ||
                          PED::IS_PED_CLIMBING(ped_) || PED::IS_PED_VAULTING(ped_) || ENTITY::IS_ENTITY_IN_AIR(ped_);
        if (actionMove(s.move)) {
            const bool water = s.move == Move::Swim || s.move == Move::Dive;
            const bool low = s.move == Move::Duck || s.move == Move::Cover;
            const Order order = motionOrder(lastMove_, s.move);
            if (s.move != lastMove_) {
                lastOrder_ = 0;
                if (!borrowed_ && !aiming_) {
                    if (order == Order::SkyDive) TASK::TASK_SKY_DIVE(ped_, FALSE);
                    if (order == Order::Parachute) TASK::TASK_PARACHUTE(ped_, TRUE, FALSE);
                    if (order == Order::Ladder && !busy)
                        TASK::TASK_CLIMB_LADDER(ped_, 1.f, FALSE, FALSE, 0.f, FALSE, target);
                }
                if (!busy && !aiming_) {
                    if (order == Order::Climb || order == Order::Jump)
                        ENTITY::SET_ENTITY_HEADING(ped_, headingDeg);
                    if (order == Order::Climb) TASK::TASK_CLIMB(ped_, FALSE);
                    if (order == Order::Jump) TASK::TASK_JUMP(ped_, FALSE);
                }
            }
            if (!borrowed_ && !aiming_ && !busy && (water || low) && (!lastOrder_ || now - lastOrder_ >= 400)) {
                lastOrder_ = now;
                if (water) {
                    const Vec3 to = s.pos + s.vel * 0.5f;
                    TASK::TASK_GO_TO_COORD_ANY_MEANS(ped_, toGame(to), 1.f, Entity{}, FALSE, 0, 0.f);
                } else {
                    TASK::TASK_DUCK(ped_, 450);
                }
            }
            // No ground order can cancel the jump or climb. If the local obstacle is missing,
            // follow the sampled path instead. Ragdoll only permits local physics, never forces a pose.
            if (length(miss) > 4.f) {
                snapped_ = true;
                place(ped_, s.pos, pedBias_);
            } else if (!rag && (!busy || water || airborne(s.move) || s.move == Move::Ladder))
                ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(follow3D(s.vel, miss)));
            if (!rag && !busy && !aiming_)
                PED::SET_PED_DESIRED_HEADING(ped_, headingDeg);
            break;
        }
        const bool fallen = s.move == Move::Dead || (haveVitals_ && remoteVitals_.dead());
        if (lastMove_ == Move::Swim || lastMove_ == Move::Dive) {
            if (!borrowed_ && !aiming_ && !busy && !fallen) TASK::TASK_STAND_STILL(ped_, 100);
        }
        const bool down = fallen || busy;
        if (actionMove(lastMove_)) {
            lastOrder_ = 0;
            if (!fallen && (std::fabs(miss.z) > 1.f || (lastMove_ == Move::Ragdoll && missXY > 1.f))) {
                snapped_ = true;
                place(ped_, s.pos, pedBias_);
                break;
            }
        }
        if (down || pose.pose == Pose::Off) poses_.stop(ped_);
        if (!aiming_ && !borrowed_ && !down && ground(s.move) && pose.pose != Pose::Off && poses_.apply(ped_, pose, gestures, now, at)) {
            lastOrder_ = 0;
            // Do not cancel a pose with a go-to or a stand-still task. A scenario anchors its own body,
            // and Door/Item own their own facing towards the target object.
            if (pose.pose != Pose::Scenario) {
                if (length(miss) > 4.f) {
                    place(ped_, s.pos, pedBias_);
                    snapped_ = true;
                } else if (missXY > 0.3f || lengthXY(s.vel) > 0.1f) {
                    ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(follow3D(s.vel, miss)));
                }
                if (pose.pose != Pose::Door && pose.pose != Pose::Item)
                    PED::SET_PED_DESIRED_HEADING(ped_, headingDeg);
            }
            break;
        }
        const bool moving = ground(s.move) && s.move != Move::Still;
        // Its heading in radians from a direction across the ground, by the offset learnt from your own walking
        // (T05: radians; the game counts them anticlockwise, so only the zero point is learnt).
        auto headingOf = [&](Vec3 d) { return std::atan2(d.y, d.x) + headingOffset_; };
        if (moving && lengthXY(s.vel) > 1.5f) {
            const float d = std::remainder(s.heading * kHeadingScale - std::atan2(s.vel.y, s.vel.x), 2.f * kPi);
            offSin_ += (std::sin(d) - offSin_) * 0.05f;
            offCos_ += (std::cos(d) - offCos_) * 0.05f;
            headingOffset_ = std::atan2(offSin_, offCos_);
        }
        Vec3 go{};
        float face = s.heading * kHeadingScale;
        bool steer = false;
        if (missXY > 12.f && !down) {
            snapped_ = true;
            place(ped_, s.pos, pedBias_);  // far behind (a teleport, a load): there at once
        } else if (!down && (moving || missXY > 0.6f)) {
            // Your velocity plus a pull to where you were: gentle near (at most 3 m/s), harder the further it is
            // (8 m/s from 5 m on), so it runs to catch up instead of jumping (T16). It faces the way it goes, so the
            // pull steers it back onto your path instead of pushing it sideways (T16b: it slid sideways).
            Vec3 pull = Vec3{miss.x, miss.y, 0} * 2.5f;
            const float p = lengthXY(pull), cap = std::fmin(8.f, 3.f + missXY);
            if (p > cap) pull = pull * (cap / p);
            go = Vec3{s.vel.x + pull.x, s.vel.y + pull.y, s.vel.z};
            // Facing: your heading, turned towards the pull by at most 50 degrees while you move, so a small
            // correction never spins it round (T22: it still turned now and then). Only catching up from standing
            // (you still, it off) faces wholly where it goes, and only from 1.2 m/s on.
            const float speed = lengthXY(go);
            if (moving && lengthXY(s.vel) > 1.f && speed > 0.8f) {
                const float d = std::remainder(headingOf(go) - face, 2.f * kPi);
                face += std::fmax(-0.87f, std::fmin(0.87f, d));
                steer = true;
            } else if (speed > 1.2f) {
                face = headingOf(go);
                steer = true;
            }
            ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(go));
            // LuzLink's own puppet has no walk of its own (the game's lead has its companion's): pushed only, it stood
            // in its idle, shook and jumped after you (T33). A go-to task, renewed every 0.4 s towards a point half a
            // second ahead, gives it legs; the push above keeps it on your path (T34: the task alone made it run).
            if (!borrowed_ && !aiming_) {  // aiming: the aim task walks it
                const uint32_t t = nowMs();
                if (t - lastOrder_ > 400) {
                    lastOrder_ = t;
                    const Vec3 to = s.pos + Vec3{go.x, go.y, 0} * 0.5f;
                    const float pace = std::fmax(1.f, std::fmin(3.f, gaitFor(lengthXY(go))));
                    TASK::TASK_GO_TO_COORD_ANY_MEANS(ped_, toGame(to), pace, Entity{}, FALSE, 0, 0.f);
                }
            }
        } else if (fallen) {
            ENTITY::SET_ENTITY_VELOCITY(ped_, Vector3{});
        }
        if (!down && !borrowed_ && !aiming_ && !steer && lastOrder_) {  // arrived: stand, no task left
            TASK::TASK_STAND_STILL(ped_, 500);
            lastOrder_ = 0;
        }
        // Standing where it should: left alone (T16b: it looked odd standing, pushed every frame), only turned to
        // your heading by its own animation.
        // The gait from the speed it goes, eased over ~0.2 s.
        const float want = fallen || !steer ? 0.f : gaitFor(lengthXY(go));
        gait_ += (want - gait_) * std::fmin(1.f, dt * 5.f);
        TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(ped_, gait_);
        if (!down) {
            PED::SET_PED_DESIRED_HEADING(ped_, face);
            if (steer || !aiming_) {
                const float cur = ENTITY::GET_ENTITY_HEADING(ped_);
                ENTITY::SET_ENTITY_HEADING(ped_, turnTowards(cur, face, dt, steer ? 8.f : 4.f));
            }
        }
        break;
    }
    default: break;
    }
    lastMove_ = s.move;
    lastTarget_ = s.pos;
    haveTarget_ = true;
    lookAround(local);
}

// S2.5: the head where the partner looks (their camera's point, from their head), or at you when they look at you.
// VI has no TASK_LOOK_AT_COORD any more: SET_IK_TARGET with the head part (1), no entity, a world point, held each
// frame (blend 250 ms in and out). In a car the game's own head moves stay.
bool g_lookOn = false;  // [ghost] look=1 (S2.5 parked: T92, 2026-12-13 "klappt nicht richtig")
void setLook(bool on) { g_lookOn = on; }

uint32_t lastSpeech(Entity ped) {
    if (!ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return 0;
    return AUDIO::_GET_LAST_PLAYED_SPEECH_FOR_PED(ped);
}

// PLAY_PED_AMBIENT_SPEECH_NATIVE takes the ped and a pointer P (read offline, 2026-12-13, handler 0x4BF3050 ->
// 0x4C0D280 -> 0x2AAA9E0): the request starts at P+8. +0x08 a name string object (none here); +0x10 the context
// hash, taken as it is when not 0 (so no name is needed); +0x14 a voice hash (0: the ped's own); +0x18 a variation;
// +0x1C a speech parameter; +0x20..0x28 ints; +0x2C a listener entity (16 bytes, none); +0x3C..0x47 flags; +0x48,
// +0x4C ints. All else 0. The scripts never call it, so nothing of the game's own is copied.
bool speak(Entity ped, uint32_t context) {
    if (!context || !ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return false;
    alignas(16) uint8_t p[0x60] = {};
    std::memcpy(p + 0x10, &context, 4);
    return AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, reinterpret_cast<Any>(p)) != 0;
}

void Puppet::lookAround(Entity local) {
    if (!g_lookOn || !haveAim_ || PED::IS_PED_IN_ANY_VEHICLE(ped_, FALSE, FALSE, FALSE)) return;
    const Vec3 head = fromGame(ENTITY::GET_ENTITY_COORDS(ped_, FALSE)) + Vec3{0, 0, 0.65f};
    Vec3 yours{};
    const bool haveYou = local.valid() && ENTITY::DOES_ENTITY_EXIST(local);
    if (haveYou) yours = fromGame(ENTITY::GET_ENTITY_COORDS(local, FALSE)) + Vec3{0, 0, 0.65f};
    const Look l = lookFor(head, ENTITY::GET_ENTITY_HEADING(ped_) * kHeadingScale, head, aim_, haveYou ? &yours : nullptr);
    if (l.atYou != lookAtYou_) {
        lookAtYou_ = l.atYou;
        logLine(l.atYou ? "LuzLink: look: the partner looks at you" : "LuzLink: look: the partner looks away");
    }
    if (!l.on) {
        lookSince_ = 0;
        return;
    }
    PED::SET_PED_CAN_HEAD_IK(ped_, TRUE);
    PED::SET_IK_TARGET(ped_, 1, Entity{}, -1, toGame(l.at), 0, 250, 250);
    if (!lookSince_) lookSince_ = nowMs();
    if (lookChecks_ < 6 && nowMs() - lookSince_ > 2000) {  // does the game agree? (for the log, T86)
        lookChecks_++;
        lookSince_ = nowMs();
        char b[200];
        std::snprintf(b, sizeof b, "LuzLink: look: head to (%.1f, %.1f, %.1f)%s; the game says looking there: %d",
                      l.at.x, l.at.y, l.at.z, l.atYou ? " (you)" : "",
                      TASK::_IS_PED_LOOKING_AT_COORD(ped_, toGame(l.at), 2.f) ? 1 : 0);
        logLine(b);
    }
}

void Puppet::equip(uint32_t weapon) {
    weapon_ = weapon;
    char b[200];
    if (!weapon) {
        const uint32_t unarmed = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(ped_);
        WEAPON::SET_CURRENT_PED_WEAPON(ped_, unarmed, TRUE, 0, FALSE, FALSE, 0);
        snprintf(b, sizeof(b), "LuzLink: combat: puppet unarmed (0x%08X), holds 0x%08X now", unarmed,
                 WEAPON::GET_SELECTED_PED_WEAPON(ped_));
        logLine(b);
        return;
    }
    const bool had = WEAPON::HAS_PED_GOT_WEAPON(ped_, weapon, 0, FALSE);
    const bool given = had || giveWeapon(ped_, weapon);
    WEAPON::SET_CURRENT_PED_WEAPON(ped_, weapon, TRUE, 0, FALSE, FALSE, 0);
    WEAPON::SET_PED_INFINITE_AMMO_CLIP(ped_, TRUE);
    snprintf(b, sizeof(b), "LuzLink: combat: puppet weapon 0x%08X: %s, holds 0x%08X now", weapon,
             had ? "had it" : given ? "given" : "giveWeapon refused", WEAPON::GET_SELECTED_PED_WEAPON(ped_));
    logLine(b);
}

void Puppet::setCombat(const CombatState& c) {
    if (!alive()) return;
    if (c.weapon != weapon_) equip(c.weapon);
    // Aiming is parked (T50-T50d, 2026-12-12): VI has no aim-at-point task left; TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD
    // aims only while walking to a point and stops on arrival, _SET_PED_FORCE_AIM does nothing on it. Weapon in hand
    // and shots work. Research in docs/research/combat.md.
    const bool was = aiming_;
    aiming_ = false;
    if (aiming_ != was && aimLogs_ < 60) {
        aimLogs_++;
        logLine(aiming_ ? "LuzLink: combat: puppet told to aim" : "LuzLink: combat: puppet told to stop aiming");
    }
    aim_ = c.aim;
    haveAim_ = true;
    // Shots: as many as you fired since the last state (at most 6 at once), from its hand towards your aim. Seen
    // and heard; they hit nothing yet (damage 0): hits come over the wire later, decided by the shooter.
    const uint16_t fired = haveCombat_ ? static_cast<uint16_t>(c.shots - shots_) : 0;
    shots_ = c.shots;
    haveCombat_ = true;
    if (!fired || !c.weapon) return;
    const Vec3 at = position();
    Vec3 dir = c.aim - (at + Vec3{0, 0, 0.6f});
    const float n = length(dir);
    if (n < 0.1f) return;
    dir = dir * (1.f / n);
    const Vec3 muzzle = at + Vec3{0, 0, 0.6f} + dir * 0.9f;
    for (uint16_t i = 0; i < std::min<uint16_t>(fired, 6); i++)
        MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(toGame(muzzle), toGame(c.aim), 0, TRUE, c.weapon, ped_, TRUE, -1.f,
                                                 FALSE);
    static bool logged = false;
    if (!logged) {
        logged = true;
        logLine("LuzLink: combat: puppet fired (SHOOT_SINGLE_BULLET_BETWEEN_COORDS)");
    }
}

void Puppet::destroy() {
    poses_.stop(ped_);
    if (borrowed_ && alive()) {  // the game's own lead: never deleted, handed back where it stood
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped_, FALSE);
        PED::SET_PED_KEEP_TASK(ped_, FALSE);
        ENTITY::SET_ENTITY_INVINCIBLE(ped_, FALSE);
        ENTITY::SET_ENTITY_VELOCITY(ped_, Vector3{});
        PED::SET_PED_CAN_RAGDOLL(ped_, TRUE);
        if (parked_) {  // as the game had it: back in its place, hidden and held still as it was
            ENTITY::SET_ENTITY_COORDS(ped_, toGame(home_), FALSE, FALSE, FALSE, FALSE, -1.f);
            ENTITY::SET_ENTITY_HEADING(ped_, homeHeading_);
            if (!wasVisible_) ENTITY::SET_ENTITY_VISIBLE(ped_, FALSE);
            if (wasAlpha_ >= 0 && wasAlpha_ < 255) ENTITY::SET_ENTITY_ALPHA(ped_, wasAlpha_, FALSE);
            if (wasNoCollision_) ENTITY::SET_ENTITY_COLLISION(ped_, FALSE, FALSE, FALSE);
            ENTITY::FREEZE_ENTITY_POSITION(ped_, TRUE);
        }
        ped_ = Entity{};
    }
    borrowed_ = false;
    // The game's own lead (S1.5 swap, or one spawnPed handed out: a persistent character) is never released: released,
    // the story shows it again (2026-12-13, a second Jason). Hidden and kept instead.
    if (ped_.valid() && !keep_ && ENTITY::DOES_ENTITY_EXIST(ped_) &&
        PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(ped_).valid())
        keep_ = true;
    if (ped_.valid() && keep_) {  // the game's own lead (S1.5 swap): hidden and kept for the session's end
        entityUntrack(ped_);
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(ped_, FALSE);
        ENTITY::SET_ENTITY_COLLISION(ped_, FALSE, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(ped_, TRUE);
        ped_ = Entity{};
    }
    keep_ = false;
    if (ped_.valid()) deleteEntity(ped_);
    if (veh_.valid() && !sharedCar_) deleteEntity(veh_);
    sharedCar_ = false;
    ped_ = veh_ = Entity{};
    seated_ = haveTarget_ = false;
    vehModel_ = 0;
    vehId_ = 0;
    error_ = errorZ_ = 0;
    snapped_ = false;
    pedBias_ = vehBias_ = gait_ = 0;
    placed_ = false;
    lastApply_ = lastOrder_ = 0;
    lastMove_ = Move::Still;
    weapon_ = 0xFFFFFFFF;
    haveCombat_ = aiming_ = aimLogged_ = false;
    aimOrder_ = 0;
    remoteVitals_ = {};
    haveVitals_ = false;
    hitLogs_ = 0;
    lastHitLogAt_ = 0;
}

}  // namespace luzlink::game
