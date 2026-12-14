# LuzLink: was im Spiel zu testen ist

Die eine Liste, aus der du weißt, was als Nächstes zu tun ist. Sie wird nach jedem Testabend und jeder neuen Version
aktualisiert: **Oben steht immer nur, was jetzt dran ist.** Darunter der Weg bis zum fertigen Koop, was wir dafür
brauchen, und ganz unten alles Erledigte mit Ergebnis.

Ergebnisse: schreib sie einfach in den Chat (Text, Bild vom Statusfeld). Sie werden hier und in `docs\research\`
eingetragen. **Konsolentests fahre ich selbst**, solange das Spiel läuft (über `mods\Luz\dev\LuzConsole.run`, Dev-Modus);
du sagst mir nur, was du siehst.

**Stand:** LuzLink **`0.19.2`** (Protokoll 5: **`0.19.1` + Live-Fixes `OV-28` Wanted-Ping-Pong & `OV-29` Auto-Einstieg** · **`12.290` Offline-Checks `0 failed`** · **alle `35 / 35` Automatik-Suiten (`tools/test-*.py`) in einem Durchlauf `ALL PASSED`** · `audit-natives.py --strict-abi`: **`500 / 500` YSC-bestätigte Hashes (`84` Dateien, `1.578` Call-Sites), `0` Fehler** · `LuzHook.dll` (`2.242.048` B) mit `luzhook\tools\test.ps1` `all passed`!). Laufende Qualitätsprüfungen stehen in [öffentlicher Prüfstand](release-checks.md), der Gesamtplan in [masterplan.md](masterplan.md).

### Erster echter 2-PC-Abend (13.12., 23:17 bis 23:37, `0.17.0`, du als Gast): Befunde aus deinem `LuzHook.log`

| Befund | Zahlen | Status |
|---|---|---|
| Ruckler beim Spawnen geteilter Autos und Passanten | 65 Ticks über `50 ms` (Median `193 ms`, max. `699 ms`, zusammen `14,3 s`); 63 davon direkt nach einem Spawn, `98 %` der Zeit in `shared`; 571 Spawns | im Code behoben (14.12.), im Spiel offen: `LT1` |
| Einladungscode verbindet nicht | zweimal ohne Verbindung abgebrochen (22:41, 23:15), erst die direkte IP ging. Ursache: Code veraltet (Adressen beim Erzeugen eingefroren, Host hatte neu geöffnet bzw. neuen Port/Router-Zuordnung) | Ersatz gebaut: Räume mit 6 Ziffern (14.12., `S1.11`), im Spiel offen |
| `DESYNC` Spiegel-Abweichung | `7,3 m` (23:22, automatisch abgeglichen) und `8,8 m` (23:30) | offen |
| Pause-Meldung flackert beim Weiterspielen | „spielt weiter / hat pausiert / spielt weiter“ innerhalb von Millisekunden, dreimal | offen |

**Ruckler allein nachstellen (`LT1`):** Spiel schließen, installieren (beide Dateien, `-BuildDir build`), Story laden, dann den Fakepeer als Host starten und im Spiel als Gast mit `127.0.0.1:27335` verbinden. Er hält 24 Autos und Passanten um dich und tauscht alle 2 s einige aus.

```powershell
powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build
```

```powershell
build\Release\fakepeer.exe --listen --port 27335 --scenario stress
```

Bestanden, wenn: Figur, Autos und Passanten beim Nachrücken nicht mehr kurz einfrieren, in `mods\Luz\LuzHook.log` kaum noch `PROF slow tick` mit großem `shared=` oder `draw=` steht und keine verwaisten Autos liegen bleiben. Danach auch einmal tauschen (**T**), ein Garagenauto rufen und eine Granate vom Partner werfen lassen.

**Noch gebraucht:** das `LuzHook.log` deiner Freundin von diesem Abend (`mods\Luz\LuzHook.log`, nach einem Neustart unter `mods\Luz\crash\<Datum-Uhrzeit>\`).

### Jetzt dran: Live-Abnahme `0.19.2` (`OV-28`/`OV-29` + Räume `R1–R12`, `S1.11`/`S1.11b`)

Gebaut & verifiziert in `0.19.2` (`build`, 14.12., inkl. `OV-28` Fahndungs-Ping-Pong-Fix, `OV-29` Einstiegs-/Kollisions-Fix sowie allem aus `0.19.1`): `coretest` `12.290 passed, 0 failed`, alle `35 / 35` `tools/test-*.py` grün, Native-Audit `500 / 500` (`0` Fehler). **Im Spiel (`FIX28`, `FIX24`, `R1–R12`) testen:** Spiel schließen, dann:

```powershell
powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build
```

| # | Test | Bestanden, wenn |
|---|---|---|
| R1 | F4 öffnen | Tabs **Spielen · Koop · Verbindung · Einstellungen · Diagnose**; „Spielen“ zeigt oben Raum erstellen / Raum beitreten, darunter „Andere Wege“ |
| R2 | allein: **Raum erstellen** | großer sechsstelliger Code, Enter kopiert ihn; Diagnose → „Verbinden“ zeigt nach ein paar Sekunden `DHT n Knoten` mit n > 0 |
| R3 | allein, zweiter Prozess: `build\Release\fakepeer.exe --scenario invite --room <dein Code>` | „room found“ im Fenster, im Spiel verbunden, Pfad `LAN`/`Direkt`, **Schlüssel geprüft** |
| R4 | 2 PCs: A erstellt, B tippt den Code | verbunden in unter ~10 s, B fliegt zu A; danach bei beiden „… ist jetzt in deiner Freundesliste“ |
| R5 | 2 PCs: beide verlassen, dann drückt jeder im F4 auf den Namen des anderen | verbunden ohne Code (egal wer zuerst drückt) |
| R6 | falscher Code (eine Ziffer anders) | „Sucht Raum …“ bleibt, es verbindet nie; „Abbrechen“ beendet es sauber |
| R7 | Host startet das Spiel während der Sitzung neu | Raum kommt unter demselben Code zurück (`resume`), Gast verbindet wieder |
| R8 | 2 PCs, schon Freunde: beide im Spiel, keiner hostet | nach spätestens ~30 s steht der andere im F4 als **online** (grün), Meldung „… ist online“ |
| R9 | A hostet (irgendwie), B schaut ins F4 | B sieht A als **hostet**; Enter bei A → verbunden ohne Code |
| R10 | beide online, A drückt auf B | B bekommt „… möchte mit dir spielen“; B nimmt im F4 an → einer hostet, der andere tritt von selbst bei. Nochmal mit „Ablehnen“: A sieht „… hat abgelehnt“ |
| R11 | A hostet, B nur online: A lädt B im F4 unter „Freund einladen“ ein | B: „… lädt dich ein“, Annehmen → B tritt A bei |
| R12 | B schließt das Spiel | bei A nach ~35 s wieder **offline** |

Dabei bitte aus `mods\Luz\LuzHook.log` die Zeilen mit `room:` und `friends:` mitschicken. Für R8–R12 müsst ihr
vorher einmal zusammen gespielt haben (dann seid ihr Freunde); in den Einstellungen muss bei beiden „Freunden zeigen,
dass ich online bin“ an sein (Standard).

### Abnahme-Zähler (S12.9 Backlog-Übersicht, Stand 2026-12-14)

| Kategorie | Anzahl | Hinweis |
|---|---|---|
| **Offline-Checks (`coretest.exe`)** | **`12.279` bestanden (`0` Fehler)** | inkl. `room.inc`/`friendnet.inc`, `entities.inc`/`wanted.inc`/`damage.inc`/`population.inc` (`EntitySync` 512 & CombatTarget), `dialogue.inc`, `coretest.cpp`, `storycoop.inc`, `worldstate.inc`, `vehowner.inc`, `verbinden.inc`, `phonetrade`, `companion.inc`, `resync.inc`, `s28s8.inc`, `discord.inc`, `presentation.inc`, `interaction.inc` (`S14 V2`), `mapui.inc`, `preflight.inc`, `perf.inc` |
| **Automatisierte 2-Prozess-Suiten (`tools/test-*.py`)** | **`35 / 35 ALL PASSED`** | im einmaligen Gesamtlauf alle 35 Suiten grün (`0 failed`, inkl. neu `test-room.py` sowie `test-appearance.py`, `test-gestures.py`, `test-dialogue.py`, `test-s28s8.py`, `test-storycoop.py`, `test-worldstate.py`, `test-vehowner.py`, `test-phonetrade.py`) |
| **Native-Audit (`tools/audit-natives.py --strict-abi`)** | **`500 / 500` YSC-Natives (`84` Dateien, `0` Warnungen)** | `0` Blacklist, `0` Unresolved, `0` unconfirmed, `0` Source-ABI-Warnungen |
| **Im Spiel bestätigt (Archiv + Phase 0 + 14.12.)** | **`112+` (`T01–T85`, `H01–H03`, `V01–V05`, `ST01–ST04`, `PR02/04`, `CH11`, `D01/02/04`, `RS01/02`, `IN01/02`)** | Vitalwerte, Fern-Streaming, Eigenständigkeit, Randpfeile, Diagnose-Tab, Desync-Erkennung/Resync & 1-Klick-Skripte vom Projektleiter bestätigt |
| **Offene Live-Test-Zeilen in dieser Liste** | **`~219` Detailzeilen** *(gebündelt im 4-Stufen-Plan §0)* | über den **4-Stufen-Master-Testplan (§0)** in einem Fluss abnehmbar |

### Pflicht-Vorbereitung vor dem Start der Tests (1 Minute, wichtig!)

1. **Aktuell auf `0.19.2` aktualisieren** (`LuzHook.dll` `2.242.048` B und `LuzLink.asi` `4.634.624` B — **beide PCs müssen auf `0.19.x` sein!**), bei geschlossenem GTA VI:
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build
   ```
2. **Alte Test-Drosseln in `mods\Luz\settings\LuzLink.ini` zurücksetzen:**
   - In **F4 → Einstellungen → Upload-Grenze** wieder auf **`aus`** (`upload=0`) stellen (in deiner `LuzLink.ini` klebt noch `upload=16` aus Test `T84`!).
   - Simulierte Geist-Leitung mit **F11** auf **`perfect`** (`net=0`) stellen (steht aktuell noch auf `net=2`).
