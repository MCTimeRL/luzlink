#include "luzlink/appearance.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace luzlink {

namespace {

float sanitizeSurfaceFloat(float v) {
    if (!std::isfinite(v) || v <= 0.f) return 0.f;
    if (v > kSurfaceMax) v = kSurfaceMax;
    const uint32_t q = static_cast<uint32_t>(std::lround(v / kSurfaceStep));
    return std::min<float>(kSurfaceMax, static_cast<float>(q) * kSurfaceStep);
}

uint16_t quantiseSurface(float v) {
    const float c = sanitizeSurfaceFloat(v);
    const long q = std::lround(c / kSurfaceStep);
    return static_cast<uint16_t>(std::clamp<long>(q, 0, 65535));
}

float dequantiseSurface(uint16_t q) {
    return static_cast<float>(q) * kSurfaceStep;
}

bool surfaceChannelDiffers(float a, float b, float delta) {
    const bool aZero = a <= 0.005f;
    const bool bZero = b <= 0.005f;
    if (aZero != bZero) return true;
    const float hi = std::max(a, b);
    const float eff = hi > 1.5f ? std::max(delta * 100.f, 1.f) : delta;
    return std::fabs(a - b) >= eff;
}

bool sameKitList(const std::vector<OutfitKit>& a, const std::vector<OutfitKit>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].kit != b[i].kit || a[i].variant != b[i].variant) return false;
    }
    return true;
}

void fnvMix32(uint32_t& h, uint32_t v) {
    for (int i = 0; i < 4; ++i) {
        h ^= static_cast<uint8_t>((v >> (i * 8)) & 0xFFu);
        h *= 16777619u;
    }
}

bool hasActiveSurfaceValue(const SurfaceState& s) {
    if ((s.flags & kSurfaceHasDirt) && s.dirt > 0.005f) return true;
    if ((s.flags & kSurfaceHasWetness) && std::max(s.wetness, s.wetnessAmount) > 0.005f) return true;
    if ((s.flags & kSurfaceHasSweat) && s.sweat > 0.005f) return true;
    if ((s.flags & kSurfaceHasBlood) && s.blood > 0.005f) return true;
    return false;
}

}  // namespace

void sanitizeAppearance(AppearanceState& s) {
    // Strip zero-hash kits, sort canonically, deduplicate by (kit, variant), and cap at kMaxOutfitKits.
    std::vector<OutfitKit> clean;
    clean.reserve(std::min(s.kits.size(), kMaxOutfitKits));
    for (const OutfitKit& k : s.kits) {
        if (k.kit != 0) clean.push_back(k);
    }
    std::sort(clean.begin(), clean.end());
    std::vector<OutfitKit> dedup;
    dedup.reserve(std::min(clean.size(), kMaxOutfitKits));
    for (const OutfitKit& k : clean) {
        if (!dedup.empty() && dedup.back().kit == k.kit && dedup.back().variant == k.variant) continue;
        dedup.push_back(k);
        if (dedup.size() >= kMaxOutfitKits) break;
    }
    s.kits = std::move(dedup);

    // Clamp & quantise surface fields.
    s.surface.dirt = sanitizeSurfaceFloat(s.surface.dirt);
    s.surface.wetness = sanitizeSurfaceFloat(s.surface.wetness);
    s.surface.wetnessAmount = sanitizeSurfaceFloat(s.surface.wetnessAmount);
    s.surface.sweat = sanitizeSurfaceFloat(s.surface.sweat);
    s.surface.blood = sanitizeSurfaceFloat(s.surface.blood);
    if (s.surface.cleanliness > 3) {
        s.surface.cleanliness = kCleanlinessUnknown;
        s.surface.flags = static_cast<uint8_t>(s.surface.flags & ~kSurfaceHasCleanliness);
    } else if (s.surface.flags & kSurfaceHasCleanliness) {
        // valid 0..3
    } else {
        s.surface.cleanliness = kCleanlinessUnknown;
    }
    constexpr uint8_t kValidSurfaceFlags =
        kSurfaceHasDirt | kSurfaceHasWetness | kSurfaceHasSweat | kSurfaceHasBlood | kSurfaceHasCleanliness;
    s.surface.flags = static_cast<uint8_t>(s.surface.flags & kValidSurfaceFlags);

    // Normalise top-level presence bits while preserving kAppearFull.
    uint8_t f = static_cast<uint8_t>(s.flags & kAppearFull);
    if (s.outfitHash || s.appearanceHash || s.perscharOutfitHash) f |= kAppearHasOutfit;
    if (!s.kits.empty()) f |= kAppearHasKits;
    if (s.surface.flags != 0) f |= kAppearHasSurface;
    s.flags = f;
}

