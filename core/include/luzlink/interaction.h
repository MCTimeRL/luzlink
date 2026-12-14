// LuzLink core (S14): Native target-focus interaction context resolver, hold-timer & abort guards,
// keyboard/controller glyph switching, rate limiter, and bounds-checked wire codec for Ev::Interaction (32).
// Pure C++20 — zero <windows.h>, zero game headers, wrap-safe uint32_t timers, dt <= 0.1 s capped.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/events.h"

namespace luzlink {

constexpr size_t kInteractionWireMaxBytes = 24u;
constexpr size_t kInteractionMaxSlotsPerPage = 4u;
constexpr uint32_t kInteractionMinTapCooldownMs = 350u;
constexpr uint32_t kInteractionRateWindowMs = 2000u;
constexpr uint8_t kInteractionMaxPerWindow = 4u;
constexpr float kInteractionDownedRangeM = 3.0f;
constexpr float kInteractionMaxGazeDeg = 32.0f;

// Reliable sub-ops on reserved Ev::Interaction = 32 (fixed 15-byte wire frame, <= 24 B).
enum class InteractionOp : uint8_t {
    Greet = 1,          // Short greeting / quip + partner wave (S2.4/S2.8)
    Ack = 2,            // Status acknowledgement (accepted, reason)
    CompanionHold = 3,  // Toggle autonomous companion wait/follow (S12.4* fakepeer)
    ActionHint = 4,     // Short feedback line on gift / greet / order
    Kiss = 5,           // S14 V2: Synchronized close Jason & Lucia kiss interaction
    HoldHands = 6,      // S14 V2: Toggle synchronized holding hands (kIntFlagHold = on/off)
    CallOver = 7,       // S14 V2: Wave & call partner / companion over from mid/far distance
};

constexpr uint8_t kIntFlagAccepted = 0x01u;
constexpr uint8_t kIntFlagHold = 0x02u;
constexpr uint8_t kIntFlagGerman = 0x04u;
constexpr uint8_t kIntFlagValidMask = 0x07u;

enum class InteractionStyle : uint8_t {
    Auto = 0,    // Smart Auto: native focus + luzui Native-Anchor (_UI_PROMPT_* if verified GXT)
    Native = 1,  // Register verified _UI_PROMPT_* handles alongside native focus
    Anchor = 2,  // Pure luzui Bottom-Right Native-Anchor (0.00 ms script draw)
};

enum class InputKind : uint8_t {
    Keyboard = 0,
    Controller = 1,
};

enum class InteractionContext : uint8_t {
    None = 0,
    PedFoot = 1,
    PedDowned = 2,
    SharedVehicle = 3,
    Companion = 4,
};

enum class InteractionDistanceBand : uint8_t {
    Close = 0,  // <= 2.8 m (Kiss, Hold Hands, Medkit/Armour, Swap, Cash)
    Mid = 1,    // 2.8..9.0 m (Call Over, Greet, Swap, Ping, Companion, Activity)
    Far = 2,    // > 9.0 m (Call Over, Swap, 3D-Ping, Fly to Partner, Companion)
};

enum class InteractionAction : uint8_t {
    None = 0,
    SwapLeads = 1,       // S1.5 Ev::Role (hold)
    Greet = 2,           // S2.4/S2.8 + Ev::Interaction::Greet (tap)
    GiveCash500 = 3,     // S7.1 $500 transfer (tap)
    NextPage = 4,        // Page switch (tap)
    GiveMedkit = 5,      // S7.7 medkit transfer (tap)
    GiveArmour = 6,      // S7.7 armour transfer (tap)
    InviteActivity = 7,  // S9.3/S9.5 activity/mission invite (tap)
    PartnerGesture = 8,  // S2.4 wave / hands emote (tap)
    RevivePartner = 9,   // S5.8 revive downed partner (hold)
    DriverSwap = 10,     // S4.3 cooperative driver swap (hold)
    ToggleVehLock = 11,  // S4.9 personal vehicle access toggle (tap)
    VehHazardPing = 12,  // S4.6/S10.4 hazard/ping (tap)
    CompanionHold = 13,  // S12.4* wait/follow toggle (tap)
    Kiss = 14,           // S14 V2: Synchronized close kiss (tap)
    HoldHands = 15,      // S14 V2: Toggle holding hands / let go (tap)
    CallOver = 16,       // S14 V2: Wave & call partner / companion over (tap)
    FlyToPartner = 17,   // S9.4: SkyCam flight to partner from far distance (tap)
    PingPartner = 18,    // S10.4: 3D world ping toward partner (tap)
    OpenBuckMe = 19,     // S15: Open BuckMe / co-op trade app (tap)
    BoardTogether = 20,  // S4.2: Call partner to car / board together (tap)
    RobberySignal = 21,  // S6: Robbery ready / split loot signal (tap)
};

const char* interactionOpName(InteractionOp op);
const char* interactionStyleName(InteractionStyle st, bool german = false);
const char* interactionContextName(InteractionContext ctx, bool german = false);
const char* interactionBandName(InteractionDistanceBand band, bool german = false);
const char* interactionActionName(InteractionAction act, bool german = false);
const char* inputKindName(InputKind k, bool german = false);

struct InteractionEvent {
    InteractionOp op = InteractionOp::Greet;
    uint8_t flags = 0;
    uint32_t seq = 0;
    uint8_t emoteId = 0;  // Greet emote 0..7, Ack reason 0..7, or ActionHint kind 0..15
    uint32_t param = 0;   // voiceContext hash (Greet), echoed seq (Ack), or cash/item param
    uint16_t value = 0;   // compact extra value (e.g. amount or count)

