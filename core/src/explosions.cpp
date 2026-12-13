#include "luzlink/explosions.h"

#include <algorithm>
#include <cmath>

#include "luzlink/interp.h"
#include "luzlink/wire.h"

namespace luzlink {
namespace {

bool finite(float v) { return std::isfinite(v); }
bool inWorld(Vec3 p) {
    return finite(p.x) && finite(p.y) && finite(p.z) && std::fabs(p.x) <= kWorldLimit &&
           std::fabs(p.y) <= kWorldLimit && std::fabs(p.z) <= kWorldLimit;
}

int32_t qPos(float v) {
    const float c = std::clamp(v, -kWorldLimit, kWorldLimit);
    return static_cast<int32_t>(std::lround(c / kPosStep));
}
float uPos(int32_t q) { return static_cast<float>(q) * kPosStep; }

uint8_t qUnit(float v) {
    const float c = std::clamp(finite(v) ? v : 0.f, 0.f, 1.f);
    return static_cast<uint8_t>(std::lround(c * 255.f));
}
float uUnit(uint8_t q) { return static_cast<float>(q) / 255.f; }

uint16_t qCentis(float v, float maxVal) {
    const float c = std::clamp(finite(v) ? v : 0.f, 0.f, maxVal);
    return static_cast<uint16_t>(std::lround(c * 100.f));
}
float uCentis(uint16_t q) { return static_cast<float>(q) * 0.01f; }

}  // namespace

std::vector<uint8_t> encodeEvent(const ProjectileExplosionEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::ProjectileExplosion));
    w.u8(static_cast<uint8_t>(e.sub));
    w.u32(e.eventId);
    w.u32(e.timeMs);
    switch (e.sub) {
    case ExplosionSubKind::Explosion:
        w.i32(qPos(e.pos.x));
        w.i32(qPos(e.pos.y));
        w.i32(qPos(e.pos.z));
        w.i16(static_cast<int16_t>(std::clamp<int32_t>(e.explosionType, kMinExplosionType, kMaxExplosionType)));
        w.u8(qUnit(e.damageScale));
        w.u16(qCentis(e.cameraShake, kMaxCameraShake));
        w.u16(e.sourceNetId);
        w.u8(static_cast<uint8_t>(e.flags & kExplFlagValidMask));
        break;
    case ExplosionSubKind::FireStart:
        w.u16(e.fireId);
        w.i32(qPos(e.pos.x));
        w.i32(qPos(e.pos.y));
        w.i32(qPos(e.pos.z));
        w.u32(std::clamp(e.ttlMs, kMinFireTtlMs, kMaxFireTtlMs));
        w.u16(qCentis(e.radius, kMaxFireSpreadRadius));
        w.u8(static_cast<uint8_t>(e.flags & kExplFlagValidMask));
        break;
    case ExplosionSubKind::FireStop:
        w.u16(e.fireId);
        w.i32(qPos(e.pos.x));
        w.i32(qPos(e.pos.y));
        w.i32(qPos(e.pos.z));
        w.u16(qCentis(e.radius, kMaxFireSpreadRadius));
        break;
    case ExplosionSubKind::EntityFire:
        w.u16(e.sourceNetId);
        w.u8(e.entityOnFire ? 1u : 0u);
        break;
    case ExplosionSubKind::ThrowStart:
    case ExplosionSubKind::ThrowCancel:
        break;
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, ProjectileExplosionEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::ProjectileExplosion)) return false;
    if (message.size() < 11) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t rawSub = r.u8();
    if (rawSub < static_cast<uint8_t>(ExplosionSubKind::Explosion) ||
        rawSub > static_cast<uint8_t>(ExplosionSubKind::EntityFire)) {
        return false;  // reject unknown or unimplemented S5.4 throw sub-tags safely
    }
    ProjectileExplosionEvent e{};
    e.sub = static_cast<ExplosionSubKind>(rawSub);
    e.eventId = r.u32();
    e.timeMs = r.u32();
    if (e.eventId == 0) return false;

    switch (e.sub) {
    case ExplosionSubKind::Explosion: {
        e.pos.x = uPos(r.i32());
        e.pos.y = uPos(r.i32());
        e.pos.z = uPos(r.i32());
        e.explosionType = r.i16();
        e.damageScale = uUnit(r.u8());
        e.cameraShake = uCentis(r.u16());
        e.sourceNetId = r.u16();
        e.flags = r.u8();
        if (!r.ok() || !r.atEnd()) return false;
        if (!inWorld(e.pos)) return false;
        if (e.explosionType < kMinExplosionType || e.explosionType > kMaxExplosionType) return false;
        if (e.cameraShake > kMaxCameraShake + 0.01f) return false;
        if ((e.flags & ~kExplFlagValidMask) != 0) return false;
        break;
    }
    case ExplosionSubKind::FireStart: {
        e.fireId = r.u16();
        e.pos.x = uPos(r.i32());
        e.pos.y = uPos(r.i32());
        e.pos.z = uPos(r.i32());
        e.ttlMs = r.u32();
        e.radius = uCentis(r.u16());
        e.flags = r.u8();
        if (!r.ok() || !r.atEnd()) return false;
        if (e.fireId == 0 || !inWorld(e.pos)) return false;
        if (e.ttlMs < kMinFireTtlMs || e.ttlMs > kMaxFireTtlMs) return false;
        if (e.radius < 0.1f || e.radius > kMaxFireSpreadRadius + 0.01f) return false;
        if ((e.flags & ~kExplFlagValidMask) != 0) return false;
        break;
    }
    case ExplosionSubKind::FireStop: {
        e.fireId = r.u16();
        e.pos.x = uPos(r.i32());
        e.pos.y = uPos(r.i32());
        e.pos.z = uPos(r.i32());
        e.radius = uCentis(r.u16());
        if (!r.ok() || !r.atEnd()) return false;
        if (e.fireId == 0 || !inWorld(e.pos)) return false;
        if (e.radius < 0.1f || e.radius > kMaxFireSpreadRadius + 0.01f) return false;
        break;
    }
    case ExplosionSubKind::EntityFire: {
        e.sourceNetId = r.u16();
        const uint8_t on = r.u8();
        if (!r.ok() || !r.atEnd()) return false;
        if (e.sourceNetId == 0 || on > 1u) return false;
        e.entityOnFire = (on == 1u);
        break;
    }
    default:
        return false;
    }
    out = e;
    return true;
}

