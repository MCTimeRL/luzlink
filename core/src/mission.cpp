#include "luzlink/mission.h"

#include <algorithm>
#include <cmath>

#include "luzlink/interp.h"

namespace luzlink {
namespace {

bool finiteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) <= kWorldLimit && std::fabs(v.y) <= kWorldLimit && std::fabs(v.z) <= kWorldLimit;
}

int32_t quantPos(float v) {
    const double q = std::round(static_cast<double>(v) / kPosStep);
    return static_cast<int32_t>(std::clamp(q, -2147483647.0, 2147483647.0));
}

void writeVec3(Writer& w, const Vec3& v) {
    w.i32(quantPos(v.x));
    w.i32(quantPos(v.y));
    w.i32(quantPos(v.z));
}

bool readVec3(Reader& r, Vec3& out) {
    const float x = r.i32() * kPosStep;
    const float y = r.i32() * kPosStep;
    const float z = r.i32() * kPosStep;
    if (!r.ok()) return false;
    Vec3 v{x, y, z};
    if (!finiteVec3(v)) return false;
    out = v;
    return true;
}

void writeBounded(Writer& w, const std::string& s, size_t maxBytes) {
    const size_t n = std::min(s.size(), maxBytes);
    w.u8(static_cast<uint8_t>(n));
    for (size_t i = 0; i < n; ++i) w.u8(static_cast<uint8_t>(s[i]));
}

bool readBounded(Reader& r, std::string& out, size_t maxBytes) {
    const uint8_t n = r.u8();
    if (!r.ok() || n > maxBytes) return false;
    out.resize(n);
    for (size_t i = 0; i < n; ++i) out[i] = static_cast<char>(r.u8());
    return r.ok();
}

}  // namespace

const char* missionOpName(MissionOp op) {
    switch (op) {
    case MissionOp::Start: return "Start";
    case MissionOp::Heartbeat: return "Heartbeat";
    case MissionOp::End: return "End";
    case MissionOp::Invite: return "Invite";
    case MissionOp::InviteReply: return "InviteReply";
    case MissionOp::GuestConflict: return "GuestConflict";
    case MissionOp::Objective: return "Objective";
    case MissionOp::SaveCheckpoint: return "SaveCheckpoint";
    case MissionOp::SaveAck: return "SaveAck";
    default: return "?";
    }
}

const char* missionPhaseName(MissionPhase ph, bool german) {
    switch (ph) {
    case MissionPhase::Idle: return german ? "Freie Welt" : "Freeroam";
    case MissionPhase::Starting: return german ? "Startet" : "Starting";
    case MissionPhase::Active: return german ? "Aktiv" : "Active";
    case MissionPhase::Cutscene: return german ? "Cutscene" : "Cutscene";
    default: return "?";
    }
}

const char* missionOutcomeName(MissionOutcome oc, bool german) {
    switch (oc) {
    case MissionOutcome::Passed: return german ? "Abgeschlossen" : "Passed";
    case MissionOutcome::Failed: return german ? "Fehlgeschlagen" : "Failed";
    case MissionOutcome::Aborted: return german ? "Abgebrochen" : "Aborted";
    case MissionOutcome::Disconnected: return german ? "Getrennt" : "Disconnected";
    default: return "?";
    }
}

const char* saveReasonName(SaveReason r, bool german) {
    switch (r) {
    case SaveReason::HostSave: return german ? "Host-Speicherung" : "Host save";
    case SaveReason::MissionPassed: return german ? "Mission abgeschlossen" : "Mission passed";
    case SaveReason::Manual: return german ? "Manuell" : "Manual";
    default: return "?";
    }
}

const char* storySwitchModeName(StorySwitchMode m, bool german) {
    switch (m) {
    case StorySwitchMode::Restore: return german ? "Rollen wiederherstellen" : "Restore roles";
    case StorySwitchMode::Swap: return german ? "Koop-Rollentausch" : "Co-op role swap";
    case StorySwitchMode::Block: return german ? "Solo-Wechsel blocken" : "Block solo switch";
    default: return "?";
    }
}

