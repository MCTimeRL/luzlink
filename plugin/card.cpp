#include "card.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "zh.h"
#include "luzlink/invite.h"
#include "luzlink/simnet.h"
#include "luzlink/viewport.h"
#include "ui/feed.h"
#include "ui/style.h"
#include "viewport_proj.h"

namespace luzlink {

using namespace luz::ui;

namespace {

constexpr wchar_t kVersion[] = L"0.19.2";

unsigned long long writeTime(const std::wstring& file) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &d)) return 0;
    return (static_cast<unsigned long long>(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime;
}

bool openClipboardRetry() {
    for (int i = 0; i < 10; ++i) {
        if (OpenClipboard(nullptr)) return true;
        Sleep(2);
    }
    return false;
}

bool isInvisibleFormatChar(wchar_t c) {
    return (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || c == 0x2060 || c == 0xFEFF;
}

// The printable ASCII of the clipboard, spaces only with SPACES.
std::string clipboardText(bool spaces = false, size_t max = 64) {
    std::string out;
    if (!openClipboardRetry()) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* w = static_cast<const wchar_t*>(GlobalLock(h))) {
            for (; *w && out.size() < max; w++) {
                if (isInvisibleFormatChar(*w)) continue;
                if (*w > 32 && *w < 127) out.push_back(static_cast<char>(*w));
                else if (spaces && !out.empty() && out.back() != ' ') out.push_back(' ');
            }
            GlobalUnlock(h);
        }
    } else if (HANDLE h = GetClipboardData(CF_TEXT)) {
        if (const auto* s = static_cast<const char*>(GlobalLock(h))) {
            for (; *s && out.size() < max; s++) {
                const unsigned char uc = static_cast<unsigned char>(*s);
                if (uc > 32 && uc < 127) out.push_back(*s);
                else if (spaces && !out.empty() && out.back() != ' ') out.push_back(' ');
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

bool copyText(const std::string& s) {
    if (!openClipboardRetry()) return false;
    EmptyClipboard();
    const std::wstring w = wide(s);
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    bool ok = false;
    if (h) {
        if (void* p = GlobalLock(h)) {
            memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(h);
            ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
        }
        if (!ok) GlobalFree(h);
    }
    CloseClipboard();
    return ok;
}

bool addressChar(wchar_t c) {
    return (c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'.' ||
           c == L':' || c == L'-' || c == L'_' || c == L' ' || c == L'[' || c == L']';
}

// Extracts the first clean address/host/code token (stripping surrounding chat text) for Join/Reply paste.
std::string sanitizeAddressPaste(const std::string& clip, size_t max) {
    size_t i = 0;
    while (i < clip.size() && clip[i] == ' ') ++i;
    std::string out;
    for (; i < clip.size() && out.size() < max; ++i) {
        const char c = clip[i];
        if (c == ' ') {
            if (!out.empty()) break;
            continue;
        }
        if (addressChar(static_cast<wchar_t>(static_cast<unsigned char>(c)))) out.push_back(c);
    }
    return out;
}

// Fast non-blocking check whether a pasted string looks like an IPv4 / IPv6 / host:port address.
bool looksLikeIpTarget(const std::string& s) {
    if (s.size() < 7 || s.size() > 64) return false;
    if (s.front() == '[' && s.find(']') != std::string::npos && s.find(':') != std::string::npos) return true;
    int dots = 0, colons = 0, digits = 0;
    for (unsigned char c : s) {
        if (c >= '0' && c <= '9') ++digits;
        else if (c == '.') ++dots;
        else if (c == ':') ++colons;
        else if (!((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return (dots == 3 && digits >= 4) || colons >= 2;
}

// A code is long: its start is enough to recognise it.
std::wstring shortCode(const std::string& code) {
    return wide(code.size() > 20 ? code.substr(0, 17) : code) + (code.size() > 20 ? L"…" : L"");
}

std::wstring fmt(const wchar_t* f, double v) {
    wchar_t b[64];
    swprintf_s(b, f, v);
    return b;
}

std::wstring rate(uint32_t bps, bool de) {
    std::wstring s = bps < 1000 ? std::to_wstring(bps) + L" B/s" : fmt(L"%.1f kB/s", bps / 1000.0);
    if (de) std::replace(s.begin(), s.end(), L'.', L',');
    return s;
}

std::wstring fmtVitalsDetail(const VitalsState& v, bool detailed, bool de) {
    std::wstring out;
    if (v.dead()) {
        out = de ? L"Leben 0/" + std::to_wstring(v.healthMax) + L" (Tot)"
                 : L"Health 0/" + std::to_wstring(v.healthMax) + L" (Down)";
    } else {
        out = (de ? L"Leben " : L"Health ") + std::to_wstring(v.health) + L"/" + std::to_wstring(v.healthMax) + L" (" +
              std::to_wstring(v.healthPct()) + L" %)";
    }
    if (detailed) {
        if (v.hasArmourSlot() || v.hasArmour()) {
            out += (de ? L"  ·  Rüstung " : L"  ·  Armour ") + std::to_wstring(v.armour) + L"/" +
                   std::to_wstring(v.armourMax) + L" (" + std::to_wstring(v.armourPct()) + L" %)";
        } else {
            out += de ? L"  ·  Rüstung –" : L"  ·  Armour –";
        }
        if (v.staminaMax > 0) {
            std::wstring st = fmt(L"%.1f", staminaToFloat(v.stamina)) + L"/" + fmt(L"%.1f", staminaToFloat(v.staminaMax));
            if (de) std::replace(st.begin(), st.end(), L'.', L',');
            out += (de ? L"  ·  Ausdauer " : L"  ·  Stamina ") + st + L" (" + std::to_wstring(v.staminaPct()) + L" %)";
        }
        if (v.invincible()) out += de ? L"  ·  Unverwundbar" : L"  ·  Invincible";
    }
    return out;
}

}  // namespace

Card::Card(std::wstring home, Bridge* bridge) : home_(std::move(home)), bridge_(bridge) {
    zh_ = zh::on();
    de_ = !zh_ && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
    // Every text the card draws through the kit goes through the Chinese table.
    luz::ui::setTranslator(&zh::wide);
}

std::wstring Card::tr(const wchar_t* en, const wchar_t* de) const {
    if (zh_) {
        if (const wchar_t* z = zh::wide(en)) return z;
        return en;
    }
    return de_ ? de : en;
}

void Card::toggle() {
    {
        std::lock_guard<std::mutex> l(keysLock_);
        keys_.clear();
    }
    chatWant_.store(false, std::memory_order_release);
    chatResetPending_.store(true, std::memory_order_release);
    bridge_->chatOpen.store(false, std::memory_order_release);
    bool prev = want_.load(std::memory_order_acquire);
    while (!want_.compare_exchange_weak(prev, !prev, std::memory_order_acq_rel)) {
    }
    bridge_->open.store(!prev, std::memory_order_release);
    wake();
}

void Card::key(uint32_t vk, wchar_t ch, bool ctrl, bool shift) {
    std::lock_guard<std::mutex> l(keysLock_);
    if (keys_.size() < 64) keys_.push_back({vk, ch, ctrl, shift});
}

bool Card::active() {
    return want_.load(std::memory_order_acquire) ||
           amount_.load(std::memory_order_relaxed) > 0.f ||
           hud_.load(std::memory_order_acquire) ||
           hudShown_.load(std::memory_order_relaxed) > 0.f ||
           fxActive_.load(std::memory_order_acquire) ||
           chatWant_.load(std::memory_order_acquire) ||
           phoneUiActive_.load(std::memory_order_acquire);
}

void Card::onStop() {
    want_.store(false, std::memory_order_release);
    hud_.store(false, std::memory_order_release);
    fxActive_.store(false, std::memory_order_release);
    chatWant_.store(false, std::memory_order_release);
    phoneUiActive_.store(false, std::memory_order_release);
    if (bridge_) {
        bridge_->open.store(false, std::memory_order_release);
        bridge_->chatOpen.store(false, std::memory_order_release);
        bridge_->chatReady.store(false, std::memory_order_release);
        bridge_->phoneAppOpen.store(false, std::memory_order_release);
        bridge_->phoneDockActive.store(false, std::memory_order_release);
        bridge_->buckMePromptActive.store(false, std::memory_order_release);
    }
}

// ---- Rows -------------------------------------------------------------------------------------------------------

std::vector<Card::Row> Card::rows() const {
    std::vector<Row> r;
    const bool connected = view_->state == 2;
    auto add = [&](K k, std::wstring label, std::wstring help) { r.push_back({k, std::move(label), std::move(help)}); };
    if (tab_ == 0) {
        // S13.4: incoming Discord Ask-to-Join requests appear right at the top for 1-click accept/decline.
        for (const auto& req : view_->discordJoinRequests) {
            const std::string who = req.displayName().empty() ? req.userId : req.displayName();
            Row acc{K::DiscordAcceptReq,
                    tr(L"Discord join request: accept ", L"Discord-Anfrage annehmen: ") + wide(who),
                    tr(L"Sends SEND_ACTIVITY_JOIN_INVITE over Discord IPC so this friend joins automatically with your LZ-... invite code.",
                       L"Sendet SEND_ACTIVITY_JOIN_INVITE über Discord-IPC, damit dieser Freund automatisch per LZ-…-Code beitritt."),
                    req.userId, ""};
            Row dec{K::DiscordDeclineReq,
                    tr(L"Discord join request: decline ", L"Discord-Anfrage ablehnen: ") + wide(who),
                    tr(L"Sends CLOSE_ACTIVITY_REQUEST over Discord IPC and declines this join request.",
                       L"Sendet CLOSE_ACTIVITY_REQUEST über Discord-IPC und lehnt diese Beitrittsanfrage ab."),
                    req.userId, ""};
            r.push_back(std::move(acc));
            r.push_back(std::move(dec));
        }
        if (!view_->session && view_->preflight.gateOpen) {
            const auto& pf = view_->preflight;
            add(K::Header, tr(L"Before your first connection", L"Vor dem ersten Verbinden"), L"");
            add(K::PreflightSaveNotice, tr(L"Save game first (recommended)", L"Spielstand vorher speichern (empfohlen)"),
                tr(L"Please save your game manually before connecting to co-op so crashes or unexpected story-state "
                   L"changes can never cost your progress. You can also create a 1-click LuzHook backup below.",
                   L"Bitte speichere dein Spiel vor dem Koop-Start manuell, damit Abstürze oder unerwartete "
                   L"Veränderungen am Spielstand niemals deinen Fortschritt kosten. Unten kannst du zusätzlich "
                   L"ein 1-Klick-Backup anlegen."));
            add(K::PreflightQuickSave, tr(L"Save in-game now", L"Jetzt im Spiel speichern"),
                tr(L"Attempts an immediate in-game quicksave via _QUEUE_SAVEGAME_OPERATION(0). If the game currently "
                   L"forbids saving (e.g. during a mission), save manually via pause menu or use 1-click backup.",
                   L"Versucht ein sofortiges Schnellspeichern im Spiel (_QUEUE_SAVEGAME_OPERATION(0)). Falls das "
                   L"Spiel gerade nicht speichern darf (z. B. Mission), bitte manuell im Pausenmenü speichern oder "
                   L"1-Klick-Backup nutzen."));
            add(K::PreflightBackup, tr(L"1-click save backup (LuzHook)", L"1-Klick-Spielstand-Backup (LuzHook)"),
                tr(L"Copies your entire GTA VI save folder into mods\\Luz\\backups right now (zero impact on running "
                   L"gameplay).",
                   L"Sichert deinen gesamten GTA-VI-Spielstand-Ordner sofort unter mods\\Luz\\backups (ohne das "
                   L"laufende Spiel zu unterbrechen)."));
            add(K::StoryAutosaveLock, tr(L"Autosave write-protect (H10)", L"Autosave-Schreibschutz (H10)"),
                tr(L"Optional extra protection: locks your local save files read-only while connected so GTA VI "
                   L"cannot silently overwrite your solo save.",
                   L"Optionaler Extraschutz: schützt deine lokalen Spielstände während der Sitzung vor ungewolltem "
                   L"Autosave-Überschreiben."));
            add(K::PreflightSwitchStatus, tr(L"Jason/Lucia switch (story)", L"Jason/Lucia-Wechsel (Story)"),
                tr(L"Co-op is officially ready once both players have unlocked switching between Jason and Lucia in "
                   L"story mode. Before that, you can opt into the experimental unlock below (automatic backup + "
                   L"safe spawned partner ped).",
                   L"Koop ist regulär erst verfügbar, sobald beide Spieler das Wechseln zwischen Jason und Lucia im "
                   L"Storymodus freigeschaltet haben. Davor kannst du unten den experimentellen Unlock aktivieren "
                   L"(Pflicht-Backup + sicherer eigener Puppen-Spawn)."));
            if (!pf.switchNaturallyUnlocked) {
                add(K::PreflightExpUnlock, tr(L"Experimental co-op unlock (safe bypass)", L"Experimenteller Koop-Unlock (Sicherer Bypass)"),
                    tr(L"Allows connecting before Jason/Lucia switching is unlocked in story mode: creates a save "
                       L"backup first and uses LuzLink's safe own-spawned partner ped (T32) without altering story "
                       L"PERSCHAR records.",
                       L"Erlaubt das Verbinden schon vor Freischaltung des Jason/Lucia-Wechsels im Storymodus: legt "
                       L"zuerst ein Backup an und nutzt LuzLinks eigenen sicheren Puppen-Spawn (T32) ohne Eingriff "
                       L"in Story-PERSCHAR-Daten."));
                add(K::PreflightExpRamSwitch, tr(L"Expert: RAM protagonist-switch flag", L"Experte: RAM-Wechsel-Flag setzen (temporär)"),
                    tr(L"WARNING (experimental): temporarily sets the engine's protagonist-switch availability byte "
                       L"([0xA94B7A8]+0x13C = 1) in RAM until game restart/reload. Requires a successful save backup "
                       L"first and is restored on unload.",
                       L"WARNUNG (experimentell): setzt das Engine-Flag für den Figurenwechsel ([0xA94B7A8]+0x13C = 1) "
                       L"temporär im RAM bis Neustart/Reload. Erfordert zuerst ein erfolgreiches Backup und wird beim "
                       L"Entladen zurückgesetzt."));
            }
            add(K::PreflightConfirm,
                pf.pendingKind == PendingConnectKind::Join
                    ? tr(L"Confirm & join session", L"Bestätigen & Sitzung beitreten")
                    : tr(L"Confirm & host session", L"Bestätigen & Sitzung hosten"),
                tr(L"Remembers your confirmation for this game session and immediately continues connecting.",
                   L"Merkt sich deine Bestätigung für diese Spiel-Session und startet sofort das Verbinden."));
            add(K::PreflightCancel, tr(L"Cancel", L"Abbrechen"),
                tr(L"Returns to the Session tab without connecting.",
                   L"Kehrt ohne Verbindung zum Sitzungs-Tab zurück."));
        } else if (!view_->session) {
            // S1.11: the simple ways first. A room under a six-digit code, or a friend you played with.
            add(K::Header, tr(L"Play together", L"Zusammen spielen"), L"");
            add(K::RoomCreate, tr(L"Create a room", L"Raum erstellen"),
                tr(L"You get a six-digit code. Tell it to your partner (voice, chat, anything); they enter it under "
                   L"\"Join a room\". No IP, no copying, no router settings.",
                   L"Du bekommst einen sechsstelligen Code. Sag ihn deinem Mitspieler (Sprachchat, Nachricht, egal "
                   L"wie); er gibt ihn bei „Raum beitreten“ ein. Ohne IP, ohne Kopieren, ohne Router-Einstellungen."));
            add(K::RoomJoin, tr(L"Join a room", L"Raum beitreten"),
                tr(L"Type the six digits your partner's game shows, then Enter. LuzLink finds their game over the "
                   L"internet by itself and checks it is really them.",
                   L"Die sechs Ziffern aus dem Spiel deines Mitspielers eintippen, dann Enter. LuzLink findet sein "
                   L"Spiel selbst übers Internet und prüft, dass es wirklich seins ist."));
            if (!view_->friends.empty()) {
                addFriendRows(r, false);  // S1.11b: who is online, hosting, asking
            } else if (view_->friendsOn) {
                add(K::Header, tr(L"Friends appear here after your first game", L"Freunde erscheinen nach dem ersten Spiel"), L"");
            }
            add(K::Header, tr(L"Other ways", L"Andere Wege"), L"");
            add(K::Host, tr(L"Host with an invite code", L"Mit Einladungscode hosten"),
                tr(L"The long way: shows an LZ-… code to copy and send, and your addresses. For your own relay, a VPN "
                   L"or when a room cannot be found.",
                   L"Der lange Weg: zeigt einen LZ-…-Code zum Kopieren und Verschicken und deine Adressen. Für ein "
                   L"eigenes Relay, ein VPN oder wenn ein Raum nicht gefunden wird."));
            add(K::Join, tr(L"Invite code or address", L"Einladungscode oder Adresse"),
                tr(L"Paste (Ctrl+V) an LZ-… invite code or type an address (\"100.64.1.2\" or \"100.64.1.2:27320\"), "
                   L"then Enter.",
                   L"Einen LZ-…-Einladungscode einfügen (Strg+V) oder eine Adresse tippen („100.64.1.2“ oder "
                   L"„100.64.1.2:27320“), dann Enter."));
            if (!view_->lastJoined.empty())
                add(K::Last, tr(L"Join again", L"Erneut beitreten"),
                    tr(L"Where you were last time.", L"Wo du zuletzt warst."));
            if (view_->netLan) {
                for (const auto& h : view_->meet.lan) {
                    const std::string who = h.name.empty() ? h.lead : h.name;
                    Row row{K::LanHost, tr(L"In your network: ", L"Im Netz: ") + wide(who.empty() ? std::string("LuzLink") : who),
                            L"", h.addr, ""};
                    if (!h.lead.empty() && !h.name.empty()) row.label += L"  ·  " + wide(h.lead);
                    row.help = h.compatible
                                   ? tr(L"A host waiting in your network. Enter joins it. Compare the safety code afterwards.",
                                        L"Ein wartender Host in deinem Netz. Enter tritt bei. Vergleicht danach den Sicherheitscode.")
                                   : tr(L"This host runs another LuzLink generation: both need the same version.",
                                        L"Dieser Host hat eine andere LuzLink-Generation: beide brauchen dieselbe Version.");
                    r.push_back(row);
                }
            }
            if (view_->discordCfg.enabled) {
                add(K::DiscordStatus, tr(L"Discord RPC", L"Discord RPC"),
                    tr(L"Native Windows named-pipe Rich Presence (zero external SDK DLLs, 0.00 ms script tick cost).",
                       L"Native Windows-Named-Pipe-Rich-Presence (null externe SDK-DLLs, 0,00 ms Skript-Tick-Last)."));
                if (!connected && (!view_->session || !view_->guest)) {
                    add(K::DiscordPrepareInvite, tr(L"Provide Discord invite", L"Discord-Einladung bereitstellen"),
                        tr(L"Opens your host lobby with allow_join enabled so Discord unlocks '+ -> Invite to Play' with 1-click Direct-Join.",
                           L"Öffnet deine Host-Lobby mit aktivem allow_join, sodass Discord im Chat „+ -> Zum Spielen einladen“ mit 1-Klick-Beitritt freischaltet."));
                }
            }
            if (view_->bodyTransformed || view_->bodyPhase >= 3) {
                add(K::Header, tr(L"Your figure", L"Deine Figur"), L"");
                add(K::Body, tr(L"Body", L"Körper"),
                    tr(L"LuzLink still holds a substitute body (e.g. waiting for a safe moment or after a reload). "
                       L"Your story lead is safely parked and restored automatically as soon as you can move freely.",
                       L"LuzLink hält noch einen Ersatzkörper (z. B. wartet auf einen sicheren Moment oder nach "
                       L"einem Neuladen). Deine Story-Figur ist sicher geparkt und wird automatisch zurückgeholt."));
                add(K::RestoreBody, tr(L"Restore original lead", L"Original-Figur wiederherstellen"),
                    tr(L"Switches immediately back into your game's own story lead and brings your weapons and ammo "
                       L"along.",
                       L"Wechselt sofort zurück in die eigene Story-Figur deines Spielstands und nimmt Waffen und "
                       L"Munition mit."));
            }
        } else if (!connected) {
            const bool room = !view_->roomCode.empty() || !view_->roomFriend.empty();
            if (!view_->guest) {
                add(K::Header, room ? tr(L"Your room is open", L"Dein Raum ist offen") : tr(L"Session open", L"Sitzung offen"), L"");
                if (!view_->roomCode.empty())
                    add(K::RoomCode, tr(L"Room code", L"Raumcode"),
                        tr(L"Tell your partner these six digits; they enter them under \"Join a room\". Enter copies them. "
                           L"The code stays the same until you leave, also after a restart.",
                           L"Sag deinem Mitspieler diese sechs Ziffern; er gibt sie bei „Raum beitreten“ ein. Enter "
                           L"kopiert sie. Der Code bleibt, bis du verlässt, auch nach einem Neustart."));
            } else {
                add(K::Header, room ? tr(L"Looking for the room", L"Raum wird gesucht") : tr(L"Joining", L"Beitreten"), L"");
            }
            add(K::Status, tr(L"State", L"Zustand"),
                tr(L"What is happening right now. A room is searched over the public BitTorrent network (DHT) and in "
                   L"your own network; found in a few seconds as a rule.",
                   L"Was gerade passiert. Ein Raum wird über das öffentliche BitTorrent-Netz (DHT) und in deinem "
                   L"eigenen Netz gesucht; meist in wenigen Sekunden gefunden."));
            if (view_->guest && !view_->meet.returnCode.empty()) {
                add(K::MyCode, tr(L"Your return code", L"Dein Antwortcode"),
                    tr(L"The host does not answer yet. Enter copies this code: send it to the host, who pastes it under "
                       L"\"Partner's return code\". Then both PCs open the way to each other.",
                       L"Der Host antwortet noch nicht. Enter kopiert diesen Code: schick ihn dem Host, der ihn bei "
                       L"„Antwortcode des Gasts“ einfügt. Dann öffnen beide PCs den Weg zueinander."));
            }
            if (!view_->guest && std::any_of(view_->friends.begin(), view_->friends.end(),
                                             [](const View::FriendRow& f) { return f.status != 0; }))
                addFriendRows(r, true);  // S1.11b: invite a friend who is online
            if (!view_->guest) {
                add(K::Header, tr(L"Other ways", L"Andere Wege"), L"");
                add(K::Invite, tr(L"Invite code", L"Einladungscode"),
                    tr(L"Enter copies it. The long way, for when a room cannot be found: your partner pastes it into "
                       L"\"Invite code or address\". It holds your addresses and your key's fingerprint.",
                       L"Enter kopiert ihn. Der lange Weg, falls ein Raum nicht gefunden wird: dein Mitspieler fügt ihn "
                       L"bei „Einladungscode oder Adresse“ ein. Er enthält deine Adressen und den Fingerabdruck deines "
                       L"Schlüssels."));
                if (view_->discordCfg.enabled)
                    add(K::DiscordPrepareInvite, tr(L"Invite over Discord", L"Über Discord einladen"),
                        tr(L"Lets Discord show '+ -> Invite to Play' in a chat with your partner: one click joins.",
                           L"Lässt Discord im Chat mit deinem Mitspieler „+ -> Zum Spielen einladen“ anbieten: ein Klick tritt bei."));
                add(K::Reply, tr(L"Partner's return code", L"Antwortcode des Gasts"),
                    tr(L"Only if your partner cannot reach you: their F4 then shows a return code. Paste it here (Ctrl+V) "
                       L"and press Enter, and both PCs open the way to each other.",
                       L"Nur wenn dein Mitspieler dich nicht erreicht: Sein F4 zeigt dann einen Antwortcode. Hier "
                       L"einfügen (Strg+V) und Enter, dann öffnen beide PCs den Weg zueinander."));
                if (!view_->meet.publicAddr.empty()) {
                    Row pub{K::Address, tr(L"Public IP", L"Öffentliche IP"),
                            tr(L"Your internet IP and UDP port as the internet sees it. Enter copies.",
                               L"Deine Internet-IP mit UDP-Port, wie das Internet sie sieht. Enter kopiert sie."),
                            view_->meet.publicAddr, "Direct"};
                    r.push_back(std::move(pub));
                }
                for (const auto& a : view_->addresses) {
                    if (a.kind == "LAN" || a.kind == "Tailscale") {
                        Row loc{K::Address, wide(a.kind) + tr(L" IP", L"-IP"),
                                a.kind == "Tailscale"
                                    ? tr(L"Direct Tailscale VPN address: works without port forwarding if both run Tailscale. Enter copies.",
                                         L"Direkte Tailscale-VPN-Adresse: klappt ohne Portfreigabe, wenn beide Tailscale nutzen. Enter kopiert sie.")
                                    : tr(L"For a partner in the exact same Wi-Fi/LAN (not over the internet). Enter copies.",
                                         L"Nur für einen PC im exakt selben WLAN/Heimnetz (nicht übers Internet). Enter kopiert sie."),
                                a.text, a.kind};
                        r.push_back(std::move(loc));
                    }
                }
            }
            add(K::Leave, view_->guest ? tr(L"Cancel", L"Abbrechen") : tr(L"Close the room", L"Raum schließen"),
                tr(L"Stops waiting. Nothing stays open.", L"Hört auf zu warten. Nichts bleibt offen."));
        } else {
            add(K::Header, tr(L"Your partner", L"Dein Mitspieler"), L"");
            add(K::Partner, tr(L"Partner", L"Mitspieler"),
                tr(L"Who is on the other end. More in the Co-op tab: missions, cars, money and shops.",
                   L"Wer am anderen Ende ist. Mehr im Tab Koop: Missionen, Autos, Geld und Läden."));
            add(K::Vitals, tr(L"Health", L"Gesundheit"),
                tr(L"Your partner's health, body-part armour and stamina.",
                   L"Leben, Rüstung und Ausdauer deines Mitspielers."));
            add(K::Fly, tr(L"Fly to ", L"Fliege zu ") + wide(view_->peerName.empty() ? view_->peerLead : view_->peerName),
                tr(L"Up over the city and down beside your partner, as when joining.",
                   L"Über die Stadt und neben deinem Mitspieler wieder herunter, wie beim Beitreten."));
            if (view_->commsChat)
                add(K::ChatOpen, tr(L"Write a message", L"Nachricht schreiben"),
                    tr(L"Opens the chat line (in the game: the chat key). Enter sends, Esc cancels, Ctrl+V pastes; "
                       L"at most 180 characters.",
                       L"Öffnet die Chat-Zeile (im Spiel: die Chat-Taste). Enter sendet, Esc bricht ab, Strg+V fügt "
                       L"ein; höchstens 180 Zeichen."));
            if (view_->commsPings)
                add(K::PlacePing, tr(L"Place a ping", L"Ping setzen"),
                    tr(L"Marks the point you look at for 6 s (key: B; twice for danger).",
                       L"Markiert den anvisierten Punkt für 6 s (Taste: B; zweimal für Gefahr)."));
            if (connected && view_->myRole) {
                add(K::Roles, tr(L"Leads", L"Figuren"),
                    tr(L"The host keeps the lead they play; the guest becomes the other. During the session nobody "
                       L"switches alone: LuzLink puts you back.",
                       L"Der Host behält seine Figur, der Gast wird die andere. Während der Sitzung wechselt niemand "
                       L"allein: LuzLink setzt dich zurück."));
                add(K::Swap, view_->swapAsked ? tr(L"Take the swap back", L"Tausch zurücknehmen") : tr(L"Swap leads", L"Charakter tauschen"),
                    tr(L"Both have to want it: ask here, or stand beside your partner and hold T (pad: d-pad left). "
                       L"When your partner asks too, you both swap at once. All weapons, ammo, health and vehicle seat "
                       L"come along.",
                       L"Beide müssen es wollen: hier fragen, oder neben deinem Mitspieler T halten (Pad: Steuerkreuz "
                       L"links). Fragt er auch, tauscht ihr beide sofort. Alle Waffen, Munition, Leben und der "
                       L"Fahrzeugsitz kommen mit."));
                add(K::Body, tr(L"Body", L"Körper"),
                    tr(L"Shows whether you play your save's own lead or LuzLink's substitute body, whether your saves "
                       L"were backed up before switching, and any weapons still being transferred.",
                       L"Zeigt, ob du deine eigene Story-Figur oder LuzLinks Ersatzkörper spielst, ob dein Spielstand "
                       L"vor der Umwandlung gesichert wurde und ob noch Waffen übertragen werden."));
            }
            add(K::Leave, tr(L"Leave the session", L"Sitzung verlassen"),
                tr(L"Ends the session for both. The other player sees it at once.",
                   L"Beendet die Sitzung für beide. Der andere sieht es sofort."));
        }
    } else if (tab_ == 1) {
        if (!connected) {
            add(K::Header, tr(L"Not connected yet", L"Noch nicht verbunden"), L"");
            add(K::Header, tr(L"Missions, cars, money and shops appear here once your partner is in.",
                              L"Missionen, Autos, Geld und Läden erscheinen hier, sobald dein Mitspieler da ist."),
                L"");
        } else {
            add(K::Header, tr(L"Story & missions", L"Story & Missionen"), L"");
            add(K::StorySlot, view_->guest ? tr(L"Accept story copy",L"Story-Kopie annehmen") :
                                              tr(L"Offer story copy",L"Story-Kopie anbieten"),
                tr(L"Latest saved story slot. Guest backup first. Memory only, no live load.",
                   L"Zuletzt gespeicherter Story-Slot. Vorher Gast sichern. Nur im Speicher, kein Live-Laden."));
            if (view_->missionEnabled) {
                if (view_->guest && (view_->missionInvite.active || view_->missionStats.phase != MissionPhase::Idle)) {
                    add(K::MissionFlyToHost,
                        tr(L"Fly to host's mission", L"Zur Mission des Hosts fliegen"),
                        tr(L"Accepts the host's mission flight invitation (S8.2/S9.5) and launches a SkyCam "
                           L"flight straight to the host's mission start.",
                           L"Nimmt die Missions-Flug-Einladung des Hosts (S8.2/S9.5) an und startet einen "
                           L"SkyCam-Flug direkt zum Missionsstart des Hosts."));
                    if (view_->missionInvite.active) {
                        add(K::MissionDeclineInvite, tr(L"Decline mission invite", L"Missions-Einladung ablehnen"),
                            tr(L"Stay where you are. The host is told right away.",
                               L"Du bleibst, wo du bist. Der Host erfährt es sofort."));
                    }
                }
                if (!view_->guest) {
                    if (view_->missionStats.phase != MissionPhase::Idle) {
                        add(K::MissionSendInvite,
                            tr(L"Invite partner to mission", L"Partner zur Mission einladen"),
                            tr(L"Sends a 30-second SkyCam flight invitation to your partner for the active host "
                               L"mission over Ev::MissionState (28).",
                               L"Sendet deinem Partner eine 30-s-SkyCam-Flug-Einladung für die laufende "
                               L"Host-Mission über Ev::MissionState (28)."));
                    }
                }
            }
            add(K::SaveCoopProgress, tr(L"Save co-op progress (S8.10)", L"Koop-Fortschritt speichern (S8.10)"),
                tr(L"Host: broadcasts a SaveCheckpoint so the guest saves its CoopProfile atomically. Guest: "
                   L"saves mods\\Luz\\LuzLink\\profile-<role>.json without touching single-player saves.",
                   L"Host: sendet einen Speicher-Checkpoint, damit der Gast sein CoopProfile atomar sichert. "
                   L"Gast: sichert mods\\Luz\\LuzLink\\profile-<rolle>.json, ohne Einzelspieler-Saves anzutasten."));
            // S8.1*/S8.4*/S8.7/S8.8/S8.9 story co-op actions.
            if (view_->guest && view_->story.phase == StoryPhase::Ready && view_->storyCoopCfg.saveStaging) {
                add(K::StoryStageSave, tr(L"Stage host save (protected, S8.1)", L"Host-Spielstand stagen (geschützt, S8.1)"),
                    tr(L"Writes the SHA-256-verified host story slot to staging while protecting your local saves read-only.",
                       L"Speichert den SHA-256-geprüften Host-Story-Slot geschützt im Staging bei Schreibschutz für deine lokalen Spielstände."));
                add(K::StoryActivateSave,
                    view_->storyCoopSaveActivated
                        ? tr(L"Host save armed for load (S8.1)", L"Host-Stand aktivierungsbereit (S8.1)")
                        : tr(L"Activate host save (backed up, S8.1)", L"Host-Stand aktivieren (mit Backup, S8.1)"),
                    tr(L"Takes a mandatory backup of your saves, unpacks the SHA-256-verified host SARC slot and arms automatic original-save restoration.",
                       L"Sichert zuerst zwingend deine Original-Spielstände, entpackt den SHA-256-geprüften Host-SARC-Slot und schaltet die Auto-Rückkehr scharf."));
            }
            if (view_->guest && view_->storyCoopStats.autosaveLocked) {
                add(K::StoryRestoreGuard, tr(L"Release save write guard (H10)", L"Spielstand-Schreibschutz lösen (H10)"),
                    tr(L"Removes the temporary read-only save guard early and reports original save state.",
                       L"Löst den temporären Spielstand-Schreibschutz vorzeitig und meldet den Originalzustand."));
            }
            if (view_->storyCoopStats.cutsceneMode != CutscenePlaybackMode::Idle) {
                add(K::StoryCutsceneSkip, tr(L"Vote to skip cutscene (S8.7)", L"Cutscene überspringen vorschlagen (S8.7)"),
                    tr(L"Proposes or agrees to skip the active synced cutscene (mutual by default).",
                       L"Schlägt vor oder stimmt zu, die laufende Zwischensequenz gemeinsam zu überspringen."));
            }
            if (!view_->guest) {
                add(K::StoryMarkObjective, tr(L"Sync mission objective here (S8.8)", L"Missionsziel hier setzen (S8.8)"),
                    tr(L"Sends your waypoint (or current position) as a yellow mission objective blip to your partner.",
                       L"Sendet deinen Wegpunkt (oder deine Position) als gelben Missions-Blip an deinen Partner."));
                add(K::StoryTriggerCheckpoint, tr(L"Sync checkpoint here (S8.8)", L"Checkpoint hier senden (S8.8)"),
                    tr(L"Sends a CheckpointReset so your partner smoothly returns to this checkpoint via SkyCam.",
                       L"Sendet ein CheckpointReset, damit dein Partner per SkyCam sauber zu diesem Checkpoint zurückkehrt."));
                add(K::StoryToggleSolo,
                    view_->storyCoopStats.soloMissionActive
                        ? tr(L"End solo-mission mode (S8.9)", L"Ein-Figuren-Mission beenden (S8.9)")
                        : tr(L"Start solo-mission mode (S8.9)", L"Ein-Figuren-Mission starten (S8.9)"),
                    tr(L"Marks the current mission as solo-only so the guest automatically enters the host spectator camera.",
                       L"Markiert die aktuelle Mission als Ein-Figuren-Mission, sodass der Gast automatisch in die Zuschau-Kamera wechselt."));
            } else {
                if (view_->storyCoopStats.havePrimaryObjective) {
                    add(K::StoryFlyToObjective, tr(L"Fly to host's objective (S8.8)", L"Zum Missionsziel des Hosts fliegen (S8.8)"),
                        tr(L"Launches a smooth SkyCam flight directly to the host's active yellow mission objective.",
                           L"Startet einen sanften SkyCam-Flug direkt zum aktiven gelben Missionsziel des Hosts."));
                }
                add(K::StoryToggleSpectate,
                    view_->storyCoopStats.spectating
                        ? tr(L"Leave spectator camera → free-roam (S8.9)", L"Zuschau-Kamera verlassen → Freigang (S8.9)")
                        : tr(L"Spectate host camera (S8.9)", L"Host-Kamera zuschauen (S8.9)"),
                    tr(L"Switches immediately between the live host spectator camera (Msg::StorySync 16) and free-roam.",
                       L"Wechselt jederzeit zwischen der Live-Zuschau-Kamera des Hosts (Msg::StorySync 16) und freiem Spiel."));
            }
            add(K::Header, tr(L"Activities & map", L"Aktivitäten & Karte"), L"");
            if (view_->presenceInvite.active) {
                const std::wstring actLabel = wide(sideActivityName(view_->presenceInvite.activity, de_));
                add(K::PresenceAcceptInvite,
                    tr(L"Join partner activity: ", L"Partner-Aktivität beitreten: ") + actLabel + L" (S9.3)",
                    tr(L"Accepts the partner's 30 s side-activity invite and flies smoothly via SkyCam to their activity.",
                       L"Nimmt die 30-s-Nebenaktivitäts-Einladung an und fliegt per SkyCam sauber zum Partner."));
                add(K::PresenceDeclineInvite, tr(L"Decline activity invite", L"Aktivitäts-Einladung ablehnen"),
                    tr(L"Tells your partner no right away instead of letting the invite run out.",
                       L"Sagt deinem Partner sofort ab, statt die Einladung auslaufen zu lassen."));
            }
            if (view_->presenceCfg.sideActivitiesEnabled) {
                add(K::PresenceCycleAct, tr(L"Side activity type (S9.3)", L"Nebenaktivität wählen (S9.3)"),
                    tr(L"Cycles the side activity used for manual parallel start or SkyCam partner invite.",
                       L"Wechselt die Nebenaktivität für manuellen Parallel-Start oder SkyCam-Partner-Einladung."));
                add(K::PresenceToggleAct,
                    view_->presenceStats.localActivity.active
                        ? tr(L"Finish side activity (S9.3)", L"Nebenaktivität beenden (S9.3)")
                        : tr(L"Start parallel side activity (S9.3)", L"Parallele Nebenaktivität starten (S9.3)"),
                    tr(L"Starts or finishes your own independent side activity without pulling your partner out of theirs.",
                       L"Startet oder beendet deine eigene unabhängige Nebenaktivität, ohne deinen Partner aus seiner zu ziehen."));
                add(K::PresenceSendInvite, tr(L"Invite partner to activity (S9.3)", L"Partner zu Aktivität einladen (S9.3)"),
                    tr(L"Sends an optional 30 s side-activity invite with your position over Ev::Presence (25).",
                       L"Sendet eine optionale 30-s-Einladung mit deiner Position über Ev::Presence (25)."));
            }
            if (view_->presenceCfg.interiorsEnabled && view_->presenceCfg.portalRefreshEnabled &&
                (view_->presenceStats.peerInterior.inside || view_->presenceStats.localInterior.inside)) {
                add(K::PresenceRefreshPortal,
                    tr(L"Refresh partner portal tracker (S9.2)", L"Partner-Portal-Tracker auffrischen (S9.2)"),
                    tr(L"Re-pins the interior and re-applies FORCE_ROOM_FOR_ENTITY + RESET_ENTITY_ALPHA on the partner puppet.",
                       L"Pinnt den Innenraum erneut und wendet FORCE_ROOM_FOR_ENTITY + RESET_ENTITY_ALPHA auf die Partner-Puppe an."));
            }
            add(K::HandsUp,
                view_->myHandsUp ? tr(L"Lower hands", L"Hände runter") : tr(L"Hands up (3 s)", L"Hände hoch (3 s)"),
                tr(L"Raises your hands on foot for 3 seconds (or lowers them early). Works with controller here or "
                   L"with Shift+F11 on keyboard. Phone, sitting and world interactions sync automatically.",
                   L"Hebt zu Fuß für 3 Sekunden die Hände (oder nimmt sie früher wieder herunter). Geht hier auch "
                   L"mit Controller oder per Umschalt+F11. Telefon, Sitzen und Weltinteraktionen laufen automatisch."));
            if (view_->intCfg.enabled) {
                add(K::IntGreetTest, tr(L"Greet partner (S14)", L"Partner grüßen (S14)"),
                    tr(L"Sends Ev::Interaction::Greet (32) with wave gesture & optional voice quip (same as Q / A in LT focus).",
                       L"Sendet Ev::Interaction::Greet (32) mit Wink-Geste & optionalem Spruch (wie Q / A im LT-Fokus)."));
                if (view_->intCfg.companionOrders) {
                    add(K::IntCompanionToggle,
                        view_->intStats.companionHolding
                            ? tr(L"Companion: Follow me (S14)", L"Begleiter: Mir folgen (S14)")
                            : tr(L"Companion: Wait here (S14)", L"Begleiter: Hier warten (S14)"),
                        tr(L"Sends Ev::Interaction::CompanionHold (32) to pause or resume autonomous 20 m companion following (fakepeer).",
                           L"Sendet Ev::Interaction::CompanionHold (32), um das 20-m-Nachlaufen im Begleiter-fakepeer zu pausieren oder fortzusetzen."));
                }
            }
            if (view_->mapUiCfg.enabled) {
                add(K::MapUiFollowPartner,
                    view_->mapUiHud.followActive
                        ? tr(L"Stop live partner waypoint (S16)", L"Partner-Verfolgung beenden (S16)")
                        : tr(L"Waypoint on partner (live follow) (S16)", L"Wegpunkt auf Partner (live folgen) (S16)"),
                    tr(L"Sets your GPS waypoint onto your partner and refreshes it automatically as they move (stops on arrival). Also available via 1-click on the partner dot on the pause map.",
                       L"Setzt deinen GPS-Wegpunkt direkt auf deinen Partner und zieht ihn live nach (stoppt bei Ankunft). Auch per 1-Klick auf den Partner-Punkt in der Pause-Karte."));
                if (view_->mapUiHud.peerWpActive || view_->commsPeerWaypoint) {
                    add(K::MapUiAdoptPeerWp,
                        tr(L"Adopt partner waypoint (S16)", L"Partner-Wegpunkt übernehmen (S16)"),
                        tr(L"Copies your partner's independent waypoint onto your GPS route without overwriting theirs. Also available via 1-click on their waypoint dot on the pause map.",
                           L"Übernimmt das unabhängige Ziel deines Partners als deine GPS-Route, ohne seines zu überschreiben. Auch per 1-Klick auf seinen Ziel-Punkt in der Pause-Karte."));
                }
            }
            if (view_->phoneTrade.enabled) {
                add(K::PhoneTradeOpen, tr(L"Open LuzLink Smartphone App (S15)", L"LuzLink Handy-App öffnen (S15)"),
                    tr(L"Opens the 3-tab in-phone app directly (BuckMe Co-op bank & cash transfers, weapons with attachments & ammo escrow, plus quick LuzMenu/F4 shortcuts).",
                       L"Öffnet die 3-Tab-Handy-App direkt (BuckMe-Koop-Überweisungen & Bargeld, Waffen inkl. Aufsätzen & Munition mit Treuhand sowie Schnellzugriff auf LuzMenu/F4)."));
            }
            add(K::Header, tr(L"Cars", L"Fahrzeuge"), L"");
            if (view_->vehSameVehicle || view_->vehSwapPhase != SwapPhase::Idle) {
                add(K::DriverSwap,
                    view_->vehSwapPhase == SwapPhase::IncomingAsk
                        ? tr(L"Accept driver swap", L"Fahrersitz-Tausch annehmen")
                        : tr(L"Swap driver seat", L"Fahrersitz tauschen"),
                    tr(L"Cooperatively swaps driver and passenger seats inside the current shared vehicle and "
                       L"transfers S3.1 vehicle ownership seamlessly while keeping the engine running.",
                       L"Tauscht Fahrer- und Beifahrersitz kooperativ im aktuellen geteilten Fahrzeug und "
                       L"übergibt den S3.1-Fahrzeugbesitz nahtlos bei laufendem Motor."));
            }
            if (view_->vehPersonalEnabled) {
                add(K::SavePersonalVeh, tr(L"Save current vehicle", L"Aktuelles Auto merken"),
                    tr(L"Saves your current vehicle (64-bit model + all S4.4 mod items, preset & dirt) locally to "
                       L"personal-vehicle.ini and marks it as your protected S4.9 personal vehicle.",
                       L"Speichert dein aktuelles Fahrzeug (64-Bit-Modell + alle S4.4-Mod-Items, Preset & Schmutz) "
                       L"lokal in personal-vehicle.ini und markiert es als dein geschütztes S4.9-Privatfahrzeug."));
                if (view_->vehHasSavedPersonal) {
                    add(K::SummonPersonalVeh, tr(L"Summon personal vehicle", L"Eigenes Fahrzeug rufen"),
                        tr(L"Spawns your saved tuned personal vehicle beside you on solid ground and shares it with "
                           L"your partner via S3.1/S4.4.",
                           L"Stellt dein gespeichertes getuntes Privatfahrzeug neben dir auf sicherem Boden bereit "
                           L"und teilt es über S3.1/S4.4 mit deinem Partner."));
                }
                add(K::PersonalVehAccess, tr(L"Personal vehicle access", L"Privatfahrzeug-Zugriff"),
                    tr(L"Controls whether your partner can drive your personal vehicle (Everyone), only ride along "
                       L"(Passengers only) or has doors locked (Locked).",
                       L"Legt fest, ob dein Partner dein Privatfahrzeug fahren darf (Alle), nur mitfahren darf "
                       L"(Nur Beifahrer) oder ausgesperrt ist (Gesperrt)."));
            }
            add(K::Header, tr(L"Money & shops", L"Geld & Läden"), L"");
            if (view_->robEnabled && view_->robStats.phase == RobberyPhase::LootReady) {
                add(K::RobberyClaimLoot, tr(L"Claim register loot", L"Kassen-Beute nehmen"),
                    tr(L"Claims the ready store robbery cash via the host so both players receive their agreed "
                       L"split atomically without double-looting.",
                       L"Fordert die bereite Kassen-Beute über den Host an, damit beide Spieler ihren "
                       L"vereinbarten Anteil atomar ohne Doppel-Beute erhalten."));
            }
            if (view_->econEnabled) {
                if (view_->econCashTransfers) {
                    add(K::EconSendCash, tr(L"Send $500 to partner", L"500 $ an Partner senden"),
                        tr(L"Transfers $500 atomically to your partner over Ev::Economy (24) with rollback if "
                           L"rejected or timed out.",
                           L"Überweist deinem Partner atomar 500 $ über Ev::Economy (24) mit Rückbuchung bei "
                           L"Ablehnung oder Timeout."));
                }
                if (view_->econProperties) {
                    if (view_->econPendingInvite.active && !view_->econPendingInvite.outgoing) {
                        add(K::EconAcceptInvite, tr(L"Accept property invite", L"Immobilien-Einladung annehmen"),
                            tr(L"Accepts your partner's safehouse or garage invitation and moves you to its entrance.",
                               L"Nimmt die Unterkunfts- oder Garagen-Einladung deines Partners an und bringt dich zum Eingang."));
                        add(K::EconDeclineInvite, tr(L"Decline property invite", L"Immobilien-Einladung ablehnen"),
                            tr(L"Tells your partner no right away instead of letting the invite run out.",
                               L"Sagt deinem Partner sofort ab, statt die Einladung auslaufen zu lassen."));
                    }
                    add(K::EconRegisterProp, tr(L"Register safehouse / garage", L"Unterkunft / Garage teilen"),
                        tr(L"Registers your current interior or location as a shared co-op safehouse/garage.",
                           L"Registriert deinen aktuellen Innenraum oder Standort als geteilte Koop-Unterkunft/Garage."));
                    add(K::EconInviteProp, tr(L"Invite partner to property", L"Partner in Unterkunft einladen"),
                        tr(L"Sends a 30 s invitation to your active safehouse or garage over Ev::Economy (24).",
                           L"Sendet eine 30-s-Einladung in deine aktive Unterkunft oder Garage über Ev::Economy (24)."));
                    add(K::EconSaveGarage, tr(L"Save car to garage slot", L"Auto in Garagen-Slot sichern"),
                        tr(L"Stores your current vehicle into your co-op profile garage (up to 4 slots).",
                           L"Speichert dein aktuelles Fahrzeug in deiner Koop-Profil-Garage (bis zu 4 Plätze)."));
                }
                if (view_->econInventory) {
                    add(K::EconUseSnack, tr(L"Use snack (+25 HP)", L"Snack essen (+25 LP)"),
                        tr(L"Consumes one Snack from your co-op inventory (S7.7) to restore 25 health.",
                           L"Verbraucht einen Snack aus deinem Koop-Inventar (S7.7) für +25 Lebenspunkte."));
                    add(K::EconGiveMedkit, tr(L"Give medkit to partner", L"Medkit an Partner geben"),
                        tr(L"Sends 1 Medkit from your co-op inventory to your partner over Ev::Economy (24).",
                           L"Übergibt 1 Medkit aus deinem Koop-Inventar über Ev::Economy (24) an deinen Partner."));
                }
            }
            if (view_->shopShops) {
                add(K::ShopBuySnack, tr(L"Quick shop: snacks ($100)", L"Schnell-Kiosk: Snacks (100 $)"),
                    tr(L"F4 fallback (F8): restores full health and deducts $100 via LuzHook currency_cash.",
                       L"F4-Fallback (F8): füllt Leben voll auf und bucht 100 $ über LuzHook currency_cash ab."));
                add(K::ShopBuyAmmo, tr(L"Quick gun shop: +120 ammo ($150)", L"Schnell-Waffenladen: +120 Munition (150 $)"),
                    tr(L"F4 fallback (F8): adds 120 rounds to your held weapon and syncs purchase over Ev::Economy (24).",
                       L"F4-Fallback (F8): lädt +120 Schuss für deine aktuelle Waffe nach und meldet den Kauf über Ev::Economy (24)."));
                add(K::ShopBuyArmour, tr(L"Quick gun shop: body armour ($250)", L"Schnell-Waffenladen: Schutzweste (250 $)"),
                    tr(L"F4 fallback (F8): equips 100% GTA VI torso body armour and deducts $250.",
                       L"F4-Fallback (F8): legt 100 % GTA-VI-Torso-Schutzweste an und bucht 250 $ ab."));
            }
            if (view_->shopWorkshops) {
                add(K::ShopRepairVeh, tr(L"Workshop: repair vehicle ($250)", L"Werkstatt: Auto reparieren (250 $)"),
                    tr(L"Repairs your current vehicle (SET_VEHICLE_FIXED) and syncs the repair immediately to your partner.",
                       L"Repariert dein aktuelles Fahrzeug (SET_VEHICLE_FIXED) und synchronisiert die Reparatur sofort zum Partner."));
                add(K::ShopWashVeh, tr(L"Workshop: wash vehicle ($50)", L"Werkstatt: Auto waschen (50 $)"),
                    tr(L"Cleans your current vehicle (dirt 0.0) and syncs the wash immediately to your partner.",
                       L"Wäscht dein aktuelles Fahrzeug (Schmutz 0,0) und synchronisiert die Wäsche sofort zum Partner."));
            }
            if (view_->shopSafehouses) {
                add(K::ShopToggleSleep,
                    view_->shopStats.sleepLocalAsked
                        ? tr(L"Cancel sleep request", L"Schlafen-Anfrage abbrechen")
                        : (view_->shopStats.sleepPeerAsked
                               ? tr(L"Confirm co-op sleep (+6 h)", L"Koop-Schlafen zustimmen (+6 Std.)")
                               : tr(L"Ask partner to sleep (+6 h)", L"Gemeinsam schlafen (+6 Std.)")),
                    tr(L"Advances the host world clock by +6 hours only once both players agree (S7.6).",
                       L"Stellt die Host-Weltuhr nur dann um +6 Stunden vor, wenn beide Spieler zustimmen (S7.6)."));
                add(K::ShopGarageCycle, tr(L"Garage slot (1–4)", L"Garagen-Platz (1–4)"),
                    tr(L"Selects the active slot in your 4-slot personal garage (mods\\Luz\\LuzLink\\garage.ini).",
                       L"Wählt den aktiven Platz in deiner 4-Platz-Garage (mods\\Luz\\LuzLink\\garage.ini)."));
                add(K::ShopGarageSave, tr(L"Save car to active garage slot", L"Auto auf aktiven Platz sichern"),
                    tr(L"Saves your current tuned vehicle (64-bit model + all S4.4 mod items) to the chosen garage slot.",
                       L"Speichert dein aktuelles getuntes Fahrzeug (64-Bit-Modell + alle S4.4-Mod-Items) auf den gewählten Platz."));
                if (view_->shopGarageOccupied[view_->shopGarageSlot]) {
                    add(K::ShopGarageSummon, tr(L"Summon active garage vehicle", L"Garagen-Fahrzeug rufen"),
                        tr(L"Spawns the tuned vehicle from your selected garage slot beside you and shares it via S3.1.",
                           L"Stellt das getunte Fahrzeug aus dem gewählten Garagen-Platz neben dir bereit und teilt es über S3.1."));
                }
            }
        }
    } else if (tab_ == 2) {
        add(K::Header, tr(L"Connection", L"Verbindung"), L"");
        add(K::Status, tr(L"State", L"Zustand"), L"");
        add(K::Partner, tr(L"Partner", L"Mitspieler"),
            tr(L"Who is on the other end: their name, the lead they play, their address.",
               L"Wer am anderen Ende ist: Name, Figur, Adresse."));
        add(K::Vitals, tr(L"Partner vitals", L"Partner-Vitalwerte"),
            tr(L"Health, body-part armour and stamina of your partner (1 Hz + immediate on change and critical "
               L"transitions). Foundation for Partner HUD (S10.8) and hit sync (S5.6).",
               L"Leben, Körperzonen-Rüstung und Ausdauer deines Mitspielers (1 Hz + sofort bei Änderung und "
               L"kritischen Übergängen). Basis für Partner-HUD (S10.8) und Treffer-Sync (S5.6)."));
        add(K::Path, tr(L"Connection type", L"Verbindungsart"),
            tr(L"LAN: same network. IPv6 or Direct: straight over the internet. UPnP: through the port your router "
               L"opened. Relay: through your own forwarder, which sees only encrypted data. VPN: through a VPN adapter.",
               L"LAN: selbes Netz. IPv6 oder Direkt: direkt übers Internet. UPnP: über den Port, den dein Router geöffnet "
               L"hat. Relay: über deinen eigenen Weiterleiter, der nur Verschlüsseltes sieht. VPN: über einen "
               L"VPN-Adapter."));
        add(K::Ping, tr(L"Ping", L"Ping"),
            tr(L"The round trip to the other PC and back, smoothed, and how much it wavers. Under 60 ms feels like one "
               L"game.",
               L"Hin und zurück zum anderen PC, geglättet, und wie stark es schwankt. Unter 60 ms fühlt es sich wie ein "
               L"Spiel an."));
        add(K::Loss, tr(L"Loss", L"Verlust"),
            tr(L"Packets that did not arrive, of the last 256. Events still arrive: they are sent again.",
               L"Pakete, die nicht ankamen, von den letzten 256. Ereignisse kommen trotzdem an: Sie werden neu "
               L"gesendet."));
        add(K::Rate, tr(L"Data", L"Daten"),
            tr(L"What goes up and comes down each second.", L"Was pro Sekunde hoch- und heruntergeht."));
        add(K::Pace, tr(L"Send rate", L"Senderate"),
            tr(L"How often your figure goes out. When packets get lost or the ping climbs, LuzLink sends less "
               L"(down to a quarter, never under 10 Hz) and goes back up once the line is free.",
               L"Wie oft deine Figur rausgeht. Gehen Pakete verloren oder steigt der Ping, sendet LuzLink weniger "
               L"(bis ein Viertel, nie unter 10 Hz) und geht wieder hoch, sobald die Leitung frei ist."));
        if (!view_->checks.empty()) {
            add(K::Header, tr(L"Compatibility", L"Kompatibilität"), L"");
            static const wchar_t* const labels[][2] = {{L"Game build", L"Spiel-Build"},
                                                      {L"LuzLink", L"LuzLink"},
                                                      {L"LuzHook", L"LuzHook"},
                                                      {L"Leads", L"Figuren"},
                                                      {L"Mods", L"Mods"},
                                                      {L"Story progress", L"Story-Fortschritt"},
                                                      {L"Co-op readiness", L"Koop-Freigabe (Jason/Lucia)"}};
            static const wchar_t* const helps[][2] = {
                {L"Both games must be the same build (the same VODKA update): the game's code and addresses differ "
                 L"between builds. A different one is refused.",
                 L"Beide Spiele brauchen denselben Build (dasselbe VODKA-Update): Code und Adressen des Spiels "
                 L"unterscheiden sich zwischen Builds. Ein anderer wird abgewiesen."},
                {L"Major and minor version must match (0.17.x with 0.17.x): they decide what LuzLink sends and does. A "
                 L"different patch only shows here.",
                 L"Haupt- und Nebenversion müssen gleich sein (0.17.x mit 0.17.x): Sie bestimmen, was LuzLink sendet und "
                 L"tut. Ein anderer Patch steht nur hier."},
                {L"The hook under LuzLink. Different versions still connect; if something acts up, update both.",
                 L"Der Hook unter LuzLink. Andere Versionen verbinden sich trotzdem; zickt etwas, beide aktualisieren."},
                {L"One plays Lucia, the other Jason. Both the same: one of you switches (as in the story).",
                 L"Einer spielt Lucia, der andere Jason. Beide dieselbe: Einer von euch wechselt (wie in der Story)."},
                {L"Every switched-on mod and its version, from its Luz manifest. Mods that change the world (World "
                 L"Smith) should match, or you see different worlds.",
                 L"Jeder eingeschaltete Mod und seine Version, aus seinem Luz-Manifest. Mods, die die Welt ändern "
                 L"(World Smith), sollten gleich sein, sonst seht ihr verschiedene Welten."},
                {L"Story flow digest (S1.3* / S8.1): warns if host and guest are at different story states so the host can offer a protected story copy.",
                 L"Story-Flow-Digest (S1.3* / S8.1): warnt bei abweichendem Story-Stand, damit der Host eine geschützte Story-Kopie anbieten kann."},
                {L"Checks whether both players have unlocked Jason/Lucia switching in story mode or are using the experimental unlock.",
                 L"Prüft, ob beide Spieler das Wechseln zwischen Jason und Lucia im Storymodus freigeschaltet haben oder den experimentellen Unlock nutzen."}};
            for (size_t i = 0; i < view_->checks.size() && i < 7; i++) {
                const size_t k = static_cast<size_t>(view_->checks[i].kind);
                if (k >= 7) continue;
                Row row{K::Compat, tr(labels[k][0], labels[k][1]), tr(helps[k][0], helps[k][1]), std::to_string(i), ""};
                r.push_back(row);
            }
        }
        add(K::Header, tr(L"Security", L"Sicherheit"), L"");
        add(K::Crypto, tr(L"Encryption", L"Verschlüsselung"),
            tr(L"Every packet is AES-256-GCM with keys made fresh for this session (ECDH P-256, HKDF). Forged, changed "
               L"or replayed packets are dropped; they are counted here.",
               L"Jedes Paket ist AES-256-GCM, mit Schlüsseln nur für diese Sitzung (ECDH P-256, HKDF). Gefälschte, "
               L"veränderte oder wiederholte Pakete werden verworfen und hier gezählt."));
        add(K::Code, tr(L"Safety code", L"Sicherheitscode"),
            tr(L"Compare it with your partner (voice, chat). The same six digits mean nobody sits in between.",
               L"Vergleicht ihn (Sprache, Chat). Dieselben sechs Ziffern heißen: Niemand sitzt dazwischen."));
        add(K::Header, tr(L"Reliable channel", L"Zuverlässiger Kanal"), L"");
        add(K::Events, tr(L"Events", L"Ereignisse"),
            tr(L"Events arrive exactly once and in order. In flight: sent, not yet confirmed. Sent again: after a "
               L"loss.",
               L"Ereignisse kommen genau einmal und in Reihenfolge an. Unterwegs: gesendet, noch nicht bestätigt. Neu "
               L"gesendet: nach einem Verlust."));
        add(K::Probe, tr(L"Test the channel", L"Kanal testen"),
            tr(L"Sends 200 events and a 64 KB one; the partner sends all of it back. Checks that everything came, in "
               L"order and intact, and how long it took.",
               L"Schickt 200 Ereignisse und eines mit 64 KB; der Mitspieler schickt alles zurück. Prüft, ob alles "
               L"vollständig, in Reihenfolge und unverändert ankam, und wie lange es dauerte."));
        add(K::Header, tr(L"Release & Changelog", L"Version & Neuigkeiten"), L"");
        add(K::ReleaseNotes, tr(L"Release notes (0.19.2)", L"Versionshinweise (0.19.2)"),
            tr(L"Highlights of LuzLink 0.19.2 — Press Enter to copy the GitHub release link.",
               L"Neuigkeiten in LuzLink 0.19.2 — Enter kopiert den Link zur GitHub-Release-Seite."));
        if (!view_->session || !view_->guest) {
            add(K::Header, tr(L"Your addresses", L"Deine Adressen"), L"");
            for (const auto& a : view_->addresses) {
                Row row{K::Address, wide(a.kind), L"", a.text, a.kind};
                row.help = a.kind == "Tailscale"
                               ? tr(L"Over the internet without opening a port: both need Tailscale. Enter copies it.",
                                    L"Übers Internet ohne Portfreigabe: beide brauchen Tailscale. Enter kopiert sie.")
                           : a.kind == "LAN"
                               ? tr(L"For a PC in the same network. Over the internet the host's router has to "
                                    L"forward this UDP port. Enter copies it.",
                                    L"Für einen PC im selben Netz. Übers Internet muss der Router des Hosts diesen "
                                    L"UDP-Port weiterleiten. Enter kopiert sie.")
                               : tr(L"Another network adapter (VPN or virtual). Enter copies it.",
                                    L"Ein anderer Netzadapter (VPN oder virtuell). Enter kopiert sie.");
                r.push_back(row);
            }
            if (view_->addresses.empty()) add(K::Header, tr(L"No network found", L"Kein Netz gefunden"), L"");
        }
    } else if (tab_ == 4) {
        add(K::Header, tr(L"Synchronisation", L"Synchronität"), L"");
        add(K::DiagSync, tr(L"Sync state", L"Desync-Status"),
            tr(L"Checks six axes: local puppet error, playout starvation, latency-free mirror position, roles, world "
               L"time/weather and shared entities (S12.6). Silent during partner pause and skycam flights.",
               L"Prüft sechs Achsen: lokale Puppen-Abweichung, Playout-Stau, latenzfreien Spiegel-Abgleich, Rollen, "
               L"Weltzeit/Wetter und geteilte Entities (S12.6). Ruht bei Pause und Kameraflug."));
        add(K::DiagPuppet, tr(L"Puppet & playout", L"Puppe & Playout"),
            tr(L"Distance between where the puppet stands and its target, share of smooth interpolated frames, and "
               L"hard corrective teleports (snaps) in the last second.",
               L"Abstand zwischen Puppe und Soll-Position, Anteil flüssig interpolierter Bilder und harte "
               L"Korrektursprünge in der letzten Sekunde."));
        add(K::DiagCheck, tr(L"Sync check (5 s)", L"Sync-Abgleich (5 s)"),
            tr(L"Every 5 s both sides compare roles, world clock/weather, entity hash and where each saw the other "
               L"at the exact same sender timestamp (cancelling out ping and playout delay).",
               L"Alle 5 s vergleichen beide Seiten Rollen, Uhrzeit/Wetter, Entity-Prüfsumme und wo jeder den anderen "
               L"zum exakt selben Zeitstempel sah (Ping und Playout heben sich heraus)."));
        add(K::Header, tr(L"Packets per second", L"Pakete pro Sekunde"), L"");
        add(K::DiagStates, tr(L"States / s", L"Zustände / s"),
            tr(L"Unreliable state messages out / in over the last whole second: Ped, Vehicle, Combat, World.",
               L"Unzuverlässige Zustände aus / ein in der letzten ganzen Sekunde: Figur, Auto, Kampf, Welt."));
        add(K::DiagEvents, tr(L"Events & net / s", L"Ereignisse & Netz / s"),
            tr(L"Reliable events out / in, control packets (Ping/Pong/Handshake), retransmits, dropped packets and "
               L"S1.8 bandwidth budget holds in the last whole second.",
               L"Zuverlässige Ereignisse aus / ein, Steuerpakete (Ping/Pong/Handshake), neu gesendete, verworfene "
               L"Pakete und S1.8-Budget-Warteschlangen in der letzten ganzen Sekunde."));
        add(K::DiagPerf, tr(L"Frame time", L"Leistung (Frame)"),
            tr(L"Average and peak LuzLink script tick duration in the last second. Target budget (S12.5): under "
               L"1.0 ms per frame.",
               L"Durchschnittliche und maximale Rechenzeit von LuzLink pro Bild in der letzten Sekunde. Zielbudget "
               L"(S12.5): unter 1,0 ms pro Frame."));
        add(K::DiagAppearance, tr(L"Appearance (S2.6)", L"Aussehen (S2.6)"),
            tr(L"Synchronises outfit hash, equipped kits (clothing, hair, tattoos, jewelry, glasses) and dynamic "
               L"surface state (dirt, wetness, sweat, blood) directly on the puppet ped without touching story "
               L"PERSCHAR records.",
               L"Synchronisiert Outfit-Hash, ausgerüstete Kits (Kleidung, Frisur, Tattoos, Schmuck, Brille) sowie "
               L"Dreck, Nässe, Schweiß und Blut direkt auf der Puppe — ohne Story-PERSCHAR-Daten zu verändern."));
        add(K::DiagEntities, tr(L"Shared world (S3.1)", L"Geteilte Welt (S3.1)"),
            tr(L"Shared vehicles, peds, objects, pickups and host-pinned mission entities with full vehicle mod items, "
               L"ped outfit kits, ownership handoff and 140/150 m interest radius.",
               L"Geteilte Fahrzeuge, Peds, Objekte, Pickups und Host-gebundene Missions-Entities mit vollen "
               L"Fahrzeug-Mods, Ped-Outfit-Kits, Besitzübergabe und 140/150-m-Interessenradius."));
        add(K::DiagTraffic, tr(L"Traffic & peds (S3.3)", L"Verkehr & Passanten (S3.3)"),
            tr(L"Near-range ambient traffic & pedestrian sharing (115/130 m hysteresis): host shares a Pacer-scaled "
               L"budget of nearby ambient cars and peds via S3.1 while the guest suppresses local spawns with "
               L"persistent density caps. Falls back cleanly to local traffic when split or disconnected.",
               L"Geteilter Nahbereichs-Verkehr & Passanten (115/130-m-Hysterese): Der Host teilt ein Pacer-skaliertes "
               L"Kontingent naher Autos und Passanten über S3.1, während der Gast lokale Zufallsspawns per "
               L"persistenter Dichte-Obergrenze drosselt. Bei Trennung sofort lokaler Verkehr."));
        add(K::DiagWanted, tr(L"Wanted & police (S3.4)", L"Fahndung & Polizei (S3.4)"),
            tr(L"Realistic co-op wanted sync: couples stars only when committing crimes together (within the wanted "
               L"radius or in the same vehicle). Far apart, each player keeps independent stars and local police.",
               L"Realistische Koop-Fahndung: koppelt Sterne nur, wenn ihr zusammen Verbrechen begeht (im "
               L"Fahndungs-Radius oder im selben Auto). Weit auseinander hat jeder eigene Sterne und lokale Polizei."));
        add(K::DiagWorldProps, tr(L"Doors & pickups (S3.5/S3.6)", L"Türen & Pickups (S3.5/S3.6)"),
            tr(L"Synchronises changed doors, gates and barriers (64-door override ring + join snapshot, host-pinned "
               L"mission doors), owner-first pickup claims/grants and broken shared props via Ev::WorldProp (21).",
               L"Synchronisiert geänderte Türen, Tore und Schranken (64er-Ring + Beitritts-Snapshot, Missions-Türen "
               L"beim Host), Owner-First-Pickup-Vergabe und zerstörte geteilte Objekte über Ev::WorldProp (21)."));
        add(K::DiagExplosions, tr(L"Explosions & fires (S3.7)", L"Explosionen & Feuer (S3.7)"),
            tr(L"Authoritative explosions (safe visual/audio/shake by default, optional remote damage), TTL script "
               L"fires and entity fire sync via Ev::ProjectileExplosion (18) without chain reactions.",
               L"Autoritative Explosionen (Standard sicher ohne Fremdschaden, optional mit Schaden), TTL-Skript-Feuer "
               L"und Entity-Feuer über Ev::ProjectileExplosion (18) ohne Doppel-Kettenreaktion."));
        add(K::DiagWorldState, tr(L"World state & IPLs (S3.9)", L"Weltzustand & IPLs (S3.9)"),
            tr(L"Host-to-guest runtime world state via Ev::WorldState (31): 64-bit IPL table, interior entity sets "
               L"and story flow digest with automatic guest baseline restore on leave.",
               L"Host→Gast Laufzeit-Weltzustand über Ev::WorldState (31): 64-Bit-IPL-Tabelle, Interior-EntitySets "
               L"und Story-Flow-Digest mit automatischer Rückstellung beim Verlassen."));
        add(K::DiagStreaming, tr(L"Streaming & distance (S3.10)", L"Streaming & Entfernung (S3.10)"),
            tr(L"Parks the partner puppet beyond 320 m (280 m re-entry hysteresis), pre-loads ground collision via "
               L"REQUEST_COLLISION_AT_COORD, shows a far map blip and throttles to 1 Hz Msg::FarPresence (14).",
               L"Parkt die Partner-Puppe ab > 320 m (280-m-Hysterese), lädt Bodenkollision per "
               L"REQUEST_COLLISION_AT_COORD nach, zeigt einen Fern-Blip und drosselt auf 1 Hz Msg::FarPresence (14)."));
        add(K::DiagComms, tr(L"Map & chat (S10)", L"Karte & Chat (S10)"),
            tr(L"Partner blip, shared waypoint and chat over Ev::Comms (22): messages sent/received and what was "
               L"dropped (too fast, stale, malformed).",
               L"Partner-Blip, gemeinsamer Wegpunkt und Chat über Ev::Comms (22): gesendet/empfangen und was "
               L"verworfen wurde (zu schnell, veraltet, fehlerhaft)."));
        add(K::DiagMeet, tr(L"Connecting (S1.10)", L"Verbinden (S1.10)"),
            tr(L"Public servers answered / were asked, hole punches sent / received and LAN beacons sent. The invite and "
               L"return codes are never written to logs.",
               L"Öffentliche Server geantwortet / gefragt, Punch-Pakete gesendet / empfangen und LAN-Meldungen gesendet. "
               L"Einladungs- und Antwortcodes werden nie in Protokolle geschrieben."));
        add(K::DiagGunplay, tr(L"Combat (S5.2–S5.4)", L"Kampf (S5.2–S5.4)"),
            tr(L"The partner's weapon, aiming stance, shots and thrown or launched projectiles (sub-tags 5/6 of "
               L"Ev::ProjectileExplosion; the thrower alone sends the blast).",
               L"Waffe, Zielhaltung, Schüsse und geworfene oder abgefeuerte Geschosse des Partners (Sub-Tags 5/6 von "
               L"Ev::ProjectileExplosion; die Explosion schickt allein der Werfer)."));
        add(K::DiagCombat, tr(L"Damage & melee (S5.5/S5.6)", L"Kampf & Nahkampf (S5.5/S5.6)"),
            tr(L"Authoritative hits on shared NPCs and partner (6-zone armour, friendly fire S5.9), reliable NPC "
               L"death confirmation (S5.7) and melee/takedown sync over Ev::Damage (15), Ev::Melee (19) & "
               L"Msg::AimOrMelee (13).",
               L"Autoritative Treffer auf geteilte NPCs und Partner (6-Zonen-Rüstung, Friendly Fire S5.9), "
               L"zuverlässige NPC-Todesbestätigung (S5.7) sowie Nahkampf/Takedowns über Ev::Damage (15), "
               L"Ev::Melee (19) & Msg::AimOrMelee (13)."));
        add(K::DiagDowned, tr(L"Downed & reload (S5.8/S5.10)", L"Niederschlag & Nachladen (S5.8/S5.10)"),
            tr(L"Pre-Wasted knockdown with 30 s bleedout, 2 s E-hold partner revive (< 2.5 m), SkyCam co-op respawn "
               L"over Ev::Downed (16), plus puppet reload replay and weapon-wheel slow-mo guard (S5.10).",
               L"Niederschlag vor Wasted mit 30-s-Timer, 2-s-Wiederbeleben per E-Taste (< 2,5 m), SkyCam-Koop-Respawn "
               L"über Ev::Downed (16) sowie Puppen-Nachladen und Waffenrad-Zeitlupen-Schutz (S5.10)."));
        add(K::DiagVehicles, tr(L"Vehicles & riding (S4.2/S4.3)", L"Fahrzeuge & Mitfahren (S4.2/S4.3)"),
            tr(L"Passenger boarding redirect, owner-authoritative seat arbitration, drive-by sync ignoring the shared "
               L"vehicle hull, empty-driver ownership takeover and cooperative driver swap via Ev::VehicleAction (17).",
               L"Beifahrer-Weiterleitung, besitzer-autoritative Sitzvergabe, Drive-by ohne Fahrzeug-Eigenkollision, "
               L"nahtlose Fahrer-Übernahme und kooperativer Fahrersitz-Tausch über Ev::VehicleAction (17)."));
        add(K::DiagVehDetail, tr(L"Vehicle details & types (S4.4–S4.7)", L"Fahrzeugdetails & Typen (S4.4–S4.7)"),
            tr(L"Live appearance watcher, bidirectional tyre/window/door/engine damage & explosions, lights/highbeam/"
               L"indicators/horn and type-specific physics profiles via Msg::VehicleDetail (12) & Ev::VehicleAction (17).",
               L"Live-Aussehen-Watcher, beidseitiger Reifen-/Scheiben-/Tür-/Motorschaden & Explosionen, Licht/Fernlicht/"
               L"Blinker/Hupe sowie fahrzeugtypspezifische Profile über Msg::VehicleDetail (12) & Ev::VehicleAction (17)."));
        add(K::DiagVehOwner, tr(L"Personal cars & carjacking (S4.9/S4.10)", L"Eigene Autos & Klauen (S4.9/S4.10)"),
            tr(L"Personal/garage vehicle bring-along, partner access policy (Everyone / Passengers only / Locked) and "
               L"synchronised NPC carjacking handoff with flee/combat reaction via Ev::VehicleAction (17) sub-tags 15..18.",
               L"Eigenes Garagen-Fahrzeug mitbringen, Partner-Zugriffsschutz (Alle / Nur Beifahrer / Gesperrt) und "
               L"synchronisiertes NPC-Auto-Klauen mit Flucht-/Kampfreaktion über Ev::VehicleAction (17) Sub-Tags 15..18."));
        add(K::DiagRobbery, tr(L"Robberies & hostages (S6.1–S6.5)", L"Überfälle & Geiseln (S6.1–S6.5)"),
            tr(L"Co-op store robbery state machine, 2★ wanted alarm coupling, bystander hostages, atomic 50/50 cash "
               L"split (via LuzHook setStoryCash) and coordinated hideout/disguise escape over Ev::Robbery (23).",
               L"Koop-Ladenüberfall-Zustandsautomat, 2★-Fahndungskopplung, Geiseln/Einschüchtern, atomare 50/50-Beute "
               L"(über LuzHook setStoryCash) und abgestimmte Versteck-/Tarnungs-Flucht über Ev::Robbery (23)."));
        add(K::DiagEconomy, tr(L"Economy, properties & inventory (S7)", L"Wirtschaft, Immobilien & Inventar (S7)"),
            tr(L"Cash transfers & guest co-op profile (S7.1), shared safehouses & 4 garage slots (S7.6) and "
               L"verified co-op inventory items & partner sharing (S7.7) over Ev::Economy (24).",
               L"Geld-Transfers & Gast-Koop-Profil (S7.1), geteilte Unterkünfte & 4 Garagen-Slots (S7.6) sowie "
               L"verifiziertes Koop-Inventar & Partner-Übergabe (S7.7) über Ev::Economy (24)."));
        add(K::DiagShops, tr(L"Shops, weapon mods & workshops (S7.2/S7.4–S7.6)", L"Läden, Aufsätze & Werkstatt (S7.2/S7.4–S7.6)"),
            tr(L"Free co-op shopping & F4 fallbacks (S7.2), weapon attachments/finishes & flashlight sync (S7.4), "
               L"live workshop repair/wash/tuning (S7.5), cooperative sleep & 4-slot garage (S7.6) on Ev::Economy (24).",
               L"Freies Einkaufen & F4-Fallbacks (S7.2), Waffen-Aufsätze/Finishes & Taschenlampe (S7.4), "
               L"Werkstatt-Reparatur/-Wäsche/-Tuning (S7.5), gemeinsames Schlafen & 4-Platz-Garage (S7.6) über Ev::Economy (24)."));
        add(K::DiagMission, tr(L"Story mission start & save (S8.2/3/5/10)", L"Mission, Fern-Entities & Save (S8.2/3/5/10)"),
            tr(L"Host mission detection (2 Hz), 250 m far-mission adoption (S8.3), character switch mode (S8.5), "
               L"guest solo-trigger suppression and coordinated co-op save checkpoints (S8.10) on Ev::MissionState (28).",
               L"Host-Missions-Erkennung (2 Hz), 250-m-Fern-Missions-Entities (S8.3), Figurenwechsel-Modus (S8.5), "
               L"Gast-Stillhalten und koordinierte Koop-Speicherpunkte (S8.10) über Ev::MissionState (28)."));
        add(K::DiagDialogue, tr(L"Dialogues & phone calls (S8.6)", L"Dialoge & Anrufe (S8.6)"),
            tr(L"Synced mission/story dialogues, bottom-center subtitle bar, partner-on-phone badge and optional "
               L"puppet speech replay over Ev::Dialogue (29).",
               L"Synchronisierte Story-/Missionsdialoge, Untertitel-Leiste, „Partner telefoniert“-Hinweis und "
               L"optionales Puppen-Speech-Replay über Ev::Dialogue (29)."));
        add(K::DiagStoryCoop, tr(L"Story co-op (S8.1*/S8.4*/S8.7–S8.9)", L"Story-Koop (S8.1*/S8.4*/S8.7–S8.9)"),
            tr(L"H10 guest autosave guard & F9 staging, S8.4 companion hints & 500 ms cutscene release, S8.7 fwAnimScene "
               L"lockstep/curtain, S8.8 mission blips/checkpoints and S8.9 auto-spectator camera over Msg::StorySync (16).",
               L"H10 Gast-Autosave-Schutz & F9-Staging, S8.4 Begleiter-Hinweise & 500-ms-Cutscene-Freigabe, S8.7 "
               L"fwAnimScene-Lockstep/Kino-Blende, S8.8 Missionsziele/Checkpoints und S8.9 Auto-Zuschau-Kamera über Msg::StorySync (16)."));
        add(K::DiagPresence, tr(L"Interiors & side activities (S9.2/S9.3)", L"Innenräume & Nebenaktivitäten (S9.2/S9.3)"),
            tr(L"RAGE interior pre-pinning, doorway portal-tracker refresh (FORCE_ROOM_FOR_ENTITY + RESET_ENTITY_ALPHA) and "
               L"independent parallel side activities with 30 s invites over Ev::Presence (25).",
               L"RAGE-Innenraum-Vorladen, Türschwellen-Portal-Refresh (FORCE_ROOM_FOR_ENTITY + RESET_ENTITY_ALPHA) und "
               L"unabhängige parallele Nebenaktivitäten mit 30-s-Einladungen über Ev::Presence (25)."));
        add(K::DiagPresentation, tr(L"Presentation & transitions (S11.2/S11.3)", L"Präsentation & Übergänge (S11.2/S11.3)"),
            tr(L"SkyCam 3-hop switch colour grade, hop flash, synthesized whoosh audio, optional FX2 PostFX hash and "
               L"smooth puppet alpha / screen fade transitions on spawn, revive, checkpoint and disconnect.",
               L"SkyCam-3-Sprung-Wechselfilter, Hop-Impulse, Whoosh-Ton, optionaler FX2-PostFX-Hash sowie sanfte "
               L"Puppen-Alpha- und Bildschirm-Übergänge bei Spawn, Revive, Checkpoint und Verbindungsabbruch."));
        add(K::DiagLookSpeech, tr(L"Look, speech & switch guard (S2.5/2.8/8.5)", L"Blick, Stimme & Switch-Schutz (S2.5/2.8/8.5)"),
            tr(L"Smoothed S2.5 head/eye-contact IK, repaired S2.8 ambient speech over Ev::Speech (12) and S8.5 solo switch blocking.",
               L"Geglättete S2.5-Kopf-/Blickkontakt-IK, reparierte S2.8-Stimme über Ev::Speech (12) und S8.5-Solo-Switch-Schutz."));
        add(K::DiagDiscord, tr(L"Discord RPC & invites (S13)", L"Discord RPC & Einladungen (S13)"),
            tr(L"Native Win32 named-pipe IPC (\\\\.\\pipe\\discord-ipc-0..9), live GTA VI co-op activity, Ask-to-Join & 1-click LZ-... Direct-Join.",
               L"Native Win32-Named-Pipe-IPC (\\\\.\\pipe\\discord-ipc-0..9), Live-GTA-VI-Aktivität, Beitrittsanfragen & 1-Klick-LZ-…-Direktbeitritt."));
        add(K::DiagInteraction, tr(L"Target focus & interactions (S14)", L"Ziel-Fokus & Interaktionen (S14)"),
            tr(L"Native LT target-focus detection, Native-Anchor corner menu, optional _UI_PROMPT_* bridge and Ev::Interaction (32) counters.",
               L"Native LT-Fokus-Erkennung, Native-Anchor-Eckmenü, optionale _UI_PROMPT_*-Brücke und Ev::Interaction (32)-Zähler."));
        add(K::DiagMapUi, tr(L"Map UI & dual waypoints (S16)", L"Karten-UI & Wegpunkte (S16)"),
            tr(L"Independent dual waypoints, lossless passenger minimap adoption, passive SEH g_pauseMap probe (+0x490/+0x4BC/+0x430) and Ev::MapUi (33).",
               L"Unabhängige Dual-Wegpunkte, verlustfreie Beifahrer-Minimap-Übernahme, passive SEH-g_pauseMap-Sonde (+0x490/+0x4BC/+0x430) und Ev::MapUi (33)."));
        add(K::DiagPhoneTrade, tr(L"Phone trade & BuckMe (S15)", L"Handy-Handel & BuckMe (S15)"),
            tr(L"Live smartphone/BuckMe state (g_uiBindingRoots), O(1) bank_checking vs pocket balances, atomic escrow counters and Ev::PhoneTrade (34).",
               L"Live-Handy-/BuckMe-Status (g_uiBindingRoots), O(1)-Konto/Bargeld-Split, atomare Treuhand-Zähler und Ev::PhoneTrade (34)."));
        add(K::Header, tr(L"Tools", L"Werkzeuge"), L"");
        add(K::DiagNetLog, tr(L"Net log (CSV)", L"Netz-Log (CSV)"),
            tr(L"Writes one CSV line per second with all packet types and sync stats to mods\\Luz\\LuzLink\\"
               L"netlog-*.csv (keeps the newest 10 files).",
               L"Schreibt pro Sekunde eine CSV-Zeile mit allen Paketarten und Sync-Werten nach mods\\Luz\\LuzLink\\"
               L"netlog-*.csv (behält die neuesten 10 Dateien)."));
        add(K::DiagSave, tr(L"Save diagnostic snapshot", L"Diagnose-Bericht speichern"),
            tr(L"Writes the last 60 seconds of per-second traffic, notable events, compatibility and sync status "
               L"to mods\\Luz\\LuzLink\\diag-*.txt.",
               L"Schreibt die letzten 60 Sekunden Paketarten/s, Vorfälle, Kompatibilität und Sync-Status sofort nach "
               L"mods\\Luz\\LuzLink\\diag-*.txt."));
        add(K::DiagResync, tr(L"Resync world now (S12.6)", L"Welt neu abgleichen (S12.6)"),
            tr(L"Requests a targeted Ev::Resync (26) refresh of world time/weather, roles, IPLs and S3.1 entity "
               L"deltas without disconnecting or teleporting you. Also triggers automatically after 2 consecutive "
               L"5 s DESYNC checks.",
               L"Fordert über Ev::Resync (26) gezielt Weltzeit/-wetter, Rollen, IPLs und S3.1-Entity-Deltas nach, "
               L"ohne die Sitzung zu trennen oder dich zu teleportieren. Läuft auch automatisch nach 2× 5-s-DESYNC."));
        add(K::DiagSimLine, tr(L"Simulated line (session)", L"Simulierte Leitung (Sitzung)"),
            tr(L"Applies artificial lag, jitter and packet loss to the real UDP session (off, LAN, DSL, far, poor) "
               L"to reproduce network issues on demand. Resets to off on game restart.",
               L"Legt künstliche Latenz, Jitter und Paketverlust auf die echte UDP-Sitzung (aus, LAN, DSL, Fern, "
               L"Schlecht), um Netzfehler gezielt nachzustellen. Nach Spielneustart wieder aus."));
        add(K::Header, tr(L"Previews", L"Vorschau"), L"");
        add(K::PreviewSkyCam, tr(L"Preview SkyCam FX & audio (S11.2)", L"SkyCam-Effekt & Ton testen (S11.2)"),
            tr(L"Runs a 3-hop SkyCam flight above your current spot to preview the switch colour grade, hop flashes and "
               L"synthesized whoosh audio (also works offline).",
               L"Startet einen 3-Sprung-SkyCam-Flug über deiner Position, um Wechselfilter, Hop-Lichtimpulse und "
               L"Whoosh-Ton direkt zu prüfen (funktioniert auch offline)."));
        add(K::PreviewTransition, tr(L"Preview smooth transition (S11.3)", L"Sanften Übergang testen (S11.3)"),
            tr(L"Cycles through smooth Revive, Checkpoint and Disconnect fade transitions (plus puppet alpha fade-in if "
               L"active).",
               L"Wechselt reihum durch die sanften Wiederbelebungs-, Checkpoint- und Trennungs-Übergänge (inkl. "
               L"Puppen-Alpha-Einblenden)."));
        if (connected) {
            add(K::Header, tr(L"Test actions", L"Testaktionen"), L"");
            if (view_->missionEnabled && !view_->guest) {
                        add(K::MissionToggleTest,
                            view_->missionStats.phase != MissionPhase::Idle
                                ? tr(L"End test mission (S8.2)", L"Test-Mission beenden (S8.2)")
                                : tr(L"Start test mission (S8.2)", L"Test-Mission starten (S8.2)"),
                            tr(L"Manually toggles a co-op mission session over Ev::MissionState (28) to test guest "
                               L"suppression and the SkyCam mission flight invite.",
                               L"Startet oder beendet manuell eine Koop-Test-Mission über Ev::MissionState (28), um "
                               L"Gast-Stillhalten und die SkyCam-Flug-Einladung zu prüfen."));
            }
                if (view_->dlgEnabled) {
                    add(K::DialogueTestLine, tr(L"Send test dialogue line (S8.6)", L"Test-Dialogzeile senden (S8.6)"),
                        tr(L"Sends a sample subtitle & speech context over Ev::Dialogue (29) to verify the subtitle "
                           L"overlay and optional puppet speech replay.",
                           L"Sendet eine Beispiel-Dialogzeile mit Speech-Kontext über Ev::Dialogue (29), um das "
                           L"Untertitel-Overlay und das optionale Puppen-Speech-Replay zu prüfen."));
                }
                if (view_->speechEnabled) {
                    add(K::SpeechTestLine, tr(L"Send test speech line (S2.8)", L"Test-Sprachzeile senden (S2.8)"),
                        tr(L"Sends a verified ambient speech context over Ev::Speech (12) using RAGE VI speech parameters to test puppet audio.",
                           L"Sendet einen Ambient-Speech-Kontext über Ev::Speech (12) mit verifizierten RAGE-VI-Parametern zum Hörtest an der Puppe."));
                }
            if (!view_->guest) {
                    add(K::StoryCutsceneToggle,
                        view_->storyCoopStats.cutsceneMode != CutscenePlaybackMode::Idle
                            ? tr(L"End test cutscene (S8.7)", L"Test-Cutscene beenden (S8.7)")
                            : tr(L"Start test cutscene (S8.7)", L"Test-Cutscene starten (S8.7)"),
                        tr(L"Starts or ends a synced cutscene over Ev::Cutscene (30) to verify curtain/lockstep and puppet release.",
                           L"Startet oder beendet eine synchronisierte Cutscene über Ev::Cutscene (30) zum Prüfen von Blende/Lockstep und Puppenfreigabe."));
            }
        }
    } else {
        add(K::Header, tr(L"You", L"Du"), L"");
        add(K::Name, tr(L"Your name", L"Dein Name"),
            tr(L"What your partner sees over you and in their messages. Enter saves it.",
               L"Was dein Mitspieler über dir und in seinen Meldungen sieht. Enter speichert."));
        add(K::FriendsOnline, tr(L"Show friends I am online", L"Freunden zeigen, dass ich online bin"),
            tr(L"While the game runs, your friends see you as online, hosting or playing, and you see them. Found "
               L"over the public BitTorrent network with a key only the two of you have. Off: nobody sees you, and "
               L"you see nobody.",
               L"Solange das Spiel läuft, sehen deine Freunde dich als online, hostend oder spielend, und du siehst "
               L"sie. Gefunden übers öffentliche BitTorrent-Netz mit einem Schlüssel, den nur ihr zwei habt. Aus: "
               L"niemand sieht dich, und du siehst niemanden."));
        add(K::FriendsOn, tr(L"Remember who I played with", L"Mitspieler als Freunde merken"),
            tr(L"After a game your partner goes on the friend list (Play tab), when both have this on: next time one "
               L"press each, no code. Stored only on this PC, protected for your Windows user (friends.dat).",
               L"Nach einem Spiel kommt dein Mitspieler in die Freundesliste (Tab Spielen), wenn beide das an haben: "
               L"nächstes Mal je ein Druck, kein Code. Nur auf diesem PC gespeichert, geschützt für deinen "
               L"Windows-Benutzer (friends.dat)."));
        add(K::Header, tr(L"Network", L"Netz"), L"");
        add(K::Port, tr(L"Port when hosting", L"Port beim Hosten"),
            tr(L"The UDP port you host on (default 27315). Taken: the next nine are tried. Enter saves it; it counts "
               L"from the next session.",
               L"Der UDP-Port, auf dem du hostest (Standard 27315). Belegt: die nächsten neun werden versucht. Enter "
               L"speichert; gilt ab der nächsten Sitzung."));
        add(K::NetLan, tr(L"Find each other on the LAN", L"Im Netz suchen"),
            tr(L"A waiting host announces itself to the local network once a second (port 27314); the card lists such "
               L"hosts.",
               L"Ein wartender Host meldet sich einmal pro Sekunde im lokalen Netz (Port 27314); die Karte zeigt solche "
               L"Hosts an."));
        add(K::NetUpnp, tr(L"Open the router's port", L"Router-Port öffnen"),
            tr(L"When hosting, asks your router (NAT-PMP, UPnP) to forward the port for one hour, renewed while the "
               L"session runs and taken back when you leave.",
               L"Bittet beim Hosten den Router (NAT-PMP, UPnP), den Port für eine Stunde weiterzuleiten; erneuert, "
               L"solange die Sitzung läuft, und beim Verlassen zurückgenommen."));
        add(K::NetIpv6, tr(L"Use IPv6", L"IPv6 nutzen"),
            tr(L"Puts your IPv6 address into the invite code and tries the host's. Often works without any router "
               L"setting.",
               L"Nimmt deine IPv6-Adresse in den Einladungscode auf und versucht die des Hosts. Klappt oft ohne jede "
               L"Router-Einstellung."));
        add(K::Header, tr(L"Display", L"Anzeige"), L"");
        add(K::Panel, tr(L"Status pill", L"Statusanzeige"),
            tr(L"Top left while the card is closed: partner, ping, state.",
               L"Oben links bei geschlossener Karte: Mitspieler, Ping, Zustand."));
        add(K::Tags, tr(L"Name tag", L"Namensschild"),
            tr(L"Your partner's name and distance over their head.", L"Name und Entfernung über dem Mitspieler."));
        add(K::HudPartner, tr(L"Partner widget", L"Partner-Anzeige"),
            tr(L"Top left while the card is closed: your partner's lead, health, armour, distance and direction.",
               L"Oben links bei geschlossener Karte: Figur, Leben, Rüstung, Entfernung und Richtung des Mitspielers."));
        add(K::HudEdgeArrows, tr(L"Screen-edge compass arrows (S10.8)", L"Bildschirmrand-Kompasspfeile (S10.8)"),
            tr(L"Subtle directional badge at the screen edge whenever your partner or an active 3D ping is outside "
               L"your field of view.",
               L"Dezenter Richtungspfeil am Bildschirmrand, sobald dein Partner oder ein aktiver 3D-Ping außerhalb "
               L"deines Sichtfelds liegt."));
        add(K::SkyCamFx, tr(L"SkyCam switch filter (S11.2)", L"SkyCam-Wechselfilter (S11.2)"),
            tr(L"Cinematic colour grade, edge vignette and hop flash pulses during the 3-hop SkyCam flight (plus "
               L"optional [hud] skycam_postfx_hash in LuzLink.ini).",
               L"Cineastischer Farbfilter, Rand-Vignette und Hop-Lichtimpulse beim 3-Sprung-SkyCam-Flug (plus "
               L"optionalem [hud] skycam_postfx_hash in LuzLink.ini)."));
        add(K::SkyCamSound, tr(L"SkyCam 3-hop whoosh audio (S11.2)", L"SkyCam-3-Sprung-Whoosh-Ton (S11.2)"),
            tr(L"Synthesized 3-hop ascend, pan and descend whoosh cues during SkyCam flights (zero game soundbank risk).",
               L"Synthetisierte 3-Sprung-Aufstiegs-, Schwenk- und Abstiegs-Whoosh-Töne beim SkyCam-Flug (ohne "
               L"Soundbank-Risiko)."));
        add(K::Transitions, tr(L"Smooth alpha & fade transitions (S11.3)", L"Sanfte Alpha-/Fade-Übergänge (S11.3)"),
            tr(L"Fades the partner puppet smoothly in/out on spawn, far re-entry and disconnect, with smooth screen "
               L"transitions on revive, checkpoint and body restore.",
               L"Blendet die Partner-Puppe bei Spawn, Fern-Rückkehr und Trennung weich ein/aus, mit sanften "
               L"Bildschirm-Übergängen bei Revive, Checkpoint und Figur-Rückkehr."));
        add(K::SkyCamPostFxTrace, tr(L"PostFX live hash tracer (S11.2)", L"PostFX-Live-Hash-Tracer (S11.2)"),
            tr(L"Hooks AnimPostFx_Play (0x00B2CB00) to trace real GTA VI character-switch PostFX hashes into LuzHook.log.",
               L"Hookt AnimPostFx_Play (0x00B2CB00) und protokolliert echte GTA-VI-Charakterwechsel-PostFX-Hashes in LuzHook.log."));
        add(K::SkyCamPostFxApply, tr(L"Save traced PostFX hash", L"Getraceten PostFX-Hash übernehmen"),
            tr(L"Saves the last traced switch PostFX hash (or verified CamPushInNeutral 0x15B714F1) to [hud] skycam_postfx_hash.",
               L"Speichert den zuletzt getraceten Switch-PostFX-Hash (oder verifiziertes CamPushInNeutral 0x15B714F1) in [hud] skycam_postfx_hash."));
        add(K::LookEnabled, tr(L"Look & head IK (S2.5)", L"Blick & Kopf-IK (S2.5)"),
            tr(L"Smoothly turns the partner puppet's head toward their camera gaze (direct eye-contact IK on you) while yielding to S5.3 aiming.",
               L"Dreht den Kopf der Partner-Puppe weich in ihre Kamerarichtung (Blickkontakt-IK auf dich) und gibt beim S5.3-Zielen nach."));
        add(K::SpeechEnabled, tr(L"Ambient speech sync (S2.8)", L"Stimme / Ambient Speech (S2.8)"),
            tr(L"Replays partner ambient speech lines within 35 m over Ev::Speech (12) using verified RAGE VI speech parameters.",
               L"Spielt Ambient-Sprachzeilen des Partners innerhalb von 35 m über Ev::Speech (12) mit verifizierten RAGE-VI-Parametern ab."));
        add(K::Header, tr(L"Map & chat (S10)", L"Karte & Chat (S10)"), L"");
        add(K::CommsBlip, tr(L"Partner blip", L"Partner-Blip"),
            tr(L"A dot for your partner on the minimap and the world map, also when far away.",
               L"Ein Punkt für den Mitspieler auf Minimap und Weltkarte, auch wenn er weit weg ist."));
        add(K::CommsColour, tr(L"Blip in the lead's colour", L"Blip in Figurenfarbe"),
            tr(L"Jason blue, Lucia orange. Off: the game's own blip colour.",
               L"Jason blau, Lucia orange. Aus: die normale Blip-Farbe des Spiels."));
        add(K::CommsWaypoint, tr(L"Shared waypoint", L"Gemeinsamer Wegpunkt"),
            tr(L"Your map waypoint goes to your partner. Marker: theirs shows as an extra blip. Adopt: it becomes "
               L"your own waypoint with a route (Enter: off, marker, adopt).",
               L"Dein Karten-Wegpunkt geht an den Mitspieler. Marker: seiner erscheint als eigener Blip. Übernehmen: "
               L"er wird dein Wegpunkt mit Route (Enter: aus, Marker, Übernehmen)."));
        add(K::CommsChat, tr(L"Text chat", L"Text-Chat"),
            tr(L"Short messages with your partner; the chat key (default Y) opens the line while driving or walking.",
               L"Kurznachrichten mit dem Mitspieler; die Chat-Taste (Standard Y) öffnet die Zeile beim Fahren oder "
               L"Laufen."));
        add(K::CommsPings, tr(L"3D world pings (S10.4)", L"3D-Welt-Pings (S10.4)"),
            tr(L"Short keypress (default B) marks the looked-at world point or shared entity for 6 s over Ev::Comms "
               L"(Sub-Tag 4); double-tap upgrades to Danger.",
               L"Kurzer Tastendruck (Standard B) markiert Kamerapunkt oder geteilte Entity für 6 s über Ev::Comms "
               L"(Sub-Tag 4); Doppel-Tipp setzt Gefahren-Ping."));
        add(K::CommsPingSound, tr(L"3D ping sound (S10.4)", L"3D-Ping-Ton (S10.4)"),
            tr(L"Plays a brief non-blocking chime whenever you or your partner places a 3D ping.",
               L"Spielt einen kurzen, nicht-blockierenden Hinweiston ab, sobald du oder dein Partner einen 3D-Ping setzt."));
        add(K::Header, tr(L"Session", L"Sitzung"), L"");
        add(K::Upload, tr(L"Upload limit", L"Upload-Grenze"),
            tr(L"At most this much for states each second (Enter: off, 16, 32, 64, 128 kB/s). For a weak upload: "
               L"what does not fit waits a frame, the least important first. LuzLink needs about 3 kB/s today.",
               L"Höchstens so viel pro Sekunde für Zustände (Enter: aus, 16, 32, 64, 128 kB/s). Für schwachen "
               L"Upload: Was nicht passt, wartet ein Bild, das Unwichtigste zuerst. LuzLink braucht heute etwa 3 kB/s."));
        add(K::Resume, tr(L"Resume after a restart", L"Nach Neustart fortsetzen"),
            tr(L"Restarted the game (or it crashed) within 15 minutes of a session: LuzLink hosts again, or joins "
               L"the same host again with the flight, as soon as you are in the world. Leaving on purpose ends it.",
               L"Spiel neu gestartet (oder abgestürzt) innerhalb von 15 Minuten nach einer Sitzung: LuzLink hostet "
               L"wieder bzw. tritt demselben Host mit dem Flug wieder bei, sobald du in der Welt bist. Absichtlich "
               L"verlassen beendet das."));
        add(K::PreflightWarnSetting, tr(L"Pre-connect save & unlock notice", L"Vorab-Speicher- & Freischalthinweis"),
            tr(L"Shows a 1x per-session save reminder, 1-click backup/quicksave and Jason/Lucia story-switch check "
               L"before your first connection.",
               L"Zeigt 1× pro Spielstart den Speicherhinweis, 1-Klick-Backup/Schnellspeichern und den "
               L"Jason/Lucia-Freischaltcheck vor dem ersten Verbinden."));
        add(K::PreflightExpUnlock, tr(L"Experimental co-op unlock (safe bypass)", L"Experimenteller Koop-Unlock (Sicherer Bypass)"),
            tr(L"Allows hosting/joining even before Jason/Lucia switching is unlocked in story mode (automatic save "
               L"backup + safe T32 spawned partner ped without modifying story PERSCHAR records).",
               L"Erlaubt Hosten/Beitreten schon vor Freischaltung des Jason/Lucia-Wechsels im Storymodus "
               L"(automatisches Backup + sicherer eigener T32-Puppen-Spawn ohne Story-PERSCHAR-Eingriff)."));
        add(K::PreflightExpRamSwitch, tr(L"Expert: RAM protagonist-switch flag", L"Experte: RAM-Wechsel-Flag (temporär)"),
            tr(L"Temporarily sets the protagonist-switch availability flag ([0xA94B7A8]+0x13C = 1) in RAM until "
               L"restart/reload. Requires a save backup first and restores the original byte on unload.",
               L"Setzt das Figurenwechsel-Flag ([0xA94B7A8]+0x13C = 1) temporär im RAM bis Neustart/Reload. "
               L"Erfordert zuerst ein Backup und stellt beim Entladen den Originalwert wieder her."));
        add(K::Header, tr(L"World & Police (S3.4)", L"Welt & Polizei (S3.4)"), L"");
        add(K::WantedMode, tr(L"Wanted sync", L"Fahndungs-Sync"),
            tr(L"Proximity (realistic): share wanted stars only when committing crimes together or in the same "
               L"vehicle; far apart each player has their own wanted level. Always: classic global co-op wanted. "
               L"Off: completely separate.",
               L"Nahbereich (Realistisch): gemeinsame Fahndung nur, wenn ihr zusammen Verbrechen begeht oder im "
               L"selben Auto sitzt; weit auseinander hat jeder seine eigene Fahndung. Immer: global geteilt. "
               L"Aus: komplett getrennt."));
        add(K::WantedRadius, tr(L"Wanted radius", L"Fahndungs-Radius"),
            tr(L"Distance within which a crime couples both players into a joint police chase (Enter: 80, 120, 180, "
               L"250 m). Splitting farther than radius + 60 m decouples into separate chases without clearing stars.",
               L"Abstand, in dem ein Verbrechen beide in eine gemeinsame Fahndung koppelt (Enter: 80, 120, 180, "
               L"250 m). Trennt ihr euch über Radius + 60 m, flieht jeder getrennt weiter, ohne Sterne zu verlieren."));
        add(K::WorldDoors, tr(L"Sync doors & gates (S3.5)", L"Türen & Tore synchronisieren (S3.5)"),
            tr(L"Synchronises opened, closed, unlocked and broken world doors (64-door ring + join snapshot; mission "
               L"doors remain host-authoritative).",
               L"Synchronisiert geöffnete, geschlossene, aufgeschlossene und aufgebrochene Türen/Tore (64er-Ring + "
               L"Beitritts-Snapshot; Missions-Türen gehören immer dem Host)."));
        add(K::WorldPickups, tr(L"Sync pickups & loot (S3.6)", L"Pickups & Beute synchronisieren (S3.6)"),
            tr(L"Owner-first pickup arbitration: only one player receives each shared pickup, then it vanishes for "
               L"both players at once.",
               L"Owner-First-Pickup-Vergabe: Jedes geteilte Pickup zählt genau einmal für den ersten Spieler und "
               L"verschwindet beim anderen sofort."));
        add(K::WorldObjects, tr(L"Sync destructible props (S3.6)", L"Zerstörbare Objekte synchronisieren (S3.6)"),
            tr(L"Adopts interacted dynamic props into S3.1 and synchronises broken object fragments between both "
               L"players.",
               L"Übernimmt berührte dynamische Objekte in S3.1 und überträgt zerbrochene Objekt-Fragmente an den "
               L"Partner."));
        add(K::StreamEnabled, tr(L"Far puppet parking (S3.10)", L"Fern-Puppe parken (S3.10)"),
            tr(L"Parks the partner puppet beyond the puppet range, pre-loads collision on return and switches to 1 Hz "
               L"Msg::FarPresence to save >95% bandwidth.",
               L"Parkt die Partner-Puppe ab der Puppen-Reichweite, lädt Kollision bei Rückkehr nach und schaltet "
               L"bandbreitensparend auf 1 Hz Msg::FarPresence um."));
        add(K::StreamHideDist, tr(L"Puppet range (S3.10)", L"Puppen-Reichweite (S3.10)"),
            tr(L"Distance at which the partner puppet is parked (Enter: 200, 320, 450, 600 m; re-enters 40 m closer).",
               L"Entfernung, ab der die Partner-Puppe geparkt wird (Enter: 200, 320, 450, 600 m; Wiedereintritt 40 m "
               L"näher)."));
        add(K::StreamFarBlip, tr(L"Far partner blip (S3.10)", L"Fern-Partner-Blip (S3.10)"),
            tr(L"Shows a world/minimap blip at the partner's 1 Hz FarPresence position while parked far away.",
               L"Zeigt auf Weltkarte und Minimap einen Blip an der 1-Hz-Fern-Position des Partners, solange die Puppe "
               L"geparkt ist."));
        add(K::PresenceInteriors, tr(L"Interior sync & pre-load (S9.2)", L"Innenraum-Sync & Vorladen (S9.2)"),
            tr(L"Syncs entered interiors and room keys over Ev::Presence (25) and pre-pins the partner's interior.",
               L"Synchronisiert betretene Innenräume und Raum-Schlüssel über Ev::Presence (25) und lädt sie vorab."));
        add(K::PresencePortalRefresh, tr(L"Portal-tracker refresh (S9.2)", L"Portal-Tracker-Refresh (S9.2)"),
            tr(L"Refreshes the partner puppet's RAGE portal tracker on doorway and room changes so it never turns invisible.",
               L"Aktualisiert den RAGE-Portal-Tracker der Partner-Puppe an Türschwellen, damit sie nie unsichtbar wird."));
        add(K::PresenceSideActivities, tr(L"Parallel side activities (S9.3)", L"Parallele Nebenaktivitäten (S9.3)"),
            tr(L"Runs independent side activities in parallel without pulling your partner out, with optional 30 s invites.",
               L"Erlaubt unabhängige parallele Nebenaktivitäten ohne Partner-Abbruch sowie optionale 30-s-Einladungen."));
        add(K::Header, tr(L"Combat (S5)", L"Kampf (S5)"), L"");
        add(K::CombatAim, tr(L"Partner aims (S5.3)", L"Partner zielt (S5.3)"),
            tr(L"Your partner's figure raises its weapon when your partner aims or fires: walking, standing and from "
               L"the passenger seat.",
               L"Die Figur deines Partners hebt die Waffe, wenn er zielt oder schießt: im Gehen, im Stand und vom "
               L"Beifahrersitz."));
        add(K::CombatArmIk, tr(L"Arms follow the aim (S5.3)", L"Arme folgen dem Ziel (S5.3)"),
            tr(L"Holds the arms towards the aim with the game's arm IK and kicks them up after each shot. Switch off "
               L"should the arms bend oddly.",
               L"Hält die Arme mit der Arm-IK des Spiels auf das Ziel und reißt sie nach jedem Schuss hoch. "
               L"Ausschalten, falls sich die Arme seltsam biegen."));
        add(K::CombatThrows, tr(L"Grenades & rockets (S5.4)", L"Granaten & Raketen (S5.4)"),
            tr(L"Thrown and launched projectiles seen by both: your partner sees a harmless copy fly, and the blast "
               L"happens once, where yours really went off.",
               L"Geworfene und abgefeuerte Geschosse für beide sichtbar: Dein Partner sieht eine harmlose Kopie "
               L"fliegen, und die Explosion passiert einmal, dort wo deine wirklich hochging."));
        add(K::FriendlyFire, tr(L"Friendly fire (S5.9)", L"Friendly Fire (S5.9)"),
            tr(L"Default off (safe co-op): partner cannot be damaged by your shots or melee. When enabled by both "
               L"(host policy synced automatically), hits deduct 6-zone armour and health.",
               L"Standard aus (sicheres Koop): Partner nimmt durch deine Schüsse und Nahkampf keinen Schaden. "
               L"Aktiviert (Host-Regel wird synchronisiert), ziehen Treffer 6-Zonen-Rüstung und Leben ab."));
        add(K::DownedEnabled, tr(L"Downed & revive (S5.8)", L"Niederschlag & Wiederbeleben (S5.8)"),
            tr(L"Intercept lethal damage before Wasted for a 30 s bleedout so your partner can revive you (< 2.5 m, "
               L"hold E), or respawn via SkyCam beside your partner without skipping the host clock.",
               L"Fängt tödlichen Schaden vor Wasted in einen 30-s-Niederschlag ab, damit dein Mitspieler dich "
               L"wiederbeleben kann (< 2,5 m, E halten) — sonst sauberer SkyCam-Respawn neben dem Partner."));
        add(K::ReloadSync, tr(L"Partner reload animation (S5.10)", L"Partner-Nachladen (S5.10)"),
            tr(L"Replay your partner's weapon reload animation on their puppet when they reload (MAKE_PED_RELOAD).",
               L"Spielt die Nachlade-Animation deines Partners auf der Puppe ab, sobald er nachlädt (MAKE_PED_RELOAD)."));
        add(K::NoWheelSlowmo, tr(L"No weapon-wheel slow-mo (S5.10)", L"Keine Waffenrad-Zeitlupe (S5.10)"),
            tr(L"Neutralize single-player slow-motion while holding the weapon wheel during a co-op session so both "
               L"players stay in real time.",
               L"Neutralisiert die Einzelspieler-Zeitlupe beim Öffnen des Waffenrads im Koop, damit beide Spieler "
               L"in Echtzeit synchron bleiben."));
        add(K::Header, tr(L"Vehicles (S4.4–S4.7)", L"Fahrzeuge (S4.4–S4.7)"), L"");
        add(K::VehDamage, tr(L"Vehicle damage & explosions (S4.5)", L"Fahrzeugschaden & Explosionen (S4.5)"),
            tr(L"Syncs engine/body/petrol HP, burst tyres, smashed windows, torn doors and vehicle explosions.",
               L"Synchronisiert Motor-/Karosserie-/Tank-LP, platte Reifen, geplatzte Scheiben, abgerissene Türen und "
               L"Fahrzeug-Explosionen."));
        add(K::VehRemoteDamage, tr(L"Bidirectional remote damage (S4.5)", L"Beidseitiger Fahrzeugschaden (S4.5)"),
            tr(L"Allows non-owners to damage or blow up shared vehicle copies and send damage reports back to the owner.",
               L"Erlaubt Nicht-Besitzern, geteilte Fahrzeugkopien zu beschädigen oder zu sprengen und den Schaden an den "
               L"Besitzer zurückzumelden."));
        add(K::VehLightsHorn, tr(L"Lights, indicators & horn (S4.6)", L"Licht, Blinker & Hupe (S4.6)"),
            tr(L"Syncs headlights, highbeam, turn signals, horn presses and open hood/trunk/doors.",
               L"Synchronisiert Scheinwerfer, Fernlicht, Blinker, Hupe sowie geöffnete Motorhaube/Kofferraum/Türen."));
        add(K::VehTypeProfiles, tr(L"Vehicle type profiles (S4.7)", L"Fahrzeugtyp-Profile (S4.7)"),
            tr(L"Uses tailored sync profiles for bikes, quads, boats, jetskis, helis (rotor) and planes (landing gear).",
               L"Nutzt angepasste Sync-Profile für Motorräder, Quads, Boote, Jetskis, Hubschrauber (Rotor) und Flugzeuge "
               L"(Fahrwerk)."));
        add(K::Header, tr(L"Robberies (S6.1–S6.5)", L"Überfälle (S6.1–S6.5)"), L"");
        add(K::RobEnabled, tr(L"Co-op store robberies (S6.1)", L"Koop-Ladenüberfälle (S6.1)"),
            tr(L"Synchronises store clerk intimidation (1.5x faster together), 2★ police alarm and register cash "
               L"looting over Ev::Robbery (23).",
               L"Synchronisiert das Bedrohen von Ladenkassierern (zu zweit 1,5× schneller), den 2★-Polizeialarm "
               L"und die Kassen-Beute über Ev::Robbery (23)."));
        add(K::RobHostages, tr(L"Hostages & intimidation (S6.3)", L"Geiseln & Einschüchtern (S6.3)"),
            tr(L"Nearby customers and bystanders react consistently for both players (hands up, cower, flee or fight).",
               L"Kunden und Passanten in der Nähe reagieren für beide Spieler einheitlich (Hände hoch, Ducken, Flucht "
               L"oder Gegenwehr)."));
        add(K::RobSplitMode, tr(L"Loot split mode (S6.4)", L"Beute-Teilung (S6.4)"),
            tr(L"How claimed robbery cash is paid out: split 50/50 between both players (default) or kept by the taker.",
               L"Wie eingesammelte Überfall-Beute ausgezahlt wird: 50/50 zwischen beiden teilen (Standard) oder "
               L"Finder behält alles."));
        add(K::RobHideoutEscape, tr(L"Coordinated hideout escape (S6.5)", L"Versteck- & Tarnungs-Flucht (S6.5)"),
            tr(L"When both coupled players hide in an interior or switch to an unseen getaway vehicle for 4 s, both "
               L"clear their wanted level together.",
               L"Wenn sich beide gekoppelten Spieler 4 s lang in einem Interior verstecken oder ungesehen das "
               L"Fluchtfahrzeug wechseln, verlieren beide gemeinsam ihre Fahndung."));
        add(K::Header, tr(L"Economy & inventory (S7.1, S7.6, S7.7)", L"Wirtschaft & Inventar (S7.1, S7.6, S7.7)"), L"");
        add(K::EconEnabled, tr(L"Co-op economy & inventory (S7)", L"Koop-Wirtschaft & Inventar (S7)"),
            tr(L"Enables cash transfers, persistent guest co-op profile, shared safehouses/garages and co-op inventory "
               L"items over Ev::Economy (24).",
               L"Aktiviert Geld-Transfers, persistentes Gast-Koop-Profil, geteilte Unterkünfte/Garagen und "
               L"Koop-Inventar-Items über Ev::Economy (24)."));
        add(K::EconGuestProfile, tr(L"Guest co-op profile (S7.1)", L"Gast-Koop-Profil (S7.1)"),
            tr(L"Backs up the guest's single-player cash on join, loads mods\\Luz\\LuzLink\\profile-<role>.json and "
               L"restores single-player cash on leave.",
               L"Sichert beim Beitritt das Einzelspieler-Geld des Gasts, lädt mods\\Luz\\LuzLink\\profile-<rolle>.json "
               L"und stellt beim Verlassen das Einzelspieler-Geld wieder her."));
        add(K::EconCashTransfers, tr(L"Cash transfers & grants (S7.1)", L"Geld-Transfers & Beute (S7.1)"),
            tr(L"Allows sending money to your partner and crediting shared pickup/robbery cash via LuzHook setStoryCash.",
               L"Erlaubt Geld-Überweisungen an den Partner und Gutschriften aus Pickups/Überfällen via LuzHook setStoryCash."));
        add(K::EconProperties, tr(L"Shared safehouses & garages (S7.6)", L"Geteilte Unterkünfte & Garagen (S7.6)"),
            tr(L"Synchronises registered safehouses, garages, invitations and up to 4 profile garage vehicle slots.",
               L"Synchronisiert registrierte Unterkünfte, Garagen, Einladungen und bis zu 4 Profil-Garagenplätze."));
        add(K::EconPropertyAccess, tr(L"Property access mode (S7.6)", L"Unterkunft-Zugriff (S7.6)"),
            tr(L"Controls whether your partner can enter your safehouses/garages freely (Everyone), with invite or Private.",
               L"Legt fest, ob dein Partner deine Unterkünfte/Garagen frei (Alle), mit Einladung oder Privat betreten darf."));
        add(K::EconInventory, tr(L"Co-op inventory items (S7.7)", L"Koop-Inventar-Items (S7.7)"),
            tr(L"Enables persistent co-op consumables (snacks, medkits, GTA VI zone armour, ammo packs) and partner item sharing.",
               L"Aktiviert persistente Koop-Verbrauchsgüter (Snacks, Medkits, GTA-VI-Zonenrüstung, Munition) und Partner-Übergabe."));
        add(K::ShopShops, tr(L"Shops & F4 quick-shop (S7.2)", L"Läden & F4-Schnell-Kiosk (S7.2)"),
            tr(L"Syncs shop presence and purchases and enables F4 fallback purchases for F8 guest bodies.",
               L"Synchronisiert Ladenbesuche und Käufe und schaltet F4-Fallback-Käufe für F8-Gastkörper frei."));
        add(K::ShopWeaponMods, tr(L"Weapon attachments & flashlight (S7.4)", L"Waffen-Aufsätze & Taschenlampe (S7.4)"),
            tr(L"Syncs equipped weapon components, finishes and weapon flashlight onto your partner's puppet on weapon switch.",
               L"Synchronisiert ausgerüstete Waffen-Komponenten, Finishes und Taschenlampe beim Waffenwechsel auf die Partner-Puppe."));
        add(K::ShopWorkshops, tr(L"Workshops & live repairs (S7.5)", L"Werkstätten & Live-Reparatur (S7.5)"),
            tr(L"Syncs workshop visits (passenger-safe) and instant repair/wash/tuning services on shared vehicles.",
               L"Synchronisiert Werkstattbesuche (beifahrersicher) und sofortige Reparatur-/Wäsche-/Tuning-Dienste an geteilten Autos."));
        add(K::ShopSafehouses, tr(L"Co-op sleep & 4-slot garage (S7.6)", L"Koop-Schlafen & 4-Platz-Garage (S7.6)"),
            tr(L"Enables two-player sleep consent (+6 h clock advance) and 4-slot tuned garage persistence (garage.ini).",
               L"Aktiviert Zwei-Spieler-Zustimmung fürs Schlafen (+6 Std. Uhr) und die getunte 4-Platz-Garage (garage.ini)."));
        add(K::ShopRealCash, tr(L"Deduct real cash on fallback (S7)", L"Echtes Bargeld bei F4-Käufen (S7)"),
            tr(L"Deducts real currency_cash via LuzHook setStoryCash for F4 shop/workshop actions (falls back to ledger if unavailable).",
               L"Bucht echtes currency_cash über LuzHook setStoryCash für F4-Shop-/Werkstatt-Aktionen ab (Ledger-Fallback wenn nicht verfügbar)."));
        add(K::Header, tr(L"Story & missions (S8.2)", L"Story & Missionen (S8.2)"), L"");
        add(K::MissionEnabled, tr(L"Co-op mission start sync (S8.2)", L"Koop-Missionsstart synchronisieren (S8.2)"),
            tr(L"Detects mission start/end on the host and syncs state & flight invites over Ev::MissionState (28).",
               L"Erkennt Missionsstart und -ende beim Host und synchronisiert Status & Flug-Einladungen über Ev::MissionState (28)."));
        add(K::MissionSuppressGuest, tr(L"Suppress guest solo missions (S8.2)", L"Gast-Solo-Missionen stillhalten (S8.2)"),
            tr(L"Damps conflicting solo mission triggers on the guest while connected and restores the saved baseline on leave.",
               L"Dämpft konkurrierende Solo-Missions-Trigger beim Gast während der Sitzung und stellt beim Verlassen die Baseline wieder her."));
        add(K::MissionInviteOnStart, tr(L"Flight invite on mission start (S8.2)", L"Flug-Einladung bei Missionsstart (S8.2)"),
            tr(L"Automatically invites the guest to fly to the host via SkyCam whenever a mission begins.",
               L"Lädt den Gast bei jedem Missionsstart automatisch zum SkyCam-Flug zum Host ein."));
        add(K::MissionCutsceneRelease, tr(L"Release puppet in cutscenes (S8.2/S8.4)", L"Puppe in Cutscenes freigeben (S8.2/S8.4)"),
            tr(L"Yields puppet movement control during mission cutscenes so RAGE's director runs unhindered.",
               L"Gibt die Puppen-Steuerung während laufender Zwischensequenzen frei, damit die RAGE-Regie ungestört läuft."));
        add(K::MissionFarEntities, tr(L"Far mission entities 250 m (S8.3)", L"Fern-Missions-Entities 250 m (S8.3)"),
            tr(L"Extends host mission ped/vehicle adoption and visibility up to 250 m with collision pre-load while a mission runs.",
               L"Erweitert die Host-Missions-Entity-Übernahme und Sichtweite während laufender Missionen auf bis zu 250 m inkl. Kollisions-Vorladen."));
        add(K::StoryWheelGuard, tr(L"Character wheel guard (S8.5)", L"Charakterrad-Sperre (S8.5)"),
            tr(L"Blocks solo character-wheel input during co-op so accidental solo switches cannot break roles.",
               L"Blockiert das Solo-Charakterrad im Koop, damit versehentliche Einzelspieler-Wechsel keine Rollen brechen."));
        add(K::StorySwitchMode, tr(L"Story switch mode (S8.5)", L"Figurenwechsel-Modus (S8.5)"),
            tr(L"After a forced story character switch ends: Restore agreed co-op roles (default) or initiate a co-op role Swap.",
               L"Nach einem erzwungenen Story-Figurenwechsel: vereinbarte Koop-Rollen wiederherstellen (Standard) oder Koop-Rollentausch anstoßen."));
        add(K::MissionSaveSync, tr(L"Co-op save sync (S8.10)", L"Koop-Speicher-Sync (S8.10)"),
            tr(L"Automatically checkpoints the guest's CoopProfile whenever the host saves or completes a mission (never touches guest SP saves).",
               L"Sichert das Gast-CoopProfile automatisch bei jeder Host-Speicherung oder abgeschlossenen Mission (Einzelspieler-Saves bleiben unberührt)."));
        add(K::DialogueEnabled, tr(L"Dialogue & phone sync (S8.6)", L"Dialog- & Anruf-Sync (S8.6)"),
            tr(L"Synchronises active conversations, subtitles and phone calls over Ev::Dialogue (29).",
               L"Synchronisiert laufende Gespräche, Untertitel und Handy-Anrufe über Ev::Dialogue (29)."));
        add(K::DialogueSubtitles, tr(L"Subtitle overlay (S8.6)", L"Untertitel-Overlay (S8.6)"),
            tr(L"Shows a clean bottom-center subtitle bar whenever your partner sends a dialogue or mission line.",
               L"Zeigt eine lesbare Untertitel-Leiste unten mittig, sobald dein Partner eine Dialog- oder Missionszeile sendet."));
        add(K::DialoguePhoneCalls, tr(L"Partner phone indicator (S8.6)", L"Partner-Telefon-Anzeige (S8.6)"),
            tr(L"Shows a subtle badge when your partner is currently on a mobile phone call.",
               L"Zeigt einen dezenten Hinweis, solange dein Partner gerade telefoniert."));
        add(K::DialogueSpeechReplay, tr(L"Puppet speech replay (S8.6)", L"Puppen-Speech-Replay (S8.6)"),
            tr(L"Optionally attempts native speech replay on the partner puppet alongside the subtitle bar.",
               L"Versucht zusätzlich zur Untertitel-Leiste optionales Native-Speech-Replay auf der Partner-Puppe."));
        add(K::StoryAutosaveLock, tr(L"Guest autosave write guard (S8.1 H10)", L"Gast-Autosave-Schreibschutz (S8.1 H10)"),
            tr(L"Marks the guest's local save files read-only during story co-op with crash-safe auto-recovery.",
               L"Schützt lokale Gast-Spielstände im Story-Koop per Schreibschutz mit absturzsicherer Rücksicherung."));
        add(K::StorySaveStaging, tr(L"Host save staging (S8.1 F9)", L"Host-Spielstand-Staging (S8.1 F9)"),
            tr(L"Allows staging the verified host story copy safely alongside backup protection.",
               L"Erlaubt das geschützte Staging der geprüften Host-Story-Kopie samt Backup-Schutz."));
        add(K::StoryCompanionHints, tr(L"Companion task hints (S8.4 F11)", L"Begleiter-Hinweise (S8.4 F11)"),
            tr(L"Forwards secondary-lead mission cues to the guest and holds a 500 ms quiet window after cutscenes.",
               L"Spiegelt Missions-Hinweise der zweiten Hauptfigur an den Gast und hält 500 ms Ruhe nach Cutscenes."));
        add(K::StoryCutsceneSync, tr(L"Cutscene sync & curtain (S8.7)", L"Cutscene-Sync & Kino-Blende (S8.7)"),
            tr(L"Syncs host fwAnimScene cutscenes over Ev::Cutscene (30) with an automatic cinema curtain fallback.",
               L"Synchronisiert Host-Cutscenes über Ev::Cutscene (30) mit automatischer Kino-Blende als Fallback."));
        add(K::StoryCutsceneSkipMutual, tr(L"Mutual cutscene skip (S8.7)", L"Gemeinsames Cutscene-Skippen (S8.7)"),
            tr(L"Both players must agree to skip a cutscene. Off: host skip ends it immediately.",
               L"Beide Spieler müssen zum Überspringen zustimmen. Aus: Host-Skip beendet sofort."));
        add(K::StoryMissionObjectives, tr(L"Mission blips & checkpoints (S8.8)", L"Missionsziele & Checkpoints (S8.8)"),
            tr(L"Syncs up to 4 yellow mission blips, SkyCam fly-to-objective and smooth checkpoint recovery.",
               L"Synchronisiert bis zu 4 gelbe Missions-Blips, SkyCam-Flug zum Ziel und Checkpoint-Rückholung."));
        add(K::StorySoloAutoSpectate, tr(L"Auto-spectate solo missions (S8.9)", L"Auto-Zuschauen in Solo-Missionen (S8.9)"),
            tr(L"Automatically enters the host spectator camera when a solo-only mission starts (free-roam anytime in F4).",
               L"Startet bei Ein-Figuren-Missionen automatisch die Host-Zuschau-Kamera (jederzeit in F4 auf Freigang)."));
        add(K::Header, tr(L"Discord Rich Presence (S13)", L"Discord Rich Presence (S13)"), L"");
        add(K::DiscordEnabled, tr(L"Discord Rich Presence (S13)", L"Discord Rich Presence (S13)"),
            tr(L"Shows Grand Theft Auto VI co-op status and live activities on your Discord profile over local named pipes.",
               L"Zeigt Grand Theft Auto VI Koop-Status und Live-Aktivitäten über lokale Named Pipes in deinem Discord-Profil."));
        add(K::DiscordAllowJoin, tr(L"Discord game invites (S13.4)", L"Discord-Spieleinladungen (S13.4)"),
            tr(L"Enables private party invites ('+ -> Invite to Play') & Ask-to-Join using your S1.10 LZ-... invite code. Off: info button only.",
               L"Aktiviert private Spieleinladungen („+ -> Zum Spielen einladen“) & Beitrittsanfragen mit S1.10-LZ-…-Code. Aus: nur Info-Button."));
        add(K::DiscordAutoAccept, tr(L"Auto-accept join requests (S13.4)", L"Anfragen automatisch annehmen (S13.4)"),
            tr(L"Automatically accepts incoming Discord Ask-to-Join requests without waiting for F4 confirmation.",
               L"Nimmt eingehende Discord-Beitrittsanfragen automatisch an, ohne auf F4-Bestätigung zu warten."));
        add(K::DiscordShowCharacter, tr(L"Show Jason / Lucia badge (S13.2)", L"Jason-/Lucia-Badge anzeigen (S13.2)"),
            tr(L"Displays your active story lead portrait (Jason Duval or Lucia Caminos) as the small Discord icon.",
               L"Zeigt das Portrait deiner aktuellen Hauptfigur (Jason Duval oder Lucia Caminos) als kleines Discord-Symbol."));
        add(K::DiscordShowActivity, tr(L"Show live activity details (S13.3)", L"Live-Aktivität anzeigen (S13.3)"),
            tr(L"Shares live gameplay status (mission, robbery, wanted stars, shared vehicle, workshop). Off: generic co-op only.",
               L"Teilt den Live-Spielkontext (Mission, Überfall, Fahndungssterne, gemeinsames Fahrzeug, Werkstatt). Aus: nur neutraler Koop-Hinweis."));
        add(K::DiscordShowPartner, tr(L"Show partner name (opt-in, S13.5)", L"Partnernamen anzeigen (Opt-in, S13.5)"),
            tr(L"Privacy opt-in: shows your partner's display name in Freeroam presence instead of only their character name.",
               L"Datenschutz-Opt-in: zeigt im Freeroam den Namen deines Partners statt nur den Namen der Spielfigur."));
        add(K::DiscordStatusDisplay, tr(L"Member list status line (S13.2)", L"Statuszeile in Mitgliederliste (S13.2)"),
            tr(L"Chooses Discord's status_display_type: Game name (0), State (1), or Details (2).",
               L"Wählt Discords status_display_type: Spielname (0), Zustand (1) oder Details (2)."));
        add(K::DiscordRegisterUri, tr(L"Cold-start URI handler (S13.5)", L"Kaltstart-URI registrieren (S13.5)"),
            tr(L"Registers or removes HKCU\\Software\\Classes\\discord-<appid> (no admin rights) for 1-click joins while GTA VI is closed.",
               L"Registriert oder entfernt HKCU\\Software\\Classes\\discord-<appid> (ohne Admin-Rechte) für 1-Klick-Beitritte bei geschlossenem GTA VI."));
        add(K::Header, tr(L"Interactions (S14)", L"Interaktionen (S14)"), L"");
        add(K::IntEnabled, tr(L"Target-focus LT menu (S14)", L"Ziel-Fokus-LT-Menü (S14)"),
            tr(L"Shows context-sensitive co-op actions bottom-right when focusing your partner, reviving or sharing a vehicle.",
               L"Zeigt kontextabhängige Koop-Aktionen unten rechts beim Anvisieren des Partners, Wiederbeleben oder im selben Auto."));
        add(K::IntStyle, tr(L"Prompt display style (S14.1)", L"Darstellungs-Stil (S14.1)"),
            tr(L"Auto: native focus + luzui Native-Anchor (recommended). Native: also registers verified _UI_PROMPT_* handles. Anchor: luzui only.",
               L"Automatisch: nativer Fokus + luzui-Native-Anchor (empfohlen). Nativ: zusätzlich geprüfte _UI_PROMPT_*-Handles. Anchor: rein luzui."));
        add(K::IntHideTaunt, tr(L"Hide vanilla TAUNT on partner (S14.1)", L"Vanille-TAUNT am Partner ausblenden (S14.1)"),
            tr(L"Suppresses GTA VI's default TAUNT prompt on your partner via _MODIFY_PLAYER_UI_PROMPT_FOR_PED.",
               L"Blendet GTA VIs Standard-TAUNT-Prompt am Partner über _MODIFY_PLAYER_UI_PROMPT_FOR_PED aus."));
        add(K::IntKeepPill, tr(L"Keep legacy head swap pill (S14.1)", L"Alte Kopf-Tausch-Pille behalten (S14.1)"),
            tr(L"Off (recommended): S14 replaces the floating 'Hold T · swap leads' pill above your partner. On: keeps both.",
               L"Aus (empfohlen): S14 ersetzt die schwebende „T halten · Charakter tauschen“-Pille über dem Partner. An: zeigt beides."));
        add(K::IntMaxRange, tr(L"On-foot focus range (S14.1)", L"Fokus-Reichweite zu Fuß (S14.1)"),
            tr(L"Maximum distance in metres (4–30 m) for variable on-foot target-focus interactions (Close / Mid / Far).",
               L"Maximale Entfernung in Metern (4–30 m) für variable Ziel-Fokus-Interaktionen zu Fuß (Nah / Mittel / Fern)."));
        add(K::IntVehicleCtx, tr(L"Shared vehicle actions (S14.2)", L"Gemeinsames-Auto-Kontext (S14.2)"),
            tr(L"Shows driver swap, personal vehicle door lock and co-op ping whenever both ride in the same shared vehicle.",
               L"Zeigt Fahrersitz-Tausch, Privatfahrzeug-Türsperre und Beifahrer-Ping, sobald beide im selben Auto sitzen."));
        add(K::IntCompanionOrders, tr(L"Companion Wait/Follow orders (S14.2)", L"Begleiter-Befehle Warten/Folgen (S14.2)"),
            tr(L"Allows pausing and resuming fakepeer's autonomous 20 m companion follow directly from the S14 corner menu (H).",
               L"Erlaubt das Pausieren und Fortsetzen des 20-m-Nachlaufens im Begleiter-fakepeer direkt aus dem S14-Menü (H)."));
        add(K::IntCoupleActions, tr(L"Kiss & Hold Hands at close range (S14 V2)", L"Küssen & Hände halten im Nahbereich (S14 V2)"),
            tr(L"Shows synchronized Kiss and Hold Hands / Let Go actions at close unarmed range (<= 2.8 m) when calm.",
               L"Zeigt synchronisiertes Küssen und Hände halten / Loslassen im nahen unbewaffneten Bereich (<= 2,8 m)."));
        add(K::Header, tr(L"Map UI & waypoints (S16)", L"Karten-UI & Wegpunkte (S16)"), L"");
        add(K::MapUiEnabled, tr(L"Map UI & dual waypoints (S16)", L"Karten-UI & Dual-Wegpunkte (S16)"),
            tr(L"Master switch for independent dual waypoints, lossless passenger adoption, interactive pause map and HUD map protection.",
               L"Hauptschalter für unabhängige Dual-Wegpunkte, verlustfreie Beifahrer-Übernahme, interaktive Pause-Karte und HUD-Kartenschutz."));
        add(K::MapUiIndepWp, tr(L"Independent dual waypoints (S16.1)", L"Unabhängige Dual-Wegpunkte (S16.1)"),
            tr(L"Both players keep their own GPS route while seeing the partner's waypoint as a coloured blip on map & minimap.",
               L"Beide behalten ihr eigenes GPS-Ziel und sehen das Ziel des Partners als farbigen Punkt auf Karte & Minimap."));
        add(K::MapUiPassengerAdopt, tr(L"Passenger minimap adoption (S16.2)", L"Beifahrer-Minimap-Übernahme (S16.2)"),
            tr(L"When riding as passenger with your partner, adopts their GPS route seamlessly and restores your own waypoint on exit.",
               L"Übernimmt beim Mitfahren beim Partner dessen GPS-Route nahtlos und stellt dein eigenes Ziel beim Aussteigen wieder her."));
        add(K::MapUiClickableDots, tr(L"1-click pause-map dots (S16.3)", L"1-Klick auf Pause-Karten-Punkte (S16.3)"),
            tr(L"Left-click / A on the partner dot sets a live-tracking waypoint; on their waypoint dot adopts their route.",
               L"Linksklick / A auf den Partner-Punkt setzt einen Live-Wegpunkt; auf seinen Ziel-Punkt übernimmt seine Route."));
        add(K::MapUiFollowWp, tr(L"Live-tracking partner waypoint (S16.3)", L"Partner-Wegpunkt live nachziehen (S16.3)"),
            tr(L"Automatically updates the waypoint as your partner moves and clears it cleanly upon arrival.",
               L"Zieht den Wegpunkt automatisch nach, wenn sich dein Partner bewegt, und stoppt sauber bei Ankunft."));
        add(K::MapUiHideHud, tr(L"Hide co-op HUD on pause map (S16.4)", L"Koop-HUD auf Pause-Karte ausblenden (S16.4)"),
            tr(L"Automatically hides nametags, partner box, edge arrows and closed chat while GTA VI's pause map is open.",
               L"Blendet Namensschilder, Partner-Box, Randpfeile und geschlossenen Chat bei offener GTA-Pause-Karte automatisch aus."));
        add(K::MapUiMinimapPill, tr(L"Minimap navigation pill (S16.2)", L"Minimap-Navi-Pille (S16.2)"),
            tr(L"Shows a compact pill above the minimap when riding with your partner's route or tracking them live.",
               L"Zeigt eine kompakte Pille über der Minimap bei übernommener Fahrer-Route oder aktiver Live-Verfolgung."));
        add(K::MapUiHoverCard, tr(L"Pause-map hover infocard (S16.3)", L"Pause-Karten-Infokarte bei Hover (S16.3)"),
            tr(L"Displays partner status, distance and 1-click hint when hovering over the partner or their waypoint dot.",
               L"Zeigt Partner-Status, Distanz und 1-Klick-Hinweis beim Überfahren des Partner- oder Ziel-Punkts."));
        add(K::MapUiPauseMapRe, tr(L"Passive g_pauseMap probe (S16.3/16.4)", L"Passive g_pauseMap-Sonde (S16.3/16.4)"),
            tr(L"Read-only SEH state reader for build 1794606036. Turn off to force F4 fallback actions only.",
               L"Nur-Lese-SEH-Zustandssonde für Build 1794606036. Aus = nur F4-Fallback-Aktionen."));
        add(K::MapUiDiagProbe, tr(L"Pause-map F15 probe log (S16)", L"Pause-Karten-F15-Diagnoselog (S16)"),
            tr(L"Logs g_pauseMap state transitions (+0x490/+0x4BC/+0x430) to LuzHook.log at <= 4 Hz for calibration.",
               L"Protokolliert g_pauseMap-Zustandswechsel (+0x490/+0x4BC/+0x430) mit <= 4 Hz in LuzHook.log zur Kalibrierung."));
        add(K::Header, tr(L"Phone trade & BuckMe (S15)", L"Handy-Handel & BuckMe (S15)"), L"");
        add(K::PhoneTradeEnabled, tr(L"Phone trade & BuckMe Co-op (S15)", L"Handy-Handel & BuckMe-Koop (S15)"),
            tr(L"Master switch for the in-phone LuzLink app, BuckMe checking transfers, cross-save weapon/ammo escrow and LuzMenu tile.",
               L"Hauptschalter für die LuzLink-Handy-App, BuckMe-Überweisungen, Cross-Save-Waffen-/Munitions-Handel und LuzMenu-Kachel."));
        add(K::PhoneTradeNativeTiles, tr(L"In-phone homescreen tiles (S15)", L"Handy-Startbildschirm-Kacheln (S15)"),
            tr(L"Shows LuzLink (with live unread badge) and LuzMenu icon tiles directly on the open smartphone display. Off = sleek 1-line prompt.",
               L"Zeigt LuzLink (mit rotem Benachrichtigungs-Badge) und LuzMenu direkt auf dem offenen Handy-Display. Aus = schlichter Einzeiler-Hinweis."));
        add(K::PhoneTradeBuckMePrompt, tr(L"BuckMe Co-op quick banner (S15)", L"BuckMe Koop-Schnellbanner (S15)"),
            tr(L"Shows a purple Co-op Transfer banner inside native BuckMe (UiPaymentApp) to jump straight to BuckMe Co-op.",
               L"Zeigt im nativen BuckMe (UiPaymentApp) ein violettes Koop-Banner für den Direktsprung zur Partner-Überweisung."));
        add(K::PhoneTradeLuzMenuTile, tr(L"LuzMenu phone tile (S15)", L"LuzMenu-Kachel im Handy (S15)"),
            tr(L"Displays a second LuzMenu icon tile on the phone homescreen whenever LuzMenu.asi is loaded.",
               L"Blendet eine zweite LuzMenu-App-Kachel auf dem Handy ein, sobald LuzMenu.asi geladen ist."));
        add(K::PhoneTradeMaxDist, tr(L"Handover max distance (S15)", L"Übergabe-Reichweite (Bar/Waffen) (S15)"),
            tr(L"Max distance for Pocket Cash, Weapons & Ammo (default 6 m or same vehicle; 0 m = everywhere). BuckMe is always map-wide.",
               L"Max. Distanz für Bargeld, Waffen & Munition (Standard 6 m oder gleiches Auto; 0 m = überall). BuckMe ist immer kartenweit."));
        add(K::PhoneTradeEscrowTimeout, tr(L"Escrow timeout (S15)", L"Treuhand-Timeout (S15)"),
            tr(L"Seconds before an unaccepted weapon/ammo offer automatically rolls back to the sender (default 45 s).",
               L"Sekunden, nach denen ein nicht angenommenes Waffen-/Munitions-Angebot automatisch an den Sender zurückgebucht wird (Standard 45 s)."));
        add(K::PhoneTradeMaxCash, tr(L"Max cash per transfer (S15)", L"Max. Betrag pro Überweisung (S15)"),
            tr(L"Safety cap per BuckMe or Pocket transfer (default $1,000,000).",
               L"Sicherheitslimit pro BuckMe- oder Bargeld-Überweisung (Standard 1.000.000 $)."));
        add(K::PhoneTradeZeroBankFallback, tr(L"$0 bank -> pocket fallback (S15)", L"$0-Konto -> Bargeld-Fallback (S15)"),
            tr(L"If the receiver has a fresh $0 save without a bank_checking entry, automatically routes BuckMe credits into pocket cash so no money is lost.",
               L"Leitet BuckMe-Gutschriften bei frischen $0-Spielständen ohne bank_checking-Eintrag automatisch ins Bargeld um, damit nichts verloren geht."));
    }
    return r;
}

std::string* Card::field(K k) {
    return k == K::Join ? &join_ : k == K::Reply ? &reply_ : k == K::Name ? &name_ : k == K::Port ? &port_
         : k == K::RoomJoin ? &room_ : nullptr;
}

std::wstring Card::target() const {
    if (!looksLikeInvite(view_->lastJoined)) return wide(view_->lastJoined);
    return tr(L"code ", L"Code ") + shortCode(view_->lastJoined);
}

std::wstring Card::stateText() const {
    if (!view_->session) return tr(L"NOT IN A SESSION", L"KEINE SITZUNG");
    switch (view_->state) {
    case 2:
        // S1.7: the partner's game paused, or the line stutters (the connection holds 12 s of silence).
        if (view_->peerPaused) return tr(L"CONNECTED  ·  PARTNER PAUSED", L"VERBUNDEN  ·  MITSPIELER PAUSIERT");
        if (view_->silentMs > 1500) return tr(L"CONNECTION STUTTERS  ·  ", L"VERBINDUNG HAKT  ·  ") + std::to_wstring(view_->silentMs / 1000) + L" s";
        if (view_->fit == Fit::Warn) {
            int n = 0;
            for (const Check& c : view_->checks) n += c.fit == Fit::Warn;
            return tr(L"CONNECTED  ·  ", L"VERBUNDEN  ·  ") + std::to_wstring(n) + (n == 1 ? tr(L" NOTE", L" HINWEIS") : tr(L" NOTES", L" HINWEISE"));
        }
        return tr(L"CONNECTED", L"VERBUNDEN");
    case 3: return tr(L"REFUSED", L"ABGEWIESEN");
    default: return view_->guest ? tr(L"CALLING", L"RUFT AN") : tr(L"WAITING", L"WARTET");
    }
}

D2D1_COLOR_F Card::stateColor() const {
    if (!view_->session) return muted();
    if (view_->state == 2) return view_->silentMs > 1000 ? amber() : green();
    if (view_->state == 3) return toneColor(Tone::Error);
    return amber();
}

const Check* Card::checkOf(const Row& r) const {
    const size_t i = r.data.empty() ? 99 : static_cast<size_t>(std::atoi(r.data.c_str()));
    return i < view_->checks.size() ? &view_->checks[i] : nullptr;
}

D2D1_COLOR_F Card::fitColor(Fit f) const {
    return f == Fit::Same ? green() : f == Fit::Warn ? amber() : f == Fit::Block ? toneColor(Tone::Error) : muted();
}

D2D1_COLOR_F Card::syncColor(SyncLevel l) const {
    return l == SyncLevel::Ok ? green() : l == SyncLevel::Drift ? amber() : toneColor(Tone::Error);
}

D2D1_COLOR_F Card::vitalHealthColor(const VitalsState& v) const {
    if (v.dead() || v.healthPct() <= 25) return toneColor(Tone::Error);
    if (v.healthPct() <= 55) return amber();
    return green();
}

std::wstring Card::refusalText() const {
    const std::wstring mineV = wide(versionText(view_->me.version)), theirV = wide(versionText(view_->peer.version));
    switch (view_->refusal) {
    case 1:
        return tr(L"The host runs another LuzLink generation (protocol ", L"Der Host hat eine andere LuzLink-Generation (Protokoll ") +
               std::to_wstring(view_->peer.protocol) + tr(L", you ", L", du ") + std::to_wstring(view_->me.protocol) +
               tr(L"). Both need the same LuzLink version.", L"). Beide brauchen dieselbe LuzLink-Version.");
    case 2:
        return tr(L"The host plays game build ", L"Der Host spielt Spiel-Build ") + std::to_wstring(view_->peer.build) +
               tr(L", you ", L", du ") + std::to_wstring(view_->me.build) +
               tr(L". Both need the same game update.", L". Beide brauchen dasselbe Spiel-Update.");
    case 4:
        return tr(L"The host has LuzLink ", L"Der Host hat LuzLink ") + theirV + tr(L", you ", L", du ") + mineV +
               tr(L". Both need the same version.", L". Beide brauchen dieselbe Version.");
    case 3: return tr(L"The host already has a partner. Still calling.", L"Der Host hat schon einen Mitspieler. Es wird weiter angerufen.");
    default: return wide(view_->why);
    }
}

const View::FriendRow* Card::friendOf(const std::string& id) const {
    for (const auto& f : view_->friends)
        if (f.id == id) return &f;
    return nullptr;
}

// S1.11b: requests on top, then everyone with what they are doing. INVITING: we host; only those online, Enter invites.
void Card::addFriendRows(std::vector<Row>& r, bool inviting) const {
    int online = 0;
    for (const auto& f : view_->friends) online += f.status != 0;
    std::wstring head = inviting ? tr(L"Invite a friend", L"Freund einladen") : tr(L"Friends", L"Freunde");
    if (!inviting && view_->friendsOnline && online) head += L"  ·  " + std::to_wstring(online) + L" online";
    r.push_back({K::Header, head, L"", "", ""});
    for (const auto& f : view_->friends) {
        const std::wstring name = wide(f.name.empty() ? std::string("LuzLink") : f.name);
        if (f.requestIn && !inviting) {
            Row yes{K::FriendAccept,
                    f.requestInHosting ? name + tr(L" invites you", L" lädt dich ein") : name + tr(L" wants to play", L" möchte spielen"),
                    f.requestInHosting ? tr(L"Enter joins their session.", L"Enter tritt seiner Sitzung bei.")
                                       : tr(L"Enter opens a session for the two of you; they join by themselves.",
                                            L"Enter öffnet eine Sitzung für euch zwei; dein Freund tritt von selbst bei."),
                    f.id, f.name};
            r.push_back(std::move(yes));
            r.push_back({K::FriendDecline, tr(L"Decline", L"Ablehnen"),
                         tr(L"Says no; they see it at once.", L"Sagt ab; dein Freund sieht es sofort."), f.id, f.name});
        }
        if (inviting && f.status != 1) continue;  // only those free to come
        Row row{K::Friend, name, L"", f.id, f.name};
        if (!f.lead.empty()) row.label += L"  ·  " + wide(f.lead);
        switch (f.status) {
        case 2:
            row.help = tr(L"Hosting right now: Enter joins them. Del (twice) removes the friend.",
                          L"Hostet gerade: Enter tritt bei. Entf (zweimal) entfernt den Freund.");
            break;
        case 1:
            row.help = inviting ? tr(L"Enter invites them into your session; they accept in their F4.",
                                     L"Enter lädt deinen Freund in deine Sitzung ein; er nimmt in seinem F4 an.")
                                : tr(L"Online, not playing: Enter sends a request (again: take it back). When they accept, "
                                     L"one of you hosts and the other joins by themselves.",
                                     L"Online, spielt nicht: Enter schickt eine Anfrage (nochmal: zurücknehmen). Nimmt dein "
                                     L"Freund an, hostet einer und der andere tritt von selbst bei.");
            break;
        case 3:
        case 4:
            row.help = tr(L"Already in a session. Del (twice) removes the friend.",
                          L"Ist schon in einer Sitzung. Entf (zweimal) entfernt den Freund.");
            break;
        default:
            row.help = view_->friendsOnline
                           ? tr(L"Not in the game. Enter waits for them in your shared room: when they press your name, "
                                L"you meet. Del (twice) removes the friend.",
                                L"Nicht im Spiel. Enter wartet in eurem gemeinsamen Raum: drückt dein Freund auf deinen "
                                L"Namen, trefft ihr euch. Entf (zweimal) entfernt den Freund.")
                           : tr(L"Online status is off (Settings). Enter opens or looks for your shared room. Del (twice) "
                                L"removes the friend.",
                                L"Online-Status ist aus (Einstellungen). Enter öffnet oder sucht euren gemeinsamen Raum. "
                                L"Entf (zweimal) entfernt den Freund.");
        }
        r.push_back(std::move(row));
    }
}

// S1.11: when you last played with a friend (R.DATA is the friend's id).
std::wstring Card::ago(const std::string& id) const {
    for (const auto& f : view_->friends) {
        if (f.id != id) continue;
        if (f.lastPlayed <= 0 || view_->nowUnix <= 0) return L"";
        const int64_t d = std::max<int64_t>(0, view_->nowUnix - f.lastPlayed);
        if (d < 3600) return tr(L"just now", L"gerade eben");
        if (d < 86400) return tr(L"today", L"heute");
        const int64_t days = d / 86400;
        if (days == 1) return tr(L"yesterday", L"gestern");
        if (zh_) return std::to_wstring(days) + L" 天前";
        return de_ ? L"vor " + std::to_wstring(days) + L" Tagen" : std::to_wstring(days) + L" days ago";
    }
    return L"";
}

std::wstring Card::rowValue(const Row& r) const {
    const bool connected = view_->state == 2;
    const std::wstring none = L"–";
    switch (r.k) {
    case K::Last: return target();
    case K::RoomCode: return wide(roomCodeText(view_->roomCode));
    case K::Friend: {  // S1.11b
        const View::FriendRow* f = friendOf(r.data);
        if (!f || f->status == 0) return ago(r.data);
        if (f->status == 2) return tr(L"HOSTING  ·  JOIN", L"HOSTET  ·  BEITRETEN");
        if (f->status == 3) return tr(L"PLAYING", L"SPIELT GERADE");
        if (f->status == 4) return tr(L"JOINING", L"TRITT BEI");
        if (f->requestOut) return tr(L"REQUEST SENT", L"ANFRAGE GESENDET");
        return view_->session && !view_->guest ? tr(L"ONLINE  ·  INVITE", L"ONLINE  ·  EINLADEN") : tr(L"ONLINE  ·  ASK", L"ONLINE  ·  ANFRAGEN");
    }
    case K::Address:
    case K::LanHost: return wide(r.data);
    case K::Invite:
        return view_->meet.code.empty() ? tr(L"preparing …", L"wird vorbereitet …") : shortCode(view_->meet.code);
    case K::MyCode: return shortCode(view_->meet.returnCode);
    case K::Path: {
        if (!connected || view_->path == PathKind::Unknown) return none;
        std::wstring s = wide(pathName(view_->path, de_));
        if (view_->verified) s += tr(L"  ·  key checked", L"  ·  Schlüssel geprüft");
        return s;
    }
    case K::Status: {
        if (view_->session && !connected && view_->roomSeeking)  // S1.11
            return view_->roomFriend.empty() ? tr(L"LOOKING FOR ROOM ", L"SUCHT RAUM ") + wide(roomCodeText(view_->roomCode))
                                             : tr(L"WAITING FOR ", L"WARTET AUF ") + upper(wide(view_->roomFriend));
        std::wstring s = stateText();
        if (view_->session && !connected && !view_->guest) s += L"  ·  PORT " + std::to_wstring(view_->listenPort);
        return s;
    }
    case K::Partner:
        if (!connected) return none;
        if (view_->peerName.empty() || view_->peerLead.empty()) return wide(view_->peerName.empty() ? view_->peerLead : view_->peerName);
        return wide(view_->peerName + "  ·  " + view_->peerLead);
    case K::Vitals: {
        if (!connected || !view_->peerVitalsValid) return none;
        const VitalsState& pv = view_->peerVitals;
        if (pv.dead()) return tr(L"DOWN  ·  0 %", L"TOT  ·  0 %");
        std::wstring s = tr(L"HP ", L"LP ") + std::to_wstring(pv.healthPct()) + L" %";
        if (pv.hasArmourSlot() || pv.hasArmour())
            s += tr(L"  ·  AR ", L"  ·  Rüst ") + std::to_wstring(pv.armourPct()) + L" %";
        if (view_->peerVitalsDetailed && pv.staminaMax > 0)
            s += tr(L"  ·  ST ", L"  ·  Ausd ") + std::to_wstring(pv.staminaPct()) + L" %";
        return s;
    }
    case K::Ping:
        if (!connected || view_->rttMs <= 0) return none;
        return view_->rttMs < 1 ? L"< 1 ms" : fmt(L"%.0f ms", view_->rttMs) + fmt(L"  ± %.0f", view_->rttVarMs);
    case K::Loss: {
        if (!connected) return none;
        std::wstring s = fmt(L"%.1f %%", view_->loss * 100);
        if (de_) std::replace(s.begin(), s.end(), L'.', L',');
        return s;
    }
    case K::Rate: return connected ? L"↑ " + rate(view_->upBps, de_) + L"   ↓ " + rate(view_->downBps, de_) : none;
    case K::Pace: {
        if (!connected) return none;
        std::wstring s = fmt(L"%.0f Hz", view_->sendHz);
        if (view_->paceScale >= 0.999f) s += tr(L"  ·  full", L"  ·  voll");
        else s += fmt(L"  ·  %.0f %%", view_->paceScale * 100) + (view_->congested ? tr(L", line full", L", Leitung voll") : L"");
        if (view_->statesHeld) s += tr(L"  ·  limit", L"  ·  Grenze");
        return s;
    }
    case K::Upload: return view_->upload ? std::to_wstring(view_->upload) + L" kB/s" : tr(L"off", L"aus");
    case K::Crypto:
        return view_->encrypted ? L"AES-256-GCM  ·  P-256" : view_->session ? tr(L"not yet", L"noch nicht") : none;
    case K::Code: return view_->code.empty() ? none : wide(view_->code);
    case K::Events:
        if (!connected) return none;
        return tr(L"in ", L"ein ") + std::to_wstring(view_->eventsIn) + tr(L"  ·  out ", L"  ·  aus ") +
               std::to_wstring(view_->eventsOut) + tr(L"  ·  again ", L"  ·  neu ") + std::to_wstring(view_->resent);
    case K::Compat: {
        const Check* c = checkOf(r);
        if (!c) return none;
        if (c->fit == Fit::Unknown) return c->kind == Check::Kind::Mods ? tr(L"waiting for the list", L"Liste kommt noch") : none;
        switch (c->kind) {
        case Check::Kind::Leads:
            return tr(L"you ", L"du ") + wide(c->mine) + tr(L"  ·  partner ", L"  ·  Partner ") + wide(c->theirs);
        case Check::Kind::Mods:
            if (c->fit == Fit::Same) return tr(L"same (", L"gleich (") + wide(c->mine) + L")";
            return std::to_wstring(c->diff.size()) + (c->diff.size() == 1 ? tr(L" difference", L" Unterschied")
                                                                            : tr(L" differences", L" Unterschiede"));
        case Check::Kind::Story:
            return c->fit == Fit::Same ? tr(L"same  ·  ", L"gleich  ·  ") + wide(c->mine)
                                       : tr(L"differs  ·  ", L"abweichend  ·  ") + wide(c->mine) + L"/" + wide(c->theirs);
        case Check::Kind::Readiness:
            return c->fit == Fit::Same ? tr(L"both unlocked", L"beide frei")
                                       : wide(formatCoopFlagsShort(view_->preflight.localCoopFlags, de_)) + L" / " +
                                             wide(formatCoopFlagsShort(view_->peerCoopFlags, de_));
        default:
            if (c->fit == Fit::Same) return tr(L"same  ·  ", L"gleich  ·  ") + wide(c->mine);
            return tr(L"you ", L"du ") + wide(c->mine) + tr(L"  ·  partner ", L"  ·  Partner ") + wide(c->theirs);
        }
    }
    case K::Roles: {
        static const wchar_t* const n[] = {L"?", L"Lucia", L"Jason"};
        return tr(L"you ", L"du ") + n[view_->myRole % 3] + tr(L"  ·  partner ", L"  ·  Partner ") + n[view_->peerRole % 3];
    }
    case K::Swap: {
        static const wchar_t* const n[] = {L"?", L"Lucia", L"Jason"};
        if (view_->swapAsked) return tr(L"waiting ", L"wartet ") + std::to_wstring((view_->swapLeftMs + 999) / 1000) + L" s";
        if (view_->swapPeerAsked) return std::wstring(n[view_->peerRole % 3]) + tr(L" asks", L" fragt");
        return L"";
    }
    case K::Body: {
        std::wstring s = view_->bodyPhase == 3   ? tr(L"restoring original …", L"stellt Original her …")
                         : view_->bodyPhase == 4 ? tr(L"recovering story lead …", L"holt Story-Figur zurück …")
                         : view_->bodyTransformed ? tr(L"LuzLink body", L"LuzLink-Körper")
                                                 : tr(L"story lead", L"Original-Figur");
        if (view_->bodyWeaponsQueued > 0 && view_->bodyWeaponsTotal > 0) {
            const uint32_t done = view_->bodyWeaponsTotal - view_->bodyWeaponsQueued;
            s += tr(L"  ·  weapons ", L"  ·  Waffen ") + std::to_wstring(done) + L"/" +
                 std::to_wstring(view_->bodyWeaponsTotal);
        } else if (view_->bodyBackedUp) {
            s += view_->bodyBackupOk ? tr(L"  ·  save backed up", L"  ·  gesichert")
                                    : tr(L"  ·  no save folder", L"  ·  kein Save-Ordner");
        }
        return s;
    }
    case K::RestoreBody: return L"";
    case K::HandsUp:
        if (view_->peerPose != Pose::Off) return tr(L"Partner: ", L"Partner: ") + wide(poseName(view_->peerPose, de_));
        if (view_->myHandsUp) return tr(L"active", L"aktiv");
        return tr(L"Shift+F11", L"Umschalt+F11");
    case K::DriverSwap: {
        if (view_->vehSwapPhase != SwapPhase::Idle) return wide(swapPhaseName(view_->vehSwapPhase, de_));
        if (view_->vehLocalSeat == kSeatDriver) return tr(L"you drive", L"du fährst");
        if (view_->vehPeerSeat == kSeatDriver) return tr(L"partner drives", L"Partner fährt");
        return tr(L"ready", L"bereit");
    }
    case K::SavePersonalVeh:
        if (!view_->vehHasSavedPersonal) return tr(L"none saved", L"keins gespeichert");
        return std::to_wstring(view_->vehSavedModCount) + tr(L" mods", L" Mods");
    case K::SummonPersonalVeh:
        return view_->vehLocalPersonalId ? tr(L"active", L"aktiv") : tr(L"summon", L"rufen");
    case K::PersonalVehAccess:
        return wide(personalVehAccessName(view_->vehLocalAccess, de_));
    case K::Probe:
        if (view_->probing) return fmt(L"%.0f %%", view_->probeDone * 100);
        if (view_->probeResult.empty()) return connected ? L"" : none;
        return view_->probeOk ? tr(L"passed", L"bestanden") : tr(L"failed", L"fehlgeschlagen");
    case K::DiagSync:
        if (!connected) return none;
        return wide(syncLevelName(view_->sync.level, de_));
    case K::DiagPuppet: {
        if (!view_->diagHaveSec || !connected) return none;
        const TrafficSec& s = view_->diagSec;
        const uint32_t frames = s.sampleInterp + s.sampleExtrap + s.sampleHeld + s.sampleEarly;
        const float smoothPct = frames ? (100.f * s.sampleInterp / frames) : 100.f;
        std::wstring v = fmt(L"%.1f m", s.errAvgXY) + fmt(L"  ·  %.0f %%", smoothPct) +
                         tr(L"  ·  ", L"  ·  ") + std::to_wstring(s.snaps) + tr(L" snaps", L" Spr.");
        if (de_) std::replace(v.begin(), v.end(), L'.', L',');
        return v;
    }
    case K::DiagCheck: {
        if (!connected) return none;
        std::wstring v;
        if (view_->sync.remotePosErr >= 0.f) {
            v = tr(L"mirror ", L"Spiegel ") + fmt(L"%.1f m", view_->sync.remotePosErr);
            if (de_) std::replace(v.begin(), v.end(), L'.', L',');
        } else {
            v = tr(L"waiting", L"wartet");
        }
        v += L"  ·  " + std::to_wstring(view_->sync.desyncCount) + L" Desync";
        return v;
    }
    case K::DiagStates: {
        if (!view_->diagHaveSec) return none;
        const TrafficSec& s = view_->diagSec;
        auto m = [&](MsgKind k) {
            return std::to_wstring(s.msgOut[static_cast<size_t>(k)].count) + L"/" +
                   std::to_wstring(s.msgIn[static_cast<size_t>(k)].count);
        };
        return L"Ped " + m(MsgKind::Ped) + L"  ·  Veh " + m(MsgKind::Vehicle) + L"  ·  Cbt " + m(MsgKind::Combat);
    }
    case K::DiagEvents: {
        if (!view_->diagHaveSec) return none;
        const TrafficSec& s = view_->diagSec;
        return L"Ev " + std::to_wstring(s.eventsOutTotal()) + L"/" + std::to_wstring(s.eventsInTotal()) +
               tr(L"  ·  res ", L"  ·  neu ") + std::to_wstring(s.resent) +
               tr(L"  ·  held ", L"  ·  geh ") + std::to_wstring(s.statesHeld);
    }
    case K::DiagPerf: {
        if (!view_->diagHaveSec) return none;
        const TrafficSec& s = view_->diagSec;
        std::wstring v = fmt(L"%.2f ms", s.tickAvgUs / 1000.0) + tr(L"  ·  peak ", L"  ·  max ") +
                         fmt(L"%.2f ms", s.tickMaxUs / 1000.0);
        if (de_) std::replace(v.begin(), v.end(), L'.', L',');
        return v;
    }
    case K::DiagAppearance: {
        if (!view_->appearEnabled) return tr(L"off", L"aus");
        if (view_->appearHavePeer) {
            return std::to_wstring(view_->appearPeer.kits.size()) + tr(L" kits  ·  ", L" Kits  ·  ") +
                   std::to_wstring(view_->appearApplied) + L"/" + std::to_wstring(view_->appearFailed) + L" " +
                   wide(view_->appearMethod.empty() ? "-" : view_->appearMethod);
        }
        if (view_->appearHaveLocal) {
            return tr(L"you: ", L"du: ") + std::to_wstring(view_->appearLocal.kits.size()) + tr(L" kits", L" Kits");
        }
        return none;
    }
    case K::DiagEntities: {
        if (!view_->entEnabled) return tr(L"off", L"aus");
        const auto& es = view_->entStats;
        return std::to_wstring(es.visible) + L"/" + std::to_wstring(es.total) +
               tr(L" vis  ·  ", L" akt  ·  ") + std::to_wstring(es.mine) + L"/" + std::to_wstring(es.remote) +
               (es.spawnFailures > 0
                    ? tr(L"  ·  err ", L"  ·  Fehl ") + std::to_wstring(es.spawnFailures)
                    : L"");
    }
    case K::DiagTraffic: {
        if (!view_->popEnabled || view_->popMaxAmbient == 0) return tr(L"interacted only", L"nur Interaktion");
        const auto& ps = view_->popStats;
        std::wstring s = wide(populationModeName(ps.mode, de_));
        if (ps.mode == PopulationMode::NearShared) {
            s += L"  ·  " + std::to_wstring(ps.ambientTotal) + L"/" + std::to_wstring(ps.effectiveBudget);
            if (!ps.host && ps.suppressionActive) s += tr(L"  ·  cap 0", L"  ·  Cap 0");
        } else if (ps.distanceM >= 0.f) {
            s += L"  ·  " + std::to_wstring(static_cast<int>(ps.distanceM + 0.5f)) + L" m";
        }
        return s;
    }
    case K::DiagWanted: {
        const auto& ws = view_->wantedStats;
        if (ws.effectiveMode == WantedMode::Off) return tr(L"off", L"aus");
        std::wstring s = ws.coupled ? tr(L"coupled", L"gekoppelt") : tr(L"independent", L"unabhängig");
        s += L"  ·  " + std::to_wstring(ws.authStars) + L"★";
        if (ws.distanceM >= 0.f)
            s += L"  ·  " + std::to_wstring(static_cast<int>(ws.distanceM + 0.5f)) + L" m";
        return s;
    }
    case K::WantedMode:
        return wide(wantedModeName(view_->wantedMode, de_));
    case K::WantedRadius:
        return std::to_wstring(static_cast<int>(view_->wantedRadiusM + 0.5f)) + L" m";
    case K::DiagWorldProps: {
        const auto& wps = view_->worldPropStats;
        if (!view_->worldDoorsEnabled && !view_->worldPickupsEnabled && !view_->worldObjectsEnabled)
            return tr(L"off", L"aus");
        return std::to_wstring(wps.activeDoors) + tr(L" doors · ", L" Türen · ") +
               std::to_wstring(wps.pickupWonLocal + wps.pickupWonPeer) + L" Pkp";
    }
    case K::DiagExplosions: {
        const auto& ex = view_->explStats;
        if (!view_->explEnabled) return tr(L"off", L"aus");
        return std::to_wstring(ex.explosionsSent) + L"/" + std::to_wstring(ex.explosionsRecv) +
               tr(L" expl · ", L" Expl · ") + std::to_wstring(ex.activeLocalFires + ex.activeRemoteFires) +
               tr(L" fires", L" Feuer");
    }
    case K::StorySlot: {
        const auto& s=view_->story;
        if (s.switching) return tr(L"Story switch",L"Figurenwechsel");
        if (s.phase==StoryPhase::Ready) return tr(L"Verified in memory",L"Im Speicher geprüft");
        if (s.phase==StoryPhase::Failed) return tr(L"Cancelled",L"Abgebrochen");
        if (s.phase==StoryPhase::Offered) return view_->guest ? tr(L"Accept",L"Annehmen") : tr(L"Offered",L"Angeboten");
        if (s.total) return std::to_wstring(100ull*s.done/s.total)+L" %";
        return view_->guest ? tr(L"Waiting for host",L"Warte auf Host") : tr(L"Offer",L"Anbieten");
    }
    case K::DiagWorldState: {
        const auto& ws = view_->worldStateStats;
        if (!view_->worldStateEnabled) return tr(L"off", L"aus");
        return std::to_wstring(ws.activeIpls) + L" IPL · " + std::to_wstring(ws.activeSets) + L" Set" +
               (ws.storyMismatch ? tr(L" · story!", L" · Story!") : L"");
    }
    case K::DiagStreaming: {
        const auto& st = view_->streamStats;
        if (!view_->streamEnabled) return tr(L"off", L"aus");
        std::wstring s = wide(streamZoneName(st.zone, de_));
        if (st.distanceM >= 0.f) {
            if (st.distanceM >= 1000.f)
                s += L"  ·  " + fmt(L"%.1f km", st.distanceM / 1000.f);
            else
                s += L"  ·  " + std::to_wstring(static_cast<int>(st.distanceM + 0.5f)) + L" m";
        }
        return s;
    }
    case K::ChatOpen: return L"";
    case K::PlacePing: return tr(L"ping", L"pingen");
    case K::HudPartner: return view_->hudPartner ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::HudEdgeArrows: return view_->hudEdgeArrows ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CommsBlip: return view_->commsBlip ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CommsColour: return view_->commsColour ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CommsChat: return view_->commsChat ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CommsPings: return view_->commsPings ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CommsPingSound: return view_->commsPingSound ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CommsWaypoint:
        return view_->commsWaypoint == 2 ? tr(L"adopt", L"übernehmen")
               : view_->commsWaypoint == 1 ? tr(L"marker", L"Marker")
                                          : tr(L"off", L"aus");
    case K::DiagMeet: {
        const MeetInfo& m = view_->meet;
        return L"STUN " + std::to_wstring(m.stunAnswered) + L"/" + std::to_wstring(m.stunSent) + L" · punch " +
               std::to_wstring(m.punchesSent) + L"/" + std::to_wstring(m.punchesIn) + L" · LAN " +
               std::to_wstring(m.beaconsSent);
    }
    case K::DiagComms: {
        const auto& cs = view_->commsStats;
        return L"Chat " + std::to_wstring(cs.chatSent) + L"/" + std::to_wstring(cs.chatRecv) +
               tr(L" · wp ", L" · WP ") + std::to_wstring(cs.waypointSent) + L"/" + std::to_wstring(cs.waypointRecv) +
               L" · Ping " + std::to_wstring(cs.pingSent) + L"/" + std::to_wstring(cs.pingRecv);
    }
    case K::DiagVehicles: {
        const auto& vs = view_->vehStats;
        std::wstring s;
        if (view_->vehInSharedCar) {
            s = tr(L"seat ", L"Sitz ") + std::to_wstring(int(view_->vehLocalSeat)) + L"/" +
                std::to_wstring(int(view_->vehPeerSeat));
        } else {
            s = tr(L"on foot", L"zu Fuß");
        }
        s += tr(L" · swap ", L" · Tausch ") + std::to_wstring(vs.swapsCompleted) + tr(L" · rdr ", L" · Um ") +
             std::to_wstring(vs.redirectsTriggered);
        s += L" · Radio ↑" + std::to_wstring(vs.radioSent) + L" ↓" + std::to_wstring(vs.radioReceived) +
             tr(L" applied ", L" übernommen ") + std::to_wstring(vs.radioApplied);
        if (vs.drivebyShots > 0) s += L" · DB " + std::to_wstring(vs.drivebyShots);
        return s;
    }
    case K::DiagVehDetail: {
        const auto& vd = view_->vehDetailStats;
        std::wstring s = wide(vehicleKindName(vd.activeKind, de_)) + L" · " + std::to_wstring(vd.detailsSent) + L"/" +
                         std::to_wstring(vd.detailsRecv);
        if (vd.explosionsSynced > 0) s += tr(L" · expl ", L" · Expl ") + std::to_wstring(vd.explosionsSynced);
        if (vd.remoteReportsSent + vd.remoteReportsAccepted > 0)
            s += tr(L" · rem ", L" · Fern ") + std::to_wstring(vd.remoteReportsSent) + L"/" +
                 std::to_wstring(vd.remoteReportsAccepted);
        return s;
    }
    case K::DiagVehOwner: {
        const auto& vo = view_->vehOwnerStats;
        std::wstring s = view_->vehLocalPersonalId
                             ? (L"#" + std::to_wstring(view_->vehLocalPersonalId) + L" " +
                                wide(personalVehAccessName(view_->vehLocalAccess, de_)))
                             : (view_->vehHasSavedPersonal ? tr(L"saved", L"gespeichert") : tr(L"none", L"keins"));
        s += tr(L" · jack ", L" · Klau ") + std::to_wstring(vo.carjacksCompleted + vo.carjacksGranted);
        if (vo.personalAccessBlocked > 0) s += tr(L" · blk ", L" · Sperr ") + std::to_wstring(vo.personalAccessBlocked);
        return s;
    }
    case K::VehDamage: return view_->vehDamage ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::VehRemoteDamage: return view_->vehRemoteDamage ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::VehLightsHorn: return view_->vehLightsHorn ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::VehTypeProfiles: return view_->vehTypeProfiles ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::WorldDoors: return view_->worldDoorsEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::WorldPickups: return view_->worldPickupsEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::WorldObjects: return view_->worldObjectsEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CombatAim: return view_->gunAim ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CombatArmIk: return view_->gunArmIk ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::CombatThrows: return view_->gunThrows ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::FriendlyFire:
        if (!view_->combatFriendlyFire) return tr(L"off", L"aus");
        return view_->combatEffectiveFF ? tr(L"on", L"an") : tr(L"on (host off)", L"an (Host aus)");
    case K::DiagGunplay:
        return std::to_wstring(view_->gunStats.shotsReplayed) + tr(L" shots · ", L" Schüsse · ") +
               std::to_wstring(view_->gunStats.throwsSent) + L"/" + std::to_wstring(view_->gunStats.throwsSeen) +
               tr(L" throws", L" Würfe");
    case K::DiagCombat:
        return std::to_wstring(view_->combatStats.hitsSent) + L"/" + std::to_wstring(view_->combatStats.hitsRecv) +
               tr(L" hits · FF ", L" Treffer · FF ") +
               (view_->combatEffectiveFF ? tr(L"on", L"an") : tr(L"off", L"aus"));
    case K::DownedEnabled: return view_->downedEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::ReloadSync: return view_->downedReloadSync ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::NoWheelSlowmo: return view_->downedNoWheelSlowmo ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiagDowned:
        return wide(downedPhaseName(view_->downedLocalPhase, de_)) + L" · " +
               tr(L"rev ", L"Bel. ") + std::to_wstring(view_->downedStats.revivesGiven) + L"/" +
               std::to_wstring(view_->downedStats.revivesReceived) + tr(L" · rel ", L" · Nachl. ") +
               std::to_wstring(view_->downedStats.reloadsReplayed);
    case K::RobberyClaimLoot: return tr(L"claim", L"nehmen");
    case K::RobEnabled: return view_->robEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::RobHostages: return view_->robHostages ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::RobSplitMode: return wide(lootSplitModeName(view_->robSplitMode, de_));
    case K::RobHideoutEscape: return view_->robHideoutEscape ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiagRobbery: {
        const auto& rb = view_->robStats;
        std::wstring s = wide(robberyPhaseName(rb.phase, de_));
        if (rb.phase == RobberyPhase::Threatened || rb.phase == RobberyPhase::Emptying)
            s += L" " + std::to_wstring(rb.progressPct) + L"%";
        s += L" · $" + std::to_wstring(rb.totalCashEarned);
        if (rb.activeHostages > 0) s += tr(L" · host ", L" · Geis. ") + std::to_wstring(rb.activeHostages);
        if (rb.bothHidden) s += tr(L" · hidden", L" · versteckt");
        return s;
    }
    case K::EconEnabled: return view_->econEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::EconGuestProfile: return view_->econGuestProfile ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::EconCashTransfers: return view_->econCashTransfers ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::EconProperties: return view_->econProperties ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::EconPropertyAccess: return wide(propertyAccessName(view_->econPropertyAccess, de_));
    case K::EconInventory: return view_->econInventory ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::EconSendCash: return L"$500";
    case K::EconRegisterProp: return tr(L"share", L"teilen");
    case K::EconInviteProp: return tr(L"invite", L"einladen");
    case K::EconAcceptInvite: return wide(view_->econPendingInvite.name);
    case K::EconDeclineInvite:
    case K::MissionDeclineInvite:
    case K::PresenceDeclineInvite: return tr(L"decline", L"ablehnen");
    case K::EconSaveGarage: return std::to_wstring(view_->econStats.localGarageCount) + L"/4";
    case K::EconUseSnack: return tr(L"use", L"nutzen");
    case K::EconGiveMedkit: return tr(L"give", L"geben");
    case K::DiagEconomy: {
        const auto& ec = view_->econStats;
        std::wstring s = L"$" + std::to_wstring(ec.localCash);
        if (ec.peerCash >= 0) s += tr(L" · peer $", L" · Part. $") + std::to_wstring(ec.peerCash);
        s += tr(L" · prop ", L" · Imm. ") + std::to_wstring(ec.localPropertyCount);
        s += tr(L" · items ", L" · Items ") + std::to_wstring(ec.localItemCount);
        return s;
    }
    case K::ShopShops: return view_->shopShops ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::ShopWeaponMods: return view_->shopWeaponMods ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::ShopWorkshops: return view_->shopWorkshops ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::ShopSafehouses: return view_->shopSafehouses ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::ShopRealCash: return view_->shopRealCash ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::ShopBuySnack: return L"$100";
    case K::ShopBuyAmmo: return L"$150";
    case K::ShopBuyArmour: return L"$250";
    case K::ShopRepairVeh: return L"$250";
    case K::ShopWashVeh: return L"$50";
    case K::ShopToggleSleep:
        if (view_->shopStats.sleepLocalAsked) return tr(L"waiting", L"wartet");
        if (view_->shopStats.sleepPeerAsked) return tr(L"confirm", L"zustimmen");
        return L"+6 h";
    case K::ShopGarageCycle: {
        const uint8_t idx = view_->shopGarageSlot;
        return L"#" + std::to_wstring(idx + 1) + L" · " +
               (view_->shopGarageOccupied[idx] ? wide(view_->shopGarageLabels[idx]) : tr(L"empty", L"leer"));
    }
    case K::ShopGarageSave: return L"#" + std::to_wstring(view_->shopGarageSlot + 1);
    case K::ShopGarageSummon: return tr(L"summon", L"rufen");
    case K::DiagShops: {
        const auto& sh = view_->shopStats;
        return tr(L"buy ", L"Kauf ") + std::to_wstring(sh.purchasesLocal) + L"/" + std::to_wstring(sh.purchasesPeer) +
               tr(L" · mods ", L" · Aufs. ") + std::to_wstring(sh.localWeaponCompCount) + L"/" +
               std::to_wstring(sh.peerWeaponCompCount) + tr(L" · rep ", L" · Rep. ") +
               std::to_wstring(sh.workshopRepairs) + tr(L" · sleep ", L" · Schlaf ") +
               std::to_wstring(sh.sleepsCompleted);
    }
    case K::MissionEnabled: return view_->missionEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MissionSuppressGuest: return view_->missionSuppressGuest ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MissionInviteOnStart: return view_->missionInviteOnStart ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MissionCutsceneRelease: return view_->missionCutsceneRelease ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MissionSaveSync: return view_->missionSaveSync ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MissionFarEntities: return view_->missionFarEntities ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StoryWheelGuard: return view_->storyWheelGuard ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StorySwitchMode: return wide(storySwitchModeName(view_->storySwitchMode, de_));
    case K::DialogueEnabled: return view_->dlgEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DialogueSubtitles: return view_->dlgSubtitles ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DialoguePhoneCalls: return view_->dlgPhoneCalls ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DialogueSpeechReplay: return view_->dlgSpeechReplay ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::SaveCoopProgress: return tr(L"save", L"sichern");
    case K::DialogueTestLine: return tr(L"send", L"senden");
    case K::DiagDialogue: {
        const auto& dg = view_->dlgStats;
        std::wstring s = tr(L"lines ", L"Zeilen ") + std::to_wstring(dg.linesSent) + L"/" + std::to_wstring(dg.linesRecv);
        if (dg.peerOnPhone) s += tr(L" · phone!", L" · Telefon!");
        else if (dg.subtitleActive) s += tr(L" · sub", L" · UT");
        s += tr(L" · calls ", L" · Anr. ") + std::to_wstring(dg.callsSent) + L"/" + std::to_wstring(dg.callsRecv);
        return s;
    }
    case K::MissionFlyToHost: return view_->missionInvite.active ? tr(L"invite!", L"Einladung!") : tr(L"fly", L"fliegen");
    case K::MissionSendInvite: return tr(L"invite", L"einladen");
    case K::MissionToggleTest: return view_->missionStats.phase != MissionPhase::Idle ? tr(L"end", L"beenden") : tr(L"start", L"starten");
    case K::DiagMission: {
        const auto& ms = view_->missionStats;
        std::wstring s = wide(missionPhaseName(ms.phase, de_));
        if (ms.activeMissionId != 0) s += L" #" + std::to_wstring(ms.activeMissionId);
        if (ms.puppetReleaseWanted) s += tr(L" · cutscene", L" · Regie");
        if (view_->missionGuestSuppressedApplied) s += tr(L" · suppressed", L" · still");
        s += tr(L" · inv ", L" · Einl. ") + std::to_wstring(ms.invitesAccepted);
        return s;
    }
    case K::StoryAutosaveLock: return view_->storyCoopCfg.autosaveLock ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StorySaveStaging: return view_->storyCoopCfg.saveStaging ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StoryCompanionHints: return view_->storyCoopCfg.companionHints ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StoryCutsceneSync: return view_->storyCoopCfg.cutsceneSync ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StoryCutsceneSkipMutual: return view_->storyCoopCfg.cutsceneSkipMutual ? tr(L"both", L"beide") : tr(L"host", L"Host");
    case K::StoryMissionObjectives: return view_->storyCoopCfg.missionObjectives ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StorySoloAutoSpectate: return view_->storyCoopCfg.soloAutoSpectate ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StoryStageSave: return view_->storyCoopStats.stagedReady ? tr(L"staged", L"gestaged") : tr(L"stage", L"stagen");
    case K::StoryRestoreGuard: return std::to_wstring(view_->storyCoopLockedFiles) + tr(L" files", L" Dateien");
    case K::StoryCutsceneSkip: return view_->storyCoopStats.peerSkipVote ? tr(L"agree!", L"zustimmen!") : tr(L"vote", L"vorschlagen");
    case K::StoryCutsceneToggle: return view_->storyCoopStats.cutsceneMode != CutscenePlaybackMode::Idle ? tr(L"end", L"beenden") : tr(L"start", L"starten");
    case K::StoryMarkObjective: return std::to_wstring(view_->storyCoopStats.objectiveCount) + L"/4";
    case K::StoryTriggerCheckpoint: return std::to_wstring(view_->storyCoopStats.checkpointsSynced);
    case K::StoryFlyToObjective: return tr(L"fly", L"fliegen");
    case K::StoryToggleSolo: return view_->storyCoopStats.soloMissionActive ? tr(L"end", L"beenden") : tr(L"start", L"starten");
    case K::StoryToggleSpectate: return view_->storyCoopStats.spectating ? tr(L"free-roam", L"Freigang") : tr(L"spectate", L"zuschauen");
    case K::DiagStoryCoop: {
        const auto& sc = view_->storyCoopStats;
        std::wstring s = sc.autosaveLocked ? tr(L"H10 on", L"H10 an") : tr(L"H10 off", L"H10 aus");
        if (sc.cutsceneMode != CutscenePlaybackMode::Idle) s += tr(L" · cut", L" · Cut");
        if (sc.spectating) s += tr(L" · spec", L" · Zuschau");
        s += tr(L" · obj ", L" · Ziele ") + std::to_wstring(sc.objectiveCount) +
             tr(L" · cp ", L" · CP ") + std::to_wstring(sc.checkpointsSynced);
        return s;
    }
    case K::StreamEnabled: return view_->streamEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StreamFarBlip: return view_->streamFarBlip ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::StreamHideDist: return std::to_wstring(static_cast<int>(view_->streamHideDistM + 0.5f)) + L" m";
    case K::PresenceInteriors: return view_->presenceCfg.interiorsEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PresencePortalRefresh: return view_->presenceCfg.portalRefreshEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PresenceSideActivities: return view_->presenceCfg.sideActivitiesEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PresenceCycleAct: return wide(sideActivityName(view_->presenceSelectedAct, de_));
    case K::PresenceToggleAct:
        return view_->presenceStats.localActivity.active
                   ? wide(sideActivityName(view_->presenceStats.localActivity.kind, de_))
                   : tr(L"start", L"starten");
    case K::PresenceSendInvite: return wide(sideActivityName(view_->presenceSelectedAct, de_));
    case K::PresenceAcceptInvite: return tr(L"fly & join", L"fliegen");
    case K::PresenceRefreshPortal: return std::to_wstring(view_->presenceStats.portalRefreshesTriggered);
    case K::SkyCamFx: return view_->presCfg.skycamFx ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::SkyCamSound: return view_->presCfg.skycamSound ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::Transitions: return view_->presCfg.transitions ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::SkyCamPostFxTrace: return view_->presTraceActive ? tr(L"tracing", L"aktiv") : tr(L"off", L"aus");
    case K::SkyCamPostFxApply: {
        const uint32_t h = view_->presTraceSwitchHash ? view_->presTraceSwitchHash
                         : (view_->presTraceLastHash ? view_->presTraceLastHash : 0x15B714F1u);
        wchar_t buf[32]{};
        std::swprintf(buf, 32, L"0x%08X", h);
        return buf;
    }
    case K::PreviewSkyCam: return tr(L"fly", L"fliegen");
    case K::PreviewTransition: return tr(L"play", L"testen");
    case K::LookEnabled: return view_->lookEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::SpeechEnabled: return view_->speechEnabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::SpeechTestLine: return tr(L"speak", L"sprechen");
    case K::StoryActivateSave:
        return view_->storyCoopSaveActivated
                   ? wide(view_->storyCoopActivatedSlot.empty() ? std::string("armed") : view_->storyCoopActivatedSlot)
                   : tr(L"activate", L"aktivieren");
    case K::DiagLookSpeech: {
        const auto& ls = view_->lookStats;
        const auto& ss = view_->speechStats;
        return tr(L"look ", L"Blick ") + std::to_wstring(ls.eyeContacts) + tr(L" · sp ", L" · Spr ") +
               std::to_wstring(ss.played) + L"/" + std::to_wstring(ss.recv) + tr(L" · sw ", L" · Sw ") +
               std::to_wstring(view_->switchSoloBlocked);
    }
    case K::DiagPresentation: {
        const auto& pt = view_->presStats;
        return tr(L"flights ", L"Flüge ") + std::to_wstring(pt.skyFlights) + tr(L" · wav ", L" · Ton ") +
               std::to_wstring(pt.skySoundsPlayed) + tr(L" · α ", L" · α ") +
               std::to_wstring(pt.puppetFadeIns) + L"/" + std::to_wstring(pt.puppetFadeOuts) +
               tr(L" · fade ", L" · Bl. ") +
               std::to_wstring(pt.reviveFades + pt.checkpointFades + pt.disconnectFades + pt.bodyRestoreFades);
    }
    case K::DiagPresence: {
        const auto& pr = view_->presenceStats;
        std::wstring s = pr.sameInterior
                             ? tr(L"same int", L"gl. Raum")
                             : (pr.localInterior.inside || pr.peerInterior.inside ? tr(L"split int", L"getrennt")
                                                                                  : tr(L"outside", L"draußen"));
        s += tr(L" · ref ", L" · Ref ") + std::to_wstring(pr.portalRefreshesTriggered);
        if (pr.localActivity.active || pr.peerActivity.active) {
            s += L" · " + wide(sideActivityName(pr.localActivity.kind, de_)) + L"/" +
                 wide(sideActivityName(pr.peerActivity.kind, de_));
        }
        return s;
    }
    case K::DiagSave: return tr(L"save", L"speichern");
    case K::PreflightSaveNotice:
        return view_->preflight.backupDoneThisSession
                   ? tr(L"backup ", L"Backup ") + wide(view_->preflight.lastBackupStamp)
                   : tr(L"no backup yet", L"noch kein Backup");
    case K::PreflightQuickSave:
        switch (view_->preflight.saveOpState) {
        case SaveOpState::Queued: return tr(L"saving…", L"speichert…");
        case SaveOpState::Done: return tr(L"saved", L"gespeichert");
        case SaveOpState::Unavailable: return tr(L"save manually", L"manuell nötig");
        default: return tr(L"save now", L"jetzt speichern");
        }
    case K::PreflightBackup:
        return view_->preflight.backupDoneThisSession
                   ? tr(L"OK · ", L"OK · ") + wide(view_->preflight.lastBackupStamp)
                   : tr(L"create backup", L"Backup anlegen");
    case K::PreflightSwitchStatus:
        return wide(switchUnlockStateName(view_->preflight.switchState, de_));
    case K::PreflightWarnSetting:
        return view_->preflight.config.warnBeforeFirstConnect ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PreflightExpUnlock:
        return view_->preflight.config.experimentalUnlock ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PreflightExpRamSwitch:
        return view_->preflight.config.experimentalRamSwitch ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PreflightConfirm:
        return view_->preflight.canProceed ? tr(L"continue", L"weiter") : tr(L"locked", L"gesperrt");
    case K::PreflightCancel: return tr(L"back", L"zurück");
    case K::ReleaseNotes: return L"v" + std::wstring(kVersion) + tr(L"  ·  highlights", L"  ·  Neuigkeiten");
    case K::DiagResync: {
        const auto& rs = view_->resyncStats;
        if (!connected) return tr(L"offline", L"offline");
        return tr(L"auto ", L"Auto ") + std::to_wstring(rs.autoTriggered) + tr(L" · ack ", L" · OK ") +
               std::to_wstring(rs.acksRecv) + tr(L" · run", L" · abgleichen");
    }
    case K::DiscordStatus: {
        const auto& ds = view_->discordStats;
        if (!ds.enabled) return tr(L"Off", L"Aus");
        if (!ds.connected) return tr(L"Disconnected (waiting)", L"Getrennt (wartet)");
        if (!ds.ready) return tr(L"Connecting…", L"Verbindet…");
        std::wstring s = tr(L"Connected", L"Verbunden");
        if (ds.inviteReady) s += tr(L" · Invites active", L" · Einladungen aktiv");
        else if (ds.allowJoin) s += tr(L" · Ready", L" · Bereit");
        return s;
    }
    case K::DiscordPrepareInvite:
        return view_->discordStats.inviteReady ? tr(L"active", L"aktiv") : tr(L"host & invite", L"hosten & einladen");
    case K::DiscordAcceptReq: return tr(L"accept", L"annehmen");
    case K::DiscordDeclineReq: return tr(L"decline", L"ablehnen");
    case K::DiscordEnabled: return view_->discordCfg.enabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiscordAllowJoin:
        return view_->discordCfg.allowJoin ? tr(L"Invite & Ask", L"Auf Anfrage & Einladung") : tr(L"Off", L"Aus");
    case K::DiscordAutoAccept: return view_->discordCfg.autoAcceptFriends ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiscordShowCharacter: return view_->discordCfg.showCharacter ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiscordShowActivity: return view_->discordCfg.showActivity ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiscordShowPartner: return view_->discordCfg.showPartner ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiscordStatusDisplay: {
        const uint8_t m = std::min<uint8_t>(view_->discordCfg.statusDisplay, 2u);
        if (m == 1) return tr(L"State", L"Zustand");
        if (m == 2) return tr(L"Details", L"Details");
        return tr(L"Game name", L"Spielname");
    }
    case K::DiscordRegisterUri:
        return view_->discordStats.uriRegistered ? tr(L"registered (remove)", L"registriert (entfernen)")
                                                 : tr(L"register (HKCU)", L"registrieren (HKCU)");
    case K::DiagDiscord: {
        const auto& ds = view_->discordStats;
        std::wstring s = ds.ready ? (tr(L"IPC #", L"IPC #") + std::to_wstring(ds.pipeIndex))
                                  : (ds.enabled ? tr(L"offline", L"offline") : tr(L"off", L"aus"));
        if (ds.inviteReady) s += tr(L" · invite", L" · Einl.");
        s += tr(L" · tx ", L" · Akt. ") + std::to_wstring(ds.activitiesSent);
        if (ds.joinRequestsIn > 0 || ds.joinsReceived > 0) {
            s += tr(L" · req ", L" · Anfr. ") + std::to_wstring(ds.joinRequestsIn) + L"/" +
                 std::to_wstring(ds.joinsReceived);
        }
        return s;
    }
    case K::IntEnabled: return view_->intCfg.enabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::IntStyle: return wide(interactionStyleName(view_->intCfg.style, de_));
    case K::IntHideTaunt: return view_->intCfg.hideVanillaTaunt ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::IntKeepPill: return view_->intCfg.keepPillFallback ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::IntMaxRange: return std::to_wstring(static_cast<int>(view_->intCfg.maxRangeM + 0.5f)) + L" m";
    case K::IntVehicleCtx: return view_->intCfg.vehicleContext ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::IntCompanionOrders: return view_->intCfg.companionOrders ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::IntCoupleActions: return view_->intCfg.coupleActions ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::IntGreetTest: return tr(L"greet", L"grüßen");
    case K::IntCompanionToggle:
        return view_->intStats.companionHolding ? tr(L"waiting -> follow", L"wartet -> folgen")
                                                : tr(L"following -> wait", L"folgt -> warten");
    case K::DiagInteraction: {
        const auto& is = view_->intStats;
        std::wstring s = wide(interactionContextName(is.activeContext, de_));
        s += L" · " + wide(inputKindName(is.inputKind, de_));
        if (is.gxtHookActive) s += L" · GXT";
        if (is.holdingHands) s += tr(L" · HANDS", L" · HÄNDE");
        s += tr(L" · hits ", L" · Fokus ") + std::to_wstring(is.focusHits);
        s += tr(L" · act ", L" · Akt. ") + std::to_wstring(is.actionsTriggered);
        if (is.kissesSent + is.kissesRecv > 0) {
            s += tr(L" · kiss ", L" · Kuss ") + std::to_wstring(is.kissesSent) + L"/" + std::to_wstring(is.kissesRecv);
        }
        if (is.greetsSent + is.greetsRecv > 0) {
            s += tr(L" · gr ", L" · Gr. ") + std::to_wstring(is.greetsSent) + L"/" + std::to_wstring(is.greetsRecv);
        }
        return s;
    }
    case K::MapUiFollowPartner:
        return view_->mapUiHud.followActive ? tr(L"active -> stop", L"aktiv -> stoppen") : tr(L"start", L"starten");
    case K::MapUiAdoptPeerWp:
        return view_->commsWaypointM >= 0.f ? wide(distanceText(view_->commsWaypointM, de_)) : tr(L"adopt", L"übernehmen");
    case K::MapUiEnabled: return view_->mapUiCfg.enabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiIndepWp: return view_->mapUiCfg.independentWaypoints ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiPassengerAdopt: return view_->mapUiCfg.passengerAdopt ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiClickableDots: return view_->mapUiCfg.clickableDots ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiFollowWp: return view_->mapUiCfg.followPartnerWp ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiHideHud: return view_->mapUiCfg.hideHudOnMap ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiMinimapPill: return view_->mapUiCfg.minimapPill ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiHoverCard: return view_->mapUiCfg.hoverCard ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiPauseMapRe: return view_->mapUiCfg.pauseMapRe ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::MapUiDiagProbe: return view_->mapUiCfg.diagProbe ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiagMapUi: {
        const auto& ms = view_->mapUiStats;
        std::wstring s = ms.pauseMapReOk ? (ms.pauseMapOpen ? tr(L"map open", L"Karte offen") : tr(L"RE ok", L"RE ok"))
                                         : tr(L"F4 fallback", L"F4-Fallback");
        if (ms.passengerAdopted) s += tr(L" · pass-nav", L" · Beif.-Navi");
        if (ms.followActive) s += tr(L" · follow", L" · folgt");
        s += tr(L" · ev ", L" · Ev ") + std::to_wstring(ms.eventsSent) + L"/" + std::to_wstring(ms.eventsRecv);
        if (ms.badPackets > 0) s += tr(L" · bad ", L" · def ") + std::to_wstring(ms.badPackets);
        return s;
    }
    case K::PhoneTradeOpen:
        return view_->phoneTrade.unreadBadgeCount > 0
            ? (std::to_wstring(view_->phoneTrade.unreadBadgeCount) + tr(L" new", L" neu"))
            : tr(L"open", L"öffnen");
    case K::PhoneTradeEnabled: return view_->phoneTrade.enabled ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PhoneTradeNativeTiles: return view_->phoneTrade.nativeTiles ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PhoneTradeBuckMePrompt: return view_->phoneTrade.buckMePrompt ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PhoneTradeLuzMenuTile: return view_->phoneTrade.luzMenuTile ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::PhoneTradeMaxDist:
        return view_->phoneTrade.maxHandoverDistM <= 0.f
            ? tr(L"everywhere (0 m)", L"überall (0 m)")
            : (std::to_wstring(static_cast<int>(view_->phoneTrade.maxHandoverDistM + 0.5f)) + L" m");
    case K::PhoneTradeEscrowTimeout:
        return std::to_wstring(view_->phoneTrade.escrowTimeoutSec) + L" s";
    case K::PhoneTradeMaxCash:
        return L"$" + std::to_wstring(view_->phoneTrade.maxCashTx);
    case K::PhoneTradeZeroBankFallback:
        return view_->phoneTrade.allowZeroBankPocketFallback ? tr(L"on", L"an") : tr(L"off", L"aus");
    case K::DiagPhoneTrade: {
        const auto& pt = view_->phoneTrade;
        std::wstring s = pt.buckMeActive ? L"BuckMe" : (pt.phoneActive ? tr(L"phone", L"Handy") : tr(L"idle", L"bereit"));
        s += L" · $" + std::to_wstring(pt.bankCash) + L" / $" + std::to_wstring(pt.pocketCash);
        s += tr(L" · tx ", L" · Tx ") + std::to_wstring(pt.stats.commitsOut) + L"/" +
             std::to_wstring(pt.stats.commitsIn);
        if (pt.stats.rollbacks > 0) s += tr(L" · rb ", L" · Rück ") + std::to_wstring(pt.stats.rollbacks);
        if (pt.stats.badPackets > 0) s += tr(L" · bad ", L" · def ") + std::to_wstring(pt.stats.badPackets);
        return s;
    }
    case K::DiagSimLine: {
        static const wchar_t* const enNames[] = {L"off", L"LAN", L"DSL", L"far", L"poor"};
        static const wchar_t* const deNames[] = {L"aus", L"LAN", L"DSL", L"Fern", L"Schlecht"};
        const int i = std::clamp(view_->simLine, 0, 4);
        return de_ ? deNames[i] : enNames[i];
    }
    default: return L"";
    }
}

// ---- Keys -------------------------------------------------------------------------------------------------------

void Card::moveSel(int dir) {
    const auto rs = rows();
    const int n = static_cast<int>(rs.size());
    if (n == 0) return;
    int i = sel_;
    for (int step = 0; step < n; step++) {
        i = (i + dir + n) % n;
        if (selectable(rs[i])) {
            sel_ = i;
            return;
        }
    }
}

void Card::say(const std::wstring& text, Tone tone, double t) {
    status_ = text;
    statusTone_ = tone;
    statusAt_ = t;
}

void Card::activate(const Row& r, double t) {
    switch (r.k) {
    case K::RoomCreate:  // S1.11
        bridge_->push({Cmd::Host, "room", 0});
        return;  // the card stays: the code is shown at once (or the preflight gate)
    case K::RoomJoin: {
        if (room_.size() != kRoomCodeDigits) {
            const std::string fromClip = roomCodeIn(clipboardText(true, 500));
            if (room_.empty() && !fromClip.empty()) {
                room_ = fromClip;
                return say(tr(L"Code pasted — Enter joins", L"Code eingefügt — Enter tritt bei"), Tone::Success, t);
            }
            return say(tr(L"Type the six digits of the room code", L"Die sechs Ziffern des Raumcodes eintippen"),
                       Tone::Warning, t);
        }
        bridge_->push({Cmd::Join, "room:" + room_, 0});
        return;  // the card stays: the search shows here
    }
    case K::RoomCode:
        if (copyText(view_->roomCode))
            say(tr(L"Room code copied: ", L"Raumcode kopiert: ") + wide(roomCodeText(view_->roomCode)), Tone::Success, t);
        return;
    case K::Friend: {  // S1.11b: what Enter does depends on what they are doing
        const View::FriendRow* f = friendOf(r.data);
        const int st = f ? f->status : 0;
        if (st == 2) bridge_->push({Cmd::FriendAction, "join:" + r.data, 0});
        else if (st == 1) bridge_->push({Cmd::FriendAction, (f->requestOut ? "cancel:" : "ask:") + r.data, 0});
        else if (st == 3 || st == 4) say(r.label + tr(L" is already playing", L" spielt schon"), Tone::Warning, t);
        else if (!view_->session) bridge_->push({Cmd::FriendAction, "wait:" + r.data, 0});
        return;
    }
    case K::FriendAccept: bridge_->push({Cmd::FriendAction, "accept:" + r.data, 0}); return;
    case K::FriendDecline: bridge_->push({Cmd::FriendAction, "decline:" + r.data, 0}); return;
    case K::FriendsOnline: bridge_->push({Cmd::FriendsOnline, "", view_->friendsOnline ? 0 : 1}); return;
    case K::FriendsOn: bridge_->push({Cmd::FriendsOn, "", view_->friendsOn ? 0 : 1}); return;
    case K::Host: {
        const bool willGate = !view_->preflight.canProceed ||
                              (view_->preflight.config.warnBeforeFirstConnect && !view_->preflight.sessionConfirmed);
        bridge_->push({Cmd::Host, "", 0});
        if (willGate) return;
        break;
    }
    case K::Join: {
        if (join_.empty()) {
            const std::string clip = clipboardText(true, 2000);
            const std::string code = codeIn(clip);
            const std::string addr = code.empty() ? sanitizeAddressPaste(clip, 256u) : std::string();
            const std::string cand = !code.empty() ? code : (looksLikeIpTarget(addr) ? addr : std::string());
            if (!cand.empty()) {
                join_ = cand.substr(0, 256u);
                say(tr(L"Pasted from clipboard — press Enter again to join",
                       L"Aus Zwischenablage eingefügt — nochmal Enter zum Beitreten"),
                    Tone::Success, t);
                return;
            }
            return say(tr(L"Copy the invite code or IP, then press Ctrl+V (or Enter)",
                          L"Erst Einladungscode oder IP kopieren, dann Strg+V (oder Enter)"),
                       Tone::Warning, t);
        }
        const bool willGate = !view_->preflight.canProceed ||
                              (view_->preflight.config.warnBeforeFirstConnect && !view_->preflight.sessionConfirmed);
        bridge_->push({Cmd::Join, join_, 0});
        if (willGate) return;
        break;
    }
    case K::LanHost: {
        const bool willGate = !view_->preflight.canProceed ||
                              (view_->preflight.config.warnBeforeFirstConnect && !view_->preflight.sessionConfirmed);
        bridge_->push({Cmd::Join, r.data, 0});
        if (willGate) return;
        break;
    }
    case K::Invite:
        if (view_->meet.code.empty()) return say(tr(L"One moment: still asking the router", L"Moment: der Router wird noch gefragt"), Tone::Info, t);
        if (copyText(view_->meet.code)) say(tr(L"Invite code copied", L"Einladungscode kopiert"), Tone::Success, t);
        return;
    case K::MyCode:
        if (copyText(view_->meet.returnCode)) say(tr(L"Return code copied: send it to the host", L"Antwortcode kopiert: an den Host schicken"), Tone::Success, t);
        return;
    case K::Reply:
        if (reply_.empty()) {
            const std::string code = codeIn(clipboardText(true, 2000));
            if (looksLikeReturn(code)) {
                reply_ = code.substr(0, 256u);
                return say(tr(L"Return code pasted — press Enter again to open way",
                              L"Antwortcode eingefügt — nochmal Enter zum Verbinden"),
                           Tone::Success, t);
            }
        }
        if (!looksLikeReturn(reply_)) return say(tr(L"Paste your partner's return code (LR-…)", L"Antwortcode des Gasts einfügen (LR-…)"), Tone::Warning, t);
        bridge_->push({Cmd::Join, reply_, 0});  // a return code while hosting is punched
        reply_.clear();
        return say(tr(L"Opening the way …", L"Weg wird geöffnet …"), Tone::Info, t);
    case K::NetLan: bridge_->push({Cmd::NetLan, "", view_->netLan ? 0 : 1}); return;
    case K::NetUpnp: bridge_->push({Cmd::NetUpnp, "", view_->netUpnp ? 0 : 1}); return;
    case K::NetIpv6: bridge_->push({Cmd::NetIpv6, "", view_->netIpv6 ? 0 : 1}); return;
    case K::Last: {
        const bool willGate = !view_->preflight.canProceed ||
                              (view_->preflight.config.warnBeforeFirstConnect && !view_->preflight.sessionConfirmed);
        bridge_->push({Cmd::Join, view_->lastJoined, 0});
        if (willGate) return;
        break;
    }
    case K::Fly: bridge_->push({Cmd::Fly, "", 0}); break;
    case K::StorySlot:
        if (!view_->story.switching && view_->story.phase==(view_->guest ? StoryPhase::Offered : StoryPhase::Idle))
            bridge_->push({Cmd::StorySlot, view_->guest ? "accept" : "offer", static_cast<int>(view_->storyGeneration)});
        break;
    case K::HandsUp: bridge_->push({Cmd::HandsUp, "", 0}); break;
    case K::DriverSwap:
        bridge_->push({Cmd::DriverSwap, "", 0});
        say(tr(L"Driver swap requested …", L"Fahrersitz-Tausch angefragt …"), Tone::Info, t);
        return;
    case K::SavePersonalVeh:
        bridge_->push({Cmd::SavePersonalVeh, "", 0});
        say(tr(L"Saving personal vehicle …", L"Speichere eigenes Fahrzeug …"), Tone::Info, t);
        return;
    case K::SummonPersonalVeh:
        bridge_->push({Cmd::SummonPersonalVeh, "", 0});
        say(tr(L"Summoning personal vehicle …", L"Rufe eigenes Fahrzeug …"), Tone::Info, t);
        return;
    case K::PersonalVehAccess: {
        const int next = (static_cast<int>(view_->vehLocalAccess) + 1) % 3;
        bridge_->push({Cmd::PersonalVehAccess, "", next});
        return;
    }
    case K::Swap: bridge_->push({Cmd::Swap, "", 0}); return;
    case K::RestoreBody:
        bridge_->push({Cmd::RestoreBody, "", 0});
        say(tr(L"Restoring your original lead …", L"Original-Figur wird wiederhergestellt …"), Tone::Info, t);
        return;
    case K::Leave: bridge_->push({Cmd::Leave, "", 0}); return;
    case K::Address:
        if (copyText(r.data)) say(tr(L"Copied: ", L"Kopiert: ") + wide(r.data), Tone::Success, t);
        return;
    case K::Probe:
        if (view_->state != 2) return say(tr(L"Needs a partner", L"Braucht einen Mitspieler"), Tone::Info, t);
        bridge_->push({Cmd::Probe, "", 0});
        say(tr(L"Testing …", L"Teste …"), Tone::Info, t);
        return;
    case K::Name:
        bridge_->push({Cmd::Name, name_, 0});
        nameDirty_ = false;
        return say(tr(L"Saved", L"Gespeichert"), Tone::Success, t);
    case K::Port: {
        const int p = atoi(port_.c_str());
        if (p < 1024 || p > 65535) return say(tr(L"A port from 1024 to 65535", L"Ein Port von 1024 bis 65535"), Tone::Error, t);
        bridge_->push({Cmd::Port, "", p});
        portDirty_ = false;
        return say(tr(L"Saved: from the next session", L"Gespeichert: ab der nächsten Sitzung"), Tone::Success, t);
    }
    case K::Panel: bridge_->push({Cmd::Panel, "", view_->panel ? 0 : 1}); return;
    case K::Tags: bridge_->push({Cmd::Tags, "", view_->tags ? 0 : 1}); return;
    case K::ChatOpen:
        close();
        openChat();
        return;
    case K::PlacePing:
        bridge_->push({Cmd::PlacePing, "", 0});
        break;  // closes card so user immediately sees the 3D ping
    case K::HudPartner: bridge_->push({Cmd::HudPartner, "", view_->hudPartner ? 0 : 1}); return;
    case K::HudEdgeArrows: bridge_->push({Cmd::HudEdgeArrows, "", view_->hudEdgeArrows ? 0 : 1}); return;
    case K::SkyCamFx: bridge_->push({Cmd::SkyCamFx, "", view_->presCfg.skycamFx ? 0 : 1}); return;
    case K::SkyCamSound: bridge_->push({Cmd::SkyCamSound, "", view_->presCfg.skycamSound ? 0 : 1}); return;
    case K::Transitions: bridge_->push({Cmd::Transitions, "", view_->presCfg.transitions ? 0 : 1}); return;
    case K::SkyCamPostFxTrace: bridge_->push({Cmd::SkyCamPostFxTrace, "", view_->presTraceActive ? 0 : 1}); return;
    case K::SkyCamPostFxApply: bridge_->push({Cmd::SkyCamPostFxApply, "", 0}); return;
    case K::PreviewSkyCam:
        bridge_->push({Cmd::PreviewSkyCam, "", 0});
        break;  // closes card so player immediately sees the SkyCam flight & FX
    case K::PreviewTransition:
        bridge_->push({Cmd::PreviewTransition, "", 0});
        break;  // closes card so player immediately sees the full-screen fade transition
    case K::CommsBlip: bridge_->push({Cmd::CommsBlip, "", view_->commsBlip ? 0 : 1}); return;
    case K::CommsColour: bridge_->push({Cmd::CommsColour, "", view_->commsColour ? 0 : 1}); return;
    case K::CommsWaypoint:
        bridge_->push({Cmd::CommsWaypoint, "", (std::clamp(view_->commsWaypoint, 0, 2) + 1) % 3});
        return;
    case K::CommsChat: bridge_->push({Cmd::CommsChat, "", view_->commsChat ? 0 : 1}); return;
    case K::CommsPings: bridge_->push({Cmd::CommsPings, "", view_->commsPings ? 0 : 1}); return;
    case K::CommsPingSound: bridge_->push({Cmd::CommsPingSound, "", view_->commsPingSound ? 0 : 1}); return;
    case K::Resume: bridge_->push({Cmd::Resume, "", view_->resume ? 0 : 1}); return;
    case K::Upload: {
        static const uint32_t steps[] = {0, 16, 32, 64, 128};
        size_t i = 0;
        while (i < 5 && steps[i] != view_->upload) i++;
        bridge_->push({Cmd::Upload, "", static_cast<int>(steps[(i + 1) % 5])});
        return;
    }
    case K::DiagNetLog: bridge_->push({Cmd::NetLog, "", view_->netLogOn ? 0 : 1}); return;
    case K::DiagSave:
        bridge_->push({Cmd::DiagSave, "", 0});
        say(tr(L"Saving diagnostic snapshot …", L"Speichere Diagnose-Bericht …"), Tone::Info, t);
        return;
    case K::DiagResync:
        if (!view_->session || view_->state != 2) {
            say(tr(L"Connect first to resync.", L"Erst verbinden zum Abgleichen."), Tone::Warning, t);
            return;
        }
        bridge_->push({Cmd::ResyncNow, "", 0});
        say(tr(L"Requesting targeted resync (S12.6) …", L"Fordere gezielten Abgleich an (S12.6) …"), Tone::Info, t);
        return;
    case K::DiagSimLine: {
        const int next = (std::clamp(view_->simLine, 0, 4) + 1) % 5;
        bridge_->push({Cmd::SimLine, "", next});
        return;
    }
    case K::WantedMode: {
        const int next = (static_cast<int>(view_->wantedMode) + 1) % 3;
        bridge_->push({Cmd::WantedMode, "", next});
        return;
    }
    case K::WantedRadius: {
        static const int steps[] = {80, 120, 180, 250};
        const int cur = static_cast<int>(view_->wantedRadiusM + 0.5f);
        size_t i = 0;
        while (i < 4 && steps[i] <= cur) i++;
        bridge_->push({Cmd::WantedRadius, "", steps[i % 4]});
        return;
    }
    case K::WorldDoors: bridge_->push({Cmd::WorldDoors, "", view_->worldDoorsEnabled ? 0 : 1}); return;
    case K::WorldPickups: bridge_->push({Cmd::WorldPickups, "", view_->worldPickupsEnabled ? 0 : 1}); return;
    case K::WorldObjects: bridge_->push({Cmd::WorldObjects, "", view_->worldObjectsEnabled ? 0 : 1}); return;
    case K::CombatAim: bridge_->push({Cmd::CombatAim, "", view_->gunAim ? 0 : 1}); return;
    case K::CombatArmIk: bridge_->push({Cmd::CombatArmIk, "", view_->gunArmIk ? 0 : 1}); return;
    case K::CombatThrows: bridge_->push({Cmd::CombatThrows, "", view_->gunThrows ? 0 : 1}); return;
    case K::FriendlyFire: bridge_->push({Cmd::FriendlyFire, "", view_->combatFriendlyFire ? 0 : 1}); return;
    case K::DownedEnabled: bridge_->push({Cmd::DownedEnabled, "", view_->downedEnabled ? 0 : 1}); return;
    case K::ReloadSync: bridge_->push({Cmd::ReloadSync, "", view_->downedReloadSync ? 0 : 1}); return;
    case K::NoWheelSlowmo: bridge_->push({Cmd::NoWheelSlowmo, "", view_->downedNoWheelSlowmo ? 0 : 1}); return;
    case K::StreamEnabled: bridge_->push({Cmd::StreamEnabled, "", view_->streamEnabled ? 0 : 1}); return;
    case K::StreamFarBlip: bridge_->push({Cmd::StreamFarBlip, "", view_->streamFarBlip ? 0 : 1}); return;
    case K::StreamHideDist: {
        static const int steps[] = {200, 320, 450, 600};
        const int cur = static_cast<int>(view_->streamHideDistM + 0.5f);
        size_t i = 0;
        while (i < 4 && steps[i] <= cur) i++;
        bridge_->push({Cmd::StreamHideDist, "", steps[i % 4]});
        return;
    }
    case K::VehDamage: bridge_->push({Cmd::VehDamage, "", view_->vehDamage ? 0 : 1}); return;
    case K::VehRemoteDamage: bridge_->push({Cmd::VehRemoteDamage, "", view_->vehRemoteDamage ? 0 : 1}); return;
    case K::VehLightsHorn: bridge_->push({Cmd::VehLightsHorn, "", view_->vehLightsHorn ? 0 : 1}); return;
    case K::VehTypeProfiles: bridge_->push({Cmd::VehTypeProfiles, "", view_->vehTypeProfiles ? 0 : 1}); return;
    case K::RobEnabled: bridge_->push({Cmd::RobberyEnabled, "", view_->robEnabled ? 0 : 1}); return;
    case K::RobHostages: bridge_->push({Cmd::RobberyHostages, "", view_->robHostages ? 0 : 1}); return;
    case K::RobSplitMode: {
        const int next = view_->robSplitMode == LootSplitMode::Split5050 ? 1 : 0;
        bridge_->push({Cmd::RobberySplitMode, "", next});
        return;
    }
    case K::RobHideoutEscape: bridge_->push({Cmd::RobberyHideoutEscape, "", view_->robHideoutEscape ? 0 : 1}); return;
    case K::RobberyClaimLoot:
        bridge_->push({Cmd::RobberyClaimLoot, "", 0});
        say(tr(L"Claiming register loot …", L"Fordere Kassen-Beute an …"), Tone::Info, t);
        return;
    case K::EconEnabled: bridge_->push({Cmd::EconEnabled, "", view_->econEnabled ? 0 : 1}); return;
    case K::EconGuestProfile: bridge_->push({Cmd::EconGuestProfile, "", view_->econGuestProfile ? 0 : 1}); return;
    case K::EconCashTransfers: bridge_->push({Cmd::EconCashTransfers, "", view_->econCashTransfers ? 0 : 1}); return;
    case K::EconProperties: bridge_->push({Cmd::EconProperties, "", view_->econProperties ? 0 : 1}); return;
    case K::EconPropertyAccess: {
        const int next = (static_cast<int>(view_->econPropertyAccess) + 1) % 3;
        bridge_->push({Cmd::EconPropertyAccess, "", next});
        return;
    }
    case K::EconInventory: bridge_->push({Cmd::EconInventory, "", view_->econInventory ? 0 : 1}); return;
    case K::EconSendCash:
        bridge_->push({Cmd::EconSendCash, "", 500});
        say(tr(L"Sending $500 to partner …", L"Sende 500 $ an Partner …"), Tone::Info, t);
        return;
    case K::EconRegisterProp:
        bridge_->push({Cmd::EconRegisterProp, "", 0});
        return;
    case K::EconInviteProp:
        bridge_->push({Cmd::EconInviteProp, "", 0});
        return;
    case K::EconAcceptInvite:
        bridge_->push({Cmd::EconReplyPropInvite, "", 1});
        return;
    case K::EconDeclineInvite: bridge_->push({Cmd::EconReplyPropInvite, "", 0}); return;
    case K::MissionDeclineInvite: bridge_->push({Cmd::MissionDeclineInvite, "", 0}); return;
    case K::PresenceDeclineInvite: bridge_->push({Cmd::PresenceDeclineInvite, "", 0}); return;
    case K::EconSaveGarage: {
        const int slot = static_cast<int>(view_->econStats.localGarageCount % kMaxGarageSlots);
        bridge_->push({Cmd::EconSaveGarage, "", slot});
        return;
    }
    case K::EconUseSnack:
        bridge_->push({Cmd::EconUseSnack, "", 0});
        return;
    case K::EconGiveMedkit:
        bridge_->push({Cmd::EconGiveMedkit, "", 1});
        return;
    case K::ShopShops: bridge_->push({Cmd::ShopShops, "", view_->shopShops ? 0 : 1}); return;
    case K::ShopWeaponMods: bridge_->push({Cmd::ShopWeaponMods, "", view_->shopWeaponMods ? 0 : 1}); return;
    case K::ShopWorkshops: bridge_->push({Cmd::ShopWorkshops, "", view_->shopWorkshops ? 0 : 1}); return;
    case K::ShopSafehouses: bridge_->push({Cmd::ShopSafehouses, "", view_->shopSafehouses ? 0 : 1}); return;
    case K::ShopRealCash: bridge_->push({Cmd::ShopRealCash, "", view_->shopRealCash ? 0 : 1}); return;
    case K::ShopBuySnack: bridge_->push({Cmd::ShopBuySnack, "", 0}); return;
    case K::ShopBuyAmmo: bridge_->push({Cmd::ShopBuyAmmo, "", 0}); return;
    case K::ShopBuyArmour: bridge_->push({Cmd::ShopBuyArmour, "", 0}); return;
    case K::ShopRepairVeh: bridge_->push({Cmd::ShopRepairVeh, "", 0}); return;
    case K::ShopWashVeh: bridge_->push({Cmd::ShopWashVeh, "", 0}); return;
    case K::ShopToggleSleep: bridge_->push({Cmd::ShopToggleSleep, "", 0}); return;
    case K::ShopGarageCycle: bridge_->push({Cmd::ShopGarageCycle, "", 0}); return;
    case K::ShopGarageSave: bridge_->push({Cmd::ShopGarageSave, "", 0}); return;
    case K::ShopGarageSummon: bridge_->push({Cmd::ShopGarageSummon, "", 0}); return;
    case K::MissionEnabled: bridge_->push({Cmd::MissionEnabled, "", view_->missionEnabled ? 0 : 1}); return;
    case K::MissionSuppressGuest: bridge_->push({Cmd::MissionSuppressGuest, "", view_->missionSuppressGuest ? 0 : 1}); return;
    case K::MissionInviteOnStart: bridge_->push({Cmd::MissionInviteOnStart, "", view_->missionInviteOnStart ? 0 : 1}); return;
    case K::MissionCutsceneRelease: bridge_->push({Cmd::MissionCutsceneRelease, "", view_->missionCutsceneRelease ? 0 : 1}); return;
    case K::MissionSaveSync: bridge_->push({Cmd::MissionSaveSync, "", view_->missionSaveSync ? 0 : 1}); return;
    case K::MissionFarEntities: bridge_->push({Cmd::MissionFarEntities, "", view_->missionFarEntities ? 0 : 1}); return;
    case K::StoryWheelGuard: bridge_->push({Cmd::StoryWheelGuard, "", view_->storyWheelGuard ? 0 : 1}); return;
    case K::StorySwitchMode: {
        const int next = view_->storySwitchMode == StorySwitchMode::Block ? 0
                         : view_->storySwitchMode == StorySwitchMode::Restore ? 1
                                                                              : 2;
        bridge_->push({Cmd::StorySwitchMode, "", next});
        return;
    }
    case K::SaveCoopProgress: bridge_->push({Cmd::SaveCoopProgress, "", 0}); return;
    case K::DialogueEnabled: bridge_->push({Cmd::DialogueEnabled, "", view_->dlgEnabled ? 0 : 1}); return;
    case K::DialogueSubtitles: bridge_->push({Cmd::DialogueSubtitles, "", view_->dlgSubtitles ? 0 : 1}); return;
    case K::DialoguePhoneCalls: bridge_->push({Cmd::DialoguePhoneCalls, "", view_->dlgPhoneCalls ? 0 : 1}); return;
    case K::DialogueSpeechReplay: bridge_->push({Cmd::DialogueSpeechReplay, "", view_->dlgSpeechReplay ? 0 : 1}); return;
    case K::DialogueTestLine: bridge_->push({Cmd::DialogueTestLine, "", 0}); return;
    case K::MissionSendInvite: bridge_->push({Cmd::MissionSendInvite, "", 0}); return;
    case K::MissionToggleTest: bridge_->push({Cmd::MissionToggleTest, "", 0}); return;
    case K::MissionFlyToHost:
        bridge_->push({Cmd::MissionAcceptInvite, "", 0});
        break;  // closes the card cleanly for SkyCam flight!
    case K::StoryAutosaveLock: bridge_->push({Cmd::StoryAutosaveLock, "", view_->storyCoopCfg.autosaveLock ? 0 : 1}); return;
    case K::StorySaveStaging: bridge_->push({Cmd::StorySaveStaging, "", view_->storyCoopCfg.saveStaging ? 0 : 1}); return;
    case K::StoryCompanionHints: bridge_->push({Cmd::StoryCompanionHints, "", view_->storyCoopCfg.companionHints ? 0 : 1}); return;
    case K::StoryCutsceneSync: bridge_->push({Cmd::StoryCutsceneSync, "", view_->storyCoopCfg.cutsceneSync ? 0 : 1}); return;
    case K::StoryCutsceneSkipMutual: bridge_->push({Cmd::StoryCutsceneSkipMutual, "", view_->storyCoopCfg.cutsceneSkipMutual ? 0 : 1}); return;
    case K::StoryMissionObjectives: bridge_->push({Cmd::StoryMissionObjectives, "", view_->storyCoopCfg.missionObjectives ? 0 : 1}); return;
    case K::StorySoloAutoSpectate: bridge_->push({Cmd::StorySoloAutoSpectate, "", view_->storyCoopCfg.soloAutoSpectate ? 0 : 1}); return;
    case K::StoryStageSave: bridge_->push({Cmd::StoryStageSave, "", 0}); return;
    case K::StoryActivateSave: bridge_->push({Cmd::StoryActivateSave, "", 0}); return;
    case K::LookEnabled: bridge_->push({Cmd::LookEnabled, "", view_->lookEnabled ? 0 : 1}); return;
    case K::SpeechEnabled: bridge_->push({Cmd::SpeechEnabled, "", view_->speechEnabled ? 0 : 1}); return;
    case K::SpeechTestLine: bridge_->push({Cmd::SpeechTestLine, "", 0}); return;
    case K::StoryRestoreGuard: bridge_->push({Cmd::StoryRestoreGuard, "", 0}); return;
    case K::StoryCutsceneSkip: bridge_->push({Cmd::StoryCutsceneSkip, "", 0}); return;
    case K::StoryCutsceneToggle: bridge_->push({Cmd::StoryCutsceneToggle, "", 0}); return;
    case K::StoryMarkObjective: bridge_->push({Cmd::StoryMarkObjective, "", 0}); return;
    case K::StoryTriggerCheckpoint: bridge_->push({Cmd::StoryTriggerCheckpoint, "", 0}); return;
    case K::StoryToggleSolo: bridge_->push({Cmd::StoryToggleSolo, "", 0}); return;
    case K::StoryToggleSpectate: bridge_->push({Cmd::StoryToggleSpectate, "", 0}); return;
    case K::StoryFlyToObjective:
        bridge_->push({Cmd::StoryFlyToObjective, "", 0});
        break;  // closes card for SkyCam flight!
    case K::PresenceInteriors: bridge_->push({Cmd::PresenceInteriors, "", view_->presenceCfg.interiorsEnabled ? 0 : 1}); return;
    case K::PresencePortalRefresh: bridge_->push({Cmd::PresencePortalRefresh, "", view_->presenceCfg.portalRefreshEnabled ? 0 : 1}); return;
    case K::PresenceSideActivities: bridge_->push({Cmd::PresenceSideActivities, "", view_->presenceCfg.sideActivitiesEnabled ? 0 : 1}); return;
    case K::PresenceCycleAct: bridge_->push({Cmd::PresenceCycleAct, "", 0}); return;
    case K::PresenceToggleAct: bridge_->push({Cmd::PresenceToggleAct, "", 0}); return;
    case K::PresenceSendInvite: bridge_->push({Cmd::PresenceSendInvite, "", 0}); return;
    case K::PresenceRefreshPortal: bridge_->push({Cmd::PresenceRefreshPortal, "", 0}); return;
    case K::PresenceAcceptInvite:
        bridge_->push({Cmd::PresenceAcceptInvite, "", 0});
        break;  // closes card for SkyCam flight!
    case K::DiscordEnabled: bridge_->push({Cmd::DiscordEnabled, "", view_->discordCfg.enabled ? 0 : 1}); return;
    case K::DiscordAllowJoin: bridge_->push({Cmd::DiscordAllowJoin, "", view_->discordCfg.allowJoin ? 0 : 1}); return;
    case K::DiscordAutoAccept: bridge_->push({Cmd::DiscordAutoAccept, "", view_->discordCfg.autoAcceptFriends ? 0 : 1}); return;
    case K::DiscordShowCharacter: bridge_->push({Cmd::DiscordShowCharacter, "", view_->discordCfg.showCharacter ? 0 : 1}); return;
    case K::DiscordShowActivity: bridge_->push({Cmd::DiscordShowActivity, "", view_->discordCfg.showActivity ? 0 : 1}); return;
    case K::DiscordShowPartner: bridge_->push({Cmd::DiscordShowPartner, "", view_->discordCfg.showPartner ? 0 : 1}); return;
    case K::DiscordStatusDisplay:
        bridge_->push({Cmd::DiscordStatusDisplay, "", (view_->discordCfg.statusDisplay + 1) % 3});
        return;
    case K::DiscordAcceptReq: bridge_->push({Cmd::DiscordAcceptReq, r.data, 1}); return;
    case K::DiscordDeclineReq: bridge_->push({Cmd::DiscordDeclineReq, r.data, 0}); return;
    case K::DiscordPrepareInvite: bridge_->push({Cmd::DiscordPrepareInvite, "", 1}); return;
    case K::DiscordRegisterUri:
        bridge_->push({Cmd::DiscordRegisterUri, "", view_->discordStats.uriRegistered ? 0 : 1});
        return;
    case K::IntEnabled: bridge_->push({Cmd::IntEnabled, "", view_->intCfg.enabled ? 0 : 1}); return;
    case K::IntStyle:
        bridge_->push({Cmd::IntStyle, "", (static_cast<int>(view_->intCfg.style) + 1) % 3});
        return;
    case K::IntHideTaunt: bridge_->push({Cmd::IntHideTaunt, "", view_->intCfg.hideVanillaTaunt ? 0 : 1}); return;
    case K::IntKeepPill: bridge_->push({Cmd::IntKeepPill, "", view_->intCfg.keepPillFallback ? 0 : 1}); return;
    case K::IntMaxRange: {
        const int cur = static_cast<int>(view_->intCfg.maxRangeM + 0.5f);
        const int next = cur >= 30 ? 4 : std::min(30, cur + 2);
        bridge_->push({Cmd::IntMaxRange, "", next});
        return;
    }
    case K::IntVehicleCtx: bridge_->push({Cmd::IntVehicleCtx, "", view_->intCfg.vehicleContext ? 0 : 1}); return;
    case K::IntCompanionOrders: bridge_->push({Cmd::IntCompanionOrders, "", view_->intCfg.companionOrders ? 0 : 1}); return;
    case K::IntCoupleActions: bridge_->push({Cmd::IntCoupleActions, "", view_->intCfg.coupleActions ? 0 : 1}); return;
    case K::IntGreetTest: bridge_->push({Cmd::IntGreetTest, "", 0}); return;
    case K::IntCompanionToggle: bridge_->push({Cmd::IntCompanionToggle, "", 0}); return;
    case K::MapUiFollowPartner:
        if (view_->mapUiHud.followActive) bridge_->push({Cmd::MapUiStopFollow, "", 0});
        else bridge_->push({Cmd::MapUiFollowPartner, "", 0});
        return;
    case K::MapUiAdoptPeerWp: bridge_->push({Cmd::MapUiAdoptPeerWp, "", 0}); return;
    case K::MapUiEnabled: bridge_->push({Cmd::MapUiEnabled, "", view_->mapUiCfg.enabled ? 0 : 1}); return;
    case K::MapUiIndepWp: bridge_->push({Cmd::MapUiIndepWp, "", view_->mapUiCfg.independentWaypoints ? 0 : 1}); return;
    case K::MapUiPassengerAdopt: bridge_->push({Cmd::MapUiPassengerAdopt, "", view_->mapUiCfg.passengerAdopt ? 0 : 1}); return;
    case K::MapUiClickableDots: bridge_->push({Cmd::MapUiClickableDots, "", view_->mapUiCfg.clickableDots ? 0 : 1}); return;
    case K::MapUiFollowWp: bridge_->push({Cmd::MapUiFollowWp, "", view_->mapUiCfg.followPartnerWp ? 0 : 1}); return;
    case K::MapUiHideHud: bridge_->push({Cmd::MapUiHideHud, "", view_->mapUiCfg.hideHudOnMap ? 0 : 1}); return;
    case K::MapUiMinimapPill: bridge_->push({Cmd::MapUiMinimapPill, "", view_->mapUiCfg.minimapPill ? 0 : 1}); return;
    case K::MapUiHoverCard: bridge_->push({Cmd::MapUiHoverCard, "", view_->mapUiCfg.hoverCard ? 0 : 1}); return;
    case K::MapUiPauseMapRe: bridge_->push({Cmd::MapUiPauseMapRe, "", view_->mapUiCfg.pauseMapRe ? 0 : 1}); return;
    case K::MapUiDiagProbe: bridge_->push({Cmd::MapUiDiagProbe, "", view_->mapUiCfg.diagProbe ? 0 : 1}); return;
    case K::PhoneTradeOpen:
        close();
        bridge_->push({Cmd::PhoneTradeOpenApp, "", view_->phoneTrade.incomingOffers.empty() ? 0 : 1});
        return;
    case K::PhoneTradeEnabled: bridge_->push({Cmd::PhoneTradeEnabled, "", view_->phoneTrade.enabled ? 0 : 1}); return;
    case K::PhoneTradeNativeTiles: bridge_->push({Cmd::PhoneTradeNativeTiles, "", view_->phoneTrade.nativeTiles ? 0 : 1}); return;
    case K::PhoneTradeBuckMePrompt: bridge_->push({Cmd::PhoneTradeBuckMePrompt, "", view_->phoneTrade.buckMePrompt ? 0 : 1}); return;
    case K::PhoneTradeLuzMenuTile: bridge_->push({Cmd::PhoneTradeLuzMenuTile, "", view_->phoneTrade.luzMenuTile ? 0 : 1}); return;
    case K::PhoneTradeMaxDist: {
        const int cur = static_cast<int>(view_->phoneTrade.maxHandoverDistM + 0.5f);
        const int next = (cur <= 0) ? 6 : (cur < 15) ? 15 : (cur < 50) ? 50 : 0;
        bridge_->push({Cmd::PhoneTradeMaxDist, "", next});
        return;
    }
    case K::PhoneTradeEscrowTimeout: {
        const uint32_t cur = view_->phoneTrade.escrowTimeoutSec;
        const int next = (cur < 30) ? 30 : (cur < 45) ? 45 : (cur < 90) ? 90 : (cur < 180) ? 180 : 15;
        bridge_->push({Cmd::PhoneTradeEscrowTimeout, "", next});
        return;
    }
    case K::PhoneTradeMaxCash: {
        const uint32_t cur = view_->phoneTrade.maxCashTx;
        const int next = (cur < 50000) ? 50000 : (cur < 250000) ? 250000 : (cur < 1000000) ? 1000000 : (cur < 5000000) ? 5000000 : 10000;
        bridge_->push({Cmd::PhoneTradeMaxCash, "", next});
        return;
    }
    case K::PhoneTradeZeroBankFallback:
        bridge_->push({Cmd::PhoneTradeZeroBankFallback, "", view_->phoneTrade.allowZeroBankPocketFallback ? 0 : 1});
        return;
    case K::PreflightSaveNotice: return;
    case K::PreflightSwitchStatus: return;
    case K::PreflightQuickSave:
        bridge_->push({Cmd::PreflightQuickSave, "", 0});
        say(tr(L"Requesting in-game quicksave …", L"Schnellspeichern wird angefordert …"), Tone::Info, t);
        return;
    case K::PreflightBackup:
        bridge_->push({Cmd::PreflightBackup, "", 0});
        say(tr(L"Creating save backup …", L"Erstelle Spielstand-Backup …"), Tone::Info, t);
        return;
    case K::PreflightWarnSetting:
        bridge_->push({Cmd::PreflightWarn, "", view_->preflight.config.warnBeforeFirstConnect ? 0 : 1});
        return;
    case K::PreflightExpUnlock:
        bridge_->push({Cmd::PreflightExpUnlock, "", view_->preflight.config.experimentalUnlock ? 0 : 1});
        return;
    case K::PreflightExpRamSwitch:
        bridge_->push({Cmd::PreflightExpRamSwitch, "", view_->preflight.config.experimentalRamSwitch ? 0 : 1});
        return;
    case K::PreflightConfirm:
        if (!view_->preflight.canProceed) {
            return say(tr(L"Jason/Lucia switch locked: enable Experimental unlock above first",
                          L"Jason/Lucia-Wechsel gesperrt: zuerst oben Experimentellen Unlock aktivieren"),
                       Tone::Warning, t);
        }
        bridge_->push({Cmd::PreflightConfirm, "", 0});
        break;  // closes card cleanly as Host/Join starts!
    case K::PreflightCancel:
        bridge_->push({Cmd::PreflightCancel, "", 0});
        return;
    case K::ReleaseNotes:
        if (copyText("https://github.com/acuteflower/luzlink/releases/tag/v0.19.2")) {
            say(tr(L"Copied release URL for v0.19.2", L"Release-Link zu v0.19.2 kopiert"), Tone::Success, t);
        }
        return;
    default: return;
    }
    // Host, join, fly: the card makes way for the game.
    close();
}

void Card::onKey(const Key& k, double t) {
    auto rs = rows();
    if (sel_ < 0 || sel_ >= static_cast<int>(rs.size()) || !selectable(rs[sel_])) moveSel(1);
    if (sel_ < 0 || sel_ >= static_cast<int>(rs.size())) return;
    const Row& r = rs[sel_];
    std::string* f = field(r.k);
    if (r.k == K::Friend && k.vk == VK_DELETE) {  // S1.11: twice removes a friend
        if (forgetArmed_ == r.data && t - forgetAt_ < 3) {
            bridge_->push({Cmd::FriendForget, r.data, 0});
            forgetArmed_.clear();
        } else {
            forgetArmed_ = r.data, forgetAt_ = t;
            say(tr(L"Press Del again to remove ", L"Nochmal Entf entfernt ") + r.label, Tone::Warning, t);
        }
        return;
    }
    if (r.k == K::RoomJoin) {  // S1.11: six digits, nothing else
        const bool doPaste = (k.ctrl && (k.vk == 'V' || k.vk == 'v')) || (k.shift && k.vk == VK_INSERT);
        if (doPaste) {
            const std::string code = roomCodeIn(clipboardText(true, 500));
            if (code.empty()) return say(tr(L"No six-digit code on the clipboard", L"Kein sechsstelliger Code in der Zwischenablage"), Tone::Warning, t);
            room_ = code;
            return;
        }
        if (k.vk == VK_BACK) {
            if (!room_.empty()) room_.pop_back();
            return;
        }
        if (k.ctrl && k.vk == 'A') return room_.clear();
        if (k.ch >= L'0' && k.ch <= L'9' && !k.ctrl) {
            if (room_.size() < kRoomCodeDigits) room_.push_back(static_cast<char>(k.ch));
            return;
        }
        f = nullptr;  // arrows, Enter, Esc as on any row
    }
    // Typing into the chosen field: digits, letters, dots, colons, also from the number pad.
    if (f) {
        const size_t most = r.k == K::Join || r.k == K::Reply ? 256u : 64u;  // invite/return codes are long
        const bool doPaste = (k.ctrl && (k.vk == 'V' || k.vk == 'v')) || (k.shift && k.vk == VK_INSERT);
        if (doPaste) {
            const std::string clip = clipboardText(true, 2000);
            if (clip.empty()) {
                say(tr(L"Clipboard is empty or busy — copy again", L"Zwischenablage leer oder blockiert — nochmal kopieren"),
                    Tone::Warning, t);
                return;
            }
            if (r.k == K::Join || r.k == K::Reply) {
                const std::string code = codeIn(clip);
                if (!code.empty()) {
                    *f = code.substr(0, most);
                    say(tr(L"Code pasted: ", L"Code eingefügt: ") + shortCode(*f), Tone::Success, t);
                    return;
                }
                const std::string clean = sanitizeAddressPaste(clip, most);
                if (clean.empty()) {
                    say(tr(L"Clipboard has no invite code or IP address",
                           L"Zwischenablage enthält keinen Code und keine IP"),
                        Tone::Warning, t);
                    return;
                }
                *f = clean;
                say(tr(L"Pasted: ", L"Eingefügt: ") + shortCode(*f), Tone::Success, t);
                return;
            }
            if (r.k == K::Port) {
                std::string digits;
                for (char c : clip)
                    if (c >= '0' && c <= '9' && digits.size() < 5) digits.push_back(c);
                if (!digits.empty()) {
                    *f = std::move(digits);
                    portDirty_ = true;
                }
                return;
            }
            for (char c : clip)
                if (f->size() < 32u) f->push_back(c);
            if (r.k == K::Name) nameDirty_ = true;
            return;
        }
        if (k.ctrl && k.vk == 'A') {
            f->clear();
            return;
        }
        if (k.vk == VK_BACK) {
            if (!f->empty()) f->pop_back();
            if (r.k == K::Name) nameDirty_ = true;
            if (r.k == K::Port) portDirty_ = true;
            return;
        }
        const wchar_t c = k.ch;
        const bool ok = r.k == K::Port ? (c >= L'0' && c <= L'9')
                        : r.k == K::Name ? (c >= 32 && c != 127)
                                         : addressChar(c);
        if (c && ok && !k.ctrl) {
            if (f->size() < (r.k == K::Port ? 5u : r.k == K::Name ? 32u : most)) {
                if (c < 128) f->push_back(static_cast<char>(c));
                else *f += utf8(std::wstring(1, c));
            }
            if (r.k == K::Name) nameDirty_ = true;
            if (r.k == K::Port) portDirty_ = true;
            return;
        }
    }
    auto switchTab = [&](int dir) {
        tab_ = (tab_ + dir + 5) % 5;
        sel_ = 0;
        moveSel(1);
        pageAt_ = t;
        pageDir_ = dir;
        list_.reset();
    };
    switch (k.vk) {
    case VK_UP:
    case VK_NUMPAD8:
    case VK_GAMEPAD_DPAD_UP: moveSel(-1); break;
    case VK_DOWN:
    case VK_NUMPAD2:
    case VK_TAB:
    case VK_GAMEPAD_DPAD_DOWN: moveSel(1); break;
    case VK_PRIOR:
    case VK_NUMPAD7:
    case VK_GAMEPAD_LEFT_SHOULDER: switchTab(-1); break;
    case VK_NEXT:
    case VK_NUMPAD9:
    case VK_GAMEPAD_RIGHT_SHOULDER: switchTab(1); break;
    case VK_LEFT:
    case VK_RIGHT:
    case VK_NUMPAD4:
    case VK_NUMPAD6:
    case VK_GAMEPAD_DPAD_LEFT:
    case VK_GAMEPAD_DPAD_RIGHT: {
        const bool left = k.vk == VK_LEFT || k.vk == VK_NUMPAD4 || k.vk == VK_GAMEPAD_DPAD_LEFT;
        if (r.k == K::Panel || r.k == K::Tags || r.k == K::Resume || r.k == K::DiagNetLog || r.k == K::HudPartner ||
            r.k == K::PreflightWarnSetting || r.k == K::PreflightExpUnlock || r.k == K::PreflightExpRamSwitch ||
            r.k == K::HudEdgeArrows || r.k == K::SkyCamFx || r.k == K::SkyCamSound || r.k == K::Transitions ||
            r.k == K::SkyCamPostFxTrace || r.k == K::CommsBlip || r.k == K::CommsColour || r.k == K::CommsChat ||
            r.k == K::CommsPings || r.k == K::CommsPingSound || r.k == K::CombatAim ||
            r.k == K::CombatArmIk || r.k == K::CombatThrows || r.k == K::FriendlyFire ||
            r.k == K::DownedEnabled || r.k == K::ReloadSync || r.k == K::NoWheelSlowmo ||
            r.k == K::DiscordEnabled || r.k == K::DiscordAllowJoin || r.k == K::DiscordAutoAccept ||
            r.k == K::DiscordShowCharacter || r.k == K::DiscordShowActivity || r.k == K::DiscordShowPartner ||
            r.k == K::IntEnabled || r.k == K::IntHideTaunt || r.k == K::IntKeepPill ||
            r.k == K::IntVehicleCtx || r.k == K::IntCompanionOrders || r.k == K::IntCoupleActions ||
            r.k == K::MapUiEnabled || r.k == K::MapUiIndepWp || r.k == K::MapUiPassengerAdopt ||
            r.k == K::MapUiClickableDots || r.k == K::MapUiFollowWp || r.k == K::MapUiHideHud ||
            r.k == K::MapUiMinimapPill || r.k == K::MapUiHoverCard || r.k == K::MapUiPauseMapRe ||
            r.k == K::MapUiDiagProbe || r.k == K::PhoneTradeEnabled || r.k == K::PhoneTradeNativeTiles ||
            r.k == K::PhoneTradeBuckMePrompt || r.k == K::PhoneTradeLuzMenuTile ||
            r.k == K::PhoneTradeMaxDist || r.k == K::PhoneTradeEscrowTimeout || r.k == K::PhoneTradeMaxCash ||
            r.k == K::PhoneTradeZeroBankFallback || r.k == K::FriendsOn || r.k == K::FriendsOnline)
            activate(r, t);
        else if (r.k == K::IntStyle) {
            const int next = (std::clamp<int>(static_cast<int>(view_->intCfg.style), 0, 2) + (left ? 2 : 1)) % 3;
            bridge_->push({Cmd::IntStyle, "", next});
        } else if (r.k == K::IntMaxRange) {
            const int cur = static_cast<int>(view_->intCfg.maxRangeM + 0.5f);
            const int next = std::clamp(cur + (left ? -2 : 2), 4, 30);
            bridge_->push({Cmd::IntMaxRange, "", next});
        }
        else if (r.k == K::DiscordStatusDisplay) {
            const int next = (std::clamp<int>(view_->discordCfg.statusDisplay, 0, 2) + (left ? 2 : 1)) % 3;
            bridge_->push({Cmd::DiscordStatusDisplay, "", next});
        }
        else if (r.k == K::CommsWaypoint) {
            const int next = (std::clamp(view_->commsWaypoint, 0, 2) + (left ? 2 : 1)) % 3;
            bridge_->push({Cmd::CommsWaypoint, "", next});
        }
        else if (r.k == K::DiagSimLine) {
            const int next = (std::clamp(view_->simLine, 0, 4) + (left ? 4 : 1)) % 5;
            bridge_->push({Cmd::SimLine, "", next});
        } else switchTab(left ? -1 : 1);  // fields have no cursor: left and right always change the tab
        break;
    }
    case VK_RETURN:
    case VK_NUMPAD5:
    case VK_GAMEPAD_A: activate(r, t); break;
    case VK_ESCAPE:
    case VK_NUMPAD0:
    case VK_GAMEPAD_B:
        // Back, one step at a time: an unsaved edit is dropped, another tab goes back to Sitzung, then it closes.
        if ((r.k == K::Name && nameDirty_) || (r.k == K::Port && portDirty_)) {
            if (r.k == K::Name) name_ = view_->name, nameDirty_ = false;
            else port_ = std::to_string(view_->port), portDirty_ = false;
        } else if (tab_ != 0) {
            switchTab(-tab_);
        } else {
            close();
        }
        break;
    default: break;
    }
}

// ---- Tick -------------------------------------------------------------------------------------------------------

void Card::tick(double t) {
    if (t >= nextLook_) {
        const auto file = home_ + L"\\settings\\Luz.ini";
        const auto stamp = writeTime(file);
        if (stamp != lookTime_) {
            kit_.look.load(file);
            lookTime_ = stamp;
        }
        nextLook_ = t + 0.5;
    }
    if (auto next = bridge_->view()) view_ = std::move(next);
    tickMapUi(t);
    tickPhoneTrade(t);
    if (chatResetPending_.exchange(false, std::memory_order_acq_rel)) {
        chatFresh_ = true;
        chat_.clear();
    }
    if (!nameDirty_) name_ = view_->name;
    if (!portDirty_) port_ = std::to_string(view_->port);
    hud_.store(view_->session || !view_->ghost.empty(), std::memory_order_release);
    fxActive_.store(view_->presOverlay.anyActive(), std::memory_order_release);
    const bool want = want_.load(std::memory_order_acquire);
    if (want && !isOpen_) {
        isOpen_ = true;
        openedAt_ = t;
        pageAt_ = -10;
        list_.reset();
        status_.clear();
        auto rs = rows();
        if (sel_ < 0 || sel_ >= static_cast<int>(rs.size()) || !selectable(rs[sel_])) moveSel(1);
        lock_.claim();  // Luz and LuzMenu close
        InterlockedExchange(&feed().card, 3);
    } else if (!want && isOpen_) {
        isOpen_ = false;
        InterlockedCompareExchange(&feed().card, 0, 3);
    } else if (isOpen_ && lock_.lost()) {
        close();  // another Luz card opened: one at a time
    }
    std::vector<Key> keys;
    {
        std::lock_guard<std::mutex> l(keysLock_);
        keys.swap(keys_);
    }
    // S10.5: the chat line closes with the connection, or when a card takes the screen.
    if (chatWant_.load(std::memory_order_acquire) &&
        (want_.load(std::memory_order_acquire) || view_->state != 2 || !view_->commsChat || feed().card == 1 ||
         feed().card == 2))
        closeChat();
    for (const auto& k : keys) {
        if (isOpen_) onKey(k, t);
        else if (chatWant_.load(std::memory_order_acquire)) chatKeyPressed(k);
        else if (view_->phoneTrade.appOpen) phoneKeyPressed(k);
    }
    // Rows come and go with the session: the choice stays on a row that can be chosen.
    auto rs = rows();
    if (sel_ >= static_cast<int>(rs.size()) || (sel_ >= 0 && !selectable(rs[sel_]))) {
        sel_ = std::min(sel_, static_cast<int>(rs.size()) - 1);
        moveSel(1);
    }
}

// ---- Paint ------------------------------------------------------------------------------------------------------

void Card::paint(Gfx& g, float w, float h, double t) {
    const double dt = std::min(0.1, std::max(0.0, t - last_));
    last_ = t;
    const bool motion = kit_.look.motion();
    const bool want = want_.load(std::memory_order_acquire);
    const float amt =
        motion ? clamp01(amount_.load(std::memory_order_relaxed) + static_cast<float>(want ? dt / 0.28 : -dt / 0.2))
               : (want ? 1.f : 0.f);
    amount_.store(amt, std::memory_order_relaxed);
    const bool hudOn = hud_.load(std::memory_order_acquire) && feed().card != 1 && feed().card != 2;
    const float hs =
        motion ? clamp01(hudShown_.load(std::memory_order_relaxed) + static_cast<float>(hudOn ? dt / 0.3 : -dt / 0.3))
               : (hudOn ? 1.f : 0.f);
    hudShown_.store(hs, std::memory_order_relaxed);
    kit_.prepare(g, h);
    if (view_->presOverlay.anyActive()) paintPresentation(g, w, h);
    if (hs > 0 && !pauseMapHideHud_) paintHud(g, w, h, t, motion ? dt : 0.1, hs * (1 - amt * 0.6f));
    if (hudOn && view_->state == 2) {  // S10.8 partner widget & edge arrows, S10.4 3D pings, S10.5 chat lines, S16.4 map guard
        if (!pauseMapHideHud_) {
            if (view_->hudPartner) paintPartner(g, hs * (1 - amt));
            if (view_->hudEdgeArrows) paintEdgeArrows(g, w, h, hs * (1 - amt));
            if (view_->commsPings) paintPings(g, w, h, t, hs * (1 - amt));
            paintMinimapNavPill(g, w, h, hs * (1 - amt));
        }
        if (view_->commsChat && (!pauseMapHideHud_ || chatWant_.load(std::memory_order_acquire))) {
            paintChat(g, w, h, t);
        }
        paintPauseMapOverlay(g, w, h, t);
    }
    paintPhoneTrade(g, w, h, t);
    if (amt > 0) paintCard(g, w, h, t, motion ? dt : 5.0);
}

void Card::paintStatus(Gfx& g, const luz::ui::Card& c) {
    const float s = c.s, right = c.x1;
    const float top = c.y + 49 * s, bottom = c.y + 86 * s;
    const auto state = stateText();
    const auto f = heading(22, s);
    kit_.textMid(g, state, f, right, top, white(), 2);
    const float dotX = right - kit_.size(g, state, f).width - 16 * s;
    g.dc->FillEllipse(D2D1::Ellipse({dotX, top}, 6 * s, 6 * s), kit_.solid(stateColor()));
    std::wstring under;
    if (view_->state == 2) {
        under = wide(view_->peerName.empty() ? view_->peerLead : view_->peerName);
        if (view_->rttMs > 0) under += fmt(L"  ·  %.0f MS", view_->rttMs);
    } else if (view_->session) {
        under = view_->guest ? target() : L"PORT " + std::to_wstring(view_->listenPort);
    } else {
        under = L"LUZLINK " + std::wstring(kVersion);
    }
    kit_.textMid(g, upper(under), heading(18, s), right, bottom, muted(), 2);
}

void Card::paintField(Gfx& g, float right, float cy, const std::string& text, const std::wstring& empty, bool chosen,
                      bool hl, double t) {
    const float s = kit_.scale();
    const float w = 360 * s, h = 46 * s, x = right - w;
    const auto box = D2D1::RoundedRect(D2D1::RectF(x, cy - h / 2, right, cy + h / 2), 12 * s, 12 * s);
    g.dc->FillRoundedRectangle(box, kit_.solid(hl ? ink(0.10f) : D2D1::ColorF(0x0B0918, 0.55f)));
    g.dc->DrawRoundedRectangle(box, kit_.solid(hl ? ink(0.35f) : white(chosen ? 0.45f : 0.18f)), 1.5f * s);
    const Font f = font(kUi, 24 * s);
    std::wstring shown = wide(text);
    if (kit_.size(g, shown, f).width > w - 36 * s) {  // too long for the box: its end, where the typing is
        size_t from = shown.size() > 40 ? shown.size() - 40 : 1;
        while (from < shown.size() && kit_.size(g, L"…" + shown.substr(from), f).width > w - 36 * s) from++;
        shown = L"…" + shown.substr(from);
    }
    if (shown.empty()) {
        kit_.textMid(g, empty, f, x + 16 * s, cy, hl ? ink(0.45f) : white(0.35f));
    } else {
        kit_.textMid(g, shown, f, x + 16 * s, cy, hl ? ink() : white());
    }
    if (chosen && std::fmod(t, 1.0) < 0.6) {
        const float cx = x + 16 * s + (shown.empty() ? 0 : kit_.size(g, shown, f).width) + 2 * s;
        g.dc->FillRectangle(D2D1::RectF(cx, cy - 13 * s, cx + 2 * s, cy + 13 * s), kit_.solid(hl ? ink() : rgba(kPink)));
    }
}

void Card::paintBar(Gfx& g, float right, float cy, float w, float v, D2D1_COLOR_F fill, bool hl) {
    const float s = kit_.scale(), h = 8 * s, x = right - w;
    const auto track = D2D1::RoundedRect(D2D1::RectF(x, cy - h / 2, right, cy + h / 2), h / 2, h / 2);
    g.dc->FillRoundedRectangle(track, kit_.solid(hl ? ink(0.15f) : white(0.15f)));
    const float vv = std::clamp(v, 0.f, 1.f);
    if (vv > 0.01f)
        g.dc->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, cy - h / 2, x + w * vv, cy + h / 2), h / 2, h / 2),
                                   kit_.solid(fill));
}

void Card::paintCard(Gfx& g, float w, float h, double t, double dt) {
    const luz::ui::Card c = kit_.beginCard(g, w, h, amount_.load(std::memory_order_relaxed), t - openedAt_, L"LINK");
    const float s = c.s, x0 = c.x0, x1 = c.x1;
    paintStatus(g, c);
    kit_.beginPage(g, c, t - pageAt_, pageDir_);
    // S1.11: play first; co-op actions apart; tests and numbers at the back.
    const std::vector<TabLabel> labels = {{tr(L"Play", L"Spielen"), Icon::Play},
                                          {tr(L"Co-op", L"Koop"), Icon::Player},
                                          {tr(L"Connection", L"Verbindung"), Icon::World},
                                          {tr(L"Settings", L"Einstellungen"), Icon::Settings},
                                          {tr(L"Diagnostics", L"Diagnose"), Icon::System}};
    kit_.tabs(g, c, labels, tab_, t);

    const auto rs = rows();
    const float top = kit_.listTop(c), bottom = kit_.listBottom(c), view = bottom - top;
    std::vector<float> ys;
    float total = 0;
    auto rh = [&](size_t i) { return (rs[i].k == K::Header ? kHeadRowH : kSetRowH) * s; };
    for (size_t i = 0; i < rs.size(); i++) {
        ys.push_back(total);
        total += rh(i);
    }
    const int sel = sel_ >= 0 && sel_ < static_cast<int>(rs.size()) && selectable(rs[sel_]) ? sel_ : -1;
    if (sel >= 0) {
        const float above = sel > 0 && rs[sel - 1].k == K::Header ? rh(sel - 1) : 0;
        kit_.scrollTo(list_, ys[sel], rh(sel), above, total, view, dt);
    } else {
        kit_.scrollTo(list_, -1, 0, 0, total, view, dt);
    }
    const float scroll = list_.scroll;
    kit_.beginList(g, c, list_, sel >= 0 ? top + ys[sel] - scroll : 0, sel >= 0 ? rh(sel) : 0, dt);
    const Font labelF = font(kUi, 27 * s, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 0, 300 * s);
    const Font valueF = font(kUi, 24 * s);
    for (size_t i = 0; i < rs.size(); i++) {
        const Row& r = rs[i];
        const float y = top + ys[i] - scroll, h2 = rh(i), cy = y + h2 / 2;
        if (y > bottom || y + h2 < top) continue;
        if (r.k == K::Header) {
            kit_.section(g, c, upper(r.label), y + h2 - 25 * s);
            continue;
        }
        const bool hl = kit_.onLight(list_, sel >= 0, y, h2), chosen = static_cast<int>(i) == sel;
        const D2D1_COLOR_F fg = hl ? ink() : white(), dim = hl ? ink(0.7f) : muted();
        // The row's symbol at the left.
        Icon icon = Icon::Settings;
        D2D1_COLOR_F iconC = hl ? ink() : rgba(kAqua);
        switch (r.k) {
        case K::Host: icon = Icon::Play; break;
        case K::RoomCreate: icon = Icon::Play, iconC = hl ? ink() : rgba(kPink); break;  // S1.11
        case K::RoomJoin: icon = Icon::Plus, iconC = hl ? ink() : rgba(kPink); break;
        case K::RoomCode: icon = Icon::Pin, iconC = hl ? ink() : rgba(kPink); break;
        case K::Friend: {
            const View::FriendRow* f = friendOf(r.data);
            const int st = f ? f->status : 0;
            icon = Icon::Player;
            iconC = hl ? ink() : st == 2 ? rgba(kPink) : st == 1 ? green() : st ? amber() : muted();
            break;
        }
        case K::FriendAccept: icon = Icon::Check, iconC = hl ? ink() : green(); break;
        case K::FriendDecline:
        case K::EconDeclineInvite:
        case K::MissionDeclineInvite:
        case K::PresenceDeclineInvite: icon = Icon::Undo, iconC = hl ? ink() : muted(); break;
        case K::ReleaseNotes: icon = Icon::History; break;
        case K::Join: icon = Icon::Plus; break;
        case K::Last: icon = Icon::History; break;
        case K::Fly: icon = Icon::Place; break;
        case K::Leave: icon = Icon::Undo, iconC = hl ? ink() : toneColor(Tone::Error); break;
        case K::Address: icon = Icon::World; break;
        case K::LanHost: icon = Icon::Player, iconC = hl ? ink() : green(); break;
        case K::Invite:
        case K::MyCode: icon = Icon::Pin, iconC = hl ? ink() : rgba(kPink); break;
        case K::Reply: icon = Icon::Plus; break;
        case K::Path:
        case K::NetLan:
        case K::NetUpnp:
        case K::NetIpv6: icon = Icon::World; break;
        case K::Status: icon = Icon::System, iconC = hl ? ink() : stateColor(); break;
        case K::Partner: icon = Icon::Player; break;
        case K::Vitals:
            icon = Icon::Player;
            iconC = hl ? ink() : (view_->state == 2 && view_->peerVitalsValid) ? vitalHealthColor(view_->peerVitals) : muted();
            break;
        case K::Ping: icon = Icon::Clock; break;
        case K::Loss: icon = Icon::Conflict; break;
        case K::Rate: icon = Icon::Hud; break;
        case K::Crypto: icon = Icon::Check, iconC = hl ? ink() : view_->encrypted ? green() : muted(); break;
        case K::Code: icon = Icon::Pin, iconC = hl ? ink() : rgba(kPink); break;
        case K::Events: icon = Icon::History; break;
        case K::Probe: icon = Icon::Star; break;
        case K::Roles: icon = Icon::Profile; break;
        case K::Body:
            icon = Icon::Player;
            iconC = hl ? ink() : view_->bodyPhase >= 3 ? amber() : view_->bodyTransformed ? rgba(kAqua) : green();
            break;
        case K::RestoreBody: icon = Icon::Undo, iconC = hl ? ink() : amber(); break;
        case K::HandsUp:
            icon = Icon::Star;
            iconC = hl ? ink() : (view_->myHandsUp || view_->peerPose != Pose::Off) ? rgba(kAqua) : iconC;
            break;
        case K::DriverSwap:
            icon = Icon::Undo;
            iconC = hl ? ink() : view_->vehSwapPhase != SwapPhase::Idle ? amber() : rgba(kAqua);
            break;
        case K::Swap: icon = Icon::Undo, iconC = hl ? ink() : view_->swapPeerAsked ? amber() : iconC; break;
        case K::Name: icon = Icon::Profile; break;
        case K::Port: icon = Icon::System; break;
        case K::Panel: icon = Icon::Hud; break;
        case K::Tags:
        case K::HudPartner:
        case K::HudEdgeArrows:
        case K::SkyCamFx:
        case K::SkyCamSound:
        case K::Transitions:
        case K::SkyCamPostFxTrace:
        case K::SkyCamPostFxApply:
        case K::LookEnabled:
        case K::SpeechEnabled: icon = Icon::Hud; break;
        case K::PreviewSkyCam:
        case K::PreviewTransition:
        case K::SpeechTestLine:
        case K::StoryActivateSave: icon = Icon::Star; break;
        case K::DiagLookSpeech:
            icon = Icon::Player;
            if (!hl) {
                iconC = (!view_->lookEnabled && !view_->speechEnabled) ? muted()
                        : view_->lookStats.lookingAtYou || view_->speechStats.played > 0 ? green()
                                                                                         : rgba(kAqua);
            }
            break;
        case K::DiagPresentation:
            icon = Icon::Hud;
            if (!hl) {
                iconC = (!view_->presCfg.skycamFx && !view_->presCfg.transitions) ? muted()
                        : view_->presOverlay.anyActive()                          ? amber()
                                                                                  : rgba(kAqua);
            }
            break;
        case K::ChatOpen:
        case K::CommsChat: icon = Icon::Profile; break;
        case K::PlacePing:
        case K::CommsPings:
        case K::CommsPingSound:
        case K::CommsBlip:
        case K::CommsColour:
        case K::CommsWaypoint:
        case K::DiagComms:
        case K::CombatAim:
        case K::CombatArmIk:
        case K::CombatThrows:
        case K::FriendlyFire:
        case K::DownedEnabled:
        case K::ReloadSync:
        case K::NoWheelSlowmo:
        case K::DiagGunplay:
        case K::DiagMeet:
        case K::DiagCombat:
        case K::DiagDowned: icon = Icon::World; break;
        case K::Resume: icon = Icon::History; break;
        case K::PreflightSaveNotice:
        case K::PreflightQuickSave:
        case K::PreflightBackup: icon = Icon::History; break;
        case K::PreflightSwitchStatus:
            icon = view_->preflight.canProceed ? Icon::Check : Icon::Conflict;
            if (!hl) {
                iconC = view_->preflight.switchState == SwitchUnlockState::Unlocked ? green()
                        : view_->preflight.canProceed                               ? amber()
                                                                                    : toneColor(Tone::Error);
            }
            break;
        case K::PreflightWarnSetting:
        case K::PreflightExpUnlock:
        case K::PreflightExpRamSwitch: icon = Icon::Settings; break;
        case K::PreflightConfirm:
            icon = Icon::Play;
            if (!hl) iconC = view_->preflight.canProceed ? green() : muted();
            break;
        case K::PreflightCancel:
            icon = Icon::Undo;
            if (!hl) iconC = muted();
            break;
        case K::Pace: icon = Icon::Hud; break;
        case K::Upload: icon = Icon::Hud; break;
        case K::DiagSync:
            icon = view_->sync.level == SyncLevel::Ok ? Icon::Check : Icon::Conflict;
            iconC = hl ? ink() : view_->state == 2 ? syncColor(view_->sync.level) : muted();
            break;
        case K::DiagPuppet: icon = Icon::Player; break;
        case K::DiagCheck: icon = Icon::Clock; break;
        case K::DiagStates: icon = Icon::Hud; break;
        case K::DiagEvents: icon = Icon::History; break;
        case K::DiagPerf:
            icon = Icon::Clock;
            if (!hl && view_->diagHaveSec)
                iconC = view_->diagSec.tickAvgUs < 1000 ? green() : view_->diagSec.tickAvgUs < 2000 ? amber() : toneColor(Tone::Error);
            break;
        case K::DiagAppearance:
            icon = Icon::Profile;
            if (!hl) {
                iconC = !view_->appearEnabled            ? muted()
                        : view_->appearMismatch          ? amber()
                        : view_->appearApplied > 0 && view_->appearLastOk ? green()
                                                        : rgba(kAqua);
            }
            break;
        case K::DiagEntities:
            icon = Icon::World;
            if (!hl) {
                iconC = !view_->entEnabled              ? muted()
                        : view_->entStats.spawnFailures ? amber()
                        : view_->entStats.visible > 0   ? green()
                                                       : rgba(kAqua);
            }
            break;
        case K::DiagTraffic:
            icon = Icon::World;
            if (!hl) {
                iconC = (!view_->popEnabled || view_->popMaxAmbient == 0) ? muted()
                        : view_->popStats.congested                     ? amber()
                        : view_->popStats.mode == PopulationMode::NearShared ? green()
                                                                            : rgba(kAqua);
            }
            break;
        case K::DiagWanted:
            icon = Icon::Star;
            if (!hl) {
                iconC = view_->wantedStats.effectiveMode == WantedMode::Off ? muted()
                        : view_->wantedStats.coupled                        ? amber()
                        : view_->wantedStats.localStars > 0                 ? rgba(kAqua)
                                                                           : green();
            }
            break;
        case K::DiagWorldProps:
            icon = Icon::World;
            if (!hl) {
                iconC = (!view_->worldDoorsEnabled && !view_->worldPickupsEnabled && !view_->worldObjectsEnabled) ? muted()
                        : (view_->worldPropStats.activeDoors > 0 || view_->worldPropStats.pickupGrantsSent > 0 ||
                           view_->worldPropStats.pickupGrantsRecv > 0)
                            ? green()
                            : rgba(kAqua);
            }
            break;
        case K::DiagExplosions:
            icon = Icon::World;
            if (!hl) {
                iconC = !view_->explEnabled ? muted()
                        : (view_->explStats.explosionsSent > 0 || view_->explStats.explosionsRecv > 0 ||
                           view_->explStats.activeLocalFires > 0 || view_->explStats.activeRemoteFires > 0)
                            ? amber()
                            : rgba(kAqua);
            }
            break;
        case K::DiagWorldState:
            icon = Icon::World;
            if (!hl) {
                iconC = !view_->worldStateEnabled            ? muted()
                        : view_->worldStateStats.storyMismatch ? amber()
                        : (view_->worldStateStats.activeIpls > 0 || view_->worldStateStats.activeSets > 0)
                            ? green()
                            : rgba(kAqua);
            }
            break;
        case K::DiagStreaming:
            icon = Icon::World;
            if (!hl) {
                iconC = !view_->streamEnabled                            ? muted()
                        : view_->streamStats.zone == StreamZone::Near    ? green()
                        : view_->streamStats.zone == StreamZone::Far     ? rgba(kAqua)
                                                                        : amber();
            }
            break;
        case K::DiagVehicles:
            icon = Icon::World;
            if (!hl) {
                iconC = view_->vehSwapPhase != SwapPhase::Idle ? amber()
                        : view_->vehSameVehicle                ? green()
                                                              : rgba(kAqua);
            }
            break;
        case K::DiagVehDetail:
            icon = Icon::World;
            if (!hl) {
                iconC = !view_->vehDamage                         ? muted()
                        : view_->vehDetailStats.explosionsSynced  ? amber()
                                                                 : green();
            }
            break;
        case K::DiagVehOwner:
            icon = Icon::World;
            if (!hl) {
                iconC = (!view_->vehPersonalEnabled && !view_->vehCarjackSync) ? muted()
                        : view_->vehLocalPersonalId != 0                      ? green()
                                                                             : rgba(kAqua);
            }
            break;
        case K::DiagRobbery:
            icon = Icon::Star;
            if (!hl) {
                iconC = !view_->robEnabled                                ? muted()
                        : view_->robStats.phase == RobberyPhase::LootReady ? green()
                        : view_->robStats.phase != RobberyPhase::Idle      ? amber()
                                                                          : rgba(kAqua);
            }
            break;
        case K::RobberyClaimLoot:
        case K::RobEnabled:
        case K::RobHostages:
        case K::RobSplitMode:
        case K::RobHideoutEscape: icon = Icon::Star; break;
        case K::DiagEconomy:
            icon = Icon::Star;
            if (!hl) {
                iconC = !view_->econEnabled                                ? muted()
                        : view_->econPendingInvite.active                  ? amber()
                        : view_->econCashSdk                               ? green()
                                                                          : rgba(kAqua);
            }
            break;
        case K::EconEnabled:
        case K::EconGuestProfile:
        case K::EconCashTransfers:
        case K::EconProperties:
        case K::EconPropertyAccess:
        case K::EconInventory:
        case K::EconSendCash:
        case K::EconRegisterProp:
        case K::EconInviteProp:
        case K::EconAcceptInvite:
        case K::EconSaveGarage:
        case K::EconUseSnack:
        case K::EconGiveMedkit: icon = Icon::Star; break;
        case K::DiagShops:
            icon = Icon::Star;
            if (!hl) {
                iconC = (!view_->shopShops && !view_->shopWeaponMods && !view_->shopWorkshops) ? muted()
                        : (view_->shopStats.sleepPeerAsked || view_->shopStats.peerInWorkshop) ? amber()
                        : view_->shopCashSdk                                                  ? green()
                                                                                             : rgba(kAqua);
            }
            break;
        case K::ShopShops:
        case K::ShopWeaponMods:
        case K::ShopWorkshops:
        case K::ShopSafehouses:
        case K::ShopRealCash:
        case K::ShopBuySnack:
        case K::ShopBuyAmmo:
        case K::ShopBuyArmour:
        case K::ShopRepairVeh:
        case K::ShopWashVeh:
        case K::ShopToggleSleep:
        case K::ShopGarageCycle:
        case K::ShopGarageSave:
        case K::ShopGarageSummon: icon = Icon::Star; break;
        case K::DiagMission:
            icon = Icon::Star;
            if (!hl) {
                iconC = !view_->missionEnabled                                ? muted()
                        : view_->missionStats.phase == MissionPhase::Cutscene ? amber()
                        : view_->missionStats.phase != MissionPhase::Idle     ? green()
                                                                             : rgba(kAqua);
            }
            break;
        case K::MissionEnabled:
        case K::MissionSuppressGuest:
        case K::MissionInviteOnStart:
        case K::MissionCutsceneRelease:
        case K::MissionSaveSync:
        case K::MissionFarEntities:
        case K::StoryWheelGuard:
        case K::StorySwitchMode:
        case K::SaveCoopProgress:
        case K::DialogueEnabled:
        case K::DialogueSubtitles:
        case K::DialoguePhoneCalls:
        case K::DialogueSpeechReplay:
        case K::DialogueTestLine:
        case K::MissionFlyToHost:
        case K::MissionSendInvite:
        case K::MissionToggleTest: icon = Icon::Star; break;
        case K::DiagDialogue:
            icon = Icon::Star;
            if (!hl) {
                iconC = !view_->dlgEnabled                                 ? muted()
                        : view_->dlgStats.peerOnPhone || view_->dlgStats.subtitleActive ? green()
                                                                           : rgba(kAqua);
            }
            break;
        case K::DiagStoryCoop:
            icon = Icon::Star;
            if (!hl) {
                iconC = view_->storyCoopStats.spectating ||
                                view_->storyCoopStats.cutsceneMode != CutscenePlaybackMode::Idle
                            ? amber()
                        : view_->storyCoopStats.autosaveLocked || view_->storyCoopStats.objectiveCount > 0 ? green()
                                                                                                           : rgba(kAqua);
            }
            break;
        case K::DiagPresence:
            icon = Icon::World;
            if (!hl) {
                iconC = !view_->presenceCfg.interiorsEnabled && !view_->presenceCfg.sideActivitiesEnabled
                            ? muted()
                        : view_->presenceStats.sameInterior || view_->presenceStats.localActivity.active ||
                                  view_->presenceStats.peerActivity.active
                            ? green()
                            : rgba(kAqua);
            }
            break;
        case K::PresenceCycleAct:
        case K::PresenceToggleAct:
        case K::PresenceSendInvite:
        case K::PresenceAcceptInvite:
        case K::PresenceRefreshPortal: icon = Icon::Star; break;
        case K::StoryAutosaveLock:
        case K::StorySaveStaging:
        case K::StoryCompanionHints:
        case K::StoryCutsceneSync:
        case K::StoryCutsceneSkipMutual:
        case K::StoryMissionObjectives:
        case K::StorySoloAutoSpectate:
        case K::StoryStageSave:
        case K::StoryRestoreGuard:
        case K::StoryCutsceneSkip:
        case K::StoryCutsceneToggle:
        case K::StoryMarkObjective:
        case K::StoryTriggerCheckpoint:
        case K::StoryFlyToObjective:
        case K::StoryToggleSolo:
        case K::StoryToggleSpectate: icon = Icon::Star; break;
        case K::SavePersonalVeh:
        case K::SummonPersonalVeh:
        case K::PersonalVehAccess: icon = Icon::Star; break;
        case K::WantedMode:
        case K::WantedRadius:
        case K::WorldDoors:
        case K::WorldPickups:
        case K::WorldObjects:
        case K::StreamEnabled:
        case K::StreamFarBlip:
        case K::StreamHideDist:
        case K::PresenceInteriors:
        case K::PresencePortalRefresh:
        case K::PresenceSideActivities:
        case K::VehDamage:
        case K::VehRemoteDamage:
        case K::VehLightsHorn:
        case K::VehTypeProfiles: icon = Icon::World; break;
        case K::DiagNetLog: icon = Icon::Mods, iconC = hl ? ink() : view_->netLogOn ? green() : iconC; break;
        case K::DiagSave: icon = Icon::Star; break;
        case K::DiagSimLine: icon = Icon::World, iconC = hl ? ink() : view_->simLine > 0 ? amber() : iconC; break;
        case K::Compat: {
            const Check* ch = checkOf(r);
            const Check::Kind k = ch ? ch->kind : Check::Kind::Game;
            icon = k == Check::Kind::Game ? Icon::Hud : k == Check::Kind::Link ? Icon::World : k == Check::Kind::Hook ? Icon::System
                   : k == Check::Kind::Leads ? Icon::Player : Icon::Mods;
            iconC = hl ? ink() : fitColor(ch ? ch->fit : Fit::Unknown);
            break;
        }
        default: break;
        }
        kit_.icon(g, icon, x0 + 16 * s, cy, 26 * s, iconC);
        const float labelX = x0 + 59 * s;
        kit_.textMid(g, r.label, labelF, labelX, cy, fg);
        switch (r.k) {
        case K::Join: paintField(g, x1, cy, join_, tr(L"invite code or address", L"Einladungscode oder Adresse"), chosen, hl, t); break;
        case K::Reply: paintField(g, x1, cy, reply_, L"LR-…", chosen, hl, t); break;
        case K::RoomJoin: {  // S1.11: "482 913" while typing
            std::string shown = room_;
            if (shown.size() > 3) shown.insert(3, " ");
            paintField(g, x1, cy, shown, tr(L"6 digits", L"6 Ziffern"), chosen, hl, t);
            break;
        }
        case K::RoomCode:
            kit_.textMid(g, rowValue(r), heading(40, s), x1, cy, hl ? ink() : rgba(kPink), 2);
            break;
        case K::FriendsOn: kit_.toggle(g, x1, cy, view_->friendsOn ? 1.f : 0.f, hl); break;
        case K::FriendsOnline: kit_.toggle(g, x1, cy, view_->friendsOnline ? 1.f : 0.f, hl); break;
        case K::RoomCreate: kit_.chevron(g, x1 - 8 * s, cy, dim); break;
        case K::NetLan: kit_.toggle(g, x1, cy, view_->netLan ? 1.f : 0.f, hl); break;
        case K::NetUpnp: kit_.toggle(g, x1, cy, view_->netUpnp ? 1.f : 0.f, hl); break;
        case K::NetIpv6: kit_.toggle(g, x1, cy, view_->netIpv6 ? 1.f : 0.f, hl); break;
        case K::Name:
            paintField(g, x1, cy, name_, tr(L"empty: your lead's name", L"leer: Name deiner Figur"), chosen, hl, t);
            break;
        case K::Port: paintField(g, x1, cy, port_, L"27315", chosen, hl, t); break;
        case K::Panel: kit_.toggle(g, x1, cy, view_->panel ? 1.f : 0.f, hl); break;
        case K::Tags: kit_.toggle(g, x1, cy, view_->tags ? 1.f : 0.f, hl); break;
        case K::HudPartner: kit_.toggle(g, x1, cy, view_->hudPartner ? 1.f : 0.f, hl); break;
        case K::HudEdgeArrows: kit_.toggle(g, x1, cy, view_->hudEdgeArrows ? 1.f : 0.f, hl); break;
        case K::SkyCamFx: kit_.toggle(g, x1, cy, view_->presCfg.skycamFx ? 1.f : 0.f, hl); break;
        case K::SkyCamSound: kit_.toggle(g, x1, cy, view_->presCfg.skycamSound ? 1.f : 0.f, hl); break;
        case K::Transitions: kit_.toggle(g, x1, cy, view_->presCfg.transitions ? 1.f : 0.f, hl); break;
        case K::SkyCamPostFxTrace: kit_.toggle(g, x1, cy, view_->presTraceActive ? 1.f : 0.f, hl); break;
        case K::LookEnabled: kit_.toggle(g, x1, cy, view_->lookEnabled ? 1.f : 0.f, hl); break;
        case K::SpeechEnabled: kit_.toggle(g, x1, cy, view_->speechEnabled ? 1.f : 0.f, hl); break;
        case K::CommsBlip: kit_.toggle(g, x1, cy, view_->commsBlip ? 1.f : 0.f, hl); break;
        case K::CommsColour: kit_.toggle(g, x1, cy, view_->commsColour ? 1.f : 0.f, hl); break;
        case K::CommsChat: kit_.toggle(g, x1, cy, view_->commsChat ? 1.f : 0.f, hl); break;
        case K::CommsPings: kit_.toggle(g, x1, cy, view_->commsPings ? 1.f : 0.f, hl); break;
        case K::CommsPingSound: kit_.toggle(g, x1, cy, view_->commsPingSound ? 1.f : 0.f, hl); break;
        case K::Resume: kit_.toggle(g, x1, cy, view_->resume ? 1.f : 0.f, hl); break;
        case K::PreflightWarnSetting: kit_.toggle(g, x1, cy, view_->preflight.config.warnBeforeFirstConnect ? 1.f : 0.f, hl); break;
        case K::PreflightExpUnlock: kit_.toggle(g, x1, cy, view_->preflight.config.experimentalUnlock ? 1.f : 0.f, hl); break;
        case K::PreflightExpRamSwitch: kit_.toggle(g, x1, cy, view_->preflight.config.experimentalRamSwitch ? 1.f : 0.f, hl); break;
        case K::DiagNetLog: kit_.toggle(g, x1, cy, view_->netLogOn ? 1.f : 0.f, hl); break;
        case K::Host:
        case K::Fly:
        case K::RestoreBody:
        case K::ChatOpen:
        case K::Leave: kit_.chevron(g, x1 - 8 * s, cy, dim); break;
        case K::Code: {
            const std::wstring v = rowValue(r);
            kit_.textMid(g, v, heading(34, s), x1, cy, hl ? ink() : view_->code.empty() ? muted() : rgba(kAqua), 2);
            break;
        }
        case K::Ping: {
            const std::wstring v = rowValue(r);
            const float ping = view_->rttMs;
            const D2D1_COLOR_F col = ping <= 0 ? muted() : ping < 60 ? green() : ping < 150 ? amber() : toneColor(Tone::Error);
            if (view_->state == 2 && ping > 0) paintBar(g, x1, cy + 20 * s, 150 * s, 1 - std::min(ping, 300.f) / 300.f, col, hl);
            kit_.textMid(g, v, valueF, x1, cy - (view_->state == 2 && ping > 0 ? 6 * s : 0), hl ? ink() : white(), 2);
            break;
        }
        case K::Vitals: {
            const std::wstring v = rowValue(r);
            const bool have = view_->state == 2 && view_->peerVitalsValid;
            const D2D1_COLOR_F barCol = have ? vitalHealthColor(view_->peerVitals) : muted();
            if (have) paintBar(g, x1, cy + 20 * s, 150 * s, view_->peerVitals.healthRatio(), barCol, hl);
            const D2D1_COLOR_F txtCol = hl ? ink() : (have && view_->peerVitals.dead() ? toneColor(Tone::Error) : white());
            kit_.textMid(g, v, valueF, x1, cy - (have ? 6 * s : 0), txtCol, 2);
            break;
        }
        case K::Probe: {
            const std::wstring v = rowValue(r);
            if (view_->probing) paintBar(g, x1, cy + 20 * s, 150 * s, view_->probeDone, rgba(kPink), hl);
            const D2D1_COLOR_F col = view_->probeResult.empty() || view_->probing ? (hl ? ink() : white())
                                     : view_->probeOk                           ? (hl ? ink() : green())
                                                                               : toneColor(Tone::Error);
            kit_.textMid(g, v, valueF, x1, cy - (view_->probing ? 6 * s : 0), col, 2);
            if (v.empty()) kit_.chevron(g, x1 - 8 * s, cy, dim);
            break;
        }
        case K::Address: {
            const std::wstring v = rowValue(r);
            kit_.textMid(g, v, valueF, x1, cy, hl ? ink() : white(), 2);
            break;
        }
        default: {
            const std::wstring v = rowValue(r);
            if (!v.empty()) {
                D2D1_COLOR_F col = hl ? ink() : white();
                if (r.k == K::Status) col = hl ? ink() : stateColor();
                if (r.k == K::Compat) col = hl ? ink() : checkOf(r) && checkOf(r)->fit != Fit::Same ? fitColor(checkOf(r)->fit) : white();
                if (r.k == K::DiagSync && view_->state == 2) col = hl ? ink() : syncColor(view_->sync.level);
                if (r.k == K::DiagSimLine && view_->simLine > 0) col = hl ? ink() : amber();
                if (r.k == K::DiagPerf && view_->diagHaveSec && view_->diagSec.tickAvgUs >= 1000)
                    col = hl ? ink() : view_->diagSec.tickAvgUs < 2000 ? amber() : toneColor(Tone::Error);
                kit_.textMid(g, v, valueF, x1, cy, col, 2);
            }
            break;
        }
        }
        if (i + 1 < rs.size() && rs[i + 1].k != K::Header && !hl && !kit_.onLight(list_, sel >= 0, y + h2, h2))
            kit_.separator(g, x0, x1, y + h2);
    }
    kit_.endList(g, c, list_, total);

    // What the chosen row does.
    std::wstring title, meta, body, status = t - statusAt_ < 4 ? status_ : L"";
    Tone tone = statusTone_;
    if (sel >= 0) {
        const Row& r = rs[sel];
        title = upper(r.label);
        body = r.help;
        switch (r.k) {
        case K::Status:
            meta = stateText();
            body = view_->state == 3 ? refusalText() : wide(view_->why);
            if (view_->state == 3) tone = Tone::Error, status = status.empty() ? refusalText() : status;
            break;
        case K::Compat:
            if (const Check* ch = checkOf(r)) {
                meta = tr(L"you ", L"du ") + wide(ch->mine.empty() ? "?" : ch->mine) + tr(L"  ·  partner ", L"  ·  Partner ") +
                       wide(ch->theirs.empty() ? "?" : ch->theirs);
                if (ch->kind == Check::Kind::Mods && ch->fit == Fit::Same) meta = tr(L"both have ", L"beide haben ") + wide(ch->mine) + L" Mods";
                if (!ch->diff.empty()) {
                    body = tr(L"Yours / your partner's:", L"Deine / die deines Mitspielers:");
                    for (size_t i = 0; i < ch->diff.size() && i < 4; i++) {
                        std::string d = ch->diff[i];
                        if (de_)
                            for (size_t at; (at = d.find("missing")) != std::string::npos;) d.replace(at, 7, "fehlt");
                        body += L"\n" + wide(d);
                    }
                    if (ch->diff.size() > 4) body += L"\n… +" + std::to_wstring(ch->diff.size() - 4);
                }
                if (ch->kind == Check::Kind::Link && ch->fit != Fit::Same && !ch->theirs.empty() && ch->theirs != "?") {
                    const std::wstring pkg = L"LuzLink-v" + wide(ch->theirs) + L"-win64.zip";
                    if (!body.empty()) body += L"\n";
                    body += tr(L"Required partner package (S12.8): ", L"Benötigtes Mitspieler-Paket (S12.8): ") + pkg +
                            tr(L"\nRun Update-LuzLink.cmd from the package to match versions.",
                               L"\nIm Paket Update-LuzLink.cmd starten, um beide Versionen anzugleichen.");
                }
                if (ch->fit == Fit::Block) status = refusalText().empty() ? tr(L"Does not fit: refused", L"Passt nicht: abgewiesen") : refusalText(), tone = Tone::Error;
                else if (ch->fit == Fit::Warn && status.empty()) {
                    status = ch->kind == Check::Kind::Leads ? tr(L"One of you switches lead", L"Einer von euch wechselt die Figur")
                             : ch->kind == Check::Kind::Mods ? tr(L"Different mods: the worlds may differ", L"Andere Mods: Die Welten können sich unterscheiden")
                             : ch->kind == Check::Kind::Story ? tr(L"Story progress differs: offer a protected story copy in Session (S8.1)", L"Story-Stand abweichend: geschützte Story-Kopie unter Sitzung anbieten (S8.1)")
                             : ch->kind == Check::Kind::Readiness ? tr(L"Jason/Lucia story switch not naturally unlocked on both sides (experimental mode)", L"Jason/Lucia-Wechsel noch nicht beidseitig im Storymodus frei (Experimentell)")
                                                              : tr(L"Different versions: update both if something acts up", L"Andere Versionen: Zickt etwas, beide aktualisieren");
                    tone = Tone::Warning;
                }
            }
            break;
        case K::Partner:
            if (view_->state == 2) {
                meta = wide(view_->peerAddr);
                if (view_->peerPose != Pose::Off)
                    meta += tr(L"  ·  Pose: ", L"  ·  Pose: ") + wide(poseName(view_->peerPose, de_));
            }
            break;
        case K::HandsUp:
            if (view_->myPose != Pose::Off || view_->peerPose != Pose::Off) {
                meta = tr(L"You: ", L"Du: ") + wide(poseName(view_->myPose, de_)) + tr(L"  ·  Partner: ", L"  ·  Partner: ") +
                       wide(poseName(view_->peerPose, de_));
            }
            break;
        case K::Vitals:
            if (view_->state == 2 && view_->peerVitalsValid) {
                meta = fmtVitalsDetail(view_->peerVitals, view_->peerVitalsDetailed, de_);
                if (view_->myVitalsValid) {
                    body = tr(L"You: ", L"Du: ") + fmtVitalsDetail(view_->myVitals, true, de_) + L"\n" + r.help;
                }
                if (view_->peerVitals.dead() && status.empty()) {
                    status = tr(L"Partner is down", L"Mitspieler ist am Boden");
                    tone = Tone::Error;
                }
            }
            break;
        case K::Ping:
            meta = tr(L"Round trip, smoothed (RFC 6298)", L"Rundlauf, geglättet (RFC 6298)");
            break;
        case K::Loss:
            meta = std::to_wstring(view_->packetsIn) + tr(L" packets in, ", L" Pakete ein, ") +
                   std::to_wstring(view_->packetsOut) + tr(L" out", L" aus");
            break;
        case K::Crypto:
            meta = std::to_wstring(view_->rejected) + tr(L" packets dropped", L" Pakete verworfen");
            break;
        case K::Code:
            meta = view_->verified ? tr(L"The invite code already checked the host's key", L"Der Einladungscode hat den Schlüssel schon geprüft")
                                  : tr(L"Compare with your partner", L"Mit dem Mitspieler vergleichen");
            break;
        case K::Events:
            meta = std::to_wstring(view_->inFlight) + tr(L" in flight, ", L" unterwegs, ") +
                   std::to_wstring(view_->queued) + tr(L" waiting", L" wartend");
            break;
        case K::Probe:
            if (!view_->probeResult.empty() && !view_->probing) {
                meta = wide(view_->probeResult);
                if (status.empty()) {
                    status = view_->probeOk ? tr(L"Everything arrived", L"Alles ist angekommen")
                                           : tr(L"Not everything arrived", L"Nicht alles kam an");
                    tone = view_->probeOk ? Tone::Success : Tone::Error;
                }
            }
            break;
        case K::Address:
        case K::LanHost: meta = wide(r.data); break;
        case K::Friend:  // S1.11
            meta = forgetArmed_ == r.data && t - forgetAt_ < 3 ? tr(L"Del again removes", L"Nochmal Entf entfernt")
                                                               : tr(L"Enter plays  ·  Del removes", L"Enter spielt  ·  Entf entfernt");
            break;
        case K::RoomCode:
        case K::RoomJoin:
        case K::RoomCreate:
            meta = tr(L"Found over the public BitTorrent DHT and your own network", L"Gefunden über das öffentliche BitTorrent-DHT und dein eigenes Netz");
            break;
        case K::FriendsOn:
        case K::FriendsOnline: meta = L"settings\\LuzLink.ini  ·  [friends]"; break;
        case K::Invite:
            meta = view_->meet.code.empty() ? tr(L"STUN and the router are being asked", L"STUN und Router werden gefragt")
                                           : tr(L"Enter copies the whole code", L"Enter kopiert den ganzen Code");
            if (!view_->meet.code.empty()) body = wide(view_->meet.code) + L"\n" + r.help;
            if (status.empty() && view_->meet.punching) status = tr(L"Opening the way to the guest …", L"Weg zum Gast wird geöffnet …"), tone = Tone::Info;
            break;
        case K::MyCode:
            meta = tr(L"Enter copies the whole code", L"Enter kopiert den ganzen Code");
            body = wide(view_->meet.returnCode) + L"\n" + r.help;
            break;
        case K::Path: {
            meta = view_->meet.publicAddr.empty() ? tr(L"Public address unknown", L"Öffentliche Adresse unbekannt")
                                                 : tr(L"Seen from outside as ", L"Von außen sichtbar als ") + wide(view_->meet.publicAddr);
            if (!view_->meet.router.empty()) body = L"Router: " + wide(view_->meet.router) + L"\n" + r.help;
            if (view_->meet.relay)
                status = view_->meet.relaySeen ? tr(L"Relay answers", L"Relay antwortet") : tr(L"Relay silent", L"Relay antwortet nicht"),
                tone = view_->meet.relaySeen ? Tone::Success : Tone::Warning;
            break;
        }
        case K::NetLan:
        case K::NetUpnp:
        case K::NetIpv6:
        case K::Name:
        case K::Port:
        case K::Panel:
        case K::Tags:
        case K::Resume:
        case K::Upload: meta = L"settings\\LuzLink.ini  ·  [net]"; break;
        case K::PreflightWarnSetting:
        case K::PreflightExpUnlock:
        case K::PreflightExpRamSwitch: meta = L"settings\\LuzLink.ini  ·  [session]"; break;
        case K::PreflightSwitchStatus:
            meta = wide(switchUnlockStateName(view_->preflight.switchState, de_));
            if (!view_->preflight.canProceed && status.empty()) {
                status = tr(L"Story switch locked — unlock in story or activate Experimental unlock",
                            L"Story-Wechsel gesperrt — im Storymodus freischalten oder Experimentellen Unlock nutzen");
                tone = Tone::Warning;
            }
            break;
        case K::PreflightSaveNotice:
            meta = view_->preflight.backupDoneThisSession
                       ? tr(L"Latest LuzHook backup: ", L"Letztes LuzHook-Backup: ") + wide(view_->preflight.lastBackupStamp)
                       : tr(L"No backup created yet in this session", L"In dieser Session noch kein Backup angelegt");
            break;
        case K::HudPartner:
        case K::HudEdgeArrows:
        case K::SkyCamFx:
        case K::SkyCamSound:
        case K::Transitions:
        case K::SkyCamPostFxTrace:
        case K::SkyCamPostFxApply: meta = L"settings\\LuzLink.ini  ·  [hud]"; break;
        case K::LookEnabled:
        case K::SpeechEnabled: meta = L"settings\\LuzLink.ini  ·  [ghost]"; break;
        case K::DiagLookSpeech: {
            const auto& ls = view_->lookStats;
            const auto& ss = view_->speechStats;
            meta = (view_->lookEnabled ? tr(L"Look on", L"Blick an") : tr(L"Look off", L"Blick aus")) + L"  ·  " +
                   (view_->speechEnabled ? tr(L"Speech on", L"Stimme an") : tr(L"Speech off", L"Stimme aus"));
            body = tr(L"Look (S2.5): updates ", L"Blick (S2.5): Updates ") + std::to_wstring(ls.updates) +
                   tr(L" · eye contact ", L" · Blickkontakt ") + std::to_wstring(ls.eyeContacts) +
                   tr(L" · aim yield ", L" · Ziel-Vorrang ") + std::to_wstring(ls.yieldedToAim) + L"\n" +
                   tr(L"Speech (S2.8): tx/rx ", L"Stimme (S2.8): S/E ") + std::to_wstring(ss.sent) + L"/" +
                   std::to_wstring(ss.recv) + tr(L" · played/silent ", L" · abgespielt/stumm ") +
                   std::to_wstring(ss.played) + L"/" + std::to_wstring(ss.silent) +
                   tr(L" · dup/rng ", L" · Dup/Dist ") + std::to_wstring(ss.dupesBlocked) + L"/" +
                   std::to_wstring(ss.rangeFiltered) + L"\n" +
                   tr(L"Switch guard (S8.5): solo blocked ", L"Switch-Schutz (S8.5): Solo geblockt ") +
                   std::to_wstring(view_->switchSoloBlocked) + L" · " +
                   wide(storySwitchModeName(view_->storySwitchMode, de_)) + L"\n" + r.help;
            break;
        }
        case K::DiagPresentation: {
            const auto& pt = view_->presStats;
            const auto& cfg = view_->presCfg;
            wchar_t hline[160]{};
            std::swprintf(hline, 160,
                          de_ ? L"PostFX-Hash: 0x%08X (L=%d) · Tracer: %ls (Calls=%u, Switch=0x%08X, Last=0x%08X)\n"
                              : L"PostFX hash: 0x%08X (L=%d) · Tracer: %ls (calls=%u, switch=0x%08X, last=0x%08X)\n",
                          cfg.skycamPostFxHash, cfg.skycamPostFxLayer,
                          view_->presTraceActive ? tr(L"on", L"an").c_str() : tr(L"off", L"aus").c_str(),
                          view_->presTraceCalls, view_->presTraceSwitchHash, view_->presTraceLastHash);
            meta = wide(skyPhaseName(view_->presOverlay.skyPhase, de_)) + L"  ·  " +
                   (cfg.skycamPostFxHash != 0 ? tr(L"FX2 PostFX active", L"FX2 PostFX aktiv")
                                              : tr(L"D2D1 switch filter", L"D2D1-Wechselfilter"));
            body = std::wstring(hline) +
                   tr(L"SkyCam (S11.2): flights ", L"SkyCam (S11.2): Flüge ") + std::to_wstring(pt.skyFlights) +
                   tr(L" · hop cues ", L" · Hop-Cues ") + std::to_wstring(pt.skyHopCues) +
                   tr(L" · whoosh wavs ", L" · Whoosh-Töne ") + std::to_wstring(pt.skySoundsPlayed) +
                   tr(L" · PostFX ", L" · PostFX ") + std::to_wstring(pt.postFxStarted) + L"/" +
                   std::to_wstring(pt.postFxStopped) + L"\n" +
                   tr(L"Puppet alpha (S11.3): in/out ", L"Puppen-Alpha (S11.3): ein/aus ") +
                   std::to_wstring(pt.puppetFadeIns) + L"/" + std::to_wstring(pt.puppetFadeOuts) +
                   tr(L" · current α ", L" · aktuell α ") + std::to_wstring(pt.activePuppetAlpha) + L"\n" +
                   tr(L"Screen fades: rev ", L"Bildschirm-Blenden: Rev ") + std::to_wstring(pt.reviveFades) +
                   tr(L" · cp ", L" · CP ") + std::to_wstring(pt.checkpointFades) +
                   tr(L" · disc ", L" · Trenn ") + std::to_wstring(pt.disconnectFades) +
                   tr(L" · body ", L" · Figur ") + std::to_wstring(pt.bodyRestoreFades) + L"\n" + r.help;
            break;
        }
        case K::CommsBlip:
        case K::CommsColour:
        case K::CommsWaypoint:
        case K::CommsChat:
        case K::CommsPings:
        case K::CommsPingSound: meta = L"settings\\LuzLink.ini  ·  [comms]"; break;
        case K::CombatAim:
        case K::CombatArmIk:
        case K::CombatThrows:
        case K::FriendlyFire:
        case K::DownedEnabled:
        case K::ReloadSync:
        case K::NoWheelSlowmo: meta = L"settings\\LuzLink.ini  ·  [combat]"; break;
        case K::DiagGunplay: {
            const auto& gs = view_->gunStats;
            meta = tr(L"Partner aim: ", L"Partner zielt: ") + wide(aimModeName(view_->gunMode)) +
                   tr(L"  ·  raised ", L"  ·  gehoben ") + std::to_wstring(gs.aimStarts) + L"×";
            body = tr(L"Shots: ", L"Schüsse: ") + std::to_wstring(gs.shotsReplayed) + tr(L" · bullets ", L" · Kugeln ") +
                   std::to_wstring(gs.bulletsFired) + tr(L" · silenced ", L" · gedämpft ") +
                   std::to_wstring(gs.silentShots) + L"\n" + tr(L"Projectiles: sent ", L"Geschosse: gesendet ") +
                   std::to_wstring(gs.throwsSent) + tr(L" · shown ", L" · gezeigt ") + std::to_wstring(gs.throwsSeen) +
                   tr(L" · blasts ", L" · Explosionen ") + std::to_wstring(gs.blastsSent) +
                   tr(L" · in flight ", L" · unterwegs ") + std::to_wstring(view_->gunTracked) + L"/" +
                   std::to_wstring(view_->gunRemote) + L"\n" + r.help;
            break;
        }
        case K::DiagCombat: {
            const auto& cs = view_->combatStats;
            meta = tr(L"Friendly fire: ", L"Friendly Fire: ") +
                   (view_->combatEffectiveFF ? tr(L"ON", L"AN") : tr(L"OFF", L"AUS")) +
                   tr(L"  ·  damage ", L"  ·  Schaden ") +
                   (view_->combatDamageEnabled ? tr(L"on", L"an") : tr(L"off", L"aus")) +
                   tr(L"  ·  melee ", L"  ·  Nahkampf ") +
                   (view_->combatMeleeSync ? tr(L"on", L"an") : tr(L"off", L"aus"));
            body = tr(L"Hits tx/rx: ", L"Treffer S/E: ") + std::to_wstring(cs.hitsSent) + L"/" +
                   std::to_wstring(cs.hitsRecv) + tr(L" · agg ", L" · gebündelt ") +
                   std::to_wstring(cs.hitsAggregated) + tr(L" · FF blocked ", L" · FF blockiert ") +
                   std::to_wstring(cs.friendlyFireBlocked) + L"\n" +
                   tr(L"NPC hits ", L"NPC-Treffer ") + std::to_wstring(cs.npcHitsApplied) +
                   tr(L" · partner ", L" · Partner ") + std::to_wstring(cs.partnerHitsApplied) +
                   tr(L" · kills S5.7 ", L" · Tode S5.7 ") + std::to_wstring(cs.killsSent) + L"/" +
                   std::to_wstring(cs.killsRecv) + L"\n" +
                   tr(L"Melee tx/rx: ", L"Nahkampf S/E: ") + std::to_wstring(cs.meleeSent) + L"/" +
                   std::to_wstring(cs.meleeRecv) + tr(L" · takedowns ", L" · Takedowns ") +
                   std::to_wstring(cs.takedownsSent) + L"/" + std::to_wstring(cs.takedownsRecv) + L"\n" + r.help;
            break;
        }
        case K::DiagDowned: {
            const auto& ds = view_->downedStats;
            meta = tr(L"Local: ", L"Lokal: ") + wide(downedPhaseName(view_->downedLocalPhase, de_)) +
                   tr(L"  ·  Partner: ", L"  ·  Partner: ") + wide(downedPhaseName(view_->downedPeerPhase, de_));
            body = tr(L"Downs local/peer: ", L"Niederschläge L/P: ") + std::to_wstring(ds.localDowns) + L"/" +
                   std::to_wstring(ds.peerDowns) + tr(L" · revives ", L" · Belebt ") +
                   std::to_wstring(ds.revivesGiven) + L"/" + std::to_wstring(ds.revivesReceived) +
                   tr(L" (cancelled ", L" (abbr. ") + std::to_wstring(ds.revivesCancelled) + L")\n" +
                   tr(L"Co-op respawns: ", L"Koop-Respawns: ") + std::to_wstring(ds.coopRespawns) +
                   tr(L" (both down ", L" (beide ") + std::to_wstring(ds.bothDownRespawns) +
                   tr(L" · bleed ", L" · verblutet ") + std::to_wstring(ds.bleedouts) +
                   tr(L" · give up ", L" · aufgegeben ") + std::to_wstring(ds.giveUps) + L")\n" +
                   tr(L"S5.10 puppet reloads: ", L"S5.10 Puppen-Nachladen: ") + std::to_wstring(ds.reloadsReplayed) +
                   L"\n" + r.help;
            break;
        }
        case K::DiagMeet:
            meta = view_->meet.router.empty() ? tr(L"Router not asked", L"Router nicht gefragt") : L"Router: " + wide(view_->meet.router);
            if (view_->meet.room) {  // S1.11
                const RoomFinder::Info& ri = view_->meet.roomInfo;
                status = (view_->meet.roomHost ? tr(L"Room (host): ", L"Raum (Host): ") : tr(L"Room (guest): ", L"Raum (Gast): ")) +
                         L"DHT " + std::to_wstring(ri.nodes) + tr(L" nodes, ", L" Knoten, ") + std::to_wstring(ri.lookups) +
                         tr(L" lookups, ", L" Suchen, ") + std::to_wstring(ri.peersSeen) + tr(L" peers  ·  probes ", L" Peers  ·  Proben ") +
                         std::to_wstring(ri.probesSent) + L"/" + std::to_wstring(ri.probesIn) + tr(L"  ·  answers ", L"  ·  Antworten ") +
                         std::to_wstring(ri.answersSent) + L"/" + std::to_wstring(ri.answersIn) + L"  ·  knock " +
                         std::to_wstring(ri.knocksSent) + L"/" + std::to_wstring(ri.knocksIn);
                tone = view_->meet.roomFound || ri.answersIn || ri.answersSent ? Tone::Success
                       : view_->meet.dhtReady                                  ? Tone::Info
                                                                               : Tone::Warning;
            }
            break;
        case K::DiagComms: {
            const auto& cs = view_->commsStats;
            const std::wstring blip = view_->commsBlipMode == 1   ? tr(L"on the figure", L"an der Figur")
                                      : view_->commsBlipMode == 2 ? tr(L"at the position", L"an der Position")
                                                                 : tr(L"none", L"keiner");
            meta = tr(L"Blip: ", L"Blip: ") + blip +
                   (view_->commsEntityFailed ? tr(L" (figure blip failed)", L" (Figuren-Blip ging nicht)") : L"") +
                   tr(L"  ·  pings ", L"  ·  Pings ") + std::to_wstring(cs.pingSent) + L"/" +
                   std::to_wstring(cs.pingRecv) + tr(L"  ·  dropped ", L"  ·  verworfen ") +
                   std::to_wstring(cs.chatLimitedOut + cs.chatLimitedIn + cs.pingLimitedOut + cs.pingLimitedIn +
                                   cs.stale + cs.bad);
            break;
        }
        case K::WantedMode:
        case K::WantedRadius:
        case K::WorldDoors:
        case K::WorldPickups:
        case K::WorldObjects:
        case K::StreamEnabled:
        case K::StreamFarBlip:
        case K::StreamHideDist:
        case K::PresenceInteriors:
        case K::PresencePortalRefresh:
        case K::PresenceSideActivities: meta = L"settings\\LuzLink.ini  ·  [world]"; break;
        case K::DiagPresence: {
            const auto& pr = view_->presenceStats;
            meta = (pr.sameInterior ? tr(L"Same interior", L"Gleicher Innenraum")
                                    : (pr.localInterior.inside || pr.peerInterior.inside
                                           ? tr(L"Independent interiors", L"Getrennte Innenräume")
                                           : tr(L"Exterior", L"Außenwelt"))) +
                   (view_->presencePinnedInterior != 0
                        ? (view_->presencePinnedReady ? tr(L"  ·  pinned ready", L"  ·  Pin bereit")
                                                      : tr(L"  ·  pinning…", L"  ·  lädt…"))
                        : L"");
            body = tr(L"Interiors (S9.2): local ", L"Innenräume (S9.2): lokal ") +
                   std::to_wstring(pr.localInterior.interiorId) + tr(L" · peer ", L" · Partner ") +
                   std::to_wstring(pr.peerInterior.interiorId) + tr(L" · enters S/R ", L" · Eintritte S/E ") +
                   std::to_wstring(pr.interiorEntersSent) + L"/" + std::to_wstring(pr.interiorEntersRecv) +
                   tr(L" · rooms ", L" · Räume ") + std::to_wstring(pr.roomChangesSent) + L"/" +
                   std::to_wstring(pr.roomChangesRecv) + L"\n" +
                   tr(L"Portal refreshes: ", L"Portal-Refreshes: ") +
                   std::to_wstring(pr.portalRefreshesTriggered) + tr(L" · pins in/out ", L" · Pins ein/aus ") +
                   std::to_wstring(pr.interiorsPinned) + L"/" + std::to_wstring(pr.interiorsUnpinned) + L"\n" +
                   tr(L"Side activities (S9.3): local ", L"Nebenaktivitäten (S9.3): lokal ") +
                   wide(sideActivityName(pr.localActivity.kind, de_)) + tr(L" · peer ", L" · Partner ") +
                   wide(sideActivityName(pr.peerActivity.kind, de_)) +
                   (pr.parallelActivitiesActive ? tr(L" (parallel)", L" (parallel)") : L"") + L"\n" +
                   tr(L"Invites S/R (acc): ", L"Einl. S/E (ang.): ") + std::to_wstring(pr.invitesSent) + L"/" +
                   std::to_wstring(pr.invitesRecv) + L" (" + std::to_wstring(pr.invitesAccepted) + L")" +
                   tr(L" · results ", L" · Ergebnisse ") + std::to_wstring(pr.resultsShared) + L"\n" + r.help;
            break;
        }
        case K::RobEnabled:
        case K::RobHostages:
        case K::RobSplitMode:
        case K::RobHideoutEscape: meta = L"settings\\LuzLink.ini  ·  [robbery]"; break;
        case K::EconEnabled:
        case K::EconGuestProfile:
        case K::EconCashTransfers:
        case K::EconProperties:
        case K::EconPropertyAccess:
        case K::EconInventory:
        case K::ShopShops:
        case K::ShopWeaponMods:
        case K::ShopWorkshops:
        case K::ShopSafehouses:
        case K::ShopRealCash: meta = L"settings\\LuzLink.ini  ·  [economy]"; break;
        case K::DiagShops: {
            const auto& sh = view_->shopStats;
            meta = (view_->shopCashSdk ? tr(L"LuzHook Cash-SDK", L"LuzHook Cash-SDK")
                                      : tr(L"Ledger fallback", L"Ledger-Fallback")) +
                   tr(L"  ·  spent $", L"  ·  Ausgaben $") + std::to_wstring(sh.totalSpentLocal);
            body = tr(L"Shops (S7.2): buy L/P ", L"Läden (S7.2): Käufe L/P ") + std::to_wstring(sh.purchasesLocal) +
                   L"/" + std::to_wstring(sh.purchasesPeer) + tr(L" · in shop ", L" · im Laden ") +
                   (sh.localInShop ? L"1/" : L"0/") + (sh.peerInShop ? L"1" : L"0") + L"\n" +
                   tr(L"Weapon mods (S7.4): tx/rx ", L"Waffen-Aufsätze (S7.4): S/E ") +
                   std::to_wstring(sh.weaponModsSent) + L"/" + std::to_wstring(sh.weaponModsRecv) +
                   tr(L" · comps L/P ", L" · Komp. L/P ") + std::to_wstring(sh.localWeaponCompCount) + L"/" +
                   std::to_wstring(sh.peerWeaponCompCount) +
                   (sh.peerWeaponFlashlight ? tr(L" · flashlight", L" · Lampe") : L"") + L"\n" +
                   tr(L"Workshops (S7.5): rep ", L"Werkstatt (S7.5): Rep. ") + std::to_wstring(sh.workshopRepairs) +
                   tr(L" · wash ", L" · Wäsche ") + std::to_wstring(sh.workshopWashes) +
                   tr(L" · tune ", L" · Tuning ") + std::to_wstring(sh.workshopTunes) + L"\n" +
                   tr(L"Safehouses (S7.6): sleep ", L"Unterkünfte (S7.6): Schlaf ") +
                   std::to_wstring(sh.sleepsCompleted) + tr(L" · garage calls ", L" · Garagen-Rufe ") +
                   std::to_wstring(sh.garageRecalls) + L"\n" + r.help;
            break;
        }
        case K::MissionEnabled:
        case K::MissionSuppressGuest:
        case K::MissionInviteOnStart:
        case K::MissionCutsceneRelease:
        case K::MissionSaveSync:
        case K::MissionFarEntities:
        case K::StoryWheelGuard:
        case K::StorySwitchMode:
        case K::DialogueEnabled:
        case K::DialogueSubtitles:
        case K::DialoguePhoneCalls:
        case K::DialogueSpeechReplay: meta = L"settings\\LuzLink.ini  ·  [story]"; break;
        case K::DiagDialogue: {
            const auto& dg = view_->dlgStats;
            meta = (view_->dlgSubtitles ? tr(L"Subtitles on", L"Untertitel an") : tr(L"Subtitles off", L"Untertitel aus")) +
                   L"  ·  " + (view_->dlgSpeechReplay ? tr(L"Speech replay on", L"Speech-Replay an")
                                                     : tr(L"Subtitles only", L"Nur Untertitel")) +
                   (dg.peerOnPhone ? tr(L"  ·  Partner on phone", L"  ·  Partner telefoniert") : L"");
            body = tr(L"Lines sent/recv: ", L"Zeilen aus/ein: ") + std::to_wstring(dg.linesSent) + L"/" +
                   std::to_wstring(dg.linesRecv) + tr(L" · calls ", L" · Anrufe ") + std::to_wstring(dg.callsSent) +
                   L"/" + std::to_wstring(dg.callsRecv) + tr(L" · phone mode ", L" · Handy-Modus ") +
                   std::to_wstring(view_->dlgLocalPhoneMode) + L"\n" +
                   tr(L"Speech replay queued/ok/silent: ", L"Speech-Replay ang./ok/stumm: ") +
                   std::to_wstring(dg.speechReplaysQueued) + L"/" + std::to_wstring(view_->dlgSpeechReplayed) + L"/" +
                   std::to_wstring(view_->dlgSpeechSilent) + tr(L" · dup/rate ", L" · Dup/Limit ") +
                   std::to_wstring(dg.dupesBlocked) + L"/" + std::to_wstring(dg.rateLimited) +
                   ((view_->dlgSubtitle.active && !view_->dlgSubtitle.text.empty())
                        ? L"\n" + tr(L"Active subtitle: ", L"Aktiver Untertitel: ") + wide(view_->dlgSubtitle.speaker) +
                              L": " + wide(view_->dlgSubtitle.text)
                        : L"") +
                   L"\n" + r.help;
            break;
        }
        case K::StoryAutosaveLock:
        case K::StorySaveStaging:
        case K::StoryCompanionHints:
        case K::StoryCutsceneSync:
        case K::StoryCutsceneSkipMutual:
        case K::StoryMissionObjectives:
        case K::StorySoloAutoSpectate: meta = L"settings\\LuzLink.ini  ·  [story]"; break;
        case K::DiagStoryCoop: {
            const auto& sc = view_->storyCoopStats;
            meta = (sc.autosaveLocked ? tr(L"H10 locked", L"H10 geschützt") : tr(L"H10 idle", L"H10 frei")) +
                   L"  ·  " + wide(saveStageStateName(sc.stageState, de_)) +
                   (sc.flowDigestKnown ? (sc.flowDigestMatch ? tr(L"  ·  story match", L"  ·  Story gleich")
                                                             : tr(L"  ·  story differs", L"  ·  Story abweichend"))
                                       : L"");
            body = tr(L"Cutscenes synced/native/curtain/skip: ", L"Cutscenes sync/nativ/Blende/Skip: ") +
                   std::to_wstring(sc.cutscenesSynced) + L"/" + std::to_wstring(sc.cutscenesNative) + L"/" +
                   std::to_wstring(sc.cutscenesCurtain) + L"/" + std::to_wstring(sc.cutscenesSkipped) +
                   tr(L" · drift ", L" · Drift ") + std::to_wstring(sc.cutsceneDriftMs) + L" ms\n" +
                   tr(L"Objectives: ", L"Missionsziele: ") + std::to_wstring(sc.objectiveCount) + L"/4" +
                   (sc.objectiveText.empty() ? L"" : L" (" + wide(sc.objectiveText) + L")") +
                   tr(L" · checkpoints ", L" · Checkpoints ") + std::to_wstring(sc.checkpointsSynced) + L"\n" +
                   tr(L"Solo mission: ", L"Ein-Figuren-Mission: ") + (sc.soloMissionActive ? tr(L"yes", L"ja") : tr(L"no", L"nein")) +
                   tr(L" · spectator: ", L" · Zuschau-Kamera: ") + (sc.spectating ? tr(L"on", L"an") : tr(L"off", L"aus")) +
                   tr(L" · StorySync in/out: ", L" · StorySync ein/aus: ") + std::to_wstring(sc.streamIn) + L"/" +
                   std::to_wstring(sc.streamOut) + L"\n" + r.help;
            break;
        }
        case K::DiagMission: {
            const auto& ms = view_->missionStats;
            meta = wide(missionPhaseName(ms.phase, de_)) + L"  ·  " +
                   (view_->missionFlowSdk ? tr(L"LuzHook Flow-SDK", L"LuzHook Flow-SDK")
                                         : tr(L"Native detector", L"Native-Detektor")) +
                   (view_->missionGuestSuppressedApplied ? tr(L"  ·  guest suppressed", L"  ·  Gast still") : L"");
            body = tr(L"Missions started/ended: ", L"Missionen gestartet/beendet: ") +
                   std::to_wstring(ms.missionsStarted) + L"/" + std::to_wstring(ms.missionsEnded) +
                   tr(L" · entities ", L" · Entities ") + std::to_wstring(ms.missionEntityCount) +
                   tr(L" (far ", L" (fern ") + std::to_wstring(ms.farMissionEntities) + L")" +
                   tr(L" · cutscene ", L" · Cutscene ") + (ms.puppetReleaseWanted ? tr(L"release", L"frei") : L"off") +
                   L"\n" + tr(L"Flight invites sent/recv/acc: ", L"Flug-Einl. aus/ein/ang.: ") +
                   std::to_wstring(ms.invitesSent) + L"/" + std::to_wstring(ms.invitesReceived) + L"/" +
                   std::to_wstring(ms.invitesAccepted) + tr(L" · saves ", L" · Saves ") +
                   std::to_wstring(ms.saveCheckpointsSent) + L"/" + std::to_wstring(ms.saveCheckpointsRecv) +
                   tr(L" (ack ", L" (Ack ") + std::to_wstring(ms.saveAcksRecv) + L")" +
                   tr(L" · switch ", L" · Wechsel ") + wide(storySwitchModeName(view_->storySwitchMode, de_)) +
                   (view_->missionObjective.active
                        ? L"\n" + tr(L"Objective: ", L"Ziel: ") + wide(view_->missionObjective.text)
                        : L"") +
                   L"\n" + r.help;
            break;
        }
        case K::DiagEconomy: {
            const auto& ec = view_->econStats;
            meta = (view_->econCashSdk ? tr(L"LuzHook Cash-SDK", L"LuzHook Cash-SDK")
                                      : tr(L"Read-only ledger", L"Nur-Lese-Ledger")) +
                   L"  ·  " + wide(propertyAccessName(view_->econPropertyAccess, de_)) +
                   (view_->econSpCashBackedUp ? tr(L"  ·  SP cash backed up", L"  ·  SP-Geld gesichert") : L"");
            body = tr(L"Cash local/peer: $", L"Bargeld lokal/Partner: $") + std::to_wstring(ec.localCash) +
                   L" / " + (ec.peerCash >= 0 ? L"$" + std::to_wstring(ec.peerCash) : L"n/a") +
                   tr(L" · tx sent/recv ", L" · Überw. aus/ein ") + std::to_wstring(ec.transfersSent) + L"/" +
                   std::to_wstring(ec.transfersReceived) + tr(L" (rb ", L" (Rückb. ") + std::to_wstring(ec.rollbacks) +
                   L")\n" + tr(L"Properties/garage: ", L"Immobilien/Garage: ") +
                   std::to_wstring(ec.localPropertyCount) + L" / " + std::to_wstring(ec.localGarageCount) +
                   L"/4" + tr(L" · invites ", L" · Einl. ") + std::to_wstring(ec.invitesSent) + L"/" +
                   std::to_wstring(ec.invitesReceived) + L"\n" +
                   tr(L"Inventory items: ", L"Inventar-Items: ") + std::to_wstring(ec.localItemCount) +
                   tr(L" · tx ", L" · aus/ein ") + std::to_wstring(ec.itemsSent) + L"/" +
                   std::to_wstring(ec.itemsReceived) + tr(L" · used ", L" · genutzt ") +
                   std::to_wstring(ec.itemsUsed) + L"\n" + r.help;
            break;
        }
        case K::DiagRobbery: {
            const auto& rb = view_->robStats;
            meta = wide(robberyPhaseName(rb.phase, de_)) + L"  ·  " +
                   wide(lootSplitModeName(view_->robSplitMode, de_)) + L"  ·  " +
                   (view_->robCashSdk ? tr(L"LuzHook Cash-SDK", L"LuzHook Cash-SDK")
                                     : tr(L"Ledger fallback", L"Ledger-Fallback"));
            body = tr(L"Robberies started/done: ", L"Überfälle gestartet/fertig: ") +
                   std::to_wstring(rb.robberiesStarted) + L"/" + std::to_wstring(rb.robberiesCompleted) +
                   tr(L" · hostages ", L" · Geiseln ") + std::to_wstring(rb.hostagesIntimidated) +
                   tr(L" (active ", L" (aktiv ") + std::to_wstring(rb.activeHostages) + L")\n" +
                   tr(L"Loot earned/shared: $", L"Beute erhalten/geteilt: $") +
                   std::to_wstring(rb.totalCashEarned) + L" / $" + std::to_wstring(rb.totalCashShared) +
                   tr(L" · grants/denied ", L" · ok/abgel. ") + std::to_wstring(rb.lootClaimsWon) + L"/" +
                   std::to_wstring(rb.lootClaimsDenied) +
                   (view_->robPendingCash != 0
                        ? tr(L" · pending $", L" · ausst. $") + std::to_wstring(view_->robPendingCash)
                        : L"") +
                   L"\n" +
                   tr(L"Hideout escapes: ", L"Versteck-Fluchten: ") + std::to_wstring(rb.hideoutEscapes) +
                   tr(L" · cover L/P ", L" · Deckung L/P ") + (rb.localHidden ? L"1/" : L"0/") +
                   (rb.peerHidden ? L"1" : L"0") + L"\n" + r.help;
            break;
        }
        case K::DiagSync:
            if (view_->state == 2) {
                meta = wide(syncLevelName(view_->sync.level, de_)) +
                       (view_->sync.reason.empty() ? L"" : L"  ·  " + wide(view_->sync.reason));
                body.clear();
                for (size_t ai = 0; ai < view_->sync.axes.size(); ai++) {
                    const auto& ax = view_->sync.axes[ai];
                    if (ai) body += L"\n";
                    body += wide(syncAxisName(ax.axis, de_)) + L": " + wide(syncLevelName(ax.level, de_)) + L" (" +
                            wide(ax.detail) + L")";
                }
                if (view_->sync.level == SyncLevel::Desync && status.empty())
                    status = wide(view_->sync.reason), tone = Tone::Error;
                else if (view_->sync.level == SyncLevel::Drift && status.empty())
                    status = wide(view_->sync.reason), tone = Tone::Warning;
            }
            break;
        case K::DiagPuppet:
            if (view_->diagHaveSec) {
                const TrafficSec& sec = view_->diagSec;
                meta = tr(L"Interp ", L"Glatt ") + std::to_wstring(sec.sampleInterp) +
                       tr(L" · Extrap ", L" · Schätz ") + std::to_wstring(sec.sampleExtrap) +
                       tr(L" · Held ", L" · Gehalten ") + std::to_wstring(sec.sampleHeld) +
                       tr(L" · Snaps ", L" · Sprünge ") + std::to_wstring(sec.snaps);
                std::wstring errLine = tr(L"Last second: avg XY ", L"Letzte Sekunde: Ø XY ") + fmt(L"%.2f m", sec.errAvgXY) +
                                       tr(L", max XY ", L", max XY ") + fmt(L"%.2f m", sec.errMaxXY) +
                                       tr(L", max Z ", L", max Z ") + fmt(L"%.2f m", sec.errMaxZ);
                if (de_) std::replace(errLine.begin(), errLine.end(), L'.', L',');
                body = errLine + L"\n" + r.help;
            }
            break;
        case K::DiagCheck:
            if (view_->state == 2) {
                meta = tr(L"Checks in/out: ", L"Abgleiche ein/aus: ") + std::to_wstring(view_->sync.checksIn) + L"/" +
                       std::to_wstring(view_->sync.checksOut) +
                       (view_->sync.lastCheckAgeMs < 600000
                            ? tr(L"  ·  last ", L"  ·  zuletzt ") + std::to_wstring(view_->sync.lastCheckAgeMs / 1000) + L" s"
                            : tr(L"  ·  none yet", L"  ·  noch keiner"));
            }
            break;
        case K::DiagStates:
            if (view_->diagHaveSec) {
                const TrafficSec& sec = view_->diagSec;
                meta = tr(L"Packets/s out/in: ", L"Pakete/s aus/ein: ") + std::to_wstring(sec.packetsOut) + L"/" +
                       std::to_wstring(sec.packetsIn) + L"  ·  ↑ " + rate(sec.bytesOut, de_) + L"  ↓ " + rate(sec.bytesIn, de_);
                auto line = [&](const wchar_t* lbl, MsgKind k) {
                    const auto& o = sec.msgOut[static_cast<size_t>(k)];
                    const auto& in = sec.msgIn[static_cast<size_t>(k)];
                    return std::wstring(lbl) + L": " + std::to_wstring(o.count) + L" (" + rate(o.bytes, de_) + L") / " +
                           std::to_wstring(in.count) + L" (" + rate(in.bytes, de_) + L")";
                };
                body = line(tr(L"Ped", L"Figur").c_str(), MsgKind::Ped) + L"\n" +
                       line(tr(L"Vehicle", L"Auto").c_str(), MsgKind::Vehicle) + L"\n" +
                       line(tr(L"Combat", L"Kampf").c_str(), MsgKind::Combat) + L"\n" +
                       line(tr(L"World", L"Welt").c_str(), MsgKind::World) + L"\n" +
                       line(tr(L"Animation", L"Gesten").c_str(), MsgKind::Animation) + L"\n" +
                       line(tr(L"Vitals", L"Vitalwerte").c_str(), MsgKind::Vitals) + L"\n" +
                       line(tr(L"Entities", L"Geteilte Dinge").c_str(), MsgKind::Entity) + L"\n" +
                       line(tr(L"Population", L"Verkehr").c_str(), MsgKind::Population) + L"\n" +
                       line(tr(L"Far presence", L"Fern-Präsenz").c_str(), MsgKind::FarPresence) + L"\n" +
                       line(tr(L"Vehicle detail", L"Fahrzeugdetails").c_str(), MsgKind::VehicleDetail);
            }
            break;
        case K::DiagEvents:
            if (view_->diagHaveSec) {
                const TrafficSec& sec = view_->diagSec;
                meta = tr(L"Ctrl ", L"Steuer ") + std::to_wstring(sec.ctrlOutTotal()) + L"/" +
                       std::to_wstring(sec.ctrlInTotal()) + tr(L" · Rejected ", L" · Verworfen ") +
                       std::to_wstring(sec.rejected) + tr(L" · Dropped states ", L" · Ersetzt ") +
                       std::to_wstring(sec.statesDropped);
                auto evPair = [&](const wchar_t* lbl, EvKind k) {
                    const uint32_t o = sec.evOut[static_cast<size_t>(k)].count;
                    const uint32_t in = sec.evIn[static_cast<size_t>(k)].count;
                    return std::wstring(lbl) + L" " + std::to_wstring(o) + L"/" + std::to_wstring(in);
                };
                body = evPair(L"Profile", EvKind::Profile) + L" · " + evPair(L"World", EvKind::World) + L" · " +
                       evPair(L"Role", EvKind::Role) + L" · " + evPair(L"Pause", EvKind::Pause) + L"\n" +
                       evPair(L"Motion", EvKind::Motion) + L" · " + evPair(L"Anim", EvKind::Animation) + L" · " +
                       evPair(L"Sync", EvKind::SyncCheck) + L" · " + evPair(L"Vitals", EvKind::Vitals) + L"\n" +
                       evPair(L"Appear", EvKind::Appearance) + L" · " + evPair(L"Entity", EvKind::Entity) + L" · " +
                       evPair(L"Wanted", EvKind::Wanted) + L" · " + evPair(L"WorldProp", EvKind::WorldProp) + L"\n" +
                       evPair(L"Expl", EvKind::ProjectileExplosion) + L" · " + evPair(L"WorldSt", EvKind::WorldState) +
                       L" · " + evPair(L"Save", EvKind::SaveTransfer) + L" · " + evPair(L"Scene", EvKind::Cutscene) +
                       L" · " + evPair(L"Rob", EvKind::Robbery) + L" · " + evPair(L"Econ", EvKind::Economy) + L" · " +
                       evPair(L"Miss", EvKind::MissionState) + L" · " + evPair(L"Dlg", EvKind::Dialogue) + L" · " +
                       evPair(L"Notice", EvKind::Notice);
            }
            break;
        case K::DiagPerf: {
            const auto& pf = view_->perfStats;
            auto fmtMs = [&](uint32_t us) {
                wchar_t b[24] = {};
                std::swprintf(b, 24, L"%.2f", us / 1000.0);
                std::wstring s(b);
                if (de_) std::replace(s.begin(), s.end(), L'.', L',');
                return s;
            };
            const std::wstring govMode =
                pf.dampenLevel == 0 ? tr(L"Full quality", L"Volle Qualität")
                : pf.dampenLevel == 1 ? tr(L"Soft dampen L1", L"Sanfte Dämpfung St. 1")
                                      : tr(L"Protective L2", L"Schutz-Dämpfung St. 2");
            meta = tr(L"Budget: < 1.0 ms  ·  ", L"Budget: < 1,0 ms  ·  ") + govMode +
                   L" (EMA " + fmtMs(pf.emaTickUs) + L" ms · " +
                   tr(L"slice ", L"Slice ") + std::to_wstring(pf.ambientSliceCap) + L"/Tick)";
            if (view_->diagHaveSec) {
                const auto& a = view_->diagSec.tickAvgPhasesUs;
                const auto& p = view_->diagSec.tickPeakPhasesUs;
                body = tr(L"Avg (ms): ", L"Schnitt (ms): ") +
                       L"shared " + fmtMs(a.shared) + L" · send " + fmtMs(a.sendLocal) + L" · ctrl " +
                       fmtMs(a.controllers) + L" · poll " + fmtMs(a.pollNet) + L" · draw " + fmtMs(a.draw) +
                       L" · flush " + fmtMs(a.flushNet) + L"\n" +
                       tr(L"Peak (ms): ", L"Spitze (ms): ") +
                       L"shared " + fmtMs(p.shared) + L" · send " + fmtMs(p.sendLocal) + L" · ctrl " +
                       fmtMs(p.controllers) + L" · poll " + fmtMs(p.pollNet) + L" · draw " + fmtMs(p.draw) +
                       L" · flush " + fmtMs(p.flushNet) + L"\n" + r.help;
            }
            break;
        }
        case K::DiagAppearance: {
            meta = (view_->appearSdkBridge ? tr(L"Bridge: LuzHook SDK", L"Bridge: LuzHook-SDK")
                                          : tr(L"Bridge: direct fallback", L"Bridge: Direkt-Fallback")) +
                   tr(L"  ·  tx/rx ", L"  ·  aus/ein ") + std::to_wstring(view_->appearSent) + L"/" +
                   std::to_wstring(view_->appearRecv) + tr(L"  ·  surf ", L"  ·  Oberfl. ") +
                   std::to_wstring(view_->appearSurfApplied);
            body.clear();
            if (view_->appearHaveLocal)
                body += tr(L"You: ", L"Du: ") + wide(formatAppearanceShort(view_->appearLocal, de_)) + L"\n";
            if (view_->appearHavePeer)
                body += tr(L"Partner: ", L"Partner: ") + wide(formatAppearanceShort(view_->appearPeer, de_)) + L"\n";
            if (view_->appearMismatch)
                body += tr(L"Waiting for puppet model to match partner's lead.\n",
                           L"Wartet darauf, dass das Puppen-Modell zur Figur des Partners passt.\n");
            body += r.help;
            break;
        }
        case K::DiagEntities: {
            const auto& es = view_->entStats;
            wchar_t hashBuf[32] = {};
            std::swprintf(hashBuf, 32, L"%016llX", static_cast<unsigned long long>(es.censusHash));
            meta = (view_->entSdkBridge ? tr(L"Bridge: LuzHook SDK", L"Bridge: LuzHook-SDK")
                                       : tr(L"Bridge: direct fallback", L"Bridge: Direkt-Fallback")) +
                   L"  ·  Hash " + std::wstring(hashBuf) +
                   tr(L"  ·  handoff ", L"  ·  Überg. ") + std::to_wstring(es.handoffsGiven) + L"/" +
                   std::to_wstring(es.handoffsReceived) + L"/" + std::to_wstring(es.handoffsDenied);
            body = tr(L"Types: ", L"Arten: ") +
                   std::to_wstring(es.vehicles) + tr(L" veh · ", L" Autos · ") +
                   std::to_wstring(es.peds) + L" Peds · " +
                   std::to_wstring(es.objects) + tr(L" obj · ", L" Obj · ") +
                   std::to_wstring(es.pickups) + L" Pickups" +
                   (es.missions ? tr(L" · ", L" · ") + std::to_wstring(es.missions) + tr(L" mission", L" Mission") : L"") +
                   L"\n" +
                   tr(L"Owners: mine ", L"Besitz: eigene ") + std::to_wstring(es.mine) +
                   tr(L" · partner ", L" · Partner ") + std::to_wstring(es.remote) +
                   tr(L" · hidden ", L" · ausgebl. ") + std::to_wstring(es.hidden) +
                   tr(L" · looks ", L" · Aussehen ") + std::to_wstring(es.withAppearance) +
                   tr(L" · upd ", L" · Upd ") + std::to_wstring(es.updatesSent) + L"/" +
                   std::to_wstring(es.updatesReceived) + L"\n";
            if (!es.lastError.empty())
                body += tr(L"Last spawn error: ", L"Letzter Spawn-Fehler: ") + wide(es.lastError) + L"\n";
            body += r.help;
            break;
        }
        case K::DiagTraffic: {
            const auto& ps = view_->popStats;
            meta = wide(populationModeName(ps.mode, de_)) + L"  ·  " +
                   std::to_wstring(static_cast<int>(view_->popEnterDist + 0.5f)) + L"/" +
                   std::to_wstring(static_cast<int>(view_->popLeaveDist + 0.5f)) + L" m" +
                   (ps.distanceM >= 0.f
                        ? tr(L"  ·  dist ", L"  ·  Abst. ") + std::to_wstring(static_cast<int>(ps.distanceM + 0.5f)) + L" m"
                        : L"");
            body = tr(L"Ambient budget: ", L"Ambient-Kontingent: ") + std::to_wstring(ps.ambientTotal) + L"/" +
                   std::to_wstring(ps.effectiveBudget) + L" (" + std::to_wstring(ps.ambientVehicles) +
                   tr(L" veh · ", L" Autos · ") + std::to_wstring(ps.ambientPeds) + L" Peds" +
                   (ps.ambientAnimals ? tr(L" · ", L" · ") + std::to_wstring(ps.ambientAnimals) + tr(L" animals", L" Tiere")
                                      : L"") +
                   L")" + (ps.congested ? tr(L" · Pacer throttled", L" · Pacer gedrosselt") : L"") + L"\n";
            if (ps.host) {
                body += tr(L"Host: adopted ", L"Host: übernommen ") + std::to_wstring(ps.hostAdopted) +
                        tr(L" · promoted ", L" · aufgestiegen ") + std::to_wstring(ps.hostPromoted) +
                        tr(L" · trimmed ", L" · freigegeben ") + std::to_wstring(ps.hostTrimmed) + L"\n";
            } else {
                body += tr(L"Guest: density cap ", L"Gast: Dichte-Cap ") +
                        std::to_wstring(static_cast<int>(ps.targetVehCap * 100.f + 0.5f)) + L"% / " +
                        std::to_wstring(static_cast<int>(ps.targetPedCap * 100.f + 0.5f)) + L"%" +
                        tr(L" · cleaned ", L" · bereinigt ") + std::to_wstring(ps.guestCleaned) + L"\n";
            }
            body += r.help;
            break;
        }
        case K::DiagWanted: {
            const auto& ws = view_->wantedStats;
            meta = wide(wantedModeName(ws.effectiveMode, de_)) + L"  ·  " +
                   std::to_wstring(static_cast<int>(ws.effectiveRadiusM + 0.5f)) + L" m" +
                   (ws.dispatchSuppressed ? tr(L"  ·  guest dispatch off", L"  ·  Gast-Dispatch aus")
                    : ws.copsShared       ? tr(L"  ·  sharing host cops", L"  ·  Host-Polizei geteilt")
                                          : L"");
            body = tr(L"State: ", L"Status: ") +
                   (ws.coupled ? tr(L"Coupled", L"Gekoppelt") : tr(L"Independent", L"Unabhängig")) +
                   tr(L" · stars ", L" · Sterne ") + std::to_wstring(ws.authStars) +
                   tr(L" (local ", L" (lokal ") + std::to_wstring(ws.localStars) + L")" +
                   (ws.puppetTargeted ? tr(L" · F5 puppet targeted", L" · F5 Puppe im Ziel") : L"") +
                   L"\n" +
                   tr(L"Events: state ", L"Ereignisse: Stand ") + std::to_wstring(ws.statesSent) + L"/" +
                   std::to_wstring(ws.statesRecv) +
                   tr(L" · crimes ", L" · Taten ") + std::to_wstring(ws.crimesSent) + L"/" +
                   std::to_wstring(ws.crimesRecv) +
                   (ws.crimesIgnoredFar
                        ? tr(L" (ignored far ", L" (fern ignoriert ") + std::to_wstring(ws.crimesIgnoredFar) + L")"
                        : L"") +
                   tr(L" · decouple ", L" · Trennung ") + std::to_wstring(ws.decouplesSent) + L"/" +
                   std::to_wstring(ws.decouplesRecv) + L"\n" + r.help;
            break;
        }
        case K::DiagWorldProps: {
            const auto& wps = view_->worldPropStats;
            meta = tr(L"Doors ", L"Türen ") + std::to_wstring(wps.activeDoors) + L"/" +
                   std::to_wstring(kMaxWorldDoors) + tr(L" (watch ", L" (Watch ") +
                   std::to_wstring(view_->worldWatchedDoors) +
                   (view_->worldDeferredDoors
                        ? tr(L", defer ", L", ausst. ") + std::to_wstring(view_->worldDeferredDoors)
                        : L"") +
                   L")  ·  " + tr(L"Pickups ", L"Pickups ") + std::to_wstring(wps.pickupWonLocal) + L"/" +
                   std::to_wstring(wps.pickupWonPeer);
            body = tr(L"Doors: upd ", L"Türen: Upd ") + std::to_wstring(wps.doorUpdatesSent) + L"/" +
                   std::to_wstring(wps.doorUpdatesRecv) + tr(L" · snap ", L" · Snap ") +
                   std::to_wstring(wps.doorSnapshotsSent) + L"/" + std::to_wstring(wps.doorSnapshotsRecv) +
                   tr(L" · echo ", L" · Echo ") + std::to_wstring(wps.doorEchoSuppressed) +
                   tr(L" · deny ", L" · Abgel. ") + std::to_wstring(wps.doorConflictsDenied) + L"\n" +
                   tr(L"Pickups: claim ", L"Pickups: Claim ") + std::to_wstring(wps.pickupClaimsSent) + L"/" +
                   std::to_wstring(wps.pickupClaimsRecv) + tr(L" · grant ", L" · Grant ") +
                   std::to_wstring(wps.pickupGrantsSent) + L"/" + std::to_wstring(wps.pickupGrantsRecv) +
                   tr(L" · deny ", L" · Abgel. ") + std::to_wstring(wps.pickupDeniesSent) + L"/" +
                   std::to_wstring(wps.pickupDeniesRecv) + tr(L" · broken ", L" · Zerbr. ") +
                   std::to_wstring(wps.propsBrokenSent) + L"/" + std::to_wstring(wps.propsBrokenRecv) + L"\n" + r.help;
            break;
        }
        case K::DiagExplosions: {
            const auto& ex = view_->explStats;
            meta = tr(L"Damage ", L"Schaden ") +
                   (view_->explAllowDamage ? tr(L"on", L"an") : tr(L"safe (0)", L"sicher (0)")) +
                   tr(L"  ·  Fires ", L"  ·  Feuer ") + std::to_wstring(ex.activeLocalFires) + L"/" +
                   std::to_wstring(ex.activeRemoteFires);
            body = tr(L"Explosions: ", L"Explosionen: ") + std::to_wstring(ex.explosionsSent) + L"/" +
                   std::to_wstring(ex.explosionsRecv) + tr(L" · echo ", L" · Echo ") +
                   std::to_wstring(ex.explosionsSuppressedEcho) + tr(L" · rate ", L" · Limit ") +
                   std::to_wstring(ex.explosionsDroppedRate) + tr(L" · replay ", L" · Replay ") +
                   std::to_wstring(ex.explosionsRejectedReplay) + L"\n" +
                   tr(L"Fires: ", L"Feuer: ") + std::to_wstring(ex.firesSent) + L"/" +
                   std::to_wstring(ex.firesRecv) + tr(L" · expired ", L" · erloschen ") +
                   std::to_wstring(ex.firesExpired) + tr(L" · entity ", L" · Entity ") +
                   std::to_wstring(ex.entityFiresSent) + L"/" + std::to_wstring(ex.entityFiresRecv) + L"\n" + r.help;
            break;
        }
        case K::DiagWorldState: {
            const auto& ws = view_->worldStateStats;
            meta = std::wstring(ws.usingSdkBridge ? L"LuzHook-SDK" : L"Direkt-Fallback") +
                   tr(L"  ·  ep ", L"  ·  Ep ") + std::to_wstring(ws.epoch) + L" #" + std::to_wstring(ws.seq) +
                   (ws.storyMismatch ? tr(L"  ·  Story mismatch", L"  ·  Story weicht ab") : L"");
            body = tr(L"IPLs: ", L"IPLs: ") + std::to_wstring(ws.activeIpls) + L"/" + std::to_wstring(ws.trackedIpls) +
                   tr(L" · Interior sets: ", L" · Interior-Sets: ") + std::to_wstring(ws.activeSets) + L"/" +
                   std::to_wstring(ws.trackedSets) + L"\n" +
                   tr(L"Sync: snap ", L"Sync: Snap ") + std::to_wstring(ws.snapshotsSent) + L"/" +
                   std::to_wstring(ws.snapshotsRecv) + tr(L" · diff ", L" · Diff ") +
                   std::to_wstring(ws.diffsSent) + L"/" + std::to_wstring(ws.diffsRecv) +
                   tr(L" · applied ", L" · angew. ") + std::to_wstring(ws.opsApplied) +
                   tr(L" · overrides ", L" · Overrides ") +
                   std::to_wstring(ws.guestOverridesIpl + ws.guestOverridesSet) + L"\n" + r.help;
            break;
        }
        case K::DiagStreaming: {
            const auto& st = view_->streamStats;
            meta = wide(streamZoneName(st.zone, de_)) + L"  ·  " +
                   std::to_wstring(static_cast<int>(view_->streamShowDistM + 0.5f)) + L"/" +
                   std::to_wstring(static_cast<int>(view_->streamHideDistM + 0.5f)) + L" m" +
                   (view_->streamBlipActive ? tr(L"  ·  far blip active", L"  ·  Fern-Blip aktiv") : L"");
            body = tr(L"Far entries: ", L"Fern-Wechsel: ") + std::to_wstring(st.farEntries) +
                   tr(L" · stream-ins: ", L" · Rückkehr: ") + std::to_wstring(st.streamInsCompleted) +
                   (st.streamInTimeouts ? L" (" + std::to_wstring(st.streamInTimeouts) + L" TO)" : L"") +
                   tr(L" · collision req: ", L" · Koll.-Anf.: ") + std::to_wstring(st.collisionRequests) + L"\n" +
                   tr(L"FarPresence tx/rx: ", L"Fern-Präsenz aus/ein: ") + std::to_wstring(st.farSent) + L"/" +
                   std::to_wstring(st.farRecv) + tr(L" · saved near pkts: ", L" · gesparte Pakete: ") +
                   std::to_wstring(st.nearPacketsSaved) +
                   (st.peerInteriorId
                        ? tr(L" · peer interior ", L" · Partner-Interior ") + std::to_wstring(st.peerInteriorId)
                        : L"") +
                   L"\n" + r.help;
            break;
        }
        case K::DiagVehDetail: {
            const auto& vd = view_->vehDetailStats;
            meta = wide(vehicleKindName(vd.activeKind, de_)) + L"  ·  " +
                   tr(L"tracked ", L"verfolgt ") + std::to_wstring(vd.trackedVehicles) +
                   (view_->vehRemoteDamage ? tr(L"  ·  bidirectional damage", L"  ·  beidseitiger Schaden")
                                          : tr(L"  ·  owner-only damage", L"  ·  nur Besitzer-Schaden"));
            body = tr(L"Details tx/rx: ", L"Details aus/ein: ") + std::to_wstring(vd.detailsSent) + L"/" +
                   std::to_wstring(vd.detailsRecv) + tr(L" · actions: ", L" · Aktionen: ") +
                   std::to_wstring(vd.actionsSent) + L"/" + std::to_wstring(vd.actionsRecv) + L"\n" +
                   tr(L"Remote dmg reports tx/acc/den: ", L"Fern-Schäden aus/ok/abg: ") +
                   std::to_wstring(vd.remoteReportsSent) + L"/" + std::to_wstring(vd.remoteReportsAccepted) + L"/" +
                   std::to_wstring(vd.remoteReportsDenied) + tr(L" · expl: ", L" · Expl: ") +
                   std::to_wstring(vd.explosionsSynced) + L"\n" +
                   tr(L"Horns: ", L"Hupen: ") + std::to_wstring(vd.hornsSynced) +
                   tr(L" · doors: ", L" · Türen: ") + std::to_wstring(vd.doorsSynced) +
                   tr(L" · live look updates: ", L" · Live-Optik-Updates: ") + std::to_wstring(vd.appearanceUpdates) +
                   L"\n" + r.help;
            break;
        }
        case K::DiagNetLog:
            meta = view_->netLogOn && !view_->netLogFile.empty()
                       ? L"mods\\Luz\\LuzLink\\" + wide(view_->netLogFile)
                       : L"settings\\LuzLink.ini  ·  [diag] netlog";
            break;
        case K::DiagSave: meta = L"mods\\Luz\\LuzLink\\diag-*.txt"; break;
        case K::DiagResync: {
            const auto& rst = view_->resyncStats;
            meta = tr(L"Ev::Resync (26)  ·  last ", L"Ev::Resync (26)  ·  zuletzt ") +
                   wide(resyncMaskText(rst.lastMask, de_));
            body = tr(L"Auto/Manual: ", L"Auto/Manuell: ") + std::to_wstring(rst.autoTriggered) + L"/" +
                   std::to_wstring(rst.manualTriggered) + tr(L" · Req tx/rx: ", L" · Anfr S/E: ") +
                   std::to_wstring(rst.requestsSent) + L"/" + std::to_wstring(rst.requestsRecv) +
                   tr(L" · Entities resent/pruned: ", L" · Entities neu/bereinigt: ") +
                   std::to_wstring(rst.entitiesResent) + L"/" + std::to_wstring(rst.entitiesPruned) + L"\n" + r.help;
            break;
        }
        case K::DiagSimLine: {
            const NetProfile& p = kNetProfiles[std::clamp(view_->simLine, 0, kNetProfileCount - 1)];
            if (view_->simLine > 0) {
                meta = wide(p.name) + L": " + std::to_wstring(p.lagMs) + L" ms + " + std::to_wstring(p.jitterMs) +
                       L" ms Jitter · " + fmt(L"%.0f %%", p.loss * 100) + tr(L" loss (each way)", L" Verlust (je Richtung)");
            } else {
                meta = tr(L"Real line without artificial delay or loss", L"Echte Leitung ohne künstliche Verzögerung oder Verlust");
            }
            break;
        }
        case K::PreflightCancel:
            break;
        case K::ReleaseNotes:
            meta = tr(L"LuzLink 0.19.2  ·  Protocol 5  ·  GTA VI 1.0.2.1 (1794606036)",
                      L"LuzLink 0.19.2  ·  Protokoll 5  ·  GTA VI 1.0.2.1 (1794606036)");
            body = tr(
                L"• OV-28 Wanted Ping-Pong Fix (WantedSync + fakepeer): stops the 3.1 s Shared/Split wanted toast spam in shared vehicles via guest decouple cooldown, host-side split verification & live companion coordinates/sameVehicle state, plus singular '1 star' grammar.\n"
                L"• OV-29 Reliable Boarding & Collision Fix (Puppet + CompanionBrain): walks closer to vehicle doors, sprints up cleanly, warps cleanly when driving off or falling back across free seats, restores ground collision if disabled, and keeps UI position accurate until seated.\n"
                L"• Plus all 0.19.1 features: S1.11 6-digit rooms & Friends Online, 5-tab F4 card, EntitySync 512 & police combat sync, S14 V2 & hardened S15 PhoneTrade + LuzHook.dll.\n"
                L"• Verified offline: 12,290 checks, 35/35 UDP suites ALL PASSED, 500/500 YSC-confirmed natives across 84 files (0 warnings). Compatible with 0.19.x + bundled LuzHook.dll.",
                L"• OV-28 Fahndungs-Ping-Pong-Fix (WantedSync + fakepeer): stoppt das 3,1-s-Dauer-Spammen von Gemeinsame Fahndung / Getrennte Flucht im Auto durch Entkopplungs-Cooldown, Host-Gegenprüfung & echte Companion-Position/Fahrzeugstatus, plus Singular '1 Stern'.\n"
                L"• OV-29 Zuverlässiger Auto-Einstieg & Kollision (Puppet + CompanionBrain): Begleiter läuft näher an die Tür, Puppe steigt schneller ein, weicht bei Abfahrt/Sitzblockade sauber per Fallback-Sitz aus, schützt Kollision und meldet erst sitzend 'im Auto'.\n"
                L"• Inklusive aller 0.19.1-Features: S1.11 6-stellige Räume & Freunde online, 5-Tab-F4-Menü, EntitySync 512 & Polizei-Kampf-Sync, S14 V2 sowie gehärtetes S15 PhoneTrade + LuzHook.dll.\n"
                L"• Offline geprüft: 12.290 Checks, 35/35 UDP-Suiten ALL PASSED, 500/500 YSC-Natives über 84 Dateien (0 Warnungen). Protokollkompatibel zu 0.19.x + gebündelte LuzHook.dll.");
            break;
        case K::Join:
        case K::Last:
        case K::Reply:
            if (view_->state == 3 && view_->session) status = refusalText(), tone = Tone::Error;
            break;
        default: break;
        }
        if (status.empty() && view_->messageAge < 4000 && !view_->message.empty()) {
            status = wide(view_->message);
            tone = Tone::Info;
        }
    }
    kit_.detail(g, c, title, meta, body, status, tone, 0);
    kit_.endPage(g);

    std::vector<Hint> hints;
    if (sel >= 0) {
        const K k = rs[sel].k;
        if (k == K::RoomJoin) hints.push_back({tr(L"JOIN", L"BEITRETEN"), L"ENTER"}), hints.push_back({tr(L"PASTE", L"EINFÜGEN"), tr(L"CTRL+V", L"STRG+V")});
        else if (k == K::RoomCreate) hints.push_back({tr(L"CREATE", L"ERSTELLEN"), L"ENTER"});
        else if (k == K::RoomCode) hints.push_back({tr(L"COPY", L"KOPIEREN"), L"ENTER"});
        else if (k == K::Friend) {
            const View::FriendRow* f = friendOf(rs[sel].data);
            const int st = f ? f->status : 0;
            hints.push_back({st == 2   ? tr(L"JOIN", L"BEITRETEN")
                             : st == 1 ? (f->requestOut ? tr(L"TAKE BACK", L"ZURÜCKNEHMEN")
                                                        : view_->session ? tr(L"INVITE", L"EINLADEN") : tr(L"ASK", L"ANFRAGEN"))
                                       : tr(L"WAIT FOR THEM", L"WARTEN"),
                             L"ENTER"});
            hints.push_back({tr(L"REMOVE", L"ENTFERNEN"), tr(L"DEL", L"ENTF")});
        }
        else if (k == K::FriendsOn || k == K::FriendsOnline) hints.push_back({tr(L"SWITCH", L"UMSCHALTEN"), L"ENTER"});
        else if (k == K::FriendAccept) hints.push_back({tr(L"ACCEPT", L"ANNEHMEN"), L"ENTER"});
        else if (k == K::FriendDecline) hints.push_back({tr(L"DECLINE", L"ABLEHNEN"), L"ENTER"});
        else if (k == K::Join) hints.push_back({tr(L"JOIN", L"BEITRETEN"), L"ENTER"}), hints.push_back({tr(L"PASTE", L"EINFÜGEN"), tr(L"CTRL+V", L"STRG+V")});
        else if (k == K::Reply) hints.push_back({tr(L"CONNECT", L"VERBINDEN"), L"ENTER"}), hints.push_back({tr(L"PASTE", L"EINFÜGEN"), tr(L"CTRL+V", L"STRG+V")});
        else if (k == K::Invite || k == K::MyCode || k == K::ReleaseNotes) hints.push_back({tr(L"COPY", L"KOPIEREN"), L"ENTER"});
        else if (k == K::LanHost) hints.push_back({tr(L"JOIN", L"BEITRETEN"), L"ENTER"});
        else if (k == K::Name || k == K::Port) hints.push_back({tr(L"SAVE", L"SPEICHERN"), L"ENTER"});
        else if (k == K::Address) hints.push_back({tr(L"COPY", L"KOPIEREN"), L"ENTER"});
        else if (k == K::Panel || k == K::Tags || k == K::HudPartner || k == K::HudEdgeArrows ||
                 k == K::SkyCamFx || k == K::SkyCamSound || k == K::Transitions || k == K::SkyCamPostFxTrace || k == K::LookEnabled ||
                 k == K::SpeechEnabled ||
                 k == K::CommsBlip || k == K::CommsColour || k == K::CommsChat || k == K::CommsPings ||
                 k == K::CommsPingSound || k == K::Resume || k == K::DiagNetLog || k == K::WorldDoors ||
                 k == K::WorldPickups || k == K::WorldObjects || k == K::StreamEnabled || k == K::StreamFarBlip ||
                 k == K::PresenceInteriors || k == K::PresencePortalRefresh || k == K::PresenceSideActivities ||
                 k == K::CombatAim || k == K::CombatArmIk || k == K::CombatThrows || k == K::FriendlyFire ||
                 k == K::DownedEnabled || k == K::ReloadSync || k == K::NoWheelSlowmo ||
                 k == K::RobEnabled || k == K::RobHostages || k == K::RobHideoutEscape ||
                 k == K::EconEnabled || k == K::EconGuestProfile || k == K::EconCashTransfers ||
                 k == K::EconProperties || k == K::EconInventory ||
                 k == K::ShopShops || k == K::ShopWeaponMods || k == K::ShopWorkshops ||
                 k == K::ShopSafehouses || k == K::ShopRealCash ||
                 k == K::MissionEnabled || k == K::MissionSuppressGuest || k == K::MissionInviteOnStart ||
                 k == K::MissionCutsceneRelease || k == K::MissionSaveSync || k == K::MissionFarEntities ||
                 k == K::StoryWheelGuard || k == K::DialogueEnabled || k == K::DialogueSubtitles ||
                 k == K::DialoguePhoneCalls || k == K::DialogueSpeechReplay ||
                 k == K::NetLan || k == K::NetUpnp || k == K::NetIpv6 ||
                 k == K::PreflightWarnSetting || k == K::PreflightExpUnlock || k == K::PreflightExpRamSwitch)
            hints.push_back({tr(L"SWITCH", L"UMSCHALTEN"), L"ENTER"});
        else if (k == K::Upload || k == K::DiagSimLine || k == K::WantedMode || k == K::WantedRadius ||
                 k == K::StreamHideDist || k == K::CommsWaypoint || k == K::RobSplitMode ||
                 k == K::EconPropertyAccess || k == K::ShopGarageCycle || k == K::StorySwitchMode ||
                 k == K::PresenceCycleAct)
            hints.push_back({tr(L"CYCLE", L"WEITER"), L"ENTER"});
        else if (k == K::Host || k == K::Last || k == K::Fly || k == K::HandsUp || k == K::Leave || k == K::Probe ||
                 k == K::DiagSave || k == K::DiagResync || k == K::ChatOpen || k == K::PlacePing || k == K::RobberyClaimLoot || k == K::EconSendCash ||
                 k == K::EconRegisterProp || k == K::EconInviteProp || k == K::EconAcceptInvite ||
                 k == K::EconDeclineInvite || k == K::MissionDeclineInvite || k == K::PresenceDeclineInvite ||
                 k == K::EconSaveGarage || k == K::EconUseSnack || k == K::EconGiveMedkit ||
                 k == K::ShopBuySnack || k == K::ShopBuyAmmo || k == K::ShopBuyArmour ||
                 k == K::ShopRepairVeh || k == K::ShopWashVeh || k == K::ShopToggleSleep ||
                 k == K::ShopGarageSave || k == K::ShopGarageSummon ||
                 k == K::MissionFlyToHost || k == K::MissionSendInvite || k == K::MissionToggleTest ||
                 k == K::PreflightQuickSave || k == K::PreflightBackup || k == K::PreflightConfirm || k == K::PreflightCancel ||
                 k == K::SaveCoopProgress || k == K::DialogueTestLine ||
                 k == K::StoryStageSave || k == K::StoryActivateSave || k == K::StoryRestoreGuard || k == K::StoryCutsceneSkip ||
                 k == K::SpeechTestLine ||
                 k == K::StoryCutsceneToggle || k == K::StoryMarkObjective || k == K::StoryTriggerCheckpoint ||
                 k == K::StoryFlyToObjective || k == K::StoryToggleSolo || k == K::StoryToggleSpectate ||
                 k == K::PresenceToggleAct || k == K::PresenceSendInvite || k == K::PresenceAcceptInvite ||
                 k == K::PresenceRefreshPortal || k == K::PreviewSkyCam || k == K::PreviewTransition ||
                 k == K::SkyCamPostFxApply)
            hints.push_back({tr(L"DO", L"AUSFÜHREN"), L"ENTER"});
    }
    hints.push_back({tr(L"TABS", L"TABS"), L"← →"});
    if (tab_ != 0) hints.push_back({tr(L"BACK", L"ZURÜCK"), L"ESC"});
    else hints.push_back({tr(L"CLOSE", L"SCHLIESSEN"), L"ESC"});
    kit_.footer(g, c, hints, L"LuzLink " + std::wstring(kVersion) + tr(L"  ·  protocol 5", L"  ·  Protokoll 5"), t);
    kit_.endCard(g);
}

// The pill at the top left and the zero-lag live-projected Luz-HUD tag over the partner, while the card is closed.
void Card::paintLuzAccentBar(Gfx& g, float x0, float y0, float x1, float h, float alpha, bool danger) {
    if (alpha <= 0.01f || x1 <= x0 || h <= 0.f) return;
    const auto r = D2D1::RoundedRect(D2D1::RectF(x0, y0, x1, y0 + h), h * 0.5f, h * 0.5f);
    if (danger) {
        g.dc->FillRoundedRectangle(r, kit_.solid(withA(toneColor(Tone::Error), 0.92f * alpha)));
        return;
    }
    if (!luzGrad_) {
        const D2D1_GRADIENT_STOP stops[2] = {
            {0.0f, rgba(kPink)},
            {1.0f, rgba(kAqua)},
        };
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> coll;
        if (SUCCEEDED(g.dc->CreateGradientStopCollection(stops, 2, &coll))) {
            g.dc->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0.f, 0.f}, {1.f, 0.f}), coll.Get(),
                                            &luzGrad_);
        }
    }
    if (luzGrad_) {
        luzGrad_->SetStartPoint({x0, y0});
        luzGrad_->SetEndPoint({x1, y0});
        luzGrad_->SetOpacity(std::clamp(alpha, 0.f, 1.f));
        g.dc->FillRoundedRectangle(r, luzGrad_.Get());
    } else {
        g.dc->FillRoundedRectangle(r, kit_.solid(withA(rgba(kPink), alpha)));
    }
}

void Card::paintHud(Gfx& g, float w, float h, double t, double dt, float alpha) {
    (void)t;
    const float s = kit_.scale();
    const bool motion = kit_.look.motion();
    if (view_->panel && (view_->session || !view_->ghost.empty())) {
        std::wstring line1 = L"LUZLINK", line2;
        if (view_->session) {
            line1 += L"  ·  " + stateText();
            if (view_->state == 2) {
                if (view_->sync.level == SyncLevel::Desync) line1 += L"  ·  DESYNC";
                else if (view_->sync.level == SyncLevel::Drift) line1 += L"  ·  DRIFT";
                line2 = wide(view_->peerName.empty() ? view_->peerLead : view_->peerName);
                if (view_->rttMs > 0) line2 += fmt(L"  ·  %.0f ms", view_->rttMs);
                if (view_->path != PathKind::Unknown) line2 += L"  ·  " + wide(pathName(view_->path, de_));
                if (view_->loss > 0.02f) line2 += fmt(L"  ·  %.0f %%", view_->loss * 100);
                if (view_->netLogOn) line2 += L"  ·  LOG";
                if (view_->simLine > 0) line2 += L"  ·  SIM";
            } else {
                line2 = view_->guest ? target() : tr(L"port ", L"Port ") + std::to_wstring(view_->listenPort);
                if (view_->guest && !view_->meet.returnCode.empty()) line2 += tr(L"  ·  return code in F4", L"  ·  Antwortcode in F4");
                if (view_->netLogOn) line2 += L"  ·  LOG";
                if (view_->simLine > 0) line2 += L"  ·  SIM";
            }
        } else {
            line2 = wide(view_->ghost);
        }
        const Font f1 = heading(18, s), f2 = font(kUi, 21 * s);
        const float pw = std::max(kit_.size(g, line1, f1).width, kit_.size(g, line2, f2).width) + 78 * s;
        const float px = 28 * s, py = 28 * s, ph = 76 * s;
        const auto box = D2D1::RoundedRect(D2D1::RectF(px, py, px + pw, py + ph), 20 * s, 20 * s);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x171427, 0.86f * alpha)));
        g.dc->DrawRoundedRectangle(box, kit_.solid(D2D1::ColorF(0xF5DFFF, 0.22f * alpha)), 1.5f * s);
        D2D1_COLOR_F dot = view_->session ? stateColor() : rgba(kViolet);
        if (view_->session && view_->state == 2 && view_->sync.level != SyncLevel::Ok) dot = syncColor(view_->sync.level);
        g.dc->FillEllipse(D2D1::Ellipse({px + 30 * s, py + ph / 2}, 8 * s, 8 * s), kit_.solid(withA(dot, alpha)));
        kit_.textMid(g, line1, f1, px + 52 * s, py + 26 * s, withA(accent(false), alpha));
        kit_.textMid(g, line2, f2, px + 52 * s, py + 52 * s, white(alpha));
    }

    // Zero-lag overhead partner nameplate: project the partner's live 3D head position directly with GTA VI's
    // current-frame GPU grcViewport matrix on every D2D1 Present frame (0.00 ms script-fiber cost, zero pan lag!).
    bool tagNow = false;
    float tagNormX = view_->tagX;
    float tagNormY = view_->tagY;
    float tagDistM = view_->tagMetres;
    if (view_->tags && !pauseMapHideHud_) {
        if (view_->tagLiveActive) {
            Vec3 liveRoot{};
            float lx = 0.f, ly = 0.f;
            if (projectLivePartnerHead(view_->tagEntityPtr, view_->tagWorldRoot, view_->tagHeadDz, lx, ly, &liveRoot, 0.03f)) {
                tagNow = true;
                tagNormX = lx;
                tagNormY = ly;
                tagDistM = length(liveRoot - view_->localWorldPos);
            } else if (view_->tagShown) {
                // Fallback when viewport probe is inactive (e.g. unsupported build or transition).
                tagNow = true;
            }
        } else if (view_->tagShown) {
            tagNow = true;
        }
    }
    if (tagNow) {
        lastTagX_ = tagNormX;
        lastTagY_ = tagNormY;
        lastTagMetres_ = tagDistM;
    }
    tagAlpha_ = motion ? smoothFadeStep(tagAlpha_, tagNow, static_cast<float>(dt), 0.14f, 0.12f) : (tagNow ? 1.f : 0.f);

    if (view_->tags && tagAlpha_ > 0.005f && !pauseMapHideHud_) {
        const float ta = alpha * easeOut(tagAlpha_);
        const float ds = s * overheadTagScale(lastTagMetres_);
        const bool showVitals = view_->peerVitalsValid;
        const bool showArmour = showVitals && (view_->peerVitals.hasArmourSlot() || view_->peerVitals.hasArmour());
        const bool peerDowned = view_->downedPeerPhase == DownedPhase::Downed ||
                                view_->downedPeerPhase == DownedPhase::BeingRevived;
        const bool peerDead = peerDowned || (showVitals && view_->peerVitals.dead());
        const bool hitFlash = showVitals && (peerDead || view_->peerDamagedAgeMs < 350);

        std::wstring name = wide(view_->peerName.empty() ? view_->peerLead : view_->peerName);
        if (name.empty()) name = tr(L"Partner", L"Mitspieler");
        if (name.size() > 16) name = name.substr(0, 15) + L"…";
        std::wstring dist = fmt(L"%.0f m", lastTagMetres_);
        if (peerDowned) {
            const uint32_t secLeft = (view_->downedPeerBleedMs + 999) / 1000;
            dist += (view_->downedPeerPhase == DownedPhase::BeingRevived)
                        ? tr(L"  ·  REVIVING", L"  ·  WIRD BELEBT")
                        : (tr(L"  ·  DOWN ", L"  ·  AM BODEN ") + std::to_wstring(secLeft) + L" s");
        } else if (peerDead) dist += tr(L"  ·  DOWN", L"  ·  TOT");
        else if (view_->peerPaused) dist += tr(L"  ·  paused", L"  ·  pausiert");
        else if (view_->silentMs > 1500) dist += tr(L"  ·  stutters", L"  ·  hakt");

        const Font fn = heading(19.5f, ds), fd = font(kUi, 16.5f * ds);
        const float nameW = kit_.size(g, name, fn).width;
        const float distW = kit_.size(g, dist, fd).width;
        const float badgeD = 20.f * ds;
        const float minW = showVitals ? 148.f * ds : 112.f * ds;
        const float tw = std::max(minW, badgeD + 10.f * ds + nameW + 12.f * ds + distW + 28.f * ds);
        const float th = (showArmour ? 52.f : showVitals ? 45.f : 34.f) * ds;
        const float cx = lastTagX_ * w;
        // Anchor bottom edge smoothly above the head crown.
        const float cy = lastTagY_ * h - th * 0.5f;
        const float left = cx - tw * 0.5f, top = cy - th * 0.5f;
        const float radius = 12.f * ds;

        const auto box = D2D1::RoundedRect(D2D1::RectF(left, top, left + tw, top + th), radius, radius);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x171427, 0.84f * ta)));
        if (hitFlash) {
            g.dc->FillRoundedRectangle(box, kit_.solid(withA(toneColor(Tone::Error), 0.18f * ta)));
        }
        const D2D1_COLOR_F border = hitFlash ? withA(toneColor(Tone::Error), 0.88f * ta)
                                             : D2D1::ColorF(0xF5DFFF, 0.24f * ta);
        g.dc->DrawRoundedRectangle(box, kit_.solid(border), (hitFlash ? 1.8f : 1.3f) * ds);

        // Signature Luz Pink -> Aqua top hairline accent (matches top-left & top-right Luz HUD).
        paintLuzAccentBar(g, left + 12.f * ds, top + 1.5f * ds, left + tw - 12.f * ds, 2.2f * ds, ta, hitFlash);

        // Compact role badge (J = Jason blue, L = Lucia amber) + crisp name + muted distance.
        const float textY = top + (showVitals ? 18.5f : 17.5f) * ds;
        const float dotX = left + 14.f * ds + badgeD * 0.5f;
        const D2D1_COLOR_F roleC = view_->peerRole == 2 ? D2D1::ColorF(0x4DA3FF)
                                 : view_->peerRole == 1 ? D2D1::ColorF(0xFF9F45)
                                                        : rgba(kViolet);
        g.dc->FillEllipse(D2D1::Ellipse({dotX, textY}, badgeD * 0.5f, badgeD * 0.5f), kit_.solid(withA(roleC, ta)));
        const wchar_t* letter = view_->peerRole == 2 ? L"J" : view_->peerRole == 1 ? L"L" : L"?";
        kit_.textMid(g, letter, heading(13.5f, ds), dotX, textY, D2D1::ColorF(0x171427, ta), 1);

        const float nx = dotX + badgeD * 0.5f + 8.f * ds;
        kit_.textMid(g, name, fn, nx, textY, white(ta));
        kit_.textMid(g, dist, fd, left + tw - 14.f * ds, textY,
                     withA(peerDead ? toneColor(Tone::Error) : muted(), ta), 2);

        if (showVitals) {
            const float bx = left + 14.f * ds, bw = tw - 28.f * ds;
            const float hpH = 4.0f * ds, hpY = top + 33.f * ds;
            const auto hpTrack = D2D1::RoundedRect(D2D1::RectF(bx, hpY, bx + bw, hpY + hpH), hpH * 0.5f, hpH * 0.5f);
            g.dc->FillRoundedRectangle(hpTrack, kit_.solid(white(0.15f * ta)));
            const float hpR = std::clamp(view_->peerVitals.healthRatio(), 0.f, 1.f);
            if (hpR > 0.01f) {
                const auto hpFill = D2D1::RoundedRect(D2D1::RectF(bx, hpY, bx + bw * hpR, hpY + hpH), hpH * 0.5f, hpH * 0.5f);
                g.dc->FillRoundedRectangle(hpFill, kit_.solid(withA(vitalHealthColor(view_->peerVitals), ta)));
            }
            if (showArmour) {
                const float arH = 3.0f * ds, arY = hpY + hpH + 3.2f * ds;
                const auto arTrack = D2D1::RoundedRect(D2D1::RectF(bx, arY, bx + bw, arY + arH), arH * 0.5f, arH * 0.5f);
                g.dc->FillRoundedRectangle(arTrack, kit_.solid(white(0.13f * ta)));
                const float arR = std::clamp(view_->peerVitals.armourRatio(), 0.f, 1.f);
                if (arR > 0.01f) {
                    const auto arFill = D2D1::RoundedRect(D2D1::RectF(bx, arY, bx + bw * arR, arY + arH), arH * 0.5f, arH * 0.5f);
                    g.dc->FillRoundedRectangle(arFill, kit_.solid(withA(rgba(kAqua), ta)));
                }
            }
        }
        // S5.8: revive prompt & 2-second hold bar directly below the downed partner's nametag.
        if (view_->downedPeerNear) {
            const std::wstring line = view_->downedRevivingPeer
                                          ? tr(L"Reviving partner…", L"Mitspieler wird wiederbelebt…")
                                          : tr(L"Hold E  ·  Revive partner", L"E halten  ·  Wiederbeleben");
            const Font fp = font(kUi, 17 * ds);
            const float pw = kit_.size(g, line, fp).width + 32 * ds, ph = 30 * ds, py = top + th + 7 * ds;
            const auto pb = D2D1::RoundedRect(D2D1::RectF(cx - pw / 2, py, cx + pw / 2, py + ph), ph / 2, ph / 2);
            g.dc->FillRoundedRectangle(pb, kit_.solid(D2D1::ColorF(0x171427, 0.88f * ta)));
            const D2D1_COLOR_F edge = view_->downedRevivingPeer ? green() : toneColor(Tone::Error);
            g.dc->DrawRoundedRectangle(pb, kit_.solid(withA(edge, 0.85f * ta)), 1.5f * ds);
            if (view_->downedReviveHold > 0.f) {
                const auto fill = D2D1::RoundedRect(
                    D2D1::RectF(cx - pw / 2, py, cx - pw / 2 + pw * view_->downedReviveHold, py + ph), ph / 2, ph / 2);
                g.dc->FillRoundedRectangle(fill, kit_.solid(withA(green(), 0.42f * ta)));
            }
            kit_.textMid(g, line, fp, cx - pw / 2 + 16 * ds, py + ph / 2, white(ta));
        } else if ((view_->swapAsked || view_->swapPeerAsked ||
                    (view_->swapNear && (!view_->intCfg.enabled || view_->intCfg.keepPillFallback)))) {
            static const wchar_t* const n[] = {L"?", L"Lucia", L"Jason"};
            std::wstring line;
            if (view_->swapAsked)
                line = tr(L"Waiting for ", L"Wartet auf ") + n[view_->peerRole % 3] + L"  ·  " +
                       std::to_wstring((view_->swapLeftMs + 999) / 1000) + L" s" + (view_->swapNear ? tr(L"  ·  hold T: take back", L"  ·  T halten: zurück") : L"");
            else if (view_->swapPeerAsked)
                line = std::wstring(n[view_->peerRole % 3]) + tr(L" wants to swap  ·  hold T", L" will tauschen  ·  T halten");
            else
                line = tr(L"Hold T  ·  swap leads", L"T halten  ·  Charakter tauschen");
            const Font fp = font(kUi, 17 * ds);
            const float pw = kit_.size(g, line, fp).width + 32 * ds, ph = 30 * ds, py = top + th + 7 * ds;
            const auto pb = D2D1::RoundedRect(D2D1::RectF(cx - pw / 2, py, cx + pw / 2, py + ph), ph / 2, ph / 2);
            g.dc->FillRoundedRectangle(pb, kit_.solid(D2D1::ColorF(0x171427, 0.84f * ta)));
            const D2D1_COLOR_F edge = view_->swapPeerAsked ? amber() : rgba(kAqua);
            g.dc->DrawRoundedRectangle(pb, kit_.solid(withA(edge, 0.65f * ta)), 1.4f * ds);
            if (view_->swapHold > 0) {
                const auto fill = D2D1::RoundedRect(D2D1::RectF(cx - pw / 2, py, cx - pw / 2 + pw * view_->swapHold, py + ph), ph / 2, ph / 2);
                g.dc->FillRoundedRectangle(fill, kit_.solid(withA(edge, 0.35f * ta)));
            }
            kit_.textMid(g, line, fp, cx - pw / 2 + 16 * ds, py + ph / 2, white(ta));
        }
    }
    // S5.8: Local downed banner (bottom-centre) with bleedout countdown and Give-Up hold bar.
    if (view_->downedLocalPhase == DownedPhase::Downed || view_->downedLocalPhase == DownedPhase::BeingRevived) {
        const bool reviving = view_->downedLocalPhase == DownedPhase::BeingRevived;
        const uint32_t secLeft = (view_->downedLocalBleedMs + 999) / 1000;
        const std::wstring line =
            reviving ? tr(L"BEING REVIVED BY PARTNER…", L"WIRD VOM MITSPIELER WIEDERBELEBT…")
                     : (tr(L"DOWNED  ·  ", L"AM BODEN  ·  ") + std::to_wstring(secLeft) +
                        tr(L" s  ·  Hold Backspace to give up", L" s  ·  Rücktaste halten zum Aufgeben"));
        const Font fp = heading(20, s);
        const float pw = kit_.size(g, line, fp).width + 44 * s, ph = 42 * s;
        const float bx = w / 2 - pw / 2, by = h - 110 * s;
        const auto pb = D2D1::RoundedRect(D2D1::RectF(bx, by, bx + pw, by + ph), ph / 2, ph / 2);
        g.dc->FillRoundedRectangle(pb, kit_.solid(D2D1::ColorF(0x171427, 0.88f * alpha)));
        const D2D1_COLOR_F edge = reviving ? green() : toneColor(Tone::Error);
        g.dc->DrawRoundedRectangle(pb, kit_.solid(withA(edge, 0.90f * alpha)), 2.f * s);
        if (!reviving && view_->downedGiveUpHold > 0.f) {
            const auto fill = D2D1::RoundedRect(D2D1::RectF(bx, by, bx + pw * view_->downedGiveUpHold, by + ph),
                                                ph / 2, ph / 2);
            g.dc->FillRoundedRectangle(fill, kit_.solid(withA(toneColor(Tone::Error), 0.42f * alpha)));
        }
        kit_.textMid(g, line, fp, bx + 22 * s, by + ph / 2, white(alpha));
    } else if (view_->session && view_->state == 2) {
        // S8.7 cinema curtain, S8.9 spectator mode, S8.8 mission objective or S8.4* companion cue banner.
        std::wstring banner;
        D2D1_COLOR_F edge = rgba(kAqua);
        const auto& sc = view_->storyCoopStats;
        if (view_->storyCoopCurtain || sc.cutsceneMode == CutscenePlaybackMode::GuestCurtain) {
            const uint32_t sec = sc.cutsceneElapsedMs / 1000;
            banner = tr(L"HOST CUTSCENE  ·  ", L"ZWISCHENSEQUENZ BEIM HOST  ·  ") + std::to_wstring(sec) + L" s" +
                     (sc.peerSkipVote ? tr(L"  ·  Partner wants to skip (F4)", L"  ·  Partner will überspringen (F4)")
                                      : tr(L"  ·  F4: Vote skip", L"  ·  F4: Überspringen"));
            edge = amber();
        } else if (sc.spectating) {
            banner = tr(L"SPECTATING HOST CAMERA (S8.9)  ·  F4: Switch to free-roam",
                        L"ZUSCHAU-KAMERA AUF HOST (S8.9)  ·  F4: Zurück in den Freigang");
            edge = amber();
        } else if (view_->guest && sc.objectiveCount > 0 && !sc.objectiveText.empty()) {
            banner = tr(L"OBJECTIVE  ·  ", L"MISSIONSZIEL  ·  ") + wide(sc.objectiveText);
            edge = amber();
        } else if (view_->guest && sc.companionHintActive && !sc.companionText.empty()) {
            banner = tr(L"COMPANION  ·  ", L"BEGLEITER  ·  ") + wide(sc.companionText);
            edge = rgba(kAqua);
        }
        if (!banner.empty()) {
            const Font fp = heading(18, s);
            const float pw = kit_.size(g, banner, fp).width + 40 * s, ph = 38 * s;
            const float bx = w / 2 - pw / 2, by = h - 108 * s;
            const auto pb = D2D1::RoundedRect(D2D1::RectF(bx, by, bx + pw, by + ph), ph / 2, ph / 2);
            g.dc->FillRoundedRectangle(pb, kit_.solid(D2D1::ColorF(0x171427, 0.86f * alpha)));
            g.dc->DrawRoundedRectangle(pb, kit_.solid(withA(edge, 0.85f * alpha)), 1.75f * s);
            kit_.textMid(g, banner, fp, bx + 20 * s, by + ph / 2, white(alpha));
        }
    }
    // S8.6: Top-center "Partner on phone" pill & bottom-center dark-glass subtitle bar (render thread only).
    if (view_->session && view_->state == 2 && view_->dlgEnabled) {
        if (view_->dlgPhoneCalls && view_->dlgPeerPhone.active) {
            const std::wstring who =
                wide(view_->dlgPeerPhone.caller.empty() ? std::string("Partner") : view_->dlgPeerPhone.caller);
            const std::wstring badge = who + tr(L" is on the phone", L" telefoniert");
            const Font fp = font(kUi, 18 * s);
            const float pw = kit_.size(g, badge, fp).width + 52 * s, ph = 34 * s;
            const float bx = w / 2 - pw / 2, by = 28 * s;
            const auto pb = D2D1::RoundedRect(D2D1::RectF(bx, by, bx + pw, by + ph), ph / 2, ph / 2);
            g.dc->FillRoundedRectangle(pb, kit_.solid(D2D1::ColorF(0x171427, 0.84f * alpha)));
            g.dc->DrawRoundedRectangle(pb, kit_.solid(withA(green(), 0.75f * alpha)), 1.5f * s);
            g.dc->FillEllipse(D2D1::Ellipse({bx + 20 * s, by + ph / 2}, 5.5f * s, 5.5f * s),
                              kit_.solid(withA(green(), alpha)));
            kit_.textMid(g, badge, fp, bx + 34 * s, by + ph / 2, white(alpha));
        }
        if (view_->dlgSubtitles && view_->dlgSubtitle.active && !view_->dlgSubtitle.text.empty()) {
            const std::wstring speaker =
                wide(view_->dlgSubtitle.speaker.empty() ? std::string("Partner") : view_->dlgSubtitle.speaker) + L": ";
            const std::wstring text = wide(view_->dlgSubtitle.text);
            const Font fs = heading(19, s), ft = font(kUi, 20 * s);
            const float sw = kit_.size(g, speaker, fs).width;
            const float tw = kit_.size(g, text, ft).width;
            const float maxW = w * 0.78f;
            const float pw = std::min(maxW, sw + tw + 44 * s);
            const float ph = 42 * s;
            const float bx = w / 2 - pw / 2, by = h - 56 * s;
            const auto pb = D2D1::RoundedRect(D2D1::RectF(bx, by, bx + pw, by + ph), 14 * s, 14 * s);
            g.dc->FillRoundedRectangle(pb, kit_.solid(D2D1::ColorF(0x121020, 0.88f * alpha)));
            g.dc->DrawRoundedRectangle(pb, kit_.solid(withA(rgba(kAqua), 0.55f * alpha)), 1.5f * s);
            kit_.textMid(g, speaker, fs, bx + 22 * s, by + ph / 2, withA(accent(false), alpha));
            kit_.textMid(g, text, ft, bx + 22 * s + sw, by + ph / 2, white(alpha));
        }
    }
    // S14.1: Luz-HUD Bottom-Right interaction menu.
    // When native GTA VI TALK/TAUNT text+function replacement is active on foot, keep the Luz overlay hidden
    // (100% native GTA VI menu!). In a shared vehicle, keep the slim 1-line Luz pill; in Anchor mode, show Luz-HUD.
    const bool hideForNative = view_->intFrame.nativeMenuReplaced && !view_->intFrame.compactVehicleBar;
    const bool wantIntMenu = view_->intFrame.visible && view_->intCfg.enabled && !hideForNative &&
                             view_->intCfg.style != InteractionStyle::Native && !view_->intFrame.slots.empty();
    if (wantIntMenu) lastIntFrame_ = view_->intFrame;
    intMenuAmt_ = motion ? smoothFadeStep(intMenuAmt_, wantIntMenu, static_cast<float>(dt), 0.17f, 0.14f)
                         : (wantIntMenu ? 1.f : 0.f);
    if (intMenuAmt_ > 0.005f && !lastIntFrame_.slots.empty()) {
        const float eased = easeOut(intMenuAmt_);
        paintInteractionAnchor(g, w, h, alpha * eased, 1.f - eased, lastIntFrame_);
    } else if (view_->session && view_->state == 2 && view_->intFrame.holdingHands && !view_->intFrame.visible) {
        // S14 V2: Subtle bottom-right Hold-Hands active pill when walking hand-in-hand without aiming.
        const float s = kit_.scale();
        const bool pad = (view_->intFrame.inputKind == InputKind::Controller);
        const std::wstring txt =
            de_ ? (pad ? L"Hände halten  ·  LT zum Loslassen" : L"Hände halten  ·  RMB zum Loslassen")
                : (pad ? L"Holding hands  ·  LT to let go" : L"Holding hands  ·  RMB to let go");
        const Font fp = font(kUi, 17.5f * s);
        const float pw = kit_.size(g, txt, fp).width + 40.f * s;
        const float ph = 34.f * s;
        const float rx = w - 42.f * s;
        const float by = h - 40.f * s;
        const auto pill = D2D1::RoundedRect(D2D1::RectF(rx - pw, by - ph, rx, by), ph * 0.5f, ph * 0.5f);
        g.dc->FillRoundedRectangle(pill, kit_.solid(D2D1::ColorF(0x171427, 0.84f * alpha)));
        g.dc->DrawRoundedRectangle(pill, kit_.solid(withA(rgba(kPink), 0.72f * alpha)), 1.4f * s);
        g.dc->FillEllipse(D2D1::Ellipse({rx - pw + 18.f * s, by - ph * 0.5f}, 4.5f * s, 4.5f * s),
                          kit_.solid(withA(rgba(kPink), alpha)));
        kit_.textMid(g, txt, fp, rx - pw + 30.f * s, by - ph * 0.5f, white(0.95f * alpha));
    }
}

void Card::paintInteractionAnchor(Gfx& g, float w, float h, float alpha, float slideAmt, const InteractionFrame& fr) {
    if (fr.slots.empty() || alpha <= 0.01f) return;
    const float s = kit_.scale();
    const bool pad = (fr.inputKind == InputKind::Controller);
    const D2D1_COLOR_F roleC = view_->peerRole == 2 ? D2D1::ColorF(0x4DA3FF)
                             : view_->peerRole == 1 ? D2D1::ColorF(0xFF9F45)
                                                    : rgba(kViolet);
    const wchar_t* roleLetter = view_->peerRole == 2 ? L"J" : view_->peerRole == 1 ? L"L" : L"?";

    // Case A: Ultra-slim 1-line Luz-HUD pill when both players share a vehicle (never crowds the screen!).
    if (fr.compactVehicleBar) {
        const Font fKey = heading(13.5f, s);
        const Font fLbl = font(kUi, 17.5f * s);
        struct PillPart {
            std::wstring key;
            std::wstring lbl;
            float prog = 0.f;
            bool enabled = true;
            float keyW = 0.f, lblW = 0.f;
        };
        std::vector<PillPart> parts;
        float contentW = 34.f * s;  // role dot + left padding
        for (const auto& sl : fr.slots) {
            if (!sl.enabled && parts.size() >= 2) continue;
            PillPart pt;
            pt.key = wide(pad ? sl.keyPad : sl.keyKb);
            if (sl.action == InteractionAction::DriverSwap)
                pt.lbl = de_ ? L"Fahrersitz (halten)" : L"Swap driver (hold)";
            else if (sl.action == InteractionAction::ToggleVehLock)
                pt.lbl = de_ ? L"Türen" : L"Doors";
            else if (sl.action == InteractionAction::VehHazardPing)
                pt.lbl = de_ ? L"Ping" : L"Ping";
            else
                pt.lbl = wide(de_ ? sl.labelDe : sl.labelEn);
            pt.prog = sl.holdProgress;
            pt.enabled = sl.enabled;
            pt.keyW = std::max(24.f * s, kit_.size(g, pt.key, fKey).width + 12.f * s);
            pt.lblW = kit_.size(g, pt.lbl, fLbl).width;
            if (!parts.empty()) contentW += 18.f * s;  // subtle separator gap
            contentW += pt.keyW + 7.f * s + pt.lblW;
            parts.push_back(std::move(pt));
        }
        const float pillW = contentW + 18.f * s;
        const float pillH = 38.f * s;
        const float rightX = w - 40.f * s;
        const float bottomY = h - 38.f * s + slideAmt * 10.f * s;
        const float left = rightX - pillW, top = bottomY - pillH;
        const float cy = top + pillH * 0.5f;

        const auto box = D2D1::RoundedRect(D2D1::RectF(left, top, rightX, bottomY), 14.f * s, 14.f * s);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x171427, 0.86f * alpha)));
        g.dc->DrawRoundedRectangle(box, kit_.solid(D2D1::ColorF(0xF5DFFF, 0.24f * alpha)), 1.4f * s);
        paintLuzAccentBar(g, left + 14.f * s, top + 1.5f * s, rightX - 14.f * s, 2.2f * s, alpha);

        // Role circle badge on left
        g.dc->FillEllipse(D2D1::Ellipse({left + 21.f * s, cy}, 9.5f * s, 9.5f * s), kit_.solid(withA(roleC, alpha)));
        kit_.textMid(g, roleLetter, heading(13.f, s), left + 21.f * s, cy, D2D1::ColorF(0x171427, alpha), 1);

        float x = left + 38.f * s;
        for (size_t i = 0; i < parts.size(); ++i) {
            const auto& pt = parts[i];
            const float pa = pt.enabled ? alpha : alpha * 0.42f;
            if (i > 0) {
                g.dc->FillEllipse(D2D1::Ellipse({x - 9.f * s, cy}, 2.0f * s, 2.0f * s), kit_.solid(white(0.32f * alpha)));
            }
            const auto kp = D2D1::RoundedRect(D2D1::RectF(x, cy - 11.f * s, x + pt.keyW, cy + 11.f * s), 6.f * s, 6.f * s);
            g.dc->FillRoundedRectangle(kp, kit_.solid(D2D1::ColorF(0x0E0C1D, 0.92f * pa)));
            if (pt.prog > 0.01f) {
                const auto kf = D2D1::RoundedRect(D2D1::RectF(x, cy - 11.f * s, x + pt.keyW * pt.prog, cy + 11.f * s), 6.f * s, 6.f * s);
                g.dc->FillRoundedRectangle(kf, kit_.solid(withA(rgba(kAqua), 0.48f * alpha)));
            }
            g.dc->DrawRoundedRectangle(kp, kit_.solid(withA(pt.prog > 0.01f ? rgba(kAqua) : white(), (pt.prog > 0.01f ? 0.90f : 0.45f) * pa)), 1.2f * s);
            kit_.textMid(g, pt.key, fKey, x + pt.keyW * 0.5f, cy, white(pa), 1);
            x += pt.keyW + 7.f * s;
            kit_.textMid(g, pt.lbl, fLbl, x, cy, white(pa));
            x += pt.lblW + 18.f * s;
        }
        return;
    }

    // Case B: Full target-focus Luz-HUD card (replaces vanilla TALK/TAUNT cleanly above JASON (LT/RMB)).
    const bool danger = (fr.context == InteractionContext::PedDowned);
    const float rightX = w - 44.f * s;
    // When vanilla TALK/TAUNT were suppressed (or not active), sit flush above GTA VI's JASON anchor;
    // if vanilla prompts somehow remain visible, automatically clear above them with zero overlap.
    const float baseBottomY = (fr.nativeFocus && !fr.vanillaPromptsSuppressed) ? (h - 236.f * s) : (h - 104.f * s);
    const float panelBottom = baseBottomY + slideAmt * 12.f * s;
    const float rowH = 38.f * s;
    const float rowGap = 5.f * s;
    const float badgeR = 13.5f * s;
    const float headerH = 38.f * s;
    const Font fLabel = font(kUi, 19.f * s);
    const Font fKey = heading(14.5f, s);
    const Font fTitle = heading(17.5f, s);

    std::wstring title = wide(fr.targetTitle);
    const std::string& sub = de_ ? fr.subtitleDe : fr.subtitleEn;
    if (!sub.empty()) title += L"  ·  " + wide(sub);
    if (fr.pageCount > 1) {
        title += L"  (" + std::to_wstring(fr.page + 1) + L"/" + std::to_wstring(fr.pageCount) + L")";
    }
    const std::wstring focusBadge = pad ? L"LT" : (fr.nativeFocus ? L"RMB" : L"KOOP");
    const float headerW = 34.f * s + kit_.size(g, title, fTitle).width + 64.f * s;

    float maxRowW = std::max(headerW, 256.f * s);
    for (const auto& sl : fr.slots) {
        const std::wstring lbl = wide(de_ ? sl.labelDe : sl.labelEn);
        const float lw = kit_.size(g, lbl, fLabel).width + 72.f * s;
        if (lw > maxRowW) maxRowW = lw;
    }

    const float totalRowsH = static_cast<float>(fr.slots.size()) * rowH +
                             static_cast<float>(fr.slots.size() > 0 ? fr.slots.size() - 1 : 0) * rowGap;
    const float panelW = maxRowW + 28.f * s;
    const float panelLeft = rightX - panelW;
    const float panelH = headerH + 10.f * s + totalRowsH + 14.f * s;
    const float panelTop = panelBottom - panelH;

    // Signature Luz HUD dark-indigo glass card + subtle lavender rim + Pink -> Aqua gradient top accent bar.
    const auto bg = D2D1::RoundedRect(D2D1::RectF(panelLeft, panelTop, rightX, panelBottom), 16.f * s, 16.f * s);
    g.dc->FillRoundedRectangle(bg, kit_.solid(D2D1::ColorF(0x171427, 0.88f * alpha)));
    if (danger) {
        g.dc->FillRoundedRectangle(bg, kit_.solid(withA(toneColor(Tone::Error), 0.10f * alpha)));
    }
    g.dc->DrawRoundedRectangle(bg, kit_.solid(danger ? withA(toneColor(Tone::Error), 0.78f * alpha)
                                                     : D2D1::ColorF(0xF5DFFF, 0.24f * alpha)),
                               1.5f * s);
    paintLuzAccentBar(g, panelLeft + 16.f * s, panelTop + 2.f * s, rightX - 16.f * s, 2.8f * s, alpha, danger);

    // Header row: role badge + target name/page + crisp KOOP/LT/RMB badge.
    const float hcy = panelTop + 4.f * s + headerH * 0.5f;
    g.dc->FillEllipse(D2D1::Ellipse({panelLeft + 24.f * s, hcy}, 10.5f * s, 10.5f * s), kit_.solid(withA(roleC, alpha)));
    kit_.textMid(g, roleLetter, heading(14.f, s), panelLeft + 24.f * s, hcy, D2D1::ColorF(0x171427, alpha), 1);
    kit_.textMid(g, title, fTitle, panelLeft + 42.f * s, hcy, white(0.95f * alpha));

    const auto fpill = D2D1::RoundedRect(D2D1::RectF(rightX - 54.f * s, hcy - 10.5f * s, rightX - 14.f * s, hcy + 10.5f * s),
                                         6.f * s, 6.f * s);
    g.dc->FillRoundedRectangle(fpill, kit_.solid(withA(danger ? toneColor(Tone::Error) : rgba(kAqua), 0.20f * alpha)));
    g.dc->DrawRoundedRectangle(fpill, kit_.solid(withA(danger ? toneColor(Tone::Error) : rgba(kAqua), 0.62f * alpha)), 1.1f * s);
    kit_.textMid(g, focusBadge, heading(11.5f, s), rightX - 34.f * s, hcy, white(alpha), 1);

    const float dividerY = panelTop + headerH + 4.f * s;
    g.dc->DrawLine({panelLeft + 14.f * s, dividerY}, {rightX - 14.f * s, dividerY},
                   kit_.solid(D2D1::ColorF(0xF5DFFF, 0.14f * alpha)), 1.0f * s);

    // Action slots cleanly stacked below the header.
    const float rowsTopY = dividerY + 8.f * s;
    for (size_t i = 0; i < fr.slots.size(); ++i) {
        const auto& sl = fr.slots[i];
        const float ry = rowsTopY + static_cast<float>(i) * (rowH + rowGap);
        const float cy = ry + rowH * 0.5f;
        const float bx = rightX - 16.f * s - badgeR;
        const float textAlpha = sl.enabled ? alpha : alpha * 0.40f;

        if (sl.highlight || sl.holdProgress > 0.01f) {
            const auto hi = D2D1::RoundedRect(D2D1::RectF(panelLeft + 10.f * s, ry + 1.f * s, rightX - 10.f * s, ry + rowH - 1.f * s),
                                              10.f * s, 10.f * s);
            const D2D1_COLOR_F hiCol = sl.action == InteractionAction::RevivePartner ? green() : rgba(kAqua);
            g.dc->FillRoundedRectangle(hi, kit_.solid(withA(hiCol, (sl.holdProgress > 0.01f ? 0.22f : 0.11f) * alpha)));
        }

        const std::wstring lbl = wide(de_ ? sl.labelDe : sl.labelEn);
        kit_.textMid(g, lbl, fLabel, bx - badgeR - 14.f * s, cy, white(textAlpha), 2);

        const std::string& keyTxt = pad ? sl.keyPad : sl.keyKb;
        D2D1_COLOR_F ringCol = D2D1::ColorF(0xF5DFFF, 0.55f * textAlpha);
        if (pad) {
            if (keyTxt == "A") ringCol = D2D1::ColorF(0.32f, 0.86f, 0.44f, textAlpha);
            else if (keyTxt == "X") ringCol = D2D1::ColorF(0.28f, 0.64f, 0.98f, textAlpha);
            else if (keyTxt == "Y") ringCol = D2D1::ColorF(0.98f, 0.80f, 0.24f, textAlpha);
            else if (keyTxt == "B") ringCol = D2D1::ColorF(0.95f, 0.34f, 0.34f, textAlpha);
        } else if (sl.holdProgress > 0.01f) {
            ringCol = withA(sl.action == InteractionAction::RevivePartner ? green() : rgba(kAqua), alpha);
        }

        const bool wideBadge = keyTxt.size() >= 2;
        if (wideBadge) {
            const float bw = (keyTxt.size() >= 3 ? 38.f : 32.f) * s;
            const auto pill = D2D1::RoundedRect(D2D1::RectF(bx - bw * 0.5f, cy - badgeR * 0.82f, bx + bw * 0.5f, cy + badgeR * 0.82f),
                                                8.f * s, 8.f * s);
            g.dc->FillRoundedRectangle(pill, kit_.solid(D2D1::ColorF(0x0E0C1D, 0.92f * textAlpha)));
            g.dc->DrawRoundedRectangle(pill, kit_.solid(ringCol), 1.5f * s);
        } else {
            const auto ell = D2D1::Ellipse({bx, cy}, badgeR, badgeR);
            g.dc->FillEllipse(ell, kit_.solid(D2D1::ColorF(0x0E0C1D, 0.92f * textAlpha)));
            g.dc->DrawEllipse(ell, kit_.solid(ringCol), 1.5f * s);
        }

        // Smooth 24-segment glowing circular hold-progress ring while holding T/E/Y/X.
        if (sl.isHold && sl.holdProgress > 0.01f) {
            const int segs = 24;
            const int lit = std::clamp(static_cast<int>(std::ceil(sl.holdProgress * static_cast<float>(segs))), 1, segs);
            const float pr = badgeR + 3.2f * s;
            const D2D1_COLOR_F progCol = sl.action == InteractionAction::RevivePartner ? green() : rgba(kAqua);
            auto* pBrush = kit_.solid(withA(progCol, alpha));
            for (int k = 0; k < lit; ++k) {
                const float a0 = -1.5707963f + (6.2831853f * static_cast<float>(k) / static_cast<float>(segs));
                const float a1 = -1.5707963f + (6.2831853f * static_cast<float>(k + 1) / static_cast<float>(segs));
                g.dc->DrawLine({bx + std::cos(a0) * pr, cy + std::sin(a0) * pr},
                               {bx + std::cos(a1) * pr, cy + std::sin(a1) * pr}, pBrush, 2.8f * s);
            }
        }
        kit_.textMid(g, wide(keyTxt), fKey, bx, cy, white(textAlpha), 1);
    }
}

// S11.2/S11.3: Full-screen SkyCam switch filter, 3-hop flash & smooth alpha/fade transition veils.
// Runs purely on luzui's D2D1 render thread using the immutable View snapshot (0 game calls, 0 ms script-fiber cost).
void Card::paintPresentation(Gfx& g, float w, float h) {
    const auto& ov = view_->presOverlay;
    if (!ov.anyActive() || w <= 0.f || h <= 0.f) return;
    const D2D1_RECT_F full = D2D1::RectF(0.f, 0.f, w, h);

    // S11.2: SkyCam Vice-City switch colour wash (cool aqua-indigo aloft -> warm peach-gold on descent).
    if (ov.skyTintAlpha > 0.002f) {
        const float warm = std::clamp(ov.skyWarmth, 0.f, 1.f);
        const float r = (0.07f * (1.f - warm)) + (0.28f * warm);
        const float gr = (0.17f * (1.f - warm)) + (0.16f * warm);
        const float b = (0.29f * (1.f - warm)) + (0.12f * warm);
        g.dc->FillRectangle(full, kit_.solid(D2D1::ColorF(r, gr, b, std::clamp(ov.skyTintAlpha, 0.f, 0.45f))));
    }

    // S11.2: Soft multi-band cinematic vignette framing the aerial switch camera.
    if (ov.skyVignetteAlpha > 0.002f) {
        const float baseA = std::clamp(ov.skyVignetteAlpha, 0.f, 0.65f);
        const float bands[3] = {0.14f, 0.08f, 0.04f};
        const float alphas[3] = {baseA * 0.22f, baseA * 0.34f, baseA * 0.48f};
        for (int i = 0; i < 3; ++i) {
            const float bh = h * bands[i];
            const float bw = w * (bands[i] * 0.85f);
            auto* brush = kit_.solid(D2D1::ColorF(0.03f, 0.04f, 0.08f, alphas[i]));
            g.dc->FillRectangle(D2D1::RectF(0.f, 0.f, w, bh), brush);
            g.dc->FillRectangle(D2D1::RectF(0.f, h - bh, w, h), brush);
            g.dc->FillRectangle(D2D1::RectF(0.f, bh, bw, h - bh), brush);
            g.dc->FillRectangle(D2D1::RectF(w - bw, bh, w, h - bh), brush);
        }
    }

    // S11.2: Crisp hop-transition switch flash pulse (decays smoothly over 200 ms).
    if (ov.skyFlashAlpha > 0.002f) {
        const float a = std::clamp(ov.skyFlashAlpha, 0.f, 0.45f);
        g.dc->FillRectangle(full, kit_.solid(D2D1::ColorF(0.84f, 0.96f, 1.0f, a)));
    }

    // S11.3: Smooth screen transition veils (Revive, Checkpoint, Disconnect, BodyRestore).
    if (ov.fadeAlpha > 0.002f && ov.fadeKind != FadeKind::None) {
        const float a = std::clamp(ov.fadeAlpha, 0.f, 0.95f);
        if (ov.fadeKind == FadeKind::Checkpoint) {
            g.dc->FillRectangle(full, kit_.solid(D2D1::ColorF(0.03f, 0.03f, 0.06f, a)));
        } else if (ov.fadeKind == FadeKind::Revive) {
            // Subtle warm emerald-gold recovery glow around edges — never blinds the player in combat.
            g.dc->FillRectangle(full, kit_.solid(D2D1::ColorF(0.10f, 0.34f, 0.24f, a * 0.38f)));
            const float rim = std::min(w, h) * 0.055f;
            auto* edgeBrush = kit_.solid(D2D1::ColorF(0.24f, 0.88f, 0.58f, a * 0.65f));
            g.dc->FillRectangle(D2D1::RectF(0.f, 0.f, w, rim), edgeBrush);
            g.dc->FillRectangle(D2D1::RectF(0.f, h - rim, w, h), edgeBrush);
            g.dc->FillRectangle(D2D1::RectF(0.f, rim, rim, h - rim), edgeBrush);
            g.dc->FillRectangle(D2D1::RectF(w - rim, rim, w, h - rim), edgeBrush);
        } else if (ov.fadeKind == FadeKind::Disconnect) {
            g.dc->FillRectangle(full, kit_.solid(D2D1::ColorF(0.08f, 0.10f, 0.17f, a)));
        } else if (ov.fadeKind == FadeKind::BodyRestore) {
            g.dc->FillRectangle(full, kit_.solid(D2D1::ColorF(0.12f, 0.09f, 0.18f, a)));
        }
    }
}

}  // namespace luzlink
