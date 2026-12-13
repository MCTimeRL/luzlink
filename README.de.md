[![LuzLink · GTA VI story mode co-op](docs/brand/hero-luzlink.png)](https://acuteflower.github.io/luz/luzlink.de.html)

# LuzLink · GTA 6 im Story-Modus zu zweit spielen

**[↓ Windows-Download](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)** · [Website](https://acuteflower.github.io/luz/luzlink.de.html) · [English](README.md) · [LuzHook & SDK](https://github.com/acuteflower/luz) · [Kooperation vorschlagen](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) · [GitHub Issues](https://github.com/acuteflower/luzlink/issues/new/choose)

Einer fährt, der andere markiert die nächste Abzweigung. Spielt Jason und Lucia an zwei PCs, steigt ins gleiche Auto und tauscht unterwegs die Rollen. LuzLink ist eine Koop-Mod für GTA VI auf Basis von LuzHook.

> **0.14.0 · Release Candidate** · Windows x64 · VODKA · GTA VI `1.0.2.1` / `1794606036`

> Nutzt gleiche Versionen und sichert eure Spielstände separat. Missions- und Spielstandabgleich sind experimentell. Ein kompletter Durchlauf auf zwei PCs steht noch aus. Kein GTA Online, keine Spieldateien enthalten.

## Was können wir zusammen machen?

Startet mit einer kurzen Fahrt durch ein Viertel, das nur einer von euch kennt. Der Beifahrer markiert mit **B** die nächste Abzweigung, warnt per Doppeltipp oder schreibt mit **Y** eine Nachricht. Am nächsten Halt könnt ihr euch nebeneinanderstellen und mit **T** einen Rollentausch anfragen.

LuzLink verbindet zwei getrennte Spiele. Beide brauchen einen eigenen PC und denselben unterstützten Build. LuzHook lädt das Plugin. Im **F4**-Menü findet ihr Einladungen und die Verbindungsdiagnose. Im selben Netzwerk könnt ihr direkt nach einem Host suchen. Über das Internet schickt ihr eure Einladung privat an einen Freund. Discord ist optional.

Wenn gerade nur ein PC zur Verfügung steht, könnt ihr mit **F9** die lokale Bewegungswiedergabe ausprobieren. Für einen Koop-Test vergleicht beide Bildschirme beim Einsteigen, beim Losfahren und nach einer erneuten Verbindung.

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

<!-- community:start -->
## Mach mit bei LuzLink

Wir freuen uns über Kooperationen. Ob ihr einen Abend mit uns testet oder LuzLink in euren Launcher integrieren möchtet, eine kurze Idee auf Deutsch oder Englisch reicht für den Anfang.

- **Gemeinsam testen** — Fahrt zu zweit dieselbe Strecke. Verschwindet der Beifahrer, beschreibt die erste Abweichung zwischen euren Ansichten und ob ein erneuter Beitritt hilft.
- **Eine Integration entwickeln** — Ihr entwickelt einen Launcher oder eine andere Koop-Mod? Nennt uns euren Ziel-Build und den Updateweg. Gemeinsam können wir Abhängigkeiten prüfen und einen ersten Kompatibilitätstest planen.
- **Beide Perspektiven zeigen** — Wir freuen uns über Bildpaare, kurze Clips und Anleitungen. Sagt uns, wie wir euch nennen dürfen. Blendet vor dem Teilen Codes, Adressen und Discord-Namen aus.

[Kooperation vorschlagen](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) · [Mitmachen](https://github.com/acuteflower/luzlink/blob/main/CONTRIBUTING.md) · [Screenshot-Leitfaden](https://github.com/acuteflower/luz/blob/main/docs/brand/ingame/README.md)

<!-- community:end -->

## Wenn etwas hakt

- **F4 fehlt?** Im aktiven VODKA-Ordner `mods/LuzHook.dll`, `mods/Luz/LuzLink.asi` und `mods/Luz/LuzLink.luz.json` prüfen und neu starten.
- **Keine Verbindung?** LAN testen und F4 → Diagnose prüfen. Direkte Mitspieler können deine IP sehen. Codes, Spielstände und Rohlogs privat halten.
- **Wartung** · `Update-LuzLink.cmd` / `Uninstall-LuzLink.cmd` · [SHA-256](https://github.com/acuteflower/luzlink/releases/download/v0.14.0/SHA256SUMS.txt)

[Prüfstand](docs/release-checks.md) · [Build & SDK](DEVELOPMENT.md) · [Verbindung](docs/verbinden.md) · [Discord](docs/discord.md) · [Story](docs/story-coop.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)

Unabhängiges Fanprojekt ohne Verbindung zu Rockstar Games oder Take-Two.
