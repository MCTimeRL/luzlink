#include "luzlink/wire.h"
#include "luzlink/entities.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace luzlink {

void Writer::raw(const void* p, size_t n) {
    const auto* b = static_cast<const uint8_t*>(p);
    buf_.insert(buf_.end(), b, b + n);  // x64 Windows is little-endian: the bytes are the wire order
}

bool Reader::take(void* out, size_t n) {
    if (!ok_ || left() < n) {
        ok_ = false;
        std::memset(out, 0, n);
        return false;
    }
    std::memcpy(out, p_, n);
    p_ += n;
    return true;
}
void Writer::str(const std::string& s) {
    const size_t n = s.size() < 255 ? s.size() : 255;
    u8(static_cast<uint8_t>(n));
    raw(s.data(), n);
}

std::string Reader::str() {
    const uint8_t n = u8();
    const uint8_t* p = view(n);
    return p ? std::string(reinterpret_cast<const char*>(p), n) : std::string();
}

const uint8_t* Reader::view(size_t n) {
    if (!ok_ || left() < n) {
        ok_ = false;
        return nullptr;
    }
    const uint8_t* p = p_;
    p_ += n;
    return p;
}

uint8_t Reader::u8() { uint8_t v; take(&v, 1); return v; }
uint16_t Reader::u16() { uint16_t v; take(&v, 2); return v; }
uint32_t Reader::u32() { uint32_t v; take(&v, 4); return v; }
uint64_t Reader::u64() { uint64_t v; take(&v, 8); return v; }
int16_t Reader::i16() { int16_t v; take(&v, 2); return v; }
int32_t Reader::i32() { int32_t v; take(&v, 4); return v; }

namespace {

int32_t q32(float v, float step) {
    const double q = std::round(static_cast<double>(v) / step);
    return static_cast<int32_t>(std::clamp(q, -2147483647.0, 2147483647.0));
}
int16_t q16(float v, float step) {
    const float q = std::round(v / step);
    return static_cast<int16_t>(std::clamp(q, -32767.f, 32767.f));
}

void putPos(Writer& w, Vec3 p) { w.i32(q32(p.x, kPosStep)); w.i32(q32(p.y, kPosStep)); w.i32(q32(p.z, kPosStep)); }
void putVel(Writer& w, Vec3 v) { w.i16(q16(v.x, kVelStep)); w.i16(q16(v.y, kVelStep)); w.i16(q16(v.z, kVelStep)); }
void putRot(Writer& w, Vec3 r) { w.i16(q16(r.x, kRotStep)); w.i16(q16(r.y, kRotStep)); w.i16(q16(r.z, kRotStep)); }

Vec3 getPos(Reader& r) {
    const float x = r.i32() * kPosStep, y = r.i32() * kPosStep, z = r.i32() * kPosStep;
    return {x, y, z};
}
Vec3 getVel(Reader& r) {
    const float x = r.i16() * kVelStep, y = r.i16() * kVelStep, z = r.i16() * kVelStep;
    return {x, y, z};
}
Vec3 getRot(Reader& r) {
    const float x = r.i16() * kRotStep, y = r.i16() * kRotStep, z = r.i16() * kRotStep;
    return {x, y, z};
}
bool inWorld(Vec3 p) {
    return std::fabs(p.x) <= kWorldLimit && std::fabs(p.y) <= kWorldLimit && std::fabs(p.z) <= kWorldLimit;
}

}  // namespace

void encode(const PedState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::Ped));
    w.u32(s.timeMs);
    putPos(w, s.pos);
    putVel(w, s.vel);
    w.u16(static_cast<uint16_t>(std::lround((wrapAngle(s.heading) + kPi) / kHeadingStep) & 0xFFFF));
    w.u8(static_cast<uint8_t>(s.move) | (s.hasModel ? 0x80 : 0) | (s.sharedVehicle ? 0x40 : 0));
    w.u8(s.health);
    w.u8(s.seat);
    w.u16(s.vehicle);
    if (s.hasModel) w.u64(s.model);
}

