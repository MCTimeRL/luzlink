#include "luzlink/damage.h"

#include <algorithm>
#include <cmath>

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

int16_t clampVelI16(float v) {
    const double q = std::round(static_cast<double>(std::clamp(v, -327.67f, 327.67f)) / kVelStep);
    return static_cast<int16_t>(std::clamp(q, -32767.0, 32767.0));
}

bool validOp(uint8_t op) {
    return op >= static_cast<uint8_t>(DamageOp::Hit) && op <= static_cast<uint8_t>(DamageOp::FriendlyFireSync);
}

bool validTarget(uint8_t t) { return t <= static_cast<uint8_t>(DamageTarget::SharedVehicle); }

bool validMeleeKind(uint8_t k) {
    return k >= static_cast<uint8_t>(MeleeKind::Strike) && k <= static_cast<uint8_t>(MeleeKind::Takedown);
}

}  // namespace

void DamageEvent::setRawDamage(float dmg) {
    if (!std::isfinite(dmg) || dmg <= 0.f) {
        rawDamageTenths = 0;
        return;
    }
    const double q = std::round(static_cast<double>(std::clamp(dmg, 0.f, 1000.f)) * 10.0);
    rawDamageTenths = static_cast<uint16_t>(std::clamp(q, 0.0, 10000.0));
}

std::vector<uint8_t> encodeEvent(const DamageEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Damage));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.target));
    w.u8(static_cast<uint8_t>(e.flags & kDmgFlagValidMask));
    w.u8(0);  // reserved
    w.u16(e.netId);
    w.u32(e.hitId);
    w.u32(e.weapon);
    w.i32(e.bone);
    w.u16(std::min<uint16_t>(e.rawDamageTenths, 10000u));
    w.i32(clampPosI32(e.hitPos.x));
    w.i32(clampPosI32(e.hitPos.y));
    w.i32(clampPosI32(e.hitPos.z));
    w.i16(clampVelI16(e.impulse.x));
    w.i16(clampVelI16(e.impulse.y));
    w.i16(clampVelI16(e.impulse.z));
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, DamageEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Damage)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    const uint8_t targetRaw = r.u8();
    const uint8_t flags = r.u8();
    const uint8_t reserved = r.u8();
    const NetId netId = r.u16();
    const uint32_t hitId = r.u32();
    const uint32_t weapon = r.u32();
    const int32_t bone = r.i32();
    const uint16_t rawTenths = r.u16();
    const Vec3 hitPos{r.i32() * kPosStep, r.i32() * kPosStep, r.i32() * kPosStep};
    const Vec3 impulse{r.i16() * kVelStep, r.i16() * kVelStep, r.i16() * kVelStep};
    if (!r.ok() || !r.atEnd()) return false;

    if (!validOp(opRaw) || !validTarget(targetRaw)) return false;
    if ((flags & ~kDmgFlagValidMask) != 0 || reserved != 0) return false;
    if (rawTenths > 10000u) return false;
    if (!finiteVec(hitPos, kWorldLimit) || !finiteVec(impulse, 327.67f)) return false;

    const auto op = static_cast<DamageOp>(opRaw);
    const auto target = static_cast<DamageTarget>(targetRaw);
    if (op == DamageOp::Hit) {
        if (hitId == 0 || rawTenths == 0) return false;
        if (target == DamageTarget::None) return false;
        if (target == DamageTarget::Partner && netId != 0) return false;
        if ((target == DamageTarget::SharedPed || target == DamageTarget::SharedVehicle) && netId == 0) return false;
    } else if (op == DamageOp::Killed) {
        if (target != DamageTarget::SharedPed || netId == 0) return false;
    } else if (op == DamageOp::FriendlyFireSync) {
        if (target != DamageTarget::None || netId != 0) return false;
    }

    out.op = op;
    out.target = target;
    out.flags = flags;
    out.netId = netId;
    out.hitId = hitId;
    out.weapon = weapon;
    out.bone = bone;
    out.rawDamageTenths = rawTenths;
    out.hitPos = hitPos;
    out.impulse = impulse;
    return true;
}

