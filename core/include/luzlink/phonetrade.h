// LuzLink core (S15): In-Game Smartphone, BuckMe Co-op & Cross-Save Trade Bridge.
// Pure C++20 protocol, bounds-checked wire codec on reserved Ev::PhoneTrade = 34, anti-dupe escrow state machine,
// persistent crash-recovery ledger (CRC32), distance & rate-limit guards, and render-thread UI snapshots.
// Zero <windows.h>, zero game calls — fully tested offline in tests/coretest.cpp & tools/fakepeer.cpp.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

// Verified GTA VI 1.0.2.1 currency & fwui binding hashes (docs/research/handy.md & ysc-natives-1.0.2.1.md).
constexpr uint32_t kPhoneCashItemHash = 0x7C407083u;       // joaat("currency_cash")
constexpr uint32_t kPhoneSlotPocketHash = 0xA20ABAC2u;     // joaat("pocket") — green HUD carried cash
constexpr uint32_t kPhoneSlotPocketLegacyHash = 0x7B78A969u; // legacy alias accepted for backwards compatibility
constexpr uint32_t kPhoneSlotBankHash = 0x33D93B8Cu;       // joaat("bank_checking") — purple BuckMe balance
constexpr uint32_t kPhoneToastBuckMeHash = 0x3EB4E114u;    // joaat("buckme")
constexpr uint32_t kPhoneToastPocketHash = 0xA20ABAC2u;    // joaat("pocket")

// Case-sensitive JOAAT32 keys in fwui g_uiBindingRoots (game + 0x09E24948).
constexpr uint32_t kUiHomeScreenAppHash = 0x5AF9E133u;     // UiHomeScreenApp
constexpr uint32_t kUiPaymentAppHash = 0xAFA5C049u;        // UiPaymentApp (BuckMe)
constexpr uint32_t kUiCellphoneBaseHash = 0xDBC891B6u;     // UiCellphoneApplicationBase
constexpr uint32_t kUiTextureDisplayOnlyHash = 0xBD2DBF14u;// UiTextureDisplayOnly

// Protocol & safety limits.
constexpr uint32_t kPhoneTradeMaxCashCap = 10000000u;
constexpr uint32_t kPhoneTradeDefaultMaxCash = 1000000u;
constexpr size_t kPhoneTradeMaxAttachments = 12u;
constexpr uint16_t kPhoneTradeMaxAmmoQty = 9999u;
constexpr size_t kPhoneTradeMaxNoteBytes = 48u;
constexpr size_t kPhoneTradeMaxPending = 16u;
constexpr size_t kPhoneTradeMaxHistory = 32u;
constexpr size_t kPhoneTradeSeenRing = 256u;
constexpr size_t kPhoneTradeWireMaxBytes = 192u;
constexpr uint32_t kPhoneTradeRateMinGapMs = 500u;
constexpr uint32_t kPhoneTradeRateWindowMs = 10000u;
constexpr uint8_t kPhoneTradeMaxPerWindow = 8u;
constexpr float kPhoneTradeDefaultHandoverDistM = 6.0f;
constexpr uint32_t kPhoneTradeDefaultTimeoutSec = 45u;
constexpr uint32_t kPhoneTradeMinTimeoutSec = 5u;
constexpr uint32_t kPhoneTradeMaxTimeoutSec = 300u;

// Reliable sub-ops on reserved Ev::PhoneTrade = 34 (docs/richtlinien.md §2.2).
enum class PhoneTradeOp : uint8_t {
    Offer = 1,       // Sender -> Receiver: escrowed money / weapon+attachments / ammo
    Accept = 2,      // Receiver -> Sender: applied cleanly (commits sender's escrow)
    Decline = 3,     // Receiver -> Sender: declined or failed (triggers sender rollback)
    Cancel = 4,      // Sender -> Receiver: cancelled or timed out before commit
    StatusSync = 5,  // Lightweight peer phone status (phone open / BuckMe open)
};

enum class PhoneTradeKind : uint8_t {
    None = 0,
    BuckMeBank = 1,  // Map-wide BuckMe checking transfer (bank_checking, instant credit)
    PocketCash = 2,  // Hand-to-hand cash (pocket, near-range unless max_handover_dist_m=0, instant credit)
    Weapon = 3,      // Full weapon + attachments + tint + clip & reserve ammo (receiver confirmation)
    Ammo = 4,        // Standalone ammunition by ammoTypeHash + count (receiver confirmation)
};