3. **Immer mit gesichertem Spielstand testen:** LuzHook sichert beim Start automatisch; zusätzlich sichern `S2.1` (`before-luzlink-body`) und `S8.1` (`before-luzlink-story` + `H10` `READONLY`-Guard) vor jedem Wechsel. Dev-Modus an (`dev=1` in `mods\Luz\settings\LuzHook.ini`), Konsole mit `` ` ``.

**Tasten:** **F4** Koop-Karte · **T** / Steuerkreuz links (halten) Charaktertausch · **Y** In-Game-Chat · **B** (`2× B`) 3D-Ping / Gefahren-Ping · **E** (2 s halten) Partner wiederbeleben · **Umschalt+F11** Hände hoch/runter · **F9** Geist an/aus · **F10** Modus (`P2 velocity`) · **F11** simulierte Leitung · **Shift+F9 / Shift+F10** `.lzlg`-Aufnahme / Wiedergabe.

---

## 0. Der perfekte 4-Stufen-Master-Testplan (`0.19.2`)

Statt 238 Einzelzeilen einzeln abzuarbeiten, prüfen diese **4 aufeinander aufbauenden Stufen** das gesamte Projekt von `S1` bis `S16` systematisch durch. Die Einzelzeilen (`D01..`, `CP01..`, `RB01..`, `SC01..`, `DC01..`, `PT15-01..` usw.) stehen ab Abschnitt 1 als exakte Detailreferenz. Nach jeder In-Game-Stufe drückst du einmal **`F4 → Diagnose → Diagnose-Bericht speichern`** — der Overseer wertet `diag-*.txt`, `netlog-*.csv` und `LuzHook.log` direkt für dich aus!

### Stufe 1 · Automatisches Offline- & 2-Prozess-UDP-Gate (~3–9 Min, ohne Spiel)

```powershell
& .\build\Release\coretest.exe
python -I tools\audit-natives.py --strict-abi
Get-ChildItem tools\test-*.py | Sort-Object Name | ForEach-Object {
    Write-Host ">>> $($_.Name)" -ForegroundColor Cyan
    python -I $_.FullName build
    if ($LASTEXITCODE -ne 0) { throw "FAILED: $($_.Name)" }
}
```
- **Bestanden, wenn:** `coretest: 12290 passed, 0 failed`, `audit-natives.py --strict-abi` `0` Warnungen über `500 / 500` YSC-bestätigte Hashes (`84` Dateien) und alle **35/35** `tools/test-*.py`-Suiten grün durchlaufen (`0.19.2` ✓).

### Stufe 2 · Der natürliche 1-PC-Alltagstest mit dem NEUEN autonomen Begleiter-`fakepeer` (~15–20 Min)

Starte ein einziges Fenster **ohne `--scenario`** (`.\build\Release\fakepeer.exe --listen --port 27320 --verbose`, optional `--assist-combat`) und tritt im Spiel über `F4 → Beitreten → 127.0.0.1 27320` bei:

| Block | Dauer | Was du im Spiel ganz natürlich machst | Bestanden, wenn … | Deckt ab |
|---|---|---|---|---|
| **2.1 Beitritt, Rollen, SkyCam & Discord** | ~2 Min | Mit gezogenen Waffen beitreten; eigenes Discord-Profil & `F4 → Diagnose` prüfen. | `SkyCam`-Flug mit Farbfilter + 3-Hop-Whoosh (`FX01`), nahtlose Umwandlung in die andere Hauptfigur mit allen Waffen (`T86`), sanftes Puppen-Alpha-Fade (`FX04`), Discord zeigt *Grand Theft Auto VI* + Charakter-Badge + `2 von 2` (`DC01–DC03`), Frame `< 1,0 ms` & `Bridge: LuzHook-SDK` (`D01`). | `S1`, `S2.1`, `S11`, `S13` |
| **2.2 `< 20 m` Eigenständigkeit, Blick, Stimme & Tausch** | ~3 Min | `< 18 m` um den Bot laufen/springen, vor sein Gesicht stellen, `F4 → Test-Sprachzeile senden`, `Umschalt+F11`, neben ihm **`T` halten**. | Bot spiegelt **keine** Sprünge/Schritte (`CP01`), dreht Kopf weich mit Augenkontakt (`LK01`), spricht hörbar (`LK03`), tauscht bei `T` sauber Jason ↔ Lucia am Ort (`T75`) + Discord-Badge wechselt live! | `S12.4*`, `S2.4–S2.8`, `S1.5` |
| **2.3 `>= 20 m` Brotkrumen-Nachlauf** | ~2 Min | `25–40 m` um eine Häuserecke oder Treppe wegsprinten und stehenbleiben. | Ab `20 m` folgt der Partner deiner echten Boden-Brotkrumenspur um die Ecke (`CP02`), bremst ab `6 m` auf `Walk` und stoppt ruhig bei `~3,2 m`. | `S12.4*`, `S2.3` (`OV-02`) |
| **2.4 Echtes Mitfahren, Radio & Sitztausch** | ~4 Min | In ein Auto steigen & kurz warten → losfahren → Radio/Licht/Hupe → `F4 → Fahrersitz tauschen` → anhalten & aussteigen. | **Kein zweites Spiegelauto!** Partner läuft zur Beifahrertür, steigt per echtem `S4.2` (`SeatClaim/SeatGrant`) ins **selbe** Auto (`CP03`, `VH01`), übernimmt beim Sitztausch das Steuer (`VH03`) und steigt `0,6 s` nach dir per `SeatRelease` wieder mit aus. | `S3.1`, `S4.1–S4.6`, `S12.4*` |
| **2.5 Innenräume & Portal-Tracker** | ~2 Min | Gemeinsam in einen begehbaren Laden/Motel/Bar gehen und durch einen zweiten Raum laufen. | Tür öffnet synchron (`WP01`), Partner folgt nach drinnen und **bleibt hinter Türschwellen durchgehend sichtbar** (`PR02` `FORCE_ROOM_FOR_ENTITY` + `PIN_INTERIOR`). | `S9.2`, `S3.5`, `S12.4*` |
| **2.6 `B`-3D-Pings, Randpfeile & `Y`-Chat** | ~2 Min | Mit `B` Straße & fahrendes Auto anpingen, `2× B` (Gefahr), Kamera 180° wegdrehen; `Y` drücken und `Test äöü` senden. | 3D-Diamant + Ton (`CH09`), klebt am fahrenden Auto (`CH10`), Rand-Kompasspfeile bei Off-Screen (`CH11`), Chat sperrt Spieltasten & Bot antwortet `re: Test äöü` (`CH03`). | `S10.1–S10.8*` |
| **2.7 Kampf & automatisches Wiederbeleben** | ~3 Min | Schießerei mit Polizei/NPCs starten und dich niederschießen lassen (`S5.8`). | Vor-`Wasted`-Niederschlag greift (`C07`); **Begleiter-Bot sprintet zu dir, kniet 2 s und belebt dich automatisch mit 50 % LP + smaragdgoldenem Impuls wieder (`CP04`, `C08`, `FX05`)!** | `S3.4`, `S5.1–S5.10`, `S12.4*` |
| **2.8 Hot-Reload & Diagnose-Bericht** | ~1 Min | `F4 → Diagnose → Netz-Log (CSV)` + **`Diagnose-Bericht speichern`**, danach **`Einfg`**. | `diag-*.txt` & `netlog-*.csv` geschrieben (`D04`), `Einfg` räumt Puppe, Blips & Discord-Status in `< 0,5 s` ohne Crash ab (`T67/T68`, `DC08`). | `S1.9`, `S12.10` |

### Stufe 3 · Gezielte 1-PC-Spezialszenarien für Welt, Überfälle, Wirtschaft & Story (~15 Min)

| Block | Dauer | `fakepeer`-Start & Port | Was du prüfst | Deckt ab |
|---|---|---|---|---|
| **3A · Verkehr, Polizei, Explosionen & Fernbetrieb** | ~3 Min | Port `27329` `--scenario traffic` (danach `wanted`, `explosion`) + Port `27335` `--scenario far_cycle` | Kein doppelter Gast-Verkehr (`TR01`), `3★` ohne doppelte Gast-Polizei (`W01`), genau eine Explosion + TTL-Feuer (`EX01`), `> 320 m` Puppen-Parken + 1-Hz-Fernblip (`ST01–ST03`). | `S3.3–S3.10`, `S9.1` |
| **3B · Koop-Ladenüberfall (`S6`)** | ~3 Min | `fakepeer --listen --port 27332 --scenario robbery --verbose` | Gemeinsame Bedrohung (`1,5×`), Geiseln, **atomarer 50/50-Beute-Split** in `currency_cash` (`setStoryCash`!) & `0★`-Flucht im Versteck. | `RB01–RB06` |
| **3C · Wirtschaft, Läden, Waffen-Mods & Garage (`S7`)** | ~3 Min | `fakepeer --listen --port 27333 --scenario shops --verbose` (danach `economy`) | Gast-Koop-Profil schützt Solo-Geld (`EC01`), `500 $`-Transfer (`EC02`), Schalldämpfer/Taschenlampe an Puppe (`LA02`), Werkstatt-Reparatur (`LA03`) & 4-Slot-`garage.ini` (`LA06`). | `EC01–EC06`, `LA01–LA06` |
| **3D · Story-Koop, Save-Guard, Cutscenes & Dialoge (`S8`)** | ~4 Min | `fakepeer --listen --port 27334 --scenario storycoop --verbose` (danach `mission`, `dialogue`, `story`) | `H10` `READONLY`-Save-Guard & Host-Save-Transfer (`ST01`, `SC02`), Gast-Solo-Missionen still (`M01`), Cutscene-Skip-Abstimmung (`SC04`), 4 gelbe Ziele + *„Zum Missionsziel fliegen“* (`SC05`), 20-Hz-Zuschau-Kamera (`SC06`), Untertitel & Telefon-Banner (`DG01`). | `ST01–ST85`, `M01–M06`, `SC01–SC06`, `DG01–DG08` |
| **3E · Desync-Selbstheilung & Discord-Invite (`S12.6*` & `S13`)** | ~2 Min | Port `27315` `--scenario resync --loss 10` + echtes Discord | Automatische `Ev::Resync`-Heilung nach 2× `DESYNC` (`RS01`), grüne Discord-Einladungskarte `+ → Zum Spielen einladen` (`DC04`) & Kaltstart-URI (`DC07`). | `RS01–RS02`, `DC04–DC08` |

### Stufe 4 · Der echte 2-PC-Abend & erste gemeinsame Story-Mission (`T42` + Phase C/D, ~30–45 Min)

1. **1-Klick-Install beim Mitspieler (`IN02`):** Nur **`dist\LuzLink-v0.19.2-win64.zip`** schicken → entpacken → Doppelklick **`Install-LuzLink.cmd`** (erkennt VODKA + Build `1.0.2.1`, installiert `LuzHook.dll` + `LuzLink.asi`, öffnet Firewall `UDP 27314–27340` für **Privat & Öffentlich**, registriert Discord-URI).
2. **1-Klick-Beitritt über Discord (`DC04–DC07` / `S1.10`):** Host startet `F4 → Hosten` → schickt in Discord über `+ → Zum Spielen einladen` die grüne Karte → Mitspieler klickt in Discord auf **„Beitreten“** → Sicherheitscode vergleichen.
3. **20 Min Freeroam + 20 Min echte Story-Mission zu zweit:** Gemeinsam fahren/tauschen (`S4`), Laden überfallen + 50/50-Beute + Polizeiflucht (`S6` + `S3.4`), Laden/Innenraum (`S7` + `S9.2`), `B`-Pings & `Y`-Chat (`S10`), Wiederbeleben (`S5.8`), dann eine komplette Story-Mission vom Host-Start über Cutscene & Ziele bis zum `SaveCheckpoint` (`S8`) durchspielen und auf **beiden** PCs `Diagnose-Bericht speichern`!

---

## 1. Detailprüfungen nach Subsystem (Referenz bis `0.13.0`)

Reihenfolge ist Absicht: das Wichtigste zuerst. Geist an (F9), Modus P2. Ist Jason in der Welt, nimmt LuzLink
ihn; ist er geparkt, seinen eigenen (Statusfeld: „the game's“ oder „spawned“). Beides zählt, ideal einmal jeder.

| # | Was tun | Worauf achten, was mir schicken | Ergebnis |
|---|---|---|---|
| T63 | **F4** drücken | Kommt die neue Karte im Luz-Design (Glas, Neon, Skyline, Tabs Sitzung/Verbindung/Einstellungen)? Schließt sie Luz (F3) bzw. LuzMenu (F2), und umgekehrt? Pfeile, Bild↑/↓, Enter, Esc gehen? | Karte kommt im Luz-Design (Screenshot 23:13). Gefunden: Die HUD-Anzeigen von LuzMenu (Leben, Ausdauer, FPS) lagen darüber, behoben (LuzMenu blendet sie jetzt unter jeder Luz-Karte aus). Kopf heißt jetzt „luz LINK“. Die Hyper-V-Adresse 172.27.x ist raus. **Nochmal ansehen** |
| T64 | Sitzung → Beitreten: `127.0.0.1 27320` tippen, Enter (Fake-Host läuft) | Flug wie bisher, du landest bei Jason. Oben links die **Statusanzeige** (verbunden, Ping), über Jason das **Namensschild** „fakepeer · 4 m“. Tab Verbindung: Ping, Verlust 0 %, **AES-256-GCM**, **Sicherheitscode** (gleich wie in der fakepeer-Konsole, ich vergleiche) | **Bestanden** (23:20): verbunden, fakepeer 4 m daneben, Ping 71 ms, Verlust 0 %, AES-256-GCM · P-256. Sicherheitscode **079 450** in Karte und fakepeer-Konsole gleich. Gefunden: hinter „fakepeer“ stand ein einsamer Punkt (fakepeer hat keine Figur), behoben |
| T65 | Verbindung → **Kanal testen**, Enter | Nach kurzer Zeit „bestanden“ und im Detail „201 of 201 back in order, 64 KB intact, … ms“? Meldung oben rechts? | **Bestanden** (23:30): „201 of 201 back in order, 64 KB intact, 312 ms there and back“, Ereignisse ein 403 / aus 403, 8 neu gesendet. Gefunden: das Ergebnis war Englisch, jetzt Deutsch |
| T66 | Mit dem **Pad** in der F4-Karte: Steuerkreuz hoch/runter, links/rechts, LB/RB, B | Hoch/runter geht genau eine Zeile in die richtige Richtung? Links/rechts und LB/RB wechseln den Tab? B geht erst zurück zu „Sitzung“, dann zu? Vorher (23:25) zählte jeder Pad-Druck doppelt, darum wirkte alles verdreht, und B schloss sofort | |
| T67 | LuzLink neu laden, während du verbunden bist und die F4-Karte offen ist | **Bestanden** (23:31, von mir per Konsole): fakepeer meldet sofort „the other player left“ (vorher erst nach 5 s Stille), Jason gelöscht („deleted 1 entities“), kein UDP-Port mehr offen, nur die neue LuzLink-Kopie geladen. Karte zu, Tasten gehen (du, 23:33). **Gefunden: Lucia blieb stehen.** LuzHook verweigerte beim Neuladen seine eigenen Spielbefehle („called outside a script fiber: refused“), das Aufräumen lief also nie. Nachgestellt mit Geist + Neuladen (23:36). Behoben in LuzHook.dll, wirkt nach Spielneustart → T68 |
| T68 | **Nach einem Spielneustart** (neue LuzHook.dll): F9 an (Lucia erscheint), dann **Einfg** | Ist Lucia danach weg? Im LuzHook.log steht „removed 1 entities“ und kein „refused“. Das Spiel löscht eine Lucia nicht (DELETE_ENTITY greift bei ihr nicht), LuzHook versteckt sie dann und räumt sie weg | |
| T69 | Beitreten `127.0.0.1 27320` (alles gleich), dann Verbindung → **Kompatibilität** | Fünf Zeilen, alle grün: Spiel-Build „gleich“, LuzLink „gleich · 0.7.0“, LuzHook „gleich · 1.0.0“, Figuren „du Jason · Partner Lucia“, Mods „gleich (3)“? | **Bestanden** (2026-12-12, ~23:55) |
| T70 | Verlassen, beitreten `127.0.0.1 27321` (nur Hinweise) | Verbunden, Zustand „VERBUNDEN · 4 HINWEISE“, Meldung „Hinweis: ihr spielt beide Jason …“. LuzLink 0.7.0/0.7.3, LuzHook 1.0.0/1.0.1, Figuren und Mods gelb. Bei Mods im Detail: „LuzMenu: 1.0.0 / 1.1.0“, „Trainer: fehlt / 2.0“? | **Bestanden** (2026-12-12, ~23:55) |
| T71 | Verlassen, beitreten `127.0.0.1 27322` (LuzLink 0.6.0) | Kein Flug, Zustand „ABGEWIESEN“, rote Meldung: „Der Host hat LuzLink 0.6.0, du 0.7.0. Beide brauchen dieselbe Version.“ Ruft danach nicht weiter an? | **Bestanden** (2026-12-12, ~23:55) |
| T72 | Sitzung verlassen, beitreten `127.0.0.1 27323` (anderer Build) | „Der Host spielt Spiel-Build 1700000000, du 1794606036. Beide brauchen dasselbe Spiel-Update.“? | **Bestanden** (2026-12-12, ~23:55) |
| T73 | Per Konsole (von mir): eigene Lucia erzeugen, `_CHANGE_PLAYER_TO_PED` auf sie, dann zurück auf die Jason des Spiels | **Bestanden** (2026-12-12, 23:56): beide Richtungen `true`, du warst Lucia („wurde gewechselt“). Offen: lief Steuerung, Kamera, HUD, Waffenrad als Lucia normal? |
| T74 | Als **Jason** `127.0.0.1 27320` beitreten (der Fake-Host ist auch Jason) | Nach dem Flug bist du **Lucia**, der Mitspieler daneben ist Jason. Meldung „Du bist Lucia, Jason spielt dein Mitspieler“. In der Karte unter Sitzung: Figuren „du Lucia · Partner Jason“. Steuerung, Kamera, HUD normal? | **Bestanden** (00:15–00:25): Rollen beim Beitreten richtig |
| T75 | Neben dem Mitspieler (unter 3,5 m): unter dem Namensschild steht „T halten · Charakter tauschen“. **T halten** | Die Pille füllt sich, dann „Wartet auf Jason · 20 s“. Nach 2 s stimmt der Fake-Host zu: **du bist Jason**, der Mitspieler wird Lucia. Meldung „Getauscht“. Deine Waffe in der Hand kam mit? | Teilweise (00:15): Tausch klappt. Gefunden: Lucia→Jason ergab einen **zweiten Jason** statt Lucia (eine Puppe aus der Story-Figur, nach der Freigabe wieder gezeigt). Beim Tausch kurz **an der Decke** und beide teleportiert (SET_ENTITY_COORDS hebt an). Umgebaut (00:19): **die Körper werden getauscht**, nichts erzeugt oder gelöscht, an derselben Stelle. **Bestanden nach dem Umbau** (00:25, „klappt super“): beide Richtungen, gleiche Stelle, je eine Lucia und ein Jason |
| T76 | Selbst über das Spiel die Figur wechseln (wie sonst) | LuzLink setzt dich innerhalb einer Sekunde zurück: „Du bist … (im Koop wechselt ihr nur gemeinsam)“? | |
| T77 | Sitzung verlassen | Du bist wieder die Figur, mit der du beigetreten bist (Jason), dort wo du stehst; keine zweite Figur bleibt stehen? | **Bestanden** (00:12, nach dem Umbau wieder 00:25) |
| T78 | Beitreten (`127.0.0.1 27320`), F4 offen lassen. Der Fake-Host **pausiert alle 40 s für 10 s** | Karte oben: „VERBUNDEN · MITSPIELER PAUSIERT“, Meldung „fakepeer hat pausiert“, Namensschild „· pausiert“, die Puppe steht still. Nach 10 s „spielt weiter“, **keine Trennung**? | **Bestanden** (00:29–00:30) |
| T78a | T78 während des Laufens und am Hang wiederholen. Danach im eigenen und im geteilten Wagen, beim Streaming-Stopp und mit Trennung in der Pause prüfen. | Kein Nachlaufen oder Wegrollen des eigenen Stellvertreters. Lokaler Spieler und geteiltes Auto bleiben steuerbar. Nach Fortsetzung keine alte Bewegung und keine fremde Sperre gelöst. | offen |
| T79 | Selbst **Esc → Pausemenü**, 20 s drin bleiben, zurück | Bleibt die Verbindung (danach noch „VERBUNDEN“, gleicher Sicherheitscode)? Ich sehe im Log des Fake-Hosts „the other paused / plays on“ | **Bestanden** (00:30) |
| T80 | Verbunden, dann **Fake-Host kurz weg** (sag Bescheid, ich beende ihn für ~8 s und starte ihn neu) | Oben „VERBINDUNG HAKT · N s“, dann wieder verbunden, **du bleibst die Figur** (kein Wechsel zurück und wieder hin)? | **Bestanden** (00:30:47): Host 00:30:31 weg, 8 s später neu, nach 16 s wieder verbunden (neuer Code), **kein Figurwechsel**. Gefunden: ein kurzer Hänger beim Wiederverbinden galt schon als Pause; Schwelle 0,4 → 1,5 s |
| T81 | Verbunden, F4 → Einstellungen: „Nach Neustart fortsetzen“ ist an. **Spiel beenden und neu starten** (oder LuzLink neu laden lassen) | Sobald du in der Welt bist: „Die letzte Sitzung geht weiter“, Flug, du landest wieder beim Fake-Host? | **Bestanden** (00:31, per Neuladen): „Die letzte Sitzung geht weiter“, wieder beigetreten, gelandet. Ein zweiter Jason stand da: die Puppe von vor dem Neuladen (Aufräumen beim Neuladen, T68, wirkt erst nach Spielneustart); per Konsole versteckt. Nach einem echten Spielneustart nochmal |
| T82 | Absichtlich **verlassen**, dann neu laden | Diesmal **kein** automatisches Beitreten? | **Bestanden** (00:34): verlassen löschte `[session]`, nach dem Neuladen kein Beitritt |
| T83 | Beitreten (`127.0.0.1 27320`), F4 → Verbindung | Neue Zeile **Senderate**: „30 Hz · voll“. Der Fake-Host verwirft **20 s lang 15 %** deiner Pakete, dann 20 s nichts: fällt sie auf „21 Hz · 70 %, Leitung voll“ und weiter (nie unter 10 Hz), und kommt sie danach wieder auf „voll“? Läuft die Puppe dabei noch flüssig? | Halb (00:50): drosselt richtig (9 % Verlust → 10 Hz, 25 %, „Leitung voll“), kam aber nicht zurück: Verlust über 256 Pakete ist bei 10 Hz 25 s träge. Fix: schnelles Maß (`recentLoss`, 1/16 pro Paket), gebaut im Kern, installiert 00:56. **Bestanden** (00:59): fällt und kommt wieder |
| T84 | F4 → Einstellungen → **Upload-Grenze** auf **16 kB/s** (Enter schaltet weiter) | Ändert sich nichts Sichtbares (LuzLink braucht ~3 kB/s)? Bei „Daten“ ↑ jetzt weniger als vorher (das Modell geht nur noch einmal pro Sekunde mit)? Wieder auf „aus“ stellen | **Bestanden** |
| T85 | Ins Auto steigen, fahren, wieder aussteigen | Fährt die Puppe im richtigen Auto (das Modell kommt jetzt nur alle 1 s)? | **Bestanden** |
| T95 | Beitreten (`127.0.0.1 27320`), neben die Puppe. Deine Figur zum **Reden** bringen (Passanten anrempeln, jemanden anfahren, in die Luft schießen) | Sagt die Puppe danach **dasselbe** mit ihrer eigenen Stimme (Jason)? Im Log „speech: you said …: sent“ und „the puppet says it“? | Früher still (01:47) → **Ursache in `0.14.0` im Disassembly gelöst (`S2.8`):** `speechParamHash = SPEECH_PARAMS_FORCE_NORMAL` (`0x5BDE1482`) an `p+0x1C` & `allowRepeat=1` an `p+0x45` eingebaut (`[ghost] speech=1` jetzt Standard) → über **`LK03`** neu abnehmen! |
| T96 | Mehrmals hintereinander reden lassen | Spricht sie jedes Mal, nicht doppelt, und nicht Sekunden zu spät? Stürzt nichts ab? | In `0.14.0` entparkt → über **`LK03`** abnehmen |
| T92 | Beitreten (`127.0.0.1 27320`), neben die Puppe stellen, **Kamera langsam links und rechts drehen** (der Fake-Host schaut parallel zu dir) | Dreht die Puppe **den Kopf** mit, solange es nach vorn bis seitlich geht (bis ~100°)? Nach hinten bleibt der Kopf beim Körper? Im Log steht „look: … the game says looking there: 1“? | Früher ruckelig (01:10) → **In `0.14.0` komplett neu gebaut (`S2.5`):** `TASK_LOOK_AT_ENTITY` als Crash-Falle entfernt, weicher `LookSmoother` (`<= 160°/s`) + `SET_IK_TARGET` (`SKEL_Head`) aktiv (`[ghost] look=1` Standard) → über **`LK01–LK02`** abnehmen! |
| T93 | Vor die Puppe stellen (2–6 m), Kamera so drehen, dass ihre Blicklinie durch dich geht | Schaut sie **dich** an (Log „the partner looks at you“)? Sieht der Kopf natürlich aus, kein Zucken? | Im Live-Log `08:13` (`the partner looks at you`) bereits ausgelöst → Sichtprüfung in **`LK01`** |
| T94 | Ins Auto steigen | Lässt die Puppe im Auto den Kopf in Ruhe (das Spiel macht das selbst)? | In `0.14.0` entparkt → in **`LK01` / Stufe 2.4** mitprüfen |
| T62 | Figur wechseln, während der Trace läuft (FX2) | Den Namen des Wechsel-Filters mitschneiden (orange, rauschig), für den Beitrittsflug | |
| T42 | Später mit deiner Freundin: beide 0.2.1. Du F4 → Host; sie F4 → Join-Feld: eine deiner Adressen aus dem Fenster (über Internet: Tailscale auf beiden PCs, oder Portfreigabe UDP 27315), Enter | Seht ihr euch gegenseitig als Puppe? | |
| T10b | Aussteigen, in ein anderes Auto steigen, losfahren | Wechselt der Geist das Auto mit, und sitzt Jason wieder am Steuer? Kommt die Meldung „the puppet was gone“? | |
| T19 | Als **Jason** spielen (wenn die Story es erlaubt): **F9** | Wird Lucia die Puppe („puppet Lucia (the game's)“)? Läuft sie genauso? | |
| T13 | In `mods\Luz\settings\LuzLink.ini` unter `[ghost]` `puppet=0` (immer der eigene Jason), F9 aus, Einfg, Geist an und im Auto, dann **Einfg** | Sind gespawnte Puppe und Geist-Auto danach weg? In `mods\Luz\LuzHook.log` steht dann „deleted 2 entities“. (Mit dem echten Jason wird nichts gelöscht, er bleibt stehen: so gewollt) | |
| T11 | **F11** bis „poor“ (180 ms, 10 % Verlust), laufen und fahren | Wie schlecht wird es? Wie oft steht „held“ rot im Statusfeld? Schreib mir „geht noch“ oder „unbrauchbar“ für DSL, far, poor | |
| T12 | **Shift+F9** (Aufnahme), 1 Minute fahren und laufen, **Shift+F9**. Dann **Shift+F10** | Spielt die Aufnahme dort ab, wo sie entstand? Liegt die Datei in `mods\Luz\LuzLink\`? | |
| T20 | Geist 10 Minuten an lassen: laufen, fahren, Ladezone, Wasser, Schwimmen | Stürzt etwas ab, hängt der Geist irgendwo fest, verschwindet Jason? Was sieht beim Schwimmen komisch aus? | |

**M1 (Geist) ist fertig. M2 läuft lokal** (Fake-Mitspieler über echtes UDP, Co-op-Fenster). Offen für M2: T42 mit zwei PCs.

---

### S1.9 Diagnose

Neuer Tab **Diagnose** (4. Tab in F4), Netz-Log, Desync-Anzeige und `fakepeer`-Szenarien ([diagnose.md](diagnose.md)).

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| D01 | Beitreten (`127.0.0.1 27320`), F4 → Tab **Diagnose** öffnen | Alle Tabs sichtbar (Sitzung/Spielen · Verbindung · Diagnose · Einstellungen). Unter „Pakete pro Sekunde“ laufen `Ped`/`Cbt`/`Ev` live, „Leistung (Frame)“ liegt unter 1,0 ms (grün), „Desync-Status“ steht auf **Synchron** (grün), nach 5 s zeigt „Sync-Abgleich“ eine Spiegel-Abweichung nahe 0 m | belegt (14.12.) |
| D02 | `fakepeer --listen --port 27320 --desync pos` (und danach `--desync weather`, `--desync role`, `--desync entity`) | Nach dem nächsten 5-s-Abgleich springt „Desync-Status“ auf **DESYNC** (rot) mit klarer Ursache im Detailbereich; bei geschlossener Karte zeigt die Statuspille oben links `· DESYNC` mit rotem Punkt | belegt (14.12.) |
| D03 | `fakepeer --listen --port 27320 --net poor --blackout 15:3 --seed 42 --netlog fake.csv --verbose` | Während des 3-s-Blackouts meldet Playout `Gehalten` → `DRIFT`/`DESYNC`, danach saubere Rückkehr auf `Synchron`. Konsole zeigt `diag/s:`-Zeilen; `fake.csv` enthält eine Zeile pro Sekunde | offen |
| D04 | Im Tab **Diagnose**: **Netz-Log (CSV)** einschalten, 15 s spielen, dann **Diagnose-Bericht speichern** drücken | Statuspille zeigt `· LOG`; in `mods\Luz\LuzLink\` liegen `netlog-*.csv` (sauberer CSV-Header + Sekundenzeilen) und `diag-*.txt` (Kompatibilität, Sync-Achsen, Vorfälle, letzte 60 s Tabelle) | belegt (14.12.) |
| D05 | Im Tab **Diagnose**: **Simulierte Leitung (Sitzung)** auf `Schlecht` schalten, laufen/fahren, dann zurück auf `aus` | Statuspille zeigt `· SIM`, Ping und Verlust im Tab Verbindung steigen sichtbar, S1.8-Senderate drosselt und erholt sich nach dem Zurückschalten | offen |
| D06 | `fakepeer --listen --port 27320 --scenario circle` (danach `drive`, `shoot`, `burst`) | Puppe läuft selbstständig eine Runde / fährt im Auto / schießt periodisch / schickt Event-Salven sichtbar im Netz-Log, ganz ohne eigene Aufnahme | offen |

### S1.10 Verbinden ohne Basteln (Port `27336`, [Konzept](verbinden.md))

Braucht `LuzLink.asi` aus `build\s110\Release` (noch nicht installiert). Im Spiel F4 → Einstellungen → Port `27336`,
danach wieder auf `27315`. VB02 und VB03 sind allein prüfbar, VB05 und VB06 brauchen den zweiten PC.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| VB01 | F4 → **Hosten**, Zeile **Einladungscode**, Enter. Dann in PowerShell: `.\build\s110\Release\fakepeer.exe --scenario invite --code <Code>` | Code nach höchstens 4 s da und kopiert; `fakepeer` meldet `connected via LAN, key verified`, seine Puppe steht neben dir, Pille zeigt `· LAN` | offen |
| VB02 | `.\build\s110\Release\fakepeer.exe --listen --port 27336 --scenario invite --stun stun.cloudflare.com:3478`, den gedruckten Code kopieren, im Spiel bei **Beitreten** Strg+V, Enter | Das Feld zeigt nur den Code (auch wenn du die ganze Zeile kopiert hast), Flug wie bisher; Tab Verbindung: **Verbindungsart** `LAN · Schlüssel geprüft` | offen |
| VB03 | `.\build\s110\Release\fakepeer.exe --listen --port 27336 --scenario invite --beacon-to 127.0.0.1:27314`, dann F4 öffnen | Unter **Im Netz** steht `fakepeer`; Enter tritt bei. Sind Karte, Zeilen und deutsche Texte sauber (nichts abgeschnitten)? | offen |
| VB04 | Hosten, Tab **Diagnose** → **Verbinden (S1.10)** und **Verbindung** → **Verbindungsart** ansehen; in der Router-Oberfläche die Portfreigaben ansehen; Sitzung verlassen, nochmal ansehen | `STUN 1/1` oder `2/2`; Router-Zeile sagt NAT-PMP/UPnP oder warum nicht; nach dem Verlassen ist die Freigabe weg | offen |
| VB05 | **2 PCs über Internet:** Host schickt den Code über Discord, Gast fügt ihn bei Beitreten ein | Verbunden ohne IP, VPN und Router-Einstellung; welche Verbindungsart steht da? | offen |
| VB06 | Falls VB05 nicht verbindet: Gast kopiert **Dein Antwortcode**, Host fügt ihn bei **Antwortcode des Gasts** ein | Innerhalb weniger Sekunden verbunden | offen |
| VB07 | Beim Hosten **Einfg** (Plugins neu laden), danach wieder hosten; Schalter unter Einstellungen umlegen und Spiel neu starten | Kein Absturz, Port wird wieder frei, neuer Code (bzw. derselbe beim automatischen Fortsetzen), Schalter bleiben | offen |

### S2.1 Die eigene Figur

Vollständiger Körper-Lebenszyklus ([figur.md](figur.md)), erst nach Laden des aktuellen Builds. Fake-Host als Jason
auf `127.0.0.1:27320`.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| T86 | Als Jason mit mehreren Waffen (z. B. Pistole + Gewehr + Nahkampf) und halb vollem Leben beitreten | Bereits oben in der SkyCam umgewandelt: du landest direkt als Lucia (kein Aufploppen am Boden). In F4 → Sitzung steht **Körper: LuzLink-Körper · gesichert**; Waffenrad und Munition sind vollständig da (inkl. gehaltener Waffe) und Leben/Fahndung passen. In `mods\Luz\saves\` liegt ein automatisches Backup `*-before-luzlink-body` | offen |
| T87 | **Im Auto** (Fahrersitz) beitreten, später im Auto Tausch oder Sitzung verlassen | Du bleibst sauber auf dem Fahrersitz, keine unsichtbare blockierende Figur im Sitz, kein Dach-Teleport | offen |
| T88 | Während der Sitzung als Lucia eine neue Waffe aufnehmen / Munition verschießen, dann **Sitzung verlassen** | Zurück als Jason; neu aufgenommene Waffe und verbrauchte/aktuelle Munition sind auf die Original-Figur übertragen. Danach nochmal beitreten und verlassen: kein doppelter Jason/Lucia, im Log steht `reused LuzLink body` | offen |
| T89 | Als LuzLink-Lucia **sterben** (Explosion/Sturz), während der Tod-Animation ggf. Verbindung trennen | Kein unsichtbarer/eingefrorener Respawn am Krankenhaus (`EmergencyUnpark` greift); verzögertes `restore()` wartet bis nach dem Respawn und stellt das Original sauber wieder her | offen |
| T90 | Verbunden als LuzLink-Lucia: **Einfg** (Plugins neu laden), vorher `[net] resume=0` testen | Nach dem Neuladen erkennt LuzLink `[body] active=1` und holt die echte Story-Figur per PERSCHAR-Selbstheilung zurück (oder über F4 → „Original-Figur wiederherstellen“) | offen |
| T91 | Als LuzLink-Lucia ein manuelles Speichern / Autosave auslösen, Spielstand danach laden (F2, Backup vorhanden) | Speicher-Wächter meldet Autosave im Log; prüfen, ob der gespeicherte Stand sauber als reguläre Story-Figur lädt | offen |

### S2.3 Bewegung

Neuer Arbeitsstand, erst nach Laden des passenden Builds. P2 mit F9. Jeweils eigene und geliehene
Puppe unterscheiden. Bei Fehlern Aktion, Ort, Puppe und Aufnahme (Shift+F9) festhalten.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| B01 | Stehen, über die Winkelgrenze drehen, losrennen, abrupt halten | Kein Vollkreis, kein Weiterrutschen | offen |
| B02 | Aus Stand und Sprint springen, niedrige Mauer, hohe Kante, danach laufen | Je ein Absprung, kein zweiter beim Landen, kein Laufauftrag mitten im Klettern | offen |
| B03 | Ufer, Schwimmen, Abtauchen, Auftauchen, an Land gehen | Tiefe und Ufer stimmen, keine bleibende Höhendifferenz | offen |
| B04 | Ducken im Stand und Gehen, Schleichen, Deckung betreten, halten und verlassen | Wann greift die Duckpose, wann fehlt die Haltung oder bleibt sie hängen? | offen |
| B04a | Auf eigener Puppe erst ghost.crouch=1, dann auf beiden Seiten ghost.cover=1 testen. Schleichen, an Wand und Ecke 10 s bleiben, zielen, am Ort lösen und dann 2 m weggehen. | Schritte in tiefer Haltung, kein wiederholtes Ducken, stabiler Kontakt zur Deckung. Ausstieg im Stand und nach Ortswechsel getrennt protokollieren. | offen |
| B05 | Fall und Aufstehen, freier Fall und Schirm, Landung | Fallbahn, tatsächliche Ragdoll-Pose und Rückkehr getrennt bewerten | offen |
| B05a | Mit ghost.ragdoll=1 einen Sturz aus Stand und einen aus der Luft vergleichen. Danach aufstehen und erneut stürzen. | Pro freier Sturzphase höchstens eine Logmeldung B05 ragdoll accepted/refused. Pose, Aufstehen und erneute Kontrolle unabhängig vom Rückgabewert prüfen. | offen |
| B06 | Leiter aufwärts, abwärts, oben weiterlaufen, ins Auto und wieder aussteigen | Kein zweiter Kletterstart und kein alter Auftrag nach Ausstieg | offen |
| B07 | B02/B03 mit F11 poor und Shift+F10 wiederholen, dann fakepeer-Echo über UDP mit Pause und Wiederbeitritt | Nur einmal springen, kein später Sprung nach Pause, gleicher Verlauf in Aufnahme und Echo | offen |
| B07a | In P2 mit aufgezeichnetem Lauf und Richtungswechsel bei ca. 18 und 60 Hz prüfen. Abstände um 2,49 / 2,50 / 6,07 / 8 / 12 m mit Zieltempo 0 und 8 m/s vergleichen. | Unter 2,5 m durchgängige Schritte. Bei 6,07 m im Stand Sprung, beim Sprint sanfte Korrektur bis einschließlich 12 m. Bei längerem Fehler XY-Desync ab 5 bzw. 7,8 m. | offen |

### S2.4 Animationen und Gesten

[Ablauf](animationen.md) · [Forschung F3](research/animationen.md). Nach Laden des passenden Builds
mit P2 und eigener Puppe prüfen. Pro Test Körperart, Uhrzeit und sichtbares Ergebnis eintragen.
Im LuzHook.log nach `LuzLink: pose` suchen. Ein Eintrag allein bestätigt keine sichtbare Animation.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| A01 | F9, zu Fuß Umschalt+F11, nach drei Sekunden loslaufen | Beide heben einmal die Hände und nehmen sie wieder herunter. Kein Neustart alle 400 ms | offen |
| A02 | Telefon öffnen, Menü wechseln, gehen, schließen | Richtige Hand, kein dauerhaftes Gerät, andere Figur bleibt steuerbar | offen |
| A03 | Freier Sitz oder Liege, aufstehen, wiederholen bei besetztem Platz | Gleicher Szenariopunkt, niemand wird verdrängt. Bei F9 mit besetztem Ziel auch die Aufnahme nach Verlassen testen | offen |
| A04 | Tür und Kasse getrennt benutzen, Modell und Position protokollieren | Richtige S3.1-ID auch bei zwei gleichen Objekten, keine zweite Entnahme. Griff und Kassenanimation gesondert beurteilen | offen |
| A05 | Während einer Geste springen, Auto betreten, Figur tauschen und pausieren | Kein alter Auftrag auf der Folgefigur, Fahr- und Laufsteuerung bleiben erhalten | offen |
| A06 | fakepeer mit `--scenario gesture` und dann unter Verlust | Drei Sekunden Hände oben, drei unten. Fehlende Auffrischung endet selbständig | offen |
| A07 | Shift+F9 während der Geste, danach Shift+F10 zweimal und F11 poor | Aufnahmestart in laufender Pose, Schleife ohne alte Kennung, keine hängende Pose | offen |
| A08 | Bestätigtes Clip-Paar mit ausgeschalteten Knoten lesen. Erst nach Klärung des Knotentyps Wiedergabe prüfen | Hashpaar, Phase, Ladezeit und Abbruch festhalten. Unbekanntes Paar löst keinen Auftrag aus | offen |

### S2.6 Aussehen

[Konzept & Protokoll](aussehen.md) · [Engine- & Native-Befunde](research/aussehen.md). Allein prüfbar mit
`fakepeer --listen --port 27320 --scenario appearance --verbose` (20-s-Durchlauf), mit `--outfit`/`--kit`/`--dirt`/
`--wet`/`--sweat`/`--blood`/`--cleanliness` sowie im lokalen Geist (`F9`) und in Aufnahmen (`Shift+F9`/`F10`).

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| O01 | `fakepeer --listen --port 27320 --scenario appearance --verbose`, beitreten und Puppe beobachten | Alle 4 s sichtbarer Wechsel an der Puppe: sauber/trocken → durchnässt (inkl. nasse Haare) → dreckig/matschig → verschwitzt → blutig → wieder sauber. Im `LuzHook.log` stehen `LuzLink: appearance send` und `LuzLink: appearance apply` | offen |
| O02 | Während O01: **F4** → Tab **Diagnose** → Zeile **Aussehen (S2.6)** markieren + **Diagnose-Bericht speichern** | Zeigt Bridge (`LuzHook-SDK` nach Neustart bzw. `Direkt-Fallback` bei Hot-Reload), Sende-/Empfangs- und Apply-Zähler sowie deine eigene und des Partners Outfit-Hash, Kit-Anzahl und Dreck/Nässe/Schweiß-% live; dieselben Daten stehen in `diag-*.txt` | offen |
| O03 | Ins Wasser laufen / im Regen stehen / sprinten (Schweiß) mit normalem `fakepeer`-Echo oder lokalem Geist (`F9`) | Deine eigene Nässe/Dreck/Schweiß-Änderung ≥ 5 % (max. 1 Hz) erscheint sichtbar an der Puppe und trocknet erst ab, wenn du selbst wieder trocken bist; im Stehen ohne Änderung 0 Aussehen-Events/s | offen |
| O04 | Umziehen (Kleiderladen / Kleiderschrank / Brille / Frisur / Tattoo / Schmuck) mit `fakepeer --verbose` oder 2 PCs | `LuzHook.log` protokolliert sofort geänderte Kit-Anzahl / Outfit-Hash (`LuzLink: appearance send #... (kits/outfit)`) und beim Partner `apply ... (collection+base / collection -> ok)`; Kleidung/Kits sind an der Puppe identisch, Story-`PERSCHAR` bleibt unberührt | offen |
| O05 | Charakter tauschen (`T` halten, S1.5/S2.1) oder Sitzung verlassen und neu beitreten | Kein Cross-Lead-Glitch (Modell-Wächter verhindert Lucias Kits auf Jason); die neue Puppe übernimmt sofort das aktuelle Partner-Aussehen, die eigene neue Figur sendet sofort ihren frischen Look | offen |
| O06 | `Shift+F9` (Aufnahme mit Wasser/Umziehen) → `Shift+F10` abspielen; außerdem `LuzHook.dll` nach Spielneustart prüfen | Aufnahme spielt Outfit & Oberfläche zeitgerecht ab; nach Spielneustart meldet Diagnose `Bridge: LuzHook-SDK` statt `Direkt-Fallback` | offen |

