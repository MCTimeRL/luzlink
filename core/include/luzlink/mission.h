// LuzLink core: S8.2 co-op mission start detection, host authority, guest mission suppression,
// SkyCam flight invite (S9.5), cutscene puppet-release hook (S8.4) and objective forward hook (S8.8).
// Pure C++ core — zero game calls, fully tested offline.
// Wire slot: Ev::MissionState = 28 (reserved in docs/richtlinien.md §2).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

constexpr size_t kMaxMissionTitleBytes = 40;
constexpr size_t kMaxObjectiveTextBytes = 64;

enum class MissionOp : uint8_t {
    Start = 1,
    Heartbeat = 2,
    End = 3,
    Invite = 4,
    InviteReply = 5,
    GuestConflict = 6,
    Objective = 7,       // S8.8 forward hook
    SaveCheckpoint = 8,  // S8.10: Host save / mission-passed checkpoint -> Guest saves CoopProfile atomically
    SaveAck = 9,         // S8.10: Guest acknowledges CoopProfile save with digest
};

enum class SaveReason : uint8_t {
    HostSave = 0,
    MissionPassed = 1,
    Manual = 2,
};

// S8.5: behaviour when a solo or story character switch occurs.
enum class StorySwitchMode : uint8_t {
    Restore = 0,  // let switch run quietly, then restore agreed co-op roles
    Swap = 1,     // initiate cooperative role swap if lead changed
    Block = 2,    // abort unplanned solo switches early via verified STOP_PLAYER_SWITCH (outside story missions!)
};

enum class MissionPhase : uint8_t {
    Idle = 0,
    Starting = 1,
    Active = 2,
    Cutscene = 3,
};

enum class MissionOutcome : uint8_t {
    Passed = 0,
    Failed = 1,
    Aborted = 2,
    Disconnected = 3,
};

constexpr uint8_t kMissionFlagCutscene = 0x01;
constexpr uint8_t kMissionFlagHudActive = 0x02;
constexpr uint8_t kMissionFlagGlobalFlag = 0x04;
constexpr uint8_t kMissionFlagManualTest = 0x08;
constexpr uint8_t kMissionFlagAutoInvite = 0x10;

const char* missionOpName(MissionOp op);
const char* missionPhaseName(MissionPhase ph, bool german = false);
const char* missionOutcomeName(MissionOutcome oc, bool german = false);
const char* saveReasonName(SaveReason r, bool german = false);
const char* storySwitchModeName(StorySwitchMode m, bool german = false);

// Wire event payload on Ev::MissionState = 28.
struct MissionEvent {
    MissionOp op = MissionOp::Start;
    uint32_t missionId = 0;
    MissionPhase phase = MissionPhase::Idle;
    MissionOutcome outcome = MissionOutcome::Passed;
    uint32_t scriptHash = 0;
    uint64_t flowDigest = 0;
    uint32_t elapsedMs = 0;
    uint16_t missionEntityCount = 0;
    uint8_t flags = 0;
    Vec3 pos{};  // originPos (Start), anchorPos (Heartbeat), targetPos (Invite), objectivePos (Objective)

    // Invite / InviteReply
    uint32_t inviteId = 0;
    bool accepted = false;
    uint16_t distanceM = 0;

    // Objective (S8.8 hook)
    uint32_t objectiveSeq = 0;
    float radiusM = 0.f;

    // S8.10 SaveCheckpoint / SaveAck
    uint32_t saveSeq = 0;
    SaveReason saveReason = SaveReason::HostSave;
    uint64_t profileDigest = 0;

    std::string text;  // title (Start/Invite/SaveCheckpoint, <= 40 B) or objective text (Objective, <= 64 B)
};

std::vector<uint8_t> encodeEvent(const MissionEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, MissionEvent& out);

