// LuzLink core: pre-connect save reminder, Jason/Lucia story-switch readiness gate & two-tier experimental unlock.
// Pure C++20 — zero game headers, deterministic unit tests in tests/preflight.inc.
#pragma once

#include <cstdint>
#include <string>

namespace luzlink {

// Optional trailing flag byte on Ev::Profile (100% backward-compatible with older 0.14.0 peers & fakepeer).
constexpr uint8_t kCoopFlagPresent = 1u << 0;
constexpr uint8_t kCoopFlagSwitchUnlocked = 1u << 1;
constexpr uint8_t kCoopFlagExperimentalUnlock = 1u << 2;
constexpr uint8_t kCoopFlagRamSwitchFlag = 1u << 3;
constexpr uint8_t kCoopFlagValidMask =
    kCoopFlagPresent | kCoopFlagSwitchUnlocked | kCoopFlagExperimentalUnlock | kCoopFlagRamSwitchFlag;

enum class PendingConnectKind : uint8_t {
    None = 0,
    Host = 1,
    Join = 2,
    DiscordPrepareInvite = 3,
};

struct PendingConnect {
    PendingConnectKind kind = PendingConnectKind::None;
    std::string target;  // invite code / address for Join
};

enum class SwitchUnlockState : uint8_t {
    Unknown = 0,              // not yet queried / outside world
    Locked = 1,               // Jason <-> Lucia story switch not yet unlocked
    Unlocked = 2,             // naturally unlocked in story save
    ExperimentalBypass = 3,   // story switch locked, safe T32 co-op bypass active
    ExperimentalRamFlag = 4,  // story switch locked, expert temporary RAM switch flag active
};

enum class SaveOpState : uint8_t {
    Idle = 0,
    Queued = 1,
    Done = 2,
    Unavailable = 3,
};

struct PreflightConfig {
    bool warnBeforeFirstConnect = true;  // [session] preflight_warn=1
    bool experimentalUnlock = false;     // [session] experimental_unlock=0 (safe T32 co-op bypass)
    bool experimentalRamSwitch = false;  // [session] experimental_ram_switch=0 (expert RAM flag [0xA94B7A8]+0x13C)
};

struct PreflightSnapshot {
    PreflightConfig config{};
    bool gateOpen = false;
    bool sessionConfirmed = false;
    bool switchChecked = false;
    bool switchNaturallyUnlocked = false;
    SwitchUnlockState switchState = SwitchUnlockState::Unknown;
    bool canProceed = false;
    bool forceSpawnedPuppet = false;  // true when bypassing locked story switch -> never touch locked story PERSCHAR
    bool backupDoneThisSession = false;
    std::string lastBackupStamp;
    SaveOpState saveOpState = SaveOpState::Idle;
    PendingConnectKind pendingKind = PendingConnectKind::None;
    std::string pendingTarget;
    uint8_t localCoopFlags = 0;
};

const char* switchUnlockStateName(SwitchUnlockState s, bool german = false);
std::string formatCoopFlagsShort(uint8_t flags, bool german = false);

class PreflightGate {
public:
    void configure(const PreflightConfig& cfg);
    const PreflightConfig& config() const { return cfg_; }

    // Resets per-game-session confirmation (called once on plugin load).
    void resetSession();

    // Updates live story-switch availability from PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE (before any RAM override).
    void observeProtagonistSwitch(bool checked, bool naturallyUnlocked);

    // Evaluates whether a connect action may run right away or must pause at the pre-connect safety checklist.
    // Returns true and fills outImmediate when ready; returns false and opens the checklist when user confirmation
    // or experimental unlock is required.
    bool requestConnect(PendingConnectKind kind, std::string target, PendingConnect& outImmediate);

    // User confirmed the pre-connect save reminder & readiness checklist.
    // Returns true and outputs the deferred connect action if canProceed() is true.
    bool confirmAndProceed(PendingConnect& outPending);

    // Cancels the open pre-connect checklist without connecting.
    void cancelGate();

    // Enables safe experimental co-op bypass (and optionally expert RAM switch flag).
    // Returns true if a mandatory save backup hasn't been made yet this session and should run now.
    bool setExperimentalUnlock(bool bypassOn, bool ramFlagOn);

    void noteBackupResult(bool ok, std::string stamp);
    void noteSaveOpState(SaveOpState st);

    bool gateOpen() const { return gateOpen_; }
    bool sessionConfirmed() const { return sessionConfirmed_; }
    bool canProceed() const;
    bool forceSpawnedPuppet() const;
    SwitchUnlockState switchState() const;
    uint8_t localCoopFlags() const;
    PreflightSnapshot snapshot() const;

private:
    PreflightConfig cfg_{};
    bool gateOpen_ = false;
    bool sessionConfirmed_ = false;
    bool switchChecked_ = false;
    bool switchNaturallyUnlocked_ = false;
    bool backupDoneThisSession_ = false;
    std::string lastBackupStamp_;
    SaveOpState saveOpState_ = SaveOpState::Idle;
    PendingConnect pending_{};
};

}  // namespace luzlink
