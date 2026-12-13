#include "luzlink/streaming.h"

#include <algorithm>
#include <cmath>

#include "luzlink/interp.h"

namespace luzlink {

namespace {

bool finitePos(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x) <= kWorldLimit && std::fabs(p.y) <= kWorldLimit && std::fabs(p.z) <= kWorldLimit;
}

int32_t quantPos(float v) {
    if (!std::isfinite(v)) return 0;
    return static_cast<int32_t>(
        std::clamp(std::round(static_cast<double>(v) / kPosStep), -2147483647.0, 2147483647.0));
}

uint16_t quantHeading(float rad) {
    if (!std::isfinite(rad)) return 0;
    float norm = std::fmod(rad, 2.f * kPi);
    if (norm < 0.f) norm += 2.f * kPi;
    return static_cast<uint16_t>(std::lround(norm / kHeadingStep) & 0xFFFF);
}

uint16_t quantSpeed(float mps) {
    if (!std::isfinite(mps) || mps <= 0.f) return 0;
    const double clamped = std::clamp(static_cast<double>(mps), 0.0, static_cast<double>(kFarMaxSpeed));
    return static_cast<uint16_t>(std::lround(clamped / kFarSpeedStep));
}

}  // namespace

void encode(const FarPresenceState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::FarPresence));
    w.u32(s.timeMs);
    w.i32(quantPos(s.pos.x));
    w.i32(quantPos(s.pos.y));
    w.i32(quantPos(s.pos.z));
    w.u16(quantHeading(s.heading));
    w.u16(quantSpeed(s.speed));
    w.u32(s.interiorId);
    w.u8(s.flags & 0x1Fu);
}

bool decode(Reader& r, FarPresenceState& out) {
    FarPresenceState s;
    s.timeMs = r.u32();
    const float px = r.i32() * kPosStep;
    const float py = r.i32() * kPosStep;
    const float pz = r.i32() * kPosStep;
    s.pos = {px, py, pz};
    const uint16_t qHead = r.u16();
    const uint16_t qSpeed = r.u16();
    s.interiorId = r.u32();
    s.flags = r.u8();
    if (!r.ok() || !r.atEnd()) return false;
    if (!finitePos(s.pos)) return false;
    if (qSpeed > static_cast<uint16_t>(kFarMaxSpeed / kFarSpeedStep)) return false;
    if ((s.flags & ~0x1Fu) != 0) return false;
    s.heading = static_cast<float>(qHead) * kHeadingStep;
    s.speed = static_cast<float>(qSpeed) * kFarSpeedStep;
    out = s;
    return true;
}

const char* streamZoneName(StreamZone z, bool german) {
    switch (z) {
    case StreamZone::Near: return german ? "Nah (aktiv)" : "Near (active)";
    case StreamZone::StreamingIn: return german ? "Kollision lädt" : "Streaming in";
    case StreamZone::Far: return german ? "Fern (geparkt)" : "Far (parked)";
    default: return "?";
    }
}

void StreamingController::configure(const StreamingConfig& cfg) {
    cfg_ = cfg;
    cfg_.showDistM = std::clamp(cfg_.showDistM, 120.f, 500.f);
    cfg_.hideDistM = std::clamp(cfg_.hideDistM, cfg_.showDistM + 20.f, 600.f);
    cfg_.hideHoldMs = std::clamp(cfg_.hideHoldMs, 200u, 10000u);
    cfg_.collisionTimeoutMs = std::clamp(cfg_.collisionTimeoutMs, 250u, 5000u);
    cfg_.collisionAssistDistM = std::clamp(cfg_.collisionAssistDistM, 40.f, cfg_.showDistM);
    cfg_.collisionPollMs = std::clamp(cfg_.collisionPollMs, 50u, 1000u);
    cfg_.farSendMs = std::clamp(cfg_.farSendMs, 250u, 5000u);
}

void StreamingController::reset() {
    zone_ = StreamZone::Near;
    farSinceMs_ = 0;
    streamInSinceMs_ = 0;
    lastCollisionReqMs_ = 0;
    lastFarSentMs_ = 0;
    haveFar_ = false;
    peerFar_ = FarPresenceState{};
    lastFarRecvAtMs_ = 0;
    stats_ = StreamingStats{};
}

void StreamingController::onFarPresence(const FarPresenceState& st, uint32_t now) {
    if (!finitePos(st.pos)) return;
    if (haveFar_ && timeDiff(st.timeMs, peerFar_.timeMs) < 0) return;  // Drop out-of-order stale frame
    peerFar_ = st;
    haveFar_ = true;
    lastFarRecvAtMs_ = now ? now : 1u;
    stats_.farRecv++;
    stats_.peerInteriorId = st.interiorId;
    stats_.peerFarFlags = st.flags;
    stats_.hasFarPresence = true;
}

