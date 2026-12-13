#include "luzlink/look.h"
#include "game.h"
#include "safe_ecs.h"
#include "vehdetail.h"
#include "luzlink/motion.h"

#include <cstring>
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace luzlink::game {

namespace {

constexpr uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull;
constexpr uint64_t kDeleteEntity = 0x42E65B68B32C7387ull;
constexpr uint64_t kIsModelValid = 0xF848F103C6D37271ull;
constexpr uint64_t kIsModelInCdimage = 0x8E930071290C4928ull;
constexpr uint64_t kRequestModel = 0x9DB903CF05D701C5ull;
constexpr uint64_t kHasModelLoaded = 0x622A2E49ED7C4747ull;
constexpr uint64_t kSetModelNoLongerNeeded = 0xD742B065B5269106ull;

LocalFrameCache g_frameCache{};

struct PrewarmEntry {
    uint32_t requestedAt = 0;
    uint32_t lastTouchedAt = 0;
    bool requested = false;
};
std::unordered_map<uint64_t, PrewarmEntry> g_prewarmCache;
uint32_t g_lastPrewarmPruneAt = 0;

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

const LocalFrameCache& beginLocalFrame(uint32_t now) {
    LocalFrameCache f{};
    f.now = now;
    f.valid = true;
    f.me = PLAYER::PLAYER_PED_ID();
    f.playerId = PLAYER::PLAYER_ID();
    f.meValid = f.me.valid() && ENTITY::DOES_ENTITY_EXIST(f.me) != FALSE;
    if (f.meValid) {
        f.meDead = ENTITY::IS_ENTITY_DEAD(f.me) != FALSE;
        f.myPos = fromGame(ENTITY::GET_ENTITY_COORDS(f.me, FALSE));
        f.myHeading = ENTITY::GET_ENTITY_HEADING(f.me);
        f.myModel = modelOf(f.me);
        f.inVehicle = PED::IS_PED_IN_ANY_VEHICLE(f.me, FALSE, FALSE, FALSE) != FALSE;
        if (f.inVehicle) {
            f.myCar = PED::GET_VEHICLE_PED_IS_USING(f.me, FALSE);
            f.mySeat = (f.myCar.valid() && ecs::canUsePedSeat(f.me)) ? PED::GET_SEAT_PED_IS_USING(f.me) : -2;
        }
    }
    f.secondaryPed = PLAYER::VI_GET_SECONDARY_PLAYER_PED();
    g_frameCache = f;
    return g_frameCache;
}

const LocalFrameCache& localFrame() { return g_frameCache; }

void invalidateLocalFrame() { g_frameCache = LocalFrameCache{}; }

WarmState prewarmModel64(uint64_t modelKey, uint32_t nowMs, uint32_t timeoutMs) {
    if (!modelKey) return WarmState::Failed;
    if (nativeExists(kHasModelLoaded) && lh::invoke<BOOL>(kHasModelLoaded, modelKey) != FALSE) {
        auto it = g_prewarmCache.find(modelKey);
        if (it != g_prewarmCache.end()) it->second.lastTouchedAt = nowMs;
        return WarmState::Ready;
    }
    if (nativeExists(kIsModelValid) && lh::invoke<BOOL>(kIsModelValid, modelKey) == FALSE) return WarmState::Failed;
    if (nativeExists(kIsModelInCdimage) && lh::invoke<BOOL>(kIsModelInCdimage, modelKey) == FALSE)
        return WarmState::Failed;

    auto& entry = g_prewarmCache[modelKey];
    if (!entry.requested) {
        if (g_prewarmCache.size() > 64) {
            auto oldest = g_prewarmCache.begin();
            for (auto it = g_prewarmCache.begin(); it != g_prewarmCache.end(); ++it) {
                if (it->first != modelKey && timeDiff(it->second.lastTouchedAt, oldest->second.lastTouchedAt) < 0)
                    oldest = it;
            }
            if (oldest != g_prewarmCache.end() && oldest->first != modelKey) {
                if (oldest->second.requested && nativeExists(kSetModelNoLongerNeeded))
                    lh::invoke<void>(kSetModelNoLongerNeeded, oldest->first);
                g_prewarmCache.erase(oldest);
            }
        }
        if (nativeExists(kRequestModel)) lh::invoke<void>(kRequestModel, modelKey, FALSE);
        entry.requested = true;
        entry.requestedAt = nowMs;
        entry.lastTouchedAt = nowMs;
        return WarmState::Loading;
    }
    entry.lastTouchedAt = nowMs;
    if (timeDiff(nowMs, entry.requestedAt) >= static_cast<int32_t>(timeoutMs)) return WarmState::Failed;
    return WarmState::Loading;
}

void tickPrewarmCleanup(uint32_t nowMs) {
    if (g_prewarmCache.empty()) return;
    if (g_lastPrewarmPruneAt && timeDiff(nowMs, g_lastPrewarmPruneAt) < 2000) return;
    g_lastPrewarmPruneAt = nowMs ? nowMs : 1u;
    for (auto it = g_prewarmCache.begin(); it != g_prewarmCache.end();) {
        if (timeDiff(nowMs, it->second.lastTouchedAt) >= 12000) {
            if (it->second.requested && nativeExists(kSetModelNoLongerNeeded))
                lh::invoke<void>(kSetModelNoLongerNeeded, it->first);
            it = g_prewarmCache.erase(it);
        } else {
            ++it;
        }
    }
}

void releasePrewarmedModels() {
    if (nativeExists(kSetModelNoLongerNeeded)) {
        for (const auto& [modelKey, entry] : g_prewarmCache) {
            if (entry.requested) lh::invoke<void>(kSetModelNoLongerNeeded, modelKey);
        }
    }
    g_prewarmCache.clear();
    g_lastPrewarmPruneAt = 0;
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
    alignas(16) Entity copy = e;
    lh::invoke<void>(kDeleteEntity, reinterpret_cast<uint64_t>(&copy));  // the game clears COPY when it deleted it
    if (!copy.valid() && !ENTITY::DOES_ENTITY_EXIST(e)) {
        e = Entity{};
        return true;
    }
    // Not ours to delete (the game checks the creating script): out of sight and released instead.
    ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_COORDS(e, Vector3{0, 0, -500.f, 0}, FALSE, FALSE, FALSE, FALSE, -1.f);
    alignas(16) Entity tmp = e;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<uint64_t>(&tmp));
    e = Entity{};
    return false;
}

// ---- The local player ---------------------------------------------------------------------------------------------

namespace {

Move moveOf(Entity p, bool inVehicle) {
    const auto& lf = localFrame();
    const bool dead = (lf.valid && p == lf.me) ? lf.meDead : (ENTITY::IS_ENTITY_DEAD(p) != FALSE);
    if (dead) return Move::Dead;
    if (inVehicle) return Move::Vehicle;
    if (PED::IS_PED_RAGDOLL(p)) return Move::Ragdoll;
    if (PED::IS_PED_SWIMMING(p))
        return PED::IS_PED_SWIMMING_UNDER_WATER(p) ? Move::Dive : Move::Swim;
    if (PED::_IS_PED_CLIMBING_LADDER(p)) return Move::Ladder;
    if (PED::IS_PED_VAULTING(p)) return Move::Vault;
    if (PED::IS_PED_CLIMBING(p)) return Move::Climb;
    const bool air = ENTITY::IS_ENTITY_IN_AIR(p) != FALSE;
    if (air) {
        if (PED::IS_PED_IN_PARACHUTE_FREE_FALL(p)) return Move::FreeFall;
        if (ecs::canUsePedIntelligence(p) && PED::GET_PED_PARACHUTE_STATE(p) == 2) return Move::Parachute;
        if (PED::IS_PED_JUMPING(p)) return Move::Jump;
        if (PED::IS_PED_FALLING(p)) return Move::Fall;
        return Move::Jump;  // IS_PED_JUMPING can stay false under larp
    }
    if (PED::IS_PED_JUMPING(p)) return Move::Jump;
    if (PED::IS_PED_GOING_INTO_COVER(p) || PED::IS_PED_AIMING_FROM_COVER(p)) return Move::Cover;
    // Note: 0x4A3A181499F79EF6 (named PED::IS_PED_DUCKING in natives.h) is _IS_PED_EFFECT_ACTIVE in 1.0.2.1
    // (0x04BD0260 -> 0x02DBE800), which triggers false Move::Duck whenever a ped status effect is active.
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
    const auto& lf = localFrame();
    const Entity me = lf.valid ? lf.me : PLAYER::PLAYER_PED_ID();
    if (me.valid() && PED::IS_PED_SHOOTING(me)) {
        shots_++;
        if (!loggedShot_) {
            loggedShot_ = true;
            logLine("LuzLink: combat: your first shot seen (IS_PED_SHOOTING)");
        }
    }
}

bool LocalReader::readCombat(uint32_t now, CombatState& out) {
    const auto& lf = localFrame();
    const Entity me = lf.valid ? lf.me : PLAYER::PLAYER_PED_ID();
    if (!(lf.valid ? lf.meValid : (me.valid() && ENTITY::DOES_ENTITY_EXIST(me)))) return false;
    out.timeMs = now;
    out.weapon = WEAPON::GET_SELECTED_PED_WEAPON(me);
    if (me != cachedMetaPed_ || cachedUnarmedHash_ == 0) {
        cachedUnarmedHash_ = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me);
    }
    const uint32_t unarmed = cachedUnarmedHash_;
    if (out.weapon == unarmed) out.weapon = 0;
    // Skip aim/reload spinlock natives completely while unarmed; when armed, use the two reliable GTA VI getters.
    bool aiming = false;
    bool reloading = false;
    if (out.weapon != 0) {
        const bool aimCam = CAM::IS_AIM_CAM_ACTIVE() != FALSE;
        const bool pedAim = aimCam || (PED::_IS_PED_AIMING(me) != FALSE);
        aiming = pedAim;
        reloading = PED::IS_PED_RELOADING(me) != FALSE;
        const int sig = (aimCam ? 1 : 0) | (pedAim ? 2 : 0);
        if (sig != aimSig_ && aimLogs_ < 16) {
            aimLogs_++;
            aimSig_ = sig;
            char b[160];
            snprintf(b, sizeof(b), "LuzLink: combat: you aim: cam %d ped %d", aimCam ? 1 : 0, pedAim ? 1 : 0);
            logLine(b);
        }
    }
    // S5.2: a silencer on it (weapon object flag, docs/research/combat.md §6): the partner hears no bang.
    // No silencer check yet: the "_IS_PED_CURRENT_WEAPON_SILENCED" hash is _IS_PED_CURRENT_WEAPON_HOLSTERED in VI
    // (natives check 2026-12-13), so it marked holstered guns as silenced. The partner always hears the shot.
    const bool silenced = false;
    out.flags = static_cast<uint8_t>((out.weapon ? kArmed : 0) | (aiming ? kAiming : 0) |
                                     (reloading ? kReloading : 0) | (silenced ? kSilenced : 0));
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
    const auto& lf = localFrame();
    const Entity me = lf.valid ? lf.me : PLAYER::PLAYER_PED_ID();
    if (!(lf.valid ? lf.meValid : (me.valid() && ENTITY::DOES_ENTITY_EXIST(me)))) return false;

    const bool pedChanged = me != cachedMetaPed_;
    if (pedChanged || !maxMetaAt_ || timeDiff(now, maxMetaAt_) >= 5000) {
        cachedMetaPed_ = me;
        maxMetaAt_ = now ? now : 1u;
        cachedMaxHp_ = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
        lastStaminaMax_ = PED::_GET_PED_MAX_STAMINA(me);
        for (size_t i = 0; i < kArmourZones; ++i)
            lastArmour_.max[i] = PED::VI_GET_PED_VITAL_MAX(me, static_cast<int>(i));
    }
    const int hp = (lastHpAt_ == now && !pedChanged) ? lastHpRead_ : ENTITY::GET_ENTITY_HEALTH(me);
    const int maxHp = cachedMaxHp_;
    const bool isDead = lf.valid ? lf.meDead : (ENTITY::IS_ENTITY_DEAD(me) != FALSE);
    const bool hpDropped = lastRawHp_ >= 0 && hp < lastRawHp_;
    lastRawHp_ = hp;

    // Stamina and body-part armour currents are sampled at ~3 Hz (or immediately on an HP drop); maxes cached 5 s.
    if (!slowVitalsAt_ || pedChanged || hpDropped || timeDiff(now, slowVitalsAt_) >= 350) {
        slowVitalsAt_ = now ? now : 1u;
        lastStamina_ = PED::_GET_PED_STAMINA(me);
        for (size_t i = 0; i < kArmourZones; ++i)
            lastArmour_.cur[i] = PED::VI_GET_PED_VITAL(me, static_cast<int>(i));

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

    if (!invCheckedAt_ || pedChanged || timeDiff(now, invCheckedAt_) >= 500) {
        invCheckedAt_ = now ? now : 1u;
        cachedInvincible_ = ENTITY::GET_ENTITY_CAN_BE_DAMAGED(me) == FALSE;
    }
    out = makeVitals(now, hp, maxHp, isDead, lastArmour_, lastStamina_, lastStaminaMax_, cachedInvincible_);
    return true;
}

bool LocalReader::read(uint32_t now, PedState& ped, VehicleState& veh, bool& hasVeh) {
    hasVeh = false;
    const auto& lf = localFrame();
    const Entity me = lf.valid ? lf.me : PLAYER::PLAYER_PED_ID();
    if (!(lf.valid ? lf.meValid : (me.valid() && ENTITY::DOES_ENTITY_EXIST(me)))) {
        known_ = vehKnown_ = false;
        return false;
    }
    const Vec3 pos = lf.valid ? lf.myPos : fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
    ped.timeMs = now;
    ped.pos = pos;
    ped.vel = known_ ? velocity(pos, lastPos_, now - lastAt_) : Vec3{};
    lastPos_ = pos, lastAt_ = now, known_ = true;
    ped.heading = wrapAngle((lf.valid ? lf.myHeading : ENTITY::GET_ENTITY_HEADING(me)) / kHeadingScale);
    ped.model = (lf.valid && lf.myModel) ? lf.myModel : modelOf(me);
    if (me != cachedMetaPed_ || !maxMetaAt_ || timeDiff(now, maxMetaAt_) >= 5000) {
        cachedMaxHp_ = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
        if (me != cachedMetaPed_) {
            cachedUnarmedHash_ = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me);
            lastStaminaMax_ = PED::_GET_PED_MAX_STAMINA(me);
            for (size_t i = 0; i < kArmourZones; ++i)
                lastArmour_.max[i] = PED::VI_GET_PED_VITAL_MAX(me, static_cast<int>(i));
            cachedMetaPed_ = me;
        }
        maxMetaAt_ = now ? now : 1u;
    }
    const int hp = ENTITY::GET_ENTITY_HEALTH(me);
    lastHpRead_ = hp;
    lastHpAt_ = now;
    const int max = cachedMaxHp_;
    ped.health = static_cast<uint8_t>(max > 0 ? std::fmin(100.f, std::fmax(0.f, 100.f * hp / max)) : 100);

    const bool inVehicle = lf.valid ? lf.inVehicle : (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) != FALSE);
    ped.move = moveOf(me, inVehicle);
    if (coverPed_ != me) cover_ = {};
    coverPed_ = me;
    if (holdCover) ped.move = cover_.sample(ped.move, ped.pos, ped.vel);
    ped.seat = kNoSeat;
    ped.vehicle = 0;
    if (!inVehicle) {
        vehKnown_ = false;
        return true;
    }
    const Entity v = lf.valid ? lf.myCar : PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!v.valid()) return true;
    if (v != lastVeh_) {  // another vehicle: a new id, so the puppet swaps its car too
        lastVeh_ = v;
        vehId_ = nextVehId_++;
        if (!nextVehId_) nextVehId_ = 1;
        vehKnown_ = false;
    }
    // Seat on the wire: the game's index + 1 (so the driver, -1 in GTA V, is 0); kNoSeat when unknown.
    const int seat = lf.valid ? lf.mySeat : (ecs::canUsePedSeat(me) ? PED::GET_SEAT_PED_IS_USING(me) : -2);
    ped.seat = (seat >= -1 && seat < 0xFE) ? static_cast<uint8_t>(seat + 1) : kNoSeat;
    ped.vehicle = vehId_;

    const Vec3 vpos = fromGame(ENTITY::GET_ENTITY_COORDS(v, FALSE));
    veh.timeMs = now;
    veh.id = vehId_;
    veh.model = modelOf(v);
    veh.pos = vpos;
    veh.vel = vehKnown_ ? velocity(vpos, lastVehPos_, now - lastVehAt_) : Vec3{};
    lastVehPos_ = vpos, lastVehAt_ = now, vehKnown_ = true;
    veh.rot = rotRadToDeg(fromGame(ENTITY::GET_ENTITY_ROTATION(v, 2)));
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

