// S1.11 rooms & friends (included by coretest.cpp): room codes, bencode, room packets, a whole DHT meeting on a
// simulated network, and the friend list.

namespace roomtest {

std::string compact(Addr a) {
    const uint32_t ip = addrIp(a);
    const uint16_t port = addrPort(a);
    const char b[6] = {static_cast<char>(ip >> 24), static_cast<char>(ip >> 16), static_cast<char>(ip >> 8),
                       static_cast<char>(ip), static_cast<char>(port >> 8), static_cast<char>(port)};
    return std::string(b, 6);
}

// A tiny DHT: every node keeps the same table, answers get_peers with a token, what was announced, and the other
// nodes; announce_peer stores the sender's address (implied_port).
struct FakeDht {
    std::vector<std::pair<Addr, NodeId>> nodes;
    std::vector<std::pair<std::string, Addr>> stored;  // infohash, peer
    uint32_t queries = 0, announces = 0;

    bool isNode(Addr a) const {
        return std::any_of(nodes.begin(), nodes.end(), [&](const auto& n) { return n.first == a; });
    }
    std::vector<uint8_t> handle(Addr to, Addr from, const std::vector<uint8_t>& pkt) {
        BValue m;
        if (!bdecode(pkt.data(), pkt.size(), m)) return {};
        const BValue* a = m.get("a");
        const BValue* q = m.get("q");
        const BValue* t = m.get("t");
        if (!a || !q || !t) return {};
        NodeId myId{};
        for (const auto& n : nodes)
            if (n.first == to) myId = n.second;
        const std::string id(reinterpret_cast<const char*>(myId.data()), 20);
        const BValue* ih = a->get("info_hash");
        if (!ih || ih->s.size() != 20) return {};
        std::string body;
        if (q->s == "get_peers") {
            queries++;
            std::string nodesStr;
            for (const auto& n : nodes)
                if (n.first != to) nodesStr += std::string(reinterpret_cast<const char*>(n.second.data()), 20) + compact(n.first);
            std::string values;
            for (const auto& s : stored)
                if (s.first == ih->s) values += bstr(compact(s.second));
            body = "d2:id20:" + id + "5:nodes" + bstr(nodesStr) + "5:token2:tk" + (values.empty() ? "" : "6:valuesl" + values + "e") + "e";
        } else if (q->s == "announce_peer") {
            const BValue* tok = a->get("token");
            if (!tok || tok->s != "tk") return {};
            announces++;
            if (std::none_of(stored.begin(), stored.end(), [&](const auto& s) { return s.first == ih->s && s.second == from; }))
                stored.push_back({ih->s, from});
            body = "d2:id20:" + id + "e";
        } else {
            return {};
        }
        const std::string msg = "d1:r" + body + "1:t" + bstr(t->s) + "1:y1:re";
        return std::vector<uint8_t>(msg.begin(), msg.end());
    }
};

struct Packet {
    Addr from, to;
    std::vector<uint8_t> data;
};

// Host and guest finders on one simulated internet. Returns the time the guest found the host, or 0.
uint32_t meet(const RoomKey& hostKey, const RoomKey& guestKey, const std::string& invite, Addr& foundFrom,
              FakeDht& dht, RoomFinder& host, RoomFinder& guest, uint32_t untilMs = 12000) {
    const Addr hostAddr = makeAddr(0x5DB8D822, 41000), guestAddr = makeAddr(0x4E2F1A09, 52000);
    host.startHost(hostKey, 27315, 1000);
    guest.startGuest(guestKey, 0, 1000);
    std::vector<Addr> boot{dht.nodes[0].first};
    host.setBootstrap(boot, 1000);
    guest.setBootstrap(boot, 1000);
    host.setSelf(hostAddr);
    guest.setSelf(guestAddr);
    std::vector<Packet> wire;
    auto drain = [&](RoomFinder& f, Addr me) {
        for (auto& o : f.outbox()) wire.push_back({me, o.to, std::move(o.data)});
        f.outbox().clear();
    };
    for (uint32_t t = 1000; t < 1000 + untilMs; t += 50) {
        if (t >= 2500) host.setInvite(invite);  // the code needs a moment
        host.tick(t, false);
        guest.tick(t, false);
        drain(host, hostAddr);
        drain(guest, guestAddr);
        for (size_t hop = 0; hop < 4 && !wire.empty(); hop++) {
            std::vector<Packet> now;
            now.swap(wire);
            for (Packet& p : now) {
                if (dht.isNode(p.to)) {
                    auto r = dht.handle(p.to, p.from, p.data);
                    if (!r.empty()) wire.push_back({p.to, p.from, std::move(r)});
                } else if (p.to == hostAddr) {
                    host.onPacket(p.from, p.data.data(), p.data.size(), t);
                } else if (p.to == guestAddr) {
                    guest.onPacket(p.from, p.data.data(), p.data.size(), t);
                }
            }
            drain(host, hostAddr);
            drain(guest, guestAddr);
        }
        if (guest.found()) {
            foundFrom = guest.foundFrom();
            return t;
        }
    }
    return 0;
}

}  // namespace roomtest

