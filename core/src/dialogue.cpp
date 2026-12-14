#include "luzlink/dialogue.h"

#include <algorithm>
#include <cstdio>

#include "luzlink/interp.h"

namespace luzlink {
namespace {

std::string trimUtf8(const std::string& s, size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    size_t n = maxBytes;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0u) == 0x80u) --n;
    return s.substr(0, n);
}

void writeBounded(Writer& w, const std::string& s, size_t maxBytes) {
    const std::string t = trimUtf8(s, maxBytes);
    w.u8(static_cast<uint8_t>(t.size()));
    for (char c : t) w.u8(static_cast<uint8_t>(c));
}

bool readBounded(Reader& r, std::string& out, size_t maxBytes) {
    const uint8_t n = r.u8();
    if (!r.ok() || n > maxBytes) return false;
    out.resize(n);
    for (size_t i = 0; i < n; ++i) out[i] = static_cast<char>(r.u8());
    return r.ok();
}

uint16_t clampDuration(uint16_t ms) {
    if (ms == 0) return kDefaultSubtitleDurationMs;
    return std::clamp(ms, kMinSubtitleDurationMs, kMaxSubtitleDurationMs);
}

}  // namespace

const char* dialogueOpName(DialogueOp op) {
    switch (op) {
    case DialogueOp::ConversationStart: return "ConversationStart";
    case DialogueOp::Line: return "Line";
    case DialogueOp::ConversationEnd: return "ConversationEnd";
    case DialogueOp::PhoneCallStart: return "PhoneCallStart";
    case DialogueOp::PhoneCallEnd: return "PhoneCallEnd";
    default: return "?";
    }
}

// ---- Wire Codecs (Ev::Dialogue = 29) ---------------------------------------------------------------------------

std::vector<uint8_t> encodeEvent(const DialogueEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Dialogue));
    w.u8(static_cast<uint8_t>(e.op));
    w.u32(e.seq);

    switch (e.op) {
    case DialogueOp::ConversationStart:
        w.u32(e.conversationId);
        w.u8(e.flags);
        writeBounded(w, e.speaker, kMaxDialogueSpeakerBytes);
        break;
    case DialogueOp::Line:
        w.u32(e.conversationId);
        w.u32(e.speechContext);
        w.u16(clampDuration(e.durationMs));
        w.u8(e.flags);
        writeBounded(w, e.speaker, kMaxDialogueSpeakerBytes);
        writeBounded(w, e.text, kMaxDialogueTextBytes);
        if (e.voiceHash != 0) w.u32(e.voiceHash);
        break;
    case DialogueOp::ConversationEnd:
        w.u32(e.conversationId);
        break;
    case DialogueOp::PhoneCallStart:
        w.u8(std::min<uint8_t>(e.phoneMode, kMaxPhoneModeValue));
        w.u8(e.flags);
        writeBounded(w, e.speaker, kMaxDialogueSpeakerBytes);
        break;
    case DialogueOp::PhoneCallEnd:
        w.u8(e.flags);
        break;
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, DialogueEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Dialogue)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    const uint32_t seq = r.u32();
    if (!r.ok() || seq == 0 || opRaw < static_cast<uint8_t>(DialogueOp::ConversationStart) ||
        opRaw > static_cast<uint8_t>(DialogueOp::PhoneCallEnd))
        return false;

    DialogueEvent e{};
    e.op = static_cast<DialogueOp>(opRaw);
    e.seq = seq;

    switch (e.op) {
    case DialogueOp::ConversationStart:
        e.conversationId = r.u32();
        e.flags = r.u8();
        if (!readBounded(r, e.speaker, kMaxDialogueSpeakerBytes)) return false;
        if (!r.ok() || !r.atEnd() || e.conversationId == 0) return false;
        break;
    case DialogueOp::Line:
        e.conversationId = r.u32();
        e.speechContext = r.u32();
        e.durationMs = r.u16();
        e.flags = r.u8();
        if (!readBounded(r, e.speaker, kMaxDialogueSpeakerBytes)) return false;
        if (!readBounded(r, e.text, kMaxDialogueTextBytes)) return false;
        if (r.ok() && !r.atEnd()) e.voiceHash = r.u32();
        if (!r.ok() || !r.atEnd()) return false;
        if (e.durationMs < kMinSubtitleDurationMs || e.durationMs > kMaxSubtitleDurationMs) return false;
        if (e.text.empty() && e.speechContext == 0) return false;
        break;
    case DialogueOp::ConversationEnd:
        e.conversationId = r.u32();
        if (!r.ok() || !r.atEnd() || e.conversationId == 0) return false;
        break;
    case DialogueOp::PhoneCallStart:
        e.phoneMode = r.u8();
        e.flags = r.u8();
        if (!readBounded(r, e.speaker, kMaxDialogueSpeakerBytes)) return false;
        if (!r.ok() || !r.atEnd() || e.phoneMode > kMaxPhoneModeValue) return false;
        break;
    case DialogueOp::PhoneCallEnd:
        e.flags = r.u8();
        if (!r.ok() || !r.atEnd()) return false;
        break;
    }

    out = std::move(e);
    return true;
}

