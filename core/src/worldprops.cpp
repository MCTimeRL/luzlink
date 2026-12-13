#include "luzlink/worldprops.h"

#include <algorithm>
#include <cmath>

#include "luzlink/interp.h"
#include "luzlink/wire.h"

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

int16_t quantDoorRatio(float ratio) {
    if (!std::isfinite(ratio)) return 0;
    const double clamped = std::clamp(static_cast<double>(ratio), -1.0, 1.0);
    return static_cast<int16_t>(std::lround(clamped / kDoorRatioStep));
}

void writeDoor(const DoorState& d, Writer& w) {
    w.u64(d.doorId);
    w.i32(quantPos(d.anchor.x));
    w.i32(quantPos(d.anchor.y));
    w.i32(quantPos(d.anchor.z));
    w.i16(quantDoorRatio(d.openRatio));
    w.u8(d.flags);
    w.u8(d.byHost ? 1u : 0u);
    w.u32(d.epoch);
    w.u32(d.timeMs);
}

bool readDoor(Reader& r, DoorState& out) {
    DoorState d;
    d.doorId = r.u64();
    const float ax = r.i32() * kPosStep;
    const float ay = r.i32() * kPosStep;
    const float az = r.i32() * kPosStep;
    d.anchor = {ax, ay, az};
    const int16_t qRatio = r.i16();
    d.flags = r.u8();
    const uint8_t meta = r.u8();
    d.epoch = r.u32();
    d.timeMs = r.u32();
    if (!r.ok()) return false;
    if (d.doorId == 0) return false;
    if (!finitePos(d.anchor)) return false;
    if (qRatio < -10000 || qRatio > 10000) return false;
    if ((d.flags & ~0x1Fu) != 0) return false;
    if ((meta & ~0x01u) != 0) return false;
    d.openRatio = static_cast<float>(qRatio) * kDoorRatioStep;
    d.byHost = (meta & 1u) != 0;
    out = d;
    return true;
}

uint8_t sanitizeDoorFlags(uint8_t flags) {
    flags &= 0x1Fu;
    // Unlocked and Locked are mutually exclusive; Locked takes precedence if both bits were set.
    if ((flags & kDoorFlagLocked) && (flags & kDoorFlagUnlocked))
        flags &= static_cast<uint8_t>(~kDoorFlagUnlocked);
    return flags;
}

}  // namespace

const char* pickupKindName(PickupKind k, bool german) {
    switch (k) {
    case PickupKind::GenericProp: return german ? "Gegenstand" : "Prop";
    case PickupKind::Weapon: return german ? "Waffe" : "Weapon";
    case PickupKind::Ammo: return german ? "Munition" : "Ammo";
    case PickupKind::Health: return german ? "Heilung" : "Health";
    case PickupKind::Armour: return german ? "Rüstung" : "Armour";
    case PickupKind::Cash: return german ? "Beute" : "Cash";
    default: return "?";
    }
}

WorldPropEvent WorldPropEvent::makeDoorUpdate(const DoorState& d) {
    WorldPropEvent e;
    e.op = WorldPropOp::DoorUpdate;
    e.door = d;
    return e;
}

WorldPropEvent WorldPropEvent::makeDoorSnapshot(std::vector<DoorState> doors) {
    WorldPropEvent e;
    e.op = WorldPropOp::DoorSnapshot;
    if (doors.size() > kMaxWorldDoors) doors.resize(kMaxWorldDoors);
    e.snapshot = std::move(doors);
    return e;
}

WorldPropEvent WorldPropEvent::makePickupClaim(const PickupClaim& c) {
    WorldPropEvent e;
    e.op = WorldPropOp::PickupClaim;
    e.claim = c;
    return e;
}

WorldPropEvent WorldPropEvent::makePickupGrant(const PickupGrant& g) {
    WorldPropEvent e;
    e.op = WorldPropOp::PickupGrant;
    e.grant = g;
    return e;
}

