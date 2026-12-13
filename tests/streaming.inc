#include "luzlink/streaming.h"

static void testStreaming() {
    // 1. Wire codec round-trip + exact 26-byte size + Msg::FarPresence=14 / StateKey 9 / MsgKind::FarPresence.
    {
        static_assert(static_cast<uint8_t>(Msg::FarPresence) == 14, "Msg::FarPresence must use reserved slot 14");
        static_assert(kStateKeyFarPresence == 9, "FarPresence must use reserved StateKey 9");
        CHECK(msgKindOf(static_cast<uint8_t>(Msg::FarPresence)) == MsgKind::FarPresence);
        CHECK(std::string(msgKindName(MsgKind::FarPresence)) == "FarPresence");

        FarPresenceState fp;
        fp.timeMs = 456789;
        fp.pos = {-4200.25f, 3800.75f, 45.5f};
        fp.heading = 2.345f;
        fp.speed = 42.75f;
        fp.interiorId = 0x00023456u;
        fp.flags = kFarFlagInVehicle | kFarFlagInInterior | kFarFlagFarMode;

        Writer w;
        encode(fp, w);
        const auto& bytes = w.bytes();
        CHECK(bytes.size() == 26);
        CHECK(peekType(bytes.data(), bytes.size()) == static_cast<uint8_t>(Msg::FarPresence));

        Reader r(bytes.data() + 1, bytes.size() - 1);
        FarPresenceState dec;
        CHECK(decode(r, dec));
        CHECK(dec.timeMs == fp.timeMs);
        CHECK(std::fabs(dec.pos.x - fp.pos.x) < 0.02f);
        CHECK(std::fabs(dec.pos.y - fp.pos.y) < 0.02f);
        CHECK(std::fabs(dec.pos.z - fp.pos.z) < 0.02f);
        CHECK(std::fabs(dec.heading - fp.heading) < 0.002f);
        CHECK(std::fabs(dec.speed - fp.speed) < 0.02f);
        CHECK(dec.interiorId == fp.interiorId);
        CHECK(dec.flags == fp.flags);

        // Truncated (every prefix) & trailing garbage rejected.
        for (size_t cut = 0; cut < bytes.size() - 1; ++cut) {
            Reader shortR(bytes.data() + 1, cut);
            FarPresenceState bad;
            CHECK(!decode(shortR, bad));
        }
        auto extra = bytes;
        extra.push_back(0xFF);
        Reader extraR(extra.data() + 1, extra.size() - 1);
        FarPresenceState badExtra;
        CHECK(!decode(extraR, badExtra));

        // Invalid high flag bits (> 0x1F) rejected.
        auto badFlags = bytes;
        badFlags.back() = 0x40;
        Reader bfR(badFlags.data() + 1, badFlags.size() - 1);
        CHECK(!decode(bfR, badExtra));

        // Speed > 300 m/s (> 30000 raw u16) rejected.
        auto badSpeed = bytes;
        badSpeed[19] = 0xFF;
        badSpeed[20] = 0xFF;
        Reader bsR(badSpeed.data() + 1, badSpeed.size() - 1);
        CHECK(!decode(bsR, badExtra));

        // Deterministic 500-iteration junk fuzzing.
        uint32_t rng = 0x310FA001u;
        auto nextByte = [&]() {
            rng = rng * 1664525u + 1013904223u;
            return static_cast<uint8_t>(rng >> 24);
        };
        for (int i = 0; i < 500; ++i) {
            const size_t len = nextByte() % 48;
            std::vector<uint8_t> junk(len);
            for (size_t j = 0; j < len; ++j) junk[j] = nextByte();
            Reader jr(junk.data(), junk.size());
            FarPresenceState parsed;
            (void)decode(jr, parsed);
        }
        CHECK(true);
    }

    // 2. Hysteresis (280/320 m + 2 s hold), StreamingIn collision wait & timeout, outer-ring assist, SkyCam override.
    {
        StreamingController sc;
        StreamingConfig cfg;
        sc.configure(cfg);
        sc.reset();

        auto mkIn = [](uint32_t now, float dist, bool coll = false, bool sky = false) {
            StreamingInput in;
            in.now = now;
            in.connected = true;
            in.localPos = {0.f, 0.f, 10.f};
            in.hasPeerPos = true;
            in.peerPos = {dist, 0.f, 10.f};
            in.collisionLoaded = coll;
            in.skyCamActive = sky;
            return in;
        };

        // Close range (50 m): Near, no collision assist, no blip, no throttle.
        auto d = sc.tick(mkIn(1000, 50.f));
        CHECK(d.zone == StreamZone::Near && !d.parkPuppet && !d.requestCollision && !d.showFarBlip && !d.throttleNear &&
              !d.muteSyncMonitor);

        // Outer Near ring (150 m >= 100 m): still Near, requests collision at 5 Hz.
        d = sc.tick(mkIn(1100, 150.f));
        CHECK(d.zone == StreamZone::Near && d.requestCollision);
        d = sc.tick(mkIn(1200, 150.f));  // < 200 ms later -> throttled
        CHECK(!d.requestCollision);
        d = sc.tick(mkIn(1350, 150.f));  // >= 200 ms -> requests again
        CHECK(d.requestCollision);

        // Cross > 320 m: must hold for 2000 ms before entering Far (no flicker!).
        d = sc.tick(mkIn(2000, 350.f));
        CHECK(d.zone == StreamZone::Near && !d.parkPuppet);
        d = sc.tick(mkIn(3500, 350.f));
        CHECK(d.zone == StreamZone::Near && !d.parkPuppet);
        d = sc.tick(mkIn(4000, 350.f));
        CHECK(d.zone == StreamZone::Far && d.transitionChanged && d.parkPuppet && d.showFarBlip &&
              d.sendFarPresence && d.throttleNear && d.muteSyncMonitor);

        // Still in hysteresis band (300 m, between 280 and 320 m): stays Far!
        d = sc.tick(mkIn(4500, 300.f));
        CHECK(d.zone == StreamZone::Far && d.parkPuppet && !d.sendFarPresence);
        // 1 Hz FarPresence heartbeat fires at +1000 ms.
        d = sc.tick(mkIn(5000, 6000.f));
        CHECK(d.zone == StreamZone::Far && d.sendFarPresence && d.showFarBlip);

        // Return <= 280 m (260 m): enters StreamingIn, freezes for collision & requests collision immediately!
        d = sc.tick(mkIn(5200, 260.f, false));
        CHECK(d.zone == StreamZone::StreamingIn && d.transitionChanged && !d.parkPuppet && d.freezeForCollision &&
              d.requestCollision && !d.showFarBlip && !d.throttleNear && d.muteSyncMonitor);

        // Collision reports loaded -> transitions cleanly to Near!
        d = sc.tick(mkIn(5400, 250.f, true));
        CHECK(d.zone == StreamZone::Near && d.transitionChanged && !d.freezeForCollision && !d.muteSyncMonitor);
        CHECK(sc.stats(5400).streamInsCompleted == 1);

        // Go Far again, then return with collisionLoaded=false -> safety timeout (1500 ms) releases to Near!
        (void)sc.tick(mkIn(6000, 500.f));
        (void)sc.tick(mkIn(8000, 500.f));
        CHECK(sc.zone() == StreamZone::Far);
        (void)sc.tick(mkIn(8500, 200.f, false));
        CHECK(sc.zone() == StreamZone::StreamingIn);
        (void)sc.tick(mkIn(9500, 200.f, false));
        CHECK(sc.zone() == StreamZone::StreamingIn);
        d = sc.tick(mkIn(10000, 200.f, false));
        CHECK(d.zone == StreamZone::Near && !d.freezeForCollision);
        CHECK(sc.stats(10000).streamInTimeouts == 1);

        // SkyCam flight while 6 km away immediately forces StreamingIn & collision pre-load!
        (void)sc.tick(mkIn(11000, 6000.f));
        (void)sc.tick(mkIn(13000, 6000.f));
        CHECK(sc.zone() == StreamZone::Far);
        d = sc.tick(mkIn(13500, 6000.f, false, true));
        CHECK(d.zone == StreamZone::StreamingIn && d.requestCollision && !d.parkPuppet && !d.throttleNear);
    }

    // 3. uint32_t clock wrap-around + stale FarPresence rejection.
    {
        StreamingController sc;
        StreamingConfig cfg;
        cfg.hideHoldMs = 1000;
        cfg.collisionTimeoutMs = 800;
        sc.configure(cfg);
        sc.reset();

        const uint32_t t0 = 0xFFFFFC80u;  // 896 ms before wrap
        const uint32_t t1 = t0 + 1200u;   // wrapped past 0!
        const uint32_t t2 = t1 + 1100u;

        // Incoming FarPresence updates partner pos even without PedState; stale timestamp rejected.
        sc.onFarPresence({t1, {1000.f, 0.f, 10.f}, 1.f, 20.f, 42u, kFarFlagFarMode | kFarFlagInInterior}, t1);
        sc.onFarPresence({t0, {50.f, 0.f, 10.f}, 0.f, 0.f, 0u, 0}, t1 + 50);  // Older -> ignored!
        CHECK(sc.peerFarPresence().interiorId == 42u && sc.peerFarPresence().pos.x > 900.f);

        StreamingInput in;
        in.connected = true;
        in.localPos = {0.f, 0.f, 10.f};
        in.hasPeerPos = false;  // Falls back to peerFarPresence()!
        in.now = t0;
        CHECK(sc.tick(in).zone == StreamZone::Near);
        in.now = t1;
        CHECK(sc.tick(in).zone == StreamZone::Far);
        in.now = t2;
        CHECK(sc.tick(in).sendFarPresence);
    }

    // 4. Encrypted Link + 30% packet loss end-to-end with Msg::FarPresence (14, StateKey 9) + TrafficLog CSV.
    {
        Link host, guest;
        TrafficLog hLog, gLog;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);
        Wire net{0.30f, 0.05f, 0.05f, 35u, 31031u};

        host.start(Link::Role::Host, 0, who(721, 1), 0);
        guest.start(Link::Role::Guest, kHostAddr, who(722, 2), 0);

        StreamingController hStream, gStream;
        StreamingConfig cfg;
        cfg.hideHoldMs = 800;
        cfg.farSendMs = 500;
        hStream.configure(cfg);
        gStream.configure(cfg);
        hStream.reset();
        gStream.reset();

        bool guestEnteredFar = false, hostReceivedFar = false;
        for (uint32_t t = 0; t <= 9000; t += 25) {
            frame(host, guest, net, t);

            for (const auto& d : host.inbox()) {
                if (!d.event && peekType(d.data.data(), d.data.size()) == static_cast<uint8_t>(Msg::FarPresence)) {
                    Reader r(d.data.data() + 1, d.data.size() - 1);
                    FarPresenceState fp;
                    if (decode(r, fp)) {
                        hStream.onFarPresence(fp, t);
                        if (fp.interiorId == 777u) hostReceivedFar = true;
                    }
                }
            }
            host.inbox().clear();
            for (const auto& d : guest.inbox()) {
                if (!d.event && peekType(d.data.data(), d.data.size()) == static_cast<uint8_t>(Msg::FarPresence)) {
                    Reader r(d.data.data() + 1, d.data.size() - 1);
                    FarPresenceState fp;
                    if (decode(r, fp)) gStream.onFarPresence(fp, t);
                }
            }
            guest.inbox().clear();

            if (host.state() == Link::State::Connected && guest.state() == Link::State::Connected) {
                StreamingInput hi{t, true, false, false, {0.f, 0.f, 10.f}, true, {6000.f, 0.f, 10.f}, false};
                StreamingInput gi{t, true, false, false, {6000.f, 0.f, 10.f}, true, {0.f, 0.f, 10.f}, false};
                auto hd = hStream.tick(hi);
                auto gd = gStream.tick(gi);
                if (gd.zone == StreamZone::Far) guestEnteredFar = true;
                if (hd.sendFarPresence) {
                    Writer w;
                    encode(FarPresenceState{t, {0.f, 0.f, 10.f}, 0.5f, 0.f, 0u, kFarFlagFarMode}, w);
                    host.send(w.bytes(), priorityOf(Channel::World), kStateKeyFarPresence);
                }
                if (gd.sendFarPresence) {
                    Writer w;
                    encode(FarPresenceState{t, {6000.f, 0.f, 10.f}, 1.2f, 15.f, 777u, kFarFlagFarMode | kFarFlagInInterior},
                           w);
                    guest.send(w.bytes(), priorityOf(Channel::World), kStateKeyFarPresence);
                }
            }

            hLog.advance(t, host.stats(), 1.f, SyncLevel::Ok);
            gLog.advance(t, guest.stats(), 1.f, SyncLevel::Ok);
        }

        CHECK(guestEnteredFar);
        CHECK(hostReceivedFar);

        uint32_t gFarOut = 0, hFarIn = 0;
        for (const auto& s : gLog.history()) gFarOut += s.msgOut[static_cast<size_t>(MsgKind::FarPresence)].count;
        for (const auto& s : hLog.history()) hFarIn += s.msgIn[static_cast<size_t>(MsgKind::FarPresence)].count;
        CHECK(gFarOut >= 3 && hFarIn >= 2);

        const std::string csvH = TrafficLog::csvHeader();
        const std::string csvR = TrafficLog::csvRow(hLog.latest());
        CHECK(csvH.find("far_in,far_out") != std::string::npos);
        CHECK(std::count(csvH.begin(), csvH.end(), ',') == std::count(csvR.begin(), csvR.end(), ','));
    }
}
