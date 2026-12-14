// LuzLink core: the channel between two players (protocol 4, docs/kanal.md). No sockets here: the plugin (and
// fakepeer, and the tests) hand in what arrived and send what the outbox holds, so all of it is tested offline.
//
// One host, one guest. The guest calls with Hello (its fresh P-256 key) every 0.5 s; the host answers Welcome (its
// own); both derive the keys (ECDH, HKDF over the whole handshake). From then on every packet is AES-256-GCM: forged,
// changed or replayed packets are dropped. The connection stands once a packet of the other side decrypts.
//
// Two kinds of messages ride in the same packets:
// - states (send): unreliable, only the newest counts (where a player is, how a car moves);
// - events (post): reliable and in order, each exactly once, split and joined again when large (up to 256 KB).
// What is sent in a frame leaves at flush(), at the end of that frame. Lost events go again after about one round
// trip (RTO after RFC 6298, and at once when three later packets got through).
#pragma once
#include <array>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "luzlink/crypto.h"
#include "luzlink/path.h"
#include "luzlink/wire.h"

namespace luzlink {

class TrafficLog;

// Addr (path.h). IPv4: ip << 16 | port, ip in network order as read (a.b.c.d = a<<24|b<<16|c<<8|d). 0: none.
// addrIp and addrPort are for IPv4 addresses only (isAddr6 first).
inline Addr makeAddr(uint32_t ip, uint16_t port) { return (static_cast<uint64_t>(ip) << 16) | port; }
inline uint32_t addrIp(Addr a) { return static_cast<uint32_t>(a >> 16); }
inline uint16_t addrPort(Addr a) { return static_cast<uint16_t>(a & 0xFFFF); }
std::string addrText(Addr a);

constexpr uint32_t kMagic = 0x4B4C5A4Cu;  // "LZLK"
// 2: Combat (0.3.0), 3: World (0.4.0), 4: the encrypted, reliable channel (0.6.0), 5: LuzLink's version in the
// handshake and a detailed Refuse (0.7.0). Two different ones refuse each other.
constexpr uint16_t kProtocol = 5;
constexpr uint16_t kDefaultPort = 27315;

// Packet types (the first byte, in the clear).
enum class Packet : uint8_t {
    OldHello = 3, Hello = 0x10, Welcome = 0x11, Refuse = 0x12,
    Punch = 0x13, Beacon = 0x14, RelayHello = 0x15,  // S1.10 (invite.h): not the link's, the connector's
    Room = 0x16,  // S1.11 (room.h): room probe, answer and knock; KRPC (DHT) packets start with 'd' (0x64)
    Data = 0x20,
};

// Who a side is: sent in Hello and Welcome, bound into the keys.
struct PeerInfo {
    uint16_t protocol = kProtocol;
    uint32_t session = 0;  // random per start: a new one means the peer restarted
    uint32_t build = 0;    // the game's build (LuzHook's getGameVersion); 0 unknown. Two known, different ones refuse
    uint32_t hook = 0;     // LuzHook's version
    uint64_t model = 0;    // the lead the sender plays
    std::string name;      // up to 32 bytes
    uint32_t version = 0;  // LuzLink's (compat.h kLinkVersion); major or minor different: refused
};

class Link {
public:
    enum class Role : uint8_t { Host, Guest };
    enum class State : uint8_t { Off, Waiting, Connected, Refused };
    enum class Refusal : uint8_t { None = 0, Protocol = 1, Build = 2, Busy = 3, Version = 4 };

    struct Out {
        Addr to;
        std::vector<uint8_t> data;
    };
    struct Delivery {
        bool event;  // false: a state
        std::vector<uint8_t> data;
        uint32_t recvMs = 0;  // local receive timestamp (ms) captured on socket arrival
    };
    struct Stats {
        float rttMs = 0, rttVarMs = 0;  // smoothed round trip and its spread (0 before the first sample)
        float loss = 0;                 // share of packets lost, over the last 256 settled ones
        float recentLoss = 0;           // S1.8: the same, quick (each packet weighs 1/16): for congestion control
        uint32_t upBps = 0, downBps = 0;  // bytes a second, over the last whole second
        uint32_t inFlight = 0, queued = 0;  // event pieces sent and not yet acknowledged; waiting to be sent
        uint32_t resent = 0;                // event pieces sent again
        uint32_t eventsIn = 0, eventsOut = 0;  // whole events delivered, posted
        uint32_t packetsIn = 0, packetsOut = 0;
        uint32_t rejected = 0;  // packets dropped: forged, replayed, from strangers
        uint32_t statesHeld = 0, statesDropped = 0;  // S1.8: kept back by the budget a frame; replaced while waiting
        uint32_t stateBps = 0;                       // state bytes a second, over the last whole second
    };

