// LuzLink plugin (S14): Live GTA VI 1.0.2.1 GXT text-override bridge.
// Prefers LuzHook.dll's hot-reload-proof SDK exports (GetProcAddress: textOverrideInit/SetHash/SetMatch/SetActive/Clear)
// and transparently falls back to a clean local MinHook detour (unhooked on shutdown / Einfg) if an older LuzHook.dll
// is currently loaded in RAM.
#pragma once

#include <cstdint>

namespace luzlink {

class GxtTextHook {
public:
    // Idempotent initialization (returns true if either LuzHook SDK or local MinHook fallback is active).
    static bool init();
    static bool active();
    static bool usingSdkBridge();

    // Register a custom UTF-8 label for a synthetic 32-bit GXT hash (used by native _UI_PROMPT_* rows).
    static void setHash(uint32_t gxtHash, const char* utf8);
    // Register a case-insensitive live match override (e.g. "TALK" -> "CHARAKTER TAUSCHEN").
    static void setMatch(const char* origUtf8, const char* replacementUtf8);
    // Fast atomic toggle: TRUE only while actively targeting the co-op partner.
    static void setMatchActive(bool on);
    // Force-enable specific active CUIPrompt* instances (bit 0 of CUIPrompt+0xC0 via 0x00508870) while targeting the
    // partner so GTA VI's native TALK (A) & TAUNT (X) rows light up bright white instead of staying greyed out.
    static void setForceEnablePrompts(const uintptr_t* uiPtrs, size_t count);
    static void clearForceEnablePrompts();
    // Clear all overrides and turn match gate OFF (safe any time).
    static void clear();
    // Cleanly remove local MinHook fallback (if used) on unload / Einfg hot-reload.
    static void shutdown();

    // S8.6: Direct GXT hash lookup & live subtitle capture via LuzHook.dll exports (safe no-op if unavailable).
    static const char* lookupGxtHash(uint32_t gxtHash);
    static void setSubtitleCapture(bool on);
    static bool popRecentSubtitle(uint32_t* outHash, char* outUtf8, int capUtf8);

    // S11.2: Opt-in, hot-reload-safe live AnimPostFx_Play (0x00B2CB00) tracer & engine PostFX helpers.
    struct PostFxTraceSnapshot {
        bool active = false;
        uint32_t totalCalls = 0;
        uint32_t lastHash = 0;
        int32_t lastLayer = -1;
        uint32_t lastCallerRva = 0;
        uint32_t switchHash = 0;       // latched on CPlayerSwitchMgr calls or during player switch
        int32_t switchLayer = -1;
        uint32_t switchCallerRva = 0;
        uint32_t switchCalls = 0;
    };
    static bool setPostFxTrace(bool on);
    static void setPlayerSwitchActive(bool active);
    static PostFxTraceSnapshot postFxTraceSnapshot();
    static uint32_t dumpLoadedPostFxHashes();
    static bool playEnginePostFxRaw(uint32_t stackHash, int32_t layer, float strength = 1.0f);
    static bool stopEnginePostFxRaw(uint32_t stackHash, int32_t layer);

    // S14 diagnostics: dump active CInteractionManager prompts with resolved GXT labels into LuzHook.log.
    static void dumpInteractionPrompts(const char* reason);
};

}  // namespace luzlink
