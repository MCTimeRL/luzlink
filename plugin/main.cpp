// LuzLink.asi: LuzHook loads it from mods\Luz. Milestone M1: the ghost (ghost.h). No network yet.
//
// Keys (game in front): F9 ghost on/off, F10 puppet mode, F11 pretend line, Shift+F9 record, Shift+F10 play the newest
// recording.
#include <windows.h>

#include <atomic>
#include <string>

#include "ghost.h"
#include "hud.h"
#include "natives.h"

namespace {

enum Action : uint32_t {
    kToggleLive = 1,
    kCycleMode = 2,
    kCycleNet = 4,
    kToggleRecord = 8,
    kTogglePlayback = 16,
};
std::atomic<uint32_t> g_actions{0};  // the keyboard handler may run off the fiber: it only sets bits

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDownBefore, BOOL isUpNow) {
    if (isUpNow || wasDownBefore) return;
    const bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    uint32_t a = 0;
    if (key == VK_F9) a = shift ? kToggleRecord : kToggleLive;
    else if (key == VK_F10) a = shift ? kTogglePlayback : kCycleMode;
    else if (key == VK_F11 && !shift) a = kCycleNet;
    if (a) g_actions.fetch_or(a);
}

std::wstring homePath() {
    char b[MAX_PATH] = {};
    if (getHomePath(b, sizeof(b)) <= 0) return L".";
    wchar_t w[MAX_PATH] = {};
    MultiByteToWideChar(CP_UTF8, 0, b, -1, w, MAX_PATH);
    return w;
}

void scriptMain() {
    const std::wstring home = homePath();
    const std::wstring ini = home + L"\\settings\\LuzLink.ini";
    luzlink::Ghost ghost;
    ghost.load(home);
    const bool panel = GetPrivateProfileIntW(L"hud", L"panel", 1, ini.c_str()) != 0;
    const bool tags = GetPrivateProfileIntW(L"hud", L"tags", 1, ini.c_str()) != 0;
    logLine("LuzLink: loaded (M1 ghost; F9 ghost, F10 mode, F11 line, Shift+F9 record, Shift+F10 play)");
    for (;;) {
        const uint32_t a = g_actions.exchange(0);
        if (a & kToggleLive) ghost.toggleLive();
        if (a & kCycleMode) ghost.cycleMode();
        if (a & kCycleNet) ghost.cycleNet();
        if (a & kToggleRecord) ghost.toggleRecording();
        if (a & kTogglePlayback) ghost.togglePlayback();
        ghost.tick();
        luzlink::hud::draw(ghost.status(), panel, tags);
        WAIT(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        scriptRegister(module, scriptMain);
        keyboardHandlerRegister(onKey);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
