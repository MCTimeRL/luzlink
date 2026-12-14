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
//            --scenario invite (S1.10): with --listen prints an invite code; a guest takes it with --code LZ-...
//            [--only lan|direct|upnp|relay|none] [--wrong-key] [--stun ip:port] [--relay ip:port] [--return-file path]
//            [--beacon-to ip:port] [--find port] [--natpmp ip:port] [--ssdp ip:port]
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
#include "luzlink/comms.h"
#include "luzlink/damage.h"
#include "luzlink/diag.h"
#include "luzlink/downed.h"
#include "luzlink/entities.h"
#include "luzlink/events.h"
#include "luzlink/explosions.h"
#include "luzlink/motion.h"
#include "luzlink/animation.h"
#include "luzlink/population.h"
#include "luzlink/roles.h"
#include "luzlink/robbery.h"
#include "luzlink/economy.h"
#include "luzlink/mission.h"
#include "luzlink/dialogue.h"
#include "luzlink/discord.h"
#include "luzlink/discord_pipe.h"
#include "luzlink/interaction.h"
#include "luzlink/mapui.h"
#include "luzlink/phonetrade.h"
#include "luzlink/shops.h"
#include "luzlink/storycoop.h"
#include "luzlink/presence.h"
#include "luzlink/speech.h"
#include "luzlink/companion.h"
#include "luzlink/resync.h"
#include "luzlink/link.h"
#include "luzlink/recording.h"
#include "luzlink/simnet.h"
#include "luzlink/streaming.h"
#include "luzlink/throwables.h"
#include "luzlink/udp.h"
#include "luzlink/vehdetail.h"
#include "luzlink/vehicles.h"
#include "luzlink/vehowner.h"
#include "luzlink/vitals.h"
#include "luzlink/wanted.h"
#include "luzlink/worldprops.h"
#include "luzlink/worldstate.h"
#include "../tests/story_fixture.h"
#include "luzlink/wire.h"

#include "fakepeer_meet.h"

using namespace luzlink;

namespace {

volatile bool g_quit = false;
BOOL WINAPI onCtrl(DWORD) {
    g_quit = true;
    return TRUE;
}

uint64_t nowUs() {
    static const auto start = std::chrono::steady_clock::now();
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());
}

