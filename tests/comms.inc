// S10 unit tests: Ev::Comms codec, chat cleaning and limits, waypoint sync, partner blip planner, HUD bearing, loss.
#include "luzlink/comms.h"

static void testComms() {
    // 1. Reserved slot, diagnostics mapping, CSV columns.
    {
        static_assert(static_cast<uint8_t>(Ev::Comms) == 22, "Ev::Comms must use reserved slot 22");
        CHECK(evKindOf(static_cast<uint8_t>(Ev::Comms)) == EvKind::Comms);
        CHECK(std::string(evKindName(EvKind::Comms)) == "Comms");
        CHECK(std::string(evKindName(EvKind::Other)) == "Other");
        const std::string h = TrafficLog::csvHeader();
        CHECK(h.find(",ev_comms_in,ev_comms_out") != std::string::npos);
        TrafficLog log;
        log.reset(0);
        log.onEvent(false, static_cast<uint8_t>(Ev::Comms), 20);
        log.onEvent(true, static_cast<uint8_t>(Ev::Comms), 20);
        CHECK(log.advance(1100, Link::Stats{}, 1.f, SyncLevel::Ok));
        const std::string row = TrafficLog::csvRow(log.latest());
        CHECK(std::count(h.begin(), h.end(), ',') == std::count(row.begin(), row.end(), ','));
        // Other pillars append their columns after these, so find them by name.
        const size_t at = static_cast<size_t>(std::count(h.begin(), h.begin() + h.find(",ev_comms_in"), ','));
        size_t p = 0;
        for (size_t i = 0; i <= at && p != std::string::npos; i++) p = row.find(',', i ? p + 1 : 0);
        CHECK(p != std::string::npos && row.compare(p, 4, ",1,1") == 0);
    }

    // 2. Round trips: chat with multi-byte characters, waypoint set and clear.
    const std::string umlaut = "Gr\xC3\xBC\xC3\x9F"
                               "e \xF0\x9F\x9A\x97 am Hafen";  // "Grüße 🚗 am Hafen"
    CommsEvent chat;
    chat.kind = CommsKind::Chat;
    chat.seq = 7;
    chat.timeMs = 123456;
    chat.text = umlaut;
    CommsEvent set;
    set.kind = CommsKind::WaypointSet;
    set.seq = 8;
    set.timeMs = 123999;
    set.pos = {-2345.67f, 4567.89f, 12.34f};
    CommsEvent clear;
    clear.kind = CommsKind::WaypointClear;
    clear.flags = kCommsKeepAdopted;
    clear.seq = 9;
    {
        const auto b = encodeEvent(chat);
        CHECK(eventKind(b) == static_cast<uint8_t>(Ev::Comms));
        CommsEvent o;
        CHECK(decodeEvent(b, o));
        CHECK(o.kind == CommsKind::Chat && o.seq == 7 && o.timeMs == 123456 && o.text == umlaut && !o.flags);
        const auto s = encodeEvent(set);
        CHECK(s.size() == 2 + 10 + 12 && decodeEvent(s, o));
        CHECK(o.kind == CommsKind::WaypointSet && near(o.pos, set.pos, 0.02f));
        const auto c = encodeEvent(clear);
        CHECK(c.size() == 2 + 10 && decodeEvent(c, o));
        CHECK(o.kind == CommsKind::WaypointClear && o.flags == kCommsKeepAdopted && o.seq == 9);

        CommsEvent ping;
        ping.kind = CommsKind::Ping3D;
        ping.seq = 10;
        ping.timeMs = 124500;
        ping.pos = {120.5f, -340.25f, 18.75f};
        ping.targetNetId = 42;
        ping.pingKind = PingKind::Entity;
        const auto pWire = encodeEvent(ping);
        CHECK(pWire.size() == 27 && decodeEvent(pWire, o));
        CHECK(o.kind == CommsKind::Ping3D && o.seq == 10 && o.targetNetId == 42 &&
              o.pingKind == PingKind::Entity && (o.flags & kPingFlagEntity) != 0 && near(o.pos, ping.pos, 0.02f));

        CommsEvent bad = chat;
        bad.text = " \r\n\t ";
        CHECK(encodeEvent(bad).empty());
        bad = set;
        bad.pos.x = 1e9f;
        CHECK(encodeEvent(bad).empty());
        bad.pos.x = std::numeric_limits<float>::quiet_NaN();
        CHECK(encodeEvent(bad).empty());
        bad = ping;
        bad.pos.z = std::numeric_limits<float>::infinity();
        CHECK(encodeEvent(bad).empty());
    }

    // 3. Truncation, trailing bytes, bad fields and junk are refused without touching the output.
    for (const CommsEvent& e : {chat, set, clear}) {
        const auto good = encodeEvent(e);
        CommsEvent o;
        o.seq = 4242;
        for (size_t n = 0; n < good.size(); n++) {
            CHECK(!decodeEvent(std::vector<uint8_t>(good.begin(), good.begin() + n), o));
        }
        auto longer = good;
        longer.push_back(0);
        CHECK(!decodeEvent(longer, o));
        CHECK(o.seq == 4242);
    }
    {
        CommsEvent o;
        auto b = encodeEvent(chat);
        for (const uint8_t kind : {uint8_t{0}, uint8_t{5}, uint8_t{9}, uint8_t{255}}) {
            auto x = b;
            x[2] = kind;
            CHECK(!decodeEvent(x, o));
        }
        // Ping3D validation: truncation, trailing byte, inconsistent entity flag vs targetNetId, bad pingKind.
        {
            CommsEvent p;
            p.kind = CommsKind::Ping3D;
            p.seq = 55;
            p.pos = {12.f, 34.f, 5.f};
            p.targetNetId = 7;
            p.pingKind = PingKind::Danger;
            const auto pw = encodeEvent(p);
            CHECK(pw.size() == 27);
            for (size_t cut = 0; cut < pw.size(); ++cut) {
                CHECK(!decodeEvent(std::vector<uint8_t>(pw.begin(), pw.begin() + static_cast<ptrdiff_t>(cut)), o));
            }
            auto extra = pw;
            extra.push_back(0xEE);
            CHECK(!decodeEvent(extra, o));
            // Clear entity flag while targetNetId != 0 -> must reject!
            auto mismatch = pw;
            mismatch[3] &= static_cast<uint8_t>(~kPingFlagEntity);
            CHECK(!decodeEvent(mismatch, o));
            // Out-of-range pingKind (3) -> must reject!
            auto badPk = pw;
            badPk.back() = 3;
            CHECK(!decodeEvent(badPk, o));
            // Unknown flag bit 0x80 -> must reject!
            auto badFl = pw;
            badFl[3] |= 0x80;
            CHECK(!decodeEvent(badFl, o));
        }
        auto flags = b;
        flags[3] = 1;  // chat has none
        CHECK(!decodeEvent(flags, o));
        auto c = encodeEvent(clear);
        c[3] = 0x80;
        CHECK(!decodeEvent(c, o));
        auto s = encodeEvent(set);
        s[3] = 1;
        CHECK(!decodeEvent(s, o));
        s = encodeEvent(set);
        s[2 + 10 + 3] = 0x7F;  // x far outside the world
        CHECK(!decodeEvent(s, o));

        // A chat line that is only junk bytes, or longer than the wire allows.
        auto junkText = [&](const std::string& t) {
            Writer w;
            w.u8(static_cast<uint8_t>(Msg::Event));
            w.u8(static_cast<uint8_t>(Ev::Comms));
            w.u8(1);
            w.u8(0);
            w.u32(1);
            w.u32(1);
            w.u16(static_cast<uint16_t>(t.size()));
            w.put(t.data(), t.size());
            return w.bytes();
        };
        CHECK(!decodeEvent(junkText(""), o));
        CHECK(!decodeEvent(junkText("\xFF\xFE\xC0\x80"), o));
        CHECK(!decodeEvent(junkText(std::string(kChatMaxBytes + 1, 'a')), o));
        CHECK(decodeEvent(junkText(std::string(400, 'a')), o) && o.text.size() == kChatMaxChars);

        uint32_t x = 0x9E3779B9u;
        int accepted = 0;
        for (int i = 0; i < 20000; i++) {
            auto rnd = [&] {
                x ^= x << 13, x ^= x >> 17, x ^= x << 5;
                return x;
            };
            std::vector<uint8_t> p{static_cast<uint8_t>(Msg::Event), static_cast<uint8_t>(Ev::Comms)};
            const size_t n = rnd() % 48;
            for (size_t k = 0; k < n; k++) p.push_back(static_cast<uint8_t>(rnd()));
            if (n > 1 && (i & 1)) p[2] = static_cast<uint8_t>(1 + rnd() % 3), p[3] = 0;
            if (decodeEvent(p, o)) {
                accepted++;
                CHECK(o.text.size() <= kChatMaxBytes && utf8Length(o.text) <= kChatMaxChars);
                CHECK(std::fabs(o.pos.x) <= kWorldLimit && std::fabs(o.pos.y) <= kWorldLimit);
            }
        }
        CHECK(accepted > 0);
    }

    // 4. Text cleaning.
    {
        CHECK(cleanChat("  hallo \t  du \n") == "hallo du");
        CHECK(cleanChat("a\x01" "b\x7F" "c") == "abc");
        CHECK(cleanChat("links\xE2\x80\xAE" "rechts") == "linksrechts");  // U+202E
        CHECK(cleanChat("\xC3") == "");                                     // cut sequence
        CHECK(cleanChat("\xED\xA0\x80x") == "x");                           // surrogate
        CHECK(cleanChat("\xC0\xAFy") == "y");                               // overlong
        std::string many;
        for (int i = 0; i < 300; i++) many += "\xC3\xA4";
        const std::string cut = cleanChat(many);
        CHECK(utf8Length(cut) == 180 && cut.size() == 360);
        CHECK(utf8Length(cleanChat(std::string(179, 'a') + " b")) == 179);  // never ends in a space
        std::string s = "a\xC3\xA4";
        utf8Pop(s);
        CHECK(s == "a");
        utf8Pop(s);
        utf8Pop(s);
        CHECK(s.empty());
    }

    // 5. Rate limiter, also across the clock wrap.
    for (const uint32_t start : {uint32_t{1000}, uint32_t{0xFFFFF000u}}) {
        RateLimiter r(4, 1500);
        for (int i = 0; i < 4; i++) CHECK(r.take(start));
        CHECK(!r.take(start) && r.waitMs(start) == 1500);
        CHECK(!r.take(start + 1499));
        CHECK(r.take(start + 1500));
        CHECK(!r.take(start + 1600));
        for (int i = 0; i < 4; i++) CHECK(r.take(start + 20000));  // refilled, never more than the burst
        CHECK(!r.take(start + 20000));
    }

    // 6. Chat channel: sending, limits, replay guard, flood, history, new partner.
    {
        CommsChannel a, b;
        CommsEvent e;
        CHECK(a.say("   ", "A", 10, e) == ChatResult::Empty);
        CHECK(a.say("eins", "A", 10, e) == ChatResult::Ok && e.seq == 1 && e.kind == CommsKind::Chat);
        CHECK(b.accept(e, "A", 20));
        CHECK(!b.accept(e, "A", 25));  // replay
        CHECK(b.stats().stale == 1 && b.stats().chatRecv == 1 && b.history().size() == 1);
        CHECK(!b.history().back().mine && b.history().back().text == "eins" && b.history().back().name == "A");
        for (int i = 0; i < 3; i++) CHECK(a.say("mehr", "A", 11, e) == ChatResult::Ok);
        CHECK(a.say("zu viel", "A", 12, e) == ChatResult::TooFast && a.stats().chatLimitedOut == 1);
        CHECK(a.say("wieder", "A", 1600, e) == ChatResult::Ok);
        CHECK(a.history().size() == 5 && a.history().back().mine);

        // A partner that floods is cut off here.
        CommsEvent spam;
        spam.kind = CommsKind::Chat;
        spam.text = "spam";
        int in = 0;
        for (uint32_t i = 0; i < 100; i++) {
            spam.seq = 100 + i;
            in += b.accept(spam, "A", 2000) ? 1 : 0;
        }
        CHECK(in <= static_cast<int>(CommsChannel::kRecvBurst) && b.stats().chatLimitedIn >= 92);
        CHECK(b.history().size() <= CommsChannel::kHistory);
        CHECK(a.say("", "A", 9000, e) == ChatResult::Empty);

        // Wrap: a sequence just past 2^32 is newer.
        CommsChannel c;
        spam.seq = 0xFFFFFFFFu;
        CHECK(c.accept(spam, "A", 0));
        spam.seq = 1;
        CHECK(c.accept(spam, "A", 0));
        spam.seq = 0xFFFFFFF0u;
        CHECK(!c.accept(spam, "A", 0));
        c.newPeer();  // the partner restarted: it counts from 1 again
        CHECK(c.accept(spam, "A", 0));
        for (uint32_t i = 0; i < 100; i++) {
            spam.seq++;
            c.accept(spam, "A", 10000 + i * 1000);
        }
        CHECK(c.history().size() == CommsChannel::kHistory);
    }

    // 7. Waypoint: marker mode shares changes, arrival is marked.
    const Vec3 far{5000, 5000, 0};
    {
        WaypointSync w;
        w.configure(WaypointMode::Marker, true);
        CommsEvent o;
        CHECK(!w.onLocal({}, {}, 0, o));  // nothing set: nothing to say
        CHECK(w.onLocal({true, {100, 200, 0}}, {}, 10, o) && o.kind == CommsKind::WaypointSet);
        CHECK(!w.onLocal({true, {100.5f, 200.5f, 0}}, {}, 20, o));  // the same place
        CHECK(w.onLocal({true, {400, 200, 0}}, {}, 30, o) && near(o.pos.x, 400, 0.01f));
        CHECK(w.onLocal({}, far, 40, o) && o.kind == CommsKind::WaypointClear && o.flags == 0);
        CHECK(w.onLocal({true, {400, 200, 0}}, far, 50, o));
        CHECK(w.onLocal({}, {401, 201, 5}, 60, o) && o.flags == kCommsKeepAdopted);  // reached it
        // Sharing switched off with a waypoint set: the partner's marker goes, once.
        CHECK(w.onLocal({true, {1, 2, 3}}, far, 70, o));
        w.configure(WaypointMode::Off, true);
        CHECK(w.onLocal({true, {1, 2, 3}}, far, 80, o) && o.kind == CommsKind::WaypointClear &&
              o.flags == kCommsKeepAdopted);
        CHECK(!w.onLocal({true, {1, 2, 3}}, far, 90, o));
        // And on again: it is sent anew.
        w.configure(WaypointMode::Marker, true);
        CHECK(w.onLocal({true, {1, 2, 3}}, far, 100, o) && o.kind == CommsKind::WaypointSet);
        w.reset();  // a new partner: sent again
        CHECK(w.onLocal({true, {1, 2, 3}}, far, 110, o) && o.kind == CommsKind::WaypointSet);

        CommsEvent r;
        r.kind = CommsKind::WaypointSet;
        r.pos = {7, 8, 9};
        WaypointOrder ord = w.onRemote(r, 200);
        CHECK(ord.action == WaypointAction::ShowMarker && w.peerHasWaypoint() && near(ord.pos.x, 7, 0.01f));
        r.kind = CommsKind::WaypointClear;
        CHECK(w.onRemote(r, 210).action == WaypointAction::HideMarker && !w.peerHasWaypoint());
        r.kind = CommsKind::Chat;
        CHECK(w.onRemote(r, 220).action == WaypointAction::None);
    }

    // 7b. Adopt mode: the partner's waypoint becomes the own one without coming back as a change.
    {
        WaypointSync guest;
        guest.configure(WaypointMode::Adopt, false);
        CommsEvent o, r;
        CHECK(!guest.onLocal({}, far, 0, o));
        r.kind = CommsKind::WaypointSet;
        r.pos = {300, 400, 20};
        WaypointOrder ord = guest.onRemote(r, 1000);
        CHECK(ord.action == WaypointAction::SetOwn && near(ord.pos.y, 400, 0.01f));
        CHECK(!guest.onLocal({}, far, 1050, o));                      // the game has not shown it yet
        CHECK(!guest.onLocal({true, {300, 400, 0}}, far, 1300, o));   // now it has: no echo
        CHECK(!guest.onLocal({true, {300, 400, 0}}, far, 5000, o));
        CHECK(guest.onRemote(r, 5100).action == WaypointAction::None);  // already there
        r.kind = CommsKind::WaypointClear;
        r.flags = kCommsKeepAdopted;  // the partner arrived: ours stays
        CHECK(guest.onRemote(r, 5200).action == WaypointAction::None);
        r.flags = 0;
        CHECK(guest.onRemote(r, 5300).action == WaypointAction::ClearOwn);
        CHECK(!guest.onLocal({}, far, 5400, o));
        // The game never takes it (not allowed just now): after the grace time the real state is told.
        r.kind = CommsKind::WaypointSet;
        r.pos = {900, 900, 0};
        CHECK(guest.onRemote(r, 6000).action == WaypointAction::SetOwn);
        CHECK(!guest.onLocal({}, far, 6500, o));
        CHECK(!guest.onLocal({}, far, 9000, o));  // unchanged: still nothing to send

        // Both set at the same time: the host's stays on both sides.
        WaypointSync host;
        host.configure(WaypointMode::Adopt, true);
        guest.reset();
        CommsEvent fromHost, fromGuest;
        CHECK(!host.onLocal({}, far, 0, o));
        CHECK(!guest.onLocal({}, far, 0, o));
        CHECK(host.onLocal({true, {10, 10, 0}}, far, 100, fromHost));
        CHECK(guest.onLocal({true, {20, 20, 0}}, far, 100, fromGuest));
        CHECK(host.onRemote(fromGuest, 150).action == WaypointAction::None);
        ord = guest.onRemote(fromHost, 150);
        CHECK(ord.action == WaypointAction::SetOwn && near(ord.pos.x, 10, 0.01f));
        CHECK(!guest.onLocal({true, {10, 10, 0}}, far, 300, o));
        // Later the guest may change it again.
        CHECK(guest.onLocal({true, {30, 30, 0}}, far, 5000, fromGuest));
        CHECK(host.onRemote(fromGuest, 5100).action == WaypointAction::SetOwn);

        // Off: nothing is applied, but the partner's waypoint is remembered for switching on.
        WaypointSync off;
        off.configure(WaypointMode::Off, false);
        CHECK(off.onRemote(fromHost, 0).action == WaypointAction::None && off.peerHasWaypoint());
    }

    // 8. Partner blip: entity near, coordinate far or hidden, one at a time.
    {
        BlipPlanner p;
        BlipInput in;
        in.connected = true;
        in.puppet = 55;
        in.puppetShown = true;
        in.havePos = true;
        in.peerPos = {100, 0, 0};
        BlipDecision d = p.plan(in);
        CHECK(d.mode == BlipMode::Entity && d.entity == 55);
        in.now = 1000;
        in.peerPos = {149, 0, 0};
        CHECK(p.plan(in).mode == BlipMode::Entity);
        in.peerPos = {151, 0, 0};
        d = p.plan(in);
        CHECK(d.mode == BlipMode::Coord && d.move && near(d.pos.x, 151, 0.01f));
        in.peerPos = {145, 0, 0};  // hysteresis: still coordinate
        in.now = 2000;
        CHECK(p.plan(in).mode == BlipMode::Coord);
        in.peerPos = {139, 0, 0};
        CHECK(p.plan(in).mode == BlipMode::Entity);

        in.puppetShown = false;  // hidden puppet
        in.now = 3000;
        d = p.plan(in);
        CHECK(d.mode == BlipMode::Coord && d.move);
        in.now = 3010;
        in.peerPos = {120, 0, 0};
        CHECK(!p.plan(in).move);  // not faster than 10 Hz
        in.now = 3200;
        d = p.plan(in);
        CHECK(d.move && near(d.pos.x, 120, 0.01f));
        in.now = 3400;
        in.peerPos = {120.2f, 0, 0};
        d = p.plan(in);
        CHECK(!d.move && near(d.pos.x, 120, 0.01f));  // too small a step

        in.farAway = true;
        in.farEnabled = false;
        CHECK(p.plan(in).mode == BlipMode::None);
        in.farEnabled = true;
        CHECK(p.plan(in).mode == BlipMode::Coord);
        in.havePos = false;
        CHECK(p.plan(in).mode == BlipMode::None);
        in.havePos = true;
        in.farAway = false;
        in.puppetShown = true;
        p.noteEntityFailed();
        CHECK(p.plan(in).mode == BlipMode::Coord);
        p.reset();
        CHECK(p.plan(in).mode == BlipMode::Entity);
        in.enabled = false;
        CHECK(p.plan(in).mode == BlipMode::None);
        in.enabled = true;
        in.connected = false;
        CHECK(p.plan(in).mode == BlipMode::None);
    }

    // 9. Bearing and distance for the HUD (heading 0 = north, counter-clockwise).
    {
        const Vec3 me{0, 0, 0};
        CHECK(near(bearingTo(me, 0, {0, 10, 0}), 0, 1e-4f));
        CHECK(near(bearingTo(me, 0, {10, 0, 0}), kPi / 2, 1e-4f));    // east is right
        CHECK(near(bearingTo(me, 0, {-10, 0, 0}), -kPi / 2, 1e-4f));  // west is left
        CHECK(near(std::fabs(bearingTo(me, 0, {0, -10, 0})), kPi, 1e-4f));
        CHECK(near(bearingTo(me, kPi / 2, {-10, 0, 0}), 0, 1e-4f));      // facing west
        CHECK(near(bearingTo(me, kPi / 2, {0, 10, 0}), kPi / 2, 1e-4f));  // north is then right
        CHECK(bearingTo(me, 1.f, me) == 0.f);
        CHECK(bearingTo(me, std::numeric_limits<float>::quiet_NaN(), {1, 1, 0}) == 0.f);
        CHECK(distanceText(0.f) == "0 m" && distanceText(45.4f) == "45 m" && distanceText(999.f) == "999 m");
        CHECK(distanceText(1234.f) == "1.2 km" && distanceText(1234.f, true) == "1,2 km");
        CHECK(distanceText(12345.f) == "12 km");
        CHECK(distanceText(-1.f) == "?" && distanceText(std::numeric_limits<float>::infinity()) == "?");

        // S10.8* screen-edge compass arrow math.
        CHECK(!computeEdgeArrow(true, 0.5f, 0.5f, 0.f).visible);
        CHECK(!computeEdgeArrow(false, 0.f, 0.f, std::numeric_limits<float>::quiet_NaN()).visible);
        const EdgeArrow right = computeEdgeArrow(false, -1.f, -1.f, kPi / 2.f, 0.05f);
        CHECK(right.visible && near(right.x, 0.95f, 0.01f) && near(right.y, 0.5f, 0.01f) &&
              near(right.angleRad, kPi / 2.f, 0.02f));
        const EdgeArrow left = computeEdgeArrow(false, -1.f, -1.f, -kPi / 2.f, 0.05f);
        CHECK(left.visible && near(left.x, 0.05f, 0.01f) && near(left.y, 0.5f, 0.01f) &&
              near(left.angleRad, -kPi / 2.f, 0.02f));
        const EdgeArrow behind = computeEdgeArrow(false, -1.f, -1.f, kPi, 0.05f);
        CHECK(behind.visible && near(behind.x, 0.5f, 0.01f) && near(behind.y, 0.95f, 0.01f));
        const EdgeArrow diag = computeEdgeArrow(false, -1.f, -1.f, kPi / 4.f, 0.05f);
        CHECK(diag.visible && near(diag.x, 0.95f, 0.01f) && near(diag.y, 0.05f, 0.01f));
    }

    // 9b. S10.4 Ping3D state machine: placement, double-tap Danger upgrade, rate limit, 6 s TTL across 32-bit wrap.
    {
        CommsChannel a, b;
        CommsEvent ev;
        const uint32_t t0 = 0xFFFFF000u;
        CHECK(a.placePing({100.f, 200.f, 15.f}, 0, PingKind::Location, t0, ev));
        CHECK(ev.kind == CommsKind::Ping3D && ev.pingKind == PingKind::Location && a.localPing().active);
        CHECK(b.accept(ev, "A", t0 + 20) && b.peerPing().active && b.peerPing().kind == PingKind::Location);
        CHECK(!b.accept(ev, "A", t0 + 30));  // replay blocked
        CHECK(b.stats().stale == 1);

        // Quick double-tap at same spot within 700 ms -> auto-upgrades to Danger!
        CHECK(a.placePing({101.f, 200.5f, 15.f}, 0, PingKind::Location, t0 + 300u, ev));
        CHECK(ev.pingKind == PingKind::Danger && (ev.flags & kPingFlagDanger) != 0);
        CHECK(b.accept(ev, "A", t0 + 320u) && b.peerPing().kind == PingKind::Danger);

        // Third burst ping succeeds; 4th immediately rate-limited.
        CHECK(a.placePing({300.f, 400.f, 20.f}, 19, PingKind::Entity, t0 + 400u, ev));
        CHECK(!a.placePing({300.f, 400.f, 20.f}, 19, PingKind::Entity, t0 + 450u, ev));
        CHECK(a.stats().pingLimitedOut == 1 && a.stats().pingSent == 3);

        // TTL expiry across 32-bit timer wrap (6000 ms).
        b.tickPings(t0 + 5000u);
        CHECK(b.peerPing().active);
        b.tickPings(t0 + 6400u);
        CHECK(!b.peerPing().active);
    }

    // 10. Over the reliable channel with 30 % loss, duplicates and reordering: every line once, in order.
    {
        Link host, guest;
        Wire w;
        w.loss = 0.3f;
        w.dup = 0.1f;
        w.reorder = 0.2f;
        w.delay = 25;
        host.start(Link::Role::Host, 0, who(111, 1), 0);
        guest.start(Link::Role::Guest, kHostAddr, who(222, 2), 0);
        uint32_t now = 0;
        for (; now < 10000 && (host.state() != Link::State::Connected || guest.state() != Link::State::Connected);
             now += 16)
            frame(host, guest, w, now);
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        CommsChannel tx, rx;
        WaypointSync wp, seen;
        wp.configure(WaypointMode::Marker, false);
        seen.configure(WaypointMode::Marker, true);
        int sent = 0, got = 0;
        bool order = true;
        const uint32_t started = now;
        for (; now < started + 120000 && got < 20; now += 16) {
            CommsEvent e;
            if (sent < 20 && tx.say("Zeile " + std::to_string(sent), "G", now, e) == ChatResult::Ok) {
                CHECK(guest.post(encodeEvent(e)));
                sent++;
                if (wp.onLocal({true, {static_cast<float>(sent) * 10.f, 0, 0}}, {}, now, e)) {
                    tx.stamp(e, now);
                    CHECK(guest.post(encodeEvent(e)));
                }
            }
            frame(host, guest, w, now);
            for (const auto& d : host.inbox()) {
                CommsEvent in;
                if (!d.event || !decodeEvent(d.data, in) || !rx.accept(in, "G", now)) continue;
                if (in.kind == CommsKind::Chat) order = order && in.text == "Zeile " + std::to_string(got), got++;
                else seen.onRemote(in, now);
            }
            host.inbox().clear();
        }
        for (const uint32_t end = now + 3000; now < end; now += 16) {
            frame(host, guest, w, now);
            for (const auto& d : host.inbox()) {
                CommsEvent in;
                if (d.event && decodeEvent(d.data, in) && rx.accept(in, "G", now)) seen.onRemote(in, now);
            }
            host.inbox().clear();
        }
        CHECK(sent == 20 && got == 20 && order);
        CHECK(seen.peerHasWaypoint() && near(seen.peerWaypoint().pos.x, 200, 0.01f));
        CHECK(rx.stats().stale == 0 && rx.stats().chatLimitedIn == 0);
    }
}
