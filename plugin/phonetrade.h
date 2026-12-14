// LuzLink plugin (S15): Script-fiber controller for In-Game Smartphone, BuckMe Co-op & Cross-Save Trade Bridge.
// Runs strictly on the game script fiber:
// - Polls native phone state + read-only g_uiBindingRoots (UiHomeScreenApp / UiPaymentApp) in < 0.05 ms.
// - Projects 3D phone prop / right hand screen coordinates for seamless in-phone luzui viewport anchoring.
// - Executes O(1) BuckMe (bank_checking) & Pocket cash split reads/writes via LuzHook exports + safe fallbacks.
// - Scans holstered & equipped weapons + all attachments/tints via [0x0AAD44E0]-safe Plain-POD natives.
// - Manages atomic anti-dupe Escrow + persistent phonetrade_ledger.bin recovery + async non-blocking weapon grants.
// - Optionally triggers LuzMenu (F2) via GetProcAddress("luzMenuToggle") with zero hard dependency.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

#include "game.h"
#include "luzlink/phonetrade.h"

namespace luzlink::game {

struct PhoneTradeFiberContext {
    bool connected = false;
    bool localValid = false;
    Entity me{};
    Vec3 localPos{};
    bool sameVehicle = false;
    bool partnerValid = false;
    float partnerDistM = -1.f;
    bool f4CardOpen = false;
    bool chatOpen = false;
};

class PhoneTradeController {
public:
    using NotifyFn = std::function<void(const std::string& text, bool popup, int tone)>;
    using PostFn = std::function<void(std::vector<uint8_t> packet)>;

    void load(const std::wstring& dir, const std::wstring& iniPath, bool german);
    void reset();
    void newPeer(uint64_t sessionSalt);
    void onDisconnect(Entity me, uint32_t now, const NotifyFn& notify);

    const PhoneTradeConfig& config() const { return engine_.config(); }
    const PhoneTradeStats& stats() const { return engine_.stats(); }
    const PhoneTradeView& view() const { return view_; }
    bool appOpen() const { return appOpen_; }

    // Settings (persisted to [phonetrade] in LuzLink.ini).
    void setEnabled(bool on);
    void setNativeTiles(bool on);
    void setBuckMePrompt(bool on);
    void setLuzMenuTile(bool on);
    void setMaxHandoverDist(float distM);
    void setEscrowTimeoutSec(uint32_t sec);
    void setMaxCashTx(uint32_t maxCash);
    void setZeroBankFallback(bool on);

    // UI / phone navigation triggers (from render thread commands or hotkeys).
    void openApp(uint8_t tab, Entity me, uint32_t now);
    void closeApp();
    void toggleApp(uint8_t tab, Entity me, uint32_t now);
    void setActiveTab(uint8_t tab);
    void toggleLuzMenu(const NotifyFn& notify);

    // Trade operations initiated from the smartphone app or F4 menu.
    void sendCash(const PostFn& post, bool connected, Entity me, bool buckMeBank, uint32_t amount,
                  const std::string& note, float partnerDistM, bool sameVehicle, uint32_t now, const NotifyFn& notify);
    void sendWeapon(const PostFn& post, bool connected, Entity me, uint32_t weaponHash, float partnerDistM,
                    bool sameVehicle, uint32_t now, const NotifyFn& notify);
    void sendAmmo(const PostFn& post, bool connected, Entity me, uint32_t ammoTypeHash, uint16_t count,
                  float partnerDistM, bool sameVehicle, uint32_t now, const NotifyFn& notify);
    void acceptOffer(const PostFn& post, Entity me, uint64_t txId, uint32_t now, const NotifyFn& notify);
    void declineOffer(const PostFn& post, uint64_t txId, uint32_t now, const NotifyFn& notify);
    void cancelOutgoing(const PostFn& post, Entity me, uint64_t txId, uint32_t now, const NotifyFn& notify);

    // Incoming Ev::PhoneTrade (34) handler & per-frame script fiber tick (runs OUTSIDE netLock_!).
    void onEvent(const std::vector<uint8_t>& message, const PostFn& post, Entity me, float partnerDistM,
                 bool sameVehicle, uint32_t now, const NotifyFn& notify);
    void tick(const PostFn& post, const PhoneTradeFiberContext& ctx, uint32_t now, const NotifyFn& notify);

private:
    struct PendingWeaponApply {
        uint64_t txId = 0;
        bool isIncoming = false;  // true -> send Accept/Decline when done; false -> sender rollback
        PhoneWeaponPayload weapon{};
        uint32_t startedAtMs = 0;
        uint8_t stage = 0;  // 0 = giveWeapon queued, 1 = waiting equip/attachments/ammo
    };

