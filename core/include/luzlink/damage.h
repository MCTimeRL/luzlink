// LuzLink core: S5.6 authoritative hit & damage sync (+ S5.7 NPC death confirmation + S5.9 friendly fire)
// and S5.5 melee & takedown sync. Pure core without game calls: used by plugin, fakepeer and coretest.
//
// Reserved slots (docs/richtlinien.md §2):
// - Ev::Damage = 15 (Hit, Killed, FriendlyFireSync)
// - Ev::Melee = 19 (Strike, Heavy, Kick, Shove, Takedown)
// - Msg::AimOrMelee = 13 (kStateKeyAimOrMelee = 8, Channel::Combat, .lzlg-compatible)
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <vector>

#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/vitals.h"
#include "luzlink/wire.h"

namespace luzlink {

constexpr uint32_t kStateKeyAimOrMelee = 8;

enum class DamageOp : uint8_t {
    Hit = 1,               // shooter -> victim/owner: authoritative hit report
    Killed = 2,            // owner -> partner (S5.7): confirmed NPC death + final ragdoll pose/impulse
    FriendlyFireSync = 3,  // host -> guest (S5.9): synchronise session friendly-fire policy
};

enum class DamageTarget : uint8_t {
    None = 0,          // FriendlyFireSync
    Partner = 1,       // local partner player (S5.6 / S5.9; netId must be 0)
    SharedPed = 2,     // shared S3.1 ped / cop / animal (netId != 0)
    SharedVehicle = 3, // shared S3.1 vehicle hull damage hook (netId != 0)
};

// DamageEvent::flags bitmask.
constexpr uint8_t kDmgFlagHeadshot = 1u << 0;
constexpr uint8_t kDmgFlagMelee = 1u << 1;
constexpr uint8_t kDmgFlagTakedown = 1u << 2;
constexpr uint8_t kDmgFlagLethal = 1u << 3;
constexpr uint8_t kDmgFlagFriendlyFire = 1u << 4;
constexpr uint8_t kDmgFlagNpcHostile = 1u << 5;
constexpr uint8_t kDmgFlagValidMask =
    kDmgFlagHeadshot | kDmgFlagMelee | kDmgFlagTakedown | kDmgFlagLethal | kDmgFlagFriendlyFire | kDmgFlagNpcHostile;

// Fixed 40-byte reliable event on Ev::Damage = 15.
struct DamageEvent {
    DamageOp op = DamageOp::Hit;
    DamageTarget target = DamageTarget::None;
    uint8_t flags = 0;
    NetId netId = 0;
    uint32_t hitId = 0;
    uint32_t weapon = 0;
    int32_t bone = 0;
    uint16_t rawDamageTenths = 0;  // 0..10000 -> 0.0..1000.0 HP
    Vec3 hitPos{};                 // cm-quantized world position
    Vec3 impulse{};                // 0.01 m/s quantized knockback/death impulse

    float rawDamage() const { return rawDamageTenths / 10.f; }
    void setRawDamage(float dmg);
};

std::vector<uint8_t> encodeEvent(const DamageEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, DamageEvent& out);

enum class MeleeKind : uint8_t {
    Strike = 1,
    Heavy = 2,
    Kick = 3,
    Shove = 4,
    Takedown = 5,
};

// Fixed 30-byte reliable event on Ev::Melee = 19.
struct MeleeEvent {
    uint32_t seq = 0;
    MeleeKind kind = MeleeKind::Strike;
    DamageTarget target = DamageTarget::None;  // None, Partner, or SharedPed
    NetId targetNetId = 0;
    uint32_t weapon = 0;
    uint32_t actionHash = 0;
    uint32_t timeMs = 0;
    float heading = 0.f;  // radians
    Vec3 impulse{};       // 0.01 m/s quantized stagger/shove vector
};

std::vector<uint8_t> encodeEvent(const MeleeEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, MeleeEvent& out);

// AimOrMeleeState::flags bitmask (Msg::AimOrMelee = 13, 15 bytes on wire).
constexpr uint8_t kMeleeStateInCombat = 1u << 0;
constexpr uint8_t kMeleeStateSwinging = 1u << 1;
constexpr uint8_t kMeleeStateStealth = 1u << 2;
constexpr uint8_t kMeleeStateBlocking = 1u << 3;
constexpr uint8_t kMeleeStateValidMask =
    kMeleeStateInCombat | kMeleeStateSwinging | kMeleeStateStealth | kMeleeStateBlocking;

struct AimOrMeleeState {
    uint32_t timeMs = 0;
    uint8_t flags = 0;
    DamageTarget target = DamageTarget::None;
    NetId targetNetId = 0;
    uint32_t weapon = 0;
    uint16_t swingSeq = 0;

