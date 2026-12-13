#include "luzlink/economy.h"
#include "luzlink/interp.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace luzlink {
namespace {

constexpr ItemCatalogEntry kCatalog[] = {
    {ItemKind::Snack, 0x6F3A1101u, 20, 25, 0, 0, "Snack", "Snack"},
    {ItemKind::EnergyDrink, 0x6F3A1102u, 15, 15, 0, 0, "Energy Drink", "Energydrink"},
    {ItemKind::Medkit, 0x6F3A1103u, 10, 75, 0, 0, "Medkit", "Medkit"},
    {ItemKind::BodyArmorLight, 0x6F3A1104u, 5, 0, 50, 0, "Light Armor", "Leichte Weste"},
    {ItemKind::BodyArmorHeavy, 0x6F3A1105u, 5, 0, 100, 0, "Heavy Armor", "Schwere Weste"},
    {ItemKind::AmmoPack, 0x6F3A1106u, 10, 0, 0, 60, "Ammo Pack", "Munitionspaket"},
    {ItemKind::Lockpick, 0x6F3A1107u, 10, 0, 0, 0, "Lockpick", "Dietrich"},
    {ItemKind::Toolkit, 0x6F3A1108u, 5, 0, 0, 0, "Toolkit", "Werkzeugset"},
};

bool finiteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
           std::fabs(v.x) <= kWorldLimit && std::fabs(v.y) <= kWorldLimit && std::fabs(v.z) <= kWorldLimit;
}

int32_t quantPos(float v) {
    const double q = std::round(static_cast<double>(v) / kPosStep);
    return static_cast<int32_t>(std::clamp(q, -2147483647.0, 2147483647.0));
}

void writeVec3(Writer& w, const Vec3& v) {
    w.i32(quantPos(v.x));
    w.i32(quantPos(v.y));
    w.i32(quantPos(v.z));
}

bool readVec3(Reader& r, Vec3& out) {
    const float x = r.i32() * kPosStep;
    const float y = r.i32() * kPosStep;
    const float z = r.i32() * kPosStep;
    if (!r.ok()) return false;
    Vec3 v{x, y, z};
    if (!finiteVec3(v)) return false;
    out = v;
    return true;
}

void writeStringBounded(Writer& w, const std::string& s, size_t maxBytes) {
    const size_t n = std::min(s.size(), maxBytes);
    w.u8(static_cast<uint8_t>(n));
    for (size_t i = 0; i < n; i++) w.u8(static_cast<uint8_t>(s[i]));
}

bool readStringBounded(Reader& r, std::string& out, size_t maxBytes) {
    const uint8_t n = r.u8();
    if (!r.ok() || n > maxBytes) return false;
    out.resize(n);
    for (size_t i = 0; i < n; i++) out[i] = static_cast<char>(r.u8());
    return r.ok();
}

void writeProperty(Writer& w, const PropertyRecord& p) {
    w.u32(p.propertyId);
    w.u8(static_cast<uint8_t>(p.kind));
    w.i32(p.interiorId);
    w.u32(p.roomKey);
    writeVec3(w, p.entrancePos);
    w.u8(static_cast<uint8_t>(p.access));
    w.u8(static_cast<uint8_t>(p.owner));
    w.u8(p.flags);
    writeStringBounded(w, p.name, kMaxPropertyNameBytes);
}

bool readProperty(Reader& r, PropertyRecord& out) {
    PropertyRecord p{};
    p.propertyId = r.u32();
    const uint8_t kind = r.u8();
    p.interiorId = r.i32();
    p.roomKey = r.u32();
    if (!readVec3(r, p.entrancePos)) return false;
    const uint8_t access = r.u8();
    const uint8_t owner = r.u8();
    p.flags = r.u8();
    if (!readStringBounded(r, p.name, kMaxPropertyNameBytes)) return false;
    if (!r.ok()) return false;
    if (p.propertyId == 0 || kind > static_cast<uint8_t>(PropertyKind::Business) ||
        access > static_cast<uint8_t>(PropertyAccess::Private) ||
        owner > static_cast<uint8_t>(PropertyOwnerRole::Shared))
        return false;
    p.kind = static_cast<PropertyKind>(kind);
    p.access = static_cast<PropertyAccess>(access);
    p.owner = static_cast<PropertyOwnerRole>(owner);
    out = std::move(p);
    return true;
}

uint64_t fnvMix64(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ull;
    return h;
}

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (unsigned char c : s) {
        if (c == '\\') out += "\\\\";
        else if (c == '"') out += "\\\"";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c >= 0x20) out.push_back(static_cast<char>(c));
    }
    return out;
}

// Minimal recursive-descent JSON reader for CoopProfile (strict bounds, no exceptions).
class JsonScanner {
public:
    explicit JsonScanner(const std::string& src) : s_(src) {}

    void skipWs() {
        while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n'))
            ++pos_;
    }

    bool consume(char c) {
        skipWs();
        if (pos_ < s_.size() && s_[pos_] == c) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool peek(char c) {
        skipWs();
        return pos_ < s_.size() && s_[pos_] == c;
    }

    bool atEnd() {
        skipWs();
        return pos_ >= s_.size();
    }

    bool readString(std::string& out, size_t maxLen = 128) {
        skipWs();
        if (pos_ >= s_.size() || s_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < s_.size()) {
            char c = s_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= s_.size()) return false;
                char e = s_[pos_++];
                switch (e) {
                case '"': c = '"'; break;
                case '\\': c = '\\'; break;
                case '/': c = '/'; break;
                case 'n': c = '\n'; break;
                case 'r': c = '\r'; break;
                case 't': c = '\t'; break;
                default: return false;
                }
            }
            if (out.size() < maxLen) out.push_back(c);
        }
        return false;
    }

    bool readInt64(int64_t& out) {
        skipWs();
        if (pos_ >= s_.size()) return false;
        const char* start = s_.c_str() + pos_;
        char* end = nullptr;
        long long v = std::strtoll(start, &end, 10);
        if (end == start) return false;
        pos_ = static_cast<size_t>(end - s_.c_str());
        out = static_cast<int64_t>(v);
        return true;
    }

    bool readUint64(uint64_t& out) {
        skipWs();
        if (pos_ >= s_.size() || s_[pos_] == '-') return false;
        const char* start = s_.c_str() + pos_;
        char* end = nullptr;
        unsigned long long v = std::strtoull(start, &end, 10);
        if (end == start) return false;
        pos_ = static_cast<size_t>(end - s_.c_str());
        out = static_cast<uint64_t>(v);
        return true;
    }

    bool readDouble(double& out) {
        skipWs();
        if (pos_ >= s_.size()) return false;
        const char* start = s_.c_str() + pos_;
        char* end = nullptr;
        double v = std::strtod(start, &end);
        if (end == start || !std::isfinite(v)) return false;
        pos_ = static_cast<size_t>(end - s_.c_str());
        out = v;
        return true;
    }

    bool skipValue(int depth = 0) {
        if (depth > 8) return false;
        skipWs();
        if (pos_ >= s_.size()) return false;
        const char c = s_[pos_];
        if (c == '"') {
            std::string tmp;
            return readString(tmp, 256);
        }
        if (c == '{') {
            ++pos_;
            if (consume('}')) return true;
            for (int guard = 0; guard < 128; ++guard) {
                std::string k;
                if (!readString(k) || !consume(':') || !skipValue(depth + 1)) return false;
                if (consume('}')) return true;
                if (!consume(',')) return false;
            }
            return false;
        }
        if (c == '[') {
            ++pos_;
            if (consume(']')) return true;
            for (int guard = 0; guard < 128; ++guard) {
                if (!skipValue(depth + 1)) return false;
                if (consume(']')) return true;
                if (!consume(',')) return false;
            }
            return false;
        }
        if (s_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            return true;
        }
        if (s_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            return true;
        }
        if (s_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            return true;
        }
        double d = 0;
        return readDouble(d);
    }