void Puppet::setPaused(bool paused) {
    if (pausePed_.active == paused && (paused || !pauseCar_.active)) return;
    const Entity local = activeLocalPed();
    if (paused && (!alive() || ped_ == local)) return;
    const auto transition = [paused](Entity e, PauseFreeze& state, bool streaming) {
        if (!e.valid() || !ENTITY::DOES_ENTITY_EXIST(e)) { state = {}; return; }
        const bool held = streaming || (paused && ENTITY::_IS_ENTITY_FROZEN(e));
        const auto action = state.step(paused, held);
        if (action == FreezeAction::Freeze) {
            ENTITY::SET_ENTITY_VELOCITY(e, Vector3{});
            ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
        } else if (action == FreezeAction::Thaw) {
            ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
        }
    };
    if (paused) { endPosture(); poses_.stop(ped_); }
    transition(ped_, pausePed_, farParked_ || collisionFrozen_);
    const bool localRide = paused && seated_ && veh_.valid() && local.valid() &&
                           PED::IS_PED_IN_ANY_VEHICLE(local, FALSE, FALSE, FALSE) &&
                           PED::GET_VEHICLE_PED_IS_USING(local, FALSE) == veh_;
    if (pauseCar_.active || (paused && seated_ && !sharedCar_ && veh_.valid() && !localRide))
        transition(veh_, pauseCar_, false);
    lastApply_ = lastOrder_ = 0;
    haveTarget_ = snapped_ = placed_ = false;
    error_ = errorZ_ = gait_ = 0;
}

