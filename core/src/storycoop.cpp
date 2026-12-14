#include "luzlink/storycoop.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace luzlink {

namespace {

bool finiteVec3(Vec3 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) <= kWorldLimit && std::fabs(v.y) <= kWorldLimit && std::fabs(v.z) <= kWorldLimit;
}

bool finiteRotRad(Vec3 r) {
    constexpr float kMaxRad = 2.f * kPi + 0.25f;
    return std::isfinite(r.x) && std::isfinite(r.y) && std::isfinite(r.z) &&
           std::fabs(r.x) <= kMaxRad && std::fabs(r.y) <= kMaxRad && std::fabs(r.z) <= kMaxRad;
}

int32_t qPos(float v) {
    if (!std::isfinite(v)) return 0;
    const double s = std::clamp(static_cast<double>(v), -static_cast<double>(kWorldLimit),
                                static_cast<double>(kWorldLimit)) / kPosStep;
    return static_cast<int32_t>(std::round(s));
}

int16_t qRad(float r) {
    if (!std::isfinite(r)) return 0;
    const float c = std::clamp(r, -2.f * kPi, 2.f * kPi);
    return static_cast<int16_t>(std::round(c * 4000.f));  // 0.00025 rad precision, fits int16 (+/-25132)
}

float unqRad(int16_t q) { return static_cast<float>(q) / 4000.f; }

int16_t qDeg(float d) {
    if (!std::isfinite(d)) return 0;
    float w = std::fmod(d, 360.f);
    if (w > 180.f) w -= 360.f;
    if (w < -180.f) w += 360.f;
    return static_cast<int16_t>(std::round(w * 100.f));
}

float unqDeg(int16_t q) { return static_cast<float>(q) * 0.01f; }

std::string trimUtf8(const std::string& s, size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    size_t n = maxBytes;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0u) == 0x80u) --n;
    return s.substr(0, n);
}

void writeVec3(Writer& w, Vec3 p) {
    w.i32(qPos(p.x));
    w.i32(qPos(p.y));
    w.i32(qPos(p.z));
}

bool readVec3(Reader& r, Vec3& out) {
    const float x = r.i32() * kPosStep;
    const float y = r.i32() * kPosStep;
    const float z = r.i32() * kPosStep;
    if (!r.ok()) return false;
    Vec3 p{x, y, z};
    if (!finiteVec3(p)) return false;
    out = p;
    return true;
}

float distSq(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return dx * dx + dy * dy + dz * dz;
}

}  // namespace

// ---- Msg::StorySync = 16 codec ----------------------------------------------------------------------------------

void encode(const StorySyncState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::StorySync));
    w.u32(s.timeMs);
    const uint8_t flags = s.flags & (kStorySyncCutscene | kStorySyncSpectateCam |
                                     kStorySyncCompanionHint | kStorySyncObjectivePos);
    w.u8(flags);
    if (flags & kStorySyncCutscene) {
        w.u32(s.sceneHash);
        w.u32(s.cutsceneTimeMs);
    }
    if (flags & kStorySyncSpectateCam) {
        writeVec3(w, s.camPos);
        w.i16(qRad(s.camRotRad.x));
        w.i16(qRad(s.camRotRad.y));
        w.i16(qRad(s.camRotRad.z));
        const float fov = std::isfinite(s.camFov) ? std::clamp(s.camFov, 15.f, 120.f) : 55.f;
        w.u16(static_cast<uint16_t>(std::round(fov * 100.f)));
    }
    if (flags & kStorySyncCompanionHint) {
        writeVec3(w, s.companionPos);
        w.u8(static_cast<uint8_t>(s.companionKind));
    }
    if (flags & kStorySyncObjectivePos) {
        writeVec3(w, s.primaryObjPos);
    }
}

bool decode(Reader& r, StorySyncState& out) {
    StorySyncState s;
    s.timeMs = r.u32();
    s.flags = r.u8();
    if (!r.ok()) return false;
    constexpr uint8_t kValid = kStorySyncCutscene | kStorySyncSpectateCam |
                               kStorySyncCompanionHint | kStorySyncObjectivePos;
    if ((s.flags & ~kValid) != 0) return false;
    if (s.flags & kStorySyncCutscene) {
        s.sceneHash = r.u32();
        s.cutsceneTimeMs = r.u32();
        if (!r.ok()) return false;
    }
    if (s.flags & kStorySyncSpectateCam) {
        if (!readVec3(r, s.camPos)) return false;
        s.camRotRad.x = unqRad(r.i16());
        s.camRotRad.y = unqRad(r.i16());
        s.camRotRad.z = unqRad(r.i16());
        const uint16_t fovQ = r.u16();
        if (!r.ok() || !finiteRotRad(s.camRotRad)) return false;
        s.camFov = static_cast<float>(fovQ) * 0.01f;
        if (s.camFov < 10.f || s.camFov > 140.f) return false;
    }
    if (s.flags & kStorySyncCompanionHint) {
        if (!readVec3(r, s.companionPos)) return false;
        const uint8_t k = r.u8();
        if (!r.ok() || k > static_cast<uint8_t>(CompanionTaskKind::ScriptedScene)) return false;
        s.companionKind = static_cast<CompanionTaskKind>(k);
    }
    if (s.flags & kStorySyncObjectivePos) {
        if (!readVec3(r, s.primaryObjPos)) return false;
    }
    if (!r.ok() || !r.atEnd()) return false;
    out = s;
    return true;
}

// ---- Ev::Cutscene = 30 (S8.7 sub-opcodes 1..5, disjoint from S8.5 0x85) -----------------------------------------

const char* cutsceneOpName(CutsceneOp op) {
    switch (op) {
    case CutsceneOp::Start: return "Start";
    case CutsceneOp::End: return "End";
    case CutsceneOp::SkipVote: return "SkipVote";
    case CutsceneOp::SkipCommit: return "SkipCommit";
    case CutsceneOp::GuestStatus: return "GuestStatus";
    default: return "?";
    }
}

std::vector<uint8_t> encodeEvent(const CutsceneEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Cutscene));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(e.flags);
    w.u32(e.sceneId);
    w.u32(e.sceneHash);
    w.u32(e.playbackListHash);
    w.u32(e.timeMs);
    writeVec3(w, e.origin);
    w.i16(qDeg(e.yawDeg));
    w.str(trimUtf8(e.label, kMaxStoryLabelBytes));
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, CutsceneEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Cutscene)) return false;
    if (message.size() < 4) return false;
    // Strictly leave S8.5 sub-type 0x85 (and any unknown sub-op) alone.
    const uint8_t opByte = message[2];
    if (opByte < static_cast<uint8_t>(CutsceneOp::Start) || opByte > static_cast<uint8_t>(CutsceneOp::GuestStatus))
        return false;
    Reader r(message.data() + 2, message.size() - 2);
    CutsceneEvent e;
    e.op = static_cast<CutsceneOp>(r.u8());
    e.flags = r.u8();
    e.sceneId = r.u32();
    e.sceneHash = r.u32();
    e.playbackListHash = r.u32();
    e.timeMs = r.u32();
    if (!readVec3(r, e.origin)) return false;
    const int16_t yawQ = r.i16();
    e.label = r.str();
    if (!r.ok() || !r.atEnd()) return false;
    if (e.label.size() > kMaxStoryLabelBytes) return false;
    if (yawQ < -18000 || yawQ > 18000) return false;
    e.yawDeg = unqDeg(yawQ);
    out = std::move(e);
    return true;
}

// ---- Ev::MissionState = 28 (S8.1*/S8.4*/S8.8/S8.9 sub-opcodes 20..26, disjoint from S8.2 1..7) ------------------

const char* storyCoopOpName(StoryCoopOp op) {
    switch (op) {
    case StoryCoopOp::ObjectivesSync: return "ObjectivesSync";
    case StoryCoopOp::CheckpointReset: return "CheckpointReset";
    case StoryCoopOp::SoloMissionState: return "SoloMissionState";
    case StoryCoopOp::CompanionHint: return "CompanionHint";
    case StoryCoopOp::StoryDigest: return "StoryDigest";
    case StoryCoopOp::SaveStageStatus: return "SaveStageStatus";
    case StoryCoopOp::SpectatorMode: return "SpectatorMode";
    case StoryCoopOp::WorldBlipsSync: return "WorldBlipsSync";
    default: return "?";
    }
}

