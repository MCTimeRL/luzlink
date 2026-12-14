// LuzLink core: S8.1* (H10 autosave guard, F9 save staging, S1.3 story digest),
// S8.4* (cutscene puppet release with 500 ms quiet window & F11 companion hints),
// S8.7 (fwAnimScene cutscene lockstep, curtain fallback & mutual/host skip),
// S8.8 (up to 4 mission objective blips, objective banner, SkyCam fly-to-objective & checkpoint resets),
// S8.9 (solo-mission auto-spectator camera & instant free-roam toggle).
//
// Pure C++ core — zero game calls, fully tested offline.
// Wire slots (docs/richtlinien.md §2):
//   - Msg::StorySync = 16 (StateKey 11, Channel::Self)
//   - Ev::Cutscene = 30, sub-opcodes 1..5 (disjoint from S8.5 sub-type 0x85)
//   - Ev::MissionState = 28, sub-opcodes 20..26 (disjoint from S8.2 MissionOp 1..7)
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"
#include "luzlink/wire.h"

namespace luzlink {

constexpr uint32_t kStorySyncStateKey = 11;
constexpr size_t kMaxMissionBlips = 4;
constexpr size_t kMaxWorldBlips = 32;
constexpr size_t kMaxStoryLabelBytes = 48;
constexpr size_t kMaxStoryObjectiveBytes = 80;
constexpr size_t kMaxCompanionHintBytes = 64;

// ---- Msg::StorySync = 16 (unreliable real-time stream, StateKey 11) ---------------------------------------------

constexpr uint8_t kStorySyncCutscene = 0x01;       // S8.7 sceneHash + cutsceneTimeMs
constexpr uint8_t kStorySyncSpectateCam = 0x02;    // S8.9 camPos + camRotRad + camFov
constexpr uint8_t kStorySyncCompanionHint = 0x04;  // S8.4* live secondary-lead position + task kind
constexpr uint8_t kStorySyncObjectivePos = 0x08;   // S8.8 live primary objective position

enum class CompanionTaskKind : uint8_t {
    None = 0,
    Follow = 1,
    MoveTo = 2,
    EnterVehicle = 3,
    Combat = 4,
    ScriptedScene = 5,
};

struct StorySyncState {
    uint32_t timeMs = 0;
    uint8_t flags = 0;
    // kStorySyncCutscene
    uint32_t sceneHash = 0;
    uint32_t cutsceneTimeMs = 0;
    // kStorySyncSpectateCam
    Vec3 camPos{};
    Vec3 camRotRad{};  // GTA VI CAM rotation in radians (order 2)
    float camFov = 55.f;
    // kStorySyncCompanionHint
    Vec3 companionPos{};
    CompanionTaskKind companionKind = CompanionTaskKind::None;
    // kStorySyncObjectivePos
    Vec3 primaryObjPos{};
};

void encode(const StorySyncState& s, Writer& w);
bool decode(Reader& r, StorySyncState& out);

// ---- Ev::Cutscene = 30, S8.7 sub-opcodes 1..5 (S8.5 owns 0x85) --------------------------------------------------

enum class CutsceneOp : uint8_t {
    Start = 1,
    End = 2,
    SkipVote = 3,
    SkipCommit = 4,
    GuestStatus = 5,
};

constexpr uint8_t kCutFlagSkipped = 0x01;
constexpr uint8_t kCutFlagNativeLoaded = 0x02;
constexpr uint8_t kCutFlagFallbackCurtain = 0x04;
constexpr uint8_t kCutFlagWantSkip = 0x08;
constexpr uint8_t kCutFlagManualTest = 0x10;

struct CutsceneEvent {
    CutsceneOp op = CutsceneOp::Start;
    uint32_t sceneId = 0;
    uint32_t sceneHash = 0;
    uint32_t playbackListHash = 0;
    uint32_t timeMs = 0;
    Vec3 origin{};
    float yawDeg = 0.f;
    uint8_t flags = 0;
    std::string label;  // <= 48 B UTF-8
};

std::vector<uint8_t> encodeEvent(const CutsceneEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, CutsceneEvent& out);
const char* cutsceneOpName(CutsceneOp op);

// ---- Ev::MissionState = 28, S8.1*/S8.4*/S8.8/S8.9 sub-opcodes 20..26 (S8.2 owns 1..7) ---------------------------

enum class StoryCoopOp : uint8_t {
    ObjectivesSync = 20,   // S8.8: up to 4 yellow mission blips + objective text
    CheckpointReset = 21,  // S8.8: checkpoint / mission-failed recovery coord
    SoloMissionState = 22, // S8.9: solo-only mission state + auto-spectate flag
    CompanionHint = 23,    // S8.4*: secondary lead mission task hint (F11)
    StoryDigest = 24,      // S8.1*/S1.3*: story flow digest + H10/F9 protection flags
    SaveStageStatus = 25,  // S8.1*: guest staged/restored status acknowledgement
    SpectatorMode = 26,    // S8.9: guest reports Spectator vs FreeRoam mode
    WorldBlipsSync = 27,   // 0.18.0: Host -> Guest active mission/world/shop/activity map blips (<= 32)
};

enum class CheckpointReason : uint8_t {
    Checkpoint = 0,
    Failed = 1,
    Retry = 2,
};

enum class SaveStageState : uint8_t {
    None = 0,
    Staged = 1,
    Restored = 2,
    Error = 3,
};

constexpr uint8_t kObjBlipFlagPrimary = 0x01;
constexpr uint8_t kObjBlipFlagRoute = 0x02;
constexpr uint8_t kObjBlipFlagEnemy = 0x04;

constexpr uint8_t kDigestAutosaveLocked = 0x01;
constexpr uint8_t kDigestStagedReady = 0x02;
constexpr uint8_t kDigestLiveLoadCapable = 0x04;
constexpr uint8_t kDigestHasBackup = 0x08;

struct MissionObjectiveBlip {
    Vec3 pos{};
    float radiusM = 0.f;
    uint32_t colorHash = 0x0490DEB3u;   // COLOR_OBJECTIVE (yellow)
    uint32_t styleHash = 0x1857A152u;   // blip_style_objective
    uint8_t flags = 0;
};

struct WorldBlipEntry {
    uint32_t sourceHandle = 0;
    Vec3 pos{};
    uint32_t spriteHash = 0;
    uint32_t styleHash = 0x1857A152u;
    uint32_t colorHash = 0;
    uint32_t labelKeyHash = 0;
    uint8_t kind = 0;  // 0 = world/activity/shop, 1 = mission objective
    bool operator==(const WorldBlipEntry& o) const {
        return sourceHandle == o.sourceHandle && pos.x == o.pos.x && pos.y == o.pos.y && pos.z == o.pos.z &&
               spriteHash == o.spriteHash && styleHash == o.styleHash && colorHash == o.colorHash &&
               labelKeyHash == o.labelKeyHash && kind == o.kind;
    }
};

struct StoryCoopEvent {
    StoryCoopOp op = StoryCoopOp::ObjectivesSync;
    uint32_t seq = 0;
    // ObjectivesSync (20)
    std::vector<MissionObjectiveBlip> blips;  // 0..4
    // WorldBlipsSync (27)
    std::vector<WorldBlipEntry> worldBlips;   // 0..32
    // CheckpointReset (21)
    Vec3 pos{};
    float headingRad = 0.f;
    CheckpointReason checkpointReason = CheckpointReason::Checkpoint;
    // SoloMissionState (22) & SpectatorMode (26) & CompanionHint (23)
    bool active = false;
    bool flagBool = false;  // autoSpectate (22)
    uint32_t paramU32 = 0;  // missionId (22), targetNetId (23), slotBytes (24)
    CompanionTaskKind companionKind = CompanionTaskKind::None;
    // StoryDigest (24) & SaveStageStatus (25)
    uint64_t flowDigest = 0;
    uint64_t slotHashPrefix = 0;
    uint8_t digestFlags = 0;
    SaveStageState stageState = SaveStageState::None;
    // Text payload (objective <= 80 B, companion <= 64 B, checkpoint/solo/stage <= 48/64 B)
    std::string text;
};

std::vector<uint8_t> encodeEvent(const StoryCoopEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, StoryCoopEvent& out);
const char* storyCoopOpName(StoryCoopOp op);
const char* companionTaskName(CompanionTaskKind k, bool german = false);
const char* checkpointReasonName(CheckpointReason r, bool german = false);
const char* saveStageStateName(SaveStageState s, bool german = false);

// ---- Pure-core crash-safe H10 save-guard sentinel (story-save-guard.ini) ----------------------------------------

struct SaveGuardRecord {
    bool active = false;
    uint32_t pid = 0;
    std::string backupName;
    std::string stagedPath;
    uint64_t stagedHashPrefix = 0;
    std::vector<std::string> lockedFiles;  // UTF-8 relative/full paths marked READONLY
};

std::string serializeSaveGuardIni(const SaveGuardRecord& rec);
bool parseSaveGuardIni(const std::string& text, SaveGuardRecord& out);

// ---- Pure-core S8.1*/S8.8/S8.9 deterministic helpers (unit-tested in coretest) ----------------------------------
// Parses LuzHook flowRun("active ...") / flowRun("finished ...") output, ignoring ASLR/heap header lines and
// sorting the deterministic 8-hex-digit node IDs so two PCs on the same save produce an identical FNV-1a digest.
uint64_t computeFlowDigestFromOutput(const char* activeText, const char* finishedText = nullptr);
// Finds the newest timestamped backup folder name in getSaveBackups() ("<name>\t<reason>\n") matching REASON.
std::string findNewestBackupName(const char* backupList, const char* reason);
// Guards S8.8 checkpoint auto-detection against highway driving, aircraft, and >2 s frame hitches.
bool shouldTriggerCheckpointTeleport(Vec3 prevPos, uint32_t prevMs, Vec3 curPos, uint32_t curMs);
// Detects genuine solo-locked story missions without false-triggering when the secondary lead was already parked.
bool shouldDetectAutoSoloMission(bool missionActive, bool cutscenePlaying, bool secPresent,
                                 bool secWasPresentBeforeMission, bool otherProtagCheckKnown,
                                 bool otherProtagAvailBeforeMission, bool otherProtagAvailNow);

// ---- Configuration & Runtime State Machine ----------------------------------------------------------------------

struct StoryCoopConfig {
    bool autosaveLock = true;         // S8.1* H10 guest read-only save slot guard
    bool saveStaging = true;          // S8.1* F9 staged host save with guaranteed restore
    bool companionHints = true;       // S8.4* F11 secondary-lead cutscene release & HUD hints
    bool cutsceneSync = true;         // S8.7 fwAnimScene lockstep + curtain fallback
    bool cutsceneSkipMutual = true;   // S8.7 both players must agree to skip (false = host decides)
    bool missionObjectives = true;    // S8.8 up to 4 yellow blips, banner, SkyCam fly & checkpoint reset
    bool worldBlipsSync = true;       // 0.18.0 Host CBlipPool world/mission/activity map icons -> Guest
    bool soloAutoSpectate = true;     // S8.9 auto-enter host spectator camera on solo missions
    bool storyProbe = false;          // Verbose diagnostic logging
};

enum class CutscenePlaybackMode : uint8_t {
    Idle = 0,
    HostPlaying = 1,
    GuestNative = 2,
    GuestCurtain = 3,
};

struct PendingCheckpointAction {
    uint32_t seq = 0;
    Vec3 pos{};
    float headingRad = 0.f;
    CheckpointReason reason = CheckpointReason::Checkpoint;
    std::string label;
};

struct SpectateCamSample {
    bool valid = false;
    Vec3 pos{};
    Vec3 rotRad{};
    float fov = 55.f;
    uint32_t receivedAtMs = 0;
};

struct StoryCoopStats {
    // S8.1*
    bool autosaveLocked = false;
    bool stagedReady = false;
    bool peerStagedReady = false;
    bool hasBackup = false;
    uint64_t localFlowDigest = 0;
    uint64_t peerFlowDigest = 0;
    bool flowDigestKnown = false;
    bool flowDigestMatch = true;
    SaveStageState stageState = SaveStageState::None;
    // S8.4*
    bool puppetReleaseActive = false;
    bool companionHintActive = false;
    CompanionTaskKind companionKind = CompanionTaskKind::None;
    Vec3 companionPos{};
    std::string companionText;
    uint32_t companionHintsSent = 0;
    uint32_t companionHintsRecv = 0;
    // S8.7
    CutscenePlaybackMode cutsceneMode = CutscenePlaybackMode::Idle;
    uint32_t cutsceneId = 0;
    uint32_t cutsceneHash = 0;
    uint32_t cutsceneElapsedMs = 0;
    int32_t cutsceneDriftMs = 0;
    bool localSkipVote = false;
    bool peerSkipVote = false;
    uint32_t cutscenesSynced = 0;
    uint32_t cutscenesNative = 0;
    uint32_t cutscenesCurtain = 0;
    uint32_t cutscenesSkipped = 0;
    // S8.8
    uint8_t objectiveCount = 0;
    uint8_t worldBlipCount = 0;
    std::string objectiveText;
    bool havePrimaryObjective = false;
    Vec3 primaryObjectivePos{};
    uint32_t objectiveUpdates = 0;
    uint32_t worldBlipUpdates = 0;
    uint32_t checkpointsSynced = 0;
    // S8.9
    bool soloMissionActive = false;
    std::string soloMissionReason;
    bool spectating = false;
    bool peerSpectating = false;
    bool spectateCamFresh = false;
    uint32_t soloMissionsSeen = 0;
    // Wire counters
    uint32_t streamIn = 0;
    uint32_t streamOut = 0;
    uint32_t cutEventsIn = 0;
    uint32_t cutEventsOut = 0;
    uint32_t coopEventsIn = 0;
    uint32_t coopEventsOut = 0;
    uint32_t dupesBlocked = 0;
};

struct StoryCoopDrain {
    std::vector<CutsceneEvent> outgoingCutscenes;
    std::vector<StoryCoopEvent> outgoingEvents;
    bool haveCheckpointAction = false;
    PendingCheckpointAction checkpointAction{};
    bool startCurtainFade = false;
    bool stopCurtainFade = false;
    bool startNativeCutscene = false;
    uint32_t nativeCutsceneHash = 0;
    uint32_t nativePlaybackListHash = 0;
    Vec3 nativeCutsceneOrigin{};
    float nativeCutsceneYawDeg = 0.f;
    bool stopNativeCutscene = false;
    std::string noticeEn;
    std::string noticeDe;
    int noticeTone = 0;
};

class StoryCoopSync {
public:
    static constexpr uint32_t kPuppetReleaseQuietMs = 500;
    static constexpr uint32_t kCutsceneStartDebounceMs = 300;
    static constexpr uint32_t kCutsceneEndDebounceMs = 600;
    static constexpr uint32_t kSkipVoteTimeoutMs = 10000;
    static constexpr uint32_t kCutsceneMaxDurationMs = 300000;
    static constexpr uint32_t kSpectateCamStaleMs = 2000;
    static constexpr uint32_t kSoloDetectDebounceMs = 2000;
    static constexpr size_t kDedupRingSize = 32;

