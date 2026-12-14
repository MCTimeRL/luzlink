#include "economy.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

namespace luzlink::game {
namespace {
// Popups follow the Windows UI language, like Ghost::say callers in ghost.cpp.
bool uiGerman() {
    static const bool de = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    return de;
}
const char* ui(const char* en, const char* de) { return uiGerman() ? de : en; }

// Verified GTA VI 1.0.2.1 native IDs (docs/research/wirtschaft.md).
constexpr uint64_t kInvIdFromPed = 0x5C09919CEC2DCB5Dull;
constexpr uint64_t kInvIsValid = 0x966C9177B27F5C85ull;
constexpr uint64_t kInvItemCount = 0x0368842118780FA2ull;
constexpr uint64_t kGetInteriorFromEntity = 0xA89B909E4BE89767ull;
constexpr uint64_t kIsValidInterior = 0xA6086093FE83E4CEull;
constexpr uint64_t kGetRoomKeyFromEntity = 0x14AD5039F891B91Full;

using SetStoryCashFn = int (*)(long long);

SetStoryCashFn resolveSetStoryCash() {
    static bool resolved = false;
    static SetStoryCashFn fn = nullptr;
    if (!resolved) {
        resolved = true;
        if (HMODULE h = GetModuleHandleW(L"LuzHook.dll")) {
            fn = reinterpret_cast<SetStoryCashFn>(GetProcAddress(h, "setStoryCash"));
        }
    }
    return fn;
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
Vec3 posOf(Entity e) { return fromGame(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(L"economy", key, def ? 1 : 0, ini.c_str()) != 0;
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"economy", key, val ? L"1" : L"0", ini.c_str());
}

void writeIniU32(const std::wstring& ini, const wchar_t* key, uint32_t val) {
    if (ini.empty()) return;
    wchar_t buf[32];
    std::swprintf(buf, 32, L"%u", val);
    WritePrivateProfileStringW(L"economy", key, buf, ini.c_str());
}

std::string narrowUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::string sanitizeRole(const std::string& raw) {
    std::string out;
    for (unsigned char c : raw) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
            out.push_back(static_cast<char>(c));
        } else if (c >= 'A' && c <= 'Z') {
            out.push_back(static_cast<char>(c - 'A' + 'a'));
        }
        if (out.size() >= kMaxRoleTagBytes) break;
    }
    return out.empty() ? "guest" : out;
}

}  // namespace

// ---- Static Native / SDK Bridges -------------------------------------------------------------------------------

bool EconomyController::cashSdkAvailable() { return resolveSetStoryCash() != nullptr; }

int EconomyController::trySetStoryCash(int64_t amount) {
    SetStoryCashFn fn = resolveSetStoryCash();
    if (!fn) return 0;
    const long long clamped = static_cast<long long>(std::clamp<int64_t>(amount, 0, kMaxWalletCash));
    return fn(clamped);
}

int64_t EconomyController::readWalletCash(Entity me) {
    if (!exists(me) || !nativeExists(kInvIdFromPed) || !nativeExists(kInvItemCount)) return -1;
    const int invId = lh::invoke<int>(kInvIdFromPed, me);
    if (invId == 0 || invId == -1) return -1;
    if (nativeExists(kInvIsValid) && lh::invoke<BOOL>(kInvIsValid, invId) == FALSE) return -1;
    const int count = lh::invoke<int>(kInvItemCount, invId, kCurrencyCashHash, FALSE);
    return count < 0 ? -1 : static_cast<int64_t>(count);
}

// ---- Lifecycle & INI Settings ----------------------------------------------------------------------------------

