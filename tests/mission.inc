// Included from tests/coretest.cpp: offline unit tests for S8.2 (Mission Start, Host authority,
// Guest suppression, 30 s SkyCam flight invite, cutscene puppet release & S8.8 objective hook).
#include "luzlink/mission.h"

static void testMission() {
    using namespace luzlink;

    // 1. Wire round-trip for all 7 MissionOp variants on Ev::MissionState = 28 + truncation/trailing/junk fuzzing.
    {
        std::vector<MissionEvent> samples;
        {
            MissionEvent e{};
            e.op = MissionOp::Start;
            e.missionId = 1;
            e.scriptHash = 0x1234ABCDu;
            e.flowDigest = 0xCAFEBABE11223344ull;
            e.pos = {120.5f, -340.25f, 18.0f};
            e.flags = kMissionFlagCutscene | kMissionFlagGlobalFlag | kMissionFlagAutoInvite;
            e.text = "Vice Prologue";
            samples.push_back(e);
        }
        {
            MissionEvent e{};
            e.op = MissionOp::Heartbeat;
            e.missionId = 1;
            e.phase = MissionPhase::Cutscene;
            e.elapsedMs = 4500;
            e.missionEntityCount = 6;
            e.flags = kMissionFlagCutscene | kMissionFlagHudActive;
            e.pos = {125.0f, -338.0f, 18.25f};
            samples.push_back(e);
        }
        {
            MissionEvent e{};
            e.op = MissionOp::End;
            e.missionId = 1;
            e.outcome = MissionOutcome::Passed;
            e.elapsedMs = 120000;
            e.flowDigest = 0x9988776655443322ull;
            samples.push_back(e);
        }
        {
            MissionEvent e{};
            e.op = MissionOp::Invite;
            e.inviteId = 7;
            e.missionId = 1;
            e.pos = {120.5f, -340.25f, 18.0f};
            e.text = "Vice Prologue";
            samples.push_back(e);
        }
        {
            MissionEvent e{};
            e.op = MissionOp::InviteReply;
            e.inviteId = 7;
            e.missionId = 1;
            e.accepted = true;
            e.distanceM = 480;
            samples.push_back(e);
        }
        {
            MissionEvent e{};
            e.op = MissionOp::GuestConflict;
            e.scriptHash = 0x55AA1122u;
            e.flags = kMissionFlagCutscene;
            samples.push_back(e);
        }
        {
            MissionEvent e{};
            e.op = MissionOp::Objective;
            e.missionId = 1;
            e.objectiveSeq = 3;
            e.pos = {410.0f, 220.0f, 12.5f};
            e.radiusM = 8.5f;
            e.flags = 1;
            e.text = "Meet Jason at the pier";
            samples.push_back(e);
        }

        for (const auto& s : samples) {
            const auto bytes = encodeEvent(s);
            CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::MissionState));
            MissionEvent dec{};
            CHECK(decodeEvent(bytes, dec));
            CHECK(dec.op == s.op);
            for (size_t cut = 0; cut < bytes.size(); ++cut) {
                std::vector<uint8_t> trunc(bytes.begin(), bytes.begin() + cut);
                MissionEvent bad{};
                CHECK(!decodeEvent(trunc, bad));
            }
            auto extra = bytes;
            extra.push_back(0xEE);
            MissionEvent badExtra{};
            CHECK(!decodeEvent(extra, badExtra));
        }

        // 256x junk fuzzing.
        uint32_t rng = 0x82008200u;
        for (int i = 0; i < 256; ++i) {
            rng = rng * 1664525u + 1013904223u;
            const size_t len = (rng % 48) + 2;
            std::vector<uint8_t> junk(len);
            junk[0] = static_cast<uint8_t>(Msg::Event);
            junk[1] = static_cast<uint8_t>(Ev::MissionState);
            for (size_t b = 2; b < len; ++b) {
                rng = rng * 1664525u + 1013904223u;
                junk[b] = static_cast<uint8_t>(rng >> 24);
            }
            MissionEvent out{};
            (void)decodeEvent(junk, out);
        }
        // Invalid missionId=0 rejected.
        MissionEvent zeroId{};
        zeroId.op = MissionOp::Start;
        zeroId.missionId = 0;
        MissionEvent decZero{};
        CHECK(!decodeEvent(encodeEvent(zeroId), decZero));
    }

    // 2. Host start/end hysteresis debounce, auto-invite, cutscene puppet release & Guest strict authority.
    {
        MissionSync host(true), guest(false);
        host.reset(true, 1000);
        guest.reset(false, 1000);

        HostMissionSample active{};
        active.missionFlag = true;
        active.missionHud = true;
        active.cutscenePlaying = true;
        active.missionEntities = 3;
        active.scriptHash = 0xABCD1234u;
        active.flowDigest = 0x1111222233334444ull;
        active.hostPos = {200.f, 300.f, 15.f};

        // Brief 400 ms spike (< 600 ms debounce) must NOT trigger MissionStart!
        host.observeHost(active, 1000);
        host.observeHost(active, 1400);
        CHECK(!host.active());
        CHECK(host.drainOutgoing().empty());

        // Hold past 600 ms -> Start + automatic Invite!
        host.observeHost(active, 1650);
        CHECK(host.active());
        CHECK(host.phase() == MissionPhase::Cutscene);
        CHECK(host.shouldReleasePuppet());
        auto out = host.drainOutgoing();
        CHECK(out.size() == 2 && out[0].op == MissionOp::Start && out[1].op == MissionOp::Invite);

        // Deliver Start + Invite to Guest; replay duplicate Start -> deduped!
        CHECK(guest.onEvent(out[0], 1700));
        CHECK(!guest.onEvent(out[0], 1710));  // duplicate Start blocked
        CHECK(guest.stats().dupesBlocked == 1);
        CHECK(guest.onEvent(out[1], 1720));
        CHECK(guest.active() && guest.shouldReleasePuppet());
        CHECK(guest.pendingInvite().active && !guest.pendingInvite().outgoing);

        // Guest accepts flight invite -> returns Host targetPos & sends InviteReply.
        Vec3 flyPos{};
        CHECK(guest.replyInvite(true, 420, 1800, &flyPos));
        CHECK(std::fabs(flyPos.x - 200.f) < 0.2f);
        auto gReply = guest.drainOutgoing();
        CHECK(gReply.size() == 1 && gReply[0].op == MissionOp::InviteReply && gReply[0].accepted);
        CHECK(host.onEvent(gReply[0], 1850));
        CHECK(host.stats().invitesAccepted == 1);

        // S8.8 Objective forward hook.
        CHECK(host.setObjective({500.f, -100.f, 20.f}, 12.f, 1, "Enter warehouse", 2000));
        auto objEv = host.drainOutgoing();
        CHECK(objEv.size() == 1 && objEv[0].op == MissionOp::Objective);
        CHECK(guest.onEvent(objEv[0], 2050));
        CHECK(guest.objective().active && guest.objective().text == "Enter warehouse");

        // Host exits cutscene -> Heartbeat updates Guest & releases puppet-release lock.
        active.cutscenePlaying = false;
        host.observeHost(active, 4800);
        CHECK(host.phase() == MissionPhase::Active && !host.shouldReleasePuppet());
        auto hb = host.drainOutgoing();
        CHECK(!hb.empty() && hb[0].op == MissionOp::Heartbeat);
        CHECK(guest.onEvent(hb[0], 4850));
        CHECK(guest.phase() == MissionPhase::Active && !guest.shouldReleasePuppet());

        // Host clears mission signals: must hold 1500 ms before emitting MissionEnd!
        HostMissionSample clear{};
        clear.hostPos = {500.f, -100.f, 20.f};
        host.observeHost(clear, 5000);
        host.observeHost(clear, 6200);
        CHECK(host.active());  // still within 1500 ms hysteresis
        host.observeHost(clear, 6600);
        CHECK(!host.active());
        auto endEv = host.drainOutgoing();
        CHECK(endEv.size() == 2 && endEv[0].op == MissionOp::End && endEv[1].op == MissionOp::SaveCheckpoint);
        CHECK(guest.onEvent(endEv[0], 6650));
        CHECK(guest.onEvent(endEv[1], 6660));
        uint32_t saveSeq = 0;
        CHECK(guest.takePendingGuestSave(&saveSeq) && saveSeq == endEv[1].saveSeq);
        CHECK(!guest.active() && guest.stats().missionsEnded == 1);

        // Strict Host authority: Host ignores any rogue MissionStart from Guest,
        // and Guest emits rate-limited GuestConflict warning if local solo mission fires while Idle!
        guest.observeGuest(true, false, 0x9999u, 7000);
        CHECK(guest.takeGuestConflictWarning());
        auto conf = guest.drainOutgoing();
        CHECK(conf.size() == 1 && conf[0].op == MissionOp::GuestConflict);
        CHECK(host.onEvent(conf[0], 7050));
        CHECK(host.stats().guestConflicts == 1);
        // Cooldown prevents spam within 10 s.
        guest.observeGuest(true, false, 0x9999u, 9000);
        CHECK(!guest.takeGuestConflictWarning());
        CHECK(guest.drainOutgoing().empty());
    }

    // 3. 32-bit timer wraparound on invite expiry (30 s) & guest stale-heartbeat fallback (15 s).
    {
        MissionSync guest(false);
        guest.reset(false, 0xFFFFF000u);
        MissionEvent st{};
        st.op = MissionOp::Start;
        st.missionId = 5;
        st.pos = {10.f, 20.f, 5.f};
        st.text = "Wrap Test";
        CHECK(guest.onEvent(st, 0xFFFFF000u));
        MissionEvent inv{};
        inv.op = MissionOp::Invite;
        inv.inviteId = 9;
        inv.missionId = 5;
        inv.pos = {10.f, 20.f, 5.f};
        inv.text = "Wrap Test";
        CHECK(guest.onEvent(inv, 0xFFFFF000u));
        CHECK(guest.active() && guest.pendingInvite().active);

        // After 16 s past wrap -> stale mission cleared cleanly; invite expires after 31 s.
        guest.tick(0xFFFFF000u + 16000u);
        CHECK(!guest.active());
        guest.tick(0xFFFFF000u + 31000u);
        CHECK(!guest.pendingInvite().active);
    }

    // 4. SimNet 30% loss end-to-end delivery of Ev::MissionState (28) + TrafficLog CSV alignment.
    {
        Link hostLink, guestLink;
        TrafficLog hostLog, guestLog;
        hostLog.reset(0);
        guestLog.reset(0);
        hostLink.setTrafficLog(&hostLog);
        guestLink.setTrafficLog(&guestLog);
        const Addr hAddr = makeAddr(0x7F000001u, 27334);
        const Addr gAddr = makeAddr(0x7F000001u, 27335);
        hostLink.start(Link::Role::Host, 0, who(411, 1), 0);
        guestLink.start(Link::Role::Guest, hAddr, who(422, 2), 0);
        const NetProfile loss30{"loss30", 25, 10, 0.30f, 0.f};
        SimNet g2h(loss30, 0x8201u), h2g(loss30, 0x8202u);

        MissionSync host(true), guest(false);
        host.reset(true, 0);
        guest.reset(false, 0);

        auto pump = [&](uint32_t t) {
            hostLink.tick(t);
            guestLink.tick(t);
            hostLink.flush(t);
            guestLink.flush(t);
            for (auto& o : guestLink.outbox()) g2h.send(t, o.data);
            guestLink.outbox().clear();
            for (auto& o : hostLink.outbox()) h2g.send(t, o.data);
            hostLink.outbox().clear();
            std::vector<uint8_t> pkt;
            while (g2h.receive(t, pkt)) hostLink.onPacket(gAddr, pkt.data(), pkt.size(), t);
            while (h2g.receive(t, pkt)) guestLink.onPacket(hAddr, pkt.data(), pkt.size(), t);
        };

        uint32_t now = 0;
        for (int i = 0; i < 120 && (hostLink.state() != Link::State::Connected || guestLink.state() != Link::State::Connected); ++i)
            pump(now += 30);
        CHECK(hostLink.state() == Link::State::Connected && guestLink.state() == Link::State::Connected);

        CHECK(host.startManualMission("Pier Job", {310.f, -120.f, 14.f}, now));
        CHECK(host.setObjective({340.f, -100.f, 14.f}, 10.f, 1, "Reach the pier", now));
        for (auto& ev : host.drainOutgoing()) hostLink.post(encodeEvent(ev));

        bool guestReplied = false;
        for (int i = 0; i < 220; ++i) {
            pump(now += 30);
            for (const auto& d : guestLink.inbox()) {
                MissionEvent e{};
                if (d.event && decodeEvent(d.data, e)) guest.onEvent(e, now);
            }
            guestLink.inbox().clear();
            if (!guestReplied && guest.pendingInvite().active) {
                guestReplied = true;
                CHECK(guest.replyInvite(true, 250, now));
            }
            for (auto& ev : guest.drainOutgoing()) guestLink.post(encodeEvent(ev));

            for (const auto& d : hostLink.inbox()) {
                MissionEvent e{};
                if (d.event && decodeEvent(d.data, e)) host.onEvent(e, now);
            }
            hostLink.inbox().clear();
            for (auto& ev : host.drainOutgoing()) hostLink.post(encodeEvent(ev));

            hostLog.advance(now, hostLink.stats(), 1.0f, SyncLevel::Ok);
            guestLog.advance(now, guestLink.stats(), 1.0f, SyncLevel::Ok);
            if (host.stats().invitesAccepted == 1 && guest.objective().active) break;
        }
        hostLog.advance(now + 1200, hostLink.stats(), 1.0f, SyncLevel::Ok);

        CHECK(guest.active() && guest.stats().missionsStarted == 1);
        CHECK(host.stats().invitesAccepted == 1 && guest.stats().invitesAccepted == 1);
        CHECK(guest.objective().active && guest.objective().text == "Reach the pier");

        const std::string hdr = TrafficLog::csvHeader();
        CHECK(hdr.find("ev_mission_in,ev_mission_out") != std::string::npos);
        CHECK(!hostLog.history().empty());
        const std::string row = TrafficLog::csvRow(hostLog.latest());
        CHECK(std::count(hdr.begin(), hdr.end(), ',') == std::count(row.begin(), row.end(), ','));
        uint32_t mOut = 0, mIn = 0;
        for (const auto& s : hostLog.history()) {
            mOut += s.evOut[static_cast<size_t>(EvKind::MissionState)].count;
            mIn += s.evIn[static_cast<size_t>(EvKind::MissionState)].count;
        }
        CHECK(mOut >= 3 && mIn >= 1);
    }
}
