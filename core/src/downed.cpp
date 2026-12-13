#include "luzlink/downed.h"

#include <algorithm>
#include <cmath>

#include "luzlink/interp.h"

namespace luzlink {

namespace {

bool finiteVec(Vec3 v, float limit) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) <= limit && std::fabs(v.y) <= limit && std::fabs(v.z) <= limit;
}

int32_t clampPosI32(float v) {
    const double q = std::round(static_cast<double>(std::clamp(v, -kWorldLimit, kWorldLimit)) / kPosStep);
    return static_cast<int32_t>(std::clamp(q, -2147483647.0, 2147483647.0));
}

bool validOp(uint8_t op) {
    return op >= static_cast<uint8_t>(DownedOp::Downed) && op <= static_cast<uint8_t>(DownedOp::BothDownRespawn);
}

}  // namespace

std::vector<uint8_t> encodeEvent(const DownedEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Downed));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.flags & kDownFlagValidMask));
    w.u32(e.seq);
    w.u32(std::min<uint32_t>(e.bleedoutMs, DownedSync::kMaxBleedoutMs));
    w.u8(std::min<uint8_t>(e.reviveHpPct, 100u));
    w.u8(0);  // reserved
    w.i32(clampPosI32(e.pos.x));
    w.i32(clampPosI32(e.pos.y));
    w.i32(clampPosI32(e.pos.z));
    w.u32(e.timeMs);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, DownedEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Downed)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    const uint8_t flags = r.u8();
    const uint32_t seq = r.u32();
    const uint32_t bleedoutMs = r.u32();
    const uint8_t reviveHpPct = r.u8();
    const uint8_t reserved = r.u8();
    const Vec3 pos{r.i32() * kPosStep, r.i32() * kPosStep, r.i32() * kPosStep};
    const uint32_t timeMs = r.u32();
    if (!r.ok() || !r.atEnd()) return false;

    if (!validOp(opRaw) || seq == 0 || reserved != 0) return false;
    if ((flags & ~kDownFlagValidMask) != 0) return false;
    if (bleedoutMs > DownedSync::kMaxBleedoutMs || reviveHpPct > 100u) return false;
    if (!finiteVec(pos, kWorldLimit)) return false;

    out.op = static_cast<DownedOp>(opRaw);
    out.flags = flags;
    out.seq = seq;
    out.bleedoutMs = bleedoutMs;
    out.reviveHpPct = reviveHpPct;
    out.pos = pos;
    out.timeMs = timeMs;
    return true;
}

const char* downedOpName(DownedOp op) {
    switch (op) {
    case DownedOp::Downed: return "Downed";
    case DownedOp::ReviveStart: return "ReviveStart";
    case DownedOp::ReviveCancel: return "ReviveCancel";
    case DownedOp::ReviveComplete: return "ReviveComplete";
    case DownedOp::GiveUp: return "GiveUp";
    case DownedOp::Respawn: return "Respawn";
    case DownedOp::BothDownRespawn: return "BothDownRespawn";
    default: return "?";
    }
}

const char* downedPhaseName(DownedPhase p, bool german) {
    switch (p) {
    case DownedPhase::Alive: return german ? "Aktiv" : "Alive";
    case DownedPhase::Downed: return german ? "Am Boden" : "Downed";
    case DownedPhase::BeingRevived: return german ? "Wird belebt" : "Being revived";
    case DownedPhase::Respawning: return german ? "Koop-Respawn" : "Respawning";
    case DownedPhase::Grace: return german ? "Schonzeit" : "Grace";
    default: return "?";
    }
}

int downedHpThreshold(int maxHp) {
    if (maxHp <= 0) return 15;
    return std::clamp(maxHp / 10, 15, 30);
}

void DownedSync::configure(const DownedConfig& cfg) {
    cfg_ = cfg;
    cfg_.bleedoutMs = std::clamp<uint32_t>(cfg_.bleedoutMs, 10000u, 90000u);
    cfg_.reviveHoldMs = std::clamp<uint32_t>(cfg_.reviveHoldMs, 500u, 5000u);
    cfg_.reviveRadiusM = std::clamp(cfg_.reviveRadiusM, 1.5f, 5.0f);
    cfg_.reviveHpPct = std::clamp<uint8_t>(cfg_.reviveHpPct, 20u, 100u);
    cfg_.graceMs = std::clamp<uint32_t>(cfg_.graceMs, 500u, 5000u);
    cfg_.giveUpHoldMs = std::clamp<uint32_t>(cfg_.giveUpHoldMs, 500u, 4000u);
}