enum class PhoneTradeReason : uint8_t {
    None = 0,
    Disabled = 1,
    RateLimited = 2,
    DuplicateTx = 3,
    InvalidPayload = 4,
    TooFar = 5,
    InsufficientFunds = 6,
    ItemNotOwned = 7,
    EscrowFull = 8,
    Timeout = 9,
    UserDeclined = 10,
    ApplyFailed = 11,
    Disconnected = 12,
    ZeroBankPocketFallback = 13,
    CancelledBySender = 14,
};

constexpr uint8_t kPhoneFlagInstant = 0x01u;
constexpr uint8_t kPhoneFlagPocketFallback = 0x02u;
constexpr uint8_t kPhoneFlagSameVehicle = 0x04u;
constexpr uint8_t kPhoneFlagPhoneOpen = 0x08u;
constexpr uint8_t kPhoneFlagBuckMeOpen = 0x10u;
constexpr uint8_t kPhoneFlagValidMask = 0x1Fu;

const char* phoneTradeOpName(PhoneTradeOp op);
const char* phoneTradeKindName(PhoneTradeKind k, bool german = false);
const char* phoneTradeReasonText(PhoneTradeReason r, bool german = false);

// Weapon snapshot for cross-save transfer (read via GET_PED_WEAPON_GUID_AT_ATTACH_POINT + _INVENTORY_GET_INVENTORY_ITEM_CHILD).
struct PhoneWeaponPayload {
    uint32_t weaponHash = 0;
    uint32_t ammoTypeHash = 0;
    uint16_t reserveAmmo = 0;
    uint16_t clipAmmo = 0;
    uint8_t tintIndex = 0;
    std::vector<uint32_t> attachments;  // up to kPhoneTradeMaxAttachments component item hashes

    bool operator==(const PhoneWeaponPayload&) const = default;
};

struct PhoneTradeEvent {
    PhoneTradeOp op = PhoneTradeOp::Offer;
    PhoneTradeKind kind = PhoneTradeKind::None;
    PhoneTradeReason reason = PhoneTradeReason::None;
    uint8_t flags = 0;
    uint64_t txId = 0;
    uint32_t cashAmount = 0;
    uint32_t ammoTypeHash = 0;
    uint16_t ammoCount = 0;
    PhoneWeaponPayload weapon{};
    std::string note;  // UTF-8 memo (<= kPhoneTradeMaxNoteBytes)