private:
    const std::string& s_;
    size_t pos_ = 0;
};

}  // namespace

// ---- Catalog & Labels ------------------------------------------------------------------------------------------

const ItemCatalogEntry* itemCatalogEntry(ItemKind kind) {
    for (const auto& e : kCatalog) {
        if (e.kind == kind) return &e;
    }
    return nullptr;
}

const ItemCatalogEntry* itemCatalogByHash(uint32_t itemHash) {
    for (const auto& e : kCatalog) {
        if (e.itemHash == itemHash) return &e;
    }
    return nullptr;
}

uint32_t defaultItemHash(ItemKind kind) {
    if (const auto* e = itemCatalogEntry(kind)) return e->itemHash;
    return 0;
}

const char* itemKindName(ItemKind kind, bool german) {
    if (const auto* e = itemCatalogEntry(kind)) return german ? e->nameDe : e->nameEn;
    return german ? "Spezial-Item" : "Custom Item";
}

const char* propertyKindName(PropertyKind kind, bool german) {
    switch (kind) {
    case PropertyKind::Safehouse: return german ? "Unterkunft" : "Safehouse";
    case PropertyKind::Garage: return "Garage";
    case PropertyKind::Apartment: return german ? "Apartment" : "Apartment";
    case PropertyKind::Business: return german ? "Immobilie" : "Business";
    default: return "?";
    }
}

const char* propertyAccessName(PropertyAccess access, bool german) {
    switch (access) {
    case PropertyAccess::Everyone: return german ? "Alle" : "Everyone";
    case PropertyAccess::InviteOnly: return german ? "Mit Einladung" : "Invite Only";
    case PropertyAccess::Private: return german ? "Privat" : "Private";
    default: return "?";
    }
}

const char* economyDenyName(EconomyDenyReason reason, bool german) {
    switch (reason) {
    case EconomyDenyReason::None: return "OK";
    case EconomyDenyReason::Disabled: return german ? "Deaktiviert" : "Disabled";
    case EconomyDenyReason::RateLimited: return german ? "Ratenlimit" : "Rate limited";
    case EconomyDenyReason::DuplicateTx: return german ? "Duplikat" : "Duplicate";
    case EconomyDenyReason::InvalidAmount: return german ? "Ungueltige Menge" : "Invalid amount";
    case EconomyDenyReason::InsufficientFunds: return german ? "Zu wenig Geld" : "Insufficient funds";
    case EconomyDenyReason::CapReached: return german ? "Limit erreicht" : "Cap reached";
    case EconomyDenyReason::AccessDenied: return german ? "Kein Zugriff" : "Access denied";
    case EconomyDenyReason::InventoryFull: return german ? "Inventar voll" : "Inventory full";
    case EconomyDenyReason::NotFound: return german ? "Nicht gefunden" : "Not found";
    default: return "?";
    }
}

// ---- CoopProfile JSON Persistence ------------------------------------------------------------------------------

CoopProfile CoopProfile::makeStarter(const std::string& roleTag, uint32_t starterCash) {
    CoopProfile p{};
    p.version = 1;
    p.role = roleTag.empty() ? "guest" : roleTag.substr(0, kMaxRoleTagBytes);
    p.walletCash = std::clamp<int64_t>(starterCash, 0, kMaxStarterCash);
    p.inventory.push_back({defaultItemHash(ItemKind::Snack), ItemKind::Snack, 3});
    p.inventory.push_back({defaultItemHash(ItemKind::Medkit), ItemKind::Medkit, 1});
    p.inventory.push_back({defaultItemHash(ItemKind::BodyArmorLight), ItemKind::BodyArmorLight, 1});
    return p;
}

uint64_t CoopProfile::digestHash() const {
    uint64_t h = 14695981039346656037ull;
    h = fnvMix64(h, version);
    h = fnvMix64(h, static_cast<uint64_t>(walletCash));
    h = fnvMix64(h, outfitHash);
    h = fnvMix64(h, weapons.size());
    for (const auto& w : weapons) h = fnvMix64(fnvMix64(h, w.weaponHash), w.ammo);
    h = fnvMix64(h, garageVehicles.size());
    for (const auto& g : garageVehicles) h = fnvMix64(fnvMix64(h, g.slotIndex), g.modelHash);
    h = fnvMix64(h, properties.size());
    for (const auto& pr : properties) h = fnvMix64(fnvMix64(h, pr.propertyId), static_cast<uint64_t>(pr.access));
    h = fnvMix64(h, inventory.size());
    for (const auto& it : inventory) h = fnvMix64(fnvMix64(h, it.itemHash), it.quantity);
    return h;
}

std::string serializeCoopProfileJson(const CoopProfile& p) {
    std::string out;
    out.reserve(2048);
    char num[512];
    out += "{\n";
    std::snprintf(num, sizeof(num), "  \"version\": %u,\n", p.version);
    out += num;
    out += "  \"role\": \"" + jsonEscape(p.role.substr(0, kMaxRoleTagBytes)) + "\",\n";
    std::snprintf(num, sizeof(num), "  \"wallet_cash\": %lld,\n", static_cast<long long>(std::clamp<int64_t>(p.walletCash, 0, kMaxWalletCash)));
    out += num;
    std::snprintf(num, sizeof(num), "  \"saved_at\": %llu,\n", static_cast<unsigned long long>(p.savedAtUnix));
    out += num;
    std::snprintf(num, sizeof(num), "  \"outfit_hash\": %u,\n", p.outfitHash);
    out += num;

    out += "  \"weapons\": [";
    const size_t wCount = std::min(p.weapons.size(), kMaxWeaponLoadout);
    for (size_t i = 0; i < wCount; ++i) {
        if (i) out += ", ";
        std::snprintf(num, sizeof(num), "{\"hash\": %u, \"ammo\": %u}", p.weapons[i].weaponHash, p.weapons[i].ammo);
        out += num;
    }
    out += "],\n";

    out += "  \"garage\": [\n";
    const size_t gCount = std::min(p.garageVehicles.size(), kMaxGarageSlots);
    for (size_t i = 0; i < gCount; ++i) {
        const auto& g = p.garageVehicles[i];
        std::snprintf(num, sizeof(num),
                      "    {\"slot\": %u, \"model\": %llu, \"plate\": \"%s\", \"col1\": %u, \"col2\": %u, \"prop\": %u, \"label\": \"%s\"}%s\n",
                      g.slotIndex, static_cast<unsigned long long>(g.modelHash),
                      jsonEscape(g.plate.substr(0, kMaxPlateBytes)).c_str(), g.primaryColor, g.secondaryColor,
                      g.propertyId, jsonEscape(g.label.substr(0, kMaxPropertyNameBytes)).c_str(),
                      (i + 1 < gCount) ? "," : "");
        out += num;
    }
    out += "  ],\n";

    out += "  \"properties\": [\n";
    const size_t prCount = std::min(p.properties.size(), kMaxProperties);
    for (size_t i = 0; i < prCount; ++i) {
        const auto& pr = p.properties[i];
        std::snprintf(num, sizeof(num),
                      "    {\"id\": %u, \"kind\": %u, \"interior\": %d, \"room\": %u, \"x\": %.2f, \"y\": %.2f, \"z\": %.2f, \"access\": %u, \"owner\": %u, \"flags\": %u, \"name\": \"%s\"}%s\n",
                      pr.propertyId, static_cast<unsigned>(pr.kind), pr.interiorId, pr.roomKey, pr.entrancePos.x,
                      pr.entrancePos.y, pr.entrancePos.z, static_cast<unsigned>(pr.access),
                      static_cast<unsigned>(pr.owner), pr.flags,
                      jsonEscape(pr.name.substr(0, kMaxPropertyNameBytes)).c_str(), (i + 1 < prCount) ? "," : "");
        out += num;
    }
    out += "  ],\n";

    out += "  \"inventory\": [\n";
    const size_t invCount = std::min(p.inventory.size(), kMaxInventorySlots);
    for (size_t i = 0; i < invCount; ++i) {
        const auto& it = p.inventory[i];
        std::snprintf(num, sizeof(num), "    {\"hash\": %u, \"kind\": %u, \"qty\": %u}%s\n", it.itemHash,
                      static_cast<unsigned>(it.kind), std::min<uint16_t>(it.quantity, kMaxItemStack),
                      (i + 1 < invCount) ? "," : "");
        out += num;
    }
    out += "  ]\n";
    out += "}\n";
    return out;
}

