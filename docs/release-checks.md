# LuzLink 0.16.0 · Prüfstand vom 13. Dezember 2026

[Installation](../README.de.md) · [Testablauf](live-tests.md) · [Probleme melden](https://github.com/acuteflower/luzlink/issues/new/choose)

| Geprüft | Ergebnis |
|---|---|
| Windows x64, Release-Build mit Visual Studio 2022 | Plugin (`4.280.832` B `build/`), `fakepeer.exe` (`1.174.016` B), `LuzHook.dll` (`2.203.136` B, `selftest`/`reloadtest`/`luz/coretest` `PASS`) und Manifest (`18` Seiten, `436` `i18n.de`-Keys) geprüft, **`8.330` Core-Prüfungen bestanden (`0 failed`)**, `audit-natives.py --strict-abi` **`474` Hashes (`82` Dateien, `0` Warnungen)** |
| Verbindung, Resync, Kommunikation, Interaktionen, Karten-UI, Handy-Handel (`S15`) und Discord | Alle **`34`** lokalen 2-Prozess-UDP-Testsuiten (`tools/test-*.py`, inkl. `test-phonetrade.py`) verifiziert (Erstlauf `33/34` mit einmaligem Timing-Rennen in `test-damage.py`, unmittelbarer Nachlauf `test-damage.py` `ALL PASSED`) |
| Partner- und Komponenten-ZIP | `LuzLink.asi` (`4.280.832` B, SHA-256 `318a3da3…`) in `LuzLink-v0.16.0-win64.zip` (`2.665.348` B) und `LuzLink-v0.16.0-component-win64.zip` (`1.872.783` B) paketiert. Das Partnerpaket enthält die aktualisierte `LuzHook.dll` (`2.203.136` B, inkl. S15-Split-Cash/`fwui` & `textOverride*`) |
| Downloads | `dist/SHA256SUMS.txt` erzeugt und mit den GitHub-Release-Assets `v0.16.0` abgeglichen |

## Was noch offen ist

Die Tests auf einem Rechner erfassen weder die gesamte Kampagne noch reale Routerkombinationen. **Säule 15 (`S15` In-Game-Handy-App, `BuckMe Koop`, Cross-Save-Konto-/Bar-/Waffen+12-Aufsatz-/Munitions-Escrow & `LuzMenu`-Kachel)**, die vier Live-Fixes (**`OV-24..OV-27`**), **Vorab-Checkliste (`Preflight`)**, **Säule 16 (`S16`)** und **`S14` + `S14/HUD`** sind in **`0.16.0`** (`build/`: `8.330` Core-Checks, `474` Hashes `0` Warnungen, `34` UDP-Suiten geprüft, `dist\LuzLink-v0.16.0-win64.zip` `2.663.909` B + `-component-win64.zip` `1.872.783` B) komplett gebaut und veröffentlicht. Für den Live-Nachtest auf dem PC bitte vorher `Update-LuzLink.cmd` bzw. `tools\install.ps1 -BuildDir build` bei geschlossenem Spiel/Begleiter ausführen (`mods\LuzHook.dll` -> `2.203.136` B, `mods\Luz\LuzLink.asi` -> `4.280.832` B, `mods\Luz\LuzLink\fakepeer.exe` -> `1.174.016` B), danach **`PT15-01..06`**, **`FIX24–FIX27`**, **`IN14-01..06`**, **`UI16-01..07`** und **`PF01`** live prüfen:
- **Revive-Softlock (`OV-27` · im Code behoben ◐):** `CompanionBrain` zählt jetzt `downSeq_++` statt `peerDownedSeq_` doppelt zu senden; `DownedSync` hat `BeingRevived`-Timeout + Notfall-Aufgeben.
- **Auto-Einstieg (`OV-24` · im Code behoben ◐):** `6000 ms`-Boarding-Fenster + echte `IS_PED_IN_ANY_VEHICLE`-Prüfung nach Warp sowie Sitzüberwachung.
- **Partner-Blip (`OV-25` · im Code behoben ◐):** Umstellung auf `0x1857A152` (`blip_style_objective`) + `_BLIP_SET_STYLE` / `SET_BLIP_SCALE`.
- **Frame-Zeit im Verkehr (`OV-26a/b` · im Code behoben ◐):** `FrameBudgetGovernor` in `LuzLink`, `safe_ecs`-Cache `128`, `VirtualQuery`-Entfernung in `LuzHook.dll` (`2.203.136` B; im 10-Min-Lokaltest bereits `0` `PROF slow tick`).

Danach für den nächsten Test zwei getrennte PCs mit identischem Build und gesicherten Spielständen verwenden. Verbindung, gemeinsame Fahrt, Rollenwechsel, erneuten Beitritt und einen Missionscheckpoint getrennt protokollieren. Nach dem Neustart beide lokalen Spielstände prüfen.

Bei Abweichungen bitte die erste unterschiedliche Beobachtung beider Spieler, Versionen und Verbindungsart melden. IP-Adressen, Einladungscodes, unveränderte Logs und Speicherstände privat halten.
