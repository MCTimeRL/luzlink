#include "luzlink/presence.h"

#include <algorithm>
#include <cmath>

namespace luzlink {

namespace {

bool finiteVec3(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x) <= kWorldLimit && std::fabs(p.y) <= kWorldLimit && std::fabs(p.z) <= kWorldLimit;
}

int32_t qPos(float v) {
    if (!std::isfinite(v)) return 0;
    const double s = std::clamp(static_cast<double>(v), -static_cast<double>(kWorldLimit),
                                static_cast<double>(kWorldLimit)) / kPosStep;
    return static_cast<int32_t>(std::round(s));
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

std::string trimUtf8(const std::string& s, size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    size_t n = maxBytes;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0u) == 0x80u) --n;
    return s.substr(0, n);
}

}  // namespace

const char* presenceOpName(PresenceOp op) {
    switch (op) {
    case PresenceOp::InteriorEnter: return "InteriorEnter";
    case PresenceOp::InteriorRoomChange: return "InteriorRoomChange";
    case PresenceOp::InteriorExit: return "InteriorExit";
    case PresenceOp::ActivityState: return "ActivityState";
    case PresenceOp::ActivityInvite: return "ActivityInvite";
    case PresenceOp::ActivityInviteReply: return "ActivityInviteReply";
    case PresenceOp::ActivityResult: return "ActivityResult";
    default: return "?";
    }
}

const char* sideActivityName(SideActivityKind k, bool german) {
    switch (k) {
    case SideActivityKind::None: return german ? "Keine" : "None";
    case SideActivityKind::Scenario: return german ? "Szenario" : "Scenario";
    case SideActivityKind::Minigame: return german ? "Minispiel" : "Minigame";
    case SideActivityKind::StreetRace: return german ? "Straßenrennen" : "Street race";
    case SideActivityKind::Sports: return german ? "Sport" : "Sports";
    case SideActivityKind::HuntingFishing: return german ? "Jagd & Angeln" : "Hunting & fishing";
    case SideActivityKind::ArcadeBar: return german ? "Bar & Arcade" : "Bar & arcade";
    case SideActivityKind::Gym: return german ? "Fitnessstudio" : "Gym";
    case SideActivityKind::FreeroamEvent: return german ? "Nebenaktivität" : "Side activity";
    default: return "?";
    }
}

// ---- Wire codec on Ev::Presence = 25 ----------------------------------------------------------------------------

std::vector<uint8_t> encodeEvent(const PresenceEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Presence));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(e.flags);
    w.u32(e.seq);
    w.u32(e.interiorId);
    w.u32(e.roomKey);
    writeVec3(w, e.pos);
    w.u8(static_cast<uint8_t>(e.activity));
    w.u32(e.inviteId);
    w.i32(e.score);
    w.str(trimUtf8(e.label, kMaxPresenceLabelBytes));
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, PresenceEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Presence)) return false;
    if (message.size() < 37) return false;
    Reader r(message.data() + 2, message.size() - 2);
    PresenceEvent e;
    const uint8_t opByte = r.u8();
    e.flags = r.u8();
    e.seq = r.u32();
    e.interiorId = r.u32();
    e.roomKey = r.u32();
    if (!readVec3(r, e.pos)) return false;
    const uint8_t actByte = r.u8();
    e.inviteId = r.u32();
    e.score = r.i32();
    e.label = r.str();
    if (!r.ok() || !r.atEnd()) return false;
    if (opByte < static_cast<uint8_t>(PresenceOp::InteriorEnter) ||
        opByte > static_cast<uint8_t>(PresenceOp::ActivityResult))
        return false;
    if (actByte > static_cast<uint8_t>(SideActivityKind::FreeroamEvent)) return false;
    if ((e.flags & ~0x1Fu) != 0) return false;
    if (e.label.size() > kMaxPresenceLabelBytes) return false;
    e.op = static_cast<PresenceOp>(opByte);
    e.activity = static_cast<SideActivityKind>(actByte);
    out = std::move(e);
    return true;
}

