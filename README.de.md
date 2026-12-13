[![LuzLink · GTA VI story mode co-op](https://raw.githubusercontent.com/acuteflower/luzlink/main/docs/brand/link.svg)](https://acuteflower.github.io/luz/luzlink.de.html)

# LuzLink · GTA 6 im Story-Modus zu zweit spielen

**[↓ Windows-Download](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)** · [Website](https://acuteflower.github.io/luz/luzlink.de.html) · [English](README.md) · [LuzHook & SDK](https://github.com/acuteflower/luz) · [GitHub Issues](https://github.com/acuteflower/luzlink/issues/new/choose)

Einer fährt, der andere markiert die nächste Abzweigung. Spielt Jason und Lucia an zwei PCs, steigt ins gleiche Auto und tauscht unterwegs die Rollen. LuzLink ist eine Koop-Mod für GTA VI auf Basis von LuzHook.

> **0.14.0 · Release Candidate** · Windows x64 · VODKA · GTA VI `1.0.2.1` / `1794606036`

> Nutzt gleiche Versionen und sichert eure Spielstände separat. Missions- und Spielstandabgleich sind experimentell. Ein kompletter Durchlauf auf zwei PCs steht noch aus. Kein GTA Online, keine Spieldateien enthalten.

## Eure erste gemeinsame Fahrt

1. **Beide** · Spiel schließen. Das komplette `LuzLink-v0.14.0-win64.zip` entpacken und `Install-LuzLink.cmd`. LuzHook ist enthalten. Das Skript kann für eine UDP-Regel im privaten Netz (27314–27339) Adminrechte anfordern.
2. **Host** · Story-Modus laden, unter **F4 → Sitzung** hosten und den `LZ-`-Code privat senden.
3. **Gast** · Unter **F4 → Sitzung → Beitreten** den Code einfügen oder im LAN den Host wählen. Einen angezeigten `LR-`-Antwortcode privat zurücksenden.
4. **Treffpunkt** · Die sechs Ziffern im Sprachchat vergleichen. Im freien Spiel ein Auto markieren und prüfen, ob beide den Beifahrer sehen.

| Im Spiel | Taste | Ausprobieren |
|---|---|---|
| Navigation | **B** | Ziel markieren, zweimal für Gefahr |
| Chat | **Y** | Enter sendet, Esc bricht ab |
| Rollentausch | **T** | Nebeneinander anfragen |
| Wiederbeleben | **E** | In der Nähe zwei Sekunden halten |
| Einzeltest | **F9** | Die eigene Bewegung als Geist sehen |

## Wenn etwas hakt

- **F4 fehlt?** Im aktiven VODKA-Ordner `mods/LuzHook.dll`, `mods/Luz/LuzLink.asi` und `mods/Luz/LuzLink.luz.json` prüfen und neu starten.
- **Keine Verbindung?** LAN testen und F4 → Diagnose prüfen. Direkte Mitspieler können deine IP sehen. Codes, Spielstände und Rohlogs privat halten.
- **Wartung** · `Update-LuzLink.cmd` / `Uninstall-LuzLink.cmd` · [SHA-256](https://github.com/acuteflower/luzlink/releases/download/v0.14.0/SHA256SUMS.txt)

[Prüfstand](docs/release-checks.md) · [Build & SDK](DEVELOPMENT.md) · [Verbindung](docs/verbinden.md) · [Discord](docs/discord.md) · [Story](docs/story-coop.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)

Unabhängiges Fanprojekt ohne Verbindung zu Rockstar Games oder Take-Two.
