// LuzLink core: S6.1-S6.5 co-op robberies, hostages & intimidation, loot splitting & hideout escape coordination.
// Uses reserved Ev::Robbery = 23 (docs/richtlinien.md §2.2). Pure core without game calls.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

// Reliable sub-ops carried on Ev::Robbery (23).
enum class RobberyOp : uint8_t {
    StoreThreat = 0,       // S6.1: either player threatens store clerk -> host advances robbery
    StoreState = 1,        // S6.1: host -> guest authoritative store robbery phase & progress
    LootClaim = 2,         // S6.1/S6.4: guest -> host atomic request to claim register/counter cash
    LootGrant = 3,         // S6.1/S6.4: host -> guest atomic grant (with split info)
    LootDeny = 4,          // S6.1/S6.4: host -> guest already looted / invalid
    LootSplit = 5,         // S6.4: host -> guest (or guest -> host) reliable cash share transfer
    HostageIntimidate = 6, // S6.3: non-owner -> owner intimidation trigger on a shared ped
    HostageReaction = 7,   // S6.3: owner -> peer authoritative hostage reaction (HandsUp/Cower/Flee/Fight/Released)
    EscapeCover = 8,       // S6.5: hideout interior / undetected vehicle-disguise cover status during coupled pursuit
    EscapeClear = 9,       // S6.5: host -> guest clean 0-star escape confirmation once both stayed covered
};

const char* robberyOpName(RobberyOp op);

enum class RobberyPhase : uint8_t {
    Idle = 0,
    Threatened = 1,
    Emptying = 2,
    LootReady = 3,
    Escaping = 4,
    Cooldown = 5,
};

const char* robberyPhaseName(RobberyPhase p, bool german = false);

enum class HostageReaction : uint8_t {
    None = 0,
    HandsUp = 1,
    Cower = 2,
    Flee = 3,
    Fight = 4,
    Released = 5,
};

const char* hostageReactionName(HostageReaction r, bool german = false);

enum class LootSplitMode : uint8_t {
    Split5050 = 0,      // Default: 50/50 automatic split with partner
    TakerKeepsAll = 1,  // Finder keeps 100%
};

const char* lootSplitModeName(LootSplitMode m, bool german = false);

// RobberyEvent::flags bitmask.
constexpr uint8_t kRobFlagArmed = 1u << 0;       // StoreThreat / HostageIntimidate: threatener holds weapon
constexpr uint8_t kRobFlagFiring = 1u << 1;      // StoreThreat / HostageIntimidate: shots fired near target
constexpr uint8_t kRobFlagSplit5050 = 1u << 2;   // LootGrant / LootSplit: 50/50 split active
constexpr uint8_t kRobFlagHidden = 1u << 3;      // EscapeCover: player hidden in interior / unseen
constexpr uint8_t kRobFlagDisguised = 1u << 4;   // EscapeCover: player switched/repainted vehicle while unseen
constexpr uint8_t kRobFlagUnseen = 1u << 5;      // EscapeCover: law enforcement currently has no line of sight
constexpr uint8_t kRobFlagValidMask = 0x3Fu;

constexpr int32_t kMaxLootPerClaim = 50000;

// Fixed 32-byte wire format (Msg::Event + Ev::Robbery + 30 payload bytes).
struct RobberyEvent {
    RobberyOp op = RobberyOp::StoreThreat;
    uint8_t flags = 0;
    uint32_t seq = 0;
    uint32_t robberyId = 0;       // store robbery id or interior/location hash
    NetId targetNetId = 0;        // clerk ped, hostage ped or counter cash prop NetId
    int32_t amount = 0;           // cash amount (0..kMaxLootPerClaim)
    uint8_t progress = 0;         // StoreState: 0..100%, HostageIntimidate: distM clamped 0..255
    uint8_t state = 0;            // StoreState: RobberyPhase, HostageReaction: HostageReaction
    Vec3 pos{};                   // world position of store / hostage / loot