    static constexpr uint32_t kCallEveryMs = 500;
    // Silence this long ends a connection. A paused game still answers (the plugin's pause beat, S1.7), so silence
    // is the network or a crash: 12 s ride out a short outage, and events sent meanwhile still arrive.
    static constexpr uint32_t kTimeoutMs = 12000;
    static constexpr uint32_t kIdlePingMs = 100;
    static constexpr uint32_t kPingEveryMs = 250;  // active 4-Hz RTT probe even during steady traffic
    static constexpr size_t kMaxPacket = 1200;
    static constexpr size_t kPiece = 1000;          // events are cut into pieces of this size
    static constexpr size_t kMaxEvent = 256 * 1024;
    static constexpr uint32_t kWindow = 96;         // event pieces in flight: the acks' 128 bits cover them
    static constexpr uint32_t kReorder = 4096;      // event pieces held ahead of a gap

    Link();
    ~Link();
    Link(const Link&) = delete;
    Link& operator=(const Link&) = delete;

    // HOST: waits for anyone. GUEST: calls PEER.
    void start(Role role, Addr peer, const PeerInfo& me, uint32_t now);
    // S1.10: a guest that calls all these at once (each after its delay); the first that answers wins. With EXPECT
    // (from an invite code) only the host whose key has that fingerprint is taken, from wherever it answers.
    void start(Role role, const std::vector<Candidate>& peers, const PeerInfo& me, uint32_t now,
               const Fingerprint* expect = nullptr);
    void stop();  // a Bye to the peer (in the outbox), then Off
    // Another way to the same host (a punch arrived from there): called as well, at once.
    void addCandidate(Addr a, PathKind kind, uint32_t now);
    // S1.10, a host: this key for every handshake instead of a fresh one each, so an invite code can name it. Kept
    // by the caller; set before start(). Null: a fresh key each time.
    void setIdentity(std::shared_ptr<crypto::KeyPair> identity) { identity_ = std::move(identity); }
    // S1.10, a host: what the peer's address means here (the relay; whether the router forwards the port).
    void setHostPaths(Addr relay, bool mapped) { relay_ = relay, mapped_ = mapped; }
    // How the peer is reached (Unknown while not connected).
    PathKind path() const { return state_ == State::Connected ? path_ : PathKind::Unknown; }
    // The guest: the host proved the key the invite code names, so nobody can be in between.
    bool verified() const { return keyed_ && verified_; }
    // Guest: answers from someone with another key than the code names.
    uint32_t wrongKey() const { return wrongKey_; }
    // Silence of the current address after which a genuine packet from a new one moves the connection (NAT drift).
    static constexpr uint32_t kMigrateAfterMs = 2000;

