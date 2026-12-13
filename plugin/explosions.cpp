#include "explosions.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "shared.h"
#include "wanted.h"

namespace luzlink::game {
namespace {

// Verified GTA VI 1.0.2.1 FIRE native IDs (docs/research/explosionen.md).
constexpr uint64_t kAddExplosion = 0x6256DACF8290A709ull;
constexpr uint64_t kIsExplosionInSphere = 0x27D3446F29D227B9ull;
constexpr uint64_t kStartScriptFire = 0xFBAFC777947C9E81ull;
constexpr uint64_t kStopFireInRange = 0x42BDE8F724C70DB8ull;
constexpr uint64_t kGetClosestFirePos = 0x80BB7D9E49B9049Aull;
constexpr uint64_t kGetNumberOfFiresInRange = 0x0519E1F7069E8439ull;
constexpr uint64_t kIsEntityOnFire = 0x31DA83C1E4283C8Eull;
constexpr uint64_t kStartEntityFire = 0x5BB297DD3B238BE7ull;
constexpr uint64_t kStopEntityFire = 0x3BF3E1677C6F8AE2ull;

constexpr int16_t kExplosionTypeCar = 7;
constexpr int16_t kExplosionTypeGeneric = 0;

int iniInt(const std::wstring& ini, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(L"world", key, def, ini.c_str()));
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool on) {
    if (!ini.empty()) WritePrivateProfileStringW(L"world", key, on ? L"1" : L"0", ini.c_str());
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
Vec3 posOf(Entity e) { return fromGame(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

// Safe 16-byte-aligned wrapper for FIRE::GET_CLOSEST_FIRE_POS (0x03C315E0 uses vmovaps xmmword ptr [rcx]).
bool queryClosestFirePos(Vec3 searchPos, Vec3& outPos) {
    if (!nativeExists(kGetClosestFirePos)) return false;
    alignas(16) float buf[4] = {0.f, 0.f, 0.f, 0.f};
    const BOOL ok = FIRE::GET_CLOSEST_FIRE_POS(reinterpret_cast<Any>(buf), toGame(searchPos));
    if (!ok) return false;
    if (!std::isfinite(buf[0]) || !std::isfinite(buf[1]) || !std::isfinite(buf[2])) return false;
    outPos = {buf[0], buf[1], buf[2]};
    return std::fabs(outPos.x) <= kWorldLimit && std::fabs(outPos.y) <= kWorldLimit &&
           std::fabs(outPos.z) <= kWorldLimit;
}

}  // namespace

void ExplosionController::load(const std::wstring& iniPath) {
    ExplosionConfig cfg{};
    cfg.enabled = iniInt(iniPath, L"explosions", 1) != 0;
    cfg.allowRemoteDamage = iniInt(iniPath, L"explosion_damage", 0) != 0;
    cfg.syncFires = iniInt(iniPath, L"fires", 1) != 0;
    cfg.fireTtlMs = static_cast<uint32_t>(std::clamp(iniInt(iniPath, L"fire_ttl_ms", 20000), 2000, 60000));
    cfg.probe = iniInt(iniPath, L"explosion_probe", 0) != 0;
    sync_.configure(cfg);
    sync_.reset(true);

    char line[192];
    std::snprintf(line, sizeof(line),
                  "LuzLink: explosions (S3.7): enabled=%d remote_damage=%d fires=%d ttl=%ums probe=%d",
                  cfg.enabled ? 1 : 0, cfg.allowRemoteDamage ? 1 : 0, cfg.syncFires ? 1 : 0, cfg.fireTtlMs,
                  cfg.probe ? 1 : 0);
    logLine(line);
}

void ExplosionController::setEnabled(bool on, const std::wstring& iniPath) {
    ExplosionConfig cfg = sync_.config();
    cfg.enabled = on;
    sync_.configure(cfg);
    writeIniBool(iniPath, L"explosions", on);
}

void ExplosionController::setAllowDamage(bool on, const std::wstring& iniPath) {
    ExplosionConfig cfg = sync_.config();
    cfg.allowRemoteDamage = on;
    sync_.configure(cfg);
    writeIniBool(iniPath, L"explosion_damage", on);
}

void ExplosionController::setSyncFires(bool on, const std::wstring& iniPath) {
    ExplosionConfig cfg = sync_.config();
    cfg.syncFires = on;
    sync_.configure(cfg);
    writeIniBool(iniPath, L"fires", on);
}

void ExplosionController::extinguish(const FireStopCommand& cmd) {
    if (!nativeExists(kStopFireInRange)) return;
    FIRE::STOP_FIRE_IN_RANGE(toGame(cmd.pos), std::max(2.5f, cmd.radius));
}

void ExplosionController::reset(bool host) {
    host_ = host;
    const auto stops = sync_.reset(host);
    for (const auto& cmd : stops) extinguish(cmd);
    knownVehDead_.clear();
    knownEntFire_.clear();
    nextBlastScan_ = 0;
    nextFireScan_ = 0;
}

bool ExplosionController::onEvent(const ProjectileExplosionEvent& ev, uint32_t now, bool host, SharedWorld& shared,
                                  WantedController& wanted) {
    ExplosionApply expl{};
    ActiveFire fireStart{};
    FireStopCommand fireStop{};
    EntityFireApply entFire{};

    if (!sync_.onRemoteEvent(ev, now, host, &expl, &fireStart, &fireStop, &entFire)) return false;

    if (expl.valid) {
        if (nativeExists(kAddExplosion)) {
            FIRE::ADD_EXPLOSION(toGame(expl.pos), static_cast<int>(expl.explosionType), expl.effectiveDamageScale,
                                expl.audible ? TRUE : FALSE, expl.invisible ? TRUE : FALSE, expl.cameraShake);
        }
        if (expl.reportCrimeToWanted) {
            wanted.reportCrime(2, expl.pos, now);
        }
        if (sync_.config().probe) {
            char line[192];
            std::snprintf(line, sizeof(line),
                          "LuzLink: explosions (S3.7): applied remote blast type=%d dmg=%.2f pos=(%.1f,%.1f,%.1f) "
                          "src=%u wanted=%d",
                          int(expl.explosionType), expl.effectiveDamageScale, expl.pos.x, expl.pos.y, expl.pos.z,
                          unsigned(expl.sourceNetId), expl.reportCrimeToWanted ? 1 : 0);
            logLine(line);
        }
        return true;
    }

    if (fireStop.fireId != 0 && ev.sub == ExplosionSubKind::FireStart) {
        // Oldest remote fire evicted to stay within kMaxActiveFires.
        extinguish(fireStop);
    }

    if (fireStart.fireId != 0) {
        if (nativeExists(kStartScriptFire)) {
            // CRITICAL ABI (docs/research/explosionen.md §2.1): arg 3 (p2) MUST be 0 (nullptr)!
            const int handle = FIRE::START_SCRIPT_FIRE(toGame(fireStart.pos), fireStart.radius, 0,
                                                       static_cast<float>(ev.ttlMs) * 0.001f, 0);
            sync_.bindRemoteFireHandle(fireStart.fireId, handle);
        }
        if (sync_.config().probe) {
            char line[160];
            std::snprintf(line, sizeof(line),
                          "LuzLink: explosions (S3.7): started remote fire id=%u ttl=%ums pos=(%.1f,%.1f,%.1f)",
                          unsigned(fireStart.fireId), ev.ttlMs, fireStart.pos.x, fireStart.pos.y, fireStart.pos.z);
            logLine(line);
        }
        return true;
    }

    if (fireStop.fireId != 0) {
        extinguish(fireStop);
        if (sync_.config().probe) {
            char line[128];
            std::snprintf(line, sizeof(line), "LuzLink: explosions (S3.7): stopped remote fire id=%u",
                          unsigned(fireStop.fireId));
            logLine(line);
        }
        return true;
    }

    if (entFire.valid) {
        const Entity target = shared.entityOf(entFire.netId);
        if (exists(target)) {
            if (entFire.onFire && nativeExists(kStartEntityFire)) {
                FIRE::START_ENTITY_FIRE(target, 1.f, 0, 0);
            } else if (!entFire.onFire && nativeExists(kStopEntityFire)) {
                FIRE::STOP_ENTITY_FIRE(target, TRUE, TRUE);
            }
        }
        return true;
    }

    return true;
}

void ExplosionController::tick(Link& link, SharedWorld& shared, uint32_t now, bool suspended) {
    if (!sync_.config().enabled || link.state() != Link::State::Connected) return;

    // 1. Always process TTL expirations even while suspended so stale remote fires still go out cleanly.
    std::vector<ProjectileExplosionEvent> toSend;
    std::vector<FireStopCommand> remoteStops;
    sync_.tick(now, toSend, remoteStops);
    for (const auto& cmd : remoteStops) extinguish(cmd);
    for (const auto& ev : toSend) link.post(encodeEvent(ev));

    if (suspended) return;

    const Entity me = activeLocalPed();
    if (!exists(me)) return;
    const Vec3 here = posOf(me);

    // 2. Explosion scanner (~10 Hz = 100 ms; cheap single sphere check unless a blast actually occurs).
    if (!nextBlastScan_ || timeDiff(now, nextBlastScan_) >= 0) {
        nextBlastScan_ = now + 100;

        // 2a. Check owned S3.1 vehicles for death/explosion edges (authoritative owner emits vehicle blast once).
        std::map<NetId, bool> stillTrackedVeh;
        shared.forEachOwned([&](NetId id, Thing kind, Entity ref, Vec3 pos) {
            if (kind != Thing::Vehicle || !exists(ref)) return;
            const bool dead = ENTITY::IS_ENTITY_DEAD(ref) != FALSE;
            stillTrackedVeh[id] = dead;
            const auto prev = knownVehDead_.find(id);
            const bool wasDead = prev != knownVehDead_.end() && prev->second;
            if (dead && !wasDead) {
                const bool nearBlast = nativeExists(kIsExplosionInSphere) &&
                                       FIRE::IS_EXPLOSION_IN_SPHERE(-1, toGame(pos), 10.f) != FALSE;
                const bool burning = nativeExists(kIsEntityOnFire) && FIRE::IS_ENTITY_ON_FIRE(ref) != FALSE;
                if (nearBlast || burning) {
                    ProjectileExplosionEvent ev{};
                    if (sync_.recordLocalExplosion(pos, kExplosionTypeCar, 1.f, true, false, 1.5f, id, true, now, ev)) {
                        link.post(encodeEvent(ev));
                        if (sync_.config().probe) {
                            char line[160];
                            std::snprintf(line, sizeof(line),
                                          "LuzLink: explosions (S3.7): sent vehicle blast netId=%u pos=(%.1f,%.1f,%.1f)",
                                          unsigned(id), pos.x, pos.y, pos.z);
                            logLine(line);
                        }
                    }
                }
            }
        });
        knownVehDead_.swap(stillTrackedVeh);

        // 2b. Check general local explosion within 75 m (only localizes when IS_EXPLOSION_IN_SPHERE fires).
        if (nativeExists(kIsExplosionInSphere) && FIRE::IS_EXPLOSION_IN_SPHERE(-1, toGame(here), 75.f) != FALSE) {
            Vec3 blastPos = here;
            bool localized = false;

            // Prefer closest fire spawned by the blast if present within 75 m.
            if (nativeExists(kGetNumberOfFiresInRange) &&
                FIRE::GET_NUMBER_OF_FIRES_IN_RANGE(toGame(here), 75.f) > 0) {
                Vec3 fpos{};
                if (queryClosestFirePos(here, fpos) && length(fpos - here) <= 75.f &&
                    FIRE::IS_EXPLOSION_IN_SPHERE(-1, toGame(fpos), 10.f) != FALSE) {
                    blastPos = fpos;
                    localized = true;
                }
            }
            // Otherwise narrow to player vicinity if within 18 m (never for our own projectiles: S5.4 knows where).
            if (!localized && !claimed_ && FIRE::IS_EXPLOSION_IN_SPHERE(-1, toGame(here), 18.f) != FALSE) {
                blastPos = here;
                localized = true;
            }
            if (localized) {
                ProjectileExplosionEvent ev{};
                if (sync_.recordLocalExplosion(blastPos, kExplosionTypeGeneric, 1.f, true, false, 1.f, 0, false, now,
                                               ev)) {
                    link.post(encodeEvent(ev));
                    if (sync_.config().probe) {
                        char line[160];
                        std::snprintf(line, sizeof(line),
                                      "LuzLink: explosions (S3.7): sent local blast pos=(%.1f,%.1f,%.1f)", blastPos.x,
                                      blastPos.y, blastPos.z);
                        logLine(line);
                    }
                }
            }
        }
    }

    // 3. Fire scanner (2 Hz = 500 ms) for ground script fires and owned S3.1 entity fires.
    if (sync_.config().syncFires && (!nextFireScan_ || timeDiff(now, nextFireScan_) >= 0)) {
        nextFireScan_ = now + 500;

        if (nativeExists(kGetNumberOfFiresInRange) && FIRE::GET_NUMBER_OF_FIRES_IN_RANGE(toGame(here), 55.f) > 0) {
            Vec3 fpos{};
            if (queryClosestFirePos(here, fpos) && length(fpos - here) <= 55.f) {
                ProjectileExplosionEvent fev{};
                if (sync_.recordLocalFire(fpos, 2.5f, sync_.config().fireTtlMs, now, fev)) {
                    link.post(encodeEvent(fev));
                    if (sync_.config().probe) {
                        char line[160];
                        std::snprintf(line, sizeof(line),
                                      "LuzLink: explosions (S3.7): sent script fire id=%u pos=(%.1f,%.1f,%.1f)",
                                      unsigned(fev.fireId), fpos.x, fpos.y, fpos.z);
                        logLine(line);
                    }
                }
            }
        }

        if (nativeExists(kIsEntityOnFire)) {
            std::map<NetId, bool> nextEntFire;
            shared.forEachOwned([&](NetId id, Thing kind, Entity ref, Vec3 /*pos*/) {
                if ((kind != Thing::Vehicle && kind != Thing::Ped) || !exists(ref)) return;
                const bool onFire = FIRE::IS_ENTITY_ON_FIRE(ref) != FALSE;
                nextEntFire[id] = onFire;
                const auto prev = knownEntFire_.find(id);
                const bool wasOnFire = prev != knownEntFire_.end() && prev->second;
                if (onFire != wasOnFire) {
                    ProjectileExplosionEvent ef{};
                    if (sync_.recordLocalEntityFire(id, onFire, now, ef)) {
                        link.post(encodeEvent(ef));
                    }
                }
            });
            knownEntFire_.swap(nextEntFire);
        }
    }
}

bool ExplosionController::sendBlast(Link& link, Vec3 pos, int16_t type, uint32_t now) {
    ProjectileExplosionEvent ev{};
    if (!sync_.recordLocalExplosion(pos, type, 1.f, true, false, 1.f, 0, false, now, ev)) return false;
    return link.post(encodeEvent(ev));
}

ExplosionController::Info ExplosionController::info() const {
    return Info{sync_.config(), sync_.stats()};
}

}  // namespace luzlink::game
