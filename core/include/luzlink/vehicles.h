// LuzLink core: S4.2 passenger seat arbitration and S4.3 driver swap / ownership handoff (Ev::VehicleAction = 17).
// Pure core without game calls: used by the plugin, fakepeer and offline tests (coretest).
#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "luzlink/entities.h"

namespace luzlink {

constexpr int8_t kSeatDriver = -1;
constexpr int8_t kSeatNone = -2;
constexpr int8_t kSeatMaxPassenger = 14;

enum class BoardingStep { Start, Wait, Warp, Arrived };
struct Boarding {
    static constexpr uint32_t kTimeoutMs = 6000;  // OV-24: allow full walk + door-open on low sports cars
    NetId car = 0;
    int seat = kSeatNone;
    uint32_t started = 0;
    BoardingStep step(NetId target, int passenger, float speed, bool seated, uint32_t now);
};

constexpr uint8_t kRadioTag = 19;
struct RadioEvent {
    NetId car = 0;
    uint32_t seq = 0;
    uint8_t station = 255;  // 255: no station
};
std::vector<uint8_t> encodeEvent(const RadioEvent& e);
bool decodeEvent(const std::vector<uint8_t>& bytes, RadioEvent& out);

struct RadioSync {
    RadioEvent sent{}, received{};
    uint32_t sampled = 0, posted = 0, arrived = 0;
    bool sampling = false;
    bool poll(NetId driverCar, uint32_t now);
    bool change(NetId car, uint8_t station, uint32_t now);
    bool receive(const RadioEvent& e, uint32_t now);
    bool current(NetId passengerCar, uint32_t now) const;
};

// Sub-tags 8..18 belong to vehicle details and ownership.
enum class VehicleActionKind : uint8_t {
    SeatClaim = 1,         // requester -> vehicle owner: reserve a passenger seat
    SeatGrant = 2,         // vehicle owner -> requester: reservation confirmed for `seat`
    SeatDeny = 3,          // vehicle owner -> requester: reservation refused with `reason`
    SeatRelease = 4,       // passenger -> vehicle owner: passenger left or cancelled boarding
    DriverSwapAsk = 5,     // either occupant -> partner in same vehicle: ask to swap driver/passenger seats
    DriverSwapAccept = 6,  // partner -> requester: accept swap and begin seat/ownership handoff
    DriverSwapDeny = 7,    // partner -> requester: decline or cancel swap with `reason`
};

enum class SeatDenyReason : uint8_t {
    None = 0,
    VehicleUnknown = 1,
    SeatOccupied = 2,
    DriverProtected = 3,
    Full = 4,
    Locked = 5,
    SwapDeclined = 6,
    SwapBusy = 7,
    SwapTimeout = 8,
};

// VehicleActionEvent::flags bitmask.
constexpr uint8_t kVehActFallbackAny = 1u << 0;   // SeatClaim: owner may assign any other free passenger seat
constexpr uint8_t kVehActAutoAccepted = 1u << 1;  // DriverSwapAccept: partner auto-accepted via [vehicles] auto_swap=1
constexpr uint8_t kVehActKeepEngine = 1u << 2;    // DriverSwapAccept: preserve running engine during ownership handoff
constexpr uint8_t kVehActValidFlags = kVehActFallbackAny | kVehActAutoAccepted | kVehActKeepEngine;

struct VehicleActionEvent {
    VehicleActionKind kind = VehicleActionKind::SeatClaim;
    uint8_t flags = 0;
    NetId netId = 0;
    uint32_t seq = 0;
    int8_t seat = kSeatNone;     // target seat (-1..14, or kSeatNone for wildcard SeatRelease)
    int8_t altSeat = kSeatNone;  // requester's current seat (for DriverSwap*) or preferred seat hint
    SeatDenyReason reason = SeatDenyReason::None;
};

std::vector<uint8_t> encodeEvent(const VehicleActionEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, VehicleActionEvent& out);

const char* vehicleActionKindName(VehicleActionKind k);
const char* seatDenyReasonName(SeatDenyReason r);

// Bitmask helpers matching EntityFrame::seats (bit 0 = seat -1 driver, bit 1 = seat 0 front passenger, ..., bit 15 = seat 14).
uint16_t seatBit(int8_t seat);
bool isSeatOccupied(uint16_t occupiedMask, int8_t seat);
bool isDriverOccupied(uint16_t occupiedMask);
// Picks the preferred free passenger seat (0..maxPassengers-1), or the lowest free passenger seat. Returns kSeatNone if full.
int8_t pickFreePassengerSeat(uint16_t occupiedMask, int8_t maxPassengers, int8_t preferredSeat = 0);

enum class SwapPhase : uint8_t {
    Idle = 0,
    Asking = 1,       // local player asked partner to swap and awaits Accept/Deny
    IncomingAsk = 2,  // partner asked local player to swap (manual response pending)
    Executing = 3,    // both agreed; moving seats and transferring S3.1 ownership
};

const char* swapPhaseName(SwapPhase p, bool german = false);

struct VehicleConfig {
    bool passengerRedirect = true;   // S4.2: redirect Enter on partner-driven shared car to free passenger seat
    bool autoTakeover = true;        // S4.3: take S3.1 ownership when sitting into an empty driver seat
    bool autoAcceptSwap = true;      // S4.3: auto-accept incoming cooperative driver swap requests
    bool drivebySync = true;         // S4.2: sync passenger/driver gunfire ignoring the shared vehicle
    bool probe = false;              // verbose diagnostic logging for vehicle seat/swap transitions
    uint32_t reservationTtlMs = 5000;
    uint32_t swapTimeoutMs = 8000;
    uint32_t takeoverCooldownMs = 1000;
    uint32_t claimCooldownMs = 400;
    uint32_t swapExecuteGraceMs = 4000;
};

// Local vehicle state supplied by the plugin (or test harness) when processing an incoming VehicleActionEvent.
struct VehicleSnapshot {
    bool known = false;
    bool mine = false;
    bool pinned = false;
    bool locked = false;
    uint16_t occupiedMask = 0;
    int8_t maxPassengers = 3;
    int8_t localSeat = kSeatNone;
    int8_t peerSeat = kSeatNone;
};

struct VehicleStats {
    uint32_t claimsSent = 0;
    uint32_t claimsReceived = 0;
    uint32_t grantsSent = 0;
    uint32_t grantsReceived = 0;
    uint32_t deniesSent = 0;
    uint32_t deniesReceived = 0;
    uint32_t driverProtectedDenies = 0;
    uint32_t releasesSent = 0;
    uint32_t releasesReceived = 0;
    uint32_t swapsRequested = 0;
    uint32_t swapsAccepted = 0;
    uint32_t swapsDenied = 0;
    uint32_t swapsCompleted = 0;
    uint32_t swapsTimedOut = 0;
    uint32_t takeoversRequested = 0;
    uint32_t radioSent = 0, radioReceived = 0, radioApplied = 0;
    uint32_t redirectsTriggered = 0;
    uint32_t drivebyShots = 0;
    uint32_t activeReservations = 0;
};

struct VehicleDrain {
    std::vector<VehicleActionEvent> outgoing;
    bool seatGranted = false;
    NetId grantedVehicle = 0;
    int8_t grantedSeat = kSeatNone;

