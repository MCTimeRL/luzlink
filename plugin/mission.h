// LuzLink plugin: S8.2 co-op mission start controller (script fiber only, < 0.05 ms @ 2 Hz).
// Uses offline-verified GTA VI 1.0.2.1 natives (docs/research/mission.md):
//   - Lock-free SEH read of [gameBase + 0x98F84A8] (SET_MISSION_FLAG global)
//   - MISC::SET_MISSION_FLAG (0xA57D0A7C46C570F5) for Guest solo-mission suppression + guaranteed baseline restore
//   - ANIMSCENE::_IS_CUTSCENE_PLAYING (0x5729033625EDA6F2)
//   - HUD::_UI_IS_MISSION_HUD_ITEM_VISIBLE (0x2500C6A2BC6DF401)
//   - Optional edge-only LuzHook::flowRun via GetProcAddress for 64-bit Story Flow digest
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/mission.h"
#include "shared.h"

namespace luzlink::game {

class MissionController {
public:
    using NotifyFn = std::function<void(const std::string& text, bool popup, int tone)>;
    using FlyFn = std::function<bool()>;
    using SaveProfileFn = std::function<bool(uint64_t* outDigest)>;

    struct Info {
        MissionConfig config;
        MissionStats stats;
        PendingMissionInvite pendingInvite;
        MissionObjectiveState objective;
        bool guestFlagBaselineCaptured = false;
        bool guestFlagBaseline = false;
        bool guestFlagApplied = false;
        bool flowSdkAvailable = false;
    };

    void load(const std::wstring& iniPath);
    void onConnected(bool host, uint32_t now);
    void onLeave(uint32_t now);
    void reset(bool host, uint32_t now);

    const MissionConfig& config() const { return cfg_; }
    void setEnabled(bool on, const std::wstring& iniPath);
    void setSuppressGuest(bool on, const std::wstring& iniPath);
    void setInviteOnStart(bool on, const std::wstring& iniPath);
    void setCutsceneRelease(bool on, const std::wstring& iniPath);
    void setSaveSync(bool on, const std::wstring& iniPath);
    void setFarMissionEntities(bool on, const std::wstring& iniPath);
    void setWheelGuard(bool on, const std::wstring& iniPath);
    void setSwitchMode(StorySwitchMode mode, const std::wstring& iniPath);

    // F4 Session actions.
    bool sendFlightInvite(uint32_t now, const NotifyFn& notify = {});
    bool acceptFlightInvite(uint32_t now, const FlyFn& flyToPartner, const NotifyFn& notify = {});
    bool declineFlightInvite(uint32_t now, const NotifyFn& notify = {});
    bool toggleManualTestMission(uint32_t now, const NotifyFn& notify = {});
    bool saveCoopProgress(uint32_t now, const SaveProfileFn& saveProfile, const NotifyFn& notify = {});

    bool onEvent(const MissionEvent& ev, uint32_t now, const NotifyFn& notify = {});
    void tick(Link& link, const SharedWorld& shared, uint32_t now, bool connected, bool suspended,
              const SaveProfileFn& saveGuestProfile = {}, const NotifyFn& notify = {});

    // S8.4 hook: true while Host or local cutscene runs and cutscene_release=1 so Puppet yields control cleanly.
    bool shouldReleasePuppet() const { return sync_.shouldReleasePuppet(); }
    bool active() const { return sync_.active(); }
    Info info() const;

private:
    static bool readMissionFlagLockFree(bool& outVal);
    static bool readMissionHudVisible();
    static bool readCutscenePlaying();
    static bool readAutoSavePending();
    static uint64_t snapshotFlowDigestOnce();
    static bool flowSdkAvailable();

    void applyGuestSuppression();
    void restoreGuestSuppression();

    std::wstring iniPath_;
    MissionConfig cfg_{};
    MissionSync sync_{true};
    bool host_ = true;
    bool sessionActive_ = false;
    bool wasMissionActive_ = false;

    // Guest baseline for [gameBase + 0x98F84A8] (SET_MISSION_FLAG) -> guaranteed restore on leave/reset/reload.
    bool guestBaselineCaptured_ = false;
    bool guestBaselineVal_ = false;
    bool guestSuppressionApplied_ = false;

    uint32_t nextPollAt_ = 0;
    bool wasAutoSavePending_ = false;
};

}  // namespace luzlink::game
