#include "luzlink/wire.h"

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
    w.u8(static_cast<uint8_t>(s.move));
    w.u8(s.health);
    w.u8(s.seat);
    w.u16(s.vehicle);
    w.u64(s.model);
}

bool decode(Reader& r, PedState& out) {
    PedState s;
    s.timeMs = r.u32();
    s.pos = getPos(r);
    s.vel = getVel(r);
    s.heading = wrapAngle(r.u16() * kHeadingStep - kPi);
    const uint8_t move = r.u8();
    s.health = r.u8();
    s.seat = r.u8();
    s.vehicle = r.u16();
    s.model = r.u64();
    if (!r.ok() || move >= static_cast<uint8_t>(Move::Count) || s.health > 100 || !inWorld(s.pos)) return false;
    s.move = static_cast<Move>(move);
    out = s;
    return true;
}

void encode(const VehicleState& s, Writer& w) {
    w.u8(static_cast<uint8_t>(Msg::Vehicle));
    w.u32(s.timeMs);
    w.u16(s.id);
    w.u64(s.model);
    putPos(w, s.pos);
    putVel(w, s.vel);
    putRot(w, s.rot);
}

bool decode(Reader& r, VehicleState& out) {
    VehicleState s;
    s.timeMs = r.u32();
    s.id = r.u16();
    s.model = r.u64();
    s.pos = getPos(r);
    s.vel = getVel(r);
    s.rot = getRot(r);
    if (!r.ok() || s.id == 0 || !inWorld(s.pos)) return false;
    out = s;
    return true;
}

uint8_t peekType(const uint8_t* data, size_t size) {
    if (!data || size == 0) return 0;
    const uint8_t t = data[0];
    return (t == static_cast<uint8_t>(Msg::Ped) || t == static_cast<uint8_t>(Msg::Vehicle)) ? t : 0;
}

}  // namespace luzlink