    bool seatDenied = false;
    NetId deniedVehicle = 0;
    SeatDenyReason denyReason = SeatDenyReason::None;

    bool swapIncoming = false;
    NetId swapIncomingVehicle = 0;
    int8_t swapIncomingPeerSeat = kSeatNone;

    bool swapExecute = false;
    bool swapBecomeDriver = false;
    NetId swapExecVehicle = 0;
    int8_t swapTargetSeat = kSeatNone;

    bool swapFailed = false;
    SeatDenyReason swapFailReason = SeatDenyReason::None;

    bool swapCompleted = false;
};

class VehicleSync {
public:
    void reset(uint32_t now);
    void configure(const VehicleConfig& cfg) { cfg_ = cfg; }
    const VehicleConfig& config() const { return cfg_; }
    const VehicleStats& stats() const { return stats_; }

    SwapPhase swapPhase() const { return swap_.phase; }
    NetId swapVehicle() const { return swap_.netId; }
    bool swapBecomingDriver() const { return swap_.becomeDriver; }
    int8_t swapTargetSeat() const { return swap_.targetSeat; }
    bool swapAllowsOwnershipTransfer(NetId netId) const {
        return swap_.phase == SwapPhase::Executing && swap_.netId == netId && !swap_.becomeDriver;
    }

