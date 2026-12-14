# LuzLink 0.19.2 · Prüfstand vom 14. Dezember 2026

[Installation](../README.de.md) · [Testablauf](live-tests.md) · [Probleme melden](https://github.com/acuteflower/luzlink/issues/new/choose)

| Geprüft | Ergebnis |
|---|---|
| Windows x64, Release-Build mit Visual Studio 2022 | Plugin (`4.634.624` B `build/`), `coretest.exe` (`2.400.256` B), `fakepeer.exe` (`1.254.400` B), `LuzHook.dll` (`2.242.048` B, `9/9` `luzhook\tools\test.ps1` `all passed`) und Manifest (`18` Seiten, `448` `i18n.de`-Keys, `0` fehlend) geprüft, **`12.290` Core-Prüfungen bestanden (`0 failed`)**, `audit-natives.py --strict-abi` **`500 / 500` YSC-bestätigte Hashes (`84` Dateien, `1.578` Call-Sites + `521` `nativeExists`, `0` Warnungen)** |
| Verbindung, Räume/Freunde (`S1.11`), `EntitySync` 512 & Kampf, Wanted (`OV-28`), Begleiter/Fahrzeuge (`OV-29`), Resync, Kommunikation, Interaktionen (`S14 V2`), Karten-UI, Story-Koop (`S8`), Handy-Handel (`S15`) und Discord | Alle **`35 / 35`** lokalen 2-Prozess-UDP-Testsuiten (`tools/test-*.py`) **in einem einzigen Sammel-Durchlauf `ALL PASSED` (`0 failed`)** |
| Partner- und Komponenten-ZIP | `LuzLink.asi` (`4.634.624` B) in `LuzLink-v0.19.2-win64.zip` und `LuzLink-v0.19.2-component-win64.zip` paketiert (`tools/package.ps1 -Version 0.19.2 -BuildDir build`). Enthält `Install-LuzLink.cmd`, `Update-LuzLink.cmd` (`v0.19.2`) und die geprüfte `LuzHook.dll` (`2.242.048` B) |
| Downloads | `dist/SHA256SUMS.txt` erzeugt und mit den GitHub-Release-Assets `v0.19.2` abgeglichen |

## Was noch offen ist

Die Tests auf einem Rechner erfassen weder die gesamte Kampagne noch reale Routerkombinationen. **`0.19.2`** (`build/`: `12.290` Core-Checks, **`500 / 500` YSC-Natives `0` Warnungen**, `35/35` UDP-Suiten `ALL PASSED`) behebt auf Basis von `0.19.1` nun zusätzlich die Live-Befunde **`OV-28`** (3,1-s-Wanted-Ping-Pong in `fakepeer` + `WantedSync`, Singular `1 Stern`) und **`OV-29`** (`CompanionBrain` + `Puppet::apply` Einstiegs-/Sitz-Fallback, Kollisionsschutz & UI-Position). **Protokollkompatibel zu `0.19.x` — beide PCs inkl. `LuzHook.dll` (`2.242.048` B) auf `0.19.2` aktualisieren!** Für den Live-Test vorher bei geschlossenem Spiel `Install-LuzLink.cmd` bzw. `Update-LuzLink.cmd` ausführen (`mods\LuzHook.dll` -> `2.242.048` B, `mods\Luz\LuzLink.asi` -> `4.634.624` B, `mods\Luz\LuzLink\fakepeer.exe` -> `1.254.400` B), danach **`FIX28`**, **`R1–R12`**, **`LT1`**, **`PT15-01..06`**, **`FIX24–FIX27`**, **`IN14-01..06`**, **`UI16-01..07`**, **`SC01–SC06`** und **`PF01`** live prüfen:
- **Revive-Softlock (`OV-27` · im Code behoben ◐):** `CompanionBrain` zählt jetzt `downSeq_++` statt `peerDownedSeq_` doppelt zu senden; `DownedSync` hat `BeingRevived`-Timeout + Notfall-Aufgeben.
- **Auto-Einstieg (`OV-24` + `OV-29` · in `0.19.2` nachgehärtet ◐):** Schnellerer Einstieg (`3,0`), Warp-Auslösung bei Abfahrt/Distanz, Tür-Vorpositionierung + Ausweichsitz-Scan, Kollisions-Schutz & UI-Position erst im Auto (`FIX24` Nachtest).
- **Wanted-Ping-Pong (`OV-28` · in `0.19.2` behoben ◐):** `fakepeer`-Companion-Koordinaten/-Fahrzeugstatus + `WantedSync`-Cooldown & Singular `"1 Stern"` (`FIX28` Nachtest).
- **Partner-Blip (`OV-25` · im Code behoben ◐):** Umstellung auf `0x1857A152` (`blip_style_objective`) + `_BLIP_SET_STYLE` / `SET_BLIP_SCALE`.
- **Frame-Zeit im Verkehr (`OV-26a/b` · im Code behoben ◐):** `FrameBudgetGovernor` in `LuzLink`, `safe_ecs`-Cache `128`, `VirtualQuery`-Entfernung in `LuzHook.dll` (`2.203.136` B; im 10-Min-Lokaltest bereits `0` `PROF slow tick`).

Danach für den nächsten Test zwei getrennte PCs mit identischem Build und gesicherten Spielständen verwenden. Verbindung, gemeinsame Fahrt, Rollenwechsel, erneuten Beitritt und einen Missionscheckpoint getrennt protokollieren. Nach dem Neustart beide lokalen Spielstände prüfen.

Bei Abweichungen bitte die erste unterschiedliche Beobachtung beider Spieler, Versionen und Verbindungsart melden. IP-Adressen, Einladungscodes, unveränderte Logs und Speicherstände privat halten.
