// LuzLink plugin: the co-op card (F4) in the Luz design (luzui, as Luz on F3 and LuzMenu on F2), and while it is
// closed the status pill and the name tag over the partner. Tabs: Session (host, join, fly to the partner, leave,
// your addresses), Connection (state, ping, loss, rates, encryption, safety code, the channel test), Settings (name,
// port, what shows). One Luz card at a time (CardLock 3).
//
// Runs on luzui's render thread. It never calls the game: it reads the fiber's View and pushes Commands (view.h).
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <d2d1_1.h>

#include "ui/cardlock.h"
#include "ui/kit.h"
#include "ui/overlay.h"
#include "mapui.h"
#include "view.h"

namespace luzlink {

class Card final : public luz::ui::Painter {
public:
    // HOME: mods\Luz (the Luz look is read from settings\Luz.ini there).
    Card(std::wstring home, Bridge* bridge);

    // Any thread.
    void toggle();
    // S10.5: the chat line (card_comms.cpp). While it is up, key() feeds it.
    void openChat();
    // A key while open: VK, the character it types (0 none), Ctrl/Shift held.
    void key(uint32_t vk, wchar_t ch, bool ctrl, bool shift = false);

    bool active() override;
    void tick(double t) override;
    void paint(luz::ui::Gfx& g, float w, float h, double t) override;
    void onDeviceLost() override {
        kit_.drop();
        luzGrad_.Reset();
    }
    void onStop() override;

private:
    enum class K : uint16_t {  // 256+ rows since the invite answers: uint8_t wrapped onto Host/Join
        Header, Host, Join, Last, Fly, Leave, Address, Status, Partner, Ping, Loss, Rate, Events, Crypto, Code,
        Probe, Name, Port, Panel, Tags, Compat, Roles, Swap, Resume, Pace, Upload,
        DiagSync, DiagPuppet, DiagCheck, DiagStates, DiagEvents, DiagPerf, DiagAppearance, DiagEntities, DiagTraffic,
        DiagWanted, DiagWorldProps, DiagExplosions, DiagWorldState, DiagStreaming, DiagVehicles, DiagVehDetail,
        DiagVehOwner, DiagNetLog, DiagSave, DiagSimLine, Body, RestoreBody, Vitals, StorySlot, HandsUp, DriverSwap,
        SavePersonalVeh, SummonPersonalVeh, PersonalVehAccess, WantedMode, WantedRadius, WorldDoors, WorldPickups,
        WorldObjects, StreamEnabled, StreamFarBlip, StreamHideDist, VehDamage, VehRemoteDamage, VehLightsHorn,
        VehTypeProfiles, ChatOpen, PlacePing, DiagComms, CommsChat, CommsBlip, CommsColour, CommsWaypoint,
        CommsPings, CommsPingSound, HudPartner, HudEdgeArrows,
        CombatAim, CombatArmIk, CombatThrows, DiagGunplay, FriendlyFire, DiagCombat,
        DownedEnabled, ReloadSync, NoWheelSlowmo, DiagDowned,
        RobberyClaimLoot, DiagRobbery, RobEnabled, RobHostages, RobSplitMode, RobHideoutEscape,
        DiagEconomy, EconEnabled, EconGuestProfile, EconCashTransfers, EconProperties, EconPropertyAccess, EconInventory,
        EconSendCash, EconRegisterProp, EconInviteProp, EconAcceptInvite, EconSaveGarage, EconUseSnack, EconGiveMedkit,
        DiagShops, ShopShops, ShopWeaponMods, ShopWorkshops, ShopSafehouses, ShopRealCash,
        ShopBuySnack, ShopBuyAmmo, ShopBuyArmour, ShopRepairVeh, ShopWashVeh,
        ShopToggleSleep, ShopGarageCycle, ShopGarageSave, ShopGarageSummon,
        DiagMission, MissionEnabled, MissionSuppressGuest, MissionInviteOnStart, MissionCutsceneRelease,
        MissionFlyToHost, MissionSendInvite, MissionToggleTest,
        DiagDialogue, SaveCoopProgress, DialogueTestLine,
        MissionSaveSync, MissionFarEntities, StoryWheelGuard, StorySwitchMode,
        DialogueEnabled, DialogueSubtitles, DialoguePhoneCalls, DialogueSpeechReplay,
        DiagStoryCoop, StoryAutosaveLock, StorySaveStaging, StoryCompanionHints, StoryCutsceneSync,
        StoryCutsceneSkipMutual, StoryMissionObjectives, StorySoloAutoSpectate,
        StoryStageSave, StoryRestoreGuard, StoryCutsceneSkip, StoryCutsceneToggle,
        StoryMarkObjective, StoryTriggerCheckpoint, StoryFlyToObjective, StoryToggleSolo, StoryToggleSpectate,
        DiagPresence, PresenceInteriors, PresencePortalRefresh, PresenceSideActivities,
        PresenceCycleAct, PresenceToggleAct, PresenceSendInvite, PresenceAcceptInvite, PresenceRefreshPortal,
        DiagPresentation, SkyCamFx, SkyCamSound, Transitions, SkyCamPostFxTrace, SkyCamPostFxApply, PreviewSkyCam, PreviewTransition,
        DiagLookSpeech, DiagResync, LookEnabled, SpeechEnabled, SpeechTestLine, StoryActivateSave,
        DiscordStatus, DiscordPrepareInvite, DiscordAcceptReq, DiscordDeclineReq, DiscordRegisterUri,
        DiagDiscord, DiscordEnabled, DiscordAllowJoin, DiscordAutoAccept, DiscordShowCharacter,
        DiscordShowActivity, DiscordShowPartner, DiscordStatusDisplay,
        DiagInteraction, IntEnabled, IntStyle, IntHideTaunt, IntKeepPill, IntMaxRange, IntVehicleCtx,
        IntCompanionOrders, IntCoupleActions, IntGreetTest, IntCompanionToggle,
        MapUiFollowPartner, MapUiAdoptPeerWp, DiagMapUi,
        MapUiEnabled, MapUiIndepWp, MapUiPassengerAdopt, MapUiClickableDots, MapUiFollowWp, MapUiHideHud,
        MapUiMinimapPill, MapUiHoverCard, MapUiPauseMapRe, MapUiDiagProbe,
        PhoneTradeOpen, DiagPhoneTrade, PhoneTradeEnabled, PhoneTradeNativeTiles, PhoneTradeBuckMePrompt,
        PhoneTradeLuzMenuTile, PhoneTradeMaxDist, PhoneTradeEscrowTimeout, PhoneTradeMaxCash,
        PhoneTradeZeroBankFallback,
        PreflightSaveNotice, PreflightQuickSave, PreflightBackup, PreflightSwitchStatus,
        PreflightWarnSetting, PreflightExpUnlock, PreflightExpRamSwitch, PreflightConfirm, PreflightCancel,
        ReleaseNotes,
        Invite, Reply, MyCode, LanHost, Path, NetLan, NetUpnp, NetIpv6, DiagMeet,  // S1.10
        RoomCreate, RoomJoin, RoomCode, Friend, FriendsOn,                        // S1.11
        FriendAccept, FriendDecline, FriendsOnline,                               // S1.11b
        EconDeclineInvite, MissionDeclineInvite, PresenceDeclineInvite            // invite answers
    };
    struct Row {
        K k;
        std::wstring label, help;
        std::string data;  // Address: the address with port
        std::string kind;  // Address: LAN, Tailscale …
    };
    struct Key {
        uint32_t vk;
        wchar_t ch;
        bool ctrl;
        bool shift = false;
    };