    bool operator==(const AimOrMeleeState&) const = default;
};

void encode(const AimOrMeleeState& s, Writer& w);
bool decode(Reader& r, AimOrMeleeState& out);

const char* damageOpName(DamageOp op);
const char* damageTargetName(DamageTarget t);
const char* meleeKindName(MeleeKind k, bool german = false);

// Bone helpers (verified GTA/RAGE skeleton bone IDs).
bool isHeadshotBone(int32_t bone);
// Maps bone ID to GTA VI VI_GET_PED_VITAL armour zone slot 0..5 (falls back to first active slot when needed).
int armourZoneForBone(int32_t bone);

struct VitalDamageResult {
    float effectiveDamage = 0.f;
    float armourAbsorbed = 0.f;
    float hpDeducted = 0.f;
    int newHp = 0;
    int usedZone = -1;
    bool lethal = false;
    bool armourBroken = false;
};

// Pure S5.6 damage calculation: applies headshot multiplier, deducts active GTA VI body-part armour zone first
// (leaving -1/-1 unarmoured slots untouched), then subtracts remaining damage from curHp.
VitalDamageResult applyDamageToVitals(int curHp, ArmourZones& zones, float rawDamage, int32_t bone, bool headshot,
                                      float headshotMult);

struct CombatConfig {
    bool damageEnabled = true;          // S5.6 authoritative hit & damage sync
    bool friendlyFire = false;          // S5.9 default OFF (safe co-op)
    bool meleeSync = true;              // S5.5 melee & takedown sync
    bool deathConfirm = true;           // S5.7 reliable Killed confirmation for dead NPCs
    bool wantedHook = true;             // S3.4 report guest attacks on host NPCs/cops to wanted sync
    bool probe = false;                 // verbose diagnostic logging
    float headshotNpcMult = 2.0f;       // headshot multiplier on shared NPCs
    float headshotPartnerMult = 1.5f;   // headshot multiplier on partner when friendlyFire=1
    uint8_t maxHitsPerSec = 16;         // rate guard against shotgun/SMG flooding
    uint32_t meleeCooldownMs = 220;     // minimum interval between reliable Ev::Melee posts
};

struct CombatStats {
    uint32_t hitsSent = 0;
    uint32_t hitsRecv = 0;
    uint32_t hitsAggregated = 0;
    uint32_t hitsDeduped = 0;
    uint32_t hitsRateDropped = 0;
    uint32_t friendlyFireBlocked = 0;
    uint32_t partnerHitsApplied = 0;
    uint32_t npcHitsApplied = 0;
    uint32_t killsSent = 0;
    uint32_t killsRecv = 0;
    uint32_t meleeSent = 0;
    uint32_t meleeRecv = 0;
    uint32_t meleeDeduped = 0;
    uint32_t takedownsSent = 0;
    uint32_t takedownsRecv = 0;
    uint32_t aimMeleeStateSent = 0;
    uint32_t aimMeleeStateRecv = 0;
};

struct PartnerDamageOrder {
    uint32_t hitId = 0;
    uint32_t weapon = 0;
    int32_t bone = 0;
    float rawDamage = 0.f;
    bool headshot = false;
    bool melee = false;
    bool takedown = false;
    bool npcHostile = false;
    Vec3 hitPos{};
    Vec3 impulse{};
};

struct SharedEntityDamageOrder {
    uint32_t hitId = 0;
    DamageTarget target = DamageTarget::SharedPed;
    NetId netId = 0;
    uint32_t weapon = 0;
    int32_t bone = 0;
    float effectiveDamage = 0.f;
    bool headshot = false;
    bool melee = false;
    bool takedown = false;
    Vec3 hitPos{};
    Vec3 impulse{};
};

struct SharedPedKilledOrder {
    NetId netId = 0;
    uint32_t weapon = 0;
    int32_t bone = 0;
    Vec3 deathPos{};
    Vec3 impulse{};
};

struct MeleeApplyOrder {
    MeleeKind kind = MeleeKind::Strike;
    DamageTarget target = DamageTarget::None;
    NetId targetNetId = 0;
    uint32_t weapon = 0;
    uint32_t actionHash = 0;
    float heading = 0.f;
    Vec3 impulse{};
};

struct CombatDrain {
    std::vector<DamageEvent> outgoingDamage;
    std::vector<MeleeEvent> outgoingMelee;
    std::vector<PartnerDamageOrder> partnerDamage;
    std::vector<SharedEntityDamageOrder> entityDamage;
    std::vector<SharedPedKilledOrder> pedKills;
    std::vector<MeleeApplyOrder> meleeOrders;
    bool friendlyFireChanged = false;
    bool effectiveFriendlyFire = false;
};

class CombatSync {
public:
    static constexpr size_t kHitDedupSize = 64;
    static constexpr size_t kMeleeDedupSize = 32;

