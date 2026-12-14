#include "shops.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "main.h"
#include "natives.h"
#include "safe_ecs.h"

namespace luzlink::game {

namespace {

// Verified null-safe GTA VI 1.0.2.1 natives (docs/research/laeden.md).
constexpr uint64_t kInventoryOfPed = 0x5C09919CEC2DCB5Dull;          // INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED
constexpr uint64_t kItemCountWithItemId = 0x0368842118780FA2ull;     // INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID
constexpr uint32_t kCurrencyCashHash = 0x7C407083u;                  // currency_cash
constexpr uint64_t kGetInteriorFromEntity = 0xA89B909E4BE89767ull;   // INTERIOR::GET_INTERIOR_FROM_ENTITY
constexpr uint64_t kGetRoomKeyFromEntity = 0x14AD5039F891B91Full;    // INTERIOR::GET_ROOM_KEY_FROM_ENTITY
constexpr uint64_t kSetVehicleFixed = 0x562E51A9867EED7Dull;         // VEHICLE::SET_VEHICLE_FIXED
constexpr uint64_t kSetVehicleDirtLevel = 0x116EA2F58A73CB9Full;     // VEHICLE::SET_VEHICLE_DIRT_LEVEL
constexpr uint64_t kAddToClockTime = 0x88FE2CC95483DAE3ull;          // CLOCK::ADD_TO_CLOCK_TIME
constexpr uint64_t kForceSetPedArmourZone = 0xD4074D363491668Full;   // PED::_FORCE_SET_PED_ARMOUR_ON_BODY_PART
// Verified null-safe S7.4 weapon attachment & flashlight natives (docs/research/laeden.md §2b & S15/0.18 binary audit).
constexpr uint64_t kGetCurrentWeaponEntity = 0x650F4A03C4C6F56Cull;  // WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX
constexpr uint64_t kGetWeaponObjComponents = 0x27977681D72C2E0Bull;  // WEAPON::_GET_CURRENT_WEAPON_OBJECT_COMPONENTS
constexpr uint64_t kAddWeaponObjComponents = 0x7EB4D8252084C7E1ull;  // WEAPON::_ADD_WEAPON_OBJECT_COMPONENTS
constexpr uint64_t kRemoveWeaponObjComps = 0x6F96CA1470CDD36Dull;    // WEAPON::_REMOVE_WEAPON_OBJECT_COMPONENTS
constexpr uint64_t kPreloadModItemAsset = 0x813BB26FB97959B2ull;     // VEHICLE::_PRELOAD_MOD_ITEM_ASSET
constexpr uint64_t kIsWeaponSilent = 0xF5C837D4A7F62435ull;          // WEAPON::_IS_WEAPON_SILENT
constexpr uint64_t kGetCurWeaponGuid = 0xC498B5E24B6DE1D7ull;        // WEAPON::_GET_CURRENT_PED_WEAPON_GUID
constexpr uint64_t kGetWeaponTypeOfGuid = 0xDCE05283B904C370ull;     // WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID
constexpr uint64_t kGetWeaponGuidAtAttach = 0xA71ADD9A96D61DDEull;   // WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT
constexpr uint64_t kInvGetItem = 0x3B546F7668FF1710ull;              // INVENTORY::INVENTORY_GET_INVENTORY_ITEM
constexpr uint64_t kInvGetItemChild = 0xD4C7C4BB3265B7A0ull;         // INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD
constexpr uint64_t kIsFlashlightOnWeapon = 0x0EDAF24C4F42011Dull;    // WEAPON::_IS_FLASHLIGHT_ON_WEAPON_OBJECT
constexpr uint64_t kSetFlashlightOnWeapon = 0xF293FF178DF6CD4Bull;   // WEAPON::_SET_FLASHLIGHT_ON_WEAPON_OBJECT
constexpr uint32_t kAmmoAddReasonDefault = 0xE4DF46D5u;

// Exact RAGE-VI ManagedArray layout verified at 0x04ABDAB0 (count @ +0x08, stride @ +0x10, elems @ +0x28).
struct alignas(16) ManagedU32Array16 {
    uint64_t header0 = 0;
    uint32_t count = 0;
    uint32_t capacity = 16;
    uint32_t stride = 4;
    uint32_t pad1 = 0;
    uint64_t pad2 = 0;
    uint64_t pad3 = 0;
    uint32_t elems[16]{};
    uint64_t pad4 = 0;
};
static_assert(offsetof(ManagedU32Array16, count) == 0x08, "RAGE-VI managed array count offset");
static_assert(offsetof(ManagedU32Array16, stride) == 0x10, "RAGE-VI managed array stride offset");
static_assert(offsetof(ManagedU32Array16, elems) == 0x28, "RAGE-VI managed array elems offset");
static_assert(sizeof(ManagedU32Array16) == 0x70, "RAGE-VI managed array 16-byte aligned size");

bool readManagedU32ArraySeh(uint64_t ptr, uint32_t* out, size_t maxOut, size_t& outCount) {
    outCount = 0;
    if (ptr < 0x10000) return false;
    __try {
        const auto* base = reinterpret_cast<const uint8_t*>(ptr);
        const uint32_t count = *reinterpret_cast<const uint32_t*>(base + 0x08);
        const uint32_t stride = *reinterpret_cast<const uint32_t*>(base + 0x10);
        if (count == 0 || count > 256 || stride < 4 || stride > 64) return true;
        const size_t n = std::min<size_t>(count, maxOut);
        for (size_t i = 0; i < n; ++i) {
            const uint32_t h = *reinterpret_cast<const uint32_t*>(base + 0x28 + i * stride);
            if (h != 0) out[outCount++] = h;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        outCount = 0;
        return false;
    }
}

using SetStoryCashFn = int (*)(long long);

SetStoryCashFn resolveSetStoryCash() {
    HMODULE mod = GetModuleHandleW(L"LuzHook.dll");
    if (!mod) return nullptr;
    return reinterpret_cast<SetStoryCashFn>(GetProcAddress(mod, "setStoryCash"));
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
Vec3 posOf(Entity e) { return fromGame(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(L"economy", key, def ? 1 : 0, ini.c_str()) != 0;
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"economy", key, val ? L"1" : L"0", ini.c_str());
}

}  // namespace

void ShopController::load(const std::wstring& dir, const std::wstring& iniPath) {
    garagePath_ = dir + L"\\garage.ini";
    cfg_ = ShopConfig{};
    cfg_.shopsEnabled = readIniBool(iniPath, L"shops", true);
    cfg_.weaponModsEnabled = readIniBool(iniPath, L"weapon_mods", true);
    cfg_.workshopsEnabled = readIniBool(iniPath, L"workshops", true);
    cfg_.safehousesEnabled = readIniBool(iniPath, L"safehouses", true);
    cfg_.realCash = readIniBool(iniPath, L"real_cash", true);
    cfg_.shopProbe = readIniBool(iniPath, L"shop_probe", false);
    sync_.configure(cfg_);
    loadGarageFromDisk();
}

void ShopController::reset(bool host, uint32_t now) {
    host_ = host;
    sync_.reset(host, now);
    sync_.configure(cfg_);
    pendingCashDelta_ = 0;
    lastWalletCash_ = -1;
    haveLastWallet_ = false;
    nextCashRetryAt_ = 0;
    nextPollAt_ = 0;
    lastInInterior_ = false;
    lastInteriorId_ = 0;
    lastAppliedPuppetWeapObj_ = {};
    lastAppliedPuppetWeapHash_ = 0;
    lastAppliedPuppetWeapSeq_ = 0;
    lastAppliedPuppetComps_.clear();
    lastAppliedPuppetFlash_ = false;
    puppetModRetryAt_ = 0;
    puppetModRetryCount_ = 0;
    lastLocalWeaponHash_ = 0;
    lastLocalWeapObj_ = {};
}

void ShopController::setShopsEnabled(bool on, const std::wstring& iniPath) {
    cfg_.shopsEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"shops", on);
}

void ShopController::setWeaponModsEnabled(bool on, const std::wstring& iniPath) {
    cfg_.weaponModsEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"weapon_mods", on);
}

void ShopController::setWorkshopsEnabled(bool on, const std::wstring& iniPath) {
    cfg_.workshopsEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"workshops", on);
}

