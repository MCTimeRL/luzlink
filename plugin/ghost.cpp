#include "ghost.h"
#include "luzlink/motion.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "luzlink/wire.h"
#include "notify.h"

namespace luzlink {

namespace {
// The card's language: German when Windows shows German (as Luz decides).
bool german() {
    static const bool de = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    return de;
}
}  // namespace

namespace {

int iniInt(const std::wstring& ini, const wchar_t* section, const wchar_t* key, int def) {
    return static_cast<int>(GetPrivateProfileIntW(section, key, def, ini.c_str()));
}

std::wstring stamp() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t b[32];
    swprintf_s(b, L"%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return b;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// The newest ghost-*.lzlg in DIR (the names sort by time).
std::wstring newestRecording(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\ghost-*.lzlg").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return {};
    std::wstring best;
    do {
        if (best.empty() || wcscmp(fd.cFileName, best.c_str()) > 0) best = fd.cFileName;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return best.empty() ? best : dir + L"\\" + best;
}

// Keeps at most KEEP newest files matching PATTERN in DIR (names sort chronologically by timestamp).
void pruneOldFiles(const std::wstring& dir, const wchar_t* pattern, size_t keep) {
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\" + pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    std::vector<std::wstring> names;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) names.push_back(fd.cFileName);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (names.size() <= keep) return;
    std::sort(names.begin(), names.end());
    for (size_t i = 0; i + keep < names.size(); i++) DeleteFileW((dir + L"\\" + names[i]).c_str());
}

}  // namespace

void Ghost::load(const std::wstring& home) {
    dir_ = home + L"\\LuzLink";
    CreateDirectoryW(dir_.c_str(), nullptr);
    ini_ = home + L"\\settings\\LuzLink.ini";
    resumeOn_ = iniInt(ini_, L"net", L"resume", 1) != 0;
    followMs_ = static_cast<uint32_t>(std::clamp(iniInt(ini_, L"ghost", L"follow", 2000), 0, 10000));
    mode_ = static_cast<game::PuppetMode>(
        std::clamp(iniInt(ini_, L"ghost", L"mode", 1), 0, static_cast<int>(game::PuppetMode::Count) - 1));
    net_ = std::clamp(iniInt(ini_, L"ghost", L"net", 2), 0, kNetProfileCount - 1);
    const int hz = std::clamp(iniInt(ini_, L"ghost", L"rate", 30), 5, 60);
    // puppet: 1 the game's own other lead (VI_GET_SECONDARY_PLAYER_PED) while it is in the world, else LuzLink's own;
    // 0 always LuzLink's own. A spawned lead is fully dressed once shown (T32; T07 saw it hidden, alpha 0).
    adopt_ = iniInt(ini_, L"ghost", L"puppet", 1) != 0;
    // wake: 1 tries to bring a parked lead into the world (schedule 0, despawn, spawn; T26). Off by default: it
    // worked after a load, but with the story keeping the lead away (T28) it gave a new shell again, and it changes
    // the lead's schedule.
    wake_ = iniInt(ini_, L"ghost", L"wake", 0) != 0;
    game::setLook(iniInt(ini_, L"ghost", L"look", 0) != 0);
    speechOn_ = iniInt(ini_, L"ghost", L"speech", 0) != 0;
    sendEveryMs_ = static_cast<uint32_t>(1000 / hz);
    selfHz_ = static_cast<float>(hz);
    uploadKb_ = static_cast<uint32_t>(std::clamp(iniInt(ini_, L"net", L"upload", 0), 0, 10000));
    pacer_.configure(selfHz_, uploadKb_ * 1000);
    link_.setStateBudget(uploadKb_ * 1000);
    // [net] role=host|join, host=<ip or name of the host> (join), port=27315, delay=120 (ms the partner is shown late)
    wchar_t b[256] = {};
    GetPrivateProfileStringW(L"net", L"host", L"", b, 256, ini_.c_str());  // the last host joined
    netHost_ = narrow(b);
    netPort_ = static_cast<uint16_t>(std::clamp(iniInt(ini_, L"net", L"port", kDefaultPort), 1024, 65535));
    netDelayMs_ = static_cast<uint32_t>(std::clamp(iniInt(ini_, L"net", L"delay", 120), 30, 1000));
    GetPrivateProfileStringW(L"net", L"name", L"", b, 256, ini_.c_str());
    name_ = narrow(b).substr(0, 32);
    line_.setProfile(kNetProfiles[net_]);
    link_.setTrafficLog(&traffic_);
    const uint32_t now = game::nowMs();
    traffic_.reset(now);
    sync_.reset(now);
    netLogOn_ = iniInt(ini_, L"diag", L"netlog", 0) != 0;
    body_.load(ini_);
    gestures_.load(ini_);
    appearance_.load(ini_);
}

void Ghost::say(const std::string& text, bool popup, int tone) {
    status_.message = text;
    status_.messageAt = game::nowMs();
    logLine(("LuzLink: " + text).c_str());
    notify(text, tone, popup);
}

PeerInfo Ghost::whoAmI() {
    PeerInfo p;
    p.session = (static_cast<uint32_t>(GetTickCount64()) * 2654435761u) ^ (GetCurrentProcessId() | 1u);
    p.build = getGameVersion();
    p.hook = getHookVersion();
    const Entity me = PLAYER::PLAYER_PED_ID();
    p.model = me.valid() ? game::modelOf(me) : 0;
    p.name = name_;
    p.version = kLinkVersion;
    return p;
}

void Ghost::start(Source s) {
    stop();
    source_ = s;
    playout_.setDelay(s == Source::Live ? followMs_ + 100 : s == Source::Net ? netDelayMs_ : 100);
    nextSend_ = 0;
    wantSpawn_ = true;
}

void Ghost::stop() {
    animTrack_.clear();
    animSender_ = {};
    lastPeerPose_ = Pose::Off;
    vitalsSender_.reset();
    peerVitals_.reset();
    appearance_.reset();
    if (source_ == Source::Net) {
        link_.stop();  // a Bye, so the other one knows at once
        for (auto& o : link_.outbox()) udp_.send(o.to, o.data);
        link_.outbox().clear();
        udp_.close();
        linkWas_ = Link::State::Off;
    }
    netSimIn_.clear();
    netSimOut_.clear();
    closeNetLog();
    if (puppet_.ped().valid() && puppet_.ped() == body_.original()) puppet_.release();  // the player takes it back
    puppet_.destroy();
    shared_.reset(!guest_, false);
    roles_.stop();
    body_.restore();  // back into the game's own lead the session began with (delayed safely if dead/cutscene)
    peds_.clear();
    vehicles_.clear();
    combat_.clear();
    line_.clear();
    playout_.reset();
    source_ = Source::Off;
    wantSpawn_ = false;
}

void Ghost::handsUp() {
    if (source_ == Source::File || sky_.active() || !gestures_.handsUp(game::nowMs()))
        say(german() ? "Geste gerade nicht möglich" : "Gesture unavailable right now", true, 2);
}

void Ghost::toggleLive() {
    if (source_ == Source::Live) {
        stop();
        say("ghost off");
    } else {
        start(Source::Live);
        say("ghost on: it follows you " + std::to_string(followMs_ / 1000.f).substr(0, 3) + " s behind");
    }
}

bool Ghost::host() {
    stop();
    guest_ = false;
    // The port, or the next free one: another program, or a socket a reload left behind, may hold it.
    bool open = false;
    for (int i = 0; i < 10 && !open; i++) open = udp_.open(static_cast<uint16_t>(netPort_ + i));
    if (!open) {
        say("network: " + udp_.error());
        return false;
    }
    start(Source::Net);
    wantSpawn_ = false;  // the puppet comes with the other player's first state
    link_.start(Link::Role::Host, 0, whoAmI(), game::nowMs());
    linkGen_ = link_.generation();
    linkWas_ = link_.state();
    traffic_.reset(game::nowMs());
    sync_.reset(game::nowMs());
    if (netLogOn_) openNetLog();
    traffic_.note(game::nowMs(), "hosting on port " + std::to_string(udp_.port()));
    say("hosting on port " + std::to_string(udp_.port()) + ": the other player joins your address", true, 0);
    rememberSession(true, "");
    return true;
}

bool Ghost::join(const std::string& target) {
    const Addr peer = resolveTarget(target, netPort_);
    if (!peer) {
        say("cannot find " + target);
        return false;
    }
    stop();
    guest_ = true;
    if (!udp_.open(0)) {
        say("network: " + udp_.error());
        return false;
    }
    netHost_ = target;
    WritePrivateProfileStringW(L"net", L"host", std::wstring(target.begin(), target.end()).c_str(), ini_.c_str());
    rememberSession(false, target);
    start(Source::Net);
    wantSpawn_ = false;
    const Entity me = PLAYER::PLAYER_PED_ID();
    link_.start(Link::Role::Guest, peer, whoAmI(), game::nowMs());
    linkGen_ = link_.generation();
    linkWas_ = link_.state();
    traffic_.reset(game::nowMs());
    sync_.reset(game::nowMs());
    if (netLogOn_) openNetLog();
    traffic_.note(game::nowMs(), "joining " + addrText(peer));
    say("joining " + addrText(peer), true, 0);
    // Up over the city while it connects; down beside the host (landBesideHost), or where you were after 15 s.
    if (me.valid()) {
        sky_.start(game::fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE)));
        landPending_ = true;
    }
    return true;
}

// Up in the sky and the host's first state is in: you are put beside the host, unseen, and the camera comes down
// there. In a car, the car goes with you (beside the host's); on foot 2 m behind the host.
void Ghost::landBesideHost() {
    if (!landPending_) return;
    if (!sky_.active()) {  // it gave up (no answer in 15 s) or never flew
        landPending_ = false;
        return;
    }
    if (!sky_.waiting() || link_.state() != Link::State::Connected || !peds_.newest()) return;
    // S2.1: wait briefly for RoleEvent::Assign so the guest transforms unseen in the sky before descending.
    const uint32_t now = game::nowMs();
    if (guest_ && body_.config().transformInSkyCam && roles_.active() && roles_.mine() == Lead::None &&
        connectedAt_ && timeDiff(now, connectedAt_) < 1200)
        return;
    landPending_ = false;
    const PedState host = *peds_.newest();
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) {
        sky_.land(host.pos);
        return;
    }
    const Vec3 fwd{-std::sin(host.heading), std::cos(host.heading), 0};
    const Vec3 right{std::cos(host.heading), std::sin(host.heading), 0};
    const bool driving = PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE);
    const Vec3 to = host.move == Move::Vehicle || driving ? host.pos + right * 4.f : host.pos - fwd * 2.f;
    const Entity mover = driving ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : me;
    ENTITY::SET_ENTITY_COORDS(mover.valid() ? mover : me, game::toGame(to), FALSE, FALSE, FALSE, FALSE, -1.f);
    ENTITY::SET_ENTITY_HEADING(mover.valid() ? mover : me, host.heading);
    // Transform unseen while the camera is still 750 m above the city (S2.1).
    if (body_.config().transformInSkyCam && roles_.active() && roles_.mine() != Lead::None) rolesTick(now);
    sky_.land(to);
    say(guest_ ? "landed beside the host" : "landed beside your partner");
}