    bool operator==(const PhoneTradeEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const PhoneTradeEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, PhoneTradeEvent& out);

// INI [phonetrade] settings (docs/richtlinien.md §2.4 & docs/handy-bruecke.md).
struct PhoneTradeConfig {
    bool enabled = true;                      // [phonetrade] enabled=1
    bool nativeTiles = true;                  // [phonetrade] native_tiles=1 (3D Homescreen tiles LuzLink + LuzMenu)
    bool buckMePrompt = true;                 // [phonetrade] buckme_prompt=1 (context trigger inside native BuckMe)
    bool luzMenuTile = true;                  // [phonetrade] luzmenu_tile=1 (2nd tile when LuzMenu.asi is loaded)
    float maxHandoverDistM = kPhoneTradeDefaultHandoverDistM;  // [phonetrade] max_handover_dist_m=6.0 (0 = everywhere)
    uint32_t escrowTimeoutSec = kPhoneTradeDefaultTimeoutSec;  // [phonetrade] escrow_timeout_sec=45
    uint32_t maxCashTx = kPhoneTradeDefaultMaxCash;            // [phonetrade] max_cash_tx=1000000
    bool allowZeroBankPocketFallback = true;  // [phonetrade] zero_bank_pocket_fallback=1
    bool german = true;
};

struct PhoneTradeRequest {
    PhoneTradeKind kind = PhoneTradeKind::BuckMeBank;
    uint32_t cashAmount = 0;
    PhoneWeaponPayload weapon{};
    uint32_t ammoTypeHash = 0;
    uint16_t ammoCount = 0;
    std::string note;
};

enum class EscrowState : uint8_t {
    PendingDebit = 0,
    InFlight = 1,
    Committed = 2,
    RolledBack = 3,
};

struct EscrowEntry {
    uint64_t txId = 0;
    PhoneTradeKind kind = PhoneTradeKind::None;
    EscrowState state = EscrowState::PendingDebit;
    uint32_t createdAtMs = 0;
    uint32_t cashAmount = 0;
    PhoneWeaponPayload weapon{};
    uint32_t ammoTypeHash = 0;
    uint16_t ammoCount = 0;
    std::string note;
};

struct IncomingOffer {
    uint64_t txId = 0;
    PhoneTradeKind kind = PhoneTradeKind::None;
    uint8_t flags = 0;
    uint32_t receivedAtMs = 0;
    uint32_t cashAmount = 0;
    PhoneWeaponPayload weapon{};
    uint32_t ammoTypeHash = 0;
    uint16_t ammoCount = 0;
    std::string note;
    bool applying = false;
};

struct PhoneTradeHistoryItem {
    uint64_t txId = 0;
    PhoneTradeKind kind = PhoneTradeKind::None;
    PhoneTradeReason reason = PhoneTradeReason::None;
    bool outgoing = false;
    bool ok = false;
    bool pocketFallback = false;
    uint32_t atMs = 0;
    uint32_t cashAmount = 0;
    uint32_t itemHash = 0;  // weaponHash or ammoTypeHash
    uint16_t qty = 0;
    std::string note;
};

struct PhoneTradeStats {
    uint32_t eventsOut = 0;
    uint32_t eventsIn = 0;
    uint32_t offersSent = 0;
    uint32_t offersRecv = 0;
    uint32_t commitsOut = 0;
    uint32_t commitsIn = 0;
    uint32_t declinesOut = 0;
    uint32_t declinesIn = 0;
    uint32_t rollbacks = 0;
    uint32_t timeouts = 0;
    uint32_t pocketFallbacks = 0;
    uint32_t duplicatesBlocked = 0;
    uint32_t badPackets = 0;
    uint32_t ledgerRecoveries = 0;
};

// Action returned to the plugin fiber when a rollback or immediate incoming credit must be applied to the game.
struct PhoneTradeAction {
    enum class Type : uint8_t {
        None = 0,
        ApplyIncomingCash = 1,
        ApplyIncomingWeapon = 2,
        ApplyIncomingAmmo = 3,
        RollbackOutgoingCash = 4,
        RollbackOutgoingWeapon = 5,
        RollbackOutgoingAmmo = 6,
    };
    Type type = Type::None;
    uint64_t txId = 0;
    PhoneTradeKind kind = PhoneTradeKind::None;
    PhoneTradeReason reason = PhoneTradeReason::None;
    uint32_t cashAmount = 0;
    PhoneWeaponPayload weapon{};
    uint32_t ammoTypeHash = 0;
    uint16_t ammoCount = 0;
    std::string note;
};

// Local weapon inventory item published to the smartphone UI (Tab 2).
struct LocalWeaponEntry {
    uint32_t weaponHash = 0;
    uint32_t ammoTypeHash = 0;
    uint16_t reserveAmmo = 0;
    uint16_t clipAmmo = 0;
    uint8_t attachPoint = 0;
    uint8_t tintIndex = 0;
    bool equipped = false;
    std::vector<uint32_t> attachments;
    std::string displayName;
};

// Local standalone ammo entry published to the smartphone UI (Tab 2).
struct LocalAmmoEntry {
    uint32_t ammoTypeHash = 0;
    uint16_t count = 0;
    std::string displayName;
};

// Live snapshot copied into immutable View for the luzui render thread (zero game calls on render thread!).
struct PhoneTradeView {
    bool enabled = true;
    bool nativeTiles = true;
    bool buckMePrompt = true;
    bool luzMenuTile = true;
    bool luzMenuAvailable = false;
    bool luzMenuOpen = false;
    float maxHandoverDistM = kPhoneTradeDefaultHandoverDistM;
    uint32_t escrowTimeoutSec = kPhoneTradeDefaultTimeoutSec;
    uint32_t maxCashTx = kPhoneTradeDefaultMaxCash;
    bool allowZeroBankPocketFallback = true;

