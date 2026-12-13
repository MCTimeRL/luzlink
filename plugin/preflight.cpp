#include "preflight.h"

#include <windows.h>

#include <cstdio>
#include <filesystem>

#include "game.h"
#include "main.h"
#include "natives.h"
#include "safe_ecs.h"

namespace luzlink::game {
namespace {

// Verified offline in game_scarlett_master.exe (1.0.2.1 build 1794606036):
//  - 0x11826210DD9800F0 (PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE): 0x4503D50 -> 0x43EFC20 reads byte [[0xA94B7A8]+0x13C] (null-safe).
//  - 0x25B9A814D864F969 (MISC::_QUEUE_SAVEGAME_OPERATION): 0x3E8EB30 -> 0x3E9A200 (cmp ecx, 1; jbe 0x28BB810).
//  - 0x086AC7EAE4F9A5D4 (MISC::_GET_STATUS_OF_SAVEGAME_OPERATION): 0x3E87D00 -> 0x3EAF720 (cmp ecx, 1; jbe 0x28BB8A0).
constexpr uint64_t kIsOtherProtagonistAvailable = 0x11826210DD9800F0ull;
constexpr uint64_t kQueueSavegameOperation = 0x25B9A814D864F969ull;
constexpr uint64_t kGetStatusOfSavegameOperation = 0x086AC7EAE4F9A5D4ull;
constexpr uint64_t kProtagonistMgrGlobalRva = 0xA94B7A8ull;
constexpr uint64_t kOtherProtagonistAvailOff = 0x13Cull;

int readIniInt(const std::wstring& ini, const wchar_t* key, int def) {
    if (ini.empty()) return def;
    return static_cast<int>(GetPrivateProfileIntW(L"session", key, def, ini.c_str()));
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool on) {
    if (!ini.empty()) WritePrivateProfileStringW(L"session", key, on ? L"1" : L"0", ini.c_str());
}

std::string nowClockStamp() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    char b[32];
    std::snprintf(b, sizeof(b), "%02u:%02u:%02u", unsigned(st.wHour), unsigned(st.wMinute), unsigned(st.wSecond));
    return b;
}

bool callSavesBackup(const char* tag) {
    using SavesBackupFn = int (*)(const char*);
    HMODULE mod = GetModuleHandleW(L"LuzHook.dll");
    if (!mod) return false;
    auto fn = reinterpret_cast<SavesBackupFn>(GetProcAddress(mod, "savesBackup"));
    if (!fn) return false;
    return fn(tag) != 0;
}

bool writeByteSafe(uint64_t addr, uint8_t value) {
    if (!ecs::readableRange(addr, 1)) return false;
    __try {
        *reinterpret_cast<volatile uint8_t*>(addr) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

}  // namespace

std::string PreflightManager::findLatestBackupStamp() const {
    if (homeDir_.empty()) return {};
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir = fs::path(homeDir_) / L"saves";
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return {};
    fs::file_time_type newest{};
    std::string bestName;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (ec) break;
        if (!entry.is_directory(ec)) continue;
        const auto wt = entry.last_write_time(ec);
        if (ec) continue;
        if (bestName.empty() || wt > newest) {
            newest = wt;
            bestName = entry.path().filename().string();
        }
    }
    if (bestName.size() > 36) bestName = bestName.substr(bestName.size() - 36);
    return bestName;
}

void PreflightManager::load(const std::wstring& homeDir, const std::wstring& iniPath) {
    homeDir_ = homeDir;
    iniPath_ = iniPath;
    PreflightConfig cfg;
    cfg.warnBeforeFirstConnect = readIniInt(iniPath_, L"preflight_warn", 1) != 0;
    cfg.experimentalUnlock = readIniInt(iniPath_, L"experimental_unlock", 0) != 0;
    cfg.experimentalRamSwitch = readIniInt(iniPath_, L"experimental_ram_switch", 0) != 0;
    gate_.configure(cfg);
    gate_.resetSession();

    const std::string existing = findLatestBackupStamp();
    if (!existing.empty()) gate_.noteBackupResult(true, existing);

    char line[224];
    std::snprintf(line, sizeof(line),
                  "LuzLink: preflight: warn=%d exp_unlock=%d exp_ram_switch=%d last_backup=%s",
                  cfg.warnBeforeFirstConnect ? 1 : 0, cfg.experimentalUnlock ? 1 : 0,
                  cfg.experimentalRamSwitch ? 1 : 0, existing.empty() ? "none" : existing.c_str());
    logLine(line);
}

void PreflightManager::shutdown() {
    if (ramFlagApplied_) {
        (void)applyRamSwitchFlag(false);
    }
}

bool PreflightManager::applyRamSwitchFlag(bool enable) {
    if (!ecs::buildSupported()) return false;
    const uint64_t globalAddr = ecs::gameBaseAddr() + kProtagonistMgrGlobalRva;
    uint64_t mgr = 0;
    if (!ecs::safeReadVal(globalAddr, mgr) || !mgr) return false;
    const uint64_t flagAddr = mgr + kOtherProtagonistAvailOff;
    uint8_t cur = 0;
    if (!ecs::safeReadVal(flagAddr, cur)) return false;

    if (enable) {
        if (!ramFlagApplied_) origRamByte_ = cur;
        if (!writeByteSafe(flagAddr, 1u)) return false;
        ramFlagApplied_ = true;
        char line[160];
        std::snprintf(line, sizeof(line),
                      "LuzLink: preflight: expert RAM switch flag applied ([+0x13C] %u -> 1, reversible)",
                      unsigned(origRamByte_));
        logLine(line);
        return true;
    }

    if (ramFlagApplied_) {
        const bool restored = writeByteSafe(flagAddr, origRamByte_);
        ramFlagApplied_ = false;
        char line[160];
        std::snprintf(line, sizeof(line),
                      "LuzLink: preflight: expert RAM switch flag restored ([+0x13C] -> %u, ok=%d)",
                      unsigned(origRamByte_), restored ? 1 : 0);
        logLine(line);
        return restored;
    }
    return true;
}

void PreflightManager::tick(uint32_t now, const NotifyFn& notify) {
    const auto& lf = localFrame();
    if (!lf.meValid) return;

    // 1. Poll Jason/Lucia story-switch availability at ~1 Hz (zero-overhead lock-free when build 1.0.2.1 matches).
    if (!nextSwitchPollAt_ || timeDiff(now, nextSwitchPollAt_) >= 0) {
        nextSwitchPollAt_ = now + 1000u;
        bool checked = false;
        bool naturalUnlocked = false;
        if (ramFlagApplied_) {
            checked = true;
            naturalUnlocked = (origRamByte_ != 0);
        } else if (nativeExists(kIsOtherProtagonistAvailable)) {
            checked = true;
            naturalUnlocked = lh::invoke<BOOL>(kIsOtherProtagonistAvailable) != FALSE;
        }
        gate_.observeProtagonistSwitch(checked, naturalUnlocked);

        // Apply configured expert RAM switch flag once in world if story switch is still naturally locked.
        if (checked && !naturalUnlocked && gate_.config().experimentalRamSwitch && !ramFlagApplied_) {
            (void)applyRamSwitchFlag(true);
        } else if (checked && naturalUnlocked && ramFlagApplied_) {
            // Story unlocked it naturally; restore cleanly without holding an override.
            (void)applyRamSwitchFlag(false);
        }

        if (checked && (!loggedSwitchState_ || naturalUnlocked != lastNaturalUnlocked_)) {
            loggedSwitchState_ = true;
            lastNaturalUnlocked_ = naturalUnlocked;
            char line[160];
            std::snprintf(line, sizeof(line),
                          "LuzLink: preflight: Jason/Lucia story switch = %s (ram_override=%d)",
                          naturalUnlocked ? "unlocked" : "LOCKED", ramFlagApplied_ ? 1 : 0);
            logLine(line);
        }
    }

    // 2. Poll any queued in-game quicksave operation (~4 Hz).
    if (gate_.snapshot().saveOpState == SaveOpState::Queued &&
        (!nextSavePollAt_ || timeDiff(now, nextSavePollAt_) >= 0)) {
        nextSavePollAt_ = now + 250u;
        const bool timedOut = saveQueuedAt_ != 0 && timeDiff(now, saveQueuedAt_) >= 8000;
        int status = 2;
        if (nativeExists(kGetStatusOfSavegameOperation))
            status = MISC::_GET_STATUS_OF_SAVEGAME_OPERATION(0);
        if (status == 0) {
            gate_.noteSaveOpState(SaveOpState::Done);
            saveQueuedAt_ = 0;
            logLine("LuzLink: preflight: in-game quicksave completed");
            if (notify) notify("In-game save completed.", "Spielstand im Spiel gespeichert!", 1);
        } else if (status != 1 || timedOut) {
            gate_.noteSaveOpState(SaveOpState::Unavailable);
            saveQueuedAt_ = 0;
            logLine("LuzLink: preflight: in-game quicksave unavailable right now (use pause menu / safehouse bed)");
            if (notify)
                notify("Game could not quicksave right now — please save manually or use 1-click backup.",
                       "Schnellspeichern gerade nicht möglich — bitte manuell speichern oder 1-Klick-Backup nutzen.",
                       2);
        }
    }
}

bool PreflightManager::requestConnect(PendingConnectKind kind, std::string target, PendingConnect& outImmediate) {
    return gate_.requestConnect(kind, std::move(target), outImmediate);
}

bool PreflightManager::confirmAndProceed(PendingConnect& outPending) {
    return gate_.confirmAndProceed(outPending);
}

void PreflightManager::cancelGate() {
    gate_.cancelGate();
}

void PreflightManager::setWarnBeforeFirstConnect(bool on, const std::wstring& iniPath) {
    PreflightConfig cfg = gate_.config();
    cfg.warnBeforeFirstConnect = on;
    gate_.configure(cfg);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"preflight_warn", on);
}

