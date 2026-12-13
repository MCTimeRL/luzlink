#include "luzlink/shops.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "luzlink/interp.h"
#include "luzlink/wire.h"

namespace luzlink {

namespace {

bool finitePos(Vec3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) &&
           std::fabs(p.x) <= kWorldLimit && std::fabs(p.y) <= kWorldLimit && std::fabs(p.z) <= kWorldLimit;
}

int32_t quantPos(float v) {
    if (!std::isfinite(v)) return 0;
    return static_cast<int32_t>(std::clamp(std::round(static_cast<double>(v) / kPosStep), -2147483647.0, 2147483647.0));
}

std::string sanitizeIniLine(const std::string& s, size_t maxLen) {
    std::string out;
    out.reserve(std::min(s.size(), maxLen));
    for (unsigned char c : s) {
        if (out.size() >= maxLen) break;
        if (c == '\r' || c == '\n' || c == '=' || c == '[' || c == ']') continue;
        if (c >= 0x20) out.push_back(static_cast<char>(c));
    }
    return out;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

}  // namespace

const char* shopOpName(ShopOp op) {
    switch (op) {
    case ShopOp::ShopState: return "ShopState";
    case ShopOp::ShopPurchase: return "ShopPurchase";
    case ShopOp::WorkshopState: return "WorkshopState";
    case ShopOp::WorkshopService: return "WorkshopService";
    case ShopOp::SafehousePresence: return "SafehousePresence";
    case ShopOp::SafehouseInvite: return "SafehouseInvite";
    case ShopOp::SleepAsk: return "SleepAsk";
    case ShopOp::SleepCancel: return "SleepCancel";
    case ShopOp::SleepCommit: return "SleepCommit";
    case ShopOp::GarageRecall: return "GarageRecall";
    default: return "?";
    }
}

const char* shopKindName(ShopKind k, bool german) {
    switch (k) {
    case ShopKind::Clothing: return german ? "Kleidungsladen" : "Clothing shop";
    case ShopKind::Barber: return german ? "Friseur / Tattoo" : "Barber / Tattoo";
    case ShopKind::Weapon: return german ? "Waffenladen" : "Weapon shop";
    case ShopKind::Convenience: return german ? "Kiosk / Laden" : "Convenience store";
    default: return german ? "Laden" : "Shop";
    }
}

const char* workshopServiceName(WorkshopServiceKind k, bool german) {
    switch (k) {
    case WorkshopServiceKind::Repair: return german ? "Reparatur" : "Repair";
    case WorkshopServiceKind::Wash: return german ? "Wäsche" : "Wash";
    case WorkshopServiceKind::Tune: return german ? "Tuning" : "Tuning";
    default: return german ? "Keine" : "None";
    }
}

std::vector<uint8_t> encodeEvent(const WeaponModsEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Economy));
    w.u8(kShopOpWeaponMods);
    w.u8(static_cast<uint8_t>(e.flags & kWepModFlagValidMask));
    w.u32(e.seq);
    w.u32(e.weaponHash);
    w.u8(e.tintIndex);
    const size_t n = std::min<size_t>(e.components.size(), kMaxWeaponComponents);
    w.u8(static_cast<uint8_t>(n));
    for (size_t i = 0; i < n; ++i) w.u32(e.components[i]);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, WeaponModsEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Economy)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    const uint8_t flags = r.u8();
    const uint32_t seq = r.u32();
    const uint32_t weaponHash = r.u32();
    const uint8_t tintIndex = r.u8();
    const uint8_t count = r.u8();
    if (!r.ok()) return false;
    if (opRaw != kShopOpWeaponMods) return false;
    if ((flags & ~kWepModFlagValidMask) != 0) return false;
    if (count > kMaxWeaponComponents) return false;
    if (weaponHash == 0 && count > 0) return false;
    std::vector<uint32_t> comps;
    comps.reserve(count);
    for (uint8_t i = 0; i < count; ++i) {
        const uint32_t h = r.u32();
        if (!r.ok() || h == 0) return false;
        comps.push_back(h);
    }
    if (!r.ok() || !r.atEnd()) return false;
    out.flags = flags;
    out.seq = seq;
    out.weaponHash = weaponHash;
    out.tintIndex = tintIndex;
    out.components = std::move(comps);
    return true;
}

