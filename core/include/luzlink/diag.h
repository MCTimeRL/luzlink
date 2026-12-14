// LuzLink core: diagnostics, per-second network log and desync detection (S1.9, docs/diagnose.md; S12.6 base).
// Pure core without game calls: used by the plugin, fakepeer and offline tests (coretest).
//
// Three pieces work together:
// - TrafficLog: counts every packet, state (Msg), event (Ev) and control message per second (count + bytes, in/out),
//   together with Link::Stats deltas (retransmits, rejections, S1.8 budget), playout samples, puppet error and frame
//   tick time. Keeps a 120 s ring buffer and formats CSV rows plus a human-readable snapshot report.
// - PosHistory: keeps the local player's recent positions stamped by sender time, so a partner's SyncCheck saying
//   "I saw you at P at your time T" is compared against where you actually were at T (latency and playout cancel out).
// - SyncMonitor: evaluates six sync axes (local puppet, playout, mirror position, roles, world, entities) into
//   Ok / Drift / Desync with hysteresis, silent during partner pause and skycam flights.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "luzlink/interp.h"
#include "luzlink/link.h"
#include "luzlink/roles.h"
#include "luzlink/state.h"

namespace luzlink {

enum class CtrlKind : uint8_t { Hello = 0, Welcome, Refuse, Data, Bye, Ping, Pong, Count };
enum class MsgKind : uint8_t { Ped = 0, Vehicle, Combat, World, Animation, Entity, Vitals, Appearance, Population, FarPresence, VehicleDetail, AimOrMelee, StorySync, Other, Count };
enum class EvKind : uint8_t {
    Profile = 0,
    World,
    Probe,
    ProbeEcho,
    Notice,
    Role,
    Pause,
    Motion,
    SyncCheck,
    Animation,
    Entity,
    Vitals,
    Appearance,
    ProjectileExplosion,
    Wanted,
    WorldProp,
    WorldState,
    VehicleAction,
    Comms,
    Damage,
    Melee,
    Downed,
    Robbery,
    Economy,
    SaveTransfer, MissionState, Cutscene, Dialogue, Presence, Resync, Interaction, MapUi, PhoneTrade, Friend,
    Other,
    Count
};

MsgKind msgKindOf(uint8_t msgType);
EvKind evKindOf(uint8_t evKind);
const char* ctrlKindName(CtrlKind k);
const char* msgKindName(MsgKind k);
const char* evKindName(EvKind k);

enum class SyncLevel : uint8_t { Ok = 0, Drift = 1, Desync = 2 };
enum class SyncAxis : uint8_t { LocalPuppet = 0, Playout, RemotePos, Roles, World, Entities, Count };

const char* syncLevelName(SyncLevel l, bool german = false);
const char* syncAxisName(SyncAxis a, bool german = false);

struct CountBytes {
    uint32_t count = 0;
    uint32_t bytes = 0;
};

struct TickPhasesUs {
    uint32_t total = 0;
    uint32_t pollNet = 0;
    uint32_t controllers = 0;
    uint32_t shared = 0;
    uint32_t worldState = 0;
    uint32_t sendLocal = 0;
    uint32_t draw = 0;
    uint32_t flushNet = 0;
};

// One completed 1-second diagnostic window.
struct TrafficSec {
    uint32_t sec = 0;     // 1, 2, 3 ... since reset
    uint32_t timeMs = 0;  // local ms at rollover
    std::array<CountBytes, static_cast<size_t>(CtrlKind::Count)> ctrlIn{}, ctrlOut{};
    std::array<CountBytes, static_cast<size_t>(MsgKind::Count)> msgIn{}, msgOut{};
    uint32_t radioIn = 0, radioOut = 0;
    std::array<CountBytes, static_cast<size_t>(EvKind::Count)> evIn{}, evOut{};

    uint32_t packetsIn = 0, packetsOut = 0;
    uint32_t bytesIn = 0, bytesOut = 0;
    uint32_t resent = 0, rejected = 0;
    uint32_t statesHeld = 0, statesDropped = 0;
    uint32_t stateBps = 0;
    float rttMs = 0, rttVarMs = 0, loss = 0, pacerScale = 1.f;

