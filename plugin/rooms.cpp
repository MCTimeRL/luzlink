// LuzLink plugin: rooms and friends (S1.11, docs/raeume.md). The Ghost's side of room.h: opening a room under a
// six-digit code or a friend's shared secret, looking for one, and the friend list in mods\Luz\LuzLink\friends.dat
// (protected for this Windows user with DPAPI). Script fiber; stepRoom under netLock_ from pollNet.
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "ghost.h"
#include "luzlink/crypto.h"
#include "luzlink/connect.h"
#include "luzlink/invite.h"

namespace luzlink {

namespace {

bool german() {  // as ghost.cpp: the card's language
    static const bool de = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    return de;
}

std::wstring friendsPath(const std::wstring& dir) { return dir + L"\\friends.dat"; }

std::string idOf(const std::string& target) {
    const size_t c = target.find(':');
    return c == std::string::npos ? std::string() : target.substr(c + 1);
}

}  // namespace

void Ghost::loadFriends() {
    friendsOn_ = GetPrivateProfileIntW(L"friends", L"remember", 1, ini_.c_str()) != 0;
    friendsOnline_ = GetPrivateProfileIntW(L"friends", L"online", 1, ini_.c_str()) != 0;  // S1.11b
    wchar_t b[64] = {};
    GetPrivateProfileStringW(L"friends", L"id", L"", b, 64, ini_.c_str());
    std::string hex;
    for (const wchar_t* p = b; *p; p++) hex += static_cast<char>(*p < 128 ? *p : '?');
    if (!playerIdOf(hex, playerId_)) {  // first time: who you are to your friends (not a secret)
        crypto::random(playerId_.data(), playerId_.size());
        const std::string t = playerIdText(playerId_);
        WritePrivateProfileStringW(L"friends", L"id", std::wstring(t.begin(), t.end()).c_str(), ini_.c_str());
    }
    friends_.clear();
    FILE* f = nullptr;
    if (_wfopen_s(&f, friendsPath(dir_).c_str(), L"rb") || !f) return;
    struct Tell {  // however this ends: FriendNet hears of the list
        Ghost* g;
        ~Tell() { g->friendsChanged(); }
    } tell{this};
    std::vector<uint8_t> sealed(16384);
    sealed.resize(std::fread(sealed.data(), 1, sealed.size(), f));
    std::fclose(f);
    crypto::Bytes plain = crypto::unprotect(sealed);
    if (!decodeFriends(plain.data(), plain.size(), friends_)) {
        friends_.clear();
        logLine("LuzLink: friends: friends.dat could not be read (another Windows user, or damaged)");
    }
    if (!plain.empty()) SecureZeroMemory(plain.data(), plain.size());
}

void Ghost::saveFriends() const {
    crypto::Bytes plain = encodeFriends(friends_);
    const crypto::Bytes sealed = crypto::protect(plain);
    if (!plain.empty()) SecureZeroMemory(plain.data(), plain.size());
    if (sealed.empty()) return;
    const std::wstring path = friendsPath(dir_), tmp = path + L".tmp";
    FILE* f = nullptr;
    if (_wfopen_s(&f, tmp.c_str(), L"wb") || !f) return;
    const bool ok = std::fwrite(sealed.data(), 1, sealed.size(), f) == sealed.size();
    std::fclose(f);
    if (ok) MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    else DeleteFileW(tmp.c_str());
}

std::vector<Ghost::FriendInfo> Ghost::friendList() const {
    std::vector<FriendNet::View> online;
    {
        std::lock_guard<std::mutex> l(friendLock_);
        if (friendNetWanted_.load(std::memory_order_acquire)) online = friendNet_.view();
    }
    std::vector<FriendInfo> out;
    for (const Friend& f : friends_) {
        FriendInfo i{playerIdText(f.id), f.name, f.model, f.lastPlayed, friendHosts(playerId_, f.id)};
        for (const auto& v : online) {
            if (v.id != f.id) continue;
            i.status = v.status;
            i.requestIn = v.requestIn;
            i.requestOut = v.requestOut;
            i.requestInHosting = v.requestInFrom == FriendStatus::Hosting;
        }
        out.push_back(std::move(i));
    }
    // Online first (requests and hosts on top), then by when you last played.
    auto rank = [](const FriendInfo& i) {
        return i.requestIn ? 0 : i.status == FriendStatus::Hosting ? 1 : i.status == FriendStatus::Offline ? 3 : 2;
    };
    std::stable_sort(out.begin(), out.end(), [&](const FriendInfo& a, const FriendInfo& b) { return rank(a) < rank(b); });
    return out;
}

void Ghost::forgetFriend(const std::string& id) {
    PlayerId p{};
    if (!playerIdOf(id, p)) return;
    const size_t before = friends_.size();
    std::erase_if(friends_, [&](const Friend& f) { return f.id == p; });
    if (friends_.size() != before) {
        saveFriends();
        friendsChanged();
        say(german() ? "Freund entfernt" : "friend removed", true, 0);
    }
}

void Ghost::setFriendsOn(bool on) {
    friendsOn_ = on;
    WritePrivateProfileStringW(L"friends", L"remember", on ? L"1" : L"0", ini_.c_str());
    friendsChanged();
}

// Who you played with goes on the list: the host makes the shared secret (or keeps the one you have), the guest
// takes it. Both have to want it ([friends] remember on both sides), else nobody sends anything.
void Ghost::sayFriendHello() {
    if (!friendsOn_) return;
    FriendEvent e;
    e.op = FriendEvent::Hello;
    e.id = playerId_;
    e.name = name_;
    link_.post(encodeEvent(e));
}

void Ghost::onFriendEvent(const FriendEvent& e) {
    if (!friendsOn_ || e.id == playerId_) return;
    const int64_t now = _time64(nullptr);
    auto known = std::find_if(friends_.begin(), friends_.end(), [&](const Friend& f) { return f.id == e.id; });
    if (e.op == FriendEvent::Hello) {
        peerFriendId_ = e.id;
        peerFriendKnown_ = true;
        Friend f = known != friends_.end() ? *known : Friend{};
        const bool isNew = known == friends_.end();
        f.id = e.id;
        f.name = !e.name.empty() ? e.name : !status_.peerName.empty() ? status_.peerName : f.name;
        f.model = peerPedModel_ ? peerPedModel_ : f.model;
        f.lastPlayed = now;
        if (guest_) {  // the secret comes from the host; until then only the name is updated (a known friend)
            if (!isNew) {
                rememberFriend(friends_, f);
                saveFriends();
                friendsChanged();
            }
            return;
        }
        if (isNew) crypto::random(f.secret.data(), f.secret.size());
        rememberFriend(friends_, f);
        saveFriends();
        friendsChanged();
        FriendEvent s;
        s.op = FriendEvent::Secret;
        s.id = playerId_;
        s.secret = f.secret;
        link_.post(encodeEvent(s));
        logLine(("LuzLink: friends: " + std::string(isNew ? "new friend " : "played again with ") + f.name).c_str());
        if (isNew)
            say(german() ? f.name + " ist jetzt in deiner Freundesliste (F4): nächstes Mal ohne Code"
                         : f.name + " is on your friend list now (F4): no code next time",
                true, 1);
        return;
    }
    if (e.op != FriendEvent::Secret || !guest_ || !peerFriendKnown_ || e.id != peerFriendId_) return;
    const bool isNew = known == friends_.end();
    Friend f = isNew ? Friend{} : *known;
    f.id = e.id;
    f.secret = e.secret;
    if (f.name.empty()) f.name = status_.peerName.empty() ? std::string("LuzLink") : status_.peerName;
    if (peerPedModel_) f.model = peerPedModel_;
    f.lastPlayed = now;
    rememberFriend(friends_, f);
    saveFriends();
    friendsChanged();
    logLine(("LuzLink: friends: " + std::string(isNew ? "new friend " : "secret renewed with ") + f.name).c_str());
    if (isNew)
        say(german() ? f.name + " ist jetzt in deiner Freundesliste (F4): nächstes Mal ohne Code"
                     : f.name + " is on your friend list now (F4): no code next time",
            true, 1);
}

bool Ghost::hostRoom(const std::string& what, bool keepKey) {
    if (what.empty()) return host(keepKey);
    return roomTarget(what == "room" ? "room:" + makeRoomCode() : what, true, keepKey);
}

// "room:482913" or "friend:<id>". HOSTING: open it (a friend's room: whoever of you two has the smaller id opens it,
// whatever button was pressed).
bool Ghost::roomTarget(const std::string& target, bool hosting, bool keepKey) {
    RoomKey key{};
    std::string code, friendName;
    if (target.rfind("room:", 0) == 0) {
        code = roomCodeIn(idOf(target));
        if (code.empty()) {
            say(german() ? "Ein Raumcode hat sechs Ziffern" : "a room code has six digits", true, 3);
            return false;
        }
        key = roomKeyOfCode(code);
    } else {
        PlayerId id{};
        auto it = friends_.end();
        if (playerIdOf(idOf(target), id))
            it = std::find_if(friends_.begin(), friends_.end(), [&](const Friend& f) { return f.id == id; });
        if (it == friends_.end()) {
            say(german() ? "Diesen Freund gibt es nicht mehr in deiner Liste" : "that friend is no longer on your list", true, 3);
            return false;
        }
        key = roomKeyOfSecret(it->secret.data(), it->secret.size());
        friendName = it->name;
        hosting = friendHosts(playerId_, it->id);
    }
    const std::string tag = target.rfind("room:", 0) == 0 ? "room:" + code : target;
    if (!hosting) {
        if (!seekRoom(key, tag)) return false;
        roomCode_ = code;
        roomFriendName_ = friendName;
        say(code.empty() ? (german() ? "Warte auf " + friendName + " …" : "waiting for " + friendName + " …")
                         : (german() ? "Suche Raum " + roomCodeText(code) + " …" : "looking for room " + roomCodeText(code) + " …"),
            true, 0);
        return true;
    }
    if (!host(keepKey)) return false;
    {
        std::lock_guard<std::recursive_mutex> lock(netLock_);
        meet_.hostRoom(key, game::nowMs());
    }
    roomCode_ = code;
    roomFriendName_ = friendName;
    rememberSession(true, tag);
    traffic_.note(game::nowMs(), code.empty() ? "room: open for a friend" : "room: open under its code");
    say(code.empty() ? (german() ? "Raum für " + friendName + " offen: drück dort auch auf deinen Namen"
                                 : "room open for " + friendName + ": they press your name too")
                     : (german() ? "Raum offen: Code " + roomCodeText(code) + " an deinen Mitspieler"
                                 : "room open: give your partner the code " + roomCodeText(code)),
        true, 1);
    return true;
}

bool Ghost::seekRoom(const RoomKey& key, const std::string& tag) {
    stop();
    guest_ = true;
    const PeerInfo myInfo = whoAmI();
    {
        std::lock_guard<std::recursive_mutex> lock(netLock_);
        if (!udp_.open(0, meet_.socketFlags(false))) {
            say("network: " + udp_.error());
            return false;
        }
        netHost_ = tag;
        start(Source::Net);
        wantSpawn_ = false;
        link_.setIdentity(nullptr);
        wrongKeySeen_ = 0;
        // Nobody to call yet: the room's answer names the host.
        link_.start(Link::Role::Guest, std::vector<Candidate>{}, myInfo, game::nowMs(), nullptr);
        meet_.seekRoom(key, udp_.port(), udp_.dualStack(), game::nowMs());
        roomSeeking_ = true;
        linkGen_ = link_.generation();
        linkWas_ = link_.state();
        traffic_.reset(game::nowMs());
        sync_.reset(game::nowMs());
        resync_.reset(game::nowMs());
        netConnected_.store(false, std::memory_order_release);
        netActive_.store(true, std::memory_order_release);
    }
    if (netWakeEvent_) SetEvent(static_cast<HANDLE>(netWakeEvent_));
    WritePrivateProfileStringW(L"net", L"host", std::wstring(tag.begin(), tag.end()).c_str(), ini_.c_str());
    rememberSession(false, tag);
    if (netLogOn_) openNetLog();
    traffic_.note(game::nowMs(), "room: looking for the host");
    return true;
}

// The host answered with its invite code: from here it is a join by code, on this socket. Under netLock_ (pollNet).
void Ghost::stepRoom(uint32_t now) {
    if (source_ == Source::Net && !knocks_.empty()) {  // S1.11b: open the way to a friend joining us
        std::erase_if(knocks_, [now](const Knock& k) { return static_cast<int32_t>(now - k.until) >= 0; });
        for (Knock& k : knocks_) {
            if (k.lastAt && now - k.lastAt < 500) continue;
            k.lastAt = now;
            udp_.send(k.to, encodeRoomKnock(k.key));
        }
    }
    if (!roomSeeking_ || source_ != Source::Net) return;
    std::string code;
    Addr from = 0;
    if (!meet_.roomFound(code, from)) return;
    joinByInvite(code, from, now);
}

// FROM: where the host's answer came from (that way works), or 0. Under netLock_.
bool Ghost::joinByInvite(const std::string& code, Addr from, uint32_t now) {
    roomSeeking_ = false;
    joinAsking_ = false;
    Invite invite;
    if (!decodeInvite(code, invite)) {
        say(german() ? "Die Antwort war unlesbar: nochmal versuchen" : "the answer was damaged: try again", true, 3);
        return false;
    }
    std::vector<Candidate> calls;
    if (from) calls.push_back({from, kindOfAddr(from), 0});
    Addr relay = 0;
    for (const Candidate& c : candidatesOf(invite.addrs)) {
        if (c.addr == from || (isAddr6(c.addr) && !udp_.dualStack())) continue;
        if (c.kind == PathKind::Relay) relay = c.addr;
        calls.push_back(c);
    }
    link_.start(Link::Role::Guest, calls, whoAmI(), now, &invite.fp);
    meet_.roomJoined(invite.fp, relay, now);
    linkGen_ = link_.generation();
    linkWas_ = link_.state();
    traffic_.note(now, from ? "room: the host answered from " + addrText(from) : "friends: the host sent its invite code");
    logLine(("LuzLink: room: the host answered (" + std::to_string(calls.size()) + " ways): connecting").c_str());
    say(german() ? "Gefunden: verbinde …" : "found: connecting …", true, 0);
    // Up over the city while the keys are agreed; down beside the host.
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (me.valid()) {
        sky_.start(game::fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE)));
        landPending_ = true;
    }
    return true;
}

