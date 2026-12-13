# S1.9: Diagnose, Netz-Log und Desync-Anzeige

Stand 2026-12-13. Masterplan: [masterplan.md](masterplan.md) S1.9 (und Grundlage für S12.4–S12.6). Code:
`core/include/luzlink/diag.h`, `core/src/diag.cpp`, `core/include/luzlink/simnet.h`, `tools/fakepeer.cpp`, Tests:
`tests/coretest.cpp` (`testDiag`, `testSimNetDiag`).

## 1. Ziel

Jeden Netz-, Playout- und Synchronisationsfehler **ohne zweiten Menschen** gezielt nachstellen, messen und belegen:
- **Netz-Log pro Sekunde:** Welche Paket-, Zustands- und Ereignisarten gehen pro Sekunde ein und aus, wie viele werden
  neu gesendet, verworfen oder vom Bandbreiten-Budget (S1.8) zurückgehalten?
- **Desync-Anzeige:** Läuft etwas zwischen beiden Spielern auseinander (Puppe, Playout, Spiegel-Position, Rollen,
  Weltzeit/Wetter oder ab S3.1 geteilte Entities), meldet LuzLink das sofort mit Ursache – und ohne Fehlalarme bei
  Latenz, Pause oder Kameraflug.
- **Nachstellbare Fehler im `fakepeer` und im Spiel:** Deterministische Leitungssimulation (Latenz, Jitter, Verlust,
  Doppelpakete, Totalaussetzer/Blackouts) und fertige Test-Szenarien.

## 2. Netz-Log (`TrafficLog`)

`TrafficLog` fasst jede abgeschlossene Sekunde in einem `TrafficSec` zusammen und hält die letzten **120 Sekunden**
sowie die letzten **64 Vorfälle** (`DiagNote`: Verbindungswechsel, Refuse, Rollentausch, Pause, Kanal-Test, Desync)
im Ringpuffer:

| Bereich | Gezählte Größen (pro Sekunde, Ein & Aus) |
|---|---|
| **Zustände (`Msg`)** | `Ped`, `Vehicle`, `Combat`, `World` (Anzahl + Bytes) |
| **Ereignisse (`Ev`)** | `Profile`, `World`, `Probe`/`ProbeEcho`, `Notice`, `Role`, `Pause`, `Motion`, `SyncCheck` (Anzahl + Bytes) |
| **Steuerung (`Ctrl`)** | `Hello`, `Welcome`, `Refuse`, `Data`, `Bye`, `Ping`, `Pong` |
| **Kanal & S1.8-Budget** | Pakete/s, Bytes/s, RTT, Jitter, Verlust, Neu gesendet, Verworfen, `statesHeld`, `statesDropped`, `stateBps`, `pacerScale` |
| **Playout & Leistung** | Frames je `Sample` (`Interp` / `Extrap` / `Held` / `Early`), Puppenfehler XY/Z (Mittel & Spitze), Sprünge (`snaps`), Frame-Tick-Zeit (µs Mittel & Spitze inkl. Live-Phasenaufschlüsselung `shared / send / ctrl / poll / draw / flush` und `FrameBudgetGovernor`-Status gegen das `< 1,0 ms`-Budget aus S12.5) |

- **CSV-Log in Datei (schaltbar):** In `mods\Luz\LuzLink\netlog-YYYYMMDD-HHMMSS.csv`, gepuffert (Flush alle 5 s,
  höchstens 10 Dateien behalten). Einstellbar über den Diagnose-Tab oder `settings\LuzLink.ini` `[diag] netlog=0|1`.
- **Diagnose-Bericht auf Knopfdruck:** „Diagnose speichern“ schreibt `mods\Luz\LuzLink\diag-YYYYMMDD-HHMMSS.txt` mit
  Versionen/Kompatibilität, Sync-Status, letzten Vorfällen und den letzten 60 Sekunden als Tabelle (ohne Schlüssel).

## 3. Desync-Erkennung (`SyncMonitor` und `Ev::SyncCheck`)

Alle **5 Sekunden** tauschen beide Seiten über den zuverlässigen Kanal ein kompaktes `SyncCheckEvent` (`Ev::SyncCheck = 9`,
44 Byte Payload ≈ 9 B/s) aus:
- Rollen (`hostLead`, `guestLead`, `swaps`)
- Welt (`worldMin`, `weather`)
- **Spiegel-Position:** `peerSampleTimeMs` + `peerSeenPos` (wo die Puppe des Partners bei mir zu genau dessen
  Zeitstempel `T` stand)
- [S3.1](entities.md) liefert `entityHash` und `entityCount` des sichtbaren Netzbestands.
  Die CSV zählt Zustände in `entity_in/out` und den zuverlässigen Lebenszyklus in `ev_entity_in/out`.
  Der lokale Spawn wird separat im LuzHook.log festgehalten.

**Latenzfreier Spiegel-Vergleich (`PosHistory`):** Jede Seite merkt sich ihre eigene Position der letzten ~3 s mit
Zeitstempel. Kommt ein `SyncCheck` mit „bei mir standst du zu deinem Zeitpunkt `T` bei `P`“, interpoliert `PosHistory`
die echte eigene Position `P_real(T)`. Latenz und Playout-Verzögerung heben sich vollständig heraus; gemessen wird nur
der tatsächliche Positions-Desync.