    // Game / playout side (zero in headless tools like fakepeer).
    uint32_t sampleInterp = 0, sampleExtrap = 0, sampleHeld = 0, sampleEarly = 0, sampleEmpty = 0;
    float errAvgXY = 0, errMaxXY = 0, errMaxZ = 0;
    uint32_t snaps = 0;
    uint32_t tickAvgUs = 0, tickMaxUs = 0;
    TickPhasesUs tickAvgPhasesUs{};
    TickPhasesUs tickPeakPhasesUs{};
    SyncLevel sync = SyncLevel::Ok;
    // S1.10: the connector's packets (STUN, punches, relay sign-in, beacons) and how the partner is reached.
    uint32_t meetIn = 0, meetOut = 0;
    PathKind path = PathKind::Unknown;

    uint32_t statesInTotal() const;
    uint32_t statesOutTotal() const;
    uint32_t eventsInTotal() const;
    uint32_t eventsOutTotal() const;
    uint32_t ctrlInTotal() const;
    uint32_t ctrlOutTotal() const;
};

struct DiagNote {
    uint32_t timeMs = 0;
    std::string text;
};

struct AxisStatus {
    SyncAxis axis = SyncAxis::LocalPuppet;
    SyncLevel level = SyncLevel::Ok;
    std::string detail;
};

struct SyncReport {
    SyncLevel level = SyncLevel::Ok;
    std::array<AxisStatus, static_cast<size_t>(SyncAxis::Count)> axes{};
    std::string reason;
    float localErrXY = 0, localErrZ = 0;
    uint32_t heldMs = 0;
    float remotePosErr = -1.f;         // < 0: no mirror position match yet
    uint32_t lastCheckAgeMs = 0xFFFFFFFFu;
    int worldMinDiff = 0;
    bool roleMismatch = false, weatherMismatch = false, entityMismatch = false;
    uint32_t desyncCount = 0;
    uint32_t checksIn = 0, checksOut = 0;
};

// Periodic reliable state check (Ev::SyncCheck, S1.9 + S12.6 base).
constexpr uint16_t kUnknownWorldMin = 0xFFFFu;
struct SyncCheckEvent {
    uint32_t seq = 0;
    Lead hostLead = Lead::None;
    Lead guestLead = Lead::None;
    uint32_t swaps = 0;
    uint16_t worldMin = kUnknownWorldMin;  // 0..1439 or kUnknownWorldMin
    uint32_t weather = 0;                  // active weather hash (0 unknown)
    uint32_t peerSampleTimeMs = 0;         // partner's PedState::timeMs for peerSeenPos (0 none)
    Vec3 peerSeenPos{};                    // where the partner's puppet stood here at peerSampleTimeMs
    uint64_t entityHash = 0;               // S12.6 hook (0 before S3.1)
    uint16_t entityCount = 0;              // S12.6 hook (0 before S3.1)
};
std::vector<uint8_t> encodeEvent(const SyncCheckEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, SyncCheckEvent& out);

class TrafficLog {
public:
    static constexpr size_t kHistory = 120;  // last 2 minutes
    static constexpr size_t kNotes = 64;

    void reset(uint32_t now);

    // Zero-allocation per-message hooks (called by Link, Ghost, fakepeer).
    void onCtrl(bool out, CtrlKind k, size_t bytes);
    void onState(bool out, uint8_t msgType, size_t bytes);
    void onEvent(bool out, uint8_t evKind, size_t bytes, uint8_t subTag = 0);
    void onPacket(bool out, size_t bytes);
    void onMeet(bool out, size_t bytes);  // S1.10: a packet of the connector's (counted as a packet too)
    void setPath(PathKind p) { path_ = p; }
    void onFrame(Sample sample, float errXY, float errZ, bool snapped, uint32_t tickUs,
                 const TickPhasesUs* phases = nullptr);
    void note(uint32_t now, const std::string& text);

    // Rolls over when a full second elapsed; returns true if a new TrafficSec was committed to history().
    bool advance(uint32_t now, const Link::Stats& stats, float pacerScale, SyncLevel sync);

