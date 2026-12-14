#include "dialogue.h"
#include "gxt_hook.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace luzlink::game {
namespace {

// Offline-verified GTA VI 1.0.2.1 (Build 1794606036) natives (docs/research/dialoge.md).
constexpr uint64_t kIsAnyConversationPlaying = 0x6BB86CE0A5ECA795ull;  // AUDIO::_IS_ANY_CONVERSATION_PLAYING(BOOL) -> BOOL
constexpr uint64_t kIsAnySpeechPlaying = 0xA05C61368D6F8DCAull;        // AUDIO::IS_ANY_SPEECH_PLAYING(Entity) -> BOOL
constexpr uint64_t kIsScriptedSpeechPlaying = 0x338F7B0B33655E72ull;   // AUDIO::IS_SCRIPTED_SPEECH_PLAYING(Entity) -> BOOL
constexpr uint64_t kIsPedInConversation = 0xEE263907AB4E780Eull;       // AUDIO::_IS_PED_IN_ANY_CONVERSATION(Entity, BOOL) -> BOOL
constexpr uint64_t kGetPlayerMobilePhoneMode = 0xEE08AEB317290C94ull;  // MOBILE::_GET_PLAYER_MOBILE_PHONE_MODE(Entity) -> int

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }

bool readIniBool(const std::wstring& ini, const wchar_t* key, bool def) {
    return GetPrivateProfileIntW(L"story", key, def ? 1 : 0, ini.c_str()) != 0;
}

void writeIniBool(const std::wstring& ini, const wchar_t* key, bool val) {
    if (!ini.empty()) WritePrivateProfileStringW(L"story", key, val ? L"1" : L"0", ini.c_str());
}

uint32_t unfinalizeJoaat(uint32_t h) {
    h *= 0x3FFF8001u;
    h ^= (h >> 11);
    h ^= (h >> 22);
    h *= 0x38E38E39u;
    return h;
}

std::string cleanGxtSubtitle(const char* raw) {
    if (!raw || !raw[0]) return {};
    const char* s = raw;
    while (*s && std::isspace(static_cast<unsigned char>(*s))) ++s;
    size_t len = std::strlen(s);
    while (len > 0 && std::isspace(static_cast<unsigned char>(s[len - 1]))) --len;
    if (len < 4 || len > 220) return {};
    for (size_t i = 0; i < len; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x20 || s[i] == '_' || s[i] == '<' || s[i] == '>' || s[i] == '$' || s[i] == '~') return {};
    }
    return std::string(s, len);
}

std::string lookupSubtitleBySpeechCtx(uint32_t ctx) {
    if (ctx == 0) return {};
    if (const char* hit = GxtTextHook::lookupGxtHash(ctx)) {
        std::string clean = cleanGxtSubtitle(hit);
        if (!clean.empty()) return clean;
    }
    const uint32_t unfin = unfinalizeJoaat(ctx);
    if (unfin != 0 && unfin != ctx) {
        if (const char* hit = GxtTextHook::lookupGxtHash(unfin)) {
            std::string clean = cleanGxtSubtitle(hit);
            if (!clean.empty()) return clean;
        }
    }
    return {};
}

}  // namespace

// ---- Verified Engine Readers -----------------------------------------------------------------------------------

bool DialogueController::readAnyConversationPlaying() {
    return nativeExists(kIsAnyConversationPlaying) && lh::invoke<BOOL>(kIsAnyConversationPlaying, FALSE) != FALSE;
}

bool DialogueController::readPedInConversation(Entity ped) {
    if (!exists(ped)) return false;
    if (nativeExists(kIsPedInConversation) && lh::invoke<BOOL>(kIsPedInConversation, ped, FALSE) != FALSE) return true;
    return false;
}

bool DialogueController::readScriptedSpeechPlaying(Entity ped) {
    if (!exists(ped)) return false;
    if (nativeExists(kIsScriptedSpeechPlaying) && lh::invoke<BOOL>(kIsScriptedSpeechPlaying, ped) != FALSE)
        return true;
    if (nativeExists(kIsAnySpeechPlaying) && lh::invoke<BOOL>(kIsAnySpeechPlaying, ped) != FALSE) return true;
    return false;
}

