// LuzLink plugin: S7.1 (cash, guest co-op profile & transfers), S7.6 (shared safehouses, garages & properties)
// and S7.7 (co-op inventory items & partner sharing). Runs exclusively in the script fiber (< 0.1 ms budget).
// Uses offline-verified GTA VI 1.0.2.1 natives (docs/research/wirtschaft.md) and dynamic LuzHook setStoryCash bridge.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "game.h"
#include "luzlink/economy.h"
#include "luzlink/link.h"

namespace luzlink::game {

class EconomyController {
public:
    using NotifyFn = std::function<void(const std::string& text, bool popup, int tone)>;

    struct Info {
        EconomyConfig config;
        EconomyStats stats;
        bool cashSdkAvailable = false;
        bool guestProfileLoaded = false;
        bool spCashBackedUp = false;
        int64_t spBackupCash = -1;
        int64_t pendingCashDelta = 0;
        int32_t currentInteriorId = 0;
        PendingPropertyInvite pendingInvite;
        std::string profileFile;
    };

    void load(const std::wstring& dir, const std::wstring& iniPath);
    void onConnected(bool host, const std::string& roleTag, uint32_t now);
    void onLeave(uint32_t now);
    void reset(bool host, uint32_t now);

    const EconomyConfig& config() const { return cfg_; }
    void setEnabled(bool on, const std::wstring& iniPath);
    void setGuestProfile(bool on, const std::wstring& iniPath);
    void setCashTransfers(bool on, const std::wstring& iniPath);
    void setStarterCash(uint32_t amount, const std::wstring& iniPath);
    void setPropertiesEnabled(bool on, const std::wstring& iniPath);
    void setPropertyAccess(PropertyAccess access, const std::wstring& iniPath, uint32_t now);
    void setInventoryEnabled(bool on, const std::wstring& iniPath);

    // S7.1 actions & S3.6 / S6.4 hooks.
    bool sendCashToPartner(uint32_t amount, uint32_t now, const NotifyFn& notify = {});
    void onPickupCashGrant(uint32_t itemHash, uint32_t amount, Vec3 pos, uint32_t now);
    void creditLocalCash(int64_t delta, CashGrantSource source, uint32_t now);

    // S7.6 actions (safehouses, garages & invites).
    bool registerCurrentProperty(PropertyKind kind, const std::string& label, uint32_t now, const NotifyFn& notify = {});
    bool sendPropertyInvite(uint32_t now, const NotifyFn& notify = {});
    bool replyPropertyInvite(bool accept, uint32_t now, const NotifyFn& notify = {});
    bool saveCurrentVehicleToGarage(uint8_t slotIndex, uint32_t now, const NotifyFn& notify = {});

    // S7.7 actions (inventory consumables & partner item sharing).
    bool useLocalItem(ItemKind kind, uint32_t now, const NotifyFn& notify = {});
    bool giveItemToPartner(ItemKind kind, uint16_t qty, uint32_t now, const NotifyFn& notify = {});

    // S8.10 coordinated co-op save checkpoint: atomically persists CoopProfile without touching Guest SP save.
    bool saveProfileNow(uint64_t* outDigest = nullptr);

    bool onEvent(const EconomyEvent& ev, uint32_t now, const NotifyFn& notify = {});
    void tick(Link& link, uint32_t now, bool connected, bool suspended, const NotifyFn& notify = {});
    // Also ticks non-blocking SP cash restore after leaving a guest session (no network required).
    void tickIdle(uint32_t now);

    Info info() const;
    const EconomySync& sync() const { return sync_; }

private:
    static int64_t readWalletCash(Entity me);
    static bool cashSdkAvailable();
    static int trySetStoryCash(int64_t amount);

    std::wstring profilePathFor(const std::string& roleTag) const;
    bool loadProfileFromDisk(const std::string& roleTag);
    bool saveProfileToDisk() const;
    void queueWalletTarget(int64_t target);
    void flushWalletTarget(Entity me, uint32_t now);
    void applyAcceptedInviteTeleport(const PropertyRecord& prop, Entity me);
    void pollLocalState(Entity me, uint32_t now);

    std::wstring dir_;
    std::wstring iniPath_;
    std::string activeRoleTag_ = "guest";
    std::wstring activeProfilePath_;

    EconomyConfig cfg_{};
    EconomySync sync_{true};
    bool host_ = true;
    bool sessionActive_ = false;
    bool guestProfileLoaded_ = false;

    // Guest single-player cash backup & non-blocking restore queue.
    bool spCashBackedUp_ = false;
    int64_t spBackupCash_ = -1;
    bool hasTargetWallet_ = false;
    int64_t targetWalletCash_ = 0;
    int64_t pendingCashDelta_ = 0;
    uint32_t nextCashRetryAt_ = 0;

    // 1 Hz polling & 15 s periodic profile autosave.
    uint32_t nextPollAt_ = 0;
    uint32_t nextDigestAt_ = 0;
    uint32_t nextAutoSaveAt_ = 0;
    int32_t currentInteriorId_ = 0;
    uint32_t currentRoomKey_ = 0;
};

}  // namespace luzlink::game