void EconomyController::load(const std::wstring& dir, const std::wstring& iniPath) {
    dir_ = dir;
    iniPath_ = iniPath;
    cfg_ = EconomyConfig{};
    cfg_.enabled = readIniBool(iniPath, L"enabled", true);
    cfg_.guestProfile = readIniBool(iniPath, L"guest_profile", true);
    cfg_.cashTransfers = readIniBool(iniPath, L"cash_transfers", true);
    cfg_.starterCash = static_cast<uint32_t>(
        std::clamp<int>(GetPrivateProfileIntW(L"economy", L"starter_cash", 2500, iniPath.c_str()), 0,
                        static_cast<int>(kMaxStarterCash)));
    cfg_.propertiesEnabled = readIniBool(iniPath, L"properties", true);
    cfg_.inventoryEnabled = readIniBool(iniPath, L"inventory", true);
    cfg_.probe = readIniBool(iniPath, L"probe", false);

    wchar_t accBuf[32] = {};
    GetPrivateProfileStringW(L"economy", L"property_access", L"everyone", accBuf, 32, iniPath.c_str());
    if (_wcsicmp(accBuf, L"invite") == 0) cfg_.propertyAccess = PropertyAccess::InviteOnly;
    else if (_wcsicmp(accBuf, L"private") == 0) cfg_.propertyAccess = PropertyAccess::Private;
    else cfg_.propertyAccess = PropertyAccess::Everyone;

    sync_.configure(cfg_);
}

std::wstring EconomyController::profilePathFor(const std::string& roleTag) const {
    const std::string clean = sanitizeRole(roleTag);
    std::wstring w(clean.begin(), clean.end());
    if (dir_.empty()) return L"profile-" + w + L".json";
    return dir_ + L"\\profile-" + w + L".json";
}

bool EconomyController::loadProfileFromDisk(const std::string& roleTag) {
    activeRoleTag_ = sanitizeRole(roleTag);
    activeProfilePath_ = profilePathFor(activeRoleTag_);
    CoopProfile profile{};
    bool loadedExisting = false;

    std::ifstream f(activeProfilePath_, std::ios::binary);
    if (f) {
        std::ostringstream ss;
        ss << f.rdbuf();
        if (parseCoopProfileJson(ss.str(), profile)) {
            loadedExisting = true;
        }
    }
    if (!loadedExisting) {
        profile = CoopProfile::makeStarter(activeRoleTag_, cfg_.starterCash);
    }
    sync_.loadProfile(profile);
    if (!loadedExisting) saveProfileToDisk();
    return loadedExisting;
}