StreamingDecision StreamingController::tick(const StreamingInput& in) {
    StreamingDecision d;
    const uint32_t now = in.now;
    const uint32_t stamp = now ? now : 1u;
    const StreamZone prevZone = zone_;

    if (!cfg_.enabled || !in.connected) {
        zone_ = StreamZone::Near;
        farSinceMs_ = 0;
        streamInSinceMs_ = 0;
        stats_.zone = zone_;
        stats_.distanceM = -1.f;
        d.zone = zone_;
        d.transitionChanged = zone_ != prevZone;
        return d;
    }

    // Use freshest known partner coordinate (either near PedState or 1 Hz FarPresence).
    bool havePos = in.hasPeerPos && finitePos(in.peerPos);
    Vec3 targetPos = in.peerPos;
    if (!havePos && haveFar_) {
        havePos = true;
        targetPos = peerFar_.pos;
    }
    const float dist = (havePos && finitePos(in.localPos)) ? length(targetPos - in.localPos) : -1.f;
    stats_.distanceM = dist;

    if (havePos && dist >= 0.f) {
        if (in.skyCamActive) {
            // Partner flight: leave Far immediately and pre-load collision at destination!
            farSinceMs_ = 0;
            if (zone_ == StreamZone::Far) {
                zone_ = StreamZone::StreamingIn;
                streamInSinceMs_ = stamp;
            }
        } else if (zone_ == StreamZone::Near) {
            if (dist > cfg_.hideDistM) {
                if (!farSinceMs_) farSinceMs_ = stamp;
                if (timeDiff(now, farSinceMs_) >= static_cast<int32_t>(cfg_.hideHoldMs)) {
                    zone_ = StreamZone::Far;
                    farSinceMs_ = 0;
                    streamInSinceMs_ = 0;
                    lastFarSentMs_ = 0;  // Send initial FarPresence immediately
                    stats_.farEntries++;
                }
            } else {
                farSinceMs_ = 0;
            }
        } else if (zone_ == StreamZone::Far) {
            farSinceMs_ = 0;
            if (dist <= cfg_.showDistM) {
                zone_ = StreamZone::StreamingIn;
                streamInSinceMs_ = stamp;
                lastCollisionReqMs_ = 0;  // Request collision immediately
            }
        } else {
            // StreamZone::StreamingIn
            if (dist > cfg_.hideDistM) {
                if (!farSinceMs_) farSinceMs_ = stamp;
                if (timeDiff(now, farSinceMs_) >= static_cast<int32_t>(cfg_.hideHoldMs)) {
                    zone_ = StreamZone::Far;
                    farSinceMs_ = 0;
                    streamInSinceMs_ = 0;
                    lastFarSentMs_ = 0;
                    stats_.farEntries++;
                }
            } else {
                farSinceMs_ = 0;
                const bool timedOut =
                    streamInSinceMs_ != 0 &&
                    timeDiff(now, streamInSinceMs_) >= static_cast<int32_t>(cfg_.collisionTimeoutMs);
                if (in.collisionLoaded || timedOut) {
                    zone_ = StreamZone::Near;
                    streamInSinceMs_ = 0;
                    if (in.collisionLoaded) stats_.streamInsCompleted++;
                    else stats_.streamInTimeouts++;
                }
            }
        }
    } else {
        farSinceMs_ = 0;
    }

    d.zone = zone_;
    d.transitionChanged = zone_ != prevZone;
    d.parkPuppet = (zone_ == StreamZone::Far);
    d.freezeForCollision = (zone_ == StreamZone::StreamingIn);
    d.muteSyncMonitor = (zone_ != StreamZone::Near);

    // Collision pre-streaming: 5 Hz in StreamingIn and in outer Near ring (100..320 m).
    const bool needCollision =
        havePos && (zone_ == StreamZone::StreamingIn ||
                    (zone_ == StreamZone::Near && dist >= cfg_.collisionAssistDistM));
    if (needCollision && (!lastCollisionReqMs_ ||
                          timeDiff(now, lastCollisionReqMs_) >= static_cast<int32_t>(cfg_.collisionPollMs))) {
        lastCollisionReqMs_ = stamp;
        d.requestCollision = true;
        d.collisionCoord = targetPos;
        stats_.collisionRequests++;
    }

    // Far-range map blip while partner is parked beyond hideDistM.
    if (zone_ == StreamZone::Far && cfg_.farBlip && havePos) {
        d.showFarBlip = true;
        d.farBlipPos = targetPos;
    }

    // 1 Hz Msg::FarPresence heartbeat + near-stream bandwidth throttling in Far mode.
    if (zone_ == StreamZone::Far && !in.skyCamActive) {
        d.throttleNear = cfg_.throttleNearStreams;
        if (!lastFarSentMs_ || timeDiff(now, lastFarSentMs_) >= static_cast<int32_t>(cfg_.farSendMs)) {
            lastFarSentMs_ = stamp;
            d.sendFarPresence = true;
            stats_.farSent++;
        }
    }

    stats_.zone = zone_;
    return d;
}

StreamingStats StreamingController::stats(uint32_t now) const {
    StreamingStats s = stats_;
    s.zone = zone_;
    s.hasFarPresence = haveFar_;
    s.farPresenceAgeMs =
        haveFar_ ? static_cast<uint32_t>(std::max<int32_t>(0, timeDiff(now, lastFarRecvAtMs_))) : 0xFFFFFFFFu;
    return s;
}

}  // namespace luzlink
