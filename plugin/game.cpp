#include "game.h"

#include <windows.h>

#include <cmath>

namespace luzlink::game {

namespace {

constexpr uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull;
constexpr uint64_t kDeleteEntity = 0x42E65B68B32C7387ull;

// GET_ENTITY_HEADING / SET_ENTITY_HEADING / spawnPed work in degrees as LuzHook's console uses them (console.cpp
// spawn); LuzLink's states carry radians. One place to flip if the live test (T05) says otherwise.
constexpr float kDegPerRad = 180.f / kPi;

}  // namespace

uint32_t nowMs() {
    static LARGE_INTEGER freq = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f;
    }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<uint32_t>((c.QuadPart * 1000) / freq.QuadPart);
}

uint64_t modelOf(Entity e) { return lh::invoke<uint64_t>(kGetEntityModel, e); }

uint64_t otherLead(uint64_t model) { return model == kLeadA ? kLeadB : kLeadA; }

const char* leadName(uint64_t model) {
    return model == kLeadA ? "lead A" : model == kLeadB ? "lead B" : "ped";
}

bool deleteEntity(Entity& e) {
    if (!e.valid()) return true;
    if (!ENTITY::DOES_ENTITY_EXIST(e)) {
        e = Entity{};
        return true;
    }
    Entity copy = e;
    lh::invoke<void>(kDeleteEntity, reinterpret_cast<uint64_t>(&copy));  // the game clears COPY when it deleted it
    if (!copy.valid() && !ENTITY::DOES_ENTITY_EXIST(e)) {
        e = Entity{};
        return true;
    }
    // Not ours to delete (the game checks the creating script): out of sight and released instead.
    ENTITY::SET_ENTITY_VISIBLE(e, FALSE);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_COORDS(e, Vector3{0, 0, -500.f, 0}, FALSE, FALSE, FALSE, FALSE, -1.f);
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<uint64_t>(&e));
    e = Entity{};
    return false;
}

// ---- The local player ---------------------------------------------------------------------------------------------

namespace {

Move moveOf(Entity p, bool inVehicle) {
    if (ENTITY::IS_ENTITY_DEAD(p)) return Move::Dead;
    if (inVehicle) return Move::Vehicle;
    if (PED::IS_PED_RAGDOLL(p)) return Move::Ragdoll;
    if (PED::IS_PED_SWIMMING(p)) return Move::Swim;
    if (PED::IS_PED_FALLING(p)) return Move::Fall;
    if (ENTITY::IS_ENTITY_IN_AIR(p)) return Move::Jump;  // IS_PED_JUMPING never reads true under larp (LuzMenu)
    if (TASK::IS_PED_SPRINTING(p)) return Move::Sprint;
    if (TASK::IS_PED_RUNNING(p)) return Move::Run;
    if (TASK::IS_PED_WALKING(p)) return Move::Walk;
    return Move::Still;
}

// Velocity from two positions; zero across a gap (load, pause, teleport).
Vec3 velocity(Vec3 now, Vec3 before, uint32_t dtMs) {
    if (dtMs == 0 || dtMs > 250) return {};
    const Vec3 v = (now - before) * (1000.f / dtMs);
    return length(v) > 150.f ? Vec3{} : v;
}

}  // namespace

bool LocalReader::read(uint32_t now, PedState& ped, VehicleState& veh, bool& hasVeh) {
    hasVeh = false;
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) {
        known_ = vehKnown_ = false;
        return false;
    }
    const Vec3 pos = fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
    ped.timeMs = now;
    ped.pos = pos;
    ped.vel = known_ ? velocity(pos, lastPos_, now - lastAt_) : Vec3{};
    lastPos_ = pos, lastAt_ = now, known_ = true;
    ped.heading = wrapAngle(ENTITY::GET_ENTITY_HEADING(me) / kDegPerRad);
    ped.model = modelOf(me);
    const int hp = ENTITY::GET_ENTITY_HEALTH(me), max = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE);
    ped.health = static_cast<uint8_t>(max > 0 ? std::fmin(100.f, std::fmax(0.f, 100.f * hp / max)) : 100);

    const bool inVehicle = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE);
    ped.move = moveOf(me, inVehicle);
    ped.seat = kNoSeat;
    ped.vehicle = 0;
    if (!inVehicle) {
        vehKnown_ = false;
        return true;
    }
    const Entity v = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!v.valid()) return true;
    if (v != lastVeh_) {  // another vehicle: a new id, so the puppet swaps its car too
        lastVeh_ = v;
        vehId_ = nextVehId_++;
        if (!nextVehId_) nextVehId_ = 1;
        vehKnown_ = false;
    }
    // Seat on the wire: the game's index + 1 (so the driver, -1 in GTA V, is 0); kNoSeat when unknown.
    const int seat = PED::GET_SEAT_PED_IS_USING(me);
    ped.seat = (seat >= -1 && seat < 0xFE) ? static_cast<uint8_t>(seat + 1) : kNoSeat;
    ped.vehicle = vehId_;

    const Vec3 vpos = fromGame(ENTITY::GET_ENTITY_COORDS(v, FALSE));
    veh.timeMs = now;
    veh.id = vehId_;
    veh.model = modelOf(v);
    veh.pos = vpos;
    veh.vel = vehKnown_ ? velocity(vpos, lastVehPos_, now - lastVehAt_) : Vec3{};
    lastVehPos_ = vpos, lastVehAt_ = now, vehKnown_ = true;
    veh.rot = fromGame(ENTITY::GET_ENTITY_ROTATION(v, 2));
    hasVeh = true;
    return true;
}