// ---- Wire Codecs (Ev::MissionState = 28) -----------------------------------------------------------------------

std::vector<uint8_t> encodeEvent(const MissionEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::MissionState));
    w.u8(static_cast<uint8_t>(e.op));

    switch (e.op) {
    case MissionOp::Start:
        w.u32(e.missionId);
        w.u32(e.scriptHash);
        w.u64(e.flowDigest);
        writeVec3(w, e.pos);
        w.u8(e.flags);
        writeBounded(w, e.text, kMaxMissionTitleBytes);
        break;
    case MissionOp::Heartbeat:
        w.u32(e.missionId);
        w.u8(static_cast<uint8_t>(e.phase));
        w.u32(e.elapsedMs);
        w.u16(e.missionEntityCount);
        w.u8(e.flags);
        writeVec3(w, e.pos);
        break;
    case MissionOp::End:
        w.u32(e.missionId);
        w.u8(static_cast<uint8_t>(e.outcome));
        w.u32(e.elapsedMs);
        w.u64(e.flowDigest);
        break;
    case MissionOp::Invite:
        w.u32(e.inviteId);
        w.u32(e.missionId);
        writeVec3(w, e.pos);
        writeBounded(w, e.text, kMaxMissionTitleBytes);
        break;
    case MissionOp::InviteReply:
        w.u32(e.inviteId);
        w.u32(e.missionId);
        w.u8(e.accepted ? 1 : 0);
        w.u16(e.distanceM);
        break;
    case MissionOp::GuestConflict:
        w.u32(e.scriptHash);
        w.u8(e.flags);
        break;
    case MissionOp::Objective:
        w.u32(e.missionId);
        w.u32(e.objectiveSeq);
        writeVec3(w, e.pos);
        w.u16(static_cast<uint16_t>(std::clamp(std::lround(e.radiusM * 10.f), 0L, 65535L)));
        w.u8(e.flags);
        writeBounded(w, e.text, kMaxObjectiveTextBytes);
        break;
    case MissionOp::SaveCheckpoint:
        w.u32(e.saveSeq);
        w.u8(static_cast<uint8_t>(e.saveReason));
        w.u64(e.flowDigest);
        w.u32(e.missionId);
        writeBounded(w, e.text, kMaxMissionTitleBytes);
        break;
    case MissionOp::SaveAck:
        w.u32(e.saveSeq);
        w.u8(e.accepted ? 1 : 0);
        w.u64(e.profileDigest);
        break;
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, MissionEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::MissionState)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    if (!r.ok() || opRaw < static_cast<uint8_t>(MissionOp::Start) ||
        opRaw > static_cast<uint8_t>(MissionOp::SaveAck))
        return false;

    MissionEvent e{};
    e.op = static_cast<MissionOp>(opRaw);

    switch (e.op) {
    case MissionOp::Start:
        e.missionId = r.u32();
        e.scriptHash = r.u32();
        e.flowDigest = r.u64();
        if (!readVec3(r, e.pos)) return false;
        e.flags = r.u8();
        if (!readBounded(r, e.text, kMaxMissionTitleBytes)) return false;
        if (!r.ok() || !r.atEnd() || e.missionId == 0) return false;
        break;
    case MissionOp::Heartbeat: {
        e.missionId = r.u32();
        const uint8_t ph = r.u8();
        e.elapsedMs = r.u32();
        e.missionEntityCount = r.u16();
        e.flags = r.u8();
        if (!readVec3(r, e.pos)) return false;
        if (!r.ok() || !r.atEnd() || e.missionId == 0 || ph > static_cast<uint8_t>(MissionPhase::Cutscene))
            return false;
        e.phase = static_cast<MissionPhase>(ph);
        break;
    }
    case MissionOp::End: {
        e.missionId = r.u32();
        const uint8_t oc = r.u8();
        e.elapsedMs = r.u32();
        e.flowDigest = r.u64();
        if (!r.ok() || !r.atEnd() || e.missionId == 0 || oc > static_cast<uint8_t>(MissionOutcome::Disconnected))
            return false;
        e.outcome = static_cast<MissionOutcome>(oc);
        break;
    }
    case MissionOp::Invite:
        e.inviteId = r.u32();
        e.missionId = r.u32();
        if (!readVec3(r, e.pos)) return false;
        if (!readBounded(r, e.text, kMaxMissionTitleBytes)) return false;
        if (!r.ok() || !r.atEnd() || e.inviteId == 0 || e.missionId == 0) return false;
        break;
    case MissionOp::InviteReply: {
        e.inviteId = r.u32();
        e.missionId = r.u32();
        const uint8_t acc = r.u8();
        e.distanceM = r.u16();
        if (!r.ok() || !r.atEnd() || e.inviteId == 0 || e.missionId == 0 || acc > 1) return false;
        e.accepted = acc != 0;
        break;
    }
    case MissionOp::GuestConflict:
        e.scriptHash = r.u32();
        e.flags = r.u8();
        if (!r.ok() || !r.atEnd()) return false;
        break;
    case MissionOp::Objective: {
        e.missionId = r.u32();
        e.objectiveSeq = r.u32();
        if (!readVec3(r, e.pos)) return false;
        e.radiusM = r.u16() * 0.1f;
        e.flags = r.u8();
        if (!readBounded(r, e.text, kMaxObjectiveTextBytes)) return false;
        if (!r.ok() || !r.atEnd() || e.missionId == 0 || e.objectiveSeq == 0) return false;
        break;
    }
    case MissionOp::SaveCheckpoint: {
        e.saveSeq = r.u32();
        const uint8_t rsn = r.u8();
        e.flowDigest = r.u64();
        e.missionId = r.u32();
        if (!readBounded(r, e.text, kMaxMissionTitleBytes)) return false;
        if (!r.ok() || !r.atEnd() || e.saveSeq == 0 || rsn > static_cast<uint8_t>(SaveReason::Manual)) return false;
        e.saveReason = static_cast<SaveReason>(rsn);
        break;
    }
    case MissionOp::SaveAck: {
        e.saveSeq = r.u32();
        const uint8_t acc = r.u8();
        e.profileDigest = r.u64();
        if (!r.ok() || !r.atEnd() || e.saveSeq == 0 || acc > 1) return false;
        e.accepted = acc != 0;
        break;
    }
    }

    out = std::move(e);
    return true;
}