    bool operator==(const InteractionEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const InteractionEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, InteractionEvent& out);

// INI [interaction] settings (docs/richtlinien.md §2.4).
struct InteractionConfig {
    bool enabled = true;                         // [interaction] enabled=1
    InteractionStyle style = InteractionStyle::Auto;  // [interaction] style=auto|native|anchor
    bool hideVanillaTaunt = true;                // [interaction] hide_vanilla_taunt=1
    bool keepPillFallback = false;               // [interaction] keep_pill_fallback=0
    float maxRangeM = 18.0f;                     // [interaction] max_range_m=18 (4..30 m; covers full GTA VI lock-on)
    bool vehicleContext = true;                  // [interaction] vehicle_context=1
    bool companionOrders = true;                 // [interaction] companion_orders=1
    bool coupleActions = true;                   // [interaction] couple_actions=1 (Kiss & Hold Hands at close range)
    uint32_t holdSwapMs = 700u;                  // [interaction] hold_swap_ms=700
    uint32_t holdReviveMs = 2000u;               // [interaction] hold_revive_ms=2000
    bool german = true;
};

struct InteractionSlot {
    InteractionAction action = InteractionAction::None;
    uint8_t slotIndex = 0;  // 0..3
    bool isHold = false;
    uint32_t holdMs = 0;
    float holdProgress = 0.f;  // 0..1
    bool enabled = true;
    bool highlight = false;
    std::string keyKb;
    std::string keyPad;
    std::string labelEn;
    std::string labelDe;
};

struct InteractionInput {
    bool inSession = false;
    bool connected = false;
    bool flying = false;
    bool paused = false;
    bool cardOpen = false;
    bool chatOpen = false;
    bool localDead = false;
    bool localDowned = false;
    bool localArmed = false;

    bool peerAlive = false;
    bool peerDowned = false;
    bool peerBeingRevived = false;
    bool sameVehicle = false;
    bool localIsVehOwner = false;
    bool vehLocked = false;
    bool peerIsCompanion = false;
    bool companionHolding = false;

    bool nativeFocus = false;  // True when GET_PLAYER_INTERACTION_TARGET_ENTITY == puppet
    float distanceM = 999.f;
    float lookAngleDeg = 180.f;

    int peerRole = 0;  // 0 none, 1 Lucia, 2 Jason
    std::string peerName;
    bool swapAsked = false;
    bool swapPeerAsked = false;
    float externalSwapHold = 0.f;    // Shared progress from RolesController (0..1)
    float externalReviveHold = 0.f;  // Shared progress from DownedController (0..1)
    bool canAfford500 = true;
    uint16_t localMedkits = 0;
    uint16_t localArmourPacks = 0;

    // S14 V2: Rich live activity & state signals for variable action rules.
    bool holdingHands = false;
    bool kissing = false;
    bool localSprinting = false;
    bool localInVehicle = false;
    bool peerInVehicle = false;
    bool peerHealthLow = false;    // Partner HP < 65% -> auto-promotes GiveMedkit
    bool peerArmourLow = false;    // Partner armour < 35% -> auto-promotes GiveArmour
    bool inRobbery = false;        // S6 store robbery active
    bool inMission = false;        // S8 mission active
    bool wantedActive = false;     // S3.4 wanted level active (prioritizes tactical actions)
    bool phoneTradeReady = false;  // S15 BuckMe / trade available
    bool canFlyToPartner = false;  // S9.4 SkyCam flight available at far range

