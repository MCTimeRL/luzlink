#include "phonetrade.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

#include "economy.h"
#include "main.h"
#include "natives.h"
#include "viewport_proj.h"

namespace luzlink::game {
namespace {

// Verified GTA VI 1.0.2.1 constants & safe natives (docs/research/handy.md & ysc-natives-1.0.2.1.md).
constexpr uint32_t kGameBuild1021 = 1794606036u;
constexpr uintptr_t kRvaUiBindingRoots = 0x09E24948ull;
constexpr uint32_t kAddReasonDefault = 0xE4DF46D5u;
constexpr uint32_t kWeaponUnarmedHash = 0xA2719263u;
constexpr uint32_t kWeaponUnarmedHashAlt = 0xF32D58C4u;
constexpr uint32_t kWeaponUnarmedHashVi = 0x5595784Fu;  // GTA VI 1.0.2.1 _GET_DEFAULT_UNARMED_WEAPON_HASH
constexpr uint32_t kBonePhRHandHash = 0x81D2D8BEu;      // joaat("PH_R_Hand")
constexpr uint32_t kBoneSkelRHandHash = 0xB35ABA83u;    // joaat("SKEL_R_Hand")

constexpr uint64_t kNatInvIdFromPed = 0x5C09919CEC2DCB5Dull;
constexpr uint64_t kNatInvIsValid = 0x966C9177B27F5C85ull;
constexpr uint64_t kNatInvGetCharRootGuid = 0x3A4F8A203A40DC55ull;
constexpr uint64_t kNatInvGetGuidFromItemId = 0xE7A37576779202C1ull;
constexpr uint64_t kNatInvGetItemCountGuid = 0xFDC7DDEE3681F2DCull;
constexpr uint64_t kNatInvGetItemCountItem = 0x0368842118780FA2ull;
constexpr uint64_t kNatInvGetItem = 0x3B546F7668FF1710ull;
constexpr uint64_t kNatInvGetItemChild = 0xD4C7C4BB3265B7A0ull;
constexpr uint64_t kNatPhoneTask = 0x7D0DA88AD501AD08ull;
constexpr uint64_t kNatPhoneActive = 0x7030AF245D52AA90ull;
constexpr uint64_t kNatPhoneState = 0xA0567FFC02A30D36ull;
constexpr uint64_t kNatGetPedRightHandEntity = 0x562E4C2A72A20A2Full;
constexpr uint64_t kNatGetModelDimensions = 0x2FAB58182347222Aull;
constexpr uint64_t kNatGetOffsetInWorldCoords = 0x4F1ED7B7E7660CD7ull;
constexpr uint64_t kNatGetScreenCoordFromWorld = 0x3374F13934AF2850ull;
constexpr uint64_t kNatGetPedBoneCoords = 0xBF1794B1E83F8039ull;
constexpr uint64_t kNatGetFinalCamCoord = 0x13D4BE90ACAD1FDAull;
constexpr uint64_t kNatGetClockHours = 0x3D4E6E6637D30DF7ull;
constexpr uint64_t kNatGetClockMinutes = 0x47DC2440B1E9DDCEull;
constexpr uint64_t kNatWeapGuidAtAttach = 0xA71ADD9A96D61DDEull;
constexpr uint64_t kNatWeapCurrentGuid = 0xC498B5E24B6DE1D7ull;
constexpr uint64_t kNatWeapTypeOfGuid = 0xDCE05283B904C370ull;
constexpr uint64_t kNatWeapRemoveByGuid = 0x6E7EEB7AAE3C48EAull;
constexpr uint64_t kNatWeapAmmoFromGuid = 0xDE0AE69BB7DC0EC5ull;
constexpr uint64_t kNatWeapClipByUid = 0x767F0AE99870FF7Aull;
constexpr uint64_t kNatWeapSetClip = 0x29A34B68232D56CBull;
constexpr uint64_t kNatWeapAmmoType = 0xCD94608B80152C74ull;
constexpr uint64_t kNatWeapAmmoByType = 0xAA86B93EC62DDFCEull;
constexpr uint64_t kNatWeapSetAmmoByType = 0xEE189281A02E1E0Full;
constexpr uint64_t kNatWeapCurObj = 0x650F4A03C4C6F56Cull;
constexpr uint64_t kNatWeapAddObjComp = 0x7EB4D8252084C7E1ull;

// Common GTA VI ammo type hashes polled in addition to equipped/holstered weapons.
constexpr uint32_t kCommonAmmoHashes[] = {
    0x743D4F54u,  // AMMO_PISTOL
    0x6C7D23B8u,  // AMMO_SMG
    0xD05319F0u,  // AMMO_RIFLE
    0x90083D3Bu,  // AMMO_SHOTGUN
    0x4C98087Bu,  // AMMO_SNIPER
    0x781E451Du,  // AMMO_MG
};

using GetCashSplitFn = int (*)(long long*, long long*);
using SetCashSlotFn = int (*)(uint32_t, long long);
using AddCashSlotFn = int (*)(uint32_t, long long, long long*);
using IsUiBindingRootActiveFn = BOOL (*)(uint32_t);
using GetUiBindingRootFn = uint64_t (*)(uint32_t);
using PollNativePhoneUiFn = int (*)(int, int, const char*, int*, int*, int*);
using LuzMenuIsOpenFn = BOOL (*)();
using LuzMenuToggleFn = void (*)();

struct HookApi {
    bool resolved = false;
    GetCashSplitFn getCashSplit = nullptr;
    SetCashSlotFn setCashSlot = nullptr;
    AddCashSlotFn addCashSlot = nullptr;
    IsUiBindingRootActiveFn isUiRootActive = nullptr;
    GetUiBindingRootFn getUiRoot = nullptr;
    PollNativePhoneUiFn pollPhoneUi = nullptr;
};

const HookApi& hookApi() {
    static HookApi api{};
    if (!api.resolved) {
        api.resolved = true;
        if (HMODULE h = GetModuleHandleW(L"LuzHook.dll")) {
            api.getCashSplit = reinterpret_cast<GetCashSplitFn>(GetProcAddress(h, "getStoryCashSplit"));
            api.setCashSlot = reinterpret_cast<SetCashSlotFn>(GetProcAddress(h, "setStoryCashSlot"));
            api.addCashSlot = reinterpret_cast<AddCashSlotFn>(GetProcAddress(h, "addStoryCashSlot"));
            api.isUiRootActive = reinterpret_cast<IsUiBindingRootActiveFn>(GetProcAddress(h, "isUiBindingRootActive"));
            api.getUiRoot = reinterpret_cast<GetUiBindingRootFn>(GetProcAddress(h, "getUiBindingRoot"));
            api.pollPhoneUi = reinterpret_cast<PollNativePhoneUiFn>(GetProcAddress(h, "pollNativePhoneUi"));
        }
    }
    return api;
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(L"phonetrade", key, def ? 1 : 0, ini.c_str()) != 0;
}

float readIniFloat(const std::wstring& ini, const wchar_t* key, float def) {
    wchar_t buf[32] = {};
    wchar_t defBuf[32] = {};
    std::swprintf(defBuf, 32, L"%.2f", def);
    GetPrivateProfileStringW(L"phonetrade", key, defBuf, buf, 32, ini.c_str());
    wchar_t* end = nullptr;
    const float v = std::wcstof(buf, &end);
    return (end != buf && std::isfinite(v)) ? v : def;
}

// Pure read-only SEH lookup for g_uiBindingRoots (game + 0x09E24948): Abseil 0x190-byte interleaved Swiss groups.
uint64_t lookupUiBindingRootPtrSeh(uint32_t keyHash) {
    if (keyHash == 0 || getGameVersion() != kGameBuild1021) return 0;
    const auto base = reinterpret_cast<uintptr_t>(getGameBase());
    if (base < 0x10000) return 0;
    __try {
        const auto* tbl = reinterpret_cast<const uint8_t*>(base + kRvaUiBindingRoots);
        const uint32_t numGroups = *reinterpret_cast<const uint32_t*>(tbl + 0x00);
        const uintptr_t groupsPtr = *reinterpret_cast<const uintptr_t*>(tbl + 0x08);
        if (numGroups == 0 || (numGroups & (numGroups - 1)) != 0 || numGroups > 4096u || groupsPtr < 0x10000) return 0;

        uint32_t h = keyHash;
        h ^= h >> 16;
        h *= 0x85EBCA6Bu;
        h ^= h >> 13;
        h *= 0xC2B2AE35u;
        h ^= h >> 16;
        const uint8_t tag = static_cast<uint8_t>(h & 0x7Fu);
        const uint32_t mask = numGroups - 1u;
        uint32_t g = (h >> 7) & mask;
        const uint32_t maxSteps = std::min<uint32_t>(numGroups, 64u);

        for (uint32_t step = 0; step < maxSteps; ++step, g = (g + 1u) & mask) {
            const uint8_t* grp = reinterpret_cast<const uint8_t*>(groupsPtr + static_cast<uintptr_t>(g) * 0x190u);
            bool sawEmpty = false;
            for (int s = 0; s < 16; ++s) {
                const uint8_t c = grp[s];
                if (c == tag) {
                    const uint8_t* slot = grp + 0x10 + static_cast<size_t>(s) * 24u;
                    const uint32_t k = *reinterpret_cast<const uint32_t*>(slot);
                    const uint64_t val = *reinterpret_cast<const uint64_t*>(slot + 8);
                    if (k == keyHash && val >= 0x10008ull && val <= 0x00007FFFFFFFFFFFull) return val - 8;
                } else if (c == 0x80u) {
                    sawEmpty = true;
                }
            }
            if (sawEmpty) break;
        }
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

bool checkUiBindingRoot(uint32_t hash) {
    if (const auto fn = hookApi().isUiRootActive) {
        return fn(hash) != FALSE;
    }
    return lookupUiBindingRootPtrSeh(hash) != 0;
}

bool guidNonZero(const uint8_t guid[16]);

bool readCashSlotNative(Entity me, uint32_t slotHash, int64_t& outAmount) {
    outAmount = 0;
    if (!exists(me) || !nativeExists(kNatInvIdFromPed) || !nativeExists(kNatInvGetGuidFromItemId) ||
        !nativeExists(kNatInvGetItemCountGuid)) {
        return false;
    }
    const int invId = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me);
    if (invId == 0 || invId == -1) return false;
    if (nativeExists(kNatInvIsValid) && lh::invoke<BOOL>(kNatInvIsValid, invId) == FALSE) return false;

    alignas(16) uint8_t rootGuid[16] = {};
    bool hasRoot = false;
    if (nativeExists(kNatInvGetCharRootGuid)) {
        INVENTORY::_INVENTORY_GET_CHARACTER_ROOT_GUID(invId, reinterpret_cast<Any>(rootGuid));
        hasRoot = guidNonZero(rootGuid);
    }

    auto tryParent = [&](Any parentArg, uint32_t querySlot) -> bool {
        alignas(16) uint8_t guid[16] = {};
        if (INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID(invId, parentArg, kPhoneCashItemHash, querySlot,
                                                      reinterpret_cast<Any>(guid)) == FALSE) {
            return false;
        }
        const int cnt = INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID(invId, reinterpret_cast<Any>(guid), FALSE);
        if (cnt < 0) return false;
        outAmount = static_cast<int64_t>(cnt);
        return true;
    };

    const uint32_t altSlot = (slotHash == kPhoneSlotPocketHash) ? kPhoneSlotPocketLegacyHash : 0u;
    if (hasRoot) {
        if (tryParent(reinterpret_cast<Any>(rootGuid), slotHash)) return true;
        if (altSlot != 0u && tryParent(reinterpret_cast<Any>(rootGuid), altSlot)) return true;
    }
    if (tryParent(0, slotHash)) return true;
    if (altSlot != 0u && tryParent(0, altSlot)) return true;
    return false;
}

bool guidNonZero(const uint8_t guid[16]) {
    uint64_t a = 0, b = 0;
    std::memcpy(&a, guid, 8);
    std::memcpy(&b, guid + 8, 8);
    return (a | b) != 0;
}

bool guidEqual(const uint8_t a[16], const uint8_t b[16]) { return std::memcmp(a, b, 16) == 0; }

bool isUnarmedHash(uint32_t h, uint32_t dynamicUnarmed = 0) {
    return h == 0 || h == kWeaponUnarmedHash || h == kWeaponUnarmedHashAlt || h == kWeaponUnarmedHashVi ||
           (dynamicUnarmed != 0 && h == dynamicUnarmed);
}

void readWeaponAttachments(int invId, const uint8_t guid[16], std::vector<uint32_t>& outAttachments) {
    outAttachments.clear();
    if (invId == 0 || invId == -1) return;
    if (!nativeExists(kNatInvGetItem) || !nativeExists(kNatInvGetItemChild)) return;

    alignas(16) uint8_t itemBuf[128] = {};
    alignas(16) uint8_t guidCopy[16] = {};
    std::memcpy(guidCopy, guid, 16);
    if (INVENTORY::INVENTORY_GET_INVENTORY_ITEM(invId, reinterpret_cast<Any>(guidCopy),
                                                reinterpret_cast<Any>(itemBuf), FALSE) == FALSE) {
        return;
    }
    int32_t childCount = 0;
    std::memcpy(&childCount, itemBuf + 0x38, sizeof(childCount));
    if (childCount <= 0) return;
    const int32_t capped = std::min<int32_t>(childCount, 32);
    for (int32_t i = 0; i < capped && outAttachments.size() < kPhoneTradeMaxAttachments; ++i) {
        alignas(16) uint8_t childBuf[64] = {};
        if (INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD(invId, reinterpret_cast<Any>(guidCopy), i,
                                                           reinterpret_cast<Any>(childBuf)) == FALSE) {
            continue;
        }
        uint32_t compHash = 0;
        std::memcpy(&compHash, childBuf + 0x10, sizeof(compHash));
        if (compHash == 0) continue;
        if (std::find(outAttachments.begin(), outAttachments.end(), compHash) == outAttachments.end()) {
            outAttachments.push_back(compHash);
        }
    }
}

bool findLocalWeaponGuid(Entity me, uint32_t weaponHash, uint8_t outGuid[16], uint8_t* outAttachPoint) {
    std::memset(outGuid, 0, 16);
    if (!exists(me) || isUnarmedHash(weaponHash)) return false;
    if (!nativeExists(kNatWeapTypeOfGuid)) return false;

    // 1. Check currently equipped weapon first.
    if (nativeExists(kNatWeapCurrentGuid)) {
        alignas(16) uint8_t guid[16] = {};
        if (WEAPON::_GET_CURRENT_PED_WEAPON_GUID(me, reinterpret_cast<Any>(guid)) != FALSE && guidNonZero(guid)) {
            const uint32_t h = static_cast<uint32_t>(WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID(me, reinterpret_cast<Any>(guid)));
            if (h == weaponHash) {
                std::memcpy(outGuid, guid, 16);
                if (outAttachPoint) *outAttachPoint = 0;
                return true;
            }
        }
    }

    // 2. Scan all 18 attach points (holstered + slings + pockets).
    if (nativeExists(kNatWeapGuidAtAttach)) {
        for (int ap = 0; ap < 18; ++ap) {
            alignas(16) uint8_t guid[16] = {};
            if (lh::invoke<BOOL>(kNatWeapGuidAtAttach, me, reinterpret_cast<Any>(guid), ap, FALSE) == FALSE) {
                continue;
            }
            if (!guidNonZero(guid)) continue;
            const uint32_t h = static_cast<uint32_t>(WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID(me, reinterpret_cast<Any>(guid)));
            if (h == weaponHash) {
                std::memcpy(outGuid, guid, 16);
                if (outAttachPoint) *outAttachPoint = static_cast<uint8_t>(ap);
                return true;
            }
        }
    }
    return false;
}

std::string formatUsd(int64_t amount) {
    const bool neg = amount < 0;
    uint64_t v = static_cast<uint64_t>(neg ? -amount : amount);
    std::string raw = std::to_string(v);
    std::string out;
    int group = 0;
    for (auto it = raw.rbegin(); it != raw.rend(); ++it) {
        if (group > 0 && (group % 3) == 0) out.push_back('.');
        out.push_back(*it);
        ++group;
    }
    std::reverse(out.begin(), out.end());
    return (neg ? "-$" : "$") + out;
}

}  // namespace

// ---- Lifecycle & INI Settings ----------------------------------------------------------------------------------

void PhoneTradeController::load(const std::wstring& dir, const std::wstring& iniPath, bool german) {
    dir_ = dir;
    ini_ = iniPath;
    german_ = german;
    ledgerPath_ = dir_.empty() ? L"phonetrade_ledger.bin" : (dir_ + L"\\phonetrade_ledger.bin");

    PhoneTradeConfig cfg{};
    cfg.enabled = readIniBool(iniPath, L"enabled", true);
    cfg.nativeTiles = readIniBool(iniPath, L"native_tiles", true);
    cfg.buckMePrompt = readIniBool(iniPath, L"buckme_prompt", true);
    cfg.luzMenuTile = readIniBool(iniPath, L"luzmenu_tile", true);
    cfg.maxHandoverDistM = std::clamp(readIniFloat(iniPath, L"max_handover_dist_m", kPhoneTradeDefaultHandoverDistM),
                                      0.f, 500.f);
    cfg.escrowTimeoutSec = static_cast<uint32_t>(std::clamp<int>(
        GetPrivateProfileIntW(L"phonetrade", L"escrow_timeout_sec", static_cast<int>(kPhoneTradeDefaultTimeoutSec),
                              iniPath.c_str()),
        static_cast<int>(kPhoneTradeMinTimeoutSec), static_cast<int>(kPhoneTradeMaxTimeoutSec)));
    cfg.maxCashTx = static_cast<uint32_t>(std::clamp<int>(
        GetPrivateProfileIntW(L"phonetrade", L"max_cash_tx", static_cast<int>(kPhoneTradeDefaultMaxCash),
                              iniPath.c_str()),
        100, static_cast<int>(kPhoneTradeMaxCashCap)));
    cfg.allowZeroBankPocketFallback = readIniBool(iniPath, L"zero_bank_pocket_fallback", true);
    cfg.german = german;

    engine_.reset(static_cast<uint64_t>(GetTickCount64()) ^ 0x5150F00Dull);
    engine_.configure(cfg);
    ledgerRecovered_ = false;
    appOpen_ = false;
    activeTab_ = 0;
    pendingWeaponApplies_.clear();
    give_.cancel();
    rebuildView(nullptr);
}

void PhoneTradeController::reset() {
    appOpen_ = false;
    activeTab_ = 0;
    pendingWeaponApplies_.clear();
    give_.cancel();
    engine_.reset(static_cast<uint64_t>(GetTickCount64()) ^ 0x5150BEEFull);
    rebuildView(nullptr);
}

void PhoneTradeController::newPeer(uint64_t sessionSalt) {
    const PhoneTradeConfig cfg = engine_.config();
    engine_.reset(sessionSalt);
    engine_.configure(cfg);
    pendingWeaponApplies_.clear();
    give_.cancel();
    lastSentPhoneOpen_ = false;
    lastSentBuckMeOpen_ = false;
    nextStatusSyncAt_ = 0;
    rebuildView(nullptr);
}

void PhoneTradeController::onDisconnect(Entity me, uint32_t now, const NotifyFn& notify) {
    std::vector<PhoneTradeAction> rollbacks;
    engine_.onDisconnect(now, rollbacks);
    if (!rollbacks.empty()) {
        executeActions(rollbacks, PostFn{}, me, now, notify);
    }
    persistLedgerIfDirty();
    rebuildView(nullptr);
}

void PhoneTradeController::writeIniInt(const wchar_t* key, int val) const {
    if (ini_.empty()) return;
    wchar_t buf[32] = {};
    std::swprintf(buf, 32, L"%d", val);
    WritePrivateProfileStringW(L"phonetrade", key, buf, ini_.c_str());
}

void PhoneTradeController::writeIniFloat(const wchar_t* key, float val) const {
    if (ini_.empty()) return;
    wchar_t buf[32] = {};
    std::swprintf(buf, 32, L"%.1f", val);
    WritePrivateProfileStringW(L"phonetrade", key, buf, ini_.c_str());
}

void PhoneTradeController::setEnabled(bool on) {
    auto cfg = engine_.config();
    cfg.enabled = on;
    engine_.configure(cfg);
    if (!on) appOpen_ = false;
    writeIniInt(L"enabled", on ? 1 : 0);
}

void PhoneTradeController::setNativeTiles(bool on) {
    auto cfg = engine_.config();
    cfg.nativeTiles = on;
    engine_.configure(cfg);
    writeIniInt(L"native_tiles", on ? 1 : 0);
}

void PhoneTradeController::setBuckMePrompt(bool on) {
    auto cfg = engine_.config();
    cfg.buckMePrompt = on;
    engine_.configure(cfg);
    writeIniInt(L"buckme_prompt", on ? 1 : 0);
}

void PhoneTradeController::setLuzMenuTile(bool on) {
    auto cfg = engine_.config();
    cfg.luzMenuTile = on;
    engine_.configure(cfg);
    writeIniInt(L"luzmenu_tile", on ? 1 : 0);
}

void PhoneTradeController::setMaxHandoverDist(float distM) {
    auto cfg = engine_.config();
    cfg.maxHandoverDistM = std::clamp(distM, 0.f, 500.f);
    engine_.configure(cfg);
    writeIniFloat(L"max_handover_dist_m", cfg.maxHandoverDistM);
}

void PhoneTradeController::setEscrowTimeoutSec(uint32_t sec) {
    auto cfg = engine_.config();
    cfg.escrowTimeoutSec = std::clamp(sec, kPhoneTradeMinTimeoutSec, kPhoneTradeMaxTimeoutSec);
    engine_.configure(cfg);
    writeIniInt(L"escrow_timeout_sec", static_cast<int>(cfg.escrowTimeoutSec));
}

void PhoneTradeController::setMaxCashTx(uint32_t maxCash) {
    auto cfg = engine_.config();
    cfg.maxCashTx = std::clamp<uint32_t>(maxCash, 100u, kPhoneTradeMaxCashCap);
    engine_.configure(cfg);
    writeIniInt(L"max_cash_tx", static_cast<int>(cfg.maxCashTx));
}

void PhoneTradeController::setZeroBankFallback(bool on) {
    auto cfg = engine_.config();
    cfg.allowZeroBankPocketFallback = on;
    engine_.configure(cfg);
    writeIniInt(L"zero_bank_pocket_fallback", on ? 1 : 0);
}

// ---- UI Triggers & LuzMenu Bridge ------------------------------------------------------------------------------

void PhoneTradeController::openApp(uint8_t tab, Entity me, uint32_t now) {
    if (!engine_.config().enabled) return;
    activeTab_ = std::min<uint8_t>(tab, 2);
    appOpen_ = true;
    engine_.clearUnreadBadges();
    refreshBalances(me, now, true);
    refreshLocalInventory(me, now, true);
    refreshLuzMenuPresence(now, true);
}

void PhoneTradeController::closeApp() { appOpen_ = false; }

void PhoneTradeController::toggleApp(uint8_t tab, Entity me, uint32_t now) {
    if (appOpen_) closeApp();
    else openApp(tab, me, now);
}

void PhoneTradeController::setActiveTab(uint8_t tab) {
    activeTab_ = std::min<uint8_t>(tab, 2);
    if (activeTab_ == 1) nextInvScanAt_ = 0;  // trigger immediate refresh on tab switch
}

void PhoneTradeController::toggleLuzMenu(const NotifyFn& notify) {
    HMODULE mod = GetModuleHandleW(L"LuzMenu.asi");
    if (!mod) {
        luzMenuAvail_ = false;
        luzMenuOpen_ = false;
        if (notify) {
            notify(german_ ? "LuzMenu.asi ist nicht geladen." : "LuzMenu.asi is not loaded.", true, 2);
        }
        return;
    }
    auto fnToggle = reinterpret_cast<LuzMenuToggleFn>(GetProcAddress(mod, "luzMenuToggle"));
    if (!fnToggle) {
        if (notify) {
            notify(german_ ? "LuzMenu-Version unterstützt noch kein direktes Handy-Öffnen (F2 nutzen)."
                           : "LuzMenu build does not export luzMenuToggle yet (press F2).",
                   true, 2);
        }
        return;
    }
    appOpen_ = false;
    fnToggle();
    if (auto fnOpen = reinterpret_cast<LuzMenuIsOpenFn>(GetProcAddress(mod, "luzMenuIsOpen"))) {
        luzMenuOpen_ = fnOpen() != FALSE;
    }
}

// ---- Ledger Persistence & Crash Recovery -----------------------------------------------------------------------

void PhoneTradeController::persistLedgerIfDirty() {
    if (!engine_.ledgerDirty() || ledgerPath_.empty()) return;
    const std::vector<uint8_t> bytes = engine_.serializeActiveLedger();
    engine_.clearLedgerDirty();
    const std::wstring tmpPath = ledgerPath_ + L".tmp";
    {
        std::ofstream f(tmpPath, std::ios::binary | std::ios::trunc);
        if (!f) return;
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        f.flush();
        if (!f.good()) return;
    }
    MoveFileExW(tmpPath.c_str(), ledgerPath_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void PhoneTradeController::tryRecoverLedger(Entity me, uint32_t now, const NotifyFn& notify) {
    if (ledgerRecovered_ || !exists(me) || ledgerPath_.empty()) return;
    ledgerRecovered_ = true;

    std::ifstream f(ledgerPath_, std::ios::binary);
    if (!f) return;
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    if (bytes.empty()) return;

    const auto actions = engine_.recoverFromLedger(bytes, now);
    if (actions.empty()) return;

    logLine("LuzLink S15: recovering un-committed phone trade escrow(s) from phonetrade_ledger.bin");
    executeActions(actions, PostFn{}, me, now, notify);
    persistLedgerIfDirty();
    if (notify) {
        notify(german_ ? "Handy-Handel: Offene Übertragung nach Neustart sicher zurückgebucht."
                       : "Phone Trade: recovered un-committed transfer after restart.",
               true, 1);
    }
}

// ---- Low-Level Game Operations ---------------------------------------------------------------------------------

bool PhoneTradeController::debitLocalCash(bool buckMeBank, uint32_t amount) {
    if (amount == 0) return false;
    const uint32_t slot = buckMeBank ? kPhoneSlotBankHash : kPhoneSlotPocketHash;
    if (const auto fnAdd = hookApi().addCashSlot) {
        long long newBal = 0;
        const int rc = fnAdd(slot, -static_cast<long long>(amount), &newBal);
        if (rc == 1) {
            if (buckMeBank) {
                hasBank_ = true;
                bankCash_ = newBal;
            } else {
                hasPocket_ = true;
                pocketCash_ = newBal;
            }
            return true;
        }
        return false;
    }
    // Legacy fallback (pocket only via older setStoryCash).
    if (!buckMeBank && hasPocket_ && pocketCash_ >= static_cast<int64_t>(amount)) {
        const int64_t next = pocketCash_ - static_cast<int64_t>(amount);
        if (setStoryCash(static_cast<long long>(next)) == 1) {
            pocketCash_ = next;
            return true;
        }
    }
    return false;
}

bool PhoneTradeController::creditLocalCash(bool buckMeBank, uint32_t amount, bool& outUsedPocketFallback) {
    outUsedPocketFallback = false;
    if (amount == 0) return false;
    const uint32_t slot = buckMeBank ? kPhoneSlotBankHash : kPhoneSlotPocketHash;
    if (const auto fnAdd = hookApi().addCashSlot) {
        long long newBal = 0;
        const int rc = fnAdd(slot, static_cast<long long>(amount), &newBal);
        if (rc == 1) {
            if (buckMeBank) {
                hasBank_ = true;
                bankCash_ = newBal;
            } else {
                hasPocket_ = true;
                pocketCash_ = newBal;
            }
            return true;
        }
        // $0 fresh save fallback: if bank_checking entry doesn't exist (-1), credit pocket so zero cash is lost!
        if (buckMeBank && rc == -1 && engine_.config().allowZeroBankPocketFallback) {
            const int rcPocket = fnAdd(kPhoneSlotPocketHash, static_cast<long long>(amount), &newBal);
            if (rcPocket == 1) {
                hasPocket_ = true;
                pocketCash_ = newBal;
                outUsedPocketFallback = true;
                return true;
            }
        }
        return false;
    }
    // Legacy fallback for older LuzHook.dll builds.
    if (hasPocket_) {
        const int64_t next = pocketCash_ + static_cast<int64_t>(amount);
        if (setStoryCash(static_cast<long long>(next)) == 1) {
            pocketCash_ = next;
            if (buckMeBank) outUsedPocketFallback = true;
            return true;
        }
    }
    return false;
}

bool PhoneTradeController::debitLocalWeapon(Entity me, uint32_t weaponHash, PhoneWeaponPayload& outSnapshot) {
    outSnapshot = PhoneWeaponPayload{};
    if (!exists(me) || isUnarmedHash(weaponHash)) return false;
    if (!nativeExists(kNatWeapRemoveByGuid)) return false;

    alignas(16) uint8_t guid[16] = {};
    if (!findLocalWeaponGuid(me, weaponHash, guid, nullptr)) return false;

    outSnapshot.weaponHash = weaponHash;
    if (nativeExists(kNatWeapAmmoType)) {
        outSnapshot.ammoTypeHash = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, weaponHash);
    }
    int totalAmmo = 0;
    if (nativeExists(kNatWeapAmmoFromGuid)) {
        totalAmmo = std::max(0, WEAPON::_GET_AMMO_IN_PED_WEAPON_FROM_GUID(me, reinterpret_cast<Any>(guid)));
    }
    alignas(16) int clipBuf[4] = {};
    if (nativeExists(kNatWeapClipByUid)) {
        WEAPON::_GET_AMMO_IN_CLIP_BY_INVENTORY_UID(me, reinterpret_cast<Any>(guid), reinterpret_cast<Any>(clipBuf));
    }
    const int clip = std::clamp(clipBuf[0], 0, static_cast<int>(kPhoneTradeMaxAmmoQty));
    const int reserve = std::clamp(std::max(0, totalAmmo - clip), 0, static_cast<int>(kPhoneTradeMaxAmmoQty));
    outSnapshot.clipAmmo = static_cast<uint16_t>(clip);
    outSnapshot.reserveAmmo = static_cast<uint16_t>(reserve);

    if (nativeExists(kNatInvIdFromPed)) {
        const int invId = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me);
        readWeaponAttachments(invId, guid, outSnapshot.attachments);
    }

    // Remove the weapon instance by its exact 16-byte GUID.
    WEAPON::_REMOVE_WEAPON_FROM_PED_BY_GUID(me, reinterpret_cast<Any>(guid), kAddReasonDefault);

    // Deduct transferred reserve ammo from ammo pool to guarantee zero ammo duplication.
    if (outSnapshot.ammoTypeHash != 0 && outSnapshot.reserveAmmo > 0 &&
        nativeExists(kNatWeapAmmoByType) && nativeExists(kNatWeapSetAmmoByType)) {
        const int cur = std::max(0, WEAPON::GET_PED_AMMO_BY_TYPE(me, outSnapshot.ammoTypeHash));
        const int next = std::max(0, cur - static_cast<int>(outSnapshot.reserveAmmo));
        WEAPON::SET_PED_AMMO_BY_TYPE(me, outSnapshot.ammoTypeHash, next, kAddReasonDefault);
    }

    // Verify the exact GUID is actually gone.
    alignas(16) uint8_t verifyGuid[16] = {};
    if (findLocalWeaponGuid(me, weaponHash, verifyGuid, nullptr) && guidEqual(guid, verifyGuid)) {
        return false;
    }
    return true;
}

bool PhoneTradeController::debitLocalAmmo(Entity me, uint32_t ammoTypeHash, uint16_t count) {
    if (!exists(me) || ammoTypeHash == 0 || count == 0) return false;
    if (!nativeExists(kNatWeapAmmoByType) || !nativeExists(kNatWeapSetAmmoByType)) return false;
    const int cur = WEAPON::GET_PED_AMMO_BY_TYPE(me, ammoTypeHash);
    if (cur < static_cast<int>(count)) return false;
    WEAPON::SET_PED_AMMO_BY_TYPE(me, ammoTypeHash, cur - static_cast<int>(count), kAddReasonDefault);
    return true;
}

bool PhoneTradeController::creditLocalAmmo(Entity me, uint32_t ammoTypeHash, uint16_t count) {
    if (!exists(me) || ammoTypeHash == 0 || count == 0) return false;
    if (!nativeExists(kNatWeapAmmoByType) || !nativeExists(kNatWeapSetAmmoByType)) return false;
    const int cur = std::max(0, WEAPON::GET_PED_AMMO_BY_TYPE(me, ammoTypeHash));
    const int next = std::min<int>(cur + static_cast<int>(count), 9999);
    WEAPON::SET_PED_AMMO_BY_TYPE(me, ammoTypeHash, next, kAddReasonDefault);
    return true;
}

// ---- Trade Actions (Sender & Receiver) -------------------------------------------------------------------------

void PhoneTradeController::postEvents(const PostFn& post, const std::vector<PhoneTradeEvent>& events) {
    if (!post) return;
    for (const auto& ev : events) {
        auto bytes = encodeEvent(ev);
        if (!bytes.empty()) post(std::move(bytes));
    }
}

void PhoneTradeController::setStatus(const std::string& text, bool err, uint32_t now) {
    lastStatusText_ = text;
    lastStatusErr_ = err;
    lastStatusAt_ = now;
}

void PhoneTradeController::sendCash(const PostFn& post, bool connected, Entity me, bool buckMeBank, uint32_t amount,
                                    const std::string& note, float partnerDistM, bool sameVehicle, uint32_t now,
                                    const NotifyFn& notify) {
    if (!connected) {
        setStatus(german_ ? "Kein Partner verbunden." : "No partner connected.", true, now);
        return;
    }
    refreshBalances(me, now, true);
    const int64_t avail = buckMeBank ? (hasBank_ ? bankCash_ : -1) : (hasPocket_ ? pocketCash_ : -1);
    if (avail < static_cast<int64_t>(amount)) {
        const std::string msg = german_
            ? (buckMeBank ? "Nicht genug Guthaben auf dem BuckMe-Konto." : "Nicht genug Bargeld dabei.")
            : (buckMeBank ? "Insufficient BuckMe checking balance." : "Insufficient pocket cash.");
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 2);
        return;
    }

