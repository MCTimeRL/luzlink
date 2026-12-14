// LuzLink plugin: what passes between the script fiber (the game, the link) and luzui's render thread (the card).
// The fiber publishes a View every frame; the card sends Commands back. Nothing here calls the game.
#pragma once
#include "luzlink/story.h"
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "luzlink/animation.h"
#include "luzlink/appearance.h"
#include "luzlink/comms.h"
#include "luzlink/compat.h"
#include "luzlink/damage.h"
#include "luzlink/dialogue.h"
#include "luzlink/discord.h"
#include "luzlink/interaction.h"
#include "luzlink/mapui.h"
#include "luzlink/phonetrade.h"
#include "luzlink/diag.h"
#include "luzlink/perf.h"
#include "luzlink/preflight.h"
#include "luzlink/resync.h"
#include "luzlink/downed.h"
#include "luzlink/economy.h"
#include "luzlink/entities.h"
#include "luzlink/explosions.h"
#include "luzlink/mission.h"
#include "luzlink/storycoop.h"
#include "luzlink/presence.h"
#include "luzlink/presentation.h"
#include "luzlink/look.h"
#include "luzlink/speech.h"
#include "luzlink/aim.h"
#include "luzlink/weapons.h"
#include "luzlink/population.h"
#include "luzlink/robbery.h"
#include "luzlink/shops.h"
#include "luzlink/vitals.h"
#include "luzlink/wanted.h"
#include "luzlink/worldprops.h"
#include "luzlink/streaming.h"
#include "luzlink/vehdetail.h"
#include "luzlink/vehicles.h"
#include "luzlink/vehowner.h"
#include "luzlink/worldstate.h"
#include "meeting.h"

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
    // S1.10: codes, the LAN list and how the partner is reached (docs/verbinden.md).
    MeetInfo meet;
    PathKind path = PathKind::Unknown;
    bool verified = false;
    bool netLan = true, netUpnp = true, netIpv6 = true;
    // S1.11: the room you are in (its six digits, or the friend whose room it is), and the friend list.
    std::string roomCode, roomFriend;
    bool roomSeeking = false, friendsOn = true;
    struct FriendRow {
        std::string id, name, lead;
        int64_t lastPlayed = 0;
        bool youHost = false;
        int status = 0;  // S1.11b: FriendStatus (0 offline, 1 online, 2 hosting, 3 playing, 4 joining)
        bool requestIn = false, requestOut = false, requestInHosting = false;
    };
    bool friendsOnline = true;  // [friends] online
    std::vector<FriendRow> friends;
    int64_t nowUnix = 0;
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
    PerfGovernorStats perfStats{};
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
    // S3.1 shared world (vehicles, peds, objects, pickups, missions, handoffs).
    bool entEnabled = true, entMissions = true, entPedHandoff = true, entAppearance = true, entSdkBridge = false;
    EntityStats entStats;
    // S3.3 shared ambient traffic & pedestrians (host near-range sharing + guest suppression/cleanup).
    bool popEnabled = true, popSuppressGuest = true;
    uint8_t popMaxAmbient = 24;
    float popEnterDist = 115.f, popLeaveDist = 130.f;
    PopulationStats popStats;
    // S3.4 police & wanted sync (proximity-based realistic co-op wanted).
    WantedMode wantedMode = WantedMode::Proximity;
    float wantedRadiusM = kDefaultWantedRadiusM;
    WantedStats wantedStats;
    bool wantedIncidentSuppressed = false;
    // S3.5/S3.6 doors, pickups & destructible objects.
    bool worldDoorsEnabled = true;
    bool worldPickupsEnabled = true;
    bool worldObjectsEnabled = true;
    uint16_t worldWatchedDoors = 0;
    uint16_t worldDeferredDoors = 0;
    WorldPropStats worldPropStats;
    // S3.7 explosions, script fires & entity fires.
    bool explEnabled = true;
    bool explAllowDamage = false;
    bool explSyncFires = true;
    ExplosionStats explStats;
    // S5.2-S5.4 aiming, shot replay and projectiles.
    bool gunAim = true, gunArmIk = true, gunThrows = true;
    AimMode gunMode = AimMode::Off;
    GunplayStats gunStats;
    uint32_t gunTracked = 0, gunRemote = 0;
    // S5.5/S5.6/S5.7/S5.9 authoritative hit & damage sync, friendly fire & melee sync.
    bool combatDamageEnabled = true;
    bool combatFriendlyFire = false;
    bool combatEffectiveFF = false;
    bool combatMeleeSync = true;
    bool combatPeerInMelee = false;
    CombatStats combatStats;
    // S5.8/S5.10 downed/bleedout/revive/co-op respawn & reload/weapon-wheel slow-mo.
    bool downedEnabled = true;
    bool downedNoWheelSlowmo = true;
    bool downedReloadSync = true;
    DownedPhase downedLocalPhase = DownedPhase::Alive;
    DownedPhase downedPeerPhase = DownedPhase::Alive;
    uint32_t downedLocalBleedMs = 0;
    uint32_t downedPeerBleedMs = 0;
    float downedGiveUpHold = 0.f;
    float downedReviveHold = 0.f;
    bool downedPeerNear = false;
    bool downedRevivingPeer = false;
    DownedStats downedStats;
    // S3.9 runtime world state (IPLs, interior entity sets & story flow digest).
    bool worldStateEnabled = true;
    WorldStateStats worldStateStats;
    // S3.10 streaming, distance parking & 1 Hz far-range presence.
    bool streamEnabled = true;
    bool streamFarBlip = true;
    bool streamBlipActive = false;
    float streamShowDistM = 280.f;
    float streamHideDistM = 320.f;
    StreamingStats streamStats;
    // S4.2/S4.3 passenger boarding, drive-by & cooperative driver swap.
    bool vehRedirect = true;
    bool vehAutoTakeover = true;
    bool vehAutoSwap = true;
    bool vehDriveby = true;
    bool vehInSharedCar = false;
    bool vehSameVehicle = false;
    bool vehCanSwapDriver = false;
    NetId vehSharedId = 0;
    int8_t vehLocalSeat = kSeatNone;
    int8_t vehPeerSeat = kSeatNone;
    SwapPhase vehSwapPhase = SwapPhase::Idle;
    VehicleStats vehStats;
    // S4.4-S4.7 vehicle damage, lights/horn, live appearance & type profiles.
    bool vehDamage = true;
    bool vehRemoteDamage = true;
    bool vehLightsHorn = true;
    bool vehTypeProfiles = true;
    bool vehLiveAppearance = true;
    VehicleDetailStats vehDetailStats;
    // S4.9/S4.10 personal vehicle bring-along, access control & NPC carjacking.
    bool vehPersonalEnabled = true;
    bool vehBringOnJoin = true;
    bool vehCarjackSync = true;
    bool vehHasSavedPersonal = false;
    uint32_t vehSavedModCount = 0;
    NetId vehLocalPersonalId = 0;
    PersonalVehAccess vehLocalAccess = PersonalVehAccess::Everyone;
    NetId vehPeerPersonalId = 0;
    PersonalVehAccess vehPeerAccess = PersonalVehAccess::Everyone;
    VehOwnerStats vehOwnerStats;
    // S6.1-S6.5 co-op store robberies, hostages, loot splitting & hideout escape.
    bool robEnabled = true;
    bool robHostages = true;
    LootSplitMode robSplitMode = LootSplitMode::Split5050;
    bool robHideoutEscape = true;
    bool robCashSdk = false;
    int64_t robPendingCash = 0;
    RobberyStats robStats;
    // S7.1/S7.6/S7.7 cash, guest co-op profile, shared safehouses/garages & inventory items.
    bool econEnabled = true;
    bool econGuestProfile = true;
    bool econCashTransfers = true;
    uint32_t econStarterCash = 2500;
    bool econProperties = true;
    PropertyAccess econPropertyAccess = PropertyAccess::Everyone;
    bool econInventory = true;
    bool econCashSdk = false;
    bool econGuestProfileLoaded = false;
    bool econSpCashBackedUp = false;
    int64_t econSpBackupCash = -1;
    int64_t econPendingCash = 0;
    PendingPropertyInvite econPendingInvite;
    EconomyStats econStats;
    // S7.2/S7.4/S7.5/S7.6 shops, weapon attachments, workshops, cooperative sleep & 4-slot garage.
    bool shopShops = true;
    bool shopWeaponMods = true;
    bool shopWorkshops = true;
    bool shopSafehouses = true;
    bool shopRealCash = true;
    bool shopCashSdk = false;
    uint8_t shopGarageSlot = 0;
    std::array<bool, kShopGarageSlots> shopGarageOccupied{};
    std::array<std::string, kShopGarageSlots> shopGarageLabels{};
    ShopStats shopStats;
    // S10 chat, 3D pings (S10.4), partner blip, shared waypoint, partner HUD & edge arrows (S10.8*).
    bool commsChat = true, commsBlip = true, commsColour = true, hudPartner = true;
    bool commsPings = true, commsPingSound = true, hudEdgeArrows = true;
    int commsWaypoint = 1;  // WaypointMode: 0 off, 1 marker, 2 adopt
    int chatKey = 'Y';
    int pingKey = 'B';
    struct ChatEntry {
        bool mine = false;
        std::string name, text;
        uint32_t ageMs = 0;
    };
    std::vector<ChatEntry> chat;
    struct PingHudEntry {
        bool active = false;
        bool mine = false;
        PingKind kind = PingKind::Location;
        uint16_t targetNetId = 0;
        bool onScreen = false;
        float screenX = 0.5f, screenY = 0.5f;
        Vec3 worldPos{};
        EdgeArrow edge{};
        float distanceM = -1.f;
        uint32_t ageMs = 0;
        uint32_t ttlMs = kPingTtlMs;
        std::string sender;
    };
    PingHudEntry localPing{}, peerPing{};
    EdgeArrow partnerEdge{};
    CommsStats commsStats;
    int commsBlipMode = 0;  // BlipMode: 0 none, 1 on the figure, 2 coordinate
    bool commsEntityFailed = false, commsMarker = false, commsPeerWaypoint = false;
    float commsWaypointM = -1.f;    // to the partner's waypoint
    float partnerDistanceM = -1.f;  // < 0 unknown
    float partnerBearing = 0.f;     // radians, 0 ahead, positive right
    bool partnerInVehicle = false, partnerFar = false;
    // S2.4 active local & partner pose.
    Pose myPose = Pose::Off, peerPose = Pose::Off;
    StoryView story{};
    uint32_t storyGeneration = 0;
    // S8.2 co-op mission start, host authority, guest suppression, flight invite & S8.8 objective hook.
    bool missionEnabled = true;
    bool missionSuppressGuest = true;
    bool missionInviteOnStart = true;
    bool missionCutsceneRelease = true;
    bool missionSaveSync = true;
    bool missionFarEntities = true;
    bool storyWheelGuard = false;
    StorySwitchMode storySwitchMode = StorySwitchMode::Restore;
    bool missionGuestSuppressedApplied = false;
    bool missionFlowSdk = false;
    PendingMissionInvite missionInvite;
    MissionObjectiveState missionObjective;
    MissionStats missionStats;
    // S8.6 story/mission dialogues, subtitles, phone calls & puppet speech replay.
    bool dlgEnabled = true;
    bool dlgSubtitles = true;
    bool dlgPhoneCalls = true;
    bool dlgSpeechReplay = true;
    ActiveSubtitle dlgSubtitle;
    PeerPhoneState dlgPeerPhone;
    uint8_t dlgLocalPhoneMode = 0;
    uint32_t dlgSpeechReplayed = 0;
    uint32_t dlgSpeechSilent = 0;
    DialogueStats dlgStats;
    // S8.1*/S8.4*/S8.7/S8.8/S8.9 story co-op (save guard/staging, companion hints, cutscenes, objectives, solo spectate).
    StoryCoopConfig storyCoopCfg;
    StoryCoopStats storyCoopStats;
    bool storyCoopCurtain = false;
    bool storyCoopSpecCam = false;
    uint32_t storyCoopLockedFiles = 0;
    // S9.2/S9.3 interiors, portal-tracker refresh & parallel side activities.
    PresenceConfig presenceCfg;
    PresenceStats presenceStats;
    PendingPresenceInvite presenceInvite;
    int presencePinnedInterior = 0;
    bool presencePinnedReady = false;
    SideActivityKind presenceSelectedAct = SideActivityKind::StreetRace;
    // S11.2/S11.3 SkyCam switch filter/audio & smooth alpha/fade transitions.
    PresentationConfig presCfg;
    PresentationStats presStats;
    PresentationOverlay presOverlay;
    bool presTraceActive = false;
    uint32_t presTraceCalls = 0;
    uint32_t presTraceLastHash = 0;
    int32_t presTraceLastLayer = -1;
    uint32_t presTraceSwitchHash = 0;
    int32_t presTraceSwitchLayer = -1;
    uint32_t presTraceSwitchCalls = 0;
    // S2.5 Look & Head + S2.8 Ambient Speech + S8.1* Save Activation + S8.5* Switch Guard.
    bool lookEnabled = true;
    LookStats lookStats{};
    bool speechEnabled = true;
    SpeechStats speechStats{};
    bool storyCoopSaveActivated = false;
    std::string storyCoopActivatedSlot;
    uint32_t switchSoloBlocked = 0;
    // S12.6 automatic & manual desync self-healing (Ev::Resync = 26).
    ResyncStats resyncStats{};
    // S13: Discord Rich Presence, live activities, Discord game invites & Ask-to-Join queue.
    DiscordConfig discordCfg;
    DiscordStats discordStats;
    std::vector<DiscordJoinRequest> discordJoinRequests;
    // S14: Native target-focus interactions (LT menu, Native-Anchor HUD, Ev::Interaction = 32).
    InteractionConfig intCfg;
    InteractionFrame intFrame;
    InteractionStats intStats;
    // S16: Interactive Map UI, independent dual waypoints, passenger adoption & Pause-Map HUD guard (Ev::MapUi = 33).
    MapUiConfig mapUiCfg;
    MapUiHudState mapUiHud;
    MapUiStats mapUiStats;
    // S15: In-Game Smartphone, BuckMe Co-op & Cross-Save Trade Bridge (Ev::PhoneTrade = 34).
    PhoneTradeView phoneTrade{};
    // Pre-connect save reminder, Jason/Lucia story-switch readiness & two-tier experimental unlock.
    PreflightSnapshot preflight{};
    uint8_t peerCoopFlags = 0;
    bool myHandsUp = false;
    // The partner on screen (0..1 of the game's client area), for the name tag.
    bool tagShown = false;
    float tagX = 0, tagY = 0, tagMetres = 0;
    // Live render-thread zero-lag overhead tag anchor (projected on every D2D1 Present frame).
    bool tagLiveActive = false;
    uintptr_t tagEntityPtr = 0;
    Vec3 tagWorldRoot{};
    float tagHeadDz = 1.12f;
    Vec3 localWorldPos{};
    // Settings.
    bool panel = true, tags = true;
    // The ghost (F9) or a recording playing, for the status pill.
    std::string ghost;
};

