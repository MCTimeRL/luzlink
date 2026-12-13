// LuzLink core: S9.2 interior pre-loading & RAGE portal-tracker refresh (prevents puppet culling across doorways)
// and S9.3 parallel side activities (independent minigames/scenarios, non-interference, 30 s SkyCam activity invites
// and completion notices).
//
// Pure C++ core — zero game calls, fully tested offline.
// Wire slot: Ev::Presence = 25 (reserved in docs/richtlinien.md §2).
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

constexpr size_t kMaxPresenceLabelBytes = 48;

enum class PresenceOp : uint8_t {
    InteriorEnter = 1,       // S9.2: player crossed into an interior (pos + interiorId + roomKey)
    InteriorRoomChange = 2,  // S9.2: player crossed an internal doorway portal -> new roomKey
    InteriorExit = 3,        // S9.2: player returned outdoors -> clear forced room & unpin interior
    ActivityState = 4,       // S9.3: parallel side activity started / updated / ended
    ActivityInvite = 5,      // S9.3/S9.5: 30 s SkyCam flight invitation to interior or side activity
    ActivityInviteReply = 6, // S9.3/S9.5: invite accepted or declined
    ActivityResult = 7,      // S9.3: side activity finished / score notice
};

enum class SideActivityKind : uint8_t {
    None = 0,
    Scenario = 1,
    Minigame = 2,
    StreetRace = 3,
    Sports = 4,
    HuntingFishing = 5,
    ArcadeBar = 6,
    Gym = 7,
    FreeroamEvent = 8,
};

constexpr uint8_t kPresFlagActive = 0x01;
constexpr uint8_t kPresFlagIsolated = 0x02;  // Local minigame/scenario camera -> mute SyncMonitor drift
constexpr uint8_t kPresFlagAccepted = 0x04;
constexpr uint8_t kPresFlagWon = 0x08;
constexpr uint8_t kPresFlagManual = 0x10;

struct PresenceEvent {
    PresenceOp op = PresenceOp::InteriorEnter;
    uint32_t seq = 0;
    uint32_t interiorId = 0;
    uint32_t roomKey = 0;
    Vec3 pos{};
    SideActivityKind activity = SideActivityKind::None;
    uint8_t flags = 0;
    uint32_t inviteId = 0;
    int32_t score = 0;
    std::string label;  // <= 48 B UTF-8
};

std::vector<uint8_t> encodeEvent(const PresenceEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, PresenceEvent& out);

const char* presenceOpName(PresenceOp op);
const char* sideActivityName(SideActivityKind k, bool german = false);

// INI [world] settings for S9.2 & S9.3.
struct PresenceConfig {
    bool interiorsEnabled = true;        // [world] interiors=1
    bool portalRefreshEnabled = true;    // [world] portal_refresh=1 (FORCE_ROOM_FOR_ENTITY + RESET_ENTITY_ALPHA)
    bool sideActivitiesEnabled = true;   // [world] side_activities=1
    bool probe = false;                  // [world] presence_probe=0
};

struct InteriorPresence {
    bool inside = false;
    uint32_t interiorId = 0;
    uint32_t roomKey = 0;
    Vec3 pos{};
    uint32_t changedAtMs = 0;
};

struct SideActivityStatus {
    bool active = false;
    bool isolated = false;
    SideActivityKind kind = SideActivityKind::None;
    Vec3 pos{};
    uint32_t interiorId = 0;
    uint32_t startedAtMs = 0;
    std::string label;
};

struct PendingPresenceInvite {
    bool active = false;
    bool outgoing = false;
    uint32_t inviteId = 0;
    SideActivityKind activity = SideActivityKind::None;
    uint32_t interiorId = 0;
    Vec3 targetPos{};
    std::string label;
    uint32_t createdAtMs = 0;
};

struct PresenceStats {
    // S9.2
    InteriorPresence localInterior;
    InteriorPresence peerInterior;
    bool sameInterior = false;
    uint32_t interiorEntersSent = 0;
    uint32_t interiorEntersRecv = 0;
    uint32_t roomChangesSent = 0;
    uint32_t roomChangesRecv = 0;
    uint32_t portalRefreshesTriggered = 0;
    uint32_t interiorsPinned = 0;
    uint32_t interiorsUnpinned = 0;
    // S9.3
    SideActivityStatus localActivity;
    SideActivityStatus peerActivity;
    bool parallelActivitiesActive = false;  // Both players simultaneously in independent side activities
    uint32_t activitiesSent = 0;
    uint32_t activitiesRecv = 0;
    uint32_t invitesSent = 0;
    uint32_t invitesRecv = 0;
    uint32_t invitesAccepted = 0;
    uint32_t resultsShared = 0;
    // Wire & protection
    uint32_t eventsIn = 0;
    uint32_t eventsOut = 0;
    uint32_t dupesBlocked = 0;
};

