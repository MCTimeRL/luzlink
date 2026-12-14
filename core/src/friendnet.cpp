#include "luzlink/friendnet.h"

#include <algorithm>
#include <cstring>

#include "luzlink/crypto.h"

namespace luzlink {

namespace {

constexpr const char* kMacLabel = "LuzLink friends 1 ";
constexpr size_t kMac = 16, kHead = 2 + 4 + 1, kMaxLocal = 4, kMaxInvite = 400, kMaxCandidates = 8;

crypto::Hash macOf(const RoomKey& key, const uint8_t* data, size_t n) {
    std::vector<uint8_t> b(kMacLabel, kMacLabel + std::strlen(kMacLabel));
    b.insert(b.end(), data, data + n);
    return crypto::hmacSha256(key.data(), key.size(), b.data(), b.size());
}

bool sameBytes(const uint8_t* a, const uint8_t* b, size_t n) {
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
    return d == 0;
}

void put16(std::vector<uint8_t>& p, uint16_t v) {
    p.push_back(static_cast<uint8_t>(v >> 8));
    p.push_back(static_cast<uint8_t>(v));
}
void put32(std::vector<uint8_t>& p, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) p.push_back(static_cast<uint8_t>(v >> s));
}
uint16_t get16(const uint8_t* b) { return static_cast<uint16_t>(b[0] << 8 | b[1]); }
uint32_t get32(const uint8_t* b) {
    return static_cast<uint32_t>(b[0]) << 24 | static_cast<uint32_t>(b[1]) << 16 | static_cast<uint32_t>(b[2]) << 8 | b[3];
}

bool alive(FriendStatus s) { return s != FriendStatus::Offline; }

}  // namespace

const char* friendStatusName(FriendStatus s, bool de) {
    switch (s) {
    case FriendStatus::Online: return de ? "online" : "online";
    case FriendStatus::Hosting: return de ? "hostet" : "hosting";
    case FriendStatus::Playing: return de ? "spielt gerade" : "playing";
    case FriendStatus::Joining: return de ? "tritt gerade bei" : "joining";
    default: return de ? "offline" : "offline";
    }
}

RoomKey presenceKeyOf(const std::array<uint8_t, 32>& secret) {
    static const char label[] = "LuzLink room 1 presence ";
    std::vector<uint8_t> b(label, label + sizeof(label) - 1);
    b.insert(b.end(), secret.begin(), secret.end());
    return crypto::sha256(b.data(), b.size());
}

// ---- Packets ---------------------------------------------------------------------------------------------------

std::vector<uint8_t> encodeFriendPacket(const RoomKey& key, const FriendPacket& f) {
    if (f.type < 4 || f.type > 7 || f.side > 1) return {};
    std::vector<uint8_t> p{kRoomPacket, f.type};
    const auto tag = roomTag(key);
    p.insert(p.end(), tag.begin(), tag.end());
    p.push_back(f.side);
    switch (f.type) {
    case 4:
        put32(p, f.seq);
        p.push_back(f.status);
        p.push_back(f.flags);
        put16(p, f.gamePort);
        break;
    case 5:
        put32(p, f.seq);
        p.push_back(f.what);
        p.push_back(f.status);
        break;
    case 6: {
        p.insert(p.end(), f.nonce.begin(), f.nonce.end());
        put16(p, f.gamePort);
        const size_t n = std::min(f.local.size(), kMaxLocal);
        p.push_back(static_cast<uint8_t>(n));
        for (size_t i = 0; i < n; i++) put32(p, f.local[i]);
        break;
    }
    case 7:
        if (f.invite.empty() || f.invite.size() > kMaxInvite) return {};
        p.insert(p.end(), f.nonce.begin(), f.nonce.end());
        put16(p, static_cast<uint16_t>(f.invite.size()));
        p.insert(p.end(), f.invite.begin(), f.invite.end());
        break;
    }
    const crypto::Hash mac = macOf(key, p.data(), p.size());
    p.insert(p.end(), mac.begin(), mac.begin() + kMac);
    return p;
}

