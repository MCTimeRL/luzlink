#include "gestures.h"
#include "game.h"
#include "safe_ecs.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>

namespace luzlink::game {

namespace {

// Verified GTA VI 1.0.2.1 GET_CLOSEST_OBJECT_OF_TYPE: arg0=Vector3 coords (16B), arg2=uint64_t 64-bit model hash.
// natives.h declares arg0 as Entity and arg2 as 32-bit Hash, so invoke directly with nativeExists() guard.
constexpr uint64_t kGetClosestObjectOfType = 0xB6C9BC961EBC05DDull;

// Parses both decimal ("12345") and hex ("0x1A2B3C4D") hashes from LuzLink.ini.
uint32_t readIniHash(const std::wstring& ini, const wchar_t* section, const std::wstring& key) {
    wchar_t buf[64] = {};
    GetPrivateProfileStringW(section, key.c_str(), L"", buf, 64, ini.c_str());
    if (!buf[0]) return 0;
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(buf, &end, 0);
    return end && end != buf ? static_cast<uint32_t>(v) : 0u;
}

}  // namespace

void GestureReader::load(const std::wstring& ini) {
    allowNodes = GetPrivateProfileIntW(L"animation", L"nodes", 0, ini.c_str()) == 1;
    int loaded = 0;
    for (size_t i = 0; i < clips.size(); ++i) {
        const auto n = std::to_wstring(i + 1);
        clips[i].dict = readIniHash(ini, L"animation", L"dict" + n);
        clips[i].clip = readIniHash(ini, L"animation", L"clip" + n);
        if (clips[i].dict && clips[i].clip) loaded++;
    }
    if (loaded > 0 || allowNodes) {
        char b[128];
        std::snprintf(b, sizeof(b), "LuzLink: animation: %d clip pairs loaded, experimental nodes=%d", loaded,
                      allowNodes ? 1 : 0);
        logLine(b);
    }
}

bool GestureReader::known(const Animation& a) const {
    for (auto c : clips) if (c.dict && c.clip && c.dict == a.key && c.clip == a.clip) return true;
    return false;
}

bool GestureReader::handsActive(uint32_t now) const {
    const Entity p = activeLocalPed();
    return handsPed.valid() && p.valid() && handsPed == p && timeDiff(now, handsAt) < 3000;
}

bool GestureReader::handsUp(uint32_t now, bool allowWhileLockon) {
    const Entity p = activeLocalPed();
    if (!p.valid() || !ENTITY::DOES_ENTITY_EXIST(p) || ENTITY::IS_ENTITY_DEAD(p)) return false;
    // Toggle off early if hands are already raised.
    if (handsPed == p && timeDiff(now, handsAt) < 3000) {
        TASK::UPDATE_TASK_HANDS_UP_DURATION(p, 0);
        handsPed = {};
        lastReadMs = 0;
        return true;
    }
    const bool freeAimBlocked = !allowWhileLockon && (PLAYER::IS_PLAYER_FREE_AIMING(activeLocalPlayerId()) != FALSE);
    if (!PLAYER::IS_PLAYER_CONTROL_ON(activeLocalPlayerId()) || !PED::IS_PED_ON_FOOT(p) ||
        freeAimBlocked || PED::IS_PED_RAGDOLL(p) ||
        ENTITY::IS_ENTITY_IN_AIR(p) || PED::IS_PED_SWIMMING(p) || PED::IS_PED_CLIMBING(p) ||
        PED::IS_PED_USING_ANY_SCENARIO(p, FALSE) || PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(p, FALSE) ||
        MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE(p) || TASK::IS_PED_RUNNING_TASK_ITEM_INTERACTION(p, FALSE) ||
        PED::IS_PED_OPENING_DOOR(p))
        return false;
    TASK::TASK_HANDS_UP(p, 3000, Entity{}, -1, 0);
    handsAt = now;
    handsPed = p;
    lastReadMs = 0;
    return true;
}

Animation GestureReader::read(const PedState& ped) {
    const auto& lf = localFrame();
    const Entity p = lf.valid ? lf.me : activeLocalPed();
    const bool validPed = lf.valid ? lf.meValid : (p.valid() && ENTITY::DOES_ENTITY_EXIST(p));
    if (!ground(ped.move) || !validPed) {
        handsPed = {};
        localObject = {};
        cachedLocalObject = {};
        cachedAnim = {};
        lastReadMs = 0;
        return {};
    }
    if (lastReadMs != 0 && timeDiff(ped.timeMs, lastReadMs) < 150) {
        localObject = cachedLocalObject;
        return cachedAnim;
    }
    lastReadMs = ped.timeMs ? ped.timeMs : 1u;
    localObject = {};
    cachedLocalObject = {};
    Animation a;
    if (PLAYER::IS_PLAYER_FREE_AIMING(activeLocalPlayerId())) {
        // Keep unarmed greet/hands-up pose alive while targeting the co-op partner with LT/RMB; cancel if armed.
        const bool keepHands = (handsPed == p && timeDiff(ped.timeMs, handsAt) < 3000) && [&]() {
            const uint32_t cur = WEAPON::GET_SELECTED_PED_WEAPON(p);
            const uint32_t unarmed = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p);
            return cur == 0 || cur == unarmed;
        }();
        if (!keepHands) {
            handsPed = {};
            cachedAnim = {};
            return a;
        }
    }
    const bool phoneTask = PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(p, FALSE) != FALSE;
    const bool phoneAct = MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE(p) != FALSE;
    const bool scenarioAct = PED::IS_PED_USING_ANY_SCENARIO(p, FALSE) != FALSE;
    const bool doorAct = PED::IS_PED_OPENING_DOOR(p) != FALSE;
    const bool itemAct = TASK::IS_PED_RUNNING_TASK_ITEM_INTERACTION(p, FALSE) != FALSE;

