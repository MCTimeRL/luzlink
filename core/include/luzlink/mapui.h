// LuzLink core (S16): Independent Dual Waypoints (S16.1), Lossless Passenger Minimap Adoption (S16.2),
// Interactive Pause-Map Hover/Click & FollowPartner Live Tracking (S16.3), Pause-Map HUD Guard (S16.4),
// and bounds-checked wire codec for Ev::MapUi = 33 (S16.5).
// Pure C++20 — zero <windows.h>, zero game headers, wrap-safe uint32_t timers, NaN/Inf/world-limit guarded.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

constexpr size_t kMapUiWireSize = 22u;
constexpr size_t kMapUiWireMaxBytes = 28u;
constexpr float kMapUiFollowMoveMinM = 15.0f;
constexpr float kMapUiManualOverrideTolM = 30.0f;
constexpr uint32_t kMapUiWriteGraceMs = 700u;
constexpr uint32_t kMapUiRateMinGapMs = 250u;
constexpr uint32_t kMapUiRateWindowMs = 2000u;
constexpr uint8_t kMapUiMaxPerWindow = 6u;
constexpr float kMapUiDefaultCursorHoverRadiusM = 95.0f;

// Reliable sub-ops on reserved Ev::MapUi = 33 (fixed 22-byte wire frame, <= 28 B).
enum class MapUiOp : uint8_t {
    WaypointSyncState = 1,  // Owner's independent waypoint metadata (active, pos, trackingPartner, passengerAdopted)
    FollowNotify = 2,       // Subtle notice when partner starts/stops live-tracking you as a waypoint
    RouteAck = 3,           // Diagnostic / status acknowledgement
};

constexpr uint8_t kMapUiFlagActive = 0x01u;
constexpr uint8_t kMapUiFlagTracking = 0x02u;
constexpr uint8_t kMapUiFlagPassenger = 0x04u;
constexpr uint8_t kMapUiFlagAccepted = 0x08u;
constexpr uint8_t kMapUiFlagValidMask = 0x0Fu;

enum class MapHoverTarget : uint8_t {
    None = 0,
    PartnerDot = 1,
    PartnerWaypointDot = 2,
};

const char* mapUiOpName(MapUiOp op);
const char* mapHoverTargetName(MapHoverTarget t, bool german = false);

struct MapUiEvent {
    MapUiOp op = MapUiOp::WaypointSyncState;
    uint8_t flags = 0;
    uint32_t seq = 0;
    Vec3 pos{};
    uint16_t distM = 0;

    bool operator==(const MapUiEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const MapUiEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, MapUiEvent& out);

// INI [mapui] settings (docs/richtlinien.md §2.4 & docs/karte-ui.md §1.5).
struct MapUiConfig {
    bool enabled = true;               // [mapui] enabled=1
    bool independentWaypoints = true;  // [mapui] independent_waypoints=1
    bool passengerAdopt = true;        // [mapui] passenger_adopt=1
    bool clickableDots = true;         // [mapui] clickable_dots=1
    bool followPartnerWp = true;       // [mapui] follow_partner_wp=1
    bool hideHudOnMap = true;          // [mapui] hide_hud_on_map=1
    bool minimapPill = true;           // [mapui] minimap_pill=1
    bool hoverCard = true;             // [mapui] hover_card=1
    bool pauseMapRe = true;            // [mapui] pause_map_re=1
    uint32_t followIntervalMs = 1000u; // [mapui] follow_interval_ms=1000
    float arriveDistM = 35.0f;         // [mapui] arrive_dist_m=35
    bool diagProbe = false;            // [mapui] diag_probe=0 (F15 calibration log)
    bool german = true;
};

struct WaypointRecord {
    bool active = false;
    Vec3 pos{};
    bool trackingPartner = false;
    uint32_t updatedAtMs = 0;
};

// Passive read-only snapshot populated by SEH MapUiProbe (zero natives in render thread!).
struct PauseMapProbeSnapshot {
    bool buildSupported = false;
    bool probeOk = false;
    bool mapOpen = false;
    uint32_t mapStateHash = 0;
    uint8_t mapFlag486 = 0;
    int32_t hoveredBlip = -1;
    bool cursorValid = false;
    Vec3 cursorWorld{};
    bool fallbackActive = false;
};

// Pure hit-test for Pause-Map hover (exact handle match on +0x4BC, then cursor world radius fallback on +0x430).
MapHoverTarget resolvePauseMapHover(const PauseMapProbeSnapshot& probe, int32_t partnerBlipHandle,
                                    int32_t markerBlipHandle, bool partnerPosValid, Vec3 partnerPos,
                                    bool peerWpActive, Vec3 peerWpPos,
                                    float cursorRadiusM = kMapUiDefaultCursorHoverRadiusM);

// Live HUD/UI snapshot copied into immutable View for luzui render thread (0.00 ms script draw).
struct MapUiHudState {
    bool ownWpActive = false;
    Vec3 ownWpPos{};
    bool peerWpActive = false;
    Vec3 peerWpPos{};
    bool peerTrackingMe = false;

