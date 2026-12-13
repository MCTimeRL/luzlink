#include "luzlink/link.h"

#include "luzlink/compat.h"
#include "luzlink/diag.h"
#include "luzlink/events.h"
#include "luzlink/invite.h"
#include "luzlink/udp.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace luzlink {

std::string addrText(Addr a) {
    if (isAddr6(a)) return addr6Text(a);
    const uint32_t ip = addrIp(a);
    char b[32];
    std::snprintf(b, sizeof(b), "%u.%u.%u.%u:%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255, addrPort(a));
    return b;
}

namespace {

constexpr size_t kHeader = 1 + 4 + 8;  // type, connection id, packet number: in the clear, checked as AAD
constexpr size_t kAckSize = 24;  // the highest packet number and 128 bits for the ones before it
constexpr size_t kRoom = Link::kMaxPacket - kHeader - crypto::kTagSize - kAckSize;  // for chunks

enum Chunk : uint8_t { kState = 1, kEvent = 2, kBye = 4, kPing = 5, kPong = 6 };

void writeInfo(Writer& w, const PeerInfo& p) {
    w.u32(kMagic);
    w.u16(p.protocol);
    w.u32(p.session);
    w.u32(p.build);
    w.u32(p.hook);
    w.u64(p.model);
    w.str(p.name.substr(0, 32));
    w.u32(p.version);
}

bool readInfo(Reader& r, PeerInfo& p) {
    if (r.u32() != kMagic) return false;
    p.protocol = r.u16();
    p.session = r.u32();
    p.build = r.u32();
    p.hook = r.u32();
    p.model = r.u64();
    p.name = r.str();
    p.version = r.u32();
    return r.ok();
}

void nonceFor(const std::array<uint8_t, 4>& prefix, uint64_t seq, uint8_t out[12]) {
    std::memcpy(out, prefix.data(), 4);
    std::memcpy(out + 4, &seq, 8);
}

}  // namespace

Link::Link() : ring_(kRing) {}
Link::~Link() = default;

// The channel's state, not who is who: new keys, numbers from the start.
void Link::reset() {
    keyed_ = false;
    keys_.reset();
    sendKey_.clear();
    recvKey_.clear();
    code_.clear();
    connId_ = 0;
    sendSeq_ = 0;
    recvTop_ = recvLo_ = recvHi_ = 0;
    ackDue_ = false;
    immediateFlushDue_ = false;
    lastPingSent_ = 0;
    lastPongAt_ = 0;
    havePongRtt_ = false;
    pingSeq_ = 0;
    for (auto& pp : pendingPings_) pp = PendingPing{};
    pongs_.clear();
    states_.clear();
    for (auto& p : ring_) p = SentPacket{};
    nextPieceId_ = 1;
    pieces_.clear();
    nextIn_ = 1;
    ahead_.clear();
    joining_.clear();
    srtt_ = rttvar_ = 0;
    haveRtt_ = false;
    rttWin_.fill(0.f);
    rttWinPos_ = rttWinCount_ = 0;
    outcomes_.fill(0);
    outcomeN_ = lostIn256_ = 0;
    const Stats old = stats_;
    stats_ = Stats{};
    stats_.packetsIn = old.packetsIn;
    stats_.packetsOut = old.packetsOut;
    stats_.rejected = old.rejected;
}

void Link::start(Role role, Addr peer, const PeerInfo& me, uint32_t now) {
    std::vector<Candidate> one;
    if (role == Role::Guest) one.push_back({peer, kindOfAddr(peer), 0});
    start(role, one, me, now, nullptr);
}

void Link::start(Role role, const std::vector<Candidate>& peers, const PeerInfo& me, uint32_t now,
                 const Fingerprint* expect) {
    out_.clear();
    in_.clear();
    reset();
    stats_ = Stats{};
    role_ = role;
    me_ = me;
    me_.protocol = kProtocol;
    peerInfo_ = PeerInfo{};
    refusal_ = Refusal::None;
    state_ = State::Waiting;
    calls_.clear();
    if (role == Role::Guest)
        for (const Candidate& c : peers)
            if (c.addr && calls_.size() < 16) calls_.push_back(c);
    expecting_ = role == Role::Guest && expect && !isZero(*expect);
    expect_ = expecting_ ? *expect : Fingerprint{};
    wrongKey_ = 0;
    peer_ = 0;
    heard_ = lastSent_ = windowAt_ = calledSince_ = now;
    why_ = role == Role::Host         ? "waiting for the other player"
           : calls_.size() == 1       ? "calling " + addrText(calls_[0].addr)
                                      : "calling " + std::to_string(calls_.size()) + " addresses";
    if (role == Role::Guest) newAttempt(now);
}

const Candidate* Link::candidate(Addr a) const {
    for (const Candidate& c : calls_)
        if (c.addr == a) return &c;
    return nullptr;
}

PathKind Link::pathOf(Addr a) const {
    if (role_ == Role::Guest) {
        const Candidate* c = candidate(a);
        return c && c->kind != PathKind::Unknown ? c->kind : kindOfAddr(a);
    }
    if (relay_ && a == relay_) return PathKind::Relay;
    const PathKind k = kindOfAddr(a);
    return k == PathKind::Direct && mapped_ ? PathKind::Upnp : k;
}

void Link::addCandidate(Addr a, PathKind kind, uint32_t now) {
    if (role_ != Role::Guest || state_ != State::Waiting || keyed_ || !a || candidate(a) || calls_.size() >= 16) return;
    calls_.push_back({a, kind, 0});
    if (!helloPkt_.empty()) {
        out_.push_back({a, helloPkt_});
        stats_.packetsOut++;
        lastHello_ = now;
    }
}

// The guest: a fresh key and nonce, and the first call.
void Link::newAttempt(uint32_t now) {
    reset();
    peer_ = 0;
    refusedHintAt_ = 0;
    keys_ = std::make_shared<crypto::KeyPair>();
    keys_->generate();
    crypto::random(nonce_.data(), nonce_.size());
    Writer w;
    w.u8(static_cast<uint8_t>(Packet::Hello));
    writeInfo(w, me_);
    w.put(keys_->publicKey().data(), crypto::kPublicKeySize);
    w.put(nonce_.data(), nonce_.size());
    helloPkt_ = w.bytes();
    welcomePkt_.clear();
    hello(now);
}

void Link::hello(uint32_t now) {
    lastHello_ = now;
    for (const Candidate& c : calls_) {
        if (now - calledSince_ < c.delayMs) continue;  // the relay: only when nothing direct answered
        out_.push_back({c.addr, helloPkt_});
        stats_.packetsOut++;
        if (log_) {
            log_->onPacket(true, helloPkt_.size());
            log_->onCtrl(true, CtrlKind::Hello, helloPkt_.size());
        }
    }
}

void Link::stop() {
    if (keyed_ && peer_) {
        std::vector<uint8_t> body{kBye};
        std::vector<uint32_t> none;
        for (int i = 0; i < 2; i++) {  // twice: one may be lost, and nobody waits for an answer
            body.assign(1, kBye);
            if (log_) log_->onCtrl(true, CtrlKind::Bye, 1);
            emit(body, none, lastSent_);
        }
    }
    reset();
    state_ = State::Off;
    peer_ = 0;
    why_ = "off";
}

void Link::lose(const std::string& why, uint32_t now) {
    state_ = State::Waiting;
    why_ = why;
    if (role_ == Role::Guest) {
        newAttempt(now);
    } else {
        reset();
        peer_ = 0;
    }
    heard_ = now;
}

void Link::refuse(Addr to, Refusal why, uint32_t session, uint32_t now) {
    if (now - refusedAt_ < 200 && refusedAt_) return;  // no more than five a second
    refusedAt_ = now;
    Writer w;
    w.u8(static_cast<uint8_t>(Packet::Refuse));
    w.u32(kMagic);
    w.u16(kProtocol);
    w.u8(static_cast<uint8_t>(why));
    w.u32(session);
    w.u32(me_.build);  // up to here as protocol 4 had it: an older guest still reads why
    w.u32(me_.version);
    w.u32(me_.hook);
    if (log_) {
        log_->onPacket(true, w.bytes().size());
        log_->onCtrl(true, CtrlKind::Refuse, w.bytes().size());
    }
    out_.push_back({to, w.bytes()});
}

void Link::tick(uint32_t now) {
    if (state_ == State::Off || state_ == State::Refused) return;
    auto elapsed = [](uint32_t a, uint32_t b) -> int32_t { return static_cast<int32_t>(a - b); };
    if (role_ == Role::Guest && !keyed_ && elapsed(now, lastHello_) >= static_cast<int32_t>(kCallEveryMs)) hello(now);
    if (keyed_ && state_ != State::Connected && elapsed(now, keyedAt_) > static_cast<int32_t>(kTimeoutMs)) {
        if (role_ == Role::Guest) {
            why_ = "the host did not confirm the keys: calling again";
            newAttempt(now);
        } else {
            reset();
            peer_ = 0;
            why_ = "waiting for the other player";
        }
    }
    if (state_ == State::Connected && elapsed(now, heard_) > static_cast<int32_t>(kTimeoutMs))
        lose("the other player went silent (12 s)", now);
    // S1.10: one of several addresses said no and none answered since (an unsigned answer must not end the others).
    if (state_ == State::Waiting && role_ == Role::Guest && !keyed_ && refusedHintAt_ &&
        elapsed(now, refusedHintAt_) > 3000) {
        state_ = State::Refused;
        reset();
    }
    // Numbers for the card.
    uint32_t inFlight = 0, queued = 0;
    for (const auto& p : pieces_)
        if (!p.acked) (p.everSent ? inFlight : queued)++;
    stats_.inFlight = inFlight;
    stats_.queued = queued;
    stats_.rttMs = srtt_;
    stats_.rttVarMs = rttvar_;
    const uint32_t settled = std::min<uint32_t>(outcomeN_, 256);
    stats_.loss = settled ? static_cast<float>(lostIn256_) / settled : 0.f;
    countBytes(true, 0, now);
}

void Link::countBytes(bool up, size_t bytes, uint32_t now) {
    const int32_t dt = static_cast<int32_t>(now - windowAt_);
    if (dt >= 1000) {
        const bool stale = dt >= 2000;
        stats_.upBps = stale ? 0 : upWindow_;
        stats_.downBps = stale ? 0 : downWindow_;
        upWindow_ = downWindow_ = 0;
        windowAt_ = now;
    }
    (up ? upWindow_ : downWindow_) += static_cast<uint32_t>(bytes);
}

// ---- Incoming -----------------------------------------------------------------------------------------------------

void Link::onPacket(Addr from, const uint8_t* data, size_t size, uint32_t now, uint64_t nowUs) {
    if (state_ == State::Off || state_ == State::Refused || !data || size == 0) return;
    switch (static_cast<Packet>(data[0])) {
    case Packet::Hello:
        if (role_ == Role::Host) onHello(from, data, size, now);
        break;
    case Packet::Welcome:
        if (role_ == Role::Guest) onWelcome(from, data, size, now);
        break;
    case Packet::Refuse:
        if (role_ == Role::Guest) onRefuse(from, data, size);
        break;
    case Packet::Data: onData(from, data, size, now, nowUs); break;
    case Packet::OldHello: {
        // A LuzLink before 0.6.0. Its Hello is answered in its own format with this protocol, so it says why.
        Reader r(data + 1, size - 1);
        if (role_ != Role::Host || r.u32() != kMagic || !r.ok()) break;
        Writer w;
        w.u8(static_cast<uint8_t>(Packet::OldHello));
        w.u32(kMagic);
        w.u16(kProtocol);
        w.u32(0);
        w.u64(0);
        if (now - refusedAt_ >= 200 || !refusedAt_) {
            refusedAt_ = now;
            out_.push_back({from, w.bytes()});
        }
        break;
    }
    default: stats_.rejected++; break;
    }
}

void Link::onHello(Addr from, const uint8_t* data, size_t size, uint32_t now) {
    // Magic, protocol and session first: another protocol's Hello is laid out differently, and still hears why.
    Reader head(data + 1, size - 1);
    const uint32_t magic = head.u32();
    const uint16_t protocol = head.u16();
    const uint32_t session = head.u32();
    if (!head.ok() || magic != kMagic) return void(stats_.rejected++);
    if (protocol != kProtocol) return refuse(from, Refusal::Protocol, session, now);
    Reader r(data + 1, size - 1);
    PeerInfo info;
    if (!readInfo(r, info)) return void(stats_.rejected++);
    const uint8_t* pub = r.view(crypto::kPublicKeySize);
    const uint8_t* guestNonce = r.view(16);
    if (!r.ok() || !r.atEnd()) return void(stats_.rejected++);
    if (const Refusal no = admit(me_, info); no != Refusal::None) {
        if (info.session != turned_.session || no != turnedWhy_) turnedCount_++;  // once per caller, not per Hello
        turned_ = info;
        turnedWhy_ = no;
        return refuse(from, no, info.session, now);
    }
    const std::vector<uint8_t> packet(data, data + size);
    if (keyed_ && packet == helloPkt_) {  // our Welcome was lost, or the same Hello came another way too (S1.10)
        if (from != peer_) {
            if (state_ == State::Connected) return;  // a late copy
            if (std::find(helloFrom_.begin(), helloFrom_.end(), from) == helloFrom_.end()) {
                if (helloFrom_.size() >= 16) return;
                helloFrom_.push_back(from);
            }
        }
        if (!welcomePkt_.empty()) {
            out_.push_back({from, welcomePkt_});
            if (log_) {
                log_->onPacket(true, welcomePkt_.size());
                log_->onCtrl(true, CtrlKind::Welcome, welcomePkt_.size());
            }
        }
        return;
    }
    // While one is connected and alive, nobody else (and no copy of its address) breaks in.
    if (state_ == State::Connected && now - heard_ < 1000) {
        if (from != peer_) refuse(from, Refusal::Busy, info.session, now);
        return;
    }
    // At most eight key exchanges a second: each costs an ECDH.
    if (now - handshakeSecond_ >= 1000) handshakeSecond_ = now, handshakes_ = 0;
    if (++handshakes_ > 8) return;

    if (state_ == State::Connected) why_ = "the other player came back";
    reset();
    state_ = State::Waiting;
    // S1.10: the key the invite code names, or (without one) a fresh one.
    keys_ = identity_ && identity_->valid() ? identity_ : std::make_shared<crypto::KeyPair>();
    if (!keys_->valid() && !keys_->generate()) return;
    crypto::random(nonce_.data(), nonce_.size());
    helloPkt_ = packet;
    Writer w;
    w.u8(static_cast<uint8_t>(Packet::Welcome));
    writeInfo(w, me_);
    w.put(keys_->publicKey().data(), crypto::kPublicKeySize);
    w.put(nonce_.data(), nonce_.size());
    w.u32(info.session);
    welcomePkt_ = w.bytes();
    if (!deriveKeys(pub, guestNonce, nonce_.data())) {
        reset();
        return void(stats_.rejected++);
    }
    peer_ = from;
    helloFrom_.assign(1, from);
    path_ = pathOf(from);
    peerInfo_ = info;
    keyed_ = true;
    keyedAt_ = heard_ = now;
    out_.push_back({from, welcomePkt_});
    stats_.packetsOut++;
    if (log_) {
        log_->onPacket(false, size);
        log_->onCtrl(false, CtrlKind::Hello, size);
        log_->onPacket(true, welcomePkt_.size());
        log_->onCtrl(true, CtrlKind::Welcome, welcomePkt_.size());
    }
}

void Link::onWelcome(Addr from, const uint8_t* data, size_t size, uint32_t now) {
    // With a fingerprint the key decides, not the address: a router may answer from another one.
    if (keyed_ || !keys_ || (!expecting_ && !candidate(from))) return;
    Reader r(data + 1, size - 1);
    PeerInfo info;
    if (!readInfo(r, info)) return void(stats_.rejected++);
    const uint8_t* pub = r.view(crypto::kPublicKeySize);
    const uint8_t* hostNonce = r.view(16);
    const uint32_t echo = r.u32();
    if (!r.ok() || !r.atEnd() || echo != me_.session || info.protocol != kProtocol) return void(stats_.rejected++);
    if (expecting_ && fingerprintOf(pub, crypto::kPublicKeySize) != expect_) {  // not the host the code names
        wrongKey_++;
        why_ = "another LuzLink answered at " + addrText(from) + ", not the one the invite code names";
        return void(stats_.rejected++);
    }
    welcomePkt_.assign(data, data + size);
    if (!deriveKeys(pub, nonce_.data(), hostNonce)) {
        welcomePkt_.clear();
        return void(stats_.rejected++);
    }
    peer_ = from;
    path_ = pathOf(from);
    verified_ = expecting_;
    refusedHintAt_ = 0;
    peerInfo_ = info;
    keyed_ = true;
    keyedAt_ = now;
    ackDue_ = true;  // the first packet goes out at this frame's flush: the host sees the keys work
    immediateFlushDue_ = true;
    why_ = "keys agreed with " + addrText(from);
    if (log_) {
        log_->onPacket(false, size);
        log_->onCtrl(false, CtrlKind::Welcome, size);
    }
}

void Link::onRefuse(Addr from, const uint8_t* data, size_t size) {
    if (!candidate(from) || state_ == State::Connected || keyed_) return;
    Reader r(data + 1, size - 1);
    if (r.u32() != kMagic) return;
    const uint16_t protocol = r.u16();
    const auto why = static_cast<Refusal>(r.u8());
    const uint32_t echo = r.u32();
    const uint32_t build = r.u32();
    if (!r.ok() || echo != me_.session) return;
    if (log_) {
        log_->onPacket(false, size);
        log_->onCtrl(false, CtrlKind::Refuse, size);
    }
    const uint32_t version = r.u32(), hook = r.u32();  // protocol 5 on: an older host leaves them out
    refusal_ = why;
    peerInfo_.protocol = protocol;
    peerInfo_.build = build;
    peerInfo_.version = r.ok() ? version : 0;
    peerInfo_.hook = r.ok() ? hook : 0;
    switch (why) {
    case Refusal::Protocol:
        state_ = State::Refused;
        why_ = "the host's LuzLink speaks protocol " + std::to_string(protocol) + ", this one " +
               std::to_string(kProtocol) + ": both need the same version";
        break;
    case Refusal::Build:
        state_ = State::Refused;
        why_ = "the host plays game build " + std::to_string(build) + ", this one " + std::to_string(me_.build) +
               ": both need the same";
        break;
    case Refusal::Version:
        state_ = State::Refused;
        why_ = "the host has LuzLink " + versionText(peerInfo_.version) + ", this one " + versionText(me_.version) +
               ": both need the same version";
        break;
    case Refusal::Busy: why_ = "the host already has a player: still calling"; break;  // it may end
    default: break;
    }
    if (state_ == State::Refused && (expecting_ || calls_.size() > 1)) {  // S1.10: the others may still answer
        state_ = State::Waiting;
        if (!refusedHintAt_) refusedHintAt_ = lastHello_ ? lastHello_ : 1;
        return;
    }
    if (state_ == State::Refused) reset();
}

bool Link::deriveKeys(const uint8_t* peerPublic, const uint8_t* guestNonce, const uint8_t* hostNonce) {
    std::array<uint8_t, 32> secret{};
    if (!keys_ || !keys_->agree(peerPublic, crypto::kPublicKeySize, secret)) return false;
    keys_.reset();  // the private key is not needed again: nothing recorded now opens this session later
    crypto::Bytes salt(guestNonce, guestNonce + 16);
    salt.insert(salt.end(), hostNonce, hostNonce + 16);
    crypto::Bytes transcript = helloPkt_;
    transcript.insert(transcript.end(), welcomePkt_.begin(), welcomePkt_.end());
    const crypto::Hash th = crypto::sha256(transcript.data(), transcript.size());
    const char label[] = "LuzLink 4";
    crypto::Bytes info(label, label + sizeof(label) - 1);
    info.insert(info.end(), th.begin(), th.end());
    const crypto::Bytes okm = crypto::hkdf(salt, crypto::Bytes(secret.begin(), secret.end()), info, 80);
    secret.fill(0);
    const bool guest = role_ == Role::Guest;
    const uint8_t* toHost = okm.data();
    const uint8_t* toGuest = okm.data() + 32;
    if (!sendKey_.setKey(guest ? toHost : toGuest) || !recvKey_.setKey(guest ? toGuest : toHost)) return false;
    std::memcpy(sendPrefix_.data(), okm.data() + (guest ? 64 : 68), 4);
    std::memcpy(recvPrefix_.data(), okm.data() + (guest ? 68 : 64), 4);
    std::memcpy(&connId_, okm.data() + 72, 4);
    uint32_t sas = 0;
    std::memcpy(&sas, okm.data() + 76, 4);
    char code[16];
    std::snprintf(code, sizeof(code), "%03u %03u", (sas % 1000000) / 1000, sas % 1000);
    code_ = code;
    return true;
}

void Link::confirmed(uint32_t now) {
    in_.clear();  // no queued deliveries from an earlier generation (e.g. during the pause beat)
    state_ = State::Connected;
    refusal_ = Refusal::None;
    generation_++;
    heard_ = now;
    ackDue_ = true;  // answered in this frame: the other side is confirmed one trip later, not at the next ping
    immediateFlushDue_ = true;
    lastPingSent_ = now - kPingEveryMs;  // fire the first active RTT probe immediately
    why_ = "connected with " + addrText(peer_) + " (encrypted)";
}

void Link::onData(Addr from, const uint8_t* data, size_t size, uint32_t now, uint64_t nowUs) {
    const uint64_t us = nowUs ? nowUs : static_cast<uint64_t>(now) * 1000ull;
    if (!keyed_ || size < kHeader + kAckSize + crypto::kTagSize) return void(stats_.rejected++);
    // S1.10: another address counts only while the connection is being set up and it is one of the ways tried, or
    // once the known one has gone silent (a router gave a new port). Either way the packet must decrypt.
    if (from != peer_) {
        const bool known = role_ == Role::Guest ? expecting_ || candidate(from) != nullptr
                                                : std::find(helloFrom_.begin(), helloFrom_.end(), from) != helloFrom_.end();
        const bool moved = state_ == State::Connected
                               ? static_cast<int32_t>(now - heard_) >= static_cast<int32_t>(kMigrateAfterMs)
                               : known;
        if (!moved) return void(stats_.rejected++);
    }
    uint32_t conn;
    uint64_t seq;
    std::memcpy(&conn, data + 1, 4);
    std::memcpy(&seq, data + 5, 8);
    if (conn != connId_ || seq == 0) return void(stats_.rejected++);
    // Seen already, or too old for the window: dropped before it costs a decryption.
    if (seq <= recvTop_) {
        const uint64_t d = recvTop_ - seq;
        if (d == 0 || d > 128 || seen(d)) return void(stats_.rejected++);
    }
    uint8_t nonce[12];
    nonceFor(recvPrefix_, seq, nonce);
    std::vector<uint8_t> plain(size - kHeader - crypto::kTagSize);
    if (!recvKey_.open(nonce, data, kHeader, data + kHeader, size - kHeader, plain.data()))
        return void(stats_.rejected++);
    if (from != peer_ && seq > recvTop_) {  // only the newest packet moves us, never an old one caught and re-sent
        peer_ = from;
        path_ = pathOf(from);
        if (state_ == State::Connected) why_ = "now reached at " + addrText(from);
    }
    // Genuine: only now does it move the window.
    if (seq > recvTop_) {
        const uint64_t k = seq - recvTop_;
        if (k >= 128) {
            recvLo_ = recvHi_ = 0;
        } else if (k >= 64) {
            recvHi_ = k == 64 ? recvLo_ : recvLo_ << (k - 64);
            recvLo_ = 0;
        } else {
            recvHi_ = (recvHi_ << k) | (recvLo_ >> (64 - k));
            recvLo_ <<= k;
        }
        if (recvTop_) mark(k);
        recvTop_ = seq;
    } else {
        mark(recvTop_ - seq);
    }
    heard_ = now;
    stats_.packetsIn++;
    countBytes(false, size, now);
    if (log_) {
        log_->onPacket(false, size);
        log_->onCtrl(false, CtrlKind::Data, size);
    }
    if (state_ != State::Connected) confirmed(now);

    Reader r(plain.data(), plain.size());
    const uint64_t ack = r.u64();
    const uint64_t lo = r.u64();
    const uint64_t hi = r.u64();
    if (!r.ok()) return;
    onAck(ack, lo, hi, now);
    while (!r.atEnd() && r.ok()) {
        const uint8_t kind = r.u8();
        if (kind == kState) {
            const uint16_t n = r.u16();
            const uint8_t* p = r.view(n);
            if (p) {
                if (log_) log_->onState(false, peekType(p, n), n);
                in_.push_back({false, std::vector<uint8_t>(p, p + n), now});
            }
        } else if (kind == kEvent) {
            const uint32_t id = r.u32();
            const uint8_t flags = r.u8();
            const uint16_t n = r.u16();
            const uint8_t* p = r.view(n);
            if (!p) break;
            ackDue_ = true;
            immediateFlushDue_ = true;
            takePiece(id, (flags & 1) != 0, p, n, now);
            if (state_ != State::Connected) return;  // it was too large: lost
        } else if (kind == kBye) {
            if (log_) log_->onCtrl(false, CtrlKind::Bye, 1);
            lose("the other player left", now);
            return;
        } else if (kind == kPing) {
            const uint32_t t = r.u32();
            if (r.ok()) {
                if (log_) log_->onCtrl(false, CtrlKind::Ping, 5);
                pongs_.push_back(t);
                ackDue_ = true;
                immediateFlushDue_ = true;
            }
        } else if (kind == kPong) {
            const uint32_t t = r.u32();
            if (r.ok()) {
                if (log_) log_->onCtrl(false, CtrlKind::Pong, 5);
                PendingPing& pp = pendingPings_[t % kPendingPings];
                if (pp.valid && pp.token == t) {
                    pp.valid = false;
                    if (us >= pp.sentUs) {
                        const float ms = static_cast<float>(us - pp.sentUs) / 1000.0f;
                        if (ms < 10000.0f) {
                            if (!havePongRtt_) {
                                // Replace any coarse pre-pong handshake ACK seed with clean kPong timing.
                                haveRtt_ = false;
                                rttWinCount_ = rttWinPos_ = 0;
                            }
                            havePongRtt_ = true;
                            lastPongAt_ = now;
                            rttSample(ms);
                        }
                    }
                } else if (now - t < 10000) {
                    if (!havePongRtt_) {
                        haveRtt_ = false;
                        rttWinCount_ = rttWinPos_ = 0;
                    }
                    havePongRtt_ = true;
                    lastPongAt_ = now;
                    rttSample(static_cast<float>(now - t));
                }
            }
        } else {
            break;  // a newer chunk this version does not know
        }
    }
}

void Link::takePiece(uint32_t id, bool more, const uint8_t* data, size_t n, uint32_t now) {
    if (id < nextIn_ || id - nextIn_ >= kReorder) return;  // had it, or too far ahead (it comes again)
    ahead_.try_emplace(id, more, std::vector<uint8_t>(data, data + n));
    for (auto it = ahead_.find(nextIn_); it != ahead_.end(); it = ahead_.find(nextIn_)) {
        joining_.insert(joining_.end(), it->second.second.begin(), it->second.second.end());
        const bool last = !it->second.first;
        ahead_.erase(it);
        nextIn_++;
        if (joining_.size() > kMaxEvent) {
            lose("the other player sent an event over 256 KB", now);
            return;
        }
        if (last) {
            if (log_) log_->onEvent(false, eventKind(joining_), joining_.size(), joining_.size() > 2 ? joining_[2] : 0);
            in_.push_back({true, std::move(joining_), now});
            joining_.clear();
            stats_.eventsIn++;
        }
    }
}

void Link::rttSample(float ms) {
    if (!(ms >= 0.0f) || ms >= 10000.0f) return;
    rttWin_[rttWinPos_] = ms;
    rttWinPos_ = (rttWinPos_ + 1) % rttWin_.size();
    if (rttWinCount_ < rttWin_.size()) rttWinCount_++;

    std::array<float, 5> sorted{};
    for (size_t i = 0; i < rttWinCount_; i++) sorted[i] = rttWin_[i];
    std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(rttWinCount_));
    const float med = sorted[rttWinCount_ / 2];

    std::array<float, 5> devs{};
    for (size_t i = 0; i < rttWinCount_; i++) devs[i] = std::abs(rttWin_[i] - med);
    std::sort(devs.begin(), devs.begin() + static_cast<std::ptrdiff_t>(rttWinCount_));
    const float mad = devs[rttWinCount_ / 2];

    if (!haveRtt_ || rttWinCount_ <= 3) {
        // During the first 3 probes, track the median/MAD directly so a single handshake/ECDH startup spike
        // clears within < 0.75 s instead of decaying slowly for 5+ seconds.
        srtt_ = med;
        rttvar_ = rttWinCount_ == 1 ? std::clamp(med * 0.15f, 0.0f, 15.0f) : mad;
        haveRtt_ = true;
    } else {
        const float dev = std::max(std::abs(med - srtt_), mad);
        rttvar_ = 0.75f * rttvar_ + 0.25f * dev;
        srtt_ = 0.80f * srtt_ + 0.20f * med;
    }
    stats_.rttMs = srtt_;
    stats_.rttVarMs = rttvar_;
}

