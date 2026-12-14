// Core offline tests for S8.1*, S8.4*, S8.7, S8.8 & S8.9 (storycoop.h / storycoop.cpp).
#include "luzlink/mission.h"
#include "luzlink/story.h"
#include "luzlink/storycoop.h"

static void testStoryCoop() {
    // 1. Strict wire non-overlap with S8.5 (Ev::Cutscene sub-type 0x85) and S8.2 (Ev::MissionState MissionOp 1..7).
    {
        std::vector<uint8_t> s85{static_cast<uint8_t>(Msg::Event), static_cast<uint8_t>(Ev::Cutscene), 0x85u, 1, 0, 0,
                                 0, 0};
        CutsceneEvent ce;
        CHECK(!decodeEvent(s85, ce));  // Must NOT claim S8.5 handoff events!

        for (uint8_t op = 1; op <= 7; ++op) {
            MissionEvent me;
            me.op = static_cast<MissionOp>(op);
            me.missionId = 42;
            me.text = "Mission";
            auto bytes = encodeEvent(me);
            StoryCoopEvent se;
            CHECK(!decodeEvent(bytes, se));  // Must NOT claim S8.2 MissionOp 1..7!
        }

        // And S8.2's MissionEvent decoder must reject our StoryCoopOp 20..26.
        for (uint8_t op = 20; op <= 26; ++op) {
            StoryCoopEvent se;
            se.op = static_cast<StoryCoopOp>(op);
            se.seq = op;
            auto bytes = encodeEvent(se);
            MissionEvent me;
            CHECK(!decodeEvent(bytes, me));
            StoryCoopEvent back;
            CHECK(decodeEvent(bytes, back));
            CHECK(back.op == se.op && back.seq == se.seq);
        }
    }

    // 2. Msg::StorySync = 16 round-trip, truncation, trailing & range checks.
    {
        StorySyncState s;
        s.timeMs = 987654;
        s.flags = kStorySyncCutscene | kStorySyncSpectateCam | kStorySyncCompanionHint | kStorySyncObjectivePos;
        s.sceneHash = 0x1234ABCDu;
        s.cutsceneTimeMs = 14500;
        s.camPos = {-120.5f, 450.25f, 22.75f};
        s.camRotRad = {-0.25f, 0.01f, 1.57f};
        s.camFov = 62.5f;
        s.companionPos = {-115.0f, 448.0f, 21.0f};
        s.companionKind = CompanionTaskKind::Combat;
        s.primaryObjPos = {300.5f, -900.25f, 14.5f};

        Writer w;
        encode(s, w);
        const auto& bytes = w.bytes();
        CHECK(peekType(bytes.data(), bytes.size()) == static_cast<uint8_t>(Msg::StorySync));
        CHECK(msgKindOf(bytes[0]) == MsgKind::StorySync);

        Reader r(bytes.data() + 1, bytes.size() - 1);
        StorySyncState d;
        CHECK(decode(r, d));
        CHECK(d.timeMs == s.timeMs && d.flags == s.flags);
        CHECK(d.sceneHash == s.sceneHash && d.cutsceneTimeMs == s.cutsceneTimeMs);
        CHECK(near(d.camPos, s.camPos, 0.02f));
        CHECK(near(d.camRotRad, s.camRotRad, 0.002f));
        CHECK(near(d.camFov, s.camFov, 0.02f));
        CHECK(near(d.companionPos, s.companionPos, 0.02f) && d.companionKind == CompanionTaskKind::Combat);
        CHECK(near(d.primaryObjPos, s.primaryObjPos, 0.02f));

        // Truncated lengths fail cleanly.
        bool allCutFail = true;
        for (size_t n = 1; n < bytes.size(); ++n) {
            Reader cut(bytes.data() + 1, n - 1);
            StorySyncState bad;
            if (decode(cut, bad)) allCutFail = false;
        }
        CHECK(allCutFail);

        // Trailing byte fails.
        auto trail = bytes;
        trail.push_back(0xAA);
        Reader rt(trail.data() + 1, trail.size() - 1);
        StorySyncState bad;
        CHECK(!decode(rt, bad));

        // Invalid flag bit fails.
        auto badFlag = bytes;
        badFlag[5] |= 0x80;
        Reader rf(badFlag.data() + 1, badFlag.size() - 1);
        CHECK(!decode(rf, bad));
    }

    // 3. CutsceneEvent (Ev::Cutscene = 30, ops 1..5) round-trip + fuzzing.
    {
        CutsceneEvent e;
        e.op = CutsceneOp::Start;
        e.sceneId = 7;
        e.sceneHash = 0xAABBCCDDu;
        e.playbackListHash = 0x11223344u;
        e.timeMs = 1234;
        e.origin = {100.f, -200.f, 30.f};
        e.yawDeg = -135.5f;
        e.flags = kCutFlagManualTest;
        e.label = "Vice Intro";
        auto bytes = encodeEvent(e);
        CutsceneEvent d;
        CHECK(decodeEvent(bytes, d));
        CHECK(d.op == CutsceneOp::Start && d.sceneId == 7 && d.sceneHash == e.sceneHash &&
              d.playbackListHash == e.playbackListHash && near(d.origin, e.origin, 0.02f) &&
              near(d.yawDeg, e.yawDeg, 0.02f) && d.label == "Vice Intro");

        for (size_t n = 0; n < bytes.size(); ++n) {
            std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + n);
            CutsceneEvent bad;
            CHECK(!decodeEvent(cut, bad));
        }

        // 500x random fuzzing on CutsceneEvent, StoryCoopEvent & StorySyncState: never crash.
        std::mt19937 rng(0x58537089u);
        for (int i = 0; i < 500; ++i) {
            const size_t len = rng() % 128;
            std::vector<uint8_t> junk(len);
            for (auto& b : junk) b = static_cast<uint8_t>(rng() & 0xFFu);
            CutsceneEvent ce;
            StoryCoopEvent se;
            StorySyncState ss;
            (void)decodeEvent(junk, ce);
            (void)decodeEvent(junk, se);
            if (!junk.empty()) {
                Reader r(junk.data() + 1, junk.size() - 1);
                (void)decode(r, ss);
            }
        }
        CHECK(true);
    }

    // 4. SaveGuardRecord INI round-trip (S8.1* H10 crash-safe sentinel).
    {
        SaveGuardRecord rec;
        rec.active = true;
        rec.pid = 12345;
        rec.backupName = "before-luzlink-story";
        rec.stagedPath = "mods\\Luz\\LuzLink\\staged-host-story.bin";
        rec.stagedHashPrefix = 0xDEADBEEFCAFEBABEull;
        rec.lockedFiles = {"C:\\Saves\\slot0\\0", "C:\\Saves\\slot0\\1"};
        const std::string ini = serializeSaveGuardIni(rec);
        SaveGuardRecord back;
        CHECK(parseSaveGuardIni(ini, back));
        CHECK(back.active && back.pid == 12345 && back.backupName == rec.backupName &&
              back.stagedPath == rec.stagedPath && back.stagedHashPrefix == rec.stagedHashPrefix &&
              back.lockedFiles.size() == 2 && back.lockedFiles[1] == "C:\\Saves\\slot0\\1");
        SaveGuardRecord bad;
        CHECK(!parseSaveGuardIni("not an ini file", bad));
    }

    // 5. Full S8.1* / S8.4* / S8.7 / S8.8 / S8.9 Host <-> Guest state machine tests.
    {
        StoryCoopSync host(true), guest(false);
        host.reset(true, 1000);
        guest.reset(false, 1000);

        auto pump = [&](uint32_t t) {
            auto dh = host.tick(t);
            for (const auto& c : dh.outgoingCutscenes) guest.onCutsceneEvent(c, t);
            for (const auto& e : dh.outgoingEvents) guest.onStoryCoopEvent(e, t);
            auto dg = guest.tick(t);
            for (const auto& c : dg.outgoingCutscenes) host.onCutsceneEvent(c, t);
            for (const auto& e : dg.outgoingEvents) host.onStoryCoopEvent(e, t);
            return std::make_pair(dh, dg);
        };

        // S8.1*: Digest mismatch detection & guest save staging ack.
        host.setLocalDigest(0x1111ull, 0xAAAAull, false, false, true, 128000, 1100);
        guest.setLocalDigest(0x2222ull, 0xBBBBull, true, false, true, 64000, 1100);
        pump(1100);
        CHECK(host.stats(1100).flowDigestKnown && !host.stats(1100).flowDigestMatch);
        CHECK(guest.stats(1100).autosaveLocked && guest.stats(1100).hasBackup);

        guest.noteGuestSaveStaged(SaveStageState::Staged, 0xAAAAull, "staged-ok", 1200);
        pump(1200);
        CHECK(guest.stats(1200).stagedReady && host.stats(1200).peerStagedReady);

        // S8.4*: Companion hint + puppet release during cutscene & 500 ms quiet window.
        host.updateHostCompanion(true, CompanionTaskKind::MoveTo, {50.f, 60.f, 5.f}, 0, "Cover alley", 1300);
        pump(1300);
        CHECK(guest.stats(1300).companionHintActive && guest.stats(1300).companionText == "Cover alley");

        // S8.7: Cutscene start (unnamed -> curtain fallback) + mutual skip vote!
        CHECK(host.startManualCutscene(0, {10.f, 20.f, 5.f}, 45.f, "Intro", 2000));
        auto pStart = pump(2000);
        CHECK(pStart.second.startCurtainFade);
        CHECK(host.shouldReleasePuppet(2100) && guest.shouldReleasePuppet(2100));
        CHECK(guest.stats(2100).cutsceneMode == CutscenePlaybackMode::GuestCurtain);

        // Mutual skip: Guest votes first -> still playing; Host votes -> SkipCommit ends both!
        CHECK(guest.requestSkipCutscene(2500));
        pump(2500);
        CHECK(host.stats(2500).peerSkipVote && host.stats(2500).cutsceneMode == CutscenePlaybackMode::HostPlaying);
        CHECK(host.requestSkipCutscene(2600));
        auto pSkip = pump(2600);
        CHECK(pSkip.second.stopCurtainFade);
        CHECK(host.stats(2600).cutsceneMode == CutscenePlaybackMode::Idle &&
              guest.stats(2600).cutsceneMode == CutscenePlaybackMode::Idle);
        // Puppet release 500 ms quiet window still active at +300 ms, cleared at +600 ms!
        CHECK(guest.shouldReleasePuppet(2900));
        CHECK(!guest.shouldReleasePuppet(3200));

        // S8.8: 4 yellow mission objectives + primary pos + checkpoint reset!
        std::vector<MissionObjectiveBlip> blips;
        for (int i = 0; i < 4; ++i) {
            MissionObjectiveBlip b;
            b.pos = {100.f * (i + 1), -50.f * i, 10.f};
            b.flags = (i == 0) ? (kObjBlipFlagPrimary | kObjBlipFlagRoute) : 0u;
            blips.push_back(b);
        }
        host.setHostObjectives(blips, "Reach the boatyard", 4000);
        pump(4000);
        CHECK(guest.stats(4000).objectiveCount == 4 && guest.stats(4000).objectiveText == "Reach the boatyard");
        Vec3 objP{};
        CHECK(guest.primaryObjectivePos(objP) && near(objP, Vec3{100.f, 0.f, 10.f}, 0.1f));

        CHECK(host.triggerCheckpointReset({150.f, -20.f, 12.f}, 1.2f, CheckpointReason::Failed, "Boatyard", 4200));
        auto pCp = pump(4200);
        CHECK(pCp.second.haveCheckpointAction && pCp.second.checkpointAction.reason == CheckpointReason::Failed &&
              near(pCp.second.checkpointAction.pos, Vec3{150.f, -20.f, 12.f}, 0.05f));

        // S8.9: Solo mission -> auto-spectate on Guest -> camera stream -> manual toggle to free-roam -> end!
        CHECK(host.setManualSoloMission(true, 99, "Solo heist", 5000));
        pump(5000);
        CHECK(guest.isSpectating());  // Auto-spectate triggered!
        pump(5050);
        CHECK(host.hostShouldStreamCamera() && host.stats(5050).peerSpectating);

        StorySyncState frame;
        CHECK(host.buildStreamFrame(5100, true, {200.f, 300.f, 25.f}, {-0.1f, 0.f, 2.2f}, 60.f, frame));
        CHECK((frame.flags & kStorySyncSpectateCam) != 0);
        CHECK(guest.onStreamFrame(frame, 5120));
        CHECK(guest.stats(5120).spectateCamFresh && near(guest.spectateCam().pos, Vec3{200.f, 300.f, 25.f}, 0.05f));

        // Guest switches freely to FreeRoam and back to Spectate!
        CHECK(guest.toggleSpectatorMode(5200));
        CHECK(!guest.isSpectating());
        CHECK(guest.toggleSpectatorMode(5300));
        CHECK(guest.isSpectating());

        // Solo mission ends -> spectator camera turns off automatically.
        CHECK(host.setManualSoloMission(false, 99, "", 5400));
        pump(5400);
        CHECK(!guest.isSpectating() && !guest.stats(5400).soloMissionActive);
    }

    // 6. uint32_t wrap-around safety across 0xFFFFFF00 -> 0x00000400.
    {
        StoryCoopSync host(true);
        host.reset(true, 0xFFFFFE00u);
        CHECK(host.startManualCutscene(0x1234u, {0, 0, 10.f}, 0.f, "Wrap", 0xFFFFFE80u));
        CHECK(host.endManualCutscene(false, 0xFFFFFF80u));
        CHECK(host.shouldReleasePuppet(0x00000100u));   // +384 ms after wrap -> still in 500 ms quiet window
        CHECK(!host.shouldReleasePuppet(0x00000300u));  // +896 ms after wrap -> quiet window expired
    }

    // 7. Encrypted Link + SimNet 30% packet loss + CSV story_in,story_out verification.
    {
        SimNet h2g(NetProfile{"loss30", 25, 8, 0.30f}, 0x8811u);
        SimNet g2h(NetProfile{"loss30", 25, 8, 0.30f}, 0x8822u);

        Link hostLink, guestLink;
        TrafficLog hostDiag, guestDiag;
        hostDiag.reset(0);
        guestDiag.reset(0);
        hostLink.setTrafficLog(&hostDiag);
        guestLink.setTrafficLog(&guestDiag);
        hostLink.start(Link::Role::Host, 0, {1, 1794606036, 0x010000, kLinkVersion, 1, "Host"}, 0);
        guestLink.start(Link::Role::Guest, 1, {2, 1794606036, 0x010000, kLinkVersion, 2, "Guest"}, 0);

        StoryCoopSync host(true), guest(false);
        host.reset(true, 0);
        guest.reset(false, 0);
        bool sentScenario = false;

        for (uint32_t t = 0; t <= 8000; t += 20) {
            hostLink.tick(t);
            guestLink.tick(t);
            hostLink.flush(t);
            guestLink.flush(t);
            for (const auto& o : hostLink.outbox()) h2g.send(t, o.data);
            hostLink.outbox().clear();
            for (const auto& o : guestLink.outbox()) g2h.send(t, o.data);
            guestLink.outbox().clear();
            std::vector<uint8_t> pkt;
            while (h2g.receive(t, pkt)) guestLink.onPacket(1, pkt.data(), pkt.size(), t);
            while (g2h.receive(t, pkt)) hostLink.onPacket(2, pkt.data(), pkt.size(), t);

            const bool bothConn = (hostLink.state() == Link::State::Connected &&
                                   guestLink.state() == Link::State::Connected);
            if (bothConn && !sentScenario) {
                sentScenario = true;
                host.setLocalDigest(0xABCDEF01ull, 0x1234ull, false, false, true, 1024, t);
                host.startManualCutscene(0x55667788u, {10.f, 20.f, 5.f}, 90.f, "LossTest", t);
                host.setHostObjectives({MissionObjectiveBlip{{50.f, 60.f, 5.f}, 15.f, 0x0490DEB3u, 0x1857A152u,
                                                             kObjBlipFlagPrimary}},
                                       "Survive 30% loss", t);
                host.setManualSoloMission(true, 7, "Solo loss", t);
            }

            if (bothConn) {
                StorySyncState st;
                if (host.buildStreamFrame(t, true, {10.f, 20.f, 15.f}, {0.f, 0.f, 1.f}, 58.f, st)) {
                    Writer w;
                    encode(st, w);
                    hostLink.send(w.bytes(), static_cast<uint8_t>(Channel::Self), kStorySyncStateKey);
                }
            }

            auto dh = host.tick(t);
            for (const auto& c : dh.outgoingCutscenes) hostLink.post(encodeEvent(c));
            for (const auto& e : dh.outgoingEvents) hostLink.post(encodeEvent(e));
            auto dg = guest.tick(t);
            for (const auto& c : dg.outgoingCutscenes) guestLink.post(encodeEvent(c));
            for (const auto& e : dg.outgoingEvents) guestLink.post(encodeEvent(e));

            for (const auto& m : guestLink.inbox()) {
                if (m.event) {
                    CutsceneEvent ce;
                    StoryCoopEvent se;
                    if (decodeEvent(m.data, ce)) guest.onCutsceneEvent(ce, t);
                    else if (decodeEvent(m.data, se)) guest.onStoryCoopEvent(se, t);
                } else if (peekType(m.data.data(), m.data.size()) == static_cast<uint8_t>(Msg::StorySync)) {
                    Reader r(m.data.data() + 1, m.data.size() - 1);
                    StorySyncState st;
                    if (decode(r, st)) guest.onStreamFrame(st, t);
                }
            }
            guestLink.inbox().clear();
            for (const auto& m : hostLink.inbox()) {
                if (m.event) {
                    CutsceneEvent ce;
                    StoryCoopEvent se;
                    if (decodeEvent(m.data, ce)) host.onCutsceneEvent(ce, t);
                    else if (decodeEvent(m.data, se)) host.onStoryCoopEvent(se, t);
                }
            }
            hostLink.inbox().clear();
            if (t % 1000 == 0 && t > 0) {
                hostDiag.advance(t, hostLink.stats(), 1.f, SyncLevel::Ok);
                guestDiag.advance(t, guestLink.stats(), 1.f, SyncLevel::Ok);
            }
        }

        CHECK(guest.stats(8000).cutscenesSynced == 1);
        CHECK(guest.stats(8000).objectiveCount == 1 && guest.stats(8000).objectiveText == "Survive 30% loss");
        CHECK(guest.isSpectating());
        CHECK(guest.stats(8000).streamIn > 0 && host.stats(8000).streamOut > 0);

        // Verify CSV header/row column count matches & includes story_in,story_out!
        const std::string hdr = TrafficLog::csvHeader();
        CHECK(hdr.find("story_in,story_out") != std::string::npos);
        CHECK(!guestDiag.history().empty());
        const std::string row = TrafficLog::csvRow(guestDiag.history().back());
        CHECK(std::count(hdr.begin(), hdr.end(), ',') == std::count(row.begin(), row.end(), ','));
    }

    // 8. S8 audit regression fixes: deterministic flowDigest, backup resolver, checkpoint speed guard & solo detect.
    {
        // Different ASLR heap addresses & scrambled dictionary node order MUST produce identical flowDigest!
        const char* pcA_act =
            "program 0x7ff611110000  runner type rec 0x10002000 (hash 0x12345678)  state rec 0x2000  provider rec 0x3000\n"
            "runner 0x44440000  state 0x55550000  active nodes 3  (runners: 0x44440000:3; the biggest is used)\n"
            "DEADBEEF 00000005 1234ABCD \n";
        const char* pcB_act =
            "program 0x7ff799990000  runner type rec 0x88887777 (hash 0x12345678)  state rec 0x9000  provider rec 0xA000\n"
            "runner 0xAAAA0000  state 0xBBBB0000  active nodes 3  (runners: 0xAAAA0000:3; the biggest is used)\n"
            "1234ABCD DEADBEEF 00000005\n";
        const char* pcA_fin =
            "program 0x1  runner type rec 0x2 (hash 0x3)  state rec 0x4  provider rec 0x5\n"
            "runner 0x6  state 0x7  finished nodes 2\n"
            "CAFEBABE 01020304 \n";
        const char* pcB_fin =
            "program 0x9  runner type rec 0x8 (hash 0x7)  state rec 0x6  provider rec 0x5\n"
            "runner 0x4  state 0x3  finished nodes 2\n"
            "01020304 CAFEBABE\n";
        const uint64_t dA = computeFlowDigestFromOutput(pcA_act, pcA_fin);
        const uint64_t dB = computeFlowDigestFromOutput(pcB_act, pcB_fin);
        CHECK(dA != 0 && dA == dB);

        // Different story progress -> different digest; error/status-only text -> 0!
        const char* pcC_act =
            "program 0x1\nrunner 0x2\nDEADBEEF 00000005 99999999\n";
        CHECK(computeFlowDigestFromOutput(pcC_act, pcA_fin) != dA);
        CHECK(computeFlowDigestFromOutput("program 0x1\nrunner 0x2  active nodes 3\n", nullptr) == 0);
        // Truncated finished dump is ignored so two PCs stay consistent on complete active nodes!
        const char* finTrunc =
            "program 0x1\nrunner 0x2\nCAFEBABE\n(listed 1 of 999: give a larger N)\n";
        CHECK(computeFlowDigestFromOutput(pcA_act, finTrunc) == computeFlowDigestFromOutput(pcB_act, nullptr));

        // Backup folder lookup from getSaveBackups() (newest-first, rejects path traversal).
        const char* backups =
            "../evil-before-luzlink-coop-activate\tbefore-luzlink-coop-activate\n"
            "20261213-213000-before-luzlink-coop-activate\tbefore-luzlink-coop-activate\n"
            "20261213-210000-before-luzlink-coop-activate\tbefore-luzlink-coop-activate\n"
            "20261213-200000-start\tstart\n";
        CHECK(findNewestBackupName(backups, "before-luzlink-coop-activate") ==
              "20261213-213000-before-luzlink-coop-activate");
        CHECK(findNewestBackupName(backups, "nonexistent").empty());

        // Checkpoint teleport guard: highway speed (50 m / 500 ms = 100 m/s) & 2.5 s hitch MUST NOT trigger!
        CHECK(!shouldTriggerCheckpointTeleport({0.f, 0.f, 0.f}, 1000, {50.f, 0.f, 0.f}, 1500));
        CHECK(!shouldTriggerCheckpointTeleport({0.f, 0.f, 0.f}, 1000, {300.f, 0.f, 0.f}, 3500));
        // Real checkpoint warp (250 m in 500 ms = 500 m/s) MUST trigger!
        CHECK(shouldTriggerCheckpointTeleport({0.f, 0.f, 0.f}, 1000, {250.f, 0.f, 0.f}, 1500));

        // Solo-mission auto-detect: parked 2nd lead in early story MUST NOT false-trigger!
        CHECK(!shouldDetectAutoSoloMission(true, false, false, false, true, false, false));
        // Real solo-locked mission (other protag was available before mission, now locked + parked) MUST trigger!
        CHECK(shouldDetectAutoSoloMission(true, false, false, false, true, true, false));
        // Cutscene active -> never trigger solo detection.
        CHECK(!shouldDetectAutoSoloMission(true, true, false, true, true, true, false));
        // Fallback without native: only triggers if secondary lead was visible before mission and vanished.
        CHECK(!shouldDetectAutoSoloMission(true, false, false, false, false, false, false));
        CHECK(shouldDetectAutoSoloMission(true, false, false, true, false, false, false));
    }

    // 9. WorldBlipsSync (0.18.0): 32-blip wire codec + host -> guest blip table replication.
    {
        static_assert(kMaxWorldBlips == 32, "kMaxWorldBlips must be 32");
        StoryCoopSync host(true), guest(false);
        host.reset(true, 1000);
        guest.reset(false, 1000);
        std::vector<WorldBlipEntry> blips;
        for (uint32_t i = 0; i < 40; ++i) {  // should clamp cleanly to kMaxWorldBlips (32)
            WorldBlipEntry b{};
            b.sourceHandle = 0x100u + i;
            b.pos = {100.f + i * 5.f, -200.f, 12.f};
            b.spriteHash = 0x2000u + i;
            b.styleHash = 0x1857A152u;
            b.colorHash = 0x44556677u;
            b.labelKeyHash = 0x8899AABBu;
            b.kind = static_cast<uint8_t>(i & 1u);
            blips.push_back(b);
        }
        host.setHostWorldBlips(blips, 1200);
        auto tick = host.tick(1200);
        bool sawWorldBlips = false;
        for (const auto& ev : tick.outgoingEvents) {
            const auto wire = encodeEvent(ev);
            StoryCoopEvent dec{};
            CHECK(decodeEvent(wire, dec));
            if (dec.op == StoryCoopOp::WorldBlipsSync) {
                sawWorldBlips = true;
                CHECK(dec.worldBlips.size() == kMaxWorldBlips);
                CHECK(dec.worldBlips[0] == blips[0]);
                CHECK(guest.onStoryCoopEvent(dec, 1220));
            }
        }
        CHECK(sawWorldBlips);
        CHECK(guest.activeWorldBlips().size() == kMaxWorldBlips);
        CHECK(guest.activeWorldBlips()[0] == blips[0]);
    }
}
