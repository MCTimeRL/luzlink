# S9.2 Innenräume & RAGE-Portal-Tracker-Refresh + S9.3 Nebenaktivitäten parallel

Dieses Dokument beschreibt die Architektur, das Protokoll, die Engine-Absicherung und die Bedienung der Säulen **S9.2 (Innenräume & RAGE-Portal-Tracker-Refresh)** und **S9.3 (Nebenaktivitäten parallel)** in LuzLink.

- **Offline-Engine-Verifikation:** [`docs/research/presence.md`](research/presence.md) (alle 14 Natives gegen `game_scarlett_master.exe` `1.0.2.1` Build `1794606036` per Disassembly geprüft)
- **Wire-Slot (verbindlich laut `docs/richtlinien.md` §2):** `Ev::Presence = 25` (zuverlässiger Kanal)
- **INI-Sektion & Manifest:** `[world]` (`interiors`, `portal_refresh`, `side_activities`, `presence_probe`)
- **Live-Test-Port:** `27335` (`PR01–PR06` in [`docs/live-tests.md`](live-tests.md#s92--s93-innenräume-portal-tracker--nebenaktivitäten-parallel-port-27335-konzeptpresencemd))

---

## 1. Kernproblem & Designziele

### S9.2 — Innenräume & RAGE-Portal-Tracker-Refresh

In RAGE (GTA V & GTA VI) besitzt jede Entity einen **Portal-Tracker** (`CEntityDrawHandler` / interior proxy attachment), der bestimmt, aus welchem Raum (Room) eines Interior-MLOs sie sichtbar gerendert wird. Wenn eine fremde Puppe per `SET_ENTITY_COORDS` über eine Türschwelle in einen Innenraum bewegt wird, passiert zweierlei:

1. **Unterschiedliche lokale Interior-IDs:** Dynamische Interior-Handles (`int`) können sich zwischen Host und Gast je nach Streaming-Reihenfolge unterscheiden. Darum überträgt `Ev::Presence` **sowohl** die Weltkoordinaten `pos` **als auch** `interiorId` und `roomKey`. Der Empfänger löst den Innenraum immer koordinatenbasiert per `INTERIOR::GET_INTERIOR_AT_COORDS(pos)` auf (mit `IS_VALID_INTERIOR`-Fallback).
2. **Unsichtbare Puppe hinter Türschwellen (Portal-Culling):** Ohne explizite Portal-Aktualisierung bleibt die Puppe im Außenwelt-Portal hängen und wird unsichtbar gerendert, sobald der lokale Spieler den Raum betritt oder zwischen Räumen wechselt.

**Lösung in LuzLink (`PresenceSync` + `PresenceController`):**
- **Vorladen (`PIN_INTERIOR_IN_MEMORY`):** Sobald der Partner einen Innenraum betritt (`InteriorEnter`), pinnt der lokale Client dessen koordinatenaufgelösten Innenraum vorab im Speicher und prüft asynchron auf `IS_INTERIOR_READY` (ohne den Skript-Fiber zu blockieren).
- **Portal-Tracker-Refresh:** Sobald der Innenraum bereit ist (oder bei jedem `InteriorRoomChange`, beim eigenen Betreten desselben Innenraums, bei Puppen-Respawn im Innenraum oder manuell über F4), führt `PresenceController` die vollständige, offline-verifizierte Sequenz auf der Partner-Puppe aus:
  1. `INTERIOR::FORCE_ROOM_FOR_ENTITY(puppet, localInterior, roomKey)`
  2. `INTERIOR::RETAIN_ENTITY_IN_INTERIOR(puppet, localInterior)`
  3. `ENTITY::RESET_ENTITY_ALPHA(puppet)`
  4. `ENTITY::SET_ENTITY_VISIBLE(puppet, TRUE, FALSE)`
- **Türschwellen-Schutz & SyncMonitor:**
  - `250 ms` Debounce gegen Türschwellen-Flackern (`kPortalDebounceMs`).
  - `1000 ms` Cooldown zwischen Portal-Refreshes (`kPortalRefreshCooldownMs`).
  - `1500 ms` SyncMonitor-Stummschaltung (`kPortalMuteWindowMs`) rund um Innenraum-/Raumwechsel, damit kurze Tür-Animationen oder Teleport-Übergänge keinen falschen `DESYNC` melden.
- **Garantierte Aufräumung:** Beim Verlassen des Innenraums (`InteriorExit`), Sitzungsende, Verbindungsabbruch oder `Einfg`-Hot-Reload werden `CLEAR_ROOM_FOR_ENTITY(puppet)` und `UNPIN_INTERIOR(pinnedLocalInterior)` garantiert ausgeführt — kein Innenraum bleibt im RAM hängen.

### S9.3 — Nebenaktivitäten parallel

Beide Spieler können im Freeroam jederzeit **unabhängig und parallel** eigenen Nebenaktivitäten nachgehen (z. B. Host fährt Straßenrennen in Vice Beach, während der Gast auf den Keys angelt oder an einer Bar/Arcade-Aktivität teilnimmt), **ohne** dass ein Spieler aus seiner Aktivität gerissen wird:

- **Nicht-Eingriff (Non-Interference):** Keine Zwangs-Synchronisation von Solo-Szenarien/Minispiel-Skripten und kein automatischer Teleport. `TASK::IS_PED_USING_ANY_SCENARIO(me, FALSE)` erkennt lokale Szenarien (`1000 ms` Start- / `800 ms` End-Debounce) und pausiert automatisch während aktiver Story-Missionen (`missionActive == true`).
- **Manuelle Aktivitäten & Ergebnisse:** Über **F4 → Sitzung** können beide Spieler ihre aktuelle Nebenaktivität wählen (`StreetRace`, `Sports`, `HuntingFishing`, `ArcadeBar`, `Gym`, `Minigame`, `FreeroamEvent`, `Scenario`), unabhängig starten/beenden und beim Abschluss das Ergebnis (`ActivityResult` mit Punktestand/Sieg-Flag) im Feed teilen.
- **Optionale 30-s-SkyCam-Einladungen:** Mit **F4 → Sitzung → Partner zu Aktivität einladen (S9.3)** sendet ein Spieler eine optionale Einladung (`ActivityInvite`, `30 s` Ablaufzeit mit überlaufsicherem `timeDiff`-Check). Nimmt der Partner an (`ActivityInviteReply`), fliegt ihn `SkyCam` (`flyToPosition`) sanft direkt zur Aktivität; lehnt er ab oder ignoriert die Einladung, läuft seine eigene Aktivität völlig ungestört weiter.

---

## 2. Protokoll (`Ev::Presence = 25`)

Alle Ereignisse laufen zuverlässig und bounds-geprüft über `Ev::Presence = 25` (`core/include/luzlink/presence.h`, `core/src/presence.cpp`):

| `PresenceOp` | Wert | Zweck | Relevante Felder |
|---|---:|---|---|
| `InteriorEnter` | `1` | Spieler betritt Innenraum | `seq`, `interiorId`, `roomKey`, `pos` |
| `InteriorRoomChange` | `2` | Spieler wechselt Raum über Türschwelle | `seq`, `interiorId`, `roomKey`, `pos` |
| `InteriorExit` | `3` | Spieler kehrt in die Außenwelt zurück | `seq`, `interiorId`, `pos` |
| `ActivityState` | `4` | Nebenaktivität gestartet / aktualisiert / beendet | `seq`, `activity`, `flags` (`Active`, `Isolated`, `Manual`), `interiorId`, `pos`, `label` (<= 48 B) |
| `ActivityInvite` | `5` | 30-s-SkyCam-Einladung zu Aktivität/Innenraum | `seq`, `inviteId`, `activity`, `interiorId`, `pos`, `label` |
| `ActivityInviteReply` | `6` | Einladung angenommen (`kPresFlagAccepted`) oder abgelehnt | `seq`, `inviteId`, `flags` |
| `ActivityResult` | `7` | Aktivität abgeschlossen (Punkte + Sieg-Flag) | `seq`, `activity`, `flags` (`Won`), `score`, `label` |

- **Deduplizierung:** 32-Einträge-Ringpuffer (`(op << 24) ^ seq`) verhindert doppelte Anwendung bei Paket-Retransmits unter Verlust.
- **Bounds & Fuzzing:** Unbekannte `op` (`0` oder `> 7`), ungültige `SideActivityKind` (`> 8`), unbekannte Flag-Bits (`flags & ~0x1F`), `label > 48 B`, abgeschnittene oder nachlaufende Bytes werden strikt verworfen.

---

## 3. Einstellungen (`settings\LuzLink.ini` & `manifests/LuzLink.luz.json`)

Sektion `[world]`:

| Schlüssel | Standard | Bedeutung |
|---|---:|---|
| `interiors` | `1` | S9.2 Innenraum-Sync & Vorladen (`PIN_INTERIOR_IN_MEMORY`) |
| `portal_refresh` | `1` | S9.2 RAGE-Portal-Tracker-Refresh (`FORCE_ROOM_FOR_ENTITY` + `RETAIN_ENTITY_IN_INTERIOR` + `RESET_ENTITY_ALPHA`) |
| `side_activities` | `1` | S9.3 Parallele Nebenaktivitäten, 30-s-SkyCam-Einladungen & Ergebnis-Feed |
| `presence_probe` | `0` | Ausführliches Diagnose-Log in `LuzHook.log` für Pins, Portal-Refreshes und Aktivitäten |

---

## 4. Diagnose, F4-UI & Verifikation

- **S1.9 `TrafficLog` / CSV (`netlog-*.csv`):** `EvKind::Presence` mit Spalten `ev_pres_in,ev_pres_out`.
- **`diag-*.txt`:** Abschnitt `Interiors & Activities (S9.2/S9.3)` mit lokalem/Partner-Innenraum, `same`, Pin-Zustand (`pin`, `rdy`, `in`, `out`), Eintritten, Raumwechseln, Portal-Refreshes, aktiven Aktivitäten (`actL`/`actP`, `par`), Einladungen, Ergebnissen und blockierten Duplikaten.
- **F4-Karte:**
  - **Sitzung:** Einladung annehmen (Flug per SkyCam), Nebenaktivität wählen/starten/beenden, Partner einladen, Partner-Portal-Tracker manuell auffrischen.
  - **Diagnose:** Zeile **Innenräume & Nebenaktivitäten (S9.2/S9.3)** mit Detail-Inspektor.
  - **Einstellungen (`[world]`):** Schalter für Innenraum-Sync, Portal-Tracker-Refresh und parallele Nebenaktivitäten.
- **Automatisierte Tests:**
  - `tests/presence.inc` in `coretest.exe` (Codec-Roundtrip für alle 7 Ops, 500× Truncation/Trailing/Fuzz, S9.2 Enter/Room/Refresh/Exit, S9.3 Parallel + 30-s-Wrap-Expiry + Ergebnis, 30 % Paketverlust über verschlüsseltes `Link` + `SimNet` + CSV).
  - `fakepeer --scenario presence` + 2-Prozess-UDP-Test [`tools/test-presence.py`](../tools/test-presence.py) (ephemerer Port `0`, 10 % Verlust + 25 ms Latenz).