bool Ghost::flyToPartner() {
    if (source_ != Source::Net || link_.state() != Link::State::Connected || !peds_.newest() || sky_.active())
        return false;
    const Entity me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) return false;
    sky_.start(game::fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE)));
    landPending_ = true;
    return true;
}

void Ghost::setName(const std::string& name) {
    name_ = name.substr(0, 32);
    WritePrivateProfileStringW(L"net", L"name", std::wstring(name_.begin(), name_.end()).c_str(), ini_.c_str());
    if (link_.state() == Link::State::Connected) {
        const Entity me = PLAYER::PLAYER_PED_ID();
        link_.post(encodeEvent(ProfileEvent{name_, me.valid() ? game::modelOf(me) : 0, 0x000600}));
    }
}

void Ghost::setPort(uint16_t port) {
    netPort_ = port;
    WritePrivateProfileStringW(L"net", L"port", std::to_wstring(port).c_str(), ini_.c_str());
}

bool Ghost::probe() {
    if (source_ != Source::Net || link_.state() != Link::State::Connected || probing_) return false;
    probeRun_ = (game::nowMs() * 2654435761u) | 1u;
    probeStart_ = game::nowMs();
    probeNext_ = 0;
    probing_ = true;
    probeOrder_ = true;
    probeBlobOk_ = false;
    probeResult_.clear();
    for (uint32_t i = 0; i < kProbes; i++) link_.post(encodeEvent(ProbeEvent{probeRun_, i, kProbes + 1, {}}, false));
    link_.post(encodeEvent(ProbeEvent{probeRun_, kProbes, kProbes + 1, probeBlob(probeRun_, kProbeBlob)}, false));
    say("channel test: 200 events and 64 KB sent");
    return true;
}

void Ghost::probeTick(uint32_t now) {
    if (!probing_) return;
    if (link_.state() != Link::State::Connected || now - probeStart_ > 15000) {
        probing_ = false;
        probeOk_ = false;
        probeAt_ = now;
        probeResult_ = german() ? "keine Antwort: " + std::to_string(probeNext_) + " von " + std::to_string(kProbes + 1) + " kamen zurück"
                                : "no answer: " + std::to_string(probeNext_) + " of " + std::to_string(kProbes + 1) + " came back";
        say((german() ? "Kanal-Test fehlgeschlagen: " : "channel test failed: ") + probeResult_, true, 3);
    }
}

void Ghost::takeEvent(const std::vector<uint8_t>& msg, uint32_t now) {
    switch (static_cast<Ev>(eventKind(msg))) {
    case Ev::Animation: {
        Animation a;
        if (!status_.peerPaused && readAnimation(msg, a, true)) animTrack_.push(a);
        break;
    }
    case Ev::Motion: {
        MotionEvent e;
        // A retransmission fills a hole, never rewinds the clock or changes the model cache.
        if (decodeEvent(msg, e) && !status_.peerPaused &&
            motionInTime(playout_, now, e.ped.timeMs))
            peds_.push(e.ped);
        break;
    }
    case Ev::Profile: {
        ProfileEvent p;
        if (!decodeEvent(msg, p)) return;
        const bool news = p.name != status_.peerName;
        status_.peerName = p.name;
        if (news && !p.name.empty()) say(p.name + " is " + game::leadName(p.model));
        peerMods_ = p.mods;
        peerHaveMods_ = p.haveMods;
        // What differs, once the list is there: said once per connection (the card keeps showing it).
        const Entity me = PLAYER::PLAYER_PED_ID();
        PeerInfo mine = link_.me();
        mine.model = me.valid() ? game::modelOf(me) : mine.model;
        PeerInfo theirs = link_.peerInfo();
        if (p.model) theirs.model = p.model;
        std::string warn;
        for (const Check& c : compare(mine, theirs, mods_, peerMods_, peerHaveMods_, game::leadName)) {
            if (c.fit != Fit::Warn) continue;
            if (!warn.empty()) warn += "; ";
            if (c.kind == Check::Kind::Leads) warn += german() ? "ihr spielt beide " + c.mine + ": einer sollte wechseln" : "you both play " + c.mine + ": one should switch";
            else if (c.kind == Check::Kind::Mods) warn += std::to_string(c.diff.size()) + (german() ? " Mods unterschiedlich" : " mods differ");
            else if (c.kind == Check::Kind::Hook) warn += "LuzHook " + c.mine + " / " + c.theirs;
            else if (c.kind == Check::Kind::Link) warn += "LuzLink " + c.mine + " / " + c.theirs;
        }
        if (!warn.empty()) say((german() ? "Hinweis: " : "note: ") + warn, true, 2);
        break;
    }
    case Ev::Role: {
        RoleEvent e;
        if (decodeEvent(msg, e)) roles_.onEvent(e, now);
        break;
    }
    case Ev::World: {
        WorldState s;
        if (!decodeEvent(msg, s) || !guest_) return;
        const std::string did = game::applyWorld(s);
        if (!did.empty()) logLine(("LuzLink: world (event): " + did).c_str());
        break;
    }
    case Ev::Probe: {  // the other one tests the channel: everything back, as it came
        ProbeEvent p;
        if (decodeEvent(msg, p)) link_.post(encodeEvent(p, true));
        break;
    }
    case Ev::ProbeEcho: {
        ProbeEvent p;
        if (!decodeEvent(msg, p) || !probing_ || p.run != probeRun_) return;
        if (p.index != probeNext_) probeOrder_ = false;
        probeNext_++;
        if (p.index == kProbes) probeBlobOk_ = p.blob == probeBlob(probeRun_, kProbeBlob);
        if (probeNext_ == kProbes + 1) {
            probing_ = false;
            probeAt_ = now;
            probeOk_ = probeOrder_ && probeBlobOk_;
            char b[200];
            if (german())
                snprintf(b, sizeof(b), "%u von %u zurück%s, 64 KB %s, %u ms hin und zurück", probeNext_, kProbes + 1,
                         probeOrder_ ? " in Reihenfolge" : ", FALSCHE REIHENFOLGE", probeBlobOk_ ? "unverändert" : "BESCHÄDIGT",
                         now - probeStart_);
            else
                snprintf(b, sizeof(b), "%u of %u back%s, 64 KB %s, %u ms there and back", probeNext_, kProbes + 1,
                         probeOrder_ ? " in order" : " OUT OF ORDER", probeBlobOk_ ? "intact" : "DAMAGED",
                         now - probeStart_);
            probeResult_ = b;
            traffic_.note(now, std::string("channel test: ") + (probeOk_ ? "passed" : "FAILED") + " (" +
                                   std::to_string(now - probeStart_) + " ms)");
            say((german() ? "Kanal-Test: " : "channel test: ") + probeResult_, true, probeOk_ ? 1 : 3);
        }
        break;
    }
    case Ev::Speech: {  // S2.8: what the partner's figure said, said by the puppet
        SpeechEvent e;
        if (!speechOn_ || !decodeEvent(msg, e) || !puppet_.alive() || sky_.active()) return;
        const PedState* newest = peds_.newest();
        if (newest && timeDiff(newest->timeMs, e.timeMs) > 2000) return;  // too late to say
        const bool ok = game::speak(puppet_.ped(), e.context);
        if (speechLogs_ < 40) {
            speechLogs_++;
            char b[120];
            std::snprintf(b, sizeof b, "LuzLink: speech: the partner said 0x%08X; the puppet %s", e.context,
                          ok ? "says it" : "could not (the game refused)");
            logLine(b);
        }
        break;
    }
    case Ev::Pause: {
        PauseEvent p;
        if (!decodeEvent(msg, p)) return;
        status_.peerPaused = p.paused;
        if (p.paused) animTrack_.clear();
        traffic_.note(now, p.paused ? "partner paused" : "partner resumed");
        const std::string who = status_.peerName.empty() ? std::string(german() ? "Dein Mitspieler" : "Your partner") : status_.peerName;
        say(who + (p.paused ? (german() ? " hat pausiert" : " paused") : (german() ? " spielt weiter" : " plays on")), true, 0);
        break;
    }
    case Ev::SyncCheck: {
        SyncCheckEvent sc;
        if (decodeEvent(msg, sc)) sync_.onRemoteCheck(now, sc, buildSyncState(now));
        break;
    }
    case Ev::Vitals: {
        VitalsEvent ve;
        if (!status_.peerPaused && decodeEvent(msg, ve))
            handlePeerVitalEdge(peerVitals_.onEvent(ve, now), now);
        break;
    }
    case Ev::Appearance: {
        AppearanceState ap;
        if (!status_.peerPaused && decodeAppearancePacket(msg, ap, true)) appearance_.onRemoteImmediate(ap, now);
        break;
    }
    case Ev::Notice: {
        NoticeEvent n;
        if (decodeEvent(msg, n)) say((status_.peerName.empty() ? "partner" : status_.peerName) + ": " + n.text, true);
        break;
    }
    default: break;
    }
}

