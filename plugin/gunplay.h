// LuzLink plugin: S5.4 thrown and launched projectiles, and the [combat] settings of S5.2-S5.4 (docs/kampf.md).
// Script fiber only. Own projectiles are followed and reported; the partner's are shown as harmless props.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "game.h"
#include "luzlink/link.h"
#include "luzlink/throwables.h"
#include "luzlink/weapons.h"

namespace luzlink::game {

class ExplosionController;

struct GunplayConfig {
    bool aim = true;         // [combat] aim: the puppet raises its weapon when the partner aims
    bool armIk = true;       // [combat] arm_ik: arms towards the aim while standing
    bool throwables = true;  // [combat] throwables: projectiles seen by both
    bool probe = false;      // [combat] probe: every projectile in LuzHook.log
};

class GunplayController {
public:
    struct Info {
        GunplayConfig config;
        GunplayStats stats;  // the controller's share: throws and blasts
        uint32_t tracked = 0, remote = 0;
    };

    void load(const std::wstring& iniPath);
    const GunplayConfig& config() const { return cfg_; }
    void setAim(bool on, const std::wstring& iniPath);
    void setArmIk(bool on, const std::wstring& iniPath);
    void setThrowables(bool on, const std::wstring& iniPath);

    // Deletes every prop and forgets every projectile (new session, F9, unload).
    void reset();
    // A decoded throw event of the partner.
    void onEvent(const ThrowEvent& ev, uint32_t now);
    // Once per tick in a network session, before ExplosionController::tick (which it silences for its own blasts).
    // SHOTS: the local shot counter (LocalReader::shots).
    void tick(Link& link, ExplosionController& explosions, uint16_t shots, uint32_t now, bool suspended);

    Info info() const;

private:
    struct Tracked {  // one of our projectiles the game showed
        int token = 0;
        uint32_t weapon = 0;
        Entity entity{};  // may be empty: then the query is all we know of it
    };
    struct Prop {  // one of the partner's, as we show it
        uint16_t throwId = 0;
        Entity entity{};
        float floorZ = 0;
        bool failed = false;
        AsyncSpawn spawn;  // the prop is still on its way
    };

    void followOwn(Link& link, ExplosionController& explosions, uint16_t shots, uint32_t now);
    void showRemote(uint32_t now);
    void stepProp(const ThrowReceiver::Item& item, Vec3 at, Prop& prop);  // over a few ticks
    void dropProps();

    GunplayConfig cfg_{};
    ThrowSender sender_;
    ThrowReceiver receiver_;
    std::vector<Tracked> tracked_;
    std::vector<Prop> props_;
    GunplayStats stats_{};
    uint16_t shots_ = 0;
    bool haveShots_ = false;
    bool propsWarm_ = false;
    uint32_t weapon_ = 0, weaponAt_ = 0;  // the last thrown or launched weapon in hand
    int token_ = 0;
    int logs_ = 0;
};

}  // namespace luzlink::game