// ---- MissionSync State Machine ---------------------------------------------------------------------------------

MissionSync::MissionSync(bool host) : host_(host) {}

void MissionSync::reset(bool host, uint32_t /*now*/) {
    host_ = host;
    phase_ = MissionPhase::Idle;
    missionSeq_ = 1;
    inviteSeq_ = 1;
    objectiveSeq_ = 1;
    saveSeq_ = 1;
    lastSaveSentAt_ = 0;
    haveSaveSentAt_ = false;
    pendingGuestSave_ = false;
    pendingGuestSaveSeq_ = 0;
    pendingGuestSaveReason_ = SaveReason::HostSave;
    pendingGuestSaveLabel_.clear();
    farMissionEntities_ = 0;
    activeMissionId_ = 0;
    activeScriptHash_ = 0;
    activeFlowDigest_ = 0;
    missionStartedAt_ = 0;
    lastHeartbeatAt_ = 0;
    lastHostRxAt_ = 0;
    missionEntities_ = 0;
    anchorPos_ = {};
    activeTitle_.clear();
    manualMission_ = false;
    hostCutscene_ = false;
    localCutscene_ = false;
    rawActiveCandidate_ = false;
    rawActiveSince_ = 0;
    rawClearCandidate_ = false;
    rawClearSince_ = 0;
    lastGuestConflictAt_ = 0;
    haveGuestConflictAt_ = false;
    guestConflictWarning_ = false;
    invite_ = {};
    objective_ = {};
    dedupRing_.fill(0);
    dedupHead_ = 0;
    dedupCount_ = 0;
    outbox_.clear();
    stats_ = {};
}

void MissionSync::configure(const MissionConfig& cfg) { cfg_ = cfg; }

