// S5.8 (Tod, Niederschlag, Wiederbeleben & Koop-Respawn) + S5.10 unit tests.
#include "luzlink/downed.h"

static void testDowned() {
    // 1. Wire codec: DownedEvent (30 B fixed) + validation + 256x junk fuzzing.
    {
        DownedEvent ev;
        ev.op = DownedOp::Downed;
        ev.flags = kDownFlagByPartner | kDownFlagInVehicle;
        ev.seq = 42;
        ev.bleedoutMs = 30000;
        ev.reviveHpPct = 50;
        ev.pos = {-512.25f, 1024.75f, 33.5f};
        ev.timeMs = 123456;

        auto bytes = encodeEvent(ev);
        CHECK(bytes.size() == 30);
        CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::Downed));
        DownedEvent dec;
        CHECK(decodeEvent(bytes, dec));
        CHECK(dec.op == DownedOp::Downed && dec.flags == ev.flags && dec.seq == 42 && dec.bleedoutMs == 30000 &&
              dec.reviveHpPct == 50 && near(dec.pos, ev.pos, 0.02f) && dec.timeMs == 123456);

        // All 7 ops round-trip cleanly.
        for (uint8_t op = 1; op <= 7; ++op) {
            DownedEvent o = ev;
            o.op = static_cast<DownedOp>(op);
            DownedEvent d;
            CHECK(decodeEvent(encodeEvent(o), d) && d.op == o.op);
        }

        // Truncation, trailing bytes, bad fields rejected.
        auto cut = bytes;
        cut.pop_back();
        CHECK(!decodeEvent(cut, dec));
        auto extra = bytes;
        extra.push_back(0);
        CHECK(!decodeEvent(extra, dec));
        auto bad = bytes;
        bad[2] = 0;  // op=0 invalid
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[2] = 8;  // op=8 invalid
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[3] = 0x80;  // invalid flag bit
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[4] = bad[5] = bad[6] = bad[7] = 0;  // seq=0 invalid
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[12] = 101;  // reviveHpPct > 100
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[13] = 1;  // reserved != 0
        CHECK(!decodeEvent(bad, dec));

        // 256x deterministic junk fuzzing.
        uint32_t seed = 0x58105810u;
        auto rnd = [&]() {
            seed = seed * 1664525u + 1013904223u;
            return seed;
        };
        for (int i = 0; i < 256; ++i) {
            const size_t len = rnd() % 48;
            std::vector<uint8_t> junk(len);
            for (size_t j = 0; j < len; ++j) junk[j] = static_cast<uint8_t>(rnd() >> 16);
            if (len >= 2) {
                junk[0] = static_cast<uint8_t>(Msg::Event);
                junk[1] = static_cast<uint8_t>(Ev::Downed);
            }
            (void)decodeEvent(junk, dec);
        }
        CHECK(true);
    }

    // 2. downedHpThreshold helper.
    CHECK(downedHpThreshold(0) == 15);
    CHECK(downedHpThreshold(100) == 15);
    CHECK(downedHpThreshold(200) == 20);
    CHECK(downedHpThreshold(500) == 30);

    // 3. Full revive flow: Downed -> ReviveStart (pauses bleedout) -> Cancel -> Re-start -> Complete -> Grace -> Alive.
    {
        DownedSync victim, rescuer;
        DownedConfig cfg;
        cfg.bleedoutMs = 30000;
        cfg.reviveHoldMs = 2000;
        cfg.graceMs = 2000;
        cfg.giveUpHoldMs = 1500;
        victim.configure(cfg);
        rescuer.configure(cfg);
        victim.reset(false, 1000);
        rescuer.reset(true, 1000);

        auto relay = [&](DownedSync& from, DownedSync& to, const DownedDrain& d, uint32_t t) {
            for (const auto& ev : d.outgoing) {
                DownedEvent dec;
                CHECK(decodeEvent(encodeEvent(ev), dec));
                to.onEvent(dec, t);
            }
            (void)from;
        };

        CHECK(victim.triggerLocalDown({10, 20, 1}, 1000, false, false, false));
        CHECK(victim.localPhase() == DownedPhase::Downed);
        auto vd = victim.tick(1000, false, false, 10.f, {10, 20, 1});
        CHECK(vd.actions.size() == 1 && vd.actions[0].kind == DownedActionKind::EnterDowned);
        CHECK(vd.outgoing.size() == 1 && vd.outgoing[0].op == DownedOp::Downed);
        relay(victim, rescuer, vd, 1010);
        // Duplicate delivery is ignored.
        rescuer.onEvent(vd.outgoing[0], 1015);
        CHECK(rescuer.stats().deduped == 1 && rescuer.peerPhase() == DownedPhase::Downed);

        // Rescuer walks within 1.5 m and holds E -> ReviveStart pauses victim bleedout!
        uint32_t t = 1100;
        auto rd = rescuer.tick(t, false, true, 1.5f, {11, 20, 1});
        CHECK(rescuer.localRevivingPeer() && rd.outgoing.size() == 1 && rd.outgoing[0].op == DownedOp::ReviveStart);
        relay(rescuer, victim, rd, t + 10);
        CHECK(victim.localPhase() == DownedPhase::BeingRevived);
        const uint32_t bleedBefore = victim.localBleedoutLeftMs();

        // Advance 1000 ms while reviving: bleedout stays paused!
        for (int i = 0; i < 10; ++i) {
            t += 100;
            victim.tick(t, false, false, 1.5f, {10, 20, 1});
            rescuer.tick(t, false, true, 1.5f, {11, 20, 1});
        }
        CHECK(victim.localBleedoutLeftMs() == bleedBefore);
        CHECK(rescuer.localReviveProgress() >= 0.45f && rescuer.localReviveProgress() <= 0.55f);

        // Rescuer lets go -> ReviveCancel -> bleedout resumes.
        t += 100;
        rd = rescuer.tick(t, false, false, 1.5f, {11, 20, 1});
        CHECK(!rescuer.localRevivingPeer() && rd.outgoing.size() == 1 && rd.outgoing[0].op == DownedOp::ReviveCancel);
        relay(rescuer, victim, rd, t);
        CHECK(victim.localPhase() == DownedPhase::Downed && rescuer.stats().revivesCancelled == 1);

        // Rescuer holds E for full 2000 ms -> ReviveComplete -> Victim stands up with 50% HP + Grace!
        t += 100;
        rd = rescuer.tick(t, false, true, 1.5f, {11, 20, 1});
        relay(rescuer, victim, rd, t);
        bool completed = false;
        bool sawStandUp = false;
        for (int i = 0; i < 25 && !completed; ++i) {
            t += 100;
            rd = rescuer.tick(t, false, true, 1.5f, {11, 20, 1});
            if (!rd.outgoing.empty() && rd.outgoing[0].op == DownedOp::ReviveComplete) {
                completed = true;
                relay(rescuer, victim, rd, t);
            }
            vd = victim.tick(t, false, false, 1.5f, {10, 20, 1});
            for (const auto& a : vd.actions)
                if (a.kind == DownedActionKind::StandUpRevived && a.hpPct == 50) sawStandUp = true;
        }
        CHECK(completed && rescuer.stats().revivesGiven == 1 && victim.stats().revivesReceived == 1);
        CHECK(victim.localPhase() == DownedPhase::Grace);
        CHECK(sawStandUp);

        // After 2000 ms Grace expires -> Alive.
        vd = victim.tick(t + 2050, false, false, 1.5f, {10, 20, 1});
        CHECK(victim.localPhase() == DownedPhase::Alive && !vd.actions.empty() &&
              vd.actions[0].kind == DownedActionKind::EndGrace);
    }

    // 4. Give-Up hold, Both-Down instant joint respawn, Bleedout wraparound, Instant-death fallback & Disconnect abort.
    {
        DownedSync a, b;
        DownedConfig cfg;
        cfg.bleedoutMs = 10000;
        cfg.giveUpHoldMs = 1000;
        a.configure(cfg);
        b.configure(cfg);
        a.reset(true, 100);
        b.reset(false, 100);

        // Give-Up hold.
        CHECK(a.triggerLocalDown({0, 0, 1}, 100, false, false, false));
        a.tick(100, false, false, 50.f, {0, 0, 1});
        uint32_t t = 100;
        bool gaveUp = false;
        for (int i = 0; i < 15 && !gaveUp; ++i) {
            t += 100;
            auto d = a.tick(t, true, false, 50.f, {0, 0, 1});
            for (const auto& act : d.actions)
                if (act.kind == DownedActionKind::CoopRespawn && act.useSkyCam && !act.bothDown) gaveUp = true;
        }
        CHECK(gaveUp && a.stats().giveUps == 1 && a.localPhase() == DownedPhase::Respawning);
        a.onRespawnCompleted(t + 500);
        CHECK(a.localPhase() == DownedPhase::Grace);
        a.tick(t + 3000, false, false, 50.f, {0, 0, 1});
        CHECK(a.localPhase() == DownedPhase::Alive);

        // Both-Down triggers immediate BothDownRespawn on both sides.
        a.reset(true, 0xFFFFF000u);
        b.reset(false, 0xFFFFF000u);
        CHECK(a.triggerLocalDown({1, 2, 3}, 0xFFFFF000u, false, false, false));
        auto da = a.tick(0xFFFFF000u, false, false, 10.f, {1, 2, 3});
        for (const auto& ev : da.outgoing) b.onEvent(ev, 0xFFFFF010u);
        CHECK(b.peerPhase() == DownedPhase::Downed);
        CHECK(b.triggerLocalDown({4, 5, 6}, 0xFFFFF050u, false, false, false));
        auto db = b.tick(0xFFFFF050u, false, false, 10.f, {4, 5, 6});
        CHECK(b.stats().bothDownRespawns == 1 && !db.outgoing.empty() &&
              db.outgoing[0].op == DownedOp::BothDownRespawn);
        for (const auto& ev : db.outgoing) a.onEvent(ev, 0xFFFFF060u);
        da = a.tick(0xFFFFF060u, false, false, 10.f, {1, 2, 3});
        CHECK(a.stats().bothDownRespawns == 1 && a.localPhase() == DownedPhase::Respawning);

        // Bleedout timeout across 32-bit timer wraparound (0xFFFFF800 -> 0x00002000).
        a.reset(true, 0xFFFFF800u);
        CHECK(a.triggerLocalDown({0, 0, 0}, 0xFFFFF800u, false, false, false));
        a.tick(0xFFFFF800u, false, false, 100.f, {});
        uint32_t tw = 0xFFFFF800u;
        bool bled = false;
        for (int i = 0; i < 60 && !bled; ++i) {
            tw += 200;
            auto d = a.tick(tw, false, false, 100.f, {});
            for (const auto& act : d.actions)
                if (act.kind == DownedActionKind::CoopRespawn) bled = true;
        }
        CHECK(bled && a.stats().bleedouts == 1);

        // Instant death fallback & disconnect abort.
        a.reset(true, 100);
        CHECK(a.triggerLocalDown({0, 0, 0}, 100, true, false, true));
        CHECK(a.stats().instantDeathFallbacks == 1 && a.localPhase() == DownedPhase::Respawning);
        a.reset(true, 200);
        CHECK(a.triggerLocalDown({0, 0, 0}, 200, false, false, false));
        a.cancelOnDisconnect(250);
        auto dc = a.tick(260, false, false, 10.f, {});
        bool aborted = false;
        for (const auto& act : dc.actions)
            if (act.kind == DownedActionKind::RestoreControlAbort) aborted = true;
        CHECK(aborted && a.localPhase() == DownedPhase::Alive);
    }

    // 5. Encrypted Link + SimNet (30% loss) + TrafficLog CSV alignment (ev_down_in,ev_down_out).
    {
        Link host, guest;
        TrafficLog hLog, gLog;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);
        const Addr hAddr = makeAddr(0x7F000001u, 27328);
        const Addr gAddr = makeAddr(0x7F000001u, 27329);
        host.start(Link::Role::Host, 0, who(111, 1), 0);
        guest.start(Link::Role::Guest, hAddr, who(222, 2), 0);
        const NetProfile loss30{"loss30", 25, 5, 0.30f, 0.f};
        SimNet g2h(loss30, 0x5811u), h2g(loss30, 0x5812u);

        auto pump = [&](uint32_t t) {
            host.tick(t);
            guest.tick(t);
            host.flush(t);
            guest.flush(t);
            for (auto& o : guest.outbox()) g2h.send(t, o.data);
            guest.outbox().clear();
            for (auto& o : host.outbox()) h2g.send(t, o.data);
            host.outbox().clear();
            std::vector<uint8_t> pkt;
            while (g2h.receive(t, pkt)) host.onPacket(gAddr, pkt.data(), pkt.size(), t);
            while (h2g.receive(t, pkt)) guest.onPacket(hAddr, pkt.data(), pkt.size(), t);
        };

        uint32_t now = 0;
        for (int i = 0; i < 120 && (host.state() != Link::State::Connected || guest.state() != Link::State::Connected);
             ++i)
            pump(now += 30);
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        DownedEvent downEv{DownedOp::Downed, 0, 1, 30000, 50, {50.f, 60.f, 10.f}, now};
        guest.post(encodeEvent(downEv));

        bool gotDown = false;
        for (int i = 0; i < 160 && !gotDown; ++i) {
            pump(now += 30);
            for (const auto& d : host.inbox()) {
                if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::Downed)) {
                    DownedEvent dec;
                    if (decodeEvent(d.data, dec) && dec.op == DownedOp::Downed && dec.bleedoutMs == 30000)
                        gotDown = true;
                }
            }
            host.inbox().clear();
        }
        CHECK(gotDown);
        CHECK(hLog.advance(now + 1200, host.stats(), 1.f, SyncLevel::Ok));
        CHECK(hLog.latest().evIn[static_cast<size_t>(EvKind::Downed)].count >= 1);

        const std::string csvH = TrafficLog::csvHeader();
        const std::string csvR = TrafficLog::csvRow(hLog.latest());
        CHECK(csvH.find("ev_down_in,ev_down_out") != std::string::npos);
        CHECK(std::count(csvH.begin(), csvH.end(), ',') == std::count(csvR.begin(), csvR.end(), ','));
    }
}
