// S3.1, included in coretest.cpp to exercise its encrypted Link pair and deterministic lossy Wire.
static void testEntityCodec() {
    EntityFrame f;
    f.id = 0x8001;
    f.timeMs = 0xfffffff0;
    f.pos = {123.456f, -20.1f, 4};
    f.rot = {12, 0, 179};
    f.vel = {1, 2, 0};
    f.gait = Move::Run;
    f.pedFlags = kPedFlagFleeing | kPedFlagInVehicle;
    f.vehicleId = 0x0007;
    f.seat = 2;
    f.seats = 0x8103;
    f.steering = -0.75f;
    f.vehFlags = kVehFlagEngineOn | kVehFlagSirenOn;
    Description car;
    car.kind = Thing::Vehicle;
    car.model = 0x0123456789abcdefull;
    car.colour = 2;
    car.variant = 3;
    car.baseItem = 0x11223344u;
    car.dirt = 180;
    car.windowTint = 3;
    car.plateType = 0xAABBCCDDu;
    car.presetHash = 0x55667788u;
    car.modItems = {0x300u, 0x100u, 0u, 0x100u, 0x200u};
    for (auto kind : {Thing::Vehicle, Thing::Ped, Thing::Object, Thing::Pickup}) {
        auto desc = car;
        desc.kind = kind;
        if (kind == Thing::Ped) {
            desc.outfitHash = 0x9D26590Du;
            desc.appearanceHash = 0x55AA55AAu;
            desc.kits = {{0x20u, 2u, 0u, 0u}, {0x10u, 1u, 3u, 4u}, {0u, 9u, 0u, 0u}, {0x10u, 1u, 3u, 4u}};
        }
        sanitizeDescription(desc);
        for (bool event : {false, true}) {
            auto bytes = entityPacket({Life::Create, 100, desc, f}, event);
            EntityMessage m;
            CHECK(readEntity(bytes, event, m) && !readEntity(bytes, !event, m));
            CHECK(m.frame.id == f.id && m.epoch == 100 && m.frame.timeMs == f.timeMs);
            CHECK(near(m.frame.pos, f.pos, 0.01f) && near(m.frame.rot, f.rot, 0.01f) && near(m.frame.vel, f.vel, .01f));
            CHECK(m.desc.kind == kind && (!event || m.desc == desc));
            if (kind == Thing::Vehicle) {
                CHECK(m.frame.seats == f.seats && m.frame.vehFlags == f.vehFlags && near(m.frame.steering, f.steering, .0001f));
                if (event)
                    CHECK(m.desc.modItems.size() == 3 && m.desc.modItems[0] == 0x100u && m.desc.dirt == 180 &&
                          m.desc.presetHash == 0x55667788u);
            }
            if (kind == Thing::Ped) {
                CHECK(m.frame.gait == f.gait && m.frame.pedFlags == f.pedFlags &&
                      m.frame.vehicleId == f.vehicleId && m.frame.seat == f.seat);
                if (event) CHECK(m.desc.kits.size() == 2 && m.desc.kits[0].kit == 0x10u && m.desc.outfitHash == 0x9D26590Du);
            }
            bool truncated = false;
            for (size_t n = 0; n < bytes.size(); ++n)
                truncated |= readEntity({bytes.begin(), bytes.begin() + n}, event, m);
            CHECK(!truncated);
            bytes.push_back(1);
            CHECK(!readEntity(bytes, event, m));
        }
        // Life::Update round-trip & truncation fuzzing.
        auto updBytes = entityPacket({Life::Update, 100, desc, f}, true);
        EntityMessage um;
        CHECK(readEntity(updBytes, true, um) && um.action == Life::Update && um.desc == desc);
        for (size_t n = 0; n < updBytes.size(); ++n)
            CHECK(!readEntity({updBytes.begin(), updBytes.begin() + n}, true, um));
    }
    // Invalid vehicleId / seat when kPedFlagInVehicle is set must be rejected.
    {
        EntityFrame badRider = f;
        badRider.pedFlags = kPedFlagInVehicle;
        badRider.vehicleId = 0;
        EntityMessage outRider;
        CHECK(!readEntity(entityPacket({Life::Create, 1, {Thing::Ped, 1}, badRider}, true), true, outRider));
        badRider.vehicleId = 1;
        badRider.seat = 20;
        CHECK(!readEntity(entityPacket({Life::Create, 1, {Thing::Ped, 1}, badRider}, true), true, outRider));
    }
    EntityMessage out;
    auto bad = [&](EntityMessage m) { return !readEntity(entityPacket(m, true), true, out); };
    CHECK(bad({Life::Create, 0, car, f}));
    CHECK(bad({Life::Create, 1, {}, f}));
    CHECK(bad({Life::Create, 1, {static_cast<Thing>(99), 1}, f}));
    CHECK(bad({static_cast<Life>(99), 1, car, f}));
    auto broken = f;
    broken.id = 0;
    CHECK(bad({Life::Create, 1, car, broken}));
    broken = f;
    broken.pos.z = kWorldLimit + 2;
    CHECK(bad({Life::Create, 1, car, broken}));
    broken = f;
    broken.gait = Move::Count;
    CHECK(bad({Life::Create, 1, {Thing::Ped, 1}, broken}));
    CHECK(msgKindOf(static_cast<uint8_t>(Msg::Entity)) == MsgKind::Entity);
    CHECK(evKindOf(static_cast<uint8_t>(Ev::Entity)) == EvKind::Entity);
    CHECK(TrafficLog::csvHeader().find("ev_entity_out") != std::string::npos);
    PedState driver;
    driver.vehicle = f.id;
    driver.move = Move::Vehicle;
    driver.sharedVehicle = true;
    Writer w;
    encode(driver, w);
    Reader r(w.bytes().data() + 1, w.bytes().size() - 1);
    PedState back;
    CHECK(decode(r, back) && back.sharedVehicle && back.vehicle == f.id);
    StateBuffer<EntityFrame> buffer;
    buffer.push(f);
    f.timeMs += 100;
    f.rot.z = -179;
    buffer.push(f);
    CHECK(buffer.sample(f.timeMs - 50, broken) == Sample::Interpolated && near(std::abs(broken.rot.z), 180, .1f));
    CHECK(buffer.sample(f.timeMs + 500, broken) == Sample::Held && length(broken.vel) == 0 && broken.gait == Move::Still);
}