std::vector<uint8_t> encodeEvent(const MeleeEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Melee));
    w.u32(e.seq);
    w.u8(static_cast<uint8_t>(e.kind));
    w.u8(static_cast<uint8_t>(e.target));
    w.u16(e.targetNetId);
    w.u32(e.weapon);
    w.u32(e.actionHash);
    w.u32(e.timeMs);
    const float h = wrapAngle(std::isfinite(e.heading) ? e.heading : 0.f);
    w.u16(static_cast<uint16_t>(static_cast<int32_t>(std::round(h / kHeadingStep)) & 0xFFFF));
    w.i16(clampVelI16(e.impulse.x));
    w.i16(clampVelI16(e.impulse.y));
    w.i16(clampVelI16(e.impulse.z));
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, MeleeEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Melee)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint32_t seq = r.u32();
    const uint8_t kindRaw = r.u8();
    const uint8_t targetRaw = r.u8();
    const NetId targetNetId = r.u16();
    const uint32_t weapon = r.u32();
    const uint32_t actionHash = r.u32();
    const uint32_t timeMs = r.u32();
    const int16_t headingQ = static_cast<int16_t>(r.u16());
    const Vec3 impulse{r.i16() * kVelStep, r.i16() * kVelStep, r.i16() * kVelStep};
    if (!r.ok() || !r.atEnd()) return false;

    if (seq == 0 || !validMeleeKind(kindRaw)) return false;
    if (targetRaw > static_cast<uint8_t>(DamageTarget::SharedPed)) return false;
    const auto target = static_cast<DamageTarget>(targetRaw);
    if (target == DamageTarget::SharedPed && targetNetId == 0) return false;
    if (target != DamageTarget::SharedPed && targetNetId != 0) return false;
    if (!finiteVec(impulse, 327.67f)) return false;

    out.seq = seq;
    out.kind = static_cast<MeleeKind>(kindRaw);
    out.target = target;
    out.targetNetId = targetNetId;
    out.weapon = weapon;
    out.actionHash = actionHash;
    out.timeMs = timeMs;
    out.heading = headingQ * kHeadingStep;
    out.impulse = impulse;
    return true;
}

void encode(const AimOrMeleeState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::AimOrMelee));
    w.u32(s.timeMs);
    w.u8(static_cast<uint8_t>(s.flags & kMeleeStateValidMask));
    w.u8(static_cast<uint8_t>(s.target));
    w.u16(s.targetNetId);
    w.u32(s.weapon);
    w.u16(s.swingSeq);
}

bool decode(Reader& r, AimOrMeleeState& out) {
    const uint32_t timeMs = r.u32();
    const uint8_t flags = r.u8();
    const uint8_t targetRaw = r.u8();
    const NetId targetNetId = r.u16();
    const uint32_t weapon = r.u32();
    const uint16_t swingSeq = r.u16();
    if (!r.ok() || !r.atEnd()) return false;
    if ((flags & ~kMeleeStateValidMask) != 0) return false;
    if (targetRaw > static_cast<uint8_t>(DamageTarget::SharedPed)) return false;
    const auto target = static_cast<DamageTarget>(targetRaw);
    if (target == DamageTarget::SharedPed && targetNetId == 0) return false;
    if (target != DamageTarget::SharedPed && targetNetId != 0) return false;

    out.timeMs = timeMs;
    out.flags = flags;
    out.target = target;
    out.targetNetId = targetNetId;
    out.weapon = weapon;
    out.swingSeq = swingSeq;
    return true;
}

const char* damageOpName(DamageOp op) {
    switch (op) {
    case DamageOp::Hit: return "Hit";
    case DamageOp::Killed: return "Killed";
    case DamageOp::FriendlyFireSync: return "FriendlyFireSync";
    default: return "?";
    }
}

const char* damageTargetName(DamageTarget t) {
    switch (t) {
    case DamageTarget::None: return "None";
    case DamageTarget::Partner: return "Partner";
    case DamageTarget::SharedPed: return "SharedPed";
    case DamageTarget::SharedVehicle: return "SharedVehicle";
    default: return "?";
    }
}

const char* meleeKindName(MeleeKind k, bool german) {
    switch (k) {
    case MeleeKind::Strike: return german ? "Schlag" : "Strike";
    case MeleeKind::Heavy: return german ? "Schwerer Schlag" : "Heavy";
    case MeleeKind::Kick: return german ? "Tritt" : "Kick";
    case MeleeKind::Shove: return german ? "Schubs" : "Shove";
    case MeleeKind::Takedown: return "Takedown";
    default: return "?";
    }
}

