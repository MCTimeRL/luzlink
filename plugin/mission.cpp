#include "mission.h"
#include "safe_ecs.h"
#include "storycoop.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace luzlink::game {
namespace {
// Popups follow the Windows UI language, like Ghost::say callers in ghost.cpp.
bool uiGerman() {
    static const bool de = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    return de;
}
const char* ui(const char* en, const char* de) { return uiGerman() ? de : en; }

constexpr uint32_t kBuild1021 = 1794606036u;
// Verified GTA VI 1.0.2.1 (Build 1794606036) natives & global RVA (docs/research/mission.md).
constexpr uint64_t kSetMissionFlag = 0xA57D0A7C46C570F5ull;      // writes byte [gameBase + 0x98F84A8]
constexpr uint64_t kRvaMissionFlagByte = 0x98F84A8ull;           // lock-free SEH read of SET_MISSION_FLAG byte
constexpr uint64_t kIsCutscenePlaying = 0x5729033625EDA6F2ull;   // ANIMSCENE::_IS_CUTSCENE_PLAYING
constexpr uint64_t kUiMissionHudVisible = 0x2500C6A2BC6DF401ull; // HUD::_UI_IS_MISSION_HUD_ITEM_VISIBLE
constexpr uint64_t kIsAutoSavePending = 0xCAF5A18E7A234107ull;   // MISC::_IS_AUTO_SAVE_PENDING (docs/research/dialoge.md)

using FlowRunFn = int (*)(const char*, char*, int);

FlowRunFn resolveFlowRun() {
    static bool resolved = false;
    static FlowRunFn fn = nullptr;
    if (!resolved) {
        resolved = true;
        if (HMODULE h = GetModuleHandleW(L"LuzHook.dll")) {
            fn = reinterpret_cast<FlowRunFn>(GetProcAddress(h, "flowRun"));
        }
    }
    return fn;
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
Vec3 posOf(Entity e) { return fromGame(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(L"story", key, def ? 1 : 0, ini.c_str()) != 0;
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"story", key, val ? L"1" : L"0", ini.c_str());
}

}  // namespace

// ---- Verified Engine Readers -----------------------------------------------------------------------------------

bool MissionController::readMissionFlagLockFree(bool& outVal) {
    if (!ecs::buildSupported()) return false;
    const uint64_t base = ecs::gameBaseAddr();
    if (!base) return false;
    uint8_t b = 0;
    if (!ecs::safeReadVal(base + kRvaMissionFlagByte, b)) return false;
    outVal = b != 0;
    return true;
}

bool MissionController::readMissionHudVisible() {
    return nativeExists(kUiMissionHudVisible) && lh::invoke<BOOL>(kUiMissionHudVisible) != FALSE;
}

bool MissionController::readCutscenePlaying() {
    return nativeExists(kIsCutscenePlaying) && ecs::hasScriptThreadTable() &&
           lh::invoke<BOOL>(kIsCutscenePlaying) != FALSE;
}

bool MissionController::readAutoSavePending() {
    return nativeExists(kIsAutoSavePending) && lh::invoke<BOOL>(kIsAutoSavePending) != FALSE;
}

bool MissionController::flowSdkAvailable() { return resolveFlowRun() != nullptr; }

uint64_t MissionController::snapshotFlowDigestOnce() {
    return StoryCoopController::snapshotFlowDigestOnce();
}

// ---- Guest Solo-Mission Suppression & Guaranteed Baseline Restore ----------------------------------------------

void MissionController::applyGuestSuppression() {
    if (host_ || !sessionActive_ || !cfg_.enabled || !cfg_.suppressGuestMissions) return;
    if (!guestBaselineCaptured_) {
        bool cur = false;
        guestBaselineVal_ = readMissionFlagLockFree(cur) ? cur : false;
        guestBaselineCaptured_ = true;
    }
    if (!guestSuppressionApplied_ && nativeExists(kSetMissionFlag)) {
        lh::invoke<void>(kSetMissionFlag, TRUE);
        guestSuppressionApplied_ = true;
    }
}

void MissionController::restoreGuestSuppression() {
    if (guestSuppressionApplied_ && nativeExists(kSetMissionFlag)) {
        lh::invoke<void>(kSetMissionFlag, guestBaselineVal_ ? TRUE : FALSE);
    }
    guestSuppressionApplied_ = false;
    guestBaselineCaptured_ = false;
    guestBaselineVal_ = false;
}

// ---- Lifecycle & INI Settings ----------------------------------------------------------------------------------

void MissionController::load(const std::wstring& iniPath) {
    iniPath_ = iniPath;
    cfg_ = MissionConfig{};
    cfg_.enabled = readIniBool(iniPath, L"mission_sync", true);
    cfg_.suppressGuestMissions = readIniBool(iniPath, L"suppress_guest", true);
    cfg_.inviteOnStart = readIniBool(iniPath, L"invite_on_start", true);
    cfg_.releasePuppetCutscene = readIniBool(iniPath, L"cutscene_release", true);
    cfg_.saveSync = readIniBool(iniPath, L"save_sync", true);
    cfg_.farMissionEntities = readIniBool(iniPath, L"far_missions", true);
    cfg_.wheelGuard = readIniBool(iniPath, L"wheel", true);
    wchar_t modeBuf[32] = {};
    GetPrivateProfileStringW(L"story", L"switch_mode", L"block", modeBuf, 32, iniPath.c_str());
    if (_wcsicmp(modeBuf, L"swap") == 0) cfg_.switchMode = StorySwitchMode::Swap;
    else if (_wcsicmp(modeBuf, L"restore") == 0) cfg_.switchMode = StorySwitchMode::Restore;
    else cfg_.switchMode = StorySwitchMode::Block;
    cfg_.probe = readIniBool(iniPath, L"mission_probe", false);
    sync_.configure(cfg_);
}

void MissionController::onConnected(bool host, uint32_t now) {
    restoreGuestSuppression();
    host_ = host;
    sessionActive_ = true;
    wasMissionActive_ = false;
    wasAutoSavePending_ = false;
    nextPollAt_ = now;
    sync_.reset(host, now);
    sync_.configure(cfg_);
    if (!host_) applyGuestSuppression();
}

void MissionController::onLeave(uint32_t now) {
    if (host_ && sessionActive_ && sync_.active()) {
        sync_.endManualMission(MissionOutcome::Disconnected, now);
    }
    restoreGuestSuppression();
    sessionActive_ = false;
    wasMissionActive_ = false;
}

void MissionController::reset(bool host, uint32_t now) {
    onLeave(now);
    host_ = host;
    sync_.reset(host, now);
    sync_.configure(cfg_);
}

void MissionController::setEnabled(bool on, const std::wstring& iniPath) {
    cfg_.enabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"mission_sync", on);
    if (!on) restoreGuestSuppression();
    else if (!host_ && sessionActive_) applyGuestSuppression();
}

