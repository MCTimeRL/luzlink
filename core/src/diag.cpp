#include "luzlink/diag.h"
#include "luzlink/vehicles.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "luzlink/events.h"
#include "luzlink/wire.h"

namespace luzlink {

namespace {

uint32_t deltaU32(uint32_t cur, uint32_t prev, bool havePrev) {
    if (!havePrev) return 0;
    return cur >= prev ? cur - prev : cur;
}

int circularMinuteDiff(uint16_t a, uint16_t b) {
    const int d = std::abs(static_cast<int>(a) - static_cast<int>(b));
    return std::min(d, 1440 - d);
}

std::string fmtFloat(const char* fmt, float v) {
    char b[64];
    std::snprintf(b, sizeof(b), fmt, v);
    return b;
}

}  // namespace

MsgKind msgKindOf(uint8_t msgType) {
    switch (static_cast<Msg>(msgType)) {
    case Msg::Ped: return MsgKind::Ped;
    case Msg::Vehicle: return MsgKind::Vehicle;
    case Msg::Combat: return MsgKind::Combat;
    case Msg::World: return MsgKind::World;
    case Msg::Entity: return MsgKind::Entity;
    case Msg::Animation: return MsgKind::Animation;
    case Msg::Vitals: return MsgKind::Vitals;
    case Msg::Appearance: return MsgKind::Appearance;
    case Msg::Population: return MsgKind::Population;
    case Msg::FarPresence: return MsgKind::FarPresence;
    case Msg::VehicleDetail: return MsgKind::VehicleDetail;
    case Msg::AimOrMelee: return MsgKind::AimOrMelee;
    case Msg::StorySync: return MsgKind::StorySync;
    default: return MsgKind::Other;
    }
}

EvKind evKindOf(uint8_t evKind) {
    switch (static_cast<Ev>(evKind)) {
    case Ev::Profile: return EvKind::Profile;
    case Ev::World: return EvKind::World;
    case Ev::Probe: return EvKind::Probe;
    case Ev::ProbeEcho: return EvKind::ProbeEcho;
    case Ev::Notice: return EvKind::Notice;
    case Ev::Role: return EvKind::Role;
    case Ev::Pause: return EvKind::Pause;
    case Ev::Motion: return EvKind::Motion;
    case Ev::Entity: return EvKind::Entity;
    case Ev::Animation: return EvKind::Animation;
    case Ev::SyncCheck: return EvKind::SyncCheck;
    case Ev::Vitals: return EvKind::Vitals;
    case Ev::Appearance: return EvKind::Appearance;
    case Ev::ProjectileExplosion: return EvKind::ProjectileExplosion;
    case Ev::Wanted: return EvKind::Wanted;
    case Ev::WorldProp: return EvKind::WorldProp;
    case Ev::WorldState: return EvKind::WorldState;
    case Ev::VehicleAction: return EvKind::VehicleAction;
    case Ev::Comms: return EvKind::Comms;
    case Ev::Damage: return EvKind::Damage;
    case Ev::Melee: return EvKind::Melee;
    case Ev::Downed: return EvKind::Downed;
    case Ev::Robbery: return EvKind::Robbery;
    case Ev::SaveTransfer: return EvKind::SaveTransfer;
    case Ev::MissionState: return EvKind::MissionState;
    case Ev::Dialogue: return EvKind::Dialogue;
    case Ev::Cutscene: return EvKind::Cutscene;
    case Ev::Economy: return EvKind::Economy;
    case Ev::Presence: return EvKind::Presence;
    case Ev::Resync: return EvKind::Resync;
    case Ev::Interaction: return EvKind::Interaction;
    case Ev::MapUi: return EvKind::MapUi;
    case Ev::PhoneTrade: return EvKind::PhoneTrade;
    case Ev::Friend: return EvKind::Friend;
    default: return EvKind::Other;
    }
}

const char* ctrlKindName(CtrlKind k) {
    static const char* const names[] = {"Hello", "Welcome", "Refuse", "Data", "Bye", "Ping", "Pong"};
    const size_t i = static_cast<size_t>(k);
    return i < static_cast<size_t>(CtrlKind::Count) ? names[i] : "?";
}

const char* msgKindName(MsgKind k) {
    static const char* const names[] = {"Ped",    "Vehicle",    "Combat",     "World", "Animation",
                                        "Entity", "Vitals",     "Appearance", "Population", "FarPresence", "VehicleDetail", "AimOrMelee", "StorySync", "Other"};
    const size_t i = static_cast<size_t>(k);
    return i < static_cast<size_t>(MsgKind::Count) ? names[i] : "?";
}

const char* evKindName(EvKind k) {
    static const char* const names[] = {"Profile",   "World",     "Probe",  "ProbeEcho", "Notice", "Role",   "Pause",
                                        "Motion",    "SyncCheck", "Animation", "Entity", "Vitals", "Appearance",
                                        "Explosion", "Wanted",    "WorldProp", "WorldState", "VehicleAction", "Comms",
                                        "Damage",    "Melee",     "Downed",    "Robbery",   "Economy", "SaveTransfer", "MissionState", "Cutscene", "Dialogue", "Presence", "Resync", "Interaction", "MapUi", "PhoneTrade", "Friend", "Other"};
    const size_t i = static_cast<size_t>(k);
    return i < static_cast<size_t>(EvKind::Count) ? names[i] : "?";
}

const char* syncLevelName(SyncLevel l, bool german) {
    switch (l) {
    case SyncLevel::Ok: return german ? "Synchron" : "In sync";
    case SyncLevel::Drift: return german ? "Abweichung" : "Drift";
    case SyncLevel::Desync: return "DESYNC";
    default: return "?";
    }
}

const char* syncAxisName(SyncAxis a, bool german) {
    switch (a) {
    case SyncAxis::LocalPuppet: return german ? "Puppe" : "Puppet";
    case SyncAxis::Playout: return "Playout";
    case SyncAxis::RemotePos: return german ? "Spiegel" : "Mirror";
    case SyncAxis::Roles: return german ? "Rollen" : "Roles";
    case SyncAxis::World: return german ? "Welt" : "World";
    case SyncAxis::Entities: return "Entities";
    default: return "?";
    }
}

uint32_t TrafficSec::statesInTotal() const {
    uint32_t n = 0;
    for (const auto& c : msgIn) n += c.count;
    return n;
}
uint32_t TrafficSec::statesOutTotal() const {
    uint32_t n = 0;
    for (const auto& c : msgOut) n += c.count;
    return n;
}
uint32_t TrafficSec::eventsInTotal() const {
    uint32_t n = 0;
    for (const auto& c : evIn) n += c.count;
    return n;
}
uint32_t TrafficSec::eventsOutTotal() const {
    uint32_t n = 0;
    for (const auto& c : evOut) n += c.count;
    return n;
}
uint32_t TrafficSec::ctrlInTotal() const {
    uint32_t n = 0;
    for (size_t i = 0; i < ctrlIn.size(); i++)
        if (i != static_cast<size_t>(CtrlKind::Data)) n += ctrlIn[i].count;
    return n;
}
uint32_t TrafficSec::ctrlOutTotal() const {
    uint32_t n = 0;
    for (size_t i = 0; i < ctrlOut.size(); i++)
        if (i != static_cast<size_t>(CtrlKind::Data)) n += ctrlOut[i].count;
    return n;
}

// ---- SyncCheckEvent wire encoding (Ev::SyncCheck) ---------------------------------------------------------------

std::vector<uint8_t> encodeEvent(const SyncCheckEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::SyncCheck));
    w.u32(e.seq);
    w.u8(static_cast<uint8_t>(e.hostLead));
    w.u8(static_cast<uint8_t>(e.guestLead));
    w.u32(e.swaps);
    w.u16(e.worldMin);
    w.u32(e.weather);
    w.u32(e.peerSampleTimeMs);
    w.i32(static_cast<int32_t>(std::clamp(std::round(static_cast<double>(e.peerSeenPos.x) / kPosStep), -2147483647.0, 2147483647.0)));
    w.i32(static_cast<int32_t>(std::clamp(std::round(static_cast<double>(e.peerSeenPos.y) / kPosStep), -2147483647.0, 2147483647.0)));
    w.i32(static_cast<int32_t>(std::clamp(std::round(static_cast<double>(e.peerSeenPos.z) / kPosStep), -2147483647.0, 2147483647.0)));
    w.u64(e.entityHash);
    w.u16(e.entityCount);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, SyncCheckEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::SyncCheck)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    SyncCheckEvent e;
    e.seq = r.u32();
    const uint8_t hl = r.u8();
    const uint8_t gl = r.u8();
    e.swaps = r.u32();
    e.worldMin = r.u16();
    e.weather = r.u32();
    e.peerSampleTimeMs = r.u32();
    const float px = r.i32() * kPosStep;
    const float py = r.i32() * kPosStep;
    const float pz = r.i32() * kPosStep;
    e.peerSeenPos = {px, py, pz};
    e.entityHash = r.u64();
    e.entityCount = r.u16();
    if (!r.ok() || !r.atEnd() || hl > 2 || gl > 2) return false;
    if (e.worldMin != kUnknownWorldMin && e.worldMin >= 1440) return false;
    if (std::fabs(px) > kWorldLimit || std::fabs(py) > kWorldLimit || std::fabs(pz) > kWorldLimit) return false;
    e.hostLead = static_cast<Lead>(hl);
    e.guestLead = static_cast<Lead>(gl);
    out = e;
    return true;
}