    std::wstring tr(const wchar_t* en, const wchar_t* de) const { return de_ ? de : en; }
    std::vector<Row> rows() const;
    bool selectable(const Row& r) const { return r.k != K::Header; }
    bool textRow(K k) const { return k == K::Join || k == K::Reply || k == K::Name || k == K::Port; }
    std::string* field(K k);
    void onKey(const Key& k, double t);
    void moveSel(int dir);
    void activate(const Row& r, double t);
    void say(const std::wstring& text, luz::ui::Tone tone, double t);
    std::wstring stateText() const;
    std::wstring refusalText() const;  // why the host said no, in a sentence (S1.3)
    std::wstring target() const;       // whom a guest calls: the address, or the invite code's start
    std::wstring ago(const std::string& friendId) const;  // S1.11
    const View::FriendRow* friendOf(const std::string& id) const;  // S1.11b
    void addFriendRows(std::vector<Row>& r, bool inviting) const;   // S1.11b: the Play tab's friends
    const Check* checkOf(const Row& r) const;
    D2D1_COLOR_F fitColor(Fit f) const;
    D2D1_COLOR_F syncColor(SyncLevel l) const;
    D2D1_COLOR_F vitalHealthColor(const VitalsState& v) const;
    D2D1_COLOR_F stateColor() const;
    std::wstring rowValue(const Row& r) const;

