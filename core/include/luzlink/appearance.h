// LuzLink core: S2.6 player appearance (docs/aussehen.md, docs/research/aussehen.md).
//
// Pure core without game or Windows headers: used by the plugin, fakepeer and offline tests (coretest).
// Synchronises three layers of a GTA VI ped's look strictly on the ped itself (never mutating story PERSCHAR records):
//   1. Base outfit & entity appearance hashes (_GET_EQUIPPED_OUTFIT_FOR_PED, _GET_ENTITY_APPEARANCE_HASH)
//   2. Equipped kit list (clothing, hair, tattoos, jewelry, glasses — _GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED / outfit
//      collection apply via LuzHook's getPedOutfitKits / applyPedOutfitKits)
//   3. Dynamic surface state (dirt, wetness, hair wetness, sweat, blood / damage cleanliness)
//
// Travels reliably over Ev::Appearance in co-op sessions (immediate on connect, role/body swap, outfit/kit change;
// surface updates gated by delta >= 5% and a 1 Hz rate limit), and as Msg::Appearance in live ghost & recordings.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/interp.h"
#include "luzlink/wire.h"

namespace luzlink {

constexpr uint8_t kAppearanceWireVersion = 1;
constexpr size_t kMaxOutfitKits = 128;
constexpr uint8_t kCleanlinessUnknown = 0xFF;
constexpr float kSurfaceStep = 0.002f;   // 0..131.070 in 0.002 steps: exact 0.0, 1.0 (500) and 100.0 (50000)
constexpr float kSurfaceMax = 131.0f;

// SurfaceState::flags
constexpr uint8_t kSurfaceHasDirt = 1 << 0;
constexpr uint8_t kSurfaceHasWetness = 1 << 1;
constexpr uint8_t kSurfaceHasSweat = 1 << 2;
constexpr uint8_t kSurfaceHasBlood = 1 << 3;
constexpr uint8_t kSurfaceHasCleanliness = 1 << 4;

// AppearanceState::flags
constexpr uint8_t kAppearHasOutfit = 1 << 0;
constexpr uint8_t kAppearHasKits = 1 << 1;
constexpr uint8_t kAppearHasSurface = 1 << 2;
constexpr uint8_t kAppearFull = 1 << 3;

struct OutfitKit {
    uint32_t kit = 0;      // kit / item hash (clothing, hair, tattoo, jewelry, glasses)
    uint32_t variant = 0;  // variant / palette sub-hash (0 when default)
    uint32_t flags = 0;    // engine metadata dword 2
    uint32_t extra = 0;    // engine metadata dword 3

    bool operator==(const OutfitKit& o) const {
        return kit == o.kit && variant == o.variant && flags == o.flags && extra == o.extra;
    }
    bool operator!=(const OutfitKit& o) const { return !(*this == o); }
    bool operator<(const OutfitKit& o) const {
        if (kit != o.kit) return kit < o.kit;
        if (variant != o.variant) return variant < o.variant;
        if (flags != o.flags) return flags < o.flags;
        return extra < o.extra;
    }
};

struct SurfaceState {
    float dirt = 0.f;           // _GET_PED_DIRT_LEVEL (0..1)
    float wetness = 0.f;        // _GET_PED_WETNESS_LEVEL (0..1)
    float wetnessAmount = 0.f;  // _GET_PED_WETNESS_AMOUNT (0..1)
    float sweat = 0.f;          // _GET_PED_SWEAT (0..1 or 0..100)
    float blood = 0.f;          // synthetic / hit blood overlay level (0..1)
    uint8_t cleanliness = kCleanlinessUnknown;  // _GET_PED_DAMAGE_CLEANLINESS (0..3, or kCleanlinessUnknown)
    uint8_t flags = 0;

    bool hasAny() const { return flags != 0; }
};

struct AppearanceState {
    uint32_t timeMs = 0;
    uint32_t revision = 0;
    uint64_t model = 0;                 // 64-bit ped model key (0 = model-agnostic override, e.g. fakepeer surface)
    uint32_t outfitHash = 0;            // PED::_GET_EQUIPPED_OUTFIT_FOR_PED
    uint32_t appearanceHash = 0;        // ENTITY::_GET_ENTITY_APPEARANCE_HASH
    uint32_t perscharOutfitHash = 0;    // read-only diagnostic / fallback from PERSCHAR::_GET_ACTIVE_PERSCHAR_OUTFIT_HASH
    uint8_t flags = 0;
    std::vector<OutfitKit> kits;
    SurfaceState surface;
};

struct AppearanceConfig {
    bool enabled = true;
    bool syncSurface = true;
    bool probe = true;
    float surfaceDelta = 0.05f;           // 5% delta threshold on 0..1 scale (scales to 5.0 on 0..100 scale)
    uint32_t surfaceMinIntervalMs = 1000; // max 1 Hz for surface-only updates
    uint32_t outfitMinIntervalMs = 150;   // brief debounce for rapid wardrobe browsing
    uint32_t surfaceHoldMs = 2000;        // periodic re-apply so GTA VI drying/fading doesn't drift the puppet
    uint32_t outfitRetryMs = 1500;        // retry interval if apply failed right after spawn
    uint8_t maxOutfitRetries = 3;
};

// Canonicalises kits (drops zero hashes, sorts deterministically, deduplicates by (kit, variant), caps at
// kMaxOutfitKits), clamps & quantises surface values (NaN/Inf/negative -> 0), validates cleanliness (0..3 or
// kCleanlinessUnknown), and recomputes presence flags.
void sanitizeAppearance(AppearanceState& s);

// Deterministic 32-bit FNV-1a digest over model, outfit hashes and canonical (kit, variant) pairs.
uint32_t appearanceDigest(const AppearanceState& s);

// True when two canonical states match on model, outfit/appearance hashes and equipped (kit, variant) list.
bool sameOutfitAndKits(const AppearanceState& a, const AppearanceState& b);

// True when any enabled surface channel differs by >= delta, crosses 0 <-> >0, or changes cleanliness.
bool surfaceDiffers(const SurfaceState& a, const SurfaceState& b, float delta);

// Wire codec: reliable == true uses [Msg::Event, Ev::Appearance], reliable == false uses [Msg::Appearance] (for live
// ghost over SimNet and .lzlg recordings). Decoding is strictly bounds-checked and rejects malformed packets.
std::vector<uint8_t> encodeAppearancePacket(const AppearanceState& s, bool reliable);
bool decodeAppearancePacket(const std::vector<uint8_t>& bytes, AppearanceState& out, bool reliable);

// ---- Sender change detector & rate limiter ----------------------------------------------------------------------

enum class AppearanceTrigger : uint8_t { None = 0, Forced, Model, Outfit, Kits, Surface };
const char* appearanceTriggerName(AppearanceTrigger t);

class AppearanceSender {
public:
    void reset();
    void forceResend() { force_ = true; }

