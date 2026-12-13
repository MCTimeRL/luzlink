# S12.6* · Automatische Desync-Selbstheilung (`Ev::Resync = 26`)

Stand 13.12.2026 · Reserviertes Ereignis `Ev::Resync = 26` ([Protokoll-Registry](richtlinien.md#22-zuverlässige-ereignisse-ev-uint8_t-coreincludeluzlinkeventsh))

Meldet `SyncMonitor` über **2 aufeinanderfolgende 5-s-Checks (`10 s`)** den Zustand `DESYNC` (außerhalb von Partner-Pause, Cutscenes, Streaming-Ruhe oder `SkyCam`-Flug), fordert der Empfänger gezielt die betroffenen Achsen per `Ev::Resync = 26` nach — ohne die Sitzung zu trennen und ohne den Spieler zwangszuteleportieren.

## Protokoll & Zustandsautomat (`core/include/luzlink/resync.h`, `core/src/resync.cpp`)

- **Bitmaske (`ResyncMask`):**
  - `kResyncWorld` (`1 << 0`): Host sendet sofort frische Uhrzeit & Wetter (`Msg::World` + `Ev::World`).
  - `kResyncRoles` (`1 << 1`): Host sendet autoritative `RoleEvent::Assign` neu.
  - `kResyncEntities` (`1 << 2`): Besitzer vergleicht die gemeldeten Remote-IDs des Partners über `EntitySync::resyncOwnedForPeer(...)`, sendet fehlende `Life::Create` sofort neu, erzwingt `Life::Update` auf bestehenden und schickt `ResyncOp::EntitySummary` (bis zu `128` aktive eigene IDs), worauf der Empfänger verwaiste Geister-Entities über `EntitySync::pruneOrphanRemotes(...)` bereinigt.
  - `kResyncWorldState` (`1 << 3`): Host sendet frischen S3.9-IPL-/Interior-EntitySet-Snapshot.
  - `kResyncPositions` (`1 << 4`): Erzwingt sofortiges frisches `PedState`-Sample (kein Spieler-Teleport).
- **Schutzregeln:**
  - `15 s` automatischer Cooldown (`kAutoCooldownMs`) gegen Ping-Pong-Flut.
  - Vollständiges Bounds-Checking im Wire-Decoder (ungültige `op`, unbekannte Masken-Bits, `NetId == 0`, Truncation und Trailing-Bytes werden strikt mit `false` abgewiesen).
  - **S1.9-Diagnose:** `EvKind::Resync`, CSV-Spalten `ev_resync_in,ev_resync_out`, F4-Aktion **„Welt neu abgleichen (S12.6)“** unter *F4 → Diagnose → Werkzeuge* (`2 s` Anti-Spam-Cooldown) und Block `Resync (S12.6)` in `diag-*.txt`.

## Reproduzierbare Prüfung

```powershell
# Unit-Tests (Codec, Fuzzing, 2x-DESYNC-Hysterese, 15-s-Cooldown, 30-%-Loss-Entity-Heilung):
.\build\s124\Release\coretest.exe

# 2-Prozess-UDP-Test (10 % Paketverlust + 20 ms Latenz, ephemerer Port 0):
python -I tools/test-resync.py build/s124
```
