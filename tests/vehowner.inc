// S4.9 & S4.10 unit tests: PersonalVehRecord serialization, Ev::VehicleAction sub-tags 15..18 codec,
// personal vehicle access control, NPC carjacking arbitration, 32-bit wraparound & 30% loss over SimNet.
#include "luzlink/vehowner.h"

static void testVehOwner() {
    // 1. Wire round-trip for every VehOwnerOp (15..18) + truncation/trailing/bounds/junk fuzz rejection.
    const VehOwnerEvent samples[] = {
        {VehOwnerOp::CarjackStart, 0, 12, 13, 101, 0, CarjackReaction::None},
        {VehOwnerOp::CarjackAck, kVehOwnFlagReportCrime, 12, 13, 101, 0, CarjackReaction::CopCombat},
        {VehOwnerOp::CarjackAck, kVehOwnFlagDenied, 12, 13, 102,
         static_cast<uint8_t>(CarjackDenyReason::PersonalLocked), CarjackReaction::None},
        {VehOwnerOp::PersonalVehSync, 0, 77, 0, 200, static_cast<uint8_t>(PersonalVehAccess::PassengerOnly),
         CarjackReaction::None},
        {VehOwnerOp::PersonalVehSync, 0, 0, 0, 201, static_cast<uint8_t>(PersonalVehAccess::Locked),
         CarjackReaction::None},
        {VehOwnerOp::PersonalVehDismiss, 0, 77, 0, 202, 0, CarjackReaction::None},
    };
    for (const auto& ev : samples) {
        const auto bytes = encodeEvent(ev);
        CHECK(bytes.size() == 16);
        CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::VehicleAction));

        VehOwnerEvent dec;
        CHECK(decodeEvent(bytes, dec));
        CHECK(dec.op == ev.op && dec.flags == ev.flags && dec.vehId == ev.vehId && dec.driverId == ev.driverId &&
              dec.seq == ev.seq && dec.param == ev.param && dec.reaction == ev.reaction);

        // Every truncated length must fail.
        bool truncFail = true;
        for (size_t n = 0; n < bytes.size(); ++n) {
            std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + static_cast<ptrdiff_t>(n));
            VehOwnerEvent x;
            if (decodeEvent(cut, x)) truncFail = false;
        }
        CHECK(truncFail);

        // Trailing garbage must fail.
        auto extra = bytes;
        extra.push_back(0x55);
        VehOwnerEvent x;
        CHECK(!decodeEvent(extra, x));
    }

    // Invalid field mutations & deterministic junk fuzzing.
    {
        const auto good = encodeEvent(samples[0]);
        VehOwnerEvent x;

        auto badOp = good;
        badOp[2] = 14;  // S4.5/S4.6 sub-tag must NOT decode as VehOwnerEvent
        CHECK(!decodeEvent(badOp, x));
        badOp[2] = 19;  // unallocated sub-tag
        CHECK(!decodeEvent(badOp, x));

        auto badFlags = good;
        badFlags[3] = 0x80;
        CHECK(!decodeEvent(badFlags, x));

        auto badVeh = good;
        badVeh[4] = badVeh[5] = 0;  // vehId == 0 forbidden on CarjackStart
        CHECK(!decodeEvent(badVeh, x));

        auto badParam = good;
        badParam[12] = 1;  // non-zero param forbidden on CarjackStart
        CHECK(!decodeEvent(badParam, x));

        auto badReact = good;
        badReact[13] = 4;  // out-of-range CarjackReaction
        CHECK(!decodeEvent(badReact, x));

        auto badRes0 = good;
        badRes0[14] = 1;
        CHECK(!decodeEvent(badRes0, x));

        auto badRes1 = good;
        badRes1[15] = 1;
        CHECK(!decodeEvent(badRes1, x));

        auto badAccess = encodeEvent(samples[3]);
        badAccess[12] = 3;  // > PersonalVehAccess::Locked
        CHECK(!decodeEvent(badAccess, x));

        uint32_t rng = 0x54910F00u;
        int acceptedJunk = 0;
        for (int i = 0; i < 256; ++i) {
            rng = rng * 1664525u + 1013904223u;
            const size_t len = 2 + (rng % 24);
            std::vector<uint8_t> pkt(len);
            pkt[0] = static_cast<uint8_t>(Msg::Event);
            pkt[1] = static_cast<uint8_t>(Ev::VehicleAction);
            for (size_t j = 2; j < len; ++j) {
                rng = rng * 1664525u + 1013904223u;
                pkt[j] = static_cast<uint8_t>(rng >> 24);
            }
            VehOwnerEvent out;
            if (decodeEvent(pkt, out)) acceptedJunk++;
        }
        CHECK(acceptedJunk == 0);
    }

    // 2. S4.9 PersonalVehRecord serialization, parsing, sanitization & Description round-trip (with kDescPersonalVehicle).
    {
        PersonalVehRecord rec;
        rec.model = 0x17E47FD641C94862ull;
        rec.baseItem = 0xAABBCCDDu;
        rec.dirt = 145;
        rec.windowTint = 2;
        rec.plateType = 0x11223344u;
        rec.plateText = "  vice06 ";
        rec.presetHash = 0x99887766u;
        rec.modItems = {0x3333u, 0u, 0x1111u, 0x3333u, 0x2222u};

        const Description d = rec.toDescription();
        CHECK((d.flags & kDescPersonalVehicle) != 0);
        CHECK((d.flags & kDescHasVehicleMods) != 0);
        CHECK((d.flags & kDescHasPlateText) != 0);
        CHECK(d.plateText == "VICE06");
        CHECK(d.presetHash == 0x99887766u);
        CHECK(d.modItems.size() == 3 && d.modItems[0] == 0x1111u && d.modItems[2] == 0x3333u);

        // Verify EntityMessage Create packet preserves kDescPersonalVehicle bit 7 over the wire!
        EntityMessage em;
        em.action = Life::Create;
        em.epoch = 1;
        em.desc = d;
        em.frame.id = 9;
        em.frame.model = d.model;
        em.frame.pos = {10.f, 20.f, 5.f};
        const auto wirePkt = entityPacket(em, true);
        EntityMessage emDec;
        CHECK(readEntity(wirePkt, true, emDec));
        CHECK((emDec.desc.flags & kDescPersonalVehicle) != 0);
        CHECK(emDec.desc.plateText == "VICE06");
        CHECK(emDec.desc.presetHash == 0x99887766u);
        CHECK(emDec.desc.modItems == d.modItems);

        // INI persistence round-trip.
        const std::string ini = serializePersonalVehRecord(rec);
        PersonalVehRecord parsed;
        CHECK(parsePersonalVehRecord(ini, parsed));
        CHECK(parsed == PersonalVehRecord::fromDescription(d));

        // Corrupt/oversized records rejected cleanly.
        PersonalVehRecord bad;
        CHECK(!parsePersonalVehRecord("", bad));
        CHECK(!parsePersonalVehRecord("dirt=999\nmodel=1\n", bad));
        CHECK(!parsePersonalVehRecord("model=0\n", bad));
        CHECK(!parsePersonalVehRecord("model=ZZZZ\n", bad));
        CHECK(!parsePersonalVehRecord("model=1234\nmods=NOTHEX\n", bad));
    }

    // 3. S4.9 Personal vehicle access enforcement (Everyone / PassengerOnly / Locked) + Dismiss.
    {
        VehOwnerSync owner, peer;
        owner.reset(1000);
        peer.reset(1000);

        owner.setLocalPersonalVehicle(88, PersonalVehAccess::PassengerOnly, 1000);
        CHECK(owner.ownPersonalBlocksTakeover(88));
        auto od = owner.tick(1000);
        CHECK(od.outgoing.size() == 1 && od.outgoing[0].op == VehOwnerOp::PersonalVehSync);

        peer.onEvent(od.outgoing[0], {}, 1020);
        auto pd = peer.tick(1020);
        CHECK(pd.peerPersonalChanged && pd.peerPersonalVeh == 88 &&
              pd.peerPersonalAccess == PersonalVehAccess::PassengerOnly);
        CHECK(peer.peerPersonalBlocksDriving(88) && !peer.peerPersonalLocked(88));
        // Attempting to carjack a PassengerOnly personal vehicle is blocked immediately on requester side.
        CHECK(!peer.startCarjack(88, 0, 1050));
        auto pdBlocked = peer.tick(1050);
        CHECK(pdBlocked.carjackDenied && pdBlocked.denyReason == CarjackDenyReason::PersonalLocked);

        // Escalate to Locked -> doors locked too.
        owner.setLocalAccess(PersonalVehAccess::Locked, 1200);
        auto od2 = owner.tick(1200);
        peer.onEvent(od2.outgoing[0], {}, 1220);
        peer.tick(1220);
        CHECK(peer.peerPersonalLocked(88) && peer.peerPersonalBlocksDriving(88));

        // Dismiss -> restrictions cleared.
        owner.dismissLocalPersonalVehicle(1400);
        auto od3 = owner.tick(1400);
        CHECK(od3.outgoing.size() == 1 && od3.outgoing[0].op == VehOwnerOp::PersonalVehDismiss);
        peer.onEvent(od3.outgoing[0], {}, 1420);
        peer.tick(1420);
        CHECK(peer.peerPersonalVeh() == 0 && !peer.peerPersonalBlocksDriving(88));
    }

    // 4. S4.10 NPC carjacking arbitration (Flee, Combat, CopCombat, Denies & 32-bit wraparound timers).
    {
        VehOwnerSync owner, thief;
        const uint32_t t0 = 0xFFFFF000u;
        owner.reset(t0);
        thief.reset(t0);

        // Civilian NPC carjack -> Flee + 1-star crime hook + yield grace window.
        CHECK(thief.startCarjack(50, 51, t0));
        CHECK(!thief.startCarjack(50, 51, t0 + 100));  // in-flight / cooldown
        auto td = thief.tick(t0);
        CHECK(td.outgoing.size() == 1 && td.outgoing[0].op == VehOwnerOp::CarjackStart);

        CarjackContext civCtx;
        civCtx.known = true;
        civCtx.mine = true;
        civCtx.hasNpcDriver = true;
        civCtx.driverNetId = 51;
        owner.onEvent(td.outgoing[0], civCtx, t0 + 30);
        auto od = owner.tick(t0 + 30);
        CHECK(od.ejectOrders.size() == 1 && od.ejectOrders[0].vehId == 50 && od.ejectOrders[0].driverId == 51 &&
              od.ejectOrders[0].reaction == CarjackReaction::Flee && od.ejectOrders[0].crimeStars == 1);
        CHECK(owner.isCarjackYielding(50, t0 + 30));
        CHECK(od.outgoing.size() == 1 && od.outgoing[0].op == VehOwnerOp::CarjackAck &&
              (od.outgoing[0].flags & kVehOwnFlagDenied) == 0);

        // Thief receives ack -> immediately triggers S3.1 ownership request.
        thief.onEvent(od.outgoing[0], {}, t0 + 60);
        auto tdAck = thief.tick(t0 + 60);
        CHECK(tdAck.requestOwnershipVeh == 50 && tdAck.thiefReaction == CarjackReaction::Flee);
        CHECK(thief.stats().carjacksCompleted == 1);

        // Yield grace window expires cleanly across 32-bit wraparound.
        const uint32_t afterWrap = t0 + 4700u;
        CHECK(timeDiff(afterWrap, t0) == 4700);
        owner.tick(afterWrap);
        CHECK(!owner.isCarjackYielding(50, afterWrap));

        // Police carjack -> CopCombat + 2-star crime hook.
        CHECK(thief.startCarjack(60, 61, afterWrap + 100));
        auto tdCop = thief.tick(afterWrap + 100);
        CarjackContext copCtx;
        copCtx.known = true;
        copCtx.mine = true;
        copCtx.hasNpcDriver = true;
        copCtx.driverIsCop = true;
        copCtx.vehicleIsPolice = true;
        copCtx.driverNetId = 61;
        owner.onEvent(tdCop.outgoing[0], copCtx, afterWrap + 130);
        auto odCop = owner.tick(afterWrap + 130);
        CHECK(odCop.ejectOrders.size() == 1 && odCop.ejectOrders[0].reaction == CarjackReaction::CopCombat &&
              odCop.ejectOrders[0].crimeStars == 2);
        thief.onEvent(odCop.outgoing[0], {}, afterWrap + 160);
        thief.tick(afterWrap + 160);

        // Protected denials: MissionPinned & PlayerDriver.
        CHECK(thief.startCarjack(70, 71, afterWrap + 1200));
        auto tdMis = thief.tick(afterWrap + 1200);
        CarjackContext misCtx;
        misCtx.known = true;
        misCtx.mine = true;
        misCtx.pinned = true;
        misCtx.hasNpcDriver = true;
        owner.onEvent(tdMis.outgoing[0], misCtx, afterWrap + 1220);
        auto odMis = owner.tick(afterWrap + 1220);
        thief.onEvent(odMis.outgoing[0], {}, afterWrap + 1240);
        auto tdMisRes = thief.tick(afterWrap + 1240);
        CHECK(tdMisRes.carjackDenied && tdMisRes.denyReason == CarjackDenyReason::MissionPinned);

        CHECK(thief.startCarjack(72, 0, afterWrap + 2200));
        auto tdPlr = thief.tick(afterWrap + 2200);
        CarjackContext plrCtx;
        plrCtx.known = true;
        plrCtx.mine = true;
        plrCtx.driverIsPlayer = true;
        owner.onEvent(tdPlr.outgoing[0], plrCtx, afterWrap + 2220);
        auto odPlr = owner.tick(afterWrap + 2220);
        thief.onEvent(odPlr.outgoing[0], {}, afterWrap + 2240);
        auto tdPlrRes = thief.tick(afterWrap + 2240);
        CHECK(tdPlrRes.carjackDenied && tdPlrRes.denyReason == CarjackDenyReason::PlayerDriver);

        // Request timeout if owner never replies.
        CHECK(thief.startCarjack(75, 0, afterWrap + 3200));
        thief.tick(afterWrap + 3200);
        auto tdTo = thief.tick(afterWrap + 7500);
        CHECK(tdTo.carjackTimedOut && !thief.carjackInFlight() && thief.stats().carjacksTimedOut == 1);
    }

    // 5. End-to-end delivery under 30% packet loss over encrypted Link + SimNet + TrafficLog CSV alignment.
    {
        Link host, guest;
        TrafficLog hLog, gLog;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);

        const Addr hAddr = makeAddr(0x7F000001u, 27388), gAddr = makeAddr(0x7F000001u, 27389);
        host.start(Link::Role::Host, 0, who(1, 1), 0);
        guest.start(Link::Role::Guest, hAddr, who(2, 2), 0);

        NetProfile lossy{"Loss30", 45, 15, 0.30f, 0.05f};
        SimNet toHost(lossy, 0x4910A1u), toGuest(lossy, 0x4910B2u);

        VehOwnerSync hSync, gSync;
        hSync.reset(0);
        gSync.reset(0);

        auto pump = [&](uint32_t t) {
            host.tick(t);
            guest.tick(t);
            host.flush(t);
            guest.flush(t);
            for (auto& o : host.outbox()) toGuest.send(t, o.data);
            host.outbox().clear();
            for (auto& o : guest.outbox()) toHost.send(t, o.data);
            guest.outbox().clear();
            std::vector<uint8_t> pkt;
            while (toHost.receive(t, pkt)) host.onPacket(gAddr, pkt.data(), pkt.size(), t);
            while (toGuest.receive(t, pkt)) guest.onPacket(hAddr, pkt.data(), pkt.size(), t);
        };

        for (uint32_t t = 0; t < 5000; t += 25) {
            pump(t);
            host.inbox().clear();
            guest.inbox().clear();
            if (host.state() == Link::State::Connected && guest.state() == Link::State::Connected) break;
        }
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        bool sentPersonal = false, sentCarjack = false, hostEjected = false, guestGotAck = false;
        CarjackContext hostCtx;
        hostCtx.known = true;
        hostCtx.mine = true;
        hostCtx.hasNpcDriver = true;
        hostCtx.driverArmed = true;
        hostCtx.driverNetId = 91;

        for (uint32_t t = 5000; t < 18000; t += 25) {
            if (!sentPersonal) {
                gSync.setLocalPersonalVehicle(32770, PersonalVehAccess::PassengerOnly, t);
                sentPersonal = true;
            }
            if (!sentCarjack) {
                gSync.startCarjack(90, 91, t);
                sentCarjack = true;
            }
            auto gd = gSync.tick(t);
            for (const auto& ev : gd.outgoing) guest.post(encodeEvent(ev));
            if (gd.requestOwnershipVeh == 90 && gd.thiefReaction == CarjackReaction::Combat) guestGotAck = true;

            auto hd = hSync.tick(t);
            for (const auto& ev : hd.outgoing) host.post(encodeEvent(ev));
            if (!hd.ejectOrders.empty() && hd.ejectOrders[0].vehId == 90) hostEjected = true;

            pump(t);

            for (const auto& m : host.inbox()) {
                VehOwnerEvent ev;
                if (m.event && decodeEvent(m.data, ev)) hSync.onEvent(ev, hostCtx, t);
            }
            host.inbox().clear();
            for (const auto& m : guest.inbox()) {
                VehOwnerEvent ev;
                if (m.event && decodeEvent(m.data, ev)) gSync.onEvent(ev, {}, t);
            }
            guest.inbox().clear();
            hLog.advance(t, host.stats(), 1.f, SyncLevel::Ok);
            gLog.advance(t, guest.stats(), 1.f, SyncLevel::Ok);
            if (hostEjected && guestGotAck && hSync.peerPersonalVeh() == 32770) break;
        }

        CHECK(hostEjected && guestGotAck);
        CHECK(hSync.peerPersonalVeh() == 32770 && hSync.peerPersonalAccess() == PersonalVehAccess::PassengerOnly);

        hLog.advance(20000, host.stats(), 1.f, SyncLevel::Ok);
        CHECK(hLog.hasLatest());
        const std::string csvH = TrafficLog::csvHeader();
        const std::string csvR = TrafficLog::csvRow(hLog.latest());
        CHECK(csvH.find("ev_veh_in,ev_veh_out") != std::string::npos);
        CHECK(std::count(csvH.begin(), csvH.end(), ',') == std::count(csvR.begin(), csvR.end(), ','));
    }
}
