#include "luzlink/robbery.h"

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
    return static_cast<int32_t>(std::clamp(std::round(static_cast<double>(v) / kPosStep), -2147483647.0, 2147483647.0));
}

}  // namespace

const char* robberyOpName(RobberyOp op) {
    switch (op) {
    case RobberyOp::StoreThreat: return "StoreThreat";
    case RobberyOp::StoreState: return "StoreState";
    case RobberyOp::LootClaim: return "LootClaim";
    case RobberyOp::LootGrant: return "LootGrant";
    case RobberyOp::LootDeny: return "LootDeny";
    case RobberyOp::LootSplit: return "LootSplit";
    case RobberyOp::HostageIntimidate: return "HostageIntimidate";
    case RobberyOp::HostageReaction: return "HostageReaction";
    case RobberyOp::EscapeCover: return "EscapeCover";
    case RobberyOp::EscapeClear: return "EscapeClear";
    default: return "?";
    }
}

const char* robberyPhaseName(RobberyPhase p, bool german) {
    switch (p) {
    case RobberyPhase::Idle: return german ? "Bereit" : "Idle";
    case RobberyPhase::Threatened: return german ? "Bedroht" : "Threatened";
    case RobberyPhase::Emptying: return german ? "Kasse leeren" : "Emptying";
    case RobberyPhase::LootReady: return german ? "Beute bereit" : "Loot ready";
    case RobberyPhase::Escaping: return german ? "Flucht" : "Escaping";
    case RobberyPhase::Cooldown: return german ? "Abklingzeit" : "Cooldown";
    default: return "?";
    }
}

const char* hostageReactionName(HostageReaction r, bool german) {
    switch (r) {
    case HostageReaction::None: return german ? "Keine" : "None";
    case HostageReaction::HandsUp: return german ? "Hände hoch" : "Hands up";
    case HostageReaction::Cower: return german ? "Ducken" : "Cower";
    case HostageReaction::Flee: return german ? "Flucht" : "Flee";
    case HostageReaction::Fight: return german ? "Gegenwehr" : "Fight";
    case HostageReaction::Released: return german ? "Frei" : "Released";
    default: return "?";
    }
}

const char* lootSplitModeName(LootSplitMode m, bool german) {
    switch (m) {
    case LootSplitMode::Split5050: return german ? "50/50 teilen" : "50/50 split";
    case LootSplitMode::TakerKeepsAll: return german ? "Finder behält alles" : "Finder keeps 100%";
    default: return "?";
    }
}

std::vector<uint8_t> encodeEvent(const RobberyEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Robbery));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.flags & kRobFlagValidMask));
    w.u32(e.seq);
    w.u32(e.robberyId);
    w.u16(e.targetNetId);
    w.i32(std::clamp(e.amount, 0, kMaxLootPerClaim));
    w.u8(e.progress);
    w.u8(e.state);
    w.i32(quantPos(e.pos.x));
    w.i32(quantPos(e.pos.y));
    w.i32(quantPos(e.pos.z));
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, RobberyEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Robbery)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    const uint8_t flags = r.u8();
    const uint32_t seq = r.u32();
    const uint32_t robberyId = r.u32();
    const NetId targetNetId = r.u16();
    const int32_t amount = r.i32();
    const uint8_t progress = r.u8();
    const uint8_t state = r.u8();
    const Vec3 pos{r.i32() * kPosStep, r.i32() * kPosStep, r.i32() * kPosStep};
    if (!r.ok() || !r.atEnd()) return false;

    if (opRaw > static_cast<uint8_t>(RobberyOp::EscapeClear)) return false;
    if ((flags & ~kRobFlagValidMask) != 0) return false;
    if (amount < 0 || amount > kMaxLootPerClaim) return false;
    if (!finitePos(pos)) return false;

    const auto op = static_cast<RobberyOp>(opRaw);
    if (op == RobberyOp::StoreState) {
        if (progress > 100 || state > static_cast<uint8_t>(RobberyPhase::Cooldown)) return false;
    } else if (op == RobberyOp::HostageReaction) {
        if (targetNetId == 0 || state > static_cast<uint8_t>(HostageReaction::Released)) return false;
    } else if (op == RobberyOp::HostageIntimidate) {
        if (targetNetId == 0) return false;
    } else if (op == RobberyOp::LootClaim || op == RobberyOp::LootGrant || op == RobberyOp::LootSplit) {
        if (robberyId == 0 && targetNetId == 0) return false;
    }

    out.op = op;
    out.flags = flags;
    out.seq = seq;
    out.robberyId = robberyId;
    out.targetNetId = targetNetId;
    out.amount = amount;
    out.progress = progress;
    out.state = state;
    out.pos = pos;
    return true;
}