WorldPropEvent WorldPropEvent::makePickupDeny(const PickupDeny& d) {
    WorldPropEvent e;
    e.op = WorldPropOp::PickupDeny;
    e.deny = d;
    return e;
}

WorldPropEvent WorldPropEvent::makePropBroken(const PropBroken& b) {
    WorldPropEvent e;
    e.op = WorldPropOp::PropBroken;
    e.broken = b;
    return e;
}

std::vector<uint8_t> encodeEvent(const WorldPropEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::WorldProp));
    w.u8(static_cast<uint8_t>(e.op));
    switch (e.op) {
    case WorldPropOp::DoorUpdate:
        writeDoor(e.door, w);
        break;
    case WorldPropOp::DoorSnapshot: {
        const size_t n = std::min(e.snapshot.size(), kMaxWorldDoors);
        w.u8(static_cast<uint8_t>(n));
        for (size_t i = 0; i < n; ++i) writeDoor(e.snapshot[i], w);
        break;
    }
    case WorldPropOp::PickupClaim:
        w.u16(e.claim.netId);
        w.u32(e.claim.claimSeq);
        w.u32(e.claim.timeMs);
        w.i32(quantPos(e.claim.claimantPos.x));
        w.i32(quantPos(e.claim.claimantPos.y));
        w.i32(quantPos(e.claim.claimantPos.z));
        break;
    case WorldPropOp::PickupGrant:
        w.u16(e.grant.netId);
        w.u8(static_cast<uint8_t>(e.grant.winner));
        w.u8(static_cast<uint8_t>(e.grant.kind));
        w.u32(e.grant.itemHash);
        w.u32(std::min(e.grant.amount, kMaxPickupAmount));
        w.u32(e.grant.timeMs);
        w.i32(quantPos(e.grant.pos.x));
        w.i32(quantPos(e.grant.pos.y));
        w.i32(quantPos(e.grant.pos.z));
        break;
    case WorldPropOp::PickupDeny:
        w.u16(e.deny.netId);
        w.u8(static_cast<uint8_t>(e.deny.reason));
        w.u32(e.deny.timeMs);
        break;
    case WorldPropOp::PropBroken:
        w.u16(e.broken.netId);
        w.i16(std::clamp(e.broken.partIndex, kMinPropPartIndex, kMaxPropPartIndex));
        w.u32(e.broken.timeMs);
        w.i32(quantPos(e.broken.pos.x));
        w.i32(quantPos(e.broken.pos.y));
        w.i32(quantPos(e.broken.pos.z));
        break;
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, WorldPropEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::WorldProp)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t op = r.u8();
    if (!r.ok() || op > static_cast<uint8_t>(WorldPropOp::PropBroken)) return false;

    WorldPropEvent e;
    e.op = static_cast<WorldPropOp>(op);
    switch (e.op) {
    case WorldPropOp::DoorUpdate:
        if (!readDoor(r, e.door)) return false;
        break;
    case WorldPropOp::DoorSnapshot: {
        const uint8_t count = r.u8();
        if (!r.ok() || count > kMaxWorldDoors) return false;
        e.snapshot.reserve(count);
        for (uint8_t i = 0; i < count; ++i) {
            DoorState d;
            if (!readDoor(r, d)) return false;
            // Reject duplicate door IDs inside one snapshot packet.
            for (const auto& prev : e.snapshot)
                if (prev.doorId == d.doorId) return false;
            e.snapshot.push_back(d);
        }
        break;
    }
    case WorldPropOp::PickupClaim: {
        e.claim.netId = r.u16();
        e.claim.claimSeq = r.u32();
        e.claim.timeMs = r.u32();
        const float px = r.i32() * kPosStep;
        const float py = r.i32() * kPosStep;
        const float pz = r.i32() * kPosStep;
        e.claim.claimantPos = {px, py, pz};
        if (!r.ok() || e.claim.netId == 0 || !finitePos(e.claim.claimantPos)) return false;
        break;
    }
    case WorldPropOp::PickupGrant: {
        e.grant.netId = r.u16();
        const uint8_t winner = r.u8();
        const uint8_t kind = r.u8();
        e.grant.itemHash = r.u32();
        e.grant.amount = r.u32();
        e.grant.timeMs = r.u32();
        const float px = r.i32() * kPosStep;
        const float py = r.i32() * kPosStep;
        const float pz = r.i32() * kPosStep;
        e.grant.pos = {px, py, pz};
        if (!r.ok()) return false;
        if (e.grant.netId == 0 || winner > static_cast<uint8_t>(PickupWinner::Guest) ||
            kind > static_cast<uint8_t>(PickupKind::Cash) || e.grant.amount > kMaxPickupAmount ||
            !finitePos(e.grant.pos))
            return false;
        e.grant.winner = static_cast<PickupWinner>(winner);
        e.grant.kind = static_cast<PickupKind>(kind);
        break;
    }
    case WorldPropOp::PickupDeny: {
        e.deny.netId = r.u16();
        const uint8_t reason = r.u8();
        e.deny.timeMs = r.u32();
        if (!r.ok() || e.deny.netId == 0 || reason > static_cast<uint8_t>(PickupDenyReason::Invalid)) return false;
        e.deny.reason = static_cast<PickupDenyReason>(reason);
        break;
    }
    case WorldPropOp::PropBroken: {
        e.broken.netId = r.u16();
        e.broken.partIndex = r.i16();
        e.broken.timeMs = r.u32();
        const float px = r.i32() * kPosStep;
        const float py = r.i32() * kPosStep;
        const float pz = r.i32() * kPosStep;
        e.broken.pos = {px, py, pz};
        if (!r.ok() || e.broken.netId == 0 || e.broken.partIndex < kMinPropPartIndex ||
            e.broken.partIndex > kMaxPropPartIndex || !finitePos(e.broken.pos))
            return false;
        break;
    }
    }
    if (!r.atEnd()) return false;
    out = std::move(e);
    return true;
}

