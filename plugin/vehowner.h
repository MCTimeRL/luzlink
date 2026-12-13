// LuzLink plugin: S4.9 personal/garage vehicle bring-along & access control + S4.10 NPC carjacking controller.
// Runs exclusively in the script fiber within the < 1.0 ms frame budget.
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "luzlink/link.h"
#include "luzlink/vehowner.h"
#include "shared.h"

namespace luzlink::game {

class VehOwnerController {
public:
    using NotifyFn = std::function<void(const std::string& text, bool popup, int tone)>;
    using CrimeFn = std::function<void(uint8_t minStars, Vec3 pos, uint32_t now)>;

    struct Info {
        VehOwnerConfig config;
        VehOwnerStats stats;
        bool hasSavedPersonal = false;
        uint64_t savedModel = 0;
        size_t savedModCount = 0;
        NetId localPersonalId = 0;
        PersonalVehAccess localAccess = PersonalVehAccess::Everyone;
        NetId peerPersonalId = 0;
        PersonalVehAccess peerAccess = PersonalVehAccess::Everyone;
        bool carjackInFlight = false;
    };

    void load(const std::wstring& dir, const std::wstring& iniPath);
    void reset(bool host, uint32_t now);

    const VehOwnerConfig& config() const { return cfg_; }
    void setPersonalEnabled(bool on, const std::wstring& iniPath);
    void setBringOnJoin(bool on, const std::wstring& iniPath);
    void setPersonalAccess(PersonalVehAccess access, const std::wstring& iniPath, uint32_t now);
    void setCarjackSync(bool on, const std::wstring& iniPath);
    void setCarjackWantedHook(bool on, const std::wstring& iniPath);
    void setProbe(bool on, const std::wstring& iniPath);

    // F4 Session actions (S4.9).
    bool saveCurrentVehicleAsPersonal(SharedWorld& shared, Link* evictLink, uint32_t now);
    bool summonPersonalVehicle(SharedWorld& shared, Link* evictLink, uint32_t now);
    bool peerPersonalBlocksDriving(NetId vehId) const { return sync_.peerPersonalBlocksDriving(vehId); }

    void onEvent(const VehOwnerEvent& ev, const SharedWorld& shared, Entity puppet, uint32_t now);
    void tick(Link& link, SharedWorld& shared, uint32_t now, Entity puppet, bool guest, bool skyActive,
              bool suspended, const NotifyFn& notify = {}, const CrimeFn& reportCrime = {});

    Info info() const { return info_; }

private:
    bool loadSavedRecord();
    bool saveRecordToDisk(const PersonalVehRecord& rec) const;
    void applyPeerLockState(const SharedWorld& shared);
    void clearAppliedPeerLock();
    CarjackContext buildCarjackContext(NetId vehId, const SharedWorld& shared, Entity puppet) const;
    void executeEjectOrder(const CarjackEjectOrder& order, SharedWorld& shared, Entity puppet, uint32_t now,
                           const CrimeFn& reportCrime);

    std::wstring recordPath_;
    VehOwnerConfig cfg_{};
    VehOwnerSync sync_{};
    PersonalVehRecord savedRecord_{};
    Info info_{};

    bool host_ = true;
    bool bringAttempted_ = false;
    Entity localPersonalEntity_{};
    Entity appliedLockEntity_{};
    NetId appliedLockVehId_ = 0;
    uint32_t lastAccessToastAt_ = 0;
    uint32_t lastAutoSaveAt_ = 0;
};

}  // namespace luzlink::game
