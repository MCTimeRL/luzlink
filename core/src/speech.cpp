#include "luzlink/speech.h"

namespace luzlink {

void SpeechSync::reset() {
    stats_ = {};
    baselineCaptured_ = false;
    lastObserved_ = 0;
    lastSentAt_ = 0;
    lastSentCtx_ = 0;
    lastRecvAt_ = 0;
    dedupRing_.fill(0);
    dedupPos_ = 0;
}

bool SpeechSync::rememberDedup(uint32_t key) {
    if (key == 0) key = 1;
    for (uint32_t existing : dedupRing_) {
        if (existing == key) {
            stats_.dupesBlocked++;
            return false;
        }
    }
    dedupRing_[dedupPos_] = key;
    dedupPos_ = (dedupPos_ + 1u) % kDedupRingSize;
    return true;
}

bool SpeechSync::observeLocal(uint32_t contextHash, uint32_t now, SpeechEvent& outEvent, uint32_t voiceHash) {
    if (!cfg_.enabled) return false;
    if (!baselineCaptured_) {
        baselineCaptured_ = true;
        lastObserved_ = contextHash;
        return false;
    }
    if (contextHash == 0 || contextHash == lastObserved_) return false;
    lastObserved_ = contextHash;

    if (lastSentAt_ && timeDiff(now, lastSentAt_) < static_cast<int32_t>(cfg_.minSendGapMs)) {
        stats_.rateLimited++;
        return false;
    }
    if (contextHash == lastSentCtx_ && lastSentAt_ &&
        timeDiff(now, lastSentAt_) < static_cast<int32_t>(cfg_.repeatCooldownMs)) {
        stats_.dupesBlocked++;
        return false;
    }

    lastSentAt_ = now ? now : 1u;
    lastSentCtx_ = contextHash;
    stats_.sent++;
    stats_.lastSentContext = contextHash;
    outEvent = SpeechEvent{contextHash, now, voiceHash};
    return true;
}

bool SpeechSync::makeTestEvent(uint32_t contextHash, uint32_t now, SpeechEvent& outEvent, uint32_t voiceHash) {
    if (!cfg_.enabled || contextHash == 0) return false;
    lastSentAt_ = now ? now : 1u;
    lastSentCtx_ = contextHash;
    stats_.sent++;
    stats_.lastSentContext = contextHash;
    outEvent = SpeechEvent{contextHash, now, voiceHash};
    return true;
}

bool SpeechSync::onRemote(const SpeechEvent& ev, float distanceM, uint32_t now) {
    if (!cfg_.enabled || ev.context == 0) return false;
    if (distanceM >= 0.f && distanceM > cfg_.maxRangeM) {
        stats_.rangeFiltered++;
        return false;
    }
    const uint32_t dedupKey = ev.context ^ ((ev.timeMs >> 8) * 2654435761u);
    if (!rememberDedup(dedupKey)) return false;

    if (lastRecvAt_ && timeDiff(now, lastRecvAt_) < static_cast<int32_t>(cfg_.minRecvGapMs)) {
        stats_.rateLimited++;
        return false;
    }

    lastRecvAt_ = now ? now : 1u;
    stats_.recv++;
    stats_.lastRecvContext = ev.context;
    return true;
}

void SpeechSync::noteReplayResult(bool played) {
    if (played) stats_.played++;
    else stats_.silent++;
}

}  // namespace luzlink
