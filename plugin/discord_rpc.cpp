// LuzLink plugin (S13): lock-free background Discord RPC worker, Win32 Named Pipe IPC (\\.\pipe\discord-ipc-0..9),
// Ask-to-Join / Direct-Join bridge, and admin-free HKCU cold-start URI handler.
// ZERO game natives in this file — only Win32 IPC, Registry (HKCU), INI, View snapshot & luzui notify().
#include "discord_rpc.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "luzlink/discord_pipe.h"
#include "natives.h"
#include "notify.h"

namespace luzlink {

namespace {

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string iniStr(const std::wstring& ini, const wchar_t* key, const wchar_t* def) {
    wchar_t buf[512] = {};
    GetPrivateProfileStringW(L"discord", key, def, buf, 512, ini.c_str());
    return wideToUtf8(buf);
}

DiscordVehKind mapVehKind(VehicleKind k) {
    switch (k) {
    case VehicleKind::Bike:
    case VehicleKind::Bicycle:
    case VehicleKind::Quad: return DiscordVehKind::Bike;
    case VehicleKind::Boat:
    case VehicleKind::Jetski: return DiscordVehKind::Boat;
    case VehicleKind::Heli: return DiscordVehKind::Heli;
    case VehicleKind::Plane: return DiscordVehKind::Plane;
    default: return DiscordVehKind::Car;
    }
}

DiscordSnapshot snapshotFromView(const View& v, int64_t sessionStartUnixSec) {
    DiscordSnapshot s;
    s.inSession = v.session;
    s.isGuest = v.guest;
    s.connected = v.session && (v.state == 2);
    s.waiting = v.session && (v.state == 1);
    s.peerPaused = v.peerPaused;
    s.partnerFar = v.partnerFar || (v.partnerDistanceM > 320.f);
    s.partnerDistanceM = v.partnerDistanceM;
    s.myRole = v.myRole;
    s.peerRole = v.peerRole;
    s.peerName = v.peerName;
    s.inviteCode = v.meet.code;
    s.sessionSalt = !v.code.empty() ? v.code : v.meet.code;
    s.startUnixSec = sessionStartUnixSec;

    s.localDowned = (v.downedLocalPhase == DownedPhase::Downed);
    s.localBeingRevived = (v.downedLocalPhase == DownedPhase::BeingRevived);
    s.peerDowned = (v.downedPeerPhase == DownedPhase::Downed || v.downedPeerPhase == DownedPhase::BeingRevived);
    s.revivingPeer = v.downedRevivingPeer;

    s.inCutscene = (v.storyCoopStats.cutsceneMode != CutscenePlaybackMode::Idle) || v.storyCoopCurtain;
    s.inMission = (v.missionStats.phase != MissionPhase::Idle);
    s.inRobbery = (v.robStats.phase == RobberyPhase::Threatened || v.robStats.phase == RobberyPhase::Emptying ||
                   v.robStats.phase == RobberyPhase::LootReady || v.robStats.phase == RobberyPhase::Escaping);
    s.wantedStars = std::max(v.wantedStats.authStars, v.wantedStats.localStars);

    s.sameVehicle = v.vehSameVehicle;
    s.driveBy = v.vehSameVehicle && (v.gunMode != AimMode::Off);
    if (v.vehInSharedCar || v.vehSameVehicle) {
        s.vehKind = mapVehKind(v.vehDetailStats.activeKind);
    }

    s.inWorkshop = v.shopStats.localInWorkshop;
    s.inSafehouse = v.shopStats.localInSafehouse;
    s.inShop = v.shopStats.localInShop;
    s.inSideActivity = v.presenceStats.localActivity.active;
    s.inInterior = v.presenceStats.localInterior.inside;
    return s;
}

bool writeTextFileUtf8(const std::wstring& path, const std::string& content) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) return false;
    const size_t written = std::fwrite(content.data(), 1, content.size(), f);
    std::fclose(f);
    return written == content.size();
}

