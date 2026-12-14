# LuzLink-Masterplan: der Koop für Jason und Lucia

Stand 2026-12-14, LuzLink **`0.19.1`** (Protokoll 5 · **`S1`–`S16` + `S1.11` Räume & Freunde online + 5-Tab-F4-Menü + `EntitySync` 512 / Polizei-Kampf-Sync + `S14 V2` + `S15`/`LuzHook`-Cash-/Outfit-Härtung!** · **`12.279` Offline-Checks grün** · **alle `35/35` Automatik-Suiten (`test-*.py`) `ALL PASSED`!** · **`audit-natives.py --strict-abi`: 500/500 YSC-bestätigte Hashes (`84` Dateien), 0 Fehler!** · `dist\LuzLink-v0.19.1-win64.zip` + `-component-win64.zip` bereit!).  
Grundentscheidungen stehen in [konzept.md](konzept.md), verbindliche Agenten-Regeln & reservierte Protokoll-IDs in [richtlinien.md](richtlinien.md), laufende Crash-/Lag-Forensik & Korrekturvorgaben in [öffentlicher Prüfstand](release-checks.md), das Testabend-Runbook in [live-tests.md](live-tests.md), die Native-Vorprüfung in [research/natives-pruefung.md](research/natives-pruefung.md) und der tiefe Code-Teardown von Menyoo DX12 (`v4.1.4`) in [vergleich-menyoo.md](vergleich-menyoo.md).

**Aufbau dieses Dokuments (neu geordnet am `2026-12-13`):**
- **§3 Aktiver Säulenplan:** enthält **ausschließlich offene (`○` / `?`), teilfertige / nachzubessernde (`◐*`, inkl. Härtung & Menyoo-Übernahmen) und geparkte (`⏸`) Punkte**.
- **§4 Fertig gebaute Säulen & Testmatrix:** listet **alles bereits Gebaute separat** — getrennt in **im Spiel bestätigt (`✓` / `●`)** und **im Code fertig (`◐`), inklusive der exakt dafür nötigen In-Game-Tests**.
- **§5 Ausbaustufen (Phase 0 → Phase E):** beginnt zwingend mit **Phase 0 (`S12.10` Performance-, Absturz- & Native-Härtung)**.

**Zeichen:** `✓` im Spiel bestätigt · `●` im Spiel geprüft (kleiner Restpunkt in §3) · `◐` im Code fertig & offline grün, Spieltest in §4.2 offen · `◐*` Teilfertig / gezielter Ausbau in §3 offen · `⏸` bewusst geparkt · `○` offen · `?` Forschung nötig

---

## 0. Das Ziel

Zwei Menschen spielen VI zusammen: einer ist **Jason**, einer ist **Lucia** — als hätte das Spiel den Koop von Anfang an gehabt.