### Die sechs Achsen (Ampel `Synchron` / `Abweichung` / `DESYNC`)

| Achse | Abweichung (gelb) | DESYNC (rot) | Schutz vor Fehlalarm |
|---|---|---|---|
| **Puppe lokal** | geglätteter XY-Fehler ≥ 1,5 m für ≥ 1 s | XY ≥ (5,0 + 0,35 × horizontales Zieltempo in m/s) m oder Z ≥ 3,0 m für ≥ 1 s | ruht bei Partner-Pause & Skycam-Flug; Hysterese beim Entwarnen |
| **Playout** | `Sample::Held` ≥ 250 ms | `Sample::Held` ≥ 1,0 s | ruht bei Partner-Pause & Skycam-Flug |
| **Spiegel** | Remote-Abgleich ≥ 2,0 m | Remote-Abgleich ≥ 6,0 m | Vergleich zum exakten Zeitstempel `T` (kein Latenz-Versatz) |
| **Rollen** | Unterschied während Übergangsfrist | Unterschied ≥ 3 s (Rollen oder `swaps`) | 3 s Schonfrist für laufenden Tausch |
| **Welt** | Uhr > 5 Spielminuten auseinander | Uhr > 15 min oder Wetter ≥ 8 s ungleich | 8 s Schonfrist für frischen Wetterwechsel |
| **Entities (S12.6)** | – | `entityHash` oder `entityCount` ungleich | leere Menge beidseitig `0`, bei gleichzeitigem Wechsel nächsten Abgleich abwarten |

## 4. F4-Karte: Tab „Diagnose“ und Statuspille

Die F4-Karte hat vier Tabs: **Sitzung · Verbindung · Diagnose · Einstellungen**.

| Abschnitt | Zeilen im Tab „Diagnose“ |
|---|---|
| **Synchronität** | **Desync-Status** (Ampel + Ursache + alle 6 Achsen im Detail) · **Puppe & Playout** (Abweichung XY/Z, % glatt, Sprünge) · **Sync-Abgleich** (letzter 5-s-Check, Spiegel-Abweichung, Desync-Zähler) |
| **Pakete pro Sekunde** | **Zustände / s** (`Ped`, `Veh`, `Cbt`, `Wld`, ein/aus) · **Ereignisse & Netz / s** (`Ev`, `Ctrl`, Neu gesendet, Verworfen, S1.8 Budget) · **Leistung (Frame)** (ms Mittel & Spitze gegen 1-ms-Budget) |
| **Werkzeuge** | **Netz-Log (CSV)** (an/aus) · **Diagnose speichern** (schreibt `diag-….txt`) · **Simulierte Leitung** (Aus / LAN / DSL / Fern / Schlecht, auch für echte Sitzungen) |

In der **Statuspille** (bei geschlossener Karte) erscheint bei Auffälligkeit `· DRIFT` (Bernstein) oder `· DESYNC`
(Koralle), sowie `· LOG` bei aktivem CSV-Log und `· SIM` bei aktiver Leitungssimulation.

## 5. `fakepeer` für Ein-PC-Fehler-Nachstellung

[S2.4 Gesten](animationen.md) ergänzt `--scenario gesture`. Im Sechssekundentakt folgen drei Sekunden
Hände hoch und drei Sekunden Ruhe. Im CSV zählen `ev_anim_in` und `ev_anim_out` die zuverlässigen
Wechsel. `anim_in` und `anim_out` zählen die laufenden Auffrischungen. Der lokale Test
`python -I tools/test-gestures.py build/gestures` prüft beide Richtungen mit zwei Prozessen.

Alle bestehenden Optionen bleiben erhalten. Neu:

| Option | Wirkung |
|---|---|
| `--net perfect\|lan\|dsl\|far\|poor` | Echte Leitungssimulation (`SimNet`) direkt auf dem UDP-Verkehr (Handshake, Acks, Events, Zustände) |
| `--lag MS`, `--jitter MS`, `--loss PCT`, `--dup PCT` | Einzelparameter der Leitung überschreiben |
| `--blackout ALLE:DAUER` | Periodische Totalaussetzer in Sekunden (z. B. `20:4`: alle 20 s für 4 s kein Paket) |
| `--seed N` | Deterministischer Zufall – derselbe Fehler passiert beim nächsten Lauf exakt gleich |
| `--scenario circle\|drive\|shoot\|burst\|desync` | Fertige Test-Szenarien ohne Aufnahme |
| `--desync pos\|weather\|role\|entity` | Provoziert gezielt einen Desync auf der gewählten Achse |
| `--netlog PFAD.csv` | Schreibt dasselbe Sekundenschema wie das Spiel, zum direkten Nebeneinanderlegen |
| `--verbose` | Zeigt pro Sekunde zusätzlich Paketarten (`Ped/Veh/Cbt/Ev`) und Sync-Status in der Konsole |