// ---- DialogueSync State Machine --------------------------------------------------------------------------------

DialogueSync::DialogueSync(bool host) : host_(host) {}

void DialogueSync::reset(bool host, uint32_t /*now*/) {
    host_ = host;
    nextSeq_ = 1;
    nextConvId_ = 1;
    localConv_ = false;
    localConvId_ = 0;
    localConvClearPending_ = false;
    localConvClearSince_ = 0;
    lastLocalSpeechCtx_ = 0;
    lastLocalText_.clear();
    localPhone_ = false;
    localPhoneMode_ = 0;
    localPhoneClearPending_ = false;
    localPhoneClearSince_ = 0;
    localCaller_.clear();
    peerConv_ = false;
    peerConvId_ = 0;
    subtitle_ = {};
    peerPhone_ = {};
    dedupRing_.fill(0);
    dedupHead_ = 0;
    dedupCount_ = 0;
    lineTimes_.fill(0);
    lineTimeCount_ = 0;
    outbox_.clear();
    replays_.clear();
    stats_ = {};
}

void DialogueSync::configure(const DialogueConfig& cfg) {
    cfg_ = cfg;
    if (!cfg_.enabled || !cfg_.subtitles) subtitle_ = {};
    if (!cfg_.enabled || !cfg_.phoneCalls) peerPhone_ = {};
}

uint32_t DialogueSync::allocSeq() {
    uint32_t s = nextSeq_++;
    if (s == 0) s = nextSeq_++;
    return s;
}

bool DialogueSync::rememberDedup(uint32_t seq) {
    if (seq == 0) return false;
    for (size_t i = 0; i < dedupCount_; ++i) {
        if (dedupRing_[i] == seq) {
            stats_.dupesBlocked++;
            return false;
        }
    }
    dedupRing_[dedupHead_] = seq;
    dedupHead_ = (dedupHead_ + 1) % kDedupRingSize;
    if (dedupCount_ < kDedupRingSize) dedupCount_++;
    return true;
}

bool DialogueSync::allowRate(uint32_t now) {
    // Prune timestamps older than kRateWindowMs using wraparound-safe timeDiff.
    size_t kept = 0;
    for (size_t i = 0; i < lineTimeCount_; ++i) {
        const int32_t age = timeDiff(now, lineTimes_[i]);
        if (age >= 0 && age < static_cast<int32_t>(kRateWindowMs)) {
            lineTimes_[kept++] = lineTimes_[i];
        }
    }
    lineTimeCount_ = kept;
    if (lineTimeCount_ >= kRateMaxLines) {
        stats_.rateLimited++;
        return false;
    }
    lineTimes_[lineTimeCount_++] = now;
    return true;
}

void DialogueSync::queueOutgoing(const DialogueEvent& ev) {
    outbox_.push_back(ev);
    stats_.eventsOut++;
}

