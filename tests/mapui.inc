// S16: Dual Waypoints, Lossless Passenger Minimap Adoption, FollowPartner Live Tracking,
// Pause-Map Hover Resolver, bounds-checked Ev::MapUi (33) wire codec, TrafficLog CSV & SimNet 30% loss.
#include "luzlink/mapui.h"

static void testMapUi() {
    using namespace luzlink;

    // 1. Ev::MapUi (33) wire codec roundtrip, truncation, bounds checks, NaN/Inf & deterministic junk fuzzing.
    {
        for (uint8_t op = 1; op <= 3; ++op) {
            MapUiEvent e;
            e.op = static_cast<MapUiOp>(op);
            e.flags = static_cast<uint8_t>(kMapUiFlagActive | kMapUiFlagTracking);
            e.seq = 200u + op;
            e.pos = {1234.5f, -2345.25f, 42.5f};
            e.distM = static_cast<uint16_t>(1200u + op);
            const auto wire = encodeEvent(e);
            CHECK(wire.size() == kMapUiWireSize && wire.size() <= kMapUiWireMaxBytes);
            CHECK(eventKind(wire) == static_cast<uint8_t>(Ev::MapUi));
            MapUiEvent back;
            CHECK(decodeEvent(wire, back));
            CHECK(back.op == e.op && back.flags == e.flags && back.seq == e.seq && back.distM == e.distM);
            CHECK(near(back.pos, e.pos, 0.05f));

            // Every truncated prefix fails cleanly.
            bool allTruncFail = true;
            for (size_t n = 0; n < wire.size(); ++n) {
                std::vector<uint8_t> cut(wire.begin(), wire.begin() + static_cast<std::ptrdiff_t>(n));
                MapUiEvent dummy;
                if (decodeEvent(cut, dummy)) allTruncFail = false;
            }
            CHECK(allTruncFail);

            // Trailing byte fails cleanly.
            auto extra = wire;
            extra.push_back(0x55u);
            MapUiEvent dummy;
            CHECK(!decodeEvent(extra, dummy));
        }

        // Invalid op, reserved flags, zero seq, out-of-world pos rejected cleanly.
        MapUiEvent okEv{MapUiOp::WaypointSyncState, kMapUiFlagActive, 1u, {10.f, 20.f, 30.f}, 50u};
        auto bad = encodeEvent(okEv);
        MapUiEvent out;
        bad[2] = 0;
        CHECK(!decodeEvent(bad, out));
        bad[2] = 7;
        CHECK(!decodeEvent(bad, out));
        bad = encodeEvent(okEv);
        bad[3] = 0x80u;
        CHECK(!decodeEvent(bad, out));
        bad = encodeEvent(okEv);
        bad[4] = bad[5] = bad[6] = bad[7] = 0;
        CHECK(!decodeEvent(bad, out));

        // Raw out-of-world coordinate (90000 m > kWorldLimit) rejected on decode.
        Writer wf;
        wf.u8(static_cast<uint8_t>(Msg::Event));
        wf.u8(static_cast<uint8_t>(Ev::MapUi));
        wf.u8(static_cast<uint8_t>(MapUiOp::WaypointSyncState));
        wf.u8(kMapUiFlagActive);
        wf.u32(5u);
        wf.i32(static_cast<int32_t>(90000.0 / kPosStep));
        wf.i32(0);
        wf.i32(0);
        wf.u16(0);
        CHECK(!decodeEvent(wf.bytes(), out));

        // NaN/Inf on encode safely clamped to 0,0,0 (never UB).
        MapUiEvent nanEv{MapUiOp::WaypointSyncState, kMapUiFlagActive, 9u,
                         {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), 0.f}, 0u};
        CHECK(decodeEvent(encodeEvent(nanEv), out) && std::isfinite(out.pos.x) && std::isfinite(out.pos.y));

        // Deterministic junk fuzzing (0..64 bytes) never crashes.
        std::mt19937 rng(0x51605160u);
        for (size_t len = 0; len <= 64; ++len) {
            std::vector<uint8_t> junk(len);
            for (size_t i = 0; i < len; ++i) junk[i] = static_cast<uint8_t>(rng() & 0xFFu);
            if (len >= 2) {
                junk[0] = static_cast<uint8_t>(Msg::Event);
                junk[1] = static_cast<uint8_t>(Ev::MapUi);
            }
            MapUiEvent dummy;
            (void)decodeEvent(junk, dummy);
        }
        CHECK(true);
    }

    // 2. S16.1 Independent Dual Waypoints (own & peer never clobber each other).
    {
        MapUiEngine eng;
        MapUiConfig cfg;
        eng.configure(cfg);

        const Vec3 wpA{100.f, 200.f, 10.f};
        const Vec3 wpB{900.f, -400.f, 20.f};
        uint32_t t = 0xFFFFF000u;  // Near uint32_t wrap!

        MapUiInput in;
        in.connected = true;
        in.localValid = true;
        in.localPos = {0.f, 0.f, 10.f};
        in.localWpActive = true;
        in.localWpPos = wpA;

        auto act = eng.tick(in, t);
        CHECK(eng.hud().ownWpActive && near(eng.hud().ownWpPos, wpA, 0.1f));
        CHECK(!eng.hud().peerWpActive);
        CHECK(act.outgoingEvents.size() == 1u && act.outgoingEvents[0].op == MapUiOp::WaypointSyncState);

        // Peer sets waypoint B via legacy Ev::Comms (22) -> own waypoint A stays untouched!
        eng.onCommsPeerWaypoint(true, wpB, t += 100u);
        CHECK(eng.hud().peerWpActive && near(eng.hud().peerWpPos, wpB, 0.1f));
        CHECK(eng.hud().ownWpActive && near(eng.hud().ownWpPos, wpA, 0.1f));

        // Own waypoint cleared -> peer waypoint B stays untouched!
        in.localWpActive = false;
        act = eng.tick(in, t += 400u);
        CHECK(!eng.hud().ownWpActive && eng.hud().peerWpActive && near(eng.hud().peerWpPos, wpB, 0.1f));
    }

    // 3. S16.2 Lossless Passenger Minimap Adoption + Restore + Manual Override.
    {
        MapUiEngine eng;
        eng.configure(MapUiConfig{});
        const Vec3 wpA{150.f, 250.f, 10.f};
        const Vec3 wpB{1500.f, -600.f, 12.f};
        const Vec3 wpB2{2100.f, -900.f, 12.f};
        const Vec3 wpC{-800.f, 400.f, 15.f};
        uint32_t t = 1000u;

        // Player has own waypoint A, driver has waypoint B.
        eng.onCommsPeerWaypoint(true, wpB, t);
        MapUiInput in;
        in.connected = true;
        in.localValid = true;
        in.localPos = {0.f, 0.f, 10.f};
        in.localWpActive = true;
        in.localWpPos = wpA;
        (void)eng.tick(in, t += 300u);

        // Board driver's vehicle as passenger -> adopts B, saves A, suppresses echo!
        in.sameVehicle = true;
        in.localIsDriver = false;
        auto act = eng.tick(in, t += 300u);
        CHECK(act.setNativeWaypoint && near(act.targetWaypointPos, wpB, 0.1f));
        CHECK(act.suppressCommsEcho && act.outgoingEvents.empty());  // Zero echo!
        CHECK(eng.hud().passengerAdopted && eng.hud().savedOwnPaused);
        CHECK(eng.stats().passengerAdopts == 1u);

        // Reflect adopted waypoint B in local input; driver updates destination to B2 -> updates smoothly.
        in.localWpPos = wpB;
        eng.onCommsPeerWaypoint(true, wpB2, t += 500u);
        act = eng.tick(in, t += 100u);
        CHECK(act.setNativeWaypoint && near(act.targetWaypointPos, wpB2, 0.1f));
        in.localWpPos = wpB2;

        // Exit vehicle -> restores saved own waypoint A losslessly!
        in.sameVehicle = false;
        act = eng.tick(in, t += 1000u);
        CHECK(act.setNativeWaypoint && near(act.targetWaypointPos, wpA, 0.1f));
        CHECK(!eng.hud().passengerAdopted && !eng.hud().savedOwnPaused);
        CHECK(eng.stats().passengerRestores == 1u);

        // Second ride: manual passenger override C during ride is respected (never overwritten by B2!).
        in.localWpPos = wpA;
        in.sameVehicle = true;
        act = eng.tick(in, t += 500u);
        CHECK(act.setNativeWaypoint && near(act.targetWaypointPos, wpB2, 0.1f));
        in.localWpPos = wpC;  // Passenger explicitly places manual waypoint C after write grace!
        act = eng.tick(in, t += 1000u);
        CHECK(!act.setNativeWaypoint && !eng.hud().passengerAdopted && eng.stats().passengerManualOverrides == 1u);
        // Even if driver moves waypoint again, passenger's manual waypoint C is respected.
        eng.onCommsPeerWaypoint(true, wpB, t += 200u);
        act = eng.tick(in, t += 200u);
        CHECK(!act.setNativeWaypoint);
    }

    // 4. S16.3 FollowPartner Live Tracking (click Partner-Dot -> rate-limited pull -> arrival / manual stop) + Adopt Dot.
    {
        MapUiEngine eng;
        MapUiConfig cfg;
        cfg.followIntervalMs = 1000u;
        cfg.arriveDistM = 35.f;
        eng.configure(cfg);

        uint32_t t = 0xFFFFF800u;  // Crosses uint32_t wrap during tracking!
        const Vec3 p0{500.f, 0.f, 10.f};
        auto act = eng.triggerFollowPartner(true, p0, true, t);
        CHECK(act.setNativeWaypoint && near(act.targetWaypointPos, p0, 0.1f));
        CHECK(eng.hud().followActive && eng.stats().dotClicksPartner == 1u && eng.stats().followStarts == 1u);
        CHECK(act.outgoingEvents.size() == 1u && act.outgoingEvents[0].op == MapUiOp::FollowNotify);

        MapUiInput in;
        in.connected = true;
        in.localValid = true;
        in.localPos = {0.f, 0.f, 10.f};
        in.localWpActive = true;
        in.localWpPos = p0;
        in.partnerValid = true;

        // Partner moves 40 m after only 500 ms -> held by 1000 ms rate limit.
        in.partnerPos = {540.f, 0.f, 10.f};
        act = eng.tick(in, t + 500u);
        CHECK(!act.setNativeWaypoint && eng.hud().followActive);

        // After 1100 ms (across uint32_t wrap!) & >= 15 m movement -> pulls waypoint!
        act = eng.tick(in, t + 1100u);
        CHECK(act.setNativeWaypoint && near(act.targetWaypointPos, in.partnerPos, 0.1f));
        CHECK(eng.stats().followUpdates == 1u);
        in.localWpPos = in.partnerPos;

        // Arrive within 30 m (<= 35 m) -> auto-stops & clears waypoint!
        in.localPos = {515.f, 0.f, 10.f};
        act = eng.tick(in, t + 2000u);
        CHECK(act.clearNativeWaypoint && !eng.hud().followActive && eng.stats().followArrivals == 1u);

        // Start Follow again, then click Partner-Waypoint-Dot -> adopts static route and stops FollowPartner!
        eng.onCommsPeerWaypoint(true, {1200.f, 300.f, 15.f}, t + 2200u);
        (void)eng.triggerFollowPartner(true, {540.f, 0.f, 10.f}, false, t + 2400u);
        CHECK(eng.hud().followActive);
        act = eng.triggerAdoptPartnerWaypoint(true, t + 2500u);
        CHECK(act.setNativeWaypoint && near(act.targetWaypointPos, {1200.f, 300.f, 15.f}, 0.1f));
        CHECK(!eng.hud().followActive && eng.stats().dotClicksWaypoint == 1u);
    }

    // 5. S16.3 Pause-Map Hover Resolver (+0x4BC exact handle match & +0x430 cursor radius fallback).
    {
        PauseMapProbeSnapshot pr;
        pr.buildSupported = true;
        pr.probeOk = true;
        pr.mapOpen = true;
        pr.hoveredBlip = 101;
        CHECK(resolvePauseMapHover(pr, 101, 202, true, {100, 100, 0}, true, {500, 500, 0}) ==
              MapHoverTarget::PartnerDot);
        pr.hoveredBlip = 202;
        CHECK(resolvePauseMapHover(pr, 101, 202, true, {100, 100, 0}, true, {500, 500, 0}) ==
              MapHoverTarget::PartnerWaypointDot);

        // Radius fallback when hoveredBlip == -1.
        pr.hoveredBlip = -1;
        pr.cursorValid = true;
        pr.cursorWorld = {120.f, 115.f, 0.f};
        CHECK(resolvePauseMapHover(pr, 101, 202, true, {100, 100, 0}, true, {500, 500, 0}, 80.f) ==
              MapHoverTarget::PartnerDot);
        pr.cursorWorld = {510.f, 480.f, 0.f};
        CHECK(resolvePauseMapHover(pr, 101, 202, true, {100, 100, 0}, true, {500, 500, 0}, 80.f) ==
              MapHoverTarget::PartnerWaypointDot);
        pr.mapOpen = false;
        CHECK(resolvePauseMapHover(pr, 101, 202, true, {100, 100, 0}, true, {500, 500, 0}, 80.f) ==
              MapHoverTarget::None);
    }

    // 6. TrafficLog CSV ev_mapui_in,ev_mapui_out & 30% packet loss Link delivery.
    {
        TrafficLog log;
        log.reset(1000);
        log.onEvent(true, static_cast<uint8_t>(Ev::MapUi), kMapUiWireSize);
        log.onEvent(false, static_cast<uint8_t>(Ev::MapUi), kMapUiWireSize);
        CHECK(log.advance(2000, Link::Stats{}, 1.f, SyncLevel::Ok));
        const std::string hdr = TrafficLog::csvHeader();
        const std::string row = TrafficLog::csvRow(log.history().back());
        CHECK(hdr.find("ev_mapui_in,ev_mapui_out") != std::string::npos);
        CHECK(log.history().back().evIn[static_cast<size_t>(EvKind::MapUi)].count == 1u &&
              log.history().back().evOut[static_cast<size_t>(EvKind::MapUi)].count == 1u &&
              row.find(",1,1") != std::string::npos);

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

        MapUiEvent sent{MapUiOp::WaypointSyncState, kMapUiFlagActive, 77u, {420.5f, -880.25f, 15.f}, 960u};
        CHECK(guest.post(encodeEvent(sent)));
        bool got = false;
        for (uint32_t end = now + 8000; now < end && !got; now += 16) {
            frame(host, guest, w, now);
            for (const auto& d : host.inbox()) {
                MapUiEvent rx;
                if (d.event && decodeEvent(d.data, rx) && rx.seq == sent.seq && near(rx.pos, sent.pos, 0.05f)) got = true;
            }
            host.inbox().clear();
        }
        CHECK(got);
    }
}