// ---- S1.11b friends online ---------------------------------------------------------------------------------------

std::string Ghost::friendName(const PlayerId& id) const {
    for (const Friend& f : friends_)
        if (f.id == id) return f.name.empty() ? std::string("LuzLink") : f.name;
    return "LuzLink";
}

void Ghost::friendsChanged() {
    std::lock_guard<std::mutex> l(friendLock_);
    friendNet_.setFriends(playerId_, friends_, game::nowMs());
    friendNetWanted_.store(friendsOn_ && friendsOnline_ && !friends_.empty(), std::memory_order_release);
}

void Ghost::setFriendsOnline(bool on) {
    friendsOnline_ = on;
    WritePrivateProfileStringW(L"friends", L"online", on ? L"1" : L"0", ini_.c_str());
    friendsChanged();
}

// I/O thread (and the fiber never): the friends' socket. Cheap: at most every 50 ms.
void Ghost::tickFriendsIo() {
    const uint32_t now = game::nowMs();  // the fiber's clock too: FriendNet compares times from both
    std::lock_guard<std::mutex> l(friendLock_);
    if (!friendNetWanted_.load(std::memory_order_acquire)) {
        if (friendUdp_.isOpen()) friendUdp_.close();
        return;
    }
    if (friendIoAt_ && now - friendIoAt_ < 50) return;
    friendIoAt_ = now;
    if (!friendUdp_.isOpen()) {
        if (friendOpenTriedAt_ && now - friendOpenTriedAt_ < 10000) return;
        friendOpenTriedAt_ = now;
        if (!friendUdp_.open(0)) return;
        friendNet_.setPort(friendUdp_.port());  // the fiber logs it (tickFriends)
    }
    Addr from = 0;
    std::vector<uint8_t> pkt;
    for (int i = 0; i < 64 && friendUdp_.receive(from, pkt); i++) friendNet_.onPacket(from, pkt.data(), pkt.size(), now);
    friendNet_.tick(now);
    for (const Link::Out& o : friendNet_.outbox()) friendUdp_.send(o.to, o.data);
    friendNet_.outbox().clear();
    for (auto& e : friendNet_.takeEvents()) friendEvents_.push_back(std::move(e));
    if (friendEvents_.size() > 64) friendEvents_.erase(friendEvents_.begin(), friendEvents_.end() - 64);
}