void MissionController::setSuppressGuest(bool on, const std::wstring& iniPath) {
    cfg_.suppressGuestMissions = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"suppress_guest", on);
    if (!on) restoreGuestSuppression();
    else if (!host_ && sessionActive_) applyGuestSuppression();
}

void MissionController::setInviteOnStart(bool on, const std::wstring& iniPath) {
    cfg_.inviteOnStart = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"invite_on_start", on);
}

void MissionController::setCutsceneRelease(bool on, const std::wstring& iniPath) {
    cfg_.releasePuppetCutscene = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"cutscene_release", on);
}

void MissionController::setSaveSync(bool on, const std::wstring& iniPath) {
    cfg_.saveSync = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"save_sync", on);
}

void MissionController::setFarMissionEntities(bool on, const std::wstring& iniPath) {
    cfg_.farMissionEntities = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"far_missions", on);
}

void MissionController::setWheelGuard(bool on, const std::wstring& iniPath) {
    cfg_.wheelGuard = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"wheel", on);
}

void MissionController::setSwitchMode(StorySwitchMode mode, const std::wstring& iniPath) {
    cfg_.switchMode = mode;
    sync_.configure(cfg_);
    if (!iniPath.empty()) {
        const wchar_t* txt = mode == StorySwitchMode::Swap ? L"swap"
                             : mode == StorySwitchMode::Restore ? L"restore"
                                                                : L"block";
        WritePrivateProfileStringW(L"story", L"switch_mode", txt, iniPath.c_str());
    }
}

