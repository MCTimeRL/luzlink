// LuzLink core: S10 communication between the two players (docs/comms.md). Pure core without game calls.
// - Ev::Comms = 22 (reliable channel), sub-tagged: text chat (S10.5), shared map waypoint (S10.3) and 3D world pings (S10.4).
// - ChatChannel: cleaned UTF-8 up to 180 characters, rate limits on both ends, replay guard, a short history & active 3D pings.
// - WaypointSync: what to send when the local waypoint changes and what to do with the partner's, without echoes.
// - PartnerBlip planner (S10.1): entity blip near, coordinate blip far or hidden, never both.
// - Bearing, distance and screen-edge compass arrows for the partner HUD & 3D pings (S10.8 / S10.8*).
#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

// ---------------------------------------------------------------------------------------------------- wire

constexpr size_t kChatMaxChars = 180;                  // code points
constexpr size_t kChatMaxBytes = kChatMaxChars * 4;    // UTF-8 worst case

enum class CommsKind : uint8_t {
    Chat = 1,
    WaypointSet = 2,
    WaypointClear = 3,
    Ping3D = 4,  // S10.4: 3D world / shared-entity ping (6 s TTL)
};

enum class PingKind : uint8_t {
    Location = 0,
    Entity = 1,
    Danger = 2,
};

constexpr uint32_t kPingTtlMs = 6000;
constexpr uint32_t kPingDoubleTapMs = 700;
constexpr float kPingDoubleTapDistM = 4.f;

// WaypointClear: only the partner's marker goes, a waypoint adopted there stays (reached it, or sharing switched off).
constexpr uint8_t kCommsKeepAdopted = 1u << 0;
// Ping3D flags.
constexpr uint8_t kPingFlagEntity = 1u << 0;
constexpr uint8_t kPingFlagDanger = 1u << 1;
constexpr uint8_t kPingFlagsMask = kPingFlagEntity | kPingFlagDanger;

struct CommsEvent {
    CommsKind kind = CommsKind::Chat;
    uint8_t flags = 0;
    uint32_t seq = 0;       // per sender, strictly rising: older or repeated ones are dropped
    uint32_t timeMs = 0;    // the sender's clock
    std::string text;       // Chat
    Vec3 pos{};             // WaypointSet / Ping3D, metres (sent in centimetres)
    uint16_t targetNetId = 0;  // Ping3D: S3.1 shared entity NetId when kPingFlagEntity is set
    PingKind pingKind = PingKind::Location;
};

// [Msg::Event][Ev::Comms][kind u8][flags u8][seq u32][timeMs u32]
//   + Chat: [n u16][n bytes]
//   + WaypointSet: [3 x i32 cm]
//   + Ping3D: [3 x i32 cm][targetNetId u16][pingKind u8] (27 bytes total)
std::vector<uint8_t> encodeEvent(const CommsEvent& e);
// False on anything short, long, unknown or out of range; chat text comes out cleaned.
bool decodeEvent(const std::vector<uint8_t>& message, CommsEvent& out);

// ---------------------------------------------------------------------------------------------------- text

// Valid UTF-8 only; control, line-break and direction-override characters removed, runs of spaces folded, trimmed,
// at most MAXCHARS code points.
std::string cleanChat(std::string_view in, size_t maxChars = kChatMaxChars);
size_t utf8Length(std::string_view s);
// Drops the last code point (backspace in the chat line).
void utf8Pop(std::string& s);

// ---------------------------------------------------------------------------------------------------- chat

// A token bucket: BURST at once, then one every REFILL ms. Safe across the 32-bit clock wrap.
class RateLimiter {
public:
    RateLimiter(uint32_t burst, uint32_t refillMs) : burst_(burst), refillMs_(refillMs), tokens_(burst) {}
    bool take(uint32_t now);
    void reset() { tokens_ = burst_, started_ = false; }
    // Milliseconds until the next token (0 when one is ready).
    uint32_t waitMs(uint32_t now) const;

private:
    void refill(uint32_t now);
    uint32_t burst_, refillMs_, tokens_;
    uint32_t last_ = 0;
    bool started_ = false;
};

struct ChatLine {
    bool mine = false;
    std::string name;
    std::string text;
    uint32_t atMs = 0;  // local clock
};

enum class ChatResult : uint8_t { Ok = 0, Empty, TooFast, Off };

