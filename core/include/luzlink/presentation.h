// LuzLink core: S11.2 SkyCam switch filter & 3-hop Whoosh audio cue sequencer +
// S11.3 smooth puppet alpha & screen-fade transitions (revive, checkpoint, disconnect, spawn/re-entry).
//
// Pure C++ core — zero game calls, wrap-safe uint32_t timestamps, fully unit-tested offline.
#pragma once

#include <cstdint>
#include <string>

namespace luzlink {

// Mirrors SkyCam flight phases without depending on plugin headers.
enum class SkyPhase : uint8_t {
    Off = 0,
    Up = 1,
    Top = 2,
    Pan = 3,
    Down = 4,
    Exit = 5,
};

// Discrete one-shot audio/visual cues emitted during a SkyCam flight (S11.2).
enum class SkyCue : uint8_t {
    None = 0,
    AscendHop1 = 1,
    AscendHop2 = 2,
    AscendHop3 = 3,
    PanWhoosh = 4,
    DescendHop1 = 5,
    DescendHop2 = 6,
    DescendHop3 = 7,
    LandSoft = 8,
};

// Screen transition kinds for S11.3.
enum class FadeKind : uint8_t {
    None = 0,
    Revive = 1,      // Warm emerald-gold recovery pulse (never blinds during combat)
    Checkpoint = 2,  // Smooth dark fade out -> brief hold -> fade in (paired with native screen fade)
    Disconnect = 3,  // Soft cool-slate transition pulse when link drops or session ends
    BodyRestore = 4, // Gentle transition when restoring original lead body
};

// INI [hud] settings for S11.2 & S11.3.
struct PresentationConfig {
    bool skycamFx = true;            // [hud] skycam_fx=1
    bool skycamSound = true;         // [hud] skycam_sound=1
    uint32_t skycamPostFxHash = 0;   // [hud] skycam_postfx_hash=0 (optional FX2 stackhash for _ANIMPOSTFX_PLAY_TAG)
    bool transitions = true;         // [hud] transitions=1
    int32_t skycamPostFxLayer = -1;  // [hud] skycam_postfx_layer=-1 (-1 = native _ANIMPOSTFX_PLAY_TAG; >=0 = raw layer)
    bool skycamPostFxTrace = false;  // [hud] skycam_postfx_trace=0 (live AnimPostFx_Play 0x00B2CB00 hash tracer)
};

// Render-thread snapshot copied into View (immutable, 0 game calls in luzui).
struct PresentationOverlay {
    // S11.2 SkyCam filter + hop flash
    SkyPhase skyPhase = SkyPhase::Off;
    float skyTintAlpha = 0.f;      // 0..0.34 subtle Vice-City colour wash
    float skyVignetteAlpha = 0.f;  // 0..0.52 cinematic dark edge frame
    float skyFlashAlpha = 0.f;     // 0..0.38 brief white-cyan flash pulse on each hop
    float skyWarmth = 0.f;         // 0 = cool high-altitude aqua, 1 = warm landing gold
    // S11.3 Screen transition veil
    FadeKind fadeKind = FadeKind::None;
    float fadeAlpha = 0.f;         // 0..1 intensity of active screen transition