    PhoneTradeRequest req{};
    req.kind = buckMeBank ? PhoneTradeKind::BuckMeBank : PhoneTradeKind::PocketCash;
    req.cashAmount = amount;
    req.note = note;

    PhoneTradeReason reason = PhoneTradeReason::None;
    const uint64_t txId = engine_.beginOutgoing(now, req, partnerDistM, sameVehicle, &reason);
    if (txId == 0) {
        const std::string msg = phoneTradeReasonText(reason, german_);
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 2);
        return;
    }

    if (!debitLocalCash(buckMeBank, amount)) {
        engine_.abortOutgoingDebit(txId);
        const std::string msg = german_ ? "Abbuchung fehlgeschlagen (Konto noch im Suchlauf?)."
                                        : "Cash debit failed (slot still resolving?).";
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 3);
        return;
    }

    PhoneTradeEvent offer{};
    if (engine_.markOutgoingDebited(txId, now, sameVehicle, offer)) {
        persistLedgerIfDirty();
        postEvents(post, {offer});
        const std::string msg = (buckMeBank
            ? (german_ ? "BuckMe-Überweisung gesendet: " : "BuckMe transfer sent: ")
            : (german_ ? "Bargeld übergeben: " : "Pocket cash sent: ")) + formatUsd(amount);
        setStatus(msg, false, now);
        if (notify) notify(msg, true, 1);
    }
}