// ---- F4 Session Actions ----------------------------------------------------------------------------------------

bool MissionController::sendFlightInvite(uint32_t now, const NotifyFn& notify) {
    if (!host_ || !sessionActive_ || !cfg_.enabled) return false;
    const Entity me = activeLocalPed();
    const Vec3 pos = exists(me) ? posOf(me) : sync_.missionAnchor();
    if (!sync_.active()) {
        if (notify) notify(ui("No host mission running to invite to", "Aktuell läuft keine Host-Mission für eine Einladung"), true, 2);
        return false;
    }
    if (!sync_.sendFlightInvite(pos, now)) return false;
    if (notify) notify(ui("Mission flight invite sent to partner", "Missions-Flug-Einladung an Partner gesendet"), true, 1);
    return true;
}

bool MissionController::acceptFlightInvite(uint32_t now, const FlyFn& flyToPartner, const NotifyFn& notify) {
    if (host_ || !sessionActive_) return false;
    const Entity me = activeLocalPed();
    const Vec3 myPos = exists(me) ? posOf(me) : Vec3{};
    Vec3 targetPos{};
    const uint16_t distM = static_cast<uint16_t>(
        std::clamp(std::lround(length(sync_.pendingInvite().targetPos - myPos)), 0L, 65535L));
    if (!sync_.replyInvite(true, distM, now, &targetPos)) {
        // Even if the 30 s banner expired, allow direct SkyCam flight while Host mission is still active.
        if (sync_.active() && flyToPartner && flyToPartner()) {
            if (notify) notify(ui("Flying to the host's running mission …", "Fliege zur laufenden Mission des Hosts …"), true, 1);
            return true;
        }
        return false;
    }
    if (flyToPartner) (void)flyToPartner();
    if (notify) notify(ui("Mission invite accepted — SkyCam flight to host starting", "Missions-Einladung angenommen — SkyCam-Flug zum Host startet"), true, 1);
    return true;
}

bool MissionController::declineFlightInvite(uint32_t now, const NotifyFn& notify) {
    if (!sync_.replyInvite(false, 0, now)) return false;
    if (notify) notify(ui("Mission flight invite declined", "Missions-Flug-Einladung abgelehnt"), true, 0);
    return true;
}

bool MissionController::toggleManualTestMission(uint32_t now, const NotifyFn& notify) {
    if (!host_ || !sessionActive_ || !cfg_.enabled) return false;
    if (sync_.active()) {
        if (sync_.endManualMission(MissionOutcome::Passed, now)) {
            if (notify) notify(ui("Test mission ended (Ev::MissionState End)", "Test-Mission beendet (Ev::MissionState End)"), true, 1);
            return true;
        }
        return false;
    }
    const Entity me = activeLocalPed();
    const Vec3 pos = exists(me) ? posOf(me) : Vec3{};
    if (sync_.startManualMission("Koop-Mission (Test)", pos, now)) {
        if (notify) notify(ui("Test mission started — flight invite sent to partner", "Test-Mission gestartet — Flug-Einladung an Partner gesendet"), true, 1);
        return true;
    }
    return false;
}