const char* companionTaskName(CompanionTaskKind k, bool german) {
    switch (k) {
    case CompanionTaskKind::None: return german ? "Keiner" : "None";
    case CompanionTaskKind::Follow: return german ? "Folgen" : "Follow";
    case CompanionTaskKind::MoveTo: return german ? "Position einnehmen" : "Move to point";
    case CompanionTaskKind::EnterVehicle: return german ? "Einsteigen" : "Enter vehicle";
    case CompanionTaskKind::Combat: return german ? "Feuerunterstützung" : "Combat support";
    case CompanionTaskKind::ScriptedScene: return german ? "Story-Choreografie" : "Scripted scene";
    default: return "?";
    }
}

const char* checkpointReasonName(CheckpointReason r, bool german) {
    switch (r) {
    case CheckpointReason::Checkpoint: return german ? "Checkpoint" : "Checkpoint";
    case CheckpointReason::Failed: return german ? "Mission fehlgeschlagen" : "Mission failed";
    case CheckpointReason::Retry: return german ? "Neustart ab Checkpoint" : "Checkpoint retry";
    default: return "?";
    }
}

const char* saveStageStateName(SaveStageState s, bool german) {
    switch (s) {
    case SaveStageState::None: return german ? "Nicht gestaged" : "Not staged";
    case SaveStageState::Staged: return german ? "Gestaged (geschützt)" : "Staged (guarded)";
    case SaveStageState::Restored: return german ? "Original wiederhergestellt" : "Original restored";
    case SaveStageState::Error: return german ? "Fehler" : "Error";
    default: return "?";
    }
}

std::vector<uint8_t> encodeEvent(const StoryCoopEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::MissionState));
    w.u8(static_cast<uint8_t>(e.op));
    w.u32(e.seq);
    switch (e.op) {
    case StoryCoopOp::ObjectivesSync: {
        const uint8_t n = static_cast<uint8_t>(std::min(e.blips.size(), kMaxMissionBlips));
        w.u8(n);
        for (uint8_t i = 0; i < n; ++i) {
            const auto& b = e.blips[i];
            writeVec3(w, b.pos);
            const float rad = std::isfinite(b.radiusM) ? std::clamp(b.radiusM, 0.f, 5000.f) : 0.f;
            w.u16(static_cast<uint16_t>(std::round(rad * 10.f)));
            w.u32(b.colorHash);
            w.u32(b.styleHash);
            w.u8(b.flags);
        }
        w.str(trimUtf8(e.text, kMaxStoryObjectiveBytes));
        break;
    }
    case StoryCoopOp::CheckpointReset: {
        writeVec3(w, e.pos);
        w.i16(qRad(e.headingRad));
        w.u8(static_cast<uint8_t>(e.checkpointReason));
        w.str(trimUtf8(e.text, kMaxStoryLabelBytes));
        break;
    }
    case StoryCoopOp::SoloMissionState: {
        w.u8(static_cast<uint8_t>((e.active ? 1u : 0u) | (e.flagBool ? 2u : 0u)));
        w.u32(e.paramU32);
        w.str(trimUtf8(e.text, kMaxStoryLabelBytes));
        break;
    }
    case StoryCoopOp::CompanionHint: {
        w.u8(static_cast<uint8_t>(e.active ? 1u : 0u));
        w.u8(static_cast<uint8_t>(e.companionKind));
        writeVec3(w, e.pos);
        w.u32(e.paramU32);
        w.str(trimUtf8(e.text, kMaxCompanionHintBytes));
        break;
    }
    case StoryCoopOp::StoryDigest: {
        w.u64(e.flowDigest);
        w.u64(e.slotHashPrefix);
        w.u8(e.digestFlags);
        w.u32(e.paramU32);
        break;
    }
    case StoryCoopOp::SaveStageStatus: {
        w.u8(static_cast<uint8_t>(e.stageState));
        w.u64(e.slotHashPrefix);
        w.str(trimUtf8(e.text, kMaxCompanionHintBytes));
        break;
    }
    case StoryCoopOp::SpectatorMode: {
        w.u8(static_cast<uint8_t>(e.active ? 1u : 0u));
        break;
    }
    case StoryCoopOp::WorldBlipsSync: {
        const uint8_t n = static_cast<uint8_t>(std::min(e.worldBlips.size(), kMaxWorldBlips));
        w.u8(n);
        for (uint8_t i = 0; i < n; ++i) {
            const auto& b = e.worldBlips[i];
            w.u32(b.sourceHandle);
            writeVec3(w, b.pos);
            w.u32(b.spriteHash);
            w.u32(b.styleHash);
            w.u32(b.colorHash);
            w.u32(b.labelKeyHash);
            w.u8(b.kind);
        }
        break;
    }
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, StoryCoopEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::MissionState)) return false;
    if (message.size() < 7) return false;
    const uint8_t opByte = message[2];
    // Strictly disjoint from S8.2 MissionOp 1..9.
    if (opByte < static_cast<uint8_t>(StoryCoopOp::ObjectivesSync) ||
        opByte > static_cast<uint8_t>(StoryCoopOp::WorldBlipsSync))
        return false;
    Reader r(message.data() + 2, message.size() - 2);
    StoryCoopEvent e;
    e.op = static_cast<StoryCoopOp>(r.u8());
    e.seq = r.u32();
    if (!r.ok()) return false;

    switch (e.op) {
    case StoryCoopOp::ObjectivesSync: {
        const uint8_t n = r.u8();
        if (!r.ok() || n > kMaxMissionBlips) return false;
        e.blips.reserve(n);
        for (uint8_t i = 0; i < n; ++i) {
            MissionObjectiveBlip b;
            if (!readVec3(r, b.pos)) return false;
            b.radiusM = static_cast<float>(r.u16()) * 0.1f;
            b.colorHash = r.u32();
            b.styleHash = r.u32();
            b.flags = r.u8();
            if (!r.ok()) return false;
            e.blips.push_back(b);
        }
        e.text = r.str();
        if (!r.ok() || !r.atEnd() || e.text.size() > kMaxStoryObjectiveBytes) return false;
        break;
    }
    case StoryCoopOp::CheckpointReset: {
        if (!readVec3(r, e.pos)) return false;
        e.headingRad = unqRad(r.i16());
        const uint8_t rsn = r.u8();
        e.text = r.str();
        if (!r.ok() || !r.atEnd() || rsn > static_cast<uint8_t>(CheckpointReason::Retry)) return false;
        if (std::fabs(e.headingRad) > 2.f * kPi + 0.1f || e.text.size() > kMaxStoryLabelBytes) return false;
        e.checkpointReason = static_cast<CheckpointReason>(rsn);
        break;
    }
    case StoryCoopOp::SoloMissionState: {
        const uint8_t fl = r.u8();
        e.paramU32 = r.u32();
        e.text = r.str();
        if (!r.ok() || !r.atEnd() || (fl & ~3u) != 0 || e.text.size() > kMaxStoryLabelBytes) return false;
        e.active = (fl & 1u) != 0;
        e.flagBool = (fl & 2u) != 0;
        break;
    }
    case StoryCoopOp::CompanionHint: {
        const uint8_t act = r.u8();
        const uint8_t kind = r.u8();
        if (!readVec3(r, e.pos)) return false;
        e.paramU32 = r.u32();
        e.text = r.str();
        if (!r.ok() || !r.atEnd() || act > 1 || kind > static_cast<uint8_t>(CompanionTaskKind::ScriptedScene))
            return false;
        if (e.text.size() > kMaxCompanionHintBytes) return false;
        e.active = act != 0;
        e.companionKind = static_cast<CompanionTaskKind>(kind);
        break;
    }
    case StoryCoopOp::StoryDigest: {
        e.flowDigest = r.u64();
        e.slotHashPrefix = r.u64();
        e.digestFlags = r.u8();
        e.paramU32 = r.u32();
        if (!r.ok() || !r.atEnd()) return false;
        break;
    }
    case StoryCoopOp::SaveStageStatus: {
        const uint8_t st = r.u8();
        e.slotHashPrefix = r.u64();
        e.text = r.str();
        if (!r.ok() || !r.atEnd() || st > static_cast<uint8_t>(SaveStageState::Error)) return false;
        if (e.text.size() > kMaxCompanionHintBytes) return false;
        e.stageState = static_cast<SaveStageState>(st);
        break;
    }
    case StoryCoopOp::SpectatorMode: {
        const uint8_t act = r.u8();
        if (!r.ok() || !r.atEnd() || act > 1) return false;
        e.active = act != 0;
        break;
    }
    case StoryCoopOp::WorldBlipsSync: {
        const uint8_t n = r.u8();
        if (!r.ok() || n > kMaxWorldBlips) return false;
        e.worldBlips.reserve(n);
        for (uint8_t i = 0; i < n; ++i) {
            WorldBlipEntry b;
            b.sourceHandle = r.u32();
            if (!readVec3(r, b.pos)) return false;
            b.spriteHash = r.u32();
            b.styleHash = r.u32();
            b.colorHash = r.u32();
            b.labelKeyHash = r.u32();
            b.kind = r.u8();
            if (!r.ok() || b.sourceHandle == 0 || b.kind > 1) return false;
            e.worldBlips.push_back(b);
        }
        if (!r.ok() || !r.atEnd()) return false;
        break;
    }
    }
    out = std::move(e);
    return true;
}