std::vector<uint8_t> encodeEvent(const ShopEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Economy));
    w.u8(static_cast<uint8_t>(e.op));
    w.u8(static_cast<uint8_t>(e.flags & kShopFlagValidMask));
    w.u32(e.seq);
    w.u32(e.interiorId);
    w.u32(e.itemHash);
    w.u16(e.targetNetId);
    w.i32(std::clamp(e.amount, 0, kMaxShopAmount));
    w.u8(e.kind);
    w.u8(e.param);
    w.i32(quantPos(e.pos.x));
    w.i32(quantPos(e.pos.y));
    w.i32(quantPos(e.pos.z));
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, ShopEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Economy)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    const uint8_t flags = r.u8();
    const uint32_t seq = r.u32();
    const uint32_t interiorId = r.u32();
    const uint32_t itemHash = r.u32();
    const NetId targetNetId = r.u16();
    const int32_t amount = r.i32();
    const uint8_t kind = r.u8();
    const uint8_t param = r.u8();
    const Vec3 pos{r.i32() * kPosStep, r.i32() * kPosStep, r.i32() * kPosStep};
    if (!r.ok() || !r.atEnd()) return false;

    if (opRaw < kShopOpMin || opRaw > kShopOpMax) return false;
    if ((flags & ~kShopFlagValidMask) != 0) return false;
    if (amount < 0 || amount > kMaxShopAmount) return false;
    if (!finitePos(pos)) return false;

    const auto op = static_cast<ShopOp>(opRaw);
    if (op == ShopOp::ShopState || op == ShopOp::ShopPurchase) {
        if (kind > static_cast<uint8_t>(ShopKind::Convenience)) return false;
    } else if (op == ShopOp::WorkshopService) {
        if (kind == 0 || kind > static_cast<uint8_t>(WorkshopServiceKind::Tune)) return false;
    } else if (op == ShopOp::SleepAsk || op == ShopOp::SleepCommit) {
        if (param == 0 || param > kMaxSleepHours) return false;
    } else if (op == ShopOp::GarageRecall) {
        if (param >= kShopGarageSlots) return false;
    }

    out.op = op;
    out.flags = flags;
    out.seq = seq;
    out.interiorId = interiorId;
    out.itemHash = itemHash;
    out.targetNetId = targetNetId;
    out.amount = amount;
    out.kind = kind;
    out.param = param;
    out.pos = pos;
    return true;
}

std::string serializeGarageIni(const std::array<GarageSlot, kShopGarageSlots>& slots) {
    std::string out = "; LuzLink S7.6 4-slot personal garage (full S4.4 vehicle mod items)\n";
    for (size_t i = 0; i < kShopGarageSlots; ++i) {
        const auto& s = slots[i];
        out += "[slot" + std::to_string(i) + "]\n";
        if (!s.occupied || s.model == 0) {
            out += "occupied=0\n";
            continue;
        }
        char buf[64];
        out += "occupied=1\n";
        std::snprintf(buf, sizeof(buf), "model=0x%016llX\n", static_cast<unsigned long long>(s.model));
        out += buf;
        std::snprintf(buf, sizeof(buf), "base_item=0x%08X\n", s.baseItem);
        out += buf;
        std::snprintf(buf, sizeof(buf), "preset=0x%08X\n", s.presetHash);
        out += buf;
        out += "dirt=" + std::to_string(unsigned(s.dirt)) + "\n";
        out += "tint=" + std::to_string(unsigned(s.windowTint)) + "\n";
        out += "plate=" + sanitizeIniLine(s.plateText, 8) + "\n";
        out += "label=" + sanitizeIniLine(s.label, 32) + "\n";
        std::string mods;
        const size_t n = std::min<size_t>(s.modItems.size(), 64);
        for (size_t m = 0; m < n; ++m) {
            if (m) mods += ",";
            std::snprintf(buf, sizeof(buf), "0x%08X", s.modItems[m]);
            mods += buf;
        }
        out += "mods=" + mods + "\n";
    }
    return out;
}

