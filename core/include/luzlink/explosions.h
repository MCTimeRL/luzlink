// LuzLink core: S3.7 authoritative explosions, script fires & entity fires (docs/explosionen.md,
// docs/research/explosionen.md). Uses the reserved Ev::ProjectileExplosion = 18 reliable channel with an explicit
// sub-tag so S5.4 throwables (ThrowStart / ThrowCancel) can plug into the same event without breaking the wire format.
// Pure core without game headers: tested offline in tests/coretest.cpp.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

// Sub-tags inside Ev::ProjectileExplosion (18).
enum class ExplosionSubKind : uint8_t {
    Explosion = 1,    // S3.7: authoritative explosion (ADD_EXPLOSION)
    FireStart = 2,    // S3.7: script fire with 16-bit ID and TTL (START_SCRIPT_FIRE)
    FireStop = 3,     // S3.7: explicit stop for a script fire (STOP_FIRE_IN_RANGE)
    EntityFire = 4,   // S3.7: shared S3.1 entity ignition/extinguish sync
    ThrowStart = 5,   // Reserved for S5.4 throwables (parsed safely if encountered)
    ThrowCancel = 6,  // Reserved for S5.4 throwables
};

// Flags on ExplosionEvent::flags.
constexpr uint8_t kExplFlagAudible = 1u << 0;
constexpr uint8_t kExplFlagInvisible = 1u << 1;
constexpr uint8_t kExplFlagNoDamage = 1u << 2;      // sender explicitly requests visual/audio-only
constexpr uint8_t kExplFlagVehicleBlast = 1u << 3;  // originated from an exploding vehicle
constexpr uint8_t kExplFlagValidMask =
    kExplFlagAudible | kExplFlagInvisible | kExplFlagNoDamage | kExplFlagVehicleBlast;

// Wire limits & constants.
constexpr int32_t kMinExplosionType = 0;
constexpr int32_t kMaxExplosionType = 127;
constexpr uint32_t kMinFireTtlMs = 2000;
constexpr uint32_t kDefaultFireTtlMs = 20000;
constexpr uint32_t kMaxFireTtlMs = 60000;
constexpr float kMaxFireSpreadRadius = 25.f;
constexpr float kMaxCameraShake = 5.f;
constexpr size_t kMaxActiveFires = 32;
constexpr uint8_t kDefaultMaxExplosionsPerSec = 10;

// Unified S3.7 event carried on Ev::ProjectileExplosion (18).
struct ProjectileExplosionEvent {
    ExplosionSubKind sub = ExplosionSubKind::Explosion;
    uint32_t eventId = 0;       // monotone per-sender ID for replay/dedup protection
    uint32_t timeMs = 0;        // sender clock (ms)
    Vec3 pos{};                 // world position (cm-quantised, |coord| <= kWorldLimit)

    // Explosion fields (sub == Explosion):
    int16_t explosionType = 0;  // 0..127 (GTA explosion enum)
    float damageScale = 1.f;    // [0.0f, 1.0f]
    float cameraShake = 1.f;    // [0.0f, 5.0f]
    NetId sourceNetId = 0;      // optional S3.1 NetId (e.g. exploding vehicle), 0 if none
    uint8_t flags = kExplFlagAudible;

    // Fire fields (sub == FireStart / FireStop):
    uint16_t fireId = 0;        // non-zero 16-bit fire ID scoped to sender
    uint32_t ttlMs = kDefaultFireTtlMs;
    float radius = 2.5f;        // spread/stop radius (m)

    // EntityFire fields (sub == EntityFire):
    bool entityOnFire = false;

