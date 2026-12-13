// LuzLink plugin: the ghost (milestone M1). Your own movement, sent through the whole network path (wire format,
// a pretend line with lag, jitter and loss, buffer, playout) and played back on a puppet of the other lead, some
// seconds behind you. Tests everything a second player would see, without a second player.
//
// Or a recording: Shift+F9 records your ride to mods\Luz\LuzLink\ghost-<time>.lzlg, Shift+F10 plays the newest one
// back where it happened.
#pragma once
#include <cstdint>
#include <mutex>
#include <string>

#include "appearance.h"
#include "body.h"
#include "game.h"
#include "gestures.h"
#include "skycam.h"
#include "shared.h"
#include "luzlink/compat.h"
#include "luzlink/diag.h"
#include "luzlink/events.h"
#include "luzlink/interp.h"
#include "luzlink/link.h"
#include "luzlink/recording.h"
#include "luzlink/roles.h"
#include "luzlink/pacer.h"
#include "luzlink/simnet.h"
#include "luzlink/udp.h"
#include "luzlink/vitals.h"

namespace luzlink {

class Ghost {
public:
    enum class Source : uint8_t { Off, Live, File, Net };  // Net: a real second player (M2)

    void load(const std::wstring& home);  // settings\LuzLink.ini, the recordings folder
    void tick();                          // every frame, script fiber

    // Key actions (from tick, queued by the keyboard handler).
    void toggleLive();
    // Co-op (M2), from the lobby (F4). host: waits on [net] port, or the next free one; join: "ip" or "ip:port".
    bool host();
    bool join(const std::string& target);
    void leave();
    // The plugin is unloaded (reload, game exit): the partner hears a Bye at once instead of 5 s of silence. No
    // natives, only the socket: safe from DllMain. The puppet is LuzHook's to delete (entityTrack).
    void goodbye();
    void handsUp();
    bool inSession() const { return source_ == Source::Net; }
    const std::string& lastJoined() const { return netHost_; }
    uint16_t hostPort() const { return udp_.port(); }
    // Up over the city and down beside the partner (S9.4), any time in a session.
    bool flyToPartner();
    // The channel test (docs/kanal.md §5): 200 events and a 64 KB one there and back.
    bool probe();
    // Your name for the other player ([net] name); sent at once when connected.
    void setName(const std::string& name);
    void setMods(std::vector<ModInfo> mods) { mods_ = std::move(mods); }  // installedMods, once at load
    // S1.5: the swap key (held or not, every frame) and the card's swap row (ask, or take the ask back).
    void swapKey(bool held);
    void swapToggle();
    // S2.1: manually trigger safe restore back to the game's own story lead.
    void restoreBody();
    // S1.7: called from LuzLink's own thread while the game runs no scripts (pause menu, loading): keeps the link
    // alive and tells the partner "paused". Only the socket and the link, no natives.
    void pauseBeat();
    // S1.7: after a restart, back into the session the game was in (host again, or join again with the flight),
    // when it is younger than 15 min and [net] resume is on. Once, with the player in the world.
    bool resume();
    void setResume(bool on);
    // S1.8: the upload cap in kB/s (0: none), [net] upload.
    void setUpload(uint32_t kbps);
    uint32_t upload() const { return uploadKb_; }
    // S1.9: diagnostics, per-second CSV netlog, snapshot report, optional real-session simulated line.
    void setNetLog(bool on);
    bool netLogOn() const { return netLogOn_; }
    std::string saveDiagSnapshot();
    void setSimLine(int profile);  // 0 off, 1..4 LAN/DSL/far/poor
    int simLine() const { return simLine_; }
    bool resumeOn() const { return resumeOn_; }
    const std::string& name() const { return name_; }
    void setPort(uint16_t port);
    uint16_t port() const { return netPort_; }
    void togglePlayback();
    void toggleRecording();
    void cycleMode();
    void cycleNet();