bool EconomyController::saveProfileToDisk() const {
    if (activeProfilePath_.empty()) return false;
    const CoopProfile p = sync_.exportProfile(static_cast<uint64_t>(std::time(nullptr)));
    const std::string json = serializeCoopProfileJson(p);
    const std::wstring tmpPath = activeProfilePath_ + L".tmp";
    {
        std::ofstream f(tmpPath, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(json.data(), static_cast<std::streamsize>(json.size()));
        f.flush();
        if (!f.good()) return false;
    }
    if (MoveFileExW(tmpPath.c_str(), activeProfilePath_.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == FALSE) {
        DeleteFileW(tmpPath.c_str());
        return false;
    }
    return true;
}

bool EconomyController::saveProfileNow(uint64_t* outDigest) {
    if (activeProfilePath_.empty()) {
        activeProfilePath_ = profilePathFor(activeRoleTag_.empty() ? "guest" : activeRoleTag_);
    }
    const CoopProfile p = sync_.exportProfile(static_cast<uint64_t>(std::time(nullptr)));
    const std::string json = serializeCoopProfileJson(p);
    const bool ok = saveProfileToDisk();
    if (outDigest) {
        uint64_t h = 14695981039346656037ull;
        for (unsigned char c : json) {
            h ^= c;
            h *= 1099511628211ull;
        }
        *outDigest = ok ? h : 0;
    }
    return ok;
}

void EconomyController::onConnected(bool host, const std::string& roleTag, uint32_t now) {
    host_ = host;
    sessionActive_ = true;
    sync_.reset(host, now);
    sync_.configure(cfg_);
    pendingCashDelta_ = 0;
    nextPollAt_ = now;
    nextDigestAt_ = now + 1500;
    nextAutoSaveAt_ = now + 15000;

    const Entity me = activeLocalPed();
    const int64_t liveCash = readWalletCash(me);

    if (!host && cfg_.enabled && cfg_.guestProfile) {
        // S7.1: Back up guest's single-player cash before applying persistent co-op profile!
        if (!spCashBackedUp_ && liveCash >= 0) {
            spBackupCash_ = liveCash;
            spCashBackedUp_ = true;
        }
        loadProfileFromDisk(roleTag.empty() ? "guest" : roleTag);
        guestProfileLoaded_ = true;
        queueWalletTarget(sync_.localCash());
    } else {
        // Host stays on Story cash; still load co-op inventory/properties sidecar if present.
        activeRoleTag_ = sanitizeRole(roleTag.empty() ? "host" : roleTag);
        activeProfilePath_ = profilePathFor(activeRoleTag_);
        guestProfileLoaded_ = false;
        CoopProfile hostSidecar{};
        std::ifstream f(activeProfilePath_, std::ios::binary);
        if (f) {
            std::ostringstream ss;
            ss << f.rdbuf();
            if (parseCoopProfileJson(ss.str(), hostSidecar)) {
                if (liveCash >= 0) hostSidecar.walletCash = liveCash;
                sync_.loadProfile(hostSidecar);
            }
        } else {
            CoopProfile starter = CoopProfile::makeStarter(activeRoleTag_, 0);
            if (liveCash >= 0) starter.walletCash = liveCash;
            sync_.loadProfile(starter);
        }
        if (liveCash >= 0) sync_.setLocalCash(liveCash);
        if (host && cfg_.propertiesEnabled && !sync_.properties().empty()) {
            sync_.sendPropertySnapshot(now);
        }
    }
    sync_.queueProfileDigest(now);
}

void EconomyController::onLeave(uint32_t now) {
    if (sessionActive_ && cfg_.enabled) {
        if (!host_ && guestProfileLoaded_) {
            // Save Guest co-op profile first, then restore single-player cash cleanly!
            saveProfileToDisk();
            sync_.clearProfileDirty();
            if (spCashBackedUp_ && spBackupCash_ >= 0) {
                queueWalletTarget(spBackupCash_);
                flushWalletTarget(activeLocalPed(), now);
            }
        } else if (host_ && sync_.profileDirty()) {
            saveProfileToDisk();
            sync_.clearProfileDirty();
        }
    }
    sessionActive_ = false;
    guestProfileLoaded_ = false;
    pendingCashDelta_ = 0;
}

void EconomyController::reset(bool host, uint32_t now) {
    onLeave(now);
    host_ = host;
    sync_.reset(host, now);
    sync_.configure(cfg_);
}

void EconomyController::setEnabled(bool on, const std::wstring& iniPath) {
    cfg_.enabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"enabled", on);
}

void EconomyController::setGuestProfile(bool on, const std::wstring& iniPath) {
    cfg_.guestProfile = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"guest_profile", on);
}

void EconomyController::setCashTransfers(bool on, const std::wstring& iniPath) {
    cfg_.cashTransfers = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"cash_transfers", on);
}

void EconomyController::setStarterCash(uint32_t amount, const std::wstring& iniPath) {
    cfg_.starterCash = std::min(amount, kMaxStarterCash);
    sync_.configure(cfg_);
    writeIniU32(iniPath, L"starter_cash", cfg_.starterCash);
}

void EconomyController::setPropertiesEnabled(bool on, const std::wstring& iniPath) {
    cfg_.propertiesEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"properties", on);
}

void EconomyController::setPropertyAccess(PropertyAccess access, const std::wstring& iniPath, uint32_t now) {
    cfg_.propertyAccess = access;
    sync_.configure(cfg_);
    sync_.setPropertyAccess(0, access, true, now);
    const wchar_t* s = access == PropertyAccess::InviteOnly ? L"invite"
                     : access == PropertyAccess::Private    ? L"private"
                                                            : L"everyone";
    if (!iniPath.empty()) WritePrivateProfileStringW(L"economy", L"property_access", s, iniPath.c_str());
}

void EconomyController::setInventoryEnabled(bool on, const std::wstring& iniPath) {
    cfg_.inventoryEnabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"inventory", on);
}

// ---- Cash Wallet Bridge (Non-Blocking) -------------------------------------------------------------------------