// ---- TrafficLog -------------------------------------------------------------------------------------------------

void TrafficLog::reset(uint32_t now) {
    cur_ = TrafficSec{};
    path_ = PathKind::Unknown;
    windowAt_ = now;
    nextSec_ = 1;
    started_ = true;
    errSamples_ = 0;
    errSumXY_ = 0;
    tickSamples_ = 0;
    tickSumUs_ = 0;
    phaseSamples_ = 0;
    phaseSumPoll_ = phaseSumCtrl_ = phaseSumShared_ = phaseSumWs_ = 0;
    phaseSumSend_ = phaseSumDraw_ = phaseSumFlush_ = 0;
    prevResent_ = prevRejected_ = prevHeld_ = prevDropped_ = 0;
    havePrevStats_ = false;
    history_.clear();
    notes_.clear();
}

void TrafficLog::onCtrl(bool out, CtrlKind k, size_t bytes) {
    const size_t i = static_cast<size_t>(k);
    if (i >= static_cast<size_t>(CtrlKind::Count)) return;
    auto& slot = (out ? cur_.ctrlOut : cur_.ctrlIn)[i];
    slot.count++;
    slot.bytes += static_cast<uint32_t>(bytes);
}

void TrafficLog::onState(bool out, uint8_t msgType, size_t bytes) {
    const size_t i = static_cast<size_t>(msgKindOf(msgType));
    auto& slot = (out ? cur_.msgOut : cur_.msgIn)[i];
    slot.count++;
    slot.bytes += static_cast<uint32_t>(bytes);
}

