# LuzLink 0.14.0 · Prüfstand vom 13. Dezember 2026

[Installation](../README.de.md) · [Testablauf](live-tests.md) · [Probleme melden](https://github.com/acuteflower/luzlink/issues/new/choose)

| Geprüft | Ergebnis |
|---|---|
| Windows x64, Release-Build mit Visual Studio 2022 | Plugin und Manifest geprüft, 7.568 Core-Prüfungen bestanden |
| Verbindung, Resync, Kommunikation und Discord | Vier lokale Testsuiten mit simulierten Gegenstellen bestanden |
| Partner- und Komponenten-ZIP | Plugin in beiden Archiven bytegleich mit dem Build. Das Partnerpaket enthält zusätzlich LuzHook 1.0.0-rc.2 |
| Downloads | SHA-256 der hochgeladenen Dateien mit GitHub abgeglichen |

## Was noch offen ist

Die Tests auf einem Rechner erfassen weder die gesamte Kampagne noch reale Routerkombinationen. Für den nächsten Test zwei getrennte PCs mit identischem Build und gesicherten Spielständen verwenden. Verbindung, gemeinsame Fahrt, Rollenwechsel, erneuten Beitritt und einen Missionscheckpoint getrennt protokollieren. Nach dem Neustart beide lokalen Spielstände prüfen.

Bei Abweichungen bitte die erste unterschiedliche Beobachtung beider Spieler, Versionen und Verbindungsart melden. IP-Adressen, Einladungscodes, unveränderte Logs und Speicherstände privat halten.
