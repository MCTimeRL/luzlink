# S13 — Discord Rich Presence, Live-Aktivitäten & 1-Klick-Spieleinladungen

> **Ziel:** Discord ersetzt jeden eigenen Sprachchat komplett und wird gleichzeitig zum nativen 1-Klick-Lobby-System für **LuzLink** — mit **null externen SDK-DLLs** (`discord-rpc.dll` / Social SDK nicht nötig) und **`0,00 ms` Zusatzlast im GTA-VI-Skript-Tick**.

---

## 1. Architektur & Thread-Trennung (`OV-15` / `S12.10`-konform)

| Schicht | Datei(en) | Aufgabe | Spiel-Natives |
|---|---|---|---|
| **Core (rein C++20)** | [`core/include/luzlink/discord.h`](../core/include/luzlink/discord.h), [`core/src/discord.cpp`](../core/src/discord.cpp) | IPC-Framing (`[uint32_le op, uint32_le len]` + JSON), bounds-geprüfter JSON-Parser (`<= 64 KiB`, max. Schachtelungstiefe `16`), `SET_ACTIVITY`-Builder, S13.3-Aktivitäts-Prioritätsleiter, `5 s`-Rate-Limit, Ask-to-Join-Queue (`60 s` TTL), S1.10-`LZ-…`-Secret-Prüfung, `pending-discord-join.txt`-Codec (`180 s` TTL) | **0** |
| **Win32 Named Pipe** | [`core/include/luzlink/discord_pipe.h`](../core/include/luzlink/discord_pipe.h), [`core/src/discord_pipe.cpp`](../core/src/discord_pipe.cpp) | Nativer Client für `\\.\pipe\discord-ipc-0..9` (bzw. beliebige Test-Pipe) mit nicht-blockierendem `PeekNamedPipe` — geteilt zwischen `LuzLink.asi` und `fakepeer` | **0** |
| **Plugin-Worker & HKCU-URI** | [`plugin/discord_rpc.h`](../plugin/discord_rpc.h), [`plugin/discord_rpc.cpp`](../plugin/discord_rpc.cpp) | Eigener Hintergrund-Thread mit `stopEvent_` + `HMODULE`-Referenzzähler (`FreeLibraryAndExitThread`), liest **ausschließlich** das unveränderliche `std::shared_ptr<const View>` aus `Bridge`, pusht validierte `ACTIVITY_JOIN`-Codes als `Cmd::Join` und meldet Toasts über `luzui::notify()` | **0** |

### Hot-Reload (`Einfg`) & Stabilität
- `shutdownPlugin()` (`onScriptGone` und `DllMain`) ruft sofort `g_discord.stop()` auf.
- Der Worker wacht über `WaitForMultipleObjects(stopEvent_, wakeEvent_, 100 ms)` innerhalb weniger Millisekunden auf, sendet `SET_ACTIVITY: null` (Clear), schließt die Pipe und gibt seinen `HMODULE`-Handle sauber frei (`FreeLibraryAndExitThread`).
- Läuft Discord beim Spielstart noch nicht (oder wird neu gestartet), probiert der Worker alle **`15 s`** (`kDiscordReconnectMs`) leise im Hintergrund neu.

---

## 2. S13.2 — GTA-VI-Anzeige, Charakter-Badge & Artwork-Keys

In `SET_ACTIVITY` übermittelt LuzLink:
- **`status_display_type`** (`[discord] status_display=0|1|2`):
  - `0` (*Spielname*): Standardanzeige der Discord-Application (z. B. *Grand Theft Auto VI*).
  - `1` (*Zustand* / `state`): z. B. *„Zu zweit in Vice City“* direkt in der Mitgliederliste.
  - `2` (*Details* / `details`): z. B. *„Auf der Flucht (★★★☆☆☆)“* direkt in der Mitgliederliste.
- **Großes Motiv (`assets.large_image` + `large_text`):**
  - `gtavi_coop` (Standard / Freeroam / Lobby)
  - `gtavi_story` (Story-Mission & Zwischensequenz)
  - `gtavi_heist` (Ladenüberfall S6.1)
  - `gtavi_chase` (Polizei-Verfolgung S3.4)
  - Tooltip (`large_text`): `LuzLink Koop v0.16 · Story-Modus` / `LuzLink Co-op v0.16 · Story Mode`
- **Kleines Charakter-Badge (`assets.small_image` + `small_text`, abschaltbar über `show_character=0`):**
  - `char_jason` → *„Spielt als Jason Duval“*
  - `char_lucia` → *„Spielt als Lucia Caminos“*
  - Wechselt automatisch live bei `T`-Rollentausch (`S1.5` / `S2.1`).
