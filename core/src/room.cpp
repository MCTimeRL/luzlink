#include "luzlink/room.h"

#include <algorithm>
#include <cstring>

#include "luzlink/crypto.h"
#include "luzlink/events.h"
#include "luzlink/wire.h"

namespace luzlink {

namespace {

constexpr int kMaxDepth = 8;
constexpr int kMaxItems = 512;

crypto::Hash hashOf(const char* label, const uint8_t* data, size_t n) {
    std::vector<uint8_t> b(label, label + std::strlen(label));
    b.insert(b.end(), data, data + n);
    return crypto::sha256(b.data(), b.size());
}

crypto::Hash macOf(const RoomKey& key, const char* label, const uint8_t* data, size_t n) {
    std::vector<uint8_t> b(label, label + std::strlen(label));
    b.insert(b.end(), data, data + n);
    return crypto::hmacSha256(key.data(), key.size(), b.data(), b.size());
}

bool sameBytes(const uint8_t* a, const uint8_t* b, size_t n) {
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i];
    return d == 0;
}

bool parse(const uint8_t*& p, const uint8_t* end, BValue& v, int depth, int& budget) {
    if (p >= end || depth > kMaxDepth || --budget < 0) return false;
    const uint8_t c = *p;
    if (c == 'i') {
        p++;
        bool neg = false;
        if (p < end && *p == '-') neg = true, p++;
        int digits = 0;
        int64_t x = 0;
        while (p < end && *p >= '0' && *p <= '9') {
            if (++digits > 18) return false;
            x = x * 10 + (*p++ - '0');
        }
        if (!digits || p >= end || *p != 'e') return false;
        p++;
        v.t = BValue::T::Int;
        v.i = neg ? -x : x;
        return true;
    }
    if (c >= '0' && c <= '9') {
        size_t len = 0;
        int digits = 0;
        while (p < end && *p >= '0' && *p <= '9') {
            if (++digits > 6) return false;
            len = len * 10 + (*p++ - '0');
        }
        if (p >= end || *p != ':') return false;
        p++;
        if (static_cast<size_t>(end - p) < len) return false;
        v.t = BValue::T::Str;
        v.s.assign(reinterpret_cast<const char*>(p), len);
        p += len;
        return true;
    }
    if (c == 'l') {
        p++;
        v.t = BValue::T::List;
        while (p < end && *p != 'e') {
            v.list.emplace_back();
            if (!parse(p, end, v.list.back(), depth + 1, budget)) return false;
        }
        if (p >= end) return false;
        p++;
        return true;
    }
    if (c == 'd') {
        p++;
        v.t = BValue::T::Dict;
        while (p < end && *p != 'e') {
            BValue k;
            if (!parse(p, end, k, depth + 1, budget) || k.t != BValue::T::Str) return false;
            v.dict.emplace_back(std::move(k.s), BValue{});
            if (!parse(p, end, v.dict.back().second, depth + 1, budget)) return false;
        }
        if (p >= end) return false;
        p++;
        return true;
    }
    return false;
}

uint32_t ipOf(const uint8_t* b) {
    return static_cast<uint32_t>(b[0]) << 24 | static_cast<uint32_t>(b[1]) << 16 | static_cast<uint32_t>(b[2]) << 8 | b[3];
}

NodeId distance(const NodeId& a, const NodeId& b) {
    NodeId d{};
    for (size_t i = 0; i < d.size(); i++) d[i] = a[i] ^ b[i];
    return d;
}

std::string asText(const uint8_t* p, size_t n) { return std::string(reinterpret_cast<const char*>(p), n); }

}  // namespace

// ---- Room codes ------------------------------------------------------------------------------------------------

std::string makeRoomCode() {
    uint8_t r[8] = {};
    crypto::random(r, sizeof(r));
    uint64_t x = 0;
    std::memcpy(&x, r, sizeof(x));
    char b[8];
    std::snprintf(b, sizeof(b), "%06u", static_cast<unsigned>(x % 1000000));
    return b;
}

