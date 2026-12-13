// LuzLink core: S7.2 (shops & purchases), S7.5 (workshops & live vehicle tuning/repair) and
// S7.6 (safehouse presence/invites, cooperative sleep time-skip & 4-slot garage sync).
// Rides cleanly on reserved Ev::Economy = 24 using non-overlapping sub-opcodes 20..29 (1..10 belong to EconomyOp).
// Pure core without game calls — fully tested offline in tests/shops.inc.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

// Sub-opcodes on Ev::Economy = 24 reserved for S7.2 / S7.5 / S7.6 shops, workshops & safehouses (20..29).
enum class ShopOp : uint8_t {
    ShopState = 20,          // S7.2: entered/exited shop or opened/closed shop menu
    ShopPurchase = 21,       // S7.2: purchase completed (native shop or F4 fallback) -> triggers immediate sync/notice
    WorkshopState = 22,      // S7.5: entered/exited workshop with shared vehicle (passenger-safe)
    WorkshopService = 23,    // S7.5: repair / wash / tuning service on shared vehicle
    SafehousePresence = 24,  // S7.6: entered/exited safehouse or property interior
    SafehouseInvite = 25,    // S7.6: invite partner to current safehouse (SkyCam join target)
    SleepAsk = 26,           // S7.6: propose cooperative sleep / time advance (1..24 h)
    SleepCancel = 27,        // S7.6: cancel pending sleep proposal
    SleepCommit = 28,        // S7.6: host commits agreed sleep -> both advance/sync world clock
    GarageRecall = 29,       // S7.6: 4-slot garage vehicle saved or summoned
};

constexpr uint8_t kShopOpWeaponMods = 15;  // S7.4: weapon components, finishes/tints, flashlight & silencer state
constexpr uint8_t kShopOpMin = static_cast<uint8_t>(ShopOp::ShopState);
constexpr uint8_t kShopOpMax = static_cast<uint8_t>(ShopOp::GarageRecall);

// S7.4 weapon attachment/tint/flashlight flags & limits.
constexpr uint8_t kWepModFlagFlashlight = 1u << 0;
constexpr uint8_t kWepModFlagSilenced = 1u << 1;
constexpr uint8_t kWepModFlagFallback = 1u << 2;
constexpr uint8_t kWepModFlagValidMask = 0x07u;
constexpr size_t kMaxWeaponComponents = 16;

// Variable-length bounds-checked wire event on Ev::Economy = 24 (sub-op 15) for S7.4 weapon attachments & tints.
struct WeaponModsEvent {
    uint8_t flags = 0;
    uint32_t seq = 0;
    uint32_t weaponHash = 0;
    uint8_t tintIndex = 0;
    std::vector<uint32_t> components;  // <= kMaxWeaponComponents (attachments + GTA VI finish/tint mod items)

    bool operator==(const WeaponModsEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const WeaponModsEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, WeaponModsEvent& out);

const char* shopOpName(ShopOp op);

enum class ShopKind : uint8_t {
    Other = 0,
    Clothing = 1,
    Barber = 2,
    Weapon = 3,
    Convenience = 4,
};

const char* shopKindName(ShopKind k, bool german = false);

enum class WorkshopServiceKind : uint8_t {
    None = 0,
    Repair = 1,   // SET_VEHICLE_FIXED
    Wash = 2,     // SET_VEHICLE_DIRT_LEVEL(0.0f)
    Tune = 3,     // S4.4 Life::Update mod/preset/paint refresh
};

const char* workshopServiceName(WorkshopServiceKind k, bool german = false);

// ShopEvent::flags bitmask.
constexpr uint8_t kShopFlagActive = 1u << 0;         // in shop / workshop / safehouse
constexpr uint8_t kShopFlagMenuBusy = 1u << 1;       // shop/workshop menu open (partner puppet keeps clear)
constexpr uint8_t kShopFlagFallback = 1u << 2;       // executed via F4 co-op fallback (F8 resilience)
constexpr uint8_t kShopFlagPassengerSafe = 1u << 3;  // workshop protects seated passenger from ejection
constexpr uint8_t kShopFlagPaidCash = 1u << 4;       // real currency_cash deducted via LuzHook bridge
constexpr uint8_t kShopFlagRefreshLook = 1u << 5;    // partner should expect immediate S2.6/S4.4 look update
constexpr uint8_t kShopFlagValidMask = 0x3Fu;

constexpr int32_t kMaxShopAmount = 500000;
constexpr uint8_t kMaxSleepHours = 24;
constexpr size_t kShopGarageSlots = 4;

// Default F4 fallback service prices (when [economy] real_cash=1).
constexpr int32_t kFallbackCostSnack = 100;
constexpr int32_t kFallbackCostAmmo = 150;
constexpr int32_t kFallbackCostArmour = 250;
constexpr int32_t kFallbackCostRepair = 250;
constexpr int32_t kFallbackCostWash = 50;

// Fixed 36-byte wire format (Msg::Event + Ev::Economy + 34 payload bytes).
struct ShopEvent {
    ShopOp op = ShopOp::ShopState;
    uint8_t flags = 0;
    uint32_t seq = 0;
    uint32_t interiorId = 0;
    uint32_t itemHash = 0;       // purchased item / room key / vehicle model low 32
    NetId targetNetId = 0;       // shared vehicle NetId (S7.5 workshop / S7.6 garage)
    int32_t amount = 0;          // cash cost (0..kMaxShopAmount)
    uint8_t kind = 0;            // ShopKind or WorkshopServiceKind
    uint8_t param = 0;           // sleep hours (1..24) or garage slot (0..3)
    Vec3 pos{};