void TrafficLog::onEvent(bool out, uint8_t evKind, size_t bytes, uint8_t subTag) {
    if (evKind == static_cast<uint8_t>(Ev::VehicleAction) && subTag == kRadioTag && bytes == 10)
        ++(out ? cur_.radioOut : cur_.radioIn);
    const size_t i = static_cast<size_t>(evKindOf(evKind));
    auto& slot = (out ? cur_.evOut : cur_.evIn)[i];
    slot.count++;
    slot.bytes += static_cast<uint32_t>(bytes);
}

void TrafficLog::onPacket(bool out, size_t bytes) {
    if (out) {
        cur_.packetsOut++;
        cur_.bytesOut += static_cast<uint32_t>(bytes);
    } else {
        cur_.packetsIn++;
        cur_.bytesIn += static_cast<uint32_t>(bytes);
    }
}

void TrafficLog::onMeet(bool out, size_t bytes) {
    onPacket(out, bytes);
    (out ? cur_.meetOut : cur_.meetIn)++;
}

void TrafficLog::onFrame(Sample sample, float errXY, float errZ, bool snapped, uint32_t tickUs,
                         const TickPhasesUs* phases) {
    switch (sample) {
    case Sample::Interpolated: cur_.sampleInterp++; break;
    case Sample::Extrapolated: cur_.sampleExtrap++; break;
    case Sample::Held: cur_.sampleHeld++; break;
    case Sample::Early: cur_.sampleEarly++; break;
    default: cur_.sampleEmpty++; break;
    }
    if (sample != Sample::Empty) {
        errSamples_++;
        errSumXY_ += errXY;
        if (errXY > cur_.errMaxXY) cur_.errMaxXY = errXY;
        const float az = std::fabs(errZ);
        if (az > cur_.errMaxZ) cur_.errMaxZ = az;
    }
    if (snapped) cur_.snaps++;
    if (tickUs > 0) {
        tickSamples_++;
        tickSumUs_ += tickUs;
        if (tickUs > cur_.tickMaxUs) cur_.tickMaxUs = tickUs;
    }
    if (phases) {
        auto& pk = cur_.tickPeakPhasesUs;
        pk.total = std::max(pk.total, phases->total);
        pk.pollNet = std::max(pk.pollNet, phases->pollNet);
        pk.controllers = std::max(pk.controllers, phases->controllers);
        pk.shared = std::max(pk.shared, phases->shared);
        pk.worldState = std::max(pk.worldState, phases->worldState);
        pk.sendLocal = std::max(pk.sendLocal, phases->sendLocal);
        pk.draw = std::max(pk.draw, phases->draw);
        pk.flushNet = std::max(pk.flushNet, phases->flushNet);
        phaseSamples_++;
        phaseSumPoll_ += phases->pollNet;
        phaseSumCtrl_ += phases->controllers;
        phaseSumShared_ += phases->shared;
        phaseSumWs_ += phases->worldState;
        phaseSumSend_ += phases->sendLocal;
        phaseSumDraw_ += phases->draw;
        phaseSumFlush_ += phases->flushNet;
    }
}

void TrafficLog::note(uint32_t now, const std::string& text) {
    if (notes_.size() >= kNotes) notes_.pop_front();
    notes_.push_back({now, text});
}

bool TrafficLog::advance(uint32_t now, const Link::Stats& stats, float pacerScale, SyncLevel sync) {
    if (!started_) {
        reset(now);
        prevResent_ = stats.resent;
        prevRejected_ = stats.rejected;
        prevHeld_ = stats.statesHeld;
        prevDropped_ = stats.statesDropped;
        havePrevStats_ = true;
        return false;
    }
    const int32_t elapsed = timeDiff(now, windowAt_);
    if (elapsed < 1000) return false;

    cur_.sec = nextSec_++;
    cur_.timeMs = now;
    cur_.resent = deltaU32(stats.resent, prevResent_, havePrevStats_);
    cur_.rejected = deltaU32(stats.rejected, prevRejected_, havePrevStats_);
    cur_.statesHeld = deltaU32(stats.statesHeld, prevHeld_, havePrevStats_);
    cur_.statesDropped = deltaU32(stats.statesDropped, prevDropped_, havePrevStats_);
    prevResent_ = stats.resent;
    prevRejected_ = stats.rejected;
    prevHeld_ = stats.statesHeld;
    prevDropped_ = stats.statesDropped;
    havePrevStats_ = true;

    cur_.stateBps = stats.stateBps;
    cur_.rttMs = stats.rttMs;
    cur_.rttVarMs = stats.rttVarMs;
    cur_.loss = stats.loss;
    cur_.pacerScale = pacerScale;
    cur_.sync = sync;
    cur_.errAvgXY = errSamples_ ? static_cast<float>(errSumXY_ / errSamples_) : 0.f;
    cur_.tickAvgUs = tickSamples_ ? static_cast<uint32_t>(tickSumUs_ / tickSamples_) : 0;
    if (phaseSamples_) {
        cur_.tickAvgPhasesUs.total = cur_.tickAvgUs;
        cur_.tickAvgPhasesUs.pollNet = static_cast<uint32_t>(phaseSumPoll_ / phaseSamples_);
        cur_.tickAvgPhasesUs.controllers = static_cast<uint32_t>(phaseSumCtrl_ / phaseSamples_);
        cur_.tickAvgPhasesUs.shared = static_cast<uint32_t>(phaseSumShared_ / phaseSamples_);
        cur_.tickAvgPhasesUs.worldState = static_cast<uint32_t>(phaseSumWs_ / phaseSamples_);
        cur_.tickAvgPhasesUs.sendLocal = static_cast<uint32_t>(phaseSumSend_ / phaseSamples_);
        cur_.tickAvgPhasesUs.draw = static_cast<uint32_t>(phaseSumDraw_ / phaseSamples_);
        cur_.tickAvgPhasesUs.flushNet = static_cast<uint32_t>(phaseSumFlush_ / phaseSamples_);
    }

    if (history_.size() >= kHistory) history_.pop_front();
    cur_.path = path_;
    history_.push_back(cur_);

    cur_ = TrafficSec{};
    errSamples_ = 0;
    errSumXY_ = 0;
    tickSamples_ = 0;
    tickSumUs_ = 0;
    phaseSamples_ = 0;
    phaseSumPoll_ = phaseSumCtrl_ = phaseSumShared_ = phaseSumWs_ = 0;
    phaseSumSend_ = phaseSumDraw_ = phaseSumFlush_ = 0;
    windowAt_ = elapsed < 2000 ? windowAt_ + 1000 : now;
    return true;
}