    bool anyActive() const {
        return skyTintAlpha > 0.002f || skyVignetteAlpha > 0.002f || skyFlashAlpha > 0.002f || fadeAlpha > 0.002f;
    }
};

struct PresentationStats {
    uint32_t skyFlights = 0;
    uint32_t skyHopCues = 0;
    uint32_t skySoundsPlayed = 0;
    uint32_t postFxStarted = 0;
    uint32_t postFxStopped = 0;
    uint32_t puppetFadeIns = 0;
    uint32_t puppetFadeOuts = 0;
    uint32_t reviveFades = 0;
    uint32_t checkpointFades = 0;
    uint32_t disconnectFades = 0;
    uint32_t bodyRestoreFades = 0;
    int activePuppetAlpha = 255;
    bool puppetFadeActive = false;
    bool nativeScreenFadeWanted = false;
};

// Per-tick imperative output consumed by plugin/presentation.cpp on the script fiber.
struct PresentationStep {
    SkyCue cue = SkyCue::None;
    bool startPostFx = false;
    bool stopPostFx = false;
    bool applyPuppetAlpha = false;
    int puppetAlpha = 255;
    bool resetPuppetAlpha = false;
    bool puppetFadeOutFinished = false;
    bool startNativeScreenFade = false;
    uint32_t nativeFadeDurationMs = 0;
    bool revokeNativeScreenFade = false;
    PresentationOverlay overlay{};
};

const char* skyPhaseName(SkyPhase p, bool german = false);
const char* skyCueName(SkyCue c);
const char* fadeKindName(FadeKind k, bool german = false);

// Pure-core S11.2 + S11.3 timing & transition engine.
class PresentationEngine {
public:
    static constexpr uint32_t kHopPeriodMs = 650;          // 450 ms move + 200 ms pause (matches skycam.cpp)
    static constexpr uint32_t kHopFlashMs = 200;           // Crisp hop flash decay
    static constexpr uint32_t kPuppetFadeInMs = 450;       // Smooth puppet spawn / far-reentry fade-in
    static constexpr uint32_t kPuppetFadeOutMs = 550;      // Smooth puppet disconnect fade-out
    static constexpr uint32_t kReviveFadeMs = 700;         // Warm emerald-gold recovery pulse
    static constexpr uint32_t kCheckpointFadeOutMs = 350;  // Smooth dark fade-out
    static constexpr uint32_t kCheckpointHoldMs = 450;     // Hold during reposition / SkyCam start
    static constexpr uint32_t kCheckpointFadeInMs = 450;   // Smooth fade-in
    static constexpr uint32_t kCheckpointMaxMs = 2400;     // Hard safety cap so screen can never stick dark
    static constexpr uint32_t kDisconnectFadeMs = 600;     // Soft cool-slate disconnect pulse
    static constexpr uint32_t kBodyRestoreFadeMs = 500;    // Gentle lead-restore pulse

    void reset();
    void configure(const PresentationConfig& cfg);
    const PresentationConfig& config() const { return cfg_; }

    // S11.2: feed current SkyCam phase and milliseconds elapsed within that phase.
    // Returns one-shot cue / postfx commands + smooth overlay values.
    PresentationStep tick(uint32_t now, SkyPhase skyPhase, uint32_t skyPhaseElapsedMs);

    // S11.3: trigger smooth puppet alpha fade-in (0 -> 255) or fade-out (255 -> 0).
    void beginPuppetFadeIn(uint32_t now);
    void beginPuppetFadeOut(uint32_t now);
    void cancelPuppetFade();

    // S11.3: trigger smooth screen transitions.
    void triggerReviveFade(uint32_t now);
    void triggerCheckpointFade(uint32_t now);
    void triggerDisconnectFade(uint32_t now);
    void triggerBodyRestoreFade(uint32_t now);
    void cancelScreenFade();

    void noteSoundPlayed() { stats_.skySoundsPlayed++; }
    const PresentationOverlay& overlay() const { return lastOverlay_; }
    PresentationStats stats() const;

private:
    static int32_t timeDiff(uint32_t now, uint32_t then) { return static_cast<int32_t>(now - then); }
    static float smoothstep(float x);

    PresentationConfig cfg_{};
    PresentationStats stats_{};
    PresentationOverlay lastOverlay_{};

    // S11.2 SkyCam state
    SkyPhase lastSkyPhase_ = SkyPhase::Off;
    uint8_t hopStageEmitted_ = 0;  // 0..3 within Up/Down
    bool postFxActive_ = false;
    bool flashActive_ = false;
    uint32_t flashStartMs_ = 0;
    float skyRamp_ = 0.f;
    uint32_t lastTickMs_ = 0;

    // S11.3 Puppet alpha fade state
    enum class AlphaDir : uint8_t { Idle, FadeIn, FadeOut };
    AlphaDir alphaDir_ = AlphaDir::Idle;
    uint32_t alphaStartMs_ = 0;
    int lastAppliedAlpha_ = 255;

    // S11.3 Screen fade state
    FadeKind fadeKind_ = FadeKind::None;
    uint32_t fadeStartMs_ = 0;
    bool nativeFadeOutActive_ = false;
};

}  // namespace luzlink
