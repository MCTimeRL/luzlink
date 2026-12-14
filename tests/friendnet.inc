// S1.11b friends online (included by coretest.cpp after room.inc): the presence packets, and two friends finding
// each other over the simulated DHT, seeing each other host, asking to play and handing over the invite code.

static void testFriendPackets() {
    std::array<uint8_t, 32> secret{};
    secret[0] = 7;
    const RoomKey key = presenceKeyOf(secret);
    std::array<uint8_t, 32> other = secret;
    other[1] = 1;
    const RoomKey otherKey = presenceKeyOf(other);
    CHECK(key != otherKey && key != roomKeyOfSecret(secret.data(), secret.size()));

    FriendPacket s;
    s.type = 4, s.side = 1, s.seq = 0x12345678, s.status = 2, s.flags = 1, s.gamePort = 27315;
    FriendPacket r;
    std::vector<uint8_t> p = encodeFriendPacket(key, s);
    CHECK(p.size() == 2 + 4 + 1 + 8 + 16 && p[0] == kRoomPacket && p[1] == 4);
    CHECK(decodeFriendPacket(key, p.data(), p.size(), r) && r.side == 1 && r.seq == 0x12345678 && r.status == 2 &&
          r.flags == 1 && r.gamePort == 27315);
    CHECK(!decodeFriendPacket(otherKey, p.data(), p.size(), r));
    for (size_t i = 2; i < p.size(); i++) {  // any flipped bit fails
        std::vector<uint8_t> bad = p;
        bad[i] ^= 0x01;
        CHECK(!decodeFriendPacket(key, bad.data(), bad.size(), r));
    }
    for (size_t cut = 0; cut < p.size(); cut++) CHECK(!decodeFriendPacket(key, p.data(), cut, r));

    FriendPacket q;
    q.type = 5, q.side = 0, q.seq = 9, q.what = 1, q.status = 1;
    p = encodeFriendPacket(key, q);
    CHECK(decodeFriendPacket(key, p.data(), p.size(), r) && r.type == 5 && r.what == 1 && r.status == 1);
    q.what = 9;  // no such request
    p = encodeFriendPacket(key, q);
    CHECK(!decodeFriendPacket(key, p.data(), p.size(), r));

    FriendPacket a;
    a.type = 6, a.side = 0, a.gamePort = 52000, a.local = {0xC0A80102, 0x0A000005, 1, 2, 3};
    a.nonce[3] = 0x33;
    p = encodeFriendPacket(key, a);
    CHECK(decodeFriendPacket(key, p.data(), p.size(), r) && r.gamePort == 52000 && r.local.size() == 4 &&
          r.local[0] == 0xC0A80102 && r.nonce == a.nonce);
    for (size_t cut = 0; cut < p.size(); cut++) CHECK(!decodeFriendPacket(key, p.data(), cut, r));

    FriendPacket c;
    c.type = 7, c.side = 1, c.invite = "LZ-ABCD-EFGH";
    c.nonce[0] = 9;
    p = encodeFriendPacket(key, c);
    CHECK(decodeFriendPacket(key, p.data(), p.size(), r) && r.invite == c.invite && r.nonce == c.nonce);
    c.invite.assign(401, 'A');
    CHECK(encodeFriendPacket(key, c).empty());
    c.invite.clear();
    CHECK(encodeFriendPacket(key, c).empty());

    uint32_t seed = 99;
    for (int round = 0; round < 3000; round++) {  // junk never decodes
        std::vector<uint8_t> junk(static_cast<size_t>(seed % 90));
        for (auto& b : junk) seed = seed * 1103515245u + 12345u, b = static_cast<uint8_t>(seed >> 16);
        if (junk.size() > 1) junk[0] = kRoomPacket, junk[1] = static_cast<uint8_t>(4 + seed % 4);
        CHECK(!decodeFriendPacket(key, junk.data(), junk.size(), r));
    }
}

namespace friendtest {

struct Side {
    FriendNet net;
    Addr addr = 0;
    bool silent = false;  // the game closed: nothing in, nothing out
    std::vector<FriendNet::Event> events;
    bool saw(FriendNet::Event::Kind k) const {
        return std::any_of(events.begin(), events.end(), [k](const FriendNet::Event& e) { return e.kind == k; });
    }
    const FriendNet::Event* last(FriendNet::Event::Kind k) const {
        for (auto it = events.rbegin(); it != events.rend(); ++it)
            if (it->kind == k) return &*it;
        return nullptr;
    }
};

// Runs both sides on one simulated internet from FROM to UNTIL (ms), 50 ms steps.
void run(roomtest::FakeDht& dht, std::vector<Side*> sides, uint32_t from, uint32_t until) {
    std::vector<roomtest::Packet> wire;
    for (uint32_t t = from; t < until; t += 50) {
        for (Side* s : sides) {
            if (s->silent) continue;
            s->net.tick(t);
            for (auto& o : s->net.outbox()) wire.push_back({s->addr, o.to, std::move(o.data)});
            s->net.outbox().clear();
        }
        for (size_t hop = 0; hop < 4 && !wire.empty(); hop++) {
            std::vector<roomtest::Packet> now;
            now.swap(wire);
            for (roomtest::Packet& p : now) {
                if (dht.isNode(p.to)) {
                    auto r = dht.handle(p.to, p.from, p.data);
                    if (!r.empty()) wire.push_back({p.to, p.from, std::move(r)});
                    continue;
                }
                for (Side* s : sides)
                    if (p.to == s->addr && !s->silent) s->net.onPacket(p.from, p.data.data(), p.data.size(), t);
            }
            for (Side* s : sides) {
                if (s->silent) continue;
                for (auto& o : s->net.outbox()) wire.push_back({s->addr, o.to, std::move(o.data)});
                s->net.outbox().clear();
            }
        }
        for (Side* s : sides)
            for (auto& e : s->net.takeEvents()) s->events.push_back(std::move(e));
    }
}

}  // namespace friendtest