bool parseCoopProfileJson(const std::string& json, CoopProfile& out) {
    if (json.size() > 65536) return false;
    JsonScanner sc(json);
    if (!sc.consume('{')) return false;

    CoopProfile p{};
    bool sawVersion = false;
    if (!sc.consume('}')) {
        for (int fieldGuard = 0; fieldGuard < 64; ++fieldGuard) {
            std::string key;
            if (!sc.readString(key) || !sc.consume(':')) return false;

            if (key == "version") {
                uint64_t v = 0;
                if (!sc.readUint64(v) || v == 0 || v > 16) return false;
                p.version = static_cast<uint32_t>(v);
                sawVersion = true;
            } else if (key == "role") {
                if (!sc.readString(p.role, kMaxRoleTagBytes)) return false;
            } else if (key == "wallet_cash") {
                int64_t v = 0;
                if (!sc.readInt64(v) || v < 0 || v > kMaxWalletCash) return false;
                p.walletCash = v;
            } else if (key == "saved_at") {
                if (!sc.readUint64(p.savedAtUnix)) return false;
            } else if (key == "outfit_hash") {
                uint64_t v = 0;
                if (!sc.readUint64(v)) return false;
                p.outfitHash = static_cast<uint32_t>(v);
            } else if (key == "weapons") {
                if (!sc.consume('[')) return false;
                if (!sc.consume(']')) {
                    for (int guard = 0; guard < 32; ++guard) {
                        if (!sc.consume('{')) return false;
                        WeaponLoadoutSlot ws{};
                        if (!sc.consume('}')) {
                            for (int fg = 0; fg < 8; ++fg) {
                                std::string fk;
                                if (!sc.readString(fk) || !sc.consume(':')) return false;
                                if (fk == "hash") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    ws.weaponHash = static_cast<uint32_t>(v);
                                } else if (fk == "ammo") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    ws.ammo = static_cast<uint16_t>(std::min<uint64_t>(v, 9999));
                                } else if (!sc.skipValue()) {
                                    return false;
                                }
                                if (sc.consume('}')) break;
                                if (!sc.consume(',')) return false;
                            }
                        }
                        if (ws.weaponHash != 0 && p.weapons.size() < kMaxWeaponLoadout) p.weapons.push_back(ws);
                        if (sc.consume(']')) break;
                        if (!sc.consume(',')) return false;
                    }
                }
            } else if (key == "garage") {
                if (!sc.consume('[')) return false;
                if (!sc.consume(']')) {
                    for (int guard = 0; guard < 16; ++guard) {
                        if (!sc.consume('{')) return false;
                        GarageVehicleSlot gs{};
                        if (!sc.consume('}')) {
                            for (int fg = 0; fg < 16; ++fg) {
                                std::string fk;
                                if (!sc.readString(fk) || !sc.consume(':')) return false;
                                if (fk == "slot") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    gs.slotIndex = static_cast<uint8_t>(v);
                                } else if (fk == "model") {
                                    if (!sc.readUint64(gs.modelHash)) return false;
                                } else if (fk == "plate") {
                                    if (!sc.readString(gs.plate, kMaxPlateBytes)) return false;
                                } else if (fk == "col1") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    gs.primaryColor = static_cast<uint8_t>(v);
                                } else if (fk == "col2") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    gs.secondaryColor = static_cast<uint8_t>(v);
                                } else if (fk == "prop") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    gs.propertyId = static_cast<uint32_t>(v);
                                } else if (fk == "label") {
                                    if (!sc.readString(gs.label, kMaxPropertyNameBytes)) return false;
                                } else if (!sc.skipValue()) {
                                    return false;
                                }
                                if (sc.consume('}')) break;
                                if (!sc.consume(',')) return false;
                            }
                        }
                        if (gs.slotIndex < kMaxGarageSlots && gs.modelHash != 0 &&
                            p.garageVehicles.size() < kMaxGarageSlots) {
                            p.garageVehicles.push_back(std::move(gs));
                        }
                        if (sc.consume(']')) break;
                        if (!sc.consume(',')) return false;
                    }
                }
            } else if (key == "properties") {
                if (!sc.consume('[')) return false;
                if (!sc.consume(']')) {
                    for (int guard = 0; guard < 32; ++guard) {
                        if (!sc.consume('{')) return false;
                        PropertyRecord pr{};
                        uint64_t kind = 0, access = 0, owner = 0;
                        if (!sc.consume('}')) {
                            for (int fg = 0; fg < 20; ++fg) {
                                std::string fk;
                                if (!sc.readString(fk) || !sc.consume(':')) return false;
                                if (fk == "id") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    pr.propertyId = static_cast<uint32_t>(v);
                                } else if (fk == "kind") {
                                    if (!sc.readUint64(kind)) return false;
                                } else if (fk == "interior") {
                                    int64_t v = 0;
                                    if (!sc.readInt64(v)) return false;
                                    pr.interiorId = static_cast<int32_t>(v);
                                } else if (fk == "room") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    pr.roomKey = static_cast<uint32_t>(v);
                                } else if (fk == "x") {
                                    double d = 0;
                                    if (!sc.readDouble(d)) return false;
                                    pr.entrancePos.x = static_cast<float>(d);
                                } else if (fk == "y") {
                                    double d = 0;
                                    if (!sc.readDouble(d)) return false;
                                    pr.entrancePos.y = static_cast<float>(d);
                                } else if (fk == "z") {
                                    double d = 0;
                                    if (!sc.readDouble(d)) return false;
                                    pr.entrancePos.z = static_cast<float>(d);
                                } else if (fk == "access") {
                                    if (!sc.readUint64(access)) return false;
                                } else if (fk == "owner") {
                                    if (!sc.readUint64(owner)) return false;
                                } else if (fk == "flags") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    pr.flags = static_cast<uint8_t>(v);
                                } else if (fk == "name") {
                                    if (!sc.readString(pr.name, kMaxPropertyNameBytes)) return false;
                                } else if (!sc.skipValue()) {
                                    return false;
                                }
                                if (sc.consume('}')) break;
                                if (!sc.consume(',')) return false;
                            }
                        }
                        if (pr.propertyId != 0 && finiteVec3(pr.entrancePos) &&
                            kind <= static_cast<uint64_t>(PropertyKind::Business) &&
                            access <= static_cast<uint64_t>(PropertyAccess::Private) &&
                            owner <= static_cast<uint64_t>(PropertyOwnerRole::Shared) &&
                            p.properties.size() < kMaxProperties) {
                            pr.kind = static_cast<PropertyKind>(kind);
                            pr.access = static_cast<PropertyAccess>(access);
                            pr.owner = static_cast<PropertyOwnerRole>(owner);
                            p.properties.push_back(std::move(pr));
                        }
                        if (sc.consume(']')) break;
                        if (!sc.consume(',')) return false;
                    }
                }
            } else if (key == "inventory") {
                if (!sc.consume('[')) return false;
                if (!sc.consume(']')) {
                    for (int guard = 0; guard < 64; ++guard) {
                        if (!sc.consume('{')) return false;
                        InventorySlot sl{};
                        uint64_t kind = 0;
                        if (!sc.consume('}')) {
                            for (int fg = 0; fg < 8; ++fg) {
                                std::string fk;
                                if (!sc.readString(fk) || !sc.consume(':')) return false;
                                if (fk == "hash") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    sl.itemHash = static_cast<uint32_t>(v);
                                } else if (fk == "kind") {
                                    if (!sc.readUint64(kind)) return false;
                                } else if (fk == "qty") {
                                    uint64_t v = 0;
                                    if (!sc.readUint64(v)) return false;
                                    sl.quantity = static_cast<uint16_t>(std::min<uint64_t>(v, kMaxItemStack));
                                } else if (!sc.skipValue()) {
                                    return false;
                                }
                                if (sc.consume('}')) break;
                                if (!sc.consume(',')) return false;
                            }
                        }
                        if (kind <= static_cast<uint64_t>(ItemKind::Toolkit) && sl.quantity > 0 &&
                            p.inventory.size() < kMaxInventorySlots) {
                            sl.kind = static_cast<ItemKind>(kind);
                            if (sl.itemHash == 0) sl.itemHash = defaultItemHash(sl.kind);
                            if (sl.itemHash != 0) p.inventory.push_back(sl);
                        }
                        if (sc.consume(']')) break;
                        if (!sc.consume(',')) return false;
                    }
                }
            } else {
                if (!sc.skipValue()) return false;
            }

            if (sc.consume('}')) break;
            if (!sc.consume(',')) return false;
        }
    }

    if (!sawVersion || !sc.atEnd()) return false;
    out = std::move(p);
    return true;
}