void EconomyController::queueWalletTarget(int64_t target) {
    targetWalletCash_ = std::clamp<int64_t>(target, 0, kMaxWalletCash);
    hasTargetWallet_ = true;
    nextCashRetryAt_ = 0;
}

void EconomyController::flushWalletTarget(Entity me, uint32_t now) {
    if (!hasTargetWallet_ && pendingCashDelta_ == 0) return;
    if (nextCashRetryAt_ != 0 && timeDiff(now, nextCashRetryAt_) < 0) return;
    if (!exists(me) || !cashSdkAvailable()) return;

    int64_t desired = targetWalletCash_;
    if (!hasTargetWallet_ && pendingCashDelta_ != 0) {
        const int64_t cur = readWalletCash(me);
        if (cur < 0) {
            nextCashRetryAt_ = now + 500;
            return;
        }
        desired = std::clamp<int64_t>(cur + pendingCashDelta_, 0, kMaxWalletCash);
    }

    const int rc = trySetStoryCash(desired);
    if (rc == 1) {
        // Done!
        if (!sessionActive_ && spCashBackedUp_ && desired == spBackupCash_) {
            spCashBackedUp_ = false;
            spBackupCash_ = -1;
        }
        hasTargetWallet_ = false;
        pendingCashDelta_ = 0;
        nextCashRetryAt_ = 0;
    } else if (rc == 2) {
        // LuzHook memory search in progress — retry non-blocking after 250 ms.
        nextCashRetryAt_ = now + 250;
    } else {
        // Failed (e.g. player loading) — back off 1000 ms.
        nextCashRetryAt_ = now + 1000;
    }
}

// ---- S7.1 Cash Actions & Hooks ---------------------------------------------------------------------------------

bool EconomyController::sendCashToPartner(uint32_t amount, uint32_t now, const NotifyFn& notify) {
    EconomyDenyReason deny = EconomyDenyReason::None;
    const Entity me = activeLocalPed();
    const int64_t live = readWalletCash(me);
    if (live >= 0 && !hasTargetWallet_) sync_.setLocalCash(live);

    if (!sync_.sendCashTransfer(amount, now, &deny)) {
        if (notify) {
            notify(std::string(ui("Cash transfer failed: ", "Geld-Transfer fehlgeschlagen: ")) + economyDenyName(deny, uiGerman()), true, 2);
        }
        return false;
    }
    if (notify) {
        notify("$" + std::to_string(amount) + ui(" sent to partner", " an Partner gesendet"), true, 1);
    }
    return true;
}

void EconomyController::onPickupCashGrant(uint32_t /*itemHash*/, uint32_t amount, Vec3 /*pos*/, uint32_t now) {
    if (!cfg_.enabled || !cfg_.cashTransfers || amount == 0) return;
    creditLocalCash(static_cast<int64_t>(amount), CashGrantSource::Pickup, now);
}

void EconomyController::creditLocalCash(int64_t delta, CashGrantSource /*source*/, uint32_t /*now*/) {
    if (!cfg_.enabled || delta == 0) return;
    const int64_t next = std::clamp<int64_t>(sync_.localCash() + delta, 0, kMaxWalletCash);
    sync_.setLocalCash(next);
    if (hasTargetWallet_) {
        targetWalletCash_ = std::clamp<int64_t>(targetWalletCash_ + delta, 0, kMaxWalletCash);
    } else {
        pendingCashDelta_ += delta;
    }
}

// ---- S7.6 Property & Garage Actions ----------------------------------------------------------------------------

