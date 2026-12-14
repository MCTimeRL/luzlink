// LuzLink core: S8.6 co-op story/mission dialogues, subtitle sync, phone-call banner state & optional speech replay.
// Pure C++ core — zero game calls, fully tested offline.
// Wire slot: Ev::Dialogue = 29 (reserved in docs/richtlinien.md §2).
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/events.h"

namespace luzlink {

constexpr size_t kMaxDialogueSpeakerBytes = 32;
constexpr size_t kMaxDialogueTextBytes = 160;
constexpr uint16_t kMinSubtitleDurationMs = 1000;
constexpr uint16_t kMaxSubtitleDurationMs = 15000;
constexpr uint16_t kDefaultSubtitleDurationMs = 4500;
constexpr uint8_t kMaxPhoneModeValue = 32;

enum class DialogueOp : uint8_t {
    ConversationStart = 1,
    Line = 2,
    ConversationEnd = 3,
    PhoneCallStart = 4,
    PhoneCallEnd = 5,
};

constexpr uint8_t kDlgFlagScripted = 0x01;
constexpr uint8_t kDlgFlagPhone = 0x02;
constexpr uint8_t kDlgFlagSpeechHint = 0x04;
constexpr uint8_t kDlgFlagManualTest = 0x08;

const char* dialogueOpName(DialogueOp op);

// Wire event payload on Ev::Dialogue = 29.
struct DialogueEvent {
    DialogueOp op = DialogueOp::Line;
    uint32_t seq = 0;
    uint32_t conversationId = 0;
    uint32_t speechContext = 0;
    uint16_t durationMs = kDefaultSubtitleDurationMs;
    uint8_t flags = 0;
    uint8_t phoneMode = 0;
    std::string speaker;  // <= 32 B UTF-8
    std::string text;     // <= 160 B UTF-8 (empty when only voice/context should play without fake subtitle)
    uint32_t voiceHash = 0;
};

std::vector<uint8_t> encodeEvent(const DialogueEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, DialogueEvent& out);

// INI [story] settings for S8.6.
struct DialogueConfig {
    bool enabled = true;
    bool subtitles = true;
    bool phoneCalls = true;
    bool speechReplay = true;
    bool probe = false;
};

struct ActiveSubtitle {
    bool active = false;
    uint32_t seq = 0;
    uint32_t conversationId = 0;
    uint32_t speechContext = 0;
    uint32_t shownAtMs = 0;
    uint16_t durationMs = 0;
    uint8_t flags = 0;
    std::string speaker;
    std::string text;
};

struct PeerPhoneState {
    bool active = false;
    uint8_t phoneMode = 0;
    uint32_t startedAtMs = 0;
    std::string caller;
};

struct SpeechReplayRequest {
    uint32_t seq = 0;
    uint32_t speechContext = 0;
    uint32_t receivedAtMs = 0;
    uint32_t voiceHash = 0;
};

struct DialogueStats {
    bool localConversation = false;
    bool peerConversation = false;
    bool localOnPhone = false;
    bool peerOnPhone = false;
    bool subtitleActive = false;
    uint32_t linesSent = 0;
    uint32_t linesRecv = 0;
    uint32_t callsSent = 0;
    uint32_t callsRecv = 0;
    uint32_t speechReplaysQueued = 0;
    uint32_t dupesBlocked = 0;
    uint32_t rateLimited = 0;
    uint32_t eventsIn = 0;
    uint32_t eventsOut = 0;
};

class DialogueSync {
public:
    static constexpr size_t kDedupRingSize = 32;
    static constexpr uint32_t kRateWindowMs = 5000;
    static constexpr size_t kRateMaxLines = 6;
    static constexpr uint32_t kPeerPhoneStaleMs = 90000;
    static constexpr uint32_t kConvEndDebounceMs = 800;
    static constexpr uint32_t kPhoneEndDebounceMs = 800;

    explicit DialogueSync(bool host = true);

    void reset(bool host, uint32_t now);
    void configure(const DialogueConfig& cfg);
    const DialogueConfig& config() const { return cfg_; }
    bool isHost() const { return host_; }

    // Local 2 Hz audio/phone observer (called from script fiber).
    void observeLocal(bool inConversation, bool scriptedSpeech, uint32_t speechContext, uint8_t phoneMode,
                      const std::string& localSpeaker, uint32_t now,
                      const std::string& resolvedText = {}, uint32_t voiceHash = 0);

    // Explicit subtitle / line push (scripted, phone transcript, or F4 test line).
    bool sendLine(const std::string& speaker, const std::string& text, uint32_t speechContext, uint16_t durationMs,
                  uint8_t flags, uint32_t now, uint32_t voiceHash = 0);

    // Explicit local phone call edge helper (used by tests & plugin if needed).
    void setLocalPhone(bool onPhone, uint8_t phoneMode, const std::string& caller, uint32_t now);

    // Wire event intake & periodic expiry maintenance.
    bool onEvent(const DialogueEvent& ev, uint32_t now);
    void tick(uint32_t now);

    std::vector<DialogueEvent> drainOutgoing();
    std::vector<SpeechReplayRequest> drainSpeechReplays();

    const ActiveSubtitle& activeSubtitle() const { return subtitle_; }
    const PeerPhoneState& peerPhone() const { return peerPhone_; }
    DialogueStats stats() const;

private:
    uint32_t allocSeq();
    bool rememberDedup(uint32_t seq);
    bool allowRate(uint32_t now);
    void queueOutgoing(const DialogueEvent& ev);

    bool host_ = true;
    DialogueConfig cfg_{};
    uint32_t nextSeq_ = 1;
    uint32_t nextConvId_ = 1;

    // Local observation state.
    bool localConv_ = false;
    uint32_t localConvId_ = 0;
    bool localConvClearPending_ = false;
    uint32_t localConvClearSince_ = 0;
    uint32_t lastLocalSpeechCtx_ = 0;
    std::string lastLocalText_;

    bool localPhone_ = false;
    uint8_t localPhoneMode_ = 0;
    bool localPhoneClearPending_ = false;
    uint32_t localPhoneClearSince_ = 0;
    std::string localCaller_;

    // Remote received state.
    bool peerConv_ = false;
    uint32_t peerConvId_ = 0;
    ActiveSubtitle subtitle_{};
    PeerPhoneState peerPhone_{};

    // Dedup & outgoing line rate limiter.
    std::array<uint32_t, kDedupRingSize> dedupRing_{};
    size_t dedupHead_ = 0;
    size_t dedupCount_ = 0;

    std::array<uint32_t, kRateMaxLines> lineTimes_{};
    size_t lineTimeCount_ = 0;

    std::vector<DialogueEvent> outbox_;
    std::vector<SpeechReplayRequest> replays_;
    DialogueStats stats_{};
};

}  // namespace luzlink