void DialogueSync::setLocalPhone(bool onPhone, uint8_t phoneMode, const std::string& caller, uint32_t now) {
    if (!cfg_.enabled || !cfg_.phoneCalls) return;
    if (onPhone) {
        localPhoneClearPending_ = false;
        if (!localPhone_) {
            localPhone_ = true;
            localPhoneMode_ = std::min<uint8_t>(phoneMode, kMaxPhoneModeValue);
            localCaller_ = trimUtf8(caller, kMaxDialogueSpeakerBytes);
            DialogueEvent ev{};
            ev.op = DialogueOp::PhoneCallStart;
            ev.seq = allocSeq();
            ev.phoneMode = localPhoneMode_;
            ev.flags = kDlgFlagPhone;
            ev.speaker = localCaller_;
            queueOutgoing(ev);
            stats_.callsSent++;
        }
    } else if (localPhone_) {
        if (!localPhoneClearPending_) {
            localPhoneClearPending_ = true;
            localPhoneClearSince_ = now;
        } else if (timeDiff(now, localPhoneClearSince_) >= static_cast<int32_t>(kPhoneEndDebounceMs)) {
            localPhone_ = false;
            localPhoneMode_ = 0;
            localPhoneClearPending_ = false;
            localCaller_.clear();
            DialogueEvent ev{};
            ev.op = DialogueOp::PhoneCallEnd;
            ev.seq = allocSeq();
            ev.flags = kDlgFlagPhone;
            queueOutgoing(ev);
        }
    }
}

void DialogueSync::observeLocal(bool inConversation, bool scriptedSpeech, uint32_t speechContext, uint8_t phoneMode,
                                const std::string& localSpeaker, uint32_t now, const std::string& resolvedText,
                                uint32_t voiceHash) {
    if (!cfg_.enabled) return;

    // 1. Phone call state transitions (mode > 0 indicates active mobile phone UI/call in GTA VI).
    if (cfg_.phoneCalls) {
        const bool onPhone = phoneMode > 0;
        setLocalPhone(onPhone, phoneMode, localSpeaker.empty() ? "Partner" : localSpeaker, now);
    }

    // 2. Scripted / mission conversation start & end with debounce.
    const bool convActive = inConversation || scriptedSpeech;
    if (convActive) {
        localConvClearPending_ = false;
        if (!localConv_) {
            localConv_ = true;
            uint32_t cid = nextConvId_++;
            if (cid == 0) cid = nextConvId_++;
            localConvId_ = cid;
            DialogueEvent ev{};
            ev.op = DialogueOp::ConversationStart;
            ev.seq = allocSeq();
            ev.conversationId = localConvId_;
            ev.flags = static_cast<uint8_t>((scriptedSpeech ? kDlgFlagScripted : 0u) |
                                            (localPhone_ ? kDlgFlagPhone : 0u));
            ev.speaker = trimUtf8(localSpeaker.empty() ? "Partner" : localSpeaker, kMaxDialogueSpeakerBytes);
            queueOutgoing(ev);
        }
    } else if (localConv_) {
        if (!localConvClearPending_) {
            localConvClearPending_ = true;
            localConvClearSince_ = now;
        } else if (timeDiff(now, localConvClearSince_) >= static_cast<int32_t>(kConvEndDebounceMs)) {
            localConv_ = false;
            localConvClearPending_ = false;
            DialogueEvent ev{};
            ev.op = DialogueOp::ConversationEnd;
            ev.seq = allocSeq();
            ev.conversationId = localConvId_;
            localConvId_ = 0;
            lastLocalSpeechCtx_ = 0;
            lastLocalText_.clear();
            queueOutgoing(ev);
        }
    } else if (!localPhone_) {
        lastLocalText_.clear();
    }

    // 3. New spoken context hash or captured localized text during active conversation / phone call.
    const bool hasNewCtx = speechContext != 0 && speechContext != lastLocalSpeechCtx_;
    const bool hasNewText = !resolvedText.empty() && resolvedText != lastLocalText_;
    if ((convActive || localPhone_) && (hasNewCtx || hasNewText)) {
        if (speechContext != 0) lastLocalSpeechCtx_ = speechContext;
        if (!resolvedText.empty()) lastLocalText_ = resolvedText;
        const uint32_t replayCtx = hasNewCtx ? speechContext : (hasNewText && lastLocalSpeechCtx_ == 0 ? speechContext : 0);
        const uint8_t flags = static_cast<uint8_t>((scriptedSpeech ? kDlgFlagScripted : 0u) |
                                                   (localPhone_ ? kDlgFlagPhone : 0u) |
                                                   (replayCtx != 0 ? kDlgFlagSpeechHint : 0u));
        sendLine(localSpeaker.empty() ? "Partner" : localSpeaker, resolvedText, replayCtx,
                 kDefaultSubtitleDurationMs, flags, now, voiceHash);
    }
}