bool EconomyController::registerCurrentProperty(PropertyKind kind, const std::string& label, uint32_t now,
                                                const NotifyFn& notify) {
    if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;

    const Vec3 pos = posOf(me);
    int32_t interiorId = 0;
    uint32_t roomKey = 0;
    if (nativeExists(kGetInteriorFromEntity)) {
        interiorId = lh::invoke<int>(kGetInteriorFromEntity, me);
        if (nativeExists(kIsValidInterior) && lh::invoke<BOOL>(kIsValidInterior, interiorId) == FALSE) {
            interiorId = 0;
        }
    }
    if (interiorId > 0 && nativeExists(kGetRoomKeyFromEntity)) {
        roomKey = lh::invoke<uint32_t>(kGetRoomKeyFromEntity, me);
    }

    PropertyRecord pr{};
    pr.propertyId = EconomySync::makePropertyId(interiorId, pos);
    pr.kind = kind;
    pr.interiorId = interiorId;
    pr.roomKey = roomKey;
    pr.entrancePos = pos;
    pr.access = cfg_.propertyAccess;
    pr.owner = host_ ? PropertyOwnerRole::Host : PropertyOwnerRole::Guest;
    pr.flags = kPropFlagUnlocked | (kind == PropertyKind::Garage ? kPropFlagHasGarage : 0);
    pr.name = label.empty() ? std::string(propertyKindName(kind, true)) : label;

    const bool ok = sync_.registerProperty(pr, now);
    if (ok && notify) {
        notify(std::string(propertyKindName(kind, uiGerman())) + ui(" registered & shared", " registriert & geteilt"), true, 1);
    }
    return ok;
}

bool EconomyController::sendPropertyInvite(uint32_t now, const NotifyFn& notify) {
    if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
    if (sync_.properties().empty()) {
        // Automatically register current spot as Safehouse before inviting.
        registerCurrentProperty(PropertyKind::Safehouse, "Koop-Unterkunft", now);
    }
    EconomyDenyReason deny = EconomyDenyReason::None;
    const uint32_t targetId = sync_.properties().empty() ? 0u : sync_.properties().back().propertyId;
    if (!sync_.sendPropertyInvite(targetId, now, &deny)) {
        if (notify) notify(std::string(ui("Invite failed: ", "Einladung fehlgeschlagen: ")) + economyDenyName(deny, uiGerman()), true, 2);
        return false;
    }
    if (notify) notify(ui("Partner invited to safehouse/garage", "Partner in Unterkunft/Garage eingeladen"), true, 1);
    return true;
}

void EconomyController::applyAcceptedInviteTeleport(const PropertyRecord& prop, Entity me) {
    if (!exists(me)) return;
    STREAMING::REQUEST_COLLISION_AT_COORD(toGame(prop.entrancePos));
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, toGame(prop.entrancePos), FALSE, FALSE, FALSE, -1.f);
}

bool EconomyController::replyPropertyInvite(bool accept, uint32_t now, const NotifyFn& notify) {
    PropertyRecord acceptedProp{};
    if (!sync_.replyPropertyInvite(accept, now, &acceptedProp)) return false;
    if (accept) {
        applyAcceptedInviteTeleport(acceptedProp, activeLocalPed());
        if (notify) notify(ui("Invite accepted: ", "Einladung angenommen: ") + acceptedProp.name, true, 1);
    } else if (notify) {
        notify(ui("Property invite declined", "Immobilien-Einladung abgelehnt"), true, 0);
    }
    return true;
}

bool EconomyController::saveCurrentVehicleToGarage(uint8_t slotIndex, uint32_t /*now*/, const NotifyFn& notify) {
    if (!cfg_.enabled || !cfg_.propertiesEnabled || slotIndex >= kMaxGarageSlots) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    const Entity veh = PED::GET_VEHICLE_PED_IS_IN(me, FALSE);
    if (!exists(veh)) {
        if (notify) notify(ui("Sit in a vehicle to save it", "Zum Speichern im Fahrzeug sitzen"), true, 2);
        return false;
    }

    GarageVehicleSlot slot{};
    slot.slotIndex = slotIndex;
    slot.modelHash = modelOf(veh);
    slot.plate = "LUZ0" + std::to_string(slotIndex + 1);
    slot.propertyId = sync_.properties().empty() ? 0u : sync_.properties().back().propertyId;
    slot.label = "Garage #" + std::to_string(slotIndex + 1);
    const bool ok = sync_.setGarageVehicle(slot);
    if (ok && notify) {
        notify(ui("Vehicle saved to garage slot ", "Fahrzeug in Garagen-Slot ") + std::to_string(slotIndex + 1) +
                   ui("", " gespeichert"), true, 1);
    }
    return ok;
}

