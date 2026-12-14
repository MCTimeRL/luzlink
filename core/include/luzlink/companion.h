// LuzLink core: S12.4* autonomous companion brain for fakepeer (replaces rigid 4 m mirror-echo as default mode).
// Pure C++ core — zero game calls, wrap-safe uint32_t timing, deterministic state machine.
//
// Behaviour:
//  - Idle near player (< leashM, default 20 m): stands naturally at its own spot (Move::Still), looks toward player
//    via S2.5 CombatState::aim without mirroring steps or jumps.
//  - Breadcrumb follow (>= leashM -> <= stopFollowM = 3.2 m hysteresis): follows recorded walkable ground crumbs
//    (every ~1.5 m, preserving ground Z so corners/stairs/doors work instead of flying through walls) with realistic
//    speed tiers: > 32 m Sprint (7.2 m/s), 6..32 m Run (4.5 m/s), 3.2..6 m Walk (1.6 m/s), Swim when peer swims,
//    emergency warp catch-up only at > 250 m.
//  - Real S4.2 shared-vehicle riding: approaches peer's shared S3.1 vehicle (<= 4.5 m), sends real Ev::VehicleAction
//    SeatClaim (kVehActFallbackAny), waits for SeatGrant, rides smoothly inside (sharedVehicle=true, no ghost car),
//    and sends SeatRelease ~600 ms after peer exits.
//  - Cooperative play: accepts S4.3 DriverSwapAsk, auto-revives downed peer (S5.8 ReviveStart -> 2 s -> ReviveComplete),
//    mirrors S9.2 interiors (Ev::Presence), and optionally assists in combat (--assist-combat).
#pragma once

#include <cstdint>
#include <deque>
#include <vector>

#include "luzlink/downed.h"
#include "luzlink/presence.h"
#include "luzlink/state.h"
#include "luzlink/vehicles.h"

namespace luzlink {

enum class CompanionState : uint8_t {
    Uninitialized = 0,
    Idle,
    Following,
    ApproachingVehicle,
    RidingPassenger,
    ExitingVehicle,
    RevivingPeer,
};

const char* companionStateName(CompanionState s);

struct CompanionConfig {
    float leashM = 20.f;             // Start following when peer moves >= 20 m away (--leash)
    float stopFollowM = 3.2f;        // Stop following when back within 3.2 m (clean hysteresis)
    float runMaxM = 32.f;            // > 32 m: Sprint, 6..32 m: Run
    float walkSlowdownM = 6.0f;      // <= 6 m: Walk to settle smoothly beside peer
    float breadcrumbStepM = 1.5f;    // Record walkable ground breadcrumb every ~1.5 m
    float emergencyCatchupM = 250.f; // Warp catch-up only on extreme teleports > 250 m
    float initialSideM = 3.5f;       // Spawn distance beside player on first peer sample
    float vehApproachM = 3.6f;       // Distance at which companion sends S4.2 SeatClaim
    uint32_t vehExitDelayMs = 600;   // Natural reaction delay before SeatRelease after peer exits
    uint32_t vehClaimRetryMs = 1500; // Retry SeatClaim while waiting for SeatGrant
    uint32_t reviveHoldMs = 2000;    // S5.8 hold time between ReviveStart and ReviveComplete
    bool assistCombat = false;       // Optional --assist-combat: aim/crouch/fire with peer
};

struct CompanionOutput {
    bool valid = false;
    PedState ped{};
    CombatState combat{};
    bool emitCombat = false;
    std::vector<VehicleActionEvent> vehicleActions;
    std::vector<DownedEvent> downedEvents;
    std::vector<PresenceEvent> presenceEvents;
};

struct CompanionStats {
    CompanionState state = CompanionState::Uninitialized;
    float distToPeerM = 0.f;
    uint32_t breadcrumbsStored = 0;
    uint32_t followStarts = 0;
    uint32_t catchupWarps = 0;
    uint32_t seatClaimsSent = 0;
    uint32_t ridesJoined = 0;
    uint32_t ridesExited = 0;
    uint32_t seatDenies = 0;
    uint32_t driverSwapsAccepted = 0;
    uint32_t revivesStarted = 0;
    uint32_t revivesCompleted = 0;
    uint32_t interiorSyncs = 0;
    uint32_t combatShots = 0;
    NetId ridingVehicle = 0;
    int8_t ridingSeat = kSeatNone;
};

class CompanionBrain {
public:
    static constexpr size_t kMaxBreadcrumbs = 256;

    void configure(const CompanionConfig& cfg);
    const CompanionConfig& config() const { return cfg_; }
    void reset();