uint32_t Link::rto() const {
    if (!haveRtt_) return 250;
    const float v = srtt_ + 4 * rttvar_;
    return static_cast<uint32_t>(std::clamp(v, 30.f, 1000.f));
}

void Link::settle(SentPacket& p, bool acked, uint32_t now) {
    p.settled = true;
    const uint32_t slot = outcomeN_ % 256;
    if (outcomeN_ >= 256) lostIn256_ -= outcomes_[slot];
    outcomes_[slot] = acked ? 0 : 1;
    lostIn256_ += outcomes_[slot];
    outcomeN_++;
    stats_.recentLoss += ((acked ? 0.f : 1.f) - stats_.recentLoss) / 16.f;
    if (!pieces_.empty()) {
        const uint32_t base = pieces_.front().id;
        for (uint32_t id : p.pieces) {
            if (id < base || id - base >= pieces_.size()) continue;
            OutPiece& piece = pieces_[id - base];
            if (acked) piece.acked = true;
            else if (!piece.acked) piece.due = now;  // lost with this packet: again at the next flush
        }
    }
    p.pieces.clear();
    while (!pieces_.empty() && pieces_.front().acked) pieces_.pop_front();
}

bool Link::seen(uint64_t back) const {
    return back <= 64 ? (recvLo_ >> (back - 1)) & 1 : (recvHi_ >> (back - 65)) & 1;
}

