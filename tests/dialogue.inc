// Offline unit tests for S8.6 (Ev::Dialogue = 29), S8.10 (SaveCheckpoint / SaveAck on Ev::MissionState = 28),
// S8.5 (StorySwitchMode) and S8.3 (far-mission entity range accounting).
#include "luzlink/dialogue.h"
#include "luzlink/mission.h"

static void testDialogueAndSaveSync() {
    using namespace luzlink;

    // 1. Wire round-trip for all 5 DialogueOp variants + truncation/trailing/bounds/256x junk fuzzing.
    {
        std::vector<DialogueEvent> samples;
        {
            DialogueEvent e{};
            e.op = DialogueOp::ConversationStart;
            e.seq = 1;
            e.conversationId = 10;
            e.flags = kDlgFlagScripted;
            e.speaker = "Jason";
            samples.push_back(e);
        }
        {
            DialogueEvent e{};
            e.op = DialogueOp::Line;
            e.seq = 2;
            e.conversationId = 10;
            e.speechContext = 0xCAFEBABEu;
            e.durationMs = 5200;
            e.flags = kDlgFlagScripted | kDlgFlagSpeechHint;
            e.speaker = "Lucia";
            e.text = "Bleib am Nordeingang, ich nehme die Kamera raus.";
            samples.push_back(e);
        }
        {
            DialogueEvent e{};
            e.op = DialogueOp::ConversationEnd;
            e.seq = 3;
            e.conversationId = 10;
            samples.push_back(e);
        }
        {
            DialogueEvent e{};
            e.op = DialogueOp::PhoneCallStart;
            e.seq = 4;
            e.phoneMode = 3;
            e.flags = kDlgFlagPhone;
            e.speaker = "Brian";
            samples.push_back(e);
        }
        {
            DialogueEvent e{};
            e.op = DialogueOp::PhoneCallEnd;
            e.seq = 5;
            e.flags = kDlgFlagPhone;
            samples.push_back(e);
        }

        for (const auto& src : samples) {
            const auto wire = encodeEvent(src);
            CHECK(eventKind(wire) == static_cast<uint8_t>(Ev::Dialogue));
            DialogueEvent dec{};
            CHECK(decodeEvent(wire, dec));
            CHECK(dec.op == src.op && dec.seq == src.seq);
            CHECK(dec.conversationId == src.conversationId);
            CHECK(dec.speechContext == src.speechContext);
            if (src.op == DialogueOp::Line) {
                CHECK(dec.durationMs == src.durationMs);
                CHECK(dec.speaker == src.speaker && dec.text == src.text);
            }
            if (src.op == DialogueOp::PhoneCallStart) {
                CHECK(dec.phoneMode == src.phoneMode && dec.speaker == src.speaker);
            }
            // Truncation & trailing byte must fail.
            for (size_t cut = 0; cut < wire.size(); ++cut) {
                std::vector<uint8_t> trunc(wire.begin(), wire.begin() + static_cast<ptrdiff_t>(cut));
                DialogueEvent bad{};
                CHECK(!decodeEvent(trunc, bad));
            }
            auto extra = wire;
            extra.push_back(0xAA);
            DialogueEvent bad{};
            CHECK(!decodeEvent(extra, bad));
        }

        // Invalid fields rejected: seq=0, duration out of bounds, empty line without speechContext, phoneMode > 32.
        {
            DialogueEvent badSeq{};
            badSeq.op = DialogueOp::PhoneCallEnd;
            badSeq.seq = 0;
            DialogueEvent out{};
            CHECK(!decodeEvent(encodeEvent(badSeq), out));

            // Crafted bad duration (500 ms < 1000 ms).
            Writer w;
            w.u8(static_cast<uint8_t>(Msg::Event));
            w.u8(static_cast<uint8_t>(Ev::Dialogue));
            w.u8(static_cast<uint8_t>(DialogueOp::Line));
            w.u32(7);
            w.u32(1);
            w.u32(0);
            w.u16(500);  // below kMinSubtitleDurationMs
            w.u8(0);
            w.u8(1); w.u8('A');
            w.u8(2); w.u8('H'); w.u8('i');
            CHECK(!decodeEvent(w.bytes(), out));

            // Crafted overlong speaker (> 32 B) rejected.
            Writer w2;
            w2.u8(static_cast<uint8_t>(Msg::Event));
            w2.u8(static_cast<uint8_t>(Ev::Dialogue));
            w2.u8(static_cast<uint8_t>(DialogueOp::PhoneCallStart));
            w2.u32(8);
            w2.u8(2);
            w2.u8(0);
            w2.u8(40);
            for (int i = 0; i < 40; ++i) w2.u8('x');
            CHECK(!decodeEvent(w2.bytes(), out));
        }

        // 256x deterministic junk fuzzing on Ev::Dialogue (29).
        uint32_t rng = 0x86D1A10Eu;
        for (int i = 0; i < 256; ++i) {
            rng = rng * 1664525u + 1013904223u;
            const size_t len = (rng >> 24) % 48;
            std::vector<uint8_t> junk(len + 2);
            junk[0] = static_cast<uint8_t>(Msg::Event);
            junk[1] = static_cast<uint8_t>(Ev::Dialogue);
            for (size_t j = 0; j < len; ++j) {
                rng = rng * 1664525u + 1013904223u;
                junk[j + 2] = static_cast<uint8_t>(rng >> 24);
            }
            DialogueEvent out{};
            (void)decodeEvent(junk, out);
        }
    }

    // 2. S8.10 SaveCheckpoint (8) & SaveAck (9) wire codecs + disjointness from StoryCoopOp (20..26).
    {
        MissionEvent sc{};
        sc.op = MissionOp::SaveCheckpoint;
        sc.saveSeq = 12;
        sc.saveReason = SaveReason::HostSave;
        sc.flowDigest = 0x1122334455667788ULL;
        sc.missionId = 4;
        sc.text = "Host Auto-Save";
        const auto wSc = encodeEvent(sc);
        MissionEvent decSc{};
        CHECK(decodeEvent(wSc, decSc));
        CHECK(decSc.op == MissionOp::SaveCheckpoint && decSc.saveSeq == 12 &&
              decSc.saveReason == SaveReason::HostSave && decSc.flowDigest == 0x1122334455667788ULL &&
              decSc.missionId == 4 && decSc.text == "Host Auto-Save");

        MissionEvent ack{};
        ack.op = MissionOp::SaveAck;
        ack.saveSeq = 12;
        ack.accepted = true;
        ack.profileDigest = 0xAABBCCDDEEFF0011ULL;
        const auto wAck = encodeEvent(ack);
        MissionEvent decAck{};
        CHECK(decodeEvent(wAck, decAck));
        CHECK(decAck.op == MissionOp::SaveAck && decAck.saveSeq == 12 && decAck.accepted &&
              decAck.profileDigest == 0xAABBCCDDEEFF0011ULL);

        // Truncated SaveCheckpoint & SaveAck fail cleanly.
        for (size_t cut = 0; cut < wSc.size(); ++cut) {
            MissionEvent bad{};
            CHECK(!decodeEvent(std::vector<uint8_t>(wSc.begin(), wSc.begin() + static_cast<ptrdiff_t>(cut)), bad));
        }
        for (size_t cut = 0; cut < wAck.size(); ++cut) {
            MissionEvent bad{};
            CHECK(!decodeEvent(std::vector<uint8_t>(wAck.begin(), wAck.begin() + static_cast<ptrdiff_t>(cut)), bad));
        }

        // StorySwitchMode & SaveReason names non-empty.
        CHECK(std::string(saveReasonName(SaveReason::HostSave, true)).size() > 0);
        CHECK(std::string(storySwitchModeName(StorySwitchMode::Restore, true)).size() > 0);
        CHECK(std::string(storySwitchModeName(StorySwitchMode::Swap, true)).size() > 0);
    }

    // 3. DialogueSync state machine: observeLocal, subtitles, speech replay queue, dedup, rate limit & 32-bit wrap.
    {
        DialogueSync host(true), guest(false);
        host.reset(true, 1000);
        guest.reset(false, 1000);

        // Voice hash + real localized subtitle vs empty-text ambient context (no raw Dialog #... banner).
        DialogueEvent voicedLine{};
        voicedLine.op = DialogueOp::Line;
        voicedLine.seq = 100;
        voicedLine.conversationId = 2;
        voicedLine.speechContext = 0x55AA1122u;
        voicedLine.durationMs = 4000;
        voicedLine.speaker = "Jason";
        voicedLine.text = "Echter Untertitel";
        voicedLine.voiceHash = 0x99887766u;
        DialogueEvent voicedDec{};
        CHECK(decodeEvent(encodeEvent(voicedLine), voicedDec));
        CHECK(voicedDec.voiceHash == 0x99887766u && voicedDec.text == "Echter Untertitel");

        // Host enters phone call + scripted conversation with speech hash, no GXT text.
        host.observeLocal(true, true, 0x12345678u, 2, "Jason", 1100, "", 0xABCDEF12u);
        auto out = host.drainOutgoing();
        CHECK(out.size() == 3);
        CHECK(out[0].op == DialogueOp::PhoneCallStart);
        CHECK(out[1].op == DialogueOp::ConversationStart);
        CHECK(out[2].op == DialogueOp::Line && out[2].speechContext == 0x12345678u &&
              out[2].text.empty() && out[2].voiceHash == 0xABCDEF12u);

        for (const auto& ev : out) CHECK(guest.onEvent(ev, 1120));
        // Duplicate seq blocked cleanly.
        CHECK(!guest.onEvent(out[2], 1130));
        CHECK(guest.stats().dupesBlocked == 1);
        CHECK(guest.peerPhone().active && guest.peerPhone().caller == "Jason");
        CHECK(guest.activeSubtitle().active && guest.activeSubtitle().speechContext == 0x12345678u &&
              guest.activeSubtitle().text.empty());

        auto replays = guest.drainSpeechReplays();
        CHECK(replays.size() == 1 && replays[0].speechContext == 0x12345678u &&
              replays[0].voiceHash == 0xABCDEF12u);

        // Next line WITH resolved localized text populates activeSubtitle().text without duplicating audio trigger.
        host.observeLocal(true, true, 0x12345678u, 2, "Jason", 1300, "Wir gehen rein.", 0xABCDEF12u);
        auto outSub = host.drainOutgoing();
        CHECK(outSub.size() == 1 && outSub[0].text == "Wir gehen rein.");
        CHECK(guest.onEvent(outSub[0], 1320));
        CHECK(guest.activeSubtitle().text == "Wir gehen rein.");
        CHECK(guest.drainSpeechReplays().empty());

        // Subtitle expires cleanly across 32-bit timer wraparound!
        const uint32_t wrapT = 0xFFFFF800u;
        DialogueEvent wrapLine{};
        wrapLine.op = DialogueOp::Line;
        wrapLine.seq = 99;
        wrapLine.durationMs = 4000;
        wrapLine.speaker = "Lucia";
        wrapLine.text = "Wraparound test";
        CHECK(guest.onEvent(wrapLine, wrapT));
        CHECK(guest.activeSubtitle().active);
        guest.tick(wrapT + 3000u);
        CHECK(guest.activeSubtitle().active);
        guest.tick(wrapT + 4200u);
        CHECK(!guest.activeSubtitle().active);

        // Rate limit: max 6 lines in 5000 ms window.
        for (int i = 0; i < 6; ++i) {
            CHECK(host.sendLine("Jason", "Line " + std::to_string(i), 0, 3000, kDlgFlagManualTest, 10000 + i * 100u));
        }
        CHECK(!host.sendLine("Jason", "Line 7 blocked", 0, 3000, kDlgFlagManualTest, 10700));
        CHECK(host.stats().rateLimited == 1);
        // After 5 s window rolls over, sending works again.
        CHECK(host.sendLine("Jason", "Line 8 ok", 0, 3000, kDlgFlagManualTest, 15200));
    }

    // 4. S8.10 coordinated save checkpoint flow & S8.3 far-mission counter.
    {
        MissionSync host(true), guest(false);
        host.reset(true, 1000);
        guest.reset(false, 1000);
        host.setFarMissionEntityCount(7);
        CHECK(host.stats().farMissionEntities == 7);

        CHECK(host.requestSaveCheckpoint(SaveReason::HostSave, 0xFACEB00Cu, "Auto-Save", 2000));
        // Cooldown prevents duplicate HostSave spam within 1500 ms.
        CHECK(!host.requestSaveCheckpoint(SaveReason::HostSave, 0xFACEB00Cu, "Auto-Save", 2500));
        // Manual trigger bypasses cooldown.
        CHECK(host.requestSaveCheckpoint(SaveReason::Manual, 0xFACEB00Du, "Manuell", 2600));

        auto scOut = host.drainOutgoing();
        CHECK(scOut.size() == 2 && scOut[0].op == MissionOp::SaveCheckpoint && scOut[1].op == MissionOp::SaveCheckpoint);
        CHECK(guest.onEvent(scOut[0], 2650));
        CHECK(!guest.onEvent(scOut[0], 2660));  // duplicate blocked

        uint32_t seq = 0;
        SaveReason rsn = SaveReason::Manual;
        std::string lbl;
        CHECK(guest.takePendingGuestSave(&seq, &rsn, &lbl));
        CHECK(seq == scOut[0].saveSeq && rsn == SaveReason::HostSave && lbl == "Auto-Save");
        CHECK(guest.sendSaveAck(seq, true, 0xDEADBEEFCAFE1234ULL));

        auto ackOut = guest.drainOutgoing();
        CHECK(ackOut.size() == 1 && ackOut[0].op == MissionOp::SaveAck);
        CHECK(host.onEvent(ackOut[0], 2700));
        CHECK(host.stats().saveAcksRecv == 1 && host.stats().lastSavedProfileDigest == 0xDEADBEEFCAFE1234ULL);
    }

    // 5. SimNet 30% packet loss end-to-end delivery of Ev::Dialogue (29) & SaveCheckpoint/SaveAck + CSV columns!
    {
        Link hostLink, guestLink;
        TrafficLog hostLog, guestLog;
        hostLog.reset(0);
        guestLog.reset(0);
        hostLink.setTrafficLog(&hostLog);
        guestLink.setTrafficLog(&guestLog);
        const Addr hAddr = makeAddr(0x7F000001u, 27334);
        const Addr gAddr = makeAddr(0x7F000001u, 27335);
        hostLink.start(Link::Role::Host, 0, who(511, 1), 0);
        guestLink.start(Link::Role::Guest, hAddr, who(522, 2), 0);
        const NetProfile loss30{"loss30", 25, 10, 0.30f, 0.f};
        SimNet g2h(loss30, 0x8601u), h2g(loss30, 0x8602u);

        DialogueSync hostDlg(true), guestDlg(false);
        MissionSync hostMis(true), guestMis(false);
        hostDlg.reset(true, 0);
        guestDlg.reset(false, 0);
        hostMis.reset(true, 0);
        guestMis.reset(false, 0);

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

        CHECK(hostDlg.sendLine("Lucia", "Funk steht — bin am Seitenausgang!", 0x77778888u, 6000,
                               kDlgFlagScripted | kDlgFlagManualTest, now));
        hostDlg.setLocalPhone(true, 2, "Lucia", now);
        CHECK(hostMis.requestSaveCheckpoint(SaveReason::Manual, 0xABCDEF01ULL, "Checkpoint 1", now));
        for (const auto& ev : hostDlg.drainOutgoing()) hostLink.post(encodeEvent(ev));
        for (const auto& ev : hostMis.drainOutgoing()) hostLink.post(encodeEvent(ev));

        for (int i = 0; i < 240; ++i) {
            pump(now += 30);
            for (const auto& d : guestLink.inbox()) {
                DialogueEvent de{};
                MissionEvent me{};
                if (d.event && decodeEvent(d.data, de)) guestDlg.onEvent(de, now);
                else if (d.event && decodeEvent(d.data, me)) guestMis.onEvent(me, now);
            }
            guestLink.inbox().clear();
            uint32_t pendingSeq = 0;
            if (guestMis.takePendingGuestSave(&pendingSeq)) {
                CHECK(guestMis.sendSaveAck(pendingSeq, true, 0x9988776655443322ULL));
            }
            for (const auto& ev : guestMis.drainOutgoing()) guestLink.post(encodeEvent(ev));

            for (const auto& d : hostLink.inbox()) {
                MissionEvent me{};
                if (d.event && decodeEvent(d.data, me)) hostMis.onEvent(me, now);
            }
            hostLink.inbox().clear();

            hostLog.advance(now, hostLink.stats(), 1.0f, SyncLevel::Ok);
            guestLog.advance(now, guestLink.stats(), 1.0f, SyncLevel::Ok);
            if (guestDlg.stats().linesRecv == 1 && guestDlg.peerPhone().active && hostMis.stats().saveAcksRecv == 1)
                break;
        }
        hostLog.advance(now + 1200, hostLink.stats(), 1.0f, SyncLevel::Ok);

        CHECK(guestDlg.stats().linesRecv == 1 && guestDlg.peerPhone().active);
        CHECK(guestDlg.activeSubtitle().text == "Funk steht — bin am Seitenausgang!");
        CHECK(hostMis.stats().saveAcksRecv == 1 && hostMis.stats().lastSavedProfileDigest == 0x9988776655443322ULL);

        const std::string hdr = TrafficLog::csvHeader();
        CHECK(hdr.find("ev_dlg_in,ev_dlg_out") != std::string::npos);
        CHECK(!hostLog.history().empty());
        const std::string row = TrafficLog::csvRow(hostLog.latest());
        CHECK(std::count(hdr.begin(), hdr.end(), ',') == std::count(row.begin(), row.end(), ','));
        uint32_t dOut = 0;
        for (const auto& s : hostLog.history()) dOut += s.evOut[static_cast<size_t>(EvKind::Dialogue)].count;
        CHECK(dOut >= 2);
    }

    // 6. S8.3 far-mission visibility: kDescMission stays visible up to 250 m while Ambient is hidden beyond 130 m.
    {
        Link hostLink, guestLink;
        const Addr hAddr = makeAddr(0x7F000001u, 27336);
        const Addr gAddr = makeAddr(0x7F000001u, 27337);
        hostLink.start(Link::Role::Host, 0, who(611, 1), 0);
        guestLink.start(Link::Role::Guest, hAddr, who(622, 2), 0);
        uint32_t now = 0;
        for (int i = 0; i < 40 && hostLink.state() != Link::State::Connected; ++i) {
            now += 20;
            hostLink.tick(now); guestLink.tick(now);
            hostLink.flush(now); guestLink.flush(now);
            for (auto& o : guestLink.outbox()) hostLink.onPacket(gAddr, o.data.data(), o.data.size(), now);
            guestLink.outbox().clear();
            for (auto& o : hostLink.outbox()) guestLink.onPacket(hAddr, o.data.data(), o.data.size(), now);
            hostLink.outbox().clear();
        }
        CHECK(hostLink.state() == Link::State::Connected);

        EntitySync es(true);
        Description dMis{};
        dMis.kind = Thing::Vehicle;
        dMis.model = 0x11112222ull;
        dMis.flags = kDescMission;
        EntityFrame fFar{};
        fFar.pos = {210.f, 0.f, 10.f};
        fFar.timeMs = now;
        const NetId misId = es.add(dMis, fFar, EntityPriority::Mission);

        Description dAmb{};
        dAmb.kind = Thing::Vehicle;
        dAmb.model = 0x33334444ull;
        dAmb.flags = 0;
        const NetId ambId = es.add(dAmb, fFar, EntityPriority::Ambient);

        EntityConfig cfg{};
        cfg.missionEnterDist = 235.f;
        cfg.missionLeaveDist = 250.f;
        Pacer pacer;
        pacer.configure(30.f, 0);
        es.publish(hostLink, pacer, Vec3{0.f, 0.f, 10.f}, now, cfg);
        const auto* misItem = es.find(misId);
        const auto* ambItem = es.find(ambId);
        CHECK(misItem && misItem->visible);
        CHECK(ambItem && !ambItem->visible);
    }
}