bool decodeFriendPacket(const RoomKey& key, const uint8_t* data, size_t n, FriendPacket& out) {
    if (!data || n < kHead + kMac || data[0] != kRoomPacket || data[1] < 4 || data[1] > 7 || data[6] > 1) return false;
    const auto tag = roomTag(key);
    if (!sameBytes(data + 2, tag.data(), 4)) return false;
    const uint8_t* b = data + kHead;
    const size_t body = n - kHead - kMac;
    FriendPacket f;
    f.type = data[1];
    f.side = data[6];
    switch (f.type) {
    case 4:
        if (body != 8) return false;
        f.seq = get32(b), f.status = b[4], f.flags = b[5], f.gamePort = get16(b + 6);
        if (f.status > static_cast<uint8_t>(FriendStatus::Joining)) return false;
        break;
    case 5:
        if (body != 6) return false;
        f.seq = get32(b), f.what = b[4], f.status = b[5];
        if (f.what < 1 || f.what > 4 || f.status > static_cast<uint8_t>(FriendStatus::Joining)) return false;
        break;
    case 6: {
        if (body < 19) return false;
        std::copy_n(b, 16, f.nonce.begin());
        f.gamePort = get16(b + 16);
        const size_t cnt = b[18];
        if (cnt > kMaxLocal || body != 19 + cnt * 4) return false;
        for (size_t i = 0; i < cnt; i++) f.local.push_back(get32(b + 19 + i * 4));
        break;
    }
    case 7: {
        if (body < 19) return false;
        std::copy_n(b, 16, f.nonce.begin());
        const size_t len = get16(b + 16);
        if (!len || len > kMaxInvite || body != 18 + len) return false;
        f.invite.assign(reinterpret_cast<const char*>(b + 18), len);
        break;
    }
    }
    const crypto::Hash mac = macOf(key, data, n - kMac);
    if (!sameBytes(data + n - kMac, mac.data(), kMac)) return false;
    out = std::move(f);
    return true;
}

// ---- FriendNet -------------------------------------------------------------------------------------------------

FriendNet::Peer* FriendNet::find(const PlayerId& id) {
    for (Peer& p : peers_)
        if (p.id == id) return &p;
    return nullptr;
}

const FriendNet::Peer* FriendNet::find(const PlayerId& id) const {
    for (const Peer& p : peers_)
        if (p.id == id) return &p;
    return nullptr;
}

void FriendNet::setFriends(const PlayerId& me, const std::vector<Friend>& list, uint32_t now) {
    (void)now;
    if (me != me_) peers_.clear();
    me_ = me;
    if (seq_ == 1) {  // where this run's counter starts: a restart is not mistaken for an old packet
        crypto::random(reinterpret_cast<uint8_t*>(&seq_), sizeof(seq_));
        seq_ = (seq_ & 0x3FFFFFFFu) | 1u;
    }
    std::vector<Peer> next;
    for (const Friend& f : list) {
        if (f.id == me) continue;
        const RoomKey key = presenceKeyOf(f.secret);
        Peer p;
        if (const Peer* old = find(f.id); old && old->key == key) p = *old;
        p.id = f.id;
        p.key = key;
        p.tag = roomTag(key);
        p.mySide = friendHosts(me, f.id) ? 0 : 1;
        next.push_back(std::move(p));
    }
    peers_ = std::move(next);
    lookupFor_ = -1;
    if (lookupNext_ >= peers_.size()) lookupNext_ = 0;
}

void FriendNet::setSelf(FriendStatus s, uint16_t gamePort, uint32_t now) {
    if (s == self_ && gamePort == gamePort_) return;
    self_ = s;
    gamePort_ = gamePort;
    for (Peer& p : peers_)  // tell them at once
        if (p.heard && alive(p.status) && p.addr) sendStatus(p, p.addr, false, now);
}

void FriendNet::event(Event::Kind k, const Peer& p) {
    Event e;
    e.kind = k;
    e.id = p.id;
    e.status = p.status;
    events_.push_back(std::move(e));
}