std::string buildLauncherPs1(const std::wstring& dir, const std::string& customLaunchCmd) {
    const std::string dirUtf8 = wideToUtf8(dir);
    std::string ps;
    ps += "# LuzLink S13.5 Discord cold-start URI handler (auto-generated, zero admin rights)\n";
    ps += "param([string]$Uri = '')\n";
    ps += "$ErrorActionPreference = 'SilentlyContinue'\n";
    ps += "$dir = '" + dirUtf8 + "'\n";
    ps += "if ($Uri -match 'LZ-[A-Z0-9-]{8,}') {\n";
    ps += "  $code = $Matches[0]\n";
    ps += "  $ts = [int64][DateTimeOffset]::UtcNow.ToUnixTimeSeconds()\n";
    ps += "  New-Item -ItemType Directory -Force -Path $dir | Out-Null\n";
    ps += "  [IO.File]::WriteAllText((Join-Path $dir 'pending-discord-join.txt'), \"code=$code`nts=$ts`nsource=discord-uri`n\")\n";
    ps += "}\n";
    ps += "if (Get-Process -Name 'game_scarlett_master' -ErrorAction SilentlyContinue) { exit 0 }\n";
    if (!customLaunchCmd.empty()) {
        ps += "Start-Process -FilePath 'cmd.exe' -ArgumentList '/c " + customLaunchCmd + "'\n";
    } else {
        ps += "$candidates = @(\n";
        ps += "  (Join-Path $env:LOCALAPPDATA 'AmericasLauncher\\AmericasLauncher.exe'),\n";
        ps += "  'D:\\Games\\Grand Theft Auto VI\\AmericasLauncher.exe'\n";
        ps += ")\n";
        ps += "foreach ($exe in $candidates) {\n";
        ps += "  if (Test-Path $exe) { Start-Process -FilePath $exe; exit 0 }\n";
        ps += "}\n";
    }
    return ps;
}

}  // namespace

DiscordRpc::~DiscordRpc() {
    stop();
    if (stopEvent_) {
        CloseHandle(static_cast<HANDLE>(stopEvent_));
        stopEvent_ = nullptr;
    }
    if (wakeEvent_) {
        CloseHandle(static_cast<HANDLE>(wakeEvent_));
        wakeEvent_ = nullptr;
    }
}

void DiscordRpc::load(const std::wstring& dir, const std::wstring& ini, bool german) {
    dir_ = dir;
    ini_ = ini;
    CreateDirectoryW(dir_.c_str(), nullptr);

    DiscordConfig c;
    c.enabled = GetPrivateProfileIntW(L"discord", L"enabled", 1, ini_.c_str()) != 0;
    c.allowJoin = GetPrivateProfileIntW(L"discord", L"allow_join", 1, ini_.c_str()) != 0;
    c.autoAcceptFriends = GetPrivateProfileIntW(L"discord", L"auto_accept_friends", 0, ini_.c_str()) != 0;
    c.launchCmd = iniStr(ini_, L"launch_cmd", L"");
    c.showCharacter = GetPrivateProfileIntW(L"discord", L"show_character", 1, ini_.c_str()) != 0;
    c.showActivity = GetPrivateProfileIntW(L"discord", L"show_activity", 1, ini_.c_str()) != 0;
    c.showPartner = GetPrivateProfileIntW(L"discord", L"show_partner", 0, ini_.c_str()) != 0;
    c.statusDisplay = static_cast<uint8_t>(std::clamp<int>(GetPrivateProfileIntW(L"discord", L"status_display", 0, ini_.c_str()), 0, 2));
    c.appId = iniStr(ini_, L"app_id", utf8ToWide(kDefaultDiscordAppId).c_str());
    if (!isValidDiscordAppId(c.appId)) c.appId = kDefaultDiscordAppId;
    c.german = german;

    const std::string pipeOverride = iniStr(ini_, L"pipe", L"");
    customPipe_ = utf8ToWide(pipeOverride);
    probeLog_ = GetPrivateProfileIntW(L"discord", L"probe", 0, ini_.c_str()) != 0;

    const bool uriOk = checkUriRegistered(effectiveDiscordAppId(c));
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_ = c;
        cfgDirty_ = true;
        uriRegistered_ = uriOk;
        stats_.enabled = c.enabled;
        stats_.allowJoin = c.allowJoin;
        stats_.uriRegistered = uriOk;
    }
}

void DiscordRpc::start(Bridge* bridge) {
    if (started_.exchange(true, std::memory_order_acq_rel)) return;
    bridge_ = bridge;
    stop_.store(false, std::memory_order_release);
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    wakeEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&DiscordRpc::threadProc),
                            &self)) {
        started_.store(false, std::memory_order_release);
        return;
    }
    selfModule_ = self;
    HANDLE th = CreateThread(nullptr, 0, &DiscordRpc::threadProc, this, 0, nullptr);
    if (th) {
        CloseHandle(th);
    } else {
        selfModule_ = nullptr;
        started_.store(false, std::memory_order_release);
        FreeLibrary(self);
    }
}