    bool operator==(const ProjectileExplosionEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const ProjectileExplosionEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, ProjectileExplosionEvent& out);

struct ExplosionConfig {
    bool enabled = true;               // [world] explosions
    bool allowRemoteDamage = false;    // [world] explosion_damage (default false = safe visual/audio/shake only)
    bool syncFires = true;             // [world] fires
    uint32_t fireTtlMs = kDefaultFireTtlMs;
    uint8_t maxExplosionsPerSec = kDefaultMaxExplosionsPerSec;
    float echoSuppressRadiusM = 12.f;  // local detections within this radius & window of a remote blast are suppressed
    uint32_t echoSuppressMs = 1500;
    float localDedupRadiusM = 6.f;     // avoid sending duplicate blasts from the same explosion event
    uint32_t localDedupMs = 600;
    bool probe = false;                // [world] explosion_probe
};

struct ActiveFire {
    uint16_t fireId = 0;
    bool mine = false;
    Vec3 pos{};
    float radius = 2.5f;
    uint32_t startedAt = 0;
    uint32_t expiresAt = 0;
    int localHandle = -1;  // plugin-only runtime handle (never serialized)
};

// Instructions produced by ExplosionSync for the plugin adapter to execute on the script fiber.
struct ExplosionApply {
    bool valid = false;
    Vec3 pos{};
    int16_t explosionType = 0;
    float effectiveDamageScale = 0.f;  // 0.0f when allowRemoteDamage == false or kExplFlagNoDamage
    float cameraShake = 1.f;
    bool audible = true;
    bool invisible = false;
    NetId sourceNetId = 0;
    bool vehicleBlast = false;
    bool reportCrimeToWanted = false;  // true when host should notify S3.4 WantedController
};

struct FireStopCommand {
    uint16_t fireId = 0;
    Vec3 pos{};
    float radius = 2.5f;
    int localHandle = -1;
};

struct EntityFireApply {
    bool valid = false;
    NetId netId = 0;
    bool onFire = false;
};

struct ExplosionStats {
    uint32_t explosionsSent = 0;
    uint32_t explosionsRecv = 0;
    uint32_t explosionsDroppedRate = 0;
    uint32_t explosionsSuppressedEcho = 0;
    uint32_t explosionsRejectedReplay = 0;
    uint32_t firesSent = 0;
    uint32_t firesRecv = 0;
    uint32_t firesExpired = 0;
    uint32_t entityFiresSent = 0;
    uint32_t entityFiresRecv = 0;
    uint16_t activeLocalFires = 0;
    uint16_t activeRemoteFires = 0;
};

class ExplosionSync {
public:
    void configure(const ExplosionConfig& cfg);
    const ExplosionConfig& config() const { return cfg_; }

    // Resets all session state and returns every active remote fire so the plugin can extinguish them cleanly.
    std::vector<FireStopCommand> reset(bool host);

    // Local detection / emission (sender side):
    // Returns true and fills OUT if the explosion passes echo suppression, spatial dedup and rate limits.
    bool recordLocalExplosion(Vec3 pos, int16_t explosionType, float damageScale, bool audible, bool invisible,
                              float cameraShake, NetId sourceNetId, bool vehicleBlast, uint32_t now,
                              ProjectileExplosionEvent& out);

    // Registers a locally observed fire (or refreshes an existing nearby one within 3 m). Returns true if a new
    // FireStart event should be transmitted.
    bool recordLocalFire(Vec3 pos, float radius, uint32_t ttlMs, uint32_t now, ProjectileExplosionEvent& out);

    // Explicitly stops a locally tracked fire and produces FireStop.
    bool stopLocalFire(uint16_t fireId, uint32_t now, ProjectileExplosionEvent& out);

    // Emits an EntityFire edge for a locally owned S3.1 entity.
    bool recordLocalEntityFire(NetId netId, bool onFire, uint32_t now, ProjectileExplosionEvent& out);

    // Returns true if a locally observed explosion at POS is just an echo of a recently applied remote explosion.
    bool isEchoSuppressed(Vec3 pos, uint32_t now) const;

    // Receiver side: validates replay/bounds, records echo suppression, updates fire table, and returns apply action.
    bool onRemoteEvent(const ProjectileExplosionEvent& ev, uint32_t now, bool host,
                       ExplosionApply* outExplosion = nullptr, ActiveFire* outFireStart = nullptr,
                       FireStopCommand* outFireStop = nullptr, EntityFireApply* outEntityFire = nullptr);

    // Updates runtime handle assigned by the game when starting a remote fire.
    void bindRemoteFireHandle(uint16_t fireId, int localHandle);

    // Periodic tick: expires local fires (producing FireStop events to send) and expires remote fires (producing
    // FireStopCommands to extinguish locally), and prunes old echo/dedup/rate entries.
    void tick(uint32_t now, std::vector<ProjectileExplosionEvent>& outEventsToSend,
              std::vector<FireStopCommand>& outRemoteStops);

    const std::map<uint16_t, ActiveFire>& localFires() const { return localFires_; }
    const std::map<uint16_t, ActiveFire>& remoteFires() const { return remoteFires_; }
    ExplosionStats stats() const;

private:
    struct SpatialMark {
        Vec3 pos{};
        uint32_t expiresAt = 0;
        float radius = 0.f;
    };

    bool seenEventId(uint32_t id) const;
    void rememberEventId(uint32_t id);
    bool allowRate(uint32_t now);
    uint16_t allocFireId();
    void pruneMarks(uint32_t now);

    ExplosionConfig cfg_{};
    bool host_ = true;
    uint32_t nextEventId_ = 1;
    uint16_t nextFireId_ = 1;

    std::vector<SpatialMark> echoMarks_;
    std::vector<SpatialMark> localMarks_;
    std::vector<uint32_t> sentWindowMs_;

    std::array<uint32_t, 64> recentRemoteIds_{};
    size_t recentRemoteHead_ = 0;
    size_t recentRemoteCount_ = 0;

    std::map<uint16_t, ActiveFire> localFires_;
    std::map<uint16_t, ActiveFire> remoteFires_;
    ExplosionStats stats_{};
};

}  // namespace luzlink
