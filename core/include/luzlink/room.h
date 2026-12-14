// LuzLink core: rooms and friends (S1.11, docs/raeume.md). Two players find each other with nothing but a short
// room code (or, once they played together, nothing at all: a friend), no address, no copy and paste.
//
// How: both look up the same spot in the public BitTorrent DHT (BEP 5), derived from the room key, from the game's
// own UDP socket. The DHT nodes keep the public address each side announced. The guest then sends the host a probe
// that proves it knows the room key; the host answers with its invite code (invite.h), sealed with the same key. From
// there it is the invite code's way: every address at once, the host's key checked in the handshake. The host also
// knocks at every guest it sees in the DHT, so a router that only lets in answers opens both ways.
//
// Everything here is pure (bytes in, bytes out, bounds-checked); the plugin and fakepeer feed packets and time.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "luzlink/link.h"
#include "luzlink/path.h"

namespace luzlink {

using RoomKey = std::array<uint8_t, 32>;
using NodeId = std::array<uint8_t, 20>;

constexpr uint8_t kRoomPacket = 0x16;  // link.h Packet::Room
constexpr uint8_t kKrpcByte = 'd';     // a bencoded KRPC message starts with a dictionary
constexpr size_t kRoomCodeDigits = 6;

// ---- Room codes ------------------------------------------------------------------------------------------------

std::string makeRoomCode();                         // six random digits, "482913"
std::string roomCodeIn(const std::string& text);   // "482 913", "482-913", " 482913 ": the digits; else empty
std::string roomCodeText(const std::string& code);  // "482 913"
RoomKey roomKeyOfCode(const std::string& code);    // the six digits
RoomKey roomKeyOfSecret(const uint8_t* secret, size_t n);  // a friend's shared secret
NodeId roomInfohash(const RoomKey& key);           // where in the DHT the room lies
std::array<uint8_t, 4> roomTag(const RoomKey& key);

// ---- Bencode (BEP 3), only as much as KRPC needs ---------------------------------------------------------------

struct BValue {
    enum class T : uint8_t { Int, Str, List, Dict } t = T::Str;
    int64_t i = 0;
    std::string s;
    std::vector<BValue> list;
    std::vector<std::pair<std::string, BValue>> dict;
    const BValue* get(const char* key) const;  // a dictionary's value, or null
};
// False on anything malformed, too deep (8), too many items (512) or with bytes left over.
bool bdecode(const uint8_t* data, size_t n, BValue& out);
std::string bstr(const std::string& s);  // "4:spam"

// ---- One DHT lookup (BEP 5 get_peers, then announce_peer) ------------------------------------------------------

class DhtLookup {
public:
    static constexpr size_t kK = 8, kAlpha = 4, kMaxNodes = 64, kMaxPeers = 32;
    static constexpr uint32_t kQueryTimeoutMs = 1500, kLookupMs = 9000;

    struct Stats {
        uint32_t lookups = 0, queries = 0, answers = 0, announced = 0, peersSeen = 0;
    };

    // Where a lookup starts when it knows nobody closer (router.bittorrent.com …), resolved by the caller.
    void setBootstrap(std::vector<Addr> nodes);
    bool haveBootstrap() const { return !bootstrap_.empty(); }
    // A lookup for TARGET; with ANNOUNCEPORT it announces this socket there at the end (implied_port: the DHT stores
    // the address it sees, which is what the router opened). Starts from the closest nodes of the last lookup.
    void start(const NodeId& target, uint16_t announcePort, uint32_t now);
    void stop();
    bool busy() const { return active_; }
    void forgetSeen() { seen_.clear(); }  // the next lookup names peers seen before again (FriendNet: per friend)
    // A KRPC packet: true when it was one (ours or not: never the link's).
    bool onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now);
    void tick(uint32_t now);
    std::vector<Link::Out>& outbox() { return out_; }
    // Peers the DHT named for the target, the first found first. take() empties the list.
    std::vector<Addr> take();
    const Stats& stats() const { return stats_; }
    size_t nodesKnown() const { return nodes_.size(); }

private:
    enum class St : uint8_t { New, Asked, Answered, Failed };
    struct Node {
        Addr addr = 0;
        NodeId id{};
        bool haveId = false;
        St st = St::New;
        uint32_t askedAt = 0;
        uint16_t tid = 0;
        std::string token;
    };
    void addNode(Addr a, const NodeId* id);
    void sortNodes();
    void ask(Node& n, uint32_t now);
    void announce(uint32_t now);
    bool closestSettled() const;
    std::string txn(uint16_t tid) const;

    NodeId self_{}, target_{};
    std::vector<Addr> bootstrap_;
    std::vector<Node> nodes_;
    std::vector<Node> warm_;  // the closest answering nodes of the last lookup: the next one starts there
    std::vector<Addr> found_;
    std::vector<Addr> seen_;  // every peer named once
    std::vector<Link::Out> out_;
    bool active_ = false, allowPrivate_ = false, selfMade_ = false;
    uint16_t announcePort_ = 0, nextTid_ = 1;
    uint32_t since_ = 0;
    Stats stats_;
};

// ---- The room: DHT, probe, answer, knock -----------------------------------------------------------------------