uint8_t DialogueController::readPhoneMode(Entity ped) {
    if (!exists(ped) || !nativeExists(kGetPlayerMobilePhoneMode)) return 0;
    const int mode = lh::invoke<int>(kGetPlayerMobilePhoneMode, ped);
    if (mode <= 0) return 0;
    return static_cast<uint8_t>(std::min<int>(mode, static_cast<int>(kMaxPhoneModeValue)));
}

// ---- Lifecycle & INI Settings ----------------------------------------------------------------------------------

void DialogueController::load(const std::wstring& iniPath) {
    iniPath_ = iniPath;
    cfg_ = DialogueConfig{};
    cfg_.enabled = readIniBool(iniPath, L"dialogue", true);
    cfg_.subtitles = readIniBool(iniPath, L"subtitles", true);
    cfg_.phoneCalls = readIniBool(iniPath, L"phone_calls", true);
    cfg_.speechReplay = readIniBool(iniPath, L"dialogue_speech", true);
    cfg_.probe = readIniBool(iniPath, L"dialogue_probe", false);
    sync_.configure(cfg_);
}

void DialogueController::onConnected(bool host, uint32_t now) {
    host_ = host;
    sessionActive_ = true;
    nextPollAt_ = now;
    lastPhoneMode_ = 0;
    speechReplayed_ = 0;
    speechSilent_ = 0;
    recentSubHash_ = 0;
    recentSubAtMs_ = 0;
    recentSubConsumed_ = true;
    recentSubText_.clear();
    sync_.reset(host, now);
    sync_.configure(cfg_);
}

void DialogueController::onLeave(uint32_t now) {
    sessionActive_ = false;
    lastPhoneMode_ = 0;
    if (captureEnabled_) {
        GxtTextHook::setSubtitleCapture(false);
        captureEnabled_ = false;
    }
    recentSubHash_ = 0;
    recentSubAtMs_ = 0;
    recentSubConsumed_ = true;
    recentSubText_.clear();
    sync_.reset(host_, now);
    sync_.configure(cfg_);
}

void DialogueController::reset(bool host, uint32_t now) {
    host_ = host;
    sessionActive_ = false;
    lastPhoneMode_ = 0;
    if (captureEnabled_) {
        GxtTextHook::setSubtitleCapture(false);
        captureEnabled_ = false;
    }
    speechReplayed_ = 0;
    speechSilent_ = 0;
    recentSubHash_ = 0;
    recentSubAtMs_ = 0;
    recentSubConsumed_ = true;
    recentSubText_.clear();
    sync_.reset(host, now);
    sync_.configure(cfg_);
}

void DialogueController::setEnabled(bool on, const std::wstring& iniPath) {
    cfg_.enabled = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"dialogue", on);
}

void DialogueController::setSubtitles(bool on, const std::wstring& iniPath) {
    cfg_.subtitles = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"subtitles", on);
}

void DialogueController::setPhoneCalls(bool on, const std::wstring& iniPath) {
    cfg_.phoneCalls = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"phone_calls", on);
}

void DialogueController::setSpeechReplay(bool on, const std::wstring& iniPath) {
    cfg_.speechReplay = on;
    sync_.configure(cfg_);
    writeIniBool(iniPath, L"dialogue_speech", on);
}

// ---- F4 Test Action --------------------------------------------------------------------------------------------

bool DialogueController::sendTestLine(const std::string& localSpeaker, uint32_t now, const NotifyFn& notify) {
    if (!sessionActive_ || !cfg_.enabled) return false;
    static const char* const kSamples[] = {
        "Bleib am Seiteneingang, ich nehme die Kamera raus.",
        "Polizei blockiert die Hauptstrasse — wir nehmen die Gasse.",
        "Bin am Treffpunkt, Motor laeuft schon.",
    };
    const char* text = kSamples[testCounter_++ % 3];
    const Entity me = activeLocalPed();
    const uint32_t ctx = exists(me) ? lastSpeech(me) : 0;
    const std::string who = localSpeaker.empty() ? (host_ ? "Host" : "Gast") : localSpeaker;
    if (!sync_.sendLine(who, text, ctx, 5000, kDlgFlagScripted | kDlgFlagManualTest, now)) {
        if (notify) notify("Dialog-Ratenlimit aktiv — bitte kurz warten", true, 2);
        return false;
    }
    if (notify) notify("Test-Dialogzeile (S8.6) an Partner gesendet", true, 1);
    return true;
}