    // S16.2 Passenger Minimap Pill
    bool passengerAdopted = false;
    bool savedOwnPaused = false;
    float driverRouteDistM = -1.f;

    // S16.3 FollowPartner Live Tracking
    bool followActive = false;
    float followDistM = -1.f;

    // Live handles & positions for Pause-Map Hover / Click (S16.3)
    int32_t partnerBlipHandle = 0;
    int32_t markerBlipHandle = 0;
    bool partnerPosValid = false;
    Vec3 partnerPos{};

    // S16.4 Probe telemetry mirrored back from UI/Fiber
    bool pauseMapOpen = false;
    bool pauseMapReOk = false;
    MapHoverTarget hoverTarget = MapHoverTarget::None;
};

struct MapUiStats {
    bool enabled = true;
    bool independentWaypoints = true;
    bool passengerAdopted = false;
    bool savedOwnActive = false;
    bool manualOverrideInRide = false;
    bool followActive = false;
    bool pauseMapReOk = false;
    bool pauseMapOpen = false;
    uint32_t lastMapStateHash = 0;
    int32_t lastHoveredBlip = -1;

    uint32_t ownWpChanges = 0;
    uint32_t peerWpChanges = 0;
    uint32_t passengerAdopts = 0;
    uint32_t passengerRestores = 0;
    uint32_t passengerManualOverrides = 0;
    uint32_t followStarts = 0;
    uint32_t followUpdates = 0;
    uint32_t followArrivals = 0;
    uint32_t dotClicksPartner = 0;
    uint32_t dotClicksWaypoint = 0;
    uint32_t eventsSent = 0;
    uint32_t eventsRecv = 0;
    uint32_t rateLimited = 0;
    uint32_t badPackets = 0;
};

struct MapUiInput {
    bool connected = false;
    bool localValid = false;
    Vec3 localPos{};
    bool localWpActive = false;
    Vec3 localWpPos{};
    bool sameVehicle = false;
    bool localIsDriver = false;
    bool partnerValid = false;
    Vec3 partnerPos{};
    int32_t partnerBlipHandle = 0;
    int32_t markerBlipHandle = 0;
    float gpsRouteLenM = -1.f;  // Optional PATHFIND::GET_GPS_BLIP_ROUTE_LENGTH
};

struct MapUiTickActions {
    bool setNativeWaypoint = false;
    Vec3 targetWaypointPos{};
    bool clearNativeWaypoint = false;
    bool suppressCommsEcho = false;  // True while S16 owns the native waypoint (passenger adopt or follow)
    std::vector<MapUiEvent> outgoingEvents;
    std::string noticeEn;
    std::string noticeDe;
    int noticeTone = 0;
};

// Sliding-window wrap-safe rate limiter.
class MapUiRateLimiter {
public:
    void reset();
    bool allow(uint32_t nowMs, uint32_t minGapMs = kMapUiRateMinGapMs,
               uint32_t windowMs = kMapUiRateWindowMs, uint8_t maxInWindow = kMapUiMaxPerWindow);

private:
    std::array<uint32_t, 8> stamps_{};
    uint8_t count_ = 0;
    uint32_t lastAtMs_ = 0;
    bool hasLast_ = false;
};

// S16.1: Independent dual waypoint tracker (never overwrites peer <-> own).
class DualWaypointSync {
public:
    void reset();
    // Returns true if own waypoint genuinely changed (pos moved >= 3 m or toggled).
    bool updateOwn(bool active, Vec3 pos, bool trackingPartner, uint32_t nowMs);
    // Returns true if peer waypoint changed (from Ev::MapUi or backward-compat Ev::Comms 22).
    bool updatePeer(bool active, Vec3 pos, bool trackingMe, uint32_t nowMs);