// ---- Pure-core crash-safe H10 save-guard sentinel ---------------------------------------------------------------

std::string serializeSaveGuardIni(const SaveGuardRecord& rec) {
    std::ostringstream oss;
    oss << "[save_guard]\n";
    oss << "active=" << (rec.active ? 1 : 0) << "\n";
    oss << "pid=" << rec.pid << "\n";
    oss << "backup=" << rec.backupName << "\n";
    oss << "staged=" << rec.stagedPath << "\n";
    char hex[32];
    std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(rec.stagedHashPrefix));
    oss << "staged_hash=" << hex << "\n";
    oss << "locked_count=" << rec.lockedFiles.size() << "\n";
    for (size_t i = 0; i < rec.lockedFiles.size(); ++i) {
        oss << "locked_" << i << "=" << rec.lockedFiles[i] << "\n";
    }
    return oss.str();
}

bool parseSaveGuardIni(const std::string& text, SaveGuardRecord& out) {
    SaveGuardRecord rec;
    bool sawHeader = false;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line == "[save_guard]") {
            sawHeader = true;
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = line.substr(0, eq);
        const std::string v = line.substr(eq + 1);
        if (k == "active") {
            rec.active = (v == "1" || v == "true");
        } else if (k == "pid") {
            try {
                rec.pid = static_cast<uint32_t>(std::stoul(v));
            } catch (...) {
                return false;
            }
        } else if (k == "backup") {
            rec.backupName = v;
        } else if (k == "staged") {
            rec.stagedPath = v;
        } else if (k == "staged_hash") {
            try {
                rec.stagedHashPrefix = std::stoull(v, nullptr, 16);
            } catch (...) {
                return false;
            }
        } else if (k.rfind("locked_", 0) == 0 && k != "locked_count") {
            if (!v.empty() && rec.lockedFiles.size() < 64) rec.lockedFiles.push_back(v);
        }
    }
    if (!sawHeader) return false;
    out = std::move(rec);
    return true;
}

// ---- StoryCoopSync state machine --------------------------------------------------------------------------------

StoryCoopSync::StoryCoopSync(bool host) : host_(host) {}

void StoryCoopSync::reset(bool host, uint32_t now) {
    (void)now;
    host_ = host;
    nextSeq_ = 1;
    nextSceneId_ = 1;
    dedupRing_.fill(0);
    dedupPos_ = 0;
    dupesBlocked_ = 0;
    localFlowDigest_ = peerFlowDigest_ = localSlotHash_ = 0;
    localSlotBytes_ = 0;
    haveLocalDigest_ = havePeerDigest_ = false;
    autosaveLocked_ = stagedReady_ = peerStagedReady_ = hasBackup_ = false;
    stageState_ = SaveStageState::None;
    companionActive_ = false;
    companionKind_ = CompanionTaskKind::None;
    companionPos_ = {};
    companionTargetNetId_ = 0;
    companionText_.clear();
    lastCompanionSentAt_ = 0;
    companionHintsSent_ = companionHintsRecv_ = 0;
    cutsceneEndedAt_ = 0;
    hadCutsceneEnd_ = false;
    cutMode_ = CutscenePlaybackMode::Idle;
    cutSceneId_ = cutSceneHash_ = cutPlaybackList_ = 0;
    cutOrigin_ = {};
    cutYawDeg_ = 0.f;
    cutStartedAt_ = cutPeerTimeMs_ = 0;
    cutDriftMs_ = 0;
    cutManual_ = cutHostObs_ = cutHostEndPending_ = false;
    cutHostObsSince_ = cutHostEndSince_ = 0;
    localSkipVote_ = peerSkipVote_ = false;
    localSkipAt_ = peerSkipAt_ = 0;
    cutscenesSynced_ = cutscenesNative_ = cutscenesCurtain_ = cutscenesSkipped_ = 0;
    objectives_.clear();
    worldBlips_.clear();
    objectiveText_.clear();
    lastObjSentAt_ = 0;
    lastWorldBlipsSentAt_ = 0;
    objectiveUpdates_ = worldBlipUpdates_ = checkpointsSynced_ = 0;
    soloMissionActive_ = soloManual_ = soloCandActive_ = false;
    soloMissionId_ = 0;
    soloReason_.clear();
    soloCandSince_ = 0;
    spectating_ = peerSpectating_ = false;
    spectateCam_ = {};
    soloMissionsSeen_ = 0;
    lastStreamSentAt_ = 0;
    streamIn_ = streamOut_ = cutEventsIn_ = cutEventsOut_ = coopEventsIn_ = coopEventsOut_ = 0;
    pending_ = {};
}

void StoryCoopSync::configure(const StoryCoopConfig& cfg) { cfg_ = cfg; }

bool StoryCoopSync::rememberDedup(uint32_t key) {
    if (key == 0) return true;
    for (uint32_t k : dedupRing_) {
        if (k == key) {
            dupesBlocked_++;
            return false;
        }
    }
    dedupRing_[dedupPos_] = key;
    dedupPos_ = (dedupPos_ + 1) % kDedupRingSize;
    return true;
}

void StoryCoopSync::setNotice(const std::string& en, const std::string& de, int tone) {
    pending_.noticeEn = en;
    pending_.noticeDe = de;
    pending_.noticeTone = tone;
}

// ---- S8.1* ------------------------------------------------------------------------------------------------------

void StoryCoopSync::setLocalDigest(uint64_t flowDigest, uint64_t slotHashPrefix, bool autosaveLocked,
                                   bool stagedReady, bool hasBackup, uint32_t slotBytes, uint32_t now) {
    (void)now;
    const bool changed = !haveLocalDigest_ || localFlowDigest_ != flowDigest || localSlotHash_ != slotHashPrefix ||
                         autosaveLocked_ != autosaveLocked || stagedReady_ != stagedReady ||
                         hasBackup_ != hasBackup || localSlotBytes_ != slotBytes;
    haveLocalDigest_ = true;
    localFlowDigest_ = flowDigest;
    localSlotHash_ = slotHashPrefix;
    autosaveLocked_ = autosaveLocked;
    stagedReady_ = stagedReady;
    hasBackup_ = hasBackup;
    localSlotBytes_ = slotBytes;
    if (!changed) return;

    StoryCoopEvent ev;
    ev.op = StoryCoopOp::StoryDigest;
    ev.seq = nextSeq_++;
    ev.flowDigest = flowDigest;
    ev.slotHashPrefix = slotHashPrefix;
    ev.digestFlags = static_cast<uint8_t>((autosaveLocked ? kDigestAutosaveLocked : 0u) |
                                          (stagedReady ? kDigestStagedReady : 0u) |
                                          (hasBackup ? kDigestHasBackup : 0u));
    ev.paramU32 = slotBytes;
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
}

