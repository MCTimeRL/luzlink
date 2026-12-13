// LuzLink core (S13): Discord Rich Presence, live activity derivation, Discord game invites (S1.10 LZ-... secret),
// Ask-to-Join request queue, and cold-start pending-discord-join.txt codec.
// Pure C++20, zero game headers, zero external Discord SDK dependencies.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace luzlink {

constexpr uint32_t kDiscordMaxFrameBytes = 65536u;
constexpr uint32_t kDiscordUpdateIntervalMs = 5000u;
constexpr uint32_t kDiscordReconnectMs = 15000u;
constexpr uint32_t kDiscordKeepaliveMs = 15000u;  // OV-23: Ping keepalive to prevent Discord 30 s idle pipe close
constexpr uint32_t kDiscordJoinRequestTtlMs = 60000u;
constexpr int64_t kDiscordPendingJoinTtlSec = 180;  // 3 minutes for cold-start auto-join
constexpr size_t kDiscordMaxJoinRequests = 8u;
constexpr const char* kDefaultDiscordAppId = "1359482071638294528";

enum class DiscordOp : uint32_t {
    Handshake = 0,
    Frame = 1,
    Close = 2,
    Ping = 3,
    Pong = 4,
};

enum class DiscordStatusDisplay : uint8_t {
    GameName = 0,  // "Grand Theft Auto VI"
    State = 1,     // e.g. "Zu zweit in Vice City"
    Details = 2,   // e.g. "Auf der Flucht (★★★☆☆☆)"
};

enum class DiscordVehKind : uint8_t {
    None = 0,
    Car = 1,
    Bike = 2,
    Boat = 3,
    Heli = 4,
    Plane = 5,
};

struct DiscordConfig {
    bool enabled = true;
    bool allowJoin = true;           // [discord] allow_join=1 (private party + LZ-... join secret)
    bool autoAcceptFriends = false;  // [discord] auto_accept_friends=0
    std::string launchCmd;           // [discord] launch_cmd= (optional override for HKCU URI handler)
    bool showCharacter = true;       // [discord] show_character=1 (Jason/Lucia portrait badge)
    bool showActivity = true;        // [discord] show_activity=1 (detailed live activity text)
    bool showPartner = false;        // [discord] show_partner=0 (opt-in partner display name)
    uint8_t statusDisplay = 0;       // [discord] status_display=0..2 (Discord status_display_type)
    std::string appId = kDefaultDiscordAppId;  // [discord] app_id=
    bool german = true;
};

struct DiscordSnapshot {
    bool inSession = false;
    bool isGuest = false;
    bool connected = false;
    bool waiting = false;
    bool peerPaused = false;
    bool partnerFar = false;
    float partnerDistanceM = -1.f;
    int myRole = 0;    // 0 none, 1 Lucia, 2 Jason
    int peerRole = 0;  // 0 none, 1 Lucia, 2 Jason
    std::string peerName;
    std::string inviteCode;      // Host's S1.10 LZ-... invite code when ready
    std::string sessionSalt;     // Stable session/host key salt (never emitted raw; hashed into party.id)
    int64_t startUnixSec = 0;    // Session or game start timestamp (UTC seconds)

    // S13.3 live gameplay context (ordered by priority in deriveDiscordPresence).
    bool localDowned = false;
    bool localBeingRevived = false;
    bool peerDowned = false;
    bool revivingPeer = false;
    bool inCutscene = false;
    bool inMission = false;
    bool inRobbery = false;
    uint8_t wantedStars = 0;  // 0..6
    bool sameVehicle = false;
    bool driveBy = false;
    DiscordVehKind vehKind = DiscordVehKind::None;
    bool inWorkshop = false;
    bool inSafehouse = false;
    bool inShop = false;
    bool inSideActivity = false;
    bool inInterior = false;
};

struct DiscordPresence {
    bool clear = false;
    uint8_t statusDisplayType = 0;  // 0=Name, 1=State, 2=Details
    std::string details;
    std::string state;
    std::string largeImage;
    std::string largeText;
    std::string smallImage;
    std::string smallText;
    int64_t startTimestamp = 0;