void ExplosionSync::configure(const ExplosionConfig& cfg) {
    cfg_ = cfg;
    cfg_.fireTtlMs = std::clamp(cfg_.fireTtlMs, kMinFireTtlMs, kMaxFireTtlMs);
    if (cfg_.maxExplosionsPerSec == 0) cfg_.maxExplosionsPerSec = 1;
    if (cfg_.maxExplosionsPerSec > 32) cfg_.maxExplosionsPerSec = 32;
    cfg_.echoSuppressRadiusM = std::clamp(cfg_.echoSuppressRadiusM, 2.f, 50.f);
    cfg_.echoSuppressMs = std::clamp(cfg_.echoSuppressMs, 200u, 10000u);
    cfg_.localDedupRadiusM = std::clamp(cfg_.localDedupRadiusM, 1.f, 25.f);
    cfg_.localDedupMs = std::clamp(cfg_.localDedupMs, 100u, 5000u);
}

std::vector<FireStopCommand> ExplosionSync::reset(bool host) {
    std::vector<FireStopCommand> stops;
    stops.reserve(remoteFires_.size());
    for (const auto& [id, f] : remoteFires_) {
        stops.push_back(FireStopCommand{id, f.pos, f.radius, f.localHandle});
    }
    host_ = host;
    echoMarks_.clear();
    localMarks_.clear();
    sentWindowMs_.clear();
    recentRemoteIds_.fill(0);
    recentRemoteHead_ = 0;
    recentRemoteCount_ = 0;
    localFires_.clear();
    remoteFires_.clear();
    stats_ = {};
    return stops;
}

bool ExplosionSync::seenEventId(uint32_t id) const {
    for (size_t i = 0; i < recentRemoteCount_; ++i) {
        if (recentRemoteIds_[i] == id) return true;
    }
    return false;
}

void ExplosionSync::rememberEventId(uint32_t id) {
    recentRemoteIds_[recentRemoteHead_] = id;
    recentRemoteHead_ = (recentRemoteHead_ + 1) % recentRemoteIds_.size();
    if (recentRemoteCount_ < recentRemoteIds_.size()) ++recentRemoteCount_;
}

