#include "luzlink/resync.h"

static void testResync() {
    // 1. Unified version 0.18.0 (0x001200).
    const uint32_t linkVer = kLinkVersion;
    CHECK(linkVer == 0x001200u);
    CHECK(versionText(linkVer) == "0.18.0");

    // 2. Ev::Resync (26) wire codec round-trip + junk/truncation fuzzing.
    {
        ResyncEvent in;
        in.op = ResyncOp::Request;
        in.mask = kResyncWorld | kResyncRoles | kResyncEntities;
        in.seq = 42;
        in.entitiesResent = 3;
        in.entitiesPruned = 1;
        in.entityIds = {1, 5, 0x8002u};
        const auto pkt = encodeEvent(in);
        CHECK(eventKind(pkt) == static_cast<uint8_t>(Ev::Resync));

        ResyncEvent out;
        CHECK(decodeEvent(pkt, out));
        CHECK(out.op == in.op);
        CHECK(out.mask == in.mask);
        CHECK(out.seq == in.seq);
        CHECK(out.entitiesResent == in.entitiesResent);
        CHECK(out.entitiesPruned == in.entitiesPruned);
        CHECK(out.entityIds == in.entityIds);

        // Truncated packets must always reject cleanly.
        for (size_t cut = 0; cut < pkt.size(); ++cut) {
            std::vector<uint8_t> shortPkt(pkt.begin(), pkt.begin() + cut);
            ResyncEvent bad;
            CHECK(!decodeEvent(shortPkt, bad));
        }
        // Trailing garbage byte must reject.
        auto extra = pkt;
        extra.push_back(0xAA);
        ResyncEvent bad;
        CHECK(!decodeEvent(extra, bad));
        // Invalid op (0 or 9) and out-of-range mask bits must reject.
        auto badOp = pkt;
        badOp[2] = 9;
        CHECK(!decodeEvent(badOp, bad));
        auto badMask = pkt;
        badMask[3] = 0x80u;
        CHECK(!decodeEvent(badMask, bad));
        // Zero entity ID inside list must reject.
        auto zeroId = pkt;
        zeroId[pkt.size() - 1] = 0;
        zeroId[pkt.size() - 2] = 0;
        CHECK(!decodeEvent(zeroId, bad));
    }

    // 3. ResyncController: 1 DESYNC check does NOT trigger, 2 consecutive 5 s DESYNC checks DO trigger,
    //    then 15 s cooldown prevents flooding; pause/flying suppresses trigger.
    {
        ResyncController rc;
        rc.reset(1000);
        SyncReport rep{};
        rep.level = SyncLevel::Desync;
        rep.weatherMismatch = true;
        rep.entityMismatch = true;
        rep.axes[static_cast<size_t>(SyncAxis::World)].level = SyncLevel::Desync;
        rep.axes[static_cast<size_t>(SyncAxis::Entities)].level = SyncLevel::Desync;

        ResyncEvent req;
        // Check #1 -> streak = 1, no trigger yet.
        rep.checksIn = 1;
        CHECK(!rc.onSyncReport(rep, 5000, false, false, {10, 20}, req));
        CHECK(rc.stats().consecutiveDesync == 1u);

        // Paused resets streak.
        CHECK(!rc.onSyncReport(rep, 6000, true, false, {10, 20}, req));
        CHECK(rc.stats().consecutiveDesync == 0u);

        // Two consecutive DESYNC checks (#2 and #3) -> triggers targeted Request!
        rep.checksIn = 2;
        CHECK(!rc.onSyncReport(rep, 10000, false, false, {10, 20}, req));
        rep.checksIn = 3;
        CHECK(rc.onSyncReport(rep, 15000, false, false, {10, 20}, req));
        CHECK(req.op == ResyncOp::Request);
        CHECK((req.mask & kResyncWorld) != 0);
        CHECK((req.mask & kResyncWorldState) != 0);
        CHECK((req.mask & kResyncEntities) != 0);
        CHECK((req.mask & kResyncRoles) == 0);
        CHECK(req.entityIds.size() == 2u);
        CHECK(rc.stats().autoTriggered == 1u);

        // Cooldown (15 s) blocks immediate re-trigger even on 2 more DESYNC checks.
        rep.checksIn = 4;
        CHECK(!rc.onSyncReport(rep, 20000, false, false, {10}, req));
        rep.checksIn = 5;
        CHECK(!rc.onSyncReport(rep, 25000, false, false, {10}, req));
        CHECK(rc.stats().autoTriggered == 1u);

        // After cooldown (>= 15000 + 15000 = 30000) triggers again cleanly.
        rep.checksIn = 6;
        CHECK(rc.onSyncReport(rep, 31000, false, false, {10}, req));
        CHECK(rc.stats().autoTriggered == 2u);

        // Manual F4 trigger works after 2 s manual cooldown.
        CHECK(!rc.requestManual(kResyncAll, 32000, {}, req));
        CHECK(rc.requestManual(kResyncAll, 33500, {5}, req));
        CHECK(req.mask == kResyncAll);
        CHECK(rc.stats().manualTriggered == 1u);
    }

    // 4. EntitySync delta resync + orphan pruning over real encrypted Link with 30% packet loss!
    {
        Link host, guest;
        const Addr aH = 0x7F0000010001ull, aG = 0x7F0000010002ull;
        PeerInfo hInfo, gInfo;
        hInfo.session = 1; hInfo.name = "host"; hInfo.version = kLinkVersion;
        gInfo.session = 2; gInfo.name = "guest"; gInfo.version = kLinkVersion;
        host.start(Link::Role::Host, 0, hInfo, 1000);
        guest.start(Link::Role::Guest, aH, gInfo, 1000);
        SimNet toHost(kNetProfiles[4], 0x51260001u);  // Poor (30% loss)
        SimNet toGuest(kNetProfiles[4], 0x51260002u);

        EntitySync hEnt(true), gEnt(false);
        Pacer pacer;
        uint32_t t = 1000;
        auto pump = [&](int steps) {
            for (int i = 0; i < steps; ++i, t += 25) {
                host.tick(t);
                guest.tick(t);
                host.flush(t);
                guest.flush(t);
                for (const auto& o : host.outbox()) toGuest.send(t, o.data);
                host.outbox().clear();
                for (const auto& o : guest.outbox()) toHost.send(t, o.data);
                guest.outbox().clear();
                std::vector<uint8_t> pkt;
                while (toHost.receive(t, pkt)) host.onPacket(aG, pkt.data(), pkt.size(), t);
                while (toGuest.receive(t, pkt)) guest.onPacket(aH, pkt.data(), pkt.size(), t);
                for (const auto& d : host.inbox()) {
                    if (d.event ? eventKind(d.data) == static_cast<uint8_t>(Ev::Entity)
                                : peekType(d.data.data(), d.data.size()) == static_cast<uint8_t>(Msg::Entity)) {
                        hEnt.receive(host, d, t);
                    } else if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::Resync)) {
                        ResyncEvent re;
                        if (decodeEvent(d.data, re) && re.op == ResyncOp::Request) {
                            const uint16_t resent = hEnt.resyncOwnedForPeer(host, re.entityIds);
                            ResyncEvent sum{ResyncOp::EntitySummary, kResyncEntities, re.seq, resent, 0,
                                            hEnt.visibleOwnedIds()};
                            host.post(encodeEvent(sum));
                        }
                    }
                }
                host.inbox().clear();
                for (const auto& d : guest.inbox()) {
                    if (d.event ? eventKind(d.data) == static_cast<uint8_t>(Ev::Entity)
                                : peekType(d.data.data(), d.data.size()) == static_cast<uint8_t>(Msg::Entity)) {
                        gEnt.receive(guest, d, t);
                    } else if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::Resync)) {
                        ResyncEvent re;
                        if (decodeEvent(d.data, re) && re.op == ResyncOp::EntitySummary) {
                            gEnt.pruneOrphanRemotes(re.entityIds);
                        }
                    }
                }
                guest.inbox().clear();
                if (host.state() == Link::State::Connected) hEnt.publish(host, pacer, {0, 0, 0}, t);
            }
        };

        pump(120);
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        // Host spawns 2 vehicles; guest receives both.
        Description vd;
        vd.kind = Thing::Vehicle;
        vd.model = 0x58B6592Cull;
        EntityFrame f1{}, f2{};
        f1.timeMs = t; f1.pos = {10.f, 0.f, 0.f};
        f2.timeMs = t; f2.pos = {20.f, 0.f, 0.f};
        const NetId c1 = hEnt.add(vd, f1, EntityPriority::Interacted);
        const NetId c2 = hEnt.add(vd, f2, EntityPriority::Interacted);
        CHECK(c1 != 0 && c2 != 0);
        pump(120);
        CHECK(gEnt.stats().remote == 2u);
        CHECK(hEnt.census() == gEnt.census());

        // Simulate desync: guest loses c2 locally -> census diverges!
        CHECK(gEnt.pruneOrphanRemotes({c1}) == 1u);
        CHECK(gEnt.stats().remote == 1u);
        CHECK(!(hEnt.census() == gEnt.census()));

        // Guest sends Ev::Resync Request over 30%-loss encrypted Link -> Host resends missing c2 + EntitySummary -> censuses match again!
        ResyncEvent req{ResyncOp::Request, kResyncEntities, 1, 0, 0, gEnt.visibleRemoteIds()};
        guest.post(encodeEvent(req));
        pump(160);
        CHECK(gEnt.stats().remote == 2u);
        CHECK(hEnt.census() == gEnt.census());
    }

    // 5. TrafficLog S1.9 CSV integration for Ev::Resync (26).
    {
        TrafficLog log;
        log.reset(1000);
        log.onEvent(true, static_cast<uint8_t>(Ev::Resync), 24);
        log.onEvent(false, static_cast<uint8_t>(Ev::Resync), 18);
        CHECK(log.advance(2100, Link::Stats{}, 1.f, SyncLevel::Ok));
        const std::string hdr = TrafficLog::csvHeader();
        CHECK(hdr.find("ev_resync_in,ev_resync_out") != std::string::npos);
        const auto& sec = log.latest();
        CHECK(sec.evIn[static_cast<size_t>(EvKind::Resync)].count == 1u);
        CHECK(sec.evOut[static_cast<size_t>(EvKind::Resync)].count == 1u);
    }
}
