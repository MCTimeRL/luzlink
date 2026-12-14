// LuzLink plugin: the player's own body (S2.1, docs/figur.md). Drives core::BodyController with GTA VI natives:
// - transforms the player into their assigned lead (and swaps bodies with the partner's puppet) via _CHANGE_PLAYER_TO_PED;
// - preserves vehicle & seat, full weapon wheel & ammo (incremental non-blocking queue, including back to original on
//   restore), health ratio and wanted level;
// - keeps a 2-slot reusable substitute pool (no leaking leads), protects parked bodies from Puppet (owns()), never
//   forgets the original lead on a blocked restore, and emergency-unparks on respawn onto a parked body;
// - backs up saves once before the first transform (LuzHook savesBackup) and recovers the story PERSCHAR after a
//   mid-session plugin reload (Insert). Script fiber only.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/body.h"
#include "async_spawn.h"
#include "natives.h"

namespace luzlink::game {

class Body {
public:
    struct Info {
        BodyPhase phase = BodyPhase::Original;
        Lead originalLead = Lead::None;
        Lead activeLead = Lead::None;
        bool transformed = false;
        bool backedUp = false;
        bool backupOk = false;
        BlockReason blocked = BlockReason::None;
        size_t weaponsQueued = 0;
        size_t weaponsTotal = 0;
        size_t weaponsGranted = 0;
        size_t parkedBodies = 0;
        uint32_t switches = 0;
        uint32_t recoveries = 0;
        std::string note;
    };

    struct Hooks {
        bool skyCamActive = false;
        bool skyCamReady = false;
        bool puppetMatchesTarget = false;
        Entity (*releasePuppet)(void* ctx) = nullptr;
        void (*takePuppet)(void* ctx, Entity ped, bool keep) = nullptr;
        void (*say)(void* ctx, const std::string& text, bool popup, int tone) = nullptr;
        void* ctx = nullptr;
    };

    // Reads [body] settings from LuzLink.ini and arms PERSCHAR recovery if a prior reload left the player transformed.
    void load(const std::wstring& iniPath);
    const BodyConfig& config() const { return ctrl_.config(); }
    void setConfig(const BodyConfig& cfg) { ctrl_.configure(cfg); }

    // Role / lifecycle intents (driven by Ghost).
    void setTarget(Lead target, bool asked, bool preferSwap);
    void requestRestore();

    // Every script-fiber frame: polls context, ticks BodyController, executes actions and drains WeaponQueue.
    void tick(uint32_t nowMs, const Hooks& hooks);

    // Direct operations (compatible with earlier callers and emergency manual restore).
    bool become(uint64_t model);
    Entity swapInto(Entity body);
    void restore();

    // Ownership & diagnostics (Puppet checks owns() so it never adopts or deletes a Body-managed ped).
    bool owns(Entity e) const;
    Entity original() const;
    bool changed() const;
    bool restoring() const { return ctrl_.restoring(); }
    bool recovering() const { return ctrl_.recovering(); }
    const std::string& note() const { return note_; }
    Info info() const;

private:
    struct SeatSnap {
        Entity vehicle{};
        int seat = -2;
        bool valid() const { return vehicle.valid() && seat >= -1; }
    };

    static EntityKey toKey(Entity e) { return EntityKey{e.a, e.b}; }
    static Entity fromKey(EntityKey k) { return Entity{k.a, k.b}; }

    BodyContext readContext(uint32_t nowMs, const Hooks& hooks) const;
    Loadout captureLoadout(Entity ped) const;
    void applyImmediateState(Entity next, const Loadout& lo, bool applyWeapons, bool applyVitals);
    void stepWeaponQueue();
    SeatSnap captureSeat(Entity ped) const;
    void placeInSeat(Entity ped, const SeatSnap& s) const;
    void park(Entity e, bool clearVehicle);
    void unpark(Entity e);
    bool isParkedByUs(Entity e) const;
    void markParked(Entity e, bool parked);
    Entity findPerscharPed(Lead lead) const;
    void persistActive(bool active, Lead originalLead);
    void prunePool();
    bool switchToLead(Lead target, bool restoringOriginal, uint32_t nowMs);
    bool recoverFromPerschar(Lead savedLead, uint32_t nowMs);

    std::wstring ini_;
    BodyController ctrl_;
    BodySlotPool pool_;
    AsyncSpawn leadSpawn_;       // a new body on its way (switchToLead says switchPending_)
    bool switchPending_ = false;
    AsyncGive give_;             // one weapon on its way, giving_ with its ammo
    WeaponAmmo giving_{};
    bool holdGiven_ = false;     // it was in the hand before the switch: take it out again
    uint32_t heldBefore_ = 0;
    void finishGive(Entity ped);
    std::vector<EntityKey> parkedSet_;
    bool backupOk_ = false;
    bool loaded_ = false;
    std::string note_;
};

}  // namespace luzlink::game