// Fiber, every frame: what we are doing, for the friends; the DHT start nodes; their news.
void Ghost::tickFriends(uint32_t now) {
    if (!friendNetWanted_.load(std::memory_order_acquire)) return;
    std::vector<FriendNet::Event> events;
    if (!friendSelfAt_ || now - friendSelfAt_ >= 500) {
        friendSelfAt_ = now;
        FriendStatus self = FriendStatus::Online;
        uint16_t gamePort = 0;
        std::string invite;
        std::vector<Addr> dht;
        bool dhtReady = false;
        {
            std::lock_guard<std::recursive_mutex> lock(netLock_);
            if (source_ == Source::Net) {
                const bool connected = link_.state() == Link::State::Connected;
                self = connected ? FriendStatus::Playing : guest_ ? FriendStatus::Joining : FriendStatus::Hosting;
                gamePort = udp_.port();
                if (self == FriendStatus::Hosting) invite = meet_.inviteCode(now);
            }
            if (!friendDhtSet_ && (!friendDhtAskedAt_ || now - friendDhtAskedAt_ >= 30000)) {
                dhtReady = meet_.dhtNodes(dht);
                if (!dhtReady && !friendDhtAskedAt_) friendDhtAskedAt_ = now - 29000;  // the worker answers soon
                else if (!dhtReady) friendDhtAskedAt_ = now;
            }
        }
        std::lock_guard<std::mutex> l(friendLock_);
        if (friendUdp_.isOpen() && friendUdp_.port() != friendPortLogged_) {
            friendPortLogged_ = friendUdp_.port();
            logLine(("LuzLink: friends: online on UDP port " + std::to_string(friendPortLogged_)).c_str());
        }
        friendNet_.setSelf(self, gamePort, now);
        // Still looking for a friend's session (after a restart, or the first ask went unanswered): ask again once
        // they are hosting.
        if (roomSeeking_ && self == FriendStatus::Joining && joinAskFor_ != PlayerId{} &&
            (!joinAsking_ || now - joinAskAt_ >= FriendNet::kAskForMs) &&
            friendNet_.statusOf(joinAskFor_) == FriendStatus::Hosting) {
            joinAsking_ = friendNet_.askJoin(joinAskFor_, gamePort, {}, now);
            joinAskAt_ = now;
        }
        friendNet_.setInvite(std::move(invite));
        if (dhtReady) {
            friendNet_.setBootstrap(std::move(dht));
            friendDhtSet_ = true;
        }
        events.swap(friendEvents_);
    } else {
        std::lock_guard<std::mutex> l(friendLock_);
        events.swap(friendEvents_);
    }
    for (const auto& e : events) onFriendNetEvent(e);
}