// ---- WorldPropSync ----------------------------------------------------------------------------------------------

void WorldPropSync::reset(bool host, bool keepDoors) {
    host_ = host;
    if (!keepDoors) doors_.clear();
    pendingClaims_.clear();
    awardedRing_.clear();
    brokenRing_.clear();
    claimSeq_ = 0;
    pending_ = WorldPropDrain{};
    const uint16_t keptDoors = static_cast<uint16_t>(doors_.size());
    stats_ = WorldPropStats{};
    stats_.host = host;
    stats_.activeDoors = keptDoors;
}

void WorldPropSync::evictDoorIfFull() {
    if (doors_.size() < kMaxWorldDoors) return;
    // Prefer evicting the oldest non-mission door; fall back to oldest overall if all 64 are mission doors.
    auto victim = doors_.end();
    for (auto it = doors_.begin(); it != doors_.end(); ++it) {
        if ((it->second.state.flags & kDoorFlagMission) != 0) continue;
        if (victim == doors_.end() || timeDiff(it->second.lastTouchMs, victim->second.lastTouchMs) < 0)
            victim = it;
    }
    if (victim == doors_.end()) {
        for (auto it = doors_.begin(); it != doors_.end(); ++it) {
            if (victim == doors_.end() || timeDiff(it->second.lastTouchMs, victim->second.lastTouchMs) < 0)
                victim = it;
        }
    }
    if (victim != doors_.end()) {
        doors_.erase(victim);
        stats_.doorEvictions++;
    }
}