### S2.7 Gesundheit, Rüstung, Ausdauer

[Konzept & Protokoll](vitalwerte.md). Allein prüfbar mit `fakepeer --listen --port 27320 --scenario vitals --verbose`
(16-s-Durchlauf) sowie mit `--health/--armour/--stamina` oder normalem Echo.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| V01 | `fakepeer --listen --port 27320 --scenario vitals --verbose`, beitreten | Namensschild zeigt grünen Lebensbalken + Cyan-Rüstungsbalken darunter; beim Rüstungsabbau leert sich Cyan, danach sinkt der Lebensbalken grün → gelb → rot mit kurzem roten Rahmenblitz; bei 0 steht `TOT` + Feed-Meldung „… ist am Boden“; nach 3 s Respawn + Feed-Meldung „… ist wieder auf den Beinen“ | belegt (14.12.) |
| V02 | Während V01: **F4** → Sitzung & Verbindung → Zeile **Partner-Vitalwerte** markieren | Live-Prozent (`LP … % · Rüst … % · Ausd … %`) mit farbigem Balken; im Detailbereich exakte Ist/Max-Werte (z. B. `Leben 140/200 · Rüstung 50/100 · Ausdauer 28,0/44,2`) und darunter deine eigenen Vitalwerte | belegt (14.12.) |
| V03 | Normaler Echo (`fakepeer --listen --port 27320 --verbose`): sprinten, Sturzschaden nehmen, Rüstung anlegen (z. B. über LuzMenu / Laden) | Im `LuzHook.log` erscheint genau einmal pro Änderung `LuzLink: vitals: armour zones: …; hp …/…, stamina …/…`; F4-Diagnose zeigt `Vitalwerte` unter Zuständen/Ereignissen; bei angelegter Rüstung erscheint der Cyan-Balken am Namensschild | belegt (14.12.) |
| V04 | Auf die Puppe schießen / schlagen / mit Auto anfahren | Die Puppe verliert lokal kein Leben und stirbt nie (unverwundbar); im `LuzHook.log` erscheint `LuzLink: vitals: puppet hit observed (invincible, S5.6 hook): local=1 …` | belegt (14.12.) |
| V05 | Mit halb leerer Ausdauer (und ggf. Rüstung) Charakter tauschen (T halten) oder Sitzung verlassen (`Body` S2.1) | Leben, Ausdauer-Anteil und aktive Rüstungszonen werden sauber auf die neue/alte Figur mitgenommen | belegt (14.12.) |
| V06 | `Shift+F9` (Aufnahme inkl. Schaden/Sprint) → `Shift+F10` abspielen; außerdem alte Aufnahme von vor S2.7 abspielen | Neue Aufnahme spielt Vitalwerte sauber ab; alte Aufnahme bleibt 100 % kompatibel (Fallback über `PedState::health`) | offen |

### S3.1 Gemeinsame Welt

[Konzept und Befehle](entities.md) · [SDK und Befunde](research/entities.md). Beide Seiten aus
demselben Build laden. Auf einer freien Fläche starten. Zuerst fakepeer als Host, F4 → Beitreten
→ `127.0.0.1 27331`. Pro Versuch Uhrzeit, Szene, ID, Verhalten und Auffälligkeiten im Log festhalten.

| # | Versuch | Erwartung | Ergebnis |
|---|---|---|---|
| E01 | `--scenario entity`, beitreten und um das Auto gehen | Ein Sultan neben dem Partner. Ein Spawn der ID 1, keine zweite Kopie | offen |
| E02 | Im Sultan Fahrersitz übernehmen, wegfahren, aussteigen | Ask, Give, Confirm in der Ausgabe. Wagen steuerbar, kein Zurückspringen, nach Ausstieg bleibt genau ein Auto | offen |
| E03 | Ohne Einstieg zu Fuß über 150 m weg, auf 145 m zurück, dann unter 140 m | Erst weg, im Zwischenbereich noch weg, dann genau einmal mit derselben ID zurück | offen |
| E04 | `--scenario entities` auf freier Fläche, Pause und weiter | Ein Auto, ein Ped, ein Korb, ein sichtbarer Ball. Keine autonome Flucht und kein lokaler Pickup-Gewinn | offen |
| E05 | `--scenario crowd --net dsl` mit Netz-Log, F4 → Diagnose | 50 IDs, flüssige Figur, keine doppelten Kopien. Framezeiten, Fehler und Spawnzeiten protokollieren | offen |
| E06 | E01 wiederholen, nach 10 s Diagnose ansehen, dann mit `--desync entity` wiederholen | Beide Bestände stimmen nach dem Einschwingen überein. Mit absichtlichem Fehler schlägt die Entity-Achse an | offen |
| E07 | Verbindung unterbrechen, erneut verbinden, dann verlassen und separat Einfg testen | Keine verwaisten Kopien. Eigene Originale bleiben, Neuaufbau ohne Altzustände. Beim Verlassen auch besetztes Auto prüfen | offen |
| E08 | Zwei PCs, Auto übernehmen und zurückgeben, Passanten und Objekt durch Interaktion teilen | Dieselbe ID, ein Fahrer, keine zweite Puppenkarosse. Modell, Sitz, Gangart, Lenkung und tatsächliche Bindung für A04 prüfen | offen |
| E09 | `fakepeer --listen --port 27331 --scenario convoy --verbose`, beitreten (`127.0.0.1 27331`) | Getunter Sultan mit laufendem Motor + Sirene erscheint, nach ~1,5 s aktualisiert `Life::Update` Schmutz & Mod-Items ohne Respawn; der Beifahrer-Ped sitzt zunächst auf Sitz 0 im Sultan und steigt nach ~2,5 s sauber aus und läuft los (echte Geh-Animation) | offen |
| E10 | Während E09: **F4** → Tab **Diagnose** → Zeile **Geteilte Welt (S3.1)** markieren + **Diagnose-Bericht speichern** | Zeigt Bridge (`LuzHook-SDK` nach Neustart bzw. `Direkt-Fallback` nach `Einfg`), aktive/gesamte Entities, Aufschlüsselung (`Autos / Peds / Obj / Pickups / Mission`), Übergaben, `Upd`-Zähler, Census-Hash und denselben Block in `diag-*.txt` | offen |
| E11 | Im Spiel auf einen Straßen-Passanten schießen/schlagen oder ein anderes Auto anfahren (`fakepeer --verbose` oder 2 PCs) | Getroffener NPC / gerammtes Auto (inkl. Insassen) wird automatisch geteilt (ohne normalen Straßenverkehr zu fluten); beim Partner stürzt ein toter NPC als Ragdoll sauber ab; entfernt sich der Besitzer >35 m und nähert sich der Partner <20 m (2 s), wechselt der Besitz automatisch | offen |
| E12 | Host startet eine Mission oder Skriptszene mit `[entities] missions=1` (und `[entities] probe=1` für Logprüfung) | Nahe Missions-Peds/-Fahrzeuge erscheinen beim Partner automatisch als Host-gebunden (`Mission`-Zähler > 0 in F4); auch unbekannte 64-Bit-Missionsmodelle außerhalb von `spawnlist.h` spawnen sauber; Besitz bleibt stets beim Host | offen |

### S3.3 Verkehr und Passanten (Port `27329`, [Konzept](verkehr.md))

[Konzept](verkehr.md) · [F13 Engine-Befunde](research/verkehr.md). Ein-PC-Prüfung mit
`fakepeer --listen --port 27329 --scenario traffic --verbose`, im Spiel beitreten (`127.0.0.1 27329`).

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| TR01 | `fakepeer --listen --port 27329 --scenario traffic --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27329`) und an einer belebten Straße bleiben (< 50 m) | Nach ~1 s schaltet **F4 → Diagnose → Verkehr & Passanten (S3.3)** auf `Nahbereich geteilt · 12/24 · Cap 0`; die 4 fahrenden Host-Ambient-Autos (mit Fahrern), 4 laufenden Fußgänger und 1 Interacted-Auto erscheinen sauber um dich herum; neue lokale Zufalls-Autos/Passanten spawnen beim Gast nicht mehr nach, ungeteilte Umgebungs-NPCs werden unauffällig bereinigt | offen |
| TR02 | Während TR01: ein geteiltes Ambient-Auto aus dem Verkehr anhalten/einsteigen oder einen geteilten Ambient-Passanten anvisieren/anschießen | Übernahme (`Ask → Give → Confirm`) und Prioritäts-Aufstieg (`Ambient → Interacted / PlayerVehicle`) greifen sofort; dein eigenes Auto, Story-Leads und Missions-Entities werden niemals gelöscht oder unterdrückt | offen |
| TR03 | **Trennungs-Hysterese (S3.3c / S9.1):** Vom `fakepeer`-Anker > 150 m wegfahren (> 2 s halten), danach wieder < 100 m zurückkehren | Bei > 130 m wechselt F4 auf `Getrennt (lokal)` (`Dichte-Cap 100% / 100%`), die 12 Ambient-Kopien verschwinden sauber, lokaler GTA-VI-Verkehr füllt die Straßen sofort wieder normal auf; beim Zurückkehren < 115 m schaltet S3.3 ohne Flackern wieder auf `Nahbereich geteilt` um | offen |
| TR04 | **Bandbreite & Pacer-Stau:** `fakepeer --listen --port 27329 --scenario traffic --net poor --verbose` oder in F4 `Upload-Grenze` auf `16 kB/s` setzen + `Netz-Log (CSV)` aktivieren | Ambient-Kontingent skaliert sichtbar herunter (`Pacer gedrosselt`), eigene Figur & Puppe bleiben flüssig, `Ghost::tick()` bleibt im Schnitt `< 1,0 ms`; `netlog-*.csv` zählt `pop_in,pop_out`, `diag-*.txt` enthält den `Traffic & peds (S3.3)`-Block | offen |
| TR05 | **2 PCs (Host + Gast auf einer Hauptstraße):** Zusammen eine Straße entlangfahren und zu Fuß über eine Kreuzung gehen (optional `[world] traffic_probe=1`) | Beide sehen dieselben Verkehrsautos samt Fahrern und dieselben nahen Passanten ohne doppelten Geisterverkehr; rammt oder klaut einer ein Verkehrsauto, bleibt es geteilt, auch wenn man sich später > 150 m trennt | offen |
| TR06 | **Abbruch & Hot-Reload (`Einfg`):** Während `Nahbereich geteilt` aktiv ist (`Cap 0`), `Sitzung verlassen` klicken und separat `Einfg` testen | Nach Verlassen bzw. `Einfg`-Reload sind die persistenten GTA-VI-Dichte-Caps sofort wieder auf `1.0f` zurückgesetzt; normaler Einzelspieler-Verkehr und Passanten erscheinen sofort wieder ohne Neustart | offen |

### S3.4 Polizei und Fahndung (Port `27329`, [Konzept](fahndung.md))

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| W01 | `fakepeer --listen --port 27329 --scenario wanted --wanted-mode proximity --wanted-radius 120 --verbose`, im Spiel beitreten (`127.0.0.1 27329`) und direkt neben der Puppe bleiben (< 20 m) | Nach ~1 s erscheint die Feed-Meldung „Gemeinsame Fahndung: 3 Sterne“, deine Sterne springen auf `3★`; in **F4 → Diagnose → Fahndung & Polizei (S3.4)** steht `gekoppelt · 3★ · Gast-Dispatch aus`; keine eigenen lokalen Polizeistreifen spawnen beim Gast; nach ~3,5 s verschwinden die Sterne gleichzeitig („Fahndung gemeinsam abgehängt“) | offen |
| W02 | Wie W01, aber `fakepeer` steht 500 m entfernt (`--stand <x+500> <y> <z> --wanted-stars 3`) im Standard-Modus `Nahbereich (Realistisch)` | **Realismus-Prüfung:** Obwohl `fakepeer` 3 Sterne hat, bleibst du bei `0★` (`unabhängig · 0★`, kein Dispatch gesperrt). Machst du selbst 500 m entfernt ein Verbrechen, bekommst du normal deine eigene lokale Polizei, ohne dass `fakepeer` Sterne bekommt | offen |
| W03 | Spiel hostet auf Port `27329` (Standard `Nahbereich`), `fakepeer --host 127.0.0.1 --port 27329 --scenario wanted --wanted-crime 4 --verbose` tritt neben dir bei | Nach ~1,2 s meldet `fakepeer` eine 4-Sterne-Tat neben dir → dein Spiel hebt die Fahndung sofort auf `4★`, koppelt beide (`F4 → Diagnose`), und in `fakepeer` erscheint `wanted stars=4 local=4 coupled=1 dispatch=0` | offen |
| W04 | **Trennungs-Hysterese (2 PCs oder `fakepeer`):** Gemeinsam 3 Sterne auslösen (< 50 m), dann > 200 m voneinander wegfahren (> 3 s halten) | Feed meldet „Getrennte Flucht: jeder entkommt jetzt allein“; **beide behalten ihre 3 Sterne** (kein Exploit durch Wegfahren!), beim Gast schaltet sich der lokale Polizei-Dispatch sofort wieder ein; hängt der Host danach ab, behält der weit entfernte Gast seine eigenen Sterne | offen |
| W05 | **F5 & S3.1-Polizei-Sharing (2 PCs, Host-Sicht + Gast-Sicht):** Zusammen < 50 m ein Verbrechen begehen (`wanted_cops=1`, `wanted_target_peer=1`, optional `wanted_probe=1`) | Host-Streifenwagen (mit Sirene) und Polizisten erscheinen beim Gast über S3.1 ohne doppelte Gast-Streifen; beim Host richten Polizisten ihr Feuer auch auf die Gast-Puppe (F5-Relationship-Gruppe). Nach dem Abhängen oder Sitzungsende greifen Polizisten die Puppe nicht mehr an | offen |
| W06 | Während W01/W03: **F4 → Einstellungen → Fahndungs-Sync** auf `Immer gemeinsam` / `Aus` umschalten + **Diagnose-Bericht speichern** + `Einfg` testen | Umschalten speichert sofort nach `[world]` in `LuzLink.ini`; `diag-*.txt` enthält den `Wanted (S3.4)`-Block, `netlog-*.csv` zählt `ev_wanted_in/out`; nach `Einfg`-Reload oder Sitzungsende sind `SET_CREATE_RANDOM_COPS` und Puppen-Gruppe sauber zurückgesetzt | offen |

### S3.5 & S3.6 Türen, Pickups und Objekte (Port `27329`, [Konzept](welt-props.md))

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| WP01 | `fakepeer --listen --port 27329 --scenario doors --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27329`) | **F4 → Diagnose → Türen & Pickups (S3.5/S3.6)** zeigt sofort `2 Türen` (`Snap 0/1`, `Upd 0/2`); `netlog-*.csv` zählt `ev_worldprop_in`; keine Skript-Hänger oder Lock-Faults | offen |
| WP02 | **2 PCs (normale Tür/Tor/Schranke):** Neben einer Laden-, Haus- oder Gartentür stehen; erst Host, dann Gast drückt die Tür auf, schließt sie oder schießt sie auf | Die Tür bewegt sich beim Partner zeitgleich über `_SET_DOOR_OPEN_RATIO` / `_REQUEST_DOOR_FLAGS`; kein Ping-Pong (400-ms-Echo-Sperre sichtbar in F4 → Diagnose); nach Aufschießen bleibt der geöffnete/gebrochene Zustand erhalten | offen |
| WP03 | **Join-/Reconnect-Snapshot (2 PCs):** Host öffnet 2–3 Türen, bevor der Gast beitritt (oder nach kurzem Trennen & Neuverbinden) | Beim Beitritt schickt der Host `DoorSnapshot` (`Snap 1/0` → `0/1`); betritt der Gast die Gegend (< 120 m), stehen die zuvor geöffneten Türen direkt im Host-Zustand (inkl. verzögertem Nachziehen nach Streaming) | offen |
| WP04 | `fakepeer --listen --port 27329 --scenario pickups --verbose`, im Spiel beitreten (`127.0.0.1 27329`), zum geteilten Pickup gehen (< 2 m) | Fremde Pickup-Kopie lässt sich nicht ohne Freigabe doppelt einsammeln (`BLOCK_PICKUP_FROM_PLAYER_COLLECTION` / `SET_PICKUP_NOT_LOOTABLE`); bei Annäherung sendet das Spiel `PickupClaim`, `fakepeer` erteilt `PickupGrant` einmalig (Heilung +50 LP + Feed-Meldung) und löscht die S3.1-Entity; `PropBroken` zerbricht das geteilte Objekt beim Gast | offen |
| WP05 | **2 PCs (Pickup-Wettlauf & zerstörbares Objekt):** Beide laufen gleichzeitig auf ein geteiltes Pickup (Medkit/Waffe/Beute) zu; danach schießt einer eine geteilte Kiste/Requisite kaputt | Genau **ein** Spieler erhält den Gewinn (`PickupGrant`), beim anderen verschwindet das Pickup sofort ohne Doppel-Loot (`PickupDeny::AlreadyTaken` bei gleichzeitigem Zugriff); die angeschossene Kiste bricht bei beiden | offen |
| WP06 | **F4-Einstellungen, `OV-07` & `Einfg`-Reload:** In **F4 → Einstellungen** Türen-/Pickup-/Objekt-Sync umschalten, `Diagnose-Bericht speichern`, als Gast in einen Laden gehen und `Einfg` testen | Umschalten schreibt nach `[world]` in `LuzLink.ini`; `diag-*.txt` enthält `WorldProps (S3.5/S3.6)`; der Laden-Kassierer (Innenraum-/Scenario-Ped) wird beim Gast von S3.3 nicht abgeräumt (`OV-07`); Hot-Reload läuft sauber durch | offen |