    void reset(bool host, uint32_t now);
    void configure(const CombatConfig& cfg);
    const CombatConfig& config() const { return cfg_; }
    const CombatStats& stats() const { return stats_; }

    // Effective session friendly-fire policy: host setting is authoritative, AND local setting must also permit it
    // (defense-in-depth: never hurt partner unless enabled).
    bool effectiveFriendlyFire() const { return host_ ? cfg_.friendlyFire : (cfg_.friendlyFire && hostFriendlyFire_); }
    bool hostFriendlyFire() const { return hostFriendlyFire_; }
    void setFriendlyFire(bool on, uint32_t now);
    void onConnected(bool host, uint32_t now);

    // S5.6: Queue a locally observed hit (aggregated per tick per target to handle shotgun pellets cleanly at ~19 Hz).
    void queueLocalHit(DamageTarget target, NetId netId, uint32_t weapon, int32_t bone, float rawDamage, Vec3 hitPos,
                       Vec3 impulse, bool isMelee, bool isTakedown, uint32_t now, bool npcHostile = false);

    // S5.7: Emit reliable death confirmation when an owned shared NPC dies.
    void emitPedKilled(NetId netId, uint32_t weapon, int32_t bone, Vec3 deathPos, Vec3 impulse);

    // S5.5: Queue a local melee strike/kick/shove/takedown (rate-limited).
    bool queueLocalMelee(MeleeKind kind, DamageTarget target, NetId targetNetId, uint32_t weapon, uint32_t actionHash,
                         float heading, Vec3 impulse, uint32_t now);

    // S5.5: Unreliable Msg::AimOrMelee sampling (immediate on change, 5 Hz while active, 0 Hz idle).
    bool sampleAimOrMelee(const AimOrMeleeState& state, uint32_t now, AimOrMeleeState& outSend);
    void onRemoteAimOrMelee(const AimOrMeleeState& state, uint32_t now);
    bool hasPeerAimOrMelee() const { return havePeerMeleeState_; }
    const AimOrMeleeState& peerAimOrMelee() const { return peerMeleeState_; }

    // Incoming reliable events.
    void onDamageEvent(const DamageEvent& ev, uint32_t now);
    void onMeleeEvent(const MeleeEvent& ev, uint32_t now);

    // Flush aggregated hits (with sliding-window rate guard) and drain all pending actions.
    CombatDrain tick(uint32_t now);

private:
    struct PendingAgg {
        DamageTarget target = DamageTarget::None;
        NetId netId = 0;
        uint32_t weapon = 0;
        int32_t bone = 0;
        float rawDamage = 0.f;
        uint8_t flags = 0;
        Vec3 hitPos{};
        Vec3 impulse{};
    };

    bool seenHitId(uint32_t id);
    bool seenMeleeSeq(uint32_t seq);
    bool allowSendHit(uint32_t now);

    bool host_ = true;
    bool hostFriendlyFire_ = false;
    CombatConfig cfg_{};
    CombatStats stats_{};
    CombatDrain pending_{};

    std::vector<PendingAgg> aggHits_;
    uint32_t nextHitId_ = 1;
    uint32_t nextMeleeSeq_ = 1;
    uint32_t lastMeleeAt_ = 0;
    bool haveLastMelee_ = false;

    std::deque<uint32_t> sentHitTimes_;
    std::array<uint32_t, kHitDedupSize> hitDedup_{};
    size_t hitDedupPos_ = 0;
    std::array<uint32_t, kMeleeDedupSize> meleeDedup_{};
    size_t meleeDedupPos_ = 0;

    AimOrMeleeState lastSentMeleeState_{};
    bool haveSentMeleeState_ = false;
    uint32_t lastSentMeleeStateAt_ = 0;
    AimOrMeleeState peerMeleeState_{};
    bool havePeerMeleeState_ = false;
};

}  // namespace luzlink