void DiscordRpc::stop() {
    stop_.store(true, std::memory_order_release);
    if (stopEvent_) SetEvent(static_cast<HANDLE>(stopEvent_));
    if (wakeEvent_) SetEvent(static_cast<HANDLE>(wakeEvent_));
}

void DiscordRpc::wake() {
    if (wakeEvent_) SetEvent(static_cast<HANDLE>(wakeEvent_));
}

DiscordViewState DiscordRpc::state() const {
    std::lock_guard<std::mutex> l(m_);
    DiscordViewState out;
    out.cfg = cfg_;
    out.stats = stats_;
    out.stats.uriRegistered = uriRegistered_;
    out.pendingRequests = pendingRequests_;
    return out;
}

void DiscordRpc::saveIniBool(const wchar_t* key, bool v) {
    if (!ini_.empty()) WritePrivateProfileStringW(L"discord", key, v ? L"1" : L"0", ini_.c_str());
}

void DiscordRpc::saveIniInt(const wchar_t* key, int v) {
    if (!ini_.empty()) WritePrivateProfileStringW(L"discord", key, std::to_wstring(v).c_str(), ini_.c_str());
}

void DiscordRpc::saveIniStr(const wchar_t* key, const std::string& v) {
    if (!ini_.empty()) WritePrivateProfileStringW(L"discord", key, utf8ToWide(v).c_str(), ini_.c_str());
}

void DiscordRpc::setEnabled(bool on) {
    saveIniBool(L"enabled", on);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.enabled = on;
        cfgDirty_ = true;
    }
    wake();
}

void DiscordRpc::setAllowJoin(bool on) {
    saveIniBool(L"allow_join", on);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.allowJoin = on;
        cfgDirty_ = true;
    }
    wake();
}

void DiscordRpc::setAutoAcceptFriends(bool on) {
    saveIniBool(L"auto_accept_friends", on);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.autoAcceptFriends = on;
        cfgDirty_ = true;
    }
    wake();
}

void DiscordRpc::setShowCharacter(bool on) {
    saveIniBool(L"show_character", on);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.showCharacter = on;
        cfgDirty_ = true;
    }
    wake();
}

void DiscordRpc::setShowActivity(bool on) {
    saveIniBool(L"show_activity", on);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.showActivity = on;
        cfgDirty_ = true;
    }
    wake();
}

void DiscordRpc::setShowPartner(bool on) {
    saveIniBool(L"show_partner", on);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.showPartner = on;
        cfgDirty_ = true;
    }
    wake();
}

void DiscordRpc::setStatusDisplay(uint8_t mode) {
    const uint8_t clamped = std::min<uint8_t>(mode, 2u);
    saveIniInt(L"status_display", clamped);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.statusDisplay = clamped;
        cfgDirty_ = true;
    }
    wake();
}

void DiscordRpc::setAppId(const std::string& appId) {
    if (!isValidDiscordAppId(appId)) return;
    saveIniStr(L"app_id", appId);
    const bool uriOk = checkUriRegistered(appId);
    {
        std::lock_guard<std::mutex> l(m_);
        cfg_.appId = appId;
        cfgDirty_ = true;
        uriRegistered_ = uriOk;
    }
    wake();
}

void DiscordRpc::respondJoinRequest(const std::string& userId, bool accept) {
    {
        std::lock_guard<std::mutex> l(m_);
        if (actions_.size() < 16) actions_.push_back(PendingAction{userId, accept});
    }
    wake();
}

bool DiscordRpc::checkUriRegistered(const std::string& appId) const {
    if (!isValidDiscordAppId(appId)) return false;
    const std::wstring keyPath = L"Software\\Classes\\discord-" + utf8ToWide(appId) + L"\\shell\\open\\command";
    HKEY hk = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, KEY_READ, &hk) != ERROR_SUCCESS) return false;
    RegCloseKey(hk);
    return true;
}

