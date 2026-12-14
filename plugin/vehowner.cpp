#include "vehowner.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "main.h"
#include "natives.h"
#include "safe_ecs.h"

namespace luzlink::game {

namespace {
// Popups follow the Windows UI language, like Ghost::say callers in ghost.cpp.
bool uiGerman() {
    static const bool de = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    return de;
}
const char* ui(const char* en, const char* de) { return uiGerman() ? de : en; }

bool readIniBool(const std::wstring& path, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(L"vehicles", key, def ? 1 : 0, path.c_str()) != 0;
}

int readIniInt(const std::wstring& path, const wchar_t* key, int def) {
    return GetPrivateProfileIntW(L"vehicles", key, def, path.c_str());
}

void writeIniInt(const std::wstring& path, const wchar_t* key, int val) {
    wchar_t b[32];
    std::swprintf(b, 32, L"%d", val);
    WritePrivateProfileStringW(L"vehicles", key, b, path.c_str());
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }

constexpr uint64_t kIsLawEnforcementVehicle = 0x1A222320871FDED3ull;  // verified 1.0.2.1 _IS_LAW_ENFORCEMENT_VEHICLE

bool isPoliceVehicle(Entity veh) {
    if (!exists(veh)) return false;
    if (VEHICLE::IS_VEHICLE_SIREN_ON(veh)) return true;
    return ecs::canQueryLawVehicle(veh) && nativeExists(kIsLawEnforcementVehicle) &&
           lh::invoke<BOOL>(kIsLawEnforcementVehicle, veh) != FALSE;
}

bool isCopPed(Entity ped) { return ecs::isPedACopSafe(ped); }

}  // namespace

void VehOwnerController::load(const std::wstring& dir, const std::wstring& iniPath) {
    recordPath_ = dir + L"\\personal-vehicle.ini";
    cfg_.personalEnabled = readIniBool(iniPath, L"personal", true);
    cfg_.bringOnJoin = readIniBool(iniPath, L"bring_on_join", true);
    cfg_.defaultAccess =
        static_cast<PersonalVehAccess>(std::clamp(readIniInt(iniPath, L"personal_access", 0), 0, 2));
    cfg_.carjackSync = readIniBool(iniPath, L"carjack", true);
    cfg_.carjackWantedHook = readIniBool(iniPath, L"carjack_wanted", true);
    cfg_.probe = readIniBool(iniPath, L"owner_probe", false);
    sync_.configure(cfg_);
    loadSavedRecord();
    info_.config = cfg_;
    info_.hasSavedPersonal = savedRecord_.valid();
    info_.savedModel = savedRecord_.model;
    info_.savedModCount = savedRecord_.modItems.size();
    info_.localAccess = cfg_.defaultAccess;
}

void VehOwnerController::reset(bool host, uint32_t now) {
    clearAppliedPeerLock();
    host_ = host;
    bringAttempted_ = false;
    localPersonalEntity_ = {};
    lastAccessToastAt_ = 0;
    lastAutoSaveAt_ = 0;
    sync_.reset(now);
    sync_.configure(cfg_);
    info_ = Info{};
    info_.config = cfg_;
    info_.hasSavedPersonal = savedRecord_.valid();
    info_.savedModel = savedRecord_.model;
    info_.savedModCount = savedRecord_.modItems.size();
    info_.localAccess = cfg_.defaultAccess;
}

bool VehOwnerController::loadSavedRecord() {
    savedRecord_ = {};
    if (recordPath_.empty()) return false;
    FILE* f = nullptr;
    if (_wfopen_s(&f, recordPath_.c_str(), L"rb") != 0 || !f) return false;
    std::string text;
    char buf[512];
    while (size_t n = std::fread(buf, 1, sizeof(buf), f)) {
        if (text.size() + n > 8192) break;
        text.append(buf, n);
    }
    std::fclose(f);
    PersonalVehRecord rec;
    if (!parsePersonalVehRecord(text, rec)) return false;
    savedRecord_ = std::move(rec);
    return true;
}

bool VehOwnerController::saveRecordToDisk(const PersonalVehRecord& rec) const {
    if (recordPath_.empty() || !rec.valid()) return false;
    const std::string text = serializePersonalVehRecord(rec);
    if (text.empty()) return false;
    FILE* f = nullptr;
    if (_wfopen_s(&f, recordPath_.c_str(), L"wb") != 0 || !f) return false;
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    std::fclose(f);
    return ok;
}

void VehOwnerController::setPersonalEnabled(bool on, const std::wstring& iniPath) {
    cfg_.personalEnabled = on;
    writeIniInt(iniPath, L"personal", on ? 1 : 0);
    sync_.configure(cfg_);
    info_.config = cfg_;
    if (!on) clearAppliedPeerLock();
}

void VehOwnerController::setBringOnJoin(bool on, const std::wstring& iniPath) {
    cfg_.bringOnJoin = on;
    writeIniInt(iniPath, L"bring_on_join", on ? 1 : 0);
    sync_.configure(cfg_);
    info_.config = cfg_;
}

void VehOwnerController::setPersonalAccess(PersonalVehAccess access, const std::wstring& iniPath, uint32_t now) {
    cfg_.defaultAccess = access;
    writeIniInt(iniPath, L"personal_access", static_cast<int>(access));
    sync_.configure(cfg_);
    sync_.setLocalAccess(access, now);
    info_.config = cfg_;
    info_.localAccess = access;
}

void VehOwnerController::setCarjackSync(bool on, const std::wstring& iniPath) {
    cfg_.carjackSync = on;
    writeIniInt(iniPath, L"carjack", on ? 1 : 0);
    sync_.configure(cfg_);
    info_.config = cfg_;
}

void VehOwnerController::setCarjackWantedHook(bool on, const std::wstring& iniPath) {
    cfg_.carjackWantedHook = on;
    writeIniInt(iniPath, L"carjack_wanted", on ? 1 : 0);
    sync_.configure(cfg_);
    info_.config = cfg_;
}

void VehOwnerController::setProbe(bool on, const std::wstring& iniPath) {
    cfg_.probe = on;
    writeIniInt(iniPath, L"owner_probe", on ? 1 : 0);
    sync_.configure(cfg_);
    info_.config = cfg_;
}

bool VehOwnerController::saveCurrentVehicleAsPersonal(SharedWorld& shared, Link* evictLink, uint32_t now) {
    const Entity car = playerCar();
    if (!exists(car)) return false;
    if (ENTITY::IS_ENTITY_DEAD(car)) return false;

    const NetId existingId = shared.idOf(car);
    if (existingId != 0) {
        const auto meta = shared.vehicleMeta(existingId);
        if (meta.known && (!meta.mine || meta.pinned)) return false;
    }

    Description desc;
    if (!shared.readVehicleDescription(car, desc)) return false;
    const PersonalVehRecord rec = PersonalVehRecord::fromDescription(desc);
    if (!rec.valid()) return false;

    savedRecord_ = rec;
    saveRecordToDisk(rec);
    localPersonalEntity_ = car;

    NetId id = existingId;
    if (id == 0) id = shared.adopt(car, Thing::Vehicle, now, EntityPriority::PlayerVehicle, false, evictLink);
    if (id != 0) {
        shared.markPersonalVehicle(id);
        sync_.setLocalPersonalVehicle(id, cfg_.defaultAccess, now);
    }

    info_.hasSavedPersonal = true;
    info_.savedModel = savedRecord_.model;
    info_.savedModCount = savedRecord_.modItems.size();
    info_.localPersonalId = sync_.localPersonalVeh();
    info_.localAccess = sync_.localAccess();
    if (cfg_.probe) {
        char line[192];
        std::snprintf(line, sizeof(line),
                      "LuzLink: personal (S4.9): saved personal vehicle id=%u model=%016llX mods=%zu access=%s",
                      unsigned(id), static_cast<unsigned long long>(savedRecord_.model), savedRecord_.modItems.size(),
                      personalVehAccessName(cfg_.defaultAccess, false));
        logLine(line);
    }
    return true;
}

bool VehOwnerController::summonPersonalVehicle(SharedWorld& shared, Link* evictLink, uint32_t now) {
    if (!cfg_.personalEnabled || !savedRecord_.valid()) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;

    // If our current personal vehicle still exists nearby (< 25 m), simply re-sync it instead of duplicating.
    if (exists(localPersonalEntity_) && !ENTITY::IS_ENTITY_DEAD(localPersonalEntity_)) {
        const Vec3 myPos = fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
        const Vec3 carPos = fromGame(ENTITY::GET_ENTITY_COORDS(localPersonalEntity_, FALSE));
        if (length(carPos - myPos) < 25.f) {
            NetId id = shared.idOf(localPersonalEntity_);
            if (id == 0)
                id = shared.adopt(localPersonalEntity_, Thing::Vehicle, now, EntityPriority::PlayerVehicle, false,
                                  evictLink);
            if (id != 0) {
                shared.markPersonalVehicle(id);
                sync_.setLocalPersonalVehicle(id, cfg_.defaultAccess, now);
            }
            return true;
        }
    }

    const Vec3 myPos = fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
    const float headingRad = ENTITY::GET_ENTITY_HEADING(me);
    // Place 5.5 m to the right of the player's facing direction on safe ground.
    const Vec3 spawnPos = myPos + Vec3{std::cos(headingRad) * 5.5f, std::sin(headingRad) * 5.5f, 0.5f};

    if (shared.summoning()) return true;  // already on its way
    return shared.summonVehicle(savedRecord_.toDescription(), spawnPos, headingRad, now, evictLink,
                                [this, now](Entity spawned, NetId newId) {
                                    if (!spawned.valid()) {
                                        logLine("LuzLink: personal (S4.9): the game refused to spawn your vehicle");
                                        return;
                                    }
                                    localPersonalEntity_ = spawned;
                                    sync_.recordPersonalSpawned();
                                    if (newId != 0) sync_.setLocalPersonalVehicle(newId, cfg_.defaultAccess, now);
                                    info_.localPersonalId = sync_.localPersonalVeh();
                                    if (!cfg_.probe) return;
                                    char line[192];
                                    std::snprintf(line, sizeof(line),
                                                  "LuzLink: personal (S4.9): summoned personal vehicle id=%u "
                                                  "model=%016llX mods=%zu",
                                                  unsigned(newId),
                                                  static_cast<unsigned long long>(savedRecord_.model),
                                                  savedRecord_.modItems.size());
                                    logLine(line);
                                });
}

void VehOwnerController::clearAppliedPeerLock() {
    if (exists(appliedLockEntity_)) {
        const Entity me = activeLocalPed();
        if (exists(me)) VEHICLE::_SET_VEHICLE_DOORS_LOCKED_FOR_PED(appliedLockEntity_, me, FALSE);
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(appliedLockEntity_, 1);
    }
    appliedLockEntity_ = {};
    appliedLockVehId_ = 0;
}

void VehOwnerController::applyPeerLockState(const SharedWorld& shared) {
    const NetId pvId = sync_.peerPersonalVeh();
    const bool wantLock = cfg_.personalEnabled && pvId != 0 && sync_.peerPersonalLocked(pvId);
    if (!wantLock) {
        if (appliedLockVehId_ != 0) clearAppliedPeerLock();
        return;
    }
    const Entity veh = shared.entityOf(pvId);
    const Entity me = activeLocalPed();
    if (!exists(veh) || !exists(me)) return;
    if (appliedLockEntity_ != veh || appliedLockVehId_ != pvId) {
        clearAppliedPeerLock();
        VEHICLE::_SET_VEHICLE_DOORS_LOCKED_FOR_PED(veh, me, TRUE);
        VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, 2);
        appliedLockEntity_ = veh;
        appliedLockVehId_ = pvId;
    }
}