void RobberySync::reset(bool host, uint32_t now) {
    (void)now;
    host_ = host;
    stats_ = RobberyStats{};
    stats_.host = host;
    store_ = StoreStateData{};
    storeCooldownUntil_.clear();
    hostages_.clear();
    claimed_.fill({});
    claimCursor_ = 0;
    nextSeq_ = 1;
    nextRobberyId_ = 1;
    lastSeqIn_ = 0;
    haveSeqIn_ = false;
    lastGuestThreatSentAt_ = 0;
    lastIntimidateSentAt_ = 0;
    lastIntimidatePed_ = 0;
    lastCoverSentAt_ = 0;
    lastCoverHidden_ = lastCoverDisguised_ = lastCoverUnseen_ = false;
    localHidden_ = localDisguised_ = localUnseen_ = false;
    peerHidden_ = peerDisguised_ = peerUnseen_ = false;
    bothHiddenSince_ = 0;
    hideoutClearedThisChase_ = false;
    pending_ = RobberyDrain{};
}

bool RobberySync::alreadyClaimed(uint32_t robberyId, NetId propNetId) const {
    for (const auto& c : claimed_) {
        if (robberyId != 0 && c.robberyId == robberyId && (propNetId == 0 || c.propNetId == propNetId)) return true;
        if (propNetId != 0 && c.propNetId == propNetId) return true;
    }
    return false;
}

void RobberySync::markClaimed(uint32_t robberyId, NetId propNetId) {
    claimed_[claimCursor_ % kClaimRingSize] = {robberyId, propNetId};
    claimCursor_++;
}

bool RobberySync::storeOnCooldown(uint32_t storeKey, uint32_t now) const {
    if (storeKey == 0) return false;
    const auto it = storeCooldownUntil_.find(storeKey);
    return it != storeCooldownUntil_.end() && timeDiff(it->second, now) > 0;
}

void RobberySync::queueOut(RobberyEvent ev) {
    ev.seq = nextSeq_++;
    pending_.outgoing.push_back(ev);
    stats_.eventsSent++;
}

void RobberySync::broadcastStoreState(uint32_t now) {
    if (!host_) return;
    store_.lastBroadcastAt = now;
    RobberyEvent ev;
    ev.op = RobberyOp::StoreState;
    ev.robberyId = store_.robberyId;
    ev.targetNetId = store_.clerkNetId;
    ev.amount = std::clamp(store_.cashAvailable, 0, kMaxLootPerClaim);
    ev.progress = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(store_.progress)), 0, 100));
    ev.state = static_cast<uint8_t>(store_.phase);
    ev.pos = store_.pos;
    if (cfg_.splitMode == LootSplitMode::Split5050) ev.flags |= kRobFlagSplit5050;
    queueOut(ev);
}

HostageReaction RobberySync::pickReaction(float distM, bool armed, bool firing, NetId pedNetId) {
    if (!armed && !firing) return HostageReaction::Flee;
    if (distM <= 12.f) return HostageReaction::HandsUp;
    if (firing || distM <= 16.f) return (pedNetId % 3u == 0) ? HostageReaction::Cower : HostageReaction::HandsUp;
    return HostageReaction::Flee;
}

