#include "luzlink/throwables.h"

#include <algorithm>
#include <cmath>

#include "luzlink/interp.h"
#include "luzlink/wire.h"

namespace luzlink {
namespace {

constexpr float kGravity = 9.81f;
constexpr float kVelStep = 0.01f;  // m/s; i16 reaches 327.67

bool finiteVec(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool inWorld(Vec3 p) {
    return finiteVec(p) && std::fabs(p.x) <= kWorldLimit && std::fabs(p.y) <= kWorldLimit &&
           std::fabs(p.z) <= kWorldLimit;
}

int32_t qPos(float v) {
    const float c = std::isfinite(v) ? std::clamp(v, -kWorldLimit, kWorldLimit) : 0.f;
    return static_cast<int32_t>(std::lround(c / kPosStep));
}
int16_t qVel(float v) {
    const float c = std::isfinite(v) ? std::clamp(v, -kMaxThrowSpeed, kMaxThrowSpeed) : 0.f;
    return static_cast<int16_t>(std::lround(c / kVelStep));
}

void putPosVel(Writer& w, const ThrowEvent& e) {
    w.i32(qPos(e.pos.x));
    w.i32(qPos(e.pos.y));
    w.i32(qPos(e.pos.z));
    w.i16(qVel(e.velocity.x));
    w.i16(qVel(e.velocity.y));
    w.i16(qVel(e.velocity.z));
}
void getPosVel(Reader& r, ThrowEvent& e) {
    e.pos.x = static_cast<float>(r.i32()) * kPosStep;
    e.pos.y = static_cast<float>(r.i32()) * kPosStep;
    e.pos.z = static_cast<float>(r.i32()) * kPosStep;
    e.velocity.x = static_cast<float>(r.i16()) * kVelStep;
    e.velocity.y = static_cast<float>(r.i16()) * kVelStep;
    e.velocity.z = static_cast<float>(r.i16()) * kVelStep;
}

Vec3 capSpeed(Vec3 v) {
    if (!finiteVec(v)) return {};
    return {std::clamp(v.x, -kMaxThrowSpeed, kMaxThrowSpeed), std::clamp(v.y, -kMaxThrowSpeed, kMaxThrowSpeed),
            std::clamp(v.z, -kMaxThrowSpeed, kMaxThrowSpeed)};
}

}  // namespace

ThrowKind throwKindFor(uint32_t weapon) {
    // The Hauners H-AT and the Arras Bullhead fire rockets; grenade launchers and everything thrown fall.
    switch (weapon) {
    case 0x1FEF3CBDu:
    case 0x5DDF8E20u:
    case 0x9C7767FEu: return ThrowKind::Rocket;
    default: return ThrowKind::Lob;
    }
}

float throwSpeedGuess(uint32_t weapon) {
    if (throwKindFor(weapon) == ThrowKind::Rocket) return 60.f;
    return weaponClass(weapon) == WeaponClass::Launcher ? 40.f : 17.f;
}

std::vector<uint8_t> encodeEvent(const ThrowEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::ProjectileExplosion));
    w.u8(static_cast<uint8_t>(e.sub));
    w.u16(e.throwId);
    w.u32(e.timeMs);
    if (e.sub == ExplosionSubKind::ThrowStart) {
        w.u32(e.weapon);
        w.u64(e.model);
        w.u8(static_cast<uint8_t>(e.kind));
        w.u8(e.estimated ? 1u : 0u);
    } else {
        w.u8(static_cast<uint8_t>(e.state));
    }
    putPosVel(w, e);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, ThrowEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::ProjectileExplosion) || message.size() < 3) return false;
    const uint8_t sub = message[2];
    if (sub != static_cast<uint8_t>(ExplosionSubKind::ThrowStart) &&
        sub != static_cast<uint8_t>(ExplosionSubKind::ThrowCancel))
        return false;
    Reader r(message.data() + 3, message.size() - 3);
    ThrowEvent e;
    e.sub = static_cast<ExplosionSubKind>(sub);
    e.throwId = r.u16();
    e.timeMs = r.u32();
    if (e.sub == ExplosionSubKind::ThrowStart) {
        e.weapon = r.u32();
        e.model = r.u64();
        const uint8_t kind = r.u8(), estimated = r.u8();
        if (kind != static_cast<uint8_t>(ThrowKind::Lob) && kind != static_cast<uint8_t>(ThrowKind::Rocket))
            return false;
        if (estimated > 1u || e.weapon == 0) return false;
        e.kind = static_cast<ThrowKind>(kind);
        e.estimated = estimated == 1u;
    } else {
        const uint8_t state = r.u8();
        if (state > static_cast<uint8_t>(ThrowState::Gone)) return false;
        e.state = static_cast<ThrowState>(state);
    }
    getPosVel(r, e);
    if (!r.ok() || !r.atEnd() || e.throwId == 0 || !inWorld(e.pos)) return false;
    out = e;
    return true;
}

