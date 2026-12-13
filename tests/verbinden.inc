// S1.10 "Verbinden ohne Basteln" (included by coretest.cpp): codes, STUN, NAT-PMP, SSDP/SOAP, punching, the relay
// sign-in, the LAN list, and the link calling several addresses with a key fingerprint.

static CodeAddr v4(PathKind kind, uint32_t ip, uint16_t port) { return {kind, ip, port, {}}; }

// Every prefix of a packet, and junk of every length, must be refused (or at least not crash).
template <class Decode>
static bool refusesCuts(const std::vector<uint8_t>& good, Decode&& decode) {
    for (size_t n = 0; n < good.size(); n++) {
        const std::vector<uint8_t> cut(good.begin(), good.begin() + static_cast<long long>(n));
        if (decode(cut.data(), cut.size())) return false;
    }
    return true;
}

static void testInviteCodes() {
    uint8_t pub[65] = {4, 1, 2, 3};
    const Fingerprint fp = fingerprintOf(pub, sizeof(pub));
    CHECK(!isZero(fp));

    Invite in;
    in.fp = fp;
    in.port = 27315;
    in.addrs = {v4(PathKind::Lan, 0xC0A80105, 27315), v4(PathKind::Upnp, 0x5DB8D822, 27315),
                v4(PathKind::Direct, 0x5DB8D822, 41000)};
    CodeAddr six;
    six.kind = PathKind::Ipv6;
    six.port = 27315;
    six.ip6[0] = 0x20, six.ip6[1] = 0x01, six.ip6[15] = 7;
    in.addrs.push_back(six);
    const std::string code = encodeInvite(in);
    CHECK(code.rfind("LZ-", 0) == 0 && looksLikeInvite(code) && !looksLikeReturn(code));

    Invite out;
    CHECK(decodeInvite(code, out) && out.fp == fp && out.port == 27315 && out.addrs.size() == 4);
    CHECK(out.addrs.size() == 4 && out.addrs[2].port == 41000 && out.addrs[0].ip == 0xC0A80105 &&
          out.addrs[3].kind == PathKind::Ipv6 && out.addrs[3].ip6[15] == 7);
    // Sent through a chat: lower case, no dashes, spaces around, O for 0 and l for 1.
    std::string sloppy = "  ";
    for (char c : code) {
        if (c == '-') continue;
        if (c == '0') c = 'o';
        else if (c == '1') c = 'l';
        sloppy += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
    CHECK(decodeInvite(sloppy + "  ", out) && out.fp == fp && out.addrs.size() == 4);
    // One wrong character, one missing, one too many: all noticed.
    int slipped = 0;
    for (size_t i = 3; i < code.size(); i++) {
        if (code[i] == '-') continue;
        std::string bad = code;
        bad[i] = bad[i] == '7' ? '8' : '7';
        if (decodeInvite(bad, out) && out.fp == fp && out.addrs.size() == 4 && encodeInvite(out) != code) slipped++;
    }
    CHECK(slipped == 0);
    CHECK(!decodeInvite(code.substr(0, code.size() - 2), out) && !decodeInvite(code + "7Q", out));
    CHECK(!decodeInvite("", out) && !decodeInvite("LZ-", out) && !decodeInvite("192.168.1.2:27315", out));
    CHECK(!looksLikeInvite("192.168.1.2") && !looksLikeInvite("lz-host.example.org") && !looksLikeInvite("LZ-AB"));
    std::mt19937 rng(10);
    int junk = 0;
    for (int i = 0; i < 3000; i++) {
        std::string s = "LZ-";
        for (int k = static_cast<int>(rng() % 90); k > 0; k--) s += "0123456789ABCDEFGHJKMNPQRSTVWXYZ-."[rng() % 34];
        junk += decodeInvite(s, out) ? 1 : 0;
    }
    CHECK(junk <= 1);  // the 16-bit check lets one in 65536 through

    CHECK(codeIn("hier: " + code + " bis gleich!") == code && codeIn(code) == code && codeIn("LZ-nope") == "" &&
          codeIn("alz-192.168.1.2") == "" && codeIn("") == "");
    const size_t splitAt = code.find('-', 10);
    if (splitAt != std::string::npos) {
        const std::string wrapped1 = "Discord:\n" + code.substr(0, splitAt + 1) + "\r\n " + code.substr(splitAt + 1) + " bis gleich";
        const std::string wrapped2 = "Chat: " + code.substr(0, splitAt) + "\n" + code.substr(splitAt) + " ok";
        CHECK(codeIn(wrapped1) == code && codeIn(wrapped2) == code);
    }

    ReturnCode r;
    std::copy_n(fp.begin(), r.tag.size(), r.tag.begin());
    r.port = 50000;
    r.addrs = {v4(PathKind::Direct, 0x01020304, 50000)};
    const std::string back = encodeReturn(r);
    ReturnCode rr;
    CHECK(looksLikeReturn(back) && !looksLikeInvite(back) && decodeReturn(back, rr) && rr.tag == r.tag &&
          rr.port == 50000 && rr.addrs.size() == 1 && back.size() < 40);
    CHECK(!decodeReturn(code, rr) && !decodeInvite(back, out));

    // The candidates: no address twice, the relay last and late.
    Invite c;
    c.fp = fp;
    c.port = 27315;
    c.addrs = {v4(PathKind::Relay, 0x08080404, 27400), v4(PathKind::Lan, 0xC0A80105, 27315),
               v4(PathKind::Upnp, 0x5DB8D822, 27315), v4(PathKind::Direct, 0x5DB8D822, 27315)};
    const std::vector<Candidate> cand = candidatesOf(c.addrs);
    CHECK(cand.size() == 3 && cand[0].addr == makeAddr(0xC0A80105, 27315) && cand[0].kind == PathKind::Lan &&
          cand[1].kind == PathKind::Upnp && cand[2].kind == PathKind::Relay && cand[2].delayMs == kRelayDelayMs);
    CHECK(isPrivateV4(0x0A010203) && isPrivateV4(0xAC1F0001) && !isPrivateV4(0xAC200001) && isSharedV4(0x64400001) &&
          kindOfAddr(makeAddr(0xC0A80001, 1)) == PathKind::Lan && kindOfAddr(makeAddr(0x64400001, 1)) == PathKind::Vpn &&
          kindOfAddr(makeAddr(0x08080808, 1)) == PathKind::Direct);
}

static void testConnectPackets() {
    Punch p;
    p.tag = {1, 2, 3, 4};
    p.nonce = 0x1122334455667788ull;
    const auto punch = encodePunch(p);
    Punch p2;
    CHECK(punch.size() == 13 && punch[0] == static_cast<uint8_t>(Packet::Punch) &&
          decodePunch(punch.data(), punch.size(), p2) && p2.tag == p.tag && p2.nonce == p.nonce);
    CHECK(refusesCuts(punch, [&](const uint8_t* d, size_t n) { return decodePunch(d, n, p2); }));

    Beacon b;
    b.protocol = kProtocol;
    b.version = kLinkVersion;
    b.build = 0x1234;
    b.port = 27315;
    b.fp = {1, 2, 3, 4, 5, 6, 7, 8};
    b.model = 0xABCDEF;
    b.name = "Jason";
    const auto beacon = encodeBeacon(b);
    Beacon b2;
    CHECK(beacon.size() <= 128 && beacon[0] == static_cast<uint8_t>(Packet::Beacon) &&
          decodeBeacon(beacon.data(), beacon.size(), b2) && b2.name == "Jason" && b2.port == 27315 && b2.fp == b.fp &&
          b2.model == b.model && b2.build == b.build);
    CHECK(refusesCuts(beacon, [&](const uint8_t* d, size_t n) { return decodeBeacon(d, n, b2); }));
    b.name = "a\x1b[31m";  // no control characters onto the card
    const auto dirty = encodeBeacon(b);
    CHECK(!decodeBeacon(dirty.data(), dirty.size(), b2) || b2.name.find('\x1b') == std::string::npos);

    RelayHello h;
    h.role = RelayHello::Joined;
    h.paired = true;
    h.room = relayRoom(b.fp);
    const auto hello = encodeRelayHello(h);
    RelayHello h2;
    CHECK(hello.size() == 24 && hello[0] == static_cast<uint8_t>(Packet::RelayHello) &&
          decodeRelayHello(hello.data(), hello.size(), h2) && h2.role == RelayHello::Joined && h2.paired &&
          h2.room == h.room && relayRoom(b.fp) != relayRoom(Fingerprint{9}));
    CHECK(refusesCuts(hello, [&](const uint8_t* d, size_t n) { return decodeRelayHello(d, n, h2); }));

    std::mt19937 rng(11);
    bool survived = true;
    for (int i = 0; i < 4000; i++) {
        std::vector<uint8_t> junk(rng() % 160);
        for (auto& x : junk) x = static_cast<uint8_t>(rng());
        if (!junk.empty() && i % 2)
            junk[0] = static_cast<uint8_t>(i % 4 == 1 ? Packet::Beacon : i % 8 == 3 ? Packet::Punch : Packet::RelayHello);
        decodePunch(junk.data(), junk.size(), p2);
        decodeBeacon(junk.data(), junk.size(), b2);
        decodeRelayHello(junk.data(), junk.size(), h2);
        survived = survived && b2.name.size() <= 32;
    }
    CHECK(survived);
}

// A STUN Binding success answer for ID that reports IP:PORT, as a server writes it (XOR-MAPPED-ADDRESS).
static std::vector<uint8_t> stunAnswer(const nat::StunId& id, uint32_t ip, uint16_t port) {
    const uint32_t cookie = 0x2112A442;
    std::vector<uint8_t> d = {0x01, 0x01, 0x00, 0x0C, 0x21, 0x12, 0xA4, 0x42};
    d.insert(d.end(), id.begin(), id.end());
    const uint16_t xport = static_cast<uint16_t>(port ^ (cookie >> 16));
    const uint32_t xip = ip ^ cookie;
    for (const uint32_t v : {0x00u, 0x20u, 0x00u, 0x08u, 0x00u, 0x01u}) d.push_back(static_cast<uint8_t>(v));
    d.push_back(static_cast<uint8_t>(xport >> 8)), d.push_back(static_cast<uint8_t>(xport));
    for (int s = 24; s >= 0; s -= 8) d.push_back(static_cast<uint8_t>(xip >> s));
    return d;
}

static void testNatCodecs() {
    nat::StunId id{};
    for (size_t i = 0; i < id.size(); i++) id[i] = static_cast<uint8_t>(i + 1);
    const auto req = nat::stunRequest(id);
    CHECK(req.size() == 20 && req[0] == 0x00 && req[1] == 0x01 && nat::isStun(req.data(), req.size()));
    const auto ans = stunAnswer(id, 0x5DB8D822, 41000);
    Addr mapped = 0;
    CHECK(nat::stunResponse(ans.data(), ans.size(), id, mapped) && mapped == makeAddr(0x5DB8D822, 41000));
    nat::StunId other = id;
    other[0] ^= 1;
    CHECK(!nat::stunResponse(ans.data(), ans.size(), other, mapped));
    CHECK(refusesCuts(ans, [&](const uint8_t* d, size_t n) { return nat::stunResponse(d, n, id, mapped); }));
    const uint8_t linkData[24] = {0x20, 1, 2, 3};
    CHECK(!nat::isStun(linkData, sizeof(linkData)));  // the link's packets are never taken for STUN

    CHECK(nat::pmpAddressRequest().size() == 2 && nat::pmpMapRequest(27315, 27315, 3600).size() == 12);
    const std::vector<uint8_t> address = {0, 128, 0, 0, 0, 0, 0, 1, 93, 184, 216, 34};
    uint32_t ip = 0;
    CHECK(nat::pmpAddressResponse(address.data(), address.size(), ip) && ip == 0x5DB8D822);
    const std::vector<uint8_t> map = {0, 129, 0, 0, 0, 0, 0, 1, 0x6A, 0xB3, 0x6A, 0xB4, 0, 0, 0x0E, 0x10};
    uint16_t in = 0, ext = 0;
    uint32_t life = 0;
    CHECK(nat::pmpMapResponse(map.data(), map.size(), in, ext, life) && in == 27315 && ext == 27316 && life == 3600);
    CHECK(refusesCuts(map, [&](const uint8_t* d, size_t n) { return nat::pmpMapResponse(d, n, in, ext, life); }));
    auto denied = map;
    denied[3] = 2;  // result code: not authorised
    CHECK(!nat::pmpMapResponse(denied.data(), denied.size(), in, ext, life));

    std::string location;
    CHECK(nat::ssdpSearch("x").find("M-SEARCH") == 0);
    CHECK(nat::ssdpLocation("HTTP/1.1 200 OK\r\nLocation:  http://192.168.1.1:5000/desc.xml\r\nST: x\r\n\r\n", location) &&
          location == "http://192.168.1.1:5000/desc.xml");
    CHECK(!nat::ssdpLocation("HTTP/1.1 404\r\n\r\n", location) && !nat::ssdpLocation("LOCATION", location));
    nat::Url url;
    CHECK(nat::parseUrl("http://192.168.1.1:5000/desc.xml", url) && url.ip == 0xC0A80101 && url.port == 5000 &&
          url.path == "/desc.xml");
    CHECK(!nat::parseUrl("https://192.168.1.1/", url) && !nat::parseUrl("http://router.local/", url) &&
          !nat::parseUrl("http://192.168.1.1/a\r\nX: y", url) && !nat::parseUrl("http://", url));

    const std::string xml =
        "<root><device><serviceList><service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1"
        "</serviceType><controlURL>/l3</controlURL></service></serviceList><deviceList><device><serviceList>"
        "<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType>"
        "<controlURL>/ctl/IPConn</controlURL></service></serviceList></device></deviceList></device></root>";
    nat::IgdService service;
    nat::Url control;
    CHECK(nat::findWanService(xml, service) && service.control == "/ctl/IPConn");
    CHECK(nat::parseUrl("http://192.168.1.1:5000/desc.xml", url) && nat::controlUrl(xml, url, service, control) &&
          control.ip == url.ip && control.port == 5000 && control.path == "/ctl/IPConn");
    nat::IgdService away = service;
    away.control = "http://93.184.216.34/steal";  // another machine: not followed
    CHECK(!nat::controlUrl(xml, url, away, control));
    bool cuts = true;
    for (size_t n = 0; n < xml.size(); n += 3) {
        nat::IgdService s;
        if (nat::findWanService(xml.substr(0, n), s)) cuts = cuts && s.control == "/ctl/IPConn";
    }
    CHECK(cuts);

    const std::string soap = nat::soapRequest(control, service.type, "AddPortMapping",
                                              nat::addMappingArgs(27315, 27315, 0xC0A80105, 3600));
    CHECK(soap.find("POST /ctl/IPConn HTTP/1.1") == 0 && soap.find("SOAPAction") != std::string::npos &&
          soap.find("<NewInternalClient>192.168.1.5</NewInternalClient>") != std::string::npos);
    int status = 0;
    std::string body, text;
    CHECK(nat::httpAnswer("HTTP/1.1 200 OK\r\nContent-Length: 4\r\n\r\nabcd", status, body) && status == 200 && body == "abcd");
    CHECK(nat::httpAnswer("HTTP/1.1 500 X\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2\r\nde\r\n0\r\n\r\n", status,
                          body) &&
          status == 500 && body == "abcde");
    CHECK(!nat::httpAnswer("garbage", status, body) &&
          !nat::httpAnswer("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nffffffff\r\nab", status, body));
    CHECK(nat::xmlText("<a><errorCode>718</errorCode></a>", "errorCode", text) && text == "718" &&
          !nat::xmlText("<a><errorCode>7", "errorCode", text));
}

// A guest with several addresses, a host with a fixed key.
static void testLinkCandidates() {
    auto identity = std::make_shared<crypto::KeyPair>();
    CHECK(identity->generate());
    const Fingerprint fp = fingerprintOf(identity->publicKey().data(), crypto::kPublicKeySize);
    // The key survives an export (the invite code stays valid across a restart).
    const crypto::Bytes secret = identity->exportPrivate();
    const crypto::Bytes sealed = crypto::protect(secret);
    CHECK(!secret.empty() && !sealed.empty() && sealed != secret && crypto::unprotect(sealed) == secret);
    crypto::KeyPair again;
    CHECK(again.importPrivate(secret) && again.publicKey() == identity->publicKey());
    CHECK(!again.importPrivate(crypto::Bytes(10, 1)));

    const Addr dead = makeAddr(0x0A000009, 27315), live = kHostAddr, other = makeAddr(0x0A000007, 27315);
    const Addr relayed = makeAddr(0x08080404, 27400);
    const std::vector<Candidate> cand = {{dead, PathKind::Lan, 0}, {live, PathKind::Upnp, 0},
                                         {relayed, PathKind::Relay, kRelayDelayMs}};
    Link host, guest;
    host.setIdentity(identity);
    host.start(Link::Role::Host, 0, who(1, 1), 0);
    guest.start(Link::Role::Guest, cand, who(2, 2), 0, &fp);
    size_t toRelay = 0, toDead = 0;
    for (auto& o : guest.outbox()) toRelay += o.to == relayed, toDead += o.to == dead;
    CHECK(toRelay == 0 && toDead == 1 && guest.outbox().size() == 2);  // the relay only later

    uint32_t now = 0;
    auto carry = [&](Link& from, Link& to, Addr seenAs, const std::function<bool(const Link::Out&)>& pass) {
        std::vector<Link::Out> out;
        out.swap(from.outbox());
        for (auto& o : out)
            if (pass(o)) to.onPacket(seenAs, o.data.data(), o.data.size(), now);
        return out;
    };
    Addr guestSeenAs = kGuestAddr;
    auto step = [&] {
        now += 16;
        guest.tick(now);
        host.tick(now);
        guest.flush(now);
        host.flush(now);
        carry(guest, host, guestSeenAs, [&](const Link::Out& o) { return o.to == live || o.to == host.peer(); });
        carry(host, guest, live, [](const Link::Out&) { return true; });
    };
    for (int i = 0; i < 40; i++) step();
    CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);
    CHECK(guest.peer() == live && guest.verified() && guest.path() == PathKind::Upnp && host.path() == PathKind::Lan);
    CHECK(guest.safetyCode() == host.safetyCode() && !host.verified());

    // NAT drift: the guest's packets now come from another port. Nothing moves at once, after 2 s of silence it does.
    const Addr drifted = makeAddr(addrIp(kGuestAddr), static_cast<uint16_t>(addrPort(kGuestAddr) + 1));
    guestSeenAs = drifted;
    step();
    CHECK(host.peer() == kGuestAddr);
    for (int i = 0; i < 300; i++) {
        now += 16;
        guest.tick(now);
        guest.flush(now);
        carry(guest, host, drifted, [](const Link::Out&) { return true; });
        host.tick(now);
        host.flush(now);
        carry(host, guest, live, [&](const Link::Out& o) { return o.to == drifted; });
    }
    CHECK(host.peer() == drifted && host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

    // The wrong key behind one of the addresses (an old host, somebody in between): not taken.
    Link impostor, g2;
    impostor.start(Link::Role::Host, 0, who(5, 5), 0);
    g2.start(Link::Role::Guest, cand, who(2, 2), 0, &fp);
    now = 0;
    std::vector<Link::Out> out;
    out.swap(g2.outbox());
    for (auto& o : out) impostor.onPacket(kGuestAddr, o.data.data(), o.data.size(), now);
    for (auto& o : impostor.outbox()) g2.onPacket(other, o.data.data(), o.data.size(), now);
    CHECK(g2.state() == Link::State::Waiting && g2.wrongKey() >= 1 && !g2.verified() && g2.peer() == 0);
    // The real host answers from an address the code did not name: the key decides.
    Link h2;
    h2.setIdentity(identity);
    h2.start(Link::Role::Host, 0, who(1, 1), 0);
    for (auto& o : out) h2.onPacket(kGuestAddr, o.data.data(), o.data.size(), now);
    for (auto& o : h2.outbox()) g2.onPacket(other, o.data.data(), o.data.size(), now);
    CHECK(g2.peer() == other && g2.verified() && g2.path() == PathKind::Unknown);  // a path only once connected

    // The same Hello arrives two ways: one key, two identical Welcomes, the connection from the one that answers.
    Link h3, g3;
    h3.setIdentity(identity);
    h3.start(Link::Role::Host, 0, who(1, 1), 0);
    g3.start(Link::Role::Guest, cand, who(2, 2), 0, &fp);
    out.clear();
    out.swap(g3.outbox());
    h3.onPacket(makeAddr(0xC0A80004, 5), out[0].data.data(), out[0].data.size(), now);
    h3.onPacket(makeAddr(0x5DB8D822, 6), out[0].data.data(), out[0].data.size(), now);
    CHECK(h3.outbox().size() == 2 && h3.outbox()[0].data == h3.outbox()[1].data && h3.stats().rejected == 0);
    g3.onPacket(live, h3.outbox()[1].data.data(), h3.outbox()[1].data.size(), now);
    h3.outbox().clear();
    g3.flush(now += 16);
    for (auto& o : g3.outbox()) h3.onPacket(makeAddr(0x5DB8D822, 6), o.data.data(), o.data.size(), now);
    CHECK(h3.state() == Link::State::Connected && h3.peer() == makeAddr(0x5DB8D822, 6) && h3.path() == PathKind::Direct);

    // 30 % loss on the way: still found.
    int connected = 0;
    for (int seed = 0; seed < 5; seed++) {
        Link h4, g4;
        h4.setIdentity(identity);
        h4.start(Link::Role::Host, 0, who(1, 1), 0);
        g4.start(Link::Role::Guest, cand, who(2, 2), 0, &fp);
        std::mt19937 rng(100 + seed);
        uint32_t t = 0;
        for (int i = 0; i < 900 && !(h4.state() == Link::State::Connected && g4.state() == Link::State::Connected); i++) {
            t += 16;
            g4.tick(t), h4.tick(t), g4.flush(t), h4.flush(t);
            std::vector<Link::Out> a, b;
            a.swap(g4.outbox());
            b.swap(h4.outbox());
            for (auto& o : a)
                if (o.to == live && rng() % 10 >= 3) h4.onPacket(kGuestAddr, o.data.data(), o.data.size(), t);
            for (auto& o : b)
                if (rng() % 10 >= 3) g4.onPacket(live, o.data.data(), o.data.size(), t);
        }
        connected += h4.state() == Link::State::Connected && g4.state() == Link::State::Connected;
    }
    CHECK(connected == 5);
}

static void testConnector() {
    const Fingerprint fp = {1, 2, 3, 4, 5, 6, 7, 8};
    const Addr stunA = makeAddr(0x11111111, 3478), stunB = makeAddr(0x22222222, 3478);
    const Addr relay = makeAddr(0x33333333, 27400);
    Link link;
    Connector host;
    host.startHost(fp, 27315, 1000);
    host.setLocal({v4(PathKind::Lan, 0xC0A80105, 27315)});
    host.setStunServers({stunA, stunB}, 1000);
    CHECK(host.outbox().size() == 2 && host.inviteCode(1000).empty());
    nat::StunId id{};
    std::copy_n(host.outbox()[0].data.begin() + 8, 12, id.begin());
    const auto ans = stunAnswer(id, 0x5DB8D822, 40000);
    CHECK(host.onPacket(stunB, ans.data(), ans.size(), 1100, link) && host.info().stunAnswered == 0);  // not asked that
    CHECK(host.onPacket(stunA, ans.data(), ans.size(), 1100, link) && host.info().stunAnswered == 1);
    CHECK(host.onPacket(stunA, ans.data(), ans.size(), 1101, link) && host.info().stunAnswered == 1);  // a copy
    Invite in;
    CHECK(decodeInvite(host.inviteCode(1100), in) && in.addrs.size() == 2 && in.addrs[0].kind == PathKind::Lan &&
          in.addrs[1].ip == 0x5DB8D822 && in.addrs[1].port == 40000 && in.fp == fp);
    // A router mapping: waited for, then in the code before what STUN saw.
    host.expectMapping();
    CHECK(host.inviteCode(1200).empty() && !host.inviteCode(1000 + Connector::kCollectMs).empty());
    host.setMapping(0, 27315);
    CHECK(decodeInvite(host.inviteCode(1200), in) && in.addrs.size() == 3 && in.addrs[1].kind == PathKind::Upnp &&
          in.addrs[1].ip == 0x5DB8D822 && in.addrs[1].port == 27315);
    host.setMapping(0x0A000001, 27315);  // a router behind a router: its "external" address is no use
    CHECK(decodeInvite(host.inviteCode(1200), in) && in.addrs[1].ip == 0x5DB8D822);

    // Beacon once a second while waiting; relay sign-in; a punch only with a return code of this session.
    Beacon b;
    b.protocol = kProtocol, b.port = 27315, b.fp = fp, b.name = "Jason";
    host.setBeacon(b, {0xFFFFFFFF}, kBeaconPort);
    host.setRelay(relay);
    host.outbox().clear();
    for (uint32_t t = 2000; t < 4000; t += 16) host.tick(t, false);
    size_t beacons = 0, signins = 0;
    for (auto& o : host.outbox()) {
        beacons += o.data[0] == static_cast<uint8_t>(Packet::Beacon) && o.to == makeAddr(0xFFFFFFFF, kBeaconPort);
        signins += o.to == relay && o.data[0] == static_cast<uint8_t>(Packet::RelayHello);
    }
    CHECK(beacons == 2 && signins == 2);
    host.outbox().clear();
    host.tick(9000, true);
    CHECK(host.outbox().empty());  // connected: silent

    Connector guest;
    guest.startGuest(fp, 50000, 1000);
    guest.setLocal({v4(PathKind::Lan, 0xC0A80106, 50000)});
    CHECK(guest.returnCode(2000).empty());
    ReturnCode rc;
    CHECK(decodeReturn(guest.returnCode(1000 + Connector::kReturnAfterMs), rc) && rc.port == 50000 && rc.addrs.size() == 1);
    ReturnCode foreign = rc;
    foreign.tag[0] ^= 1;
    CHECK(!host.punch(foreign, 10000) && host.punch(rc, 10000) && host.punching(10000));
    for (uint32_t t = 10000; t < 11000; t += 16) host.tick(t, false);
    size_t punches = 0;
    std::vector<uint8_t> punch;
    for (auto& o : host.outbox())
        if (o.to == makeAddr(0xC0A80106, 50000) && o.data[0] == static_cast<uint8_t>(Packet::Punch))
            punches++, punch = o.data;
    CHECK(punches >= 3 && punches <= 5 && !host.punching(10000 + Connector::kPunchForMs));

    // The punch reaching the guest: the sender becomes one more candidate, called at once.
    Link gl;
    gl.start(Link::Role::Guest, makeAddr(0x0A000009, 1), who(2, 2), 0);
    gl.outbox().clear();
    const Addr from = makeAddr(0x5DB8D822, 40000);
    CHECK(!punch.empty() && guest.onPacket(from, punch.data(), punch.size(), 100, gl));
    CHECK(gl.outbox().size() == 1 && gl.outbox()[0].to == from && gl.outbox()[0].data[0] == static_cast<uint8_t>(Packet::Hello));
    const uint8_t data[30] = {static_cast<uint8_t>(Packet::Data)};
    CHECK(!guest.onPacket(from, data, sizeof(data), 100, gl));  // the link's own packets pass

    LanDirectory dir;
    const auto beacon = encodeBeacon(b);
    CHECK(dir.onPacket(makeAddr(0xC0A80105, kBeaconPort), beacon.data(), beacon.size(), 100, Fingerprint{}));
    CHECK(dir.onPacket(makeAddr(0xC0A80105, kBeaconPort), beacon.data(), beacon.size(), 1100, Fingerprint{}));
    CHECK(dir.entries().size() == 1 && dir.entries()[0].game == makeAddr(0xC0A80105, 27315) &&
          dir.entries()[0].beacon.name == "Jason");
    LanDirectory own;
    CHECK(own.onPacket(from, beacon.data(), beacon.size(), 100, fp) && own.entries().empty());
    for (uint8_t i = 0; i < 20; i++) {
        Beacon many = b;
        many.fp[0] = static_cast<uint8_t>(100 + i);
        const auto pkt = encodeBeacon(many);
        dir.onPacket(makeAddr(0xC0A80110, 5), pkt.data(), pkt.size(), 1200, Fingerprint{});
    }
    CHECK(dir.entries().size() == LanDirectory::kMax);
    dir.expire(1200 + LanDirectory::kForgetMs + 1);
    CHECK(dir.entries().empty());
}

// The real sockets: dual stack and the address helpers, on this PC only.
static void testDualStack() {
    CHECK(resolveTarget("192.168.1.2:4000", 27315) == makeAddr(0xC0A80102, 4000));
    const Addr six = resolveTarget("[::1]:4000", 27315);
    CHECK(six && isAddr6(six) && addrText(six) == "[::1]:4000" && resolveTarget("::1", 4000) == six);
    Udp a, b;
    CHECK(a.open(0, Udp::DualStack) && b.open(0, Udp::DualStack));
    auto roundTrip = [&](Addr to) {
        if (!a.send(to, {1, 2, 3})) return false;
        std::vector<uint8_t> pkt;
        Addr from = 0;
        for (int i = 0; i < 200; i++) {
            if (b.receive(from, pkt) && pkt.size() == 3) return isAddr6(from) || addrPort(from) == a.port();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return false;
    };
    CHECK(roundTrip(makeAddr(0x7F000001, b.port())));
    if (b.dualStack()) CHECK(roundTrip(resolveTarget("[::1]:" + std::to_string(b.port()), 1)));
    a.close();
    b.close();
}

static void testConnecting() {
    testInviteCodes();
    testConnectPackets();
    testNatCodecs();
    testLinkCandidates();
    testConnector();
    testDualStack();
}
