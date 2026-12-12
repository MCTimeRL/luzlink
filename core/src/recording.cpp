#include "luzlink/recording.h"

#include <cstdio>

#include "luzlink/wire.h"

namespace luzlink {

namespace {
constexpr char kMagic[4] = {'L', 'Z', 'L', 'G'};
constexpr uint16_t kVersion = 1;
constexpr size_t kMaxFile = 64u << 20;  // 64 MB: about 9 hours at 30 Hz
}  // namespace

std::vector<uint8_t> serialize(const Recording& r) {
    Writer w;
    for (char c : kMagic) w.u8(static_cast<uint8_t>(c));
    w.u16(kVersion);
    w.u16(0);
    for (const Recorded& m : r.messages) {
        w.u32(m.localMs);
        w.u16(static_cast<uint16_t>(m.message.size()));
        for (uint8_t b : m.message) w.u8(b);
    }
    return w.bytes();
}

bool deserialize(const uint8_t* data, size_t size, Recording& out) {
    Reader r(data, size);
    for (char c : kMagic)
        if (r.u8() != static_cast<uint8_t>(c)) return false;
    if (r.u16() != kVersion) return false;
    r.u16();
    Recording rec;
    while (r.ok() && !r.atEnd()) {
        Recorded m;
        m.localMs = r.u32();
        const uint16_t n = r.u16();
        if (!r.ok() || r.left() < n || n == 0) return false;
        m.message.resize(n);
        for (uint16_t i = 0; i < n; i++) m.message[i] = r.u8();
        if (!peekType(m.message.data(), m.message.size())) return false;
        rec.messages.push_back(std::move(m));
    }
    if (!r.ok()) return false;
    out = std::move(rec);
    return true;
}

bool saveRecording(const std::wstring& path, const Recording& rec) {
    const std::vector<uint8_t> bytes = serialize(rec);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) return false;
    const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    return std::fclose(f) == 0 && ok;
}

bool loadRecording(const std::wstring& path, Recording& out) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    std::vector<uint8_t> bytes;
    uint8_t chunk[65536];
    size_t n;
    while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) {
        bytes.insert(bytes.end(), chunk, chunk + n);
        if (bytes.size() > kMaxFile) break;
    }
    std::fclose(f);
    if (bytes.size() > kMaxFile) return false;
    return deserialize(bytes.data(), bytes.size(), out);
}

}  // namespace luzlink