uint32_t appearanceDigest(const AppearanceState& s) {
    uint32_t h = 2166136261u;
    fnvMix32(h, static_cast<uint32_t>(s.model & 0xFFFFFFFFull));
    fnvMix32(h, static_cast<uint32_t>(s.model >> 32));
    fnvMix32(h, s.outfitHash);
    fnvMix32(h, s.appearanceHash);
    fnvMix32(h, static_cast<uint32_t>(s.kits.size()));
    for (const OutfitKit& k : s.kits) {
        fnvMix32(h, k.kit);
        fnvMix32(h, k.variant);
    }
    return h;
}

bool sameOutfitAndKits(const AppearanceState& a, const AppearanceState& b) {
    return a.model == b.model && a.outfitHash == b.outfitHash && a.appearanceHash == b.appearanceHash &&
           a.perscharOutfitHash == b.perscharOutfitHash && sameKitList(a.kits, b.kits);
}

bool surfaceDiffers(const SurfaceState& a, const SurfaceState& b, float delta) {
    if (a.flags != b.flags) return true;
    const float d = std::max(0.005f, delta);
    if ((a.flags & kSurfaceHasDirt) && surfaceChannelDiffers(a.dirt, b.dirt, d)) return true;
    if ((a.flags & kSurfaceHasWetness) &&
        (surfaceChannelDiffers(a.wetness, b.wetness, d) || surfaceChannelDiffers(a.wetnessAmount, b.wetnessAmount, d)))
        return true;
    if ((a.flags & kSurfaceHasSweat) && surfaceChannelDiffers(a.sweat, b.sweat, d)) return true;
    if ((a.flags & kSurfaceHasBlood) && surfaceChannelDiffers(a.blood, b.blood, d)) return true;
    if ((a.flags & kSurfaceHasCleanliness) && a.cleanliness != b.cleanliness) return true;
    return false;
}

std::vector<uint8_t> encodeAppearancePacket(const AppearanceState& in, bool reliable) {
    AppearanceState s = in;
    sanitizeAppearance(s);
    Writer w;
    if (reliable) {
        w.u8(static_cast<uint8_t>(Msg::Event));
        w.u8(static_cast<uint8_t>(Ev::Appearance));
    } else {
        w.u8(static_cast<uint8_t>(Msg::Appearance));
    }
    w.u8(kAppearanceWireVersion);
    w.u8(s.flags);
    w.u32(s.timeMs);
    w.u32(s.revision);
    w.u64(s.model);
    w.u32(s.outfitHash);
    w.u32(s.appearanceHash);
    w.u32(s.perscharOutfitHash);
    w.u8(s.surface.flags);
    w.u8(s.surface.cleanliness);
    w.u16(quantiseSurface(s.surface.dirt));
    w.u16(quantiseSurface(s.surface.wetness));
    w.u16(quantiseSurface(s.surface.wetnessAmount));
    w.u16(quantiseSurface(s.surface.sweat));
    w.u16(quantiseSurface(s.surface.blood));
    w.u16(static_cast<uint16_t>(s.kits.size()));
    for (const OutfitKit& k : s.kits) {
        w.u32(k.kit);
        w.u32(k.variant);
        w.u32(k.flags);
        w.u32(k.extra);
    }
    return w.bytes();
}

