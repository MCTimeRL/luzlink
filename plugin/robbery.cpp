#include "robbery.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "safe_ecs.h"

namespace luzlink::game {
namespace {

// Verified GTA VI 1.0.2.1 native IDs (docs/research/ueberfaelle.md & LuzHook src/cash.cpp).
constexpr uint64_t kInventoryOfPed = 0x5C09919CEC2DCB5Dull;
constexpr uint64_t kInvGetItemCount = 0x0368842118780FA2ull;
constexpr uint32_t kCashItemHash = 0x7C407083u;  // currency_cash

constexpr uint64_t kGetLeftoverLootCash = 0xFAEE8DE190FD4A1Aull;
constexpr uint64_t kGetFreeAimingAt = 0xF47CF152597E83EEull;
constexpr uint64_t kIsPedIntimidated = 0x47C1D415A88864AAull;
constexpr uint64_t kIsPedUsingScenario = 0x7F07AEBCA854B5CFull;
constexpr uint64_t kGetInteriorFromEntity = 0xA89B909E4BE89767ull;
constexpr uint64_t kGetIsAnimal = 0x0BAB99D665EFF0E3ull;
constexpr uint64_t kGetIsSpottedByLaw = 0xEF280E0ED5DFF234ull;
constexpr uint64_t kTaskHandsUp = 0x865806EF0D154CE6ull;
constexpr uint64_t kTaskCower = 0x716F71EAC14E0161ull;
constexpr uint64_t kTaskFleePed = 0x9202831602BAE8A5ull;
constexpr uint64_t kTaskCombatPed = 0xF8453B7B0E991B7Bull;

using SetStoryCashFn = int (*)(long long);

SetStoryCashFn resolveSetStoryCash() {
    static bool resolved = false;
    static SetStoryCashFn fn = nullptr;
    if (!resolved) {
        resolved = true;
        if (HMODULE h = GetModuleHandleW(L"LuzHook.dll"))
            fn = reinterpret_cast<SetStoryCashFn>(GetProcAddress(h, "setStoryCash"));
    }
    return fn;
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
Vec3 posOf(Entity e) { return fromGame(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(L"robbery", key, def ? 1 : 0, ini.c_str()) != 0;
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"robbery", key, val ? L"1" : L"0", ini.c_str());
}

}  // namespace

void RobberyController::load(const std::wstring& iniPath) {
    cfg_ = RobberyConfig{};
    cfg_.enabled = readIniBool(iniPath, L"enabled", true);
    cfg_.hostages = readIniBool(iniPath, L"hostages", true);
    cfg_.hideoutEscape = readIniBool(iniPath, L"hideout_escape", true);
    cfg_.probe = readIniBool(iniPath, L"probe", false);
    wchar_t modeBuf[32] = {};
    GetPrivateProfileStringW(L"robbery", L"split_mode", L"split", modeBuf, 32, iniPath.c_str());
    cfg_.splitMode = (_wcsicmp(modeBuf, L"taker") == 0) ? LootSplitMode::TakerKeepsAll : LootSplitMode::Split5050;
    sync_.configure(cfg_);
}

void RobberyController::reset(bool host, uint32_t now) {
    host_ = host;
    sync_.reset(host, now);
    sync_.configure(cfg_);
    pendingCashDelta_ = 0;
    lastWalletCash_ = -1;
    haveLastWallet_ = false;
    nextCashRetryAt_ = 0;
    nextPollAt_ = 0;
    nextEscapePollAt_ = 0;
    spottedVehicle_ = {};
    robbedInteriorId_ = 0;
    disguisedActive_ = false;
}

void RobberyController::setEnabled(bool on, const std::wstring& iniPath) {
    cfg_.enabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"enabled", on);
}

void RobberyController::setHostages(bool on, const std::wstring& iniPath) {
    cfg_.hostages = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"hostages", on);
}

