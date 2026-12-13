#include "presence.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>

#include "main.h"
#include "natives.h"

namespace luzlink::game {

namespace {

// Offline-verified null-safe GTA VI 1.0.2.1 natives (docs/research/presence.md).
constexpr uint64_t kGetInteriorFromEntity = 0xA89B909E4BE89767ull;
constexpr uint64_t kGetRoomKeyFromEntity = 0x14AD5039F891B91Full;
constexpr uint64_t kGetInteriorAtCoords = 0xA3B96F8F322C9361ull;
constexpr uint64_t kIsValidInterior = 0xA6086093FE83E4CEull;
constexpr uint64_t kIsInteriorReady = 0x2BA240376BEA9F2Dull;
constexpr uint64_t kPinInteriorInMemory = 0x4097FE9742C2CC15ull;
constexpr uint64_t kUnpinInterior = 0x7EB09FAAF802E5F4ull;
constexpr uint64_t kForceRoomForEntity = 0xB36896BA43D65676ull;
constexpr uint64_t kClearRoomForEntity = 0x4035EC575E89D2A4ull;
constexpr uint64_t kRetainEntityInInterior = 0xA0E940A3A429E98Cull;
constexpr uint64_t kResetEntityAlpha = 0xB88626548BB4610Bull;
constexpr uint64_t kSetEntityVisible = 0x37B27ED0E86B4B03ull;
constexpr uint64_t kIsPedUsingAnyScenario = 0x7F07AEBCA854B5CFull;

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    if (ini.empty()) return def;
    return GetPrivateProfileIntW(L"world", key, def ? 1 : 0, ini.c_str()) != 0;
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"world", key, val ? L"1" : L"0", ini.c_str());
}

}  // namespace

void PresenceController::load(const std::wstring& iniPath) {
    iniPath_ = iniPath;
    cfg_.interiorsEnabled = readIniBool(iniPath_, L"interiors", true);
    cfg_.portalRefreshEnabled = readIniBool(iniPath_, L"portal_refresh", true);
    cfg_.sideActivitiesEnabled = readIniBool(iniPath_, L"side_activities", true);
    cfg_.probe = readIniBool(iniPath_, L"presence_probe", false);
    sync_.configure(cfg_);
}

void PresenceController::setInteriorsEnabled(bool on, const std::wstring& iniPath) {
    cfg_.interiorsEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"interiors", on);
    if (!on) unpinInterior();
}

void PresenceController::setPortalRefreshEnabled(bool on, const std::wstring& iniPath) {
    cfg_.portalRefreshEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"portal_refresh", on);
}

void PresenceController::setSideActivitiesEnabled(bool on, const std::wstring& iniPath) {
    cfg_.sideActivitiesEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"side_activities", on);
}

void PresenceController::onConnected(uint32_t now) {
    nextPollAt_ = 0;
    pendingPortalApply_ = false;
    lastPuppet_ = {};
    sync_.reset(now);
    sync_.configure(cfg_);
}

void PresenceController::onLeave(uint32_t now, Entity puppet) {
    clearPuppetRoom(puppet);
    unpinInterior();
    pendingPortalApply_ = false;
    lastPuppet_ = {};
    sync_.reset(now);
    sync_.configure(cfg_);
}

void PresenceController::reset(uint32_t now, Entity puppet) { onLeave(now, puppet); }

// ---- S9.2 Interior Pinning & Portal-Tracker Refresh -------------------------------------------------------------

int PresenceController::resolveLocalInterior(Vec3 pos, uint32_t remoteInteriorId) const {
    if (nativeExists(kGetInteriorAtCoords)) {
        const int byPos = INTERIOR::GET_INTERIOR_AT_COORDS(toGame(pos));
        if (byPos > 0 && (!nativeExists(kIsValidInterior) || INTERIOR::IS_VALID_INTERIOR(byPos) != FALSE)) return byPos;
    }
    if (remoteInteriorId != 0 && nativeExists(kIsValidInterior) &&
        INTERIOR::IS_VALID_INTERIOR(static_cast<int>(remoteInteriorId)) != FALSE) {
        return static_cast<int>(remoteInteriorId);
    }
    return 0;
}