void StoryCoopSync::noteGuestSaveStaged(SaveStageState state, uint64_t slotHashPrefix, const std::string& detail,
                                        uint32_t now) {
    (void)now;
    stageState_ = state;
    if (state == SaveStageState::Staged) {
        stagedReady_ = true;
        localSlotHash_ = slotHashPrefix;
    } else if (state == SaveStageState::Restored || state == SaveStageState::None) {
        stagedReady_ = false;
    }
    StoryCoopEvent ev;
    ev.op = StoryCoopOp::SaveStageStatus;
    ev.seq = nextSeq_++;
    ev.stageState = state;
    ev.slotHashPrefix = slotHashPrefix;
    ev.text = trimUtf8(detail, kMaxCompanionHintBytes);
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
}

// ---- S8.4* ------------------------------------------------------------------------------------------------------

void StoryCoopSync::updateHostCompanion(bool active, CompanionTaskKind kind, Vec3 pos, uint32_t targetNetId,
                                        const std::string& text, uint32_t now) {
    if (!host_ || !cfg_.companionHints) return;
    const std::string cleanText = trimUtf8(text, kMaxCompanionHintBytes);
    const bool stateChanged = (active != companionActive_) || (kind != companionKind_) ||
                              (targetNetId != companionTargetNetId_) || (cleanText != companionText_);
    const bool movedFar = active && distSq(pos, companionPos_) > 9.f;  // > 3 m
    const bool throttleOk = lastCompanionSentAt_ == 0 || timeDiff(now, lastCompanionSentAt_) >= 1000;
    if (!stateChanged && !(movedFar && throttleOk)) return;

    companionActive_ = active;
    companionKind_ = active ? kind : CompanionTaskKind::None;
    companionPos_ = pos;
    companionTargetNetId_ = targetNetId;
    companionText_ = active ? cleanText : std::string{};
    lastCompanionSentAt_ = now;
    companionHintsSent_++;

    StoryCoopEvent ev;
    ev.op = StoryCoopOp::CompanionHint;
    ev.seq = nextSeq_++;
    ev.active = active;
    ev.companionKind = companionKind_;
    ev.pos = pos;
    ev.paramU32 = targetNetId;
    ev.text = companionText_;
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
}

bool StoryCoopSync::shouldReleasePuppet(uint32_t now) const {
    if (!cfg_.companionHints && !cfg_.cutsceneSync) return false;
    if (cutMode_ != CutscenePlaybackMode::Idle) return true;
    if (hadCutsceneEnd_ && timeDiff(now, cutsceneEndedAt_) >= 0 &&
        timeDiff(now, cutsceneEndedAt_) < static_cast<int32_t>(kPuppetReleaseQuietMs))
        return true;
    return false;
}

// ---- S8.7 Cutscenes ---------------------------------------------------------------------------------------------

void StoryCoopSync::finishCutsceneLocal(bool skipped, uint32_t now) {
    const CutscenePlaybackMode prev = cutMode_;
    cutMode_ = CutscenePlaybackMode::Idle;
    cutManual_ = false;
    cutHostEndPending_ = false;
    localSkipVote_ = peerSkipVote_ = false;
    cutDriftMs_ = 0;
    cutsceneEndedAt_ = now;
    hadCutsceneEnd_ = true;
    if (skipped) cutscenesSkipped_++;
    if (prev == CutscenePlaybackMode::GuestCurtain) pending_.stopCurtainFade = true;
    if (prev == CutscenePlaybackMode::GuestNative) pending_.stopNativeCutscene = true;
}

void StoryCoopSync::observeHostCutscene(bool playing, uint32_t sceneHash, uint32_t playbackListHash, Vec3 origin,
                                        float yawDeg, uint32_t now) {
    if (!host_ || !cfg_.cutsceneSync || cutManual_) return;
    if (playing) {
        cutHostEndPending_ = false;
        if (cutMode_ == CutscenePlaybackMode::Idle) {
            if (!cutHostObs_) {
                cutHostObs_ = true;
                cutHostObsSince_ = now;
                return;
            }
            if (timeDiff(now, cutHostObsSince_) >= static_cast<int32_t>(kCutsceneStartDebounceMs)) {
                cutMode_ = CutscenePlaybackMode::HostPlaying;
                cutSceneId_ = nextSceneId_++;
                cutSceneHash_ = sceneHash;
                cutPlaybackList_ = playbackListHash;
                cutOrigin_ = origin;
                cutYawDeg_ = yawDeg;
                cutStartedAt_ = now;
                localSkipVote_ = peerSkipVote_ = false;
                cutscenesSynced_++;

                CutsceneEvent ev;
                ev.op = CutsceneOp::Start;
                ev.sceneId = cutSceneId_;
                ev.sceneHash = sceneHash;
                ev.playbackListHash = playbackListHash;
                ev.timeMs = 0;
                ev.origin = origin;
                ev.yawDeg = yawDeg;
                pending_.outgoingCutscenes.push_back(std::move(ev));
                cutEventsOut_++;
            }
        }
    } else {
        cutHostObs_ = false;
        if (cutMode_ == CutscenePlaybackMode::HostPlaying) {
            if (!cutHostEndPending_) {
                cutHostEndPending_ = true;
                cutHostEndSince_ = now;
                return;
            }
            if (timeDiff(now, cutHostEndSince_) >= static_cast<int32_t>(kCutsceneEndDebounceMs)) {
                CutsceneEvent ev;
                ev.op = CutsceneOp::End;
                ev.sceneId = cutSceneId_;
                ev.sceneHash = cutSceneHash_;
                ev.timeMs = now - cutStartedAt_;
                pending_.outgoingCutscenes.push_back(std::move(ev));
                cutEventsOut_++;
                finishCutsceneLocal(false, now);
            }
        }
    }
}

bool StoryCoopSync::startManualCutscene(uint32_t sceneHash, Vec3 origin, float yawDeg, const std::string& label,
                                        uint32_t now) {
    if (!host_ || !cfg_.cutsceneSync) return false;
    if (cutMode_ != CutscenePlaybackMode::Idle) return false;
    cutMode_ = CutscenePlaybackMode::HostPlaying;
    cutManual_ = true;
    cutSceneId_ = nextSceneId_++;
    cutSceneHash_ = sceneHash;
    cutPlaybackList_ = 0;
    cutOrigin_ = origin;
    cutYawDeg_ = yawDeg;
    cutStartedAt_ = now;
    localSkipVote_ = peerSkipVote_ = false;
    cutscenesSynced_++;

    CutsceneEvent ev;
    ev.op = CutsceneOp::Start;
    ev.sceneId = cutSceneId_;
    ev.sceneHash = sceneHash;
    ev.origin = origin;
    ev.yawDeg = yawDeg;
    ev.flags = kCutFlagManualTest;
    ev.label = trimUtf8(label, kMaxStoryLabelBytes);
    pending_.outgoingCutscenes.push_back(std::move(ev));
    cutEventsOut_++;
    setNotice("Cutscene sync started", "Zwischensequenz-Sync gestartet", 0);
    return true;
}

bool StoryCoopSync::endManualCutscene(bool skipped, uint32_t now) {
    if (!host_ || cutMode_ == CutscenePlaybackMode::Idle) return false;
    CutsceneEvent ev;
    ev.op = CutsceneOp::End;
    ev.sceneId = cutSceneId_;
    ev.sceneHash = cutSceneHash_;
    ev.timeMs = now - cutStartedAt_;
    ev.flags = skipped ? kCutFlagSkipped : 0u;
    pending_.outgoingCutscenes.push_back(std::move(ev));
    cutEventsOut_++;
    finishCutsceneLocal(skipped, now);
    setNotice("Cutscene ended", "Zwischensequenz beendet", 0);
    return true;
}