// ---- Wire Codecs (Ev::Economy = 24) ----------------------------------------------------------------------------

std::vector<uint8_t> encodeEvent(const EconomyEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Economy));
    w.u8(static_cast<uint8_t>(e.op));

    switch (e.op) {
    case EconomyOp::CashTransfer:
        w.u32(e.txId);
        w.u32(e.amount);
        break;
    case EconomyOp::CashGrant:
        w.u32(e.txId);
        w.u32(e.amount);
        w.u8(static_cast<uint8_t>(e.grantSource));
        break;
    case EconomyOp::CashAck:
        w.u32(e.txId);
        w.u8(e.accepted ? 1 : 0);
        w.u8(static_cast<uint8_t>(e.denyReason));
        w.u64(static_cast<uint64_t>(std::clamp<int64_t>(e.balance, 0, kMaxWalletCash)));
        break;
    case EconomyOp::ProfileDigest:
        w.u64(static_cast<uint64_t>(std::clamp<int64_t>(e.balance, 0, kMaxWalletCash)));
        w.u16(e.propertyCount);
        w.u8(e.garageCount);
        w.u16(e.inventoryCount);
        w.u32(e.profileVersion);
        w.u64(e.profileDigest);
        writeStringBounded(w, e.roleTag, kMaxRoleTagBytes);
        break;
    case EconomyOp::PropertySync: {
        const size_t n = std::min(e.properties.size(), kMaxProperties);
        w.u8(static_cast<uint8_t>(n));
        for (size_t i = 0; i < n; ++i) writeProperty(w, e.properties[i]);
        break;
    }
    case EconomyOp::PropertyAccessUpdate:
        w.u32(e.propertyId);
        w.u8(static_cast<uint8_t>(e.access));
        w.u8(e.applyToAllProperties ? 1 : 0);
        break;
    case EconomyOp::PropertyInvite:
        w.u32(e.inviteId);
        w.u32(e.propertyId);
        w.u8(static_cast<uint8_t>(e.propertyKind));
        w.i32(e.interiorId);
        w.u32(e.roomKey);
        writeVec3(w, e.entrancePos);
        writeStringBounded(w, e.propertyName, kMaxPropertyNameBytes);
        break;
    case EconomyOp::PropertyInviteReply:
        w.u32(e.inviteId);
        w.u32(e.propertyId);
        w.u8(e.accepted ? 1 : 0);
        break;
    case EconomyOp::ItemTransfer:
        w.u32(e.txId);
        w.u32(e.itemHash);
        w.u8(static_cast<uint8_t>(e.itemKind));
        w.u16(e.quantity);
        w.u8(static_cast<uint8_t>(e.transferMode));
        writeVec3(w, e.dropPos);
        break;
    case EconomyOp::ItemAck:
        w.u32(e.txId);
        w.u8(e.accepted ? 1 : 0);
        w.u8(static_cast<uint8_t>(e.denyReason));
        w.u16(e.quantity);
        break;
    }
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, EconomyEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Economy)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    const uint8_t opRaw = r.u8();
    if (!r.ok() || opRaw < static_cast<uint8_t>(EconomyOp::CashTransfer) ||
        opRaw > static_cast<uint8_t>(EconomyOp::ItemAck))
        return false;

    EconomyEvent e{};
    e.op = static_cast<EconomyOp>(opRaw);

    switch (e.op) {
    case EconomyOp::CashTransfer:
        e.txId = r.u32();
        e.amount = r.u32();
        if (!r.ok() || !r.atEnd() || e.txId == 0 || e.amount == 0 || e.amount > kMaxCashTransfer) return false;
        break;
    case EconomyOp::CashGrant: {
        e.txId = r.u32();
        e.amount = r.u32();
        const uint8_t src = r.u8();
        if (!r.ok() || !r.atEnd() || e.txId == 0 || e.amount == 0 || e.amount > kMaxCashTransfer ||
            src > static_cast<uint8_t>(CashGrantSource::Manual))
            return false;
        e.grantSource = static_cast<CashGrantSource>(src);
        break;
    }
    case EconomyOp::CashAck: {
        e.txId = r.u32();
        const uint8_t acc = r.u8();
        const uint8_t deny = r.u8();
        const uint64_t bal = r.u64();
        if (!r.ok() || !r.atEnd() || e.txId == 0 || acc > 1 ||
            deny > static_cast<uint8_t>(EconomyDenyReason::NotFound) || bal > static_cast<uint64_t>(kMaxWalletCash))
            return false;
        e.accepted = acc != 0;
        e.denyReason = static_cast<EconomyDenyReason>(deny);
        e.balance = static_cast<int64_t>(bal);
        break;
    }
    case EconomyOp::ProfileDigest: {
        const uint64_t bal = r.u64();
        e.propertyCount = r.u16();
        e.garageCount = r.u8();
        e.inventoryCount = r.u16();
        e.profileVersion = r.u32();
        e.profileDigest = r.u64();
        if (!readStringBounded(r, e.roleTag, kMaxRoleTagBytes)) return false;
        if (!r.ok() || !r.atEnd() || bal > static_cast<uint64_t>(kMaxWalletCash) ||
            e.propertyCount > kMaxProperties || e.garageCount > kMaxGarageSlots ||
            e.inventoryCount > kMaxInventorySlots * kMaxItemStack)
            return false;
        e.balance = static_cast<int64_t>(bal);
        break;
    }
    case EconomyOp::PropertySync: {
        const uint8_t count = r.u8();
        if (!r.ok() || count > kMaxProperties) return false;
        e.properties.reserve(count);
        for (uint8_t i = 0; i < count; ++i) {
            PropertyRecord pr{};
            if (!readProperty(r, pr)) return false;
            e.properties.push_back(std::move(pr));
        }
        if (!r.ok() || !r.atEnd()) return false;
        break;
    }
    case EconomyOp::PropertyAccessUpdate: {
        e.propertyId = r.u32();
        const uint8_t acc = r.u8();
        const uint8_t all = r.u8();
        if (!r.ok() || !r.atEnd() || acc > static_cast<uint8_t>(PropertyAccess::Private) || all > 1) return false;
        if (all == 0 && e.propertyId == 0) return false;
        e.access = static_cast<PropertyAccess>(acc);
        e.applyToAllProperties = all != 0;
        break;
    }
    case EconomyOp::PropertyInvite: {
        e.inviteId = r.u32();
        e.propertyId = r.u32();
        const uint8_t kind = r.u8();
        e.interiorId = r.i32();
        e.roomKey = r.u32();
        if (!readVec3(r, e.entrancePos)) return false;
        if (!readStringBounded(r, e.propertyName, kMaxPropertyNameBytes)) return false;
        if (!r.ok() || !r.atEnd() || e.inviteId == 0 || e.propertyId == 0 ||
            kind > static_cast<uint8_t>(PropertyKind::Business))
            return false;
        e.propertyKind = static_cast<PropertyKind>(kind);
        break;
    }
    case EconomyOp::PropertyInviteReply: {
        e.inviteId = r.u32();
        e.propertyId = r.u32();
        const uint8_t acc = r.u8();
        if (!r.ok() || !r.atEnd() || e.inviteId == 0 || e.propertyId == 0 || acc > 1) return false;
        e.accepted = acc != 0;
        break;
    }
    case EconomyOp::ItemTransfer: {
        e.txId = r.u32();
        e.itemHash = r.u32();
        const uint8_t kind = r.u8();
        e.quantity = r.u16();
        const uint8_t mode = r.u8();
        if (!readVec3(r, e.dropPos)) return false;
        if (!r.ok() || !r.atEnd() || e.txId == 0 || e.itemHash == 0 ||
            kind > static_cast<uint8_t>(ItemKind::Toolkit) || e.quantity == 0 ||
            e.quantity > kMaxItemTransferQty || mode > static_cast<uint8_t>(ItemTransferMode::DropAtFeet))
            return false;
        e.itemKind = static_cast<ItemKind>(kind);
        e.transferMode = static_cast<ItemTransferMode>(mode);
        break;
    }
    case EconomyOp::ItemAck: {
        e.txId = r.u32();
        const uint8_t acc = r.u8();
        const uint8_t deny = r.u8();
        e.quantity = r.u16();
        if (!r.ok() || !r.atEnd() || e.txId == 0 || acc > 1 ||
            deny > static_cast<uint8_t>(EconomyDenyReason::NotFound) || e.quantity > kMaxItemTransferQty)
            return false;
        e.accepted = acc != 0;
        e.denyReason = static_cast<EconomyDenyReason>(deny);
        break;
    }
    }

    out = std::move(e);
    return true;
}