    void paintCard(luz::ui::Gfx& g, float w, float h, double t, double dt);
    void paintStatus(luz::ui::Gfx& g, const luz::ui::Card& c);
    void paintField(luz::ui::Gfx& g, float right, float cy, const std::string& text, const std::wstring& empty,
                    bool chosen, bool hl, double t);
    void paintBar(luz::ui::Gfx& g, float right, float cy, float w, float v, D2D1_COLOR_F fill, bool hl);
    void paintHud(luz::ui::Gfx& g, float w, float h, double t, double dt, float alpha);
    // S11.2/S11.3 full-screen switch filter, hop flash & alpha/fade transition veil (render thread only).
    void paintPresentation(luz::ui::Gfx& g, float w, float h);
    // S14: Luz-HUD Bottom-Right interaction menu (full target-focus fade-in card & slim 1-line vehicle pill).
    void paintInteractionAnchor(luz::ui::Gfx& g, float w, float h, float alpha, float slideAmt,
                                const InteractionFrame& fr);
    void paintLuzAccentBar(luz::ui::Gfx& g, float x0, float y0, float x1, float h, float alpha, bool danger = false);
    // S16 (card_mapui.cpp): Render-thread Pause-Map SEH probe, Hover/1-Click overlay & Minimap Navi Pill (zero natives).
    void tickMapUi(double t);
    void paintPauseMapOverlay(luz::ui::Gfx& g, float w, float h, double t);
    void paintMinimapNavPill(luz::ui::Gfx& g, float w, float h, float alpha);
    // S15 (card_phonetrade.cpp): In-phone Homescreen tiles, BuckMe banner & 3-tab luzui Smartphone App (zero natives).
    void tickPhoneTrade(double t);
    void phoneKeyPressed(const Key& k);
    void paintPhoneTrade(luz::ui::Gfx& g, float w, float h, double t);
    // Render-thread state close helper (never called from input threads).
    void close() {
        want_.store(false, std::memory_order_release);
        bridge_->open.store(false, std::memory_order_release);
    }
    // S10 (card_comms.cpp). Render thread only.
    void closeChat();
    void chatKeyPressed(const Key& k);
    void paintPartner(luz::ui::Gfx& g, float alpha);
    void paintChat(luz::ui::Gfx& g, float w, float h, double t);
    void paintPings(luz::ui::Gfx& g, float w, float h, double t, float alpha);
    void paintEdgeArrows(luz::ui::Gfx& g, float w, float h, float alpha);
    std::wstring home_;
    Bridge* bridge_;
    bool de_ = false;

    // Between threads.
    std::atomic<bool> want_{false}, hud_{false};
    std::atomic<bool> fxActive_{false};
    std::atomic<bool> chatWant_{false};
    std::atomic<bool> chatResetPending_{false};
    std::atomic<bool> phoneUiActive_{false};
    std::atomic<float> amount_{0.f}, hudShown_{0.f};
    std::mutex keysLock_;
    std::vector<Key> keys_;