std::string TrafficLog::csvHeader() {
    return "sec,time_ms,pkt_in,pkt_out,bytes_in,bytes_out,rtt_ms,rtt_var_ms,loss_pct,pacer_scale,"
           "resent,rejected,held_states,dropped_states,state_bps,"
           "ped_in,ped_out,veh_in,veh_out,combat_in,combat_out,world_in,world_out,"
           "ev_in,ev_out,ev_profile_in,ev_profile_out,ev_world_in,ev_world_out,"
           "ev_probe_in,ev_probe_out,ev_notice_in,ev_notice_out,ev_role_in,ev_role_out,"
           "ev_pause_in,ev_pause_out,ev_motion_in,ev_motion_out,ev_sync_in,ev_sync_out,"
           "ctrl_in,ctrl_out,ping_in,ping_out,pong_in,pong_out,"
           "interp,extrap,held,early,err_avg_m,err_max_m,err_z_max_m,snaps,tick_avg_us,tick_max_us,sync,"
           "anim_in,anim_out,ev_anim_in,ev_anim_out,entity_in,entity_out,ev_entity_in,ev_entity_out,"
           "vitals_in,vitals_out,ev_vitals_in,ev_vitals_out,"
           "appear_in,appear_out,ev_appear_in,ev_appear_out,"
           "pop_in,pop_out,ev_wanted_in,ev_wanted_out,ev_worldprop_in,ev_worldprop_out,"
           "ev_expl_in,ev_expl_out,ev_wstate_in,ev_wstate_out,far_in,far_out,ev_veh_in,ev_veh_out,veh_detail_in,veh_detail_out,ev_comms_in,ev_comms_out,melee_in,melee_out,ev_dmg_in,ev_dmg_out,ev_melee_in,ev_melee_out,meet_in,meet_out,path,ev_down_in,ev_down_out,ev_rob_in,ev_rob_out,radio_in,radio_out,ev_econ_in,ev_econ_out,ev_save_in,ev_save_out,ev_cutscene_in,ev_cutscene_out,ev_mission_in,ev_mission_out,story_in,story_out,ev_dlg_in,ev_dlg_out,ev_pres_in,ev_pres_out,ev_resync_in,ev_resync_out,ev_int_in,ev_int_out,ev_mapui_in,ev_mapui_out,ev_phonetrade_in,ev_phonetrade_out,ev_friend_in,ev_friend_out";
}