std::string roomCodeIn(const std::string& text) {
    std::string d;
    for (const char c : text) {
        if (c >= '0' && c <= '9') {
            d += c;
        } else if (c != ' ' && c != '-' && c != '\t' && c != '\r' && c != '\n') {
            return {};
        }
        if (d.size() > kRoomCodeDigits) return {};
    }
    return d.size() == kRoomCodeDigits ? d : std::string();
}

std::string roomCodeText(const std::string& code) {
    if (code.size() != kRoomCodeDigits) return code;
    return code.substr(0, 3) + " " + code.substr(3);
}

RoomKey roomKeyOfCode(const std::string& code) {
    const std::string d = roomCodeIn(code);
    return hashOf("LuzLink room 1 code ", reinterpret_cast<const uint8_t*>(d.data()), d.size());
}

RoomKey roomKeyOfSecret(const uint8_t* secret, size_t n) { return hashOf("LuzLink room 1 friend ", secret, n); }

NodeId roomInfohash(const RoomKey& key) {
    const crypto::Hash h = hashOf("LuzLink room 1 dht ", key.data(), key.size());
    NodeId id{};
    std::copy_n(h.begin(), id.size(), id.begin());
    return id;
}

std::array<uint8_t, 4> roomTag(const RoomKey& key) {
    const crypto::Hash h = macOf(key, "LuzLink room 1 tag", nullptr, 0);
    return {h[0], h[1], h[2], h[3]};
}

// ---- Bencode ---------------------------------------------------------------------------------------------------