void PhoneTradeController::sendWeapon(const PostFn& post, bool connected, Entity me, uint32_t weaponHash,
                                      float partnerDistM, bool sameVehicle, uint32_t now, const NotifyFn& notify) {
    if (!connected) {
        setStatus(german_ ? "Kein Partner verbunden." : "No partner connected.", true, now);
        return;
    }

    // Pre-check distance & rate limit before removing the weapon from ped!
    PhoneTradeRequest preReq{};
    preReq.kind = PhoneTradeKind::Weapon;
    preReq.weapon.weaponHash = weaponHash;
    PhoneTradeReason reason = PhoneTradeReason::None;
    const uint64_t txId = engine_.beginOutgoing(now, preReq, partnerDistM, sameVehicle, &reason);
    if (txId == 0) {
        const std::string msg = phoneTradeReasonText(reason, german_);
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 2);
        return;
    }

    // Abort dry-run placeholder, capture & debit exact weapon snapshot, then commit escrow with full snapshot.
    engine_.abortOutgoingDebit(txId);

    PhoneWeaponPayload snap{};
    if (!debitLocalWeapon(me, weaponHash, snap)) {
        const std::string msg = german_ ? "Waffe konnte nicht aus dem Inventar entnommen werden."
                                        : "Could not remove weapon from inventory.";
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 3);
        return;
    }

    PhoneTradeRequest realReq{};
    realReq.kind = PhoneTradeKind::Weapon;
    realReq.weapon = snap;
    const uint64_t realTx = engine_.beginOutgoing(now, realReq, partnerDistM, sameVehicle, &reason);
    if (realTx == 0) {
        // Immediate rollback via pending apply queue!
        pendingWeaponApplies_.push_back({0, false, snap, now, 0});
        const std::string msg = phoneTradeReasonText(reason, german_);
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 2);
        return;
    }

    PhoneTradeEvent offer{};
    if (engine_.markOutgoingDebited(realTx, now, sameVehicle, offer)) {
        persistLedgerIfDirty();
        postEvents(post, {offer});
        refreshLocalInventory(me, now, true);
        const std::string wName = phoneWeaponDisplayName(snap.weaponHash, german_);
        const std::string msg = (german_ ? "Waffen-Angebot gesendet: " : "Weapon offer sent: ") + wName +
                                " (+" + std::to_string(snap.attachments.size()) +
                                (german_ ? " Aufsätze)" : " mods)");
        setStatus(msg, false, now);
        if (notify) notify(msg, true, 0);
    }
}

