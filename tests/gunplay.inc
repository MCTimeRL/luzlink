// S5.1-S5.4 offline tests: weapon classes, shot replay, the aiming stance and thrown/launched projectiles
// (codec junk/truncation, sender and receiver state machines, clock wraparound and 30% loss over SimNet).
#include "luzlink/aim.h"
#include "luzlink/throwables.h"
#include "luzlink/weapons.h"

static void testGunplayWeapons() {
    CHECK(weaponClass(0) == WeaponClass::Unarmed);
    CHECK(weaponClass(0x63701876) == WeaponClass::Handgun);   // Duke 1922 Pistol
    CHECK(weaponClass(0xE33BF980) == WeaponClass::Shotgun);   // Shotgun
    CHECK(weaponClass(0xA13BCF8E) == WeaponClass::Rifle);     // Assault Rifle
    CHECK(weaponClass(0xF6F083A9) == WeaponClass::Sniper);    // Fairview FF-50
    CHECK(weaponClass(0xD1882243) == WeaponClass::MachineGun);
    CHECK(weaponClass(0x1FEF3CBD) == WeaponClass::Launcher);  // H-AT
    CHECK(weaponClass(0xC24E18BF) == WeaponClass::Thrown);    // Frag Grenade
    CHECK(weaponClass(0x25EAE03C) == WeaponClass::Thrown);    // Sticky Bomb
    CHECK(weaponClass(0x4969611C) == WeaponClass::Melee);     // Combat Knife
    CHECK(weaponClass(0xA6023444) == WeaponClass::Item);      // Camera
    CHECK(weaponClass(0x12345678) == WeaponClass::Unknown);

    // Projectile weapons never fire bullets on the partner's side (that would explode twice).
    for (const uint32_t h : {0xC24E18BFu, 0x517AB3F0u, 0x25EAE03Cu, 0x82ACE2D4u, 0x1FEF3CBDu, 0x7115D13Au,
                             0x9C7767FEu, 0x9A605B86u}) {
        CHECK(!firesBullets(weaponClass(h)) && makesProjectile(weaponClass(h)));
        CHECK(planShots(5, weaponClass(h)).bullets() == 0);
    }
    CHECK(planShots(3, WeaponClass::Melee).bullets() == 0);
    CHECK(planShots(0, WeaponClass::Rifle).bullets() == 0);
    CHECK(planShots(3, WeaponClass::Rifle).bullets() == 3);
    CHECK(planShots(500, WeaponClass::Smg).bullets() == kMaxShotsPerState);
    const ShotPlan sg = planShots(1, WeaponClass::Shotgun);
    CHECK(sg.shots == 1 && sg.pellets == kShotgunPellets && sg.spread > 0);
    CHECK(planShots(500, WeaponClass::Shotgun).bullets() <= kMaxBulletsPerState);

    const Vec3 from{0, 0, 1}, to{0, 50, 1};
    CHECK(near(pelletTarget(from, to, 0.035f, 7, 0), to, 1e-5f));
    bool allInside = true, differ = false;
    Vec3 first{};
    for (uint32_t i = 1; i < 40; ++i) {
        const Vec3 p = pelletTarget(from, to, 0.035f, 7, i);
        const Vec3 d = p - to;
        if (length(d) > std::tan(0.035f) * 50.f + 0.01f || std::fabs(d.y) > 0.01f) allInside = false;
        if (i == 1) first = p;
        else if (length(p - first) > 0.05f) differ = true;
        CHECK(near(p, pelletTarget(from, to, 0.035f, 7, i), 1e-6f));  // deterministic
    }
    CHECK(allInside && differ);
    CHECK(near(pelletTarget(from, from, 0.035f, 1, 3), from, 1e-5f));  // no direction: no spread
}