void ShopController::setSafehousesEnabled(bool on, const std::wstring& iniPath) {
    cfg_.safehousesEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"safehouses", on);
}

void ShopController::setRealCash(bool on, const std::wstring& iniPath) {
    cfg_.realCash = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"real_cash", on);
}

void ShopController::cycleActiveGarageSlot() {
    activeGarageSlot_ = static_cast<uint8_t>((activeGarageSlot_ + 1u) % kShopGarageSlots);
}

int64_t ShopController::readWalletCash(Entity me) {
    if (!exists(me) || !nativeExists(kInventoryOfPed) || !nativeExists(kItemCountWithItemId)) return -1;
    const uint32_t inv = static_cast<uint32_t>(INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(me));
    if (inv == 0 || inv == 0xFFFFFFFFu) return -1;
    return static_cast<int64_t>(
        INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(static_cast<int>(inv), kCurrencyCashHash, TRUE));
}

void ShopController::flushPendingCash(Entity me, uint32_t now) {
    if (pendingCashDelta_ == 0) return;
    if (nextCashRetryAt_ && timeDiff(now, nextCashRetryAt_) < 0) return;
    auto fn = resolveSetStoryCash();
    if (!fn) {
        pendingCashDelta_ = 0;
        return;
    }
    const int64_t cur = readWalletCash(me);
    if (cur < 0) {
        nextCashRetryAt_ = now + 500;
        return;
    }
    const long long target = std::clamp<long long>(cur + pendingCashDelta_, 0LL, 999999999LL);
    const int rc = fn(target);
    if (rc == 1) {
        if (cfg_.shopProbe) {
            char b[128];
            std::snprintf(b, sizeof(b), "LuzLink economy (S7): setStoryCash $%lld -> $%lld (delta %+lld)",
                          static_cast<long long>(cur), target, static_cast<long long>(pendingCashDelta_));
            logLine(b);
        }
        lastWalletCash_ = target;
        haveLastWallet_ = true;
        pendingCashDelta_ = 0;
        nextCashRetryAt_ = 0;
    } else if (rc == 2) {
        nextCashRetryAt_ = now + 250;
    } else {
        if (cfg_.shopProbe) logLine("LuzLink economy (S7): setStoryCash returned 0 -> ledger fallback");
        pendingCashDelta_ = 0;
    }
}

