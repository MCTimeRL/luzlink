#include "mapui.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace luzlink::game {
namespace {

// Verified GTA VI 1.0.2.1 (build 1794606036) map & waypoint natives (docs/research/karte-ui.md).
constexpr uint64_t kIsWaypointActive = 0x3954A11BDFD4E440ull;
constexpr uint64_t kGetWaypointCoords = 0x3C0878C4D64CF2F8ull;
constexpr uint64_t kSetNewWaypoint = 0x43D5F41AED047FF0ull;
constexpr uint64_t kSetWaypointOff = 0xFDF2CBC60573BE17ull;
constexpr uint64_t kGetGpsRouteFound = 0x41605FF979625534ull;
constexpr uint64_t kGetGpsRouteLength = 0x0A37557A444BA3C3ull;

// Verified GTA VI 1.0.2.1 build timestamp & g_pauseMap singleton layout (docs/research/karte-ui.md).
constexpr uint32_t kBuild1021 = 1794606036u;
constexpr uintptr_t kPauseMapGlobalRva = 0x74FC260u;
constexpr uintptr_t kOffCursorWorld = 0x430u;
constexpr uintptr_t kOffFlag486 = 0x486u;
constexpr uintptr_t kOffStateHash = 0x490u;
constexpr uintptr_t kOffHoveredA = 0x4B8u;
constexpr uintptr_t kOffHoveredB = 0x4BCu;
constexpr uintptr_t kOffHoveredC = 0x4C0u;
constexpr uint32_t kKnownActivePauseMapHash = 0x9099ABE4u;

constexpr uint32_t kNativePollIntervalMs = 250u;

struct RawPauseMapRead {
    bool valid = false;
    uint32_t stateHash = 0;
    uint8_t flag486 = 0;
    int32_t hoveredA = -1;
    int32_t hoveredB = -1;
    int32_t hoveredC = -1;
    float cursorX = 0.f;
    float cursorY = 0.f;
    float cursorZ = 0.f;
};

bool isCanonicalUserPtr(uintptr_t p) {
    return p >= 0x10000ull && p < 0x00007FFFFFFFFFFFull && ((p & 0x7ull) == 0ull);
}

// Pure C-style SEH reader: NO C++ objects with destructors, NO VirtualQuery, NO game natives.
bool readPauseMapSeh(uintptr_t gameBase, RawPauseMapRead* out) {
    if (!out || !isCanonicalUserPtr(gameBase)) return false;
    __try {
        const uintptr_t ptrSlot = gameBase + kPauseMapGlobalRva;
        const uintptr_t mapObj = *reinterpret_cast<const volatile uintptr_t*>(ptrSlot);
        if (!isCanonicalUserPtr(mapObj)) return false;

        out->stateHash = *reinterpret_cast<const volatile uint32_t*>(mapObj + kOffStateHash);
        out->flag486 = *reinterpret_cast<const volatile uint8_t*>(mapObj + kOffFlag486);
        out->hoveredA = *reinterpret_cast<const volatile int32_t*>(mapObj + kOffHoveredA);
        out->hoveredB = *reinterpret_cast<const volatile int32_t*>(mapObj + kOffHoveredB);
        out->hoveredC = *reinterpret_cast<const volatile int32_t*>(mapObj + kOffHoveredC);
        out->cursorX = *reinterpret_cast<const volatile float*>(mapObj + kOffCursorWorld + 0u);
        out->cursorY = *reinterpret_cast<const volatile float*>(mapObj + kOffCursorWorld + 4u);
        out->cursorZ = *reinterpret_cast<const volatile float*>(mapObj + kOffCursorWorld + 8u);
        out->valid = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

int readIni(const std::wstring& ini, const wchar_t* key, int def) {
    if (ini.empty()) return def;
    return static_cast<int>(GetPrivateProfileIntW(L"mapui", key, def, ini.c_str()));
}

}  // namespace

PauseMapProbeSnapshot MapUiProbe::sample(bool enableRe, bool diagProbe, bool gamePaused, uint32_t nowMs) {
    PauseMapProbeSnapshot snap{};
    if (!versionChecked_) {
        versionChecked_ = true;
        versionOk_ = (getGameVersion() == kBuild1021);
        gameBase_ = reinterpret_cast<uintptr_t>(getGameBase());
    }
    snap.buildSupported = versionOk_ && isCanonicalUserPtr(gameBase_);
    if (!enableRe || !snap.buildSupported || faulted_) {
        snap.fallbackActive = true;
        return snap;
    }

    RawPauseMapRead raw{};
    if (!readPauseMapSeh(gameBase_, &raw)) {
        // Distinguish "singleton null during early boot" from actual SEH fault by checking pointer first.
        // If readPauseMapSeh failed on a non-null singleton (SEH), latch permanent fallback.
        uintptr_t checkPtr = 0;
        bool ptrReadOk = false;
        __try {
            checkPtr = *reinterpret_cast<const volatile uintptr_t*>(gameBase_ + kPauseMapGlobalRva);
            ptrReadOk = true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            ptrReadOk = false;
        }
        if (!ptrReadOk || checkPtr != 0) {
            faulted_ = true;
            logLine("LuzLink: mapui (S16): g_pauseMap probe faulted -> automatic F4 fallback enabled");
        }
        snap.fallbackActive = true;
        return snap;
    }

    snap.probeOk = true;
    snap.mapStateHash = raw.stateHash;
    snap.mapFlag486 = raw.flag486;

    // While the script fiber is actively ticking (!gamePaused), the pause map CANNOT be open!
    // Always record the live gameplay state hash as our closed baseline so we never falsely hide the Co-op HUD.
    if (!gamePaused) {
        if (raw.stateHash != 0) {
            closedStateHash_ = raw.stateHash;
            hasClosedBaseline_ = true;
        }
        snap.mapOpen = false;
    } else if (raw.stateHash != 0) {
        if ((hasClosedBaseline_ && raw.stateHash != closedStateHash_) ||
            (!hasClosedBaseline_ && raw.stateHash == kKnownActivePauseMapHash) || raw.flag486 != 0) {
            snap.mapOpen = true;
        }
    }

    if (raw.hoveredB > 0) snap.hoveredBlip = raw.hoveredB;
    else if (raw.hoveredA > 0) snap.hoveredBlip = raw.hoveredA;
    else if (raw.hoveredC > 0) snap.hoveredBlip = raw.hoveredC;
    else snap.hoveredBlip = -1;

    if (std::isfinite(raw.cursorX) && std::isfinite(raw.cursorY) && std::isfinite(raw.cursorZ) &&
        std::fabs(raw.cursorX) <= kWorldLimit && std::fabs(raw.cursorY) <= kWorldLimit &&
        std::fabs(raw.cursorZ) <= kWorldLimit && (std::fabs(raw.cursorX) > 0.01f || std::fabs(raw.cursorY) > 0.01f)) {
        snap.cursorValid = true;
        snap.cursorWorld = {raw.cursorX, raw.cursorY, raw.cursorZ};
    }

    if (diagProbe && diagLines_ < 120u) {
        const bool changed = (raw.stateHash != lastLoggedHash_) || (snap.hoveredBlip != lastLoggedHover_) ||
                             (raw.flag486 != lastLoggedFlag_) || (snap.mapOpen != lastLoggedOpen_);
        const bool due = static_cast<int32_t>(nowMs - lastDiagLogMs_) >= 250;
        if (changed && due) {
            lastDiagLogMs_ = nowMs;
            lastLoggedHash_ = raw.stateHash;
            lastLoggedHover_ = snap.hoveredBlip;
            lastLoggedFlag_ = raw.flag486;
            lastLoggedOpen_ = snap.mapOpen;
            ++diagLines_;
            char line[256];
            std::snprintf(line, sizeof(line),
                          "LuzLink: mapui probe (F15): paused=%d open=%d hash=0x%08X flag486=%u "
                          "hover=[%d,%d,%d] cursor=(%.1f,%.1f,%.1f)",
                          gamePaused ? 1 : 0, snap.mapOpen ? 1 : 0, raw.stateHash,
                          static_cast<unsigned>(raw.flag486), raw.hoveredA, raw.hoveredB, raw.hoveredC,
                          raw.cursorX, raw.cursorY, raw.cursorZ);
            logLine(line);
        }
    }

    return snap;
}

void MapUiController::writeIni(const wchar_t* key, int value) const {
    if (!ini_.empty()) WritePrivateProfileStringW(L"mapui", key, std::to_wstring(value).c_str(), ini_.c_str());
}

void MapUiController::load(const std::wstring& iniPath, bool german) {
    ini_ = iniPath;
    MapUiConfig cfg{};
    cfg.enabled = readIni(ini_, L"enabled", 1) != 0;
    cfg.independentWaypoints = readIni(ini_, L"independent_waypoints", 1) != 0;
    cfg.passengerAdopt = readIni(ini_, L"passenger_adopt", 1) != 0;
    cfg.clickableDots = readIni(ini_, L"clickable_dots", 1) != 0;
    cfg.followPartnerWp = readIni(ini_, L"follow_partner_wp", 1) != 0;
    cfg.hideHudOnMap = readIni(ini_, L"hide_hud_on_map", 1) != 0;
    cfg.minimapPill = readIni(ini_, L"minimap_pill", 1) != 0;
    cfg.hoverCard = readIni(ini_, L"hover_card", 1) != 0;
    cfg.pauseMapRe = readIni(ini_, L"pause_map_re", 1) != 0;
    cfg.followIntervalMs = static_cast<uint32_t>(std::clamp(readIni(ini_, L"follow_interval_ms", 1000), 500, 5000));
    cfg.arriveDistM = static_cast<float>(std::clamp(readIni(ini_, L"arrive_dist_m", 35), 10, 150));
    cfg.diagProbe = readIni(ini_, L"diag_probe", 0) != 0;
    cfg.german = german;
    engine_.configure(cfg);

    char line[256];
    std::snprintf(line, sizeof(line),
                  "LuzLink: mapui (S16): enabled=%d indep=%d passenger=%d dots=%d follow=%d hide_hud=%d "
                  "pill=%d hover=%d re=%d int_ms=%u arrive=%.0fm diag=%d",
                  cfg.enabled ? 1 : 0, cfg.independentWaypoints ? 1 : 0, cfg.passengerAdopt ? 1 : 0,
                  cfg.clickableDots ? 1 : 0, cfg.followPartnerWp ? 1 : 0, cfg.hideHudOnMap ? 1 : 0,
                  cfg.minimapPill ? 1 : 0, cfg.hoverCard ? 1 : 0, cfg.pauseMapRe ? 1 : 0, cfg.followIntervalMs,
                  cfg.arriveDistM, cfg.diagProbe ? 1 : 0);
    logLine(line);
}

void MapUiController::reset() {
    engine_.reset();
    suppressCommsEcho_ = false;
    nextNativePollAt_ = 0;
    cachedWpActive_ = false;
    cachedWpPos_ = {};
    cachedGpsLenM_ = -1.f;
}

void MapUiController::newPeer() {
    reset();
}

void MapUiController::setEnabled(bool on) {
    MapUiConfig c = engine_.config();
    c.enabled = on;
    engine_.configure(c);
    writeIni(L"enabled", on ? 1 : 0);
}

void MapUiController::setIndependentWaypoints(bool on) {
    MapUiConfig c = engine_.config();
    c.independentWaypoints = on;
    engine_.configure(c);
    writeIni(L"independent_waypoints", on ? 1 : 0);
}

void MapUiController::setPassengerAdopt(bool on) {
    MapUiConfig c = engine_.config();
    c.passengerAdopt = on;
    engine_.configure(c);
    writeIni(L"passenger_adopt", on ? 1 : 0);
}

void MapUiController::setClickableDots(bool on) {
    MapUiConfig c = engine_.config();
    c.clickableDots = on;
    engine_.configure(c);
    writeIni(L"clickable_dots", on ? 1 : 0);
}

void MapUiController::setFollowPartnerWp(bool on) {
    MapUiConfig c = engine_.config();
    c.followPartnerWp = on;
    engine_.configure(c);
    writeIni(L"follow_partner_wp", on ? 1 : 0);
}

void MapUiController::setHideHudOnMap(bool on) {
    MapUiConfig c = engine_.config();
    c.hideHudOnMap = on;
    engine_.configure(c);
    writeIni(L"hide_hud_on_map", on ? 1 : 0);
}

void MapUiController::setMinimapPill(bool on) {
    MapUiConfig c = engine_.config();
    c.minimapPill = on;
    engine_.configure(c);
    writeIni(L"minimap_pill", on ? 1 : 0);
}

void MapUiController::setHoverCard(bool on) {
    MapUiConfig c = engine_.config();
    c.hoverCard = on;
    engine_.configure(c);
    writeIni(L"hover_card", on ? 1 : 0);
}

void MapUiController::setPauseMapRe(bool on) {
    MapUiConfig c = engine_.config();
    c.pauseMapRe = on;
    engine_.configure(c);
    writeIni(L"pause_map_re", on ? 1 : 0);
}

void MapUiController::setDiagProbe(bool on) {
    MapUiConfig c = engine_.config();
    c.diagProbe = on;
    engine_.configure(c);
    writeIni(L"diag_probe", on ? 1 : 0);
}

void MapUiController::applyActions(const MapUiTickActions& act, Link& link, const NotifyFn& notify) {
    suppressCommsEcho_ = act.suppressCommsEcho;

    if (act.setNativeWaypoint && nativeExists(kSetNewWaypoint)) {
        HUD::_SET_NEW_WAYPOINT_AT_COORD(act.targetWaypointPos.x, act.targetWaypointPos.y, act.targetWaypointPos.z, 0);
        cachedWpActive_ = true;
        cachedWpPos_ = act.targetWaypointPos;
    } else if (act.clearNativeWaypoint && nativeExists(kSetWaypointOff)) {
        HUD::SET_WAYPOINT_OFF();
        cachedWpActive_ = false;
        cachedWpPos_ = {};
    }

    if (link.state() == Link::State::Connected) {
        for (const MapUiEvent& ev : act.outgoingEvents) {
            const auto bytes = encodeEvent(ev);
            if (!bytes.empty()) link.post(bytes);
        }
    }

    if (notify) {
        const std::string& msg = engine_.config().german ? act.noticeDe : act.noticeEn;
        if (!msg.empty()) notify(msg, true, act.noticeTone);
    }
}

void MapUiController::onEvent(const std::vector<uint8_t>& message, Link& link, uint32_t now, const NotifyFn& notify) {
    MapUiEvent ev;
    if (!decodeEvent(message, ev)) {
        engine_.noteBadPacket();
        return;
    }
    MapUiTickActions act;
    if (engine_.onRemoteEvent(ev, now, act)) {
        applyActions(act, link, notify);
    }
}

void MapUiController::triggerFollowPartner(Link& link, bool partnerValid, Vec3 partnerPos, bool fromMapDot,
                                           uint32_t now, const NotifyFn& notify) {
    const MapUiTickActions act = engine_.triggerFollowPartner(partnerValid, partnerPos, fromMapDot, now);
    applyActions(act, link, notify);
}

void MapUiController::triggerAdoptPartnerWaypoint(Link& link, bool fromMapDot, uint32_t now, const NotifyFn& notify) {
    const MapUiTickActions act = engine_.triggerAdoptPartnerWaypoint(fromMapDot, now);
    applyActions(act, link, notify);
}

void MapUiController::stopFollowPartner(Link& link, bool clearWaypoint, uint32_t now, const NotifyFn& notify) {
    const MapUiTickActions act = engine_.stopFollowPartner(clearWaypoint, now);
    applyActions(act, link, notify);
}

void MapUiController::tick(Link& link, const MapUiFiberContext& ctx, uint32_t now, const NotifyFn& notify) {
    if (ctx.hasProbeTelemetry) {
        engine_.updateProbeTelemetry(ctx.probeTelemetry, ctx.hoverTelemetry);
    }

    if (!ctx.connected || !engine_.config().enabled) {
        suppressCommsEcho_ = false;
        MapUiInput in{};
        in.connected = false;
        const MapUiTickActions act = engine_.tick(in, now);
        applyActions(act, link, notify);
        return;
    }

    // Mirror legacy Ev::Comms (22) peer waypoint so peers without Ev::MapUi still work seamlessly.
    if (ctx.commsPeerWpActive) {
        engine_.onCommsPeerWaypoint(true, ctx.commsPeerWpPos, now);
    } else if (!engine_.hud().peerWpActive) {
        engine_.onCommsPeerWaypoint(false, {}, now);
    }

    // Poll GTA VI waypoint & optional GPS route length at 4 Hz to stay well under 1.0 ms frame budget.
    if (static_cast<int32_t>(now - nextNativePollAt_) >= 0) {
        nextNativePollAt_ = now + kNativePollIntervalMs;
        if (nativeExists(kIsWaypointActive) && nativeExists(kGetWaypointCoords)) {
            cachedWpActive_ = (HUD::IS_WAYPOINT_ACTIVE() != FALSE);
            if (cachedWpActive_) {
                const Vec3 wp = fromGame(MAP::_GET_WAYPOINT_COORDS());
                if (std::isfinite(wp.x) && std::isfinite(wp.y) && std::isfinite(wp.z) &&
                    std::fabs(wp.x) <= kWorldLimit && std::fabs(wp.y) <= kWorldLimit && std::fabs(wp.z) <= kWorldLimit) {
                    cachedWpPos_ = wp;
                }
            }
        }
        cachedGpsLenM_ = -1.f;
        if (cachedWpActive_ && nativeExists(kGetGpsRouteFound) && nativeExists(kGetGpsRouteLength)) {
            if (PATHFIND::GET_GPS_BLIP_ROUTE_FOUND() != FALSE) {
                const int len = PATHFIND::GET_GPS_BLIP_ROUTE_LENGTH();
                if (len > 0 && len < 200000) cachedGpsLenM_ = static_cast<float>(len);
            }
        }
    }

    MapUiInput in{};
    in.connected = ctx.connected;
    in.localValid = ctx.localValid;
    in.localPos = ctx.localPos;
    in.localWpActive = cachedWpActive_;
    in.localWpPos = cachedWpPos_;
    in.sameVehicle = ctx.sameVehicle;
    in.localIsDriver = ctx.localIsDriver;
    in.partnerValid = ctx.partnerValid;
    in.partnerPos = ctx.partnerPos;
    in.partnerBlipHandle = ctx.partnerBlipHandle;
    in.markerBlipHandle = ctx.markerBlipHandle;
    in.gpsRouteLenM = cachedGpsLenM_;

    const MapUiTickActions act = engine_.tick(in, now);
    applyActions(act, link, notify);
}

}  // namespace luzlink::game
