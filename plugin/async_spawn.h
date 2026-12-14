// Creating an entity or giving a weapon takes the game several frames. LuzHook's blocking calls (spawnPed,
// giveWeapon, ...) sit those out inside the script tick, so LuzLink stood still for 0.2-0.7 s and the partner and
// the shared traffic froze with it (PROF slow tick, first two-PC session 2026-12-13). These spread one call over
// ticks: ask again each tick until it is no longer pending. Script fiber only.
#pragma once

#include <windows.h>

#include <cstdint>

#include "luzlink/entities.h"
#include "natives.h"

namespace luzlink::game {

// LuzHook's non-blocking calls, looked up at run time: an older LuzHook.dll has none, and the blocking call is used.
struct SpawnApi {
    uint32_t (*object)(uint64_t, Vector3) = nullptr;
    uint32_t (*vehicle)(uint64_t, Vector3, float) = nullptr;
    uint32_t (*ped)(uint64_t, Vector3, float) = nullptr;
    uint32_t (*give)(Ped, uint32_t) = nullptr;
    int (*poll)(uint32_t, Entity*) = nullptr;
    void (*cancel)(uint32_t) = nullptr;
    bool spawns() const { return object && vehicle && ped && poll && cancel; }
};

inline const SpawnApi& spawnApi() {
    static const SpawnApi api = [] {
        SpawnApi a;
        if (const HMODULE h = GetModuleHandleW(L"LuzHook.dll")) {
            a.object = reinterpret_cast<decltype(a.object)>(GetProcAddress(h, "beginSpawnObject"));
            a.vehicle = reinterpret_cast<decltype(a.vehicle)>(GetProcAddress(h, "beginSpawnVehicle"));
            a.ped = reinterpret_cast<decltype(a.ped)>(GetProcAddress(h, "beginSpawnPed"));
            a.give = reinterpret_cast<decltype(a.give)>(GetProcAddress(h, "beginGiveWeapon"));
            a.poll = reinterpret_cast<decltype(a.poll)>(GetProcAddress(h, "pollSpawn"));
            a.cancel = reinterpret_cast<decltype(a.cancel)>(GetProcAddress(h, "cancelSpawn"));
        }
        return a;
    }();
    return api;
}

// Lets LuzHook delete what a cancelled or timed-out spawn created after all. Cheap; once per tick.
inline void sweepSpawns() {
    if (spawnApi().poll) spawnApi().poll(0, nullptr);
}

enum class SpawnStep : uint8_t { Pending, Ready, Failed };

// One entity on its way. A different kind or model drops the old request and starts over.
class AsyncSpawn {
public:
    SpawnStep step(Thing kind, uint64_t model, Vector3 pos, float headingRad, Entity& out) {
        out = Entity{};
        const SpawnApi& api = spawnApi();
        if (!api.spawns()) {
            const BOOL ok = kind == Thing::Vehicle ? spawnVehicle(model, pos, headingRad, &out)
                            : kind == Thing::Ped   ? spawnPed(model, pos, headingRad, &out)
                                                   : spawnObject(model, pos, &out);
            return ok && out.valid() ? SpawnStep::Ready : SpawnStep::Failed;
        }
        if (task_ && (model_ != model || kind_ != kind)) cancel();
        if (!task_) {
            task_ = kind == Thing::Vehicle ? api.vehicle(model, pos, headingRad)
                    : kind == Thing::Ped   ? api.ped(model, pos, headingRad)
                                           : api.object(model, pos);
            model_ = model;
            kind_ = kind;
            return task_ ? SpawnStep::Pending : SpawnStep::Failed;
        }
        const int state = api.poll(task_, &out);
        if (state == 0) return SpawnStep::Pending;
        task_ = 0;
        return state == 1 && out.valid() ? SpawnStep::Ready : SpawnStep::Failed;
    }
    void cancel() {
        if (task_ && spawnApi().cancel) spawnApi().cancel(task_);
        task_ = 0;
    }
    bool pending() const { return task_ != 0; }

private:
    uint32_t task_ = 0;
    uint64_t model_ = 0;
    Thing kind_ = Thing::Object;
};

// One weapon on its way into a ped's hands.
class AsyncGive {
public:
    SpawnStep step(Ped ped, uint32_t weapon) {
        const SpawnApi& api = spawnApi();
        if (!api.give || !api.poll) return giveWeapon(ped, weapon) ? SpawnStep::Ready : SpawnStep::Failed;
        if (task_ && (weapon_ != weapon || !(ped_ == ped))) cancel();
        if (!task_) {
            task_ = api.give(ped, weapon);
            ped_ = ped;
            weapon_ = weapon;
            return task_ ? SpawnStep::Pending : SpawnStep::Failed;
        }
        const int state = api.poll(task_, nullptr);
        if (state == 0) return SpawnStep::Pending;
        task_ = 0;
        return state == 1 ? SpawnStep::Ready : SpawnStep::Failed;
    }
    void cancel() {
        if (task_ && spawnApi().cancel) spawnApi().cancel(task_);
        task_ = 0;
    }
    bool pending() const { return task_ != 0; }
    uint32_t weapon() const { return weapon_; }

private:
    uint32_t task_ = 0;
    uint32_t weapon_ = 0;
    Ped ped_{};
};

}  // namespace luzlink::game