void Link::mark(uint64_t back) {
    if (back == 0 || back > 128) return;
    if (back <= 64) recvLo_ |= 1ull << (back - 1);
    else recvHi_ |= 1ull << (back - 65);
}

void Link::onAck(uint64_t ack, uint64_t lo, uint64_t hi, uint32_t now) {
    if (ack == 0 || ack > sendSeq_) return;
    SentPacket& top = ring_[ack % kRing];
    if (top.seq == ack && !top.settled) {
        // Delayed piggyback ACKs include peer script-frame wait (up to 55+ ms on 18 Hz VODKA).
        // Only use them as a coarse seed when no active kPong RTT has arrived recently.
        if (!havePongRtt_ || static_cast<int32_t>(now - lastPongAt_) >= 2000) {
            const int32_t sampleMs = static_cast<int32_t>(now - top.at);
            if (sampleMs >= 0) rttSample(static_cast<float>(sampleMs));
        }
        settle(top, true, now);
    }
    for (int i = 0; i < 128; i++) {
        const bool bit = i < 64 ? (lo >> i) & 1 : (hi >> (i - 64)) & 1;
        if (!bit || ack < static_cast<uint64_t>(i) + 2) continue;
        SentPacket& p = ring_[(ack - 1 - i) % kRing];
        if (p.seq == ack - 1 - i && !p.settled) settle(p, true, now);
    }
    // Three later packets got through and this one not, and it is older than a round trip: lost (fast
    // retransmit; the time keeps a packet that is merely overtaken from counting as lost, as in QUIC).
    const int32_t late = haveRtt_ ? static_cast<int32_t>(srtt_ * 1.125f) + 1 : 0;
    for (auto& p : ring_)
        if (!p.settled && p.seq + 3 <= ack && static_cast<int32_t>(now - p.at) >= late) settle(p, false, now);
}