    explicit StoryCoopSync(bool host = true);

    void reset(bool host, uint32_t now);
    void configure(const StoryCoopConfig& cfg);
    const StoryCoopConfig& config() const { return cfg_; }
    bool isHost() const { return host_; }

    // S8.1*: local save guard / digest updates.
    void setLocalDigest(uint64_t flowDigest, uint64_t slotHashPrefix, bool autosaveLocked, bool stagedReady,
                        bool hasBackup, uint32_t slotBytes, uint32_t now);
    void noteGuestSaveStaged(SaveStageState state, uint64_t slotHashPrefix, const std::string& detail, uint32_t now);

    // S8.4*: secondary lead observation (Host) & puppet release check (both).
    void updateHostCompanion(bool active, CompanionTaskKind kind, Vec3 pos, uint32_t targetNetId,
                             const std::string& text, uint32_t now);
    bool shouldReleasePuppet(uint32_t now) const;

    // S8.7: cutscene observation (Host), manual triggers, Guest mode report & skip vote.
    void observeHostCutscene(bool playing, uint32_t sceneHash, uint32_t playbackListHash, Vec3 origin, float yawDeg,
                             uint32_t now);
    bool startManualCutscene(uint32_t sceneHash, Vec3 origin, float yawDeg, const std::string& label, uint32_t now);
    bool endManualCutscene(bool skipped, uint32_t now);
    void reportGuestCutsceneMode(bool nativeLoaded, uint32_t now);
    bool requestSkipCutscene(uint32_t now);