static void testRoomCodes() {
    for (int i = 0; i < 50; i++) {
        const std::string c = makeRoomCode();
        CHECK(c.size() == 6 && roomCodeIn(c) == c);
    }
    CHECK(roomCodeIn("482 913") == "482913" && roomCodeIn(" 482-913\r\n") == "482913");
    CHECK(roomCodeIn("48291").empty() && roomCodeIn("4829134").empty() && roomCodeIn("48a913").empty() &&
          roomCodeIn("").empty() && roomCodeIn("LZ-482913").empty());
    CHECK(roomCodeText("482913") == "482 913");
    CHECK(roomKeyOfCode("482913") == roomKeyOfCode("482 913") && roomKeyOfCode("482913") != roomKeyOfCode("482914"));
    const uint8_t s[32] = {1, 2, 3};
    CHECK(roomKeyOfSecret(s, 32) != roomKeyOfCode("000000"));
    CHECK(roomInfohash(roomKeyOfCode("482913")) != roomInfohash(roomKeyOfCode("482914")));
}

static void testBencode() {
    const std::string ok = "d1:ad2:id20:abcdefghij0123456789e1:q4:ping1:t2:aa1:y1:qe";
    BValue v;
    CHECK(bdecode(reinterpret_cast<const uint8_t*>(ok.data()), ok.size(), v) && v.get("q") && v.get("q")->s == "ping" &&
          v.get("a") && v.get("a")->get("id") && v.get("a")->get("id")->s.size() == 20);
    for (size_t n = 0; n < ok.size(); n++) CHECK(!bdecode(reinterpret_cast<const uint8_t*>(ok.data()), n, v));
    const std::string extra = ok + "x";
    CHECK(!bdecode(reinterpret_cast<const uint8_t*>(extra.data()), extra.size(), v));
    const std::string deep(40, 'l');
    CHECK(!bdecode(reinterpret_cast<const uint8_t*>((deep + std::string(40, 'e')).data()), 80, v));
    const std::string big = "9999999:x";
    CHECK(!bdecode(reinterpret_cast<const uint8_t*>(big.data()), big.size(), v));
    const std::string neg = "i-42e";
    CHECK(bdecode(reinterpret_cast<const uint8_t*>(neg.data()), neg.size(), v) && v.t == BValue::T::Int && v.i == -42);
    uint32_t seed = 7;
    for (int round = 0; round < 3000; round++) {  // junk: never a crash
        std::vector<uint8_t> junk(1 + seed % 90);
        for (auto& b : junk) seed = seed * 1103515245u + 12345u, b = static_cast<uint8_t>(seed >> 16);
        if (round % 3 == 0) junk[0] = 'd';
        bdecode(junk.data(), junk.size(), v);
        DhtLookup d;
        d.onPacket(makeAddr(0x01020304, 6881), junk.data(), junk.size(), 0);
    }
}

static void testRoomPackets() {
    const RoomKey k = roomKeyOfCode("123456"), other = roomKeyOfCode("123457");
    std::array<uint8_t, 16> nonce{9, 8, 7}, got{};
    std::string invite;
    const auto probe = encodeRoomProbe(k, nonce);
    CHECK(decodeRoomProbe(k, probe.data(), probe.size(), got) && got == nonce);
    CHECK(!decodeRoomProbe(other, probe.data(), probe.size(), got));
    auto bad = probe;
    bad[10] ^= 1;
    CHECK(!decodeRoomProbe(k, bad.data(), bad.size(), got));
    CHECK(refusesCuts(probe, [&](const uint8_t* d, size_t n) { return decodeRoomProbe(k, d, n, got); }));
    const auto ans = encodeRoomAnswer(k, nonce, "LZ-TEST");
    CHECK(decodeRoomAnswer(k, ans.data(), ans.size(), got, invite) && invite == "LZ-TEST" && got == nonce);
    CHECK(!decodeRoomAnswer(other, ans.data(), ans.size(), got, invite));
    CHECK(refusesCuts(ans, [&](const uint8_t* d, size_t n) { return decodeRoomAnswer(k, d, n, got, invite); }));
    CHECK(encodeRoomAnswer(k, nonce, "").empty() && encodeRoomAnswer(k, nonce, std::string(401, 'x')).empty());
    const auto knock = encodeRoomKnock(k);
    CHECK(decodeRoomKnock(k, knock.data(), knock.size()) && !decodeRoomKnock(other, knock.data(), knock.size()));
    CHECK(refusesCuts(knock, [&](const uint8_t* d, size_t n) { return decodeRoomKnock(k, d, n); }));
    // A room packet and a KRPC one are the finder's, never the link's; anything else is not.
    RoomFinder f;
    const uint8_t data[] = {0x20, 1, 2};
    CHECK(!f.onPacket(1, data, sizeof(data), 0) && f.onPacket(1, probe.data(), probe.size(), 0));
}