class RoomFinder {
public:
    enum class Role : uint8_t { Off, Host, Guest };
    static constexpr uint32_t kHostLookupEveryMs = 10000, kGuestLookupEveryMs = 4000, kConnectedLookupEveryMs = 60000;
    static constexpr uint32_t kProbeEveryMs = 600, kTargetForMs = 25000;
    static constexpr size_t kMaxTargets = 24;

    struct Info {
        uint32_t lookups = 0, dhtAnswers = 0, announced = 0, peersSeen = 0, probesSent = 0, probesIn = 0,
                 answersIn = 0, answersSent = 0, knocksSent = 0, knocksIn = 0;
        size_t nodes = 0;
        bool bootstrapped = false;
    };

    void startHost(const RoomKey& key, uint16_t port, uint32_t now);
    void startGuest(const RoomKey& key, uint16_t port, uint32_t now);
    void stop();
    Role role() const { return role_; }
    void setBootstrap(std::vector<Addr> nodes, uint32_t now);
    // Guest: also probe these (LAN broadcasts on the usual game ports): a host in the same network answers there.
    void setLanTargets(std::vector<Addr> targets) { lan_ = std::move(targets); }
    // Our own public address (STUN): not knocked at, not probed.
    void setSelf(Addr a) { self_ = a; }
    // Host: the invite code the answer carries. Empty: not ready, probes wait.
    void setInvite(std::string code) { invite_ = std::move(code); }

    // A room packet (0x16) or a KRPC one ('d'): true when it was one.
    bool onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now);
    void tick(uint32_t now, bool connected);
    std::vector<Link::Out>& outbox() { return out_; }

    // Guest: the host answered. Its invite code, and where the answer came from (a way that works).
    bool found() const { return found_; }
    const std::string& foundInvite() const { return foundInvite_; }
    Addr foundFrom() const { return foundFrom_; }
    Info info() const;

private:
    struct Target {
        Addr addr = 0;
        uint32_t since = 0, lastAt = 0;
    };
    void reset(Role role, const RoomKey& key, uint16_t port, uint32_t now);
    void addTarget(Addr a, uint32_t now);
    void sendProbe(Addr to, uint32_t now);
    void sendKnock(Addr to);
    void onRoom(Addr from, const uint8_t* data, size_t n, uint32_t now);

    Role role_ = Role::Off;
    RoomKey key_{};
    std::array<uint8_t, 4> tag_{};
    uint16_t port_ = 0;
    uint32_t since_ = 0, lookupAt_ = 0, lanAt_ = 0, answerWindowAt_ = 0;
    uint32_t answersInWindow_ = 0;
    bool looked_ = false;
    DhtLookup dht_;
    std::vector<Target> targets_;
    std::vector<Addr> lan_;
    std::vector<std::array<uint8_t, 16>> nonces_;  // the guest's recent probe nonces
    Addr self_ = 0;
    std::string invite_;
    bool found_ = false;
    std::string foundInvite_;
    Addr foundFrom_ = 0;
    std::vector<Link::Out> out_;
    Info info_;
};

// Room packets on their own, for the tests.
std::vector<uint8_t> encodeRoomProbe(const RoomKey& key, const std::array<uint8_t, 16>& nonce);
std::vector<uint8_t> encodeRoomAnswer(const RoomKey& key, const std::array<uint8_t, 16>& nonce, const std::string& invite);
std::vector<uint8_t> encodeRoomKnock(const RoomKey& key);
bool decodeRoomProbe(const RoomKey& key, const uint8_t* data, size_t n, std::array<uint8_t, 16>& nonce);
bool decodeRoomAnswer(const RoomKey& key, const uint8_t* data, size_t n, std::array<uint8_t, 16>& nonce,
                      std::string& invite);
bool decodeRoomKnock(const RoomKey& key, const uint8_t* data, size_t n);

// ---- Friends ---------------------------------------------------------------------------------------------------

using PlayerId = std::array<uint8_t, 16>;  // random once per PC and Windows user; not a secret

struct Friend {
    PlayerId id{};
    std::string name;
    uint64_t model = 0;   // the lead they played last
    std::array<uint8_t, 32> secret{};  // shared by the two of you: your private room
    int64_t lastPlayed = 0;  // unix seconds
};

constexpr size_t kMaxFriends = 32;
std::vector<uint8_t> encodeFriends(const std::vector<Friend>& list);
bool decodeFriends(const uint8_t* data, size_t n, std::vector<Friend>& out);
std::string playerIdText(const PlayerId& id);  // 32 hex digits
bool playerIdOf(const std::string& hex, PlayerId& out);
// Who opens the room when two friends both press "play": the smaller id. Both decide alone and agree.
bool friendHosts(const PlayerId& mine, const PlayerId& theirs);
// Upsert by id, newest first, at most kMaxFriends (the longest unplayed goes).
void rememberFriend(std::vector<Friend>& list, const Friend& f);

// Ev::Friend (events.h, 35): Hello from both sides once connected; then the host sends the shared secret.
struct FriendEvent {
    enum Op : uint8_t { Hello = 1, Secret = 2 };
    uint8_t op = Hello;
    PlayerId id{};
    std::string name;                  // Hello: up to 32 bytes
    std::array<uint8_t, 32> secret{};  // Secret
};
std::vector<uint8_t> encodeEvent(const FriendEvent& e);
bool decodeEvent(const std::vector<uint8_t>& message, FriendEvent& out);

}  // namespace luzlink
