#include "luzlink/vitals.h"
#include "luzlink/interp.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "luzlink/events.h"

namespace luzlink {

namespace {

uint16_t clampU16(double v) {
    if (!std::isfinite(v) || v <= 0.0) return 0;
    if (v >= 65535.0) return 65535;
    return static_cast<uint16_t>(std::llround(v));
}

uint8_t pctOf(uint16_t cur, uint16_t max) {
    if (max == 0) return 0;
    const double p = 100.0 * static_cast<double>(cur) / static_cast<double>(max);
    return static_cast<uint8_t>(std::clamp(std::llround(p), 0ll, 100ll));
}

int absDiff(int a, int b) { return a >= b ? a - b : b - a; }

}  // namespace

uint16_t staminaFromFloat(float value) {
    if (!std::isfinite(value) || value <= 0.f || value > 1e5f) return 0;
    return clampU16(static_cast<double>(value) * static_cast<double>(kStaminaScale));
}

float staminaToFloat(uint16_t tenths) { return static_cast<float>(tenths) / kStaminaScale; }

// ---- ArmourZones ------------------------------------------------------------------------------------------------

bool ArmourZones::hasAny() const { return activeCount() > 0; }

uint8_t ArmourZones::activeCount() const {
    uint8_t n = 0;
    for (size_t i = 0; i < kArmourZones; i++) {
        if (std::isfinite(max[i]) && max[i] > 0.f && max[i] < 1e6f) n++;
    }
    return n;
}

void ArmourZones::aggregate(uint16_t& outCur, uint16_t& outMax, uint8_t& outActive) const {
    double sumCur = 0.0, sumMax = 0.0;
    uint8_t active = 0;
    for (size_t i = 0; i < kArmourZones; i++) {
        const float mx = max[i];
        if (!std::isfinite(mx) || mx <= 0.f || mx >= 1e6f) continue;
        active++;
        sumMax += static_cast<double>(mx);
        const float c = std::isfinite(cur[i]) ? std::clamp(cur[i], 0.f, mx) : 0.f;
        sumCur += static_cast<double>(c);
    }
    outCur = clampU16(sumCur);
    outMax = clampU16(sumMax);
    outActive = active;
}

std::string ArmourZones::probeString() const {
    std::string out;
    bool any = false;
    for (size_t i = 0; i < kArmourZones; i++) {
        const float c = cur[i], m = max[i];
        if (std::isfinite(m) && m > 0.f && m < 1e6f) {
            any = true;
            char b[48];
            std::snprintf(b, sizeof(b), "%s%zu:%.1f/%.1f", out.empty() ? "" : " ", i,
                          std::isfinite(c) ? c : -1.f, m);
            out += b;
        }
    }
    if (!any) return "none (all -1/-1)";
    return out;
}

// ---- VitalsState ------------------------------------------------------------------------------------------------

bool VitalsState::dead() const { return (flags & kVitalDead) != 0 || (healthMax > 0 && health == 0); }

bool VitalsState::hasArmourSlot() const { return armourMax > 0 || (flags & kVitalArmourEquipped) != 0; }

bool VitalsState::exhausted() const {
    return (flags & kVitalExhausted) != 0 || (staminaMax > 0 && staminaPct() <= 10);
}

float VitalsState::healthRatio() const {
    if (dead()) return 0.f;
    if (healthMax == 0) return 1.f;
    return std::clamp(static_cast<float>(health) / static_cast<float>(healthMax), 0.f, 1.f);
}

float VitalsState::armourRatio() const {
    if (armourMax == 0) return 0.f;
    return std::clamp(static_cast<float>(armour) / static_cast<float>(armourMax), 0.f, 1.f);
}

float VitalsState::staminaRatio() const {
    if (staminaMax == 0) return 1.f;
    return std::clamp(static_cast<float>(stamina) / static_cast<float>(staminaMax), 0.f, 1.f);
}

uint8_t VitalsState::healthPct() const {
    if (dead()) return 0;
    if (healthMax == 0) return 100;
    return pctOf(health, healthMax);
}

uint8_t VitalsState::armourPct() const { return pctOf(armour, armourMax); }

uint8_t VitalsState::staminaPct() const {
    if (staminaMax == 0) return 100;
    return pctOf(stamina, staminaMax);
}

VitalsState makeVitals(uint32_t timeMs, int health, int healthMax, bool isDead, const ArmourZones& zones,
                       float stamina, float staminaMax, bool invincible) {
    VitalsState s;
    s.timeMs = timeMs;
    const int cleanMaxHp = healthMax > 0 ? std::min(healthMax, 65535) : 0;
    const int cleanHp = isDead ? 0 : std::clamp(health, 0, cleanMaxHp > 0 ? cleanMaxHp : 65535);
    s.health = static_cast<uint16_t>(cleanHp);
    s.healthMax = static_cast<uint16_t>(cleanMaxHp);

    uint8_t activeZones = 0;
    zones.aggregate(s.armour, s.armourMax, activeZones);

    const bool validStamMax = std::isfinite(staminaMax) && staminaMax > 0.f && staminaMax < 1e5f;
    s.staminaMax = validStamMax ? staminaFromFloat(staminaMax) : 0;
    s.stamina = validStamMax ? std::min(s.staminaMax, staminaFromFloat(stamina)) : 0;

    s.flags = 0;
    if (isDead || (s.healthMax > 0 && s.health == 0)) s.flags |= kVitalDead;
    if (activeZones > 0 || s.armourMax > 0) s.flags |= kVitalArmourEquipped;
    if (s.staminaMax > 0 && s.staminaPct() <= 10) s.flags |= kVitalExhausted;
    if (invincible) s.flags |= kVitalInvincible;
    return s;
}

// ---- Wire & Events ----------------------------------------------------------------------------------------------

void encode(const VitalsState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::Vitals));
    w.u32(s.timeMs);
    w.u16(s.health);
    w.u16(s.healthMax);
    w.u16(s.armour);
    w.u16(s.armourMax);
    w.u16(s.stamina);
    w.u16(s.staminaMax);
    w.u8(s.flags);
}

