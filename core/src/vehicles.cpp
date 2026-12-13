#include "luzlink/vehicles.h"

#include <algorithm>

#include "luzlink/events.h"
#include "luzlink/wire.h"

namespace luzlink {

BoardingStep Boarding::step(NetId target, int passenger, float speed, bool seated, uint32_t now) {
    if (seated || !target || passenger < 0 || passenger > kSeatMaxPassenger || !(speed < 3.f) ||
        (target == car && passenger == seat && now - started >= kTimeoutMs)) {
        *this = {};
        return seated ? BoardingStep::Arrived : BoardingStep::Warp;
    }
    if (target == car && passenger == seat) return BoardingStep::Wait;
    *this = {target, passenger, now};
    return BoardingStep::Start;
}

std::vector<uint8_t> encodeEvent(const RadioEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::VehicleAction));
    w.u8(kRadioTag);
    w.u16(e.car);
    w.u32(e.seq);
    w.u8(e.station);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& bytes, RadioEvent& out) {
    if (bytes.size() != 10 || eventKind(bytes) != static_cast<uint8_t>(Ev::VehicleAction) ||
        bytes[2] != kRadioTag) return false;
    Reader r(bytes.data() + 3, 7);
    RadioEvent e{r.u16(), r.u32(), r.u8()};
    if (!r.ok() || !r.atEnd() || !(e.car & 0x7fff) || !e.seq) return false;
    out = e;
    return true;
}

bool RadioSync::poll(NetId car, uint32_t now) {
    if (!car) {
        sampling = false;
        sent.car = 0;
        return false;
    }
    if (sampling && car == sent.car && now - sampled < 250) return false;
    sampling = true;
    sampled = now;
    return true;
}

bool RadioSync::change(NetId car, uint8_t station, uint32_t now) {
    if (!car || (sent.car == car && sent.station == station && now - posted < 3000)) return false;
    sent = {car, sent.seq == UINT32_MAX ? 1u : sent.seq + 1, station};
    posted = now;
    return true;
}

bool RadioSync::receive(const RadioEvent& e, uint32_t now) {
    if (!e.seq || !(e.car & 0x7fff) || (received.seq && timeDiff(e.seq, received.seq) <= 0)) return false;
    received = e;
    arrived = now;
    return true;
}

bool RadioSync::current(NetId car, uint32_t now) const {
    return car && received.car == car && now - arrived < 6500;
}

namespace {

bool validSeat(int8_t seat) { return seat >= kSeatDriver && seat <= kSeatMaxPassenger; }
bool validAltSeat(int8_t seat) { return seat >= kSeatNone && seat <= kSeatMaxPassenger; }

}  // namespace

std::vector<uint8_t> encodeEvent(const VehicleActionEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::VehicleAction));
    w.u8(static_cast<uint8_t>(e.kind));
    w.u8(static_cast<uint8_t>(e.flags & kVehActValidFlags));
    w.u16(e.netId);
    w.u32(e.seq);
    w.u8(static_cast<uint8_t>(e.seat));
    w.u8(static_cast<uint8_t>(e.altSeat));
    w.u8(static_cast<uint8_t>(e.reason));
    w.u8(0);  // reserved byte for forward compatibility
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, VehicleActionEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::VehicleAction)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t kindRaw = r.u8();
    const uint8_t flags = r.u8();
    const NetId netId = r.u16();
    const uint32_t seq = r.u32();
    const int8_t seat = static_cast<int8_t>(r.u8());
    const int8_t altSeat = static_cast<int8_t>(r.u8());
    const uint8_t reasonRaw = r.u8();
    const uint8_t reserved = r.u8();
    if (!r.ok() || !r.atEnd()) return false;

    if (kindRaw < static_cast<uint8_t>(VehicleActionKind::SeatClaim) ||
        kindRaw > static_cast<uint8_t>(VehicleActionKind::DriverSwapDeny))
        return false;
    if ((flags & ~kVehActValidFlags) != 0) return false;
    if (netId == 0) return false;
    if (reasonRaw > static_cast<uint8_t>(SeatDenyReason::SwapTimeout)) return false;
    if (reserved != 0) return false;

    const auto kind = static_cast<VehicleActionKind>(kindRaw);
    if (kind == VehicleActionKind::SeatRelease) {
        if (!validAltSeat(seat)) return false;
    } else if (kind == VehicleActionKind::SeatDeny || kind == VehicleActionKind::DriverSwapDeny) {
        if (!validAltSeat(seat)) return false;
    } else {
        if (!validSeat(seat)) return false;
    }
    if (!validAltSeat(altSeat)) return false;

    out.kind = kind;
    out.flags = flags;
    out.netId = netId;
    out.seq = seq;
    out.seat = seat;
    out.altSeat = altSeat;
    out.reason = static_cast<SeatDenyReason>(reasonRaw);
    return true;
}

