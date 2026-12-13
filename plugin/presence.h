// LuzLink plugin: S9.2 interior pre-loading & RAGE portal-tracker refresh + S9.3 parallel side activities.
// Script-fiber only (< 0.05 ms @ 2 Hz, uses LocalFrameCache).
// All natives offline-verified null-safe in docs/research/presence.md.
#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/presence.h"

namespace luzlink::game {

class PresenceController {
public:
    using NotifyFn = std::function<void(const std::string& en, const std::string& de, int tone)>;
    using FlyToFn = std::function<bool(Vec3 target)>;

    struct Info {
        PresenceConfig config;
        PresenceStats stats;
        PendingPresenceInvite pendingInvite;
        int pinnedLocalInterior = 0;
        bool pinnedInteriorReady = false;
        SideActivityKind selectedActivity = SideActivityKind::StreetRace;
    };

    void load(const std::wstring& iniPath);
    void onConnected(uint32_t now);
    void onLeave(uint32_t now, Entity puppet);
    void reset(uint32_t now, Entity puppet);

    const PresenceConfig& config() const { return cfg_; }
    void setInteriorsEnabled(bool on, const std::wstring& iniPath);
    void setPortalRefreshEnabled(bool on, const std::wstring& iniPath);
    void setSideActivitiesEnabled(bool on, const std::wstring& iniPath);

    // F4 Session actions (S9.2 / S9.3).
    void cycleSelectedActivity();
    bool toggleManualActivity(uint32_t now, const NotifyFn& notify = {});
    bool sendInvite(uint32_t now, const NotifyFn& notify = {});
    bool acceptInvite(uint32_t now, const FlyToFn& flyTo, const NotifyFn& notify = {});
    bool declineInvite(uint32_t now, const NotifyFn& notify = {});
    bool forceRefreshPuppetPortal(Entity puppet, uint32_t now, const NotifyFn& notify = {});

    // Wire intake & main script-fiber tick.
    bool onEvent(const PresenceEvent& ev, uint32_t now);
    void tick(Link& link, uint32_t now, bool connected, bool missionActive, bool suspended, Entity puppet,
              const NotifyFn& notify = {});

    bool shouldMuteSyncMonitor(uint32_t now) const { return sync_.shouldMuteSyncMonitor(now); }
    Info info(uint32_t now) const;

private:
    int resolveLocalInterior(Vec3 pos, uint32_t remoteInteriorId) const;
    void pinInterior(Vec3 pos, uint32_t remoteInteriorId);
    void unpinInterior();
    bool applyPuppetPortalRefresh(Entity puppet, Vec3 pos, uint32_t remoteInteriorId, uint32_t roomKey);
    void clearPuppetRoom(Entity puppet);

    std::wstring iniPath_;
    PresenceConfig cfg_{};
    PresenceSync sync_{};
    uint32_t nextPollAt_ = 0;

    int pinnedLocalInterior_ = 0;
    bool pendingPortalApply_ = false;
    uint32_t pendingPortalRemoteInt_ = 0;
    uint32_t pendingPortalRoomKey_ = 0;
    Vec3 pendingPortalCoord_{};
    uint32_t pendingPortalSince_ = 0;
    Entity lastPuppet_{};
    bool puppetRoomForced_ = false;

    SideActivityKind selectedActivity_ = SideActivityKind::StreetRace;
};

}  // namespace luzlink::game
