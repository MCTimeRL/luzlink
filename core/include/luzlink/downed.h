// LuzLink core: S5.8 downed/bleedout, partner revive & co-op respawn state machine (+ S5.10 reload/wheel config).
// Pure core without game calls: used by plugin, fakepeer and coretest.
//
// Reserved slot (docs/richtlinien.md §2.2): Ev::Downed = 16.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/wire.h"

namespace luzlink {

enum class DownedOp : uint8_t {
    Downed = 1,          // victim -> partner: entered downed/bleedout state
    ReviveStart = 2,     // rescuer -> victim: started holding revive (< 2.5 m)
    ReviveCancel = 3,    // rescuer -> victim: released key or moved away
    ReviveComplete = 4,  // rescuer -> victim: revive completed -> stand up with reviveHpPct
    GiveUp = 5,          // victim -> partner: held give-up -> initiating co-op respawn
    Respawn = 6,         // victim -> partner: co-op respawned (bleedout, give-up or instant death)
    BothDownRespawn = 7, // both players downed -> immediate joint co-op respawn (100% HP)
};

enum class DownedPhase : uint8_t {
    Alive = 0,
    Downed = 1,
    BeingRevived = 2,
    Respawning = 3,
    Grace = 4,
};

// DownedEvent::flags bitmask.
constexpr uint8_t kDownFlagInstantDeath = 1u << 0;
constexpr uint8_t kDownFlagByPartner = 1u << 1;
constexpr uint8_t kDownFlagBothDown = 1u << 2;
constexpr uint8_t kDownFlagInVehicle = 1u << 3;
constexpr uint8_t kDownFlagValidMask =
    kDownFlagInstantDeath | kDownFlagByPartner | kDownFlagBothDown | kDownFlagInVehicle;

// Fixed 30-byte reliable event on Ev::Downed = 16.
struct DownedEvent {
    DownedOp op = DownedOp::Downed;
    uint8_t flags = 0;
    uint32_t seq = 0;
    uint32_t bleedoutMs = 0;   // remaining bleedout ms (0..120000)
    uint8_t reviveHpPct = 50;  // 0..100
    Vec3 pos{};                // cm-quantized world coordinates
    uint32_t timeMs = 0;
};

std::vector<uint8_t> encodeEvent(const DownedEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, DownedEvent& out);

const char* downedOpName(DownedOp op);
const char* downedPhaseName(DownedPhase p, bool german = false);

struct DownedConfig {
    bool enabled = true;            // S5.8 [combat] downed=1
    uint32_t bleedoutMs = 30000;    // S5.8 [combat] bleedout_s=30 (10..90 s)
    uint32_t reviveHoldMs = 2000;   // S5.8 [combat] revive_ms=2000 (500..5000 ms)
    float reviveRadiusM = 2.5f;     // max distance to start reviving
    uint8_t reviveHpPct = 50;       // HP % restored on revive
    uint32_t graceMs = 2000;        // stand-up invincibility grace period
    uint32_t giveUpHoldMs = 1500;   // hold duration to give up while downed
    bool skyCamRespawn = true;      // S5.8 [combat] skycam_respawn=1
    bool reloadSync = true;         // S5.10 [combat] reload_sync=1
    bool noWheelSlowmo = true;      // S5.10 [combat] no_wheel_slowmo=1
    int reviveKey = 'E';            // VK for reviving a downed partner
    bool probe = false;             // [combat] downed_probe=0
};

struct DownedStats {
    uint32_t localDowns = 0;
    uint32_t peerDowns = 0;
    uint32_t revivesGiven = 0;
    uint32_t revivesReceived = 0;
    uint32_t revivesCancelled = 0;
    uint32_t giveUps = 0;
    uint32_t bleedouts = 0;
    uint32_t coopRespawns = 0;
    uint32_t bothDownRespawns = 0;
    uint32_t instantDeathFallbacks = 0;
    uint32_t deduped = 0;
    uint32_t eventsSent = 0;
    uint32_t eventsRecv = 0;
    uint32_t reloadsReplayed = 0;  // S5.10 partner reload animations triggered
};

enum class DownedActionKind : uint8_t {
    None = 0,
    EnterDowned,          // clamp HP, enable invincible, lock control (keep cam), cower pose
    StandUpRevived,       // restore control, set HP = hpPct%, keep invincible during Grace
    CoopRespawn,          // trigger SkyCam (or safe near-partner) co-op respawn with hpPct%
    EndGrace,             // disable stand-up invincibility
    RestoreControlAbort,  // disconnected while downed: immediately release locks cleanly
};

struct DownedAction {
    DownedActionKind kind = DownedActionKind::None;
    uint8_t hpPct = 100;
    bool useSkyCam = false;
    bool bothDown = false;
};

struct DownedDrain {
    std::vector<DownedEvent> outgoing;
    std::vector<DownedAction> actions;
    std::string noticeEn;
    std::string noticeDe;
    int noticeTone = 0;
};

// Pure S5.8 helper: calculates the safe knockdown HP threshold so scripts intercept before GTA's Wasted trigger.
int downedHpThreshold(int maxHp);

class DownedSync {
public:
    static constexpr size_t kDedupSize = 32;
    static constexpr uint32_t kMaxBleedoutMs = 120000;
    // OV-27: failsafe ceiling on BeingRevived so a lost/stalled rescuer can never softlock the downed victim.
    static constexpr uint32_t kBeingRevivedTimeoutMarginMs = 4000;