### S3.7 Feuer, Explosionen & Zerstörung (Port `27329`, [Konzept](explosionen.md))

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| EX01 | `fakepeer --listen --port 27329 --scenario explosion --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27329`) | Nach ~0,5 s knallt eine Explosion 8 m neben dem Anker (sichtbar + hörbar + Kamerawackeln, **ohne** dich im sicheren Standard `[world] explosion_damage=0` zu töten); nach ~1,0 s brennt ein Skript-Bodenfeuer und erlischt nach TTL (~2,2 s) automatisch wieder | offen |
| EX02 | Während EX01: **F4 → Diagnose → Explosionen & Feuer (S3.7)** sowie `netlog-*.csv` und `diag-*.txt` prüfen | Echo-Unterdrückung greift (`echo >= 0`, keine Schleife/Kettenreaktion), `netlog-*.csv` zählt `ev_expl_in,ev_expl_out`, `diag-*.txt` enthält den `Explosions & Fires (S3.7)`-Block | offen |
| EX03 | **2 PCs (Explodierendes Auto & S3.4-Fahndungs-Hook):** Host oder Gast sprengt ein geteiltes Auto (`[world] explosion_probe=1`) | Genau **eine** autoritative Explosion bei beiden ohne Kettenreaktion; beim Verlassen oder `Einfg`-Reload erlöschen alle synchronisierten Remote-Feuer sauber; löst der Gast nahe dem Host eine Explosion aus, meldet der Host den Vorfall an S3.4 (`WantedController::reportCrime`) | offen |
| EX04 | Optional `[world] explosion_damage=1` in `LuzLink.ini` setzen und EX01 wiederholen | Skalierter lokaler Explosionsschaden wirkt beim Empfänger; nach Zurückstellen auf `0` wieder rein visuell/akustisch | offen |

### S3.8 Tiere & Wildtiere (Port `27329`, [Konzept](tiere.md))

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| AN01 | `fakepeer --listen --port 27329 --scenario wildlife --verbose`, im Spiel beitreten (`127.0.0.1 27329`) | F4 → Diagnose zeigt die geteilten Tiere (`EntityStats::animals`); keine Outfit-Kit-Fehler in `LuzHook.log` (`animal-default`) | offen |
| AN02 | **2 PCs (Sumpf / Keys / Strand):** Gemeinsam in der Nähe von Alligatoren, Hunden und Vögeln bewegen (`[world] wildlife=1`, `[world] traffic=1`) | Gefährliche/angreifende Tiere steigen sofort auf `EntityPriority::Interacted` auf und sind bei beiden synchron; nahe Umgebungstiere teilen sich gleichberechtigt das S3.3-Ambient-Budget; Vögel bleiben in 3D in der Luft statt zu Boden gezogen zu werden | offen |
| AN03 | Ein geteiltes Tier anschießen oder überfahren | Das Tier reagiert/stirbt beim Partner synchron (kein Geist, keine `TASK_HANDS_UP`-Störung) | offen |

### S3.9 Laufzeit-Weltzustand — IPLs & Interior-EntitySets (Port `27329`, [Konzept](weltzustand.md))

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| WS01 | `fakepeer --listen --port 27329 --scenario worldstate --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27329`) | **F4 → Diagnose → Weltzustand & IPLs (S3.9)** zeigt `Snap 0/1 · Diff 0/1 · 2/4 IPL · 2/2 Set` sowie den einmaligen Story-Hinweis (`storyMismatch`); `netlog-*.csv` zählt `ev_wstate_in=2` | offen |
| WS02 | **Brücke & `Einfg`-Hot-Reload:** In **F4 → Diagnose → Weltzustand & IPLs (S3.9)** und `LuzHook.log` (`world_state_probe=1`) prüfen, danach `Einfg` drücken | Nach Neustart mit neuer `LuzHook.dll` steht `LuzHook-SDK`, vor dem Neustart greift der SEH-Direkt-Fallback ohne Crash; bei Verlassen oder `Einfg` werden alle Gast-Overrides auf den Ausgangszustand zurückgesetzt (`restored guest baseline`) | offen |
| WS03 | **2 PCs (Host-Interior & IPL-Wechsel):** Host betritt einen Innenraum mit aktiven EntitySets bzw. schaltet per Konsole/Story ein IPL um, Gast folgt hinein | Gast empfängt minimalen `Diff` (`Ev::WorldState = 31`), aktiviert dieselben EntitySets/IPLs (inkl. verzögertem Nachziehen `< 60 m`, falls der Gast vorher weiter weg war) und stellt nach `Sitzung verlassen` seinen eigenen Lokal-Stand sauber wieder her | offen |
| WS04 | **Diagnose-Snapshot:** In F4 `Diagnose-Bericht speichern` klicken | `diag-*.txt` enthält den `WorldState (S3.9)`-Block mit `bridge`, `ep/seq`, aktiven IPLs/Sets, Overrides und `digest` | offen |

### S3.10 Streaming und Entfernung (Port 27335, [Konzept](streaming.md))

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| ST01 | `fakepeer --listen --port 27335 --stand 6000 0 10 --scenario far --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27335`) | Nach 2 s wechselt **F4 → Diagnose → Streaming & Entfernung (S3.10)** auf `Fern (geparkt)`, `SyncMonitor` bleibt grün (kein Fehl-`DESYNC`), auf der Welt-/Minimap erscheint der Fern-Blip, `FarPresence`-Zähler (`far_in`/`far_out`) steigen im 1-s-Takt und `gespart` zählt die unterdrückten 30-Hz-Pakete | belegt (14.12.) |
| ST02 | Aus ST01 heraus **F4 → Zum Partner fliegen** (`SkyCam`) auslösen | Flug startet mit der aktuellen `FarPresence`-Koordinate; während des Flugs wechselt Zone aus `Far` in `StreamingIn`/`Near`, Kollision wird vorgeladen (`REQUEST_COLLISION_AT_COORD`), Landung erfolgt auf festem Boden neben dem Partner ohne Durchfallen | belegt (14.12.) |
| ST03 | `fakepeer --listen --port 27335 --stand <eigene Pos> --scenario far_cycle --verbose`, im Spiel beitreten (`127.0.0.1 27335`) und stehen bleiben | Puppe startet sichtbar (`Nah`), parkt nach Wegsprung auf 500 m sauber (`Fern (geparkt)`, Blip aktiv, Namensschild weg) und erscheint bei Rückkehr auf 20 m erst nach `StreamingIn`-Kollisionsprüfung (`Streamt ein` → `Nah`) wieder sichtbar am Boden | belegt (14.12.) |
| ST04 | **2 PCs (Freeroam > 350 m auseinanderfahren & wieder treffen):** Ein Spieler fährt > 350 m weg, bleibt 5 s fern und fährt zurück | Kein Respawn-Ruckeln, keine geliehene Story-Figur (`PERSCHAR`) verloren, Fern-Blip folgt im 1-s-Takt und verschwindet bei Annäherung `< 280 m` spurlos (`HUD::REMOVE_BLIP` mit Pointer-ABI); Puppe fällt beim Wiedersehen nicht durch den Boden | belegt (14.12.) |
| ST05 | **Einstellungen & `Einfg`-Hot-Reload:** In **F4 → Einstellungen** `Partner-Blip (Fern)` aus-/einschalten, Park-Reichweite wechseln (`220/320/450 m`) und im `Fern`-Zustand `Einfg` drücken | Blip verschwindet sofort beim Abschalten und bei `Einfg`-Reload (kein verwaister Karten-Marker), geparkte Puppe wird sauber wiederhergestellt, kein Absturz | offen |
| ST06 | **Diagnose-Snapshot & CSV:** In F4 `Diagnose-Bericht speichern` klicken | `diag-*.txt` enthält den Abschnitt `Streaming (S3.10)` inkl. Zone, Distanz, `FarPresence`-Zähler und `gespart`; `netlog-*.csv` enthält die Spalten `far_in,far_out` | offen |

### S4.2 & S4.3 Mitfahren, Drive-by und Fahrerwechsel (Port 27327, [Konzept](fahrzeuge.md))

[Konzept](fahrzeuge.md) · [Engine-Befunde](research/fahrzeuge.md). Ein-PC-Prüfung mit
`fakepeer --listen --port 27327 --scenario passenger --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27327`).

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| VH01 | `fakepeer --listen --port 27327 --scenario passenger --verbose` (und gegen `companion` auf flachem Sportwagen z. B. Corvette), im Spiel beitreten, zum Auto laufen und normal **Einsteigen (`F`/`Y`)** drücken | Kein Herausziehen des Fahrers! Partner öffnet Beifahrertür und **setzt sich zuverlässig auf Sitz `0`** (auch wenn die Türöffnung `> 3,5 s` dauert, `OV-24`-Fix geprüft via `IS_PED_IN_ANY_VEHICLE`); in **F4 → Diagnose → Fahrzeuge & Mitfahren (S4.2/S4.3)** steht `Sitz 0/-1 · Um 1` | offen (`OV-24` Fix offen) |
| VH02 | Während VH01 (als Beifahrer im fahrenden Sultan): mit Pistole/MP aus dem Fenster zielen und schießen, und danach den Partner aus dem Beifahrersitz schießen sehen (nach VH03) | Ruhige Mitfahrt ohne harte Teleportsprünge (`14 m`-Snap-Schwelle); Schüsse der Partner-Puppe kommen sauber aus deren Sitz-/Fensterposition und treffen **nicht** Scheibe oder Dach des eigenen Wagens (`SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY`); `DB`-Zähler in F4 steigt | offen |
| VH03 | Während VH01 (beide im Sultan): **F4 → Sitzung → Fahrersitz tauschen** auswählen | Sofortiger kooperativer Tausch (`DriverSwapAsk` → `DriverSwapAccept` → S3.1 `Ask/Give/Confirm`): du sitzt auf Fahrersitz `-1`, die Partner-Puppe rückt sauber auf Beifahrersitz `0`, der Motor läuft weiter und du übernimmst direkt das Steuer; F4 zeigt `Tausch 1` | offen |
| VH04 | **Leerer Fahrersitz (2 PCs oder `fakepeer`):** Fahrer steigt aus (oder wechselt auf Beifahrersitz), Partner steigt auf Sitz `-1` ein oder rückt auf Sitz `-1` nach | Sofortige nahtlose S3.1-Besitzübergabe ohne Motor-Abwürgen oder Rücksprung; Fahrzeug lässt sich sofort fahren | offen |
| VH05 | **2 PCs (volles Fahrzeug & manuelle Bestätigung):** Mit `[vehicles] auto_swap=0` testen + voll besetztes 2-Sitzer-Auto beim besetzten Fahrer betreten | Beim vollen Auto bricht der Einstieg mit Hinweis „Fahrzeug ist voll — Fahrersitz ist besetzt“ ab (`DriverProtected`); bei `auto_swap=0` erhält der Partner eine Feed-Meldung und bestätigt in F4 über „Fahrersitz-Tausch annehmen“ | offen |
| VH06 | **Diagnose, CSV & `Einfg`-Hot-Reload:** In F4 `Netz-Log (CSV)` aktivieren, `Diagnose-Bericht speichern` und während/nach der Fahrt `Einfg` drücken | `diag-*.txt` enthält den `Vehicles (S4.2/S4.3)`-Block, `netlog-*.csv` zählt `ev_veh_in,ev_veh_out` ohne Spaltenversatz; nach `Einfg`-Reload kein Absturz und kein Verlust der Story-Figur | offen |

### S4.4–S4.7 Fahrzeug-Aussehen, Schaden, Licht/Hupe & Fahrzeugarten (Port 27327, [Konzept](fahrzeuge.md))

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| VD01 | `fakepeer --listen --port 27327 --scenario veh_damage --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27327`) | Geteilter Sultan erscheint neben dir; nach 1 s aktualisiert sich sein Aussehen live (`Life::Update`), Scheinwerfer/Fernlicht/Blinker links gehen an, Hupe ertönt und Motorhaube öffnet sich; nach 3,2 s qualmt der Motor (`engineHp=150`) und nach 4 s explodiert der Wagen exakt einmal ohne Kettenreaktion | offen |
| VD02 | **Beidseitiger Schaden (S4.5, 2 PCs oder `fakepeer`):** Als Nicht-Besitzer auf einen Reifen und eine Scheibe des Partner-Autos schießen bzw. das Auto mit Sprengstoff/Schüssen zerstören | Kopie nimmt Schaden an (`remote_damage=1`) und meldet `TyreBurst` / `WindowSmash` / `VehicleExplode` per `Ev::VehicleAction (17)` an den Besitzer zurück; beim Besitzer platzt derselbe Reifen/dieselbe Scheibe ohne Ping-Pong; in **F4 → Diagnose → Fahrzeugdetails & Typen (S4.4–S4.7)** steigen `Fern-Schäden aus/ok` | offen |
| VD03 | **S4.4 Live-Aussehen (2 PCs):** Fahrzeugbesitzer ändert per Mod-Menü/Werkstatt ein Mod-Item, Preset oder den Schmutzpegel (`dirt`) | Spätestens nach 0,5 s (2-Hz-Live-Watcher) sendet der Besitzer `Life::Update` ohne Respawn; beim Partner ändern sich Tuning und Schmutz direkt am laufenden Auto; `Live-Optik-Updates` in F4 steigt | offen |
| VD04 | **S4.6 Licht, Fernlicht, Blinker, Hupe & Kofferraum (2 PCs):** Fahrer schaltet Licht/Fernlicht um, hupt und öffnet Motorhaube/Kofferraum | Alle Zustände erscheinen beim Partner über `Msg::VehicleDetail (12)` & `Ev::VehicleAction (17)` (verifizierte RAGE-VI-Lichtkanal-Hashes `0xC6A2C4F2` / `0xE3A0BAC9` / `0xE91D4563` / `0xF9C8D7FC`) | offen |
| VD05 | **S4.7 Alle Fahrzeugarten (2 PCs oder `fakepeer --scenario veh_types`):** Motorrad/Fahrrad/Quad fahren, Boot ankern, Hubschrauber starten und Flugzeug mit eingezogenem Fahrwerk fliegen | **F4 → Diagnose → Fahrzeugdetails & Typen (S4.4–S4.7)** erkennt den exakten Typ (`Motorrad`, `Boot`, `Hubschrauber`, `Flugzeug`); Motorrad behält Schräglage, Boot kämpft nicht gegen Wellen-Auftrieb (`pullZScale=0.35`) und synchronisiert Anker, Heli-Rotor dreht mit, Flugzeug-Fahrwerk & hohe Fluggeschwindigkeit (`28 m`-Snap, `450 ms`-Extrapolation) laufen flüssig | offen |
| VD06 | **Diagnose-Snapshot, CSV & Einstellungen:** In F4 `Beidseitiger Fahrzeugschaden` umschalten, `Netz-Log (CSV)` aktivieren und `Diagnose-Bericht speichern` klicken | `diag-*.txt` enthält den Abschnitt `VehicleDetails (S4.4-S4.7)`, `netlog-*.csv` zählt `veh_detail_in,veh_detail_out` + `ev_veh_in,ev_veh_out` ohne Spaltenversatz | offen |

### S4.9 & S4.10 Eigene Fahrzeuge & NPC-Autos klauen (Port 27327, [Konzept](vehowner.md))

[Konzept](vehowner.md) · [Engine-Befunde](research/vehowner.md). Ein-PC-Prüfung auf Port `27327` mit
`fakepeer --listen --port 27327 --scenario carjack --verbose` bzw. `--scenario personal --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| VH07 | Im Einzelspieler in dein getuntes Lieblingsauto steigen → **F4 → Sitzung → Aktuelles Auto merken**, danach als Gast bei `fakepeer --listen --port 27327 --scenario personal --verbose` beitreten (`127.0.0.1 27327`) | `mods\Luz\LuzLink\personal-vehicle.ini` enthält 64-Bit-Modell + S4.4-Mod-Items/Preset/Schmutz; nach dem SkyCam-Beitrittsflug spawnt dein getuntes Auto automatisch neben dir auf festem Boden (`SET_VEHICLE_ON_GROUND_PROPERLY`) und erscheint im `fakepeer`-Log mit `persFlag=1` | offen |
| VH08 | Während VH07: **F4 → Sitzung → Privatfahrzeug-Zugriff** nacheinander auf `Nur Beifahrer` und `Gesperrt` stellen (auch mit 2 PCs testen) | Partner empfängt `PersonalVehSync`: bei `Nur Beifahrer` wird Einsteigen auf Sitz `-1` auf einen Beifahrersitz umgeleitet (kein Takeover); bei `Gesperrt` bleiben die Türen persistent gesperrt (`_SET_VEHICLE_DOORS_LOCKED_FOR_PED`); nach Zurückstellen auf `Alle` wieder frei | offen |
| VH09 | Zu Fuß > 50 m weggehen und **F4 → Sitzung → Eigenes Fahrzeug rufen** drücken | Das gespeicherte Privatfahrzeug wird 5,5 m neben dir auf dem Boden bereitgestellt, ohne Duplikat im 25-m-Nahbereich; dein lokaler Spielstand bleibt unberührt | offen |
| VH10 | `fakepeer --listen --port 27327 --scenario carjack --verbose`, im Spiel beitreten (`127.0.0.1 27327`), zum S3.3-Ambient-Auto mit NPC-Fahrer laufen und **Einsteigen (`F`/`Y`)** drücken | `CarjackStart` → `fakepeer` wirft den NPC-Fahrer aus Sitz `-1` (`host ejected npc=... reaction=Flee`), gibt den Fahrersitz frei und übergibt den Wagen per S3.1 `Ask → Give → Confirm` nahtlos an dich; der herausgezerrte NPC rennt flüchtend weg | offen |
| VH11 | **2 PCs (S3.3-Verkehrsauto & Streifenwagen klauen):** Host teilt laufenden Straßenverkehr (S3.3), Gast zieht erst einen Zivil-NPC und dann einen Polizisten aus dem Wagen | Beim Host steigt der Zivil-NPC aus und flieht (`TASK_FLEE_PED`), der Polizist wehrt sich (`TASK_COMBAT_PED`) und S3.4 meldet 2 Sterne; das geklaute Auto gehört sofort dem Gast bei laufendem Motor und ohne Rücksprung | offen |
| VH12 | **Diagnose, CSV & `Einfg`-Hot-Reload:** In F4 `Diagnose-Bericht speichern`, danach während aktivem Lock (`Gesperrt`) Sitzung verlassen bzw. `Einfg` drücken | `diag-*.txt` enthält den `Personal & Carjack (S4.9/S4.10)`-Block, `netlog-*.csv` zählt `ev_veh_in,ev_veh_out`; beim Verlassen/Reload werden alle Türsperren sauber freigegeben und das eigene Originalfahrzeug bleibt erhalten | offen |
| VH13 | Port 27327, zwei Spieler. Beifahrer bei 0 und 2,9 m/s einsteigen lassen, Tür blockieren, danach exakt 3 m/s erreichen | Tür-Task einmal, bei Erfolg kein Sprung, bei Blockade nach 3,5 s oder ab 3 m/s direkter Eintritt. Abbruch und belegter Sitz verdrängen niemanden | offen |
| VH14 | Port 27327, Motorrad und Cabrio, Rollen tauschen, seitliche Kollision | Fahrer- und Beifahrerpuppe bleiben bis zum echten Ausstieg auf dem Sitz | offen |
| VH15 | Port 27327, gemeinsames Auto, Sender wechseln, ausschalten, Fahrer tauschen und aussteigen | Sender folgt dem Fahrer. Danach lokales Radio frei. F4, Bericht und CSV prüfen. Mit `--scenario passenger` zusätzlich Funkverkehr und Gespann beobachten | offen |
| VH16 | Port 27327, Anhänger und separat Abschleppwagen mit leerem Auto, Kurven und Rückwärtsfahrt, abkuppeln, außer Sicht und zurück | Je zwei NetIds, kein Doppelspawn. Knickwinkel folgt dem Original, nach Lösen kein Mitziehen. E04 separat bei über 90 FPS wiederholen, TAA-Zittern und Tickzeiten protokollieren | offen |

### S5.1–S5.4 Waffen, Zielen, Schüsse, Werfen (Port `27328`, [Konzept](kampf.md))

Vorher `[combat] probe=1` in `LuzLink.ini`, mit dem Build aus `build\s5` oder neuer. Start:
`fakepeer --listen --port 27328 --scenario combat --verbose`, im Spiel beitreten (`127.0.0.1 27328`). Die Puppe zielt
nach **Norden**: dort 50 m frei lassen. Eine Runde dauert 12 s.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| KA01 | Neben der Puppe stehen, Sekunde 0–2 (Pistole) | Hebt sie die Waffe und zeigt nach Norden? Beide Arme natürlich (nicht verdreht)? Ruckt die Mündung bei den 3 Schüssen? | offen |
| KA02 | Sekunde 2–4 (Schrot, dann Schalldämpfer) | Schrot: **ein** Knall, mehrere Einschläge. Schalldämpfer-Schuss: **kein** Knall | offen |
| KA03 | Sekunde 4–5,5 (Zielen im Gehen) | Geht sie mit erhobener Waffe, ohne Stottern und ohne stehenzubleiben? | offen |
| KA04 | Sekunde 6–12 (Granate, Rakete, geschätzter Wurf) | Fliegt je eine Attrappe (Granate im Bogen, Rakete gerade)? **Genau eine** Explosion je Wurf am Ende der Bahn, ohne dich zu verletzen? Nichts bleibt liegen? | offen |
| KA05 | **Selbst werfen** neben dem `fakepeer`: Granate, Molotow, Haftbombe, Raketenwerfer (je einmal) | Im `fakepeer`-Fenster `throw event sub=5 … est=0` (gut) oder `est=1` (Spiel zeigt das Projektil nicht), danach `sub=6`. Im `LuzHook.log` `your projectile … seen` / `gone … blast type N`. Bitte beides schicken | offen |
| KA06 | F4 → „Arme folgen dem Ziel“ aus und wieder an; „Partner zielt“ aus | Wirkt sofort; steht in `[combat]`. Falls die Arme in KA01 schief waren: Wie sieht es ohne IK aus? | offen |
| KA07 | **2 PCs:** Beifahrer zielt und schießt aus dem Auto; im Stand und im Gehen zielen; Schalldämpfer-Waffe | Partner-Figur zielt aus dem Sitz in die richtige Richtung, kein Treffer im eigenen Auto, keine doppelten Explosionen bei Granaten | offen |

### S5.5 & S5.6 Nahkampf, Takedowns, Treffer & Schaden (Port `27328`, [Konzept](schaden.md))

[Konzept](schaden.md) · [Engine-Befunde](research/kampf.md). Ein-PC-Prüfung auf Port `27328` mit
`fakepeer --listen --port 27328 --scenario damage --verbose` bzw. `--scenario melee --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| C01 | `fakepeer --listen --port 27328 --scenario damage --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27328`), auf die Partner-Puppe schießen (Friendly Fire Standard `aus`) | Puppe nimmt keinen Schaden, in **F4 → Diagnose → Kampf & Nahkampf (S5.5/S5.6)** steigt `FF blockiert` (`friendlyFireBlocked`) und im `fakepeer`-Log erscheint kein Partner-Schaden | offen |
| C02 | Während C01 auf den geteilten S3.1-NPC neben `fakepeer` schießen (auch mit Schrotflinte / Kopfschuss) | Treffer gehen per `Ev::Damage (15)` an `fakepeer` (Schrot-Kugeln desselben Ticks werden zu 1 Treffer gebündelt, `gebündelt >= 1`); bei `0 LP` bestätigt `fakepeer` zuverlässig `DamageOp::Killed` (S5.7) und der NPC bleibt als Ragdoll liegen | offen |
| C03 | **2 PCs (Friendly Fire S5.9 + 6-Zonen-Rüstung):** Beide Spieler aktivieren **F4 → Einstellungen → Friendly Fire (S5.9)**; Partner mit Schutzweste erst in den Torso, dann in den Kopf schießen | Host synchronisiert `FriendlyFireSync` (Feed-Hinweis erscheint); Torso-Treffer ziehen zuerst die aktive GTA-VI-Rüstungszone ab (`VI_GET_PED_VITAL`/`VI_SET_PED_VITAL`), Restschaden geht auf die LP (`1,5×` bei Kopfschuss); nach Abschalten wieder komplett geschützt | offen |
| C04 | **2 PCs (S3.1-NPCs & Cops gemeinsam bekämpfen, S5.6/S5.7/S3.4):** Gast schießt auf Host-besessene Passanten/Polizisten (Kopf & Körper) | Host wendet Schaden über 6-Arg-`APPLY_DAMAGE_TO_PED` an (`2,0×` Kopfschuss), S3.4 meldet Fahndungssterne (`1★`/`2★`) und beim Tod sendet der Host `DamageOp::Killed` (S5.7) — der NPC stirbt synchron und zuckt beim Gast nicht wieder hoch | offen |
| C05 | `fakepeer --listen --port 27328 --scenario melee --verbose` (oder 2 PCs): im Nahkampf auf den geteilten NPC einschlagen, schubsen und von hinten einen Stealth-Takedown ausführen | **F4 → Diagnose → Kampf & Nahkampf (S5.5/S5.6)** zählt `Nahkampf S/E` und `Takedowns S/E` über `Ev::Melee (19)` sowie `Msg::AimOrMelee (13)`; beim Gegner wirkt der physische Stagger-/Schubs-Impuls (`APPLY_FORCE_TO_ENTITY`), Schaden zählt genau einmal über S5.6 (kein Doppelschaden) | offen |
| C06 | **Diagnose, CSV & `Einfg`-Hot-Reload:** In F4 `Netz-Log (CSV)` aktivieren, `Diagnose-Bericht speichern` klicken und während/nach einem Gefecht `Einfg` drücken | `diag-*.txt` enthält den `Combat & Melee (S5.5/S5.6)`-Block, `netlog-*.csv` zählt `melee_in,melee_out,ev_dmg_in,ev_dmg_out,ev_melee_in,ev_melee_out` ohne Spaltenversatz; nach `Einfg`-Reload kein Absturz und Story-Figuren (`PERSCHAR`) bleiben intakt | offen |