bool WorldPropSync::onLocalDoorChange(uint64_t doorId, Vec3 anchor, float openRatio, uint8_t flags, uint32_t now,
                                      const WorldPropConfig& cfg) {
    if (!cfg.doorsEnabled || doorId == 0 || !finitePos(anchor) || !std::isfinite(openRatio)) return false;
    openRatio = std::clamp(openRatio, -1.f, 1.f);
    flags = sanitizeDoorFlags(flags);
    // Guests cannot author mission door overrides.
    if (!host_) flags &= static_cast<uint8_t>(~kDoorFlagMission);

    const uint32_t stamp = now ? now : 1u;
    const auto it = doors_.find(doorId);
    if (it != doors_.end()) {
        auto& slot = it->second;
        // Strict host authority for mission doors: guest never overrides a host-pinned mission door.
        if (!host_ && (slot.state.flags & kDoorFlagMission)) {
            stats_.doorConflictsDenied++;
            return false;
        }
        // Echo suppression right after applying a remote door update (avoids ping-pong).
        if (slot.remoteAppliedAtMs != 0 &&
            timeDiff(now, slot.remoteAppliedAtMs) < static_cast<int32_t>(kDoorEchoSuppressMs)) {
            const bool similarRatio = std::fabs(openRatio - slot.remoteAppliedRatio) < 0.15f;
            const uint8_t coreMask = kDoorFlagUnlocked | kDoorFlagLocked | kDoorFlagBroken;
            if (similarRatio && (flags & coreMask) == (slot.remoteAppliedFlags & coreMask)) {
                stats_.doorEchoSuppressed++;
                return false;
            }
        }
        // Delta & rate guard.
        const float minDelta = std::clamp(cfg.doorRatioDelta, 0.01f, 0.5f);
        const bool ratioChanged = std::fabs(openRatio - slot.state.openRatio) >= minDelta;
        const bool flagsChanged = flags != slot.state.flags;
        const bool forceEdge = (flags & (kDoorFlagBroken | kDoorFlagForceClose)) != 0 &&
                               ((slot.state.flags & (kDoorFlagBroken | kDoorFlagForceClose)) !=
                                (flags & (kDoorFlagBroken | kDoorFlagForceClose)));
        if (!ratioChanged && !flagsChanged && !forceEdge) return false;
        if (!flagsChanged && !forceEdge && slot.lastSentMs != 0 &&
            timeDiff(now, slot.lastSentMs) < static_cast<int32_t>(kDoorMinSendIntervalMs)) {
            return false;
        }

        slot.state.anchor = anchor;
        slot.state.openRatio = openRatio;
        slot.state.flags = flags;
        slot.state.byHost = host_;
        slot.state.epoch++;
        slot.state.timeMs = now;
        slot.lastTouchMs = stamp;
        slot.lastSentMs = stamp;
        slot.remoteAppliedAtMs = 0;

        pending_.outgoing.push_back(WorldPropEvent::makeDoorUpdate(slot.state));
        stats_.doorUpdatesSent++;
        return true;
    }

    evictDoorIfFull();
    DoorSlot slot;
    slot.state.doorId = doorId;
    slot.state.anchor = anchor;
    slot.state.openRatio = openRatio;
    slot.state.flags = flags;
    slot.state.byHost = host_;
    slot.state.epoch = 1;
    slot.state.timeMs = now;
    slot.lastTouchMs = stamp;
    slot.lastSentMs = stamp;
    doors_[doorId] = slot;

    pending_.outgoing.push_back(WorldPropEvent::makeDoorUpdate(slot.state));
    stats_.doorUpdatesSent++;
    return true;
}

bool WorldPropSync::queueDoorSnapshot(uint32_t /*now*/, const WorldPropConfig& cfg) {
    if (!cfg.doorsEnabled || doors_.empty()) return false;
    std::vector<DoorState> list;
    list.reserve(std::min(doors_.size(), kMaxWorldDoors));
    for (const auto& [id, slot] : doors_) {
        (void)id;
        if (list.size() >= kMaxWorldDoors) break;
        if (!host_ && (slot.state.flags & kDoorFlagMission)) continue;
        list.push_back(slot.state);
    }
    if (list.empty()) return false;
    pending_.outgoing.push_back(WorldPropEvent::makeDoorSnapshot(std::move(list)));
    stats_.doorSnapshotsSent++;
    return true;
}

