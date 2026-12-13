# S3.1 · Geteilte Entities (0.13.0)

Vollständiger Stand vom 13.12.2026 für [Säule 3](masterplan.md). Verifizierte GTA-VI-1.0.2.1-ABIs stehen in
[research/entities.md](research/entities.md).

## Verantwortung und Identität

- Die Engine kennt lokale 16-Byte-Referenzen. Ausschließlich der Adapter im Skript-Fiber ([shared.cpp](../plugin/shared.cpp))
  übersetzt sie in 16-Bit-Netz-IDs und zurück. Keine Adresse und kein Handle verlässt den Rechner.
- Jede Verbindung beginnt leer. Host und Gast vergeben fortlaufend IDs aus getrennten Hälften (`1..0x7FFF` Host,
  `0x8001..0xFFFF` Gast), `0` ist ungültig. Eine ID bleibt auch nach Besitzübergabe gleich und wird bis zum
  Verbindungswechsel nicht wiederverwendet.
- **Kapazität & Prioritäts-Schutz:** Bis zu **128 geteilte Einträge pro Seite** (`EntitySync::kPerSide = 128`, 256 gesamt).
  Prioritätsstufen (`Prop < Interacted < Mission < PlayerVehicle`): Bei voller Tabelle verdrängt ein wichtigeres
  Ereignis (z. B. Spieler-Auto oder Missions-Entity) sauber ein niedriger priorisiertes, nicht gepinntes Prop statt
  abgewiesen zu werden. Gepinnte Missions-Entities werden nie verdrängt.
- **Übernahme-Auslöser (ohne Umgebungsverkehr S3.3):**
  - Eigenes Fahrzeug & Fahrzeug beim Einsteigen (`PlayerVehicle`) inkl. aller Insassen (Fahrer & Beifahrer).
  - Ziel beim freien Zielen, Entitäten die Spieler oder Fahrzeug beschädigt haben.
  - Begrenzter Nearby-Scan (5 Hz über `getNearbyEntities` / `GET_PED_NEARBY_PEDS` & `GET_PED_NEARBY_VEHICLES`, SEH-geschützt):
    übernimmt gezielt Peds/Fahrzeuge, die **ich** angeschossen, geschlagen oder gerammt habe (`HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY` /
    `IS_ENTITY_TOUCHING_ENTITY`).
  - **Missions-Entities (Host, S8.3-Vorbereitung):** Mit `[entities] missions=1` teilt der Host nahe `IS_ENTITY_A_MISSION_ENTITY`-Peds
    und -Fahrzeuge automatisch als Host-gebundene (`kDescMission` / `pinned`) Entities. Hauptfiguren (`kLeadA`/`kLeadB`),
    Puppe, `Body`-Peds und Spieler-Peds sind strikt ausgeschlossen.
- **64-Bit-Modellprüfung:** Hauptfiguren und `0` sind immer gesperrt. Neben `spawnlist.h` prüft der Adapter unbekannte
  Missions- oder Weltmodelle direkt mit den 64-Bit-Streaming-Natives (`IS_MODEL_VALID` / `IS_MODEL_IN_CDIMAGE` /
  `IS_MODEL_A_VEHICLE` / `IS_MODEL_A_PED` / `_IS_MODEL_AN_OBJECT`, direkt mit `uint64_t` aufgerufen).

## Volle Beschreibung & Nachrichten

| Nachricht | Transport | Wirkung |
|---|---|---|
| `Create` (0) | zuverlässig | Vollbild mit Beschreibung (`Description`: Art, 64-Bit-Modell, Flags, Fahrzeug-Preset/Mod-Items/Schmutz/Tint/Kennzeichentyp bzw. Ped-Outfit-Hash + bis 128 `OutfitKit`-Einträge) und erster Probe. Burst-Pacing (`maxReliablePerTick = 8`). |
| `Hide` (1) | zuverlässig | Kopie entfernen, Bindung des Besitzers und Identität für Rückkehr behalten. |
| `Delete` (2) | zuverlässig | Endgültig austragen, auch nach `Hide`. |
| `Ask` / `Deny` (3/4) | zuverlässig | Kopie bittet um Besitz; Besitzer lehnt ab bei `pinned` (Mission), besetztem Fahrersitz, totem Ped oder Ped im Fahrzeug. |
| `Give` / `Confirm` (5/6) | zuverlässig | Letzter Stand vom bisherigen Besitzer, nächste Epoche, Bestätigung vom neuen Besitzer. |
| `Update` (7) | zuverlässig | Aktualisiert `Description` (Fahrzeug-Mods, Lack/Preset, Schmutz, Ped-Outfits, Missions-Flag) am laufenden Objekt **ohne Respawn** (`descVersion` steigt). |
| `Msg::Entity` (9) | neuester Zustand | ID, Epoche, Senderzeit, Position, Geschwindigkeit, Drehung + bei Fahrzeugen Lenkung, Sitz-Bitmaske & `vehFlags` (Motor, Licht, Sirene, Tot, Handbremse); bei Peds Gangart, `pedFlags` (Tot, Ragdoll, Flucht, Kampf, Hände hoch, Im Fahrzeug) sowie optional `vehicleId` + `seat`. |

