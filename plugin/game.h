// LuzLink plugin: the game side. Everything here calls natives, so it runs on LuzHook's script fiber only.
//
// Reads the local player into a PedState / VehicleState, and drives a puppet (a ped LuzLink spawned, and the vehicle
// it sits in) from such states. Which natives work how is research in progress: docs/research/puppet.md.
#pragma once
#include "luzlink/state.h"
#include "natives.h"

namespace luzlink::game {

// The two leads (docs/research/duo.md): which one is Jason and which Lucia is still to be checked in game.
constexpr uint64_t kLeadA = 0x6B13B6B43F959856ull;  // player_story000_00
constexpr uint64_t kLeadB = 0xFBF1DAE41545B75Dull;  // player_story000_01

// A steady millisecond clock (QueryPerformanceCounter), the same on every thread.
uint32_t nowMs();

uint64_t modelOf(Entity e);  // the full 64-bit key (natives.h types GET_ENTITY_MODEL as 32-bit)
uint64_t otherLead(uint64_t model);
const char* leadName(uint64_t model);  // "lead A" / "lead B" / "ped"

inline Vector3 toGame(Vec3 v) { return Vector3{v.x, v.y, v.z, 0}; }
inline Vec3 fromGame(Vector3 v) { return Vec3{v.x, v.y, v.z}; }

// Deletes an entity this script created (DELETE_ENTITY takes a pointer to the 16-byte reference and clears it).
// False when the game kept it (not ours): it is then moved away, hidden and released.
bool deleteEntity(Entity& e);

// The local player, once a frame.
class LocalReader {
public:
    // False while there is no player. HAS_VEHICLE tells whether VEH was filled (the player drives or rides).
    bool read(uint32_t now, PedState& ped, VehicleState& veh, bool& hasVeh);

private:
    Vec3 lastPos_{}, lastVehPos_{};
    uint32_t lastAt_ = 0, lastVehAt_ = 0;
    bool known_ = false, vehKnown_ = false;
    Entity lastVeh_{};
    uint16_t vehId_ = 0, nextVehId_ = 1;
};

enum class PuppetMode : uint8_t {
    Teleport,  // P1: position, heading, velocity set every frame
    Velocity,  // P2: velocity towards the target plus the gait (move blend ratio), a teleport only when far off
    Count
};
const char* modeName(PuppetMode m);

class Puppet {
public:
    // Spawns the ped (waits a few frames). LOCAL: the player, whom the puppet must not bump.
    bool spawn(uint64_t model, Vec3 pos, float heading);
    // Moves it to STATE (and its vehicle to VEH when it sits in one).
    void apply(const PedState& state, const VehicleState* veh, PuppetMode mode, Entity local);
    void destroy();

    bool alive() const;
    Entity ped() const { return ped_; }
    float error() const { return error_; }  // metres between where it is and where it was told to be last frame

private:
    void setupPed();
    bool ensureVehicle(const VehicleState& v);
    void applyVehicle(const VehicleState& v);

    Entity ped_{}, veh_{};
    uint64_t vehModel_ = 0;
    uint16_t vehId_ = 0;
    bool seated_ = false;
    Vec3 lastTarget_{};
    bool haveTarget_ = false;
    float error_ = 0;
};

}  // namespace luzlink::game
