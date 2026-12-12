# Changelog

## 0.1.0 · nicht im Spiel getestet

Der Anfang: Konzept, Forschung und der Geist (M1).

- **luzlink-core**: Spieler- und Fahrzeugzustand, Wire-Format (38 bzw. 39 Bytes, quantisiert, jede Lesung geprüft),
  Puffer mit Hermite-Interpolation und kurzer Extrapolation, Playout mit Uhr-Schätzung, simulierte Leitung (Lag,
  Jitter, Verlust), Aufnahmen (`.lzlg`). `coretest`: 56 Prüfungen, darunter Kreis und Zickzack über LAN, DSL und
  „poor".
- **LuzLink.asi**: der Geist. Deine Bewegung über die simulierte Leitung auf einer Puppe der anderen Hauptfigur;
  Puppen-Modi P1 (teleport) und P2 (velocity + Gangart); Fahrzeuge; Aufnahme und Wiedergabe; Statusfeld und
  Namensschild im LuzHook-Overlay; Manifest für Luz.
- **Forschung** (offline): Die NETWORK-Natives sind Stubs, es gibt nur Spieler 0; `DELETE_ENTITY` nimmt einen Zeiger
  und löscht nur Entities des eigenen Skripts; die zweite Hauptfigur gehört zum PERSCHAR-System.