bool MissionSync::rememberDedup(uint32_t tag) {
    if (tag == 0) return false;
    for (size_t i = 0; i < dedupCount_; ++i) {
        if (dedupRing_[i] == tag) {
            stats_.dupesBlocked++;
            return false;
        }
    }
    dedupRing_[dedupHead_] = tag;
    dedupHead_ = (dedupHead_ + 1) % kDedupRingSize;
    if (dedupCount_ < kDedupRingSize) dedupCount_++;
    return true;
}

void MissionSync::queueOutgoing(const MissionEvent& ev) {
    outbox_.push_back(ev);
    stats_.eventsOut++;
}

void MissionSync::beginHostMission(const HostMissionSample& s, bool manual, const std::string& title, uint32_t now) {
    uint32_t id = missionSeq_++;
    if (id == 0) id = missionSeq_++;
    activeMissionId_ = id;
    activeScriptHash_ = s.scriptHash;
    activeFlowDigest_ = s.flowDigest;
    missionStartedAt_ = now;
    lastHeartbeatAt_ = now;
    missionEntities_ = s.missionEntities;
    anchorPos_ = finiteVec3(s.hostPos) ? s.hostPos : Vec3{};
    manualMission_ = manual;
    hostCutscene_ = s.cutscenePlaying;
    localCutscene_ = s.cutscenePlaying;
    activeTitle_ = title.empty() ? "Story-Mission" : title.substr(0, kMaxMissionTitleBytes);
    phase_ = s.cutscenePlaying ? MissionPhase::Cutscene : MissionPhase::Starting;
    stats_.missionsStarted++;

    uint8_t flags = 0;
    if (s.cutscenePlaying) flags |= kMissionFlagCutscene;
    if (s.missionHud) flags |= kMissionFlagHudActive;
    if (s.missionFlag) flags |= kMissionFlagGlobalFlag;
    if (manual) flags |= kMissionFlagManualTest;
    if (cfg_.inviteOnStart) flags |= kMissionFlagAutoInvite;

    MissionEvent ev{};
    ev.op = MissionOp::Start;
    ev.missionId = activeMissionId_;
    ev.scriptHash = activeScriptHash_;
    ev.flowDigest = activeFlowDigest_;
    ev.pos = anchorPos_;
    ev.flags = flags;
    ev.text = activeTitle_;
    queueOutgoing(ev);

    if (cfg_.inviteOnStart) {
        sendFlightInvite(anchorPos_, now);
    }
}

void MissionSync::finishHostMission(MissionOutcome outcome, uint64_t flowDigest, uint32_t now) {
    if (phase_ == MissionPhase::Idle || activeMissionId_ == 0) return;
    const uint32_t elapsed = static_cast<uint32_t>(std::max<int32_t>(0, timeDiff(now, missionStartedAt_)));
    const uint32_t finishedId = activeMissionId_;
    const std::string finishedTitle = activeTitle_;
    const uint64_t finishedDigest = flowDigest != 0 ? flowDigest : activeFlowDigest_;

    MissionEvent ev{};
    ev.op = MissionOp::End;
    ev.missionId = finishedId;
    ev.outcome = outcome;
    ev.elapsedMs = elapsed;
    ev.flowDigest = finishedDigest;
    queueOutgoing(ev);

    phase_ = MissionPhase::Idle;
    activeMissionId_ = 0;
    activeScriptHash_ = 0;
    missionEntities_ = 0;
    manualMission_ = false;
    hostCutscene_ = false;
    invite_ = {};
    objective_ = {};
    activeTitle_.clear();
    stats_.missionsEnded++;

    // S8.10: When a Host mission finishes with Passed, automatically checkpoint Guest's CoopProfile!
    if (outcome == MissionOutcome::Passed && cfg_.saveSync) {
        uint32_t sseq = saveSeq_++;
        if (sseq == 0) sseq = saveSeq_++;
        haveSaveSentAt_ = true;
        lastSaveSentAt_ = now;
        MissionEvent sc{};
        sc.op = MissionOp::SaveCheckpoint;
        sc.saveSeq = sseq;
        sc.saveReason = SaveReason::MissionPassed;
        sc.flowDigest = finishedDigest;
        sc.missionId = finishedId;
        sc.text = finishedTitle.empty() ? "Mission" : finishedTitle.substr(0, kMaxMissionTitleBytes);
        queueOutgoing(sc);
        stats_.saveCheckpointsSent++;
    }
}

