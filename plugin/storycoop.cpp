#include "storycoop.h"
#include "safe_ecs.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "luzlink/crypto.h"
#include "main.h"
#include "natives.h"

namespace luzlink::game {

namespace {

// Offline-verified GTA VI 1.0.2.1 natives (docs/research/story-coop.md & docs/research/blips.md).
constexpr uint64_t kIsCutscenePlaying = 0x5729033625EDA6F2ull;
constexpr uint64_t kIsAnimSceneRegistered = 0x900CAA52D9109732ull;
constexpr uint64_t kCreateAnimScene = 0x6E60C14FB1196778ull;
constexpr uint64_t kInitiateScreenFadeOut = 0xF9D89F596FC8A650ull;
constexpr uint64_t kRevokeScreenFadeOut = 0x4CEEDCC24AA10604ull;
constexpr uint64_t kBlipAddForCoords = 0x09692FFDAAB262ACull;
constexpr uint64_t kSetBlipCoords = 0x1DC2B631B0098B0Aull;
constexpr uint64_t kDoesBlipExist = 0xBF7F4C4E327D05E8ull;
constexpr uint64_t kRemoveBlip = 0xB8555AB50D3C3625ull;
constexpr uint64_t kOverrideBlipColour = 0xB8122E322D15FD34ull;
constexpr uint64_t kSetBlipSprite = 0xF812ADA38B08B2CDull;
constexpr uint64_t kSetBlipLabelKey = 0xDDBB343E2839E45Eull;
constexpr uint64_t kGetBlipFromEntity = 0x4292902F92D3BE57ull;
constexpr uint64_t kGetBlipCoords = 0x684259FCDFE3CE68ull;
constexpr uint64_t kIsWaypointActive = 0x3954A11BDFD4E440ull;
constexpr uint64_t kGetWaypointCoords = 0x3C0878C4D64CF2F8ull;
constexpr uint64_t kGetGameplayCamCoord = 0xF467A691A6ACDFDFull;
constexpr uint64_t kGetGameplayCamRot = 0xA7D6A859FDAD2D4Aull;
constexpr uint64_t kGetGameplayCamFov = 0x311391AF095691A5ull;
constexpr uint64_t kCreateCameraWithParams = 0xD81D29F467466460ull;
constexpr uint64_t kSetCamCoord = 0x611B6219061182BEull;
constexpr uint64_t kSetCamRot = 0xF52878E69C20597Eull;
constexpr uint64_t kSetCamFov = 0x77262BD6D89991A6ull;
constexpr uint64_t kSetCamActive = 0x9EC7FF3778D6A435ull;
constexpr uint64_t kDestroyCam = 0x2802AEBAB1981F49ull;
constexpr uint64_t kRenderScriptCams = 0x1B6BD1B0CCD7EE98ull;
// Verified GTA VI 1.0.2.1 (745 YSC calls, 4-insn null-safe [0xA94B7A8]+0x13C): PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE
constexpr uint64_t kIsOtherProtagonistAvailable = 0x11826210DD9800F0ull;

constexpr Hash kObjectiveBlipStyle = 0x1857A152u;  // blip_style_objective
constexpr int kColorObjective = 0x0490DEB3;        // COLOR_OBJECTIVE (yellow)
constexpr int kCurtainFadeId = 0x4C5A4353;         // 'LZCS' unique fade id
constexpr Hash kDefaultScriptedCam = 0x019286A9u;  // joaat("DEFAULT_SCRIPTED_CAMERA")

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
Vec3 posOf(Entity e) { return fromGame(ENTITY::GET_ENTITY_COORDS(e, FALSE)); }
bool blipExists(int h) { return h != 0 && (!nativeExists(kDoesBlipExist) || HUD::DOES_BLIP_EXIST(h) != FALSE); }

std::string narrowUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring widenUtf8(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    if (ini.empty()) return def;
    return GetPrivateProfileIntW(L"story", key, def ? 1 : 0, ini.c_str()) != 0;
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"story", key, val ? L"1" : L"0", ini.c_str());
}

uint64_t hashPrefix64(const crypto::Hash& h) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | h[static_cast<size_t>(i)];
    return v;
}

}  // namespace

// ---- Dynamic LuzHook SDK bridges (Einfg hot-reload safe) --------------------------------------------------------

std::wstring StoryCoopController::querySavesPath() {
    using GetSavesPathFn = int (*)(char*, int);
    HMODULE mod = GetModuleHandleW(L"LuzHook.dll");
    if (!mod) return {};
    auto fn = reinterpret_cast<GetSavesPathFn>(GetProcAddress(mod, "getSavesPath"));
    if (!fn) return {};
    char buf[4096]{};
    const int n = fn(buf, static_cast<int>(sizeof(buf)));
    if (n <= 0 || n >= static_cast<int>(sizeof(buf)) || buf[0] == '\0') return {};
    return widenUtf8(buf);
}

bool StoryCoopController::triggerSavesBackup(const char* reason) {
    using SavesBackupFn = int (*)(const char*);
    HMODULE mod = GetModuleHandleW(L"LuzHook.dll");
    if (!mod) return false;
    auto fn = reinterpret_cast<SavesBackupFn>(GetProcAddress(mod, "savesBackup"));
    if (!fn) return false;
    return fn(reason) != 0;
}

std::string StoryCoopController::queryNewestBackupForReason(const char* reason) {
    using GetSaveBackupsFn = int (*)(char*, int);
    if (!reason || reason[0] == '\0') return {};
    HMODULE mod = GetModuleHandleW(L"LuzHook.dll");
    if (!mod) return {};
    auto fn = reinterpret_cast<GetSaveBackupsFn>(GetProcAddress(mod, "getSaveBackups"));
    if (!fn) return {};
    std::string buf(8192, '\0');
    const int n = fn(buf.data(), static_cast<int>(buf.size()));
    if (n <= 0 || buf[0] == '\0') return {};
    return findNewestBackupName(buf.c_str(), reason);
}

uint64_t StoryCoopController::snapshotFlowDigestOnce() {
    using FlowRunFn = int (*)(const char*, char*, int);
    HMODULE mod = GetModuleHandleW(L"LuzHook.dll");
    if (!mod) return 0;
    auto fn = reinterpret_cast<FlowRunFn>(GetProcAddress(mod, "flowRun"));
    if (!fn) return 0;
    std::string actBuf(16384, '\0');
    std::string finBuf(49152, '\0');
    (void)fn("active 1024", actBuf.data(), static_cast<int>(actBuf.size()));
    (void)fn("finished 4096", finBuf.data(), static_cast<int>(finBuf.size()));
    return computeFlowDigestFromOutput(actBuf.c_str(), finBuf.c_str());
}

// ---- Lifecycle & Settings ---------------------------------------------------------------------------------------

