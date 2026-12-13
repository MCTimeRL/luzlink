// LuzLink plugin (S16): Script-fiber MapUiController (waypoints, GPS route length, Ev::MapUi = 33)
// and passive read-only SEH MapUiProbe on g_pauseMap (0x74FC260) callable from the luzui render thread.
// HARD RULE: MapUiProbe NEVER calls any game native and NEVER calls VirtualQuery.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/mapui.h"

namespace luzlink::game {

// Passive read-only SEH memory probe for GTA VI 1.0.2.1 (build 1794606036) g_pauseMap @ 0x74FC260.
// Safe to call from luzui's render thread (~15 Hz): zero game natives, zero VirtualQuery, read-only SEH.
class MapUiProbe {
public:
    PauseMapProbeSnapshot sample(bool enableRe, bool diagProbe, bool gamePaused, uint32_t nowMs);
    bool faulted() const { return faulted_; }

private:
    bool versionChecked_ = false;
    bool versionOk_ = false;
    uintptr_t gameBase_ = 0;
    bool faulted_ = false;

    bool hasClosedBaseline_ = false;
    uint32_t closedStateHash_ = 0;

    uint32_t lastDiagLogMs_ = 0;
    uint32_t lastLoggedHash_ = 0;
    int32_t lastLoggedHover_ = -1;
    uint8_t lastLoggedFlag_ = 0;
    bool lastLoggedOpen_ = false;
    uint32_t diagLines_ = 0;
};

struct MapUiFiberContext {
    bool connected = false;
    bool localValid = false;
    Vec3 localPos{};
    bool sameVehicle = false;
    bool localIsDriver = false;
    bool partnerValid = false;
    Vec3 partnerPos{};
    int32_t partnerBlipHandle = 0;
    int32_t markerBlipHandle = 0;
    bool commsPeerWpActive = false;
    Vec3 commsPeerWpPos{};
    bool hasProbeTelemetry = false;
    PauseMapProbeSnapshot probeTelemetry{};
    MapHoverTarget hoverTelemetry = MapHoverTarget::None;
};

// Script-fiber controller for S16.1..S16.5 (INI [mapui], 4 Hz waypoint poll, native waypoint set/clear, Ev::MapUi = 33).
class MapUiController {
public:
    using NotifyFn = std::function<void(const std::string& text, bool popup, int tone)>;

    void load(const std::wstring& iniPath, bool german);
    void reset();
    void newPeer();

    const MapUiConfig& config() const { return engine_.config(); }
    const MapUiHudState& hud() const { return engine_.hud(); }
    const MapUiStats& stats() const { return engine_.stats(); }
    bool suppressCommsEcho() const { return suppressCommsEcho_; }

    void setEnabled(bool on);
    void setIndependentWaypoints(bool on);
    void setPassengerAdopt(bool on);
    void setClickableDots(bool on);
    void setFollowPartnerWp(bool on);
    void setHideHudOnMap(bool on);
    void setMinimapPill(bool on);
    void setHoverCard(bool on);
    void setPauseMapRe(bool on);
    void setDiagProbe(bool on);

    void onEvent(const std::vector<uint8_t>& message, Link& link, uint32_t now, const NotifyFn& notify);

    void triggerFollowPartner(Link& link, bool partnerValid, Vec3 partnerPos, bool fromMapDot, uint32_t now,
                              const NotifyFn& notify);
    void triggerAdoptPartnerWaypoint(Link& link, bool fromMapDot, uint32_t now, const NotifyFn& notify);
    void stopFollowPartner(Link& link, bool clearWaypoint, uint32_t now, const NotifyFn& notify);

    void tick(Link& link, const MapUiFiberContext& ctx, uint32_t now, const NotifyFn& notify);

private:
    void writeIni(const wchar_t* key, int value) const;
    void applyActions(const MapUiTickActions& act, Link& link, const NotifyFn& notify);

    std::wstring ini_;
    MapUiEngine engine_;
    bool suppressCommsEcho_ = false;
    uint32_t nextNativePollAt_ = 0;
    bool cachedWpActive_ = false;
    Vec3 cachedWpPos_{};
    float cachedGpsLenM_ = -1.f;
};

}  // namespace luzlink::game
