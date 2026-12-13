// LuzLink plugin: the game side. Everything here calls natives, so it runs on LuzHook's script fiber only.
//
// Reads the local player into a PedState / VehicleState, and drives a puppet (a ped LuzLink spawned, and the vehicle
// it sits in) from such states. Which natives work how is research in progress: docs/research/puppet.md.
#pragma once
#include <string>

#include "luzlink/state.h"
#include "luzlink/vitals.h"
#include "gestures.h"
#include "natives.h"

namespace luzlink::game {

// The two leads (docs/research/duo.md).
constexpr uint64_t kLeadA = 0x6B13B6B43F959856ull;  // player_story000_00: Lucia (T01)
constexpr uint64_t kLeadB = 0xFBF1DAE41545B75Dull;  // player_story000_01: Jason (T01)

// A steady millisecond / microsecond clock (QueryPerformanceCounter), the same on every thread.
uint32_t nowMs();
// S2.5: the puppet's head follows the partner's camera ([ghost] look, off by default: parked).
void setLook(bool on);
// S2.8: the line PED spoke last (its speech context hash, 0: none yet).
uint32_t lastSpeech(Entity ped);
// S2.8: PED says CONTEXT in its own voice (PLAY_PED_AMBIENT_SPEECH_NATIVE). True when the game took it.
bool speak(Entity ped, uint32_t context);
uint64_t nowUs();
Move movementOf(Entity ped, bool inVehicle);

uint64_t modelOf(Entity e);  // the full 64-bit key (natives.h types GET_ENTITY_MODEL as 32-bit)
uint64_t otherLead(uint64_t model);
const char* leadName(uint64_t model);  // "lead A" / "lead B" / "ped"
// The story's character for a lead model (joaat "PLAYER_LUCIA" / "PLAYER_JASON", T25c), 0 for any other model.
uint32_t leadCharacter(uint64_t model);
// A parked lead (an unseen shell) into the world, as the game's load script does it (T26): schedule 0, the shell
// despawned and the character spawned in the same frame. The new ped is there a few frames later, at the place its
// schedule gives it; VI_GET_SECONDARY_PLAYER_PED returns it.
void wakeLead(Entity shell, uint64_t model);

inline Vector3 toGame(Vec3 v) { return Vector3{v.x, v.y, v.z, 0}; }
inline Vec3 fromGame(Vector3 v) { return Vec3{v.x, v.y, v.z}; }

// Deletes an entity this script created (DELETE_ENTITY takes a pointer to the 16-byte reference and clears it).
// False when the game kept it (not ours): it is then moved away, hidden and released.
bool deleteEntity(Entity& e);

// The world (0.4.0): the host reads its time and weather, the guest takes them.
WorldState readWorld(uint32_t now);
// Returns what it changed ("time 22:30", "weather …"), empty when nothing needed it.
std::string applyWorld(const WorldState& w);

// S2.7: GTA VI body-part armour zones (VI_GET_PED_VITAL / VI_GET_PED_VITAL_MAX slots 0..5).
ArmourZones readArmourZones(Entity ped);
void applyArmourZones(Entity ped, const ArmourZones& zones);

// The local player, once a frame.
class LocalReader {
public:
    // False while there is no player. HAS_VEHICLE tells whether VEH was filled (the player drives or rides).
    bool read(uint32_t now, PedState& ped, VehicleState& veh, bool& hasVeh);
    // Every frame: counts your shots (IS_PED_SHOOTING is true in the frame of a shot).
    void frame();
    // Your weapon, aim and shots so far (M3). False while there is no player.
    bool readCombat(uint32_t now, CombatState& out);
    // S2.7: health, body-part armour (zones 0..5) and stamina. False while there is no player.
    bool readVitals(uint32_t now, VitalsState& out);

private:
    uint16_t shots_ = 0;
    uint32_t loggedWeapon_ = 0xFFFFFFFF;
    bool loggedAim_ = false, loggedShot_ = false;
    int aimSig_ = -1, aimLogs_ = 0;
    Vec3 lastPos_{}, lastVehPos_{};
    uint32_t lastAt_ = 0, lastVehAt_ = 0;
    bool known_ = false, vehKnown_ = false;
    Entity lastVeh_{};
    uint16_t vehId_ = 0, nextVehId_ = 1;
    // S2.7: cached stamina & body-part armour probe state (read at ~5 Hz or immediately on HP drop).
    float lastStamina_ = 0.f, lastStaminaMax_ = 0.f;
    ArmourZones lastArmour_{};
    uint32_t slowVitalsAt_ = 0;
    int lastRawHp_ = -1;
    std::string lastArmourProbe_;
    uint32_t lastArmourLogAt_ = 0;
    int armourProbeLogs_ = 0;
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
    // Takes over a ped the game owns (its second lead, VI_GET_SECONDARY_PLAYER_PED) instead: never deleted, put back
    // where it stood by destroy().
    bool adopt(Entity ped, Vec3 pos, float heading);
    bool borrowed() const { return borrowed_; }
    // Moves it to STATE (and its vehicle to VEH when it sits in one).
    void apply(const PedState& state, const VehicleState* veh, PuppetMode mode, Entity local,
               const Animation& pose, const GestureReader& gestures, Entity sharedCar = {});
    // The other player's weapon, aim and shots (M3), before apply: the weapon in its hand, its aim, its shots.
    void setCombat(const CombatState& c);
    // S2.7: partner vitals (kept invincible locally; dead halts movement without killing the ped).
    void setVitals(const VitalsState& v);
    // S2.7 / S5.6 hook: observes local hits on the invincible puppet without subtracting HP, clears last-damage state.
    bool pollHit(Entity local, uint32_t now, PuppetHit& out);
    void destroy();
    // S1.5 swap: lets go of the ped without deleting it (the player now is it), and takes BODY (the player's old one)
    // on as the puppet where the partner is. KEEP: the game's own lead, never deleted (parked by destroy).
    Entity release();
    void take(Entity body, Vec3 pos, float heading, bool keep);