// ---- Outgoing -----------------------------------------------------------------------------------------------------

void Link::send(const std::vector<uint8_t>& message, uint8_t priority, uint32_t key) {
    if (state_ != State::Connected || message.empty() || message.size() > kRoom - 3) return;
    if (key)
        for (auto& q : states_)
            if (q.key == key) {
                q.priority = priority;
                q.data = message;
                stats_.statesDropped++;
                return;
            }
    states_.push_back({priority, key, message});
}

void Link::cancelState(uint32_t key) {
    if (key) std::erase_if(states_, [key](const QueuedState& q) { return q.key == key; });
}

void Link::setStateBudget(uint32_t bytesPerSecond) {
    budgetBps_ = bytesPerSecond;
    budgetTokens_ = std::min(budgetTokens_, static_cast<float>(bytesPerSecond) / 5);
}

bool Link::post(const std::vector<uint8_t>& message) {
    if (state_ != State::Connected || message.empty() || message.size() > kMaxEvent) return false;
    for (size_t at = 0; at < message.size(); at += kPiece) {
        OutPiece p;
        p.id = nextPieceId_++;
        const size_t n = std::min(kPiece, message.size() - at);
        p.data.assign(message.begin() + at, message.begin() + at + n);
        p.more = at + n < message.size();
        pieces_.push_back(std::move(p));
    }
    stats_.eventsOut++;
    if (log_) log_->onEvent(true, eventKind(message), message.size(), message.size() > 2 ? message[2] : 0);
    return true;
}