    bool operator==(const RobberyEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const RobberyEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, RobberyEvent& out);

struct RobberyConfig {
    bool enabled = true;                          // [robbery] enabled=1
    bool hostages = true;                         // [robbery] hostages=1 (S6.3)
    LootSplitMode splitMode = LootSplitMode::Split5050;  // [robbery] split_mode=split|taker (S6.4)
    bool hideoutEscape = true;                    // [robbery] hideout_escape=1 (S6.5)
    bool probe = false;                           // [robbery] probe=0
    uint32_t emptyDurationMs = 4500;              // time under threat for clerk to empty register
    uint32_t threatDecayMs = 3500;                // decay if nobody threatens clerk
    uint32_t hostageHoldMs = 12000;               // auto-release hostage after 12 s without threat
    uint32_t storeCooldownMs = 45000;             // per-store cooldown after loot claimed
    uint32_t hideoutClearHoldMs = 4000;           // both coupled players hidden+unseen -> clean 0-star escape
    int32_t defaultRegisterCash = 500;            // fallback cash when register prop reports 0
};

// S6.4 / S7.1 cash payout delta ready for setStoryCash & future economy ledger.
struct CashDelta {
    int32_t amount = 0;         // positive = credit, negative = debit (e.g. engine gave full amount, send partner half)
    bool fromSplit = false;
    uint32_t robberyId = 0;
    std::string reason;
};

struct HostageCommand {
    NetId pedNetId = 0;
    HostageReaction reaction = HostageReaction::None;
    Vec3 threatPos{};
};

struct RobberyCrimeTrigger {
    bool active = false;
    uint8_t minStars = 2;
    Vec3 pos{};
};

struct RobberyDrain {
    std::vector<RobberyEvent> outgoing;
    std::vector<CashDelta> cashDeltas;
    std::vector<HostageCommand> hostageCommands;
    RobberyCrimeTrigger crimeTrigger;
    bool triggerHideoutClear = false;  // S6.5: host should clear coupled wanted level cleanly (0 stars for both)
    bool removeLootProp = false;
    NetId removeLootPropId = 0;
    std::string noticeEn;
    std::string noticeDe;
    int noticeTone = 0;
};

struct RobberyStats {
    bool host = true;
    RobberyPhase phase = RobberyPhase::Idle;
    uint32_t activeRobberyId = 0;
    NetId activeClerkNetId = 0;
    uint8_t progressPct = 0;
    int32_t cashAvailable = 0;
    uint32_t activeHostages = 0;
    bool localHidden = false;
    bool peerHidden = false;
    bool localDisguised = false;
    bool peerDisguised = false;
    bool bothHidden = false;
    uint32_t hideoutHoldMs = 0;

    uint32_t robberiesStarted = 0;
    uint32_t robberiesCompleted = 0;
    uint32_t lootClaimsWon = 0;
    uint32_t lootClaimsDenied = 0;
    uint32_t lootSplitsSent = 0;
    uint32_t lootSplitsRecv = 0;
    int64_t totalCashEarned = 0;
    int64_t totalCashShared = 0;
    uint32_t hostagesIntimidated = 0;
    uint32_t hostagesReleased = 0;
    uint32_t hideoutEscapes = 0;
    uint32_t eventsSent = 0;
    uint32_t eventsRecv = 0;
};

// Pure-core state machine for S6.1 (store robberies), S6.2 (wanted alarm hook), S6.3 (hostages), S6.4 (loot split)
// and S6.5 (hideout / disguise coupled escape).
class RobberySync {
public:
    static constexpr size_t kMaxHostages = 24;
    static constexpr size_t kClaimRingSize = 32;

    explicit RobberySync(bool host = true) : host_(host) {}

    void configure(const RobberyConfig& cfg) { cfg_ = cfg; }
    const RobberyConfig& config() const { return cfg_; }
    void reset(bool host, uint32_t now = 0);

    // S6.1: local player aims at / threatens a store clerk inside an interior.
    void onLocalStoreThreat(NetId clerkNetId, uint32_t storeKey, Vec3 storePos, bool armed, bool firing,
                            int32_t engineLootCash, uint32_t now);

    // S6.1/S6.4: local player grabs register/counter cash. If engineAlreadyCredited is true and split is 50/50,
    // taker's local CashDelta adjusts by -partnerShare so total cash across both players equals `amount`.
    bool claimLoot(uint32_t robberyId, NetId propNetId, int32_t amount, Vec3 pos, bool engineAlreadyCredited,
                   uint32_t now);

