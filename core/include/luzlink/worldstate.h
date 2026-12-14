// LuzLink core: S3.9 runtime story/world state sync (docs/weltzustand.md, docs/research/weltzustand.md).
// Host -> Guest Snapshot + minimal Diff over reserved Ev::WorldState = 31 for:
//   - 64-bit GTA VI IPL hashes (requested / removed in the engine IPL Swiss-Table),
//   - Interior EntitySets addressed by world anchor coordinate + 32-bit EntitySet hash,
//   - Story flow digest (early mismatch hint before S8.1 save transfer).
// Pure core without game headers: tracks guest baseline before applying host overrides so session leave or hot-reload
// restores the guest's exact original world state cleanly.
#pragma once
#include <cstdint>
#include <map>
#include <vector>

#include "luzlink/events.h"
#include "luzlink/state.h"

namespace luzlink {

enum class WorldStateAction : uint8_t {
    Snapshot = 1,    // Host -> Guest full authoritative state (sent on connect, reconnect, or epoch bump)
    Diff = 2,        // Host -> Guest minimal delta (only changed IPLs / Interior EntitySets / story digest)
    AckRequest = 3,  // Guest -> Host resync request (S12.6 / reconnect hook)
};

constexpr size_t kMaxSyncedIpls = 240;
constexpr size_t kMaxSyncedInteriorSets = 128;

// One 64-bit IPL entry (GTA VI STREAMING::REQUEST_IPL_HASH / REMOVE_IPL / IS_IPL_ACTIVE_HASH take full 64-bit keys).
struct IplEntry {
    uint64_t hash = 0;
    bool active = false;  // true = requested/active, false = explicitly removed

    bool operator==(const IplEntry&) const = default;
};

// One Interior EntitySet entry, addressed by interior anchor coordinate (cm-quantized) + 32-bit EntitySet hash so
// host and guest resolve the same interior independently of local CInteriorProxy pool handles.
struct InteriorSetEntry {
    Vec3 anchorPos{};       // world position inside the interior (quantized to 0.1 m buckets for keying)
    uint32_t setHash = 0;   // 32-bit EntitySet hash
    bool active = false;    // true = active, false = deactivated

    bool operator==(const InteriorSetEntry&) const = default;
};

// Stable composite key for InteriorSetEntry (quantized to 1 m grid for anchor matching + setHash).
struct InteriorSetKey {
    int32_t ax = 0, ay = 0, az = 0;  // 1-metre quantized anchor bucket
    uint32_t setHash = 0;

    auto operator<=>(const InteriorSetKey&) const = default;
};

InteriorSetKey makeInteriorSetKey(Vec3 anchorPos, uint32_t setHash);

// Reliable event carried on Ev::WorldState (31).
struct WorldStateEvent {
    WorldStateAction action = WorldStateAction::Snapshot;
    uint32_t epoch = 0;        // bumped on each host reset / fresh snapshot
    uint32_t seq = 0;          // monotone per-epoch sequence number
    uint64_t storyDigest = 0;  // optional host story flow fingerprint (0 = unavailable)
    std::vector<IplEntry> ipls;
    std::vector<InteriorSetEntry> interiorSets;

    bool operator==(const WorldStateEvent&) const = default;
};

std::vector<uint8_t> encodeEvent(const WorldStateEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, WorldStateEvent& out);

// Canonicalizes IPL and InteriorSet lists (drops zero/invalid hashes, sorts, deduplicates, caps at 128).
void sanitizeWorldStateEvent(WorldStateEvent& e);

struct WorldStateConfig {
    bool enabled = true;        // [world] world_state
    bool syncIpls = true;       // [world] world_ipls
    bool syncInteriors = true;  // [world] world_interiors
    bool restoreOnLeave = true; // restore guest's baseline IPLs & interior entity sets when leaving
    bool probe = false;         // [world] world_state_probe
};

// Concrete game operations returned to the plugin adapter (script fiber executes them).
struct WorldStateApplyOps {
    std::vector<uint64_t> requestIpls;
    std::vector<uint64_t> removeIpls;
    std::vector<InteriorSetEntry> activateSets;
    std::vector<InteriorSetEntry> deactivateSets;

    bool empty() const {
        return requestIpls.empty() && removeIpls.empty() && activateSets.empty() && deactivateSets.empty();
    }
};

struct WorldStateStats {
    bool host = true;
    uint32_t epoch = 0;
    uint32_t seq = 0;
    uint16_t trackedIpls = 0;
    uint16_t activeIpls = 0;
    uint16_t trackedSets = 0;
    uint16_t activeSets = 0;
    uint16_t guestOverridesIpl = 0;
    uint16_t guestOverridesSet = 0;
    uint32_t snapshotsSent = 0;
    uint32_t diffsSent = 0;
    uint32_t snapshotsRecv = 0;
    uint32_t diffsRecv = 0;
    uint32_t opsApplied = 0;
    uint32_t opsRestored = 0;
    uint64_t hostStoryDigest = 0;
    uint64_t localStoryDigest = 0;
    uint64_t worldDigest = 0;
    bool storyMismatch = false;
    bool usingSdkBridge = false;
};

class WorldStateSync {
public:
    void configure(const WorldStateConfig& cfg);
    const WorldStateConfig& config() const { return cfg_; }