const BValue* BValue::get(const char* key) const {
    if (t != T::Dict) return nullptr;
    for (const auto& kv : dict)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

bool bdecode(const uint8_t* data, size_t n, BValue& out) {
    out = BValue{};
    if (!data || !n) return false;
    const uint8_t* p = data;
    int budget = kMaxItems;
    return parse(p, data + n, out, 0, budget) && p == data + n;
}

std::string bstr(const std::string& s) { return std::to_string(s.size()) + ":" + s; }

// ---- DHT -------------------------------------------------------------------------------------------------------

void DhtLookup::setBootstrap(std::vector<Addr> nodes) {
    bootstrap_.clear();
    allowPrivate_ = false;
    for (const Addr a : nodes) {
        if (!a || isAddr6(a)) continue;
        bootstrap_.push_back(a);
        // A DHT on this PC or in this network (the tests): its peers are private too.
        if (isPrivateV4(addrIp(a))) allowPrivate_ = true;
    }
}

std::string DhtLookup::txn(uint16_t tid) const {
    const char b[2] = {static_cast<char>(tid >> 8), static_cast<char>(tid & 0xFF)};
    return std::string(b, 2);
}

void DhtLookup::addNode(Addr a, const NodeId* id) {
    if (!a || isAddr6(a) || !addrPort(a)) return;
    const uint32_t ip = addrIp(a);
    if (!ip || (!allowPrivate_ && (isPrivateV4(ip) || isSharedV4(ip)))) return;
    if (id && *id == self_) return;
    for (Node& n : nodes_)
        if (n.addr == a) {
            if (id && !n.haveId) n.id = *id, n.haveId = true;
            return;
        }
    Node n;
    n.addr = a;
    if (id) n.id = *id, n.haveId = true;
    nodes_.push_back(n);
}

void DhtLookup::sortNodes() {
    std::stable_sort(nodes_.begin(), nodes_.end(), [this](const Node& a, const Node& b) {
        if (a.haveId != b.haveId) return a.haveId;
        if (!a.haveId) return false;
        return distance(a.id, target_) < distance(b.id, target_);
    });
    // Keep every node in flight; drop the farthest idle ones.
    while (nodes_.size() > kMaxNodes) {
        auto it = std::find_if(nodes_.rbegin(), nodes_.rend(), [](const Node& n) { return n.st != St::Asked; });
        if (it == nodes_.rend()) break;
        nodes_.erase(std::next(it).base());
    }
}

void DhtLookup::start(const NodeId& target, uint16_t announcePort, uint32_t now) {
    if (!selfMade_) {
        crypto::random(self_.data(), self_.size());
        selfMade_ = true;
    }
    target_ = target;
    announcePort_ = announcePort;
    nodes_.clear();
    for (const Node& w : warm_) addNode(w.addr, &w.id);
    for (const Addr a : bootstrap_) addNode(a, nullptr);
    sortNodes();
    active_ = !nodes_.empty();
    since_ = now;
    if (active_) stats_.lookups++;
    tick(now);
}

void DhtLookup::stop() {
    active_ = false;
    nodes_.clear();
}

void DhtLookup::ask(Node& n, uint32_t now) {
    n.st = St::Asked;
    n.askedAt = now;
    n.tid = static_cast<uint16_t>(nextTid_++ & 0x7FFF);
    if (!n.tid) n.tid = static_cast<uint16_t>(nextTid_++ & 0x7FFF);
    const std::string msg = "d1:ad2:id20:" + asText(self_.data(), 20) + "9:info_hash20:" + asText(target_.data(), 20) +
                            "e1:q9:get_peers2:roi1e1:t2:" + txn(n.tid) + "1:y1:qe";
    out_.push_back({n.addr, std::vector<uint8_t>(msg.begin(), msg.end())});
    stats_.queries++;
}

void DhtLookup::announce(uint32_t now) {
    (void)now;
    size_t done = 0;
    warm_.clear();
    for (const Node& n : nodes_) {
        if (n.st != St::Answered || !n.haveId) continue;
        if (warm_.size() < kK) warm_.push_back(n);
        if (!announcePort_ || n.token.empty() || n.token.size() > 64 || done >= kK) continue;
        const uint16_t tid = static_cast<uint16_t>(0x8000 | (nextTid_++ & 0x7FFF));
        const std::string msg = "d1:ad2:id20:" + asText(self_.data(), 20) + "12:implied_porti1e9:info_hash20:" +
                                asText(target_.data(), 20) + "4:porti" + std::to_string(announcePort_) + "e5:token" +
                                bstr(n.token) + "e1:q13:announce_peer2:roi1e1:t2:" + txn(tid) + "1:y1:qe";
        out_.push_back({n.addr, std::vector<uint8_t>(msg.begin(), msg.end())});
        stats_.announced++;
        done++;
    }
}

void DhtLookup::tick(uint32_t now) {
    if (!active_) return;
    size_t inFlight = 0;
    for (Node& n : nodes_) {
        if (n.st == St::Asked && now - n.askedAt >= kQueryTimeoutMs) n.st = St::Failed;
        if (n.st == St::Asked) inFlight++;
    }
    // Ask the closest that are left: among the K closest that did not fail, and the bootstrap ones (no id yet).
    size_t rank = 0;
    for (Node& n : nodes_) {
        if (inFlight >= kAlpha) break;
        if (n.haveId) {
            if (n.st == St::Failed) continue;
            if (rank++ >= kK) continue;
        }
        if (n.st == St::New) ask(n, now), inFlight++;
    }
    if (inFlight == 0 || now - since_ >= kLookupMs) {
        active_ = false;
        announce(now);
    }
}

bool DhtLookup::onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now) {
    if (!data || !n || data[0] != kKrpcByte) return false;
    BValue m;
    if (!bdecode(data, n, m) || m.t != BValue::T::Dict) return true;
    const BValue* t = m.get("t");
    const BValue* y = m.get("y");
    if (!t || t->t != BValue::T::Str || t->s.size() != 2 || !y || y->t != BValue::T::Str) return true;
    const uint16_t tid = static_cast<uint16_t>(static_cast<uint8_t>(t->s[0]) << 8 | static_cast<uint8_t>(t->s[1]));
    if (tid & 0x8000) return true;  // an announce's answer: nothing in it
    Node* node = nullptr;
    for (Node& x : nodes_)
        if (x.st == St::Asked && x.tid == tid && !isAddr6(from) && addrIp(x.addr) == addrIp(from)) node = &x;
    if (!node) return true;  // a query to us (we are read-only), or late
    if (y->s != "r") {
        node->st = St::Failed;
        return true;
    }
    const BValue* r = m.get("r");
    if (!r || r->t != BValue::T::Dict) return void(node->st = St::Failed), true;
    node->st = St::Answered;
    stats_.answers++;
    if (const BValue* id = r->get("id"); id && id->t == BValue::T::Str && id->s.size() == 20) {
        std::memcpy(node->id.data(), id->s.data(), 20);
        node->haveId = true;
    }
    if (const BValue* tok = r->get("token"); tok && tok->t == BValue::T::Str) node->token = tok->s;
    if (const BValue* vals = r->get("values"); vals && vals->t == BValue::T::List) {
        for (const BValue& v : vals->list) {
            if (v.t != BValue::T::Str || v.s.size() != 6) continue;
            const auto* b = reinterpret_cast<const uint8_t*>(v.s.data());
            const uint32_t ip = ipOf(b);
            const uint16_t port = static_cast<uint16_t>(b[4] << 8 | b[5]);
            if (!ip || !port || (!allowPrivate_ && (isPrivateV4(ip) || isSharedV4(ip)))) continue;
            const Addr a = makeAddr(ip, port);
            if (std::find(seen_.begin(), seen_.end(), a) != seen_.end()) continue;
            if (seen_.size() < 256) seen_.push_back(a);
            if (found_.size() < kMaxPeers) found_.push_back(a);
            stats_.peersSeen++;
        }
    }
    if (const BValue* nodes = r->get("nodes"); nodes && nodes->t == BValue::T::Str && nodes->s.size() % 26 == 0) {
        const auto* b = reinterpret_cast<const uint8_t*>(nodes->s.data());
        for (size_t i = 0; i + 26 <= nodes->s.size() && i < 26 * 16; i += 26) {
            NodeId id{};
            std::memcpy(id.data(), b + i, 20);
            addNode(makeAddr(ipOf(b + i + 20), static_cast<uint16_t>(b[i + 24] << 8 | b[i + 25])), &id);
        }
    }
    sortNodes();
    tick(now);
    return true;
}