    // Every frame: calls, timeouts.
    void tick(uint32_t now);
    // A packet from FROM. What it carried goes to the inbox. NOWUS (optional, 0: falls back to now*1000) gives
    // sub-millisecond RTT timing when driven from a real clock.
    void onPacket(Addr from, const uint8_t* data, size_t size, uint32_t now, uint64_t nowUs = 0);
    // A state (wire.h) for this frame's packet; dropped unless connected. PRIORITY (pacer.h: lower first) orders
    // them when the budget runs out; KEY (not 0): a newer state with the same key this frame replaces the older.
    void send(const std::vector<uint8_t>& message, uint8_t priority = 0, uint32_t key = 0);
    // S1.8: the bytes a second states may take (0: no limit). What does not fit waits, as the newest, a frame; the
    // least important goes first. Events, acks and pings are not counted (they are small and must go).
    void setStateBudget(uint32_t bytesPerSecond);
    void cancelState(uint32_t key);  // discard a held state when its entity disappears or changes hands
    // S1.9: optional per-second traffic logger (non-owning; null disables).
    void setTrafficLog(TrafficLog* log) { log_ = log; }
    // An event: arrives exactly once, in order. False when not connected or larger than kMaxEvent.
    bool post(const std::vector<uint8_t>& message);
    // At the end of the frame: packs the frame's states, due events, acks and pings into packets in the outbox.
    // NOWUS (optional, 0: falls back to now*1000) stamps outgoing active kPing probes with microsecond accuracy.
    void flush(uint32_t now, uint64_t nowUs = 0);
    // True when a kPong or reliable ACK is queued and should leave the socket immediately (I/O thread fast path).
    bool needsImmediateFlush() const { return !pongs_.empty() || immediateFlushDue_; }
    // True when an active 4-Hz RTT probe should be emitted.
    bool pingDue(uint32_t now) const {
        if (state_ != State::Connected || !keyed_ || !peer_) return false;
        const int32_t interval = static_cast<int32_t>(havePongRtt_ ? kPingEveryMs : kIdlePingMs);
        return static_cast<int32_t>(now - lastPingSent_) >= interval;
    }

    std::vector<Out>& outbox() { return out_; }
    std::vector<Delivery>& inbox() { return in_; }

    State state() const { return state_; }
    Role role() const { return role_; }
    Addr peer() const { return peer_; }
    const PeerInfo& me() const { return me_; }
    const PeerInfo& peerInfo() const { return peerInfo_; }
    uint64_t peerModel() const { return peerInfo_.model; }
    uint32_t peerSession() const { return peerInfo_.session; }
    // The host: the last caller it turned away (another build or version), and how many so far.
    uint32_t turnedAway() const { return turnedCount_; }
    const PeerInfo& turnedInfo() const { return turned_; }
    Refusal turnedWhy() const { return turnedWhy_; }
    Refusal refusal() const { return refusal_; }
    // Bumped whenever a (new) peer connects: the caller starts the puppet afresh.
    uint32_t generation() const { return generation_; }
    const std::string& why() const { return why_; }  // the last change, for the status panel
    uint32_t received() const { return stats_.packetsIn; }
    uint32_t sent() const { return stats_.packetsOut; }
    uint32_t silentMs(uint32_t now) const {
        if (state_ != State::Connected) return 0;
        const int32_t d = static_cast<int32_t>(now - heard_);
        return d > 0 ? static_cast<uint32_t>(d) : 0u;
    }
    const Stats& stats() const { return stats_; }
    // Six digits both sides show (the same only without anyone in between), e.g. "482 913". Empty before the keys.
    const std::string& safetyCode() const { return code_; }
    bool encrypted() const { return keyed_; }

private:
    struct SentPacket {
        uint64_t seq = 0;
        uint32_t at = 0;
        bool settled = true;  // acknowledged or given up as lost
        std::vector<uint32_t> pieces;
    };
    struct OutPiece {
        uint32_t id = 0;
        bool more = false;
        std::vector<uint8_t> data;
        bool acked = false, everSent = false;
        uint32_t due = 0;  // when to send it (again)
        int tries = 0;
    };

    void reset();
    void newAttempt(uint32_t now);
    void hello(uint32_t now);
    const Candidate* candidate(Addr a) const;
    PathKind pathOf(Addr a) const;
    void lose(const std::string& why, uint32_t now);
    void refuse(Addr to, Refusal why, uint32_t session, uint32_t now);
    void onHello(Addr from, const uint8_t* data, size_t size, uint32_t now);
    void onWelcome(Addr from, const uint8_t* data, size_t size, uint32_t now);
    void onRefuse(Addr from, const uint8_t* data, size_t size);
    void onData(Addr from, const uint8_t* data, size_t size, uint32_t now, uint64_t nowUs);
    bool deriveKeys(const uint8_t* peerPublic, const uint8_t* guestNonce, const uint8_t* hostNonce);
    void confirmed(uint32_t now);
    void onAck(uint64_t ack, uint64_t lo, uint64_t hi, uint32_t now);
    void settle(SentPacket& p, bool acked, uint32_t now);
    void rttSample(float ms);
    uint32_t rto() const;
    void takePiece(uint32_t id, bool more, const uint8_t* data, size_t n, uint32_t now);
    void emit(std::vector<uint8_t>& body, std::vector<uint32_t>& pieces, uint32_t now);
    void countBytes(bool up, size_t bytes, uint32_t now);