bool WorldPropSync::applyRemoteDoor(const DoorState& raw, uint32_t now) {
    if (raw.doorId == 0 || !finitePos(raw.anchor) || !std::isfinite(raw.openRatio)) return false;
    DoorState in = raw;
    in.openRatio = std::clamp(in.openRatio, -1.f, 1.f);
    in.flags = sanitizeDoorFlags(in.flags);
    // Trust role authority: a packet arriving at Host came from Guest, and arriving at Guest came from Host.
    in.byHost = !host_;
    if (!in.byHost) in.flags &= static_cast<uint8_t>(~kDoorFlagMission);

    const uint32_t stamp = now ? now : 1u;
    const auto it = doors_.find(in.doorId);
    if (it != doors_.end()) {
        auto& slot = it->second;
        // Host owns mission doors strictly.
        if (host_ && (slot.state.flags & kDoorFlagMission)) {
            stats_.doorConflictsDenied++;
            return false;
        }
        // Host mission override always supersedes guest non-mission state.
        const bool hostMissionOverride = !host_ && ((in.flags & kDoorFlagMission) != 0);
        if (!hostMissionOverride) {
            if (in.epoch < slot.state.epoch) {
                stats_.doorConflictsDenied++;
                return false;
            }
            if (in.epoch == slot.state.epoch) {
                // Equal epoch tiebreak: host wins over guest; if same author side, newer timestamp wins.
                if (slot.state.byHost && !in.byHost) {
                    stats_.doorConflictsDenied++;
                    return false;
                }
                if (slot.state.byHost == in.byHost && timeDiff(in.timeMs, slot.state.timeMs) <= 0) {
                    stats_.doorConflictsDenied++;
                    return false;
                }
            }
        }
        slot.state = in;
        slot.lastTouchMs = stamp;
        slot.remoteAppliedAtMs = stamp;
        slot.remoteAppliedRatio = in.openRatio;
        slot.remoteAppliedFlags = in.flags;
        pending_.doorApplies.push_back({in});
        return true;
    }

    evictDoorIfFull();
    DoorSlot slot;
    slot.state = in;
    slot.lastTouchMs = stamp;
    slot.remoteAppliedAtMs = stamp;
    slot.remoteAppliedRatio = in.openRatio;
    slot.remoteAppliedFlags = in.flags;
    doors_[in.doorId] = slot;
    pending_.doorApplies.push_back({in});
    return true;
}

void WorldPropSync::markAwarded(NetId netId) {
    if (netId == 0 || isPickupAwarded(netId)) return;
    if (awardedRing_.size() >= kAwardedHistory) awardedRing_.pop_front();
    awardedRing_.push_back(netId);
}

void WorldPropSync::markBroken(NetId netId) {
    if (netId == 0 || isPropBroken(netId)) return;
    if (brokenRing_.size() >= kBrokenHistory) brokenRing_.pop_front();
    brokenRing_.push_back(netId);
}

bool WorldPropSync::isPickupAwarded(NetId netId) const {
    return std::find(awardedRing_.begin(), awardedRing_.end(), netId) != awardedRing_.end();
}

bool WorldPropSync::isPropBroken(NetId netId) const {
    return std::find(brokenRing_.begin(), brokenRing_.end(), netId) != brokenRing_.end();
}

bool WorldPropSync::claimLocalOwnedPickup(NetId netId, PickupKind kind, uint32_t itemHash, uint32_t amount, Vec3 pos,
                                          uint32_t now, const WorldPropConfig& cfg) {
    if (!cfg.pickupsEnabled || netId == 0 || !finitePos(pos) || isPickupAwarded(netId)) return false;
    markAwarded(netId);
    pendingClaims_.erase(netId);

    PickupGrant g;
    g.netId = netId;
    g.winner = host_ ? PickupWinner::Host : PickupWinner::Guest;
    g.kind = kind;
    g.itemHash = itemHash;
    g.amount = std::min(amount, kMaxPickupAmount);
    g.timeMs = now;
    g.pos = pos;

    pending_.outgoing.push_back(WorldPropEvent::makePickupGrant(g));
    pending_.ownerPickupRemovals.push_back(netId);
    stats_.pickupGrantsSent++;
    stats_.pickupWonLocal++;
    return true;
}