std::vector<FriendNet::Event> FriendNet::takeEvents() {
    std::vector<Event> e;
    e.swap(events_);
    return e;
}

void FriendNet::sendStatus(Peer& p, Addr to, bool replyPlease, uint32_t now) {
    FriendPacket f;
    f.type = 4;
    f.side = p.mySide;
    f.seq = ++seq_;
    f.status = static_cast<uint8_t>(self_);
    f.flags = replyPlease ? 1 : 0;
    f.gamePort = gamePort_;
    out_.push_back({to, encodeFriendPacket(p.key, f)});
    p.sentAt = now;
}

void FriendNet::sendRequest(Peer& p, Request what, uint32_t now) {
    if (!p.addr) return;
    FriendPacket f;
    f.type = 5;
    f.side = p.mySide;
    f.seq = ++seq_;
    f.what = static_cast<uint8_t>(what);
    f.status = static_cast<uint8_t>(self_);
    const std::vector<uint8_t> pkt = encodeFriendPacket(p.key, f);
    out_.push_back({p.addr, pkt});
    if (what != Request::Ask) out_.push_back({p.addr, pkt});  // an answer is sent once more: one may be lost
    p.requestSentAt = now;
}

void FriendNet::sendAsk(Peer& p, uint32_t now) {
    if (!p.addr) return;
    FriendPacket f;
    f.type = 6;
    f.side = p.mySide;
    f.nonce = p.askNonce;
    f.gamePort = p.askPort;
    f.local = p.askLocal;
    out_.push_back({p.addr, encodeFriendPacket(p.key, f)});
    p.askAt = now;
}

// SAID: the status a Status packet gave (Offline: this packet gives none).
void FriendNet::heardFrom(Peer& p, Addr from, uint32_t now, FriendStatus said) {
    const bool wasAway = !p.heard || !alive(p.status);
    const FriendStatus before = p.status;
    p.addr = from;
    p.heard = true;
    p.heardAt = now;
    if (alive(said)) p.status = said;
    else if (!alive(p.status)) p.status = FriendStatus::Online;
    if (!wasAway && before != p.status) event(Event::Kind::Changed, p);
    if (wasAway) {
        event(Event::Kind::CameOnline, p);
        sendStatus(p, from, false, now);  // so they know at once too
    }
}

bool FriendNet::onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now) {
    if (!data || !n) return false;
    if (data[0] == kKrpcByte) {
        dht_.onPacket(from, data, n, now);
        return true;
    }
    if (data[0] != kRoomPacket) return false;
    if (n >= kHead && data[1] >= 4 && data[1] <= 7) onRoom(from, data, n, now);
    return true;
}

