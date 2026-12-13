// LuzLink plugin: what passes between the script fiber (the game, the link) and luzui's render thread (the card).
// The fiber publishes a View every frame; the card sends Commands back. Nothing here calls the game.
#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "luzlink/animation.h"
#include "luzlink/appearance.h"
#include "luzlink/compat.h"
#include "luzlink/diag.h"
#include "luzlink/vitals.h"

namespace luzlink {

struct View {
    bool session = false, guest = false, flying = false;
    int state = 0;    // Link::State: 0 off, 1 waiting, 2 connected, 3 refused
    int refusal = 0;  // Link::Refusal
    std::string why, peerAddr, peerName, peerLead, myLead, lastJoined, message;
    uint32_t messageAge = 99999;  // ms since the last status message
    uint16_t port = 0, listenPort = 0;
    std::string name;
    struct Address {
        std::string text, kind;
    };
    std::vector<Address> addresses;
    // The channel.
    bool encrypted = false;
    std::string code;
    float rttMs = 0, rttVarMs = 0, loss = 0;
    uint32_t upBps = 0, downBps = 0, inFlight = 0, queued = 0, resent = 0, eventsIn = 0, eventsOut = 0;
    uint32_t packetsIn = 0, packetsOut = 0, rejected = 0, silentMs = 0;
    bool probing = false, probeOk = false;
    float probeDone = 0;
    std::string probeResult;
    // S1.3: both sides and how they compare (docs/handshake.md).
    PeerInfo me, peer;
    std::vector<Check> checks;
    Fit fit = Fit::Unknown;
    // S1.5: roles and the swap (roles.h).
    int myRole = 0, peerRole = 0;  // Lead: 0 none, 1 Lucia, 2 Jason
    bool swapAsked = false, swapPeerAsked = false, swapNear = false;
    float swapHold = 0;
    uint32_t swapLeftMs = 0;
    // S2.1: own body status (body.h).
    int bodyPhase = 0;         // BodyPhase: 0 Original, 1 Transforming, 2 Transformed, 3 Restoring, 4 Recovering
    int bodyOriginalLead = 0;  // Lead
    bool bodyTransformed = false;
    bool bodyBackedUp = false, bodyBackupOk = false;
    int bodyBlocked = 0;       // BlockReason
    uint32_t bodyWeaponsQueued = 0, bodyWeaponsTotal = 0;
    // S1.7
    bool peerPaused = false, resume = true;
    // S1.8
    float sendHz = 0, paceScale = 1;
    bool congested = false;
    uint32_t slowdowns = 0, stateBps = 0, statesHeld = 0, upload = 0;
    // S1.9 diagnostics (docs/diagnose.md).
    TrafficSec diagSec;
    bool diagHaveSec = false;
    SyncReport sync;
    bool netLogOn = false;
    std::string netLogFile;
    int simLine = 0;
    // S2.7 vitals (health, body-part armour, stamina).
    VitalsState myVitals;
    bool myVitalsValid = false;
    VitalsState peerVitals;
    bool peerVitalsValid = false;
    bool peerVitalsDetailed = false;
    uint32_t peerDamagedAgeMs = 0xFFFFFFFFu;
    // S2.6 appearance (outfit hash, equipped kits, dirt/wetness/sweat/blood).
    bool appearEnabled = true, appearSurface = true, appearSdkBridge = false;
    bool appearHaveLocal = false, appearHavePeer = false, appearLastOk = false, appearMismatch = false;
    AppearanceState appearLocal, appearPeer;
    uint32_t appearSent = 0, appearRecv = 0, appearApplied = 0, appearFailed = 0, appearSurfApplied = 0;
    std::string appearMethod;
    // S2.4 active local & partner pose.
    Pose myPose = Pose::Off, peerPose = Pose::Off;
    bool myHandsUp = false;
    // The partner on screen (0..1 of the game's client area), for the name tag.
    bool tagShown = false;
    float tagX = 0, tagY = 0, tagMetres = 0;
    // Settings.
    bool panel = true, tags = true;
    // The ghost (F9) or a recording playing, for the status pill.
    std::string ghost;
};

enum class Cmd : uint8_t {
    Host, Join, Leave, Fly, Probe, Name, Port, Panel, Tags, Close, Swap, Resume, Upload, NetLog, DiagSave, SimLine,
    RestoreBody, HandsUp
};

struct Command {
    Cmd cmd;
    std::string text;
    int value = 0;
};

class Bridge {
public:
    void publish(View v) {
        std::lock_guard<std::mutex> l(m_);
        view_ = std::move(v);
    }
    View view() {
        std::lock_guard<std::mutex> l(m_);
        return view_;
    }
    void push(Command c) {
        std::lock_guard<std::mutex> l(m_);
        if (cmds_.size() < 32) cmds_.push_back(std::move(c));
    }
    std::vector<Command> take() {
        std::lock_guard<std::mutex> l(m_);
        std::vector<Command> out;
        out.swap(cmds_);
        return out;
    }
    std::atomic<bool> open{false};  // the card is open: keys go to it, the game gets none

private:
    std::mutex m_;
    View view_;
    std::vector<Command> cmds_;
};

}  // namespace luzlink