void MissionSync::observeHost(const HostMissionSample& sample, uint32_t now) {
    if (!host_ || !cfg_.enabled) return;
    localCutscene_ = sample.cutscenePlaying;
    if (finiteVec3(sample.hostPos)) anchorPos_ = sample.hostPos;
    missionEntities_ = sample.missionEntities;

    const bool rawActive = sample.missionFlag || sample.missionHud ||
                           (sample.cutscenePlaying && sample.missionEntities > 0);

    if (phase_ == MissionPhase::Idle) {
        rawClearCandidate_ = false;
        if (rawActive) {
            if (!rawActiveCandidate_) {
                rawActiveCandidate_ = true;
                rawActiveSince_ = now;
            } else if (timeDiff(now, rawActiveSince_) >= static_cast<int32_t>(kStartDebounceMs)) {
                rawActiveCandidate_ = false;
                beginHostMission(sample, false, "Story-Mission", now);
            }
        } else {
            rawActiveCandidate_ = false;
        }
        return;
    }

    // Active Host mission: update phase & heartbeat, check end hysteresis (unless manual test mission).
    const bool prevCut = hostCutscene_;
    hostCutscene_ = sample.cutscenePlaying;
    const uint32_t elapsed = static_cast<uint32_t>(std::max<int32_t>(0, timeDiff(now, missionStartedAt_)));
    const MissionPhase nextPhase = hostCutscene_ ? MissionPhase::Cutscene
                                 : (elapsed < 3000u ? MissionPhase::Starting : MissionPhase::Active);
    const bool phaseChanged = nextPhase != phase_;
    phase_ = nextPhase;

    if (!manualMission_) {
        if (!rawActive) {
            if (!rawClearCandidate_) {
                rawClearCandidate_ = true;
                rawClearSince_ = now;
            } else if (timeDiff(now, rawClearSince_) >= static_cast<int32_t>(kEndDebounceMs)) {
                rawClearCandidate_ = false;
                finishHostMission(MissionOutcome::Passed, sample.flowDigest, now);
                return;
            }
        } else {
            rawClearCandidate_ = false;
        }
    }

    if (phaseChanged || prevCut != hostCutscene_ ||
        timeDiff(now, lastHeartbeatAt_) >= static_cast<int32_t>(kHeartbeatEveryMs)) {
        lastHeartbeatAt_ = now;
        MissionEvent hb{};
        hb.op = MissionOp::Heartbeat;
        hb.missionId = activeMissionId_;
        hb.phase = phase_;
        hb.elapsedMs = elapsed;
        hb.missionEntityCount = missionEntities_;
        hb.flags = (hostCutscene_ ? kMissionFlagCutscene : 0) |
                   (sample.missionHud ? kMissionFlagHudActive : 0) |
                   (sample.missionFlag ? kMissionFlagGlobalFlag : 0) |
                   (manualMission_ ? kMissionFlagManualTest : 0);
        hb.pos = anchorPos_;
        queueOutgoing(hb);
    }
}

bool MissionSync::startManualMission(const std::string& title, Vec3 pos, uint32_t now) {
    if (!host_ || !cfg_.enabled || phase_ != MissionPhase::Idle || !finiteVec3(pos)) return false;
    HostMissionSample s{};
    s.missionFlag = true;
    s.missionHud = true;
    s.hostPos = pos;
    beginHostMission(s, true, title.empty() ? "Koop-Mission (Test)" : title, now);
    return true;
}

bool MissionSync::endManualMission(MissionOutcome outcome, uint32_t now) {
    if (!host_ || phase_ == MissionPhase::Idle) return false;
    finishHostMission(outcome, activeFlowDigest_, now);
    return true;
}

