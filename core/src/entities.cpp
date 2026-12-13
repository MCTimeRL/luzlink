#include "luzlink/entities.h"

namespace luzlink {
namespace {
uint32_t key(NetId id) { return 0x10000u | id; }
bool valid(const EntityFrame& f) {
    auto finite = [](Vec3 v, float limit) {
        return std::abs(v.x) <= limit && std::abs(v.y) <= limit && std::abs(v.z) <= limit;
    };
    return finite(f.pos, kWorldLimit) && finite(f.vel, 327.67f) && finite(f.rot, 327.67f) &&
           std::abs(f.steering) <= 1.f && f.gait < Move::Count;
}
bool post(Link& link, const SharedThing& s, Life action, uint32_t epoch) {
    return link.post(entityPacket({action, epoch, s.desc, s.frame}, true));
}
void retire(std::array<uint64_t, 512>& bits, NetId id) {
    bits[(id & 0x7fff) / 64] |= 1ull << (id % 64);
}
}  // namespace

EntityFrame blend(const EntityFrame& a, const EntityFrame& b, float t, float dt) {
    EntityFrame out = a;
    static_cast<VehicleState&>(out) = blend(static_cast<const VehicleState&>(a), b, t, dt);
    out.steering += (b.steering - a.steering) * t;
    return out;
}
EntityFrame extrapolate(const EntityFrame& s, float seconds) {
    EntityFrame out = s;
    static_cast<VehicleState&>(out) = extrapolate(static_cast<const VehicleState&>(s), seconds);
    return out;
}
EntityFrame hold(const EntityFrame& s) {
    EntityFrame out = s;
    out.vel = {};
    if (out.gait == Move::Walk || out.gait == Move::Run || out.gait == Move::Sprint) out.gait = Move::Still;
    return out;
}

size_t EntitySync::count(bool local) const {
    return std::count_if(items_.begin(), items_.end(), [&](auto& p) { return localRange(p.first) == local; });
}
const SharedThing* EntitySync::find(NetId id) const {
    const auto it = items_.find(id);
    return it == items_.end() ? nullptr : &it->second;
}

NetId EntitySync::add(Description desc, EntityFrame first) {
    if (!desc.model || desc.kind > Thing::Pickup || !valid(first) || nextId_ > 0x7fff || count(true) >= kPerSide)
        return 0;
    const NetId id = static_cast<NetId>(nextId_++ | (host_ ? 0 : 0x8000));
    SharedThing& s = items_[id];
    s.mine = true;
    s.desc = desc;
    update(id, first, false);
    return id;
}
bool EntitySync::update(NetId id, EntityFrame f, bool transferable) {
    auto it = items_.find(id);
    if (it == items_.end() || !it->second.mine || !valid(f)) return false;
    f.id = id;
    f.model = it->second.desc.model;
    it->second.frame = f;
    it->second.transferable = transferable;
    return true;
}
bool EntitySync::remove(Link& link, NetId id) {
    auto it = items_.find(id);
    if (it == items_.end() || !it->second.mine) return false;
    auto& s = it->second;
    if (s.epoch && !post(link, s, Life::Delete, s.epoch)) return false;
    link.cancelState(key(id));
    if (!localRange(id)) retire(retired_, id);
    items_.erase(it);
    return true;
}
bool EntitySync::request(Link& link, NetId id) {
    auto it = items_.find(id);
    if (it == items_.end()) return false;
    auto& s = it->second;
    if (s.mine || s.asking || s.confirming || !s.visible || !post(link, s, Life::Ask, s.epoch)) return false;
    s.asking = true;
    return true;
}

bool EntitySync::receive(Link& link, const Link::Delivery& d, uint32_t now) {
    EntityMessage m;
    if (!readEntity(d.data, d.event, m)) return false;
    const NetId id = m.frame.id;
    auto it = items_.find(id);
    if (d.event && m.action == Life::Create) {
        if (it == items_.end()) {
            if (localRange(id) || m.epoch != 1 || count(false) >= kPerSide ||
                (retired_[(id & 0x7fff) / 64] & (1ull << (id % 64)))) return false;
            it = items_.try_emplace(id).first;
            it->second.desc = m.desc;
        }
        auto& s = it->second;
        if (s.visible || s.mine || m.epoch != s.epoch + 1 || m.desc != s.desc) return false;
        s.visible = true;
        s.epoch = m.epoch;
        m.frame.model = s.desc.model;
        s.frame = m.frame;
        s.history.push(s.frame);
        return true;
    }
    if (it == items_.end()) return false;
    auto& s = it->second;
    if (!d.event) {
        if (s.mine || !s.visible || m.epoch != s.epoch || m.desc.kind != s.desc.kind ||
            (s.history.newest() && timeDiff(m.frame.timeMs, s.history.newest()->timeMs) <= 0)) return false;
        m.frame.model = s.desc.model;
        s.frame = m.frame;
        s.history.push(s.frame);
        return true;
    }
    if (m.action == Life::Give) {
        if (!s.asking || s.mine || !s.visible || m.epoch != s.epoch + 1 || m.desc.kind != s.desc.kind ||
            !post(link, s, Life::Confirm, m.epoch)) return false;
        s.epoch = m.epoch;
        s.mine = true;
        s.asking = false;
        s.history.clear();
        s.last.clear();
        s.next = 0;
        m.frame.timeMs = now;  // the next sample is in the new owner's clock
        return update(id, m.frame, false);
    }
    if (m.epoch != s.epoch) return false;
    switch (m.action) {
    case Life::Ask:
        if (!s.mine || !s.visible) return false;
        if (!s.transferable || (s.desc.kind == Thing::Vehicle && (s.frame.seats & 1)))
            return post(link, s, Life::Deny, s.epoch);
        if (!post(link, s, Life::Give, s.epoch + 1)) return false;
        link.cancelState(key(id));
        ++s.epoch;
        s.mine = false;
        s.confirming = true;
        s.history.clear();  // do not blend across different clocks
        return true;
    case Life::Confirm:
        if (!s.confirming) return false;
        s.confirming = false;
        return true;
    case Life::Deny:
        if (!s.asking) return false;
        s.asking = false;
        return true;
    case Life::Hide:
        if (s.mine || !s.visible || s.confirming) return false;
        s.visible = s.asking = false;
        s.history.clear();
        return true;
    case Life::Delete:
        if (s.mine || s.confirming) return false;
        if (!localRange(id)) retire(retired_, id);
        items_.erase(it);
        return true;
    default: return false;
    }
}

void EntitySync::publish(Link& link, const Pacer& pacer, Vec3 peer, uint32_t now) {
    if (link.state() != Link::State::Connected) return;
    for (auto& [id, s] : items_) {
        if (!s.mine) continue;
        const float distance = length(s.frame.pos - peer);
        if (!s.visible) {
            if (distance <= kEnter && post(link, s, Life::Create, s.epoch + 1)) {
                ++s.epoch;
                s.visible = true;
                s.next = 0;
                s.last.clear();
            }
            continue;
        }
        if (distance > kLeave) {
            if (post(link, s, Life::Hide, s.epoch)) {
                link.cancelState(key(id));
                s.visible = false;
            }
            continue;
        }
        if (s.next && timeDiff(now, s.next) < 0) continue;
        const bool driven = s.desc.kind == Thing::Vehicle && (s.frame.seats & 1);
        const Channel channel = driven ? Channel::Vehicle : distance <= 50.f ? Channel::Near : Channel::Far;
        const float hz = driven ? pacer.hz(channel) : std::max(pacer.hz(Channel::Far),
                                                               Pacer::rateFor(distance) * pacer.scale());
        const auto period = static_cast<uint32_t>(std::lround(1000.f / hz));
        s.next = s.next && now - s.next < period ? s.next + period : now + period;
        // Ignore the timestamp when comparing quantized values. Refresh even a parked car after loss.
        EntityMessage m{Life::Create, s.epoch, s.desc, s.frame};
        m.frame.timeMs = 0;
        auto signature = entityPacket(m, false);
        if (signature == s.last && now - s.lastFull < 1000) continue;
        s.last = std::move(signature);
        s.lastFull = now;
        m.frame.timeMs = now;
        link.send(entityPacket(m, false), priorityOf(channel), key(id));
    }
}

Census EntitySync::census() const {
    Census c;
    uint64_t hash = 14695981039346656037ull;
    for (auto& [id, s] : items_) {
        if (!s.visible) continue;
        ++c.count;
        Writer w;
        w.u16(id);
        w.u32(s.epoch);
        w.u8(s.mine == host_);  // absolute owner (host), independent of viewpoint
        w.u8(static_cast<uint8_t>(s.desc.kind));
        w.u64(s.desc.model);
        w.u16(s.desc.colour);
        w.u16(s.desc.variant);
        for (auto b : w.bytes()) hash = (hash ^ b) * 1099511628211ull;
    }
    c.hash = c.count ? hash : 0;
    return c;
}
}  // namespace luzlink
