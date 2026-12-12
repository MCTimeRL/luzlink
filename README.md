# LuzLink

Koop zu zweit für GTA VI: Jason und Lucia, jeder spielt eine der beiden Hauptfiguren, einer hostet. Ein Plugin für
[LuzHook](../luzhook), eigenständig, aber im Look und in den Werkzeugen der Luz-Familie.

> **Privat, in Entwicklung.** Nur VODKA, nur Build 1.0.2.1. Keine Verbindung zu Rockstar- oder Xbox-Diensten, nie.

## Stand: 0.1, der Geist (M1)

Noch kein Netz. LuzLink schickt deine eigene Bewegung durch den ganzen Weg, den später die Daten deines Mitspielers
nehmen (Wire-Format, simulierte Leitung mit Verzögerung und Verlust, Puffer, Interpolation), und zeigt sie auf einer
Puppe der anderen Hauptfigur, die dir folgt.

| Taste | |
|---|---|
| <kbd>F9</kbd> | Geist an / aus |
| <kbd>F10</kbd> | Puppen-Modus: P1 teleport, P2 velocity |
| <kbd>F11</kbd> | simulierte Leitung: perfect, LAN, DSL, far, poor |
| <kbd>Shift</kbd>+<kbd>F9</kbd> | Aufnahme starten / speichern (`mods\Luz\LuzLink\ghost-<Zeit>.lzlg`) |
| <kbd>Shift</kbd>+<kbd>F10</kbd> | die neueste Aufnahme abspielen, dort, wo sie entstand |

Einstellungen: Luz (F3) → LuzLink, oder `mods\Luz\settings\LuzLink.ini` (`[ghost] follow mode net rate`, `[hud]
panel tags`).

## Bauen

LuzHook muss daneben liegen und gebaut sein (`..\luzhook\build\Release\LuzHook.lib`), sonst `-DLUZHOOK_DIR=...`.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
powershell -ExecutionPolicy Bypass -File tools\test.ps1
powershell -ExecutionPolicy Bypass -File tools\install.ps1     # nach VODKA\mods\Luz
```

## Dokumentation

- [Konzept](docs/konzept.md): Entscheidungen, Aufbau, Synchronisation, Fahrplan, die Story zu zweit
- [Testabend](docs/live-tests.md): was im Spiel als Nächstes zu klären ist
- Forschung: [Netcode im Story-Build](docs/research/netcode.md) · [Jason und Lucia](docs/research/duo.md) ·
  [Die Puppe](docs/research/puppet.md)
- [Änderungen](CHANGELOG.md)
