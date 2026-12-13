// fakepeer: a second LuzLink player without a second PC (milestone M2). It speaks the real protocol over real UDP,
// so everything between two games is tested except the second game.
//
//   fakepeer                         echo: joins 127.0.0.1:27315 and sends you back, 4 m to your right
//   fakepeer play <file.lzlg>        plays a recording (Shift+F9 in game) in a loop instead
//   options: --host <ip> --port <n> --side <m> --delay <ms> --seconds <n> --listen (be the host; the game joins)
//            --time HH:MM --weather <NAME or 0xHASH> (with --listen: the world it hosts, sent once a second)
//            --stand X Y Z: stands there instead of echoing you (a host somewhere else, to land beside)
//            --net perfect|lan|dsl|far|poor --lag MS --jitter MS --loss PCT --dup PCT --blackout EVERY:FOR --seed N
//            --scenario gesture|circle|drive|shoot|burst|desync|vitals --desync pos|weather|role|entity
//            --health 0..100 --armour 0..100 --stamina 0..100 --netlog <file.csv> --verbose
//
// Prints the link state once a second. Ctrl+C (or --seconds) ends it with a Bye.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <thread>

#include "luzlink/appearance.h"
#include "luzlink/diag.h"
#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/motion.h"
#include "luzlink/animation.h"
#include "luzlink/roles.h"
#include "luzlink/link.h"
#include "luzlink/recording.h"
#include "luzlink/simnet.h"
#include "luzlink/udp.h"
#include "luzlink/vitals.h"
#include "luzlink/wire.h"

using namespace luzlink;

namespace {

volatile bool g_quit = false;
BOOL WINAPI onCtrl(DWORD) {
    g_quit = true;
    return TRUE;
}

uint32_t nowMs() {
    static const auto start = std::chrono::steady_clock::now();
    return static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count());
}

const char* stateName(Link::State s) {
    switch (s) {
    case Link::State::Waiting: return "waiting";
    case Link::State::Connected: return "connected";
    case Link::State::Refused: return "refused";
    default: return "off";
    }
}

// SIDE metres to the right of HEADING (radians, 0 = +y, counter-clockwise).
Vec3 rightOf(float heading, float side) { return Vec3{std::cos(heading) * side, std::sin(heading) * side, 0}; }