static void testGunplayAim() {
    AimController a;
    AimFrame f;
    f.weapon = WeaponClass::Rifle;
    uint32_t t = 0xFFFFFF00u;  // across the 32-bit wrap
    CHECK(a.step(f, t, 0.05f) == AimMode::Off);
    f.aimFlag = true;
    CHECK(a.step(f, t += 50, 0.05f) == AimMode::Standing);
    f.speed = 1.5f;
    CHECK(a.step(f, t += 50, 0.05f) == AimMode::Walking);
    f.speed = 0.45f;  // hysteresis: still walking
    CHECK(a.step(f, t += 50, 0.05f) == AimMode::Walking);
    f.speed = 0.1f;
    CHECK(a.step(f, t += 50, 0.05f) == AimMode::Standing);
    // The flag drops for a sample or two: the arms stay up, then go down.
    f.aimFlag = false;
    CHECK(a.step(f, t += 100, 0.05f) == AimMode::Standing);
    CHECK(a.step(f, t += 400, 0.05f) == AimMode::Off);
    // Hip fire raises the weapon and kicks it up; the kick decays.
    f.newShots = 1;
    CHECK(a.step(f, t += 50, 0.05f) == AimMode::Standing);
    const float kick = a.recoil();
    CHECK(kick > 0.03f && kick <= AimController::kMaxRecoil);
    f.newShots = 0;
    a.step(f, t += 50, 0.05f);
    CHECK(a.recoil() < kick && a.mode() == AimMode::Standing);
    f.newShots = 100;
    a.step(f, t += 50, 0.05f);
    CHECK(a.recoil() <= AimController::kMaxRecoil);
    // A passenger aims out of the car, the driver does not (driveby is the game's).
    f.newShots = 1;
    f.seated = true;
    f.seat = 0;
    CHECK(a.step(f, t += 50, 0.05f) == AimMode::Vehicle);
    f.seat = -1;
    CHECK(a.step(f, t += 50, 0.05f) == AimMode::Off);
    f.seated = false;
    // No aiming with a grenade or bare hands.
    a.reset();
    f = AimFrame{};
    f.weapon = WeaponClass::Thrown;
    f.aimFlag = true;
    CHECK(a.step(f, 1000, 0.05f) == AimMode::Off);
    f.weapon = WeaponClass::Unarmed;
    CHECK(a.step(f, 1050, 0.05f) == AimMode::Off);
    // Junk time step and speed do no harm.
    f.weapon = WeaponClass::Handgun;
    f.speed = std::numeric_limits<float>::quiet_NaN();
    CHECK(a.step(f, 1100, std::numeric_limits<float>::infinity()) == AimMode::Standing);
    CHECK(std::isfinite(a.recoil()));

    const Vec3 ped{10, 20, 5};
    const ArmTargets north = armTargets(ped, {10, 70, 5.45f}, WeaponClass::Rifle, 0);
    CHECK(north.right.y > ped.y + 0.2f && north.right.x > ped.x && north.useLeft && north.left.y > north.right.y);
    const ArmTargets east = armTargets(ped, {60, 20, 5.45f}, WeaponClass::Handgun, 0);
    CHECK(east.right.x > ped.x + 0.4f && east.right.y < ped.y && east.useLeft);
    const ArmTargets kicked = armTargets(ped, {10, 70, 5.45f}, WeaponClass::Rifle, 0.2f);
    CHECK(kicked.right.z > north.right.z);
    const ArmTargets up = armTargets(ped, {10, 20.1f, 90}, WeaponClass::Rifle, 0);
    CHECK(up.right.z < ped.z + 1.2f && std::isfinite(up.left.x));
    const ArmTargets junk = armTargets(ped, {std::numeric_limits<float>::quiet_NaN(), 0, 0}, WeaponClass::Smg, 9.f);
    CHECK(std::isfinite(junk.right.x) && length(junk.right - ped) < 1.5f);

    // Standing almost still: the walk goal lies a metre towards the target; moving: ahead of the player.
    const Vec3 near1 = aimWalkGoal({0, 0, 0}, {0.1f, 0, 0}, {}, {0, 30, 0});
    CHECK(near(near1, Vec3{0, 1.5f, 0}, 0.01f));
    const Vec3 far1 = aimWalkGoal({0, 0, 0}, {3, 0, 0}, {1, 0, 0}, {0, 30, 0});
    CHECK(near(far1, Vec3{4.6f, 0, 0}, 0.01f));

    AimWalkOrder o;
    CHECK(aimWalkStale(o, {0, 0, 0}, {0, 30, 0}, false, 100));
    o = {{0, 3, 0}, {0, 30, 0}, 1000, true};
    CHECK(!aimWalkStale(o, {0, 0, 0}, {0, 30, 0}, false, 1400));
    CHECK(!aimWalkStale(o, {0, 0, 0}, {0, 30, 0}, true, 3000));
    CHECK(aimWalkStale(o, {0, 0, 0}, {0, 30, 0}, false, 2900));  // still not aiming
    CHECK(aimWalkStale(o, {0, 2.6f, 0}, {0, 30, 0}, true, 1600));  // nearly there
    CHECK(aimWalkStale(o, {0, 0, 0}, {30, 0, 0}, true, 1600));     // the aim swung
    CHECK(aimWalkStale(o, {0, 0, 0}, {0, 30, 0}, true, 5000));
}