void RobberyController::setSplitMode(LootSplitMode mode, const std::wstring& iniPath) {
    cfg_.splitMode = mode;
    sync_.configure(cfg_);
    if (!iniPath.empty())
        WritePrivateProfileStringW(L"robbery", L"split_mode", mode == LootSplitMode::TakerKeepsAll ? L"taker" : L"split",
                                   iniPath.c_str());
}

void RobberyController::setHideoutEscape(bool on, const std::wstring& iniPath) {
    cfg_.hideoutEscape = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"hideout_escape", on);
}

bool RobberyController::claimActiveLoot(uint32_t now) {
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    const auto st = sync_.stats();
    if (st.phase != RobberyPhase::LootReady && st.phase != RobberyPhase::Emptying) return false;
    return sync_.claimLoot(st.activeRobberyId, 0, st.cashAvailable, posOf(me), false, now);
}

int64_t RobberyController::readWalletCash(Entity me) {
    if (!exists(me) || !nativeExists(kInventoryOfPed) || !nativeExists(kInvGetItemCount)) return -1;
    const uint32_t inv = lh::invoke<uint32_t>(kInventoryOfPed, me);
    if (inv == 0) return -1;
    const int count = INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(static_cast<int>(inv), kCashItemHash, TRUE);
    return count >= 0 ? static_cast<int64_t>(count) : -1;
}

void RobberyController::flushPendingCash(Entity me, uint32_t now) {
    if (pendingCashDelta_ == 0) return;
    if (nextCashRetryAt_ != 0 && timeDiff(now, nextCashRetryAt_) < 0) return;
    SetStoryCashFn setCash = resolveSetStoryCash();
    if (!setCash) {
        // S7.1 fallback: keep ledger recorded without crashing if older LuzHook.dll lacks setStoryCash.
        pendingCashDelta_ = 0;
        return;
    }
    const int64_t cur = readWalletCash(me);
    if (cur < 0) {
        nextCashRetryAt_ = now + 500;
        return;
    }
    const long long target = std::clamp<long long>(cur + pendingCashDelta_, 0LL, 999999999LL);
    const int rc = setCash(target);
    if (rc == 1) {
        if (cfg_.probe) {
            char line[160];
            std::snprintf(line, sizeof(line), "LuzLink: robbery (S6.4): applied cash delta %+lld -> wallet $%lld",
                          static_cast<long long>(pendingCashDelta_), target);
            logLine(line);
        }
        lastWalletCash_ = target;
        haveLastWallet_ = true;
        pendingCashDelta_ = 0;
        nextCashRetryAt_ = 0;
    } else if (rc == 2) {
        // LuzHook async first-time memory search running; retry cleanly in 500 ms.
        nextCashRetryAt_ = now + 500;
    } else {
        if (cfg_.probe) logLine("LuzLink: robbery (S6.4): setStoryCash unavailable (kept in ledger)");
        pendingCashDelta_ = 0;
    }
}

void RobberyController::applyHostageCommand(const HostageCommand& cmd, const SharedWorld& shared, Entity me) const {
    if (cmd.pedNetId == 0) return;
    const Entity ped = shared.entityOf(cmd.pedNetId);
    if (!exists(ped) || PED::IS_PED_DEAD_OR_DYING(ped, TRUE) != FALSE) return;
    const Entity threat = exists(me) ? me : Entity{};
    switch (cmd.reaction) {
    case HostageReaction::HandsUp:
        if (nativeExists(kTaskHandsUp)) TASK::TASK_HANDS_UP(ped, 6500, threat, -1, 0);
        break;
    case HostageReaction::Cower:
        if (nativeExists(kTaskCower)) TASK::TASK_COWER(ped, 6500, threat, 0);
        break;
    case HostageReaction::Flee:
        if (nativeExists(kTaskFleePed) && threat.valid()) TASK::TASK_FLEE_PED(ped, threat, 0, -1);
        break;
    case HostageReaction::Fight:
        if (nativeExists(kTaskCombatPed) && threat.valid()) TASK::TASK_COMBAT_PED(ped, threat, 0, 0, 16, 0);
        break;
    case HostageReaction::Released:
        TASK::CLEAR_PED_TASKS(ped, FALSE, FALSE);
        break;
    default:
        break;
    }
}