    struct Status {
        Source source;
        game::PuppetMode mode;
        const NetProfile* net;
        Sample sample;
        size_t buffered;
        float error, errorZ;  // the puppet's miss across the ground and in height
        bool borrowed;        // the game's own lead
        uint32_t lost, sent;
        bool recording;
        uint32_t recordedMs;
        uint32_t followMs;
        const char* puppetName;
        bool puppetAlive;
        Vec3 puppetPos;
        // The link (Source::Net).
        bool guest;
        Link::State link;
        std::string peer;
        uint32_t netIn, netOut, silentMs;
        std::string message;  // the last thing worth telling, for a few seconds
        uint32_t messageAt;
        // The channel (0.6.0).
        Link::Stats stats;
        Link::Refusal refusal;
        std::string why, code, peerName, peerAddr;
        uint64_t peerModel;
        // S1.3: both sides and how they compare (filled while connected or refused).
        PeerInfo meInfo, peerInfo;
        std::vector<Check> checks;
        Fit fit = Fit::Unknown;
        // S1.5 roles: who plays whom, the swap.
        Lead myLead = Lead::None, peerLead = Lead::None;
        bool swapAsked = false, swapPeerAsked = false, swapNear = false;
        float swapHold = 0;      // 0..1 while the key is held
        uint32_t swapLeftMs = 0;  // the open ask waits this much longer
        uint32_t swaps = 0;
        game::Body::Info body;    // S2.1: own body lifecycle, backup & weapon transfer status
        float sendHz = 0, paceScale = 1;  // S1.8: your figure's rate now, the congestion factor
        bool congested = false;
        uint32_t slowdowns = 0;
        bool peerPaused = false;  // S1.7: the partner's game runs no scripts (pause menu, loading)
        bool paused = false;      // ours did not either, a moment ago
        bool encrypted, flying;
        uint16_t port;
        bool probing;
        float probeDone;  // 0..1
        std::string probeResult;
        bool probeOk;
        uint32_t probeAt;  // when the result came
        // S1.9 diagnostics.
        TrafficSec diagSec;
        bool diagHaveSec = false;
        SyncReport sync;
        bool netLogOn = false;
        std::string netLogFile;
        int simLine = 0;
        // S2.7 vitals (health, body-part armour, stamina; consumed by nametag, F4 card and future S10.8 HUD).
        VitalsState myVitals;
        bool myVitalsValid = false;
        VitalsState peerVitals;
        bool peerVitalsValid = false;
        bool peerVitalsDetailed = false;
        uint32_t peerDamagedAgeMs = 0xFFFFFFFFu;
        // S2.6 appearance (outfit hash, equipped kits, dirt/wetness/sweat/blood).
        game::AppearanceSync::Info appearance;
        // S2.4 active local & partner pose (gestures / interactions).
        Pose myPose = Pose::Off, peerPose = Pose::Off;
        bool myHandsUp = false;
    };
    const Status& status() const { return status_; }

private:
    void start(Source s);
    void stop();
    // TEXT to LuzHook.log and the status; POPUP: also as a Luz message (TONE: 0 info, 1 good, 2 warning, 3 error).
    void say(const std::string& text, bool popup = false, int tone = 0);
    PeerInfo whoAmI();
    void takeEvent(const std::vector<uint8_t>& msg, uint32_t now);
    void flushNet(uint32_t now);
    void probeTick(uint32_t now);
    void sendLocal(uint32_t now);
    void feedFile(uint32_t now);
    void receive(uint32_t now);
    void take(const std::vector<uint8_t>& pkt, uint32_t now);  // one state message into the buffers
    void pollNet(uint32_t now);
    void pumpUdp(uint32_t now);
    void sendUdp(Addr to, const std::vector<uint8_t>& data, uint32_t now);
    void reset();  // a new peer, a lost one: the puppet starts afresh
    void sendWorld(uint32_t now);
    void handlePeerVitalEdge(VitalEdge edge, uint32_t now);
    void draw(uint32_t now);
    LocalSyncState buildSyncState(uint32_t now);
    void openNetLog();
    void closeNetLog();

    std::wstring dir_, ini_;
    Source source_ = Source::Off;
    game::PuppetMode mode_ = game::PuppetMode::Velocity;
    int net_ = 2;
    uint32_t followMs_ = 2000;  // how far behind you the live ghost walks
    uint32_t sendEveryMs_ = 33;

    game::LocalReader reader_;
    game::GestureReader gestures_;
    AnimationSender animSender_;
    AnimationTrack animTrack_;
    Pose lastPeerPose_ = Pose::Off;
    game::Puppet puppet_;
    game::SharedWorld shared_;
    SimNet line_;
    Move sentMove_ = Move::Still;
    StateBuffer<PedState> peds_;
    StateBuffer<VehicleState> vehicles_;
    std::vector<CombatState> combat_;  // received, applied when the playout reaches their time
    Playout playout_;
    uint32_t nextSend_ = 0;

    bool recording_ = false;
    Recording rec_;
    uint32_t recStart_ = 0;

