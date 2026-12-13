// LuzLink core: S12.6 automatic desync self-healing on Ev::Resync = 26.
// Pure C++ core — zero game calls, wrap-safe uint32_t math, strict wire bounds checking.
//
// When SyncMonitor reports DESYNC over 2 consecutive 5-second checks (10 s) while neither peer is paused nor flying
// in SkyCam, ResyncController requests a targeted resync for only the mismatched axes (World, Roles, WorldState/IPLs,
// S3.1 Entity deltas, fresh Position sample) without disconnecting the session or force-teleporting the local player.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/diag.h"
#include "luzlink/entities.h"
#include "luzlink/events.h"

namespace luzlink {

enum ResyncMask : uint8_t {
    kResyncNone       = 0,
    kResyncWorld      = 1u << 0,  // S3.2 time & weather re-broadcast
    kResyncRoles      = 1u << 1,  // S1.5 lead assignment re-broadcast
    kResyncEntities   = 1u << 2,  // S3.1 Create/Update/Delete delta reconciliation
    kResyncWorldState = 1u << 3,  // S3.9 IPL / Interior EntitySet snapshot
    kResyncPositions  = 1u << 4,  // Immediate fresh Ped/Vehicle sample refresh (no player teleport)
    kResyncAll        = 0x1Fu,
};

enum class ResyncOp : uint8_t {
    Request       = 1,  // Receiver requests targeted healing; entityIds = sender's known remote NetIds
    EntitySummary = 2,  // Owner sends authoritative list of its owned visible NetIds so receiver can prune orphans
    Ack           = 3,  // Owner confirms resync burst applied
};

constexpr size_t kMaxResyncEntityIds = 128;

struct ResyncEvent {
    ResyncOp op = ResyncOp::Request;
    uint8_t mask = 0;
    uint32_t seq = 0;
    uint16_t entitiesResent = 0;
    uint16_t entitiesPruned = 0;
    std::vector<NetId> entityIds;  // <= kMaxResyncEntityIds
};

std::vector<uint8_t> encodeEvent(const ResyncEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, ResyncEvent& out);

std::string resyncMaskText(uint8_t mask, bool german = false);

struct ResyncStats {
    uint32_t autoTriggered = 0;
    uint32_t manualTriggered = 0;
    uint32_t requestsSent = 0;
    uint32_t requestsRecv = 0;
    uint32_t summariesRecv = 0;
    uint32_t acksRecv = 0;
    uint32_t entitiesResent = 0;
    uint32_t entitiesPruned = 0;
    uint8_t consecutiveDesync = 0;
    uint8_t lastMask = 0;
    uint32_t lastRequestAtMs = 0;
    uint32_t lastHealAtMs = 0;
};

class ResyncController {
public:
    static constexpr uint8_t kTriggerChecks = 2;      // 2 consecutive 5 s SyncChecks in DESYNC
    static constexpr uint32_t kAutoCooldownMs = 15000;
    static constexpr uint32_t kManualCooldownMs = 2000;
    static constexpr uint32_t kLocalFallbackMs = 10000;

    void reset(uint32_t now = 0);

    // Inspects SyncMonitor's latest SyncReport. Returns true and populates outReq when a targeted
    // Ev::Resync Request should be posted to the peer.
    bool onSyncReport(const SyncReport& report, uint32_t now, bool peerPaused, bool flying,
                      const std::vector<NetId>& knownRemoteIds, ResyncEvent& outReq);

    // Explicit F4 manual resync trigger ("Welt neu abgleichen").
    bool requestManual(uint8_t mask, uint32_t now, const std::vector<NetId>& knownRemoteIds, ResyncEvent& outReq);

    // Derives the minimal resync bitmask from a SyncReport's mismatched axes.
    static uint8_t maskForReport(const SyncReport& report);

    void noteRequestReceived(uint8_t mask, uint16_t resent, uint32_t now);
    void noteSummaryReceived(uint16_t pruned, uint32_t now);
    void noteAckReceived(uint8_t mask, uint16_t resent, uint32_t now);

    const ResyncStats& stats() const { return stats_; }

private:
    static int32_t timeDiff(uint32_t now, uint32_t then) { return static_cast<int32_t>(now - then); }
    static std::vector<NetId> clampIds(const std::vector<NetId>& ids);

    ResyncStats stats_{};
    uint32_t seq_ = 0;
    uint32_t lastChecksIn_ = 0;
    uint32_t desyncSinceMs_ = 0;
};

}  // namespace luzlink