// INI [story] settings for S8.2, S8.3, S8.5, S8.10.
struct MissionConfig {
    bool enabled = true;
    bool suppressGuestMissions = true;
    bool inviteOnStart = true;
    bool releasePuppetCutscene = true;
    bool saveSync = true;            // S8.10 coordinated co-op save checkpoint
    bool farMissionEntities = true;  // S8.3 extended 250 m Host mission entity adoption
    bool wheelGuard = true;          // S8.5 solo character-wheel keyboard+pad guard (on by default in co-op)
    StorySwitchMode switchMode = StorySwitchMode::Block;  // S8.5 block | restore | swap
    bool probe = false;
};

// Host's 2 Hz observation snapshot passed from plugin into core.
struct HostMissionSample {
    bool missionFlag = false;
    bool missionHud = false;
    bool cutscenePlaying = false;
    uint16_t missionEntities = 0;
    uint32_t scriptHash = 0;
    uint64_t flowDigest = 0;
    Vec3 hostPos{};
};

struct PendingMissionInvite {
    bool active = false;
    bool outgoing = false;
    uint32_t inviteId = 0;
    uint32_t missionId = 0;
    Vec3 targetPos{};
    std::string title;
    uint32_t createdAtMs = 0;
};

// S8.8 forward objective state kept cleanly by MissionSync.
struct MissionObjectiveState {
    bool active = false;
    uint32_t seq = 0;
    Vec3 pos{};
    float radiusM = 0.f;
    uint8_t flags = 0;
    std::string text;
};

struct MissionStats {
    MissionPhase phase = MissionPhase::Idle;
    uint32_t activeMissionId = 0;
    uint32_t activeScriptHash = 0;
    uint64_t activeFlowDigest = 0;
    uint32_t elapsedMs = 0;
    uint16_t missionEntityCount = 0;
    bool hostCutscene = false;
    bool localCutscene = false;
    bool puppetReleaseWanted = false;
    bool guestSuppressed = false;
    uint32_t missionsStarted = 0;
    uint32_t missionsEnded = 0;
    uint32_t invitesSent = 0;
    uint32_t invitesReceived = 0;
    uint32_t invitesAccepted = 0;
    uint32_t invitesDeclined = 0;
    uint32_t guestConflicts = 0;
    uint32_t dupesBlocked = 0;
    uint32_t saveCheckpointsSent = 0;
    uint32_t saveCheckpointsRecv = 0;
    uint32_t saveAcksSent = 0;
    uint32_t saveAcksRecv = 0;
    uint64_t lastSavedProfileDigest = 0;
    uint16_t farMissionEntities = 0;
    uint32_t eventsIn = 0;
    uint32_t eventsOut = 0;
    std::string activeTitle;
};

class MissionSync {
public:
    static constexpr uint32_t kStartDebounceMs = 600;
    static constexpr uint32_t kEndDebounceMs = 1500;
    static constexpr uint32_t kHeartbeatEveryMs = 2000;
    static constexpr uint32_t kInviteExpiryMs = 30000;
    static constexpr uint32_t kGuestConflictCooldownMs = 10000;
    static constexpr uint32_t kGuestStaleHeartbeatMs = 15000;
    static constexpr uint32_t kSaveCooldownMs = 1500;
    static constexpr size_t kDedupRingSize = 32;

    explicit MissionSync(bool host = true);

    void reset(bool host, uint32_t now);
    void configure(const MissionConfig& cfg);
    const MissionConfig& config() const { return cfg_; }
    bool isHost() const { return host_; }

    // Host-side live mission detector (called at ~2 Hz from script fiber).
    void observeHost(const HostMissionSample& sample, uint32_t now);
    // Manual F4 / single-PC test triggers (Host only).
    bool startManualMission(const std::string& title, Vec3 pos, uint32_t now);
    bool endManualMission(MissionOutcome outcome, uint32_t now);
    // Host sends or re-sends a 30 s SkyCam flight invitation to Guest.
    bool sendFlightInvite(Vec3 pos, uint32_t now);
    // S8.8 forward hook: Host broadcasts current objective text/marker.
    bool setObjective(Vec3 pos, float radiusM, uint8_t flags, const std::string& text, uint32_t now);
    // S8.10 coordinated save checkpoint: Host notifies Guest to persist its CoopProfile atomically.
    bool requestSaveCheckpoint(SaveReason reason, uint64_t flowDigest, const std::string& label, uint32_t now);
    // S8.10 Guest consumes pending save checkpoint, persists CoopProfile, then replies via sendSaveAck().
    bool takePendingGuestSave(uint32_t* outSaveSeq, SaveReason* outReason = nullptr, std::string* outLabel = nullptr);
    bool sendSaveAck(uint32_t saveSeq, bool accepted, uint64_t profileDigest);
    // S8.3 diagnostic counter updated by SharedWorld for mission entities > 150 m.
    void setFarMissionEntityCount(uint16_t count) { farMissionEntities_ = count; }