bool ShopController::chargeFallbackCost(Entity me, int32_t cost, bool& paidRealCash, const NotifyFn& notify) {
    paidRealCash = false;
    if (!cfg_.realCash || cost <= 0) return true;
    const int64_t wallet = readWalletCash(me);
    if (!sync_.canAfford(cost, wallet)) {
        if (notify) {
            notify("Not enough cash ($" + std::to_string(cost) + " needed)",
                   "Nicht genug Bargeld ($" + std::to_string(cost) + " nötig)", 2);
        }
        return false;
    }
    if (wallet >= 0 && resolveSetStoryCash() != nullptr) {
        pendingCashDelta_ -= cost;
        paidRealCash = true;
    }
    return true;
}

bool ShopController::buyFallbackSnack(uint32_t now, const NotifyFn& notify) {
    if (!cfg_.shopsEnabled) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    bool paid = false;
    if (!chargeFallbackCost(me, kFallbackCostSnack, paid, notify)) return false;
    const int maxHp = std::max(200, ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE));
    ENTITY::SET_ENTITY_HEALTH(me, maxHp, Entity{}, FALSE, FALSE);
    const Vec3 p = posOf(me);
    sync_.recordLocalPurchase(ShopKind::Convenience, 0x6F3A1101u, kFallbackCostSnack, true, paid, p, now);
    if (notify) notify("Bought snacks — full health ($100)", "Snacks gekauft — volles Leben ($100)", 1);
    return true;
}

bool ShopController::buyFallbackAmmo(uint32_t now, const NotifyFn& notify) {
    if (!cfg_.shopsEnabled) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    const uint32_t weap = WEAPON::GET_SELECTED_PED_WEAPON(me);
    const uint32_t unarmed = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me);
    if (weap == 0 || weap == unarmed) {
        if (notify) notify("Hold a weapon to buy ammo", "Waffe in die Hand nehmen, um Munition zu kaufen", 2);
        return false;
    }
    const uint32_t ammoType = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, weap);
    if (ammoType == 0) {
        if (notify) notify("Selected weapon uses no ammo", "Aktuelle Waffe braucht keine Munition", 2);
        return false;
    }
    bool paid = false;
    if (!chargeFallbackCost(me, kFallbackCostAmmo, paid, notify)) return false;
    const int32_t cur = std::max(0, WEAPON::GET_PED_AMMO_BY_TYPE(me, ammoType));
    WEAPON::SET_PED_AMMO_BY_TYPE(me, ammoType, std::min(9999, cur + 120), kAmmoAddReasonDefault);
    sync_.recordLocalPurchase(ShopKind::Weapon, weap, kFallbackCostAmmo, true, paid, posOf(me), now);
    if (notify) notify("Bought +120 ammo ($150)", "+120 Munition gekauft ($150)", 1);
    return true;
}

bool ShopController::buyFallbackArmour(uint32_t now, const NotifyFn& notify) {
    if (!cfg_.shopsEnabled) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    bool paid = false;
    if (!chargeFallbackCost(me, kFallbackCostArmour, paid, notify)) return false;
    if (nativeExists(kForceSetPedArmourZone)) {
        PED::_FORCE_SET_PED_ARMOUR_ON_BODY_PART(me, 100.f, 1, FALSE);  // Zone 1 = torso armour
    }
    const Vec3 p = posOf(me);
    sync_.recordLocalPurchase(ShopKind::Weapon, 0x6F3A1105u, kFallbackCostArmour, true, paid, p, now);
    if (notify) notify("Bought body armour ($250)", "Schutzweste gekauft ($250)", 1);
    return true;
}

bool ShopController::repairCurrentVehicle(SharedWorld& shared, uint32_t now, const NotifyFn& notify) {
    if (!cfg_.workshopsEnabled) return false;
    const Entity me = activeLocalPed();
    const Entity car = playerCar();
    if (!exists(me) || !exists(car)) {
        if (notify) notify("Sit in a vehicle to repair it", "Zum Reparieren in einem Fahrzeug sitzen", 2);
        return false;
    }
    bool paid = false;
    if (!chargeFallbackCost(me, kFallbackCostRepair, paid, notify)) return false;
    if (nativeExists(kSetVehicleFixed)) VEHICLE::SET_VEHICLE_FIXED(car);
    const NetId vid = shared.idOf(car);
    sync_.recordLocalWorkshopService(WorkshopServiceKind::Repair, vid, kFallbackCostRepair, true, paid, 0, posOf(car),
                                     now);
    if (notify) notify("Vehicle repaired ($250)", "Fahrzeug repariert ($250)", 1);
    return true;
}