void PreflightManager::setExperimentalUnlock(bool on, const std::wstring& iniPath, const NotifyFn& notify) {
    const bool ramKeep = on ? gate_.config().experimentalRamSwitch : false;
    const bool needBackup = gate_.setExperimentalUnlock(on, ramKeep);
    const std::wstring& path = iniPath.empty() ? iniPath_ : iniPath;
    writeIniBool(path, L"experimental_unlock", on);
    if (!on) {
        writeIniBool(path, L"experimental_ram_switch", false);
        (void)applyRamSwitchFlag(false);
        if (notify)
            notify("Experimental co-op unlock disabled.", "Experimenteller Koop-Unlock ausgeschaltet.", 0);
        return;
    }
    if (needBackup) (void)triggerSaveBackup("before-luzlink-exp-unlock", nullptr);
    logLine("LuzLink: preflight: safe experimental co-op unlock enabled (T32 spawned puppet, no story PERSCHAR edits)");
    if (notify)
        notify("Experimental co-op unlock active (save backup created; safe spawned partner ped).",
               "Experimenteller Koop-Unlock aktiv (Backup erstellt; sicherer eigener Puppen-Spawn).", 1);
}

void PreflightManager::setExperimentalRamSwitch(bool on, const std::wstring& iniPath, const NotifyFn& notify) {
    const std::wstring& path = iniPath.empty() ? iniPath_ : iniPath;
    if (!on) {
        gate_.setExperimentalUnlock(gate_.config().experimentalUnlock, false);
        writeIniBool(path, L"experimental_ram_switch", false);
        (void)applyRamSwitchFlag(false);
        if (notify)
            notify("Expert RAM switch flag restored to game default.",
                   "Experten-RAM-Wechsel-Flag auf Spielstandard zurückgesetzt.", 0);
        return;
    }
    // Mandatory save backup before touching any protagonist RAM flag.
    const bool backedUp = triggerSaveBackup("before-luzlink-ram-switch", nullptr);
    if (!backedUp) {
        logLine("LuzLink: preflight: RAM switch flag refused because savesBackup failed");
        if (notify)
            notify("RAM switch flag refused: automatic save backup failed.",
                   "RAM-Wechsel-Flag abgelehnt: automatisches Spielstand-Backup fehlgeschlagen.", 3);
        return;
    }
    gate_.setExperimentalUnlock(true, true);
    writeIniBool(path, L"experimental_unlock", true);
    writeIniBool(path, L"experimental_ram_switch", true);
    const bool applied = applyRamSwitchFlag(true);
    if (notify) {
        if (applied)
            notify("Expert RAM switch flag active until restart (save backup created).",
                   "Experten-RAM-Wechsel-Flag bis Neustart aktiv (Backup erstellt).", 2);
        else
            notify("Expert RAM switch flag saved (will apply once in world on build 1794606036).",
                   "Experten-RAM-Wechsel-Flag vorgemerkt (greift in Welt auf Build 1794606036).", 2);
    }
}