    Recording file_;
    size_t fileNext_ = 0;
    uint32_t fileStartLocal_ = 0, fileStartNow_ = 0;

    bool adopt_ = true;      // [ghost] puppet
    bool wake_ = false;
    uint32_t wakeAt_ = 0;  // when a parked lead was told to come into the world
    uint32_t lostAt_ = 0;  // when the puppet was last found gone
    bool wantSpawn_ = false;
    Status status_{};

    // The link (M2), settings [net].
    bool guest_ = false;           // role=join
    std::string netHost_;          // host=, whom a guest calls
    uint16_t netPort_ = kDefaultPort;
    uint32_t netDelayMs_ = 120;    // delay= playout over a real line
    Udp udp_;
    Link link_;
    uint32_t linkGen_ = 0;
    uint32_t nextWorld_ = 0;  // host: when the world goes out next
    bool worldSaid_ = false;
    SkyCam sky_;              // the flight when you join (0.5.0)
    bool landPending_ = false;  // up in the sky, to be put beside the host
    void landBesideHost();
    Link::State linkWas_ = Link::State::Off;
    std::string name_;            // [net] name
    std::vector<ModInfo> mods_, peerMods_;
    std::mutex netLock_;            // the link and the socket: the fiber's tick, LuzLink's pause beat thread
    bool pausedSent_ = false;     // we told the partner "paused"
    uint32_t droppedAt_ = 0;         // the connection went (S1.7: the body waits for a reconnect)
    bool resumeOn_ = true;        // [net] resume
    Pacer pacer_;                 // S1.8: rates and congestion control
    uint32_t uploadKb_ = 0;       // [net] upload, kB/s, 0: none
    float selfHz_ = 30.f;
    uint64_t sentPedModel_ = 0, sentVehModel_ = 0;  // the model sent last, and when (once a second at least)
    uint32_t sentPedModelAt_ = 0, sentVehModelAt_ = 0;
    uint16_t sentVehId_ = 0;
    uint64_t peerPedModel_ = 0, peerVehModel_ = 0;  // the partner's, for states without one
    uint16_t peerVehId_ = 0;
    uint32_t mySpeech_ = 0, speechChecked_ = 0;  // S2.8: your figure's last line, polled every 100 ms
    int speechLogs_ = 0;
    bool speechOn_ = false;  // [ghost] speech=1 (S2.8 parked: T95, the game took half and none was heard)
    void sendSpeech(uint32_t now);
    void rememberSession(bool hosting, const std::string& addr);
    void rolesTick(uint32_t now);
    Roles roles_;
    game::Body body_;
    uint32_t connectedAt_ = 0;    // S2.1: lets SkyCam wait briefly for RoleEvent::Assign before descending
    uint32_t holdSince_ = 0;     // the swap key held since (0: not)
    bool holdDone_ = false;
    bool peerHaveMods_ = false;
    uint32_t turnedSeen_ = 0;
    uint32_t lastWeather_ = 0;    // host: the weather last sent as an event
    // The channel test.
    uint32_t probeRun_ = 0, probeStart_ = 0, probeNext_ = 0;
    bool probing_ = false, probeOrder_ = true, probeBlobOk_ = false;
    std::string probeResult_;
    bool probeOk_ = false;
    uint32_t probeAt_ = 0;
    static constexpr uint32_t kProbes = 200, kProbeBlob = 64 * 1024;
    // S1.9: per-second traffic log, desync monitor, optional CSV file and real-session simulated line.
    TrafficLog traffic_;
    SyncMonitor sync_;
    SimNet netSimIn_{kNetProfiles[0], 0x19A45C11u};
    SimNet netSimOut_{kNetProfiles[0], 0x73E92B05u};
    int simLine_ = 0;
    bool netLogOn_ = false;
    FILE* netLogFp_ = nullptr;
    std::string netLogName_;
    uint32_t netLogFlushAt_ = 0;
    uint32_t lastPeerSampleMs_ = 0;
    Vec3 lastPuppetRenderedPos_{};
    uint32_t worldCacheAt_ = 0;
    uint16_t worldCacheMin_ = kUnknownWorldMin;
    uint32_t worldCacheWeather_ = 0;
    // S2.7 vitals sender & receiver tracker.
    VitalsSender vitalsSender_;
    VitalsTracker peerVitals_;
    VitalsState myVitals_{};
    bool myVitalsValid_ = false;
    // S2.6 appearance reader, change detector & puppet applier.
    game::AppearanceSync appearance_;
};

}  // namespace luzlink