    const WaypointRecord& own() const { return own_; }
    const WaypointRecord& peer() const { return peer_; }

private:
    WaypointRecord own_{};
    WaypointRecord peer_{};
};

// S16.2: Lossless passenger minimap adoption (saves/restores own waypoint, respects manual override, zero echo).
class PassengerNavController {
public:
    void reset();
    bool isAdopted() const { return adopted_; }
    bool hasSavedOwn() const { return hasSavedOwn_; }
    bool manualOverride() const { return manualOverride_; }
    Vec3 adoptedPos() const { return adoptedPos_; }

    struct StepOut {
        bool setWaypoint = false;
        Vec3 setPos{};
        bool clearWaypoint = false;
        bool adoptedNow = false;
        bool restoredNow = false;
        bool manualOverrideNow = false;
    };

    StepOut tick(bool enabled, bool isPassenger, bool localWpActive, Vec3 localWpPos, bool peerWpActive, Vec3 peerWpPos,
                 uint32_t nowMs);

private:
    bool wasPassenger_ = false;
    bool adopted_ = false;
    Vec3 adoptedPos_{};
    uint32_t lastWriteMs_ = 0;
    bool hasSavedOwn_ = false;
    Vec3 savedOwnPos_{};
    bool manualOverride_ = false;
};

// S16.3: FollowPartner live waypoint tracking (rate-limited >= 1 s / >= 15 m, auto-stops on arrival / clear / manual).
class FollowPartnerController {
public:
    void reset();
    bool active() const { return active_; }
    Vec3 lastWrittenPos() const { return lastWrittenPos_; }

    struct StepOut {
        bool setWaypoint = false;
        Vec3 setPos{};
        bool clearWaypoint = false;
        bool started = false;
        bool updated = false;
        bool arrived = false;
        bool stopped = false;
    };

    StepOut start(Vec3 partnerPos, uint32_t nowMs);
    StepOut stop(bool clearWaypoint);
    StepOut tick(bool enabled, Vec3 localPos, bool localWpActive, Vec3 localWpPos, bool partnerValid, Vec3 partnerPos,
                 uint32_t intervalMs, float arriveDistM, uint32_t nowMs);

private:
    bool active_ = false;
    Vec3 lastWrittenPos_{};
    uint32_t lastWriteMs_ = 0;
};

// Unified pure-core S16 engine combining DualWaypointSync, PassengerNavController, FollowPartnerController & Ev::MapUi.
class MapUiEngine {
public:
    void configure(const MapUiConfig& cfg);
    const MapUiConfig& config() const { return cfg_; }
    void reset();

    // Feed peer waypoint from legacy Ev::Comms (22) WaypointSet / WaypointClear for 100% backward compatibility.
    void onCommsPeerWaypoint(bool active, Vec3 pos, uint32_t nowMs);

    // Handle incoming Ev::MapUi (33) packet (deduped + bounds-checked).
    bool onRemoteEvent(const MapUiEvent& ev, uint32_t nowMs, MapUiTickActions& out);
    void noteBadPacket() { ++stats_.badPackets; }

    // User triggers (from Pause-Map 1-click OR F4 fallback buttons).
    MapUiTickActions triggerFollowPartner(bool partnerValid, Vec3 partnerPos, bool fromMapDot, uint32_t nowMs);
    MapUiTickActions triggerAdoptPartnerWaypoint(bool fromMapDot, uint32_t nowMs);
    MapUiTickActions stopFollowPartner(bool clearWaypoint, uint32_t nowMs);

    // Periodic script-fiber tick (4 Hz waypoint poll or per frame).
    MapUiTickActions tick(const MapUiInput& in, uint32_t nowMs);

    // Update read-only pause-map probe telemetry (for F4 Diagnose & diag-*.txt).
    void updateProbeTelemetry(const PauseMapProbeSnapshot& probe, MapHoverTarget hover);

    const MapUiHudState& hud() const { return hud_; }
    const MapUiStats& stats() const { return stats_; }

private:
    bool emitEvent(MapUiOp op, uint8_t flags, Vec3 pos, uint16_t distM, uint32_t nowMs,
                   std::vector<MapUiEvent>& out);
    bool isDuplicateSeq(uint32_t seq);

    MapUiConfig cfg_{};
    DualWaypointSync dual_;
    PassengerNavController passenger_;
    FollowPartnerController follow_;
    MapUiRateLimiter rateLimiter_;
    MapUiHudState hud_{};
    MapUiStats stats_{};

    uint32_t nextSeq_ = 1;
    std::array<uint32_t, 16> seenSeqs_{};
    uint8_t seenCursor_ = 0;
};

}  // namespace luzlink