    // S8.8: mission objectives, active world/mission map blips & checkpoints.
    void setHostObjectives(const std::vector<MissionObjectiveBlip>& blips, const std::string& text, uint32_t now);
    void clearHostObjectives(uint32_t now);
    void setHostWorldBlips(const std::vector<WorldBlipEntry>& blips, uint32_t now);
    void clearHostWorldBlips(uint32_t now);
    const std::vector<WorldBlipEntry>& activeWorldBlips() const { return worldBlips_; }
    bool triggerCheckpointReset(Vec3 pos, float headingRad, CheckpointReason reason, const std::string& label,
                                uint32_t now);
    const std::vector<MissionObjectiveBlip>& activeObjectives() const { return objectives_; }
    bool primaryObjectivePos(Vec3& out) const;

    // S8.9: solo-only mission detection & spectator camera mode.
    void observeHostSoloMission(bool soloCandidate, uint32_t missionId, const std::string& reason, uint32_t now);
    bool setManualSoloMission(bool active, uint32_t missionId, const std::string& reason, uint32_t now);
    bool toggleSpectatorMode(uint32_t now);
    bool setSpectatorMode(bool spectate, uint32_t now);
    bool isSpectating() const { return !host_ && spectating_; }
    bool hostShouldStreamCamera() const { return host_ && (soloMissionActive_ || peerSpectating_); }
    const SpectateCamSample& spectateCam() const { return spectateCam_; }