void RobberySync::onLocalStoreThreat(NetId clerkNetId, uint32_t storeKey, Vec3 storePos, bool armed, bool firing,
                                     int32_t engineLootCash, uint32_t now) {
    if (!cfg_.enabled || (!armed && !firing) || !finitePos(storePos)) return;
    if (host_) {
        if (store_.phase == RobberyPhase::Idle || store_.phase == RobberyPhase::Cooldown) {
            if (storeOnCooldown(storeKey, now)) return;
            store_ = StoreStateData{};
            store_.phase = RobberyPhase::Threatened;
            store_.robberyId = nextRobberyId_++;
            store_.storeKey = storeKey;
            store_.clerkNetId = clerkNetId;
            store_.pos = storePos;
            store_.cashAvailable =
                engineLootCash > 0 ? std::clamp(engineLootCash, 1, kMaxLootPerClaim) : cfg_.defaultRegisterCash;
            store_.lastHostThreatAt = now ? now : 1;
            store_.phaseChangedAt = now ? now : 1;
            store_.alarmRaised = true;
            stats_.robberiesStarted++;
            pending_.crimeTrigger = {true, 2, storePos};
            pending_.noticeEn = "Store robbery started — hold up the clerk!";
            pending_.noticeDe = "Ladenüberfall gestartet — Kassierer in Schach halten!";
            pending_.noticeTone = 2;
            if (clerkNetId != 0) {
                pending_.hostageCommands.push_back({clerkNetId, HostageReaction::HandsUp, storePos});
            }
            broadcastStoreState(now);
            return;
        }
        // Refresh ongoing robbery threat from Host.
        if (store_.phase == RobberyPhase::Threatened || store_.phase == RobberyPhase::Emptying) {
            if (clerkNetId != 0 && store_.clerkNetId == 0) store_.clerkNetId = clerkNetId;
            if (engineLootCash > 0) store_.cashAvailable = std::clamp(engineLootCash, 1, kMaxLootPerClaim);
            store_.lastHostThreatAt = now ? now : 1;
            if (store_.phase == RobberyPhase::Threatened) {
                store_.phase = RobberyPhase::Emptying;
                store_.phaseChangedAt = now ? now : 1;
                broadcastStoreState(now);
            }
            if (firing) store_.progress = std::min(100.f, store_.progress + 8.f);
        }
    } else {
        // Guest forwards threat to Host (rate-limited at ~2.5 Hz).
        if (lastGuestThreatSentAt_ && timeDiff(now, lastGuestThreatSentAt_) < 400) return;
        lastGuestThreatSentAt_ = now ? now : 1;
        RobberyEvent ev;
        ev.op = RobberyOp::StoreThreat;
        ev.flags = static_cast<uint8_t>((armed ? kRobFlagArmed : 0u) | (firing ? kRobFlagFiring : 0u));
        ev.robberyId = storeKey;
        ev.targetNetId = clerkNetId;
        ev.amount = std::clamp(engineLootCash, 0, kMaxLootPerClaim);
        ev.pos = storePos;
        queueOut(ev);
    }
}