    // Sanitises CURRENT (stripping surface when cfg.syncSurface is false), checks whether it should be sent now, and
    // if so stamps revision and returns the trigger reason (else AppearanceTrigger::None).
    AppearanceTrigger poll(AppearanceState& current, uint32_t nowMs, const AppearanceConfig& cfg);

    bool hasSent() const { return hasSent_; }
    const AppearanceState& lastSent() const { return last_; }
    uint32_t sendCount() const { return sends_; }

private:
    AppearanceState last_{};
    bool hasSent_ = false;
    bool force_ = true;
    uint32_t revision_ = 0;
    uint32_t lastSendMs_ = 0;
    uint32_t lastOutfitSendMs_ = 0;
    uint32_t sends_ = 0;
};

// ---- Receiver track (works for immediate reliable events AND delayed live-ghost / recording playback) -----------

class AppearanceTrack {
public:
    void clear();
    // Immediate delivery (reliable Ev::Appearance in co-op): becomes active at once.
    void pushImmediate(const AppearanceState& s);
    // Timestamped delivery (Msg::Appearance in live ghost / recordings): held until playout reaches s.timeMs.
    void pushTimed(const AppearanceState& s);
    // Advances timed queue up to PLAYOUT_MS and returns the active state (nullptr when none received yet).
    const AppearanceState* sample(uint32_t playoutMs, bool timed);
    const AppearanceState* latest() const { return hasCurrent_ ? &current_ : nullptr; }
    uint32_t receivedCount() const { return received_; }

private:
    std::vector<AppearanceState> pending_;
    AppearanceState current_{};
    bool hasCurrent_ = false;
    uint32_t received_ = 0;
};

// ---- Pure apply planner for the puppet ped ----------------------------------------------------------------------

struct AppearancePlan {
    bool applyOutfit = false;        // outfit hash or equipped kit list needs to be applied to this ped
    bool applyDirt = false;
    bool applyWetness = false;
    bool keepWetThisFrame = false;   // call SET_PED_WETNESS_ENABLED_THIS_FRAME every frame while wet > 0
    bool applySweat = false;
    bool applyCleanliness = false;
    bool applyBlood = false;
    bool modelMismatch = false;      // target.model != 0 && pedModel != 0 && target.model != pedModel
    bool newPed = false;             // ped identity changed (spawn, adopt, body swap)

    bool hasAnyWork() const {
        return applyOutfit || applyDirt || applyWetness || keepWetThisFrame || applySweat || applyCleanliness ||
               applyBlood;
    }
};

class AppearanceApplier {
public:
    void reset();
    void invalidatePed();
    void forceReapplyOutfit() { hasAppliedOutfit_ = false; }

    // Decides what needs to be applied to (pedA, pedB, pedModel) right now. Never mutates story PERSCHAR records.
    AppearancePlan plan(uint64_t pedA, uint64_t pedB, uint64_t pedModel, const AppearanceState& target, bool hasTarget,
                        uint32_t nowMs, const AppearanceConfig& cfg);

    // Records the outcome of executing the plan on the game side.
    void markApplied(uint64_t pedA, uint64_t pedB, uint64_t pedModel, const AppearanceState& target,
                     const AppearancePlan& executed, bool outfitOk, uint32_t nowMs);

    uint32_t appliedOutfits() const { return outfitsApplied_; }
    uint32_t failedOutfits() const { return outfitsFailed_; }
    uint32_t appliedSurfaces() const { return surfacesApplied_; }
    bool lastOutfitOk() const { return lastOutfitOk_; }

private:
    uint64_t pedA_ = 0, pedB_ = 0, pedModel_ = 0;
    bool hasPed_ = false;

    AppearanceState applied_{};
    bool hasAppliedOutfit_ = false;
    bool hasAppliedSurface_ = false;
    uint32_t lastOutfitAttemptMs_ = 0;
    uint32_t lastSurfaceApplyMs_ = 0;
    uint32_t failedDigest_ = 0;
    bool hasFailed_ = false;
    uint8_t retries_ = 0;
    bool lastOutfitOk_ = false;
    uint32_t outfitsApplied_ = 0;
    uint32_t outfitsFailed_ = 0;
    uint32_t surfacesApplied_ = 0;
};

// Compact human-readable diagnostic summary (for F4 card & diag-*.txt).
std::string formatAppearanceShort(const AppearanceState& s, bool german = false);

}  // namespace luzlink