    bool operator==(const ShopEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const ShopEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, ShopEvent& out);

// S7.6 4-slot personal garage record (extends S4.9 with up to 4 full S4.4-tuned vehicles).
struct GarageSlot {
    bool occupied = false;
    uint64_t model = 0;
    uint32_t baseItem = 0;
    uint32_t presetHash = 0;
    uint8_t dirt = 0;
    uint8_t windowTint = 0;
    std::string plateText;   // <= 8 ASCII chars
    std::string label;       // <= 32 UTF-8 chars
    std::vector<uint32_t> modItems;  // <= 64 S4.4 mod item hashes

    bool operator==(const GarageSlot&) const = default;
};

// Pure-core INI text codec for mods\Luz\LuzLink\garage.ini ([slot0]..[slot3]).
std::string serializeGarageIni(const std::array<GarageSlot, kShopGarageSlots>& slots);
bool parseGarageIni(const std::string& text, std::array<GarageSlot, kShopGarageSlots>& out);

struct ShopConfig {
    bool shopsEnabled = true;          // [economy] shops=1 (S7.2)
    bool weaponModsEnabled = true;     // [economy] weapon_mods=1 (S7.4)
    bool workshopsEnabled = true;      // [economy] workshops=1 (S7.5)
    bool safehousesEnabled = true;     // [economy] safehouses=1 (S7.6)
    bool realCash = true;              // [economy] real_cash=1 (deduct currency_cash on F4 fallback)
    bool shopProbe = false;            // [economy] shop_probe=0
    uint32_t sleepTimeoutMs = 30000;   // 30 s cooperative sleep consent window
    uint32_t inviteTimeoutMs = 30000;  // 30 s safehouse invite expiry
    uint32_t serviceCooldownMs = 400;  // anti-spam rate limit for workshop/shop events
};

struct WorkshopApplyCommand {
    NetId vehNetId = 0;
    WorkshopServiceKind service = WorkshopServiceKind::None;
    uint8_t param = 0;
};

struct ShopDrain {
    std::vector<ShopEvent> outgoing;
    std::vector<WeaponModsEvent> outgoingWeaponMods;
    std::vector<WorkshopApplyCommand> workshopCommands;
    bool applyPeerWeaponMods = false;
    WeaponModsEvent peerWeaponMods{};
    uint8_t advanceClockHours = 0;  // S7.6: Host advances clock by N hours (S3.2 mirrors it)
    bool triggerAppearanceRefresh = false;
    bool triggerVehicleLookRefresh = false;
    std::string noticeEn;
    std::string noticeDe;
    int noticeTone = 0;
};

struct ShopStats {
    bool host = true;
    // S7.2
    bool localInShop = false;
    bool localShopBusy = false;
    ShopKind localShopKind = ShopKind::Other;
    bool peerInShop = false;
    bool peerShopBusy = false;
    ShopKind peerShopKind = ShopKind::Other;
    uint32_t purchasesLocal = 0;
    uint32_t purchasesPeer = 0;
    int64_t totalSpentLocal = 0;
    // S7.4
    uint32_t localWeaponHash = 0;
    uint8_t localWeaponCompCount = 0;
    bool localWeaponSilenced = false;
    bool localWeaponFlashlight = false;
    uint32_t peerWeaponHash = 0;
    uint8_t peerWeaponCompCount = 0;
    bool peerWeaponSilenced = false;
    bool peerWeaponFlashlight = false;
    uint32_t weaponModsSent = 0;
    uint32_t weaponModsRecv = 0;
    // S7.5
    bool localInWorkshop = false;
    bool peerInWorkshop = false;
    NetId workshopVehId = 0;
    uint32_t workshopRepairs = 0;
    uint32_t workshopWashes = 0;
    uint32_t workshopTunes = 0;
    // S7.6
    bool localInSafehouse = false;
    bool peerInSafehouse = false;
    uint32_t localSafehouseId = 0;
    uint32_t peerSafehouseId = 0;
    bool safehouseInvitePending = false;
    uint32_t safehouseInviteId = 0;
    Vec3 safehouseInvitePos{};
    bool sleepLocalAsked = false;
    bool sleepPeerAsked = false;
    uint8_t sleepHours = 6;
    uint32_t sleepLeftMs = 0;
    uint32_t sleepsCompleted = 0;
    uint32_t safehouseInvitesSent = 0;
    uint32_t safehouseInvitesRecv = 0;
    uint32_t garageRecalls = 0;
    uint32_t eventsSent = 0;
    uint32_t eventsRecv = 0;
};

class ShopSync {
public:
    explicit ShopSync(bool host = true) : host_(host) {}

