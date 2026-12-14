// LuzLink core: the player's own body lifecycle (S2.1, docs/figur.md). Pure state machine, slot pool and weapon
// transfer queue, tested offline in coretest.cpp; plugin/body.cpp executes its actions through game natives.
//
// Invariants:
// - The original story lead is never forgotten until the player is confirmed back inside it (delayed restore when
//   dead, in a cutscene, ragdolled or mid-switch).
// - At most one substitute body per lead is parked and reused across sessions (no leaking invisible leads).
// - If the game ever puts the player back into a parked body (e.g. respawn after death), EmergencyUnpark fires
//   immediately on that frame so the player is never stuck invisible or frozen.
// - Before the very first transformation, BackupSave is emitted once (when enabled) so the player's saves are backed
//   up before _CHANGE_PLAYER_TO_PED runs.
// - After a plugin reload while transformed, RecoverPerschar restores the story lead via PERSCHAR lookup.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/roles.h"
#include "luzlink/vitals.h"

namespace luzlink {

// Full 128-bit entity handle mirror (matches LuzHook's Entity without pulling in natives.h).
struct EntityKey {
    uint64_t a = 0, b = 0;
    bool valid() const { return a != 0 || b != 0; }
    bool operator==(const EntityKey&) const = default;
    bool operator!=(const EntityKey&) const = default;
};

struct WeaponAmmo {
    uint32_t weapon = 0;    // 32-bit joaat of WEAPONSPEC_*
    uint32_t ammoType = 0;  // GET_PED_AMMO_TYPE_FROM_WEAPON (0: melee / no ammo type)
    int32_t ammo = -1;      // GET_PED_AMMO_BY_TYPE (-1: unknown / keep default)
    bool operator==(const WeaponAmmo&) const = default;
};

struct Loadout {
    uint32_t selected = 0;  // GET_SELECTED_PED_WEAPON (0: unarmed)
    std::vector<WeaponAmmo> weapons;
    float healthRatio = 1.f;   // 0..1 of max health
    float staminaRatio = 1.f;  // 0..1 of max stamina (S2.7)
    ArmourZones armour{};      // GTA VI body-part armour zones 0..5 (S2.7)
    int wantedLevel = 0;       // 0..5

    // Drops 0-hash entries, deduplicates by weapon (keeping highest ammo), ensures selected is present and first.
    void normalize();
    // Safe target health for a ped with maxHealth: never kills the ped on switch (at least max(20, 10%)).
    static int safeHealth(float ratio, int maxHealth);
};

// Incremental weapon transfer queue so giving 10-30 weapons via async giveWeapon never stalls the game.
class WeaponQueue {
public:
    void start(uint32_t generation, Loadout loadout, bool skipSelected);
    std::vector<WeaponAmmo> takeBatch(size_t maxCount);
    void clear();

    bool pending() const { return next_ < items_.size(); }
    size_t remaining() const { return next_ < items_.size() ? items_.size() - next_ : 0; }
    size_t total() const { return items_.size(); }
    size_t granted() const { return next_; }
    uint32_t generation() const { return generation_; }
    uint32_t selected() const { return selected_; }

private:
    uint32_t generation_ = 0;
    uint32_t selected_ = 0;
    std::vector<WeaponAmmo> items_;
    size_t next_ = 0;
};

// Tracks the game's original story lead and at most one reusable substitute body per lead (Lucia / Jason).
class BodySlotPool {
public:
    void recordOriginal(EntityKey e, Lead lead);
    void rebindOriginal(EntityKey e, Lead lead);  // PERSCHAR recovery after a reload
    EntityKey original() const { return original_; }
    Lead originalLead() const { return originalLead_; }
    bool hasOriginal() const { return original_.valid(); }
    bool isOriginal(EntityKey e) const { return original_.valid() && e == original_; }
    bool isTransformed(EntityKey current) const { return original_.valid() && current.valid() && current != original_; }

    // Picks an existing body for TARGET (original if it matches, else parked substitute). Removes a substitute from
    // the parked slot as it becomes active. Returns invalid when a new ped must be spawned.
    EntityKey takeReusable(Lead target);
    // Parks a body the player just left. If a different substitute already occupied LEAD's parked slot, returns it
    // so the caller can hide/delete it (should never happen under normal flow).
    EntityKey storeParked(Lead lead, EntityKey e);
    // Removes a dead/missing entity from the pool (e.g. !DOES_ENTITY_EXIST).
    void forget(EntityKey e);
    // True when E is owned by Body (original or parked substitute): Puppet must never adopt or delete it.
    bool owns(EntityKey e) const;
    // Clears original after a confirmed restore, keeping any parked substitute ready for reuse in the next session.
    void clearSession();
    void clearAll();