CarjackContext VehOwnerController::buildCarjackContext(NetId vehId, const SharedWorld& shared, Entity puppet) const {
    CarjackContext ctx;
    const auto meta = shared.vehicleMeta(vehId);
    if (!meta.known) return ctx;
    ctx.known = true;
    ctx.mine = meta.mine;
    ctx.pinned = meta.pinned;
    ctx.isPersonalVehicle = (vehId == sync_.localPersonalVeh());
    if (!exists(meta.ref)) return ctx;

    ctx.vehicleIsPolice = isPoliceVehicle(meta.ref);
    const Entity drv = VEHICLE::GET_PED_IN_VEHICLE_SEAT(meta.ref, -1);
    if (exists(drv)) {
        const Entity me = activeLocalPed();
        if (drv == me || drv == puppet || PED::IS_PED_A_PLAYER(drv) != FALSE) {
            ctx.driverIsPlayer = true;
        } else if (!PED::IS_PED_DEAD_OR_DYING(drv, TRUE)) {
            ctx.hasNpcDriver = true;
            ctx.driverNetId = shared.idOf(drv);
            ctx.driverIsCop = isCopPed(drv);
            const uint32_t weap = WEAPON::GET_SELECTED_PED_WEAPON(drv);
            ctx.driverArmed = (weap != 0 && weap != 0xA2719263u);  // unarmed hash
        }
    }
    return ctx;
}