bool parseGarageIni(const std::string& text, std::array<GarageSlot, kShopGarageSlots>& out) {
    out = {};
    std::istringstream iss(text);
    std::string line;
    int curSlot = -1;
    bool sawAny = false;
    while (std::getline(iss, line)) {
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            const std::string sec = line.substr(1, line.size() - 2);
            curSlot = -1;
            if (sec.size() == 5 && sec.rfind("slot", 0) == 0 && sec[4] >= '0' && sec[4] < '0' + int(kShopGarageSlots)) {
                curSlot = sec[4] - '0';
                sawAny = true;
            }
            continue;
        }
        if (curSlot < 0) continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string val = trim(line.substr(eq + 1));
        GarageSlot& s = out[static_cast<size_t>(curSlot)];
        if (key == "occupied") s.occupied = (std::atoi(val.c_str()) != 0);
        else if (key == "model") s.model = std::strtoull(val.c_str(), nullptr, 0);
        else if (key == "base_item") s.baseItem = static_cast<uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
        else if (key == "preset") s.presetHash = static_cast<uint32_t>(std::strtoul(val.c_str(), nullptr, 0));
        else if (key == "dirt") s.dirt = static_cast<uint8_t>(std::clamp(std::atoi(val.c_str()), 0, 255));
        else if (key == "tint") s.windowTint = static_cast<uint8_t>(std::clamp(std::atoi(val.c_str()), 0, 255));
        else if (key == "plate") s.plateText = sanitizeIniLine(val, 8);
        else if (key == "label") s.label = sanitizeIniLine(val, 32);
        else if (key == "mods") {
            s.modItems.clear();
            std::istringstream ms(val);
            std::string tok;
            while (std::getline(ms, tok, ',') && s.modItems.size() < 64) {
                tok = trim(tok);
                if (tok.empty()) continue;
                const uint32_t h = static_cast<uint32_t>(std::strtoul(tok.c_str(), nullptr, 0));
                if (h != 0) s.modItems.push_back(h);
            }
        }
    }
    for (auto& s : out) {
        if (!s.occupied || s.model == 0) s = GarageSlot{};
    }
    return sawAny;
}

void ShopSync::reset(bool host, uint32_t now) {
    (void)now;
    host_ = host;
    stats_ = ShopStats{};
    stats_.host = host;
    pending_ = ShopDrain{};
    nextSeq_ = 1;
    lastSeqIn_ = 0;
    haveSeqIn_ = false;
    lastShopStateSentAt_ = 0;
    lastShopInterior_ = 0;
    lastPurchaseAt_ = 0;
    haveLocalWeaponMods_ = false;
    localWeaponMods_ = {};
    lastWeaponModSeqIn_ = 0;
    haveWeaponModSeqIn_ = false;
    hasPeerWeaponMods_ = false;
    peerWeaponMods_ = {};
    lastWorkshopSentAt_ = 0;
    lastServiceAt_ = 0;
    lastSafehouseSentAt_ = 0;
    lastSafehouseRoom_ = 0;
    inviteReceivedAt_ = 0;
    sleepAskedAt_ = 0;
    peerSleepAskedAt_ = 0;
}

bool ShopSync::canAfford(int32_t cost, int64_t walletCash) const {
    if (cost <= 0) return true;
    if (!cfg_.realCash || walletCash < 0) return true;
    return walletCash >= cost;
}

void ShopSync::queueOut(ShopEvent ev) {
    ev.seq = nextSeq_++;
    pending_.outgoing.push_back(ev);
    stats_.eventsSent++;
}

void ShopSync::updateLocalShop(bool inShop, bool busy, ShopKind kind, uint32_t interiorId, Vec3 pos, uint32_t now) {
    if (!cfg_.shopsEnabled || !finitePos(pos)) return;
    const bool changed = (inShop != stats_.localInShop) || (busy != stats_.localShopBusy) ||
                         (kind != stats_.localShopKind) || (interiorId != lastShopInterior_);
    if (!changed && lastShopStateSentAt_ && timeDiff(now, lastShopStateSentAt_) < 1500) return;
    if (!changed && !inShop) return;

    stats_.localInShop = inShop;
    stats_.localShopBusy = inShop && busy;
    stats_.localShopKind = kind;
    lastShopInterior_ = interiorId;
    lastShopStateSentAt_ = now ? now : 1;

    ShopEvent ev;
    ev.op = ShopOp::ShopState;
    ev.flags = static_cast<uint8_t>((inShop ? kShopFlagActive : 0u) | (stats_.localShopBusy ? kShopFlagMenuBusy : 0u));
    ev.interiorId = interiorId;
    ev.kind = static_cast<uint8_t>(kind);
    ev.pos = pos;
    queueOut(ev);
}