std::string TrafficLog::csvRow(const TrafficSec& s) {
    auto mI = [&](MsgKind k) { return s.msgIn[static_cast<size_t>(k)].count; };
    auto mO = [&](MsgKind k) { return s.msgOut[static_cast<size_t>(k)].count; };
    auto eI = [&](EvKind k) { return s.evIn[static_cast<size_t>(k)].count; };
    auto eO = [&](EvKind k) { return s.evOut[static_cast<size_t>(k)].count; };
    auto cI = [&](CtrlKind k) { return s.ctrlIn[static_cast<size_t>(k)].count; };
    auto cO = [&](CtrlKind k) { return s.ctrlOut[static_cast<size_t>(k)].count; };
    const uint32_t probeIn = eI(EvKind::Probe) + eI(EvKind::ProbeEcho);
    const uint32_t probeOut = eO(EvKind::Probe) + eO(EvKind::ProbeEcho);
    char b[1024];
    std::snprintf(
        b, sizeof(b),
        "%u,%u,%u,%u,%u,%u,%.1f,%.1f,%.2f,%.2f,"
        "%u,%u,%u,%u,%u,"
        "%u,%u,%u,%u,%u,%u,%u,%u,"
        "%u,%u,%u,%u,%u,%u,"
        "%u,%u,%u,%u,%u,%u,"
        "%u,%u,%u,%u,%u,%u,"
        "%u,%u,%u,%u,%u,%u,"
        "%u,%u,%u,%u,%.2f,%.2f,%.2f,%u,%u,%u,%s,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%s,%u,%u,%u,%u,%u,%u,%u,%u",
        s.sec, s.timeMs, s.packetsIn, s.packetsOut, s.bytesIn, s.bytesOut, s.rttMs, s.rttVarMs, s.loss * 100.f,
        s.pacerScale, s.resent, s.rejected, s.statesHeld, s.statesDropped, s.stateBps, mI(MsgKind::Ped),
        mO(MsgKind::Ped), mI(MsgKind::Vehicle), mO(MsgKind::Vehicle), mI(MsgKind::Combat), mO(MsgKind::Combat),
        mI(MsgKind::World), mO(MsgKind::World), s.eventsInTotal(), s.eventsOutTotal(), eI(EvKind::Profile),
        eO(EvKind::Profile), eI(EvKind::World), eO(EvKind::World), probeIn, probeOut, eI(EvKind::Notice),
        eO(EvKind::Notice), eI(EvKind::Role), eO(EvKind::Role), eI(EvKind::Pause), eO(EvKind::Pause),
        eI(EvKind::Motion), eO(EvKind::Motion), eI(EvKind::SyncCheck), eO(EvKind::SyncCheck), s.ctrlInTotal(),
        s.ctrlOutTotal(), cI(CtrlKind::Ping), cO(CtrlKind::Ping), cI(CtrlKind::Pong), cO(CtrlKind::Pong),
        s.sampleInterp, s.sampleExtrap, s.sampleHeld, s.sampleEarly, s.errAvgXY, s.errMaxXY, s.errMaxZ, s.snaps,
        s.tickAvgUs, s.tickMaxUs, syncLevelName(s.sync, false),
        mI(MsgKind::Animation), mO(MsgKind::Animation), eI(EvKind::Animation), eO(EvKind::Animation),
        mI(MsgKind::Entity), mO(MsgKind::Entity), eI(EvKind::Entity), eO(EvKind::Entity),
        mI(MsgKind::Vitals), mO(MsgKind::Vitals), eI(EvKind::Vitals), eO(EvKind::Vitals),
        mI(MsgKind::Appearance), mO(MsgKind::Appearance), eI(EvKind::Appearance), eO(EvKind::Appearance),
        mI(MsgKind::Population), mO(MsgKind::Population), eI(EvKind::Wanted), eO(EvKind::Wanted),
        eI(EvKind::WorldProp), eO(EvKind::WorldProp), eI(EvKind::ProjectileExplosion),
        eO(EvKind::ProjectileExplosion), eI(EvKind::WorldState), eO(EvKind::WorldState),
        mI(MsgKind::FarPresence), mO(MsgKind::FarPresence), eI(EvKind::VehicleAction), eO(EvKind::VehicleAction),
        mI(MsgKind::VehicleDetail), mO(MsgKind::VehicleDetail), eI(EvKind::Comms), eO(EvKind::Comms),
        mI(MsgKind::AimOrMelee), mO(MsgKind::AimOrMelee), eI(EvKind::Damage), eO(EvKind::Damage),
        eI(EvKind::Melee), eO(EvKind::Melee), s.meetIn, s.meetOut, pathName(s.path, false), eI(EvKind::Downed),
        eO(EvKind::Downed), eI(EvKind::Robbery), eO(EvKind::Robbery), s.radioIn, s.radioOut, eI(EvKind::Economy),
        eO(EvKind::Economy));
    return std::string(b) + "," + std::to_string(eI(EvKind::SaveTransfer)) + "," +
           std::to_string(eO(EvKind::SaveTransfer)) + "," + std::to_string(eI(EvKind::Cutscene)) +
           "," + std::to_string(eO(EvKind::Cutscene)) + "," + std::to_string(eI(EvKind::MissionState)) +
           "," + std::to_string(eO(EvKind::MissionState)) + "," + std::to_string(mI(MsgKind::StorySync)) +
           "," + std::to_string(mO(MsgKind::StorySync)) + "," + std::to_string(eI(EvKind::Dialogue)) +
           "," + std::to_string(eO(EvKind::Dialogue)) + "," + std::to_string(eI(EvKind::Presence)) +
           "," + std::to_string(eO(EvKind::Presence)) + "," + std::to_string(eI(EvKind::Resync)) +
           "," + std::to_string(eO(EvKind::Resync)) + "," + std::to_string(eI(EvKind::Interaction)) +
           "," + std::to_string(eO(EvKind::Interaction)) + "," + std::to_string(eI(EvKind::MapUi)) +
           "," + std::to_string(eO(EvKind::MapUi)) + "," + std::to_string(eI(EvKind::PhoneTrade)) +
           "," + std::to_string(eO(EvKind::PhoneTrade)) + "," + std::to_string(eI(EvKind::Friend)) +
           "," + std::to_string(eO(EvKind::Friend));
}