    Role role_ = Role::Host;
    State state_ = State::Off;
    Refusal refusal_ = Refusal::None;
    Addr peer_ = 0;
    std::vector<Candidate> calls_;  // whom the guest calls
    std::vector<Addr> helloFrom_;   // host: the ways this guest's Hello came
    std::shared_ptr<crypto::KeyPair> identity_;
    Fingerprint expect_{};
    bool expecting_ = false, verified_ = false, mapped_ = false;
    Addr relay_ = 0;
    PathKind path_ = PathKind::Unknown;
    uint32_t calledSince_ = 0, wrongKey_ = 0, refusedHintAt_ = 0;
    PeerInfo me_, peerInfo_;
    PeerInfo turned_;
    Refusal turnedWhy_ = Refusal::None;
    uint32_t turnedCount_ = 0;
    uint32_t lastHello_ = 0, heard_ = 0, generation_ = 0, keyedAt_ = 0;
    std::string why_, code_;
    std::vector<Out> out_;
    std::vector<Delivery> in_;
    struct QueuedState {
        uint8_t priority = 0;
        uint32_t key = 0;
        std::vector<uint8_t> data;
    };
    std::vector<QueuedState> states_;  // this frame's (and what the budget kept back)
    uint32_t budgetBps_ = 0, stateWindow_ = 0, stateWindowAt_ = 0;
    float budgetTokens_ = 0;
    uint32_t budgetAt_ = 0;

    // Handshake.
    std::shared_ptr<crypto::KeyPair> keys_;
    std::array<uint8_t, 16> nonce_{};
    std::vector<uint8_t> helloPkt_, welcomePkt_;  // the guest's Hello and the host's Welcome, as sent
    uint32_t handshakes_ = 0, handshakeSecond_ = 0;
    uint32_t refusedAt_ = 0;
    bool keyed_ = false;

    // Packets.
    crypto::Aead sendKey_, recvKey_;
    std::array<uint8_t, 4> sendPrefix_{}, recvPrefix_{};
    uint32_t connId_ = 0;
    uint64_t sendSeq_ = 0;
    uint64_t recvTop_ = 0, recvLo_ = 0, recvHi_ = 0;  // the highest packet number in; the 128 before it (lo: 1..64)
    bool seen(uint64_t back) const;
    void mark(uint64_t back);
    bool ackDue_ = false;
    bool immediateFlushDue_ = false;
    uint32_t lastSent_ = 0;
    uint32_t lastPingSent_ = 0;
    uint32_t lastPongAt_ = 0;
    bool havePongRtt_ = false;
    uint32_t pingSeq_ = 0;
    struct PendingPing {
        uint32_t token = 0;
        uint64_t sentUs = 0;
        uint32_t sentMs = 0;
        bool valid = false;
    };
    static constexpr size_t kPendingPings = 16;
    std::array<PendingPing, kPendingPings> pendingPings_{};
    std::vector<uint32_t> pongs_;
    static constexpr size_t kRing = 1024;
    std::vector<SentPacket> ring_;

    // Events.
    uint32_t nextPieceId_ = 1;
    std::deque<OutPiece> pieces_;   // oldest not yet acknowledged first
    uint32_t nextIn_ = 1;
    std::map<uint32_t, std::pair<bool, std::vector<uint8_t>>> ahead_;
    std::vector<uint8_t> joining_;
    float srtt_ = 0, rttvar_ = 0;
    bool haveRtt_ = false;
    std::array<float, 5> rttWin_{};
    size_t rttWinPos_ = 0, rttWinCount_ = 0;

    // Numbers.
    Stats stats_;
    TrafficLog* log_ = nullptr;
    std::array<uint8_t, 256> outcomes_{};  // 1 lost, 0 got through
    uint32_t outcomeN_ = 0, lostIn256_ = 0;
    uint32_t upWindow_ = 0, downWindow_ = 0, windowAt_ = 0;
};

}  // namespace luzlink