bool DialogueSync::sendLine(const std::string& speaker, const std::string& text, uint32_t speechContext,
                            uint16_t durationMs, uint8_t flags, uint32_t now, uint32_t voiceHash) {
    if (!cfg_.enabled) return false;
    if (text.empty() && speechContext == 0) return false;
    if (!allowRate(now)) return false;

    DialogueEvent ev{};
    ev.op = DialogueOp::Line;
    ev.seq = allocSeq();
    ev.conversationId = localConvId_;
    ev.speechContext = speechContext;
    ev.durationMs = clampDuration(durationMs);
    ev.flags = static_cast<uint8_t>(flags | (speechContext != 0 ? kDlgFlagSpeechHint : 0u));
    ev.speaker = trimUtf8(speaker.empty() ? "Partner" : speaker, kMaxDialogueSpeakerBytes);
    ev.text = trimUtf8(text, kMaxDialogueTextBytes);
    ev.voiceHash = voiceHash;
    queueOutgoing(ev);
    stats_.linesSent++;
    return true;
}

bool DialogueSync::onEvent(const DialogueEvent& ev, uint32_t now) {
    stats_.eventsIn++;
    if (!cfg_.enabled) return false;
    if (!rememberDedup(ev.seq)) return false;

    switch (ev.op) {
    case DialogueOp::ConversationStart:
        peerConv_ = true;
        peerConvId_ = ev.conversationId;
        return true;

    case DialogueOp::Line:
        stats_.linesRecv++;
        if (cfg_.subtitles) {
            subtitle_.active = true;
            subtitle_.seq = ev.seq;
            subtitle_.conversationId = ev.conversationId;
            subtitle_.speechContext = ev.speechContext;
            subtitle_.shownAtMs = now;
            subtitle_.durationMs = clampDuration(ev.durationMs);
            subtitle_.flags = ev.flags;
            subtitle_.speaker = ev.speaker.empty() ? "Partner" : ev.speaker;
            subtitle_.text = ev.text;  // Never invent raw hex fallback banners when only voice context arrived
        }
        if (cfg_.speechReplay && ev.speechContext != 0) {
            replays_.push_back({ev.seq, ev.speechContext, now, ev.voiceHash});
            stats_.speechReplaysQueued++;
        }
        return true;

    case DialogueOp::ConversationEnd:
        if (peerConvId_ == 0 || ev.conversationId == peerConvId_) {
            peerConv_ = false;
            peerConvId_ = 0;
        }
        return true;

    case DialogueOp::PhoneCallStart:
        if (!cfg_.phoneCalls) return false;
        peerPhone_.active = true;
        peerPhone_.phoneMode = ev.phoneMode;
        peerPhone_.startedAtMs = now;
        peerPhone_.caller = ev.speaker.empty() ? "Partner" : ev.speaker;
        stats_.callsRecv++;
        return true;

    case DialogueOp::PhoneCallEnd:
        peerPhone_ = {};
        return true;
    }
    return false;
}

void DialogueSync::tick(uint32_t now) {
    if (subtitle_.active) {
        const int32_t elapsed = timeDiff(now, subtitle_.shownAtMs);
        if (elapsed >= static_cast<int32_t>(subtitle_.durationMs)) {
            subtitle_ = {};
        }
    }
    if (peerPhone_.active) {
        const int32_t elapsed = timeDiff(now, peerPhone_.startedAtMs);
        if (elapsed >= static_cast<int32_t>(kPeerPhoneStaleMs)) {
            peerPhone_ = {};
        }
    }
}

std::vector<DialogueEvent> DialogueSync::drainOutgoing() {
    std::vector<DialogueEvent> out;
    out.swap(outbox_);
    return out;
}

std::vector<SpeechReplayRequest> DialogueSync::drainSpeechReplays() {
    std::vector<SpeechReplayRequest> out;
    out.swap(replays_);
    return out;
}

DialogueStats DialogueSync::stats() const {
    DialogueStats s = stats_;
    s.localConversation = localConv_;
    s.peerConversation = peerConv_;
    s.localOnPhone = localPhone_;
    s.peerOnPhone = peerPhone_.active;
    s.subtitleActive = subtitle_.active;
    return s;
}

}  // namespace luzlink
