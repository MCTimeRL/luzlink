// LuzLink plugin: S10 partner blip, shared waypoint and text chat (docs/comms.md). Script fiber only: the decisions
// come from luzlink/comms.h, this file turns them into blips, the game's waypoint and reliable events.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "game.h"
#include "luzlink/comms.h"
#include "luzlink/link.h"
#include "luzlink/roles.h"
#include "shared.h"

namespace luzlink::game {

// [comms] in settings\LuzLink.ini, and [hud] partner for the widget (S10.8).
struct CommsConfig {
    bool blip = true;        // blip=1: the partner on the minimap and the map
    bool blipEntity = true;  // blip_entity=1: stuck to the figure when near (0: coordinate blips only)
    bool colour = true;      // blip_colour=1: Jason blue, Lucia orange
    uint32_t blipSprite = 0; // blip_sprite=0 (optional verified sprite hash for SET_BLIP_SPRITE, OV-25)
    float blipScale = 1.15f; // blip_scale=115 (% -> 0.50..2.00 for SET_BLIP_SCALE, OV-25)
    WaypointMode waypoint = WaypointMode::Marker;  // waypoint=0 off, 1 marker, 2 adopt
    bool chat = true;        // chat=1
    int chatKey = 'Y';       // chat_key= virtual-key code
    bool pings = true;       // ping=1 (S10.4 3D world pings)
    bool pingSound = true;   // ping_sound=1 (asynchronous chime on ping)
    int pingKey = 'B';       // ping_key= virtual-key code (default 'B' = 66)
    bool hud = true;         // [hud] partner=1
    bool edgeArrows = true;  // [hud] edge_arrows=1 (S10.8* off-screen compass arrows)
};

// Resolved 3D ping snapshot for main.cpp screen projection and card_comms.cpp rendering.
struct ResolvedPing {
    bool active = false;
    bool mine = false;
    PingKind kind = PingKind::Location;
    uint16_t targetNetId = 0;
    Vec3 worldPos{};
    float distanceM = -1.f;
    float bearing = 0.f;
    uint32_t ageMs = 0;
    uint32_t ttlMs = kPingTtlMs;
    std::string sender;
};

// What the ghost knows of the partner this tick.
struct CommsPeer {
    bool connected = false;
    bool host = false;  // we are the host
    Lead lead = Lead::None;
    std::string name;   // partner display name for custom map blip label (GxtTextHook)
    Entity puppet{};
    bool puppetShown = false;  // spawned and visible
    bool farZone = false;      // S3.10: parked, 1 Hz presence only
    bool farBlipWanted = true;  // [world] far_blip
    bool havePos = false;
    Vec3 pos{};
    bool inVehicle = false;
};

class PartnerComms {
public:
    using NotifyFn = std::function<void(const std::string& text, bool popup, int tone)>;

    struct Info {
        CommsConfig config;
        CommsStats stats;
        std::vector<ChatLine> chat;
        bool connected = false;
        bool havePos = false;
        float distanceM = -1.f;
        float bearing = 0.f;  // radians, 0 ahead of the camera, positive right
        bool inVehicle = false;
        bool farAway = false;
        BlipMode blip = BlipMode::None;
        bool entityFailed = false;
        bool markerShown = false;
        bool peerWaypoint = false;
        float waypointDistanceM = -1.f;  // to the partner's waypoint
        ResolvedPing localPing;
        ResolvedPing peerPing;
    };

    void load(const std::wstring& iniPath);
    const CommsConfig& config() const { return cfg_; }
    void setBlip(bool on);
    void setColour(bool on);
    void setWaypointMode(int mode);
    void setChat(bool on);
    void setPings(bool on);
    void setPingSound(bool on);
    void setHud(bool on);
    void setEdgeArrows(bool on);

    // A new partner (or the old one back): blips gone, sequence numbers and waypoint sync start over.
    void newPeer();
    // The session is over: as newPeer, and the chat history goes too.
    void reset();

    // An Ev::Comms from the partner.
    void onEvent(const std::vector<uint8_t>& message, const std::string& peerName, uint32_t now, const NotifyFn& notify);
    // A line typed here. False when it was not sent (NOTIFY says why).
    bool say(Link& link, const std::string& text, const std::string& myName, uint32_t now, const NotifyFn& notify);
    // S10.4: raycasts from camera, attaches to S3.1 shared entity if hit, sends Ev::Comms(Ping3D) & plays chime.
    bool placePing(Link& link, const SharedWorld& shared, const std::string& myName, uint32_t now,
                   const NotifyFn& notify);
    // Every frame, connected or not (without a partner it only takes the blips away).
    void tick(Link& link, const CommsPeer& peer, const SharedWorld& shared, uint32_t now);

    BlipMode blipMode() const;
    // S16: Blip handles, peer waypoint accessors & echo/independent guards (zero duplicate blips).
    int partnerBlipHandle() const { return entityBlip_ ? entityBlip_ : coordBlip_; }
    int markerBlipHandle() const { return markerBlip_; }
    bool peerHasWaypoint() const { return waypoint_.peerHasWaypoint(); }
    Vec3 peerWaypointPos() const { return waypoint_.peerWaypoint().pos; }
    void setSuppressWaypointEcho(bool on) { suppressWpEcho_ = on; }
    void setIndependentWaypoints(bool on) { independentWp_ = on; }
    void setExternalPeerWaypoint(bool active, Vec3 pos) {
        extPeerWpActive_ = active;
        extPeerWpPos_ = pos;
    }
    Info info(uint32_t now) const;

private:
    void writeIni(const wchar_t* section, const wchar_t* key, int value) const;
    void remove(int& handle);
    void removeAll();
    void remember() const;  // the live handles, for a reload (a deleted script cannot clean up)
    void forget();          // removes what an earlier load of LuzLink in this game left behind
    void paintBlip(int handle) const;
    void styleBlip(int handle, Hash style, float scale, bool allowSprite, uint32_t labelGxtHash = 0) const;
    void updateBlipLabels(const CommsPeer& peer);
    void tickBlip(const CommsPeer& peer, Vec3 localPos, uint32_t now);
    void tickWaypoint(Link& link, const CommsPeer& peer, Vec3 localPos, uint32_t now);

    std::wstring ini_;
    CommsConfig cfg_{};
    CommsChannel channel_;
    WaypointSync waypoint_;
    BlipPlanner planner_;
    int entityBlip_ = 0, coordBlip_ = 0, markerBlip_ = 0;
    Entity blipPuppet_{};
    bool verifyEntity_ = false;
    Lead peerLead_ = Lead::None, paintedLead_ = Lead::None;
    Vec3 markerPos_{};
    uint32_t nextWaypointAt_ = 0, coordRetryAt_ = 0;
    bool suppressWpEcho_ = false;
    bool independentWp_ = false;
    bool extPeerWpActive_ = false;
    Vec3 extPeerWpPos_{};
    int logs_ = 0;
    // For the HUD & S10.4 3D pings.
    bool connected_ = false, havePos_ = false, inVehicle_ = false, far_ = false;
    float distanceM_ = -1.f, bearing_ = 0.f, waypointDistanceM_ = -1.f;
    std::string localPingSender_, peerPingSender_;
    ResolvedPing localPing_{}, peerPing_{};
};

}  // namespace luzlink::game