    void onPeerPed(const PedState& ps, uint32_t now);
    void onPeerCombat(const CombatState& cs, uint32_t now);
    void onVehicleAction(const VehicleActionEvent& va, uint32_t now, CompanionOutput& out);
    void onDownedEvent(const DownedEvent& ev, uint32_t now);
    void onPresenceEvent(const PresenceEvent& ev, uint32_t now);
    // S14: pause/resume autonomous 20 m following on Ev::Interaction::CompanionHold.
    void setHold(bool hold);
    bool isHolding() const { return holdPosition_; }
    // S14 V2: synchronized Kiss, Hold Hands (side-by-side walking) & Call Over.
    void setHoldHands(bool on);
    bool isHoldingHands() const { return holdHands_; }
    void triggerKiss(uint32_t now);
    void callOver();

    // Advances the companion simulation and populates outgoing Ped/Combat/Events.
    void tick(uint32_t now, CompanionOutput& out);

    CompanionState state() const { return state_; }
    bool inSharedVehicle() const { return state_ == CompanionState::RidingPassenger && ridingVehId_ != 0; }
    Vec3 position() const { return pos_; }
    float heading() const { return heading_; }
    size_t breadcrumbCount() const { return crumbs_.size(); }
    CompanionStats stats() const;

private:
    static int32_t timeDiff(uint32_t now, uint32_t then) { return static_cast<int32_t>(now - then); }
    static float dist2D(Vec3 a, Vec3 b);
    static float dist3D(Vec3 a, Vec3 b);
    static Vec3 rightOf(float heading, float side);
    static float headingTo(Vec3 from, Vec3 to, float fallback);
    static float turnTowards(float cur, float target, float maxStepRad);

    void recordBreadcrumb(Vec3 p);
    void stepToward(Vec3 target, float speedMps, float dt, Move moveKind, bool updateHeading = true);
    void stepAlongBreadcrumbs(Vec3 finalTarget, float speedMps, float dt, Move moveKind);
    void syncInteriorIfNeeded(uint32_t now, CompanionOutput& out);

    CompanionConfig cfg_{};
    CompanionState state_ = CompanionState::Uninitialized;
    CompanionStats stats_{};

    // Bot physical state.
    Vec3 pos_{};
    Vec3 vel_{};
    float heading_ = 0.f;
    Move move_ = Move::Still;
    uint32_t lastTickMs_ = 0;
    uint32_t lastCombatEmitMs_ = 0;
    uint32_t lastAssistShotMs_ = 0;
    uint8_t assistShotCount_ = 0;

    // Observed peer state.
    bool havePeer_ = false;
    Vec3 peerPos_{};
    Vec3 peerVel_{};
    float peerHeading_ = 0.f;
    Move peerMove_ = Move::Still;
    bool peerInSharedVeh_ = false;
    NetId peerVehId_ = 0;
    bool peerAiming_ = false;
    bool peerShooting_ = false;
    uint16_t peerLastShots_ = 0;
    uint32_t peerWeapon_ = 0;
    Vec3 peerAimPoint_{};
    uint32_t peerCombatAtMs_ = 0;

    // Walkable ground breadcrumb trail.
    std::deque<Vec3> crumbs_;

    // S4.2 / S4.3 vehicle riding state.
    uint32_t vehSeq_ = 0;
    NetId targetVehId_ = 0;
    NetId ridingVehId_ = 0;
    int8_t ridingSeat_ = kSeatNone;
    bool driverSwapHeld_ = false;
    bool holdPosition_ = false;
    bool holdHands_ = false;
    uint32_t kissUntilMs_ = 0;
    bool callOverActive_ = false;
    uint32_t lastClaimSentMs_ = 0;
    uint32_t claimBlockedUntilMs_ = 0;
    uint32_t peerExitedVehAtMs_ = 0;

    // S5.8 auto-revive state.
    uint32_t downSeq_ = 0;  // OV-27: strictly monotonic outgoing DownedEvent seq (never reuse peerDownedSeq_!)
    bool peerDowned_ = false;
    uint32_t peerDownedSeq_ = 0;
    Vec3 peerDownedPos_{};
    bool reviveSentStart_ = false;
    uint32_t reviveStartedAtMs_ = 0;

    // S9.2 interior mirror state.
    uint32_t presSeq_ = 0;
    uint32_t peerInteriorId_ = 0;
    uint32_t peerRoomKey_ = 0;
    uint32_t localInteriorId_ = 0;
    uint32_t localRoomKey_ = 0;
};

}  // namespace luzlink