    // A real world interaction immediately supersedes the local hands-up timer.
    if (phoneTask || phoneAct || scenarioAct || doorAct || itemAct) handsPed = {};

    if (handsPed == p && timeDiff(ped.timeMs, handsAt) < 3000) {
        a.pose = Pose::Hands;
        cachedAnim = a;
        return a;
    }
    handsPed = {};
    for (auto c : clips) {
        if (!c.dict || !c.clip || !ENTITY::IS_ENTITY_PLAYING_ANIM(p, c.dict, c.clip, 3)) continue;
        a.pose = Pose::Clip;
        a.key = c.dict;
        a.clip = c.clip;
        const float phase = ENTITY::GET_ENTITY_ANIM_CURRENT_TIME(p, c.dict, c.clip);
        if (phase >= 0 && phase <= 1) a.phase = static_cast<uint16_t>(phase * 65535.f);
        cachedAnim = a;
        return a;
    }
    if (phoneTask || phoneAct) {
        const int state = MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED(p);
        const int mode = MOBILE::_GET_PLAYER_MOBILE_PHONE_MODE(p);
        const int sig = (phoneTask ? 1 : 0) | (phoneAct ? 2 : 0) | ((state & 0xFF) << 8) | ((mode & 0xFF) << 16);
        if (sig != lastPhoneSig && phoneProbeLogs < 32) {
            lastPhoneSig = sig;
            phoneProbeLogs++;
            char b[160];
            std::snprintf(b, sizeof(b), "LuzLink: pose phone probe: task=%d active=%d state=%d mode=%d",
                          phoneTask ? 1 : 0, phoneAct ? 1 : 0, state, mode);
            logLine(b);
        }
        const int chosen = (state >= 0 && state <= 255) ? state : (mode >= 0 && mode <= 255) ? mode : 1;
        a.pose = Pose::Phone;
        a.key = static_cast<uint32_t>(chosen);
    } else if (scenarioAct) {
        const Entity point = TASK::_GET_SCENARIO_POINT_PED_IS_USING(p, FALSE);
        if (!point.valid()) { cachedAnim = {}; return {}; }
        a.pose = Pose::Scenario;
        a.key = static_cast<uint32_t>(TASK::_GET_SCENARIO_POINT_TYPE_PED_IS_USING(p));
        a.point = fromGame(TASK::_GET_SCENARIO_POINT_COORDS(point, TRUE));
        if (!a.key || !(length(a.point - ped.pos) < 3.f)) { cachedAnim = {}; return {}; }
    } else {
        uint32_t itemId = 0;
        if (doorAct) {
            a.pose = Pose::Door;
        } else if (itemAct) {
            a.pose = Pose::Item;
            a.key = ecs::canUsePedIntelligence(p) ? TASK::GET_ITEM_INTERACTION_STATE(p) : 0u;
            itemId = TASK::GET_ITEM_INTERACTION_ITEM_ID(p, FALSE);
        } else {
            cachedAnim = {};
            return {};
        }
        Entity obj = ecs::canUsePedIntelligence(p) ? PED::_GET_PED_INTERACTION_ENTITY(p) : Entity{};
        if ((!obj.valid() || !ENTITY::DOES_ENTITY_EXIST(obj)) && itemAct && itemId)
            obj = TASK::_GET_ITEM_INTERACTION_ENTITY_FROM_PED(p, itemId);
        if (obj.valid() && ENTITY::DOES_ENTITY_EXIST(obj) && ENTITY::IS_ENTITY_AN_OBJECT(obj)) {
            const Vec3 point = fromGame(ENTITY::GET_ENTITY_COORDS(obj, FALSE));
            if (length(point - ped.pos) < 3.f && (a.model = modelOf(obj)) != 0) {
                a.point = point;
                localObject = obj;
            }
        }
        const uint64_t sig = (static_cast<uint64_t>(a.pose) << 56) ^ (static_cast<uint64_t>(a.key) << 24) ^
                             static_cast<uint64_t>(itemId) ^ a.model;
        if (sig != lastItemSig && itemProbeLogs < 32) {
            lastItemSig = sig;
            itemProbeLogs++;
            char b[200];
            std::snprintf(b, sizeof(b),
                          "LuzLink: pose %s probe: state=0x%08X item=0x%08X obj=%d model=%016llX at (%.1f, %.1f, %.1f)",
                          a.pose == Pose::Door ? "door" : "item", a.key, itemId, localObject.valid() ? 1 : 0,
                          static_cast<unsigned long long>(a.model), a.point.x, a.point.y, a.point.z);
            logLine(b);
        }
    }
    cachedLocalObject = localObject;
    cachedAnim = a;
    return a;
}