void StoryCoopController::load(const std::wstring& dataDir, const std::wstring& iniPath) {
    dataDir_ = dataDir;
    iniPath_ = iniPath;
    guardFilePath_ = dataDir_.empty() ? L"" : (dataDir_ + L"\\story-save-guard.ini");
    stagedFilePath_ = dataDir_.empty() ? L"" : (dataDir_ + L"\\staged-host-story.bin");
    activeSaveSentinelPath_ = dataDir_.empty() ? L"" : (dataDir_ + L"\\coop-active-save.ini");
    if (!activeSaveSentinelPath_.empty() &&
        GetPrivateProfileIntW(L"coop_save", L"active", 0, activeSaveSentinelPath_.c_str()) != 0) {
        wchar_t slotBuf[64] = {};
        wchar_t backupBuf[160] = {};
        GetPrivateProfileStringW(L"coop_save", L"slot", L"", slotBuf, 64, activeSaveSentinelPath_.c_str());
        GetPrivateProfileStringW(L"coop_save", L"backup", L"", backupBuf, 160, activeSaveSentinelPath_.c_str());
        coopSaveActivated_ = true;
        activatedSlotName_ = narrowUtf8(slotBuf);
        activatedBackupName_ = narrowUtf8(backupBuf);
    }

    cfg_.autosaveLock = readIniBool(iniPath_, L"autosave_lock", true);
    cfg_.saveStaging = readIniBool(iniPath_, L"save_staging", true);
    cfg_.companionHints = readIniBool(iniPath_, L"companion_hints", true);
    cfg_.cutsceneSync = readIniBool(iniPath_, L"cutscene_sync", true);
    cfg_.cutsceneSkipMutual = readIniBool(iniPath_, L"cutscene_skip_mutual", true);
    cfg_.missionObjectives = readIniBool(iniPath_, L"mission_objectives", true);
    cfg_.worldBlipsSync = readIniBool(iniPath_, L"world_blips", true);
    cfg_.soloAutoSpectate = readIniBool(iniPath_, L"solo_auto_spectate", true);
    cfg_.storyProbe = readIniBool(iniPath_, L"story_probe", false);
    sync_.configure(cfg_);

    recoverStaleSaveGuard();
    forgetStaleObjectiveBlips();
    forgetStaleMirroredWorldBlips();
}

void StoryCoopController::setAutosaveLock(bool on, const std::wstring& iniPath) {
    cfg_.autosaveLock = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"autosave_lock", on);
    if (!host_ && sessionActive_) {
        if (on) engageSaveGuard();
        else releaseSaveGuard();
    }
}

void StoryCoopController::setSaveStaging(bool on, const std::wstring& iniPath) {
    cfg_.saveStaging = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"save_staging", on);
}

void StoryCoopController::setCompanionHints(bool on, const std::wstring& iniPath) {
    cfg_.companionHints = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"companion_hints", on);
}

void StoryCoopController::setCutsceneSync(bool on, const std::wstring& iniPath) {
    cfg_.cutsceneSync = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"cutscene_sync", on);
    if (!on) stopCurtain();
}

void StoryCoopController::setCutsceneSkipMutual(bool on, const std::wstring& iniPath) {
    cfg_.cutsceneSkipMutual = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"cutscene_skip_mutual", on);
}

void StoryCoopController::setMissionObjectives(bool on, const std::wstring& iniPath) {
    cfg_.missionObjectives = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"mission_objectives", on);
    if (!on) removeAllObjectiveBlips();
}

void StoryCoopController::setSoloAutoSpectate(bool on, const std::wstring& iniPath) {
    cfg_.soloAutoSpectate = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath.empty() ? iniPath_ : iniPath, L"solo_auto_spectate", on);
}

void StoryCoopController::onConnected(bool host, uint32_t now) {
    host_ = host;
    sessionActive_ = true;
    nextPollAt_ = 0;
    havePrevHostPos_ = false;
    prevHostPosAtMs_ = 0;
    manualObjectivesActive_ = false;
    prevMissionActive_ = false;
    secWasPresentBeforeMission_ = false;
    otherProtagAvailBeforeMission_ = false;
    lastSecPresent_ = false;
    lastOtherProtagAvail_ = false;
    sync_.reset(host, now);
    sync_.configure(cfg_);
    removeAllObjectiveBlips();
    removeAllMirroredWorldBlips();
    stopCurtain();
    destroySpectatorCamera();

    if (!host && cfg_.autosaveLock) {
        engageSaveGuard();
    }
    const uint64_t digest = snapshotFlowDigestOnce();
    sync_.setLocalDigest(digest, guardRec_.stagedHashPrefix, guardRec_.active, !guardRec_.stagedPath.empty(),
                         hasBackup_, 0, now);
}

void StoryCoopController::onLeave(uint32_t now) {
    sessionActive_ = false;
    manualObjectivesActive_ = false;
    havePrevHostPos_ = false;
    prevHostPosAtMs_ = 0;
    prevMissionActive_ = false;
    secWasPresentBeforeMission_ = false;
    otherProtagAvailBeforeMission_ = false;
    lastSecPresent_ = false;
    lastOtherProtagAvail_ = false;
    stopCurtain();
    destroySpectatorCamera();
    removeAllObjectiveBlips();
    removeAllMirroredWorldBlips();
    if (!host_) releaseSaveGuard();
    sync_.reset(host_, now);
    sync_.configure(cfg_);
}

void StoryCoopController::reset(bool host, uint32_t now) {
    onLeave(now);
    host_ = host;
    sync_.reset(host, now);
    sync_.configure(cfg_);
}

// ---- S8.1* H10 crash-safe read-only save guard ------------------------------------------------------------------

void StoryCoopController::writeGuardFile() const {
    if (guardFilePath_.empty()) return;
    std::ofstream f(std::filesystem::path(guardFilePath_), std::ios::binary | std::ios::trunc);
    if (!f) return;
    const std::string data = serializeSaveGuardIni(guardRec_);
    f.write(data.data(), static_cast<std::streamsize>(data.size()));
}

void StoryCoopController::recoverStaleSaveGuard() {
    if (guardFilePath_.empty()) return;
    std::ifstream f(std::filesystem::path(guardFilePath_), std::ios::binary);
    if (!f) return;
    std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    f.close();
    SaveGuardRecord old;
    if (!parseSaveGuardIni(text, old) || !old.active) return;
    for (const auto& p : old.lockedFiles) {
        const std::wstring wp = widenUtf8(p);
        const DWORD attr = GetFileAttributesW(wp.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY)) {
            SetFileAttributesW(wp.c_str(), attr & ~FILE_ATTRIBUTE_READONLY);
        }
    }
    guardRec_ = {};
    writeGuardFile();
    logLine("LuzLink story (S8.1 H10): recovered stale read-only save guard from previous session");
}