void Ghost::sendUdp(Addr to, const std::vector<uint8_t>& data, uint32_t now) {
    if (simLine_ > 0) netSimOut_.sendTagged(now, to, data);
    else udp_.send(to, data);
}

void Ghost::pumpUdp(uint32_t now) {
    Addr from;
    std::vector<uint8_t> pkt;
    if (simLine_ > 0) {
        while (udp_.receive(from, pkt)) netSimIn_.sendTagged(now, from, pkt);
        uint64_t tag = 0;
        while (netSimIn_.receiveTagged(now, tag, pkt)) link_.onPacket(tag, pkt.data(), pkt.size(), now);
        while (netSimOut_.receiveTagged(now, tag, pkt)) udp_.send(tag, pkt);
    } else {
        while (udp_.receive(from, pkt)) link_.onPacket(from, pkt.data(), pkt.size(), now);
    }
}

void Ghost::flushNet(uint32_t now) {
    if (source_ != Source::Net) return;
    link_.flush(now);
    for (auto& o : link_.outbox()) sendUdp(o.to, o.data, now);
    link_.outbox().clear();
    if (simLine_ > 0) {
        uint64_t tag = 0;
        std::vector<uint8_t> pkt;
        while (netSimOut_.receiveTagged(now, tag, pkt)) udp_.send(tag, pkt);
    }
}

void Ghost::leave() {
    if (source_ != Source::Net) return;
    rememberSession(false, "");  // left on purpose: no resume after a restart
    stop();
    say("left the session", true, 0);
}

void Ghost::pauseBeat() {
    std::unique_lock<std::mutex> lock(netLock_, std::try_to_lock);
    if (!lock.owns_lock() || source_ != Source::Net) return;  // the fiber holds it (waiting inside a native): skip
    const uint32_t now = game::nowMs();
    if (!pausedSent_ && link_.state() == Link::State::Connected) {
        pausedSent_ = true;
        status_.paused = true;
        link_.post(encodeEvent(PauseEvent{true}));
    }
    pumpUdp(now);
    // States are worth nothing later (the newest comes again); events wait for the fiber.
    auto& in = link_.inbox();
    in.erase(std::remove_if(in.begin(), in.end(), [](const Link::Delivery& d) { return !d.event; }), in.end());
    if (in.size() > 4096) in.erase(in.begin(), in.begin() + static_cast<ptrdiff_t>(in.size() - 4096));
    link_.tick(now);
    link_.flush(now);
    for (auto& o : link_.outbox()) sendUdp(o.to, o.data, now);
    link_.outbox().clear();
    if (simLine_ > 0) {
        uint64_t tag = 0;
        std::vector<uint8_t> out;
        while (netSimOut_.receiveTagged(now, tag, out)) udp_.send(tag, out);
    }
}

void Ghost::rememberSession(bool hosting, const std::string& addr) {
    const std::wstring w(addr.begin(), addr.end());
    WritePrivateProfileStringW(L"session", L"mode", hosting ? L"host" : addr.empty() ? L"" : L"guest", ini_.c_str());
    WritePrivateProfileStringW(L"session", L"addr", w.c_str(), ini_.c_str());
    WritePrivateProfileStringW(L"session", L"at", hosting || !addr.empty() ? std::to_wstring(_time64(nullptr)).c_str() : L"0", ini_.c_str());
}

bool Ghost::resume() {
    if (!resumeOn_ || source_ == Source::Net) return false;
    wchar_t mode[16] = {}, addr[128] = {}, at[32] = {};
    GetPrivateProfileStringW(L"session", L"mode", L"", mode, 16, ini_.c_str());
    GetPrivateProfileStringW(L"session", L"addr", L"", addr, 128, ini_.c_str());
    GetPrivateProfileStringW(L"session", L"at", L"0", at, 32, ini_.c_str());
    const long long age = _time64(nullptr) - _wtoi64(at);
    if (!mode[0] || age < 0 || age > 15 * 60) return false;
    const std::wstring wa(addr);
    say(german() ? "Die letzte Sitzung geht weiter" : "back into the last session", true, 0);
    if (std::wstring(mode) == L"host") return host();
    return join(std::string(wa.begin(), wa.end()));
}

// S2.8: a new line of your figure goes to the partner as its context (the puppet says it in its own voice).
void Ghost::sendSpeech(uint32_t now) {
    if (!speechOn_ || source_ != Source::Net || link_.state() != Link::State::Connected) return;
    if (speechChecked_ && now - speechChecked_ < 100) return;
    speechChecked_ = now;
    const uint32_t said = game::lastSpeech(PLAYER::PLAYER_PED_ID());
    if (!mySpeech_) {  // the first look: what was said before the session is not sent
        mySpeech_ = said ? said : 1;
        return;
    }
    if (!said || said == mySpeech_) return;
    mySpeech_ = said;
    link_.post(encodeEvent(SpeechEvent{said, now}));  // the same clock as your states
    if (speechLogs_ < 40) {
        speechLogs_++;
        char b[80];
        std::snprintf(b, sizeof b, "LuzLink: speech: you said 0x%08X: sent", said);
        logLine(b);
    }
}

void Ghost::setUpload(uint32_t kbps) {
    uploadKb_ = kbps;
    pacer_.configure(selfHz_, kbps * 1000);
    link_.setStateBudget(kbps * 1000);
    WritePrivateProfileStringW(L"net", L"upload", std::to_wstring(kbps).c_str(), ini_.c_str());
}

void Ghost::setResume(bool on) {
    resumeOn_ = on;
    WritePrivateProfileStringW(L"net", L"resume", on ? L"1" : L"0", ini_.c_str());
}

void Ghost::openNetLog() {
    if (netLogFp_) return;
    pruneOldFiles(dir_, L"netlog-*.csv", 9);
    const std::wstring name = L"netlog-" + stamp() + L".csv";
    const std::wstring path = dir_ + L"\\" + name;
    if (_wfopen_s(&netLogFp_, path.c_str(), L"wb") != 0 || !netLogFp_) {
        netLogFp_ = nullptr;
        netLogName_.clear();
        return;
    }
    netLogName_ = narrow(name);
    const std::string hdr = TrafficLog::csvHeader() + "\n";
    std::fwrite(hdr.data(), 1, hdr.size(), netLogFp_);
    std::fflush(netLogFp_);
    netLogFlushAt_ = game::nowMs();
    logLine(("LuzLink: diag: netlog started (" + netLogName_ + ")").c_str());
}

