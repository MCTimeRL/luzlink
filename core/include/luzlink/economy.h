// LuzLink core: S7.1 (cash, guest co-op profile & transfers), S7.6 (shared safehouses, garages & properties)
// and S7.7 (co-op inventory items & partner sharing). Pure C++ core — zero game calls, fully tested offline.
// Wire slot: Ev::Economy = 24 (reserved in docs/richtlinien.md §2).
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

// Verified GTA VI 1.0.2.1 currency_cash item hash & container (docs/research/wirtschaft.md, LuzHook src/cash.cpp).
constexpr uint32_t kCurrencyCashHash = 0x7C407083u;
constexpr uint32_t kCurrencyCashPocket = 0x7B78A969u;

constexpr int64_t kMaxWalletCash = 999999999LL;
constexpr uint32_t kMaxCashTransfer = 10000000u;
constexpr uint32_t kMaxStarterCash = 1000000u;
constexpr size_t kMaxProperties = 16;
constexpr size_t kMaxGarageSlots = 4;
constexpr size_t kMaxInventorySlots = 32;
constexpr size_t kMaxWeaponLoadout = 16;
constexpr uint16_t kMaxItemStack = 99;
constexpr uint16_t kMaxItemTransferQty = 20;
constexpr size_t kMaxPropertyNameBytes = 32;
constexpr size_t kMaxPlateBytes = 8;
constexpr size_t kMaxRoleTagBytes = 24;

// Wire opcodes on Ev::Economy = 24.
enum class EconomyOp : uint8_t {
    CashTransfer = 1,
    CashGrant = 2,
    CashAck = 3,
    ProfileDigest = 4,
    PropertySync = 5,
    PropertyAccessUpdate = 6,
    PropertyInvite = 7,
    PropertyInviteReply = 8,
    ItemTransfer = 9,
    ItemAck = 10,
};

enum class CashGrantSource : uint8_t {
    Transfer = 0,
    Pickup = 1,        // S3.6 WorldPropController cash pickup
    RobberySplit = 2,  // S6.4 RobberyController loot split
    StarterBudget = 3,
    Manual = 4,
};

enum class EconomyDenyReason : uint8_t {
    None = 0,
    Disabled = 1,
    RateLimited = 2,
    DuplicateTx = 3,
    InvalidAmount = 4,
    InsufficientFunds = 5,
    CapReached = 6,
    AccessDenied = 7,
    InventoryFull = 8,
    NotFound = 9,
};

enum class PropertyKind : uint8_t {
    Safehouse = 0,
    Garage = 1,
    Apartment = 2,
    Business = 3,
};

enum class PropertyAccess : uint8_t {
    Everyone = 0,
    InviteOnly = 1,
    Private = 2,
};

enum class PropertyOwnerRole : uint8_t {
    Host = 0,
    Guest = 1,
    Shared = 2,
};

// S7.7 built-in co-op inventory item catalog + Custom hash support.
enum class ItemKind : uint8_t {
    Custom = 0,
    Snack = 1,
    EnergyDrink = 2,
    Medkit = 3,
    BodyArmorLight = 4,
    BodyArmorHeavy = 5,
    AmmoPack = 6,
    Lockpick = 7,
    Toolkit = 8,
};

enum class ItemTransferMode : uint8_t {
    GiveDirect = 0,
    DropAtFeet = 1,
};

struct ItemCatalogEntry {
    ItemKind kind = ItemKind::Custom;
    uint32_t itemHash = 0;
    uint16_t maxStack = 10;
    int16_t healHp = 0;
    uint8_t armorPct = 0;   // 0..100 applied to GTA VI body-part armor zones
    uint16_t ammoBonus = 0;
    const char* nameEn = "";
    const char* nameDe = "";
};

const ItemCatalogEntry* itemCatalogEntry(ItemKind kind);
const ItemCatalogEntry* itemCatalogByHash(uint32_t itemHash);
uint32_t defaultItemHash(ItemKind kind);
const char* itemKindName(ItemKind kind, bool german = false);
const char* propertyKindName(PropertyKind kind, bool german = false);
const char* propertyAccessName(PropertyAccess access, bool german = false);
const char* economyDenyName(EconomyDenyReason reason, bool german = false);