| # | Erlebnis | Woran man es merkt |
|---|---|---|
| E0 | **Einfach zusammenkommen** | Direkt **über Discord einladen oder beitreten** (grüne Discord-Spieleinladungs-Karte im Chat, *„Beitritt anfragen“* im Profil mit In-Game-Annahme in LuzLink & sogar Kaltstart des Spiels mit Auto-Join über **S13.4/S13.5** — gekoppelt an **S1.10** `LZ-…`): kein IP-Abtippen, keine manuelle Portfreigabe, kein VPN. Im selben Netz findet man sich von selbst. Der Mitspieler installiert alles mit einem Doppelklick. |
| E1 | **Eine Welt** | Beide sehen dieselbe Uhrzeit, dasselbe Wetter, dieselben Autos, Passanten, Polizisten, Türen, Pickups, Tiere, IPLs und Explosionen. |
| E2 | **Jeder kann alles** | Laufen, springen, klettern, schwimmen, fahren, fliegen, schießen, werfen, prügeln, einkaufen, sich umziehen, Autos tunen. |
| E3 | **Zusammen** | Im selben Auto fahren + Drive-by, Fahrerwechsel, zusammen Läden ausrauben, gemeinsam vor der Polizei fliehen, Beute teilen. |
| E4 | **Unabhängig** | Jeder kann in einen anderen Stadtteil oder Laden ziehen (`> 320 m` 1-Hz-Fernbetrieb mit Fern-Blip) und per Knopfdruck zum Partner fliegen. |
| E5 | **Story zu zweit** | Die Missionen der Geschichte spielen beide mit, jeder als seine Hauptfigur. Dialoge, Ziele und `fwAnimScene`-Zwischensequenzen erleben beide synchron. |
| E6 | **Sicher & flüssig** | Kein Spielstand geht kaputt, **null Native-Faults / Spinlock-Leaks**, `< 1,0 ms` Tickzeit ohne Ruckler, sauberes Hot-Reload & Sekunden-Reconnect. |
| E7 | **Schön & präsent** | Beitreten, Wechseln und Fliegen sehen aus wie im Spiel selbst (`SkyCam`, Filter, Ton, `luzui`-Glaskarte) — und in Discord zeigt die Rich Presence live *Grand Theft Auto VI — Koop*, die eigene Hauptfigur (**Jason**/**Lucia**), passende GTA-VI-Grafiken und die aktuelle Aktivität (**S13**). |

---

## 1. Grundprinzipien

1. **Das Spiel hat kein Netz.** Story-Netz-Natives sind Stubs, es gibt nur Spieler `0` ([research/netcode.md](research/netcode.md), [research/duo.md](research/duo.md)). LuzLink überträgt alles selbst Ende-zu-Ende verschlüsselt (AES-256-GCM).
2. **Jedes Ding hat genau einen Besitzer.** Der Besitzer simuliert Physik, KI und Schaden; beim anderen folgt eine geschützte Kopie. Eigene Figur → man selbst; Fahrzeug → Fahrer; Welt/Zeit/Fahndung/Story → **Host**; Passanten/Verkehr → Nahbereichs-Besitzer (`S3.3`).
3. **Zustand vs. Ereignis.** Laufender Zustand unzuverlässig & dedupliziert (`Link::send` mit `StateKey`); einmalige Übergänge zuverlässig, geordnet & bis `256 KB` fragmentiert (`Link::post`).
4. **Der Host ist die Story — Spielstände sind heilig.** Der Gast übernimmt den Welt-/Story-Zustand des Hosts, ohne jemals seinen eigenen Spielstand zu überschreiben.
5. **Null-Fault- & `< 1,0 ms`-Gesetz (neu bewiesen 2026-12-13).** In GTA VI `1.0.2.1` sperrt fast jeder Native-Handler den globalen Spinlock `[0x0AAD44E0]`. Ein einziger SEH-abgefangener Native-Fault leakt diesen Spinlock und tötet das Spiel nach `30,8 s` im Watchdog ([richtlinien.md](richtlinien.md) §4). Jedes Native muss im Disassembly abgesichert sein, und kein Tick darf durch synchrone Scans oder Fiber-Yields unter Lock ruckeln (`S12.10`).
6. **Alles allein testbar.** Jede Funktion bringt `coretest`-Prüfungen, ein `fakepeer`-Szenario und nach Möglichkeit einen 2-Prozess-UDP-Test (`tools/test-*.py`) mit.

---

## 2. Die Säulen auf einen Blick

```
                      S8 Story zu zweit (S8.1–S8.10 komplett gebaut!)
                ┌────────────┼────────────┐
        S6 Überfälle   S7 Läden & Wirtschaft   S9 Unabhängig & Interiors
         (komplett!)       (komplett!)              (S9.1–S9.5 komplett!)
                └──────┬─────┴─────┬──────┘
               S4 Fahrzeuge     S5 Kampf          ◄── beide Säulen komplett gebaut (S4.1–S4.10 & S5.1–S5.10)!
                      └─────┬─────┘
              S3 Gemeinsame Welt (S3.1–S3.10)     ◄── im Code komplett gebaut!
                            │
              S2 Die Figuren Jason und Lucia      ◄── im Code komplett gebaut (inkl. OV-02 VelocityBlend)!
                            │
              S1 Fundament & S1.10 Einladungscode ◄── im Code komplett gebaut (inkl. S1.7 Pause-Freeze)!

   PHASE 0 (`S12.10` / `S12.5`): Offline-Crash-Schutz bestätigt (`✓`) & **`FrameBudgetGovernor` (`OV-26a`) + `OV-26b` (`LuzHook.dll` `2.195.968` B ohne `VirtualQuery` in `mods\` installiert ✓!)**
   Quer durch alles: S10 Kommunikation & HUD (`OV-25` Blip `◐`) · S11 Präsentation · S13 Discord RPC · **S14 Interaktionen (`◐`)** · **S15 Handy- & Handels-Brücke (`○`)** · **S16 Karten-UI (`S16.1–S16.5` gebaut `◐`!)** · **`Preflight`-Checkliste (`◐`)** · S12 Paket & Begleiter (`OV-24`/`OV-27` `◐`)
```

| Säule | Fertig gebaut (§4) | Noch offen / Nachbesserung (§3) |
|---|---|---|
| **S12 Stabilität & Werkzeuge** | S12.3 ✓, S12.4* Begleiter (`test-companion.py` ALL PASSED) ◐, S12.6* Auto-Resync ◐, **`S12.5` `FrameBudgetGovernor` + `OV-26b` (`LuzHook.dll` `2.195.968` B installiert ✓ + `safe_ecs` `128`) & `OV-27` (Revive-Softlock-Fix) gebaut (`8.203` Checks) ◐**, **`Preflight`-Checkliste (`PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE`, Schnellspeichern & 2-stufiges Unlock) ◐**, S12.8/9 ZIP & Installer ◐ | **Deploy-Rest `fakepeer.exe`**: veraltetes `mods\Luz\LuzLink\fakepeer.exe` (`1.108.480` B) durch `build\Release\fakepeer.exe` (`1.138.688` B) ersetzen + Live-Test **`FIX24–FIX27`** / **`PF01`** |
| **S1 Fundament** | **Komplette S1.1–S1.10 gebaut!** (inkl. S1.3* `StoryDigest`-F4-Vergleich, S1.7 Pause-Freeze, S1.10 `LZ-…`-Einladungscode/NAT/Relay & **`Preflight`-Readiness `ProfileEvent::coopFlags`** ◐) | Rollentausch (`T`) wandert sauber ins neue **`S14` `LT`-Fokus-Menü** |
| **S2 Figuren** | S2.2 ✓, **Komplette S2.1–S2.8 gebaut!** (inkl. `OV-02` 3-Stufen-`VelocityBlend`, **S2.5 Blick & Augenkontakt `LookSmoother`**, S2.6 Aussehen, S2.7 Vitalwerte & **S2.8 Stimme `SPEECH_PARAMS_FORCE_NORMAL`** ◐) | Keine offenen Code-Punkte (selbst S2.5 & S2.8 gelöst!) |
| **S3 Gemeinsame Welt** | **Komplette S3.1–S3.10 gebaut!** (inkl. `O(1)` `byEntity_`, **`FrameBudgetGovernor` `OV-26a`**, **`OV-26b` `LuzHook.dll` installiert ✓ / `safe_ecs` `128`**, verzögerte Mod-/Kit-Reads & `iplSlice_` ◐) | Live-Prüfung **`FIX26`** (`< 1,0 ms` Ø im Verkehr; optional `S3.2*` Wetter-Blend) |
| **S4 Fahrzeuge** | **Komplette S4.1–S4.10 gebaut!** (inkl. **`OV-24` `6000 ms`-Boarding + `IS_PED_IN_ANY_VEHICLE`-Warp-Prüfung**, Abwurfschutz, Autoradio-Sync & **S4.8 Anhänger** ◐) | Live-Prüfung **`FIX24`** + `E04` `> 90 FPS` |
| **S5 Kampf** | **Komplette S5.1–S5.10 gebaut!** (inkl. Niederschlag/**`OV-27` `downSeq_++` & `BeingRevived`-Timeout**, Nachladen & Schalldämpfer ◐) | Live-Prüfung **`FIX27`** |
| **S6 Überfälle** | **Komplette S6.1–S6.5 gebaut!** (Ladenüberfall, Geiseln, 50/50-Beute `currency_cash` & Versteck-Flucht ◐; S6.6 → S8) | Keine offenen Code-Punkte |
| **S7 Läden & Wirtschaft** | **Komplette S7.1–S7.7 gebaut!** (Geld `currency_cash`, Gast-Koop-Profil, Läden, Waffen-Aufsätze, Werkstatt, Unterkünfte, 4-Slot-Garage, `+6 h`-Schlaf & Inventar ◐) | Keine offenen Code-Punkte (`Geld / Medkit geben` wird über `S14` direkt aus der Welt auslösbar) |
| **S8 Story zu zweit** | **Komplette S8.1–S8.10 (inkl. S8.1* & S8.5*) gebaut!** (SARC-Save-Transfer + `H10` ReadOnly-Guard + **1-Klick-Staging `coop-active-save.ini`**, Missionsstart, 250-m-Entities, Begleiter-Hinweise & Cutscene-Freigabe, **`GET_PLAYER_SWITCH_STATE` + `STOP_PLAYER_SWITCH` (`block\|restore\|swap`)**, Dialoge/Anrufe, `fwAnimScene` + Kino-Blende, 4 gelbe Ziele + *„Zum Missionsziel fliegen“*, Solo-Zuschau-Kamera & `SaveCheckpoint` ◐) | Keine offenen Code-Punkte |
| **S9 Unabhängig spielen** | **Komplette S9.1–S9.5 gebaut!** (Fernbetrieb `S3.10`, **S9.2 Innenräume + Portal-Tracker-Refresh**, **S9.3 Nebenaktivitäten parallel + 30-s-SkyCam-Einladung**, S9.4 Flug zum Partner & S9.5 Missions-Einladung ◐) | Keine offenen Code-Punkte |
| **S10 Kommunikation & HUD** | S10.2 ✓, **S10.1 (`OV-25` Blip `0x1857A152` `blip_style_objective`), S10.3, S10.4, S10.5, S10.7 & S10.8 / S10.8* gebaut ◐** *(eigener Sprachchat gestrichen)* | Live-Prüfung **`FIX25`** (sichtbarer Blip auf Minimap & Weltkarte) |
| **S11 Präsentation** | S11.1 `SkyCam`-Flug ✓, **Komplette S11.2 (`SkyCam`-D2D1-Wechselfilter, optionaler `_ANIMPOSTFX_PLAY_TAG`-Hook & 3-Hop-Whoosh-Ton), S11.3 (Puppen-Alpha- & Bildschirm-Übergänge) & S11.4 (`luzui`-F4-Karte) gebaut ◐** | Nur Live-Trace eines optionalen VI-PostFX-StackHash (`F1`, `[hud] skycam_postfx_hash`) |
| **S13 Discord RPC & Live-Aktivitäten** | **Komplette S13.1–S13.5 gebaut!** (Nativer `discord-ipc-0..9`-Worker ohne Fremd-DLL, `0,00 ms` Tick-Last, Jason/Lucia-Badge & GTA-VI-Motive, 7-Stufen-Live-Aktivitäten, grüne Discord-Spieleinladungen + In-Game-Ask-to-Join + 1-Klick-`LZ-…`-Join + `HKCU`-Kaltstart-Join, `test-discord.py` **ALL PASSED** ◐) | Optionales Hochladen eigener Custom-Art-Assets unter eigener Discord `app_id` im Developer Portal |
| **S14 Ziel-Fokus-Interaktionen** | **Komplette `S14.1–S14.5` + `S14/HUD` + VODKA `getGameBase()` + `globalSuppressedHashes_` + `(A)`/`(X)`-Routing + ruhiges Grüßen in `0.17.0` gebaut! (`build/Release` `LuzLink.asi` `4.305.408` B, `8.346` Checks, `test-interaction.py` ALL PASSED, `477/477` YSC-Natives `0` ABI-Warnings, `436` `i18n.de`) ◐:** Strenges `RMB`/`LT`-Anvisieren, VODKA-`larp-image-*.dll`-Base für `GxtTextHook` & `grcViewport`-Namensschild, dynamische Label-Unterdrückung, `handsUp(..., allowWhileLockon)` & **F4-Release-Notes (`0.17.0`)** | Live-Test **`IN14-01..IN14-06`** im Spiel |
| **S15 Handy-, `BuckMe`- & Handels-Brücke** | **Komplett gebaut (`0.16.0`–`0.17.0`, `Ev::PhoneTrade = 34`, Port `27340`)! (`build/Release` + `..\luzhook\build\Release`, `8.346` Checks, `test-phonetrade.py` ALL PASSED, `477/477` YSC-Natives `0` ABI-Warnings, `6.797` YSC-RVAs) ◐:** 2-Kachel-Handy-Dock (`LuzLink` + `LuzMenu`), violettes `BuckMe Koop`-Banner, 3-Tab-Smartphone-App (inkl. Tab-0-*Senden*-Klickfix in `0.17.0`), kartenweite `BuckMe`-Überweisung + `$0`-Fallback, Bar-Übergabe & Holster-Waffen-/12-Aufsatz-/Munitions-Escrow + `0x5595784F`-Filter, CRC32-Ledger + 2 `1.0.2.1`-ABI-Fixes | Live-Test **`PT15-01..PT15-06`** im Spiel & 2-PC-Abnahme |
| **S16 Karten-UI & Wegpunkte** | **Komplette `S16.1–S16.5` in `0.17.0` gebaut! (`build/Release` `LuzLink.asi` `4.305.408` B, `8.346` Core-Checks, `test-mapui.py` ALL PASSED, `477/477` YSC-Natives, `436` `i18n.de`-Keys) ◐:** Dual-Wegpunkte (`DualWaypointSync`), Beifahrer-Minimap-Übernahme (`PassengerNavController`) + Navi-Pille, Pause-Map-SEH-Sonde (`g_pauseMap @ 0x74FC260`) + `MapUiProbe`-Baseline-Guard, `blip_style_buddy` (`0x811F9939`) mit Partnernamen, Hover-Infokarte, 1-Klick → `FollowPartner` / Route übernehmen, HUD-Schutz (`+0x490`) & `Ev::MapUi = 33` | Live-Test **`UI16-01..UI16-07`** & **`F15`**-Kalibrierung im Spiel |

---

## 3. Aktiver Säulenplan (nur Offenes, Teilfertiges & Geparktes)

> Alle fertig gebauten Säulen (`S1–S16`, inkl. `S1.11`, `S14 V2`, `EntitySync` 512 & `Preflight`) sowie alle `0.18.0`–`0.19.1`-Fixes stecken in **`0.19.1`** (Details in **§4**).

### 🔄 Deploy auf `mods\` (`0.19.1`) & 2-PC-/Live-Abnahme (`R1–R12`, `LT1`, `PT15`, `FIX24–FIX27`, `IN14`, `UI16`, `PF01`)

0. **`mods\` auf beiden PCs auf `LuzLink 0.19.1` + neue `LuzHook.dll` aktualisieren (`LuzLink.asi`, `LuzHook.dll`, `fakepeer.exe`) & 2-PC-Abnahme** ○
   - **Stand (`2026-12-14` · Release `0.19.1`):** **`LuzLink 0.19.1`** (`build\Release\LuzLink.asi` `4.632.064` B, `build\Release\coretest.exe` `2.394.112` B, `build\Release\fakepeer.exe` `1.253.888` B, `dev\luzhook\build\Release\LuzHook.dll` `2.242.048` B) ergänzt `S1.11` 6-stellige Räume & persistente `Freunde online`, das überarbeitete 5-Tab-F4-Menü (inkl. Einladung-Ablehnen, `Card::K uint16_t`, ~50 EN/DE-Meldungen), **`EntitySync` 512 (`160` Ambient) & Zweiphasen-Priorität + Polizei-/Kampf-Sync (`CombatTarget`, `kDmgFlagNpcHostile`)**, **`S14 V2`** (Küssen, Hände halten, Herrufen, `4–30 m`), `S15`-3rd-Person-Handy-Fix + `LuzHook::cash.cpp` / `outfit.cpp` (ohne gesperrten `VI_REQUEST_PED_OUTFIT_ASYNC`), `S11.2` PostFX-Live-Tracer & sanftes `applyVehicle`-Aufschließen (`>= 3 m`). Alle **`12.279` Core-Checks**, **`500 / 500` YSC-Natives (`84` Dateien)** und **alle `35/35` UDP-Suiten (`0 failed`)** bestanden; `LuzLink-v0.19.1-win64.zip` & `-component-win64.zip` (`dist/`) bereit!
   - **Nächster Schritt:** Auf beiden PCs `0.19.1` einspielen (**beide PCs brauchen `0.19.x`** + aktualisierte `LuzHook.dll`), `R1–R12`, `LT1`, die Paritäts-/Polizei-Punkte sowie **`PT15-01..06`**, **`FIX24–FIX27`**, **`IN14-01..06`**, **`UI16-01..07`**, **`SC01–SC06`** & **`PF01`** in [live-tests.md](live-tests.md) prüfen.

---

### S11 & S13 Optionale Live-Konfiguration *(Säulen `S1–S14`, `S16` & `Preflight` sind im Code komplett gebaut → siehe §4.2!)*

**S11.2* Optionales natives GTA-VI-PostFX-StackHash (`F1`)** ?
- Der zweischichtige `SkyCam`-Wechselfilter (`luzui`-D2D1-Farbkurve + 3-Hop-Whoosh-Ton + null-sicherer `_ANIMPOSTFX_PLAY_TAG`-Hook) ist komplett gebaut ([praesentation.md](praesentation.md)); da ASCII-PostFX-Namen in `1.0.2.1` gestrippt sind ([research/praesentation.md](research/praesentation.md)), kann ein im Spiel getractes StackHash jederzeit ohne Neubau über `[hud] skycam_postfx_hash=` hinterlegt werden.

**S13.2* Eigene Discord-Artwork-Assets im Developer Portal** ○
- Der komplette `S13`-IPC-, Live-Aktivitäts-, Einladungs- & Kaltstart-Join-Stack ist gebaut und getestet ([discord.md](discord.md)); im Discord Developer Portal müssen für die finale Wunsch-`app_id` nur noch die 6 Bild-Assets (`gtavi_coop`, `gtavi_story`, `gtavi_heist`, `gtavi_chase`, `char_jason`, `char_lucia`) hochgeladen werden.

---

### S15 In-Game-Handy, `BuckMe`-Erweiterung & Cross-Save-Handelsbrücke (`build/s15`)

> **Konzept & Ablauf:** [handy-bruecke.md](handy-bruecke.md) · **Voranalyse:** [research/handy.md](research/handy.md) · **Reservierung:** `Ev::PhoneTrade = 34`, Port `27340`, `[phonetrade]`
> **Strenger Zwei-Phasen-Auftrag:** Erst vollständige Machbarkeits- & Gamefile-Analyse mit **Zwischenstand** → gezieltes **`/grill-me`** durch den Projektleiter → anschließend **`/goal`**-Umsetzung von `S15.1–S15.6`.

| Arbeitspaket | Inhalt & Ziel | Stand |
|---|---|---|
| **S15 Phase 1 · Engine-, `.rpf`- & Handy-Umbau-Forschung (`F16`)** | Jeden denkbaren Pfad prüfen: **Weg A** (Laufzeit-GFx-/ABC-Injection über Scaleform-Loader analog VODKA `prompts/hook.rs`), **Weg B** (`RPF9`/`RDS5` `script.rpf`/`data.rpf`/`common.rpf`/`ttdb_ui.ttpf`), **Weg C** (`fwui`/`DATABINDING`/`UIEVENTS`/`UIAPPS`), **Weg D** (`luzui`-Hybrid auf Handy-Viewport); zusätzlich `pocket` (`0x7B78A969`) vs. `bank`/`BuckMe` (`0x33D93B8C`) in `cash.cpp`, Waffen-/GUID-/Aufsatz-Sync (`native_handler.py`) & Eignung als Portal für **LuzLink / LuzMenu im Handy** bewerten → **verbindlicher Zwischenstand** | **Geplant (`○`)** |
| **S15.1–S15.5 · Handy-App / `BuckMe` & Cross-Save-Handelsbrücke** | Atomares Escrow-Protokoll (`Ev::PhoneTrade = 34`, `trade-ledger.json`, Anti-Dupe & Disconnect-Rollback); Geldtransfers (`BuckMe` Bankkonto + Hand-zu-Hand-Bargeld); **Waffen-, Aufsatz-, Tint- & Munitionstransfer** (`LuzHook::giveWeapon` / `_REMOVE_WEAPON_FROM_PED_BY_GUID`); `S7.7`-Item-/Munitions-Übergabe & In-Game-Handy-UI (`S15.2`) | **Wartet auf `/grill-me` → `/goal` (`○`)** |
| **S15.6 · Optional Handy-Menü-Portal, Diagnose, `fakepeer` & Tests** | Falls in Phase 1 + `/grill-me` freigegeben: `LuzLink`/`LuzMenu`-Steuerung im Handy; Pflicht-Integration in `diag.h`, `LuzLink.luz.json` (`100 %` `i18n.de`), `tools/fakepeer.cpp` `--scenario phonetrade`, `tools/test-phonetrade.py` (LAN + 30 % Loss + Anti-Dupe) & `coretest` | **Wartet auf `/grill-me` → `/goal` (`○`)** |

---

## 4. Fertig gebaute Säulen — Separate Bestands- & Testmatrix

Alles hier Gelistete ist **im Code vollständig implementiert** (`12.279` `coretest`-Prüfungen mit `0 failed`, alle **35** `tools/test-*.py`-Suiten verifiziert, `audit-natives.py --strict-abi` `0` Warnungen über `500` Hashes (`84` Dateien), `448` `i18n.de`-Keys über `18` Seiten + `test.ps1 manifest pass`) und wird im Spiel abgenommen.

### 4.1 Bereits im Spiel bestätigt (`✓` / `●` — Regressions-Basis)

| Säule | Was bereits live im Spiel bestätigt wurde | Bestätigte Tests |
|---|---|---|
| **S12.10 Phase-0-Härtung & Performance** | **`> 6h 35min` Live-Dauerlauf (`09:06–15:41`, `LuzLink 0.14.0`) + `13×` `Einfg`-Hot-Reload ohne einen einzigen Crash (`OV-15` gelöst!), `0` Native-Faults (`[0x0AAD44E0]`-Schutz `safe_ecs.h`) und `0` `PROF slow tick`-Ruckler** nach Entfernen von `VirtualQuery` + `250 ms` `safeEntityPtr`-Cache! | **`H01–H03` ✓** (`LuzHook.log` `08:11–15:56`) |
| **Live bestätigt (`14.12.2026`, Projekt-Abnahme bis `0.19.1`)** | **Vitalwerte (`S2.7`)** (Leben, Rüstung, Ausdauer & Tod/Respawn-Meldungen), **Fern-Streaming (`S3.10`)** (weit auseinander reisen + Fern-Blip), **Eigenständigkeit (`S9.2/S9.3`)** (getrennte Innenräume/Aktivitäten), **Randpfeile (`S10.8*`)**, **Diagnose-Tab & CSV (`S1.9`)**, **Desync-Erkennung & automatischer/manueller Resync (`S12.6*`)** sowie **1-Klick-Install/Update/Uninstall-Skripte (`S12.8/S12.9`)** | **`V01–V05`, `STREAM-ST01..04`, `PR02`, `PR04`, `CH11`, `D01`, `D02`, `D04`, `RS01`, `RS02`, `IN01`, `IN02` ✓** |
| **S2.5, S2.6, S11.2 & S13.1 Basis** | `S13.1` Discord RPC verbindet live auf `IPC pipe 0` + `discord-launch.ps1` angelegt; `S2.5` Augenkontakt (`the partner looks at you`); `S2.6` 47 Outfit-Kits über `LuzHook-SDK`; `S11.2` `SkyCam`-Vorschau im Spiel gestartet | Live-Log `08:13–09:06` ✓ |
| **S1.1 – S1.8** | UDP-Transport, AES-256-GCM + zuverlässiger Kanal (30 % Loss, 256-KB-Fragmente), Build-/Mod-Handshake, F4-Lobby, Jason/Lucia-Rollen & `T`-Körpertausch, Hermite-Playout, Pause-Beat & 15-min-Auto-Resume, adaptiver S1.8-Pacer | `T40, T41, T60, T63–T65, T67, T68, T69–T72, T74, T75, T77, T78–T80, T82–T85` |
| **S2.2 & S2.3 Basis** | Sichtbare Partner-Puppe inkl. Gehen/Rennen/Sprinten & Übernahme von `VI_GET_SECONDARY_PLAYER_PED` (S8.4 Basis) | `T07b, T32–T36b` |
| **S3.2** | Host-Uhrzeit-Synchronisation im Spiel (Wetter-Übertragung gebaut, 2-PC-Sichtprüfung mit `T42`) | `T60` |
| **S4.1 & S5.1–S5.2** | Flüssiges Fahren des Partners, Waffe in der Hand, Mündungsfeuer & Kugeln | `T31–T36, T50–T50b` |
| **S10.2, S11.1, S12.3/4/7** | `luzui`-Namensschild über dem Partner, `SkyCam`-Beitrittsflug über Vice City, `LuzHook.log`/Trace & `fakepeer`-Testsuite | `T61` + Live-Logs |

---

### 4.2 Im Code fertig gebaut (`◐`) — Jetzt nötige Spieltests (Abnahme-Checkliste für Phase A & C)

> Detail-Schritte zu allen Kürzeln stehen in [live-tests.md](live-tests.md). Jeder Block wird **erst nach Abschluss von Phase 0 (`S12.10`)** auf dem gehärteten Build gefahren!

#### Block 1: Fundament, Eigene Figur & Bewegung (Stufe-1-Restabnahme)

| Gebaute Säule | Offline-Beleg | Port / `fakepeer`-Szenario | Jetzt nötige In-Game-Tests & Abnahmekriterium |
|---|---|---|---|
| **S1.5 & S1.7 Pause-Freeze** | `test-pause.py` grün | `27320` (`--scenario idle`) | **`T76`** (Solo-Figurenwechsel im Koop blockiert/zurückgesetzt) · **`T81`** (Partner-Pausemenü zeigt `· pausiert` und **friert Puppe + deren eigenes Fahrzeug per `_IS_ENTITY_FROZEN` / `FREEZE_ENTITY_POSITION` aktiv am Ort ein**) |
| **S1.9 Diagnose** ([diagnose.md](diagnose.md)) | `coretest` (`TrafficLog`, `SyncMonitor`) | `27315` (`--scenario circle --net cable --loss 5`, `--desync pos`) | **`D01–D06`**: F4-Diagnose-Tab zeigt kB/s, Ping, Tick-µs (`< 1000 µs` nach S12.10!), CSV-Netz-Log schreibt, `diag-*.txt` speichert, `DRIFT`/`DESYNC`-Pille reagiert |
| **S1.10 Verbinden ohne Basteln** ([verbinden.md](verbinden.md)) | `test-verbinden.py` (**8/8 grün**) | `27336` (+ LAN-Beacon `27314`, `tools/relay.py`) | **Live-Test `S1.10` & `T42`**: 1) LAN-Host erscheint automatisch in F4 „Im Netz“; 2) `LZ-…`-Einladungscode verbindet direkt & zeigt `Schlüssel durch Einladungscode bestätigt` + Pfad (`LAN`/`UPnP`/`Direkt`/`Relay`); 3) `LR-…`-Antwortcode stanzt Hole-Punch; 4) Manipulierter Schlüssel wird abgewiesen |
| **S1.11 Räume & Freunde** ([raeume.md](raeume.md)) | `coretest` (`room.inc`/`friendnet.inc`) + `test-room.py` (**ALL PASSED**) | `27315` (`fakepeer --scenario invite --room <Code>`) | **`R1–R12`** in live-tests.md: neues F4 (5 Tabs + Ablehnen-Buttons), Raum erstellen/beitreten mit 6 Ziffern, Freunde online & Freundesliste ohne Code, falscher Code verbindet nie, Raum übersteht Neustart |
| **S2.1 Eigene Figur (`Body`)** ([figur.md](figur.md)) | `coretest` (`BodySlotPool`, `WeaponQueue`) | `27320` (Gast-Beitritt als andere Hauptfigur) | **`T86–T91`**: Unbemerkte Umwandlung in `SkyCam`, volle Waffen-/Munitions-/Sitz-Mitnahme, **Stehend-Nahkampf nach Umwandlung prüfen (Menyoo `#114`!)**, `savesBackup("before-luzlink-body")` angelegt, saubere Rückverwandlung bei Leave & `Einfg`, Spielstand-Integrität (`T91`) |
| **S2.3 & S2.3+ Bewegung (`OV-02`)** ([bewegung.md](bewegung.md)) | `coretest` (`reconcile.inc`, 18 `Move`-Werte) | `27315` (Geist `F9` + `.lzlg`-Aufnahme `Shift+F9/F10`) | **`B01–B07`**: Drehen (`B01`), Springen/Klettern/Vault (`B02`), Schwimmen/Tauchen (`B03`), Ducken/Deckung/Ragdoll inkl. `[ghost] crouch/cover/ragdoll`-Schaltern (`B04/B05`), Leitern (`B06`), **3-Stufen-`VelocityBlend` (`< 2,5 m` / `SmoothLerp` / `HardSnap`) + geschwindigkeitsabhängiger `SyncMonitor`** (`B07`) |
| **S2.4 Gesten & Interaktionen** ([animationen.md](animationen.md)) | `coretest` (`Ev 10`, `Msg 8`) | `27324` (`--scenario gesture --pose hands\|phone\|cycle`) | **`A01–A08`**: `Shift+F11` Hände hoch/runter, Handy am Ohr + sauberes Verschwinden beim Ende, Szenariopunkte (Bank/Wand), Tür- & Objekt-Ausrichtung |
| **S2.5 Blick & Augenkontakt + S2.8 Stimme** ([blick.md](blick.md), [stimme.md](stimme.md)) | `test-s28s8.py` (**ALL PASSED**) + `s28s8.inc` | `27324` (`--scenario speech`) | **`LK01–LK03 & SP01–SP04`**: Weiche Kopf-IK (`<= 160°/s`, `SKEL_Head`-Augenkontakt, gibt sofort für S5.3-Zielen frei); **echte gesprochene Stimme aus dem Mund der Puppe** (`SPEECH_PARAMS_FORCE_NORMAL` @ `p+0x1C`, F4 „Test-Sprachzeile senden“, 35-m-Hörbarkeitsfilter) |
| **S2.6 Aussehen** ([aussehen.md](aussehen.md)) | `coretest` (`Ev 14`, `Msg 11`) | `27325` (`--scenario appearance --dirt 0.8 --wet 0.9`) | **`O01–O06`**: Outfit-Kits (42/47 Kits über `LuzHook-SDK` bereits im Log bestätigt!) + Dreck, Nässe, Schweiß & Blut an der Puppe sichtbar, Story-`PERSCHAR` unberührt |
| **S2.7 Vitalwerte** ([vitalwerte.md](vitalwerte.md)) | `coretest` (`Msg 10`, `Ev 13`) | `27326` (`--scenario vitals`) | **`V01–V06`**: Lebens- & Cyan-Rüstungsbalken (6 Körperzonen) + Ausdauer im Namensschild/HUD/F4, roter 350-ms-Trefferblitz, Tod-/Respawn-Meldung im Luz-Feed |

#### Block 2: Gemeinsame Welt (`S3.1 – S3.10`)

| Gebaute Säule | Offline-Beleg | Port / `fakepeer`-Szenario | Jetzt nötige In-Game-Tests & Abnahmekriterium |
|---|---|---|---|
| **S3.1 Entity-Sync (Herz)** ([entities.md](entities.md)) | `coretest` (128 Slots/Seite) | `27331` (`--scenario entity`, `entities`, `crowd`, `takeover`, `convoy`, `handoff`) | **`E01–E12`**: Geteiltes Auto + Mods/Farbe/Schmutz (`E01/E03`), Besitzübergabe beim Einsteigen (`E02/E08`), Kollisions-/Treffer-Promotion (`E07`), 50-Entity-Last `< 1,0 ms`/Tick (`E05`), Census-Hash (`E06`), Missions-Pinning (`E12`) |
| **S3.3 Verkehr & Passanten** ([verkehr.md](verkehr.md)) | `test-traffic.py` grün | `27329` (`--scenario traffic`, `traffic_split`) | **`TR01–TR06`**: Im Nahbereich (`<= 115 m`) identische Autos + Insassen, keine Geister-Duplikate beim Gast (persistente Caps), Laden-Kassierer bleiben erhalten (`OV-07`), ab `> 130 m` (`SplitLocal`) normaler eigener Verkehr |
| **S3.4 Polizei & Fahndung** ([fahndung.md](fahndung.md)) | `test-wanted.py` grün | `27329` (`--scenario wanted`) | **`W01–W06`**: Gemeinsame Sterne `<= 120 m`, **keine doppelten Gast-Streifen** (`incidentId`-Dispatch-Sperre), Host-Polizisten beschießen auch die Puppe (`W05`), getrennte Flucht `> 180 m` ohne Stern-Exploit (`W04`) |
| **S3.5 Türen & Tore** ([welt-props.md](welt-props.md)) | `test-worldprops.py` grün | `27329` (`--scenario worldprops`) | **`WP01–WP03`**: Aufgestoßene/aufgeschossene Türen (64-Bit-`doorId`) stehen beim Partner offen, `DoorSnapshot` zieht beim Reconnect nach |
| **S3.6 Pickups & Objekte** ([welt-props.md](welt-props.md)) | `test-worldprops.py` grün | `27329` (`--scenario worldprops`) | **`WP04–WP06`**: Aufgehobene Waffe/Geld/Heilung verschwindet beim Partner sofort und zählt **genau einmal** (Owner-First-Grant), zerstörte Objekt-Fragmente brechen synchron |
| **S3.7 Explosionen & Feuer** ([explosionen.md](explosionen.md)) | `test-explosion.py` grün | `27329` (`--scenario explosion`) | **`EX01–EX04`**: Auto-/Granaten-Explosion bei beiden zeitgleich **ohne Endlos-Kettenreaktion** (`damageScale=0`), Feuer brennt synchron und erlischt nach TTL / `Einfg` |
| **S3.8 Tiere** ([tiere.md](tiere.md)) | `test-wildlife.py` grün | `27329` (`--scenario wildlife`) | **`WL01–WL03`**: Hunde/Alligatoren am Boden ohne Outfit-Kit-Fehler, Vögel fliegen in 3D statt am Boden zu kleben, angreifendes Raubtier wird sofort auf `Interacted` hochgestuft |
| **S3.9 Laufzeit-Weltzustand** ([weltzustand.md](weltzustand.md)) | `test-worldstate.py` grün | `27329` (`--scenario worldstate`) | **`WS01–WS03`**: Vom Host geschaltete 64-Bit-IPLs & Interior-EntitySets erscheinen beim Gast (< 0,5 ms Zeitscheiben-Scan!) und rollen beim Verlassen spurlos auf die Gast-Baseline zurück |
| **S3.10 / S9.1 Fern-Streaming** ([streaming.md](streaming.md)) | `test-streaming.py` grün | `27335` (`--scenario far`, `far_cycle`) | **`ST01–ST04`**: Ab `> 320 m` parkt die Puppe sicher (kein Story-Lead gelöscht!), Nahverkehr sinkt um `> 95 %`, Partner bleibt als 1-Hz-Kartenblip sichtbar, bei `< 280 m` lädt Kollision vor dem Entfrieren |

#### Block 3: Fahrzeuge (`S4.2 – S4.10`), Kampf (`S5.3 – S5.10`), Überfälle (`S6`), Wirtschaft/Läden (`S7`), Story (`S8`), Interiors (`S9`), Comms (`S10`), Präsentation (`S11.2/3`) & Discord RPC (`S13`)

| Gebaute Säule | Offline-Beleg | Port / `fakepeer`-Szenario | Jetzt nötige In-Game-Tests & Abnahmekriterium |
|---|---|---|---|
| **S4.2 / S4.2+ Mitfahren, Drive-by & Autoradio** ([fahrzeuge.md](fahrzeuge.md)) | `test-vehicles.py` grün | `27327` (`--scenario passenger`) | **`VH01–VH02`**: Natürlicher Tür-Einstieg `< 3 m/s` (Warp-Fallback ab `3,5 s`), Abwurfschutz auf eigenen Puppen (`SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE`), Drive-by ohne Eigenkollision & **Fahrer-Autoradio-Sync** (`Ev::VehicleAction` Sub-Tag `19`) |
| **S4.3 Fahrerwechsel & S4.8 Anhänger/Abschleppen** ([fahrzeuge.md](fahrzeuge.md)) | `test-vehicles.py` grün | `27327` (`--scenario passenger`) | **`VH03 & VH13–VH14`**: F4 „Fahrersitz tauschen“ wechselt Sitze + Besitz bei laufendem Motor; **S4.8 Gespanne** (`Bit 5` Zugfahrzeug-`NetId`-Anker `< 35 m`) folgen glatt ohne zweites Physik-Gelenk |
| **S4.4–S4.6 Tuning, Schaden, Licht/Hupe** ([fahrzeuge.md](fahrzeuge.md)) | `test-vehdetail.py` grün | `27327` (`--scenario veh_damage`) | **`VH04–VH05`**: Live-Mod-Änderung/Schmutz/Kennzeichen ohne Respawn; platte Reifen, geplatzte Scheiben, offene Haube/Türen, RAGE-VI-Scheinwerfer/Fernlicht/Blinker, Hupe & 6-Zellen-Explosion beidseitig synchron |
| **S4.7 Alle Fahrzeugarten** ([fahrzeuge.md](fahrzeuge.md)) | `test-vehdetail.py` grün | `27327` (`--scenario veh_types`) | **`VH06`**: Bike, Boot/Jetski (Wellen-Dämpfung + Anker), Heli (Rotorblätter) & Flugzeug (Fahrwerk + `28 m` Profil) laufen glatt |
| **S4.9 Eigene Fahrzeuge** ([vehowner.md](vehowner.md)) | `test-vehowner.py` grün | `27327` (`--scenario personal`) | **`VH07–VH09`**: Getuntes Auto in F4 merken (`personal-vehicle.ini`), rufen (spawnt mit allen Mods neben Spieler) und Zugriffsrecht (`Jeder` / `Nur Beifahrer` / `Gesperrt`) prüfen |
| **S4.10 NPC-Autos klauen** ([vehowner.md](vehowner.md)) | `test-vehowner.py` grün | `27327` (`--scenario carjack`) | **`VH10–VH12`**: NPC aus geteiltem S3.3-Auto ziehen → NPC steigt bei beiden aus, flieht oder kämpft (+ Fahndung bei Polizeiwagen), Dieb übernimmt nahtlos Besitz |
| **S5.3 Zielen & S5.4 Werfen** ([kampf.md](kampf.md)) | `test-combat.py` grün | `27328` (`--scenario combat`) | **`CB01–CB04`**: Ruhiges Stehend-Zielen (2-Hand-IK + Rückstoß ohne 18-Hz-Armflackern), Gehend-Zielen (`aimWalkGoal`), geworfene Granate/Molotow/Haftbombe/Rakete fliegt sichtbar und explodiert genau einmal |
| **S5.5 Nahkampf & Takedowns** ([schaden.md](schaden.md)) | `test-damage.py` grün | `27328` (`--scenario melee`) | **`C05–C06`**: Schläge, Tritte, Schubser & Stealth-Takedowns synchron mit physischem `APPLY_FORCE_TO_ENTITY`-Impuls ohne Doppelschaden |
| **S5.6 / S5.7 / S5.9 Schaden, Leichen & Friendly Fire** ([schaden.md](schaden.md)) | `test-damage.py` grün | `27328` (`--scenario damage`) | **`C01–C04`**: Schuss auf fremden S3.1-NPC zieht beim Besitzer LP ab (inkl. Kopfschuss & S3.4-Fahndung), bestätigte Leiche (`DamageOp::Killed`) steht nie wieder auf, Friendly Fire standardmäßig beidseitig aus und vom Host schaltbar |
| **S5.8 & S5.10 Niederschlag, Wiederbeleben, Koop-Respawn & Nachladen** ([niederschlag.md](niederschlag.md)) | `test-downed.py` (**ALL PASSED**) | `27328` (`--scenario downed`, `reload`) | **`C07–C12`**: Vor-`Wasted`-LP-Clamp (`SET_PED_DIES_WHEN_INJURED(FALSE)` + `TASK_COWER`), 2-s-Haltebalken `E halten · Wiederbeleben` unter Namensschild → Partner steht mit 50 % LP + 2 s Schonzeit auf, `SkyCam`-Koop-Respawn ohne Krankenhaus-Zeitsprung, Sofort-Respawn bei „Beide am Boden“, echte Puppen-Nachladeanimation (`MAKE_PED_RELOAD`) & keine Waffenrad-Zeitlupe (`_RESET_TIME_SCALE_EFFECTS`) |
| **S6.1–S6.5 Koop-Überfälle, Geiseln, Beute & Versteck-Flucht** ([ueberfaelle.md](ueberfaelle.md)) | `test-robbery.py` (**ALL PASSED**) | `27332` (`--scenario robbery`) | **`RB01–RB06`**: Gemeinsames Kassierer-Bedrohen (`1,5×` Tempo + 2★-Alarmkopplung), Geisel-Reaktionen (`HandsUp`/`Cower`/`Flee`/`Fight`), atomarer **50/50-Beute-Split** ohne Doppel-Beute direkt in `currency_cash` (`setStoryCash`) & gemeinsame `0★`-Flucht nach `4 s` in Versteck/Tarnfahrzeug |
| **S7.1, S7.6 & S7.7 Geld, Koop-Profil, Immobilien & Inventar** ([wirtschaft.md](wirtschaft.md)) | `test-economy.py` grün | `27333` (`--scenario economy`, `property`, `inventory`) | **`EC01–EC06`** *(mit frisch gebautem `LuzHook.dll`)*: Gast lädt `profile-<rolle>.json` & erhält beim Verlassen sein Einzelspieler-Bargeld zurück; `500 $`-Überweisung mit Rollback-Schutz; Unterkunft teilen & 30-s-Einladung annehmen; 8 Koop-Items (`Snack`, `Medkit`, 6-Zonen-`Weste`, `Munitionspaket`) nutzen & an Partner übergeben |
| **S7.2–S7.6 Läden, Waffen-Aufsätze, Werkstatt, 4-Slot-Garage & `+6 h`-Schlaf** ([laeden.md](laeden.md)) | `test-shops.py` (**ALL PASSED**) | `27333` (`--scenario shops`) | **`LA01–LA06`**: Laden-/Werkstatt-Präsenz + F4-Quick-Kiosk/Werkstatt (`Reparieren`/`Waschen` synchron am Partner-Auto, `F8`-Fallback); **S7.4 Waffen-Aufsätze, Taschenlampe & Komponenten-Schalldämpfer** auf der Puppe; 4-Platz-Tuning-Garage (`garage.ini`) speichern/rufen; kooperatives `+6 h`-Schlafen nach beidseitiger Zustimmung |
| **S8.1, S8.1*, S8.5 & S8.5* SARC-Save-Transfer, 1-Klick-Staging (`coop-active-save.ini`) & Früher Switch-Schutz** ([story.md](story.md)) | `test-story.py` (**`[41, 3]` grün**) + `s28s8.inc` | `27334` (`--scenario story`) | **Story-Basis- & Switch-Tests**: F4 „Story-Kopie anbieten/annehmen“ + **1-Klick „Host-Stand aktivieren“** (`staged-host-story/` + automatische Gast-Original-Rückstellung) + `S1.3*` F4-Fortschrittsvergleich; **`GET_PLAYER_SWITCH_STATE` + `STOP_PLAYER_SWITCH`** blockt Solo-Wechsel außerhalb von Missionen (`block\|restore\|swap`) & sperrt alle 5 Charakterrad-Inputs |
| **S8.2, S8.3* & S9.5 Missionsstart, 250-m-Entities, Gast-Stillhalten & Einladung** ([research/mission.md](research/mission.md)) | `test-mission.py` (**ALL PASSED**) | `27334` (`--scenario mission`) | **`M01–M06`**: Multi-Signal-Erkennung beim Host (`[0x98F84A8]` / `_UI_IS_MISSION_HUD_ITEM_VISIBLE` / `_IS_CUTSCENE_PLAYING`), Gast hält Solo-Missionen per `SET_MISSION_FLAG(TRUE)` still + Baseline-Restore, **250-m-Missions-Entity-Radius (S8.3*)** & 30-s-`SkyCam`-Missions-Einladung (`S9.5`) |
| **S8.1*, S8.4*, S8.7, S8.8 & S8.9 Save-Guard (`H10`), Cutscenes, Ziele & Solo-Zuschau-Kamera** ([story-coop.md](story-coop.md)) | `test-storycoop.py` (**ALL PASSED**) | `27334` (`--scenario storycoop`) | **`SC01–SC06`**: `H10` `FILE_ATTRIBUTE_READONLY`-Save-Guard + `story-save-guard.ini`-Crash-Recovery & `F9`-Staging; `S8.4*` `500 ms`-Cutscene-Freigabe & Begleiter-Hinweise; `S8.7` `fwAnimScene`-Lockstep / Kino-Blende + Skip-Abstimmung; `S8.8` bis zu 4 gelbe Missions-Blips, **F4 „Zum Missionsziel des Hosts fliegen“** & Checkpoint-Rückholung; `S8.9` flüssige 20-Hz-Zuschau-Kamera + jederzeit Freigang |
| **S8.6 & S8.10 Story-Dialoge, Untertitel, Handy-Anrufe & `SaveCheckpoint`** ([research/dialoge.md](research/dialoge.md)) | `test-dialogue.py` (**ALL PASSED**, LAN + 15 % Loss) | `27334` (`--scenario dialogue`, `story_save`) | **`DL01–DL05`**: Geskriptete Gespräche (`IS_SCRIPTED_SPEECH_PLAYING` / `_IS_ANY_CONVERSATION_PLAYING`) & Handy-Anrufe (`_GET_PLAYER_MOBILE_PHONE_MODE`) erscheinen mit `luzui`-Untertitel beim Gast; abgeschlossenes Host-Save (`_IS_AUTO_SAVE_PENDING` fallende Kante) sichert synchron `profile-<rolle>.json` beim Gast |
| **S9.2 & S9.3 Innenräume, RAGE-Portal-Tracker-Refresh & Nebenaktivitäten parallel** ([presence.md](presence.md)) | `test-presence.py` (**ALL PASSED**) | `27335` (`--scenario presence`) | **`PR01–PR06`**: Partner betritt Laden/Gebäude → Ziel-Interior wird per `GET_INTERIOR_AT_COORDS` + `PIN_INTERIOR_IN_MEMORY` vorgeladen & **Puppe bleibt hinter Türschwellen sichtbar** (`FORCE_ROOM_FOR_ENTITY` + `RETAIN_ENTITY_IN_INTERIOR` + `RESET_ENTITY_ALPHA`), `UNPIN_INTERIOR` beim Verlassen/`Einfg`; parallele Nebenaktivitäten stören sich nicht + optionale 30-s-`SkyCam`-Einladung & Ergebnis-Feed |
| **S9.4 & S10.1/3/4/5/8/8* Blip, Wegpunkt, 3D-Pings, Chat & Bildschirmrand-Kompasspfeile** ([comms.md](comms.md)) | `test-comms.py` (**ALL PASSED**, inkl. 3D-Ping unter 30 % Loss!) | `27330` (`--scenario chat`) | **`CM01–CM05 & CH06–CH12`**: F4 „Zu Partner fliegen“; durchgehender Nah-/Fern-Blip ohne Leak nach `Einfg`; geteilter Wegpunkt (`Marker` & `Übernehmen`); **`B`-Taste setzt 3D-Welt-/Entity-Ping** (Doppel-Tipp = roter Gefahren-Ping + Chime, heftet an S3.1-`NetId`); In-Game-Chat auf `Y`; Partner-HUD + **Bildschirmrand-Kompasspfeile** bei Off-Screen-Partner/-Ping |
| **S11.2 & S11.3 `SkyCam`-Wechselfilter, 3-Hop-Whoosh-Ton & Sanfte Alpha-/Fade-Übergänge** ([praesentation.md](praesentation.md)) | `coretest` (`presentation.inc` 8-Cue-Zyklus + `audit-natives.py` `0` Warnungen) | `27323` (`F4 → Sitzung → Präsentation testen`) | **`FX01–FX06`**: `SkyCam`-Flug zeigt D2D1-Farbkurve + Vignette + 3-Hop-Lichtimpulse & synthetisierten Whoosh-Ton (`0` Soundbank-Risiko); Puppe blendet bei Spawn/Fern-Rückkehr weich ein (`0 → 255` + `RESET_ENTITY_ALPHA`) und bei Trennung aus; Revive zeigt smaragdgoldenen Impuls, Checkpoint saubere `"LZTR"`-Schwarzblende mit Timeout-Schutz |
| **S13.1–S13.5 Discord Rich Presence, Live-Aktivitäten, Spieleinladungen & Kaltstart-Join** ([discord.md](discord.md)) | `test-discord.py` (**ALL PASSED**, ohne installiertes Discord!) + `discord.inc` (`15 s` Ping-Keepalive `OV-23` aktiv!) | `27337` (`fakepeer --scenario discord` + echtes Discord) | **`DC01–DC08`**: 1) Discord zeigt *Grand Theft Auto VI* mit Charakter-Badge (**Jason**/**Lucia**, wechselt bei `T`), GTA-VI-Artwork & Live-Aktivität (Sterne, Überfall, Fahrzeug, Story, Party `1/2` → `2/2`); 2) Grüne Discord-Chat-Spieleinladung (`+ → Zum Spielen einladen`) & *„Beitritt anfragen“* (F4-Annahme im Spiel!) verbinden den Mitspieler per `LZ-…` mit 1 Klick; 3) `HKCU`-Kaltstart-URI startet das Spiel & auto-joint; 4) `Einfg`-Reload räumt Presence & Thread ohne Hänger ab |
| **S12.4* Autonomer Begleiter-`fakepeer` (neuer Standardmodus fürs 1-PC-Testing)** (`core/src/companion.cpp`) | `test-companion.py` (**ALL PASSED**: `follow=1, s42(claim=1,ride=1,exit=1), s58_rev=1/1`) + `companion.inc` | `27320` (`fakepeer --listen --port 27320 --verbose` **ohne** `--scenario`!) | **Stufe-2-Alltagstest**: Steht `< 20 m` eigenständig mit S2.5-Augenkontakt; folgt ab `>= 20 m` der Boden-Brotkrumenspur um Ecken/Treppen bis `3,2 m`; steigt per echtem `S4.2` `SeatClaim/SeatGrant` als Beifahrer in dein Auto & per `SeatRelease` wieder mit aus; belebt dich bei `S5.8`-Niederschlag automatisch wieder |
| **S12.6* Automatische Desync-Selbstheilung** (`core/src/resync.cpp`) | `test-resync.py` (**ALL PASSED**: `G(auto=1,sum=1,ack=1,rem=2,healed=1)` unter 10 % Loss!) + `resync.inc` | `27320` (`--scenario resync` + F4 *„Welt neu abgleichen“*) | **`RS01–RS02`**: Nach 2 aufeinanderfolgenden `5 s`-`DESYNC`-Checks (oder F4-Knopf) heilt `Ev::Resync = 26` Wetter-, Rollen-, IPL- und Entity-Census-Drifts samt Waisen-Pruning ohne Sitzungsabbruch |
| **S12.8 & S12.9 Kontrollierter Rauchtest-Installer & 1-Klick-Verteilpaket** (`tools/install.ps1`, `tools/package.ps1`, `tools/dist/*.cmd`) | `dist\LuzLink-v0.17.0-win64.zip` (`2.681.081` B) + `-component-win64.zip` (`1.883.512` B) + `SHA256SUMS.txt` gebaut! | `Install-LuzLink.cmd` / `Update-LuzLink.cmd` / `Uninstall-LuzLink.cmd` | **`PK01–PK03`**: Doppelklick auf `Install-LuzLink.cmd` erkennt VODKA-Pfad & Spiel-Build `1.0.2.1`, installiert `LuzHook.dll` (`2.203.136` B) + `LuzLink.asi` (`4.305.408` B) + Manifest (`0.17.0`), legt Windows-Defender-Firewall-Regel (`UDP 27314–27340`, `Private,Public`) & `HKCU`-Discord-URI an; `Uninstall-LuzLink.cmd` entfernt alles rückstandsfrei |
| **S12.5* `FrameBudgetGovernor` & `OV-26b` (`LuzHook.dll` ohne `VirtualQuery`, `safe_ecs` `128`)** (`core/src/perf.cpp`, `plugin/shared.cpp`, `plugin/safe_ecs.h`, `..\luzhook\src\outfit.cpp`) | `coretest` (`7.809` Checks) + `LuzHook.dll` (`2.195.968` B) + `test-companion/traffic.py` grün | `27315` (`companion` im Stadtverkehr `24/24`, nach Spielneustart) | **`FIX26`**: `Leistung (Frame)` unter Volllast (`28/30` Entities) `< 1,0 ms` Ø / `< 2,5 ms` max; `F4 → Diagnose` zeigt Schnitt/Spitze je Phase (`shared/send/ctrl/draw/flush`) |
| **Live-Fixes `OV-27` (`S5.8`), `OV-24` (`S4.2`) & `OV-25` (`S10.1`)** (`companion.cpp`, `downed.cpp`, `vehicles.cpp`, `game.cpp`, `comms.cpp`, `build/fix_live`) | `coretest` (`7.809` Checks) + `test-companion/downed/vehicles/comms.py` **ALL PASSED** + `audit-natives` `453/453` (`0` Fehler) | `27315` / `27320` (`companion`, nach `install.ps1` + Spielneustart!) | **`FIX24–FIX27`**: 1) `OV-27` (`downSeq_++` & `BeingRevived`-Timeout): Partner belebt sauber bis zum Aufstehen ohne Softlock; 2) `OV-24` (`6000 ms` + Sitzcheck): Partner steigt zuverlässig ins Auto; 3) `OV-25` (`0x1857A152`): Partner-Blip dauerhaft auf Minimap & Weltkarte sichtbar |
| **S14.1–S14.5 + `S14/HUD` Ziel-Fokus-Interaktionen, nativer GXT-Hook & Null-Lag-Kopfschild** ([interaktionen.md](interaktionen.md), [research/interaktionen.md](research/interaktionen.md)) | `test-interaction.py` (**ALL PASSED**, LAN + 30 % Loss) + `interaction.inc` (`8.330` Checks) + `audit-natives --strict-abi` `478/478` (`0` ABI-Warnings) | `27338` (`--scenario interaction`) | **`IN14-01–IN14-06`**: Strenges `RMB`/`LT`-Anvisieren auf Partner-Ped ersetzt Vanille `TALK`/`TAUNT` flimmerfrei über gepinnte `1.0.2.1`-GXT-Hashes (`0xE1F742F4` / `0x5BFB936A`) + `600 ms` Speech-Silence + `UI_PROMPT_SET_STANDARD_MODE`, Null-Lag-`grcViewport`-Kopfschild (`CEntity+0x70`), Release-Notes in F4 & `Einfg`-Restore |
| **S15.1–S15.6 In-Game-Handy-App, `BuckMe Koop` & Cross-Save-Handelsbrücke** ([handy-bruecke.md](handy-bruecke.md), [research/handy.md](research/handy.md), [ysc-natives](research/ysc-natives-1.0.2.1.md)) | `test-phonetrade.py` (**ALL PASSED**, LAN + 30 % Loss) + `phonetrade` in `coretest` (`8.330` Checks) + `audit-natives --strict-abi` `478/478` + `6.797` YSC-RVAs | `27340` (`--scenario phonetrade`) | **`PT15-01–PT15-06`**: 2-Kachel-Handy-Dock (`LuzLink` + `LuzMenu`), violettes `BuckMe Koop`-Banner (`g_uiBindingRoots`), 3-Tab-Smartphone-App, kartenweites `BuckMe` (`$0`-Fallback), Bar-/Waffen+12-Aufsatz-/Munitions-Escrow (`0x5595784F`-Fäuste-Filter!), CRC32-Ledger & `1.0.2.1`-ABI-Fixes |
| **S16.1–S16.5 Karten-UI, Unabhängige Dual-Wegpunkte & Klickbare Pause-Karte** ([karte-ui.md](karte-ui.md), [research/karte-ui.md](research/karte-ui.md)) | `test-mapui.py` & `test-comms.py` (`build`, **ALL PASSED**, LAN + 30 % Loss) + `mapui.inc` (`8.330` Checks) + `audit-natives --strict-abi` `478/478` | `27339` (`--scenario mapui`) | **`UI16-01–UI16-07` & `F15`**: Getrennte Wegpunkte ohne Überschreiben; verlustfreie Beifahrer-Minimap-Route + Navi-Pille; `g_pauseMap @ 0x74FC260` + `MapUiProbe`-Baseline-Guard + HUD-Ausblendung (`+0x490`) + `blip_style_buddy` (`0x811F9939`) mit Partnernamen + Hover-Infokarte (`+0x4BC`/`+0x430`) + 1-Klick (`FollowPartner` / Ziel übernehmen) |
| **Vorab-Checkliste (`Preflight`, Speicher-Hinweis, Wechsel-Gate & 2-stufiges Unlock)** (`core/src/preflight.cpp`, `plugin/preflight.cpp`) | `coretest` (`8.330` Checks inkl. `preflight.inc`) + `build/Release` (`LuzLink.asi` `4.282.368` B) + `audit-natives --strict-abi` `478/478` | `27320` (`--scenario companion`) | **`PF01`**: Zeigt beim ersten *Hosten/Beitreten* Speicher-Hinweis, Schnellspeicher-/Backup-Knopf, `H10` & `_IS_OTHER_PROTAGONIST_AVAILABLE`-Status; optional 2-stufiges Experimentelles Unlock (T32-Bypass / SEH-Switch-Flag `[[image+0xA94B7A8]+0x13C]` mit `Einfg`-Restore) + Partner-`coopFlags` in F4 |