bool decode(Reader& r, PedState& out) {
    PedState s;
    s.timeMs = r.u32();
    s.pos = getPos(r);
    s.vel = getVel(r);
    s.heading = wrapAngle(r.u16() * kHeadingStep - kPi);
    const uint8_t moveByte = r.u8();
    const uint8_t move = moveByte & 0x3F;
    s.sharedVehicle = (moveByte & 0x40) != 0;
    s.hasModel = (moveByte & 0x80) != 0;
    s.health = r.u8();
    s.seat = r.u8();
    s.vehicle = r.u16();
    if (s.sharedVehicle && (move != static_cast<uint8_t>(Move::Vehicle) || !(s.vehicle & 0x7fff))) return false;
    // A recording from before 0.10.0 has no flag but always the model: 8 bytes are left then.
    if (!s.hasModel && r.left() == 8) s.hasModel = true;
    s.model = s.hasModel ? r.u64() : 0;
    if (!r.ok() || move >= static_cast<uint8_t>(Move::Count) || s.health > 100 || !inWorld(s.pos)) return false;
    s.move = static_cast<Move>(move);
    out = s;
    return true;
}

void encode(const VehicleState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::Vehicle));
    w.u32(s.timeMs);
    w.u16(static_cast<uint16_t>((s.id & 0x7FFF) | (s.hasModel ? 0x8000 : 0)));
    if (s.hasModel) w.u64(s.model);
    putPos(w, s.pos);
    putVel(w, s.vel);
    putRot(w, s.rot);
}

bool decode(Reader& r, VehicleState& out) {
    VehicleState s;
    s.timeMs = r.u32();
    const uint16_t id = r.u16();
    s.id = id & 0x7FFF;
    s.hasModel = (id & 0x8000) != 0;
    if (!s.hasModel && r.left() == 8 + 24) s.hasModel = true;  // from before 0.10.0: always the model
    s.model = s.hasModel ? r.u64() : 0;
    s.pos = getPos(r);
    s.vel = getVel(r);
    s.rot = getRot(r);
    if (!r.ok() || s.id == 0 || !inWorld(s.pos)) return false;
    out = s;
    return true;
}

void encode(const CombatState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::Combat));
    w.u32(s.timeMs);
    w.u32(s.weapon);
    w.u8(s.flags);
    putPos(w, s.aim);
    w.u16(s.shots);
}

bool decode(Reader& r, CombatState& out) {
    CombatState s;
    s.timeMs = r.u32();
    s.weapon = r.u32();
    s.flags = r.u8();
    s.aim = getPos(r);
    s.shots = r.u16();
    if (!r.ok() || !inWorld(s.aim)) return false;
    out = s;
    return true;
}

void encode(const WorldState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::World));
    w.u32(s.timeMs);
    w.u8(s.hours);
    w.u8(s.minutes);
    w.u8(s.seconds);
    w.u32(s.weatherPrev);
    w.u32(s.weatherNext);
    w.u16(static_cast<uint16_t>(std::lround(std::clamp(s.weatherBlend, 0.f, 1.f) * 65535.f)));
}

bool decode(Reader& r, WorldState& out) {
    WorldState s;
    s.timeMs = r.u32();
    s.hours = r.u8();
    s.minutes = r.u8();
    s.seconds = r.u8();
    s.weatherPrev = r.u32();
    s.weatherNext = r.u32();
    s.weatherBlend = r.u16() / 65535.f;
    if (!r.ok() || s.hours > 23 || s.minutes > 59 || s.seconds > 59) return false;
    out = s;
    return true;
}