// S7.6 property record (shared safehouses, garages, apartments, businesses).
struct PropertyRecord {
    uint32_t propertyId = 0;  // deterministic hash of interiorId/entrance or catalog id
    PropertyKind kind = PropertyKind::Safehouse;
    int32_t interiorId = 0;
    uint32_t roomKey = 0;
    Vec3 entrancePos{};
    PropertyAccess access = PropertyAccess::Everyone;
    PropertyOwnerRole owner = PropertyOwnerRole::Host;
    uint8_t flags = 0;  // bit 0: hasGarage, bit 1: unlocked, bit 2: entitySetActive
    std::string name;   // <= kMaxPropertyNameBytes UTF-8
};

constexpr uint8_t kPropFlagHasGarage = 0x01;
constexpr uint8_t kPropFlagUnlocked = 0x02;
constexpr uint8_t kPropFlagEntitySetActive = 0x04;

// S7.6 garage slot (up to kMaxGarageSlots = 4 per player in CoopProfile, integrates with S4.9).
struct GarageVehicleSlot {
    uint8_t slotIndex = 0;  // 0..3
    uint64_t modelHash = 0;
    std::string plate;      // <= kMaxPlateBytes
    uint8_t primaryColor = 0;
    uint8_t secondaryColor = 0;
    uint32_t propertyId = 0;
    std::string label;      // <= kMaxPropertyNameBytes
};

// S7.1 weapon loadout entry stored in CoopProfile.
struct WeaponLoadoutSlot {
    uint32_t weaponHash = 0;
    uint16_t ammo = 0;
};

// S7.7 inventory slot stored in CoopProfile & runtime sync.
struct InventorySlot {
    uint32_t itemHash = 0;
    ItemKind kind = ItemKind::Custom;
    uint16_t quantity = 0;
};

// Persistent Guest Co-op Profile (mods\Luz\LuzLink\profile-<role>.json).
struct CoopProfile {
    uint32_t version = 1;
    std::string role = "guest";
    int64_t walletCash = 2500;
    uint64_t savedAtUnix = 0;
    uint32_t outfitHash = 0;
    std::vector<WeaponLoadoutSlot> weapons;
    std::vector<GarageVehicleSlot> garageVehicles;
    std::vector<PropertyRecord> properties;
    std::vector<InventorySlot> inventory;

    static CoopProfile makeStarter(const std::string& roleTag, uint32_t starterCash);
    uint64_t digestHash() const;
};

// Pure-C++ bounds-checked JSON serialization for CoopProfile (no external libraries).
std::string serializeCoopProfileJson(const CoopProfile& profile);
bool parseCoopProfileJson(const std::string& json, CoopProfile& out);

// Wire event payload on Ev::Economy = 24.
struct EconomyEvent {
    EconomyOp op = EconomyOp::CashTransfer;

    // CashTransfer / CashGrant / CashAck
    uint32_t txId = 0;
    uint32_t amount = 0;
    CashGrantSource grantSource = CashGrantSource::Transfer;
    bool accepted = false;
    EconomyDenyReason denyReason = EconomyDenyReason::None;
    int64_t balance = 0;  // newBalance (CashAck) or walletCash (ProfileDigest)

    // ProfileDigest
    uint16_t propertyCount = 0;
    uint8_t garageCount = 0;
    uint16_t inventoryCount = 0;
    uint32_t profileVersion = 1;
    uint64_t profileDigest = 0;
    std::string roleTag;

    // PropertySync / PropertyAccessUpdate
    std::vector<PropertyRecord> properties;
    uint32_t propertyId = 0;
    PropertyAccess access = PropertyAccess::Everyone;
    bool applyToAllProperties = false;

    // PropertyInvite / PropertyInviteReply
    uint32_t inviteId = 0;
    PropertyKind propertyKind = PropertyKind::Safehouse;
    int32_t interiorId = 0;
    uint32_t roomKey = 0;
    Vec3 entrancePos{};
    std::string propertyName;