bool ShopSync::recordLocalPurchase(ShopKind kind, uint32_t itemHash, int32_t cost, bool fallback, bool paidRealCash,
                                   Vec3 pos, uint32_t now) {
    if (!cfg_.shopsEnabled || !finitePos(pos)) return false;
    if (lastPurchaseAt_ && timeDiff(now, lastPurchaseAt_) < static_cast<int32_t>(cfg_.serviceCooldownMs)) return false;
    lastPurchaseAt_ = now ? now : 1;

    const int32_t clamped = std::clamp(cost, 0, kMaxShopAmount);
    stats_.purchasesLocal++;
    stats_.totalSpentLocal += clamped;

    ShopEvent ev;
    ev.op = ShopOp::ShopPurchase;
    ev.flags = static_cast<uint8_t>((fallback ? kShopFlagFallback : 0u) | (paidRealCash ? kShopFlagPaidCash : 0u) |
                                    ((kind == ShopKind::Clothing || kind == ShopKind::Barber) ? kShopFlagRefreshLook : 0u));
    ev.interiorId = lastShopInterior_;
    ev.itemHash = itemHash;
    ev.amount = clamped;
    ev.kind = static_cast<uint8_t>(kind);
    ev.pos = pos;
    queueOut(ev);

    if (kind == ShopKind::Clothing || kind == ShopKind::Barber) pending_.triggerAppearanceRefresh = true;
    return true;
}

bool ShopSync::updateLocalWeaponMods(uint32_t weaponHash, uint8_t tintIndex, const std::vector<uint32_t>& components,
                                     bool flashlightOn, bool silenced, uint32_t now) {
    (void)now;
    if (!cfg_.weaponModsEnabled) return false;
    WeaponModsEvent snap;
    snap.weaponHash = weaponHash;
    snap.tintIndex = tintIndex;
    snap.flags = static_cast<uint8_t>((flashlightOn ? kWepModFlagFlashlight : 0u) |
                                      (silenced ? kWepModFlagSilenced : 0u));
    if (weaponHash != 0) {
        for (uint32_t h : components) {
            if (h != 0 && snap.components.size() < kMaxWeaponComponents) snap.components.push_back(h);
        }
        std::sort(snap.components.begin(), snap.components.end());
        snap.components.erase(std::unique(snap.components.begin(), snap.components.end()), snap.components.end());
    }

    const bool same = haveLocalWeaponMods_ && snap.weaponHash == localWeaponMods_.weaponHash &&
                      snap.tintIndex == localWeaponMods_.tintIndex && snap.flags == localWeaponMods_.flags &&
                      snap.components == localWeaponMods_.components;
    if (same) return false;

    snap.seq = nextSeq_++;
    localWeaponMods_ = snap;
    haveLocalWeaponMods_ = true;
    stats_.localWeaponHash = snap.weaponHash;
    stats_.localWeaponCompCount = static_cast<uint8_t>(snap.components.size());
    stats_.localWeaponFlashlight = flashlightOn;
    stats_.localWeaponSilenced = silenced;
    stats_.weaponModsSent++;
    stats_.eventsSent++;
    pending_.outgoingWeaponMods.push_back(std::move(snap));
    return true;
}