const char* vehicleActionKindName(VehicleActionKind k) {
    switch (k) {
    case VehicleActionKind::SeatClaim: return "SeatClaim";
    case VehicleActionKind::SeatGrant: return "SeatGrant";
    case VehicleActionKind::SeatDeny: return "SeatDeny";
    case VehicleActionKind::SeatRelease: return "SeatRelease";
    case VehicleActionKind::DriverSwapAsk: return "DriverSwapAsk";
    case VehicleActionKind::DriverSwapAccept: return "DriverSwapAccept";
    case VehicleActionKind::DriverSwapDeny: return "DriverSwapDeny";
    default: return "?";
    }
}

const char* seatDenyReasonName(SeatDenyReason r) {
    switch (r) {
    case SeatDenyReason::None: return "None";
    case SeatDenyReason::VehicleUnknown: return "VehicleUnknown";
    case SeatDenyReason::SeatOccupied: return "SeatOccupied";
    case SeatDenyReason::DriverProtected: return "DriverProtected";
    case SeatDenyReason::Full: return "Full";
    case SeatDenyReason::Locked: return "Locked";
    case SeatDenyReason::SwapDeclined: return "SwapDeclined";
    case SeatDenyReason::SwapBusy: return "SwapBusy";
    case SeatDenyReason::SwapTimeout: return "SwapTimeout";
    default: return "?";
    }
}

const char* swapPhaseName(SwapPhase p, bool german) {
    switch (p) {
    case SwapPhase::Idle: return german ? "Bereit" : "Idle";
    case SwapPhase::Asking: return german ? "Anfrage gesendet" : "Asking";
    case SwapPhase::IncomingAsk: return german ? "Anfrage offen" : "Incoming";
    case SwapPhase::Executing: return german ? "Sitzwechsel läuft" : "Executing";
    default: return "?";
    }
}

uint16_t seatBit(int8_t seat) {
    if (!validSeat(seat)) return 0;
    return static_cast<uint16_t>(1u << static_cast<unsigned>(seat + 1));
}

bool isSeatOccupied(uint16_t occupiedMask, int8_t seat) {
    const uint16_t b = seatBit(seat);
    return b != 0 && (occupiedMask & b) != 0;
}

bool isDriverOccupied(uint16_t occupiedMask) { return (occupiedMask & seatBit(kSeatDriver)) != 0; }

int8_t pickFreePassengerSeat(uint16_t occupiedMask, int8_t maxPassengers, int8_t preferredSeat) {
    const int8_t cap = std::clamp<int8_t>(maxPassengers, 0, static_cast<int8_t>(kSeatMaxPassenger + 1));
    if (cap <= 0) return kSeatNone;
    if (preferredSeat >= 0 && preferredSeat < cap && !isSeatOccupied(occupiedMask, preferredSeat)) return preferredSeat;
    for (int8_t s = 0; s < cap; ++s) {
        if (!isSeatOccupied(occupiedMask, s)) return s;
    }
    return kSeatNone;
}

void VehicleSync::reset(uint32_t /*now*/) {
    stats_ = VehicleStats{};
    pending_ = VehicleDrain{};
    clearSwap();
    reservations_.clear();
    nextSeq_ = 1;
    lastClaimSeq_ = 0;
    lastClaimAt_ = 0;
    lastClaimVeh_ = 0;
    haveLastClaim_ = false;
    lastTakeoverAt_ = 0;
    lastTakeoverVeh_ = 0;
    haveLastTakeover_ = false;
}

void VehicleSync::clearSwap() { swap_ = SwapState{}; }