---

## 5. Ausbaustufen (Fahrplan ab `2026-12-13`)

> **Eiserne Reihenfolge:** **Phase 0 (Härtung) → Phase A (Rauchtest & Abnahme) → Phase B (1-Klick-Paket) → Phase C (Erster echter 2-PC-Abend) → Phase D (Story zu zweit) → Phase E (Eigenes Leben & Reife).** Vor Abschluss von Phase 0 + A wird keine neue Gameplay-Säule begonnen!

### Phase 0: „Kugelsicher & unter 1 Millisekunde“ *(JETZT — S12.10)*
- **Fertig, wenn:**
  1. Alle ~348 genutzten Natives (insb. die 73 unter `"corroborated"`) per Disassembly gegen fehlende NULL-Checks & `[0x0AAD44E0]`-Spinlock-Leaks abgesichert und in [research/natives-pruefung.md](research/natives-pruefung.md) dokumentiert sind.
  2. `10×` `Einfg`-Hot-Reload hintereinander während offener F4-Karte, Chat & laufender `fakepeer`-Sitzung **null Crashes** (`OV-15`) und **null Port-/Blip-Leaks** erzeugt.
  3. `Ghost::tick()` im 15-Minuten-Lauf in Vice City mit aktivem S3.3-Verkehr im Schnitt **`< 1,0 ms`** und `p99 < 2,5 ms` bleibt (`0` `draw=250 ms` oder `shared_.tick=40 ms` Stotterer, `OV-16`), plus `OV-02` (3-Stufen-`VelocityBlend`).

