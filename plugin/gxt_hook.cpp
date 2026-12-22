// LuzLink plugin (S14): Live GTA VI 1.0.2.1 GXT text-override bridge (LuzHook SDK + local MinHook fallback).
#include "gxt_hook.h"

#include <windows.h>
#include <intrin.h>

#ifdef LUZLINK_HAS_MINHOOK
#include <MinHook.h>
#endif

#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>

#include "main.h"

namespace luzlink {

namespace {

using FnInit = BOOL (*)();
using FnSetHash = void (*)(uint32_t, const char*);
using FnSetMatch = void (*)(const char*, const char*);
using FnSetActive = void (*)(BOOL);
using FnClear = void (*)();
using FnLookupGxtHash = const char* (*)(uint32_t);
using FnCaptureSubtitles = void (*)(BOOL);
using FnPopRecentSubtitle = BOOL (*)(uint32_t*, char*, int);

FnInit g_sdkInit = nullptr;
FnSetHash g_sdkSetHash = nullptr;
FnSetMatch g_sdkSetMatch = nullptr;
FnSetActive g_sdkSetActive = nullptr;
FnClear g_sdkClear = nullptr;
FnLookupGxtHash g_sdkLookupGxtHash = nullptr;
FnCaptureSubtitles g_sdkCaptureSubtitles = nullptr;
FnPopRecentSubtitle g_sdkPopRecentSubtitle = nullptr;

std::atomic<bool> g_sdkResolved{false};
std::atomic<bool> g_sdkReady{false};

bool tryBindSdk() {
    if (g_sdkResolved.load(std::memory_order_acquire)) return g_sdkReady.load(std::memory_order_acquire);
    HMODULE lh = GetModuleHandleW(L"LuzHook.dll");
    if (lh) {
        g_sdkInit = reinterpret_cast<FnInit>(GetProcAddress(lh, "textOverrideInit"));
        g_sdkSetHash = reinterpret_cast<FnSetHash>(GetProcAddress(lh, "textOverrideSetHash"));
        g_sdkSetMatch = reinterpret_cast<FnSetMatch>(GetProcAddress(lh, "textOverrideSetMatch"));
        g_sdkSetActive = reinterpret_cast<FnSetActive>(GetProcAddress(lh, "textOverrideSetActive"));
        g_sdkClear = reinterpret_cast<FnClear>(GetProcAddress(lh, "textOverrideClear"));
        g_sdkLookupGxtHash = reinterpret_cast<FnLookupGxtHash>(GetProcAddress(lh, "textLookupGxtHash"));
        g_sdkCaptureSubtitles = reinterpret_cast<FnCaptureSubtitles>(GetProcAddress(lh, "textCaptureSubtitles"));
        g_sdkPopRecentSubtitle = reinterpret_cast<FnPopRecentSubtitle>(GetProcAddress(lh, "textPopRecentSubtitle"));
        if (g_sdkInit && g_sdkSetHash && g_sdkSetMatch && g_sdkSetActive && g_sdkClear) {
            const bool ok = g_sdkInit() != FALSE;
            g_sdkReady.store(ok, std::memory_order_release);
            g_sdkResolved.store(true, std::memory_order_release);
            if (ok) logLine("LuzLink: GXT text override bound via LuzHook.dll SDK");
            return ok;
        }
    }
    g_sdkResolved.store(true, std::memory_order_release);
    g_sdkReady.store(false, std::memory_order_release);
    return false;
}

#ifdef LUZLINK_HAS_MINHOOK

constexpr uint32_t kBuild1021 = 1794606036u;
constexpr uintptr_t kRvaGetTextString = 0x015047C0u;
constexpr uintptr_t kRvaLookupGxt = 0x0375D280u;
constexpr uintptr_t kRvaUiPromptSetFlag = 0x00508870u;
constexpr uintptr_t kRvaAnimPostFxPlay = 0x00B2CB00u;
constexpr uintptr_t kRvaAnimPostFxStop = 0x00B2C820u;
constexpr uintptr_t kRvaAnimPostFxCap = 0x0AB76128u;
constexpr uintptr_t kRvaAnimPostFxEntries = 0x0AB76130u;
constexpr uintptr_t kRvaInteractionMgr = 0x0A9B3E18u;
constexpr uint32_t kSwitchMgrRvaStart = 0x03220000u;
constexpr uint32_t kSwitchMgrRvaEnd = 0x03245000u;
constexpr size_t kMaxHashSlots = 16u;
constexpr size_t kMaxMatchSlots = 12u;
constexpr size_t kMaxTextLen = 96u;
constexpr size_t kMaxMatchLen = 40u;
constexpr size_t kMaxForcePrompts = 8u;

struct HashSlot {
    uint32_t hash = 0;
    char utf8[kMaxTextLen] = {};
};

struct MatchSlot {
    char orig[kMaxMatchLen] = {};
    char utf8[kMaxTextLen] = {};
    uint32_t loggedHash = 0;
};

using FnGetTextString = const char*(__fastcall*)(void* self, uint8_t fallbackEmpty);
using FnLookupGxt = const char*(__fastcall*)(void* ctx, uint32_t gxtHash, uint8_t flag);
using FnUiPromptSetFlag = void(__fastcall*)(void* uiPrompt, uint32_t bit, uint8_t val);
using FnAnimPostFxPlay = void(__fastcall*)(uint32_t stackHash, int32_t layer, int32_t durMs, float strength,
                                           uint8_t flag);
using FnAnimPostFxStop = void(__fastcall*)(uint32_t stackHash, int32_t layer);

FnGetTextString g_origGetTextString = nullptr;
FnLookupGxt g_origLookupGxt = nullptr;
FnUiPromptSetFlag g_origUiPromptSetFlag = nullptr;
FnAnimPostFxPlay g_origAnimPostFxPlay = nullptr;
void* g_targetGet = nullptr;
void* g_targetLook = nullptr;
void* g_targetPromptFlag = nullptr;
void* g_targetPostFxPlay = nullptr;
uintptr_t g_cachedGameBase = 0;
std::atomic<bool> g_localInstalled{false};
std::atomic<bool> g_promptHookInstalled{false};
std::atomic<bool> g_postFxHookInstalled{false};
std::atomic<bool> g_postFxTraceOn{false};
std::atomic<bool> g_playerSwitchActive{false};
std::atomic<uint32_t> g_postFxTotalCalls{0};
std::atomic<uint32_t> g_postFxLastHash{0};
std::atomic<int32_t> g_postFxLastLayer{-1};
std::atomic<uint32_t> g_postFxLastCaller{0};
std::atomic<uint32_t> g_postFxSwitchHash{0};
std::atomic<int32_t> g_postFxSwitchLayer{-1};
std::atomic<uint32_t> g_postFxSwitchCaller{0};
std::atomic<uint32_t> g_postFxSwitchCalls{0};
std::atomic<uint32_t> g_postFxLogCount{0};
std::array<std::atomic<uint64_t>, 64> g_postFxSeenKeys{};
std::atomic<uint32_t> g_postFxSeenCursor{0};
std::atomic<bool> g_forcePromptActive{false};
std::array<std::atomic<uintptr_t>, kMaxForcePrompts> g_forcePromptUis{};
std::atomic<bool> g_loggedPromptEnable{false};
std::atomic<bool> g_localActive{false};
std::atomic<bool> g_localHasHash{false};
SRWLOCK g_localLock = SRWLOCK_INIT;
HashSlot g_localHashSlots[kMaxHashSlots]{};
MatchSlot g_localMatchSlots[kMaxMatchSlots]{};

void __fastcall hkUiPromptSetFlag(void* uiPrompt, uint32_t bit, uint8_t val) {
    if (bit == 0 && val == 0 && uiPrompt && g_forcePromptActive.load(std::memory_order_relaxed)) {
        const auto p = reinterpret_cast<uintptr_t>(uiPrompt);
        for (const auto& slot : g_forcePromptUis) {
            if (slot.load(std::memory_order_relaxed) == p) {
                val = 1;
                break;
            }
        }
    }
    g_origUiPromptSetFlag(uiPrompt, bit, val);
}

bool initPromptEnableHook() {
    if (g_promptHookInstalled.load(std::memory_order_acquire)) return true;
    if (getGameVersion() != static_cast<int>(kBuild1021)) return false;
    auto* base = static_cast<uint8_t*>(getGameBase());
    if (!base) return false;

    const MH_STATUS initSt = MH_Initialize();
    if (initSt != MH_OK && initSt != MH_ERROR_ALREADY_INITIALIZED) return false;

    void* tFlag = base + kRvaUiPromptSetFlag;
    if (MH_CreateHook(tFlag, reinterpret_cast<void*>(&hkUiPromptSetFlag),
                      reinterpret_cast<void**>(&g_origUiPromptSetFlag)) != MH_OK) {
        return false;
    }
    if (MH_EnableHook(tFlag) != MH_OK) {
        MH_RemoveHook(tFlag);
        g_origUiPromptSetFlag = nullptr;
        return false;
    }
    g_targetPromptFlag = tFlag;
    g_cachedGameBase = reinterpret_cast<uintptr_t>(base);
    g_promptHookInstalled.store(true, std::memory_order_release);
    logLine("LuzLink: CUIPrompt::SetFlag hook active (0x00508870) for native partner prompt enable");
    return true;
}

void __fastcall hkAnimPostFxPlay(uint32_t stackHash, int32_t layer, int32_t durMs, float strength, uint8_t flag) {
    if (g_postFxTraceOn.load(std::memory_order_relaxed) && stackHash != 0) {
        const uintptr_t retAddr = reinterpret_cast<uintptr_t>(_ReturnAddress());
        const uintptr_t base = g_cachedGameBase;
        const uint32_t callerRva =
            (base != 0 && retAddr >= base && (retAddr - base) < 0x10000000ull)
                ? static_cast<uint32_t>(retAddr - base)
                : 0u;
        const bool isSwitchCaller =
            (callerRva >= kSwitchMgrRvaStart && callerRva < kSwitchMgrRvaEnd) ||
            g_playerSwitchActive.load(std::memory_order_relaxed);
        g_postFxTotalCalls.fetch_add(1u, std::memory_order_relaxed);
        g_postFxLastHash.store(stackHash, std::memory_order_relaxed);
        g_postFxLastLayer.store(layer, std::memory_order_relaxed);
        g_postFxLastCaller.store(callerRva, std::memory_order_relaxed);
        if (isSwitchCaller) {
            g_postFxSwitchCalls.fetch_add(1u, std::memory_order_relaxed);
            g_postFxSwitchHash.store(stackHash, std::memory_order_relaxed);
            g_postFxSwitchLayer.store(layer, std::memory_order_relaxed);
            g_postFxSwitchCaller.store(callerRva, std::memory_order_relaxed);
        }
        const uint64_t seenKey = (static_cast<uint64_t>(stackHash) << 32) | static_cast<uint64_t>(callerRva);
        bool alreadySeen = false;
        if (!isSwitchCaller) {
            for (const auto& slot : g_postFxSeenKeys) {
                if (slot.load(std::memory_order_relaxed) == seenKey) {
                    alreadySeen = true;
                    break;
                }
            }
        }
        if (isSwitchCaller || !alreadySeen) {
            const uint32_t n = g_postFxLogCount.fetch_add(1u, std::memory_order_relaxed);
            if (isSwitchCaller || n < 128u) {
                if (!isSwitchCaller) {
                    const uint32_t idx = g_postFxSeenCursor.fetch_add(1u, std::memory_order_relaxed) & 63u;
                    g_postFxSeenKeys[idx].store(seenKey, std::memory_order_relaxed);
                }
                char buf[224];
                std::snprintf(buf, sizeof(buf),
                              "LuzLink: [PostFX trace] hash=0x%08X layer=%d dur=%d strength=%.2f flag=%u "
                              "caller=game+0x%08X%s",
                              stackHash, layer, durMs, static_cast<double>(strength), static_cast<unsigned>(flag),
                              callerRva, isSwitchCaller ? " [SWITCH]" : "");
                logLine(buf);
            }
        }
    }
    g_origAnimPostFxPlay(stackHash, layer, durMs, strength, flag);
}

bool initPostFxTraceHook() {
    if (g_postFxHookInstalled.load(std::memory_order_acquire)) return true;
    if (getGameVersion() != static_cast<int>(kBuild1021)) return false;
    auto* base = static_cast<uint8_t*>(getGameBase());
    if (!base) return false;
    g_cachedGameBase = reinterpret_cast<uintptr_t>(base);

    const MH_STATUS initSt = MH_Initialize();
    if (initSt != MH_OK && initSt != MH_ERROR_ALREADY_INITIALIZED) return false;

    void* tPlay = base + kRvaAnimPostFxPlay;
    if (MH_CreateHook(tPlay, reinterpret_cast<void*>(&hkAnimPostFxPlay),
                      reinterpret_cast<void**>(&g_origAnimPostFxPlay)) != MH_OK) {
        return false;
    }
    if (MH_EnableHook(tPlay) != MH_OK) {
        MH_RemoveHook(tPlay);
        g_origAnimPostFxPlay = nullptr;
        return false;
    }
    g_targetPostFxPlay = tPlay;
    g_postFxHookInstalled.store(true, std::memory_order_release);
    logLine("LuzLink: AnimPostFx_Play hook active (0x00B2CB00) for live [hud] skycam_postfx_hash tracing");
    return true;
}

uint32_t joaatAscii(const char* s) {
    uint32_t h = 0;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p; ++p) {
        unsigned char c = *p;
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
        h += c;
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

uint32_t dumpPostFxTableSeh(const uint8_t* base, uint32_t* outFirstHashes, size_t maxFirst, size_t* outFoundFirst,
                            uint32_t* outMatchedHashes, const char** outMatchedNames, size_t* outFoundMatched) {
    static constexpr const char* kKnownNames[] = {
        "CamPushInNeutral",     "CamPushInJason",        "CamPushInLucia",        "SwitchOpenNeutralIn",
        "SwitchOpenNeutralOut", "SwitchShortNeutralIn",  "SwitchShortNeutralOut", "SwitchShortNeutralMid",
        "SwitchSceneNeutral",   "SwitchHUDIn",           "SwitchHUDOut",          "SwitchHUDJasonIn",
        "SwitchHUDLuciaIn",     "SwitchOpenJasonIn",     "SwitchOpenLuciaIn",     "SwitchShortJasonIn",
        "SwitchShortLuciaIn",   "PlayerSwitch",          "PlayerSwitchIn",        "PlayerSwitchOut",
        "SwitchFlash",          "SwitchShortFlash",      "PauseMenuIn",           "PauseMenuOut",
        "WheelIn",              "WheelOut",              "MP_Celeb_Preload_Fade",
    };
    uint32_t knownHashes[sizeof(kKnownNames) / sizeof(kKnownNames[0])]{};
    for (size_t i = 0; i < sizeof(kKnownNames) / sizeof(kKnownNames[0]); ++i) knownHashes[i] = joaatAscii(kKnownNames[i]);

    uint32_t cap = 0;
    uintptr_t tablePtr = 0;
    uint32_t nonZero = 0;
    size_t firstN = 0;
    size_t matchN = 0;
    __try {
        cap = *reinterpret_cast<const uint32_t*>(base + kRvaAnimPostFxCap);
        tablePtr = *reinterpret_cast<const uintptr_t*>(base + kRvaAnimPostFxEntries);
        if (cap == 0 || cap > 65536u || tablePtr < 0x10000ull || tablePtr >= 0x00007FFFFFFFFFFFull) return 0;
        const auto* slots = reinterpret_cast<const uint32_t*>(tablePtr);
        for (uint32_t i = 0; i < cap; ++i) {
            const uint32_t h = slots[i * 2u];
            if (h == 0) continue;
            nonZero++;
            if (firstN < maxFirst) outFirstHashes[firstN++] = h;
            for (size_t k = 0; k < sizeof(kKnownNames) / sizeof(kKnownNames[0]); ++k) {
                if (h == knownHashes[k] && matchN < 16u) {
                    outMatchedHashes[matchN] = h;
                    outMatchedNames[matchN] = kKnownNames[k];
                    matchN++;
                }
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    *outFoundFirst = firstN;
    *outFoundMatched = matchN;
    return nonZero;
}

bool playPostFxRawSeh(const uint8_t* base, uint32_t stackHash, int32_t layer, float strength) {
    FnAnimPostFxPlay fn = g_origAnimPostFxPlay
                              ? g_origAnimPostFxPlay
                              : reinterpret_cast<FnAnimPostFxPlay>(const_cast<uint8_t*>(base + kRvaAnimPostFxPlay));
    if (!fn) return false;
    __try {
        fn(stackHash, layer, 0, strength, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool stopPostFxRawSeh(const uint8_t* base, uint32_t stackHash, int32_t layer) {
    auto fn = reinterpret_cast<FnAnimPostFxStop>(const_cast<uint8_t*>(base + kRvaAnimPostFxStop));
    if (!fn) return false;
    __try {
        fn(stackHash, layer);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

struct PromptDumpRow {
    uint32_t promptHash = 0;
    uint32_t state = 0;
    uintptr_t uiPtr = 0;
    uint32_t gxtHash = 0;
    uint64_t uiFlags = 0;
};

size_t snapshotInteractionPromptsSeh(const uint8_t* base, PromptDumpRow* out, size_t maxOut, uint32_t* outTotal) {
    *outTotal = 0;
    size_t n = 0;
    __try {
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(base + kRvaInteractionMgr);
        if (mgr < 0x10000ull || mgr >= 0x00007FFFFFFFFFFFull) return 0;
        const uint32_t count = *reinterpret_cast<const uint32_t*>(mgr + 0xACu);
        const uintptr_t arr = *reinterpret_cast<const uintptr_t*>(mgr + 0xB0u);
        *outTotal = count;
        if (count == 0 || count > 256u || arr < 0x10000ull || arr >= 0x00007FFFFFFFFFFFull) return 0;
        const auto* ptrs = reinterpret_cast<const uintptr_t*>(arr);
        for (uint32_t i = 0; i < count && n < maxOut; ++i) {
            const uintptr_t p = ptrs[i];
            if (p < 0x10000ull || p >= 0x00007FFFFFFFFFFFull) continue;
            PromptDumpRow row{};
            row.promptHash = *reinterpret_cast<const uint32_t*>(p + 0x24u);
            row.state = *reinterpret_cast<const uint32_t*>(p + 0x70u);
            uintptr_t ui = *reinterpret_cast<const uintptr_t*>(p + 0x1F0u);
            if (ui < 0x10000ull || ui >= 0x00007FFFFFFFFFFFull) {
                const uintptr_t aux = *reinterpret_cast<const uintptr_t*>(p + 0x610u);
                if (aux >= 0x10000ull && aux < 0x00007FFFFFFFFFFFull) ui = *reinterpret_cast<const uintptr_t*>(aux);
            }
            row.uiPtr = ui;
            if (ui >= 0x10000ull && ui < 0x00007FFFFFFFFFFFull) {
                row.gxtHash = *reinterpret_cast<const uint32_t*>(ui + 0xB60u);
                row.uiFlags = *reinterpret_cast<const uint64_t*>(ui + 0xC0u);
            }
            out[n++] = row;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return n;
    }
    return n;
}

void forceEnablePromptNowSeh(uintptr_t uiAddr) {
    if (uiAddr < 0x10000ull || uiAddr >= 0x00007FFFFFFFFFFFull || (uiAddr & 0x7u) != 0) return;
    if (!g_origUiPromptSetFlag) return;
    uint64_t before = 0, after = 0;
    bool flipped = false;
    __try {
        before = *reinterpret_cast<const uint64_t*>(uiAddr + 0xC0u);
        if ((before & 1ull) == 0ull) {
            g_origUiPromptSetFlag(reinterpret_cast<void*>(uiAddr), 0u, 1u);
            after = *reinterpret_cast<const uint64_t*>(uiAddr + 0xC0u);
            flipped = true;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (flipped && !g_loggedPromptEnable.exchange(true, std::memory_order_acq_rel)) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "LuzLink: enabled native partner CUIPrompt 0x%llX (flags 0x%llX -> 0x%llX)",
                      static_cast<unsigned long long>(uiAddr), static_cast<unsigned long long>(before),
                      static_cast<unsigned long long>(after));
        logLine(buf);
    }
}

bool asciiEqIgnoreCase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        unsigned char ca = static_cast<unsigned char>(*a++);
        unsigned char cb = static_cast<unsigned char>(*b++);
        if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb - 'A' + 'a');
        if (ca != cb) return false;
    }
    return *a == '\0' && *b == '\0';
}

uint32_t readTextObjHashSeh(void* self) {
    if (!self) return 0;
    const auto p = reinterpret_cast<uintptr_t>(self);
    if (p < 0x10000ull || p >= 0x00007FFFFFFFFFFFull) return 0;
    __try {
        return *reinterpret_cast<const uint32_t*>(p + 0x28u);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

const char* findHashLocked(uint32_t h) {
    if (h == 0) return nullptr;
    for (const auto& s : g_localHashSlots) {
        if (s.hash == h && s.utf8[0] != '\0') return s.utf8;
    }
    return nullptr;
}

const char* findMatchLocked(const char* orig, uint32_t h, bool* shouldLog, char* logOrig, char* logRepl) {
    if (!orig || !orig[0]) return nullptr;
    for (auto& s : g_localMatchSlots) {
        if (s.orig[0] != '\0' && s.utf8[0] != '\0' && asciiEqIgnoreCase(orig, s.orig)) {
            if (h != 0 && s.loggedHash == 0 && shouldLog) {
                s.loggedHash = h;
                *shouldLog = true;
                strncpy_s(logOrig, kMaxMatchLen, orig, _TRUNCATE);
                strncpy_s(logRepl, kMaxTextLen, s.utf8, _TRUNCATE);
            }
            return s.utf8;
        }
    }
    return nullptr;
}

const char* __fastcall hkLocalGetTextString(void* self, uint8_t fallbackEmpty) {
    const bool act = g_localActive.load(std::memory_order_acquire);
    const bool hasH = g_localHasHash.load(std::memory_order_acquire);
    if (!act && !hasH) return g_origGetTextString(self, fallbackEmpty);

    const uint32_t h = readTextObjHashSeh(self);
    if (hasH && h != 0) {
        AcquireSRWLockShared(&g_localLock);
        const char* rep = findHashLocked(h);
        ReleaseSRWLockShared(&g_localLock);
        if (rep) return rep;
    }
    const char* orig = g_origGetTextString(self, fallbackEmpty);
    if (!act || !orig || !orig[0]) return orig;

    bool doLog = false;
    char logOrig[kMaxMatchLen] = {};
    char logRepl[kMaxTextLen] = {};
    AcquireSRWLockShared(&g_localLock);
    const char* rep = findMatchLocked(orig, h, &doLog, logOrig, logRepl);
    ReleaseSRWLockShared(&g_localLock);
    if (doLog) {
        char buf[192];
        snprintf(buf, sizeof(buf), "LuzLink: GXT fallback matched 0x%08X (\"%s\" -> \"%s\")", h, logOrig, logRepl);
        logLine(buf);
    }
    return rep ? rep : orig;
}

const char* __fastcall hkLocalLookupGxt(void* ctx, uint32_t gxtHash, uint8_t flag) {
    const bool act = g_localActive.load(std::memory_order_acquire);
    const bool hasH = g_localHasHash.load(std::memory_order_acquire);
    if (!act && !hasH) return g_origLookupGxt(ctx, gxtHash, flag);

    if (hasH && gxtHash != 0) {
        AcquireSRWLockShared(&g_localLock);
        const char* rep = findHashLocked(gxtHash);
        ReleaseSRWLockShared(&g_localLock);
        if (rep) return rep;
    }
    const char* orig = g_origLookupGxt(ctx, gxtHash, flag);
    if (!act || !orig || !orig[0]) return orig;

    bool doLog = false;
    char logOrig[kMaxMatchLen] = {};
    char logRepl[kMaxTextLen] = {};
    AcquireSRWLockShared(&g_localLock);
    const char* rep = findMatchLocked(orig, gxtHash, &doLog, logOrig, logRepl);
    ReleaseSRWLockShared(&g_localLock);
    if (doLog) {
        char buf[192];
        snprintf(buf, sizeof(buf), "LuzLink: GXT fallback matched 0x%08X (\"%s\" -> \"%s\")", gxtHash, logOrig, logRepl);
        logLine(buf);
    }
    return rep ? rep : orig;
}

bool initLocalFallback() {
    if (g_localInstalled.load(std::memory_order_acquire)) return true;
    if (getGameVersion() != kBuild1021) return false;
    auto* base = static_cast<uint8_t*>(getGameBase());
    if (!base) return false;

    const MH_STATUS initSt = MH_Initialize();
    if (initSt != MH_OK && initSt != MH_ERROR_ALREADY_INITIALIZED) return false;

    void* tGet = base + kRvaGetTextString;
    void* tLook = base + kRvaLookupGxt;
    if (MH_CreateHook(tGet, reinterpret_cast<void*>(&hkLocalGetTextString),
                      reinterpret_cast<void**>(&g_origGetTextString)) != MH_OK) {
        return false;
    }
    if (MH_CreateHook(tLook, reinterpret_cast<void*>(&hkLocalLookupGxt),
                      reinterpret_cast<void**>(&g_origLookupGxt)) != MH_OK) {
        MH_RemoveHook(tGet);
        return false;
    }
    if (MH_EnableHook(tGet) != MH_OK || MH_EnableHook(tLook) != MH_OK) {
        MH_DisableHook(tGet);
        MH_DisableHook(tLook);
        MH_RemoveHook(tGet);
        MH_RemoveHook(tLook);
        return false;
    }
    g_targetGet = tGet;
    g_targetLook = tLook;
    g_localInstalled.store(true, std::memory_order_release);
    logLine("LuzLink: GXT text override active via local MinHook fallback (0x015047C0 + 0x0375D280)");
    return true;
}

#endif

}  // namespace

bool GxtTextHook::init() {
#ifdef LUZLINK_HAS_MINHOOK
    (void)initPromptEnableHook();
#endif
    if (tryBindSdk()) return true;
#ifdef LUZLINK_HAS_MINHOOK
    return initLocalFallback();
#else
    return false;
#endif
}

bool GxtTextHook::active() {
    if (g_sdkReady.load(std::memory_order_acquire)) return true;
#ifdef LUZLINK_HAS_MINHOOK
    return g_localInstalled.load(std::memory_order_acquire);
#else
    return false;
#endif
}

bool GxtTextHook::usingSdkBridge() {
    return g_sdkReady.load(std::memory_order_acquire);
}

void GxtTextHook::setHash(uint32_t gxtHash, const char* utf8) {
    if (gxtHash == 0) return;
    if (g_sdkReady.load(std::memory_order_acquire) && g_sdkSetHash) {
        g_sdkSetHash(gxtHash, utf8);
        return;
    }
#ifdef LUZLINK_HAS_MINHOOK
    if (!g_localInstalled.load(std::memory_order_acquire)) return;
    AcquireSRWLockExclusive(&g_localLock);
    const bool remove = (!utf8 || !utf8[0]);
    int freeIdx = -1, hitIdx = -1;
    for (int i = 0; i < static_cast<int>(kMaxHashSlots); ++i) {
        if (g_localHashSlots[i].hash == gxtHash) {
            hitIdx = i;
            break;
        }
        if (g_localHashSlots[i].hash == 0 && freeIdx < 0) freeIdx = i;
    }
    if (remove) {
        if (hitIdx >= 0) {
            g_localHashSlots[hitIdx].hash = 0;
            g_localHashSlots[hitIdx].utf8[0] = '\0';
        }
    } else {
        const int idx = hitIdx >= 0 ? hitIdx : freeIdx;
        if (idx >= 0) {
            g_localHashSlots[idx].hash = gxtHash;
            strncpy_s(g_localHashSlots[idx].utf8, kMaxTextLen, utf8, _TRUNCATE);
        }
    }
    bool any = false;
    for (const auto& s : g_localHashSlots) {
        if (s.hash != 0 && s.utf8[0] != '\0') {
            any = true;
            break;
        }
    }
    g_localHasHash.store(any, std::memory_order_release);
    ReleaseSRWLockExclusive(&g_localLock);
#else
    (void)utf8;
#endif
}

void GxtTextHook::setMatch(const char* origUtf8, const char* replacementUtf8) {
    if (!origUtf8 || !origUtf8[0]) return;
    if (g_sdkReady.load(std::memory_order_acquire) && g_sdkSetMatch) {
        g_sdkSetMatch(origUtf8, replacementUtf8);
        return;
    }
#ifdef LUZLINK_HAS_MINHOOK
    if (!g_localInstalled.load(std::memory_order_acquire)) return;
    AcquireSRWLockExclusive(&g_localLock);
    const bool remove = (!replacementUtf8 || !replacementUtf8[0]);
    int freeIdx = -1, hitIdx = -1;
    for (int i = 0; i < static_cast<int>(kMaxMatchSlots); ++i) {
        if (g_localMatchSlots[i].orig[0] != '\0' && asciiEqIgnoreCase(g_localMatchSlots[i].orig, origUtf8)) {
            hitIdx = i;
            break;
        }
        if (g_localMatchSlots[i].orig[0] == '\0' && freeIdx < 0) freeIdx = i;
    }
    if (remove) {
        if (hitIdx >= 0) {
            g_localMatchSlots[hitIdx].orig[0] = '\0';
            g_localMatchSlots[hitIdx].utf8[0] = '\0';
            g_localMatchSlots[hitIdx].loggedHash = 0;
        }
    } else {
        const int idx = hitIdx >= 0 ? hitIdx : freeIdx;
        if (idx >= 0) {
            strncpy_s(g_localMatchSlots[idx].orig, kMaxMatchLen, origUtf8, _TRUNCATE);
            strncpy_s(g_localMatchSlots[idx].utf8, kMaxTextLen, replacementUtf8, _TRUNCATE);
        }
    }
    ReleaseSRWLockExclusive(&g_localLock);
#else
    (void)replacementUtf8;
#endif
}

void GxtTextHook::setMatchActive(bool on) {
    if (g_sdkReady.load(std::memory_order_acquire) && g_sdkSetActive) {
        g_sdkSetActive(on ? TRUE : FALSE);
        return;
    }
#ifdef LUZLINK_HAS_MINHOOK
    g_localActive.store(on, std::memory_order_release);
#else
    (void)on;
#endif
}

void GxtTextHook::setForceEnablePrompts(const uintptr_t* uiPtrs, size_t count) {
#ifdef LUZLINK_HAS_MINHOOK
    if (!g_promptHookInstalled.load(std::memory_order_acquire)) return;
    const size_t n = (uiPtrs && count > 0) ? (count < kMaxForcePrompts ? count : kMaxForcePrompts) : 0u;
    for (size_t i = 0; i < kMaxForcePrompts; ++i) {
        g_forcePromptUis[i].store(i < n ? uiPtrs[i] : 0u, std::memory_order_relaxed);
    }
    g_forcePromptActive.store(n > 0, std::memory_order_release);
    for (size_t i = 0; i < n; ++i) {
        forceEnablePromptNowSeh(uiPtrs[i]);
    }
#else
    (void)uiPtrs;
    (void)count;
#endif
}

void GxtTextHook::clearForceEnablePrompts() {
#ifdef LUZLINK_HAS_MINHOOK
    g_forcePromptActive.store(false, std::memory_order_release);
    for (auto& slot : g_forcePromptUis) {
        slot.store(0u, std::memory_order_relaxed);
    }
#endif
}

void GxtTextHook::clear() {
    clearForceEnablePrompts();
    if (g_sdkReady.load(std::memory_order_acquire) && g_sdkClear) {
        g_sdkClear();
        return;
    }
#ifdef LUZLINK_HAS_MINHOOK
    g_localActive.store(false, std::memory_order_release);
    g_localHasHash.store(false, std::memory_order_release);
    AcquireSRWLockExclusive(&g_localLock);
    for (auto& s : g_localHashSlots) {
        s.hash = 0;
        s.utf8[0] = '\0';
    }
    for (auto& s : g_localMatchSlots) {
        s.orig[0] = '\0';
        s.utf8[0] = '\0';
        s.loggedHash = 0;
    }
    ReleaseSRWLockExclusive(&g_localLock);
#endif
}

void GxtTextHook::shutdown() {
    setSubtitleCapture(false);
#ifdef LUZLINK_HAS_MINHOOK
    g_postFxTraceOn.store(false, std::memory_order_release);
    g_playerSwitchActive.store(false, std::memory_order_release);
#endif
    clear();
#ifdef LUZLINK_HAS_MINHOOK
    bool removedAny = false;
    if (g_postFxHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        if (g_targetPostFxPlay) {
            MH_DisableHook(g_targetPostFxPlay);
            MH_RemoveHook(g_targetPostFxPlay);
            g_targetPostFxPlay = nullptr;
            g_origAnimPostFxPlay = nullptr;
            removedAny = true;
        }
    }
    if (g_promptHookInstalled.exchange(false, std::memory_order_acq_rel)) {
        if (g_targetPromptFlag) {
            MH_DisableHook(g_targetPromptFlag);
            MH_RemoveHook(g_targetPromptFlag);
            g_targetPromptFlag = nullptr;
            removedAny = true;
        }
    }
    if (g_localInstalled.exchange(false, std::memory_order_acq_rel)) {
        if (g_targetGet) {
            MH_DisableHook(g_targetGet);
            MH_RemoveHook(g_targetGet);
            g_targetGet = nullptr;
            removedAny = true;
        }
        if (g_targetLook) {
            MH_DisableHook(g_targetLook);
            MH_RemoveHook(g_targetLook);
            g_targetLook = nullptr;
            removedAny = true;
        }
    }
    if (removedAny) {
        // Small grace spin so any concurrent render/game thread exits our trampoline cleanly before FreeLibrary.
        Sleep(15);
    }
#endif
}

const char* GxtTextHook::lookupGxtHash(uint32_t gxtHash) {
    if (gxtHash == 0) return nullptr;
    (void)tryBindSdk();
    if (g_sdkLookupGxtHash) return g_sdkLookupGxtHash(gxtHash);
    return nullptr;
}

void GxtTextHook::setSubtitleCapture(bool on) {
    if (on) (void)tryBindSdk();
    if (g_sdkCaptureSubtitles) g_sdkCaptureSubtitles(on ? TRUE : FALSE);
}

bool GxtTextHook::popRecentSubtitle(uint32_t* outHash, char* outUtf8, int capUtf8) {
    if (!outUtf8 || capUtf8 <= 1) return false;
    outUtf8[0] = '\0';
    if (outHash) *outHash = 0;
    if (!g_sdkPopRecentSubtitle) return false;
    return g_sdkPopRecentSubtitle(outHash, outUtf8, capUtf8) != FALSE && outUtf8[0] != '\0';
}

bool GxtTextHook::setPostFxTrace(bool on) {
#ifdef LUZLINK_HAS_MINHOOK
    if (!on) {
        g_postFxTraceOn.store(false, std::memory_order_release);
        logLine("LuzLink: [PostFX trace] stopped");
        return true;
    }
    if (!initPostFxTraceHook()) return false;
    g_postFxLogCount.store(0u, std::memory_order_relaxed);
    for (auto& slot : g_postFxSeenKeys) slot.store(0u, std::memory_order_relaxed);
    g_postFxSeenCursor.store(0u, std::memory_order_relaxed);
    g_postFxTraceOn.store(true, std::memory_order_release);
    logLine("LuzLink: [PostFX trace] LIVE capture armed — trigger a character switch or SkyCam to capture hashes");
    (void)dumpLoadedPostFxHashes();
    return true;
#else
    (void)on;
    return false;
#endif
}

void GxtTextHook::setPlayerSwitchActive(bool active) {
#ifdef LUZLINK_HAS_MINHOOK
    g_playerSwitchActive.store(active, std::memory_order_relaxed);
#else
    (void)active;
#endif
}

GxtTextHook::PostFxTraceSnapshot GxtTextHook::postFxTraceSnapshot() {
    PostFxTraceSnapshot s{};
#ifdef LUZLINK_HAS_MINHOOK
    s.active = g_postFxTraceOn.load(std::memory_order_acquire);
    s.totalCalls = g_postFxTotalCalls.load(std::memory_order_relaxed);
    s.lastHash = g_postFxLastHash.load(std::memory_order_relaxed);
    s.lastLayer = g_postFxLastLayer.load(std::memory_order_relaxed);
    s.lastCallerRva = g_postFxLastCaller.load(std::memory_order_relaxed);
    s.switchHash = g_postFxSwitchHash.load(std::memory_order_relaxed);
    s.switchLayer = g_postFxSwitchLayer.load(std::memory_order_relaxed);
    s.switchCallerRva = g_postFxSwitchCaller.load(std::memory_order_relaxed);
    s.switchCalls = g_postFxSwitchCalls.load(std::memory_order_relaxed);
#endif
    return s;
}

uint32_t GxtTextHook::dumpLoadedPostFxHashes() {
#ifdef LUZLINK_HAS_MINHOOK
    if (getGameVersion() != static_cast<int>(kBuild1021)) return 0;
    const auto* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return 0;
    uint32_t firstHashes[12]{};
    size_t firstN = 0;
    uint32_t matchHashes[16]{};
    const char* matchNames[16]{};
    size_t matchN = 0;
    const uint32_t total = dumpPostFxTableSeh(base, firstHashes, 12u, &firstN, matchHashes, matchNames, &matchN);
    char buf[384];
    std::snprintf(buf, sizeof(buf), "LuzLink: [PostFX table] loaded=%u knownMatches=%zu", total, matchN);
    logLine(buf);
    for (size_t i = 0; i < matchN; ++i) {
        std::snprintf(buf, sizeof(buf), "LuzLink: [PostFX table] KNOWN %s = 0x%08X", matchNames[i], matchHashes[i]);
        logLine(buf);
    }
    return total;
#else
    return 0;
#endif
}

bool GxtTextHook::playEnginePostFxRaw(uint32_t stackHash, int32_t layer, float strength) {
#ifdef LUZLINK_HAS_MINHOOK
    if (stackHash == 0 || getGameVersion() != static_cast<int>(kBuild1021)) return false;
    const auto* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return false;
    return playPostFxRawSeh(base, stackHash, layer, strength);
#else
    (void)stackHash;
    (void)layer;
    (void)strength;
    return false;
#endif
}

bool GxtTextHook::stopEnginePostFxRaw(uint32_t stackHash, int32_t layer) {
#ifdef LUZLINK_HAS_MINHOOK
    if (stackHash == 0 || getGameVersion() != static_cast<int>(kBuild1021)) return false;
    const auto* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return false;
    return stopPostFxRawSeh(base, stackHash, layer);
#else
    (void)stackHash;
    (void)layer;
    return false;
#endif
}

void GxtTextHook::dumpInteractionPrompts(const char* reason) {
#ifdef LUZLINK_HAS_MINHOOK
    if (getGameVersion() != static_cast<int>(kBuild1021)) return;
    const auto* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return;
    PromptDumpRow rows[16]{};
    uint32_t total = 0;
    const size_t n = snapshotInteractionPromptsSeh(base, rows, 16u, &total);
    char buf[320];
    std::snprintf(buf, sizeof(buf), "LuzLink: [S14 prompts:%s] total=%u shown=%zu", reason ? reason : "dump", total, n);
    logLine(buf);
    for (size_t i = 0; i < n; ++i) {
        const char* txt = rows[i].gxtHash ? lookupGxtHash(rows[i].gxtHash) : nullptr;
        std::snprintf(buf, sizeof(buf),
                      "LuzLink: [S14 prompt #%zu] hash=0x%08X state=%u ui=0x%llX gxt=0x%08X (\"%s\") flags=0x%llX",
                      i, rows[i].promptHash, rows[i].state, static_cast<unsigned long long>(rows[i].uiPtr),
                      rows[i].gxtHash, txt ? txt : "", static_cast<unsigned long long>(rows[i].uiFlags));
        logLine(buf);
    }
    static constexpr uint32_t kProbeGxts[] = {0x5BFB936Au, 0xE1F742F4u, 0x8B292C54u, 0x33997791u};
    for (uint32_t h : kProbeGxts) {
        const char* t = lookupGxtHash(h);
        if (t && t[0]) {
            std::snprintf(buf, sizeof(buf), "LuzLink: [S14 GXT probe] 0x%08X = \"%s\"", h, t);
            logLine(buf);
        }
    }
#else
    (void)reason;
#endif
}

}  // namespace luzlink