void RobberySync::resolveHostLoot(uint32_t robberyId, NetId propNetId, int32_t amount, Vec3 pos, bool takerIsHost,
                                  bool engineAlreadyCredited, uint32_t now) {
    const uint32_t rid = robberyId != 0 ? robberyId : store_.robberyId;
    if (alreadyClaimed(rid, propNetId)) {
        stats_.lootClaimsDenied++;
        if (!takerIsHost) {
            RobberyEvent deny;
            deny.op = RobberyOp::LootDeny;
            deny.robberyId = rid;
            deny.targetNetId = propNetId;
            deny.pos = pos;
            queueOut(deny);
        }
        return;
    }

    const int32_t gross = std::clamp(
        amount > 0 ? amount : (store_.cashAvailable > 0 ? store_.cashAvailable : cfg_.defaultRegisterCash), 1,
        kMaxLootPerClaim);
    markClaimed(rid, propNetId);
    stats_.lootClaimsWon++;

    const bool split = cfg_.splitMode == LootSplitMode::Split5050;
    const int32_t partnerShare = split ? (gross / 2) : 0;
    const int32_t takerShare = gross - partnerShare;

    if (propNetId != 0) {
        pending_.removeLootProp = true;
        pending_.removeLootPropId = propNetId;
    }

    if (takerIsHost) {
        const int32_t localDelta = engineAlreadyCredited ? -partnerShare : takerShare;
        if (localDelta != 0) {
            pending_.cashDeltas.push_back({localDelta, split, rid, split ? "robbery-split-taker" : "robbery-loot"});
        }
        stats_.totalCashEarned += takerShare;
        if (split && partnerShare > 0) {
            stats_.totalCashShared += partnerShare;
            stats_.lootSplitsSent++;
            RobberyEvent sp;
            sp.op = RobberyOp::LootSplit;
            sp.flags = kRobFlagSplit5050;
            sp.robberyId = rid;
            sp.targetNetId = propNetId;
            sp.amount = partnerShare;
            sp.pos = pos;
            queueOut(sp);
            pending_.noticeEn = "Looted $" + std::to_string(gross) + " (split 50/50: $" + std::to_string(takerShare) +
                                " you / $" + std::to_string(partnerShare) + " partner)";
            pending_.noticeDe = "Beute $" + std::to_string(gross) + " (50/50 geteilt: $" + std::to_string(takerShare) +
                                " du / $" + std::to_string(partnerShare) + " Partner)";
        } else {
            pending_.noticeEn = "Looted $" + std::to_string(gross);
            pending_.noticeDe = "Beute eingesammelt: $" + std::to_string(gross);
        }
        pending_.noticeTone = 1;
    } else {
        // Guest took the loot: send LootGrant to Guest (with takerShare) and credit Host's partnerShare locally if 50/50.
        RobberyEvent gr;
        gr.op = RobberyOp::LootGrant;
        gr.flags = split ? kRobFlagSplit5050 : 0u;
        gr.robberyId = rid;
        gr.targetNetId = propNetId;
        gr.amount = takerShare;
        gr.pos = pos;
        queueOut(gr);
        if (split && partnerShare > 0) {
            pending_.cashDeltas.push_back({partnerShare, true, rid, "robbery-split-partner"});
            stats_.totalCashEarned += partnerShare;
            stats_.totalCashShared += partnerShare;
            stats_.lootSplitsRecv++;
            pending_.noticeEn = "Partner shared robbery loot: +$" + std::to_string(partnerShare);
            pending_.noticeDe = "Partner hat Beute geteilt: +$" + std::to_string(partnerShare);
            pending_.noticeTone = 1;
        }
    }

    if (store_.robberyId == rid &&
        (store_.phase == RobberyPhase::Threatened || store_.phase == RobberyPhase::Emptying ||
         store_.phase == RobberyPhase::LootReady)) {
        store_.phase = RobberyPhase::Escaping;
        store_.progress = 100.f;
        store_.cashAvailable = 0;
        store_.phaseChangedAt = now ? now : 1;
        if (store_.storeKey != 0) storeCooldownUntil_[store_.storeKey] = now + cfg_.storeCooldownMs;
        stats_.robberiesCompleted++;
        broadcastStoreState(now);
    }
}

bool RobberySync::claimLoot(uint32_t robberyId, NetId propNetId, int32_t amount, Vec3 pos, bool engineAlreadyCredited,
                            uint32_t now) {
    if (!cfg_.enabled || !finitePos(pos)) return false;
    const uint32_t rid = robberyId != 0 ? robberyId : store_.robberyId;
    if (rid == 0 && propNetId == 0) return false;
    if (alreadyClaimed(rid, propNetId)) {
        stats_.lootClaimsDenied++;
        return false;
    }
    if (host_) {
        resolveHostLoot(rid, propNetId, amount, pos, true, engineAlreadyCredited, now);
        return true;
    }
    RobberyEvent cl;
    cl.op = RobberyOp::LootClaim;
    cl.robberyId = rid;
    cl.targetNetId = propNetId;
    cl.amount = std::clamp(amount > 0 ? amount : cfg_.defaultRegisterCash, 1, kMaxLootPerClaim);
    cl.pos = pos;
    queueOut(cl);
    return true;
}