void Link::emit(std::vector<uint8_t>& body, std::vector<uint32_t>& pieces, uint32_t now) {
    const uint64_t seq = ++sendSeq_;
    Writer plain;
    plain.u64(recvTop_);
    plain.u64(recvLo_);
    plain.u64(recvHi_);
    plain.put(body.data(), body.size());
    std::vector<uint8_t> pkt(kHeader + plain.bytes().size() + crypto::kTagSize);
    pkt[0] = static_cast<uint8_t>(Packet::Data);
    std::memcpy(pkt.data() + 1, &connId_, 4);
    std::memcpy(pkt.data() + 5, &seq, 8);
    uint8_t nonce[12];
    nonceFor(sendPrefix_, seq, nonce);
    if (!sendKey_.seal(nonce, pkt.data(), kHeader, plain.bytes().data(), plain.bytes().size(), pkt.data() + kHeader))
        return;
    SentPacket& slot = ring_[seq % kRing];
    if (!slot.settled) settle(slot, false, now);  // 1024 packets without an answer: long gone
    slot.seq = seq;
    slot.at = now;
    slot.settled = false;
    slot.pieces = pieces;
    countBytes(true, pkt.size(), now);
    if (log_) {
        log_->onPacket(true, pkt.size());
        log_->onCtrl(true, CtrlKind::Data, pkt.size());
    }
    out_.push_back({peer_, std::move(pkt)});
    stats_.packetsOut++;
    lastSent_ = now;
    ackDue_ = false;
    immediateFlushDue_ = false;
    body.clear();
    pieces.clear();
}