bool PreflightManager::triggerSaveBackup(const char* tag, const NotifyFn& notify) {
    const bool ok = callSavesBackup(tag && tag[0] ? tag : "before-luzlink-session");
    if (ok) {
        const std::string stamp = nowClockStamp();
        gate_.noteBackupResult(true, stamp);
        char line[160];
        std::snprintf(line, sizeof(line), "LuzLink: preflight: save backup created (%s at %s)",
                      tag && tag[0] ? tag : "before-luzlink-session", stamp.c_str());
        logLine(line);
        if (notify)
            notify("Save backup created in mods\\Luz\\saves (" + stamp + ").",
                   "Spielstand-Backup unter mods\\Luz\\saves erstellt (" + stamp + ").", 1);
    } else {
        logLine("LuzLink: preflight: savesBackup failed or unavailable");
        if (notify)
            notify("Automatic backup failed (check LuzHook.dll / save folder).",
                   "Automatisches Backup fehlgeschlagen (LuzHook.dll / Spielstand-Ordner prüfen).", 3);
    }
    return ok;
}

bool PreflightManager::triggerInGameQuickSave(uint32_t now, const NotifyFn& notify) {
    if (!nativeExists(kQueueSavegameOperation)) {
        gate_.noteSaveOpState(SaveOpState::Unavailable);
        if (notify)
            notify("In-game quicksave native unavailable — please save manually or use 1-click backup.",
                   "Schnellspeicher-Native nicht verfügbar — bitte manuell speichern oder 1-Klick-Backup nutzen.", 2);
        return false;
    }
    const BOOL queued = MISC::_QUEUE_SAVEGAME_OPERATION(0);
    if (queued != FALSE) {
        saveQueuedAt_ = now ? now : 1u;
        nextSavePollAt_ = now + 250u;
        gate_.noteSaveOpState(SaveOpState::Queued);
        logLine("LuzLink: preflight: queued in-game quicksave (_QUEUE_SAVEGAME_OPERATION(0))");
        if (notify)
            notify("In-game quicksave started…", "Schnellspeichern im Spiel gestartet…", 0);
        return true;
    }
    gate_.noteSaveOpState(SaveOpState::Unavailable);
    logLine("LuzLink: preflight: _QUEUE_SAVEGAME_OPERATION(0) returned FALSE (mission/restricted state)");
    if (notify)
        notify("Game cannot quicksave right now (e.g. during a mission) — save manually or use 1-click backup.",
               "Spiel kann gerade nicht speichern (z. B. Mission aktiv) — bitte manuell speichern oder Backup nutzen.",
               2);
    return false;
}

}  // namespace luzlink::game