- Leere Mod- oder Kit-Listen belegen auf dem Draht **0 Zusatzbytes** (`kDescHasVehicleMods` / `kDescHasPedKits` bleiben aus).
- Fahrzeug-Mod-Items und Ped-Outfit-Kits werden vor Versand und nach Empfang kanonisch sortiert, dedupliziert, von `0`
  bereinigt und auf maximal 128 Einträge begrenzt.

## Besitzwechsel, Ped-Bewegung & Härtung

- **Fahrzeuge:** Steigt der Partner auf den Fahrersitz (`-1`) einer fremden Kopie, fordert er automatisch Besitz an.
  Der bisherige Besitzer prüft Fahrersitz und übergibt per `Give` → `Confirm`. Auch ein ursprünglich lokales
  Engine-Auto wird nach Übergabe korrekt geschützt (Mission-Entity + unverwundbar) und bei späterem `Hide`/`Delete`
  sauber aufgeräumt (solange der lokale Spieler nicht darin sitzt).
- **Ped-Distanz-Übergabe (Hysterese):** Mit `[entities] ped_handoff=1` übernimmt der Partner freie, lebende
  geteilte Peds zu Fuß automatisch, sobald der Besitzer > 35 m entfernt und der Partner < 20 m nah ist (2 s Haltezeit,
  5 s Cooldown gegen Ping-Pong). Missions-Entities (`kDescMission`) bleiben strikt beim Host.
- **Ped-Wiedergabe:**
  - Sitz in geteiltem Fahrzeug (`kPedFlagInVehicle`): exakte Sitzplatzierung per `SET_PED_INTO_VEHICLE` im zugehörigen
    geteilten Fahrzeug.
  - Tot/Ragdoll: sauberer Kollaps ohne sofortiges Wiederaufstehen.
  - Zu Fuß: bewährte Puppen-Bewegung (`TASK_GO_TO_COORD_ANY_MEANS` + sanfte Geschwindigkeits- und Blickkorrektur +
    Hände-hoch-Task), damit NPCs echt gehen/rennen statt zu rutschen.

## Sichtbarkeit, Diagnose & Einstellungen

- **Interessenbereich:** 140 m Eintritt, 150 m Austritt (10-m-Hysterese).
- **S1.9-Abgleich (`Census`):** Stabiler 64-Bit-Hash über ID, Epoche, absoluten Besitzer und `descriptionDigest`
  (inkl. Fahrzeug-Mods und Ped-Kits).
- **F4 → Diagnose → Geteilte Welt (S3.1):** Live-Übersicht über Anzahl (`aktiv/gesamt`, eigene/Partner, Autos/Peds/Objekte/Pickups/Missionen,
  Aussehen-Treffer, Übergaben, `Life::Update`, Census-Hash, Bridge-Modus `LuzHook-SDK`/`Direkt-Fallback` und Spawn-Fehler),
  zudem vollständiger Block in `diag-*.txt` und CSV-Zähler (`entity_in/out`, `ev_entity_in/out`).
- **Einstellungen (`[entities]` in `LuzLink.ini` & `LuzLink.luz.json`):** `enabled`, `missions`, `ped_handoff`,
  `appearance`, `probe`.

## Abnahme

- Offline in [tests/entities.inc](../tests/entities.inc) (`coretest.exe`): Codec-Fuzzing für Mods, Kits, `Life::Update`,
  Ped-Flags/Sitz, Fahrzeug-Flags, 128-Kapazität + Prioritäts-Eviction, Burst-Pacing, Missions-Pinning, Ped-Distanz-Handoff
  mit Cooldown, Verlust/Duplikate/Vertauschung und Wiederaufbau.
- Live-UDP mit zwei verschlüsselten `fakepeer`-Instanzen in [tools/test-entities.py](../tools/test-entities.py):
  `entity`+`takeover`, `entities`, `crowd` (50 Dinge) und `convoy`+`handoff` (getuntes Auto + `Life::Update` + Beifahrer-Ped
  + gepinntes Missions-Ped + automatische Ped-Übergabe).
- Spieltests `E01–E12` in [live-tests.md](live-tests.md#s31-gemeinsame-welt).
