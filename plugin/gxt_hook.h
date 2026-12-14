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
};

}  // namespace luzlink
