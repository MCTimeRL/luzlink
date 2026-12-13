#include "card.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "luzlink/simnet.h"
#include "ui/feed.h"
#include "ui/style.h"

namespace luzlink {

using namespace luz::ui;

namespace {

constexpr wchar_t kVersion[] = L"0.12.0";

unsigned long long writeTime(const std::wstring& file) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &d)) return 0;
    return (static_cast<unsigned long long>(d.ftLastWriteTime.dwHighDateTime) << 32) | d.ftLastWriteTime.dwLowDateTime;
}

std::string clipboardText() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* w = static_cast<const wchar_t*>(GlobalLock(h))) {
            for (; *w && out.size() < 64; w++)
                if (*w > 32 && *w < 127) out.push_back(static_cast<char>(*w));
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

bool copyText(const std::string& s) {
    if (!OpenClipboard(nullptr)) return false;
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
           c == L':' || c == L'-' || c == L'_' || c == L' ';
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
    de_ = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
}

void Card::toggle() {
    want_ = !want_;
    bridge_->open = want_.load();
    wake();
}

void Card::key(uint32_t vk, wchar_t ch, bool ctrl) {
    std::lock_guard<std::mutex> l(keysLock_);
    if (keys_.size() < 64) keys_.push_back({vk, ch, ctrl});
}

bool Card::active() { return want_ || amount_ > 0 || hud_ || hudShown_ > 0; }

// ---- Rows -------------------------------------------------------------------------------------------------------

std::vector<Card::Row> Card::rows() const {
    std::vector<Row> r;
    const bool connected = view_.state == 2;
    auto add = [&](K k, std::wstring label, std::wstring help) { r.push_back({k, std::move(label), std::move(help)}); };
    if (tab_ == 0) {
        add(K::Header, tr(L"Session", L"Sitzung"), L"");
        if (!view_.session) {
            add(K::Host, tr(L"Host a session", L"Sitzung hosten"),
                tr(L"Opens your game to one other player. Give them one of your addresses below; they join it from "
                   L"their F4.",
                   L"Öffnet dein Spiel für einen Mitspieler. Gib ihm eine deiner Adressen unten; er tritt über sein F4 "
                   L"bei."));
            add(K::Join, tr(L"Join", L"Beitreten"),
                tr(L"Type or paste (Ctrl+V) the host's address, then Enter. \"100.64.1.2\", \"100.64.1.2:27320\" and "
                   L"\"100.64.1.2 27320\" all work. The camera flies up over the city and lands you beside the host.",
                   L"Adresse des Hosts tippen oder einfügen (Strg+V), dann Enter. „100.64.1.2“, „100.64.1.2:27320“ und "
                   L"„100.64.1.2 27320“ gehen alle. Die Kamera fliegt über die Stadt und setzt dich neben den Host."));
            if (!view_.lastJoined.empty())
                add(K::Last, tr(L"Join again", L"Erneut beitreten"),
                    tr(L"The host you joined last time.", L"Der Host, bei dem du zuletzt warst."));
            if (view_.bodyTransformed || view_.bodyPhase >= 3) {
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
        } else {
            add(K::Status, tr(L"State", L"Zustand"), L"");
            if (connected) {
                add(K::Fly, tr(L"Fly to ", L"Fliege zu ") + wide(view_.peerName.empty() ? view_.peerLead : view_.peerName),
                    tr(L"Up over the city and down beside your partner, as when joining.",
                       L"Über die Stadt und neben deinem Mitspieler wieder herunter, wie beim Beitreten."));
                add(K::Vitals, tr(L"Partner vitals", L"Partner-Vitalwerte"),
                    tr(L"Your partner's health, body-part armour and stamina (1 Hz heartbeat, instant on damage, death "
                       L"and armour break). Their puppet stays invincible locally so hits never deduct health twice.",
                       L"Leben, Rüstung (GTA-VI-Körperzonen) und Ausdauer deines Mitspielers (1 Hz + sofort bei "
                       L"Schaden, Tod und Rüstungsbruch). Die Puppe bleibt lokal unverwundbar."));
                add(K::HandsUp,
                    view_.myHandsUp ? tr(L"Lower hands", L"Hände runter") : tr(L"Hands up (3 s)", L"Hände hoch (3 s)"),
                    tr(L"Raises your hands on foot for 3 seconds (or lowers them early). Works with controller here or "
                       L"with Shift+F11 on keyboard. Phone, sitting and world interactions sync automatically.",
                       L"Hebt zu Fuß für 3 Sekunden die Hände (oder nimmt sie früher wieder herunter). Geht hier auch "
                       L"mit Controller oder per Umschalt+F11. Telefon, Sitzen und Weltinteraktionen laufen automatisch."));
            }
            if (connected && view_.myRole) {
                add(K::Roles, tr(L"Leads", L"Figuren"),
                    tr(L"The host keeps the lead they play; the guest becomes the other. During the session nobody "
                       L"switches alone: LuzLink puts you back.",
                       L"Der Host behält seine Figur, der Gast wird die andere. Während der Sitzung wechselt niemand "
                       L"allein: LuzLink setzt dich zurück."));
                add(K::Swap, view_.swapAsked ? tr(L"Take the swap back", L"Tausch zurücknehmen") : tr(L"Swap leads", L"Charakter tauschen"),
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
        if (!view_.session || !view_.guest) {
            add(K::Header, tr(L"Your addresses", L"Deine Adressen"), L"");
            for (const auto& a : view_.addresses) {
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
            if (view_.addresses.empty()) add(K::Header, tr(L"No network found", L"Kein Netz gefunden"), L"");
        }
    } else if (tab_ == 1) {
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
        if (!view_.checks.empty()) {
            add(K::Header, tr(L"Compatibility", L"Kompatibilität"), L"");
            static const wchar_t* const labels[][2] = {{L"Game build", L"Spiel-Build"},
                                                      {L"LuzLink", L"LuzLink"},
                                                      {L"LuzHook", L"LuzHook"},
                                                      {L"Leads", L"Figuren"},
                                                      {L"Mods", L"Mods"}};
            static const wchar_t* const helps[][2] = {
                {L"Both games must be the same build (the same VODKA update): the game's code and addresses differ "
                 L"between builds. A different one is refused.",
                 L"Beide Spiele brauchen denselben Build (dasselbe VODKA-Update): Code und Adressen des Spiels "
                 L"unterscheiden sich zwischen Builds. Ein anderer wird abgewiesen."},
                {L"Major and minor version must match (0.7.x with 0.7.x): they decide what LuzLink sends and does. A "
                 L"different patch only shows here.",
                 L"Haupt- und Nebenversion müssen gleich sein (0.7.x mit 0.7.x): Sie bestimmen, was LuzLink sendet und "
                 L"tut. Ein anderer Patch steht nur hier."},
                {L"The hook under LuzLink. Different versions still connect; if something acts up, update both.",
                 L"Der Hook unter LuzLink. Andere Versionen verbinden sich trotzdem; zickt etwas, beide aktualisieren."},
                {L"One plays Lucia, the other Jason. Both the same: one of you switches (as in the story).",
                 L"Einer spielt Lucia, der andere Jason. Beide dieselbe: Einer von euch wechselt (wie in der Story)."},
                {L"Every switched-on mod and its version, from its Luz manifest. Mods that change the world (World "
                 L"Smith) should match, or you see different worlds.",
                 L"Jeder eingeschaltete Mod und seine Version, aus seinem Luz-Manifest. Mods, die die Welt ändern "
                 L"(World Smith), sollten gleich sein, sonst seht ihr verschiedene Welten."}};
            for (size_t i = 0; i < view_.checks.size() && i < 5; i++) {
                const size_t k = static_cast<size_t>(view_.checks[i].kind);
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
    } else if (tab_ == 2) {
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
        add(K::DiagSimLine, tr(L"Simulated line (session)", L"Simulierte Leitung (Sitzung)"),
            tr(L"Applies artificial lag, jitter and packet loss to the real UDP session (off, LAN, DSL, far, poor) "
               L"to reproduce network issues on demand. Resets to off on game restart.",
               L"Legt künstliche Latenz, Jitter und Paketverlust auf die echte UDP-Sitzung (aus, LAN, DSL, Fern, "
               L"Schlecht), um Netzfehler gezielt nachzustellen. Nach Spielneustart wieder aus."));
    } else {
        add(K::Header, tr(L"You", L"Du"), L"");
        add(K::Name, tr(L"Your name", L"Dein Name"),
            tr(L"What your partner sees over you and in their messages. Enter saves it.",
               L"Was dein Mitspieler über dir und in seinen Meldungen sieht. Enter speichert."));
        add(K::Header, tr(L"Network", L"Netz"), L"");
        add(K::Port, tr(L"Port when hosting", L"Port beim Hosten"),
            tr(L"The UDP port you host on (default 27315). Taken: the next nine are tried. Enter saves it; it counts "
               L"from the next session.",
               L"Der UDP-Port, auf dem du hostest (Standard 27315). Belegt: die nächsten neun werden versucht. Enter "
               L"speichert; gilt ab der nächsten Sitzung."));
        add(K::Header, tr(L"Display", L"Anzeige"), L"");
        add(K::Panel, tr(L"Status pill", L"Statusanzeige"),
            tr(L"Top left while the card is closed: partner, ping, state.",
               L"Oben links bei geschlossener Karte: Mitspieler, Ping, Zustand."));
        add(K::Tags, tr(L"Name tag", L"Namensschild"),
            tr(L"Your partner's name and distance over their head.", L"Name und Entfernung über dem Mitspieler."));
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
    }
    return r;
}

std::string* Card::field(K k) {
    return k == K::Join ? &join_ : k == K::Name ? &name_ : k == K::Port ? &port_ : nullptr;
}

std::wstring Card::stateText() const {
    if (!view_.session) return tr(L"NOT IN A SESSION", L"KEINE SITZUNG");
    switch (view_.state) {
    case 2:
        // S1.7: the partner's game paused, or the line stutters (the connection holds 12 s of silence).
        if (view_.peerPaused) return tr(L"CONNECTED  ·  PARTNER PAUSED", L"VERBUNDEN  ·  MITSPIELER PAUSIERT");
        if (view_.silentMs > 1500) return tr(L"CONNECTION STUTTERS  ·  ", L"VERBINDUNG HAKT  ·  ") + std::to_wstring(view_.silentMs / 1000) + L" s";
        if (view_.fit == Fit::Warn) {
            int n = 0;
            for (const Check& c : view_.checks) n += c.fit == Fit::Warn;
            return tr(L"CONNECTED  ·  ", L"VERBUNDEN  ·  ") + std::to_wstring(n) + (n == 1 ? tr(L" NOTE", L" HINWEIS") : tr(L" NOTES", L" HINWEISE"));
        }
        return tr(L"CONNECTED", L"VERBUNDEN");
    case 3: return tr(L"REFUSED", L"ABGEWIESEN");
    default: return view_.guest ? tr(L"CALLING", L"RUFT AN") : tr(L"WAITING", L"WARTET");
    }
}

D2D1_COLOR_F Card::stateColor() const {
    if (!view_.session) return muted();
    if (view_.state == 2) return view_.silentMs > 1000 ? amber() : green();
    if (view_.state == 3) return toneColor(Tone::Error);
    return amber();
}

const Check* Card::checkOf(const Row& r) const {
    const size_t i = r.data.empty() ? 99 : static_cast<size_t>(std::atoi(r.data.c_str()));
    return i < view_.checks.size() ? &view_.checks[i] : nullptr;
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
    const std::wstring mineV = wide(versionText(view_.me.version)), theirV = wide(versionText(view_.peer.version));
    switch (view_.refusal) {
    case 1:
        return tr(L"The host runs another LuzLink generation (protocol ", L"Der Host hat eine andere LuzLink-Generation (Protokoll ") +
               std::to_wstring(view_.peer.protocol) + tr(L", you ", L", du ") + std::to_wstring(view_.me.protocol) +
               tr(L"). Both need the same LuzLink version.", L"). Beide brauchen dieselbe LuzLink-Version.");
    case 2:
        return tr(L"The host plays game build ", L"Der Host spielt Spiel-Build ") + std::to_wstring(view_.peer.build) +
               tr(L", you ", L", du ") + std::to_wstring(view_.me.build) +
               tr(L". Both need the same game update.", L". Beide brauchen dasselbe Spiel-Update.");
    case 4:
        return tr(L"The host has LuzLink ", L"Der Host hat LuzLink ") + theirV + tr(L", you ", L", du ") + mineV +
               tr(L". Both need the same version.", L". Beide brauchen dieselbe Version.");
    case 3: return tr(L"The host already has a partner. Still calling.", L"Der Host hat schon einen Mitspieler. Es wird weiter angerufen.");
    default: return wide(view_.why);
    }
}

std::wstring Card::rowValue(const Row& r) const {
    const bool connected = view_.state == 2;
    const std::wstring none = L"–";
    switch (r.k) {
    case K::Last: return wide(view_.lastJoined);
    case K::Address: return wide(r.data);
    case K::Status: {
        std::wstring s = stateText();
        if (view_.session && !connected && !view_.guest) s += L"  ·  PORT " + std::to_wstring(view_.listenPort);
        return s;
    }
    case K::Partner:
        if (!connected) return none;
        if (view_.peerName.empty() || view_.peerLead.empty()) return wide(view_.peerName.empty() ? view_.peerLead : view_.peerName);
        return wide(view_.peerName + "  ·  " + view_.peerLead);
    case K::Vitals: {
        if (!connected || !view_.peerVitalsValid) return none;
        const VitalsState& pv = view_.peerVitals;
        if (pv.dead()) return tr(L"DOWN  ·  0 %", L"TOT  ·  0 %");
        std::wstring s = tr(L"HP ", L"LP ") + std::to_wstring(pv.healthPct()) + L" %";
        if (pv.hasArmourSlot() || pv.hasArmour())
            s += tr(L"  ·  AR ", L"  ·  Rüst ") + std::to_wstring(pv.armourPct()) + L" %";
        if (view_.peerVitalsDetailed && pv.staminaMax > 0)
            s += tr(L"  ·  ST ", L"  ·  Ausd ") + std::to_wstring(pv.staminaPct()) + L" %";
        return s;
    }
    case K::Ping:
        if (!connected || view_.rttMs <= 0) return none;
        return view_.rttMs < 1 ? L"< 1 ms" : fmt(L"%.0f ms", view_.rttMs) + fmt(L"  ± %.0f", view_.rttVarMs);
    case K::Loss: {
        if (!connected) return none;
        std::wstring s = fmt(L"%.1f %%", view_.loss * 100);
        if (de_) std::replace(s.begin(), s.end(), L'.', L',');
        return s;
    }
    case K::Rate: return connected ? L"↑ " + rate(view_.upBps, de_) + L"   ↓ " + rate(view_.downBps, de_) : none;
    case K::Pace: {
        if (!connected) return none;
        std::wstring s = fmt(L"%.0f Hz", view_.sendHz);
        if (view_.paceScale >= 0.999f) s += tr(L"  ·  full", L"  ·  voll");
        else s += fmt(L"  ·  %.0f %%", view_.paceScale * 100) + (view_.congested ? tr(L", line full", L", Leitung voll") : L"");
        if (view_.statesHeld) s += tr(L"  ·  limit", L"  ·  Grenze");
        return s;
    }
    case K::Upload: return view_.upload ? std::to_wstring(view_.upload) + L" kB/s" : tr(L"off", L"aus");
    case K::Crypto:
        return view_.encrypted ? L"AES-256-GCM  ·  P-256" : view_.session ? tr(L"not yet", L"noch nicht") : none;
    case K::Code: return view_.code.empty() ? none : wide(view_.code);
    case K::Events:
        if (!connected) return none;
        return tr(L"in ", L"ein ") + std::to_wstring(view_.eventsIn) + tr(L"  ·  out ", L"  ·  aus ") +
               std::to_wstring(view_.eventsOut) + tr(L"  ·  again ", L"  ·  neu ") + std::to_wstring(view_.resent);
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
        default:
            if (c->fit == Fit::Same) return tr(L"same  ·  ", L"gleich  ·  ") + wide(c->mine);
            return tr(L"you ", L"du ") + wide(c->mine) + tr(L"  ·  partner ", L"  ·  Partner ") + wide(c->theirs);
        }
    }
    case K::Roles: {
        static const wchar_t* const n[] = {L"?", L"Lucia", L"Jason"};
        return tr(L"you ", L"du ") + n[view_.myRole % 3] + tr(L"  ·  partner ", L"  ·  Partner ") + n[view_.peerRole % 3];
    }
    case K::Swap: {
        static const wchar_t* const n[] = {L"?", L"Lucia", L"Jason"};
        if (view_.swapAsked) return tr(L"waiting ", L"wartet ") + std::to_wstring((view_.swapLeftMs + 999) / 1000) + L" s";
        if (view_.swapPeerAsked) return std::wstring(n[view_.peerRole % 3]) + tr(L" asks", L" fragt");
        return L"";
    }
    case K::Body: {
        std::wstring s = view_.bodyPhase == 3   ? tr(L"restoring original …", L"stellt Original her …")
                         : view_.bodyPhase == 4 ? tr(L"recovering story lead …", L"holt Story-Figur zurück …")
                         : view_.bodyTransformed ? tr(L"LuzLink body", L"LuzLink-Körper")
                                                 : tr(L"story lead", L"Original-Figur");
        if (view_.bodyWeaponsQueued > 0 && view_.bodyWeaponsTotal > 0) {
            const uint32_t done = view_.bodyWeaponsTotal - view_.bodyWeaponsQueued;
            s += tr(L"  ·  weapons ", L"  ·  Waffen ") + std::to_wstring(done) + L"/" +
                 std::to_wstring(view_.bodyWeaponsTotal);
        } else if (view_.bodyBackedUp) {
            s += view_.bodyBackupOk ? tr(L"  ·  save backed up", L"  ·  gesichert")
                                    : tr(L"  ·  no save folder", L"  ·  kein Save-Ordner");
        }
        return s;
    }
    case K::RestoreBody: return L"";
    case K::HandsUp:
        if (view_.peerPose != Pose::Off) return tr(L"Partner: ", L"Partner: ") + wide(poseName(view_.peerPose, de_));
        if (view_.myHandsUp) return tr(L"active", L"aktiv");
        return tr(L"Shift+F11", L"Umschalt+F11");
    case K::Probe:
        if (view_.probing) return fmt(L"%.0f %%", view_.probeDone * 100);
        if (view_.probeResult.empty()) return connected ? L"" : none;
        return view_.probeOk ? tr(L"passed", L"bestanden") : tr(L"failed", L"fehlgeschlagen");
    case K::DiagSync:
        if (!connected) return none;
        return wide(syncLevelName(view_.sync.level, de_));
    case K::DiagPuppet: {
        if (!view_.diagHaveSec || !connected) return none;
        const TrafficSec& s = view_.diagSec;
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
        if (view_.sync.remotePosErr >= 0.f) {
            v = tr(L"mirror ", L"Spiegel ") + fmt(L"%.1f m", view_.sync.remotePosErr);
            if (de_) std::replace(v.begin(), v.end(), L'.', L',');
        } else {
            v = tr(L"waiting", L"wartet");
        }
        v += L"  ·  " + std::to_wstring(view_.sync.desyncCount) + L" Desync";
        return v;
    }
    case K::DiagStates: {
        if (!view_.diagHaveSec) return none;
        const TrafficSec& s = view_.diagSec;
        auto m = [&](MsgKind k) {
            return std::to_wstring(s.msgOut[static_cast<size_t>(k)].count) + L"/" +
                   std::to_wstring(s.msgIn[static_cast<size_t>(k)].count);
        };
        return L"Ped " + m(MsgKind::Ped) + L"  ·  Veh " + m(MsgKind::Vehicle) + L"  ·  Cbt " + m(MsgKind::Combat);
    }
    case K::DiagEvents: {
        if (!view_.diagHaveSec) return none;
        const TrafficSec& s = view_.diagSec;
        return L"Ev " + std::to_wstring(s.eventsOutTotal()) + L"/" + std::to_wstring(s.eventsInTotal()) +
               tr(L"  ·  res ", L"  ·  neu ") + std::to_wstring(s.resent) +
               tr(L"  ·  held ", L"  ·  geh ") + std::to_wstring(s.statesHeld);
    }
    case K::DiagPerf: {
        if (!view_.diagHaveSec) return none;
        const TrafficSec& s = view_.diagSec;
        std::wstring v = fmt(L"%.2f ms", s.tickAvgUs / 1000.0) + tr(L"  ·  peak ", L"  ·  max ") +
                         fmt(L"%.2f ms", s.tickMaxUs / 1000.0);
        if (de_) std::replace(v.begin(), v.end(), L'.', L',');
        return v;
    }
    case K::DiagAppearance: {
        if (!view_.appearEnabled) return tr(L"off", L"aus");
        if (view_.appearHavePeer) {
            return std::to_wstring(view_.appearPeer.kits.size()) + tr(L" kits  ·  ", L" Kits  ·  ") +
                   std::to_wstring(view_.appearApplied) + L"/" + std::to_wstring(view_.appearFailed) + L" " +
                   wide(view_.appearMethod.empty() ? "-" : view_.appearMethod);
        }
        if (view_.appearHaveLocal) {
            return tr(L"you: ", L"du: ") + std::to_wstring(view_.appearLocal.kits.size()) + tr(L" kits", L" Kits");
        }
        return none;
    }
    case K::DiagSave: return tr(L"save", L"speichern");
    case K::DiagSimLine: {
        static const wchar_t* const enNames[] = {L"off", L"LAN", L"DSL", L"far", L"poor"};
        static const wchar_t* const deNames[] = {L"aus", L"LAN", L"DSL", L"Fern", L"Schlecht"};
        const int i = std::clamp(view_.simLine, 0, 4);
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
    case K::Host: bridge_->push({Cmd::Host, "", 0}); break;
    case K::Join:
        if (join_.empty()) return say(tr(L"Type or paste the host's address first", L"Erst die Adresse des Hosts eingeben"), Tone::Warning, t);
        bridge_->push({Cmd::Join, join_, 0});
        break;
    case K::Last: bridge_->push({Cmd::Join, view_.lastJoined, 0}); break;
    case K::Fly: bridge_->push({Cmd::Fly, "", 0}); break;
    case K::HandsUp: bridge_->push({Cmd::HandsUp, "", 0}); break;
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
        if (view_.state != 2) return say(tr(L"Needs a partner", L"Braucht einen Mitspieler"), Tone::Info, t);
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
    case K::Panel: bridge_->push({Cmd::Panel, "", view_.panel ? 0 : 1}); return;
    case K::Tags: bridge_->push({Cmd::Tags, "", view_.tags ? 0 : 1}); return;
    case K::Resume: bridge_->push({Cmd::Resume, "", view_.resume ? 0 : 1}); return;
    case K::Upload: {
        static const uint32_t steps[] = {0, 16, 32, 64, 128};
        size_t i = 0;
        while (i < 5 && steps[i] != view_.upload) i++;
        bridge_->push({Cmd::Upload, "", static_cast<int>(steps[(i + 1) % 5])});
        return;
    }
    case K::DiagNetLog: bridge_->push({Cmd::NetLog, "", view_.netLogOn ? 0 : 1}); return;
    case K::DiagSave:
        bridge_->push({Cmd::DiagSave, "", 0});
        say(tr(L"Saving diagnostic snapshot …", L"Speichere Diagnose-Bericht …"), Tone::Info, t);
        return;
    case K::DiagSimLine: {
        const int next = (std::clamp(view_.simLine, 0, 4) + 1) % 5;
        bridge_->push({Cmd::SimLine, "", next});
        return;
    }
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
    // Typing into the chosen field: digits, letters, dots, colons, also from the number pad.
    if (f) {
        if (k.ctrl && k.vk == 'V') {
            for (char c : clipboardText())
                if (r.k != K::Port || (c >= '0' && c <= '9')) f->push_back(c);
            if (f->size() > 64) f->resize(64);
            if (r.k == K::Name) nameDirty_ = true;
            if (r.k == K::Port) portDirty_ = true;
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
            if (f->size() < (r.k == K::Port ? 5u : r.k == K::Name ? 32u : 64u)) {
                if (c < 128) f->push_back(static_cast<char>(c));
                else *f += utf8(std::wstring(1, c));
            }
            if (r.k == K::Name) nameDirty_ = true;
            if (r.k == K::Port) portDirty_ = true;
            return;
        }
    }
    auto switchTab = [&](int dir) {
        tab_ = (tab_ + dir + 4) % 4;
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
        if (r.k == K::Panel || r.k == K::Tags || r.k == K::Resume || r.k == K::DiagNetLog) activate(r, t);
        else if (r.k == K::DiagSimLine) {
            const int next = (std::clamp(view_.simLine, 0, 4) + (left ? 4 : 1)) % 5;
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
            if (r.k == K::Name) name_ = view_.name, nameDirty_ = false;
            else port_ = std::to_string(view_.port), portDirty_ = false;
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
    view_ = bridge_->view();
    if (!nameDirty_) name_ = view_.name;
    if (!portDirty_) port_ = std::to_string(view_.port);
    hud_ = view_.session || !view_.ghost.empty();
    if (want_ && !isOpen_) {
        isOpen_ = true;
        openedAt_ = t;
        pageAt_ = -10;
        list_.reset();
        status_.clear();
        auto rs = rows();
        if (sel_ < 0 || sel_ >= static_cast<int>(rs.size()) || !selectable(rs[sel_])) moveSel(1);
        lock_.claim();  // Luz and LuzMenu close
        InterlockedExchange(&feed().card, 3);
    } else if (!want_ && isOpen_) {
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
    for (const auto& k : keys)
        if (isOpen_) onKey(k, t);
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
    amount_ = motion ? clamp01(amount_ + (want_ ? dt / 0.28 : -dt / 0.2)) : (want_ ? 1.f : 0.f);
    const bool hudOn = hud_ && feed().card != 1 && feed().card != 2;
    hudShown_ = motion ? clamp01(hudShown_ + (hudOn ? dt / 0.3 : -dt / 0.3)) : (hudOn ? 1.f : 0.f);
    kit_.prepare(g, h);
    if (hudShown_ > 0) paintHud(g, w, h, t, hudShown_ * (1 - amount_ * 0.6f));
    if (amount_ > 0) paintCard(g, w, h, t, motion ? dt : 5.0);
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
    if (view_.state == 2) {
        under = wide(view_.peerName.empty() ? view_.peerLead : view_.peerName);
        if (view_.rttMs > 0) under += fmt(L"  ·  %.0f MS", view_.rttMs);
    } else if (view_.session) {
        under = view_.guest ? wide(view_.lastJoined) : L"PORT " + std::to_wstring(view_.listenPort);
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
    const std::wstring shown = wide(text);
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
    const luz::ui::Card c = kit_.beginCard(g, w, h, amount_, t - openedAt_, L"LINK");
    const float s = c.s, x0 = c.x0, x1 = c.x1;
    paintStatus(g, c);
    kit_.beginPage(g, c, t - pageAt_, pageDir_);
    const std::vector<TabLabel> labels = {{tr(L"Session", L"Sitzung"), Icon::Player},
                                          {tr(L"Connection", L"Verbindung"), Icon::World},
                                          {tr(L"Diagnostics", L"Diagnose"), Icon::System},
                                          {tr(L"Settings", L"Einstellungen"), Icon::Settings}};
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
        case K::Join: icon = Icon::Plus; break;
        case K::Last: icon = Icon::History; break;
        case K::Fly: icon = Icon::Place; break;
        case K::Leave: icon = Icon::Undo, iconC = hl ? ink() : toneColor(Tone::Error); break;
        case K::Address: icon = Icon::World; break;
        case K::Status: icon = Icon::System, iconC = hl ? ink() : stateColor(); break;
        case K::Partner: icon = Icon::Player; break;
        case K::Vitals:
            icon = Icon::Player;
            iconC = hl ? ink() : (view_.state == 2 && view_.peerVitalsValid) ? vitalHealthColor(view_.peerVitals) : muted();
            break;
        case K::Ping: icon = Icon::Clock; break;
        case K::Loss: icon = Icon::Conflict; break;
        case K::Rate: icon = Icon::Hud; break;
        case K::Crypto: icon = Icon::Check, iconC = hl ? ink() : view_.encrypted ? green() : muted(); break;
        case K::Code: icon = Icon::Pin, iconC = hl ? ink() : rgba(kPink); break;
        case K::Events: icon = Icon::History; break;
        case K::Probe: icon = Icon::Star; break;
        case K::Roles: icon = Icon::Profile; break;
        case K::Body:
            icon = Icon::Player;
            iconC = hl ? ink() : view_.bodyPhase >= 3 ? amber() : view_.bodyTransformed ? rgba(kAqua) : green();
            break;
        case K::RestoreBody: icon = Icon::Undo, iconC = hl ? ink() : amber(); break;
        case K::HandsUp:
            icon = Icon::Star;
            iconC = hl ? ink() : (view_.myHandsUp || view_.peerPose != Pose::Off) ? rgba(kAqua) : iconC;
            break;
        case K::Swap: icon = Icon::Undo, iconC = hl ? ink() : view_.swapPeerAsked ? amber() : iconC; break;
        case K::Name: icon = Icon::Profile; break;
        case K::Port: icon = Icon::System; break;
        case K::Panel: icon = Icon::Hud; break;
        case K::Tags: icon = Icon::Player; break;
        case K::Resume: icon = Icon::History; break;
        case K::Pace: icon = Icon::Hud; break;
        case K::Upload: icon = Icon::Hud; break;
        case K::DiagSync:
            icon = view_.sync.level == SyncLevel::Ok ? Icon::Check : Icon::Conflict;
            iconC = hl ? ink() : view_.state == 2 ? syncColor(view_.sync.level) : muted();
            break;
        case K::DiagPuppet: icon = Icon::Player; break;
        case K::DiagCheck: icon = Icon::Clock; break;
        case K::DiagStates: icon = Icon::Hud; break;
        case K::DiagEvents: icon = Icon::History; break;
        case K::DiagPerf:
            icon = Icon::Clock;
            if (!hl && view_.diagHaveSec)
                iconC = view_.diagSec.tickAvgUs < 1000 ? green() : view_.diagSec.tickAvgUs < 2000 ? amber() : toneColor(Tone::Error);
            break;
        case K::DiagAppearance:
            icon = Icon::Profile;
            if (!hl) {
                iconC = !view_.appearEnabled            ? muted()
                        : view_.appearMismatch          ? amber()
                        : view_.appearApplied > 0 && view_.appearLastOk ? green()
                                                        : rgba(kAqua);
            }
            break;
        case K::DiagNetLog: icon = Icon::Mods, iconC = hl ? ink() : view_.netLogOn ? green() : iconC; break;
        case K::DiagSave: icon = Icon::Star; break;
        case K::DiagSimLine: icon = Icon::World, iconC = hl ? ink() : view_.simLine > 0 ? amber() : iconC; break;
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
        case K::Join: paintField(g, x1, cy, join_, tr(L"address of the host", L"Adresse des Hosts"), chosen, hl, t); break;
        case K::Name:
            paintField(g, x1, cy, name_, tr(L"empty: your lead's name", L"leer: Name deiner Figur"), chosen, hl, t);
            break;
        case K::Port: paintField(g, x1, cy, port_, L"27315", chosen, hl, t); break;
        case K::Panel: kit_.toggle(g, x1, cy, view_.panel ? 1.f : 0.f, hl); break;
        case K::Tags: kit_.toggle(g, x1, cy, view_.tags ? 1.f : 0.f, hl); break;
        case K::Resume: kit_.toggle(g, x1, cy, view_.resume ? 1.f : 0.f, hl); break;
        case K::DiagNetLog: kit_.toggle(g, x1, cy, view_.netLogOn ? 1.f : 0.f, hl); break;
        case K::Host:
        case K::Fly:
        case K::RestoreBody:
        case K::Leave: kit_.chevron(g, x1 - 8 * s, cy, dim); break;
        case K::Code: {
            const std::wstring v = rowValue(r);
            kit_.textMid(g, v, heading(34, s), x1, cy, hl ? ink() : view_.code.empty() ? muted() : rgba(kAqua), 2);
            break;
        }
        case K::Ping: {
            const std::wstring v = rowValue(r);
            const float ping = view_.rttMs;
            const D2D1_COLOR_F col = ping <= 0 ? muted() : ping < 60 ? green() : ping < 150 ? amber() : toneColor(Tone::Error);
            if (view_.state == 2 && ping > 0) paintBar(g, x1, cy + 20 * s, 150 * s, 1 - std::min(ping, 300.f) / 300.f, col, hl);
            kit_.textMid(g, v, valueF, x1, cy - (view_.state == 2 && ping > 0 ? 6 * s : 0), hl ? ink() : white(), 2);
            break;
        }
        case K::Vitals: {
            const std::wstring v = rowValue(r);
            const bool have = view_.state == 2 && view_.peerVitalsValid;
            const D2D1_COLOR_F barCol = have ? vitalHealthColor(view_.peerVitals) : muted();
            if (have) paintBar(g, x1, cy + 20 * s, 150 * s, view_.peerVitals.healthRatio(), barCol, hl);
            const D2D1_COLOR_F txtCol = hl ? ink() : (have && view_.peerVitals.dead() ? toneColor(Tone::Error) : white());
            kit_.textMid(g, v, valueF, x1, cy - (have ? 6 * s : 0), txtCol, 2);
            break;
        }
        case K::Probe: {
            const std::wstring v = rowValue(r);
            if (view_.probing) paintBar(g, x1, cy + 20 * s, 150 * s, view_.probeDone, rgba(kPink), hl);
            const D2D1_COLOR_F col = view_.probeResult.empty() || view_.probing ? (hl ? ink() : white())
                                     : view_.probeOk                           ? (hl ? ink() : green())
                                                                               : toneColor(Tone::Error);
            kit_.textMid(g, v, valueF, x1, cy - (view_.probing ? 6 * s : 0), col, 2);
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
                if (r.k == K::DiagSync && view_.state == 2) col = hl ? ink() : syncColor(view_.sync.level);
                if (r.k == K::DiagSimLine && view_.simLine > 0) col = hl ? ink() : amber();
                if (r.k == K::DiagPerf && view_.diagHaveSec && view_.diagSec.tickAvgUs >= 1000)
                    col = hl ? ink() : view_.diagSec.tickAvgUs < 2000 ? amber() : toneColor(Tone::Error);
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
            body = view_.state == 3 ? refusalText() : wide(view_.why);
            if (view_.state == 3) tone = Tone::Error, status = status.empty() ? refusalText() : status;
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
                if (ch->fit == Fit::Block) status = refusalText().empty() ? tr(L"Does not fit: refused", L"Passt nicht: abgewiesen") : refusalText(), tone = Tone::Error;
                else if (ch->fit == Fit::Warn && status.empty()) {
                    status = ch->kind == Check::Kind::Leads ? tr(L"One of you switches lead", L"Einer von euch wechselt die Figur")
                             : ch->kind == Check::Kind::Mods ? tr(L"Different mods: the worlds may differ", L"Andere Mods: Die Welten können sich unterscheiden")
                                                              : tr(L"Different versions: update both if something acts up", L"Andere Versionen: Zickt etwas, beide aktualisieren");
                    tone = Tone::Warning;
                }
            }
            break;
        case K::Partner:
            if (view_.state == 2) {
                meta = wide(view_.peerAddr);
                if (view_.peerPose != Pose::Off)
                    meta += tr(L"  ·  Pose: ", L"  ·  Pose: ") + wide(poseName(view_.peerPose, de_));
            }
            break;
        case K::HandsUp:
            if (view_.myPose != Pose::Off || view_.peerPose != Pose::Off) {
                meta = tr(L"You: ", L"Du: ") + wide(poseName(view_.myPose, de_)) + tr(L"  ·  Partner: ", L"  ·  Partner: ") +
                       wide(poseName(view_.peerPose, de_));
            }
            break;
        case K::Vitals:
            if (view_.state == 2 && view_.peerVitalsValid) {
                meta = fmtVitalsDetail(view_.peerVitals, view_.peerVitalsDetailed, de_);
                if (view_.myVitalsValid) {
                    body = tr(L"You: ", L"Du: ") + fmtVitalsDetail(view_.myVitals, true, de_) + L"\n" + r.help;
                }
                if (view_.peerVitals.dead() && status.empty()) {
                    status = tr(L"Partner is down", L"Mitspieler ist am Boden");
                    tone = Tone::Error;
                }
            }
            break;
        case K::Ping:
            meta = tr(L"Round trip, smoothed (RFC 6298)", L"Rundlauf, geglättet (RFC 6298)");
            break;
        case K::Loss:
            meta = std::to_wstring(view_.packetsIn) + tr(L" packets in, ", L" Pakete ein, ") +
                   std::to_wstring(view_.packetsOut) + tr(L" out", L" aus");
            break;
        case K::Crypto:
            meta = std::to_wstring(view_.rejected) + tr(L" packets dropped", L" Pakete verworfen");
            break;
        case K::Code:
            meta = tr(L"Compare with your partner", L"Mit dem Mitspieler vergleichen");
            break;
        case K::Events:
            meta = std::to_wstring(view_.inFlight) + tr(L" in flight, ", L" unterwegs, ") +
                   std::to_wstring(view_.queued) + tr(L" waiting", L" wartend");
            break;
        case K::Probe:
            if (!view_.probeResult.empty() && !view_.probing) {
                meta = wide(view_.probeResult);
                if (status.empty()) {
                    status = view_.probeOk ? tr(L"Everything arrived", L"Alles ist angekommen")
                                           : tr(L"Not everything arrived", L"Nicht alles kam an");
                    tone = view_.probeOk ? Tone::Success : Tone::Error;
                }
            }
            break;
        case K::Address: meta = wide(r.data); break;
        case K::Name:
        case K::Port:
        case K::Panel:
        case K::Tags:
        case K::Resume:
        case K::Upload: meta = L"settings\\LuzLink.ini  ·  [net]"; break;
        case K::DiagSync:
            if (view_.state == 2) {
                meta = wide(syncLevelName(view_.sync.level, de_)) +
                       (view_.sync.reason.empty() ? L"" : L"  ·  " + wide(view_.sync.reason));
                body.clear();
                for (size_t ai = 0; ai < view_.sync.axes.size(); ai++) {
                    const auto& ax = view_.sync.axes[ai];
                    if (ai) body += L"\n";
                    body += wide(syncAxisName(ax.axis, de_)) + L": " + wide(syncLevelName(ax.level, de_)) + L" (" +
                            wide(ax.detail) + L")";
                }
                if (view_.sync.level == SyncLevel::Desync && status.empty())
                    status = wide(view_.sync.reason), tone = Tone::Error;
                else if (view_.sync.level == SyncLevel::Drift && status.empty())
                    status = wide(view_.sync.reason), tone = Tone::Warning;
            }
            break;
        case K::DiagPuppet:
            if (view_.diagHaveSec) {
                const TrafficSec& sec = view_.diagSec;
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
            if (view_.state == 2) {
                meta = tr(L"Checks in/out: ", L"Abgleiche ein/aus: ") + std::to_wstring(view_.sync.checksIn) + L"/" +
                       std::to_wstring(view_.sync.checksOut) +
                       (view_.sync.lastCheckAgeMs < 600000
                            ? tr(L"  ·  last ", L"  ·  zuletzt ") + std::to_wstring(view_.sync.lastCheckAgeMs / 1000) + L" s"
                            : tr(L"  ·  none yet", L"  ·  noch keiner"));
            }
            break;
        case K::DiagStates:
            if (view_.diagHaveSec) {
                const TrafficSec& sec = view_.diagSec;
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
                       line(tr(L"Entities", L"Geteilte Dinge").c_str(), MsgKind::Entity);
            }
            break;
        case K::DiagEvents:
            if (view_.diagHaveSec) {
                const TrafficSec& sec = view_.diagSec;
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
                       evPair(L"Notice", EvKind::Notice);
            }
            break;
        case K::DiagPerf:
            meta = tr(L"Budget: < 1.0 ms per frame (S12.5)", L"Budget: < 1,0 ms pro Frame (S12.5)");
            break;
        case K::DiagAppearance: {
            meta = (view_.appearSdkBridge ? tr(L"Bridge: LuzHook SDK", L"Bridge: LuzHook-SDK")
                                          : tr(L"Bridge: direct fallback", L"Bridge: Direkt-Fallback")) +
                   tr(L"  ·  tx/rx ", L"  ·  aus/ein ") + std::to_wstring(view_.appearSent) + L"/" +
                   std::to_wstring(view_.appearRecv) + tr(L"  ·  surf ", L"  ·  Oberfl. ") +
                   std::to_wstring(view_.appearSurfApplied);
            body.clear();
            if (view_.appearHaveLocal)
                body += tr(L"You: ", L"Du: ") + wide(formatAppearanceShort(view_.appearLocal, de_)) + L"\n";
            if (view_.appearHavePeer)
                body += tr(L"Partner: ", L"Partner: ") + wide(formatAppearanceShort(view_.appearPeer, de_)) + L"\n";
            if (view_.appearMismatch)
                body += tr(L"Waiting for puppet model to match partner's lead.\n",
                           L"Wartet darauf, dass das Puppen-Modell zur Figur des Partners passt.\n");
            body += r.help;
            break;
        }
        case K::DiagNetLog:
            meta = view_.netLogOn && !view_.netLogFile.empty()
                       ? L"mods\\Luz\\LuzLink\\" + wide(view_.netLogFile)
                       : L"settings\\LuzLink.ini  ·  [diag] netlog";
            break;
        case K::DiagSave: meta = L"mods\\Luz\\LuzLink\\diag-*.txt"; break;
        case K::DiagSimLine: {
            const NetProfile& p = kNetProfiles[std::clamp(view_.simLine, 0, kNetProfileCount - 1)];
            if (view_.simLine > 0) {
                meta = wide(p.name) + L": " + std::to_wstring(p.lagMs) + L" ms + " + std::to_wstring(p.jitterMs) +
                       L" ms Jitter · " + fmt(L"%.0f %%", p.loss * 100) + tr(L" loss (each way)", L" Verlust (je Richtung)");
            } else {
                meta = tr(L"Real line without artificial delay or loss", L"Echte Leitung ohne künstliche Verzögerung oder Verlust");
            }
            break;
        }
        case K::Join:
        case K::Last:
            if (view_.state == 3 && view_.session) status = refusalText(), tone = Tone::Error;
            break;
        default: break;
        }
        if (status.empty() && view_.messageAge < 4000 && !view_.message.empty()) {
            status = wide(view_.message);
            tone = Tone::Info;
        }
    }
    kit_.detail(g, c, title, meta, body, status, tone, 0);
    kit_.endPage(g);

    std::vector<Hint> hints;
    if (sel >= 0) {
        const K k = rs[sel].k;
        if (k == K::Join) hints.push_back({tr(L"JOIN", L"BEITRETEN"), L"ENTER"}), hints.push_back({tr(L"PASTE", L"EINFÜGEN"), tr(L"CTRL+V", L"STRG+V")});
        else if (k == K::Name || k == K::Port) hints.push_back({tr(L"SAVE", L"SPEICHERN"), L"ENTER"});
        else if (k == K::Address) hints.push_back({tr(L"COPY", L"KOPIEREN"), L"ENTER"});
        else if (k == K::Panel || k == K::Tags || k == K::Resume || k == K::DiagNetLog)
            hints.push_back({tr(L"SWITCH", L"UMSCHALTEN"), L"ENTER"});
        else if (k == K::Upload || k == K::DiagSimLine)
            hints.push_back({tr(L"CYCLE", L"WEITER"), L"ENTER"});
        else if (k == K::Host || k == K::Last || k == K::Fly || k == K::HandsUp || k == K::Leave || k == K::Probe || k == K::DiagSave)
            hints.push_back({tr(L"DO", L"AUSFÜHREN"), L"ENTER"});
    }
    hints.push_back({tr(L"TABS", L"TABS"), L"← →"});
    if (tab_ != 0) hints.push_back({tr(L"BACK", L"ZURÜCK"), L"ESC"});
    else hints.push_back({tr(L"CLOSE", L"SCHLIESSEN"), L"ESC"});
    kit_.footer(g, c, hints, L"LuzLink " + std::wstring(kVersion) + tr(L"  ·  protocol 5", L"  ·  Protokoll 5"), t);
    kit_.endCard(g);
}

// The pill at the top left and the tag over the partner, while the card is closed.
void Card::paintHud(Gfx& g, float w, float h, double t, float alpha) {
    (void)t;
    const float s = kit_.scale();
    if (view_.panel && (view_.session || !view_.ghost.empty())) {
        std::wstring line1 = L"LUZLINK", line2;
        if (view_.session) {
            line1 += L"  ·  " + stateText();
            if (view_.state == 2) {
                if (view_.sync.level == SyncLevel::Desync) line1 += L"  ·  DESYNC";
                else if (view_.sync.level == SyncLevel::Drift) line1 += L"  ·  DRIFT";
                line2 = wide(view_.peerName.empty() ? view_.peerLead : view_.peerName);
                if (view_.rttMs > 0) line2 += fmt(L"  ·  %.0f ms", view_.rttMs);
                if (view_.loss > 0.02f) line2 += fmt(L"  ·  %.0f %%", view_.loss * 100);
                if (view_.netLogOn) line2 += L"  ·  LOG";
                if (view_.simLine > 0) line2 += L"  ·  SIM";
            } else {
                line2 = view_.guest ? wide(view_.lastJoined) : tr(L"port ", L"Port ") + std::to_wstring(view_.listenPort);
                if (view_.netLogOn) line2 += L"  ·  LOG";
                if (view_.simLine > 0) line2 += L"  ·  SIM";
            }
        } else {
            line2 = wide(view_.ghost);
        }
        const Font f1 = heading(18, s), f2 = font(kUi, 21 * s);
        const float pw = std::max(kit_.size(g, line1, f1).width, kit_.size(g, line2, f2).width) + 78 * s;
        const float px = 28 * s, py = 28 * s, ph = 76 * s;
        const auto box = D2D1::RoundedRect(D2D1::RectF(px, py, px + pw, py + ph), 20 * s, 20 * s);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x171427, 0.86f * alpha)));
        g.dc->DrawRoundedRectangle(box, kit_.solid(D2D1::ColorF(0xF5DFFF, 0.22f * alpha)), 1.5f * s);
        D2D1_COLOR_F dot = view_.session ? stateColor() : rgba(kViolet);
        if (view_.session && view_.state == 2 && view_.sync.level != SyncLevel::Ok) dot = syncColor(view_.sync.level);
        g.dc->FillEllipse(D2D1::Ellipse({px + 30 * s, py + ph / 2}, 8 * s, 8 * s), kit_.solid(withA(dot, alpha)));
        kit_.textMid(g, line1, f1, px + 52 * s, py + 26 * s, withA(accent(false), alpha));
        kit_.textMid(g, line2, f2, px + 52 * s, py + 52 * s, white(alpha));
    }
    if (view_.tags && view_.tagShown) {
        const bool showVitals = view_.peerVitalsValid;
        const bool showArmour = showVitals && (view_.peerVitals.hasArmourSlot() || view_.peerVitals.hasArmour());
        const bool peerDead = showVitals && view_.peerVitals.dead();
        std::wstring name = wide(view_.peerName.empty() ? view_.peerLead : view_.peerName);
        if (name.empty()) name = tr(L"Partner", L"Mitspieler");
        std::wstring dist = fmt(L"%.0f m", view_.tagMetres);
        if (peerDead) dist += tr(L"  ·  DOWN", L"  ·  TOT");
        else if (view_.peerPaused) dist += tr(L"  ·  paused", L"  ·  pausiert");
        else if (view_.silentMs > 1500) dist += tr(L"  ·  stutters", L"  ·  hakt");
        const Font fn = heading(22, s), fd = font(kUi, 18 * s);
        const float nameW = kit_.size(g, name, fn).width;
        const float distW = kit_.size(g, dist, fd).width;
        const float minW = showVitals ? 156 * s : 0.f;
        const float tw = std::max(minW, nameW + distW + 50 * s);
        const float cx = view_.tagX * w, cy = view_.tagY * h;
        const float th = showArmour ? 56 * s : showVitals ? 49 * s : 38 * s;
        const float radius = showVitals ? 14 * s : th / 2;
        const auto box = D2D1::RoundedRect(D2D1::RectF(cx - tw / 2, cy - th / 2, cx + tw / 2, cy + th / 2), radius, radius);
        g.dc->FillRoundedRectangle(box, kit_.solid(D2D1::ColorF(0x171427, 0.78f * alpha)));
        const bool hitFlash = showVitals && (peerDead || view_.peerDamagedAgeMs < 350);
        const D2D1_COLOR_F border = hitFlash ? toneColor(Tone::Error) : rgba(kPink);
        g.dc->DrawRoundedRectangle(box, kit_.solid(withA(border, (hitFlash ? 0.85f : 0.55f) * alpha)), 1.5f * s);
        const float textY = showVitals ? (cy - th / 2 + 18 * s) : cy;
        const float nx = cx - tw / 2 + 18 * s;
        kit_.textMid(g, name, fn, nx, textY, white(alpha));
        kit_.textMid(g, dist, fd, nx + nameW + 14 * s, textY,
                     withA(peerDead ? toneColor(Tone::Error) : muted(), alpha));
        if (showVitals) {
            const float bx = cx - tw / 2 + 16 * s, bw = tw - 32 * s;
            const float hpH = 4.5f * s, hpY = cy - th / 2 + 34 * s;
            const auto hpTrack = D2D1::RoundedRect(D2D1::RectF(bx, hpY, bx + bw, hpY + hpH), hpH / 2, hpH / 2);
            g.dc->FillRoundedRectangle(hpTrack, kit_.solid(white(0.16f * alpha)));
            const float hpR = view_.peerVitals.healthRatio();
            if (hpR > 0.01f) {
                const auto hpFill = D2D1::RoundedRect(D2D1::RectF(bx, hpY, bx + bw * hpR, hpY + hpH), hpH / 2, hpH / 2);
                g.dc->FillRoundedRectangle(hpFill, kit_.solid(withA(vitalHealthColor(view_.peerVitals), alpha)));
            }
            if (showArmour) {
                const float arH = 3.5f * s, arY = hpY + hpH + 3.5f * s;
                const auto arTrack = D2D1::RoundedRect(D2D1::RectF(bx, arY, bx + bw, arY + arH), arH / 2, arH / 2);
                g.dc->FillRoundedRectangle(arTrack, kit_.solid(white(0.14f * alpha)));
                const float arR = view_.peerVitals.armourRatio();
                if (arR > 0.01f) {
                    const auto arFill = D2D1::RoundedRect(D2D1::RectF(bx, arY, bx + bw * arR, arY + arH), arH / 2, arH / 2);
                    g.dc->FillRoundedRectangle(arFill, kit_.solid(withA(rgba(kAqua), alpha)));
                }
            }
        }
        // S1.5: the swap, beside the partner (or when either asked): hold T.
        if (view_.swapNear || view_.swapAsked || view_.swapPeerAsked) {
            static const wchar_t* const n[] = {L"?", L"Lucia", L"Jason"};
            std::wstring line;
            if (view_.swapAsked)
                line = tr(L"Waiting for ", L"Wartet auf ") + n[view_.peerRole % 3] + L"  ·  " +
                       std::to_wstring((view_.swapLeftMs + 999) / 1000) + L" s" + (view_.swapNear ? tr(L"  ·  hold T: take back", L"  ·  T halten: zurück") : L"");
            else if (view_.swapPeerAsked)
                line = std::wstring(n[view_.peerRole % 3]) + tr(L" wants to swap  ·  hold T", L" will tauschen  ·  T halten");
            else
                line = tr(L"Hold T  ·  swap leads", L"T halten  ·  Charakter tauschen");
            const Font fp = font(kUi, 18 * s);
            const float pw = kit_.size(g, line, fp).width + 36 * s, ph = 32 * s, py = cy + th / 2 + 8 * s;
            const auto pb = D2D1::RoundedRect(D2D1::RectF(cx - pw / 2, py, cx + pw / 2, py + ph), ph / 2, ph / 2);
            g.dc->FillRoundedRectangle(pb, kit_.solid(D2D1::ColorF(0x171427, 0.82f * alpha)));
            const D2D1_COLOR_F edge = view_.swapPeerAsked ? amber() : rgba(kAqua);
            g.dc->DrawRoundedRectangle(pb, kit_.solid(withA(edge, 0.6f * alpha)), 1.5f * s);
            if (view_.swapHold > 0) {  // the hold fills the pill from the left
                const auto fill = D2D1::RoundedRect(D2D1::RectF(cx - pw / 2, py, cx - pw / 2 + pw * view_.swapHold, py + ph), ph / 2, ph / 2);
                g.dc->FillRoundedRectangle(fill, kit_.solid(withA(edge, 0.35f * alpha)));
            }
            kit_.textMid(g, line, fp, cx - pw / 2 + 18 * s, py + ph / 2, white(alpha));
        }
    }
}

}  // namespace luzlink