    bool hasLatest() const { return !history_.empty(); }
    const TrafficSec& latest() const { return history_.empty() ? empty_ : history_.back(); }
    const std::deque<TrafficSec>& history() const { return history_; }
    const std::deque<DiagNote>& notes() const { return notes_; }

    static std::string csvHeader();
    static std::string csvRow(const TrafficSec& s);
    std::string report(const std::string& header, const SyncReport& sync) const;

private:
    TrafficSec cur_{};
    PathKind path_ = PathKind::Unknown;
    TrafficSec empty_{};
    uint32_t windowAt_ = 0;
    uint32_t nextSec_ = 1;
    bool started_ = false;
    // Per-second frame accumulators.
    uint32_t errSamples_ = 0;
    double errSumXY_ = 0;
    uint32_t tickSamples_ = 0;
    uint64_t tickSumUs_ = 0;
    uint32_t phaseSamples_ = 0;
    uint64_t phaseSumPoll_ = 0, phaseSumCtrl_ = 0, phaseSumShared_ = 0, phaseSumWs_ = 0;
    uint64_t phaseSumSend_ = 0, phaseSumDraw_ = 0, phaseSumFlush_ = 0;
    // Previous Link::Stats cumulative values for exact per-second deltas.
    uint32_t prevResent_ = 0, prevRejected_ = 0, prevHeld_ = 0, prevDropped_ = 0;
    bool havePrevStats_ = false;

    std::deque<TrafficSec> history_;
    std::deque<DiagNote> notes_;
};

// Local player's recent positions indexed by sender timestamp, for latency-free mirror checks.
class PosHistory {
public:
    static constexpr size_t kCapacity = 96;  // ~3 s at 30 Hz

    void push(uint32_t timeMs, Vec3 pos);
    // Interpolates the recorded position at sender time T; false if outside the kept range.
    bool at(uint32_t timeMs, Vec3& out) const;
    // Estimates local speed (m/s) around sender time T (0 if insufficient samples).
    float speedAt(uint32_t timeMs) const;
    void clear() { items_.clear(); }
    size_t size() const { return items_.size(); }

private:
    struct Entry {
        uint32_t timeMs;
        Vec3 pos;
    };
    std::deque<Entry> items_;
};

// S1.7/1.2: suppresses transient <400 ms pause/resume flaps on the receiver without adding resume latency.
class PauseDebouncer {
public:
    enum class Edge : uint8_t { None, Paused, Resumed };
    static constexpr uint32_t kConfirmMs = 400;

    void reset() {
        effective_ = false;
        pendingPause_ = false;
        pendingSince_ = 0;
        suppressedFlaps_ = 0;
    }

    Edge onEvent(bool paused, uint32_t now) {
        if (!paused) {
            if (pendingPause_) {
                pendingPause_ = false;
                pendingSince_ = 0;
                suppressedFlaps_++;
                return Edge::None;
            }
            if (effective_) {
                effective_ = false;
                return Edge::Resumed;
            }
            return Edge::None;
        }
        if (effective_ || pendingPause_) return Edge::None;
        pendingPause_ = true;
        pendingSince_ = now ? now : 1u;
        return Edge::None;
    }

    Edge tick(uint32_t now) {
        if (!pendingPause_ || effective_) return Edge::None;
        if (timeDiff(now, pendingSince_) >= static_cast<int32_t>(kConfirmMs)) {
            pendingPause_ = false;
            pendingSince_ = 0;
            effective_ = true;
            return Edge::Paused;
        }
        return Edge::None;
    }