void RobberySync::onLocalIntimidate(NetId pedNetId, bool isOwner, Vec3 threatPos, float distM, bool armed, bool firing,
                                    uint32_t now) {
    if (!cfg_.enabled || !cfg_.hostages || pedNetId == 0 || !finitePos(threatPos)) return;
    if (distM > 18.f) return;

    if (isOwner) {
        auto& h = hostages_[pedNetId];
        if (hostages_.size() > kMaxHostages) {
            // Evict oldest released/expiring entry.
            NetId oldest = 0;
            int32_t minRem = 0x7FFFFFFF;
            for (const auto& [id, ent] : hostages_) {
                if (id == pedNetId) continue;
                const int32_t rem = timeDiff(ent.holdUntilMs, now);
                if (rem < minRem) {
                    minRem = rem;
                    oldest = id;
                }
            }
            if (oldest != 0) hostages_.erase(oldest);
        }
        const HostageReaction want = pickReaction(distM, armed, firing, pedNetId);
        const bool changed = h.reaction != want;
        const bool refreshDue = !h.lastNotifyAt || timeDiff(now, h.lastNotifyAt) >= 1500;
        h.reaction = want;
        h.owned = true;
        h.threatPos = threatPos;
        h.holdUntilMs = now + cfg_.hostageHoldMs;
        if (changed) stats_.hostagesIntimidated++;
        if (changed || refreshDue) {
            h.lastNotifyAt = now ? now : 1;
            pending_.hostageCommands.push_back({pedNetId, want, threatPos});
            RobberyEvent ev;
            ev.op = RobberyOp::HostageReaction;
            ev.targetNetId = pedNetId;
            ev.state = static_cast<uint8_t>(want);
            ev.pos = threatPos;
            queueOut(ev);
        }
    } else {
        if (lastIntimidatePed_ == pedNetId && lastIntimidateSentAt_ && timeDiff(now, lastIntimidateSentAt_) < 500)
            return;
        lastIntimidatePed_ = pedNetId;
        lastIntimidateSentAt_ = now ? now : 1;
        RobberyEvent ev;
        ev.op = RobberyOp::HostageIntimidate;
        ev.flags = static_cast<uint8_t>((armed ? kRobFlagArmed : 0u) | (firing ? kRobFlagFiring : 0u));
        ev.targetNetId = pedNetId;
        ev.progress = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(distM)), 0, 255));
        ev.pos = threatPos;
        queueOut(ev);
    }
}

void RobberySync::updateEscapeCover(bool coupledWanted, bool inHideoutInterior, bool disguisedVehicle, bool unseen,
                                    uint32_t now) {
    if (!cfg_.hideoutEscape || !coupledWanted) {
        localHidden_ = false;
        localDisguised_ = false;
        localUnseen_ = false;
        bothHiddenSince_ = 0;
        hideoutClearedThisChase_ = false;
        return;
    }
    localHidden_ = inHideoutInterior && unseen;
    localDisguised_ = disguisedVehicle && unseen;
    localUnseen_ = unseen;

    const bool changed = (localHidden_ != lastCoverHidden_) || (localDisguised_ != lastCoverDisguised_) ||
                         (localUnseen_ != lastCoverUnseen_);
    const bool heartbeat = !lastCoverSentAt_ || timeDiff(now, lastCoverSentAt_) >= 1500;
    if (changed || heartbeat) {
        lastCoverHidden_ = localHidden_;
        lastCoverDisguised_ = localDisguised_;
        lastCoverUnseen_ = localUnseen_;
        lastCoverSentAt_ = now ? now : 1;
        RobberyEvent ev;
        ev.op = RobberyOp::EscapeCover;
        ev.flags = static_cast<uint8_t>((localHidden_ ? kRobFlagHidden : 0u) |
                                        (localDisguised_ ? kRobFlagDisguised : 0u) |
                                        (localUnseen_ ? kRobFlagUnseen : 0u));
        queueOut(ev);
    }
}

