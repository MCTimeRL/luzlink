// LuzLink plugin: the flight over the city when you join (0.5.0), as the game does it between Jason and Lucia: up in
// three hops, a pan at the top, down in three hops. A script camera (CREATE_CAMERA_WITH_PARAMS, RENDER_SCRIPT_CAMS,
// tried in game: C2), moved by hand every frame. While it is up, the ghost puts you beside the host.
#pragma once
#include <cstdint>

#include "luzlink/presentation.h"
#include "luzlink/state.h"

namespace luzlink {

class SkyCam {
public:
    void start(Vec3 from);  // up from where you stand
    void land(Vec3 at);     // where it comes down (it pans there first); once it is at the top
    void abort();           // down where it is
    void tick();            // every frame
    bool active() const { return phase_ != Phase::Off; }
    // At the top and still waiting for land(): the moment to move you, unseen.
    bool waiting() const { return phase_ == Phase::Top && !haveTarget_; }
    // S11.2: current flight phase and elapsed ms within that phase.
    SkyPhase skyPhase() const { return static_cast<SkyPhase>(static_cast<uint8_t>(phase_)); }
    uint32_t phaseElapsedMs(uint32_t now) const { return phase_ == Phase::Off ? 0u : static_cast<uint32_t>(now - t0_); }

private:
    enum class Phase : uint8_t { Off, Up, Top, Pan, Down, Exit };
    void put(Vec3 p);
    void go(Phase p);

    Phase phase_ = Phase::Off;
    int cam_ = -1;
    uint32_t t0_ = 0, startedAt_ = 0;
    Vec3 origin_{}, target_{}, at_{};
    bool haveTarget_ = false;
};

}  // namespace luzlink