enum class Cmd : uint8_t {
    Host, Join, Leave, Fly, Probe, Name, Port, Panel, Tags, Close, Swap, Resume, Upload, NetLog, DiagSave, SimLine,
    RestoreBody, StorySlot, HandsUp, WantedMode, WantedRadius, WorldDoors, WorldPickups, WorldObjects,
    StreamEnabled, StreamFarBlip, StreamHideDist, DriverSwap, VehDamage, VehRemoteDamage, VehLightsHorn, VehTypeProfiles,
    SavePersonalVeh, SummonPersonalVeh, PersonalVehAccess,
    Chat, CommsBlip, CommsColour, CommsWaypoint, CommsChat, HudPartner,
    PlacePing, CommsPings, CommsPingSound, HudEdgeArrows,
    CombatAim, CombatArmIk, CombatThrows, FriendlyFire, DownedEnabled, NoWheelSlowmo, ReloadSync,
    RobberyEnabled, RobberyHostages, RobberySplitMode, RobberyHideoutEscape, RobberyClaimLoot,
    EconEnabled, EconGuestProfile, EconCashTransfers, EconProperties, EconPropertyAccess, EconInventory,
    EconSendCash, EconRegisterProp, EconInviteProp, EconReplyPropInvite, EconSaveGarage, EconUseSnack, EconGiveMedkit,
    ShopShops, ShopWeaponMods, ShopWorkshops, ShopSafehouses, ShopRealCash,
    ShopBuySnack, ShopBuyAmmo, ShopBuyArmour, ShopRepairVeh, ShopWashVeh,
    ShopToggleSleep, ShopGarageCycle, ShopGarageSave, ShopGarageSummon,
    MissionEnabled, MissionSuppressGuest, MissionInviteOnStart, MissionCutsceneRelease,
    MissionSendInvite, MissionAcceptInvite, MissionDeclineInvite, MissionToggleTest,
    MissionSaveSync, MissionFarEntities, StoryWheelGuard, StorySwitchMode, SaveCoopProgress,
    DialogueEnabled, DialogueSubtitles, DialoguePhoneCalls, DialogueSpeechReplay, DialogueTestLine,
    StoryAutosaveLock, StorySaveStaging, StoryCompanionHints, StoryCutsceneSync, StoryCutsceneSkipMutual,
    StoryMissionObjectives, StorySoloAutoSpectate,
    StoryStageSave, StoryRestoreGuard, StoryCutsceneSkip, StoryCutsceneToggle,
    StoryMarkObjective, StoryTriggerCheckpoint, StoryFlyToObjective, StoryToggleSolo, StoryToggleSpectate,
    PresenceInteriors, PresencePortalRefresh, PresenceSideActivities,
    PresenceCycleAct, PresenceToggleAct, PresenceSendInvite, PresenceAcceptInvite, PresenceDeclineInvite,
    PresenceRefreshPortal,
    SkyCamFx, SkyCamSound, Transitions, PreviewSkyCam, PreviewTransition, SkyCamPostFxTrace, SkyCamPostFxApply,
    LookEnabled, SpeechEnabled, SpeechTestLine, StoryActivateSave,
    ResyncNow,
    DiscordEnabled, DiscordAllowJoin, DiscordAutoAccept, DiscordShowCharacter, DiscordShowActivity,
    DiscordShowPartner, DiscordStatusDisplay, DiscordAcceptReq, DiscordDeclineReq, DiscordPrepareInvite,
    DiscordRegisterUri,
    IntEnabled, IntStyle, IntHideTaunt, IntKeepPill, IntMaxRange, IntVehicleCtx, IntCompanionOrders, IntCoupleActions,
    IntGreetTest, IntCompanionToggle,
    MapUiEnabled, MapUiIndepWp, MapUiPassengerAdopt, MapUiClickableDots, MapUiFollowWp, MapUiHideHud,
    MapUiMinimapPill, MapUiHoverCard, MapUiPauseMapRe, MapUiDiagProbe,
    MapUiFollowPartner, MapUiAdoptPeerWp, MapUiStopFollow,
    PhoneTradeEnabled, PhoneTradeNativeTiles, PhoneTradeBuckMePrompt, PhoneTradeLuzMenuTile,
    PhoneTradeMaxDist, PhoneTradeEscrowTimeout, PhoneTradeMaxCash, PhoneTradeZeroBankFallback,
    PhoneTradeOpenApp, PhoneTradeCloseApp, PhoneTradeSetTab, PhoneTradeToggleLuzMenu,
    PhoneTradeSendBuckMe, PhoneTradeSendPocket, PhoneTradeSendWeapon, PhoneTradeSendAmmo,
    PhoneTradeAcceptOffer, PhoneTradeDeclineOffer, PhoneTradeCancelOutgoing,
    PreflightConfirm, PreflightCancel, PreflightBackup, PreflightQuickSave, PreflightWarn,
    PreflightExpUnlock, PreflightExpRamSwitch,
    NetLan, NetUpnp, NetIpv6,
    FriendForget, FriendsOn,  // S1.11
    FriendAction, FriendsOnline  // S1.11b
};