void DownedSync::reset(bool host, uint32_t /*now*/) {
    host_ = host;
    stats_ = DownedStats{};
    pending_ = DownedDrain{};
    localPhase_ = DownedPhase::Alive;
    peerPhase_ = DownedPhase::Alive;
    localBleedoutLeftMs_ = 0;
    peerBleedoutLeftMs_ = 0;
    graceUntilMs_ = 0;
    beingRevivedSinceMs_ = 0;
    peerDownPos_ = {};
    lastTickMs_ = 0;
    haveTick_ = false;
    giveUpHeldMs_ = 0;
    giveUpProgress_ = 0.f;
    revivingPeer_ = false;
    peerNearRevivable_ = false;
    reviveHeldMs_ = 0;
    reviveProgress_ = 0.f;
    nextSeq_ = 1;
    dedup_.fill(0);
    dedupPos_ = 0;
}

void DownedSync::cancelOnDisconnect(uint32_t /*now*/) {
    if (localPhase_ != DownedPhase::Alive) {
        pending_.actions.push_back({DownedActionKind::RestoreControlAbort, cfg_.reviveHpPct, false, false});
    }
    localPhase_ = DownedPhase::Alive;
    peerPhase_ = DownedPhase::Alive;
    localBleedoutLeftMs_ = 0;
    peerBleedoutLeftMs_ = 0;
    beingRevivedSinceMs_ = 0;
    giveUpHeldMs_ = 0;
    giveUpProgress_ = 0.f;
    revivingPeer_ = false;
    peerNearRevivable_ = false;
    reviveHeldMs_ = 0;
    reviveProgress_ = 0.f;
}

bool DownedSync::seenSeq(uint32_t seq) {
    if (seq == 0) return false;
    for (uint32_t s : dedup_)
        if (s == seq) return true;
    dedup_[dedupPos_] = seq;
    dedupPos_ = (dedupPos_ + 1) % kDedupSize;
    return false;
}

void DownedSync::emit(DownedOp op, uint8_t flags, uint32_t bleedoutMs, uint8_t hpPct, Vec3 pos, uint32_t now) {
    DownedEvent ev;
    ev.op = op;
    ev.flags = static_cast<uint8_t>(flags & kDownFlagValidMask);
    ev.seq = nextSeq_++;
    ev.bleedoutMs = std::min<uint32_t>(bleedoutMs, kMaxBleedoutMs);
    ev.reviveHpPct = std::min<uint8_t>(hpPct, 100u);
    ev.pos = pos;
    ev.timeMs = now;
    pending_.outgoing.push_back(ev);
    stats_.eventsSent++;
}

void DownedSync::setNotice(const char* en, const char* de, int tone) {
    pending_.noticeEn = en;
    pending_.noticeDe = de;
    pending_.noticeTone = tone;
}

void DownedSync::startBothDownRespawn(Vec3 myPos, uint32_t now) {
    localPhase_ = DownedPhase::Respawning;
    peerPhase_ = DownedPhase::Respawning;
    localBleedoutLeftMs_ = 0;
    peerBleedoutLeftMs_ = 0;
    beingRevivedSinceMs_ = 0;
    giveUpHeldMs_ = 0;
    giveUpProgress_ = 0.f;
    revivingPeer_ = false;
    reviveHeldMs_ = 0;
    reviveProgress_ = 0.f;
    stats_.bothDownRespawns++;
    stats_.coopRespawns++;
    emit(DownedOp::BothDownRespawn, kDownFlagBothDown, 0, 100, myPos, now);
    pending_.actions.push_back({DownedActionKind::CoopRespawn, 100, cfg_.skyCamRespawn, true});
    setNotice("Both players down — joint co-op respawn", "Beide am Boden — gemeinsamer Koop-Respawn", 2);
}

