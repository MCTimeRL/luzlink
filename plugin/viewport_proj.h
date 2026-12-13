// LuzLink plugin: zero-lag render-thread world-to-screen projection using GTA VI 1.0.2.1's live
// grcViewport (0xA94D9F0 + 0x10) and live entity sector coordinates (CEntity+0x70).
// HARD RULE: Pure read-only SEH — ZERO game natives, ZERO VirtualQuery, safe on luzui's D2D1 render thread!
#pragma once

#include <cstdint>

#include "luzlink/viewport.h"

namespace luzlink {

// Read the live current-frame GPU viewport matrices from GTA VI 1.0.2.1 under SEH.
// Returns false on unsupported builds or if the viewport is not initialized.
bool readLiveViewport(ViewportMatrices& out);

// Read live world coordinates from CEntity+0x70 ({lx, ly, lz, int16 sx, int16 sy}) under SEH.
bool readLiveEntityPos(uintptr_t entityPtr, Vec3& outPos);

// Project the partner's live 3D head position using the exact same-frame GPU camera matrix.
// Sanity-checks liveEntityPos against fallbackRootPos (<= 10 m) so a recycled entity pointer can never jump.
// Returns true if the head projects within the viewport (+ optional small margin for edge fades).
bool projectLivePartnerHead(uintptr_t entityPtr, Vec3 fallbackRootPos, float headDz, float& outNormX, float& outNormY,
                            Vec3* outRootPos = nullptr, float margin = 0.04f);

// Project an arbitrary 3D world point (e.g. a 3D co-op ping) using the live GPU camera matrix.
bool projectLiveWorldPoint(Vec3 worldPos, float& outNormX, float& outNormY, float margin = 0.0f);

}  // namespace luzlink
