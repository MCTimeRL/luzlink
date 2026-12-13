#include "luzlink/resync.h"

#include <algorithm>

#include "luzlink/wire.h"

namespace luzlink {

std::vector<uint8_t> encodeEvent(const ResyncEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Resync));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(e.mask & kResyncAll);
    w.u32(e.seq);
    w.u16(e.entitiesResent);
    w.u16(e.entitiesPruned);
    const size_t n = std::min(e.entityIds.size(), kMaxResyncEntityIds);
    w.u8(static_cast<uint8_t>(n));
    for (size_t i = 0; i < n; ++i) w.u16(e.entityIds[i]);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, ResyncEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Resync)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t op = r.u8();
    const uint8_t mask = r.u8();
    const uint32_t seq = r.u32();
    const uint16_t resent = r.u16();
    const uint16_t pruned = r.u16();
    const uint8_t count = r.u8();
    if (!r.ok()) return false;
    if (op < static_cast<uint8_t>(ResyncOp::Request) || op > static_cast<uint8_t>(ResyncOp::Ack)) return false;
    if ((mask & ~kResyncAll) != 0) return false;
    if (count > kMaxResyncEntityIds) return false;

    ResyncEvent e;
    e.op = static_cast<ResyncOp>(op);
    e.mask = mask;
    e.seq = seq;
    e.entitiesResent = resent;
    e.entitiesPruned = pruned;
    e.entityIds.reserve(count);
    for (uint8_t i = 0; i < count; ++i) {
        const NetId id = r.u16();
        if (!r.ok() || id == 0) return false;
        e.entityIds.push_back(id);
    }
    if (!r.ok() || r.left() != 0) return false;
    out = std::move(e);
    return true;
}

std::string resyncMaskText(uint8_t mask, bool german) {
    mask &= kResyncAll;
    if (mask == kResyncNone) return german ? "nichts" : "none";
    if (mask == kResyncAll) return german ? "Alles" : "All";
    std::string out;
    auto add = [&](const char* s) {
        if (!out.empty()) out += "+";
        out += s;
    };
    if (mask & kResyncWorld) add(german ? "Welt" : "World");
    if (mask & kResyncRoles) add(german ? "Rollen" : "Roles");
    if (mask & kResyncEntities) add("Entities");
    if (mask & kResyncWorldState) add("IPLs");
    if (mask & kResyncPositions) add(german ? "Position" : "Position");
    return out;
}

void ResyncController::reset(uint32_t) {
    stats_ = {};
    seq_ = 0;
    lastChecksIn_ = 0;
    desyncSinceMs_ = 0;
}

std::vector<NetId> ResyncController::clampIds(const std::vector<NetId>& ids) {
    std::vector<NetId> out;
    out.reserve(std::min(ids.size(), kMaxResyncEntityIds));
    for (NetId id : ids) {
        if (id == 0) continue;
        out.push_back(id);
        if (out.size() >= kMaxResyncEntityIds) break;
    }
    return out;
}

uint8_t ResyncController::maskForReport(const SyncReport& report) {
    uint8_t mask = kResyncNone;
    if (report.axes[static_cast<size_t>(SyncAxis::World)].level >= SyncLevel::Drift || report.weatherMismatch ||
        report.worldMinDiff >= 10) {
        mask |= kResyncWorld | kResyncWorldState;
    }
    if (report.axes[static_cast<size_t>(SyncAxis::Roles)].level >= SyncLevel::Drift || report.roleMismatch) {
        mask |= kResyncRoles;
    }
    if (report.axes[static_cast<size_t>(SyncAxis::Entities)].level >= SyncLevel::Drift || report.entityMismatch) {
        mask |= kResyncEntities;
    }
    if (report.axes[static_cast<size_t>(SyncAxis::LocalPuppet)].level == SyncLevel::Desync ||
        report.axes[static_cast<size_t>(SyncAxis::RemotePos)].level == SyncLevel::Desync ||
        report.axes[static_cast<size_t>(SyncAxis::Playout)].level == SyncLevel::Desync) {
        mask |= kResyncPositions;
    }
    if (mask == kResyncNone && report.level == SyncLevel::Desync) mask = kResyncAll;
    return mask;
}