bool isHeadshotBone(int32_t bone) {
    return bone == 31086 || bone == 39317 || bone == 12844 || bone == 65068;
}

int armourZoneForBone(int32_t bone) {
    if (isHeadshotBone(bone)) return 0;  // head/helmet
    // Left arm / hand bones
    if (bone == 45509 || bone == 61163 || bone == 18905 || bone == 64729) return 2;
    // Right arm / hand bones
    if (bone == 40269 || bone == 28252 || bone == 57005 || bone == 10706) return 3;
    // Left leg / foot bones
    if (bone == 58271 || bone == 63931 || bone == 14201 || bone == 2108) return 4;
    // Right leg / foot bones
    if (bone == 51826 || bone == 36864 || bone == 52301 || bone == 20781) return 5;
    return 1;  // torso / spine / vest (default)
}

VitalDamageResult applyDamageToVitals(int curHp, ArmourZones& zones, float rawDamage, int32_t bone, bool headshot,
                                      float headshotMult) {
    VitalDamageResult res{};
    res.newHp = std::max(0, curHp);
    if (!std::isfinite(rawDamage) || rawDamage <= 0.f) return res;

    const float mult = (headshot && std::isfinite(headshotMult) && headshotMult >= 1.f)
                           ? std::clamp(headshotMult, 1.f, 5.f)
                           : 1.f;
    float rem = std::clamp(rawDamage * mult, 0.f, 2000.f);
    res.effectiveDamage = rem;

    uint16_t beforeArmourCur = 0, beforeArmourMax = 0;
    uint8_t beforeActive = 0;
    zones.aggregate(beforeArmourCur, beforeArmourMax, beforeActive);

    // Pick preferred body-part armour slot if active, otherwise fall back to first active slot with > 0 armour.
    int zone = armourZoneForBone(bone);
    if (zone < 0 || zone >= static_cast<int>(kArmourZones) || zones.max[static_cast<size_t>(zone)] <= 0.f ||
        zones.cur[static_cast<size_t>(zone)] <= 0.f) {
        zone = -1;
        for (size_t i = 0; i < kArmourZones; ++i) {
            if (zones.max[i] > 0.f && zones.cur[i] > 0.f) {
                zone = static_cast<int>(i);
                break;
            }
        }
    }

    if (zone >= 0) {
        auto& slotCur = zones.cur[static_cast<size_t>(zone)];
        const float take = std::min(slotCur, rem);
        slotCur = std::max(0.f, slotCur - take);
        rem -= take;
        res.armourAbsorbed = take;
        res.usedZone = zone;
    }

    uint16_t afterArmourCur = 0, afterArmourMax = 0;
    uint8_t afterActive = 0;
    zones.aggregate(afterArmourCur, afterArmourMax, afterActive);
    res.armourBroken = (beforeArmourCur > 0 && afterArmourCur == 0);

    if (rem > 0.f) {
        const int drop = std::max(1, static_cast<int>(std::lround(rem)));
        res.hpDeducted = static_cast<float>(std::min(res.newHp, drop));
        res.newHp = std::max(0, res.newHp - drop);
    }
    res.lethal = (curHp > 0 && res.newHp == 0);
    return res;
}

void CombatSync::reset(bool host, uint32_t /*now*/) {
    host_ = host;
    hostFriendlyFire_ = cfg_.friendlyFire;
    stats_ = CombatStats{};
    pending_ = CombatDrain{};
    aggHits_.clear();
    nextHitId_ = 1;
    nextMeleeSeq_ = 1;
    lastMeleeAt_ = 0;
    haveLastMelee_ = false;
    sentHitTimes_.clear();
    hitDedup_.fill(0);
    hitDedupPos_ = 0;
    meleeDedup_.fill(0);
    meleeDedupPos_ = 0;
    lastSentMeleeState_ = {};
    haveSentMeleeState_ = false;
    lastSentMeleeStateAt_ = 0;
    peerMeleeState_ = {};
    havePeerMeleeState_ = false;
}

void CombatSync::configure(const CombatConfig& cfg) {
    cfg_ = cfg;
    if (host_) hostFriendlyFire_ = cfg_.friendlyFire;
}