bool ExplosionSync::allowRate(uint32_t now) {
    sentWindowMs_.erase(
        std::remove_if(sentWindowMs_.begin(), sentWindowMs_.end(),
                       [now](uint32_t ts) { return timeDiff(now, ts) >= 1000 || timeDiff(now, ts) < -1000; }),
        sentWindowMs_.end());
    if (sentWindowMs_.size() >= cfg_.maxExplosionsPerSec) {
        ++stats_.explosionsDroppedRate;
        return false;
    }
    sentWindowMs_.push_back(now);
    return true;
}

uint16_t ExplosionSync::allocFireId() {
    uint16_t id = nextFireId_++;
    if (nextFireId_ == 0) nextFireId_ = 1;
    if (id == 0) id = nextFireId_++;
    return id;
}

void ExplosionSync::pruneMarks(uint32_t now) {
    auto expired = [now](const SpatialMark& m) { return timeDiff(now, m.expiresAt) >= 0; };
    echoMarks_.erase(std::remove_if(echoMarks_.begin(), echoMarks_.end(), expired), echoMarks_.end());
    localMarks_.erase(std::remove_if(localMarks_.begin(), localMarks_.end(), expired), localMarks_.end());
}

bool ExplosionSync::isEchoSuppressed(Vec3 pos, uint32_t now) const {
    for (const auto& m : echoMarks_) {
        if (timeDiff(now, m.expiresAt) < 0 && length(pos - m.pos) <= m.radius) return true;
    }
    return false;
}

bool ExplosionSync::recordLocalExplosion(Vec3 pos, int16_t explosionType, float damageScale, bool audible,
                                         bool invisible, float cameraShake, NetId sourceNetId, bool vehicleBlast,
                                         uint32_t now, ProjectileExplosionEvent& out) {
    if (!cfg_.enabled || !inWorld(pos)) return false;
    pruneMarks(now);
    if (isEchoSuppressed(pos, now)) {
        ++stats_.explosionsSuppressedEcho;
        return false;
    }
    for (const auto& m : localMarks_) {
        if (timeDiff(now, m.expiresAt) < 0 && length(pos - m.pos) <= m.radius) {
            return false;  // local spatial dedup
        }
    }
    if (!allowRate(now)) return false;

    ProjectileExplosionEvent ev{};
    ev.sub = ExplosionSubKind::Explosion;
    ev.eventId = nextEventId_++;
    if (nextEventId_ == 0) nextEventId_ = 1;
    ev.timeMs = now;
    ev.pos = pos;
    ev.explosionType = static_cast<int16_t>(std::clamp<int32_t>(explosionType, kMinExplosionType, kMaxExplosionType));
    ev.damageScale = std::clamp(finite(damageScale) ? damageScale : 1.f, 0.f, 1.f);
    ev.cameraShake = std::clamp(finite(cameraShake) ? cameraShake : 1.f, 0.f, kMaxCameraShake);
    ev.sourceNetId = sourceNetId;
    ev.flags = 0;
    if (audible) ev.flags |= kExplFlagAudible;
    if (invisible) ev.flags |= kExplFlagInvisible;
    if (ev.damageScale <= 0.001f) ev.flags |= kExplFlagNoDamage;
    if (vehicleBlast) ev.flags |= kExplFlagVehicleBlast;

    localMarks_.push_back(SpatialMark{pos, now + cfg_.localDedupMs, cfg_.localDedupRadiusM});
    ++stats_.explosionsSent;
    out = ev;
    return true;
}