    void configure(const ShopConfig& cfg) { cfg_ = cfg; }
    const ShopConfig& config() const { return cfg_; }
    void reset(bool host, uint32_t now = 0);

    // Cash budget check: if realCash is off or walletCash < 0 (SDK unavailable), permits fallback ledger mode.
    bool canAfford(int32_t cost, int64_t walletCash) const;

    // S7.2: shop presence & purchases.
    void updateLocalShop(bool inShop, bool busy, ShopKind kind, uint32_t interiorId, Vec3 pos, uint32_t now);
    bool recordLocalPurchase(ShopKind kind, uint32_t itemHash, int32_t cost, bool fallback, bool paidRealCash,
                             Vec3 pos, uint32_t now);

    // S7.4: weapon attachments, finishes/tints, flashlight & silencer state (sent on weapon switch / change).
    bool updateLocalWeaponMods(uint32_t weaponHash, uint8_t tintIndex, const std::vector<uint32_t>& components,
                               bool flashlightOn, bool silenced, uint32_t now);
    bool onWeaponModsEvent(const WeaponModsEvent& ev, uint32_t now);
    bool hasPeerWeaponMods() const { return hasPeerWeaponMods_; }
    const WeaponModsEvent& peerWeaponMods() const { return peerWeaponMods_; }

    // S7.5: workshop presence & services.
    void updateLocalWorkshop(bool inWorkshop, NetId vehNetId, uint32_t interiorId, Vec3 pos, uint32_t now);
    bool recordLocalWorkshopService(WorkshopServiceKind svc, NetId vehNetId, int32_t cost, bool fallback,
                                    bool paidRealCash, uint8_t param, Vec3 pos, uint32_t now);

    // S7.6: safehouse presence, invites, cooperative sleep & 4-slot garage recall.
    void updateLocalSafehouse(bool inSafehouse, uint32_t interiorId, uint32_t roomHash, Vec3 pos, uint32_t now);
    bool sendSafehouseInvite(uint32_t interiorId, Vec3 pos, uint32_t now);
    bool consumeSafehouseInvite(Vec3& outPos, uint32_t& outInteriorId);
    bool askSleep(uint8_t hours, uint32_t now);
    void cancelSleep(uint32_t now);
    bool noteGarageRecall(uint8_t slot, NetId vehNetId, uint64_t model64, Vec3 pos, uint32_t now);

    bool onEvent(const ShopEvent& ev, uint32_t now);
    ShopDrain tick(uint32_t now);
    ShopStats stats(uint32_t now = 0) const;

private:
    void queueOut(ShopEvent ev);
    void tryCommitSleep(uint32_t now);

    bool host_ = true;
    ShopConfig cfg_{};
    ShopStats stats_{};
    ShopDrain pending_{};

    uint32_t nextSeq_ = 1;
    uint32_t lastSeqIn_ = 0;
    bool haveSeqIn_ = false;

    uint32_t lastShopStateSentAt_ = 0;
    uint32_t lastShopInterior_ = 0;
    uint32_t lastPurchaseAt_ = 0;

    // S7.4 local & peer weapon attachment snapshots.
    bool haveLocalWeaponMods_ = false;
    WeaponModsEvent localWeaponMods_{};
    uint32_t lastWeaponModSeqIn_ = 0;
    bool haveWeaponModSeqIn_ = false;
    bool hasPeerWeaponMods_ = false;
    WeaponModsEvent peerWeaponMods_{};

    uint32_t lastWorkshopSentAt_ = 0;
    uint32_t lastServiceAt_ = 0;

    uint32_t lastSafehouseSentAt_ = 0;
    uint32_t lastSafehouseRoom_ = 0;
    uint32_t inviteReceivedAt_ = 0;
    uint32_t sleepAskedAt_ = 0;
    uint32_t peerSleepAskedAt_ = 0;
};

}  // namespace luzlink