uint32_t nowMs() { return static_cast<uint32_t>(nowUs() / 1000); }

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
    // S3.4 wanted test flags.
    WantedConfig wantedCfg;
    int wantedFixedStars = -1;
    int wantedCrimeStars = 0;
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
    fakepeer::MeetOptions meetOpt;  // S1.10
    std::string discordPipeName, discordAction = "accept";
    bool discordConnected = false, discordExitOnJoin = false;
    bool explicitEcho = false;
    CompanionConfig compCfg;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const bool more = i + 1 < argc;
        if (a == "play" && more) file = argv[++i];
        else if (a == "echo") { file.clear(); explicitEcho = true; }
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
        else if (a == "--code" && more) meetOpt.code = argv[++i];
        else if (a == "--only" && more) meetOpt.only = argv[++i];
        else if (a == "--wrong-key") meetOpt.wrongKey = true;
        else if (a == "--stun" && more) meetOpt.stun = argv[++i];
        else if (a == "--relay" && more) meetOpt.relay = argv[++i];
        else if (a == "--return-file" && more) meetOpt.returnFile = argv[++i];
        else if (a == "--beacon-to" && more) meetOpt.beaconTo = argv[++i];
        else if (a == "--room" && more) meetOpt.room = argv[++i];  // S1.11
        else if (a == "--dht" && more) meetOpt.dht = argv[++i];
        else if (a == "--friend-secret" && more) meetOpt.friendSecret = argv[++i];  // S1.11b
        else if (a == "--find" && more) meetOpt.find = static_cast<uint16_t>(std::atoi(argv[++i]));
        else if (a == "--natpmp" && more) meetOpt.natpmp = argv[++i];
        else if (a == "--ssdp" && more) meetOpt.ssdp = argv[++i];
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
        else if (a == "--wanted-mode" && more) {
            std::string v = argv[++i];
            for (char& ch : v) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            wantedCfg.mode = v == "off" ? WantedMode::Off : v == "always" ? WantedMode::Always : WantedMode::Proximity;
        }
        else if (a == "--wanted-radius" && more)
            wantedCfg.radiusM = std::clamp(static_cast<float>(std::atof(argv[++i])), kMinWantedRadiusM, kMaxWantedRadiusM);
        else if (a == "--wanted-stars" && more) wantedFixedStars = std::clamp(std::atoi(argv[++i]), 0, 6);
        else if (a == "--wanted-crime" && more) wantedCrimeStars = std::clamp(std::atoi(argv[++i]), 1, 6);
        else if (a == "--discord-pipe" && more) discordPipeName = argv[++i];
        else if (a == "--discord-action" && more) discordAction = argv[++i];
        else if (a == "--discord-connected") discordConnected = true;
        else if (a == "--discord-exit-on-join") discordExitOnJoin = true;
        else if (a == "--leash" && more) compCfg.leashM = std::clamp(static_cast<float>(std::atof(argv[++i])), 5.f, 150.f);
        else if (a == "--assist-combat") compCfg.assistCombat = true;
        else if (a == "--verbose") verbose = true;
        else {
            std::printf("usage: fakepeer [echo | play <file.lzlg>] [--host ip] [--port n] [--side m] [--delay ms] "
                        "[--as-version 0.6.0] [--as-build N] [--as-hook 1.0.1] [--lead lucia|jason] [--mods \"A 1.0,B 2\"] "
                        "[--net perfect|lan|dsl|far|poor] [--lag ms] [--jitter ms] [--loss pct] [--dup pct] "
                        "[--blackout every:for] [--seed n] [--scenario companion|stress|echo|resync|story|storycoop|presence|speech|gesture|circle|drive|shoot|burst|desync|vitals|appearance|entity|entities|crowd|takeover|convoy|handoff|chat|wanted|traffic|traffic_split|doors|pickups|explosion|wildlife|worldstate|far|far_cycle|passenger|veh_damage|veh_types|personal|carjack|combat|damage|melee|invite|downed|reload|robbery|economy|property|inventory|shops|mission|dialogue|story_save] [--leash m] [--assist-combat] "
                        "[--code LZ-...] [--only lan|direct|upnp|relay|none] [--wrong-key] [--stun ip:port] [--relay ip:port] "
                        "[--return-file path] [--beacon-to ip:port] [--find port] [--natpmp ip:port] [--ssdp ip:port] "
                        "[--desync pos|weather|role|entity] [--health 0..100] [--armour 0..100] [--stamina 0..100] "
                        "[--outfit 0xH] [--kit 0xH[:0xV]] [--dirt 0..1] [--wet 0..1] [--sweat 0..1] [--blood 0..1] [--cleanliness 0..3] "
                        "[--wanted-mode off|proximity|always] [--wanted-radius m] [--wanted-stars 0..6] [--wanted-crime 1..6] "
                        "[--netlog file.csv] [--verbose] [--seconds n] [--listen]\n");
            return 2;
        }
    }
    setvbuf(stdout, nullptr, _IONBF, 0);
    SetConsoleCtrlHandler(onCtrl, TRUE);

    // S13: offline Discord Named-Pipe IPC scenario (tests HANDSHAKE/READY/SUBSCRIBE/SET_ACTIVITY/Ask-to-Join/ACTIVITY_JOIN/Clear).
    if (scenario == "discord") {
        DiscordConfig cfg;
        cfg.enabled = true;
        cfg.allowJoin = true;
        cfg.autoAcceptFriends = (discordAction == "auto");
        cfg.showCharacter = true;
        cfg.showActivity = true;
        cfg.statusDisplay = 1;
        cfg.german = true;

        std::string inviteCode = meetOpt.code;
        if (inviteCode.empty()) {
            Invite inv;
            for (size_t i = 0; i < inv.fp.size(); ++i) inv.fp[i] = static_cast<uint8_t>(0x41u + i);
            inv.port = port;
            CodeAddr ca;
            ca.kind = PathKind::Lan;
            ca.ip = 0x7F000001u;
            ca.port = port;
            inv.addrs.push_back(ca);
            inviteCode = encodeInvite(inv);
        }

        DiscordController ctrl;
        ctrl.configure(cfg);
        DiscordPipe pipe;
        const std::wstring wPipe(discordPipeName.begin(), discordPipeName.end());
        const uint32_t tStart = nowMs();
        const uint32_t limitMs = seconds > 0 ? seconds * 1000u : 8000u;
        const uint32_t pid = static_cast<uint32_t>(GetCurrentProcessId());
        bool joinedExit = false;

        DiscordSnapshot snap;
        snap.inSession = true;
        snap.waiting = !discordConnected;
        snap.connected = discordConnected;
        snap.myRole = 2;  // Jason Duval
        snap.peerRole = 1;
        snap.inviteCode = inviteCode;
        snap.sessionSalt = "fakepeer-s13-session";
        snap.startUnixSec = 1797142677;
        if (discordConnected) {
            snap.wantedStars = 3;
            snap.sameVehicle = true;
        }

        std::printf("DISCORD_INVITE %s\n", inviteCode.c_str());
        while (!g_quit && !joinedExit && static_cast<uint32_t>(nowMs() - tStart) < limitMs) {
            const uint32_t now = nowMs();
            if (!pipe.isOpen() && ctrl.shouldReconnect(now)) {
                int idx = -1;
                if (pipe.connect(wPipe, idx)) {
                    ctrl.onPipeConnected(idx, now);
                    std::printf("DISCORD_CONNECTED pipe=%d\n", idx);
                } else {
                    ctrl.onPipeDisconnected(now);
                }
            }
            if (pipe.isOpen()) {
                for (int k = 0; k < 16 && pipe.isOpen(); ++k) {
                    DiscordOp inOp = DiscordOp::Frame;
                    std::string inJson;
                    bool broken = false;
                    if (pipe.pollFrame(inOp, inJson, broken)) {
                        ctrl.onInboundFrame(inOp, inJson, now);
                    } else {
                        if (broken) ctrl.onPipeDisconnected(now);
                        break;
                    }
                }
                if (discordAction == "accept" || discordAction == "decline") {
                    while (!ctrl.pendingRequests().empty()) {
                        const std::string uid = ctrl.pendingRequests().front().userId;
                        ctrl.respondJoinRequest(uid, discordAction == "accept");
                    }
                }
                ctrl.tick(snap, pid, now);
                for (const auto& f : ctrl.takeOutbound()) {
                    if (!pipe.writeFrame(f.op, f.json)) {
                        ctrl.onPipeDisconnected(now);
                        break;
                    }
                }
                for (const auto& code : ctrl.takeAutoJoins()) {
                    std::printf("DISCORD_AUTO_JOIN %s\n", code.c_str());
                    if (discordExitOnJoin) joinedExit = true;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if (pipe.isOpen()) {
            ctrl.requestClear(pid);
            for (const auto& f : ctrl.takeOutbound()) (void)pipe.writeFrame(f.op, f.json);
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            pipe.close();
        }
        const DiscordStats st = ctrl.stats();
        std::printf("DISCORD_SUMMARY ready=%d sent=%u req=%u acc=%u dec=%u joins=%u badsec=%u err=%u\n",
                    st.ready ? 1 : 0, st.activitiesSent, st.joinRequestsIn, st.joinAccepted, st.joinDeclined,
                    st.joinsReceived, st.invalidSecrets, st.errorsIn);
        return st.ready ? 0 : 1;
    }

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
    const bool meeting = scenario == "invite";
    const bool byCode = meeting && !listen && (!meetOpt.code.empty() || !meetOpt.room.empty() || !meetOpt.friendSecret.empty());
    Addr game = listen || byCode ? 0 : resolve(host, port);
    if (meeting && !listen && meetOpt.find) game = fakepeer::Meet::find(meetOpt.find, 10000);
    if (!listen && !byCode && !game) {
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
    fakepeer::Meet meet;
    PlayerId fakeFriendId{};  // S1.11
    crypto::random(fakeFriendId.data(), fakeFriendId.size());
    if (meeting && listen) {
        if (!meet.startHost(meetOpt, link, me, udp.port(), tInit)) {
            std::printf("could not set up the invitation\n");
            return 1;
        }
    } else if (byCode) {
        if (!meet.startGuest(meetOpt, link, me, udp.port(), tInit)) return 1;
    } else {
        link.start(listen ? Link::Role::Host : Link::Role::Guest, game, me, tInit);
    }
    SimNet simIn(simProf, simSeed ? simSeed : 1u);
    SimNet simOut(simProf, (simSeed ^ 0x9E3779B9u) ? (simSeed ^ 0x9E3779B9u) : 2u);
    if (blackoutEverySec && blackoutForSec) {
        simIn.setBlackout(blackoutEverySec * 1000, blackoutForSec * 1000, tInit);
        simOut.setBlackout(blackoutEverySec * 1000, blackoutForSec * 1000, tInit);
    }
    const bool companionDriver = (scenario == "companion_driver");
    const bool resyncScenario = (scenario == "resync");
    const bool interactionScenario = (scenario == "interaction");
    const bool mapuiScenario = (scenario == "mapui");
    const bool phoneTradeScenario = (scenario == "phonetrade");
    const bool companionMode = scenario == "companion" || scenario == "stress" || (scenario.empty() && file.empty() && !stand && !explicitEcho);
    if (scenario == "echo") explicitEcho = true;
    const char* modeLabel = !scenario.empty() ? scenario.c_str() : stand ? "stand" : !file.empty() ? "play" : explicitEcho ? "echo" : "companion";
    std::printf("fakepeer %s, %s", listen ? ("listening on port " + std::to_string(udp.port())).c_str()
                                          : byCode ? "calling by invite code" : ("calling " + addrText(game)).c_str(),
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
    // --scenario stress: the crowd around the guest, oldest first.
    struct StressItem {
        NetId id = 0;
        EntityFrame frame;
    };
    std::deque<StressItem> stress;
    uint32_t stressAt = 0;
    int stressMade = 0;
    // S10: chat and the shared waypoint (--scenario chat; incoming events are shown in every scenario).
    CommsChannel comms;
    const bool chatDemo = scenario == "chat";
    uint32_t chatStart = 0, chatStatsAt = 0;
    int chatStep = 0;
    std::string chatReply;
    auto chatSay = [&](const std::string& text, uint32_t at) {
        CommsEvent out;
        const ChatResult r = comms.say(text, "fakepeer", at, out);
        if (r == ChatResult::Ok) {
            link.post(encodeEvent(out));
            std::printf("chat -> %s\n", out.text.c_str());
        }
        return r;
    };
    auto sendWaypoint = [&](CommsKind kind, Vec3 pos, uint32_t at) {
        CommsEvent out;
        out.kind = kind;
        out.pos = pos;
        comms.stamp(out, at);
        link.post(encodeEvent(out));
        if (kind == CommsKind::WaypointSet) std::printf("waypoint -> set %.0f %.0f %.0f\n", pos.x, pos.y, pos.z);
        else std::printf("waypoint -> clear\n");
    };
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
                                 scenario == "shoot" || scenario == "vitals" || scenario == "appearance" ||
                                 scenario == "combat";
    const bool entityDemo = scenario == "entity" || scenario == "entities" || scenario == "crowd" ||
                            scenario == "convoy" || scenario == "traffic";
    bool convoyUpdated = false;
    bool handoffTriedMission = false;
    EntityConfig entityCfg;
    entityCfg.handoffHoldMs = 1000;  // responsive 1 s hold for fast loopback tests
    PopulationController popCtrl;
    PopulationConfig popCfg;
    popCfg.holdEnterMs = 600;
    popCfg.holdLeaveMs = 900;
    popCtrl.configure(popCfg);
    popCtrl.reset(listen);
    std::vector<NetId> trafficAmbientIds;
    NetId trafficPromoCar = 0;
    bool trafficSeen = scenario == "traffic" || scenario == "traffic_split";
    PopulationMode lastPopPrinted = PopulationMode::Off;
    WantedSync wantedSync(listen);
    uint8_t wantedLocalStars = 0;
    uint32_t wantedTickAt = 0;
    bool wantedCrimeDone = false;
    bool wantedSeen = scenario == "wanted" || wantedFixedStars >= 0 || wantedCrimeStars > 0;
    WorldPropSync worldPropSync(listen);
    WorldPropConfig worldPropCfg;
    bool worldPropSeen = scenario == "doors" || scenario == "pickups";
    uint32_t worldPropTickAt = 0;
    int worldPropStep = 0;
    NetId demoPickupId = 0;
    NetId demoBreakPropId = 0;
    bool demoPickupDupSent = false;
    // S3.7 explosion & fire state.
    ExplosionSync explSync;
    ExplosionConfig explCfg;
    bool explSeen = scenario == "explosion";
    uint32_t explTickAt = 0;
    int explStep = 0;
    Vec3 lastRemoteExplPos{};
    // S5.2-S5.4 combat: our scripted throws and the partner's as they arrive.
    ThrowSender throwSender;
    ThrowReceiver throwReceiver;
    int combatCycle = -1, combatStep = 0, combatToken = 0;
    size_t throwRemoteShown = 0;
    CombatState peerCombat{};
    bool havePeerCombat = false;
    // S3.8 wildlife state.
    bool wildlifeSeen = scenario == "wildlife";
    std::vector<NetId> wildlifeIds;
    uint32_t wildlifeTickAt = 0;
    // S3.9 runtime world state.
    StorySession story;
    uint32_t storyStart=0;
    bool storyReady=false;
    WorldStateSync worldStateSync;
    WorldStateConfig worldStateCfg;
    bool worldStateSeen = scenario == "worldstate";
    uint32_t worldStateTickAt = 0;
    int worldStateStep = 0;
    // S3.10 streaming & distance hysteresis.
    StreamingController streamCtrl;
    StreamingConfig streamCfg;
    streamCfg.hideHoldMs = 1000;        // responsive 1 s hold for loopback tests
    streamCfg.farSendMs = 500;          // 2 Hz in loopback for deterministic CSV counts
    streamCfg.collisionTimeoutMs = 900; // fast fallback timeout
    streamCtrl.configure(streamCfg);
    bool streamSeen = scenario == "far" || scenario == "far_cycle";
    uint32_t streamTickAt = 0;
    uint32_t streamInStartAt = 0;
    // S4.2 / S4.3 passenger boarding, driver protection, drive-by & cooperative driver swap.
    VehicleSync vehSync;
    bool vehSeen = scenario == "passenger";
    NetId passCarId = 0, towedId = 0;
    bool sawAnchor = false, sawDetach = false;
    RadioSync passRadio;
    int8_t passLocalSeat = kSeatNone;
    int8_t passPeerSeat = kSeatNone;
    int passStep = 0;
    uint32_t passStepAt = 0;
    uint32_t passTickAt = 0;
    uint16_t passShots = 0;
    bool passDrvProtSeen = false;
    bool passSeatGranted = false;
    bool passSwapAsked = false;
    bool passOwnershipAsked = false;
    // S4.4 / S4.5 / S4.6 / S4.7 vehicle details, bidirectional damage, lights/horn & multi-type profiles.
    VehicleDetailSync vehDetSync;
    VehicleDetailConfig vehDetCfg;
    vehDetCfg.detailMinMs = 150;
    vehDetCfg.detailHeartbeatMs = 500;
    vehDetCfg.echoSuppressMs = 300;
    vehDetSync.configure(vehDetCfg);
    bool vehDetSeen = scenario == "veh_damage" || scenario == "veh_types";
    NetId vdCarId = 0;
    NetId vdBoatId = 0, vdHeliId = 0, vdPlaneId = 0;
    uint32_t vdTickAt = 0;
    bool vdLookUpdated = false;
    bool vdGuestDamaged = false;
    bool vdTypesGotBoat = false, vdTypesGotHeli = false, vdTypesGotPlane = false;
    // S4.9 / S4.10 personal vehicle bring-along, access control & NPC carjacking state.
    VehOwnerSync vehOwnSync;
    bool vehOwnSeen = scenario == "personal" || scenario == "carjack";
    NetId voCarId = 0;
    NetId voDriverId = 0;
    uint32_t voTickAt = 0;
    uint32_t voStepAt = 0;
    int voStep = 0;
    bool voDriverEjected = false;
    bool voDriverFleeingSeen = false;
    // S5.5 / S5.6 / S5.7 / S5.9 combat damage & melee sync state.
    CombatSync dmgSync;
    bool dmgSeen = scenario == "damage" || scenario == "melee";
    NetId dmgNpcId = 0;
    int dmgNpcHp = 100;
    bool dmgNpcKilled = false;
    int dmgHostHp = 200;
    ArmourZones dmgHostArmour{};
    dmgHostArmour.cur.fill(-1.f);
    dmgHostArmour.max.fill(-1.f);
    dmgHostArmour.cur[1] = 50.f;
    dmgHostArmour.max[1] = 100.f;
    uint32_t dmgTickAt = 0;
    uint32_t dmgStepAt = 0;
    int dmgStep = 0;
    uint16_t dmgSwingSeq = 0;
    bool dmgHostEnabledFF = false;
    // S5.8 / S5.10 downed/revive/co-op respawn & reload sync state.
    DownedSync downSync;
    {
        DownedConfig dwCfg;
        dwCfg.bleedoutMs = 15000;
        dwCfg.reviveHoldMs = 1000;
        dwCfg.graceMs = 500;
        dwCfg.giveUpHoldMs = 800;
        downSync.configure(dwCfg);
    }
    bool downSeen = scenario == "downed" || scenario == "reload";
    uint32_t downTickAt = 0;
    uint32_t downStepAt = 0;
    int downStep = 0;
    bool prevPeerReloading = false;
    // S6.1-S6.5 co-op store robbery, hostages, 50/50 loot split & hideout escape state.
    RobberySync robSync(listen);
    {
        RobberyConfig rCfg;
        rCfg.emptyDurationMs = 1200;
        rCfg.hideoutClearHoldMs = 900;
        robSync.configure(rCfg);
    }
    bool robSeen = scenario == "robbery";
    uint32_t robTickAt = 0;
    uint32_t robStepAt = 0;
    int robStep = 0;
    bool robHideCleared = false;
    EconomySync econSync(listen);
    MissionSync missionSync(listen);
    bool missionSeen = scenario == "mission" || scenario == "story_save";
    DialogueSync dlgSync(listen);
    bool dlgSeen = scenario == "dialogue";
    uint32_t dlgTickAt = 0;
    uint32_t dlgStepAt = 0;
    int dlgStep = 0;
    uint32_t missionTickAt = 0;
    uint32_t missionStepAt = 0;
    int missionStep = 0;
    bool econSeen = scenario == "economy" || scenario == "property" || scenario == "inventory";
    uint32_t econTickAt = 0;
    uint32_t econStepAt = 0;
    int econStep = 0;
    // S7.2 / S7.4 / S7.5 / S7.6 shops, weapon attachments, workshops, cooperative sleep & 4-slot garage state.
    ShopSync shopSync(listen);
    bool shopSeen = scenario == "shops";
    uint32_t shopTickAt = 0;
    uint32_t shopStepAt = 0;
    int shopStep = 0;
    // S8.1*/S8.4*/S8.7/S8.8/S8.9 story co-op scenario state.
    StoryCoopSync storyCoopSync(listen);
    bool storyCoopSeen = scenario == "storycoop";
    uint32_t storyCoopTickAt = 0;
    uint32_t storyCoopStepAt = 0;
    int storyCoopStep = 0;
    bool storyCoopGuestSkipSent = false;
    bool storyCoopGuestToggledSpec = false;
    // S9.2 / S9.3 interiors, portal-tracker refresh & parallel side activities scenario state.
    PresenceSync presenceSync;
    bool presenceSeen = scenario == "presence";
    uint32_t presenceTickAt = 0;
    uint32_t presenceStepAt = 0;
    int presenceStep = 0;
    bool presenceGuestRepliedInvite = false;
    bool presenceSameInteriorSeen = false;
    bool presenceParallelSeen = false;
    uint32_t presencePinsObserved = 0;
    uint32_t presenceUnpinsObserved = 0;
    uint32_t presencePortalRefreshesObserved = 0;
    // S2.8: ambient speech sync on Ev::Speech (12) — dedup ring, rate limit & 35 m hearing filter.
    SpeechSync speechSync;
    {
        SpeechConfig spCfg;
        spCfg.enabled = true;
        spCfg.maxRangeM = 35.f;
        spCfg.minSendGapMs = 600;
        spCfg.minRecvGapMs = 300;
        speechSync.configure(spCfg);
    }
    bool speechSeen = scenario == "speech";
    uint32_t speechTickAt = 0;
    uint32_t speechStepAt = 0;
    int speechStep = 0;
    Vec3 speechLocalPos{100.f, 200.f, 30.f};
    // S12.4* autonomous companion brain (new default mode when no explicit --scenario / echo / play / --stand).
    CompanionBrain companion;
    InteractionContextResolver interactionCtrl;
    uint32_t intStart = 0, intTickAt = 0;
    int intStep = 0;
    MapUiEngine mapUiCtrl;
    uint32_t mapUiStart = 0, mapUiTickAt = 0;
    int mapUiStep = 0;
    bool mapUiLocalWpActive = false;
    Vec3 mapUiLocalWpPos{};
    bool mapUiSameVeh = false;
    Vec3 mapUiPeerPos{100.f, 200.f, 30.f};
    PhoneTradeEngine phoneTradeCtrl;
    phoneTradeCtrl.reset(listen ? 0x51500001ull : 0x51500002ull);
    uint32_t phoneTradeStart = 0, phoneTradeTickAt = 0;
    int phoneTradeStep = 0;
    std::vector<uint8_t> phoneTradeDupPkt;
    companion.configure(compCfg);
    uint32_t compTickAt = 0;
    uint32_t compDriverStart = 0;
    uint32_t compDriverTickAt = 0;
    int compDriverStep = 0;
    NetId compDriverVehId = 0;
    bool compDriverRevived = false;
    bool compDriverGranted = false;
    bool compDriverReleased = false;
    // S12.6* automatic desync self-healing on Ev::Resync (26).
    ResyncController resyncCtrl;
    bool resyncSeen = resyncScenario;
    uint32_t resyncTickAt = 0;
    uint32_t resyncStart = 0;
    int resyncStep = 0;
    NetId resyncCar1 = 0, resyncCar2 = 0;
    bool resyncHealedOk = false;
    if (resyncScenario) weather = listen ? 0x97AA0A79u : 0xDEADBEEFu;
    bool pausedNow = false;
    while (!g_quit && (!seconds || nowMs() - started < seconds * 1000)) {
        const uint32_t now = nowMs();
        Addr from;
        std::vector<uint8_t> pkt;
        while (udp.receive(from, pkt)) {
            const uint64_t rxUs = nowUs();
            const uint32_t rxMs = static_cast<uint32_t>(rxUs / 1000);
            // --drop: 20 s on, 20 s off, so the rate is seen to fall and to come back.
            if (dropPct && (rxMs - started) / 20000 % 2 == 0 && static_cast<int>(rand() % 100) < dropPct) continue;
            if (meeting && meet.onPacket(from, pkt.data(), pkt.size(), rxMs, link)) continue;
            if (useSim) simIn.sendTagged(rxMs, from, pkt);
            else link.onPacket(from, pkt.data(), pkt.size(), rxMs, rxUs);
        }
        if (!useSim && link.needsImmediateFlush()) {
            const uint64_t fUs = nowUs();
            link.flush(static_cast<uint32_t>(fUs / 1000), fUs);
            for (auto& o : link.outbox()) udp.send(o.to, o.data);
            link.outbox().clear();
        }
        if (useSim) {
            uint64_t tag = 0;
            while (simIn.receiveTagged(now, tag, pkt)) link.onPacket(tag, pkt.data(), pkt.size(), now, nowUs());
        }
        // Reset before the first delivery, including a Create in the confirming packet.
        if (link.generation() != gen) {
            entities = EntitySync(listen);
            entityPacer.reset();
            demoIds.clear();
            askedForCar = false;
            convoyUpdated = false;
            handoffTriedMission = false;
            havePeerPos = false;
            haveAnchor = stand;
            anchor = standAt;
            popCtrl.reset(listen);
            trafficAmbientIds.clear();
            trafficPromoCar = 0;
            lastPopPrinted = PopulationMode::Off;
            wantedSync.reset(listen, now);
            wantedLocalStars = 0;
            wantedTickAt = 0;
            wantedCrimeDone = false;
            worldPropSync.reset(listen, false);
            worldPropTickAt = 0;
            worldPropStep = 0;
            demoPickupId = 0;
            demoBreakPropId = 0;
            demoPickupDupSent = false;
            explSync.configure(explCfg);
            explSync.reset(listen);
            explTickAt = 0;
            explStep = 0;
            wildlifeIds.clear();
            wildlifeTickAt = 0;
            story.start(listen);
            storyStart=now;
            storyReady=false;
            if (listen && scenario=="story") story.offer(storyFixture(),now);
            worldStateSync.configure(worldStateCfg);
            worldStateSync.reset(listen);
            if (!listen) worldStateSync.setLocalStoryDigest(0x57000099ull);
            vehSync.reset(now);
            passCarId = towedId = 0;
            sawAnchor = sawDetach = false;
            passRadio = {};
            passLocalSeat = listen ? kSeatDriver : kSeatNone;
            passPeerSeat = kSeatNone;
            passStep = 0;
            vehDetSync.reset();
            vehDetSync.configure(vehDetCfg);
            vdCarId = vdBoatId = vdHeliId = vdPlaneId = 0;
            vdTickAt = 0;
            vdLookUpdated = false;
            vdGuestDamaged = false;
            vdTypesGotBoat = vdTypesGotHeli = vdTypesGotPlane = false;
            vehOwnSync.reset(now);
            voCarId = 0;
            voDriverId = 0;
            voTickAt = 0;
            voStepAt = now;
            voStep = 0;
            voDriverEjected = false;
            voDriverFleeingSeen = false;
            dmgSync.reset(listen, now);
            dmgSync.onConnected(listen, now);
            dmgNpcId = 0;
            dmgNpcHp = 100;
            dmgNpcKilled = false;
            dmgHostHp = 200;
            dmgHostArmour.cur.fill(-1.f);
            dmgHostArmour.max.fill(-1.f);
            dmgHostArmour.cur[1] = 50.f;
            dmgHostArmour.max[1] = 100.f;
            dmgTickAt = 0;
            dmgStepAt = now;
            dmgStep = 0;
            dmgSwingSeq = 0;
            dmgHostEnabledFF = false;
            downSync.reset(listen, now);
            downTickAt = 0;
            downStepAt = now;
            downStep = 0;
            prevPeerReloading = false;
            robSync.reset(listen, now);
            robTickAt = 0;
            robStepAt = now;
            robStep = 0;
            robHideCleared = false;
            econSync.reset(listen, now);
            if (listen) {
                econSync.setLocalCash(10000);
                econSync.addLocalItem(ItemKind::Medkit, 0, 5);
                econSync.addLocalItem(ItemKind::Snack, 0, 4);
            } else {
                econSync.loadProfile(CoopProfile::makeStarter("guest", 2500));
            }
            econTickAt = 0;
            econStepAt = now;
            econStep = 0;
            missionSync.reset(listen, now);
            dlgSync.reset(listen, now);
            dlgTickAt = 0;
            dlgStepAt = now;
            dlgStep = 0;
            missionTickAt = 0;
            missionStepAt = now;
            missionStep = 0;
            shopSync.reset(listen, now);
            shopTickAt = 0;
            shopStepAt = now;
            shopStep = 0;
            storyCoopSync.reset(listen, now);
            storyCoopTickAt = 0;
            storyCoopStepAt = now;
            storyCoopStep = 0;
            storyCoopGuestSkipSent = false;
            storyCoopGuestToggledSpec = false;
            presenceSync.reset(now);
            presenceTickAt = 0;
            presenceStepAt = now;
            presenceStep = 0;
            presenceGuestRepliedInvite = false;
            presenceSameInteriorSeen = false;
            presenceParallelSeen = false;
            presencePinsObserved = 0;
            presenceUnpinsObserved = 0;
            presencePortalRefreshesObserved = 0;
            speechSync.reset();
            speechTickAt = 0;
            speechStepAt = now;
            speechStep = 0;
            speechLocalPos = Vec3{100.f, 200.f, 30.f};
            companion.reset();
            compTickAt = 0;
            compDriverStart = now;
            compDriverTickAt = 0;
            compDriverStep = 0;
            compDriverVehId = 0;
            compDriverRevived = false;
            compDriverGranted = false;
            compDriverReleased = false;
            resyncCtrl.reset(now);
            resyncTickAt = 0;
            resyncStart = now;
            resyncStep = 0;
            resyncCar1 = resyncCar2 = 0;
            resyncHealedOk = false;
            if (resyncScenario) weather = listen ? 0x97AA0A79u : 0xDEADBEEFu;
            passStepAt = now;
            passTickAt = 0;
            passShots = 0;
            passDrvProtSeen = false;
            passSeatGranted = false;
            passSwapAsked = false;
            passOwnershipAsked = false;
            worldStateTickAt = 0;
            worldStateStep = 0;
            streamCtrl.configure(streamCfg);
            streamCtrl.reset();
            streamTickAt = 0;
            streamInStartAt = 0;
            comms.newPeer();
            chatStart = 0;
            chatStep = 0;
            chatReply.clear();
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
                if (scenario=="story" && story.receive(d.data,now)) {
                    if (!listen && story.view().phase==StoryPhase::Offered) story.accept(now);
                    if (eventKind(d.data)==uint8_t(Ev::Cutscene))
                        std::printf("story switch %s\n",story.view().switching ? "begin" : "end");
                    continue;
                }
                // Events: the channel test is sent back as it came; the rest is shown.
                ProbeEvent probe;
                ProfileEvent prof;
                NoticeEvent note;
                RoleEvent role;
                PauseEvent pause;
                SyncCheckEvent syncEv;
                VitalsEvent vitalsEv;
                SpeechEvent speech;
                if (scenario != "speech" && decodeEvent(d.data, speech)) {  // S2.8: said back, so the puppet says what you said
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
                {
                    WantedEvent we;
                    if (decodeEvent(d.data, we)) {
                        wantedSeen = true;
                        const bool ok = wantedSync.onEvent(we, now, wantedCfg);
                        if (verbose || scenario == "wanted")
                            std::printf("wanted event op=%u stars=%u flags=0x%02X mode=%u rad=%u seq=%u ok=%d\n",
                                        unsigned(we.op), unsigned(we.stars), unsigned(we.flags), unsigned(we.mode),
                                        unsigned(we.radiusM), we.seq, ok ? 1 : 0);
                        continue;
                    }
                }
                {
                    WorldPropEvent wpe;
                    if (decodeEvent(d.data, wpe)) {
                        worldPropSeen = true;
                        PickupMeta pm;
                        const PickupMeta* pmPtr = nullptr;
                        if (wpe.op == WorldPropOp::PickupClaim) {
                            const auto* s = entities.find(wpe.claim.netId);
                            if (s && s->mine && s->desc.kind == Thing::Pickup) {
                                pm.owned = true;
                                pm.kind = PickupKind::Health;
                                pm.itemHash = static_cast<uint32_t>(s->desc.model & 0xFFFFFFFFull);
                                pm.amount = 50;
                                pm.pos = s->frame.pos;
                            }
                            pmPtr = &pm;
                        }
                        const bool ok = worldPropSync.onEvent(wpe, now, worldPropCfg, pmPtr);
                        if (verbose || scenario == "doors" || scenario == "pickups")
                            std::printf("worldprop event op=%u ok=%d\n", unsigned(wpe.op), ok ? 1 : 0);
                        continue;
                    }
                }
                {
                    ProjectileExplosionEvent pe;
                    if (decodeEvent(d.data, pe)) {
                        explSeen = true;
                        ExplosionApply ea{};
                        ActiveFire fs{};
                        FireStopCommand fst{};
                        EntityFireApply efa{};
                        const bool ok = explSync.onRemoteEvent(pe, now, listen, &ea, &fs, &fst, &efa);
                        if (ok && ea.valid) lastRemoteExplPos = ea.pos;
                        if (verbose || scenario == "explosion") {
                            std::printf("explosion event sub=%u id=%u ok=%d dmg=%.2f wanted=%d fireId=%u\n",
                                        unsigned(pe.sub), pe.eventId, ok ? 1 : 0, ea.effectiveDamageScale,
                                        ea.reportCrimeToWanted ? 1 : 0, unsigned(pe.fireId));
                        }
                        continue;
                    }
                }
                {
                    ThrowEvent te;
                    if (decodeEvent(d.data, te)) {
                        const bool ok = throwReceiver.onEvent(te, now);
                        if (verbose || scenario == "combat")
                            std::printf("throw event sub=%u id=%u state=%u est=%u weapon=0x%08X ok=%d pos=%.1f,%.1f,%.1f\n",
                                        unsigned(te.sub), unsigned(te.throwId), unsigned(te.state),
                                        te.estimated ? 1u : 0u, unsigned(te.weapon), ok ? 1 : 0, te.pos.x, te.pos.y,
                                        te.pos.z);
                        continue;
                    }
                }
                {
                    WorldStateEvent wse;
                    if (decodeEvent(d.data, wse)) {
                        worldStateSeen = true;
                        if (listen && wse.action == WorldStateAction::AckRequest) {
                            WorldStateEvent snap{};
                            if (worldStateSync.buildHostSnapshot(snap)) link.post(encodeEvent(snap));
                        } else if (!listen) {
                            // Record synthetic guest baseline before applying host overrides.
                            for (const auto& ipl : wse.ipls) {
                                if (!worldStateSync.hasGuestIplBaseline(ipl.hash))
                                    worldStateSync.recordGuestIplBaseline(ipl.hash, !ipl.active);
                            }
                            for (const auto& s : wse.interiorSets) {
                                if (!worldStateSync.hasGuestSetBaseline(s.anchorPos, s.setHash))
                                    worldStateSync.recordGuestSetBaseline(s, !s.active);
                            }
                            WorldStateApplyOps ops{};
                            const bool ok = worldStateSync.onRemoteEvent(wse, ops);
                            if (verbose || scenario == "worldstate") {
                                std::printf("worldstate event act=%u ep=%u seq=%u ok=%d reqIpl=%zu remIpl=%zu actSet=%zu "
                                            "deactSet=%zu\n",
                                            unsigned(wse.action), wse.epoch, wse.seq, ok ? 1 : 0,
                                            ops.requestIpls.size(), ops.removeIpls.size(), ops.activateSets.size(),
                                            ops.deactivateSets.size());
                            }
                        }
                        continue;
                    }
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
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Friend)) {  // S1.11: as rooms.cpp does
                    FriendEvent fe;
                    if (decodeEvent(d.data, fe)) {
                        if (fe.op == FriendEvent::Hello && listen) {
                            FriendEvent s;
                            s.op = FriendEvent::Secret;
                            s.id = fakeFriendId;
                            crypto::random(s.secret.data(), s.secret.size());
                            link.post(encodeEvent(s));
                            std::printf("friend: hello from %s, secret sent\n", fe.name.c_str());
                        } else if (fe.op == FriendEvent::Hello) {
                            std::printf("friend: hello from %s\n", fe.name.c_str());
                        } else if (fe.op == FriendEvent::Secret && !listen) {
                            std::printf("friend: secret received\n");
                        }
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::VehicleAction)) {
                    RadioEvent tune;
                    if (decodeEvent(d.data, tune) && passRadio.receive(tune, now))
                        std::printf("radio: car=%u station=%u\n", unsigned(tune.car), unsigned(tune.station));
                    VehicleActionEvent va;
                    if (decodeEvent(d.data, va)) {
                        vehSeen = true;
                        VehicleSnapshot vsnap;
                        const auto* ent = entities.find(va.netId);
                        if (ent && ent->desc.kind == Thing::Vehicle) {
                            vsnap.known = true;
                            vsnap.mine = ent->mine;
                            vsnap.pinned = ent->pinned;
                            vsnap.maxPassengers = 3;
                            vsnap.occupiedMask = ent->frame.seats;
                            vsnap.localSeat = passLocalSeat;
                            vsnap.peerSeat = passPeerSeat;
                            if (passLocalSeat >= kSeatDriver) vsnap.occupiedMask |= seatBit(passLocalSeat);
                            if (passPeerSeat >= kSeatDriver) vsnap.occupiedMask |= seatBit(passPeerSeat);
                        }
                        vehSync.onEvent(va, vsnap, now);
                        if (companionMode) {
                            CompanionOutput cout;
                            companion.onVehicleAction(va, now, cout);
                            for (const auto& outVa : cout.vehicleActions) link.post(encodeEvent(outVa));
                        } else if (companionDriver && va.kind == VehicleActionKind::SeatClaim &&
                                   va.netId == compDriverVehId && compDriverVehId != 0) {
                            VehicleActionEvent gr;
                            gr.kind = VehicleActionKind::SeatGrant;
                            gr.netId = compDriverVehId;
                            gr.seq = va.seq;
                            gr.seat = 0;
                            link.post(encodeEvent(gr));
                            compDriverGranted = true;
                        } else if (companionDriver && va.kind == VehicleActionKind::SeatRelease &&
                                   va.netId == compDriverVehId) {
                            compDriverReleased = true;
                        }
                        std::printf("vehicle: rx %s veh=%u seq=%u seat=%d alt=%d reason=%s\n",
                                    vehicleActionKindName(va.kind), unsigned(va.netId), va.seq, int(va.seat),
                                    int(va.altSeat), seatDenyReasonName(va.reason));
                    } else {
                        VehicleDetailAction da;
                        if (decodeEvent(d.data, da)) {
                            vehDetSeen = true;
                            const auto* ent = entities.find(da.netId);
                            const bool isMine = ent ? ent->mine : listen;
                            VehicleApplyCommand ap;
                            std::vector<VehicleDetailAction> confirms;
                            if (vehDetSync.onRemoteAction(da, isMine, now, ap, confirms)) {
                                std::printf("vehdetail: rx %s veh=%u owner=%d report=%d idx=%u expl=%d\n",
                                            vehicleDetailOpName(da.op), unsigned(da.netId), isMine ? 1 : 0,
                                            ap.fromNonOwnerReport ? 1 : 0, unsigned(da.index),
                                            ap.triggerExplode ? 1 : 0);
                                for (const auto& cf : confirms) link.post(encodeEvent(cf));
                            }
                        } else {
                            VehOwnerEvent vo;
                            if (decodeEvent(d.data, vo)) {
                                vehOwnSeen = true;
                                CarjackContext cctx;
                                if (vo.op == VehOwnerOp::CarjackStart) {
                                    const auto* ent = entities.find(vo.vehId);
                                    if (ent && ent->desc.kind == Thing::Vehicle) {
                                        cctx.known = true;
                                        cctx.mine = ent->mine;
                                        cctx.pinned = ent->pinned;
                                        cctx.isPersonalVehicle = (vo.vehId == vehOwnSync.localPersonalVeh());
                                        cctx.hasNpcDriver = (voDriverId != 0 && !voDriverEjected);
                                        cctx.driverNetId = voDriverId;
                                    }
                                }
                                vehOwnSync.onEvent(vo, cctx, now);
                                std::printf("vehowner: rx %s veh=%u drv=%u seq=%u param=%u react=%s\n",
                                            vehOwnerOpName(vo.op), unsigned(vo.vehId), unsigned(vo.driverId), vo.seq,
                                            unsigned(vo.param), carjackReactionName(vo.reaction, false));
                            }
                        }
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Damage)) {
                    DamageEvent de;
                    if (decodeEvent(d.data, de)) {
                        dmgSeen = true;
                        dmgSync.onDamageEvent(de, now);
                        std::printf("damage: rx %s tgt=%s netId=%u hitId=%u raw=%.1f flags=0x%02X\n",
                                    damageOpName(de.op), damageTargetName(de.target), unsigned(de.netId), de.hitId,
                                    de.rawDamage(), unsigned(de.flags));
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Melee)) {
                    MeleeEvent meEv;
                    if (decodeEvent(d.data, meEv)) {
                        dmgSeen = true;
                        dmgSync.onMeleeEvent(meEv, now);
                        std::printf("melee: rx %s seq=%u tgt=%s netId=%u\n", meleeKindName(meEv.kind, false),
                                    meEv.seq, damageTargetName(meEv.target), unsigned(meEv.targetNetId));
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Downed)) {
                    DownedEvent dwe;
                    if (decodeEvent(d.data, dwe)) {
                        downSeen = true;
                        downSync.onEvent(dwe, now);
                        if (companionMode) companion.onDownedEvent(dwe, now);
                        if (companionDriver && dwe.op == DownedOp::ReviveComplete) compDriverRevived = true;
                        std::printf("downed: rx %s seq=%u bleed=%ums hp=%u%%\n", downedOpName(dwe.op), dwe.seq,
                                    dwe.bleedoutMs, unsigned(dwe.reviveHpPct));
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Robbery)) {
                    RobberyEvent re;
                    if (decodeEvent(d.data, re)) {
                        robSeen = true;
                        robSync.onEvent(re, listen, now);
                        if (verbose || scenario == "robbery")
                            std::printf("robbery: rx %s rob=%u tgt=%u prog=%u amt=%d st=%u\n", robberyOpName(re.op),
                                        re.robberyId, unsigned(re.targetNetId), unsigned(re.progress), re.amount,
                                        unsigned(re.state));
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Economy)) {
                    EconomyEvent ee;
                    ShopEvent se;
                    WeaponModsEvent wme;
                    if (decodeEvent(d.data, ee)) {
                        econSeen = true;
                        econSync.onEvent(ee, now);
                        if (verbose || scenario == "economy" || scenario == "property" || scenario == "inventory")
                            std::printf("economy: rx op=%u tx=%u amt=%u qty=%u bal=%lld acc=%d\n",
                                        unsigned(ee.op), ee.txId, ee.amount, unsigned(ee.quantity),
                                        static_cast<long long>(ee.balance), ee.accepted ? 1 : 0);
                    } else if (decodeEvent(d.data, se)) {
                        shopSeen = true;
                        shopSync.onEvent(se, now);
                        if (verbose || scenario == "shops")
                            std::printf("shops: rx %s int=%u netId=%u amt=%d kind=%u param=%u\n", shopOpName(se.op),
                                        se.interiorId, unsigned(se.targetNetId), se.amount, unsigned(se.kind),
                                        unsigned(se.param));
                    } else if (decodeEvent(d.data, wme)) {
                        shopSeen = true;
                        shopSync.onWeaponModsEvent(wme, now);
                        if (verbose || scenario == "shops")
                            std::printf("shops: rx WeaponMods weap=0x%08X comps=%zu flash=%d sil=%d\n", wme.weaponHash,
                                        wme.components.size(), (wme.flags & kWepModFlagFlashlight) ? 1 : 0,
                                        (wme.flags & kWepModFlagSilenced) ? 1 : 0);
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Cutscene)) {
                    CutsceneEvent cEv;
                    if (decodeEvent(d.data, cEv)) {
                        storyCoopSeen = true;
                        storyCoopSync.onCutsceneEvent(cEv, now);
                        if (verbose || scenario == "storycoop")
                            std::printf("storycoop: rx Cutscene %s id=%u hash=0x%08X flags=0x%02X\n",
                                        cutsceneOpName(cEv.op), cEv.sceneId, cEv.sceneHash, unsigned(cEv.flags));
                        continue;
                    }
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Dialogue)) {
                    DialogueEvent dEv;
                    if (decodeEvent(d.data, dEv)) {
                        dlgSeen = true;
                        dlgSync.onEvent(dEv, now);
                        if (verbose || scenario == "dialogue")
                            std::printf("dialogue: rx %s seq=%u ctx=0x%08X spk=%s text=%s\n", dialogueOpName(dEv.op),
                                        dEv.seq, dEv.speechContext, dEv.speaker.c_str(), dEv.text.c_str());
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::MissionState)) {
                    MissionEvent mEv;
                    StoryCoopEvent scEv;
                    if (decodeEvent(d.data, mEv)) {
                        missionSeen = true;
                        missionSync.onEvent(mEv, now);
                        if (verbose || scenario == "mission" || scenario == "story_save")
                            std::printf("mission: rx %s id=%u ph=%u acc=%d saveSeq=%u text=%s\n", missionOpName(mEv.op),
                                        mEv.missionId, unsigned(mEv.phase), mEv.accepted ? 1 : 0, mEv.saveSeq,
                                        mEv.text.c_str());
                    } else if (decodeEvent(d.data, scEv)) {
                        storyCoopSeen = true;
                        storyCoopSync.onStoryCoopEvent(scEv, now);
                        if (verbose || scenario == "storycoop")
                            std::printf("storycoop: rx %s seq=%u act=%d blips=%zu text=%s\n",
                                        storyCoopOpName(scEv.op), scEv.seq, scEv.active ? 1 : 0, scEv.blips.size(),
                                        scEv.text.c_str());
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Presence)) {
                    PresenceEvent pEv;
                    if (decodeEvent(d.data, pEv)) {
                        presenceSeen = true;
                        presenceSync.onEvent(pEv, now);
                        if (companionMode) companion.onPresenceEvent(pEv, now);
                        if (verbose || scenario == "presence")
                            std::printf("presence: rx %s seq=%u int=%u room=0x%08X act=%s inv=%u score=%d label=%s\n",
                                        presenceOpName(pEv.op), pEv.seq, pEv.interiorId, pEv.roomKey,
                                        sideActivityName(pEv.activity, false), pEv.inviteId, pEv.score,
                                        pEv.label.c_str());
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Speech)) {
                    SpeechEvent spEv;
                    if (decodeEvent(d.data, spEv)) {
                        speechSeen = true;
                        const Vec3 delta = lastPeerPos - speechLocalPos;
                        const float distM = havePeerPos
                                                ? std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z)
                                                : 5.f;
                        const bool play = speechSync.onRemote(spEv, distM, now);
                        speechSync.noteReplayResult(play);
                        if (verbose || scenario == "speech")
                            std::printf("speech: rx ctx=0x%08X dist=%.1f play=%d\n", spEv.context, distM, play ? 1 : 0);
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::MapUi)) {
                    MapUiEvent meEv;
                    if (decodeEvent(d.data, meEv)) {
                        MapUiTickActions act;
                        if (mapUiCtrl.onRemoteEvent(meEv, now, act)) {
                            for (const auto& oe : act.outgoingEvents) link.post(encodeEvent(oe));
                            if (verbose || mapuiScenario)
                                std::printf("mapui <- op=%s seq=%u flags=0x%02X pos=(%.1f,%.1f,%.1f)\n",
                                            mapUiOpName(meEv.op), meEv.seq, unsigned(meEv.flags), meEv.pos.x,
                                            meEv.pos.y, meEv.pos.z);
                        }
                    } else {
                        mapUiCtrl.noteBadPacket();
                        if (verbose || mapuiScenario) std::printf("mapui <- BAD packet rejected\n");
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::PhoneTrade)) {
                    PhoneTradeEvent ptEv;
                    if (decodeEvent(d.data, ptEv)) {
                        std::vector<PhoneTradeEvent> replies;
                        std::vector<PhoneTradeAction> actions;
                        phoneTradeCtrl.onRemoteEvent(now, ptEv, 3.0f, false, replies, actions);
                        for (const auto& r : replies) link.post(encodeEvent(r));
                        for (const auto& a : actions) {
                            if (a.type == PhoneTradeAction::Type::ApplyIncomingCash) {
                                const bool simulateZeroBankFallback = (a.kind == PhoneTradeKind::BuckMeBank);
                                PhoneTradeEvent ack{};
                                if (phoneTradeCtrl.completeIncomingApply(a.txId, now, true, simulateZeroBankFallback,
                                                                         PhoneTradeReason::None, ack)) {
                                    link.post(encodeEvent(ack));
                                }
                            }
                        }
                        // For Weapon / Ammo offers on Guest, accept Weapon1 & Ammo, decline Weapon2 (0x9FCAD864).
                        if (!listen && ptEv.op == PhoneTradeOp::Offer &&
                            (ptEv.kind == PhoneTradeKind::Weapon || ptEv.kind == PhoneTradeKind::Ammo)) {
                            if (ptEv.kind == PhoneTradeKind::Weapon && ptEv.weapon.weaponHash == 0x9FCAD864u) {
                                PhoneTradeEvent dec{};
                                if (phoneTradeCtrl.declineIncoming(ptEv.txId, now, dec)) link.post(encodeEvent(dec));
                            } else {
                                PhoneTradeAction accAct{};
                                if (phoneTradeCtrl.beginAcceptIncoming(ptEv.txId, now, accAct)) {
                                    PhoneTradeEvent acc{};
                                    if (phoneTradeCtrl.completeIncomingApply(ptEv.txId, now, true, false,
                                                                             PhoneTradeReason::None, acc)) {
                                        link.post(encodeEvent(acc));
                                    }
                                }
                            }
                        }
                        if (verbose || phoneTradeScenario)
                            std::printf("phonetrade <- op=%s kind=%s tx=%llu flags=0x%02X\n",
                                        phoneTradeOpName(ptEv.op), phoneTradeKindName(ptEv.kind, false),
                                        static_cast<unsigned long long>(ptEv.txId), unsigned(ptEv.flags));
                    } else {
                        phoneTradeCtrl.noteBadPacket();
                        if (verbose || phoneTradeScenario) std::printf("phonetrade <- BAD packet rejected\n");
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Interaction)) {
                    InteractionEvent ie;
                    if (decodeEvent(d.data, ie)) {
                        InteractionRemoteResult rr;
                        if (interactionCtrl.onRemoteEvent(ie, now, rr) && rr.valid) {
                            if (rr.playGreetGesture) {
                                link.post(animationPacket(Animation{now, ie.seq, Pose::Hands}, true));
                                if (verbose || interactionScenario)
                                    std::printf("interaction <- Greet seq=%u emote=%u\n", ie.seq, unsigned(ie.emoteId));
                            }
                            if (rr.companionHoldChanged) {
                                companion.setHold(rr.companionHoldValue);
                                std::printf("interaction <- companion hold=%d\n", rr.companionHoldValue ? 1 : 0);
                            }
                            if (rr.playKiss) {
                                companion.triggerKiss(now);
                                if (verbose || interactionScenario) std::printf("interaction <- Kiss seq=%u\n", ie.seq);
                            }
                            if (rr.holdHandsChanged) {
                                companion.setHoldHands(rr.holdHandsValue);
                                std::printf("interaction <- holdHands=%d\n", rr.holdHandsValue ? 1 : 0);
                            }
                            if (rr.callOverRequested) {
                                companion.callOver();
                                if (verbose || interactionScenario) std::printf("interaction <- CallOver seq=%u\n", ie.seq);
                            }
                            if (rr.sendAck) link.post(encodeEvent(rr.ackEvent));
                        }
                    } else {
                        interactionCtrl.noteBadPacket();
                        if (verbose || interactionScenario) std::printf("interaction <- BAD packet rejected\n");
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Resync)) {
                    ResyncEvent re;
                    if (decodeEvent(d.data, re)) {
                        resyncSeen = true;
                        if (re.op == ResyncOp::Request) {
                            uint16_t resent = 0;
                            if ((re.mask & kResyncWorld) && listen) {
                                WorldState ws;
                                ws.timeMs = now;
                                ws.hours = 12;
                                ws.minutes = 0;
                                ws.weatherPrev = ws.weatherNext = weather ? weather : 0x97AA0A79u;
                                link.post(encodeEvent(ws));
                            }
                            if ((re.mask & kResyncRoles) && listen && roles.active()) {
                                RoleEvent ra;
                                ra.kind = RoleEvent::Kind::Assign;
                                ra.host = roles.mine();
                                ra.guest = roles.theirs();
                                ra.serial = roles.swaps();
                                link.post(encodeEvent(ra));
                            }
                            if (re.mask & kResyncEntities) {
                                resent = entities.resyncOwnedForPeer(link, re.entityIds);
                                ResyncEvent sum;
                                sum.op = ResyncOp::EntitySummary;
                                sum.mask = kResyncEntities;
                                sum.seq = re.seq;
                                sum.entitiesResent = resent;
                                sum.entityIds = entities.visibleOwnedIds();
                                link.post(encodeEvent(sum));
                            }
                            ResyncEvent ack;
                            ack.op = ResyncOp::Ack;
                            ack.mask = re.mask;
                            ack.seq = re.seq;
                            ack.entitiesResent = resent;
                            link.post(encodeEvent(ack));
                            resyncCtrl.noteRequestReceived(re.mask, resent, now);
                            if (verbose || resyncScenario)
                                std::printf("resync: served req seq=%u mask=%s resent=%u\n", re.seq,
                                            resyncMaskText(re.mask, false).c_str(), unsigned(resent));
                        } else if (re.op == ResyncOp::EntitySummary) {
                            const uint16_t pruned = entities.pruneOrphanRemotes(re.entityIds);
                            resyncCtrl.noteSummaryReceived(pruned, now);
                            if (verbose || resyncScenario)
                                std::printf("resync: rx summary seq=%u pruned=%u\n", re.seq, unsigned(pruned));
                        } else if (re.op == ResyncOp::Ack) {
                            resyncCtrl.noteAckReceived(re.mask, re.entitiesResent, now);
                            if (verbose || resyncScenario)
                                std::printf("resync: rx ack seq=%u mask=%s resent=%u\n", re.seq,
                                            resyncMaskText(re.mask, false).c_str(), unsigned(re.entitiesResent));
                        }
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::World)) {
                    WorldState ws;
                    if (decodeEvent(d.data, ws)) {
                        if (!listen && ws.weatherNext) weather = ws.weatherNext;
                        if (verbose || resyncScenario)
                            std::printf("world: rx weather=0x%08X %02u:%02u\n", ws.weatherNext, unsigned(ws.hours),
                                        unsigned(ws.minutes));
                    }
                    continue;
                }
                if (eventKind(d.data) == static_cast<uint8_t>(Ev::Comms)) {
                    CommsEvent ce;
                    if (!decodeEvent(d.data, ce)) {
                        comms.noteBad();
                        std::printf("comms: malformed event dropped\n");
                    } else if (!comms.accept(ce, "partner", now)) {
                        std::printf("comms: dropped (stale or too fast)\n");
                    } else if (ce.kind == CommsKind::Chat) {
                        std::printf("chat <- %s\n", ce.text.c_str());
                        // Answer a person typing in the game; "re:" lines are not answered again.
                        if ((chatDemo || companionMode) && ce.text.rfind("re: ", 0) != 0) chatReply = "re: " + ce.text;
                    } else if (ce.kind == CommsKind::WaypointSet) {
                        std::printf("waypoint <- set %.0f %.0f %.0f\n", ce.pos.x, ce.pos.y, ce.pos.z);
                    } else if (ce.kind == CommsKind::WaypointClear) {
                        std::printf("waypoint <- clear (flags %u)\n", unsigned(ce.flags));
                    } else if (ce.kind == CommsKind::Ping3D) {
                        std::printf("ping <- kind=%u net=%u pos=%.0f %.0f %.0f\n", unsigned(ce.pingKind),
                                    unsigned(ce.targetNetId), ce.pos.x, ce.pos.y, ce.pos.z);
                    }
                    continue;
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
                    if (companionMode) companion.onPeerPed(ps, now);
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
            if ((companionMode || scenario == "combat" || scenario == "reload") && !msg.empty() &&
                msg[0] == static_cast<uint8_t>(Msg::Combat)) {
                Reader rc(msg.data() + 1, msg.size() - 1);
                CombatState in;
                if (decode(rc, in)) {
                    if (companionMode) companion.onPeerCombat(in, now);
                    const bool isReload = in.weapon != 0 && (in.flags & kReloading) != 0;
                    if (isReload && !prevPeerReloading) {
                        downSync.noteReloadReplayed();
                        downSeen = true;
                    }
                    prevPeerReloading = isReload;
                    if (scenario == "combat" &&
                        (!havePeerCombat || in.weapon != peerCombat.weapon || in.flags != peerCombat.flags ||
                         in.shots != peerCombat.shots))
                        std::printf("combat weapon=0x%08X flags=%u shots=%u\n", unsigned(in.weapon),
                                    unsigned(in.flags), unsigned(in.shots));
                    peerCombat = in;
                    havePeerCombat = true;
                }
            }
            if (!msg.empty() && msg[0] == static_cast<uint8_t>(Msg::Population)) {
                Reader rp(msg.data() + 1, msg.size() - 1);
                PopulationState ps;
                if (!listen && decode(rp, ps)) {
                    popCtrl.onRemotePopulation(ps, now);
                    trafficSeen = true;
                }
            }
            if (!msg.empty() && msg[0] == static_cast<uint8_t>(Msg::FarPresence)) {
                Reader rf(msg.data() + 1, msg.size() - 1);
                FarPresenceState fp;
                if (decode(rf, fp)) {
                    streamSeen = true;
                    streamCtrl.onFarPresence(fp, now);
                    if (!havePeerPos || timeDiff(fp.timeMs, lastPeerTimeMs) >= 0) {
                        lastPeerPos = fp.pos;
                        lastPeerTimeMs = fp.timeMs;
                        havePeerPos = true;
                    }
                }
            }
            if (!msg.empty() && msg[0] == static_cast<uint8_t>(Msg::AimOrMelee)) {
                Reader rm(msg.data() + 1, msg.size() - 1);
                AimOrMeleeState am;
                if (decode(rm, am)) {
                    dmgSeen = true;
                    dmgSync.onRemoteAimOrMelee(am, now);
                }
            }
            if (!msg.empty() && msg[0] == static_cast<uint8_t>(Msg::VehicleDetail)) {
                Reader rv(msg.data() + 1, msg.size() - 1);
                VehicleDetailState vds;
                if (decode(rv, vds)) {
                    vehDetSeen = true;
                    const auto* ent = entities.find(vds.netId);
                    const bool isMine = ent ? ent->mine : false;
                    VehicleApplyCommand ap;
                    if (vehDetSync.onRemoteDetail(vds, isMine, now, ap)) {
                        if (vds.kind == VehicleKind::Boat && (vds.detailFlags & kVehDetailAnchor)) vdTypesGotBoat = true;
                        if (vds.kind == VehicleKind::Heli && vds.rotorSpeed >= 200) vdTypesGotHeli = true;
                        if (vds.kind == VehicleKind::Plane && vehicleLandingGear(vds.detailFlags) == 3)
                            vdTypesGotPlane = true;
                    }
                }
            }
            if (!msg.empty() && msg[0] == static_cast<uint8_t>(Msg::StorySync)) {
                Reader rs(msg.data() + 1, msg.size() - 1);
                StorySyncState ss;
                if (decode(rs, ss)) {
                    storyCoopSeen = true;
                    storyCoopSync.onStreamFrame(ss, now);
                }
                continue;
            }
            if (!file.empty() || stand || pausedNow || syntheticMotion || entityDemo || scenario == "traffic_split" ||
                scenario == "far" || scenario == "far_cycle" || scenario == "passenger" || scenario == "veh_damage" ||
                scenario == "veh_types" || scenario == "personal" || scenario == "carjack" || scenario == "robbery" ||
                scenario == "economy" || scenario == "property" || scenario == "inventory" || scenario == "mission" || scenario == "shops" || scenario == "storycoop" || scenario == "presence" || scenario == "speech" || scenario == "dialogue" || scenario == "story_save" || scenario == "damage" || scenario == "melee" || scenario == "downed" || scenario == "reload" || scenario == "chat" || scenario == "interaction" || scenario == "mapui" || scenario == "phonetrade" || companionMode || companionDriver || resyncScenario ||
                msg.empty())
                continue;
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
            {  // S1.11: the friend hello, as the plugin sends it on connecting
                FriendEvent fh;
                fh.op = FriendEvent::Hello;
                fh.id = fakeFriendId;
                fh.name = "fakepeer";
                link.post(encodeEvent(fh));
            }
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
            if (chatDemo) {
                if (!chatStart) chatStart = now ? now : 1;
                const uint32_t t = now - chatStart;
                if (chatStep == 0 && t >= 500) {
                    chatSay("Hi from fakepeer", now);
                    chatStep++;
                } else if (chatStep == 1 && t >= 1500 && haveAnchor) {
                    sendWaypoint(CommsKind::WaypointSet, anchor + Vec3{150.f, 100.f, 0.f}, now);
                    chatStep++;
                } else if (chatStep == 2 && t >= 2500) {  // UTF-8: umlauts, a dash and an emoji
                    chatSay("Umlaute \xC3\xA4\xC3\xB6\xC3\xBC\xC3\x9F \xE2\x80\x94 ok? \xF0\x9F\x9A\x97", now);
                    chatStep++;
                } else if (chatStep == 3 && t >= 3500) {  // more at once than the send limit allows
                    int sent = 0, refused = 0;
                    for (int i = 1; i <= 10; i++)
                        (chatSay("burst " + std::to_string(i), now) == ChatResult::Ok ? sent : refused)++;
                    std::printf("chat burst: %d sent, %d refused\n", sent, refused);
                    chatStep++;
                } else if (chatStep == 4 && t >= 4500) {
                    sendWaypoint(CommsKind::WaypointClear, {}, now);
                    chatStep++;
                } else if (chatStep == 5 && t >= 5500 && haveAnchor) {
                    sendWaypoint(CommsKind::WaypointSet, anchor + Vec3{-200.f, 50.f, 0.f}, now);
                    chatStep++;
                } else if (chatStep == 6 && t >= 5800 && haveAnchor) {
                    CommsEvent pe;
                    if (comms.placePing(anchor + Vec3{30.f, 15.f, 1.f}, 0, PingKind::Location, now, pe))
                        link.post(encodeEvent(pe));
                    chatStep++;
                } else if (chatStep == 7 && t >= 6100 && haveAnchor) {
                    CommsEvent pe1, pe2;
                    if (comms.placePing(anchor + Vec3{30.5f, 15.2f, 1.f}, 0, PingKind::Location, now, pe1))
                        link.post(encodeEvent(pe1));
                    if (comms.placePing(anchor + Vec3{-12.f, 8.f, 1.f}, 77, PingKind::Entity, now, pe2))
                        link.post(encodeEvent(pe2));
                    chatStep++;
                }
                comms.tickPings(now);
                if (false) {
                    chatStep++;
                }
                if (!chatReply.empty() && comms.sendWaitMs(now) == 0) {
                    chatSay(chatReply, now);
                    chatReply.clear();
                }
                if (verbose && now - chatStatsAt >= 500) {
                    chatStatsAt = now;
                    const CommsStats& cs = comms.stats();
                    std::printf("comms sent=%u recv=%u limOut=%u limIn=%u wp_tx=%u wp_rx=%u stale=%u bad=%u ping_tx=%u ping_rx=%u\n",
                                cs.chatSent, cs.chatRecv, cs.chatLimitedOut, cs.chatLimitedIn, cs.waypointSent,
                                cs.waypointRecv, cs.stale, cs.bad, cs.pingSent, cs.pingRecv);
                    if (false) std::printf("comms sent=%u recv=%u limOut=%u limIn=%u wp_tx=%u wp_rx=%u stale=%u bad=%u\n",
                                cs.chatSent, cs.chatRecv, cs.chatLimitedOut, cs.chatLimitedIn, cs.waypointSent,
                                cs.waypointRecv, cs.stale, cs.bad);
                }
            }
            if (entityDemo && haveAnchor && demoIds.empty() && scenario != "traffic") {
                if (scenario == "convoy") {
                    Description car;
                    car.kind = Thing::Vehicle;
                    car.model = 0x17E47FD641C94862ull;
                    car.baseItem = 0x11223344u;
                    car.dirt = 180;
                    car.windowTint = 2;
                    car.modItems = {0xAA01u, 0xBB02u, 0xCC03u};
                    EntityFrame cf;
                    cf.timeMs = now;
                    cf.pos = anchor + Vec3{6.f, 3.f, 0.f};
                    cf.vehFlags = kVehFlagEngineOn | kVehFlagSirenOn;
                    const NetId carId = entities.add(car, cf, EntityPriority::PlayerVehicle);
                    demoIds.push_back(carId);

                    Description rider;
                    rider.kind = Thing::Ped;
                    rider.model = 0x05FE32FB3876D61Dull;
                    rider.outfitHash = 0x9D26590Du;
                    rider.kits = {{0x1001u, 1u, 0u, 0u}, {0x1002u, 2u, 0u, 0u}};
                    EntityFrame rf;
                    rf.timeMs = now;
                    rf.pos = cf.pos;
                    rf.gait = Move::Vehicle;
                    rf.pedFlags = kPedFlagInVehicle;
                    rf.vehicleId = carId;
                    rf.seat = 0;
                    demoIds.push_back(entities.add(rider, rf, EntityPriority::Interacted));

                    Description missionPed;
                    missionPed.kind = Thing::Ped;
                    missionPed.model = 0x05FE32FB3876D61Dull;
                    missionPed.flags = kDescMission;
                    EntityFrame mf;
                    mf.timeMs = now;
                    mf.pos = anchor + Vec3{42.f, 0.f, 0.f};
                    mf.gait = Move::Walk;
                    demoIds.push_back(entities.add(missionPed, mf, EntityPriority::Mission));

                    Description streetPed;
                    streetPed.kind = Thing::Ped;
                    streetPed.model = 0x05FE32FB3876D61Dull;
                    EntityFrame sf;
                    sf.timeMs = now;
                    sf.pos = anchor + Vec3{42.f, 2.f, 0.f};
                    sf.gait = Move::Walk;
                    demoIds.push_back(entities.add(streetPed, sf, EntityPriority::Interacted));
                } else {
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
            if (scenario == "handoff") {
                // Explicitly ask for a pinned mission ped once to verify Host Deny, while proximity auto-handoff
                // takes over the nearby non-pinned street ped.
                if (!handoffTriedMission && now - playStart >= 1000) {
                    for (auto& [id, s] : entities.items()) {
                        if (!s.mine && s.visible && (s.desc.flags & kDescMission)) {
                            // Force-send a raw Ask even though client-side request() blocks pinned, to test Host Deny.
                            link.post(entityPacket({Life::Ask, s.epoch, s.desc, s.frame}, true));
                            handoffTriedMission = true;
                            break;
                        }
                    }
                }
                if (havePeerPos && stand) entities.evaluateHandoffs(link, standAt, lastPeerPos, now, entityCfg);
            }
            if (scenario == "convoy" && !convoyUpdated && !demoIds.empty() && now - playStart >= 1500) {
                if (const auto* car = entities.find(demoIds[0]); car && car->mine && car->visible) {
                    Description upd = car->desc;
                    upd.dirt = 40;
                    upd.modItems.push_back(0xDD04u);
                    if (entities.updateDescription(demoIds[0], std::move(upd))) convoyUpdated = true;
                }
            }
            if (scenario == "traffic" && haveAnchor) {
                if (!trafficPromoCar) {
                    Description promo{Thing::Vehicle, 0x17E47FD641C94862ull};
                    EntityFrame pf;
                    pf.timeMs = now;
                    pf.pos = anchor + Vec3{5.f, 0.f, 0.f};
                    pf.vehFlags = kVehFlagEngineOn;
                    trafficPromoCar = entities.add(promo, pf, EntityPriority::Interacted);
                    if (trafficPromoCar) demoIds.push_back(trafficPromoCar);
                }
                PopulationState ps;
                bool releaseAmb = false;
                if (popCtrl.tickHost(now, true, pausedNow, havePeerPos, anchor, lastPeerPos, entityPacer, entities, &ps,
                                     &releaseAmb)) {
                    Writer wp;
                    encode(ps, wp);
                    link.send(wp.bytes(), priorityOf(Channel::World), kStateKeyPopulation);
                }
                if (releaseAmb) {
                    for (NetId id : trafficAmbientIds) entities.remove(link, id);
                    trafficAmbientIds.clear();
                    demoIds.erase(std::remove_if(demoIds.begin(), demoIds.end(),
                                                 [&](NetId id) { return id != trafficPromoCar; }),
                                  demoIds.end());
                    popCtrl.noteTrimmed();
                }
                if (popCtrl.mode() == PopulationMode::NearShared && trafficAmbientIds.empty()) {
                    // Populate 4 moving ambient cars (with 4 ambient drivers) + 4 walking ambient peds = 12 ambient slots.
                    const Description vehDesc{Thing::Vehicle, 0x17E47FD641C94862ull};
                    const Description pedDesc{Thing::Ped, 0x05FE32FB3876D61Dull};
                    for (int c = 0; c < 4; ++c) {
                        EntityFrame vf;
                        vf.timeMs = now;
                        vf.pos = anchor + Vec3{12.f + 8.f * c, (c % 2 ? -6.f : 6.f), 0.f};
                        vf.vehFlags = kVehFlagEngineOn;
                        const NetId vid = entities.add(vehDesc, vf, EntityPriority::Ambient);
                        if (vid) {
                            trafficAmbientIds.push_back(vid);
                            demoIds.push_back(vid);
                            EntityFrame df;
                            df.timeMs = now;
                            df.pos = vf.pos;
                            df.gait = Move::Vehicle;
                            df.pedFlags = kPedFlagInVehicle;
                            df.vehicleId = vid;
                            df.seat = -1;
                            const NetId did = entities.add(pedDesc, df, EntityPriority::Ambient);
                            if (did) {
                                trafficAmbientIds.push_back(did);
                                demoIds.push_back(did);
                            }
                        }
                    }
                    for (int p = 0; p < 4; ++p) {
                        EntityFrame pf;
                        pf.timeMs = now;
                        pf.pos = anchor + Vec3{-10.f - 4.f * p, (p % 2 ? 9.f : -9.f), 0.f};
                        pf.gait = Move::Walk;
                        const NetId pid = entities.add(pedDesc, pf, EntityPriority::Ambient);
                        if (pid) {
                            trafficAmbientIds.push_back(pid);
                            demoIds.push_back(pid);
                        }
                    }
                    popCtrl.noteAdopted(static_cast<uint32_t>(trafficAmbientIds.size()));
                }
                if (verbose && popCtrl.mode() != lastPopPrinted) {
                    lastPopPrinted = popCtrl.mode();
                    std::printf("traffic host mode=%u (%s) ambient=%u budget=%u\n", unsigned(popCtrl.mode()),
                                populationModeName(popCtrl.mode(), false), unsigned(entities.ambientCount()),
                                unsigned(popCtrl.currentBudget()));
                }
            }
            if (!listen && trafficSeen) {
                const Vec3 myPos = (stand && scenario != "traffic_split") ? standAt : anchor;
                popCtrl.tickGuest(now, true, pausedNow, havePeerPos, myPos, lastPeerPos, entities);
                if (verbose && popCtrl.mode() != lastPopPrinted) {
                    lastPopPrinted = popCtrl.mode();
                    std::printf("traffic guest mode=%u (%s) suppress=%d cap=%.0f/%.0f\n", unsigned(popCtrl.mode()),
                                populationModeName(popCtrl.mode(), false), popCtrl.suppressionActive() ? 1 : 0,
                                popCtrl.targetVehCap() * 100.f, popCtrl.targetPedCap() * 100.f);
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
                } else if (scenario == "traffic" && demoIds[i] != trafficPromoCar) {
                    const float sec = (now - playStart) / 1000.f;
                    if (s->desc.kind == Thing::Vehicle) {
                        const float lane = (i % 4) * 1.5f;
                        const float ang = sec * 0.45f + lane;
                        const float rad = 18.f + static_cast<float>(i % 4) * 5.f;
                        f.pos = anchor + Vec3{std::cos(ang) * rad, std::sin(ang) * rad, 0.f};
                        f.vel = Vec3{-std::sin(ang) * rad * 0.45f, std::cos(ang) * rad * 0.45f, 0.f};
                        f.rot.z = (ang + kPi * 0.5f) * 180.f / kPi;
                    } else if (s->desc.kind == Thing::Ped && !(f.pedFlags & kPedFlagInVehicle)) {
                        const float ph = sec * 0.8f + static_cast<float>(i);
                        f.pos.x = anchor.x - 10.f - 3.f * static_cast<float>(i % 4) + std::sin(ph) * 4.f;
                        f.vel.x = std::cos(ph) * 3.2f;
                        f.gait = Move::Walk;
                    }
                } else if (scenario == "convoy" && i == 1 && now - playStart >= 2500) {
                    // Rider exits shared car and walks beside it.
                    f.pedFlags &= static_cast<uint8_t>(~kPedFlagInVehicle);
                    f.vehicleId = 0;
                    f.seat = -1;
                    f.gait = Move::Walk;
                    f.pos = anchor + Vec3{9.f, 4.f, 0.f};
                }
                entities.update(demoIds[i], f, true);
            }
            // --scenario stress: cars and peds around the guest that keep being replaced, so their game spawns the
            // whole time (the first two-PC session had about one spawn every two seconds). Watch for stutters and
            // "PROF slow tick" in LuzHook.log.
            if (scenario == "stress" && havePeerPos) {
                if (now - stressAt >= 2000) {
                    stressAt = now;
                    for (int i = 0; i < 4 && !stress.empty() && stressMade >= 24; ++i) {
                        entities.remove(link, stress.front().id);
                        stress.pop_front();
                    }
                    while (stress.size() < 24) {
                        const int n = stressMade++;
                        const float angle = n * 2.39996f;  // golden angle: never on top of each other
                        const float radius = 12.f + static_cast<float>(n % 7) * 6.f;
                        const bool car = n % 2 == 0;
                        const Description desc{car ? Thing::Vehicle : Thing::Ped,
                                               car ? 0x17E47FD641C94862ull : 0x05FE32FB3876D61Dull};
                        EntityFrame f;
                        f.timeMs = now;
                        f.pos = lastPeerPos + Vec3{std::cos(angle) * radius, std::sin(angle) * radius, 0.f};
                        if (car) f.vehFlags = kVehFlagEngineOn;
                        const NetId id = entities.add(desc, f, EntityPriority::Ambient);
                        if (!id) break;
                        stress.push_back({id, f});
                    }
                    std::printf("stress: %zu cars and peds around the guest, %d made so far\n", stress.size(),
                                stressMade);
                }
                for (auto& item : stress) {
                    item.frame.timeMs = now;
                    entities.update(item.id, item.frame, false);
                }
            }
            entityPacer.observe(link.stats().recentLoss, link.stats().rttMs, now);
            if (havePeerPos) entities.publish(link, entityPacer, lastPeerPos, now, entityCfg);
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
            } else if (scenario == "combat") {
                // 12 s cycle: pistol, shotgun, silenced pistol, walking aim, grenade, rocket, unseen throw.
                const uint32_t el = now - playStart, t = el % 12000;
                if (static_cast<int>(el / 12000) != combatCycle) combatCycle = static_cast<int>(el / 12000), combatStep = 0;
                const Vec3 muzzle = anchor + Vec3{0.f, 0.f, 0.6f};
                PedState ps;
                ps.timeMs = now;
                ps.pos = anchor;
                ps.heading = 0.f;
                ps.move = Move::Still;
                ps.model = lead;
                CombatState cs;
                cs.timeMs = now;
                cs.flags = kArmed | kAiming;
                cs.aim = anchor + Vec3{0.f, 25.f, 0.5f};
                cs.weapon = t >= 2000 && t < 3000 ? 0x73C0E6BDu
                            : t >= 5500 && t < 8000 ? 0x82ACE2D4u
                            : t >= 8000 && t < 10000 ? 0x1FEF3CBDu
                                                     : 0x9FCAD864u;
                if (t >= 3000 && t < 4000) cs.flags |= kSilenced;
                if (t >= 4000 && t < 5500) {
                    ps.pos = anchor + Vec3{(t - 4000) * 0.0014f, 0.f, 0.f};
                    ps.vel = {1.4f, 0.f, 0.f};
                    ps.move = Move::Walk;
                    cs.aim = ps.pos + Vec3{0.f, 25.f, 0.5f};
                }
                if (t >= 11000) cs.weapon = 0, cs.flags = 0;
                static constexpr uint32_t kShotAt[] = {500, 1000, 1500, 2500, 3500};
                while (combatStep < 5 && t >= kShotAt[combatStep]) scenarioShots++, combatStep++;
                const Vec3 lob{0.f, 12.f, 7.f}, fly{0.f, 60.f, 1.f};
                std::vector<ThrowEvent> throws;
                auto boom = [&](Vec3 at, int16_t type) {
                    ProjectileExplosionEvent ev{};
                    if (explSync.recordLocalExplosion(at, type, 1.f, true, false, 1.f, 0, false, now, ev))
                        link.post(encodeEvent(ev));
                };
                auto lobAt = [&](uint32_t from) {
                    const float ts = (t - from) / 1000.f;
                    return muzzle + lob * ts + Vec3{0.f, 0.f, -4.905f * ts * ts};
                };
                if (combatStep == 5 && t >= 6000) {  // grenade out of the hand
                    combatStep = 6;
                    scenarioShots++;
                    throwSender.observe(++combatToken, cs.weapon, 0, muzzle, now);
                } else if (combatStep == 6 && t < 7500) {
                    throwSender.update(combatToken, lobAt(6000), now, throws);
                } else if (combatStep == 6) {
                    combatStep = 7;
                    Vec3 at = muzzle;
                    throwSender.lastPosition(combatToken, at);
                    throwSender.gone(combatToken, true, now, throws);
                    boom(at, 0);
                } else if (combatStep == 7 && t >= 8500) {  // rocket
                    combatStep = 8;
                    scenarioShots++;
                    throwSender.observe(++combatToken, cs.weapon, 0, muzzle, now);
                } else if (combatStep == 8 && t < 9200) {
                    throwSender.update(combatToken, muzzle + fly * ((t - 8500) / 1000.f), now, throws);
                } else if (combatStep == 8) {
                    combatStep = 9;
                    Vec3 at = muzzle;
                    throwSender.lastPosition(combatToken, at);
                    throwSender.gone(combatToken, true, now, throws);
                    boom(at, 4);
                } else if (combatStep == 9 && t >= 10000 && t < 10500) {  // a throw the game never showed us
                    combatStep = 10;
                    scenarioShots++;
                    throwSender.shot(0x82ACE2D4u, muzzle, {0.f, 1.f, 0.2f}, now);
                }
                throwSender.tick(now, throws);
                for (const auto& te : throws) link.post(encodeEvent(te));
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
        if (wantedSeen && link.state() == Link::State::Connected && now - wantedTickAt >= 50) {
            wantedTickAt = now;
            const uint32_t relMs = now - playStart;
            if (listen && scenario == "wanted") {
                if (wantedFixedStars >= 0) {
                    if (relMs >= 600 && wantedLocalStars < static_cast<uint8_t>(wantedFixedStars))
                        wantedLocalStars = static_cast<uint8_t>(wantedFixedStars);
                } else {
                    // Demo cycle: 0★ (0..1s) -> 3★ (1..3.5s) -> 0★ (3.5s+).
                    if (relMs >= 1000 && relMs < 3500 && wantedLocalStars == 0) wantedLocalStars = 3;
                    else if (relMs >= 3500 && wantedLocalStars != 0) wantedLocalStars = 0;
                }
            } else if (!listen && wantedCrimeStars > 0 && !wantedCrimeDone && relMs >= 1200) {
                wantedCrimeDone = true;
                wantedLocalStars = static_cast<uint8_t>(wantedCrimeStars);
            }
            WantedSample ws;
            ws.now = now;
            ws.localStars = wantedLocalStars;
            ws.localSpotted = wantedLocalStars > 0;
            const bool useCompPos = companionMode && companion.state() != CompanionState::Uninitialized;
            ws.localPos = useCompPos ? companion.position() : (stand ? standAt : anchor);
            ws.crimePos = ws.localPos;
            ws.hasCrimePos = true;
            ws.hasPeer = havePeerPos;
            ws.peerPos = lastPeerPos;
            ws.sameVehicle = companionMode && companion.inSharedVehicle();
            ws.suspended = pausedNow;
            const WantedCommands wc = wantedSync.tick(ws, wantedCfg);
            if (wc.applyStars) wantedLocalStars = wc.targetStars;
            for (const auto& we : wc.outgoing) link.post(encodeEvent(we));
        }
        // S3.5 / S3.6 scenarios: doors (updates, mission lock, snapshot) & pickups (owner-first claim/grant + broken prop).
        if (worldPropSeen && link.state() == Link::State::Connected && now - worldPropTickAt >= 50) {
            worldPropTickAt = now;
            const uint32_t relMs = now - playStart;
            const Vec3 base = stand ? standAt : anchor;
            if (scenario == "doors") {
                if (listen) {
                    if (worldPropStep == 0 && relMs >= 400) {
                        worldPropStep = 1;
                        worldPropSync.onLocalDoorChange(0xD000000000000001ull, base + Vec3{3.f, 0.f, 0.f}, 0.85f,
                                                        kDoorFlagUnlocked, now, worldPropCfg);
                        worldPropSync.onLocalDoorChange(0xD000000000000002ull, base + Vec3{6.f, 0.f, 0.f}, 0.0f,
                                                        kDoorFlagLocked | kDoorFlagMission, now, worldPropCfg);
                        worldPropSync.queueDoorSnapshot(now, worldPropCfg);
                    } else if (worldPropStep == 1 && relMs >= 2600) {
                        worldPropStep = 2;
                        worldPropSync.onLocalDoorChange(0xD000000000000001ull, base + Vec3{3.f, 0.f, 0.f}, 0.0f,
                                                        kDoorFlagForceClose, now, worldPropCfg);
                    }
                } else {
                    if (worldPropStep == 0 && relMs >= 1400 && worldPropSync.findDoor(0xD000000000000001ull)) {
                        worldPropStep = 1;
                        // Normal door override (allowed after echo window).
                        worldPropSync.onLocalDoorChange(0xD000000000000001ull, base + Vec3{3.f, 0.f, 0.f}, 0.55f,
                                                        kDoorFlagUnlocked, now, worldPropCfg);
                        // Also send a crafted forged override for the host-pinned mission door (host must reject!).
                        DoorState forged;
                        forged.doorId = 0xD000000000000002ull;
                        forged.anchor = base + Vec3{6.f, 0.f, 0.f};
                        forged.openRatio = 1.0f;
                        forged.flags = kDoorFlagUnlocked;
                        forged.byHost = false;
                        forged.epoch = 99;
                        forged.timeMs = now;
                        link.post(encodeEvent(WorldPropEvent::makeDoorUpdate(forged)));
                    }
                }
            } else if (scenario == "pickups") {
                if (listen) {
                    if (worldPropStep == 0 && relMs >= 400) {
                        worldPropStep = 1;
                        Description pDesc;
                        pDesc.kind = Thing::Pickup;
                        pDesc.model = 0x1122334455667788ull;
                        EntityFrame pFrame;
                        pFrame.timeMs = now;
                        pFrame.pos = base + Vec3{2.f, 0.f, 0.f};
                        demoPickupId = entities.add(pDesc, pFrame, EntityPriority::Interacted, &link);

                        Description oDesc;
                        oDesc.kind = Thing::Object;
                        oDesc.model = 0x8877665544332211ull;
                        EntityFrame oFrame;
                        oFrame.timeMs = now;
                        oFrame.pos = base + Vec3{4.f, 0.f, 0.f};
                        demoBreakPropId = entities.add(oDesc, oFrame, EntityPriority::Prop, &link);
                    } else if (worldPropStep == 1 && relMs >= 2400 && demoBreakPropId != 0) {
                        worldPropStep = 2;
                        worldPropSync.reportLocalPropBroken(demoBreakPropId, 0, base + Vec3{4.f, 0.f, 0.f}, now,
                                                            worldPropCfg);
                    }
                } else {
                    // Guest spots the remote pickup and sends PickupClaim (plus a duplicate after grant to test Deny).
                    for (const auto& [id, s] : entities.items()) {
                        if (!s.mine && s.visible && s.desc.kind == Thing::Pickup) {
                            demoPickupId = id;
                            worldPropSync.requestRemotePickup(id, s.frame.pos + Vec3{0.5f, 0.f, 0.f}, now,
                                                              worldPropCfg);
                        }
                    }
                    if (demoPickupId != 0 && worldPropSync.isPickupAwarded(demoPickupId) && !demoPickupDupSent) {
                        demoPickupDupSent = true;
                        // Deliberately send a late duplicate claim to verify Host answers PickupDeny::AlreadyTaken.
                        link.post(encodeEvent(
                            WorldPropEvent::makePickupClaim({demoPickupId, 999, now, base + Vec3{2.f, 0.f, 0.f}})));
                    }
                }
                if (havePeerPos) entities.publish(link, entityPacer, lastPeerPos, now, entityCfg);
            }
            WorldPropDrain wd = worldPropSync.drain(now);
            for (const auto& ev : wd.outgoing) link.post(encodeEvent(ev));
            for (NetId rmId : wd.ownerPickupRemovals) entities.remove(link, rmId);
            for (const auto& pr : wd.pickupResolves) {
                if (verbose || scenario == "pickups")
                    std::printf("worldprop pickup resolved id=%u won=%d kind=%u amount=%u\n",
                                unsigned(pr.grant.netId), pr.iWon ? 1 : 0, unsigned(pr.grant.kind), pr.grant.amount);
            }
            for (const auto& pb : wd.propBreaks) {
                if (verbose || scenario == "pickups")
                    std::printf("worldprop prop broken id=%u part=%d\n", unsigned(pb.broken.netId),
                                int(pb.broken.partIndex));
            }
        }
        // S3.7 scenario: authoritative explosions, echo suppression, TTL script fires & entity fire sync.
        if (explSeen && link.state() == Link::State::Connected && now - explTickAt >= 50) {
            explTickAt = now;
            const uint32_t relMs = now - playStart;
            const Vec3 base = stand ? standAt : anchor;
            std::vector<ProjectileExplosionEvent> expOut;
            std::vector<FireStopCommand> expRemoteStops;
            explSync.tick(now, expOut, expRemoteStops);
            for (const auto& ev : expOut) link.post(encodeEvent(ev));
            for (const auto& st : expRemoteStops) {
                if (verbose || scenario == "explosion")
                    std::printf("explosion remote fire expired id=%u\n", unsigned(st.fireId));
            }
            if (scenario == "explosion") {
                if (listen) {
                    if (explStep == 0 && relMs >= 500) {
                        explStep = 1;
                        ProjectileExplosionEvent ev{};
                        if (explSync.recordLocalExplosion(base + Vec3{8.f, 0.f, 0.f}, 7, 1.f, true, false, 1.5f, 1,
                                                          true, now, ev))
                            link.post(encodeEvent(ev));
                    } else if (explStep == 1 && relMs >= 1000) {
                        explStep = 2;
                        ProjectileExplosionEvent fev{};
                        if (explSync.recordLocalFire(base + Vec3{12.f, 2.f, 0.f}, 3.f, 2200, now, fev))
                            link.post(encodeEvent(fev));
                    } else if (explStep == 2 && relMs >= 1500) {
                        explStep = 3;
                        ProjectileExplosionEvent efev{};
                        if (explSync.recordLocalEntityFire(1, true, now, efev)) link.post(encodeEvent(efev));
                    }
                } else {
                    if (explStep == 0 && explSync.stats().explosionsRecv >= 1) {
                        explStep = 1;
                        // Attempt an echoed blast at the exact host blast pos (must be suppressed by echo window!).
                        ProjectileExplosionEvent echoAttempt{};
                        explSync.recordLocalExplosion(lastRemoteExplPos, 7, 1.f, true, false, 1.f, 0, false, now,
                                                      echoAttempt);
                    } else if (explStep == 1 && relMs >= 2000) {
                        explStep = 2;
                        // Distinct guest blast 25 m away -> passes echo filter & reaches host with wanted=1!
                        ProjectileExplosionEvent gev{};
                        if (explSync.recordLocalExplosion(base + Vec3{30.f, -5.f, 0.f}, 2, 1.f, true, false, 1.f, 0,
                                                          false, now, gev))
                            link.post(encodeEvent(gev));
                    }
                }
            }
        }
        throwReceiver.tick(now);
        if (throwReceiver.items().size() != throwRemoteShown) {
            throwRemoteShown = throwReceiver.items().size();
            std::printf("throw remote active=%u\n", unsigned(throwRemoteShown));
        }
        // S3.8 scenario: dangerous predator (Interacted) + ambient animals (ground & airborne bird) shared via S3.1.
        if (wildlifeSeen && link.state() == Link::State::Connected && now - wildlifeTickAt >= 50) {
            wildlifeTickAt = now;
            const uint32_t relMs = now - playStart;
            const Vec3 base = stand ? standAt : anchor;
            if (listen) {
                if (wildlifeIds.empty() && relMs >= 400) {
                    Description gator{};
                    gator.kind = Thing::Ped;
                    gator.model = 0xA116A70200000001ull;
                    gator.flags = kDescAnimal | kDescDangerousAnimal | kDescLargeAnimal;
                    EntityFrame gf{};
                    gf.timeMs = now;
                    gf.pos = base + Vec3{10.f, 4.f, 0.f};
                    gf.vel = {1.8f, 0.f, 0.f};
                    gf.gait = Move::Run;
                    gf.pedFlags = kPedFlagCombat | kPedFlagAnimalAlerted;
                    if (const NetId id = entities.add(gator, gf, EntityPriority::Interacted, &link))
                        wildlifeIds.push_back(id);

                    Description dog{};
                    dog.kind = Thing::Ped;
                    dog.model = 0xD060000000000002ull;
                    dog.flags = kDescAnimal | kDescLargeAnimal;
                    EntityFrame df{};
                    df.timeMs = now;
                    df.pos = base + Vec3{-6.f, 8.f, 0.f};
                    df.vel = {0.9f, 0.3f, 0.f};
                    df.gait = Move::Walk;
                    if (const NetId id = entities.add(dog, df, EntityPriority::Ambient, nullptr))
                        wildlifeIds.push_back(id);

                    Description bird{};
                    bird.kind = Thing::Ped;
                    bird.model = 0xB12D000000000003ull;
                    bird.flags = kDescAnimal;
                    EntityFrame bf{};
                    bf.timeMs = now;
                    bf.pos = base + Vec3{0.f, 12.f, 18.f};
                    bf.vel = {3.0f, 0.f, 1.2f};
                    bf.gait = Move::Walk;
                    bf.pedFlags = kPedFlagAnimalAlerted;
                    if (const NetId id = entities.add(bird, bf, EntityPriority::Ambient, nullptr))
                        wildlifeIds.push_back(id);
                } else if (!wildlifeIds.empty()) {
                    const float tSec = static_cast<float>(relMs) * 0.001f;
                    for (size_t wi = 0; wi < wildlifeIds.size(); ++wi) {
                        const auto* st = entities.find(wildlifeIds[wi]);
                        if (!st || !st->mine) continue;
                        EntityFrame f = st->frame;
                        f.timeMs = now;
                        f.pos.x += f.vel.x * 0.05f;
                        if (wi == 2) f.pos.z = base.z + 18.f + std::sin(tSec * 2.f) * 2.f;
                        entities.update(wildlifeIds[wi], f, false);
                    }
                }
                if (havePeerPos) entities.publish(link, entityPacer, lastPeerPos, now, entityCfg);
            }
        }
        // S3.9 scenario: host-to-guest runtime IPL & interior entity-set Snapshot + minimal Diff + story digest.
        if (scenario=="story" && link.state()==Link::State::Connected) {
            const auto dt=now-storyStart;
            story.observe(listen && dt>=500 && dt<1200,now);
            auto packet=story.next(now,link.stats().queued>8 || link.stats().inFlight>24);
            if (!packet.empty()) link.post(packet);
            if (!storyReady && story.view().phase==StoryPhase::Ready) {
                storyReady=true;
                if (listen || (story.guestSlot() && *story.guestSlot()==storyFixture()))
                    std::printf("story verified %u bytes\n",story.view().done);
            }
        }
        if (worldStateSeen && link.state() == Link::State::Connected && now - worldStateTickAt >= 50) {
            worldStateTickAt = now;
            const uint32_t relMs = now - playStart;
            const Vec3 base = stand ? standAt : anchor;
            if (listen && scenario == "worldstate") {
                if (worldStateStep == 0 && relMs >= 400) {
                    worldStateStep = 1;
                    WorldStateEvent ev{};
                    if (worldStateSync.updateHost(
                            {{0x5309000000000001ull, true},
                             {0x5309000000000002ull, true},
                             {0x5309000000000003ull, false}},
                            {InteriorSetEntry{base + Vec3{5.f, 0.f, 0.f}, 0x5E700001u, true}}, 0x57000001ull, true, ev))
                        link.post(encodeEvent(ev));
                } else if (worldStateStep == 1 && relMs >= 1800) {
                    worldStateStep = 2;
                    WorldStateEvent ev{};
                    if (worldStateSync.updateHost(
                            {{0x5309000000000002ull, true},
                             {0x5309000000000003ull, false},
                             {0x5309000000000004ull, true}},
                            {InteriorSetEntry{base + Vec3{5.f, 0.f, 0.f}, 0x5E700001u, true},
                             InteriorSetEntry{base + Vec3{5.f, 0.f, 0.f}, 0x5E700002u, true}},
                            0x57000001ull, false, ev))
                        link.post(encodeEvent(ev));
                }
            }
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
        if (scenario == "traffic_split" && link.state() == Link::State::Connected && now - lastStand >= 33) {
            lastStand = now;
            const uint32_t elapsed = now - playStart;
            const Vec3 base = stand ? standAt : Vec3{5.f, 5.f, 5.f};
            // 0..3.5s near (20 m), 3.5..7.5s split (235 m, > 210 m leaveDist), 7.5s+ back near (20 m).
            const float dx = (elapsed >= 3500 && elapsed < 7500) ? 235.f : 20.f;
            anchor = base + Vec3{dx, 0.f, 0.f};
            PedState ps;
            ps.timeMs = now;
            ps.pos = anchor;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer w;
            encode(ps, w);
            link.send(w.bytes());
        }
        if ((scenario == "far" || scenario == "far_cycle") && link.state() == Link::State::Connected &&
            now - streamTickAt >= 33) {
            streamTickAt = now;
            const uint32_t elapsed = now - playStart;
            Vec3 curPos = stand ? standAt : (listen ? Vec3{0.f, 0.f, 10.f} : Vec3{6000.f, 0.f, 10.f});
            if (scenario == "far_cycle") {
                const Vec3 base = stand ? standAt : Vec3{0.f, 0.f, 10.f};
                // 0..1.5 s near (20 m), 1.5..4.5 s far (500 m), 4.5 s+ back near (20 m).
                const float dx = (elapsed >= 1500 && elapsed < 4500) ? 500.f : 20.f;
                curPos = base + Vec3{dx, 0.f, 0.f};
            }
            anchor = curPos;
            if (streamCtrl.zone() == StreamZone::StreamingIn) {
                if (!streamInStartAt) streamInStartAt = now;
            } else {
                streamInStartAt = 0;
            }
            StreamingInput si;
            si.now = now;
            si.connected = true;
            si.localPos = curPos;
            si.hasPeerPos = havePeerPos;
            si.peerPos = lastPeerPos;
            si.collisionLoaded = streamInStartAt != 0 && (now - streamInStartAt >= 200);
            const StreamingDecision dec = streamCtrl.tick(si);
            if (dec.transitionChanged) {
                const auto ss = streamCtrl.stats(now);
                std::printf("streaming: zone -> %s (dist=%.0f m)\n", streamZoneName(dec.zone, false), ss.distanceM);
            }
            if (dec.sendFarPresence) {
                FarPresenceState fp;
                fp.timeMs = now;
                fp.pos = curPos;
                fp.heading = 0.5f;
                fp.speed = 1.5f;
                fp.interiorId = listen ? 0u : 42u;
                fp.flags = kFarFlagFarMode | (listen ? 0u : kFarFlagInInterior);
                Writer wf;
                encode(fp, wf);
                link.send(wf.bytes(), priorityOf(Channel::World), kStateKeyFarPresence);
            }
            if (dec.throttleNear) {
                streamCtrl.noteNearPacketSaved();
            } else {
                PedState ps;
                ps.timeMs = now;
                ps.pos = curPos;
                ps.move = Move::Still;
                sync.recordSelf(ps.timeMs, ps.pos);
                Writer w;
                encode(ps, w);
                link.send(w.bytes());
            }
        }
        if (scenario == "passenger" && link.state() == Link::State::Connected && now - passTickAt >= 33) {
            passTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{20.f, 20.f, 10.f};
            if (!haveAnchor) {
                anchor = base;
                haveAnchor = true;
            }
            if (listen && passCarId == 0) {
                Description car;
                car.kind = Thing::Vehicle;
                car.model = 0x17E47FD641C94862ull;  // Sultan
                EntityFrame cf;
                cf.timeMs = now;
                cf.pos = base;
                cf.vehFlags = kVehFlagEngineOn;
                cf.seats = seatBit(kSeatDriver);
                passCarId = entities.add(car, cf, EntityPriority::PlayerVehicle);
                cf.pos.y -= 6.f;
                cf.vehFlags = kVehFlagTowed;
                cf.seats = 0;
                cf.tractor = passCarId;
                towedId = entities.add(car, cf, EntityPriority::PlayerVehicle);
                passLocalSeat = kSeatDriver;
                passStepAt = now;
                std::printf("vehicle: host spawned shared Sultan id=%u\n", unsigned(passCarId));
            }
            if (!listen && passCarId == 0) {
                for (const auto& [id, st] : entities.items()) {
                    if (st.desc.kind == Thing::Vehicle && st.visible) {
                        if (st.frame.tractor) continue;
                        passCarId = id;
                        passStepAt = now;
                        passPeerSeat = kSeatDriver;
                        std::printf("vehicle: guest saw shared Sultan id=%u\n", unsigned(passCarId));
                        break;
                    }
                }
            }
            if (passCarId != 0) {
                const auto* car = entities.find(passCarId);
                const bool carMine = car && car->mine;
                const bool carPinned = car && car->pinned;
                if (carMine && passLocalSeat == kSeatDriver && passRadio.poll(passCarId, now) &&
                    passRadio.change(passCarId, listen ? 3 : 7, now))
                    link.post(encodeEvent(passRadio.sent));
                if (!listen && !sawAnchor) {
                    for (const auto& [id, st] : entities.items()) {
                        if (st.desc.kind == Thing::Vehicle && st.frame.tractor == passCarId && id != passCarId) {
                            towedId = id;
                            sawAnchor = true;
                            std::printf("tow: coupled %u -> %u\n", unsigned(id), unsigned(passCarId));
                        }
                    }
                }
                if (const auto* tow = entities.find(towedId)) {
                    if (listen) {
                        auto tf = tow->frame;
                        tf.timeMs = now;
                        if (passLocalSeat != kSeatDriver) {
                            tf.vehFlags = 0;
                            tf.tractor = 0;
                        }
                        entities.update(towedId, tf, false);
                    } else if (sawAnchor && !sawDetach && !tow->frame.tractor) {
                        sawDetach = true;
                        std::printf("tow: detached %u\n", unsigned(towedId));
                    }
                }
                // Guest automated S4.2 + S4.3 state sequence:
                // step 0: forged claim on occupied driver seat (-1) -> expects DriverProtected deny.
                // step 1: valid claim on passenger seat 0 -> expects SeatGrant(0).
                // step 2: cooperative DriverSwapAsk -> expects DriverSwapAccept + S3.1 Ask/Give/Confirm ownership handoff.
                if (!listen) {
                    if (passStep == 0 && now - passStepAt >= 250) {
                        VehicleActionEvent steal;
                        steal.kind = VehicleActionKind::SeatClaim;
                        steal.flags = kVehActFallbackAny;
                        steal.netId = passCarId;
                        steal.seq = 9001;
                        steal.seat = kSeatDriver;
                        steal.altSeat = kSeatDriver;
                        link.post(encodeEvent(steal));
                        passStep = 1;
                        passStepAt = now;
                    } else if (passStep == 1 && (passDrvProtSeen || now - passStepAt >= 1200)) {
                        vehSync.requestPassengerSeat(passCarId, seatBit(kSeatDriver), 3, 0, now);
                        passStep = 2;
                        passStepAt = now;
                    } else if (passStep == 2 && passSeatGranted && !passSwapAsked && now - passStepAt >= 400) {
                        passLocalSeat = 0;
                        passPeerSeat = kSeatDriver;
                        if (vehSync.requestDriverSwap(passCarId, 0, kSeatDriver, carPinned, now)) {
                            passSwapAsked = true;
                            passStep = 3;
                            passStepAt = now;
                        }
                    }
                }

                // Drain VehicleSync outgoing reliable events & execute agreed swap.
                const VehicleDrain vd = vehSync.tick(now);
                for (const auto& ev : vd.outgoing) link.post(encodeEvent(ev));
                if (vd.seatDenied && vd.denyReason == SeatDenyReason::DriverProtected) passDrvProtSeen = true;
                if (vd.seatGranted && vd.grantedVehicle == passCarId && vd.grantedSeat >= 0) {
                    passSeatGranted = true;
                    passLocalSeat = vd.grantedSeat;
                    passStepAt = now;
                }
                if (vd.swapExecute && vd.swapExecVehicle == passCarId) {
                    passLocalSeat = vd.swapTargetSeat;
                    passPeerSeat = vd.swapBecomeDriver ? 0 : kSeatDriver;
                    if (vd.swapBecomeDriver && !carMine) {
                        entities.request(link, passCarId);
                        passOwnershipAsked = true;
                    }
                }
                if (vehSync.swapPhase() == SwapPhase::Executing) {
                    if (vehSync.swapBecomingDriver() && !carMine && !passOwnershipAsked) {
                        entities.request(link, passCarId);
                        passOwnershipAsked = true;
                    }
                    vehSync.notifySwapSettled(passCarId, passLocalSeat, passPeerSeat, carMine, now);
                }
                if (vd.swapCompleted) {
                    std::printf("vehicle: driver swap completed (car=%u mine=%d seat=%d)\n", unsigned(passCarId),
                                carMine ? 1 : 0, int(passLocalSeat));
                }

                // Update shared vehicle frame if we own it (gentle circle drive so velocity & engine stay live).
                const float ang = (now - playStart) / 3000.f;
                const Vec3 carPos = base + Vec3{std::cos(ang) * 12.f, std::sin(ang) * 12.f, 0.f};
                const Vec3 carVel{-std::sin(ang) * 4.f, std::cos(ang) * 4.f, 0.f};
                if (carMine) {
                    EntityFrame f;
                    f.timeMs = now;
                    f.pos = carPos;
                    f.vel = carVel;
                    f.rot = {0.f, 0.f, std::remainder(ang * 180.f / kPi + 90.f, 360.f)};
                    f.vehFlags = kVehFlagEngineOn;
                    f.seats = 0;
                    if (passLocalSeat >= kSeatDriver) f.seats |= seatBit(passLocalSeat);
                    if (passPeerSeat >= 0) f.seats |= seatBit(passPeerSeat);
                    if (vehSync.swapAllowsOwnershipTransfer(passCarId)) f.seats &= ~1u;
                    const bool canTransfer =
                        (passLocalSeat != kSeatDriver) || vehSync.swapAllowsOwnershipTransfer(passCarId);
                    entities.update(passCarId, f, canTransfer);
                }

                // Stream our PedState seated in the shared vehicle + periodic drive-by CombatState when passenger.
                PedState ps;
                ps.timeMs = now;
                ps.pos = car ? car->frame.pos : carPos;
                ps.vel = car ? car->frame.vel : carVel;
                ps.move = passLocalSeat >= kSeatDriver ? Move::Vehicle : Move::Still;
                ps.sharedVehicle = passLocalSeat >= kSeatDriver;
                ps.vehicle = passLocalSeat >= kSeatDriver ? passCarId : 0;
                ps.seat = passLocalSeat >= kSeatDriver ? static_cast<uint8_t>(passLocalSeat + 1) : kNoSeat;
                ps.model = lead;
                sync.recordSelf(ps.timeMs, ps.pos);
                Writer wp;
                encode(ps, wp);
                link.send(wp.bytes());

                if (passLocalSeat >= 0 && ((now - playStart) % 400) < 40) {
                    CombatState cs;
                    cs.timeMs = now;
                    cs.weapon = 0x1B06D571u;  // pistol
                    cs.aim = ps.pos + Vec3{15.f, 0.f, 1.f};
                    cs.shots = ++passShots;
                    Writer wc;
                    encode(cs, wc);
                    link.send(wc.bytes(), priorityOf(Channel::Combat), 3);
                }
                entities.publish(link, entityPacer, havePeerPos ? lastPeerPos : base, now, entityCfg);
            }
        }
        if ((scenario == "veh_damage" || scenario == "veh_types") && link.state() == Link::State::Connected &&
            now - vdTickAt >= 40) {
            vdTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{0.f, 0.f, 10.f};
            const uint32_t elapsed = now - playStart;

            if (scenario == "veh_damage") {
                if (listen && vdCarId == 0) {
                    Description d;
                    d.kind = Thing::Vehicle;
                    d.model = 0xB160382E3F59FF92ull;  // Sultan
                    d.baseItem = 0x11223344u;
                    d.dirt = 40;
                    d.plateText = "VICE600";
                    d.modItems = {0xAA0001u};
                    EntityFrame f;
                    f.timeMs = now;
                    f.pos = base + Vec3{5.f, 0.f, 0.f};
                    f.vehFlags = kVehFlagEngineOn | kVehFlagLightsOn;
                    f.seats = 1;
                    vdCarId = entities.add(d, f, EntityPriority::PlayerVehicle);
                }
                if (!listen && vdCarId == 0) {
                    for (const auto& [id, item] : entities.items()) {
                        if (item.desc.kind == Thing::Vehicle && item.visible) {
                            vdCarId = id;
                            break;
                        }
                    }
                }
                if (listen && vdCarId != 0) {
                    if (!vdLookUpdated && elapsed >= 1000) {
                        vdLookUpdated = true;
                        Description d;
                        d.kind = Thing::Vehicle;
                        d.model = 0xB160382E3F59FF92ull;
                        d.baseItem = 0x11223344u;
                        d.dirt = 180;
                        d.plateText = "LUZLINK";
                        d.modItems = {0xAA0001u, 0xAA0002u};
                        if (entities.updateDescription(vdCarId, d)) vehDetSync.noteAppearanceUpdate();
                    }
                    EntityFrame f;
                    f.timeMs = now;
                    f.pos = base + Vec3{5.f, 0.f, 0.f};
                    f.vehFlags = kVehFlagEngineOn | kVehFlagLightsOn | (elapsed >= 4000 ? kVehFlagDead : 0u);
                    f.seats = 1;
                    entities.update(vdCarId, f, false);

                    VehicleDetailState vs;
                    vs.timeMs = now;
                    vs.netId = vdCarId;
                    vs.kind = VehicleKind::Car;
                    vs.engineHp = elapsed >= 4000 ? -1000 : (elapsed >= 3200 ? 150 : 1000);
                    vs.bodyHp = elapsed >= 3200 ? 420 : 1000;
                    vs.petrolHp = elapsed >= 3200 ? 500 : 1000;
                    vs.detailFlags = kVehDetailLightsOn;
                    if (elapsed >= 1000) vs.detailFlags |= kVehDetailHighBeam | kVehDetailLeftInd;
                    if (elapsed >= 1000 && elapsed < 1700) vs.detailFlags |= kVehDetailHorn;
                    if (elapsed >= 1000) vs.doorOpenMask |= (1u << 4);  // hood open
                    if (elapsed >= 4000) vs.detailFlags |= kVehDetailExploded;

                    std::vector<VehicleDetailAction> acts;
                    VehicleDetailState outDet;
                    if (vehDetSync.observeOwned(vs, now, true, acts, &outDet)) {
                        Writer wd;
                        encode(outDet, wd);
                        link.send(wd.bytes(), priorityOf(Channel::Vehicle), kStateKeyVehicleDetail);
                    }
                    for (const auto& a : acts) link.post(encodeEvent(a));
                } else if (!listen && vdCarId != 0 && !vdGuestDamaged && elapsed >= 2200) {
                    // S4.5 bidirectional non-owner damage: Guest shoots front-left tyre & smashes window 1!
                    VehicleDetailState gcopy;
                    gcopy.timeMs = now;
                    gcopy.netId = vdCarId;
                    gcopy.kind = VehicleKind::Car;
                    gcopy.tyreBurstMask = 0x01;
                    gcopy.tyreRimMask = 0x01;
                    gcopy.windowBrokenMask = 0x02;
                    std::vector<VehicleDetailAction> reps;
                    vehDetSync.observeRemote(gcopy, now + 500, reps);
                    if (!reps.empty()) {
                        vdGuestDamaged = true;
                        for (const auto& r : reps) link.post(encodeEvent(r));
                    }
                }
            } else if (scenario == "veh_types") {
                if (listen && vdBoatId == 0) {
                    auto addVeh = [&](uint64_t mdl, Vec3 off, Vec3 vel) {
                        Description d;
                        d.kind = Thing::Vehicle;
                        d.model = mdl;
                        EntityFrame f;
                        f.timeMs = now;
                        f.pos = base + off;
                        f.vel = vel;
                        f.vehFlags = kVehFlagEngineOn;
                        return entities.add(d, f, EntityPriority::PlayerVehicle);
                    };
                    vdBoatId = addVeh(0x52175001ull, {10.f, 0.f, 0.f}, {0.f, 0.f, 0.f});
                    vdHeliId = addVeh(0x52175002ull, {20.f, 0.f, 40.f}, {15.f, 0.f, 0.f});
                    vdPlaneId = addVeh(0x52175003ull, {30.f, 0.f, 80.f}, {75.f, 0.f, 0.f});
                }
                if (listen && vdBoatId != 0) {
                    auto pushDet = [&](NetId id, VehicleKind k, uint16_t flags, uint8_t rotor) {
                        VehicleDetailState vs;
                        vs.timeMs = now;
                        vs.netId = id;
                        vs.kind = k;
                        vs.detailFlags = flags;
                        vs.rotorSpeed = rotor;
                        std::vector<VehicleDetailAction> acts;
                        VehicleDetailState outDet;
                        if (vehDetSync.observeOwned(vs, now, true, acts, &outDet)) {
                            Writer wd;
                            encode(outDet, wd);
                            // Unique StateKey per vehicle type in loopback so all 3 flush without overwriting key 7.
                            link.send(wd.bytes(), priorityOf(Channel::Vehicle), kStateKeyVehicleDetail);
                        }
                    };
                    const uint32_t slot = (elapsed / 250) % 3;
                    if (slot == 0) pushDet(vdBoatId, VehicleKind::Boat, kVehDetailAnchor | kVehDetailLightsOn, 0);
                    else if (slot == 1) pushDet(vdHeliId, VehicleKind::Heli, kVehDetailLightsOn, 235);
                    else pushDet(vdPlaneId, VehicleKind::Plane, withLandingGear(kVehDetailLightsOn, 3), 0);
                }
            }

            PedState ps;
            ps.timeMs = now;
            ps.pos = base;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
            entities.publish(link, entityPacer, havePeerPos ? lastPeerPos : base, now, entityCfg);
        }
        if ((scenario == "personal" || scenario == "carjack") && link.state() == Link::State::Connected &&
            now - voTickAt >= 33) {
            voTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{40.f, 25.f, 10.f};
            if (!haveAnchor) {
                anchor = base;
                haveAnchor = true;
            }
            if (scenario == "personal") {
                if (!listen && voCarId == 0) {
                    PersonalVehRecord pvRec;
                    pvRec.model = 0x17E47FD641C94862ull;
                    pvRec.baseItem = 0x44556677u;
                    pvRec.dirt = 90;
                    pvRec.windowTint = 1;
                    pvRec.plateText = "MYCAR1";
                    pvRec.modItems = {0xAA01u, 0xBB02u, 0xCC03u};
                    EntityFrame cf;
                    cf.timeMs = now;
                    cf.pos = base + Vec3{5.f, 0.f, 0.f};
                    cf.vehFlags = kVehFlagEngineOn;
                    voCarId = entities.add(pvRec.toDescription(), cf, EntityPriority::PlayerVehicle);
                    vehOwnSync.setLocalPersonalVehicle(voCarId, PersonalVehAccess::PassengerOnly, now);
                    voStepAt = now;
                    std::printf("vehowner: guest spawned personal car id=%u\n", unsigned(voCarId));
                } else if (!listen && voCarId != 0) {
                    if (voStep == 0 && now - voStepAt >= 2000) {
                        vehOwnSync.setLocalAccess(PersonalVehAccess::Locked, now);
                        voStep = 1;
                    }
                    const auto* car = entities.find(voCarId);
                    if (car && car->mine) {
                        EntityFrame f = car->frame;
                        f.timeMs = now;
                        const bool allowTx = !vehOwnSync.ownPersonalBlocksTakeover(voCarId);
                        entities.update(voCarId, f, allowTx);
                    }
                } else if (listen) {
                    if (voCarId == 0) {
                        for (const auto& [id, st] : entities.items()) {
                            if (st.desc.kind == Thing::Vehicle && st.visible &&
                                (st.desc.flags & kDescPersonalVehicle) != 0) {
                                voCarId = id;
                                voStepAt = now;
                                std::printf("vehowner: host saw guest personal car id=%u plate=%s\n", unsigned(voCarId),
                                            st.desc.plateText.c_str());
                                break;
                            }
                        }
                    } else if (voStep == 0 && vehOwnSync.peerPersonalVeh() == voCarId && now - voStepAt >= 500) {
                        // Try to carjack/takeover guest's protected personal car -> must be blocked.
                        vehOwnSync.startCarjack(voCarId, 0, now);
                        entities.request(link, voCarId);  // also verify S3.1 Life::Ask is denied while locked!
                        voStep = 1;
                    }
                }
            } else if (scenario == "carjack") {
                if (listen && voCarId == 0) {
                    Description car;
                    car.kind = Thing::Vehicle;
                    car.model = 0x17E47FD641C94862ull;
                    EntityFrame cf;
                    cf.timeMs = now;
                    cf.pos = base + Vec3{8.f, 0.f, 0.f};
                    cf.vel = {3.f, 0.f, 0.f};
                    cf.vehFlags = kVehFlagEngineOn;
                    cf.seats = seatBit(kSeatDriver);
                    voCarId = entities.add(car, cf, EntityPriority::Ambient);

                    Description npc;
                    npc.kind = Thing::Ped;
                    npc.model = 0x05FE32FB3876D61Dull;
                    EntityFrame nf;
                    nf.timeMs = now;
                    nf.pos = cf.pos;
                    nf.gait = Move::Vehicle;
                    nf.pedFlags = kPedFlagInVehicle;
                    nf.vehicleId = voCarId;
                    nf.seat = kSeatDriver;
                    voDriverId = entities.add(npc, nf, EntityPriority::Ambient);
                    voStepAt = now;
                    std::printf("vehowner: host spawned ambient traffic car=%u npc=%u\n", unsigned(voCarId),
                                unsigned(voDriverId));
                } else if (!listen) {
                    if (voCarId == 0 || voDriverId == 0) {
                        for (const auto& [id, st] : entities.items()) {
                            if (st.desc.kind == Thing::Vehicle && st.visible && voCarId == 0) voCarId = id;
                            if (st.desc.kind == Thing::Ped && st.visible && voDriverId == 0) voDriverId = id;
                        }
                        if (voCarId != 0 && voStepAt == 0) voStepAt = now;
                    }
                    if (voDriverId != 0) {
                        const auto* drv = entities.find(voDriverId);
                        if (drv && (drv->frame.pedFlags & kPedFlagFleeing) != 0) voDriverFleeingSeen = true;
                    }
                    if (voCarId != 0 && voStep == 0 && now - voStepAt >= 350) {
                        if (vehOwnSync.startCarjack(voCarId, voDriverId, now)) voStep = 1;
                    }
                }
            }

            const VehOwnerDrain vd = vehOwnSync.tick(now);
            for (const auto& ev : vd.outgoing) link.post(encodeEvent(ev));
            for (const auto& ord : vd.ejectOrders) {
                voDriverEjected = true;
                entities.promote(ord.vehId, EntityPriority::PlayerVehicle, false);
                if (ord.driverId != 0) entities.promote(ord.driverId, EntityPriority::Interacted, false);
                std::printf("vehowner: host ejected npc=%u from car=%u reaction=%s crime=%u\n", unsigned(ord.driverId),
                            unsigned(ord.vehId), carjackReactionName(ord.reaction, false), unsigned(ord.crimeStars));
            }
            if (vd.requestOwnershipVeh != 0) {
                entities.request(link, vd.requestOwnershipVeh);
            }

            if (scenario == "carjack") {
                const auto* car = voCarId ? entities.find(voCarId) : nullptr;
                if (car && car->mine) {
                    EntityFrame f = car->frame;
                    f.timeMs = now;
                    const bool yielding = vehOwnSync.isCarjackYielding(voCarId, now);
                    f.seats = (listen && !voDriverEjected && !yielding) ? seatBit(kSeatDriver) : 0u;
                    const bool canTx = yielding || (listen && voDriverEjected);
                    entities.update(voCarId, f, canTx);
                }
                const auto* drv = voDriverId ? entities.find(voDriverId) : nullptr;
                if (drv && drv->mine) {
                    EntityFrame nf = drv->frame;
                    nf.timeMs = now;
                    if (voDriverEjected) {
                        nf.pedFlags = kPedFlagFleeing;
                        nf.gait = Move::Run;
                        nf.vehicleId = 0;
                        nf.seat = kSeatNone;
                        nf.pos = nf.pos + Vec3{0.f, 0.2f, 0.f};
                    }
                    entities.update(voDriverId, nf, false);
                }
            }

            PedState ps;
            ps.timeMs = now;
            ps.pos = base;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
            entities.publish(link, entityPacer, havePeerPos ? lastPeerPos : base, now, entityCfg);
        }
        // S5.5 & S5.6/S5.7/S5.9 damage & melee sync scenarios.
        if ((scenario == "damage" || scenario == "melee") && link.state() == Link::State::Connected &&
            (!dmgTickAt || now - dmgTickAt >= 50)) {
            dmgTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{120.f, 240.f, 10.f};

            if (listen && dmgNpcId == 0) {
                Description npc;
                npc.kind = Thing::Ped;
                npc.model = 0x9C9EFFD8ull;
                EntityFrame nf;
                nf.timeMs = now;
                nf.pos = base + Vec3{6.f, 0.f, 0.f};
                dmgNpcId = entities.add(npc, nf, EntityPriority::Interacted);
                dmgStepAt = now;
                std::printf("damage: host spawned shared npc=%u hp=%d\n", unsigned(dmgNpcId), dmgNpcHp);
            } else if (!listen && dmgNpcId == 0) {
                for (const auto& [id, st] : entities.items()) {
                    if (!st.mine && st.desc.kind == Thing::Ped) {
                        dmgNpcId = id;
                        dmgStepAt = now;
                        std::printf("damage: guest discovered shared npc=%u\n", unsigned(dmgNpcId));
                        break;
                    }
                }
            }

            if (scenario == "damage") {
                if (listen && !dmgHostEnabledFF && dmgNpcKilled && now - dmgStepAt >= 400) {
                    dmgHostEnabledFF = true;
                    dmgSync.setFriendlyFire(true, now);
                    std::printf("damage: host enabled friendly fire (FriendlyFireSync)\n");
                }
                if (!listen && dmgNpcId != 0) {
                    if (dmgStep == 0 && now - dmgStepAt >= 250) {
                        dmgStep = 1;
                        dmgStepAt = now;
                        // 1) Local sender-side FF block + forged hit packet to verify host defense-in-depth.
                        dmgSync.queueLocalHit(DamageTarget::Partner, 0, 0x63701876u, 24818, 25.f, base, {1, 0, 0},
                                              false, false, now);
                        DamageEvent forged;
                        forged.op = DamageOp::Hit;
                        forged.target = DamageTarget::Partner;
                        forged.flags = kDmgFlagFriendlyFire;
                        forged.hitId = 7777;
                        forged.weapon = 0x63701876u;
                        forged.bone = 24818;
                        forged.setRawDamage(25.f);
                        link.post(encodeEvent(forged));
                        std::printf("damage: guest tested friendly-fire block (sender + forged rx)\n");
                    } else if (dmgStep == 1 && now - dmgStepAt >= 350) {
                        dmgStep = 2;
                        dmgStepAt = now;
                        // 2) Same-tick shotgun pellets (headshot) on shared NPC -> aggregated into 1 hit -> Killed.
                        dmgSync.queueLocalHit(DamageTarget::SharedPed, dmgNpcId, 0x1D073A89u, 24818, 35.f,
                                              base + Vec3{6.f, 0.f, 0.f}, {3, 0, 1}, false, false, now);
                        dmgSync.queueLocalHit(DamageTarget::SharedPed, dmgNpcId, 0x1D073A89u, 31086, 35.f,
                                              base + Vec3{6.f, 0.f, 0.f}, {3, 0, 1}, false, false, now);
                        std::printf("damage: guest fired aggregated headshot pellets at npc=%u\n", unsigned(dmgNpcId));
                    } else if (dmgStep == 2 && dmgSync.hostFriendlyFire()) {
                        dmgStep = 3;
                        dmgStepAt = now;
                        dmgSync.setFriendlyFire(true, now);
                        dmgSync.queueLocalHit(DamageTarget::Partner, 0, 0x63701876u, 24818, 30.f, base, {2, 0, 0},
                                              false, false, now);
                        std::printf("damage: guest accepted FriendlyFireSync and hit partner\n");
                    }
                }
            } else if (scenario == "melee" && !listen && dmgNpcId != 0) {
                AimOrMeleeState am;
                am.timeMs = now;
                am.flags = kMeleeStateInCombat | (dmgStep >= 1 ? kMeleeStateSwinging : 0u) |
                           (dmgStep >= 2 ? kMeleeStateStealth : 0u);
                am.target = DamageTarget::SharedPed;
                am.targetNetId = dmgNpcId;
                am.weapon = 0xA2719263u;
                am.swingSeq = dmgSwingSeq;
                AimOrMeleeState outAm;
                if (dmgSync.sampleAimOrMelee(am, now, outAm)) {
                    Writer wm;
                    encode(outAm, wm);
                    link.send(wm.bytes(), priorityOf(Channel::Combat), kStateKeyAimOrMelee);
                }
                if (dmgStep == 0 && now - dmgStepAt >= 300) {
                    dmgStep = 1;
                    dmgStepAt = now;
                    ++dmgSwingSeq;
                    dmgSync.queueLocalMelee(MeleeKind::Strike, DamageTarget::SharedPed, dmgNpcId, 0xA2719263u, 1,
                                            0.5f, {4, 0, 1}, now);
                    std::printf("melee: guest sent Strike on npc=%u\n", unsigned(dmgNpcId));
                } else if (dmgStep == 1 && now - dmgStepAt >= 450) {
                    dmgStep = 2;
                    dmgStepAt = now;
                    ++dmgSwingSeq;
                    dmgSync.queueLocalMelee(MeleeKind::Takedown, DamageTarget::SharedPed, dmgNpcId, 0xA2719263u, 2,
                                            0.5f, {6, 0, 1.5f}, now);
                    std::printf("melee: guest sent Takedown on npc=%u\n", unsigned(dmgNpcId));
                }
            }

            const CombatDrain cd = dmgSync.tick(now);
            for (const auto& evOut : cd.outgoingDamage) link.post(encodeEvent(evOut));
            for (const auto& meOut : cd.outgoingMelee) link.post(encodeEvent(meOut));
            for (const auto& ord : cd.entityDamage) {
                if (listen && ord.netId == dmgNpcId && !dmgNpcKilled) {
                    dmgNpcHp = std::max(0, dmgNpcHp - static_cast<int>(std::lround(ord.effectiveDamage)));
                    if (dmgNpcHp == 0) {
                        dmgNpcKilled = true;
                        dmgStepAt = now;
                        dmgSync.emitPedKilled(dmgNpcId, ord.weapon, ord.bone, ord.hitPos, ord.impulse);
                        const CombatDrain kd = dmgSync.tick(now);
                        for (const auto& kOut : kd.outgoingDamage) link.post(encodeEvent(kOut));
                        std::printf("damage: host killed npc=%u and emitted S5.7 Killed\n", unsigned(dmgNpcId));
                    }
                }
            }
            for (const auto& ord : cd.partnerDamage) {
                const auto vr = applyDamageToVitals(dmgHostHp, dmgHostArmour, ord.rawDamage, ord.bone, ord.headshot,
                                                    dmgSync.config().headshotPartnerMult);
                dmgHostHp = vr.newHp;
                std::printf("damage: partner hit applied arm=%.1f hp=%d\n", vr.armourAbsorbed, dmgHostHp);
            }
            for (const auto& kOrd : cd.pedKills) {
                if (kOrd.netId == dmgNpcId) {
                    dmgNpcKilled = true;
                    dmgNpcHp = 0;
                    std::printf("damage: guest confirmed S5.7 Killed for npc=%u\n", unsigned(kOrd.netId));
                }
            }

            if (listen && dmgNpcId != 0) {
                if (const auto* np = entities.find(dmgNpcId); np && np->mine) {
                    EntityFrame nf = np->frame;
                    nf.timeMs = now;
                    if (dmgNpcKilled) nf.pedFlags |= kPedFlagDead;
                    entities.update(dmgNpcId, nf, false);
                }
            }

            PedState ps;
            ps.timeMs = now;
            ps.pos = base;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
            entities.publish(link, entityPacer, havePeerPos ? lastPeerPos : base, now, entityCfg);
        }
        // S5.8 (downed/revive/both-down respawn) & S5.10 (reload sync) scenarios.
        if ((scenario == "downed" || scenario == "reload") && link.state() == Link::State::Connected &&
            (!downTickAt || now - downTickAt >= 50)) {
            downTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{150.f, 260.f, 10.f};
            bool revHold = false;
            bool giveHold = false;
            const float distM = 1.2f;

            if (scenario == "downed") {
                if (!listen) {
                    if (downStep == 0 && now - downStepAt >= 300) {
                        downStep = 1;
                        downStepAt = now;
                        downSync.triggerLocalDown(base, now, false, false, false);
                        std::printf("downed: guest entered Downed (phase 1: waiting for partner revive)\n");
                    } else if (downStep == 1 && downSync.stats().revivesReceived >= 1 &&
                               downSync.localPhase() == DownedPhase::Alive) {
                        downStep = 2;
                        downStepAt = now;
                        std::printf("downed: guest revived and Grace ended\n");
                    } else if (downStep == 2 && now - downStepAt >= 350) {
                        downStep = 3;
                        downStepAt = now;
                        downSync.triggerLocalDown(base, now, false, false, false);
                        std::printf("downed: guest entered Downed #2 (phase 2: Both-Down test)\n");
                    }
                } else {
                    if (downSync.stats().revivesGiven == 0 &&
                        (downSync.peerPhase() == DownedPhase::Downed ||
                         downSync.peerPhase() == DownedPhase::BeingRevived)) {
                        revHold = true;
                    } else if (downSync.stats().revivesGiven >= 1 && downStep == 0 &&
                               downSync.peerPhase() == DownedPhase::Downed) {
                        downStep = 1;
                        downSync.triggerLocalDown(base + Vec3{1.2f, 0.f, 0.f}, now, false, false, false);
                        std::printf("downed: host also went down -> triggering BothDownRespawn\n");
                    }
                }

                const DownedDrain dwd = downSync.tick(now, giveHold, revHold, distM, base);
                for (const auto& evOut : dwd.outgoing) link.post(encodeEvent(evOut));
                for (const auto& act : dwd.actions) {
                    if (act.kind == DownedActionKind::CoopRespawn) downSync.onRespawnCompleted(now);
                }
            } else if (scenario == "reload" && listen) {
                const uint32_t phaseMs = (now - downStepAt) % 1200u;
                CombatState cs;
                cs.timeMs = now;
                cs.weapon = 0x63701876u;
                cs.flags = static_cast<uint8_t>(kArmed | (phaseMs >= 600u ? kReloading : 0u));
                cs.aim = base + Vec3{0.f, 25.f, 1.f};
                Writer wc;
                encode(cs, wc);
                link.send(wc.bytes(), priorityOf(Channel::Combat), 3);
            }

            PedState ps;
            ps.timeMs = now;
            ps.pos = listen ? (base + Vec3{1.2f, 0.f, 0.f}) : base;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S6.1-S6.5 co-op store robbery, hostages, 50/50 loot split & coordinated hideout escape scenario.
        if (scenario == "robbery" && link.state() == Link::State::Connected &&
            (!robTickAt || now - robTickAt >= 100)) {
            robTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{210.f, 320.f, 12.f};
            const Vec3 myPos = listen ? base : (base + Vec3{4.f, 0.f, 0.f});
            const uint32_t elapsed = now - robStepAt;
            const RobberyPhase ph = robSync.phase();

            if (elapsed >= 300 && (ph == RobberyPhase::Idle || ph == RobberyPhase::Threatened || ph == RobberyPhase::Emptying)) {
                robSync.onLocalStoreThreat(10, 42u, base, true, false, 800, now);
            }
            if (!listen && robStep == 0 && elapsed >= 500) {
                robStep = 1;
                robSync.onLocalIntimidate(25, false, myPos, 5.f, true, false, now);
                std::printf("robbery: guest intimidated hostage ped=25\n");
            }
            if (!listen && robStep < 2 && ph == RobberyPhase::LootReady && robSync.activeRobberyId() != 0) {
                robStep = 2;
                const uint32_t rid = robSync.activeRobberyId();
                // Send two back-to-back LootClaims before RTT using robSync's own monotonic seq to verify Host's
                // 32-entry anti-double-loot ring grants the first ($400/$400) and denies the second (LootDeny).
                robSync.claimLoot(rid, 10, 800, base, false, now);
                robSync.claimLoot(rid, 10, 800, base, false, now);
                std::printf("robbery: guest claimed $800 loot + sent duplicate claim probe\n");
            }

            const bool coupledWanted = (ph == RobberyPhase::Threatened || ph == RobberyPhase::Emptying ||
                                        ph == RobberyPhase::LootReady || ph == RobberyPhase::Escaping) &&
                                       !robHideCleared;
            if (ph == RobberyPhase::Escaping && !robHideCleared) {
                // Host hides in interior; Guest swaps to disguised vehicle while unseen.
                robSync.updateEscapeCover(true, listen, !listen, true, now);
            }

            const RobberyDrain rd = robSync.tick(now, coupledWanted);
            for (const auto& evOut : rd.outgoing) link.post(encodeEvent(evOut));
            if (rd.crimeTrigger.active) {
                wantedSeen = true;
                anchor = myPos;
                if (wantedLocalStars < rd.crimeTrigger.minStars) wantedLocalStars = rd.crimeTrigger.minStars;
            }
            if (rd.triggerHideoutClear) {
                robHideCleared = true;
                wantedLocalStars = 0;
                std::printf("robbery: host cleared coupled wanted via S6.5 hideout escape\n");
            }

            PedState ps;
            ps.timeMs = now;
            ps.pos = myPos;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        if ((scenario == "economy" || scenario == "property" || scenario == "inventory") &&
            link.state() == Link::State::Connected && (!econTickAt || now - econTickAt >= 100)) {
            econTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{180.f, -240.f, 14.f};
            const Vec3 myPos = listen ? base : (base + Vec3{3.f, 0.f, 0.f});
            const uint32_t elapsed = now - econStepAt;

            if (scenario == "economy") {
                if (listen && econStep == 0 && elapsed >= 400) {
                    econStep = 1;
                    if (econSync.sendCashTransfer(1500, now)) {
                        auto outEvs = econSync.drainOutgoing();
                        for (const auto& evOut : outEvs) {
                            link.post(encodeEvent(evOut));
                            if (evOut.op == EconomyOp::CashTransfer) link.post(encodeEvent(evOut));
                        }
                        std::printf("economy: host sent $1500 transfer + duplicate probe\n");
                    }
                } else if (listen && econStep == 1 && elapsed >= 1200) {
                    econStep = 2;
                    econSync.sendCashGrant(500, CashGrantSource::RobberySplit, now);
                    econSync.queueProfileDigest(now);
                    std::printf("economy: host sent $500 RobberySplit grant\n");
                } else if (!listen && econStep == 0 && elapsed >= 1800) {
                    econStep = 1;
                    econSync.queueProfileDigest(now);
                }
            } else if (scenario == "property") {
                if (listen && econStep == 0 && elapsed >= 400) {
                    econStep = 1;
                    PropertyRecord sh{};
                    sh.propertyId = EconomySync::makePropertyId(42, base);
                    sh.kind = PropertyKind::Safehouse;
                    sh.interiorId = 42;
                    sh.roomKey = 0x11223344u;
                    sh.entrancePos = base;
                    sh.access = PropertyAccess::InviteOnly;
                    sh.owner = PropertyOwnerRole::Host;
                    sh.flags = kPropFlagHasGarage | kPropFlagUnlocked;
                    sh.name = "Vice Beach Safehouse";
                    econSync.registerProperty(sh, now);

                    PropertyRecord gar{};
                    gar.propertyId = EconomySync::makePropertyId(77, base + Vec3{20.f, 0.f, 0.f});
                    gar.kind = PropertyKind::Garage;
                    gar.interiorId = 77;
                    gar.roomKey = 0x55667788u;
                    gar.entrancePos = base + Vec3{20.f, 0.f, 0.f};
                    gar.access = PropertyAccess::Everyone;
                    gar.owner = PropertyOwnerRole::Host;
                    gar.flags = kPropFlagHasGarage | kPropFlagUnlocked;
                    gar.name = "Ocean Garage";
                    econSync.registerProperty(gar, now);
                    econSync.sendPropertyInvite(sh.propertyId, now);
                    std::printf("property: host registered 2 properties & sent invite\n");
                } else if (!listen && econStep == 0 && econSync.pendingInvite().active &&
                           !econSync.pendingInvite().outgoing) {
                    econStep = 1;
                    econSync.replyPropertyInvite(true, now);
                    econSync.setGarageVehicle({0, 0x1122334455667788ull, "LUZ01", 1, 2, 0, "Slot 1"});
                    econSync.setGarageVehicle({1, 0x8877665544332211ull, "LUZ02", 3, 4, 0, "Slot 2"});
                    econSync.queueProfileDigest(now);
                    std::printf("property: guest accepted invite & saved 2 garage slots\n");
                }
            } else if (scenario == "inventory") {
                if (listen && econStep == 0 && elapsed >= 400) {
                    econStep = 1;
                    if (econSync.sendItemTransfer(ItemKind::Medkit, 0, 2, ItemTransferMode::GiveDirect, myPos, now)) {
                        auto outEvs = econSync.drainOutgoing();
                        for (const auto& evOut : outEvs) {
                            link.post(encodeEvent(evOut));
                            if (evOut.op == EconomyOp::ItemTransfer) link.post(encodeEvent(evOut));
                        }
                        std::printf("inventory: host sent 2x Medkit + duplicate probe\n");
                    }
                } else if (!listen && econStep == 0 && elapsed >= 1200) {
                    econStep = 1;
                    econSync.sendItemTransfer(ItemKind::Snack, 0, 1, ItemTransferMode::GiveDirect, myPos, now);
                    std::printf("inventory: guest sent 1x Snack to host\n");
                }
            }

            econSync.tick(now);
            for (const auto& evOut : econSync.drainOutgoing()) link.post(encodeEvent(evOut));

            PedState ps;
            ps.timeMs = now;
            ps.pos = myPos;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S7.2 (shops), S7.4 (weapon attachments/flashlight), S7.5 (workshops) & S7.6 (safehouses/sleep/garage).
        if (scenario == "shops" && link.state() == Link::State::Connected && (!shopTickAt || now - shopTickAt >= 100)) {
            shopTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{300.f, 410.f, 14.f};
            const Vec3 myPos = listen ? base : (base + Vec3{5.f, 0.f, 0.f});
            const uint32_t elapsed = now - shopStepAt;

            if (!listen) {
                if (shopStep == 0 && elapsed >= 300) {
                    shopStep = 1;
                    shopSync.updateLocalShop(true, true, ShopKind::Weapon, 101, myPos, now);
                    shopSync.recordLocalPurchase(ShopKind::Weapon, 0x63701876u, 250, true, true, myPos, now);
                    shopSync.updateLocalWeaponMods(0x63701876u, 2, {0xAA110001u, 0xBB220002u, 0xCC330003u}, true, true,
                                                   now);
                } else if (shopStep == 1 && elapsed >= 1200) {
                    shopStep = 2;
                    shopSync.updateLocalWorkshop(true, 44, 202, myPos, now);
                    shopSync.recordLocalWorkshopService(WorkshopServiceKind::Repair, 44, kFallbackCostRepair, true,
                                                        true, 0, myPos, now);
                } else if (shopStep == 2 && elapsed >= 1800) {
                    shopStep = 3;
                    shopSync.recordLocalWorkshopService(WorkshopServiceKind::Wash, 44, kFallbackCostWash, true, true, 0,
                                                        myPos, now);
                    shopSync.noteGarageRecall(1, 44, 0x17E47FD641C94862ull, myPos, now);
                    shopSync.askSleep(6, now);
                }
            } else {
                if (shopStep == 0 && elapsed >= 600) {
                    shopStep = 1;
                    shopSync.updateLocalSafehouse(true, 303, 0x99887766u, myPos, now);
                    shopSync.sendSafehouseInvite(303, myPos, now);
                    shopSync.updateLocalWeaponMods(0x63701876u, 1, {0xDD440004u}, false, false, now);
                } else if (shopStep == 1 && shopSync.stats(now).sleepPeerAsked) {
                    shopStep = 2;
                    shopSync.askSleep(6, now);  // Host agrees -> SleepCommit +6 h
                }
            }

            const ShopDrain sd = shopSync.tick(now);
            for (const auto& evOut : sd.outgoing) link.post(encodeEvent(evOut));
            for (const auto& wmOut : sd.outgoingWeaponMods) link.post(encodeEvent(wmOut));
            if (sd.advanceClockHours > 0)
                std::printf("shops: host committed co-op sleep +%u h\n", unsigned(sd.advanceClockHours));

            PedState ps;
            ps.timeMs = now;
            ps.pos = myPos;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        if (scenario == "mission" && link.state() == Link::State::Connected &&
            (!missionTickAt || now - missionTickAt >= 100)) {
            missionTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{310.f, -180.f, 14.f};
            const Vec3 myPos = listen ? base : (base + Vec3{320.f, 0.f, 0.f});
            const uint32_t elapsed = now - missionStepAt;

            if (listen) {
                if (missionStep == 0 && elapsed >= 500) {
                    missionStep = 1;
                    HostMissionSample hs{};
                    hs.missionFlag = true;
                    hs.missionHud = true;
                    hs.cutscenePlaying = true;
                    hs.missionEntities = 4;
                    hs.scriptHash = 0x55443322u;
                    hs.flowDigest = 0x8282000011223344ull;
                    hs.hostPos = base;
                    // Drive past 600 ms hysteresis cleanly.
                    missionSync.observeHost(hs, now);
                    missionSync.observeHost(hs, now + 650);
                    missionSync.setObjective(base + Vec3{40.f, 15.f, 0.f}, 10.f, 1, "Meet Lucia at the dock", now + 660);
                    auto outEvs = missionSync.drainOutgoing();
                    for (const auto& evOut : outEvs) {
                        link.post(encodeEvent(evOut));
                        if (evOut.op == MissionOp::Start) link.post(encodeEvent(evOut));  // dedup probe!
                    }
                    std::printf("mission: host started mission + cutscene + invite + duplicate probe\n");
                } else if (missionStep == 1 && elapsed >= 1800) {
                    missionStep = 2;
                    HostMissionSample hs{};
                    hs.missionFlag = true;
                    hs.missionHud = true;
                    hs.cutscenePlaying = false;
                    hs.missionEntities = 4;
                    hs.hostPos = base;
                    missionSync.observeHost(hs, now + 700);
                    std::printf("mission: host exited cutscene -> Active\n");
                } else if (missionStep == 2 && elapsed >= 3200) {
                    missionStep = 3;
                    missionSync.endManualMission(MissionOutcome::Passed, now + 700);
                    std::printf("mission: host ended mission (Passed)\n");
                }
            } else {
                if (missionStep == 0 && elapsed >= 150 && !missionSync.active()) {
                    missionStep = 1;
                    missionSync.observeGuest(true, false, 0x9988u, now);  // stray solo trigger -> GuestConflict!
                    std::printf("mission: guest triggered stray solo mission -> sent GuestConflict\n");
                }
                if (missionSync.pendingInvite().active && !missionSync.pendingInvite().outgoing) {
                    missionSync.replyInvite(true, 320, now);
                    std::printf("mission: guest accepted 30 s SkyCam flight invite\n");
                }
            }

            missionSync.tick(now);
            for (const auto& evOut : missionSync.drainOutgoing()) link.post(encodeEvent(evOut));

            PedState ps;
            ps.timeMs = now;
            ps.pos = base + Vec3{listen ? 0.f : 6.f, 0.f, 0.f};
            ps.model = listen ? 0x9001u : 0x9002u;
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        if (scenario == "dialogue" && link.state() == Link::State::Connected &&
            (!dlgTickAt || now - dlgTickAt >= 100)) {
            dlgTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{240.f, -150.f, 12.f};
            const uint32_t elapsed = now - dlgStepAt;

            if (listen) {
                if (dlgStep == 0 && elapsed >= 350) {
                    dlgStep = 1;
                    dlgSync.observeLocal(true, true, 0xCAFEF00Du, 3, "Lucia", now);
                    dlgSync.sendLine("Lucia", "Wache am Hintereingang — bleib kurz in Deckung!", 0x11223344u, 5500,
                                     kDlgFlagScripted | kDlgFlagManualTest, now);
                    auto out = dlgSync.drainOutgoing();
                    for (const auto& evOut : out) {
                        link.post(encodeEvent(evOut));
                        if (evOut.op == DialogueOp::Line) link.post(encodeEvent(evOut));  // intentional duplicate probe
                    }
                    std::printf("dialogue: host sent phone+conv+lines (+ duplicate probe)\n");
                } else if (dlgStep == 1 && elapsed >= 2200) {
                    dlgStep = 2;
                    dlgSync.observeLocal(false, false, 0, 0, "Lucia", now);
                    dlgSync.observeLocal(false, false, 0, 0, "Lucia", now + 900);
                    for (const auto& evOut : dlgSync.drainOutgoing()) link.post(encodeEvent(evOut));
                    std::printf("dialogue: host ended conversation & phone call\n");
                }
            } else {
                const auto replays = dlgSync.drainSpeechReplays();
                if (!replays.empty()) {
                    std::printf("dialogue: guest queued %zu speech replay(s)\n", replays.size());
                }
                if (dlgStep == 0 && dlgSync.stats().linesRecv >= 2) {
                    dlgStep = 1;
                    dlgSync.sendLine("Jason", "Verstanden, ich sichere die Strasse.", 0x55667788u, 4500,
                                     kDlgFlagScripted, now);
                    for (const auto& evOut : dlgSync.drainOutgoing()) link.post(encodeEvent(evOut));
                    std::printf("dialogue: guest replied with partner line\n");
                }
            }
            dlgSync.tick(now);
            for (const auto& evOut : dlgSync.drainOutgoing()) link.post(encodeEvent(evOut));

            PedState ps;
            ps.timeMs = now;
            ps.pos = base + Vec3{listen ? 0.f : 5.f, 0.f, 0.f};
            ps.model = listen ? 0x9001u : 0x9002u;
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        if (scenario == "story_save" && link.state() == Link::State::Connected &&
            (!missionTickAt || now - missionTickAt >= 100)) {
            missionTickAt = now;
            const Vec3 base = stand ? standAt : Vec3{360.f, -210.f, 15.f};
            const uint32_t elapsed = now - missionStepAt;

            if (listen) {
                if (missionStep == 0 && elapsed >= 350) {
                    missionStep = 1;
                    missionSync.startManualMission("Pier Heist", base, now);
                    missionSync.setFarMissionEntityCount(5);
                    std::printf("story_save: host started mission (far=5)\n");
                } else if (missionStep == 1 && elapsed >= 1400) {
                    missionStep = 2;
                    missionSync.endManualMission(MissionOutcome::Passed, now);
                    std::printf("story_save: host passed mission -> auto SaveCheckpoint\n");
                } else if (missionStep == 2 && elapsed >= 2800) {
                    missionStep = 3;
                    missionSync.requestSaveCheckpoint(SaveReason::Manual, 0x8100FACEULL, "Manual Checkpoint", now);
                    std::printf("story_save: host sent manual SaveCheckpoint\n");
                }
            } else {
                uint32_t saveSeq = 0;
                SaveReason reason = SaveReason::HostSave;
                std::string label;
                if (missionSync.takePendingGuestSave(&saveSeq, &reason, &label)) {
                    const uint64_t digest = 0xC00B000000000000ULL | static_cast<uint64_t>(saveSeq);
                    missionSync.sendSaveAck(saveSeq, true, digest);
                    std::printf("story_save: guest saved CoopProfile seq=%u reason=%u digest=0x%llX\n", saveSeq,
                                unsigned(reason), static_cast<unsigned long long>(digest));
                }
            }
            missionSync.tick(now);
            for (const auto& evOut : missionSync.drainOutgoing()) link.post(encodeEvent(evOut));

            PedState ps;
            ps.timeMs = now;
            ps.pos = base + Vec3{listen ? 0.f : 8.f, 0.f, 0.f};
            ps.model = listen ? 0x9001u : 0x9002u;
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S8.1*/S8.4*/S8.7/S8.8/S8.9 story co-op scenario over real encrypted UDP.
        if (scenario == "storycoop" && link.state() == Link::State::Connected && now - storyCoopTickAt >= 50) {
            storyCoopTickAt = now;
            const uint32_t elapsed = now - storyCoopStepAt;
            const Vec3 base = stand ? standAt : Vec3{120.f, -240.f, 12.f};
            const Vec3 myPos = listen ? base : (base + Vec3{4.f, 0.f, 0.f});
            anchor = myPos;

            if (listen) {
                if (storyCoopStep == 0 && elapsed >= 300) {
                    storyCoopStep = 1;
                    storyCoopSync.setLocalDigest(0x81001122ull, 0xABCD0001ull, false, false, true, 65536, now);
                    storyCoopSync.updateHostCompanion(true, CompanionTaskKind::Combat, base + Vec3{14.f, 6.f, 0.f}, 0,
                                                      "Cover alley", now);
                } else if (storyCoopStep == 1 && elapsed >= 900) {
                    storyCoopStep = 2;
                    storyCoopSync.startManualCutscene(0, base, 90.f, "Vice Heist Intro", now);
                } else if (storyCoopStep == 2 && elapsed >= 1900) {
                    storyCoopStep = 3;
                    storyCoopSync.requestSkipCutscene(now);
                } else if (storyCoopStep == 3 && elapsed >= 2600) {
                    storyCoopStep = 4;
                    std::vector<MissionObjectiveBlip> blips;
                    for (int i = 0; i < 4; ++i) {
                        MissionObjectiveBlip b;
                        b.pos = base + Vec3{80.f * (i + 1), -30.f * i, 0.f};
                        b.radiusM = 12.f;
                        b.flags = (i == 0) ? (kObjBlipFlagPrimary | kObjBlipFlagRoute) : 0u;
                        blips.push_back(b);
                    }
                    storyCoopSync.setHostObjectives(blips, "Secure the docks", now);
                    storyCoopSync.triggerCheckpointReset(base + Vec3{40.f, 10.f, 0.f}, 1.1f,
                                                         CheckpointReason::Checkpoint, "Docks Entry", now);
                } else if (storyCoopStep == 4 && elapsed >= 3300) {
                    storyCoopStep = 5;
                    storyCoopSync.setManualSoloMission(true, 42, "Solo infiltration", now);
                } else if (storyCoopStep == 5 && elapsed >= 5200) {
                    storyCoopStep = 6;
                    storyCoopSync.setManualSoloMission(false, 42, "", now);
                }

                StorySyncState st;
                const float ang = static_cast<float>(elapsed) * 0.001f;
                if (storyCoopSync.buildStreamFrame(now, true, base + Vec3{std::cos(ang) * 5.f, std::sin(ang) * 5.f, 3.f},
                                                   {-0.15f, 0.f, ang}, 58.f, st)) {
                    Writer ws;
                    encode(st, ws);
                    link.send(ws.bytes(), static_cast<uint8_t>(Channel::Self), kStorySyncStateKey);
                }
            } else {
                const auto st = storyCoopSync.stats(now);
                if (storyCoopStep == 0 && elapsed >= 400) {
                    storyCoopStep = 1;
                    storyCoopSync.setLocalDigest(0x81009999ull, 0xABCD0001ull, true, true, true, 65536, now);
                    storyCoopSync.noteGuestSaveStaged(SaveStageState::Staged, 0xABCD0001ull, "staged-guarded", now);
                }
                if (!storyCoopGuestSkipSent && st.cutsceneMode != CutscenePlaybackMode::Idle && elapsed >= 1300) {
                    storyCoopGuestSkipSent = true;
                    storyCoopSync.requestSkipCutscene(now);
                }
                if (!storyCoopGuestToggledSpec && st.spectating && st.spectateCamFresh && elapsed >= 4200) {
                    storyCoopGuestToggledSpec = true;
                    storyCoopSync.toggleSpectatorMode(now);
                    storyCoopSync.toggleSpectatorMode(now);
                }
            }

            const auto dr = storyCoopSync.tick(now);
            for (const auto& c : dr.outgoingCutscenes) link.post(encodeEvent(c));
            for (const auto& e : dr.outgoingEvents) link.post(encodeEvent(e));

            PedState ps;
            ps.timeMs = now;
            ps.pos = myPos;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S9.2 / S9.3: interiors, portal-tracker refresh & independent parallel side activities on Ev::Presence (25).
        if (scenario == "presence" && link.state() == Link::State::Connected && now - presenceTickAt >= 50) {
            presenceTickAt = now;
            const uint32_t elapsed = now - presenceStepAt;
            const Vec3 interiorPos{240.f, -880.f, 30.f};
            const Vec3 guestActPos{-420.f, 1150.f, 325.f};
            const Vec3 myPos = listen ? interiorPos : (elapsed >= 1600 && elapsed < 3600 ? interiorPos : guestActPos);

            if (listen) {
                // Host S9.2: enter interior 101 room 0x10 -> cross doorway to room 0x20 -> exit outdoors.
                if (presenceStep == 0 && elapsed >= 200) {
                    presenceSync.observeLocalInterior(101, 0x10u, interiorPos, now);
                    if (elapsed >= 500) presenceStep = 1;
                } else if (presenceStep == 1 && elapsed >= 1200) {
                    presenceSync.observeLocalInterior(101, 0x20u, interiorPos + Vec3{4.f, 0.f, 0.f}, now);
                    if (elapsed >= 1550) presenceStep = 2;
                } else if (presenceStep == 2 && elapsed >= 2800) {
                    // Host S9.3: start StreetRace in parallel while guest is running Fishing/Hunting or ArcadeBar.
                    presenceStep = 3;
                    presenceSync.startManualActivity(SideActivityKind::StreetRace, "Vice Beach Sprint", 0, interiorPos,
                                                     now);
                    presenceSync.sendInvite(interiorPos, 101, "Vice Beach Sprint", now);
                } else if (presenceStep == 3 && elapsed >= 3900) {
                    presenceSync.observeLocalInterior(0, 0, interiorPos + Vec3{20.f, 0.f, 0.f}, now);
                    if (elapsed >= 4250) presenceStep = 4;
                } else if (presenceStep == 4 && elapsed >= 4700) {
                    presenceStep = 5;
                    presenceSync.endManualActivity(2500, true, now);
                }
            } else {
                // Guest S9.2 + S9.3:
                // 1) Start independent HuntingFishing side activity BEFORE entering interior (parallel non-interference).
                // 2) Enter same interior 101 room 0x20 -> verify sameInterior & portal refresh.
                // 3) Accept host's 30 s SkyCam activity invite.
                // 4) Exit interior outdoors & finish own activity with score.
                if (presenceStep == 0 && elapsed >= 400) {
                    presenceStep = 1;
                    presenceSync.startManualActivity(SideActivityKind::HuntingFishing, "Keys Deep-Sea Fishing", 0,
                                                     guestActPos, now);
                } else if (presenceStep == 1 && elapsed >= 1700) {
                    presenceSync.observeLocalInterior(101, 0x20u, interiorPos + Vec3{2.f, 1.f, 0.f}, now);
                    if (elapsed >= 2050) presenceStep = 2;
                } else if (presenceStep == 2 && elapsed >= 3700) {
                    presenceSync.observeLocalInterior(0, 0, guestActPos, now);
                    if (elapsed >= 4050) presenceStep = 3;
                } else if (presenceStep == 3 && elapsed >= 4800) {
                    presenceStep = 4;
                    presenceSync.endManualActivity(1400, false, now);
                }
                if (!presenceGuestRepliedInvite && presenceSync.pendingInvite().active &&
                    !presenceSync.pendingInvite().outgoing) {
                    presenceGuestRepliedInvite = true;
                    Vec3 target{};
                    presenceSync.replyInvite(true, now, &target);
                }
            }

            const auto dr = presenceSync.tick(now);
            for (const auto& ev : dr.outgoing) link.post(encodeEvent(ev));
            if (dr.pinInterior) {
                presenceSync.noteInteriorPinChange(true);
                presencePinsObserved++;
            }
            if (dr.unpinInterior) {
                presenceSync.noteInteriorPinChange(false);
                presenceUnpinsObserved++;
            }
            if (dr.refreshPuppetPortal) presencePortalRefreshesObserved++;
            const auto pst = presenceSync.stats(now);
            if (pst.sameInterior) presenceSameInteriorSeen = true;
            if (pst.parallelActivitiesActive) presenceParallelSeen = true;

            PedState ps;
            ps.timeMs = now;
            ps.pos = myPos;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S2.8: bidirectional ambient speech sync on Ev::Speech (12), verifying dedup ring & 35 m hearing range filter.
        if (scenario == "speech" && link.state() == Link::State::Connected && now - speechTickAt >= 50) {
            speechTickAt = now;
            const uint32_t elapsed = now - speechStepAt;
            const Vec3 nearPos{100.f, 200.f, 30.f};
            const Vec3 farPos{180.f, 200.f, 30.f};  // 80 m away -> exceeds 35 m hearing threshold
            speechLocalPos = listen ? nearPos : (elapsed >= 2400 ? farPos : nearPos);

            SpeechEvent spEv;
            if (listen) {
                if (speechStep == 0 && elapsed >= 300) {
                    speechStep = 1;
                    if (speechSync.makeTestEvent(0x6D36D6C7u, now, spEv)) {
                        link.post(encodeEvent(spEv));
                        link.post(encodeEvent(spEv));  // intentional duplicate to verify guest dedup ring
                    }
                } else if (speechStep == 1 && elapsed >= 1300) {
                    speechStep = 2;
                    if (speechSync.makeTestEvent(0xC62D4D3Fu, now, spEv)) link.post(encodeEvent(spEv));
                } else if (speechStep == 2 && elapsed >= 2200) {
                    speechStep = 3;
                    if (speechSync.makeTestEvent(0xA4B5C6D7u, now, spEv)) link.post(encodeEvent(spEv));
                }
            } else {
                if (speechStep == 0 && elapsed >= 400) {
                    speechStep = 1;
                    if (speechSync.makeTestEvent(0x11223344u, now, spEv)) link.post(encodeEvent(spEv));
                } else if (speechStep == 1 && elapsed >= 1400) {
                    speechStep = 2;
                    if (speechSync.makeTestEvent(0x22334455u, now, spEv)) link.post(encodeEvent(spEv));
                } else if (speechStep == 2 && elapsed >= 3100) {
                    speechStep = 3;
                    if (speechSync.makeTestEvent(0x33445566u, now, spEv)) link.post(encodeEvent(spEv));
                } else if (speechStep == 3 && elapsed >= 3900) {
                    speechStep = 4;
                    if (speechSync.makeTestEvent(0x44556677u, now, spEv)) link.post(encodeEvent(spEv));
                }
            }

            PedState ps;
            ps.timeMs = now;
            ps.pos = speechLocalPos;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S12.4* Autonomous companion brain (new default mode when no explicit --scenario / echo / play / --stand).
        if (companionMode && link.state() == Link::State::Connected && !pausedNow && now - compTickAt >= 33) {
            compTickAt = now;
            if (!chatReply.empty()) {
                chatSay(chatReply, now);
                chatReply.clear();
            }
            CompanionOutput cout;
            companion.tick(now, cout);
            if (cout.valid) {
                cout.ped.model = lead;
                Writer wp;
                encode(cout.ped, wp);
                sendSample(wp.bytes());
            }
            if (cout.emitCombat) {
                Writer wc;
                encode(cout.combat, wc);
                link.send(wc.bytes(), priorityOf(Channel::Combat), 3);
            }
            for (const auto& va : cout.vehicleActions) link.post(encodeEvent(va));
            for (const auto& de : cout.downedEvents) link.post(encodeEvent(de));
            for (const auto& pe : cout.presenceEvents) link.post(encodeEvent(pe));
        }
        // S12.4* Scripted peer driver for automated 2-process UDP testing (tools/test-companion.py).
        if (companionDriver && link.state() == Link::State::Connected && now - compDriverTickAt >= 33) {
            compDriverTickAt = now;
            const uint32_t el = now - compDriverStart;
            PedState ps;
            ps.timeMs = now;
            ps.model = lead;
            if (el < 1000) {
                // Phase 1: stand still near companion (< 20 m -> stays Idle).
                ps.pos = {100.f, 200.f, 30.f};
                ps.move = Move::Still;
            } else if (el < 3800) {
                // Phase 2: walk 28 m around an L-shaped corner with climbing Z so companion follows breadcrumbs.
                const float f = static_cast<float>(el - 1000) / 2800.f;
                if (f < 0.5f) {
                    const float t = f * 2.f;
                    ps.pos = {100.f + 18.f * t, 200.f, 30.f};
                    ps.heading = -1.5708f;
                } else {
                    const float t = (f - 0.5f) * 2.f;
                    ps.pos = {118.f, 200.f + 16.f * t, 30.f + 2.f * t};
                    ps.heading = 0.f;
                }
                ps.move = Move::Run;
            } else if (el < 12500) {
                // Phase 3: spawn shared S3.1 vehicle and wait parked until companion claims & boards, then drive 10 m.
                const float t = compDriverGranted ? std::clamp(static_cast<float>(el - 10200) / 2000.f, 0.f, 1.f) : 0.f;
                const Vec3 carPos = {118.f + 10.f * t, 216.f, 32.f};
                if (compDriverVehId == 0) {
                    Description d;
                    d.kind = Thing::Vehicle;
                    d.model = 0x58B6592Cull;
                    EntityFrame fr;
                    fr.pos = carPos;
                    fr.timeMs = now;
                    fr.seats = 1;
                    compDriverVehId = entities.add(d, fr, EntityPriority::PlayerVehicle);
                } else {
                    EntityFrame fr;
                    fr.pos = carPos;
                    fr.timeMs = now;
                    fr.seats = compDriverGranted ? 3 : 1;
                    entities.update(compDriverVehId, fr, false);
                }
                entities.publish(link, entityPacer, lastPeerPos, now);
                ps.pos = carPos;
                ps.move = Move::Vehicle;
                ps.sharedVehicle = true;
                ps.vehicle = compDriverVehId;
                ps.seat = 0;
            } else if (el < 14000) {
                // Phase 4: exit vehicle -> companion sends SeatRelease after 600 ms.
                ps.pos = {128.f, 216.f, 32.f};
                ps.move = Move::Still;
                if (compDriverVehId != 0) entities.publish(link, entityPacer, lastPeerPos, now);
            } else {
                // Phase 5: go Downed (S5.8) -> companion approaches and runs ReviveStart -> 2 s -> ReviveComplete!
                ps.pos = {128.f, 216.f, 32.f};
                ps.move = Move::Still;
                if (compDriverStep == 0) {
                    compDriverStep = 1;
                    DownedEvent de;
                    de.op = DownedOp::Downed;
                    de.seq = 1;
                    de.pos = ps.pos;
                    de.bleedoutMs = 20000;
                    link.post(encodeEvent(de));
                }
            }
            Writer wp;
            encode(ps, wp);
            sendSample(wp.bytes());
        }
        // S14: target-focus interactions scenario (Ev::Interaction = 32) for tools/test-interaction.py & port 27338.
        if (interactionScenario && link.state() == Link::State::Connected && now - intTickAt >= 50) {
            intTickAt = now;
            if (intStart == 0) intStart = now ? now : 1u;
            const uint32_t el = now - intStart;
            if (!listen) {
                InteractionEvent ev;
                if (intStep == 0 && el >= 400) {
                    intStep = 1;
                    if (interactionCtrl.makeOutgoing(InteractionOp::Greet, 0, 1, 0xCAFEBABEu, 0, now, ev))
                        link.post(encodeEvent(ev));
                    // Deliberate rapid burst within 50 ms to verify RateLimiter blocks spam.
                    (void)interactionCtrl.makeOutgoing(InteractionOp::Greet, 0, 2, 0, 0, now + 20u, ev);
                } else if (intStep == 1 && el >= 1000) {
                    intStep = 2;
                    if (interactionCtrl.makeOutgoing(InteractionOp::CompanionHold, kIntFlagHold, 0, 0, 1, now, ev))
                        link.post(encodeEvent(ev));
                } else if (intStep == 2 && el >= 1500) {
                    intStep = 3;
                    // Deliberate corrupt Ev::Interaction frame (invalid op=9, reserved flags, seq=0).
                    std::vector<uint8_t> corrupt = {static_cast<uint8_t>(Msg::Event),
                                                    static_cast<uint8_t>(Ev::Interaction),
                                                    9u, 0xFFu, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                    link.post(corrupt);
                } else if (intStep == 3 && el >= 2000) {
                    intStep = 4;
                    if (interactionCtrl.makeOutgoing(InteractionOp::CompanionHold, 0, 0, 0, 0, now, ev))
                        link.post(encodeEvent(ev));
                } else if (intStep == 4 && el >= 2500) {
                    intStep = 5;
                    if (interactionCtrl.makeOutgoing(InteractionOp::ActionHint, 0, 1, 0, 500, now, ev))
                        link.post(encodeEvent(ev));
                }
            }
            PedState ps;
            ps.timeMs = now;
            ps.pos = listen ? Vec3{100.f, 200.f, 30.f} : Vec3{102.5f, 200.f, 30.f};
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S16: interactive map UI, independent dual waypoints, passenger adoption & FollowPartner (Ev::MapUi = 33, port 27339).
        if (mapuiScenario && link.state() == Link::State::Connected && now - mapUiTickAt >= 50) {
            mapUiTickAt = now;
            if (mapUiStart == 0) mapUiStart = now ? now : 1u;
            const uint32_t el = now - mapUiStart;
            const float hostX = 100.f + (static_cast<float>(el) * 0.025f);  // moves 25 m/s -> triggers FollowPartner updates
            const Vec3 hostPos{hostX, 200.f, 30.f};
            const Vec3 guestPos{10.f, 10.f, 20.f};
            auto postMapActions = [&](const MapUiTickActions& act) {
                if (act.setNativeWaypoint) {
                    mapUiLocalWpActive = true;
                    mapUiLocalWpPos = act.targetWaypointPos;
                } else if (act.clearNativeWaypoint) {
                    mapUiLocalWpActive = false;
                    mapUiLocalWpPos = {};
                }
                for (const auto& oe : act.outgoingEvents) link.post(encodeEvent(oe));
            };

            if (listen) {
                if (mapUiStep == 0 && el >= 350) {
                    mapUiStep = 1;
                    mapUiLocalWpActive = true;
                    mapUiLocalWpPos = {850.f, -420.f, 22.f};
                } else if (mapUiStep == 1 && el >= 1800) {
                    mapUiStep = 2;
                    mapUiLocalWpActive = true;
                    mapUiLocalWpPos = {1120.f, -640.f, 25.f};
                }
            } else {
                if (mapUiStep == 0 && el >= 400) {
                    mapUiStep = 1;
                    mapUiLocalWpActive = true;
                    mapUiLocalWpPos = {-250.f, 400.f, 15.f};
                } else if (mapUiStep == 1 && el >= 950) {
                    mapUiStep = 2;
                    postMapActions(mapUiCtrl.triggerFollowPartner(true, hostPos, true, now));
                } else if (mapUiStep == 2 && el >= 1450) {
                    mapUiStep = 3;
                    // Deliberate corrupt Ev::MapUi frame (invalid op=9, reserved flags, seq=0).
                    std::vector<uint8_t> corrupt = {static_cast<uint8_t>(Msg::Event), static_cast<uint8_t>(Ev::MapUi),
                                                    9u, 0xFFu, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
                    link.post(corrupt);
                } else if (mapUiStep == 3 && el >= 2000) {
                    mapUiStep = 4;
                    // Stop follow cleanly and enter shared car as passenger -> triggers lossless passenger adoption.
                    postMapActions(mapUiCtrl.stopFollowPartner(false, now));
                    mapUiLocalWpActive = true;
                    mapUiLocalWpPos = {-250.f, 400.f, 15.f};
                    mapUiSameVeh = true;
                } else if (mapUiStep == 4 && el >= 2700) {
                    mapUiStep = 5;
                    // Exit shared car -> triggers lossless own waypoint restoration.
                    mapUiSameVeh = false;
                } else if (mapUiStep == 5 && el >= 3100) {
                    mapUiStep = 6;
                    // 1-click adopt partner waypoint dot -> sends RouteAck.
                    postMapActions(mapUiCtrl.triggerAdoptPartnerWaypoint(true, now));
                }
            }

            MapUiInput mi{};
            mi.connected = true;
            mi.localValid = true;
            mi.localPos = listen ? hostPos : guestPos;
            mi.localWpActive = mapUiLocalWpActive;
            mi.localWpPos = mapUiLocalWpPos;
            mi.sameVehicle = mapUiSameVeh;
            mi.localIsDriver = listen;
            mi.partnerValid = true;
            mi.partnerPos = listen ? guestPos : hostPos;
            postMapActions(mapUiCtrl.tick(mi, now));

            PedState ps;
            ps.timeMs = now;
            ps.pos = listen ? hostPos : guestPos;
            ps.move = listen ? Move::Run : Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S15: In-Game Smartphone, BuckMe Co-op & Cross-Save Trade Bridge (Ev::PhoneTrade = 34, port 27340).
        if (phoneTradeScenario && link.state() == Link::State::Connected && now - phoneTradeTickAt >= 50) {
            phoneTradeTickAt = now;
            if (phoneTradeStart == 0) phoneTradeStart = now ? now : 1u;
            const uint32_t el = now - phoneTradeStart;

            if (listen) {
                auto sendOffer = [&](const PhoneTradeRequest& req, float distM, bool saveDup) {
                    const uint64_t tx = phoneTradeCtrl.beginOutgoing(now, req, distM, false);
                    if (tx == 0) return;
                    PhoneTradeEvent off{};
                    if (phoneTradeCtrl.markOutgoingDebited(tx, now, false, off)) {
                        auto pkt = encodeEvent(off);
                        if (saveDup) phoneTradeDupPkt = pkt;
                        link.post(std::move(pkt));
                    }
                };
                if (phoneTradeStep == 0 && el >= 350) {
                    phoneTradeStep = 1;
                    PhoneTradeRequest req{};
                    req.kind = PhoneTradeKind::BuckMeBank;
                    req.cashAmount = 2500u;
                    req.note = "Beute-Anteil";
                    sendOffer(req, 1200.f, true);  // Map-wide BuckMe!
                } else if (phoneTradeStep == 1 && el >= 1100 && !phoneTradeDupPkt.empty()) {
                    phoneTradeStep = 2;
                    link.post(phoneTradeDupPkt);  // Duplicate txId anti-dupe test!
                } else if (phoneTradeStep == 2 && el >= 1650) {
                    phoneTradeStep = 3;
                    PhoneTradeRequest req{};
                    req.kind = PhoneTradeKind::PocketCash;
                    req.cashAmount = 500u;
                    req.note = "Bar";
                    sendOffer(req, 3.0f, false);
                } else if (phoneTradeStep == 3 && el >= 2250) {
                    phoneTradeStep = 4;
                    PhoneTradeRequest req{};
                    req.kind = PhoneTradeKind::Weapon;
                    req.weapon.weaponHash = 0x63701876u;
                    req.weapon.ammoTypeHash = 0x743D4F54u;
                    req.weapon.clipAmmo = 15u;
                    req.weapon.reserveAmmo = 90u;
                    req.weapon.attachments = {0x1111u, 0x2222u, 0x3333u};
                    req.note = "Duke 1922";
                    sendOffer(req, 3.0f, false);
                } else if (phoneTradeStep == 4 && el >= 2950) {
                    phoneTradeStep = 5;
                    PhoneTradeRequest req{};
                    req.kind = PhoneTradeKind::Weapon;
                    req.weapon.weaponHash = 0x9FCAD864u;
                    req.weapon.ammoTypeHash = 0x743D4F54u;
                    req.weapon.clipAmmo = 12u;
                    req.weapon.reserveAmmo = 48u;
                    req.weapon.attachments = {0x4444u};
                    sendOffer(req, 3.0f, false);  // Guest declines -> rollback!
                } else if (phoneTradeStep == 5 && el >= 3650) {
                    phoneTradeStep = 6;
                    PhoneTradeRequest req{};
                    req.kind = PhoneTradeKind::Ammo;
                    req.ammoTypeHash = 0x743D4F54u;
                    req.ammoCount = 30u;
                    sendOffer(req, 3.0f, false);
                }
            } else {
                if (phoneTradeStep == 0 && el >= 700) {
                    phoneTradeStep = 1;
                    PhoneTradeEvent st{};
                    st.op = PhoneTradeOp::StatusSync;
                    st.flags = kPhoneFlagPhoneOpen | kPhoneFlagBuckMeOpen;
                    link.post(encodeEvent(st));
                    // Deliberate corrupt Ev::PhoneTrade frame (invalid op=9, reserved flags=0xFF).
                    std::vector<uint8_t> corrupt = {static_cast<uint8_t>(Msg::Event),
                                                    static_cast<uint8_t>(Ev::PhoneTrade),
                                                    9u, 1u, 0u, 0xFFu, 0, 0, 0, 0, 0, 0, 0, 0};
                    link.post(corrupt);
                }
            }

            std::vector<PhoneTradeEvent> ptWire;
            std::vector<PhoneTradeAction> ptRb;
            phoneTradeCtrl.tick(now, ptWire, ptRb);
            for (const auto& ev : ptWire) link.post(encodeEvent(ev));

            PedState ps;
            ps.timeMs = now;
            ps.pos = listen ? Vec3{100.f, 200.f, 30.f} : Vec3{103.f, 200.f, 30.f};
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        // S12.6* Automated desync self-healing scenario (Ev::Resync = 26) for tools/test-resync.py.
        if (resyncScenario && link.state() == Link::State::Connected && now - resyncTickAt >= 50) {
            resyncTickAt = now;
            const uint32_t el = now - resyncStart;
            const Vec3 pos = listen ? Vec3{100.f, 200.f, 30.f} : Vec3{104.f, 200.f, 30.f};
            if (listen) {
                if (resyncStep == 0 && el >= 200) {
                    resyncStep = 1;
                    Description d;
                    d.kind = Thing::Vehicle;
                    d.model = 0x58B6592Cull;
                    EntityFrame f1;
                    f1.pos = {105.f, 205.f, 30.f};
                    f1.timeMs = now;
                    resyncCar1 = entities.add(d, f1, EntityPriority::Interacted);
                    EntityFrame f2;
                    f2.pos = {112.f, 205.f, 30.f};
                    f2.timeMs = now;
                    resyncCar2 = entities.add(d, f2, EntityPriority::Interacted);
                }
                entities.publish(link, entityPacer, lastPeerPos, now);
            } else {
                // Guest intentionally drops 1 remote entity locally once both arrive so census mismatches until S12.6 heals it!
                if (resyncStep == 0 && entities.stats().remote >= 2) {
                    resyncStep = 1;
                    const auto rem = entities.visibleRemoteIds();
                    if (!rem.empty()) entities.pruneOrphanRemotes({rem.front()});
                }
            }
            PedState ps;
            ps.timeMs = now;
            ps.pos = pos;
            ps.move = Move::Still;
            sync.recordSelf(ps.timeMs, ps.pos);
            Writer wp;
            encode(ps, wp);
            link.send(wp.bytes());
        }
        if (stand && !syntheticMotion && scenario != "traffic_split" && scenario != "far" && scenario != "far_cycle" &&
            scenario != "passenger" && scenario != "veh_damage" && scenario != "veh_types" &&
            scenario != "personal" && scenario != "carjack" && scenario != "damage" && scenario != "melee" &&
            scenario != "downed" && scenario != "reload" && scenario != "robbery" &&
            scenario != "economy" && scenario != "property" && scenario != "inventory" && scenario != "mission" && scenario != "shops" && scenario != "storycoop" && scenario != "presence" && scenario != "speech" && scenario != "dialogue" && scenario != "story_save" && !companionMode && !companionDriver && !resyncScenario &&
            link.state() == Link::State::Connected && now - lastStand >= 33) {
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
        if (meeting) {
            meet.tick(link, udp, now);
            static bool greeted = false;  // one chat line each way shows that events arrive
            if (!greeted && link.state() == Link::State::Connected) {
                greeted = true;
                chatSay(listen ? "hello from the host" : "hello from the guest", now);
            }
        }
        link.tick(now);
        {
            const uint64_t fUs = nowUs();
            const uint32_t fNow = static_cast<uint32_t>(fUs / 1000);
            link.flush(fNow, fUs);
            for (auto& o : link.outbox()) {
                if (useSim) simOut.sendTagged(fNow, o.to, o.data);
                else udp.send(o.to, o.data);
            }
            link.outbox().clear();
        }
        if (useSim) {
            uint64_t tag = 0;
            std::vector<uint8_t> out;
            while (simOut.receiveTagged(now, tag, out)) udp.send(tag, out);
        }
        const SyncReport sr = link.state() == Link::State::Connected ? sync.evaluate(now) : SyncReport{};
        if (resyncScenario && !listen && link.state() == Link::State::Connected) {
            ResyncEvent rreq;
            if (resyncCtrl.onSyncReport(sr, now, pausedNow, false, entities.visibleRemoteIds(), rreq)) {
                link.post(encodeEvent(rreq));
                std::printf("resync: auto-requested seq=%u mask=%s\n", rreq.seq,
                            resyncMaskText(rreq.mask, false).c_str());
            }
            if (resyncCtrl.stats().acksRecv > 0 && sr.level == SyncLevel::Ok && entities.stats().remote >= 2)
                resyncHealedOk = true;
        }
        if (traffic.advance(now, link.stats(), 1.f, sr.level) && netlogFp) {
            const std::string row = TrafficLog::csvRow(traffic.latest()) + "\n";
            std::fwrite(row.data(), 1, row.size(), netlogFp);
            std::fflush(netlogFp);
        }
        if (now - lastPrint >= 1000) {
            lastPrint = now;
            const auto& st = link.stats();
            std::printf("[%5.1f s] %s  in %u  out %u  echoed %u  ping %.1f ms (var %.1f)  loss %.0f%%  events %u/%u  %s\n",
                        (now - started) / 1000.f, stateName(link.state()), link.received(), link.sent(), echoed,
                        st.rttMs, st.rttVarMs, st.loss * 100, st.eventsIn, st.eventsOut, link.why().c_str());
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
                if (wantedSeen) {
                    const auto ws = wantedSync.stats();
                    std::printf("          wanted stars=%u local=%u coupled=%d dispatch=%d mode=%u rad=%.0f cr_far=%u\n",
                                unsigned(ws.authStars), unsigned(ws.localStars), ws.coupled ? 1 : 0,
                                ws.dispatchSuppressed ? 0 : 1, unsigned(ws.effectiveMode), ws.effectiveRadiusM,
                                ws.crimesIgnoredFar);
                }
                if (trafficSeen) {
                    const auto& ps = popCtrl.stats();
                    std::printf("          traffic mode=%u ambient=%u/%u suppress=%d cap=%.0f/%.0f pop_tx=%u pop_rx=%u\n",
                                unsigned(ps.mode), unsigned(ps.ambientTotal), unsigned(ps.effectiveBudget),
                                ps.suppressionActive ? 1 : 0, ps.targetVehCap * 100.f, ps.targetPedCap * 100.f,
                                ps.packetsSent, ps.packetsRecv);
                }
                if (worldPropSeen) {
                    const auto wps = worldPropSync.stats();
                    std::printf("          worldprops doors=%u mis=%u upd=%u/%u snap=%u/%u deny=%u pkp_cl=%u/%u "
                                "pkp_gr=%u/%u pkp_dn=%u/%u won=%u/%u brk=%u/%u\n",
                                unsigned(wps.activeDoors), unsigned(wps.missionDoors), wps.doorUpdatesSent,
                                wps.doorUpdatesRecv, wps.doorSnapshotsSent, wps.doorSnapshotsRecv,
                                wps.doorConflictsDenied, wps.pickupClaimsSent, wps.pickupClaimsRecv,
                                wps.pickupGrantsSent, wps.pickupGrantsRecv, wps.pickupDeniesSent, wps.pickupDeniesRecv,
                                wps.pickupWonLocal, wps.pickupWonPeer, wps.propsBrokenSent, wps.propsBrokenRecv);
                }
                if (explSeen) {
                    const auto exs = explSync.stats();
                    std::printf("          explosion sent=%u recv=%u echo=%u rate=%u rep=%u fires=%u/%u act=%u/%u "
                                "exp=%u ent=%u/%u\n",
                                exs.explosionsSent, exs.explosionsRecv, exs.explosionsSuppressedEcho,
                                exs.explosionsDroppedRate, exs.explosionsRejectedReplay, exs.firesSent, exs.firesRecv,
                                unsigned(exs.activeLocalFires), unsigned(exs.activeRemoteFires), exs.firesExpired,
                                exs.entityFiresSent, exs.entityFiresRecv);
                }
                if (wildlifeSeen) {
                    const auto es = entities.stats();
                    std::printf("          wildlife animals=%u peds=%u ambient=%u visible=%u\n", unsigned(es.animals),
                                unsigned(es.peds), unsigned(es.ambient), unsigned(es.visible));
                }
                if (worldStateSeen) {
                    const auto wss = worldStateSync.stats();
                    std::printf("          worldstate ep=%u seq=%u ipls=%u/%u sets=%u/%u snap=%u/%u diff=%u/%u "
                                "ops=%u mismatch=%d digest=%016llX\n",
                                wss.epoch, wss.seq, unsigned(wss.activeIpls), unsigned(wss.trackedIpls),
                                unsigned(wss.activeSets), unsigned(wss.trackedSets), wss.snapshotsSent,
                                wss.snapshotsRecv, wss.diffsSent, wss.diffsRecv, wss.opsApplied,
                                wss.storyMismatch ? 1 : 0, static_cast<unsigned long long>(wss.worldDigest));
                }
                if (streamSeen) {
                    const auto sts = streamCtrl.stats(now);
                    std::printf("          streaming zone=%u dist=%.0f farIn=%u strIn=%u strTo=%u coll=%u "
                                "far_tx=%u far_rx=%u saved=%u peerInt=%u\n",
                                unsigned(sts.zone), sts.distanceM, sts.farEntries, sts.streamInsCompleted,
                                sts.streamInTimeouts, sts.collisionRequests, sts.farSent, sts.farRecv,
                                sts.nearPacketsSaved, sts.peerInteriorId);
                }
                if (vehSeen) {
                    const auto vs = vehSync.stats();
                    const auto* car = entities.find(passCarId);
                    std::printf("          vehicle car=%u mine=%d seat=%d/%d phase=%u cl=%u/%u gr=%u/%u dn=%u/%u "
                                "drvProt=%u swReq=%u swAcc=%u swDone=%u\n",
                                unsigned(passCarId), (car && car->mine) ? 1 : 0, int(passLocalSeat), int(passPeerSeat),
                                unsigned(vehSync.swapPhase()), vs.claimsSent, vs.claimsReceived, vs.grantsSent,
                                vs.grantsReceived, vs.deniesSent, vs.deniesReceived, vs.driverProtectedDenies,
                                vs.swapsRequested, vs.swapsAccepted, vs.swapsCompleted);
                }
                if (vehDetSeen) {
                    const auto vds = vehDetSync.stats();
                    const auto* car = vdCarId ? entities.find(vdCarId) : nullptr;
                    const char* plate = (car && !car->desc.plateText.empty()) ? car->desc.plateText.c_str() : "-";
                    std::printf("          vehdetail tracked=%u det=%u/%u act=%u/%u remRep=%u/%u expl=%u/%u "
                                "horn=%u door=%u appUpd=%u plate=%s types=%d/%d/%d\n",
                                vds.trackedVehicles, vds.detailsSent, vds.detailsRecv, vds.actionsSent, vds.actionsRecv,
                                vds.remoteReportsSent, vds.remoteReportsAccepted, vds.explosionsSynced,
                                vds.explosionsSuppressed, vds.hornsSynced, vds.doorsSynced, vds.appearanceUpdates,
                                plate, vdTypesGotBoat ? 1 : 0, vdTypesGotHeli ? 1 : 0, vdTypesGotPlane ? 1 : 0);
                }
                if (vehOwnSeen) {
                    const auto vos = vehOwnSync.stats();
                    const auto* car = voCarId ? entities.find(voCarId) : nullptr;
                    const int persFlag = (car && (car->desc.flags & kDescPersonalVehicle) != 0) ? 1 : 0;
                    std::printf("          vehowner car=%u drv=%u mine=%d persFlag=%d locPers=%u(%u) peerPers=%u(%u) "
                                "blk=%u jackSt=%u jackGr=%u jackDn=%u jackOk=%u eject=%u flee=%d\n",
                                unsigned(voCarId), unsigned(voDriverId), (car && car->mine) ? 1 : 0, persFlag,
                                unsigned(vehOwnSync.localPersonalVeh()), unsigned(vehOwnSync.localAccess()),
                                unsigned(vehOwnSync.peerPersonalVeh()), unsigned(vehOwnSync.peerPersonalAccess()),
                                vos.personalAccessBlocked, vos.carjacksStarted, vos.carjacksGranted, vos.carjacksDenied,
                                vos.carjacksCompleted, vos.npcDriversEjected, voDriverFleeingSeen ? 1 : 0);
                }
                if (dmgSeen) {
                    const auto& cs = dmgSync.stats();
                    std::printf("          combat npc=%u hp=%d killed=%d ff=%d hits=%u/%u agg=%u ffBlk=%u "
                                "npcApp=%u partApp=%u kills=%u/%u arm=%.0f melee=%u/%u td=%u/%u st=%u/%u peerM=%d\n",
                                unsigned(dmgNpcId), dmgNpcHp, dmgNpcKilled ? 1 : 0,
                                dmgSync.effectiveFriendlyFire() ? 1 : 0, cs.hitsSent, cs.hitsRecv, cs.hitsAggregated,
                                cs.friendlyFireBlocked, cs.npcHitsApplied, cs.partnerHitsApplied, cs.killsSent,
                                cs.killsRecv, dmgHostArmour.cur[1], cs.meleeSent, cs.meleeRecv, cs.takedownsSent,
                                cs.takedownsRecv, cs.aimMeleeStateSent, cs.aimMeleeStateRecv,
                                (dmgSync.hasPeerAimOrMelee() && (dmgSync.peerAimOrMelee().flags & kMeleeStateInCombat))
                                    ? 1
                                    : 0);
                }
                if (downSeen) {
                    const auto& dws = downSync.stats();
                    std::printf("          downed lp=%u pp=%u downs=%u/%u rev=%u/%u can=%u resp=%u both=%u "
                                "bleed=%u give=%u reloads=%u\n",
                                unsigned(downSync.localPhase()), unsigned(downSync.peerPhase()), dws.localDowns,
                                dws.peerDowns, dws.revivesGiven, dws.revivesReceived, dws.revivesCancelled,
                                dws.coopRespawns, dws.bothDownRespawns, dws.bleedouts, dws.giveUps,
                                dws.reloadsReplayed);
                }
                if (missionSeen) {
                    const auto mss = missionSync.stats();
                    std::printf("          mission phase=%u id=%u start=%u end=%u inv=%u/%u/%u conf=%u dup=%u obj=%d saves=%u/%u ack=%u/%u far=%u\n",
                                unsigned(mss.phase), mss.activeMissionId, mss.missionsStarted, mss.missionsEnded,
                                mss.invitesSent, mss.invitesReceived, mss.invitesAccepted, mss.guestConflicts,
                                mss.dupesBlocked, missionSync.objective().active ? 1 : 0, mss.saveCheckpointsSent,
                                mss.saveCheckpointsRecv, mss.saveAcksSent, mss.saveAcksRecv,
                                unsigned(mss.farMissionEntities));
                }
                if (dlgSeen) {
                    const auto dgs = dlgSync.stats();
                    std::printf("          dialogue lines=%u/%u calls=%u/%u sub=%d phone=%d/%d replay=%u dup=%u rate=%u\n",
                                dgs.linesSent, dgs.linesRecv, dgs.callsSent, dgs.callsRecv,
                                dgs.subtitleActive ? 1 : 0, dgs.localOnPhone ? 1 : 0, dgs.peerOnPhone ? 1 : 0,
                                dgs.speechReplaysQueued, dgs.dupesBlocked, dgs.rateLimited);
                }
                if (storyCoopSeen) {
                    const auto scs = storyCoopSync.stats(now);
                    std::printf("          storycoop h10=%d staged=%d/%d dmatch=%d comp=%u/%u cut=%u(curt=%u,skip=%u) "
                                "obj=%u cp=%u solo=%u spec=%d/%d cam=%d st=%u/%u\n",
                                scs.autosaveLocked ? 1 : 0, scs.stagedReady ? 1 : 0, scs.peerStagedReady ? 1 : 0,
                                scs.flowDigestMatch ? 1 : 0, scs.companionHintsSent, scs.companionHintsRecv,
                                scs.cutscenesSynced, scs.cutscenesCurtain, scs.cutscenesSkipped,
                                unsigned(scs.objectiveCount), scs.checkpointsSynced, scs.soloMissionsSeen,
                                scs.spectating ? 1 : 0, scs.peerSpectating ? 1 : 0, scs.spectateCamFresh ? 1 : 0,
                                scs.streamIn, scs.streamOut);
                }
                if (presenceSeen) {
                    const auto prs = presenceSync.stats(now);
                    std::printf("          presence ent=%u/%u room=%u/%u same=%d pin=%u/%u ref=%u "
                                "act=%u/%u par=%d inv=%u/%u(acc=%u) res=%u dup=%u\n",
                                prs.interiorEntersSent, prs.interiorEntersRecv, prs.roomChangesSent,
                                prs.roomChangesRecv, presenceSameInteriorSeen ? 1 : 0, presencePinsObserved,
                                presenceUnpinsObserved, presencePortalRefreshesObserved, prs.activitiesSent,
                                prs.activitiesRecv, presenceParallelSeen ? 1 : 0, prs.invitesSent, prs.invitesRecv,
                                prs.invitesAccepted, prs.resultsShared, prs.dupesBlocked);
                }
                if (speechSeen) {
                    const auto sps = speechSync.stats();
                    std::printf("          speech tx=%u rx=%u dup=%u rng=%u\n",
                                sps.sent, sps.recv, sps.dupesBlocked, sps.rangeFiltered);
                }
                if (companionMode) {
                    const auto cs = companion.stats();
                    std::printf("          companion state=%s dist=%.1f crumbs=%u follow=%u claim=%u ride=%u exit=%u rev=%u/%u int=%u\n",
                                companionStateName(cs.state), cs.distToPeerM, cs.breadcrumbsStored, cs.followStarts,
                                cs.seatClaimsSent, cs.ridesJoined, cs.ridesExited, cs.revivesStarted,
                                cs.revivesCompleted, cs.interiorSyncs);
                }
                if (companionDriver) {
                    std::printf("          compdriver veh=%u grant=%d rel=%d rev=%d\n", unsigned(compDriverVehId),
                                compDriverGranted ? 1 : 0, compDriverReleased ? 1 : 0, compDriverRevived ? 1 : 0);
                }
                if (resyncSeen) {
                    const auto rs = resyncCtrl.stats();
                    std::printf("          resync auto=%u tx=%u rx=%u sum=%u ack=%u resent=%u pruned=%u sync=%s rem=%u healed=%d\n",
                                rs.autoTriggered, rs.requestsSent, rs.requestsRecv, rs.summariesRecv, rs.acksRecv,
                                rs.entitiesResent, rs.entitiesPruned, syncLevelName(sr.level, false),
                                unsigned(entities.stats().remote), resyncHealedOk ? 1 : 0);
                }
                if (econSeen) {
                    const auto ecs = econSync.stats();
                    std::printf("          economy cash=%lld/%lld tx=%u/%u gr=%u/%u dup=%u rb=%u props=%u/%u gar=%u "
                                "inv=%u/%u/%u items=%u(tx=%u/%u,med=%u,snk=%u)\n",
                                static_cast<long long>(ecs.localCash), static_cast<long long>(ecs.peerCash),
                                ecs.transfersSent, ecs.transfersReceived, ecs.grantsSent, ecs.grantsReceived,
                                ecs.dupesBlocked, ecs.rollbacks, unsigned(ecs.localPropertyCount),
                                unsigned(ecs.peerPropertyCount), unsigned(ecs.localGarageCount), ecs.invitesSent,
                                ecs.invitesReceived, ecs.invitesAccepted, unsigned(ecs.localItemCount), ecs.itemsSent,
                                ecs.itemsReceived, unsigned(econSync.itemCount(ItemKind::Medkit)),
                                unsigned(econSync.itemCount(ItemKind::Snack)));
                }
                if (shopSeen) {
                    const auto shs = shopSync.stats(now);
                    std::printf("          shops buy=%u/%u spent=%lld wmod=%u/%u(L=%u,P=%u,fl=%d,sil=%d) "
                                "work=%u/%u/%u inv=%u/%u sleep=%u gar=%u\n",
                                shs.purchasesLocal, shs.purchasesPeer, static_cast<long long>(shs.totalSpentLocal),
                                shs.weaponModsSent, shs.weaponModsRecv, unsigned(shs.localWeaponCompCount),
                                unsigned(shs.peerWeaponCompCount), shs.peerWeaponFlashlight ? 1 : 0,
                                shs.peerWeaponSilenced ? 1 : 0, shs.workshopRepairs, shs.workshopWashes,
                                shs.workshopTunes, shs.safehouseInvitesSent, shs.safehouseInvitesRecv,
                                shs.sleepsCompleted, shs.garageRecalls);
                }
                if (robSeen) {
                    const auto rbs = robSync.stats();
                    std::printf("          robbery phase=%u prog=%u rob=%u/%u loot=%u/%u cash=%lld/%lld host=%u/%u "
                                "hide=%u(%d/%d/%d)\n",
                                unsigned(rbs.phase), unsigned(rbs.progressPct), rbs.robberiesStarted,
                                rbs.robberiesCompleted, rbs.lootClaimsWon, rbs.lootClaimsDenied,
                                static_cast<long long>(rbs.totalCashEarned),
                                static_cast<long long>(rbs.totalCashShared), rbs.hostagesIntimidated,
                                rbs.activeHostages, rbs.hideoutEscapes, rbs.localHidden ? 1 : 0,
                                rbs.peerHidden ? 1 : 0, rbs.bothHidden ? 1 : 0);
                }
            }
        }
        udp.waitReadable(nullptr, nullptr, 2);
    }
    if (worldStateSeen && !listen) {
        const auto rest = worldStateSync.reset(false);
        std::printf("worldstate restore ipls=%zu sets=%zu\n", rest.requestIpls.size() + rest.removeIpls.size(),
                    rest.activateSets.size() + rest.deactivateSets.size());
    }
    if (interactionScenario) {
        const auto is = interactionCtrl.stats();
        std::printf("INTERACTION_SUMMARY greets_tx=%u greets_rx=%u ack_tx=%u ack_rx=%u comp_tx=%u comp_rx=%u "
                    "hint_tx=%u hint_rx=%u bad=%u rate=%u\n",
                    is.greetsSent, is.greetsRecv, is.acksSent, is.acksRecv, is.companionHoldsSent,
                    is.companionHoldsRecv, is.hintsSent, is.hintsRecv, is.badPackets, is.rateLimited);
    }
    if (mapuiScenario) {
        const auto ms = mapUiCtrl.stats();
        std::printf("MAPUI_SUMMARY ev_tx=%u ev_rx=%u own_chg=%u peer_chg=%u pass_ad=%u pass_res=%u "
                    "flw_start=%u flw_upd=%u clk_p=%u clk_wp=%u bad=%u\n",
                    ms.eventsSent, ms.eventsRecv, ms.ownWpChanges, ms.peerWpChanges, ms.passengerAdopts,
                    ms.passengerRestores, ms.followStarts, ms.followUpdates, ms.dotClicksPartner,
                    ms.dotClicksWaypoint, ms.badPackets);
    }
    if (phoneTradeScenario) {
        const auto ps = phoneTradeCtrl.stats();
        std::printf("PHONETRADE_SUMMARY ev_tx=%u ev_rx=%u off_tx=%u off_rx=%u com_tx=%u com_rx=%u "
                    "dec_tx=%u dec_rx=%u rb=%u fb=%u dup=%u bad=%u\n",
                    ps.eventsOut, ps.eventsIn, ps.offersSent, ps.offersRecv, ps.commitsOut, ps.commitsIn,
                    ps.declinesOut, ps.declinesIn, ps.rollbacks, ps.pocketFallbacks, ps.duplicatesBlocked,
                    ps.badPackets);
    }
    if (netlogFp) {
        std::fflush(netlogFp);
        std::fclose(netlogFp);
    }
    link.stop();
    for (auto& o : link.outbox()) udp.send(o.to, o.data);  // the Bye
    if (meeting) meet.finish();
    std::printf("bye\n");
    return 0;
}