struct CommsStats {
    uint32_t chatSent = 0, chatRecv = 0;
    uint32_t chatLimitedOut = 0;  // refused here before sending
    uint32_t chatLimitedIn = 0;   // the partner flooded: dropped here
    uint32_t waypointSent = 0, waypointRecv = 0;
    uint32_t pingSent = 0, pingRecv = 0;
    uint32_t pingLimitedOut = 0, pingLimitedIn = 0;
    uint32_t stale = 0;           // repeated or older sequence numbers
    uint32_t bad = 0;             // did not decode
};

struct ActivePing {
    bool active = false;
    bool mine = false;
    uint32_t seq = 0;
    Vec3 pos{};
    uint16_t targetNetId = 0;
    PingKind kind = PingKind::Location;
    uint32_t createdAtMs = 0;
    uint32_t ttlMs = kPingTtlMs;
};

// One per connection: chat history, active 3D pings, limits, sequence numbers both ways.
class CommsChannel {
public:
    static constexpr size_t kHistory = 24;
    static constexpr uint32_t kSendBurst = 4, kSendRefillMs = 1500;
    static constexpr uint32_t kRecvBurst = 8, kRecvRefillMs = 1000;
    static constexpr uint32_t kPingSendBurst = 3, kPingSendRefillMs = 1500;
    static constexpr uint32_t kPingRecvBurst = 6, kPingRecvRefillMs = 1000;

    // A new partner: sequence numbers and limits start over; the history stays.
    void newPeer();
    void reset();

    // Cleans TEXT and fills OUT when it may be sent now; the line goes into the history under NAME.
    ChatResult say(std::string_view text, const std::string& name, uint32_t now, CommsEvent& out);
    // S10.4: creates a rate-limited 3D ping (auto-upgrades to Danger on quick double-tap at the same spot/entity).
    bool placePing(Vec3 pos, uint16_t targetNetId, PingKind kind, uint32_t now, CommsEvent& out);
    // Stamps a waypoint (or other) event with this side's next sequence number.
    void stamp(CommsEvent& e, uint32_t now);
    // The partner's event: false when stale or flooding. A chat line is added to the history under NAME.
    bool accept(const CommsEvent& e, const std::string& name, uint32_t now);
    // Expires local and peer 3D pings whose TTL elapsed (wraparound-safe).
    void tickPings(uint32_t now);
    void noteBad() { stats_.bad++; }

    const std::deque<ChatLine>& history() const { return history_; }
    const ActivePing& localPing() const { return localPing_; }
    const ActivePing& peerPing() const { return peerPing_; }
    const CommsStats& stats() const { return stats_; }
    uint32_t sendWaitMs(uint32_t now) const { return send_.waitMs(now); }
    uint32_t pingWaitMs(uint32_t now) const { return pingSend_.waitMs(now); }

private:
    void push(ChatLine line);
    RateLimiter send_{kSendBurst, kSendRefillMs};
    RateLimiter recv_{kRecvBurst, kRecvRefillMs};
    RateLimiter pingSend_{kPingSendBurst, kPingSendRefillMs};
    RateLimiter pingRecv_{kPingRecvBurst, kPingRecvRefillMs};
    uint32_t seq_ = 0;
    uint32_t peerSeq_ = 0;
    bool havePeerSeq_ = false;
    std::deque<ChatLine> history_;
    ActivePing localPing_{};
    ActivePing peerPing_{};
    CommsStats stats_{};
};

// ---------------------------------------------------------------------------------------------------- waypoint

// [comms] waypoint=: how the partner's waypoint shows here. 0 also stops sharing the own one.
enum class WaypointMode : uint8_t { Off = 0, Marker = 1, Adopt = 2 };

struct WaypointSample {
    bool active = false;
    Vec3 pos{};
};

enum class WaypointAction : uint8_t {
    None = 0,
    ShowMarker,   // put or move the partner's waypoint blip
    HideMarker,
    SetOwn,       // Adopt: set the game's waypoint
    ClearOwn,     // Adopt: remove the game's waypoint
};

struct WaypointOrder {
    WaypointAction action = WaypointAction::None;
    Vec3 pos{};
};

