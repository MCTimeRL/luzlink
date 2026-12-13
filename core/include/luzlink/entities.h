// S3.1 shared world. One instance per Link generation. Local game references never enter the core.
#pragma once
#include <map>
#include "luzlink/events.h"
#include "luzlink/interp.h"
#include "luzlink/pacer.h"

namespace luzlink {

using NetId = uint16_t;
enum class Thing : uint8_t { Vehicle, Ped, Object, Pickup };
struct Description {
    Thing kind = Thing::Vehicle;
    uint64_t model = 0;
    uint16_t colour = 0, variant = 0;
    bool operator==(const Description&) const = default;
};

struct EntityFrame : VehicleState {
    Move gait = Move::Still;
    float steering = 0;    // normalized steer bias
    uint16_t seats = 0;   // driver at bit zero
};
EntityFrame blend(const EntityFrame& a, const EntityFrame& b, float t, float dt);
EntityFrame extrapolate(const EntityFrame& s, float seconds);
EntityFrame hold(const EntityFrame& s);

enum class Life : uint8_t { Create, Hide, Delete, Ask, Deny, Give, Confirm };
struct EntityMessage {
    Life action = Life::Create;  // ignored on the state channel
    uint32_t epoch = 0;
    Description desc;            // full on Create, kind only on Give / state
    EntityFrame frame;           // frame.id present even for short control messages
};
std::vector<uint8_t> entityPacket(const EntityMessage& m, bool event);
bool readEntity(const std::vector<uint8_t>& data, bool event, EntityMessage& out);

struct SharedThing {
    Description desc;
    EntityFrame frame;
    StateBuffer<EntityFrame> history;
    bool mine = false, visible = false, asking = false, confirming = false;
    bool transferable = false;  // game policy, refreshed by the current owner
    uint32_t epoch = 0, next = 0, lastFull = 0;
    std::vector<uint8_t> last;
};

struct Census {
    uint64_t hash = 0;
    uint16_t count = 0;
    bool operator==(const Census&) const = default;
};

class EntitySync {
public:
    static constexpr size_t kPerSide = 64;
    static constexpr float kEnter = 140.f, kLeave = 150.f;
    explicit EntitySync(bool host = true) : host_(host) {}
    NetId add(Description desc, EntityFrame first);
    bool update(NetId id, EntityFrame frame, bool transferable);
    bool remove(Link& link, NetId id);
    bool request(Link& link, NetId id);
    // Returns false for malformed, stale, unauthorized or unrelated deliveries.
    bool receive(Link& link, const Link::Delivery& d, uint32_t now);
    void publish(Link& link, const Pacer& pacer, Vec3 peer, uint32_t now);
    const auto& items() const { return items_; }
    const SharedThing* find(NetId id) const;
    Census census() const;
private:
    bool host_;
    uint32_t nextId_ = 1;
    std::map<NetId, SharedThing> items_;
    // Remember deleted remote IDs even when Create order differs from allocation order.
    std::array<uint64_t, 512> retired_{};
    bool localRange(NetId id) const { return (id < 0x8000) == host_; }
    size_t count(bool local) const;
};

}  // namespace luzlink