bool DownedSync::triggerLocalDown(Vec3 pos, uint32_t now, bool instantDeath, bool byPartner, bool inVehicle) {
    if (!cfg_.enabled || localPhase_ != DownedPhase::Alive) return false;
    stats_.localDowns++;

    // Stop any in-progress partner revive if we go down ourselves.
    if (revivingPeer_) {
        revivingPeer_ = false;
        reviveHeldMs_ = 0;
        reviveProgress_ = 0.f;
        stats_.revivesCancelled++;
        emit(DownedOp::ReviveCancel, 0, 0, 0, pos, now);
    }

    const bool peerAlreadyDown = (peerPhase_ == DownedPhase::Downed || peerPhase_ == DownedPhase::BeingRevived);
    if (peerAlreadyDown) {
        startBothDownRespawn(pos, now);
        return true;
    }

    uint8_t flags = 0;
    if (instantDeath) flags |= kDownFlagInstantDeath;
    if (byPartner) flags |= kDownFlagByPartner;
    if (inVehicle) flags |= kDownFlagInVehicle;

    if (instantDeath) {
        stats_.instantDeathFallbacks++;
        stats_.coopRespawns++;
        localPhase_ = DownedPhase::Respawning;
        localBleedoutLeftMs_ = 0;
        emit(DownedOp::Respawn, flags, 0, 100, pos, now);
        pending_.actions.push_back({DownedActionKind::CoopRespawn, 100, cfg_.skyCamRespawn, false});
        setNotice("Fatal hit — co-op respawn beside partner", "Soforttod — Koop-Respawn beim Mitspieler", 3);
        return true;
    }

    localPhase_ = DownedPhase::Downed;
    localBleedoutLeftMs_ = cfg_.bleedoutMs;
    giveUpHeldMs_ = 0;
    giveUpProgress_ = 0.f;
    emit(DownedOp::Downed, flags, cfg_.bleedoutMs, cfg_.reviveHpPct, pos, now);
    pending_.actions.push_back({DownedActionKind::EnterDowned, cfg_.reviveHpPct, false, false});
    setNotice("You are down! Partner can revive you (hold Backspace to give up)",
              "Du bist am Boden! Mitspieler kann dich wiederbeleben (Rücktaste halten zum Aufgeben)", 3);
    return true;
}

void DownedSync::onRespawnCompleted(uint32_t now) {
    if (localPhase_ != DownedPhase::Respawning) return;
    localPhase_ = DownedPhase::Grace;
    graceUntilMs_ = now + cfg_.graceMs;
    localBleedoutLeftMs_ = 0;
    giveUpHeldMs_ = 0;
    giveUpProgress_ = 0.f;
}

void DownedSync::onEvent(const DownedEvent& ev, uint32_t now) {
    if (!cfg_.enabled) return;
    if (seenSeq(ev.seq)) {
        stats_.deduped++;
        return;
    }
    stats_.eventsRecv++;

    switch (ev.op) {
    case DownedOp::Downed:
        peerPhase_ = DownedPhase::Downed;
        peerBleedoutLeftMs_ = ev.bleedoutMs > 0 ? ev.bleedoutMs : cfg_.bleedoutMs;
        peerDownPos_ = ev.pos;
        stats_.peerDowns++;
        if (localPhase_ == DownedPhase::Downed || localPhase_ == DownedPhase::BeingRevived) {
            startBothDownRespawn(ev.pos, now);
        } else {
            setNotice("Partner is down! Go close (< 2.5 m) and hold E to revive",
                      "Mitspieler ist am Boden! Geh nah ran (< 2,5 m) und halte E zum Wiederbeleben", 3);
        }
        break;

    case DownedOp::ReviveStart:
        if (localPhase_ == DownedPhase::Downed) {
            localPhase_ = DownedPhase::BeingRevived;
            beingRevivedSinceMs_ = now ? now : 1u;
            giveUpHeldMs_ = 0;
            giveUpProgress_ = 0.f;
            setNotice("Partner is reviving you…", "Mitspieler belebt dich wieder…", 0);
        }
        break;

    case DownedOp::ReviveCancel:
        if (localPhase_ == DownedPhase::BeingRevived) {
            localPhase_ = DownedPhase::Downed;
            beingRevivedSinceMs_ = 0;
            setNotice("Revive interrupted", "Wiederbelebung abgebrochen", 2);
        }
        break;

    case DownedOp::ReviveComplete:
        if (localPhase_ == DownedPhase::Downed || localPhase_ == DownedPhase::BeingRevived) {
            const uint8_t hp = ev.reviveHpPct >= 20 ? ev.reviveHpPct : cfg_.reviveHpPct;
            localPhase_ = DownedPhase::Grace;
            graceUntilMs_ = now + cfg_.graceMs;
            beingRevivedSinceMs_ = 0;
            localBleedoutLeftMs_ = 0;
            giveUpHeldMs_ = 0;
            giveUpProgress_ = 0.f;
            stats_.revivesReceived++;
            pending_.actions.push_back({DownedActionKind::StandUpRevived, hp, false, false});
            setNotice("Revived by partner!", "Vom Mitspieler wiederbelebt!", 1);
        }
        break;

    case DownedOp::GiveUp:
        peerPhase_ = DownedPhase::Respawning;
        peerBleedoutLeftMs_ = 0;
        revivingPeer_ = false;
        reviveHeldMs_ = 0;
        reviveProgress_ = 0.f;
        break;

    case DownedOp::Respawn:
        peerPhase_ = DownedPhase::Alive;
        peerBleedoutLeftMs_ = 0;
        revivingPeer_ = false;
        reviveHeldMs_ = 0;
        reviveProgress_ = 0.f;
        setNotice("Partner respawned", "Mitspieler ist wieder da", 1);
        break;

    case DownedOp::BothDownRespawn:
        peerPhase_ = DownedPhase::Alive;
        peerBleedoutLeftMs_ = 0;
        revivingPeer_ = false;
        reviveHeldMs_ = 0;
        reviveProgress_ = 0.f;
        if (localPhase_ == DownedPhase::Downed || localPhase_ == DownedPhase::BeingRevived) {
            localPhase_ = DownedPhase::Respawning;
            localBleedoutLeftMs_ = 0;
            giveUpHeldMs_ = 0;
            giveUpProgress_ = 0.f;
            stats_.bothDownRespawns++;
            stats_.coopRespawns++;
            pending_.actions.push_back({DownedActionKind::CoopRespawn, 100, cfg_.skyCamRespawn, true});
            setNotice("Both players down — joint co-op respawn", "Beide am Boden — gemeinsamer Koop-Respawn", 2);
        }
        break;
    }
}