    // Resets session state. On the guest, returns restore ops for all overridden IPLs/sets before clearing.
    WorldStateApplyOps reset(bool host);

    // Host side: updates the host's observed runtime IPLs, interior sets and optional story flow digest.
    // Produces Snapshot on first call (or after forceSnapshot), otherwise a minimal Diff only if something changed.
    // Returns true when OUTEVENT should be posted reliably via Link::post().
    bool updateHost(const std::vector<IplEntry>& observedIpls,
                    const std::vector<InteriorSetEntry>& observedSets, uint64_t storyDigest,
                    bool forceSnapshot, WorldStateEvent& outEvent);

    // Host side: builds a full Snapshot of the currently tracked host state (e.g. on AckRequest / reconnect).
    bool buildHostSnapshot(WorldStateEvent& outEvent);

    // Guest side: sets local story digest (for S8.1 early mismatch indicator).
    void setLocalStoryDigest(uint64_t digest);

    // Guest side: records baseline state for an IPL / InteriorSet BEFORE LuzLink mutates it (first-write wins).
    void recordGuestIplBaseline(uint64_t hash, bool wasActive);
    void recordGuestSetBaseline(const InteriorSetEntry& entry, bool wasActive);

    // Guest side: ingests a Host Snapshot or Diff and computes the exact game operations needed to converge.
    // Returns false if stale/invalid/disabled or if called on host.
    bool onRemoteEvent(const WorldStateEvent& ev, WorldStateApplyOps& outOps);

    // Guest side: returns inverse operations to restore every IPL and Interior EntitySet modified during the session.
    WorldStateApplyOps buildRestoreOps();

    // Builds an AckRequest event (guest -> host resync hook).
    WorldStateEvent makeResyncRequest() const;

    // Deterministic 64-bit FNV-1a digest of currently known world state.
    uint64_t worldDigest() const;

    bool hasGuestIplBaseline(uint64_t hash) const { return guestIplBaseline_.count(hash) != 0; }
    bool hasGuestSetBaseline(Vec3 anchorPos, uint32_t setHash) const {
        return guestSetBaseline_.count(makeInteriorSetKey(anchorPos, setHash)) != 0;
    }

    const std::map<uint64_t, bool>& ipls() const { return ipls_; }
    const std::map<InteriorSetKey, InteriorSetEntry>& interiorSets() const { return sets_; }
    WorldStateStats stats() const;

private:
    WorldStateConfig cfg_{};
    bool host_ = true;
    uint32_t epoch_ = 0;
    uint32_t seq_ = 0;
    bool haveSnapshot_ = false;

    std::map<uint64_t, bool> ipls_;
    std::map<InteriorSetKey, InteriorSetEntry> sets_;

    // Guest baseline: remembers original local state before LuzLink touched each IPL or Interior EntitySet.
    std::map<uint64_t, bool> guestIplBaseline_;
    std::map<InteriorSetKey, InteriorSetEntry> guestSetBaseline_;

    uint64_t hostStoryDigest_ = 0;
    uint64_t localStoryDigest_ = 0;

    uint32_t snapshotsSent_ = 0;
    uint32_t diffsSent_ = 0;
    uint32_t snapshotsRecv_ = 0;
    uint32_t diffsRecv_ = 0;
    uint32_t opsApplied_ = 0;
    uint32_t opsRestored_ = 0;
};

// S12.10 / OV-16: Time-sliced Swiss-table IPL scanner (256 groups * 0x210 = ~132 KiB per tick -> 16 slices).
struct IplSliceConfig {
    static constexpr uint32_t kGroupsPerSlice = 256u;
    static constexpr uint32_t kMaxGroups = 4096u;
    static constexpr size_t kGroupStride = 0x210u;
    static constexpr size_t kMaxSlices = kMaxGroups / kGroupsPerSlice;
};

class IplSliceAccumulator {
public:
    void reset(uint32_t totalGroups = 0);
    bool active() const { return active_; }
    uint32_t totalGroups() const { return totalGroups_; }
    uint32_t cursor() const { return cursor_; }
    uint32_t nextChunkCount() const {
        if (!active_ || cursor_ >= totalGroups_) return 0;
        const uint32_t rem = totalGroups_ - cursor_;
        return rem < IplSliceConfig::kGroupsPerSlice ? rem : IplSliceConfig::kGroupsPerSlice;
    }
    // Parses rawGroups[0 .. groupCount * 0x210). Returns true when final slice commits to outEntries.
    bool stepRawGroups(const uint8_t* rawGroups, uint32_t groupCount, size_t maxEntries,
                       std::vector<IplEntry>& outEntries);

private:
    bool active_ = false;
    uint32_t totalGroups_ = 0;
    uint32_t cursor_ = 0;
    std::vector<IplEntry> staging_;
};

}  // namespace luzlink