bool WorldPropSync::requestRemotePickup(NetId netId, Vec3 myPos, uint32_t now, const WorldPropConfig& cfg) {
    if (!cfg.pickupsEnabled || netId == 0 || !finitePos(myPos) || isPickupAwarded(netId)) return false;
    const uint32_t stamp = now ? now : 1u;
    const auto it = pendingClaims_.find(netId);
    if (it != pendingClaims_.end() &&
        timeDiff(now, it->second.lastSentMs) < static_cast<int32_t>(kPickupClaimRetryMs)) {
        return false;
    }
    if (it == pendingClaims_.end()) {
        pendingClaims_[netId] = {stamp, stamp};
    } else {
        it->second.lastSentMs = stamp;
    }

    PickupClaim c;
    c.netId = netId;
    c.claimSeq = ++claimSeq_;
    c.timeMs = now;
    c.claimantPos = myPos;
    pending_.outgoing.push_back(WorldPropEvent::makePickupClaim(c));
    stats_.pickupClaimsSent++;
    return true;
}

bool WorldPropSync::reportLocalPropBroken(NetId netId, int16_t partIndex, Vec3 pos, uint32_t now,
                                          const WorldPropConfig& cfg) {
    if (!cfg.objectsEnabled || netId == 0 || !finitePos(pos) || isPropBroken(netId)) return false;
    markBroken(netId);

    PropBroken b;
    b.netId = netId;
    b.partIndex = std::clamp(partIndex, kMinPropPartIndex, kMaxPropPartIndex);
    b.timeMs = now;
    b.pos = pos;
    pending_.outgoing.push_back(WorldPropEvent::makePropBroken(b));
    stats_.propsBrokenSent++;
    return true;
}

