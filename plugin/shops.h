// LuzLink plugin: S7.2 (shops & F4 fallback), S7.5 (workshops & live repair/wash/tuning) and
// S7.6 (safehouses, partner invites, cooperative sleep & 4-slot personal garage).
// Runs exclusively in the script fiber within the < 1.0 ms frame budget; rides on Ev::Economy = 24 (ops 20..29).
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/shops.h"
#include "shared.h"

namespace luzlink::game {

class ShopController {
public:
    using NotifyFn = std::function<void(const std::string& en, const std::string& de, int tone)>;
    using FlyToFn = std::function<bool(Vec3 targetPos)>;

    struct Info {
        ShopConfig config;
        ShopStats stats;
        bool cashSdkAvailable = false;
        int64_t lastWalletCash = -1;
        int64_t pendingCashDelta = 0;
        std::array<bool, kShopGarageSlots> garageOccupied{};
        std::array<std::string, kShopGarageSlots> garageLabels{};
        uint8_t activeGarageSlot = 0;
    };

    void load(const std::wstring& dir, const std::wstring& iniPath);
    void reset(bool host, uint32_t now);

    const ShopConfig& config() const { return cfg_; }
    void setShopsEnabled(bool on, const std::wstring& iniPath);
    void setWeaponModsEnabled(bool on, const std::wstring& iniPath);
    void setWorkshopsEnabled(bool on, const std::wstring& iniPath);
    void setSafehousesEnabled(bool on, const std::wstring& iniPath);
    void setRealCash(bool on, const std::wstring& iniPath);

    // S7.2 & S7.4 F4 fallback shop actions (for F8 resilience when story shop scripts reject S2.1 guest bodies).
    bool buyFallbackSnack(uint32_t now, const NotifyFn& notify = {});
    bool buyFallbackAmmo(uint32_t now, const NotifyFn& notify = {});
    bool buyFallbackArmour(uint32_t now, const NotifyFn& notify = {});

    // S7.5 F4 fallback workshop actions (repair / wash shared vehicle + instant sync to partner).
    bool repairCurrentVehicle(SharedWorld& shared, uint32_t now, const NotifyFn& notify = {});
    bool washCurrentVehicle(SharedWorld& shared, uint32_t now, const NotifyFn& notify = {});

    // S7.6 Safehouse invite, cooperative sleep (+6 h) & 4-slot garage actions.
    bool invitePartnerToSafehouse(uint32_t now, const NotifyFn& notify = {});
    bool acceptSafehouseInvite(const FlyToFn& flyTo, const NotifyFn& notify = {});
    bool toggleSleepRequest(uint8_t hours, uint32_t now, const NotifyFn& notify = {});
    bool saveGarageSlot(uint8_t slot, SharedWorld& shared, const NotifyFn& notify = {});
    bool summonGarageSlot(uint8_t slot, SharedWorld& shared, Link* evictLink, uint32_t now,
                          const NotifyFn& notify = {});
    void cycleActiveGarageSlot();

    bool onEvent(const ShopEvent& ev, uint32_t now);
    bool onWeaponModsEvent(const WeaponModsEvent& ev, uint32_t now);
    void tick(Link& link, SharedWorld& shared, uint32_t now, Entity puppet, bool suspended,
              const NotifyFn& notify = {});

    Info info(uint32_t now = 0) const;

private:
    static int64_t readWalletCash(Entity me);
    static void readWeaponObjectComponents(Entity weapObj, std::vector<uint32_t>& out);
    static void readWeaponInventoryComponents(Entity ped, uint32_t weaponHash, std::vector<uint32_t>& out);
    static void applyWeaponObjectComponents(Entity weapObj, const std::vector<uint32_t>& desiredComps,
                                            const std::vector<uint32_t>& currentComps,
                                            const std::vector<uint32_t>& prevAppliedComps, bool flashlightOn);
    bool chargeFallbackCost(Entity me, int32_t cost, bool& paidRealCash, const NotifyFn& notify);
    void flushPendingCash(Entity me, uint32_t now);
    bool loadGarageFromDisk();
    bool saveGarageToDisk() const;
    void applyWorkshopCommand(const WorkshopApplyCommand& cmd, const SharedWorld& shared) const;

    std::wstring garagePath_;
    ShopConfig cfg_{};
    ShopSync sync_{true};
    bool host_ = true;

    std::array<GarageSlot, kShopGarageSlots> garage_{};
    uint8_t activeGarageSlot_ = 0;

    int64_t pendingCashDelta_ = 0;
    int64_t lastWalletCash_ = -1;
    bool haveLastWallet_ = false;
    uint32_t nextCashRetryAt_ = 0;
    uint32_t nextPollAt_ = 0;
    bool lastInInterior_ = false;
    uint32_t lastInteriorId_ = 0;
    uint32_t lastLocalWeaponHash_ = 0;
    Entity lastLocalWeapObj_{};
    Entity lastAppliedPuppetWeapObj_{};
    uint32_t lastAppliedPuppetWeapHash_ = 0;
    uint32_t lastAppliedPuppetWeapSeq_ = 0;
    std::vector<uint32_t> lastAppliedPuppetComps_;
    bool lastAppliedPuppetFlash_ = false;
    uint32_t puppetModRetryAt_ = 0;
    uint8_t puppetModRetryCount_ = 0;
};

}  // namespace luzlink::game