// ---------------------------------------------------------------- sender

ThrowSender::Track* ThrowSender::find(int handle) {
    for (Track& t : tracks_)
        if (t.handle == handle) return &t;
    return nullptr;
}
const ThrowSender::Track* ThrowSender::find(int handle) const {
    for (const Track& t : tracks_)
        if (t.handle == handle) return &t;
    return nullptr;
}

uint16_t ThrowSender::nextId() {
    if (++id_ == 0) id_ = 1;
    return id_;
}

bool ThrowSender::observe(int handle, uint32_t weapon, uint64_t model, Vec3 pos, uint32_t now) {
    if (handle == 0 || weapon == 0 || !inWorld(pos)) return false;
    if (find(handle)) return false;
    // The projectile answers the shot that was waiting for it.
    for (auto it = guesses_.begin(); it != guesses_.end(); ++it) {
        if (it->weapon == weapon) {
            guesses_.erase(it);
            break;
        }
    }
    if (tracks_.size() >= kMaxTracked) tracks_.erase(tracks_.begin());  // the oldest is left to the receiver
    Track t;
    t.handle = handle;
    t.id = nextId();
    t.weapon = weapon;
    t.model = model;
    t.pos = t.restPos = pos;
    t.at = t.born = t.lastSent = t.stillSince = now;
    tracks_.push_back(t);
    return true;
}

void ThrowSender::shot(uint32_t weapon, Vec3 origin, Vec3 direction, uint32_t now) {
    if (!makesProjectile(weaponClass(weapon)) || !inWorld(origin) || !finiteVec(direction)) return;
    const float len = length(direction);
    if (!(len > 0.01f)) return;
    // Already seen flying: the query found it before the shot flag did.
    for (const Track& t : tracks_)
        if (t.weapon == weapon && timeDiff(now, t.born) < 500) return;
    if (guesses_.size() >= kMaxTracked) guesses_.erase(guesses_.begin());
    guesses_.push_back(Guess{weapon, origin, direction * (1.f / len), now});
}

ThrowEvent ThrowSender::startEvent(const Track& t, uint32_t now) const {
    ThrowEvent e;
    e.sub = ExplosionSubKind::ThrowStart;
    e.throwId = t.id;
    e.timeMs = now;
    e.weapon = t.weapon;
    e.model = t.model;
    e.kind = throwKindFor(t.weapon);
    e.pos = t.pos;
    e.velocity = t.vel;
    return e;
}

ThrowEvent ThrowSender::stateEvent(const Track& t, ThrowState s, uint32_t now) const {
    ThrowEvent e;
    e.sub = ExplosionSubKind::ThrowCancel;
    e.throwId = t.id;
    e.timeMs = now;
    e.state = s;
    e.pos = t.pos;
    if (s == ThrowState::Moving) e.velocity = t.vel;
    return e;
}

bool ThrowSender::allowUpdate(uint32_t now) {
    std::erase_if(updates_, [now](uint32_t ts) { return timeDiff(now, ts) >= 1000 || timeDiff(now, ts) < 0; });
    if (updates_.size() >= kMaxUpdatesPerSec) return false;
    updates_.push_back(now);
    return true;
}

void ThrowSender::update(int handle, Vec3 pos, uint32_t now, std::vector<ThrowEvent>& out) {
    Track* t = find(handle);
    if (!t || !inWorld(pos)) return;
    const int32_t dtMs = timeDiff(now, t->at);
    if (dtMs <= 0) return;
    const float step = length(pos - t->pos);
    t->vel = capSpeed((pos - t->pos) * (1000.f / static_cast<float>(dtMs)));
    t->pos = pos;
    t->at = now;

    if (step >= kRestStep) t->stillSince = now;

    if (!t->started) {
        t->started = true;
        t->lastSent = now;
        out.push_back(startEvent(*t, now));
        return;
    }
    if (t->resting) {
        if (length(pos - t->restPos) > kWakeDistance) {
            t->resting = false;
            t->lastSent = now;
            out.push_back(stateEvent(*t, ThrowState::Moving, now));
        }
        return;
    }
    if (step < kRestStep && timeDiff(now, t->stillSince) >= static_cast<int32_t>(kRestAfterMs)) {
        t->resting = true;
        t->restPos = pos;
        t->lastSent = now;
        out.push_back(stateEvent(*t, ThrowState::Rest, now));
        return;
    }
    if (timeDiff(now, t->lastSent) >= static_cast<int32_t>(kUpdateMs) && allowUpdate(now)) {
        t->lastSent = now;
        out.push_back(stateEvent(*t, ThrowState::Moving, now));
    }
}