    InputKind inputKind = InputKind::Keyboard;
    bool keySwapHeld = false;
    bool keyReviveHeld = false;
    bool keyGreetPressed = false;
    bool keyGivePressed = false;
    bool keyPagePressed = false;
    bool keyCompanionPressed = false;
    bool keyAltPressed = false;
};

struct InteractionFrame {
    bool visible = false;
    bool nativeFocus = false;
    bool compactVehicleBar = false;         // Slim 1-line Luz HUD pill when sharing a vehicle
    bool vanillaPromptsSuppressed = false;  // True when native TALK/TAUNT were suppressed on puppet
    bool nativeMenuReplaced = false;        // True when GXT hook replaces GTA VI's native TALK/TAUNT menu directly
    bool suppressHeadPill = false;  // True when S14 replaces the old floating head swap pill
    InteractionContext context = InteractionContext::None;
    InteractionDistanceBand distanceBand = InteractionDistanceBand::Close;
    InputKind inputKind = InputKind::Keyboard;
    bool holdingHands = false;
    bool kissing = false;
    float distanceM = 0.f;
    uint8_t page = 0;
    uint8_t pageCount = 1;
    std::string targetTitle;
    std::string subtitleEn;
    std::string subtitleDe;
    std::vector<InteractionSlot> slots;  // <= kInteractionMaxSlotsPerPage (4)

    InteractionAction activeHoldAction = InteractionAction::None;
    float activeHoldProgress = 0.f;

    // 1-tick input suppression hints so GTA VI doesn't punch/throw/open wheel while an S14 key is consumed.
    bool consumeSwap = false;
    bool consumeRevive = false;
    bool consumeGreet = false;
    bool consumeGive = false;
    bool consumePage = false;
    bool consumeCompanion = false;
};

struct InteractionStats {
    bool enabled = true;
    InteractionStyle style = InteractionStyle::Auto;
    InteractionContext activeContext = InteractionContext::None;
    uint8_t activePage = 0;
    InputKind inputKind = InputKind::Keyboard;
    bool nativeFocusActive = false;
    bool nativePromptsActive = false;
    uint8_t nativePromptCount = 0;
    bool vanillaTauntHidden = false;
    bool gxtHookActive = false;
    bool companionHolding = false;
    bool holdingHands = false;

    uint32_t focusHits = 0;
    uint32_t pageSwitches = 0;
    uint32_t actionsTriggered = 0;
    uint32_t greetsSent = 0;
    uint32_t greetsRecv = 0;
    uint32_t acksSent = 0;
    uint32_t acksRecv = 0;
    uint32_t companionHoldsSent = 0;
    uint32_t companionHoldsRecv = 0;
    uint32_t hintsSent = 0;
    uint32_t hintsRecv = 0;
    uint32_t kissesSent = 0;
    uint32_t kissesRecv = 0;
    uint32_t holdHandsSent = 0;
    uint32_t holdHandsRecv = 0;
    uint32_t callOversSent = 0;
    uint32_t callOversRecv = 0;
    uint32_t holdsAborted = 0;
    uint32_t rateLimited = 0;
    uint32_t badPackets = 0;
};

struct InteractionRemoteResult {
    bool valid = false;
    bool playGreetGesture = false;
    uint8_t greetEmoteId = 0;
    uint32_t greetVoiceContext = 0;
    bool playKiss = false;
    bool holdHandsChanged = false;
    bool holdHandsValue = false;
    bool callOverRequested = false;
    bool companionHoldChanged = false;
    bool companionHoldValue = false;
    bool sendAck = false;
    InteractionEvent ackEvent{};
    std::string noticeEn;
    std::string noticeDe;
    int noticeTone = 0;
};

// Sliding-window rate limiter (wrap-safe uint32_t timestamps).
class InteractionRateLimiter {
public:
    void reset();
    bool allow(uint32_t nowMs, uint32_t minGapMs = kInteractionMinTapCooldownMs,
               uint32_t windowMs = kInteractionRateWindowMs, uint8_t maxInWindow = kInteractionMaxPerWindow);

private:
    std::array<uint32_t, 8> stamps_{};
    uint8_t count_ = 0;
    uint32_t lastAtMs_ = 0;
    bool hasLast_ = false;
};

// Pure-core deterministic S14 state machine.
class InteractionContextResolver {
public:
    void configure(const InteractionConfig& cfg);
    const InteractionConfig& config() const { return cfg_; }
    void reset();