    // Real-time stream Msg::StorySync = 16.
    bool buildStreamFrame(uint32_t now, bool haveCam, Vec3 camPos, Vec3 camRotRad, float camFov,
                          StorySyncState& out);
    bool onStreamFrame(const StorySyncState& s, uint32_t now);

    // Reliable event intake.
    bool onCutsceneEvent(const CutsceneEvent& ev, uint32_t now);
    bool onStoryCoopEvent(const StoryCoopEvent& ev, uint32_t now);

    // Periodic maintenance & command draining.
    StoryCoopDrain tick(uint32_t now);
    StoryCoopStats stats(uint32_t now) const;

private:
    static int32_t timeDiff(uint32_t now, uint32_t then) { return static_cast<int32_t>(now - then); }
    bool rememberDedup(uint32_t key);
    void setNotice(const std::string& en, const std::string& de, int tone);
    void finishCutsceneLocal(bool skipped, uint32_t now);

    bool host_ = true;
    StoryCoopConfig cfg_{};
    uint32_t nextSeq_ = 1;
    uint32_t nextSceneId_ = 1;

    // Dedup ring
    std::array<uint32_t, kDedupRingSize> dedupRing_{};
    size_t dedupPos_ = 0;
    uint32_t dupesBlocked_ = 0;

    // S8.1*
    uint64_t localFlowDigest_ = 0;
    uint64_t peerFlowDigest_ = 0;
    uint64_t localSlotHash_ = 0;
    uint32_t localSlotBytes_ = 0;
    bool haveLocalDigest_ = false;
    bool havePeerDigest_ = false;
    bool autosaveLocked_ = false;
    bool stagedReady_ = false;
    bool peerStagedReady_ = false;
    bool hasBackup_ = false;
    SaveStageState stageState_ = SaveStageState::None;

