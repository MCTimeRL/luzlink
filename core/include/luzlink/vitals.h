// LuzLink core: health, body-part armour and stamina synchronisation (S2.7, docs/vitalwerte.md).
// Pure game-free module used by the plugin, fakepeer and offline tests (coretest).
//
// Design:
// - GTA VI tracks armour per body part (VI_GET_PED_VITAL / VI_GET_PED_VITAL_MAX slots 0..5, returning -1/-1 when
//   unarmoured) and stamina as a character-dependent float (~40..45). ArmourZones aggregates all active slots into
//   total armour/max without failing on -1/-1 slots.
// - VitalsState carries exact current/max values (18 bytes on wire via Msg::Vitals) so future S5.6 damage calculation
//   and S10.8 partner HUD both have full precision, without bloating the 30 Hz PedState or breaking .lzlg recordings.
// - VitalsSender implements "1 Hz or on change": 1 Hz heartbeat, immediate state on health/armour changes, throttled
//   (5 Hz) updates for stamina-only changes, plus reliable Ev::Vitals events on critical transitions (initial connect,
//   death, respawn, armour break).
// - VitalsTracker filters out-of-order packets, deduplicates reliable/unreliable transitions, falls back gracefully to
//   PedState::health for legacy recordings/peers, and exposes edge notifications and damage-flash timing.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/wire.h"

namespace luzlink {

constexpr size_t kArmourZones = 6;       // GTA VI verified VI_GET_PED_VITAL body-part slots (0..5)
constexpr float kStaminaScale = 10.f;    // wire unit: tenths of a GTA VI stamina point (44.2 -> 442)

// VitalsState::flags bits.
constexpr uint8_t kVitalDead = 1u << 0;            // ped is dead (health == 0 or IS_ENTITY_DEAD)
constexpr uint8_t kVitalArmourEquipped = 1u << 1;  // at least one armour zone has max > 0
constexpr uint8_t kVitalArmourBroken = 1u << 2;    // armour just dropped from > 0 to 0
constexpr uint8_t kVitalExhausted = 1u << 3;       // stamina <= 10 %
constexpr uint8_t kVitalInvincible = 1u << 4;      // local player has invincibility active

uint16_t staminaFromFloat(float value);
float staminaToFloat(uint16_t tenths);

// Raw GTA VI per-zone armour snapshot (VI_GET_PED_VITAL / VI_GET_PED_VITAL_MAX, slots 0..5).
// Slots without armour return -1/-1 in GTA VI and are ignored when aggregating.
struct ArmourZones {
    std::array<float, kArmourZones> cur{};
    std::array<float, kArmourZones> max{};

    bool hasAny() const;
    uint8_t activeCount() const;
    void aggregate(uint16_t& outCur, uint16_t& outMax, uint8_t& outActive) const;
    std::string probeString() const;
    bool operator==(const ArmourZones&) const = default;
};

struct VitalsState {
    uint32_t timeMs = 0;
    uint16_t health = 100;
    uint16_t healthMax = 100;
    uint16_t armour = 0;
    uint16_t armourMax = 0;
    uint16_t stamina = 1000;     // tenths (100.0)
    uint16_t staminaMax = 1000;  // tenths (100.0)
    uint8_t flags = 0;

    bool dead() const;
    bool hasArmourSlot() const;
    bool hasArmour() const { return armour > 0; }
    bool lowHealth() const { return !dead() && healthPct() <= 25; }
    bool exhausted() const;
    bool invincible() const { return (flags & kVitalInvincible) != 0; }