// ---- S7.7 Inventory Actions (Verified Safe Effects Only) -------------------------------------------------------

bool EconomyController::useLocalItem(ItemKind kind, uint32_t /*now*/, const NotifyFn& notify) {
    if (!cfg_.enabled || !cfg_.inventoryEnabled) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;

    const auto* entry = itemCatalogEntry(kind);
    if (!entry) return false;
    if (!sync_.consumeLocalItem(kind, entry->itemHash, 1)) {
        if (notify) notify(uiGerman() ? std::string("Kein ") + entry->nameDe + " im Inventar"
                                       : std::string("No ") + entry->nameEn + " in inventory", true, 2);
        return false;
    }

    if (entry->healHp > 0) {
        const int curHp = ENTITY::GET_ENTITY_HEALTH(me);
        const int maxHp = std::max(curHp, ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE));
        const int nextHp = std::min(maxHp, curHp + entry->healHp);
        ENTITY::SET_ENTITY_HEALTH(me, nextHp, Entity{}, FALSE, FALSE);
    }
    if (entry->armorPct > 0) {
        // Verified GTA VI body-part armor zones (NOT GTA V SET_PED_ARMOUR timer!).
        ArmourZones zones = readArmourZones(me);
        const float factor = static_cast<float>(entry->armorPct) / 100.f;
        for (size_t i = 0; i < kArmourZones; ++i) {
            const float target = zones.max[i] > 0.f ? zones.max[i] * factor : 100.f * factor;
            if (zones.cur[i] < target) zones.cur[i] = target;
        }
        applyArmourZones(me, zones);
    }
    if (entry->ammoBonus > 0) {
        const Hash curWep = WEAPON::GET_SELECTED_PED_WEAPON(me);
        if (curWep != 0) {
            const uint32_t ammoType = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(me, curWep);
            if (ammoType != 0) {
                const int32_t curAmmo = std::max<int32_t>(0, WEAPON::GET_PED_AMMO_BY_TYPE(me, ammoType));
                WEAPON::SET_PED_AMMO_BY_TYPE(me, ammoType, curAmmo + entry->ammoBonus, 0xE4DF46D5u);
            }
        }
    }

    if (notify) notify(std::string(uiGerman() ? entry->nameDe : entry->nameEn) + ui(" used", " verwendet"), true, 1);
    return true;
}

bool EconomyController::giveItemToPartner(ItemKind kind, uint16_t qty, uint32_t now, const NotifyFn& notify) {
    const Entity me = activeLocalPed();
    const Vec3 pos = exists(me) ? posOf(me) : Vec3{};
    EconomyDenyReason deny = EconomyDenyReason::None;
    if (!sync_.sendItemTransfer(kind, defaultItemHash(kind), qty, ItemTransferMode::GiveDirect, pos, now, &deny)) {
        if (notify) notify(std::string(ui("Item handover failed: ", "Item-Übergabe fehlgeschlagen: ")) + economyDenyName(deny, uiGerman()), true, 2);
        return false;
    }
    if (notify) {
        notify(std::to_string(qty) + "x " + itemKindName(kind, uiGerman()) + ui(" given to partner", " an Partner gegeben"), true, 1);
    }
    return true;
}

// ---- Events & Per-Tick Loop (< 0.1 ms, 1 Hz Polled) ------------------------------------------------------------

bool EconomyController::onEvent(const EconomyEvent& ev, uint32_t now, const NotifyFn& notify) {
    PropertyRecord acceptedInvite{};
    const bool ok = sync_.onEvent(ev, now, &acceptedInvite);
    if (notify) {
        if (ev.op == EconomyOp::CashTransfer && ok) {
            notify(ui("Partner sent you $", "Partner hat dir $") + std::to_string(ev.amount) + ui("", " gesendet"), true, 1);
        } else if (ev.op == EconomyOp::CashGrant && ok) {
            notify(ui("Co-op loot received: +$", "Koop-Beute erhalten: +$") + std::to_string(ev.amount), true, 1);
        } else if (ev.op == EconomyOp::PropertyInvite && ok) {
            notify(ui("Property invite: ", "Immobilien-Einladung: ") + ev.propertyName + ui(" (F4 to answer)", " (F4 annehmen)"), true, 0);
        } else if (ev.op == EconomyOp::ItemTransfer && ok) {
            notify(ui("Received from partner: ", "Vom Partner erhalten: ") + std::to_string(ev.quantity) + "x " +
                       itemKindName(ev.itemKind, uiGerman()),
                   true, 1);
        }
    }
    return ok;
}

