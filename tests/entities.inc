// S3.1, included in coretest.cpp to exercise its encrypted Link pair and deterministic lossy Wire.
static void testEntityCodec() {
    EntityFrame f;
    f.id = 0x8001;
    f.timeMs = 0xfffffff0;
    f.pos = {123.456f, -20.1f, 4};
    f.rot = {12, 0, 179};
    f.vel = {1, 2, 0};
    f.gait = Move::Run;
    f.seats = 0x8103;
    f.steering = -0.75f;
    const Description car{Thing::Vehicle, 0x0123456789abcdefull, 2, 3};
    for (auto kind : {Thing::Vehicle, Thing::Ped, Thing::Object, Thing::Pickup}) {
        auto desc = car;
        desc.kind = kind;
        for (bool event : {false, true}) {
            auto bytes = entityPacket({Life::Create, 100, desc, f}, event);
            EntityMessage m;
            CHECK(readEntity(bytes, event, m) && !readEntity(bytes, !event, m));
            CHECK(m.frame.id == f.id && m.epoch == 100 && m.frame.timeMs == f.timeMs);
            CHECK(near(m.frame.pos, f.pos, 0.01f) && near(m.frame.rot, f.rot, 0.01f) && near(m.frame.vel, f.vel, .01f));
            CHECK(m.desc.kind == kind && (!event || m.desc == desc));
            if (kind == Thing::Vehicle) CHECK(m.frame.seats == f.seats && near(m.frame.steering, f.steering, .0001f));
            if (kind == Thing::Ped) CHECK(m.frame.gait == f.gait);
            bool truncated = false;
            for (size_t n = 0; n < bytes.size(); ++n)
                truncated |= readEntity({bytes.begin(), bytes.begin() + n}, event, m);
            CHECK(!truncated);
            bytes.push_back(1);
            CHECK(!readEntity(bytes, event, m));
        }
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
    a.publish(host, pace, {}, now);
    pump(20);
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
    for (int i = 50; i < 64; ++i) CHECK(a.add(car, f));
    CHECK(!a.add(car, f));
    CHECK(a.remove(host, ids.front()) && a.add(car, f));
    // A fresh encrypted generation starts from a full snapshot even if no object has moved.
    auto survivors = a.items();
    a = EntitySync(true);
    b = EntitySync(false);
    net = {};
    start();
    for (const auto& pair : survivors) a.add(pair.second.desc, pair.second.frame);
    CHECK(b.census() == Census{});
    a.publish(host, pace, {}, now);
    pump(30);
    CHECK(b.census().count == 64 && b.census() == a.census());
}
