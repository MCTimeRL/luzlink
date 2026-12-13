# LuzLink 0.16.2 · Prüfstand vom 13. Dezember 2026

[Installation](../README.de.md) · [Testablauf](live-tests.md) · [Probleme melden](https://github.com/acuteflower/luzlink/issues/new/choose)

| Geprüft | Ergebnis |
|---|---|
| Windows x64, Release-Build mit Visual Studio 2022 | Plugin (`4.295.168` B `build/`), `fakepeer.exe` (`1.173.504` B), `LuzHook.dll` (`2.203.136` B, `selftest`/`reloadtest`/`luz/coretest` `PASS`) und Manifest (`18` Seiten, `436` `i18n.de`-Keys) geprüft, **`8.344` Core-Prüfungen bestanden (`0 failed`)**, `audit-natives.py --strict-abi` **`478` Hashes (`82` Dateien, `1.449` Call-Sites, `0` Warnungen)** |
| Verbindung, Resync, Kommunikation, Interaktionen, Karten-UI, Story-Koop (`S8`), Handy-Handel (`S15`) und Discord | Alle **`34 / 34`** lokalen 2-Prozess-UDP-Testsuiten (`tools/test-*.py`, inkl. `test-storycoop.py`, `test-story.py`, `test-damage.py`, `test-phonetrade.py` & `test-presence.py`) **in einem einzigen Sammel-Durchlauf `ALL PASSED` (`0 failed`)** |
| Partner- und Komponenten-ZIP | `LuzLink.asi` (`4.295.168` B, SHA-256 `5d1d7b19…`) in `LuzLink-v0.16.2-win64.zip` (`2.673.939` B) und `LuzLink-v0.16.2-component-win64.zip` (`1.878.811` B) paketiert. Das Partnerpaket enthält die aktualisierte `LuzHook.dll` (`2.203.136` B, inkl. S15-Split-Cash/`fwui` & `textOverride*`) |
| Downloads | `dist/SHA256SUMS.txt` erzeugt und mit den GitHub-Release-Assets `v0.16.2` abgeglichen |

## Was noch offen ist

Die Tests auf einem Rechner erfassen weder die gesamte Kampagne noch reale Routerkombinationen. **Die S8-Story-Koop-Härtung (`computeFlowDigestFromOutput`, `getSavesPath`/`getSaveBackups`-Save-Restore, `Preflight` unter `mods\Luz\saves`, `> 120 m & > 160 m/s` Checkpoint-Schutz, Solo-Protagonist- & Blip-Guard)**, **`S14` Null-Flacker-Prompts (`TALK`/`TAUNT`)**, **`S15` In-Game-Handy-App / `BuckMe Koop` / Escrow**, **`OV-24..OV-27`** und **Säule 16 (`S16`)** sind in **`0.16.2`** (`build/`: `8.344` Core-Checks, `478` Hashes `0` Warnungen, `34/34` UDP-Suiten `ALL PASSED`, `dist\LuzLink-v0.16.2-win64.zip` `2.673.939` B + `-component-win64.zip` `1.878.811` B) komplett gebaut. Für den Live-Test auf dem PC vorher `Update-LuzLink.cmd` bzw. `tools\install.ps1 -BuildDir build` bei geschlossenem Spiel/Begleiter ausführen (`mods\LuzHook.dll` -> `2.203.136` B, `mods\Luz\LuzLink.asi` -> `4.295.168` B, `mods\Luz\LuzLink\fakepeer.exe` -> `1.173.504` B), danach **`PT15-01..06`**, **`FIX24–FIX27`**, **`IN14-01..06`**, **`UI16-01..07`**, **`SC01–SC06`** und **`PF01`** live prüfen:
- **Revive-Softlock (`OV-27` · im Code behoben ◐):** `CompanionBrain` zählt jetzt `downSeq_++` statt `peerDownedSeq_` doppelt zu senden; `DownedSync` hat `BeingRevived`-Timeout + Notfall-Aufgeben.
- **Auto-Einstieg (`OV-24` · im Code behoben ◐):** `6000 ms`-Boarding-Fenster + echte `IS_PED_IN_ANY_VEHICLE`-Prüfung nach Warp sowie Sitzüberwachung.
- **Partner-Blip (`OV-25` · im Code behoben ◐):** Umstellung auf `0x1857A152` (`blip_style_objective`) + `_BLIP_SET_STYLE` / `SET_BLIP_SCALE`.
- **Frame-Zeit im Verkehr (`OV-26a/b` · im Code behoben ◐):** `FrameBudgetGovernor` in `LuzLink`, `safe_ecs`-Cache `128`, `VirtualQuery`-Entfernung in `LuzHook.dll` (`2.203.136` B; im 10-Min-Lokaltest bereits `0` `PROF slow tick`).

Danach für den nächsten Test zwei getrennte PCs mit identischem Build und gesicherten Spielständen verwenden. Verbindung, gemeinsame Fahrt, Rollenwechsel, erneuten Beitritt und einen Missionscheckpoint getrennt protokollieren. Nach dem Neustart beide lokalen Spielstände prüfen.

Bei Abweichungen bitte die erste unterschiedliche Beobachtung beider Spieler, Versionen und Verbindungsart melden. IP-Adressen, Einladungscodes, unveränderte Logs und Speicherstände privat halten.