bool ShopSync::onWeaponModsEvent(const WeaponModsEvent& ev, uint32_t now) {
    (void)now;
    if (!cfg_.weaponModsEnabled) return false;
    if (haveWeaponModSeqIn_ && timeDiff(ev.seq, lastWeaponModSeqIn_) <= 0) return false;
    lastWeaponModSeqIn_ = ev.seq;
    haveWeaponModSeqIn_ = true;
    hasPeerWeaponMods_ = true;
    peerWeaponMods_ = ev;
    stats_.peerWeaponHash = ev.weaponHash;
    stats_.peerWeaponCompCount = static_cast<uint8_t>(ev.components.size());
    stats_.peerWeaponFlashlight = (ev.flags & kWepModFlagFlashlight) != 0;
    stats_.peerWeaponSilenced = (ev.flags & kWepModFlagSilenced) != 0;
    stats_.weaponModsRecv++;
    stats_.eventsRecv++;
    pending_.applyPeerWeaponMods = true;
    pending_.peerWeaponMods = ev;
    return true;
}

void ShopSync::updateLocalWorkshop(bool inWorkshop, NetId vehNetId, uint32_t interiorId, Vec3 pos, uint32_t now) {
    if (!cfg_.workshopsEnabled || !finitePos(pos)) return;
    const bool changed = (inWorkshop != stats_.localInWorkshop) || (inWorkshop && vehNetId != stats_.workshopVehId);
    if (!changed && lastWorkshopSentAt_ && timeDiff(now, lastWorkshopSentAt_) < 1500) return;
    if (!changed && !inWorkshop) return;

    stats_.localInWorkshop = inWorkshop;
    if (inWorkshop) stats_.workshopVehId = vehNetId;
    else if (!stats_.peerInWorkshop) stats_.workshopVehId = 0;
    lastWorkshopSentAt_ = now ? now : 1;

    ShopEvent ev;
    ev.op = ShopOp::WorkshopState;
    ev.flags = static_cast<uint8_t>(inWorkshop ? (kShopFlagActive | kShopFlagPassengerSafe) : 0u);
    ev.interiorId = interiorId;
    ev.targetNetId = vehNetId;
    ev.pos = pos;
    queueOut(ev);
}

bool ShopSync::recordLocalWorkshopService(WorkshopServiceKind svc, NetId vehNetId, int32_t cost, bool fallback,
                                          bool paidRealCash, uint8_t param, Vec3 pos, uint32_t now) {
    if (!cfg_.workshopsEnabled || svc == WorkshopServiceKind::None || !finitePos(pos)) return false;
    if (lastServiceAt_ && timeDiff(now, lastServiceAt_) < static_cast<int32_t>(cfg_.serviceCooldownMs)) return false;
    lastServiceAt_ = now ? now : 1;

    const int32_t clamped = std::clamp(cost, 0, kMaxShopAmount);
    stats_.totalSpentLocal += clamped;
    if (svc == WorkshopServiceKind::Repair) stats_.workshopRepairs++;
    else if (svc == WorkshopServiceKind::Wash) stats_.workshopWashes++;
    else if (svc == WorkshopServiceKind::Tune) {
        stats_.workshopTunes++;
        pending_.triggerVehicleLookRefresh = true;
    }

    ShopEvent ev;
    ev.op = ShopOp::WorkshopService;
    ev.flags = static_cast<uint8_t>((fallback ? kShopFlagFallback : 0u) | (paidRealCash ? kShopFlagPaidCash : 0u) |
                                    (svc == WorkshopServiceKind::Tune ? kShopFlagRefreshLook : 0u));
    ev.targetNetId = vehNetId;
    ev.amount = clamped;
    ev.kind = static_cast<uint8_t>(svc);
    ev.param = param;
    ev.pos = pos;
    queueOut(ev);
    return true;
}

void ShopSync::updateLocalSafehouse(bool inSafehouse, uint32_t interiorId, uint32_t roomHash, Vec3 pos, uint32_t now) {
    if (!cfg_.safehousesEnabled || !finitePos(pos)) return;
    const uint32_t effId = inSafehouse ? interiorId : 0;
    const bool changed = (inSafehouse != stats_.localInSafehouse) || (effId != stats_.localSafehouseId) ||
                         (inSafehouse && roomHash != lastSafehouseRoom_);
    if (!changed && lastSafehouseSentAt_ && timeDiff(now, lastSafehouseSentAt_) < 2000) return;
    if (!changed && !inSafehouse) return;

    stats_.localInSafehouse = inSafehouse;
    stats_.localSafehouseId = effId;
    lastSafehouseRoom_ = roomHash;
    lastSafehouseSentAt_ = now ? now : 1;

    ShopEvent ev;
    ev.op = ShopOp::SafehousePresence;
    ev.flags = inSafehouse ? kShopFlagActive : 0u;
    ev.interiorId = effId;
    ev.itemHash = roomHash;
    ev.pos = pos;
    queueOut(ev);
}