### Phase A: „Was gebaut ist, hält im Spiel“ *(Fix-Aufgabe `OV-24..OV-27` + `S12.9` + §4.2 Abnahme)*
- **Fertig, wenn:** Die Live-Fixes **`OV-24`** (Auto-Einstieg nach Türöffnen), **`OV-25`** (sichtbarer Minimap-/Karten-Blip), **`OV-26`** (`Leistung (Frame) < 1,0 ms` auch bei 24/24 S3.3-Verkehr, ohne `VirtualQuery` in `LuzHook.dll`) und **`OV-27`** (kein `BeingRevived`-Softlock mehr!) installiert sind, ein 30-Minuten-Dauerlauf mit `fakepeer` ohne `FAULT` und `PROF slow tick` durchgeht und die Testblöcke 1–3 aus **§4.2** abgehakt sind.

### Phase B: „Zusammenkommen wie in einem richtigen Spiel“ *(S12.8 + S13 Discord-Einladungen & Join + S1.10 Live-Abnahme)*
- **Fertig, wenn:** Ein Mitspieler ohne Vorwissen ein einziges ZIP entpackt, `Install-LuzLink.cmd` doppelklickt (inkl. automatischer Windows-Firewall-UDP-Regel, Build-Check & `discord-<appid>://`-Registrierung), in Discord live **Grand Theft Auto VI — Koop** mit Charakter-Badge (**Jason**/**Lucia**), GTA-VI-Grafik & Live-Aktivität sieht und **direkt über den grünen „Beitreten“-Button einer Discord-Spieleinladung** (oder *„Beitritt anfragen“* mit In-Game-Annahme beim Host, selbst aus geschlossenem Spiel heraus!) in unter 3 Minuten neben dem Host landet.

### Phase C: „Der erste echte 2-PC-Abend“ *(`T42`)*
- **Fertig, wenn:** Zwei echte Menschen an zwei PCs 30 Minuten frei durch Vice City ziehen (laufen, fahren, Beifahrer-Drive-by, NPC-Auto klauen, Schießerei + gemeinsame Polizei-Flucht, Figuren tauschen, Chat & Wegpunkt) — ohne Absturz, ohne Ruckler und mit sauberem Netz-Log. Die Top-3-Funde des Abends werden direkt poliert.

### Phase D: „Story zu zweit“ *(unser Alleinstellungsmerkmal — S8)*
- **Fertig, wenn:** Eine komplette Story-Mission zu zweit durchgespielt wird: `S12.1*` harte Gast-Autosave-Sperre → `S8.1` Host-Spielstandstransfer → `S8.2/S8.8` Missionsstart, Ziele & *„Zum Missionsziel des Hosts fliegen“* → `S8.4*` echte zweite Hauptfigur mit sauberer Cutscene-Freigabe → `S8.6` Dialoge → `S8.7` synchrones `fwAnimScene`-Abspielen → `S8.5` Story-Switch-Abfang.

### Phase E: „Eigenes Leben und Reife“
- **Säule 14 (`S14.1–S14.5`)** Native Ziel-Fokus-Interaktionen im `LT`-Menü ([interaktionen.md](interaktionen.md)), **Säule 15 (`S15.1–S15.6`)** In-Game-Handy, `BuckMe`-Erweiterung & Cross-Save-Handelsbrücke ([handy-bruecke.md](handy-bruecke.md), `F16`; Ablauf: Phase-1-Tiefenanalyse → Zwischenstand → `/grill-me` → `/goal`), **Säule 16 (`S16.1–S16.5`) Karten-UI, Unabhängige Wegpunkte & Interaktiver Partner-Dot ([karte-ui.md](karte-ui.md), `F15`)**, eigene Discord-Artwork-Assets im Developer Portal (`S13.2*`), optionales Live-Tracing eines VI-PostFX-StackHash (`S11.2*` `F1`) & `S12.6*` automatische Desync-Heilung.

### Bewusst nicht
- **Kein eigener In-Game-Sprachchat** (ehemals `S10.6` komplett entfernt — für Sprache nutzen Spieler Discord, nahtlos begleitet durch **S13 Discord Rich Presence & Live-Aktivitäten**).
- Mehr als 2 Spieler, öffentliche Server-Browser, Kick/Bann, Party-Minispiele oder Trainer-Cheats im Koop ([vergleich-menyoo.md](vergleich-menyoo.md) §6).

---

## 6. Offene Forschungsfragen (nur ungelöste / teilgelöste)

> Vollständig gelöste Fragen (`F4` Outfit-/Fahrzeug-Mod-Kits, `F6` Vor-`Wasted`-Clamp & `_RESET_TIME_SCALE_EFFECTS` in [research/niederschlag.md](research/niederschlag.md), `F13` alte Dichte-Caps, sowie **`UI_PROMPT`- & `INTERACTION_ACTION`-Disassembly** in [research/interaktionen.md](research/interaktionen.md)) sind in [research/](research/) archiviert.

| # | Frage | Für | Stand / Nächster Schritt |
|---|---|---|---|
| **F1** | Welcher PostFX- & Sound-Hash läuft beim Figurenwechsel? | S11.2 | **Offen (`T62`):** Argument-Trace auf `_PLAY_ANIMPOSTFX_STACKHASH` + Audio-Natives beim Wechsel |
| **F2** | Was passiert beim Laden eines Spielstands, der während aktiver S2.1-Umwandlung gespeichert wurde? | S2.1 | **Fast gelöst:** In `T91` mit aktivem Backup gegenprüfen |
| **F3** | Wie laufen Kassen-Leerung & Kassierer-Bedrohung im Skript ab? | S6.1 | **Offline gelöst ([research/ueberfaelle.md](research/ueberfaelle.md)):** `_GET_LEFTOVER_LOOT_CASH_AMOUNT` / `_IS_PED_INTIMIDATED` / `currency_cash`-Delta gebaut; Live-Sichtprüfung im Laden offen |
| **F7** | Ist `currency_cash` (`0x7C407083`) pro Hauptfigur getrennt oder geteilt, und warum hakte `setStoryCash`? | S7.1 | **Offline gelöst ([research/laeden.md](research/laeden.md)):** 16-Byte-`Entity`-Push-Bug in `LuzHook` `cash.cpp::callCount()` gefunden & gefixt + `_SET_ITEM_COUNT_FOR_PED` als Fehl-Alias (`_SET_INTERACTION_ITEM_FOR_PED`) entlarvt; Live-Prüfung nach `LuzHook.dll`-Rebuild offen |
| **F8** | Funktionieren Shop-/Werkstatt-Skripte mit umgewandelter S2.1-Gastfigur + S7.7-Inventar? | S7.2, S7.7 | **Offen:** Nach `T86` Kleider-/Waffenladen & Werkstatt als Gast-Lucia betreten |
| **F9** | Lässt sich ein übertragener Host-Spielstand live ohne Neustart laden? | S8.1 | **Halb gelöst:** Datei-Backup/Austausch in `LuzHook` fertig; 58 `SAVE`-Natives auf Live-Load prüfen |
| **F10** | Welche konkreten `fwAnimScene`-Hashes & Parameter starten die Story-Missionen? | S8.2, S8.7 | **Architektur durch Menyoo-Teardown gelöst:** Im Spiel `ANIM_SCENE`-Trace bei Missionsstart mitschneiden |
| **F11** | Welche `TASK`-Aufrufe gibt eine Mission an `VI_GET_SECONDARY_PLAYER_PED`? | S8.4* | **Offen:** Native-Trace auf das Handle der zweiten Hauptfigur während einer Mission |
| **F12** | Lässt sich `_START_PLAYER_HANDOFF_SWITCH` im Koop sauber abfangen? | S8.5 | **Offen:** Trace der 19 `PLAYER_SWITCH`-Natives bei erzwungenem Missionswechsel |
| **F13** | Welche konkreten `INPUT_*`-Control-Hashes (`0x0AB77B90`) & GXT-TextLabels (`0x03756DB0`) akzeptiert `_UI_PROMPT_*` live im `LT`-Menü? | **S14.1** | **Disassembly erledigt ([research/interaktionen.md](research/interaktionen.md)):** Live-Dump der `INPUT_*`-Tabelle `0x0AB77B90` + Test ob eigene GXT-Einträge in `LuzHook` oder `luzui`-Anchor besser wirken |
| **F14** | Welche Blip-Styles in `[0x999AA00]` + `SET_BLIP_SPRITE` + Farbhäuser sind auf Minimap **und** Weltkarte zuverlässig sichtbar? | **`OV-25` / S10.1** | **Ursache im Disassembly geklärt:** Style `1u` fällt bei `0x02A57640` durch → `0x1857A152` (`blip_style_objective`) + `SET_BLIP_SPRITE` / `Scale` & `_BLIP_OVERRIDE_COLOUR` live prüfen |
| **F15** | Welche exakten State-Hashes in `g_pauseMap + 0x490` und Hover-Handles in `+0x4BC` meldet GTA VI `1.0.2.1` beim Öffnen & Überfahren der nativen Pause-Karte? | **S16.3 / S16.4** | **Disassembly erledigt ([research/karte-ui.md](research/karte-ui.md)):** Einmaligen Laufzeit-Trace (`[mapui] diag_probe=1`) bei geöffneter Karte + Hover über Partner-Blip fahren & gegen `F4`-Fallback absichern |
| **F16** | Wie lässt sich GTA VIs In-Game-Handy (`Scaleform` / `fwui` / `RPF9` / `DATABINDING`) erweitern: brandneue frei designte App, direkte Überweisung in `BuckMe` und/oder `LuzLink`/`LuzMenu` als Handy-App? | **S15 (Phase 1)** | **Voranalyse erstellt ([research/handy.md](research/handy.md)):** Phase-1-Tiefenanalyse über alle 4 Wege (GFx-Injection, RPF9/Loose, `DATABINDING`/`UIEVENTS`, Hybrid-`luzui`) inkl. Konten-Trennung (`pocket 0x7B78A969` vs. `bank 0x33D93B8C`) & Waffen-Escrow → **Zwischenstand → `/grill-me` → `/goal`** |

---

## 7. Risiken & Arbeitsregeln

| Hauptrisiko | Gegenmaßnahme |
|---|---|
| **Native-Fault leakt globalen Spinlock `[0x0AAD44E0]` → Freeze & Watchdog-Crash nach `30,8 s`** | **Phase 0 (`S12.10`):** Vollständiger Disassembly-Audit aller genutzten Natives (`OV-17`), striktes Verbot ungesicherter `medium/low/estimate`-Natives im Tick ([richtlinien.md](richtlinien.md) §4). |
| **Frame-Time-Spitzen (`29..251 ms`) durch Fiber-Yields unter Lock & gebündelte Scans** | **Phase 0 (`OV-16`):** Asynchrones `REQUEST_MODEL`-Vorwärmen ohne Yield, `LocalFrameCache`, `O(1)`-Handle-Map und harte Zeitscheiben-Budgets (`< 1,0 ms` Ø). |
| **Hot-Reload (`Einfg`) crasht durch noch lebende Alt-Threads (`LuzLink.asi+0x310E`)** | **Phase 0 (`OV-15`):** Sofortiges Unregister/Socket-Close in `onScriptGone` + immutable `std::shared_ptr<const View>`-Übergabe an `luzui`. |
| **Abnahme-Stau (viel gebaut, wenig im Spiel abgehakt)** | **Phase A (`S12.9`):** Kontrollierter Einzel-Installer mit 30-s-Rauchtest; Abarbeiten von **§4.2** Block 1–3 vor jedem neuen Feature. |
| **Firewall / NAT verhindert den ersten 2-PC-Abend** | **S1.10** (`LZ-…`-Code, UPnP/NAT-PMP, Hole-Punch, E2E-Relay) + **S12.8** (automatische UDP-Firewall-Regel im 1-Klick-Installer) + Tailscale als Fallback. |
| **Spielstand-Schaden bei Figuren-/Story-Tests** | Automatisches Start- & `before-luzlink-body`-Backup aktiv; Gast-Koop-Profil (`S7.1`) + harte Gast-Autosave-Sperre (`S12.1*`) vor `S8.1`. |

**Verbindliche Arbeitsweise für alle Agenten:**
1. Vor der ersten Zeile Code [richtlinien.md](richtlinien.md) und [öffentlicher Prüfstand](release-checks.md) lesen.
2. Isoliert in `build/<aufgabe>` (für Phase 0: `build/hardening`) bauen und alle `coretest`- + `tools/test-*.py`-Suiten grün fahren.
3. Niemals unkoordiniert ins laufende Spiel installieren — Installation & Reload laufen ausschließlich kontrolliert mit Rauchtest (`S12.9`).