bool ShopController::washCurrentVehicle(SharedWorld& shared, uint32_t now, const NotifyFn& notify) {
    if (!cfg_.workshopsEnabled) return false;
    const Entity me = activeLocalPed();
    const Entity car = playerCar();
    if (!exists(me) || !exists(car)) {
        if (notify) notify("Sit in a vehicle to wash it", "Zum Waschen in einem Fahrzeug sitzen", 2);
        return false;
    }
    bool paid = false;
    if (!chargeFallbackCost(me, kFallbackCostWash, paid, notify)) return false;
    if (nativeExists(kSetVehicleDirtLevel)) VEHICLE::SET_VEHICLE_DIRT_LEVEL(car, 0.0f);
    const NetId vid = shared.idOf(car);
    sync_.recordLocalWorkshopService(WorkshopServiceKind::Wash, vid, kFallbackCostWash, true, paid, 0, posOf(car), now);
    if (notify) notify("Vehicle washed ($50)", "Fahrzeug gewaschen ($50)", 1);
    return true;
}

bool ShopController::invitePartnerToSafehouse(uint32_t now, const NotifyFn& notify) {
    if (!cfg_.safehousesEnabled) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    const int inter = nativeExists(kGetInteriorFromEntity) ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0;
    const Vec3 p = posOf(me);
    if (!sync_.sendSafehouseInvite(static_cast<uint32_t>(std::max(0, inter)), p, now)) return false;
    if (notify) notify("Safehouse invitation sent to partner", "Einladung in die Unterkunft an Partner gesendet", 0);
    return true;
}

bool ShopController::acceptSafehouseInvite(const FlyToFn& flyTo, const NotifyFn& notify) {
    Vec3 target{};
    uint32_t interId = 0;
    if (!sync_.consumeSafehouseInvite(target, interId)) return false;
    if (flyTo && flyTo(target)) {
        if (notify) notify("Joining partner's safehouse …", "Reise zur Unterkunft des Partners …", 1);
        return true;
    }
    return false;
}

bool ShopController::toggleSleepRequest(uint8_t hours, uint32_t now, const NotifyFn& notify) {
    if (!cfg_.safehousesEnabled) return false;
    if (sync_.stats(now).sleepLocalAsked) {
        sync_.cancelSleep(now);
        if (notify) notify("Sleep request cancelled", "Schlafen-Anfrage zurückgezogen", 0);
        return true;
    }
    if (!sync_.askSleep(hours, now)) return false;
    if (notify && !host_) {
        notify("Asked partner to sleep (+" + std::to_string(hours) + " h)",
               "Partner zum Schlafen eingeladen (+" + std::to_string(hours) + " Std.)", 0);
    } else if (notify && !sync_.stats(now).sleepPeerAsked) {
        notify("Waiting for partner to confirm sleep (+" + std::to_string(hours) + " h)",
               "Warte auf Partner-Zustimmung zum Schlafen (+" + std::to_string(hours) + " Std.)", 0);
    }
    return true;
}

bool ShopController::loadGarageFromDisk() {
    garage_ = {};
    if (garagePath_.empty()) return false;
    FILE* f = nullptr;
    if (_wfopen_s(&f, garagePath_.c_str(), L"rb") != 0 || !f) return false;
    std::string text;
    char buf[512];
    while (size_t n = std::fread(buf, 1, sizeof(buf), f)) {
        if (text.size() + n > 32768) break;
        text.append(buf, n);
    }
    std::fclose(f);
    return parseGarageIni(text, garage_);
}

bool ShopController::saveGarageToDisk() const {
    if (garagePath_.empty()) return false;
    const std::string text = serializeGarageIni(garage_);
    FILE* f = nullptr;
    if (_wfopen_s(&f, garagePath_.c_str(), L"wb") != 0 || !f) return false;
    const size_t wrote = std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
    return wrote == text.size();
}

bool ShopController::saveGarageSlot(uint8_t slot, SharedWorld& shared, const NotifyFn& notify) {
    if (!cfg_.safehousesEnabled || slot >= kShopGarageSlots) return false;
    const Entity car = playerCar();
    if (!exists(car)) {
        if (notify) notify("Sit in a vehicle to save it to the garage", "Zum Speichern in einem Fahrzeug sitzen", 2);
        return false;
    }
    Description desc{};
    if (!shared.readVehicleDescription(car, desc) || desc.model == 0) {
        if (notify) notify("Could not read vehicle data", "Fahrzeugdaten konnten nicht gelesen werden", 2);
        return false;
    }
    GarageSlot& g = garage_[slot];
    g.occupied = true;
    g.model = desc.model;
    g.baseItem = desc.baseItem;
    g.presetHash = desc.presetHash;
    g.dirt = desc.dirt;
    g.windowTint = desc.windowTint;
    g.plateText = desc.plateText;
    g.modItems = desc.modItems;
    char lbl[32];
    std::snprintf(lbl, sizeof(lbl), "Slot %u · %08X", unsigned(slot + 1),
                  static_cast<unsigned>(desc.model & 0xFFFFFFFFull));
    g.label = desc.plateText.empty() ? std::string(lbl) : (desc.plateText + " · #" + std::to_string(slot + 1));
    saveGarageToDisk();
    if (notify) {
        notify("Saved vehicle to garage slot #" + std::to_string(slot + 1),
               "Fahrzeug in Garagen-Platz #" + std::to_string(slot + 1) + " gespeichert", 1);
    }
    return true;
}