bool RobberySync::onEvent(const RobberyEvent& ev, bool isTargetOwner, uint32_t now) {
    if (haveSeqIn_ && timeDiff(ev.seq, lastSeqIn_) <= 0) return false;
    lastSeqIn_ = ev.seq;
    haveSeqIn_ = true;
    stats_.eventsRecv++;

    switch (ev.op) {
    case RobberyOp::StoreThreat: {
        if (!host_ || !cfg_.enabled) return false;
        const bool armed = (ev.flags & kRobFlagArmed) != 0;
        const bool firing = (ev.flags & kRobFlagFiring) != 0;
        if (!armed && !firing) return false;
        if (store_.phase == RobberyPhase::Idle || store_.phase == RobberyPhase::Cooldown) {
            if (storeOnCooldown(ev.robberyId, now)) return false;
            store_ = StoreStateData{};
            store_.phase = RobberyPhase::Threatened;
            store_.robberyId = nextRobberyId_++;
            store_.storeKey = ev.robberyId;
            store_.clerkNetId = ev.targetNetId;
            store_.pos = ev.pos;
            store_.cashAvailable = ev.amount > 0 ? ev.amount : cfg_.defaultRegisterCash;
            store_.lastPeerThreatAt = now ? now : 1;
            store_.phaseChangedAt = now ? now : 1;
            store_.alarmRaised = true;
            stats_.robberiesStarted++;
            pending_.crimeTrigger = {true, 2, ev.pos};
            pending_.noticeEn = "Partner started a store robbery!";
            pending_.noticeDe = "Partner hat einen Ladenüberfall gestartet!";
            pending_.noticeTone = 2;
            if (ev.targetNetId != 0)
                pending_.hostageCommands.push_back({ev.targetNetId, HostageReaction::HandsUp, ev.pos});
            broadcastStoreState(now);
        } else if (store_.phase == RobberyPhase::Threatened || store_.phase == RobberyPhase::Emptying) {
            if (ev.targetNetId != 0 && store_.clerkNetId == 0) store_.clerkNetId = ev.targetNetId;
            store_.lastPeerThreatAt = now ? now : 1;
            if (store_.phase == RobberyPhase::Threatened) {
                store_.phase = RobberyPhase::Emptying;
                store_.phaseChangedAt = now ? now : 1;
                broadcastStoreState(now);
            }
            if (firing) store_.progress = std::min(100.f, store_.progress + 8.f);
        }
        return true;
    }
    case RobberyOp::StoreState: {
        if (host_) return false;
        const RobberyPhase prev = store_.phase;
        store_.robberyId = ev.robberyId;
        store_.clerkNetId = ev.targetNetId;
        store_.phase = static_cast<RobberyPhase>(ev.state);
        store_.progress = static_cast<float>(ev.progress);
        store_.cashAvailable = ev.amount;
        store_.pos = ev.pos;
        if (prev != store_.phase) {
            store_.phaseChangedAt = now ? now : 1;
            if (store_.phase == RobberyPhase::Threatened) {
                stats_.robberiesStarted++;
                pending_.noticeEn = "Store robbery started!";
                pending_.noticeDe = "Ladenüberfall gestartet!";
                pending_.noticeTone = 2;
            } else if (store_.phase == RobberyPhase::LootReady) {
                pending_.noticeEn = "Register open — grab the cash!";
                pending_.noticeDe = "Kasse offen — Beute einsammeln!";
                pending_.noticeTone = 1;
            } else if (store_.phase == RobberyPhase::Escaping) {
                stats_.robberiesCompleted++;
            }
        }
        if (ev.targetNetId != 0 &&
            (store_.phase == RobberyPhase::Threatened || store_.phase == RobberyPhase::Emptying)) {
            pending_.hostageCommands.push_back({ev.targetNetId, HostageReaction::HandsUp, ev.pos});
        }
        return true;
    }
    case RobberyOp::LootClaim: {
        if (!host_ || !cfg_.enabled) return false;
        resolveHostLoot(ev.robberyId, ev.targetNetId, ev.amount, ev.pos, false, false, now);
        return true;
    }
    case RobberyOp::LootGrant: {
        if (host_) return false;
        markClaimed(ev.robberyId, ev.targetNetId);
        stats_.lootClaimsWon++;
        const bool split = (ev.flags & kRobFlagSplit5050) != 0;
        if (ev.amount > 0) {
            pending_.cashDeltas.push_back({ev.amount, split, ev.robberyId, split ? "robbery-split-taker" : "robbery-loot"});
            stats_.totalCashEarned += ev.amount;
        }
        if (ev.targetNetId != 0) {
            pending_.removeLootProp = true;
            pending_.removeLootPropId = ev.targetNetId;
        }
        pending_.noticeEn = split ? ("Looted share: +$" + std::to_string(ev.amount) + " (50/50 split)")
                                  : ("Looted: +$" + std::to_string(ev.amount));
        pending_.noticeDe = split ? ("Beute-Anteil: +$" + std::to_string(ev.amount) + " (50/50 geteilt)")
                                  : ("Beute: +$" + std::to_string(ev.amount));
        pending_.noticeTone = 1;
        return true;
    }
    case RobberyOp::LootDeny: {
        if (host_) return false;
        markClaimed(ev.robberyId, ev.targetNetId);
        stats_.lootClaimsDenied++;
        return true;
    }
    case RobberyOp::LootSplit: {
        if (!cfg_.enabled || ev.amount <= 0) return false;
        markClaimed(ev.robberyId, ev.targetNetId);
        stats_.lootSplitsRecv++;
        stats_.totalCashEarned += ev.amount;
        stats_.totalCashShared += ev.amount;
        pending_.cashDeltas.push_back({ev.amount, true, ev.robberyId, "robbery-split-partner"});
        if (ev.targetNetId != 0) {
            pending_.removeLootProp = true;
            pending_.removeLootPropId = ev.targetNetId;
        }
        pending_.noticeEn = "Partner shared robbery loot: +$" + std::to_string(ev.amount);
        pending_.noticeDe = "Partner hat Beute geteilt: +$" + std::to_string(ev.amount);
        pending_.noticeTone = 1;
        return true;
    }
    case RobberyOp::HostageIntimidate: {
        if (!cfg_.enabled || !cfg_.hostages || !isTargetOwner || ev.targetNetId == 0) return false;
        const bool armed = (ev.flags & kRobFlagArmed) != 0;
        const bool firing = (ev.flags & kRobFlagFiring) != 0;
        onLocalIntimidate(ev.targetNetId, true, ev.pos, static_cast<float>(ev.progress), armed, firing, now);
        return true;
    }
    case RobberyOp::HostageReaction: {
        if (!cfg_.enabled || !cfg_.hostages || ev.targetNetId == 0) return false;
        const auto react = static_cast<HostageReaction>(ev.state);
        if (react == HostageReaction::Released) {
            if (hostages_.erase(ev.targetNetId) > 0) stats_.hostagesReleased++;
            pending_.hostageCommands.push_back({ev.targetNetId, HostageReaction::Released, ev.pos});
            return true;
        }
        auto& h = hostages_[ev.targetNetId];
        if (h.reaction != react) stats_.hostagesIntimidated++;
        h.reaction = react;
        h.owned = false;
        h.threatPos = ev.pos;
        h.holdUntilMs = now + cfg_.hostageHoldMs;
        pending_.hostageCommands.push_back({ev.targetNetId, react, ev.pos});
        return true;
    }
    case RobberyOp::EscapeCover: {
        peerHidden_ = (ev.flags & kRobFlagHidden) != 0;
        peerDisguised_ = (ev.flags & kRobFlagDisguised) != 0;
        peerUnseen_ = (ev.flags & kRobFlagUnseen) != 0;
        return true;
    }
    case RobberyOp::EscapeClear: {
        if (host_) return false;
        hideoutClearedThisChase_ = true;
        stats_.hideoutEscapes++;
        pending_.noticeEn = "Both hidden — cops lost your trail!";
        pending_.noticeDe = "Beide versteckt — Polizei abgehängt!";
        pending_.noticeTone = 1;
        return true;
    }
    default:
        return false;
    }
}