static void testEntities() {
    testEntityCodec();
    Link host, guest;
    Wire net;
    EntitySync a(true), b(false);
    Pacer pace;
    uint32_t now = 0;
    auto start = [&] {
        host.start(Link::Role::Host, 0, who(111, 1), now);
        guest.start(Link::Role::Guest, kHostAddr, who(222, 2), now);
        for (int i = 0; i < 50; ++i) frame(host, guest, net, now += 10);
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);
    };
    start();
    auto pump = [&](int steps) {
        while (steps--) {
            frame(host, guest, net, now += 10);
            for (auto& d : host.inbox()) a.receive(host, d, now);
            for (auto& d : guest.inbox()) b.receive(guest, d, now);
            host.inbox().clear();
            guest.inbox().clear();
        }
    };
    const Description car{Thing::Vehicle, 123, 2, 3};
    EntityFrame f;
    f.timeMs = now;
    f.pos = {145, 0, 0};
    const auto id = a.add(car, f);
    const auto other = b.add({Thing::Ped, 123}, f);
    CHECK(id == 1 && other == 0x8001);
    CHECK(!a.add({}, f));
    CHECK(!a.update(other, f, true));
    a.publish(host, pace, {}, now);
    pump(10);
    CHECK(!b.find(id) && a.census() == Census{});
    f.id = id;
    auto inject = [&](bool event, Life action, uint32_t epoch) {
        return b.receive(guest, {event, entityPacket({action, epoch, car, f}, event)}, now);
    };
    CHECK(!inject(false, Life::Create, 1));
    f.id = other;
    CHECK(!inject(true, Life::Create, 1));
    f.id = id;
    a.publish(host, pace, {5, 0, 0}, now);
    b.publish(guest, pace, {5, 0, 0}, now);
    pump(10);
    CHECK(a.census() == b.census() && a.census().count == 2 && a.census().hash);
    CHECK(!inject(true, Life::Create, 1) && !inject(true, Life::Give, 2));
    CHECK(!b.update(id, f, false) && !b.remove(guest, id));
    CHECK(!inject(false, Life::Create, 1));  // same timestamp
    CHECK(!inject(true, Life::Delete, 2));
    const auto first = a.census();
    a.publish(host, pace, {-5, 0, 0}, now);
    pump(10);
    CHECK(b.census() == first);  // still visible at 150 m
    a.publish(host, pace, {-6, 0, 0}, now);
    pump(10);
    CHECK(b.census().count == 1 && !b.request(guest, id));
    a.publish(host, pace, {}, now);
    pump(10);
    CHECK(b.census().count == 1);  // hidden at 145 m
    a.publish(host, pace, {6, 0, 0}, now);
    pump(10);
    CHECK(a.census() == b.census() && a.census() != first && b.census().count == 2);
    f.timeMs = now + 100;
    CHECK(!inject(false, Life::Create, 1) && !inject(true, Life::Delete, 1));
    CHECK(b.request(guest, id) && !b.request(guest, id));
    pump(20);
    CHECK(b.find(id) && !b.find(id)->asking && !b.find(id)->mine);  // denied by policy
    f.seats = 1;
    CHECK(a.update(id, f, true) && b.request(guest, id));
    pump(20);
    CHECK(a.find(id) && a.find(id)->mine);  // occupied
    f.seats = 0;
    f.pos = {3, 5, 0};
    CHECK(a.update(id, f, true) && b.request(guest, id));
    net.loss = .2f;
    net.dup = .5f;
    net.reorder = .4f;
    pump(400);
    CHECK(a.find(id) && !a.find(id)->mine && !a.find(id)->confirming);
    CHECK(b.find(id) && b.find(id)->mine && near(b.find(id)->frame.pos, f.pos, .01f));
    CHECK(a.census() == b.census());
    CHECK(!a.update(id, f, true) && !a.remove(host, id));
    // A previous owner must accept the new clock even if it is behind by hours.
    auto shifted = f;
    shifted.timeMs = 5;
    const Link::Delivery newClock{false, entityPacket({Life::Create, 3, car, shifted}, false)};
    CHECK(a.receive(host, newClock, now));
    CHECK(!a.receive(host, newClock, now));
    CHECK(!inject(false, Life::Create, 3) && !inject(true, Life::Delete, 3));
    b.publish(guest, pace, {250, 0, 0}, now);  // only the transferred car leaves the radius
    pump(200);
    CHECK(a.census().count == 1);
    b.publish(guest, pace, {10, 0, 0}, now);
    pump(200);
    CHECK(a.census() == b.census() && a.census().count == 2);
    CHECK(b.update(id, f, true) && a.request(host, id));
    pump(300);
    CHECK(a.find(id) && a.find(id)->mine && b.find(id) && !b.find(id)->mine);
    CHECK(a.remove(host, id) && b.remove(guest, other));
    pump(300);
    CHECK(!a.find(id) && !b.find(id) && a.census() == Census{} && a.census() == b.census());
    CHECK(!inject(true, Life::Create, 1));  // retired
    CHECK(a.add(car, f) != id);
    net = {};
    a = EntitySync(true);
    b = EntitySync(false);
    start();
    std::vector<NetId> ids;
    for (int i = 0; i < 50; ++i) {
        f.pos = {float(i * 2), 0, 0};
        f.timeMs = now;
        ids.push_back(a.add({static_cast<Thing>(i % 4), uint64_t(i + 1)}, f));
    }
    // Create burst pacing (maxReliablePerTick = 8): 50 items publish across 7 ticks without choking Link::post.
    a.publish(host, pace, {}, now);
    pump(5);
    CHECK(a.census().count == 8 && b.census().count == 8);
    for (int t = 0; t < 10; ++t) {
        a.publish(host, pace, {}, now);
        pump(3);
    }
    CHECK(a.census().count == 50 && a.census() == b.census());
    host.setStateBudget(16000);
    net.loss = .08f;
    net.dup = .2f;
    net.reorder = .2f;
    for (int step = 0; step < 300; ++step) {
        for (auto n : ids) {
            f.pos = {float(n * 2), step * .01f, 0};
            f.timeMs = now;
            a.update(n, f, false);
        }
        a.publish(host, pace, {}, now);
        pump(1);
    }
    CHECK(host.stats().statesHeld > 0 && a.census() == b.census());
    host.setStateBudget(0);
    net.loss = 0;
    a.publish(host, pace, {}, now + 100);
    pump(30);
    bool all = true;
    for (auto n : ids) {
        const auto* s = b.find(n);
        all &= s && s->history.size() > 1 && s->frame.pos.y > 2.8f;
    }
    CHECK(all);
    // Capacity (128/side) & priority eviction: fill remaining slots with Props, then evict one for a PlayerVehicle.
    Description prop{Thing::Object, 999};
    for (size_t i = 50; i < EntitySync::kPerSide; ++i) CHECK(a.add(prop, f, EntityPriority::Prop));
    CHECK(!a.add(car, f, EntityPriority::Prop));              // full, no eviction link
    CHECK(!a.add(prop, f, EntityPriority::Prop, &host));      // Prop cannot evict Prop
    const NetId vipCar = a.add(car, f, EntityPriority::PlayerVehicle, &host);
    CHECK(vipCar != 0 && a.stats().evictions == 1);
    CHECK(a.remove(host, ids.front()) && a.add(car, f));
    // A fresh encrypted generation starts from a full snapshot even if no object has moved.
    auto survivors = a.items();
    a = EntitySync(true);
    b = EntitySync(false);
    net = {};
    start();
    for (const auto& pair : survivors) a.add(pair.second.desc, pair.second.frame, pair.second.priority);
    CHECK(b.census() == Census{});
    const int publishTicks = static_cast<int>(EntitySync::kPerSide / 8 + 4);
    for (int t = 0; t < publishTicks; ++t) {
        a.publish(host, pace, {}, now);
        pump(3);
    }
    CHECK(b.census().count == EntitySync::kPerSide && b.census() == a.census());

    // S3.1 v0.13.0: Life::Update (vehicle mods + ped kits without respawn), mission pinning & ped proximity handoff.
    a = EntitySync(true);
    b = EntitySync(false);
    net = {};
    start();
    Description tunedCar{Thing::Vehicle, 0x17E47FD641C94862ull};
    tunedCar.baseItem = 0x1111u;
    tunedCar.dirt = 200;
    tunedCar.modItems = {0xB2u, 0xA1u};
    EntityFrame cf;
    cf.timeMs = now;
    cf.pos = {10, 0, 0};
    cf.vehFlags = kVehFlagEngineOn | kVehFlagSirenOn;
    const NetId cid = a.add(tunedCar, cf, EntityPriority::PlayerVehicle);

    Description missionPed{Thing::Ped, 0x05FE32FB3876D61Dull};
    missionPed.flags = kDescMission;
    missionPed.outfitHash = 0x9D26590Du;
    missionPed.kits = {{0x400u, 1u, 0u, 0u}, {0x200u, 2u, 0u, 0u}};
    EntityFrame mpf;
    mpf.timeMs = now;
    mpf.pos = {42, 0, 0};
    mpf.gait = Move::Walk;
    const NetId mpid = a.add(missionPed, mpf, EntityPriority::Mission);

    Description freePed{Thing::Ped, 0x05FE32FB3876D61Dull};
    EntityFrame fpf;
    fpf.timeMs = now;
    fpf.pos = {42, 2, 0};
    fpf.gait = Move::Walk;
    const NetId fpid = a.add(freePed, fpf, EntityPriority::Interacted);
    CHECK(a.update(fpid, fpf, true));

    a.publish(host, pace, {45, 0, 0}, now);
    pump(20);
    CHECK(a.census().count == 3 && a.census() == b.census());
    CHECK(b.find(cid) && b.find(cid)->desc.modItems.size() == 2 && b.find(cid)->desc.dirt == 200);
    CHECK(b.find(mpid) && b.find(mpid)->pinned && b.find(mpid)->desc.kits.size() == 2);

    // Reliable Life::Update changes vehicle mods & dirt without respawn and keeps census identical.
    const Census beforeUpd = a.census();
    Description updatedCar = a.find(cid)->desc;
    updatedCar.dirt = 30;
    updatedCar.modItems.push_back(0xC3u);
    CHECK(a.updateDescription(cid, updatedCar));
    CHECK(!a.updateDescription(cid, updatedCar));  // identical -> no-op
    net.loss = 0.15f;
    a.publish(host, pace, {45, 0, 0}, now);
    pump(120);
    net.loss = 0.f;
    CHECK(b.find(cid)->descVersion == 2 && b.find(cid)->desc.dirt == 30 && b.find(cid)->desc.modItems.size() == 3);
    CHECK(a.census() == b.census() && a.census() != beforeUpd);
    CHECK(a.stats().updatesSent == 1 && b.stats().updatesReceived == 1);

    // Mission ped is pinned: guest request() refuses, and even a raw Ask is Denied by Host.
    CHECK(!b.request(guest, mpid));
    CHECK(guest.post(entityPacket({Life::Ask, b.find(mpid)->epoch, b.find(mpid)->desc, b.find(mpid)->frame}, true)));
    pump(20);
    CHECK(a.find(mpid)->mine && !b.find(mpid)->mine && a.stats().handoffsDenied >= 1);

    // Ped proximity handoff: freePed is 42 m from Host (0,0,0) and ~3.6 m from Guest (45,0,0).
    EntityConfig hcfg;
    hcfg.handoffHoldMs = 2000;
    hcfg.handoffCooldownMs = 5000;
    // Dead-zone check: if owner is only 30 m away (< 35 m), never starts handoff.
    b.evaluateHandoffs(guest, {45, 0, 0}, {15, 0, 0}, now, hcfg);
    CHECK(!b.find(fpid)->asking && b.find(fpid)->handoffSinceMs == 0);
    // Now owner is at (0,0,0) (> 35 m) and guest at (45,0,0) (< 20 m): hold < 2000 ms stays quiet.
    b.evaluateHandoffs(guest, {45, 0, 0}, {0, 0, 0}, now, hcfg);
    b.evaluateHandoffs(guest, {45, 0, 0}, {0, 0, 0}, now + 1500, hcfg);
    CHECK(!b.find(fpid)->asking);
    // Past 2000 ms hold -> Guest asks, Host gives, Guest confirms!
    b.evaluateHandoffs(guest, {45, 0, 0}, {0, 0, 0}, now + 2100, hcfg);
    CHECK(b.find(fpid)->asking);
    pump(30);
    CHECK(b.find(fpid)->mine && !a.find(fpid)->mine && a.census() == b.census());
    CHECK(a.stats().handoffsGiven == 1 && b.stats().handoffsReceived == 1);
    // Cooldown prevents immediate bounce-back if positions suddenly flip inside 5 s.
    CHECK(b.update(fpid, b.find(fpid)->frame, true));
    a.evaluateHandoffs(host, {45, 0, 0}, {0, 0, 0}, now + 2200, hcfg);
    a.evaluateHandoffs(host, {45, 0, 0}, {0, 0, 0}, now + 4500, hcfg);
    CHECK(!a.find(fpid)->asking);
    // Stats breakdown check.
    const EntityStats st = a.stats();
    CHECK(st.total == 3 && st.visible == 3 && st.vehicles == 1 && st.peds == 2 && st.missions == 1 &&
          st.withAppearance == 2);

    // 7. Police combat wire round-trip, priority-first publish(), and non-transferable active police.
    {
        Link ch, cg;
        SimNet h2g(kNetProfiles[0], 91), g2h(kNetProfiles[0], 92);
        uint32_t t = 9000;
        ch.start(Link::Role::Host, 0, {11, 1, 1, kLinkVersion, 1, "h"}, t);
        cg.start(Link::Role::Guest, 1, {22, 1, 1, kLinkVersion, 2, "g"}, t);
        for (int i = 0; i < 40 && (ch.state() != Link::State::Connected || cg.state() != Link::State::Connected); ++i) {
            t += 20;
            ch.tick(t); ch.flush(t);
            cg.tick(t); cg.flush(t);
            for (auto& o : ch.outbox()) h2g.send(t, o.data);
            ch.outbox().clear();
            for (auto& o : cg.outbox()) g2h.send(t, o.data);
            cg.outbox().clear();
            std::vector<uint8_t> pkt;
            while (h2g.receive(t, pkt)) cg.onPacket(1, pkt.data(), pkt.size(), t);
            while (g2h.receive(t, pkt)) ch.onPacket(2, pkt.data(), pkt.size(), t);
        }
        CHECK(ch.state() == Link::State::Connected);

        // Combat fields serialize/deserialize cleanly ONLY with kPedFlagCombat and reject unknown bits.
        Description copDesc{Thing::Ped, 0x5E3DA4A4u};
        EntityFrame copF{};
        copF.timeMs = t;
        copF.id = 77;
        copF.model = copDesc.model;
        copF.pos = {10, 20, 5};
        copF.gait = Move::Run;
        copF.pedFlags = kPedFlagCombat;
        copF.combatFlags = kCombatFlagPolice | kCombatFlagShooting;
        copF.combatTarget = CombatTarget::Peer;
        copF.combatWeapon = 0x1B06D571u;
        auto cb = entityPacket({Life::Create, 1, copDesc, copF}, true);
        EntityMessage cdec;
        CHECK(readEntity(cb, true, cdec));
        CHECK(cdec.frame.combatFlags == (kCombatFlagPolice | kCombatFlagShooting) &&
              cdec.frame.combatTarget == CombatTarget::Peer && cdec.frame.combatWeapon == 0x1B06D571u);
        auto badCb = cb;
        badCb[badCb.size() - 5] |= 0x08u;  // reserved bit inside packed combat byte
        CHECK(!readEntity(badCb, true, cdec));

        // Priority-first publish(): higher-NetId Interacted cop beats lower-NetId Ambient under reliable cap = 1.
        EntitySync hp(true), gp(false);
        Description ambVeh{Thing::Vehicle, 0xB160382E3F59FF92ull};
        EntityFrame af{};
        af.timeMs = t;
        af.pos = {15, 0, 0};
        for (int i = 0; i < 6; ++i) CHECK(hp.add(ambVeh, af, EntityPriority::Ambient) != 0);
        const NetId copId = hp.add(copDesc, copF, EntityPriority::Interacted);
        CHECK(copId != 0);
        EntityConfig pcfg;
        pcfg.maxReliablePerTick = 1;
        pcfg.enterDist = 205.f;
        pcfg.leaveDist = 225.f;
        Pacer pacer;
        hp.publish(ch, pacer, {0, 0, 0}, t, pcfg);
        auto flushToGuest = [&]() {
            t += 20;
            ch.tick(t); ch.flush(t);
            cg.tick(t); cg.flush(t);
            for (auto& o : ch.outbox()) h2g.send(t, o.data);
            ch.outbox().clear();
            for (auto& o : cg.outbox()) g2h.send(t, o.data);
            cg.outbox().clear();
            std::vector<uint8_t> p;
            while (h2g.receive(t, p)) cg.onPacket(1, p.data(), p.size(), t);
            while (g2h.receive(t, p)) ch.onPacket(2, p.data(), p.size(), t);
            for (const auto& d : cg.inbox()) gp.receive(cg, d, t, pcfg);
            cg.inbox().clear();
            for (const auto& d : ch.inbox()) hp.receive(ch, d, t, pcfg);
            ch.inbox().clear();
        };
        flushToGuest();
        // On the very first reliable slot (maxReliablePerTick=1), copId (Interacted) arrived ahead of all 6 Ambient vehicles!
        CHECK(gp.find(copId) != nullptr && gp.items().size() == 1 &&
              gp.find(copId)->frame.combatWeapon == 0x1B06D571u);
        // Active police ped near Guest must never trigger proximity handoff Ask!
        copF.pos = {45, 0, 0};
        hp.update(copId, copF, false);
        gp.evaluateHandoffs(cg, {45, 0, 0}, {0, 0, 0}, t + 5000, pcfg);
        CHECK(!gp.find(copId)->asking);
    }
}