    bool hasParty = false;
    std::string partyId;
    uint8_t partySize = 0;
    uint8_t partyMax = 0;
    uint8_t partyPrivacy = 0;  // 0 = PRIVATE (invite/ask-to-join only, never public!)

    std::string joinSecret;  // Validated LZ-... code when hosting & allowJoin & not full
    std::string buttonLabel; // Optional info button ONLY when joinSecret is empty & !allowJoin
    std::string buttonUrl;

    bool operator==(const DiscordPresence& o) const;
    bool operator!=(const DiscordPresence& o) const { return !(*this == o); }
};

struct DiscordJoinRequest {
    std::string userId;
    std::string username;
    std::string globalName;
    std::string avatar;
    uint32_t receivedAtMs = 0;

    std::string displayName() const { return !globalName.empty() ? globalName : username; }
};

enum class DiscordEventKind : uint8_t {
    Unknown = 0,
    Ready = 1,
    ActivityJoin = 2,
    ActivityJoinRequest = 3,
    Error = 4,
    Ack = 5,
};

struct DiscordInbound {
    DiscordEventKind kind = DiscordEventKind::Unknown;
    std::string cmd;
    std::string evt;
    std::string nonce;
    std::string userId;
    std::string username;
    std::string globalName;
    std::string avatar;
    std::string secret;       // Raw secret from ACTIVITY_JOIN
    std::string validInvite;  // Canonical validated LZ-... code if secretValid
    bool secretValid = false;
    int errorCode = 0;
    std::string errorMessage;
};

struct DiscordOutFrame {
    DiscordOp op = DiscordOp::Frame;
    std::string json;
};

struct DiscordStats {
    bool enabled = true;
    bool connected = false;
    bool ready = false;
    int pipeIndex = -1;  // 0..9 or -1 disconnected
    bool inviteReady = false;
    bool allowJoin = true;
    bool uriRegistered = false;
    std::string discordUser;
    std::string activeSummary;
    std::string lastError;
    uint32_t activitiesSent = 0;
    uint32_t joinRequestsIn = 0;
    uint32_t joinAccepted = 0;
    uint32_t joinDeclined = 0;
    uint32_t joinsReceived = 0;
    uint32_t invalidSecrets = 0;
    uint32_t errorsIn = 0;
    uint32_t reconnects = 0;
    uint32_t pingsSent = 0;
    uint32_t pendingRequests = 0;
};

// ---- Pure IPC framing, validation & JSON helpers -------------------------------------------------------------------

std::vector<uint8_t> encodeDiscordIpcFrame(DiscordOp op, const std::string& json);
bool peekDiscordIpcHeader(const uint8_t* header8, size_t len, DiscordOp& outOp, uint32_t& outPayloadLen);
bool decodeDiscordIpcFrame(const uint8_t* data, size_t len, DiscordOp& outOp, std::string& outJson,
                           size_t& outConsumed);

std::string jsonEscape(const std::string& utf8);
bool isValidDiscordAppId(const std::string& appId);
bool isValidDiscordUserId(const std::string& userId);
std::string effectiveDiscordAppId(const DiscordConfig& cfg);

// Strictly validates a Discord ACTIVITY_JOIN secret or URI payload as an S1.10 LZ-... invite code.
bool validateDiscordJoinSecret(const std::string& rawSecret, std::string& outCode);
bool extractSecretFromDiscordUri(const std::string& uriOrArg, std::string& outCode);

// Safe, non-leaking 24-hex party ID derived via SHA-256 from session salt.
std::string deriveDiscordPartyId(const std::string& sessionSalt);

// Parse an inbound Discord IPC JSON frame (READY, ACTIVITY_JOIN, ACTIVITY_JOIN_REQUEST, ERROR).
bool parseDiscordMessage(const std::string& json, DiscordInbound& out);