bool GesturePlayer::faceTarget(Entity p, const Animation& a, const GestureReader& local) const {
    if (!a.model || length(fromGame(ENTITY::GET_ENTITY_COORDS(p, FALSE)) - a.point) > 3.f) return false;
    // S3.1: when a shared targetId is given, never silently fall back to a different object copy.
    if (a.targetId) {
        const Entity obj = local.remoteObject;
        if (!obj.valid() || !ENTITY::DOES_ENTITY_EXIST(obj) || modelOf(obj) != a.model ||
            !(length(fromGame(ENTITY::GET_ENTITY_COORDS(obj, FALSE)) - a.point) <= 0.5f))
            return false;
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(p, obj, 800, 0.f, 0.f, 0.f);
        return true;
    }
    const Entity obj =
        nativeExists(kGetClosestObjectOfType)
            ? lh::invoke<Entity>(kGetClosestObjectOfType, ENTITY::GET_ENTITY_COORDS(p, FALSE), 3.f, a.model, FALSE,
                                 FALSE, FALSE)
            : Entity{};
    if (obj.valid() && ENTITY::DOES_ENTITY_EXIST(obj) && modelOf(obj) == a.model &&
        length(fromGame(ENTITY::GET_ENTITY_COORDS(obj, FALSE)) - a.point) <= 0.5f) {
        TASK::TASK_TURN_PED_TO_FACE_ENTITY(p, obj, 800, 0.f, 0.f, 0.f);
        return true;
    }
    // Static world door/fixture not enumerable as a dynamic object: face the exact anchor point instead.
    TASK::TASK_TURN_PED_TO_FACE_COORD(p, toGame(a.point), 800);
    return true;
}

void GesturePlayer::stop(Entity p) {
    if (started_ && p.valid() && ENTITY::DOES_ENTITY_EXIST(p) && p != activeLocalPed()) {
        if (active_.pose == Pose::Clip) TASK::STOP_ANIM_TASK(p, active_.key, active_.clip, -4.f);
        if (active_.pose == Pose::Hands) TASK::UPDATE_TASK_HANDS_UP_DURATION(p, 0);
        if (active_.pose == Pose::Scenario && PED::IS_PED_USING_ANY_SCENARIO(p, FALSE))
            TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        if (active_.pose == Pose::Phone) {
            MOBILE::_SET_MOBILE_PHONE_TASK_STATE_FOR_PED(p, 0, FALSE, 0.f);
            MOBILE::_SET_MOBILE_PHONE_STATE_FOR_PED(p, 0);
            if (MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE(p)) MOBILE::_DESTROY_MOBILE_PHONE_FOR_PED(p, FALSE, FALSE);
        }
    }
    if (requested_) STREAMING::REMOVE_ANIM_DICT(active_.key);
    *this = {};
}

