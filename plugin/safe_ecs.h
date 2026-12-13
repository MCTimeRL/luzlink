// Lock-free SEH-protected entity / ECS component readers and pre-call guards for GTA VI 1.0.2.1 (build 1794606036).
// Prevents native handler faults under the global script spinlock [0x0AAD44E0] (OV-14 / OV-17 / richtlinien §4).
#pragma once

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "main.h"
#include "natives.h"

namespace luzlink::game::ecs {

constexpr uint32_t kBuild1021 = 1794606036u;
constexpr uint64_t kHasDoorBeenRegisteredNative = 0xFE4F0AC3A113154Bull;
constexpr uint64_t kGetIsAnimalNative = 0x0BAB99D665EFF0E3ull;
constexpr uint64_t kGetIsDangerousAnimalNative = 0x78CFC908AAEA8DE0ull;
constexpr uint64_t kGetIsLargeAnimalNative = 0xCE42637BF7010096ull;

inline bool buildSupported() {
    static const bool ok = (getGameVersion() == kBuild1021) && (getGameBase() != nullptr);
    return ok;
}

inline uint64_t gameBaseAddr() {
    static const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    return base;
}

// Address plausibility only, no VirtualQuery: in this process one VirtualQuery on the game's multi-GB regions cost
// up to ~50 ms (2026-12-13: 10 fps alone, 5 fps in a session). Every read below runs under __try, which catches a bad
// pointer just the same. User-mode canonical range, not the first 64 KB.
inline bool readableRange(uint64_t p, size_t n) {
    return p >= 0x10000ull && n != 0 && p + n > p && p + n <= 0x00007FFFFFFFFFFFull;
}

inline bool safeRead(uint64_t p, void* out, size_t n) {
    if (!out || !readableRange(p, n)) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Present right now: the first and the last byte of the range read under __try (no VirtualQuery).
inline bool probeRange(uint64_t p, size_t n) {
    uint8_t a = 0, b = 0;
    return safeRead(p, &a, 1) && safeRead(p + n - 1, &b, 1);
}

template <typename T>
inline bool safeReadVal(uint64_t p, T& out) {
    return safeRead(p, &out, sizeof(T));
}

// Exact 128-bit -> 64-bit RAGE VI Swiss-Table hash (0x55AA800 / 0x5258970).
inline uint64_t hash128To64(uint64_t lo, uint64_t hi) {
    uint64_t r8 = lo;
    const uint64_t r11 = hi;
    const uint64_t r10a = 0x88a129ea80000000ull * r8;
    r8 = (0x87c37b91114253d5ull * r8) >> 0x21;
    r8 |= r10a;

    const uint64_t rdi = 0x4e8b26fe00000000ull * r11;
    uint64_t r10 = (0x4cf5ad432745937full * r11) >> 0x1f;
    r10 |= rdi;

    r8 = _rotr64(r8 * 0x4cf5ad432745937full, 0x25);
    const uint64_t rsi = r8 * 5ull;
    r8 = (rsi + 0x52dce729ull) ^ 0x10ull;

    uint64_t r9 = _rotr64(r10 * 0x87c37b91114253d5ull, 0x21);
    r9 = r9 + rsi + 0x52dce729ull;
    r9 = (r9 * 5ull + 0x38495ab5ull) ^ 0x10ull;

    r8 += r9;
    r9 += r8;

    auto fmix = [](uint64_t x) {
        x ^= x >> 0x21;
        x *= 0xff51afd7ed558ccdull;
        x ^= x >> 0x21;
        x *= 0xc4ceb9fe1a85ec53ull;
        x ^= x >> 0x21;
        return x;
    };
    return fmix(r8) + fmix(r9);
}

// Lock-free Entity -> CEntity* resolver via [image + 0x7445E40 / 0x7445E48] (matches 0x55AA800 / 0x437406).
inline uint64_t safeEntityPtrUncached(Entity e);

// Entity -> engine pointer, remembered for 250 ms per thread: the table walk cost up to 50 ms per call on the player
// (2026-12-13, 10 fps). Reads through the pointer stay under __try, so a stale one only fails.
inline uint64_t safeEntityPtr(Entity e) {
    if (!e.valid() || !buildSupported()) return 0;
    struct Hit {
        uint64_t a = 0, b = 0, ptr = 0;
        uint32_t at = 0;
    };
    thread_local Hit hits[32];
    thread_local uint32_t next = 0;
    const uint32_t now = GetTickCount();
    for (const auto& h : hits)
        if (h.a == e.a && h.b == e.b && now - h.at < 250u) return h.ptr;
    const uint64_t ptr = safeEntityPtrUncached(e);
    hits[next++ % 32] = Hit{e.a, e.b, ptr, now};
    return ptr;
}

inline uint64_t safeEntityPtrUncached(Entity e) {
    if (!e.valid() || !buildSupported()) return 0;
    const uint64_t base = gameBaseAddr();
    uint32_t numGroups = 0;
    uint64_t groupsPtr = 0;
    if (!safeReadVal(base + 0x7445E40ull, numGroups) || !safeReadVal(base + 0x7445E48ull, groupsPtr)) return 0;
    if (numGroups == 0 || numGroups > 65536u || (numGroups & (numGroups - 1u)) != 0u || !groupsPtr) return 0;

    const uint32_t h32 = static_cast<uint32_t>(hash128To64(e.a, e.b));
    const uint8_t h2 = static_cast<uint8_t>(h32 & 0x7Fu);
    const uint32_t mask = numGroups - 1u;
    uint32_t g = (h32 >> 7) & mask;

    struct Group {
        uint8_t ctrl[16];
        struct Slot {
            uint64_t a;
            uint64_t b;
            uint64_t node;
        } slots[16];
    };
    static_assert(sizeof(Group) == 0x190, "Entity Swiss group size mismatch");

    // At most 64 groups: a healthy swiss table finds a key or an empty slot within a few probes.
    for (uint32_t probe = 0; probe < numGroups && probe < 64u; ++probe) {
        Group grp{};
        if (!safeReadVal(groupsPtr + static_cast<uint64_t>(g) * sizeof(Group), grp)) return 0;
        bool hasEmpty = false;
        for (int i = 0; i < 16; ++i) {
            const uint8_t c = grp.ctrl[i];
            if (c == h2) {
                if (grp.slots[i].a == e.a && grp.slots[i].b == e.b) {
                    const uint64_t node = grp.slots[i].node;
                    if (!node) return 0;
                    uint64_t entPtr = 0;
                    if (!safeReadVal(node + 0x18ull, entPtr) || !probeRange(entPtr, 0x100u)) return 0;
                    return entPtr;
                }
            } else if (c == 0x80u) {
                hasEmpty = true;
            }
        }
        if (hasEmpty) break;
        g = (g + 1u) & mask;
    }
    return 0;
}

inline bool safeEntityEcsId(Entity e, uint32_t& outEcsId, uint64_t* outEntPtr = nullptr) {
    outEcsId = 0;
    const uint64_t entPtr = safeEntityPtr(e);
    if (!entPtr) return false;
    if (!safeReadVal(entPtr + 0x9Cull, outEcsId)) return false;
    if (outEntPtr) *outEntPtr = entPtr;
    return true;
}

// Generic fixed-table ECS component lookup (matches Vehicle 0x4EC2D10/0x4E68150 & Ped 0x4E59150/0x4DA10F0).
inline uint64_t lookupFixedEcs(uint32_t ecsId, uint32_t expectedPoolTag, uint64_t rvaCount, uint64_t rvaIdxArr,
                               uint64_t rvaPools, uint8_t compIdx) {
    if ((ecsId & 0x3E0000u) != expectedPoolTag || !buildSupported()) return 0;
    const uint64_t base = gameBaseAddr();
    uint32_t stride = 0;
    uint64_t idxArr = 0, pools = 0;
    if (!safeReadVal(base + rvaCount, stride) || !safeReadVal(base + rvaIdxArr, idxArr) ||
        !safeReadVal(base + rvaPools, pools) || stride == 0 || compIdx >= stride || !idxArr || !pools)
        return 0;

    const uint32_t row = ecsId & 0x1FFFFu;
    uint16_t slotWord = 0xFFFFu;
    if (!safeReadVal(idxArr + (static_cast<uint64_t>(row) * stride + compIdx) * sizeof(uint16_t), slotWord) ||
        slotWord == 0xFFFFu)
        return 0;

    uint64_t elemBase = 0, elemSize = 0;
    const uint64_t descAddr = pools + static_cast<uint64_t>(compIdx) * 16ull;
    if (!safeReadVal(descAddr, elemBase) || !safeReadVal(descAddr + 8ull, elemSize) || !elemBase || elemSize == 0)
        return 0;
    return elemBase + static_cast<uint64_t>(slotWord) * elemSize;
}

inline uint64_t ecsVehComp(Entity veh, uint8_t compIdx) {
    uint32_t ecsId = 0;
    if (!safeEntityEcsId(veh, ecsId)) return 0;
    return lookupFixedEcs(ecsId, 0x40000u, 0xABBDFE4ull, 0xABBDFF0ull, 0xABBE000ull, compIdx);
}

inline uint64_t ecsPedComp(Entity ped, uint8_t compIdx) {
    uint32_t ecsId = 0;
    if (!safeEntityEcsId(ped, ecsId)) return 0;
    return lookupFixedEcs(ecsId, 0x60000u, 0xABBEECCull, 0xABBEED8ull, 0xABBEEE8ull, compIdx);
}

// Bextr archetype ECS component lookup (matches 0x4E25990 / 0x4EB3780, base [image + 0xABBF3B0]).
inline uint64_t ecsBextrComp(Entity ent, uint8_t compOffset) {
    uint32_t ecsId = 0;
    if (!safeEntityEcsId(ent, ecsId) || !buildSupported()) return 0;
    const uint32_t arch = (ecsId >> 0x11) & 0x1Fu;
    const uint64_t chunk = gameBaseAddr() + 0xABBF3B0ull + static_cast<uint64_t>(arch) * 0x238ull;
    uint32_t stride = 0;
    uint8_t slotIdx = 0xFFu;
    uint64_t idxArr = 0, pools = 0;
    if (!safeReadVal(chunk + 0x14ull, stride) || stride == 0) return 0;
    if (!safeReadVal(chunk + compOffset, slotIdx) || slotIdx == 0xFFu) return 0;
    if (!safeReadVal(chunk + 0x20ull, idxArr) || !safeReadVal(chunk + 0x30ull, pools) || !idxArr || !pools) return 0;

    uint16_t slotWord = 0xFFFFu;
    if (!safeReadVal(idxArr + (static_cast<uint64_t>(ecsId & 0x1FFFFu) * stride + slotIdx) * sizeof(uint16_t), slotWord) ||
        slotWord == 0xFFFFu)
        return 0;

    uint64_t elemBase = 0, elemSize = 0;
    const uint64_t descAddr = pools + static_cast<uint64_t>(slotIdx) * 16ull;
    if (!safeReadVal(descAddr, elemBase) || !safeReadVal(descAddr + 8ull, elemSize) || !elemBase || elemSize == 0)
        return 0;
    return elemBase + static_cast<uint64_t>(slotWord) * elemSize;
}

// Guard for _IS_LAW_ENFORCEMENT_VEHICLE fallback 0x4E929D0 ([ent+0x5C] -> model info ptr != 0).
inline bool hasLawVehModelInfo(Entity veh) {
    const uint64_t entPtr = safeEntityPtr(veh);
    if (!entPtr || !buildSupported()) return false;
    uint64_t archetypePtr = 0;
    uint32_t modelIdx = 0x3FFFFFu;
    if (!safeReadVal(entPtr + 0x20ull, archetypePtr) || !archetypePtr ||
        !safeReadVal(archetypePtr + 0x5Cull, modelIdx))
        return false;
    modelIdx &= 0x3FFFFFu;
    if (modelIdx == 0x3FFFFFu) return false;
    const uint64_t base = gameBaseAddr();
    uint64_t bitsPtr = 0, arrPtr = 0;
    uint32_t stride = 0;
    if (!safeReadVal(base + 0x76D5CC0ull, bitsPtr) || !safeReadVal(base + 0x76D5C98ull, arrPtr) ||
        !safeReadVal(base + 0x76D5CA0ull, stride) || !bitsPtr || !arrPtr || stride == 0)
        return false;
    uint8_t bitByte = 0;
    if (!safeReadVal(bitsPtr + (modelIdx >> 3), bitByte)) return false;
    if ((bitByte & (1u << (modelIdx & 7u))) == 0) return false;
    uint64_t miPtr = 0;
    if (!safeReadVal(arrPtr + static_cast<uint64_t>(modelIdx) * stride, miPtr) || !miPtr) return false;
    return probeRange(miPtr + 0x407ull, 1u);
}

// Guard for 0x4F61F30 script-thread inventory lookup table ([image + 0x98C1840]).
inline bool hasScriptThreadTable() {
    if (!buildSupported()) return false;
    uint32_t count = 0;
    uint64_t ptr = 0;
    const uint64_t base = gameBaseAddr();
    return safeReadVal(base + 0x98C1840ull, count) && count > 0 && safeReadVal(base + 0x98C1848ull, ptr) && ptr != 0;
}

// ---- Spinlock-free direct readers (eliminate unsafe native calls completely) ---------------------------------------

// Lock-free replacement for GET_VEHICLE_DIRT_LEVEL (0x08DEC77710F86AAA -> unguarded 0x4EC8C40 + 0xA4).
inline bool readVehicleDirtLevelSafe(Entity veh, float& outDirt) {
    outDirt = 0.f;
    const uint64_t comp = ecsVehComp(veh, 0x16u);
    if (!comp) return false;
    return safeReadVal(comp + 0xA4ull, outDirt);
}

// Lock-free replacement for _GET_CURRENT_VEHICLE_ITEM (0xDE8970004F3DF5DE -> unguarded 0x4E68150 + 0x2E0).
inline uint32_t readCurrentVehicleItemSafe(Entity veh) {
    const uint64_t comp = ecsVehComp(veh, 0x1Eu);
    if (!comp) return 0;
    uint32_t item = 0;
    return safeReadVal(comp + 0x2E0ull, item) ? item : 0;
}

// Lock-free replacement for _IS_PED_A_COP (0xCC532654BF7AE433 -> unguarded 0x4E59150 -> 0x4EF62D5).
inline bool isPedACopSafe(Entity ped) {
    if (!ped.valid() || ENTITY::DOES_ENTITY_EXIST(ped) == FALSE || PED::IS_PED_HUMAN(ped) == FALSE) return false;
    const uint64_t comp = ecsPedComp(ped, 0x12u);
    if (!comp) return false;
    uint8_t flags = 0;
    return safeReadVal(comp + 0x3Cull, flags) && (flags & 1u) != 0u;
}

// Lock-free replacement for _GET_DOOR_FROM_ENTITY (0x00D31BCE46639701 -> unguarded 0x135EE10 + 0x22).
// Ports 0x52CAC70 + 0x5258970 and confirms via lock-safe _HAS_DOOR_BEEN_REGISTERED(doorId).
inline uint64_t getDoorFromEntitySafe(Entity obj) {
    if (!obj.valid() || !buildSupported()) return 0;
    uint64_t cur = safeEntityPtr(obj);
    if (!cur) return 0;
    const uint64_t base = gameBaseAddr();

    uint64_t keyLo = 0;
    uint64_t keyHi = 0;
    bool validKey = false;
    uint32_t childSubD0 = 0;
    bool fromChild17 = false;

    for (int depth = 0; depth < 4 && cur; ++depth) {
        uint32_t ecsId = 0, b4 = 0;
        if (!safeReadVal(cur + 0x9Cull, ecsId) || (~ecsId & 0x1FFFFu) == 0u) return 0;
        if (!safeReadVal(cur + 0xB4ull, b4)) return 0;
        const uint32_t archKind = (b4 >> 1u) & 0x1Fu;  // bextr 0x501 (start 1, len 5)
        if (archKind == 0x0Fu) {
            if (!safeReadVal(cur + 0xA8ull, keyLo) || keyLo == 0) return 0;
            uint16_t slotD0 = 0;
            if (safeReadVal(cur + 0xD0ull, slotD0)) {
                uint64_t poolPtr = 0;
                if (safeReadVal(base + 0x9E576C8ull, poolPtr) && poolPtr) {
                    uint32_t pCount = 0, pStride = 0, pMask = 0;
                    uint64_t pArr = 0, pBits = 0;
                    if (safeReadVal(poolPtr + 0x0Cull, pCount) && slotD0 < pCount &&
                        safeReadVal(poolPtr + 0x08ull, pStride) && safeReadVal(poolPtr + 0x00ull, pArr) &&
                        safeReadVal(poolPtr + 0x28ull, pBits) && safeReadVal(poolPtr + 0x30ull, pMask) &&
                        pArr && pBits) {
                        uint32_t bitsVal = 0;
                        if (safeReadVal(pBits + static_cast<uint64_t>(slotD0) * 4ull, bitsVal) &&
                            ((~bitsVal) & pMask) == 0u) {
                            uint64_t subC8 = 0;
                            uint32_t doorTagA8 = 0;
                            if (safeReadVal(pArr + static_cast<uint64_t>(slotD0) * pStride + 0xC8ull, subC8) && subC8 &&
                                safeReadVal(subC8 + 0xA8ull, doorTagA8)) {
                                keyHi = static_cast<uint64_t>(doorTagA8) << 32;
                            }
                        }
                    }
                }
            }
            if (fromChild17) keyHi = static_cast<uint64_t>(childSubD0 >> 0x12u) << 32;
            validKey = true;
            break;
        }
        if (archKind == 0x17u) {
            uint64_t pool948 = 0;
            uint16_t idx16 = 0;
            uint32_t d0Full = 0;
            if (!safeReadVal(base + 0xA9EC948ull, pool948) || !pool948 ||
                !safeReadVal(cur + 0xD0ull, idx16) || !safeReadVal(cur + 0xD0ull, d0Full))
                return 0;
            uint32_t pCount = 0, pStride = 0, pMask = 0;
            uint64_t pArr = 0, pBits = 0;
            if (!safeReadVal(pool948 + 0x0Cull, pCount) || idx16 >= pCount ||
                !safeReadVal(pool948 + 0x08ull, pStride) || !safeReadVal(pool948 + 0x00ull, pArr) ||
                !safeReadVal(pool948 + 0x28ull, pBits) || !safeReadVal(pool948 + 0x30ull, pMask) ||
                !pArr || !pBits)
                return 0;
            uint32_t bitsVal = 0;
            if (!safeReadVal(pBits + static_cast<uint64_t>(idx16) * 4ull, bitsVal) || ((~bitsVal) & pMask) != 0u)
                return 0;
            if (!fromChild17) {
                childSubD0 = d0Full;
                fromChild17 = true;
            }
            cur = pArr + static_cast<uint64_t>(idx16) * pStride;
            continue;
        }
        return 0;
    }
    if (!validKey || (keyLo == 0 && keyHi == 0)) return 0;
    const uint64_t doorId = hash128To64(keyLo, keyHi);
    if (doorId == 0) return 0;
    if (nativeExists(kHasDoorBeenRegisteredNative) && lh::invoke<BOOL>(kHasDoorBeenRegisteredNative, doorId) == FALSE)
        return 0;
    return doorId;
}

// ---- Precondition guards for handlers with nullable ECS / sub-object derefs ----------------------------------------

inline bool canMutateVehModItems(Entity veh) { return ecsVehComp(veh, 0x1Eu) != 0; }
inline bool canSetVehicleHandbrake(Entity veh) { return ecsVehComp(veh, 0x0Cu) != 0; }
inline bool canSetTyresCanBurst(Entity veh) { return ecsVehComp(veh, 0x17u) != 0 && ecsVehComp(veh, 0x32u) != 0; }

inline bool canQueryVehicleWindow(Entity veh) {
    const uint64_t comp = ecsBextrComp(veh, 0x61u);
    if (!comp) return false;
    uint64_t modelInfoRef = 0, physRef = 0;
    if (!safeReadVal(comp + 0x08ull, modelInfoRef) || !safeReadVal(comp + 0x18ull, physRef)) return false;
    modelInfoRef &= ~0xFull;
    return modelInfoRef != 0 && physRef != 0 && probeRange(modelInfoRef + 0x20ull, 0x20u);
}

inline bool canQueryLawVehicle(Entity veh) {
    if (!veh.valid() || ENTITY::DOES_ENTITY_EXIST(veh) == FALSE || ENTITY::IS_ENTITY_A_VEHICLE(veh) == FALSE)
        return false;
    return ecsVehComp(veh, 0x0Du) != 0 || hasLawVehModelInfo(veh);
}

inline bool isAnimalSafe(Entity ped) {
    return ped.valid() && ENTITY::DOES_ENTITY_EXIST(ped) != FALSE && PED::IS_PED_HUMAN(ped) == FALSE &&
           nativeExists(kGetIsAnimalNative) && lh::invoke<BOOL>(kGetIsAnimalNative, ped) != FALSE;
}

inline bool isDangerousAnimalSafe(Entity ped) {
    if (!isAnimalSafe(ped) || !nativeExists(kGetIsDangerousAnimalNative)) return false;
    const uint64_t comp = ecsPedComp(ped, 0x05u);
    uint64_t animalMeta = 0;
    if (!comp || !safeReadVal(comp + 0x1A0ull, animalMeta) || !probeRange(animalMeta, 4u)) return false;
    return lh::invoke<BOOL>(kGetIsDangerousAnimalNative, ped) != FALSE;
}

inline bool isLargeAnimalSafe(Entity ped) {
    if (!isAnimalSafe(ped) || !nativeExists(kGetIsLargeAnimalNative)) return false;
    const uint64_t comp = ecsPedComp(ped, 0x05u);
    if (!comp || !probeRange(comp + 0xECull, 4u)) return false;
    return lh::invoke<BOOL>(kGetIsLargeAnimalNative, ped) != FALSE;
}

inline bool canUsePedWetness(Entity ped) { return ecsPedComp(ped, 0x22u) != 0; }
inline bool canUsePedIntelligence(Entity ped) { return ecsPedComp(ped, 0x46u) != 0; }
inline bool canUsePedKitData(Entity ped) {
    return ped.valid() && ENTITY::DOES_ENTITY_EXIST(ped) != FALSE && PED::IS_PED_HUMAN(ped) != FALSE &&
           ecsPedComp(ped, 0x07u) != 0 && hasScriptThreadTable();
}
inline bool canApplyOutfitCollection(Entity ped) {
    return ped.valid() && ENTITY::DOES_ENTITY_EXIST(ped) != FALSE && PED::IS_PED_HUMAN(ped) != FALSE &&
           ecsPedComp(ped, 0x12u) != 0;
}
inline bool canUsePedSky(Entity ped) { return ecsPedComp(ped, 0x2Cu) != 0; }
inline bool canUsePedSeat(Entity ped) { return ecsBextrComp(ped, 0x77u) != 0; }

inline bool canDamageObjectFrag(Entity obj) {
    const uint64_t comp = ecsBextrComp(obj, 0x61u);
    if (!comp) return false;
    uint64_t phys = 0;
    if (!safeReadVal(comp + 0x18ull, phys) || !phys) return false;
    uint64_t frag = 0, skel = 0;
    if (!safeReadVal(phys + 0x1A8ull, frag) || !frag || !safeReadVal(phys + 0x170ull, skel) || !skel) return false;
    uint64_t boneArr = 0;
    return safeReadVal(frag + 0x28ull, boneArr) && boneArr != 0;
}

}  // namespace luzlink::game::ecs
