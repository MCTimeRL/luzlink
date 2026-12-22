#include "comms.h"

#include <windows.h>
#include <mmsystem.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <vector>

#include "gxt_hook.h"
#include "zh.h"

namespace luzlink::game {
namespace {

// Verified GTA VI 1.0.2.1 blip and waypoint natives (docs/research/blips.md).
constexpr uint64_t kBlipAddForCoords = 0x09692FFDAAB262ACull;
constexpr uint64_t kBlipAddForEntity = 0x2591839EDC08B3D0ull;
constexpr uint64_t kGetBlipFromEntity = 0x4292902F92D3BE57ull;
constexpr uint64_t kSetBlipCoords = 0x1DC2B631B0098B0Aull;
constexpr uint64_t kDoesBlipExist = 0xBF7F4C4E327D05E8ull;
constexpr uint64_t kRemoveBlip = 0xB8555AB50D3C3625ull;
constexpr uint64_t kBlipSetStyle = 0x67B53D6E12269B48ull;
constexpr uint64_t kBlipAddModifier = 0x40E921D099D2C9B5ull;
constexpr uint64_t kSetBlipSprite = 0xF812ADA38B08B2CDull;
constexpr uint64_t kSetBlipScale = 0x84D05DA82C78BBE9ull;
constexpr uint64_t kSetBlipLabelKey = 0xDDBB343E2839E45Eull;
constexpr uint64_t kOverrideColour = 0xB8122E322D15FD34ull;
constexpr uint64_t kIsWaypointActive = 0x3954A11BDFD4E440ull;
constexpr uint64_t kGetWaypointCoords = 0x3C0878C4D64CF2F8ull;
constexpr uint64_t kSetNewWaypoint = 0x43D5F41AED047FF0ull;
constexpr uint64_t kSetWaypointOff = 0xFDF2CBC60573BE17ull;
// Offline-verified GTA VI 1.0.2.1 shapetest natives (docs/research/comms-ping.md).
constexpr uint64_t kStartSyncLosProbe = 0x5CE1AA79C886F927ull;
constexpr uint64_t kGetShapeTestResult = 0xAEF704E212175383ull;

// Synthesises a tiny 16-bit 22050 Hz mono PCM WAV chime in memory once (zero engine native risk, zero blocking).
const std::vector<uint8_t>& pingChimeWav(bool danger) {
    static const auto makeWav = [](bool isDanger) {
        constexpr uint32_t kRate = 22050;
        const uint32_t samples = isDanger ? (kRate * 170) / 1000 : (kRate * 120) / 1000;
        const uint32_t dataBytes = samples * 2;
        std::vector<uint8_t> buf(44 + dataBytes, 0);
        auto put32 = [&](size_t off, uint32_t v) {
            buf[off] = static_cast<uint8_t>(v & 0xFF);
            buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
            buf[off + 2] = static_cast<uint8_t>((v >> 16) & 0xFF);
            buf[off + 3] = static_cast<uint8_t>((v >> 24) & 0xFF);
        };
        auto put16 = [&](size_t off, uint16_t v) {
            buf[off] = static_cast<uint8_t>(v & 0xFF);
            buf[off + 1] = static_cast<uint8_t>((v >> 8) & 0xFF);
        };
        std::memcpy(buf.data(), "RIFF", 4);
        put32(4, 36 + dataBytes);
        std::memcpy(buf.data() + 8, "WAVEfmt ", 8);
        put32(16, 16);
        put16(20, 1);  // PCM
        put16(22, 1);  // mono
        put32(24, kRate);
        put32(28, kRate * 2);
        put16(32, 2);
        put16(34, 16);
        std::memcpy(buf.data() + 36, "data", 4);
        put32(40, dataBytes);

        constexpr float kTwoPi = 6.2831853f;
        for (uint32_t i = 0; i < samples; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kRate);
            const float frac = static_cast<float>(i) / static_cast<float>(samples);
            float env = 0.f;
            float sig = 0.f;
            if (isDanger) {
                // Crisp double pulse (660 Hz -> 880 Hz).
                const float sub = frac < 0.45f ? (frac / 0.45f) : (frac > 0.55f ? (frac - 0.55f) / 0.45f : -1.f);
                if (sub >= 0.f) {
                    env = std::sin(3.1415926f * sub) * 0.24f;
                    const float f = frac < 0.5f ? 660.f : 880.f;
                    sig = std::sin(kTwoPi * f * t);
                }
            } else {
                // Soft rising two-tone ping (880 Hz -> 1175 Hz).
                env = std::sin(3.1415926f * frac) * (1.f - 0.35f * frac) * 0.22f;
                const float f = frac < 0.42f ? 880.f : 1174.66f;
                sig = std::sin(kTwoPi * f * t);
            }
            const int16_t pcm = static_cast<int16_t>(std::clamp(sig * env, -1.f, 1.f) * 32000.f);
            put16(44 + static_cast<size_t>(i) * 2, static_cast<uint16_t>(pcm));
        }
        return buf;
    };
    static const std::vector<uint8_t> kNormal = makeWav(false);
    static const std::vector<uint8_t> kDanger = makeWav(true);
    return danger ? kDanger : kNormal;
}

void playPingChime(bool danger) {
    const auto& wav = pingChimeWav(danger);
    PlaySoundW(reinterpret_cast<LPCWSTR>(wav.data()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

// OV-25 + Buddy/Player style verification (docs/research/blips.md):
// Verify candidate blip styles directly against GTA VI 1.0.2.1's sorted style table [base+0x999AA00] (stride 0x28,
// count = *(uint16_t*)(base+0x999AA08), verified from 0x013CAC80) before applying, so the blip is NEVER invisible!
constexpr uint32_t kBuild1021 = 1794606036u;
constexpr uintptr_t kRvaBlipStyleTable = 0x999AA00u;
constexpr uintptr_t kRvaBlipStyleCount = 0x999AA08u;
constexpr Hash kStyleBuddy = 0x811F9939u;        // blip_style_buddy (GTA VI built-in partner/buddy style, 0x27FE46E)
constexpr Hash kStyleObjective = 0x1857A152u;    // blip_style_objective (guaranteed fallback)
constexpr Hash kMarkerStyle = 0x1857A152u;       // partner waypoint marker
constexpr Hash kEntityKey = 0x4C5A4C4Bu;         // our key on the puppet (BLIP_ADD_FOR_ENTITY / GET_BLIP_FROM_ENTITY)
constexpr int kColourJason = 0x20D8288E;         // COLOR_BLUE
constexpr int kColourLucia = 0x142600A0;         // COLOR_ORANGE
constexpr uint32_t kSynthGxtPartnerBlip = 0x7A4C0010u;
constexpr uint32_t kSynthGxtPartnerWp = 0x7A4C0011u;
constexpr uint32_t kWaypointEveryMs = 250;

uint32_t joaatLowerComms(const char* s) {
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

bool blipStyleExistsSeh(uint32_t styleHash) {
    if (getGameVersion() != kBuild1021) return false;
    auto* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return false;
    __try {
        const uint16_t count = *reinterpret_cast<const uint16_t*>(base + kRvaBlipStyleCount);
        const uintptr_t arr = *reinterpret_cast<const uintptr_t*>(base + kRvaBlipStyleTable);
        if (count == 0 || count > 4096u || arr < 0x10000ull || arr >= 0x00007FFFFFFFFFFFull) return false;
        // Binary search matching 0x013CAC80 (0x28-byte entries sorted by uint32_t hash at +0).
        uint32_t lo = 0, hi = count;
        while (lo < hi) {
            const uint32_t mid = lo + (hi - lo) / 2u;
            const uint32_t key = *reinterpret_cast<const uint32_t*>(arr + static_cast<uintptr_t>(mid) * 0x28u);
            if (key < styleHash) lo = mid + 1u;
            else hi = mid;
        }
        if (lo < count) {
            const uint32_t key = *reinterpret_cast<const uint32_t*>(arr + static_cast<uintptr_t>(lo) * 0x28u);
            return key == styleHash;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    return false;
}

Hash resolvePartnerStyle() {
    static Hash cached = 0;
    if (cached != 0) return cached;
    const Hash candidates[] = {
        kStyleBuddy,
        joaatLowerComms("blip_style_mp_player"),
        joaatLowerComms("blip_style_player"),
        joaatLowerComms("blip_style_friendly"),
        joaatLowerComms("blip_style_companion"),
        kStyleObjective,
    };
    for (Hash h : candidates) {
        if (blipStyleExistsSeh(h)) {
            cached = h;
            char msg[128];
            std::snprintf(msg, sizeof(msg), "LuzLink: comms (S10): verified partner blip style 0x%08X in [0x999AA00]",
                          static_cast<unsigned>(cached));
            logLine(msg);
            return cached;
        }
    }
    cached = kStyleObjective;
    return cached;
}

bool exists(Entity e) { return e.valid() && ENTITY::DOES_ENTITY_EXIST(e) != FALSE; }
bool blipExists(int h) { return h != 0 && (!nativeExists(kDoesBlipExist) || HUD::DOES_BLIP_EXIST(h) != FALSE); }

int readIni(const std::wstring& ini, const wchar_t* section, const wchar_t* key, int def) {
    if (ini.empty()) return def;
    return static_cast<int>(GetPrivateProfileIntW(section, key, def, ini.c_str()));
}

}  // namespace

void PartnerComms::writeIni(const wchar_t* section, const wchar_t* key, int value) const {
    if (!ini_.empty()) WritePrivateProfileStringW(section, key, std::to_wstring(value).c_str(), ini_.c_str());
}

void PartnerComms::load(const std::wstring& iniPath) {
    ini_ = iniPath;
    cfg_.blip = readIni(ini_, L"comms", L"blip", 1) != 0;
    cfg_.blipEntity = readIni(ini_, L"comms", L"blip_entity", 1) != 0;
    cfg_.colour = readIni(ini_, L"comms", L"blip_colour", 1) != 0;
    {
        wchar_t spBuf[32] = {};
        if (!ini_.empty()) GetPrivateProfileStringW(L"comms", L"blip_sprite", L"0", spBuf, 32, ini_.c_str());
        cfg_.blipSprite = static_cast<uint32_t>(std::wcstoul(spBuf, nullptr, 0));
        const int scalePct = std::clamp(readIni(ini_, L"comms", L"blip_scale", 115), 50, 200);
        cfg_.blipScale = static_cast<float>(scalePct) / 100.f;
    }
    cfg_.waypoint = static_cast<WaypointMode>(std::clamp(readIni(ini_, L"comms", L"waypoint", 1), 0, 2));
    cfg_.chat = readIni(ini_, L"comms", L"chat", 1) != 0;
    cfg_.chatKey = std::clamp(readIni(ini_, L"comms", L"chat_key", 'Y'), 8, 254);
    cfg_.pings = readIni(ini_, L"comms", L"ping", 1) != 0;
    cfg_.pingSound = readIni(ini_, L"comms", L"ping_sound", 1) != 0;
    cfg_.pingKey = std::clamp(readIni(ini_, L"comms", L"ping_key", 'B'), 8, 254);
    cfg_.hud = readIni(ini_, L"hud", L"partner", 1) != 0;
    cfg_.edgeArrows = readIni(ini_, L"hud", L"edge_arrows", 1) != 0;
    forget();

    char line[224];
    std::snprintf(line, sizeof(line),
                  "LuzLink: comms (S10): blip=%d entity=%d colour=%d waypoint=%d chat=%d key=0x%02X "
                  "ping=%d sound=%d pkey=0x%02X hud=%d edge=%d",
                  cfg_.blip ? 1 : 0, cfg_.blipEntity ? 1 : 0, cfg_.colour ? 1 : 0, static_cast<int>(cfg_.waypoint),
                  cfg_.chat ? 1 : 0, cfg_.chatKey, cfg_.pings ? 1 : 0, cfg_.pingSound ? 1 : 0, cfg_.pingKey,
                  cfg_.hud ? 1 : 0, cfg_.edgeArrows ? 1 : 0);
    logLine(line);
}

void PartnerComms::setBlip(bool on) {
    cfg_.blip = on;
    writeIni(L"comms", L"blip", on ? 1 : 0);
}

void PartnerComms::setColour(bool on) {
    cfg_.colour = on;
    writeIni(L"comms", L"blip_colour", on ? 1 : 0);
    remove(entityBlip_);  // made anew on the next tick, with or without the colour
    remove(coordBlip_);
    remove(markerBlip_);
    remember();
}

void PartnerComms::setWaypointMode(int mode) {
    cfg_.waypoint = static_cast<WaypointMode>(std::clamp(mode, 0, 2));
    writeIni(L"comms", L"waypoint", static_cast<int>(cfg_.waypoint));
}

void PartnerComms::setChat(bool on) {
    cfg_.chat = on;
    writeIni(L"comms", L"chat", on ? 1 : 0);
}

void PartnerComms::setPings(bool on) {
    cfg_.pings = on;
    writeIni(L"comms", L"ping", on ? 1 : 0);
}

void PartnerComms::setPingSound(bool on) {
    cfg_.pingSound = on;
    writeIni(L"comms", L"ping_sound", on ? 1 : 0);
}

void PartnerComms::setHud(bool on) {
    cfg_.hud = on;
    writeIni(L"hud", L"partner", on ? 1 : 0);
}

void PartnerComms::setEdgeArrows(bool on) {
    cfg_.edgeArrows = on;
    writeIni(L"hud", L"edge_arrows", on ? 1 : 0);
}

void PartnerComms::remember() const {
    if (ini_.empty()) return;
    wchar_t b[96];
    swprintf_s(b, L"%lu:%d,%d,%d", GetCurrentProcessId(), entityBlip_, coordBlip_, markerBlip_);
    WritePrivateProfileStringW(L"comms", L"live_blips", b, ini_.c_str());
}

void PartnerComms::forget() {
    if (ini_.empty()) return;
    wchar_t b[96] = {};
    GetPrivateProfileStringW(L"comms", L"live_blips", L"", b, 96, ini_.c_str());
    unsigned long pid = 0;
    int h[3] = {};
    // Handles mean something only in the game process that made them.
    if (swscanf_s(b, L"%lu:%d,%d,%d", &pid, &h[0], &h[1], &h[2]) == 4 && pid == GetCurrentProcessId()) {
        for (int handle : h)
            if (handle != 0 && blipExists(handle)) remove(handle);
    }
    remember();
}

void PartnerComms::remove(int& handle) {
    if (handle != 0 && nativeExists(kRemoveBlip) && blipExists(handle)) {
        alignas(16) uint64_t cell = static_cast<uint32_t>(handle);  // REMOVE_BLIP takes a pointer to the handle cell
        HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));
    }
    handle = 0;
}

void PartnerComms::removeAll() {
    if (!entityBlip_ && !coordBlip_ && !markerBlip_) return;
    remove(entityBlip_);
    remove(coordBlip_);
    remove(markerBlip_);
    blipPuppet_ = {};
    verifyEntity_ = false;
    remember();
}

void PartnerComms::newPeer() {
    removeAll();
    channel_.newPeer();
    waypoint_.reset();
    planner_.reset();
    nextWaypointAt_ = coordRetryAt_ = 0;
    connected_ = havePos_ = false;
    distanceM_ = waypointDistanceM_ = -1.f;
    localPing_ = {};
    peerPing_ = {};
    localPingSender_.clear();
    peerPingSender_.clear();
    extPeerWpActive_ = false;
    extPeerWpPos_ = {};
}

void PartnerComms::reset() {
    newPeer();
    channel_.reset();
}

void PartnerComms::onEvent(const std::vector<uint8_t>& message, const std::string& peerName, uint32_t now,
                           const NotifyFn& notify) {
    CommsEvent e;
    if (!decodeEvent(message, e)) {
        channel_.noteBad();
        return;
    }
    const std::string who = peerName.empty() ? "partner" : peerName;
    if (!channel_.accept(e, who, now)) return;
    if (e.kind == CommsKind::Chat) {
        if (cfg_.chat && notify) notify(who + ": " + e.text, false, 0);
        return;
    }
    if (e.kind == CommsKind::Ping3D) {
        peerPingSender_ = who;
        if (cfg_.pings && cfg_.pingSound) playPingChime(e.pingKind == PingKind::Danger);
        return;
    }
    const bool german = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    const WaypointOrder order = waypoint_.onRemote(e, now);
    switch (order.action) {
    case WaypointAction::SetOwn:
        if (nativeExists(kSetNewWaypoint)) HUD::_SET_NEW_WAYPOINT_AT_COORD(order.pos.x, order.pos.y, order.pos.z, 0);
        if (notify) notify(who + (german ? " hat den Wegpunkt gesetzt" : " set the waypoint"), true, 0);
        break;
    case WaypointAction::ClearOwn:
        if (nativeExists(kSetWaypointOff)) HUD::SET_WAYPOINT_OFF();
        if (notify) notify(who + (german ? " hat den Wegpunkt entfernt" : " removed the waypoint"), true, 0);
        break;
    case WaypointAction::ShowMarker:
        if (notify) notify(who + (german ? " hat ein Ziel markiert" : " marked a destination"), true, 0);
        break;
    default: break;
    }
}

bool PartnerComms::say(Link& link, const std::string& text, const std::string& myName, uint32_t now,
                       const NotifyFn& notify) {
    const bool german = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    if (!cfg_.chat) return false;
    if (link.state() != Link::State::Connected) {
        if (notify) notify(german ? "Nachricht nicht gesendet: niemand verbunden" : "Not sent: nobody connected", true, 2);
        return false;
    }
    CommsEvent e;
    switch (channel_.say(text, myName.empty() ? (german ? "Ich" : "Me") : myName, now, e)) {
    case ChatResult::Ok:
        link.post(encodeEvent(e));
        return true;
    case ChatResult::TooFast:
        if (notify) notify(german ? "Nicht so schnell: Nachricht nicht gesendet" : "Too fast: message not sent", true, 2);
        return false;
    default: return false;
    }
}

bool PartnerComms::placePing(Link& link, const SharedWorld& shared, const std::string& myName, uint32_t now,
                             const NotifyFn& notify) {
    const bool german = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    if (!cfg_.pings) return false;
    if (link.state() != Link::State::Connected) {
        if (notify) notify(german ? "Ping nicht gesendet: niemand verbunden" : "Ping not sent: nobody connected", true, 2);
        return false;
    }
    const Entity me = activeLocalPed();
    if (!exists(me)) return false;

    const Vec3 cam = fromGame(CAM::GET_FINAL_RENDERED_CAM_COORD());
    Vec3 rot = fromGame(CAM::GET_FINAL_RENDERED_CAM_ROT(2));
    if (std::fabs(rot.x) > 6.3f || std::fabs(rot.z) > 6.3f) rot = rot * (kPi / 180.f);
    const float cp = std::cos(rot.x);
    const Vec3 dir{-std::sin(rot.z) * cp, std::cos(rot.z) * cp, std::sin(rot.x)};
    const Vec3 probeEnd = cam + dir * 200.f;

    Vec3 hitPos = cam + dir * 45.f;
    uint16_t targetNetId = 0;
    PingKind kind = PingKind::Location;

    // One-shot raycast on keypress only (docs/research/comms-ping.md: alignas(16) mandatory for vmovaps!).
    if (nativeExists(kStartSyncLosProbe) && nativeExists(kGetShapeTestResult)) {
        const int handle = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(
            toGame(cam), toGame(probeEnd), -1, me, 7);
        if (handle != 0) {
            alignas(16) int hit[4] = {};
            alignas(16) float endCoords[4] = {};
            alignas(16) float surfaceNormal[4] = {};
            alignas(16) Entity entityHit{};
            const Hash status = SHAPETEST::GET_SHAPE_TEST_RESULT(
                handle, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(endCoords),
                reinterpret_cast<uint64_t>(surfaceNormal), reinterpret_cast<uint64_t>(&entityHit), TRUE);
            if (status == 2 && hit[0] != 0) {
                const Vec3 candidate{endCoords[0], endCoords[1], endCoords[2]};
                if (std::isfinite(candidate.x) && std::isfinite(candidate.y) && std::isfinite(candidate.z) &&
                    std::fabs(candidate.x) <= kWorldLimit && std::fabs(candidate.y) <= kWorldLimit &&
                    std::fabs(candidate.z) <= kWorldLimit) {
                    hitPos = candidate;
                }
                if (entityHit.valid() && exists(entityHit)) {
                    const NetId nid = shared.idOf(entityHit);
                    if (nid != 0) {
                        targetNetId = nid;
                        kind = (ENTITY::IS_ENTITY_A_PED(entityHit) != FALSE &&
                                PED::IS_PED_IN_COMBAT(entityHit, me) != FALSE)
                                   ? PingKind::Danger
                                   : PingKind::Entity;
                    }
                }
            }
        }
    }

    CommsEvent ev;
    if (!channel_.placePing(hitPos, targetNetId, kind, now, ev)) {
        if (notify) notify(german ? "Ping-Limit erreicht — kurz warten" : "Ping rate limit — wait a moment", false, 2);
        return false;
    }
    const auto bytes = encodeEvent(ev);
    if (bytes.empty()) return false;
    link.post(bytes);
    localPingSender_ = myName.empty() ? (german ? "Ich" : "Me") : myName;
    if (cfg_.pingSound) playPingChime(ev.pingKind == PingKind::Danger);
    return true;
}

void PartnerComms::paintBlip(int handle) const {
    if (!cfg_.colour || !handle || peerLead_ == Lead::None) return;
    const int col = (peerLead_ == Lead::Jason) ? kColourJason : kColourLucia;
    if (nativeExists(kOverrideColour)) MAP::_BLIP_OVERRIDE_COLOUR(handle, TRUE, col);
    if (nativeExists(kBlipAddModifier)) MAP::BLIP_ADD_MODIFIER(handle, static_cast<Hash>(col));
}

void PartnerComms::styleBlip(int handle, Hash style, float scale, bool allowSprite, uint32_t labelGxtHash) const {
    if (!handle) return;
    if (nativeExists(kBlipSetStyle)) MAP::_BLIP_SET_STYLE(handle, style);
    // Only invoke SET_BLIP_SPRITE when a non-zero verified hash is configured: 0x13017A0 overwrites [rsi+0x20]
    // with nullptr on unknown hashes, which would hide the blip's built-in sprite.
    if (allowSprite && cfg_.blipSprite != 0 && nativeExists(kSetBlipSprite))
        HUD::SET_BLIP_SPRITE(handle, cfg_.blipSprite, TRUE);
    if (nativeExists(kSetBlipScale)) HUD::SET_BLIP_SCALE(handle, std::clamp(scale, 0.5f, 2.0f));
    if (labelGxtHash != 0 && nativeExists(kSetBlipLabelKey)) {
        _UNNAMED::_SET_BLIP_LABEL_KEY(handle, static_cast<int>(labelGxtHash));
    }
    paintBlip(handle);
}

void PartnerComms::updateBlipLabels(const CommsPeer& peer) {
    if (!peer.connected) return;
    if (!GxtTextHook::active()) GxtTextHook::init();
    if (!GxtTextHook::active()) return;

    const char* leadTxt = peer.lead == Lead::Jason ? "Jason" : peer.lead == Lead::Lucia ? "Lucia" : "";
    std::string blipLabel;
    if (leadTxt[0] && !peer.name.empty() && _stricmp(leadTxt, peer.name.c_str()) != 0) {
        blipLabel = std::string(leadTxt) + " (" + peer.name + ")";
    } else if (!peer.name.empty()) {
        blipLabel = peer.name;
    } else if (leadTxt[0]) {
        blipLabel = leadTxt;
    } else {
        blipLabel = (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN) ? "Mitspieler" : "Partner";
    }
    const bool de = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    const std::string wpLabel = (de ? "Wegpunkt · " : "Waypoint · ") + blipLabel;
    const std::string blipShown = zh::text(blipLabel);
    const std::string wpShown = zh::text(wpLabel);

    GxtTextHook::setHash(kSynthGxtPartnerBlip, blipShown.c_str());
    GxtTextHook::setHash(kSynthGxtPartnerWp, wpShown.c_str());
}

void PartnerComms::tickBlip(const CommsPeer& peer, Vec3 localPos, uint32_t now) {
    const bool shown = peer.puppetShown && exists(peer.puppet);
    BlipInput in;
    in.now = now;
    in.enabled = cfg_.blip;
    in.connected = peer.connected;
    // A nonzero id for the planner; the entity itself is compared below.
    in.puppet = shown ? (static_cast<uint32_t>(peer.puppet.a ^ peer.puppet.b) | 1u) : 0u;
    in.puppetShown = shown;
    in.farAway = peer.farZone;
    in.farEnabled = peer.farBlipWanted;
    in.havePos = peer.havePos;
    in.localPos = localPos;
    in.peerPos = peer.pos;
    if (!cfg_.blipEntity) planner_.noteEntityFailed();
    const BlipDecision d = planner_.plan(in);
    const int before[3] = {entityBlip_, coordBlip_, markerBlip_};

    const Hash partnerStyle = resolvePartnerStyle();
    updateBlipLabels(peer);
    if (paintedLead_ != peerLead_) {  // the lead changed (swap): colour & re-label what is there
        paintBlip(entityBlip_);
        paintBlip(coordBlip_);
        paintBlip(markerBlip_);
        if (nativeExists(kSetBlipLabelKey)) {
            if (entityBlip_) _UNNAMED::_SET_BLIP_LABEL_KEY(entityBlip_, static_cast<int>(kSynthGxtPartnerBlip));
            if (coordBlip_) _UNNAMED::_SET_BLIP_LABEL_KEY(coordBlip_, static_cast<int>(kSynthGxtPartnerBlip));
            if (markerBlip_) _UNNAMED::_SET_BLIP_LABEL_KEY(markerBlip_, static_cast<int>(kSynthGxtPartnerWp));
        }
        paintedLead_ = peerLead_;
    }

    // The new blip first, then the old one goes: no frame without a dot.
    if (d.mode == BlipMode::Entity) {
        if (entityBlip_ && (blipPuppet_ != peer.puppet || !blipExists(entityBlip_))) remove(entityBlip_);
        if (entityBlip_ && verifyEntity_) {  // one tick later: did the game attach it to the figure?
            verifyEntity_ = false;
            if (nativeExists(kGetBlipFromEntity) && HUD::GET_BLIP_FROM_ENTITY(peer.puppet, kEntityKey) == 0) {
                remove(entityBlip_);
                planner_.noteEntityFailed();
                logLine("LuzLink: comms (S10): the entity blip did not attach, coordinate blips from now on");
            }
        }
        if (!entityBlip_ && !planner_.entityFailed()) {
            if (nativeExists(kBlipAddForEntity))
                entityBlip_ = MAP::BLIP_ADD_FOR_ENTITY(partnerStyle, peer.puppet, kEntityKey, 0, Vector3{}, FALSE);
            if (!blipExists(entityBlip_)) {
                entityBlip_ = 0;
                planner_.noteEntityFailed();
                logLine("LuzLink: comms (S10): no entity blip, coordinate blips from now on");
            } else {
                blipPuppet_ = peer.puppet;
                verifyEntity_ = true;
                styleBlip(entityBlip_, partnerStyle, cfg_.blipScale, true, kSynthGxtPartnerBlip);
            }
        }
        if (entityBlip_) remove(coordBlip_);
    } else if (d.mode == BlipMode::Coord) {
        if (coordBlip_ && d.move) {
            if (!blipExists(coordBlip_)) coordBlip_ = 0;
            else if (nativeExists(kSetBlipCoords)) HUD::SET_BLIP_COORDS(coordBlip_, toGame(d.pos));
        }
        if (!coordBlip_ && static_cast<int32_t>(now - coordRetryAt_) >= 0 && nativeExists(kBlipAddForCoords)) {
            coordBlip_ = MAP::BLIP_ADD_FOR_COORDS(partnerStyle, toGame(d.pos));
            if (coordBlip_) styleBlip(coordBlip_, partnerStyle, cfg_.blipScale, true, kSynthGxtPartnerBlip);
            if (!coordBlip_) coordRetryAt_ = now + 2000;
        }
        if (coordBlip_) remove(entityBlip_);
    } else {
        remove(entityBlip_);
        remove(coordBlip_);
    }

    if (before[0] != entityBlip_ || before[1] != coordBlip_) {
        remember();
        if (logs_ < 40) {
            logs_++;
            char line[192];
            std::snprintf(line, sizeof(line),
                          "LuzLink: comms (S10): partner blip -> %s (entity %d, coord %d, style 0x%08X, scale %.2f, sprite 0x%08X, colour %d)",
                          entityBlip_ ? "figure" : coordBlip_ ? "coordinate" : "none", entityBlip_, coordBlip_,
                          static_cast<unsigned>(partnerStyle), cfg_.blipScale, static_cast<unsigned>(cfg_.blipSprite),
                          cfg_.colour ? 1 : 0);
            logLine(line);
        }
    }
}

void PartnerComms::tickWaypoint(Link& link, const CommsPeer& peer, Vec3 localPos, uint32_t now) {
    // S16.1: When independent dual waypoints are enabled, never overwrite the local player's own waypoint
    // on foot — render the partner's waypoint as a distinct coloured blip instead (S16.2 handles passenger adopt).
    const WaypointMode effectiveMode =
        (independentWp_ && cfg_.waypoint == WaypointMode::Adopt) ? WaypointMode::Marker : cfg_.waypoint;
    waypoint_.configure(effectiveMode, peer.host);
    if (!suppressWpEcho_ && static_cast<int32_t>(now - nextWaypointAt_) >= 0 && nativeExists(kIsWaypointActive) &&
        nativeExists(kGetWaypointCoords)) {
        nextWaypointAt_ = now + kWaypointEveryMs;
        WaypointSample s;
        s.active = HUD::IS_WAYPOINT_ACTIVE() != FALSE;
        if (s.active) s.pos = fromGame(MAP::_GET_WAYPOINT_COORDS());
        CommsEvent e;
        if (waypoint_.onLocal(s, localPos, now, e)) {
            channel_.stamp(e, now);
            const auto bytes = encodeEvent(e);
            if (!bytes.empty()) link.post(bytes);
        }
    }

    const bool havePeerWp = waypoint_.peerHasWaypoint() || extPeerWpActive_;
    const Vec3 at = extPeerWpActive_ ? extPeerWpPos_ : waypoint_.peerWaypoint().pos;
    const bool wanted = (waypoint_.mode() == WaypointMode::Marker ||
                         (independentWp_ && cfg_.waypoint != WaypointMode::Off)) &&
                        havePeerWp;
    const int before = markerBlip_;
    if (!wanted) {
        remove(markerBlip_);
    } else {
        if (markerBlip_ && !blipExists(markerBlip_)) markerBlip_ = 0;
        if (!markerBlip_ && nativeExists(kBlipAddForCoords)) {
            markerBlip_ = MAP::BLIP_ADD_FOR_COORDS(kMarkerStyle, toGame(at));
            markerPos_ = at;
            // Distinct scale (0.85) vs partner dot (1.15) so both dots are clearly distinguishable on map/minimap.
            if (markerBlip_) styleBlip(markerBlip_, kMarkerStyle, 0.85f, false, kSynthGxtPartnerWp);
        } else if (markerBlip_ && length(at - markerPos_) > 0.5f && nativeExists(kSetBlipCoords)) {
            HUD::SET_BLIP_COORDS(markerBlip_, toGame(at));
            markerPos_ = at;
        }
    }
    if (before != markerBlip_) remember();
}

void PartnerComms::tick(Link& link, const CommsPeer& peer, const SharedWorld& shared, uint32_t now) {
    peerLead_ = peer.lead;
    connected_ = peer.connected;
    channel_.tickPings(now);
    const Entity me = activeLocalPed();
    if (!peer.connected || !exists(me)) {
        removeAll();
        havePos_ = false;
        distanceM_ = waypointDistanceM_ = -1.f;
        localPing_ = {};
        peerPing_ = {};
        return;
    }
    const Vec3 localPos = fromGame(ENTITY::GET_ENTITY_COORDS(me, FALSE));
    tickBlip(peer, localPos, now);
    tickWaypoint(link, peer, localPos, now);

    havePos_ = peer.havePos;
    inVehicle_ = peer.inVehicle;
    far_ = peer.farZone;
    distanceM_ = havePos_ ? length(peer.pos - localPos) : -1.f;
    const bool havePeerWp = waypoint_.peerHasWaypoint() || extPeerWpActive_;
    const Vec3 peerWpPos = extPeerWpActive_ ? extPeerWpPos_ : waypoint_.peerWaypoint().pos;
    waypointDistanceM_ = havePeerWp ? lengthXY(peerWpPos - localPos) : -1.f;

    float camYaw = 0.f;
    const bool needYaw = havePos_ || channel_.localPing().active || channel_.peerPing().active;
    if (needYaw) {
        camYaw = CAM::GET_FINAL_RENDERED_CAM_ROT(2).z;
        if (std::fabs(camYaw) > 6.3f) camYaw *= kPi / 180.f;  // radians in this build, degrees guarded
    }
    if (havePos_) bearing_ = bearingTo(localPos, camYaw, peer.pos);

    auto resolvePing = [&](const ActivePing& src, const std::string& sender) -> ResolvedPing {
        ResolvedPing rp{};
        if (!src.active || !cfg_.pings) return rp;
        rp.active = true;
        rp.mine = src.mine;
        rp.kind = src.kind;
        rp.targetNetId = src.targetNetId;
        rp.worldPos = src.pos;
        if (src.targetNetId != 0) {
            const Entity ent = shared.entityOf(src.targetNetId);
            if (ent.valid() && exists(ent)) {
                rp.worldPos = fromGame(ENTITY::GET_ENTITY_COORDS(ent, FALSE));
                rp.worldPos.z += (ENTITY::IS_ENTITY_A_VEHICLE(ent) != FALSE) ? 1.35f : 1.15f;
            }
        }
        rp.distanceM = length(rp.worldPos - localPos);
        rp.bearing = bearingTo(localPos, camYaw, rp.worldPos);
        rp.ageMs = now - src.createdAtMs;
        rp.ttlMs = src.ttlMs;
        rp.sender = sender;
        return rp;
    };
    localPing_ = resolvePing(channel_.localPing(), localPingSender_);
    peerPing_ = resolvePing(channel_.peerPing(), peerPingSender_);
}

BlipMode PartnerComms::blipMode() const {
    return entityBlip_ ? BlipMode::Entity : coordBlip_ ? BlipMode::Coord : BlipMode::None;
}

PartnerComms::Info PartnerComms::info(uint32_t) const {
    Info i;
    i.config = cfg_;
    i.stats = channel_.stats();
    i.chat.assign(channel_.history().begin(), channel_.history().end());
    i.connected = connected_;
    i.havePos = havePos_;
    i.distanceM = distanceM_;
    i.bearing = bearing_;
    i.inVehicle = inVehicle_;
    i.farAway = far_;
    i.blip = blipMode();
    i.entityFailed = planner_.entityFailed();
    i.markerShown = markerBlip_ != 0;
    i.peerWaypoint = waypoint_.peerHasWaypoint() || extPeerWpActive_;
    i.waypointDistanceM = waypointDistanceM_;
    i.localPing = localPing_;
    i.peerPing = peerPing_;
    return i;
}

}  // namespace luzlink::game
