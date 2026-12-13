// S13: Discord Rich Presence, IPC framing, safe JSON parser, live activity priority ladder,
// Ask-to-Join request queue, S1.10 LZ-... secret validation, and cold-start pending-discord-join codec.
#include "luzlink/discord.h"
#include "luzlink/invite.h"

static std::string makeTestDiscordInvite() {
    Invite inv;
    for (size_t i = 0; i < inv.fp.size(); ++i) inv.fp[i] = static_cast<uint8_t>(0x30u + i);
    inv.port = 27337;
    CodeAddr a;
    a.kind = PathKind::Lan;
    a.ip = 0xC0A8010Au;  // 192.168.1.10
    a.port = 27337;
    inv.addrs.push_back(a);
    return encodeInvite(inv);
}

static void testDiscord() {
    const std::string validInvite = makeTestDiscordInvite();
    CHECK(!validInvite.empty() && looksLikeInvite(validInvite));

    // 1. IPC framing encode/decode, truncation, invalid opcode & oversize bounds.
    {
        const std::string payload = R"({"v":1,"client_id":"1359482071638294528"})";
        const auto frame = encodeDiscordIpcFrame(DiscordOp::Handshake, payload);
        CHECK(frame.size() == 8 + payload.size());

        DiscordOp op = DiscordOp::Close;
        std::string json;
        size_t consumed = 0;
        CHECK(decodeDiscordIpcFrame(frame.data(), frame.size(), op, json, consumed));
        CHECK(op == DiscordOp::Handshake && json == payload && consumed == frame.size());

        // Every truncated prefix fails cleanly.
        bool allTruncFail = true;
        for (size_t n = 0; n < frame.size(); ++n) {
            DiscordOp dop = DiscordOp::Frame;
            std::string dj;
            size_t dc = 0;
            if (decodeDiscordIpcFrame(frame.data(), n, dop, dj, dc)) allTruncFail = false;
        }
        CHECK(allTruncFail);

        // Invalid opcode (5) rejected.
        auto badOp = frame;
        badOp[0] = 5;
        CHECK(!decodeDiscordIpcFrame(badOp.data(), badOp.size(), op, json, consumed));

        // Oversize payload (> 64 KiB) refused on encode and decode.
        const std::string huge(kDiscordMaxFrameBytes + 1, 'x');
        CHECK(encodeDiscordIpcFrame(DiscordOp::Frame, huge).empty());
        uint8_t hugeHdr[8] = {1, 0, 0, 0, 0x01, 0x00, 0x01, 0x00};  // 65537 bytes
        uint32_t outLen = 0;
        CHECK(!peekDiscordIpcHeader(hugeHdr, 8, op, outLen));
    }

    // 2. JSON escaping, ID/secret validation & URI extraction.
    {
        const std::string esc = jsonEscape("Hi \"Jason\" \\\n\t\x01 \xC3\xA4");
        CHECK(esc == "Hi \\\"Jason\\\" \\\\\\n\\t\\u0001 \xC3\xA4");

        CHECK(isValidDiscordAppId("1359482071638294528"));
        CHECK(!isValidDiscordAppId("12345"));
        CHECK(!isValidDiscordAppId("135948207163829452a"));
        CHECK(!isValidDiscordAppId("1359482071638294528\""));
        CHECK(isValidDiscordUserId("987654321098765432"));
        CHECK(!isValidDiscordUserId("abc"));

        std::string clean;
        CHECK(validateDiscordJoinSecret(validInvite, clean) && clean == validInvite);
        CHECK(!validateDiscordJoinSecret("LZ-INVALID-CRC-00000", clean));
        CHECK(!validateDiscordJoinSecret(validInvite + "; calc.exe", clean));
        CHECK(!validateDiscordJoinSecret("", clean));
        CHECK(!validateDiscordJoinSecret(std::string(300, 'A'), clean));

        CHECK(extractSecretFromDiscordUri("discord-1359482071638294528://join?secret=" + validInvite, clean));
        CHECK(clean == validInvite);
        CHECK(!extractSecretFromDiscordUri("discord-1359482071638294528://join?secret=bad", clean));
    }

    // 3. Safe JSON parser (READY, ACTIVITY_JOIN, ACTIVITY_JOIN_REQUEST, ERROR, escapes & fuzzing).
    {
        DiscordInbound in;
        CHECK(parseDiscordMessage(
            R"({"cmd":"DISPATCH","evt":"READY","data":{"v":1,"user":{"id":"123456789012345678","username":"lucia_vc","global_name":"Lucia \u00DC"}}})",
            in));
        CHECK(in.kind == DiscordEventKind::Ready && in.userId == "123456789012345678" && in.username == "lucia_vc" &&
              in.globalName == "Lucia \xC3\x9C");

        CHECK(parseDiscordMessage(
            "{\"cmd\":\"DISPATCH\",\"evt\":\"ACTIVITY_JOIN\",\"data\":{\"secret\":\"" + validInvite + "\"}}", in));
        CHECK(in.kind == DiscordEventKind::ActivityJoin && in.secretValid && in.validInvite == validInvite);

        CHECK(parseDiscordMessage(
            R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","data":{"secret":"NOT-A-VALID-SECRET"}})", in));
        CHECK(in.kind == DiscordEventKind::ActivityJoin && !in.secretValid);

        CHECK(parseDiscordMessage(
            R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN_REQUEST","data":{"user":{"id":"222333444555666777","username":"jason_d","global_name":"Jason D.","avatar":"abc123"}}})",
            in));
        CHECK(in.kind == DiscordEventKind::ActivityJoinRequest && in.userId == "222333444555666777" &&
              in.globalName == "Jason D.");

        CHECK(parseDiscordMessage(R"({"cmd":"SET_ACTIVITY","evt":"ERROR","data":{"code":4000,"message":"rate limit"}})", in));
        CHECK(in.kind == DiscordEventKind::Error && in.errorCode == 4000 && in.errorMessage == "rate limit");

        // Deeply nested hostile JSON (> 16 levels) rejected cleanly.
        std::string deep;
        for (int i = 0; i < 32; ++i) deep += "{\"a\":";
        deep += "1";
        for (int i = 0; i < 32; ++i) deep += "}";
        CHECK(!parseDiscordMessage(deep, in));

        // Trailing garbage rejected cleanly.
        CHECK(!parseDiscordMessage(R"({"cmd":"DISPATCH"} trailing)", in));

        // Deterministic fuzzing of random bytes never crashes.
        std::mt19937 rng(0x513D15C0u);
        for (size_t len = 0; len <= 96; ++len) {
            std::string junk(len, '\0');
            for (size_t i = 0; i < len; ++i) junk[i] = static_cast<char>(rng() & 0xFFu);
            DiscordInbound dummy;
            (void)parseDiscordMessage(junk, dummy);
        }
        CHECK(true);
    }

    // 4. S13.2 + S13.3 + S13.4 presence derivation, priority ladder & privacy toggles.
    {
        DiscordConfig cfg;
        cfg.enabled = true;
        cfg.allowJoin = true;
        cfg.showCharacter = true;
        cfg.showActivity = true;
        cfg.showPartner = false;
        cfg.statusDisplay = 1;
        cfg.german = true;

        // Solo idle.
        DiscordSnapshot snap;
        snap.myRole = 2;  // Jason
        snap.startUnixSec = 1797142677;
        auto p = deriveDiscordPresence(snap, cfg);
        CHECK(!p.clear && !p.hasParty && p.joinSecret.empty() && p.statusDisplayType == 1);
        CHECK(p.smallImage == "char_jason" && p.smallText.find("Jason Duval") != std::string::npos);

        // Host waiting with valid LZ-... invite code -> party [1,2], privacy=0, joinSecret set, no buttons!
        snap.inSession = true;
        snap.waiting = true;
        snap.inviteCode = validInvite;
        snap.sessionSalt = "host-session-key-1";
        p = deriveDiscordPresence(snap, cfg);
        CHECK(p.hasParty && p.partySize == 1 && p.partyMax == 2 && p.partyPrivacy == 0);
        CHECK(p.joinSecret == validInvite && p.buttonLabel.empty());
        CHECK(p.partyId.rfind("lzp_", 0) == 0 && p.partyId.find("host-session") == std::string::npos);
        const std::string actJson = buildSetActivityJson(4242, p, "n1");
        CHECK(actJson.find("\"privacy\":0") != std::string::npos);
        CHECK(actJson.find("\"secrets\":{\"join\":\"" + validInvite + "\"}") != std::string::npos);
        CHECK(actJson.find("\"buttons\"") == std::string::npos);
        CHECK(actJson.find("\"status_display_type\":1") != std::string::npos);

        // allow_join=0 omits secrets and enables optional button instead (never both!).
        DiscordConfig noJoinCfg = cfg;
        noJoinCfg.allowJoin = false;
        auto pNoJoin = deriveDiscordPresence(snap, noJoinCfg);
        CHECK(pNoJoin.joinSecret.empty() && !pNoJoin.buttonLabel.empty());
        const std::string noJoinJson = buildSetActivityJson(4242, pNoJoin, "n2");
        CHECK(noJoinJson.find("\"secrets\"") == std::string::npos);
        CHECK(noJoinJson.find("\"buttons\"") != std::string::npos);

        // Connected: party [2,2], joinSecret omitted even when allowJoin=1!
        snap.connected = true;
        snap.waiting = false;
        snap.myRole = 1;  // Lucia
        snap.peerRole = 2;
        snap.peerName = "BuddyName";
        p = deriveDiscordPresence(snap, cfg);
        CHECK(p.hasParty && p.partySize == 2 && p.partyMax == 2 && p.joinSecret.empty());
        CHECK(p.smallImage == "char_lucia" && p.smallText.find("Lucia Caminos") != std::string::npos);
        // showPartner=false hides BuddyName and falls back to role name ("Jason").
        CHECK(p.details.find("Jason") != std::string::npos && p.details.find("BuddyName") == std::string::npos);

        // showPartner=true shows BuddyName.
        DiscordConfig partnerCfg = cfg;
        partnerCfg.showPartner = true;
        CHECK(deriveDiscordPresence(snap, partnerCfg).details.find("BuddyName") != std::string::npos);

        // Priority ladder checks: Freeroam < Far < Workshop < SameVehicle < Wanted < Robbery < Mission < Cutscene < Downed.
        snap.partnerFar = true;
        snap.peerPaused = true;
        p = deriveDiscordPresence(snap, cfg);
        CHECK(p.details.find("Getrennt") != std::string::npos && p.state.find("Pausiert") != std::string::npos);

        snap.inWorkshop = true;
        CHECK(deriveDiscordPresence(snap, cfg).details.find("Werkstatt") != std::string::npos);

        snap.sameVehicle = true;
        CHECK(deriveDiscordPresence(snap, cfg).details.find("selben Fahrzeug") != std::string::npos);

        snap.driveBy = true;
        CHECK(deriveDiscordPresence(snap, cfg).details.find("Drive-by") != std::string::npos);

        snap.vehKind = DiscordVehKind::Heli;
        CHECK(deriveDiscordPresence(snap, cfg).details.find("Helikopter") != std::string::npos);

        snap.wantedStars = 3;
        p = deriveDiscordPresence(snap, cfg);
        CHECK(p.largeImage == "gtavi_chase" && p.details.find("Flucht") != std::string::npos &&
              p.details.find("\xE2\x98\x85\xE2\x98\x85\xE2\x98\x85\xE2\x98\x86\xE2\x98\x86\xE2\x98\x86") != std::string::npos);

        snap.inRobbery = true;
        p = deriveDiscordPresence(snap, cfg);
        CHECK(p.largeImage == "gtavi_heist" && p.details.find("Laden") != std::string::npos);

        snap.inMission = true;
        p = deriveDiscordPresence(snap, cfg);
        CHECK(p.largeImage == "gtavi_story" && p.details.find("Story-Mission") != std::string::npos);

        snap.inCutscene = true;
        CHECK(deriveDiscordPresence(snap, cfg).details.find("Zwischensequenz") != std::string::npos);

        snap.localDowned = true;
        CHECK(deriveDiscordPresence(snap, cfg).details.find("Am Boden") != std::string::npos);

        // Privacy toggles: showActivity=false hides details, showCharacter=false hides small badge.
        DiscordConfig privCfg = cfg;
        privCfg.showActivity = false;
        privCfg.showCharacter = false;
        p = deriveDiscordPresence(snap, privCfg);
        CHECK(p.details.find("Am Boden") == std::string::npos && p.smallImage.empty());

        // Disabled -> clear activity.
        privCfg.enabled = false;
        p = deriveDiscordPresence(snap, privCfg);
        CHECK(p.clear && buildSetActivityJson(4242, p, "n3").find("\"activity\":null") != std::string::npos);
    }

    // 5. DiscordController state machine: handshake, subscribe, 5 s rate limit, Ask-to-Join queue, ACTIVITY_JOIN, wrap.
    {
        DiscordController ctrl;
        DiscordConfig cfg;
        cfg.enabled = true;
        cfg.allowJoin = true;
        ctrl.configure(cfg);

        const uint32_t t0 = 0xFFFFF000u;  // Near uint32_t wrap!
        ctrl.onPipeConnected(0, t0);
        auto out = ctrl.takeOutbound();
        CHECK(out.size() == 1 && out[0].op == DiscordOp::Handshake);
        CHECK(out[0].json.find(kDefaultDiscordAppId) != std::string::npos);

        // READY triggers SUBSCRIBE for ACTIVITY_JOIN and ACTIVITY_JOIN_REQUEST.
        ctrl.onInboundFrame(
            DiscordOp::Frame,
            R"({"cmd":"DISPATCH","evt":"READY","data":{"v":1,"user":{"id":"111222333444555666","username":"host_u","global_name":"HostUser"}}})",
            t0 + 50u);
        out = ctrl.takeOutbound();
        CHECK(ctrl.isReady() && ctrl.stats().discordUser == "HostUser" && out.size() == 2);
        CHECK(out[0].json.find("ACTIVITY_JOIN\"") != std::string::npos);
        CHECK(out[1].json.find("ACTIVITY_JOIN_REQUEST\"") != std::string::npos);

        // First tick sends immediately; changes within 5 s are rate-limited; sends after >= 5 s across wrap!
        DiscordSnapshot snap;
        snap.inSession = true;
        snap.waiting = true;
        snap.inviteCode = validInvite;
        ctrl.tick(snap, 1000, t0 + 100u);
        out = ctrl.takeOutbound();
        CHECK(out.size() == 1 && ctrl.stats().activitiesSent == 1 && ctrl.stats().inviteReady);

        // Same state after 10 s -> deduped, 0 frames sent.
        ctrl.tick(snap, 1000, t0 + 10100u);
        CHECK(ctrl.takeOutbound().empty());

        // Change state at +1000 ms after last send -> held by 5 s rate limit.
        snap.connected = true;
        snap.waiting = false;
        ctrl.tick(snap, 1000, t0 + 4000u);  // Only 3900 ms since t0+100u
        CHECK(ctrl.takeOutbound().empty());

        // Cross uint32_t wrap: elapsed = 5100 ms -> sends!
        ctrl.tick(snap, 1000, t0 + 5200u);
        out = ctrl.takeOutbound();
        CHECK(out.size() == 1 && ctrl.stats().activitiesSent == 2 && !ctrl.stats().inviteReady);

        // Ask-to-Join request queue -> Accept & Decline & 60 s expiry across wrap.
        ctrl.onInboundFrame(
            DiscordOp::Frame,
            R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN_REQUEST","data":{"user":{"id":"555666777888999000","username":"friend1","global_name":"Friend One"}}})",
            t0 + 6000u);
        ctrl.onInboundFrame(
            DiscordOp::Frame,
            R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN_REQUEST","data":{"user":{"id":"555666777888999001","username":"friend2","global_name":"Friend Two"}}})",
            t0 + 6100u);
        CHECK(ctrl.pendingRequests().size() == 2 && ctrl.stats().joinRequestsIn == 2);
        CHECK(ctrl.respondJoinRequest("555666777888999000", true));
        out = ctrl.takeOutbound();
        CHECK(out.size() == 1 && out[0].json.find("SEND_ACTIVITY_JOIN_INVITE") != std::string::npos &&
              out[0].json.find("555666777888999000") != std::string::npos);

        // Second request expires after 60 s and auto-sends CLOSE_ACTIVITY_REQUEST.
        ctrl.tick(snap, 1000, t0 + 66200u);
        out = ctrl.takeOutbound();
        CHECK(ctrl.pendingRequests().empty() && ctrl.stats().joinDeclined == 1);
        CHECK(out.size() == 1 && out[0].json.find("CLOSE_ACTIVITY_REQUEST") != std::string::npos &&
              out[0].json.find("555666777888999001") != std::string::npos);

        // ACTIVITY_JOIN: invalid secret rejected, valid LZ-... queued!
        ctrl.onInboundFrame(
            DiscordOp::Frame,
            R"({"cmd":"DISPATCH","evt":"ACTIVITY_JOIN","data":{"secret":"JUNK-NOT-INVITE"}})",
            t0 + 67000u);
        CHECK(ctrl.stats().invalidSecrets == 1 && ctrl.takeAutoJoins().empty());

        ctrl.onInboundFrame(
            DiscordOp::Frame,
            "{\"cmd\":\"DISPATCH\",\"evt\":\"ACTIVITY_JOIN\",\"data\":{\"secret\":\"" + validInvite + "\"}}",
            t0 + 67100u);
        const auto joins = ctrl.takeAutoJoins();
        CHECK(joins.size() == 1 && joins[0] == validInvite && ctrl.stats().joinsReceived == 1);

        // Ping -> Pong.
        ctrl.onInboundFrame(DiscordOp::Ping, "{}", t0 + 67200u);
        out = ctrl.takeOutbound();
        CHECK(out.size() == 1 && out[0].op == DiscordOp::Pong);

        // OV-23: 15 s idle keepalive emits DiscordOp::Ping (and Pong is accepted cleanly with 0 errors).
        ctrl.tick(snap, 1000, t0 + 67200u + 14999u);
        CHECK(ctrl.takeOutbound().empty());
        ctrl.tick(snap, 1000, t0 + 67200u + 15000u);
        out = ctrl.takeOutbound();
        CHECK(out.size() == 1 && out[0].op == DiscordOp::Ping && ctrl.stats().pingsSent == 1);
        const uint32_t errBefore = ctrl.stats().errorsIn;
        ctrl.onInboundFrame(DiscordOp::Pong, out[0].json, t0 + 67200u + 15050u);
        CHECK(ctrl.stats().errorsIn == errBefore);

        // Disconnect & 15 s reconnect backoff across wrap.
        ctrl.onPipeDisconnected(0xFFFFFF00u);
        CHECK(!ctrl.isConnected() && !ctrl.shouldReconnect(0xFFFFFF00u + 14999u));
        CHECK(ctrl.shouldReconnect(0xFFFFFF00u + 15000u));
    }

    // 6. Cold-start pending-discord-join.txt codec (3-minute TTL).
    {
        const int64_t nowSec = 1797142677;
        const std::string blob = serializePendingDiscordJoin(validInvite, nowSec);
        CHECK(!blob.empty());

        std::string parsed;
        CHECK(parsePendingDiscordJoin(blob, nowSec + 180, parsed) && parsed == validInvite);
        CHECK(!parsePendingDiscordJoin(blob, nowSec + 181, parsed));  // Expired after 180 s
        CHECK(!parsePendingDiscordJoin(blob, nowSec - 61, parsed));   // Implausible future skew
        CHECK(!parsePendingDiscordJoin("code=INVALID\nts=1797142677\n", nowSec, parsed));
        CHECK(serializePendingDiscordJoin("NOT-A-CODE", nowSec).empty());
    }
}
