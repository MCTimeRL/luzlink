// LuzLink plugin: S6.1-S6.5 co-op robberies, hostages & intimidation, loot splitting & hideout escape (script fiber only).
// Uses verified GTA VI 1.0.2.1 natives (docs/research/ueberfaelle.md) and dynamic LuzHook setStoryCash bridge.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/robbery.h"
#include "shared.h"
#include "wanted.h"

namespace luzlink::game {

class RobberyController {
public:
    using NotifyFn = std::function<void(const std::string& en, const std::string& de, int tone)>;
    using IsProtectedFn = std::function<bool(Entity)>;

    struct Info {
        RobberyConfig config;
        RobberyStats stats;
        bool cashSdkAvailable = false;
        int64_t pendingCashDelta = 0;
        int64_t lastWalletCash = -1;
    };

    void load(const std::wstring& iniPath);
    void reset(bool host, uint32_t now);

    const RobberyConfig& config() const { return cfg_; }
    void setEnabled(bool on, const std::wstring& iniPath);
    void setHostages(bool on, const std::wstring& iniPath);
    void setSplitMode(LootSplitMode mode, const std::wstring& iniPath);
    void setHideoutEscape(bool on, const std::wstring& iniPath);

    // Manual trigger (e.g. F4 Session row) to claim register cash once LootReady.
    bool claimActiveLoot(uint32_t now);

    bool onEvent(const RobberyEvent& ev, const SharedWorld& shared, uint32_t now);
    void tick(Link& link, SharedWorld& shared, WantedController& wanted, uint32_t now, Entity puppet, bool suspended,
              const IsProtectedFn& isProtected = {}, const NotifyFn& notify = {});

    Info info() const;

private:
    static int64_t readWalletCash(Entity me);
    void flushPendingCash(Entity me, uint32_t now);
    void applyHostageCommand(const HostageCommand& cmd, const SharedWorld& shared, Entity me) const;

    RobberyConfig cfg_{};
    RobberySync sync_{true};
    bool host_ = true;

    int64_t pendingCashDelta_ = 0;
    int64_t lastWalletCash_ = -1;
    bool haveLastWallet_ = false;
    uint32_t nextCashRetryAt_ = 0;
    uint32_t nextPollAt_ = 0;
    uint32_t nextEscapePollAt_ = 0;

    // S6.5 disguise tracking (last vehicle seen by cops vs current vehicle).
    Entity spottedVehicle_{};
    uint32_t robbedInteriorId_ = 0;
    bool disguisedActive_ = false;
};

}  // namespace luzlink::game
