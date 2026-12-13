#include "luzlink/roles.h"

#include "luzlink/events.h"
#include "luzlink/wire.h"

namespace luzlink {

Lead leadOfModel(uint64_t model) {
    return model == kLuciaModel ? Lead::Lucia : model == kJasonModel ? Lead::Jason : Lead::None;
}
uint64_t modelOfLead(Lead l) { return l == Lead::Lucia ? kLuciaModel : l == Lead::Jason ? kJasonModel : 0; }
Lead otherLead(Lead l) { return l == Lead::Lucia ? Lead::Jason : l == Lead::Jason ? Lead::Lucia : Lead::None; }
const char* leadText(Lead l, bool) { return l == Lead::Lucia ? "Lucia" : l == Lead::Jason ? "Jason" : "?"; }

std::vector<uint8_t> encodeEvent(const RoleEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Role));
    w.u8(static_cast<uint8_t>(e.kind));
    w.u8(static_cast<uint8_t>(e.host));
    w.u8(static_cast<uint8_t>(e.guest));
    w.u32(e.serial);
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& m, RoleEvent& out) {
    if (eventKind(m) != static_cast<uint8_t>(Ev::Role)) return false;
    Reader r(m.data() + 2, m.size() - 2);
    const uint8_t k = r.u8(), h = r.u8(), g = r.u8();
    out.serial = r.u32();
    if (!r.ok() || k < 1 || k > 4 || h > 2 || g > 2) return false;
    out.kind = static_cast<RoleEvent::Kind>(k);
    out.host = static_cast<Lead>(h);
    out.guest = static_cast<Lead>(g);
    return true;
}

void Roles::start(bool host, Lead mine, uint32_t now) {
    (void)now;
    *this = Roles{};
    active_ = true;
    host_ = host;
    if (host) {
        mine_ = mine == Lead::None ? Lead::Jason : mine;
        theirs_ = otherLead(mine_);
        send(RoleEvent::Kind::Assign);
        actions_.push_back({Action::Kind::Become, {}, mine_, ""});  // the host keeps (or gets back) its own
    }
}

void Roles::stop() { *this = Roles{}; }

void Roles::send(RoleEvent::Kind k) {
    RoleEvent e;
    e.kind = k;
    e.host = host_ ? mine_ : theirs_;
    e.guest = host_ ? theirs_ : mine_;
    e.serial = serial_;
    actions_.push_back({Action::Kind::Send, e, Lead::None, ""});
}

void Roles::ask(uint32_t now) {
    if (!active_ || mine_ == Lead::None || myAsk_) return;
    myAsk_ = now ? now : 1;
    send(RoleEvent::Kind::Ask);
    if (host_ && peerAsk_) go(now);
    else actions_.push_back({Action::Kind::Say, {}, Lead::None, peerAsk_ ? "swap: both agree" : "swap: asked, waiting for the other"});
}

void Roles::cancel(uint32_t now) {
    (void)now;
    if (!myAsk_) return;
    myAsk_ = 0;
    send(RoleEvent::Kind::Cancel);
}

void Roles::go(uint32_t now) {
    (void)now;
    serial_++;
    std::swap(mine_, theirs_);
    myAsk_ = peerAsk_ = 0;
    send(RoleEvent::Kind::Go);
    actions_.push_back({Action::Kind::Become, {}, mine_, ""});
    actions_.push_back({Action::Kind::Say, {}, Lead::None, "swapped"});
}

void Roles::onEvent(const RoleEvent& e, uint32_t now) {
    if (!active_) return;
    switch (e.kind) {
    case RoleEvent::Kind::Assign:
        if (host_) return;
        mine_ = e.guest;
        theirs_ = e.host;
        actions_.push_back({Action::Kind::Become, {}, mine_, ""});
        break;
    case RoleEvent::Kind::Ask:
        peerAsk_ = now ? now : 1;
        if (host_ && myAsk_) go(now);
        else actions_.push_back({Action::Kind::Say, {}, Lead::None, "swap: the other asks"});
        break;
    case RoleEvent::Kind::Cancel: peerAsk_ = 0; break;
    case RoleEvent::Kind::Go:
        if (host_ || e.serial <= serial_) return;  // only the host decides; a repeat is done once
        serial_ = e.serial;
        mine_ = e.guest;
        theirs_ = e.host;
        myAsk_ = peerAsk_ = 0;
        actions_.push_back({Action::Kind::Become, {}, mine_, ""});
        actions_.push_back({Action::Kind::Say, {}, Lead::None, "swapped"});
        break;
    }
}

void Roles::tick(uint32_t now) {
    if (myAsk_ && now - myAsk_ > kAskMs) {
        myAsk_ = 0;
        send(RoleEvent::Kind::Cancel);
        actions_.push_back({Action::Kind::Say, {}, Lead::None, "swap: no answer"});
    }
    if (peerAsk_ && now - peerAsk_ > kAskMs) peerAsk_ = 0;
}

uint32_t Roles::askLeftMs(uint32_t now) const {
    const uint32_t at = myAsk_ ? myAsk_ : peerAsk_;
    if (!at || now - at >= kAskMs) return 0;
    return kAskMs - (now - at);
}

}  // namespace luzlink