bool decodeAppearancePacket(const std::vector<uint8_t>& bytes, AppearanceState& out, bool reliable) {
    size_t offset = 0;
    if (reliable) {
        if (bytes.size() < 2 || bytes[0] != static_cast<uint8_t>(Msg::Event) ||
            bytes[1] != static_cast<uint8_t>(Ev::Appearance))
            return false;
        offset = 2;
    } else {
        if (bytes.empty() || bytes[0] != static_cast<uint8_t>(Msg::Appearance)) return false;
        offset = 1;
    }
    Reader r(bytes.data() + offset, bytes.size() - offset);
    const uint8_t ver = r.u8();
    if (!r.ok() || ver != kAppearanceWireVersion) return false;

    AppearanceState s;
    s.flags = r.u8();
    s.timeMs = r.u32();
    s.revision = r.u32();
    s.model = r.u64();
    s.outfitHash = r.u32();
    s.appearanceHash = r.u32();
    s.perscharOutfitHash = r.u32();
    s.surface.flags = r.u8();
    s.surface.cleanliness = r.u8();
    s.surface.dirt = dequantiseSurface(r.u16());
    s.surface.wetness = dequantiseSurface(r.u16());
    s.surface.wetnessAmount = dequantiseSurface(r.u16());
    s.surface.sweat = dequantiseSurface(r.u16());
    s.surface.blood = dequantiseSurface(r.u16());
    const uint16_t kitCount = r.u16();
    if (!r.ok() || kitCount > kMaxOutfitKits) return false;
    if (s.surface.cleanliness > 3 && s.surface.cleanliness != kCleanlinessUnknown) return false;
    if (r.left() != static_cast<size_t>(kitCount) * 16u) return false;

    s.kits.reserve(kitCount);
    for (uint16_t i = 0; i < kitCount; ++i) {
        OutfitKit k;
        k.kit = r.u32();
        k.variant = r.u32();
        k.flags = r.u32();
        k.extra = r.u32();
        if (!r.ok()) return false;
        s.kits.push_back(k);
    }
    if (!r.ok() || !r.atEnd()) return false;
    sanitizeAppearance(s);
    out = std::move(s);
    return true;
}

// ---- AppearanceSender -------------------------------------------------------------------------------------------

const char* appearanceTriggerName(AppearanceTrigger t) {
    switch (t) {
    case AppearanceTrigger::None: return "none";
    case AppearanceTrigger::Forced: return "forced";
    case AppearanceTrigger::Model: return "model";
    case AppearanceTrigger::Outfit: return "outfit";
    case AppearanceTrigger::Kits: return "kits";
    case AppearanceTrigger::Surface: return "surface";
    default: return "?";
    }
}

void AppearanceSender::reset() {
    last_ = AppearanceState{};
    hasSent_ = false;
    force_ = true;
    revision_ = 0;
    lastSendMs_ = 0;
    lastOutfitSendMs_ = 0;
    sends_ = 0;
}

AppearanceTrigger AppearanceSender::poll(AppearanceState& current, uint32_t nowMs, const AppearanceConfig& cfg) {
    if (!cfg.enabled) return AppearanceTrigger::None;
    if (!cfg.syncSurface) current.surface = SurfaceState{};
    sanitizeAppearance(current);

    AppearanceTrigger trig = AppearanceTrigger::None;
    if (!hasSent_ || force_) {
        trig = AppearanceTrigger::Forced;
    } else if (current.model != last_.model) {
        trig = AppearanceTrigger::Model;
    } else if (current.outfitHash != last_.outfitHash || current.appearanceHash != last_.appearanceHash ||
               current.perscharOutfitHash != last_.perscharOutfitHash) {
        if (timeDiff(nowMs, lastOutfitSendMs_) < static_cast<int32_t>(cfg.outfitMinIntervalMs))
            return AppearanceTrigger::None;
        trig = AppearanceTrigger::Outfit;
    } else if (!sameKitList(current.kits, last_.kits)) {
        if (timeDiff(nowMs, lastOutfitSendMs_) < static_cast<int32_t>(cfg.outfitMinIntervalMs))
            return AppearanceTrigger::None;
        trig = AppearanceTrigger::Kits;
    } else if (cfg.syncSurface && surfaceDiffers(current.surface, last_.surface, cfg.surfaceDelta)) {
        if (timeDiff(nowMs, lastSendMs_) < static_cast<int32_t>(cfg.surfaceMinIntervalMs))
            return AppearanceTrigger::None;
        trig = AppearanceTrigger::Surface;
    }

    if (trig == AppearanceTrigger::None) return AppearanceTrigger::None;

    if (trig == AppearanceTrigger::Forced || trig == AppearanceTrigger::Model || trig == AppearanceTrigger::Outfit ||
        trig == AppearanceTrigger::Kits) {
        current.flags |= kAppearFull;
        lastOutfitSendMs_ = nowMs;
    }
    ++revision_;
    if (revision_ == 0) revision_ = 1;
    current.revision = revision_;
    current.timeMs = nowMs;
    last_ = current;
    hasSent_ = true;
    force_ = false;
    lastSendMs_ = nowMs;
    ++sends_;
    return trig;
}

// ---- AppearanceTrack --------------------------------------------------------------------------------------------