// ---- EconomySync State Machine ---------------------------------------------------------------------------------

EconomySync::EconomySync(bool host) : host_(host) {}

uint32_t EconomySync::makePropertyId(int32_t interiorId, Vec3 entrancePos) {
    uint64_t h = 14695981039346656037ull;
    h = fnvMix64(h, static_cast<uint32_t>(interiorId));
    h = fnvMix64(h, static_cast<uint32_t>(std::lround(entrancePos.x / 4.0f)));
    h = fnvMix64(h, static_cast<uint32_t>(std::lround(entrancePos.y / 4.0f)));
    h = fnvMix64(h, static_cast<uint32_t>(std::lround(entrancePos.z / 4.0f)));
    uint32_t id = static_cast<uint32_t>(h ^ (h >> 32));
    return id == 0 ? 1u : id;
}

void EconomySync::reset(bool host, uint32_t /*now*/) {
    host_ = host;
    txSeq_ = 1;
    inviteSeq_ = 1;
    peerCash_ = -1;
    peerPropertyCount_ = 0;
    pendingInvite_ = {};
    rateHistory_.clear();
    dedupRing_.fill(0);
    dedupHead_ = 0;
    dedupCount_ = 0;
    pendingCashTx_.clear();
    pendingItemTx_.clear();
    outbox_.clear();
    cashDeltas_.clear();
    stats_ = {};
    stats_.localCash = localCash_;
    stats_.peerCash = -1;
}

void EconomySync::configure(const EconomyConfig& cfg) {
    cfg_ = cfg;
    cfg_.starterCash = std::min(cfg_.starterCash, kMaxStarterCash);
}

void EconomySync::loadProfile(const CoopProfile& profile) {
    roleTag_ = profile.role.empty() ? "guest" : profile.role.substr(0, kMaxRoleTagBytes);
    localCash_ = std::clamp<int64_t>(profile.walletCash, 0, kMaxWalletCash);
    outfitHash_ = profile.outfitHash;
    weapons_.assign(profile.weapons.begin(),
                    profile.weapons.begin() + std::min(profile.weapons.size(), kMaxWeaponLoadout));
    garageVehicles_.assign(profile.garageVehicles.begin(),
                           profile.garageVehicles.begin() + std::min(profile.garageVehicles.size(), kMaxGarageSlots));
    properties_.assign(profile.properties.begin(),
                       profile.properties.begin() + std::min(profile.properties.size(), kMaxProperties));
    inventory_.assign(profile.inventory.begin(),
                      profile.inventory.begin() + std::min(profile.inventory.size(), kMaxInventorySlots));
    profileDirty_ = false;
    stats_.localCash = localCash_;
}

CoopProfile EconomySync::exportProfile(uint64_t savedAtUnix) const {
    CoopProfile p{};
    p.version = 1;
    p.role = roleTag_;
    p.walletCash = std::clamp<int64_t>(localCash_, 0, kMaxWalletCash);
    p.savedAtUnix = savedAtUnix;
    p.outfitHash = outfitHash_;
    p.weapons = weapons_;
    p.garageVehicles = garageVehicles_;
    p.properties = properties_;
    p.inventory = inventory_;
    return p;
}

void EconomySync::setLocalCash(int64_t cash) {
    const int64_t clamped = std::clamp<int64_t>(cash, 0, kMaxWalletCash);
    if (clamped != localCash_) {
        localCash_ = clamped;
        profileDirty_ = true;
    }
    stats_.localCash = localCash_;
}

void EconomySync::setOutfitHash(uint32_t hash) {
    if (outfitHash_ != hash) {
        outfitHash_ = hash;
        profileDirty_ = true;
    }
}

void EconomySync::setWeaponLoadout(const std::vector<WeaponLoadoutSlot>& weapons) {
    std::vector<WeaponLoadoutSlot> next(weapons.begin(),
                                        weapons.begin() + std::min(weapons.size(), kMaxWeaponLoadout));
    bool same = next.size() == weapons_.size();
    for (size_t i = 0; same && i < next.size(); ++i) {
        if (next[i].weaponHash != weapons_[i].weaponHash || next[i].ammo != weapons_[i].ammo) same = false;
    }
    if (!same) {
        weapons_ = std::move(next);
        profileDirty_ = true;
    }
}

bool EconomySync::checkRateLimit(uint32_t now) {
    while (!rateHistory_.empty() && timeDiff(now, rateHistory_.front()) >= static_cast<int32_t>(kRateWindowMs)) {
        rateHistory_.pop_front();
    }
    if (rateHistory_.size() >= kMaxTransfersPerWindow) {
        stats_.rateLimited++;
        return false;
    }
    rateHistory_.push_back(now);
    return true;
}

bool EconomySync::rememberDedup(uint32_t txId) {
    if (txId == 0) return false;
    for (size_t i = 0; i < dedupCount_; ++i) {
        if (dedupRing_[i] == txId) {
            stats_.dupesBlocked++;
            return false;
        }
    }
    dedupRing_[dedupHead_] = txId;
    dedupHead_ = (dedupHead_ + 1) % kDedupRingSize;
    if (dedupCount_ < kDedupRingSize) dedupCount_++;
    return true;
}

uint32_t EconomySync::nextTxId() {
    uint32_t id = txSeq_++;
    if (id == 0) id = txSeq_++;
    // Mix role bit in MSB so Host & Guest txIds never collide in the dedup ring.
    const uint32_t roleBit = host_ ? 0x80000000u : 0x00000000u;
    id = (id & 0x7FFFFFFFu) | roleBit;
    return id == 0 ? 1u : id;
}