bool ShopSync::sendSafehouseInvite(uint32_t interiorId, Vec3 pos, uint32_t now) {
    (void)now;
    if (!cfg_.safehousesEnabled || !finitePos(pos)) return false;
    stats_.safehouseInvitesSent++;
    ShopEvent ev;
    ev.op = ShopOp::SafehouseInvite;
    ev.flags = kShopFlagActive;
    ev.interiorId = interiorId;
    ev.pos = pos;
    queueOut(ev);
    return true;
}

bool ShopSync::consumeSafehouseInvite(Vec3& outPos, uint32_t& outInteriorId) {
    if (!stats_.safehouseInvitePending) return false;
    outPos = stats_.safehouseInvitePos;
    outInteriorId = stats_.safehouseInviteId;
    stats_.safehouseInvitePending = false;
    stats_.safehouseInviteId = 0;
    inviteReceivedAt_ = 0;
    return true;
}

bool ShopSync::askSleep(uint8_t hours, uint32_t now) {
    if (!cfg_.safehousesEnabled) return false;
    const uint8_t h = static_cast<uint8_t>(std::clamp<int>(hours, 1, kMaxSleepHours));
    stats_.sleepLocalAsked = true;
    stats_.sleepHours = h;
    sleepAskedAt_ = now ? now : 1;

    ShopEvent ev;
    ev.op = ShopOp::SleepAsk;
    ev.param = h;
    queueOut(ev);

    tryCommitSleep(now);
    return true;
}

void ShopSync::cancelSleep(uint32_t now) {
    if (!stats_.sleepLocalAsked) return;
    stats_.sleepLocalAsked = false;
    sleepAskedAt_ = 0;
    ShopEvent ev;
    ev.op = ShopOp::SleepCancel;
    queueOut(ev);
    (void)now;
}

bool ShopSync::noteGarageRecall(uint8_t slot, NetId vehNetId, uint64_t model64, Vec3 pos, uint32_t now) {
    if (!cfg_.safehousesEnabled || slot >= kShopGarageSlots || !finitePos(pos)) return false;
    stats_.garageRecalls++;
    ShopEvent ev;
    ev.op = ShopOp::GarageRecall;
    ev.targetNetId = vehNetId;
    ev.itemHash = static_cast<uint32_t>(model64 & 0xFFFFFFFFull);
    ev.param = slot;
    ev.pos = pos;
    queueOut(ev);
    (void)now;
    return true;
}

void ShopSync::tryCommitSleep(uint32_t now) {
    if (!host_ || !stats_.sleepLocalAsked || !stats_.sleepPeerAsked) return;
    const uint8_t hours = std::clamp<uint8_t>(stats_.sleepHours, 1, kMaxSleepHours);
    stats_.sleepLocalAsked = false;
    stats_.sleepPeerAsked = false;
    sleepAskedAt_ = 0;
    peerSleepAskedAt_ = 0;
    stats_.sleepsCompleted++;
    pending_.advanceClockHours = hours;
    pending_.noticeEn = "Both slept — clock advanced +" + std::to_string(hours) + " h";
    pending_.noticeDe = "Beide haben geschlafen — Uhr +" + std::to_string(hours) + " Std.";
    pending_.noticeTone = 1;

    ShopEvent ev;
    ev.op = ShopOp::SleepCommit;
    ev.param = hours;
    queueOut(ev);
    (void)now;
}