void PresenceController::pinInterior(Vec3 pos, uint32_t remoteInteriorId) {
    if (!cfg_.interiorsEnabled) return;
    const int localInt = resolveLocalInterior(pos, remoteInteriorId);
    if (localInt <= 0) return;
    if (pinnedLocalInterior_ == localInt) return;
    unpinInterior();
    if (nativeExists(kPinInteriorInMemory)) {
        INTERIOR::PIN_INTERIOR_IN_MEMORY(localInt);
        pinnedLocalInterior_ = localInt;
        sync_.noteInteriorPinChange(true);
        if (cfg_.probe) {
            char b[128];
            std::snprintf(b, sizeof(b), "LuzLink presence (S9.2): pinned interior local=%d (remote=%u)", localInt,
                          remoteInteriorId);
            logLine(b);
        }
    }
}

void PresenceController::unpinInterior() {
    if (pinnedLocalInterior_ <= 0) return;
    if (nativeExists(kUnpinInterior)) {
        INTERIOR::UNPIN_INTERIOR(pinnedLocalInterior_);
        sync_.noteInteriorPinChange(false);
        if (cfg_.probe) {
            char b[96];
            std::snprintf(b, sizeof(b), "LuzLink presence (S9.2): unpinned interior local=%d", pinnedLocalInterior_);
            logLine(b);
        }
    }
    pinnedLocalInterior_ = 0;
}

bool PresenceController::applyPuppetPortalRefresh(Entity puppet, Vec3 pos, uint32_t remoteInteriorId,
                                                  uint32_t roomKey) {
    if (!cfg_.interiorsEnabled || !cfg_.portalRefreshEnabled || !exists(puppet)) return false;
    const int localInt = pinnedLocalInterior_ > 0 ? pinnedLocalInterior_ : resolveLocalInterior(pos, remoteInteriorId);
    if (localInt <= 0) return false;
    if (nativeExists(kIsInteriorReady) && INTERIOR::IS_INTERIOR_READY(localInt) == FALSE) {
        return false;  // Interior still streaming; caller retries on next 2 Hz poll
    }
    if (nativeExists(kForceRoomForEntity)) {
        INTERIOR::FORCE_ROOM_FOR_ENTITY(puppet, localInt, roomKey);
    }
    if (nativeExists(kRetainEntityInInterior)) {
        INTERIOR::RETAIN_ENTITY_IN_INTERIOR(puppet, localInt);
    }
    if (nativeExists(kResetEntityAlpha)) {
        ENTITY::RESET_ENTITY_ALPHA(puppet);
    }
    if (nativeExists(kSetEntityVisible)) {
        ENTITY::SET_ENTITY_VISIBLE(puppet, TRUE);
    }
    puppetRoomForced_ = true;
    if (cfg_.probe) {
        char b[160];
        std::snprintf(b, sizeof(b),
                      "LuzLink presence (S9.2): refreshed puppet portal tracker int=%d room=0x%08X", localInt, roomKey);
        logLine(b);
    }
    return true;
}

void PresenceController::clearPuppetRoom(Entity puppet) {
    if (!puppetRoomForced_) return;
    if (exists(puppet)) {
        if (nativeExists(kClearRoomForEntity)) INTERIOR::CLEAR_ROOM_FOR_ENTITY(puppet);
        if (nativeExists(kResetEntityAlpha)) ENTITY::RESET_ENTITY_ALPHA(puppet);
    }
    puppetRoomForced_ = false;
}

// ---- S9.3 F4 Actions --------------------------------------------------------------------------------------------