void ThrowSender::gone(int handle, bool exploded, uint32_t now, std::vector<ThrowEvent>& out) {
    for (auto it = tracks_.begin(); it != tracks_.end(); ++it) {
        if (it->handle != handle) continue;
        if (!it->started) out.push_back(startEvent(*it, now));  // gone before a second sample: still show it
        out.push_back(stateEvent(*it, exploded ? ThrowState::Exploded : ThrowState::Gone, now));
        tracks_.erase(it);
        claimUntil_ = now + 1500;
        claimed_ = true;
        return;
    }
}

void ThrowSender::tick(uint32_t now, std::vector<ThrowEvent>& out) {
    if (claimed_ && timeDiff(now, claimUntil_) >= 0) claimed_ = false;
    for (auto it = guesses_.begin(); it != guesses_.end();) {
        if (timeDiff(now, it->at) < static_cast<int32_t>(kEstimateAfterMs)) {
            ++it;
            continue;
        }
        ThrowEvent e;
        e.sub = ExplosionSubKind::ThrowStart;
        e.throwId = nextId();
        e.timeMs = now;
        e.weapon = it->weapon;
        e.kind = throwKindFor(it->weapon);
        e.estimated = true;
        e.pos = it->origin;
        const float speed = throwSpeedGuess(it->weapon);
        e.velocity = it->direction * speed;
        if (e.kind == ThrowKind::Lob) e.velocity.z += speed * 0.15f;  // a throw goes a little above the sight line
        out.push_back(e);
        it = guesses_.erase(it);
    }
}

std::vector<int> ThrowSender::handles() const {
    std::vector<int> v;
    v.reserve(tracks_.size());
    for (const Track& t : tracks_) v.push_back(t.handle);
    return v;
}

bool ThrowSender::lastPosition(int handle, Vec3& out) const {
    const Track* t = find(handle);
    if (!t) return false;
    out = t->pos;
    return true;
}

uint32_t ThrowSender::weaponOf(int handle) const {
    const Track* t = find(handle);
    return t ? t->weapon : 0;
}

bool ThrowSender::blastClaimed(uint32_t now) const {
    if (claimed_ && timeDiff(now, claimUntil_) < 0) return true;
    for (const Track& t : tracks_)
        if (!t.resting) return true;
    return false;
}

void ThrowSender::reset() {
    const uint16_t id = id_;  // ids stay unique across sessions of one game run
    *this = ThrowSender{};
    id_ = id;
}

// ---------------------------------------------------------------- receiver

bool ThrowReceiver::onEvent(const ThrowEvent& e, uint32_t now) {
    if (e.throwId == 0 || !inWorld(e.pos)) return false;
    const auto at = std::find_if(items_.begin(), items_.end(), [&](const Item& i) { return i.throwId == e.throwId; });
    if (e.sub == ExplosionSubKind::ThrowStart) {
        Item it;
        it.throwId = e.throwId;
        it.weapon = e.weapon;
        it.model = e.model;
        it.kind = e.kind;
        it.estimated = e.estimated;
        it.pos = e.pos;
        it.velocity = capSpeed(e.velocity);
        it.anchorAt = now;
        if (at != items_.end()) *at = it;
        else {
            if (items_.size() >= kMaxRemote) items_.erase(items_.begin());
            items_.push_back(it);
        }
        return true;
    }
    if (e.sub != ExplosionSubKind::ThrowCancel || at == items_.end()) return false;
    if (e.state == ThrowState::Exploded || e.state == ThrowState::Gone) {
        items_.erase(at);
        return true;
    }
    at->pos = e.pos;
    at->velocity = capSpeed(e.velocity);
    at->resting = e.state == ThrowState::Rest;
    at->anchorAt = now;
    return true;
}

void ThrowReceiver::tick(uint32_t now) {
    std::erase_if(items_, [now](const Item& i) {
        const int32_t age = timeDiff(now, i.anchorAt);
        if (i.resting) return age >= static_cast<int32_t>(kRestLifeMs);
        if (i.estimated) return age >= static_cast<int32_t>(kGuessFlightMs);
        return age >= static_cast<int32_t>(kSilentMs);
    });
}

Vec3 ThrowReceiver::positionAt(const Item& it, uint32_t now) {
    if (it.resting) return it.pos;
    const float limit = it.estimated ? kGuessFlightMs / 1000.f : kMaxExtrapolate;
    const float dt = std::clamp(static_cast<float>(timeDiff(now, it.anchorAt)) / 1000.f, 0.f, limit);
    Vec3 p = it.pos + it.velocity * dt;
    if (it.kind == ThrowKind::Lob) p.z -= 0.5f * kGravity * dt * dt;
    return p;
}

}  // namespace luzlink