    void writeIniInt(const wchar_t* key, int val) const;
    void writeIniFloat(const wchar_t* key, float val) const;
    void persistLedgerIfDirty();
    void tryRecoverLedger(Entity me, uint32_t now, const NotifyFn& notify);

    void pollPhoneState(Entity me, uint32_t now);
    void updatePhoneProjection3D(Entity me, uint32_t now);
    void pollNativeUiBridge(Entity me, uint32_t now);
    void refreshBalances(Entity me, uint32_t now, bool force);
    void refreshLocalInventory(Entity me, uint32_t now, bool force);
    void refreshLuzMenuPresence(uint32_t now, bool force);
    void processPendingWeaponApplies(const PostFn& post, Entity me, uint32_t now, const NotifyFn& notify);
    void executeActions(const std::vector<PhoneTradeAction>& actions, const PostFn& post, Entity me, uint32_t now,
                        const NotifyFn& notify);
    void postEvents(const PostFn& post, const std::vector<PhoneTradeEvent>& events);
    void setStatus(const std::string& text, bool err, uint32_t now);
    void rebuildView(const PhoneTradeFiberContext* ctx);

    // Low-level verified game operations (never hold netLock_ across any WAIT!).
    bool debitLocalWeapon(Entity me, uint32_t weaponHash, PhoneWeaponPayload& outSnapshot);
    bool debitLocalAmmo(Entity me, uint32_t ammoTypeHash, uint16_t count);
    bool creditLocalAmmo(Entity me, uint32_t ammoTypeHash, uint16_t count);
    bool creditLocalCash(bool buckMeBank, uint32_t amount, bool& outUsedPocketFallback);
    bool debitLocalCash(bool buckMeBank, uint32_t amount);

    std::wstring dir_;
    std::wstring ini_;
    std::wstring ledgerPath_;
    bool german_ = true;
    bool ledgerRecovered_ = false;
    bool gxtLabelsSet_ = false;

    PhoneTradeEngine engine_;
    PhoneTradeView view_{};

    bool appOpen_ = false;
    uint8_t activeTab_ = 0;
    bool phoneActive_ = false;
    int32_t phoneState_ = 0;
    bool homeScreenActive_ = false;
    bool buckMeActive_ = false;
    bool hasScreenRect_ = false;
    bool hasWorldQuad_ = false;
    bool phoneQuadFromProp_ = false;
    Vec3 worldCorners_[4]{};
    float phoneX0_ = 0.36f, phoneY0_ = 0.14f, phoneX1_ = 0.60f, phoneY1_ = 0.91f;
    uint8_t clockHour_ = 12;
    uint8_t clockMinute_ = 0;

    bool nativeVmTiles_ = false;
    bool buckMePartnerInjected_ = false;
    int32_t focusedTileIdx_ = -1;
    uint32_t loggedGeomMask_ = 0;
    uint64_t cachedPhoneModel_ = 0;
    Vec3 cachedPhoneMin_{}, cachedPhoneMax_{};
    bool hasCachedPhoneDims_ = false;

    bool hasPocket_ = false;
    bool hasBank_ = false;
    int64_t pocketCash_ = 0;
    int64_t bankCash_ = 0;

    bool luzMenuAvail_ = false;
    bool luzMenuOpen_ = false;
    uint32_t nextPhonePollAt_ = 0;
    uint32_t nextBalanceAt_ = 0;
    uint32_t nextInvScanAt_ = 0;
    uint32_t nextLuzMenuCheckAt_ = 0;
    uint32_t nextStatusSyncAt_ = 0;
    bool lastSentPhoneOpen_ = false;
    bool lastSentBuckMeOpen_ = false;

    std::vector<LocalWeaponEntry> localWeapons_;
    std::vector<LocalAmmoEntry> localAmmo_;
    std::deque<PendingWeaponApply> pendingWeaponApplies_;
    AsyncGive give_;  // the weapon of the job in front, on its way

    std::string lastStatusText_;
    bool lastStatusErr_ = false;
    uint32_t lastStatusAt_ = 0;
};

}  // namespace luzlink::game