    // Advance one tick (dt capped <= 0.1 s); returns triggered action (or None) and updates frame().
    InteractionAction tick(const InteractionInput& in, uint32_t nowMs);

    // Build an outgoing Ev::Interaction (32) packet (rate-limited). Returns false if rate-limited.
    bool makeOutgoing(InteractionOp op, uint8_t flags, uint8_t emoteId, uint32_t param, uint16_t value, uint32_t nowMs,
                      InteractionEvent& out);

    // Handle an incoming Ev::Interaction (32) packet (deduped + bounds-checked).
    bool onRemoteEvent(const InteractionEvent& ev, uint32_t nowMs, InteractionRemoteResult& out);

    void noteBadPacket() { ++stats_.badPackets; }
    void setNativePromptState(bool active, uint8_t count, bool tauntHidden, bool vanillaSuppressed = false,
                              bool gxtHookActive = false, bool nativeMenuReplaced = false) {
        stats_.nativePromptsActive = active;
        stats_.nativePromptCount = count;
        stats_.vanillaTauntHidden = tauntHidden;
        stats_.gxtHookActive = gxtHookActive;
        frame_.vanillaPromptsSuppressed = vanillaSuppressed;
        frame_.nativeMenuReplaced = nativeMenuReplaced;
    }

    const InteractionFrame& frame() const { return frame_; }
    const InteractionStats& stats() const { return stats_; }
    bool companionHolding() const { return companionHolding_; }
    bool holdingHands() const { return holdingHands_; }
    void setHoldingHands(bool on) {
        holdingHands_ = on;
        stats_.holdingHands = on;
    }
    bool kissing(uint32_t nowMs) const {
        return kissUntilMs_ != 0 && static_cast<int32_t>(nowMs - kissUntilMs_) < 0;
    }
    void startKissWindow(uint32_t nowMs, uint32_t durationMs = 2600u) {
        const uint32_t end = nowMs + durationMs;
        kissUntilMs_ = end ? end : 1u;
    }
    // True once when Hold Hands was auto-broken by sprint, weapon, vehicle, downed or distance > 3.8 m.
    bool takeHoldHandsAutoBroken() {
        const bool v = holdHandsAutoBroken_;
        holdHandsAutoBroken_ = false;
        return v;
    }

private:
    struct CandidateAction {
        InteractionAction action = InteractionAction::None;
        int priority = 0;
        bool isHold = false;
        uint32_t holdMs = 0;
        bool enabled = true;
        bool highlight = false;
        std::string labelEn;
        std::string labelDe;
    };

    static InteractionDistanceBand classifyDistance(float distanceM);
    static bool shouldBreakHoldHands(const InteractionInput& in);
    InteractionContext resolveContext(const InteractionInput& in) const;
    std::vector<CandidateAction> buildCandidates(const InteractionInput& in, InteractionContext ctx,
                                                 InteractionDistanceBand band, uint32_t nowMs) const;
    void buildSlotsFromCandidates(const InteractionInput& in, InteractionContext ctx, InteractionDistanceBand band,
                                  const std::vector<CandidateAction>& candidates);
    void abortHold();
    bool isDuplicateSeq(uint32_t seq);

    InteractionConfig cfg_{};
    InteractionFrame frame_{};
    InteractionStats stats_{};
    InteractionRateLimiter tapLimiter_;
    InteractionRateLimiter wireLimiter_;

    InteractionContext prevCtx_ = InteractionContext::None;
    uint8_t page_ = 0;
    uint8_t pageCount_ = 1;
    InteractionAction holdAction_ = InteractionAction::None;
    float holdElapsedS_ = 0.f;
    bool holdCompleted_ = false;
    uint32_t lastTickMs_ = 0;
    bool hasLastTick_ = false;

    uint32_t nextSeq_ = 1;
    bool companionHolding_ = false;
    bool holdingHands_ = false;
    bool holdHandsAutoBroken_ = false;
    uint32_t kissUntilMs_ = 0;
    std::array<uint32_t, 16> seenSeqs_{};
    uint8_t seenCursor_ = 0;
};

}  // namespace luzlink