std::vector<uint8_t> entityPacket(const EntityMessage& m, bool event) {
    Writer w;
    const auto& f = m.frame;
    w.u8(static_cast<uint8_t>(event ? Msg::Event : Msg::Entity));
    if (event) {
        w.u8(static_cast<uint8_t>(Ev::Entity));
        w.u8(static_cast<uint8_t>(m.action));
    }
    w.u16(f.id);
    w.u32(m.epoch);
    const bool hasDesc = event && (m.action == Life::Create || m.action == Life::Update);
    const bool hasFrame = !event || m.action == Life::Create || m.action == Life::Give;
    if (hasDesc || hasFrame) {
        Description desc = m.desc;
        if (hasDesc) sanitizeDescription(desc);
        w.u8(static_cast<uint8_t>(desc.kind));
        if (hasDesc) {
            w.u64(desc.model);
            w.u16(desc.colour);
            w.u16(desc.variant);
            w.u8(desc.flags);
            if (desc.flags & kDescHasVehicleMods) {
                w.u32(desc.baseItem);
                w.u32(desc.presetHash);
                w.u8(desc.dirt);
                w.u8(static_cast<uint8_t>(desc.windowTint));
                w.u32(desc.plateType);
                w.u8(static_cast<uint8_t>(desc.modItems.size()));
                for (uint32_t item : desc.modItems) w.u32(item);
            }
            if (desc.flags & kDescHasPlateText) {
                w.u8(static_cast<uint8_t>(desc.plateText.size()));
                w.put(desc.plateText.data(), desc.plateText.size());
            }
            if (desc.flags & kDescHasPedKits) {
                w.u32(desc.outfitHash);
                w.u32(desc.appearanceHash);
                w.u8(static_cast<uint8_t>(desc.kits.size()));
                for (const auto& k : desc.kits) {
                    w.u32(k.kit);
                    w.u32(k.variant);
                    w.u32(k.flags);
                    w.u32(k.extra);
                }
            }
        }
        if (hasFrame) {
            w.u32(f.timeMs);
            putPos(w, f.pos);
            putVel(w, f.vel);
            putRot(w, f.rot);
            if (desc.kind == Thing::Ped) {
                w.u8(static_cast<uint8_t>(f.gait));
                w.u8(f.pedFlags);
                if (f.pedFlags & kPedFlagInVehicle) {
                    w.u16(f.vehicleId);
                    w.u8(static_cast<uint8_t>(f.seat));
                }
                if (f.pedFlags & kPedFlagCombat) {
                    const uint8_t cf = static_cast<uint8_t>((f.combatFlags & kCombatFlagValidMask) |
                                                            ((static_cast<uint8_t>(f.combatTarget) & 0x03u) << 4));
                    w.u8(cf);
                    w.u32(f.combatWeapon);
                }
            }
            if (desc.kind == Thing::Vehicle) {
                w.i16(q16(f.steering, 1.f / 32767));
                w.u16(f.seats);
                w.u8(f.vehFlags);
                if (f.vehFlags & kVehFlagTowed) w.u16(f.tractor);
            }
        }
    }
    return w.bytes();
}