RobberyDrain RobberySync::tick(uint32_t now, bool coupledWanted) {
    // 1. Host advances active store robbery progress & decay.
    if (host_ && cfg_.enabled && store_.phase != RobberyPhase::Idle) {
        const bool hostThreat =
            store_.lastHostThreatAt != 0 && timeDiff(now, store_.lastHostThreatAt) < static_cast<int32_t>(cfg_.threatDecayMs);
        const bool peerThreat =
            store_.lastPeerThreatAt != 0 && timeDiff(now, store_.lastPeerThreatAt) < static_cast<int32_t>(cfg_.threatDecayMs);

        if (store_.phase == RobberyPhase::Threatened || store_.phase == RobberyPhase::Emptying) {
            if (hostThreat || peerThreat) {
                store_.phase = RobberyPhase::Emptying;
                const int32_t stepMs =
                    store_.lastBroadcastAt ? std::clamp(timeDiff(now, store_.lastBroadcastAt), 0, 250) : 50;
                const float mult = (hostThreat && peerThreat) ? 1.5f : 1.0f;  // 2 players empty faster together!
                const float dur = static_cast<float>(std::max<uint32_t>(cfg_.emptyDurationMs, 500));
                store_.progress = std::min(100.f, store_.progress + (100.f * stepMs * mult) / dur);
                if (store_.progress >= 100.f) {
                    store_.phase = RobberyPhase::LootReady;
                    store_.phaseChangedAt = now ? now : 1;
                    pending_.noticeEn = "Register emptied — grab the cash!";
                    pending_.noticeDe = "Kasse geleert — Beute einsammeln!";
                    pending_.noticeTone = 1;
                    broadcastStoreState(now);
                } else if (!store_.lastBroadcastAt || timeDiff(now, store_.lastBroadcastAt) >= 400) {
                    broadcastStoreState(now);
                }
            } else {
                // Nobody threatened the clerk for threatDecayMs -> abort to Cooldown.
                store_.phase = RobberyPhase::Cooldown;
                store_.phaseChangedAt = now ? now : 1;
                if (store_.clerkNetId != 0)
                    pending_.hostageCommands.push_back({store_.clerkNetId, HostageReaction::Flee, store_.pos});
                broadcastStoreState(now);
            }
        } else if (store_.phase == RobberyPhase::Escaping) {
            if (!coupledWanted && timeDiff(now, store_.phaseChangedAt) >= 5000) {
                store_.phase = RobberyPhase::Cooldown;
                store_.phaseChangedAt = now ? now : 1;
                broadcastStoreState(now);
            }
        } else if (store_.phase == RobberyPhase::Cooldown) {
            if (timeDiff(now, store_.phaseChangedAt) >= 5000) {
                store_ = StoreStateData{};
                broadcastStoreState(now);
            }
        }
    }

    // 2. Hostage timeout decay & auto-release.
    for (auto it = hostages_.begin(); it != hostages_.end();) {
        if (timeDiff(now, it->second.holdUntilMs) >= 0) {
            const NetId id = it->first;
            const bool owned = it->second.owned;
            const Vec3 tp = it->second.threatPos;
            it = hostages_.erase(it);
            stats_.hostagesReleased++;
            pending_.hostageCommands.push_back({id, HostageReaction::Released, tp});
            if (owned) {
                RobberyEvent rel;
                rel.op = RobberyOp::HostageReaction;
                rel.targetNetId = id;
                rel.state = static_cast<uint8_t>(HostageReaction::Released);
                rel.pos = tp;
                queueOut(rel);
            }
        } else {
            ++it;
        }
    }

    // 3. S6.5 coupled hideout / vehicle-disguise escape coordination.
    if (cfg_.hideoutEscape && coupledWanted) {
        const bool localCovered = (localHidden_ || localDisguised_) && localUnseen_;
        const bool peerCovered = (peerHidden_ || peerDisguised_) && peerUnseen_;
        const bool both = localCovered && peerCovered;
        if (both) {
            if (!bothHiddenSince_) bothHiddenSince_ = now ? now : 1;
            const uint32_t held = static_cast<uint32_t>(std::max<int32_t>(0, timeDiff(now, bothHiddenSince_)));
            stats_.hideoutHoldMs = held;
            if (host_ && !hideoutClearedThisChase_ && held >= cfg_.hideoutClearHoldMs) {
                hideoutClearedThisChase_ = true;
                stats_.hideoutEscapes++;
                pending_.triggerHideoutClear = true;
                RobberyEvent clr;
                clr.op = RobberyOp::EscapeClear;
                clr.robberyId = store_.robberyId;
                queueOut(clr);
                pending_.noticeEn = "Both hidden — cops lost your trail!";
                pending_.noticeDe = "Beide versteckt — Polizei abgehängt!";
                pending_.noticeTone = 1;
            }
        } else {
            bothHiddenSince_ = 0;
            stats_.hideoutHoldMs = 0;
        }
    } else {
        bothHiddenSince_ = 0;
        hideoutClearedThisChase_ = false;
        peerHidden_ = peerDisguised_ = peerUnseen_ = false;
        stats_.hideoutHoldMs = 0;
    }

    RobberyDrain out;
    out = std::move(pending_);
    pending_ = RobberyDrain{};
    return out;
}

bool RobberySync::isHostage(NetId pedNetId) const { return hostages_.find(pedNetId) != hostages_.end(); }

HostageReaction RobberySync::hostageReactionOf(NetId pedNetId) const {
    const auto it = hostages_.find(pedNetId);
    return it != hostages_.end() ? it->second.reaction : HostageReaction::None;
}

RobberyStats RobberySync::stats() const {
    RobberyStats s = stats_;
    s.host = host_;
    s.phase = store_.phase;
    s.activeRobberyId = store_.robberyId;
    s.activeClerkNetId = store_.clerkNetId;
    s.progressPct = static_cast<uint8_t>(std::clamp(static_cast<int>(std::lround(store_.progress)), 0, 100));
    s.cashAvailable = store_.cashAvailable;
    s.activeHostages = static_cast<uint32_t>(hostages_.size());
    s.localHidden = localHidden_;
    s.peerHidden = peerHidden_;
    s.localDisguised = localDisguised_;
    s.peerDisguised = peerDisguised_;
    s.bothHidden = bothHiddenSince_ != 0;
    return s;
}

}  // namespace luzlink