void StoryCoopSync::reportGuestCutsceneMode(bool nativeLoaded, uint32_t now) {
    (void)now;
    if (host_ || cutMode_ == CutscenePlaybackMode::Idle) return;
    if (nativeLoaded) {
        cutMode_ = CutscenePlaybackMode::GuestNative;
        cutscenesNative_++;
    } else {
        cutMode_ = CutscenePlaybackMode::GuestCurtain;
        cutscenesCurtain_++;
        pending_.startCurtainFade = true;
    }
    CutsceneEvent ev;
    ev.op = CutsceneOp::GuestStatus;
    ev.sceneId = cutSceneId_;
    ev.sceneHash = cutSceneHash_;
    ev.flags = nativeLoaded ? kCutFlagNativeLoaded : kCutFlagFallbackCurtain;
    pending_.outgoingCutscenes.push_back(std::move(ev));
    cutEventsOut_++;
}

bool StoryCoopSync::requestSkipCutscene(uint32_t now) {
    if (cutMode_ == CutscenePlaybackMode::Idle) return false;
    localSkipVote_ = true;
    localSkipAt_ = now;
    if (host_) {
        if (!cfg_.cutsceneSkipMutual || peerSkipVote_) {
            CutsceneEvent commit;
            commit.op = CutsceneOp::SkipCommit;
            commit.sceneId = cutSceneId_;
            commit.sceneHash = cutSceneHash_;
            commit.flags = kCutFlagSkipped;
            pending_.outgoingCutscenes.push_back(std::move(commit));
            cutEventsOut_++;
            finishCutsceneLocal(true, now);
            setNotice("Cutscene skipped", "Zwischensequenz übersprungen", 0);
            return true;
        }
        CutsceneEvent vote;
        vote.op = CutsceneOp::SkipVote;
        vote.sceneId = cutSceneId_;
        vote.flags = kCutFlagWantSkip;
        pending_.outgoingCutscenes.push_back(std::move(vote));
        cutEventsOut_++;
        setNotice("Skip requested — waiting for partner", "Überspringen angefragt — warte auf Partner", 0);
        return true;
    }
    // Guest sends SkipVote to Host.
    CutsceneEvent vote;
    vote.op = CutsceneOp::SkipVote;
    vote.sceneId = cutSceneId_;
    vote.flags = kCutFlagWantSkip;
    pending_.outgoingCutscenes.push_back(std::move(vote));
    cutEventsOut_++;
    setNotice("Requested to skip cutscene", "Überspringen der Zwischensequenz vorgeschlagen", 0);
    return true;
}

// ---- S8.8 Objectives & Checkpoints ------------------------------------------------------------------------------

void StoryCoopSync::setHostObjectives(const std::vector<MissionObjectiveBlip>& blips, const std::string& text,
                                      uint32_t now) {
    if (!host_ || !cfg_.missionObjectives) return;
    std::vector<MissionObjectiveBlip> clamped = blips;
    if (clamped.size() > kMaxMissionBlips) clamped.resize(kMaxMissionBlips);
    const std::string cleanText = trimUtf8(text, kMaxStoryObjectiveBytes);

    bool changed = (clamped.size() != objectives_.size()) || (cleanText != objectiveText_);
    if (!changed) {
        for (size_t i = 0; i < clamped.size(); ++i) {
            if (distSq(clamped[i].pos, objectives_[i].pos) > 4.f ||
                clamped[i].colorHash != objectives_[i].colorHash ||
                clamped[i].flags != objectives_[i].flags) {
                changed = true;
                break;
            }
        }
    }
    if (!changed) return;
    if (lastObjSentAt_ != 0 && timeDiff(now, lastObjSentAt_) < 350 && clamped.size() == objectives_.size() &&
        cleanText == objectiveText_)
        return;

    objectives_ = std::move(clamped);
    objectiveText_ = cleanText;
    lastObjSentAt_ = now;
    objectiveUpdates_++;

    StoryCoopEvent ev;
    ev.op = StoryCoopOp::ObjectivesSync;
    ev.seq = nextSeq_++;
    ev.blips = objectives_;
    ev.text = objectiveText_;
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
}

void StoryCoopSync::clearHostObjectives(uint32_t now) {
    if (!host_) return;
    if (objectives_.empty() && objectiveText_.empty()) return;
    setHostObjectives({}, {}, now);
}

void StoryCoopSync::setHostWorldBlips(const std::vector<WorldBlipEntry>& blips, uint32_t now) {
    if (!host_ || !cfg_.worldBlipsSync) return;
    std::vector<WorldBlipEntry> clean;
    clean.reserve(std::min(blips.size(), kMaxWorldBlips));
    for (const auto& b : blips) {
        if (b.sourceHandle == 0 || !finiteVec3(b.pos)) continue;
        clean.push_back(b);
        if (clean.size() >= kMaxWorldBlips) break;
    }
    std::sort(clean.begin(), clean.end(), [](const WorldBlipEntry& a, const WorldBlipEntry& b) {
        return a.sourceHandle < b.sourceHandle;
    });

    bool changed = (clean.size() != worldBlips_.size());
    if (!changed) {
        for (size_t i = 0; i < clean.size(); ++i) {
            const auto& a = clean[i];
            const auto& b = worldBlips_[i];
            if (a.sourceHandle != b.sourceHandle || a.spriteHash != b.spriteHash || a.styleHash != b.styleHash ||
                a.colorHash != b.colorHash || a.labelKeyHash != b.labelKeyHash || a.kind != b.kind ||
                distSq(a.pos, b.pos) > 16.f) {
                changed = true;
                break;
            }
        }
    }
    if (!changed) return;
    if (lastWorldBlipsSentAt_ != 0 && timeDiff(now, lastWorldBlipsSentAt_) < 450 &&
        clean.size() == worldBlips_.size()) {
        return;
    }

    worldBlips_ = std::move(clean);
    lastWorldBlipsSentAt_ = now ? now : 1u;
    worldBlipUpdates_++;

    StoryCoopEvent ev;
    ev.op = StoryCoopOp::WorldBlipsSync;
    ev.seq = nextSeq_++;
    ev.worldBlips = worldBlips_;
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
}

void StoryCoopSync::clearHostWorldBlips(uint32_t now) {
    if (!host_ || worldBlips_.empty()) return;
    setHostWorldBlips({}, now);
}

bool StoryCoopSync::triggerCheckpointReset(Vec3 pos, float headingRad, CheckpointReason reason,
                                           const std::string& label, uint32_t now) {
    (void)now;
    if (!host_ || !cfg_.missionObjectives || !finiteVec3(pos)) return false;
    checkpointsSynced_++;
    StoryCoopEvent ev;
    ev.op = StoryCoopOp::CheckpointReset;
    ev.seq = nextSeq_++;
    ev.pos = pos;
    ev.headingRad = headingRad;
    ev.checkpointReason = reason;
    ev.text = trimUtf8(label, kMaxStoryLabelBytes);
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
    setNotice("Checkpoint synced to partner", "Checkpoint an Partner übertragen", 0);
    return true;
}

bool StoryCoopSync::primaryObjectivePos(Vec3& out) const {
    if (objectives_.empty()) return false;
    for (const auto& b : objectives_) {
        if (b.flags & kObjBlipFlagPrimary) {
            out = b.pos;
            return true;
        }
    }
    out = objectives_.front().pos;
    return true;
}

// ---- S8.9 Solo-Only Mission & Spectator Camera ------------------------------------------------------------------

void StoryCoopSync::observeHostSoloMission(bool soloCandidate, uint32_t missionId, const std::string& reason,
                                           uint32_t now) {
    if (!host_ || soloManual_) return;
    if (soloCandidate) {
        if (!soloMissionActive_) {
            if (!soloCandActive_) {
                soloCandActive_ = true;
                soloCandSince_ = now;
                return;
            }
            if (timeDiff(now, soloCandSince_) >= static_cast<int32_t>(kSoloDetectDebounceMs)) {
                soloMissionActive_ = true;
                soloMissionId_ = missionId;
                soloReason_ = trimUtf8(reason, kMaxStoryLabelBytes);
                soloMissionsSeen_++;
                StoryCoopEvent ev;
                ev.op = StoryCoopOp::SoloMissionState;
                ev.seq = nextSeq_++;
                ev.active = true;
                ev.flagBool = cfg_.soloAutoSpectate;
                ev.paramU32 = missionId;
                ev.text = soloReason_;
                pending_.outgoingEvents.push_back(std::move(ev));
                coopEventsOut_++;
            }
        }
    } else {
        soloCandActive_ = false;
        if (soloMissionActive_) {
            soloMissionActive_ = false;
            soloReason_.clear();
            StoryCoopEvent ev;
            ev.op = StoryCoopOp::SoloMissionState;
            ev.seq = nextSeq_++;
            ev.active = false;
            ev.flagBool = false;
            ev.paramU32 = soloMissionId_;
            pending_.outgoingEvents.push_back(std::move(ev));
            coopEventsOut_++;
        }
    }
}