bool ShopController::summonGarageSlot(uint8_t slot, SharedWorld& shared, Link* evictLink, uint32_t now,
                                      const NotifyFn& notify) {
    if (!cfg_.safehousesEnabled || slot >= kShopGarageSlots) return false;
    const GarageSlot& g = garage_[slot];
    if (!g.occupied || g.model == 0) {
        if (notify) {
            notify("Garage slot #" + std::to_string(slot + 1) + " is empty",
                   "Garagen-Platz #" + std::to_string(slot + 1) + " ist leer", 2);
        }
        return false;
    }
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    const Vec3 here = posOf(me);
    const float hdgRad = ENTITY::GET_ENTITY_HEADING(me);
    const Vec3 spawnPos = here + Vec3{std::cos(hdgRad) * 5.5f, std::sin(hdgRad) * 5.5f, 0.5f};

    Description desc{};
    desc.kind = Thing::Vehicle;
    desc.model = g.model;
    desc.baseItem = g.baseItem;
    desc.presetHash = g.presetHash;
    desc.dirt = g.dirt;
    desc.windowTint = g.windowTint;
    desc.plateText = g.plateText;
    desc.modItems = g.modItems;
    desc.flags = kDescPersonalVehicle;

    if (shared.summoning()) return false;  // one car is on its way already
    const uint64_t model = g.model;
    const bool started = shared.summonVehicle(
        desc, spawnPos, hdgRad, now, evictLink,
        [this, slot, model, spawnPos, now, notify](Entity spawned, NetId nid) {
            if (!spawned.valid()) {
                if (notify)
                    notify("Could not summon garage vehicle", "Garagen-Fahrzeug konnte nicht gerufen werden", 3);
                return;
            }
            sync_.noteGarageRecall(slot, nid, model, spawnPos, now);
            if (notify)
                notify("Summoned garage vehicle #" + std::to_string(slot + 1),
                       "Garagen-Fahrzeug #" + std::to_string(slot + 1) + " gerufen", 1);
        });
    if (!started && notify)
        notify("Could not summon garage vehicle", "Garagen-Fahrzeug konnte nicht gerufen werden", 3);
    return started;
}

bool ShopController::onEvent(const ShopEvent& ev, uint32_t now) {
    const bool ok = sync_.onEvent(ev, now);
    if (cfg_.shopProbe && ok) {
        char b[160];
        std::snprintf(b, sizeof(b), "LuzLink economy (S7): rx %s int=%u netId=%u amt=%d kind=%u param=%u",
                      shopOpName(ev.op), ev.interiorId, unsigned(ev.targetNetId), ev.amount, unsigned(ev.kind),
                      unsigned(ev.param));
        logLine(b);
    }
    return ok;
}

bool ShopController::onWeaponModsEvent(const WeaponModsEvent& ev, uint32_t now) {
    const bool ok = sync_.onWeaponModsEvent(ev, now);
    if (cfg_.shopProbe && ok) {
        char b[160];
        std::snprintf(b, sizeof(b),
                      "LuzLink economy (S7.4): rx WeaponMods weap=0x%08X comps=%zu flash=%d sil=%d",
                      ev.weaponHash, ev.components.size(), (ev.flags & kWepModFlagFlashlight) ? 1 : 0,
                      (ev.flags & kWepModFlagSilenced) ? 1 : 0);
        logLine(b);
    }
    return ok;
}

void ShopController::readWeaponObjectComponents(Entity weapObj, std::vector<uint32_t>& out) {
    out.clear();
    if (!exists(weapObj) || !nativeExists(kGetWeaponObjComponents)) return;
    alignas(16) uint64_t managedPtr = 0;
    if (WEAPON::_GET_CURRENT_WEAPON_OBJECT_COMPONENTS(weapObj, reinterpret_cast<Any>(&managedPtr)) == FALSE ||
        managedPtr == 0)
        return;
    uint32_t buf[kMaxWeaponComponents]{};
    size_t n = 0;
    if (readManagedU32ArraySeh(managedPtr, buf, kMaxWeaponComponents, n) && n > 0) {
        out.assign(buf, buf + n);
    }
}

