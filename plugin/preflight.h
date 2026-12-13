// LuzLink plugin: pre-connect save reminder, Jason/Lucia story-switch readiness check, 1-click backup/quicksave,
// and two-tier experimental co-op unlock. Script fiber only (zero natives on UI/network threads).
#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "luzlink/preflight.h"

namespace luzlink::game {

class PreflightManager {
public:
    using NotifyFn = std::function<void(const std::string& en, const std::string& de, int tone)>;

    void load(const std::wstring& homeDir, const std::wstring& iniPath);
    // Hot-reload safety: restores the expert RAM switch flag byte if it was temporarily modified.
    void shutdown();

    // Polls _IS_OTHER_PROTAGONIST_AVAILABLE (~1 Hz) and tracks any in-flight _QUEUE_SAVEGAME_OPERATION(0).
    void tick(uint32_t now, const NotifyFn& notify);

    bool requestConnect(PendingConnectKind kind, std::string target, PendingConnect& outImmediate);
    bool confirmAndProceed(PendingConnect& outPending);
    void cancelGate();

    void setWarnBeforeFirstConnect(bool on, const std::wstring& iniPath);
    void setExperimentalUnlock(bool on, const std::wstring& iniPath, const NotifyFn& notify);
    void setExperimentalRamSwitch(bool on, const std::wstring& iniPath, const NotifyFn& notify);

    bool triggerSaveBackup(const char* tag, const NotifyFn& notify);
    bool triggerInGameQuickSave(uint32_t now, const NotifyFn& notify);

    bool gateOpen() const { return gate_.gateOpen(); }
    bool forceSpawnedPuppet() const { return gate_.forceSpawnedPuppet(); }
    uint8_t localCoopFlags() const { return gate_.localCoopFlags(); }
    PreflightSnapshot snapshot() const { return gate_.snapshot(); }

private:
    bool applyRamSwitchFlag(bool enable);
    std::string findLatestBackupStamp() const;

    PreflightGate gate_;
    std::wstring homeDir_;
    std::wstring iniPath_;
    uint32_t nextSwitchPollAt_ = 0;
    uint32_t nextSavePollAt_ = 0;
    uint32_t saveQueuedAt_ = 0;
    bool ramFlagApplied_ = false;
    uint8_t origRamByte_ = 0;
    bool loggedSwitchState_ = false;
    bool lastNaturalUnlocked_ = false;
};

}  // namespace luzlink::game
