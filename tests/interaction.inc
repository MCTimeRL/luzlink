// S14: Native target-focus interaction engine, hold-timer/abort guards, keyboard/controller switching,
// rate limiter, bounds-checked Ev::Interaction (32) wire codec, CompanionBrain::setHold, TrafficLog CSV & SimNet 30% loss.
#include "luzlink/companion.h"
#include "luzlink/interaction.h"
#include "luzlink/viewport.h"

static void testInteraction() {
    using namespace luzlink;

    // 1. Wire codec roundtrip for all 7 ops (Greet..CallOver), bounds checks & deterministic junk fuzzing.
    {
        for (uint8_t op = 1; op <= 7; ++op) {
            InteractionEvent e;
            e.op = static_cast<InteractionOp>(op);
            e.flags = static_cast<uint8_t>(kIntFlagAccepted | kIntFlagHold);
            e.seq = 100u + op;
            e.emoteId = static_cast<uint8_t>(op + 1u);
            e.param = 0x12345678u + op;
            e.value = static_cast<uint16_t>(500u + op);
            const auto wire = encodeEvent(e);
            CHECK(wire.size() == 15u && wire.size() <= kInteractionWireMaxBytes);
            CHECK(eventKind(wire) == static_cast<uint8_t>(Ev::Interaction));
            InteractionEvent back;
            CHECK(decodeEvent(wire, back) && back == e);

            // Every truncated prefix fails cleanly.
            bool allTruncFail = true;
            for (size_t n = 0; n < wire.size(); ++n) {
                std::vector<uint8_t> cut(wire.begin(), wire.begin() + static_cast<std::ptrdiff_t>(n));
                InteractionEvent dummy;
                if (decodeEvent(cut, dummy)) allTruncFail = false;
            }
            CHECK(allTruncFail);

            // Trailing byte fails cleanly.
            auto extra = wire;
            extra.push_back(0xAAu);
            InteractionEvent dummy;
            CHECK(!decodeEvent(extra, dummy));
        }

        // Invalid op, invalid flag bits, zero seq, emoteId > 15 all rejected.
        InteractionEvent valid{InteractionOp::Greet, kIntFlagAccepted, 1u, 2u, 0xABCDu, 50u};
        auto bad = encodeEvent(valid);
        InteractionEvent out;
        bad[2] = 0;  // op=0
        CHECK(!decodeEvent(bad, out));
        bad[2] = 9;  // op=9
        CHECK(!decodeEvent(bad, out));
        bad = encodeEvent(valid);
        bad[3] = 0x80u;  // reserved flag bit
        CHECK(!decodeEvent(bad, out));
        bad = encodeEvent(valid);
        bad[4] = bad[5] = bad[6] = bad[7] = 0;  // seq=0
        CHECK(!decodeEvent(bad, out));
        bad = encodeEvent(valid);
        bad[8] = 20u;  // emoteId > 15
        CHECK(!decodeEvent(bad, out));

        // Deterministic junk fuzzing (0..64 bytes) never crashes.
        std::mt19937 rng(0x5141414Eu);
        for (size_t len = 0; len <= 64; ++len) {
            std::vector<uint8_t> junk(len);
            for (size_t i = 0; i < len; ++i) junk[i] = static_cast<uint8_t>(rng() & 0xFFu);
            if (len >= 2) {
                junk[0] = static_cast<uint8_t>(Msg::Event);
                junk[1] = static_cast<uint8_t>(Ev::Interaction);
            }
            InteractionEvent dummy;
            (void)decodeEvent(junk, dummy);
        }
        CHECK(true);
    }

    // 2. Context resolver (None, PedFoot, PedDowned, SharedVehicle, Companion), max 4 slots/page & page switch.
    {
        InteractionContextResolver res;
        InteractionConfig cfg;
        cfg.enabled = true;
        cfg.holdSwapMs = 700;
        cfg.holdReviveMs = 2000;
        cfg.maxRangeM = 18.0f;
        cfg.coupleActions = true;
        cfg.keepPillFallback = false;
        res.configure(cfg);

        InteractionInput in;
        in.inSession = true;
        in.connected = true;
        in.peerAlive = true;
        in.peerRole = 2;  // Jason
        in.distanceM = 2.0f;
        in.lookAngleDeg = 12.f;
        in.nativeFocus = true;
        in.localMedkits = 2;
        in.localArmourPacks = 1;
        in.peerIsCompanion = true;

        uint32_t t = 0xFFFFF000u;  // Near uint32_t rollover!
        CHECK(res.tick(in, t) == InteractionAction::None);
        CHECK(res.frame().visible && res.frame().context == InteractionContext::PedFoot);
        CHECK(res.frame().distanceBand == InteractionDistanceBand::Close);
        CHECK(res.frame().nativeFocus && res.frame().suppressHeadPill);
        CHECK(res.frame().targetTitle == "JASON");
        CHECK(res.frame().slots.size() == 4u && res.frame().slots.size() <= kInteractionMaxSlotsPerPage);
        // Close unarmed calm range: Kiss, Hold Hands, Swap Leads, More!
        CHECK(res.frame().slots[0].action == InteractionAction::Kiss);
        CHECK(res.frame().slots[1].action == InteractionAction::HoldHands);
        CHECK(res.frame().slots[2].action == InteractionAction::SwapLeads);
        CHECK(res.frame().slots[3].action == InteractionAction::NextPage);
        CHECK(res.frame().pageCount >= 2u);

        // InputKind switching Keyboard <-> Controller updates frame cleanly.
        in.inputKind = InputKind::Controller;
        res.tick(in, t += 30u);
        CHECK(res.frame().inputKind == InputKind::Controller && res.frame().slots[0].keyPad == "A" &&
              res.frame().slots[1].keyPad == "X" && res.frame().slots[2].keyPad == "Y");
        in.inputKind = InputKind::Keyboard;

        // Tap Slot 1 (G) -> HoldHands ON; top slot immediately becomes highlighted "Let go"!
        in.keyGivePressed = true;
        CHECK(res.tick(in, t += 400u) == InteractionAction::HoldHands);
        in.keyGivePressed = false;
        CHECK(res.holdingHands() && res.frame().holdingHands);
        CHECK(res.frame().slots[0].action == InteractionAction::HoldHands && res.frame().slots[0].highlight);

        // Auto-break guard: pulling out a weapon or moving > 3.8 m releases Hold Hands automatically!
        in.localSprinting = true;
        res.tick(in, t += 50u);
        CHECK(!res.holdingHands() && res.takeHoldHandsAutoBroken());
        in.localSprinting = false;
        res.tick(in, t += 50u);

        // Tap Slot 0 (Q) -> Kiss triggers cleanly & enters brief cooldown window!
        in.keyGreetPressed = true;
        CHECK(res.tick(in, t += 450u) == InteractionAction::Kiss);
        in.keyGreetPressed = false;
        CHECK(res.kissing(t) && res.frame().kissing);

        // Dynamic priority: partner low HP -> GiveMedkit jumps right to Slot 0 (highlighted)!
        in.peerHealthLow = true;
        res.tick(in, t += 50u);
        CHECK(res.frame().slots[0].action == InteractionAction::GiveMedkit && res.frame().slots[0].highlight);
        in.peerHealthLow = false;

        // Dynamic priority: active robbery -> RobberySignal jumps to Page 1 & hides calm romantic actions!
        in.inRobbery = true;
        res.tick(in, t += 50u);
        CHECK(res.frame().slots[0].action == InteractionAction::RobberySignal);
        in.inRobbery = false;

        // Mid-range (6 m) & Far-range (16 m) lock-on stay active (zero vanilla Talk/Taunt bleed!).
        in.distanceM = 6.0f;
        res.tick(in, t += 50u);
        CHECK(res.frame().visible && res.frame().distanceBand == InteractionDistanceBand::Mid);
        CHECK(res.frame().slots[0].action == InteractionAction::CallOver);
        in.distanceM = 16.0f;
        in.canFlyToPartner = true;
        res.tick(in, t += 50u);
        CHECK(res.frame().visible && res.frame().distanceBand == InteractionDistanceBand::Far);
        CHECK(res.frame().slots[0].action == InteractionAction::CallOver);
        CHECK(res.frame().slots[1].action == InteractionAction::SwapLeads);
        in.distanceM = 2.0f;
        in.canFlyToPartner = false;
        res.tick(in, t += 50u);

        // Page switch -> Companion context on page 2 (max 4 slots).
        in.keyPagePressed = true;
        res.tick(in, t += 400u);
        in.keyPagePressed = false;
        CHECK(res.frame().context == InteractionContext::Companion && res.frame().page == 1u);
        CHECK(res.frame().slots.size() <= kInteractionMaxSlotsPerPage);
        CHECK(res.stats().pageSwitches == 1u);

        // Toggle CompanionHold (H) -> holding=true.
        in.keyCompanionPressed = true;
        CHECK(res.tick(in, t += 400u) == InteractionAction::CompanionHold);
        in.keyCompanionPressed = false;
        CHECK(res.companionHolding());

        // Cycle back to Page 1 -> test Hold-Timer for SwapLeads (700 ms) + abort guards (Pause/Chat/F4/Distance).
        for (int guard = 0; guard < 6 && res.frame().page != 0u; ++guard) {
            in.keyPagePressed = true;
            res.tick(in, t += 400u);
            in.keyPagePressed = false;
        }
        CHECK(res.frame().page == 0u && res.frame().context == InteractionContext::PedFoot);

        in.keySwapHeld = true;
        for (int i = 0; i < 4; ++i) {
            CHECK(res.tick(in, t += 100u) == InteractionAction::None);
        }
        CHECK(res.frame().activeHoldAction == InteractionAction::SwapLeads && res.frame().activeHoldProgress > 0.4f);

        // Abort guard 1: F4 card opens -> immediately hides and aborts hold!
        in.cardOpen = true;
        CHECK(res.tick(in, t += 50u) == InteractionAction::None);
        CHECK(!res.frame().visible && res.frame().context == InteractionContext::None);
        CHECK(res.stats().holdsAborted == 1u);
        in.cardOpen = false;
        in.keySwapHeld = false;
        res.tick(in, t += 50u);

        // Abort guard 2: Distance > maxRangeM during hold -> aborts!
        in.keySwapHeld = true;
        res.tick(in, t += 100u);
        res.tick(in, t += 100u);
        in.nativeFocus = false;
        in.distanceM = 6.5f;
        CHECK(res.tick(in, t += 50u) == InteractionAction::None);
        CHECK(!res.frame().visible && res.stats().holdsAborted == 2u);
        in.distanceM = 2.0f;
        in.lookAngleDeg = 10.f;
        in.keySwapHeld = false;
        // Strictly NO unsolicited popup just from standing near / looking at partner without aiming (RMB/LT)!
        res.tick(in, t += 50u);
        CHECK(!res.frame().visible && res.frame().context == InteractionContext::None);

        // Lock-on (RMB / LT) active -> menu appears and completes 700 ms hold across uint32_t rollover (dt capped <= 0.1 s).
        in.nativeFocus = true;
        res.tick(in, t += 50u);
        CHECK(res.frame().visible && res.frame().context == InteractionContext::PedFoot);
        res.setNativePromptState(true, 2, true, true, true, true);
        CHECK(res.frame().vanillaPromptsSuppressed && res.frame().nativeMenuReplaced && res.stats().gxtHookActive);

        in.keySwapHeld = true;
        InteractionAction fired = InteractionAction::None;
        // Even with a huge 5000 ms frame hitch, dt caps at 0.1 s so one hitch can NEVER falsely complete 700 ms!
        CHECK(res.tick(in, t += 5000u) == InteractionAction::None);
        CHECK(res.frame().activeHoldProgress < 0.3f);
        for (int i = 0; i < 8 && fired == InteractionAction::None; ++i) {
            fired = res.tick(in, t += 100u);
        }
        CHECK(fired == InteractionAction::SwapLeads);
        in.keySwapHeld = false;
        res.tick(in, t += 50u);

        // Priority 1: PedDowned overrides everything (even without nativeFocus or gaze!).
        in.peerDowned = true;
        in.nativeFocus = false;
        in.lookAngleDeg = 170.f;
        in.distanceM = 2.2f;
        res.tick(in, t += 50u);
        CHECK(res.frame().visible && res.frame().context == InteractionContext::PedDowned);
        CHECK(res.frame().slots[0].action == InteractionAction::RevivePartner);
        in.peerDowned = false;

        // Priority 2: SharedVehicle context -> slim 1-line compactVehicleBar + DriverSwap + Lock + Ping.
        in.sameVehicle = true;
        in.localIsVehOwner = true;
        res.tick(in, t += 50u);
        CHECK(res.frame().visible && res.frame().context == InteractionContext::SharedVehicle &&
              res.frame().compactVehicleBar);
        CHECK(res.frame().slots[0].action == InteractionAction::DriverSwap);
        CHECK(res.frame().slots[1].action == InteractionAction::ToggleVehLock);
        CHECK(res.frame().slots[2].action == InteractionAction::VehHazardPing);

        // Pause and Chat guards suppress vehicle context too.
        in.paused = true;
        res.tick(in, t += 50u);
        CHECK(!res.frame().visible);
        in.paused = false;
        in.chatOpen = true;
        res.tick(in, t += 50u);
        CHECK(!res.frame().visible);
        in.chatOpen = false;
    }

    // 3. RateLimiter + remote Greet/CompanionHold/Ack + dedup + TrafficLog CSV ev_int_in/out.
    {
        InteractionContextResolver a, b;
        InteractionConfig cfg;
        a.configure(cfg);
        b.configure(cfg);

        InteractionEvent ev;
        uint32_t t = 0xFFFFFF00u;
        CHECK(a.makeOutgoing(InteractionOp::Greet, 0, 2, 0xCAFEBABEu, 0, t, ev));
        // Rapid tap within 350 ms rate-limited.
        InteractionEvent ev2;
        CHECK(!a.makeOutgoing(InteractionOp::Greet, 0, 2, 0, 0, t + 100u, ev2));
        CHECK(a.stats().rateLimited == 1u);

        // Remote receives Greet -> triggers gesture + Ack; duplicate seq ignored.
        InteractionRemoteResult rr;
        CHECK(b.onRemoteEvent(ev, t + 50u, rr) && rr.playGreetGesture && rr.greetVoiceContext == 0xCAFEBABEu &&
              rr.sendAck && rr.ackEvent.op == InteractionOp::Ack);
        CHECK(!b.onRemoteEvent(ev, t + 60u, rr));  // duplicate seq

        // CompanionHold remote toggles hold + auto-Ack.
        CHECK(a.makeOutgoing(InteractionOp::CompanionHold, kIntFlagHold, 0, 0, 1, t + 500u, ev2));
        CHECK(b.onRemoteEvent(ev2, t + 550u, rr) && rr.companionHoldChanged && rr.companionHoldValue && rr.sendAck);
        InteractionRemoteResult rrAck;
        CHECK(a.onRemoteEvent(rr.ackEvent, t + 600u, rrAck) && a.companionHolding());

        // S14 V2: Kiss, HoldHands & CallOver remote roundtrip + Ack!
        InteractionEvent evKiss, evHands, evCall;
        CHECK(a.makeOutgoing(InteractionOp::Kiss, 0, 5, 0x11223344u, 1, t + 1100u, evKiss));
        CHECK(b.onRemoteEvent(evKiss, t + 1120u, rr) && rr.playKiss && rr.sendAck && b.kissing(t + 1120u));
        CHECK(a.makeOutgoing(InteractionOp::HoldHands, kIntFlagHold, 6, 0, 1, t + 1600u, evHands));
        CHECK(b.onRemoteEvent(evHands, t + 1620u, rr) && rr.holdHandsChanged && rr.holdHandsValue && rr.sendAck &&
              b.holdingHands());
        CHECK(a.onRemoteEvent(rr.ackEvent, t + 1650u, rrAck) && a.holdingHands());
        CHECK(a.makeOutgoing(InteractionOp::CallOver, 0, 7, 0, 0, t + 2100u, evCall));
        CHECK(b.onRemoteEvent(evCall, t + 2120u, rr) && rr.callOverRequested && rr.playGreetGesture && rr.sendAck);

        // TrafficLog CSV includes ev_int_in,ev_int_out and counts Ev::Interaction (32).
        TrafficLog log;
        log.reset(1000);
        log.onEvent(true, static_cast<uint8_t>(Ev::Interaction), 15);
        log.onEvent(false, static_cast<uint8_t>(Ev::Interaction), 15);
        CHECK(log.advance(2000, Link::Stats{}, 1.f, SyncLevel::Ok));
        const std::string hdr = TrafficLog::csvHeader();
        const std::string row = TrafficLog::csvRow(log.history().back());
        CHECK(hdr.find("ev_int_in,ev_int_out") != std::string::npos);
        CHECK(log.history().back().evIn[static_cast<size_t>(EvKind::Interaction)].count == 1);
        CHECK(log.history().back().evOut[static_cast<size_t>(EvKind::Interaction)].count == 1);
        CHECK(row.find(",1,1") != std::string::npos);
    }

    // 4. CompanionBrain::setHold(true/false) pauses/resumes 20 m autonomous following.
    {
        CompanionBrain brain;
        CompanionConfig cc;
        cc.leashM = 20.f;
        brain.configure(cc);
        PedState peer;
        peer.pos = {0.f, 0.f, 10.f};
        brain.onPeerPed(peer, 1000);
        CompanionOutput out;
        brain.tick(1033, out);
        CHECK(brain.state() == CompanionState::Idle);

        // Command Hold -> move peer 40 m away -> companion MUST stay Idle at its original spot!
        brain.setHold(true);
        const Vec3 heldPos = brain.position();
        peer.pos = {40.f, 0.f, 10.f};
        brain.onPeerPed(peer, 1200);
        for (uint32_t ms = 1233; ms <= 2500; ms += 33) brain.tick(ms, out);
        CHECK(brain.isHolding() && brain.state() == CompanionState::Idle && near(brain.position(), heldPos, 0.05f));

        // Release Hold -> companion immediately transitions to Following!
        brain.setHold(false);
        brain.tick(2533, out);
        CHECK(!brain.isHolding() && brain.state() == CompanionState::Following);

        // S14 V2: CompanionBrain HoldHands walks side-by-side & CallOver brings companion within 2.3 m!
        brain.reset();
        peer.pos = {10.f, 10.f, 10.f};
        peer.heading = 0.f;
        brain.onPeerPed(peer, 3000);
        brain.tick(3033, out);
        brain.setHoldHands(true);
        CHECK(brain.isHoldingHands());
        for (uint32_t ms = 3066; ms <= 5500; ms += 33) {
            peer.pos.y += 0.04f;
            peer.vel = {0.f, 1.2f, 0.f};
            brain.onPeerPed(peer, ms);
            brain.tick(ms, out);
        }
        CHECK(brain.isHoldingHands() && length(brain.position() - peer.pos) < 1.3f);
        brain.setHoldHands(false);
        brain.triggerKiss(5600);
        for (uint32_t ms = 5633; ms <= 6800; ms += 33) brain.tick(ms, out);
        CHECK(length(brain.position() - peer.pos) < 1.1f);
        peer.pos = {22.f, 10.f, 10.f};
        peer.vel = {};
        brain.onPeerPed(peer, 8200);
        brain.callOver();
        for (uint32_t ms = 8233; ms <= 14000; ms += 33) brain.tick(ms, out);
        CHECK(length(brain.position() - peer.pos) < 2.6f);
    }

    // 5. Ev::Interaction (32) delivery over Link with 30% packet loss (Wire/SimNet).
    {
        Link host, guest;
        Wire w;
        w.loss = 0.30f;
        w.reorder = 0.15f;
        w.delay = 20;
        host.start(Link::Role::Host, 0, who(111, 1), 0);
        guest.start(Link::Role::Guest, kHostAddr, who(222, 2), 0);
        uint32_t now = 0;
        for (; now < 8000 && (host.state() != Link::State::Connected || guest.state() != Link::State::Connected); now += 16)
            frame(host, guest, w, now);
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        InteractionEvent sent{InteractionOp::CompanionHold, kIntFlagHold, 42u, 0u, 0u, 1u};
        CHECK(guest.post(encodeEvent(sent)));
        bool got = false;
        for (uint32_t end = now + 8000; now < end && !got; now += 16) {
            frame(host, guest, w, now);
            for (const auto& d : host.inbox()) {
                InteractionEvent rx;
                if (d.event && decodeEvent(d.data, rx) && rx == sent) got = true;
            }
            host.inbox().clear();
        }
        CHECK(got);
    }

    // 6. Zero-lag live viewport projection (grcViewport 0x04F1D350), entity sector coords (0x04DC3790) & UI fades.
    {
        // Entity packed sector coordinates (tile = 32.0 m): positive & negative sectors.
        const Vec3 p1 = unpackEntitySectorCoords(5.5f, -3.25f, 42.0f, 10, -4);
        CHECK(std::fabs(p1.x - 325.5f) < 1e-4f && std::fabs(p1.y - (-131.25f)) < 1e-4f && std::fabs(p1.z - 42.0f) < 1e-4f);

        // Construct identity A/B, simple perspective C (w_clip = z_world, x_ndc = x/z, y_ndc = y/z),
        // and screen window matrix D mapping NDC [-1,1] -> pixels [0..1920, 0..1080].
        auto setId = [](float m[16]) {
            for (int i = 0; i < 16; ++i) m[i] = 0.f;
            m[0] = m[5] = m[10] = m[15] = 1.f;
        };
        ViewportMatrices vm;
        setId(vm.a);
        setId(vm.b);
        for (int i = 0; i < 16; ++i) vm.c[i] = 0.f;
        vm.c[0] = 1.f;   // col 0: x_clip = x
        vm.c[5] = 1.f;   // col 1: y_clip = y
        vm.c[11] = 1.f;  // col 2: w_clip = z
        setId(vm.d);
        vm.d[0] = 960.f;    // col 0: x_px = 960*x + 960*w
        vm.d[5] = -540.f;   // col 1: y_px = -540*y + 540*w
        vm.d[12] = 960.f;   // col 3.x
        vm.d[13] = 540.f;   // col 3.y
        vm.d[15] = 1.f;     // col 3.w
        vm.resX = 1920.f;
        vm.resY = 1080.f;
        vm.valid = true;

        float nx = 0.f, ny = 0.f, cw = 0.f;
        // Center point (0, 0, 10) -> (0.5, 0.5).
        CHECK(projectWorldToScreen(vm, {0.f, 0.f, 10.f}, nx, ny, &cw));
        CHECK(std::fabs(nx - 0.5f) < 1e-4f && std::fabs(ny - 0.5f) < 1e-4f && std::fabs(cw - 10.f) < 1e-4f);
        // Right-up point (5, 5, 10) -> NDC (0.5, 0.5) -> norm (0.75, 0.25).
        CHECK(projectWorldToScreen(vm, {5.f, 5.f, 10.f}, nx, ny));
        CHECK(std::fabs(nx - 0.75f) < 1e-4f && std::fabs(ny - 0.25f) < 1e-4f);
        // Behind camera (z <= 0) -> rejected cleanly.
        CHECK(!projectWorldToScreen(vm, {0.f, 0.f, -5.f}, nx, ny));
        CHECK(!projectWorldToScreen(vm, {0.f, 0.f, 0.f}, nx, ny));
        // Off-screen point (20, 0, 10) -> NDC 2.0 -> norm 1.5 -> rejected cleanly.
        CHECK(!projectWorldToScreen(vm, {20.f, 0.f, 10.f}, nx, ny));
        // Invalid / NaN viewport rejected cleanly.
        vm.valid = false;
        CHECK(!projectWorldToScreen(vm, {0.f, 0.f, 10.f}, nx, ny));

        // Distance-adaptive overhead tag scale & smooth fade bounds.
        CHECK(std::fabs(overheadTagScale(3.f) - 1.0f) < 1e-4f);
        CHECK(overheadTagScale(24.f) < 1.0f && overheadTagScale(24.f) > 0.78f);
        CHECK(std::fabs(overheadTagScale(80.f) - 0.78f) < 1e-4f);
        float a = 0.f;
        a = smoothFadeStep(a, true, 0.09f, 0.18f, 0.15f);
        CHECK(std::fabs(a - 0.5f) < 1e-3f);
        a = smoothFadeStep(a, true, 5.0f, 0.18f, 0.15f);  // dt capped <= 0.1 s!
        CHECK(a > 0.99f && a <= 1.0f);
        a = smoothFadeStep(a, false, 0.075f, 0.18f, 0.15f);
        CHECK(std::fabs(a - 0.5f) < 1e-3f);
    }
}