void PhoneTradeController::sendAmmo(const PostFn& post, bool connected, Entity me, uint32_t ammoTypeHash,
                                    uint16_t count, float partnerDistM, bool sameVehicle, uint32_t now,
                                    const NotifyFn& notify) {
    if (!connected) {
        setStatus(german_ ? "Kein Partner verbunden." : "No partner connected.", true, now);
        return;
    }
    PhoneTradeRequest req{};
    req.kind = PhoneTradeKind::Ammo;
    req.ammoTypeHash = ammoTypeHash;
    req.ammoCount = count;
    PhoneTradeReason reason = PhoneTradeReason::None;
    const uint64_t txId = engine_.beginOutgoing(now, req, partnerDistM, sameVehicle, &reason);
    if (txId == 0) {
        const std::string msg = phoneTradeReasonText(reason, german_);
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 2);
        return;
    }
    if (!debitLocalAmmo(me, ammoTypeHash, count)) {
        engine_.abortOutgoingDebit(txId);
        const std::string msg = german_ ? "Nicht genug Munition dieses Typs." : "Not enough ammo of this type.";
        setStatus(msg, true, now);
        if (notify) notify(msg, true, 2);
        return;
    }
    PhoneTradeEvent offer{};
    if (engine_.markOutgoingDebited(txId, now, sameVehicle, offer)) {
        persistLedgerIfDirty();
        postEvents(post, {offer});
        refreshLocalInventory(me, now, true);
        const std::string msg = (german_ ? "Munitions-Angebot gesendet: " : "Ammo offer sent: ") +
                                std::to_string(count) + "x " + phoneAmmoDisplayName(ammoTypeHash, german_);
        setStatus(msg, false, now);
        if (notify) notify(msg, true, 0);
    }
}

