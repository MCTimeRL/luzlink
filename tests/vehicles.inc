// S4.2 & S4.3 unit tests: Ev::VehicleAction wire codec, passenger seat arbitration, driver swap & SimNet loss.
#include "luzlink/vehicles.h"

static void testVehicles() {
    {
        Boarding b;
        const uint32_t t = 0xffffff00u;
        CHECK(Boarding::kTimeoutMs == 6000u);
        CHECK(b.step(1, 0, 2.99f, false, t) == BoardingStep::Start);
        CHECK(b.step(1, 0, 0, false, t + 3500) == BoardingStep::Wait);
        CHECK(b.step(1, 0, 0, false, t + 5999) == BoardingStep::Wait);
        CHECK(b.step(1, 0, 0, false, t + 6000) == BoardingStep::Warp);
        CHECK(b.step(1, 0, 0, false, 1) == BoardingStep::Start);
        CHECK(b.step(1, 0, 3, false, 2) == BoardingStep::Warp);
        CHECK(b.step(1, 1, 2, true, 3) == BoardingStep::Arrived);
        CHECK(b.step(1, -1, 0, false, 4) == BoardingStep::Warp);
        RadioSync radio;
        CHECK(radio.poll(1, t) && radio.change(1, 7, t));
        CHECK(!radio.poll(1, t + 249) && radio.poll(1, t + 250));
        CHECK(!radio.change(1, 7, t + 2999) && radio.change(1, 7, t + 3000));
        CHECK(radio.receive({1, UINT32_MAX, 8}, t) && !radio.receive({1, UINT32_MAX, 7}, t));
        CHECK(radio.receive({1, 1, 255}, t) && !radio.current(2, t) && radio.current(1, t + 6499));
        CHECK(!radio.current(1, t + 6500));
        RadioEvent rx;
        auto bytes = encodeEvent(radio.sent);
        CHECK(decodeEvent(bytes, rx) && rx.car == 1 && rx.station == 7 && rx.seq == 2);
        for (size_t i = 0; i < bytes.size(); ++i)
            CHECK(!decodeEvent(std::vector<uint8_t>(bytes.begin(), bytes.begin()+i), rx));
        bytes.push_back(1);
        CHECK(!decodeEvent(bytes, rx));
        CHECK(!decodeEvent(encodeEvent(RadioEvent{0x8000, 1, 0}), rx));
        CHECK(!decodeEvent(encodeEvent(RadioEvent{1, 0, 7}), rx));
        EntityMessage m{}, out{};
        m.action = Life::Create;
        m.epoch = 1;
        m.desc.kind = Thing::Vehicle;
        m.desc.model = 42;
        m.frame.id = 2;
        m.frame.tractor = 1;
        m.frame.vehFlags = kVehFlagTowed;
        EntitySync rig;
        CHECK(!rig.add(m.desc, m.frame));
        EntityFrame truck;
        truck.id = 1;
        CHECK(rig.add(m.desc, truck) == 1);
        CHECK(rig.add(m.desc, m.frame) == 2);
        CHECK(rig.update(2, m.frame, true) && !rig.find(2)->transferable);
        CHECK(anchoredPosition(m.frame, truck, {1,0,0}).x == 1.f);
        CHECK(anchoredPosition(m.frame, truck, {6,0,0}).x == 0.f);
        truck.tractor = 2;
        truck.vehFlags = kVehFlagTowed;
        CHECK(!rig.update(1, truck, true));
        CHECK(anchoredPosition(m.frame, truck, {1,0,0}).x == 0.f);
        CHECK(rig.update(2, {}, true) && rig.find(2)->transferable);
        for (int i = 0; i < 256; ++i) {
            std::vector<uint8_t> junk(10, static_cast<uint8_t>(i));
            CHECK(!decodeEvent(junk, rx));
        }
        for (bool event : {false,true}) {
            auto pkt = entityPacket(m, event);
            CHECK(readEntity(pkt, event, out) && out.frame.tractor == 1);
            pkt.back() = 0;
            pkt[pkt.size()-2] = 2;
            CHECK(!readEntity(pkt, event, out));
            pkt[pkt.size()-2] = 0;
            CHECK(!readEntity(pkt, event, out));
            pkt.pop_back();
            CHECK(!readEntity(pkt, event, out));
        }
    }
    // 1. Wire round-trip for every VehicleActionKind + bounds/junk/truncation rejection.
    for (uint8_t k = static_cast<uint8_t>(VehicleActionKind::SeatClaim);
         k <= static_cast<uint8_t>(VehicleActionKind::DriverSwapDeny); ++k) {
        VehicleActionEvent ev;
        ev.kind = static_cast<VehicleActionKind>(k);
        ev.flags = (k == static_cast<uint8_t>(VehicleActionKind::SeatClaim)) ? kVehActFallbackAny
                   : (k == static_cast<uint8_t>(VehicleActionKind::DriverSwapAccept))
                       ? static_cast<uint8_t>(kVehActAutoAccepted | kVehActKeepEngine)
                       : 0;
        ev.netId = static_cast<NetId>(42u + k);
        ev.seq = 17u + k;
        ev.seat = (k == static_cast<uint8_t>(VehicleActionKind::SeatDeny) ||
                   k == static_cast<uint8_t>(VehicleActionKind::DriverSwapDeny))
                      ? kSeatNone
                      : static_cast<int8_t>((k % 3) - 1);
        ev.altSeat = static_cast<int8_t>((k % 2) == 0 ? 0 : kSeatDriver);
        ev.reason = (k == static_cast<uint8_t>(VehicleActionKind::SeatDeny)) ? SeatDenyReason::DriverProtected
                    : (k == static_cast<uint8_t>(VehicleActionKind::DriverSwapDeny)) ? SeatDenyReason::SwapDeclined
                                                                                     : SeatDenyReason::None;

        const auto bytes = encodeEvent(ev);
        CHECK(bytes.size() == 14);
        CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::VehicleAction));

        VehicleActionEvent dec;
        CHECK(decodeEvent(bytes, dec));
        CHECK(dec.kind == ev.kind && dec.flags == ev.flags && dec.netId == ev.netId && dec.seq == ev.seq &&
              dec.seat == ev.seat && dec.altSeat == ev.altSeat && dec.reason == ev.reason);

        // Every truncated length must fail.
        bool truncFail = true;
        for (size_t n = 0; n < bytes.size(); ++n) {
            std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + static_cast<ptrdiff_t>(n));
            VehicleActionEvent x;
            if (decodeEvent(cut, x)) truncFail = false;
        }
        CHECK(truncFail);

        // Trailing garbage must fail.
        auto extra = bytes;
        extra.push_back(0xAA);
        VehicleActionEvent x;
        CHECK(!decodeEvent(extra, x));
    }

    // Invalid wire payloads: bad kind, stray flag bit, netId == 0, out-of-range seat, bad reason, non-zero reserved.
    {
        VehicleActionEvent base;
        base.kind = VehicleActionKind::SeatClaim;
        base.netId = 100;
        base.seat = 0;
        const auto good = encodeEvent(base);

        auto badKind = good;
        badKind[2] = 0;
        VehicleActionEvent x;
        CHECK(!decodeEvent(badKind, x));
        badKind[2] = 8;  // reserved S4.5/S4.6 sub-tag not decoded here
        CHECK(!decodeEvent(badKind, x));

        auto badFlags = good;
        badFlags[3] = 0x80;
        CHECK(!decodeEvent(badFlags, x));

        auto badNet = good;
        badNet[4] = badNet[5] = 0;
        CHECK(!decodeEvent(badNet, x));

        auto badSeat = good;
        badSeat[10] = static_cast<uint8_t>(static_cast<int8_t>(15));
        CHECK(!decodeEvent(badSeat, x));
        badSeat[10] = static_cast<uint8_t>(static_cast<int8_t>(-2));  // kSeatNone forbidden on SeatClaim
        CHECK(!decodeEvent(badSeat, x));

        auto badAlt = good;
        badAlt[11] = static_cast<uint8_t>(static_cast<int8_t>(-3));
        CHECK(!decodeEvent(badAlt, x));

        auto badReason = good;
        badReason[12] = 99;
        CHECK(!decodeEvent(badReason, x));

        auto badReserved = good;
        badReserved[13] = 1;
        CHECK(!decodeEvent(badReserved, x));

        // Deterministic junk fuzzing: 256 pseudo-random packets prefixed with [Msg::Event, Ev::VehicleAction].
        uint32_t rng = 0x54204311u;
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
            VehicleActionEvent out;
            if (decodeEvent(pkt, out)) acceptedJunk++;
        }
        CHECK(acceptedJunk == 0);
    }

    // 2. Seat bitmask & free passenger selection helpers.
    {
        CHECK(seatBit(kSeatDriver) == 0x0001u);
        CHECK(seatBit(0) == 0x0002u);
        CHECK(seatBit(1) == 0x0004u);
        CHECK(seatBit(14) == 0x8000u);
        CHECK(seatBit(kSeatNone) == 0u);
        CHECK(seatBit(15) == 0u);

        const uint16_t driverOnly = seatBit(kSeatDriver);
        CHECK(isDriverOccupied(driverOnly));
        CHECK(pickFreePassengerSeat(driverOnly, 3, 0) == 0);
        CHECK(pickFreePassengerSeat(driverOnly | seatBit(0), 3, 0) == 1);
        CHECK(pickFreePassengerSeat(driverOnly | seatBit(0) | seatBit(1), 3, 0) == 2);
        CHECK(pickFreePassengerSeat(driverOnly | seatBit(0) | seatBit(1) | seatBit(2), 3, 0) == kSeatNone);
        CHECK(pickFreePassengerSeat(driverOnly, 0, 0) == kSeatNone);  // single-seater
    }

    // 3. S4.2 Owner-authoritative seat arbitration, DriverProtected, fallback, release & wraparound TTL expiry.
    {
        VehicleSync owner, guest;
        const uint32_t t0 = 0xFFFFF000u;  // near 32-bit clock wraparound
        owner.reset(t0);
        guest.reset(t0);

        // Guest claims passenger seat 0 on a 4-seat car (maxPassengers=3) where Host sits in -1.
        int8_t chosen = kSeatNone;
        CHECK(guest.requestPassengerSeat(42, seatBit(kSeatDriver), 3, 0, t0, &chosen));
        CHECK(chosen == 0);
        // Immediate duplicate claim within cooldown is rate-limited.
        CHECK(!guest.requestPassengerSeat(42, seatBit(kSeatDriver), 3, 0, t0 + 100));

        auto gd = guest.tick(t0);
        CHECK(gd.outgoing.size() == 1 && gd.outgoing[0].kind == VehicleActionKind::SeatClaim &&
              gd.outgoing[0].seat == 0);

        VehicleSnapshot ownerSnap;
        ownerSnap.known = true;
        ownerSnap.mine = true;
        ownerSnap.occupiedMask = seatBit(kSeatDriver);
        ownerSnap.maxPassengers = 3;
        ownerSnap.localSeat = kSeatDriver;

        owner.onEvent(gd.outgoing[0], ownerSnap, t0 + 20);
        auto od = owner.tick(t0 + 20);
        CHECK(od.outgoing.size() == 1 && od.outgoing[0].kind == VehicleActionKind::SeatGrant &&
              od.outgoing[0].seat == 0);
        CHECK(owner.reservedMaskFor(42, t0 + 20) == seatBit(0));

        // Guest receives grant.
        guest.onEvent(od.outgoing[0], {}, t0 + 40);
        auto gd2 = guest.tick(t0 + 40);
        CHECK(gd2.seatGranted && gd2.grantedVehicle == 42 && gd2.grantedSeat == 0);

        // Forged attempt to claim occupied driver seat (-1) MUST be denied with DriverProtected.
        VehicleActionEvent steal;
        steal.kind = VehicleActionKind::SeatClaim;
        steal.flags = kVehActFallbackAny;
        steal.netId = 42;
        steal.seq = 99;
        steal.seat = kSeatDriver;
        owner.onEvent(steal, ownerSnap, t0 + 50);
        auto odSteal = owner.tick(t0 + 50);
        CHECK(odSteal.outgoing.size() == 1 && odSteal.outgoing[0].kind == VehicleActionKind::SeatDeny &&
              odSteal.outgoing[0].reason == SeatDenyReason::DriverProtected);
        CHECK(owner.stats().driverProtectedDenies == 1);

        // Second claim for already-reserved seat 0 with FallbackAny gets seat 1.
        VehicleActionEvent second;
        second.kind = VehicleActionKind::SeatClaim;
        second.flags = kVehActFallbackAny;
        second.netId = 42;
        second.seq = 100;
        second.seat = 0;
        owner.onEvent(second, ownerSnap, t0 + 60);
        auto od2 = owner.tick(t0 + 60);
        CHECK(od2.outgoing.size() == 1 && od2.outgoing[0].kind == VehicleActionKind::SeatGrant &&
              od2.outgoing[0].seat == 1);

        // Reservation expires cleanly across 32-bit wraparound (t0 + 5100 wraps past 0xFFFFFFFF).
        const uint32_t afterWrap = t0 + 5200u;
        CHECK(timeDiff(afterWrap, t0) == 5200);
        owner.tick(afterWrap);
        CHECK(owner.reservedMaskFor(42, afterWrap) == 0u);
        CHECK(owner.stats().activeReservations == 0u);

        // SeatRelease clears active reservation immediately.
        owner.onEvent(gd.outgoing[0], ownerSnap, afterWrap + 10);
        owner.tick(afterWrap + 10);
        CHECK(owner.reservedMaskFor(42, afterWrap + 10) == seatBit(0));
        guest.releaseSeat(42, 0, afterWrap + 20);
        auto gRel = guest.tick(afterWrap + 20);
        CHECK(gRel.outgoing.size() == 1 && gRel.outgoing[0].kind == VehicleActionKind::SeatRelease);
        owner.onEvent(gRel.outgoing[0], ownerSnap, afterWrap + 30);
        owner.tick(afterWrap + 30);
        CHECK(owner.reservedMaskFor(42, afterWrap + 30) == 0u);
    }

    // 4. S4.3 Empty-driver takeover gating + Cooperative driver swap (auto-accept, manual decline, timeout).
    {
        VehicleSync host, guest;
        host.reset(1000);
        guest.reset(1000);

        // Empty driver seat takeover gate: rate-limited & refuses pinned/already-mine.
        CHECK(!guest.shouldRequestDriverTakeover(55, 0, false, false, false, 1000));
        CHECK(!guest.shouldRequestDriverTakeover(55, kSeatDriver, true, false, false, 1000));
        CHECK(!guest.shouldRequestDriverTakeover(55, kSeatDriver, false, true, false, 1000));
        CHECK(guest.shouldRequestDriverTakeover(55, kSeatDriver, false, false, false, 1000));
        CHECK(!guest.shouldRequestDriverTakeover(55, kSeatDriver, false, false, false, 1500));  // cooldown
        CHECK(guest.shouldRequestDriverTakeover(55, kSeatDriver, false, false, false, 2100));

        // Cooperative driver swap with autoAcceptSwap = true (default).
        CHECK(guest.canRequestDriverSwap(55, 0, kSeatDriver, false));
        CHECK(!guest.canRequestDriverSwap(55, 0, 1, false));  // neither is driver
        CHECK(guest.requestDriverSwap(55, 0, kSeatDriver, false, 3000));
        CHECK(guest.swapPhase() == SwapPhase::Asking);

        auto gd = guest.tick(3000);
        CHECK(gd.outgoing.size() == 1 && gd.outgoing[0].kind == VehicleActionKind::DriverSwapAsk &&
              gd.outgoing[0].seat == kSeatDriver && gd.outgoing[0].altSeat == 0);

        VehicleSnapshot hostSnap;
        hostSnap.known = true;
        hostSnap.mine = true;
        hostSnap.localSeat = kSeatDriver;
        hostSnap.peerSeat = 0;

        host.onEvent(gd.outgoing[0], hostSnap, 3030);
        auto hd = host.tick(3030);
        CHECK(host.swapPhase() == SwapPhase::Executing);
        CHECK(host.swapAllowsOwnershipTransfer(55));
        CHECK(hd.swapExecute && !hd.swapBecomeDriver && hd.swapTargetSeat == 0);
        CHECK(hd.outgoing.size() == 1 && hd.outgoing[0].kind == VehicleActionKind::DriverSwapAccept &&
              (hd.outgoing[0].flags & kVehActAutoAccepted) != 0);

        // Guest receives DriverSwapAccept -> enters Executing as new driver.
        guest.onEvent(hd.outgoing[0], {}, 3060);
        auto gd2 = guest.tick(3060);
        CHECK(guest.swapPhase() == SwapPhase::Executing);
        CHECK(gd2.swapExecute && gd2.swapBecomeDriver && gd2.swapTargetSeat == kSeatDriver);

        // Once seats and ownership settle, both transition back to Idle and count swapsCompleted.
        host.notifySwapSettled(55, 0, kSeatDriver, false, 3200);
        guest.notifySwapSettled(55, kSeatDriver, 0, true, 3200);
        auto hdDone = host.tick(3200);
        auto gdDone = guest.tick(3200);
        CHECK(hdDone.swapCompleted && gdDone.swapCompleted);
        CHECK(host.swapPhase() == SwapPhase::Idle && guest.swapPhase() == SwapPhase::Idle);
        CHECK(host.stats().swapsCompleted == 1 && guest.stats().swapsCompleted == 1);

        // Manual decline path (autoAcceptSwap = false).
        VehicleConfig manualCfg = host.config();
        manualCfg.autoAcceptSwap = false;
        host.configure(manualCfg);
        CHECK(guest.requestDriverSwap(55, 0, kSeatDriver, false, 5000));
        auto ask2 = guest.tick(5000);
        host.onEvent(ask2.outgoing[0], hostSnap, 5020);
        auto hIn = host.tick(5020);
        CHECK(hIn.swapIncoming && host.swapPhase() == SwapPhase::IncomingAsk);
        CHECK(host.respondDriverSwap(false, 5200));
        auto hDeny = host.tick(5200);
        CHECK(hDeny.outgoing.size() == 1 && hDeny.outgoing[0].kind == VehicleActionKind::DriverSwapDeny);
        guest.onEvent(hDeny.outgoing[0], {}, 5230);
        auto gDeny = guest.tick(5230);
        CHECK(gDeny.swapFailed && gDeny.swapFailReason == SeatDenyReason::SwapDeclined);
        CHECK(guest.swapPhase() == SwapPhase::Idle && host.swapPhase() == SwapPhase::Idle);

        // Swap timeout path across clock wraparound.
        const uint32_t tWrap = 0xFFFFF800u;
        CHECK(guest.requestDriverSwap(55, 0, kSeatDriver, false, tWrap));
        guest.tick(tWrap);
        auto gTimeout = guest.tick(tWrap + 8500u);
        CHECK(gTimeout.swapFailed && gTimeout.swapFailReason == SeatDenyReason::SwapTimeout);
        CHECK(guest.swapPhase() == SwapPhase::Idle && guest.stats().swapsTimedOut == 1);
    }

    // 5. Reliable delivery under 30% packet loss over SimNet + Link + TrafficLog CSV alignment.
    {
        Link host, guest;
        TrafficLog hostLog, guestLog;
        hostLog.reset(0);
        guestLog.reset(0);
        host.setTrafficLog(&hostLog);
        guest.setTrafficLog(&guestLog);

        const Addr hAddr = makeAddr(0x7F000001u, 27384), gAddr = makeAddr(0x7F000001u, 27385);
        host.start(Link::Role::Host, 0, who(1, 1), 0);
        guest.start(Link::Role::Guest, hAddr, who(2, 2), 0);

        NetProfile lossy{"Loss30", 45, 15, 0.30f, 0.05f};
        SimNet toHost(lossy, 0x5423u), toGuest(lossy, 0x5424u);

        VehicleSync hostSync, guestSync;
        hostSync.reset(0);
        guestSync.reset(0);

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

        unsigned radioCount = 0;
        host.post(encodeEvent(RadioEvent{77, 1, 6}));
        // Step 1: Guest claims seat 0, Step 2: after SeatGrant, Guest requests DriverSwap.
        bool claimed = false, granted = false, swapAsked = false, hostExec = false, guestExec = false;
        VehicleSnapshot hostSnap;
        hostSnap.known = true;
        hostSnap.mine = true;
        hostSnap.occupiedMask = seatBit(kSeatDriver);
        hostSnap.maxPassengers = 3;
        hostSnap.localSeat = kSeatDriver;
        hostSnap.peerSeat = 0;

        for (uint32_t t = 5000; t < 18000; t += 25) {
            if (!claimed) {
                guestSync.requestPassengerSeat(77, seatBit(kSeatDriver), 3, 0, t);
                claimed = true;
            }
            if (granted && !swapAsked) {
                guestSync.requestDriverSwap(77, 0, kSeatDriver, false, t);
                swapAsked = true;
            }

            auto gd = guestSync.tick(t);
            for (const auto& ev : gd.outgoing) guest.post(encodeEvent(ev));
            if (gd.seatGranted && gd.grantedSeat == 0) granted = true;
            if (gd.swapExecute && gd.swapBecomeDriver) guestExec = true;

            auto hd = hostSync.tick(t);
            for (const auto& ev : hd.outgoing) host.post(encodeEvent(ev));
            if (hd.swapExecute && !hd.swapBecomeDriver) hostExec = true;

            pump(t);

            for (const auto& m : host.inbox()) {
                VehicleActionEvent ev;
                if (m.event && decodeEvent(m.data, ev)) hostSync.onEvent(ev, hostSnap, t);
            }
            host.inbox().clear();
            for (const auto& m : guest.inbox()) {
                VehicleActionEvent ev;
                RadioEvent radio;
                if (m.event && decodeEvent(m.data, radio) && radio.car == 77 && radio.station == 6) ++radioCount;
                if (m.event && decodeEvent(m.data, ev)) guestSync.onEvent(ev, {}, t);
            }
            guest.inbox().clear();
            hostLog.advance(t, host.stats(), 1.f, SyncLevel::Ok);
            guestLog.advance(t, guest.stats(), 1.f, SyncLevel::Ok);
            if (granted && hostExec && guestExec) break;
        }

        CHECK(granted && hostExec && guestExec);
        CHECK(radioCount == 1);

        // Verify EvKind::VehicleAction accounting and CSV header/row column count match.
        hostLog.advance(20000, host.stats(), 1.f, SyncLevel::Ok);
        CHECK(hostLog.hasLatest());
        uint32_t vehIn = 0, vehOut = 0;
        for (const auto& s : hostLog.history()) {
            vehIn += s.evIn[static_cast<size_t>(EvKind::VehicleAction)].count;
            vehOut += s.evOut[static_cast<size_t>(EvKind::VehicleAction)].count;
        }
        CHECK(vehIn >= 2 && vehOut >= 2);
        const std::string csvH = TrafficLog::csvHeader();
        const std::string csvR = TrafficLog::csvRow(hostLog.latest());
        CHECK(csvH.find("ev_veh_in,ev_veh_out") != std::string::npos);
        CHECK(std::count(csvH.begin(), csvH.end(), ',') == std::count(csvR.begin(), csvR.end(), ','));
    }
}