void EconomySync::queueOutgoing(const EconomyEvent& ev) {
    outbox_.push_back(ev);
    stats_.eventsOut++;
}

bool EconomySync::sendCashTransfer(uint32_t amount, uint32_t now, EconomyDenyReason* outDeny) {
    auto fail = [&](EconomyDenyReason r) {
        if (outDeny) *outDeny = r;
        stats_.transfersDenied++;
        return false;
    };
    if (!cfg_.enabled || !cfg_.cashTransfers) return fail(EconomyDenyReason::Disabled);
    if (amount == 0 || amount > kMaxCashTransfer) return fail(EconomyDenyReason::InvalidAmount);
    if (localCash_ < static_cast<int64_t>(amount)) return fail(EconomyDenyReason::InsufficientFunds);
    if (!checkRateLimit(now)) return fail(EconomyDenyReason::RateLimited);

    const uint32_t txId = nextTxId();
    localCash_ -= static_cast<int64_t>(amount);
    stats_.localCash = localCash_;
    profileDirty_ = true;

    pendingCashTx_.push_back({txId, amount, now});
    cashDeltas_.push_back({-static_cast<int64_t>(amount), CashGrantSource::Transfer, txId});

    EconomyEvent ev{};
    ev.op = EconomyOp::CashTransfer;
    ev.txId = txId;
    ev.amount = amount;
    queueOutgoing(ev);
    stats_.transfersSent++;
    if (outDeny) *outDeny = EconomyDenyReason::None;
    return true;
}

bool EconomySync::sendCashGrant(uint32_t amount, CashGrantSource source, uint32_t now, EconomyDenyReason* outDeny) {
    auto fail = [&](EconomyDenyReason r) {
        if (outDeny) *outDeny = r;
        return false;
    };
    if (!cfg_.enabled || !cfg_.cashTransfers) return fail(EconomyDenyReason::Disabled);
    if (amount == 0 || amount > kMaxCashTransfer) return fail(EconomyDenyReason::InvalidAmount);
    if (!checkRateLimit(now)) return fail(EconomyDenyReason::RateLimited);

    EconomyEvent ev{};
    ev.op = EconomyOp::CashGrant;
    ev.txId = nextTxId();
    ev.amount = amount;
    ev.grantSource = source;
    queueOutgoing(ev);
    stats_.grantsSent++;
    if (outDeny) *outDeny = EconomyDenyReason::None;
    return true;
}

void EconomySync::queueProfileDigest(uint32_t /*now*/) {
    if (!cfg_.enabled) return;
    const CoopProfile snap = exportProfile(0);
    uint16_t totalItems = 0;
    for (const auto& sl : inventory_) {
        totalItems = static_cast<uint16_t>(std::min<uint32_t>(65535u, totalItems + sl.quantity));
    }
    EconomyEvent ev{};
    ev.op = EconomyOp::ProfileDigest;
    ev.balance = localCash_;
    ev.propertyCount = static_cast<uint16_t>(properties_.size());
    ev.garageCount = static_cast<uint8_t>(garageVehicles_.size());
    ev.inventoryCount = totalItems;
    ev.profileVersion = snap.version;
    ev.profileDigest = snap.digestHash();
    ev.roleTag = roleTag_;
    queueOutgoing(ev);
}

bool EconomySync::registerProperty(const PropertyRecord& prop, uint32_t now) {
    if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
    if (prop.propertyId == 0 || !finiteVec3(prop.entrancePos)) return false;

    PropertyRecord clean = prop;
    if (clean.name.size() > kMaxPropertyNameBytes) clean.name.resize(kMaxPropertyNameBytes);
    if (clean.name.empty()) clean.name = propertyKindName(clean.kind, true);

    bool updated = false;
    for (auto& existing : properties_) {
        if (existing.propertyId == clean.propertyId) {
            existing = clean;
            updated = true;
            break;
        }
    }
    if (!updated) {
        if (properties_.size() >= kMaxProperties) return false;
        properties_.push_back(clean);
    }
    profileDirty_ = true;
    if (host_) sendPropertySnapshot(now);
    return true;
}

bool EconomySync::setPropertyAccess(uint32_t propertyId, PropertyAccess access, bool applyToAll, uint32_t /*now*/) {
    if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
    bool changed = false;
    for (auto& p : properties_) {
        if (applyToAll || p.propertyId == propertyId) {
            p.access = access;
            changed = true;
        }
    }
    if (applyToAll) cfg_.propertyAccess = access;
    if (!changed && !applyToAll) return false;
    profileDirty_ = true;

    EconomyEvent ev{};
    ev.op = EconomyOp::PropertyAccessUpdate;
    ev.propertyId = applyToAll ? 0u : propertyId;
    ev.access = access;
    ev.applyToAllProperties = applyToAll;
    queueOutgoing(ev);
    return true;
}

bool EconomySync::sendPropertySnapshot(uint32_t /*now*/) {
    if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
    EconomyEvent ev{};
    ev.op = EconomyOp::PropertySync;
    ev.properties = properties_;
    queueOutgoing(ev);
    stats_.propertiesSynced++;
    return true;
}

bool EconomySync::sendPropertyInvite(uint32_t propertyId, uint32_t now, EconomyDenyReason* outDeny) {
    auto fail = [&](EconomyDenyReason r) {
        if (outDeny) *outDeny = r;
        return false;
    };
    if (!cfg_.enabled || !cfg_.propertiesEnabled) return fail(EconomyDenyReason::Disabled);
    const PropertyRecord* found = nullptr;
    for (const auto& p : properties_) {
        if (p.propertyId == propertyId || (propertyId == 0 && !properties_.empty())) {
            found = &p;
            break;
        }
    }
    if (!found) return fail(EconomyDenyReason::NotFound);
    if (found->access == PropertyAccess::Private) return fail(EconomyDenyReason::AccessDenied);

    uint32_t invId = inviteSeq_++;
    if (invId == 0) invId = inviteSeq_++;
    pendingInvite_ = {true, true, invId, found->propertyId, found->kind, found->interiorId,
                      found->roomKey, found->entrancePos, found->name, now};

    EconomyEvent ev{};
    ev.op = EconomyOp::PropertyInvite;
    ev.inviteId = invId;
    ev.propertyId = found->propertyId;
    ev.propertyKind = found->kind;
    ev.interiorId = found->interiorId;
    ev.roomKey = found->roomKey;
    ev.entrancePos = found->entrancePos;
    ev.propertyName = found->name;
    queueOutgoing(ev);
    stats_.invitesSent++;
    if (outDeny) *outDeny = EconomyDenyReason::None;
    return true;
}

bool EconomySync::replyPropertyInvite(bool accept, uint32_t now, PropertyRecord* outAcceptedProp) {
    pruneTimeouts(now);
    if (!pendingInvite_.active || pendingInvite_.outgoing) return false;

    EconomyEvent ev{};
    ev.op = EconomyOp::PropertyInviteReply;
    ev.inviteId = pendingInvite_.inviteId;
    ev.propertyId = pendingInvite_.propertyId;
    ev.accepted = accept;
    queueOutgoing(ev);

    if (accept) {
        stats_.invitesAccepted++;
        PropertyRecord pr{};
        pr.propertyId = pendingInvite_.propertyId;
        pr.kind = pendingInvite_.kind;
        pr.interiorId = pendingInvite_.interiorId;
        pr.roomKey = pendingInvite_.roomKey;
        pr.entrancePos = pendingInvite_.entrancePos;
        pr.access = PropertyAccess::Everyone;
        pr.owner = PropertyOwnerRole::Shared;
        pr.flags = kPropFlagUnlocked;
        pr.name = pendingInvite_.name;
        if (outAcceptedProp) *outAcceptedProp = pr;
    }
    pendingInvite_ = {};
    return true;
}