bool ExplosionSync::recordLocalFire(Vec3 pos, float radius, uint32_t ttlMs, uint32_t now,
                                    ProjectileExplosionEvent& out) {
    if (!cfg_.enabled || !cfg_.syncFires || !inWorld(pos)) return false;
    pruneMarks(now);
    // Avoid re-broadcasting fires spawned from remote fire sync or inside an echo window.
    for (const auto& [id, rf] : remoteFires_) {
        if (length(pos - rf.pos) <= std::max(3.5f, rf.radius + 1.f)) return false;
    }
    const uint32_t clampedTtl = std::clamp(ttlMs ? ttlMs : cfg_.fireTtlMs, kMinFireTtlMs, kMaxFireTtlMs);
    const float clampedRadius = std::clamp(finite(radius) ? radius : 2.5f, 0.5f, kMaxFireSpreadRadius);

    // Refresh existing nearby local fire instead of spamming duplicates.
    for (auto& [id, lf] : localFires_) {
        if (length(pos - lf.pos) <= 3.0f) {
            lf.expiresAt = now + clampedTtl;
            return false;
        }
    }

    // Evict oldest local fire if at cap.
    if (localFires_.size() >= kMaxActiveFires) {
        auto oldest = localFires_.begin();
        for (auto it = localFires_.begin(); it != localFires_.end(); ++it) {
            if (timeDiff(it->second.startedAt, oldest->second.startedAt) < 0) oldest = it;
        }
        localFires_.erase(oldest);
    }

    const uint16_t fid = allocFireId();
    ActiveFire f{};
    f.fireId = fid;
    f.mine = true;
    f.pos = pos;
    f.radius = clampedRadius;
    f.startedAt = now;
    f.expiresAt = now + clampedTtl;
    localFires_[fid] = f;

    ProjectileExplosionEvent ev{};
    ev.sub = ExplosionSubKind::FireStart;
    ev.eventId = nextEventId_++;
    if (nextEventId_ == 0) nextEventId_ = 1;
    ev.timeMs = now;
    ev.fireId = fid;
    ev.pos = pos;
    ev.ttlMs = clampedTtl;
    ev.radius = clampedRadius;
    ev.flags = kExplFlagAudible;
    ++stats_.firesSent;
    out = ev;
    return true;
}

bool ExplosionSync::stopLocalFire(uint16_t fireId, uint32_t now, ProjectileExplosionEvent& out) {
    const auto it = localFires_.find(fireId);
    if (it == localFires_.end()) return false;
    ProjectileExplosionEvent ev{};
    ev.sub = ExplosionSubKind::FireStop;
    ev.eventId = nextEventId_++;
    if (nextEventId_ == 0) nextEventId_ = 1;
    ev.timeMs = now;
    ev.fireId = fireId;
    ev.pos = it->second.pos;
    ev.radius = it->second.radius;
    localFires_.erase(it);
    out = ev;
    return true;
}

bool ExplosionSync::recordLocalEntityFire(NetId netId, bool onFire, uint32_t now, ProjectileExplosionEvent& out) {
    if (!cfg_.enabled || !cfg_.syncFires || netId == 0) return false;
    ProjectileExplosionEvent ev{};
    ev.sub = ExplosionSubKind::EntityFire;
    ev.eventId = nextEventId_++;
    if (nextEventId_ == 0) nextEventId_ = 1;
    ev.timeMs = now;
    ev.sourceNetId = netId;
    ev.entityOnFire = onFire;
    ++stats_.entityFiresSent;
    out = ev;
    return true;
}