void FriendNet::onRoom(Addr from, const uint8_t* data, size_t n, uint32_t now) {
    Peer* pp = nullptr;
    for (Peer& p : peers_)
        if (sameBytes(p.tag.data(), data + 2, 4)) pp = &p;
    if (!pp) return;
    Peer& p = *pp;
    FriendPacket f;
    if (!decodeFriendPacket(p.key, data, n, f) || f.side == p.mySide) return;  // ours, mirrored back
    if (now - answerWindowAt_ >= 1000) answerWindowAt_ = now, answersInWindow_ = 0;
    const bool mayAnswer = ++answersInWindow_ <= 40;
    switch (f.type) {
    case 4: {
        if (from == p.addr && p.heard && f.seq == p.lastSeq) return;  // the same packet twice
        p.lastSeq = f.seq;
        p.gamePort = f.gamePort;
        const auto said = static_cast<FriendStatus>(f.status);
        heardFrom(p, from, now, alive(said) ? said : FriendStatus::Online);
        if ((f.flags & 1) && mayAnswer && now - p.sentAt >= 200) sendStatus(p, from, false, now);
        return;
    }
    case 5: {
        heardFrom(p, from, now);
        if (f.seq == p.lastSeq) return;
        p.lastSeq = f.seq;
        switch (static_cast<Request>(f.what)) {
        case Request::Ask:
            if (p.requestIn && now - p.requestInAt < 4000) return;  // the same ask again
            p.requestIn = true;
            p.requestInAt = now;
            p.requestInFrom = static_cast<FriendStatus>(f.status);
            if (!alive(p.requestInFrom)) p.requestInFrom = FriendStatus::Online;
            event(Event::Kind::Requested, p);
            events_.back().status = p.requestInFrom;
            return;
        case Request::Accept:
            if (!p.requestOut) return;
            p.requestOut = false;
            event(Event::Kind::Accepted, p);
            events_.back().status = static_cast<FriendStatus>(f.status);
            return;
        case Request::Decline:
            if (!p.requestOut) return;
            p.requestOut = false;
            event(Event::Kind::Declined, p);
            return;
        case Request::Cancel:
            if (!p.requestIn) return;
            p.requestIn = false;
            event(Event::Kind::Cancelled, p);
            return;
        }
        return;
    }
    case 6: {
        heardFrom(p, from, now);
        if (self_ != FriendStatus::Hosting || invite_.empty() || !mayAnswer) return;  // asked again in a moment
        FriendPacket r;
        r.type = 7;
        r.side = p.mySide;
        r.nonce = f.nonce;
        r.invite = invite_;
        out_.push_back({from, encodeFriendPacket(p.key, r)});
        Event e;
        e.kind = Event::Kind::JoinAsked;
        e.id = p.id;
        e.status = p.status;
        if (f.gamePort) {
            e.gameAddrs.push_back(makeAddr(addrIp(from), f.gamePort));
            for (const uint32_t ip : f.local)
                if (ip && ip != addrIp(from)) e.gameAddrs.push_back(makeAddr(ip, f.gamePort));
        }
        events_.push_back(std::move(e));
        return;
    }
    case 7: {
        if (!p.askUntil || f.nonce != p.askNonce) return;  // not an answer to our ask
        heardFrom(p, from, now);
        p.askUntil = 0;
        Event e;
        e.kind = Event::Kind::JoinCode;
        e.id = p.id;
        e.status = p.status;
        e.code = f.invite;
        events_.push_back(std::move(e));
        return;
    }
    }
}

void FriendNet::tick(uint32_t now) {
    dht_.tick(now);
    for (Link::Out& o : dht_.outbox()) out_.push_back(std::move(o));
    dht_.outbox().clear();
    if (lookupFor_ >= 0 && static_cast<size_t>(lookupFor_) < peers_.size()) {
        Peer& p = peers_[static_cast<size_t>(lookupFor_)];
        for (const Addr a : dht_.take()) {  // the friend, perhaps; or us; or someone long gone
            if (std::find(p.candidates.begin(), p.candidates.end(), a) != p.candidates.end()) continue;
            if (p.candidates.size() >= kMaxCandidates) p.candidates.erase(p.candidates.begin());
            p.candidates.push_back(a);
            if (!(p.heard && alive(p.status) && a == p.addr)) sendStatus(p, a, true, now);
        }
    } else {
        dht_.take();
    }
    // One friend per turn: find the ones away, and stay findable for all.
    if (!peers_.empty() && dht_.haveBootstrap() && !dht_.busy() && (!lookedOnce_ || now - lookupAt_ >= kLookupEveryMs)) {
        for (size_t tries = 0; tries < peers_.size(); tries++) {
            const size_t i = (lookupNext_ + tries) % peers_.size();
            Peer& p = peers_[i];
            const bool away = !(p.heard && alive(p.status));
            const uint32_t again = p.lookups < 4 ? 15000 : kFindAgainMs;
            const bool due = !p.looked || (away && now - p.foundAt >= again) || now - p.announcedAt >= kAnnounceAgainMs;
            if (!due) continue;
            lookedOnce_ = true;
            lookupAt_ = now;
            lookupFor_ = static_cast<int>(i);
            lookupNext_ = i + 1;
            p.looked = true;
            p.foundAt = p.announcedAt = now;
            p.lookups = away ? p.lookups + 1 : 0;
            if (away) p.candidates.clear();
            dht_.forgetSeen();
            dht_.start(roomInfohash(p.key), port_, now);
            for (Link::Out& o : dht_.outbox()) out_.push_back(std::move(o));
            dht_.outbox().clear();
            break;
        }
    }
    for (Peer& p : peers_) {
        const bool on = p.heard && alive(p.status);
        if (on && now - p.heardAt >= kOfflineAfterMs) {
            p.status = FriendStatus::Offline;
            p.requestIn = p.requestOut = false;
            p.askUntil = 0;
            event(Event::Kind::WentOffline, p);
            continue;
        }
        if (on && now - p.sentAt >= kStatusEveryMs) sendStatus(p, p.addr, false, now);
        else if (!on && !p.candidates.empty() && now - p.sentAt >= kStatusEveryMs)
            for (const Addr a : p.candidates) sendStatus(p, a, true, now);
        if (p.requestIn && now - p.requestInAt >= kRequestForMs) {
            p.requestIn = false;
            event(Event::Kind::Cancelled, p);
        }
        if (p.requestOut) {
            if (now - p.requestOutAt >= kRequestForMs) p.requestOut = false;
            else if (now - p.requestSentAt >= 3000 && now - p.requestOutAt < 9000) sendRequest(p, Request::Ask, now);
        }
        if (p.askUntil) {
            if (static_cast<int32_t>(now - p.askUntil) >= 0) p.askUntil = 0;
            else if (now - p.askAt >= kAskEveryMs) sendAsk(p, now);
        }
    }
}