### S5.8 & S5.10 Niederschlag, Wiederbeleben & Nachladen (Port `27328`, [Konzept](niederschlag.md))

[Konzept](niederschlag.md) · [Engine-Befunde](research/niederschlag.md). Ein-PC-Prüfung auf Port `27328` mit
`fakepeer --listen --port 27328 --scenario downed --verbose` bzw. `--scenario reload --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| C07 | `fakepeer --listen --port 27328 --scenario downed --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27328`), von Polizei/NPC/Sturz auf niedrige LP bringen lassen (F6) | Kein `Wasted`-Bildschirm! Spieler geht bei `<= 15–30 LP` in den 30-s-Niederschlag (geduckte Bodenpose, Kamera frei, Waffen gesperrt, rotes Banner unten `AM BODEN · XX s · Rücktaste halten zum Aufgeben`), `fakepeer` belebt dich automatisch nach 1 s wieder → Aufstehen mit **50 % LP** + 2 s Schonzeit | offen |
| C08 | **Partner wiederbeleben (2 PCs):** Partner fällt in den Niederschlag; auf `< 2,5 m` herangehen und **E** erst kurz loslassen (Abbruch), dann **2,0 s halten** | Namensschild zeigt `AM BODEN XX s` + Haltebalken `E halten · Wiederbeleben`, S10.8-Partner-HUD zeigt `AM BODEN (XX s)`; beim Halten pausiert der Bleedout-Timer beim Opfer, Abbruch lässt ihn weiterlaufen, nach 2,0 s steht der Partner mit 50 % LP wieder auf | offen |
| C09 | **Aufgeben / Verbluten & SkyCam-Koop-Respawn:** Im Niederschlag **Rücktaste halten (1,5 s)** bzw. 30 s ablaufen lassen | Sauberer **SkyCam-Koop-Respawn** mit 100 % LP neben dem Partner **ohne** Krankenhaus-Zeitsprung (Weltuhr des Hosts bleibt unverändert); bei unvermeidbarem Soforttod (Fahrzeug-Explosion) greift `RESURRECT_PED` + Koop-Respawn ohne Sitzungsabbruch | offen |
| C10 | **Beide am Boden (2 PCs):** Beide Spieler gehen gleichzeitig in den Niederschlag | Sofortiger gemeinsamer `BothDownRespawn` mit 100 % LP ohne 30 s Wartezeit; alle Steuerungssperren werden sauber freigegeben | offen |
| C11 | **S5.10 Nachladen & Waffenrad:** `fakepeer --listen --port 27328 --scenario reload --verbose`, im Spiel beitreten (`127.0.0.1 27328`), Puppe beobachten + eigenes Waffenrad (`Tab`) halten | Puppe spielt die echte Nachlade-Animation (`MAKE_PED_RELOAD`) bei jedem `kReloading`-Zyklus ab (`S5.10 Puppen-Nachladen` steigt in **F4 → Diagnose → Niederschlag & Nachladen**); bei geöffnetem Waffenrad (`Tab`) bleibt das Spiel in Echtzeit (`no_wheel_slowmo=1`) | offen |
| C12 | **Diagnose, CSV & `Einfg`-Hot-Reload im Niederschlag:** In F4 `Diagnose-Bericht speichern`, danach während aktivem Niederschlag Sitzung verlassen bzw. `Einfg` drücken | `diag-*.txt` enthält `Downed & Reload (S5.8/S5.10)`, `netlog-*.csv` zählt `ev_down_in,ev_down_out` ohne Spaltenversatz; nach Verlassen oder `Einfg` sind Steuerung, Bewegung und Verwundbarkeit sofort wieder frei (kein eingefrorener Spieler) | offen |

### S6.1–S6.5 Überfälle, Geiseln, Beute & Flucht (Port `27332`, [Konzept](ueberfaelle.md))

[Konzept](ueberfaelle.md) · [Engine-Befunde](research/ueberfaelle.md). Ein-PC-Prüfung auf Port `27332` mit
`fakepeer --listen --port 27332 --scenario robbery --verbose` (S6.6 Große Coups ist pausiert).

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| RB01 | `fakepeer --listen --port 27332 --scenario robbery --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27332`) | Überfall-Zyklus läuft über `Ev::Robbery (23)` durch: `Threatened → Emptying → LootReady → Escaping`, S6.2-Alarm koppelt `2★`, S6.4-Beute (`$800`) wird 50/50 geteilt (`$400` je Spieler, Doppel-Claim abgelehnt), S6.5-Versteck-Flucht senkt die Fahndung gemeinsam auf `0★` | offen |
| RB02 | **2 PCs (S6.1 + S6.2 Ladenüberfall zu zweit):** Gemeinsam einen Laden betreten; erst ein Spieler, dann beide zielen auf den Kassierer | Kassierer wird in S3.1 übernommen und hebt die Hände (`HandsUp`), beide erhalten sofort `2★` über S3.4 (`WantedController::reportCrime`), Fortschritt in **F4 → Diagnose → Überfälle & Geiseln (S6.1–S6.5)** läuft zu zweit spürbar schneller (`1,5×`) bis `Bereit` (`LootReady`) | offen |
| RB03 | **2 PCs (S6.3 Geiseln & Einschüchtern):** Während des Überfalls auf Kunden/Passanten `< 16 m` im Laden zielen bzw. Warnschuss abgeben | Kunden/Passanten werden in S3.1 übernommen und reagieren bei beiden Spielern synchron (`HandsUp` / `Cower` / `Flee`); ohne weitere Bedrohung werden sie nach `12 s` automatisch freigegeben (`Released`) | offen |
| RB04 | **2 PCs (S6.4 Beute 50/50 & `setStoryCash`):** Kassen-Beute einsammeln (oder **F4 → Sitzung → Kassen-Beute nehmen**); danach Modus auf `Finder behält alles` testen | Im Standard `50/50 teilen` steigt das echte Spiel-Bargeld (`currency_cash`) bei beiden Spielern um exakt die Hälfte (Finder ohne Doppel-Gutschrift, Partner erhält Feed-Meldung „Partner hat Beute geteilt“); bei gleichzeitigem Zugriff verhindert der 32er-Claim-Ring Doppel-Beute (`abgel. >= 1`); im Modus `Finder behält alles` geht 100 % an den Finder | offen |
| RB05 | **2 PCs (S6.5 Flucht, Versteck & Tarnung):** Mit aktiver `2★`-Überfall-Fahndung gemeinsam die Sichtlinie verlieren; erst versteckt sich nur ein Spieler in einem fremden Interior, dann wechselt der zweite ungesehen das Fahrzeug (oder versteckt sich ebenfalls) | Solange nur **ein** Spieler gedeckt ist (`Deckung L/P 1/0`), bleiben die Sterne bestehen; sobald **beide** `4 s` lang gedeckt und ungesehen bleiben (`1/1`), löst der Host `EscapeClear` aus und beide verlieren gleichzeitig die Fahndung (`0★`); trennen sich beide `> 180 m`, greift sauber S3.4-Einzelflucht | offen |
| RB06 | **Diagnose, CSV, Manifest & `Einfg`-Hot-Reload:** In **F4 → Einstellungen** `[robbery]`-Schalter umschalten, `Netz-Log (CSV)` aktivieren, `Diagnose-Bericht speichern` und während/nach einem Überfall `Einfg` drücken | `LuzLink.ini` speichert `[robbery]` (`enabled`, `hostages`, `split_mode`, `hideout_escape`), `diag-*.txt` enthält `Robbery (S6.1-S6.5)`, `netlog-*.csv` zählt `ev_rob_in,ev_rob_out` ohne Spaltenversatz; `GetProcAddress("setStoryCash")` und `Einfg`-Hot-Reload laufen ohne Absturz | offen |

### S7.1, S7.6, S7.7 Wirtschaft, Unterkünfte & Inventar (Port `27333`, [Konzept](wirtschaft.md))

[Konzept](wirtschaft.md) · [Wirtschaftstests](../tests/economy.inc). Ein-PC-Prüfung auf Port `27333` mit
`fakepeer --listen --port 27333 --scenario economy --verbose` (sowie `--scenario property` und `--scenario inventory`).

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| EC01 | `fakepeer --listen --port 27333 --scenario economy --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27333`) | Vorheriges Einzelspieler-Bargeld wird gesichert (`F4 → Diagnose → Wirtschaft`: `SP-Geld gesichert`), Gast startet mit Koop-Profil (`profile-guest.json`), empfängt `$1.500` Transfer (Duplikat blockiert) + `$500` Beute-Grant (`setStoryCash` non-blocking, kein Ruckler) | offen |
| EC02 | **S7.1 Gast-Profil & Einzelspieler-Wiederherstellung:** Nach EC01 Sitzung über **F4 → Verlassen** beenden | `mods\Luz\LuzLink\profile-guest.json` enthält den neuen Koop-Kontostand; das Spiel-Bargeld springt sauber auf den gesicherten Einzelspieler-Betrag zurück (auch wenn `setStoryCash` asynchron nachlaufen muss) | offen |
| EC03 | **2 PCs (S7.1 Geld senden & Konservierung):** Host drückt **F4 → Sitzung → 500 $ an Partner senden** | Beim Host sinkt das Bargeld um `$500`, beim Gast steigt es um `$500` mit Feed-Meldung; schaltet der Gast `Geld-Transfers` aus, wird der Betrag beim Host sauber zurückgebucht (`Rückb. >= 1`) | offen |
| EC04 | **S7.6 Unterkunft teilen & einladen (`fakepeer --listen --port 27333 --scenario property --verbose`):** Im Spiel beitreten, eingehende Einladung über **F4 → Sitzung → Immobilien-Einladung annehmen** annehmen | Immobilien-Register zeigt beide geteilten Objekte (`Vice Beach Safehouse`, `Ocean Garage`), Spieler landet ohne Durchfallen (`REQUEST_COLLISION_AT_COORD`) am Eingang, S3.9 gleicht Interior-EntitySets ab | offen |
| EC05 | **S7.6 Garagen-Slots (bis 4 Fahrzeuge):** In ein Fahrzeug steigen und **F4 → Sitzung → Auto in Garagen-Slot sichern** auslösen | Garagen-Zähler steigt (`1/4` .. `4/4`), Fahrzeug-Modell-Hash & Slot werden in `profile-<rolle>.json` gespeichert; Zugriffsmodus `Alle / Mit Einladung / Privat` über **F4 → Einstellungen** umschaltbar | offen |
| EC06 | **S7.7 Inventar anwenden (`Snack` & GTA-VI-Zonenrüstung):** Leicht verletzt **F4 → Sitzung → Snack essen (+25 LP)** testen | Lebenspunkte steigen um `+25 LP` (gedeckelt auf Max-HP), Snack-Bestand sinkt um 1 und bleibt nach Sitzungs-Neustart im Koop-Profil erhalten; kein Absturz / kein `SET_PED_ARMOUR`-Timer-Bug | offen |
| EC07 | **S7.7 Item an Partner übergeben (`fakepeer --listen --port 27333 --scenario inventory --verbose`):** **F4 → Sitzung → Medkit an Partner geben** drücken | `fakepeer` erhält `ItemTransfer` und sendet `ItemAck`; eingehende Items erscheinen im Inventar, Duplikate werden abgewiesen, bei vollem Empfänger-Stack bucht der Sender sauber zurück | offen |
| EC08 | **Diagnose, CSV, Manifest & `Einfg`-Hot-Reload:** `[economy]`-Einstellungen im Luz-Menü/F4 umschalten, `Netz-Log (CSV)` aktivieren, `Diagnose-Bericht speichern`, danach `Einfg` drücken | `diag-*.txt` enthält `Economy (S7.1/S7.6/S7.7)`, `netlog-*.csv` zählt `ev_econ_in,ev_econ_out` ohne Spaltenversatz, `LuzLink.luz.json` vollständig auf Deutsch, `Einfg`-Hot-Reload ohne Crash und ohne blockierten Frame (`< 1,0 ms`) | offen |

### S7.2, S7.4, S7.5 & S7.6 Läden, Waffen-Aufsätze, Werkstatt & Unterkünfte (Port `27333`, [Konzept](laeden.md))

[Konzept](laeden.md) · [Engine-Befunde](research/laeden.md). Ein-PC-Prüfung auf Port `27333` mit
`fakepeer --listen --port 27333 --scenario shops --verbose`. Für echte Bargeld-Abbuchungen vorab die neu gebaute
`LuzHook.dll` (mit dem 16-Byte-`Entity`-Fix in `cash.cpp`) einsetzen.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| LA01 | `fakepeer --listen --port 27333 --scenario shops --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27333`) | Kompletter S7.2/S7.4/S7.5/S7.6-Zyklus über `Ev::Economy (24)` (Sub-Ops `15` und `20..29`): Einkauf (`$150`), Waffen-Aufsätze + Taschenlampe auf der Puppe, Werkstatt-Reparatur/Wäsche, Unterkunfts-Einladung, Schlaf-Zustimmung (`+6 h`) und Garagen-Abruf; `F4 → Diagnose → Läden, Waffen-Mods & Werkstatt` zählt alle Events | offen |
| LA02 | **S7.2 Läden & `F8`-Schnell-Käufe (2 PCs oder `fakepeer`):** Einen Laden betreten und etwas kaufen; zusätzlich **F4 → Sitzung → Quick-Shop: Snacks (`$100`) / Munition `+120` (`$150`) / Schutzweste (`$250`)** auslösen | Bargeld (`currency_cash`) sinkt nach `LuzHook`-Fix zuverlässig um den Preis, Lebenspunkte / Munition / Torso-Rüstung (`_FORCE_SET_PED_ARMOUR_ON_BODY_PART`) wirken sofort, Partner erhält Feed-Meldung (`ShopPurchase`) | offen |
| LA03 | **S7.4 Waffenladen & Waffen-Aufsätze (2 PCs):** Waffe mit Zielfernrohr, Schalldämpfer, Magazin, Finish/Tint und eingeschalteter Taschenlampe ausrüsten bzw. im Waffenladen umbauen und Waffe wechseln | Partner-Puppe übernimmt alle Aufsätze/Finishes (`_ADD_WEAPON_OBJECT_COMPONENTS`) sowie den Taschenlampen-Zustand (`_SET_FLASHLIGHT_ON_WEAPON_OBJECT`) direkt beim Waffenwechsel ohne Absturz (`F4 → Diagnose`: `Waffen-Mods S/E`) | offen |
| LA04 | **S7.5 Werkstatt & Live-Reparatur/-Wäsche (2 PCs):** Zu zweit in einem geteilten Auto (Beifahrer bleibt im Auto); Fahrzeug beschädigen/verschmutzen, dann **F4 → Sitzung → Werkstatt: Reparieren (`$250`)** und **Waschen (`$50`)** sowie reguläres Tuning testen | Reparatur (`SET_VEHICLE_FIXED`) und Wäsche (`SET_VEHICLE_DIRT_LEVEL(0.0)`) wirken sofort bei **beiden** Spielern; Beifahrer wird in der Werkstatt nicht herausgeworfen, Tuning-Teile folgen live über S4.4/S4.5 | offen |
| LA05 | **S7.6 Kooperatives Schlafen (`+6 h`) & Unterkunfts-Einladung (2 PCs):** Ein Spieler löst **F4 → Sitzung → In Unterkunft einladen** aus, der andere nimmt an; danach schlägt ein Spieler **Schlafen (+6 h)** vor, erst ablehnen/auslaufen lassen, dann gemeinsam zustimmen | Einladung teleportiert kollisionssicher zum Eingang; Uhr läuft bei einseitiger Anfrage **nicht** weiter; erst bei Zustimmung beider Spieler springt die Host-Uhr (`ADD_TO_CLOCK_TIME`) um `+6 h` vor und S3.7 gleicht die Tageszeit beim Gast an | offen |
| LA06 | **S7.6 4-Platz-Tuning-Garage (`garage.ini`), CSV & `Einfg`-Hot-Reload:** Zwei verschiedene getunte Autos auf Garagenplatz 1 und 2 sichern (**F4 → Sitzung → Garagen-Platz wechseln / Fahrzeug speichern**), weglaufen und beide nacheinander abrufen; `Diagnose-Bericht speichern` + `Einfg` | `mods\Luz\LuzLink\garage.ini` enthält Modell + S4.4-Tuning-Items; beide Autos spawnen vollständig getunt auf dem Boden; `diag-*.txt` zeigt `Shops, Weapon Mods & Workshops (S7.2/S7.4/S7.5/S7.6)`, `netlog-*.csv` zählt `ev_econ_in,ev_econ_out`, `Einfg`-Reload ohne Absturz | offen |

### S8.1 und S8.5 Story

[Konzept](story.md) · [F9, H10 und F12](research/story.md) · Port `27334`

| ID | Schritt | Erwartung | Status |
|---|---|---|---|
| ST01 | `fakepeer --listen --port 27334 --scenario story --seconds 90` starten. Als Gast verbinden, F4 → Sitzung → Story-Kopie annehmen. | Vor Annahme nur Angebot. Erst nach erfolgreicher Sicherung Transfer. „Im Speicher geprüft“ erscheint. Keine Ladeanforderung und kein Überschreiben des lokalen Standes. | offen |
| ST02 | Mit zwei Testprofilen am Host regulär speichern, dann im F4-Sitzungsmenü anbieten. Am Gast einmal nicht annehmen und nach Neuverbindung annehmen. | Frist 120 s. Bei Annahme auf beiden Seiten geprüft. Nur der letzte vollständige Story-Slot wird übertragen. Profil und Einstellungen bleiben lokal. Dauer der Sicherung messen. | offen |
| ST03 | Während des Transfers trennen und erneut verbinden. Mit fehlendem Sicherungsordner im isolierten Testprofil wiederholen. | Kein Restfortschritt oder automatisches Wiederannehmen. Bei gescheiterter Sicherung keine Datenfreigabe. | offen |
| ST04 | Wechsel in einer Mission erzwingen. PLAYER_SWITCH-Trace und LuzHook.log mit den Rollen vor und nach dem Wechsel vergleichen. Beide Seiten gleichzeitig wechseln lassen. | Beginn und Ende je Seite, keine Puppenübernahme des aktiven Spielers, vereinbarte Rollen nach 500 ms Ruhe wieder aktiv. Kein nachgeholter Bewegungssprung. | offen |
| ST05 | Mit `[story] wheel=1` neu starten. Solo-Rad mit Tastatur und Controller vor, während und nach der Verbindung prüfen. Auch bei niedriger Skriptfrequenz halten und kurz tippen. | Nur im Koop soll das Rad gesperrt sein. Eingabelücken und andere blockierte Aktionen dokumentieren. | offen |
| ST06 | Beim Wechsel Leitung unterbrechen, Sitzung neu aufbauen, F4-Diagnose und CSV prüfen. | Keine hängen gebliebene Wechselmeldung. Ohne weitere Impulse endet die Fernsperre nach fünf Sekunden. Save- und Cutscene-Zähler stimmen mit dem Log überein. | offen |

### S8.2 Mission starten (Port `27334`, [Konzept](mission.md))

[Konzept](mission.md) · [Engine-Befunde](research/mission.md). Ein-PC-Prüfung auf Port `27334` mit
`fakepeer --listen --port 27334 --scenario mission --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| M01 | `fakepeer --listen --port 27334 --scenario mission --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27334`) | Gast aktiviert sofort Solo-Stillhalten (`F4 → Diagnose → Story-Missionsstart (S8.2)`: `Gast still`), empfängt `MissionStart` + 30-s-Flug-Einladung + S8.8-Zieltext (`Meet Lucia at the dock`), Duplikat wird blockiert, Cutscene-Freigabe schaltet sauber auf `Regie` und wieder zurück auf `Aktiv` → `Freie Welt` | offen |
| M02 | **S8.2 Flug-Einladung (`SkyCam`):** Während M01 (oder im 2-PC-Spiel nach Host-Missionsstart) **F4 → Sitzung → Zur Mission des Hosts fliegen** wählen | F4-Karte schließt sich automatisch, `InviteReply{accepted=1}` geht an den Host, `SkyCam`-Flug setzt den Gast sauber neben dem Missionsstart des Hosts ab | offen |
| M03 | **S8.2 Gast-Baseline-Restore bei Verlassen & `Einfg`:** Nach M01 Sitzung verlassen (und erneut testen mit `Einfg`-Hot-Reload während laufender Sitzung) | `SET_MISSION_FLAG` (`[0x98F84A8]`) wird exakt auf die vor Beitritt gesicherte Baseline zurückgestellt; Solo-Missionsmarker und Zufallsereignisse funktionieren danach im Einzelspieler wieder normal | offen |
| M04 | **2 PCs (Manueller S8.2-Test-Trigger & Host-Vorrang):** Host drückt **F4 → Sitzung → Test-Mission starten (S8.2)**, dann **Partner zur Mission einladen**, danach **Test-Mission beenden (S8.2)** | Gast erhält sofort Start-Benachrichtigung + Flug-Einladung; `F4 → Diagnose` zeigt synchron `Aktiv #1` → `Freie Welt`; Host-Vorrang verhindert jede Überschreibung durch den Gast | offen |
| M05 | **2 PCs (Echte Story-Mission starten):** Beide verbunden (`> 200 m` Abstand); Host löst eine echte Story-Mission aus | Host-Detektor erkennt Mission nach `600 ms` Hysterese (ohne Fehlalarm in Menüs), S3.1 pinnt nahe Missions-Entities automatisch, Gast bekommt die 30-s-Flug-Einladung; während der Intro-Cutscene greift `cutscene_release=1` (Puppe kämpft nicht gegen die Regie, kein falscher `DESYNC`) | offen |
| M06 | **Diagnose, CSV & Manifest:** In **F4 → Einstellungen** `[story]`-Schalter umschalten, `Netz-Log (CSV)` aktivieren und `Diagnose-Bericht speichern` | `LuzLink.ini` speichert `[story]` (`mission_sync`, `suppress_guest`, `invite_on_start`, `cutscene_release`), `diag-*.txt` enthält `Mission Start (S8.2)`, `netlog-*.csv` zählt `ev_mission_in,ev_mission_out` ohne Spaltenversatz, `LuzLink.luz.json` vollständig auf Deutsch | offen |

### S8.1*, S8.4*, S8.7, S8.8 & S8.9 Story-Koop (Port `27334`, [Konzept](story-coop.md))