void VehicleSync::pruneReservations(uint32_t now) {
    for (auto it = reservations_.begin(); it != reservations_.end();) {
        if (timeDiff(now, it->second.expiresAt) >= 0) {
            it = reservations_.erase(it);
        } else {
            ++it;
        }
    }
    stats_.activeReservations = static_cast<uint32_t>(reservations_.size());
}

uint16_t VehicleSync::reservedMaskFor(NetId netId, uint32_t now) const {
    const auto it = reservations_.find(netId);
    if (it == reservations_.end()) return 0;
    if (timeDiff(now, it->second.expiresAt) >= 0) return 0;
    return seatBit(it->second.seat);
}

bool VehicleSync::requestPassengerSeat(NetId netId, uint16_t occupiedMask, int8_t maxPassengers, int8_t preferredSeat,
                                       uint32_t now, int8_t* chosenSeatOut) {
    if (netId == 0) return false;
    if (haveLastClaim_ && lastClaimVeh_ == netId && timeDiff(now, lastClaimAt_) < static_cast<int32_t>(cfg_.claimCooldownMs))
        return false;

    const int8_t target = pickFreePassengerSeat(occupiedMask, maxPassengers, preferredSeat < 0 ? 0 : preferredSeat);
    if (target < 0) return false;

    VehicleActionEvent ev;
    ev.kind = VehicleActionKind::SeatClaim;
    ev.flags = kVehActFallbackAny;
    ev.netId = netId;
    ev.seq = nextSeq_++;
    ev.seat = target;
    ev.altSeat = preferredSeat >= 0 ? preferredSeat : target;
    ev.reason = SeatDenyReason::None;
    pending_.outgoing.push_back(ev);

    stats_.claimsSent++;
    lastClaimSeq_ = ev.seq;
    lastClaimAt_ = now;
    lastClaimVeh_ = netId;
    haveLastClaim_ = true;
    if (chosenSeatOut) *chosenSeatOut = target;
    return true;
}

void VehicleSync::releaseSeat(NetId netId, int8_t seat, uint32_t /*now*/) {
    if (netId == 0) return;
    VehicleActionEvent ev;
    ev.kind = VehicleActionKind::SeatRelease;
    ev.netId = netId;
    ev.seq = nextSeq_++;
    ev.seat = validAltSeat(seat) ? seat : kSeatNone;
    ev.altSeat = kSeatNone;
    pending_.outgoing.push_back(ev);
    stats_.releasesSent++;
}

bool VehicleSync::canRequestDriverSwap(NetId netId, int8_t localSeat, int8_t peerSeat, bool pinned) const {
    if (netId == 0 || pinned) return false;
    if (swap_.phase != SwapPhase::Idle) return false;
    if (!validSeat(localSeat) || !validSeat(peerSeat) || localSeat == peerSeat) return false;
    // Exactly one of the two occupants must currently be the driver (-1).
    return (localSeat == kSeatDriver && peerSeat >= 0) || (peerSeat == kSeatDriver && localSeat >= 0);
}

bool VehicleSync::requestDriverSwap(NetId netId, int8_t localSeat, int8_t peerSeat, bool pinned, uint32_t now) {
    if (!canRequestDriverSwap(netId, localSeat, peerSeat, pinned)) return false;

    const uint32_t seq = nextSeq_++;
    const int8_t target = (localSeat == kSeatDriver) ? peerSeat : kSeatDriver;

    swap_.phase = SwapPhase::Asking;
    swap_.netId = netId;
    swap_.seq = seq;
    swap_.startedAt = now;
    swap_.localSeat = localSeat;
    swap_.peerSeat = peerSeat;
    swap_.targetSeat = target;
    swap_.becomeDriver = (target == kSeatDriver);

    VehicleActionEvent ev;
    ev.kind = VehicleActionKind::DriverSwapAsk;
    ev.flags = kVehActKeepEngine;
    ev.netId = netId;
    ev.seq = seq;
    ev.seat = target;        // seat the requester wants
    ev.altSeat = localSeat;  // seat the requester currently sits in
    pending_.outgoing.push_back(ev);
    stats_.swapsRequested++;
    return true;
}

