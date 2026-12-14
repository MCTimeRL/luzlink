# S12.8 & S12.9 · Kontrollierte Installation, Rauchtest & 1-Klick-Verteilung

Stand 14.12.2026 · Paketversion **`0.18.1`** (`OV-06` vereinheitlicht)

## S12.9 · Kontrollierter Entwickler-Installer (`tools/install.ps1`)

Ein einziger abgesicherter Installationsweg ins lokale VODKA-`mods`-Verzeichnis:

```powershell
powershell -ExecutionPolicy Bypass -File tools\install.ps1 -BuildDir build
```

Ablauf:
1. **Vorab-Rauchtest-Gate:** Führt `coretest.exe`, `tools/audit-natives.py` (`0` Unresolved / `0` Blacklist / `0` ABI-Warnungen), Manifest-`i18n.de`-Vollständigkeitsprüfung und einen **30-Sekunden-2-Prozess-UDP-Lauf** im autonomen Begleiter-Modus (`fakepeer`) auf einem freien Port aus.
2. **`LuzHook.log`-Fault-Schutz:** Prüft `LuzHook.log` auf `FAULT` / `script ... faulted` und verweigert ein blindes Nachladen in ein laufendes, abgestürztes Spiel (`richtlinien.md` §3.4).
3. **`OV-04`-Synchronisierung & Rollback:** Legt vorab `mods\_backup-luzlink-<Zeit>` an, installiert `LuzLink.asi`, `LuzLink.luz.json` und (bei geschlossenem Spiel) die aktuelle `LuzHook.dll` aus `..\luzhook\build\Release\LuzHook.dll`, prüft alle SHA-256-Summen und rollt bei jedem Fehler automatisch zurück.

## S12.8 · 1-Klick-Paket für den Mitspieler (`tools/package.ps1`)

```powershell
powershell -ExecutionPolicy Bypass -File tools\package.ps1 -Version 0.18.1 -BuildDir build
```

Erzeugt `dist\LuzLink-v0.18.1-win64.zip`, `dist\LuzLink-v0.18.1-component-win64.zip` + `dist\SHA256SUMS.txt` mit:
- **`Install-LuzLink.cmd`:** Findet den VODKA-`mods`-Ordner automatisch (`%LUZ_MODS%` oder `%LOCALAPPDATA%\AmericasLauncher\sources\vodka\target\release\mods`), prüft GTA VI Build `1794606036`, sichert Vorversionen nach `mods\_before-luzhook-<Zeit>`, installiert `LuzHook.dll`, `LuzLink.asi` & `LuzLink.luz.json` und trägt automatisch die eingehende Windows-Defender-Firewall-Regel **`LuzLink Co-op UDP (27314-27340)`** (privates Profil) ein.
- **`Update-LuzLink.cmd`:** Aktualisiert ausschließlich die Binaries + Manifest bei geschlossenem Spiel; persönliche Einstellungen (`LuzLink.ini`, `personal-vehicle.ini`, `garage.ini`, `profile-*.json`) bleiben unberührt.
- **`Uninstall-LuzLink.cmd`:** Entfernt `LuzLink.asi`, Manifest, Firewall-Regel und den admin-freien `HKCU\Software\Classes\discord-*`-URI-Handler (`S13.5`) spurlos; Spielstände und Backups bleiben geschützt.
- **F4-Handshake-Hinweis:** Weichen die LuzLink-Versionen beim Verbinden ab, zeigt **F4 → Verbindung → Kompatibilität** direkt den exakten Dateinamen `LuzLink-v<Partner>-win64.zip` und den Verweis auf `Update-LuzLink.cmd`.

## Lizenz-Checkliste vor öffentlichem Push (`rage.tools`)

Vor einer öffentlichen Veröffentlichung von Quelltext oder Release-Archiven außerhalb des privaten 2-Spieler-Tests prüfen:
- [ ] Eigener Code in `dev/luzlink` steht unter der Projektlizenz (`LICENSE`).
- [ ] Keine unveränderten Fremd-Header oder Daten-Dumps aus `rage.tools` / `VISE` / `Menyoo` direkt im Release-ZIP mitliefern (nur eigene, clean-room dokumentierte Konstanten & Hashes).
- [ ] `LuzHook.dll`-Weitergabe mit der Lizenz von `dev/luzhook` abgleichen (beide Projekte `acuteflower`).
- [ ] Keine persönlichen Pfade, IPs, Einladungscodes oder Spielstände (`*.sarc`, `LuzLink.ini`, `diag-*.txt`) im Paket.
