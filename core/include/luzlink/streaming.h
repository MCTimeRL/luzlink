// LuzLink core: S3.10 streaming, distance hysteresis & 1 Hz far-range presence (Msg::FarPresence = 14, StateKey 9).
// Pure core without game calls: wire codec and Near / StreamingIn / Far state machine with collision wait timeout,
// far-blip coordination and near-stream bandwidth throttling (>320 m).
#pragma once
#include <cstdint>
#include <vector>

#include "luzlink/state.h"
#include "luzlink/wire.h"

namespace luzlink {

constexpr uint32_t kStateKeyFarPresence = 9;
constexpr float kFarSpeedStep = 0.01f;  // 0.01 m/s up to 300.0 m/s
constexpr float kFarMaxSpeed = 300.f;

// Bitflags carried on FarPresenceState::flags.
constexpr uint8_t kFarFlagInVehicle = 1u << 0;
constexpr uint8_t kFarFlagDead = 1u << 1;
constexpr uint8_t kFarFlagPaused = 1u << 2;
constexpr uint8_t kFarFlagInInterior = 1u << 3;
constexpr uint8_t kFarFlagFarMode = 1u << 4;

struct FarPresenceState {
    uint32_t timeMs = 0;
    Vec3 pos{};
    float heading = 0.f;         // radians, [0, 2*pi)
    float speed = 0.f;           // m/s, [0, 300]
    uint32_t interiorId = 0;     // 0 outdoors, GTA VI interior ID when inside
    uint8_t flags = 0;           // kFarFlag*

    bool operator==(const FarPresenceState&) const = default;
};

// Fixed 26-byte wire format (type byte Msg::FarPresence = 14 + 25 payload bytes).
void encode(const FarPresenceState& s, Writer& w);
bool decode(Reader& r, FarPresenceState& out);

enum class StreamZone : uint8_t {
    Near = 0,         // Puppet visible and simulated normally
    StreamingIn = 1,  // Returned < showDistM: requesting collision & waiting for ground load (max 1.5 s)
    Far = 2,          // Beyond hideDistM (sustained): puppet parked, 1 Hz FarPresence + map blip
};

const char* streamZoneName(StreamZone z, bool german = false);

struct StreamingConfig {
    bool enabled = true;               // [world] streaming=1
    float showDistM = 280.f;           // Enter StreamingIn / Near when distance <= showDistM
    float hideDistM = 320.f;           // Enter Far when distance > hideDistM for hideHoldMs
    uint32_t hideHoldMs = 2000;        // Sustained far distance before parking puppet
    uint32_t collisionTimeoutMs = 1500;// Max StreamingIn collision wait before releasing puppet
    float collisionAssistDistM = 100.f;// Periodic 5 Hz REQUEST_COLLISION_AT_COORD when dist >= this
    uint32_t collisionPollMs = 200;    // 5 Hz collision request cadence
    uint32_t farSendMs = 1000;         // 1 Hz FarPresence heartbeat in Far mode
    bool farBlip = true;               // [world] far_blip=1: show world/minimap blip while Far
    bool throttleNearStreams = true;   // Drop 30 Hz Ped/Veh/Combat/Anim while Far (saves >95% BW)
    bool probe = false;                // [world] streaming_probe=0
};

struct StreamingInput {
    uint32_t now = 0;
    bool connected = false;
    bool skyCamActive = false;  // Partner flight forces immediate Near/StreamingIn pre-load
    bool peerPaused = false;
    Vec3 localPos{};
    bool hasPeerPos = false;
    Vec3 peerPos{};
    bool collisionLoaded = false;  // HAS_COLLISION_LOADED_AROUND_ENTITY(puppet)
};

struct StreamingDecision {
    StreamZone zone = StreamZone::Near;
    bool parkPuppet = false;          // True in Far: hide, disable collision, freeze, no tasks
    bool freezeForCollision = false;  // True in StreamingIn: hold puppet at target until ground loads
    bool requestCollision = false;    // True at 5 Hz during StreamingIn & outer Near ring (>= 100 m)
    Vec3 collisionCoord{};
    bool showFarBlip = false;         // True in Far when farBlip enabled and partner pos known
    Vec3 farBlipPos{};
    bool sendFarPresence = false;     // True on Far entry and 1 Hz while Far
    bool throttleNear = false;        // True in Far when throttleNearStreams enabled and not flying
    bool muteSyncMonitor = false;     // True in Far / StreamingIn to prevent false puppet DESYNC
    bool transitionChanged = false;   // True on the tick StreamZone changed
};

struct StreamingStats {
    StreamZone zone = StreamZone::Near;
    float distanceM = -1.f;          // < 0 when partner position unknown
    uint32_t peerInteriorId = 0;
    uint8_t peerFarFlags = 0;
    bool hasFarPresence = false;
    uint32_t farPresenceAgeMs = 0xFFFFFFFFu;
    uint32_t farEntries = 0;
    uint32_t streamInsCompleted = 0;
    uint32_t streamInTimeouts = 0;
    uint32_t collisionRequests = 0;
    uint32_t farSent = 0;
    uint32_t farRecv = 0;
    uint32_t nearPacketsSaved = 0;
};

class StreamingController {
public:
    void configure(const StreamingConfig& cfg);
    const StreamingConfig& config() const { return cfg_; }
    void reset();

    // Feeds an incoming Msg::FarPresence sample from the remote peer.
    void onFarPresence(const FarPresenceState& st, uint32_t now);

    // Evaluates one script tick and returns exact puppet/collision/blip/network commands.
    StreamingDecision tick(const StreamingInput& in);

    // Records a skipped high-rate near sample for diagnostics.
    void noteNearPacketSaved() { stats_.nearPacketsSaved++; }

    StreamZone zone() const { return zone_; }
    bool hasPeerFarPresence() const { return haveFar_; }
    const FarPresenceState& peerFarPresence() const { return peerFar_; }
    StreamingStats stats(uint32_t now) const;

private:
    StreamingConfig cfg_{};
    StreamZone zone_ = StreamZone::Near;
    uint32_t farSinceMs_ = 0;
    uint32_t streamInSinceMs_ = 0;
    uint32_t lastCollisionReqMs_ = 0;
    uint32_t lastFarSentMs_ = 0;

    bool haveFar_ = false;
    FarPresenceState peerFar_{};
    uint32_t lastFarRecvAtMs_ = 0;

    StreamingStats stats_{};
};

}  // namespace luzlink