void PhoneTradeController::acceptOffer(const PostFn& post, Entity me, uint64_t txId, uint32_t now,
                                       const NotifyFn& notify) {
    PhoneTradeAction action{};
    PhoneTradeReason reason = PhoneTradeReason::None;
    if (!engine_.beginAcceptIncoming(txId, now, action, &reason)) {
        setStatus(phoneTradeReasonText(reason, german_), true, now);
        return;
    }
    executeActions({action}, post, me, now, notify);
}

void PhoneTradeController::declineOffer(const PostFn& post, uint64_t txId, uint32_t now, const NotifyFn& notify) {
    PhoneTradeEvent decline{};
    if (engine_.declineIncoming(txId, now, decline)) {
        postEvents(post, {decline});
        const std::string msg = german_ ? "Angebot abgelehnt — Sender erhält Item zurück."
                                        : "Offer declined — returned to sender.";
        setStatus(msg, false, now);
        if (notify) notify(msg, false, 0);
    }
}

void PhoneTradeController::cancelOutgoing(const PostFn& post, Entity me, uint64_t txId, uint32_t now,
                                          const NotifyFn& notify) {
    PhoneTradeEvent cancelEv{};
    PhoneTradeAction rollback{};
    if (engine_.cancelOutgoing(txId, now, cancelEv, rollback)) {
        postEvents(post, {cancelEv});
        executeActions({rollback}, post, me, now, notify);
        persistLedgerIfDirty();
    }
}

void PhoneTradeController::onEvent(const std::vector<uint8_t>& message, const PostFn& post, Entity me,
                                   float partnerDistM, bool sameVehicle, uint32_t now, const NotifyFn& notify) {
    PhoneTradeEvent ev{};
    if (!decodeEvent(message, ev)) {
        engine_.noteBadPacket();
        return;
    }
    std::vector<PhoneTradeEvent> replies;
    std::vector<PhoneTradeAction> actions;
    engine_.onRemoteEvent(now, ev, partnerDistM, sameVehicle, replies, actions);
    if (!replies.empty()) postEvents(post, replies);
    if (!actions.empty()) executeActions(actions, post, me, now, notify);
    persistLedgerIfDirty();

    // User-facing feedback for incoming Offer (Weapon/Ammo) or Accept/Decline/Cancel confirmations.
    if (ev.op == PhoneTradeOp::Offer && (ev.kind == PhoneTradeKind::Weapon || ev.kind == PhoneTradeKind::Ammo)) {
        if (notify) {
            const std::string label = ev.kind == PhoneTradeKind::Weapon
                ? phoneWeaponDisplayName(ev.weapon.weaponHash, german_)
                : (std::to_string(ev.ammoCount) + "x " + phoneAmmoDisplayName(ev.ammoTypeHash, german_));
            notify((german_ ? "Handy-Angebot vom Partner: " : "Partner trade offer: ") + label +
                       (german_ ? " (im Handy annehmen)" : " (accept in phone)"),
                   true, 0);
        }
    } else if (ev.op == PhoneTradeOp::Accept && notify) {
        if (ev.kind == PhoneTradeKind::BuckMeBank || ev.kind == PhoneTradeKind::PocketCash) {
            const bool fb = (ev.flags & kPhoneFlagPocketFallback) != 0;
            notify(fb ? (german_ ? "Überweisung abgeschlossen (Partner-Bargeld-Fallback)."
                                 : "Transfer completed (partner pocket fallback).")
                      : (german_ ? "Überweisung vom Partner bestätigt." : "Transfer confirmed by partner."),
                   false, 1);
        } else {
            notify(german_ ? "Übergabe vom Partner angenommen!" : "Partner accepted your trade offer!", true, 1);
        }
    } else if (ev.op == PhoneTradeOp::Decline && notify) {
        notify(std::string(german_ ? "Übergabe abgelehnt — zurückgebucht (" : "Offer declined — refunded (") +
                   phoneTradeReasonText(ev.reason, german_) + ")",
               true, 2);
    }
}

void PhoneTradeController::executeActions(const std::vector<PhoneTradeAction>& actions, const PostFn& post, Entity me,
                                          uint32_t now, const NotifyFn& notify) {
    for (const auto& a : actions) {
        switch (a.type) {
        case PhoneTradeAction::Type::ApplyIncomingCash: {
            const bool isBank = (a.kind == PhoneTradeKind::BuckMeBank);
            bool usedFallback = false;
            const bool ok = creditLocalCash(isBank, a.cashAmount, usedFallback);
            PhoneTradeEvent reply{};
            if (engine_.completeIncomingApply(a.txId, now, ok, usedFallback,
                                              ok ? PhoneTradeReason::None : PhoneTradeReason::ApplyFailed, reply)) {
                postEvents(post, {reply});
            }
            if (ok && notify) {
                std::string msg;
                if (usedFallback) {
                    msg = (german_ ? "BuckMe-Gutschrift (" : "BuckMe credit (") + formatUsd(a.cashAmount) +
                          (german_ ? ") ins Bargeld umgeleitet ($0-Konto)" : ") routed to pocket ($0 bank)");
                } else if (isBank) {
                    msg = (german_ ? "BuckMe erhalten: +" : "BuckMe received: +") + formatUsd(a.cashAmount);
                } else {
                    msg = (german_ ? "Bargeld erhalten: +" : "Cash received: +") + formatUsd(a.cashAmount);
                }
                if (!a.note.empty()) msg += " — " + a.note;
                setStatus(msg, false, now);
                notify(msg, true, 1);
            } else if (!ok && notify) {
                const std::string msg = german_ ? "Geld-Gutschrift fehlgeschlagen — an Sender zurückgebucht."
                                                : "Cash credit failed — refunded to sender.";
                setStatus(msg, true, now);
                notify(msg, true, 3);
            }
            break;
        }
        case PhoneTradeAction::Type::ApplyIncomingAmmo: {
            const bool ok = creditLocalAmmo(me, a.ammoTypeHash, a.ammoCount);
            PhoneTradeEvent reply{};
            if (engine_.completeIncomingApply(a.txId, now, ok, false,
                                              ok ? PhoneTradeReason::None : PhoneTradeReason::ApplyFailed, reply)) {
                postEvents(post, {reply});
            }
            if (ok) {
                refreshLocalInventory(me, now, true);
                const std::string msg = (german_ ? "Munition erhalten: +" : "Ammo received: +") +
                                        std::to_string(a.ammoCount) + "x " +
                                        phoneAmmoDisplayName(a.ammoTypeHash, german_);
                setStatus(msg, false, now);
                if (notify) notify(msg, true, 1);
            }
            break;
        }
        case PhoneTradeAction::Type::ApplyIncomingWeapon: {
            // Queue non-blocking multi-frame apply (NEVER call giveWeapon under netLock_!).
            pendingWeaponApplies_.push_back({a.txId, true, a.weapon, now, 0});
            break;
        }
        case PhoneTradeAction::Type::RollbackOutgoingCash: {
            bool fb = false;
            const bool isBank = (a.kind == PhoneTradeKind::BuckMeBank);
            creditLocalCash(isBank, a.cashAmount, fb);
            if (notify) {
                notify((german_ ? "Rückbuchung: +" : "Refunded: +") + formatUsd(a.cashAmount) + " (" +
                           phoneTradeReasonText(a.reason, german_) + ")",
                       true, 2);
            }
            break;
        }
        case PhoneTradeAction::Type::RollbackOutgoingAmmo: {
            creditLocalAmmo(me, a.ammoTypeHash, a.ammoCount);
            refreshLocalInventory(me, now, true);
            break;
        }
        case PhoneTradeAction::Type::RollbackOutgoingWeapon: {
            pendingWeaponApplies_.push_back({a.txId, false, a.weapon, now, 0});
            break;
        }
        default: break;
        }
    }
}

void PhoneTradeController::processPendingWeaponApplies(const PostFn& post, Entity me, uint32_t now,
                                                       const NotifyFn& notify) {
    if (pendingWeaponApplies_.empty() || !exists(me)) return;
    auto& job = pendingWeaponApplies_.front();
    if (job.stage == 0) {
        // Stage 0: the give, over a few ticks (script fiber, outside netLock_).
        const SpawnStep step = give_.step(me, job.weapon.weaponHash);
        if (step == SpawnStep::Pending) return;
        const BOOL given = step == SpawnStep::Ready;
        const BOOL hasNow = nativeExists(0x770BD74372134FD0ull)
            ? WEAPON::HAS_PED_GOT_WEAPON(me, job.weapon.weaponHash, 0, FALSE)
            : given;
        if (!given && !hasNow) {
            const uint64_t txId = job.txId;
            const bool isIncoming = job.isIncoming;
            pendingWeaponApplies_.pop_front();
            if (isIncoming && txId != 0) {
                PhoneTradeEvent reply{};
                if (engine_.completeIncomingApply(txId, now, false, false, PhoneTradeReason::ApplyFailed, reply)) {
                    postEvents(post, {reply});
                }
                const std::string msg = german_ ? "Waffen-Übergabe fehlgeschlagen — an Sender zurückgebucht."
                                                : "Weapon grant failed — refunded to sender.";
                setStatus(msg, true, now);
                if (notify) notify(msg, true, 3);
            }
            return;
        }
        job.stage = 1;
        return;  // Let 1 script frame elapse before equipping attachments & clip ammo!
    }

    // Stage 1: equip weapon, apply every attachment hash, restore reserve & clip ammo!
    if (nativeExists(0xAB6883F352096D4Dull)) {
        WEAPON::SET_CURRENT_PED_WEAPON(me, job.weapon.weaponHash, TRUE, 0, FALSE, FALSE, 0);
    }
    if (!job.weapon.attachments.empty() && nativeExists(kNatWeapCurObj) && nativeExists(kNatWeapAddObjComp)) {
        const Entity weapObj = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(me, 0);
        if (exists(weapObj)) {
            for (uint32_t comp : job.weapon.attachments) {
                WEAPON::_ADD_WEAPON_OBJECT_COMPONENTS(weapObj, comp);
            }
        }
    }
    uint32_t ammoType = job.weapon.ammoTypeHash;
    if (ammoType == 0 && nativeExists(kNatWeapAmmoType)) {
        ammoType = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, job.weapon.weaponHash);
    }
    if (ammoType != 0 && (job.weapon.reserveAmmo > 0 || job.weapon.clipAmmo > 0)) {
        const uint16_t totalAdd = static_cast<uint16_t>(
            std::min<uint32_t>(static_cast<uint32_t>(job.weapon.reserveAmmo) + job.weapon.clipAmmo,
                               kPhoneTradeMaxAmmoQty));
        creditLocalAmmo(me, ammoType, totalAdd);
    }
    if (job.weapon.clipAmmo > 0 && nativeExists(kNatWeapSetClip)) {
        alignas(16) uint8_t guid[16] = {};
        if (findLocalWeaponGuid(me, job.weapon.weaponHash, guid, nullptr)) {
            lh::invoke<BOOL>(kNatWeapSetClip, me, reinterpret_cast<Any>(guid), static_cast<int>(job.weapon.clipAmmo));
        }
    }

    const uint64_t txId = job.txId;
    const bool isIncoming = job.isIncoming;
    const uint32_t wHash = job.weapon.weaponHash;
    const size_t modCount = job.weapon.attachments.size();
    pendingWeaponApplies_.pop_front();

    if (isIncoming && txId != 0) {
        PhoneTradeEvent reply{};
        if (engine_.completeIncomingApply(txId, now, true, false, PhoneTradeReason::None, reply)) {
            postEvents(post, {reply});
        }
        const std::string msg = (german_ ? "Waffe erhalten: " : "Weapon received: ") +
                                phoneWeaponDisplayName(wHash, german_) + " (+" + std::to_string(modCount) +
                                (german_ ? " Aufsätze)" : " mods)");
        setStatus(msg, false, now);
        if (notify) notify(msg, true, 1);
    } else if (notify) {
        const std::string msg = (german_ ? "Waffe wiederhergestellt: " : "Weapon restored: ") +
                                phoneWeaponDisplayName(wHash, german_);
        setStatus(msg, false, now);
        notify(msg, false, 0);
    }
    refreshLocalInventory(me, now, true);
}