    EntityKey parkedOf(Lead lead) const;
    size_t parkedCount() const;

private:
    static int slotIndex(Lead l);
    EntityKey original_{};
    Lead originalLead_ = Lead::None;
    std::array<EntityKey, 2> parked_{};  // 0: Lucia, 1: Jason
};

struct BodyConfig {
    bool backupBeforeTransform = true;  // call LuzHook savesBackup once before the first transformation
    bool transferWeapons = true;        // copy full weapon wheel + ammo, not only the held weapon
    bool restoreWeaponsBack = true;     // copy weapons + ammo back onto the original lead on restore
    bool transferVitals = true;         // copy health ratio and preserve wanted level
    bool transformInSkyCam = true;      // transform unseen while SkyCam waits high above the city
    uint32_t retryMs = 1000;            // delay between retries after refusal or blocked context
    uint32_t maxWeaponsPerTick = 1;     // async giveWeapon calls allowed per frame (already-owned weapons sync instantly)
};

enum class BodyPhase : uint8_t {
    Original = 0,
    Transforming = 1,
    Transformed = 2,
    Restoring = 3,
    Recovering = 4,
};

enum class BlockReason : uint8_t {
    None = 0,
    NoPlayer,
    Dead,
    PlayerSwitch,
    Cutscene,
    Ragdoll,
    Falling,
    EnteringVehicle,
    NoControl,
    SkyCam,
};
const char* blockReasonText(BlockReason r, bool german);
const char* bodyPhaseText(BodyPhase p, bool german);

struct BodyContext {
    uint32_t nowMs = 0;
    bool hasPlayer = false;
    Lead currentLead = Lead::None;
    bool currentIsOriginal = true;
    bool currentIsPerschar = true;
    bool currentParked = false;  // invisible, frozen, or collision disabled on the active player ped
    bool dead = false;
    bool switching = false;
    bool cutscene = false;
    bool ragdoll = false;
    bool falling = false;
    bool enteringVehicle = false;
    bool controlOn = true;
    bool skyCamActive = false;
    bool skyCamReady = false;  // SkyCam is high up at Top, unseen, ready to place & transform
    bool inVehicle = false;
    int seat = -2;
    bool saveInProgress = false;
    bool partnerPuppetMatchesTarget = false;
};

struct BodyAction {
    enum class Kind : uint8_t {
        BackupSave,
        EmergencyUnpark,
        SwitchTo,
        SwapWithPuppet,
        RestoreOriginal,
        RecoverPerschar,
        Warn,
    } kind = Kind::Warn;
    Lead lead = Lead::None;
    bool aloneRevert = false;  // SwitchTo because the player switched alone during a session
    std::string reason;
};

class BodyController {
public:
    void configure(const BodyConfig& cfg) { cfg_ = cfg; }
    const BodyConfig& config() const { return cfg_; }

    static BlockReason checkSwitchable(const BodyContext& ctx, bool allowSkyCam);

    // Sets the desired lead for the active session (from Roles). Pass Lead::None to clear target without restoring.
    void setTarget(Lead target, bool asked, bool preferSwap);
    // Requests safe return to the game's original story lead. Stays in Restoring until onRestored() confirms it.
    void requestRestore();
    // Called on plugin startup when LuzLink.ini [body] reports an active transformation left behind by a reload.
    void requestRecovery(Lead savedOriginalLead);

    void tick(const BodyContext& ctx);
    std::vector<BodyAction>& actions() { return actions_; }

    // Feedback from plugin/body.cpp after carrying out an emitted action.
    void onSwitched(Lead nowLead, bool isOriginal, uint32_t nowMs);
    void onSwitchFailed(uint32_t nowMs);
    // The new body is still being created: not a failure, ask again with the next tick.
    void onSwitchPending() { nextTryAt_ = 0; }
    void onRestored(uint32_t nowMs, bool keepWeaponQueue = false);
    void onRecovered(bool restoredOriginal, uint32_t nowMs, bool keepWeaponQueue = false);
    void markBackedUp() { backedUp_ = true; }

    BodyPhase phase() const { return phase_; }
    Lead target() const { return target_; }
    Lead recoveryLead() const { return recoveryLead_; }
    BlockReason lastBlock() const { return lastBlock_; }
    bool backedUp() const { return backedUp_; }
    bool restoring() const { return phase_ == BodyPhase::Restoring; }
    bool recovering() const { return phase_ == BodyPhase::Recovering; }
    uint32_t switches() const { return switches_; }
    uint32_t fails() const { return fails_; }
    uint32_t recoveries() const { return recoveries_; }
    uint32_t generation() const { return generation_; }

    WeaponQueue& weaponQueue() { return weaponQueue_; }
    const WeaponQueue& weaponQueue() const { return weaponQueue_; }

private:
    BodyConfig cfg_{};
    BodyPhase phase_ = BodyPhase::Original;
    Lead target_ = Lead::None;
    Lead recoveryLead_ = Lead::None;
    bool asked_ = false;
    bool preferSwap_ = false;
    bool backedUp_ = false;
    bool saveWarned_ = false;
    bool restoreWarned_ = false;
    uint32_t nextTryAt_ = 0;
    uint32_t switches_ = 0;
    uint32_t fails_ = 0;
    uint32_t recoveries_ = 0;
    uint32_t generation_ = 0;
    BlockReason lastBlock_ = BlockReason::None;
    WeaponQueue weaponQueue_;
    std::vector<BodyAction> actions_;
};

}  // namespace luzlink