static void testGunplayCodec() {
    ThrowEvent s;
    s.sub = ExplosionSubKind::ThrowStart;
    s.throwId = 7;
    s.timeMs = 0xFFFFFFF0u;
    s.weapon = 0xC24E18BF;
    s.model = 0xB18CAB8F33691F96ull;
    s.kind = ThrowKind::Lob;
    s.pos = {-1234.56f, 789.01f, 33.3f};
    s.velocity = {10.5f, -3.25f, 4.f};
    const auto wire = encodeEvent(s);
    CHECK(eventKind(wire) == static_cast<uint8_t>(Ev::ProjectileExplosion));
    ThrowEvent d;
    CHECK(decodeEvent(wire, d));
    CHECK(d.sub == s.sub && d.throwId == 7 && d.timeMs == s.timeMs && d.weapon == s.weapon && d.model == s.model);
    CHECK(d.kind == ThrowKind::Lob && !d.estimated && near(d.pos, s.pos, 0.02f) && near(d.velocity, s.velocity, 0.02f));
    ThrowEvent u;
    u.sub = ExplosionSubKind::ThrowCancel;
    u.throwId = 7;
    u.state = ThrowState::Rest;
    u.pos = {1, 2, 3};
    const auto wire2 = encodeEvent(u);
    CHECK(decodeEvent(wire2, d) && d.state == ThrowState::Rest && d.throwId == 7 && near(d.pos, u.pos, 0.02f));
    // The S3.7 decoder refuses the throw sub-tags and this one refuses the S3.7 ones.
    ProjectileExplosionEvent pe;
    CHECK(!decodeEvent(wire, pe) && !decodeEvent(wire2, pe));
    ProjectileExplosionEvent blast;
    blast.sub = ExplosionSubKind::Explosion;
    blast.eventId = 1;
    blast.pos = {1, 1, 1};
    CHECK(!decodeEvent(encodeEvent(blast), d));
    // Truncated and oversized.
    for (size_t cut = 0; cut < wire.size(); ++cut) {
        const std::vector<uint8_t> shortBuf(wire.begin(), wire.begin() + static_cast<ptrdiff_t>(cut));
        CHECK(!decodeEvent(shortBuf, d));
    }
    for (size_t cut = 0; cut < wire2.size(); ++cut) {
        const std::vector<uint8_t> shortBuf(wire2.begin(), wire2.begin() + static_cast<ptrdiff_t>(cut));
        CHECK(!decodeEvent(shortBuf, d));
    }
    auto extra = wire;
    extra.push_back(1);
    CHECK(!decodeEvent(extra, d));
    // Bad values.
    auto bad = s;
    bad.throwId = 0;
    CHECK(!decodeEvent(encodeEvent(bad), d));
    bad = s;
    bad.weapon = 0;
    CHECK(!decodeEvent(encodeEvent(bad), d));
    bad = s;
    bad.kind = static_cast<ThrowKind>(9);
    CHECK(!decodeEvent(encodeEvent(bad), d));
    auto badState = u;
    badState.state = static_cast<ThrowState>(17);
    CHECK(!decodeEvent(encodeEvent(badState), d));
    // Seeded junk: never a crash, and anything accepted is in range.
    uint32_t rng = 0x5A5A1234u;
    for (int i = 0; i < 4000; ++i) {
        std::vector<uint8_t> j{static_cast<uint8_t>(Msg::Event), static_cast<uint8_t>(Ev::ProjectileExplosion),
                               static_cast<uint8_t>(5 + (i & 1))};
        const size_t len = static_cast<size_t>(rng % 40);
        for (size_t k = 0; k < len; ++k) {
            rng = rng * 1664525u + 1013904223u;
            j.push_back(static_cast<uint8_t>(rng >> 24));
        }
        ThrowEvent x;
        if (decodeEvent(j, x)) CHECK(x.throwId != 0 && std::fabs(x.pos.x) <= kWorldLimit);
    }
}