    // Live phone / BuckMe state from script fiber + g_uiBindingRoots.
    bool phoneActive = false;
    int32_t phoneState = 0;
    bool homeScreenActive = false;
    bool buckMeActive = false;
    bool appOpen = false;          // our luzui smartphone app is currently open
    uint8_t activeTab = 0;         // 0 BuckMe Co-op, 1 Weapons & Ammo, 2 Partner & Menus
    bool tilesInjected = false;    // true when Row-4 homescreen tiles (native VM or in-phone fallback) are active
    bool nativeVmTiles = false;    // true when native UiHomeScreenApp._homeScreenDynamicAppList injection succeeded
    bool buckMePartnerInjected = false; // true when native UiPaymentApp._payees injection succeeded
    int32_t focusedTileIdx = -1;   // native UiHomeScreenApp._focusedIndex (-1 unknown)
    int32_t luzLinkTileIdx = -1;
    int32_t luzMenuTileIdx = -1;
    bool hasScreenRect = false;    // projected 3D phone display bounds (normalized 0..1)
    bool hasWorldQuad = false;     // true when worldCorners[] can be re-projected live on D2D1 render thread
    bool phoneQuadFromProp = false;// true = physical 3D phone prop, false = bone/viewport fallback
    Vec3 worldCorners[4]{};        // TL, TR, BR, BL corners of the physical phone glass screen
    float phoneX0 = 0.36f, phoneY0 = 0.14f, phoneX1 = 0.60f, phoneY1 = 0.91f;
    uint8_t clockHour = 12;
    uint8_t clockMinute = 0;

    // Cash balances (O(1) split).
    bool hasPocket = false;
    bool hasBank = false;
    int64_t pocketCash = 0;
    int64_t bankCash = 0;

    // Partner proximity / status.
    bool partnerConnected = false;
    bool sameVehicle = false;
    float partnerDistM = -1.f;
    bool peerPhoneOpen = false;
    bool peerBuckMeOpen = false;
    uint32_t unreadBadgeCount = 0;
    uint32_t pendingOutgoingCount = 0;

    std::vector<LocalWeaponEntry> localWeapons;
    std::vector<LocalAmmoEntry> localAmmo;
    std::vector<IncomingOffer> incomingOffers;
    std::vector<EscrowEntry> outgoingEscrows;
    std::vector<PhoneTradeHistoryItem> history;
    std::string lastStatusText;
    bool lastStatusError = false;
    uint32_t lastStatusAtMs = 0;
    PhoneTradeStats stats{};
};

// Utility: sanitize UTF-8 note string (strips control chars, truncates safely to <= kPhoneTradeMaxNoteBytes).
std::string sanitizePhoneNote(const std::string& raw);

// Utility: check if a trade kind is allowed at the given partner distance & vehicle state.
bool phoneTradeDistanceOk(PhoneTradeKind kind, float maxHandoverDistM, float partnerDistM, bool sameVehicle);

// Utility: human-readable weapon/ammo name for common GTA VI / RAGE weapon & ammo hashes.
std::string phoneWeaponDisplayName(uint32_t hash, bool german = false);
std::string phoneAmmoDisplayName(uint32_t ammoTypeHash, bool german = false);

// Persistent binary escrow ledger codec (magic "LZPT", v1, CRC32).
std::vector<uint8_t> encodeEscrowLedger(const std::vector<EscrowEntry>& entries);
bool decodeEscrowLedger(const std::vector<uint8_t>& bytes, std::vector<EscrowEntry>& out);

class PhoneTradeEngine {
public:
    void reset(uint64_t sessionSalt = 1);
    void configure(const PhoneTradeConfig& cfg);
    const PhoneTradeConfig& config() const { return cfg_; }
    const PhoneTradeStats& stats() const { return stats_; }

    // Startup crash-recovery: converts persisted InFlight escrows into sender rollback actions.
    std::vector<PhoneTradeAction> recoverFromLedger(const std::vector<uint8_t>& ledgerBytes, uint32_t nowMs);
    std::vector<uint8_t> serializeActiveLedger() const;
    bool ledgerDirty() const { return ledgerDirty_; }
    void clearLedgerDirty() { ledgerDirty_ = false; }

