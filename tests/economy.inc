// Included from tests/coretest.cpp: offline unit tests for S7.1 (cash & guest co-op profile),
// S7.6 (shared safehouses, garages & properties) and S7.7 (inventory items & partner sharing).
#include "luzlink/economy.h"

static void testEconomy() {
    using namespace luzlink;

    // 1. Wire round-trip for all 10 EconomyOp variants on Ev::Economy = 24.
    {
        std::vector<EconomyEvent> samples;
        {
            EconomyEvent e{};
            e.op = EconomyOp::CashTransfer;
            e.txId = 0x80000001u;
            e.amount = 1500;
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::CashGrant;
            e.txId = 0x80000002u;
            e.amount = 4250;
            e.grantSource = CashGrantSource::RobberySplit;
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::CashAck;
            e.txId = 0x80000001u;
            e.accepted = true;
            e.denyReason = EconomyDenyReason::None;
            e.balance = 4000;
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::ProfileDigest;
            e.balance = 123456;
            e.propertyCount = 3;
            e.garageCount = 2;
            e.inventoryCount = 11;
            e.profileVersion = 1;
            e.profileDigest = 0xCAFEBABE12345678ull;
            e.roleTag = "lucia";
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::PropertySync;
            PropertyRecord pr{};
            pr.propertyId = EconomySync::makePropertyId(42, {120.5f, -340.25f, 18.0f});
            pr.kind = PropertyKind::Safehouse;
            pr.interiorId = 42;
            pr.roomKey = 0x11223344u;
            pr.entrancePos = {120.5f, -340.25f, 18.0f};
            pr.access = PropertyAccess::InviteOnly;
            pr.owner = PropertyOwnerRole::Host;
            pr.flags = kPropFlagHasGarage | kPropFlagUnlocked;
            pr.name = "Vice Beach Safehouse";
            e.properties.push_back(pr);
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::PropertyAccessUpdate;
            e.propertyId = 777;
            e.access = PropertyAccess::Private;
            e.applyToAllProperties = false;
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::PropertyInvite;
            e.inviteId = 9;
            e.propertyId = 777;
            e.propertyKind = PropertyKind::Garage;
            e.interiorId = 99;
            e.roomKey = 0xABCD1234u;
            e.entrancePos = {-55.25f, 812.5f, 9.75f};
            e.propertyName = "Ocean Garage";
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::PropertyInviteReply;
            e.inviteId = 9;
            e.propertyId = 777;
            e.accepted = true;
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::ItemTransfer;
            e.txId = 0x00000015u;
            e.itemHash = defaultItemHash(ItemKind::Medkit);
            e.itemKind = ItemKind::Medkit;
            e.quantity = 2;
            e.transferMode = ItemTransferMode::GiveDirect;
            e.dropPos = {10.0f, 20.0f, 3.5f};
            samples.push_back(e);
        }
        {
            EconomyEvent e{};
            e.op = EconomyOp::ItemAck;
            e.txId = 0x00000015u;
            e.accepted = false;
            e.denyReason = EconomyDenyReason::InventoryFull;
            e.quantity = 0;
            samples.push_back(e);
        }

        for (size_t i = 0; i < samples.size(); ++i) {
            const auto bytes = encodeEvent(samples[i]);
            CHECK(eventKind(bytes) == static_cast<uint8_t>(Ev::Economy));
            EconomyEvent dec{};
            CHECK(decodeEvent(bytes, dec));
            CHECK(dec.op == samples[i].op);
            // Truncation check at every shorter length.
            for (size_t cut = 0; cut < bytes.size(); ++cut) {
                std::vector<uint8_t> trunc(bytes.begin(), bytes.begin() + cut);
                EconomyEvent bad{};
                CHECK(!decodeEvent(trunc, bad));
            }
            // Trailing byte rejected.
            auto extra = bytes;
            extra.push_back(0xAA);
            EconomyEvent badExtra{};
            CHECK(!decodeEvent(extra, badExtra));
        }

        // 256x pseudo-random junk fuzzing.
        uint32_t rng = 0x5717677u;
        for (int i = 0; i < 256; ++i) {
            rng = rng * 1664525u + 1013904223u;
            const size_t len = (rng % 48) + 2;
            std::vector<uint8_t> junk(len);
            junk[0] = static_cast<uint8_t>(Msg::Event);
            junk[1] = static_cast<uint8_t>(Ev::Economy);
            for (size_t b = 2; b < len; ++b) {
                rng = rng * 1664525u + 1013904223u;
                junk[b] = static_cast<uint8_t>(rng >> 24);
            }
            EconomyEvent out{};
            (void)decodeEvent(junk, out);  // must never crash
        }
        // Invalid op & zero amount rejected.
        EconomyEvent zeroAmt{};
        zeroAmt.op = EconomyOp::CashTransfer;
        zeroAmt.txId = 1;
        zeroAmt.amount = 0;
        EconomyEvent decZero{};
        CHECK(!decodeEvent(encodeEvent(zeroAmt), decZero));
    }

    // 2. CoopProfile JSON round-trip & corruption resilience.
    {
        CoopProfile p = CoopProfile::makeStarter("jason", 3500);
        p.savedAtUnix = 1794606036ull;
        p.outfitHash = 0xAABBCCDDu;
        p.weapons.push_back({0x1B06D571u, 120});
        p.garageVehicles.push_back({0, 0x1122334455667788ull, "LUZ001", 12, 34, 55, "Infernus"});
        PropertyRecord pr{};
        pr.propertyId = 55;
        pr.kind = PropertyKind::Garage;
        pr.interiorId = 101;
        pr.roomKey = 0xDEADBEEFu;
        pr.entrancePos = {50.0f, -12.5f, 4.25f};
        pr.access = PropertyAccess::Everyone;
        pr.owner = PropertyOwnerRole::Guest;
        pr.flags = kPropFlagHasGarage | kPropFlagUnlocked;
        pr.name = "Keys Garage";
        p.properties.push_back(pr);

        const std::string json = serializeCoopProfileJson(p);
        CoopProfile parsed{};
        CHECK(parseCoopProfileJson(json, parsed));
        CHECK(parsed.version == 1);
        CHECK(parsed.role == "jason");
        CHECK(parsed.walletCash == 3500);
        CHECK(parsed.outfitHash == 0xAABBCCDDu);
        CHECK(parsed.weapons.size() == 1 && parsed.weapons[0].ammo == 120);
        CHECK(parsed.garageVehicles.size() == 1 && parsed.garageVehicles[0].plate == "LUZ001");
        CHECK(parsed.properties.size() == 1 && parsed.properties[0].name == "Keys Garage");
        CHECK(parsed.inventory.size() == 3);
        CHECK(parsed.digestHash() == p.digestHash());

        // Malformed/corrupt JSON must fail cleanly.
        CoopProfile bad{};
        CHECK(!parseCoopProfileJson("", bad));
        CHECK(!parseCoopProfileJson("{broken", bad));
        CHECK(!parseCoopProfileJson("{\"version\": 1, \"wallet_cash\": -50}", bad));
        CHECK(!parseCoopProfileJson("{\"role\": \"guest\"}", bad));  // missing version
    }

    // 3. S7.1 Cash transfer conservation, dedup, rate limit, deny rollback & timeout rollback.
    {
        EconomySync host(true), guest(false);
        host.reset(true, 1000);
        guest.reset(false, 1000);
        host.setLocalCash(10000);
        guest.loadProfile(CoopProfile::makeStarter("guest", 2500));

        EconomyDenyReason deny = EconomyDenyReason::None;
        CHECK(host.sendCashTransfer(1500, 1000, &deny));
        CHECK(host.localCash() == 8500);
        auto out = host.drainOutgoing();
        CHECK(out.size() == 1 && out[0].op == EconomyOp::CashTransfer);
        auto hostDeltas = host.drainCashDeltas();
        CHECK(hostDeltas.size() == 1 && hostDeltas[0].delta == -1500);

        // Deliver to guest -> guest credits +1500 and emits CashAck.
        CHECK(guest.onEvent(out[0], 1050));
        CHECK(guest.localCash() == 4000);
        auto guestDeltas = guest.drainCashDeltas();
        CHECK(guestDeltas.size() == 1 && guestDeltas[0].delta == 1500);

        // Replay same txId -> deduped! Guest cash stays 4000.
        CHECK(!guest.onEvent(out[0], 1060));
        CHECK(guest.localCash() == 4000);
        CHECK(guest.stats().dupesBlocked == 1);

        // Deliver first CashAck back to host -> host learns peerCash == 4000.
        auto guestOut = guest.drainOutgoing();
        CHECK(!guestOut.empty() && guestOut[0].op == EconomyOp::CashAck && guestOut[0].accepted);
        CHECK(host.onEvent(guestOut[0], 1100));
        CHECK(host.peerCash() == 4000);
        CHECK(host.localCash() + guest.localCash() == 12500);  // strict conservation

        // Deny rollback when receiver disables cashTransfers.
        EconomyConfig gcfg = guest.config();
        gcfg.cashTransfers = false;
        guest.configure(gcfg);
        CHECK(host.sendCashTransfer(500, 1200, &deny));
        CHECK(host.localCash() == 8000);
        auto out2 = host.drainOutgoing();
        (void)host.drainCashDeltas();
        CHECK(!guest.onEvent(out2[0], 1250));
        auto nack = guest.drainOutgoing();
        CHECK(nack.size() == 1 && !nack[0].accepted && nack[0].denyReason == EconomyDenyReason::Disabled);
        CHECK(host.onEvent(nack[0], 1300));
        CHECK(host.localCash() == 8500);  // rolled back!
        CHECK(host.stats().rollbacks == 1);
        gcfg.cashTransfers = true;
        guest.configure(gcfg);

        // Timeout rollback after 8000 ms (wraparound-safe!).
        const uint32_t tWrap = 0xFFFFF000u;
        CHECK(host.sendCashTransfer(200, tWrap, &deny));
        CHECK(host.localCash() == 8300);
        (void)host.drainOutgoing();
        host.tick(tWrap + 8500u);  // wraps past 0xFFFFFFFF!
        CHECK(host.localCash() == 8500);
        CHECK(host.stats().rollbacks == 2);

        // Sliding-window rate limit (kMaxTransfersPerWindow = 6 in 10 s).
        uint32_t tRate = 50000;
        int okCount = 0;
        for (int i = 0; i < 8; ++i) {
            if (host.sendCashGrant(100, CashGrantSource::Pickup, tRate + i * 100, &deny)) okCount++;
        }
        CHECK(okCount == static_cast<int>(EconomySync::kMaxTransfersPerWindow));
        CHECK(deny == EconomyDenyReason::RateLimited);
    }

    // 4. S7.6 Properties, access control, invites & 4 garage slots.
    {
        EconomySync host(true), guest(false);
        host.reset(true, 2000);
        guest.reset(false, 2000);

        PropertyRecord home{};
        home.propertyId = EconomySync::makePropertyId(12, {200.f, 300.f, 15.f});
        home.kind = PropertyKind::Safehouse;
        home.interiorId = 12;
        home.roomKey = 0x12345u;
        home.entrancePos = {200.f, 300.f, 15.f};
        home.access = PropertyAccess::InviteOnly;
        home.owner = PropertyOwnerRole::Host;
        home.flags = kPropFlagHasGarage | kPropFlagUnlocked;
        home.name = "Starfish House";
        CHECK(host.registerProperty(home, 2000));
        CHECK(!host.canPartnerEnter(home.propertyId));  // InviteOnly without active invite

        auto syncEv = host.drainOutgoing();
        CHECK(syncEv.size() == 1 && syncEv[0].op == EconomyOp::PropertySync);
        CHECK(guest.onEvent(syncEv[0], 2050));
        CHECK(guest.properties().size() == 1 && guest.properties()[0].name == "Starfish House");

        // Send property invite -> guest accepts.
        EconomyDenyReason deny = EconomyDenyReason::None;
        CHECK(host.sendPropertyInvite(home.propertyId, 2100, &deny));
        CHECK(host.canPartnerEnter(home.propertyId));  // active invite grants entry
        auto invEv = host.drainOutgoing();
        CHECK(invEv.size() == 1 && invEv[0].op == EconomyOp::PropertyInvite);
        CHECK(guest.onEvent(invEv[0], 2150));
        CHECK(guest.pendingInvite().active && !guest.pendingInvite().outgoing);
        PropertyRecord acceptedProp{};
        CHECK(guest.replyPropertyInvite(true, 2200, &acceptedProp));
        CHECK(acceptedProp.propertyId == home.propertyId);
        auto replyEv = guest.drainOutgoing();
        CHECK(host.onEvent(replyEv[0], 2250));
        CHECK(host.stats().invitesAccepted == 1);

        // Private blocks invites.
        CHECK(host.setPropertyAccess(home.propertyId, PropertyAccess::Private, false, 2300));
        CHECK(!host.sendPropertyInvite(home.propertyId, 2350, &deny));
        CHECK(deny == EconomyDenyReason::AccessDenied);

        // 4 garage slots cap.
        for (uint8_t s = 0; s < kMaxGarageSlots; ++s) {
            CHECK(guest.setGarageVehicle({s, 0x1000ull + s, "CAR0", s, s, home.propertyId, "Slot"}));
        }
        CHECK(guest.garageVehicles().size() == kMaxGarageSlots);
        CHECK(!guest.setGarageVehicle({4, 0x9999ull, "BAD", 0, 0, home.propertyId, "Overflow"}));
        CHECK(guest.removeGarageVehicle(2));
        CHECK(guest.garageVehicles().size() == 3);
    }

    // 5. S7.7 Inventory transfer, conservation, consume, full rollback & dedup.
    {
        EconomySync host(true), guest(false);
        host.reset(true, 3000);
        guest.reset(false, 3000);
        CHECK(host.addLocalItem(ItemKind::Medkit, 0, 4));
        CHECK(host.itemCount(ItemKind::Medkit) == 4);
        CHECK(host.consumeLocalItem(ItemKind::Medkit, 0, 1));
        CHECK(host.itemCount(ItemKind::Medkit) == 3);

        EconomyDenyReason deny = EconomyDenyReason::None;
        CHECK(host.sendItemTransfer(ItemKind::Medkit, 0, 2, ItemTransferMode::GiveDirect, {1.f, 2.f, 3.f}, 3100, &deny));
        CHECK(host.itemCount(ItemKind::Medkit) == 1);
        auto tx = host.drainOutgoing();
        CHECK(tx.size() == 1 && tx[0].op == EconomyOp::ItemTransfer);

        CHECK(guest.onEvent(tx[0], 3150));
        CHECK(guest.itemCount(ItemKind::Medkit) == 2);
        // Replay blocked!
        CHECK(!guest.onEvent(tx[0], 3160));
        CHECK(guest.itemCount(ItemKind::Medkit) == 2);

        auto ack = guest.drainOutgoing();
        CHECK(host.onEvent(ack[0], 3200));
        CHECK(host.itemCount(ItemKind::Medkit) + guest.itemCount(ItemKind::Medkit) == 3);

        // Full receiver stack triggers rollback on sender!
        CHECK(guest.addLocalItem(ItemKind::Medkit, 0, 8));  // now 10 == maxStack
        CHECK(host.sendItemTransfer(ItemKind::Medkit, 0, 1, ItemTransferMode::GiveDirect, {1.f, 2.f, 3.f}, 3300, &deny));
        CHECK(host.itemCount(ItemKind::Medkit) == 0);
        auto txFull = host.drainOutgoing();
        CHECK(!guest.onEvent(txFull[0], 3350));
        auto nack = guest.drainOutgoing();
        CHECK(nack.size() == 1 && !nack[0].accepted && nack[0].denyReason == EconomyDenyReason::InventoryFull);
        CHECK(host.onEvent(nack[0], 3400));
        CHECK(host.itemCount(ItemKind::Medkit) == 1);  // rolled back!
    }

    // 6. SimNet 30% loss end-to-end delivery of Ev::Economy + TrafficLog CSV alignment.
    {
        Link hostLink, guestLink;
        TrafficLog hostLog, guestLog;
        hostLog.reset(0);
        guestLog.reset(0);
        hostLink.setTrafficLog(&hostLog);
        guestLink.setTrafficLog(&guestLog);
        const Addr hAddr = makeAddr(0x7F000001u, 27333);
        const Addr gAddr = makeAddr(0x7F000001u, 27334);
        hostLink.start(Link::Role::Host, 0, who(311, 1), 0);
        guestLink.start(Link::Role::Guest, hAddr, who(322, 2), 0);
        const NetProfile loss30{"loss30", 25, 10, 0.30f, 0.f};
        SimNet g2h(loss30, 0x7177u), h2g(loss30, 0x7178u);

        EconomySync host(true), guest(false);
        host.reset(true, 0);
        guest.reset(false, 0);
        host.setLocalCash(5000);
        guest.loadProfile(CoopProfile::makeStarter("guest", 1000));
        CHECK(host.addLocalItem(ItemKind::Snack, 0, 5));

        auto pump = [&](uint32_t t) {
            hostLink.tick(t);
            guestLink.tick(t);
            hostLink.flush(t);
            guestLink.flush(t);
            for (auto& o : guestLink.outbox()) g2h.send(t, o.data);
            guestLink.outbox().clear();
            for (auto& o : hostLink.outbox()) h2g.send(t, o.data);
            hostLink.outbox().clear();
            std::vector<uint8_t> pkt;
            while (g2h.receive(t, pkt)) hostLink.onPacket(gAddr, pkt.data(), pkt.size(), t);
            while (h2g.receive(t, pkt)) guestLink.onPacket(hAddr, pkt.data(), pkt.size(), t);
        };

        uint32_t now = 0;
        for (int i = 0; i < 120 && (hostLink.state() != Link::State::Connected || guestLink.state() != Link::State::Connected); ++i)
            pump(now += 30);
        CHECK(hostLink.state() == Link::State::Connected && guestLink.state() == Link::State::Connected);

        CHECK(host.sendCashTransfer(1000, now));
        CHECK(host.sendItemTransfer(ItemKind::Snack, 0, 2, ItemTransferMode::GiveDirect, {0, 0, 0}, now));
        for (auto& ev : host.drainOutgoing()) hostLink.post(encodeEvent(ev));

        for (int i = 0; i < 200; ++i) {
            pump(now += 30);
            for (const auto& d : guestLink.inbox()) {
                EconomyEvent e{};
                if (d.event && decodeEvent(d.data, e)) guest.onEvent(e, now);
            }
            guestLink.inbox().clear();
            for (auto& ev : guest.drainOutgoing()) guestLink.post(encodeEvent(ev));

            for (const auto& d : hostLink.inbox()) {
                EconomyEvent e{};
                if (d.event && decodeEvent(d.data, e)) host.onEvent(e, now);
            }
            hostLink.inbox().clear();
            for (auto& ev : host.drainOutgoing()) hostLink.post(encodeEvent(ev));

            hostLog.advance(now, hostLink.stats(), 1.0f, SyncLevel::Ok);
            guestLog.advance(now, guestLink.stats(), 1.0f, SyncLevel::Ok);
            if (guest.localCash() == 2000 && guest.itemCount(ItemKind::Snack) == 5 && host.peerCash() == 2000) break;
        }
        hostLog.advance(now + 1200, hostLink.stats(), 1.0f, SyncLevel::Ok);

        CHECK(host.localCash() == 4000);
        CHECK(guest.localCash() == 2000);
        CHECK(host.itemCount(ItemKind::Snack) == 3);
        CHECK(guest.itemCount(ItemKind::Snack) == 5);  // starter 3 + 2 received

        // Verify CSV header & row column counts match and include ev_econ_in/out!
        const std::string hdr = TrafficLog::csvHeader();
        CHECK(hdr.find("ev_econ_in,ev_econ_out") != std::string::npos);
        CHECK(!hostLog.history().empty());
        const std::string row = TrafficLog::csvRow(hostLog.latest());
        const auto countCommas = [](const std::string& s) {
            return std::count(s.begin(), s.end(), ',');
        };
        CHECK(countCommas(hdr) == countCommas(row));
        uint32_t totalEconOut = 0, totalEconIn = 0;
        for (const auto& s : hostLog.history()) {
            totalEconOut += s.evOut[static_cast<size_t>(EvKind::Economy)].count;
            totalEconIn += s.evIn[static_cast<size_t>(EvKind::Economy)].count;
        }
        CHECK(totalEconOut >= 2 && totalEconIn >= 2);
    }
}
