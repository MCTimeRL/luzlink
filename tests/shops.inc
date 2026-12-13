#include "luzlink/shops.h"

static void testShops() {
    // 1. Reserved Ev::Economy = 24, non-overlap with EconomyOp 1..10, 36-byte wire codec & 500x fuzzing.
    {
        static_assert(static_cast<uint8_t>(Ev::Economy) == 24, "Ev::Economy must use reserved slot 24");
        static_assert(kShopOpMin == 20 && kShopOpMax == 29, "ShopOp must stay strictly outside EconomyOp 1..10");
        CHECK(evKindOf(static_cast<uint8_t>(Ev::Economy)) == EvKind::Economy);
        CHECK(std::string(evKindName(EvKind::Economy)) == "Economy");

        for (uint8_t op = kShopOpMin; op <= kShopOpMax; ++op) {
            ShopEvent ev;
            ev.op = static_cast<ShopOp>(op);
            ev.flags = kShopFlagActive | kShopFlagPaidCash;
            ev.seq = 100u + op;
            ev.interiorId = 777;
            ev.itemHash = 0x12345678u;
            ev.targetNetId = 42;
            ev.amount = 250;
            ev.kind = (op == static_cast<uint8_t>(ShopOp::WorkshopService)) ? 1 : 2;
            ev.param = (op == static_cast<uint8_t>(ShopOp::GarageRecall)) ? 2 : 6;
            ev.pos = {112.5f, -340.25f, 15.75f};
            const auto bytes = encodeEvent(ev);
            CHECK(bytes.size() == 36);

            // Must NOT decode as EconomyEvent (ops 1..10).
            EconomyEvent other;
            CHECK(!decodeEvent(bytes, other));

            ShopEvent dec;
            CHECK(decodeEvent(bytes, dec));
            CHECK(dec.op == ev.op && dec.flags == ev.flags && dec.seq == ev.seq && dec.interiorId == ev.interiorId &&
                  dec.itemHash == ev.itemHash && dec.targetNetId == ev.targetNetId && dec.amount == ev.amount &&
                  dec.kind == ev.kind && dec.param == ev.param && near(dec.pos, ev.pos, kPosStep));
        }

        // EconomyEvent (ops 1..10) must NOT decode as ShopEvent!
        {
            EconomyEvent ee;
            ee.op = EconomyOp::CashTransfer;
            ee.txId = 5;
            ee.amount = 500;
            const auto ebytes = encodeEvent(ee);
            ShopEvent se;
            CHECK(!decodeEvent(ebytes, se));
        }

        // Truncation, trailing byte & bounds checks.
        ShopEvent sample;
        sample.op = ShopOp::SleepAsk;
        sample.seq = 1;
        sample.param = 6;
        const auto valid = encodeEvent(sample);
        bool allShortFail = true;
        for (size_t n = 0; n < valid.size(); ++n) {
            std::vector<uint8_t> cut(valid.begin(), valid.begin() + n);
            ShopEvent tmp;
            if (decodeEvent(cut, tmp)) allShortFail = false;
        }
        CHECK(allShortFail);
        auto extra = valid;
        extra.push_back(0);
        ShopEvent tmp;
        CHECK(!decodeEvent(extra, tmp));

        auto badOp = valid;
        badOp[2] = 19;  // below kShopOpMin
        CHECK(!decodeEvent(badOp, tmp));
        badOp[2] = 30;  // above kShopOpMax
        CHECK(!decodeEvent(badOp, tmp));
        auto badFlags = valid;
        badFlags[3] = 0xFF;
        CHECK(!decodeEvent(badFlags, tmp));
        auto badHours = valid;
        badHours[23] = 25;  // > kMaxSleepHours
        CHECK(!decodeEvent(badHours, tmp));

        // S7.4 WeaponModsEvent (sub-op 15) round-trip, non-overlap & bounds checks.
        {
            WeaponModsEvent wm;
            wm.flags = kWepModFlagFlashlight | kWepModFlagSilenced;
            wm.seq = 77;
            wm.weaponHash = 0x63701876u;
            wm.tintIndex = 3;
            wm.components = {0x11110001u, 0x22220002u, 0x33330003u};
            const auto wb = encodeEvent(wm);
            CHECK(wb.size() == 14 + 3 * 4);
            EconomyEvent ee;
            ShopEvent se;
            CHECK(!decodeEvent(wb, ee));
            CHECK(!decodeEvent(wb, se));
            WeaponModsEvent wdec;
            CHECK(decodeEvent(wb, wdec));
            CHECK(wdec == wm);

            auto wshort = wb;
            wshort.pop_back();
            CHECK(!decodeEvent(wshort, wdec));
            auto wlong = wb;
            wlong.push_back(0);
            CHECK(!decodeEvent(wlong, wdec));
            auto wbadcnt = wb;
            wbadcnt[13] = 17;
            CHECK(!decodeEvent(wbadcnt, wdec));
        }

        // 500x random junk fuzzing.
        uint32_t rng = 0x72560001u;
        for (int i = 0; i < 500; ++i) {
            rng = rng * 1664525u + 1013904223u;
            const size_t len = rng % 48;
            std::vector<uint8_t> junk(len);
            for (size_t k = 0; k < len; ++k) {
                rng = rng * 1664525u + 1013904223u;
                junk[k] = static_cast<uint8_t>(rng >> 24);
            }
            ShopEvent x;
            if (decodeEvent(junk, x)) {
                CHECK(static_cast<uint8_t>(x.op) >= kShopOpMin && static_cast<uint8_t>(x.op) <= kShopOpMax);
                CHECK((x.flags & ~kShopFlagValidMask) == 0);
                CHECK(x.amount >= 0 && x.amount <= kMaxShopAmount);
            }
        }
    }

    // 2. S7.6 4-slot garage.ini serialization & parsing round-trip.
    {
        std::array<GarageSlot, kShopGarageSlots> slots{};
        slots[0].occupied = true;
        slots[0].model = 0x17E47FD641C94862ull;
        slots[0].baseItem = 0x11223344u;
        slots[0].presetHash = 0xAABBCCDDu;
        slots[0].dirt = 32;
        slots[0].windowTint = 4;
        slots[0].plateText = "LUZ76";
        slots[0].label = "Vice Sultan [clean]";
        slots[0].modItems = {0x1001u, 0x2002u, 0x3003u};

        slots[3].occupied = true;
        slots[3].model = 0x0987654321ABCDEF;
        slots[3].plateText = "COOP04";
        slots[3].label = "Getaway Bike";

        const std::string ini = serializeGarageIni(slots);
        std::array<GarageSlot, kShopGarageSlots> dec{};
        CHECK(parseGarageIni(ini, dec));
        CHECK(dec[0].occupied && dec[0].model == slots[0].model && dec[0].baseItem == slots[0].baseItem &&
              dec[0].presetHash == slots[0].presetHash && dec[0].dirt == 32 && dec[0].windowTint == 4 &&
              dec[0].plateText == "LUZ76" && dec[0].modItems.size() == 3 && dec[0].modItems[2] == 0x3003u);
        CHECK(!dec[1].occupied && !dec[2].occupied);
        CHECK(dec[3].occupied && dec[3].model == slots[3].model && dec[3].plateText == "COOP04");
    }

    // 3. S7.2 shops, S7.5 workshops & S7.6 safehouses + cooperative 2-player sleep consent.
    {
        ShopSync host(true), guest(false);
        ShopConfig cfg;
        cfg.serviceCooldownMs = 100;
        cfg.sleepTimeoutMs = 5000;
        cfg.inviteTimeoutMs = 4000;
        host.configure(cfg);
        guest.configure(cfg);
        host.reset(true, 1000);
        guest.reset(false, 1000);

        auto deliver = [&](uint32_t now, ShopDrain* hOut = nullptr, ShopDrain* gOut = nullptr) {
            ShopDrain hd = host.tick(now);
            ShopDrain gd = guest.tick(now);
            for (const auto& ev : hd.outgoing) {
                ShopEvent dec;
                CHECK(decodeEvent(encodeEvent(ev), dec));
                CHECK(guest.onEvent(dec, now));
            }
            for (const auto& ev : gd.outgoing) {
                ShopEvent dec;
                CHECK(decodeEvent(encodeEvent(ev), dec));
                CHECK(host.onEvent(dec, now));
            }
            if (hOut) *hOut = std::move(hd);
            if (gOut) *gOut = std::move(gd);
        };

        // Affordability checks.
        CHECK(guest.canAfford(250, 500));
        CHECK(!guest.canAfford(250, 100));
        CHECK(guest.canAfford(250, -1));  // SDK unavailable -> ledger fallback allowed

        // S7.2: Guest enters clothing shop & buys an outfit.
        guest.updateLocalShop(true, true, ShopKind::Clothing, 101, {10.f, 20.f, 5.f}, 1100);
        CHECK(guest.recordLocalPurchase(ShopKind::Clothing, 0xCAFE01u, 250, false, true, {10.f, 20.f, 5.f}, 1100));
        deliver(1150);
        ShopDrain hd1 = host.tick(1200);
        CHECK(host.stats(1200).peerInShop && host.stats(1200).peerShopBusy &&
              host.stats(1200).peerShopKind == ShopKind::Clothing && host.stats(1200).purchasesPeer == 1);
        CHECK(hd1.triggerAppearanceRefresh);

        // S7.5: Guest enters workshop with vehicle NetId 77, repairs & washes it.
        guest.updateLocalWorkshop(true, 77, 202, {50.f, 60.f, 5.f}, 1300);
        CHECK(guest.recordLocalWorkshopService(WorkshopServiceKind::Repair, 77, kFallbackCostRepair, true, true, 0,
                                               {50.f, 60.f, 5.f}, 1300));
        deliver(1350);
        ShopDrain hd2 = host.tick(1400);
        CHECK(host.stats(1400).peerInWorkshop && host.stats(1400).workshopVehId == 77 &&
              host.stats(1400).workshopRepairs == 1);
        CHECK(hd2.workshopCommands.size() == 1 && hd2.workshopCommands[0].vehNetId == 77 &&
              hd2.workshopCommands[0].service == WorkshopServiceKind::Repair);

        // S7.6: Host sends safehouse invite -> Guest receives & consumes it.
        host.updateLocalSafehouse(true, 303, 0xABCDu, {100.f, 200.f, 12.f}, 1500);
        CHECK(host.sendSafehouseInvite(303, {100.f, 200.f, 12.f}, 1500));
        deliver(1550);
        CHECK(guest.stats(1550).peerInSafehouse && guest.stats(1550).safehouseInvitePending);
        Vec3 invPos{};
        uint32_t invInt = 0;
        CHECK(guest.consumeSafehouseInvite(invPos, invInt));
        CHECK(invInt == 303 && near(invPos, Vec3{100.f, 200.f, 12.f}, 0.05f));

        // S7.6: Cooperative sleep requires BOTH players; single ask must NOT advance clock!
        CHECK(guest.askSleep(6, 2000));
        deliver(2050);
        ShopDrain hdNoSleep = host.tick(2100);
        CHECK(hdNoSleep.advanceClockHours == 0 && host.stats(2100).sleepPeerAsked && !host.stats(2100).sleepLocalAsked);
        // Host agrees -> Host commits +6h immediately & sends SleepCommit to Guest!
        CHECK(host.askSleep(6, 2200));
        ShopDrain hdSleep{}, gdSleep{};
        deliver(2250, &hdSleep, &gdSleep);
        CHECK(hdSleep.advanceClockHours == 6);
        CHECK(host.stats(2300).sleepsCompleted == 1 && guest.stats(2300).sleepsCompleted == 1);
        CHECK(!host.stats(2300).sleepLocalAsked && !guest.stats(2300).sleepLocalAsked);

        // S7.6: 4-slot garage recall notification.
        CHECK(guest.noteGarageRecall(2, 88, 0x17E47FD641C94862ull, {15.f, 25.f, 5.f}, 2400));
        deliver(2450);
        CHECK(host.stats(2500).garageRecalls == 1 && guest.stats(2500).garageRecalls == 1);

        // S7.4: Weapon switch + attachments, flashlight & silencer sync (deduplicated when unchanged).
        CHECK(guest.updateLocalWeaponMods(0x63701876u, 2, {0xAA01u, 0xBB02u, 0xAA01u}, true, true, 2600));
        CHECK(!guest.updateLocalWeaponMods(0x63701876u, 2, {0xBB02u, 0xAA01u}, true, true, 2650));
        ShopDrain gdW = guest.tick(2700);
        CHECK(gdW.outgoingWeaponMods.size() == 1 && gdW.outgoingWeaponMods[0].components.size() == 2);
        WeaponModsEvent wdec;
        CHECK(decodeEvent(encodeEvent(gdW.outgoingWeaponMods[0]), wdec));
        CHECK(host.onWeaponModsEvent(wdec, 2750));
        ShopDrain hdW = host.tick(2800);
        CHECK(hdW.applyPeerWeaponMods && hdW.peerWeaponMods.weaponHash == 0x63701876u &&
              hdW.peerWeaponMods.components.size() == 2);
        CHECK(host.stats(2800).peerWeaponFlashlight && host.stats(2800).peerWeaponSilenced &&
              host.stats(2800).weaponModsRecv == 1);
    }

    // 4. uint32_t wrap-around safety (timeout expiry & seq ordering across 0xFFFFFFFF).
    {
        ShopSync host(true);
        ShopConfig cfg;
        cfg.sleepTimeoutMs = 2000;
        host.configure(cfg);
        host.reset(true, 0xFFFFF800u);
        CHECK(host.askSleep(8, 0xFFFFF800u));
        CHECK(host.stats(0xFFFFFC00u).sleepLocalAsked);
        const ShopDrain expired = host.tick(0x00000100u);  // +2304 ms across wrap
        CHECK(!host.stats(0x00000100u).sleepLocalAsked);
        bool sentCancel = false;
        for (const auto& ev : expired.outgoing)
            if (ev.op == ShopOp::SleepCancel) sentCancel = true;
        CHECK(sentCancel);
    }

    // 5. 30% packet loss over real encrypted Link + SimNet + CSV ev_econ_in/ev_econ_out.
    {
        SimNet h2g(NetProfile{"loss30", 35, 10, 0.30f}, 0x7256A1u);
        SimNet g2h(NetProfile{"loss30", 35, 10, 0.30f}, 0x7256B2u);
        TrafficLog hLog, gLog;
        Link host, guest;
        hLog.reset(0);
        gLog.reset(0);
        host.setTrafficLog(&hLog);
        guest.setTrafficLog(&gLog);
        host.start(Link::Role::Host, 0, {1, 1794606036, 0x010000, kLinkVersion, 1, "Host"}, 0);
        guest.start(Link::Role::Guest, 1, {2, 1794606036, 0x010000, kLinkVersion, 2, "Guest"}, 0);

        ShopSync hShop(true), gShop(false);
        hShop.reset(true, 0);
        gShop.reset(false, 0);

        auto step = [&](uint32_t now) {
            host.tick(now);
            guest.tick(now);
            host.flush(now);
            guest.flush(now);
            for (auto& o : host.outbox()) h2g.send(now, o.data);
            host.outbox().clear();
            for (auto& o : guest.outbox()) g2h.send(now, o.data);
            guest.outbox().clear();
            std::vector<uint8_t> pkt;
            while (h2g.receive(now, pkt)) guest.onPacket(1, pkt.data(), pkt.size(), now);
            while (g2h.receive(now, pkt)) host.onPacket(2, pkt.data(), pkt.size(), now);
            for (auto& d : host.inbox()) {
                ShopEvent ev;
                WeaponModsEvent wm;
                if (d.event && decodeEvent(d.data, ev)) hShop.onEvent(ev, now);
                else if (d.event && decodeEvent(d.data, wm)) hShop.onWeaponModsEvent(wm, now);
            }
            host.inbox().clear();
            for (auto& d : guest.inbox()) {
                ShopEvent ev;
                WeaponModsEvent wm;
                if (d.event && decodeEvent(d.data, ev)) gShop.onEvent(ev, now);
                else if (d.event && decodeEvent(d.data, wm)) gShop.onWeaponModsEvent(wm, now);
            }
            guest.inbox().clear();
            const ShopDrain hd = hShop.tick(now);
            const ShopDrain gd = gShop.tick(now);
            for (const auto& ev : hd.outgoing) host.post(encodeEvent(ev));
            for (const auto& wm : hd.outgoingWeaponMods) host.post(encodeEvent(wm));
            for (const auto& ev : gd.outgoing) guest.post(encodeEvent(ev));
            for (const auto& wm : gd.outgoingWeaponMods) guest.post(encodeEvent(wm));
        };

        uint32_t now = 0;
        for (int i = 0; i < 80 && (host.state() != Link::State::Connected || guest.state() != Link::State::Connected); ++i)
            step(now += 20);
        CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

        gShop.updateLocalShop(true, true, ShopKind::Weapon, 55, {5.f, 5.f, 5.f}, now);
        gShop.recordLocalPurchase(ShopKind::Weapon, 0x63701876u, 300, false, true, {5.f, 5.f, 5.f}, now);
        gShop.updateLocalWeaponMods(0x63701876u, 1, {0x10101010u, 0x20202020u}, true, false, now);
        gShop.recordLocalWorkshopService(WorkshopServiceKind::Wash, 12, 50, true, true, 0, {5.f, 5.f, 5.f}, now);
        gShop.askSleep(6, now);
        hShop.askSleep(6, now);

        for (int i = 0; i < 120; ++i) step(now += 25);
        CHECK(hShop.stats(now).purchasesPeer == 1);
        CHECK(hShop.stats(now).weaponModsRecv == 1 && hShop.stats(now).peerWeaponCompCount == 2);
        CHECK(hShop.stats(now).workshopWashes == 1);
        CHECK(hShop.stats(now).sleepsCompleted == 1 && gShop.stats(now).sleepsCompleted == 1);

        CHECK(hLog.advance(now + 1100, host.stats(), 1.f, SyncLevel::Ok));
        CHECK(gLog.advance(now + 1100, guest.stats(), 1.f, SyncLevel::Ok));
        CHECK(hLog.latest().evIn[static_cast<size_t>(EvKind::Economy)].count >= 3);
        CHECK(gLog.latest().evIn[static_cast<size_t>(EvKind::Economy)].count >= 1);
    }
}
