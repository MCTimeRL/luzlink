#include "luzlink/companion.h"

#include <algorithm>
#include <cmath>

namespace luzlink {

namespace {

constexpr float kEyeHeightM = 1.62f;
constexpr float kWalkSpeed = 1.6f;
constexpr float kRunSpeed = 4.5f;
constexpr float kSprintSpeed = 7.2f;
constexpr float kSwimSpeed = 3.0f;
constexpr float kReviveDistM = 2.2f;
constexpr int8_t kFrontPassengerSeat = 0;
constexpr uint32_t kDefaultAssistWeapon = 0x1B06D571u;  // Pistol fallback when peer has unarmed/0

}  // namespace

const char* companionStateName(CompanionState s) {
    switch (s) {
    case CompanionState::Uninitialized: return "init";
    case CompanionState::Idle: return "idle";
    case CompanionState::Following: return "follow";
    case CompanionState::ApproachingVehicle: return "approach_veh";
    case CompanionState::RidingPassenger: return "riding";
    case CompanionState::ExitingVehicle: return "exit_veh";
    case CompanionState::RevivingPeer: return "reviving";
    default: return "?";
    }
}

void CompanionBrain::configure(const CompanionConfig& cfg) {
    cfg_ = cfg;
    cfg_.leashM = std::clamp(cfg_.leashM, 5.f, 150.f);
    cfg_.stopFollowM = std::clamp(cfg_.stopFollowM, 1.8f, cfg_.leashM * 0.5f);
    cfg_.walkSlowdownM = std::max(cfg_.walkSlowdownM, cfg_.stopFollowM + 1.5f);
    cfg_.runMaxM = std::max(cfg_.runMaxM, cfg_.leashM + 4.f);
    cfg_.breadcrumbStepM = std::clamp(cfg_.breadcrumbStepM, 0.5f, 5.f);
    cfg_.emergencyCatchupM = std::max(cfg_.emergencyCatchupM, 60.f);
}

void CompanionBrain::reset() {
    state_ = CompanionState::Uninitialized;
    stats_ = {};
    pos_ = {};
    vel_ = {};
    heading_ = 0.f;
    move_ = Move::Still;
    lastTickMs_ = 0;
    lastCombatEmitMs_ = 0;
    lastAssistShotMs_ = 0;
    assistShotCount_ = 0;
    havePeer_ = false;
    peerPos_ = {};
    peerVel_ = {};
    peerHeading_ = 0.f;
    peerMove_ = Move::Still;
    peerInSharedVeh_ = false;
    peerVehId_ = 0;
    peerAiming_ = false;
    peerShooting_ = false;
    peerLastShots_ = 0;
    peerWeapon_ = 0;
    peerAimPoint_ = {};
    peerCombatAtMs_ = 0;
    crumbs_.clear();
    vehSeq_ = 0;
    targetVehId_ = 0;
    ridingVehId_ = 0;
    ridingSeat_ = kSeatNone;
    driverSwapHeld_ = false;
    holdPosition_ = false;
    holdHands_ = false;
    kissUntilMs_ = 0;
    callOverActive_ = false;
    lastClaimSentMs_ = 0;
    claimBlockedUntilMs_ = 0;
    peerExitedVehAtMs_ = 0;
    downSeq_ = 0;
    peerDowned_ = false;
    peerDownedSeq_ = 0;
    peerDownedPos_ = {};
    reviveSentStart_ = false;
    reviveStartedAtMs_ = 0;
    presSeq_ = 0;
    peerInteriorId_ = 0;
    peerRoomKey_ = 0;
    localInteriorId_ = 0;
    localRoomKey_ = 0;
}

float CompanionBrain::dist2D(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

float CompanionBrain::dist3D(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

Vec3 CompanionBrain::rightOf(float heading, float side) {
    return Vec3{std::cos(heading) * side, std::sin(heading) * side, 0.f};
}

float CompanionBrain::headingTo(Vec3 from, Vec3 to, float fallback) {
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (dx * dx + dy * dy < 1e-4f) return fallback;
    // GTA heading: 0 = +Y (North), +pi/2 = -X (West), -pi/2 = +X (East).
    return std::atan2(-dx, dy);
}

float CompanionBrain::turnTowards(float cur, float target, float maxStepRad) {
    const float diff = wrapAngle(target - cur);
    if (std::fabs(diff) <= maxStepRad) return target;
    return wrapAngle(cur + (diff > 0.f ? maxStepRad : -maxStepRad));
}

void CompanionBrain::setHold(bool hold) {
    holdPosition_ = hold;
    if (holdPosition_) {
        holdHands_ = false;
        callOverActive_ = false;
    }
    if (holdPosition_ && (state_ == CompanionState::Following || state_ == CompanionState::ApproachingVehicle)) {
        state_ = CompanionState::Idle;
        vel_ = {};
        move_ = Move::Still;
        crumbs_.clear();
    }
}

void CompanionBrain::setHoldHands(bool on) {
    holdHands_ = on;
    if (holdHands_) {
        holdPosition_ = false;
        callOverActive_ = false;
    }
}

void CompanionBrain::triggerKiss(uint32_t now) {
    holdPosition_ = false;
    callOverActive_ = false;
    const uint32_t end = now + 2400u;
    kissUntilMs_ = end ? end : 1u;
}

void CompanionBrain::callOver() {
    holdPosition_ = false;
    holdHands_ = false;
    callOverActive_ = true;
}

void CompanionBrain::recordBreadcrumb(Vec3 p) {
    if (!crumbs_.empty()) {
        const float step = dist3D(crumbs_.back(), p);
        if (step < cfg_.breadcrumbStepM) return;
        if (step > 40.f) crumbs_.clear();  // Peer teleported; start a clean walkable trail.
    }
    crumbs_.push_back(p);
    while (crumbs_.size() > kMaxBreadcrumbs) crumbs_.pop_front();
}

void CompanionBrain::onPeerPed(const PedState& ps, uint32_t now) {
    if (!havePeer_) {
        havePeer_ = true;
        pos_ = ps.pos + rightOf(ps.heading, cfg_.initialSideM);
        heading_ = headingTo(pos_, ps.pos, ps.heading);
        state_ = CompanionState::Idle;
        lastTickMs_ = now;
    }
    peerPos_ = ps.pos;
    peerVel_ = ps.vel;
    peerHeading_ = ps.heading;
    peerMove_ = ps.move;
    peerInSharedVeh_ = (ps.move == Move::Vehicle && ps.sharedVehicle && ps.vehicle != 0);
    peerVehId_ = peerInSharedVeh_ ? ps.vehicle : 0;

    if (ps.move != Move::Vehicle) {
        recordBreadcrumb(ps.pos);
    } else if (state_ == CompanionState::RidingPassenger) {
        crumbs_.clear();
    }
}

void CompanionBrain::onPeerCombat(const CombatState& cs, uint32_t now) {
    peerAiming_ = (cs.flags & kAiming) != 0;
    peerShooting_ = (cs.shots != peerLastShots_);
    peerLastShots_ = cs.shots;
    peerWeapon_ = cs.weapon;
    peerAimPoint_ = cs.aim;
    peerCombatAtMs_ = now ? now : 1u;
}

void CompanionBrain::onVehicleAction(const VehicleActionEvent& va, uint32_t now, CompanionOutput& out) {
    if (va.kind == VehicleActionKind::SeatGrant) {
        if (va.netId != 0 && (va.netId == targetVehId_ || va.netId == peerVehId_)) {
            ridingVehId_ = va.netId;
            ridingSeat_ = va.seat >= kSeatDriver ? va.seat : kFrontPassengerSeat;
            targetVehId_ = 0;
            driverSwapHeld_ = false;
            peerExitedVehAtMs_ = 0;
            state_ = CompanionState::RidingPassenger;
            crumbs_.clear();
            stats_.ridesJoined++;
        }
    } else if (va.kind == VehicleActionKind::SeatDeny) {
        if (va.netId == targetVehId_ || targetVehId_ == 0) {
            stats_.seatDenies++;
            claimBlockedUntilMs_ = now + 2500u;
            if (state_ == CompanionState::ApproachingVehicle) state_ = CompanionState::Idle;
        }
    } else if (va.kind == VehicleActionKind::DriverSwapAsk) {
        if (state_ == CompanionState::RidingPassenger && va.netId == ridingVehId_) {
            VehicleActionEvent accept;
            accept.kind = VehicleActionKind::DriverSwapAccept;
            accept.netId = ridingVehId_;
            accept.seq = va.seq;
            accept.seat = kSeatDriver;
            out.vehicleActions.push_back(accept);
            ridingSeat_ = kSeatDriver;
            driverSwapHeld_ = true;
            stats_.driverSwapsAccepted++;
        }
    }
}

void CompanionBrain::onDownedEvent(const DownedEvent& ev, uint32_t) {
    if (ev.op == DownedOp::Downed) {
        peerDowned_ = true;
        peerDownedSeq_ = ev.seq;
        peerDownedPos_ = ev.pos;
        reviveSentStart_ = false;
        reviveStartedAtMs_ = 0;
    } else if (ev.op == DownedOp::ReviveComplete || ev.op == DownedOp::GiveUp || ev.op == DownedOp::Respawn ||
               ev.op == DownedOp::BothDownRespawn) {
        peerDowned_ = false;
        reviveSentStart_ = false;
        reviveStartedAtMs_ = 0;
        if (state_ == CompanionState::RevivingPeer) state_ = CompanionState::Idle;
    }
}

void CompanionBrain::onPresenceEvent(const PresenceEvent& ev, uint32_t) {
    if (ev.op == PresenceOp::InteriorEnter || ev.op == PresenceOp::InteriorRoomChange) {
        peerInteriorId_ = ev.interiorId;
        peerRoomKey_ = ev.roomKey;
    } else if (ev.op == PresenceOp::InteriorExit) {
        peerInteriorId_ = 0;
        peerRoomKey_ = 0;
    }
}

void CompanionBrain::stepToward(Vec3 target, float speedMps, float dt, Move moveKind, bool updateHeading) {
    const Vec3 d = target - pos_;
    const float len = dist3D(pos_, target);
    if (len < 1e-3f || dt <= 0.f) {
        vel_ = {};
        move_ = Move::Still;
        return;
    }
    const float maxStep = speedMps * dt;
    const float frac = std::min(1.f, maxStep / len);
    const Vec3 next = pos_ + d * frac;
    vel_ = (next - pos_) * (1.f / dt);
    pos_ = next;
    move_ = moveKind;
    if (updateHeading) {
        const float targetH = headingTo(pos_ - d * frac, target, heading_);
        heading_ = turnTowards(heading_, targetH, 7.5f * dt);
    }
}

void CompanionBrain::stepAlongBreadcrumbs(Vec3 finalTarget, float speedMps, float dt, Move moveKind) {
    // Prune breadcrumbs already passed or closely reached.
    while (!crumbs_.empty() && dist2D(pos_, crumbs_.front()) <= 1.25f) {
        crumbs_.pop_front();
    }
    // If very close to finalTarget and crumbs only have trailing noise, head straight for finalTarget.
    const Vec3 goal = (!crumbs_.empty() && dist2D(pos_, finalTarget) > 4.5f) ? crumbs_.front() : finalTarget;
    stepToward(goal, speedMps, dt, moveKind, true);
}

void CompanionBrain::syncInteriorIfNeeded(uint32_t, CompanionOutput& out) {
    const bool closeEnough =
        (state_ == CompanionState::RidingPassenger) || (dist3D(pos_, peerPos_) <= 14.f);
    if (!closeEnough) return;
    if (localInteriorId_ == peerInteriorId_ && localRoomKey_ == peerRoomKey_) return;

    PresenceEvent ev;
    ev.seq = ++presSeq_;
    ev.pos = pos_;
    if (peerInteriorId_ == 0) {
        ev.op = PresenceOp::InteriorExit;
        ev.interiorId = 0;
        ev.roomKey = 0;
    } else if (localInteriorId_ == peerInteriorId_) {
        ev.op = PresenceOp::InteriorRoomChange;
        ev.interiorId = peerInteriorId_;
        ev.roomKey = peerRoomKey_;
    } else {
        ev.op = PresenceOp::InteriorEnter;
        ev.interiorId = peerInteriorId_;
        ev.roomKey = peerRoomKey_;
    }
    localInteriorId_ = peerInteriorId_;
    localRoomKey_ = peerRoomKey_;
    stats_.interiorSyncs++;
    out.presenceEvents.push_back(std::move(ev));
}

void CompanionBrain::tick(uint32_t now, CompanionOutput& out) {
    if (!havePeer_) return;
    const float dt =
        lastTickMs_ ? std::clamp(static_cast<float>(timeDiff(now, lastTickMs_)) * 0.001f, 0.f, 0.1f) : 0.033f;
    lastTickMs_ = now;

    const float dist = dist3D(pos_, peerPos_);

    // 1. Extreme teleport catch-up (> 250 m) when not riding inside the peer's vehicle or holding position (S14).
    if (!holdPosition_ && state_ != CompanionState::RidingPassenger && dist > cfg_.emergencyCatchupM) {
        pos_ = peerPos_ + rightOf(peerHeading_, cfg_.initialSideM);
        vel_ = {};
        heading_ = headingTo(pos_, peerPos_, peerHeading_);
        move_ = Move::Still;
        crumbs_.clear();
        stats_.catchupWarps++;
        if (state_ == CompanionState::Following || state_ == CompanionState::ApproachingVehicle)
            state_ = CompanionState::Idle;
    }

    // 2. S5.8 Auto-Revive has top priority when peer is downed.
    if (peerDowned_) {
        if (state_ == CompanionState::RidingPassenger && ridingVehId_ != 0) {
            VehicleActionEvent rel;
            rel.kind = VehicleActionKind::SeatRelease;
            rel.netId = ridingVehId_;
            rel.seq = ++vehSeq_;
            rel.seat = ridingSeat_;
            out.vehicleActions.push_back(rel);
            pos_ = peerPos_ + rightOf(peerHeading_, 2.4f);
            ridingVehId_ = 0;
            ridingSeat_ = kSeatNone;
            stats_.ridesExited++;
        }
        state_ = CompanionState::RevivingPeer;
        const Vec3 target = (peerDownedPos_.x != 0.f || peerDownedPos_.y != 0.f) ? peerDownedPos_ : peerPos_;
        const float dRev = dist3D(pos_, target);
        if (dRev > kReviveDistM) {
            const float spd = dRev > 15.f ? kSprintSpeed : kRunSpeed;
            stepAlongBreadcrumbs(target, spd, dt, dRev > 15.f ? Move::Sprint : Move::Run);
        } else {
            vel_ = {};
            move_ = Move::Duck;
            heading_ = turnTowards(heading_, headingTo(pos_, target, heading_), 6.f * dt);
            if (!reviveSentStart_) {
                reviveSentStart_ = true;
                reviveStartedAtMs_ = now ? now : 1u;
                DownedEvent de;
                de.op = DownedOp::ReviveStart;
                de.seq = ++downSeq_;
                if (de.seq == 0) de.seq = ++downSeq_;
                de.pos = pos_;
                de.timeMs = now;
                out.downedEvents.push_back(de);
                stats_.revivesStarted++;
            } else if (timeDiff(now, reviveStartedAtMs_) >= static_cast<int32_t>(cfg_.reviveHoldMs)) {
                DownedEvent de;
                de.op = DownedOp::ReviveComplete;
                de.seq = ++downSeq_;
                if (de.seq == 0) de.seq = ++downSeq_;
                de.pos = pos_;
                de.reviveHpPct = 50;
                de.timeMs = now;
                out.downedEvents.push_back(de);
                peerDowned_ = false;
                reviveSentStart_ = false;
                reviveStartedAtMs_ = 0;
                state_ = CompanionState::Idle;
                stats_.revivesCompleted++;
            }
        }
    }
    // 3. Riding inside peer's shared S3.1 vehicle (S4.2 / S4.3).
    else if (state_ == CompanionState::RidingPassenger) {
        pos_ = peerPos_;
        heading_ = peerHeading_;
        vel_ = driverSwapHeld_ ? Vec3{} : peerVel_;
        move_ = Move::Vehicle;

        const bool peerStillInSameVeh = peerInSharedVeh_ && peerVehId_ == ridingVehId_;
        if (peerStillInSameVeh) {
            peerExitedVehAtMs_ = 0;
        } else {
            if (!peerExitedVehAtMs_) peerExitedVehAtMs_ = now ? now : 1u;
            if (timeDiff(now, peerExitedVehAtMs_) >= static_cast<int32_t>(cfg_.vehExitDelayMs)) {
                VehicleActionEvent rel;
                rel.kind = VehicleActionKind::SeatRelease;
                rel.netId = ridingVehId_;
                rel.seq = ++vehSeq_;
                rel.seat = ridingSeat_;
                out.vehicleActions.push_back(rel);
                pos_ = peerPos_ + rightOf(peerHeading_, 2.4f);
                vel_ = {};
                move_ = Move::Still;
                ridingVehId_ = 0;
                ridingSeat_ = kSeatNone;
                driverSwapHeld_ = false;
                peerExitedVehAtMs_ = 0;
                state_ = CompanionState::Idle;
                stats_.ridesExited++;
            }
        }
    }
    // 4. Peer entered a shared S3.1 vehicle -> walk/run up and request passenger seat via real S4.2 SeatClaim!
    else if (!holdPosition_ && peerInSharedVeh_ && (!claimBlockedUntilMs_ || timeDiff(now, claimBlockedUntilMs_) >= 0)) {
        state_ = CompanionState::ApproachingVehicle;
        targetVehId_ = peerVehId_;
        if (dist > cfg_.vehApproachM) {
            const float spd = dist > cfg_.runMaxM ? kSprintSpeed : (dist > cfg_.walkSlowdownM ? kRunSpeed : kWalkSpeed);
            const Move mv = dist > cfg_.runMaxM ? Move::Sprint : (dist > cfg_.walkSlowdownM ? Move::Run : Move::Walk);
            stepAlongBreadcrumbs(peerPos_, spd, dt, mv);
        } else {
            // OV-29: keep walking right up toward the door while awaiting SeatGrant so client puppet sits cleanly.
            if (dist > 2.1f) {
                stepToward(peerPos_, kWalkSpeed, dt, Move::Walk, true);
            } else {
                vel_ = {};
                move_ = Move::Still;
                heading_ = turnTowards(heading_, headingTo(pos_, peerPos_, heading_), 6.f * dt);
            }
            if (!lastClaimSentMs_ || timeDiff(now, lastClaimSentMs_) >= static_cast<int32_t>(cfg_.vehClaimRetryMs)) {
                lastClaimSentMs_ = now ? now : 1u;
                VehicleActionEvent claim;
                claim.kind = VehicleActionKind::SeatClaim;
                claim.netId = peerVehId_;
                claim.seq = ++vehSeq_;
                claim.seat = kFrontPassengerSeat;
                claim.flags = kVehActFallbackAny;
                out.vehicleActions.push_back(claim);
                stats_.seatClaimsSent++;
            }
        }
    }
    // 5. Normal on-foot behaviour with clean 20 m -> 3.2 m hysteresis & breadcrumb navigation,
    // plus S14 V2 synchronized Kiss, Hold Hands (side-by-side walking) and Call Over!
    else {
        if (state_ == CompanionState::ApproachingVehicle) {
            targetVehId_ = 0;
            state_ = CompanionState::Idle;
        }
        const bool kissActive = kissUntilMs_ != 0 && timeDiff(now, kissUntilMs_) < 0;
        if (!kissActive) kissUntilMs_ = 0;
        if (holdHands_ && (peerInSharedVeh_ || dist > 5.5f || lengthXY(peerVel_) > 4.6f)) {
            holdHands_ = false;
        }

        if (kissActive && dist <= 4.5f) {
            // Stand intimately face-to-face (~0.72 m in front of peer) with warm eye contact.
            const float fx = -std::sin(peerHeading_);
            const float fy = std::cos(peerHeading_);
            const Vec3 kissSpot{peerPos_.x + fx * 0.72f, peerPos_.y + fy * 0.72f, peerPos_.z};
            if (dist2D(pos_, kissSpot) > 0.14f) {
                stepToward(kissSpot, kWalkSpeed, dt, Move::Walk, false);
            } else {
                vel_ = {};
                move_ = Move::Still;
            }
            heading_ = turnTowards(heading_, headingTo(pos_, peerPos_, heading_), 8.0f * dt);
        } else if (holdHands_) {
            // Walk smoothly side-by-side at the player's right shoulder (~0.72 m) matching their pace & heading!
            const Vec3 sideSpot = peerPos_ + rightOf(peerHeading_, 0.72f);
            const float dSide = dist2D(pos_, sideSpot);
            const float peerSpd = lengthXY(peerVel_);
            if (dSide > 0.18f || peerSpd > 0.25f) {
                const float spd = std::clamp(std::max(peerSpd, dSide * 2.2f), 0.9f, 3.2f);
                const Move mv = spd > 2.6f ? Move::Run : Move::Walk;
                stepToward(sideSpot, spd, dt, mv, false);
                heading_ = turnTowards(heading_, peerHeading_, 6.0f * dt);
            } else {
                vel_ = {};
                move_ = Move::Still;
                heading_ = turnTowards(heading_, peerHeading_, 4.0f * dt);
            }
        } else {
            if (callOverActive_) {
                if (dist <= 2.3f) {
                    callOverActive_ = false;
                    state_ = CompanionState::Idle;
                    vel_ = {};
                    move_ = Move::Still;
                    crumbs_.clear();
                } else {
                    state_ = CompanionState::Following;
                }
            }
            if (state_ == CompanionState::Idle) {
                if (!holdPosition_ && dist >= cfg_.leashM) {
                    state_ = CompanionState::Following;
                    stats_.followStarts++;
                } else {
                    vel_ = {};
                    move_ = (cfg_.assistCombat && (peerAiming_ || peerShooting_)) ? Move::Duck : Move::Still;
                    // Relaxed natural body orientation toward player without jittering.
                    const float aimH = headingTo(pos_, peerPos_, heading_);
                    heading_ = turnTowards(heading_, aimH, 2.2f * dt);
                }
            }
            if (state_ == CompanionState::Following) {
                const float stopDist = callOverActive_ ? 2.3f : cfg_.stopFollowM;
                if (dist <= stopDist) {
                    callOverActive_ = false;
                    state_ = CompanionState::Idle;
                    vel_ = {};
                    move_ = Move::Still;
                    crumbs_.clear();
                } else if (peerMove_ == Move::Swim) {
                    stepAlongBreadcrumbs(peerPos_, kSwimSpeed, dt, Move::Swim);
                } else if (dist > cfg_.runMaxM) {
                    stepAlongBreadcrumbs(peerPos_, kSprintSpeed, dt, Move::Sprint);
                } else if (dist > cfg_.walkSlowdownM) {
                    stepAlongBreadcrumbs(peerPos_, kRunSpeed, dt, Move::Run);
                } else {
                    stepAlongBreadcrumbs(peerPos_, kWalkSpeed, dt, Move::Walk);
                }
            }
        }
    }

    syncInteriorIfNeeded(now, out);

    // Build outgoing PedState.
    out.valid = true;
    out.ped = PedState{};
    out.ped.timeMs = now;
    out.ped.pos = pos_;
    out.ped.vel = vel_;
    out.ped.heading = heading_;
    out.ped.move = move_;
    if (state_ == CompanionState::RidingPassenger && ridingVehId_ != 0) {
        out.ped.sharedVehicle = true;
        out.ped.vehicle = ridingVehId_;
        out.ped.seat = static_cast<uint8_t>(std::max<int>(0, static_cast<int>(ridingSeat_) + 1));
    } else {
        out.ped.sharedVehicle = false;
        out.ped.vehicle = 0;
        out.ped.seat = kNoSeat;
    }

    // Build outgoing CombatState for S2.5 look/eye-contact & optional --assist-combat (at ~10 Hz).
    if (!lastCombatEmitMs_ || timeDiff(now, lastCombatEmitMs_) >= 100) {
        lastCombatEmitMs_ = now ? now : 1u;
        out.emitCombat = true;
        out.combat = CombatState{};
        out.combat.timeMs = now;
        const bool combatFresh = peerCombatAtMs_ && timeDiff(now, peerCombatAtMs_) < 2000;
        if (cfg_.assistCombat && combatFresh && (peerAiming_ || peerShooting_) &&
            state_ != CompanionState::RidingPassenger && state_ != CompanionState::RevivingPeer) {
            out.combat.weapon = peerWeapon_ ? peerWeapon_ : kDefaultAssistWeapon;
            out.combat.aim = peerAimPoint_;
            out.combat.flags = kArmed | kAiming;
            if (peerShooting_ && (!lastAssistShotMs_ || timeDiff(now, lastAssistShotMs_) >= 450)) {
                lastAssistShotMs_ = now ? now : 1u;
                assistShotCount_++;
                stats_.combatShots++;
            }
            out.combat.shots = assistShotCount_;
        } else {
            // S2.5 natural look point: looks toward peer's eyes when idle nearby, ahead when moving.
            if (move_ == Move::Still || move_ == Move::Duck) {
                out.combat.aim = Vec3{peerPos_.x, peerPos_.y, peerPos_.z + kEyeHeightM};
            } else {
                const float fx = -std::sin(heading_);
                const float fy = std::cos(heading_);
                out.combat.aim = Vec3{pos_.x + fx * 25.f, pos_.y + fy * 25.f, pos_.z + kEyeHeightM};
            }
        }
    }
}

CompanionStats CompanionBrain::stats() const {
    CompanionStats s = stats_;
    s.state = state_;
    s.distToPeerM = havePeer_ ? dist3D(pos_, peerPos_) : 0.f;
    s.breadcrumbsStored = static_cast<uint32_t>(crumbs_.size());
    s.ridingVehicle = ridingVehId_;
    s.ridingSeat = ridingSeat_;
    return s;
}

}  // namespace luzlink
