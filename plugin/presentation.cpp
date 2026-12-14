#include "presentation.h"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <vector>

#include "natives.h"

namespace luzlink::game {
namespace {

// Offline-verified null-safe GTA VI 1.0.2.1 natives (docs/research/praesentation.md).
constexpr uint64_t kAnimPostFxPlayTag = 0x4750A74C6472A2B3ull;       // GRAPHICS::_ANIMPOSTFX_PLAY_TAG
constexpr uint64_t kAnimPostFxStopHash = 0x0A91EC79125A3413ull;      // GRAPHICS::_ANIMPOSTFX_STOP_STACKHASH_POSTFX
constexpr uint64_t kInitiateScreenFadeOut = 0xF9D89F596FC8A650ull;   // CAM::_INITIATE_SCREEN_FADE_OUT
constexpr uint64_t kRevokeScreenFadeOut = 0x4CEEDCC24AA10604ull;     // CAM::_REVOKE_SCREEN_FADE_OUT

// Unique fade ID ("LZTR") — non-overlapping with StoryCoopController's kCurtainFadeId ("LZCS" = 0x4C5A4353).
constexpr int kTransitionFadeId = 0x4C5A5452;

int readIniInt(const std::wstring& ini, const wchar_t* key, int def) {
    if (ini.empty()) return def;
    return static_cast<int>(GetPrivateProfileIntW(L"hud", key, def, ini.c_str()));
}

uint32_t readIniHash(const std::wstring& ini, const wchar_t* key) {
    if (ini.empty()) return 0;
    wchar_t buf[64] = {};
    GetPrivateProfileStringW(L"hud", key, L"0", buf, 64, ini.c_str());
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(buf, &end, 0);
    return static_cast<uint32_t>(v);
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool on) {
    if (!ini.empty()) WritePrivateProfileStringW(L"hud", key, on ? L"1" : L"0", ini.c_str());
}

// Synthesises crisp, GTA-character-switch style 16-bit 22050 Hz mono PCM WAVs once in memory.
// Zero engine soundbank risk, zero spinlock contact, zero blocking (< 0.02 ms via SND_MEMORY | SND_ASYNC).
std::vector<uint8_t> buildWhooshWav(uint32_t durationMs, float fStart, float fEnd, float thumpFreq, float noiseMix,
                                    float gain) {
    constexpr uint32_t kRate = 22050;
    const uint32_t samples = (kRate * durationMs) / 1000u;
    const uint32_t dataBytes = samples * 2u;
    std::vector<uint8_t> buf(44u + dataBytes, 0);
    auto put32 = [&](size_t off, uint32_t v) {
        buf[off] = static_cast<uint8_t>(v & 0xFFu);
        buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
        buf[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
        buf[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
    };
    auto put16 = [&](size_t off, uint16_t v) {
        buf[off] = static_cast<uint8_t>(v & 0xFFu);
        buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
    };
    std::memcpy(buf.data(), "RIFF", 4);
    put32(4, 36u + dataBytes);
    std::memcpy(buf.data() + 8, "WAVEfmt ", 8);
    put32(16, 16u);
    put16(20, 1u);  // PCM
    put16(22, 1u);  // mono
    put32(24, kRate);
    put32(28, kRate * 2u);
    put16(32, 2u);
    put16(34, 16u);
    std::memcpy(buf.data() + 36, "data", 4);
    put32(40, dataBytes);

    constexpr float kTwoPi = 6.2831853f;
    uint32_t rng = 0x51A7C321u ^ (durationMs * 2654435761u);
    float lp = 0.f;
    float bp = 0.f;
    float phase = 0.f;
    float subPhase = 0.f;

    for (uint32_t i = 0; i < samples; ++i) {
        const float u = static_cast<float>(i) / static_cast<float>(std::max<uint32_t>(1u, samples));
        // Smooth asymmetric whoosh envelope (fast punchy attack, smooth breathy tail).
        const float attack = std::min(1.f, u / 0.14f);
        const float release = std::pow(1.f - u, 1.35f);
        const float env = attack * release;

        // Deterministic white noise -> simple one-pole sweepable low-pass/band-pass air rush.
        rng = rng * 1664525u + 1013904223u;
        const float white = (static_cast<float>(static_cast<int32_t>(rng >> 8)) / 8388608.f) - 1.f;
        const float freq = fStart + (fEnd - fStart) * u;
        const float cutoff = std::clamp((freq * 2.2f) / static_cast<float>(kRate), 0.01f, 0.45f);
        lp += cutoff * (white - lp);
        bp += (cutoff * 0.45f) * (lp - bp);
        const float air = (lp - bp * 0.65f) * noiseMix;

        // Deep GTA switch sub-bass thump (decays over first ~140 ms).
        const float subEnv = std::exp(-u * 6.5f);
        const float subF = thumpFreq * (1.f - 0.48f * u);
        subPhase += kTwoPi * subF / static_cast<float>(kRate);
        const float thump = std::sin(subPhase) * subEnv * 0.72f;

        // Subtle tonal shimmer sweep so each hop sounds distinctly higher (up) or lower (down).
        phase += kTwoPi * freq / static_cast<float>(kRate);
        const float tone = std::sin(phase) * env * 0.18f;

        const float mix = std::clamp((thump + air * env + tone) * gain, -1.f, 1.f);
        const int16_t pcm = static_cast<int16_t>(mix * 30000.f);
        put16(44u + static_cast<size_t>(i) * 2u, static_cast<uint16_t>(pcm));
    }
    return buf;
}

const std::vector<uint8_t>& skyCueWav(SkyCue cue) {
    static const std::vector<uint8_t> kEmpty;
    static const std::vector<uint8_t> kUp1 = buildWhooshWav(240, 140.f, 340.f, 88.f, 0.85f, 0.36f);
    static const std::vector<uint8_t> kUp2 = buildWhooshWav(250, 190.f, 480.f, 96.f, 0.90f, 0.38f);
    static const std::vector<uint8_t> kUp3 = buildWhooshWav(290, 250.f, 640.f, 104.f, 0.95f, 0.40f);
    static const std::vector<uint8_t> kPan = buildWhooshWav(360, 280.f, 440.f, 64.f, 1.00f, 0.30f);
    static const std::vector<uint8_t> kDown1 = buildWhooshWav(250, 560.f, 220.f, 98.f, 0.90f, 0.38f);
    static const std::vector<uint8_t> kDown2 = buildWhooshWav(250, 420.f, 165.f, 86.f, 0.90f, 0.38f);
    static const std::vector<uint8_t> kDown3 = buildWhooshWav(280, 310.f, 110.f, 74.f, 0.85f, 0.42f);
    static const std::vector<uint8_t> kLand = buildWhooshWav(190, 180.f, 95.f, 62.f, 0.50f, 0.32f);
    switch (cue) {
    case SkyCue::AscendHop1: return kUp1;
    case SkyCue::AscendHop2: return kUp2;
    case SkyCue::AscendHop3: return kUp3;
    case SkyCue::PanWhoosh: return kPan;
    case SkyCue::DescendHop1: return kDown1;
    case SkyCue::DescendHop2: return kDown2;
    case SkyCue::DescendHop3: return kDown3;
    case SkyCue::LandSoft: return kLand;
    default: return kEmpty;
    }
}

}  // namespace

void PresentationController::load(const std::wstring& iniPath) {
    iniPath_ = iniPath;
    cfg_.skycamFx = readIniInt(iniPath_, L"skycam_fx", 1) != 0;
    cfg_.skycamSound = readIniInt(iniPath_, L"skycam_sound", 1) != 0;
    cfg_.skycamPostFxHash = readIniHash(iniPath_, L"skycam_postfx_hash");
    cfg_.skycamPostFxLayer = readIniInt(iniPath_, L"skycam_postfx_layer", -1);
    cfg_.skycamPostFxTrace = readIniInt(iniPath_, L"skycam_postfx_trace", 0) != 0;
    cfg_.transitions = readIniInt(iniPath_, L"transitions", 1) != 0;
    engine_.configure(cfg_);
    if (cfg_.skycamPostFxTrace) (void)GxtTextHook::setPostFxTrace(true);
}

void PresentationController::stopAudio() { PlaySoundW(nullptr, nullptr, 0); }

void PresentationController::onLeave() {
    stopAudio();
    stopEnginePostFx();
    revokeNativeFade(250);
    engine_.reset();
}

void PresentationController::reset(Puppet& puppet) {
    stopAudio();
    stopEnginePostFx();
    revokeNativeFade(250);
    puppet.resetAlpha();
    engine_.reset();
}

void PresentationController::setSkyCamFx(bool on, const std::wstring& iniPath) {
    cfg_.skycamFx = on;
    engine_.configure(cfg_);
    writeIniBool(iniPath, L"skycam_fx", on);
    if (!on) stopEnginePostFx();
}

void PresentationController::setSkyCamSound(bool on, const std::wstring& iniPath) {
    cfg_.skycamSound = on;
    engine_.configure(cfg_);
    writeIniBool(iniPath, L"skycam_sound", on);
}

void PresentationController::setTransitions(bool on, const std::wstring& iniPath) {
    cfg_.transitions = on;
    engine_.configure(cfg_);
    writeIniBool(iniPath, L"transitions", on);
    if (!on) revokeNativeFade(250);
}

void PresentationController::setSkyCamPostFxTrace(bool on, const std::wstring& iniPath) {
    cfg_.skycamPostFxTrace = on;
    engine_.configure(cfg_);
    writeIniBool(iniPath, L"skycam_postfx_trace", on);
    (void)GxtTextHook::setPostFxTrace(on);
}

bool PresentationController::applyTracedPostFxHash(const std::wstring& iniPath, uint32_t* outHash, int32_t* outLayer) {
    const auto snap = GxtTextHook::postFxTraceSnapshot();
    uint32_t h = snap.switchHash ? snap.switchHash : snap.lastHash;
    int32_t layer = snap.switchHash ? snap.switchLayer : snap.lastLayer;
    if (h == 0) {
        // Fallback to the verified GTA VI 1.0.2.1 CPlayerSwitchMgr CamPushInNeutral hash (0x15B714F1, layer=2).
        h = 0x15B714F1u;
        layer = 2;
    }
    stopEnginePostFx();
    cfg_.skycamPostFxHash = h;
    cfg_.skycamPostFxLayer = layer;
    engine_.configure(cfg_);
    if (!iniPath.empty()) {
        wchar_t hbuf[32]{};
        std::swprintf(hbuf, 32, L"0x%08X", h);
        WritePrivateProfileStringW(L"hud", L"skycam_postfx_hash", hbuf, iniPath.c_str());
        wchar_t lbuf[16]{};
        std::swprintf(lbuf, 16, L"%d", layer);
        WritePrivateProfileStringW(L"hud", L"skycam_postfx_layer", lbuf, iniPath.c_str());
    }
    if (outHash) *outHash = h;
    if (outLayer) *outLayer = layer;
    return true;
}

void PresentationController::onPuppetAppeared(uint32_t now, Puppet& puppet) {
    if (!cfg_.transitions || !puppet.alive()) return;
    puppet.setAlpha(0);
    engine_.beginPuppetFadeIn(now);
}

void PresentationController::onConnectionDropped(uint32_t now, Puppet& puppet) {
    if (!cfg_.transitions) return;
    if (puppet.alive()) engine_.beginPuppetFadeOut(now);
    engine_.triggerDisconnectFade(now);
}

void PresentationController::onRevived(uint32_t now, Puppet& puppet) {
    if (!cfg_.transitions) return;
    if (puppet.alive()) puppet.resetAlpha();
    engine_.triggerReviveFade(now);
}

void PresentationController::onCheckpointTransition(uint32_t now) {
    if (!cfg_.transitions) return;
    engine_.triggerCheckpointFade(now);
}

void PresentationController::onBodyRestored(uint32_t now) {
    if (!cfg_.transitions) return;
    engine_.triggerBodyRestoreFade(now);
}

FadeKind PresentationController::triggerPreviewTransition(uint32_t now, Puppet& puppet) {
    static constexpr FadeKind kCycle[3] = {FadeKind::Revive, FadeKind::Checkpoint, FadeKind::Disconnect};
    const FadeKind kind = kCycle[previewKindIndex_ % 3u];
    previewKindIndex_ = static_cast<uint8_t>((previewKindIndex_ + 1u) % 3u);
    if (!cfg_.transitions) return FadeKind::None;
    if (kind == FadeKind::Revive) {
        engine_.triggerReviveFade(now);
        if (puppet.alive()) onPuppetAppeared(now, puppet);
    } else if (kind == FadeKind::Checkpoint) {
        engine_.triggerCheckpointFade(now);
    } else {
        engine_.triggerDisconnectFade(now);
    }
    return kind;
}

void PresentationController::playCueSound(SkyCue cue) {
    if (!cfg_.skycamSound || cue == SkyCue::None) return;
    const auto& wav = skyCueWav(cue);
    if (wav.empty()) return;
    PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
    engine_.noteSoundPlayed();
}

void PresentationController::startEnginePostFx() {
    if (cfg_.skycamPostFxHash == 0 || postFxStarted_) return;
    if (cfg_.skycamPostFxLayer >= 0 && cfg_.skycamPostFxLayer != 0x14 &&
        GxtTextHook::playEnginePostFxRaw(cfg_.skycamPostFxHash, cfg_.skycamPostFxLayer, 1.0f)) {
        postFxStarted_ = true;
        activePostFxHash_ = cfg_.skycamPostFxHash;
        activePostFxLayer_ = cfg_.skycamPostFxLayer;
        return;
    }
    if (!nativeExists(kAnimPostFxPlayTag)) return;
    GRAPHICS::_ANIMPOSTFX_PLAY_TAG(cfg_.skycamPostFxHash);
    postFxStarted_ = true;
    activePostFxHash_ = cfg_.skycamPostFxHash;
    activePostFxLayer_ = -1;
}

void PresentationController::stopEnginePostFx() {
    if (!postFxStarted_) return;
    if (activePostFxHash_ != 0) {
        if (activePostFxLayer_ >= 0 && activePostFxLayer_ != 0x14) {
            (void)GxtTextHook::stopEnginePostFxRaw(activePostFxHash_, activePostFxLayer_);
        } else if (nativeExists(kAnimPostFxStopHash)) {
            GRAPHICS::_ANIMPOSTFX_STOP_STACKHASH_POSTFX(activePostFxHash_);
        }
    }
    postFxStarted_ = false;
    activePostFxHash_ = 0;
    activePostFxLayer_ = -1;
}

void PresentationController::startNativeFade(uint32_t durationMs) {
    if (nativeFadeActive_) return;
    if (nativeExists(kInitiateScreenFadeOut)) {
        CAM::_INITIATE_SCREEN_FADE_OUT(kTransitionFadeId, static_cast<int>(durationMs), 0, 0, 0, TRUE, 0, 0);
        nativeFadeActive_ = true;
    }
}

void PresentationController::revokeNativeFade(uint32_t durationMs) {
    if (!nativeFadeActive_) return;
    if (nativeExists(kRevokeScreenFadeOut)) {
        CAM::_REVOKE_SCREEN_FADE_OUT(kTransitionFadeId, static_cast<int>(durationMs), 0);
    }
    nativeFadeActive_ = false;
}

bool PresentationController::tick(uint32_t now, SkyPhase skyPhase, uint32_t skyPhaseElapsedMs, Puppet& puppet) {
    const PresentationStep step = engine_.tick(now, skyPhase, skyPhaseElapsedMs);
    if (step.cue != SkyCue::None) playCueSound(step.cue);
    if (step.startPostFx) startEnginePostFx();
    if (step.stopPostFx) stopEnginePostFx();

    if (step.resetPuppetAlpha) {
        puppet.resetAlpha();
    } else if (step.applyPuppetAlpha) {
        puppet.setAlpha(step.puppetAlpha);
    }

    if (step.startNativeScreenFade) startNativeFade(step.nativeFadeDurationMs);
    if (step.revokeNativeScreenFade) revokeNativeFade(step.nativeFadeDurationMs);

    return step.puppetFadeOutFinished;
}

PresentationController::Info PresentationController::info() const {
    Info out;
    out.config = cfg_;
    out.stats = engine_.stats();
    out.overlay = engine_.overlay();
    out.previewKindIndex = previewKindIndex_;
    out.postFxTrace = GxtTextHook::postFxTraceSnapshot();
    return out;
}

}  // namespace luzlink::game
