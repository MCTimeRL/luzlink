#include "luzlink/robbery.h"

static void testRobbery() {
    // 1. Reserved slot & 32-byte wire codec round-trip, bounds checks & 500x fuzzing.
    {
        static_assert(static_cast<uint8_t>(Ev::Robbery) == 23, "Ev::Robbery must use reserved slot 23");
        CHECK(evKindOf(static_cast<uint8_t>(Ev::Robbery)) == EvKind::Robbery);
        CHECK(std::string(evKindName(EvKind::Robbery)) == "Robbery");

        for (uint8_t op = 0; op <= static_cast<uint8_t>(RobberyOp::EscapeClear); ++op) {
            RobberyEvent ev;
            ev.op = static_cast<RobberyOp>(op);
            ev.flags = kRobFlagArmed | kRobFlagSplit5050;
            ev.seq = 50u + op;
            ev.robberyId = 1001;
            ev.targetNetId = 77;
            ev.amount = 1250;
            ev.progress = 65;
            ev.state = 2;
            ev.pos = {123.45f, -456.78f, 12.34f};
            const auto bytes = encodeEvent(ev);
            CHECK(bytes.size() == 32);
            RobberyEvent dec;
            CHECK(decodeEvent(bytes, dec));
            CHECK(dec.op == ev.op && dec.flags == ev.flags && dec.seq == ev.seq && dec.robberyId == ev.robberyId &&
                  dec.targetNetId == ev.targetNetId && dec.amount == ev.amount && dec.progress == ev.progress &&
                  dec.state == ev.state && near(dec.pos, ev.pos, kPosStep));
        }

        RobberyEvent sample;
        sample.op = RobberyOp::StoreState;
        sample.seq = 1;
        sample.robberyId = 1;
        sample.progress = 50;
        sample.state = static_cast<uint8_t>(RobberyPhase::Emptying);
        const auto validBytes = encodeEvent(sample);

        // Truncated & trailing byte checks.
        bool allShortFail = true;
        for (size_t n = 0; n < validBytes.size(); ++n) {
            std::vector<uint8_t> cut(validBytes.begin(), validBytes.begin() + n);
            RobberyEvent x;
            if (decodeEvent(cut, x)) allShortFail = false;
        }
        CHECK(allShortFail);
        auto extra = validBytes;
        extra.push_back(0);
        RobberyEvent tmp;
        CHECK(!decodeEvent(extra, tmp));

        // Invalid op, progress > 100, invalid flags, negative/overcap amount.
        auto badOp = validBytes;
        badOp[2] = 99;
        CHECK(!decodeEvent(badOp, tmp));
        auto badFlags = validBytes;
        badFlags[3] = 0xFF;
        CHECK(!decodeEvent(badFlags, tmp));
        auto badProg = validBytes;
        badProg[18] = 101;
        CHECK(!decodeEvent(badProg, tmp));

        uint32_t rng = 0x61626364u;
        for (int i = 0; i < 500; ++i) {
            rng = rng * 1664525u + 1013904223u;
            const size_t len = rng % 44;
            std::vector<uint8_t> junk(len);
            for (size_t k = 0; k < len; ++k) {
                rng = rng * 1664525u + 1013904223u;
                junk[k] = static_cast<uint8_t>(rng >> 24);
            }
            RobberyEvent x;
            if (decodeEvent(junk, x)) {
                CHECK(static_cast<uint8_t>(x.op) <= static_cast<uint8_t>(RobberyOp::EscapeClear));
                CHECK(x.amount >= 0 && x.amount <= kMaxLootPerClaim);
                CHECK((x.flags & ~kRobFlagValidMask) == 0);
            }
        }
    }

    // 2. S6.1 + S6.2 + S6.4 store robbery flow, 2-player speed-up, atomic 50/50 split & anti-double-loot.
    {
        RobberySync host(true), guest(false);
        RobberyConfig cfg;
        cfg.emptyDurationMs = 2000;
        cfg.splitMode = LootSplitMode::Split5050;
        host.configure(cfg);
        guest.configure(cfg);

        auto pump = [&](uint32_t now, bool coupledWanted, RobberyDrain* hOut, RobberyDrain* gOut) {
            const auto hd = host.tick(now, coupledWanted);
            const auto gd = guest.tick(now, coupledWanted);
            for (const auto& e : hd.outgoing) guest.onEvent(e, false, now);
            for (const auto& e : gd.outgoing) host.onEvent(e, true, now);
            if (hOut) *hOut = hd;
            if (gOut) *gOut = gd;
        };

        // Guest initiates threat in store interior 42 on clerk NetId 10.
        guest.onLocalStoreThreat(10, 42, {100.f, 200.f, 10.f}, true, false, 600, 1000);
        RobberyDrain hd, gd;
        pump(1000, false, &hd, &gd);
        // Host processes guest threat on next tick -> starts Threatened & raises 2★ crime alarm!
        pump(1050, false, &hd, &gd);
        CHECK(host.phase() == RobberyPhase::Threatened || host.phase() == RobberyPhase::Emptying);
        CHECK(hd.crimeTrigger.active && hd.crimeTrigger.minStars == 2);
        CHECK(guest.phase() == RobberyPhase::Threatened || guest.phase() == RobberyPhase::Emptying);

        // Both players hold up the clerk -> reaches LootReady quickly.
        for (uint32_t t = 1150; t <= 3200; t += 150) {
            host.onLocalStoreThreat(10, 42, {100.f, 200.f, 10.f}, true, false, 600, t);
            guest.onLocalStoreThreat(10, 42, {100.f, 200.f, 10.f}, true, false, 600, t);
            pump(t, true, &hd, &gd);
            if (host.phase() == RobberyPhase::LootReady && guest.phase() == RobberyPhase::LootReady) break;
        }
        CHECK(host.phase() == RobberyPhase::LootReady);
        CHECK(guest.phase() == RobberyPhase::LootReady);

        // Guest claims the $600 cash prop (NetId 55) -> Host grants $300 to Guest & takes $300 split for Host!
        const uint32_t rid = guest.activeRobberyId();
        CHECK(guest.claimLoot(rid, 55, 600, {101.f, 200.f, 10.f}, false, 3300));
        pump(3300, true, &hd, &gd);
        pump(3350, true, &hd, &gd);
        CHECK(hd.cashDeltas.size() == 1 && hd.cashDeltas[0].amount == 300);
        CHECK(hd.removeLootProp && hd.removeLootPropId == 55);
        pump(3400, true, &hd, &gd);
        CHECK(gd.cashDeltas.size() == 1 && gd.cashDeltas[0].amount == 300);
        CHECK(host.stats().totalCashEarned == 300 && guest.stats().totalCashEarned == 300);
        CHECK(host.phase() == RobberyPhase::Escaping);

        // Duplicate claim on the same prop/robbery MUST be denied (zero double-loot).
        CHECK(!host.claimLoot(rid, 55, 600, {101.f, 200.f, 10.f}, false, 3500));
        CHECK(host.stats().lootClaimsDenied >= 1);

        // TakerKeepsAll & engineAlreadyCredited adjustment test.
        RobberySync host2(true);
        RobberyConfig cfg2 = cfg;
        cfg2.splitMode = LootSplitMode::Split5050;
        host2.configure(cfg2);
        CHECK(host2.claimLoot(99, 70, 500, {0, 0, 10}, true, 1000));
        const auto d2 = host2.tick(1000, false);
        // Engine already gave Host $500 -> local CashDelta must debit -$250 so Host nets $250 and Partner gets $250!
        CHECK(d2.cashDeltas.size() == 1 && d2.cashDeltas[0].amount == -250);
        CHECK(d2.outgoing.size() == 1 && d2.outgoing[0].op == RobberyOp::LootSplit && d2.outgoing[0].amount == 250);
    }

    // 3. S6.3 Hostage intimidation (non-owner -> owner -> HandsUp -> auto-release timeout).
    {
        RobberySync owner(true), peer(false);
        RobberyConfig cfg;
        cfg.hostageHoldMs = 2000;
        owner.configure(cfg);
        peer.configure(cfg);

        // Peer aims at owner's NPC (NetId 25) from 6 m away -> owner computes HandsUp & syncs back.
        peer.onLocalIntimidate(25, false, {10.f, 10.f, 5.f}, 6.f, true, false, 1000);
        auto pd = peer.tick(1000, false);
        CHECK(pd.outgoing.size() == 1 && pd.outgoing[0].op == RobberyOp::HostageIntimidate);
        CHECK(owner.onEvent(pd.outgoing[0], true, 1020));
        auto od = owner.tick(1020, false);
        CHECK(owner.hostageReactionOf(25) == HostageReaction::HandsUp);
        CHECK(od.hostageCommands.size() == 1 && od.hostageCommands[0].reaction == HostageReaction::HandsUp);
        CHECK(od.outgoing.size() == 1 && od.outgoing[0].op == RobberyOp::HostageReaction);
        CHECK(peer.onEvent(od.outgoing[0], false, 1040));
        CHECK(peer.hostageReactionOf(25) == HostageReaction::HandsUp);

        // After hostageHoldMs (2000 ms) without threat, owner releases hostage & notifies peer.
        od = owner.tick(3100, false);
        CHECK(!owner.isHostage(25));
        CHECK(od.hostageCommands.size() == 1 && od.hostageCommands[0].reaction == HostageReaction::Released);
        CHECK(od.outgoing.size() == 1 && peer.onEvent(od.outgoing[0], false, 3120));
        CHECK(!peer.isHostage(25));
    }

    // 4. S6.5 Hideout / disguise coupled escape: requires BOTH players covered+unseen, never just one.
    {
        RobberySync host(true), guest(false);
        RobberyConfig cfg;
        cfg.hideoutClearHoldMs = 1500;
        host.configure(cfg);
        guest.configure(cfg);

        // Host hides in interior while Guest is still spotted outside -> must NOT clear!
        host.updateEscapeCover(true, true, false, true, 1000);
        guest.updateEscapeCover(true, false, false, false, 1000);
        auto gd = guest.tick(1000, true);
        for (const auto& e : gd.outgoing) host.onEvent(e, false, 1020);
        auto hd = host.tick(3000, true);
        CHECK(!hd.triggerHideoutClear && !host.stats().bothHidden);

        // Now Guest switches to an undetected vehicle (disguised + unseen) -> after 1500 ms Host clears coupled chase!
        guest.updateEscapeCover(true, false, true, true, 3100);
        gd = guest.tick(3100, true);
        for (const auto& e : gd.outgoing) host.onEvent(e, false, 3120);
        hd = host.tick(3200, true);
        CHECK(host.stats().bothHidden && !hd.triggerHideoutClear);
        hd = host.tick(4800, true);
        CHECK(hd.triggerHideoutClear && host.stats().hideoutEscapes == 1);
    }

    // 5. uint32_t timer wrap-around.
    {
        RobberySync host(true);
        RobberyConfig cfg;
        cfg.hostageHoldMs = 500;
        host.configure(cfg);
        host.onLocalIntimidate(88, true, {0, 0, 10}, 5.f, true, false, 0xFFFFFF00u);
        auto d1 = host.tick(0xFFFFFF80u, false);
        CHECK(host.isHostage(88));
        auto d2 = host.tick(0x00000200u, false);
        CHECK(!host.isHostage(88) && d2.hostageCommands.size() == 1 &&
              d2.hostageCommands[0].reaction == HostageReaction::Released);
    }

    // 6. End-to-end 30%-loss encrypted Link + SimNet + TrafficLog CSV verification.
    {
        Link host, guest;
        TrafficLog hostLog, guestLog;
        hostLog.reset(0);
        guestLog.reset(0);
        host.setTrafficLog(&hostLog);
        guest.setTrafficLog(&guestLog);

        PeerInfo hp, gp;
        hp.session = 0x6001;
        gp.session = 0x6002;
        hp.version = gp.version = kLinkVersion;
        host.start(Link::Role::Host, 0, hp, 0);
        guest.start(Link::Role::Guest, 1, gp, 0);

        SimNet h2g({"loss30", 35, 20, 0.30f}, 61);
        SimNet g2h({"loss30", 35, 20, 0.30f}, 62);

        RobberySync hRob(true), gRob(false);
        RobberyConfig cfg;
        cfg.emptyDurationMs = 1200;
        cfg.hideoutClearHoldMs = 1000;
        hRob.configure(cfg);
        gRob.configure(cfg);

        bool lootClaimed = false, hideoutCleared = false;
        uint32_t csvRobIn = 0, csvRobOut = 0;

        for (uint32_t t = 0; t < 8000; t += 25) {
            host.tick(t);
            guest.tick(t);
            if (host.state() == Link::State::Connected && guest.state() == Link::State::Connected) {
                if (t >= 800 && t < 3500 && gRob.phase() != RobberyPhase::LootReady &&
                    gRob.phase() != RobberyPhase::Escaping) {
                    hRob.onLocalStoreThreat(10, 77, {50.f, 60.f, 10.f}, true, false, 800, t);
                    gRob.onLocalStoreThreat(10, 77, {50.f, 60.f, 10.f}, true, false, 800, t);
                }
                if (!lootClaimed && gRob.phase() == RobberyPhase::LootReady) {
                    lootClaimed = gRob.claimLoot(gRob.activeRobberyId(), 90, 800, {51.f, 60.f, 10.f}, false, t);
                }
                const bool escaping = hRob.phase() == RobberyPhase::Escaping || gRob.phase() == RobberyPhase::Escaping;
                if (escaping && t >= 4200) {
                    hRob.updateEscapeCover(true, true, false, true, t);
                    gRob.updateEscapeCover(true, false, true, true, t);
                }
                auto hd = hRob.tick(t, escaping);
                auto gd = gRob.tick(t, escaping);
                if (hd.triggerHideoutClear) hideoutCleared = true;
                for (const auto& e : hd.outgoing) host.post(encodeEvent(e));
                for (const auto& e : gd.outgoing) guest.post(encodeEvent(e));
            }
            host.flush(t);
            guest.flush(t);
            for (const auto& o : host.outbox()) h2g.send(t, o.data);
            for (const auto& o : guest.outbox()) g2h.send(t, o.data);
            host.outbox().clear();
            guest.outbox().clear();

            std::vector<uint8_t> pkt;
            while (h2g.receive(t, pkt)) guest.onPacket(1, pkt.data(), pkt.size(), t);
            while (g2h.receive(t, pkt)) host.onPacket(2, pkt.data(), pkt.size(), t);

            for (const auto& d : guest.inbox()) {
                RobberyEvent ev;
                if (d.event && decodeEvent(d.data, ev)) gRob.onEvent(ev, false, t);
            }
            guest.inbox().clear();
            for (const auto& d : host.inbox()) {
                RobberyEvent ev;
                if (d.event && decodeEvent(d.data, ev)) hRob.onEvent(ev, true, t);
            }
            host.inbox().clear();

            if (hostLog.advance(t, host.stats(), 1.f, SyncLevel::Ok))
                csvRobOut += hostLog.latest().evOut[static_cast<size_t>(EvKind::Robbery)].count;
            if (guestLog.advance(t, guest.stats(), 1.f, SyncLevel::Ok))
                csvRobIn += guestLog.latest().evIn[static_cast<size_t>(EvKind::Robbery)].count;
        }
        CHECK(lootClaimed);
        CHECK(hRob.stats().totalCashEarned == 400 && gRob.stats().totalCashEarned == 400);
        CHECK(hideoutCleared);
        CHECK(csvRobOut >= 3 && csvRobIn >= 3);
        const std::string hdr = TrafficLog::csvHeader();
        const std::string row = TrafficLog::csvRow(guestLog.latest());
        CHECK(hdr.find("ev_rob_in,ev_rob_out") != std::string::npos);
        CHECK(std::count(hdr.begin(), hdr.end(), ',') == std::count(row.begin(), row.end(), ','));
    }
}