    bool alive() const;
    Vec3 position() const;
    const std::string& adoptNote() const { return adoptNote_; }
    std::string takeLaterNote() { std::string n; n.swap(laterNote_); return n; }  // where it is now (its car's position while it sits in one)
    Entity ped() const { return ped_; }
    float error() const { return error_; }    // metres across the ground between where it is and where it was sent
    float errorZ() const { return errorZ_; }  // metres above (+) or below (-) where it was sent
    bool snapped() const { return snapped_; }  // true when the last apply() had to hard-place the puppet (S1.9)

private:
    GesturePlayer poses_;
    void setupPed();
    void keepInvincible();
    bool ensureVehicle(const VehicleState& v);
    bool applyVehicle(const VehicleState& v, Vec3 at, PuppetMode mode);  // true: placed (not driven) this frame

    Entity ped_{}, veh_{};
    bool sharedCar_ = false;  // borrowed from SharedWorld, never driven or deleted here
    bool keep_ = false;  // the game's own lead taken on in a swap: never deleted
    uint64_t vehModel_ = 0;
    uint16_t vehId_ = 0;
    bool seated_ = false;
    Vec3 lastTarget_{};
    bool haveTarget_ = false;
    float error_ = 0, errorZ_ = 0;
    bool snapped_ = false;
    float pedBias_ = 0, vehBias_ = 0;  // height placing leaves over (learnt; place() in game.cpp)
    bool placed_ = false;              // placed last frame (so what is off now is the placing's)
    float lastVelZ_ = 0;
    float gait_ = 0;                   // the move blend ratio, eased
    Move lastMove_ = Move::Still;      // your move last frame: a jump or a climb starts the puppet's
    float headingOffset_ = -1.5707964f;  // heading minus the direction of travel, learnt (GTA V's: a quarter turn)
    float offSin_ = -1.f, offCos_ = 0.f;
    uint32_t leaving_ = 0;             // when it began to climb out of the car
    uint32_t lastOrder_ = 0;           // when our own puppet was last told where to walk
    // Combat (M3)
    void equip(uint32_t weapon);
    bool haveCombat_ = false;
    uint32_t weapon_ = 0xFFFFFFFF;     // in its hand now (0 unarmed), unknown at first
    uint16_t shots_ = 0;
    bool aiming_ = false;
    Vec3 aim_{};
    // S2.5: the head follows the partner's camera (look.h); SET_IK_TARGET each frame, checked once after 2 s.
    bool haveAim_ = false, lookAtYou_ = false;
    uint32_t lookSince_ = 0;
    int lookChecks_ = 0;
    void lookAround(Entity local);
    uint32_t aimOrder_ = 0;            // since when it aims (0: not)
    bool aimLogged_ = false;



    int aimLogs_ = 0;
    uint32_t lastApply_ = 0;
    bool borrowed_ = false;
    Vec3 home_{};
    bool parked_ = false;
    bool wasVisible_ = true, wasNoCollision_ = false;  // as the game had it, given back on F9
    int wasAlpha_ = 255;
    std::string adoptNote_;  // what the borrowed ped was like (for the log)
    std::string laterNote_;  // what became of a parked one 1.5 s on (for the log, taken once)
    uint32_t adoptedAt_ = 0;
    int rehidden_ = 0;
    bool reported_ = false;  // the game had it parked out of the world: it goes back there
    float homeHeading_ = 0;
    // S2.7 vitals & S5.6 hit-hook observation.
    VitalsState remoteVitals_{};
    bool haveVitals_ = false;
    int hitLogs_ = 0;
    uint32_t lastHitLogAt_ = 0;
};

}  // namespace luzlink::game