bool MissionController::saveCoopProgress(uint32_t now, const SaveProfileFn& saveProfile, const NotifyFn& notify) {
    if (!sessionActive_) return false;
    uint64_t digest = 0;
    if (host_) {
        if (saveProfile) (void)saveProfile(&digest);
        const bool sent = sync_.requestSaveCheckpoint(SaveReason::Manual, snapshotFlowDigestOnce(),
                                                      "Koop-Speicherpunkt", now);
        if (notify) {
            notify(sent ? ui("Co-op save point sent to partner (guest story save untouched)",
                           "Koop-Speicherpunkt an Partner gesendet (Gast-SP bleibt unberührt)")
                        : ui("Co-op save sync is off", "Koop-Speicher-Sync ist deaktiviert"),
                   true, sent ? 1 : 2);
        }
        return sent;
    }
    const bool ok = saveProfile ? saveProfile(&digest) : false;
    if (notify) {
        notify(ok ? ui("Co-op progress saved (story save untouched)", "Koop-Fortschritt gesichert (SP-Spielstand unberührt)")
                  : ui("Could not save co-op profile", "Koop-Profil konnte nicht gespeichert werden"),
               true, ok ? 1 : 2);
    }
    return ok;
}

// ---- Events & 2 Hz Tick Loop (< 0.05 ms) -----------------------------------------------------------------------

bool MissionController::onEvent(const MissionEvent& ev, uint32_t now, const NotifyFn& notify) {
    const bool ok = sync_.onEvent(ev, now);
    if (!ok || !notify) return ok;

    switch (ev.op) {
    case MissionOp::Start:
        notify(ui("Host started a mission: ", "Host hat Mission gestartet: ") +
                   (ev.text.empty() ? std::string(ui("Story mission", "Story-Mission")) : ev.text),
               true, 1);
        break;
    case MissionOp::End:
        notify(std::string(ui("Host mission ", "Host-Mission ")) + missionOutcomeName(ev.outcome, uiGerman()), true,
               ev.outcome == MissionOutcome::Passed ? 1 : 2);
        break;
    case MissionOp::Invite:
        notify(ui("Mission invite: F4 → \"Fly to host's mission\" (30 s)", "Missions-Einladung: F4 → „Zur Mission des Hosts fliegen“ (30 s)"), true, 0);
        break;
    case MissionOp::InviteReply:
        notify(ev.accepted ? ui("Partner is flying to the mission via SkyCam", "Partner fliegt per SkyCam zur Mission")
                           : ui("Partner stays separate for now", "Partner bleibt vorerst separat"),
               true,
               ev.accepted ? 1 : 0);
        break;
    case MissionOp::GuestConflict:
        notify(ui("Note: guest touched a local solo trigger (host has priority)", "Hinweis: Gast hat lokal einen Solo-Trigger berührt (Host-Vorrang aktiv)"), true, 2);
        break;
    case MissionOp::Objective:
        if (!ev.text.empty()) notify(ui("Objective: ", "Missionsziel: ") + ev.text, true, 0);
        break;
    case MissionOp::SaveCheckpoint:
        notify(ui("Host saved — saving co-op progress …", "Host hat gespeichert — sichere Koop-Fortschritt …"), false, 0);
        break;
    case MissionOp::SaveAck:
        notify(ev.accepted ? ui("Partner saved co-op progress (S8.10)", "Partner hat Koop-Fortschritt gesichert (S8.10)")
                           : ui("Note: guest could not save co-op profile", "Hinweis: Gast konnte Koop-Profil nicht sichern"),
               false, ev.accepted ? 1 : 2);
        break;
    default: break;
    }
    return true;
}