// ---- PresenceSync state machine ---------------------------------------------------------------------------------

void PresenceSync::reset(uint32_t now) {
    (void)now;
    nextSeq_ = 1;
    nextInviteId_ = 1;
    dedupRing_.fill(0);
    dedupPos_ = 0;
    dupesBlocked_ = 0;

    localInt_ = {};
    peerInt_ = {};
    candIntActive_ = false;
    candInteriorId_ = 0;
    candRoomKey_ = 0;
    candIntSince_ = 0;
    lastPortalRefreshAt_ = 0;
    interiorEntersSent_ = interiorEntersRecv_ = 0;
    roomChangesSent_ = roomChangesRecv_ = 0;
    portalRefreshes_ = interiorsPinned_ = interiorsUnpinned_ = 0;

    localAct_ = {};
    peerAct_ = {};
    localActManual_ = false;
    candActActive_ = false;
    candActSince_ = 0;
    candActEndPending_ = false;
    candActEndSince_ = 0;
    invite_ = {};
    activitiesSent_ = activitiesRecv_ = 0;
    invitesSent_ = invitesRecv_ = invitesAccepted_ = resultsShared_ = 0;

    eventsIn_ = eventsOut_ = 0;
    pending_ = {};
}

void PresenceSync::configure(const PresenceConfig& cfg) { cfg_ = cfg; }