bool MissionSync::sendFlightInvite(Vec3 pos, uint32_t now) {
    if (!host_ || !cfg_.enabled || phase_ == MissionPhase::Idle || !finiteVec3(pos)) return false;
    uint32_t iid = inviteSeq_++;
    if (iid == 0) iid = inviteSeq_++;
    anchorPos_ = pos;
    invite_ = {true, true, iid, activeMissionId_, pos, activeTitle_, now};

    MissionEvent ev{};
    ev.op = MissionOp::Invite;
    ev.inviteId = iid;
    ev.missionId = activeMissionId_;
    ev.pos = pos;
    ev.text = activeTitle_;
    queueOutgoing(ev);
    stats_.invitesSent++;
    return true;
}

bool MissionSync::setObjective(Vec3 pos, float radiusM, uint8_t flags, const std::string& text, uint32_t /*now*/) {
    if (!host_ || !cfg_.enabled || phase_ == MissionPhase::Idle || !finiteVec3(pos)) return false;
    uint32_t seq = objectiveSeq_++;
    if (seq == 0) seq = objectiveSeq_++;
    objective_ = {true, seq, pos, std::max(0.f, radiusM), flags, text.substr(0, kMaxObjectiveTextBytes)};

    MissionEvent ev{};
    ev.op = MissionOp::Objective;
    ev.missionId = activeMissionId_;
    ev.objectiveSeq = seq;
    ev.pos = pos;
    ev.radiusM = objective_.radiusM;
    ev.flags = flags;
    ev.text = objective_.text;
    queueOutgoing(ev);
    return true;
}

bool MissionSync::requestSaveCheckpoint(SaveReason reason, uint64_t flowDigest, const std::string& label,
                                        uint32_t now) {
    if (!host_ || !cfg_.enabled || !cfg_.saveSync) return false;
    if (reason != SaveReason::Manual && haveSaveSentAt_ &&
        timeDiff(now, lastSaveSentAt_) < static_cast<int32_t>(kSaveCooldownMs)) {
        return false;
    }
    uint32_t sseq = saveSeq_++;
    if (sseq == 0) sseq = saveSeq_++;
    haveSaveSentAt_ = true;
    lastSaveSentAt_ = now;

    MissionEvent ev{};
    ev.op = MissionOp::SaveCheckpoint;
    ev.saveSeq = sseq;
    ev.saveReason = reason;
    ev.flowDigest = flowDigest != 0 ? flowDigest : activeFlowDigest_;
    ev.missionId = activeMissionId_;
    ev.text = label.empty() ? saveReasonName(reason, true) : label.substr(0, kMaxMissionTitleBytes);
    queueOutgoing(ev);
    stats_.saveCheckpointsSent++;
    return true;
}

bool MissionSync::takePendingGuestSave(uint32_t* outSaveSeq, SaveReason* outReason, std::string* outLabel) {
    if (!pendingGuestSave_) return false;
    pendingGuestSave_ = false;
    if (outSaveSeq) *outSaveSeq = pendingGuestSaveSeq_;
    if (outReason) *outReason = pendingGuestSaveReason_;
    if (outLabel) *outLabel = pendingGuestSaveLabel_;
    return true;
}

bool MissionSync::sendSaveAck(uint32_t saveSeq, bool accepted, uint64_t profileDigest) {
    if (host_ || saveSeq == 0) return false;
    MissionEvent ev{};
    ev.op = MissionOp::SaveAck;
    ev.saveSeq = saveSeq;
    ev.accepted = accepted;
    ev.profileDigest = profileDigest;
    queueOutgoing(ev);
    stats_.saveAcksSent++;
    if (accepted && profileDigest != 0) stats_.lastSavedProfileDigest = profileDigest;
    return true;
}