bool StoryCoopSync::setManualSoloMission(bool active, uint32_t missionId, const std::string& reason, uint32_t now) {
    (void)now;
    if (!host_) return false;
    soloManual_ = active;
    soloCandActive_ = false;
    if (active == soloMissionActive_) return false;
    soloMissionActive_ = active;
    soloMissionId_ = missionId;
    soloReason_ = active ? trimUtf8(reason, kMaxStoryLabelBytes) : std::string{};
    if (active) soloMissionsSeen_++;

    StoryCoopEvent ev;
    ev.op = StoryCoopOp::SoloMissionState;
    ev.seq = nextSeq_++;
    ev.active = active;
    ev.flagBool = cfg_.soloAutoSpectate;
    ev.paramU32 = missionId;
    ev.text = soloReason_;
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
    setNotice(active ? "Solo mission mode active" : "Solo mission mode ended",
              active ? "Ein-Figuren-Mission aktiv" : "Ein-Figuren-Mission beendet", 0);
    return true;
}

bool StoryCoopSync::setSpectatorMode(bool spectate, uint32_t now) {
    (void)now;
    if (host_) return false;
    if (spectate == spectating_) return false;
    spectating_ = spectate;
    StoryCoopEvent ev;
    ev.op = StoryCoopOp::SpectatorMode;
    ev.seq = nextSeq_++;
    ev.active = spectate;
    pending_.outgoingEvents.push_back(std::move(ev));
    coopEventsOut_++;
    setNotice(spectate ? "Spectating host camera (toggle in F4 for free-roam)"
                       : "Returned to free-roam",
              spectate ? "Zuschau-Kamera auf Host aktiv (F4 für Freigang)"
                       : "Zurück im Freigang",
              0);
    return true;
}

bool StoryCoopSync::toggleSpectatorMode(uint32_t now) {
    return setSpectatorMode(!spectating_, now);
}

// ---- Real-time stream Msg::StorySync = 16 -----------------------------------------------------------------------

bool StoryCoopSync::buildStreamFrame(uint32_t now, bool haveCam, Vec3 camPos, Vec3 camRotRad, float camFov,
                                     StorySyncState& out) {
    if (!host_) return false;
    const bool wantCut = cfg_.cutsceneSync && cutMode_ == CutscenePlaybackMode::HostPlaying;
    const bool wantCam = haveCam && (soloMissionActive_ || peerSpectating_) && finiteVec3(camPos) &&
                         finiteRotRad(camRotRad);
    const bool wantComp = cfg_.companionHints && companionActive_ && finiteVec3(companionPos_);
    Vec3 objPos{};
    const bool wantObj = cfg_.missionObjectives && primaryObjectivePos(objPos) && finiteVec3(objPos);

    if (!wantCut && !wantCam && !wantComp && !wantObj) return false;

    const int32_t minIntervalMs = wantCam ? 50 : 200;  // 20 Hz for spectate camera, 5 Hz otherwise
    if (lastStreamSentAt_ != 0 && timeDiff(now, lastStreamSentAt_) < minIntervalMs) return false;
    lastStreamSentAt_ = now;

    StorySyncState s;
    s.timeMs = now;
    if (wantCut) {
        s.flags |= kStorySyncCutscene;
        s.sceneHash = cutSceneHash_;
        s.cutsceneTimeMs = now - cutStartedAt_;
    }
    if (wantCam) {
        s.flags |= kStorySyncSpectateCam;
        s.camPos = camPos;
        s.camRotRad = camRotRad;
        s.camFov = std::isfinite(camFov) ? std::clamp(camFov, 15.f, 120.f) : 55.f;
    }
    if (wantComp) {
        s.flags |= kStorySyncCompanionHint;
        s.companionPos = companionPos_;
        s.companionKind = companionKind_;
    }
    if (wantObj) {
        s.flags |= kStorySyncObjectivePos;
        s.primaryObjPos = objPos;
    }
    streamOut_++;
    out = s;
    return true;
}

bool StoryCoopSync::onStreamFrame(const StorySyncState& s, uint32_t now) {
    streamIn_++;
    if (host_) return true;  // Host is authoritative for StorySync streams

    if ((s.flags & kStorySyncCutscene) && cutMode_ != CutscenePlaybackMode::Idle) {
        cutPeerTimeMs_ = s.cutsceneTimeMs;
        const uint32_t localElapsed = now - cutStartedAt_;
        cutDriftMs_ = static_cast<int32_t>(s.cutsceneTimeMs) - static_cast<int32_t>(localElapsed);
    }
    if (s.flags & kStorySyncSpectateCam) {
        spectateCam_.valid = true;
        spectateCam_.pos = s.camPos;
        spectateCam_.rotRad = s.camRotRad;
        spectateCam_.fov = s.camFov;
        spectateCam_.receivedAtMs = now;
    }
    if (s.flags & kStorySyncCompanionHint) {
        companionActive_ = s.companionKind != CompanionTaskKind::None;
        companionPos_ = s.companionPos;
        companionKind_ = s.companionKind;
    }
    if ((s.flags & kStorySyncObjectivePos) && !objectives_.empty()) {
        for (auto& b : objectives_) {
            if (b.flags & kObjBlipFlagPrimary) {
                b.pos = s.primaryObjPos;
                break;
            }
        }
    }
    return true;
}

// ---- Reliable event intake --------------------------------------------------------------------------------------

bool StoryCoopSync::onCutsceneEvent(const CutsceneEvent& ev, uint32_t now) {
    cutEventsIn_++;
    const uint32_t dedupKey =
        (static_cast<uint32_t>(ev.op) << 24) ^ (ev.sceneId * 2654435761u) ^ (static_cast<uint32_t>(ev.flags) << 16);
    if (ev.op != CutsceneOp::SkipVote && !rememberDedup(dedupKey)) return false;

    switch (ev.op) {
    case CutsceneOp::Start:
        if (host_ || !cfg_.cutsceneSync) return true;
        cutSceneId_ = ev.sceneId;
        cutSceneHash_ = ev.sceneHash;
        cutPlaybackList_ = ev.playbackListHash;
        cutOrigin_ = ev.origin;
        cutYawDeg_ = ev.yawDeg;
        cutStartedAt_ = now - ev.timeMs;
        cutPeerTimeMs_ = ev.timeMs;
        cutDriftMs_ = 0;
        localSkipVote_ = peerSkipVote_ = false;
        cutscenesSynced_++;
        if (ev.sceneHash != 0) {
            cutMode_ = CutscenePlaybackMode::GuestNative;
            pending_.startNativeCutscene = true;
            pending_.nativeCutsceneHash = ev.sceneHash;
            pending_.nativePlaybackListHash = ev.playbackListHash;
            pending_.nativeCutsceneOrigin = ev.origin;
            pending_.nativeCutsceneYawDeg = ev.yawDeg;
        } else {
            cutMode_ = CutscenePlaybackMode::GuestCurtain;
            cutscenesCurtain_++;
            pending_.startCurtainFade = true;
            CutsceneEvent st;
            st.op = CutsceneOp::GuestStatus;
            st.sceneId = cutSceneId_;
            st.flags = kCutFlagFallbackCurtain;
            pending_.outgoingCutscenes.push_back(std::move(st));
            cutEventsOut_++;
        }
        setNotice("Host cutscene started", "Zwischensequenz beim Host gestartet", 0);
        return true;

    case CutsceneOp::End:
        if (host_) return true;
        if (cutMode_ != CutscenePlaybackMode::Idle && (ev.sceneId == 0 || ev.sceneId == cutSceneId_)) {
            finishCutsceneLocal((ev.flags & kCutFlagSkipped) != 0, now);
            setNotice("Cutscene finished", "Zwischensequenz beendet", 0);
        }
        return true;

    case CutsceneOp::SkipVote:
        if (cutMode_ == CutscenePlaybackMode::Idle || (ev.sceneId != 0 && ev.sceneId != cutSceneId_)) return true;
        peerSkipVote_ = (ev.flags & kCutFlagWantSkip) != 0;
        peerSkipAt_ = now;
        if (host_ && peerSkipVote_ && localSkipVote_) {
            CutsceneEvent commit;
            commit.op = CutsceneOp::SkipCommit;
            commit.sceneId = cutSceneId_;
            commit.sceneHash = cutSceneHash_;
            commit.flags = kCutFlagSkipped;
            pending_.outgoingCutscenes.push_back(std::move(commit));
            cutEventsOut_++;
            finishCutsceneLocal(true, now);
            setNotice("Both agreed — skipping cutscene", "Beide einig — Zwischensequenz übersprungen", 0);
        } else if (peerSkipVote_) {
            setNotice("Partner wants to skip cutscene (F4 to agree)",
                      "Partner möchte Zwischensequenz überspringen (F4 zum Zustimmen)", 0);
        }
        return true;

    case CutsceneOp::SkipCommit:
        if (host_) return true;
        if (cutMode_ != CutscenePlaybackMode::Idle && (ev.sceneId == 0 || ev.sceneId == cutSceneId_)) {
            finishCutsceneLocal(true, now);
            setNotice("Cutscene skipped", "Zwischensequenz übersprungen", 0);
        }
        return true;

    case CutsceneOp::GuestStatus:
        if (!host_) return true;
        if (ev.flags & kCutFlagNativeLoaded) cutscenesNative_++;
        if (ev.flags & kCutFlagFallbackCurtain) cutscenesCurtain_++;
        return true;
    }
    return false;
}

