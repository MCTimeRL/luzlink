// LuzLink core: S4.9 personal/garage vehicles & access control + S4.10 NPC carjacking handoff.
// Travels over reserved Ev::VehicleAction = 17 using sub-tags 15..18 (1..7 belong to S4.2/S4.3 in vehicles.h;
// 8..14 belong to S4.5/S4.6 in vehdetail.h). Pure core without game calls.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/wire.h"

namespace luzlink {

// Ev::VehicleAction (17) sub-tags 15..18 for S4.9 & S4.10.
enum class VehOwnerOp : uint8_t {
    CarjackStart = 15,       // thief -> S3.3 vehicle owner: pulling NPC driver out of shared vehicle
    CarjackAck = 16,         // owner -> thief: NPC driver ejected (with reaction) or denied with reason
    PersonalVehSync = 17,    // owner -> partner: declare/update active personal vehicle NetId + access policy
    PersonalVehDismiss = 18, // owner -> partner: personal vehicle dismissed / no longer active
};

enum class PersonalVehAccess : uint8_t {
    Everyone = 0,       // partner can drive and ride freely
    PassengerOnly = 1,  // partner can ride as passenger; driver seat (-1) & takeover blocked
    Locked = 2,         // vehicle doors locked for partner (cannot enter or steal)
};

enum class CarjackReaction : uint8_t {
    None = 0,
    Flee = 1,       // civilian driver runs away (TASK_FLEE_PED)
    Combat = 2,     // armed/aggressive NPC fights back (TASK_COMBAT_PED)
    CopCombat = 3,  // police driver / patrol car: fights back + triggers S3.4 wanted hook
};

enum class CarjackDenyReason : uint8_t {
    None = 0,
    NotOwned = 1,
    MissionPinned = 2,
    PlayerDriver = 3,
    PersonalLocked = 4,
    NoNpcDriver = 5,
    Busy = 6,
};

// VehOwnerEvent::flags bitmask.
constexpr uint8_t kVehOwnFlagDenied = 1u << 0;      // CarjackAck: request refused (param carries CarjackDenyReason)
constexpr uint8_t kVehOwnFlagReportCrime = 1u << 1; // CarjackAck: thief/host should notify S3.4 wanted system
constexpr uint8_t kVehOwnFlagValidMask = kVehOwnFlagDenied | kVehOwnFlagReportCrime;

// Fixed 16-byte wire event on Ev::VehicleAction = 17 (sub-tags 15..18).
struct VehOwnerEvent {
    VehOwnerOp op = VehOwnerOp::CarjackStart;
    uint8_t flags = 0;
    NetId vehId = 0;
    NetId driverId = 0;  // S3.1 NetId of the NPC driver if shared (0 if unshared local occupant)
    uint32_t seq = 0;
    uint8_t param = 0;   // PersonalVehAccess (on PersonalVehSync) or CarjackDenyReason (on denied CarjackAck)
    CarjackReaction reaction = CarjackReaction::None;
};

std::vector<uint8_t> encodeEvent(const VehOwnerEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, VehOwnerEvent& out);

const char* vehOwnerOpName(VehOwnerOp op);
const char* personalVehAccessName(PersonalVehAccess a, bool german = false);
const char* carjackReactionName(CarjackReaction r, bool german = false);
const char* carjackDenyReasonName(CarjackDenyReason r);

// S4.9: Local personal/garage vehicle snapshot (persisted in mods\Luz\LuzLink\personal-vehicle.ini).
struct PersonalVehRecord {
    uint64_t model = 0;
    uint32_t baseItem = 0;
    uint32_t presetHash = 0;
    uint8_t dirt = 0;
    int8_t windowTint = -1;
    uint32_t plateType = 0;
    std::string plateText;
    std::vector<uint32_t> modItems;