[Konzept](story-coop.md) · [Engine-Befunde](research/story-coop.md). Ein-PC-Prüfung auf Port `27334` mit
`fakepeer --listen --port 27334 --scenario storycoop --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| SC01 | `fakepeer --listen --port 27334 --scenario storycoop --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27334`) | Kompletter S8-Zyklus über `Msg::StorySync (16)`, `Ev::Cutscene (30)` (Sub-Ops `1..5`) und `Ev::MissionState (28)` (Sub-Ops `20..26`): H10-Schreibschutz aktiv, Begleiter-Hinweis erscheint, Cutscene-Kino-Blende + Skip-Abstimmung, 4 gelbe Missions-Blips + Checkpoint-Rückholung, Auto-Zuschau-Kamera + Rückkehr in den Freigang | offen |
| SC02 | **S8.1* H10 Gast-Autosave-Schutz & F9 Staging:** Als Gast beitreten → Spielstand-Dateien unter `getSavesPath()` prüfen; Story-Kopie annehmen → **F4 → Sitzung → Host-Spielstand stagen (geschützt, S8.1)** → Sitzung verlassen | Lokale SARC-Dateien tragen während der Sitzung `FILE_ATTRIBUTE_READONLY`, `before-luzlink-story` und `story-save-guard.ini` werden angelegt, `staged-host-story.bin` enthält den SHA-256-geprüften Host-Slot; beim Verlassen (und nach simuliertem Crash-Neustart) werden alle `READONLY`-Flags sauber gelöst | offen |
| SC03 | **S8.4* Regie-Freigabe & Begleiter-Hinweis (`F11`, 2 PCs):** Host startet Mission/Cutscene (`Test-Cutscene starten` oder echte Mission) | Während der Cutscene und für `500 ms` danach greift `shouldReleasePuppet` (Puppe kämpft nicht gegen die RAGE-Regie, kein falscher `DESYNC`); außerhalb von Cutscenes zeigt das Gast-HUD den dezenten `BEGLEITER`-Hinweis | offen |
| SC04 | **S8.7 Cutscene-Lockstep, Kino-Blende & Skip-Abstimmung (2 PCs):** Host startet Cutscene; erst schlägt nur **ein** Spieler **Cutscene überspringen** vor, danach stimmt der zweite zu; danach mit `cutscene_skip_mutual=0` testen | Bei `cutscene_skip_mutual=1` beendet erst die Zustimmung beider Spieler die Cutscene (`SkipCommit`), Kino-Blende (`_REVOKE_SCREEN_FADE_OUT`) hebt sich sauber auf; bei `0` beendet der Host sofort für beide | offen |
| SC05 | **S8.8 Missionsziele, „Zum Missionsziel fliegen“ (`SkyCam`) & Checkpoint:** Host drückt **Missionsziel hier setzen** (oder Wegpunkt in aktiver Mission) → Gast drückt **F4 → Sitzung → Zum Missionsziel des Hosts fliegen** → Host löst **Checkpoint hier senden** aus | Bis zu 4 gelbe `blip_style_objective`-Blips erscheinen beim Gast (PID-Leak-Schutz nach `Einfg` aktiv), `SkyCam` fliegt den Gast sanft zum Ziel bzw. Checkpoint ohne hartes Durchfallen | offen |
| SC06 | **S8.9 Ein-Figuren-Mission Auto-Zuschau-Kamera & Freigang-Wechsel:** Host aktiviert **Ein-Figuren-Mission starten (S8.9)** (oder startet Solo-Story-Mission); Gast drückt in F4 **Zuschau-Kamera verlassen → Freigang** und danach wieder **Host-Kamera zuschauen**; anschließend `Einfg` / Verlassen | Gast wechselt automatisch in die geglättete Host-Zuschau-Kamera (`Msg::StorySync 16`, eigener Körper sicher geparkt), kann jederzeit frei in den Freigang wechseln und zurück; bei Missionsende/`Einfg` werden Kamera, Blende und Spieler-Freeze garantiert freigegeben; `netlog-*.csv` zählt `story_in,story_out` | offen |

### S8.3, S8.5, S8.6 & S8.10 Fern-Missions-Entities, Figurenwechsel, Dialoge & Speichern (Port `27334`, [Konzept](dialoge.md))

[Konzept](dialoge.md) · [Engine-Befunde](research/dialoge.md). Ein-PC-Prüfungen auf Port `27334` mit
`fakepeer --listen --port 27334 --scenario dialogue --verbose` bzw. `--scenario story_save --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| DG01 | `fakepeer --listen --port 27334 --scenario dialogue --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27334`) | Oben mittig erscheint der Hinweis **„Lucia telefoniert“**, unten mittig die dunkle Glas-Untertitel-Leiste (`Lucia: Wache am Hintereingang …`), nach ~2,2 s verschwindet der Telefon-Hinweis sauber; `F4 → Diagnose → Dialoge & Anrufe (S8.6)` zählt `Zeilen ein >= 2`, `Dup >= 2`, `Anrufe ein >= 1` | offen |
| DG02 | **S8.6 Manueller Dialog-Test & Speech-Replay (2 PCs):** Host drückt **F4 → Sitzung → Test-Dialogzeile senden (S8.6)** (einmal mit `Puppen-Speech-Replay` an, einmal aus) | Beim Gast erscheint die Untertitel-Leiste kollisionsfrei unterhalb anderer HUD-Banner und blendet nach `5 s` sauber aus; `F4 → Diagnose → Dialoge & Anrufe` zeigt `Speech-Replay ang./ok/stumm` ohne Hänger oder Absturz | offen |
| DG03 | **S8.6 Echter Handy-Anruf & Story-Gespräch (2 PCs):** Ein Spieler nimmt im Spiel das Handy / startet einen Story-Anruf oder ein Missionsgespräch | Beim Partner erscheint der „Partner telefoniert“-Hinweis (`_GET_PLAYER_MOBILE_PHONE_MODE > 0`) und verschwindet nach dem Auflegen (`800 ms` Debounce); laufende Gespräche senden `ConversationStart/Line/End` über `Ev::Dialogue (29)` | offen |
| DG04 | **S8.10 Ein-PC-Save-Checkpoint (`fakepeer`):** `fakepeer --listen --port 27334 --scenario story_save --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27334`) | Host-Test-Mission endet (`Passed`) und sendet 2 `SaveCheckpoint`-Events; Gast sichert atomar `mods\Luz\LuzLink\profile-guest.json` (Einzelspieler-Spielstand bleibt unberührt), zeigt Toast „Koop-Fortschritt gesichert“ und `fakepeer` loggt `rx SaveAck ... acc=1` | offen |
| DG05 | **S8.10 Manuelles & Auto-Save-Speichern (2 PCs):** Host drückt **F4 → Sitzung → Koop-Fortschritt speichern (S8.10)** und löst danach einen echten Auto-Save / Missions-Abschluss aus | Gast-`profile-<rolle>.json` wird atomar (`.tmp` → `MoveFileExW`) aktualisiert, `F4 → Diagnose → Mission, Fern-Entities & Save` zählt `Saves` und `Ack` hoch, Einzelspieler-Spielstand des Gasts bleibt komplett unverändert | offen |
| DG06 | **S8.3 Fern-Missions-Entities bis 250 m (2 PCs):** Host startet eine Story-Mission (oder Test-Mission) und entfernt sich `160–230 m` von Missions-Fahrzeugen/-Peds | Mit `[story] far_missions=1` bleiben Host-Missions-Entities bis `250 m` beim Gast sichtbar (statt bei `130/150 m` ausgeblendet zu werden), Kollision wird vorab geladen (`REQUEST_COLLISION_AT_COORD`), `F4 → Diagnose` zeigt `fern > 0` | offen |
| DG07 | **S8.5 Charakterrad-Sperre & `switch_mode` (2 PCs):** In **F4 → Einstellungen** `Charakterrad-Sperre (S8.5)` aktivieren und Solo-Charakterrad drücken; danach `Figurenwechsel-Modus` zwischen `Rollen wiederherstellen` (`restore`) und `Koop-Rollentausch` (`swap`) bei einem Story-Wechsel testen | Bei `wheel=1` bleibt das Solo-Charakterrad gesperrt; nach einem erzwungenen Story-Wechsel stellt `restore` die vereinbarten Koop-Rollen wieder her, während `swap` bei Figurenwechsel sauber einen kooperativen Rollentausch (`roles_.ask`) anstößt | offen |
| DG08 | **Diagnose, CSV, Hot-Reload (`Einfg`) & Manifest:** `Netz-Log (CSV)` aktivieren, `DG01`/`DG04` kurz laufen lassen, `Diagnose-Bericht speichern` drücken und danach `Einfg` testen | `netlog-*.csv` zählt `ev_dlg_in,ev_dlg_out` und `ev_mission_in,ev_mission_out` ohne Spaltenversatz, `diag-*.txt` enthält `Dialogue & Calls (S8.6)` und `Mission & Save (S8.2/S8.3/S8.5/S8.10)`, nach `Einfg` bleiben keine hängenden Overlays zurück und `LuzLink.luz.json` ist 100 % auf Deutsch | offen |

### S9.2 & S9.3 Innenräume, Portal-Tracker & Nebenaktivitäten parallel (Port `27335`, [Konzept](presence.md))

[Konzept](presence.md) · [Engine-Befunde](research/presence.md). Ein-PC-Prüfung auf Port `27335` mit
`fakepeer --listen --port 27335 --scenario presence --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| PR01 | `fakepeer --listen --port 27335 --scenario presence --verbose`, im Spiel als Gast beitreten (`127.0.0.1 27335`) | Kompletter S9.2/S9.3-Zyklus über `Ev::Presence (25)`: Innenraum-Eintritt (`pinInterior`), Raumwechsel (`portalRefreshesTriggered >= 1`), parallele Nebenaktivität + 30-s-Einladung in F4 sichtbar, Ergebnis-Toast im Feed und sauberes Unpin beim Verlassen | offen |
| PR02 | **S9.2 Getrennte & gemeinsame Innenräume (2 PCs):** Host betritt einen begehbaren Laden/Innenraum (z. B. Waffenladen/Motel/Bar), während der Gast zunächst draußen bleibt; danach folgt der Gast in denselben Innenraum und beide laufen durch mehrere Räume/Türschwellen | Beim Eintritt des Hosts pinnt der Gast den Innenraum vorab (`F4 → Diagnose → Innenräume & Nebenaktivitäten`: `Pin bereit`); beim Nachkommen und Durchqueren von Türschwellen bleibt die Partner-Puppe durchgehend sichtbar (kein Portal-Culling/Unsichtbarwerden dank `FORCE_ROOM_FOR_ENTITY` + `RETAIN_ENTITY_IN_INTERIOR` + `RESET_ENTITY_ALPHA`), kein falscher `DESYNC` (`1500 ms` Portal-Mute) | belegt (14.12.) |
| PR03 | **S9.2 Manueller Portal-Refresh & Aufräumung beim Verlassen / `Einfg`:** Im Innenraum **F4 → Sitzung → Partner-Portal-Tracker auffrischen (S9.2)** testen; anschließend Innenraum verlassen sowie in einer zweiten Runde im Innenraum `Einfg` (Hot-Reload) auslösen | Manueller Refresh erhöht den Zähler in `F4 → Diagnose` ohne Ruckler; beim Verlassen oder `Einfg` werden `CLEAR_ROOM_FOR_ENTITY` und `UNPIN_INTERIOR` garantiert ausgeführt (keine im Speicher klebenden Interior-Pins) | offen |
| PR04 | **S9.3 Unabhängige parallele Nebenaktivitäten (2 PCs):** Host startet über **F4 → Sitzung → Parallele Nebenaktivität starten** (oder im Spiel ein Szenario/Minispiel), während der Gast gleichzeitig eine andere Aktivität (`Jagd / Angeln` oder lokales Szenario) startet und abschließt | Beide Spieler können vollständig unabhängig spielen, ohne dass einer aus seiner Aktivität gerissen wird; `F4 → Diagnose` zeigt `(parallel)`, beim Abschluss erscheint das Ergebnis (`ActivityResult`) beim Partner | belegt (14.12.) |
| PR05 | **S9.3 Optionale 30-s-SkyCam-Einladung (2 PCs):** Host drückt **F4 → Sitzung → Partner zu Aktivität einladen (S9.3)**; Test 1: Gast ignoriert die Einladung > 30 s; Test 2: Host lädt erneut ein und Gast drückt **F4 → Sitzung → Partner-Aktivität beitreten** | Bei Test 1 läuft die Einladung nach 30 s geräuschlos ab; bei Test 2 fliegt `SkyCam` den Gast sanft zur Position der Host-Aktivität und bestätigt mit `ActivityInviteReply(accepted)` | offen |
| PR06 | **Diagnose, CSV & Manifest:** In **F4 → Einstellungen** die `[world]`-Schalter `Innenraum-Sync`, `Portal-Tracker-Refresh` und `Parallele Nebenaktivitäten` umschalten, `Netz-Log (CSV)` aktivieren und `Diagnose-Bericht speichern` | `LuzLink.ini` speichert `[world]` (`interiors`, `portal_refresh`, `side_activities`), `netlog-*.csv` zählt `ev_pres_in,ev_pres_out` ohne Spaltenversatz, `diag-*.txt` enthält `Interiors & Activities (S9.2/S9.3)`, `LuzLink.luz.json` vollständig auf Deutsch | offen |

### S10 Karte, Chat und Partner-Anzeige (Port `27330`, [Konzept](comms.md))

`fakepeer --listen --port 27330 --scenario chat --verbose`, im Spiel `127.0.0.1 27330` beitreten. Bitte immer dazu:
was du siehst (Bild) und die Zeilen `comms (S10)` aus `LuzHook.log`.

| # | Was tun | Worauf achten, was mir schicken | Ergebnis |
|---|---|---|---|
| CH01 | Beitreten und Minimap **und** große Weltkarte (`M`/`P`) ansehen | Ein deutlich sichtbarer, sich bewegender Partner-Blip folgt Jason/Lucia auf **Minimap und Weltkarte** (`OV-25`, gültiger Blip-Style statt `1u`). Farbe passend oder klar abgesetzt? `comms (S10)`-Zeilen aus `LuzHook.log` sichern! | offen (`OV-25` Fix offen) |
| CH02 | Die ersten 10 s zusehen | Gruß, Zeile mit Umlauten und Emoji, `burst`-Zeilen unten links über der Minimap; sie verblassen nach 12 s. Ein Zusatz-Blip für sein Ziel erscheint, verschwindet und erscheint woanders | offen |
| CH03 | `Y` drücken, `Hallo äöü @€` tippen, `Enter`; zu Fuß und beim Fahren | Die Figur reagiert beim Tippen nicht (auch nicht auf `Y`, `T`, `F`, `Enter`); `fakepeer` zeigt die Zeile richtig, `re: …` kommt zurück | offen |
| CH04 | `Y`, dann `Esc`; `F4 → Sitzung → Nachricht schreiben` | `Esc` bricht ab, ohne dass das Pausemenü aufgeht; die Zeile öffnet sich auch aus der Karte | offen |
| CH05 | Eigenen Wegpunkt auf der Karte setzen und löschen; `F4 → Einstellungen → Gemeinsamer Wegpunkt` auf `übernehmen`, neu beitreten | `fakepeer` meldet `waypoint <- set`/`clear`; bei `übernehmen` wird sein Ziel dein Wegpunkt mit Route | offen |
| CH06 | `--scenario vitals` statt `chat`; die Anzeige oben links beobachten, sich um die eigene Achse drehen | Balken und roter Blitz passen, der Pfeil zeigt zum Mitspieler, Entfernung stimmt, nichts überdeckt die Statusanzeige | offen |
| CH07 | `fakepeer --listen --port 27330 --stand 6000 0 10 --scenario far --verbose` | Blip bleibt weit weg auf der Karte (genau einer), Anzeige zeigt `weit weg` und km | offen |
| CH08 | Sitzung verlassen; später in einer Sitzung `Einfg` | Kein Blip bleibt liegen, auch nach dem Neuladen nicht | offen |
| CH09 | **S10.4 3D-Ping per Taste `B` & `fakepeer` (`--scenario chat`):** Nach 6 s im Spiel beobachten + selbst `B` auf Straße/Gebäude drücken, dann schnell `2× B` auf denselben Punkt | `fakepeer` sendet normalen Ping, Doppel-Tipp-Gefahren-Ping (`GEFAHR`, rot pulsierend) und Entity-Ping (`NetId 77`); eigener `B`-Druck zeigt 3D-Diamant + Distanz + kurzen Ping-Ton für 6 s, `2× B` eskaliert sofort auf `GEFAHR`; nach 6 s sanftes Ausblenden | offen |
| CH10 | **S10.4 Entity-Anheftung (2 PCs):** Mit `B` ein geteiltes S3.1-Fahrzeug oder einen geteilten NPC anpingen, während es/er sich bewegt | Ping (`ZIEL`) klebt am fahrenden Auto bzw. laufenden Ped (`targetNetId`) auf beiden PCs statt an der alten Bodenkoordinate liegen zu bleiben | offen |
| CH11 | **S10.8* Bildschirmrand-Kompasspfeile (Partner & Off-Screen-Ping):** Vom Partner (bzw. von einem aktiven 3D-Ping) wegdrehen, einmal 90° links/rechts, einmal 180° nach hinten; dann F4 öffnen | Sobald Partner oder Ping das Sichtfeld verlässt, gleitet ein dezenter Rollen-/Ping-Pfeil mit Entfernungs-Pille sauber am Bildschirmrand entlang; bei geöffnetem F4-Menü blendet er weich aus; `[hud] edge_arrows=0` schaltet ihn sofort ab | belegt (14.12.) |
| CH12 | **S10.4/S10.8 Diagnose, CSV & Manifest:** `F4 → Diagnose → Karte & Chat (S10)` prüfen, `Diagnose-Bericht speichern`, `[comms] ping_sound=0` testen | `DiagComms` zeigt `Ping aus/ein`, `diag-*.txt` enthält `pingTx/Rx` und `edge=`, `netlog-*.csv` zählt `ev_comms_in,ev_comms_out` ohne Spaltenversatz, `LuzLink.luz.json` vollständig auf Deutsch | offen |

### S11.2 & S11.3 SkyCam-Filter, Whoosh-Ton & sanfte Übergänge (Port `27323`, [Konzept](praesentation.md))

[Konzept](praesentation.md) · [Engine-Befunde](research/praesentation.md). Offline-Vorschau direkt in F4 sowie
Ein-PC-Netzprüfung auf Port `27323` mit `fakepeer --listen --port 27323 --scenario circle --verbose`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| FX01 | **S11.2 Offline-Vorschau:** Im Spiel **F4 → Sitzung → SkyCam-Effekt & Ton testen (S11.2)** drücken | 3 Aufstiegs-Hops, Höhen-Schwenk und 3 Abstiegs-Hops laufen sauber durch; bei jedem Hop erscheinen ein kurzer Lichtimpuls und der ansteigende/abfallende Whoosh-Ton; kühler Höhen-Farbfilter wechselt beim Abstieg auf warmes Gold und verschwindet nach der Landung rückstandsfrei | offen |
| FX02 | **S11.2 Schalter & `FX2` PostFX-Hash:** In **F4 → Einstellungen → Anzeige** `SkyCam-Wechselfilter` und `SkyCam-3-Sprung-Whoosh-Ton` einzeln abschalten; optional `[hud] skycam_postfx_hash=0x12345678` in `LuzLink.ini` eintragen und `FX01` wiederholen | Filter und Ton lassen sich unabhängig umschalten; auch bei einem unbekannten `skycam_postfx_hash` kein Absturz und kein Hänger (`_ANIMPOSTFX_PLAY_TAG` null-sicher) | offen |
| FX03 | **S11.3 Offline-Übergangsvorschau:** **F4 → Sitzung → Sanften Übergang testen (S11.3)** dreimal nacheinander drücken | 1. Druck: smaragdgoldener Revive-Randimpuls (Sicht bleibt frei); 2. Druck: weiche dunkle Checkpoint-Blende inkl. nativem `_INITIATE_SCREEN_FADE_OUT`/`_REVOKE_SCREEN_FADE_OUT` (kehrt sicher wieder zurück); 3. Druck: kühle Trennungs-Blende | offen |
| FX04 | **S11.3 Puppen-Alpha bei Spawn, Fern-Rückkehr & Verbindungsabbruch:** `fakepeer --listen --port 27323 --scenario circle --verbose`, im Spiel beitreten (`127.0.0.1 27323`), danach `fakepeer` per `Strg+C` beenden | Beim Erscheinen blendet die Partner-Puppe über `450 ms` weich von `α=0 → 255` ein (danach `RESET_ENTITY_ALPHA`); beim Verbindungsabbruch blendet die Puppe `550 ms` sanft von `255 → 0` aus + kühle Trennungs-Blende, statt hart zu verschwinden | offen |
| FX05 | **S11.3 Revive & Checkpoint im 2-PC-Koop:** Partner wiederbeleben (`S5.8`) und Host-Checkpoint auslösen (`S8.8`) | Revive zeigt den smaragdgoldenen Erholungs-Impuls ohne Blindheit im Kampf; Checkpoint fährt sauber in die dunkle Übergangsblende und öffnet garantiert wieder | offen |
| FX06 | **Hot-Reload (`Einfg`), Diagnose & Manifest:** Mitten in einer laufenden SkyCam- oder Checkpoint-Blende `Einfg` drücken; danach `F4 → Diagnose → Präsentation & Übergänge (S11.2/S11.3)` & `Diagnose-Bericht speichern` prüfen | Nach `Einfg` bleibt weder eine Schwarzblende noch ein Farbfilter noch ein Engine-PostFX hängen; `diag-*.txt` enthält `Presentation (S11.2/S11.3)`, `LuzLink.luz.json` 100 % auf Deutsch | offen |

### S13 Discord Rich Presence, Spieleinladungen & Kaltstart-Beitritt (Port `27337`, [Konzept](discord.md))

[Konzept](discord.md). Offline-Prüfung ohne installiertes Discord: `python -I tools\test-discord.py build/s13`.
Für die Live-Prüfung im Spiel auf Port `27337` (`fakepeer --listen --port 27337 --scenario circle --verbose` oder 2 PCs mit laufendem Discord-Desktop-Client):

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| DC01 | **S13.1 Pipe-Verbindung & `0,00 ms`-Tick-Check:** Discord Desktop starten, dann GTA VI + `LuzLink.asi` laden; `F4 → Sitzung → Discord RPC` & `F4 → Diagnose → Discord RPC & Einladungen (S13)` prüfen | Zeigt `Verbunden · Bereit` (`IPC #0..9`), `Ghost::tick()` bleibt unverändert `< 1,0 ms` (`0,00 ms` Pipe-Last); Discord erst **nach** dem Spiel starten → verbindet sich nach max. `15 s` automatisch | offen |
| DC02 | **S13.2 GTA-VI-Anzeige, Charakter-Badge & `status_display_type`:** Eigenes Discord-Profil ansehen; in `F4 → Einstellungen → Discord Rich Presence (S13)` `Statuszeile in Mitgliederliste` zwischen `Spielname` / `Zustand` / `Details` wechseln und im Koop per `T` zwischen Jason & Lucia tauschen | Großes Motiv (`gtavi_coop`), Tooltip `LuzLink Koop v0.13 · Story-Modus`, kleines Charakter-Badge wechselt live zwischen **Jason Duval** (`char_jason`) und **Lucia Caminos** (`char_lucia`); Sitzungs-Timer läuft | offen |
| DC03 | **S13.3 Live-Aktivitäts-Prioritäten:** Im Spiel mit `fakepeer --listen --port 27337 --scenario wanted` (oder 2 PCs) nacheinander Freeroam, gemeinsames Auto, Polizei-Verfolgung (`★★★☆☆☆`), Ladenüberfall (`S6.1`), Mission (`S8.2`) und Niederschlag (`S5.8`) auslösen | Discord-Profil aktualisiert spätestens nach `5 s` genau die höchste Priorität (z. B. `Auf der Flucht (★★★☆☆☆)` mit `gtavi_chase`, `Raubt gemeinsam einen Laden aus` mit `gtavi_heist`, `Am Boden — wartet auf Wiederbelebung!`), Party-Größe `2 von 2`, bei `S1.7`-Pause erscheint `· Pausiert` | offen |
| DC04 | **S13.4 Grüne Discord-Spieleinladung (`+ → Zum Spielen einladen`):** Im Spiel `F4 → Sitzung → Discord-Einladung bereitstellen` klicken; in Discord in einem DM/Chat auf `+` klicken | Discord zeigt **„Zum Spielen von Grand Theft Auto VI einladen“** (`1 von 2`, privat); sobald ein Mitspieler beitritt (`2 von 2`), verschwindet `secrets.join` automatisch; bei `allow_join=0` erscheint stattdessen der neutrale Info-Button | offen |
| DC05 | **S13.4 „Beitritt anfragen“ (`Ask to Join`) im Spiel annehmen/ablehnen:** Freund klickt auf dem Host-Profil auf **„Beitritt anfragen“**; einmal in F4 auf **„Discord-Anfrage ablehnen“**, einmal auf **„Discord-Anfrage annehmen“** klicken | `luzui`-Toast meldet die Anfrage sofort; F4 → *Sitzung* zeigt oben beide Aktionen; *Ablehnen* schließt die Anfrage in Discord (`CLOSE_ACTIVITY_REQUEST`), *Annehmen* stellt dem Freund per `SEND_ACTIVITY_JOIN_INVITE` sofort den S1.10-`LZ-…`-Code zu | offen |
| DC06 | **S13.4 1-Klick-Direktbeitritt (`ACTIVITY_JOIN`):** Gast hat GTA VI bereits im Freeroam offen und klickt in Discord auf **„Beitreten“** in der Einladungskarte | Kein Copy-Paste nötig: `ACTIVITY_JOIN` validiert den `LZ-…`-Code, meldet `Discord: Verbinde automatisch mit Koop-Einladung...` und startet direkt den verschlüsselten S1.10-Beitritt samt `SkyCam`-Anflug | offen |
| DC07 | **S13.5 Kaltstart-URI (`HKCU`, ohne Admin) & `pending-discord-join.txt`:** In `F4 → Einstellungen` **„Kaltstart-URI registrieren (S13.5)“** drücken (prüfen, dass kein UAC-Prompt erscheint), GTA VI schließen, `discord-<appid>://join?secret=<LZ-...>` aufrufen und Spiel starten | `HKCU\Software\Classes\discord-<appid>` + `mods\Luz\LuzLink\discord-launch.ps1` werden angelegt; `pending-discord-join.txt` wird nach `3 s` in der Welt einmalig eingelesen, sofort gelöscht und startet den Auto-Beitritt; erneuter Klick in F4 entfernt den `HKCU`-Eintrag spurlos | offen |
| DC08 | **Hot-Reload (`Einfg`), Datenschutz & Diagnose-Snapshot:** `show_activity=0`, `show_character=0`, `show_partner=1` testen; während laufender Presence `Einfg` drücken; `F4 → Diagnose → Diagnose-Bericht speichern` prüfen | `Einfg` leert Discord-Status sofort (`SET_ACTIVITY: null`) ohne Hänger/Thread-Leak; `diag-*.txt` enthält Block `Discord RPC (S13)` ohne Klartext-`LZ-…`-Code; `LuzLink.luz.json` 100 % auf Deutsch | offen |

