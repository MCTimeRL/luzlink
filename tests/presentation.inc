// S11.2 (SkyCam switch filter, 3-hop Whoosh cue sequencer & optional PostFX) +
// S11.3 (Smooth puppet alpha & screen-fade transitions: revive, checkpoint, disconnect, body restore).
#include "luzlink/presentation.h"

static void testPresentation() {
    using namespace luzlink;

    // 1. S11.2: Full 3-hop ascend -> top -> pan -> 3-hop descend -> exit flight.
    {
        PresentationEngine eng;
        PresentationConfig cfg{};
        cfg.skycamFx = true;
        cfg.skycamSound = true;
        cfg.skycamPostFxHash = 0x12345678u;
        cfg.transitions = true;
        eng.configure(cfg);

        uint32_t t = 1000;
        auto s = eng.tick(t, SkyPhase::Off, 0);
        CHECK(s.cue == SkyCue::None && !s.startPostFx && !s.overlay.anyActive());

        // Up: 3 hops at elapsed 0, 650, 1300 ms
        s = eng.tick(t += 50, SkyPhase::Up, 0);
        CHECK(s.cue == SkyCue::AscendHop1);
        CHECK(s.startPostFx);
        CHECK(s.overlay.skyFlashAlpha > 0.25f);
        CHECK(s.overlay.skyTintAlpha > 0.f && s.overlay.skyVignetteAlpha > 0.f);

        // Mid-hop 1: no duplicate cue, flash decays
        s = eng.tick(t += 120, SkyPhase::Up, 120);
        CHECK(s.cue == SkyCue::None && !s.startPostFx);
        CHECK(s.overlay.skyFlashAlpha > 0.f && s.overlay.skyFlashAlpha < 0.20f);

        // Hop 2 at 650 ms
        s = eng.tick(t += 530, SkyPhase::Up, 650);
        CHECK(s.cue == SkyCue::AscendHop2);
        CHECK(s.overlay.skyFlashAlpha > 0.25f);

        // Hop 3 at 1300 ms
        s = eng.tick(t += 650, SkyPhase::Up, 1300);
        CHECK(s.cue == SkyCue::AscendHop3);

        // Top hold: filter stays active, no extra cue
        s = eng.tick(t += 400, SkyPhase::Top, 0);
        CHECK(s.cue == SkyCue::None && s.overlay.skyVignetteAlpha > 0.35f);

        // Pan: emits PanWhoosh + flash
        s = eng.tick(t += 500, SkyPhase::Pan, 0);
        CHECK(s.cue == SkyCue::PanWhoosh);
        CHECK(s.overlay.skyFlashAlpha > 0.25f);

        // Down: 3 hops at elapsed 0, 650, 1300 ms + warm landing tint
        s = eng.tick(t += 600, SkyPhase::Down, 0);
        CHECK(s.cue == SkyCue::DescendHop1);
        CHECK(s.overlay.skyWarmth > 0.7f);

        s = eng.tick(t += 650, SkyPhase::Down, 650);
        CHECK(s.cue == SkyCue::DescendHop2);

        s = eng.tick(t += 650, SkyPhase::Down, 1300);
        CHECK(s.cue == SkyCue::DescendHop3);

        // Exit: emits LandSoft & stops PostFX
        s = eng.tick(t += 650, SkyPhase::Exit, 0);
        CHECK(s.cue == SkyCue::LandSoft);
        CHECK(s.stopPostFx);

        // Ramp cleanly down to zero over Exit/Off
        for (int i = 0; i < 15; ++i) s = eng.tick(t += 50, SkyPhase::Off, 0);
        CHECK(!s.overlay.anyActive());

        const auto st = eng.stats();
        CHECK(st.skyFlights == 1 && st.skyHopCues == 8);
        CHECK(st.postFxStarted == 1 && st.postFxStopped == 1);
    }

    // 2. S11.2: Zero PostFX calls when skycamPostFxHash == 0, and skycamFx=false suppresses overlay.
    {
        PresentationEngine eng;
        PresentationConfig cfg{};
        cfg.skycamFx = false;
        cfg.skycamPostFxHash = 0;
        eng.configure(cfg);
        auto s = eng.tick(2000, SkyPhase::Up, 0);
        CHECK(!s.startPostFx && !s.stopPostFx);
        CHECK(s.cue == SkyCue::AscendHop1);
        CHECK(!s.overlay.anyActive());
    }

    // 3. S11.3: Puppet smooth alpha fade-in (0 -> 255 -> RESET_ENTITY_ALPHA) and fade-out (255 -> 0).
    {
        PresentationEngine eng;
        uint32_t t = 5000;
        eng.beginPuppetFadeIn(t);
        auto s = eng.tick(t + 100, SkyPhase::Off, 0);
        CHECK(s.applyPuppetAlpha && s.puppetAlpha > 0 && s.puppetAlpha < 180);
        s = eng.tick(t + 250, SkyPhase::Off, 0);
        CHECK(s.applyPuppetAlpha && s.puppetAlpha >= 120 && s.puppetAlpha < 255);
        s = eng.tick(t + PresentationEngine::kPuppetFadeInMs + 10, SkyPhase::Off, 0);
        CHECK(s.resetPuppetAlpha && s.puppetAlpha == 255);
        CHECK(!eng.stats().puppetFadeActive);

        // Fade-out on disconnect
        t = 8000;
        eng.beginPuppetFadeOut(t);
        s = eng.tick(t + 200, SkyPhase::Off, 0);
        CHECK(s.applyPuppetAlpha && s.puppetAlpha > 50 && s.puppetAlpha < 255);
        s = eng.tick(t + PresentationEngine::kPuppetFadeOutMs + 20, SkyPhase::Off, 0);
        CHECK(s.applyPuppetAlpha && s.puppetAlpha == 0 && s.puppetFadeOutFinished);
        CHECK(eng.stats().puppetFadeIns == 1 && eng.stats().puppetFadeOuts == 1);
    }

    // 4. S11.3: Revive, Checkpoint (native fade + guaranteed safety revoke), Disconnect & uint32_t wrap safety.
    {
        PresentationEngine eng;
        // Near uint32_t wraparound!
        const uint32_t t0 = 0xFFFFFE00u;
        eng.triggerReviveFade(t0);
        auto s = eng.tick(t0 + 150u, SkyPhase::Off, 0);
        CHECK(s.overlay.fadeKind == FadeKind::Revive && s.overlay.fadeAlpha > 0.25f && s.overlay.fadeAlpha < 0.45f);
        s = eng.tick(t0 + PresentationEngine::kReviveFadeMs + 50u, SkyPhase::Off, 0);
        CHECK(s.overlay.fadeKind == FadeKind::None && s.overlay.fadeAlpha == 0.f);

        // Checkpoint fade: starts native fade-out, holds, revokes on fade-in
        const uint32_t tc = 0xFFFFFF00u;
        eng.triggerCheckpointFade(tc);
        s = eng.tick(tc + 50u, SkyPhase::Off, 0);
        CHECK(s.startNativeScreenFade && s.overlay.fadeKind == FadeKind::Checkpoint);
        s = eng.tick(tc + PresentationEngine::kCheckpointFadeOutMs + 100u, SkyPhase::Off, 0);
        CHECK(s.overlay.fadeAlpha >= 0.85f && !s.revokeNativeScreenFade);
        s = eng.tick(tc + PresentationEngine::kCheckpointFadeOutMs + PresentationEngine::kCheckpointHoldMs + 50u,
                     SkyPhase::Off, 0);
        CHECK(s.revokeNativeScreenFade);
        s = eng.tick(tc + PresentationEngine::kCheckpointMaxMs + 100u, SkyPhase::Off, 0);
        CHECK(s.overlay.fadeKind == FadeKind::None && !eng.stats().nativeScreenFadeWanted);

        // Disconnect & BodyRestore fades
        eng.triggerDisconnectFade(10000u);
        s = eng.tick(10130u, SkyPhase::Off, 0);
        CHECK(s.overlay.fadeKind == FadeKind::Disconnect && s.overlay.fadeAlpha > 0.35f);
        s = eng.tick(10700u, SkyPhase::Off, 0);
        CHECK(s.overlay.fadeKind == FadeKind::None);

        eng.triggerBodyRestoreFade(12000u);
        s = eng.tick(12100u, SkyPhase::Off, 0);
        CHECK(s.overlay.fadeKind == FadeKind::BodyRestore && s.overlay.fadeAlpha > 0.25f);

        // Disabling transitions mid-checkpoint immediately revokes native screen fade!
        eng.triggerCheckpointFade(14000u);
        s = eng.tick(14050u, SkyPhase::Off, 0);
        CHECK(s.startNativeScreenFade);
        PresentationConfig offCfg = eng.config();
        offCfg.transitions = false;
        eng.configure(offCfg);
        s = eng.tick(14100u, SkyPhase::Off, 0);
        CHECK(s.revokeNativeScreenFade);

        const auto st = eng.stats();
        CHECK(st.reviveFades == 1 && st.checkpointFades == 2 && st.disconnectFades == 1 && st.bodyRestoreFades == 1);
    }

    // 5. Name helpers non-null
    CHECK(std::string(skyPhaseName(SkyPhase::Pan, true)) == "Schwenk");
    CHECK(std::string(fadeKindName(FadeKind::Revive, true)) == "Wiederbelebung");
    CHECK(std::string(skyCueName(SkyCue::DescendHop3)) == "DescendHop3");
}