    // ItemTransfer / ItemAck
    uint32_t itemHash = 0;
    ItemKind itemKind = ItemKind::Custom;
    uint16_t quantity = 0;
    ItemTransferMode transferMode = ItemTransferMode::GiveDirect;
    Vec3 dropPos{};
};

std::vector<uint8_t> encodeEvent(const EconomyEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, EconomyEvent& out);

// INI [economy] configuration.
struct EconomyConfig {
    bool enabled = true;
    bool guestProfile = true;
    bool cashTransfers = true;
    uint32_t starterCash = 2500;
    bool propertiesEnabled = true;
    PropertyAccess propertyAccess = PropertyAccess::Everyone;
    bool inventoryEnabled = true;
    bool probe = false;
};

// Pending property invitation surfaced to plugin/F4 UI.
struct PendingPropertyInvite {
    bool active = false;
    bool outgoing = false;
    uint32_t inviteId = 0;
    uint32_t propertyId = 0;
    PropertyKind kind = PropertyKind::Safehouse;
    int32_t interiorId = 0;
    uint32_t roomKey = 0;
    Vec3 entrancePos{};
    std::string name;
    uint32_t createdAtMs = 0;
};

// Pending local cash delta to apply to the game wallet (non-blocking via LuzHook::setStoryCash).
struct CashDeltaRequest {
    int64_t delta = 0;
    CashGrantSource source = CashGrantSource::Transfer;
    uint32_t txId = 0;
};

// Diagnostics snapshot for F4 Diagnose & diag-*.txt.
struct EconomyStats {
    int64_t localCash = 0;
    int64_t peerCash = -1;
    uint32_t transfersSent = 0;
    uint32_t transfersReceived = 0;
    uint32_t transfersDenied = 0;
    uint32_t grantsSent = 0;
    uint32_t grantsReceived = 0;
    uint32_t dupesBlocked = 0;
    uint32_t rateLimited = 0;
    uint32_t rollbacks = 0;
    uint32_t propertiesSynced = 0;
    uint32_t invitesSent = 0;
    uint32_t invitesReceived = 0;
    uint32_t invitesAccepted = 0;
    uint32_t itemsSent = 0;
    uint32_t itemsReceived = 0;
    uint32_t itemsDenied = 0;
    uint32_t itemsUsed = 0;
    uint16_t localPropertyCount = 0;
    uint16_t peerPropertyCount = 0;
    uint8_t localGarageCount = 0;
    uint16_t localItemCount = 0;
    uint32_t eventsIn = 0;
    uint32_t eventsOut = 0;
    bool profileDirty = false;
};

// Pure-core state machine for S7.1 + S7.6 + S7.7.
class EconomySync {
public:
    static constexpr uint32_t kRateWindowMs = 10000;
    static constexpr uint32_t kMaxTransfersPerWindow = 6;
    static constexpr uint32_t kTxTimeoutMs = 8000;
    static constexpr uint32_t kInviteExpiryMs = 30000;
    static constexpr size_t kDedupRingSize = 64;

    explicit EconomySync(bool host = true);

    void reset(bool host, uint32_t now);
    void configure(const EconomyConfig& cfg);
    const EconomyConfig& config() const { return cfg_; }
    bool isHost() const { return host_; }

    // Profile loading/export (S7.1 Guest co-op profile + S7.6 properties/garages + S7.7 inventory).
    void loadProfile(const CoopProfile& profile);
    CoopProfile exportProfile(uint64_t savedAtUnix = 0) const;
    bool profileDirty() const { return profileDirty_; }
    void clearProfileDirty() { profileDirty_ = false; }

    // Local cash observation (from game wallet) & profile fields.
    void setLocalCash(int64_t cash);
    int64_t localCash() const { return localCash_; }
    int64_t peerCash() const { return peerCash_; }
    void setOutfitHash(uint32_t hash);
    void setWeaponLoadout(const std::vector<WeaponLoadoutSlot>& weapons);

    // S7.1 Cash operations.
    bool sendCashTransfer(uint32_t amount, uint32_t now, EconomyDenyReason* outDeny = nullptr);
    bool sendCashGrant(uint32_t amount, CashGrantSource source, uint32_t now, EconomyDenyReason* outDeny = nullptr);
    void queueProfileDigest(uint32_t now);

