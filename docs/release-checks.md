# LuzLink 0.18.1 · Prüfstand vom 14. Dezember 2026

[Installation](../README.de.md) · [Testablauf](live-tests.md) · [Probleme melden](https://github.com/acuteflower/luzlink/issues/new/choose)

| Geprüft | Ergebnis |
|---|---|
| Windows x64, Release-Build mit Visual Studio 2022 | Plugin (`4.386.816` B `build/`), `fakepeer.exe` (`1.180.160` B), `LuzHook.dll` (`2.229.760` B, `selftest`/`reloadtest`/`luz/coretest` `PASS`) und Manifest (`18` Seiten, `436` `i18n.de`-Keys) geprüft, **`8.394` Core-Prüfungen bestanden (`0 failed`)**, `audit-natives.py --strict-abi` **`499 / 499` YSC-bestätigte Hashes (`83` Dateien, `1.533` Call-Sites + `507` `nativeExists`, `0` Warnungen)** |
| Verbindung, Resync, Kommunikation, Interaktionen, Karten-UI, Story-Koop (`S8`), Handy-Handel (`S15`) und Discord | Alle **`34 / 34`** lokalen 2-Prozess-UDP-Testsuiten (`tools/test-*.py`, inkl. `test-appearance.py`, `test-gestures.py`, `test-dialogue.py`, `test-s28s8.py`, `test-storycoop.py`, `test-worldstate.py`, `test-vehowner.py` & `test-phonetrade.py`) **in einem einzigen Sammel-Durchlauf `ALL PASSED` (`0 failed`)** |
| Partner- und Komponenten-ZIP | `LuzLink.asi` (`4.386.816` B, SHA-256 `119f05abefe28192…`) in `LuzLink-v0.18.1-win64.zip` (`2.738.036` B) und `LuzLink-v0.18.1-component-win64.zip` (`1.925.221` B) paketiert. Enthält `Install-LuzLink.cmd`, `Update-LuzLink.cmd` (`v0.18.1`) und die aktualisierte `LuzHook.dll` (`2.229.760` B) |
| Downloads | `dist/SHA256SUMS.txt` erzeugt und mit den GitHub-Release-Assets `v0.18.1` abgeglichen |

## Was noch offen ist

Die Tests auf einem Rechner erfassen weder die gesamte Kampagne noch reale Routerkombinationen. In **`0.18.1`** (`build/`: `8.394` Core-Checks, **`499 / 499` YSC-Natives `0` Warnungen**, `34/34` UDP-Suiten `ALL PASSED`, `dist\LuzLink-v0.18.1-win64.zip` `2.738.036` B + `-component-win64.zip` `1.925.221` B) stecken zusätzlich zu allen **`0.18.0`-Paritätskorrekturen** nun **Multi-Tick-`AsyncSpawn`/`AsyncGive` (`beginGiveWeapon`) über `Puppet`, `Body`, `Gunplay`, `PhoneTrade`, `Shops`/`VehOwner`, `WorldProps` & `SharedWorld`**, **`LuzHook`-Geister-Cleanup (`pollSpawn(0, nullptr)` + Full-Table-/Type-Scan-Fix)** und der **`LT1` `stress`-Lasttest** (`fakepeer --scenario stress`). **Protokollkompatibel zu `0.18.x` — beide PCs inkl. `LuzHook.dll` auf `0.18.1` bringen!** Für den Live-Test auf beiden PCs vorher bei geschlossenem Spiel `Install-LuzLink.cmd` bzw. `Update-LuzLink.cmd` ausführen (`mods\LuzHook.dll` -> `2.229.760` B, `mods\Luz\LuzLink.asi` -> `4.386.816` B, `mods\Luz\LuzLink\fakepeer.exe` -> `1.180.160` B), danach `LT1`, die Paritätspunkte sowie **`PT15-01..06`**, **`FIX24–FIX27`**, **`IN14-01..06`**, **`UI16-01..07`**, **`SC01–SC06`** und **`PF01`** live prüfen:
- **Revive-Softlock (`OV-27` · im Code behoben ◐):** `CompanionBrain` zählt jetzt `downSeq_++` statt `peerDownedSeq_` doppelt zu senden; `DownedSync` hat `BeingRevived`-Timeout + Notfall-Aufgeben.
- **Auto-Einstieg (`OV-24` · im Code behoben ◐):** `6000 ms`-Boarding-Fenster + echte `IS_PED_IN_ANY_VEHICLE`-Prüfung nach Warp sowie Sitzüberwachung.
- **Partner-Blip (`OV-25` · im Code behoben ◐):** Umstellung auf `0x1857A152` (`blip_style_objective`) + `_BLIP_SET_STYLE` / `SET_BLIP_SCALE`.
- **Frame-Zeit im Verkehr (`OV-26a/b` · im Code behoben ◐):** `FrameBudgetGovernor` in `LuzLink`, `safe_ecs`-Cache `128`, `VirtualQuery`-Entfernung in `LuzHook.dll` (`2.203.136` B; im 10-Min-Lokaltest bereits `0` `PROF slow tick`).

Danach für den nächsten Test zwei getrennte PCs mit identischem Build und gesicherten Spielständen verwenden. Verbindung, gemeinsame Fahrt, Rollenwechsel, erneuten Beitritt und einen Missionscheckpoint getrennt protokollieren. Nach dem Neustart beide lokalen Spielstände prüfen.

Bei Abweichungen bitte die erste unterschiedliche Beobachtung beider Spieler, Versionen und Verbindungsart melden. IP-Adressen, Einladungscodes, unveränderte Logs und Speicherstände privat halten.