static void testGunplayThrows() {
    constexpr uint32_t frag = 0xC24E18BF, sticky = 0x25EAE03C, hat = 0x1FEF3CBD;
    // A grenade: seen, followed, blows up.
    {
        ThrowSender s;
        std::vector<ThrowEvent> out;
        uint32_t t = 0xFFFFFFC0u;
        CHECK(s.observe(100, frag, 0xAB, {0, 0, 1}, t));
        CHECK(!s.observe(100, frag, 0xAB, {0, 0, 1}, t));
        CHECK(s.blastClaimed(t));
        s.update(100, {0, 0.9f, 1.2f}, t += 52, out);
        CHECK(out.size() == 1 && out[0].sub == ExplosionSubKind::ThrowStart && out[0].weapon == frag);
        CHECK(near(out[0].velocity.y, 0.9f / 0.052f, 0.5f) && out[0].model == 0xAB && !out[0].estimated);
        out.clear();
        for (int i = 1; i <= 20; ++i) s.update(100, {0, 0.9f * (i + 1), 1.2f}, t += 52, out);
        CHECK(out.size() >= 4 && out.size() <= 6);  // a correction every 200 ms over about a second
        for (const auto& e : out) CHECK(e.state == ThrowState::Moving);
        out.clear();
        s.gone(100, true, t += 52, out);
        CHECK(out.size() == 1 && out[0].state == ThrowState::Exploded && s.active() == 0);
        CHECK(s.blastClaimed(t + 100) && !s.blastClaimed(t + 5000));
    }
    // A sticky bomb comes to rest, moves again with its car and is detonated.
    {
        ThrowSender s;
        std::vector<ThrowEvent> out;
        uint32_t t = 1000;
        s.observe(5, sticky, 0, {10, 10, 1}, t);
        s.update(5, {11, 10, 1}, t += 52, out);
        out.clear();
        for (int i = 0; i < 12; ++i) s.update(5, {11, 10, 1}, t += 52, out);
        int rests = 0;
        for (const auto& e : out) rests += e.state == ThrowState::Rest;
        CHECK(rests == 1 && !s.blastClaimed(t));  // lying still claims no blasts
        out.clear();
        for (int i = 0; i < 20; ++i) s.update(5, {11.f, 10, 1}, t += 52, out);
        CHECK(out.empty());
        s.update(5, {12, 10, 1}, t += 52, out);
        CHECK(out.size() == 1 && out[0].state == ThrowState::Moving);
        out.clear();
        s.gone(5, true, t += 52, out);
        CHECK(out.size() == 1 && out[0].state == ThrowState::Exploded);
    }
    // A rocket that is gone before a second sample still appears, then ends.
    {
        ThrowSender s;
        std::vector<ThrowEvent> out;
        s.observe(9, hat, 0, {0, 0, 0}, 10);
        s.gone(9, false, 62, out);
        CHECK(out.size() == 2 && out[0].sub == ExplosionSubKind::ThrowStart && out[0].kind == ThrowKind::Rocket);
        CHECK(out[1].state == ThrowState::Gone);
    }
    // No projectile seen: guessed from the shot after 300 ms; a sighting in time replaces the guess.
    {
        ThrowSender s;
        std::vector<ThrowEvent> out;
        s.shot(frag, {0, 0, 1.6f}, {0, 2, 0}, 1000);
        s.tick(1200, out);
        CHECK(out.empty());
        s.tick(1301, out);
        CHECK(out.size() == 1 && out[0].estimated && near(out[0].velocity.y, throwSpeedGuess(frag), 0.01f));
        CHECK(out[0].velocity.z > 0);
        out.clear();
        s.shot(frag, {0, 0, 1.6f}, {0, 1, 0}, 2000);
        CHECK(s.observe(3, frag, 0, {0, 1, 1}, 2100));
        s.tick(2400, out);
        CHECK(out.empty());
        s.shot(frag, {0, 0, 1.6f}, {0, 1, 0}, 2150);  // the flag late, the projectile already known: no guess
        s.tick(2600, out);
        CHECK(out.empty());
        s.shot(0x63701876, {0, 0, 0}, {0, 1, 0}, 3000);  // a pistol makes no throw
        s.shot(frag, {0, 0, 0}, {0, 0, 0}, 3000);        // no direction
        s.tick(4000, out);
        CHECK(out.empty());
    }
    // At most kMaxTracked projectiles and a bounded number of corrections a second.
    {
        ThrowSender s;
        for (int i = 1; i <= 20; ++i) s.observe(i, frag, 0, {0, 0, 0}, 5000);
        CHECK(s.active() == ThrowSender::kMaxTracked);
        std::vector<ThrowEvent> out;
        uint32_t t = 5000;
        for (int step = 1; step <= 20; ++step) {
            t += 52;
            for (int h : s.handles()) s.update(h, {0, static_cast<float>(step), 0}, t, out);
        }
        size_t corrections = 0;
        for (const auto& e : out) corrections += e.sub == ExplosionSubKind::ThrowCancel;
        CHECK(corrections <= ThrowSender::kMaxUpdatesPerSec * 2);
    }
    // Receiver: ballistic flight, correction, rest, removal; rockets fly straight; guesses expire.
    {
        ThrowReceiver r;
        ThrowEvent s;
        s.throwId = 1;
        s.weapon = frag;
        s.pos = {0, 0, 10};
        s.velocity = {0, 10, 0};
        const uint32_t t = 0xFFFFFF00u;
        CHECK(r.onEvent(s, t) && r.items().size() == 1);
        const Vec3 p = ThrowReceiver::positionAt(r.items()[0], t + 400);  // across the wrap
        CHECK(near(p.y, 4.f, 0.01f) && near(p.z, 10.f - 0.5f * 9.81f * 0.16f, 0.01f));
        CHECK(near(ThrowReceiver::positionAt(r.items()[0], t + 3000).y, 5.f, 0.01f));  // bounded extrapolation
        ThrowEvent u;
        u.sub = ExplosionSubKind::ThrowCancel;
        u.throwId = 1;
        u.state = ThrowState::Rest;
        u.pos = {0, 7, 0.1f};
        CHECK(r.onEvent(u, t + 500));
        CHECK(near(ThrowReceiver::positionAt(r.items()[0], t + 60000), u.pos, 0.01f));
        r.tick(t + 60000);
        CHECK(r.items().size() == 1);
        r.tick(t + 500 + ThrowReceiver::kRestLifeMs);
        CHECK(r.items().empty());
        CHECK(!r.onEvent(u, t));  // nothing to correct

        s.kind = ThrowKind::Rocket;
        s.estimated = true;
        CHECK(r.onEvent(s, 100));
        CHECK(near(ThrowReceiver::positionAt(r.items()[0], 1100), Vec3{0, 10, 10}, 0.01f));
        r.tick(100 + ThrowReceiver::kGuessFlightMs);
        CHECK(r.items().empty());
        for (uint16_t i = 1; i <= 20; ++i) {
            s.throwId = i;
            r.onEvent(s, 200);
        }
        CHECK(r.items().size() == ThrowReceiver::kMaxRemote);
        u.throwId = 20;
        u.state = ThrowState::Exploded;
        CHECK(r.onEvent(u, 300) && r.items().size() == ThrowReceiver::kMaxRemote - 1);
        r.reset();
        CHECK(r.items().empty());
    }
}

