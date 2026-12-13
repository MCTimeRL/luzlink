#include "luzlink/explosions.h"

static void testExplosions() {
    // 1. Wire round-trip for all S3.7 sub-kinds on Ev::ProjectileExplosion (18).
    {
        ProjectileExplosionEvent e{};
        e.sub = ExplosionSubKind::Explosion;
        e.eventId = 42;
        e.timeMs = 123456;
        e.pos = {123.45f, -678.90f, 12.34f};
        e.explosionType = 7;
        e.damageScale = 0.8f;
        e.cameraShake = 1.75f;
        e.sourceNetId = 0x0012;
        e.flags = kExplFlagAudible | kExplFlagVehicleBlast;
        auto wire = encodeEvent(e);
        CHECK(eventKind(wire) == static_cast<uint8_t>(Ev::ProjectileExplosion));
        ProjectileExplosionEvent dec{};
        CHECK(decodeEvent(wire, dec));
        CHECK(dec.sub == ExplosionSubKind::Explosion && dec.eventId == 42 && dec.timeMs == 123456);
        CHECK(near(dec.pos.x, 123.45f, 0.02f) && near(dec.pos.y, -678.90f, 0.02f) && near(dec.pos.z, 12.34f, 0.02f));
        CHECK(dec.explosionType == 7 && near(dec.damageScale, 0.8f, 0.01f) && near(dec.cameraShake, 1.75f, 0.02f));
        CHECK(dec.sourceNetId == 0x0012 && dec.flags == (kExplFlagAudible | kExplFlagVehicleBlast));

        // Truncated & trailing bytes must fail.
        for (size_t cut = 0; cut < wire.size(); ++cut) {
            std::vector<uint8_t> shortBuf(wire.begin(), wire.begin() + static_cast<ptrdiff_t>(cut));
            ProjectileExplosionEvent bad{};
            CHECK(!decodeEvent(shortBuf, bad));
        }
        auto extra = wire;
        extra.push_back(0xAA);
        ProjectileExplosionEvent badExtra{};
        CHECK(!decodeEvent(extra, badExtra));
    }

    // 2. FireStart, FireStop & EntityFire wire round-trips + invalid rejection.
    {
        ProjectileExplosionEvent fs{};
        fs.sub = ExplosionSubKind::FireStart;
        fs.eventId = 77;
        fs.timeMs = 5000;
        fs.fireId = 9;
        fs.pos = {-10.5f, 20.25f, 3.5f};
        fs.ttlMs = 20000;
        fs.radius = 3.25f;
        fs.flags = kExplFlagAudible;
        auto wire = encodeEvent(fs);
        ProjectileExplosionEvent dec{};
        CHECK(decodeEvent(wire, dec) && dec.sub == ExplosionSubKind::FireStart && dec.fireId == 9);
        CHECK(dec.ttlMs == 20000 && near(dec.radius, 3.25f, 0.02f));

        ProjectileExplosionEvent fstop{};
        fstop.sub = ExplosionSubKind::FireStop;
        fstop.eventId = 78;
        fstop.timeMs = 25000;
        fstop.fireId = 9;
        fstop.pos = {-10.5f, 20.25f, 3.5f};
        fstop.radius = 3.25f;
        auto wireStop = encodeEvent(fstop);
        ProjectileExplosionEvent decStop{};
        CHECK(decodeEvent(wireStop, decStop) && decStop.sub == ExplosionSubKind::FireStop && decStop.fireId == 9);

        ProjectileExplosionEvent ef{};
        ef.sub = ExplosionSubKind::EntityFire;
        ef.eventId = 79;
        ef.timeMs = 26000;
        ef.sourceNetId = 0x8003;
        ef.entityOnFire = true;
        auto wireEf = encodeEvent(ef);
        ProjectileExplosionEvent decEf{};
        CHECK(decodeEvent(wireEf, decEf) && decEf.sub == ExplosionSubKind::EntityFire && decEf.sourceNetId == 0x8003 &&
              decEf.entityOnFire);

        // Reject zero eventId, zero fireId, invalid flags, out-of-world pos, invalid sub-tag, invalid bool.
        auto badId = wire;
        badId[3] = badId[4] = badId[5] = badId[6] = 0;
        CHECK(!decodeEvent(badId, dec));

        auto badSub = wire;
        badSub[2] = 99;
        CHECK(!decodeEvent(badSub, dec));

        auto badEfBool = wireEf;
        badEfBool.back() = 2;
        CHECK(!decodeEvent(badEfBool, decEf));

        // Out-of-world position rejected on Explosion decode.
        ProjectileExplosionEvent oob{};
        oob.sub = ExplosionSubKind::Explosion;
        oob.eventId = 1;
        oob.pos = {0.f, 0.f, 0.f};
        auto oobWire = encodeEvent(oob);
        // Overwrite pos.x with 6000000 (> kWorldLimit / 0.01 = 5000000); offset = 2(head)+1(sub)+4(id)+4(time) = 11
        int32_t huge = 6000000;
        std::memcpy(oobWire.data() + 11, &huge, 4);
        CHECK(!decodeEvent(oobWire, dec));
    }

    // 3. Random junk fuzzing on Ev::ProjectileExplosion decoder (must never crash).
    {
        uint32_t rng = 0x37371234u;
        auto nextByte = [&]() -> uint8_t {
            rng = rng * 1664525u + 1013904223u;
            return static_cast<uint8_t>(rng >> 24);
        };
        for (int i = 0; i < 250; ++i) {
            std::vector<uint8_t> junk(static_cast<size_t>(nextByte() % 48));
            for (auto& b : junk) b = nextByte();
            if (junk.size() >= 2) {
                junk[0] = static_cast<uint8_t>(Msg::Event);
                junk[1] = static_cast<uint8_t>(Ev::ProjectileExplosion);
            }
            ProjectileExplosionEvent out{};
            (void)decodeEvent(junk, out);
        }
        CHECK(true);
    }

    // 4. ExplosionSync state machine: safe damageScale=0 default, allowRemoteDamage=true, echo suppression, replay,
    // rate limit, fire TTL expiry & wraparound safety.
    {
        ExplosionSync host, guest;
        ExplosionConfig cfg{};
        cfg.enabled = true;
        cfg.allowRemoteDamage = false;  // default safe
        cfg.syncFires = true;
        cfg.fireTtlMs = 15000;
        cfg.maxExplosionsPerSec = 3;
        host.configure(cfg);
        guest.configure(cfg);
        host.reset(true);
        guest.reset(false);

        const uint32_t t0 = 0xFFFFFF00u;  // test near uint32_t wraparound!
        ProjectileExplosionEvent ev{};
        CHECK(guest.recordLocalExplosion({10.f, 20.f, 5.f}, 2, 1.f, true, false, 1.5f, 0x8001, true, t0, ev));
        // Duplicate at nearly same position within localDedupMs is suppressed.
        ProjectileExplosionEvent dup{};
        CHECK(!guest.recordLocalExplosion({11.f, 20.5f, 5.f}, 2, 1.f, true, false, 1.5f, 0x8001, true, t0 + 100, dup));

        // Host receives guest explosion -> damageScale forced to 0.0f by default, wanted crime hook = true!
        ExplosionApply apply{};
        CHECK(host.onRemoteEvent(ev, t0 + 50, true, &apply));
        CHECK(apply.valid && near(apply.effectiveDamageScale, 0.f, 1e-6f));
        CHECK(apply.audible && !apply.invisible && near(apply.cameraShake, 1.5f, 0.02f));
        CHECK(apply.sourceNetId == 0x8001 && apply.vehicleBlast && apply.reportCrimeToWanted);

        // Replay with same eventId must be rejected.
        ExplosionApply replayApply{};
        CHECK(!host.onRemoteEvent(ev, t0 + 80, true, &replayApply));
        CHECK(host.stats().explosionsRejectedReplay == 1);

        // Echo suppression: host's local scanner detects the blast it just played -> suppressed!
        CHECK(host.isEchoSuppressed({10.5f, 20.f, 5.f}, t0 + 300));
        ProjectileExplosionEvent echoEv{};
        CHECK(!host.recordLocalExplosion({10.5f, 20.f, 5.f}, 2, 1.f, true, false, 1.f, 0, false, t0 + 300, echoEv));
        CHECK(host.stats().explosionsSuppressedEcho == 1);
        // After echoSuppressMs across wraparound, host can emit normally again.
        CHECK(!host.isEchoSuppressed({10.5f, 20.f, 5.f}, t0 + 2000));

        // allowRemoteDamage = true lets scaled damage pass through on guest.
        ExplosionConfig dmgCfg = cfg;
        dmgCfg.allowRemoteDamage = true;
        guest.configure(dmgCfg);
        ProjectileExplosionEvent hostBlast{};
        CHECK(host.recordLocalExplosion({50.f, 60.f, 5.f}, 4, 0.75f, true, false, 1.f, 0, false, t0 + 2100, hostBlast));
        ExplosionApply dmgApply{};
        CHECK(guest.onRemoteEvent(hostBlast, t0 + 2150, false, &dmgApply));
        CHECK(dmgApply.valid && near(dmgApply.effectiveDamageScale, 0.75f, 0.02f) && !dmgApply.reportCrimeToWanted);

        // Rate limit: max 3 explosions/sec -> 4th within same second dropped.
        ExplosionSync limiter;
        limiter.configure(cfg);
        limiter.reset(true);
        ProjectileExplosionEvent rEv{};
        CHECK(limiter.recordLocalExplosion({0.f, 0.f, 0.f}, 0, 1.f, true, false, 1.f, 0, false, 1000, rEv));
        CHECK(limiter.recordLocalExplosion({30.f, 0.f, 0.f}, 0, 1.f, true, false, 1.f, 0, false, 1100, rEv));
        CHECK(limiter.recordLocalExplosion({60.f, 0.f, 0.f}, 0, 1.f, true, false, 1.f, 0, false, 1200, rEv));
        CHECK(!limiter.recordLocalExplosion({90.f, 0.f, 0.f}, 0, 1.f, true, false, 1.f, 0, false, 1300, rEv));
        CHECK(limiter.stats().explosionsDroppedRate == 1);
        CHECK(limiter.recordLocalExplosion({90.f, 0.f, 0.f}, 0, 1.f, true, false, 1.f, 0, false, 2200, rEv));

        // Fire lifecycle: start -> refresh (no spam) -> remote start -> TTL expiry across wraparound -> clean reset.
        ProjectileExplosionEvent fireStart{};
        CHECK(host.recordLocalFire({100.f, 200.f, 10.f}, 3.f, 5000, t0, fireStart));
        CHECK(fireStart.sub == ExplosionSubKind::FireStart && fireStart.fireId != 0);
        // Nearby fire within 3 m refreshes TTL without emitting duplicate FireStart.
        ProjectileExplosionEvent fireDup{};
        CHECK(!host.recordLocalFire({101.f, 200.5f, 10.f}, 3.f, 5000, t0 + 1000, fireDup));

        ActiveFire remoteFire{};
        CHECK(guest.onRemoteEvent(fireStart, t0 + 40, false, nullptr, &remoteFire));
        CHECK(remoteFire.fireId == fireStart.fireId && guest.remoteFires().size() == 1);
        guest.bindRemoteFireHandle(remoteFire.fireId, 777);

        // Advance past TTL -> guest expires remote fire and emits FireStopCommand.
        std::vector<ProjectileExplosionEvent> sendStops;
        std::vector<FireStopCommand> remoteStops;
        guest.tick(t0 + 6000, sendStops, remoteStops);
        CHECK(remoteStops.size() == 1 && remoteStops[0].fireId == fireStart.fireId &&
              remoteStops[0].localHandle == 777);
        CHECK(guest.remoteFires().empty());

        // Reset extinguishes any still-active remote fires.
        ProjectileExplosionEvent fireStart2{};
        CHECK(host.recordLocalFire({300.f, 400.f, 10.f}, 2.f, 20000, t0 + 7000, fireStart2));
        CHECK(guest.onRemoteEvent(fireStart2, t0 + 7050, false, nullptr, &remoteFire));
        auto resetStops = guest.reset(false);
        CHECK(resetStops.size() == 1 && resetStops[0].fireId == fireStart2.fireId);
    }

    // 5. End-to-end delivery over encrypted Link + SimNet with 30% packet loss + S1.9 TrafficLog verification.
    {
        Link host, guest;
        TrafficLog hLog, gLog;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);
        const Addr hAddr = makeAddr(0x7F000001u, 27380), gAddr = makeAddr(0x7F000001u, 27381);
        host.start(Link::Role::Host, 0, who(1, 1), 0);
        guest.start(Link::Role::Guest, hAddr, who(2, 2), 0);

        NetProfile lossy{"Loss30", 35, 10, 0.30f, 0.05f};
        SimNet toHost(lossy, 0x37A1u), toGuest(lossy, 0x37B2u);
        ExplosionSync hSync, gSync;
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
            for (const auto& d : host.inbox()) {
                if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::ProjectileExplosion)) {
                    ProjectileExplosionEvent ev{};
                    if (decodeEvent(d.data, ev)) hSync.onRemoteEvent(ev, t, true);
                }
            }
            host.inbox().clear();
            for (const auto& d : guest.inbox()) {
                if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::ProjectileExplosion)) {
                    ProjectileExplosionEvent ev{};
                    if (decodeEvent(d.data, ev)) gSync.onRemoteEvent(ev, t, false);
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

        // Send 3 explosions + 2 fires under 30% packet loss; reliable channel must deliver all 5 intact.
        for (int k = 0; k < 3; ++k) {
            ProjectileExplosionEvent ev{};
            CHECK(host.state() == Link::State::Connected);
            CHECK(hSync.recordLocalExplosion({static_cast<float>(k * 25), 10.f, 5.f}, static_cast<int16_t>(k), 1.f,
                                             true, false, 1.f, 0, false, now + static_cast<uint32_t>(k * 50), ev));
            CHECK(host.post(encodeEvent(ev)));
        }
        for (int k = 0; k < 2; ++k) {
            ProjectileExplosionEvent fev{};
            CHECK(gSync.recordLocalFire({static_cast<float>(k * 12), -20.f, 5.f}, 2.5f, 20000,
                                        now + static_cast<uint32_t>(k * 50), fev));
            CHECK(guest.post(encodeEvent(fev)));
        }
        for (int i = 0; i < 300; ++i) pump(now += 25);

        CHECK(gSync.stats().explosionsRecv == 3);
        CHECK(hSync.stats().firesRecv == 2);
        CHECK(gLog.advance(now + 1100, guest.stats(), 1.f, SyncLevel::Ok));
        CHECK(gLog.latest().evIn[static_cast<size_t>(EvKind::ProjectileExplosion)].count == 3);
        const std::string hdr = TrafficLog::csvHeader();
        const std::string row = TrafficLog::csvRow(gLog.latest());
        CHECK(hdr.find("ev_expl_in,ev_expl_out") != std::string::npos);
        CHECK(std::count(hdr.begin(), hdr.end(), ',') == std::count(row.begin(), row.end(), ','));
    }
}