uint32_t joaat(const std::string& s) {
    uint32_t h = 0;
    for (char c : s) {
        h += static_cast<uint8_t>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

struct Delayed {
    uint32_t due;
    std::vector<uint8_t> data;
};

}  // namespace

int main(int argc, char** argv) {
    std::string host = "127.0.0.1", file;
    uint16_t port = kDefaultPort;
    float side = 4.f;
    uint32_t delay = 0, seconds = 0;
    bool listen = false;
    int hours = -1, minutes = 0;
    uint32_t weather = 0;
    // S1.3: pretend to be another setup (docs/handshake.md).
    uint32_t asVersion = kLinkVersion, asBuild = 0, asHook = 0x010000;
    uint64_t lead = 0;
    uint32_t pauseEvery = 0;  // S1.7: every N s, "paused" for 10 s (no echo meanwhile, as a paused game)
    int dropPct = 0;  // S1.8: drops this share of what comes in (in steps of 20 s: on, off), for the send rate
    // S1.9 diagnostics: real UDP line simulation, scenarios, desync injection, CSV netlog.
    bool useSim = false;
    NetProfile simProf = kNetProfiles[0];
    uint32_t simSeed = 0x2545F491u;
    uint32_t blackoutEverySec = 0, blackoutForSec = 0;
    std::string scenario, desyncMode, netlogPath, poseMode = "hands";
    bool verbose = false;
    // S2.7 vitals test flags (-1: unset / echo partner vitals).
    int fixedHealth = -1, fixedArmour = -1, fixedStamina = -1;
    // S2.6 appearance test flags.
    uint32_t fixedOutfit = 0;
    std::vector<OutfitKit> fixedKits;
    float fixedDirt = -1.f, fixedWet = -1.f, fixedSweat = -1.f, fixedBlood = -1.f;
    int fixedClean = -1;
    bool agree = true;  // S1.5: answers a swap ask by asking too, 2 s later (--no-swap: never)
    Roles roles;
    uint32_t agreeAt = 0;
    std::vector<ModInfo> mods;
    bool modsGiven = false;
    auto parseVersion = [](const char* s) {
        unsigned a = 0, b = 0, c = 0;
        sscanf_s(s, "%u.%u.%u", &a, &b, &c);
        return static_cast<uint32_t>(a << 16 | b << 8 | c);
    };
    bool stand = false;
    Vec3 standAt{};
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "play" && more) file = argv[++i];
        else if (a == "echo") file.clear();
        else if (a == "--host" && more) host = argv[++i];
        else if (a == "--port" && more) port = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (a == "--side" && more) side = static_cast<float>(std::atof(argv[++i]));
        else if (a == "--delay" && more) delay = static_cast<uint32_t>(std::atoi(argv[++i]));
        else if (a == "--seconds" && more) seconds = static_cast<uint32_t>(std::atoi(argv[++i]));
        else if (a == "--listen") listen = true;
        else if (a == "--no-swap") agree = false;
        else if (a == "--drop" && i + 1 < argc) dropPct = std::atoi(argv[++i]);
        else if (a == "--pause-every" && i + 1 < argc) pauseEvery = static_cast<uint32_t>(std::atoi(argv[++i]));
        else if (a == "--as-version" && more) asVersion = parseVersion(argv[++i]);
        else if (a == "--as-hook" && more) asHook = parseVersion(argv[++i]);
        else if (a == "--as-build" && more) asBuild = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--lead" && more) {
            const std::string v = argv[++i];
            lead = v == "lucia" ? 0x6B13B6B43F959856ull : v == "jason" ? 0xFBF1DAE41545B75Dull : 0;
        }
        else if (a == "--mods" && more) {  // "World Smith 1.2,LuzMenu 1.0": the last word is the version
            modsGiven = true;
            std::string all = argv[++i];
            for (size_t at = 0; at <= all.size();) {
                size_t end = all.find(',', at);
                if (end == std::string::npos) end = all.size();
                const std::string one = all.substr(at, end - at);
                const size_t sp = one.find_last_of(' ');
                if (!one.empty()) mods.push_back(sp == std::string::npos ? ModInfo{one, ""} : ModInfo{one.substr(0, sp), one.substr(sp + 1)});
                at = end + 1;
            }
        }
        else if (a == "--stand" && i + 3 < argc) {
            stand = true;
            standAt = {static_cast<float>(std::atof(argv[i + 1])), static_cast<float>(std::atof(argv[i + 2])),
                       static_cast<float>(std::atof(argv[i + 3]))};
            i += 3;
        }
        else if (a == "--time" && more) sscanf_s(argv[++i], "%d:%d", &hours, &minutes);
        else if (a == "--weather" && more) {
            const std::string v = argv[++i];
            weather = v.rfind("0x", 0) == 0 ? static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 16)) : joaat(v);
        }
        else if (a == "--net" && more) {
            std::string v = argv[++i];
            for (char& ch : v) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            useSim = true;
            if (v == "lan") simProf = kNetProfiles[1];
            else if (v == "dsl") simProf = kNetProfiles[2];
            else if (v == "far") simProf = kNetProfiles[3];
            else if (v == "poor") simProf = kNetProfiles[4];
            else simProf = kNetProfiles[0];
        }
        else if (a == "--lag" && more) useSim = true, simProf.lagMs = static_cast<uint32_t>(std::atoi(argv[++i]));
        else if (a == "--jitter" && more) useSim = true, simProf.jitterMs = static_cast<uint32_t>(std::atoi(argv[++i]));
        else if (a == "--loss" && more) useSim = true, simProf.loss = std::clamp(static_cast<float>(std::atof(argv[++i])) / 100.f, 0.f, 1.f);
        else if (a == "--dup" && more) useSim = true, simProf.dup = std::clamp(static_cast<float>(std::atof(argv[++i])) / 100.f, 0.f, 1.f);
        else if (a == "--blackout" && more) {
            useSim = true;
            unsigned ev = 0, dur = 0;
            if (sscanf_s(argv[++i], "%u:%u", &ev, &dur) == 2) blackoutEverySec = ev, blackoutForSec = dur;
        }
        else if (a == "--seed" && more) simSeed = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--scenario" && more) scenario = argv[++i];
        else if (a == "--pose" && more) poseMode = argv[++i];
        else if (a == "--desync" && more) desyncMode = argv[++i];
        else if (a == "--netlog" && more) netlogPath = argv[++i];
        else if (a == "--health" && more) fixedHealth = std::clamp(std::atoi(argv[++i]), 0, 100);
        else if (a == "--armour" && more) fixedArmour = std::clamp(std::atoi(argv[++i]), 0, 100);
        else if (a == "--stamina" && more) fixedStamina = std::clamp(std::atoi(argv[++i]), 0, 100);
        else if (a == "--outfit" && more) fixedOutfit = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        else if (a == "--kit" && more) {
            std::string kv = argv[++i];
            const size_t colon = kv.find(':');
            OutfitKit k{};
            k.kit = static_cast<uint32_t>(std::strtoul(kv.substr(0, colon).c_str(), nullptr, 0));
            if (colon != std::string::npos)
                k.variant = static_cast<uint32_t>(std::strtoul(kv.substr(colon + 1).c_str(), nullptr, 0));
            if (k.kit != 0) fixedKits.push_back(k);
        }
        else if (a == "--dirt" && more) fixedDirt = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.f, 1.f);
        else if (a == "--wet" && more) fixedWet = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.f, 1.f);
        else if (a == "--sweat" && more) fixedSweat = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.f, 100.f);
        else if (a == "--blood" && more) fixedBlood = std::clamp(static_cast<float>(std::atof(argv[++i])), 0.f, 1.f);
        else if (a == "--cleanliness" && more) fixedClean = std::clamp(std::atoi(argv[++i]), 0, 3);
        else if (a == "--verbose") verbose = true;
        else {
            std::printf("usage: fakepeer [echo | play <file.lzlg>] [--host ip] [--port n] [--side m] [--delay ms] "
                        "[--as-version 0.6.0] [--as-build N] [--as-hook 1.0.1] [--lead lucia|jason] [--mods \"A 1.0,B 2\"] "
                        "[--net perfect|lan|dsl|far|poor] [--lag ms] [--jitter ms] [--loss pct] [--dup pct] "
                        "[--blackout every:for] [--seed n] [--scenario gesture|circle|drive|shoot|burst|desync|vitals|appearance|entity|entities|crowd|takeover] "
                        "[--desync pos|weather|role|entity] [--health 0..100] [--armour 0..100] [--stamina 0..100] "
                        "[--outfit 0xH] [--kit 0xH[:0xV]] [--dirt 0..1] [--wet 0..1] [--sweat 0..1] [--blood 0..1] [--cleanliness 0..3] "
                        "[--netlog file.csv] [--verbose] [--seconds n] [--listen]\n");
            return 2;
        }
    }
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleCtrlHandler(onCtrl, TRUE);

    Recording rec;
    const uint64_t startLead = lead;
    if (!file.empty()) {
        const std::wstring w(file.begin(), file.end());
        if (!loadRecording(w, rec) || rec.messages.size() < 2) {
            std::printf("could not read %s\n", file.c_str());
            return 1;
        }
        std::printf("playing %s: %zu messages, %u s\n", file.c_str(), rec.messages.size(), rec.durationMs() / 1000);
    }

    Udp udp;
    if (!udp.open(listen ? port : 0)) {
        std::printf("socket: %s\n", udp.error().c_str());
        return 1;
    }
    const Addr game = listen ? 0 : resolve(host, port);
    if (!listen && !game) {
        std::printf("cannot resolve %s\n", host.c_str());
        return 1;
    }
    if (scenario == "desync" && desyncMode.empty()) desyncMode = "pos";
    TrafficLog traffic;
    SyncMonitor sync;
    Link link;
    link.setTrafficLog(&traffic);
    FILE* netlogFp = nullptr;
    if (!netlogPath.empty()) {
        if (fopen_s(&netlogFp, netlogPath.c_str(), "wb") == 0 && netlogFp) {
            const std::string hdr = TrafficLog::csvHeader() + "\n";
            std::fwrite(hdr.data(), 1, hdr.size(), netlogFp);
            std::fflush(netlogFp);
        } else {
            std::printf("could not open netlog %s\n", netlogPath.c_str());
            return 1;
        }
    }
    const uint32_t session = static_cast<uint32_t>(GetTickCount64() * 2654435761u) | 1u;
    PeerInfo me;
    me.session = session;
    me.name = "fakepeer";
    me.version = asVersion;
    me.build = asBuild;
    me.hook = asHook;
    me.model = lead;
    const uint32_t tInit = nowMs();
    traffic.reset(tInit);
    sync.reset(tInit);
    link.start(listen ? Link::Role::Host : Link::Role::Guest, game, me, tInit);
    SimNet simIn(simProf, simSeed ? simSeed : 1u);
    SimNet simOut(simProf, (simSeed ^ 0x9E3779B9u) ? (simSeed ^ 0x9E3779B9u) : 2u);
    if (blackoutEverySec && blackoutForSec) {
        simIn.setBlackout(blackoutEverySec * 1000, blackoutForSec * 1000, tInit);
        simOut.setBlackout(blackoutEverySec * 1000, blackoutForSec * 1000, tInit);
    }
    const char* modeLabel = !scenario.empty() ? scenario.c_str() : stand ? "stand" : file.empty() ? "echo" : "play";
    std::printf("fakepeer %s, %s", listen ? ("listening on port " + std::to_string(udp.port())).c_str()
                                          : ("calling " + addrText(game)).c_str(),
                modeLabel);
    if (useSim)
        std::printf(" [line: lag %ums jitter %ums loss %.0f%% dup %.0f%% blackout %u:%us seed 0x%X]", simProf.lagMs,
                    simProf.jitterMs, simProf.loss * 100.f, simProf.dup * 100.f, blackoutEverySec, blackoutForSec,
                    simSeed);
    if (!desyncMode.empty()) std::printf(" [desync: %s]", desyncMode.c_str());
    std::printf("\n");

    std::deque<Delayed> pending;
    size_t next = 0;
    uint32_t playStart = 0, lastPrint = 0, gen = 0;
    const uint32_t started = tInit;
    uint32_t echoed = 0, lastWorld = 0, lastStand = 0, lastScenario = 0, lastBurst = 0, lastShot = 0;
    uint16_t scenarioShots = 0;
    bool haveAnchor = stand;
    Vec3 anchor = standAt;
    Vec3 lastPeerPos{};
    uint32_t lastPeerTimeMs = 0;
    bool havePeerPos = false;
    float lastHeading = 0;
    Move sentMove = Move::Still;
    uint32_t previousPose = 0, outputPose = 0, lastPoseStamp = 0;
    auto sendSample = [&](const std::vector<uint8_t>& data) {
        if (!data.empty() && data.front() == static_cast<uint8_t>(Msg::Appearance)) {
            AppearanceState ap;
            if (!decodeAppearancePacket(data, ap, false)) return;
            ap.timeMs = nowMs();
            link.post(encodeAppearancePacket(ap, true));
            return;
        }
        if (!data.empty() && data.front() == static_cast<uint8_t>(Msg::Animation)) {
            Animation a;
            if (!readAnimation(data, a, false)) return;
            const bool edge = previousPose != a.serial;
            if (edge) {
                previousPose = a.serial;
                if (!++outputPose) ++outputPose;
            }
            a.serial = outputPose;
            if (edge) link.post(animationPacket(a, true));
            else link.send(animationPacket(a, false));
            return;
        }
        if (!data.empty() && data.front() == static_cast<uint8_t>(Msg::Ped)) {
            Reader r(data.data() + 1, data.size() - 1);
            PedState s;
            if (decode(r, s)) {
                sync.recordSelf(s.timeMs, s.pos);
                if (motionEdge(sentMove, s.move)) {
                    s.hasModel = true;
                    link.post(encodeEvent(MotionEvent{s}));
                }
                sentMove = s.move;
            }
        }
        link.send(data);
    };
    EntitySync entities(listen);
    Pacer entityPacer;
    std::vector<NetId> demoIds;
    bool askedForCar = false;
    auto buildFakeSync = [&](uint32_t now) {
        LocalSyncState st;
        const auto census = entities.census();
        st.entityHash = census.hash;
        st.entityCount = census.count;
        if (roles.active()) {
            st.hostLead = listen ? roles.mine() : roles.theirs();
            st.guestLead = listen ? roles.theirs() : roles.mine();
            st.swaps = roles.swaps();
        }
        if (hours >= 0) {
            const uint32_t mins = static_cast<uint32_t>(hours) * 60 + minutes + (now - started) / 2000;
            st.worldMin = static_cast<uint16_t>(mins % 1440);
        }
        st.weather = weather;
        if (havePeerPos) {
            st.peerSampleTimeMs = lastPeerTimeMs;
            st.peerSeenPos = lastPeerPos;
        }
        if (desyncMode == "pos") {
            st.peerSampleTimeMs = havePeerPos ? lastPeerTimeMs : now;
            st.peerSeenPos = lastPeerPos + Vec3{10.f, 0.f, 0.f};
        } else if (desyncMode == "weather") {
            st.weather = 0xDEADBEEFu;
        } else if (desyncMode == "role") {
            st.hostLead = Lead::Lucia;
            st.guestLead = Lead::Lucia;
            st.swaps = st.swaps + 3;
        } else if (desyncMode == "entity") {
            st.entityHash = 0x123456789ABCDEF0ull;
            st.entityCount = 3;
        }
        return st;
    };
    AnimationSender demo;
    Pose peerPose = Pose::Off;
    uint32_t peerPoseSerial = 0;
    VitalsSender vitalsSender;
    VitalsTracker peerVitals;
    AppearanceSender appearSender;
    AppearanceConfig appearCfg;
    appearCfg.surfaceMinIntervalMs = 500;
    AppearanceState peerAppear{};
    bool havePeerAppear = false;
    const bool hasFixedAppear = fixedOutfit != 0 || !fixedKits.empty() || fixedDirt >= 0.f || fixedWet >= 0.f ||
                                fixedSweat >= 0.f || fixedBlood >= 0.f || fixedClean >= 0;
    const bool hasFixedVitals = fixedHealth >= 0 || fixedArmour >= 0 || fixedStamina >= 0;
    const bool syntheticMotion = scenario == "gesture" || scenario == "circle" || scenario == "drive" ||
                                 scenario == "shoot" || scenario == "vitals" || scenario == "appearance";
    const bool entityDemo = scenario == "entity" || scenario == "entities" || scenario == "crowd";
    bool pausedNow = false;
    while (!g_quit && (!seconds || nowMs() - started < seconds * 1000)) {
        const uint32_t now = nowMs();
        Addr from;
        std::vector<uint8_t> pkt;
        while (udp.receive(from, pkt)) {
            // --drop: 20 s on, 20 s off, so the rate is seen to fall and to come back.
            if (dropPct && (now - started) / 20000 % 2 == 0 && static_cast<int>(rand() % 100) < dropPct) continue;
            if (useSim) simIn.sendTagged(now, from, pkt);
            else link.onPacket(from, pkt.data(), pkt.size(), now);
        }
        if (useSim) {
            uint64_t tag = 0;
            while (simIn.receiveTagged(now, tag, pkt)) link.onPacket(tag, pkt.data(), pkt.size(), now);
        }
        // Reset before the first delivery, including a Create in the confirming packet.
        if (link.generation() != gen) {
            entities = EntitySync(listen);
            entityPacer.reset();
            demoIds.clear();
            askedForCar = false;
            havePeerPos = false;
            haveAnchor = stand;
            anchor = standAt;
        }
        if (pauseEvery && link.state() == Link::State::Connected) {
            const bool p = (now - playStart) % ((pauseEvery + 10) * 1000) >= pauseEvery * 1000;
            if (p != pausedNow) {
                pausedNow = p;
                link.post(encodeEvent(PauseEvent{p}));
                std::printf("fakepeer %s\n", p ? "pauses (10 s)" : "plays on");
            }
        }
        for (auto& d : link.inbox()) {
            if (d.event ? eventKind(d.data) == static_cast<uint8_t>(Ev::Entity)
                        : peekType(d.data.data(), d.data.size()) == static_cast<uint8_t>(Msg::Entity)) {
                if (entities.receive(link, d, now) && d.event && verbose) {
                    EntityMessage m;
                    readEntity(d.data, true, m);
                    std::printf("entity event %u id %u epoch %u\n", unsigned(m.action), unsigned(m.frame.id), m.epoch);
                }
                continue;
            }
            Animation pose;
            if (readAnimation(d.data, pose, d.event)) {
                peerPose = pose.pose;
                if (verbose && d.event && pose.serial != peerPoseSerial) {
                    peerPoseSerial = pose.serial;
                    std::printf("partner pose event: %s (#%u, key 0x%X)\n", poseName(pose.pose, false), pose.serial,
                                pose.key);
                }
                if (!file.empty() || stand || pausedNow || syntheticMotion ||
                    (lastPoseStamp && timeDiff(pose.timeMs, lastPoseStamp) <= 0)) continue;
                lastPoseStamp = pose.timeMs;
                pose.timeMs = now;
                pending.push_back({now + delay, animationPacket(pose, false)});
                continue;
            }
            if (d.event) {
                // Events: the channel test is sent back as it came; the rest is shown.
                ProbeEvent probe;
                ProfileEvent prof;
                NoticeEvent note;
                RoleEvent role;
                PauseEvent pause;
                SyncCheckEvent syncEv;
                VitalsEvent vitalsEv;
                SpeechEvent speech;
                if (decodeEvent(d.data, speech)) {  // S2.8: said back, so the puppet says what you said
                    speech.timeMs = now;
                    link.post(encodeEvent(speech));
                    std::printf("speech 0x%08X: said back\n", speech.context);
                    continue;
                }
                if (decodeEvent(d.data, pause)) {
                    std::printf("the other %s\n", pause.paused ? "paused" : "plays on");
                    continue;
                }
                if (decodeEvent(d.data, syncEv)) {
                    sync.onRemoteCheck(now, syncEv, buildFakeSync(now));
                    continue;
                }
                if (decodeEvent(d.data, vitalsEv)) {
                    peerVitals.onEvent(vitalsEv, now);
                    if (verbose || vitalsEv.transition != VitalTransition::Initial)
                        std::printf("partner vitals event: %s (HP %u/%u, AR %u/%u, ST %.1f/%.1f)\n",
                                    vitalTransitionName(vitalsEv.transition, false), vitalsEv.vitals.health,
                                    vitalsEv.vitals.healthMax, vitalsEv.vitals.armour, vitalsEv.vitals.armourMax,
                                    staminaToFloat(vitalsEv.vitals.stamina),
                                    staminaToFloat(vitalsEv.vitals.staminaMax));
                    if (file.empty() && !stand && !pausedNow && !syntheticMotion && !hasFixedVitals) {
                        vitalsEv.vitals.timeMs = now;
                        link.post(encodeEvent(vitalsEv));
                    }
                    continue;
                }
                {
                    AppearanceState apEv;
                    if (decodeAppearancePacket(d.data, apEv, true)) {
                        peerAppear = apEv;
                        havePeerAppear = true;
                        if (verbose || scenario == "appearance") {
                            std::printf("partner appearance #%u: %s\n", apEv.revision,
                                        formatAppearanceShort(apEv, false).c_str());
                        }
                        if (file.empty() && !stand && !pausedNow && !syntheticMotion && !hasFixedAppear) {
                            apEv.timeMs = now;
                            // Echo surface + outfit (if lead matches, model guard in plugin protects cross-lead kits).
                            if (lead != 0 && apEv.model != lead) {
                                apEv.model = 0;
                                apEv.outfitHash = 0;
                                apEv.appearanceHash = 0;
                                apEv.perscharOutfitHash = 0;
                                apEv.kits.clear();
                            }
                            link.post(encodeAppearancePacket(apEv, true));
                        }
                        continue;
                    }
                }
                if (decodeEvent(d.data, role)) {
                    roles.onEvent(role, now);
                    if (role.kind == RoleEvent::Kind::Ask && agree && !roles.asked()) agreeAt = now + 2000;
                    continue;
                }
                if (decodeEvent(d.data, probe)) {
                    link.post(encodeEvent(probe, true));
                    if (probe.index + 1 == probe.count)
                        std::printf("channel test %08X: %u events and %zu bytes sent back\n", probe.run, probe.count,
                                    probe.blob.size());
                } else if (decodeEvent(d.data, prof)) {
                    std::printf("the game's player: \"%s\", lead 0x%016llX\n", prof.name.c_str(),
                                static_cast<unsigned long long>(prof.model));
                } else if (decodeEvent(d.data, note)) {
                    std::printf("notice: %s\n", note.text.c_str());
                }
                continue;
            }
            const std::vector<uint8_t>& msg = d.data;
            if (!msg.empty() && msg[0] == static_cast<uint8_t>(Msg::Ped)) {
                Reader rp(msg.data() + 1, msg.size() - 1);
                PedState ps;
                if (decode(rp, ps)) {
                    lastPeerPos = ps.pos;
                    lastPeerTimeMs = ps.timeMs;
                    havePeerPos = true;
                    if (!haveAnchor) {
                        anchor = ps.pos + rightOf(ps.heading, side);
                        haveAnchor = true;
                    }
                }
            }
            if (!msg.empty() && msg[0] == static_cast<uint8_t>(Msg::Vitals)) {
                Reader rv(msg.data() + 1, msg.size() - 1);
                VitalsState vs;
                if (decode(rv, vs)) peerVitals.onState(vs, now);
            }
            if (!file.empty() || stand || pausedNow || syntheticMotion || entityDemo || msg.empty()) continue;
            // Echo: the same state, moved beside you, stamped with our clock.
            Reader r(msg.data() + 1, msg.size() - 1);
            Writer w;
            if (msg[0] == static_cast<uint8_t>(Msg::Ped)) {
                PedState s;
                if (!decode(r, s)) continue;
                s.pos = s.pos + rightOf(s.heading, side);
                lastHeading = s.heading;
                if (s.sharedVehicle) {
                    // Echo is a separate car beside the player, never a second driver of the shared one.
                    const auto* car = entities.find(s.vehicle);
                    if (!car || !car->visible || car->desc.kind != Thing::Vehicle) continue;
                    VehicleState copy = car->frame;
                    copy.id = s.vehicle & 0x7fff;
                    copy.timeMs = now;
                    copy.pos = copy.pos + rightOf(s.heading, side);
                    Writer v;
                    encode(copy, v);
                    pending.push_back({now + delay, v.bytes()});
                    s.sharedVehicle = false;
                    s.vehicle = copy.id;
                }
                s.timeMs = now;
                s.model = lead;  // 0: the game picks the other lead
                encode(s, w);
            } else if (msg[0] == static_cast<uint8_t>(Msg::Combat)) {
                CombatState s;
                if (!decode(r, s)) continue;
                s.aim = s.aim + rightOf(lastHeading, side);  // aims parallel to you
                s.timeMs = now;
                encode(s, w);
            } else if (msg[0] == static_cast<uint8_t>(Msg::Vehicle)) {
                VehicleState s;
                if (!decode(r, s)) continue;
                s.pos = s.pos + rightOf(s.rot.z * kPi / 180.f, side);
                s.timeMs = now;
                encode(s, w);
            } else if (msg[0] == static_cast<uint8_t>(Msg::Vitals) && !hasFixedVitals) {
                VitalsState s;
                if (!decode(r, s)) continue;
                s.timeMs = now;
                encode(s, w);
            }
            if (w.bytes().empty()) continue;  // the host's world and the like: nothing to send back
            pending.push_back({now + delay, w.bytes()});
            echoed++;
        }
        link.inbox().clear();
        while (!pending.empty() && static_cast<int32_t>(now - pending.front().due) >= 0) {
            sendSample(pending.front().data);
            pending.pop_front();
        }
        if (link.generation() != gen) {
            gen = link.generation();
            std::printf("connected with %s (\"%s\"), encrypted, safety code %s\n", addrText(link.peer()).c_str(),
                        link.peerInfo().name.c_str(), link.safetyCode().c_str());
            link.post(encodeEvent(ProfileEvent{"fakepeer", lead, asVersion, modsGiven, mods}));
            sentMove = Move::Still;
            demo = {};
            peerPose = Pose::Off;
            peerPoseSerial = 0;
            vitalsSender.reset();
            peerVitals.reset();
            appearSender.reset();
            havePeerAppear = false;
            previousPose = lastPoseStamp = 0;
            pending.clear();
            lead = startLead;  // each session starts as given (a swap in the last one does not carry over)
            roles.start(listen, leadOfModel(lead), now);
            sync.reset(now);
            next = 0;
            playStart = now;
            lastBurst = now;
        }
        if (link.state() == Link::State::Connected && !pausedNow) {
            if (entityDemo && haveAnchor && demoIds.empty()) {
                const Description models[] = {
                    {Thing::Vehicle, 0x17E47FD641C94862ull}, {Thing::Ped, 0x05FE32FB3876D61Dull},
                    {Thing::Object, 0x98F60DE936E9562Eull, 1}, {Thing::Pickup, 0x0DEC53ACCA6F7770ull}};
                const int n = scenario == "crowd" ? 50 : scenario == "entities" ? 4 : 1;
                for (int i = 0; i < n; ++i) {
                    EntityFrame f;
                    f.timeMs = now;
                    f.pos = anchor + Vec3{6.f + 3.f * (i % 5), 3.f + 7.f * (i / 5), 0.f};
                    demoIds.push_back(entities.add(models[i ? 1 + (i - 1) % 3 : 0], f));
                }
            }
            if (entityDemo && haveAnchor && !stand && now - lastStand >= 33) {
                lastStand = now;
                PedState ps;
                ps.timeMs = now;
                ps.pos = anchor;
                ps.model = lead;
                Writer w;
                encode(ps, w);
                sendSample(w.bytes());
            }
            if (scenario == "takeover" && !askedForCar && now - playStart >= 1500) {
                for (auto& [id, s] : entities.items())
                    if (!s.mine && s.visible && s.desc.kind == Thing::Vehicle && entities.request(link, id)) {
                        askedForCar = true;
                        break;
                    }
            }
            for (size_t i = 0; i < demoIds.size(); ++i) {
                const auto* s = entities.find(demoIds[i]);
                if (!s || !s->mine) continue;
                auto f = s->frame;
                f.timeMs = now;
                if (scenario == "crowd") {
                    const float phase = (now - playStart) / 1000.f + static_cast<float>(i);
                    f.pos.y = anchor.y + 3.f + 7.f * (i / 5) + std::sin(phase);
                    f.vel.y = std::cos(phase);
                    f.gait = Move::Walk;
                }
                entities.update(demoIds[i], f, true);
            }
            entityPacer.observe(link.stats().recentLoss, link.stats().rttMs, now);
            if (havePeerPos) entities.publish(link, entityPacer, lastPeerPos, now);
        }
        // S1.9 scenarios: synthetic movement / driving / shooting / event burst.
        if (syntheticMotion && haveAnchor && !pausedNow && link.state() == Link::State::Connected && now - lastScenario >= 33) {
            lastScenario = now;
            const float sec = (now - playStart) / 1000.f;
            if (scenario == "gesture") {
                PedState ps;
                ps.timeMs = now;
                ps.pos = anchor;
                ps.model = lead;
                Writer w;
                encode(ps, w);
                sendSample(w.bytes());
                Animation show;
                const uint32_t elapsed = now - playStart;
                if (poseMode == "phone") {
                    if (elapsed % 6000 < 3000) show.pose = Pose::Phone, show.key = 1;
                } else if (poseMode == "cycle") {
                    const uint32_t slot = (elapsed / 3000) % 4;
                    if (slot == 0) show.pose = Pose::Hands;
                    else if (slot == 2) show.pose = Pose::Phone, show.key = 1;
                } else {
                    if (elapsed % 6000 < 3000) show.pose = Pose::Hands;
                }
                const Update u = demo.sample(show, now);
                if (u != Update::Quiet) {
                    if (u == Update::Edge && verbose)
                        std::printf("fakepeer pose event: %s (#%u, key 0x%X)\n", poseName(show.pose, false),
                                    show.serial, show.key);
                    sendSample(animationPacket(show, false));
                }
            } else if (scenario == "circle") {
                const float r = 10.f, omega = 0.5f, ang = sec * omega;
                PedState ps;
                ps.timeMs = now;
                ps.pos = anchor + Vec3{std::cos(ang) * r, std::sin(ang) * r, 0.f};
                ps.vel = {-std::sin(ang) * r * omega, std::cos(ang) * r * omega, 0.f};
                ps.heading = wrapAngle(std::atan2(ps.vel.y, ps.vel.x) - kPi / 2.f);
                ps.move = Move::Run;
                ps.model = lead;
                Writer w;
                encode(ps, w);
                sendSample(w.bytes());
            } else if (scenario == "drive") {
                const float r = 25.f, omega = 0.6f, ang = sec * omega;
                VehicleState vs;
                vs.timeMs = now;
                vs.id = 1;
                vs.model = 0xB160382E3F59FF92ull;
                vs.pos = anchor + Vec3{std::cos(ang) * r, std::sin(ang) * r, 0.f};
                vs.vel = {-std::sin(ang) * r * omega, std::cos(ang) * r * omega, 0.f};
                const float yawRad = wrapAngle(std::atan2(vs.vel.y, vs.vel.x) - kPi / 2.f);
                vs.rot = {0.f, 0.f, yawRad * 180.f / kPi};
                PedState ps;
                ps.timeMs = now;
                ps.pos = vs.pos;
                ps.vel = vs.vel;
                ps.heading = yawRad;
                ps.move = Move::Vehicle;
                ps.seat = 0;
                ps.vehicle = 1;
                ps.model = lead;
                Writer wv, wp;
                encode(vs, wv);
                encode(ps, wp);
                link.send(wv.bytes());
                sendSample(wp.bytes());
            } else if (scenario == "shoot") {
                PedState ps;
                ps.timeMs = now;
                ps.pos = anchor;
                ps.heading = 0.f;
                ps.move = Move::Still;
                ps.model = lead;
                CombatState cs;
                cs.timeMs = now;
                cs.weapon = 0x9FCAD864u;
                cs.flags = kArmed | kAiming;
                cs.aim = anchor + Vec3{0.f, 25.f, 0.5f};
                if (now - lastShot >= 1500) {
                    lastShot = now;
                    scenarioShots++;
                }
                cs.shots = scenarioShots;
                Writer wp, wc;
                encode(ps, wp);
                encode(cs, wc);
                sendSample(wp.bytes());
                link.send(wc.bytes());
            } else if (scenario == "vitals") {
                // 16 s repeating vitals showcase: sprint/stamina drain -> armour break -> low HP -> death -> respawn.
                const float phase = std::fmod(sec, 16.f);
                int hp = 200;
                bool isDead = false;
                ArmourZones az{};
                az.cur.fill(-1.f);
                az.max.fill(-1.f);
                az.max[0] = 50.f;
                az.max[1] = 50.f;
                float arTotal = 100.f;
                float stam = 44.2f;
                Move mv = Move::Still;
                if (phase < 3.f) {
                    const float u = phase / 3.f;
                    stam = 44.2f * (1.f - 0.85f * u);
                    mv = Move::Sprint;
                } else if (phase < 6.f) {
                    const float u = (phase - 3.f) / 3.f;
                    arTotal = std::max(0.f, 100.f * (1.f - u * 1.15f));
                    stam = 10.f + 20.f * u;
                } else if (phase < 9.f) {
                    const float u = (phase - 6.f) / 3.f;
                    arTotal = 0.f;
                    hp = std::max(30, static_cast<int>(std::lround(200.f - 170.f * u)));
                    stam = 30.f;
                } else if (phase < 12.f) {
                    arTotal = 0.f;
                    hp = 0;
                    isDead = true;
                    stam = 0.f;
                    mv = Move::Dead;
                } else {
                    arTotal = 100.f;
                    hp = 200;
                    stam = 44.2f;
                }
                az.cur[0] = std::min(50.f, arTotal);
                az.cur[1] = std::max(0.f, arTotal - 50.f);
                const VitalsState vs = makeVitals(now, hp, 200, isDead, az, stam, 44.2f, false);
                PedState ps;
                ps.timeMs = now;
                ps.pos = anchor;
                ps.heading = 0.f;
                ps.move = mv;
                ps.health = vs.healthPct();
                ps.model = lead;
                Writer wp;
                encode(ps, wp);
                sendSample(wp.bytes());
                const auto vd = vitalsSender.sample(vs, now);
                if (vd.sendState) {
                    Writer wv;
                    encode(vd.state, wv);
                    link.send(wv.bytes(), priorityOf(Channel::Combat), 6);
                }
                if (vd.sendEvent) {
                    link.post(encodeEvent(VitalsEvent{vd.transition, vd.state}));
                    std::printf("fakepeer vitals event: %s (HP %u/%u, AR %u/%u, ST %.1f/%.1f)\n",
                                vitalTransitionName(vd.transition, false), vd.state.health, vd.state.healthMax,
                                vd.state.armour, vd.state.armourMax, staminaToFloat(vd.state.stamina),
                                staminaToFloat(vd.state.staminaMax));
                }
            } else if (scenario == "appearance") {
                // 20 s repeating appearance showcase: clean -> rain soaked -> muddy -> sweaty -> bloody.
                PedState ps;
                ps.timeMs = now;
                ps.pos = anchor;
                ps.heading = 0.f;
                ps.move = Move::Still;
                ps.model = lead;
                Writer wp;
                encode(ps, wp);
                sendSample(wp.bytes());

                const int phase = static_cast<int>(std::fmod(sec, 20.f) / 4.f);
                AppearanceState ap;
                ap.model = (fixedOutfit != 0 || !fixedKits.empty()) ? lead : 0;
                ap.outfitHash = fixedOutfit;
                ap.kits = fixedKits;
                ap.surface.flags = kSurfaceHasDirt | kSurfaceHasWetness | kSurfaceHasSweat | kSurfaceHasBlood |
                                   kSurfaceHasCleanliness;
                ap.surface.cleanliness = 3;
                if (phase == 1) {
                    ap.surface.wetness = 1.0f;
                    ap.surface.wetnessAmount = 1.0f;
                } else if (phase == 2) {
                    ap.surface.dirt = 1.0f;
                    ap.surface.wetness = 0.2f;
                    ap.surface.wetnessAmount = 0.2f;
                } else if (phase == 3) {
                    ap.surface.sweat = 1.0f;
                    ap.surface.dirt = 0.3f;
                } else if (phase == 4) {
                    ap.surface.blood = 0.85f;
                    ap.surface.cleanliness = 0;
                }
                const AppearanceTrigger trig = appearSender.poll(ap, now, appearCfg);
                if (trig != AppearanceTrigger::None) {
                    link.post(encodeAppearancePacket(ap, true));
                    std::printf("fakepeer appearance phase %d (%s): %s\n", phase, appearanceTriggerName(trig),
                                formatAppearanceShort(ap, false).c_str());
                }
            }
        }
        if (hasFixedAppear && scenario != "appearance" && !pausedNow && link.state() == Link::State::Connected) {
            AppearanceState ap;
            ap.model = (fixedOutfit != 0 || !fixedKits.empty()) ? lead : 0;
            ap.outfitHash = fixedOutfit;
            ap.kits = fixedKits;
            if (fixedDirt >= 0.f) ap.surface.dirt = fixedDirt, ap.surface.flags |= kSurfaceHasDirt;
            if (fixedWet >= 0.f)
                ap.surface.wetness = fixedWet, ap.surface.wetnessAmount = fixedWet,
                ap.surface.flags |= kSurfaceHasWetness;
            if (fixedSweat >= 0.f) ap.surface.sweat = fixedSweat, ap.surface.flags |= kSurfaceHasSweat;
            if (fixedBlood >= 0.f) ap.surface.blood = fixedBlood, ap.surface.flags |= kSurfaceHasBlood;
            if (fixedClean >= 0)
                ap.surface.cleanliness = static_cast<uint8_t>(fixedClean), ap.surface.flags |= kSurfaceHasCleanliness;
            if (appearSender.poll(ap, now, appearCfg) != AppearanceTrigger::None) {
                link.post(encodeAppearancePacket(ap, true));
                std::printf("fakepeer fixed appearance sent: %s\n", formatAppearanceShort(ap, false).c_str());
            }
        }
        if (hasFixedVitals && scenario != "vitals" && !pausedNow && link.state() == Link::State::Connected) {
            ArmourZones az{};
            az.cur.fill(-1.f);
            az.max.fill(-1.f);
            if (fixedArmour >= 0) {
                az.cur[0] = static_cast<float>(fixedArmour);
                az.max[0] = 100.f;
            }
            const int hp = fixedHealth >= 0 ? fixedHealth * 2 : 200;
            const float stam = fixedStamina >= 0 ? 44.2f * (fixedStamina / 100.f) : 44.2f;
            const VitalsState vs = makeVitals(now, hp, 200, hp == 0, az, stam, 44.2f, false);
            const auto vd = vitalsSender.sample(vs, now);
            if (vd.sendState) {
                Writer wv;
                encode(vd.state, wv);
                link.send(wv.bytes(), priorityOf(Channel::Combat), 6);
            }
            if (vd.sendEvent) link.post(encodeEvent(VitalsEvent{vd.transition, vd.state}));
        }
        if (scenario == "burst" && link.state() == Link::State::Connected && now - lastBurst >= 5000) {
            lastBurst = now;
            for (int b = 0; b < 15; b++)
                link.post(encodeEvent(NoticeEvent{"diag burst #" + std::to_string(b + 1)}));
        }
        if (link.state() == Link::State::Connected && sync.checkDue(now))
            link.post(encodeEvent(sync.makeCheck(now, buildFakeSync(now))));
        if (!file.empty() && link.state() == Link::State::Connected) {
            const uint32_t t0 = rec.messages.front().localMs;
            while (next < rec.messages.size() && rec.messages[next].localMs - t0 <= now - playStart) {
                std::vector<uint8_t> m = rec.messages[next++].message;
                // Our clock instead of the recording's: the loop then never goes back in time.
                const uint32_t t = playStart + (rec.messages[next - 1].localMs - t0);
                if (m.size() >= 5 && m[0] != static_cast<uint8_t>(Msg::Appearance)) std::memcpy(m.data() + 1, &t, 4);
                sendSample(m);
            }
            if (next >= rec.messages.size() && now - playStart > rec.durationMs() + 2000) {
                next = 0;
                previousPose = 0;
                playStart = now;
            }
        }
        if (stand && !syntheticMotion && link.state() == Link::State::Connected && now - lastStand >= 33) {
            lastStand = now;
            PedState ps;
            ps.timeMs = now;
            ps.pos = standAt;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer w;
            encode(ps, w);
            link.send(w.bytes());
        }
        if (listen && (hours >= 0 || weather) && link.state() == Link::State::Connected && now - lastWorld >= 1000) {
            lastWorld = now;
            WorldState ws;
            ws.timeMs = now;
            const uint32_t mins = static_cast<uint32_t>(hours >= 0 ? hours : 12) * 60 + minutes + (now - started) / 2000;
            ws.hours = static_cast<uint8_t>((mins / 60) % 24);  // a game minute every 2 s, as the game's clock
            ws.minutes = static_cast<uint8_t>(mins % 60);
            ws.weatherPrev = ws.weatherNext = weather;
            Writer w;
            encode(ws, w);
            link.send(w.bytes());
        }
        if (agreeAt && static_cast<int32_t>(now - agreeAt) >= 0) {
            agreeAt = 0;
            if (roles.peerAsked()) roles.ask(now);
        }
        roles.tick(now);
        for (auto& act : roles.actions()) {
            if (act.kind == Roles::Action::Kind::Send) link.post(encodeEvent(act.event));
            else if (act.kind == Roles::Action::Kind::Become) {
                lead = modelOfLead(act.lead);
                std::printf("role: fakepeer is %s now\n", leadText(act.lead, false));
            } else std::printf("role: %s\n", act.text.c_str());
        }
        roles.actions().clear();
        link.tick(now);
        link.flush(now);
        for (auto& o : link.outbox()) {
            if (useSim) simOut.sendTagged(now, o.to, o.data);
            else udp.send(o.to, o.data);
        }
        link.outbox().clear();
        if (useSim) {
            uint64_t tag = 0;
            std::vector<uint8_t> out;
            while (simOut.receiveTagged(now, tag, out)) udp.send(tag, out);
        }
        const SyncReport sr = link.state() == Link::State::Connected ? sync.evaluate(now) : SyncReport{};
        if (traffic.advance(now, link.stats(), 1.f, sr.level) && netlogFp) {
            const std::string row = TrafficLog::csvRow(traffic.latest()) + "\n";
            std::fwrite(row.data(), 1, row.size(), netlogFp);
            std::fflush(netlogFp);
        }
        if (now - lastPrint >= 1000) {
            lastPrint = now;
            const auto& st = link.stats();
            std::printf("[%5.1f s] %s  in %u  out %u  echoed %u  ping %.0f ms  loss %.0f%%  events %u/%u  %s\n",
                        (now - started) / 1000.f, stateName(link.state()), link.received(), link.sent(), echoed,
                        st.rttMs, st.loss * 100, st.eventsIn, st.eventsOut, link.why().c_str());
            if (verbose && traffic.hasLatest()) {
                const auto c = entities.census();
                std::printf("          entities %u hash %016llX\n", unsigned(c.count), static_cast<unsigned long long>(c.hash));
                const TrafficSec& sec = traffic.latest();
                std::printf("          diag/s: ped %u/%u veh %u/%u cbt %u/%u anim %u/%u vit %u/%u ev %u/%u ctrl %u/%u res %u rej %u sync %s%s%s\n",
                            sec.msgOut[static_cast<size_t>(MsgKind::Ped)].count,
                            sec.msgIn[static_cast<size_t>(MsgKind::Ped)].count,
                            sec.msgOut[static_cast<size_t>(MsgKind::Vehicle)].count,
                            sec.msgIn[static_cast<size_t>(MsgKind::Vehicle)].count,
                            sec.msgOut[static_cast<size_t>(MsgKind::Combat)].count,
                            sec.msgIn[static_cast<size_t>(MsgKind::Combat)].count,
                            sec.msgOut[static_cast<size_t>(MsgKind::Animation)].count,
                            sec.msgIn[static_cast<size_t>(MsgKind::Animation)].count,
                            sec.msgOut[static_cast<size_t>(MsgKind::Vitals)].count,
                            sec.msgIn[static_cast<size_t>(MsgKind::Vitals)].count, sec.eventsOutTotal(),
                            sec.eventsInTotal(), sec.ctrlOutTotal(), sec.ctrlInTotal(), sec.resent, sec.rejected,
                            syncLevelName(sr.level, false), sr.reason.empty() ? "" : " - ", sr.reason.c_str());
                if (peerPose != Pose::Off)
                    std::printf("          partner pose: %s\n", poseName(peerPose, false));
                if (peerVitals.valid()) {
                    const VitalsState& pv = peerVitals.current();
                    std::printf("          partner vitals: HP %u/%u (%u%%)  AR %u/%u (%u%%)  ST %.1f/%.1f (%u%%)%s\n",
                                pv.health, pv.healthMax, pv.healthPct(), pv.armour, pv.armourMax, pv.armourPct(),
                                staminaToFloat(pv.stamina), staminaToFloat(pv.staminaMax), pv.staminaPct(),
                                pv.dead() ? "  [DEAD]" : "");
                }
                if (havePeerAppear) {
                    std::printf("          partner look: %s\n", formatAppearanceShort(peerAppear, false).c_str());
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    if (netlogFp) {
        std::fflush(netlogFp);
        std::fclose(netlogFp);
    }
    link.stop();
    for (auto& o : link.outbox()) udp.send(o.to, o.data);  // the Bye
    std::printf("bye\n");
    return 0;
}