// ---- Polling & Per-Frame Script Fiber Tick (< 0.05 ms steady-state!) -------------------------------------------

void PhoneTradeController::pollPhoneState(Entity me, uint32_t now) {
    if (!exists(me)) {
        phoneActive_ = false;
        phoneState_ = 0;
        homeScreenActive_ = false;
        buckMeActive_ = false;
        hasScreenRect_ = false;
        hasWorldQuad_ = false;
        phoneQuadFromProp_ = false;
        return;
    }

    const bool due = !nextPhonePollAt_ || luzlink::timeDiff(now, nextPhonePollAt_) >= 0;
    if (due) {
        nextPhonePollAt_ = now + 50;

        bool taskActive = false;
        bool mobActive = false;
        int32_t state = 0;
        if (nativeExists(kNatPhoneTask)) taskActive = PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE) != FALSE;
        if (nativeExists(kNatPhoneActive)) mobActive = MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE(me) != FALSE;
        if (nativeExists(kNatPhoneState)) state = MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED(me);

        const bool uiHome = checkUiBindingRoot(kUiHomeScreenAppHash);
        const bool uiBuckMe = checkUiBindingRoot(kUiPaymentAppHash);
        const bool uiPhoneBase = checkUiBindingRoot(kUiCellphoneBaseHash);

        if (nativeExists(kNatGetClockHours) && nativeExists(kNatGetClockMinutes)) {
            const int hh = CLOCK::GET_CLOCK_HOURS();
            const int mm = CLOCK::GET_CLOCK_MINUTES();
            if (hh >= 0 && hh <= 23) clockHour_ = static_cast<uint8_t>(hh);
            if (mm >= 0 && mm <= 59) clockMinute_ = static_cast<uint8_t>(mm);
        }

        const bool nativePhoneRunning = taskActive || mobActive || (state > 0);
        const bool prevActive = phoneActive_;
        const bool prevHome = homeScreenActive_;
        const bool prevBuckMe = buckMeActive_;
        phoneState_ = state;
        phoneActive_ = nativePhoneRunning;
        homeScreenActive_ = nativePhoneRunning && uiHome && !uiBuckMe;
        buckMeActive_ = nativePhoneRunning && uiBuckMe;
        if (phoneActive_ && !prevActive) nextBalanceAt_ = 0;
        if (phoneActive_ != prevActive || homeScreenActive_ != prevHome || buckMeActive_ != prevBuckMe) {
            char buf[224];
            std::snprintf(buf, sizeof(buf),
                          "LuzLink S15: phone active=%d (task=%d mob=%d state=%d home=%d buckMe=%d base=%d) "
                          "bank=%lld(%d) pocket=%lld(%d) lm=%d rect=(%.3f,%.3f)-(%.3f,%.3f) prop=%d",
                          phoneActive_ ? 1 : 0, taskActive ? 1 : 0, mobActive ? 1 : 0, state,
                          homeScreenActive_ ? 1 : 0, buckMeActive_ ? 1 : 0, uiPhoneBase ? 1 : 0,
                          static_cast<long long>(bankCash_), hasBank_ ? 1 : 0,
                          static_cast<long long>(pocketCash_), hasPocket_ ? 1 : 0, luzMenuAvail_ ? 1 : 0,
                          phoneX0_, phoneY0_, phoneX1_, phoneY1_, phoneQuadFromProp_ ? 1 : 0);
            logLine(buf);
        }
    }

    if (phoneActive_ || appOpen_) {
        updatePhoneProjection3D(me, now);
        pollNativeUiBridge(me, now);
    } else {
        hasScreenRect_ = false;
        hasWorldQuad_ = false;
        phoneQuadFromProp_ = false;
        nativeVmTiles_ = false;
        buckMePartnerInjected_ = false;
        focusedTileIdx_ = -1;
    }
}