void AppearanceTrack::clear() {
    pending_.clear();
    current_ = AppearanceState{};
    hasCurrent_ = false;
    received_ = 0;
}

void AppearanceTrack::pushImmediate(const AppearanceState& s) {
    AppearanceState clean = s;
    sanitizeAppearance(clean);
    current_ = std::move(clean);
    hasCurrent_ = true;
    ++received_;
}

void AppearanceTrack::pushTimed(const AppearanceState& s) {
    AppearanceState clean = s;
    sanitizeAppearance(clean);
    if (pending_.size() >= 64) pending_.erase(pending_.begin());
    pending_.push_back(std::move(clean));
    ++received_;
}

const AppearanceState* AppearanceTrack::sample(uint32_t playoutMs, bool timed) {
    if (timed && !pending_.empty()) {
        std::sort(pending_.begin(), pending_.end(),
                  [](const AppearanceState& a, const AppearanceState& b) { return timeDiff(a.timeMs, b.timeMs) < 0; });
        size_t n = 0;
        while (n < pending_.size() && timeDiff(pending_[n].timeMs, playoutMs) <= 0) ++n;
        if (n > 0) {
            current_ = pending_[n - 1];
            hasCurrent_ = true;
            pending_.erase(pending_.begin(), pending_.begin() + static_cast<ptrdiff_t>(n));
        }
    }
    return hasCurrent_ ? &current_ : nullptr;
}

// ---- AppearanceApplier ------------------------------------------------------------------------------------------

void AppearanceApplier::reset() {
    invalidatePed();
    outfitsApplied_ = 0;
    outfitsFailed_ = 0;
    surfacesApplied_ = 0;
    lastOutfitOk_ = false;
}

void AppearanceApplier::invalidatePed() {
    pedA_ = pedB_ = pedModel_ = 0;
    hasPed_ = false;
    applied_ = AppearanceState{};
    hasAppliedOutfit_ = false;
    hasAppliedSurface_ = false;
    lastOutfitAttemptMs_ = 0;
    lastSurfaceApplyMs_ = 0;
    failedDigest_ = 0;
    hasFailed_ = false;
    retries_ = 0;
}

AppearancePlan AppearanceApplier::plan(uint64_t pedA, uint64_t pedB, uint64_t pedModel, const AppearanceState& target,
                                       bool hasTarget, uint32_t nowMs, const AppearanceConfig& cfg) {
    AppearancePlan p;
    if (!cfg.enabled || !hasTarget || (pedA == 0 && pedB == 0)) return p;

    if (!hasPed_ || pedA != pedA_ || pedB != pedB_ || pedModel != pedModel_) {
        invalidatePed();
        pedA_ = pedA;
        pedB_ = pedB;
        pedModel_ = pedModel;
        hasPed_ = true;
        p.newPed = true;
    }

    // Never apply one lead's outfit/kits onto the other lead during a role-swap transition.
    const bool modelOk = target.model == 0 || pedModel == 0 || target.model == pedModel;
    p.modelMismatch = !modelOk;

    if (modelOk && ((target.flags & (kAppearHasOutfit | kAppearHasKits)) != 0)) {
        const bool outfitChanged = !hasAppliedOutfit_ || !sameOutfitAndKits(target, applied_);
        if (outfitChanged) {
            const uint32_t dig = appearanceDigest(target);
            const bool sameFailed = hasFailed_ && failedDigest_ == dig;
            if (!sameFailed) {
                p.applyOutfit = true;
            } else if (retries_ < cfg.maxOutfitRetries &&
                       timeDiff(nowMs, lastOutfitAttemptMs_) >= static_cast<int32_t>(cfg.outfitRetryMs)) {
                p.applyOutfit = true;
            }
        }
    }

    if (cfg.syncSurface && (target.flags & kAppearHasSurface)) {
        const bool surfChanged = !hasAppliedSurface_ || surfaceDiffers(target.surface, applied_.surface, 0.005f);
        const bool periodicHold =
            hasAppliedSurface_ && hasActiveSurfaceValue(target.surface) &&
            timeDiff(nowMs, lastSurfaceApplyMs_) >= static_cast<int32_t>(cfg.surfaceHoldMs);
        const bool forceAll = surfChanged || periodicHold;

        if ((target.surface.flags & kSurfaceHasDirt) &&
            (forceAll || !(applied_.surface.flags & kSurfaceHasDirt) ||
             surfaceChannelDiffers(target.surface.dirt, applied_.surface.dirt, 0.005f))) {
            p.applyDirt = true;
        }
        if (target.surface.flags & kSurfaceHasWetness) {
            if (std::max(target.surface.wetness, target.surface.wetnessAmount) > 0.005f) p.keepWetThisFrame = true;
            if (forceAll || !(applied_.surface.flags & kSurfaceHasWetness) ||
                surfaceChannelDiffers(target.surface.wetness, applied_.surface.wetness, 0.005f) ||
                surfaceChannelDiffers(target.surface.wetnessAmount, applied_.surface.wetnessAmount, 0.005f)) {
                p.applyWetness = true;
            }
        }
        if ((target.surface.flags & kSurfaceHasSweat) &&
            (forceAll || !(applied_.surface.flags & kSurfaceHasSweat) ||
             surfaceChannelDiffers(target.surface.sweat, applied_.surface.sweat, 0.005f))) {
            p.applySweat = true;
        }
        if ((target.surface.flags & kSurfaceHasCleanliness) && target.surface.cleanliness <= 3 &&
            (!hasAppliedSurface_ || !(applied_.surface.flags & kSurfaceHasCleanliness) ||
             target.surface.cleanliness != applied_.surface.cleanliness)) {
            p.applyCleanliness = true;
        }
        if ((target.surface.flags & kSurfaceHasBlood) &&
            (forceAll || !(applied_.surface.flags & kSurfaceHasBlood) ||
             surfaceChannelDiffers(target.surface.blood, applied_.surface.blood, 0.005f))) {
            p.applyBlood = true;
        }
    }

    return p;
}

