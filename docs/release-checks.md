# LuzLink 0.15.0 · Prüfstand vom 13. Dezember 2026

[Installation](../README.de.md) · [Testablauf](live-tests.md) · [Probleme melden](https://github.com/acuteflower/luzlink/issues/new/choose)

| Geprüft | Ergebnis |
|---|---|
| Windows x64, Release-Build mit Visual Studio 2022 | Plugin (`4.076.544` B `build/`), `fakepeer.exe` (`1.138.688` B), `LuzHook.dll` (`2.200.064` B) und Manifest (`419` `i18n.de`-Keys) geprüft, `8.221` Core-Prüfungen bestanden, `audit-natives.py` `464` Hashes (`79` Dateien, `0` Warnungen) |
| Verbindung, Resync, Kommunikation, Interaktionen, Karten-UI und Discord | **Alle 33** lokalen 2-Prozess-UDP-Testsuiten (`tools/test-*.py`, `33/33`) bestanden |
| Partner- und Komponenten-ZIP | `LuzLink.asi` (`4.076.544` B, SHA-256 `a99ec51d…`) in `LuzLink-v0.15.0-win64.zip` (`2.572.334` B) und `LuzLink-v0.15.0-component-win64.zip` (`1.785.229` B) paketiert. Das Partnerpaket enthält zusätzlich `LuzHook.dll` (`2.200.064` B, inkl. `textOverride*`-Exporten) |
| Downloads | `dist/SHA256SUMS.txt` erzeugt und mit den GitHub-Release-Assets `v0.15.0` abgeglichen |

## Was noch offen ist

Die Tests auf einem Rechner erfassen weder die gesamte Kampagne noch reale Routerkombinationen. Alle vier Live-Fixes (**`OV-24..OV-27`**), die **Vorab-Checkliste (`Preflight`)**, **Säule 16 (`S16` Karten-UI, Dual-Wegpunkte, `MapUiProbe`-Baseline-Guard, benannter `blip_style_buddy`-Partner-Blip & klickbarer Partner-Dot)** sowie **`S14` + `S14/HUD` (strenger `RMB`/`LT`-Fokus + `CInteractionManager`/nativer GXT-Hook `TALK`/`TAUNT`-Unterdrückung + Null-Lag-`grcViewport`-Kopfschild + Release-Notes im F4-Menü)** sind in `0.15.0` (`build/`: `8.221` Core-Checks, **alle `33 / 33` `test-*.py`-Suiten grün**, `audit-natives.py`: **`464` Hashes über `79` Dateien, `0` Fehler**, `dist\LuzLink-v0.15.0-win64.zip` `2.572.334` B + `-component-win64.zip` `1.785.229` B) komplett gebaut, verifiziert und veröffentlicht. Für den Live-Nachtest auf dem PC bitte vorher `Update-LuzLink.cmd` bzw. `tools\install.ps1 -BuildDir build` bei geschlossenem Spiel/altem `fakepeer` ausführen (`mods\LuzHook.dll` -> `2.200.064` B, `mods\Luz\LuzLink.asi` -> `4.076.544` B, `mods\Luz\LuzLink\fakepeer.exe` -> `1.138.688` B), danach **`FIX24–FIX27`**, **`IN14-01..06`**, **`UI16-01..07`** und **`PF01`** live prüfen:
- **Revive-Softlock (`OV-27` · im Code behoben ◐):** `CompanionBrain` zählt jetzt `downSeq_++` statt `peerDownedSeq_` doppelt zu senden; `DownedSync` hat `BeingRevived`-Timeout + Notfall-Aufgeben.
- **Auto-Einstieg (`OV-24` · im Code behoben ◐):** `6000 ms`-Boarding-Fenster + echte `IS_PED_IN_ANY_VEHICLE`-Prüfung nach Warp sowie Sitzüberwachung.
- **Partner-Blip (`OV-25` · im Code behoben ◐):** Umstellung auf `0x1857A152` (`blip_style_objective`) + `_BLIP_SET_STYLE` / `SET_BLIP_SCALE`.
- **Frame-Zeit im Verkehr (`OV-26a/b` · im Code behoben ◐):** `FrameBudgetGovernor` in `LuzLink`, `safe_ecs`-Cache `128`, `VirtualQuery`-Entfernung in `LuzHook.dll` (`2.195.968` B; wirkt nach einmaligem Spielneustart mit `install.ps1`).

Danach für den nächsten Test zwei getrennte PCs mit identischem Build und gesicherten Spielständen verwenden. Verbindung, gemeinsame Fahrt, Rollenwechsel, erneuten Beitritt und einen Missionscheckpoint getrennt protokollieren. Nach dem Neustart beide lokalen Spielstände prüfen.

Bei Abweichungen bitte die erste unterschiedliche Beobachtung beider Spieler, Versionen und Verbindungsart melden. IP-Adressen, Einladungscodes, unveränderte Logs und Speicherstände privat halten.
