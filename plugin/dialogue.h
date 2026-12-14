// LuzLink plugin: S8.6 co-op story/mission dialogue, subtitle sync, phone-call banner & optional puppet speech replay.
// Script fiber only (< 0.05 ms @ 2 Hz polling). Uses offline-verified GTA VI 1.0.2.1 natives (docs/research/dialoge.md).
#pragma once
#include <cstdint>
#include <functional>
#include <string>

#include "game.h"
#include "luzlink/dialogue.h"
#include "luzlink/link.h"

namespace luzlink::game {

class DialogueController {
public:
    using NotifyFn = std::function<void(const std::string& text, bool popup, int tone)>;

    struct Info {
        DialogueConfig config;
        DialogueStats stats;
        ActiveSubtitle subtitle;
        PeerPhoneState peerPhone;
        uint8_t localPhoneMode = 0;
        uint32_t speechReplayed = 0;
        uint32_t speechSilent = 0;
    };

    void load(const std::wstring& iniPath);
    void onConnected(bool host, uint32_t now);
    void onLeave(uint32_t now);
    void reset(bool host, uint32_t now);

    const DialogueConfig& config() const { return cfg_; }
    void setEnabled(bool on, const std::wstring& iniPath);
    void setSubtitles(bool on, const std::wstring& iniPath);
    void setPhoneCalls(bool on, const std::wstring& iniPath);
    void setSpeechReplay(bool on, const std::wstring& iniPath);

    // F4 test trigger: sends a realistic subtitle line + speech hint to the partner.
    bool sendTestLine(const std::string& localSpeaker, uint32_t now, const NotifyFn& notify = {});

    bool onEvent(const DialogueEvent& ev, uint32_t now, const NotifyFn& notify = {});
    void tick(Link& link, Entity puppet, const std::string& localSpeaker, uint32_t now, bool connected, bool suspended,
              const NotifyFn& notify = {});

    Info info() const;

private:
    static bool readAnyConversationPlaying();
    static bool readPedInConversation(Entity ped);
    static bool readScriptedSpeechPlaying(Entity ped);
    static uint8_t readPhoneMode(Entity ped);

    bool captureEnabled_ = false;
    std::wstring iniPath_;
    DialogueConfig cfg_{};
    DialogueSync sync_{true};
    bool host_ = true;
    bool sessionActive_ = false;
    uint32_t nextPollAt_ = 0;
    uint8_t lastPhoneMode_ = 0;
    uint32_t testCounter_ = 0;
    uint32_t speechReplayed_ = 0;
    uint32_t speechSilent_ = 0;
    uint32_t recentSubHash_ = 0;
    uint32_t recentSubAtMs_ = 0;
    bool recentSubConsumed_ = true;
    std::string recentSubText_;
};

}  // namespace luzlink::game
