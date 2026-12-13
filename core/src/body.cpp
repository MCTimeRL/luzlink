#include "luzlink/body.h"

#include <algorithm>
#include <cmath>

namespace luzlink {

void Loadout::normalize() {
    std::vector<WeaponAmmo> clean;
    clean.reserve(weapons.size() + 1);
    for (const auto& w : weapons) {
        if (!w.weapon) continue;
        auto it = std::find_if(clean.begin(), clean.end(), [&](const WeaponAmmo& x) { return x.weapon == w.weapon; });
        if (it == clean.end()) {
            clean.push_back(w);
        } else {
            if (w.ammo > it->ammo) it->ammo = w.ammo;
            if (!it->ammoType && w.ammoType) it->ammoType = w.ammoType;
        }
    }
    if (selected) {
        auto it = std::find_if(clean.begin(), clean.end(), [&](const WeaponAmmo& x) { return x.weapon == selected; });
        if (it == clean.end()) {
            clean.insert(clean.begin(), WeaponAmmo{selected, 0, -1});
        } else if (it != clean.begin()) {
            const WeaponAmmo held = *it;
            clean.erase(it);
            clean.insert(clean.begin(), held);
        }
    }
    weapons.swap(clean);
    healthRatio = std::clamp(healthRatio, 0.f, 1.f);
    staminaRatio = std::clamp(staminaRatio, 0.f, 1.f);
    for (size_t i = 0; i < kArmourZones; i++) {
        if (!std::isfinite(armour.max[i]) || armour.max[i] <= 0.f || armour.max[i] >= 1e6f) {
            armour.cur[i] = -1.f;
            armour.max[i] = -1.f;
        } else {
            armour.cur[i] = std::isfinite(armour.cur[i]) ? std::clamp(armour.cur[i], 0.f, armour.max[i]) : 0.f;
        }
    }
    wantedLevel = std::clamp(wantedLevel, 0, 5);
}

int Loadout::safeHealth(float ratio, int maxHealth) {
    if (maxHealth <= 0) return 100;
    const int minAlive = std::min(maxHealth, std::max(20, maxHealth / 10));
    const int target = static_cast<int>(std::lround(std::clamp(ratio, 0.f, 1.f) * static_cast<float>(maxHealth)));
    return std::clamp(target, minAlive, maxHealth);
}

void WeaponQueue::start(uint32_t generation, Loadout loadout, bool skipSelected) {
    loadout.normalize();
    generation_ = generation;
    selected_ = loadout.selected;
    items_.clear();
    next_ = 0;
    for (const auto& w : loadout.weapons) {
        if (skipSelected && selected_ && w.weapon == selected_) continue;
        items_.push_back(w);
    }
}

std::vector<WeaponAmmo> WeaponQueue::takeBatch(size_t maxCount) {
    std::vector<WeaponAmmo> out;
    if (maxCount == 0 || next_ >= items_.size()) return out;
    const size_t n = std::min(maxCount, items_.size() - next_);
    out.assign(items_.begin() + static_cast<ptrdiff_t>(next_), items_.begin() + static_cast<ptrdiff_t>(next_ + n));
    next_ += n;
    return out;
}

void WeaponQueue::clear() {
    items_.clear();
    next_ = 0;
    selected_ = 0;
}

int BodySlotPool::slotIndex(Lead l) {
    if (l == Lead::Lucia) return 0;
    if (l == Lead::Jason) return 1;
    return -1;
}

void BodySlotPool::recordOriginal(EntityKey e, Lead lead) {
    if (original_.valid() || !e.valid()) return;
    original_ = e;
    originalLead_ = lead;
}

void BodySlotPool::rebindOriginal(EntityKey e, Lead lead) {
    if (!e.valid()) return;
    original_ = e;
    originalLead_ = lead;
    for (auto& p : parked_)
        if (p == e) p = EntityKey{};
}

EntityKey BodySlotPool::takeReusable(Lead target) {
    if (original_.valid() && originalLead_ == target) return original_;
    const int idx = slotIndex(target);
    if (idx < 0 || !parked_[idx].valid()) return EntityKey{};
    const EntityKey e = parked_[idx];
    parked_[idx] = EntityKey{};
    return e;
}

EntityKey BodySlotPool::storeParked(Lead lead, EntityKey e) {
    if (!e.valid() || e == original_) return EntityKey{};
    const int idx = slotIndex(lead);
    if (idx < 0) return e;
    if (parked_[idx] == e) return EntityKey{};
    const EntityKey displaced = parked_[idx];
    parked_[idx] = e;
    return displaced;
}

void BodySlotPool::forget(EntityKey e) {
    if (!e.valid()) return;
    if (original_ == e) original_ = EntityKey{};
    for (auto& p : parked_)
        if (p == e) p = EntityKey{};
}

bool BodySlotPool::owns(EntityKey e) const {
    if (!e.valid()) return false;
    if (e == original_) return true;
    for (const auto& p : parked_)
        if (p == e) return true;
    return false;
}

void BodySlotPool::clearSession() {
    original_ = EntityKey{};
    originalLead_ = Lead::None;
}

void BodySlotPool::clearAll() {
    clearSession();
    parked_.fill(EntityKey{});
}

EntityKey BodySlotPool::parkedOf(Lead lead) const {
    const int idx = slotIndex(lead);
    return idx >= 0 ? parked_[idx] : EntityKey{};
}

size_t BodySlotPool::parkedCount() const {
    size_t n = 0;
    for (const auto& p : parked_)
        if (p.valid()) n++;
    return n;
}

const char* blockReasonText(BlockReason r, bool german) {
    switch (r) {
    case BlockReason::None: return "";
    case BlockReason::NoPlayer: return german ? "kein Spieler geladen" : "no player ped";
    case BlockReason::Dead: return german ? "Figur tot oder Respawn läuft" : "player dead or respawning";
    case BlockReason::PlayerSwitch: return german ? "Figurenwechsel des Spiels läuft" : "game player switch in progress";
    case BlockReason::Cutscene: return german ? "Zwischensequenz läuft" : "cutscene playing";
    case BlockReason::Ragdoll: return german ? "Figur liegt (Ragdoll)" : "player ragdolled";
    case BlockReason::Falling: return german ? "Figur fällt" : "player falling";
    case BlockReason::EnteringVehicle: return german ? "steigt gerade ein" : "entering vehicle";
    case BlockReason::NoControl: return german ? "Steuerung gesperrt" : "player control disabled";
    case BlockReason::SkyCam: return german ? "Kameraflug läuft" : "sky camera moving";
    default: return "?";
    }
}

const char* bodyPhaseText(BodyPhase p, bool german) {
    switch (p) {
    case BodyPhase::Original: return german ? "Original-Figur" : "original lead";
    case BodyPhase::Transforming: return german ? "wechselt Figur …" : "switching body …";
    case BodyPhase::Transformed: return german ? "LuzLink-Körper" : "LuzLink body";
    case BodyPhase::Restoring: return german ? "stellt Original wieder her …" : "restoring original …";
    case BodyPhase::Recovering: return german ? "stellt Story-Figur nach Neuladen her …" : "recovering story lead …";
    default: return "?";
    }
}

BlockReason BodyController::checkSwitchable(const BodyContext& ctx, bool allowSkyCam) {
    if (!ctx.hasPlayer) return BlockReason::NoPlayer;
    if (ctx.dead) return BlockReason::Dead;
    if (ctx.switching) return BlockReason::PlayerSwitch;
    if (ctx.cutscene) return BlockReason::Cutscene;
    if (ctx.ragdoll) return BlockReason::Ragdoll;
    if (ctx.falling) return BlockReason::Falling;
    if (ctx.enteringVehicle) return BlockReason::EnteringVehicle;
    if (ctx.skyCamActive) {
        // Only transform silently while SkyCam is parked high above the city (Top), never mid-hop or mid-descent.
        return (allowSkyCam && ctx.skyCamReady) ? BlockReason::None : BlockReason::SkyCam;
    }
    if (!ctx.controlOn) return BlockReason::NoControl;
    return BlockReason::None;
}

void BodyController::setTarget(Lead target, bool asked, bool preferSwap) {
    target_ = target;
    asked_ = asked;
    preferSwap_ = preferSwap;
    restoreWarned_ = false;
    if (target != Lead::None) {
        if (phase_ == BodyPhase::Restoring || phase_ == BodyPhase::Recovering) phase_ = BodyPhase::Transforming;
        nextTryAt_ = 0;  // try as soon as context permits
    }
}

void BodyController::requestRestore() {
    target_ = Lead::None;
    asked_ = false;
    preferSwap_ = false;
    weaponQueue_.clear();
    if (phase_ != BodyPhase::Original) {
        phase_ = BodyPhase::Restoring;
        nextTryAt_ = 0;
        restoreWarned_ = false;
    }
}

void BodyController::requestRecovery(Lead savedOriginalLead) {
    recoveryLead_ = savedOriginalLead;
    target_ = Lead::None;
    asked_ = false;
    preferSwap_ = false;
    weaponQueue_.clear();
    phase_ = BodyPhase::Recovering;
    nextTryAt_ = 0;
}

void BodyController::tick(const BodyContext& ctx) {
    // 1. Safety guard: the active player ped must NEVER stay invisible, frozen or collision-free (e.g. respawn after
    //    death onto the parked story lead).
    if (ctx.hasPlayer && ctx.currentParked) {
        actions_.push_back({BodyAction::Kind::EmergencyUnpark, ctx.currentLead, false, "active player ped was parked"});
    }

    // 2. Autosave awareness while transformed (S2.1 / F2).
    if (phase_ == BodyPhase::Transformed || phase_ == BodyPhase::Restoring) {
        if (ctx.saveInProgress && !saveWarned_) {
            saveWarned_ = true;
            actions_.push_back({BodyAction::Kind::Warn, ctx.currentLead, false, "autosave while transformed"});
        } else if (!ctx.saveInProgress) {
            saveWarned_ = false;
        }
    } else {
        saveWarned_ = false;
    }

    // 3. Post-reload recovery: bring back the game's story PERSCHAR if the player was left in LuzLink's body.
    if (phase_ == BodyPhase::Recovering) {
        if (!ctx.hasPlayer) return;
        if (ctx.currentIsPerschar) {
            // Game restarted or already back in a real story character: nothing to recover.
            phase_ = BodyPhase::Original;
            recoveryLead_ = Lead::None;
            lastBlock_ = BlockReason::None;
            return;
        }
        const BlockReason br = checkSwitchable(ctx, false);
        lastBlock_ = br;
        if (br != BlockReason::None) return;
        if (nextTryAt_ && static_cast<int32_t>(ctx.nowMs - nextTryAt_) < 0) return;
        actions_.push_back({BodyAction::Kind::RecoverPerschar, recoveryLead_, false, ""});
        nextTryAt_ = ctx.nowMs + cfg_.retryMs;
        return;
    }

    // 4. Delayed restore: never forget original until confirmed back inside it.
    if (phase_ == BodyPhase::Restoring) {
        if (!ctx.hasPlayer) return;
        if (ctx.currentIsOriginal) {
            phase_ = BodyPhase::Original;
            lastBlock_ = BlockReason::None;
            restoreWarned_ = false;
            return;
        }
        const BlockReason br = checkSwitchable(ctx, false);
        lastBlock_ = br;
        if (br != BlockReason::None) {
            if (!restoreWarned_) {
                restoreWarned_ = true;
                actions_.push_back({BodyAction::Kind::Warn, Lead::None, false,
                                    std::string("restore waiting: ") + blockReasonText(br, false)});
            }
            return;
        }
        if (nextTryAt_ && static_cast<int32_t>(ctx.nowMs - nextTryAt_) < 0) return;
        actions_.push_back({BodyAction::Kind::RestoreOriginal, Lead::None, false, ""});
        nextTryAt_ = ctx.nowMs + cfg_.retryMs;
        return;
    }

    // 5. No active target: reconcile phase with reality.
    if (target_ == Lead::None) {
        lastBlock_ = BlockReason::None;
        if (ctx.hasPlayer) phase_ = ctx.currentIsOriginal ? BodyPhase::Original : BodyPhase::Transformed;
        return;
    }

    if (!ctx.hasPlayer) return;

    // Already on the wanted lead.
    if (ctx.currentLead == target_) {
        phase_ = ctx.currentIsOriginal ? BodyPhase::Original : BodyPhase::Transformed;
        asked_ = false;
        preferSwap_ = false;
        lastBlock_ = BlockReason::None;
        return;
    }

    // Need to switch (assigned role, agreed swap, or reverting an illicit solo switch).
    const BlockReason br = checkSwitchable(ctx, cfg_.transformInSkyCam);
    lastBlock_ = br;
    if (br != BlockReason::None) return;
    if (nextTryAt_ && static_cast<int32_t>(ctx.nowMs - nextTryAt_) < 0) return;

    // One-time savegame backup before the very first transformation.
    if (cfg_.backupBeforeTransform && !backedUp_ && ctx.currentIsOriginal) {
        backedUp_ = true;
        actions_.push_back({BodyAction::Kind::BackupSave, target_, false, "before-luzlink-body"});
    }

    const bool alone = !asked_;
    phase_ = BodyPhase::Transforming;
    if (!alone && preferSwap_ && ctx.partnerPuppetMatchesTarget) {
        actions_.push_back({BodyAction::Kind::SwapWithPuppet, target_, false, ""});
    } else {
        actions_.push_back({BodyAction::Kind::SwitchTo, target_, alone, ""});
    }
    nextTryAt_ = ctx.nowMs + cfg_.retryMs;
}

void BodyController::onSwitched(Lead nowLead, bool isOriginal, uint32_t nowMs) {
    (void)nowLead;
    generation_++;
    switches_++;
    asked_ = false;
    preferSwap_ = false;
    lastBlock_ = BlockReason::None;
    phase_ = isOriginal ? BodyPhase::Original : BodyPhase::Transformed;
    nextTryAt_ = nowMs + cfg_.retryMs;
}

void BodyController::onSwitchFailed(uint32_t nowMs) {
    fails_++;
    preferSwap_ = false;  // next attempt falls back to SwitchTo if SwapWithPuppet failed
    nextTryAt_ = nowMs + cfg_.retryMs;
}

void BodyController::onRestored(uint32_t nowMs, bool keepWeaponQueue) {
    generation_++;
    if (!keepWeaponQueue) weaponQueue_.clear();
    target_ = Lead::None;
    asked_ = false;
    preferSwap_ = false;
    restoreWarned_ = false;
    lastBlock_ = BlockReason::None;
    phase_ = BodyPhase::Original;
    nextTryAt_ = nowMs;
}

void BodyController::onRecovered(bool restoredOriginal, uint32_t nowMs, bool keepWeaponQueue) {
    if (restoredOriginal) {
        generation_++;
        recoveries_++;
        if (!keepWeaponQueue) weaponQueue_.clear();
        recoveryLead_ = Lead::None;
        lastBlock_ = BlockReason::None;
        phase_ = BodyPhase::Original;
        nextTryAt_ = nowMs;
    } else {
        fails_++;
        nextTryAt_ = nowMs + cfg_.retryMs;
    }
}

}  // namespace luzlink
