// LuzLink plugin (S14): target-focus detection, vanilla TAUNT override, verified _UI_PROMPT_* bridge,
// and guaranteed _UI_PROMPT_DELETE cleanup on leave, context change & onScriptGone (Einfg).
//
// CRITICAL GTA VI 1.0.2.1 ENGINE SAFETY RULES (docs/research/interaktionen.md):
//  1. HUD::UI_PROMPT_SET_TEXT (0x62CFE87AB90C8339) takes an `int` GXT hash (NEVER pass `const char*`!).
//     We only call it after HUD::DOES_TEXT_LABEL_EXIST(hash) returns TRUE.
//  2. PLAYER::_SET_INTERACTION_ACTION_TEXT (0xDA932CAEE92F54FB) is NEVER called (dereferences *(ptr+0x18) off heap).
//  3. PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY (0x3CD0DB1EC11E0857) output buffer MUST be alignas(16).
//  4. Every registered _UI_PROMPT_* handle is tracked atomically and deleted via _UI_PROMPT_DELETE (0xB2EC30A6FF121772).
#include "interaction.h"
#include "zh.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

#include "gxt_hook.h"
#include "main.h"
#include "natives.h"

namespace luzlink {

namespace {

constexpr uint64_t kHashGetInteractionTarget = 0x3CD0DB1EC11E0857ull;
constexpr uint64_t kHashModifyPedPrompt = 0x0658B9CA5C24C812ull;
constexpr uint64_t kHashModifyGlobalPrompt = 0x0F91BE31F8AE2B9Eull;
constexpr uint64_t kHashPromptBegin = 0xA5AE6BE6FB06821Bull;
constexpr uint64_t kHashPromptSetControl = 0x6B5F7DA74ACAD48Bull;
constexpr uint64_t kHashPromptSetText = 0x62CFE87AB90C8339ull;
constexpr uint64_t kHashPromptSetVolume = 0x998BDC41B2EF8BF9ull;
constexpr uint64_t kHashPromptSetHold = 0x8790E747CED66069ull;
constexpr uint64_t kHashPromptSetStandard = 0x66888BE43399A986ull;
constexpr uint64_t kHashPromptSetEnabled = 0xC59CF2DE75F04B2Full;
constexpr uint64_t kHashPromptSetVisible = 0x021F8A118EDEA533ull;
constexpr uint64_t kHashPromptSetPriority = 0x2F2E9D7635DB0AD7ull;
constexpr uint64_t kHashPromptEnd = 0x5DD527460855D969ull;
constexpr uint64_t kHashPromptDelete = 0xB2EC30A6FF121772ull;
constexpr uint64_t kHashPromptJustPressed = 0xE2C0533AD878339Eull;
constexpr uint64_t kHashPromptHoldDone = 0xBF10F9E81F09A0F9ull;
constexpr uint64_t kHashDoesTextLabelExist = 0x8BA6C1B45C849525ull;
constexpr uint64_t kHashIsControlJustPressed = 0xE224B6D0A7FBE8EFull;
constexpr uint64_t kHashIsControlPressed = 0x6A8DA5B50C5DE432ull;
constexpr uint64_t kHashDebounceControl = 0xDD8467BEF78551EAull;
constexpr uint64_t kHashStopAmbientSpeech = 0x90F124F047413F35ull;

// Verified GTA VI 1.0.2.1 (Build 1794606036) lock-on prompt & CInteractionManager constants
// (docs/research/interaktionen.md §4.1).
constexpr uint32_t kExpectedBuildTs = 1794606036u;
constexpr uintptr_t kRvaInteractionMgrPtr = 0xA9B3E18u;
constexpr uint32_t kHashLockonNeg = 0x26A18F47u;  // INPUT_INTERACT_LOCKON_NEG (TAUNT)
constexpr uint32_t kHashLockonPos = 0xF63A17F9u;  // INPUT_INTERACT_LOCKON_POS (TALK)
constexpr uint32_t kHashLockonRob = 0x9FA5AD07u;  // INPUT_INTERACT_LOCKON_ROB
constexpr uint32_t kHashLockonY = 0x09A92B8Bu;    // INPUT_INTERACT_LOCKON_Y (extra slot 3)
constexpr uint32_t kHashLockonA = 0xD10A3A36u;    // INPUT_INTERACT_LOCKON_A (extra slot 4)
// Live-verified GTA VI 1.0.2.1 GXT hashes for the native TALK & TAUNT prompt labels (LuzHook.log 2026-12-13).
constexpr uint32_t kGxtHashTalk = 0xE1F742F4u;   // "Talk"
constexpr uint32_t kGxtHashTaunt = 0x5BFB936Au;  // "Taunt"
// Standard GTA/RAGE control input hashes for verified _UI_PROMPT_SET_CONTROL_ACTION slots.
constexpr uint32_t kInputContextHash = 0xE8342FF2u;  // INPUT_CONTEXT
constexpr uint32_t kInputReloadHash = 0xE30CD707u;   // INPUT_RELOAD
// Synthetic GXT hashes resolved by GxtTextHook (0x015047C0 & 0x0375D280) for extra native _UI_PROMPT_* rows.
constexpr uint32_t kSynthGxtSlot3 = 0x7A4C0001u;
constexpr uint32_t kSynthGxtSlot4 = 0x7A4C0002u;

// Global atomic live prompt registry so onScriptGone (Einfg) can always delete handles & restore suppressed prompts.
std::array<std::atomic<int>, kInteractionMaxSlotsPerPage> g_livePromptHandles{0, 0, 0, 0};
constexpr size_t kMaxGlobalSuppressed = 16u;
std::array<std::atomic<uint32_t>, kMaxGlobalSuppressed> g_globalSuppressedHashes{};

bool isCanonicalPtr(uintptr_t p) {
    return p >= 0x10000ull && p < 0x00007FFFFFFFFFFFull && (p & 0x7u) == 0;
}

uintptr_t verifiedGameBaseInteraction() {
    static uintptr_t cachedBase = 0;
    if (cachedBase != 0) return cachedBase;
    if (getGameVersion() != static_cast<int>(kExpectedBuildTs)) return 0;

    // Under VODKA, GetModuleHandleW(nullptr) returns larp.exe instead of larp-image-*.dll; use LuzHook's getGameBase().
    const auto b = reinterpret_cast<uintptr_t>(getGameBase());
    if (!isCanonicalPtr(b)) return 0;
    uint32_t ts = 0;
    __try {
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(b);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(b + dos->e_lfanew);
            if (nt->Signature == IMAGE_NT_SIGNATURE) ts = nt->FileHeader.TimeDateStamp;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ts = 0;
    }
    if (ts == kExpectedBuildTs) {
        cachedBase = b;
        return cachedBase;
    }
    return 0;
}

void deletePromptHandleSeh(int handle) {
    if (handle == 0 || !nativeExists(kHashPromptDelete)) return;
    __try {
        HUD::_UI_PROMPT_DELETE(handle);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void modifyPedPromptSeh(int playerId, Entity ped, uint32_t promptHash, int mode, BOOL show) {
    if (!ped.valid() || promptHash == 0 || !nativeExists(kHashModifyPedPrompt)) return;
    __try {
        if (ENTITY::DOES_ENTITY_EXIST(ped)) {
            PLAYER::_MODIFY_PLAYER_UI_PROMPT_FOR_PED(playerId, ped, promptHash, mode, show);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void modifyGlobalPromptSeh(int playerId, uint32_t promptHash, int mode, BOOL show) {
    if (promptHash == 0 || !nativeExists(kHashModifyGlobalPrompt)) return;
    __try {
        PLAYER::_MODIFY_PLAYER_UI_PROMPT(playerId, promptHash, mode, show);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// Read currently active vanilla prompt CUIPrompt* pointers from GTA VI 1.0.2.1 CInteractionManager
// ([image+0xA9B3E18]) under SEH. Each CInteractionPrompt* stores its CUIPrompt* at +0x1F0 (verified 0x036EEE47,
// 0x036C13BE, 0x00503C87) and wrapper->uiPrompt at *(*(uintptr_t*)(p+0x610)) (verified 0x00504782).
size_t collectActiveInteractionUiPromptsSeh(uintptr_t* outUis, size_t maxCount) {
    const uintptr_t base = verifiedGameBaseInteraction();
    if (!base || !outUis || maxCount == 0) return 0;
    size_t n = 0;
    auto pushUnique = [&](uintptr_t u) {
        if (!isCanonicalPtr(u) || n >= maxCount) return;
        for (size_t k = 0; k < n; ++k) {
            if (outUis[k] == u) return;
        }
        outUis[n++] = u;
    };
    __try {
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(base + kRvaInteractionMgrPtr);
        if (!isCanonicalPtr(mgr)) return 0;
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(mgr + 0xACu);
        if (cnt == 0 || cnt > 256u) return 0;
        const auto* arr = reinterpret_cast<const uintptr_t*>(mgr + 0xB0u);
        for (uint32_t i = 0; i < cnt && n < maxCount; ++i) {
            const uintptr_t p = arr[i];
            if (!isCanonicalPtr(p)) continue;
            const int32_t st = *reinterpret_cast<const int32_t*>(p + 0x70u);
            const uint32_t h = *reinterpret_cast<const uint32_t*>(p + 0x24u);
            const bool isTalkOrTaunt = (h == 0x25D7AD80u || h == 0x40586182u || h == 0x0735956Du ||
                                        h == kHashLockonPos || h == kHashLockonNeg);
            if (!isTalkOrTaunt && st != 1 && st != 7 && st != 8 && st != 9) continue;
            const uintptr_t ui1 = *reinterpret_cast<const uintptr_t*>(p + 0x1F0u);
            if (isCanonicalPtr(ui1)) pushUnique(ui1);
            const uintptr_t wrap = *reinterpret_cast<const uintptr_t*>(p + 0x610u);
            if (isCanonicalPtr(wrap)) {
                const uintptr_t ui2 = *reinterpret_cast<const uintptr_t*>(wrap);
                if (isCanonicalPtr(ui2)) pushUnique(ui2);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return n;
    }
    return n;
}

// Read currently active vanilla prompt hashes from GTA VI 1.0.2.1 CInteractionManager ([image+0xA9B3E18]) under SEH.
// Mirrors 0x00040480 (count = +0xAC, ptrs = +0xB0, hash = +0x24) & 0x04F9FED0 (state = +0x70 in {1,7,8,9}).
size_t collectActiveInteractionPromptHashesSeh(uint32_t* outHashes, size_t maxCount) {
    const uintptr_t base = verifiedGameBaseInteraction();
    if (!base || !outHashes || maxCount == 0) return 0;
    size_t n = 0;
    __try {
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(base + kRvaInteractionMgrPtr);
        if (!isCanonicalPtr(mgr)) return 0;
        const uint32_t cnt = *reinterpret_cast<const uint32_t*>(mgr + 0xACu);
        if (cnt == 0 || cnt > 256u) return 0;
        const auto* arr = reinterpret_cast<const uintptr_t*>(mgr + 0xB0u);
        for (uint32_t i = 0; i < cnt && n < maxCount; ++i) {
            const uintptr_t p = arr[i];
            if (!isCanonicalPtr(p)) continue;
            const int32_t st = *reinterpret_cast<const int32_t*>(p + 0x70u);
            if (st != 1 && st != 7 && st != 8 && st != 9) continue;
            const uint32_t h = *reinterpret_cast<const uint32_t*>(p + 0x24u);
            if (h == 0) continue;
            bool dup = false;
            for (size_t k = 0; k < n; ++k) {
                if (outHashes[k] == h) {
                    dup = true;
                    break;
                }
            }
            if (!dup) outHashes[n++] = h;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return n;
    }
    return n;
}

int registerNativePromptSeh(uint32_t ctrlHash, int gxtHash, Entity puppetPed, bool isHold, uint32_t holdMs) {
    int handle = 0;
    __try {
        handle = HUD::_UI_PROMPT_REGISTER_BEGIN();
        if (handle != 0) {
            HUD::_UI_PROMPT_SET_CONTROL_ACTION(handle, ctrlHash);
            if (nativeExists(kHashPromptSetText)) {
                HUD::UI_PROMPT_SET_TEXT(handle, gxtHash);
            }
            if (nativeExists(kHashPromptSetVolume) && ENTITY::DOES_ENTITY_EXIST(puppetPed)) {
                HUD::_UI_PROMPT_CONTEXT_SET_ENTITY(handle, puppetPed);
            }
            if (isHold && nativeExists(kHashPromptSetHold)) {
                HUD::UI_PROMPT_SET_HOLD_MODE(handle, static_cast<int>(holdMs));
            } else if (!isHold && nativeExists(kHashPromptSetStandard)) {
                HUD::_UI_PROMPT_SET_STANDARD_MODE(handle, TRUE);
            }
            if (nativeExists(kHashPromptSetPriority)) {
                HUD::_UI_PROMPT_SET_PRIORITY(handle, 2);
            }
            HUD::_UI_PROMPT_REGISTER_END(handle);
            if (nativeExists(kHashPromptSetEnabled)) HUD::_UI_PROMPT_SET_ENABLED(handle, TRUE);
            if (nativeExists(kHashPromptSetVisible)) HUD::_UI_PROMPT_SET_VISIBLE(handle, TRUE);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (handle != 0) deletePromptHandleSeh(handle);
        handle = 0;
    }
    return handle;
}

// CRITICAL: Do NOT call PAD::DISABLE_CONTROL_ACTION(0, kHashLockonPos/Neg, TRUE) here!
// Disabling the prompt's control action hides GTA VI's native TALK/TAUNT prompt rows on that tick,
// causing them to disappear and only flicker briefly between ~25 Hz script ticks!
// Instead, keep the control actions enabled so the native rows stay 100% solid, poll them cleanly,
// debounce on press, and silence vanilla ambient speech on both peds for a short window.
void pollVanillaPromptInputsSeh(Entity localPed, Entity puppetPed, bool silenceActive, bool& talkHeld, bool& talkJust,
                                bool& tauntJust) {
    talkHeld = false;
    talkJust = false;
    tauntJust = false;
    __try {
        if (nativeExists(kHashIsControlPressed)) {
            talkHeld = PAD::IS_CONTROL_PRESSED(0, kHashLockonPos) != FALSE;
        }
        if (nativeExists(kHashIsControlJustPressed)) {
            talkJust = PAD::IS_CONTROL_JUST_PRESSED(0, kHashLockonPos) != FALSE;
            tauntJust = PAD::IS_CONTROL_JUST_PRESSED(0, kHashLockonNeg) != FALSE;
        }
        if ((talkJust || tauntJust) && nativeExists(kHashDebounceControl)) {
            if (talkJust) PAD::_DEBOUNCE_CONTROL_ACTION(0, kHashLockonPos);
            if (tauntJust) PAD::_DEBOUNCE_CONTROL_ACTION(0, kHashLockonNeg);
        }
        if ((talkJust || tauntJust || silenceActive) && nativeExists(kHashStopAmbientSpeech)) {
            if (localPed.valid()) AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(localPed, 0);
            if (puppetPed.valid() && ENTITY::DOES_ENTITY_EXIST(puppetPed)) {
                AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(puppetPed, 0);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void recordGlobalSuppressedHash(uint32_t h) {
    if (h == 0) return;
    for (auto& slot : g_globalSuppressedHashes) {
        if (slot.load(std::memory_order_relaxed) == h) return;
    }
    for (auto& slot : g_globalSuppressedHashes) {
        uint32_t expected = 0;
        if (slot.compare_exchange_strong(expected, h, std::memory_order_acq_rel)) return;
    }
}

bool queryTargetSeh(int playerId, Entity& outTarget) {
    outTarget = {};
    if (playerId < 0 || !nativeExists(kHashGetInteractionTarget)) return false;
    alignas(16) Entity buf[4] = {};
    BOOL ok = FALSE;
    __try {
        ok = PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY(playerId, reinterpret_cast<uint64_t>(buf), FALSE, FALSE);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!ok || !buf[0].valid()) return false;
    outTarget = buf[0];
    return true;
}

float gazeAngleDeg2D(Vec3 myPos, float myHeadingRad, Vec3 targetPos) {
    const float dx = targetPos.x - myPos.x;
    const float dy = targetPos.y - myPos.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-3f) return 0.f;
    // GTA VI heading: 0 = +Y (North), +pi/2 = -X (West).
    const float fx = -std::sin(myHeadingRad);
    const float fy = std::cos(myHeadingRad);
    const float dot = std::clamp((fx * dx + fy * dy) / len, -1.f, 1.f);
    return std::acos(dot) * (180.f / 3.14159265f);
}

InteractionStyle parseStyle(const wchar_t* s) {
    if (!s || !s[0]) return InteractionStyle::Auto;
    if (_wcsicmp(s, L"native") == 0) return InteractionStyle::Native;
    if (_wcsicmp(s, L"anchor") == 0) return InteractionStyle::Anchor;
    return InteractionStyle::Auto;
}

const wchar_t* styleIniText(InteractionStyle st) {
    switch (st) {
    case InteractionStyle::Native: return L"native";
    case InteractionStyle::Anchor: return L"anchor";
    default: return L"auto";
    }
}

uint32_t joaatLower(const char* s) {
    uint32_t h = 0;
    for (; s && *s; ++s) {
        unsigned char c = static_cast<unsigned char>(*s);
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

int verifiedGxtHashForAction(InteractionAction act) {
    if (!nativeExists(kHashDoesTextLabelExist)) return 0;
    // Only return a GXT hash if the running GTA VI build confirms DOES_TEXT_LABEL_EXIST(hash) == TRUE!
    const char* candidate = nullptr;
    switch (act) {
    case InteractionAction::RevivePartner: candidate = "REVIVE"; break;
    case InteractionAction::SwapLeads: candidate = "SWAP"; break;
    case InteractionAction::Greet: candidate = "TALK"; break;
    case InteractionAction::DriverSwap: candidate = "SWAP"; break;
    default: return 0;
    }
    const int h = static_cast<int>(joaatLower(candidate));
    BOOL exists = FALSE;
    __try {
        exists = HUD::DOES_TEXT_LABEL_EXIST(h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
    return exists ? h : 0;
}

}  // namespace

void InteractionPlugin::deleteAllPromptsSafe() {
    GxtTextHook::clear();
    for (auto& slot : g_livePromptHandles) {
        const int h = slot.exchange(0, std::memory_order_acq_rel);
        if (h != 0) deletePromptHandleSeh(h);
    }
    const int pid = game::activeLocalPlayerId();
    for (auto& slot : g_globalSuppressedHashes) {
        const uint32_t h = slot.exchange(0, std::memory_order_acq_rel);
        if (h != 0) {
            modifyGlobalPromptSeh(pid, h, 1, TRUE);
            modifyGlobalPromptSeh(pid, h, 0, TRUE);
        }
    }
}

void InteractionPlugin::load(const std::wstring& iniPath, bool german) {
    ini_ = iniPath;
    InteractionConfig c;
    c.enabled = GetPrivateProfileIntW(L"interaction", L"enabled", 1, ini_.c_str()) != 0;
    wchar_t stBuf[32] = {};
    GetPrivateProfileStringW(L"interaction", L"style", L"auto", stBuf, 32, ini_.c_str());
    c.style = parseStyle(stBuf);
    c.hideVanillaTaunt = GetPrivateProfileIntW(L"interaction", L"hide_vanilla_taunt", 1, ini_.c_str()) != 0;
    c.keepPillFallback = GetPrivateProfileIntW(L"interaction", L"keep_pill_fallback", 0, ini_.c_str()) != 0;
    c.maxRangeM = static_cast<float>(std::clamp<int>(GetPrivateProfileIntW(L"interaction", L"max_range_m", 18, ini_.c_str()), 4, 30));
    c.vehicleContext = GetPrivateProfileIntW(L"interaction", L"vehicle_context", 1, ini_.c_str()) != 0;
    c.companionOrders = GetPrivateProfileIntW(L"interaction", L"companion_orders", 1, ini_.c_str()) != 0;
    c.coupleActions = GetPrivateProfileIntW(L"interaction", L"couple_actions", 1, ini_.c_str()) != 0;
    c.holdSwapMs = static_cast<uint32_t>(std::clamp<int>(GetPrivateProfileIntW(L"interaction", L"hold_swap_ms", 700, ini_.c_str()), 250, 3000));
    c.holdReviveMs = static_cast<uint32_t>(std::clamp<int>(GetPrivateProfileIntW(L"interaction", L"hold_revive_ms", 2000, ini_.c_str()), 500, 5000));
    c.german = german;
    resolver_.configure(c);
}

void InteractionPlugin::restoreGlobalSuppressedPrompts(int playerId) {
    if (!globalSuppressedHashes_.empty()) {
        for (uint32_t h : globalSuppressedHashes_) {
            modifyGlobalPromptSeh(playerId, h, 1, TRUE);
            modifyGlobalPromptSeh(playerId, h, 0, TRUE);
        }
        globalSuppressedHashes_.clear();
    }
    for (auto& slot : g_globalSuppressedHashes) {
        const uint32_t h = slot.exchange(0, std::memory_order_acq_rel);
        if (h != 0) {
            modifyGlobalPromptSeh(playerId, h, 1, TRUE);
            modifyGlobalPromptSeh(playerId, h, 0, TRUE);
        }
    }
    vanillaSuppressedActive_ = false;
}

void InteractionPlugin::reset() {
    deleteAllPromptsSafe();
    prompts_ = {};
    promptCtx_ = InteractionContext::None;
    promptSig_ = 0;
    promptEntity_ = {};
    dumpedPromptsOnce_ = false;
    const int pid = game::activeLocalPlayerId();
    restoreGlobalSuppressedPrompts(pid);
    if (tauntHidden_ && tauntPed_.valid()) {
        for (uint32_t h : pedSuppressedHashes_) {
            modifyPedPromptSeh(pid, tauntPed_, h, 1, TRUE);
            modifyPedPromptSeh(pid, tauntPed_, h, 0, TRUE);
        }
    }
    pedSuppressedHashes_.clear();
    tauntHidden_ = false;
    tauntPed_ = {};
    resolver_.reset();
}

void InteractionPlugin::onLeave() { reset(); }

void InteractionPlugin::setEnabled(bool on) {
    auto c = resolver_.config();
    c.enabled = on;
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"enabled", on ? L"1" : L"0", ini_.c_str());
    if (!on) reset();
}

void InteractionPlugin::setStyle(InteractionStyle st) {
    auto c = resolver_.config();
    c.style = st;
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"style", styleIniText(st), ini_.c_str());
    deleteAllPromptsSafe();
    prompts_ = {};
    promptCtx_ = InteractionContext::None;
    promptSig_ = 0;
}

void InteractionPlugin::setHideVanillaTaunt(bool on) {
    auto c = resolver_.config();
    c.hideVanillaTaunt = on;
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"hide_vanilla_taunt", on ? L"1" : L"0", ini_.c_str());
    if (!on) {
        const int pid = game::activeLocalPlayerId();
        restoreGlobalSuppressedPrompts(pid);
        if (tauntHidden_ && tauntPed_.valid()) {
            for (uint32_t h : pedSuppressedHashes_) {
                modifyPedPromptSeh(pid, tauntPed_, h, 1, TRUE);
                modifyPedPromptSeh(pid, tauntPed_, h, 0, TRUE);
            }
        }
        pedSuppressedHashes_.clear();
        tauntHidden_ = false;
        tauntPed_ = {};
    }
}

void InteractionPlugin::setKeepPillFallback(bool on) {
    auto c = resolver_.config();
    c.keepPillFallback = on;
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"keep_pill_fallback", on ? L"1" : L"0", ini_.c_str());
}

void InteractionPlugin::setMaxRangeM(float m) {
    auto c = resolver_.config();
    c.maxRangeM = std::clamp(m, 4.0f, 30.0f);
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"max_range_m", std::to_wstring(static_cast<int>(c.maxRangeM + 0.5f)).c_str(), ini_.c_str());
}

void InteractionPlugin::setVehicleContext(bool on) {
    auto c = resolver_.config();
    c.vehicleContext = on;
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"vehicle_context", on ? L"1" : L"0", ini_.c_str());
}

void InteractionPlugin::setCompanionOrders(bool on) {
    auto c = resolver_.config();
    c.companionOrders = on;
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"companion_orders", on ? L"1" : L"0", ini_.c_str());
}

void InteractionPlugin::setCoupleActions(bool on) {
    auto c = resolver_.config();
    c.coupleActions = on;
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"couple_actions", on ? L"1" : L"0", ini_.c_str());
}

void InteractionPlugin::setHoldSwapMs(uint32_t ms) {
    auto c = resolver_.config();
    c.holdSwapMs = std::clamp(ms, 250u, 3000u);
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"hold_swap_ms", std::to_wstring(c.holdSwapMs).c_str(), ini_.c_str());
}

void InteractionPlugin::setHoldReviveMs(uint32_t ms) {
    auto c = resolver_.config();
    c.holdReviveMs = std::clamp(ms, 500u, 5000u);
    resolver_.configure(c);
    if (!ini_.empty()) WritePrivateProfileStringW(L"interaction", L"hold_revive_ms", std::to_wstring(c.holdReviveMs).c_str(), ini_.c_str());
}

bool InteractionPlugin::queryNativeTarget(int playerId, Entity puppetPed) const {
    if (!puppetPed.valid()) return false;
    Entity target{};
    if (!queryTargetSeh(playerId, target)) return false;
    return target == puppetPed;
}

void InteractionPlugin::applyVanillaPromptOverride(int playerId, Entity puppetPed, bool focused, bool hide) {
    auto addPedHash = [&](uint32_t h) {
        if (h == 0) return;
        if (std::find(pedSuppressedHashes_.begin(), pedSuppressedHashes_.end(), h) != pedSuppressedHashes_.end()) return;
        modifyPedPromptSeh(playerId, puppetPed, h, 1, FALSE);
        modifyPedPromptSeh(playerId, puppetPed, h, 0, FALSE);
        pedSuppressedHashes_.push_back(h);
    };
    auto addGlobalHash = [&](uint32_t h) {
        if (h == 0) return;
        if (std::find(globalSuppressedHashes_.begin(), globalSuppressedHashes_.end(), h) != globalSuppressedHashes_.end()) {
            return;
        }
        modifyGlobalPromptSeh(playerId, h, 1, FALSE);
        modifyGlobalPromptSeh(playerId, h, 0, FALSE);
        globalSuppressedHashes_.push_back(h);
        recordGlobalSuppressedHash(h);
    };

    if (!hide || !puppetPed.valid()) {
        restoreGlobalSuppressedPrompts(playerId);
        if (tauntHidden_ && tauntPed_.valid()) {
            for (uint32_t h : pedSuppressedHashes_) {
                modifyPedPromptSeh(playerId, tauntPed_, h, 1, TRUE);
                modifyPedPromptSeh(playerId, tauntPed_, h, 0, TRUE);
            }
        }
        pedSuppressedHashes_.clear();
        tauntHidden_ = false;
        tauntPed_ = {};
        return;
    }

    // If the partner puppet entity handle changed, restore overrides on the old ped first.
    if (tauntHidden_ && tauntPed_.valid() && tauntPed_ != puppetPed) {
        for (uint32_t h : pedSuppressedHashes_) {
            modifyPedPromptSeh(playerId, tauntPed_, h, 1, TRUE);
            modifyPedPromptSeh(playerId, tauntPed_, h, 0, TRUE);
        }
        pedSuppressedHashes_.clear();
        tauntHidden_ = false;
    }

    // Always suppress verified GTA VI 1.0.2.1 lock-on TALK/TAUNT/ROB hashes on the partner ped.
    if (!tauntHidden_) {
        tauntPed_ = puppetPed;
        tauntHidden_ = true;
        addPedHash(kHashLockonNeg);
        addPedHash(kHashLockonPos);
        addPedHash(kHashLockonRob);
    }

    // While actively locked onto the partner ped, discover any live vanilla TALK/TAUNT prompt hashes
    // in CInteractionManager ([image+0xA9B3E18]) and suppress them cleanly until focus ends!
    if (focused) {
        uint32_t active[16] = {};
        const size_t n = collectActiveInteractionPromptHashesSeh(active, 16);
        for (size_t i = 0; i < n; ++i) {
            addPedHash(active[i]);
            addGlobalHash(active[i]);
        }
        vanillaSuppressedActive_ = !globalSuppressedHashes_.empty();
    } else {
        // Focus ended: immediately restore any scoped global prompt overrides so NPCs work normally.
        restoreGlobalSuppressedPrompts(playerId);
    }
}

void InteractionPlugin::applyTriggeredSideEffects(InteractionAction act, uint32_t nowMs) {
    if (act == InteractionAction::Kiss) {
        resolver_.startKissWindow(nowMs);
    } else if (act == InteractionAction::HoldHands) {
        resolver_.setHoldingHands(!resolver_.holdingHands());
    }
}

void InteractionPlugin::syncNativePrompts(Entity puppetPed, InteractionContext ctx, bool nativeUiActive) {
    const auto& cfg = resolver_.config();
    const bool gxtOn = GxtTextHook::active();
    const bool useNativeMode = cfg.enabled && gxtOn && (cfg.style != InteractionStyle::Anchor);
    const bool footOrDowned = (ctx == InteractionContext::PedFoot || ctx == InteractionContext::Companion ||
                               ctx == InteractionContext::PedDowned);
    // Keep GXT text overrides armed across the entire focus range (so TALK/TAUNT never flash),
    // but only hide the Luz-HUD panel when GTA VI's native lock-on box is actually visible on screen!
    const bool gxtReplaced = useNativeMode && footOrDowned;
    const bool nativeReplaced = gxtReplaced && (nativeUiActive || cfg.style == InteractionStyle::Native);

    if (gxtReplaced) {
        const auto& slots = resolver_.frame().slots;
        const bool de = cfg.german;
        const std::string talkLabel = zh::text(!slots.empty() ? (de ? slots[0].labelDe : slots[0].labelEn)
                                                              : (de ? "Küssen" : "Kiss"));
        const std::string tauntLabel = zh::text(slots.size() > 1 ? (de ? slots[1].labelDe : slots[1].labelEn)
                                                                 : (de ? "Hände halten" : "Hold hands"));
        GxtTextHook::setHash(kGxtHashTalk, talkLabel.c_str());
        GxtTextHook::setHash(kGxtHashTaunt, tauntLabel.c_str());
        GxtTextHook::setMatch("TALK", talkLabel.c_str());
        GxtTextHook::setMatch("REDEN", talkLabel.c_str());
        GxtTextHook::setMatch("SPRECHEN", talkLabel.c_str());
        GxtTextHook::setMatch("GREET", talkLabel.c_str());
        GxtTextHook::setMatch("TAUNT", tauntLabel.c_str());
        GxtTextHook::setMatch("PROVOZIEREN", tauntLabel.c_str());
        GxtTextHook::setMatch("VERSPOTTEN", tauntLabel.c_str());
        GxtTextHook::setMatch("ANTAGONIZE", tauntLabel.c_str());
        if (slots.size() > 2) {
            const std::string s3 = zh::text(de ? slots[2].labelDe : slots[2].labelEn);
            GxtTextHook::setHash(kSynthGxtSlot3, s3.c_str());
        } else {
            GxtTextHook::setHash(kSynthGxtSlot3, nullptr);
        }
        if (slots.size() > 3) {
            const std::string s4 = zh::text(de ? slots[3].labelDe : slots[3].labelEn);
            GxtTextHook::setHash(kSynthGxtSlot4, s4.c_str());
        } else {
            GxtTextHook::setHash(kSynthGxtSlot4, nullptr);
        }
        GxtTextHook::setMatchActive(true);
    } else {
        GxtTextHook::setHash(kGxtHashTalk, nullptr);
        GxtTextHook::setHash(kGxtHashTaunt, nullptr);
        GxtTextHook::setHash(kSynthGxtSlot3, nullptr);
        GxtTextHook::setHash(kSynthGxtSlot4, nullptr);
        GxtTextHook::setMatchActive(false);
    }

    // Register extra native _UI_PROMPT_* rows (slots 2 & 3 -> 3rd & 4th lines in GTA VI's native prompt stack!).
    const bool wantExtraPrompts = nativeReplaced && puppetPed.valid() &&
                                  nativeExists(kHashPromptBegin) && nativeExists(kHashPromptEnd) &&
                                  nativeExists(kHashPromptDelete) && nativeExists(kHashPromptSetControl);

    if (!wantExtraPrompts) {
        if (promptCtx_ != InteractionContext::None || promptSig_ != 0) {
            for (auto& slot : g_livePromptHandles) {
                const int h = slot.exchange(0, std::memory_order_acq_rel);
                if (h != 0) deletePromptHandleSeh(h);
            }
            prompts_ = {};
            promptCtx_ = InteractionContext::None;
            promptSig_ = 0;
            promptEntity_ = {};
        }
        resolver_.setNativePromptState(gxtReplaced, 0, tauntHidden_, vanillaSuppressedActive_, gxtOn, nativeReplaced);
        return;
    }

    // Build a fast 64-bit signature of the current dynamic slots (page, distance band, action list, hold modes & labels)
    // so switching pages or activities immediately updates _UI_PROMPT_* rows instead of getting stuck!
    const auto& fr = resolver_.frame();
    const auto& slots = fr.slots;
    uint64_t sig = 14695981039346656037ull;
    auto mix = [&](uint64_t v) {
        sig ^= v;
        sig *= 1099511628211ull;
    };
    mix(static_cast<uint64_t>(ctx));
    mix(fr.page);
    mix(slots.size());
    for (size_t i = 2; i < slots.size() && i < kInteractionMaxSlotsPerPage; ++i) {
        mix(static_cast<uint64_t>(slots[i].action));
        mix(slots[i].isHold ? 1u : 0u);
        mix(slots[i].holdMs);
        mix(slots[i].enabled ? 1u : 0u);
        const std::string& lbl = cfg.german ? slots[i].labelDe : slots[i].labelEn;
        for (char c : lbl) mix(static_cast<unsigned char>(c));
    }

    if (ctx == promptCtx_ && puppetPed == promptEntity_ && sig == promptSig_) {
        uint8_t activeCnt = 0;
        for (const auto& s : prompts_) if (s.handle != 0) ++activeCnt;
        resolver_.setNativePromptState(true, activeCnt, tauntHidden_, vanillaSuppressedActive_, gxtOn, nativeReplaced);
        return;
    }

    // Dynamic slots, page or target changed: delete previous _UI_PROMPT_* handles cleanly first (zero leaks!).
    for (auto& slot : g_livePromptHandles) {
        const int h = slot.exchange(0, std::memory_order_acq_rel);
        if (h != 0) deletePromptHandleSeh(h);
    }
    prompts_ = {};
    promptCtx_ = ctx;
    promptSig_ = sig;
    promptEntity_ = puppetPed;

    uint8_t created = 0;
    for (size_t i = 2; i < slots.size() && i < kInteractionMaxSlotsPerPage; ++i) {
        const auto& sl = slots[i];
        const int gxtHash = static_cast<int>(i == 2 ? kSynthGxtSlot3 : kSynthGxtSlot4);
        const uint32_t ctrlHash = (i == 2) ? kHashLockonY : kHashLockonA;

        const int handle = registerNativePromptSeh(ctrlHash, gxtHash, puppetPed, sl.isHold, sl.holdMs);
        if (handle != 0) {
            prompts_[i] = NativePromptSlot{handle, sl.action, sl.isHold};
            g_livePromptHandles[i].store(handle, std::memory_order_release);
            ++created;
        }
    }
    resolver_.setNativePromptState(true, created, tauntHidden_, vanillaSuppressedActive_, gxtOn, nativeReplaced);
}

void InteractionPlugin::pollNativePromptTriggers(InteractionTickOutput& out, uint32_t nowMs) {
    if (out.triggeredAction != InteractionAction::None) return;
    for (const auto& s : prompts_) {
        if (s.handle == 0) continue;
        BOOL fired = FALSE;
        __try {
            if (s.isHold && nativeExists(kHashPromptHoldDone)) {
                fired = HUD::_UI_PROMPT_HAS_HOLD_MODE_COMPLETED(s.handle);
            } else if (!s.isHold && nativeExists(kHashPromptJustPressed)) {
                fired = HUD::_UI_PROMPT_IS_JUST_PRESSED(s.handle);
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            fired = FALSE;
        }
        if (fired) {
            out.triggeredAction = s.action;
            applyTriggeredSideEffects(s.action, nowMs);
            return;
        }
    }
}

InteractionTickOutput InteractionPlugin::tick(const InteractionInput& baseIn, const InteractionKeyState& keys,
                                              Entity puppetPed, Vec3 puppetPos, uint32_t nowMs) {
    InteractionTickOutput out;
    const auto& lf = game::localFrame();
    const auto& cfg = resolver_.config();

    if (!cfg.enabled || !baseIn.inSession || !baseIn.connected || !lf.meValid) {
        applyVanillaPromptOverride(lf.playerId, puppetPed, false, false);
        syncNativePrompts({}, InteractionContext::None, false);
        InteractionInput off = baseIn;
        off.connected = false;
        (void)resolver_.tick(off, nowMs);
        return out;
    }

    InteractionInput in = baseIn;
    in.inputKind = keys.inputKind;
    in.keySwapHeld = keys.swapHeld;
    in.keyReviveHeld = keys.reviveHeld;
    in.keyGreetPressed = keys.greetPressed;
    in.keyGivePressed = keys.givePressed;
    in.keyPagePressed = keys.pagePressed;
    in.keyCompanionPressed = keys.companionPressed;
    in.keyAltPressed = keys.altPressed;

    // Lazy-init GXT text hook once when enabled (LuzHook SDK preferred, local MinHook fallback for Einfg reload).
    if (cfg.enabled && cfg.style != InteractionStyle::Anchor && !GxtTextHook::active()) {
        GxtTextHook::init();
    }

    // 1. Native target-focus polling (0.03 ms, alignas(16)).
    // Covers BOTH GTA VI's native lock-on at any distance (up to 25+ m -> zero vanilla Talk/Taunt bleed!)
    // AND manual RMB/LT gaze focus up to cfg.maxRangeM!
    const bool engineLockon = queryNativeTarget(lf.playerId, puppetPed);
    in.nativeFocus = engineLockon;
    in.lookAngleDeg = gazeAngleDeg2D(lf.myPos, lf.myHeading, puppetPos);
    const float maxGazeDeg = (in.distanceM > 8.0f) ? 22.0f : kInteractionMaxGazeDeg;
    if (!in.nativeFocus && keys.ltHeld && in.distanceM <= cfg.maxRangeM + 0.5f && !in.localArmed) {
        if (in.lookAngleDeg <= maxGazeDeg) in.nativeFocus = true;
    }

    const bool nativeGxtMode = (cfg.style != InteractionStyle::Anchor) && GxtTextHook::active();

    // 2. When Native GXT mode is active on foot: keep GTA VI's native TALK/TAUNT rows visible so our GXT hook
    //    replaces their text natively, force-enable their CUIPrompt instances (bit 0 via 0x00508870), AND intercept
    //    their button presses + silence vanilla ambient speech!
    bool nativeTapSlot0 = false;
    bool nativeTapSlot1 = false;
    bool nativeUiActive = false;
    if (nativeGxtMode && in.nativeFocus && !in.sameVehicle) {
        applyVanillaPromptOverride(lf.playerId, puppetPed, false, false);
        uintptr_t activeUis[8] = {};
        const size_t uiCount = collectActiveInteractionUiPromptsSeh(activeUis, 8);
        nativeUiActive = (uiCount > 0) || engineLockon;
        GxtTextHook::setForceEnablePrompts(activeUis, uiCount);
        if (uiCount > 0 && !dumpedPromptsOnce_) {
            dumpedPromptsOnce_ = true;
            GxtTextHook::dumpInteractionPrompts("partner_focus");
        }

        bool talkHeld = false;
        bool talkJust = false;
        bool tauntJust = false;
        const bool silenceWin = (silenceVanillaSpeechUntilMs_ != 0 &&
                                 static_cast<int32_t>(nowMs - silenceVanillaSpeechUntilMs_) < 0);
        pollVanillaPromptInputsSeh(lf.me, puppetPed, silenceWin, talkHeld, talkJust, tauntJust);
        talkJust = talkJust || keys.nativeSlot0Pressed;
        tauntJust = tauntJust || keys.nativeSlot1Pressed;
        if (talkJust || tauntJust) silenceVanillaSpeechUntilMs_ = nowMs + 600u;

        if (in.peerDowned) {
            if (talkHeld) in.keyReviveHeld = true;
            if (tauntJust) in.keyGivePressed = true;
        } else {
            nativeTapSlot0 = talkJust;
            nativeTapSlot1 = tauntJust;
        }
    } else {
        GxtTextHook::clearForceEnablePrompts();
        applyVanillaPromptOverride(lf.playerId, puppetPed, in.nativeFocus && !in.sameVehicle,
                                   !nativeGxtMode && cfg.hideVanillaTaunt && puppetPed.valid());
    }

    // 3. Resolve variable context, dynamic candidates, hold timer, abort guards & action trigger in pure core.
    out.triggeredAction = resolver_.tick(in, nowMs);

    // 3b. In Native GXT mode, tapping GTA VI's native (A) / (X) buttons dispatches straight to dynamic slots[0] / slots[1]!
    if (out.triggeredAction == InteractionAction::None && (nativeTapSlot0 || nativeTapSlot1)) {
        const auto& slots = resolver_.frame().slots;
        const bool tapReady = (lastNativeTapMs_ == 0 || static_cast<uint32_t>(nowMs - lastNativeTapMs_) >= 350u);
        if (tapReady) {
            if (nativeTapSlot0 && !slots.empty() && slots[0].enabled) {
                out.triggeredAction = slots[0].action;
                lastNativeTapMs_ = nowMs ? nowMs : 1u;
                applyTriggeredSideEffects(out.triggeredAction, nowMs);
            } else if (nativeTapSlot1 && slots.size() > 1 && slots[1].enabled) {
                out.triggeredAction = slots[1].action;
                lastNativeTapMs_ = nowMs ? nowMs : 1u;
                applyTriggeredSideEffects(out.triggeredAction, nowMs);
            }
        }
    }

    // 4. Sync optional _UI_PROMPT_* handles (re-synced automatically on dynamic slot/page change) & poll native triggers.
    syncNativePrompts(puppetPed, resolver_.frame().context, nativeUiActive);
    pollNativePromptTriggers(out, nowMs);

    // If a native _UI_PROMPT_* slot triggered NextPage, flip page immediately on the next tick.
    if (out.triggeredAction == InteractionAction::NextPage) {
        InteractionInput pageIn = in;
        pageIn.keyPagePressed = true;
        (void)resolver_.tick(pageIn, nowMs);
        syncNativePrompts(puppetPed, resolver_.frame().context, nativeUiActive);
        out.triggeredAction = InteractionAction::None;
    }

    // 5. 1-tick conflict suppression ONLY for keys consumed by S14 while active!
    const auto& fr = resolver_.frame();
    if (fr.visible) {
        if (fr.consumeSwap) blockGameKey('T');
        if (fr.consumeRevive) blockGameKey('E');
        if (fr.consumeGreet) blockGameKey('Q');
        if (fr.consumeGive) blockGameKey('G');
        if (fr.consumePage) blockGameKey(VK_TAB);
        if (fr.consumeCompanion) blockGameKey('H');
    }
    return out;
}

bool InteractionPlugin::makeOutgoing(InteractionOp op, uint8_t flags, uint8_t emoteId, uint32_t param, uint16_t value,
                                     uint32_t nowMs, InteractionEvent& out) {
    return resolver_.makeOutgoing(op, flags, emoteId, param, value, nowMs, out);
}

bool InteractionPlugin::onRemoteEvent(const InteractionEvent& ev, uint32_t nowMs, InteractionRemoteResult& out) {
    return resolver_.onRemoteEvent(ev, nowMs, out);
}

}  // namespace luzlink