void Ghost::closeNetLog() {
    if (!netLogFp_) return;
    std::fflush(netLogFp_);
    std::fclose(netLogFp_);
    netLogFp_ = nullptr;
    netLogName_.clear();
}

void Ghost::setNetLog(bool on) {
    netLogOn_ = on;
    WritePrivateProfileStringW(L"diag", L"netlog", on ? L"1" : L"0", ini_.c_str());
    if (on) {
        openNetLog();
        if (!netLogName_.empty())
            say((german() ? "Netz-Log gestartet: " : "net log started: ") + netLogName_, true, 0);
    } else {
        closeNetLog();
        say(german() ? "Netz-Log gestoppt" : "net log stopped", true, 0);
    }
}

void Ghost::setSimLine(int profile) {
    simLine_ = std::clamp(profile, 0, kNetProfileCount - 1);
    netSimIn_.clear();
    netSimOut_.clear();
    if (simLine_ > 0) {
        netSimIn_.setProfile(kNetProfiles[simLine_]);
        netSimOut_.setProfile(kNetProfiles[simLine_]);
        traffic_.note(game::nowMs(), std::string("sim line: ") + kNetProfiles[simLine_].name);
        say((german() ? "Simulierte Leitung: " : "simulated line: ") + std::string(kNetProfiles[simLine_].name), true, 2);
    } else {
        traffic_.note(game::nowMs(), "sim line: off");
        say(german() ? "Simulierte Leitung: aus" : "simulated line: off", true, 0);
    }
}

std::string Ghost::saveDiagSnapshot() {
    pruneOldFiles(dir_, L"diag-*.txt", 9);
    const std::wstring name = L"diag-" + stamp() + L".txt";
    const std::wstring path = dir_ + L"\\" + name;
    const std::string shortName = narrow(name);

    std::string header;
    header += "LuzLink " + versionText(kLinkVersion) + " (protocol " + std::to_string(kProtocol) + ")\n";
    header += "Role: " + std::string(source_ == Source::Net ? (guest_ ? "guest" : "host") : "no session") +
              "  |  State: " + link_.why() + "\n";
    if (!status_.peerAddr.empty()) {
        header += "Partner: " + (status_.peerName.empty() ? std::string("?") : status_.peerName) + " @ " +
                  status_.peerAddr + "  |  Link " + versionText(status_.peerInfo.version) + "  |  Build " +
                  std::to_string(status_.peerInfo.build) + "\n";
    }
    if (status_.peerVitalsValid) {
        char vb[160];
        std::snprintf(vb, sizeof(vb),
                      "Partner vitals: HP %u/%u (%u%%)  |  Armour %u/%u (%u%%)  |  Stamina %.1f/%.1f (%u%%)%s\n",
                      status_.peerVitals.health, status_.peerVitals.healthMax, status_.peerVitals.healthPct(),
                      status_.peerVitals.armour, status_.peerVitals.armourMax, status_.peerVitals.armourPct(),
                      staminaToFloat(status_.peerVitals.stamina), staminaToFloat(status_.peerVitals.staminaMax),
                      status_.peerVitals.staminaPct(), status_.peerVitals.dead() ? "  [DEAD]" : "");
        header += vb;
    }
    if (status_.myPose != Pose::Off || status_.peerPose != Pose::Off) {
        header += std::string("Active poses: local=") + poseName(status_.myPose, false) +
                  "  |  partner=" + poseName(status_.peerPose, false) + "\n";
    }
    {
        const auto ap = appearance_.info();
        header += "Appearance: " + std::string(ap.enabled ? "on" : "off") +
                  " | bridge=" + (ap.usingSdkBridge ? "LuzHook-SDK" : "direct-fallback") +
                  " | sent=" + std::to_string(ap.sentCount) + " recv=" + std::to_string(ap.recvCount) +
                  " applied=" + std::to_string(ap.outfitsApplied) + "/" + std::to_string(ap.outfitsFailed) +
                  " (" + (ap.lastMethod.empty() ? "-" : ap.lastMethod) + ")\n";
        if (ap.haveLocal) header += "  Local look:   " + formatAppearanceShort(ap.local, false) + "\n";
        if (ap.havePeer) header += "  Partner look: " + formatAppearanceShort(ap.peer, false) + "\n";
    }
    header += "Upload cap: " + (uploadKb_ ? std::to_string(uploadKb_) + " kB/s" : std::string("off")) +
              "  |  Pacer: " + std::to_string(static_cast<int>(pacer_.scale() * 100)) + "%  |  SimLine: " +
              (simLine_ > 0 ? kNetProfiles[simLine_].name : "off") + "\n";
    if (!status_.checks.empty()) {
        header += "Compatibility: ";
        for (size_t i = 0; i < status_.checks.size(); i++) {
            const Check& c = status_.checks[i];
            if (i) header += " | ";
            header += c.mine + "/" + c.theirs;
        }
        header += "\n";
    }

    const std::string text = traffic_.report(header, status_.sync);
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) {
        say(german() ? "Diagnose konnte nicht gespeichert werden" : "could not write diagnostic snapshot", true, 3);
        return {};
    }
    const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    std::fclose(f);
    if (!ok) {
        say(german() ? "Diagnose konnte nicht gespeichert werden" : "could not write diagnostic snapshot", true, 3);
        return {};
    }
    traffic_.note(game::nowMs(), "snapshot saved: " + shortName);
    say((german() ? "Diagnose gespeichert: " : "diagnostics saved: ") + shortName, true, 1);
    return shortName;
}

LocalSyncState Ghost::buildSyncState(uint32_t now) {
    LocalSyncState st;
    const auto census = shared_.census();
    st.entityCount = census.count;
    st.entityHash = census.hash;
    if (roles_.active()) {
        st.hostLead = guest_ ? roles_.theirs() : roles_.mine();
        st.guestLead = guest_ ? roles_.mine() : roles_.theirs();
        st.swaps = roles_.swaps();
    }
    if (!worldCacheAt_ || timeDiff(now, worldCacheAt_) >= 1000) {
        worldCacheAt_ = now ? now : 1;
        const WorldState ws = game::readWorld(now);
        worldCacheMin_ = static_cast<uint16_t>(ws.hours * 60 + ws.minutes);
        worldCacheWeather_ = ws.weatherNext;
    }
    st.worldMin = worldCacheMin_;
    st.weather = worldCacheWeather_;
    if (puppet_.alive() && lastPeerSampleMs_) {
        st.peerSampleTimeMs = lastPeerSampleMs_;
        st.peerSeenPos = lastPuppetRenderedPos_;
    }
    return st;
}

void Ghost::goodbye() {
    std::unique_lock<std::mutex> lock(netLock_, std::try_to_lock);
    closeNetLog();
    if (source_ != Source::Net) return;
    link_.stop();
    for (auto& o : link_.outbox()) udp_.send(o.to, o.data);
    link_.outbox().clear();
    udp_.close();
}

// S1.5 + S2.1: what the roles decided, into the game via BodyController (safe context gating, vehicle seat & full
// weapon/ammo preservation, delayed restore, emergency unpark and post-reload PERSCHAR recovery).
void Ghost::rolesTick(uint32_t now) {
    roles_.tick(now);
    std::vector<Roles::Action> acts;
    acts.swap(roles_.actions());
    for (const auto& a : acts) {
        switch (a.kind) {
        case Roles::Action::Kind::Send: link_.post(encodeEvent(a.event)); break;
        case Roles::Action::Kind::Become: body_.setTarget(a.lead, true, true); break;
        case Roles::Action::Kind::Say: {
            const std::string other = leadText(roles_.theirs(), true);
            std::string t = a.text;
            if (german()) {
                if (a.text == "swap: asked, waiting for the other") t = "Tausch gefragt: " + other + " muss auch tauschen wollen";
                else if (a.text == "swap: the other asks") t = other + " will die Figur tauschen: geh zu ihr/ihm und halte T";
                else if (a.text == "swap: no answer") t = "Tausch abgelaufen: keine Antwort";
                else if (a.text == "swapped") t = std::string("Getauscht: Du bist jetzt ") + leadText(roles_.mine(), true);
                else if (a.text == "swap: both agree") t = "Beide wollen tauschen";
            }
            say(t, true, a.text == "swapped" ? 1 : 0);
            break;
        }
        }
    }
    // Lost and not back within a minute: the player gets the game's own lead back.
    if (droppedAt_ && !roles_.active() && now - droppedAt_ > 60000) {
        droppedAt_ = 0;
        body_.requestRestore();
    }
    if (roles_.active()) droppedAt_ = 0;

    struct BodyBridge {
        Ghost* self;
        Vec3 puppetPos;
        float puppetHeading = 0;
    } br{this, {}, 0.f};

    game::Body::Hooks hooks;
    hooks.skyCamActive = sky_.active();
    hooks.skyCamReady = sky_.waiting();
    hooks.puppetMatchesTarget = puppet_.alive() && roles_.active() && roles_.mine() != Lead::None &&
                                game::modelOf(puppet_.ped()) == modelOfLead(roles_.mine());
    hooks.ctx = &br;
    hooks.releasePuppet = [](void* ctx) -> Entity {
        auto* b = static_cast<BodyBridge*>(ctx);
        b->puppetPos = b->self->puppet_.position();
        b->puppetHeading = ENTITY::GET_ENTITY_HEADING(b->self->puppet_.ped());
        b->self->animTrack_.clear();
        return b->self->puppet_.release();
    };
    hooks.takePuppet = [](void* ctx, Entity ped, bool keep) {
        auto* b = static_cast<BodyBridge*>(ctx);
        b->self->puppet_.take(ped, b->puppetPos, b->puppetHeading, keep);
    };
    hooks.say = [](void* ctx, const std::string& text, bool popup, int tone) {
        static_cast<BodyBridge*>(ctx)->self->say(text, popup, tone);
    };

    const uint32_t switchesBefore = body_.info().switches;
    body_.tick(now, hooks);
    if (body_.info().switches != switchesBefore && roles_.active()) {
        wantSpawn_ = wantSpawn_ || !puppet_.alive();
        appearance_.onSessionOrBodyChange();
    }
}