void EconomyController::pollLocalState(Entity me, uint32_t now) {
    if (!exists(me)) return;
    if (nextPollAt_ != 0 && timeDiff(now, nextPollAt_) < 0) return;
    nextPollAt_ = now + 1000;  // 1 Hz max (OV-16 frame budget)

    // Read live wallet cash when no pending write is in flight.
    if (!hasTargetWallet_ && pendingCashDelta_ == 0) {
        const int64_t liveCash = readWalletCash(me);
        if (liveCash >= 0) sync_.setLocalCash(liveCash);
    }

    // Track current interior for S7.6 safehouse/garage detection.
    if (cfg_.propertiesEnabled && nativeExists(kGetInteriorFromEntity)) {
        int32_t id = lh::invoke<int>(kGetInteriorFromEntity, me);
        if (nativeExists(kIsValidInterior) && lh::invoke<BOOL>(kIsValidInterior, id) == FALSE) id = 0;
        currentInteriorId_ = id;
        currentRoomKey_ = (id > 0 && nativeExists(kGetRoomKeyFromEntity))
                            ? lh::invoke<uint32_t>(kGetRoomKeyFromEntity, me)
                            : 0u;
    }
}

void EconomyController::tick(Link& link, uint32_t now, bool connected, bool suspended, const NotifyFn& /*notify*/) {
    if (!cfg_.enabled) return;
    const Entity me = activeLocalPed();

    sync_.tick(now);

    // Drain any cash deltas from core into the non-blocking LuzHook::setStoryCash bridge.
    for (const auto& req : sync_.drainCashDeltas()) {
        if (hasTargetWallet_) {
            targetWalletCash_ = std::clamp<int64_t>(targetWalletCash_ + req.delta, 0, kMaxWalletCash);
        } else {
            pendingCashDelta_ += req.delta;
        }
    }

    if (!suspended) {
        flushWalletTarget(me, now);
        pollLocalState(me, now);
    }

    if (connected) {
        if (nextDigestAt_ == 0 || timeDiff(now, nextDigestAt_) >= 0) {
            nextDigestAt_ = now + 5000;  // 0.2 Hz profile digest heartbeat
            sync_.queueProfileDigest(now);
        }
        for (const auto& ev : sync_.drainOutgoing()) {
            link.post(encodeEvent(ev));
        }
    }

    // Periodic Guest/Host profile autosave (every 15 s when dirty).
    if (sync_.profileDirty() && (nextAutoSaveAt_ == 0 || timeDiff(now, nextAutoSaveAt_) >= 0)) {
        nextAutoSaveAt_ = now + 15000;
        if (saveProfileToDisk()) sync_.clearProfileDirty();
    }
}

void EconomyController::tickIdle(uint32_t now) {
    // Finish restoring Guest single-player cash if setStoryCash returned 2 during onLeave().
    if (!sessionActive_ && hasTargetWallet_) {
        flushWalletTarget(activeLocalPed(), now);
    }
}

EconomyController::Info EconomyController::info() const {
    Info out{};
    out.config = cfg_;
    out.stats = sync_.stats();
    out.cashSdkAvailable = cashSdkAvailable();
    out.guestProfileLoaded = guestProfileLoaded_;
    out.spCashBackedUp = spCashBackedUp_;
    out.spBackupCash = spBackupCash_;
    out.pendingCashDelta = pendingCashDelta_;
    out.currentInteriorId = currentInteriorId_;
    out.pendingInvite = sync_.pendingInvite();
    out.profileFile = narrowUtf8(activeProfilePath_);
    return out;
}

}  // namespace luzlink::game
