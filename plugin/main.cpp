// LuzLink.asi: LuzHook loads it from mods\Luz. M1 the ghost, M2 a real second player over the encrypted channel
// (protocol 4, docs/kanal.md). The co-op card (F4) is a Luz card, drawn by luzui on its own render thread (card.h);
// this file is the script fiber: it runs the ghost and the link, and passes a View to the card (view.h).
//
// Keys (game in front): F4 co-op card, F9 ghost on/off, F10 puppet mode, F11 pretend line, Shift+F9 record,
// Shift+F10 play the newest recording.
#include <windows.h>

#include <atomic>
#include <cmath>
#include <memory>
#include <string>

#include "card.h"
#include "ghost.h"
#include "modlist.h"
#include "natives.h"
#include "view.h"

namespace {

enum Action : uint32_t {
    kToggleLive = 1,
    kCycleMode = 2,
    kCycleNet = 4,
    kToggleRecord = 8,
    kTogglePlayback = 16,
    kHands = 32,
};
std::atomic<uint32_t> g_actions{0};
std::atomic<bool> g_swapHeld{false};
// S1.7: the script fiber's last frame, and LuzLink's own thread that keeps the link alive while there is none.
std::atomic<uint64_t> g_tickAt{0};
std::atomic<bool> g_beatStop{false};  // T or the d-pad's left, held (S1.5: swap the lead beside the partner)  // the keyboard handler may run off the fiber: it only sets bits
luzlink::Bridge g_bridge;
std::unique_ptr<luzlink::Card> g_card;
DWORD g_fls = FLS_OUT_OF_INDEXES;
HMODULE g_module;
luzlink::Ghost* g_ghost;  // never deleted: its destructor would call natives off the fiber

wchar_t typed(DWORD key, BYTE scan) {
    // An address needs digits, dots and a colon: those straight from the key, whatever the layout and Shift say (T60:
    // on a German layout "127.0.0.1:27320" arrived as "127.0.0.1.2320").
    const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    if (key >= '0' && key <= '9' && !shift) return static_cast<wchar_t>(key);
    if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return static_cast<wchar_t>(L'0' + (key - VK_NUMPAD0));
    if (key == VK_DECIMAL) return L'.';
    if (key == VK_OEM_PERIOD) return shift ? L':' : L'.';
    BYTE state[256] = {};
    for (int vk : {VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_MENU, VK_LMENU, VK_RMENU})
        if (GetAsyncKeyState(vk) & 0x8000) state[vk] = 0x80;
    if (GetKeyState(VK_CAPITAL) & 1) state[VK_CAPITAL] = 1;
    wchar_t buf[4] = {};
    const int n = ToUnicode(key, scan, state, buf, 4, 0x4);  // 0x4: leaves dead-key state alone
    return n == 1 && buf[0] >= 32 ? buf[0] : 0;
}

void onKey(DWORD key, WORD, BYTE scan, BOOL, BOOL, BOOL wasDownBefore, BOOL isUpNow) {
    if (key == 'T' || key == VK_GAMEPAD_DPAD_LEFT) g_swapHeld = !isUpNow && !g_bridge.open;
    if (isUpNow || !g_card) return;
    const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    if (key == VK_F4 && !shift) {  // F4: F8 belongs to World Smith
        if (!wasDownBefore) g_card->toggle();
        return;
    }
    if (g_bridge.open) {  // the card takes every key, repeats included (holding Backspace)
        const bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0 && !(GetAsyncKeyState(VK_MENU) & 0x8000);
        g_card->key(key, ctrl ? 0 : typed(key, scan), ctrl);
        return;
    }
    if (wasDownBefore) return;
    uint32_t a = 0;
    if (key == VK_F9) a = shift ? kToggleRecord : kToggleLive;
    else if (key == VK_F10) a = shift ? kTogglePlayback : kCycleMode;
    else if (key == VK_F11) a = shift ? kHands : kCycleNet;
    if (a) g_actions.fetch_or(a);
}

// LuzHook deletes a plugin's script fibers before it frees the plugin: the fiber's FLS value going away is the sign
// to end the render thread, which then lets go of the module itself (as in Luz and LuzMenu).
void WINAPI onScriptGone(void* value) {
    if (value) {
        luz::ui::requestStop();
        g_beatStop = true;
    }
}

// While the game runs no scripts (its pause menu, a loading screen), the fiber does not tick: this thread answers
// for it, ten times a second, so the partner sees "paused" instead of a lost connection. It holds a reference on
// this module and lets go of it as it ends (as luzui's render thread), so unloading waits for it.
DWORD WINAPI pauseBeat(void*) {
    while (!g_beatStop) {
        Sleep(100);
        const uint64_t at = g_tickAt;
        if (g_ghost && at && GetTickCount64() - at > 1500) g_ghost->pauseBeat();  // a hitch (a spawn) is no pause
    }
    FreeLibraryAndExitThread(g_module, 0);
}

// mods\Luz: LuzHook's answer, not the folder of the copy it may load this module from.
std::wstring homePath() {
    char b[MAX_PATH] = {};
    if (getHomePath(b, sizeof(b)) <= 0) return L".";
    wchar_t w[MAX_PATH] = {};
    MultiByteToWideChar(CP_UTF8, 0, b, -1, w, MAX_PATH);
    return w;
}

// World to screen (0..1). The native's two outputs are pointers; 16-byte buffers in case it writes vectors.
bool toScreen(luzlink::Vec3 p, float& x, float& y) {
    alignas(16) float bx[4] = {}, by[4] = {};
    const BOOL ok = GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(luzlink::game::toGame(p), reinterpret_cast<uint64_t>(bx),
                                                                reinterpret_cast<uint64_t>(by));
    x = bx[0], y = by[0];
    return ok && x > 0 && x < 1 && y > 0 && y < 1;
}

std::string leadOf(uint64_t model) {
    const char* n = luzlink::game::leadName(model);
    return std::string(n) == "ped" ? std::string() : n;
}

void scriptBody() {
    using namespace luzlink;
    if (g_fls != FLS_OUT_OF_INDEXES) FlsSetValue(g_fls, reinterpret_cast<void*>(1));
    if (!luz::ui::start(g_card.get(), 0.f)) logLine("LuzLink: could not start the card's renderer");
    const std::wstring home = homePath();
    const std::wstring ini = home + L"\\settings\\LuzLink.ini";
    // On the heap, not the fiber's stack: LuzHook deletes the fiber before DllMain, which still says goodbye with it.
    g_ghost = new Ghost();
    Ghost& ghost = *g_ghost;
    ghost.load(home);
    {
        HMODULE self = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&pauseBeat), &self)) {
            if (HANDLE th = CreateThread(nullptr, 0, pauseBeat, nullptr, 0, nullptr)) CloseHandle(th);
            else FreeLibrary(self);
        }
    }
    uint64_t inWorldSince = 0;
    bool resumeTried = false;
    {
        std::vector<ModInfo> mods = installedMods(home);
        std::string list;
        for (const auto& md : mods) list += (list.empty() ? "" : ", ") + md.name + " " + md.version;
        logLine(("LuzLink: mods compared with the partner: " + list).c_str());
        ghost.setMods(std::move(mods));
    }
    bool panel = GetPrivateProfileIntW(L"hud", L"panel", 1, ini.c_str()) != 0;
    bool tags = GetPrivateProfileIntW(L"hud", L"tags", 1, ini.c_str()) != 0;
    std::vector<LocalAddress> addrs;
    uint32_t addrsAt = 0;
    logLine("LuzLink: loaded (0.12.0, protocol 5: shared entities; F4 co-op card, F9 ghost, F10 mode, F11 "
            "line, Shift+F9 record, Shift+F10 play)");
    for (;;) {
        const uint32_t a = g_actions.exchange(0);
        if (a & kToggleLive) ghost.toggleLive();
        if (a & kCycleMode) ghost.cycleMode();
        if (a & kCycleNet) ghost.cycleNet();
        if (a & kHands) ghost.handsUp();
        if (a & kToggleRecord) ghost.toggleRecording();
        if (a & kTogglePlayback) ghost.togglePlayback();
        for (const Command& c : g_bridge.take()) {
            switch (c.cmd) {
            case Cmd::Host: ghost.host(); break;
            case Cmd::Join: ghost.join(c.text); break;
            case Cmd::Leave: ghost.leave(); break;
            case Cmd::Fly: ghost.flyToPartner(); break;
            case Cmd::Probe: ghost.probe(); break;
            case Cmd::Swap: ghost.swapToggle(); break;
            case Cmd::RestoreBody: ghost.restoreBody(); break;
            case Cmd::HandsUp: ghost.handsUp(); break;
            case Cmd::Resume: ghost.setResume(c.value != 0); break;
            case Cmd::Upload: ghost.setUpload(static_cast<uint32_t>(c.value)); break;
            case Cmd::NetLog: ghost.setNetLog(c.value != 0); break;
            case Cmd::DiagSave: ghost.saveDiagSnapshot(); break;
            case Cmd::SimLine: ghost.setSimLine(c.value); break;
            case Cmd::Name: ghost.setName(c.text); break;
            case Cmd::Port: ghost.setPort(static_cast<uint16_t>(c.value)); break;
            case Cmd::Panel:
                panel = c.value != 0;
                WritePrivateProfileStringW(L"hud", L"panel", panel ? L"1" : L"0", ini.c_str());
                break;
            case Cmd::Tags:
                tags = c.value != 0;
                WritePrivateProfileStringW(L"hud", L"tags", tags ? L"1" : L"0", ini.c_str());
                break;
            default: break;
            }
        }
        g_tickAt = GetTickCount64();
        // S1.7: after a restart, back into the last session once the player has been in the world for 3 s.
        if (!resumeTried) {
            const Entity me = PLAYER::PLAYER_PED_ID();
            if (!me.valid()) inWorldSince = 0;
            else if (!inWorldSince) inWorldSince = GetTickCount64();
            else if (GetTickCount64() - inWorldSince > 3000) resumeTried = true, ghost.resume();
        }
        ghost.swapKey(g_swapHeld);
        if (ghost.status().swapNear) blockGameKey('T');  // beside the partner T is the swap's
        ghost.tick();

        // The card: keys and the pad stay away from the game. LuzHook hands the pad's buttons to onKey as VK_GAMEPAD_*.
        const bool open = g_bridge.open;
        if (open) {
            blockGameInput(LH_BLOCK_KEYBOARD | LH_BLOCK_PAD_NAV);
            if (!addrsAt || GetTickCount() - addrsAt > 5000) {
                addrs = localAddresses();
                addrsAt = GetTickCount();
            }
        }

        const Ghost::Status& s = ghost.status();
        View v;
        v.session = s.source == Ghost::Source::Net;
        v.guest = s.guest;
        v.flying = s.flying;
        v.state = static_cast<int>(s.link);
        v.refusal = static_cast<int>(s.refusal);
        v.why = s.why;
        v.peerAddr = s.peerAddr;
        v.peerName = s.peerName;
        v.peerLead = leadOf(s.peerModel);
        v.lastJoined = ghost.lastJoined();
        v.message = s.message;
        v.messageAge = game::nowMs() - s.messageAt;
        v.port = ghost.port();
        v.listenPort = s.port;
        v.name = ghost.name();
        for (const auto& ad : addrs) v.addresses.push_back({ad.ip + ":" + std::to_string(v.session && !v.guest ? s.port : ghost.port()), ad.kind});
        v.encrypted = s.encrypted;
        v.code = s.code;
        v.rttMs = s.stats.rttMs;
        v.rttVarMs = s.stats.rttVarMs;
        v.loss = s.stats.loss;
        v.upBps = s.stats.upBps;
        v.downBps = s.stats.downBps;
        v.inFlight = s.stats.inFlight;
        v.queued = s.stats.queued;
        v.resent = s.stats.resent;
        v.eventsIn = s.stats.eventsIn;
        v.eventsOut = s.stats.eventsOut;
        v.packetsIn = s.netIn;
        v.packetsOut = s.netOut;
        v.rejected = s.stats.rejected;
        v.silentMs = s.silentMs;
        v.probing = s.probing;
        v.probeDone = s.probeDone;
        v.probeResult = s.probeResult;
        v.probeOk = s.probeOk;
        v.me = s.meInfo;
    v.peer = s.peerInfo;
    v.checks = s.checks;
    v.fit = s.fit;
    v.myRole = static_cast<int>(s.myLead);
    v.peerRole = static_cast<int>(s.peerLead);
    v.swapAsked = s.swapAsked;
    v.swapPeerAsked = s.swapPeerAsked;
    v.swapNear = s.swapNear;
    v.swapHold = s.swapHold;
    v.swapLeftMs = s.swapLeftMs;
    v.bodyPhase = static_cast<int>(s.body.phase);
    v.bodyOriginalLead = static_cast<int>(s.body.originalLead);
    v.bodyTransformed = s.body.transformed;
    v.bodyBackedUp = s.body.backedUp;
    v.bodyBackupOk = s.body.backupOk;
    v.bodyBlocked = static_cast<int>(s.body.blocked);
    v.bodyWeaponsQueued = static_cast<uint32_t>(s.body.weaponsQueued);
    v.bodyWeaponsTotal = static_cast<uint32_t>(s.body.weaponsTotal);
    v.peerPaused = s.peerPaused;
    v.sendHz = s.sendHz;
    v.paceScale = s.paceScale;
    v.congested = s.congested;
    v.slowdowns = s.slowdowns;
    v.stateBps = s.stats.stateBps;
    v.statesHeld = s.stats.statesHeld;
    v.upload = ghost.upload();
    v.diagSec = s.diagSec;
    v.diagHaveSec = s.diagHaveSec;
    v.sync = s.sync;
    v.netLogOn = s.netLogOn;
    v.netLogFile = s.netLogFile;
    v.simLine = s.simLine;
    v.myVitals = s.myVitals;
    v.myVitalsValid = s.myVitalsValid;
    v.peerVitals = s.peerVitals;
    v.peerVitalsValid = s.peerVitalsValid;
    v.peerVitalsDetailed = s.peerVitalsDetailed;
    v.peerDamagedAgeMs = s.peerDamagedAgeMs;
    v.appearEnabled = s.appearance.enabled;
    v.appearSurface = s.appearance.syncSurface;
    v.appearSdkBridge = s.appearance.usingSdkBridge;
    v.appearHaveLocal = s.appearance.haveLocal;
    v.appearHavePeer = s.appearance.havePeer;
    v.appearLastOk = s.appearance.lastOutfitOk;
    v.appearMismatch = s.appearance.modelMismatch;
    v.appearLocal = s.appearance.local;
    v.appearPeer = s.appearance.peer;
    v.appearSent = s.appearance.sentCount;
    v.appearRecv = s.appearance.recvCount;
    v.appearApplied = s.appearance.outfitsApplied;
    v.appearFailed = s.appearance.outfitsFailed;
    v.appearSurfApplied = s.appearance.surfacesApplied;
    v.appearMethod = s.appearance.lastMethod;
    v.myPose = s.myPose;
    v.peerPose = s.peerPose;
    v.myHandsUp = s.myHandsUp;
    v.resume = ghost.resumeOn();
    v.panel = panel;
        v.tags = tags;
        if (s.source == Ghost::Source::Live) v.ghost = "ghost: " + std::string(s.puppetName ? s.puppetName : "") + " follows you";
        else if (s.source == Ghost::Source::File) v.ghost = "playing a recording";
        if (s.puppetAlive && s.source == Ghost::Source::Net && !s.flying) {
            float x, y;
            if (toScreen(s.puppetPos + Vec3{0, 0, 1.15f}, x, y)) {
                const Entity me = PLAYER::PLAYER_PED_ID();
                const Vec3 mine = me.valid() ? game::fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE)) : s.puppetPos;
                v.tagShown = true;
                v.tagX = x;
                v.tagY = y;
                v.tagMetres = length(s.puppetPos - mine);
            }
        }
        g_bridge.publish(std::move(v));
        WAIT(0);
    }
}

