// LuzLink plugin: S3.7 explosion, script fire & entity fire controller (script fiber only).
// Uses verified GTA VI 1.0.2.1 FIRE / VEHICLE natives (docs/research/explosionen.md) and core::ExplosionSync.
#pragma once
#include <cstdint>
#include <map>
#include <string>

#include "game.h"
#include "luzlink/explosions.h"
#include "luzlink/link.h"

namespace luzlink::game {

class SharedWorld;
class WantedController;

class ExplosionController {
public:
    struct Info {
        ExplosionConfig config;
        ExplosionStats stats;
    };

    void load(const std::wstring& iniPath);
    const ExplosionConfig& config() const { return sync_.config(); }
    void setEnabled(bool on, const std::wstring& iniPath);
    void setAllowDamage(bool on, const std::wstring& iniPath);
    void setSyncFires(bool on, const std::wstring& iniPath);

    // Resets session state and cleanly extinguishes all active remote fires in the local world.
    void reset(bool host);

    // Handles a decoded Ev::ProjectileExplosion (18) reliable event.
    bool onEvent(const ProjectileExplosionEvent& ev, uint32_t now, bool host, SharedWorld& shared,
                 WantedController& wanted);

    // Runs once per script tick during an active session (bounded, < 0.1 ms avg).
    void tick(Link& link, SharedWorld& shared, uint32_t now, bool suspended);

    // S5.4 (gunplay.h): our own projectile blew up at POS with the game's explosion TYPE; and while projectiles of ours
    // are about, this scanner must not report their blasts at the player's own position.
    bool sendBlast(Link& link, Vec3 pos, int16_t type, uint32_t now);
    void claimBlasts(bool claimed) { claimed_ = claimed; }

    Info info() const;

private:
    void extinguish(const FireStopCommand& cmd);

    ExplosionSync sync_{};
    bool host_ = true;
    uint32_t nextBlastScan_ = 0;
    uint32_t nextFireScan_ = 0;
    bool claimed_ = false;
    std::map<NetId, bool> knownVehDead_;
    std::map<NetId, bool> knownEntFire_;
};

}  // namespace luzlink::game