bool ShopSync::onEvent(const ShopEvent& ev, uint32_t now) {
    (void)now;
    if (haveSeqIn_ && timeDiff(ev.seq, lastSeqIn_) <= 0) return false;
    lastSeqIn_ = ev.seq;
    haveSeqIn_ = true;
    stats_.eventsRecv++;

    switch (ev.op) {
    case ShopOp::ShopState: {
        if (!cfg_.shopsEnabled) return false;
        const bool wasIn = stats_.peerInShop;
        stats_.peerInShop = (ev.flags & kShopFlagActive) != 0;
        stats_.peerShopBusy = stats_.peerInShop && (ev.flags & kShopFlagMenuBusy) != 0;
        stats_.peerShopKind = static_cast<ShopKind>(ev.kind);
        if (!wasIn && stats_.peerInShop) {
            pending_.noticeEn = std::string("Partner entered ") + shopKindName(stats_.peerShopKind, false);
            pending_.noticeDe = std::string("Partner betrat ") + shopKindName(stats_.peerShopKind, true);
            pending_.noticeTone = 0;
        }
        return true;
    }
    case ShopOp::ShopPurchase: {
        if (!cfg_.shopsEnabled) return false;
        stats_.purchasesPeer++;
        const auto sk = static_cast<ShopKind>(ev.kind);
        if (ev.flags & kShopFlagRefreshLook) pending_.triggerAppearanceRefresh = true;
        pending_.noticeEn = std::string("Partner shopped at ") + shopKindName(sk, false) +
                            (ev.amount > 0 ? (" ($" + std::to_string(ev.amount) + ")") : "");
        pending_.noticeDe = std::string("Partner kaufte ein (") + shopKindName(sk, true) +
                            (ev.amount > 0 ? (", $" + std::to_string(ev.amount) + ")") : ")");
        pending_.noticeTone = 0;
        return true;
    }
    case ShopOp::WorkshopState: {
        if (!cfg_.workshopsEnabled) return false;
        const bool wasIn = stats_.peerInWorkshop;
        stats_.peerInWorkshop = (ev.flags & kShopFlagActive) != 0;
        if (stats_.peerInWorkshop && ev.targetNetId != 0) stats_.workshopVehId = ev.targetNetId;
        else if (!stats_.localInWorkshop && !stats_.peerInWorkshop) stats_.workshopVehId = 0;
        if (!wasIn && stats_.peerInWorkshop) {
            pending_.noticeEn = "Partner entered a workshop — vehicle tuning live";
            pending_.noticeDe = "Partner in Werkstatt — Fahrzeug-Tuning live";
            pending_.noticeTone = 0;
        }
        return true;
    }
    case ShopOp::WorkshopService: {
        if (!cfg_.workshopsEnabled) return false;
        const auto svc = static_cast<WorkshopServiceKind>(ev.kind);
        if (svc == WorkshopServiceKind::Repair) stats_.workshopRepairs++;
        else if (svc == WorkshopServiceKind::Wash) stats_.workshopWashes++;
        else if (svc == WorkshopServiceKind::Tune) stats_.workshopTunes++;
        if (ev.targetNetId != 0) {
            pending_.workshopCommands.push_back({ev.targetNetId, svc, ev.param});
        }
        pending_.noticeEn = std::string("Partner vehicle service: ") + workshopServiceName(svc, false);
        pending_.noticeDe = std::string("Partner-Werkstatt: ") + workshopServiceName(svc, true);
        pending_.noticeTone = 1;
        return true;
    }
    case ShopOp::SafehousePresence: {
        if (!cfg_.safehousesEnabled) return false;
        stats_.peerInSafehouse = (ev.flags & kShopFlagActive) != 0;
        stats_.peerSafehouseId = stats_.peerInSafehouse ? ev.interiorId : 0;
        return true;
    }
    case ShopOp::SafehouseInvite: {
        if (!cfg_.safehousesEnabled) return false;
        stats_.safehouseInvitesRecv++;
        stats_.safehouseInvitePending = true;
        stats_.safehouseInviteId = ev.interiorId;
        stats_.safehouseInvitePos = ev.pos;
        inviteReceivedAt_ = now ? now : 1;
        pending_.noticeEn = "Partner invited you to their safehouse (F4 -> Join safehouse)";
        pending_.noticeDe = "Partner lädt dich in die Unterkunft ein (F4 -> Einladung annehmen)";
        pending_.noticeTone = 1;
        return true;
    }
    case ShopOp::SleepAsk: {
        if (!cfg_.safehousesEnabled) return false;
        stats_.sleepPeerAsked = true;
        stats_.sleepHours = ev.param;
        peerSleepAskedAt_ = now ? now : 1;
        if (host_ && stats_.sleepLocalAsked) {
            tryCommitSleep(now);
        } else {
            pending_.noticeEn = "Partner wants to sleep (+" + std::to_string(ev.param) + " h) — confirm in F4";
            pending_.noticeDe = "Partner möchte schlafen (+" + std::to_string(ev.param) + " Std.) — in F4 zustimmen";
            pending_.noticeTone = 0;
        }
        return true;
    }
    case ShopOp::SleepCancel: {
        if (!cfg_.safehousesEnabled) return false;
        stats_.sleepPeerAsked = false;
        peerSleepAskedAt_ = 0;
        return true;
    }
    case ShopOp::SleepCommit: {
        if (!cfg_.safehousesEnabled || host_) return false;
        stats_.sleepLocalAsked = false;
        stats_.sleepPeerAsked = false;
        sleepAskedAt_ = 0;
        peerSleepAskedAt_ = 0;
        stats_.sleepsCompleted++;
        pending_.noticeEn = "Both slept — host advanced clock +" + std::to_string(ev.param) + " h";
        pending_.noticeDe = "Beide haben geschlafen — Host stellt Uhr +" + std::to_string(ev.param) + " Std. vor";
        pending_.noticeTone = 1;
        return true;
    }
    case ShopOp::GarageRecall: {
        if (!cfg_.safehousesEnabled) return false;
        stats_.garageRecalls++;
        pending_.noticeEn = "Partner summoned garage vehicle #" + std::to_string(ev.param + 1);
        pending_.noticeDe = "Partner ruft Garagen-Fahrzeug #" + std::to_string(ev.param + 1);
        pending_.noticeTone = 0;
        return true;
    }
    default:
        return false;
    }
}