bool VehicleSync::respondDriverSwap(bool accept, uint32_t now) {
    if (swap_.phase != SwapPhase::IncomingAsk) return false;

    VehicleActionEvent ev;
    ev.netId = swap_.netId;
    ev.seq = swap_.seq;
    ev.altSeat = swap_.localSeat;
    if (accept) {
        ev.kind = VehicleActionKind::DriverSwapAccept;
        ev.flags = kVehActKeepEngine;
        ev.seat = swap_.targetSeat;  // seat we (responder) move into
        ev.reason = SeatDenyReason::None;
        pending_.outgoing.push_back(ev);

        swap_.phase = SwapPhase::Executing;
        swap_.startedAt = now;
        pending_.swapExecute = true;
        pending_.swapBecomeDriver = swap_.becomeDriver;
        pending_.swapExecVehicle = swap_.netId;
        pending_.swapTargetSeat = swap_.targetSeat;
        stats_.swapsAccepted++;
    } else {
        ev.kind = VehicleActionKind::DriverSwapDeny;
        ev.seat = kSeatNone;
        ev.reason = SeatDenyReason::SwapDeclined;
        pending_.outgoing.push_back(ev);
        stats_.swapsDenied++;
        clearSwap();
    }
    return true;
}

bool VehicleSync::shouldRequestDriverTakeover(NetId netId, int8_t localSeat, bool isMine, bool pinned,
                                              bool askingAlready, uint32_t now) {
    if (!cfg_.autoTakeover || netId == 0 || isMine || pinned || askingAlready) return false;
    if (localSeat != kSeatDriver) return false;
    if (haveLastTakeover_ && lastTakeoverVeh_ == netId &&
        timeDiff(now, lastTakeoverAt_) < static_cast<int32_t>(cfg_.takeoverCooldownMs))
        return false;
    lastTakeoverAt_ = now;
    lastTakeoverVeh_ = netId;
    haveLastTakeover_ = true;
    stats_.takeoversRequested++;
    return true;
}

void VehicleSync::notifySwapSettled(NetId netId, int8_t localSeat, int8_t peerSeat, bool isMine, uint32_t /*now*/) {
    if (swap_.phase != SwapPhase::Executing || swap_.netId != netId) return;
    const bool seatsMatch = (localSeat == swap_.targetSeat) &&
                            (swap_.becomeDriver ? (peerSeat != kSeatDriver) : (peerSeat == kSeatDriver));
    const bool ownerMatch = swap_.becomeDriver ? isMine : !isMine;
    if (seatsMatch && ownerMatch) {
        stats_.swapsCompleted++;
        pending_.swapCompleted = true;
        clearSwap();
    }
}