void PresenceController::cycleSelectedActivity() {
    static constexpr SideActivityKind kOrder[] = {
        SideActivityKind::StreetRace, SideActivityKind::Sports,       SideActivityKind::HuntingFishing,
        SideActivityKind::ArcadeBar,  SideActivityKind::Gym,          SideActivityKind::Minigame,
        SideActivityKind::FreeroamEvent};
    constexpr size_t n = sizeof(kOrder) / sizeof(kOrder[0]);
    for (size_t i = 0; i < n; ++i) {
        if (kOrder[i] == selectedActivity_) {
            selectedActivity_ = kOrder[(i + 1) % n];
            return;
        }
    }
    selectedActivity_ = kOrder[0];
}

bool PresenceController::toggleManualActivity(uint32_t now, const NotifyFn& notify) {
    const auto st = sync_.stats(now);
    if (st.localActivity.active) {
        return sync_.endManualActivity(100, true, now);
    }
    const auto& lf = localFrame();
    const Entity me = lf.valid ? lf.me : PLAYER::PLAYER_PED_ID();
    if (!exists(me)) return false;
    const Vec3 pos = lf.valid ? lf.myPos : fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
    const int inter = nativeExists(kGetInteriorFromEntity) ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0;
    const bool ok = sync_.startManualActivity(selectedActivity_, sideActivityName(selectedActivity_, false),
                                              static_cast<uint32_t>(std::max(0, inter)), pos, now);
    if (!ok && notify) notify("Enable side activities in Settings first",
                              "Nebenaktivitäten zuerst in den Einstellungen aktivieren", 0);
    return ok;
}

bool PresenceController::sendInvite(uint32_t now, const NotifyFn& notify) {
    const auto& lf = localFrame();
    const Entity me = lf.valid ? lf.me : PLAYER::PLAYER_PED_ID();
    if (!exists(me)) return false;
    const Vec3 pos = lf.valid ? lf.myPos : fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
    const int inter = nativeExists(kGetInteriorFromEntity) ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0;
    const auto st = sync_.stats(now);
    const std::string lbl = st.localActivity.active
                                ? st.localActivity.label
                                : (inter > 0 ? std::string("Interior") : std::string("Join me"));
    (void)notify;
    return sync_.sendInvite(pos, static_cast<uint32_t>(std::max(0, inter)), lbl, now);
}

bool PresenceController::acceptInvite(uint32_t now, const FlyToFn& flyTo, const NotifyFn& notify) {
    Vec3 target{};
    if (!sync_.replyInvite(true, now, &target)) {
        if (notify) notify("No active partner invite", "Keine aktive Partner-Einladung", 0);
        return false;
    }
    if (flyTo) flyTo(target);
    return true;
}

bool PresenceController::declineInvite(uint32_t now, const NotifyFn& notify) {
    (void)notify;
    return sync_.replyInvite(false, now, nullptr);
}

bool PresenceController::forceRefreshPuppetPortal(Entity puppet, uint32_t now, const NotifyFn& notify) {
    if (!sync_.peerInterior().inside) {
        if (notify) notify("Partner is currently outdoors", "Partner ist aktuell im Freien", 0);
        return false;
    }
    pinInterior(sync_.peerInterior().pos, sync_.peerInterior().interiorId);
    const bool ok = applyPuppetPortalRefresh(puppet, sync_.peerInterior().pos, sync_.peerInterior().interiorId,
                                             sync_.peerInterior().roomKey);
    if (notify) {
        notify(ok ? "Puppet portal tracker refreshed" : "Interior streaming — retrying automatically",
               ok ? "Puppen-Portal-Tracker aktualisiert" : "Innenraum lädt — wird automatisch wiederholt",
               ok ? 1 : 0);
    }
    (void)now;
    return ok;
}

// ---- Wire Intake & Script-Fiber Tick ----------------------------------------------------------------------------

bool PresenceController::onEvent(const PresenceEvent& ev, uint32_t now) {
    const bool ok = sync_.onEvent(ev, now);
    if (cfg_.probe && ok) {
        char b[160];
        std::snprintf(b, sizeof(b), "LuzLink presence (S9): rx %s seq=%u int=%u room=0x%08X act=%u",
                      presenceOpName(ev.op), ev.seq, ev.interiorId, ev.roomKey, unsigned(ev.activity));
        logLine(b);
    }
    return ok;
}