    void configure(const DownedConfig& cfg);
    void reset(bool host, uint32_t now);
    void cancelOnDisconnect(uint32_t now);

    const DownedConfig& config() const { return cfg_; }
    const DownedStats& stats() const { return stats_; }

    DownedPhase localPhase() const { return localPhase_; }
    DownedPhase peerPhase() const { return peerPhase_; }
    uint32_t localBleedoutLeftMs() const { return localBleedoutLeftMs_; }
    uint32_t peerBleedoutLeftMs() const { return peerBleedoutLeftMs_; }
    float localGiveUpProgress() const { return giveUpProgress_; }
    float localReviveProgress() const { return reviveProgress_; }
    bool localRevivingPeer() const { return revivingPeer_; }
    bool peerNearRevivable() const { return peerNearRevivable_; }
    Vec3 peerDownPos() const { return peerDownPos_; }

    // Called when local HP drops to/below downedHpThreshold or engine instant-death fires.
    bool triggerLocalDown(Vec3 pos, uint32_t now, bool instantDeath, bool byPartner, bool inVehicle);
    // Called once SkyCam / co-op respawn finishes placing the player.
    void onRespawnCompleted(uint32_t now);
    // S5.10 counter hook.
    void noteReloadReplayed() { stats_.reloadsReplayed++; }

    // Incoming Ev::Downed event.
    void onEvent(const DownedEvent& ev, uint32_t now);

    // Per-tick update: advances bleedout/grace timers, give-up hold, and partner revive hold.
    DownedDrain tick(uint32_t now, bool giveUpHeld, bool reviveHeld, float distToPeerM, Vec3 myPos);

private:
    bool seenSeq(uint32_t seq);
    void emit(DownedOp op, uint8_t flags, uint32_t bleedoutMs, uint8_t hpPct, Vec3 pos, uint32_t now);
    void setNotice(const char* en, const char* de, int tone);
    void startBothDownRespawn(Vec3 myPos, uint32_t now);

    bool host_ = true;
    DownedConfig cfg_{};
    DownedStats stats_{};
    DownedDrain pending_{};

    DownedPhase localPhase_ = DownedPhase::Alive;
    DownedPhase peerPhase_ = DownedPhase::Alive;
    uint32_t localBleedoutLeftMs_ = 0;
    uint32_t peerBleedoutLeftMs_ = 0;
    uint32_t graceUntilMs_ = 0;
    uint32_t beingRevivedSinceMs_ = 0;
    Vec3 peerDownPos_{};

    uint32_t lastTickMs_ = 0;
    bool haveTick_ = false;
    uint32_t giveUpHeldMs_ = 0;
    float giveUpProgress_ = 0.f;

    bool revivingPeer_ = false;
    bool peerNearRevivable_ = false;
    uint32_t reviveHeldMs_ = 0;
    float reviveProgress_ = 0.f;

    uint32_t nextSeq_ = 1;
    std::array<uint32_t, kDedupSize> dedup_{};
    size_t dedupPos_ = 0;
};

}  // namespace luzlink