void VehOwnerController::executeEjectOrder(const CarjackEjectOrder& order, SharedWorld& shared, Entity puppet,
                                           uint32_t now, const CrimeFn& reportCrime) {
    const Entity car = shared.entityOf(order.vehId);
    if (!exists(car)) return;
    shared.promoteEntity(order.vehId, EntityPriority::PlayerVehicle);

    Entity drv = order.driverId != 0 ? shared.entityOf(order.driverId) : Entity{};
    if (!exists(drv)) drv = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1);

    const Entity me = activeLocalPed();
    if (exists(drv) && drv != me && drv != puppet && !PED::IS_PED_A_PLAYER(drv)) {
        const NetId drvId = shared.idOf(drv);
        if (drvId != 0) shared.promoteEntity(drvId, EntityPriority::Interacted);

        // Eject NPC cleanly from driver seat and trigger authentic reaction (verified GTA VI 1.0.2.1 ABIs).
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(drv, FALSE, FALSE);
        TASK::TASK_LEAVE_VEHICLE(drv, car, 256, Entity{}, 0, 0);
        if (exists(puppet)) {
            if (order.reaction == CarjackReaction::Combat || order.reaction == CarjackReaction::CopCombat) {
                TASK::TASK_COMBAT_PED(drv, puppet, 0, 0, 16, 0);
            } else if (order.reaction == CarjackReaction::Flee) {
                TASK::TASK_FLEE_PED(drv, puppet, 0, -1);
            }
        }
    }

    if (order.crimeStars > 0 && reportCrime) {
        const Vec3 pos = fromGame(ENTITY::GET_ENTITY_COORDS(car, FALSE));
        reportCrime(order.crimeStars, pos, now);
    }

    if (cfg_.probe) {
        char line[192];
        std::snprintf(line, sizeof(line),
                      "LuzLink: carjack (S4.10): ejected NPC driver from veh=%u drv=%u reaction=%s crime=%u",
                      unsigned(order.vehId), unsigned(order.driverId), carjackReactionName(order.reaction, false),
                      unsigned(order.crimeStars));
        logLine(line);
    }
}