void CombatSync::setFriendlyFire(bool on, uint32_t /*now*/) {
    const bool prevEff = effectiveFriendlyFire();
    cfg_.friendlyFire = on;
    if (host_) {
        hostFriendlyFire_ = on;
        DamageEvent ev;
        ev.op = DamageOp::FriendlyFireSync;
        ev.target = DamageTarget::None;
        ev.flags = on ? kDmgFlagFriendlyFire : 0u;
        pending_.outgoingDamage.push_back(ev);
    }
    if (effectiveFriendlyFire() != prevEff) {
        pending_.friendlyFireChanged = true;
        pending_.effectiveFriendlyFire = effectiveFriendlyFire();
    }
}

void CombatSync::onConnected(bool host, uint32_t /*now*/) {
    host_ = host;
    if (host_) {
        hostFriendlyFire_ = cfg_.friendlyFire;
        DamageEvent ev;
        ev.op = DamageOp::FriendlyFireSync;
        ev.target = DamageTarget::None;
        ev.flags = cfg_.friendlyFire ? kDmgFlagFriendlyFire : 0u;
        pending_.outgoingDamage.push_back(ev);
    }
}

bool CombatSync::seenHitId(uint32_t id) {
    if (id == 0) return false;
    for (uint32_t x : hitDedup_)
        if (x == id) return true;
    hitDedup_[hitDedupPos_] = id;
    hitDedupPos_ = (hitDedupPos_ + 1) % kHitDedupSize;
    return false;
}

bool CombatSync::seenMeleeSeq(uint32_t seq) {
    if (seq == 0) return false;
    for (uint32_t x : meleeDedup_)
        if (x == seq) return true;
    meleeDedup_[meleeDedupPos_] = seq;
    meleeDedupPos_ = (meleeDedupPos_ + 1) % kMeleeDedupSize;
    return false;
}

bool CombatSync::allowSendHit(uint32_t now) {
    while (!sentHitTimes_.empty() && timeDiff(now, sentHitTimes_.front()) >= 1000) sentHitTimes_.pop_front();
    const size_t limit = std::max<size_t>(1, cfg_.maxHitsPerSec);
    if (sentHitTimes_.size() >= limit) return false;
    sentHitTimes_.push_back(now);
    return true;
}

void CombatSync::queueLocalHit(DamageTarget target, NetId netId, uint32_t weapon, int32_t bone, float rawDamage,
                               Vec3 hitPos, Vec3 impulse, bool isMelee, bool isTakedown, uint32_t /*now*/,
                               bool npcHostile) {
    if (!cfg_.damageEnabled || !std::isfinite(rawDamage) || rawDamage <= 0.f) return;
    if (target == DamageTarget::None) return;
    if (target == DamageTarget::Partner) {
        if (!npcHostile && !effectiveFriendlyFire()) {
            stats_.friendlyFireBlocked++;
            return;
        }
        netId = 0;
    } else if (netId == 0) {
        return;
    }

    uint8_t flags = 0;
    if (isHeadshotBone(bone)) flags |= kDmgFlagHeadshot;
    if (isMelee) flags |= kDmgFlagMelee;
    if (isTakedown) flags |= kDmgFlagTakedown;
    if (target == DamageTarget::Partner) flags |= npcHostile ? kDmgFlagNpcHostile : kDmgFlagFriendlyFire;

    // Aggregate multiple hits within the same tick onto the same target (e.g. shotgun pellets at ~19 Hz).
    for (auto& a : aggHits_) {
        if (a.target == target && a.netId == netId) {
            a.rawDamage = std::min(1000.f, a.rawDamage + rawDamage);
            a.flags |= flags;
            if (isHeadshotBone(bone) || a.bone == 0) a.bone = bone;
            if (weapon != 0) a.weapon = weapon;
            a.hitPos = hitPos;
            a.impulse = a.impulse + impulse;
            stats_.hitsAggregated++;
            return;
        }
    }

    PendingAgg p;
    p.target = target;
    p.netId = netId;
    p.weapon = weapon;
    p.bone = bone;
    p.rawDamage = std::min(1000.f, rawDamage);
    p.flags = flags;
    p.hitPos = hitPos;
    p.impulse = impulse;
    aggHits_.push_back(p);
}