struct Command {
    Cmd cmd;
    std::string text;
    int value = 0;
};

class Bridge {
public:
    Bridge() : view_(std::make_shared<const View>()) {}
    void publish(std::shared_ptr<const View> v) {
        if (!v) return;
        std::lock_guard<std::mutex> l(m_);
        view_ = std::move(v);
    }
    std::shared_ptr<const View> view() const {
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
    // S10.5: the chat line is open (keys go to it); whether one may be opened (connected, chat on); its key.
    std::atomic<bool> chatOpen{false}, chatReady{false};
    std::atomic<uint32_t> chatKey{'Y'};
    // S10.4: 3D world ping hotkey state.
    std::atomic<bool> pingReady{false};
    std::atomic<uint32_t> pingKey{'B'};
    // S14: true while the target-focus interaction corner menu is visible (gates Q/G/Tab/H capture).
    std::atomic<bool> interactionActive{false};
    // S14: true while GTA VI's native TALK (A) / TAUNT (X) menu is replacing the on-foot interaction card.
    std::atomic<bool> interactionNativeMode{false};
    // S16: fiber tick heartbeat (for render-thread pause detection without game natives) & pause-map probe telemetry.
    std::atomic<uint64_t> lastFiberTickMs{0};
    std::atomic<bool> mapUiGamepadAPulse{false};
    std::atomic<bool> mapUiHoverActive{false};
    // S15: Smartphone app open / dock active / BuckMe banner active flags (gates phone keys & game input block).
    std::atomic<bool> phoneAppOpen{false};
    std::atomic<bool> phoneDockActive{false};
    std::atomic<bool> buckMePromptActive{false};
    std::atomic<bool> phoneLuzMenuAvail{false};
    std::atomic<int> phoneNativeFocusIdx{-1};   // live UiHomeScreenApp._focusedIndex (0..15, -1 unknown)
    std::atomic<int> phoneVirtualSlot{-1};      // -1 native cursor, 14 = LuzLink tile, 15 = LuzMenu tile

    void publishMapProbe(const PauseMapProbeSnapshot& snap, MapHoverTarget hover) {
        std::lock_guard<std::mutex> l(m_);
        mapProbe_ = snap;
        mapHover_ = hover;
        hasMapProbe_ = true;
    }
    bool readMapProbe(PauseMapProbeSnapshot& outSnap, MapHoverTarget& outHover) const {
        std::lock_guard<std::mutex> l(m_);
        if (!hasMapProbe_) return false;
        outSnap = mapProbe_;
        outHover = mapHover_;
        return true;
    }

private:
    mutable std::mutex m_;
    std::shared_ptr<const View> view_;
    std::vector<Command> cmds_;
    bool hasMapProbe_ = false;
    PauseMapProbeSnapshot mapProbe_{};
    MapHoverTarget mapHover_ = MapHoverTarget::None;
};

}  // namespace luzlink