static void testRoomMeeting() {
    using namespace roomtest;
    NodeId a{}, b{};
    a[0] = 0x10, b[0] = 0xF0;
    FakeDht dht;
    dht.nodes = {{makeAddr(0x52010101, 6881), a}, {makeAddr(0x52020202, 6881), b}};

    Invite in;
    in.fp = {1, 2, 3, 4, 5, 6, 7, 8};
    in.port = 27315;
    in.addrs = {v4(PathKind::Direct, 0x5DB8D822, 41000)};
    const std::string code = encodeInvite(in);
    const RoomKey key = roomKeyOfCode("482913");

    RoomFinder host, guest;
    Addr from = 0;
    const uint32_t at = roomtest::meet(key, key, code, from, dht, host, guest);
    CHECK(at > 0 && at < 1000 + 8000);
    CHECK(guest.found() && guest.foundInvite() == code && from == makeAddr(0x5DB8D822, 41000));
    Invite back;
    CHECK(decodeInvite(guest.foundInvite(), back) && back.fp == in.fp);
    CHECK(dht.announces >= 2 && host.info().announced > 0 && host.info().answersSent > 0 && guest.info().answersIn == 1);
    host.tick(at + RoomFinder::kProbeEveryMs, false);
    CHECK(host.info().knocksSent > 0);  // the host knocks back at the guest that probed

    // A wrong code: they never meet, the host gives nothing away.
    FakeDht dht2;
    dht2.nodes = dht.nodes;
    RoomFinder host2, guest2;
    from = 0;
    CHECK(roomtest::meet(key, roomKeyOfCode("482914"), code, from, dht2, host2, guest2, 6000) == 0);
    CHECK(!guest2.found() && host2.info().answersSent == 0);

    // Connected: the host stops knocking, the guest stops probing.
    RoomFinder h;
    h.startHost(key, 27315, 0);
    const auto probe = encodeRoomProbe(key, {1});
    h.setInvite(code);
    CHECK(h.onPacket(makeAddr(0x4E2F1A09, 52000), probe.data(), probe.size(), 10) && h.outbox().size() == 1);
    h.outbox().clear();
    h.tick(2000, true);
    CHECK(h.outbox().empty());
}

static void testFriends() {
    std::vector<Friend> list;
    for (int i = 0; i < 40; i++) {
        Friend f;
        f.id[0] = static_cast<uint8_t>(i);
        f.name = "Anna " + std::to_string(i);
        f.secret[5] = static_cast<uint8_t>(i);
        f.lastPlayed = 1000 + i;
        rememberFriend(list, f);
    }
    CHECK(list.size() == kMaxFriends && list.front().name == "Anna 39");
    Friend again = list.back();
    again.name = "Anna";
    rememberFriend(list, again);
    CHECK(list.size() == kMaxFriends && list.front().name == "Anna" && list.front().id == again.id);
    const auto bytes = encodeFriends(list);
    std::vector<Friend> back;
    CHECK(decodeFriends(bytes.data(), bytes.size(), back) && back.size() == list.size() && back[0].name == "Anna" &&
          back[3].secret == list[3].secret && back[3].lastPlayed == list[3].lastPlayed);
    CHECK(refusesCuts(bytes, [&](const uint8_t* d, size_t n) { return decodeFriends(d, n, back); }));

    PlayerId x{}, y{};
    x[0] = 1, y[0] = 2;
    CHECK(friendHosts(x, y) && !friendHosts(y, x));
    PlayerId p{};
    CHECK(playerIdOf(playerIdText(y), p) && p == y && !playerIdOf("zz", p));

    FriendEvent hello;
    hello.op = FriendEvent::Hello;
    hello.id = x;
    hello.name = "Lucia";
    FriendEvent got;
    CHECK(decodeEvent(encodeEvent(hello), got) && got.op == FriendEvent::Hello && got.name == "Lucia" && got.id == x);
    FriendEvent sec;
    sec.op = FriendEvent::Secret;
    sec.secret[31] = 7;
    CHECK(decodeEvent(encodeEvent(sec), got) && got.op == FriendEvent::Secret && got.secret[31] == 7);
    auto junk = encodeEvent(sec);
    junk.push_back(0);
    CHECK(!decodeEvent(junk, got));
    junk = encodeEvent(sec);
    junk[2] = 9;
    CHECK(!decodeEvent(junk, got));
    CHECK(eventKind(encodeEvent(hello)) == static_cast<uint8_t>(Ev::Friend));
    CHECK(TrafficLog::csvHeader().find("ev_friend_in,ev_friend_out") != std::string::npos);
    CHECK(evKindOf(static_cast<uint8_t>(Ev::Friend)) == EvKind::Friend);
}

static void testRooms() {
    testRoomCodes();
    testBencode();
    testRoomPackets();
    testRoomMeeting();
    testFriends();
}