void Puppet::endPosture() {
    if ((crouching_ || leaning_) && alive() && !borrowed_ && ped_ != activeLocalPed()) {
        if (crouching_) TASK::TASK_SET_CROUCH_MOVEMENT(ped_, 0, FALSE);
        if (leaning_ && !aiming_) TASK::TASK_STAND_STILL(ped_, 100);
    }
    crouching_ = leaning_ = false;
}

Entity Puppet::release() {
    setPaused(false);
    endPosture();
    if (farParked_ || collisionFrozen_) {
        if (alive()) {
            ENTITY::FREEZE_ENTITY_POSITION(ped_, FALSE);
            ENTITY::SET_ENTITY_COLLISION(ped_, TRUE, TRUE, FALSE);
            ENTITY::SET_ENTITY_VISIBLE(ped_, TRUE);
            ENTITY::SET_ENTITY_ALPHA(ped_, 255, FALSE);
        }
        farParked_ = false;
        collisionFrozen_ = false;
    }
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
    if (prewarmModel64(model, nowMs()) == WarmState::Loading) return false;
    destroy();
    Ped p;
    if (!spawnPed(model, toGame(pos), heading * kHeadingScale, &p) || !p.valid()) return false;
    ped_ = p;
    entityTrack(ped_);  // gone with LuzLink on a reload (Insert), no puppet left standing
    setupPed();
    return true;
}

