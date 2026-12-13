// LuzLink plugin: S3.10 streaming, distance parking and collision pre-loading (the partner blip is plugin/comms.cpp).
// Script fiber only: wraps core::StreamingController with verified GTA VI 1.0.2.1 STREAMING / ENTITY / MAP natives
// (docs/research/streaming.md).
#pragma once
#include <cstdint>
#include <string>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/streaming.h"

namespace luzlink::game {

class StreamingManager {
public:
    struct Info {
        StreamingConfig config;
        StreamingStats stats;
        bool farBlipActive = false;
    };

    void load(const std::wstring& iniPath);
    const StreamingConfig& config() const { return ctrl_.config(); }
    void setEnabled(bool on, const std::wstring& iniPath);
    void setFarBlip(bool on, const std::wstring& iniPath);
    void setHideDist(float hideDistM, const std::wstring& iniPath);

    // Resets streaming state (safe on leave/reconnect/reload).
    // S10.1 draws the far-range blip and reports here whether it is up (for the card and diagnostics).
    void noteFarBlip(bool shown) { blipShown_ = shown; }
    void reset();

    // Feeds an incoming Msg::FarPresence sample from the remote peer.
    void onFarPresence(const FarPresenceState& st, uint32_t now);

    // Evaluates one script tick: requests collision, sends 1 Hz Msg::FarPresence (StateKey 9),
    // and returns the core StreamingDecision for Puppet parking / SyncMonitor muting / near-stream throttling.
    StreamingDecision tick(Link& link, uint32_t now, Puppet& puppet, bool skyCamActive, bool peerPaused,
                           bool hasPeerPos, Vec3 peerPos);

    bool throttleNear() const { return lastDecision_.throttleNear; }
    bool muteSyncMonitor() const { return lastDecision_.muteSyncMonitor; }
    bool parkPuppet() const { return lastDecision_.parkPuppet; }
    bool freezeForCollision() const { return lastDecision_.freezeForCollision; }
    bool hasPeerFarPresence() const { return ctrl_.hasPeerFarPresence(); }
    const FarPresenceState& peerFarPresence() const { return ctrl_.peerFarPresence(); }
    void noteNearPacketSaved() { ctrl_.noteNearPacketSaved(); }
    Info info(uint32_t now) const;

private:
    FarPresenceState readLocalFarPresence(Entity me, uint32_t now, bool inFarMode) const;

    StreamingController ctrl_{};
    StreamingDecision lastDecision_{};
    bool blipShown_ = false;
};

}  // namespace luzlink::game
