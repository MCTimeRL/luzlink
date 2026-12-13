// LuzLink core (S16): DualWaypointSync, PassengerNavController, FollowPartnerController,
// Pause-Map hover resolver, and bounds-checked Ev::MapUi (33) wire codec. Pure C++20, zero game headers.
#include "luzlink/mapui.h"

#include <algorithm>
#include <cmath>

#include "luzlink/wire.h"

namespace luzlink {

namespace {

bool finiteVec3(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) <= kWorldLimit && std::fabs(v.y) <= kWorldLimit && std::fabs(v.z) <= kWorldLimit;
}

float dist2D(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

int32_t quantCoord(float v) {
    const double q = std::round(static_cast<double>(std::clamp(v, -kWorldLimit, kWorldLimit)) / kPosStep);
    return static_cast<int32_t>(std::clamp(q, -2147483647.0, 2147483647.0));
}

}  // namespace

const char* mapUiOpName(MapUiOp op) {
    switch (op) {
    case MapUiOp::WaypointSyncState: return "WaypointSyncState";
    case MapUiOp::FollowNotify: return "FollowNotify";
    case MapUiOp::RouteAck: return "RouteAck";
    default: return "?";
    }
}

const char* mapHoverTargetName(MapHoverTarget t, bool german) {
    switch (t) {
    case MapHoverTarget::PartnerDot: return german ? "Partner-Dot" : "Partner dot";
    case MapHoverTarget::PartnerWaypointDot: return german ? "Partner-Wegpunkt" : "Partner waypoint";
    default: return german ? "Keins" : "None";
    }
}

// ---- Wire codec (Ev::MapUi = 33, fixed 22 bytes <= 28 B) -----------------------------------------------------------

std::vector<uint8_t> encodeEvent(const MapUiEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::MapUi));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.flags & kMapUiFlagValidMask));
    w.u32(e.seq);
    const Vec3 safePos = finiteVec3(e.pos) ? e.pos : Vec3{};
    w.i32(quantCoord(safePos.x));
    w.i32(quantCoord(safePos.y));
    w.i32(quantCoord(safePos.z));
    w.u16(e.distM);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, MapUiEvent& out) {
    if (message.size() != kMapUiWireSize || message.size() > kMapUiWireMaxBytes) return false;
    if (eventKind(message) != static_cast<uint8_t>(Ev::MapUi)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t rawOp = r.u8();
    const uint8_t flags = r.u8();
    const uint32_t seq = r.u32();
    const float px = static_cast<float>(r.i32()) * kPosStep;
    const float py = static_cast<float>(r.i32()) * kPosStep;
    const float pz = static_cast<float>(r.i32()) * kPosStep;
    const uint16_t distM = r.u16();
    if (!r.ok() || !r.atEnd()) return false;
    if (rawOp < static_cast<uint8_t>(MapUiOp::WaypointSyncState) ||
        rawOp > static_cast<uint8_t>(MapUiOp::RouteAck)) {
        return false;
    }
    if ((flags & ~kMapUiFlagValidMask) != 0) return false;
    if (seq == 0) return false;
    const Vec3 pos{px, py, pz};
    if (!finiteVec3(pos)) return false;

    out.op = static_cast<MapUiOp>(rawOp);
    out.flags = flags;
    out.seq = seq;
    out.pos = pos;
    out.distM = distM;
    return true;
}

// ---- Pause-Map hover resolver (S16.3) ------------------------------------------------------------------------------

MapHoverTarget resolvePauseMapHover(const PauseMapProbeSnapshot& probe, int32_t partnerBlipHandle,
                                    int32_t markerBlipHandle, bool partnerPosValid, Vec3 partnerPos,
                                    bool peerWpActive, Vec3 peerWpPos, float cursorRadiusM) {
    if (!probe.mapOpen || !probe.probeOk) return MapHoverTarget::None;

    // 1. Exact hovered blip handle match from g_pauseMap + 0x4BC.
    if (probe.hoveredBlip > 0) {
        if (partnerBlipHandle > 0 && probe.hoveredBlip == partnerBlipHandle) return MapHoverTarget::PartnerDot;
        if (markerBlipHandle > 0 && probe.hoveredBlip == markerBlipHandle && peerWpActive)
            return MapHoverTarget::PartnerWaypointDot;
    }

    // 2. Radius fallback against g_pauseMap + 0x430 / +0x440 cursor world coordinates.
    if (!probe.cursorValid || !finiteVec3(probe.cursorWorld) || cursorRadiusM <= 0.f) return MapHoverTarget::None;

    float dPartner = 1e9f;
    float dMarker = 1e9f;
    if (partnerPosValid && finiteVec3(partnerPos)) dPartner = dist2D(probe.cursorWorld, partnerPos);
    if (peerWpActive && finiteVec3(peerWpPos)) dMarker = dist2D(probe.cursorWorld, peerWpPos);

    if (dPartner <= cursorRadiusM && dPartner <= dMarker) return MapHoverTarget::PartnerDot;
    if (dMarker <= cursorRadiusM) return MapHoverTarget::PartnerWaypointDot;
    return MapHoverTarget::None;
}

// ---- MapUiRateLimiter ----------------------------------------------------------------------------------------------

void MapUiRateLimiter::reset() {
    stamps_.fill(0);
    count_ = 0;
    lastAtMs_ = 0;
    hasLast_ = false;
}

bool MapUiRateLimiter::allow(uint32_t nowMs, uint32_t minGapMs, uint32_t windowMs, uint8_t maxInWindow) {
    if (hasLast_ && static_cast<uint32_t>(nowMs - lastAtMs_) < minGapMs) return false;
    uint8_t kept = 0;
    for (uint8_t i = 0; i < count_; ++i) {
        if (static_cast<uint32_t>(nowMs - stamps_[i]) < windowMs) stamps_[kept++] = stamps_[i];
    }
    count_ = kept;
    if (count_ >= maxInWindow || count_ >= stamps_.size()) return false;
    stamps_[count_++] = nowMs;
    lastAtMs_ = nowMs;
    hasLast_ = true;
    return true;
}

// ---- DualWaypointSync (S16.1) --------------------------------------------------------------------------------------

void DualWaypointSync::reset() {
    own_ = {};
    peer_ = {};
}

bool DualWaypointSync::updateOwn(bool active, Vec3 pos, bool trackingPartner, uint32_t nowMs) {
    if (active && !finiteVec3(pos)) active = false;
    const bool changed = (active != own_.active) || (trackingPartner != own_.trackingPartner) ||
                         (active && dist2D(pos, own_.pos) >= 3.0f);
    if (!changed) return false;
    own_.active = active;
    own_.pos = active ? pos : Vec3{};
    own_.trackingPartner = active && trackingPartner;
    own_.updatedAtMs = nowMs;
    return true;
}

bool DualWaypointSync::updatePeer(bool active, Vec3 pos, bool trackingMe, uint32_t nowMs) {
    if (active && !finiteVec3(pos)) active = false;
    const bool changed = (active != peer_.active) || (trackingMe != peer_.trackingPartner) ||
                         (active && dist2D(pos, peer_.pos) >= 3.0f);
    if (!changed) return false;
    peer_.active = active;
    peer_.pos = active ? pos : Vec3{};
    peer_.trackingPartner = active && trackingMe;
    peer_.updatedAtMs = nowMs;
    return true;
}

// ---- PassengerNavController (S16.2) --------------------------------------------------------------------------------

void PassengerNavController::reset() {
    wasPassenger_ = false;
    adopted_ = false;
    adoptedPos_ = {};
    lastWriteMs_ = 0;
    hasSavedOwn_ = false;
    savedOwnPos_ = {};
    manualOverride_ = false;
}

PassengerNavController::StepOut PassengerNavController::tick(bool enabled, bool isPassenger, bool localWpActive,
                                                             Vec3 localWpPos, bool peerWpActive, Vec3 peerWpPos,
                                                             uint32_t nowMs) {
    StepOut out;
    const bool activeRide = enabled && isPassenger;

    // 1. Exiting passenger ride (or feature turned off): restore saved own waypoint losslessly!
    if (!activeRide) {
        if (wasPassenger_) {
            if (adopted_) {
                if (hasSavedOwn_) {
                    out.setWaypoint = true;
                    out.setPos = savedOwnPos_;
                    out.restoredNow = true;
                } else {
                    out.clearWaypoint = true;
                    out.restoredNow = true;
                }
            }
            reset();
        }
        return out;
    }

    // 2. Just entered passenger ride: snapshot genuine own waypoint before adopting driver's route.
    if (!wasPassenger_) {
        wasPassenger_ = true;
        manualOverride_ = false;
        adopted_ = false;
        if (localWpActive && finiteVec3(localWpPos)) {
            hasSavedOwn_ = true;
            savedOwnPos_ = localWpPos;
        } else {
            hasSavedOwn_ = false;
            savedOwnPos_ = {};
        }
    }

    // 3. Detect intentional manual passenger waypoint override during an adopted ride.
    if (adopted_ && static_cast<uint32_t>(nowMs - lastWriteMs_) >= kMapUiWriteGraceMs) {
        if (localWpActive && finiteVec3(localWpPos) && dist2D(localWpPos, adoptedPos_) > kMapUiManualOverrideTolM) {
            adopted_ = false;
            manualOverride_ = true;
            hasSavedOwn_ = false;  // Passenger explicitly chose a brand new personal destination.
            out.manualOverrideNow = true;
            return out;
        }
    }

    // 4. Respect manual passenger waypoint until cleared or ride ends.
    if (manualOverride_) {
        if (!localWpActive) {
            manualOverride_ = false;  // Passenger cleared manual waypoint -> allow driver adoption again.
        } else {
            return out;
        }
    }

    // 5. Driver has an active waypoint -> adopt (or update if driver moved destination >= 10 m).
    if (peerWpActive && finiteVec3(peerWpPos)) {
        if (!adopted_ || dist2D(peerWpPos, adoptedPos_) >= 10.0f) {
            // If we hadn't adopted yet and the passenger set a waypoint before driver had one, save it now.
            if (!adopted_ && !hasSavedOwn_ && localWpActive && finiteVec3(localWpPos)) {
                hasSavedOwn_ = true;
                savedOwnPos_ = localWpPos;
            }
            adopted_ = true;
            adoptedPos_ = peerWpPos;
            lastWriteMs_ = nowMs;
            out.setWaypoint = true;
            out.setPos = peerWpPos;
            out.adoptedNow = true;
        }
    } else if (adopted_) {
        // Driver cleared their waypoint mid-ride -> restore passenger's saved own waypoint (or clear).
        adopted_ = false;
        adoptedPos_ = {};
        lastWriteMs_ = nowMs;
        if (hasSavedOwn_) {
            out.setWaypoint = true;
            out.setPos = savedOwnPos_;
            out.restoredNow = true;
        } else {
            out.clearWaypoint = true;
            out.restoredNow = true;
        }
    }

    return out;
}

// ---- FollowPartnerController (S16.3) -------------------------------------------------------------------------------

void FollowPartnerController::reset() {
    active_ = false;
    lastWrittenPos_ = {};
    lastWriteMs_ = 0;
}

FollowPartnerController::StepOut FollowPartnerController::start(Vec3 partnerPos, uint32_t nowMs) {
    StepOut out;
    if (!finiteVec3(partnerPos)) return out;
    active_ = true;
    lastWrittenPos_ = partnerPos;
    lastWriteMs_ = nowMs;
    out.setWaypoint = true;
    out.setPos = partnerPos;
    out.started = true;
    return out;
}

FollowPartnerController::StepOut FollowPartnerController::stop(bool clearWaypoint) {
    StepOut out;
    if (!active_) return out;
    active_ = false;
    lastWrittenPos_ = {};
    out.stopped = true;
    out.clearWaypoint = clearWaypoint;
    return out;
}

FollowPartnerController::StepOut FollowPartnerController::tick(bool enabled, Vec3 localPos, bool localWpActive,
                                                               Vec3 localWpPos, bool partnerValid, Vec3 partnerPos,
                                                               uint32_t intervalMs, float arriveDistM, uint32_t nowMs) {
    StepOut out;
    if (!active_) return out;
    if (!enabled) return stop(false);

    const uint32_t elapsed = static_cast<uint32_t>(nowMs - lastWriteMs_);

    // 1. Auto-stop if player manually turned off waypoint or placed a different waypoint.
    if (elapsed >= kMapUiWriteGraceMs) {
        if (!localWpActive) {
            return stop(false);
        }
        if (finiteVec3(localWpPos) && dist2D(localWpPos, lastWrittenPos_) > kMapUiManualOverrideTolM) {
            return stop(false);
        }
    }

    if (!partnerValid || !finiteVec3(partnerPos)) return out;

    // 2. Auto-stop on arrival (<= arriveDistM, default 35 m).
    if (finiteVec3(localPos) && dist2D(localPos, partnerPos) <= std::max(5.0f, arriveDistM)) {
        active_ = false;
        lastWrittenPos_ = {};
        out.arrived = true;
        out.stopped = true;
        out.clearWaypoint = true;
        return out;
    }

    // 3. Rate-limited live waypoint update (>= intervalMs & >= 15 m movement).
    if (elapsed >= std::max<uint32_t>(500u, intervalMs) && dist2D(partnerPos, lastWrittenPos_) >= kMapUiFollowMoveMinM) {
        lastWrittenPos_ = partnerPos;
        lastWriteMs_ = nowMs;
        out.setWaypoint = true;
        out.setPos = partnerPos;
        out.updated = true;
    }
    return out;
}

// ---- MapUiEngine ---------------------------------------------------------------------------------------------------

void MapUiEngine::configure(const MapUiConfig& cfg) {
    cfg_ = cfg;
    cfg_.followIntervalMs = std::clamp(cfg_.followIntervalMs, 500u, 10000u);
    cfg_.arriveDistM = std::clamp(cfg_.arriveDistM, 10.0f, 150.0f);
    stats_.enabled = cfg_.enabled;
    stats_.independentWaypoints = cfg_.independentWaypoints;
}

void MapUiEngine::reset() {
    dual_.reset();
    passenger_.reset();
    follow_.reset();
    rateLimiter_.reset();
    hud_ = {};
    const bool en = cfg_.enabled;
    const bool indep = cfg_.independentWaypoints;
    stats_ = {};
    stats_.enabled = en;
    stats_.independentWaypoints = indep;
    nextSeq_ = 1;
    seenSeqs_.fill(0);
    seenCursor_ = 0;
}

bool MapUiEngine::isDuplicateSeq(uint32_t seq) {
    if (seq == 0) return true;
    for (uint32_t s : seenSeqs_) {
        if (s == seq) return true;
    }
    seenSeqs_[seenCursor_] = seq;
    seenCursor_ = static_cast<uint8_t>((seenCursor_ + 1u) % seenSeqs_.size());
    return false;
}

bool MapUiEngine::emitEvent(MapUiOp op, uint8_t flags, Vec3 pos, uint16_t distM, uint32_t nowMs,
                            std::vector<MapUiEvent>& out) {
    if (op != MapUiOp::RouteAck && !rateLimiter_.allow(nowMs)) {
        ++stats_.rateLimited;
        return false;
    }
    MapUiEvent ev;
    ev.op = op;
    ev.flags = static_cast<uint8_t>(flags & kMapUiFlagValidMask);
    ev.seq = nextSeq_++;
    if (nextSeq_ == 0) nextSeq_ = 1;
    ev.pos = finiteVec3(pos) ? pos : Vec3{};
    ev.distM = distM;
    out.push_back(ev);
    ++stats_.eventsSent;
    return true;
}

void MapUiEngine::onCommsPeerWaypoint(bool active, Vec3 pos, uint32_t nowMs) {
    if (dual_.updatePeer(active, pos, dual_.peer().trackingPartner && active, nowMs)) {
        ++stats_.peerWpChanges;
    }
    hud_.peerWpActive = dual_.peer().active;
    hud_.peerWpPos = dual_.peer().pos;
}

bool MapUiEngine::onRemoteEvent(const MapUiEvent& ev, uint32_t nowMs, MapUiTickActions& out) {
    if (isDuplicateSeq(ev.seq)) return false;
    ++stats_.eventsRecv;

    switch (ev.op) {
    case MapUiOp::WaypointSyncState: {
        const bool active = (ev.flags & kMapUiFlagActive) != 0;
        const bool tracking = (ev.flags & kMapUiFlagTracking) != 0;
        if (dual_.updatePeer(active, ev.pos, tracking, nowMs)) {
            ++stats_.peerWpChanges;
        }
        hud_.peerWpActive = dual_.peer().active;
        hud_.peerWpPos = dual_.peer().pos;
        hud_.peerTrackingMe = dual_.peer().trackingPartner;
        emitEvent(MapUiOp::RouteAck, kMapUiFlagAccepted, ev.pos, ev.distM, nowMs, out.outgoingEvents);
        return true;
    }
    case MapUiOp::FollowNotify: {
        const bool tracking = (ev.flags & kMapUiFlagTracking) != 0;
        hud_.peerTrackingMe = tracking;
        if (tracking) {
            out.noticeEn = "Partner set a live waypoint on you";
            out.noticeDe = "Partner hat einen Live-Wegpunkt auf dich gesetzt";
            out.noticeTone = 0;
        }
        emitEvent(MapUiOp::RouteAck, static_cast<uint8_t>(kMapUiFlagAccepted | (tracking ? kMapUiFlagTracking : 0)),
                  ev.pos, ev.distM, nowMs, out.outgoingEvents);
        return true;
    }
    case MapUiOp::RouteAck:
        return true;
    default:
        return false;
    }
}

MapUiTickActions MapUiEngine::triggerFollowPartner(bool partnerValid, Vec3 partnerPos, bool fromMapDot,
                                                   uint32_t nowMs) {
    MapUiTickActions out;
    if (!cfg_.enabled || !cfg_.followPartnerWp || !partnerValid || !finiteVec3(partnerPos)) return out;
    if (fromMapDot) ++stats_.dotClicksPartner;

    const auto step = follow_.start(partnerPos, nowMs);
    if (step.started) {
        ++stats_.followStarts;
        out.setNativeWaypoint = step.setWaypoint;
        out.targetWaypointPos = step.setPos;
        out.suppressCommsEcho = true;
        hud_.followActive = true;
        stats_.followActive = true;
        emitEvent(MapUiOp::FollowNotify, static_cast<uint8_t>(kMapUiFlagActive | kMapUiFlagTracking), partnerPos, 0,
                  nowMs, out.outgoingEvents);
        out.noticeEn = "Waypoint set on partner (live tracking on)";
        out.noticeDe = "Wegpunkt auf Partner gesetzt (Live-Verfolgung an)";
        out.noticeTone = 1;
    }
    return out;
}

MapUiTickActions MapUiEngine::triggerAdoptPartnerWaypoint(bool fromMapDot, uint32_t nowMs) {
    MapUiTickActions out;
    if (!cfg_.enabled || !dual_.peer().active || !finiteVec3(dual_.peer().pos)) return out;
    if (fromMapDot) ++stats_.dotClicksWaypoint;

    // Adopting a static partner waypoint stops live FollowPartner cleanly.
    if (follow_.active()) {
        (void)follow_.stop(false);
        hud_.followActive = false;
        stats_.followActive = false;
    }
    out.setNativeWaypoint = true;
    out.targetWaypointPos = dual_.peer().pos;
    out.noticeEn = "Adopted partner's waypoint";
    out.noticeDe = "Partner-Route \xC3\xBC" "bernommen";
    out.noticeTone = 1;
    (void)nowMs;
    return out;
}

MapUiTickActions MapUiEngine::stopFollowPartner(bool clearWaypoint, uint32_t nowMs) {
    MapUiTickActions out;
    const auto step = follow_.stop(clearWaypoint);
    if (step.stopped) {
        out.clearNativeWaypoint = step.clearWaypoint;
        hud_.followActive = false;
        stats_.followActive = false;
        emitEvent(MapUiOp::FollowNotify, 0, Vec3{}, 0, nowMs, out.outgoingEvents);
    }
    return out;
}

MapUiTickActions MapUiEngine::tick(const MapUiInput& in, uint32_t nowMs) {
    MapUiTickActions out;
    if (!cfg_.enabled || !in.connected) {
        hud_.passengerAdopted = false;
        hud_.savedOwnPaused = false;
        hud_.followActive = false;
        stats_.passengerAdopted = false;
        stats_.followActive = false;
        return out;
    }

    // 1. S16.2 Lossless Passenger Minimap Adoption.
    const bool isPassenger = in.sameVehicle && !in.localIsDriver;
    if (isPassenger && follow_.active() && cfg_.passengerAdopt && dual_.peer().active) {
        // Already riding with the partner -> no need to keep following their position as a waypoint.
        (void)follow_.stop(false);
    }

    const auto pStep = passenger_.tick(cfg_.passengerAdopt, isPassenger, in.localWpActive, in.localWpPos,
                                       dual_.peer().active, dual_.peer().pos, nowMs);
    if (pStep.setWaypoint) {
        out.setNativeWaypoint = true;
        out.targetWaypointPos = pStep.setPos;
    }
    if (pStep.clearWaypoint) out.clearNativeWaypoint = true;
    if (pStep.adoptedNow) {
        ++stats_.passengerAdopts;
    }
    if (pStep.restoredNow) {
        ++stats_.passengerRestores;
        if (pStep.setWaypoint) {
            out.noticeEn = "Restored your saved waypoint";
            out.noticeDe = "Dein gespeicherter Wegpunkt wurde wiederhergestellt";
            out.noticeTone = 0;
        }
    }
    if (pStep.manualOverrideNow) {
        ++stats_.passengerManualOverrides;
    }

    // 2. S16.3 FollowPartner live waypoint tracking (only when not passenger-adopting).
    if (!passenger_.isAdopted()) {
        const auto fStep = follow_.tick(cfg_.followPartnerWp, in.localPos, in.localWpActive, in.localWpPos,
                                        in.partnerValid, in.partnerPos, cfg_.followIntervalMs, cfg_.arriveDistM, nowMs);
        if (fStep.setWaypoint) {
            out.setNativeWaypoint = true;
            out.targetWaypointPos = fStep.setPos;
        }
        if (fStep.clearWaypoint) out.clearNativeWaypoint = true;
        if (fStep.updated) ++stats_.followUpdates;
        if (fStep.arrived) {
            ++stats_.followArrivals;
            emitEvent(MapUiOp::FollowNotify, 0, Vec3{}, 0, nowMs, out.outgoingEvents);
            out.noticeEn = "Arrived at partner — live tracking ended";
            out.noticeDe = "Bei Partner angekommen \xE2\x80\x94 Live-Verfolgung beendet";
            out.noticeTone = 1;
        } else if (fStep.stopped) {
            emitEvent(MapUiOp::FollowNotify, 0, Vec3{}, 0, nowMs, out.outgoingEvents);
        }
    }

    // 3. S16.1 Echo suppression & genuine own waypoint synchronization over Ev::MapUi (33).
    out.suppressCommsEcho = passenger_.isAdopted() || follow_.active();
    if (!out.suppressCommsEcho && cfg_.independentWaypoints) {
        if (dual_.updateOwn(in.localWpActive, in.localWpPos, false, nowMs)) {
            ++stats_.ownWpChanges;
            const uint8_t flags = dual_.own().active ? kMapUiFlagActive : 0u;
            const uint16_t d = (dual_.own().active && in.localValid)
                                   ? static_cast<uint16_t>(std::min(65535.f, dist2D(in.localPos, dual_.own().pos)))
                                   : 0u;
            emitEvent(MapUiOp::WaypointSyncState, flags, dual_.own().pos, d, nowMs, out.outgoingEvents);
        }
    }

    // 4. Refresh HUD snapshot & stats for immutable View.
    hud_.ownWpActive = dual_.own().active;
    hud_.ownWpPos = dual_.own().pos;
    hud_.peerWpActive = dual_.peer().active;
    hud_.peerWpPos = dual_.peer().pos;
    hud_.passengerAdopted = passenger_.isAdopted();
    hud_.savedOwnPaused = passenger_.isAdopted() && passenger_.hasSavedOwn();
    hud_.driverRouteDistM =
        hud_.passengerAdopted
            ? (in.gpsRouteLenM > 0.f ? in.gpsRouteLenM
                                     : (in.localValid ? dist2D(in.localPos, passenger_.adoptedPos()) : -1.f))
            : -1.f;
    hud_.followActive = follow_.active();
    hud_.followDistM =
        (hud_.followActive && in.localValid && in.partnerValid) ? dist2D(in.localPos, in.partnerPos) : -1.f;
    hud_.partnerBlipHandle = in.partnerBlipHandle;
    hud_.markerBlipHandle = in.markerBlipHandle;
    hud_.partnerPosValid = in.partnerValid;
    hud_.partnerPos = in.partnerPos;

    stats_.passengerAdopted = passenger_.isAdopted();
    stats_.savedOwnActive = passenger_.hasSavedOwn();
    stats_.manualOverrideInRide = passenger_.manualOverride();
    stats_.followActive = follow_.active();
    return out;
}

void MapUiEngine::updateProbeTelemetry(const PauseMapProbeSnapshot& probe, MapHoverTarget hover) {
    hud_.pauseMapOpen = probe.mapOpen;
    hud_.pauseMapReOk = probe.probeOk;
    hud_.hoverTarget = hover;
    stats_.pauseMapReOk = probe.probeOk;
    stats_.pauseMapOpen = probe.mapOpen;
    stats_.lastMapStateHash = probe.mapStateHash;
    stats_.lastHoveredBlip = probe.hoveredBlip;
}

}  // namespace luzlink