bool EconomySync::canPartnerEnter(uint32_t propertyId) const {
    if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
    for (const auto& p : properties_) {
        if (p.propertyId == propertyId) {
            if (p.access == PropertyAccess::Everyone) return true;
            if (p.access == PropertyAccess::InviteOnly) {
                return pendingInvite_.active && pendingInvite_.propertyId == propertyId;
            }
            return false;
        }
    }
    return cfg_.propertyAccess == PropertyAccess::Everyone;
}

bool EconomySync::setGarageVehicle(const GarageVehicleSlot& slot) {
    if (slot.slotIndex >= kMaxGarageSlots || slot.modelHash == 0) return false;
    GarageVehicleSlot clean = slot;
    if (clean.plate.size() > kMaxPlateBytes) clean.plate.resize(kMaxPlateBytes);
    if (clean.label.size() > kMaxPropertyNameBytes) clean.label.resize(kMaxPropertyNameBytes);
    for (auto& g : garageVehicles_) {
        if (g.slotIndex == clean.slotIndex) {
            g = clean;
            profileDirty_ = true;
            return true;
        }
    }
    if (garageVehicles_.size() >= kMaxGarageSlots) return false;
    garageVehicles_.push_back(clean);
    profileDirty_ = true;
    return true;
}

bool EconomySync::removeGarageVehicle(uint8_t slotIndex) {
    for (auto it = garageVehicles_.begin(); it != garageVehicles_.end(); ++it) {
        if (it->slotIndex == slotIndex) {
            garageVehicles_.erase(it);
            profileDirty_ = true;
            return true;
        }
    }
    return false;
}

bool EconomySync::hasSpaceForItem(uint32_t itemHash, ItemKind kind, uint16_t qty) const {
    if (qty == 0) return false;
    const uint16_t cap = itemCatalogEntry(kind) ? itemCatalogEntry(kind)->maxStack : kMaxItemStack;
    for (const auto& sl : inventory_) {
        if (sl.itemHash == itemHash) {
            return static_cast<uint32_t>(sl.quantity) + qty <= cap;
        }
    }
    return inventory_.size() < kMaxInventorySlots && qty <= cap;
}

bool EconomySync::addLocalItem(ItemKind kind, uint32_t itemHash, uint16_t qty) {
    if (qty == 0) return false;
    if (itemHash == 0) itemHash = defaultItemHash(kind);
    if (itemHash == 0) return false;
    if (kind == ItemKind::Custom) {
        if (const auto* e = itemCatalogByHash(itemHash)) kind = e->kind;
    }
    const uint16_t cap = itemCatalogEntry(kind) ? itemCatalogEntry(kind)->maxStack : kMaxItemStack;
    for (auto& sl : inventory_) {
        if (sl.itemHash == itemHash) {
            if (static_cast<uint32_t>(sl.quantity) + qty > cap) return false;
            sl.quantity = static_cast<uint16_t>(sl.quantity + qty);
            profileDirty_ = true;
            return true;
        }
    }
    if (inventory_.size() >= kMaxInventorySlots || qty > cap) return false;
    inventory_.push_back({itemHash, kind, qty});
    profileDirty_ = true;
    return true;
}

bool EconomySync::consumeLocalItem(ItemKind kind, uint32_t itemHash, uint16_t qty) {
    if (qty == 0) return false;
    if (itemHash == 0) itemHash = defaultItemHash(kind);
    for (auto it = inventory_.begin(); it != inventory_.end(); ++it) {
        if ((itemHash != 0 && it->itemHash == itemHash) || (itemHash == 0 && it->kind == kind)) {
            if (it->quantity < qty) return false;
            it->quantity = static_cast<uint16_t>(it->quantity - qty);
            if (it->quantity == 0) inventory_.erase(it);
            profileDirty_ = true;
            stats_.itemsUsed += qty;
            return true;
        }
    }
    return false;
}

uint16_t EconomySync::itemCount(ItemKind kind, uint32_t itemHash) const {
    if (itemHash == 0) itemHash = defaultItemHash(kind);
    for (const auto& sl : inventory_) {
        if ((itemHash != 0 && sl.itemHash == itemHash) || (itemHash == 0 && sl.kind == kind)) return sl.quantity;
    }
    return 0;
}

bool EconomySync::sendItemTransfer(ItemKind kind, uint32_t itemHash, uint16_t qty, ItemTransferMode mode, Vec3 pos,
                                   uint32_t now, EconomyDenyReason* outDeny) {
    auto fail = [&](EconomyDenyReason r) {
        if (outDeny) *outDeny = r;
        stats_.itemsDenied++;
        return false;
    };
    if (!cfg_.enabled || !cfg_.inventoryEnabled) return fail(EconomyDenyReason::Disabled);
    if (itemHash == 0) itemHash = defaultItemHash(kind);
    if (itemHash == 0 || qty == 0 || qty > kMaxItemTransferQty || !finiteVec3(pos))
        return fail(EconomyDenyReason::InvalidAmount);
    if (itemCount(kind, itemHash) < qty) return fail(EconomyDenyReason::InsufficientFunds);
    if (!checkRateLimit(now)) return fail(EconomyDenyReason::RateLimited);

    // Deduct locally (atomic reserve; rolled back on ItemAck{accepted=false} or timeout).
    for (auto it = inventory_.begin(); it != inventory_.end(); ++it) {
        if (it->itemHash == itemHash) {
            it->quantity = static_cast<uint16_t>(it->quantity - qty);
            if (it->quantity == 0) inventory_.erase(it);
            break;
        }
    }
    profileDirty_ = true;

    const uint32_t txId = nextTxId();
    pendingItemTx_.push_back({txId, itemHash, kind, qty, now});

    EconomyEvent ev{};
    ev.op = EconomyOp::ItemTransfer;
    ev.txId = txId;
    ev.itemHash = itemHash;
    ev.itemKind = kind;
    ev.quantity = qty;
    ev.transferMode = mode;
    ev.dropPos = pos;
    queueOutgoing(ev);
    stats_.itemsSent += qty;
    if (outDeny) *outDeny = EconomyDenyReason::None;
    return true;
}