DownedDrain DownedSync::tick(uint32_t now, bool giveUpHeld, bool reviveHeld, float distToPeerM, Vec3 myPos) {
    uint32_t dt = 0;
    if (haveTick_) {
        const int32_t raw = timeDiff(now, lastTickMs_);
        if (raw > 0) dt = static_cast<uint32_t>(std::min<int32_t>(raw, 250));
    }
    lastTickMs_ = now;
    haveTick_ = true;

    // 1. Local stand-up grace timer.
    if (localPhase_ == DownedPhase::Grace && timeDiff(now, graceUntilMs_) >= 0) {
        localPhase_ = DownedPhase::Alive;
        pending_.actions.push_back({DownedActionKind::EndGrace, 0, false, false});
    }

    // 2. Peer bleedout display countdown (purely visual when not reviving).
    if (peerPhase_ == DownedPhase::Downed && !revivingPeer_ && peerBleedoutLeftMs_ > 0) {
        peerBleedoutLeftMs_ = peerBleedoutLeftMs_ > dt ? peerBleedoutLeftMs_ - dt : 0;
    }

    // 3. Local downed bleedout, BeingRevived failsafe timeout (OV-27), & Give-Up hold.
    if (localPhase_ == DownedPhase::BeingRevived) {
        const uint32_t timeoutMs = cfg_.reviveHoldMs + kBeingRevivedTimeoutMarginMs;
        if (beingRevivedSinceMs_ != 0 && timeDiff(now, beingRevivedSinceMs_) >= static_cast<int32_t>(timeoutMs)) {
            localPhase_ = DownedPhase::Downed;
            beingRevivedSinceMs_ = 0;
            stats_.revivesCancelled++;
            setNotice("Revive timed out — partner can retry or hold Backspace to give up",
                      "Wiederbelebung abgelaufen — erneut beleben oder Rücktaste zum Aufgeben", 2);
        } else if (giveUpHeld) {
            // OV-27 emergency escape: victim can still hold Give-Up (Backspace) if stuck in BeingRevived.
            giveUpHeldMs_ += dt;
            giveUpProgress_ = std::min(1.f, static_cast<float>(giveUpHeldMs_) / static_cast<float>(cfg_.giveUpHoldMs));
            if (giveUpHeldMs_ >= cfg_.giveUpHoldMs) {
                localPhase_ = DownedPhase::Respawning;
                beingRevivedSinceMs_ = 0;
                localBleedoutLeftMs_ = 0;
                giveUpHeldMs_ = 0;
                giveUpProgress_ = 0.f;
                stats_.giveUps++;
                stats_.coopRespawns++;
                emit(DownedOp::GiveUp, 0, 0, 100, myPos, now);
                emit(DownedOp::Respawn, 0, 0, 100, myPos, now);
                pending_.actions.push_back({DownedActionKind::CoopRespawn, 100, cfg_.skyCamRespawn, false});
                setNotice("Gave up — co-op respawn beside partner", "Aufgegeben — Koop-Respawn beim Mitspieler", 2);
            }
        } else {
            giveUpHeldMs_ = 0;
            giveUpProgress_ = 0.f;
        }
    }
    if (localPhase_ == DownedPhase::Downed) {
        if (localBleedoutLeftMs_ > dt) {
            localBleedoutLeftMs_ -= dt;
        } else {
            localBleedoutLeftMs_ = 0;
            localPhase_ = DownedPhase::Respawning;
            stats_.bleedouts++;
            stats_.coopRespawns++;
            emit(DownedOp::Respawn, 0, 0, 100, myPos, now);
            pending_.actions.push_back({DownedActionKind::CoopRespawn, 100, cfg_.skyCamRespawn, false});
            setNotice("Bled out — co-op respawn beside partner", "Ausgeblutet — Koop-Respawn beim Mitspieler", 2);
        }

        if (localPhase_ == DownedPhase::Downed && giveUpHeld) {
            giveUpHeldMs_ += dt;
            giveUpProgress_ = std::min(1.f, static_cast<float>(giveUpHeldMs_) / static_cast<float>(cfg_.giveUpHoldMs));
            if (giveUpHeldMs_ >= cfg_.giveUpHoldMs) {
                localPhase_ = DownedPhase::Respawning;
                localBleedoutLeftMs_ = 0;
                giveUpHeldMs_ = 0;
                giveUpProgress_ = 0.f;
                stats_.giveUps++;
                stats_.coopRespawns++;
                emit(DownedOp::GiveUp, 0, 0, 100, myPos, now);
                emit(DownedOp::Respawn, 0, 0, 100, myPos, now);
                pending_.actions.push_back({DownedActionKind::CoopRespawn, 100, cfg_.skyCamRespawn, false});
                setNotice("Gave up — co-op respawn beside partner", "Aufgegeben — Koop-Respawn beim Mitspieler", 2);
            }
        } else if (localPhase_ == DownedPhase::Downed) {
            giveUpHeldMs_ = 0;
            giveUpProgress_ = 0.f;
        }
    }

    // 4. Local partner-revive proximity & hold logic.
    const bool canRevive = cfg_.enabled && (localPhase_ == DownedPhase::Alive || localPhase_ == DownedPhase::Grace) &&
                           (peerPhase_ == DownedPhase::Downed || peerPhase_ == DownedPhase::BeingRevived);
    const float allowDist = revivingPeer_ ? (cfg_.reviveRadiusM + 0.75f) : cfg_.reviveRadiusM;
    peerNearRevivable_ = canRevive && distToPeerM >= 0.f && distToPeerM <= allowDist;

    if (peerNearRevivable_ && reviveHeld) {
        if (!revivingPeer_) {
            revivingPeer_ = true;
            reviveHeldMs_ = 0;
            reviveProgress_ = 0.f;
            peerPhase_ = DownedPhase::BeingRevived;
            emit(DownedOp::ReviveStart, 0, peerBleedoutLeftMs_, cfg_.reviveHpPct, myPos, now);
        } else {
            reviveHeldMs_ += dt;
            reviveProgress_ = std::min(1.f, static_cast<float>(reviveHeldMs_) / static_cast<float>(cfg_.reviveHoldMs));
            if (reviveHeldMs_ >= cfg_.reviveHoldMs) {
                revivingPeer_ = false;
                reviveHeldMs_ = 0;
                reviveProgress_ = 0.f;
                peerPhase_ = DownedPhase::Alive;
                peerBleedoutLeftMs_ = 0;
                stats_.revivesGiven++;
                emit(DownedOp::ReviveComplete, 0, 0, cfg_.reviveHpPct, myPos, now);
                setNotice("Partner revived!", "Mitspieler wiederbelebt!", 1);
            }
        }
    } else if (revivingPeer_) {
        revivingPeer_ = false;
        reviveHeldMs_ = 0;
        reviveProgress_ = 0.f;
        if (peerPhase_ == DownedPhase::BeingRevived) peerPhase_ = DownedPhase::Downed;
        stats_.revivesCancelled++;
        emit(DownedOp::ReviveCancel, 0, peerBleedoutLeftMs_, 0, myPos, now);
    }

    DownedDrain out = std::move(pending_);
    pending_ = DownedDrain{};
    return out;
}

}  // namespace luzlink