bool StoryCoopSync::onStoryCoopEvent(const StoryCoopEvent& ev, uint32_t now) {
    (void)now;
    coopEventsIn_++;
    const uint32_t dedupKey = (static_cast<uint32_t>(ev.op) << 24) ^ (ev.seq * 2246822519u);
    if (!rememberDedup(dedupKey)) return false;

    switch (ev.op) {
    case StoryCoopOp::ObjectivesSync:
        if (host_ || !cfg_.missionObjectives) return true;
        objectives_ = ev.blips;
        objectiveText_ = ev.text;
        objectiveUpdates_++;
        if (!objectiveText_.empty()) {
            setNotice("Objective: " + objectiveText_, "Missionsziel: " + objectiveText_, 0);
        }
        return true;

    case StoryCoopOp::CheckpointReset:
        if (host_ || !cfg_.missionObjectives) return true;
        checkpointsSynced_++;
        pending_.haveCheckpointAction = true;
        pending_.checkpointAction = {ev.seq, ev.pos, ev.headingRad, ev.checkpointReason, ev.text};
        setNotice(std::string(checkpointReasonName(ev.checkpointReason, false)) + " — moving to checkpoint",
                  std::string(checkpointReasonName(ev.checkpointReason, true)) + " — zurück zum Checkpoint", 1);
        return true;

    case StoryCoopOp::SoloMissionState:
        if (host_) return true;
        soloMissionActive_ = ev.active;
        soloMissionId_ = ev.paramU32;
        soloReason_ = ev.text;
        if (ev.active) {
            soloMissionsSeen_++;
            // User's explicit S8.9 choice: automatically enter host spectator camera when a solo mission starts!
            if (cfg_.soloAutoSpectate && ev.flagBool) {
                if (!spectating_) {
                    spectating_ = true;
                    StoryCoopEvent reply;
                    reply.op = StoryCoopOp::SpectatorMode;
                    reply.seq = nextSeq_++;
                    reply.active = true;
                    pending_.outgoingEvents.push_back(std::move(reply));
                    coopEventsOut_++;
                }
                setNotice("Solo mission — spectating host (F4 for free-roam)",
                          "Ein-Figuren-Mission — Zuschau-Kamera aktiv (F4 für Freigang)", 0);
            } else {
                setNotice("Solo mission — free-roam (F4 to spectate host)",
                          "Ein-Figuren-Mission — Freigang (F4 zum Zuschauen)", 0);
            }
        } else {
            if (spectating_) {
                spectating_ = false;
                StoryCoopEvent reply;
                reply.op = StoryCoopOp::SpectatorMode;
                reply.seq = nextSeq_++;
                reply.active = false;
                pending_.outgoingEvents.push_back(std::move(reply));
                coopEventsOut_++;
            }
            spectateCam_.valid = false;
            setNotice("Solo mission ended — back to full co-op",
                      "Ein-Figuren-Mission beendet — zurück im vollen Koop", 0);
        }
        return true;

    case StoryCoopOp::CompanionHint:
        if (host_ || !cfg_.companionHints) return true;
        companionActive_ = ev.active;
        companionKind_ = ev.active ? ev.companionKind : CompanionTaskKind::None;
        companionPos_ = ev.pos;
        companionTargetNetId_ = ev.paramU32;
        companionText_ = ev.active ? ev.text : std::string{};
        companionHintsRecv_++;
        if (ev.active && !companionText_.empty()) {
            setNotice("Story cue: " + companionText_, "Begleiter-Hinweis: " + companionText_, 0);
        }
        return true;

    case StoryCoopOp::StoryDigest:
        havePeerDigest_ = true;
        peerFlowDigest_ = ev.flowDigest;
        peerStagedReady_ = (ev.digestFlags & kDigestStagedReady) != 0;
        if (haveLocalDigest_ && localFlowDigest_ != 0 && peerFlowDigest_ != 0 &&
            localFlowDigest_ != peerFlowDigest_) {
            setNotice("Story progress differs from partner — offer Story Copy in F4",
                      "Story-Fortschritt weicht ab — Story-Kopie in F4 anbieten", 1);
        }
        return true;

    case StoryCoopOp::SaveStageStatus:
        if (host_) {
            peerStagedReady_ = (ev.stageState == SaveStageState::Staged);
            if (ev.stageState == SaveStageState::Staged) {
                setNotice("Guest staged host save with auto-restore protection",
                          "Gast hat Host-Spielstand geschützt gestaged", 0);
            } else if (ev.stageState == SaveStageState::Restored) {
                setNotice("Guest restored original save protection",
                          "Gast hat Original-Spielstand wiederhergestellt", 0);
            }
        }
        return true;

    case StoryCoopOp::SpectatorMode:
        if (host_) {
            peerSpectating_ = ev.active;
        }
        return true;

    case StoryCoopOp::WorldBlipsSync:
        if (host_ || !cfg_.worldBlipsSync) return true;
        worldBlips_ = ev.worldBlips;
        worldBlipUpdates_++;
        return true;
    }
    return false;
}

StoryCoopDrain StoryCoopSync::tick(uint32_t now) {
    if (localSkipVote_ && timeDiff(now, localSkipAt_) >= static_cast<int32_t>(kSkipVoteTimeoutMs)) {
        localSkipVote_ = false;
    }
    if (peerSkipVote_ && timeDiff(now, peerSkipAt_) >= static_cast<int32_t>(kSkipVoteTimeoutMs)) {
        peerSkipVote_ = false;
    }
    if (cutMode_ != CutscenePlaybackMode::Idle &&
        timeDiff(now, cutStartedAt_) >= static_cast<int32_t>(kCutsceneMaxDurationMs)) {
        finishCutsceneLocal(false, now);
    }
    if (spectateCam_.valid && timeDiff(now, spectateCam_.receivedAtMs) >= static_cast<int32_t>(kSpectateCamStaleMs)) {
        spectateCam_.valid = false;
    }

    StoryCoopDrain out = std::move(pending_);
    pending_ = {};
    return out;
}

