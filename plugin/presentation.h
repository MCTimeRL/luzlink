// LuzLink plugin: S11.2 SkyCam switch filter, optional FX2 PostFX & synthesized 3-hop Whoosh audio +
// S11.3 smooth puppet alpha & screen-fade transitions (revive, checkpoint, disconnect, spawn/re-entry).
// Script-fiber only (< 0.03 ms/tick; all visuals render lock-free on luzui's D2D1 render thread via View).
// All natives offline-verified null-safe in docs/research/praesentation.md.
#pragma once

#include <cstdint>
#include <string>

#include "game.h"
#include "gxt_hook.h"
#include "luzlink/presentation.h"

namespace luzlink::game {

class PresentationController {
public:
    struct Info {
        PresentationConfig config;
        PresentationStats stats;
        PresentationOverlay overlay;
        uint8_t previewKindIndex = 0;
        GxtTextHook::PostFxTraceSnapshot postFxTrace;
    };

    void load(const std::wstring& iniPath);
    void onLeave();
    void reset(Puppet& puppet);
    static void stopAudio();

    const PresentationConfig& config() const { return cfg_; }
    void setSkyCamFx(bool on, const std::wstring& iniPath);
    void setSkyCamSound(bool on, const std::wstring& iniPath);
    void setTransitions(bool on, const std::wstring& iniPath);
    void setSkyCamPostFxTrace(bool on, const std::wstring& iniPath);
    bool applyTracedPostFxHash(const std::wstring& iniPath, uint32_t* outHash = nullptr, int32_t* outLayer = nullptr);

    // S11.3 triggers called from Ghost / Downed / StoryCoop / Streaming.
    void onPuppetAppeared(uint32_t now, Puppet& puppet);
    void onConnectionDropped(uint32_t now, Puppet& puppet);
    void onRevived(uint32_t now, Puppet& puppet);
    void onCheckpointTransition(uint32_t now);
    void onBodyRestored(uint32_t now);

    // F4 Session preview actions (work both offline and online).
    FadeKind triggerPreviewTransition(uint32_t now, Puppet& puppet);

    // Called every script-fiber tick. Returns true when a disconnect fade-out just finished.
    bool tick(uint32_t now, SkyPhase skyPhase, uint32_t skyPhaseElapsedMs, Puppet& puppet);

    Info info() const;
    const PresentationOverlay& overlay() const { return engine_.overlay(); }

private:
    void playCueSound(SkyCue cue);
    void startEnginePostFx();
    void stopEnginePostFx();
    void startNativeFade(uint32_t durationMs);
    void revokeNativeFade(uint32_t durationMs);

    std::wstring iniPath_;
    PresentationConfig cfg_{};
    PresentationEngine engine_{};
    bool postFxStarted_ = false;
    uint32_t activePostFxHash_ = 0;
    int32_t activePostFxLayer_ = -1;
    bool nativeFadeActive_ = false;
    uint8_t previewKindIndex_ = 0;
};

}  // namespace luzlink::game
