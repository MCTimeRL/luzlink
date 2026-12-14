// LuzLink core: S2.8 Ambient Speech sync (Ev::Speech = 12).
// Pure C++ core — zero game calls, wrap-safe uint32_t math, dedup ring, rate limit & 3D hearing range filter.
#pragma once

#include <array>
#include <cstdint>

#include "luzlink/events.h"

namespace luzlink {

struct SpeechConfig {
    bool enabled = true;            // [ghost] speech=1 (enabled after 0x2AAA9E0 speechParamHash/allowRepeat fix)
    float maxRangeM = 35.f;         // Ignore ambient speech beyond 35 m
    uint32_t minSendGapMs = 1200;   // Avoid spamming ambient speech
    uint32_t repeatCooldownMs = 4000;
    uint32_t minRecvGapMs = 800;
};

struct SpeechStats {
    uint32_t sent = 0;
    uint32_t recv = 0;
    uint32_t played = 0;
    uint32_t silent = 0;
    uint32_t dupesBlocked = 0;
    uint32_t rangeFiltered = 0;
    uint32_t rateLimited = 0;
    uint32_t lastSentContext = 0;
    uint32_t lastRecvContext = 0;
};

class SpeechSync {
public:
    static constexpr size_t kDedupRingSize = 16;

    void reset();
    void configure(const SpeechConfig& cfg) { cfg_ = cfg; }
    const SpeechConfig& config() const { return cfg_; }

    // Observes local ped's speech context hash (+ optional ambient voice hash).
    // First observation establishes baseline without sending pre-session speech.
    bool observeLocal(uint32_t contextHash, uint32_t now, SpeechEvent& outEvent, uint32_t voiceHash = 0);

    // Explicit F4 test speech trigger (bypasses baseline check, still honours enabled).
    bool makeTestEvent(uint32_t contextHash, uint32_t now, SpeechEvent& outEvent, uint32_t voiceHash = 0);

    // Validates incoming Ev::Speech (dedup, 3D hearing distance, flood limit).
    // Returns true if plugin should invoke game::speak(puppet, ev.context).
    bool onRemote(const SpeechEvent& ev, float distanceM, uint32_t now);

    // Called by plugin with boolean return value of PLAY_PED_AMBIENT_SPEECH_NATIVE.
    void noteReplayResult(bool played);

    const SpeechStats& stats() const { return stats_; }

private:
    static int32_t timeDiff(uint32_t now, uint32_t then) { return static_cast<int32_t>(now - then); }
    bool rememberDedup(uint32_t key);

    SpeechConfig cfg_{};
    SpeechStats stats_{};
    bool baselineCaptured_ = false;
    uint32_t lastObserved_ = 0;
    uint32_t lastSentAt_ = 0;
    uint32_t lastSentCtx_ = 0;
    uint32_t lastRecvAt_ = 0;
    std::array<uint32_t, kDedupRingSize> dedupRing_{};
    size_t dedupPos_ = 0;
};

}  // namespace luzlink