std::vector<Addr> DhtLookup::take() {
    std::vector<Addr> out;
    out.swap(found_);
    return out;
}

// ---- Room packets ----------------------------------------------------------------------------------------------

std::vector<uint8_t> encodeRoomProbe(const RoomKey& key, const std::array<uint8_t, 16>& nonce) {
    std::vector<uint8_t> p{kRoomPacket, 1};
    const auto tag = roomTag(key);
    p.insert(p.end(), tag.begin(), tag.end());
    p.insert(p.end(), nonce.begin(), nonce.end());
    const crypto::Hash mac = macOf(key, "LuzLink room 1 probe", p.data(), p.size());
    p.insert(p.end(), mac.begin(), mac.begin() + 16);
    return p;
}

bool decodeRoomProbe(const RoomKey& key, const uint8_t* data, size_t n, std::array<uint8_t, 16>& nonce) {
    if (!data || n != 2 + 4 + 16 + 16 || data[0] != kRoomPacket || data[1] != 1) return false;
    const auto tag = roomTag(key);
    if (!sameBytes(data + 2, tag.data(), 4)) return false;
    const crypto::Hash mac = macOf(key, "LuzLink room 1 probe", data, n - 16);
    if (!sameBytes(data + n - 16, mac.data(), 16)) return false;
    std::copy_n(data + 6, 16, nonce.begin());
    return true;
}

std::vector<uint8_t> encodeRoomAnswer(const RoomKey& key, const std::array<uint8_t, 16>& nonce, const std::string& invite) {
    if (invite.empty() || invite.size() > 400) return {};
    std::vector<uint8_t> p{kRoomPacket, 2};
    const auto tag = roomTag(key);
    p.insert(p.end(), tag.begin(), tag.end());
    p.insert(p.end(), nonce.begin(), nonce.end());
    p.push_back(static_cast<uint8_t>(invite.size() >> 8));
    p.push_back(static_cast<uint8_t>(invite.size() & 0xFF));
    p.insert(p.end(), invite.begin(), invite.end());
    const crypto::Hash mac = macOf(key, "LuzLink room 1 answer", p.data(), p.size());
    p.insert(p.end(), mac.begin(), mac.begin() + 16);
    return p;
}