bool ExplosionSync::onRemoteEvent(const ProjectileExplosionEvent& ev, uint32_t now, bool host,
                                  ExplosionApply* outExplosion, ActiveFire* outFireStart,
                                  FireStopCommand* outFireStop, EntityFireApply* outEntityFire) {
    if (outExplosion) *outExplosion = {};
    if (outFireStart) *outFireStart = {};
    if (outFireStop) *outFireStop = {};
    if (outEntityFire) *outEntityFire = {};
    if (!cfg_.enabled || ev.eventId == 0) return false;

    if (seenEventId(ev.eventId)) {
        ++stats_.explosionsRejectedReplay;
        return false;
    }
    rememberEventId(ev.eventId);
    pruneMarks(now);

    switch (ev.sub) {
    case ExplosionSubKind::Explosion: {
        if (!inWorld(ev.pos)) return false;
        // Record echo suppression so our own local explosion scanner never reflects this blast back.
        echoMarks_.push_back(SpatialMark{ev.pos, now + cfg_.echoSuppressMs, cfg_.echoSuppressRadiusM});
        ++stats_.explosionsRecv;
        if (outExplosion) {
            ExplosionApply a{};
            a.valid = true;
            a.pos = ev.pos;
            a.explosionType = ev.explosionType;
            const bool senderNoDmg = (ev.flags & kExplFlagNoDamage) != 0;
            a.effectiveDamageScale = (cfg_.allowRemoteDamage && !senderNoDmg) ? std::clamp(ev.damageScale, 0.f, 1.f)
                                                                              : 0.f;
            a.cameraShake = std::clamp(ev.cameraShake, 0.f, kMaxCameraShake);
            a.audible = (ev.flags & kExplFlagAudible) != 0;
            a.invisible = (ev.flags & kExplFlagInvisible) != 0;
            a.sourceNetId = ev.sourceNetId;
            a.vehicleBlast = (ev.flags & kExplFlagVehicleBlast) != 0;
            // Host reports guest explosions to S3.4 WantedController so police react to joint chaos.
            a.reportCrimeToWanted = host;
            *outExplosion = a;
        }
        return true;
    }
    case ExplosionSubKind::FireStart: {
        if (!cfg_.syncFires || ev.fireId == 0 || !inWorld(ev.pos)) return false;
        if (remoteFires_.size() >= kMaxActiveFires && remoteFires_.find(ev.fireId) == remoteFires_.end()) {
            auto oldest = remoteFires_.begin();
            for (auto it = remoteFires_.begin(); it != remoteFires_.end(); ++it) {
                if (timeDiff(it->second.startedAt, oldest->second.startedAt) < 0) oldest = it;
            }
            if (outFireStop) {
                *outFireStop =
                    FireStopCommand{oldest->first, oldest->second.pos, oldest->second.radius, oldest->second.localHandle};
            }
            remoteFires_.erase(oldest);
        }
        const uint32_t ttl = std::clamp(ev.ttlMs, kMinFireTtlMs, kMaxFireTtlMs);
        ActiveFire f{};
        f.fireId = ev.fireId;
        f.mine = false;
        f.pos = ev.pos;
        f.radius = std::clamp(ev.radius, 0.5f, kMaxFireSpreadRadius);
        f.startedAt = now;
        f.expiresAt = now + ttl;
        remoteFires_[ev.fireId] = f;
        ++stats_.firesRecv;
        if (outFireStart) *outFireStart = f;
        return true;
    }
    case ExplosionSubKind::FireStop: {
        if (ev.fireId == 0) return false;
        const auto it = remoteFires_.find(ev.fireId);
        if (it != remoteFires_.end()) {
            if (outFireStop) {
                *outFireStop = FireStopCommand{it->first, it->second.pos, it->second.radius, it->second.localHandle};
            }
            remoteFires_.erase(it);
        } else if (outFireStop && inWorld(ev.pos)) {
            *outFireStop = FireStopCommand{ev.fireId, ev.pos, std::clamp(ev.radius, 0.5f, kMaxFireSpreadRadius), -1};
        }
        return true;
    }
    case ExplosionSubKind::EntityFire: {
        if (!cfg_.syncFires || ev.sourceNetId == 0) return false;
        ++stats_.entityFiresRecv;
        if (outEntityFire) {
            outEntityFire->valid = true;
            outEntityFire->netId = ev.sourceNetId;
            outEntityFire->onFire = ev.entityOnFire;
        }
        return true;
    }
    default:
        return false;
    }
}

void ExplosionSync::bindRemoteFireHandle(uint16_t fireId, int localHandle) {
    const auto it = remoteFires_.find(fireId);
    if (it != remoteFires_.end()) it->second.localHandle = localHandle;
}

void ExplosionSync::tick(uint32_t now, std::vector<ProjectileExplosionEvent>& outEventsToSend,
                         std::vector<FireStopCommand>& outRemoteStops) {
    pruneMarks(now);

    for (auto it = localFires_.begin(); it != localFires_.end();) {
        if (timeDiff(now, it->second.expiresAt) >= 0) {
            ProjectileExplosionEvent ev{};
            ev.sub = ExplosionSubKind::FireStop;
            ev.eventId = nextEventId_++;
            if (nextEventId_ == 0) nextEventId_ = 1;
            ev.timeMs = now;
            ev.fireId = it->first;
            ev.pos = it->second.pos;
            ev.radius = it->second.radius;
            outEventsToSend.push_back(ev);
            ++stats_.firesExpired;
            it = localFires_.erase(it);
        } else {
            ++it;
        }
    }

    for (auto it = remoteFires_.begin(); it != remoteFires_.end();) {
        if (timeDiff(now, it->second.expiresAt) >= 0) {
            outRemoteStops.push_back(
                FireStopCommand{it->first, it->second.pos, it->second.radius, it->second.localHandle});
            ++stats_.firesExpired;
            it = remoteFires_.erase(it);
        } else {
            ++it;
        }
    }
}

ExplosionStats ExplosionSync::stats() const {
    ExplosionStats s = stats_;
    s.activeLocalFires = static_cast<uint16_t>(localFires_.size());
    s.activeRemoteFires = static_cast<uint16_t>(remoteFires_.size());
    return s;
}

}  // namespace luzlink