    // Step 1 (Sender): validate request, distance, rate-limit & allocate pending escrow.
    // Returns txId (> 0) on success; plugin must then debit local cash/weapon/ammo and call either
    // markOutgoingDebited(txId) or abortOutgoingDebit(txId).
    uint64_t beginOutgoing(uint32_t nowMs, const PhoneTradeRequest& req, float partnerDistM, bool sameVehicle,
                           PhoneTradeReason* outReason = nullptr);
    bool markOutgoingDebited(uint64_t txId, uint32_t nowMs, bool sameVehicle, PhoneTradeEvent& outOffer);
    void abortOutgoingDebit(uint64_t txId);
    bool cancelOutgoing(uint64_t txId, uint32_t nowMs, PhoneTradeEvent& outCancel, PhoneTradeAction& outRollback);

    // Incoming wire event from partner over Ev::PhoneTrade = 34.
    // Populates outReplies (Accept/Decline) and outActions (instant cash credit / sender rollback).
    void onRemoteEvent(uint32_t nowMs, const PhoneTradeEvent& ev, float partnerDistM, bool sameVehicle,
                       std::vector<PhoneTradeEvent>& outReplies, std::vector<PhoneTradeAction>& outActions);

    // Receiver UI decisions on pending Weapon / Ammo offers.
    bool beginAcceptIncoming(uint64_t txId, uint32_t nowMs, PhoneTradeAction& outAction,
                             PhoneTradeReason* outReason = nullptr);
    bool declineIncoming(uint64_t txId, uint32_t nowMs, PhoneTradeEvent& outDecline);

    // Plugin callback once ApplyIncomingCash / Weapon / Ammo finishes on the script fiber.
    bool completeIncomingApply(uint64_t txId, uint32_t nowMs, bool ok, bool usedPocketFallback,
                               PhoneTradeReason failReason, PhoneTradeEvent& outReply);

    // Periodic timer (wrap-safe): expires timed-out outgoing escrows & stale incoming offers.
    void tick(uint32_t nowMs, std::vector<PhoneTradeEvent>& outWire, std::vector<PhoneTradeAction>& outRollbacks);

    // Session ended / partner disconnected: rolls back every un-committed InFlight outgoing escrow safely.
    void onDisconnect(uint32_t nowMs, std::vector<PhoneTradeAction>& outRollbacks);

    // Mark bad wire decode for diagnostics.
    void noteBadPacket() { ++stats_.badPackets; }
    void clearUnreadBadges() { unreadBadges_ = 0; }

    // Read-only state for UI & tests.
    uint32_t unreadBadges() const { return unreadBadges_; }
    bool peerPhoneOpen() const { return peerPhoneOpen_; }
    bool peerBuckMeOpen() const { return peerBuckMeOpen_; }
    const std::vector<EscrowEntry>& outgoingEscrows() const { return outgoing_; }
    const std::vector<IncomingOffer>& incomingOffers() const { return incoming_; }
    const std::deque<PhoneTradeHistoryItem>& history() const { return history_; }

private:
    bool rateAllow(uint32_t nowMs);
    bool isSeenTx(uint64_t txId) const;
    void markSeenTx(uint64_t txId, bool accepted, bool pocketFallback);
    bool findSeenTx(uint64_t txId, bool& accepted, bool& pocketFallback) const;
    void pushHistory(const PhoneTradeHistoryItem& item);
    PhoneTradeAction makeRollback(const EscrowEntry& e, PhoneTradeReason reason) const;

    struct SeenTx {
        uint64_t txId = 0;
        bool accepted = false;
        bool pocketFallback = false;
    };

    PhoneTradeConfig cfg_{};
    PhoneTradeStats stats_{};
    uint64_t salt_ = 1;
    uint32_t nextSeq_ = 1;
    uint32_t lastSendMs_ = 0;
    bool haveSend_ = false;
    std::deque<uint32_t> sendWindow_;
    std::vector<EscrowEntry> outgoing_;
    std::vector<IncomingOffer> incoming_;
    std::deque<SeenTx> seen_;
    std::deque<PhoneTradeHistoryItem> history_;
    uint32_t unreadBadges_ = 0;
    bool peerPhoneOpen_ = false;
    bool peerBuckMeOpen_ = false;
    bool ledgerDirty_ = false;
};

}  // namespace luzlink
