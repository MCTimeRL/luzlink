#include "shared.h"
#include "spawnlist.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace luzlink::game {
namespace {
bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e); }
Vec3 position(Entity e) { return fromGame(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

bool contains(const SpawnShelf& shelf, uint64_t model) {
    for (int i = 0; i < shelf.count; ++i) {
        const auto& group = shelf.groups[i];
        for (int j = 0; j < group.count; ++j)
            if (group.models[j].key == model) return true;
    }
    return false;
}
Thing objectKind(Entity e) {
    // The SDK catalogue separates pickup props from the rest of the level assets.
    const auto model = modelOf(e);
    for (auto& shelf : kProps)
        for (int i = 0; i < shelf.count; ++i) {
            const auto& group = shelf.groups[i];
            if (std::strcmp(group.title, "Ld pickups") != 0) continue;
            for (int j = 0; j < group.count; ++j)
                if (group.models[j].key == model) return Thing::Pickup;
        }
    return Thing::Object;
}

bool allowed(const Description& d) {
    if (!d.model || d.model == kLeadA || d.model == kLeadB) return false;
    if (d.kind == Thing::Vehicle) return contains(kVehicles, d.model);
    if (d.kind == Thing::Ped) return contains(kPeds, d.model);
    for (auto& shelf : kProps)
        if (contains(shelf, d.model)) return true;
    return false;
}

Entity spawn(const Description& d, const EntityFrame& f) {
    Entity e{};
    if (!allowed(d)) return {};
    const Vector3 p = toGame(f.pos);
    const bool ok = d.kind == Thing::Vehicle ? spawnVehicle(d.model, p, f.rot.z, &e) :
                    d.kind == Thing::Ped ? spawnPed(d.model, p, f.rot.z * kPi / 180.f, &e) :
                                           spawnObject(d.model, p, &e);
    if (!ok || !exists(e)) return {};
    entityTrack(e);
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(e, TRUE);
    if (d.kind == Thing::Ped) PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(e, TRUE);
    if ((d.kind == Thing::Object || d.kind == Thing::Pickup) && d.colour <= 31)
        OBJECT::SET_OBJECT_TINT_INDEX(e, d.colour);
    return e;
}

EntityFrame read(Entity e, Thing kind, uint32_t now) {
    EntityFrame f;
    f.timeMs = now;
    f.pos = position(e);
    f.rot = fromGame(ENTITY::GET_ENTITY_ROTATION(e, 2));
    auto degrees = [](float angle) { return std::remainder(angle, 360.f); };
    f.rot = {degrees(f.rot.x), degrees(f.rot.y), degrees(f.rot.z)};
    if (kind == Thing::Vehicle) {
        const float angle = VEHICLE::_GET_VEHICLE_STEERING_ANGLE(e);
        if (std::isfinite(angle)) f.steering = std::clamp(angle, -1.f, 1.f);
        const int seats = std::clamp(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(e), 0, 15);
        for (int i = 0; i <= seats; ++i)
            if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, i - 1).valid()) f.seats |= static_cast<uint16_t>(1u << i);
    } else if (kind == Thing::Ped) {
        f.gait = movementOf(e, PED::IS_PED_IN_ANY_VEHICLE(e, FALSE, FALSE, FALSE));
    }
    return f;
}

EntityFrame sample(const SharedThing& s, uint32_t t) {
    EntityFrame f = s.frame;
    if (!s.mine && s.history.sample(t, f) == Sample::Empty) f.vel = {};
    return f;
}

void follow(Entity e, Thing kind, const EntityFrame& f) {
    const Vec3 miss = f.pos - position(e);
    const float error = length(miss);
    const bool place = error > 8.f || kind == Thing::Pickup || kind == Thing::Object;
    if (place) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, toGame(f.pos), FALSE, FALSE, FALSE, -1.f);
    ENTITY::SET_ENTITY_ROTATION(e, toGame(f.rot), 2, FALSE);
    const Vec3 pull = place ? Vec3{} : miss * (error > 3.f ? 6.f / error : 2.f);
    ENTITY::SET_ENTITY_VELOCITY(e, toGame(f.vel + pull));
    if (kind == Thing::Vehicle) {
        ENTITY::SET_ENTITY_ANGULAR_VELOCITY(e, Vector3{});
        VEHICLE::SET_VEHICLE_STEER_BIAS(e, f.steering);
        if (f.seats & 1) VEHICLE::SET_VEHICLE_HANDBRAKE(e, FALSE);
    } else if (kind == Thing::Ped) {
        const float gait = f.gait == Move::Sprint ? 3.f : f.gait == Move::Run ? 2.f : f.gait == Move::Walk ? 1.f : 0.f;
        TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(e, gait);
    }
}
}  // namespace