bool DiscordRpc::registerUriHandler(std::string& outMessage) {
    DiscordConfig c;
    {
        std::lock_guard<std::mutex> l(m_);
        c = cfg_;
    }
    const std::string appId = effectiveDiscordAppId(c);
    const std::wstring scriptPath = dir_ + L"\\discord-launch.ps1";
    CreateDirectoryW(dir_.c_str(), nullptr);
    if (!writeTextFileUtf8(scriptPath, buildLauncherPs1(dir_, c.launchCmd))) {
        outMessage = c.german ? "Konnte discord-launch.ps1 nicht schreiben." : "Failed to write discord-launch.ps1.";
        return false;
    }

    const std::wstring baseKey = L"Software\\Classes\\discord-" + utf8ToWide(appId);
    const std::wstring cmdKey = baseKey + L"\\shell\\open\\command";
    HKEY hkBase = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, baseKey.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &hkBase, nullptr) !=
        ERROR_SUCCESS) {
        outMessage = c.german ? "HKCU-Registrierung fehlgeschlagen." : "HKCU registry write failed.";
        return false;
    }
    const std::wstring desc = L"URL:Run game " + utf8ToWide(appId) + L" protocol";
    RegSetValueExW(hkBase, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(desc.c_str()),
                   static_cast<DWORD>((desc.size() + 1) * sizeof(wchar_t)));
    const wchar_t empty[] = L"";
    RegSetValueExW(hkBase, L"URL Protocol", 0, REG_SZ, reinterpret_cast<const BYTE*>(empty), sizeof(empty));
    RegCloseKey(hkBase);

    HKEY hkCmd = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, cmdKey.c_str(), 0, nullptr, 0, KEY_WRITE, nullptr, &hkCmd, nullptr) !=
        ERROR_SUCCESS) {
        outMessage = c.german ? "HKCU-Befehlsschlüssel fehlgeschlagen." : "HKCU command key write failed.";
        return false;
    }
    const std::wstring cmd = L"\"powershell.exe\" -NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -File \"" +
                             scriptPath + L"\" \"%1\"";
    RegSetValueExW(hkCmd, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                   static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hkCmd);

    {
        std::lock_guard<std::mutex> l(m_);
        uriRegistered_ = true;
    }
    outMessage = c.german ? ("Discord-URI discord-" + appId + ":// unter HKCU registriert (ohne Admin).")
                          : ("Registered discord-" + appId + ":// under HKCU (no admin required).");
    return true;
}

bool DiscordRpc::unregisterUriHandler(std::string& outMessage) {
    DiscordConfig c;
    {
        std::lock_guard<std::mutex> l(m_);
        c = cfg_;
    }
    const std::string appId = effectiveDiscordAppId(c);
    const std::wstring baseKey = L"Software\\Classes\\discord-" + utf8ToWide(appId);
    const LONG rc = RegDeleteTreeW(HKEY_CURRENT_USER, baseKey.c_str());
    {
        std::lock_guard<std::mutex> l(m_);
        uriRegistered_ = false;
    }
    if (rc == ERROR_SUCCESS || rc == ERROR_FILE_NOT_FOUND) {
        outMessage = c.german ? ("Discord-URI discord-" + appId + ":// entfernt.")
                              : ("Removed discord-" + appId + ":// URI handler.");
        return true;
    }
    outMessage = c.german ? "Konnte Discord-URI nicht entfernen." : "Failed to remove Discord URI handler.";
    return false;
}

bool DiscordRpc::consumePendingJoinFile(const std::wstring& dir, std::string& outInviteCode) {
    outInviteCode.clear();
    const std::wstring path = dir + L"\\pending-discord-join.txt";
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    char buf[2048] = {};
    const size_t n = std::fread(buf, 1, sizeof(buf) - 1, f);
    std::fclose(f);
    // Delete immediately so stale codes never replay on later launches.
    DeleteFileW(path.c_str());
    if (n == 0) return false;
    return parsePendingDiscordJoin(std::string(buf, n), static_cast<int64_t>(_time64(nullptr)), outInviteCode);
}

unsigned long __stdcall DiscordRpc::threadProc(void* param) {
    auto* self = static_cast<DiscordRpc*>(param);
    HMODULE mod = static_cast<HMODULE>(self->selfModule_);
    self->runWorker();
    if (mod) FreeLibraryAndExitThread(mod, 0);
    return 0;
}

