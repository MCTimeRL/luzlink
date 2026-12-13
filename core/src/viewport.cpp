// LuzLink core: live camera viewport projection & overhead tag helpers (pure C++20, zero game headers).
#include "luzlink/viewport.h"

#include <algorithm>
#include <cmath>

namespace luzlink {

namespace {

struct Vec4 {
    float x, y, z, w;
};

inline Vec4 loadCol(const float* m, int col) {
    const int o = col * 4;
    return {m[o], m[o + 1], m[o + 2], m[o + 3]};
}

inline Vec4 mulMatCol(const Vec4 m[4], Vec4 v) {
    return {
        m[0].x * v.x + m[1].x * v.y + m[2].x * v.z + m[3].x * v.w,
        m[0].y * v.x + m[1].y * v.y + m[2].y * v.z + m[3].y * v.w,
        m[0].z * v.x + m[1].z * v.y + m[2].z * v.z + m[3].z * v.w,
        m[0].w * v.x + m[1].w * v.y + m[2].w * v.z + m[3].w * v.w,
    };
}

inline void mulMat4(const Vec4 lhs[4], const Vec4 rhs[4], Vec4 out[4]) {
    for (int j = 0; j < 4; ++j) out[j] = mulMatCol(lhs, rhs[j]);
}

inline bool finiteVec4(Vec4 v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::isfinite(v.w);
}

}  // namespace

Vec3 unpackEntitySectorCoords(float lx, float ly, float lz, int16_t sx, int16_t sy) {
    return {lx + static_cast<float>(sx) * 32.0f, ly + static_cast<float>(sy) * 32.0f, lz};
}

bool projectWorldToScreen(const ViewportMatrices& m, Vec3 worldPos, float& outNormX, float& outNormY,
                          float* outClipW, float margin) {
    if (!m.valid || !std::isfinite(m.resX) || !std::isfinite(m.resY) || m.resX < 64.f || m.resY < 64.f) {
        return false;
    }
    if (!std::isfinite(worldPos.x) || !std::isfinite(worldPos.y) || !std::isfinite(worldPos.z)) {
        return false;
    }

    Vec4 A[4], B[4], C[4], D[4];
    for (int j = 0; j < 4; ++j) {
        A[j] = loadCol(m.a, j);
        B[j] = loadCol(m.b, j);
        C[j] = loadCol(m.c, j);
        D[j] = loadCol(m.d, j);
        if (!finiteVec4(A[j]) || !finiteVec4(B[j]) || !finiteVec4(C[j]) || !finiteVec4(D[j])) return false;
    }

    // Matches 0x04F1D350: CB = C * B; CBA = CB * A; Full = D * CBA.
    Vec4 CB[4], CBA[4], Full[4];
    mulMat4(C, B, CB);
    mulMat4(CB, A, CBA);
    mulMat4(D, CBA, Full);

    // Matches 0x04F1D2E0: clip = Full * (wx, wy, wz, 1.0).
    const Vec4 clip = mulMatCol(Full, {worldPos.x, worldPos.y, worldPos.z, 1.0f});
    if (!finiteVec4(clip) || clip.w <= 0.01f) return false;

    const float invW = 1.0f / clip.w;
    const float px = clip.x * invW;
    const float py = clip.y * invW;
    const float nx = px / m.resX;
    const float ny = py / m.resY;
    if (!std::isfinite(nx) || !std::isfinite(ny)) return false;

    if (outClipW) *outClipW = clip.w;
    outNormX = nx;
    outNormY = ny;

    const float lo = -margin;
    const float hi = 1.0f + margin;
    return nx >= lo && nx <= hi && ny >= lo && ny <= hi;
}

float overheadTagScale(float distM) {
    if (!std::isfinite(distM) || distM <= 8.0f) return 1.0f;
    const float t = std::clamp((distM - 8.0f) / 32.0f, 0.0f, 1.0f);
    return 1.0f - 0.22f * t;
}

float smoothFadeStep(float cur, bool targetOn, float dtSec, float inSec, float outSec) {
    const float dt = std::clamp(std::isfinite(dtSec) ? dtSec : 0.0f, 0.0f, 0.1f);
    const float rate = targetOn ? (1.0f / std::max(0.02f, inSec)) : (1.0f / std::max(0.02f, outSec));
    const float next = cur + (targetOn ? (dt * rate) : (-dt * rate));
    return std::clamp(next, 0.0f, 1.0f);
}

}  // namespace luzlink