bool GesturePlayer::apply(Entity p, const Animation& a, const GestureReader& local, uint32_t now, Vec3 at) {
    if (a.serial != active_.serial || !samePose(a, active_)) {
        stop(p);
        active_ = a;
        requestedAt_ = now;
    }
    if (a.pose == Pose::Off || p == activeLocalPed()) return false;
    if (a.pose == Pose::Clip && (!local.allowNodes || !local.known(a))) return false;
    if (a.pose == Pose::Scenario && length(at - a.point) > 2.f) {
        stop(p);
        return false;
    }
    if (started_) {
        if (a.pose == Pose::Phone && timeDiff(now, renewed_) >= 500) {
            MOBILE::_SET_MOBILE_PHONE_TASK_STATE_FOR_PED(p, a.key, TRUE, 1.f);
            renewed_ = now;
        }
        if (a.pose == Pose::Hands && timeDiff(now, renewed_) >= 500) {
            TASK::UPDATE_TASK_HANDS_UP_DURATION(p, 1200);
            renewed_ = now;
        }
        if ((a.pose == Pose::Door || a.pose == Pose::Item) && timeDiff(now, renewed_) >= 500) {
            faceTarget(p, a, local);
            renewed_ = now;
        }
        if (!verified_ && timeDiff(now, startedAt_) >= 500) {
            verified_ = true;
            if (a.pose == Pose::Scenario) {
                char b[160];
                std::snprintf(b, sizeof(b), "LuzLink: pose scenario #%u verify: using=%d type=0x%08X",
                              a.serial, PED::IS_PED_USING_ANY_SCENARIO(p, FALSE) ? 1 : 0, a.key);
                logLine(b);
            } else if (a.pose == Pose::Phone) {
                char b[160];
                std::snprintf(b, sizeof(b), "LuzLink: pose phone #%u verify: task=%d active=%d state=%d",
                              a.serial, PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(p, FALSE) ? 1 : 0,
                              MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE(p) ? 1 : 0,
                              MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED(p));
                logLine(b);
            }
        }
        return true;
    }
    if (timeDiff(now, requestedAt_) > 1000) {
        if (requested_) { STREAMING::REMOVE_ANIM_DICT(a.key); requested_ = false; }
        return false;
    }
    switch (a.pose) {
    case Pose::Hands:
        TASK::TASK_HANDS_UP(p, 1200, Entity{}, -1, 0);
        break;
    case Pose::Phone:
        MOBILE::_SET_MOBILE_PHONE_STATE_FOR_PED(p, a.key);
        MOBILE::_SET_MOBILE_PHONE_TASK_STATE_FOR_PED(p, a.key, TRUE, 1.f);
        break;
    case Pose::Scenario: {
        if (length(at - a.point) > 2.f || !TASK::_IS_SCENARIO_ASSET_VALID(a.key)) return false;
        const Entity point = TASK::FIND_SCENARIO_OF_TYPE_HASH(toGame(a.point), a.key, 0.6f, FALSE, FALSE);
        const bool occupied = point.valid() && TASK::IS_SCENARIO_OCCUPIED(point, FALSE) != FALSE;
        const bool nearPt = point.valid() &&
                            length(fromGame(TASK::_GET_SCENARIO_POINT_COORDS(point, TRUE)) - a.point) <= 0.5f;
        if (!point.valid() || occupied || !nearPt) {
            if (loggedFailSerial_ != a.serial) {
                loggedFailSerial_ = a.serial;
                char b[160];
                std::snprintf(b, sizeof(b), "LuzLink: pose scenario #%u skipped: found=%d occupied=%d near=%d type=0x%08X",
                              a.serial, point.valid() ? 1 : 0, occupied ? 1 : 0, nearPt ? 1 : 0, a.key);
                logLine(b);
            }
            return false;
        }
        TASK::TASK_START_SCENARIO_IN_PLACE(p, point, 0, -1, TRUE, 1.f, FALSE);
        break;
    }
    case Pose::Door:
    case Pose::Item:
        if (!faceTarget(p, a, local)) return false;
        break;
    case Pose::Clip: {
        if (!STREAMING::DOES_ANIM_DICT_EXIST(a.key)) return false;
        if (!requested_) {
            STREAMING::REQUEST_ANIM_DICT(a.key);
            requested_ = true;
        }
        if (!STREAMING::HAS_ANIM_DICT_LOADED(a.key)) return false;
        // Experimental SDK pairing, enabled explicitly per installation. Never accept a raw node over UDP.
        const Any node = TASK::_CREATE_ANIM_CLIP_NODE_FROM_DICTIONARY(a.key, a.clip, FALSE);
        if (!node) return false;
        TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, node);
        break;
    }
    default: return false;
    }
    renewed_ = now;
    startedAt_ = now;
    verified_ = false;
    started_ = true;
    return true;
}

}  // namespace luzlink::game
