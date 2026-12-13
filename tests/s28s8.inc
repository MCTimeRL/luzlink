// Core offline tests for S2.5 (LookSmoother), S2.8 (SpeechSync on Ev::Speech = 12),
// S8.1* (unpackStorySlot + S1.3* appendStoryCheck) and S8.5* (StorySwitchMode::Block / Restore / Swap).
#include "luzlink/compat.h"
#include "luzlink/look.h"
#include "luzlink/mission.h"
#include "luzlink/speech.h"
#include "luzlink/story.h"

static void testS25S28S81S85() {
    using namespace luzlink;

    // 1. S2.5 LookSmoother: angular velocity clamp, deadzone, eye-contact stickiness & S5.3 aim yield.
    {
        LookSmoother sm;
        const Vec3 head{0.f, 0.f, 1.7f};
        const Vec3 you{0.f, 6.f, 1.7f};
        uint32_t t = 1000;

        // First sample looking straight forward (+Y) at you -> immediate eye contact
        Look l1 = sm.step(head, 0.f, head, Vec3{0.f, 50.f, 1.7f}, &you, t);
        CHECK(l1.on && l1.atYou);
        CHECK(sm.stats().eyeContacts == 1);

        // Sudden 70-degree snap to the left (-X) in 50 ms -> yaw velocity clamp prevents instant snap!
        Look l2 = sm.step(head, 0.f, head, Vec3{-47.f, 17.f, 1.7f}, nullptr, t += 50);
        CHECK(l2.on && !l2.atYou);
        const Vec3 d2 = l2.at - head;
        const float yaw2 = std::atan2(-d2.x, d2.y);
        CHECK(yaw2 > 0.01f && yaw2 < 0.30f);  // smoothly moving toward ~1.22 rad, not snapped!

        // Converges over 1.2 s of 50 ms ticks
        Look lConv = l2;
        for (int i = 0; i < 24; ++i) lConv = sm.step(head, 0.f, head, Vec3{-47.f, 17.f, 1.7f}, nullptr, t += 50);
        const Vec3 dc = lConv.at - head;
        CHECK(std::fabs(std::atan2(-dc.x, dc.y) - 1.22f) < 0.15f);

        // Eye-contact hysteresis holds atYou for 350 ms when gaze drifts slightly off the partner
        Look lEye = sm.step(head, 0.f, head, Vec3{0.f, 50.f, 1.7f}, &you, t += 50);
        CHECK(lEye.atYou);
        Look lStick = sm.step(head, 0.f, head, Vec3{18.f, 45.f, 1.7f}, &you, t += 150);
        CHECK(lStick.on && lStick.atYou);  // held within 350 ms window
        Look lOff = sm.step(head, 0.f, head, Vec3{18.f, 45.f, 1.7f}, &you, t += 400);
        CHECK(lOff.on && !lOff.atYou);  // released after 350 ms

        // S5.3 aim yield resets smoother and increments counter
        sm.noteYieldToAim();
        CHECK(sm.stats().yieldedToAim == 1 && !sm.stats().active);
    }

    // 2. S2.8 SpeechSync: baseline ignore, rate limit, dedup ring, 35 m hearing range & wrap-safe timestamps.
    {
        SpeechSync sp;
        SpeechEvent ev{};
        const uint32_t t0 = 0xFFFFF800u;  // near uint32_t wraparound!

        // First observation sets baseline -> does not send pre-session line
        CHECK(!sp.observeLocal(0x11111111u, t0, ev));
        // Same context -> ignored
        CHECK(!sp.observeLocal(0x11111111u, t0 + 500u, ev));
        // New context -> sent!
        CHECK(sp.observeLocal(0x22222222u, t0 + 1000u, ev));
        CHECK(ev.context == 0x22222222u && sp.stats().sent == 1);

        // Too fast (< 1200 ms gap) -> rate-limited
        CHECK(!sp.observeLocal(0x33333333u, t0 + 1500u, ev));
        CHECK(sp.stats().rateLimited == 1);

        // After gap -> sent cleanly across uint32_t wraparound!
        CHECK(sp.observeLocal(0x44444444u, t0 + 2500u, ev));
        CHECK(ev.context == 0x44444444u && sp.stats().sent == 2);

        // Wire round-trip on Ev::Speech = 12
        const auto wire = encodeEvent(ev);
        SpeechEvent dec{};
        CHECK(decodeEvent(wire, dec) && dec.context == 0x44444444u);

        // Receiver: > 35 m filtered out
        SpeechSync rx;
        CHECK(!rx.onRemote(dec, 42.f, 5000u));
        CHECK(rx.stats().rangeFiltered == 1);

        // Receiver: within 35 m accepted
        CHECK(rx.onRemote(dec, 12.f, 5000u));
        rx.noteReplayResult(true);
        CHECK(rx.stats().recv == 1 && rx.stats().played == 1);

        // Receiver: exact duplicate blocked by 16-entry dedup ring
        CHECK(!rx.onRemote(dec, 12.f, 6500u));
        CHECK(rx.stats().dupesBlocked == 1);

        // Receiver: flood within 800 ms rate-limited
        SpeechEvent ev2{0x55555555u, 5200u};
        CHECK(!rx.onRemote(ev2, 5.f, 5300u));
        CHECK(rx.stats().rateLimited == 1);

        // Test line trigger works anytime when enabled
        CHECK(sp.makeTestEvent(0x62739F6Cu, 9000u, ev));
        CHECK(ev.context == 0x62739F6Cu);
    }

    // 3. S8.1*: unpackStorySlot validates container structure + slotName + SHA-256 & S1.3* appendStoryCheck.
    {
        // Build a minimal valid SARC0001 StoryBytes blob
        Writer mw;
        auto putStr = [&](const char* s) {
            const uint32_t n = static_cast<uint32_t>(std::strlen(s));
            mw.u32(n);
            mw.put(reinterpret_cast<const uint8_t*>(s), n);
        };
        putStr("SARC0001");
        putStr("SARC0001");
        putStr("Save Game Data");
        putStr("Save Game Header");
        const auto mBytes = mw.bytes();
        const StoryBytes dataBytes{0x53, 0x41, 0x56, 0x45, 0x01, 0x02, 0x03, 0x04};
        const StoryBytes hdrBytes{0x48, 0x44, 0x52, 0x00};

        Writer blob;
        for (const StoryBytes* part : {&mBytes, &dataBytes, &hdrBytes}) {
            blob.u32(static_cast<uint32_t>(part->size()));
            blob.put(part->data(), part->size());
        }
        const StoryBytes good = blob.bytes();
        StorySlotParts parts{};
        CHECK(unpackStorySlot(good, parts));
        CHECK(parts.slotName == "SARC0001");
        CHECK(parts.data == dataBytes && parts.header == hdrBytes);
        CHECK(parts.sha256 != crypto::Hash{});

        // Corrupted / truncated / trailing byte must be rejected!
        StoryBytes trunc = good;
        trunc.pop_back();
        CHECK(!unpackStorySlot(trunc, parts));
        StoryBytes trail = good;
        trail.push_back(0xAA);
        CHECK(!unpackStorySlot(trail, parts));

        // S1.3* appendStoryCheck
        std::vector<Check> checks;
        appendStoryCheck(checks, true, true, 0x11223344ull, 0x11223344ull, false);
        CHECK(checks.size() == 1 && checks[0].kind == Check::Kind::Story && checks[0].fit == Fit::Same);
        checks.clear();
        appendStoryCheck(checks, true, false, 0x11223344ull, 0xAABBCCDDull, true);
        CHECK(checks.size() == 1 && checks[0].fit == Fit::Warn && !checks[0].diff.empty());
        CHECK(worst(checks) == Fit::Warn);
    }

    // 4. S8.5*: StorySwitchMode 3-way enum (Restore, Swap, Block) & wheelGuard default true.
    {
        MissionConfig mc{};
        CHECK(mc.wheelGuard == true);
        CHECK(mc.switchMode == StorySwitchMode::Block);
        CHECK(std::string(storySwitchModeName(StorySwitchMode::Block, true)) == "Solo-Wechsel blocken");
        CHECK(std::string(storySwitchModeName(StorySwitchMode::Restore, false)) == "Restore roles");
        CHECK(std::string(storySwitchModeName(StorySwitchMode::Swap, false)) == "Co-op role swap");
    }
}