bool WorldPropSync::onEvent(const WorldPropEvent& ev, uint32_t now, const WorldPropConfig& cfg,
                            const PickupMeta* claimedPickup) {
    switch (ev.op) {
    case WorldPropOp::DoorUpdate:
        if (!cfg.doorsEnabled) return true;
        stats_.doorUpdatesRecv++;
        return applyRemoteDoor(ev.door, now);

    case WorldPropOp::DoorSnapshot:
        if (!cfg.doorsEnabled) return true;
        stats_.doorSnapshotsRecv++;
        for (const auto& d : ev.snapshot) applyRemoteDoor(d, now);
        return true;

    case WorldPropOp::PickupClaim: {
        if (!cfg.pickupsEnabled) return true;
        stats_.pickupClaimsRecv++;
        const NetId id = ev.claim.netId;
        if (id == 0 || !finitePos(ev.claim.claimantPos)) {
            return false;
        }
        if (isPickupAwarded(id)) {
            pending_.outgoing.push_back(WorldPropEvent::makePickupDeny({id, PickupDenyReason::AlreadyTaken, now}));
            stats_.pickupDeniesSent++;
            return true;
        }
        if (!claimedPickup || !claimedPickup->owned || !finitePos(claimedPickup->pos)) {
            pending_.outgoing.push_back(WorldPropEvent::makePickupDeny({id, PickupDenyReason::NotOwned, now}));
            stats_.pickupDeniesSent++;
            return true;
        }
        const float maxDist = std::clamp(cfg.maxClaimDistM, 1.f, 30.f);
        if (length(ev.claim.claimantPos - claimedPickup->pos) > maxDist) {
            pending_.outgoing.push_back(WorldPropEvent::makePickupDeny({id, PickupDenyReason::TooFar, now}));
            stats_.pickupDeniesSent++;
            return true;
        }

        // First claimant wins: award exactly once, notify claimant, and remove S3.1 entity locally.
        markAwarded(id);
        pendingClaims_.erase(id);
        PickupGrant g;
        g.netId = id;
        g.winner = host_ ? PickupWinner::Guest : PickupWinner::Host;  // The remote claimant won!
        g.kind = claimedPickup->kind;
        g.itemHash = claimedPickup->itemHash;
        g.amount = std::min(claimedPickup->amount, kMaxPickupAmount);
        g.timeMs = now;
        g.pos = claimedPickup->pos;
        pending_.outgoing.push_back(WorldPropEvent::makePickupGrant(g));
        pending_.ownerPickupRemovals.push_back(id);
        stats_.pickupGrantsSent++;
        stats_.pickupWonPeer++;
        return true;
    }

    case WorldPropOp::PickupGrant: {
        if (!cfg.pickupsEnabled) return true;
        stats_.pickupGrantsRecv++;
        if (ev.grant.netId == 0 || !finitePos(ev.grant.pos)) return false;
        if (isPickupAwarded(ev.grant.netId)) return true;  // Strictly idempotent!
        markAwarded(ev.grant.netId);
        pendingClaims_.erase(ev.grant.netId);
        const bool iWon = (ev.grant.winner == PickupWinner::Host) == host_;
        if (iWon) stats_.pickupWonLocal++;
        else stats_.pickupWonPeer++;
        pending_.pickupResolves.push_back({ev.grant, iWon});
        return true;
    }

    case WorldPropOp::PickupDeny:
        if (!cfg.pickupsEnabled) return true;
        stats_.pickupDeniesRecv++;
        if (ev.deny.netId == 0) return false;
        pendingClaims_.erase(ev.deny.netId);
        if (ev.deny.reason == PickupDenyReason::AlreadyTaken) markAwarded(ev.deny.netId);
        return true;

    case WorldPropOp::PropBroken:
        if (!cfg.objectsEnabled) return true;
        stats_.propsBrokenRecv++;
        if (ev.broken.netId == 0 || !finitePos(ev.broken.pos)) return false;
        if (isPropBroken(ev.broken.netId)) return true;
        markBroken(ev.broken.netId);
        pending_.propBreaks.push_back({ev.broken});
        return true;
    }
    return false;
}

WorldPropDrain WorldPropSync::drain(uint32_t now) {
    // Expire stale pending pickup claims (e.g., if owner left range or entity disappeared).
    for (auto it = pendingClaims_.begin(); it != pendingClaims_.end();) {
        if (timeDiff(now, it->second.firstMs) >= static_cast<int32_t>(kPickupClaimExpireMs))
            it = pendingClaims_.erase(it);
        else
            ++it;
    }
    WorldPropDrain out = std::move(pending_);
    pending_ = WorldPropDrain{};
    return out;
}

const DoorState* WorldPropSync::findDoor(uint64_t doorId) const {
    const auto it = doors_.find(doorId);
    return it == doors_.end() ? nullptr : &it->second.state;
}

std::vector<DoorState> WorldPropSync::allDoors() const {
    std::vector<DoorState> out;
    out.reserve(doors_.size());
    for (const auto& [id, slot] : doors_) {
        (void)id;
        out.push_back(slot.state);
    }
    return out;
}

WorldPropStats WorldPropSync::stats() const {
    WorldPropStats s = stats_;
    s.host = host_;
    s.activeDoors = static_cast<uint16_t>(doors_.size());
    uint16_t mCount = 0;
    for (const auto& [id, slot] : doors_) {
        (void)id;
        if (slot.state.flags & kDoorFlagMission) mCount++;
    }
    s.missionDoors = mCount;
    s.pendingClaims = static_cast<uint16_t>(pendingClaims_.size());
    return s;
}

}  // namespace luzlink