bool PresenceSync::rememberDedup(uint32_t key) {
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

void PresenceSync::setNotice(const std::string& en, const std::string& de, int tone) {
    pending_.noticeEn = en;
    pending_.noticeDe = de;
    pending_.noticeTone = tone;
}

// ---- S9.2 Interior & Portal-Tracker Logic -----------------------------------------------------------------------

void PresenceSync::observeLocalInterior(uint32_t interiorId, uint32_t roomKey, Vec3 pos, uint32_t now) {
    if (!cfg_.interiorsEnabled || !finiteVec3(pos)) return;
    const bool insideNow = interiorId != 0;
    if (insideNow == localInt_.inside && interiorId == localInt_.interiorId && roomKey == localInt_.roomKey) {
        candIntActive_ = false;
        if (insideNow) localInt_.pos = pos;
        return;
    }

    if (!candIntActive_ || candInteriorId_ != interiorId || candRoomKey_ != roomKey) {
        candIntActive_ = true;
        candInteriorId_ = interiorId;
        candRoomKey_ = roomKey;
        candIntSince_ = now;
        return;
    }
    if (timeDiff(now, candIntSince_) < static_cast<int32_t>(kPortalDebounceMs)) return;

    candIntActive_ = false;
    PresenceEvent ev;
    ev.seq = nextSeq_++;
    ev.interiorId = interiorId;
    ev.roomKey = roomKey;
    ev.pos = pos;

    if (!localInt_.inside && insideNow) {
        ev.op = PresenceOp::InteriorEnter;
        ev.flags = kPresFlagActive;
        interiorEntersSent_++;
    } else if (localInt_.inside && insideNow && localInt_.interiorId == interiorId) {
        ev.op = PresenceOp::InteriorRoomChange;
        ev.flags = kPresFlagActive;
        roomChangesSent_++;
    } else if (localInt_.inside && insideNow && localInt_.interiorId != interiorId) {
        ev.op = PresenceOp::InteriorEnter;
        ev.flags = kPresFlagActive;
        interiorEntersSent_++;
    } else {
        ev.op = PresenceOp::InteriorExit;
        ev.flags = 0;
    }

    localInt_.inside = insideNow;
    localInt_.interiorId = interiorId;
    localInt_.roomKey = insideNow ? roomKey : 0u;
    localInt_.pos = pos;
    localInt_.changedAtMs = now;

    pending_.outgoing.push_back(std::move(ev));
    eventsOut_++;
}

bool PresenceSync::requestPortalRefreshIfNeeded(uint32_t now) {
    if (!cfg_.interiorsEnabled || !cfg_.portalRefreshEnabled || !peerInt_.inside) return false;
    if (lastPortalRefreshAt_ != 0 && timeDiff(now, lastPortalRefreshAt_) < static_cast<int32_t>(kPortalRefreshCooldownMs))
        return false;
    lastPortalRefreshAt_ = now;
    pending_.refreshPuppetPortal = true;
    pending_.refreshRemoteInteriorId = peerInt_.interiorId;
    pending_.refreshRoomKey = peerInt_.roomKey;
    pending_.refreshCoord = peerInt_.pos;
    portalRefreshes_++;
    return true;
}

void PresenceSync::noteInteriorPinChange(bool pinned) {
    if (pinned) interiorsPinned_++;
    else interiorsUnpinned_++;
}

// ---- S9.3 Parallel Side Activities Logic ------------------------------------------------------------------------

void PresenceSync::emitActivityState(uint32_t now) {
    (void)now;
    PresenceEvent ev;
    ev.op = PresenceOp::ActivityState;
    ev.seq = nextSeq_++;
    ev.interiorId = localAct_.interiorId;
    ev.pos = localAct_.pos;
    ev.activity = localAct_.active ? localAct_.kind : SideActivityKind::None;
    ev.flags = static_cast<uint8_t>((localAct_.active ? kPresFlagActive : 0u) |
                                    (localAct_.isolated ? kPresFlagIsolated : 0u) |
                                    (localActManual_ ? kPresFlagManual : 0u));
    ev.label = trimUtf8(localAct_.label, kMaxPresenceLabelBytes);
    pending_.outgoing.push_back(std::move(ev));
    activitiesSent_++;
    eventsOut_++;
}

void PresenceSync::observeLocalActivity(bool scenarioActive, bool missionActive, uint32_t interiorId, Vec3 pos,
                                        uint32_t now) {
    if (!cfg_.sideActivitiesEnabled || localActManual_ || !finiteVec3(pos)) return;
    const bool candidate = scenarioActive && !missionActive;
    if (candidate) {
        candActEndPending_ = false;
        if (!localAct_.active) {
            if (!candActActive_) {
                candActActive_ = true;
                candActSince_ = now;
                return;
            }
            if (timeDiff(now, candActSince_) >= static_cast<int32_t>(kActivityStartDebounceMs)) {
                candActActive_ = false;
                localAct_.active = true;
                localAct_.isolated = true;
                localAct_.kind = interiorId != 0 ? SideActivityKind::ArcadeBar : SideActivityKind::Scenario;
                localAct_.interiorId = interiorId;
                localAct_.pos = pos;
                localAct_.startedAtMs = now;
                localAct_.label = sideActivityName(localAct_.kind, false);
                emitActivityState(now);
            }
        } else {
            localAct_.pos = pos;
            localAct_.interiorId = interiorId;
        }
    } else {
        candActActive_ = false;
        if (localAct_.active) {
            if (!candActEndPending_) {
                candActEndPending_ = true;
                candActEndSince_ = now;
                return;
            }
            if (timeDiff(now, candActEndSince_) >= static_cast<int32_t>(kActivityEndDebounceMs)) {
                candActEndPending_ = false;
                localAct_.active = false;
                localAct_.isolated = false;
                localAct_.kind = SideActivityKind::None;
                localAct_.label.clear();
                emitActivityState(now);
            }
        }
    }
}

bool PresenceSync::startManualActivity(SideActivityKind kind, const std::string& label, uint32_t interiorId, Vec3 pos,
                                       uint32_t now) {
    if (!cfg_.sideActivitiesEnabled || kind == SideActivityKind::None || !finiteVec3(pos)) return false;
    localActManual_ = true;
    candActActive_ = candActEndPending_ = false;
    localAct_.active = true;
    localAct_.isolated = (kind == SideActivityKind::Minigame || kind == SideActivityKind::ArcadeBar ||
                          kind == SideActivityKind::Gym || kind == SideActivityKind::Scenario);
    localAct_.kind = kind;
    localAct_.interiorId = interiorId;
    localAct_.pos = pos;
    localAct_.startedAtMs = now;
    localAct_.label = trimUtf8(label.empty() ? std::string(sideActivityName(kind, false)) : label,
                               kMaxPresenceLabelBytes);
    emitActivityState(now);
    setNotice("Side activity started: " + localAct_.label,
              "Nebenaktivität gestartet: " + std::string(sideActivityName(kind, true)), 0);
    return true;
}

bool PresenceSync::endManualActivity(int32_t score, bool won, uint32_t now) {
    if (!localAct_.active) return false;
    const SideActivityKind prevKind = localAct_.kind;
    const std::string prevLabel = localAct_.label;
    const Vec3 prevPos = localAct_.pos;
    const uint32_t prevInt = localAct_.interiorId;

    localActManual_ = false;
    localAct_.active = false;
    localAct_.isolated = false;
    localAct_.kind = SideActivityKind::None;
    localAct_.label.clear();
    emitActivityState(now);

    if (score != 0 || won) {
        PresenceEvent res;
        res.op = PresenceOp::ActivityResult;
        res.seq = nextSeq_++;
        res.interiorId = prevInt;
        res.pos = prevPos;
        res.activity = prevKind;
        res.score = score;
        res.flags = won ? kPresFlagWon : 0u;
        res.label = trimUtf8(prevLabel, kMaxPresenceLabelBytes);
        pending_.outgoing.push_back(std::move(res));
        resultsShared_++;
        eventsOut_++;
    }
    setNotice("Side activity finished", "Nebenaktivität beendet", 0);
    return true;
}

bool PresenceSync::sendInvite(Vec3 pos, uint32_t interiorId, const std::string& label, uint32_t now) {
    if (!finiteVec3(pos)) return false;
    const uint32_t id = nextInviteId_++;
    invite_ = {};
    invite_.active = true;
    invite_.outgoing = true;
    invite_.inviteId = id;
    invite_.activity = localAct_.active ? localAct_.kind : SideActivityKind::FreeroamEvent;
    invite_.interiorId = interiorId;
    invite_.targetPos = pos;
    invite_.label = trimUtf8(label.empty() ? (localAct_.active ? localAct_.label : std::string("Join me")) : label,
                             kMaxPresenceLabelBytes);
    invite_.createdAtMs = now;

    PresenceEvent ev;
    ev.op = PresenceOp::ActivityInvite;
    ev.seq = nextSeq_++;
    ev.inviteId = id;
    ev.activity = invite_.activity;
    ev.interiorId = interiorId;
    ev.pos = pos;
    ev.label = invite_.label;
    ev.flags = kPresFlagActive;
    pending_.outgoing.push_back(std::move(ev));
    invitesSent_++;
    eventsOut_++;
    setNotice("Sent 30 s activity/interior invite to partner",
              "30-s-Einladung in Innenraum/Aktivität gesendet", 0);
    return true;
}

bool PresenceSync::replyInvite(bool accept, uint32_t now, Vec3* outTargetPos) {
    if (!invite_.active || invite_.outgoing) return false;
    if (timeDiff(now, invite_.createdAtMs) >= static_cast<int32_t>(kInviteExpiryMs)) {
        invite_.active = false;
        return false;
    }
    PresenceEvent ev;
    ev.op = PresenceOp::ActivityInviteReply;
    ev.seq = nextSeq_++;
    ev.inviteId = invite_.inviteId;
    ev.activity = invite_.activity;
    ev.interiorId = invite_.interiorId;
    ev.pos = invite_.targetPos;
    ev.flags = accept ? kPresFlagAccepted : 0u;
    pending_.outgoing.push_back(std::move(ev));
    eventsOut_++;

    if (accept) {
        invitesAccepted_++;
        if (outTargetPos) *outTargetPos = invite_.targetPos;
        if (invite_.interiorId != 0 && cfg_.interiorsEnabled) {
            pending_.pinInterior = true;
            pending_.pinRemoteInteriorId = invite_.interiorId;
            pending_.pinCoord = invite_.targetPos;
        }
        setNotice("Joining partner via SkyCam", "Fliege per SkyCam zum Partner", 1);
    } else {
        setNotice("Declined partner's invite", "Partner-Einladung abgelehnt", 0);
    }
    invite_.active = false;
    return true;
}

// ---- Wire Intake & Tick -----------------------------------------------------------------------------------------

bool PresenceSync::onEvent(const PresenceEvent& ev, uint32_t now) {
    eventsIn_++;
    const uint32_t dedupKey = (static_cast<uint32_t>(ev.op) << 24) ^ (ev.seq * 2654435761u);
    if (!rememberDedup(dedupKey)) return false;

    switch (ev.op) {
    case PresenceOp::InteriorEnter:
    case PresenceOp::InteriorRoomChange:
        if (!cfg_.interiorsEnabled) return true;
        peerInt_.inside = true;
        peerInt_.interiorId = ev.interiorId;
        peerInt_.roomKey = ev.roomKey;
        peerInt_.pos = ev.pos;
        peerInt_.changedAtMs = now;
        if (ev.op == PresenceOp::InteriorEnter) {
            interiorEntersRecv_++;
            pending_.pinInterior = true;
            pending_.pinRemoteInteriorId = ev.interiorId;
            pending_.pinCoord = ev.pos;
        } else {
            roomChangesRecv_++;
        }
        if (cfg_.portalRefreshEnabled) {
            lastPortalRefreshAt_ = now;
            pending_.refreshPuppetPortal = true;
            pending_.refreshRemoteInteriorId = ev.interiorId;
            pending_.refreshRoomKey = ev.roomKey;
            pending_.refreshCoord = ev.pos;
            portalRefreshes_++;
        }
        return true;

    case PresenceOp::InteriorExit:
        if (!cfg_.interiorsEnabled) return true;
        peerInt_.inside = false;
        peerInt_.interiorId = 0;
        peerInt_.roomKey = 0;
        peerInt_.pos = ev.pos;
        peerInt_.changedAtMs = now;
        pending_.clearPuppetRoom = true;
        pending_.unpinInterior = true;
        return true;

    case PresenceOp::ActivityState:
        if (!cfg_.sideActivitiesEnabled) return true;
        activitiesRecv_++;
        peerAct_.active = (ev.flags & kPresFlagActive) != 0;
        peerAct_.isolated = (ev.flags & kPresFlagIsolated) != 0;
        peerAct_.kind = peerAct_.active ? ev.activity : SideActivityKind::None;
        peerAct_.pos = ev.pos;
        peerAct_.interiorId = ev.interiorId;
        peerAct_.label = peerAct_.active ? ev.label : std::string{};
        if (peerAct_.active) {
            peerAct_.startedAtMs = now;
            const std::string enName = peerAct_.label.empty() ? sideActivityName(peerAct_.kind, false) : peerAct_.label;
            const std::string deName = sideActivityName(peerAct_.kind, true);
            setNotice("Partner started: " + enName, "Partner spielt: " + deName, 0);
        }
        return true;

    case PresenceOp::ActivityInvite:
        invitesRecv_++;
        invite_ = {};
        invite_.active = true;
        invite_.outgoing = false;
        invite_.inviteId = ev.inviteId;
        invite_.activity = ev.activity;
        invite_.interiorId = ev.interiorId;
        invite_.targetPos = ev.pos;
        invite_.label = ev.label;
        invite_.createdAtMs = now;
        setNotice("Partner invited you: " + (ev.label.empty() ? std::string("Join me") : ev.label) + " (F4)",
                  "Partner lädt dich ein: " + (ev.label.empty() ? std::string("Komm dazu") : ev.label) + " (F4)", 1);
        return true;

    case PresenceOp::ActivityInviteReply:
        if (invite_.active && invite_.outgoing && invite_.inviteId == ev.inviteId) {
            const bool acc = (ev.flags & kPresFlagAccepted) != 0;
            if (acc) {
                invitesAccepted_++;
                setNotice("Partner accepted your invite and is flying over",
                          "Partner hat deine Einladung angenommen und fliegt her", 1);
            } else {
                setNotice("Partner declined your invite", "Partner hat deine Einladung abgelehnt", 0);
            }
            invite_.active = false;
        }
        return true;

    case PresenceOp::ActivityResult:
        if (!cfg_.sideActivitiesEnabled) return true;
        resultsShared_++;
        {
            const bool won = (ev.flags & kPresFlagWon) != 0;
            const std::string actEn = ev.label.empty() ? sideActivityName(ev.activity, false) : ev.label;
            const std::string actDe = sideActivityName(ev.activity, true);
            setNotice("Partner finished " + actEn + (won ? " (Won!)" : "") +
                          (ev.score != 0 ? " · Score " + std::to_string(ev.score) : ""),
                      "Partner beendete " + actDe + (won ? " (Gewonnen!)" : "") +
                          (ev.score != 0 ? " · Punkte " + std::to_string(ev.score) : ""),
                      won ? 1 : 0);
        }
        return true;
    }
    return false;
}

PresenceDrain PresenceSync::tick(uint32_t now) {
    if (invite_.active && timeDiff(now, invite_.createdAtMs) >= static_cast<int32_t>(kInviteExpiryMs)) {
        invite_.active = false;
    }
    PresenceDrain out = std::move(pending_);
    pending_ = {};
    return out;
}

bool PresenceSync::shouldMuteSyncMonitor(uint32_t now) const {
    if (peerAct_.active && peerAct_.isolated) return true;
    if (localAct_.active && localAct_.isolated) return true;
    if (peerInt_.changedAtMs != 0 && timeDiff(now, peerInt_.changedAtMs) >= 0 &&
        timeDiff(now, peerInt_.changedAtMs) < static_cast<int32_t>(kPortalMuteWindowMs))
        return true;
    return false;
}

PresenceStats PresenceSync::stats(uint32_t now) const {
    (void)now;
    PresenceStats s;
    s.localInterior = localInt_;
    s.peerInterior = peerInt_;
    s.sameInterior = localInt_.inside && peerInt_.inside &&
                     ((localInt_.interiorId != 0 && localInt_.interiorId == peerInt_.interiorId) ||
                      length(localInt_.pos - peerInt_.pos) < 35.f);
    s.interiorEntersSent = interiorEntersSent_;
    s.interiorEntersRecv = interiorEntersRecv_;
    s.roomChangesSent = roomChangesSent_;
    s.roomChangesRecv = roomChangesRecv_;
    s.portalRefreshesTriggered = portalRefreshes_;
    s.interiorsPinned = interiorsPinned_;
    s.interiorsUnpinned = interiorsUnpinned_;
    s.localActivity = localAct_;
    s.peerActivity = peerAct_;
    s.parallelActivitiesActive = localAct_.active && peerAct_.active;
    s.activitiesSent = activitiesSent_;
    s.activitiesRecv = activitiesRecv_;
    s.invitesSent = invitesSent_;
    s.invitesRecv = invitesRecv_;
    s.invitesAccepted = invitesAccepted_;
    s.resultsShared = resultsShared_;
    s.eventsIn = eventsIn_;
    s.eventsOut = eventsOut_;
    s.dupesBlocked = dupesBlocked_;
    return s;
}

}  // namespace luzlink