// Build outbound Discord IPC JSON payloads.
std::string buildHandshakeJson(const std::string& appId);
std::string buildSubscribeJson(const std::string& evt, const std::string& nonce);
std::string buildSetActivityJson(uint32_t pid, const DiscordPresence& presence, const std::string& nonce);
std::string buildJoinReplyJson(bool accept, const std::string& userId, const std::string& nonce);

// Derive S13.2 + S13.3 + S13.4 Rich Presence from current co-op snapshot and config.
DiscordPresence deriveDiscordPresence(const DiscordSnapshot& snap, const DiscordConfig& cfg);

// Cold-start pending-discord-join.txt codec (S13.5, 3-minute TTL).
std::string serializePendingDiscordJoin(const std::string& inviteCode, int64_t nowUnixSec);
bool parsePendingDiscordJoin(const std::string& content, int64_t nowUnixSec, std::string& outInviteCode);

// ---- Deterministic S13 IPC protocol & request state machine (pure core) --------------------------------------------

class DiscordController {
public:
    void configure(const DiscordConfig& cfg);
    const DiscordConfig& config() const { return cfg_; }

    // Called when the Win32 named pipe connects (pipeIndex 0..9, or 99 for custom test pipe).
    void onPipeConnected(int pipeIndex, uint32_t nowMs);
    void onPipeDisconnected(uint32_t nowMs);

    // Process an inbound IPC frame from Discord.
    void onInboundFrame(DiscordOp op, const std::string& json, uint32_t nowMs);

    // Periodic tick (called by the worker thread): enforces 5 s rate limit, expires 60 s join requests.
    void tick(const DiscordSnapshot& snap, uint32_t pid, uint32_t nowMs);

    // Force an activity clear frame (e.g. shutdown / disabled).
    void requestClear(uint32_t pid);

    // User/UI response to an Ask-to-Join request (empty userId targets the oldest pending request).
    bool respondJoinRequest(const std::string& userId, bool accept);

    // Drain outbound IPC frames to write to the pipe.
    std::vector<DiscordOutFrame> takeOutbound();

    // Drain validated LZ-... invite codes received via ACTIVITY_JOIN.
    std::vector<std::string> takeAutoJoins();

    // Drain human-readable toast notices (UTF-8) for luzui feed.
    struct Notice {
        std::string text;
        int tone = 0;  // 0 info, 1 success, 2 warning, 3 error
    };
    std::vector<Notice> takeNotices();

    // Pending Ask-to-Join requests for the F4 card.
    const std::vector<DiscordJoinRequest>& pendingRequests() const { return requests_; }

    DiscordStats stats() const;
    bool isConnected() const { return pipeConnected_; }
    bool isReady() const { return ready_; }
    bool shouldReconnect(uint32_t nowMs) const;

private:
    std::string nextNonce(const char* prefix);
    void queueFrame(DiscordOp op, std::string json);
    void queueJoinReply(bool accept, const std::string& userId);

    DiscordConfig cfg_;
    bool pipeConnected_ = false;
    bool ready_ = false;
    int pipeIndex_ = -1;
    uint32_t disconnectedAtMs_ = 0;
    bool hasEverDisconnected_ = false;
    uint32_t lastActivitySentAtMs_ = 0;
    uint32_t lastIoAtMs_ = 0;
    bool hasSentActivity_ = false;
    DiscordPresence lastSent_{};
    uint32_t nonceSeq_ = 1;

    std::string discordUser_;
    std::string activeSummary_;
    std::string lastError_;
    uint32_t activitiesSent_ = 0;
    uint32_t joinRequestsIn_ = 0;
    uint32_t joinAccepted_ = 0;
    uint32_t joinDeclined_ = 0;
    uint32_t joinsReceived_ = 0;
    uint32_t invalidSecrets_ = 0;
    uint32_t errorsIn_ = 0;
    uint32_t reconnects_ = 0;
    uint32_t pingsSent_ = 0;
    bool inviteReady_ = false;

    std::vector<DiscordJoinRequest> requests_;
    std::vector<DiscordOutFrame> outbox_;
    std::vector<std::string> autoJoins_;
    std::vector<Notice> notices_;
};

}  // namespace luzlink
