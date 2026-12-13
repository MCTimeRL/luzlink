#include "luzlink/presentation.h"

#include <algorithm>
#include <cmath>

namespace luzlink {

const char* skyPhaseName(SkyPhase p, bool german) {
    switch (p) {
    case SkyPhase::Off: return german ? "Aus" : "Off";
    case SkyPhase::Up: return german ? "Aufstieg" : "Ascend";
    case SkyPhase::Top: return german ? "Oben" : "Hover";
    case SkyPhase::Pan: return german ? "Schwenk" : "Pan";
    case SkyPhase::Down: return german ? "Abstieg" : "Descend";
    case SkyPhase::Exit: return german ? "Landung" : "Landing";
    default: return "?";
    }
}

const char* skyCueName(SkyCue c) {
    switch (c) {
    case SkyCue::None: return "None";
    case SkyCue::AscendHop1: return "AscendHop1";
    case SkyCue::AscendHop2: return "AscendHop2";
    case SkyCue::AscendHop3: return "AscendHop3";
    case SkyCue::PanWhoosh: return "PanWhoosh";
    case SkyCue::DescendHop1: return "DescendHop1";
    case SkyCue::DescendHop2: return "DescendHop2";
    case SkyCue::DescendHop3: return "DescendHop3";
    case SkyCue::LandSoft: return "LandSoft";
    default: return "?";
    }
}

const char* fadeKindName(FadeKind k, bool german) {
    switch (k) {
    case FadeKind::None: return german ? "Keine" : "None";
    case FadeKind::Revive: return german ? "Wiederbelebung" : "Revive";
    case FadeKind::Checkpoint: return "Checkpoint";
    case FadeKind::Disconnect: return german ? "Verbindungsabbruch" : "Disconnect";
    case FadeKind::BodyRestore: return german ? "Figur-Rückkehr" : "BodyRestore";
    default: return "?";
    }
}

float PresentationEngine::smoothstep(float x) {
    const float t = std::clamp(x, 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
}

void PresentationEngine::reset() {
    lastSkyPhase_ = SkyPhase::Off;
    hopStageEmitted_ = 0;
    postFxActive_ = false;
    flashActive_ = false;
    flashStartMs_ = 0;
    skyRamp_ = 0.f;
    lastTickMs_ = 0;

    alphaDir_ = AlphaDir::Idle;
    alphaStartMs_ = 0;
    lastAppliedAlpha_ = 255;

    fadeKind_ = FadeKind::None;
    fadeStartMs_ = 0;
    nativeFadeOutActive_ = false;
    lastOverlay_ = {};
}

void PresentationEngine::configure(const PresentationConfig& cfg) {
    cfg_ = cfg;
    if (!cfg_.transitions) {
        cancelPuppetFade();
        cancelScreenFade();
    }
}

void PresentationEngine::beginPuppetFadeIn(uint32_t now) {
    if (!cfg_.transitions) return;
    alphaDir_ = AlphaDir::FadeIn;
    alphaStartMs_ = now;
    lastAppliedAlpha_ = 0;
    stats_.puppetFadeIns++;
}

void PresentationEngine::beginPuppetFadeOut(uint32_t now) {
    if (!cfg_.transitions) return;
    alphaDir_ = AlphaDir::FadeOut;
    alphaStartMs_ = now;
    lastAppliedAlpha_ = 255;
    stats_.puppetFadeOuts++;
}

void PresentationEngine::cancelPuppetFade() {
    alphaDir_ = AlphaDir::Idle;
    lastAppliedAlpha_ = 255;
}

void PresentationEngine::triggerReviveFade(uint32_t now) {
    if (!cfg_.transitions) return;
    fadeKind_ = FadeKind::Revive;
    fadeStartMs_ = now;
    stats_.reviveFades++;
}

void PresentationEngine::triggerCheckpointFade(uint32_t now) {
    if (!cfg_.transitions) return;
    fadeKind_ = FadeKind::Checkpoint;
    fadeStartMs_ = now;
    stats_.checkpointFades++;
}

void PresentationEngine::triggerDisconnectFade(uint32_t now) {
    if (!cfg_.transitions) return;
    fadeKind_ = FadeKind::Disconnect;
    fadeStartMs_ = now;
    stats_.disconnectFades++;
}

void PresentationEngine::triggerBodyRestoreFade(uint32_t now) {
    if (!cfg_.transitions) return;
    fadeKind_ = FadeKind::BodyRestore;
    fadeStartMs_ = now;
    stats_.bodyRestoreFades++;
}

void PresentationEngine::cancelScreenFade() {
    fadeKind_ = FadeKind::None;
    fadeStartMs_ = 0;
}

PresentationStep PresentationEngine::tick(uint32_t now, SkyPhase skyPhase, uint32_t skyPhaseElapsedMs) {
    PresentationStep step{};
    const float dtSec =
        lastTickMs_ ? std::clamp(static_cast<float>(std::max<int32_t>(0, timeDiff(now, lastTickMs_))) * 0.001f, 0.f, 0.1f)
                    : 0.016f;
    lastTickMs_ = now;

    // ---- S11.2: SkyCam phase transitions, 3-hop cues & cinematic filter ----
    const bool phaseChanged = (skyPhase != lastSkyPhase_);
    if (phaseChanged) {
        if (lastSkyPhase_ == SkyPhase::Off && skyPhase != SkyPhase::Off) {
            stats_.skyFlights++;
            if (cfg_.skycamFx && cfg_.skycamPostFxHash != 0 && !postFxActive_) {
                postFxActive_ = true;
                step.startPostFx = true;
                stats_.postFxStarted++;
            }
        }
        hopStageEmitted_ = 0;
        if (skyPhase == SkyPhase::Pan) {
            step.cue = SkyCue::PanWhoosh;
            stats_.skyHopCues++;
            flashActive_ = true;
            flashStartMs_ = now;
        } else if (skyPhase == SkyPhase::Exit) {
            step.cue = SkyCue::LandSoft;
            stats_.skyHopCues++;
            if (postFxActive_) {
                postFxActive_ = false;
                step.stopPostFx = true;
                stats_.postFxStopped++;
            }
        } else if (skyPhase == SkyPhase::Off) {
            if (postFxActive_) {
                postFxActive_ = false;
                step.stopPostFx = true;
                stats_.postFxStopped++;
            }
        }
        lastSkyPhase_ = skyPhase;
    }

    if (skyPhase == SkyPhase::Up || skyPhase == SkyPhase::Down) {
        const uint8_t hopIdx = static_cast<uint8_t>(std::min<uint32_t>(2u, skyPhaseElapsedMs / kHopPeriodMs) + 1u);
        if (hopIdx > hopStageEmitted_) {
            hopStageEmitted_ = hopIdx;
            if (skyPhase == SkyPhase::Up) {
                step.cue = hopIdx == 1 ? SkyCue::AscendHop1 : hopIdx == 2 ? SkyCue::AscendHop2 : SkyCue::AscendHop3;
            } else {
                step.cue = hopIdx == 1 ? SkyCue::DescendHop1 : hopIdx == 2 ? SkyCue::DescendHop2 : SkyCue::DescendHop3;
            }
            stats_.skyHopCues++;
            flashActive_ = true;
            flashStartMs_ = now;
        }
    }

    // Smooth SkyCam overlay envelope (S11.2).
    const float targetRamp = (cfg_.skycamFx && skyPhase != SkyPhase::Off && skyPhase != SkyPhase::Exit) ? 1.f : 0.f;
    const float rampSpeed = targetRamp > skyRamp_ ? 3.5f : 2.8f;
    if (skyRamp_ < targetRamp) skyRamp_ = std::min(targetRamp, skyRamp_ + dtSec * rampSpeed);
    else if (skyRamp_ > targetRamp) skyRamp_ = std::max(targetRamp, skyRamp_ - dtSec * rampSpeed);

    step.overlay.skyPhase = skyPhase;
    if (cfg_.skycamFx && skyRamp_ > 0.002f) {
        step.overlay.skyTintAlpha = 0.26f * smoothstep(skyRamp_);
        step.overlay.skyVignetteAlpha = 0.48f * smoothstep(skyRamp_);
        step.overlay.skyWarmth = (skyPhase == SkyPhase::Down || skyPhase == SkyPhase::Exit) ? 0.85f
                                 : (skyPhase == SkyPhase::Pan ? 0.45f : 0.12f);
    }

    if (flashActive_) {
        const int32_t age = timeDiff(now, flashStartMs_);
        if (age < 0 || static_cast<uint32_t>(age) >= kHopFlashMs) {
            flashActive_ = false;
        } else if (cfg_.skycamFx) {
            const float u = static_cast<float>(age) / static_cast<float>(kHopFlashMs);
            // Quick bright punch then smooth exponential-like falloff.
            const float env = (1.f - u) * (1.f - u);
            step.overlay.skyFlashAlpha = 0.34f * env;
        }
    }

    // ---- S11.3: Puppet Entity Alpha Fade ----
    if (alphaDir_ != AlphaDir::Idle) {
        if (!cfg_.transitions) {
            alphaDir_ = AlphaDir::Idle;
            lastAppliedAlpha_ = 255;
            step.resetPuppetAlpha = true;
        } else {
            const int32_t rawAge = timeDiff(now, alphaStartMs_);
            const uint32_t age = rawAge > 0 ? static_cast<uint32_t>(rawAge) : 0u;
            const uint32_t dur = alphaDir_ == AlphaDir::FadeIn ? kPuppetFadeInMs : kPuppetFadeOutMs;
            const float u = smoothstep(static_cast<float>(age) / static_cast<float>(dur));
            const int targetAlpha =
                alphaDir_ == AlphaDir::FadeIn ? static_cast<int>(std::lround(u * 255.f))
                                              : static_cast<int>(std::lround((1.f - u) * 255.f));
            const int clamped = std::clamp(targetAlpha, 0, 255);
            if (age >= dur) {
                if (alphaDir_ == AlphaDir::FadeIn) {
                    alphaDir_ = AlphaDir::Idle;
                    lastAppliedAlpha_ = 255;
                    step.resetPuppetAlpha = true;
                    step.puppetAlpha = 255;
                } else {
                    alphaDir_ = AlphaDir::Idle;
                    lastAppliedAlpha_ = 0;
                    step.applyPuppetAlpha = true;
                    step.puppetAlpha = 0;
                    step.puppetFadeOutFinished = true;
                }
            } else if (clamped != lastAppliedAlpha_) {
                lastAppliedAlpha_ = clamped;
                step.applyPuppetAlpha = true;
                step.puppetAlpha = clamped;
            }
        }
    }

    // ---- S11.3: Screen Fade Transitions ----
    if (fadeKind_ != FadeKind::None) {
        const int32_t rawAge = timeDiff(now, fadeStartMs_);
        const uint32_t age = rawAge > 0 ? static_cast<uint32_t>(rawAge) : 0u;

        if (!cfg_.transitions) {
            fadeKind_ = FadeKind::None;
            if (nativeFadeOutActive_) {
                nativeFadeOutActive_ = false;
                step.revokeNativeScreenFade = true;
                step.nativeFadeDurationMs = 250;
            }
        } else if (fadeKind_ == FadeKind::Checkpoint) {
            const uint32_t total = kCheckpointFadeOutMs + kCheckpointHoldMs + kCheckpointFadeInMs;
            if (age >= total || age >= kCheckpointMaxMs) {
                fadeKind_ = FadeKind::None;
                if (nativeFadeOutActive_) {
                    nativeFadeOutActive_ = false;
                    step.revokeNativeScreenFade = true;
                    step.nativeFadeDurationMs = 300;
                }
            } else if (age < kCheckpointFadeOutMs) {
                const float u = smoothstep(static_cast<float>(age) / static_cast<float>(kCheckpointFadeOutMs));
                step.overlay.fadeKind = FadeKind::Checkpoint;
                step.overlay.fadeAlpha = 0.88f * u;
                if (!nativeFadeOutActive_) {
                    nativeFadeOutActive_ = true;
                    step.startNativeScreenFade = true;
                    step.nativeFadeDurationMs = kCheckpointFadeOutMs;
                }
            } else if (age < kCheckpointFadeOutMs + kCheckpointHoldMs) {
                step.overlay.fadeKind = FadeKind::Checkpoint;
                step.overlay.fadeAlpha = 0.88f;
            } else {
                const uint32_t inAge = age - (kCheckpointFadeOutMs + kCheckpointHoldMs);
                const float u = smoothstep(static_cast<float>(inAge) / static_cast<float>(kCheckpointFadeInMs));
                step.overlay.fadeKind = FadeKind::Checkpoint;
                step.overlay.fadeAlpha = 0.88f * (1.f - u);
                if (nativeFadeOutActive_) {
                    nativeFadeOutActive_ = false;
                    step.revokeNativeScreenFade = true;
                    step.nativeFadeDurationMs = kCheckpointFadeInMs;
                }
            }
        } else {
            // Revive, Disconnect, BodyRestore: smooth bell curve (fast rise, gentle tail), never fully opaque black.
            const uint32_t dur = fadeKind_ == FadeKind::Revive ? kReviveFadeMs
                                 : fadeKind_ == FadeKind::Disconnect ? kDisconnectFadeMs
                                                                     : kBodyRestoreFadeMs;
            const float peak = fadeKind_ == FadeKind::Revive ? 0.36f
                               : fadeKind_ == FadeKind::Disconnect ? 0.52f
                                                                   : 0.44f;
            if (age >= dur) {
                fadeKind_ = FadeKind::None;
            } else {
                const float u = static_cast<float>(age) / static_cast<float>(dur);
                const float env = u < 0.22f ? smoothstep(u / 0.22f) : (1.f - smoothstep((u - 0.22f) / 0.78f));
                step.overlay.fadeKind = fadeKind_;
                step.overlay.fadeAlpha = peak * env;
            }
        }
    } else if (nativeFadeOutActive_) {
        nativeFadeOutActive_ = false;
        step.revokeNativeScreenFade = true;
        step.nativeFadeDurationMs = 250;
    }

    lastOverlay_ = step.overlay;
    return step;
}

PresentationStats PresentationEngine::stats() const {
    PresentationStats out = stats_;
    out.activePuppetAlpha = lastAppliedAlpha_;
    out.puppetFadeActive = (alphaDir_ != AlphaDir::Idle);
    out.nativeScreenFadeWanted = nativeFadeOutActive_;
    return out;
}

}  // namespace luzlink
