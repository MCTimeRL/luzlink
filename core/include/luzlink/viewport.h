// LuzLink core: pure-C++20 live camera viewport projection math (bit-exact replica of GTA VI 1.0.2.1
// grcViewport::GetFullCompositeMtx 0x04F1D350 + 0x04F1D2E0 + 0x04FA03F0), packed entity sector coordinate
// unpacking (0x04DC3790, tile 32.0 m), distance-adaptive overhead tag scaling, and smooth UI fade stepping.
// Zero <windows.h>, zero game headers.
#pragma once

#include <cstdint>

#include "luzlink/state.h"

namespace luzlink {

// Raw 4x4 column-major matrices from grcViewport (+0x00, +0x40, +0x80, +0x200) and render dimensions.
struct ViewportMatrices {
    float a[16] = {};  // vp + 0x00 (world/model)
    float b[16] = {};  // vp + 0x40 (view)
    float c[16] = {};  // vp + 0x80 (projection)
    float d[16] = {};  // vp + 0x200 (window / screen scale+bias)
    float resX = 0.f;  // [0x99FECF8]
    float resY = 0.f;  // [0x99FECFC]
    bool valid = false;
};

// Unpack GTA VI 1.0.2.1 entity world coordinates from the 16-byte block at CEntity+0x70
// ({float lx, float ly, float lz, int16_t sx, int16_t sy}; 0x6159C90 = {32, 32, 0, 0}).
Vec3 unpackEntitySectorCoords(float lx, float ly, float lz, int16_t sx, int16_t sy);

// Compute FullComposite = D * (C * (B * A)) and project worldPos into normalized screen space [0..1, 0..1].
// Returns false if matrices are invalid/non-finite, the point is behind the camera (clip.w <= 0.01),
// or the projected point falls outside [0..1, 0..1] (with optional small margin for smooth edge fade).
bool projectWorldToScreen(const ViewportMatrices& m, Vec3 worldPos, float& outNormX, float& outNormY,
                          float* outClipW = nullptr, float margin = 0.0f);

// Gentle distance-adaptive scale for the partner overhead nameplate:
// 1.00 up to 8 m, tapering smoothly down to 0.78 at >= 40 m so distant tags stay tidy.
float overheadTagScale(float distM);

// Deterministic linear-time alpha step (for ease-out UI fade-in / fade-out on the render thread).
float smoothFadeStep(float cur, bool targetOn, float dtSec, float inSec = 0.18f, float outSec = 0.15f);

}  // namespace luzlink
