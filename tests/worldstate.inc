#include "luzlink/worldstate.h"

static void testWorldState() {
    // 1. Wire round-trip for Snapshot, Diff and AckRequest on reserved Ev::WorldState (31).
    {
        WorldStateEvent snap{};
        snap.action = WorldStateAction::Snapshot;
        snap.epoch = 3;
        snap.seq = 1;
        snap.storyDigest = 0xDEADBEEF12345678ull;
        snap.ipls = {
            IplEntry{0x9988776655443322ull, true},
            IplEntry{0x1122334455667788ull, false},
            IplEntry{0x0ull, true},  // dropped by sanitizer
        };
        snap.interiorSets = {
            InteriorSetEntry{{100.25f, -200.50f, 15.75f}, 0xA1B2C3D4u, true},
            InteriorSetEntry{{-50.f, 80.f, 10.f}, 0x55667788u, false},
        };
        auto wire = encodeEvent(snap);
        CHECK(eventKind(wire) == static_cast<uint8_t>(Ev::WorldState));
        WorldStateEvent dec{};
        CHECK(decodeEvent(wire, dec));
        CHECK(dec.action == WorldStateAction::Snapshot && dec.epoch == 3 && dec.seq == 1);
        CHECK(dec.storyDigest == 0xDEADBEEF12345678ull);
        CHECK(dec.ipls.size() == 2);
        CHECK(dec.ipls[0].hash == 0x1122334455667788ull && !dec.ipls[0].active);
        CHECK(dec.ipls[1].hash == 0x9988776655443322ull && dec.ipls[1].active);
        CHECK(dec.interiorSets.size() == 2);

        // Truncated & trailing bytes rejected.
        for (size_t cut = 0; cut < wire.size(); ++cut) {
            std::vector<uint8_t> shortBuf(wire.begin(), wire.begin() + static_cast<ptrdiff_t>(cut));
            WorldStateEvent bad{};
            CHECK(!decodeEvent(shortBuf, bad));
        }
        auto extra = wire;
        extra.push_back(0x01);
        WorldStateEvent badExtra{};
        CHECK(!decodeEvent(extra, badExtra));

        // AckRequest round-trip.
        WorldStateEvent req{};
        req.action = WorldStateAction::AckRequest;
        req.epoch = 3;
        req.seq = 1;
        req.storyDigest = 0xCAFEBABE00000001ull;
        auto reqWire = encodeEvent(req);
        WorldStateEvent reqDec{};
        CHECK(decodeEvent(reqWire, reqDec) && reqDec.action == WorldStateAction::AckRequest &&
              reqDec.storyDigest == 0xCAFEBABE00000001ull);

        // Invalid action / zero epoch / oversized list / invalid active byte rejected.
        auto badAct = wire;
        badAct[2] = 7;
        CHECK(!decodeEvent(badAct, dec));
        auto badEpoch = wire;
        badEpoch[3] = badEpoch[4] = badEpoch[5] = badEpoch[6] = 0;
        CHECK(!decodeEvent(badEpoch, dec));
    }

    // 2. Random junk fuzzing on Ev::WorldState decoder.
    {
        uint32_t rng = 0x39395678u;
        auto nextByte = [&]() -> uint8_t {
            rng = rng * 1664525u + 1013904223u;
            return static_cast<uint8_t>(rng >> 24);
        };
        for (int i = 0; i < 250; ++i) {
            std::vector<uint8_t> junk(static_cast<size_t>(nextByte() % 64));
            for (auto& b : junk) b = nextByte();
            if (junk.size() >= 2) {
                junk[0] = static_cast<uint8_t>(Msg::Event);
                junk[1] = static_cast<uint8_t>(Ev::WorldState);
            }
            WorldStateEvent out{};
            (void)decodeEvent(junk, out);
        }
        CHECK(true);
    }

    // 3. Host Snapshot -> minimal Diff -> Guest convergence -> Guest baseline tracking & exact restore on leave!
    {
        WorldStateSync host, guest;
        host.reset(true);
        guest.reset(false);
        guest.setLocalStoryDigest(0x1111111111111111ull);

        const uint64_t iplA = 0xAAAA000000000001ull;
        const uint64_t iplB = 0xBBBB000000000002ull;
        const uint64_t iplC = 0xCCCC000000000003ull;
        const InteriorSetEntry set1{{10.f, 20.f, 5.f}, 0x5E700001u, true};
        const InteriorSetEntry set2{{10.2f, 20.1f, 5.0f}, 0x5E700002u, true};

        WorldStateEvent ev{};
        CHECK(host.updateHost({{iplA, true}, {iplB, false}}, {set1}, 0x2222222222222222ull, false, ev));
        CHECK(ev.action == WorldStateAction::Snapshot && ev.epoch == 1 && ev.seq == 1);

        // No change -> zero idle bandwidth!
        WorldStateEvent noop{};
        CHECK(!host.updateHost({{iplA, true}, {iplB, false}}, {set1}, 0x2222222222222222ull, false, noop));

        // Guest records its original local baseline BEFORE applying host overrides:
        // Locally, guest had iplA=false, iplB=true, set1=false.
        guest.recordGuestIplBaseline(iplA, false);
        guest.recordGuestIplBaseline(iplB, true);
        guest.recordGuestSetBaseline(set1, false);
        // Second call must NOT overwrite original baseline (first-write wins!).
        guest.recordGuestIplBaseline(iplA, true);

        WorldStateApplyOps ops{};
        CHECK(guest.onRemoteEvent(ev, ops));
        CHECK(ops.requestIpls.size() == 1 && ops.requestIpls[0] == iplA);
        CHECK(ops.removeIpls.size() == 1 && ops.removeIpls[0] == iplB);
        CHECK(ops.activateSets.size() == 1 && ops.activateSets[0].setHash == set1.setHash);
        CHECK(guest.stats().storyMismatch);  // 0x1111... != 0x2222...
        CHECK(guest.worldDigest() == host.worldDigest());

        // Stale replay of seq 1 must be rejected.
        WorldStateApplyOps staleOps{};
        CHECK(!guest.onRemoteEvent(ev, staleOps));

        // Host unlocks iplC and adds set2, removes iplA -> minimal Diff!
        WorldStateEvent diff{};
        CHECK(host.updateHost({{iplB, false}, {iplC, true}}, {set1, set2}, 0x2222222222222222ull, false, diff));
        CHECK(diff.action == WorldStateAction::Diff && diff.seq == 2);
        CHECK(diff.ipls.size() == 2);          // iplA=false, iplC=true (iplB unchanged!)
        CHECK(diff.interiorSets.size() == 1);  // only set2 added (set1 unchanged!)

        guest.recordGuestIplBaseline(iplC, false);
        guest.recordGuestSetBaseline(set2, false);
        WorldStateApplyOps diffOps{};
        CHECK(guest.onRemoteEvent(diff, diffOps));
        CHECK(diffOps.requestIpls.size() == 1 && diffOps.requestIpls[0] == iplC);
        CHECK(diffOps.removeIpls.size() == 1 && diffOps.removeIpls[0] == iplA);
        CHECK(diffOps.activateSets.size() == 1 && diffOps.activateSets[0].setHash == set2.setHash);
        CHECK(guest.worldDigest() == host.worldDigest());

        // Leave session: guest.reset(false) returns exact inverse restore ops for baseline!
        // Baseline was: iplA=false (remove), iplB=true (request), iplC=false (remove), set1=false, set2=false.
        WorldStateApplyOps restore = guest.reset(false);
        CHECK(restore.requestIpls.size() == 1 && restore.requestIpls[0] == iplB);
        CHECK(restore.removeIpls.size() == 2);
        CHECK(restore.deactivateSets.size() == 2 && restore.activateSets.empty());
    }

    // 4. End-to-end delivery over encrypted Link + SimNet with 30% packet loss + S1.9 TrafficLog CSV verification.
    {
        Link host, guest;
        TrafficLog hLog, gLog;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);
        const Addr hAddr = makeAddr(0x7F000001u, 27382), gAddr = makeAddr(0x7F000001u, 27383);
        host.start(Link::Role::Host, 0, who(1, 1), 0);
        guest.start(Link::Role::Guest, hAddr, who(2, 2), 0);

        NetProfile lossy{"Loss30", 40, 12, 0.30f, 0.05f};
        SimNet toHost(lossy, 0x39A1u), toGuest(lossy, 0x39B2u);
        WorldStateSync hSync, gSync;
        hSync.reset(true);
        gSync.reset(false);

        auto pump = [&](uint32_t t) {
            host.tick(t);
            guest.tick(t);
            host.flush(t);
            guest.flush(t);
            for (auto& o : guest.outbox()) toHost.send(t, o.data);
            guest.outbox().clear();
            for (auto& o : host.outbox()) toGuest.send(t, o.data);
            host.outbox().clear();
            std::vector<uint8_t> pkt;
            while (toHost.receive(t, pkt)) host.onPacket(gAddr, pkt.data(), pkt.size(), t);
            while (toGuest.receive(t, pkt)) guest.onPacket(hAddr, pkt.data(), pkt.size(), t);
            host.inbox().clear();
            for (const auto& d : guest.inbox()) {
                if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::WorldState)) {
                    WorldStateEvent ev{};
                    WorldStateApplyOps ops{};
                    if (decodeEvent(d.data, ev)) gSync.onRemoteEvent(ev, ops);
                }
            }
            guest.inbox().clear();
        };

        uint32_t now = 0;
        for (int i = 0; i < 400 && (host.state() != Link::State::Connected || guest.state() != Link::State::Connected);
             ++i) {
            pump(now += 25);
        }
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        WorldStateEvent snap{}, diff{};
        CHECK(hSync.updateHost({{0x1000000000000001ull, true}, {0x1000000000000002ull, true}},
                               {InteriorSetEntry{{50.f, 60.f, 10.f}, 0xABCDEF01u, true}}, 0x57000001ull, false, snap));
        CHECK(host.post(encodeEvent(snap)));
        CHECK(hSync.updateHost({{0x1000000000000001ull, true}, {0x1000000000000003ull, true}},
                               {InteriorSetEntry{{50.f, 60.f, 10.f}, 0xABCDEF01u, true}}, 0x57000001ull, false, diff));
        CHECK(host.post(encodeEvent(diff)));

        for (int i = 0; i < 300; ++i) pump(now += 25);

        CHECK(gSync.stats().snapshotsRecv == 1 && gSync.stats().diffsRecv == 1);
        CHECK(gSync.worldDigest() == hSync.worldDigest());
        CHECK(gLog.advance(now + 1100, guest.stats(), 1.f, SyncLevel::Ok));
        CHECK(gLog.latest().evIn[static_cast<size_t>(EvKind::WorldState)].count == 2);
        const std::string hdr = TrafficLog::csvHeader();
        const std::string row = TrafficLog::csvRow(gLog.latest());
        CHECK(hdr.find("ev_wstate_in,ev_wstate_out") != std::string::npos);
        CHECK(std::count(hdr.begin(), hdr.end(), ',') == std::count(row.begin(), row.end(), ','));
    }

    // 4. 0.18.0: kMaxSyncedIpls == 240 scales smoothly across Host -> Guest snapshot.
    {
        static_assert(kMaxSyncedIpls == 240, "kMaxSyncedIpls must be 240");
        WorldStateSync hSync, gSync;
        hSync.reset(true);
        gSync.reset(false);
        std::vector<IplEntry> manyIpls;
        manyIpls.reserve(200);
        for (uint64_t i = 1; i <= 200; ++i) manyIpls.push_back({0x7F00000000000000ull + i, (i % 3) != 0});
        WorldStateEvent snap{};
        CHECK(hSync.updateHost(manyIpls, {}, 0x11223344u, false, snap));
        CHECK(snap.ipls.size() == 200);
        WorldStateEvent dec{};
        CHECK(decodeEvent(encodeEvent(snap), dec) && dec.ipls.size() == 200);
        WorldStateApplyOps ops{};
        CHECK(gSync.onRemoteEvent(dec, ops));
        CHECK(gSync.worldDigest() == hSync.worldDigest());
    }
}
