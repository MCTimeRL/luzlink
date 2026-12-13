#include "luzlink/companion.h"

static void testCompanion() {
    // 1. 20 m leash hysteresis: stays Idle < 20 m without mirroring peer jumps/steps, follows >= 20 m, stops <= 3.2 m.
    {
        CompanionBrain bot;
        CompanionConfig cfg;
        cfg.leashM = 20.f;
        cfg.stopFollowM = 3.2f;
        bot.configure(cfg);

        PedState peer;
        peer.pos = {100.f, 200.f, 30.f};
        peer.heading = 0.f;
        peer.move = Move::Still;
        bot.onPeerPed(peer, 1000);

        CompanionOutput out;
        bot.tick(1033, out);
        CHECK(out.valid);
        CHECK(bot.state() == CompanionState::Idle);
        CHECK(out.ped.move == Move::Still);
        const Vec3 startPos = bot.position();

        // Peer jumps & walks around 12 m away (< 20 m): companion must stay calmly at its own spot!
        for (int i = 1; i <= 12; ++i) {
            peer.pos = {100.f + static_cast<float>(i), 200.f, 30.f};
            peer.move = (i % 2 == 0) ? Move::Jump : Move::Walk;
            bot.onPeerPed(peer, 1000u + i * 100u);
            out = {};
            bot.tick(1000u + i * 100u, out);
            CHECK(bot.state() == CompanionState::Idle);
            CHECK(out.ped.move == Move::Still);
            CHECK(near(bot.position(), startPos, 0.05f));
        }

        // Peer walks around a 90-degree corner with rising Z (stairs) up to ~28 m away -> triggers Following!
        uint32_t t = 2300;
        for (int i = 13; i <= 26; ++i) {
            peer.pos = {100.f + static_cast<float>(i), 200.f, 30.f};
            peer.move = Move::Run;
            bot.onPeerPed(peer, t);
            out = {};
            bot.tick(t, out);
            t += 100;
        }
        for (int j = 1; j <= 12; ++j) {
            peer.pos = {126.f, 200.f + static_cast<float>(j), 30.f + 0.25f * static_cast<float>(j)};
            peer.move = Move::Run;
            bot.onPeerPed(peer, t);
            out = {};
            bot.tick(t, out);
            t += 100;
        }
        CHECK(bot.state() == CompanionState::Following);
        CHECK(bot.stats().followStarts >= 1u);
        CHECK(bot.breadcrumbCount() >= 4u);

        // Let companion follow breadcrumbs until it settles cleanly within stopFollowM (3.2 m) with matching Z!
        bool sawRunOrSprint = false;
        bool sawWalkSlowdown = false;
        for (int step = 0; step < 300 && bot.state() == CompanionState::Following; ++step) {
            t += 50;
            out = {};
            bot.tick(t, out);
            if (out.ped.move == Move::Run || out.ped.move == Move::Sprint) sawRunOrSprint = true;
            if (out.ped.move == Move::Walk) sawWalkSlowdown = true;
        }
        CHECK(sawRunOrSprint);
        CHECK(sawWalkSlowdown);
        CHECK(bot.state() == CompanionState::Idle);
        CHECK(length(bot.position() - peer.pos) <= cfg.stopFollowM + 0.3f);
        // On the 0.25 m/m stairs the bot stops up to stopFollowM (3.2 m) behind, so up to 0.8 m lower.
        CHECK(std::fabs(bot.position().z - peer.pos.z) <= 0.25f * cfg.stopFollowM + 0.2f);
    }

    // 2. Swim follow & > 250 m emergency teleport catch-up.
    {
        CompanionBrain bot;
        PedState peer;
        peer.pos = {0.f, 0.f, 1.f};
        bot.onPeerPed(peer, 100);
        CompanionOutput out;
        bot.tick(133, out);

        peer.pos = {28.f, 0.f, 0.f};
        peer.move = Move::Swim;
        bot.onPeerPed(peer, 200);
        out = {};
        bot.tick(250, out);
        CHECK(bot.state() == CompanionState::Following);
        CHECK(out.ped.move == Move::Swim);

        // Extreme teleport > 250 m -> safe catch-up warp.
        peer.pos = {500.f, 500.f, 40.f};
        peer.move = Move::Still;
        bot.onPeerPed(peer, 300);
        out = {};
        bot.tick(350, out);
        CHECK(bot.stats().catchupWarps == 1u);
        CHECK(length(bot.position() - peer.pos) < 10.f);
    }

    // 3. Real S4.2 shared-vehicle ride cycle: SeatClaim -> SeatGrant -> Riding (sharedVehicle=true) -> S4.3 DriverSwap -> SeatRelease.
    {
        CompanionBrain bot;
        PedState peer;
        peer.pos = {50.f, 50.f, 10.f};
        bot.onPeerPed(peer, 1000);
        CompanionOutput out;
        bot.tick(1033, out);

        // Peer enters shared S3.1 vehicle NetId 42.
        peer.move = Move::Vehicle;
        peer.sharedVehicle = true;
        peer.vehicle = 42;
        peer.seat = 0;
        bot.onPeerPed(peer, 1100);
        out = {};
        bot.tick(1150, out);
        CHECK(bot.state() == CompanionState::ApproachingVehicle);
        CHECK(out.vehicleActions.size() == 1u);
        if (!out.vehicleActions.empty()) {
            CHECK(out.vehicleActions[0].kind == VehicleActionKind::SeatClaim);
            CHECK(out.vehicleActions[0].netId == 42u);
            CHECK((out.vehicleActions[0].flags & kVehActFallbackAny) != 0);
        }

        // Peer grants front passenger seat (seat = 0).
        VehicleActionEvent gr;
        gr.kind = VehicleActionKind::SeatGrant;
        gr.netId = 42;
        gr.seq = out.vehicleActions.empty() ? 1u : out.vehicleActions[0].seq;
        gr.seat = 0;
        CompanionOutput rxOut;
        bot.onVehicleAction(gr, 1200, rxOut);
        CHECK(bot.state() == CompanionState::RidingPassenger);
        CHECK(bot.stats().ridesJoined == 1u);

        // While riding: PedState carries sharedVehicle=true, vehicle=42, seat=1 (passenger+1), no ghost car.
        peer.pos = {80.f, 50.f, 10.f};
        peer.vel = {15.f, 0.f, 0.f};
        bot.onPeerPed(peer, 1300);
        out = {};
        bot.tick(1333, out);
        CHECK(out.ped.move == Move::Vehicle);
        CHECK(out.ped.sharedVehicle);
        CHECK(out.ped.vehicle == 42u);
        CHECK(out.ped.seat == 1u);

        // S4.3 DriverSwapAsk accepted cleanly.
        VehicleActionEvent sw;
        sw.kind = VehicleActionKind::DriverSwapAsk;
        sw.netId = 42;
        sw.seq = 7;
        CompanionOutput swOut;
        bot.onVehicleAction(sw, 1400, swOut);
        CHECK(swOut.vehicleActions.size() == 1u);
        if (!swOut.vehicleActions.empty())
            CHECK(swOut.vehicleActions[0].kind == VehicleActionKind::DriverSwapAccept);
        CHECK(bot.stats().driverSwapsAccepted == 1u);

        // Peer exits car -> companion waits ~600 ms then sends SeatRelease and steps out to Idle.
        peer.move = Move::Still;
        peer.sharedVehicle = false;
        peer.vehicle = 0;
        bot.onPeerPed(peer, 2000);
        out = {};
        bot.tick(2200, out);
        CHECK(bot.state() == CompanionState::RidingPassenger);  // still within 600 ms reaction window
        out = {};
        bot.tick(2850, out);  // 650 ms after 2200 -> sends SeatRelease
        CHECK(bot.state() == CompanionState::Idle);
        CHECK(out.vehicleActions.size() == 1u);
        if (!out.vehicleActions.empty())
            CHECK(out.vehicleActions[0].kind == VehicleActionKind::SeatRelease);
        CHECK(bot.stats().ridesExited == 1u);
    }

    // 4. S5.8 Auto-Revive (Downed -> Approach -> ReviveStart -> 2 s -> ReviveComplete) + S9.2 Interior mirror + --assist-combat.
    {
        CompanionBrain bot;
        CompanionConfig cfg;
        cfg.assistCombat = true;
        bot.configure(cfg);

        PedState peer;
        peer.pos = {200.f, 300.f, 20.f};
        bot.onPeerPed(peer, 5000);
        CompanionOutput out;
        bot.tick(5033, out);

        // S9.2 interior sync.
        PresenceEvent pe;
        pe.op = PresenceOp::InteriorEnter;
        pe.interiorId = 77;
        pe.roomKey = 0x1234u;
        bot.onPresenceEvent(pe, 5100);
        out = {};
        bot.tick(5150, out);
        CHECK(out.presenceEvents.size() == 1u);
        if (!out.presenceEvents.empty()) {
            CHECK(out.presenceEvents[0].op == PresenceOp::InteriorEnter);
            CHECK(out.presenceEvents[0].interiorId == 77);
        }

        // Optional --assist-combat fires when peer aims & shoots.
        CombatState cs;
        cs.weapon = 0x1B06D571u;
        cs.flags = kArmed | kAiming;
        cs.shots = 1;
        cs.aim = {220.f, 300.f, 21.f};
        bot.onPeerCombat(cs, 5200);
        out = {};
        bot.tick(5300, out);
        CHECK(out.emitCombat);
        CHECK((out.combat.flags & kAiming) != 0);
        CHECK(out.combat.shots >= 1u);
        CHECK(bot.stats().combatShots >= 1u);

        // S5.8 peer downed 8 m away -> companion rushes over, sends ReviveStart, holds 2000 ms, sends ReviveComplete!
        DownedEvent down;
        down.op = DownedOp::Downed;
        down.seq = 9;
        down.pos = {208.f, 300.f, 20.f};
        bot.onDownedEvent(down, 6000);

        bool sentStart = false, sentComplete = false;
        uint32_t t = 6050;
        for (int i = 0; i < 160 && !sentComplete; ++i, t += 50) {
            out = {};
            bot.tick(t, out);
            for (const auto& de : out.downedEvents) {
                if (de.op == DownedOp::ReviveStart && de.seq == 9) sentStart = true;
                if (de.op == DownedOp::ReviveComplete && de.seq == 9) sentComplete = true;
            }
        }
        CHECK(sentStart);
        CHECK(sentComplete);
        CHECK(bot.stats().revivesCompleted == 1u);
        CHECK(bot.state() == CompanionState::Idle);
    }
}
