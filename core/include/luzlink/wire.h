// LuzLink core: the wire format. Little-endian, quantised, and every read is bounds-checked: whatever arrives from
// the other player is untrusted, so a short or odd packet decodes to "false", never to garbage or a crash.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "luzlink/state.h"

namespace luzlink {

class Writer {
public:
    void u8(uint8_t v) { buf_.push_back(v); }
    void u16(uint16_t v) { raw(&v, 2); }
    void u32(uint32_t v) { raw(&v, 4); }
    void u64(uint64_t v) { raw(&v, 8); }
    void i16(int16_t v) { raw(&v, 2); }
    void i32(int32_t v) { raw(&v, 4); }
    const std::vector<uint8_t>& bytes() const { return buf_; }
    void clear() { buf_.clear(); }

private:
    void raw(const void* p, size_t n);
    std::vector<uint8_t> buf_;
};

class Reader {
public:
    Reader(const uint8_t* data, size_t size) : p_(data), end_(data + size) {}
    uint8_t u8();
    uint16_t u16();
    uint32_t u32();
    uint64_t u64();
    int16_t i16();
    int32_t i32();
    bool ok() const { return ok_; }
    bool atEnd() const { return p_ == end_; }
    size_t left() const { return static_cast<size_t>(end_ - p_); }

private:
    bool take(void* out, size_t n);
    const uint8_t* p_;
    const uint8_t* end_;
    bool ok_ = true;
};

enum class Msg : uint8_t {
    Ped = 1,      // PedState
    Vehicle = 2,  // VehicleState
};

// Positions further out than this are refused (the map is far smaller).
constexpr float kWorldLimit = 50000.f;

// Message type byte, then the state. Ped: 38 bytes, vehicle: 39 bytes.
void encode(const PedState& s, Writer& w);
void encode(const VehicleState& s, Writer& w);
// The type byte is read by the caller (peekType); these read the rest. False on a short packet or a value out of range.
bool decode(Reader& r, PedState& out);
bool decode(Reader& r, VehicleState& out);
// The message type of a packet, or 0.
uint8_t peekType(const uint8_t* data, size_t size);

// The quantisation, exposed for the tests: what survives a round trip.
constexpr float kPosStep = 0.01f;     // 1 cm
constexpr float kVelStep = 0.01f;     // 1 cm/s, up to 327 m/s
constexpr float kRotStep = 0.01f;     // 0.01 degree
constexpr float kHeadingStep = 2 * kPi / 65536.f;

}  // namespace luzlink