void DiscordRpc::runWorker() {
    DiscordController ctrl;
    DiscordPipe pipe;
    const uint32_t pid = static_cast<uint32_t>(GetCurrentProcessId());
    int64_t sessionStartUnixSec = static_cast<int64_t>(_time64(nullptr));
    bool wasInSession = false;
    int lastLoggedPipe = -1;
    std::string activeAppId;

    {
        std::lock_guard<std::mutex> l(m_);
        ctrl.configure(cfg_);
        activeAppId = effectiveDiscordAppId(cfg_);
        cfgDirty_ = false;
    }

    HANDLE handles[2] = {static_cast<HANDLE>(stopEvent_), static_cast<HANDLE>(wakeEvent_)};

    while (!stop_.load(std::memory_order_acquire)) {
        const uint32_t nowMs = static_cast<uint32_t>(GetTickCount64());

        // 1. Apply pending config & UI join-request responses.
        std::vector<PendingAction> pendingActions;
        bool reconnectForAppId = false;
        {
            std::lock_guard<std::mutex> l(m_);
            if (cfgDirty_) {
                const std::string newAppId = effectiveDiscordAppId(cfg_);
                if (newAppId != activeAppId) {
                    activeAppId = newAppId;
                    reconnectForAppId = true;
                }
                ctrl.configure(cfg_);
                cfgDirty_ = false;
            }
            pendingActions.swap(actions_);
        }
        if (reconnectForAppId && pipe.isOpen()) {
            ctrl.requestClear(pid);
            for (const auto& f : ctrl.takeOutbound()) (void)pipe.writeFrame(f.op, f.json);
            pipe.close();
            ctrl.onPipeDisconnected(nowMs);
        }
        for (const auto& a : pendingActions) {
            ctrl.respondJoinRequest(a.userId, a.accept);
        }

        // 2. Connect or reconnect to Discord IPC pipe (15 s backoff if Discord is closed).
        if (!pipe.isOpen() && ctrl.shouldReconnect(nowMs)) {
            int pipeIdx = -1;
            if (pipe.connect(customPipe_, pipeIdx)) {
                ctrl.onPipeConnected(pipeIdx, nowMs);
                // OV-23: log initial connection & pipe changes, avoid 30 s reconnect spam unless [discord] probe=1.
                if (pipeIdx != lastLoggedPipe || probeLog_) {
                    lastLoggedPipe = pipeIdx;
                    char logBuf[128];
                    std::snprintf(logBuf, sizeof(logBuf), "LuzLink: Discord RPC connected on IPC pipe %d", pipeIdx);
                    logLine(logBuf);
                }
            } else {
                ctrl.onPipeDisconnected(nowMs);
            }
        }

        // 3. Drain inbound frames without blocking.
        if (pipe.isOpen()) {
            for (int i = 0; i < 16 && pipe.isOpen(); ++i) {
                DiscordOp inOp = DiscordOp::Frame;
                std::string inJson;
                bool broken = false;
                if (pipe.pollFrame(inOp, inJson, broken)) {
                    ctrl.onInboundFrame(inOp, inJson, nowMs);
                } else {
                    if (broken) ctrl.onPipeDisconnected(nowMs);
                    break;
                }
            }
        }

        // 4. Snapshot immutable View (zero game natives!) and tick DiscordController.
        if (bridge_) {
            const std::shared_ptr<const View> v = bridge_->view();
            if (v) {
                if (v->session != wasInSession) {
                    wasInSession = v->session;
                    sessionStartUnixSec = static_cast<int64_t>(_time64(nullptr));
                }
                const DiscordSnapshot snap = snapshotFromView(*v, sessionStartUnixSec);
                ctrl.tick(snap, pid, nowMs);
            }
        }

        // 5. Flush outbound IPC frames.
        if (pipe.isOpen()) {
            for (const auto& f : ctrl.takeOutbound()) {
                if (!pipe.writeFrame(f.op, f.json)) {
                    ctrl.onPipeDisconnected(nowMs);
                    break;
                }
            }
        } else {
            (void)ctrl.takeOutbound();
        }

        // 6. Deliver validated ACTIVITY_JOIN codes to Ghost via Bridge + toasts via luzui notify().
        if (bridge_) {
            for (const auto& code : ctrl.takeAutoJoins()) {
                logLine("LuzLink: Discord ACTIVITY_JOIN accepted -> queuing S1.10 join");
                bridge_->push(Command{Cmd::Join, code, 0});
            }
        } else {
            (void)ctrl.takeAutoJoins();
        }
        for (const auto& n : ctrl.takeNotices()) {
            notify(n.text, n.tone, true);
        }

        // 7. Publish lightweight stats + pending requests for View/F4/Diag.
        {
            std::lock_guard<std::mutex> l(m_);
            stats_ = ctrl.stats();
            stats_.uriRegistered = uriRegistered_;
            pendingRequests_ = ctrl.pendingRequests();
        }

        // Wait up to 100 ms or wake immediately on stop/UI action (OV-15 hot-reload responsive).
        const DWORD waitRes = WaitForMultipleObjects(2, handles, FALSE, 100);
        if (waitRes == WAIT_OBJECT_0) break;
    }

    // Clean exit: clear Discord activity immediately and close pipe.
    if (pipe.isOpen()) {
        ctrl.requestClear(pid);
        for (const auto& f : ctrl.takeOutbound()) (void)pipe.writeFrame(f.op, f.json);
        pipe.close();
    }
}

}  // namespace luzlink