    // S8.4*
    bool companionActive_ = false;
    CompanionTaskKind companionKind_ = CompanionTaskKind::None;
    Vec3 companionPos_{};
    uint32_t companionTargetNetId_ = 0;
    std::string companionText_;
    uint32_t lastCompanionSentAt_ = 0;
    uint32_t companionHintsSent_ = 0;
    uint32_t companionHintsRecv_ = 0;
    uint32_t cutsceneEndedAt_ = 0;
    bool hadCutsceneEnd_ = false;

    // S8.7
    CutscenePlaybackMode cutMode_ = CutscenePlaybackMode::Idle;
    uint32_t cutSceneId_ = 0;
    uint32_t cutSceneHash_ = 0;
    uint32_t cutPlaybackList_ = 0;
    Vec3 cutOrigin_{};
    float cutYawDeg_ = 0.f;
    uint32_t cutStartedAt_ = 0;
    uint32_t cutPeerTimeMs_ = 0;
    int32_t cutDriftMs_ = 0;
    bool cutManual_ = false;
    bool cutHostObs_ = false;
    uint32_t cutHostObsSince_ = 0;
    bool cutHostEndPending_ = false;
    uint32_t cutHostEndSince_ = 0;
    bool localSkipVote_ = false;
    uint32_t localSkipAt_ = 0;
    bool peerSkipVote_ = false;
    uint32_t peerSkipAt_ = 0;
    uint32_t cutscenesSynced_ = 0;
    uint32_t cutscenesNative_ = 0;
    uint32_t cutscenesCurtain_ = 0;
    uint32_t cutscenesSkipped_ = 0;

    // S8.8
    std::vector<MissionObjectiveBlip> objectives_;
    std::vector<WorldBlipEntry> worldBlips_;
    std::string objectiveText_;
    uint32_t lastObjSentAt_ = 0;
    uint32_t lastWorldBlipsSentAt_ = 0;
    uint32_t objectiveUpdates_ = 0;
    uint32_t worldBlipUpdates_ = 0;
    uint32_t checkpointsSynced_ = 0;

    // S8.9
    bool soloMissionActive_ = false;
    bool soloManual_ = false;
    uint32_t soloMissionId_ = 0;
    std::string soloReason_;
    bool soloCandActive_ = false;
    uint32_t soloCandSince_ = 0;
    bool spectating_ = false;
    bool peerSpectating_ = false;
    SpectateCamSample spectateCam_{};
    uint32_t soloMissionsSeen_ = 0;

    // Stream rate control & counters
    uint32_t lastStreamSentAt_ = 0;
    uint32_t streamIn_ = 0;
    uint32_t streamOut_ = 0;
    uint32_t cutEventsIn_ = 0;
    uint32_t cutEventsOut_ = 0;
    uint32_t coopEventsIn_ = 0;
    uint32_t coopEventsOut_ = 0;

    // Pending drain
    StoryCoopDrain pending_{};
};

}  // namespace luzlink
