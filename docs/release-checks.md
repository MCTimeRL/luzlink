# LuzLink 0.17.0 · Prüfstand vom 13. Dezember 2026

[Installation](../README.de.md) · [Testablauf](live-tests.md) · [Probleme melden](https://github.com/acuteflower/luzlink/issues/new/choose)

| Geprüft | Ergebnis |
|---|---|
| Windows x64, Release-Build mit Visual Studio 2022 | Plugin (`4.305.408` B `build/`), `fakepeer.exe` (`1.173.504` B), `LuzHook.dll` (`2.203.136` B, `selftest`/`reloadtest`/`luz/coretest` `PASS`) und Manifest (`18` Seiten, `436` `i18n.de`-Keys) geprüft, **`8.346` Core-Prüfungen bestanden (`0 failed`)**, `audit-natives.py --strict-abi` **`477 / 477` YSC-bestätigte Hashes (`82` Dateien, `1.454` Call-Sites, `0` Warnungen)** |
| Verbindung, Resync, Kommunikation, Interaktionen, Karten-UI, Story-Koop (`S8`), Handy-Handel (`S15`) und Discord | Alle **`34 / 34`** lokalen 2-Prozess-UDP-Testsuiten (`tools/test-*.py`, inkl. `test-verbinden.py`, `test-storycoop.py`, `test-damage.py`, `test-interaction.py`, `test-phonetrade.py` & `test-presence.py`) **in einem einzigen Sammel-Durchlauf `ALL PASSED` (`0 failed`)** |
| Partner- und Komponenten-ZIP | `LuzLink.asi` (`4.305.408` B, SHA-256 `56da9e58…`) in `LuzLink-v0.17.0-win64.zip` (`2.681.081` B) und `LuzLink-v0.17.0-component-win64.zip` (`1.883.512` B) paketiert. Enthält `Install-LuzLink.cmd` (`Private,Public`-Firewall) und die aktualisierte `LuzHook.dll` (`2.203.136` B) |
| Downloads | `dist/SHA256SUMS.txt` erzeugt und mit den GitHub-Release-Assets `v0.17.0` abgeglichen |

## Was noch offen ist

Die Tests auf einem Rechner erfassen weder die gesamte Kampagne noch reale Routerkombinationen. In **`0.17.0`** (`build/`: `8.346` Core-Checks, **`477 / 477` YSC-Natives `0` Warnungen**, `34/34` UDP-Suiten `ALL PASSED`, `dist\LuzLink-v0.17.0-win64.zip` `2.681.081` B + `-component-win64.zip` `1.883.512` B) stecken die **2-PC-Kopier-/IP-Anzeige-/Firewall-Fixes (`openClipboardRetry`, Umbruch-`codeIn`, `!altGr`-`Ctrl+V`, `Shift+Einfg`, `Enter`-Auto-Paste, Host-IP-Anzeige, `Private,Public`-Firewall)**, der **`1.0.2.1`-Rad/Deg- & YSC-Native-Audit (`IS_PED_DUCKING`-Blacklist, VODKA `getGameBase()`)** sowie der **`S14`-Fokus-/Lock-on-Greet-Feinschliff** (zusätzlich zu `S1–S16` & `OV-24..OV-27`). **Beide PCs müssen auf `0.17.0` (`0.17.x`) aktualisieren!** Für den Live-Test auf beiden PCs vorher `Install-LuzLink.cmd` bzw. `Update-LuzLink.cmd` bei geschlossenem Spiel/Begleiter ausführen (`mods\LuzHook.dll` -> `2.203.136` B, `mods\Luz\LuzLink.asi` -> `4.305.408` B, `mods\Luz\LuzLink\fakepeer.exe` -> `1.173.504` B), danach **`PT15-01..06`**, **`FIX24–FIX27`**, **`IN14-01..06`**, **`UI16-01..07`**, **`SC01–SC06`** und **`PF01`** live prüfen:
- **Revive-Softlock (`OV-27` · im Code behoben ◐):** `CompanionBrain` zählt jetzt `downSeq_++` statt `peerDownedSeq_` doppelt zu senden; `DownedSync` hat `BeingRevived`-Timeout + Notfall-Aufgeben.
- **Auto-Einstieg (`OV-24` · im Code behoben ◐):** `6000 ms`-Boarding-Fenster + echte `IS_PED_IN_ANY_VEHICLE`-Prüfung nach Warp sowie Sitzüberwachung.
- **Partner-Blip (`OV-25` · im Code behoben ◐):** Umstellung auf `0x1857A152` (`blip_style_objective`) + `_BLIP_SET_STYLE` / `SET_BLIP_SCALE`.
- **Frame-Zeit im Verkehr (`OV-26a/b` · im Code behoben ◐):** `FrameBudgetGovernor` in `LuzLink`, `safe_ecs`-Cache `128`, `VirtualQuery`-Entfernung in `LuzHook.dll` (`2.203.136` B; im 10-Min-Lokaltest bereits `0` `PROF slow tick`).

Danach für den nächsten Test zwei getrennte PCs mit identischem Build und gesicherten Spielständen verwenden. Verbindung, gemeinsame Fahrt, Rollenwechsel, erneuten Beitritt und einen Missionscheckpoint getrennt protokollieren. Nach dem Neustart beide lokalen Spielstände prüfen.

Bei Abweichungen bitte die erste unterschiedliche Beobachtung beider Spieler, Versionen und Verbindungsart melden. IP-Adressen, Einladungscodes, unveränderte Logs und Speicherstände privat halten.