// ---- Wire Intake & 2 Hz Tick Loop (< 0.05 ms) ------------------------------------------------------------------

bool DialogueController::onEvent(const DialogueEvent& ev, uint32_t now, const NotifyFn& notify) {
    const bool ok = sync_.onEvent(ev, now);
    if (!ok) return false;
    if (notify) {
        if (ev.op == DialogueOp::PhoneCallStart) {
            notify((ev.speaker.empty() ? std::string("Partner") : ev.speaker) + " telefoniert", false, 0);
        }
    }
    return true;
}

void DialogueController::tick(Link& link, Entity puppet, const std::string& localSpeaker, uint32_t now, bool connected,
                              bool suspended, const NotifyFn& /*notify*/) {
    if (!cfg_.enabled) return;

    sync_.tick(now);

    const bool wantCapture = cfg_.enabled && cfg_.subtitles && !suspended;
    if (wantCapture != captureEnabled_) {
        GxtTextHook::setSubtitleCapture(wantCapture);
        captureEnabled_ = wantCapture;
    }
    if (wantCapture) {
        for (int i = 0; i < 8; ++i) {
            uint32_t h = 0;
            char buf[256] = {};
            if (!GxtTextHook::popRecentSubtitle(&h, buf, sizeof(buf))) break;
            std::string clean = cleanGxtSubtitle(buf);
            if (clean.empty()) continue;
            if (clean != recentSubText_ || timeDiff(now, recentSubAtMs_) >= 2500) {
                recentSubHash_ = h;
                recentSubAtMs_ = now;
                recentSubText_ = std::move(clean);
                recentSubConsumed_ = false;
            }
        }
    }

    if (!suspended && (nextPollAt_ == 0 || timeDiff(now, nextPollAt_) >= 0)) {
        nextPollAt_ = now + 500;  // 2 Hz max (< 0.05 ms)
        const Entity me = activeLocalPed();
        const bool anyConv = readAnyConversationPlaying();
        const bool pedConv = readPedInConversation(me);
        const bool scripted = readScriptedSpeechPlaying(me);
        const uint8_t phoneMode = readPhoneMode(me);
        lastPhoneMode_ = phoneMode;
        const bool anyDlg = anyConv || pedConv || scripted || phoneMode > 0;
        const uint32_t ctx = anyDlg && exists(me) ? lastSpeech(me) : 0;
        const uint32_t voiceHash = (ctx != 0 && exists(me)) ? activeVoice(me) : 0;
        std::string resolvedText = lookupSubtitleBySpeechCtx(ctx);
        if (resolvedText.empty() && anyDlg && !recentSubConsumed_ && !recentSubText_.empty() &&
            timeDiff(now, recentSubAtMs_) >= 0 && timeDiff(now, recentSubAtMs_) <= 2500) {
            resolvedText = recentSubText_;
            recentSubConsumed_ = true;
        }
        const std::string who = localSpeaker.empty() ? (host_ ? "Host" : "Gast") : localSpeaker;
        sync_.observeLocal(anyConv || pedConv, scripted, ctx, phoneMode, who, now, resolvedText, voiceHash);
    }

    // Local 3D speech replay on partner puppet + real localized subtitles when available.
    if (!suspended && cfg_.speechReplay) {
        for (const auto& req : sync_.drainSpeechReplays()) {
            if (req.speechContext != 0 && exists(puppet)) {
                if (speak(puppet, req.speechContext, req.voiceHash)) speechReplayed_++;
                else speechSilent_++;
            } else {
                speechSilent_++;
            }
        }
    } else {
        (void)sync_.drainSpeechReplays();
    }

    if (connected) {
        for (const auto& ev : sync_.drainOutgoing()) {
            link.post(encodeEvent(ev));
        }
    }
}

DialogueController::Info DialogueController::info() const {
    Info out{};
    out.config = cfg_;
    out.stats = sync_.stats();
    out.subtitle = sync_.activeSubtitle();
    out.peerPhone = sync_.peerPhone();
    out.localPhoneMode = lastPhoneMode_;
    out.speechReplayed = speechReplayed_;
    out.speechSilent = speechSilent_;
    return out;
}

}  // namespace luzlink::game