bool decode(Reader& r, VitalsState& out) {
    VitalsState s;
    s.timeMs = r.u32();
    s.health = r.u16();
    s.healthMax = r.u16();
    s.armour = r.u16();
    s.armourMax = r.u16();
    s.stamina = r.u16();
    s.staminaMax = r.u16();
    s.flags = r.u8();
    if (!r.ok()) return false;
    out = s;
    return true;
}

const char* vitalTransitionName(VitalTransition t, bool german) {
    switch (t) {
    case VitalTransition::None: return german ? "Keine" : "None";
    case VitalTransition::Initial: return german ? "Start" : "Initial";
    case VitalTransition::Died: return german ? "Tot" : "Died";
    case VitalTransition::Respawned: return german ? "Wieder da" : "Respawned";
    case VitalTransition::ArmourBroken: return german ? "Rüstung gebrochen" : "Armour broken";
    default: return "?";
    }
}

std::vector<uint8_t> encodeEvent(const VitalsEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Vitals));
    w.u8(static_cast<uint8_t>(e.transition));
    w.u32(e.vitals.timeMs);
    w.u16(e.vitals.health);
    w.u16(e.vitals.healthMax);
    w.u16(e.vitals.armour);
    w.u16(e.vitals.armourMax);
    w.u16(e.vitals.stamina);
    w.u16(e.vitals.staminaMax);
    w.u8(e.vitals.flags);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, VitalsEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Vitals)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t tr = r.u8();
    VitalsState v;
    if (tr >= static_cast<uint8_t>(VitalTransition::Count) || !decode(r, v) || !r.atEnd()) return false;
    out.transition = static_cast<VitalTransition>(tr);
    out.vitals = v;
    return true;
}

// ---- VitalsSender -----------------------------------------------------------------------------------------------