Entity playerCar() {
    const Entity me = PLAYER::PLAYER_PED_ID();
    return me.valid() && PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)
        ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : Entity{};
}

Entity SharedWorld::interactionObject(NetId id) const {
    const auto* s = sync_.find(id);
    const auto it = bindings_.find(id);
    if (!s || !s->visible || (s->desc.kind != Thing::Object && s->desc.kind != Thing::Pickup) ||
        it == bindings_.end() || !exists(it->second.ref)) return {};
    return it->second.ref;
}

NetId SharedWorld::idOf(Entity e) const {
    if (e.valid()) for (auto& [id, b] : bindings_) if (e == b.ref) return id;
    return 0;
}

NetId SharedWorld::adopt(Entity e, Thing kind, uint32_t now) {
    if (!exists(e) || e == PLAYER::PLAYER_PED_ID()) return 0;
    if (const auto id = idOf(e)) return id;
    if (kind == Thing::Vehicle ? !ENTITY::IS_ENTITY_A_VEHICLE(e) :
        kind == Thing::Ped ? (!ENTITY::IS_ENTITY_A_PED(e) || PED::IS_PED_A_PLAYER(e)) : !ENTITY::IS_ENTITY_AN_OBJECT(e))
        return 0;
    Description d{kind, modelOf(e)};
    if (!allowed(d)) return 0;
    if (kind == Thing::Object || kind == Thing::Pickup)
        d.colour = static_cast<uint16_t>(std::clamp(OBJECT::GET_OBJECT_TINT_INDEX(e), 0, 31));
    auto f = read(e, kind, now);
    const auto id = sync_.add(d, f);
    if (id) bindings_[id] = Binding{e, false, false, 0, now, 0, f.pos};
    return id;
}

void SharedWorld::release(Binding& b) {
    if (b.created && b.ref.valid()) {
        if (exists(b.ref) && b.ref == playerCar()) {
            entityUntrack(b.ref);
            ENTITY::SET_ENTITY_INVINCIBLE(b.ref, FALSE);
            ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<uint64_t>(&b.ref));
        } else deleteEntity(b.ref);
    }
    b = {};
}

void SharedWorld::reset(bool host, bool reconnect) {
    EntitySync fresh(host);
    std::map<NetId, Binding> kept;
    for (auto& [id, b] : bindings_) {
        const auto* s = sync_.find(id);
        if (reconnect && s && s->mine && exists(b.ref) && modelOf(b.ref) == s->desc.model) {
            if (const auto next = fresh.add(s->desc, s->frame)) {
                kept[next] = b;
                continue;
            }
        }
        release(b);
    }
    sync_ = std::move(fresh);
    bindings_ = std::move(kept);
    nextScan_ = 0;
}

void SharedWorld::receive(Link& link, const Link::Delivery& delivery, uint32_t now) {
    // An entry into the car may have happened since the previous state sample.
    EntityMessage m;
    if (delivery.event && readEntity(delivery.data, true, m) && m.action == Life::Ask) {
        const auto* s = sync_.find(m.frame.id);
        const auto it = bindings_.find(m.frame.id);
        if (s && s->mine && s->desc.kind == Thing::Vehicle && it != bindings_.end()) {
            const auto e = it->second.ref;
            if (!exists(e) || e == playerCar() || VEHICLE::GET_PED_IN_VEHICLE_SEAT(e, -1).valid())
                sync_.update(m.frame.id, s->frame, false);
        }
    }
    sync_.receive(link, delivery, now);
}

Entity SharedWorld::vehicle(NetId id, VehicleState& frame, uint32_t renderTime) const {
    const auto* s = sync_.find(id);
    const auto it = bindings_.find(id);
    if (!s || !s->visible || s->desc.kind != Thing::Vehicle || it == bindings_.end() || !exists(it->second.ref)) return {};
    frame = sample(*s, renderTime);
    return it->second.ref;
}