bool RobberyController::onEvent(const RobberyEvent& ev, const SharedWorld& shared, uint32_t now) {
    bool isOwner = false;
    if (ev.targetNetId != 0) {
        const Entity e = shared.entityOf(ev.targetNetId);
        // Check ownership via SharedWorld::forEachOwned only if target is known locally.
        if (exists(e)) {
            shared.forEachOwned([&](NetId id, Thing, Entity, Vec3) {
                if (id == ev.targetNetId) isOwner = true;
            });
        }
    }
    const bool ok = sync_.onEvent(ev, isOwner, now);
    if (ok && cfg_.probe) {
        char line[160];
        std::snprintf(line, sizeof(line), "LuzLink: robbery (S6): rx %s rid=%u target=%u amt=%d prog=%u state=%u",
                      robberyOpName(ev.op), ev.robberyId, unsigned(ev.targetNetId), ev.amount, unsigned(ev.progress),
                      unsigned(ev.state));
        logLine(line);
    }
    return ok;
}

void RobberyController::tick(Link& link, SharedWorld& shared, WantedController& wanted, uint32_t now, Entity puppet,
                             bool suspended, const IsProtectedFn& isProtected, const NotifyFn& notify) {
    if (suspended || link.state() != Link::State::Connected) return;
    const Entity me = activeLocalPed();
    if (!exists(me)) return;

    flushPendingCash(me, now);

    const bool coupledWanted = wanted.coupled() && wanted.info().stats.authStars > 0;

    // 1. S6.1 + S6.3 aiming / intimidation & local loot detection (~5 Hz budget).
    if (cfg_.enabled && (nextPollAt_ == 0 || timeDiff(now, nextPollAt_) >= 200)) {
        nextPollAt_ = now;
        const Vec3 myPos = posOf(me);
        const int inter = nativeExists(kGetInteriorFromEntity) ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0;

        // Detect engine-credited register/counter cash during an active store robbery -> split with partner!
        const int64_t wallet = readWalletCash(me);
        if (wallet >= 0) {
            if (haveLastWallet_ && pendingCashDelta_ == 0) {
                const int64_t diff = wallet - lastWalletCash_;
                const auto curPhase = sync_.phase();
                if (diff >= 25 && diff <= kMaxLootPerClaim &&
                    (curPhase == RobberyPhase::Threatened || curPhase == RobberyPhase::Emptying ||
                     curPhase == RobberyPhase::LootReady)) {
                    sync_.claimLoot(sync_.activeRobberyId(), 0, static_cast<int32_t>(diff), myPos, true, now);
                }
            }
            lastWalletCash_ = wallet;
            haveLastWallet_ = true;
        }

        // Check if local player is aiming at a clerk or bystander.
        alignas(16) Entity aimTarget{};
        const int playerId = activeLocalPlayerId();
        const bool aiming = playerId >= 0 && nativeExists(kGetFreeAimingAt) &&
                            PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT(playerId, reinterpret_cast<Any>(&aimTarget)) != FALSE;
        if (aiming && exists(aimTarget) && aimTarget != me && aimTarget != puppet &&
            ENTITY::IS_ENTITY_A_PED(aimTarget) != FALSE && PED::IS_PED_DEAD_OR_DYING(aimTarget, TRUE) == FALSE &&
            !(isProtected && isProtected(aimTarget))) {
            const bool isAnimal = nativeExists(kGetIsAnimal) && ENTITY::GET_IS_ANIMAL(aimTarget) != FALSE;
            const bool isCop = ecs::isPedACopSafe(aimTarget);
            if (!isAnimal && !isCop) {
                const Vec3 tPos = posOf(aimTarget);
                const float distM = length(tPos - myPos);
                if (distM <= 16.f) {
                    const bool firing = PED::IS_PED_SHOOTING(me) != FALSE;
                    const bool inStore = inter > 0;
                    const bool scenarioClerk =
                        inStore && ((nativeExists(kIsPedUsingScenario) &&
                                     PED::IS_PED_USING_ANY_SCENARIO(aimTarget, FALSE) != FALSE) ||
                                    (nativeExists(kIsPedIntimidated) && PED::_IS_PED_INTIMIDATED(aimTarget) != FALSE));

                    NetId nid = shared.idOf(aimTarget);
                    if (nid == 0) {
                        nid = shared.adopt(aimTarget, Thing::Ped, now, EntityPriority::Interacted,
                                           host_ && scenarioClerk, &link);
                    }
                    if (nid != 0) {
                        if (inStore && (scenarioClerk || nid == sync_.activeClerk())) {
                            robbedInteriorId_ = static_cast<uint32_t>(inter);
                            const int32_t lootCash =
                                nativeExists(kGetLeftoverLootCash)
                                    ? std::max(0, ENTITY::_GET_LEFTOVER_LOOT_CASH_AMOUNT(aimTarget))
                                    : 0;
                            sync_.onLocalStoreThreat(nid, static_cast<uint32_t>(inter), tPos, true, firing, lootCash,
                                                     now);
                        } else if (cfg_.hostages) {
                            bool isOwner = false;
                            shared.forEachOwned([&](NetId id, Thing, Entity, Vec3) {
                                if (id == nid) isOwner = true;
                            });
                            sync_.onLocalIntimidate(nid, isOwner, myPos, distM, true, firing, now);
                        }
                    }
                }
            }
        }
    }

    // 2. S6.5 Escape hideout & undetected vehicle-disguise tracker (~2 Hz while coupled & wanted).
    if (cfg_.hideoutEscape && (nextEscapePollAt_ == 0 || timeDiff(now, nextEscapePollAt_) >= 500)) {
        nextEscapePollAt_ = now;
        if (!coupledWanted) {
            spottedVehicle_ = {};
            disguisedActive_ = false;
            sync_.updateEscapeCover(false, false, false, true, now);
        } else {
            const bool spotted = nativeExists(kGetIsSpottedByLaw) && LAW::_GET_IS_PED_SPOTTED_BY_LAW(me, 0) != FALSE;
            const int inter = nativeExists(kGetInteriorFromEntity) ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0;
            const bool inHideout = inter > 0 && static_cast<uint32_t>(inter) != robbedInteriorId_;
            const Entity curCar = playerCar();
            if (spotted) {
                spottedVehicle_ = curCar;
                disguisedActive_ = false;
            } else if (curCar.valid() && spottedVehicle_.valid() && curCar != spottedVehicle_) {
                disguisedActive_ = true;
            }
            sync_.updateEscapeCover(true, inHideout, disguisedActive_, !spotted, now);
        }
    }

    // 3. Drain core RobberySync outputs.
    const RobberyDrain drain = sync_.tick(now, coupledWanted);
    for (const auto& ev : drain.outgoing) link.post(encodeEvent(ev));
    if (drain.crimeTrigger.active) wanted.reportCrime(drain.crimeTrigger.minStars, drain.crimeTrigger.pos, now);
    if (drain.triggerHideoutClear && host_) wanted.clearCoupledEscape();
    if (drain.removeLootProp && drain.removeLootPropId != 0) shared.removeById(link, drain.removeLootPropId);
    for (const auto& hc : drain.hostageCommands) applyHostageCommand(hc, shared, me);
    for (const auto& cd : drain.cashDeltas) pendingCashDelta_ += cd.amount;
    if (pendingCashDelta_ != 0) flushPendingCash(me, now);
    if (notify && (!drain.noticeEn.empty() || !drain.noticeDe.empty()))
        notify(drain.noticeEn, drain.noticeDe, drain.noticeTone);
}

RobberyController::Info RobberyController::info() const {
    Info out;
    out.config = cfg_;
    out.stats = sync_.stats();
    out.cashSdkAvailable = resolveSetStoryCash() != nullptr;
    out.pendingCashDelta = pendingCashDelta_;
    out.lastWalletCash = lastWalletCash_;
    return out;
}

}  // namespace luzlink::game