void VitalsSender::reset() {
    haveSent_ = false;
    lastSent_ = VitalsState{};
    lastSentAt_ = 0;
}

VitalsSender::Decision VitalsSender::sample(VitalsState cur, uint32_t nowMs) {
    Decision d;
    if (!haveSent_) {
        d.sendState = true;
        d.sendEvent = true;
        d.transition = VitalTransition::Initial;
        d.state = cur;
        lastSent_ = cur;
        lastSentAt_ = nowMs;
        haveSent_ = true;
        return d;
    }

    const bool wasDead = lastSent_.dead();
    const bool nowDead = cur.dead();
    const bool armourBroke = lastSent_.armour > 0 && cur.armour == 0;
    if (armourBroke) cur.flags |= kVitalArmourBroken;

    if (!wasDead && nowDead) {
        d.transition = VitalTransition::Died;
        d.sendEvent = true;
        d.sendState = true;
    } else if (wasDead && !nowDead) {
        d.transition = VitalTransition::Respawned;
        d.sendEvent = true;
        d.sendState = true;
    } else if (armourBroke) {
        d.transition = VitalTransition::ArmourBroken;
        d.sendEvent = true;
        d.sendState = true;
    }

    const bool hpChanged =
        absDiff(cur.health, lastSent_.health) >= kHealthDeltaPts ||
        absDiff(cur.healthPct(), lastSent_.healthPct()) >= kHealthDeltaPct ||
        cur.healthMax != lastSent_.healthMax ||
        (cur.health == cur.healthMax && lastSent_.health != lastSent_.healthMax && cur.healthMax > 0);
    const bool arChanged =
        absDiff(cur.armour, lastSent_.armour) >= kArmourDeltaPts ||
        absDiff(cur.armourPct(), lastSent_.armourPct()) >= kArmourDeltaPct ||
        cur.armourMax != lastSent_.armourMax ||
        cur.hasArmourSlot() != lastSent_.hasArmourSlot();
    const bool flagChanged = cur.invincible() != lastSent_.invincible();
    const bool stamChanged =
        absDiff(cur.staminaPct(), lastSent_.staminaPct()) >= kStaminaDeltaPct ||
        cur.exhausted() != lastSent_.exhausted() ||
        (cur.stamina == cur.staminaMax && lastSent_.stamina != lastSent_.staminaMax && cur.staminaMax > 0);

    const int32_t since = timeDiff(nowMs, lastSentAt_);
    if (hpChanged || arChanged || flagChanged) {
        d.sendState = true;
    } else if (stamChanged && since >= static_cast<int32_t>(kStaminaMinMs)) {
        d.sendState = true;
    } else if (since >= static_cast<int32_t>(kHeartbeatMs)) {
        d.sendState = true;
    }

    if (d.sendState || d.sendEvent) {
        d.state = cur;
        lastSent_ = cur;
        lastSentAt_ = nowMs;
    }
    return d;
}

// ---- VitalsTracker ----------------------------------------------------------------------------------------------

void VitalsTracker::reset() {
    have_ = false;
    detailed_ = false;
    cur_ = VitalsState{};
    lastRecvAt_ = 0;
    lastDamagedAt_ = 0;
    haveDamaged_ = false;
    wasDead_ = false;
    hadArmour_ = false;
}