std::string TrafficLog::report(const std::string& header, const SyncReport& sync) const {
    std::string out;
    out += "=== LuzLink Diagnostic Snapshot ===\n";
    if (!header.empty()) {
        out += header;
        if (out.back() != '\n') out += '\n';
    }
    out += "\n--- Sync ---\n";
    out += std::string("Overall: ") + syncLevelName(sync.level, false);
    if (!sync.reason.empty()) out += " (" + sync.reason + ")";
    out += "\n";
    char line[256];
    std::snprintf(line, sizeof(line),
                  "Desyncs: %u  |  Checks in/out: %u/%u  |  Puppet err: %.2f m (Z %.2f m)  |  Held: %u ms  |  Mirror err: %s\n",
                  sync.desyncCount, sync.checksIn, sync.checksOut, sync.localErrXY, sync.localErrZ, sync.heldMs,
                  sync.remotePosErr >= 0.f ? fmtFloat("%.2f m", sync.remotePosErr).c_str() : "n/a");
    out += line;
    for (const auto& ax : sync.axes) {
        std::snprintf(line, sizeof(line), "  %-8s %-7s %s\n", syncAxisName(ax.axis, false),
                      syncLevelName(ax.level, false), ax.detail.c_str());
        out += line;
    }

    for (auto k : {EvKind::SaveTransfer, EvKind::MissionState, EvKind::Cutscene, EvKind::Dialogue}) {
        const auto i=static_cast<size_t>(k);
        uint64_t in=0,outCount=0;
        for (const auto& sec : history_) {
            in+=sec.evIn[i].count;
            outCount+=sec.evOut[i].count;
        }
        out+=std::string(evKindName(k))+" in/out (history): "+std::to_string(in)+"/"+std::to_string(outCount)+"\n";
    }
    if (!notes_.empty()) {
        out += "\n--- Notable Events (last " + std::to_string(notes_.size()) + ") ---\n";
        for (const auto& n : notes_) {
            std::snprintf(line, sizeof(line), "[%10u ms] %s\n", n.timeMs, n.text.c_str());
            out += line;
        }
    }

    out += "\n--- Per-Second Traffic (last " + std::to_string(std::min<size_t>(history_.size(), 60)) + " s) ---\n";
    out += "sec  pkt(i/o)   kB/s(i/o)   rtt/loss    ped(i/o) veh(i/o) cbt(i/o) ev(i/o) res/rej held errM  tickAvg/Max(us) sync\n";
    TickPhasesUs peak{};
    uint32_t overallMaxUs = 0;
    const size_t start = history_.size() > 60 ? history_.size() - 60 : 0;
    for (size_t i = start; i < history_.size(); i++) {
        const TrafficSec& s = history_[i];
        overallMaxUs = std::max(overallMaxUs, s.tickMaxUs);
        const auto& p = s.tickPeakPhasesUs;
        peak.total = std::max(peak.total, p.total);
        peak.pollNet = std::max(peak.pollNet, p.pollNet);
        peak.controllers = std::max(peak.controllers, p.controllers);
        peak.shared = std::max(peak.shared, p.shared);
        peak.worldState = std::max(peak.worldState, p.worldState);
        peak.sendLocal = std::max(peak.sendLocal, p.sendLocal);
        peak.draw = std::max(peak.draw, p.draw);
        peak.flushNet = std::max(peak.flushNet, p.flushNet);
        std::snprintf(
            line, sizeof(line),
            "%3u  %3u/%-3u   %4.1f/%-4.1f  %3.0fms/%3.0f%%   %2u/%-2u    %2u/%-2u    %2u/%-2u   %2u/%-2u  %2u/%-2u   %3u  %4.1f  %4u/%-5u     %s\n",
            s.sec, s.packetsIn, s.packetsOut, s.bytesIn / 1000.f, s.bytesOut / 1000.f, s.rttMs, s.loss * 100.f,
            s.msgIn[static_cast<size_t>(MsgKind::Ped)].count, s.msgOut[static_cast<size_t>(MsgKind::Ped)].count,
            s.msgIn[static_cast<size_t>(MsgKind::Vehicle)].count, s.msgOut[static_cast<size_t>(MsgKind::Vehicle)].count,
            s.msgIn[static_cast<size_t>(MsgKind::Combat)].count, s.msgOut[static_cast<size_t>(MsgKind::Combat)].count,
            s.eventsInTotal(), s.eventsOutTotal(), s.resent, s.rejected, s.statesHeld, s.errMaxXY, s.tickAvgUs,
            s.tickMaxUs, syncLevelName(s.sync, false));
        out += line;
    }
    std::snprintf(line, sizeof(line),
                  "\n--- Tick Profiler Peak (us) ---\n"
                  "max=%u  pollNet=%u  controllers=%u  shared=%u  worldState=%u  sendLocal=%u  draw=%u  flushNet=%u\n",
                  overallMaxUs, peak.pollNet, peak.controllers, peak.shared, peak.worldState, peak.sendLocal,
                  peak.draw, peak.flushNet);
    out += line;
    return out;
}

// ---- PosHistory -------------------------------------------------------------------------------------------------

void PosHistory::push(uint32_t timeMs, Vec3 pos) {
    if (!items_.empty() && timeDiff(timeMs, items_.back().timeMs) <= 0) {
        if (timeMs == items_.back().timeMs) items_.back().pos = pos;
        return;
    }
    if (items_.size() >= kCapacity) items_.pop_front();
    items_.push_back({timeMs, pos});
}

bool PosHistory::at(uint32_t timeMs, Vec3& out) const {
    if (items_.empty()) return false;
    if (timeDiff(timeMs, items_.front().timeMs) < -50 || timeDiff(timeMs, items_.back().timeMs) > 50) return false;
    if (timeDiff(timeMs, items_.front().timeMs) <= 0) {
        out = items_.front().pos;
        return true;
    }
    if (timeDiff(timeMs, items_.back().timeMs) >= 0) {
        out = items_.back().pos;
        return true;
    }
    for (size_t i = 1; i < items_.size(); i++) {
        if (timeDiff(timeMs, items_[i].timeMs) <= 0) {
            const Entry& a = items_[i - 1];
            const Entry& b = items_[i];
            const int32_t span = timeDiff(b.timeMs, a.timeMs);
            const float u = span > 0 ? static_cast<float>(timeDiff(timeMs, a.timeMs)) / span : 1.f;
            out = lerp(a.pos, b.pos, std::clamp(u, 0.f, 1.f));
            return true;
        }
    }
    return false;
}

float PosHistory::speedAt(uint32_t timeMs) const {
    if (items_.size() < 2) return 0.f;
    const uint32_t front = items_.front().timeMs;
    const uint32_t back = items_.back().timeMs;
    if (timeDiff(back, front) < 20) return 0.f;
    auto clampT = [&](uint32_t t) {
        if (timeDiff(t, front) < 0) return front;
        if (timeDiff(t, back) > 0) return back;
        return t;
    };
    const uint32_t t0 = clampT(timeMs - 150u);
    const uint32_t t1 = clampT(timeMs + 150u);
    const int32_t dt = timeDiff(t1, t0);
    if (dt < 20) return 0.f;
    Vec3 p0{}, p1{};
    if (!at(t0, p0) || !at(t1, p1)) return 0.f;
    const float v = length(p1 - p0) * (1000.f / static_cast<float>(dt));
    return (std::isfinite(v) && v >= 0.f && v <= 200.f) ? v : 0.f;
}

// ---- SyncMonitor ------------------------------------------------------------------------------------------------