void Ghost::restoreBody() {
    if (source_ == Source::Net) return;
    body_.restore();
}

void Ghost::swapKey(bool held) {
    const uint32_t now = game::nowMs();
    const bool beside = status_.swapNear;
    if (!held || !beside || !roles_.active()) {
        holdSince_ = 0;
        holdDone_ = false;
        status_.swapHold = 0;
        return;
    }
    if (!holdSince_) holdSince_ = now;
    status_.swapHold = std::min(1.f, (now - holdSince_) / 700.f);
    if (status_.swapHold >= 1 && !holdDone_) {
        holdDone_ = true;
        if (roles_.asked()) roles_.cancel(now);
        else roles_.ask(now);
    }
}

void Ghost::swapToggle() {
    const uint32_t now = game::nowMs();
    if (!roles_.active()) return;
    if (roles_.asked()) roles_.cancel(now);
    else roles_.ask(now);
}

void Ghost::reset() {
    animTrack_.clear();
    animSender_ = {};
    lastPeerPose_ = Pose::Off;
    vitalsSender_.reset();
    peerVitals_.reset();
    appearance_.reset();
    worldSaid_ = false;
    lastWeather_ = 0;
    probing_ = false;
    nextWorld_ = 0;
    lastPeerSampleMs_ = 0;
    lastPuppetRenderedPos_ = {};
    puppet_.destroy();
    shared_.reset(!guest_, true);
    combat_.clear();
    peds_.clear();
    vehicles_.clear();
    playout_.reset();
}

// The socket, every frame: what arrived through the link, Hellos and keep-alives out, connects and losses.
void Ghost::pollNet(uint32_t now) {
    if (source_ != Source::Net) return;
    pumpUdp(now);
    link_.tick(now);
    if (link_.generation() != linkGen_) {  // someone (new) is there
        linkGen_ = link_.generation();
        reset();
        pacer_.reset();
        sync_.reset(now);
        traffic_.note(now, "connected: " + link_.why());
        sentMove_ = Move::Still;
        sentPedModel_ = sentVehModel_ = peerPedModel_ = peerVehModel_ = 0;
        sentVehId_ = peerVehId_ = 0;
        wantSpawn_ = true;
        status_.peerName = link_.peerInfo().name;
        peerMods_.clear();
        peerHaveMods_ = false;
        say(link_.why() + ", safety code " + link_.safetyCode(), true, 1);
        const Entity me = PLAYER::PLAYER_PED_ID();
        link_.post(encodeEvent(ProfileEvent{name_, me.valid() ? game::modelOf(me) : 0, kLinkVersion, true, mods_}));
        // S1.5: the host keeps its lead and tells the guest the other; the guest waits for that.
        connectedAt_ = now ? now : 1;
        roles_.start(!guest_, leadOfModel(me.valid() ? game::modelOf(me) : 0), now);
    } else if (linkWas_ == Link::State::Connected && link_.state() != Link::State::Connected) {
        reset();
        wantSpawn_ = false;
        roles_.stop();
        connectedAt_ = 0;
        body_.setTarget(Lead::None, false, false);
        status_.peerPaused = false;
        droppedAt_ = now ? now : 1;  // the body stays a minute: a reconnect goes on from here (S1.7)
        sync_.reset(now);
        traffic_.note(now, "lost: " + link_.why());
        say(link_.why() + (guest_ ? ": calling again" : ": waiting for them"), true, 2);
    } else if (link_.state() == Link::State::Refused && linkWas_ != Link::State::Refused) {
        traffic_.note(now, "refused: " + link_.why());
        say(link_.why(), true, 3);
    }
    for (auto& d : link_.inbox()) {
        if (link_.state() != Link::State::Connected) break;
        if (d.event ? eventKind(d.data) == static_cast<uint8_t>(Ev::Entity)
                    : peekType(d.data.data(), d.data.size()) == static_cast<uint8_t>(Msg::Entity)) {
            shared_.receive(link_, d, now);
            continue;
        }
        if (d.event) takeEvent(d.data, now);
        else take(d.data, now);
    }
    link_.inbox().clear();
    linkWas_ = link_.state();
}

void Ghost::togglePlayback() {
    if (source_ == Source::File) {
        stop();
        say("playback off");
        return;
    }
    const std::wstring path = newestRecording(dir_);
    if (path.empty() || !loadRecording(path, file_) || file_.messages.empty()) {
        say(path.empty() ? "no recording yet (Shift+F9 records one)" : "could not read " + narrow(path));
        return;
    }
    start(Source::File);
    fileNext_ = 0;
    fileStartLocal_ = file_.messages.front().localMs;
    fileStartNow_ = game::nowMs();
    say("playing " + narrow(path.substr(path.find_last_of(L'\\') + 1)) + " (" +
        std::to_string(file_.durationMs() / 1000) + " s)");
}

void Ghost::toggleRecording() {
    if (!recording_) {
        rec_ = Recording{};
        recStart_ = game::nowMs();
        recording_ = true;
        animSender_.forceRefresh();  // A07: capture active pose on the first recorded frame
        appearance_.onSessionOrBodyChange();
        say("recording");
        return;
    }
    recording_ = false;
    if (rec_.messages.size() < 2) {
        say("recording too short, not saved");
        return;
    }
    const std::wstring path = dir_ + L"\\ghost-" + stamp() + L".lzlg";
    say(saveRecording(path, rec_) ? "saved " + narrow(path.substr(path.find_last_of(L'\\') + 1)) + " (" +
                                        std::to_string(rec_.durationMs() / 1000) + " s)"
                                  : "could not write " + narrow(path));
}

void Ghost::cycleMode() {
    mode_ = static_cast<game::PuppetMode>((static_cast<int>(mode_) + 1) % static_cast<int>(game::PuppetMode::Count));
    say(std::string("puppet mode: ") + game::modeName(mode_));
}

void Ghost::cycleNet() {
    net_ = (net_ + 1) % kNetProfileCount;
    line_.setProfile(kNetProfiles[net_]);
    say(std::string("line: ") + kNetProfiles[net_].name);
}