void Ghost::onFriendNetEvent(const FriendNet::Event& e) {
    using Kind = FriendNet::Event::Kind;
    const std::string name = friendName(e.id);
    const bool de = german();
    switch (e.kind) {
    case Kind::CameOnline:
    case Kind::Changed:
        logLine(("LuzLink: friends: " + name + " is " + friendStatusName(e.status, false)).c_str());
        if (e.status == FriendStatus::Hosting && source_ != Source::Net)
            say(de ? name + " hostet: F4 → Beitreten" : name + " is hosting: F4 → join", true, 1);
        else if (e.kind == Kind::CameOnline && source_ != Source::Net)
            say(de ? name + " ist online" : name + " is online", true, 0);
        break;
    case Kind::WentOffline: logLine(("LuzLink: friends: " + name + " went offline").c_str()); break;
    case Kind::Requested:
        logLine(("LuzLink: friends: play request from " + name).c_str());
        say(e.status == FriendStatus::Hosting
                ? (de ? name + " lädt dich ein: F4 → Annehmen" : name + " invites you: F4 → accept")
                : (de ? name + " möchte mit dir spielen: F4 → Annehmen" : name + " wants to play: F4 → accept"),
            true, 1);
        break;
    case Kind::Accepted:
        logLine(("LuzLink: friends: " + name + " accepted").c_str());
        // Whoever was hosting stays the host; else the one who accepted hosts, and we join them.
        if (source_ == Source::Net && !guest_) {
            say(de ? name + " hat angenommen und kommt" : name + " accepted and is coming", true, 1);
        } else {
            say(de ? name + " hat angenommen: verbinde …" : name + " accepted: connecting …", true, 1);
            requestJoin("friendjoin:" + playerIdText(e.id));
        }
        break;
    case Kind::Declined:
        say(de ? name + " hat abgelehnt" : name + " declined", true, 2);
        break;
    case Kind::Cancelled: logLine(("LuzLink: friends: " + name + "'s request ended").c_str()); break;
    case Kind::JoinCode: {
        if (!joinAsking_ || e.id != joinAskFor_) break;
        std::lock_guard<std::recursive_mutex> lock(netLock_);
        if (source_ == Source::Net && guest_ && link_.state() != Link::State::Connected)
            joinByInvite(e.code, 0, game::nowMs());
        break;
    }
    case Kind::JoinAsked: {
        logLine(("LuzLink: friends: " + name + " is joining").c_str());
        RoomKey key{};
        for (const Friend& f : friends_)
            if (f.id == e.id) key = roomKeyOfSecret(f.secret.data(), f.secret.size());
        std::lock_guard<std::recursive_mutex> lock(netLock_);
        const uint32_t now = game::nowMs();
        for (const Addr a : e.gameAddrs) {
            if (knocks_.size() >= 8) break;
            if (std::any_of(knocks_.begin(), knocks_.end(), [a](const Knock& k) { return k.to == a; })) continue;
            knocks_.push_back({a, key, now + 15000, 0});
        }
        break;
    }
    }
}