    // S6.3: local player aims at / intimidates a shared ped (isOwner = whether we own this S3.1 entity).
    void onLocalIntimidate(NetId pedNetId, bool isOwner, Vec3 threatPos, float distM, bool armed, bool firing,
                           uint32_t now);

    // S6.5: local player updates hideout/disguise cover state during a coupled pursuit.
    void updateEscapeCover(bool coupledWanted, bool inHideoutInterior, bool disguisedVehicle, bool unseen, uint32_t now);

    // Processes an incoming decoded Ev::Robbery event. `isTargetOwner` indicates whether we own `ev.targetNetId` in S3.1.
    bool onEvent(const RobberyEvent& ev, bool isTargetOwner, uint32_t now);

    // Advances robbery timers, hostage decay & S6.5 hideout escape timer, returning all actions to execute.
    RobberyDrain tick(uint32_t now, bool coupledWanted);

    RobberyPhase phase() const { return store_.phase; }
    NetId activeClerk() const { return store_.clerkNetId; }
    uint32_t activeRobberyId() const { return store_.robberyId; }
    bool isHostage(NetId pedNetId) const;
    HostageReaction hostageReactionOf(NetId pedNetId) const;
    RobberyStats stats() const;

private:
    struct StoreStateData {
        RobberyPhase phase = RobberyPhase::Idle;
        uint32_t robberyId = 0;
        uint32_t storeKey = 0;
        NetId clerkNetId = 0;
        Vec3 pos{};
        float progress = 0.f;  // 0..100
        int32_t cashAvailable = 0;
        uint32_t lastHostThreatAt = 0;
        uint32_t lastPeerThreatAt = 0;
        uint32_t lastBroadcastAt = 0;
        uint32_t phaseChangedAt = 0;
        bool alarmRaised = false;
    };

    struct HostageEntry {
        HostageReaction reaction = HostageReaction::None;
        uint32_t holdUntilMs = 0;
        uint32_t lastNotifyAt = 0;
        Vec3 threatPos{};
        bool owned = false;
    };

    struct ClaimRecord {
        uint32_t robberyId = 0;
        NetId propNetId = 0;
    };

    bool alreadyClaimed(uint32_t robberyId, NetId propNetId) const;
    void markClaimed(uint32_t robberyId, NetId propNetId);
    bool storeOnCooldown(uint32_t storeKey, uint32_t now) const;
    void queueOut(RobberyEvent ev);
    void broadcastStoreState(uint32_t now);
    void resolveHostLoot(uint32_t robberyId, NetId propNetId, int32_t amount, Vec3 pos, bool takerIsHost,
                         bool engineAlreadyCredited, uint32_t now);
    static HostageReaction pickReaction(float distM, bool armed, bool firing, NetId pedNetId);

    bool host_ = true;
    RobberyConfig cfg_{};
    RobberyStats stats_{};
    StoreStateData store_{};
    std::unordered_map<uint32_t, uint32_t> storeCooldownUntil_;
    std::unordered_map<NetId, HostageEntry> hostages_;
    std::array<ClaimRecord, kClaimRingSize> claimed_{};
    size_t claimCursor_ = 0;

    uint32_t nextSeq_ = 1;
    uint32_t nextRobberyId_ = 1;
    uint32_t lastSeqIn_ = 0;
    bool haveSeqIn_ = false;
    uint32_t lastGuestThreatSentAt_ = 0;
    uint32_t lastIntimidateSentAt_ = 0;
    NetId lastIntimidatePed_ = 0;
    uint32_t lastCoverSentAt_ = 0;
    bool lastCoverHidden_ = false;
    bool lastCoverDisguised_ = false;
    bool lastCoverUnseen_ = false;

    bool localHidden_ = false;
    bool localDisguised_ = false;
    bool localUnseen_ = false;
    bool peerHidden_ = false;
    bool peerDisguised_ = false;
    bool peerUnseen_ = false;
    uint32_t bothHiddenSince_ = 0;
    bool hideoutClearedThisChase_ = false;

    RobberyDrain pending_{};
};

}  // namespace luzlink