// Your state, every sendEveryMs_: onto the pretend line (live ghost) and into the recording.
void Ghost::sendLocal(uint32_t now) {
    if (source_ != Source::Live && source_ != Source::Net && !recording_) return;
    if (source_ == Source::Net) {
        if (!pacer_.due(Channel::Self, now)) return;  // S1.8: its rate, slowed when the line is full
    } else {
        if (nextSend_ && timeDiff(now, nextSend_) < 0) return;
        nextSend_ = now + sendEveryMs_;
    }
    PedState ped;
    VehicleState veh;
    bool hasVeh = false;
    if (!reader_.read(now, ped, veh, hasVeh)) return;
    Animation a = gestures_.read(ped);
    if (source_ == Source::Net && gestures_.localObject.valid())
        a.targetId = shared_.idOf(gestures_.localObject);
    const Update update = animSender_.sample(a, now);
    if (update != Update::Quiet) {
        const auto packet = animationPacket(a, false);
        if (source_ == Source::Live) line_.send(now, packet);
        if (source_ == Source::Net && link_.state() == Link::State::Connected) {
            if (update == Update::Edge) link_.post(animationPacket(a, true));
            else link_.send(packet, priorityOf(Channel::Self), 5);
        }
        if (recording_) {
            Animation recorded = a;
            recorded.targetId = 0;  // network IDs expire with their session
            rec_.messages.push_back({now, animationPacket(recorded, false)});
        }
        if (update == Update::Edge) {
            char note[200];
            std::snprintf(note, sizeof(note), "LuzLink: pose %u #%u key %08X clip %08X target %016llX at %.2f %.2f %.2f",
                unsigned(a.pose), a.serial, a.key, a.clip, (unsigned long long)a.model, a.point.x, a.point.y, a.point.z);
            logLine(note);
        }
    }
    Writer w;
    encode(ped, w);
    std::vector<uint8_t> pedMsg = w.bytes();
    CombatState combat;
    std::vector<uint8_t> combatMsg;
    if (reader_.readCombat(now, combat)) {
        w.clear();
        encode(combat, w);
        combatMsg = w.bytes();
    }
    std::vector<uint8_t> vehMsg;
    if (hasVeh) {
        w.clear();
        encode(veh, w);
        vehMsg = w.bytes();
    }
    if (source_ == Source::Live) {
        if (!vehMsg.empty()) line_.send(now, vehMsg);
        line_.send(now, pedMsg);
        if (!combatMsg.empty()) line_.send(now, combatMsg);
    } else if (source_ == Source::Net) {
        sync_.recordSelf(ped.timeMs, ped.pos);
        // S1.8: the model only when it changed or once a second (8 bytes of 38).
        const NetId sharedId = hasVeh ? shared_.idOf(game::playerCar()) : 0;
        if (sharedId && ped.move == Move::Vehicle) {
            ped.sharedVehicle = true;
            ped.vehicle = sharedId;  // recording above keeps its local VehicleState
            link_.cancelState(2);
        } else if (hasVeh) {
            veh.hasModel = veh.model != sentVehModel_ || veh.id != sentVehId_ || now - sentVehModelAt_ >= 1000;
            if (veh.hasModel) sentVehModel_ = veh.model, sentVehId_ = veh.id, sentVehModelAt_ = now;
            w.clear();
            encode(veh, w);
            link_.send(w.bytes(), priorityOf(Channel::Vehicle), 2);
        }
        if (link_.state() == Link::State::Connected &&
            (!motionEdge(sentMove_, ped.move) || hasVeh || link_.post(encodeEvent(MotionEvent{ped}))))
            sentMove_ = ped.move;
        ped.hasModel = ped.model != sentPedModel_ || now - sentPedModelAt_ >= 1000;
        if (ped.hasModel) sentPedModel_ = ped.model, sentPedModelAt_ = now;
        w.clear();
        encode(ped, w);
        link_.send(w.bytes(), priorityOf(Channel::Self), 1);
        if (!combatMsg.empty()) link_.send(combatMsg, priorityOf(Channel::Combat), 3);
    }
    if (recording_) {
        if (!vehMsg.empty()) rec_.messages.push_back({now, vehMsg});
        rec_.messages.push_back({now, pedMsg});
        if (!combatMsg.empty()) rec_.messages.push_back({now, combatMsg});
    }
    // S2.7: health, body-part armour and stamina (1 Hz heartbeat + immediate on change + reliable critical transitions).
    VitalsState localVitals;
    if (reader_.readVitals(now, localVitals)) {
        myVitals_ = localVitals;
        myVitalsValid_ = true;
        const auto vd = vitalsSender_.sample(localVitals, now);
        if (vd.sendState) {
            Writer vw;
            encode(vd.state, vw);
            if (source_ == Source::Live) line_.send(now, vw.bytes());
            if (source_ == Source::Net && link_.state() == Link::State::Connected)
                link_.send(vw.bytes(), priorityOf(Channel::Combat), 6);
            if (recording_) rec_.messages.push_back({now, vw.bytes()});
        }
        if (vd.sendEvent && source_ == Source::Net && link_.state() == Link::State::Connected) {
            link_.post(encodeEvent(VitalsEvent{vd.transition, vd.state}));
            if (vd.transition == VitalTransition::Died) traffic_.note(now, "local player died");
            else if (vd.transition == VitalTransition::Respawned) traffic_.note(now, "local player respawned");
            else if (vd.transition == VitalTransition::ArmourBroken) traffic_.note(now, "local armour broken");
        }
    }
    // S2.6: outfit hash, equipped kits and surface (dirt/wetness/sweat/cleanliness).
    AppearanceState localAppear;
    if (appearance_.pollLocal(PLAYER::PLAYER_PED_ID(), now, localAppear) != AppearanceTrigger::None) {
        const auto msgPacket = encodeAppearancePacket(localAppear, false);
        if (source_ == Source::Live) line_.send(now, msgPacket);
        if (source_ == Source::Net && link_.state() == Link::State::Connected)
            link_.post(encodeAppearancePacket(localAppear, true));
        if (recording_) rec_.messages.push_back({now, msgPacket});
    }
}

// The recording's messages, each when its time comes; from the start again 2 s after the end.
void Ghost::feedFile(uint32_t now) {
    if (source_ != Source::File) return;
    const uint32_t elapsed = now - fileStartNow_;
    while (fileNext_ < file_.messages.size() && file_.messages[fileNext_].localMs - fileStartLocal_ <= elapsed)
        line_.send(now, file_.messages[fileNext_++].message);
    if (fileNext_ >= file_.messages.size() && elapsed > file_.durationMs() + 2000) {
        fileNext_ = 0;
        fileStartNow_ = now;
        peds_.clear();
        vehicles_.clear();
        combat_.clear();
        animTrack_.clear();
        lastPeerPose_ = Pose::Off;
        peerVitals_.reset();
        appearance_.reset();
        playout_.reset();  // the sender's clock starts over
    }
}

void Ghost::receive(uint32_t now) {
    std::vector<uint8_t> pkt;
    while (line_.receive(now, pkt)) take(pkt, now);
}

// Host: time and weather once a second; the guest takes them (applyWorld).
void Ghost::sendWorld(uint32_t now) {
    if (source_ != Source::Net || guest_ || link_.state() != Link::State::Connected) return;
    if (nextWorld_ && timeDiff(now, nextWorld_) < 0) return;
    nextWorld_ = now + 1000;
    const WorldState ws = game::readWorld(now);
    if (!worldSaid_) {
        worldSaid_ = true;
        char b[160];
        snprintf(b, sizeof(b), "LuzLink: world: hosting %02u:%02u, weather 0x%08X>0x%08X at %.2f", ws.hours, ws.minutes,
                 ws.weatherPrev, ws.weatherNext, ws.weatherBlend);
        logLine(b);
    }
    Writer w;
    encode(ws, w);
    link_.send(w.bytes(), priorityOf(Channel::World), 4);
    // A weather change also goes as an event: it arrives for sure, not just likely.
    if (ws.weatherNext != lastWeather_) {
        lastWeather_ = ws.weatherNext;
        link_.post(encodeEvent(ws));
    }
}

void Ghost::take(const std::vector<uint8_t>& pkt, uint32_t now) {
    const uint8_t type = peekType(pkt.data(), pkt.size());
    if (type == static_cast<uint8_t>(Msg::Animation)) {
        Animation a;
        if ((source_ != Source::Net || !status_.peerPaused) && readAnimation(pkt, a, false)) animTrack_.push(a);
        return;
    }
    if (type == static_cast<uint8_t>(Msg::Appearance)) {
        AppearanceState ap;
        if ((source_ != Source::Net || !status_.peerPaused) && decodeAppearancePacket(pkt, ap, false))
            appearance_.onRemoteTimed(ap);
        return;
    }
    if (!type) return;
    Reader r(pkt.data() + 1, pkt.size() - 1);
    if (type == static_cast<uint8_t>(Msg::Ped)) {
        PedState s;
        if (!decode(r, s)) return;
        if (s.hasModel) peerPedModel_ = s.model;  // S1.8: without one, the last known
        else s.model = peerPedModel_;
        playout_.onReceive(s.timeMs, now);
        peds_.push(s);
    } else if (type == static_cast<uint8_t>(Msg::Vehicle)) {
        VehicleState s;
        if (!decode(r, s)) return;
        if (s.hasModel) peerVehModel_ = s.model, peerVehId_ = s.id;
        else if (s.id == peerVehId_) s.model = peerVehModel_;
        else return;  // a car whose model has not come yet: it comes within a second
        if (vehicles_.newest() && vehicles_.newest()->id != s.id) vehicles_.clear();  // another car
        vehicles_.push(s);
    } else if (type == static_cast<uint8_t>(Msg::World)) {
        WorldState s;
        if (!decode(r, s) || source_ != Source::Net || !guest_) return;  // only a guest takes the host's world
        const std::string did = game::applyWorld(s);
        if (!did.empty()) {
            if (!worldSaid_) say("the host's world: " + did);
            else logLine(("LuzLink: world: " + did).c_str());
            worldSaid_ = true;
        }
    } else if (type == static_cast<uint8_t>(Msg::Combat)) {
        CombatState s;
        if (!decode(r, s)) return;
        if (combat_.size() < 128) combat_.push_back(s);
    } else if (type == static_cast<uint8_t>(Msg::Vitals)) {
        VitalsState vs;
        if (!decode(r, vs)) return;
        handlePeerVitalEdge(peerVitals_.onState(vs, now), now);
    }
}