void PhoneTradeController::updatePhoneProjection3D(Entity me, uint32_t /*now*/) {
    auto projectWorldPt = [](Vec3 worldPos, float& outX, float& outY) -> bool {
        if (luzlink::projectLiveWorldPoint(worldPos, outX, outY, 0.25f)) return true;
        if (nativeExists(kNatGetScreenCoordFromWorld)) {
            alignas(16) float sxBuf[4] = {-1.f};
            alignas(16) float syBuf[4] = {-1.f};
            if (GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(toGame(worldPos), reinterpret_cast<Any>(sxBuf),
                                                            reinterpret_cast<Any>(syBuf)) != FALSE &&
                std::isfinite(sxBuf[0]) && std::isfinite(syBuf[0])) {
                outX = sxBuf[0];
                outY = syBuf[0];
                return true;
            }
        }
        return false;
    };

    const bool hadValidRect = hasScreenRect_;
    bool updatedFromProp = false;

    const Entity phoneEnt =
        nativeExists(kNatGetPedRightHandEntity) ? ENTITY::_GET_PED_RIGHT_HAND_ENTITY(me) : Entity{};
    if (exists(phoneEnt) && nativeExists(kNatGetOffsetInWorldCoords)) {
        const uint64_t mdl = modelOf(phoneEnt);
        if (!hasCachedPhoneDims_ || mdl != cachedPhoneModel_) {
            cachedPhoneModel_ = mdl;
            cachedPhoneMin_ = Vec3{-0.043f, -0.008f, -0.088f};
            cachedPhoneMax_ = Vec3{0.043f, 0.008f, 0.088f};
            if (mdl != 0 && nativeExists(kNatGetModelDimensions)) {
                alignas(16) Vector3 dmin{}, dmax{};
                MISC::GET_MODEL_DIMENSIONS(static_cast<Hash>(mdl), reinterpret_cast<Any>(&dmin),
                                           reinterpret_cast<Any>(&dmax));
                const float ex = dmax.x - dmin.x, ey = dmax.y - dmin.y, ez = dmax.z - dmin.z;
                const float mx = std::max({ex, ey, ez});
                const float mn = std::min({ex, ey, ez});
                if (std::isfinite(ex) && std::isfinite(ey) && std::isfinite(ez) &&
                    mx >= 0.07f && mx <= 0.45f && mn >= 0.003f && mn <= 0.10f) {
                    cachedPhoneMin_ = fromGame(dmin);
                    cachedPhoneMax_ = fromGame(dmax);
                }
            }
            hasCachedPhoneDims_ = true;
        }

        const Vec3 ext = cachedPhoneMax_ - cachedPhoneMin_;
        const Vec3 center = (cachedPhoneMin_ + cachedPhoneMax_) * 0.5f;
        const float eArr[3] = {std::fabs(ext.x), std::fabs(ext.y), std::fabs(ext.z)};
        int order[3] = {0, 1, 2};
        std::sort(order, order + 3, [&](int a, int b) { return eArr[a] < eArr[b]; });
        const int iThick = order[0];
        const int iWidth = order[1];
        const int iHeight = order[2];

        auto axisVec = [](int axis, float mag) -> Vec3 {
            return Vec3{axis == 0 ? mag : 0.f, axis == 1 ? mag : 0.f, axis == 2 ? mag : 0.f};
        };

        const Vec3 wC = fromGame(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(phoneEnt, toGame(center)));
        Vec3 wW = fromGame(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(
                      phoneEnt, toGame(center + axisVec(iWidth, 0.5f * eArr[iWidth])))) -
                  wC;
        Vec3 wH = fromGame(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(
                      phoneEnt, toGame(center + axisVec(iHeight, 0.5f * eArr[iHeight])))) -
                  wC;
        const Vec3 wT = fromGame(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(
                            phoneEnt, toGame(center + axisVec(iThick, 0.5f * eArr[iThick])))) -
                        wC;

        float signT = 1.f;
        if (nativeExists(kNatGetFinalCamCoord)) {
            const Vec3 camPos = fromGame(CAM::GET_FINAL_RENDERED_CAM_COORD());
            const Vec3 toCam = camPos - wC;
            if ((toCam.x * wT.x + toCam.y * wT.y + toCam.z * wT.z) < 0.f) signT = -1.f;
        }
        const Vec3 faceC = wC + wT * signT;

        float sxPlusW = 0.f, syPlusW = 0.f, sxMinusW = 0.f, syMinusW = 0.f;
        float sxPlusH = 0.f, syPlusH = 0.f, sxMinusH = 0.f, syMinusH = 0.f;
        if (projectWorldPt(faceC + wW, sxPlusW, syPlusW) && projectWorldPt(faceC - wW, sxMinusW, syMinusW) &&
            projectWorldPt(faceC + wH, sxPlusH, syPlusH) && projectWorldPt(faceC - wH, sxMinusH, syMinusH)) {
            if (syPlusH > syMinusH) wH = wH * -1.f;  // Ensure +wH always points UP on screen
            if (sxPlusW < sxMinusW) wW = wW * -1.f;  // Ensure +wW always points RIGHT on screen

            // Glass screen sits inside the outer red bumper + speaker notch + chin bezel (~8% X, ~7.5% Y).
            const Vec3 sW = wW * 0.915f;
            const Vec3 sH = wH * 0.925f;
            const Vec3 corners[4] = {
                faceC - sW + sH,  // TL
                faceC + sW + sH,  // TR
                faceC + sW - sH,  // BR
                faceC - sW - sH,  // BL
            };

            float xs[4]{}, ys[4]{};
            bool allOk = true;
            for (int i = 0; i < 4; ++i) {
                if (!projectWorldPt(corners[i], xs[i], ys[i])) {
                    allOk = false;
                    break;
                }
            }
            if (allOk) {
                const float nx0 = std::clamp(std::min({xs[0], xs[1], xs[2], xs[3]}), 0.02f, 0.92f);
                const float ny0 = std::clamp(std::min({ys[0], ys[1], ys[2], ys[3]}), 0.02f, 0.86f);
                const float nx1 = std::clamp(std::max({xs[0], xs[1], xs[2], xs[3]}), 0.08f, 0.98f);
                const float ny1 = std::clamp(std::max({ys[0], ys[1], ys[2], ys[3]}), 0.14f, 0.98f);
                const float pw = nx1 - nx0;
                const float ph = ny1 - ny0;
                if (pw >= 0.10f && pw <= 0.65f && ph >= 0.22f && ph <= 0.95f) {
                    for (int i = 0; i < 4; ++i) worldCorners_[i] = corners[i];
                    const bool smooth = hadValidRect && phoneQuadFromProp_ &&
                                        std::fabs(nx0 - phoneX0_) < 0.05f && std::fabs(ny0 - phoneY0_) < 0.05f;
                    const float a = smooth ? 0.55f : 1.0f;
                    phoneX0_ = phoneX0_ + (nx0 - phoneX0_) * a;
                    phoneY0_ = phoneY0_ + (ny0 - phoneY0_) * a;
                    phoneX1_ = phoneX1_ + (nx1 - phoneX1_) * a;
                    phoneY1_ = phoneY1_ + (ny1 - phoneY1_) * a;
                    hasWorldQuad_ = true;
                    phoneQuadFromProp_ = true;
                    hasScreenRect_ = true;
                    updatedFromProp = true;

                    if (!(loggedGeomMask_ & 1u)) {
                        loggedGeomMask_ |= 1u;
                        char buf[224];
                        std::snprintf(buf, sizeof(buf),
                                      "LuzLink S15: 3D prop anchor mdl=0x%llX dims=(%.3f,%.3f,%.3f) rect=(%.3f,%.3f)-(%.3f,%.3f)",
                                      static_cast<unsigned long long>(mdl), ext.x, ext.y, ext.z, phoneX0_, phoneY0_,
                                      phoneX1_, phoneY1_);
                        logLine(buf);
                    }
                }
            }
        }
    }

    if (updatedFromProp) return;

    // If the physical handheld phone prop IS present in 3rd-person (small in world/screen space) and our app
    // is not open, suppress overlay completely — never fall back to floating beside the hand bone on a bed/bench.
    if (exists(phoneEnt) && !appOpen_) {
        hasScreenRect_ = false;
        hasWorldQuad_ = false;
        phoneQuadFromProp_ = false;
        return;
    }

    // Layer 2: Ped right-hand bone anchor only when no physical prop handle is returned while closeup UI is active.
    hasWorldQuad_ = false;
    phoneQuadFromProp_ = false;
    if (nativeExists(kNatGetPedBoneCoords)) {
        const Vec3 handPos = fromGame(PED::GET_PED_BONE_COORDS(me, static_cast<int>(kBonePhRHandHash), Vector3{}));
        float hx = 0.f, hy = 0.f;
        if (length(handPos) > 0.1f && projectWorldPt(handPos, hx, hy) && hx >= 0.35f && hx <= 0.94f &&
            hy >= 0.25f && hy <= 0.95f) {
            const float ph = 0.76f;
            const float pw = 0.245f;
            const float x1 = std::clamp(hx - 0.025f, pw + 0.04f, 0.76f);
            const float x0 = x1 - pw;
            const float y0 = std::clamp(hy - ph * 0.58f, 0.10f, 0.94f - ph);
            const float y1 = y0 + ph;
            phoneX0_ = x0;
            phoneY0_ = y0;
            phoneX1_ = x1;
            phoneY1_ = y1;
            hasScreenRect_ = true;
            if (!(loggedGeomMask_ & 2u)) {
                loggedGeomMask_ |= 2u;
                char buf[160];
                std::snprintf(buf, sizeof(buf), "LuzLink S15: R_Hand bone anchor (%.3f,%.3f) -> rect=(%.3f,%.3f)-(%.3f,%.3f)",
                              hx, hy, phoneX0_, phoneY0_, phoneX1_, phoneY1_);
                logLine(buf);
            }
            return;
        }
    }

    // Layer 3: Non-overlapping center-left fallback (never overlaps bottom-right SELECT/EXIT prompts).
    hasScreenRect_ = phoneActive_ || appOpen_;
    if (!hadValidRect) {
        phoneX0_ = 0.36f;
        phoneY0_ = 0.14f;
        phoneX1_ = 0.605f;
        phoneY1_ = 0.91f;
    }
}

void PhoneTradeController::pollNativeUiBridge(Entity /*me*/, uint32_t /*now*/) {
    const auto fn = hookApi().pollPhoneUi;
    if (!fn) {
        nativeVmTiles_ = false;
        buckMePartnerInjected_ = false;
        focusedTileIdx_ = -1;
        return;
    }
    int focused = -1, appCnt = -1, payeeCnt = -1;
    const int wantTiles = (engine_.config().nativeTiles && homeScreenActive_) ? 1 : 0;
    const int wantPayee = (engine_.config().buckMePrompt && buckMeActive_) ? 1 : 0;
    const int mask = fn(wantTiles, wantPayee, nullptr, &focused, &appCnt, &payeeCnt);
    focusedTileIdx_ = focused;
    nativeVmTiles_ = (mask & 4) != 0;
    buckMePartnerInjected_ = (mask & 8) != 0;

    static int s_lastMask = -1, s_lastFoc = -2, s_lastApp = -2, s_lastPay = -2;
    if (mask != s_lastMask || focused != s_lastFoc || appCnt != s_lastApp || payeeCnt != s_lastPay) {
        s_lastMask = mask;
        s_lastFoc = focused;
        s_lastApp = appCnt;
        s_lastPay = payeeCnt;
        char buf[160];
        std::snprintf(buf, sizeof(buf), "LuzLink S15: nativeUi mask=%d focused=%d apps=%d payees=%d", mask, focused,
                      appCnt, payeeCnt);
        logLine(buf);
    }
}

void PhoneTradeController::refreshBalances(Entity me, uint32_t now, bool force) {
    if (!exists(me)) return;
    const uint32_t interval = (appOpen_ || phoneActive_) ? 500u : 2500u;
    if (!force && nextBalanceAt_ && luzlink::timeDiff(now, nextBalanceAt_) < 0) return;
    nextBalanceAt_ = now + interval;

    if (const auto fnSplit = hookApi().getCashSplit) {
        long long p = 0, b = 0;
        const int mask = fnSplit(&p, &b);
        hasPocket_ = (mask & 1) != 0;
        hasBank_ = (mask & 2) != 0;
        pocketCash_ = hasPocket_ ? p : 0;
        bankCash_ = hasBank_ ? b : 0;
        return;
    }
    int64_t p = 0, b = 0;
    hasPocket_ = readCashSlotNative(me, kPhoneSlotPocketHash, p);
    hasBank_ = readCashSlotNative(me, kPhoneSlotBankHash, b);
    pocketCash_ = hasPocket_ ? p : 0;
    bankCash_ = hasBank_ ? b : 0;
}