bool decodeRoomAnswer(const RoomKey& key, const uint8_t* data, size_t n, std::array<uint8_t, 16>& nonce,
                      std::string& invite) {
    constexpr size_t head = 2 + 4 + 16 + 2;
    if (!data || n < head + 1 + 16 || data[0] != kRoomPacket || data[1] != 2) return false;
    const auto tag = roomTag(key);
    if (!sameBytes(data + 2, tag.data(), 4)) return false;
    const size_t len = static_cast<size_t>(data[22]) << 8 | data[23];
    if (!len || len > 400 || head + len + 16 != n) return false;
    const crypto::Hash mac = macOf(key, "LuzLink room 1 answer", data, n - 16);
    if (!sameBytes(data + n - 16, mac.data(), 16)) return false;
    std::copy_n(data + 6, 16, nonce.begin());
    invite.assign(reinterpret_cast<const char*>(data + head), len);
    return true;
}

std::vector<uint8_t> encodeRoomKnock(const RoomKey& key) {
    std::vector<uint8_t> p{kRoomPacket, 3};
    const auto tag = roomTag(key);
    p.insert(p.end(), tag.begin(), tag.end());
    const crypto::Hash mac = macOf(key, "LuzLink room 1 knock", p.data(), p.size());
    p.insert(p.end(), mac.begin(), mac.begin() + 16);
    return p;
}

bool decodeRoomKnock(const RoomKey& key, const uint8_t* data, size_t n) {
    if (!data || n != 2 + 4 + 16 || data[0] != kRoomPacket || data[1] != 3) return false;
    const auto tag = roomTag(key);
    if (!sameBytes(data + 2, tag.data(), 4)) return false;
    const crypto::Hash mac = macOf(key, "LuzLink room 1 knock", data, n - 16);
    return sameBytes(data + n - 16, mac.data(), 16);
}

// ---- RoomFinder ------------------------------------------------------------------------------------------------

void RoomFinder::reset(Role role, const RoomKey& key, uint16_t port, uint32_t now) {
    role_ = role;
    key_ = key;
    tag_ = roomTag(key);
    port_ = port;
    since_ = now;
    lookupAt_ = lanAt_ = answerWindowAt_ = 0;
    answersInWindow_ = 0;
    looked_ = false;
    dht_.stop();
    dht_.take();
    targets_.clear();
    lan_.clear();
    nonces_.clear();
    self_ = 0;
    invite_.clear();
    found_ = false;
    foundInvite_.clear();
    foundFrom_ = 0;
    out_.clear();
    info_ = Info{};
}

void RoomFinder::startHost(const RoomKey& key, uint16_t port, uint32_t now) { reset(Role::Host, key, port, now); }
void RoomFinder::startGuest(const RoomKey& key, uint16_t port, uint32_t now) { reset(Role::Guest, key, port, now); }
void RoomFinder::stop() { reset(Role::Off, RoomKey{}, 0, 0); }

void RoomFinder::setBootstrap(std::vector<Addr> nodes, uint32_t now) {
    (void)now;
    dht_.setBootstrap(std::move(nodes));
}

void RoomFinder::addTarget(Addr a, uint32_t now) {
    if (!a || a == self_) return;
    for (Target& t : targets_)
        if (t.addr == a) {
            t.since = now;
            return;
        }
    if (targets_.size() >= kMaxTargets) targets_.erase(targets_.begin());
    targets_.push_back({a, now, now - kProbeEveryMs});
}

void RoomFinder::sendProbe(Addr to, uint32_t now) {
    (void)now;
    std::array<uint8_t, 16> nonce{};
    crypto::random(nonce.data(), nonce.size());
    nonces_.push_back(nonce);
    if (nonces_.size() > 32) nonces_.erase(nonces_.begin());
    out_.push_back({to, encodeRoomProbe(key_, nonce)});
    info_.probesSent++;
}