void Ghost::handlePeerVitalEdge(VitalEdge edge, uint32_t now) {
    if (source_ != Source::Net || edge == VitalEdge::None) return;
    const std::string who = status_.peerName.empty()
                                ? std::string(german() ? "Dein Mitspieler" : "Your partner")
                                : status_.peerName;
    if (edge == VitalEdge::Died) {
        traffic_.note(now, "partner died");
        say(who + (german() ? " ist am Boden" : " is down"), true, 3);
    } else if (edge == VitalEdge::Respawned) {
        traffic_.note(now, "partner respawned");
        say(who + (german() ? " ist wieder auf den Beinen" : " is back up"), true, 1);
    } else if (edge == VitalEdge::ArmourBroken) {
        traffic_.note(now, "partner armour broken");
    }
}

void Ghost::draw(uint32_t now) {
    status_.sample = Sample::Empty;
    if (source_ == Source::Off || !playout_.ready()) return;
    const uint32_t t = playout_.renderTime(now);
    PedState ped;
    status_.sample = peds_.sample(t, ped);
    if (status_.sample == Sample::Empty) return;
    limitMotion(ped, status_.sample);

    // S1.5: the partner took the other lead (a swap): its puppet is that lead now.
    if (source_ == Source::Net && roles_.active() && puppet_.alive() && roles_.theirs() != Lead::None &&
        game::modelOf(puppet_.ped()) != modelOfLead(roles_.theirs())) {
        logLine((std::string("LuzLink: role: the partner is ") + leadText(roles_.theirs(), false) + " now: its puppet anew").c_str());
        animTrack_.clear();
        puppet_.destroy();
        wantSpawn_ = true;
    }
    if (!wantSpawn_ && !puppet_.alive() && now - lostAt_ > 2000) {  // gone (the game took it, a car swap): again
        lostAt_ = now;
        wantSpawn_ = true;
        say("the puppet was gone: spawning it again");
    }
    if (wantSpawn_) {  // the first state is in: the puppet appears where it is
        wantSpawn_ = false;
        const Entity me = PLAYER::PLAYER_PED_ID();
        uint64_t model = me.valid() ? game::otherLead(game::modelOf(me)) : game::kLeadB;
        // A real partner plays whom they play: both may be Lucia, each in their own story.
        if (source_ == Source::Net && (ped.model == game::kLeadA || ped.model == game::kLeadB)) model = ped.model;
        if (source_ == Source::Net && roles_.active() && roles_.theirs() != Lead::None) model = modelOfLead(roles_.theirs());
        const Entity second = adopt_ ? PLAYER::VI_GET_SECONDARY_PLAYER_PED() : Entity{};
        // Parked (the story has the lead elsewhere): an unseen shell that nothing shows (T18). The game's own way
        // into the world (T26, its load script): schedule 0, then spawn. The shell is despawned in the same frame,
        // or the spawn finds it and does nothing. Waited for up to 4 s, then taken as it is.
        // While it respawns there is no lead for a few frames: that counts as still waking.
        const bool unseen = !second.valid() || !ENTITY::DOES_ENTITY_EXIST(second) ||
                            (game::modelOf(second) == model && !ENTITY::IS_ENTITY_VISIBLE(second));
        if (wake_ && adopt_ && source_ != Source::Net && (unseen && (wakeAt_ || second.valid()))) {
            if (!wakeAt_) {
                wakeAt_ = now;
                game::wakeLead(second, model);
                say(std::string(game::leadName(model)) + " was parked: bringing him into the world (schedule 0)");
                wantSpawn_ = true;
                return;
            }
            if (now - wakeAt_ < 4000) {
                wantSpawn_ = true;
                return;
            }
            say("still unseen after 4 s: taken as it is");
        }
        wakeAt_ = 0;
        // The game's own lead only while it is in the world (and not owned/parked by Body, S2.1): parked, it is a
        // hidden shell nothing shows (T18-T31), and a spawned one is the whole character once shown (T32).
        const bool inWorld = second.valid() && ENTITY::DOES_ENTITY_EXIST(second) && !body_.owns(second) &&
                             game::modelOf(second) == model && ENTITY::IS_ENTITY_VISIBLE(second);
        if (inWorld && puppet_.adopt(second, ped.pos, ped.heading)) {
            say(std::string("puppet: the game's own ") + game::leadName(model) + " (" + puppet_.adoptNote() + ")");
        } else if (!puppet_.spawn(model, ped.pos, ped.heading)) {
            say("the game refused to spawn the puppet (LuzHook.log says why)");
            stop();
            return;
        } else if (adopt_) {
            say(std::string("the game's ") + game::leadName(model) + " is parked: LuzLink's own " +
                game::leadName(model) + " instead");
        }
        status_.puppetName = game::leadName(model);
        {
            const Entity pp = puppet_.ped();
            const Vec3 at = puppet_.position();
            char b[200];
            std::snprintf(b, sizeof(b), "LuzLink: puppet is %s: ped %llx:%llx, model %s, visible %d, at (%.1f, %.1f, %.1f)",
                          game::leadName(model), (unsigned long long)pp.a, (unsigned long long)pp.b,
                          game::leadName(game::modelOf(pp)), ENTITY::IS_ENTITY_VISIBLE(pp) ? 1 : 0, at.x, at.y, at.z);
            logLine(b);
        }
        status_.borrowed = puppet_.borrowed();
    }
    VehicleState veh;
    const Entity sharedCar = source_ == Source::Net && ped.sharedVehicle && ped.move == Move::Vehicle
        ? shared_.vehicle(ped.vehicle, veh, t) : Entity{};
    const bool hasVeh = sharedCar.valid() ||
        (!ped.sharedVehicle && ped.move == Move::Vehicle && vehicles_.sample(t, veh) != Sample::Empty && veh.id == ped.vehicle);
    // The live ghost follows your own path, so it would end up where you stand: it keeps a gap instead (2.5 m on
    // foot, 7 m in a car), on its side of you, and waits there (T10c, 2026-12-12: it always drove into you). Only
    // the ghost: a real second player has no such gap.
    if (source_ == Source::Live && puppet_.alive()) {
        const Entity me = PLAYER::PLAYER_PED_ID();
        const Vec3 mine = game::fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
        const float gap = hasVeh ? 7.f : 2.5f;
        const Vec3 target = hasVeh ? veh.pos : ped.pos;
        if (lengthXY(target - mine) < gap) {
            Vec3 side = puppet_.position() - mine;
            side.z = 0;
            if (lengthXY(side) < 0.1f) side = Vec3{target.x - mine.x, target.y - mine.y, 0};
            const float n = lengthXY(side);
            const Vec3 held = n > 0.01f ? mine + side * (gap / n) : target;
            if (hasVeh) {  // the car stops where it is: sent aside, it slid sideways round you (T10e)
                const Vec3 at = puppet_.position();
                veh.pos = Vec3{at.x, at.y, veh.pos.z};
                veh.vel = Vec3{};
            } else {
                ped.pos = Vec3{held.x, held.y, ped.pos.z};
                ped.vel = Vec3{0, 0, ped.vel.z};
                if (ground(ped.move)) ped.move = Move::Still;
            }
        }
    }
    // Combat: every state the playout has reached, in order (a late one never undoes shots: they count up).
    if (!combat_.empty()) {
        std::sort(combat_.begin(), combat_.end(),
                  [](const CombatState& a, const CombatState& b) { return timeDiff(a.timeMs, b.timeMs) < 0; });
        size_t n = 0;
        while (n < combat_.size() && timeDiff(combat_[n].timeMs, t) <= 0) n++;
        if (n) {
            puppet_.setCombat(combat_[n - 1]);
            combat_.erase(combat_.begin(), combat_.begin() + static_cast<long>(n));
        }
    }
    Animation pose = animTrack_.sample(t);
    if (!canPose(ped.move, false, puppet_.borrowed(), status_.sample) ||
        (source_ == Source::Net && status_.peerPaused)) pose = {};
    lastPeerPose_ = pose.pose;
    gestures_.remoteObject = pose.targetId && source_ == Source::Net ?
        shared_.interactionObject(pose.targetId) : Entity{};
    peerVitals_.onPedHealthFallback(ped.health, ped.timeMs, now);
    if (peerVitals_.valid()) puppet_.setVitals(peerVitals_.current());
    const Entity localPed = PLAYER::PLAYER_PED_ID();
    puppet_.apply(ped, hasVeh ? &veh : nullptr, mode_, localPed, pose, gestures_, sharedCar);
    if (puppet_.alive() && !(source_ == Source::Net && status_.peerPaused)) {
        appearance_.tickPuppet(puppet_.ped(), t, source_ != Source::Net, now);
    }
    PuppetHit hit;
    if (puppet_.pollHit(localPed, now, hit) && source_ == Source::Net) {
        traffic_.note(now, hit.byLocalPlayer ? "local hit on puppet (S5.6 hook)" : "ambient hit on puppet (ignored)");
    }
    if (const std::string later = puppet_.takeLaterNote(); !later.empty()) say("puppet " + later);
    status_.puppetPos = ped.pos;
    if (puppet_.alive() && status_.sample == Sample::Interpolated) {
        lastPeerSampleMs_ = t;
        lastPuppetRenderedPos_ = puppet_.position();
    }
    peds_.trim(t);
    vehicles_.trim(t);
}