// Start, corrections and end over the encrypted link with 30% loss: all arrive, in order.
static void testGunplayLossy() {
    Link host, guest;
    const Addr hAddr = makeAddr(0x7F000001u, 27390), gAddr = makeAddr(0x7F000001u, 27391);
    host.start(Link::Role::Host, 0, who(11, 1), 0);
    guest.start(Link::Role::Guest, hAddr, who(12, 2), 0);
    NetProfile lossy{"Loss30", 45, 15, 0.30f, 0.05f};
    SimNet toHost(lossy, 0x5A001u), toGuest(lossy, 0x5A002u);
    auto pump = [&](uint32_t t) {
        host.tick(t);
        guest.tick(t);
        host.flush(t);
        guest.flush(t);
        for (auto& o : host.outbox()) toGuest.send(t, o.data);
        host.outbox().clear();
        for (auto& o : guest.outbox()) toHost.send(t, o.data);
        guest.outbox().clear();
        std::vector<uint8_t> pkt;
        while (toHost.receive(t, pkt)) host.onPacket(gAddr, pkt.data(), pkt.size(), t);
        while (toGuest.receive(t, pkt)) guest.onPacket(hAddr, pkt.data(), pkt.size(), t);
    };
    for (uint32_t t = 0; t < 5000; t += 25) {
        pump(t);
        host.inbox().clear();
        guest.inbox().clear();
        if (host.state() == Link::State::Connected && guest.state() == Link::State::Connected) break;
    }
    CHECK(host.state() == Link::State::Connected && guest.state() == Link::State::Connected);

    ThrowSender sender;
    ThrowReceiver receiver;
    std::vector<ThrowEvent> out;
    size_t posted = 0, got = 0;
    bool sawStart = false, orderOk = true;
    uint32_t t = 5000;
    int step = 0;
    for (; t < 20000; t += 25) {
        if (t % 50 == 0 && step <= 40) {
            if (step == 0) sender.observe(1, 0xC24E18BF, 0, {0, 0, 1}, t);
            else if (step < 40) sender.update(1, {0, 0.5f * step, 1}, t, out);
            else sender.gone(1, true, t, out);
            ++step;
        }
        for (const auto& e : out) posted += guest.post(encodeEvent(e)) ? 1 : 0;
        out.clear();
        pump(t);
        guest.inbox().clear();
        for (const auto& m : host.inbox()) {
            ThrowEvent ev;
            if (!m.event || !decodeEvent(m.data, ev)) continue;
            ++got;
            if (ev.sub == ExplosionSubKind::ThrowStart) sawStart = true;
            else if (!sawStart) orderOk = false;
            receiver.onEvent(ev, t);
        }
        host.inbox().clear();
        if (step > 40 && got == posted) break;
    }
    CHECK(posted >= 10 && got == posted && sawStart && orderOk);
    CHECK(receiver.items().empty());  // the end arrived last
}

static void testGunplay() {
    testGunplayWeapons();
    testGunplayAim();
    testGunplayCodec();
    testGunplayThrows();
    testGunplayLossy();
}