struct PresenceDrain {
    std::vector<PresenceEvent> outgoing;
    // S9.2 plugin actions
    bool pinInterior = false;
    uint32_t pinRemoteInteriorId = 0;
    Vec3 pinCoord{};
    bool unpinInterior = false;
    bool refreshPuppetPortal = false;
    uint32_t refreshRemoteInteriorId = 0;
    uint32_t refreshRoomKey = 0;
    Vec3 refreshCoord{};
    bool clearPuppetRoom = false;
    // Feed notice
    std::string noticeEn;
    std::string noticeDe;
    int noticeTone = 0;
};

class PresenceSync {
public:
    static constexpr uint32_t kPortalDebounceMs = 250;
    static constexpr uint32_t kPortalMuteWindowMs = 1500;
    static constexpr uint32_t kPortalRefreshCooldownMs = 1000;
    static constexpr uint32_t kActivityStartDebounceMs = 1000;
    static constexpr uint32_t kActivityEndDebounceMs = 800;
    static constexpr uint32_t kInviteExpiryMs = 30000;
    static constexpr size_t kDedupRingSize = 32;

    void reset(uint32_t now);
    void configure(const PresenceConfig& cfg);
    const PresenceConfig& config() const { return cfg_; }

    // S9.2: 2 Hz local interior/room observation.
    void observeLocalInterior(uint32_t interiorId, uint32_t roomKey, Vec3 pos, uint32_t now);
    // Called by plugin when puppet newly spawns or crosses into partner's interior while partner is inside.
    bool requestPortalRefreshIfNeeded(uint32_t now);
    void noteInteriorPinChange(bool pinned);

    // S9.3: 2 Hz automatic non-mission scenario/minigame observation.
    void observeLocalActivity(bool scenarioActive, bool missionActive, uint32_t interiorId, Vec3 pos, uint32_t now);
    // S9.3: explicit F4 / scenario activity actions.
    bool startManualActivity(SideActivityKind kind, const std::string& label, uint32_t interiorId, Vec3 pos,
                             uint32_t now);
    bool endManualActivity(int32_t score, bool won, uint32_t now);
    bool sendInvite(Vec3 pos, uint32_t interiorId, const std::string& label, uint32_t now);
    bool replyInvite(bool accept, uint32_t now, Vec3* outTargetPos = nullptr);

    // Wire intake & periodic maintenance.
    bool onEvent(const PresenceEvent& ev, uint32_t now);
    PresenceDrain tick(uint32_t now);

    bool shouldMuteSyncMonitor(uint32_t now) const;
    const PendingPresenceInvite& pendingInvite() const { return invite_; }
    const InteriorPresence& peerInterior() const { return peerInt_; }
    PresenceStats stats(uint32_t now) const;

private:
    static int32_t timeDiff(uint32_t now, uint32_t then) { return static_cast<int32_t>(now - then); }
    bool rememberDedup(uint32_t key);
    void setNotice(const std::string& en, const std::string& de, int tone);
    void emitActivityState(uint32_t now);

    PresenceConfig cfg_{};
    uint32_t nextSeq_ = 1;
    uint32_t nextInviteId_ = 1;

    std::array<uint32_t, kDedupRingSize> dedupRing_{};
    size_t dedupPos_ = 0;
    uint32_t dupesBlocked_ = 0;

    // S9.2 state
    InteriorPresence localInt_{};
    InteriorPresence peerInt_{};
    bool candIntActive_ = false;
    uint32_t candInteriorId_ = 0;
    uint32_t candRoomKey_ = 0;
    uint32_t candIntSince_ = 0;
    uint32_t lastPortalRefreshAt_ = 0;
    uint32_t interiorEntersSent_ = 0;
    uint32_t interiorEntersRecv_ = 0;
    uint32_t roomChangesSent_ = 0;
    uint32_t roomChangesRecv_ = 0;
    uint32_t portalRefreshes_ = 0;
    uint32_t interiorsPinned_ = 0;
    uint32_t interiorsUnpinned_ = 0;

    // S9.3 state
    SideActivityStatus localAct_{};
    SideActivityStatus peerAct_{};
    bool localActManual_ = false;
    bool candActActive_ = false;
    uint32_t candActSince_ = 0;
    bool candActEndPending_ = false;
    uint32_t candActEndSince_ = 0;
    PendingPresenceInvite invite_{};
    uint32_t activitiesSent_ = 0;
    uint32_t activitiesRecv_ = 0;
    uint32_t invitesSent_ = 0;
    uint32_t invitesRecv_ = 0;
    uint32_t invitesAccepted_ = 0;
    uint32_t resultsShared_ = 0;

    uint32_t eventsIn_ = 0;
    uint32_t eventsOut_ = 0;
    PresenceDrain pending_{};
};

}  // namespace luzlink