void SyncMonitor::reset(uint32_t now) {
    self_.clear();
    lastSentAt_ = now;
    lastRecvAt_ = 0;
    haveRecv_ = false;
    seq_ = 0;
    checksIn_ = checksOut_ = 0;
    smoothErrXY_ = smoothErrZ_ = 0;
    localDriftSince_ = localDesyncSince_ = 0;
    localLevel_ = SyncLevel::Ok;
    heldSince_ = heldMs_ = 0;
    playoutLevel_ = SyncLevel::Ok;
    remotePosErr_ = -1.f;
    remotePosLevel_ = SyncLevel::Ok;
    roleBadSince_ = 0;
    roleLevel_ = SyncLevel::Ok;
    roleMismatch_ = false;
    worldMinDiff_ = 0;
    weatherBadSince_ = 0;
    weatherMismatch_ = false;
    worldLevel_ = SyncLevel::Ok;
    entityMismatch_ = false;
    localEntities_ = remoteEntities_ = 0;
    entityLevel_ = SyncLevel::Ok;
    prevOverall_ = SyncLevel::Ok;
    desyncCount_ = 0;
    last_ = SyncReport{};
}

void SyncMonitor::onFrame(uint32_t now, Sample sample, float errXY, float errZ, bool puppetAlive, bool peerPaused,
                          bool flying, float speed) {
    if (peerPaused || flying || !puppetAlive) {
        localDriftSince_ = localDesyncSince_ = 0;
        localLevel_ = SyncLevel::Ok;
        heldSince_ = heldMs_ = 0;
        playoutLevel_ = SyncLevel::Ok;
        smoothErrXY_ = smoothErrZ_ = 0;
        return;
    }

    // Puppet error with EMA smoothing and persistence hysteresis (no single-frame false alarms).
    smoothErrXY_ += (errXY - smoothErrXY_) * 0.2f;
    smoothErrZ_ += (std::fabs(errZ) - smoothErrZ_) * 0.2f;
    const bool overDesync = smoothErrXY_ >= localThreshold(speed) || smoothErrZ_ >= kDesyncLocalZM;
    const bool overDrift = smoothErrXY_ >= kDriftLocalM || smoothErrZ_ >= kDesyncLocalZM * 0.6f;
    const bool clear = smoothErrXY_ < kDriftLocalM * 0.7f && smoothErrZ_ < kDesyncLocalZM * 0.5f;

    if (overDesync) {
        if (!localDesyncSince_) localDesyncSince_ = now ? now : 1;
        if (timeDiff(now, localDesyncSince_) >= static_cast<int32_t>(kLocalPersistMs))
            localLevel_ = SyncLevel::Desync;
    } else {
        localDesyncSince_ = 0;
    }

    if (overDrift) {
        if (!localDriftSince_) localDriftSince_ = now ? now : 1;
        if (localLevel_ != SyncLevel::Desync &&
            timeDiff(now, localDriftSince_) >= static_cast<int32_t>(kLocalPersistMs))
            localLevel_ = SyncLevel::Drift;
    } else {
        localDriftSince_ = 0;
        if (clear) localLevel_ = SyncLevel::Ok;
    }

    // Playout starvation (Sample::Held): the peer stopped moving/arriving without pausing.
    if (sample == Sample::Held) {
        if (!heldSince_) heldSince_ = now ? now : 1;
        heldMs_ = static_cast<uint32_t>(std::max<int32_t>(0, timeDiff(now, heldSince_)));
        if (heldMs_ >= kDesyncHeldMs) playoutLevel_ = SyncLevel::Desync;
        else if (heldMs_ >= kDriftHeldMs) playoutLevel_ = SyncLevel::Drift;
        else playoutLevel_ = SyncLevel::Ok;
    } else {
        heldSince_ = 0;
        heldMs_ = 0;
        playoutLevel_ = SyncLevel::Ok;
    }
}

bool SyncMonitor::checkDue(uint32_t now) const {
    return timeDiff(now, lastSentAt_) >= static_cast<int32_t>(kCheckEveryMs);
}

SyncCheckEvent SyncMonitor::makeCheck(uint32_t now, const LocalSyncState& local) {
    lastSentAt_ = now;
    checksOut_++;
    SyncCheckEvent e;
    e.seq = ++seq_;
    e.hostLead = local.hostLead;
    e.guestLead = local.guestLead;
    e.swaps = local.swaps;
    e.worldMin = local.worldMin;
    e.weather = local.weather;
    e.peerSampleTimeMs = local.peerSampleTimeMs;
    e.peerSeenPos = local.peerSeenPos;
    e.entityHash = local.entityHash;
    e.entityCount = local.entityCount;
    return e;
}

