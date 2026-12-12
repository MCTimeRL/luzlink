#include "ghost.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>

#include "luzlink/wire.h"

namespace luzlink {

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

}  // namespace

void Ghost::load(const std::wstring& home) {
    dir_ = home + L"\\LuzLink";
    CreateDirectoryW(dir_.c_str(), nullptr);
    ini_ = home + L"\\settings\\LuzLink.ini";
    followMs_ = static_cast<uint32_t>(std::clamp(iniInt(ini_, L"ghost", L"follow", 2000), 0, 10000));
    mode_ = static_cast<game::PuppetMode>(
        std::clamp(iniInt(ini_, L"ghost", L"mode", 1), 0, static_cast<int>(game::PuppetMode::Count) - 1));
    net_ = std::clamp(iniInt(ini_, L"ghost", L"net", 2), 0, kNetProfileCount - 1);
    const int hz = std::clamp(iniInt(ini_, L"ghost", L"rate", 30), 5, 60);
    sendEveryMs_ = static_cast<uint32_t>(1000 / hz);
    line_.setProfile(kNetProfiles[net_]);
}

void Ghost::say(const std::string& text) {
    status_.message = text;
    status_.messageAt = game::nowMs();
    logLine(("LuzLink: " + text).c_str());
}

void Ghost::start(Source s) {
    stop();
    source_ = s;
    playout_.setDelay(s == Source::Live ? followMs_ + 100 : 100);
    nextSend_ = 0;
    wantSpawn_ = true;
}

void Ghost::stop() {
    puppet_.destroy();
    peds_.clear();
    vehicles_.clear();
    line_.clear();
    playout_.reset();
    source_ = Source::Off;
    wantSpawn_ = false;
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
    if (source_ != Source::Live && !recording_) return;
    if (nextSend_ && timeDiff(now, nextSend_) < 0) return;
    nextSend_ = now + sendEveryMs_;
    PedState ped;
    VehicleState veh;
    bool hasVeh = false;
    if (!reader_.read(now, ped, veh, hasVeh)) return;
    Writer w;
    encode(ped, w);
    std::vector<uint8_t> pedMsg = w.bytes();
    std::vector<uint8_t> vehMsg;
    if (hasVeh) {
        w.clear();
        encode(veh, w);
        vehMsg = w.bytes();
    }
    if (source_ == Source::Live) {
        if (!vehMsg.empty()) line_.send(now, vehMsg);
        line_.send(now, pedMsg);
    }
    if (recording_) {
        if (!vehMsg.empty()) rec_.messages.push_back({now, vehMsg});
        rec_.messages.push_back({now, pedMsg});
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
        playout_.reset();  // the sender's clock starts over
    }
}

void Ghost::receive(uint32_t now) {
    std::vector<uint8_t> pkt;
    while (line_.receive(now, pkt)) {
        const uint8_t type = peekType(pkt.data(), pkt.size());
        Reader r(pkt.data() + 1, pkt.size() - 1);
        if (type == static_cast<uint8_t>(Msg::Ped)) {
            PedState s;
            if (!decode(r, s)) continue;
            playout_.onReceive(s.timeMs, now);
            peds_.push(s);
        } else if (type == static_cast<uint8_t>(Msg::Vehicle)) {
            VehicleState s;
            if (!decode(r, s)) continue;
            if (vehicles_.newest() && vehicles_.newest()->id != s.id) vehicles_.clear();  // another car
            vehicles_.push(s);
        }
    }
}

void Ghost::draw(uint32_t now) {
    status_.sample = Sample::Empty;
    if (source_ == Source::Off || !playout_.ready()) return;
    const uint32_t t = playout_.renderTime(now);
    PedState ped;
    status_.sample = peds_.sample(t, ped);
    if (status_.sample == Sample::Empty) return;

    if (wantSpawn_) {  // the first state is in: the puppet appears where it is
        wantSpawn_ = false;
        const Entity me = PLAYER::PLAYER_PED_ID();
        const uint64_t model = me.valid() ? game::otherLead(game::modelOf(me)) : game::kLeadB;
        if (!puppet_.spawn(model, ped.pos, ped.heading)) {
            say("the game refused to spawn the puppet (LuzHook.log says why)");
            stop();
            return;
        }
        status_.puppetName = game::leadName(model);
    }
    VehicleState veh;
    const bool hasVeh = ped.move == Move::Vehicle && vehicles_.sample(t, veh) != Sample::Empty && veh.id == ped.vehicle;
    puppet_.apply(ped, hasVeh ? &veh : nullptr, mode_, PLAYER::PLAYER_PED_ID());
    status_.puppetPos = ped.pos;
    peds_.trim(t);
    vehicles_.trim(t);
}

void Ghost::tick() {
    const uint32_t now = game::nowMs();
    sendLocal(now);
    feedFile(now);
    receive(now);
    draw(now);

    status_.source = source_;
    status_.mode = mode_;
    status_.net = &kNetProfiles[net_];
    status_.buffered = peds_.size();
    status_.error = puppet_.error();
    status_.lost = line_.lost();
    status_.sent = line_.sent();
    status_.recording = recording_;
    status_.recordedMs = recording_ ? now - recStart_ : 0;
    status_.followMs = followMs_;
    status_.puppetAlive = puppet_.alive();
}

}  // namespace luzlink