### S2.5, S2.8, S8.1* & S8.5* · Blick, Stimme, Host-Stand-Aktivierung & Figurenwechsel-Schutz (Ports `27324` & `27334`)

[Blick-Doku](blick.md) · [Stimme-Doku](stimme.md) · [Story-Doku](story.md) · [Engine-Befunde](research/s28s8.md).
Automatisierte Offline-Prüfung: `python -I tools\test-s28s8.py build/s28s8`, `python -I tools\test-story.py build/s28s8` und `python -I tools\test-storycoop.py build/s28s8`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| LK01 | **S2.5 Glatter Kopf & Augenkontakt (Port `27324`):** `fakepeer --listen --port 27324 --scenario circle --verbose`, im Spiel beitreten (`[ghost] look=1` Standard); langsam um die Puppe gehen und direkt vor ihrem Gesicht stehenbleiben | Kopf dreht weich ohne Zittern (`<= 160°/s`, `2,5°` Totzone); bei `< 25 m` Blicklinie rastet der direkte Augenkontakt auf deinen Kopf (`SKEL_Head`) ein; `F4 → Diagnose → Blick, Stimme & Wechsel` zählt Augenkontakt | offen |
| LK02 | **S2.5 S5.3-Ziel-Vorrang & F4-Schalter:** Mit `fakepeer --listen --port 27324 --scenario combat` Puppe zielen lassen; danach in **F4 → Einstellungen** `Blick & Kopf (S2.5)` ausschalten | Beim Zielen gibt `LookSmoother` sofort frei (`yieldedToAim`), Waffe/Kopf kämpfen nicht; beim Ausschalten räumt `TASK_CLEAR_LOOK_AT` sauber auf | offen |
| LK03 | **S2.8 Reparierte Stimme & 35-m-Filter (Port `27324`):** Im 2-PC-Koop (oder `fakepeer --listen --port 27324 --verbose` Echo-Modus) in **F4 → Sitzung → Test-Sprachzeile senden (S2.8)** drücken; einmal bei `< 10 m`, einmal bei `> 40 m` Abstand | Bei `< 10 m` spricht die Partner-Puppe hörbar (`played` steigt statt `silent`, `p+0x1C` & `p+0x45` greifen); bei `> 40 m` bleibt es stumm (`rng` steigt im Diagnose-Tab) | offen |
| ST81 | **S8.1* Host-Stand 1-Klick-Aktivierung + S1.3*-Story-Check (Port `27334`):** Im 2-PC-Koop mit unterschiedlichem Story-Stand verbinden; **F4 → Verbindung** prüfen; Host bietet Story-Kopie an, Gast nimmt an und klickt **„Host-Stand aktivieren (mit Backup, S8.1)“**; anschließend **Backup wiederherstellen** | `F4 → Verbindung` zeigt *Story-Fortschritt* als Abweichung; vor dem Entpacken wird `before-luzlink-coop-activate` gesichert, `staged-host-story\<SARCxxxx>\` + `coop-active-save.ini` angelegt; Wiederherstellen/Trennen stellt Originalstand sauber her | offen |
| ST85 | **S8.5* Zweistufiger Figurenwechsel-Schutz (Port `27334`):** Im Freeroam-Koop (`[story] wheel=1`, `switch_mode=block`) Charakterrad per Tastatur (`Alt`) und Gamepad (`D-Pad Unten`) versuchen; danach `switch_mode` auf `restore` und `swap` wechseln; in einer aktiven Mission einen Story-Wechsel beobachten | Im Freeroam blockiert das Rad zuverlässig; ein ausgelöster Solo-Wechsel wird per `STOP_PLAYER_SWITCH` sauber abgebrochen; während einer aktiven Story-Mission bleibt ein erzwungener Story-Wechsel unangetastet (`Ev::Cutscene 0x85`) | offen |

### S12.4*, S12.6*, S12.8 & S12.9 · Begleiter-`fakepeer`, Desync-Selbstheilung & Verteilung (Port `27315`)

[Begleiter-Doku](begleiter.md) · [Resync-Doku](resync.md) · [Verteilung & Rauchtest](verteilung.md).
Automatisierte Prüfungen: `python -I tools\test-companion.py build/s124`, `python -I tools\test-resync.py build/s124`, `powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build\s124`.

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| CP01 | **S12.4* Begleiter im Nahbereich (`< 20 m`):** `fakepeer --listen --port 27315 --verbose` (ohne `--scenario`), im Spiel beitreten; 10 m um den Bot laufen und springen | Bot bleibt entspannt stehen (`Move::Still`), dreht Kopf/Blick über S2.5 natürlich zu dir und spiegelt **keine** Sprünge oder Schritte | offen |
| CP02 | **S12.4* Brotkrumen-Nachlauf (`>= 20 m`):** Um eine Hausecke oder Treppe > 25 m weglaufen, dann stehenbleiben | Bot läuft erst ab `20 m` los (`Run`/`Sprint`), folgt deinen echten Boden-Brotkrumen um die Ecke, bremst ab `6 m` auf `Walk` ab und stoppt ruhig bei `~3,2 m` | offen |
| CP03 | **S12.4* Echtes S4.2-Beifahrer-Mitfahren:** In ein beliebiges Auto steigen, kurz warten (< 3 m/s), losfahren, später anhalten und aussteigen | Bot läuft ans Auto, schickt `SeatClaim`, öffnet nach `SeatGrant` die Beifahrertür und fährt mit (**kein** zweites Geister-Spiegelauto!); steigt `~0,6 s` nach dir sauber wieder aus | offen |
| CP04 | **S12.4* S5.8 Auto-Revive & `--scenario echo`:** Im Koop niedergeschlagen werden (`S5.8`); danach Gegenprobe mit `fakepeer --listen --port 27315 --scenario echo` | Begleiter läuft zum Niedergeschlagenen und belebt in `2 s` wieder; `--scenario echo` stellt den klassischen 4-m-Spiegelmodus weiterhin exakt bereit | offen |
| RS01 | **S12.6* Automatische Desync-Selbstheilung:** `fakepeer --listen --port 27315 --scenario desync --desync weather`, 12 s warten und `F4 → Diagnose` beobachten | Nach `2× 5-s-DESYNC` sendet LuzLink automatisch `Ev::Resync (26)`, meldet Abgleich im Feed und zählt in `F4 → Diagnose → Welt neu abgleichen` hoch — ohne Trennung/Teleport | belegt (14.12.) |
| RS02 | **S12.6* Manueller Abgleich & CSV:** In `F4 → Diagnose → Werkzeuge` **„Welt neu abgleichen (S12.6)“** drücken und `diag-*.txt` speichern | `diag-*.txt` enthält Block `Resync (S12.6)` und CSV führt `ev_resync_in,ev_resync_out` | belegt (14.12.) |
| IN01 | **S12.9 Kontrollierter Installer (`OV-04`):** Bei geschlossenem GTA VI `powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build` ausführen | Alle 4 Gate-Schritte grün (`coretest`, `audit-natives --strict-abi`, 30-s-Begleiter-Smoke, `0` FAULTs), `LuzLink.asi`, Manifest & `LuzHook.dll` mit SHA-256 installiert + Backup angelegt | belegt (14.12.) |
| IN02 | **S12.8 1-Klick-Mitspieler-ZIP:** `dist\LuzLink-v0.19.1-win64.zip` auf Zweit-PC (oder Testordner) entpacken, `Install-LuzLink.cmd` → `Update-LuzLink.cmd` → `Uninstall-LuzLink.cmd` testen | VODKA automatisch gefunden, Backup `mods\_before-luzhook-*` angelegt, Windows-Defender-Firewall-Regel `LuzLink Co-op UDP (27314-27340)` für `Private,Public` eingetragen, Update bewahrt `LuzLink.ini` | belegt (14.12.) |

### Live-Fix-Prüfungen (`OV-24`, `OV-25`, `OV-26` & `OV-27` — Pflicht vor Phase-A-Abnahme)

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| **FIX24** | Mit autonomem `fakepeer` (`27315`) 5× nacheinander in verschiedene Autos (u. a. niedrigen Sportwagen wie Corvette C8) ein- und wieder aussteigen (`OV-24` + `OV-29`) | Puppe läuft zur Beifahrertür (`<= 3,6 m` / `<= 2,1 m`), steigt zügig ein, bleibt **nie kollisionslos draußen auf dem Einstiegspunkt stehen** während HUD „im Auto“ meldet; bei Abfahrt greift verifizierter Seat-Warp inkl. freiem Beifahrersitz-Fallback | in `0.19.2` nachgehärtet (`OV-29`), Live-Test offen |
| **FIX28** | Mit `fakepeer` (`27320`) bei 1+ Fahndungssternen im gemeinsamen Auto `> 200 m` fahren / flüchten (`OV-28`) | Kein 3,1-s-Ping-Pong aus *„Gemeinsame Fahndung: 1 Stern“* / *„Getrennte Flucht“*, korrekter Singular „1 Stern“ | in `0.19.2` behoben (`OV-28`), Live-Test offen |
| **FIX25** | Verbunden mit `fakepeer` auf `10 m`, `80 m`, `200 m` und `> 350 m` Abstand prüfen: Minimap + Pause-Weltkarte (`OV-25`) | Blip ist auf **Minimap und Weltkarte** dauerhaft sichtbar und bewegt sich mit dem Partner (kein stiller Fehlschlag mehr durch `kPartnerStyle = 1u` / fehlgeschlagenen Style-Lookup); verschwindet spurlos nach `Verlassen` & `Einfg` | gebaut (`build/fix_live`), Live-Test offen |
| **FIX26** | **Nach 1× Spielneustart & `install.ps1` (`mods\LuzHook.dll` `2.195.968` B!):** Verbunden im belebten Stadtverkehr (F4 → Diagnose → `Geteilte Welt 28/30 akt · Verkehr 24/24`) 2 Minuten fahren und `LuzHook.log` prüfen (`OV-26`) | `Leistung (Frame)` im F4-Diagnose-Tab sinkt von `8,55–19 ms` auf **`< 1,0 ms` Ø (`max < 2,5 ms`)**, keine `PROF slow tick`-Meldungen in `LuzHook.log` (kein `VirtualQuery` mehr in `LuzHook.dll`, gestückelte Ambient-Abtastung) | gebaut (`LuzHook.dll` + `fix_live`), Neustart & Live-Test offen |
| **FIX27** | **Mit frischem `fakepeer.exe` (`build/fix_live`, `27315`):** In den Niederschlag gehen (F6 / Schaden bis LP ≤ 30) und `fakepeer` wiederbeleben lassen; danach Gegenprobe mit abbrechendem 2.-PC-Revive (`OV-27`) | `WIRD VOM MITSPIELER WIEDERBELEBT...` schließt sauber nach `2,0 s` mit **Aufstehen + 50 % LP + Kontrolle zurück** (`ReviveComplete` eigene `seq`!); bricht/hängt ein Retter > `reviveHoldMs + 4 s`, fällt Opfer aus `BeingRevived` automatisch frei | gebaut (`build/fix_live`), Neustart & Live-Test offen |

### S14 Native Ziel-Fokus-Interaktionen im `LT`-Menü (Port `27338`, [Konzept](interaktionen.md))

[Konzept](interaktionen.md) · [Engine-Befunde](research/interaktionen.md). Offline-Prüfung: `python -I tools\test-interaction.py build/s14`.
Für Live-Tests mit `fakepeer --listen --port 27338 --scenario interaction --verbose` (bzw. 2 PCs):

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| **IN14-01** | **Strenger `RMB`/`LT`-Fokus & `TALK`/`TAUNT`-Unterdrückung (`< 3,5 m`):** Neben `fakepeer` stehen, einmal **ohne** und einmal **mit** aktivem Anvisieren (`RMB` / `LT` halten); vorher `[interaction] style=auto` prüfen | Ohne Anvisieren erscheint **kein** ungefragtes Eck-Menü; beim Anvisieren verschwinden Vanilla `TALK`/`TAUNT` (`CInteractionManager` + `INPUT_INTERACT_LOCKON*`), Luz-HUD-Menü (**Charakter tauschen**, **Grüßen/Spruch**, **500 $ geben**, **Weitere**) sitzt bündig über `JASON (LT)` / `LUCIA (LT)`, und **Null-Lag-Kopfschild** (`grcViewport`) klebt auch bei schnellem Kameraschwenk direkt über dem Partner | gebaut (`build/s14_hud` + `mods\`), Live-Test offen |
| **IN14-02** | **Charakter tauschen & Grüßen per Fokus-Menü:** Bei Fokus `T`/`Y` halten, dann nach Seite 1 `Q`/`A` (Grüßen/Spruch) und `G`/`X` (`500 $` geben) auslösen | Runder Haltebalken füllt sich sauber in `0,7 s` und startet `Ev::Role`; Gruß triggert `Ev::Interaction::Greet` + Partner-Geste/Stimme (`S2.4`/`S2.8`), Überweisung schickt `$500` über `S7.1` ohne Versehensschlag/-schuss | offen |
| **IN14-03** | **Seite 2, Abbruch & Partner am Boden (`S5.8`):** `Tab`/`RB` drücken → *Medkit geben* / *Einladen* ansehen; danach während eines begonnenen Haltevorgangs schnell weglaufen (`> 4 m`) oder `F4`/Pause öffnen; anschließend Partner im `Downed`-Zustand (`< 3 m`) ansteuern | Halten bricht sofort sauber ab; bei `Downed` rückt **Wiederbeleben (`E`/`X` halten `2,0 s`)** automatisch an Stelle 1 im Eck-Menü | offen |
| **IN14-04** | **1-Zeilen-Auto-Pille & Begleiter-Kommando (`S4.3` / `S12.4*`):** Zu zweit ins selbe Auto einsteigen → **Fahrersitz tauschen** direkt über die kompakte 1-Zeilen-Pille auslösen; außerdem im Companion-Betrieb **„Hier warten / Mir folgen“** umschalten | Im gemeinsamen Fahrzeug erscheint die schlanke einzeilige Pille (`[T] Fahrersitz (halten) · [G] Türen · [Q] Ping`); Fahrersitzwechsel & Companion-Befehl greifen ohne `F4`-Umweg | gebaut (`build/s14_hud` + `mods\`), Live-Test offen |
| **IN14-05** | **Tastatur ↔ Controller-Umschaltung:** Erst Maus/Tastatur bewegen, dann Gamepad (`LT`/`A`/`X`/`Y`) nutzen | Glyphen wechseln live zwischen `(T)(E)(G)(Q)` und `(Y)(X)(A)(RB)`, verbrauchte Tasten werden exakt für 1 Tick sauber abgefangen | offen |
| **IN14-06** | **`Einfg`-Hot-Reload, Diagnose & `i18n.de`:** Mitten im aktiven `LT`-Fokus `Einfg` drücken; anschließend `F4 → Diagnose` & `Diagnose-Bericht speichern` prüfen | Alle registrierten `_UI_PROMPT_*`-Handles werden rückstandsfrei gelöscht (`0` verwaiste Prompts/Crashes), `netlog-*.csv` zählt `ev_int_in,ev_int_out`, `diag-*.txt` listet `Interaction (S14)`, `LuzLink.luz.json` 100 % auf Deutsch | offen |

### S16 Karten-UI, Unabhängige Wegpunkte & Interaktiver Partner-Dot (Port `27339`, [Konzept](karte-ui.md))

[Konzept](karte-ui.md) · [Engine-Befunde](research/karte-ui.md). Offline-Prüfung: `python -I tools\test-mapui.py build/s16`.
Für Live-Tests mit `fakepeer --listen --port 27339 --scenario mapui --verbose` (bzw. 2 PCs):

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| **UI16-01** | **Unabhängige Dual-Wegpunkte (`S16.1`):** Eigenen Wegpunkt A setzen; danach setzt `fakepeer`/Mitspieler Ziel B; anschließend eigenen Wegpunkt löschen und neu setzen | Beide Wegpunkte (**deiner** mit GPS-Route, **Partner-Ziel** klar unterscheidbar als eigener Blip in Partnerfarbe) sind **gleichzeitig** auf Weltkarte & Minimap sichtbar; Löschen/Setzen auf einer Seite überschreibt nie das Ziel der anderen | gebaut (`build/s16` + `Release`), Live-Test offen |
| **UI16-02** | **Verlustfreie Beifahrer-Minimap-Übernahme (`S16.2`):** Eigenen Wegpunkt A setzen → beim Partner als Beifahrer einsteigen, während er Ziel B aktiv hat → 200 m mitfahren → aussteigen | Minimap zeigt sofort die **GPS-Route zum Fahrer-Ziel B** samt dezenter **`luzui` Beifahrer-Navi-Pille** (*„Route von … · Dein Ziel pausiert“*); **0 Echo** zurück an Fahrer; beim Aussteigen kehrt **dein ursprüngliches Ziel A** automatisch auf der Minimap zurück | gebaut (`build/s16` + `Release`), Live-Test offen |
| **UI16-03** | **Manueller Beifahrer-Vorrang (`S16.2`):** Während du beim Fahrer mit Ziel B mitfährst, auf GTA-Karte bewusst eigenen neuen Wegpunkt C setzen | Dein manuell gesetztes Ziel C bleibt während der restlichen Fahrt aktiv und wird vom Fahrer-Ziel B nicht wieder überschrieben | gebaut (`build/s16` + `Release`), Live-Test offen |
| **UI16-04** | **Pause-Map-HUD-Schutz (`S16.4` + `F15`):** Im laufenden Spiel mit aktivem Partner-HUD, Namensschild & Chat `Esc → Karte` öffnen und wieder schließen | Sobald die native GTA-VI-Pause-Karte offen ist (`g_pauseMap + 0x490`), blenden Partner-Box oben links, Namensschilder, Randpfeile & geschlossener Chat sauber aus; nach dem Schließen sind alle sofort wieder da | gebaut (`build/s16` + `Release`), Live-Test offen |
| **UI16-05** | **Klickbarer Partner-Dot & Live-Verfolgung (`S16.3`):** Auf geöffneter GTA-Pause-Karte Maus/Fadenkreuz auf den **Partner-Dot** bewegen (`+0x4BC` / `+0x430`) → **1× Linksklick (`A`)** → Karte schließen; Partner bewegt sich > 40 m weiter; danach auf `< 30 m` an Partner herankommen | Beim Hovern erscheint sofort die **`luzui` Infokarte** (Name, Figur, Status, Entfernung, *„Klick: Wegpunkt auf Partner (folgt live)“*); 1× Klick setzt sofort Wegpunkt (kein Popup, kein versehentlicher Zweitpunkt); Wegpunkt zieht live nach (`>= 1 s` / `>= 15 m`) und beendet sich sauber bei `< 35 m` Ankunft | gebaut (`build/s16` + `Release`), Live-Test offen |
| **UI16-06** | **Klick auf Partner-Wegpunkt-Dot (`S16.3`):** Auf geöffneter GTA-Pause-Karte über **Partner-Wegpunkt-Dot** hovern → **1× Linksklick (`A`)** | Hover-Info zeigt *„Ziel von … · Entfernung“*; 1× Klick übernimmt sofort das Ziel des Partners als eigenen Wegpunkt (und stoppt ggf. aktive Partner-Verfolgung) | gebaut (`build/s16` + `Release`), Live-Test offen |
| **UI16-07** | **Build-/SEH-Fallback, `Einfg`-Reload, Diagnose & `i18n.de` (`S16.5`):** In `LuzLink.ini` `pause_map_re=0` testen (F4-Schnellknöpfe), danach `Einfg`, CSV & `diag-*.txt` prüfen | Null Abstürze auch ohne Pause-Map-RE (F4-Aktionen greifen nahtlos), `Einfg` räumt alle Zusatz-Blips sauber ab, `netlog-*.csv` zählt `ev_mapui_in,ev_mapui_out`, `diag-*.txt` enthält `MapUi (S16)`, `LuzLink.luz.json` 100 % `i18n.de` | gebaut (`build/s16` + `Release`), Live-Test offen |

### S15 Handy-, `BuckMe`- & Cross-Save-Handelsbrücke (Port `27340`, [Konzept](handy-bruecke.md))

[Konzept](handy-bruecke.md) · [Engine-Befunde](research/handy.md) · [YSC-Native-Katalog](research/ysc-natives-1.0.2.1.md).
Automatisierte 2-Prozess-Prüfung: `python -I tools\test-phonetrade.py build` (**Clean LAN + 30 % Loss / 30 ms Lag: ALL PASSED**).
Live-Prüfung im Spiel auf Port `27340` mit `fakepeer --listen --port 27340 --scenario phonetrade --verbose` (bzw. 2 PCs unter **`LuzLink 0.17.0`** inkl. aktualisierter `LuzHook.dll` `2.203.136` B):

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| **PT15-01** | **In-Phone-Kacheln & `BuckMe`-Schnellbanner (`S15.2`):** GTA VI starten, Smartphone hochnehmen → Homescreen prüfen → `BuckMe` (`UiPaymentApp`) öffnen → `L` bzw. Klick auf Kachel/Banner (und `M` für `LuzMenu`) | Homescreen zeigt die 2 Kacheln **LuzLink** (mit rotem Benachrichtigungs-Badge bei neuen Angeboten) & **LuzMenu**; im nativen `BuckMe` erscheint das violette **BuckMe Koop-Überweisung**-Banner (`g_uiBindingRoots` `0x5AF9E133` / `0xAFA5C049`); `L` öffnet die 3-Tab-`luzui`-Smartphone-App direkt im Display, `M` öffnet `LuzMenu` (`F2`) | gebaut (`build/s15`), Live-Test offen |
| **PT15-02** | **Kartenweite `BuckMe`-Überweisung & `$0`-Konto-Fallback (`S15.3`):** Über Tab 0 (*BuckMe*) `$2.500` an Partner (`fakepeer` / 2. PC, auch > 500 m entfernt) senden; Gegenprobe mit frischem `$0`-Spielstand beim Empfänger (`zero_bank_pocket_fallback=1`) | Sender-`bank_checking` (`0x33D93B8C`) sinkt exakt um `$2.500`, Empfänger-`bank_checking` steigt exakt um `$2.500` (sofortige Gutschrift + Toast); fehlt `bank_checking` beim `$0`-Empfänger, landet der Betrag automatisch mit Hinweis im Bargeld (`pocket` `0x7B78A969`) — `0 $` Verlust | gebaut (`build/s15`), Live-Test offen |
| **PT15-03** | **Bargeld-Übergabe & Waffen-/Aufsatz-/Munitionstransfer (`S15.4`):** `< 6 m` neben Partner stehen (oder im selben Auto) → Tab 0 *Bargeld* `$500` senden; danach Tab 1 *Waffen* eine Waffe inkl. Aufsätzen & Munition anbieten → Empfänger drückt **Annehmen** (`Enter` / `A`) | Außerhalb von `6 m` blockiert die Distanzregel (`Zu weit`, bei `max_handover_dist_m=0` überall erlaubt); Waffe verschwindet beim Sender per `_REMOVE_WEAPON_FROM_PED_BY_GUID` und erscheint beim Empfänger inkl. Aufsätzen (`_ADD_WEAPON_OBJECT_COMPONENTS`) + Clip-/Reserve-Munition (`0` Native-Faults, `0` Dupe) | gebaut (`build/s15`), Live-Test offen |
| **PT15-04** | **Ablehnung, Timeout (`45 s`), Disconnect & Crash-Recovery (`S15.1`):** Zweite Waffe anbieten und beim Empfänger **Ablehnen** (`Entf` / `X`) bzw. während offenem Escrow `fakepeer` trennen / Spiel neu laden (`phonetrade_ledger.bin`) | Sender erhält Waffe/Munition/Geld atomar zurück (`Sender + Empfänger == konstant`); offene Einträge in `mods\Luz\LuzLink\phonetrade_ledger.bin` werden beim nächsten Start über CRC32-Recovery automatisch rückgebucht | gebaut (`build/s15`), Live-Test offen |
| **PT15-05** | **Tab 2 *Partner & Menüs* + Eingabesperre (`S15.6`):** Bei geöffneter Handy-App Pfeiltasten, `Q`/`E`, `W`/`A`/`S`/`D`, Maus & Gamepad drücken; in Tab 2 *LuzLink Vollmenü (F4)* und *LuzMenu (F2)* starten | Spielfigur läuft, schießt und schlägt nicht während die Handy-App offen ist (`blockGameInput`); `Esc`/`B` schließt die App sauber; Wechsel zu `F4` und `LuzMenu` funktioniert nahtlos bei `< 1,0 ms` Ø Tick-Zeit | gebaut (`build/s15`), Live-Test offen |
| **PT15-06** | **Hot-Reload (`Einfg`), Diagnose, CSV & `i18n.de` (`S15.6`):** Bei offener Smartphone-App `Einfg` drücken; danach `F4 → Diagnose → Handy-Handel & BuckMe (S15)`, `diag-*.txt` und `netlog-*.csv` prüfen | Nach `Einfg` kein klebendes Input-Lock und kein verwaistes Overlay; `diag-*.txt` enthält `PhoneTrade (S15)`, `netlog-*.csv` zählt `ev_phonetrade_in,ev_phonetrade_out` ohne Spaltenversatz, `LuzLink.luz.json` 100 % auf Deutsch (`436/436`) | gebaut (`build/s15`), Live-Test offen |

### Vorab-Checkliste beim ersten Verbinden (`Preflight`, Port `27320`)

| # | Was tun | Worauf achten | Stand |
|---|---|---|---|
| **PF01** | **Speicher-Hinweis, Switch-Status & Experimentelles Unlock (`Preflight`):** Nach Neustart erstmals in F4 auf *Hosten* / *Beitreten* drücken (einmal im Prolog vor Switch-Freischaltung & einmal danach); Schnellspeichern / Backup + optionales 2-stufiges Unlock testen | Checkliste zeigt beim ersten Verbinden pro Sitzung Speicher-Warnung, Backup-Datum & live `_IS_OTHER_PROTAGONIST_AVAILABLE`-Status; Schnellspeichern speichert im Freeroam (bzw. meldet Sperre in Mission); `Einfg` stellt optionales RAM-Flag sauber zurück | gebaut (`Release`), Live-Test offen |

## 2. Der Weg bis zum fertigen Koop

**Der große Plan steht in [masterplan.md](masterplan.md)** (ergänzt durch [richtlinien.md](richtlinien.md) und [öffentlicher Prüfstand](release-checks.md)): zwölf Säulen und fünf Ausbaustufen. Der Code steht am Übergang von **Stufe 1** zu **Stufe 2 („Jeder kann alles, die Welt ist eine“)** — S3.1 (`0.13.0`) und S2.6 sind bereits fertig gebaut. Die Tabelle unten ist der ursprüngliche Kurz-Fahrplan.

| Phase | Was gebaut wird | Was du testest | Fertig, wenn |
|---|---|---|---|
| **M1** Geist *(jetzt)* | Puppe aus deiner eigenen Bewegung | Abschnitt 1 | Jason folgt glaubwürdig, zu Fuß und im Auto |
| **M2** Netz | Verbindung zwischen zwei PCs (UDP, einer hostet), Handshake (gleicher Build, gleiche Versionen), die echte Bewegung des anderen statt deiner eigenen | N01–N05 (unten) | ihr seht euch, über LAN und über Tailscale |
| **M3** Freeroam zu zweit | Beifahrer, Blips auf der Karte, Namensschild, Zeit und Wetter vom Host, „zum anderen teleportieren“, Chat | F01–F06 | 30 Minuten zusammen ohne Absturz |
| **M4** Kampf | Waffen, Zielen, Treffer, Tod und Wiederbeleben, gemeinsame Fahndung | K01–K05 | eine Schießerei zu zweit fühlt sich fair an |
| **M5** Story zu zweit | Rollen (Host = Story-Figur, Gast = die andere), Spielstand des Hosts für den Gast, Missions-Figuren beim Gast, Figurenwechsel | S01–S08 | eine Mission zu zweit durchgespielt |

### Offene Forschung

| Frage | Stand |
|---|---|
| **Geparkten Jason sichtbar machen** (Story hat ihn woanders) | **Gelöst über eine eigene Figur (T32, 0.1.12).** Offen nur noch, ob die Story ihn sich holen lässt (für M5 interessant): Ob Jason in der Welt ist, entscheidet die **Story** über das PERSCHAR-System, nicht ein Flag am Ped. Das Spiel selbst holt ihn mit Tagesplan 0 + Force-Spawn (T26); nach dem Laden klappt das auch bei uns (T27), aber hält die Story ihn fern (nach „verpasst“), kommt wieder nur eine Hülle (T28). LuzLink kann es versuchen (`wake=1` unter `[ghost]`, aus als Standard). Neu (2026-12-12): Alle öffentlichen Native-Listen sind in LuzHook übernommen, 125 PERSCHAR-Befehle statt 17, darunter Platzieren an Koordinaten und Spawn-Erlaubnis (T30). Daneben: eine **eigene** sichtbare Jason-Figur statt der des Spiels: herausfinden, warum ein gespawnter Lead unsichtbar ist (vermutlich fehlt das Outfit, `VI_REQUEST_PED_OUTFIT_ASYNC`). Für M2 nötig, für M1 nicht |

### Was wir dafür brauchen

| Was | Ab | Stand |
|---|---|---|
| Ein Spielstand zum Verlieren | jetzt | hast du |
| **Eine zweite Person** mit eigenem PC, eigener Kopie und **VODKA mit demselben Build** (1.0.2.1) | M2 | offen: wer, wann? |
| Eine Verbindung zwischen euch: **Tailscale** (einfach, kostenlos, keine Portfreigabe) oder Portfreigabe für einen UDP-Port beim Host | M2 | offen: Tailscale auf beiden PCs installieren |
| Verschlüsselter, zuverlässiger UDP-Kanal (ohne Fremdbibliothek, Windows CNG) | M2 | **erledigt** (Protokoll 5, [kanal.md](kanal.md)) |
| Bei dir zuerst: **zwei Spiele auf einem PC** oder zweiter PC im LAN, um M2 ohne Mitspieler zu prüfen | M2 | prüfen wir mit N01 |

### M2: Netz (wenn M1 fertig ist)

| # | Was tun | Wofür |
|---|---|---|
| N01 | LuzLink im Loopback-Modus (sendet an sich selbst über echtes UDP statt über die simulierte Leitung) | Der Netzweg ohne zweiten PC |
| N02 | Zwei PCs im selben LAN: einer hostet, der andere tritt bei | Verbindung, Handshake, ihr seht euch |
| N03 | Dasselbe über Tailscale | Über das Internet |
| N04 | Einer verlässt das Spiel, kommt wieder | Wiederverbinden, Puppe verschwindet und kommt zurück |
| N05 | Einer öffnet das Pausemenü (T06: seine Welt steht) | Was der andere sieht; wie LuzLink das zeigt |

### M3–M5: kommt später dazu

Hier stehen nur die Fragen, damit nichts vergessen wird. Die genauen Schritte kommen, wenn die Phase dran ist.

- **F01–F06 (M3):** Beifahrer im Auto des anderen · Blip des anderen auf der Karte · Zeit und Wetter folgen dem
  Host · Teleport zum anderen · Chat (braucht Texteingabe in LuzHook, H5) · 30 Minuten Dauerlauf.
- **K01–K05 (M4):** Waffe des anderen sichtbar · Zielen und Schießen sichtbar · Treffer zählen beim Opfer · Tod und
  Wiederbeleben · Fahndung gemeinsam.
- **S01 (M5):** `SET_PLAYER_MODEL` auf die andere Hauptfigur (die Gast-Seite: der Gast spielt Jason, wenn der Host
  Lucia ist). Was wird aus der zweiten Hauptfigur des Gasts? (research/duo.md, Frage 4)
- **S02:** Speichert das Spiel eine geänderte Figur mit? (Frage 6; nur mit Sicherung)
- **S03:** Figurenwechsel der Story mit Geist an: was passiert mit Puppe und Rollen? (Frage 5)
- **S04:** Eine Mission starten mit Geist an: stört die Übernahme von Jason die Missionsskripte?
- **S05:** Den Spielstand des Hosts beim Gast laden (Kopie, eigener vorher gesichert)
- **S06:** Missions-Figuren und -Fahrzeuge des Hosts beim Gast zeigen
- **S07:** Autosave während des Koop sperren (H10)
- **S08:** Eine ganze Mission zu zweit

---

## 3. Erledigt

| # | Was | Ergebnis |
|---|---|---|
| T01 | `GET_ENTITY_MODEL me` als Lucia und als Jason | **Lucia = `0x6B13B6B43F959856`** (lead A), **Jason = `0xFBF1DAE41545B75D`** (lead B) |
| T02 | `VI_GET_SECONDARY_PLAYER_PED`, Modell und Position | Gibt es immer, gleicher Handle. Nicht in der Welt: geparkt bei (4000, 4000, 2500); sonst an seiner echten Stelle |
| T03, T03b | Jason 10 m wegsetzen, 10 s warten | Er lässt sich setzen, **kommt aber zurückgelaufen** (Begleiter-Verhalten) |
| T03c | `trace TASK_*` während er zurückläuft | Kein Skript ruft ein TASK_-Native: Das Folgen ist Engine-Verhalten. Der Geist überstimmt es jeden Frame (reicht) |
| T04 | Sitz als Fahrer und Beifahrer | Fahrer `-1`, Beifahrer `0` |
| T05 | `GET_ENTITY_HEADING me` | **Radiant** (3,03 und 1,41). LuzLink, Konsolen-`spawn` und LuzMenu-Kompass umgestellt |
| T06, T06b | Alt-Tab, Pausemenü, `GET_GAME_TIMER` | **Alt-Tab pausiert nicht**; **im Pausemenü steht das Spiel** |
| T07 | F9 mit gespawntem Jason (0.1.1) | Nur das Namensschild, **kein Körper** (fehlendes Outfit). Seit 0.1.2 ist die Puppe der Jason des Spiels |
| T07b | F9 als Lucia mit Jason in der Welt (0.1.2) | **Der echte Jason folgt sichtbar.** Nach F9 aus wurde er zum Startpunkt zurückgesetzt; seit 0.1.3 bleibt er stehen (T17 prüft das) |
| T08, T08b | P1 teleport | Konstant ~1 m daneben; mit dem echten Jason **fliegt er hinterher** ohne Laufanimation. P1 nur zum Messen |
| T09, T09b | P2 velocity: gehen, rennen, sprinten | **Er läuft und rennt mit den normalen Animationen.** Ruckeln und kleine Sprünge beim Wechsel Gehen/Rennen, Rutschen nach dem Umfallen: in 0.1.3 angegangen (T15, T16) |
| T10 | Fahren (0.1.2) | Geist-Auto mit Jason am Steuer folgt, **schwebt aber ~0,9 m** über dem Boden (height +0,91). In 0.1.3 behoben, T10c prüft das |
| T14 | Namensschild über der Puppe | Steht an der richtigen Stelle |
| T15 | Gehen/Rennen mit 0.1.3 | **Bewegung „echt relativ clean“**, läuft und rennt; manchmal leichtes Rutschen (weiter in T15b) |
| T16 | Umfallen (0.1.4) | Er geht **kurz in eine komische Pose**; manchmal teleportiert er sich noch. In 0.1.5 angegangen (T16b, T21) |
| T17 | F9 aus (0.1.3) | **Er bleibt genau, wo er ist** |
| T22, T10e | Laufen und Fahren mit 0.1.10 | **„Nahezu perfekt.“** Beim Laufen dreht er sich noch manchmal; das Auto rutscht seitlich weg, um nicht in dich zu fahren. In 0.1.11 angegangen (T22b, T10f) |
| T61 | Beitrittsflug zum Fake-Host 6 km weg (0.5.0) | **Bestanden**: sah echt gut aus, stand danach neben ihm. Gewünscht: der orange Rausch-Filter des Figurenwechsels dazu (T62) |
| T60 | Als Gast beim Fake-Host (0.4.1) | **Direkt Tag**, viel anders, Jason da. Nach Leave bleibt die Zeit (gewollt: jede Uhr läuft weiter) |
| T50d | Ziel-Versuch (0.3.3) | Zielt nicht. Log: der Task zielt nur unterwegs (1 m Weg → zielt nach 1,5 s, endet bei Ankunft). **Zielen zurückgestellt** ("scheiß drauf erstmal, schießen geht"), Funde in `docs/research/combat.md` |
| T50c | Log aller Ziel-Abfragen (0.3.2) | Dein Zielen kommt durchgehend an (IS_AIM_CAM_ACTIVE und _IS_PED_AIMING halten, IS_PLAYER_FREE_AIMING flackert), Zielrichtung passt. Die Puppe: `_SET_PED_FORCE_AIM` → _IS_PED_AIMING 0. Dazu: der Geh-Task wurde in 0.3.1/0.3.2 auch beim Zielen alle 0,4 s neu gesetzt. Die GTA-V-Zielbefehle (TASK_AIM_GUN_AT_COORD, TASK_SHOOT_AT_COORD, …) gibt es in VI nicht mehr |
| T50b | Zielen mit Zielhaltung erzwingen (0.3.1) | **Zielt nicht**, läuft beim Bewegen weiter. Im Log fehlt die Prüfzeile nach 1 s: Das Zielen kam bei der Puppe nie 1 s am Stück an |
| T50 | Waffen (0.3.0) | **Hält seine Waffe und schießt mit**, zielt aber nicht mit (der Ziel-Task griff nicht). Log: Waffe 0x9FCAD864 gegeben und gehalten, Schüsse über `SHOOT_SINGLE_BULLET_BETWEEN_COORDS` |
| T43, T44 | Co-op-Fenster (0.2.1): Host, Fake-Mitspieler auf 27316, fahren, Leave | **Alles klappt:** Jason da und läuft, Fahren gut, Leave super |
| T41 | F4 nach dem Neuladen | **„port 27315 is taken (10048)“**: Das Neuladen ließ den Socket offen. 0.2.1 schließt Sockets beim Entladen und nimmt sonst den nächsten freien Port; dazu das Co-op-Fenster |
| T40 | Co-op mit `fakepeer echo` über echtes UDP (0.2.0) | **Jason ist da und läuft rum.** Taste danach auf **F4** gelegt (F8 gehört World Smith) |
| T22b, T10f, T23 | 0.1.14 | Dreht sich sehr selten (egal, später echte Daten), **bremst sauber**, Kollisionen noch nicht ganz richtig, **springt und klettert** |
| T36b | Fahren mit dem eigenen Jason (0.1.14) | **„Klappt super.“** Das Wackeln kam vom Gehbefehl (fuhr mit) und/oder der Restdrehung |
| T24 | Aussteigen | **Steigt sauber aus** (T33, mit dem eigenen Jason) |
| T35, T36 | Eigener Jason mit 0.1.13 | **Er läuft jetzt.** Das Auto wackelt weiter. In 0.1.14 angegangen (T36b) |
| T33 | F9 mit geparktem Jason (0.1.12: eigener Jason) | Er **spawnt sichtbar**, steigt sauber aus, verschwindet bei F9 aus. Aber zu Fuß **steht er nur und springt ~20 m hinterher**; im Auto fährt er relativ gut, **wackelt aber stark**. Ursache zu Fuß: kein eigener Bewegungsauftrag (der Jason des Spiels hat den des Begleiters) |
| T34 | Per Schnittstelle: `TASK_GO_TO_COORD_ANY_MEANS` am gespawnten Jason aus T32 | **Er läuft los** (5,6 bis 8,2 m/s, auf einem Weg). Ohne Auftrag nur Stehen. 0.1.13 nutzt das |
| T32 | Eigener Jason per `spawn ped`, sichtbar geschaltet (visible, Alpha 255) | **Jason mit Kleidung, vollständig.** Ein gespawnter Lead war nur versteckt (visible aus, Alpha 0), nicht ohne Outfit: Das war T07s „nur das Namensschild“. LuzLink 0.1.12 nimmt ihn, wenn der Jason des Spiels geparkt ist. Das löst den geparkten Fall und macht M2 möglich |
| T31 | Nach Neustart: Ausräumen + Position neben dich + synchron spawnen (ein Frame); dann Tagesplan 0 + Ausräumen + Spawnen | **Beides nur Hülle.** Die Position springt auf den Plan-Ort zurück, Tagesplan war schon 0. Die Story hält ihn fern; kein PERSCHAR-Befehl überstimmt das bisher. Weiter mit einer eigenen Figur (T32) |
| T30 | Per Schnittstelle nach dem Neustart (19:32–19:37): Jason geparkt (Hülle), sein PERSCHAR-Eintrag | **Der Grund fürs Parken:** Sein Eintrag steht an seinem Plan-Ort (-473, 1234), ~6 km weg; `_IS_PERSISTENT_CHARACTER_ENTITY_READY` false, Plan aktiv, erlaubt und aktiviert, Outfit 0x9D26590D (Griff 0x10012). `_SET_PERSCHAR_POSITION` neben dich wird übernommen, spawnt ihn aber nicht; Ausräumen setzt die Position auf den Plan-Ort zurück, auch mit eingefrorenem Plan. **`_FORCE_SPAWN_PERSCHAR_ASYNC` mit Delegate 0 ließ das Spiel abstürzen** (Zugriff auf das Task-Objekt, Absturzbericht 20261212-193736): nie wieder mit 0 |
| T29 | Per Schnittstelle Jason und Lucia per `spawn ped` erzeugt | Beide **unsichtbar, Alpha 0**; `SET_ENTITY_VISIBLE` + Alpha 255 setzen wirkt (anders als bei der Hülle). Ob sie dann zu sehen sind: offen |
| T26 | Neu laden, Jason per **Handy** rufen, Aufzeichnung aller PERSCHAR-Befehle | Beim Laden legt ein Story-Skript beide an: `_CREATE_PERSISTENT_CHARACTER "PLAYER_JASON"`, `_SET_PERSCHAR_SCHEDULE "PLAYER_JASON" 0`, `_FORCE_SPAWN_PERSCHAR` → Jason sichtbar an seinem Ort (-473, 1234), kommt auf den Anruf zu dir |
| T27 | Per Schnittstelle: Jason ausräumen, dann Tagesplan 0 + Despawn + Spawn im selben Frame | Sichtbar, an seinem Plan-Ort. **Nebenwirkung:** F9 war an, die Puppe (der gerufene Jason) wurde gelöscht; die Story schrieb „think i missed you“ |
| T28 | Danach (Story hält ihn fern) dasselbe Rezept | Wieder nur eine **Hülle** bei (4000, 4000, 2500). Das Rezept wirkt nur, wenn die Story ihn in der Welt haben will. 0.1.10: Aufwecken nur mit `wake=1` |
| T25b–f | Per Schnittstelle (LuzConsole.run), 2026-12-12 18:59–19:00 | `_FORCE_DESPAWN_PERSCHAR` löscht die Hülle, das System legt **sofort eine neue** bei (4000, 4000, 2500) an. Der Name im System ist **`PLAYER_JASON`** / **`PLAYER_LUCIA`** (`VI_GET_PERSISTENT_CHARACTER "PLAYER_JASON"` = Jasons Index; `_GET_PERSCHAR_MODEL_NAME` = sein Modell). `_GET_PERSCHAR_OUTFIT` ist bei beiden 0. `_RESET_PERSCHAR_SCHEDULE "PLAYER_JASON"` + Force-Spawn: weiter geparkt, unsichtbar, ohne Kollision. 0.1.9: unsichtbar zählt als geparkt |
| T25 | `_FORCE_SPAWN_PERSCHAR` auf den geparkten Jason (Geist war noch an) | Index `…200056b1d7a68`; Force-Spawn gibt **dieselbe Hülle** zurück (`…200066b1d7a68`), weiter **unsichtbar**. Weiter mit T25b |
| T18c | F9, Jason geparkt (0.1.8: jeden Frame sichtbar gemacht) | **Weiter unsichtbar.** Log nach 1,5 s: „visible 0, to script 0, collision off, hidden again 36 times“, obwohl jeden Frame gesetzt; die Position folgt (-5337 1087 57). Das Spiel **ignoriert** Sichtbarkeit und Kollision bei ihm: Er ist eine leere Hülle, das PERSCHAR-System hat ihn nicht geladen. Weiter mit T25 |
| T18b | F9, Jason geparkt (0.1.7: einmal sichtbar gemacht) | **Weiter unsichtbar.** Log: „parked: visible 0, alpha 255, collision off, at 4000 4000 2504“. Das Spiel versteckt ihn also wirklich; einmal Zeigen reicht nicht. Weiter in T18c, T25 |
| T18 | F9, während Jason geparkt ist (0.1.6) | **Er erscheint nicht.** Übernommen wird er (Log: „the game's own Jason“), aber nicht sichtbar. In 0.1.7 angegangen (T18b) |
| T15b, T21, T16b | Laufen mit 0.1.5 | Läuft an sich; kommt manchmal von der Spur ab und **rutscht seitlich** zurück; gleitet nach dem Klettern zu dir; im Stehen wirkt er komisch; **springt nicht mit**. In 0.1.6 angegangen (T22, T23) |
| T10d | Fahren mit 0.1.4 | **Fahren „echt super“**, Reifen und Abstand ok; einmal hat sich das Auto für einen Moment gedreht; beim **Aussteigen teleportiert er sich heraus**. In 0.1.6 angegangen (T10e, T24) |
| T10c | Fahren mit 0.1.3 | **Höhe ok.** Aber: das Auto rutscht stark, die **Reifen drehen sich nicht**, und es **fährt immer in dich hinein**. In 0.1.4 angegangen (T10d) |