void ShopController::readWeaponInventoryComponents(Entity ped, uint32_t weaponHash, std::vector<uint32_t>& out) {
    if (!exists(ped) || weaponHash == 0) return;
    if (!nativeExists(kInventoryOfPed) || !nativeExists(kInvGetItem) || !nativeExists(kInvGetItemChild)) return;
    const int invId = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(ped);
    if (invId == 0 || invId == -1) return;

    alignas(16) uint8_t guid[16]{};
    bool haveGuid = false;
    if (nativeExists(kGetCurWeaponGuid) &&
        WEAPON::_GET_CURRENT_PED_WEAPON_GUID(ped, reinterpret_cast<Any>(guid)) != FALSE) {
        uint64_t a = 0, b = 0;
        std::memcpy(&a, guid, 8);
        std::memcpy(&b, guid + 8, 8);
        if ((a | b) != 0) {
            if (!nativeExists(kGetWeaponTypeOfGuid) ||
                static_cast<uint32_t>(WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID(ped, reinterpret_cast<Any>(guid))) ==
                    weaponHash) {
                haveGuid = true;
            }
        }
    }
    if (!haveGuid && nativeExists(kGetWeaponGuidAtAttach) && nativeExists(kGetWeaponTypeOfGuid)) {
        for (int ap = 0; ap < 18; ++ap) {
            std::memset(guid, 0, sizeof(guid));
            if (lh::invoke<BOOL>(kGetWeaponGuidAtAttach, ped, reinterpret_cast<Any>(guid), ap, FALSE) == FALSE)
                continue;
            uint64_t a = 0, b = 0;
            std::memcpy(&a, guid, 8);
            std::memcpy(&b, guid + 8, 8);
            if ((a | b) == 0) continue;
            if (static_cast<uint32_t>(WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID(ped, reinterpret_cast<Any>(guid))) ==
                weaponHash) {
                haveGuid = true;
                break;
            }
        }
    }
    if (!haveGuid) return;

    alignas(16) uint8_t itemBuf[128]{};
    alignas(16) uint8_t guidCopy[16]{};
    std::memcpy(guidCopy, guid, 16);
    if (INVENTORY::INVENTORY_GET_INVENTORY_ITEM(invId, reinterpret_cast<Any>(guidCopy),
                                                reinterpret_cast<Any>(itemBuf), FALSE) == FALSE) {
        return;
    }
    int32_t childCount = 0;
    std::memcpy(&childCount, itemBuf + 0x38, sizeof(childCount));
    if (childCount <= 0) return;
    const int32_t capped = std::min<int32_t>(childCount, 32);
    for (int32_t i = 0; i < capped && out.size() < kMaxWeaponComponents; ++i) {
        alignas(16) uint8_t childBuf[64]{};
        if (INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD(invId, reinterpret_cast<Any>(guidCopy), i,
                                                           reinterpret_cast<Any>(childBuf)) == FALSE) {
            continue;
        }
        uint32_t compHash = 0;
        std::memcpy(&compHash, childBuf + 0x10, sizeof(compHash));
        if (compHash == 0) continue;
        if (std::find(out.begin(), out.end(), compHash) == out.end()) {
            out.push_back(compHash);
        }
    }
}

void ShopController::applyWeaponObjectComponents(Entity weapObj, const std::vector<uint32_t>& desiredComps,
                                                 const std::vector<uint32_t>& currentComps,
                                                 const std::vector<uint32_t>& prevAppliedComps, bool flashlightOn) {
    if (!exists(weapObj)) return;

    auto containsHash = [](const std::vector<uint32_t>& v, uint32_t h) {
        return std::find(v.begin(), v.end(), h) != v.end();
    };

    std::vector<uint32_t> toRemove;
    for (uint32_t h : currentComps) {
        if (h != 0 && !containsHash(desiredComps, h) && !containsHash(toRemove, h)) toRemove.push_back(h);
    }
    for (uint32_t h : prevAppliedComps) {
        if (h != 0 && !containsHash(desiredComps, h) && !containsHash(toRemove, h)) toRemove.push_back(h);
    }
    if (!toRemove.empty() && nativeExists(kRemoveWeaponObjComps)) {
        alignas(16) ManagedU32Array16 remArr{};
        remArr.count = static_cast<uint32_t>(std::min<size_t>(toRemove.size(), kMaxWeaponComponents));
        for (uint32_t i = 0; i < remArr.count; ++i) remArr.elems[i] = toRemove[i];
        WEAPON::_REMOVE_WEAPON_OBJECT_COMPONENTS(weapObj, reinterpret_cast<Any>(&remArr));
    }

    std::vector<uint32_t> toAdd;
    for (uint32_t h : desiredComps) {
        if (h != 0 && !containsHash(currentComps, h) && !containsHash(toAdd, h)) toAdd.push_back(h);
    }
    if (!toAdd.empty()) {
        if (nativeExists(kPreloadModItemAsset)) {
            for (uint32_t h : toAdd) VEHICLE::_PRELOAD_MOD_ITEM_ASSET(static_cast<int>(h));
        }
        if (nativeExists(kAddWeaponObjComponents)) {
            alignas(16) ManagedU32Array16 addArr{};
            addArr.count = static_cast<uint32_t>(std::min<size_t>(toAdd.size(), kMaxWeaponComponents));
            for (uint32_t i = 0; i < addArr.count; ++i) addArr.elems[i] = toAdd[i];
            WEAPON::_ADD_WEAPON_OBJECT_COMPONENTS(weapObj, reinterpret_cast<Any>(&addArr));
        }
    }
    if (nativeExists(kSetFlashlightOnWeapon)) {
        WEAPON::_SET_FLASHLIGHT_ON_WEAPON_OBJECT(weapObj, flashlightOn ? TRUE : FALSE);
    }
}

