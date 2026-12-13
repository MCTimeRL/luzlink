// S3.1 adapter, script fiber only. No game handles on the wire.
#pragma once
#include "game.h"
#include "luzlink/entities.h"

namespace luzlink::game {
Entity playerCar();
class SharedWorld {
public:
    void reset(bool host, bool reconnect);
    void receive(Link& link, const Link::Delivery& delivery, uint32_t now);
    void tick(Link& link, const Pacer& pacer, uint32_t now, uint32_t renderTime,
              const PedState* peer, Entity puppet, bool suspended);
    NetId adopt(Entity entity, Thing kind, uint32_t now);
    NetId idOf(Entity entity) const;
    Entity interactionObject(NetId id) const;
    Entity vehicle(NetId id, VehicleState& frame, uint32_t renderTime) const;
    Census census() const { return sync_.census(); }
private:
    struct Binding {
        Entity ref{};
        bool created = false, following = false;
        uint32_t retry = 0, sampled = 0, asked = 0;
        Vec3 pos{};
    };
    void release(Binding& b);
    EntitySync sync_;
    std::map<NetId, Binding> bindings_;
    uint32_t nextScan_ = 0;
};
}  // namespace luzlink::game