void VehicleSync::onEvent(const VehicleActionEvent& ev, const VehicleSnapshot& snap, uint32_t now) {
    pruneReservations(now);

    switch (ev.kind) {
    case VehicleActionKind::SeatClaim: {
        stats_.claimsReceived++;
        auto replyDeny = [&](SeatDenyReason r) {
            VehicleActionEvent d;
            d.kind = VehicleActionKind::SeatDeny;
            d.netId = ev.netId;
            d.seq = ev.seq;
            d.seat = kSeatNone;
            d.altSeat = ev.seat;
            d.reason = r;
            pending_.outgoing.push_back(d);
            stats_.deniesSent++;
            if (r == SeatDenyReason::DriverProtected) stats_.driverProtectedDenies++;
        };

        if (!snap.known || !snap.mine) {
            replyDeny(SeatDenyReason::VehicleUnknown);
            return;
        }
        if (snap.locked) {
            replyDeny(SeatDenyReason::Locked);
            return;
        }

        // Strict S4.2 rule: never allow claiming the driver seat (-1) while it is occupied.
        if (ev.seat == kSeatDriver) {
            if (isDriverOccupied(snap.occupiedMask) || snap.localSeat == kSeatDriver) {
                replyDeny(SeatDenyReason::DriverProtected);
                return;
            }
            // Empty driver seat: grant directly (S4.3 ownership transfer follows once seated).
            reservations_[ev.netId] = {kSeatDriver, ev.seq, now + cfg_.reservationTtlMs};
            stats_.activeReservations = static_cast<uint32_t>(reservations_.size());
            VehicleActionEvent g;
            g.kind = VehicleActionKind::SeatGrant;
            g.netId = ev.netId;
            g.seq = ev.seq;
            g.seat = kSeatDriver;
            g.altSeat = ev.seat;
            pending_.outgoing.push_back(g);
            stats_.grantsSent++;
            return;
        }

        // Passenger seat claim: combine live seat mask + any non-matching active reservation.
        uint16_t mask = snap.occupiedMask;
        if (snap.localSeat >= kSeatDriver) mask |= seatBit(snap.localSeat);
        const auto rit = reservations_.find(ev.netId);
        if (rit != reservations_.end() && rit->second.seq != ev.seq) mask |= seatBit(rit->second.seat);

        const int8_t cap = std::clamp<int8_t>(snap.maxPassengers, 0, static_cast<int8_t>(kSeatMaxPassenger + 1));
        int8_t granted = kSeatNone;
        if (ev.seat >= 0 && ev.seat < cap && !isSeatOccupied(mask, ev.seat)) {
            granted = ev.seat;
        } else if ((ev.flags & kVehActFallbackAny) != 0) {
            granted = pickFreePassengerSeat(mask, cap, 0);
        }

        if (granted < 0) {
            const bool anyFree = pickFreePassengerSeat(mask, cap, 0) >= 0;
            replyDeny(anyFree ? SeatDenyReason::SeatOccupied : SeatDenyReason::Full);
            return;
        }

        reservations_[ev.netId] = {granted, ev.seq, now + cfg_.reservationTtlMs};
        stats_.activeReservations = static_cast<uint32_t>(reservations_.size());

        VehicleActionEvent g;
        g.kind = VehicleActionKind::SeatGrant;
        g.netId = ev.netId;
        g.seq = ev.seq;
        g.seat = granted;
        g.altSeat = ev.seat;
        pending_.outgoing.push_back(g);
        stats_.grantsSent++;
        return;
    }

    case VehicleActionKind::SeatGrant: {
        if (!haveLastClaim_ || ev.netId != lastClaimVeh_ || !lastClaimSeq_ || ev.seq != lastClaimSeq_ ||
            ev.seat < 0 || ev.seat > kSeatMaxPassenger || now - lastClaimAt_ >= cfg_.reservationTtlMs) return;
        lastClaimSeq_ = 0;
        stats_.grantsReceived++;
        pending_.seatGranted = true;
        pending_.grantedVehicle = ev.netId;
        pending_.grantedSeat = ev.seat;
        return;
    }

    case VehicleActionKind::SeatDeny: {
        if (ev.netId == lastClaimVeh_ && ev.seq == lastClaimSeq_) lastClaimSeq_ = 0;
        stats_.deniesReceived++;
        if (ev.reason == SeatDenyReason::DriverProtected) stats_.driverProtectedDenies++;
        pending_.seatDenied = true;
        pending_.deniedVehicle = ev.netId;
        pending_.denyReason = ev.reason;
        return;
    }

    case VehicleActionKind::SeatRelease: {
        stats_.releasesReceived++;
        const auto it = reservations_.find(ev.netId);
        if (it != reservations_.end() && (ev.seat == kSeatNone || it->second.seat == ev.seat)) {
            reservations_.erase(it);
            stats_.activeReservations = static_cast<uint32_t>(reservations_.size());
        }
        return;
    }

    case VehicleActionKind::DriverSwapAsk: {
        auto replySwapDeny = [&](SeatDenyReason r) {
            VehicleActionEvent d;
            d.kind = VehicleActionKind::DriverSwapDeny;
            d.netId = ev.netId;
            d.seq = ev.seq;
            d.seat = kSeatNone;
            d.altSeat = ev.altSeat;
            d.reason = r;
            pending_.outgoing.push_back(d);
            stats_.swapsDenied++;
        };

        if (!snap.known || snap.pinned) {
            replySwapDeny(SeatDenyReason::VehicleUnknown);
            return;
        }
        if (swap_.phase != SwapPhase::Idle) {
            // Tie-breaker: if both sides sent DriverSwapAsk simultaneously for the same vehicle, the current vehicle
            // owner's request takes precedence, or if not applicable deny as busy.
            replySwapDeny(SeatDenyReason::SwapBusy);
            return;
        }

        // Validate that both occupants sit in this vehicle and one of them is the driver (-1).
        const int8_t peerCurrent = validSeat(ev.altSeat) ? ev.altSeat : snap.peerSeat;
        if (!validSeat(snap.localSeat) || !validSeat(peerCurrent) || snap.localSeat == peerCurrent) {
            replySwapDeny(SeatDenyReason::SeatOccupied);
            return;
        }
        const bool validPair = (snap.localSeat == kSeatDriver && peerCurrent >= 0) ||
                               (peerCurrent == kSeatDriver && snap.localSeat >= 0);
        if (!validPair) {
            replySwapDeny(SeatDenyReason::SeatOccupied);
            return;
        }

        // Our target seat is where the partner currently sits; partner moves into our current seat.
        const int8_t ourTarget = peerCurrent;
        const bool weBecomeDriver = (ourTarget == kSeatDriver);

        swap_.netId = ev.netId;
        swap_.seq = ev.seq;
        swap_.startedAt = now;
        swap_.localSeat = snap.localSeat;
        swap_.peerSeat = peerCurrent;
        swap_.targetSeat = ourTarget;
        swap_.becomeDriver = weBecomeDriver;

        if (cfg_.autoAcceptSwap) {
            swap_.phase = SwapPhase::Executing;
            VehicleActionEvent acc;
            acc.kind = VehicleActionKind::DriverSwapAccept;
            acc.flags = kVehActAutoAccepted | kVehActKeepEngine;
            acc.netId = ev.netId;
            acc.seq = ev.seq;
            acc.seat = ourTarget;
            acc.altSeat = snap.localSeat;
            pending_.outgoing.push_back(acc);

            pending_.swapExecute = true;
            pending_.swapBecomeDriver = weBecomeDriver;
            pending_.swapExecVehicle = ev.netId;
            pending_.swapTargetSeat = ourTarget;
            stats_.swapsAccepted++;
        } else {
            swap_.phase = SwapPhase::IncomingAsk;
            pending_.swapIncoming = true;
            pending_.swapIncomingVehicle = ev.netId;
            pending_.swapIncomingPeerSeat = peerCurrent;
        }
        return;
    }

    case VehicleActionKind::DriverSwapAccept: {
        if (swap_.phase != SwapPhase::Asking || swap_.netId != ev.netId || swap_.seq != ev.seq) return;
        swap_.phase = SwapPhase::Executing;
        swap_.startedAt = now;
        pending_.swapExecute = true;
        pending_.swapBecomeDriver = swap_.becomeDriver;
        pending_.swapExecVehicle = swap_.netId;
        pending_.swapTargetSeat = swap_.targetSeat;
        stats_.swapsAccepted++;
        return;
    }

    case VehicleActionKind::DriverSwapDeny: {
        if ((swap_.phase == SwapPhase::Asking || swap_.phase == SwapPhase::IncomingAsk) &&
            swap_.netId == ev.netId && swap_.seq == ev.seq) {
            stats_.swapsDenied++;
            pending_.swapFailed = true;
            pending_.swapFailReason = ev.reason == SeatDenyReason::None ? SeatDenyReason::SwapDeclined : ev.reason;
            clearSwap();
        }
        return;
    }
    }
}