    // S7.6 Property & garage operations.
    bool registerProperty(const PropertyRecord& prop, uint32_t now);
    bool setPropertyAccess(uint32_t propertyId, PropertyAccess access, bool applyToAll, uint32_t now);
    bool sendPropertySnapshot(uint32_t now);
    bool sendPropertyInvite(uint32_t propertyId, uint32_t now, EconomyDenyReason* outDeny = nullptr);
    bool replyPropertyInvite(bool accept, uint32_t now, PropertyRecord* outAcceptedProp = nullptr);
    bool canPartnerEnter(uint32_t propertyId) const;
    bool setGarageVehicle(const GarageVehicleSlot& slot);
    bool removeGarageVehicle(uint8_t slotIndex);
    const std::vector<PropertyRecord>& properties() const { return properties_; }
    const std::vector<GarageVehicleSlot>& garageVehicles() const { return garageVehicles_; }
    const PendingPropertyInvite& pendingInvite() const { return pendingInvite_; }

    // S7.7 Inventory operations.
    bool addLocalItem(ItemKind kind, uint32_t itemHash, uint16_t qty);
    bool consumeLocalItem(ItemKind kind, uint32_t itemHash, uint16_t qty);
    uint16_t itemCount(ItemKind kind, uint32_t itemHash = 0) const;
    bool sendItemTransfer(ItemKind kind, uint32_t itemHash, uint16_t qty, ItemTransferMode mode, Vec3 pos,
                          uint32_t now, EconomyDenyReason* outDeny = nullptr);
    const std::vector<InventorySlot>& inventory() const { return inventory_; }

    // Event & tick processing.
    bool onEvent(const EconomyEvent& ev, uint32_t now, PropertyRecord* outAcceptedInvite = nullptr);
    void tick(uint32_t now);

    // Drain outgoing Ev::Economy wire events & pending local wallet cash deltas.
    std::vector<EconomyEvent> drainOutgoing();
    std::vector<CashDeltaRequest> drainCashDeltas();

    EconomyStats stats() const;

    // Deterministic property ID helper for dynamic interiors/entrances.
    static uint32_t makePropertyId(int32_t interiorId, Vec3 entrancePos);

private:
    struct PendingCashTx {
        uint32_t txId = 0;
        uint32_t amount = 0;
        uint32_t sentAtMs = 0;
    };
    struct PendingItemTx {
        uint32_t txId = 0;
        uint32_t itemHash = 0;
        ItemKind kind = ItemKind::Custom;
        uint16_t quantity = 0;
        uint32_t sentAtMs = 0;
    };

    bool checkRateLimit(uint32_t now);
    bool rememberDedup(uint32_t txId);
    uint32_t nextTxId();
    bool hasSpaceForItem(uint32_t itemHash, ItemKind kind, uint16_t qty) const;
    void queueOutgoing(const EconomyEvent& ev);
    void pruneTimeouts(uint32_t now);

    bool host_ = true;
    EconomyConfig cfg_{};
    uint32_t txSeq_ = 1;
    uint32_t inviteSeq_ = 1;

    int64_t localCash_ = 0;
    int64_t peerCash_ = -1;
    std::string roleTag_ = "guest";
    uint32_t outfitHash_ = 0;
    std::vector<WeaponLoadoutSlot> weapons_;
    std::vector<GarageVehicleSlot> garageVehicles_;
    std::vector<PropertyRecord> properties_;
    std::vector<InventorySlot> inventory_;
    bool profileDirty_ = false;

    uint16_t peerPropertyCount_ = 0;
    PendingPropertyInvite pendingInvite_{};

    std::deque<uint32_t> rateHistory_;
    std::array<uint32_t, kDedupRingSize> dedupRing_{};
    size_t dedupHead_ = 0;
    size_t dedupCount_ = 0;

    std::vector<PendingCashTx> pendingCashTx_;
    std::vector<PendingItemTx> pendingItemTx_;
    std::vector<EconomyEvent> outbox_;
    std::vector<CashDeltaRequest> cashDeltas_;
    EconomyStats stats_{};
};

}  // namespace luzlink
