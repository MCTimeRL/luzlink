// LuzLink core: S3.5 (doors, gates, barriers) & S3.6 (objects, pickups, loot) synchronisation.
// Pure core without game calls: wire codec for Ev::WorldProp (21), 64-entry door override ring table with
// conflict resolution & join/reconnect snapshots, owner-first pickup claim/grant arbitration, and shared
// destructible prop broken-state deduplication.
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <vector>

#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

constexpr size_t kMaxWorldDoors = 64;
constexpr float kDoorRatioStep = 0.0001f;  // int16 [-10000..10000] -> [-1.0f..1.0f]
constexpr uint32_t kMaxPickupAmount = 10000000u;
constexpr int16_t kMinPropPartIndex = -1;
constexpr int16_t kMaxPropPartIndex = 255;

enum class WorldPropOp : uint8_t {
    DoorUpdate = 0,    // Single door override (S3.5)
    DoorSnapshot = 1,  // Up to 64 active door overrides on join/reconnect (S3.5)
    PickupClaim = 2,   // Non-owner -> S3.1 owner: request to collect pickup NetId (S3.6)
    PickupGrant = 3,   // S3.1 owner -> peer: exactly-once award + remove S3.1 pickup (S3.6)
    PickupDeny = 4,    // S3.1 owner -> claimant: already taken / not owned / too far (S3.6)
    PropBroken = 5,    // Shared Thing::Object fragment broken (S3.6)
};

// S3.5 door state flags.
constexpr uint8_t kDoorFlagUnlocked = 1u << 0;    // Unlocked override active
constexpr uint8_t kDoorFlagLocked = 1u << 1;      // Locked override active (host-authoritative if mission)
constexpr uint8_t kDoorFlagBroken = 1u << 2;      // Door breached/broken
constexpr uint8_t kDoorFlagMission = 1u << 3;     // Mission / story door: strictly host-authoritative
constexpr uint8_t kDoorFlagForceClose = 1u << 4;  // Explicit close request

struct DoorState {
    uint64_t doorId = 0;   // Full 64-bit GTA VI door system ID (_GET_DOOR_FROM_ENTITY)
    Vec3 anchor{};         // World anchor coordinates (1 cm quantised on wire)
    float openRatio = 0.f; // [-1.0f, 1.0f]
    uint8_t flags = 0;     // kDoorFlag*
    bool byHost = false;   // True when authored by the session host (tiebreak + mission authority)
    uint32_t epoch = 0;    // Monotonic per-door version counter
    uint32_t timeMs = 0;   // Author timestamp

    bool operator==(const DoorState&) const = default;
};

// S3.6 pickup classification for typed payout on PickupGrant.
enum class PickupKind : uint8_t {
    GenericProp = 0,
    Weapon = 1,
    Ammo = 2,
    Health = 3,
    Armour = 4,
    Cash = 5,
};

const char* pickupKindName(PickupKind k, bool german = false);

enum class PickupWinner : uint8_t {
    Host = 0,
    Guest = 1,
};

enum class PickupDenyReason : uint8_t {
    AlreadyTaken = 0,
    NotOwned = 1,
    TooFar = 2,
    Invalid = 3,
};

struct PickupClaim {
    NetId netId = 0;
    uint32_t claimSeq = 0;
    uint32_t timeMs = 0;
    Vec3 claimantPos{};

    bool operator==(const PickupClaim&) const = default;
};

struct PickupGrant {
    NetId netId = 0;
    PickupWinner winner = PickupWinner::Host;
    PickupKind kind = PickupKind::GenericProp;
    uint32_t itemHash = 0;  // Weapon key, ammo hash, or item/model hash
    uint32_t amount = 0;    // Ammo count, HP/armour delta, cash dollars, or 1
    uint32_t timeMs = 0;
    Vec3 pos{};

    bool operator==(const PickupGrant&) const = default;
};

struct PickupDeny {
    NetId netId = 0;
    PickupDenyReason reason = PickupDenyReason::AlreadyTaken;
    uint32_t timeMs = 0;

    bool operator==(const PickupDeny&) const = default;
};

struct PropBroken {
    NetId netId = 0;
    int16_t partIndex = 0;  // Fragment child index (0 = root/default, -1 = whole object)
    uint32_t timeMs = 0;
    Vec3 pos{};

    bool operator==(const PropBroken&) const = default;
};

struct WorldPropEvent {
    WorldPropOp op = WorldPropOp::DoorUpdate;
    DoorState door{};
    std::vector<DoorState> snapshot;  // Populated for WorldPropOp::DoorSnapshot (<= 64)
    PickupClaim claim{};
    PickupGrant grant{};
    PickupDeny deny{};
    PropBroken broken{};

    static WorldPropEvent makeDoorUpdate(const DoorState& d);
    static WorldPropEvent makeDoorSnapshot(std::vector<DoorState> doors);
    static WorldPropEvent makePickupClaim(const PickupClaim& c);
    static WorldPropEvent makePickupGrant(const PickupGrant& g);
    static WorldPropEvent makePickupDeny(const PickupDeny& d);
    static WorldPropEvent makePropBroken(const PropBroken& b);
};

std::vector<uint8_t> encodeEvent(const WorldPropEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, WorldPropEvent& out);

struct WorldPropConfig {
    bool doorsEnabled = true;          // S3.5 door/gate/barrier sync
    bool pickupsEnabled = true;        // S3.6 owner-first pickup claim/grant
    bool objectsEnabled = true;        // S3.6 dynamic/destructible prop sync
    bool probe = false;                // Verbose diagnostic logging
    float doorRatioDelta = 0.08f;      // Minimum ratio change before emitting an update
    float pickupClaimRadiusM = 2.0f;   // Local proximity radius to trigger PickupClaim on remote copy
    float maxClaimDistM = 8.0f;        // Owner validation radius (tolerates network latency)
};