void AppearanceApplier::markApplied(uint64_t pedA, uint64_t pedB, uint64_t pedModel, const AppearanceState& target,
                                    const AppearancePlan& executed, bool outfitOk, uint32_t nowMs) {
    if (!hasPed_ || pedA != pedA_ || pedB != pedB_ || pedModel != pedModel_) return;

    if (executed.applyOutfit) {
        lastOutfitAttemptMs_ = nowMs;
        lastOutfitOk_ = outfitOk;
        if (outfitOk) {
            applied_.model = target.model;
            applied_.outfitHash = target.outfitHash;
            applied_.appearanceHash = target.appearanceHash;
            applied_.perscharOutfitHash = target.perscharOutfitHash;
            applied_.kits = target.kits;
            applied_.revision = target.revision;
            hasAppliedOutfit_ = true;
            failedDigest_ = 0;
            hasFailed_ = false;
            retries_ = 0;
            ++outfitsApplied_;
        } else {
            const uint32_t dig = appearanceDigest(target);
            if (!hasFailed_ || failedDigest_ != dig) {
                failedDigest_ = dig;
                hasFailed_ = true;
                retries_ = 1;
            } else if (retries_ < 255) {
                ++retries_;
            }
            ++outfitsFailed_;
        }
    }

    if (executed.applyDirt || executed.applyWetness || executed.applySweat || executed.applyCleanliness ||
        executed.applyBlood) {
        applied_.surface = target.surface;
        hasAppliedSurface_ = true;
        lastSurfaceApplyMs_ = nowMs;
        ++surfacesApplied_;
    }
}

std::string formatAppearanceShort(const AppearanceState& s, bool german) {
    auto pct = [](float v) -> int {
        if (!std::isfinite(v) || v <= 0.f) return 0;
        const float scaled = v > 1.5f ? v : v * 100.f;
        return static_cast<int>(std::clamp(std::lround(scaled), 0l, 100l));
    };
    const uint32_t outfit = s.outfitHash ? s.outfitHash : s.perscharOutfitHash;
    char buf[160];
    if (german) {
        std::snprintf(buf, sizeof(buf), "0x%08X · %zu Kits · Dreck %d%% · Nass %d%% · Schw %d%%", outfit,
                      s.kits.size(), pct(s.surface.dirt), pct(std::max(s.surface.wetness, s.surface.wetnessAmount)),
                      pct(s.surface.sweat));
    } else {
        std::snprintf(buf, sizeof(buf), "0x%08X · %zu kits · dirt %d%% · wet %d%% · sweat %d%%", outfit, s.kits.size(),
                      pct(s.surface.dirt), pct(std::max(s.surface.wetness, s.surface.wetnessAmount)),
                      pct(s.surface.sweat));
    }
    return buf;
}

}  // namespace luzlink