void VehOwnerController::onEvent(const VehOwnerEvent& ev, const SharedWorld& shared, Entity puppet, uint32_t now) {
    const CarjackContext ctx =
        (ev.op == VehOwnerOp::CarjackStart) ? buildCarjackContext(ev.vehId, shared, puppet) : CarjackContext{};
    sync_.onEvent(ev, ctx, now);
    if (cfg_.probe) {
        char line[192];
        std::snprintf(line, sizeof(line), "LuzLink: vehowner (S4.9/S4.10): rx %s veh=%u drv=%u seq=%u param=%u",
                      vehOwnerOpName(ev.op), unsigned(ev.vehId), unsigned(ev.driverId), ev.seq, unsigned(ev.param));
        logLine(line);
    }
}

void VehOwnerController::tick(Link& link, SharedWorld& shared, uint32_t now, Entity puppet, bool guest, bool skyActive,
                              bool suspended, const NotifyFn& notify, const CrimeFn& reportCrime) {
    const Entity me = activeLocalPed();
    const bool validMe = exists(me);
    const Entity myCar = validMe ? playerCar() : Entity{};

    // 1. S4.9 Auto-bring saved personal vehicle once right after guest SkyCam join flight lands.
    if (guest && !skyActive && !suspended && !bringAttempted_ && cfg_.personalEnabled && cfg_.bringOnJoin &&
        savedRecord_.valid() && !myCar.valid()) {
        bringAttempted_ = true;
        if (summonPersonalVehicle(shared, &link, now) && notify) {
            notify(ui("Your own vehicle is parked next to you", "Eigenes Fahrzeug neben dir bereitgestellt"), true, 1);
        }
    }

    // 2. S4.9 Auto-capture player's driven vehicle as personal snapshot when no personal vehicle is active yet.
    if (cfg_.personalEnabled && !suspended && validMe && myCar.valid() && PED::GET_SEAT_PED_IS_USING(me) == -1 &&
        sync_.localPersonalVeh() == 0 && (!lastAutoSaveAt_ || timeDiff(now, lastAutoSaveAt_) >= 2000)) {
        const NetId vid = shared.idOf(myCar);
        const auto meta = vid ? shared.vehicleMeta(vid) : SharedWorld::VehicleMeta{};
        if (vid != 0 && meta.known && meta.mine && !meta.pinned && vid != sync_.peerPersonalVeh()) {
            lastAutoSaveAt_ = now;
            saveCurrentVehicleAsPersonal(shared, &link, now);
        }
    }

    // 3. S4.9 Enforce peer personal vehicle access (Locked doors or PassengerOnly driver-seat protection).
    applyPeerLockState(shared);
    if (cfg_.personalEnabled && !suspended && validMe && sync_.peerPersonalVeh() != 0) {
        const NetId pvId = sync_.peerPersonalVeh();
        const Entity pvEnt = shared.entityOf(pvId);
        if (exists(pvEnt)) {
            if (sync_.peerPersonalLocked(pvId) && PED::IS_PED_GETTING_INTO_A_VEHICLE(me) &&
                PED::GET_VEHICLE_PED_IS_ENTERING(me, FALSE) == pvEnt) {
                TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);
                sync_.recordAccessBlocked();
                if (!lastAccessToastAt_ || timeDiff(now, lastAccessToastAt_) >= 2000) {
                    lastAccessToastAt_ = now;
                    if (notify) notify(ui("Partner's personal vehicle is locked", "Privatfahrzeug des Partners ist gesperrt"), true, 2);
                }
            } else if (sync_.peerPersonalBlocksDriving(pvId) && !sync_.peerPersonalLocked(pvId)) {
                // PassengerOnly: redirect attempts to enter driver seat (-1) onto a free passenger seat.
                if (!myCar.valid() && PED::IS_PED_GETTING_INTO_A_VEHICLE(me) &&
                    PED::GET_VEHICLE_PED_IS_ENTERING(me, FALSE) == pvEnt &&
                    PED::GET_SEAT_PED_IS_TRYING_TO_ENTER(me) == -1) {
                    const auto meta = shared.vehicleMeta(pvId);
                    const int maxP = std::clamp<int>(meta.maxPassengers, 0, 15);
                    int freeSeat = -1;
                    for (int s = 0; s < maxP; ++s) {
                        if (!VEHICLE::GET_PED_IN_VEHICLE_SEAT(pvEnt, s).valid()) {
                            freeSeat = s;
                            break;
                        }
                    }
                    if (freeSeat >= 0) {
                        TASK::TASK_ENTER_VEHICLE(me, pvEnt, 5000, freeSeat, 2.0f, 1);
                    } else {
                        TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);
                    }
                    sync_.recordAccessBlocked();
                    if (!lastAccessToastAt_ || timeDiff(now, lastAccessToastAt_) >= 2000) {
                        lastAccessToastAt_ = now;
                        if (notify) notify(ui("Partner's personal vehicle — passenger seats only", "Privatfahrzeug des Partners — nur Beifahrer erlaubt"), true, 2);
                    }
                }
            }
        }
    }

    // 4. S4.10 Detect local player carjacking a remote S3.1/S3.3 vehicle with an NPC driver.
    if (cfg_.carjackSync && !suspended && validMe && !myCar.valid() && !sync_.carjackInFlight()) {
        Entity targetCar{};
        if (PED::IS_PED_JACKING(me)) {
            const Entity victim = PED::GET_JACK_TARGET(me);
            if (exists(victim) && PED::IS_PED_IN_ANY_VEHICLE(victim, FALSE, FALSE, FALSE))
                targetCar = PED::GET_VEHICLE_PED_IS_USING(victim, FALSE);
        }
        if (!exists(targetCar) && PED::IS_PED_GETTING_INTO_A_VEHICLE(me)) {
            const Entity entering = PED::GET_VEHICLE_PED_IS_ENTERING(me, FALSE);
            if (exists(entering) && PED::GET_SEAT_PED_IS_TRYING_TO_ENTER(me) == -1) targetCar = entering;
        }
        if (exists(targetCar)) {
            const NetId vid = shared.idOf(targetCar);
            if (vid != 0) {
                const auto meta = shared.vehicleMeta(vid);
                if (meta.known && !meta.mine && !meta.pinned) {
                    const Entity drv = VEHICLE::GET_PED_IN_VEHICLE_SEAT(targetCar, -1);
                    const bool npcDriver = exists(drv) && drv != me && drv != puppet &&
                                           PED::IS_PED_A_PLAYER(drv) == FALSE &&
                                           PED::IS_PED_DEAD_OR_DYING(drv, TRUE) == FALSE;
                    if (npcDriver) {
                        sync_.startCarjack(vid, shared.idOf(drv), now);
                    }
                }
            }
        }
    }

    // 5. Update SharedWorld overrides (owner carjack yield + personal vehicle lock).
    NetId activeYieldId = 0;
    const NetId ownPersonalLockId =
        sync_.ownPersonalBlocksTakeover(sync_.localPersonalVeh()) ? sync_.localPersonalVeh() : 0;

    // 6. Tick core VehOwnerSync, flush outgoing reliable events and execute owner/thief actions.
    const VehOwnerDrain drain = sync_.tick(now);
    for (const auto& ev : drain.outgoing) {
        link.post(encodeEvent(ev));
        if (cfg_.probe) {
            char line[192];
            std::snprintf(line, sizeof(line), "LuzLink: vehowner (S4.9/S4.10): tx %s veh=%u drv=%u seq=%u param=%u",
                          vehOwnerOpName(ev.op), unsigned(ev.vehId), unsigned(ev.driverId), ev.seq, unsigned(ev.param));
            logLine(line);
        }
    }
    for (const auto& order : drain.ejectOrders) {
        executeEjectOrder(order, shared, puppet, now, reportCrime);
        activeYieldId = order.vehId;
    }
    // Check if any previously yielded vehicle is still inside its grace window.
    if (activeYieldId == 0) {
        shared.forEachVehicle([&](NetId id, bool mine, Entity, uint64_t) {
            if (mine && activeYieldId == 0 && sync_.isCarjackYielding(id, now)) activeYieldId = id;
        });
    }
    shared.setVehicleOwnerOverrides(activeYieldId, ownPersonalLockId);

    if (drain.requestOwnershipVeh != 0) {
        shared.requestVehicleOwnership(link, drain.requestOwnershipVeh, now);
    }
    if (drain.carjackDenied && notify) {
        const char* msg = drain.denyReason == CarjackDenyReason::PersonalLocked
                              ? ui("Partner's personal vehicle is protected", "Privatfahrzeug des Partners ist geschützt")
                              : drain.denyReason == CarjackDenyReason::MissionPinned
                                    ? ui("Mission vehicle belongs to the host", "Missionsfahrzeug gehört dem Host")
                                    : nullptr;
        if (msg) notify(msg, true, 2);
    }

    // 7. Refresh Info snapshot for F4 UI & diagnostics.
    info_.config = cfg_;
    info_.stats = sync_.stats();
    info_.hasSavedPersonal = savedRecord_.valid();
    info_.savedModel = savedRecord_.model;
    info_.savedModCount = savedRecord_.modItems.size();
    info_.localPersonalId = sync_.localPersonalVeh();
    info_.localAccess = sync_.localAccess();
    info_.peerPersonalId = sync_.peerPersonalVeh();
    info_.peerAccess = sync_.peerPersonalAccess();
    info_.carjackInFlight = sync_.carjackInFlight();
}

}  // namespace luzlink::game