void Link::flush(uint32_t now, uint64_t nowUs) {
    if (!keyed_ || !peer_) {
        states_.clear();
        return;
    }
    const uint64_t us = nowUs ? nowUs : static_cast<uint64_t>(now) * 1000ull;
    std::vector<uint8_t> body;
    std::vector<uint32_t> ids;
    body.reserve(kRoom);
    auto room = [&](size_t n) {
        if (body.size() + n > kRoom) emit(body, ids, now);
    };
    for (uint32_t t : pongs_) {
        room(5);
        body.push_back(kPong);
        body.insert(body.end(), reinterpret_cast<const uint8_t*>(&t), reinterpret_cast<const uint8_t*>(&t) + 4);
        if (log_) log_->onCtrl(true, CtrlKind::Pong, 5);
    }
    pongs_.clear();
    // States, the most important first, as far as the budget reaches (a token bucket of up to 200 ms).
    std::stable_sort(states_.begin(), states_.end(),
                     [](const QueuedState& a, const QueuedState& b) { return a.priority < b.priority; });
    if (budgetBps_) {
        const float cap = std::max(static_cast<float>(budgetBps_) / 5, 256.f);
        const int32_t bdt = std::max<int32_t>(0, static_cast<int32_t>(now - budgetAt_));
        budgetTokens_ = std::min(cap, budgetTokens_ + static_cast<float>(bdt) * budgetBps_ / 1000.f);
    }
    budgetAt_ = now;
    const int32_t swDt = static_cast<int32_t>(now - stateWindowAt_);
    if (swDt >= 1000) {
        stats_.stateBps = swDt >= 2000 ? 0 : stateWindow_;
        stateWindow_ = 0;
        stateWindowAt_ = now;
    }
    std::vector<QueuedState> held;
    for (auto& s : states_) {
        const size_t cost = 3 + s.data.size() + 8;  // its share of the packet as well
        if (budgetBps_ && budgetTokens_ < static_cast<float>(cost)) {
            if (s.key) held.push_back(std::move(s));  // waits a frame; without a key it is gone
            else stats_.statesDropped++;
            stats_.statesHeld++;
            continue;
        }
        if (budgetBps_) budgetTokens_ -= static_cast<float>(cost);
        stateWindow_ += static_cast<uint32_t>(s.data.size() + 3);
        if (log_) log_->onState(true, peekType(s.data.data(), s.data.size()), s.data.size());
        room(3 + s.data.size());
        body.push_back(kState);
        const uint16_t n = static_cast<uint16_t>(s.data.size());
        body.insert(body.end(), reinterpret_cast<const uint8_t*>(&n), reinterpret_cast<const uint8_t*>(&n) + 2);
        body.insert(body.end(), s.data.begin(), s.data.end());
    }
    states_ = std::move(held);
    if (state_ == State::Connected) {
        uint32_t inFlight = 0;
        for (const auto& p : pieces_)
            if (p.everSent && !p.acked) inFlight++;
        for (auto& p : pieces_) {
            if (p.acked) continue;
            const bool first = !p.everSent;
            if (first ? inFlight >= kWindow : now - p.due > 0x7FFFFFFFu) continue;  // due is not reached yet
            room(8 + p.data.size());
            body.push_back(kEvent);
            Writer h;
            h.u32(p.id);
            h.u8(p.more ? 1 : 0);
            h.u16(static_cast<uint16_t>(p.data.size()));
            body.insert(body.end(), h.bytes().begin(), h.bytes().end());
            body.insert(body.end(), p.data.begin(), p.data.end());
            ids.push_back(p.id);
            if (first) inFlight++;
            else stats_.resent++;
            p.everSent = true;
            p.tries++;
            const uint32_t backoff = rto() << std::min(p.tries - 1, 4);
            p.due = now + std::min<uint32_t>(backoff, 2000);
        }
    }
    // Active 4-Hz RTT probe even during steady traffic (5 bytes, kProtocol=5 compatible), plus idle keepalive.
    const int32_t pingInterval = static_cast<int32_t>(havePongRtt_ ? kPingEveryMs : kIdlePingMs);
    const bool wantPing =
        (state_ == State::Connected && static_cast<int32_t>(now - lastPingSent_) >= pingInterval) ||
        (body.empty() && static_cast<int32_t>(now - lastSent_) >= static_cast<int32_t>(kIdlePingMs));
    if (wantPing) {
        room(5);
        uint32_t tok = ++pingSeq_;
        if (tok == 0) tok = ++pingSeq_;
        PendingPing& pp = pendingPings_[tok % kPendingPings];
        pp.token = tok;
        pp.sentUs = us;
        pp.sentMs = now;
        pp.valid = true;
        lastPingSent_ = now;
        body.push_back(kPing);
        body.insert(body.end(), reinterpret_cast<const uint8_t*>(&tok), reinterpret_cast<const uint8_t*>(&tok) + 4);
        if (log_) log_->onCtrl(true, CtrlKind::Ping, 5);
    }
    if (!body.empty() || ackDue_) emit(body, ids, now);
}

}  // namespace luzlink
