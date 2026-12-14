// LuzLink plugin: S8.1* (H10 autosave guard, F9 save staging, S1.3 story digest),
// S8.4* (cutscene puppet release + 500 ms quiet window & F11 companion hints),
// S8.7 (fwAnimScene lockstep, curtain fade fallback & mutual/host skip),
// S8.8 (up to 4 yellow mission blips, objective banner, SkyCam fly-to-objective & checkpoint resets),
// S8.9 (solo-mission auto-spectator camera & instant free-roam toggle).
//
// Script-fiber only (< 0.15 ms @ 2 Hz polling, 0 B/s stream when idle).
// All natives offline-verified null-safe in docs/research/story-coop.md.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/story.h"
#include "luzlink/storycoop.h"
#include "shared.h"

namespace luzlink::game {

class StoryCoopController {
public:
    using NotifyFn = std::function<void(const std::string& en, const std::string& de, int tone)>;
    using FlyToFn = std::function<bool(Vec3 target)>;

    struct Info {
        StoryCoopConfig config;
        StoryCoopStats stats;
        bool curtainActive = false;
        bool spectatorCamCreated = false;
        uint32_t lockedFileCount = 0;
        std::string guardBackupName;
        bool coopSaveActivated = false;
        std::string activatedSlotName;
    };

    void load(const std::wstring& dataDir, const std::wstring& iniPath);
    void onConnected(bool host, uint32_t now);
    void onLeave(uint32_t now);
    void reset(bool host, uint32_t now);

    const StoryCoopConfig& config() const { return cfg_; }
    void setAutosaveLock(bool on, const std::wstring& iniPath);
    void setSaveStaging(bool on, const std::wstring& iniPath);
    void setCompanionHints(bool on, const std::wstring& iniPath);
    void setCutsceneSync(bool on, const std::wstring& iniPath);
    void setCutsceneSkipMutual(bool on, const std::wstring& iniPath);
    void setMissionObjectives(bool on, const std::wstring& iniPath);
    void setSoloAutoSpectate(bool on, const std::wstring& iniPath);

    // F4 Session actions.
    bool stageHostSave(const StoryBytes* guestSlot, uint32_t now, const NotifyFn& notify = {});
    bool activateStagedHostSave(const StoryBytes* guestSlot, uint32_t now, const NotifyFn& notify = {});
    bool restoreSaveGuardAction(uint32_t now, const NotifyFn& notify = {});
    bool requestSkipCutscene(uint32_t now, const NotifyFn& notify = {});
    bool toggleManualCutscene(uint32_t now, const NotifyFn& notify = {});
    bool markObjectiveHere(uint32_t now, const NotifyFn& notify = {});
    bool triggerCheckpointHere(uint32_t now, const NotifyFn& notify = {});
    bool flyToPrimaryObjective(const FlyToFn& flyTo, const NotifyFn& notify = {});
    bool toggleSoloMission(uint32_t now, const NotifyFn& notify = {});
    bool toggleSpectator(uint32_t now, const NotifyFn& notify = {});

    // Wire intake.
    bool onCutsceneEvent(const CutsceneEvent& ev, uint32_t now);
    bool onStoryCoopEvent(const StoryCoopEvent& ev, uint32_t now);
    bool onStreamFrame(const StorySyncState& s, uint32_t now);

    struct BlipExcludeContext {
        int32_t partnerBlip = 0;
        int32_t partnerMarkerBlip = 0;
        bool haveLocalWp = false;
        Vec3 localWpPos{};
    };

    // Main script-fiber tick.
    void tick(Link& link, const SharedWorld& shared, uint32_t now, bool connected, bool missionActive,
              bool suspended, const FlyToFn& flyTo, const NotifyFn& notify = {},
              const BlipExcludeContext& blipEx = {});

    // S8.4* puppet release check (cutscene active OR 500 ms quiet window).
    bool shouldReleasePuppet(uint32_t now) const { return sync_.shouldReleasePuppet(now); }
    bool isSpectating() const { return sync_.isSpectating(); }
    bool isCurtainActive() const { return curtainActive_; }
    Info info(uint32_t now) const;

    // Shared deterministic S8.1*/S8.2/S3.9 story-flow digest (ASLR/heap-pointer-free).
    static uint64_t snapshotFlowDigestOnce();

private:
    // H10 crash-safe read-only save guard.
    void recoverStaleSaveGuard();
    void engageSaveGuard();
    void releaseSaveGuard();
    void writeGuardFile() const;
    static std::wstring querySavesPath();
    static bool triggerSavesBackup(const char* reason);
    static std::string queryNewestBackupForReason(const char* reason);

    // S8.7 curtain & native cutscene helpers.
    void startCurtain();
    void stopCurtain();
    void tryStartNativeCutscene(uint32_t sceneHash, uint32_t playbackListHash, uint32_t now);

    // S8.8 objective & mirrored world blip lifecycle (with alignas(16) REMOVE_BLIP & INI leak guard).
    void syncObjectiveBlips();
    void removeAllObjectiveBlips();
    void rememberObjectiveBlips() const;
    void forgetStaleObjectiveBlips();
    void syncMirroredWorldBlips();
    void removeAllMirroredWorldBlips();
    void rememberMirroredWorldBlips() const;
    void forgetStaleMirroredWorldBlips();

    struct MirroredWorldBlip {
        uint32_t sourceHandle = 0;
        int32_t localHandle = 0;
        Vec3 pos{};
        uint32_t spriteHash = 0;
        uint32_t styleHash = 0;
        uint32_t colorHash = 0;
        uint32_t labelKeyHash = 0;
    };

    // S8.9 spectator camera lifecycle.
    void updateSpectatorCamera(uint32_t now);
    void destroySpectatorCamera();

    std::wstring dataDir_;
    std::wstring iniPath_;
    std::wstring guardFilePath_;
    std::wstring stagedFilePath_;
    std::wstring activeSaveSentinelPath_;
    bool coopSaveActivated_ = false;
    std::string activatedSlotName_;
    std::string activatedBackupName_;
    StoryCoopConfig cfg_{};
    StoryCoopSync sync_{true};
    bool host_ = true;
    bool sessionActive_ = false;
    uint32_t nextPollAt_ = 0;

    // H10 guard state
    SaveGuardRecord guardRec_{};
    bool hasBackup_ = false;

    // S8.7 curtain fade state
    bool curtainActive_ = false;

    // S8.8 mission objective blips (up to 4), mirrored world/map blips (up to 32) & Host checkpoint auto-detection
    std::array<int, kMaxMissionBlips> objBlips_{};
    std::vector<MirroredWorldBlip> mirroredBlips_;
    bool havePrevHostPos_ = false;
    Vec3 prevHostPos_{};
    uint32_t prevHostPosAtMs_ = 0;
    bool manualObjectivesActive_ = false;

    // S8.9 solo-mission baseline tracking (avoids false auto-spectate when 2nd lead was already parked)
    bool prevMissionActive_ = false;
    bool secWasPresentBeforeMission_ = false;
    bool otherProtagAvailBeforeMission_ = false;
    bool lastSecPresent_ = false;
    bool lastOtherProtagAvail_ = false;

    // S8.9 spectator camera handle & smoothing state
    int specCam_ = -1;
    bool specPedHeld_ = false;
    bool specSmoothedInit_ = false;
    Vec3 specSmoothedPos_{};
    Vec3 specSmoothedRot_{};
    float specSmoothedFov_ = 55.f;
    uint32_t specLastTickMs_ = 0;
};

}  // namespace luzlink::game