// A fault inside LuzLink's script: where, as an offset into this module (build/Release/LuzLink.map names it), so a
// crash on start is found from the log alone (2026-12-13, 01:25: "faulted (0xC0000005)" and no more).
int noteFault(EXCEPTION_POINTERS* e) {
    const auto at = reinterpret_cast<uintptr_t>(e->ExceptionRecord->ExceptionAddress);
    HMODULE in = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(at), &in);
    wchar_t name[MAX_PATH] = L"?";
    if (in) GetModuleFileNameW(in, name, MAX_PATH);
    char b[512];
    std::snprintf(b, sizeof b, "LuzLink: FAULT 0x%08lX at %ls+0x%llX (LuzLink+0x%llX)%s", e->ExceptionRecord->ExceptionCode,
                  wcsrchr(name, L'\\') ? wcsrchr(name, L'\\') + 1 : name,
                  static_cast<unsigned long long>(at - reinterpret_cast<uintptr_t>(in)),
                  static_cast<unsigned long long>(at - reinterpret_cast<uintptr_t>(g_module)),
                  e->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && e->ExceptionRecord->NumberParameters >= 2
                      ? (e->ExceptionRecord->ExceptionInformation[0] ? " writing" : " reading")
                      : "");
    logLine(b);
    return EXCEPTION_EXECUTE_HANDLER;
}

// The script: a fault is logged and LuzLink then idles (its threads told to end), so a reload still unloads it
// instead of hanging on threads that never heard the end (01:26: the game stopped responding).
void scriptMain() {
    __try {
        scriptBody();
    } __except (noteFault(GetExceptionInformation())) {
    }
    luz::ui::requestStop();
    g_beatStop = true;
    g_ghost = nullptr;  // half-done: nobody touches it any more (DllMain's goodbye neither)
    for (;;) WAIT(0);
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        g_card = std::make_unique<luzlink::Card>(homePath(), &g_bridge);
        g_fls = FlsAlloc(onScriptGone);
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        if (g_ghost) g_ghost->goodbye();  // the partner hears it at once
        luzlink::closeAllSockets();  // its objects are never destroyed on unload: the port would stay taken
        scriptUnregister(module);
        if (g_fls != FLS_OUT_OF_INDEXES) FlsFree(g_fls);
        if (!reserved) g_card.reset();
        else (void)g_card.release();  // the process ends: leave the GPU objects to it
    }
    return TRUE;
}