void MissionSync::observeGuest(bool localMissionActive, bool localCutscene, uint32_t scriptHash, uint32_t now) {
    if (host_ || !cfg_.enabled) return;
    localCutscene_ = localCutscene;

    // Strict Host priority: if Guest somehow triggers a solo mission while Host is Idle, warn & notify Host!
    if (cfg_.suppressGuestMissions && phase_ == MissionPhase::Idle && localMissionActive) {
        if (!haveGuestConflictAt_ ||
            timeDiff(now, lastGuestConflictAt_) >= static_cast<int32_t>(kGuestConflictCooldownMs)) {
            haveGuestConflictAt_ = true;
            lastGuestConflictAt_ = now;
            guestConflictWarning_ = true;
            stats_.guestConflicts++;

            MissionEvent ev{};
            ev.op = MissionOp::GuestConflict;
            ev.scriptHash = scriptHash;
            ev.flags = localCutscene ? kMissionFlagCutscene : 0;
            queueOutgoing(ev);
        }
    }
}

bool MissionSync::replyInvite(bool accept, uint16_t distanceM, uint32_t now, Vec3* outTargetPos) {
    tick(now);
    if (host_ || !invite_.active || invite_.outgoing) return false;

    MissionEvent ev{};
    ev.op = MissionOp::InviteReply;
    ev.inviteId = invite_.inviteId;
    ev.missionId = invite_.missionId;
    ev.accepted = accept;
    ev.distanceM = distanceM;
    queueOutgoing(ev);

    if (accept) {
        stats_.invitesAccepted++;
        if (outTargetPos) *outTargetPos = invite_.targetPos;
    } else {
        stats_.invitesDeclined++;
    }
    invite_ = {};
    return true;
}

bool MissionSync::onEvent(const MissionEvent& ev, uint32_t now) {
    stats_.eventsIn++;
    if (!cfg_.enabled) return false;

    switch (ev.op) {
    case MissionOp::Start: {
        if (host_) return false;  // Host is strictly authoritative!
        const uint32_t dedupTag = (ev.missionId & 0x0FFFFFFFu) | 0x10000000u;
        if (!rememberDedup(dedupTag)) return false;

        activeMissionId_ = ev.missionId;
        activeScriptHash_ = ev.scriptHash;
        activeFlowDigest_ = ev.flowDigest;
        missionStartedAt_ = now;
        lastHostRxAt_ = now;
        anchorPos_ = ev.pos;
        activeTitle_ = ev.text.empty() ? "Story-Mission" : ev.text;
        hostCutscene_ = (ev.flags & kMissionFlagCutscene) != 0;
        phase_ = hostCutscene_ ? MissionPhase::Cutscene : MissionPhase::Starting;
        objective_ = {};
        stats_.missionsStarted++;
        return true;
    }

    case MissionOp::Heartbeat: {
        if (host_) return false;
        if (activeMissionId_ != 0 && ev.missionId != activeMissionId_) return false;
        if (activeMissionId_ == 0) {
            // Late-joining or missed-start recovery from authoritative Host heartbeat.
            activeMissionId_ = ev.missionId;
            missionStartedAt_ = now - ev.elapsedMs;
            activeTitle_ = "Story-Mission";
            stats_.missionsStarted++;
        }
        phase_ = ev.phase;
        missionEntities_ = ev.missionEntityCount;
        hostCutscene_ = (ev.flags & kMissionFlagCutscene) != 0 || ev.phase == MissionPhase::Cutscene;
        anchorPos_ = ev.pos;
        lastHostRxAt_ = now;
        return true;
    }

    case MissionOp::End: {
        if (host_) return false;
        if (activeMissionId_ != 0 && ev.missionId != activeMissionId_) return false;
        const bool wasActive = phase_ != MissionPhase::Idle;
        phase_ = MissionPhase::Idle;
        activeMissionId_ = 0;
        activeScriptHash_ = 0;
        activeFlowDigest_ = ev.flowDigest;
        missionEntities_ = 0;
        hostCutscene_ = false;
        invite_ = {};
        objective_ = {};
        activeTitle_.clear();
        if (wasActive) stats_.missionsEnded++;
        return true;
    }

    case MissionOp::Invite: {
        if (host_) return false;
        const uint32_t dedupTag = (ev.inviteId & 0x0FFFFFFFu) | 0x20000000u;
        if (!rememberDedup(dedupTag)) return false;
        invite_ = {true, false, ev.inviteId, ev.missionId, ev.pos,
                   ev.text.empty() ? "Story-Mission" : ev.text, now};
        anchorPos_ = ev.pos;
        stats_.invitesReceived++;
        return true;
    }

    case MissionOp::InviteReply: {
        if (!host_) return false;
        if (invite_.active && invite_.outgoing && invite_.inviteId == ev.inviteId) {
            if (ev.accepted) stats_.invitesAccepted++;
            else stats_.invitesDeclined++;
            invite_ = {};
        }
        return true;
    }

    case MissionOp::GuestConflict: {
        if (!host_) return false;
        stats_.guestConflicts++;
        return true;
    }

    case MissionOp::Objective: {
        if (host_) return false;
        if (activeMissionId_ != 0 && ev.missionId != activeMissionId_) return false;
        objective_ = {true, ev.objectiveSeq, ev.pos, ev.radiusM, ev.flags, ev.text};
        lastHostRxAt_ = now;
        return true;
    }

    case MissionOp::SaveCheckpoint: {
        if (host_ || !cfg_.saveSync) return false;
        const uint32_t dedupTag = (ev.saveSeq & 0x0FFFFFFFu) | 0x30000000u;
        if (!rememberDedup(dedupTag)) return false;
        pendingGuestSave_ = true;
        pendingGuestSaveSeq_ = ev.saveSeq;
        pendingGuestSaveReason_ = ev.saveReason;
        pendingGuestSaveLabel_ = ev.text;
        if (ev.flowDigest != 0) activeFlowDigest_ = ev.flowDigest;
        stats_.saveCheckpointsRecv++;
        return true;
    }

    case MissionOp::SaveAck: {
        if (!host_) return false;
        const uint32_t dedupTag = (ev.saveSeq & 0x0FFFFFFFu) | 0x40000000u;
        if (!rememberDedup(dedupTag)) return false;
        stats_.saveAcksRecv++;
        if (ev.accepted && ev.profileDigest != 0) stats_.lastSavedProfileDigest = ev.profileDigest;
        return true;
    }
    }
    return false;
}

