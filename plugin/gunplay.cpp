#include "gunplay.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "explosions.h"

namespace luzlink::game {
namespace {

// VI natives (docs/research/combat.md §5-§6).
constexpr uint64_t kProjectileOfType = 0x9EFA59526A876795ull;  // GET_PROJECTILE_OF_PROJECTILE_TYPE_WITHIN_DISTANCE
constexpr uint64_t kIsWeaponThrowable = 0xED257DEECF183E94ull;
constexpr uint64_t kIsExplosionInSphere = 0x27D3446F29D227B9ull;
constexpr uint64_t kIsModelValid = 0xF848F103C6D37271ull;
constexpr uint64_t kIsModelInCdimage = 0x8E930071290C4928ull;
constexpr uint64_t kIsModelAnObject = 0xF3059961D8B11E46ull;

constexpr uint64_t kMolotovProp = 0xB18CAB8F33691F96ull;  // prop_am_con_molotov_01a
constexpr uint64_t kCanProp = 0x84A9F8E70E6A9462ull;      // prop_am_soda_ecola_can_01a, the stand-in
constexpr uint32_t kMolotov = 0x517AB3F0u;

constexpr float kQueryRange = 150.f;  // our projectiles further off are left to the explosion scanner
constexpr uint32_t kWeaponMemoryMs = 4000;  // the game switches away as the last grenade leaves the hand
constexpr int kMaxExplosionTypeProbed = 60;
constexpr float kBlastSearchRadius = 8.f;

int iniInt(const std::wstring& ini, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(L"combat", key, def, ini.c_str()));
}
void writeIniBool(const std::wstring& ini, const wchar_t* key, bool on) {
    if (!ini.empty()) WritePrivateProfileStringW(L"combat", key, on ? L"1" : L"0", ini.c_str());
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
bool finiteVec(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

bool projectileWeapon(uint32_t weapon) {
    if (!weapon) return false;
    const WeaponClass c = weaponClass(weapon);
    if (makesProjectile(c)) return true;
    return c == WeaponClass::Unknown && nativeExists(kIsWeaponThrowable) && WEAPON::_IS_WEAPON_THROWABLE(weapon);
}

// The one projectile of WEAPON that the player owns, as the game picks it. The native writes a 16-byte-aligned vector
// and a script reference.
bool queryProjectile(Entity me, uint32_t weapon, Vec3& pos, Entity& entity) {
    alignas(16) float where[4] = {0.f, 0.f, 0.f, 0.f};
    alignas(16) Entity found{};
    if (!MISC::GET_PROJECTILE_OF_PROJECTILE_TYPE_WITHIN_DISTANCE(me, weapon, kQueryRange, reinterpret_cast<Any>(where),
                                                                 reinterpret_cast<Any>(&found), FALSE, TRUE))
        return false;
    pos = {where[0], where[1], where[2]};
    entity = found;
    return finiteVec(pos) && length(pos) > 0.01f;
}

// The explosion type found at POS, or -1.
int blastAt(Vec3 pos) {
    if (!nativeExists(kIsExplosionInSphere)) return -1;
    if (!FIRE::IS_EXPLOSION_IN_SPHERE(-1, toGame(pos), kBlastSearchRadius)) return -1;
    for (int type = 0; type < kMaxExplosionTypeProbed; ++type)
        if (FIRE::IS_EXPLOSION_IN_SPHERE(type, toGame(pos), kBlastSearchRadius)) return type;
    return 0;
}

bool usableProp(uint64_t model) {
    return model && nativeExists(kIsModelValid) && nativeExists(kIsModelInCdimage) && nativeExists(kIsModelAnObject) &&
           lh::invoke<BOOL>(kIsModelValid, model) && lh::invoke<BOOL>(kIsModelInCdimage, model) &&
           lh::invoke<BOOL>(kIsModelAnObject, model);
}

}  // namespace

void GunplayController::load(const std::wstring& iniPath) {
    cfg_.aim = iniInt(iniPath, L"aim", 1) != 0;
    cfg_.armIk = iniInt(iniPath, L"arm_ik", 1) != 0;
    cfg_.throwables = iniInt(iniPath, L"throwables", 1) != 0;
    cfg_.probe = iniInt(iniPath, L"probe", 0) != 0;
    char line[160];
    std::snprintf(line, sizeof line, "LuzLink: combat (S5): aim=%d arm_ik=%d throwables=%d probe=%d", cfg_.aim ? 1 : 0,
                  cfg_.armIk ? 1 : 0, cfg_.throwables ? 1 : 0, cfg_.probe ? 1 : 0);
    logLine(line);
}

void GunplayController::setAim(bool on, const std::wstring& iniPath) {
    cfg_.aim = on;
    writeIniBool(iniPath, L"aim", on);
}
void GunplayController::setArmIk(bool on, const std::wstring& iniPath) {
    cfg_.armIk = on;
    writeIniBool(iniPath, L"arm_ik", on);
}
void GunplayController::setThrowables(bool on, const std::wstring& iniPath) {
    cfg_.throwables = on;
    writeIniBool(iniPath, L"throwables", on);
    if (!on) reset();
}

void GunplayController::dropProps() {
    for (Prop& p : props_) {
        p.spawn.cancel();
        if (p.entity.valid()) deleteEntity(p.entity);
    }
    props_.clear();
}

void GunplayController::reset() {
    dropProps();
    sender_.reset();
    receiver_.reset();
    tracked_.clear();
    haveShots_ = false;
    propsWarm_ = false;
    weapon_ = weaponAt_ = 0;
}

void GunplayController::onEvent(const ThrowEvent& ev, uint32_t now) {
    if (!cfg_.throwables) return;
    if (!receiver_.onEvent(ev, now)) return;
    if (ev.sub == ExplosionSubKind::ThrowStart) {
        ++stats_.throwsSeen;
        if (cfg_.probe || logs_ < 16) {
            ++logs_;
            char line[192];
            std::snprintf(line, sizeof line,
                          "LuzLink: combat: partner throws 0x%08X%s from (%.1f, %.1f, %.1f) at %.0f m/s", ev.weapon,
                          ev.estimated ? " (estimated)" : "", ev.pos.x, ev.pos.y, ev.pos.z, length(ev.velocity));
            logLine(line);
        }
    }
}

void GunplayController::followOwn(Link& link, ExplosionController& explosions, uint16_t shots, uint32_t now) {
    const Entity me = activeLocalPed();
    if (!exists(me)) return;
    const uint32_t inHand = WEAPON::GET_SELECTED_PED_WEAPON(me);
    if (projectileWeapon(inHand)) weapon_ = inHand, weaponAt_ = now;
    const uint16_t fired = haveShots_ ? static_cast<uint16_t>(shots - shots_) : 0;
    shots_ = shots;
    haveShots_ = true;
    const bool recent = weapon_ && now - weaponAt_ < kWeaponMemoryMs;

    std::vector<ThrowEvent> out;
    // What the game shows now of the weapon in hand (or just put away).
    Vec3 seenPos{};
    Entity seen{};
    int seenToken = 0;
    if (recent && nativeExists(kProjectileOfType) && queryProjectile(me, weapon_, seenPos, seen)) {
        auto it = std::find_if(tracked_.begin(), tracked_.end(), [&](const Tracked& t) {
            return t.weapon == weapon_ && t.entity == seen;  // empty references match each other: one per weapon
        });
        if (it == tracked_.end()) {
            if (tracked_.size() >= ThrowSender::kMaxTracked) tracked_.erase(tracked_.begin());
            tracked_.push_back(Tracked{++token_, weapon_, seen});
            seenToken = token_;
            const uint64_t model = exists(seen) ? modelOf(seen) : 0;
            if (sender_.observe(token_, weapon_, model, seenPos, now) && (cfg_.probe || logs_ < 16)) {
                ++logs_;
                char line[192];
                std::snprintf(line, sizeof line,
                              "LuzLink: combat: your projectile 0x%08X seen at (%.1f, %.1f, %.1f), ref %d exists %d, "
                              "model %016llX", weapon_, seenPos.x, seenPos.y, seenPos.z, seen.valid() ? 1 : 0,
                              exists(seen) ? 1 : 0, static_cast<unsigned long long>(model));
                logLine(line);
            }
        } else {
            seenToken = it->token;
            sender_.update(it->token, seenPos, now, out);
        }
    }
    // A thrown or launched weapon fired: the sender guesses the flight should the game show nothing.
    if (fired && projectileWeapon(inHand ? inHand : weapon_) && recent) {
        Vec3 rot = fromGame(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
        if (std::fabs(rot.x) > 6.3f || std::fabs(rot.z) > 6.3f) rot = rot * (kPi / 180.f);  // as readCombat
        const float cp = std::cos(rot.x);
        const Vec3 dir{-std::sin(rot.z) * cp, std::cos(rot.z) * cp, std::sin(rot.x)};
        const Vec3 hand = fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE)) + Vec3{0, 0, 0.6f} + dir * 0.7f;
        sender_.shot(projectileWeapon(inHand) ? inHand : weapon_, hand, dir, now);
    }

    // Everything followed that the query did not answer for this tick.
    for (size_t i = 0; i < tracked_.size();) {
        const Tracked t = tracked_[i];
        if (t.token == seenToken) {
            ++i;
            continue;
        }
        if (exists(t.entity)) {
            sender_.update(t.token, fromGame(ENTITY::GET_ENTITY_COORDS(t.entity, FALSE)), now, out);
            ++i;
            continue;
        }
        // Gone: with a blast where it was last, or without one.
        Vec3 last{};
        if (sender_.lastPosition(t.token, last)) {
            const int type = blastAt(last);
            sender_.gone(t.token, type >= 0, now, out);
            if (type >= 0 && explosions.sendBlast(link, last, static_cast<int16_t>(type), now)) ++stats_.blastsSent;
            if (cfg_.probe || logs_ < 24) {
                ++logs_;
                char line[192];
                std::snprintf(line, sizeof line,
                              "LuzLink: combat: your projectile 0x%08X gone at (%.1f, %.1f, %.1f), blast type %d%s",
                              t.weapon, last.x, last.y, last.z, type, t.weapon == kMolotov ? " (molotov)" : "");
                logLine(line);
            }
        }
        tracked_.erase(tracked_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    sender_.tick(now, out);
    for (const ThrowEvent& ev : out) {
        if (link.post(encodeEvent(ev)) && ev.sub == ExplosionSubKind::ThrowStart) ++stats_.throwsSent;
    }
}

void GunplayController::stepProp(const ThrowReceiver::Item& item, Vec3 at, Prop& prop) {
    Entity made{};
    const uint64_t standIn = item.weapon == kMolotov ? kMolotovProp : kCanProp;
    const uint64_t model = usableProp(item.model) ? item.model : standIn;
    const WarmState ws = prewarmModel64(model, nowMs());
    if (ws == WarmState::Loading) return;
    const SpawnStep step = ws == WarmState::Failed
                               ? SpawnStep::Failed
                               : prop.spawn.step(Thing::Object, model, toGame(at), 0.f, made);
    if (step == SpawnStep::Pending) return;
    if (step == SpawnStep::Failed || !exists(made)) {
        prop.failed = true;
        return;
    }
    prop.entity = made;
    entityTrack(made);
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(made, TRUE, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(made, TRUE);
    ENTITY::SET_ENTITY_COLLISION(made, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(made, TRUE);
}

void GunplayController::showRemote(uint32_t now) {
    receiver_.tick(now);
    // Props whose projectile is over.
    for (size_t i = 0; i < props_.size();) {
        const uint16_t id = props_[i].throwId;
        const bool live = std::any_of(receiver_.items().begin(), receiver_.items().end(),
                                      [id](const ThrowReceiver::Item& it) { return it.throwId == id; });
        if (live) {
            ++i;
            continue;
        }
        props_[i].spawn.cancel();
        if (props_[i].entity.valid()) deleteEntity(props_[i].entity);
        props_.erase(props_.begin() + static_cast<std::ptrdiff_t>(i));
    }
    // A copy: spawning may give the fiber away for a frame.
    const std::vector<ThrowReceiver::Item> items = receiver_.items();
    for (const auto& item : items) {
        Vec3 at = ThrowReceiver::positionAt(item, now);
        auto p = std::find_if(props_.begin(), props_.end(), [&](const Prop& q) { return q.throwId == item.throwId; });
        if (p == props_.end()) {
            Prop fresh;
            fresh.throwId = item.throwId;
            fresh.floorZ = item.pos.z - 2.5f;
            props_.push_back(fresh);
            p = props_.end() - 1;
        }
        if (p->failed) continue;
        if (!p->entity.valid()) {
            stepProp(item, at, *p);
            continue;
        }
        if (!exists(p->entity)) continue;
        // A guessed flight knows no ground: it stops a little under the hand it left.
        if (item.estimated && at.z < p->floorZ) at.z = p->floorZ;
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p->entity, toGame(at), FALSE, FALSE, FALSE, -1.f);
    }
}

void GunplayController::tick(Link& link, ExplosionController& explosions, uint16_t shots, uint32_t now,
                             bool suspended) {
    if (!cfg_.throwables || link.state() != Link::State::Connected) {
        if (!props_.empty()) dropProps(), receiver_.reset();
        explosions.claimBlasts(false);
        return;
    }
    if (!propsWarm_) {
        propsWarm_ = true;
        prewarmModel64(kMolotovProp, now);
        prewarmModel64(kCanProp, now);
    }
    if (!suspended) followOwn(link, explosions, shots, now);
    else shots_ = shots;
    explosions.claimBlasts(sender_.blastClaimed(now));
    showRemote(now);
}

GunplayController::Info GunplayController::info() const {
    return Info{cfg_, stats_, static_cast<uint32_t>(sender_.active()),
                static_cast<uint32_t>(receiver_.items().size())};
}

}  // namespace luzlink::game