StoryCoopStats StoryCoopSync::stats(uint32_t now) const {
    StoryCoopStats s;
    s.autosaveLocked = autosaveLocked_;
    s.stagedReady = stagedReady_;
    s.peerStagedReady = peerStagedReady_;
    s.hasBackup = hasBackup_;
    s.localFlowDigest = localFlowDigest_;
    s.peerFlowDigest = peerFlowDigest_;
    s.flowDigestKnown = haveLocalDigest_ && havePeerDigest_ && localFlowDigest_ != 0 && peerFlowDigest_ != 0;
    s.flowDigestMatch = !s.flowDigestKnown || (localFlowDigest_ == peerFlowDigest_);
    s.stageState = stageState_;
    s.puppetReleaseActive = shouldReleasePuppet(now);
    s.companionHintActive = companionActive_;
    s.companionKind = companionKind_;
    s.companionPos = companionPos_;
    s.companionText = companionText_;
    s.companionHintsSent = companionHintsSent_;
    s.companionHintsRecv = companionHintsRecv_;
    s.cutsceneMode = cutMode_;
    s.cutsceneId = cutSceneId_;
    s.cutsceneHash = cutSceneHash_;
    s.cutsceneElapsedMs = cutMode_ != CutscenePlaybackMode::Idle ? (now - cutStartedAt_) : 0u;
    s.cutsceneDriftMs = cutDriftMs_;
    s.localSkipVote = localSkipVote_;
    s.peerSkipVote = peerSkipVote_;
    s.cutscenesSynced = cutscenesSynced_;
    s.cutscenesNative = cutscenesNative_;
    s.cutscenesCurtain = cutscenesCurtain_;
    s.cutscenesSkipped = cutscenesSkipped_;
    s.objectiveCount = static_cast<uint8_t>(objectives_.size());
    s.worldBlipCount = static_cast<uint8_t>(worldBlips_.size());
    s.objectiveText = objectiveText_;
    s.havePrimaryObjective = primaryObjectivePos(s.primaryObjectivePos);
    s.objectiveUpdates = objectiveUpdates_;
    s.worldBlipUpdates = worldBlipUpdates_;
    s.checkpointsSynced = checkpointsSynced_;
    s.soloMissionActive = soloMissionActive_;
    s.soloMissionReason = soloReason_;
    s.spectating = spectating_;
    s.peerSpectating = peerSpectating_;
    s.spectateCamFresh = spectateCam_.valid &&
                         timeDiff(now, spectateCam_.receivedAtMs) < static_cast<int32_t>(kSpectateCamStaleMs);
    s.soloMissionsSeen = soloMissionsSeen_;
    s.streamIn = streamIn_;
    s.streamOut = streamOut_;
    s.cutEventsIn = cutEventsIn_;
    s.cutEventsOut = cutEventsOut_;
    s.coopEventsIn = coopEventsIn_;
    s.coopEventsOut = coopEventsOut_;
    s.dupesBlocked = dupesBlocked_;
    return s;
}

// ---- Pure-core S8.1*/S8.8/S8.9 deterministic helpers ------------------------------------------------------------

namespace {

bool parseHex8(const std::string& tok, uint32_t& out) {
    if (tok.size() != 8) return false;
    uint32_t v = 0;
    for (unsigned char c : tok) {
        v <<= 4;
        if (c >= '0' && c <= '9') v |= static_cast<uint32_t>(c - '0');
        else if (c >= 'A' && c <= 'F') v |= static_cast<uint32_t>(c - 'A' + 10);
        else if (c >= 'a' && c <= 'f') v |= static_cast<uint32_t>(c - 'a' + 10);
        else return false;
    }
    out = v;
    return true;
}

void parseFlowNodeLines(const char* text, std::vector<uint32_t>& outIds, bool& truncated) {
    outIds.clear();
    truncated = false;
    if (!text || text[0] == '\0') return;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.find("(listed ") != std::string::npos) {
            truncated = true;
            continue;
        }
        // Only accept pure 8-hex-digit node-ID lines (automatically skips ASLR/heap header and error lines).
        std::istringstream ls(line);
        std::string tok;
        std::vector<uint32_t> lineIds;
        bool lineOk = true;
        while (ls >> tok) {
            uint32_t id = 0;
            if (!parseHex8(tok, id)) {
                lineOk = false;
                break;
            }
            lineIds.push_back(id);
        }
        if (lineOk && !lineIds.empty()) {
            outIds.insert(outIds.end(), lineIds.begin(), lineIds.end());
        }
    }
    std::sort(outIds.begin(), outIds.end());
    outIds.erase(std::unique(outIds.begin(), outIds.end()), outIds.end());
}

void fnvMixByte(uint64_t& h, uint8_t b) {
    h ^= b;
    h *= 1099511628211ull;
}

void fnvMixU32(uint64_t& h, uint32_t v) {
    fnvMixByte(h, static_cast<uint8_t>(v & 0xFFu));
    fnvMixByte(h, static_cast<uint8_t>((v >> 8) & 0xFFu));
    fnvMixByte(h, static_cast<uint8_t>((v >> 16) & 0xFFu));
    fnvMixByte(h, static_cast<uint8_t>((v >> 24) & 0xFFu));
}

}  // namespace

uint64_t computeFlowDigestFromOutput(const char* activeText, const char* finishedText) {
    std::vector<uint32_t> activeIds;
    std::vector<uint32_t> finishedIds;
    bool actTrunc = false;
    bool finTrunc = false;
    parseFlowNodeLines(activeText, activeIds, actTrunc);
    parseFlowNodeLines(finishedText, finishedIds, finTrunc);

    // A truncated hash-table dump depends on per-process dictionary bucket order; never mix a partial set!
    if (finTrunc) finishedIds.clear();
    if (actTrunc) activeIds.clear();
    if (activeIds.empty() && finishedIds.empty()) return 0;

    uint64_t h = 14695981039346656037ull;
    fnvMixByte(h, 'A');
    fnvMixU32(h, static_cast<uint32_t>(activeIds.size()));
    for (uint32_t id : activeIds) fnvMixU32(h, id);
    if (!finishedIds.empty()) {
        fnvMixByte(h, 'F');
        fnvMixU32(h, static_cast<uint32_t>(finishedIds.size()));
        for (uint32_t id : finishedIds) fnvMixU32(h, id);
    }
    return h != 0 ? h : 1ull;
}

std::string findNewestBackupName(const char* backupList, const char* reason) {
    if (!backupList || backupList[0] == '\0' || !reason || reason[0] == '\0') return {};
    const std::string want(reason);
    const std::string suffix = "-" + want;
    std::istringstream iss(backupList);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const size_t tab = line.find('\t');
        const std::string name = (tab == std::string::npos) ? line : line.substr(0, tab);
        const std::string rsn = (tab == std::string::npos) ? std::string{} : line.substr(tab + 1);
        if (name.empty()) continue;
        if (name.find('\\') != std::string::npos || name.find('/') != std::string::npos ||
            name.find("..") != std::string::npos) {
            continue;
        }
        const bool reasonMatch = !rsn.empty() ? (rsn == want)
                                              : (name.size() > suffix.size() &&
                                                 name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0);
        if (reasonMatch) return name;
    }
    return {};
}

bool shouldTriggerCheckpointTeleport(Vec3 prevPos, uint32_t prevMs, Vec3 curPos, uint32_t curMs) {
    if (!finiteVec3(prevPos) || !finiteVec3(curPos)) return false;
    const int32_t dtMs = static_cast<int32_t>(curMs - prevMs);
    if (dtMs <= 0 || dtMs > 2000) return false;
    const float dist = length(curPos - prevPos);
    if (dist <= 120.f || dist >= 15000.f) return false;
    const float speedMps = dist / (static_cast<float>(dtMs) * 0.001f);
    return speedMps > 160.f;
}

bool shouldDetectAutoSoloMission(bool missionActive, bool cutscenePlaying, bool secPresent,
                                 bool secWasPresentBeforeMission, bool otherProtagCheckKnown,
                                 bool otherProtagAvailBeforeMission, bool otherProtagAvailNow) {
    if (!missionActive || cutscenePlaying) return false;
    if (otherProtagCheckKnown) {
        return otherProtagAvailBeforeMission && !otherProtagAvailNow && !secPresent;
    }
    return secWasPresentBeforeMission && !secPresent;
}

}  // namespace luzlink