    bool valid() const { return model != 0; }
    Description toDescription() const;
    static PersonalVehRecord fromDescription(const Description& d);
    bool operator==(const PersonalVehRecord&) const = default;
};

// Bounds-checked key=value serialization for mods\Luz\LuzLink\personal-vehicle.ini.
std::string serializePersonalVehRecord(const PersonalVehRecord& rec);
bool parsePersonalVehRecord(const std::string& text, PersonalVehRecord& out);

struct VehOwnerConfig {
    bool personalEnabled = true;        // S4.9: mark & share player's own vehicle with highest priority
    bool bringOnJoin = true;            // S4.9: spawn saved personal vehicle beside guest after SkyCam join flight
    PersonalVehAccess defaultAccess = PersonalVehAccess::Everyone;
    bool carjackSync = true;            // S4.10: sync NPC carjacking & seamless S3.3 vehicle ownership transfer
    bool carjackWantedHook = true;      // S4.10: report stolen police / civilian carjacking to S3.4 wanted sync
    bool probe = false;                 // verbose diagnostic logging
    uint32_t carjackCooldownMs = 800;
    uint32_t carjackTimeoutMs = 4000;
    uint32_t yieldGraceMs = 4500;
};

// Owner-side vehicle/driver context supplied by the plugin (or test harness) when processing CarjackStart.
struct CarjackContext {
    bool known = false;
    bool mine = false;
    bool pinned = false;
    bool isPersonalVehicle = false;
    bool hasNpcDriver = false;
    bool driverIsPlayer = false;
    bool driverIsCop = false;
    bool driverArmed = false;
    bool vehicleIsPolice = false;
    NetId driverNetId = 0;
};

struct CarjackEjectOrder {
    NetId vehId = 0;
    NetId driverId = 0;
    CarjackReaction reaction = CarjackReaction::Flee;
    uint8_t crimeStars = 0;  // 0 = none, 1 = civilian theft, 2 = police vehicle theft
};

struct VehOwnerStats {
    uint32_t personalSyncSent = 0;
    uint32_t personalSyncRecv = 0;
    uint32_t personalSpawned = 0;
    uint32_t personalAccessBlocked = 0;
    uint32_t carjacksStarted = 0;
    uint32_t carjacksReceived = 0;
    uint32_t carjacksGranted = 0;
    uint32_t carjacksCompleted = 0;
    uint32_t carjacksDenied = 0;
    uint32_t carjacksTimedOut = 0;
    uint32_t npcDriversEjected = 0;
    uint32_t crimeHooksFired = 0;
};

struct VehOwnerDrain {
    std::vector<VehOwnerEvent> outgoing;
    std::vector<CarjackEjectOrder> ejectOrders;  // owner side: eject NPC driver + promote vehicle/ped + yield seat -1
    NetId requestOwnershipVeh = 0;               // thief side: owner acked carjack; immediately send S3.1 Life::Ask
    CarjackReaction thiefReaction = CarjackReaction::None;
    bool carjackDenied = false;
    NetId deniedVeh = 0;
    CarjackDenyReason denyReason = CarjackDenyReason::None;
    bool carjackTimedOut = false;
    bool peerPersonalChanged = false;
    NetId peerPersonalVeh = 0;
    PersonalVehAccess peerPersonalAccess = PersonalVehAccess::Everyone;
};

class VehOwnerSync {
public:
    void reset(uint32_t now);
    void configure(const VehOwnerConfig& cfg) { cfg_ = cfg; }
    const VehOwnerConfig& config() const { return cfg_; }
    const VehOwnerStats& stats() const { return stats_; }

    // S4.9: Local personal vehicle tracking & policy broadcast.
    void setLocalPersonalVehicle(NetId vehId, PersonalVehAccess access, uint32_t now);
    void setLocalAccess(PersonalVehAccess access, uint32_t now);
    void dismissLocalPersonalVehicle(uint32_t now);
    void recordPersonalSpawned() { stats_.personalSpawned++; }
    void recordAccessBlocked() { stats_.personalAccessBlocked++; }

    NetId localPersonalVeh() const { return localPersonalVeh_; }
    PersonalVehAccess localAccess() const { return localAccess_; }
    NetId peerPersonalVeh() const { return peerPersonalVeh_; }
    PersonalVehAccess peerPersonalAccess() const { return peerPersonalAccess_; }

    // Access checks used by plugin / SharedWorld / VehicleController.
    bool ownPersonalBlocksTakeover(NetId vehId) const {
        return cfg_.personalEnabled && vehId != 0 && vehId == localPersonalVeh_ &&
               localAccess_ != PersonalVehAccess::Everyone;
    }
    bool peerPersonalBlocksDriving(NetId vehId) const {
        return cfg_.personalEnabled && vehId != 0 && vehId == peerPersonalVeh_ &&
               peerPersonalAccess_ != PersonalVehAccess::Everyone;
    }
    bool peerPersonalLocked(NetId vehId) const {
        return cfg_.personalEnabled && vehId != 0 && vehId == peerPersonalVeh_ &&
               peerPersonalAccess_ == PersonalVehAccess::Locked;
    }

    // S4.10: Initiate NPC carjacking on a remote S3.1/S3.3 vehicle.
    bool startCarjack(NetId vehId, NetId driverId, uint32_t now);
    bool carjackInFlight() const { return activeJackVeh_ != 0; }
    NetId activeCarjackVeh() const { return activeJackVeh_; }

    // Owner side: true while a vehicle's driver seat is yielded for an approved carjack handoff.
    bool isCarjackYielding(NetId vehId, uint32_t now) const;
    // Clear active yield once ownership has moved away (or entity disappeared).
    void clearCarjackYield(NetId vehId) { yieldUntil_.erase(vehId); }

    // Process an incoming Ev::VehicleAction (sub-tags 15..18).
    void onEvent(const VehOwnerEvent& ev, const CarjackContext& ctx, uint32_t now);

    // Expire timers (wraparound-safe via timeDiff) and drain outgoing events & orders.
    VehOwnerDrain tick(uint32_t now);

private:
    VehOwnerConfig cfg_{};
    VehOwnerStats stats_{};
    VehOwnerDrain pending_{};

    NetId localPersonalVeh_ = 0;
    PersonalVehAccess localAccess_ = PersonalVehAccess::Everyone;
    NetId peerPersonalVeh_ = 0;
    PersonalVehAccess peerPersonalAccess_ = PersonalVehAccess::Everyone;

    uint32_t nextSeq_ = 1;
    NetId activeJackVeh_ = 0;
    uint32_t activeJackSeq_ = 0;
    uint32_t activeJackAt_ = 0;
    uint32_t lastJackAt_ = 0;
    bool haveLastJack_ = false;
    std::unordered_map<NetId, uint32_t> yieldUntil_;
};

}  // namespace luzlink