// ---- The puppet ---------------------------------------------------------------------------------------------------

const char* modeName(PuppetMode m) {
    switch (m) {
    case PuppetMode::Teleport: return "P1 teleport";
    case PuppetMode::Velocity: return "P2 velocity";
    default: return "?";
    }
}

bool Puppet::spawn(uint64_t model, Vec3 pos, float heading) {
    destroy();
    Ped p;
    if (!spawnPed(model, toGame(pos), heading * kDegPerRad, &p) || !p.valid()) return false;
    ped_ = p;
    setupPed();
    return true;
}

void Puppet::setupPed() {
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ped_, TRUE, TRUE);  // the game does not clean it up
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped_, TRUE);  // does not flee, fight or react on its own
    PED::SET_PED_KEEP_TASK(ped_, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(ped_, TRUE);              // damage comes over the wire later, not from the world
}

bool Puppet::alive() const { return ped_.valid() && ENTITY::DOES_ENTITY_EXIST(ped_); }

bool Puppet::ensureVehicle(const VehicleState& v) {
    if (veh_.valid() && vehId_ == v.id && vehModel_ == v.model && ENTITY::DOES_ENTITY_EXIST(veh_)) return true;
    if (veh_.valid()) deleteEntity(veh_);
    seated_ = false;
    Vehicle car;
    if (!spawnVehicle(v.model, toGame(v.pos), v.rot.z, &car) || !car.valid()) return false;  // rot.z: degrees
    veh_ = car;
    vehModel_ = v.model;
    vehId_ = v.id;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(veh_, TRUE, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(veh_, TRUE);
    VEHICLE::SET_VEHICLE_ENGINE_ON(veh_, TRUE, TRUE, FALSE);
    return true;
}

void Puppet::applyVehicle(const VehicleState& v) {
    ENTITY::SET_ENTITY_COORDS(veh_, toGame(v.pos), FALSE, FALSE, FALSE, FALSE, -1.f);
    ENTITY::SET_ENTITY_ROTATION(veh_, toGame(v.rot), 2, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(veh_, toGame(v.vel));
}

void Puppet::apply(const PedState& s, const VehicleState* veh, PuppetMode mode, Entity local) {
    if (!alive()) return;
    if (local.valid()) {
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(ped_, local, FALSE);
        if (veh_.valid()) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(veh_, local, FALSE);
    }
    // How far the last order missed (for the HUD): where it stands now against where it was sent.
    const Vec3 at = fromGame(ENTITY::GET_ENTITY_COORDS(seated_ && veh_.valid() ? veh_ : ped_, FALSE));
    error_ = haveTarget_ ? length(at - lastTarget_) : 0;

    if (s.move == Move::Vehicle && veh && s.vehicle == veh->id) {
        if (!ensureVehicle(*veh)) return;
        if (!seated_) {
            const int seat = s.seat == kNoSeat ? -1 : static_cast<int>(s.seat) - 1;
            PED::SET_PED_INTO_VEHICLE(ped_, veh_, seat);
            seated_ = true;
        }
        applyVehicle(*veh);
        lastTarget_ = veh->pos;
        haveTarget_ = true;
        return;
    }
    if (seated_) {  // out of the car: the car stays where it was left, as the real one does
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped_, FALSE, FALSE);
        seated_ = false;
    }

    const Vector3 target = toGame(s.pos);
    const float headingDeg = s.heading * kDegPerRad;
    switch (mode) {
    case PuppetMode::Teleport:
        ENTITY::SET_ENTITY_COORDS(ped_, target, FALSE, FALSE, FALSE, FALSE, -1.f);
        ENTITY::SET_ENTITY_HEADING(ped_, headingDeg);
        ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(s.vel));
        break;
    case PuppetMode::Velocity: {
        const Vec3 miss = s.pos - at;
        if (length(miss) > 3.f || s.move == Move::Ragdoll || s.move == Move::Dead) {
            ENTITY::SET_ENTITY_COORDS(ped_, target, FALSE, FALSE, FALSE, FALSE, -1.f);
        } else {
            // Its own velocity plus a pull towards the target (gone in ~0.25 s): no visible jumps.
            const Vec3 v = s.vel + miss * 4.f;
            ENTITY::SET_ENTITY_VELOCITY(ped_, toGame(v));
        }
        float gait = 0;  // move blend ratio: 0 still, 1 walk, 2 run, 3 sprint (GTA V's scale)
        if (s.move == Move::Walk) gait = 1;
        else if (s.move == Move::Run) gait = 2;
        else if (s.move == Move::Sprint) gait = 3;
        TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(ped_, gait);
        PED::SET_PED_DESIRED_HEADING(ped_, headingDeg);
        ENTITY::SET_ENTITY_HEADING(ped_, headingDeg);
        break;
    }
    default: break;
    }
    lastTarget_ = s.pos;
    haveTarget_ = true;
}

void Puppet::destroy() {
    if (ped_.valid()) deleteEntity(ped_);
    if (veh_.valid()) deleteEntity(veh_);
    ped_ = veh_ = Entity{};
    seated_ = haveTarget_ = false;
    vehModel_ = 0;
    vehId_ = 0;
    error_ = 0;
}

}  // namespace luzlink::game