void RoomFinder::sendKnock(Addr to) {
    out_.push_back({to, encodeRoomKnock(key_)});
    info_.knocksSent++;
}

void RoomFinder::onRoom(Addr from, const uint8_t* data, size_t n, uint32_t now) {
    if (n < 6 || !sameBytes(data + 2, tag_.data(), 4)) return;  // another room
    if (role_ == Role::Host && data[1] == 1) {
        std::array<uint8_t, 16> nonce{};
        if (!decodeRoomProbe(key_, data, n, nonce)) return;
        info_.probesIn++;
        addTarget(from, now);  // knocks back: the way in opens from this side too
        if (invite_.empty()) return;  // the code is still being put together: the guest asks again
        if (now - answerWindowAt_ >= 1000) answerWindowAt_ = now, answersInWindow_ = 0;
        if (++answersInWindow_ > 20) return;
        out_.push_back({from, encodeRoomAnswer(key_, nonce, invite_)});
        info_.answersSent++;
        return;
    }
    if (role_ != Role::Guest || found_) return;
    if (data[1] == 3) {
        if (!decodeRoomKnock(key_, data, n)) return;
        info_.knocksIn++;
        addTarget(from, now);
        sendProbe(from, now);
        return;
    }
    if (data[1] == 2) {
        std::array<uint8_t, 16> nonce{};
        std::string invite;
        if (!decodeRoomAnswer(key_, data, n, nonce, invite)) return;
        if (std::find(nonces_.begin(), nonces_.end(), nonce) == nonces_.end()) return;  // not an answer to us
        info_.answersIn++;
        found_ = true;
        foundInvite_ = invite;
        foundFrom_ = from;
    }
}

bool RoomFinder::onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now) {
    if (!data || !n) return false;
    if (data[0] == kKrpcByte) {
        if (role_ != Role::Off) dht_.onPacket(from, data, n, now);
        return true;
    }
    if (data[0] != kRoomPacket) return false;
    if (role_ != Role::Off) onRoom(from, data, n, now);
    return true;
}

void RoomFinder::tick(uint32_t now, bool connected) {
    if (role_ == Role::Off) return;
    dht_.tick(now);
    for (Link::Out& o : dht_.outbox()) out_.push_back(std::move(o));
    dht_.outbox().clear();
    for (const Addr a : dht_.take())
        if (a != self_) addTarget(a, now);
    const bool host = role_ == Role::Host;
    const bool seeking = !connected && (host || !found_);
    const uint32_t every = connected ? kConnectedLookupEveryMs : host ? kHostLookupEveryMs : kGuestLookupEveryMs;
    if ((host || !found_) && !dht_.busy() && dht_.haveBootstrap() && (!looked_ || now - lookupAt_ >= every)) {
        looked_ = true;
        lookupAt_ = now;
        dht_.start(roomInfohash(key_), port_, now);
        for (Link::Out& o : dht_.outbox()) out_.push_back(std::move(o));
        dht_.outbox().clear();
    }
    std::erase_if(targets_, [now](const Target& t) { return now - t.since >= kTargetForMs; });
    if (!seeking) return;
    for (Target& t : targets_) {
        if (now - t.lastAt < kProbeEveryMs) continue;
        t.lastAt = now;
        if (host) sendKnock(t.addr);
        else sendProbe(t.addr, now);
    }
    if (!host && !lan_.empty() && (!lanAt_ || now - lanAt_ >= 1000)) {
        lanAt_ = now;
        for (const Addr a : lan_) sendProbe(a, now);
    }
}

RoomFinder::Info RoomFinder::info() const {
    Info i = info_;
    const DhtLookup::Stats& s = dht_.stats();
    i.lookups = s.lookups;
    i.dhtAnswers = s.answers;
    i.announced = s.announced;
    i.peersSeen = s.peersSeen;
    i.nodes = dht_.nodesKnown();
    i.bootstrapped = dht_.haveBootstrap();
    return i;
}

