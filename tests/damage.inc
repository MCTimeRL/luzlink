// S5.5 (Nahkampf & Takedowns) + S5.6 (Treffer & Schaden, inkl. S5.7 Todesbestaetigung & S5.9 Friendly Fire) unit tests.
#include "luzlink/damage.h"

static void testDamage() {
    // 1. Wire codecs: DamageEvent (40 B), MeleeEvent (32 B), AimOrMeleeState (15 B).
    {
        DamageEvent hit;
        hit.op = DamageOp::Hit;
        hit.target = DamageTarget::SharedPed;
        hit.flags = kDmgFlagHeadshot | kDmgFlagMelee;
        hit.netId = 42;
        hit.hitId = 7;
        hit.weapon = 0x63701876u;
        hit.bone = 31086;
        hit.setRawDamage(37.5f);
        hit.hitPos = {-1234.56f, 2345.67f, 18.25f};
        hit.impulse = {4.25f, -3.50f, 1.75f};

        auto bytes = encodeEvent(hit);
        CHECK(bytes.size() == 40);
        CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::Damage));
        DamageEvent dec;
        CHECK(decodeEvent(bytes, dec));
        CHECK(dec.op == DamageOp::Hit && dec.target == DamageTarget::SharedPed && dec.flags == hit.flags &&
              dec.netId == 42 && dec.hitId == 7 && dec.weapon == 0x63701876u && dec.bone == 31086 &&
              near(dec.rawDamage(), 37.5f, 0.05f) && near(dec.hitPos, hit.hitPos, 0.02f) &&
              near(dec.impulse, hit.impulse, 0.02f));

        // Truncation & trailing bytes rejected.
        auto cut = bytes;
        cut.pop_back();
        CHECK(!decodeEvent(cut, dec));
        auto extra = bytes;
        extra.push_back(0);
        CHECK(!decodeEvent(extra, dec));

        // Invalid fields rejected: bad op, bad target, bad flags, reserved!=0, rawTenths>10000, bad netId combos.
        auto bad = bytes;
        bad[2] = 9;
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[3] = 9;
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[4] = 0x80;
        CHECK(!decodeEvent(bad, dec));
        bad = bytes;
        bad[5] = 1;
        CHECK(!decodeEvent(bad, dec));
        // Partner with netId != 0 rejected.
        DamageEvent badPartner = hit;
        badPartner.target = DamageTarget::Partner;
        badPartner.netId = 5;
        CHECK(!decodeEvent(encodeEvent(badPartner), dec));
        // SharedPed with netId == 0 rejected.
        DamageEvent badPed = hit;
        badPed.netId = 0;
        CHECK(!decodeEvent(encodeEvent(badPed), dec));
        // Hit with rawDamage == 0 rejected.
        DamageEvent zeroDmg = hit;
        zeroDmg.rawDamageTenths = 0;
        CHECK(!decodeEvent(encodeEvent(zeroDmg), dec));

        // Killed & FriendlyFireSync round-trip.
        DamageEvent killed;
        killed.op = DamageOp::Killed;
        killed.target = DamageTarget::SharedPed;
        killed.flags = kDmgFlagLethal | kDmgFlagHeadshot;
        killed.netId = 99;
        killed.hitId = 11;
        killed.weapon = 0x9FCAD864u;
        killed.bone = 31086;
        killed.hitPos = {100.f, -200.f, 10.f};
        killed.impulse = {0.f, 8.f, 2.f};
        CHECK(decodeEvent(encodeEvent(killed), dec) && dec.op == DamageOp::Killed && dec.netId == 99 &&
              dec.hitId == 11);

        DamageEvent ff;
        ff.op = DamageOp::FriendlyFireSync;
        ff.target = DamageTarget::None;
        ff.flags = kDmgFlagFriendlyFire;
        CHECK(decodeEvent(encodeEvent(ff), dec) && dec.op == DamageOp::FriendlyFireSync &&
              (dec.flags & kDmgFlagFriendlyFire) != 0);

        // MeleeEvent (30 B).
        MeleeEvent me;
        me.seq = 12;
        me.kind = MeleeKind::Takedown;
        me.target = DamageTarget::SharedPed;
        me.targetNetId = 77;
        me.weapon = 0xA2719263u;
        me.actionHash = 0x12345678u;
        me.timeMs = 54321;
        me.heading = -1.25f;
        me.impulse = {2.5f, -1.5f, 0.5f};
        auto mbytes = encodeEvent(me);
        CHECK(mbytes.size() == 30);
        CHECK(eventKind(mbytes) == static_cast<uint8_t>(Ev::Melee));
        MeleeEvent mdec;
        CHECK(decodeEvent(mbytes, mdec) && mdec.seq == 12 && mdec.kind == MeleeKind::Takedown &&
              mdec.target == DamageTarget::SharedPed && mdec.targetNetId == 77 && mdec.weapon == me.weapon &&
              mdec.actionHash == me.actionHash && mdec.timeMs == 54321 && near(mdec.heading, me.heading, 0.01f) &&
              near(mdec.impulse, me.impulse, 0.02f));
        auto mcut = mbytes;
        mcut.pop_back();
        CHECK(!decodeEvent(mcut, mdec));
        auto mextra = mbytes;
        mextra.push_back(0);
        CHECK(!decodeEvent(mextra, mdec));
        MeleeEvent mbad = me;
        mbad.seq = 0;
        CHECK(!decodeEvent(encodeEvent(mbad), mdec));
        mbad = me;
        mbad.target = DamageTarget::Partner;
        mbad.targetNetId = 3;
        CHECK(!decodeEvent(encodeEvent(mbad), mdec));

        // AimOrMeleeState (15 B).
        AimOrMeleeState am;
        am.timeMs = 98765;
        am.flags = kMeleeStateInCombat | kMeleeStateSwinging;
        am.target = DamageTarget::SharedPed;
        am.targetNetId = 55;
        am.weapon = 0xA2719263u;
        am.swingSeq = 9;
        Writer w;
        encode(am, w);
        CHECK(w.bytes().size() == 15);
        CHECK(peekType(w.bytes().data(), w.bytes().size()) == static_cast<uint8_t>(Msg::AimOrMelee));
        Reader r(w.bytes().data() + 1, w.bytes().size() - 1);
        AimOrMeleeState amdec;
        CHECK(decode(r, amdec) && amdec == am);
        Reader rshort(w.bytes().data() + 1, w.bytes().size() - 2);
        CHECK(!decode(rshort, amdec));
        auto ambad = w.bytes();
        ambad[5] = 0xF0;  // invalid flag bits
        Reader rbad(ambad.data() + 1, ambad.size() - 1);
        CHECK(!decode(rbad, amdec));

        // 256x deterministic junk fuzzing on all 3 codecs: must never crash.
        uint32_t seed = 0x55561234u;
        auto rnd = [&]() {
            seed = seed * 1664525u + 1013904223u;
            return seed;
        };
        for (int i = 0; i < 256; ++i) {
            const size_t len = rnd() % 64;
            std::vector<uint8_t> junk(len);
            for (size_t j = 0; j < len; ++j) junk[j] = static_cast<uint8_t>(rnd() >> 16);
            if (len >= 2) {
                junk[0] = static_cast<uint8_t>(Msg::Event);
                junk[1] = static_cast<uint8_t>(Ev::Damage);
                (void)decodeEvent(junk, dec);
                junk[1] = static_cast<uint8_t>(Ev::Melee);
                (void)decodeEvent(junk, mdec);
            }
            if (len >= 1) {
                Reader rj(junk.data() + 1, junk.size() - 1);
                (void)decode(rj, amdec);
            }
        }
        CHECK(true);
    }

    // 2. Bone helpers & GTA VI 6-zone armour deduction.
    {
        CHECK(isHeadshotBone(31086) && isHeadshotBone(39317) && !isHeadshotBone(24818));
        CHECK(armourZoneForBone(31086) == 0);
        CHECK(armourZoneForBone(24818) == 1);
        CHECK(armourZoneForBone(45509) == 2);
        CHECK(armourZoneForBone(40269) == 3);
        CHECK(armourZoneForBone(58271) == 4);
        CHECK(armourZoneForBone(51826) == 5);

        ArmourZones z;
        z.cur.fill(-1.f);
        z.max.fill(-1.f);
        z.cur[1] = 30.f;
        z.max[1] = 100.f;  // only torso vest active

        // Torso hit 20 -> absorbed by zone 1, HP untouched, inactive slots stay -1.
        auto r1 = applyDamageToVitals(200, z, 20.f, 24818, false, 1.5f);
        CHECK(r1.usedZone == 1 && near(r1.armourAbsorbed, 20.f, 0.01f) && r1.newHp == 200 && !r1.armourBroken &&
              !r1.lethal && z.cur[0] == -1.f && z.max[0] == -1.f);

        // Headshot 30 * 1.5 = 45 -> zone 0 inactive, falls back to zone 1 (10 left -> breaks armour), 35 to HP.
        auto r2 = applyDamageToVitals(200, z, 30.f, 31086, true, 1.5f);
        CHECK(r2.usedZone == 1 && near(r2.armourAbsorbed, 10.f, 0.01f) && r2.armourBroken && r2.newHp == 165 &&
              !r2.lethal && near(z.cur[1], 0.f, 0.01f));

        // Lethal hit clamps HP at 0.
        auto r3 = applyDamageToVitals(50, z, 120.f, 24818, false, 1.5f);
        CHECK(r3.newHp == 0 && r3.lethal && r3.usedZone == -1);
    }

    // 3. CombatSync: aggregation, rate guard + 32-bit wrap, dedup, Friendly Fire, S5.7 Killed, S5.5 Melee.
    {
        CombatSync host, guest;
        CombatConfig cfg;
        cfg.damageEnabled = true;
        cfg.friendlyFire = false;
        cfg.meleeSync = true;
        cfg.deathConfirm = true;
        cfg.maxHitsPerSec = 16;
        cfg.meleeCooldownMs = 200;
        host.configure(cfg);
        guest.configure(cfg);
        host.reset(true, 100);
        guest.reset(false, 100);

        // Shotgun: 8 pellets in the same tick on SharedPed 10 -> 1 aggregated DamageEvent.
        for (int p = 0; p < 8; ++p) {
            guest.queueLocalHit(DamageTarget::SharedPed, 10, 0x1D073A89u, (p == 3 ? 31086 : 24818), 12.f,
                                {10.f, 20.f, 1.f}, {1.f, 0.f, 0.f}, false, false, 1000);
        }
        auto gd = guest.tick(1000);
        CHECK(gd.outgoingDamage.size() == 1);
        CHECK(guest.stats().hitsAggregated == 7);
        CHECK(near(gd.outgoingDamage[0].rawDamage(), 96.f, 0.2f));
        CHECK((gd.outgoingDamage[0].flags & kDmgFlagHeadshot) != 0);

        // Host receives hit -> applies 2.0x headshot multiplier; duplicate hitId ignored.
        host.onDamageEvent(gd.outgoingDamage[0], 1010);
        host.onDamageEvent(gd.outgoingDamage[0], 1015);
        auto hd = host.tick(1020);
        CHECK(hd.entityDamage.size() == 1 && hd.entityDamage[0].netId == 10 &&
              near(hd.entityDamage[0].effectiveDamage, 192.f, 0.5f));
        CHECK(host.stats().hitsDeduped == 1);

        // S5.7: Host confirms NPC death -> Guest receives pedKills order.
        host.emitPedKilled(10, 0x1D073A89u, 31086, {10.f, 20.f, 1.f}, {5.f, 0.f, 1.f});
        hd = host.tick(1030);
        CHECK(hd.outgoingDamage.size() == 1 && hd.outgoingDamage[0].op == DamageOp::Killed);
        guest.onDamageEvent(hd.outgoingDamage[0], 1040);
        gd = guest.tick(1040);
        CHECK(gd.pedKills.size() == 1 && gd.pedKills[0].netId == 10 && guest.stats().killsRecv == 1);

        // S5.9 Friendly Fire defense-in-depth: blocked on sender when OFF, AND blocked on receiver if forged.
        guest.queueLocalHit(DamageTarget::Partner, 0, 0x63701876u, 24818, 25.f, {}, {}, false, false, 1100);
        gd = guest.tick(1100);
        CHECK(gd.outgoingDamage.empty() && guest.stats().friendlyFireBlocked == 1);

        DamageEvent forged;
        forged.op = DamageOp::Hit;
        forged.target = DamageTarget::Partner;
        forged.flags = kDmgFlagFriendlyFire;
        forged.hitId = 999;
        forged.setRawDamage(25.f);
        host.onDamageEvent(forged, 1110);
        hd = host.tick(1110);
        CHECK(hd.partnerDamage.empty() && host.stats().friendlyFireBlocked == 1);

        // Host enables Friendly Fire -> emits FriendlyFireSync; Guest still needs local toggle too.
        host.setFriendlyFire(true, 1200);
        hd = host.tick(1200);
        CHECK(hd.friendlyFireChanged && hd.effectiveFriendlyFire && hd.outgoingDamage.size() == 1 &&
              hd.outgoingDamage[0].op == DamageOp::FriendlyFireSync);
        guest.onDamageEvent(hd.outgoingDamage[0], 1210);
        CHECK(guest.hostFriendlyFire() && !guest.effectiveFriendlyFire());  // guest local still OFF
        guest.setFriendlyFire(true, 1220);
        CHECK(guest.effectiveFriendlyFire());
        guest.queueLocalHit(DamageTarget::Partner, 0, 0x63701876u, 24818, 20.f, {}, {}, false, false, 1230);
        gd = guest.tick(1230);
        CHECK(gd.outgoingDamage.size() == 1);
        host.onDamageEvent(gd.outgoingDamage[0], 1240);
        hd = host.tick(1240);
        CHECK(hd.partnerDamage.size() == 1 && near(hd.partnerDamage[0].rawDamage, 20.f, 0.1f));

        // Rate guard across 32-bit timer wraparound.
        CombatSync rl;
        rl.configure(cfg);
        rl.reset(true, 0xFFFFFE00u);
        uint32_t sentTotal = 0;
        for (int i = 0; i < 24; ++i) {
            const uint32_t t = 0xFFFFFE00u + static_cast<uint32_t>(i * 20);  // wraps past 0xFFFFFFFF -> 0x000000E0
            rl.queueLocalHit(DamageTarget::SharedPed, static_cast<NetId>(1 + i), 1, 24818, 10.f, {}, {}, false, false,
                             t);
            auto d = rl.tick(t);
            sentTotal += static_cast<uint32_t>(d.outgoingDamage.size());
        }
        CHECK(sentTotal == 16 && rl.stats().hitsRateDropped == 8);
        // After 1050 ms past wrap, window clears and hits flow again.
        rl.queueLocalHit(DamageTarget::SharedPed, 99, 1, 24818, 10.f, {}, {}, false, false, 0x00000300u);
        CHECK(rl.tick(0x00000300u).outgoingDamage.size() == 1);

        // S5.5 Melee cooldown, Takedown bypass, dedup & AimOrMelee 0 Hz idle / 5 Hz active.
        CHECK(guest.queueLocalMelee(MeleeKind::Strike, DamageTarget::SharedPed, 10, 0xA2719263u, 1, 0.5f, {2, 0, 0},
                                    2000));
        CHECK(!guest.queueLocalMelee(MeleeKind::Kick, DamageTarget::SharedPed, 10, 0xA2719263u, 2, 0.5f, {2, 0, 0},
                                     2100));  // inside 200 ms cooldown
        CHECK(guest.queueLocalMelee(MeleeKind::Takedown, DamageTarget::SharedPed, 10, 0xA2719263u, 3, 0.5f, {3, 0, 0},
                                    2120));  // Takedown bypasses cooldown
        gd = guest.tick(2120);
        CHECK(gd.outgoingMelee.size() == 2 && guest.stats().takedownsSent == 1);
        host.onMeleeEvent(gd.outgoingMelee[0], 2130);
        host.onMeleeEvent(gd.outgoingMelee[0], 2135);  // duplicate seq ignored
        host.onMeleeEvent(gd.outgoingMelee[1], 2140);
        hd = host.tick(2140);
        CHECK(hd.meleeOrders.size() == 2 && host.stats().meleeDeduped == 1 && host.stats().takedownsRecv == 1);

        AimOrMeleeState idle{3000, 0, DamageTarget::None, 0, 0, 0}, outSt;
        CHECK(!guest.sampleAimOrMelee(idle, 3000, outSt));  // 0 Hz idle
        AimOrMeleeState active{3050, kMeleeStateInCombat, DamageTarget::SharedPed, 10, 0xA2719263u, 1};
        CHECK(guest.sampleAimOrMelee(active, 3050, outSt));  // immediate edge
        active.timeMs = 3100;
        CHECK(!guest.sampleAimOrMelee(active, 3100, outSt));  // < 200 ms
        active.timeMs = 3260;
        CHECK(guest.sampleAimOrMelee(active, 3260, outSt));  // 5 Hz refresh
        host.onRemoteAimOrMelee(outSt, 3270);
        CHECK(host.hasPeerAimOrMelee() && host.peerAimOrMelee().timeMs == 3260);
        AimOrMeleeState older = outSt;
        older.timeMs = 3100;
        host.onRemoteAimOrMelee(older, 3280);
        CHECK(host.peerAimOrMelee().timeMs == 3260);  // older rejected
    }

    // 4. Encrypted Link + SimNet (30% loss) + TrafficLog CSV alignment + .lzlg Recording round-trip.
    {
        Link host, guest;
        TrafficLog hLog, gLog;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);
        const Addr hAddr = makeAddr(0x7F000001u, 27328);
        const Addr gAddr = makeAddr(0x7F000001u, 27329);
        host.start(Link::Role::Host, 0, who(111, 1), 0);
        guest.start(Link::Role::Guest, hAddr, who(222, 2), 0);
        const NetProfile loss30{"loss30", 25, 5, 0.30f, 0.f};
        SimNet g2h(loss30, 0x5561u), h2g(loss30, 0x5562u);

        auto pump = [&](uint32_t t) {
            host.tick(t);
            guest.tick(t);
            host.flush(t);
            guest.flush(t);
            for (auto& o : guest.outbox()) g2h.send(t, o.data);
            guest.outbox().clear();
            for (auto& o : host.outbox()) h2g.send(t, o.data);
            host.outbox().clear();
            std::vector<uint8_t> pkt;
            while (g2h.receive(t, pkt)) host.onPacket(gAddr, pkt.data(), pkt.size(), t);
            while (h2g.receive(t, pkt)) guest.onPacket(hAddr, pkt.data(), pkt.size(), t);
        };

        uint32_t now = 0;
        for (int i = 0; i < 120 && (host.state() != Link::State::Connected || guest.state() != Link::State::Connected);
             ++i)
            pump(now += 30);
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        DamageEvent hit;
        hit.op = DamageOp::Hit;
        hit.target = DamageTarget::SharedPed;
        hit.flags = kDmgFlagHeadshot;
        hit.netId = 7;
        hit.hitId = 1;
        hit.weapon = 0x63701876u;
        hit.bone = 31086;
        hit.setRawDamage(50.f);
        guest.post(encodeEvent(hit));

        MeleeEvent melee;
        melee.seq = 1;
        melee.kind = MeleeKind::Takedown;
        melee.target = DamageTarget::SharedPed;
        melee.targetNetId = 7;
        melee.timeMs = now;
        guest.post(encodeEvent(melee));

        AimOrMeleeState am{now, kMeleeStateInCombat | kMeleeStateStealth, DamageTarget::SharedPed, 7, 0xA2719263u, 1};
        Writer wm;
        encode(am, wm);

        bool gotDmg = false, gotMelee = false, gotState = false;
        for (int i = 0; i < 160 && !(gotDmg && gotMelee && gotState); ++i) {
            if (!gotState && i % 4 == 0) guest.send(wm.bytes(), priorityOf(Channel::Combat), kStateKeyAimOrMelee);
            pump(now += 30);
            for (const auto& d : host.inbox()) {
                if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::Damage)) {
                    DamageEvent dec;
                    if (decodeEvent(d.data, dec) && dec.netId == 7 && dec.hitId == 1) gotDmg = true;
                } else if (d.event && eventKind(d.data) == static_cast<uint8_t>(Ev::Melee)) {
                    MeleeEvent dec;
                    if (decodeEvent(d.data, dec) && dec.kind == MeleeKind::Takedown) gotMelee = true;
                } else if (!d.event && peekType(d.data.data(), d.data.size()) == static_cast<uint8_t>(Msg::AimOrMelee)) {
                    Reader r(d.data.data() + 1, d.data.size() - 1);
                    AimOrMeleeState dec;
                    if (decode(r, dec) && dec.targetNetId == 7) gotState = true;
                }
            }
            host.inbox().clear();
        }
        CHECK(gotDmg && gotMelee && gotState);
        CHECK(hLog.advance(now + 1200, host.stats(), 1.f, SyncLevel::Ok));
        CHECK(hLog.latest().evIn[static_cast<size_t>(EvKind::Damage)].count >= 1);
        CHECK(hLog.latest().evIn[static_cast<size_t>(EvKind::Melee)].count >= 1);
        CHECK(hLog.latest().msgIn[static_cast<size_t>(MsgKind::AimOrMelee)].count >= 1);

        const std::string csvH = TrafficLog::csvHeader();
        const std::string csvR = TrafficLog::csvRow(hLog.latest());
        CHECK(csvH.find("melee_in,melee_out,ev_dmg_in,ev_dmg_out,ev_melee_in,ev_melee_out") != std::string::npos);
        CHECK(std::count(csvH.begin(), csvH.end(), ',') == std::count(csvR.begin(), csvR.end(), ','));

        // .lzlg recording round-trip with Msg::AimOrMelee.
        Recording rec;
        Writer wp;
        encode(samplePed(), wp);
        rec.messages.push_back({100, wp.bytes()});
        rec.messages.push_back({150, wm.bytes()});
        const std::wstring recPath = (std::filesystem::temp_directory_path() / L"luzlink-damage-test.lzlg").wstring();
        CHECK(saveRecording(recPath, rec));
        Recording loaded;
        CHECK(loadRecording(recPath, loaded) && loaded.messages.size() == 2);
        AimOrMeleeState recDec;
        Reader rr(loaded.messages[1].message.data() + 1, loaded.messages[1].message.size() - 1);
        CHECK(peekType(loaded.messages[1].message.data(), loaded.messages[1].message.size()) ==
                  static_cast<uint8_t>(Msg::AimOrMelee) &&
              decode(rr, recDec) && recDec == am);
        std::filesystem::remove(recPath);
    }

    // 7. Hostile NPC / police hit relay onto Partner bypasses FriendlyFire=OFF cleanly via kDmgFlagNpcHostile.
    {
        CombatConfig cfg;
        cfg.friendlyFire = false;
        CombatSync host, guest;
        host.configure(cfg);
        guest.configure(cfg);
        host.reset(true, 1000);
        guest.reset(false, 1000);

        host.queueLocalHit(DamageTarget::Partner, 0, 0x1B06D571u, 24818, 18.f, {1, 2, 3}, {1, 0, 0}, false, false,
                           1020, /*npcHostile=*/true);
        auto hd = host.tick(1020);
        CHECK(hd.outgoingDamage.size() == 1 && (hd.outgoingDamage[0].flags & kDmgFlagNpcHostile) != 0);
        guest.onDamageEvent(hd.outgoingDamage[0], 1030);
        auto gd = guest.tick(1030);
        CHECK(gd.partnerDamage.size() == 1 && gd.partnerDamage[0].npcHostile &&
              near(gd.partnerDamage[0].rawDamage, 18.f, 0.1f));
    }
}