void Puppet::setupPed() {
    if (!keep_ && !PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(ped_).valid())
        PED::SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(ped_, 1);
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
    // No CLEAR_PED_LAST_DAMAGE_BONE: in VI that hash is _CLEAR_PED_PATH_PROFILE_OVERRIDE (natives check 2026-12-13).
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
    if (prewarmModel64(v.model, nowMs()) == WarmState::Loading) return false;
    if (seated_ && alive()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);  // out first: the old car goes
    if (veh_.valid() && !sharedCar_) deleteEntity(veh_);
    sharedCar_ = false;
    veh_ = {};
    seated_ = false;
    Vehicle car;
    if (!spawnVehicle(v.model, toGame(v.pos), v.rot.z * (kPi / 180.f), &car) || !car.valid()) return false;  // spawnVehicle takes radians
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
    const VehicleProfile vprof = vehicleProfile(VehicleDetailController::classifyModel(v.model));
    if (!vprof.isAir && !vprof.isWater && ecs::canSetVehicleHandbrake(veh_)) VEHICLE::SET_VEHICLE_HANDBRAKE(veh_, FALSE);
    const Vec3 miss = v.pos - at;
    const bool distant = !haveTarget_ || length(miss) > vprof.snapDistanceM;
    if (mode == PuppetMode::Teleport || distant) {
        if (mode != PuppetMode::Teleport && haveTarget_) snapped_ = true;
        place(veh_, v.pos, vehBias_);
        ENTITY::SET_ENTITY_ROTATION(veh_, toGame(rotDegToRad(v.rot)), 2, FALSE);
        ENTITY::SET_ENTITY_VELOCITY(veh_, toGame(v.vel));
        return true;
    }
    Vec3 pull = miss * vprof.pullGain;
    const float maxPull = vprof.isAir ? 14.f : 6.f;
    const float p = length(pull);
    if (p > maxPull) pull = pull * (maxPull / p);
    pull.z *= vprof.pullZScale;
    // At most 20 deg/frame on ground (35 deg/frame for aircraft aerobatics): prevents single-frame flips (T10d).
    const float maxStep = vprof.isAir ? 35.f : 20.f;
    const Vec3 now = rotRadToDeg(fromGame(ENTITY::GET_ENTITY_ROTATION(veh_, 2)));
    auto step = [maxStep](float from, float to) {
        const float d = std::remainder(to - from, 360.f);
        return from + std::fmax(-maxStep, std::fmin(maxStep, d));
    };
    ENTITY::SET_ENTITY_ROTATION(
        veh_, toGame(rotDegToRad(Vec3{step(now.x, v.rot.x), step(now.y, v.rot.y), step(now.z, v.rot.z)})), 2,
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
    if (boarding_.car && (s.move != Move::Vehicle || !veh || sharedCar != veh_ ||
                          boarding_.car != s.vehicle || !ENTITY::DOES_ENTITY_EXIST(veh_))) {
        TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
        boarding_ = {};
        lastOrder_ = 0;
    }
    if (sharedCar_ && (!ENTITY::DOES_ENTITY_EXIST(veh_) || (veh && sharedCar != veh_))) {
        veh_ = {};
        sharedCar_ = seated_ = false;
        seatedSeat_ = -2;
        leaving_ = 0;
    }
    if (sharedCar.valid() && veh && (!sharedCar_ || veh_ != sharedCar)) {
        if (veh_.valid() && !sharedCar_) deleteEntity(veh_);
        veh_ = sharedCar;
        vehId_ = veh->id;
        vehModel_ = veh->model;
        sharedCar_ = true;
        seated_ = false;
        seatedSeat_ = -2;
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
        if (!adoptedAt_) adoptedAt_ = nowMs() ? nowMs() : 1;
        if (!reported_ && timeDiff(nowMs(), adoptedAt_) > 1500) {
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
        if (veh_.valid() && !sharedCar_) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(veh_, local, FALSE);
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
    stepAim(s);

    if ((crouching_ && s.move != Move::Duck) || (leaning_ && s.move != Move::Cover) ||
        mode != PuppetMode::Velocity || seated_ || aiming_) endPosture();
    if (s.move != Move::Ragdoll) ragRequested_ = false;
    if (!ground(s.move) || aiming_ || borrowed_ || seated_ || mode != PuppetMode::Velocity)
        poses_.stop(ped_);
    if (s.move == Move::Vehicle && veh && s.vehicle == veh->id) {
        lastMove_ = Move::Vehicle;
        if (!sharedCar_ && !ensureVehicle(*veh)) return;
        const int seat = s.seat == kNoSeat ? -1 : static_cast<int>(s.seat) - 1;
        if (seat < kSeatDriver || seat > kSeatMaxPassenger) return;
        const bool seatChanged = seated_ && (seat != seatedSeat_);
        if (seated_ && !seatChanged) {
            // OV-24: verify puppet is still genuinely seated inside veh_ on the expected seat.
            const bool stillInVeh =
                PED::IS_PED_IN_ANY_VEHICLE(ped_, FALSE, FALSE, FALSE) != FALSE &&
                PED::GET_VEHICLE_PED_IS_USING(ped_, FALSE) == veh_;
            const bool seatOk = !sharedCar_ || VEHICLE::GET_PED_IN_VEHICLE_SEAT(veh_, seat) == ped_;
            if (!stillInVeh || !seatOk) {
                seated_ = false;
                seatedSeat_ = -2;
            }
        }
        if (!seated_ || seatChanged) {
            const Entity occupant = sharedCar_ ? VEHICLE::GET_PED_IN_VEHICLE_SEAT(veh_, seat) : Entity{};
            if (occupant.valid() && occupant != ped_) {
                if (boarding_.car) TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
                boarding_ = {};
                return;
            }
            const bool natural = sharedCar_ && !borrowed_ && !keep_ && !seated_ && seat >= 0;
            const auto step = boarding_.step(natural ? s.vehicle : 0, seat,
                natural ? ENTITY::GET_ENTITY_SPEED(veh_) : 0.f, occupant == ped_, nowMs());
            if (step == BoardingStep::Start) {
                TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
                TASK::TASK_ENTER_VEHICLE(ped_, veh_, static_cast<int>(Boarding::kTimeoutMs), seat, 2.f, 1);
                lastOrder_ = 0;
                return;
            }
            if (step == BoardingStep::Wait) return;
            if (step == BoardingStep::Warp) {
                // Cancel the old go-to before warping so it cannot drive the car.
                if (!borrowed_) TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
                lastOrder_ = 0;
                if (ecs::canUsePedSeat(ped_)) PED::SET_PED_INTO_VEHICLE(ped_, veh_, seat);
                if (!sharedCar_ || seat == -1) VEHICLE::SET_VEHICLE_ENGINE_ON(veh_, TRUE, TRUE, FALSE);
                // OV-24: never commit seated_ = true unless the engine actually placed the ped inside veh_.
                const bool inVehNow =
                    PED::IS_PED_IN_ANY_VEHICLE(ped_, FALSE, FALSE, FALSE) != FALSE &&
                    PED::GET_VEHICLE_PED_IS_USING(ped_, FALSE) == veh_;
                if (!inVehNow) {
                    boarding_ = {natural ? static_cast<NetId>(s.vehicle) : NetId{0}, seat,
                                 nowMs() - Boarding::kTimeoutMs};
                    return;
                }
            }
            seated_ = true;
            seatedSeat_ = seat;
        }
        // S5.3: a passenger aiming out of the car, renewed now and then (the point moves with the car).
        if (aimMode_ == AimMode::Vehicle && !borrowed_ && seated_ && (!vehAimAt_ || timeDiff(nowMs(), vehAimAt_) >= 600)) {
            vehAimAt_ = nowMs() ? nowMs() : 1;
            TASK::TASK_VEHICLE_AIM_AT_COORD(ped_, toGame(aim_));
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
            leaving_ = now ? now : 1;
        }
        const bool inside = veh_.valid() && PED::IS_PED_IN_ANY_VEHICLE(ped_, FALSE, FALSE, FALSE);
        if (inside && timeDiff(now, leaving_) < 3000) {
            lastTarget_ = s.pos;
            haveTarget_ = true;
            return;  // still climbing out
        }
        if (inside) TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);  // three seconds and still in: out at once
        seated_ = false;
        seatedSeat_ = -2;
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
        const float dt = lastApply_ ? std::min(.1f, std::max<int32_t>(0, timeDiff(now, lastApply_)) / 1000.f) : 0.f;
        lastApply_ = now ? now : 1;
        const Vec3 miss = s.pos - at;
        const float missXY = lengthXY(miss);
        const auto correction = reconcile(miss, s.vel, dt);
        // Keep task and IK continuity on a soft correction. Only a hard correction counts as a snap.
        auto correctPosition = [&]() {
            if (correction.mode == Correction::HardSnap) {
                place(ped_, s.pos, pedBias_);
                ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(s.vel));
                snapped_ = true;
                return true;
            }
            if (correction.mode == Correction::SmoothLerp && length(correction.displacement) > 0.f)
                ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped_, toGame(at + correction.displacement), TRUE, TRUE, FALSE, -1.f);
            return false;
        };
        const bool rag = s.move == Move::Ragdoll;
        PED::SET_PED_CAN_RAGDOLL(ped_, rag ? TRUE : FALSE);
        const bool busy = PED::IS_PED_RAGDOLL(ped_) || TASK::IS_PED_GETTING_UP(ped_) ||
                          PED::IS_PED_CLIMBING(ped_) || PED::IS_PED_VAULTING(ped_) || ENTITY::IS_ENTITY_IN_AIR(ped_);
        if (actionMove(s.move)) {
            const bool water = s.move == Move::Swim || s.move == Move::Dive;
            const bool low = s.move == Move::Duck || s.move == Move::Cover;
            const Order order = motionOrder(lastMove_, s.move);
            // B04/B05 are explicitly enabled per installation, never by a packet.
            // Defer entry if the engine still owns the ped on the first frame.
            if (!borrowed_ && !busy && !aiming_ && !leaning_ && !crouching_) {
                if (rag && rag_ && !ragRequested_ && nativeExists(0x54B629567F80CD9Aull)) {
                    ragRequested_ = true;
                    alignas(16) auto request = ragdollRequest();
                    const bool accepted = PED::_REQUEST_RAGDOLL_FOR_PED(ped_, reinterpret_cast<Any>(request.data())) != FALSE;
                    logLine(accepted ? "LuzLink: B05 ragdoll accepted" : "LuzLink: B05 ragdoll refused");
                } else if (s.move == Move::Duck && crouch_ && nativeExists(0x19790927DA74AB5Dull)) {
                    TASK::TASK_SET_CROUCH_MOVEMENT(ped_, 1, TRUE);
                    crouching_ = true;
                } else if (s.move == Move::Cover && cover_ && nativeExists(0x941E0131BE8DC6C1ull)) {
                    ENTITY::SET_ENTITY_HEADING(ped_, headingDeg);
                    TASK::TASK_PUT_PED_DIRECTLY_INTO_COVER(ped_, target, -1, FALSE, headingDeg, FALSE, FALSE, 0,
                                                          FALSE, FALSE, FALSE);
                    leaning_ = true;
                }
            }
            if (s.move != lastMove_) {
                lastOrder_ = 0;
                if (!borrowed_ && !aiming_ && ecs::canUsePedSky(ped_)) {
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
            if (!borrowed_ && !aiming_ && !busy && (water || (low && !crouching_ && !leaning_)) && (!lastOrder_ || timeDiff(now, lastOrder_) >= 400)) {
                lastOrder_ = now ? now : 1;
                if (water) {
                    const Vec3 to = s.pos + s.vel * 0.5f;
                    TASK::TASK_GO_TO_COORD_ANY_MEANS(ped_, toGame(to), 1.f, Entity{}, FALSE, 0, 0.f);
                } else {
                    TASK::TASK_DUCK(ped_, 450);
                }
            }
            // Local climbing and falls own their physics. No ordinary walk task can replace them.
            if (!rag && (!busy || water || airborne(s.move) || s.move == Move::Ladder) && !correctPosition() &&
                (!leaning_ || missXY > .6f))
                ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(correction.velocity));
            if (!rag && !busy && !aiming_)
                PED::SET_PED_DESIRED_HEADING(ped_, headingDeg);
            break;
        }
        const bool fallen = s.move == Move::Dead || (haveVitals_ && remoteVitals_.dead());
        if (lastMove_ == Move::Swim || lastMove_ == Move::Dive) {
            if (!borrowed_ && !aiming_ && !busy && !fallen) TASK::TASK_STAND_STILL(ped_, 100);
        }
        const bool down = fallen || busy;
        if (actionMove(lastMove_)) lastOrder_ = 0;
        if (down || pose.pose == Pose::Off) poses_.stop(ped_);
        if (!aiming_ && !borrowed_ && !down && ground(s.move) && pose.pose != Pose::Off && poses_.apply(ped_, pose, gestures, now, at)) {
            lastOrder_ = 0;
            // Do not cancel a pose with a go-to or a stand-still task. A scenario anchors its own body,
            // and Door/Item own their own facing towards the target object.
            if (pose.pose != Pose::Scenario) {
                if (!correctPosition() && (length(miss) > .3f || lengthXY(s.vel) > .1f))
                    ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(correction.velocity));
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
        if (!down && !correctPosition() && (moving || missXY > .6f || std::fabs(miss.z) > .45f)) {
            go = correction.velocity;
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
                if (!lastOrder_ || timeDiff(t, lastOrder_) > 400) {
                    lastOrder_ = t ? t : 1;
                    const Vec3 to = s.pos + Vec3{go.x, go.y, 0} * 0.5f;
                    const float pace = std::fmax(1.f, std::fmin(3.f, gaitFor(lengthXY(go))));
                    TASK::TASK_GO_TO_COORD_ANY_MEANS(ped_, toGame(to), pace, Entity{}, FALSE, 0, 0.f);
                }
            } else if (!borrowed_ && aimMode_ == AimMode::Walking) {
                // S5.3: the walk task that aims. Renewed only when it must be: it needs ~1.5 s to raise the weapon.
                const uint32_t t = nowMs();
                if (aimWalkStale(aimWalk_, at, aim_, PED::_IS_PED_AIMING(ped_) != FALSE, t)) {
                    aimWalk_ = {aimWalkGoal(at, s.pos, go, aim_), aim_, t, true};
                    lastOrder_ = t ? t : 1;
                    const float pace = std::fmax(1.f, std::fmin(2.f, gaitFor(lengthXY(go))));
                    TASK::TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD(ped_, toGame(aimWalk_.goal), toGame(aim_), pace, 0.25f,
                                                                 0, 0, 0u, Entity{});
                }
            }
        } else if (fallen) {
            ENTITY::SET_ENTITY_VELOCITY(ped_, Vector3{});
        }
        if (!down && !snapped_ && !borrowed_ && !aiming_ && !steer && lastOrder_) {  // arrived: stand, no task left
            TASK::TASK_STAND_STILL(ped_, 500);
            lastOrder_ = 0;
        }
        // Standing where it should: left alone (T16b: it looked odd standing, pushed every frame), only turned to
        // your heading by its own animation.
        // The gait from the speed it goes, eased over ~0.2 s.
        const float want = fallen || !steer ? 0.f : gaitFor(lengthXY(go));
        gait_ += (want - gait_) * std::fmin(1.f, dt * 5.f);
        TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(ped_, gait_);
        if (aiming_ && !down && lengthXY(aim_ - at) > 0.5f) face = headingOf(aim_ - at);  // S5.3: at the target
        if (!down) {
            PED::SET_PED_DESIRED_HEADING(ped_, face);
            if (steer || !aiming_ || aimMode_ == AimMode::Standing) {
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
    if (aiming_ && (aimMode_ == AimMode::Standing || borrowed_ || !PED::_IS_PED_AIMING(ped_))) aimArms();
    lookAround(local);
}

// S2.5: the head where the partner looks (smoothed via LookSmoother), or directly at your head bone when looking at you.
// Disassembly (docs/research/s28s8.md) proved TASK_LOOK_AT_ENTITY takes RAGE managed pointers (never call with Entity!),
// while SET_IK_TARGET + TASK_CLEAR_LOOK_AT are 100% null-safe.
bool g_lookOn = true;  // [ghost] look=1 (S2.5 re-enabled with LookSmoother, deadzone & S5.3 aim yield)
void setLook(bool on) { g_lookOn = on; }
bool lookEnabled() { return g_lookOn; }

uint32_t lastSpeech(Entity ped) {
    if (!ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return 0;
    return AUDIO::_GET_LAST_PLAYED_SPEECH_FOR_PED(ped);
}

// PLAY_PED_AMBIENT_SPEECH_NATIVE (docs/research/s28s8.md: 0x04BF3050 -> 0x04C0D280 -> 0x02AAA9E0 -> 0x02A9E610):
// Request starts at P+8: +0x10 contextHash, +0x14 voiceHash (0=ped's own), +0x18 variation, +0x1C speechParamHash
// (looked up null-safely via 0x4E7E0F0 -> 0x591B310 to populate audibility/priority/volume), +0x45 allowRepeat flag.
bool speak(Entity ped, uint32_t context) {
    if (!context || !ped.valid() || !ENTITY::DOES_ENTITY_EXIST(ped)) return false;
    static constexpr uint32_t kSpeechParams[3] = {
        0x5BDE1482u,  // joaat("SPEECH_PARAMS_FORCE_NORMAL")
        0xB53AC261u,  // joaat("SPEECH_PARAMS_ALLOW_REPEAT")
        0x3CA9FB81u,  // joaat("SPEECH_PARAMS_STANDARD")
    };
    for (uint32_t paramHash : kSpeechParams) {
        alignas(16) uint8_t p[0x60] = {};
        std::memcpy(p + 0x10, &context, 4);
        std::memcpy(p + 0x1C, &paramHash, 4);
        p[0x45] = 1;  // [rsi + 0x1A2]: allow repeat on puppet ped
        if (AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE(ped, reinterpret_cast<Any>(p)) != 0) return true;
    }
    return false;
}

void Puppet::lookAround(Entity local) {
    constexpr uint64_t kTaskClearLookAt = 0x4E646976F07FB0E2ull;
    if (aiming_) {
        if (lookWasActive_) {
            lookSmoother_.noteYieldToAim();
            if (nativeExists(kTaskClearLookAt)) TASK::TASK_CLEAR_LOOK_AT(ped_);
            lookWasActive_ = false;
        }
        return;  // S5.3: the head looks where the weapon points
    }
    if (!g_lookOn || !haveAim_ || PED::IS_PED_IN_ANY_VEHICLE(ped_, FALSE, FALSE, FALSE)) {
        if (lookWasActive_) {
            lookSmoother_.reset();
            if (nativeExists(kTaskClearLookAt)) TASK::TASK_CLEAR_LOOK_AT(ped_);
            lookWasActive_ = false;
        }
        return;
    }
    const Vec3 head = fromGame(ENTITY::GET_ENTITY_COORDS(ped_, FALSE)) + Vec3{0, 0, 0.65f};
    Vec3 yours{};
    const bool haveYou = local.valid() && ENTITY::DOES_ENTITY_EXIST(local);
    if (haveYou) yours = fromGame(ENTITY::GET_ENTITY_COORDS(local, FALSE)) + Vec3{0, 0, 0.65f};
    const Look l = lookSmoother_.step(head, ENTITY::GET_ENTITY_HEADING(ped_) * kHeadingScale, head, aim_,
                                      haveYou ? &yours : nullptr, nowMs());
    if (l.atYou != lookAtYou_) {
        lookAtYou_ = l.atYou;
        logLine(l.atYou ? "LuzLink: look: the partner looks at you" : "LuzLink: look: the partner looks away");
    }
    if (!l.on) {
        lookSince_ = 0;
        if (lookWasActive_) {
            if (nativeExists(kTaskClearLookAt)) TASK::TASK_CLEAR_LOOK_AT(ped_);
            lookWasActive_ = false;
        }
        return;
    }
    PED::SET_PED_CAN_HEAD_IK(ped_, TRUE);
    if (l.atYou && haveYou) {
        // Hybrid eye-contact IK directly onto the local player's SKEL_Head bone (31086).
        PED::SET_IK_TARGET(ped_, 1, local, 31086, Vector3{0.f, 0.f, 0.f, 0.f}, 0, 320, 450);
    } else {
        PED::SET_IK_TARGET(ped_, 1, Entity{}, -1, toGame(l.at), 0, 320, 450);
    }
    lookWasActive_ = true;
    if (!lookSince_) lookSince_ = nowMs() ? nowMs() : 1;
    if (lookChecks_ < 6 && timeDiff(nowMs(), lookSince_) > 2000) {  // does the game agree? (for the log, T86)
        lookChecks_++;
        lookSince_ = nowMs() ? nowMs() : 1;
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

void Puppet::setCombat(const CombatState& c, bool drivebySync, uint32_t* drivebyShotsOut, bool reloadSync,
                       bool* reloadTriggeredOut) {
    if (!alive()) return;
    const uint32_t now = nowMs();
    if (c.weapon != weapon_) {
        equip(c.weapon);
        reloading_ = false;
    }
    aim_ = c.aim;
    haveAim_ = true;
    aimFlag_ = (c.flags & kAiming) != 0;  // S5.3: the stance follows in apply() (stepAim)
    aimFlagAt_ = now ? now : 1;

    // S5.10: Play the real reload animation on the puppet when partner's kReloading rises.
    // Verified in docs/research/niederschlag.md: temporarily turn off infinite clip + empty clip -> MAKE_PED_RELOAD.
    const bool wantReload = reloadSync && c.weapon != 0 && (c.flags & kReloading) != 0 && !seated_;
    if (wantReload && !reloading_ && (!lastReloadAt_ || timeDiff(now, lastReloadAt_) >= 1200)) {
        constexpr uint64_t kMakePedReload = 0x008104EC861E1AEEull;
        constexpr uint64_t kSetAmmoInClip = 0x29A34B68232D56CBull;
        constexpr uint64_t kGetCurWeaponGuid = 0xC498B5E24B6DE1D7ull;
        constexpr uint64_t kSetInfAmmo = 0x293DE5FCF74F740Bull;
        if (nativeExists(kMakePedReload)) {
            WEAPON::SET_PED_INFINITE_AMMO_CLIP(ped_, FALSE);
            if (nativeExists(kSetInfAmmo)) WEAPON::SET_PED_INFINITE_AMMO(ped_, TRUE, c.weapon);
            // S15 ABI fix: WEAPON::SET_AMMO_IN_CLIP takes (Entity ped, const Guid* weaponGuid16B, int ammo) — NOT Hash!
            if (nativeExists(kSetAmmoInClip) && nativeExists(kGetCurWeaponGuid)) {
                alignas(16) uint8_t weapGuid[16] = {};
                if (lh::invoke<BOOL>(kGetCurWeaponGuid, ped_, reinterpret_cast<Any>(weapGuid)) != FALSE) {
                    lh::invoke<BOOL>(kSetAmmoInClip, ped_, reinterpret_cast<Any>(weapGuid), 0);
                }
            }
            WEAPON::MAKE_PED_RELOAD(ped_);
            reloading_ = true;
            lastReloadAt_ = now;
            if (reloadTriggeredOut) *reloadTriggeredOut = true;
        }
    } else if (reloading_ && (!wantReload || timeDiff(now, lastReloadAt_) >= 2500)) {
        WEAPON::SET_PED_INFINITE_AMMO_CLIP(ped_, TRUE);
        reloading_ = false;
    }
    // Shots: as many as you fired since the last state, from its hand towards your aim. Seen and heard; they hit
    // nothing yet (damage 0): hits come over the wire later, decided by the shooter.
    const uint16_t fired = haveCombat_ ? static_cast<uint16_t>(c.shots - shots_) : 0;
    shots_ = c.shots;
    haveCombat_ = true;
    if (!fired || !c.weapon) return;
    pendingAimShots_ += std::min<uint32_t>(fired, kMaxShotsPerState);
    WeaponClass cls = weaponClass(c.weapon);
    if (cls == WeaponClass::Unknown && WEAPON::_IS_WEAPON_THROWABLE(c.weapon)) cls = WeaponClass::Thrown;
    // S5.4: a launcher or a grenade is shown by the throw events. Fired here it would make a second, real projectile.
    const ShotPlan plan = planShots(fired, cls);
    if (!plan.bullets()) return;
    const bool inVeh = seated_ && veh_.valid() && ENTITY::DOES_ENTITY_EXIST(veh_);
    if (inVeh && !drivebySync) return;
    // S4.2: when seated, read the ped's own seat/window coordinates rather than the vehicle centre, and ignore the
    // vehicle entity (p9 = veh_, p10 = Entity{}, verified in docs/research/fahrzeuge.md) so bullets never hit own glass/roof.
    const Vec3 at = inVeh ? fromGame(ENTITY::GET_ENTITY_COORDS(ped_, FALSE)) : position();
    const float zOff = inVeh ? 0.55f : 0.6f;
    Vec3 dir = c.aim - (at + Vec3{0, 0, zOff});
    const float n = length(dir);
    if (n < 0.1f) return;
    dir = dir * (1.f / n);
    const Vec3 muzzle = at + Vec3{0, 0, zOff} + dir * (inVeh ? 0.75f : 0.9f);
    const bool silenced = (c.flags & kSilenced) != 0;
    for (uint32_t shot = 0; shot < plan.shots; ++shot) {
        const uint32_t seed = shotSeed_++;
        for (uint32_t p = 0; p < plan.pellets; ++p) {
            const Vec3 to = pelletTarget(muzzle, c.aim, plan.spread, seed, p);
            const BOOL audible = !silenced && p == 0 ? TRUE : FALSE;  // one bang per shot, none with a silencer
            if (inVeh) {
                MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY(toGame(muzzle), toGame(to), 0, TRUE, c.weapon,
                                                                       ped_, audible, -1.f, FALSE, veh_, Entity{});
            } else {
                MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(toGame(muzzle), toGame(to), 0, TRUE, c.weapon, ped_, audible,
                                                         -1.f, FALSE);
            }
        }
    }
    gunplay_.shotsReplayed += plan.shots;
    gunplay_.bulletsFired += plan.bullets();
    if (silenced) gunplay_.silentShots += plan.shots;
    if (inVeh && drivebyShotsOut) *drivebyShotsOut += plan.shots;
    static bool logged = false;
    static bool loggedDriveby = false;
    if (inVeh && !loggedDriveby) {
        loggedDriveby = true;
        logLine("LuzLink: combat: puppet drive-by fired (SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY)");
    } else if (!inVeh && !logged) {
        logged = true;
        logLine("LuzLink: combat: puppet fired (SHOOT_SINGLE_BULLET_BETWEEN_COORDS)");
    }
}

// S5.3: which stance the puppet takes this frame (aim.h), and what changes when it does.
void Puppet::stepAim(const PedState& s) {
    const uint32_t now = nowMs();
    const float dt = aimAt_ ? std::min(.5f, std::max<int32_t>(0, timeDiff(now, aimAt_)) / 1000.f) : 0.f;
    aimAt_ = now ? now : 1;
    AimFrame f;
    f.weapon = weaponClass(weapon_ == 0xFFFFFFFF ? 0 : weapon_);
    f.aimFlag = aimFlag_ && aimFlagAt_ && timeDiff(now, aimFlagAt_) < 1000;  // a silent partner does not hold the weapon up for ever
    f.newShots = pendingAimShots_;
    pendingAimShots_ = 0;
    f.seated = s.move == Move::Vehicle;
    f.seat = s.seat == kNoSeat ? -1 : static_cast<int>(s.seat) - 1;
    f.speed = lengthXY(s.vel);
    const bool able = aimEnabled_ && haveAim_ && (ground(s.move) || s.move == Move::Vehicle) && s.move != Move::Dead &&
                      !(haveVitals_ && remoteVitals_.dead()) && !farParked_ && !collisionFrozen_;
    if (!able) f.weapon = WeaponClass::Unarmed;
    const AimMode was = aimMode_;
    aimMode_ = aimCtl_.step(f, now, dt);
    aiming_ = aimMode_ == AimMode::Walking || aimMode_ == AimMode::Standing;
    if (aimMode_ == was) return;
    if (was == AimMode::Off) ++gunplay_.aimStarts;
    if (aimModeLogs_ < 24) {
        ++aimModeLogs_;
        char b[160];
        std::snprintf(b, sizeof b, "LuzLink: combat: puppet aim %s -> %s (%s)", aimModeName(was),
                      aimModeName(aimMode_), weaponClassName(f.weapon));
        logLine(b);
    }
    aimWalk_ = {};
    if (borrowed_) return;  // the game's companion keeps its own tasks
    if (was == AimMode::Vehicle && seated_) TASK::CLEAR_PED_TASKS(ped_, FALSE, FALSE);
    if (aimMode_ == AimMode::Standing || (aimMode_ == AimMode::Off && was != AimMode::Vehicle)) {
        TASK::TASK_STAND_STILL(ped_, 300);  // ends a walk task still under way
        lastOrder_ = 0;
    } else {
        lastOrder_ = 0;
        vehAimAt_ = 0;
    }
}

// S5.3: the weapon arms towards the aim (SET_IK_TARGET part 4 right arm, 3 left, 1 head; docs/research/combat.md §6),
// held every frame and blended out by the game once it stops.
void Puppet::aimArms() {
    if (!armIk_) return;
    const Vec3 at = fromGame(ENTITY::GET_ENTITY_COORDS(ped_, FALSE));
    const ArmTargets a = armTargets(at, aim_, weaponClass(weapon_), aimCtl_.recoil());
    PED::SET_PED_CAN_ARM_IK(ped_, TRUE);
    PED::SET_IK_TARGET(ped_, 4, Entity{}, -1, toGame(a.right), 0, 150, 200);
    if (a.useLeft) PED::SET_IK_TARGET(ped_, 3, Entity{}, -1, toGame(a.left), 0, 150, 200);
    PED::SET_PED_CAN_HEAD_IK(ped_, TRUE);
    PED::SET_IK_TARGET(ped_, 1, Entity{}, -1, toGame(a.head), 0, 200, 200);
}

void Puppet::setFarParked(bool farParked, Vec3 safeNearLocal) {
    if (!alive()) {
        farParked_ = false;
        collisionFrozen_ = false;
        return;
    }
    if (farParked) {
        if (!farParked_) {
            poses_.stop(ped_);
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
            if (veh_.valid() && !sharedCar_) deleteEntity(veh_);
            veh_ = Entity{};
            sharedCar_ = false;
            seated_ = false;
            seatedSeat_ = -2;
            vehModel_ = 0;
            vehId_ = 0;
            ENTITY::SET_ENTITY_VISIBLE(ped_, FALSE);
            ENTITY::SET_ENTITY_COLLISION(ped_, FALSE, FALSE, FALSE);
            ENTITY::FREEZE_ENTITY_POSITION(ped_, TRUE);
            farParked_ = true;
            collisionFrozen_ = false;
        }
        // Keep parked ped hovering quietly above the local player's loaded streaming bubble so the engine keeps it
        // alive without loading distant terrain or colliding with anything.
        const Vec3 holdPos{safeNearLocal.x, safeNearLocal.y, safeNearLocal.z + 18.f};
        if (length(position() - holdPos) > 40.f) {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped_, toGame(holdPos), FALSE, FALSE, FALSE, -1.f);
        }
        return;
    }
    if (farParked_) {
        ENTITY::FREEZE_ENTITY_POSITION(ped_, FALSE);
        ENTITY::SET_ENTITY_COLLISION(ped_, TRUE, TRUE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(ped_, TRUE);
        ENTITY::SET_ENTITY_ALPHA(ped_, 255, FALSE);
        farParked_ = false;
        haveTarget_ = false;
        placed_ = false;
        snapped_ = false;
    }
}

void Puppet::setCollisionFreeze(bool freeze, Vec3 targetPos) {
    if (!alive()) {
        collisionFrozen_ = false;
        return;
    }
    if (freeze) {
        if (farParked_) setFarParked(false, targetPos);
        if (!collisionFrozen_) {
            poses_.stop(ped_);
            TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
            ENTITY::SET_ENTITY_VISIBLE(ped_, FALSE);
            ENTITY::SET_ENTITY_COLLISION(ped_, FALSE, FALSE, FALSE);
            ENTITY::FREEZE_ENTITY_POSITION(ped_, TRUE);
            collisionFrozen_ = true;
        }
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped_, toGame(targetPos), FALSE, FALSE, FALSE, -1.f);
        return;
    }
    if (collisionFrozen_) {
        ENTITY::FREEZE_ENTITY_POSITION(ped_, FALSE);
        ENTITY::SET_ENTITY_COLLISION(ped_, TRUE, TRUE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(ped_, TRUE);
        ENTITY::SET_ENTITY_ALPHA(ped_, 255, FALSE);
        collisionFrozen_ = false;
        haveTarget_ = false;
        placed_ = false;
        snapped_ = false;
    }
}

void Puppet::setAlpha(int alpha) {
    if (!alive() || farParked_ || collisionFrozen_) return;
    ENTITY::SET_ENTITY_ALPHA(ped_, std::clamp(alpha, 0, 255), FALSE);
}

void Puppet::resetAlpha() {
    if (!alive() || farParked_ || collisionFrozen_) return;
    ENTITY::RESET_ENTITY_ALPHA(ped_);
}

void Puppet::destroy() {
    boarding_ = {};
    setPaused(false);
    endPosture();
    farParked_ = false;
    collisionFrozen_ = false;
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
    seatedSeat_ = -2;
    vehModel_ = 0;
    vehId_ = 0;
    error_ = errorZ_ = 0;
    snapped_ = false;
    pedBias_ = vehBias_ = gait_ = 0;
    placed_ = false;
    lastApply_ = lastOrder_ = 0;
    lastMove_ = Move::Still;
    ragRequested_ = false;
    weapon_ = 0xFFFFFFFF;
    haveCombat_ = aiming_ = aimFlag_ = false;
    aimCtl_.reset();
    aimMode_ = AimMode::Off;
    aimWalk_ = {};
    aimAt_ = aimFlagAt_ = vehAimAt_ = pendingAimShots_ = 0;
    remoteVitals_ = {};
    haveVitals_ = false;
    hitLogs_ = 0;
    lastHitLogAt_ = 0;
}

}  // namespace luzlink::game