    bool paused() const { return effective_; }
    bool pending() const { return pendingPause_; }
    uint32_t suppressedFlaps() const { return suppressedFlaps_; }

private:
    bool effective_ = false;
    bool pendingPause_ = false;
    uint32_t pendingSince_ = 0;
    uint32_t suppressedFlaps_ = 0;
};

// Local state snapshot passed into SyncMonitor when building or comparing a SyncCheck.
struct LocalSyncState {
    Lead hostLead = Lead::None;
    Lead guestLead = Lead::None;
    uint32_t swaps = 0;
    uint16_t worldMin = kUnknownWorldMin;
    uint32_t weather = 0;
    uint32_t peerSampleTimeMs = 0;
    Vec3 peerSeenPos{};
    uint64_t entityHash = 0;
    uint16_t entityCount = 0;
};

class SyncMonitor {
public:
    static constexpr uint32_t kCheckEveryMs = 5000;
    static constexpr float kDriftLocalM = 1.5f;
    static constexpr float kDesyncLocalM = 5.0f;
    static float localThreshold(float speed) {
        return kDesyncLocalM + 0.35f * (std::isfinite(speed) && speed > 0 ? speed : 0.f);
    }
    static constexpr float kDesyncLocalZM = 3.0f;
    static constexpr float kDriftRemoteM = 2.0f;
    static constexpr float kDesyncRemoteM = 6.0f;
    // Above 20 m/s (72 km/h), allow gentle extra headroom for fast driving & post-hitch convergence
    // while keeping <= 20 m/s thresholds exact (6.0 m Desync / 2.0 m Drift).
    static float remoteThreshold(float speed) {
        const float excess = (std::isfinite(speed) && speed > 20.f) ? (speed - 20.f) : 0.f;
        return kDesyncRemoteM + 0.25f * excess;
    }
    static float remoteDriftThreshold(float speed) {
        const float excess = (std::isfinite(speed) && speed > 20.f) ? (speed - 20.f) : 0.f;
        return kDriftRemoteM + 0.15f * excess;
    }
    static constexpr uint32_t kDriftHeldMs = 250;
    static constexpr uint32_t kDesyncHeldMs = 1000;
    static constexpr uint32_t kLocalPersistMs = 1000;
    static constexpr uint32_t kRoleGraceMs = 3000;
    static constexpr uint32_t kWeatherGraceMs = 8000;

    void reset(uint32_t now);
    void recordSelf(uint32_t timeMs, Vec3 pos) { self_.push(timeMs, pos); }
    void onFrame(uint32_t now, Sample sample, float errXY, float errZ, bool puppetAlive, bool peerPaused, bool flying,
                 float speed = 0.f);

    bool checkDue(uint32_t now) const;
    SyncCheckEvent makeCheck(uint32_t now, const LocalSyncState& local);
    void onRemoteCheck(uint32_t now, const SyncCheckEvent& remote, const LocalSyncState& local);

    // Evaluates all 6 axes. Sets TRANSITION to a short English note whenever entering or leaving Desync.
    SyncReport evaluate(uint32_t now, std::string* transition = nullptr);
    const SyncReport& lastReport() const { return last_; }
    uint32_t desyncCount() const { return desyncCount_; }

private:
    PosHistory self_;
    uint32_t lastSentAt_ = 0;
    uint32_t lastRecvAt_ = 0;
    bool haveRecv_ = false;
    uint32_t seq_ = 0, checksIn_ = 0, checksOut_ = 0;

    // Local puppet & playout tracking.
    float smoothErrXY_ = 0, smoothErrZ_ = 0;
    uint32_t localDriftSince_ = 0, localDesyncSince_ = 0;
    SyncLevel localLevel_ = SyncLevel::Ok;
    uint32_t heldSince_ = 0, heldMs_ = 0;
    SyncLevel playoutLevel_ = SyncLevel::Ok;

    // Remote check tracking.
    float remotePosErr_ = -1.f;
    SyncLevel remotePosLevel_ = SyncLevel::Ok;
    uint32_t roleBadSince_ = 0;
    SyncLevel roleLevel_ = SyncLevel::Ok;
    bool roleMismatch_ = false;
    int worldMinDiff_ = 0;
    uint32_t weatherBadSince_ = 0;
    bool weatherMismatch_ = false;
    SyncLevel worldLevel_ = SyncLevel::Ok;
    bool entityMismatch_ = false;
    uint16_t localEntities_ = 0, remoteEntities_ = 0;
    SyncLevel entityLevel_ = SyncLevel::Ok;

    SyncLevel prevOverall_ = SyncLevel::Ok;
    uint32_t desyncCount_ = 0;
    SyncReport last_{};
};

}  // namespace luzlink