    // Render thread.
    std::shared_ptr<const View> view_ = std::make_shared<const View>();
    luz::ui::Kit kit_;
    luz::ui::CardLock lock_{3};
    luz::ui::ListMotion list_;
    bool isOpen_ = false;
    double openedAt_ = 0, last_ = 0, pageAt_ = -10, statusAt_ = -10, nextLook_ = 0;
    int pageDir_ = 1;
    int tab_ = 0, sel_ = 1;
    std::string join_, reply_, name_, port_;
    std::string room_;               // S1.11: the six digits being typed
    std::string forgetArmed_;        // the friend Del was pressed on once (twice removes)
    double forgetAt_ = -10;
    std::string chat_;        // the line being typed (UTF-8)
    bool chatFresh_ = true;   // cleared when it opens
    bool nameDirty_ = false, portDirty_ = false;
    std::wstring status_;
    luz::ui::Tone statusTone_ = luz::ui::Tone::Info;
    unsigned long long lookTime_ = 0;
    // S16 render-thread pause-map probe & click state (zero game natives!).
    game::MapUiProbe mapProbe_;
    PauseMapProbeSnapshot mapProbeSnap_{};
    MapHoverTarget mapHover_ = MapHoverTarget::None;
    bool pauseMapHideHud_ = false;
    bool mapLmbWasDown_ = false;
    double nextMapProbe_ = 0.0;
    double lastMapClickAt_ = -10.0;
    double mapClickFeedbackAt_ = -10.0;
    std::wstring mapClickFeedback_;
    // Smooth fade/slide state for S14 Luz-HUD interaction menu & live zero-lag overhead partner tag.
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> luzGrad_;
    float intMenuAmt_ = 0.f;
    InteractionFrame lastIntFrame_{};
    float tagAlpha_ = 0.f;
    float lastTagX_ = 0.5f, lastTagY_ = 0.5f, lastTagMetres_ = 0.f;
    // S15 render-thread smartphone app UI state (zero game natives!).
    uint8_t phoneTab_ = 0;          // 0 BuckMe Co-op, 1 Weapons & Ammo, 2 Partner & Menus
    bool phoneUseBank_ = true;      // Tab 0: true = BuckMe checking (map-wide), false = Pocket cash (near-range)
    int phoneAmountIdx_ = 2;        // Tab 0: index into preset cash amounts ($100..$50,000)
    int phoneNoteIdx_ = 0;          // Tab 0: quick memo preset
    int phoneTab0Row_ = 0;          // Tab 0 focus: 0 channel, 1 amount, 2 memo, 3 send
    int phoneTab1Sel_ = 0;          // Tab 1 focus: incoming offers -> outgoing escrows -> local weapons -> local ammo
    int phoneTab2Sel_ = 0;          // Tab 2 focus: 0 F4, 1 LuzMenu, 2 Fly, 3 Swap, 4 Close
    bool phoneLmbWasDown_ = false;
    double lastPhoneClickAt_ = -10.0;
    float phoneAnimAmt_ = 0.f;
    int phoneHoverSlot_ = -1;       // -1 none, 14 LuzLink Row-4 Col-3, 15 LuzMenu Row-4 Col-4
    int phoneTab1Scroll_ = 0;       // First visible index rendered in Tab 1 list
    bool phoneHasTransform_ = false;
    D2D1_MATRIX_3X2_F phoneToScreen_ = D2D1::Matrix3x2F::Identity();
    D2D1_RECT_F phoneRectTileLuzLink_{};
    D2D1_RECT_F phoneRectTileLuzMenu_{};
    D2D1_RECT_F phoneRectBuckMeBanner_{};
    D2D1_RECT_F phoneRectTabs_[3]{};
    D2D1_RECT_F phoneRectRows_[4]{};
    D2D1_RECT_F phoneRectBankCard_{};
    D2D1_RECT_F phoneRectPocketCard_{};
    D2D1_RECT_F phoneRectListItems_[8]{};
    D2D1_RECT_F phoneRectMenuItems_[5]{};
    D2D1_RECT_F phoneRectPrimaryBtn_{};
    D2D1_RECT_F phoneRectSecondaryBtn_{};
};

}  // namespace luzlink
