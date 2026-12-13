#include "streaming.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "luzlink/pacer.h"

namespace luzlink::game {
namespace {

// Verified GTA VI 1.0.2.1 streaming, collision, interior & blip native IDs (docs/research/streaming.md).
constexpr uint64_t kRequestCollisionAtCoord = 0x9D5FCC36F5C8DF0Eull;
constexpr uint64_t kSetEntityLoadCollisionFlag = 0x12B7F8D164611CE5ull;
constexpr uint64_t kHasCollisionLoadedAroundEntity = 0xAD4630A3414E9FF6ull;
constexpr uint64_t kGetInteriorFromEntity = 0xA89B909E4BE89767ull;

int iniInt(const std::wstring& ini, const wchar_t* key, int def) {
    if (ini.empty()) return def;
    return static_cast<int>(GetPrivateProfileIntW(L"world", key, def, ini.c_str()));
}

void writeIniInt(const std::wstring& ini, const wchar_t* key, int val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"world", key, std::to_wstring(val).c_str(), ini.c_str());
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }

}  // namespace

void StreamingManager::load(const std::wstring& iniPath) {
    StreamingConfig cfg;
    cfg.enabled = iniInt(iniPath, L"streaming", 1) != 0;
    const float hideM = static_cast<float>(std::clamp(iniInt(iniPath, L"streaming_hide", 320), 160, 600));
    cfg.hideDistM = hideM;
    cfg.showDistM = std::max(120.f, hideM - 40.f);
    cfg.farBlip = iniInt(iniPath, L"far_blip", 1) != 0;
    cfg.probe = iniInt(iniPath, L"streaming_probe", 0) != 0;
    ctrl_.configure(cfg);
    ctrl_.reset();

    char line[192];
    std::snprintf(line, sizeof(line), "LuzLink: streaming (S3.10): enabled=%d range=%.0f/%.0f m far_blip=%d probe=%d",
                  ctrl_.config().enabled ? 1 : 0, ctrl_.config().showDistM, ctrl_.config().hideDistM,
                  ctrl_.config().farBlip ? 1 : 0, ctrl_.config().probe ? 1 : 0);
    logLine(line);
}

void StreamingManager::setEnabled(bool on, const std::wstring& iniPath) {
    StreamingConfig cfg = ctrl_.config();
    cfg.enabled = on;
    ctrl_.configure(cfg);
    writeIniInt(iniPath, L"streaming", on ? 1 : 0);
}

void StreamingManager::setFarBlip(bool on, const std::wstring& iniPath) {
    StreamingConfig cfg = ctrl_.config();
    cfg.farBlip = on;
    ctrl_.configure(cfg);
    writeIniInt(iniPath, L"far_blip", on ? 1 : 0);
}

void StreamingManager::setHideDist(float hideDistM, const std::wstring& iniPath) {
    StreamingConfig cfg = ctrl_.config();
    const float clamped = std::clamp(hideDistM, 160.f, 600.f);
    cfg.hideDistM = clamped;
    cfg.showDistM = std::max(120.f, clamped - 40.f);
    ctrl_.configure(cfg);
    writeIniInt(iniPath, L"streaming_hide", static_cast<int>(std::lround(clamped)));
}

void StreamingManager::reset() {
    blipShown_ = false;
    ctrl_.reset();
    lastDecision_ = StreamingDecision{};
}

void StreamingManager::onFarPresence(const FarPresenceState& st, uint32_t now) {
    ctrl_.onFarPresence(st, now);
}

FarPresenceState StreamingManager::readLocalFarPresence(Entity me, uint32_t now, bool inFarMode) const {
    FarPresenceState fp;
    fp.timeMs = now;
    if (!exists(me)) return fp;
    const bool inVeh = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) != FALSE;
    const Entity ref = inVeh ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : me;
    const Entity active = exists(ref) ? ref : me;
    fp.pos = fromGame(ENTITY::GET_ENTITY_COORDS(active, FALSE));
    fp.heading = ENTITY::GET_ENTITY_HEADING(active);
    const float spd = ENTITY::GET_ENTITY_SPEED(active);
    fp.speed = std::isfinite(spd) ? std::clamp(spd, 0.f, kFarMaxSpeed) : 0.f;
    if (nativeExists(kGetInteriorFromEntity)) {
        const int inter = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
        if (inter > 0) fp.interiorId = static_cast<uint32_t>(inter);
    }
    if (inVeh) fp.flags |= kFarFlagInVehicle;
    if (ENTITY::IS_ENTITY_DEAD(me)) fp.flags |= kFarFlagDead;
    if (fp.interiorId != 0) fp.flags |= kFarFlagInInterior;
    if (inFarMode) fp.flags |= kFarFlagFarMode;
    return fp;
}

StreamingDecision StreamingManager::tick(Link& link, uint32_t now, Puppet& puppet, bool skyCamActive, bool peerPaused,
                                         bool hasPeerPos, Vec3 peerPos) {
    const Entity me = activeLocalPed();
    const bool connected = link.state() == Link::State::Connected;
    const Vec3 localPos = exists(me) ? fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE)) : Vec3{};

    bool collLoaded = false;
    if (puppet.alive() && nativeExists(kHasCollisionLoadedAroundEntity)) {
        collLoaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(puppet.ped()) != FALSE;
    }

    StreamingInput in;
    in.now = now;
    in.connected = connected;
    in.skyCamActive = skyCamActive;
    in.peerPaused = peerPaused;
    in.localPos = localPos;
    in.hasPeerPos = hasPeerPos;
    in.peerPos = peerPos;
    in.collisionLoaded = collLoaded;

    const StreamingDecision d = ctrl_.tick(in);
    lastDecision_ = d;

    if (d.transitionChanged && (ctrl_.config().probe || d.zone != StreamZone::Near)) {
        char line[160];
        std::snprintf(line, sizeof(line), "LuzLink: streaming (S3.10): zone -> %s (dist=%.0f m, coll=%d, blip=%d)",
                      streamZoneName(d.zone, false), ctrl_.stats(now).distanceM, collLoaded ? 1 : 0,
                      d.showFarBlip ? 1 : 0);
        logLine(line);
    }

    // 1. Pre-load collision around puppet when streaming in or at the outer Near boundary (100..320 m).
    if (d.requestCollision && nativeExists(kRequestCollisionAtCoord)) {
        STREAMING::REQUEST_COLLISION_AT_COORD(toGame(d.collisionCoord));
        if (puppet.alive() && nativeExists(kSetEntityLoadCollisionFlag))
            ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(puppet.ped(), TRUE);
    }

    // 2. The far-range partner blip is S10.1's (plugin/comms.cpp): one owner, so never two dots.

    // 3. Send 1 Hz Msg::FarPresence (14, StateKey 9) while in Far mode; cancel StateKey 9 when back Near.
    if (connected) {
        if (d.sendFarPresence && exists(me)) {
            const FarPresenceState fp = readLocalFarPresence(me, now, d.zone == StreamZone::Far);
            Writer w;
            encode(fp, w);
            link.send(w.bytes(), priorityOf(Channel::World), kStateKeyFarPresence);
        } else if (d.transitionChanged && d.zone != StreamZone::Far) {
            link.cancelState(kStateKeyFarPresence);
        }
    }

    return d;
}

StreamingManager::Info StreamingManager::info(uint32_t now) const {
    Info out;
    out.config = ctrl_.config();
    out.stats = ctrl_.stats(now);
    out.farBlipActive = blipShown_;
    return out;
}

}  // namespace luzlink::game