bool FriendNet::request(const PlayerId& id, uint32_t now) {
    Peer* p = find(id);
    if (!p || !p->heard || !alive(p->status) || !p->addr) return false;
    p->requestOut = true;
    p->requestOutAt = now;
    sendRequest(*p, Request::Ask, now);
    return true;
}

bool FriendNet::answer(const PlayerId& id, bool accept, uint32_t now) {
    Peer* p = find(id);
    if (!p || !p->requestIn || !p->addr) return false;
    p->requestIn = false;
    sendRequest(*p, accept ? Request::Accept : Request::Decline, now);
    return true;
}

bool FriendNet::cancel(const PlayerId& id, uint32_t now) {
    Peer* p = find(id);
    if (!p || !p->requestOut) return false;
    p->requestOut = false;
    sendRequest(*p, Request::Cancel, now);
    return true;
}

bool FriendNet::askJoin(const PlayerId& id, uint16_t gamePort, const std::vector<uint32_t>& local, uint32_t now) {
    Peer* p = find(id);
    if (!p || !p->heard || !alive(p->status) || !p->addr) return false;
    crypto::random(p->askNonce.data(), p->askNonce.size());
    p->askPort = gamePort;
    p->askLocal.assign(local.begin(), local.begin() + static_cast<ptrdiff_t>(std::min(local.size(), kMaxLocal)));
    p->askUntil = now + kAskForMs;
    if (!p->askUntil) p->askUntil = 1;
    sendAsk(*p, now);
    return true;
}

std::vector<FriendNet::View> FriendNet::view() const {
    std::vector<View> v;
    for (const Peer& p : peers_) {
        View x;
        x.id = p.id;
        x.status = p.heard ? p.status : FriendStatus::Offline;
        x.addr = p.addr;
        x.requestIn = p.requestIn;
        x.requestOut = p.requestOut;
        x.requestInFrom = p.requestInFrom;
        v.push_back(x);
    }
    return v;
}

FriendStatus FriendNet::statusOf(const PlayerId& id) const {
    const Peer* p = find(id);
    return p && p->heard ? p->status : FriendStatus::Offline;
}

size_t FriendNet::online() const {
    size_t n = 0;
    for (const Peer& p : peers_) n += p.heard && alive(p.status);
    return n;
}

}  // namespace luzlink
