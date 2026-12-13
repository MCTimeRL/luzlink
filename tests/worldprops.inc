#include "luzlink/worldprops.h"

static void testWorldProps() {
    // 1. Wire codec round-trip for every WorldPropOp variant + EvKind::WorldProp mapping.
    {
        static_assert(static_cast<uint8_t>(Ev::WorldProp) == 21, "Ev::WorldProp must use reserved slot 21");
        CHECK(evKindOf(static_cast<uint8_t>(Ev::WorldProp)) == EvKind::WorldProp);
        CHECK(std::string(evKindName(EvKind::WorldProp)) == "WorldProp");

        DoorState d;
        d.doorId = 0x123456789ABCDEF0ull;  // Full 64-bit doorId preserved!
        d.anchor = {123.45f, -678.90f, 12.34f};
        d.openRatio = 0.7525f;
        d.flags = kDoorFlagUnlocked | kDoorFlagMission;
        d.byHost = true;
        d.epoch = 42;
        d.timeMs = 987654;

        const auto bytes = encodeEvent(WorldPropEvent::makeDoorUpdate(d));
        CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::WorldProp));
        WorldPropEvent dec;
        CHECK(decodeEvent(bytes, dec));
        CHECK(dec.op == WorldPropOp::DoorUpdate);
        CHECK(dec.door.doorId == d.doorId);
        CHECK(std::fabs(dec.door.anchor.x - d.anchor.x) < 0.02f);
        CHECK(std::fabs(dec.door.anchor.y - d.anchor.y) < 0.02f);
        CHECK(std::fabs(dec.door.anchor.z - d.anchor.z) < 0.02f);
        CHECK(std::fabs(dec.door.openRatio - d.openRatio) < 0.0002f);
        CHECK(dec.door.flags == d.flags);
        CHECK(dec.door.byHost == true);
        CHECK(dec.door.epoch == 42);
        CHECK(dec.door.timeMs == 987654);

        // Truncation check for DoorUpdate (every prefix must fail) + trailing byte must fail.
        for (size_t cut = 0; cut < bytes.size(); ++cut) {
            std::vector<uint8_t> shortBuf(bytes.begin(), bytes.begin() + static_cast<ptrdiff_t>(cut));
            WorldPropEvent bad;
            CHECK(!decodeEvent(shortBuf, bad));
        }
        auto extra = bytes;
        extra.push_back(0xAA);
        WorldPropEvent badExtra;
        CHECK(!decodeEvent(extra, badExtra));

        // DoorSnapshot with 64 doors.
        std::vector<DoorState> snap;
        for (uint64_t i = 1; i <= kMaxWorldDoors; ++i) {
            DoorState s = d;
            s.doorId = 0x9000000000000000ull + i;
            s.openRatio = -1.f + 2.f * static_cast<float>(i) / static_cast<float>(kMaxWorldDoors);
            s.epoch = static_cast<uint32_t>(i);
            snap.push_back(s);
        }
        const auto snapBytes = encodeEvent(WorldPropEvent::makeDoorSnapshot(snap));
        WorldPropEvent decSnap;
        CHECK(decodeEvent(snapBytes, decSnap));
        CHECK(decSnap.op == WorldPropOp::DoorSnapshot && decSnap.snapshot.size() == kMaxWorldDoors);
        CHECK(decSnap.snapshot.front().doorId == 0x9000000000000001ull);
        CHECK(decSnap.snapshot.back().doorId == 0x9000000000000040ull);

        // PickupClaim round-trip.
        PickupClaim cl{0x0007, 19, 55100, {10.5f, 20.25f, 3.1f}};
        const auto clBytes = encodeEvent(WorldPropEvent::makePickupClaim(cl));
        WorldPropEvent decCl;
        CHECK(decodeEvent(clBytes, decCl) && decCl.op == WorldPropOp::PickupClaim);
        CHECK(decCl.claim.netId == 7 && decCl.claim.claimSeq == 19 && decCl.claim.timeMs == 55100);
        CHECK(std::fabs(decCl.claim.claimantPos.x - 10.5f) < 0.02f);

        // PickupGrant round-trip across all PickupKinds.
        for (uint8_t k = 0; k <= static_cast<uint8_t>(PickupKind::Cash); ++k) {
            PickupGrant gr{0x8003, PickupWinner::Guest, static_cast<PickupKind>(k), 0x63701876u + k, 250u + k,
                           77777, {-12.f, 44.f, 5.f}};
            const auto grBytes = encodeEvent(WorldPropEvent::makePickupGrant(gr));
            WorldPropEvent decGr;
            CHECK(decodeEvent(grBytes, decGr) && decGr.op == WorldPropOp::PickupGrant);
            CHECK(decGr.grant.netId == 0x8003 && decGr.grant.winner == PickupWinner::Guest &&
                  decGr.grant.kind == static_cast<PickupKind>(k) && decGr.grant.itemHash == 0x63701876u + k &&
                  decGr.grant.amount == 250u + k);
        }

        // PickupDeny round-trip.
        PickupDeny dn{42, PickupDenyReason::TooFar, 12345};
        const auto dnBytes = encodeEvent(WorldPropEvent::makePickupDeny(dn));
        WorldPropEvent decDn;
        CHECK(decodeEvent(dnBytes, decDn) && decDn.op == WorldPropOp::PickupDeny &&
              decDn.deny.netId == 42 && decDn.deny.reason == PickupDenyReason::TooFar);

        // PropBroken round-trip.
        PropBroken br{99, 3, 66666, {1.f, 2.f, 3.f}};
        const auto brBytes = encodeEvent(WorldPropEvent::makePropBroken(br));
        WorldPropEvent decBr;
        CHECK(decodeEvent(brBytes, decBr) && decBr.op == WorldPropOp::PropBroken &&
              decBr.broken.netId == 99 && decBr.broken.partIndex == 3);
    }

    // 2. Malformed / out-of-range / junk-fuzzing rejection.
    {
        WorldPropEvent out;
        // Invalid op byte (6).
        CHECK(!decodeEvent({static_cast<uint8_t>(Msg::Event), static_cast<uint8_t>(Ev::WorldProp), 6, 0, 0}, out));

        // Zero doorId rejected.
        DoorState zeroDoor{};
        zeroDoor.doorId = 0;
        CHECK(!decodeEvent(encodeEvent(WorldPropEvent::makeDoorUpdate(zeroDoor)), out));

        // Out-of-range door ratio (> 10000 raw i16).
        DoorState validDoor{};
        validDoor.doorId = 0xABCDull;
        auto badRatio = encodeEvent(WorldPropEvent::makeDoorUpdate(validDoor));
        // Ratio sits at offset 2(hdr) + 1(op) + 8(doorId) + 12(anchor) = 23..24.
        badRatio[23] = 0x10;
        badRatio[24] = 0x27;  // 10000 -> ok, make it 10001:
        badRatio[23] = 0x11;
        CHECK(!decodeEvent(badRatio, out));

        // Snapshot count > 64 rejected.
        std::vector<uint8_t> overSnap = {static_cast<uint8_t>(Msg::Event), static_cast<uint8_t>(Ev::WorldProp),
                                         static_cast<uint8_t>(WorldPropOp::DoorSnapshot), 65};
        CHECK(!decodeEvent(overSnap, out));

        // Duplicate doorId inside one snapshot rejected.
        DoorState dupA{};
        dupA.doorId = 0x5555ull;
        CHECK(!decodeEvent(encodeEvent(WorldPropEvent::makeDoorSnapshot({dupA, dupA})), out));

        // Zero netId on PickupClaim / PickupGrant / PickupDeny / PropBroken rejected.
        CHECK(!decodeEvent(encodeEvent(WorldPropEvent::makePickupClaim({0, 1, 100, {}})), out));
        CHECK(!decodeEvent(encodeEvent(WorldPropEvent::makePickupGrant({0, PickupWinner::Host, PickupKind::Cash, 1, 10, 100, {}})), out));
        CHECK(!decodeEvent(encodeEvent(WorldPropEvent::makePickupDeny({0, PickupDenyReason::AlreadyTaken, 100})), out));
        CHECK(!decodeEvent(encodeEvent(WorldPropEvent::makePropBroken({0, 0, 100, {}})), out));

        // Invalid PickupWinner / PickupKind / huge amount rejected.
        auto badGrant = encodeEvent(WorldPropEvent::makePickupGrant(
            {5, PickupWinner::Host, PickupKind::Cash, 1, 100, 100, {1.f, 2.f, 3.f}}));
        badGrant[5] = 2;  // winner = 2 (invalid)
        CHECK(!decodeEvent(badGrant, out));
        badGrant[5] = 0;
        badGrant[6] = 6;  // kind = 6 (invalid)
        CHECK(!decodeEvent(badGrant, out));

        // Deterministic 500-iteration junk fuzzing (must never crash or return UB).
        uint32_t rng = 0x533536A1u;
        auto nextByte = [&]() {
            rng = rng * 1664525u + 1013904223u;
            return static_cast<uint8_t>(rng >> 24);
        };
        for (int i = 0; i < 500; ++i) {
            const size_t len = nextByte() % 80;
            std::vector<uint8_t> junk(len);
            for (size_t j = 0; j < len; ++j) junk[j] = nextByte();
            if (len >= 2) {
                junk[0] = static_cast<uint8_t>(Msg::Event);
                junk[1] = static_cast<uint8_t>(Ev::WorldProp);
            }
            WorldPropEvent parsed;
            (void)decodeEvent(junk, parsed);
        }
        CHECK(true);
    }

    // 3. S3.5 Door ring table (64-cap + mission protection + echo suppression + conflict resolution).
    {
        WorldPropConfig cfg;
        WorldPropSync host(true), guest(false);
        host.reset(true);
        guest.reset(false);

        // Host opens a normal door -> guest receives and applies.
        CHECK(host.onLocalDoorChange(0x1001ull, {10.f, 20.f, 3.f}, 0.9f, kDoorFlagUnlocked, 1000, cfg));
        auto hd = host.drain(1000);
        CHECK(hd.outgoing.size() == 1 && hd.outgoing[0].op == WorldPropOp::DoorUpdate);
        CHECK(guest.onEvent(hd.outgoing[0], 1050, cfg));
        auto gd = guest.drain(1050);
        CHECK(gd.doorApplies.size() == 1 && gd.doorApplies[0].state.doorId == 0x1001ull);
        CHECK(std::fabs(gd.doorApplies[0].state.openRatio - 0.9f) < 0.001f);

        // Echo suppression: guest reads back similar ratio 100 ms later -> suppressed, zero ping-pong!
        CHECK(!guest.onLocalDoorChange(0x1001ull, {10.f, 20.f, 3.f}, 0.85f, kDoorFlagUnlocked, 1150, cfg));
        CHECK(guest.stats().doorEchoSuppressed == 1);
        CHECK(guest.drain(1150).outgoing.empty());

        // After 400 ms echo window, guest closes the door -> epoch bumps to 2, host accepts!
        CHECK(guest.onLocalDoorChange(0x1001ull, {10.f, 20.f, 3.f}, 0.0f, kDoorFlagForceClose, 1600, cfg));
        gd = guest.drain(1600);
        CHECK(gd.outgoing.size() == 1 && gd.outgoing[0].door.epoch == 2 && !gd.outgoing[0].door.byHost);
        CHECK(host.onEvent(gd.outgoing[0], 1650, cfg));
        hd = host.drain(1650);
        CHECK(hd.doorApplies.size() == 1 && std::fabs(hd.doorApplies[0].state.openRatio) < 0.001f);

        // Equal-epoch conflict tiebreak: Host beats Guest!
        CHECK(host.onLocalDoorChange(0x2002ull, {0.f, 0.f, 0.f}, 1.0f, kDoorFlagUnlocked, 2000, cfg));
        CHECK(guest.onLocalDoorChange(0x2002ull, {0.f, 0.f, 0.f}, -0.8f, kDoorFlagUnlocked, 2010, cfg));
        auto hEv = host.drain(2000).outgoing[0];
        auto gEv = guest.drain(2010).outgoing[0];
        CHECK(hEv.door.epoch == 1 && gEv.door.epoch == 1);
        // Host rejects guest's equal-epoch update; guest accepts host's equal-epoch update.
        CHECK(!host.onEvent(gEv, 2050, cfg));
        CHECK(guest.onEvent(hEv, 2050, cfg));
        CHECK(host.findDoor(0x2002ull)->openRatio > 0.9f);
        CHECK(guest.findDoor(0x2002ull)->openRatio > 0.9f);

        // Strict Host authority for mission doors: guest cannot mutate or override mission door!
        CHECK(host.onLocalDoorChange(0x3003ull, {5.f, 5.f, 1.f}, 0.0f, kDoorFlagLocked | kDoorFlagMission, 3000, cfg));
        auto mEv = host.drain(3000).outgoing[0];
        CHECK(guest.onEvent(mEv, 3050, cfg));
        guest.drain(3050);
        CHECK(!guest.onLocalDoorChange(0x3003ull, {5.f, 5.f, 1.f}, 1.0f, kDoorFlagUnlocked, 4000, cfg));
        // Even a crafted forged remote packet from guest with higher epoch is rejected by host!
        DoorState forged = mEv.door;
        forged.epoch = 99;
        forged.openRatio = 1.0f;
        forged.flags = kDoorFlagUnlocked;
        forged.byHost = false;
        CHECK(!host.onEvent(WorldPropEvent::makeDoorUpdate(forged), 4100, cfg));
        CHECK((host.findDoor(0x3003ull)->flags & kDoorFlagLocked) != 0);

        // 64-entry ring eviction preserves mission door (0x3003) and evicts oldest non-mission door.
        for (uint64_t i = 0; i < kMaxWorldDoors + 4; ++i) {
            CHECK(host.onLocalDoorChange(0x5000ull + i, {static_cast<float>(i), 0.f, 0.f}, 0.5f, kDoorFlagUnlocked,
                                         5000 + static_cast<uint32_t>(i) * 10, cfg));
            (void)host.drain(5000 + static_cast<uint32_t>(i) * 10);
        }
        CHECK(host.stats().activeDoors == kMaxWorldDoors);
        CHECK(host.stats().doorEvictions >= 4);
        CHECK(host.findDoor(0x3003ull) != nullptr);  // Mission door survived eviction!

        // Reconnect keepDoors=true + DoorSnapshot syncs all 64 doors to a freshly joined guest.
        host.reset(true, true);
        CHECK(host.stats().activeDoors == kMaxWorldDoors);
        CHECK(host.queueDoorSnapshot(9000, cfg));
        auto snapOut = host.drain(9000);
        CHECK(snapOut.outgoing.size() == 1 && snapOut.outgoing[0].op == WorldPropOp::DoorSnapshot &&
              snapOut.outgoing[0].snapshot.size() == kMaxWorldDoors);

        WorldPropSync freshGuest(false);
        freshGuest.reset(false);
        CHECK(freshGuest.onEvent(snapOut.outgoing[0], 9100, cfg));
        auto fg = freshGuest.drain(9100);
        CHECK(fg.doorApplies.size() == kMaxWorldDoors);
        CHECK(freshGuest.stats().activeDoors == kMaxWorldDoors);
        CHECK(freshGuest.findDoor(0x3003ull) != nullptr);
    }

    // 4. S3.6 Pickup owner-first arbitration (claim -> grant once, duplicate denied, distance check, race).
    {
        WorldPropConfig cfg;
        WorldPropSync host(true), guest(false);
        host.reset(true);
        guest.reset(false);

        const PickupMeta medkit{true, PickupKind::Health, 0x11223344u, 50u, {100.f, 200.f, 10.f}};

        // Guest too far (20 m > 8 m) -> Host denies TooFar.
        CHECK(guest.requestRemotePickup(7, {120.f, 200.f, 10.f}, 1000, cfg));
        auto gOut = guest.drain(1000);
        CHECK(gOut.outgoing.size() == 1 && gOut.outgoing[0].op == WorldPropOp::PickupClaim);
        CHECK(host.onEvent(gOut.outgoing[0], 1020, cfg, &medkit));
        auto hOut = host.drain(1020);
        CHECK(hOut.outgoing.size() == 1 && hOut.outgoing[0].op == WorldPropOp::PickupDeny &&
              hOut.outgoing[0].deny.reason == PickupDenyReason::TooFar);
        CHECK(guest.onEvent(hOut.outgoing[0], 1040, cfg));
        (void)guest.drain(1040);
        CHECK(!host.isPickupAwarded(7) && !guest.isPickupAwarded(7));

        // Guest walks close (1 m) -> claim granted once!
        CHECK(guest.requestRemotePickup(7, {101.f, 200.f, 10.f}, 1200, cfg));
        // Rate limit suppresses immediate duplicate claim within 500 ms.
        CHECK(!guest.requestRemotePickup(7, {101.f, 200.f, 10.f}, 1300, cfg));
        gOut = guest.drain(1200);
        CHECK(host.onEvent(gOut.outgoing[0], 1220, cfg, &medkit));
        hOut = host.drain(1220);
        CHECK(hOut.ownerPickupRemovals.size() == 1 && hOut.ownerPickupRemovals[0] == 7);
        CHECK(hOut.outgoing.size() == 1 && hOut.outgoing[0].op == WorldPropOp::PickupGrant &&
              hOut.outgoing[0].grant.winner == PickupWinner::Guest &&
              hOut.outgoing[0].grant.kind == PickupKind::Health && hOut.outgoing[0].grant.amount == 50);

        // Second claim on same NetId 7 -> Host denies AlreadyTaken (never double-granted!).
        PickupClaim late{7, 99, 1250, {100.5f, 200.f, 10.f}};
        CHECK(host.onEvent(WorldPropEvent::makePickupClaim(late), 1260, cfg, &medkit));
        auto hDeny = host.drain(1260);
        CHECK(hDeny.ownerPickupRemovals.empty());
        CHECK(hDeny.outgoing.size() == 1 && hDeny.outgoing[0].op == WorldPropOp::PickupDeny &&
              hDeny.outgoing[0].deny.reason == PickupDenyReason::AlreadyTaken);

        // Guest receives PickupGrant -> iWon == true; duplicate grant is idempotent (ignored).
        CHECK(guest.onEvent(hOut.outgoing[0], 1280, cfg));
        auto gRes = guest.drain(1280);
        CHECK(gRes.pickupResolves.size() == 1 && gRes.pickupResolves[0].iWon &&
              gRes.pickupResolves[0].grant.amount == 50);
        CHECK(guest.onEvent(hOut.outgoing[0], 1300, cfg));
        CHECK(guest.drain(1300).pickupResolves.empty());

        // Race: owner collects NetId 8 locally before guest's claim arrives -> Host wins, Guest loses cleanly.
        CHECK(host.claimLocalOwnedPickup(8, PickupKind::Cash, 0xCAFEu, 500u, {10.f, 10.f, 1.f}, 2000, cfg));
        auto hRace = host.drain(2000);
        CHECK(hRace.ownerPickupRemovals.size() == 1 && hRace.outgoing[0].grant.winner == PickupWinner::Host);
        // Guest claim arrives late at host -> denied AlreadyTaken.
        PickupMeta cashMeta{false, PickupKind::Cash, 0xCAFEu, 500u, {10.f, 10.f, 1.f}};
        CHECK(host.onEvent(WorldPropEvent::makePickupClaim({8, 2, 2010, {10.5f, 10.f, 1.f}}), 2020, cfg, &cashMeta));
        CHECK(host.drain(2020).outgoing[0].deny.reason == PickupDenyReason::AlreadyTaken);
        // Guest receives host's grant -> iWon == false.
        CHECK(guest.onEvent(hRace.outgoing[0], 2040, cfg));
        auto gLoss = guest.drain(2040);
        CHECK(gLoss.pickupResolves.size() == 1 && !gLoss.pickupResolves[0].iWon);
    }

    // 5. S3.6 PropBroken deduplication + uint32_t clock wrap-around safety.
    {
        WorldPropConfig cfg;
        WorldPropSync host(true), guest(false);
        host.reset(true);
        guest.reset(false);

        const uint32_t t0 = 0xFFFFFE80u;  // 384 ms before wrap
        const uint32_t t1 = t0 + 200u;    // 184 ms before wrap
        const uint32_t t2 = t0 + 600u;    // wrapped past 0!

        CHECK(host.reportLocalPropBroken(15, 0, {5.f, 6.f, 7.f}, t0, cfg));
        CHECK(!host.reportLocalPropBroken(15, 0, {5.f, 6.f, 7.f}, t1, cfg));  // Deduplicated
        auto hb = host.drain(t0);
        CHECK(hb.outgoing.size() == 1 && hb.outgoing[0].op == WorldPropOp::PropBroken);
        CHECK(guest.onEvent(hb.outgoing[0], t1, cfg));
        auto gb = guest.drain(t1);
        CHECK(gb.propBreaks.size() == 1 && gb.propBreaks[0].broken.netId == 15);
        CHECK(guest.onEvent(hb.outgoing[0], t2, cfg));
        CHECK(guest.drain(t2).propBreaks.empty());  // Deduplicated on receiver too

        // Door echo suppression & release across uint32_t wrap.
        CHECK(host.onLocalDoorChange(0x7777ull, {1.f, 2.f, 3.f}, 0.8f, kDoorFlagUnlocked, t0, cfg));
        auto hd = host.drain(t0);
        CHECK(guest.onEvent(hd.outgoing[0], t0, cfg));
        (void)guest.drain(t0);
        // Within 400 ms across wrap -> suppressed.
        CHECK(!guest.onLocalDoorChange(0x7777ull, {1.f, 2.f, 3.f}, 0.78f, kDoorFlagUnlocked, t1, cfg));
        // Past 400 ms after wrap -> allowed!
        CHECK(guest.onLocalDoorChange(0x7777ull, {1.f, 2.f, 3.f}, 0.0f, kDoorFlagForceClose, t2, cfg));
        CHECK(guest.drain(t2).outgoing.size() == 1);

        // Pending pickup claim expiry across uint32_t wrap.
        CHECK(guest.requestRemotePickup(99, {0.f, 0.f, 0.f}, t0, cfg));
        CHECK(guest.stats().pendingClaims == 1);
        (void)guest.drain(t0 + 3500u);  // Past 3000 ms across wrap
        CHECK(guest.stats().pendingClaims == 0);
    }

    // 6. Full encrypted Link + 30% packet loss Wire/SimNet end-to-end (S3.5 doors + S3.6 pickup + broken prop + CSV).
    {
        Link host, guest;
        TrafficLog hLog, gLog;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);
        Wire net{0.30f, 0.05f, 0.05f, 35u, 35361u};

        host.start(Link::Role::Host, 0, who(711, 1), 0);
        guest.start(Link::Role::Guest, kHostAddr, who(712, 2), 0);

        WorldPropConfig cfg;
        WorldPropSync hProps(true), gProps(false);
        hProps.reset(true);
        gProps.reset(false);
        const PickupMeta weaponPickup{true, PickupKind::Weapon, 0x63701876u, 36u, {50.f, 60.f, 4.f}};

        bool triggered = false;
        bool guestGotDoors = false;
        bool guestWonPickup = false;
        bool guestGotBroken = false;
        bool hostRemovedPickup = false;

        for (uint32_t t = 0; t <= 14000; t += 20) {
            frame(host, guest, net, t);

            if (host.state() == Link::State::Connected && guest.state() == Link::State::Connected && !triggered) {
                triggered = true;
                // Host queues 2 doors + 1 snapshot + 1 broken prop; Guest sends PickupClaim.
                hProps.onLocalDoorChange(0xA001ull, {1.f, 2.f, 3.f}, 0.9f, kDoorFlagUnlocked, t, cfg);
                hProps.onLocalDoorChange(0xA002ull, {4.f, 5.f, 6.f}, 0.0f, kDoorFlagLocked | kDoorFlagMission, t, cfg);
                hProps.queueDoorSnapshot(t, cfg);
                hProps.reportLocalPropBroken(12, 0, {9.f, 9.f, 1.f}, t, cfg);
                gProps.requestRemotePickup(5, {50.5f, 60.f, 4.f}, t, cfg);
            }

            for (const auto& del : host.inbox()) {
                WorldPropEvent ev;
                if (del.event && decodeEvent(del.data, ev)) {
                    const PickupMeta* meta =
                        (ev.op == WorldPropOp::PickupClaim && ev.claim.netId == 5) ? &weaponPickup : nullptr;
                    hProps.onEvent(ev, t, cfg, meta);
                }
            }
            host.inbox().clear();
            for (const auto& del : guest.inbox()) {
                WorldPropEvent ev;
                if (del.event && decodeEvent(del.data, ev)) gProps.onEvent(ev, t, cfg);
            }
            guest.inbox().clear();

            auto hd = hProps.drain(t);
            for (const auto& ev : hd.outgoing) host.post(encodeEvent(ev));
            for (NetId rm : hd.ownerPickupRemovals)
                if (rm == 5) hostRemovedPickup = true;

            auto gd = gProps.drain(t);
            for (const auto& ev : gd.outgoing) guest.post(encodeEvent(ev));
            if (gProps.findDoor(0xA001ull) && gProps.findDoor(0xA002ull)) guestGotDoors = true;
            for (const auto& pr : gd.pickupResolves)
                if (pr.grant.netId == 5 && pr.iWon && pr.grant.kind == PickupKind::Weapon) guestWonPickup = true;
            for (const auto& pb : gd.propBreaks)
                if (pb.broken.netId == 12) guestGotBroken = true;

            hLog.advance(t, host.stats(), 1.f, SyncLevel::Ok);
            gLog.advance(t, guest.stats(), 1.f, SyncLevel::Ok);
        }

        CHECK(triggered);
        CHECK(guestGotDoors);
        CHECK(hostRemovedPickup);
        CHECK(guestWonPickup);
        CHECK(guestGotBroken);

        uint32_t hWpOut = 0, gWpIn = 0, gWpOut = 0, hWpIn = 0;
        for (const auto& s : hLog.history()) {
            hWpOut += s.evOut[static_cast<size_t>(EvKind::WorldProp)].count;
            hWpIn += s.evIn[static_cast<size_t>(EvKind::WorldProp)].count;
        }
        for (const auto& s : gLog.history()) {
            gWpIn += s.evIn[static_cast<size_t>(EvKind::WorldProp)].count;
            gWpOut += s.evOut[static_cast<size_t>(EvKind::WorldProp)].count;
        }
        CHECK(hWpOut >= 4 && gWpIn >= 4);
        CHECK(gWpOut >= 1 && hWpIn >= 1);

        const std::string csvH = TrafficLog::csvHeader();
        const std::string csvR = TrafficLog::csvRow(hLog.latest());
        CHECK(csvH.find("ev_worldprop_in,ev_worldprop_out") != std::string::npos);
        CHECK(std::count(csvH.begin(), csvH.end(), ',') == std::count(csvR.begin(), csvR.end(), ','));
    }
}