VitalEdge VitalsTracker::applyIncoming(const VitalsState& s, VitalTransition hint, uint32_t nowMs, bool fromEvent) {
    if (have_ && detailed_) {
        const int32_t dt = timeDiff(s.timeMs, cur_.timeMs);
        if (dt < 0) return VitalEdge::None;
        // Same timestamp as an already-applied event/state: accept event metadata but don't double-fire edges.
        if (dt == 0 && !fromEvent) {
            lastRecvAt_ = nowMs;
            return VitalEdge::None;
        }
    }

    const bool hadBefore = have_;
    const bool firstDetailed = !detailed_;
    const bool prevDead = have_ ? wasDead_ : false;
    const bool prevHadArmour = have_ ? hadArmour_ : false;
    const uint16_t prevHp = have_ ? cur_.health : s.health;
    const uint16_t prevHpMax = have_ ? cur_.healthMax : s.healthMax;
    const uint16_t prevAr = have_ ? cur_.armour : s.armour;
    const uint8_t prevHpPct = have_ ? cur_.healthPct() : s.healthPct();

    cur_ = s;
    have_ = true;
    detailed_ = true;
    lastRecvAt_ = nowMs;
    wasDead_ = s.dead();
    hadArmour_ = s.armour > 0;

    if (firstDetailed && (!hadBefore || hint == VitalTransition::Initial)) return VitalEdge::None;

    const bool nowDead = s.dead();
    if ((!prevDead && nowDead) || (hint == VitalTransition::Died && !prevDead)) {
        lastDamagedAt_ = nowMs;
        haveDamaged_ = true;
        return VitalEdge::Died;
    }
    if ((prevDead && !nowDead) || (hint == VitalTransition::Respawned && prevDead)) {
        return VitalEdge::Respawned;
    }
    if ((prevHadArmour && s.armour == 0 && !nowDead) ||
        (hint == VitalTransition::ArmourBroken && prevHadArmour)) {
        lastDamagedAt_ = nowMs;
        haveDamaged_ = true;
        return VitalEdge::ArmourBroken;
    }
    if (!firstDetailed) {
        const bool tookDmg = (s.health < prevHp && s.healthMax == prevHpMax) ||
                             (s.armour < prevAr) || (s.healthPct() < prevHpPct);
        if (tookDmg) {
            lastDamagedAt_ = nowMs;
            haveDamaged_ = true;
            return VitalEdge::Damaged;
        }
        if (s.health > prevHp || s.healthPct() > prevHpPct) return VitalEdge::Healed;
    }
    return VitalEdge::None;
}

VitalEdge VitalsTracker::onState(const VitalsState& s, uint32_t nowMs) {
    return applyIncoming(s, VitalTransition::None, nowMs, false);
}

VitalEdge VitalsTracker::onEvent(const VitalsEvent& e, uint32_t nowMs) {
    return applyIncoming(e.vitals, e.transition, nowMs, true);
}

void VitalsTracker::onPedHealthFallback(uint8_t healthPct, uint32_t sampleTimeMs, uint32_t nowMs) {
    if (detailed_) return;
    const uint8_t clamped = std::min<uint8_t>(healthPct, 100);
    if (have_ && clamped < cur_.healthPct()) {
        lastDamagedAt_ = nowMs;
        haveDamaged_ = true;
    }
    cur_.timeMs = sampleTimeMs;
    cur_.health = clamped;
    cur_.healthMax = 100;
    cur_.armour = 0;
    cur_.armourMax = 0;
    cur_.stamina = 1000;
    cur_.staminaMax = 1000;
    cur_.flags = clamped == 0 ? kVitalDead : 0;
    have_ = true;
    lastRecvAt_ = nowMs;
    wasDead_ = cur_.dead();
}

bool VitalsTracker::stale(uint32_t nowMs) const {
    return !have_ || timeDiff(nowMs, lastRecvAt_) > static_cast<int32_t>(kStaleMs);
}

uint32_t VitalsTracker::lastRecvAgeMs(uint32_t nowMs) const {
    if (!have_) return 0xFFFFFFFFu;
    const int32_t d = timeDiff(nowMs, lastRecvAt_);
    return d > 0 ? static_cast<uint32_t>(d) : 0u;
}

uint32_t VitalsTracker::lastDamagedAgeMs(uint32_t nowMs) const {
    if (!haveDamaged_) return 0xFFFFFFFFu;
    const int32_t d = timeDiff(nowMs, lastDamagedAt_);
    return d > 0 ? static_cast<uint32_t>(d) : 0u;
}

}  // namespace luzlink
