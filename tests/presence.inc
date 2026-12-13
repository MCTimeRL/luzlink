// Core offline tests for S9.2 (interiors & portal-tracker refresh) and S9.3 (parallel side activities).
#include "luzlink/presence.h"

static void testPresence() {
    // 1. Wire round-trip for all 7 PresenceOp values (Ev::Presence = 25), truncation, trailing & fuzzing.
    {
        for (uint8_t op = 1; op <= 7; ++op) {
            PresenceEvent e;
            e.op = static_cast<PresenceOp>(op);
            e.seq = 100 + op;
            e.interiorId = 777;
            e.roomKey = 0x12345678u;
            e.pos = {-250.5f, 810.25f, 18.75f};
            e.activity = SideActivityKind::StreetRace;
            e.flags = kPresFlagActive | kPresFlagWon;
            e.inviteId = 9;
            e.score = 1250;
            e.label = "Vice Beach Arcade";

            const auto bytes = encodeEvent(e);
            CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::Presence));
            CHECK(evKindOf(eventKind(bytes)) == EvKind::Presence);
            PresenceEvent d;
            CHECK(decodeEvent(bytes, d));
            CHECK(d.op == e.op && d.seq == e.seq && d.interiorId == 777 && d.roomKey == 0x12345678u &&
                  near(d.pos, e.pos, 0.02f) && d.activity == SideActivityKind::StreetRace &&
                  d.flags == e.flags && d.inviteId == 9 && d.score == 1250 && d.label == "Vice Beach Arcade");

            // Every truncated length fails cleanly.
            for (size_t n = 0; n < bytes.size(); ++n) {
                std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + n);
                PresenceEvent bad;
                CHECK(!decodeEvent(cut, bad));
            }
            // Trailing byte fails.
            auto trail = bytes;
            trail.push_back(0xFF);
            PresenceEvent bad;
            CHECK(!decodeEvent(trail, bad));
        }

        // Invalid op / activity / flag bits rejected + 500x fuzzing never crashes.
        PresenceEvent base;
        base.op = PresenceOp::InteriorEnter;
        auto badOp = encodeEvent(base);
        badOp[2] = 99;
        PresenceEvent out;
        CHECK(!decodeEvent(badOp, out));

        auto badFlag = encodeEvent(base);
        badFlag[3] = 0x80;
        CHECK(!decodeEvent(badFlag, out));

        std::mt19937 rng(0x9293BEEFu);
        for (int i = 0; i < 500; ++i) {
            std::vector<uint8_t> junk(rng() % 128);
            for (auto& b : junk) b = static_cast<uint8_t>(rng() & 0xFFu);
            PresenceEvent tmp;
            (void)decodeEvent(junk, tmp);
        }
        CHECK(true);
    }

    // 2. S9.2 Interior enter -> room portal transition -> portal-tracker refresh -> exit & unpin.
    {
        PresenceSync host, guest;
        host.reset(1000);
        guest.reset(1000);

        auto pump = [&](uint32_t t) {
            auto dh = host.tick(t);
            for (const auto& ev : dh.outgoing) guest.onEvent(ev, t);
            auto dg = guest.tick(t);
            for (const auto& ev : dg.outgoing) host.onEvent(ev, t);
            return std::make_pair(dh, dg);
        };

        // Host enters interior 401, room 0xAA01 (must survive 250 ms debounce).
        host.observeLocalInterior(401, 0xAA01u, {100.f, 200.f, 12.f}, 1100);
        pump(1100);
        CHECK(!guest.peerInterior().inside);  // debouncing
        host.observeLocalInterior(401, 0xAA01u, {100.f, 200.f, 12.f}, 1400);
        auto pEnter = pump(1400);
        CHECK(pEnter.second.pinInterior && pEnter.second.pinRemoteInteriorId == 401);
        CHECK(pEnter.second.refreshPuppetPortal && pEnter.second.refreshRoomKey == 0xAA01u);
        CHECK(guest.peerInterior().inside && guest.peerInterior().roomKey == 0xAA01u);
        // SyncMonitor muted briefly across portal transition (1.5 s window).
        CHECK(guest.shouldMuteSyncMonitor(2000));
        CHECK(!guest.shouldMuteSyncMonitor(3200));

        // Duplicate InteriorEnter rejected by 32-entry dedup ring.
        CHECK(!guest.onEvent(pEnter.first.outgoing[0], 1450));
        CHECK(guest.stats(1450).dupesBlocked == 1);

        // Host crosses internal door portal into room 0xAA02 -> triggers RoomChange + portal refresh!
        host.observeLocalInterior(401, 0xAA02u, {108.f, 204.f, 12.f}, 2600);
        host.observeLocalInterior(401, 0xAA02u, {108.f, 204.f, 12.f}, 2900);
        auto pRoom = pump(2900);
        CHECK(!pRoom.second.pinInterior && pRoom.second.refreshPuppetPortal && pRoom.second.refreshRoomKey == 0xAA02u);
        CHECK(guest.stats(2900).roomChangesRecv == 1 && guest.stats(2900).portalRefreshesTriggered == 2);

        // Guest enters same interior -> sameInterior == true!
        guest.observeLocalInterior(401, 0xAA01u, {101.f, 200.f, 12.f}, 3000);
        guest.observeLocalInterior(401, 0xAA01u, {101.f, 200.f, 12.f}, 3300);
        pump(3300);
        CHECK(host.stats(3300).sameInterior && guest.stats(3300).sameInterior);

        // Host exits outdoors -> Guest clears forced room & unpins interior!
        host.observeLocalInterior(0, 0, {85.f, 190.f, 12.f}, 4000);
        host.observeLocalInterior(0, 0, {85.f, 190.f, 12.f}, 4300);
        auto pExit = pump(4300);
        CHECK(pExit.second.clearPuppetRoom && pExit.second.unpinInterior);
        CHECK(!guest.peerInterior().inside);
    }

    // 3. S9.3 Parallel side activities + non-interference + 30 s invite + score result + wrap-around.
    {
        PresenceSync host, guest;
        host.reset(0xFFFFF800u);
        guest.reset(0xFFFFF800u);

        auto pump = [&](uint32_t t) {
            auto dh = host.tick(t);
            for (const auto& ev : dh.outgoing) guest.onEvent(ev, t);
            auto dg = guest.tick(t);
            for (const auto& ev : dg.outgoing) host.onEvent(ev, t);
            return std::make_pair(dh, dg);
        };

        // Host starts StreetRace while Guest independently starts ArcadeBar -> parallelActivitiesActive == true!
        CHECK(host.startManualActivity(SideActivityKind::StreetRace, "Ocean Drive Sprint", 0, {500.f, -200.f, 8.f},
                                       0xFFFFF900u));
        CHECK(guest.startManualActivity(SideActivityKind::ArcadeBar, "Vice Arcade", 505, {-900.f, 400.f, 14.f},
                                        0xFFFFF900u));
        pump(0xFFFFF900u);
        CHECK(host.stats(0xFFFFF900u).parallelActivitiesActive && guest.stats(0xFFFFF900u).parallelActivitiesActive);
        CHECK(host.shouldMuteSyncMonitor(0xFFFFF900u));  // Guest is in isolated ArcadeBar minigame

        // Host sends 30 s activity invite across uint32_t wrap -> Guest accepts and gets target pos!
        CHECK(host.sendInvite({500.f, -200.f, 8.f}, 0, "Join Ocean Drive Sprint", 0xFFFFFF00u));
        pump(0xFFFFFF00u);
        CHECK(guest.pendingInvite().active && !guest.pendingInvite().outgoing);
        Vec3 target{};
        CHECK(guest.replyInvite(true, 0x00000400u, &target));  // +1280 ms across wrap -> valid!
        CHECK(near(target, Vec3{500.f, -200.f, 8.f}, 0.05f));
        pump(0x00000400u);
        CHECK(host.stats(0x00000400u).invitesAccepted == 1 && guest.stats(0x00000400u).invitesAccepted == 1);

        // Host finishes StreetRace with score 2400 (won) -> Guest receives ActivityResult notice!
        CHECK(host.endManualActivity(2400, true, 0x00001000u));
        auto pEnd = pump(0x00001000u);
        CHECK(guest.stats(0x00001000u).resultsShared == 1);
        CHECK(pEnd.second.noticeEn.find("2400") != std::string::npos);
    }

    // 4. 30% packet loss over encrypted Link + SimNet + CSV ev_pres_in,ev_pres_out.
    {
        SimNet h2g(NetProfile{"loss30", 25, 8, 0.30f}, 0x9293A1u);
        SimNet g2h(NetProfile{"loss30", 25, 8, 0.30f}, 0x9293B2u);
        Link hLink, gLink;
        TrafficLog hDiag, gDiag;
        hDiag.reset(0);
        gDiag.reset(0);
        hLink.setTrafficLog(&hDiag);
        gLink.setTrafficLog(&gDiag);
        hLink.start(Link::Role::Host, 0, {1, 1794606036, 0x010000, kLinkVersion, 1, "Host"}, 0);
        gLink.start(Link::Role::Guest, 1, {2, 1794606036, 0x010000, kLinkVersion, 2, "Guest"}, 0);

        PresenceSync host, guest;
        host.reset(0);
        guest.reset(0);
        bool sent = false;

        for (uint32_t t = 0; t <= 7000; t += 20) {
            hLink.tick(t);
            gLink.tick(t);
            hLink.flush(t);
            gLink.flush(t);
            for (const auto& o : hLink.outbox()) h2g.send(t, o.data);
            hLink.outbox().clear();
            for (const auto& o : gLink.outbox()) g2h.send(t, o.data);
            gLink.outbox().clear();
            std::vector<uint8_t> pkt;
            while (h2g.receive(t, pkt)) gLink.onPacket(1, pkt.data(), pkt.size(), t);
            while (g2h.receive(t, pkt)) hLink.onPacket(2, pkt.data(), pkt.size(), t);

            const bool bothConn = (hLink.state() == Link::State::Connected && gLink.state() == Link::State::Connected);
            if (bothConn && !sent) {
                sent = true;
                host.observeLocalInterior(512, 0xBB11u, {30.f, 40.f, 10.f}, t);
                host.observeLocalInterior(512, 0xBB11u, {30.f, 40.f, 10.f}, t + 300);
                host.startManualActivity(SideActivityKind::Sports, "Vice Golf", 0, {120.f, 80.f, 9.f}, t + 300);
                guest.startManualActivity(SideActivityKind::HuntingFishing, "Keys Fishing", 0, {-400.f, -600.f, 2.f},
                                          t + 300);
            }
            for (const auto& ev : host.tick(t).outgoing) hLink.post(encodeEvent(ev));
            for (const auto& ev : guest.tick(t).outgoing) gLink.post(encodeEvent(ev));

            for (const auto& m : gLink.inbox()) {
                PresenceEvent pe;
                if (m.event && decodeEvent(m.data, pe)) guest.onEvent(pe, t);
            }
            gLink.inbox().clear();
            for (const auto& m : hLink.inbox()) {
                PresenceEvent pe;
                if (m.event && decodeEvent(m.data, pe)) host.onEvent(pe, t);
            }
            hLink.inbox().clear();
            if (t % 1000 == 0 && t > 0) {
                hDiag.advance(t, hLink.stats(), 1.f, SyncLevel::Ok);
                gDiag.advance(t, gLink.stats(), 1.f, SyncLevel::Ok);
            }
        }

        CHECK(guest.peerInterior().inside && guest.peerInterior().interiorId == 512);
        CHECK(host.stats(7000).parallelActivitiesActive && guest.stats(7000).parallelActivitiesActive);
        const std::string hdr = TrafficLog::csvHeader();
        CHECK(hdr.find("ev_pres_in,ev_pres_out") != std::string::npos);
        CHECK(!gDiag.history().empty());
        const std::string row = TrafficLog::csvRow(gDiag.history().back());
        CHECK(std::count(hdr.begin(), hdr.end(), ',') == std::count(row.begin(), row.end(), ','));
    }
}