    // Guest-side observation (strict Host priority: detects conflicting local solo triggers without overwriting Host).
    void observeGuest(bool localMissionActive, bool localCutscene, uint32_t scriptHash, uint32_t now);
    // Guest accepts or declines an incoming 30 s flight invitation.
    bool replyInvite(bool accept, uint16_t distanceM, uint32_t now, Vec3* outTargetPos = nullptr);

    // Wire event intake & periodic maintenance.
    bool onEvent(const MissionEvent& ev, uint32_t now);
    void tick(uint32_t now);

    // Drains outgoing Ev::MissionState events & optional guest warning flag.
    std::vector<MissionEvent> drainOutgoing();
    bool takeGuestConflictWarning();

    bool active() const { return phase_ != MissionPhase::Idle; }
    MissionPhase phase() const { return phase_; }
    bool shouldReleasePuppet() const;
    const PendingMissionInvite& pendingInvite() const { return invite_; }
    const MissionObjectiveState& objective() const { return objective_; }
    Vec3 missionAnchor() const { return anchorPos_; }
    MissionStats stats() const;

private:
    bool rememberDedup(uint32_t tag);
    void queueOutgoing(const MissionEvent& ev);
    void beginHostMission(const HostMissionSample& s, bool manual, const std::string& title, uint32_t now);
    void finishHostMission(MissionOutcome outcome, uint64_t flowDigest, uint32_t now);

    bool host_ = true;
    MissionConfig cfg_{};
    MissionPhase phase_ = MissionPhase::Idle;
    uint32_t missionSeq_ = 1;
    uint32_t inviteSeq_ = 1;
    uint32_t objectiveSeq_ = 1;
    uint32_t saveSeq_ = 1;
    uint32_t lastSaveSentAt_ = 0;
    bool haveSaveSentAt_ = false;
    bool pendingGuestSave_ = false;
    uint32_t pendingGuestSaveSeq_ = 0;
    SaveReason pendingGuestSaveReason_ = SaveReason::HostSave;
    std::string pendingGuestSaveLabel_;
    uint16_t farMissionEntities_ = 0;

    uint32_t activeMissionId_ = 0;
    uint32_t activeScriptHash_ = 0;
    uint64_t activeFlowDigest_ = 0;
    uint32_t missionStartedAt_ = 0;
    uint32_t lastHeartbeatAt_ = 0;
    uint32_t lastHostRxAt_ = 0;
    uint16_t missionEntities_ = 0;
    Vec3 anchorPos_{};
    std::string activeTitle_;
    bool manualMission_ = false;
    bool hostCutscene_ = false;
    bool localCutscene_ = false;

    // Host start/end hysteresis state.
    bool rawActiveCandidate_ = false;
    uint32_t rawActiveSince_ = 0;
    bool rawClearCandidate_ = false;
    uint32_t rawClearSince_ = 0;

    // Guest conflict rate-limiting.
    uint32_t lastGuestConflictAt_ = 0;
    bool haveGuestConflictAt_ = false;
    bool guestConflictWarning_ = false;

    PendingMissionInvite invite_{};
    MissionObjectiveState objective_{};

    std::array<uint32_t, kDedupRingSize> dedupRing_{};
    size_t dedupHead_ = 0;
    size_t dedupCount_ = 0;

    std::vector<MissionEvent> outbox_;
    MissionStats stats_{};
};

}  // namespace luzlink
