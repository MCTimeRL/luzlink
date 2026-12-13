// LuzLink plugin (S13): lock-free background Discord RPC worker, Win32 Named Pipe IPC (\\.\pipe\discord-ipc-0..9),
// Ask-to-Join / Direct-Join bridge, and admin-free HKCU cold-start URI handler.
// STRICT RULE: ZERO game natives in this module — reads ONLY immutable std::shared_ptr<const View>!
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "luzlink/discord.h"
#include "view.h"

namespace luzlink {

struct DiscordViewState {
    DiscordConfig cfg;
    DiscordStats stats;
    std::vector<DiscordJoinRequest> pendingRequests;
};

class DiscordRpc {
public:
    DiscordRpc() = default;
    ~DiscordRpc();

    DiscordRpc(const DiscordRpc&) = delete;
    DiscordRpc& operator=(const DiscordRpc&) = delete;

    // Load [discord] from settings\LuzLink.ini and check HKCU URI registration status. Zero game natives.
    void load(const std::wstring& dir, const std::wstring& ini, bool german);

    // Start the dedicated background IPC worker thread (holds an HMODULE ref until clean exit, OV-15 safe).
    void start(Bridge* bridge);

    // Signal immediate shutdown (safe from onScriptGone / shutdownPlugin / DllMain): clears activity & exits worker.
    void stop();

    // Thread-safe snapshot for main.cpp -> View (O(1), zero pipe I/O, < 1 us).
    DiscordViewState state() const;

    // Settings updates from F4 / Cmd (persisted to LuzLink.ini [discord], wakes worker immediately).
    void setEnabled(bool on);
    void setAllowJoin(bool on);
    void setAutoAcceptFriends(bool on);
    void setShowCharacter(bool on);
    void setShowActivity(bool on);
    void setShowPartner(bool on);
    void setStatusDisplay(uint8_t mode);
    void setAppId(const std::string& appId);

    // Respond to a pending Ask-to-Join request (empty userId = oldest pending request).
    void respondJoinRequest(const std::string& userId, bool accept);

    // Admin-free HKCU\Software\Classes\discord-<appid> registration (S13.5).
    bool registerUriHandler(std::string& outMessage);
    bool unregisterUriHandler(std::string& outMessage);

    // Cold-start S13.5: reads & immediately deletes mods\Luz\LuzLink\pending-discord-join.txt if valid & <= 180 s old.
    static bool consumePendingJoinFile(const std::wstring& dir, std::string& outInviteCode);

private:
    struct PendingAction {
        std::string userId;
        bool accept = false;
    };

    static unsigned long __stdcall threadProc(void* param);
    void runWorker();
    void wake();
    bool checkUriRegistered(const std::string& appId) const;
    void saveIniBool(const wchar_t* key, bool v);
    void saveIniInt(const wchar_t* key, int v);
    void saveIniStr(const wchar_t* key, const std::string& v);

    std::wstring dir_, ini_, customPipe_;
    Bridge* bridge_ = nullptr;
    void* stopEvent_ = nullptr;
    void* wakeEvent_ = nullptr;
    void* selfModule_ = nullptr;
    std::atomic<bool> started_{false};
    std::atomic<bool> stop_{false};

    mutable std::mutex m_;
    DiscordConfig cfg_;
    DiscordStats stats_;
    std::vector<DiscordJoinRequest> pendingRequests_;
    std::vector<PendingAction> actions_;
    bool cfgDirty_ = false;
    bool uriRegistered_ = false;
    bool probeLog_ = false;
};

}  // namespace luzlink