void StoryCoopController::engageSaveGuard() {
    if (guardRec_.active) return;
    const std::wstring savesRoot = querySavesPath();
    if (savesRoot.empty()) return;

    hasBackup_ = triggerSavesBackup("before-luzlink-story");
    guardRec_ = {};
    guardRec_.active = true;
    guardRec_.pid = GetCurrentProcessId();
    if (hasBackup_) {
        guardRec_.backupName = queryNewestBackupForReason("before-luzlink-story");
        if (guardRec_.backupName.empty()) guardRec_.backupName = "before-luzlink-story";
    }

    std::error_code ec;
    const std::filesystem::path root(savesRoot);
    if (std::filesystem::exists(root, ec) && std::filesystem::is_directory(root, ec)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                 root, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::wstring wp = entry.path().wstring();
            const DWORD attr = GetFileAttributesW(wp.c_str());
            if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
            if (!(attr & FILE_ATTRIBUTE_READONLY)) {
                if (SetFileAttributesW(wp.c_str(), attr | FILE_ATTRIBUTE_READONLY)) {
                    guardRec_.lockedFiles.push_back(narrowUtf8(wp));
                    if (guardRec_.lockedFiles.size() >= 64) break;
                }
            }
        }
    }
    writeGuardFile();
    if (cfg_.storyProbe) {
        char b[160];
        std::snprintf(b, sizeof(b), "LuzLink story (S8.1 H10): locked %zu save files (backup=%d)",
                      guardRec_.lockedFiles.size(), hasBackup_ ? 1 : 0);
        logLine(b);
    }
}

void StoryCoopController::releaseSaveGuard() {
    if (!guardRec_.active && guardRec_.lockedFiles.empty()) return;
    for (const auto& p : guardRec_.lockedFiles) {
        const std::wstring wp = widenUtf8(p);
        const DWORD attr = GetFileAttributesW(wp.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_READONLY)) {
            SetFileAttributesW(wp.c_str(), attr & ~FILE_ATTRIBUTE_READONLY);
        }
    }
    guardRec_.active = false;
    guardRec_.lockedFiles.clear();
    guardRec_.stagedPath.clear();
    guardRec_.stagedHashPrefix = 0;
    writeGuardFile();
}

bool StoryCoopController::stageHostSave(const StoryBytes* guestSlot, uint32_t now, const NotifyFn& notify) {
    if (host_ || !cfg_.saveStaging) return false;
    if (!guestSlot || !validStorySlot(*guestSlot)) {
        if (notify) notify("No verified host story copy in RAM yet",
                           "Noch keine geprüfte Host-Story-Kopie im Speicher", 2);
        return false;
    }
    if (cfg_.autosaveLock && !guardRec_.active) engageSaveGuard();
    if (stagedFilePath_.empty()) return false;

    std::ofstream f(std::filesystem::path(stagedFilePath_), std::ios::binary | std::ios::trunc);
    if (!f) {
        sync_.noteGuestSaveStaged(SaveStageState::Error, 0, "write-failed", now);
        if (notify) notify("Failed to stage host save", "Host-Spielstand konnte nicht gestaged werden", 3);
        return false;
    }
    f.write(reinterpret_cast<const char*>(guestSlot->data()), static_cast<std::streamsize>(guestSlot->size()));
    f.close();

    const uint64_t h64 = hashPrefix64(crypto::sha256(guestSlot->data(), guestSlot->size()));
    guardRec_.stagedPath = narrowUtf8(stagedFilePath_);
    guardRec_.stagedHashPrefix = h64;
    writeGuardFile();

    sync_.noteGuestSaveStaged(SaveStageState::Staged, h64, "staged-guarded", now);
    sync_.setLocalDigest(snapshotFlowDigestOnce(), h64, guardRec_.active, true, hasBackup_,
                         static_cast<uint32_t>(guestSlot->size()), now);
    if (notify) notify("Host save staged safely (original saves read-only protected)",
                       "Host-Spielstand geschützt gestaged (Originale schreibgeschützt)", 1);
    return true;
}