// Metadata supplied by the plugin when the owner arbitrates a PickupClaim.
struct PickupMeta {
    bool owned = false;
    PickupKind kind = PickupKind::GenericProp;
    uint32_t itemHash = 0;
    uint32_t amount = 0;
    Vec3 pos{};
};

// Action emitted by WorldPropSync for the plugin to apply in the script fiber.
struct DoorApplyCmd {
    DoorState state{};
};

struct PickupResolveCmd {
    PickupGrant grant{};
    bool iWon = false;
};

struct PropBreakCmd {
    PropBroken broken{};
};

struct WorldPropStats {
    bool host = true;
    uint16_t activeDoors = 0;
    uint16_t missionDoors = 0;
    uint16_t pendingClaims = 0;
    uint32_t doorUpdatesSent = 0;
    uint32_t doorUpdatesRecv = 0;
    uint32_t doorSnapshotsSent = 0;
    uint32_t doorSnapshotsRecv = 0;
    uint32_t doorEchoSuppressed = 0;
    uint32_t doorConflictsDenied = 0;
    uint32_t doorEvictions = 0;
    uint32_t pickupClaimsSent = 0;
    uint32_t pickupClaimsRecv = 0;
    uint32_t pickupGrantsSent = 0;
    uint32_t pickupGrantsRecv = 0;
    uint32_t pickupDeniesSent = 0;
    uint32_t pickupDeniesRecv = 0;
    uint32_t pickupWonLocal = 0;
    uint32_t pickupWonPeer = 0;
    uint32_t propsBrokenSent = 0;
    uint32_t propsBrokenRecv = 0;
};

struct WorldPropDrain {
    std::vector<WorldPropEvent> outgoing;
    std::vector<DoorApplyCmd> doorApplies;
    std::vector<NetId> ownerPickupRemovals;   // Owner removes S3.1 entity after awarding PickupGrant
    std::vector<PickupResolveCmd> pickupResolves;
    std::vector<PropBreakCmd> propBreaks;
};

class WorldPropSync {
public:
    static constexpr uint32_t kDoorEchoSuppressMs = 400;
    static constexpr uint32_t kDoorMinSendIntervalMs = 150;
    static constexpr uint32_t kPickupClaimRetryMs = 500;
    static constexpr uint32_t kPickupClaimExpireMs = 3000;
    static constexpr size_t kAwardedHistory = 128;
    static constexpr size_t kBrokenHistory = 128;

    explicit WorldPropSync(bool host = true) : host_(host) {}

    // keepDoors = true preserves the 64-door ring table across reconnects so snapshots stay intact.
    void reset(bool host, bool keepDoors = false);

    // S3.5: records a locally detected door change; emits DoorUpdate if significant & not suppressed.
    bool onLocalDoorChange(uint64_t doorId, Vec3 anchor, float openRatio, uint8_t flags, uint32_t now,
                           const WorldPropConfig& cfg);

    // S3.5: queues a DoorSnapshot of all currently active door overrides (up to 64) for join/reconnect.
    bool queueDoorSnapshot(uint32_t now, const WorldPropConfig& cfg);

    // S3.6: local owner collected their own shared pickup first -> grants to self once & notifies peer.
    bool claimLocalOwnedPickup(NetId netId, PickupKind kind, uint32_t itemHash, uint32_t amount, Vec3 pos,
                               uint32_t now, const WorldPropConfig& cfg);

    // S3.6: non-owner approached a remote pickup copy -> rate-limited PickupClaim to S3.1 owner.
    bool requestRemotePickup(NetId netId, Vec3 myPos, uint32_t now, const WorldPropConfig& cfg);

    // S3.6: local owner or attacker broke a shared Thing::Object -> emits PropBroken once per NetId.
    bool reportLocalPropBroken(NetId netId, int16_t partIndex, Vec3 pos, uint32_t now, const WorldPropConfig& cfg);

    // Processes an incoming Ev::WorldProp event. lookupPickup is called only for WorldPropOp::PickupClaim.
    bool onEvent(const WorldPropEvent& ev, uint32_t now, const WorldPropConfig& cfg,
                 const PickupMeta* claimedPickup = nullptr);

    // Expires stale pending pickup claims and drains queued outgoing events + local game actions.
    WorldPropDrain drain(uint32_t now);

    // Inspection helpers.
    const DoorState* findDoor(uint64_t doorId) const;
    std::vector<DoorState> allDoors() const;
    bool isPickupAwarded(NetId netId) const;
    bool isPropBroken(NetId netId) const;
    WorldPropStats stats() const;

private:
    struct DoorSlot {
        DoorState state{};
        uint32_t lastTouchMs = 0;
        uint32_t lastSentMs = 0;
        uint32_t remoteAppliedAtMs = 0;
        float remoteAppliedRatio = 0.f;
        uint8_t remoteAppliedFlags = 0;
    };

    struct PendingClaim {
        uint32_t firstMs = 0;
        uint32_t lastSentMs = 0;
    };

    bool applyRemoteDoor(const DoorState& in, uint32_t now);
    void evictDoorIfFull();
    void markAwarded(NetId netId);
    void markBroken(NetId netId);

    bool host_ = true;
    std::map<uint64_t, DoorSlot> doors_;
    std::map<NetId, PendingClaim> pendingClaims_;
    std::deque<NetId> awardedRing_;
    std::deque<NetId> brokenRing_;
    uint32_t claimSeq_ = 0;

    WorldPropDrain pending_{};
    WorldPropStats stats_{};
};

}  // namespace luzlink