class WaypointSync {
public:
    static constexpr float kSameM = 2.f;          // closer than this (flat) is the same waypoint
    static constexpr float kArrivedM = 40.f;      // cleared this close to it: reached, not removed by hand
    static constexpr uint32_t kApplyMs = 2000;    // how long the game may take to show an adopted waypoint
    static constexpr uint32_t kHostWinsMs = 1500; // both set at once: the host's stays

    void configure(WaypointMode mode, bool host);
    WaypointMode mode() const { return mode_; }
    bool host() const { return host_; }
    // A new partner: the own waypoint is sent again, the partner's forgotten.
    void reset();

    // What the game shows now (and where the player is). True when OUT must go to the partner.
    bool onLocal(const WaypointSample& s, Vec3 playerPos, uint32_t now, CommsEvent& out);
    // The partner's WaypointSet / WaypointClear.
    WaypointOrder onRemote(const CommsEvent& e, uint32_t now);
    // Leaving Marker mode, or the connection ended.
    bool peerHasWaypoint() const { return peer_.active; }
    const WaypointSample& peerWaypoint() const { return peer_; }
    const WaypointSample& localWaypoint() const { return known_; }

private:
    static bool same(const WaypointSample& a, const WaypointSample& b);
    WaypointMode mode_ = WaypointMode::Marker;
    bool host_ = false;
    bool haveKnown_ = false;
    bool shared_ = false;  // the partner was told of an active waypoint of ours
    WaypointSample known_{};
    WaypointSample peer_{};
    bool pending_ = false;
    WaypointSample target_{};
    uint32_t pendingSince_ = 0;
    bool changed_ = false;
    uint32_t changedAt_ = 0;
};

// ---------------------------------------------------------------------------------------------------- partner blip

enum class BlipMode : uint8_t { None = 0, Entity, Coord };

struct BlipInput {
    uint32_t now = 0;
    bool enabled = true;    // [comms] blip
    bool connected = false;
    uint32_t puppet = 0;    // the puppet's entity handle (0: none)
    bool puppetShown = false;  // spawned and visible (not parked far away)
    bool farAway = false;       // the streaming zone is Far
    bool farEnabled = true; // [world] far_blip
    bool havePos = false;
    Vec3 localPos{};
    Vec3 peerPos{};
};

struct BlipDecision {
    BlipMode mode = BlipMode::None;
    uint32_t entity = 0;  // Entity: follow this one
    Vec3 pos{};           // Coord: put it here
    bool move = false;    // Coord: the position changed enough to update the blip
};

class BlipPlanner {
public:
    static constexpr float kCoordBeyondM = 150.f;  // further than this: coordinate blip
    static constexpr float kEntityWithinM = 140.f; // closer than this again: entity blip
    static constexpr uint32_t kMoveEveryMs = 100;  // coordinate blip: at most 10 Hz ...
    static constexpr float kMoveStepM = 0.5f;      // ... and only for half a metre or more

    void reset();
    BlipDecision plan(const BlipInput& in);
    // ADD_BLIP_FOR_ENTITY gave no handle: coordinate blips until reset().
    void noteEntityFailed() { entityFailed_ = true; }
    bool entityFailed() const { return entityFailed_; }

private:
    bool distant_ = false;
    bool entityFailed_ = false;
    bool placed_ = false;
    Vec3 last_{};
    uint32_t lastAt_ = 0;
};

// ---------------------------------------------------------------------------------------------------- HUD

// Where TARGET is as seen from FROM looking along HEADING (game heading, radians: 0 north, counter-clockwise):
// radians in (-pi, pi], 0 ahead, positive to the right.
float bearingTo(Vec3 from, float heading, Vec3 target);
// "45 m", "950 m", "1.2 km" ("1,2 km" in German), "12 km"; "?" for a negative or unusable distance.
std::string distanceText(float metres, bool german = false);

// S10.8*: screen-edge compass arrow for off-screen partner or active 3D ping.
struct EdgeArrow {
    bool visible = false;
    float x = 0.5f;        // normalized 0..1 screen X clamped onto inner border
    float y = 0.5f;        // normalized 0..1 screen Y clamped onto inner border
    float angleRad = 0.f;  // 0 = up, +pi/2 = right, pi = down, -pi/2 = left
};

EdgeArrow computeEdgeArrow(bool onScreen, float screenX, float screenY, float bearingRad, float marginNorm = 0.055f);

}  // namespace luzlink