void MissionController::tick(Link& link, const SharedWorld& shared, uint32_t now, bool connected, bool suspended,
                             const SaveProfileFn& saveGuestProfile, const NotifyFn& notify) {
    if (!cfg_.enabled) return;

    sync_.tick(now);
    sync_.setFarMissionEntityCount(shared.farMissionCount());

    if (!suspended && (nextPollAt_ == 0 || timeDiff(now, nextPollAt_) >= 0)) {
        nextPollAt_ = now + 500;  // 2 Hz max (< 0.05 ms, OV-16 compliant)

        const bool cut = readCutscenePlaying();
        const bool hud = readMissionHudVisible();

        if (host_) {
            bool mFlag = false;
            (void)readMissionFlagLockFree(mFlag);
            const Entity me = activeLocalPed();
            HostMissionSample s{};
            s.missionFlag = mFlag;
            s.missionHud = hud;
            s.cutscenePlaying = cut;
            s.missionEntities = shared.info().stats.missions;
            s.hostPos = exists(me) ? posOf(me) : Vec3{};

            const bool prevActive = sync_.active();
            // Snapshot Story Flow digest ONLY on transition edges (never per-frame!).
            if (!prevActive && (mFlag || hud)) s.flowDigest = snapshotFlowDigestOnce();
            sync_.observeHost(s, now);
            if (prevActive != sync_.active()) {
                wasMissionActive_ = sync_.active();
                if (notify) {
                    notify(wasMissionActive_ ? ui("Story mission detected — partner notified", "Story-Mission erkannt — Partner benachrichtigt")
                                             : ui("Story mission ended", "Story-Mission beendet"),
                           true, 1);
                }
            }

            // S8.10: Detect Host auto-save / story save completion via _IS_AUTO_SAVE_PENDING falling edge.
            if (cfg_.saveSync) {
                const bool autoSavePending = readAutoSavePending();
                if (wasAutoSavePending_ && !autoSavePending) {
                    if (sync_.requestSaveCheckpoint(SaveReason::HostSave, snapshotFlowDigestOnce(),
                                                    "Host Auto-Save", now) &&
                        notify) {
                        notify(ui("Host save detected — partner saves co-op profile", "Host-Speicherung erkannt — Partner sichert Koop-Profil"), false, 1);
                    }
                }
                wasAutoSavePending_ = autoSavePending;
            }
        } else {
            // Re-assert Guest solo-mission suppression gently if enabled.
            if (cfg_.suppressGuestMissions) applyGuestSuppression();
            // Detect unexpected local solo mission HUD/cutscene while Host is Idle.
            const bool guestLocalTrigger = hud && !sync_.active();
            sync_.observeGuest(guestLocalTrigger, cut, 0, now);
            if (sync_.takeGuestConflictWarning() && notify) {
                notify(ui("Only the host can start story missions (solo trigger blocked)", "Nur der Host kann Story-Missionen starten (Solo-Trigger blockiert)"), true, 2);
            }
        }
    }

    // S8.10: Guest consumes queued SaveCheckpoint -> persists CoopProfile atomically -> replies SaveAck.
    if (!host_) {
        uint32_t saveSeq = 0;
        SaveReason reason = SaveReason::HostSave;
        std::string label;
        if (sync_.takePendingGuestSave(&saveSeq, &reason, &label)) {
            uint64_t digest = 0;
            const bool ok = saveGuestProfile ? saveGuestProfile(&digest) : false;
            sync_.sendSaveAck(saveSeq, ok, digest);
            if (notify) {
                notify(ok ? ui("Co-op progress saved (story save untouched)", "Koop-Fortschritt gesichert (SP-Spielstand unberührt)")
                          : ui("Could not save co-op profile", "Koop-Profil konnte nicht gesichert werden"),
                       true, ok ? 1 : 2);
            }
        }
    }

    if (connected) {
        for (const auto& ev : sync_.drainOutgoing()) {
            link.post(encodeEvent(ev));
        }
    }
}

MissionController::Info MissionController::info() const {
    Info out{};
    out.config = cfg_;
    out.stats = sync_.stats();
    out.pendingInvite = sync_.pendingInvite();
    out.objective = sync_.objective();
    out.guestFlagBaselineCaptured = guestBaselineCaptured_;
    out.guestFlagBaseline = guestBaselineVal_;
    out.guestFlagApplied = guestSuppressionApplied_;
    out.flowSdkAvailable = flowSdkAvailable();
    return out;
}

}  // namespace luzlink::game