VehicleDrain VehicleSync::tick(uint32_t now) {
    pruneReservations(now);

    if (swap_.phase == SwapPhase::Asking || swap_.phase == SwapPhase::IncomingAsk) {
        if (timeDiff(now, swap_.startedAt) >= static_cast<int32_t>(cfg_.swapTimeoutMs)) {
            if (swap_.phase == SwapPhase::IncomingAsk) {
                VehicleActionEvent d;
                d.kind = VehicleActionKind::DriverSwapDeny;
                d.netId = swap_.netId;
                d.seq = swap_.seq;
                d.seat = kSeatNone;
                d.altSeat = swap_.localSeat;
                d.reason = SeatDenyReason::SwapTimeout;
                pending_.outgoing.push_back(d);
            }
            stats_.swapsTimedOut++;
            pending_.swapFailed = true;
            pending_.swapFailReason = SeatDenyReason::SwapTimeout;
            clearSwap();
        }
    } else if (swap_.phase == SwapPhase::Executing) {
        if (timeDiff(now, swap_.startedAt) >= static_cast<int32_t>(cfg_.swapExecuteGraceMs)) {
            stats_.swapsTimedOut++;
            pending_.swapFailed = true;
            pending_.swapFailReason = SeatDenyReason::SwapTimeout;
            clearSwap();
        }
    }

    VehicleDrain out = std::move(pending_);
    pending_ = VehicleDrain{};
    return out;
}

}  // namespace luzlink
