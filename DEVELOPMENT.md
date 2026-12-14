# LuzLink · Technical guide

[Player guide](README.md) · [Deutsch](README.de.md) · [Contributing](CONTRIBUTING.md) · [All docs](docs/README.md)

## Keys

| Key | Action |
|---|---|
| <kbd>F4</kbd> | Open / close the LuzLink co-op card (`Spielen` · `Koop` · `Verbindung` · `Einstellungen` · `Diagnose`) |
| <kbd>T</kbd> / D-pad Left (hold) | Request cooperative lead swap next to your partner (`< 3.5 m`) |
| <kbd>Y</kbd> | Open in-game co-op text chat (`Enter` to send, `Esc` to cancel) |
| <kbd>B</kbd> (`2×` <kbd>B</kbd>) | Place 3D world / shared-entity ping (double-tap = red `DANGER` ping + chime) |
| <kbd>E</kbd> (hold `2 s`) | Revive downed partner (`< 2.8 m`, `S5.8`) |
| <kbd>Shift</kbd>+<kbd>F11</kbd> | Hands up / down gesture (on foot) |
| <kbd>F9</kbd> | Local loopback ghost on / off |
| <kbd>F10</kbd> | Puppet mode (`P2 velocity` default / `P1 teleport`) |
| <kbd>F11</kbd> | Simulated line (`perfect`, `LAN`, `DSL`, `far`, `poor`) |
| <kbd>Shift</kbd>+<kbd>F9</kbd> / <kbd>F10</kbd> | Start / save `.lzlg` recording (`mods\Luz\LuzLink\`) / Play back latest recording |

Settings: in-game via <kbd>F4</kbd> → *Einstellungen* (or Luz <kbd>F3</kbd> → LuzLink), saved in `mods\Luz\settings\LuzLink.ini`.

## Building & Automated Verification

Requires Windows x64, Visual Studio 2022 (Desktop C++), CMake 3.21+, Python 3.10+, and a built **[acuteflower/luz](https://github.com/acuteflower/luz)** checkout beside this repository (`..\luzhook` or `-DLUZHOOK_DIR=...`):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="..\luzhook"
cmake --build build --config Release
powershell -ExecutionPolicy Bypass -File tools\test.ps1 -BuildDir build
python -I tools\audit-natives.py --strict-abi
powershell -ExecutionPolicy Bypass -File tools\package.ps1 -Version 0.19.1 -BuildDir build
```

## Documentation

- **Core Governance & Testing:** [Masterplan](docs/masterplan.md) · [Konzept](docs/konzept.md) · [Richtlinien & ID-Registry](docs/richtlinien.md) · [Menyoo-DX12-Vergleich](docs/vergleich-menyoo.md) · [Master-Testplan / Live Tests](docs/live-tests.md)
- **Subsystems (`S1`–`S16`):** [Kanal](docs/kanal.md) · [Verbinden & Einladungscode (S1.10)](docs/verbinden.md) · [Handshake](docs/handshake.md) · [Bandbreite](docs/bandbreite.md) · [Diagnose (S1.9)](docs/diagnose.md) · [Rollen](docs/rollen.md) · [Figur (S2.1)](docs/figur.md) · [Bewegung](docs/bewegung.md) · [Animationen](docs/animationen.md) · [Blick & Augenkontakt (S2.5)](docs/blick.md) · [Aussehen (S2.6)](docs/aussehen.md) · [Vitalwerte (S2.7)](docs/vitalwerte.md) · [Stimme (S2.8)](docs/stimme.md) · [Entities (S3.1)](docs/entities.md) · [Verkehr (S3.3)](docs/verkehr.md) · [Fahndung (S3.4)](docs/fahndung.md) · [Türen & Pickups (S3.5/S3.6)](docs/welt-props.md) · [Explosionen & Feuer (S3.7)](docs/explosionen.md) · [Tiere (S3.8)](docs/tiere.md) · [Weltzustand / IPLs (S3.9)](docs/weltzustand.md) · [Streaming & Entfernung (S3.10/S9.1)](docs/streaming.md) · [Fahrzeuge (S4.2–S4.8)](docs/fahrzeuge.md) · [Eigene Autos & Carjacking (S4.9/S4.10)](docs/vehowner.md) · [Kampf: Schießen, Zielen & Werfen (S5.1–S5.4)](docs/kampf.md) · [Treffer, Schaden & Nahkampf (S5.5–S5.9)](docs/schaden.md) · [Niederschlag & Wiederbeleben (S5.8/S5.10)](docs/niederschlag.md) · [Überfälle (S6)](docs/ueberfaelle.md) · [Wirtschaft & Koop-Profil (S7.1/S7.7)](docs/wirtschaft.md) · [Läden, Aufsätze & Garage (S7.2–S7.6)](docs/laeden.md) · [Story-Save & Figurenwechsel (S8.1/S8.5)](docs/story.md) · [Missionsstart (S8.2/S9.5)](docs/mission.md) · [Story-Koop & Cutscenes (S8.4/S8.7–S8.9)](docs/story-coop.md) · [Dialoge, Anrufe & SaveCheckpoint (S8.6/S8.10)](docs/dialoge.md) · [Innenräume & Nebenaktivitäten (S9.2/S9.3)](docs/presence.md) · [Blip, Wegpunkt, 3D-Pings & Chat (S10)](docs/comms.md) · [Präsentation & SkyCam-Effekte (S11.2/S11.3)](docs/praesentation.md) · [Discord Rich Presence & Einladungen (S13)](docs/discord.md) · [Ziel-Fokus-Menü & GXT-Hook (S14)](docs/interaktionen.md) · [Handy-, `BuckMe`- & Handelsbrücke (S15)](docs/handy-bruecke.md) · [Karten-UI & Dual-Wegpunkte (S16)](docs/karte-ui.md)
- **Engine Research (`1.0.2.1`):** [Native-Prüfung (`S12.10`)](docs/research/natives-pruefung.md) · [Native-Quellen & Runner-Audit](docs/research/native-quellen.md) · [YSC-Native-Katalog (`6.797` RVAs)](docs/research/ysc-natives-1.0.2.1.md) · [Netcode](docs/research/netcode.md) · [Jason & Lucia](docs/research/duo.md) · [Puppe](docs/research/puppet.md) · [S2.5/S2.8/S8.1*/S8.5* Disassembly](docs/research/s28s8.md) · [Präsentation (`FX2`)](docs/research/praesentation.md) · [Interaktionen & Viewport (`F13`)](docs/research/interaktionen.md) · [Pause-Karte (`F15`)](docs/research/karte-ui.md) · [Handy-Analyse (`F16`)](docs/research/handy.md)
- [Changelog](CHANGELOG.md)

---

<sub>[MIT](LICENSE) · Independent fan project for offline / peer-to-peer story mode. Not affiliated with Rockstar Games or Take-Two Interactive.</sub>