void ShopController::applyWorkshopCommand(const WorkshopApplyCommand& cmd, const SharedWorld& shared) const {
    if (cmd.vehNetId == 0) return;
    const Entity veh = shared.entityOf(cmd.vehNetId);
    if (!exists(veh)) return;
    if (cmd.service == WorkshopServiceKind::Repair) {
        if (nativeExists(kSetVehicleFixed)) VEHICLE::SET_VEHICLE_FIXED(veh);
    } else if (cmd.service == WorkshopServiceKind::Wash) {
        if (nativeExists(kSetVehicleDirtLevel)) VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f);
    }
}

void ShopController::tick(Link& link, SharedWorld& shared, uint32_t now, Entity puppet, bool suspended,
                          const NotifyFn& notify) {
    if (suspended) return;
    const Entity me = activeLocalPed();
    if (!exists(me)) return;

    flushPendingCash(me, now);

    // Fast edge detection for weapon swap / new weapon object so mods broadcast immediately (< 1 tick latency).
    uint32_t fastActiveWeap = 0;
    Entity fastWeapObj{};
    bool fastWeaponChanged = false;
    if (cfg_.weaponModsEnabled) {
        const uint32_t weap = WEAPON::GET_SELECTED_PED_WEAPON(me);
        const uint32_t unarmed = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(me);
        fastActiveWeap = (weap != unarmed) ? weap : 0u;
        if (fastActiveWeap != 0 && nativeExists(kGetCurrentWeaponEntity)) {
            fastWeapObj = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(me, 0);
        }
        fastWeaponChanged = (fastActiveWeap != lastLocalWeaponHash_) || (fastWeapObj != lastLocalWeapObj_);
    }

    auto pollLocalWeaponMods = [&](uint32_t activeWeap, Entity weapObj) {
        std::vector<uint32_t> comps;
        bool flashOn = false;
        bool silenced = false;
        if (activeWeap != 0) {
            if (exists(weapObj)) {
                readWeaponObjectComponents(weapObj, comps);
                if (nativeExists(kIsFlashlightOnWeapon))
                    flashOn = WEAPON::_IS_FLASHLIGHT_ON_WEAPON_OBJECT(weapObj) != FALSE;
                if (ecs::isWeaponObjectSilencedSafe(weapObj)) silenced = true;
            }
            readWeaponInventoryComponents(me, activeWeap, comps);
            if (!silenced && nativeExists(kIsWeaponSilent)) {
                silenced = WEAPON::_IS_WEAPON_SILENT(activeWeap) != FALSE;
            }
        }
        lastLocalWeaponHash_ = activeWeap;
        lastLocalWeapObj_ = weapObj;
        sync_.updateLocalWeaponMods(activeWeap, 0, comps, flashOn, silenced, now);
    };

    if (fastWeaponChanged) {
        pollLocalWeaponMods(fastActiveWeap, fastWeapObj);
    }

    // 2 Hz low-overhead interior, shop, workshop, S7.4 weapon-attachment & wallet-spend polling.
    if (nextPollAt_ == 0 || timeDiff(now, nextPollAt_) >= 500) {
        nextPollAt_ = now;
        const Vec3 myPos = posOf(me);
        const int inter = nativeExists(kGetInteriorFromEntity) ? INTERIOR::GET_INTERIOR_FROM_ENTITY(me) : 0;
        const uint32_t interU = static_cast<uint32_t>(std::max(0, inter));
        const uint32_t roomKey =
            (inter > 0 && nativeExists(kGetRoomKeyFromEntity)) ? INTERIOR::GET_ROOM_KEY_FROM_ENTITY(me) : 0u;
        const Entity car = playerCar();
        const bool inCar = exists(car);
        const NetId carId = inCar ? shared.idOf(car) : 0;

        // S7.4: periodic weapon attachments / suppressor / flashlight refresh (covers in-hand toggle & shop edits).
        if (cfg_.weaponModsEnabled && !fastWeaponChanged) {
            pollLocalWeaponMods(fastActiveWeap, fastWeapObj);
        }

        // S7.2 native purchase detection via currency_cash decrease while inside an interior.
        const int64_t wallet = readWalletCash(me);
        if (wallet >= 0) {
            if (haveLastWallet_ && pendingCashDelta_ == 0 && inter > 0) {
                const int64_t spent = lastWalletCash_ - wallet;
                if (spent >= 10 && spent <= kMaxShopAmount) {
                    if (inCar && cfg_.workshopsEnabled) {
                        sync_.recordLocalWorkshopService(WorkshopServiceKind::Tune, carId, static_cast<int32_t>(spent),
                                                         false, true, 0, myPos, now);
                    } else if (cfg_.shopsEnabled) {
                        sync_.recordLocalPurchase(ShopKind::Other, roomKey, static_cast<int32_t>(spent), false, true,
                                                  myPos, now);
                    }
                }
            }
            lastWalletCash_ = wallet;
            haveLastWallet_ = true;
        }

        // Update S7.2 Shop / S7.5 Workshop / S7.6 Safehouse presence cleanly.
        if (cfg_.workshopsEnabled) {
            sync_.updateLocalWorkshop(inCar && inter > 0, carId, interU, myPos, now);
        }
        if (cfg_.shopsEnabled) {
            const bool onFootInterior = !inCar && inter > 0;
            sync_.updateLocalShop(onFootInterior, false, ShopKind::Other, interU, myPos, now);
        }
        if (cfg_.safehousesEnabled) {
            sync_.updateLocalSafehouse(!inCar && inter > 0, interU, roomKey, myPos, now);
        }
        lastInInterior_ = inter > 0;
        lastInteriorId_ = interU;
    }

    const ShopDrain d = sync_.tick(now);
    for (const auto& ev : d.outgoing) link.post(encodeEvent(ev));
    for (const auto& wm : d.outgoingWeaponMods) link.post(encodeEvent(wm));
    for (const auto& cmd : d.workshopCommands) applyWorkshopCommand(cmd, shared);

    // S7.4: apply partner's weapon attachments & flashlight ONLY once puppet holds the matching weapon, with verify+retry.
    if (cfg_.weaponModsEnabled && sync_.hasPeerWeaponMods() && exists(puppet) && nativeExists(kGetCurrentWeaponEntity)) {
        const WeaponModsEvent& pwm = sync_.peerWeaponMods();
        const uint32_t puppetHeld = WEAPON::GET_SELECTED_PED_WEAPON(puppet);
        if (pwm.weaponHash != 0 && puppetHeld == pwm.weaponHash) {
            const Entity pWeapObj = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(puppet, 0);
            if (exists(pWeapObj)) {
                const bool targetChanged = (pWeapObj != lastAppliedPuppetWeapObj_) ||
                                           (pwm.weaponHash != lastAppliedPuppetWeapHash_) ||
                                           (pwm.seq != lastAppliedPuppetWeapSeq_);
                if (targetChanged) {
                    puppetModRetryAt_ = 0;
                    puppetModRetryCount_ = 0;
                }
                const bool flashOn = (pwm.flags & kWepModFlagFlashlight) != 0;
                const bool retryDue = (puppetModRetryCount_ < 8u) &&
                                      (puppetModRetryAt_ == 0 || timeDiff(now, puppetModRetryAt_) >= 0);
                if (targetChanged || retryDue || flashOn != lastAppliedPuppetFlash_) {
                    std::vector<uint32_t> curComps;
                    readWeaponObjectComponents(pWeapObj, curComps);
                    applyWeaponObjectComponents(pWeapObj, pwm.components, curComps, lastAppliedPuppetComps_, flashOn);

                    std::vector<uint32_t> afterComps;
                    readWeaponObjectComponents(pWeapObj, afterComps);
                    auto isSuperset = [](const std::vector<uint32_t>& have, const std::vector<uint32_t>& want) {
                        for (uint32_t h : want) {
                            if (h != 0 && std::find(have.begin(), have.end(), h) == have.end()) return false;
                        }
                        return true;
                    };
                    const bool converged = isSuperset(afterComps, pwm.components);
                    lastAppliedPuppetWeapObj_ = pWeapObj;
                    lastAppliedPuppetWeapHash_ = pwm.weaponHash;
                    lastAppliedPuppetWeapSeq_ = pwm.seq;
                    lastAppliedPuppetComps_ = pwm.components;
                    lastAppliedPuppetFlash_ = flashOn;
                    if (converged) {
                        puppetModRetryCount_ = 8u;
                        puppetModRetryAt_ = 0;
                    } else {
                        ++puppetModRetryCount_;
                        puppetModRetryAt_ = now + 120u;
                    }
                }
            }
        }
    }

    if (d.advanceClockHours > 0 && host_ && nativeExists(kAddToClockTime)) {
        CLOCK::ADD_TO_CLOCK_TIME(static_cast<int>(d.advanceClockHours), 0, 0);
    }
    if (!d.noticeEn.empty() && notify) notify(d.noticeEn, d.noticeDe, d.noticeTone);
}

ShopController::Info ShopController::info(uint32_t now) const {
    Info out;
    out.config = cfg_;
    out.stats = sync_.stats(now);
    out.cashSdkAvailable = resolveSetStoryCash() != nullptr;
    out.lastWalletCash = lastWalletCash_;
    out.pendingCashDelta = pendingCashDelta_;
    out.activeGarageSlot = activeGarageSlot_;
    for (size_t i = 0; i < kShopGarageSlots; ++i) {
        out.garageOccupied[i] = garage_[i].occupied && garage_[i].model != 0;
        out.garageLabels[i] = garage_[i].label;
    }
    return out;
}

}  // namespace luzlink::game