void PhoneTradeController::refreshLocalInventory(Entity me, uint32_t now, bool force) {
    if (!exists(me)) return;
    if (!force) {
        if (!appOpen_) return;  // Zero scan overhead while smartphone app is closed!
        if (nextInvScanAt_ && luzlink::timeDiff(now, nextInvScanAt_) < 0) return;
    }
    nextInvScanAt_ = now + 700;

    localWeapons_.clear();
    localAmmo_.clear();
    if (!nativeExists(kNatWeapTypeOfGuid)) return;

    const int invId = nativeExists(kNatInvIdFromPed) ? INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me) : -1;
    const uint32_t dynUnarmed = static_cast<uint32_t>(WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me));
    alignas(16) uint8_t curGuid[16] = {};
    const bool haveCur = nativeExists(kNatWeapCurrentGuid) &&
                         WEAPON::_GET_CURRENT_PED_WEAPON_GUID(me, reinterpret_cast<Any>(curGuid)) != FALSE &&
                         guidNonZero(curGuid);

    std::vector<std::array<uint8_t, 16>> seenGuids;
    std::vector<uint32_t> seenAmmoTypes;

    auto addWeaponByGuid = [&](const uint8_t guid[16], uint8_t attachPt, bool isEq) {
        if (!guidNonZero(guid)) return;
        for (const auto& sg : seenGuids) {
            if (std::memcmp(sg.data(), guid, 16) == 0) return;
        }
        alignas(16) uint8_t gCopy[16] = {};
        std::memcpy(gCopy, guid, 16);
        const uint32_t wHash = static_cast<uint32_t>(
            WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID(me, reinterpret_cast<Any>(gCopy)));
        if (isUnarmedHash(wHash, dynUnarmed)) return;

        std::array<uint8_t, 16> arr{};
        std::memcpy(arr.data(), guid, 16);
        seenGuids.push_back(arr);

        LocalWeaponEntry entry{};
        entry.weaponHash = wHash;
        entry.attachPoint = attachPt;
        entry.equipped = isEq;
        if (nativeExists(kNatWeapAmmoType)) {
            entry.ammoTypeHash = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, wHash);
        }
        int totalAmmo = 0;
        if (nativeExists(kNatWeapAmmoFromGuid)) {
            totalAmmo = std::max(0, WEAPON::_GET_AMMO_IN_PED_WEAPON_FROM_GUID(me, reinterpret_cast<Any>(gCopy)));
        }
        alignas(16) int clipBuf[4] = {};
        if (nativeExists(kNatWeapClipByUid)) {
            WEAPON::_GET_AMMO_IN_CLIP_BY_INVENTORY_UID(me, reinterpret_cast<Any>(gCopy),
                                                       reinterpret_cast<Any>(clipBuf));
        }
        const int clip = std::clamp(clipBuf[0], 0, static_cast<int>(kPhoneTradeMaxAmmoQty));
        const int res = std::clamp(std::max(0, totalAmmo - clip), 0, static_cast<int>(kPhoneTradeMaxAmmoQty));
        entry.clipAmmo = static_cast<uint16_t>(clip);
        entry.reserveAmmo = static_cast<uint16_t>(res);
        readWeaponAttachments(invId, gCopy, entry.attachments);
        entry.displayName = phoneWeaponDisplayName(wHash, german_);
        localWeapons_.push_back(std::move(entry));

        if (entry.ammoTypeHash != 0 &&
            std::find(seenAmmoTypes.begin(), seenAmmoTypes.end(), entry.ammoTypeHash) == seenAmmoTypes.end()) {
            seenAmmoTypes.push_back(entry.ammoTypeHash);
        }
    };

    if (haveCur) addWeaponByGuid(curGuid, 0, true);
    if (nativeExists(kNatWeapGuidAtAttach)) {
        for (int ap = 0; ap < 18; ++ap) {
            alignas(16) uint8_t guid[16] = {};
            if (lh::invoke<BOOL>(kNatWeapGuidAtAttach, me, reinterpret_cast<Any>(guid), ap, FALSE) == FALSE) {
                continue;
            }
            const bool isEq = haveCur && guidEqual(guid, curGuid);
            addWeaponByGuid(guid, static_cast<uint8_t>(ap), isEq);
        }
    }

    // Collect standalone ammo pools for all discovered + common ammo types with count > 0.
    for (uint32_t h : kCommonAmmoHashes) {
        if (std::find(seenAmmoTypes.begin(), seenAmmoTypes.end(), h) == seenAmmoTypes.end()) {
            seenAmmoTypes.push_back(h);
        }
    }
    if (nativeExists(kNatWeapAmmoByType)) {
        for (uint32_t at : seenAmmoTypes) {
            const int cnt = WEAPON::GET_PED_AMMO_BY_TYPE(me, at);
            if (cnt > 0) {
                LocalAmmoEntry ae{};
                ae.ammoTypeHash = at;
                ae.count = static_cast<uint16_t>(std::min<int>(cnt, static_cast<int>(kPhoneTradeMaxAmmoQty)));
                ae.displayName = phoneAmmoDisplayName(at, german_);
                localAmmo_.push_back(std::move(ae));
            }
        }
    }
}

void PhoneTradeController::refreshLuzMenuPresence(uint32_t now, bool force) {
    if (!force && nextLuzMenuCheckAt_ && luzlink::timeDiff(now, nextLuzMenuCheckAt_) < 0) return;
    nextLuzMenuCheckAt_ = now + 1000;
    HMODULE mod = GetModuleHandleW(L"LuzMenu.asi");
    if (!mod) {
        luzMenuAvail_ = false;
        luzMenuOpen_ = false;
        return;
    }
    const auto fnToggle = reinterpret_cast<LuzMenuToggleFn>(GetProcAddress(mod, "luzMenuToggle"));
    const auto fnOpen = reinterpret_cast<LuzMenuIsOpenFn>(GetProcAddress(mod, "luzMenuIsOpen"));
    luzMenuAvail_ = (fnToggle != nullptr);
    luzMenuOpen_ = (fnOpen != nullptr) ? (fnOpen() != FALSE) : false;
}

void PhoneTradeController::tick(const PostFn& post, const PhoneTradeFiberContext& ctx, uint32_t now,
                                const NotifyFn& notify) {
    if (!engine_.config().enabled) {
        appOpen_ = false;
        rebuildView(&ctx);
        return;
    }

    if (ctx.localValid) {
        tryRecoverLedger(ctx.me, now, notify);
        pollPhoneState(ctx.me, now);
        refreshBalances(ctx.me, now, false);
        refreshLocalInventory(ctx.me, now, false);
        processPendingWeaponApplies(post, ctx.me, now, notify);
    } else {
        phoneActive_ = false;
        homeScreenActive_ = false;
        buckMeActive_ = false;
    }
    refreshLuzMenuPresence(now, false);

    // Close our smartphone app automatically if the user opens the F4 card or chat.
    if ((ctx.f4CardOpen || ctx.chatOpen) && appOpen_) {
        appOpen_ = false;
    }

    // Expire timed-out outgoing escrows & stale incoming offers.
    std::vector<PhoneTradeEvent> wireOut;
    std::vector<PhoneTradeAction> rollbacks;
    engine_.tick(now, wireOut, rollbacks);
    if (!wireOut.empty()) postEvents(post, wireOut);
    if (!rollbacks.empty()) executeActions(rollbacks, post, ctx.me, now, notify);
    persistLedgerIfDirty();

    // Sync lightweight phone open / BuckMe open status to partner on change (throttled >= 500 ms).
    if (ctx.connected) {
        const bool wantPhone = phoneActive_ || appOpen_;
        const bool wantBuckMe = buckMeActive_ || (appOpen_ && activeTab_ == 0);
        if ((wantPhone != lastSentPhoneOpen_ || wantBuckMe != lastSentBuckMeOpen_) &&
            (!nextStatusSyncAt_ || luzlink::timeDiff(now, nextStatusSyncAt_) >= 0)) {
            lastSentPhoneOpen_ = wantPhone;
            lastSentBuckMeOpen_ = wantBuckMe;
            nextStatusSyncAt_ = now + 500;
            PhoneTradeEvent st{};
            st.op = PhoneTradeOp::StatusSync;
            if (wantPhone) st.flags |= kPhoneFlagPhoneOpen;
            if (wantBuckMe) st.flags |= kPhoneFlagBuckMeOpen;
            postEvents(post, {st});
        }
    }

    rebuildView(&ctx);
}

void PhoneTradeController::rebuildView(const PhoneTradeFiberContext* ctx) {
    const auto& cfg = engine_.config();
    view_.enabled = cfg.enabled;
    view_.nativeTiles = cfg.nativeTiles;
    view_.buckMePrompt = cfg.buckMePrompt;
    view_.luzMenuTile = cfg.luzMenuTile;
    view_.luzMenuAvailable = luzMenuAvail_;
    view_.luzMenuOpen = luzMenuOpen_;
    view_.maxHandoverDistM = cfg.maxHandoverDistM;
    view_.escrowTimeoutSec = cfg.escrowTimeoutSec;
    view_.maxCashTx = cfg.maxCashTx;
    view_.allowZeroBankPocketFallback = cfg.allowZeroBankPocketFallback;

    view_.phoneActive = phoneActive_;
    view_.phoneState = phoneState_;
    view_.homeScreenActive = homeScreenActive_;
    view_.buckMeActive = buckMeActive_;
    view_.appOpen = appOpen_;
    view_.activeTab = activeTab_;
    view_.tilesInjected = cfg.nativeTiles && homeScreenActive_ && !buckMeActive_ && hasScreenRect_;
    view_.nativeVmTiles = nativeVmTiles_;
    view_.buckMePartnerInjected = buckMePartnerInjected_;
    view_.focusedTileIdx = focusedTileIdx_;
    view_.luzLinkTileIdx = view_.tilesInjected ? 14 : -1;
    view_.luzMenuTileIdx = (view_.tilesInjected && cfg.luzMenuTile && luzMenuAvail_) ? 15 : -1;
    view_.hasScreenRect = hasScreenRect_;
    view_.hasWorldQuad = hasWorldQuad_;
    view_.phoneQuadFromProp = phoneQuadFromProp_;
    for (int i = 0; i < 4; ++i) view_.worldCorners[i] = worldCorners_[i];
    view_.phoneX0 = phoneX0_;
    view_.phoneY0 = phoneY0_;
    view_.phoneX1 = phoneX1_;
    view_.phoneY1 = phoneY1_;
    view_.clockHour = clockHour_;
    view_.clockMinute = clockMinute_;

    view_.hasPocket = hasPocket_;
    view_.hasBank = hasBank_;
    view_.pocketCash = pocketCash_;
    view_.bankCash = bankCash_;

    view_.partnerConnected = ctx ? ctx->connected : false;
    view_.sameVehicle = ctx ? ctx->sameVehicle : false;
    view_.partnerDistM = ctx ? ctx->partnerDistM : -1.f;
    view_.peerPhoneOpen = engine_.peerPhoneOpen();
    view_.peerBuckMeOpen = engine_.peerBuckMeOpen();
    view_.unreadBadgeCount = engine_.unreadBadges();
    view_.pendingOutgoingCount = static_cast<uint32_t>(engine_.outgoingEscrows().size());

    view_.localWeapons = localWeapons_;
    view_.localAmmo = localAmmo_;
    view_.incomingOffers = engine_.incomingOffers();
    view_.outgoingEscrows = engine_.outgoingEscrows();
    view_.history.assign(engine_.history().begin(), engine_.history().end());
    view_.lastStatusText = lastStatusText_;
    view_.lastStatusError = lastStatusErr_;
    view_.lastStatusAtMs = lastStatusAt_;
    view_.stats = engine_.stats();
}

}  // namespace luzlink::game