void MissionSync::tick(uint32_t now) {
    if (invite_.active && timeDiff(now, invite_.createdAtMs) >= static_cast<int32_t>(kInviteExpiryMs)) {
        invite_ = {};
    }
    if (!host_ && phase_ != MissionPhase::Idle && lastHostRxAt_ != 0 &&
        timeDiff(now, lastHostRxAt_) >= static_cast<int32_t>(kGuestStaleHeartbeatMs)) {
        // Host went silent without MissionEnd: fall back cleanly to Idle.
        phase_ = MissionPhase::Idle;
        activeMissionId_ = 0;
        hostCutscene_ = false;
        invite_ = {};
        objective_ = {};
        activeTitle_.clear();
        stats_.missionsEnded++;
    }
}

bool MissionSync::shouldReleasePuppet() const {
    if (!cfg_.enabled || !cfg_.releasePuppetCutscene) return false;
    return hostCutscene_ || localCutscene_ || phase_ == MissionPhase::Cutscene;
}

std::vector<MissionEvent> MissionSync::drainOutgoing() {
    std::vector<MissionEvent> out;
    out.swap(outbox_);
    return out;
}

bool MissionSync::takeGuestConflictWarning() {
    const bool w = guestConflictWarning_;
    guestConflictWarning_ = false;
    return w;
}

MissionStats MissionSync::stats() const {
    MissionStats s = stats_;
    s.phase = phase_;
    s.activeMissionId = activeMissionId_;
    s.activeScriptHash = activeScriptHash_;
    s.activeFlowDigest = activeFlowDigest_;
    s.missionEntityCount = missionEntities_;
    s.hostCutscene = hostCutscene_;
    s.localCutscene = localCutscene_;
    s.puppetReleaseWanted = shouldReleasePuppet();
    s.guestSuppressed = !host_ && cfg_.enabled && cfg_.suppressGuestMissions;
    s.farMissionEntities = farMissionEntities_;
    s.activeTitle = activeTitle_;
    return s;
}

}  // namespace luzlink