ShopDrain ShopSync::tick(uint32_t now) {
    if (stats_.safehouseInvitePending && inviteReceivedAt_ &&
        timeDiff(now, inviteReceivedAt_) >= static_cast<int32_t>(cfg_.inviteTimeoutMs)) {
        stats_.safehouseInvitePending = false;
        stats_.safehouseInviteId = 0;
        inviteReceivedAt_ = 0;
    }
    if (stats_.sleepLocalAsked && sleepAskedAt_ &&
        timeDiff(now, sleepAskedAt_) >= static_cast<int32_t>(cfg_.sleepTimeoutMs)) {
        stats_.sleepLocalAsked = false;
        sleepAskedAt_ = 0;
        ShopEvent cancel;
        cancel.op = ShopOp::SleepCancel;
        queueOut(cancel);
    }
    if (stats_.sleepPeerAsked && peerSleepAskedAt_ &&
        timeDiff(now, peerSleepAskedAt_) >= static_cast<int32_t>(cfg_.sleepTimeoutMs)) {
        stats_.sleepPeerAsked = false;
        peerSleepAskedAt_ = 0;
    }

    ShopDrain out = std::move(pending_);
    pending_ = ShopDrain{};
    return out;
}

ShopStats ShopSync::stats(uint32_t now) const {
    ShopStats s = stats_;
    s.sleepLeftMs = 0;
    if (now != 0) {
        if (s.sleepLocalAsked && sleepAskedAt_) {
            const int32_t elapsed = timeDiff(now, sleepAskedAt_);
            if (elapsed < static_cast<int32_t>(cfg_.sleepTimeoutMs))
                s.sleepLeftMs = cfg_.sleepTimeoutMs - static_cast<uint32_t>(std::max(0, elapsed));
        } else if (s.sleepPeerAsked && peerSleepAskedAt_) {
            const int32_t elapsed = timeDiff(now, peerSleepAskedAt_);
            if (elapsed < static_cast<int32_t>(cfg_.sleepTimeoutMs))
                s.sleepLeftMs = cfg_.sleepTimeoutMs - static_cast<uint32_t>(std::max(0, elapsed));
        }
    }
    return s;
}

}  // namespace luzlink
