#include "luzlink/preflight.h"

namespace luzlink {

const char* switchUnlockStateName(SwitchUnlockState s, bool german) {
    switch (s) {
    case SwitchUnlockState::Unknown: return german ? "Unbekannt" : "Unknown";
    case SwitchUnlockState::Locked: return german ? "Noch gesperrt" : "Locked";
    case SwitchUnlockState::Unlocked: return german ? "Freigeschaltet" : "Unlocked";
    case SwitchUnlockState::ExperimentalBypass: return german ? "Experimenteller Bypass" : "Experimental bypass";
    case SwitchUnlockState::ExperimentalRamFlag: return german ? "Experten-RAM-Flag" : "Expert RAM flag";
    default: return "?";
    }
}

std::string formatCoopFlagsShort(uint8_t flags, bool german) {
    if ((flags & kCoopFlagPresent) == 0) return german ? "Unbekannt" : "Unknown";
    if (flags & kCoopFlagSwitchUnlocked) return german ? "Story-Wechsel frei" : "Story switch unlocked";
    if (flags & kCoopFlagRamSwitchFlag) return german ? "Experimentell (RAM-Flag)" : "Experimental (RAM flag)";
    if (flags & kCoopFlagExperimentalUnlock) return german ? "Experimenteller Unlock" : "Experimental unlock";
    return german ? "Story-Wechsel gesperrt" : "Story switch locked";
}

void PreflightGate::configure(const PreflightConfig& cfg) {
    cfg_ = cfg;
    if (cfg_.experimentalRamSwitch) cfg_.experimentalUnlock = true;
}

void PreflightGate::resetSession() {
    gateOpen_ = false;
    sessionConfirmed_ = false;
    backupDoneThisSession_ = false;
    lastBackupStamp_.clear();
    saveOpState_ = SaveOpState::Idle;
    pending_ = {};
}

void PreflightGate::observeProtagonistSwitch(bool checked, bool naturallyUnlocked) {
    switchChecked_ = checked;
    switchNaturallyUnlocked_ = checked && naturallyUnlocked;
}

SwitchUnlockState PreflightGate::switchState() const {
    if (!switchChecked_) return SwitchUnlockState::Unknown;
    if (switchNaturallyUnlocked_) return SwitchUnlockState::Unlocked;
    if (cfg_.experimentalRamSwitch) return SwitchUnlockState::ExperimentalRamFlag;
    if (cfg_.experimentalUnlock) return SwitchUnlockState::ExperimentalBypass;
    return SwitchUnlockState::Locked;
}

bool PreflightGate::canProceed() const {
    if (!switchChecked_) return true;
    return switchNaturallyUnlocked_ || cfg_.experimentalUnlock || cfg_.experimentalRamSwitch;
}

bool PreflightGate::forceSpawnedPuppet() const {
    return switchChecked_ && !switchNaturallyUnlocked_ && (cfg_.experimentalUnlock || cfg_.experimentalRamSwitch);
}

uint8_t PreflightGate::localCoopFlags() const {
    if (!switchChecked_) return 0;
    uint8_t f = kCoopFlagPresent;
    if (switchNaturallyUnlocked_) f |= kCoopFlagSwitchUnlocked;
    if (cfg_.experimentalUnlock) f |= kCoopFlagExperimentalUnlock;
    if (cfg_.experimentalRamSwitch) f |= kCoopFlagRamSwitchFlag;
    return f;
}

bool PreflightGate::requestConnect(PendingConnectKind kind, std::string target, PendingConnect& outImmediate) {
    outImmediate = {};
    if (kind == PendingConnectKind::None) return false;

    const bool blockedBySwitch = !canProceed();
    const bool needFirstSessionPrompt = cfg_.warnBeforeFirstConnect && !sessionConfirmed_;
    if (!blockedBySwitch && !needFirstSessionPrompt) {
        outImmediate = {kind, std::move(target)};
        return true;
    }

    pending_ = {kind, std::move(target)};
    gateOpen_ = true;
    return false;
}

bool PreflightGate::confirmAndProceed(PendingConnect& outPending) {
    outPending = {};
    if (!canProceed()) return false;
    sessionConfirmed_ = true;
    gateOpen_ = false;
    outPending = std::move(pending_);
    pending_ = {};
    return outPending.kind != PendingConnectKind::None;
}

void PreflightGate::cancelGate() {
    gateOpen_ = false;
    pending_ = {};
}

bool PreflightGate::setExperimentalUnlock(bool bypassOn, bool ramFlagOn) {
    cfg_.experimentalUnlock = bypassOn || ramFlagOn;
    cfg_.experimentalRamSwitch = ramFlagOn;
    return (cfg_.experimentalUnlock || cfg_.experimentalRamSwitch) && !backupDoneThisSession_;
}

void PreflightGate::noteBackupResult(bool ok, std::string stamp) {
    if (ok) {
        backupDoneThisSession_ = true;
        lastBackupStamp_ = std::move(stamp);
    }
}

void PreflightGate::noteSaveOpState(SaveOpState st) {
    saveOpState_ = st;
}

PreflightSnapshot PreflightGate::snapshot() const {
    PreflightSnapshot s;
    s.config = cfg_;
    s.gateOpen = gateOpen_;
    s.sessionConfirmed = sessionConfirmed_;
    s.switchChecked = switchChecked_;
    s.switchNaturallyUnlocked = switchNaturallyUnlocked_;
    s.switchState = switchState();
    s.canProceed = canProceed();
    s.forceSpawnedPuppet = forceSpawnedPuppet();
    s.backupDoneThisSession = backupDoneThisSession_;
    s.lastBackupStamp = lastBackupStamp_;
    s.saveOpState = saveOpState_;
    s.pendingKind = pending_.kind;
    s.pendingTarget = pending_.target;
    s.localCoopFlags = localCoopFlags();
    return s;
}

}  // namespace luzlink