bool EconomySync::onEvent(const EconomyEvent& ev, uint32_t now, PropertyRecord* outAcceptedInvite) {
    stats_.eventsIn++;
    pruneTimeouts(now);

    switch (ev.op) {
    case EconomyOp::CashTransfer: {
        EconomyEvent ack{};
        ack.op = EconomyOp::CashAck;
        ack.txId = ev.txId;
        if (!cfg_.enabled || !cfg_.cashTransfers) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::Disabled;
            ack.balance = localCash_;
            stats_.transfersDenied++;
            queueOutgoing(ack);
            return false;
        }
        if (!rememberDedup(ev.txId)) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::DuplicateTx;
            ack.balance = localCash_;
            stats_.transfersDenied++;
            queueOutgoing(ack);
            return false;
        }
        if (localCash_ + static_cast<int64_t>(ev.amount) > kMaxWalletCash) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::CapReached;
            ack.balance = localCash_;
            stats_.transfersDenied++;
            queueOutgoing(ack);
            return false;
        }
        localCash_ += static_cast<int64_t>(ev.amount);
        stats_.localCash = localCash_;
        stats_.transfersReceived++;
        profileDirty_ = true;
        cashDeltas_.push_back({static_cast<int64_t>(ev.amount), CashGrantSource::Transfer, ev.txId});

        ack.accepted = true;
        ack.denyReason = EconomyDenyReason::None;
        ack.balance = localCash_;
        queueOutgoing(ack);
        return true;
    }

    case EconomyOp::CashGrant: {
        EconomyEvent ack{};
        ack.op = EconomyOp::CashAck;
        ack.txId = ev.txId;
        if (!cfg_.enabled || !cfg_.cashTransfers) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::Disabled;
            ack.balance = localCash_;
            queueOutgoing(ack);
            return false;
        }
        if (!rememberDedup(ev.txId)) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::DuplicateTx;
            ack.balance = localCash_;
            queueOutgoing(ack);
            return false;
        }
        const int64_t room = std::max<int64_t>(0, kMaxWalletCash - localCash_);
        const int64_t credit = std::min<int64_t>(ev.amount, room);
        localCash_ += credit;
        stats_.localCash = localCash_;
        stats_.grantsReceived++;
        profileDirty_ = true;
        if (credit > 0) cashDeltas_.push_back({credit, ev.grantSource, ev.txId});

        ack.accepted = true;
        ack.denyReason = EconomyDenyReason::None;
        ack.balance = localCash_;
        queueOutgoing(ack);
        return true;
    }

    case EconomyOp::CashAck: {
        peerCash_ = ev.balance;
        stats_.peerCash = peerCash_;
        for (auto it = pendingCashTx_.begin(); it != pendingCashTx_.end(); ++it) {
            if (it->txId == ev.txId) {
                if (!ev.accepted) {
                    // Roll back sender's reserved cash on rejection.
                    localCash_ = std::min<int64_t>(kMaxWalletCash, localCash_ + static_cast<int64_t>(it->amount));
                    stats_.localCash = localCash_;
                    stats_.rollbacks++;
                    stats_.transfersDenied++;
                    profileDirty_ = true;
                    cashDeltas_.push_back({static_cast<int64_t>(it->amount), CashGrantSource::Transfer, ev.txId});
                }
                pendingCashTx_.erase(it);
                return true;
            }
        }
        return true;
    }

    case EconomyOp::ProfileDigest:
        peerCash_ = ev.balance;
        stats_.peerCash = peerCash_;
        peerPropertyCount_ = ev.propertyCount;
        return true;

    case EconomyOp::PropertySync: {
        if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
        // Merge host-shared properties into local registry while preserving guest-owned properties.
        for (const auto& incoming : ev.properties) {
            bool merged = false;
            for (auto& existing : properties_) {
                if (existing.propertyId == incoming.propertyId) {
                    existing = incoming;
                    merged = true;
                    break;
                }
            }
            if (!merged && properties_.size() < kMaxProperties) {
                properties_.push_back(incoming);
            }
        }
        stats_.propertiesSynced++;
        profileDirty_ = true;
        return true;
    }

    case EconomyOp::PropertyAccessUpdate: {
        if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
        for (auto& p : properties_) {
            if (ev.applyToAllProperties || p.propertyId == ev.propertyId) p.access = ev.access;
        }
        profileDirty_ = true;
        return true;
    }

    case EconomyOp::PropertyInvite: {
        if (!cfg_.enabled || !cfg_.propertiesEnabled) return false;
        pendingInvite_ = {true, false, ev.inviteId, ev.propertyId, ev.propertyKind, ev.interiorId,
                          ev.roomKey, ev.entrancePos, ev.propertyName, now};
        stats_.invitesReceived++;
        return true;
    }

    case EconomyOp::PropertyInviteReply: {
        if (pendingInvite_.active && pendingInvite_.outgoing && pendingInvite_.inviteId == ev.inviteId) {
            if (ev.accepted) {
                stats_.invitesAccepted++;
                if (outAcceptedInvite) {
                    PropertyRecord pr{};
                    pr.propertyId = pendingInvite_.propertyId;
                    pr.kind = pendingInvite_.kind;
                    pr.interiorId = pendingInvite_.interiorId;
                    pr.roomKey = pendingInvite_.roomKey;
                    pr.entrancePos = pendingInvite_.entrancePos;
                    pr.name = pendingInvite_.name;
                    *outAcceptedInvite = pr;
                }
            }
            pendingInvite_ = {};
        }
        return true;
    }

    case EconomyOp::ItemTransfer: {
        EconomyEvent ack{};
        ack.op = EconomyOp::ItemAck;
        ack.txId = ev.txId;
        if (!cfg_.enabled || !cfg_.inventoryEnabled) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::Disabled;
            stats_.itemsDenied++;
            queueOutgoing(ack);
            return false;
        }
        if (!rememberDedup(ev.txId)) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::DuplicateTx;
            stats_.itemsDenied++;
            queueOutgoing(ack);
            return false;
        }
        if (!hasSpaceForItem(ev.itemHash, ev.itemKind, ev.quantity) ||
            !addLocalItem(ev.itemKind, ev.itemHash, ev.quantity)) {
            ack.accepted = false;
            ack.denyReason = EconomyDenyReason::InventoryFull;
            stats_.itemsDenied++;
            queueOutgoing(ack);
            return false;
        }
        stats_.itemsReceived += ev.quantity;
        ack.accepted = true;
        ack.denyReason = EconomyDenyReason::None;
        ack.quantity = ev.quantity;
        queueOutgoing(ack);
        return true;
    }

    case EconomyOp::ItemAck: {
        for (auto it = pendingItemTx_.begin(); it != pendingItemTx_.end(); ++it) {
            if (it->txId == ev.txId) {
                if (!ev.accepted) {
                    // Roll back sender's deducted items on rejection.
                    addLocalItem(it->kind, it->itemHash, it->quantity);
                    stats_.rollbacks++;
                    stats_.itemsDenied++;
                }
                pendingItemTx_.erase(it);
                return true;
            }
        }
        return true;
    }
    }
    return false;
}

void EconomySync::pruneTimeouts(uint32_t now) {
    // Roll back unacknowledged cash transfers after kTxTimeoutMs.
    for (auto it = pendingCashTx_.begin(); it != pendingCashTx_.end();) {
        if (timeDiff(now, it->sentAtMs) >= static_cast<int32_t>(kTxTimeoutMs)) {
            localCash_ = std::min<int64_t>(kMaxWalletCash, localCash_ + static_cast<int64_t>(it->amount));
            stats_.localCash = localCash_;
            stats_.rollbacks++;
            profileDirty_ = true;
            cashDeltas_.push_back({static_cast<int64_t>(it->amount), CashGrantSource::Transfer, it->txId});
            it = pendingCashTx_.erase(it);
        } else {
            ++it;
        }
    }
    // Roll back unacknowledged item transfers after kTxTimeoutMs.
    for (auto it = pendingItemTx_.begin(); it != pendingItemTx_.end();) {
        if (timeDiff(now, it->sentAtMs) >= static_cast<int32_t>(kTxTimeoutMs)) {
            addLocalItem(it->kind, it->itemHash, it->quantity);
            stats_.rollbacks++;
            it = pendingItemTx_.erase(it);
        } else {
            ++it;
        }
    }
    // Expire stale property invitations after kInviteExpiryMs.
    if (pendingInvite_.active &&
        timeDiff(now, pendingInvite_.createdAtMs) >= static_cast<int32_t>(kInviteExpiryMs)) {
        pendingInvite_ = {};
    }
}

void EconomySync::tick(uint32_t now) { pruneTimeouts(now); }

std::vector<EconomyEvent> EconomySync::drainOutgoing() {
    std::vector<EconomyEvent> out;
    out.swap(outbox_);
    return out;
}

std::vector<CashDeltaRequest> EconomySync::drainCashDeltas() {
    std::vector<CashDeltaRequest> out;
    out.swap(cashDeltas_);
    return out;
}

EconomyStats EconomySync::stats() const {
    EconomyStats s = stats_;
    s.localCash = localCash_;
    s.peerCash = peerCash_;
    s.localPropertyCount = static_cast<uint16_t>(properties_.size());
    s.peerPropertyCount = peerPropertyCount_;
    s.localGarageCount = static_cast<uint8_t>(garageVehicles_.size());
    uint16_t totalItems = 0;
    for (const auto& sl : inventory_) {
        totalItems = static_cast<uint16_t>(std::min<uint32_t>(65535u, totalItems + sl.quantity));
    }
    s.localItemCount = totalItems;
    s.profileDirty = profileDirty_;
    return s;
}

}  // namespace luzlink