static void testFriendNet() {
    using namespace friendtest;
    using Kind = FriendNet::Event::Kind;
    NodeId n1{}, n2{};
    n1[0] = 0x10, n2[0] = 0xF0;
    roomtest::FakeDht dht;
    dht.nodes = {{makeAddr(0x52010101, 6881), n1}, {makeAddr(0x52020202, 6881), n2}};
    const std::vector<Addr> boot{dht.nodes[0].first};

    PlayerId ia{}, ib{}, ic{};
    ia[0] = 1, ib[0] = 2, ic[0] = 3;
    Friend fa, fb, fc;
    fa.id = ia, fb.id = ib, fc.id = ic;
    fa.secret[0] = fb.secret[0] = 0x42;  // A and B share one secret
    fc.secret[0] = 0x43;                // C is B's friend, under another secret, not A's

    Side a, b, c;
    a.addr = makeAddr(0x5DB8D822, 41000), b.addr = makeAddr(0x4E2F1A09, 52000), c.addr = makeAddr(0x4E2F1A0A, 53000);
    a.net.setFriends(ia, {fb}, 1000);
    b.net.setFriends(ib, {fa}, 1000);
    Friend cb = fb;  // C thinks B is a friend, but under C's secret
    cb.secret = fc.secret;
    c.net.setFriends(ic, {cb}, 1000);
    for (Side* s : {&a, &b, &c}) s->net.setBootstrap(boot), s->net.setPort(addrPort(s->addr));

    run(dht, {&a, &b, &c}, 1000, 30000);
    CHECK(dht.announces >= 2);
    CHECK(a.net.statusOf(ib) == FriendStatus::Online && b.net.statusOf(ia) == FriendStatus::Online);
    CHECK(a.saw(Kind::CameOnline) && b.saw(Kind::CameOnline));
    CHECK(c.net.statusOf(ib) == FriendStatus::Offline);  // another secret: never meets B
    {
        const auto v = a.net.view();
        CHECK(v.size() == 1 && v[0].addr == b.addr);  // B's address, never A's own echo
    }

    // B hosts: A sees it, asks for the code and gets it; B learns where A's game socket may be.
    b.net.setSelf(FriendStatus::Hosting, 27315, 30000);
    b.net.setInvite("LZ-TEST-CODE");
    run(dht, {&a, &b}, 30000, 31000);
    CHECK(a.net.statusOf(ib) == FriendStatus::Hosting && a.saw(Kind::Changed));
    CHECK(a.net.askJoin(ib, 60000, {0xC0A80105}, 31000));
    run(dht, {&a, &b}, 31000, 32000);
    const FriendNet::Event* code = a.last(Kind::JoinCode);
    CHECK(code && code->code == "LZ-TEST-CODE" && code->id == ib);
    const FriendNet::Event* asked = b.last(Kind::JoinAsked);
    CHECK(asked && asked->gameAddrs.size() == 2 && asked->gameAddrs[0] == makeAddr(addrIp(a.addr), 60000) &&
          asked->gameAddrs[1] == makeAddr(0xC0A80105, 60000));

    // Not hosting: an ask gets no code.
    b.net.setSelf(FriendStatus::Online, 0, 32000);
    a.events.clear();
    CHECK(a.net.askJoin(ib, 60000, {}, 32000));
    run(dht, {&a, &b}, 32000, 34000);
    CHECK(!a.saw(Kind::JoinCode));

    // A asks to play, B accepts; then a second ask, declined; then one taken back.
    a.events.clear(), b.events.clear();
    CHECK(a.net.request(ib, 34000));
    run(dht, {&a, &b}, 34000, 35000);
    CHECK(b.saw(Kind::Requested) && b.net.view()[0].requestIn && a.net.view()[0].requestOut);
    CHECK(std::count_if(b.events.begin(), b.events.end(), [](const auto& e) { return e.kind == Kind::Requested; }) == 1);
    CHECK(b.net.answer(ia, true, 35000));
    run(dht, {&a, &b}, 35000, 36000);
    CHECK(a.saw(Kind::Accepted) && !a.net.view()[0].requestOut && !b.net.view()[0].requestIn);
    a.events.clear();
    CHECK(a.net.request(ib, 36000));
    run(dht, {&a, &b}, 36000, 37000);
    CHECK(b.net.answer(ia, false, 37000));
    run(dht, {&a, &b}, 37000, 38000);
    CHECK(a.saw(Kind::Declined) && !a.saw(Kind::Accepted));
    b.events.clear();
    CHECK(a.net.request(ib, 38000));
    run(dht, {&a, &b}, 38000, 39000);
    CHECK(a.net.cancel(ib, 39000));
    run(dht, {&a, &b}, 39000, 40000);
    CHECK(b.saw(Kind::Cancelled) && !b.net.view()[0].requestIn);
    CHECK(!b.net.answer(ia, true, 40000));  // nothing left to answer

    // B's game closes: A sees B go offline.
    b.silent = true;
    a.events.clear();
    run(dht, {&a, &b}, 40000, 40000 + FriendNet::kOfflineAfterMs + 12000);
    CHECK(a.saw(Kind::WentOffline) && a.net.statusOf(ib) == FriendStatus::Offline);
    CHECK(!a.net.request(ib, 90000));  // nobody to ask
}

static void testFriendsOnline() {
    testFriendPackets();
    testFriendNet();
}