void SyncMonitor::onRemoteCheck(uint32_t now, const SyncCheckEvent& remote, const LocalSyncState& local) {
    checksIn_++;
    lastRecvAt_ = now;
    haveRecv_ = true;

    // 1. Latency-free mirror position check against our own timestamped history.
    Vec3 myAtT{};
    if (remote.peerSampleTimeMs && self_.at(remote.peerSampleTimeMs, myAtT)) {
        remotePosErr_ = length(remote.peerSeenPos - myAtT);
        const float speed = self_.speedAt(remote.peerSampleTimeMs);
        if (remotePosErr_ >= remoteThreshold(speed)) remotePosLevel_ = SyncLevel::Desync;
        else if (remotePosErr_ >= remoteDriftThreshold(speed)) remotePosLevel_ = SyncLevel::Drift;
        else remotePosLevel_ = SyncLevel::Ok;
    } else {
        remotePosErr_ = -1.f;
        remotePosLevel_ = SyncLevel::Ok;
    }

    // 2. Roles check (with grace period for an in-flight swap).
    const bool bothKnowRoles = local.hostLead != Lead::None && local.guestLead != Lead::None &&
                               remote.hostLead != Lead::None && remote.guestLead != Lead::None;
    const bool rolesBad = bothKnowRoles &&
                          (local.hostLead != remote.hostLead || local.guestLead != remote.guestLead ||
                           local.swaps != remote.swaps);
    if (rolesBad) {
        if (!roleBadSince_) roleBadSince_ = now ? now : 1;
        if (timeDiff(now, roleBadSince_) >= static_cast<int32_t>(kRoleGraceMs)) {
            roleMismatch_ = true;
            roleLevel_ = SyncLevel::Desync;
        } else {
            roleMismatch_ = false;
            roleLevel_ = SyncLevel::Drift;
        }
    } else {
        roleBadSince_ = 0;
        roleMismatch_ = false;
        roleLevel_ = SyncLevel::Ok;
    }

    // 3. World time and weather check.
    SyncLevel wLvl = SyncLevel::Ok;
    worldMinDiff_ = 0;
    if (local.worldMin < 1440 && remote.worldMin < 1440) {
        worldMinDiff_ = circularMinuteDiff(local.worldMin, remote.worldMin);
        if (worldMinDiff_ > 15) wLvl = SyncLevel::Desync;
        else if (worldMinDiff_ > 5) wLvl = SyncLevel::Drift;
    }
    const bool wBad = local.weather != 0 && remote.weather != 0 && local.weather != remote.weather;
    if (wBad) {
        if (!weatherBadSince_) weatherBadSince_ = now ? now : 1;
        if (timeDiff(now, weatherBadSince_) >= static_cast<int32_t>(kWeatherGraceMs)) {
            weatherMismatch_ = true;
            wLvl = SyncLevel::Desync;
        } else {
            weatherMismatch_ = false;
            if (wLvl == SyncLevel::Ok) wLvl = SyncLevel::Drift;
        }
    } else {
        weatherBadSince_ = 0;
        weatherMismatch_ = false;
    }
    worldLevel_ = wLvl;

    // 4. Entities hash check (S12.6 hook; 0 == 0 before S3.1).
    localEntities_ = local.entityCount;
    remoteEntities_ = remote.entityCount;
    entityMismatch_ = local.entityHash != remote.entityHash || local.entityCount != remote.entityCount;
    entityLevel_ = entityMismatch_ ? SyncLevel::Desync : SyncLevel::Ok;
}

SyncReport SyncMonitor::evaluate(uint32_t now, std::string* transition) {
    if (transition) transition->clear();
    SyncReport r;
    r.localErrXY = smoothErrXY_;
    r.localErrZ = smoothErrZ_;
    r.heldMs = heldMs_;
    r.remotePosErr = remotePosErr_;
    r.lastCheckAgeMs = haveRecv_ ? static_cast<uint32_t>(std::max<int32_t>(0, timeDiff(now, lastRecvAt_))) : 0xFFFFFFFFu;
    r.worldMinDiff = worldMinDiff_;
    r.roleMismatch = roleMismatch_;
    r.weatherMismatch = weatherMismatch_;
    r.entityMismatch = entityMismatch_;
    r.checksIn = checksIn_;
    r.checksOut = checksOut_;

    auto setAxis = [&](SyncAxis a, SyncLevel l, std::string detail) {
        r.axes[static_cast<size_t>(a)] = {a, l, std::move(detail)};
        if (static_cast<uint8_t>(l) > static_cast<uint8_t>(r.level)) r.level = l;
    };

    setAxis(SyncAxis::LocalPuppet, localLevel_,
            fmtFloat("XY %.2f m", smoothErrXY_) + fmtFloat(", Z %.2f m", smoothErrZ_));

    setAxis(SyncAxis::Playout, playoutLevel_,
            heldMs_ > 0 ? "held " + std::to_string(heldMs_) + " ms" : "smooth");

    setAxis(SyncAxis::RemotePos, remotePosLevel_,
            remotePosErr_ >= 0.f ? fmtFloat("%.2f m", remotePosErr_) : "waiting");

    setAxis(SyncAxis::Roles, roleLevel_,
            roleLevel_ == SyncLevel::Ok ? "match" : roleMismatch_ ? "role mismatch" : "settling");

    std::string wDetail = "match";
    if (weatherMismatch_) wDetail = "weather differs";
    else if (worldMinDiff_ > 5) wDetail = "clock off by " + std::to_string(worldMinDiff_) + " min";
    else if (weatherBadSince_) wDetail = "weather settling";
    setAxis(SyncAxis::World, worldLevel_, std::move(wDetail));

    setAxis(SyncAxis::Entities, entityLevel_,
            entityMismatch_
                ? ("hash/count differs (" + std::to_string(localEntities_) + "/" + std::to_string(remoteEntities_) + ")")
                : (localEntities_ ? std::to_string(localEntities_) + " shared" : "none yet (S3.1)"));

    // Pick the primary reason from the worst axis.
    if (r.level != SyncLevel::Ok) {
        for (const auto& ax : r.axes) {
            if (ax.level == r.level) {
                r.reason = std::string(syncAxisName(ax.axis, false)) + ": " + ax.detail;
                break;
            }
        }
    }

    if (r.level == SyncLevel::Desync && prevOverall_ != SyncLevel::Desync) {
        desyncCount_++;
        if (transition) *transition = "DESYNC (" + r.reason + ")";
    } else if (r.level == SyncLevel::Ok && prevOverall_ == SyncLevel::Desync) {
        if (transition) *transition = "back in sync";
    }
    prevOverall_ = r.level;
    r.desyncCount = desyncCount_;
    last_ = r;
    return r;
}

}  // namespace luzlink