void SharedWorld::tick(Link& link, const Pacer& pacer, uint32_t now, uint32_t renderTime,
                       const PedState* peer, Entity puppet, bool suspended) {
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!exists(me)) return;
    const Vec3 here = position(me);
    const Entity car = playerCar();
    // Bind before sendLocal even on the first frame in the car. A legacy sample here could create a second car.
    if (car.valid() && !idOf(car)) adopt(car, Thing::Vehicle, now);
    // Only interaction promotes an engine entity. Do not enumerate ambient traffic.
    if (!suspended && (!nextScan_ || timeDiff(now, nextScan_) >= 0)) {
        nextScan_ = now + 100;
        if (!car.valid() && PED::IS_PED_GETTING_INTO_A_VEHICLE(me))
            adopt(PED::GET_VEHICLE_PED_IS_ENTERING(me, FALSE), Thing::Vehicle, now);
        auto promote = [&](Entity target) {
            if (target == me || target == puppet || !exists(target) || idOf(target) ||
                length(position(target) - here) > EntitySync::kEnter) return;
            if (ENTITY::IS_ENTITY_A_PED(target)) adopt(target, Thing::Ped, now);
            else if (ENTITY::IS_ENTITY_A_VEHICLE(target)) adopt(target, Thing::Vehicle, now);
            else if (ENTITY::IS_ENTITY_AN_OBJECT(target)) adopt(target, objectKind(target), now);
        };
        promote(ENTITY::GET_LAST_ENTITY_TO_DAMAGE_ENTITY(me));
        if (car.valid()) promote(ENTITY::GET_LAST_ENTITY_TO_DAMAGE_ENTITY(car));
        Entity target{};
        if (PLAYER::IS_PLAYER_FREE_AIMING(PLAYER::PLAYER_ID()) &&
            PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(PLAYER::PLAYER_ID(), reinterpret_cast<uint64_t>(&target)))
            promote(target);
    }
    for (auto it = bindings_.begin(); it != bindings_.end();) {
        auto& b = it->second;
        const auto* s = sync_.find(it->first);
        if (!s || (!s->mine && !s->visible && b.created)) {
            release(b);
            it = bindings_.erase(it);
        } else ++it;
    }
    bool spawned = false;
    std::vector<NetId> gone;
    for (auto& [id, s] : sync_.items()) {
        auto& b = bindings_[id];
        const Thing kind = s.desc.kind;
        if (b.ref.valid() && (!exists(b.ref) || modelOf(b.ref) != s.desc.model)) {
            if (b.created) entityUntrack(b.ref);
            b = {};
        }
        if (s.mine) {
            if (!b.ref.valid()) { gone.push_back(id); continue; }
            if (b.following) {
                if (b.created) ENTITY::SET_ENTITY_INVINCIBLE(b.ref, FALSE);
                b.following = false;
                b.sampled = 0;
            }
            if (b.sampled && now - b.sampled < 30) continue;
            EntityFrame f = read(b.ref, kind, now);
            const uint32_t dt = now - b.sampled;
            if (b.sampled && dt && dt <= 250) {
                f.vel = (f.pos - b.pos) * (1000.f / dt);
                if (length(f.vel) > 150.f) f.vel = {};
            }
            b.pos = f.pos;
            b.sampled = now;
            sync_.update(id, f, kind == Thing::Vehicle && b.ref != car && !suspended);
            continue;
        }
        if (!s.visible || suspended) continue;
        const auto f = sample(s, renderTime);
        if (!b.ref.valid() && !spawned && (!b.retry || timeDiff(now, b.retry) >= 0) &&
            length(f.pos - here) <= EntitySync::kLeave) {
            spawned = true;  // SDK spawning can yield for a few frames
            b.ref = spawn(s.desc, f);
            b.created = b.ref.valid();
            b.retry = now + 5000;
            char line[160];
            std::snprintf(line, sizeof(line), "LuzLink: entity %u model %016llX: %s", unsigned(id),
                          static_cast<unsigned long long>(s.desc.model), b.created ? "spawned" : "spawn failed or unknown model");
            logLine(line);
        }
        if (!b.ref.valid()) continue;
        if (!b.following && b.created) ENTITY::SET_ENTITY_INVINCIBLE(b.ref, TRUE);
        b.following = true;
        if (kind == Thing::Vehicle && b.ref == car && PED::GET_SEAT_PED_IS_USING(me) == -1) {
            if ((!b.asked || now - b.asked >= 1000) && sync_.request(link, id)) b.asked = now;
            continue;
        }
        follow(b.ref, kind, f);
    }
    for (auto id : gone) {
        if (sync_.remove(link, id)) bindings_.erase(id);
    }
    if (peer && !suspended) sync_.publish(link, pacer, peer->pos, now);
}
}  // namespace luzlink::game
