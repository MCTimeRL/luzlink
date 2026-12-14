// LuzLink core: friends online (S1.11b, docs/raeume.md "Freunde online"). Who of your friends is in the game, who is
// hosting, play requests, and the invite code of a friend's session on request. A socket of its own, open while the
// game runs: each pair of friends meets under a key made from their shared secret (DHT announce + get_peers, as a
// room), then they keep telling each other how they are, every 10 s, which also keeps both routers open. No game
// headers; the plugin's rooms.cpp feeds it a socket and the friend list.
//
// Packets (Packet::Room 0x16, the second byte above the room's 1..3):
//   4 Status   [0x16][4][tag4][side][u32 seq][u8 status][u8 flags][u16 gamePort][mac16]
//   5 Request  [0x16][5][tag4][side][u32 seq][u8 what][u8 senderStatus][mac16]       ask, accept, decline, cancel
//   6 JoinAsk  [0x16][6][tag4][side][nonce16][u16 gamePort][u8 n][n x ip4][mac16]    "your invite code, please"
//   7 JoinCode [0x16][7][tag4][side][nonce16][u16 len][invite][mac16]
// tag: the pair's; side: 0 from the friend with the smaller PlayerId, 1 from the other (never our own echo); MAC:
// HMAC-SHA256 with the pair's presence key, 16 bytes.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "luzlink/link.h"
#include "luzlink/room.h"

namespace luzlink {

enum class FriendStatus : uint8_t { Offline = 0, Online = 1, Hosting = 2, Playing = 3, Joining = 4 };
const char* friendStatusName(FriendStatus s, bool german);

RoomKey presenceKeyOf(const std::array<uint8_t, 32>& secret);

class FriendNet {
public:
    static constexpr uint32_t kStatusEveryMs = 10000, kOfflineAfterMs = 35000;
    static constexpr uint32_t kLookupEveryMs = 5000;            // one friend per turn
    static constexpr uint32_t kFindAgainMs = 60000, kAnnounceAgainMs = 240000;
    static constexpr uint32_t kRequestForMs = 120000, kAskForMs = 20000, kAskEveryMs = 800;

    enum class Request : uint8_t { Ask = 1, Accept = 2, Decline = 3, Cancel = 4 };

    struct Event {
        enum class Kind : uint8_t { CameOnline, Changed, WentOffline, Requested, Accepted, Declined, Cancelled, JoinCode, JoinAsked };
        Kind kind = Kind::CameOnline;
        PlayerId id{};
        FriendStatus status = FriendStatus::Offline;  // the friend's, as they said
        std::string code;                             // JoinCode: their invite code
        std::vector<Addr> gameAddrs;                  // JoinAsked: where the asker's game socket may be (to knock)
    };

    struct View {
        PlayerId id{};
        FriendStatus status = FriendStatus::Offline;
        Addr addr = 0;
        bool requestIn = false, requestOut = false;  // a play request from them / from you, still open
        FriendStatus requestInFrom = FriendStatus::Online;  // what they were doing when they asked
    };

    // The list (id + secret), and who you are. Keeps what it knew of friends that stay on it.
    void setFriends(const PlayerId& me, const std::vector<Friend>& list, uint32_t now);
    void setBootstrap(std::vector<Addr> nodes) { dht_.setBootstrap(std::move(nodes)); }
    void setPort(uint16_t port) { port_ = port; }
    void setSelf(FriendStatus s, uint16_t gamePort, uint32_t now);
    void setInvite(std::string code) { invite_ = std::move(code); }  // while hosting: what JoinAsk gets

    // Room packets (0x16 4..7) and KRPC: true when it was one.
    bool onPacket(Addr from, const uint8_t* data, size_t n, uint32_t now);
    void tick(uint32_t now);
    std::vector<Link::Out>& outbox() { return out_; }
    std::vector<Event> takeEvents();

    // Actions. False when the friend is unknown (or not online, for request/join).
    bool request(const PlayerId& id, uint32_t now);                 // "let's play"
    bool answer(const PlayerId& id, bool accept, uint32_t now);     // to their request
    bool cancel(const PlayerId& id, uint32_t now);                  // your own request
    // Ask a hosting friend for their invite code, from a game socket on GAMEPORT (LAN IPv4s: LOCAL). Repeats until
    // the code comes (Event JoinCode) or kAskForMs pass.
    bool askJoin(const PlayerId& id, uint16_t gamePort, const std::vector<uint32_t>& local, uint32_t now);

    std::vector<View> view() const;
    FriendStatus statusOf(const PlayerId& id) const;
    size_t online() const;
    const DhtLookup::Stats& dhtStats() const { return dht_.stats(); }
    size_t dhtNodes() const { return dht_.nodesKnown(); }

private:
    struct Peer {
        PlayerId id{};
        RoomKey key{};
        std::array<uint8_t, 4> tag{};
        uint8_t mySide = 0;
        Addr addr = 0;  // where they answered last
        std::vector<Addr> candidates;  // the DHT named these
        uint32_t heardAt = 0, sentAt = 0, lastSeq = 0, foundAt = 0, announcedAt = 0;
        bool heard = false, looked = false, announced = false;
        uint32_t lookups = 0;  // while away: 15 s apart at first (both may have started together), then 60 s
        FriendStatus status = FriendStatus::Offline;
        uint16_t gamePort = 0;
        uint32_t requestInAt = 0, requestOutAt = 0, requestSentAt = 0;
        bool requestIn = false, requestOut = false;
        FriendStatus requestInFrom = FriendStatus::Online;
        uint32_t askUntil = 0, askAt = 0;
        std::array<uint8_t, 16> askNonce{};
        uint16_t askPort = 0;
        std::vector<uint32_t> askLocal;
    };
    Peer* find(const PlayerId& id);
    const Peer* find(const PlayerId& id) const;
    void sendStatus(Peer& p, Addr to, bool replyPlease, uint32_t now);
    void sendRequest(Peer& p, Request what, uint32_t now);
    void sendAsk(Peer& p, uint32_t now);
    void onRoom(Addr from, const uint8_t* data, size_t n, uint32_t now);
    void heardFrom(Peer& p, Addr from, uint32_t now, FriendStatus said = FriendStatus::Offline);
    void event(Event::Kind k, const Peer& p);

    PlayerId me_{};
    std::vector<Peer> peers_;
    DhtLookup dht_;
    size_t lookupNext_ = 0;
    int lookupFor_ = -1;
    uint32_t lookupAt_ = 0, seq_ = 1, answerWindowAt_ = 0, answersInWindow_ = 0;
    bool lookedOnce_ = false;
    uint16_t port_ = 0, gamePort_ = 0;
    FriendStatus self_ = FriendStatus::Online;
    std::string invite_;
    std::vector<Link::Out> out_;
    std::vector<Event> events_;
};

// The packets on their own, for the tests.
struct FriendPacket {
    uint8_t type = 0, side = 0;
    uint32_t seq = 0;
    uint8_t status = 0, flags = 0, what = 0;
    uint16_t gamePort = 0;
    std::array<uint8_t, 16> nonce{};
    std::vector<uint32_t> local;
    std::string invite;
};
std::vector<uint8_t> encodeFriendPacket(const RoomKey& key, const FriendPacket& p);
bool decodeFriendPacket(const RoomKey& key, const uint8_t* data, size_t n, FriendPacket& out);

}  // namespace luzlink