bool StoryCoopController::activateStagedHostSave(const StoryBytes* guestSlot, uint32_t now, const NotifyFn& notify) {
    if (host_ || !cfg_.saveStaging) return false;
    if (!guestSlot || !validStorySlot(*guestSlot)) {
        if (notify) notify("No verified host story copy in RAM yet",
                           "Noch keine geprüfte Host-Story-Kopie im Speicher", 2);
        return false;
    }
    StorySlotParts parts{};
    if (!unpackStorySlot(*guestSlot, parts)) {
        if (notify) notify("Host story container failed integrity verification",
                           "Host-Story-Container hat die Integritätsprüfung nicht bestanden", 3);
        return false;
    }
    // Mandatory double-backup before preparing restart-staging swap (never risk guest's original saves!).
    if (!triggerSavesBackup("before-luzlink-coop-activate")) {
        if (notify) notify("Backup failed — host save activation aborted to protect your saves",
                           "Sicherung fehlgeschlagen — Aktivierung zum Schutz deiner Spielstände abgebrochen", 3);
        return false;
    }
    hasBackup_ = true;
    if (cfg_.autosaveLock && !guardRec_.active) engageSaveGuard();

    if (dataDir_.empty()) return false;
    const std::filesystem::path stageDir =
        std::filesystem::path(dataDir_) / L"staged-host-story" / widenUtf8(parts.slotName);
    std::error_code ec;
    std::filesystem::create_directories(stageDir, ec);
    if (ec) {
        if (notify) notify("Could not create staged host save folder",
                           "Ordner für Host-Spielstand konnte nicht angelegt werden", 3);
        return false;
    }

    auto writeBlob = [&](const std::filesystem::path& p, const StoryBytes& b) -> bool {
        std::ofstream f(p, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
        return f.good();
    };
    const StoryBytes blobsMarker{2, 0, 0, 0};
    if (!writeBlob(stageDir / L"manifest", parts.manifest) || !writeBlob(stageDir / L"0", parts.data) ||
        !writeBlob(stageDir / L"1", parts.header) || !writeBlob(stageDir / L"blobs", blobsMarker)) {
        if (notify) notify("Failed writing unpacked host story slot",
                           "Entpackter Host-Story-Slot konnte nicht geschrieben werden", 3);
        return false;
    }

    // Write atomic crash-safe sentinel so leaving or next startup restores the guest's untouched original saves.
    const std::string backupFolder = queryNewestBackupForReason("before-luzlink-coop-activate");
    const uint64_t h64 = hashPrefix64(parts.sha256);
    if (!activeSaveSentinelPath_.empty()) {
        WritePrivateProfileStringW(L"coop_save", L"active", L"1", activeSaveSentinelPath_.c_str());
        WritePrivateProfileStringW(L"coop_save", L"backup",
                                   widenUtf8(backupFolder.empty() ? "before-luzlink-coop-activate" : backupFolder).c_str(),
                                   activeSaveSentinelPath_.c_str());
        WritePrivateProfileStringW(L"coop_save", L"slot", widenUtf8(parts.slotName).c_str(),
                                   activeSaveSentinelPath_.c_str());
        WritePrivateProfileStringW(L"coop_save", L"dir", stageDir.wstring().c_str(), activeSaveSentinelPath_.c_str());
        wchar_t hb[32];
        swprintf_s(hb, L"%016llX", static_cast<unsigned long long>(h64));
        WritePrivateProfileStringW(L"coop_save", L"hash", hb, activeSaveSentinelPath_.c_str());
    }
    coopSaveActivated_ = true;
    activatedSlotName_ = parts.slotName;
    activatedBackupName_ = backupFolder;
    guardRec_.stagedPath = narrowUtf8(stageDir.wstring());
    guardRec_.stagedHashPrefix = h64;
    writeGuardFile();

    sync_.noteGuestSaveStaged(SaveStageState::Staged, h64, "activated-restart-ready", now);
    sync_.setLocalDigest(snapshotFlowDigestOnce(), h64, guardRec_.active, true, true,
                         static_cast<uint32_t>(guestSlot->size()), now);
    if (notify) notify("Host save unpacked & backed up (" + parts.slotName + "); original saves protected for auto-restore",
                       "Host-Stand entpackt & gesichert (" + parts.slotName + "); Originale für Auto-Rückkehr geschützt",
                       1);
    return true;
}

bool StoryCoopController::restoreSaveGuardAction(uint32_t now, const NotifyFn& notify) {
    if (host_) return false;
    releaseSaveGuard();
    bool restoreScheduled = false;
    bool restoreAttempted = false;
    if (coopSaveActivated_) {
        restoreAttempted = true;
        std::string target = activatedBackupName_;
        // Legacy sentinel files may have stored the raw reason string instead of the timestamped folder name.
        if (target.empty() || target == "before-luzlink-coop-activate") {
            target = queryNewestBackupForReason("before-luzlink-coop-activate");
        }
        using SavesRestoreFn = int (*)(const char*);
        if (!target.empty()) {
            if (HMODULE mod = GetModuleHandleW(L"LuzHook.dll")) {
                if (auto fn = reinterpret_cast<SavesRestoreFn>(GetProcAddress(mod, "savesRestore"))) {
                    restoreScheduled = (fn(target.c_str()) != 0);
                }
            }
        }
        if (!activeSaveSentinelPath_.empty()) {
            WritePrivateProfileStringW(L"coop_save", L"active", L"0", activeSaveSentinelPath_.c_str());
        }
        coopSaveActivated_ = false;
        activatedSlotName_.clear();
        activatedBackupName_.clear();
    }
    sync_.noteGuestSaveStaged(SaveStageState::Restored, 0, restoreScheduled ? "restored-scheduled" : "restored", now);
    if (notify) {
        if (restoreAttempted && !restoreScheduled) {
            notify("Write protection released, but automatic save restore backup was not found in mods\\Luz\\saves",
                   "Schreibschutz gelöst, aber das Sicherungs-Backup für die Rückkehr fehlte in mods\\Luz\\saves", 2);
        } else {
            notify("Original guest save & write protection restored cleanly",
                   "Original-Gast-Spielstand & Schreibschutz sauber wiederhergestellt", 1);
        }
    }
    return true;
}

// ---- S8.7 Cutscenes (ANIMSCENE + Curtain fallback) --------------------------------------------------------------

void StoryCoopController::startCurtain() {
    if (curtainActive_) return;
    curtainActive_ = true;
    if (nativeExists(kInitiateScreenFadeOut)) {
        CAM::_INITIATE_SCREEN_FADE_OUT(kCurtainFadeId, 350, 0, 0, 0, TRUE, 0, 0);
    }
}

void StoryCoopController::stopCurtain() {
    if (!curtainActive_) return;
    curtainActive_ = false;
    if (nativeExists(kRevokeScreenFadeOut)) {
        CAM::_REVOKE_SCREEN_FADE_OUT(kCurtainFadeId, 350, 0);
    }
}

void StoryCoopController::tryStartNativeCutscene(uint32_t sceneHash, uint32_t playbackListHash, uint32_t now) {
    bool nativeOk = false;
    if (sceneHash != 0 && nativeExists(kIsAnimSceneRegistered) && nativeExists(kCreateAnimScene) &&
        ecs::hasScriptThreadTable()) {
        if (ANIMSCENE::_IS_ANIM_SCENE_REGISTERED(static_cast<int>(sceneHash)) != FALSE) {
            const Any h = ANIMSCENE::CREATE_ANIM_SCENE(static_cast<int>(sceneHash), 0,
                                                       static_cast<int>(playbackListHash), FALSE, FALSE);
            nativeOk = (h != 0);
        }
    }
    sync_.reportGuestCutsceneMode(nativeOk, now);
    if (!nativeOk) startCurtain();
}

bool StoryCoopController::requestSkipCutscene(uint32_t now, const NotifyFn& notify) {
    const bool ok = sync_.requestSkipCutscene(now);
    if (!ok && notify) notify("No cutscene active", "Keine Zwischensequenz aktiv", 0);
    return ok;
}

bool StoryCoopController::toggleManualCutscene(uint32_t now, const NotifyFn& notify) {
    if (!host_) return false;
    const Entity me = activeLocalPed();
    const Vec3 pos = exists(me) ? posOf(me) : Vec3{};
    const float yawDeg = exists(me) ? ENTITY::GET_ENTITY_HEADING(me) * (180.f / kPi) : 0.f;
    if (sync_.stats(now).cutsceneMode == CutscenePlaybackMode::Idle) {
        return sync_.startManualCutscene(0, pos, yawDeg, "Story Cutscene", now);
    }
    (void)notify;
    return sync_.endManualCutscene(false, now);
}

// ---- S8.8 Mission Objective Blips & Checkpoints -----------------------------------------------------------------

void StoryCoopController::rememberObjectiveBlips() const {
    if (iniPath_.empty()) return;
    wchar_t b[128];
    swprintf_s(b, L"%lu:%d,%d,%d,%d", GetCurrentProcessId(), objBlips_[0], objBlips_[1], objBlips_[2], objBlips_[3]);
    WritePrivateProfileStringW(L"story", L"live_obj_blips", b, iniPath_.c_str());
}

void StoryCoopController::forgetStaleObjectiveBlips() {
    if (iniPath_.empty()) return;
    wchar_t b[128] = {};
    GetPrivateProfileStringW(L"story", L"live_obj_blips", L"", b, 128, iniPath_.c_str());
    unsigned long pid = 0;
    int h[4] = {};
    if (swscanf_s(b, L"%lu:%d,%d,%d,%d", &pid, &h[0], &h[1], &h[2], &h[3]) == 5 && pid == GetCurrentProcessId()) {
        for (int handle : h) {
            if (handle != 0 && blipExists(handle) && nativeExists(kRemoveBlip)) {
                alignas(16) uint64_t cell = static_cast<uint32_t>(handle);
                HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
            }
        }
    }
    rememberObjectiveBlips();
}

void StoryCoopController::removeAllObjectiveBlips() {
    bool any = false;
    for (int& handle : objBlips_) {
        if (handle != 0) {
            any = true;
            if (blipExists(handle) && nativeExists(kRemoveBlip)) {
                alignas(16) uint64_t cell = static_cast<uint32_t>(handle);
                HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
            }
            handle = 0;
        }
    }
    if (any) rememberObjectiveBlips();
}

void StoryCoopController::syncObjectiveBlips() {
    if (host_ || !cfg_.missionObjectives) {
        removeAllObjectiveBlips();
        return;
    }
    const auto& objs = sync_.activeObjectives();
    if (objs.empty()) {
        removeAllObjectiveBlips();
        return;
    }
    bool changed = false;
    for (size_t i = 0; i < kMaxMissionBlips; ++i) {
        if (i < objs.size()) {
            const auto& o = objs[i];
            if (!blipExists(objBlips_[i])) {
                if (nativeExists(kBlipAddForCoords)) {
                    const Hash style = o.styleHash != 0 ? o.styleHash : kObjectiveBlipStyle;
                    objBlips_[i] = lh::invoke<int>(kBlipAddForCoords, style, toGame(o.pos));
                    if (objBlips_[i] != 0 && nativeExists(kOverrideBlipColour) && ecs::hasScriptThreadTable()) {
                        const int col = o.colorHash != 0 ? static_cast<int>(o.colorHash) : kColorObjective;
                        lh::invoke<void>(kOverrideBlipColour, objBlips_[i], TRUE, col);
                    }
                    changed = true;
                }
            } else if (nativeExists(kSetBlipCoords)) {
                lh::invoke<BOOL>(kSetBlipCoords, objBlips_[i], toGame(o.pos));
            }
        } else if (objBlips_[i] != 0) {
            if (blipExists(objBlips_[i]) && nativeExists(kRemoveBlip)) {
                alignas(16) uint64_t cell = static_cast<uint32_t>(objBlips_[i]);
                HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
            }
            objBlips_[i] = 0;
            changed = true;
        }
    }
    if (changed) rememberObjectiveBlips();
}

void StoryCoopController::rememberMirroredWorldBlips() const {
    if (iniPath_.empty()) return;
    std::wstring line = std::to_wstring(GetCurrentProcessId()) + L":";
    bool first = true;
    for (const auto& mb : mirroredBlips_) {
        if (mb.localHandle == 0) continue;
        if (!first) line += L",";
        line += std::to_wstring(mb.localHandle);
        first = false;
    }
    WritePrivateProfileStringW(L"story", L"live_world_blips", line.c_str(), iniPath_.c_str());
}

void StoryCoopController::forgetStaleMirroredWorldBlips() {
    if (iniPath_.empty()) return;
    wchar_t b[512]{};
    GetPrivateProfileStringW(L"story", L"live_world_blips", L"", b, 512, iniPath_.c_str());
    const unsigned long pid = wcstoul(b, nullptr, 10);
    const wchar_t* colon = wcschr(b, L':');
    if (colon && pid == GetCurrentProcessId()) {
        const wchar_t* p = colon + 1;
        while (*p != L'\0') {
            wchar_t* end = nullptr;
            const long h = wcstol(p, &end, 10);
            if (end == p) break;
            if (h != 0 && blipExists(static_cast<int>(h)) && nativeExists(kRemoveBlip)) {
                alignas(16) uint64_t cell = static_cast<uint32_t>(h);
                HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
            }
            p = (*end == L',') ? (end + 1) : end;
        }
    }
    WritePrivateProfileStringW(L"story", L"live_world_blips",
                               (std::to_wstring(GetCurrentProcessId()) + L":").c_str(), iniPath_.c_str());
}

void StoryCoopController::removeAllMirroredWorldBlips() {
    bool any = false;
    for (auto& mb : mirroredBlips_) {
        if (mb.localHandle != 0) {
            any = true;
            if (blipExists(mb.localHandle) && nativeExists(kRemoveBlip)) {
                alignas(16) uint64_t cell = static_cast<uint32_t>(mb.localHandle);
                HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
            }
            mb.localHandle = 0;
        }
    }
    mirroredBlips_.clear();
    if (any) rememberMirroredWorldBlips();
}

void StoryCoopController::syncMirroredWorldBlips() {
    if (host_ || !cfg_.worldBlipsSync) {
        removeAllMirroredWorldBlips();
        return;
    }
    const auto& want = sync_.activeWorldBlips();
    if (want.empty()) {
        removeAllMirroredWorldBlips();
        return;
    }
    bool changed = false;
    // Remove blips no longer present on Host.
    for (size_t i = 0; i < mirroredBlips_.size();) {
        const uint32_t src = mirroredBlips_[i].sourceHandle;
        const bool keep = std::any_of(want.begin(), want.end(), [src](const WorldBlipEntry& e) {
            return e.sourceHandle == src;
        });
        if (!keep) {
            if (mirroredBlips_[i].localHandle != 0 && blipExists(mirroredBlips_[i].localHandle) &&
                nativeExists(kRemoveBlip)) {
                alignas(16) uint64_t cell = static_cast<uint32_t>(mirroredBlips_[i].localHandle);
                HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
                changed = true;
            }
            mirroredBlips_.erase(mirroredBlips_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }

    for (const auto& w : want) {
        auto it = std::find_if(mirroredBlips_.begin(), mirroredBlips_.end(), [&](const MirroredWorldBlip& m) {
            return m.sourceHandle == w.sourceHandle;
        });
        if (it != mirroredBlips_.end()) {
            if (!blipExists(it->localHandle)) it->localHandle = 0;
            const bool metaChanged = (it->spriteHash != w.spriteHash) || (it->styleHash != w.styleHash) ||
                                     (it->colorHash != w.colorHash) || (it->labelKeyHash != w.labelKeyHash);
            if (metaChanged && it->localHandle != 0 && nativeExists(kRemoveBlip)) {
                alignas(16) uint64_t cell = static_cast<uint32_t>(it->localHandle);
                HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
                it->localHandle = 0;
                changed = true;
            }
        } else {
            mirroredBlips_.push_back(MirroredWorldBlip{w.sourceHandle, 0, w.pos, w.spriteHash, w.styleHash,
                                                       w.colorHash, w.labelKeyHash});
            it = std::prev(mirroredBlips_.end());
        }

        if (it->localHandle == 0 && nativeExists(kBlipAddForCoords)) {
            const Hash style = (w.styleHash != 0 && ecs::isValidBlipStyleSafe(w.styleHash))
                                   ? w.styleHash
                                   : kObjectiveBlipStyle;
            const int h = lh::invoke<int>(kBlipAddForCoords, style, toGame(w.pos));
            if (h != 0) {
                if (w.spriteHash != 0 && ecs::isValidBlipSpriteSafe(w.spriteHash) && nativeExists(kSetBlipSprite)) {
                    HUD::SET_BLIP_SPRITE(h, w.spriteHash, TRUE);
                }
                if (w.colorHash != 0 && nativeExists(kOverrideBlipColour) && ecs::hasScriptThreadTable()) {
                    lh::invoke<void>(kOverrideBlipColour, h, TRUE, static_cast<int>(w.colorHash));
                }
                if (w.labelKeyHash != 0 && nativeExists(kSetBlipLabelKey)) {
                    _UNNAMED::_SET_BLIP_LABEL_KEY(h, static_cast<int>(w.labelKeyHash));
                }
                it->localHandle = h;
                it->pos = w.pos;
                it->spriteHash = w.spriteHash;
                it->styleHash = w.styleHash;
                it->colorHash = w.colorHash;
                it->labelKeyHash = w.labelKeyHash;
                changed = true;
            }
        } else if (it->localHandle != 0 && length(w.pos - it->pos) > 1.5f && nativeExists(kSetBlipCoords)) {
            lh::invoke<BOOL>(kSetBlipCoords, it->localHandle, toGame(w.pos));
            it->pos = w.pos;
        }
    }
    if (changed) rememberMirroredWorldBlips();
}

bool StoryCoopController::markObjectiveHere(uint32_t now, const NotifyFn& notify) {
    if (!host_) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    Vec3 p = posOf(me);
    if (nativeExists(kIsWaypointActive) && nativeExists(kGetWaypointCoords) && HUD::IS_WAYPOINT_ACTIVE() != FALSE) {
        p = fromGame(lh::invoke<Vector3>(kGetWaypointCoords));
    }
    MissionObjectiveBlip b;
    b.pos = p;
    b.radiusM = 12.f;
    b.colorHash = static_cast<uint32_t>(kColorObjective);
    b.styleHash = kObjectiveBlipStyle;
    b.flags = kObjBlipFlagPrimary | kObjBlipFlagRoute;
    manualObjectivesActive_ = true;
    sync_.setHostObjectives({b}, "Missionsziel des Hosts", now);
    if (notify) notify("Mission objective synced to partner", "Missionsziel an Partner übertragen", 1);
    return true;
}

bool StoryCoopController::triggerCheckpointHere(uint32_t now, const NotifyFn& notify) {
    if (!host_) return false;
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;
    const Vec3 p = posOf(me);
    const float h = ENTITY::GET_ENTITY_HEADING(me);
    (void)notify;
    return sync_.triggerCheckpointReset(p, h, CheckpointReason::Checkpoint, "Host-Checkpoint", now);
}

bool StoryCoopController::flyToPrimaryObjective(const FlyToFn& flyTo, const NotifyFn& notify) {
    Vec3 target{};
    if (!sync_.primaryObjectivePos(target)) {
        if (notify) notify("No active mission objective to fly to", "Kein aktives Missionsziel vorhanden", 0);
        return false;
    }
    if (!flyTo || !flyTo(target)) {
        if (notify) notify("Could not start SkyCam flight to objective",
                           "SkyCam-Flug zum Missionsziel nicht verfügbar", 2);
        return false;
    }
    if (notify) notify("Flying to host mission objective", "Flug zum Missionsziel des Hosts", 1);
    return true;
}

// ---- S8.9 Solo-Mission & Spectator Camera -----------------------------------------------------------------------

bool StoryCoopController::toggleSoloMission(uint32_t now, const NotifyFn& notify) {
    if (!host_) return false;
    (void)notify;
    const bool next = !sync_.stats(now).soloMissionActive;
    return sync_.setManualSoloMission(next, 1, next ? "Ein-Figuren-Mission" : "", now);
}

bool StoryCoopController::toggleSpectator(uint32_t now, const NotifyFn& notify) {
    if (host_) return false;
    (void)notify;
    const bool ok = sync_.toggleSpectatorMode(now);
    if (!sync_.isSpectating()) destroySpectatorCamera();
    return ok;
}

void StoryCoopController::updateSpectatorCamera(uint32_t now) {
    if (!sync_.isSpectating()) {
        destroySpectatorCamera();
        return;
    }
    const SpectateCamSample& cam = sync_.spectateCam();
    if (!cam.valid) return;

    const Entity me = activeLocalPed();
    if (exists(me) && !specPedHeld_) {
        ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
        ENTITY::SET_ENTITY_INVINCIBLE(me, TRUE);
        specPedHeld_ = true;
    }

    if (!specSmoothedInit_) {
        specSmoothedPos_ = cam.pos;
        specSmoothedRot_ = cam.rotRad;
        specSmoothedFov_ = cam.fov;
        specSmoothedInit_ = true;
        specLastTickMs_ = now;
    } else {
        const float dt = std::clamp(static_cast<float>(now - specLastTickMs_) * 0.001f, 0.001f, 0.1f);
        specLastTickMs_ = now;
        const float a = std::clamp(dt * 12.f, 0.10f, 1.f);
        specSmoothedPos_ = lerp(specSmoothedPos_, cam.pos, a);
        specSmoothedRot_.x += (cam.rotRad.x - specSmoothedRot_.x) * a;
        specSmoothedRot_.y += (cam.rotRad.y - specSmoothedRot_.y) * a;
        specSmoothedRot_.z = lerpAngle(specSmoothedRot_.z, cam.rotRad.z, a);
        specSmoothedFov_ += (cam.fov - specSmoothedFov_) * a;
    }

    if (specCam_ < 0) {
        if (!nativeExists(kCreateCameraWithParams) || !nativeExists(kSetCamActive) || !nativeExists(kRenderScriptCams))
            return;
        specCam_ = CAM::CREATE_CAMERA_WITH_PARAMS(kDefaultScriptedCam, toGame(specSmoothedPos_),
                                                  toGame(specSmoothedRot_), specSmoothedFov_, FALSE, 2);
        if (specCam_ >= 0) {
            CAM::SET_CAM_ACTIVE(specCam_, TRUE);
            CAM::RENDER_SCRIPT_CAMS(TRUE, TRUE, 450, TRUE, FALSE, 0);
        }
    } else {
        if (nativeExists(kSetCamCoord)) CAM::SET_CAM_COORD(specCam_, toGame(specSmoothedPos_), FALSE);
        if (nativeExists(kSetCamRot)) CAM::SET_CAM_ROT(specCam_, toGame(specSmoothedRot_), 2, FALSE);
        if (nativeExists(kSetCamFov)) CAM::SET_CAM_FOV(specCam_, specSmoothedFov_);
    }
}

void StoryCoopController::destroySpectatorCamera() {
    if (specCam_ >= 0) {
        if (nativeExists(kRenderScriptCams)) CAM::RENDER_SCRIPT_CAMS(FALSE, TRUE, 450, TRUE, FALSE, 0);
        if (nativeExists(kSetCamActive)) CAM::SET_CAM_ACTIVE(specCam_, FALSE);
        if (nativeExists(kDestroyCam)) CAM::DESTROY_CAM(specCam_, FALSE);
        specCam_ = -1;
    }
    if (specPedHeld_) {
        const Entity me = activeLocalPed();
        if (exists(me)) {
            ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
            ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
        }
        specPedHeld_ = false;
    }
    specSmoothedInit_ = false;
}

// ---- Wire intake & Main Tick ------------------------------------------------------------------------------------

bool StoryCoopController::onCutsceneEvent(const CutsceneEvent& ev, uint32_t now) {
    return sync_.onCutsceneEvent(ev, now);
}

bool StoryCoopController::onStoryCoopEvent(const StoryCoopEvent& ev, uint32_t now) {
    return sync_.onStoryCoopEvent(ev, now);
}

bool StoryCoopController::onStreamFrame(const StorySyncState& s, uint32_t now) {
    return sync_.onStreamFrame(s, now);
}

void StoryCoopController::tick(Link& link, const SharedWorld& shared, uint32_t now, bool connected, bool missionActive,
                               bool suspended, const FlyToFn& flyTo, const NotifyFn& notify,
                               const BlipExcludeContext& blipEx) {
    if (!connected || suspended) {
        if (!connected) {
            stopCurtain();
            destroySpectatorCamera();
        }
        return;
    }

    const Entity me = activeLocalPed();
    const bool meOk = exists(me);

    // 2 Hz low-overhead polling on Host (S8.4*, S8.7, S8.8, S8.9 detection).
    if (host_ && (nextPollAt_ == 0 || static_cast<int32_t>(now - nextPollAt_) >= 500)) {
        nextPollAt_ = now;
        const Vec3 myPos = meOk ? posOf(me) : Vec3{};
        const float myHeading = meOk ? ENTITY::GET_ENTITY_HEADING(me) : 0.f;

        // S8.7 Cutscene observation
        const bool cutPlaying = nativeExists(kIsCutscenePlaying) && ecs::hasScriptThreadTable() &&
                                ANIMSCENE::_IS_CUTSCENE_PLAYING() != FALSE;
        sync_.observeHostCutscene(cutPlaying, 0, 0, myPos, myHeading * (180.f / kPi), now);

        // S8.4* & S8.9 Secondary lead check (VI_GET_SECONDARY_PLAYER_PED)
        const auto& lf = localFrame();
        const Entity sec = lf.valid ? lf.secondaryPed : PLAYER::VI_GET_SECONDARY_PLAYER_PED();
        bool secPresent = false;
        if (exists(sec) && sec != me) {
            const Vec3 secPos = posOf(sec);
            const bool parked = (secPos.z > 2000.f) || (ENTITY::IS_ENTITY_VISIBLE(sec) == FALSE);
            secPresent = !parked;
            if (missionActive && secPresent && cfg_.companionHints && !cutPlaying) {
                CompanionTaskKind kind = CompanionTaskKind::Follow;
                std::string cue = "Bei der zweiten Hauptfigur bleiben";
                if (PED::IS_PED_IN_COMBAT(sec, Entity{}) != FALSE) {
                    kind = CompanionTaskKind::Combat;
                    cue = "Begleiter im Gefecht";
                } else if (PED::IS_PED_IN_ANY_VEHICLE(sec, FALSE, FALSE, FALSE) != FALSE) {
                    kind = CompanionTaskKind::EnterVehicle;
                    cue = "Begleiter im Fahrzeug";
                } else if (length(secPos - myPos) > 12.f) {
                    kind = CompanionTaskKind::MoveTo;
                    cue = "Begleiter-Position einnehmen";
                }
                sync_.updateHostCompanion(true, kind, secPos, shared.idOf(sec), cue, now);
            } else if (!missionActive) {
                sync_.updateHostCompanion(false, CompanionTaskKind::None, {}, 0, "", now);
            }
        }
        const bool otherAvailKnown = nativeExists(kIsOtherProtagonistAvailable);
        const bool otherAvailNow =
            otherAvailKnown && lh::invoke<BOOL>(kIsOtherProtagonistAvailable) != FALSE;
        if (!missionActive) {
            prevMissionActive_ = false;
            lastSecPresent_ = secPresent;
            lastOtherProtagAvail_ = otherAvailNow;
        } else if (!prevMissionActive_) {
            prevMissionActive_ = true;
            secWasPresentBeforeMission_ = lastSecPresent_;
            otherProtagAvailBeforeMission_ = lastOtherProtagAvail_;
        }
        const bool soloCand = shouldDetectAutoSoloMission(
            missionActive, cutPlaying, secPresent, secWasPresentBeforeMission_, otherAvailKnown,
            otherProtagAvailBeforeMission_, otherAvailNow);
        sync_.observeHostSoloMission(soloCand, missionActive ? 1u : 0u,
                                     "Zweite Hauptfigur in dieser Mission gesperrt", now);

        // S8.8 Auto objective + active World/Mission/Activity Blip discovery (lock-free CBlipPool scan)
        std::vector<MissionObjectiveBlip> poolObjectives;
        std::vector<WorldBlipEntry> poolWorldBlips;
        if (ecs::buildSupported() && nativeExists(kGetBlipCoords)) {
            std::vector<ecs::RawBlipEntry> rawBlips;
            if (ecs::scanActiveBlipsSafe(rawBlips, 96u)) {
                constexpr uint32_t kSynthPartnerLabel = 0x7A4C0010u;
                constexpr uint32_t kSynthPartnerWpLabel = 0x7A4C0011u;
                auto isOwnBlipHandle = [&](int32_t h) {
                    if (h == blipEx.partnerBlip || h == blipEx.partnerMarkerBlip) return true;
                    for (int oh : objBlips_) {
                        if (oh != 0 && h == oh) return true;
                    }
                    for (const auto& mb : mirroredBlips_) {
                        if (mb.localHandle != 0 && h == mb.localHandle) return true;
                    }
                    return false;
                };
                for (const auto& raw : rawBlips) {
                    if (isOwnBlipHandle(raw.handle)) continue;
                    if (raw.labelKeyHash == kSynthPartnerLabel || raw.labelKeyHash == kSynthPartnerWpLabel) continue;
                    const Vec3 bpos = fromGame(HUD::GET_BLIP_COORDS(raw.handle));
                    if (!std::isfinite(bpos.x) || !std::isfinite(bpos.y) || !std::isfinite(bpos.z) ||
                        std::fabs(bpos.x) > kWorldLimit || std::fabs(bpos.y) > kWorldLimit ||
                        std::fabs(bpos.z) > kWorldLimit ||
                        (std::fabs(bpos.x) < 0.1f && std::fabs(bpos.y) < 0.1f)) {
                        continue;
                    }
                    if (blipEx.haveLocalWp) {
                        const float dxw = bpos.x - blipEx.localWpPos.x;
                        const float dyw = bpos.y - blipEx.localWpPos.y;
                        if (dxw * dxw + dyw * dyw < 16.f) continue;
                    }
                    if (meOk && !raw.hasMods && raw.spriteHash == 0) {
                        const float dxm = bpos.x - myPos.x;
                        const float dym = bpos.y - myPos.y;
                        if (dxm * dxm + dym * dym < 16.f) continue;
                    }

                    const bool isObjectiveBlip =
                        missionActive && (raw.styleHash == kObjectiveBlipStyle || (raw.spriteHash == 0 && raw.hasMods));
                    if (isObjectiveBlip && !manualObjectivesActive_ && poolObjectives.size() < kMaxMissionBlips) {
                        MissionObjectiveBlip ob;
                        ob.pos = bpos;
                        ob.radiusM = 12.f;
                        ob.colorHash = static_cast<uint32_t>(kColorObjective);
                        ob.styleHash = kObjectiveBlipStyle;
                        ob.flags = kObjBlipFlagPrimary | kObjBlipFlagRoute;
                        poolObjectives.push_back(ob);
                        continue;
                    }
                    if ((raw.spriteHash != 0 || raw.labelKeyHash != 0 || raw.styleHash != 0) &&
                        poolWorldBlips.size() < kMaxWorldBlips) {
                        const bool dupNearby = std::any_of(poolWorldBlips.begin(), poolWorldBlips.end(), [&](const WorldBlipEntry& ex) {
                            const float dx = ex.pos.x - bpos.x;
                            const float dy = ex.pos.y - bpos.y;
                            return ex.spriteHash == raw.spriteHash && (dx * dx + dy * dy) < 6.25f;
                        });
                        if (dupNearby) continue;
                        WorldBlipEntry wb;
                        wb.sourceHandle = static_cast<uint32_t>(raw.handle);
                        wb.pos = bpos;
                        wb.spriteHash = raw.spriteHash;
                        wb.styleHash = raw.styleHash != 0 ? raw.styleHash : kObjectiveBlipStyle;
                        wb.colorHash = isObjectiveBlip ? static_cast<uint32_t>(kColorObjective) : 0u;
                        wb.labelKeyHash = raw.labelKeyHash;
                        wb.kind = isObjectiveBlip ? 1u : 0u;
                        poolWorldBlips.push_back(wb);
                    }
                }
            }
        }
        if (cfg_.worldBlipsSync) {
            sync_.setHostWorldBlips(poolWorldBlips, now);
        }

        // S8.8 Auto objective discovery (pool objectives first, fallback to Host waypoint while mission active)
        if (cfg_.missionObjectives && missionActive && !manualObjectivesActive_) {
            std::vector<MissionObjectiveBlip> blips = std::move(poolObjectives);
            if (blips.empty() && nativeExists(kIsWaypointActive) && nativeExists(kGetWaypointCoords) &&
                HUD::IS_WAYPOINT_ACTIVE() != FALSE) {
                MissionObjectiveBlip wp;
                wp.pos = fromGame(lh::invoke<Vector3>(kGetWaypointCoords));
                wp.radiusM = 12.f;
                wp.colorHash = static_cast<uint32_t>(kColorObjective);
                wp.styleHash = kObjectiveBlipStyle;
                wp.flags = kObjBlipFlagPrimary | kObjBlipFlagRoute;
                blips.push_back(wp);
            }
            if (!blips.empty()) {
                sync_.setHostObjectives(blips, "Missionsziel folgen", now);
            }
        } else if (!missionActive && !manualObjectivesActive_) {
            sync_.clearHostObjectives(now);
        }

        // S8.8 Checkpoint reset auto-detection (Host genuine teleport > 120 m & > 160 m/s, ignoring >2 s hitches)
        if (cfg_.missionObjectives && missionActive && meOk && havePrevHostPos_ && !cutPlaying) {
            if (shouldTriggerCheckpointTeleport(prevHostPos_, prevHostPosAtMs_, myPos, now)) {
                sync_.triggerCheckpointReset(myPos, myHeading, CheckpointReason::Checkpoint, "Missions-Checkpoint",
                                             now);
            }
        }
        if (meOk) {
            prevHostPos_ = myPos;
            prevHostPosAtMs_ = now;
            havePrevHostPos_ = true;
        }
    }

    // Real-time stream Msg::StorySync = 16 (StateKey 11): 0 B/s when idle, 20 Hz when Host camera needed.
    if (host_) {
        bool haveCam = false;
        Vec3 camPos{}, camRot{};
        float camFov = 55.f;
        if (sync_.hostShouldStreamCamera() && nativeExists(kGetGameplayCamCoord) && nativeExists(kGetGameplayCamRot)) {
            camPos = fromGame(CAM::GET_GAMEPLAY_CAM_COORD());
            camRot = fromGame(CAM::GET_GAMEPLAY_CAM_ROT(2));
            camFov = nativeExists(kGetGameplayCamFov) ? CAM::GET_GAMEPLAY_CAM_FOV() : 55.f;
            haveCam = true;
        }
        StorySyncState frame;
        if (sync_.buildStreamFrame(now, haveCam, camPos, camRot, camFov, frame)) {
            Writer w;
            encode(frame, w);
            link.send(w.bytes(), static_cast<uint8_t>(Channel::Self), kStorySyncStateKey);
        }
    }

    // Drain outgoing reliable events & local actions.
    const StoryCoopDrain d = sync_.tick(now);
    for (const auto& c : d.outgoingCutscenes) link.post(encodeEvent(c));
    for (const auto& e : d.outgoingEvents) link.post(encodeEvent(e));

    if (d.startNativeCutscene) {
        tryStartNativeCutscene(d.nativeCutsceneHash, d.nativePlaybackListHash, now);
    }
    if (d.startCurtainFade) startCurtain();
    if (d.stopCurtainFade) stopCurtain();
    if (d.haveCheckpointAction && !host_ && flyTo) {
        flyTo(d.checkpointAction.pos);
    }
    if (!d.noticeEn.empty() && notify) {
        notify(d.noticeEn, d.noticeDe, d.noticeTone);
    }

    // Maintain Guest blips & spectator camera.
    if (!host_) {
        syncObjectiveBlips();
        syncMirroredWorldBlips();
        updateSpectatorCamera(now);
    }
}

StoryCoopController::Info StoryCoopController::info(uint32_t now) const {
    Info out;
    out.config = cfg_;
    out.stats = sync_.stats(now);
    out.curtainActive = curtainActive_;
    out.spectatorCamCreated = specCam_ >= 0;
    out.lockedFileCount = static_cast<uint32_t>(guardRec_.lockedFiles.size());
    out.guardBackupName = guardRec_.backupName;
    out.coopSaveActivated = coopSaveActivated_;
    out.activatedSlotName = activatedSlotName_;
    return out;
}

}  // namespace luzlink::game