void PresenceController::tick(Link& link, uint32_t now, bool connected, bool missionActive, bool suspended,
                              Entity puppet, const NotifyFn& notify) {
    if (!connected || suspended) return;

    // 2 Hz low-overhead local interior, portal & scenario observation via LocalFrameCache.
    if (nextPollAt_ == 0 || static_cast<int32_t>(now - nextPollAt_) >= 500) {
        nextPollAt_ = now;
        const auto& lf = localFrame();
        const Entity me = lf.valid ? lf.me : PLAYER::PLAYER_PED_ID();
        if (exists(me)) {
            const Vec3 pos = lf.valid ? lf.myPos : fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
            const int inter = nativeExists(kGetInteriorFromEntity) ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0;
            const uint32_t interU = static_cast<uint32_t>(std::max(0, inter));
            const uint32_t roomKey =
                (inter > 0 && nativeExists(kGetRoomKeyFromEntity)) ? INTERIOR::GET_ROOM_KEY_FROM_ENTITY(me) : 0u;

            sync_.observeLocalInterior(interU, roomKey, pos, now);

            if (cfg_.sideActivitiesEnabled) {
                const bool inScenario =
                    nativeExists(kIsPedUsingAnyScenario) && PED::IS_PED_USING_ANY_SCENARIO(me, FALSE) != FALSE;
                sync_.observeLocalActivity(inScenario, missionActive, interU, pos, now);
            }
        }

        // If puppet respawned while partner is inside an interior, trigger a fresh portal-tracker refresh!
        if (exists(puppet) && puppet != lastPuppet_) {
            lastPuppet_ = puppet;
            if (sync_.peerInterior().inside) {
                sync_.requestPortalRefreshIfNeeded(now);
            }
        }

        // Retry deferred portal refresh once interior finishes streaming (max 5 s).
        if (pendingPortalApply_) {
            if (static_cast<int32_t>(now - pendingPortalSince_) >= 5000) {
                pendingPortalApply_ = false;
            } else if (applyPuppetPortalRefresh(puppet, pendingPortalCoord_, pendingPortalRemoteInt_,
                                                pendingPortalRoomKey_)) {
                pendingPortalApply_ = false;
            }
        }
    }

    const PresenceDrain d = sync_.tick(now);
    for (const auto& ev : d.outgoing) link.post(encodeEvent(ev));

    if (d.pinInterior) {
        pinInterior(d.pinCoord, d.pinRemoteInteriorId);
    }
    if (d.refreshPuppetPortal) {
        if (!applyPuppetPortalRefresh(puppet, d.refreshCoord, d.refreshRemoteInteriorId, d.refreshRoomKey)) {
            pendingPortalApply_ = true;
            pendingPortalRemoteInt_ = d.refreshRemoteInteriorId;
            pendingPortalRoomKey_ = d.refreshRoomKey;
            pendingPortalCoord_ = d.refreshCoord;
            pendingPortalSince_ = now;
        }
    }
    if (d.clearPuppetRoom) {
        pendingPortalApply_ = false;
        clearPuppetRoom(puppet);
    }
    if (d.unpinInterior) {
        unpinInterior();
    }
    if (!d.noticeEn.empty() && notify) {
        notify(d.noticeEn, d.noticeDe, d.noticeTone);
    }
}

PresenceController::Info PresenceController::info(uint32_t now) const {
    Info out;
    out.config = cfg_;
    out.stats = sync_.stats(now);
    out.pendingInvite = sync_.pendingInvite();
    out.pinnedLocalInterior = pinnedLocalInterior_;
    out.pinnedInteriorReady =
        pinnedLocalInterior_ > 0 &&
        (!nativeExists(kIsInteriorReady) || INTERIOR::IS_INTERIOR_READY(pinnedLocalInterior_) != FALSE);
    out.selectedActivity = selectedActivity_;
    return out;
}

}  // namespace luzlink::game