// ---- Friends ---------------------------------------------------------------------------------------------------

std::vector<uint8_t> encodeFriends(const std::vector<Friend>& list) {
    Writer w;
    w.u8(1);
    const size_t n = std::min(list.size(), kMaxFriends);
    w.u8(static_cast<uint8_t>(n));
    for (size_t i = 0; i < n; i++) {
        const Friend& f = list[i];
        w.put(f.id.data(), f.id.size());
        w.str(f.name.substr(0, 32));
        w.u64(f.model);
        w.put(f.secret.data(), f.secret.size());
        w.u64(static_cast<uint64_t>(f.lastPlayed));
    }
    return w.bytes();
}

bool decodeFriends(const uint8_t* data, size_t n, std::vector<Friend>& out) {
    out.clear();
    if (!data || !n) return false;
    Reader r(data, n);
    if (r.u8() != 1) return false;
    const uint8_t count = r.u8();
    if (!r.ok() || count > kMaxFriends) return false;
    for (uint8_t i = 0; i < count; i++) {
        Friend f;
        const uint8_t* id = r.view(f.id.size());
        f.name = r.str();
        f.model = r.u64();
        const uint8_t* secret = r.view(f.secret.size());
        f.lastPlayed = static_cast<int64_t>(r.u64());
        if (!r.ok() || !id || !secret || f.name.size() > 32) {
            out.clear();
            return false;
        }
        std::copy_n(id, f.id.size(), f.id.begin());
        std::copy_n(secret, f.secret.size(), f.secret.begin());
        out.push_back(std::move(f));
    }
    if (!r.atEnd()) {
        out.clear();
        return false;
    }
    return true;
}

std::string playerIdText(const PlayerId& id) {
    static const char* hex = "0123456789abcdef";
    std::string s;
    for (const uint8_t b : id) s += hex[b >> 4], s += hex[b & 15];
    return s;
}

bool playerIdOf(const std::string& text, PlayerId& out) {
    if (text.size() != 32) return false;
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < 16; i++) {
        const int a = nib(text[2 * i]), b = nib(text[2 * i + 1]);
        if (a < 0 || b < 0) return false;
        out[i] = static_cast<uint8_t>(a << 4 | b);
    }
    return true;
}

bool friendHosts(const PlayerId& mine, const PlayerId& theirs) { return mine < theirs; }

void rememberFriend(std::vector<Friend>& list, const Friend& f) {
    std::erase_if(list, [&](const Friend& x) { return x.id == f.id; });
    list.insert(list.begin(), f);
    if (list.size() > kMaxFriends) list.resize(kMaxFriends);
}

std::vector<uint8_t> encodeEvent(const FriendEvent& e) {
    Writer w;
    w.u8(static_cast<uint8_t>(Msg::Event));
    w.u8(static_cast<uint8_t>(Ev::Friend));
    w.u8(e.op);
    w.put(e.id.data(), e.id.size());
    if (e.op == FriendEvent::Hello) w.str(e.name.substr(0, 32));
    else w.put(e.secret.data(), e.secret.size());
    return w.bytes();
}

bool decodeEvent(const std::vector<uint8_t>& message, FriendEvent& out) {
    if (eventKind(message) != static_cast<uint8_t>(Ev::Friend)) return false;
    Reader r(message.data() + 2, message.size() - 2);
    out = FriendEvent{};
    out.op = r.u8();
    const uint8_t* id = r.view(out.id.size());
    if (!r.ok() || !id) return false;
    std::copy_n(id, out.id.size(), out.id.begin());
    if (out.op == FriendEvent::Hello) {
        out.name = r.str();
        if (out.name.size() > 32) return false;
    } else if (out.op == FriendEvent::Secret) {
        const uint8_t* s = r.view(out.secret.size());
        if (!s) return false;
        std::copy_n(s, out.secret.size(), out.secret.begin());
    } else {
        return false;
    }
    return r.ok() && r.atEnd();
}

}  // namespace luzlink