// Their session, by their invite code: a game socket of our own first, then the code comes over the friends' line
// (and their router opens towards us: they knock). The friend room is looked for meanwhile, as a second way.
bool Ghost::joinFriend(const PlayerId& id) {
    auto it = std::find_if(friends_.begin(), friends_.end(), [&](const Friend& f) { return f.id == id; });
    if (it == friends_.end()) return false;
    const std::string name = it->name;
    if (!seekRoom(roomKeyOfSecret(it->secret.data(), it->secret.size()), "friendjoin:" + playerIdText(id))) return false;
    roomFriendName_ = name;
    std::vector<uint32_t> local;
    for (const CodeAddr& a : localCodeAddrs(udp_.port(), false))
        if (a.ip && local.size() < 4) local.push_back(a.ip);
    bool asked = false;
    {
        std::lock_guard<std::mutex> l(friendLock_);
        asked = friendNet_.askJoin(id, udp_.port(), local, game::nowMs());
    }
    joinAskFor_ = id;
    joinAsking_ = asked;
    joinAskAt_ = game::nowMs();
    say(german() ? "Trete " + name + " bei …" : "joining " + name + " …", true, 0);
    return true;
}

void Ghost::friendAction(const std::string& what) {
    const size_t colon = what.find(':');
    if (colon == std::string::npos) return;
    const std::string verb = what.substr(0, colon);
    PlayerId id{};
    if (!playerIdOf(what.substr(colon + 1), id)) return;
    const std::string name = friendName(id);
    const bool de = german();
    const uint32_t now = game::nowMs();
    if (verb == "join") return requestJoin("friendjoin:" + playerIdText(id));
    if (verb == "wait") return requestHost("friend:" + playerIdText(id));
    bool ok = false, inHosting = false;
    {
        std::lock_guard<std::mutex> l(friendLock_);
        if (verb == "accept" || verb == "decline") {
            for (const auto& v : friendNet_.view())
                if (v.id == id) inHosting = v.requestInFrom == FriendStatus::Hosting;
            ok = friendNet_.answer(id, verb == "accept", now);
        } else if (verb == "ask") {
            ok = friendNet_.request(id, now);
        } else if (verb == "cancel") {
            ok = friendNet_.cancel(id, now);
        }
    }
    if (verb == "ask") {
        say(ok ? (source_ == Source::Net && !guest_ ? (de ? "Einladung an " + name + " gesendet" : "invite sent to " + name)
                                                    : (de ? "Anfrage an " + name + " gesendet" : "request sent to " + name))
               : (de ? name + " ist gerade nicht online" : name + " is not online right now"),
            true, ok ? 0 : 2);
    } else if (verb == "accept" && ok) {
        // They host: we join them. Else we host, and they join us when they hear the yes.
        if (inHosting) requestJoin("friendjoin:" + playerIdText(id));
        else if (source_ != Source::Net) requestHost();
    } else if (verb == "accept" || verb == "decline") {
        if (!ok) say(de ? "Die Anfrage ist abgelaufen" : "that request has expired", true, 2);
    }
}

}  // namespace luzlink