void CombatSync::emitPedKilled(NetId netId, uint32_t weapon, int32_t bone, Vec3 deathPos, Vec3 impulse) {
    if (!cfg_.damageEnabled || !cfg_.deathConfirm || netId == 0) return;
    DamageEvent ev;
    ev.op = DamageOp::Killed;
    ev.target = DamageTarget::SharedPed;
    ev.flags = kDmgFlagLethal | (isHeadshotBone(bone) ? kDmgFlagHeadshot : 0u);
    ev.netId = netId;
    ev.hitId = nextHitId_++;
    ev.weapon = weapon;
    ev.bone = bone;
    ev.hitPos = deathPos;
    ev.impulse = impulse;
    pending_.outgoingDamage.push_back(ev);
    stats_.killsSent++;
}

bool CombatSync::queueLocalMelee(MeleeKind kind, DamageTarget target, NetId targetNetId, uint32_t weapon,
                                 uint32_t actionHash, float heading, Vec3 impulse, uint32_t now) {
    if (!cfg_.meleeSync) return false;
    if (target == DamageTarget::SharedPed && targetNetId == 0) target = DamageTarget::None;
    if (target != DamageTarget::SharedPed) targetNetId = 0;
    if (haveLastMelee_ && kind != MeleeKind::Takedown &&
        timeDiff(now, lastMeleeAt_) < static_cast<int32_t>(cfg_.meleeCooldownMs))
        return false;

    lastMeleeAt_ = now;
    haveLastMelee_ = true;

    MeleeEvent ev;
    ev.seq = nextMeleeSeq_++;
    ev.kind = kind;
    ev.target = target;
    ev.targetNetId = targetNetId;
    ev.weapon = weapon;
    ev.actionHash = actionHash;
    ev.timeMs = now;
    ev.heading = heading;
    ev.impulse = impulse;
    pending_.outgoingMelee.push_back(ev);
    stats_.meleeSent++;
    if (kind == MeleeKind::Takedown) stats_.takedownsSent++;
    return true;
}

bool CombatSync::sampleAimOrMelee(const AimOrMeleeState& state, uint32_t now, AimOrMeleeState& outSend) {
    if (!cfg_.meleeSync) return false;
    const bool active = state.flags != 0;
    const bool changed = !haveSentMeleeState_ || state.flags != lastSentMeleeState_.flags ||
                         state.target != lastSentMeleeState_.target ||
                         state.targetNetId != lastSentMeleeState_.targetNetId ||
                         state.swingSeq != lastSentMeleeState_.swingSeq;
    const bool dueRefresh = active && haveSentMeleeState_ && timeDiff(now, lastSentMeleeStateAt_) >= 200;
    if (!changed && !dueRefresh) return false;
    if (!active && !haveSentMeleeState_) return false;  // stay 0 Hz when idle on startup

    lastSentMeleeState_ = state;
    haveSentMeleeState_ = true;
    lastSentMeleeStateAt_ = now;
    outSend = state;
    stats_.aimMeleeStateSent++;
    return true;
}

void CombatSync::onRemoteAimOrMelee(const AimOrMeleeState& state, uint32_t /*now*/) {
    if (havePeerMeleeState_ && timeDiff(state.timeMs, peerMeleeState_.timeMs) < 0) return;
    peerMeleeState_ = state;
    havePeerMeleeState_ = true;
    stats_.aimMeleeStateRecv++;
}