bool readEntity(const std::vector<uint8_t>& data, bool event, EntityMessage& out) {
    if (data.empty()) return false;
    Reader r(data.data(), data.size());
    EntityMessage m;
    if (r.u8() != static_cast<uint8_t>(event ? Msg::Event : Msg::Entity)) return false;
    if (event) {
        if (r.u8() != static_cast<uint8_t>(Ev::Entity)) return false;
        m.action = static_cast<Life>(r.u8());
        if (m.action > Life::Update) return false;
    }
    auto& f = m.frame;
    f.id = r.u16();
    m.epoch = r.u32();
    if (!(f.id & 0x7fff) || !m.epoch) return false;
    const bool hasDesc = event && (m.action == Life::Create || m.action == Life::Update);
    const bool hasFrame = !event || m.action == Life::Create || m.action == Life::Give;
    if (hasDesc || hasFrame) {
        m.desc.kind = static_cast<Thing>(r.u8());
        if (m.desc.kind > Thing::Pickup) return false;
        if (hasDesc) {
            m.desc.model = r.u64();
            m.desc.colour = r.u16();
            m.desc.variant = r.u16();
            m.desc.flags = r.u8();
            if (!m.desc.model) return false;
            if ((m.desc.flags & ~kDescValidMask) != 0) return false;
            if ((m.desc.flags & kDescHasVehicleMods) && m.desc.kind != Thing::Vehicle) return false;
            if ((m.desc.flags & kDescHasPlateText) && m.desc.kind != Thing::Vehicle) return false;
            if ((m.desc.flags & kDescHasPedKits) && m.desc.kind != Thing::Ped) return false;
            if ((m.desc.flags & (kDescAnimal | kDescDangerousAnimal | kDescLargeAnimal)) &&
                m.desc.kind != Thing::Ped)
                return false;
            if ((m.desc.flags & (kDescDangerousAnimal | kDescLargeAnimal)) && !(m.desc.flags & kDescAnimal))
                return false;
            if ((m.desc.flags & kDescAnimal) && (m.desc.flags & kDescHasPedKits)) return false;
            if (m.desc.flags & kDescHasVehicleMods) {
                m.desc.baseItem = r.u32();
                m.desc.presetHash = r.u32();
                m.desc.dirt = r.u8();
                m.desc.windowTint = static_cast<int8_t>(r.u8());
                m.desc.plateType = r.u32();
                const uint8_t n = r.u8();
                if (!r.ok() || n > kMaxEntityVehicleMods) return false;
                m.desc.modItems.reserve(n);
                for (uint8_t i = 0; i < n; ++i) m.desc.modItems.push_back(r.u32());
            }
            if (m.desc.flags & kDescHasPlateText) {
                const uint8_t n = r.u8();
                if (!r.ok() || n == 0 || n > kMaxPlateTextLen) return false;
                const uint8_t* p = r.view(n);
                if (!p) return false;
                for (uint8_t i = 0; i < n; ++i)
                    if (p[i] < 0x20 || p[i] > 0x7E) return false;
                m.desc.plateText.assign(reinterpret_cast<const char*>(p), n);
            }
            if (m.desc.flags & kDescHasPedKits) {
                m.desc.outfitHash = r.u32();
                m.desc.appearanceHash = r.u32();
                const uint8_t n = r.u8();
                if (!r.ok() || n > kMaxOutfitKits) return false;
                m.desc.kits.reserve(n);
                for (uint8_t i = 0; i < n; ++i) {
                    OutfitKit k;
                    k.kit = r.u32();
                    k.variant = r.u32();
                    k.flags = r.u32();
                    k.extra = r.u32();
                    m.desc.kits.push_back(k);
                }
            }
            sanitizeDescription(m.desc);
        }
        if (hasFrame) {
            f.timeMs = r.u32();
            f.pos = getPos(r);
            f.vel = getVel(r);
            f.rot = getRot(r);
            if (!inWorld(f.pos)) return false;
            if (m.desc.kind == Thing::Ped) {
                f.gait = static_cast<Move>(r.u8());
                f.pedFlags = r.u8();
                if (f.gait >= Move::Count) return false;
                if (f.pedFlags & kPedFlagInVehicle) {
                    f.vehicleId = r.u16();
                    f.seat = static_cast<int8_t>(r.u8());
                    if (!f.vehicleId || f.seat < -1 || f.seat > 15) return false;
                }
                if (f.pedFlags & kPedFlagCombat) {
                    const uint8_t cf = r.u8();
                    if ((cf & ~(kCombatFlagValidMask | 0x30u)) != 0) return false;
                    const uint8_t ct = static_cast<uint8_t>((cf >> 4) & 0x03u);
                    if (ct >= static_cast<uint8_t>(CombatTarget::Count)) return false;
                    f.combatFlags = static_cast<uint8_t>(cf & kCombatFlagValidMask);
                    f.combatTarget = static_cast<CombatTarget>(ct);
                    f.combatWeapon = r.u32();
                }
            }
            if (m.desc.kind == Thing::Vehicle) {
                f.steering = r.i16() / 32767.f;
                f.seats = r.u16();
                f.vehFlags = r.u8();
                if (f.vehFlags & 0xc0) return false;
                if (f.vehFlags & kVehFlagTowed) {
                    f.tractor = r.u16();
                    if (!(f.tractor & 0x7fff) || f.tractor == f.id) return false;
                }
                if (f.steering < -1.f) return false;
            }
        }
    }
    if (!r.ok() || !r.atEnd()) return false;
    out = std::move(m);
    return true;
}

uint8_t peekType(const uint8_t* data, size_t size) {
    if (!data || size == 0) return 0;
    const uint8_t t = data[0];
    if (t == static_cast<uint8_t>(Msg::Entity)) return t;
    return (t == static_cast<uint8_t>(Msg::Animation) || t == static_cast<uint8_t>(Msg::Ped) || t == static_cast<uint8_t>(Msg::Vehicle) ||
            t == static_cast<uint8_t>(Msg::Combat) || t == static_cast<uint8_t>(Msg::World) ||
            t == static_cast<uint8_t>(Msg::Vitals) || t == static_cast<uint8_t>(Msg::Appearance) ||
            t == static_cast<uint8_t>(Msg::VehicleDetail) || t == static_cast<uint8_t>(Msg::AimOrMelee) ||
            t == static_cast<uint8_t>(Msg::FarPresence) || t == static_cast<uint8_t>(Msg::Population) || t == static_cast<uint8_t>(Msg::StorySync))
               ? t
               : 0;
}

}  // namespace luzlink