void Ghost::tick() {
    std::lock_guard<std::mutex> lock(netLock_);
    const uint64_t tickStartUs = game::nowUs();
    const uint32_t now = static_cast<uint32_t>(tickStartUs / 1000);
    if (pausedSent_) {  // scripts run again
        pausedSent_ = false;
        status_.paused = false;
        if (source_ == Source::Net) link_.post(encodeEvent(PauseEvent{false}));
        traffic_.note(now, "local game resumed");
        logLine("LuzLink: the game runs again: the partner knows");
    }
    pollNet(now);
    reader_.frame();
    if (source_ == Source::Net && link_.state() == Link::State::Connected)
        shared_.tick(link_, pacer_, now, playout_.renderTime(now), peds_.newest(), puppet_.ped(),
                     sky_.active() || status_.peerPaused);
    sendLocal(now);
    sendWorld(now);
    sendSpeech(now);
    landBesideHost();
    if (landPending_ && (source_ != Source::Net || link_.state() == Link::State::Refused)) {
        sky_.abort();  // left or refused while up there: down where you were
        landPending_ = false;
    }
    sky_.tick();
    rolesTick(now);
    probeTick(now);
    feedFile(now);
    receive(now);
    draw(now);
    // S1.9: desync evaluation and 5 s reliable sync check.
    if (source_ == Source::Net && link_.state() == Link::State::Connected) {
        sync_.onFrame(now, status_.sample, puppet_.error(), puppet_.errorZ(), puppet_.alive(), status_.peerPaused,
                      sky_.active());
        if (sync_.checkDue(now)) link_.post(encodeEvent(sync_.makeCheck(now, buildSyncState(now))));
        std::string trans;
        status_.sync = sync_.evaluate(now, &trans);
        if (!trans.empty()) {
            traffic_.note(now, trans);
            logLine(("LuzLink: sync: " + trans).c_str());
        }
    } else {
        status_.sync = SyncReport{};
    }
    flushNet(now);

    const uint32_t tickUs = static_cast<uint32_t>(game::nowUs() - tickStartUs);
    traffic_.onFrame(status_.sample, puppet_.error(), puppet_.errorZ(), puppet_.snapped(), tickUs);
    if (traffic_.advance(now, link_.stats(), pacer_.scale(), status_.sync.level) && netLogFp_) {
        const std::string row = TrafficLog::csvRow(traffic_.latest()) + "\n";
        std::fwrite(row.data(), 1, row.size(), netLogFp_);
        if (timeDiff(now, netLogFlushAt_) >= 5000) {
            std::fflush(netLogFp_);
            netLogFlushAt_ = now;
        }
    }
    status_.diagSec = traffic_.latest();
    status_.diagHaveSec = traffic_.hasLatest();
    status_.netLogOn = netLogOn_;
    status_.netLogFile = netLogName_;
    status_.simLine = simLine_;
    status_.myVitals = myVitals_;
    status_.myVitalsValid = myVitalsValid_;
    status_.peerVitals = peerVitals_.current();
    status_.peerVitalsValid = peerVitals_.valid();
    status_.peerVitalsDetailed = peerVitals_.detailed();
    status_.peerDamagedAgeMs = peerVitals_.lastDamagedAgeMs(now);
    status_.appearance = appearance_.info();
    status_.myPose = animSender_.last().pose;
    status_.peerPose = lastPeerPose_;
    status_.myHandsUp = gestures_.handsActive(now);

    status_.source = source_;
    status_.mode = mode_;
    status_.net = &kNetProfiles[net_];
    status_.buffered = peds_.size();
    status_.error = puppet_.error();
    status_.errorZ = puppet_.errorZ();
    status_.lost = line_.lost();
    status_.sent = line_.sent();
    status_.recording = recording_;
    status_.recordedMs = recording_ ? now - recStart_ : 0;
    status_.followMs = followMs_;
    status_.puppetAlive = puppet_.alive();
    status_.guest = guest_;
    status_.link = link_.state();
    status_.peer = link_.state() == Link::State::Connected ? addrText(link_.peer())
                   : guest_                                ? netHost_
                                                           : "port " + std::to_string(udp_.port());
    status_.netIn = link_.received();
    status_.netOut = link_.sent();
    status_.silentMs = link_.silentMs(now);
    status_.stats = link_.stats();
    if (link_.state() == Link::State::Connected) pacer_.observe(link_.stats().recentLoss, link_.stats().rttMs, now);
    status_.sendHz = source_ == Source::Net ? pacer_.hz(Channel::Self) : 0;
    status_.paceScale = pacer_.scale();
    status_.congested = pacer_.congested();
    status_.slowdowns = pacer_.slowdowns();
    status_.refusal = link_.refusal();
    // S1.3: the comparison, while there is someone to compare with.
    if (link_.state() == Link::State::Connected || link_.state() == Link::State::Refused) {
        const Entity me = PLAYER::PLAYER_PED_ID();
        status_.meInfo = link_.me();
        status_.meInfo.version = kLinkVersion;
        if (me.valid()) status_.meInfo.model = game::modelOf(me);
        status_.peerInfo = link_.peerInfo();
        status_.checks = compare(status_.meInfo, status_.peerInfo, mods_, peerMods_, peerHaveMods_, game::leadName);
        status_.fit = worst(status_.checks);
    } else {
        status_.checks.clear();
        status_.fit = Fit::Unknown;
    }
    // The host turned someone away: say who and why, once each.
    if (link_.turnedAway() != turnedSeen_) {
        turnedSeen_ = link_.turnedAway();
        const PeerInfo& t = link_.turnedInfo();
        const std::string who = t.name.empty() ? std::string(german() ? "Ein Spieler" : "A player") : t.name;
        if (link_.turnedWhy() == Link::Refusal::Version)
            say(who + (german() ? " wollte beitreten, hat aber LuzLink " : " tried to join with LuzLink ") + versionText(t.version) +
                    (german() ? " (du " : " (you ") + versionText(kLinkVersion) + ")", true, 3);
        else if (link_.turnedWhy() == Link::Refusal::Build)
            say(who + (german() ? " wollte beitreten, spielt aber Build " : " tried to join on game build ") + std::to_string(t.build) +
                    (german() ? " (du " : " (you ") + std::to_string(link_.me().build) + ")", true, 3);
        else
            say(who + (german() ? " wollte mit einer anderen LuzLink-Generation beitreten" : " tried to join with another LuzLink protocol"), true, 3);
    }
    status_.why = link_.why();
    status_.code = link_.safetyCode();
    status_.encrypted = link_.encrypted() && link_.state() == Link::State::Connected;
    status_.peerAddr = link_.state() == Link::State::Connected ? addrText(link_.peer()) : "";
    status_.peerModel = link_.peerModel();
    if (link_.state() != Link::State::Connected) status_.peerName.clear();
    status_.flying = sky_.active();
    if (link_.state() != Link::State::Connected) status_.peerPaused = false;
    status_.myLead = roles_.mine();
    status_.peerLead = roles_.theirs();
    status_.swapAsked = roles_.asked();
    status_.swapPeerAsked = roles_.peerAsked();
    status_.swapLeftMs = roles_.askLeftMs(game::nowMs());
    status_.swaps = roles_.swaps();
    status_.body = body_.info();
    status_.swapNear = false;
    if (roles_.active() && puppet_.alive() && !sky_.active()) {
        const Entity me = PLAYER::PLAYER_PED_ID();
        if (me.valid()) {
            const Vec3 mine = game::fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
            status_.swapNear = length(puppet_.position() - mine) < 3.5f;
        }
    }
    status_.port = udp_.port();
    status_.probing = probing_;
    status_.probeDone = probing_ ? static_cast<float>(probeNext_) / (kProbes + 1) : 0.f;
    status_.probeResult = probeResult_;
    status_.probeOk = probeOk_;
    status_.probeAt = probeAt_;
}

}  // namespace luzlink
