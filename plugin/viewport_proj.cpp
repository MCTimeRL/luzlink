// LuzLink plugin: zero-lag render-thread projection (GTA VI 1.0.2.1 Build 1794606036).
// Disassembly basis: docs/research/interaktionen.md §4.2
//   - GET_SCREEN_COORD_FROM_WORLD_COORD -> 0x051FCC50 -> [image+0xA94D9F0] + 0x10 (grcViewport)
//   - Fallback viewport array: [image+0xA94BBB0 + slot*0x730], render slot = [image+0xA210CB8 + 0x5C]
//   - Screen resolution: resX = [image+0x99FECF8], resY = [image+0x99FECFC]
//   - GET_ENTITY_COORDS -> 0x003501B0 -> 0x04DC3790: entity+0x70 = {float lx, ly, lz; int16 sx, sy} * 32.0f
#include "viewport_proj.h"

#include <windows.h>

#include <cmath>
#include <cstring>

#include "main.h"

namespace luzlink {

namespace {

constexpr uint32_t kExpectedBuildTimestamp = 1794606036u;
constexpr uintptr_t kRvaViewportMgrPtr = 0xA94D9F0u;
constexpr uintptr_t kRvaViewportArray = 0xA94BBB0u;
constexpr uintptr_t kRvaViewportSlotBase = 0xA210CB8u;
constexpr uintptr_t kViewportStride = 0x730u;
constexpr uintptr_t kRvaScreenResX = 0x99FECF8u;
constexpr uintptr_t kRvaScreenResY = 0x99FECFCu;

bool isCanonicalPtr(uintptr_t p, uintptr_t alignMask) {
    return p >= 0x10000ull && p < 0x00007FFFFFFFFFFFull && (p & alignMask) == 0;
}

uintptr_t verifiedGameBase() {
    static uintptr_t cachedBase = 0;
    if (cachedBase != 0) return cachedBase;
    if (getGameVersion() != static_cast<int>(kExpectedBuildTimestamp)) return 0;

    // Under VODKA, GetModuleHandleW(nullptr) returns larp.exe instead of larp-image-*.dll; use LuzHook's getGameBase().
    const auto b = reinterpret_cast<uintptr_t>(getGameBase());
    if (!isCanonicalPtr(b, 0xFFFu)) return 0;
    uint32_t ts = 0;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(b);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) {
                ts = nt->FileHeader.TimeDateStamp;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ts = 0;
    }
    if (ts == kExpectedBuildTimestamp) {
        cachedBase = b;
        return cachedBase;
    }
    return 0;
}

bool readViewportMatricesSeh(uintptr_t base, ViewportMatrices& out) {
    out = {};
    __try {
        const int32_t rx = *reinterpret_cast<const int32_t*>(base + kRvaScreenResX);
        const int32_t ry = *reinterpret_cast<const int32_t*>(base + kRvaScreenResY);
        if (rx < 320 || rx > 16384 || ry < 240 || ry > 16384) return false;

        uintptr_t vp = 0;
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(base + kRvaViewportMgrPtr);
        if (isCanonicalPtr(mgr, 0x7u)) {
            vp = mgr + 0x10u;
        } else {
            const int32_t slot = *reinterpret_cast<const int32_t*>(base + kRvaViewportSlotBase + 0x5Cu);
            if (slot >= 0 && slot < 16) {
                vp = base + kRvaViewportArray + static_cast<uintptr_t>(slot) * kViewportStride;
            }
        }
        if (!isCanonicalPtr(vp, 0xFu)) return false;

        std::memcpy(out.a, reinterpret_cast<const void*>(vp + 0x00u), sizeof(out.a));
        std::memcpy(out.b, reinterpret_cast<const void*>(vp + 0x40u), sizeof(out.b));
        std::memcpy(out.c, reinterpret_cast<const void*>(vp + 0x80u), sizeof(out.c));
        std::memcpy(out.d, reinterpret_cast<const void*>(vp + 0x200u), sizeof(out.d));
        out.resX = static_cast<float>(rx);
        out.resY = static_cast<float>(ry);
        out.valid = true;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out = {};
        return false;
    }
}

bool readEntityPackedPosSeh(uintptr_t entityPtr, Vec3& outPos) {
    if (!isCanonicalPtr(entityPtr, 0xFu)) return false;
    __try {
        const auto* base = reinterpret_cast<const uint8_t*>(entityPtr + 0x70u);
        float f[3] = {};
        int16_t s[2] = {};
        std::memcpy(f, base, 12);
        std::memcpy(s, base + 12, 4);
        const Vec3 p = unpackEntitySectorCoords(f[0], f[1], f[2], s[0], s[1]);
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
        if (std::fabs(p.x) > 30000.f || std::fabs(p.y) > 30000.f || std::fabs(p.z) > 10000.f) return false;
        outPos = p;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

bool readLiveViewport(ViewportMatrices& out) {
    const uintptr_t base = verifiedGameBase();
    if (!base) {
        out = {};
        return false;
    }
    return readViewportMatricesSeh(base, out);
}

bool readLiveEntityPos(uintptr_t entityPtr, Vec3& outPos) {
    if (!verifiedGameBase()) return false;
    return readEntityPackedPosSeh(entityPtr, outPos);
}

bool projectLivePartnerHead(uintptr_t entityPtr, Vec3 fallbackRootPos, float headDz, float& outNormX, float& outNormY,
                            Vec3* outRootPos, float margin) {
    ViewportMatrices vm;
    if (!readLiveViewport(vm)) return false;

    Vec3 root = fallbackRootPos;
    if (entityPtr != 0) {
        Vec3 live{};
        if (readEntityPackedPosSeh(entityPtr, live)) {
            // Sanity bound: reject stale/recycled entity pointer if it diverged > 10 m from script-fiber position.
            if (length(live - fallbackRootPos) <= 10.0f) {
                root = live;
            }
        }
    }
    if (outRootPos) *outRootPos = root;
    const Vec3 head = root + Vec3{0.f, 0.f, headDz};
    return projectWorldToScreen(vm, head, outNormX, outNormY, nullptr, margin);
}

bool projectLiveWorldPoint(Vec3 worldPos, float& outNormX, float& outNormY, float margin) {
    ViewportMatrices vm;
    if (!readLiveViewport(vm)) return false;
    return projectWorldToScreen(vm, worldPos, outNormX, outNormY, nullptr, margin);
}

}  // namespace luzlink