    // S4.2: Request a free passenger seat on a remote shared vehicle. Returns false if full or rate-limited.
    bool requestPassengerSeat(NetId netId, uint16_t occupiedMask, int8_t maxPassengers, int8_t preferredSeat,
                              uint32_t now, int8_t* chosenSeatOut = nullptr);
    // S4.2: Release a previously claimed/occupied passenger seat on a remote shared vehicle.
    void releaseSeat(NetId netId, int8_t seat, uint32_t now);
    // Active remote seat reservations held by this peer as vehicle owner (bitmask matching EntityFrame::seats).
    uint16_t reservedMaskFor(NetId netId, uint32_t now) const;

    // S4.3: Check whether a cooperative driver<->passenger swap is valid right now.
    bool canRequestDriverSwap(NetId netId, int8_t localSeat, int8_t peerSeat, bool pinned) const;
    // S4.3: Initiate a cooperative driver<->passenger swap while both players occupy the same shared vehicle.
    bool requestDriverSwap(NetId netId, int8_t localSeat, int8_t peerSeat, bool pinned, uint32_t now);
    // S4.3: Accept or decline a pending incoming driver swap request.
    bool respondDriverSwap(bool accept, uint32_t now);
    // S4.3: Rate-limited gate for taking ownership when sitting into an empty driver seat (-1).
    bool shouldRequestDriverTakeover(NetId netId, int8_t localSeat, bool isMine, bool pinned, bool askingAlready,
                                     uint32_t now);
    // S4.3: Advance/finish an Executing swap once both seats and vehicle ownership match the agreed swap.
    void notifySwapSettled(NetId netId, int8_t localSeat, int8_t peerSeat, bool isMine, uint32_t now);

    // Handle an incoming decoded Ev::VehicleAction event.
    void onEvent(const VehicleActionEvent& ev, const VehicleSnapshot& snap, uint32_t now);

    // Advance timers (reservation TTL, swap timeouts) and drain queued outgoing events and UI/game notifications.
    VehicleDrain tick(uint32_t now);

    void recordRedirect() { stats_.redirectsTriggered++; }
    void recordDrivebyShot() { stats_.drivebyShots++; }

private:
    struct Reservation {
        int8_t seat = kSeatNone;
        uint32_t seq = 0;
        uint32_t expiresAt = 0;
    };

    struct SwapState {
        SwapPhase phase = SwapPhase::Idle;
        NetId netId = 0;
        uint32_t seq = 0;
        uint32_t startedAt = 0;
        int8_t localSeat = kSeatNone;
        int8_t peerSeat = kSeatNone;
        int8_t targetSeat = kSeatNone;
        bool becomeDriver = false;
    };

    void pruneReservations(uint32_t now);
    void clearSwap();

    VehicleConfig cfg_{};
    VehicleStats stats_{};
    VehicleDrain pending_{};
    SwapState swap_{};
    std::unordered_map<NetId, Reservation> reservations_;  // remote passenger seat reservations on vehicles we own
    uint32_t nextSeq_ = 1;
    uint32_t lastClaimSeq_ = 0;
    uint32_t lastClaimAt_ = 0;
    NetId lastClaimVeh_ = 0;
    bool haveLastClaim_ = false;
    uint32_t lastTakeoverAt_ = 0;
    NetId lastTakeoverVeh_ = 0;
    bool haveLastTakeover_ = false;
};

}  // namespace luzlink