    float healthRatio() const;
    float armourRatio() const;
    float staminaRatio() const;
    uint8_t healthPct() const;
    uint8_t armourPct() const;
    uint8_t staminaPct() const;
};

// Normalises raw GTA VI readings into a clean VitalsState (handles -1/-1 armour, negative HP, NaN/huge stamina).
VitalsState makeVitals(uint32_t timeMs, int health, int healthMax, bool isDead, const ArmourZones& zones,
                       float stamina, float staminaMax, bool invincible = false);

// Unreliable wire format (Msg::Vitals = 10, 18 bytes total).
void encode(const VitalsState& s, Writer& w);
bool decode(Reader& r, VitalsState& out);

// Reliable event for critical vital transitions (Ev::Vitals = 13, 20 bytes total).
enum class VitalTransition : uint8_t {
    None = 0,
    Initial = 1,
    Died = 2,
    Respawned = 3,
    ArmourBroken = 4,
    Count
};
const char* vitalTransitionName(VitalTransition t, bool german = false);

struct VitalsEvent {
    VitalTransition transition = VitalTransition::None;
    VitalsState vitals;
};
std::vector<uint8_t> encodeEvent(const VitalsEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, VitalsEvent& out);

// Sender policy: 1 Hz heartbeat, immediate send on health/armour change, throttled 5 Hz for stamina-only changes,
// and reliable Ev::Vitals on initial connect, death, respawn or armour break.
class VitalsSender {
public:
    static constexpr uint32_t kHeartbeatMs = 1000;
    static constexpr uint32_t kStaminaMinMs = 200;
    static constexpr int kHealthDeltaPts = 2;
    static constexpr int kHealthDeltaPct = 2;
    static constexpr int kArmourDeltaPts = 2;
    static constexpr int kArmourDeltaPct = 2;
    static constexpr int kStaminaDeltaPct = 5;

    struct Decision {
        bool sendState = false;
        bool sendEvent = false;
        VitalTransition transition = VitalTransition::None;
        VitalsState state;
    };

    void reset();
    Decision sample(VitalsState current, uint32_t nowMs);
    bool haveSent() const { return haveSent_; }
    const VitalsState& lastSent() const { return lastSent_; }

private:
    bool haveSent_ = false;
    VitalsState lastSent_{};
    uint32_t lastSentAt_ = 0;
};

// Receiver-side tracker: filters stale out-of-order states, merges reliable events without double-triggering edges,
// falls back to PedState::health for legacy peers/recordings, and exposes clean UI/HUD/S5.6 queries.
enum class VitalEdge : uint8_t { None = 0, Died, Respawned, ArmourBroken, Damaged, Healed };

class VitalsTracker {
public:
    static constexpr uint32_t kStaleMs = 5000;

    void reset();
    VitalEdge onState(const VitalsState& s, uint32_t nowMs);
    VitalEdge onEvent(const VitalsEvent& e, uint32_t nowMs);
    // Used only until real Msg::Vitals / Ev::Vitals arrives (legacy recordings or older peers).
    void onPedHealthFallback(uint8_t healthPct, uint32_t sampleTimeMs, uint32_t nowMs);

    bool valid() const { return have_; }
    bool detailed() const { return detailed_; }
    const VitalsState& current() const { return cur_; }
    bool stale(uint32_t nowMs) const;
    uint32_t lastRecvAgeMs(uint32_t nowMs) const;
    uint32_t lastDamagedAgeMs(uint32_t nowMs) const;

private:
    VitalEdge applyIncoming(const VitalsState& s, VitalTransition hint, uint32_t nowMs, bool fromEvent);

    bool have_ = false;
    bool detailed_ = false;
    VitalsState cur_{};
    uint32_t lastRecvAt_ = 0;
    uint32_t lastDamagedAt_ = 0;
    bool haveDamaged_ = false;
    bool wasDead_ = false;
    bool hadArmour_ = false;
};

// Foundation for S5.6 (Treffer und Schaden): local hits observed on the invincible puppet without deducting local HP.
struct PuppetHit {
    uint32_t timeMs = 0;
    uint32_t weapon = 0;
    int32_t bone = 0;
    float damage = 0.f;
    bool byLocalPlayer = false;
};

}  // namespace luzlink