- **Sitzungs-Timer (`timestamps.start`):** UTC-Startzeitpunkt der laufenden Koop-Sitzung (bzw. Spielstart im Solo-Modus).

> **Eigene Discord Application ID / Artwork hochladen:** Im [Discord Developer Portal](https://discord.com/developers/applications) eine Application anlegen (Name z. B. `Grand Theft Auto VI`), unter *Rich Presence → Art Assets* die Keys `gtavi_coop`, `gtavi_story`, `gtavi_heist`, `gtavi_chase`, `char_jason` und `char_lucia` hinterlegen und die 17–20-stellige Application ID in `LuzLink.ini` unter `[discord] app_id=` (oder im Luz-Menü unter *Discord*) eintragen.

---

## 3. S13.3 — Live-Aktivitäten nach Priorität & Party-Größe

`deriveDiscordPresence()` übersetzt den aktuellen `View`-Zustand deterministisch in `details`, `state` und `party`:

| Priorität | Bedingung | Beispiel-Anzeige (`details`) | `party.size` |
|---|---|---|---|
| — | Keine Sitzung (Solo) | `Grand Theft Auto VI · Story-Modus` | *(keine Party)* |
| — | Host wartet auf Mitspieler | `Wartet auf Koop-Partner` | `[1, 2]` (`privacy: 0`) |
| 1 | Niederschlag / Wiederbelebung (`S5.8`) | `Am Boden — wartet auf Wiederbelebung!` / `Wird gerade wiederbelebt` / `Belebt Koop-Partner wieder` | `[2, 2]` |
| 2 | Zwischensequenz / Story-Mission (`S8.2` / `S8.7`) | `In Zwischensequenz` / `Story-Mission zu zweit` | `[2, 2]` |
| 3 | Ladenüberfall (`S6.1`) | `Raubt gemeinsam einen Laden aus` | `[2, 2]` |
| 4 | Polizei-Verfolgung (`S3.4`) | `Auf der Flucht (★★★☆☆☆)` (`1–6` Sterne) | `[2, 2]` |
| 5 | Gemeinsames Fahrzeug / Luft / Wasser (`S4.2` / `S4.7`) | `Im Helikopter über Vice City` / `Im Flugzeug über Leonida` / `Im Boot vor Vice City unterwegs` / `Drive-by in Vice City` / `Zu zweit im selben Fahrzeug` | `[2, 2]` |
| 6 | Werkstatt / Safehouse / Laden / Nebenaktivität / Innenraum (`S7` / `S9`) | `Tunt in der Werkstatt` / `Im Safehouse` / `Beim Einkaufen` / `Nebenaktivität zu zweit` / `Im Innenraum unterwegs` | `[2, 2]` |
| 7 | Freeroam (`S3` / `S9.1`) | `Getrennt in Leonida unterwegs` (`> 320 m`) bzw. `Freeroam mit Jason/Lucia` (+ `· Pausiert` bei `S1.7`) | `[2, 2]` |

- `party.id` wird per **SHA-256** aus dem Sitzungs-Salt abgeleitet (`lzp_<24 hex>`) und leakt niemals den rohen Schlüssel oder Einladungscode.
- Bei `party.size == [2, 2]` (Sitzung voll) wird `secrets.join` **automatisch weggelassen**.

---

## 4. S13.4 — Discord-Spieleinladungen, Ask-to-Join & 1-Klick-Direktbeitritt

Standardmäßig aktiv (`[discord] allow_join=1`, `party.privacy = 0` privat):

1. **Grüne Spieleinladung im Chat (`+ → Zum Spielen einladen`):**
   - Sobald der Host wartet (oder in F4 auf **„Discord-Einladung bereitstellen“** klickt) und der S1.10-Einladungscode (`LZ-…`) bereitsteht, setzt LuzLink `party = {id, size: [1, 2], privacy: 0}` und `secrets.join = <LZ-…>`.
   - Discord schaltet sofort die grüne Spieleinladungs-Karte frei; `buttons` werden dabei nie gleichzeitig gesendet (Discord-Regel).
   - Ist `allow_join=0`, entfällt `secrets` komplett und es wird stattdessen ein neutraler Info-Button angezeigt.
2. **„Beitritt anfragen“ (`ACTIVITY_JOIN_REQUEST`) direkt im Spiel annehmen/ablehnen:**
   - Nach `READY` abonniert LuzLink automatisch `ACTIVITY_JOIN` und `ACTIVITY_JOIN_REQUEST`.
   - Geht eine Beitrittsanfrage ein, zeigt `luzui` sofort einen Toast an und F4 → *Sitzung* blendet ganz oben **„Discord-Anfrage annehmen: <Name>“** / **„ablehnen“** ein (TTL `60 s`; danach automatisches `CLOSE_ACTIVITY_REQUEST`).
   - *Annehmen* sendet `SEND_ACTIVITY_JOIN_INVITE` → Discord stellt dem Freund den `LZ-…`-Code direkt zu.
   - Optional über `[discord] auto_accept_friends=1` vollautomatisch ohne F4-Klick.
3. **1-Klick-Direktbeitritt beim Gast (`ACTIVITY_JOIN`):**
   - Jeder eingehende `secret`-Wert wird strikt durch `validateDiscordJoinSecret()` (Länge `10..256`, nur Alphanumerik/`-`, gültige S1.10-`decodeInvite()`-Crockford-Base32 + CRC-16-Prüfsumme + nicht-leere Adressliste) geprüft.
   - Manipulierte oder ungültige Strings werden verworfen (`invalidSecrets++`) — valide `LZ-…`-Codes landen sofort in `Bridge::push(Cmd::Join)` und starten automatisch den verschlüsselten S1.10-Beitritt + `SkyCam`-Anflug.

---

## 5. S13.5 — Kaltstart-Beitritt (`discord-<appid>://`) & Datenschutz

### Kaltstart-URI ohne Admin-Rechte (`HKCU`)
Über **F4 → Einstellungen → Kaltstart-URI registrieren (S13.5)** trägt LuzLink **ausschließlich unter `HKCU`** ein:
- Schlüssel: `HKCU\Software\Classes\discord-<appid>\shell\open\command`
- Skript: `mods\Luz\LuzLink\discord-launch.ps1`
- Funktion:
  1. Extrahiert ggf. einen `LZ-…`-Code aus dem URI-Parameter und schreibt `mods\Luz\LuzLink\pending-discord-join.txt` (`code=...`, `ts=<unix>`, `source=discord-uri`, **TTL 180 s**).
  2. Läuft `game_scarlett_master.exe` bereits, beendet sich der Wrapper sofort (die laufende IPC-Pipe übernimmt `ACTIVITY_JOIN`).
  3. Läuft das Spiel noch nicht, startet der Wrapper `[discord] launch_cmd` (oder automatisch `AmericasLauncher.exe`).
  4. Sobald der Spieler im geladenen Spiel `3 s` in der Welt steht, liest & **löscht sofort** `DiscordRpc::consumePendingJoinFile()` die Datei und verbindet vollautomatisch per `Ghost::join()` (Vorrang vor `S1.7` `resume()`).
- Ein weiterer Klick auf denselben F4-Eintrag entfernt den `HKCU`-Schlüssel rückstandsfrei.

### INI-Konfiguration (`mods\Luz\settings\LuzLink.ini`)
```ini
[discord]
enabled=1
allow_join=1
auto_accept_friends=0
show_character=1
show_activity=1
show_partner=0
status_display=0
app_id=1359482071638294528
launch_cmd=
```

---

## 6. Offline-Prüfung ohne installiertes Discord

1. **Core-Unit-Tests (`tests/discord.inc`):**
   ```powershell
   build\s13\Release\coretest.exe
   ```
   Prüft IPC-Framing (inkl. Truncation/Oversize/Ungültige Opcodes), JSON-Escape & Fuzzing, alle 7 Prioritätsstufen der Live-Aktivitäten, Datenschutz-Schalter, `5 s`-Rate-Limit & `60 s`-Request-TTL über `uint32_t`-Überlauf, `LZ-…`-Validierung und `pending-discord-join.txt`-TTL (`180 s` vs. `181 s`).
2. **Lokaler Windows-Named-Pipe-Simulator (`tools/test-discord.py`):**
   ```powershell
   python -I tools\test-discord.py build/s13
   ```
   Simuliert `\\.\pipe\luzlink-test-discord-<pid>-*` per Win32 `CreateNamedPipeW`, startet `fakepeer.exe --scenario discord` dagegen und verifiziert Ende-zu-Ende: `HANDSHAKE → READY → SUBSCRIBE`, `SET_ACTIVITY` (`[1,2]` + `LZ-…` sowie `[2,2]` Polizei-Verfolgung `★★★☆☆☆` ohne `secrets`), `ACTIVITY_JOIN_REQUEST → SEND_ACTIVITY_JOIN_INVITE / CLOSE_ACTIVITY_REQUEST`, `ACTIVITY_JOIN` (Junk abgewiesen + valider `LZ-…` als `DISCORD_AUTO_JOIN` übergeben) sowie `SET_ACTIVITY: null` beim Beenden.