bool ResyncController::onSyncReport(const SyncReport& report, uint32_t now, bool peerPaused, bool flying,
                                    const std::vector<NetId>& knownRemoteIds, ResyncEvent& outReq) {
    if (peerPaused || flying) {
        stats_.consecutiveDesync = 0;
        desyncSinceMs_ = 0;
        lastChecksIn_ = report.checksIn;
        return false;
    }

    if (report.level != SyncLevel::Desync) {
        stats_.consecutiveDesync = 0;
        desyncSinceMs_ = 0;
        lastChecksIn_ = report.checksIn;
        return false;
    }

    if (!desyncSinceMs_) desyncSinceMs_ = now ? now : 1u;

    const bool newCheck = report.checksIn != lastChecksIn_;
    if (newCheck) {
        lastChecksIn_ = report.checksIn;
        if (stats_.consecutiveDesync < 255) stats_.consecutiveDesync++;
    }

    const bool triggeredByChecks = stats_.consecutiveDesync >= kTriggerChecks;
    const bool triggeredByLocalDuration =
        stats_.consecutiveDesync == 0 && timeDiff(now, desyncSinceMs_) >= static_cast<int32_t>(kLocalFallbackMs);

    if (!triggeredByChecks && !triggeredByLocalDuration) return false;

    if (stats_.lastRequestAtMs && timeDiff(now, stats_.lastRequestAtMs) < static_cast<int32_t>(kAutoCooldownMs)) {
        return false;
    }

    const uint8_t mask = maskForReport(report);
    outReq = ResyncEvent{};
    outReq.op = ResyncOp::Request;
    outReq.mask = mask;
    outReq.seq = ++seq_;
    if (mask & kResyncEntities) outReq.entityIds = clampIds(knownRemoteIds);

    stats_.autoTriggered++;
    stats_.requestsSent++;
    stats_.lastMask = mask;
    stats_.lastRequestAtMs = now ? now : 1u;
    stats_.consecutiveDesync = 0;
    desyncSinceMs_ = 0;
    return true;
}

bool ResyncController::requestManual(uint8_t mask, uint32_t now, const std::vector<NetId>& knownRemoteIds,
                                     ResyncEvent& outReq) {
    mask &= kResyncAll;
    if (mask == kResyncNone) mask = kResyncAll;
    if (stats_.lastRequestAtMs && timeDiff(now, stats_.lastRequestAtMs) < static_cast<int32_t>(kManualCooldownMs)) {
        return false;
    }
    outReq = ResyncEvent{};
    outReq.op = ResyncOp::Request;
    outReq.mask = mask;
    outReq.seq = ++seq_;
    if (mask & kResyncEntities) outReq.entityIds = clampIds(knownRemoteIds);

    stats_.manualTriggered++;
    stats_.requestsSent++;
    stats_.lastMask = mask;
    stats_.lastRequestAtMs = now ? now : 1u;
    stats_.consecutiveDesync = 0;
    desyncSinceMs_ = 0;
    return true;
}

void ResyncController::noteRequestReceived(uint8_t mask, uint16_t resent, uint32_t now) {
    stats_.requestsRecv++;
    stats_.entitiesResent += resent;
    stats_.lastMask = mask & kResyncAll;
    stats_.lastHealAtMs = now ? now : 1u;
}

void ResyncController::noteSummaryReceived(uint16_t pruned, uint32_t now) {
    stats_.summariesRecv++;
    stats_.entitiesPruned += pruned;
    stats_.lastHealAtMs = now ? now : 1u;
}

void ResyncController::noteAckReceived(uint8_t mask, uint16_t resent, uint32_t now) {
    stats_.acksRecv++;
    stats_.lastMask = mask & kResyncAll;
    if (resent) stats_.entitiesResent += resent;
    stats_.lastHealAtMs = now ? now : 1u;
}

}  // namespace luzlink