void CombatSync::onDamageEvent(const DamageEvent& ev, uint32_t /*now*/) {
    if (ev.op == DamageOp::FriendlyFireSync) {
        if (!host_) {
            const bool prevEff = effectiveFriendlyFire();
            hostFriendlyFire_ = (ev.flags & kDmgFlagFriendlyFire) != 0;
            if (effectiveFriendlyFire() != prevEff) {
                pending_.friendlyFireChanged = true;
                pending_.effectiveFriendlyFire = effectiveFriendlyFire();
            }
        }
        return;
    }

    if (!cfg_.damageEnabled) return;

    if (ev.op == DamageOp::Killed) {
        if (!cfg_.deathConfirm || ev.netId == 0) return;
        if (ev.hitId != 0 && seenHitId(ev.hitId)) {
            stats_.hitsDeduped++;
            return;
        }
        stats_.killsRecv++;
        SharedPedKilledOrder k;
        k.netId = ev.netId;
        k.weapon = ev.weapon;
        k.bone = ev.bone;
        k.deathPos = ev.hitPos;
        k.impulse = ev.impulse;
        pending_.pedKills.push_back(k);
        return;
    }

    // DamageOp::Hit
    stats_.hitsRecv++;
    if (seenHitId(ev.hitId)) {
        stats_.hitsDeduped++;
        return;
    }

    const bool headshot = (ev.flags & kDmgFlagHeadshot) != 0 || isHeadshotBone(ev.bone);
    const bool melee = (ev.flags & kDmgFlagMelee) != 0;
    const bool takedown = (ev.flags & kDmgFlagTakedown) != 0;

    if (ev.target == DamageTarget::Partner) {
        const bool npcHostile = (ev.flags & kDmgFlagNpcHostile) != 0;
        // Defense-in-depth (S5.9): verify friendly fire locally for player hits; host NPC hits relay cleanly.
        if (!npcHostile && !effectiveFriendlyFire()) {
            stats_.friendlyFireBlocked++;
            return;
        }
        PartnerDamageOrder ord;
        ord.hitId = ev.hitId;
        ord.weapon = ev.weapon;
        ord.bone = ev.bone;
        ord.rawDamage = ev.rawDamage();
        ord.headshot = headshot;
        ord.melee = melee;
        ord.takedown = takedown;
        ord.npcHostile = npcHostile;
        ord.hitPos = ev.hitPos;
        ord.impulse = ev.impulse;
        pending_.partnerDamage.push_back(ord);
        stats_.partnerHitsApplied++;
        return;
    }

    if (ev.target == DamageTarget::SharedPed || ev.target == DamageTarget::SharedVehicle) {
        const float mult = (ev.target == DamageTarget::SharedPed && headshot)
                               ? std::clamp(cfg_.headshotNpcMult, 1.f, 5.f)
                               : 1.f;
        SharedEntityDamageOrder ord;
        ord.hitId = ev.hitId;
        ord.target = ev.target;
        ord.netId = ev.netId;
        ord.weapon = ev.weapon;
        ord.bone = ev.bone;
        ord.effectiveDamage = std::clamp(ev.rawDamage() * mult, 0.1f, 2000.f);
        ord.headshot = headshot;
        ord.melee = melee;
        ord.takedown = takedown;
        ord.hitPos = ev.hitPos;
        ord.impulse = ev.impulse;
        pending_.entityDamage.push_back(ord);
        stats_.npcHitsApplied++;
    }
}

void CombatSync::onMeleeEvent(const MeleeEvent& ev, uint32_t /*now*/) {
    if (!cfg_.meleeSync) return;
    if (seenMeleeSeq(ev.seq)) {
        stats_.meleeDeduped++;
        return;
    }
    stats_.meleeRecv++;
    if (ev.kind == MeleeKind::Takedown) stats_.takedownsRecv++;
    MeleeApplyOrder ord;
    ord.kind = ev.kind;
    ord.target = ev.target;
    ord.targetNetId = ev.targetNetId;
    ord.weapon = ev.weapon;
    ord.actionHash = ev.actionHash;
    ord.heading = ev.heading;
    ord.impulse = ev.impulse;
    pending_.meleeOrders.push_back(ord);
}

CombatDrain CombatSync::tick(uint32_t now) {
    for (const auto& a : aggHits_) {
        if (!allowSendHit(now)) {
            stats_.hitsRateDropped++;
            continue;
        }
        DamageEvent ev;
        ev.op = DamageOp::Hit;
        ev.target = a.target;
        ev.flags = a.flags;
        ev.netId = a.netId;
        ev.hitId = nextHitId_++;
        ev.weapon = a.weapon;
        ev.bone = a.bone;
        ev.setRawDamage(a.rawDamage);
        ev.hitPos = a.hitPos;
        ev.impulse = a.impulse;
        pending_.outgoingDamage.push_back(ev);
        stats_.hitsSent++;
    }
    aggHits_.clear();

    CombatDrain out = std::move(pending_);
    pending_ = CombatDrain{};
    return out;
}

}  // namespace luzlink
