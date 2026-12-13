# S3.5 & S3.6 · Türen, Tore, Pickups & zerstörbare Objekte

Stand: 2026-12-13 · [Masterplan](masterplan.md) · [Engine-/ABI-Befunde](research/welt-props.md) · [Spieltests WP01–WP06](live-tests.md#s35--s36-türen-pickups-und-objekte-port-27329-konzept)

---

## 1. Architektur & Protokoll (`Ev::WorldProp = 21`)

Beide Säulen teilen sich das vorab reservierte zuverlässige Ereignis **`Ev::WorldProp = 21`** (`core/include/luzlink/worldprops.h`, `core/src/worldprops.cpp`) mit sechs klar getrennten Sub-Operationen (`WorldPropOp`):

| `WorldPropOp` | Säule | Richtung | Drahtgröße | Zweck |
|---|---|---|---|---|
| `DoorUpdate (0)` | S3.5 | Host ↔ Gast | 35 B | Einzelne geänderte Tür (`uint64_t doorId`, cm-Anker, `openRatio ∈ [-1, 1]`, Flags, `byHost`, `epoch`, `timeMs`) |
| `DoorSnapshot (1)` | S3.5 | Host → Gast | `4 + 32·N` B (`N ≤ 64`) | Vollabzug aller aktiven Tür-Overrides bei Beitritt und Wiederverbindung |
| `PickupClaim (2)` | S3.6 | Nicht-Besitzer → Besitzer | 25 B | Anspruch auf ein geteiltes S3.1-`Thing::Pickup` (`netId`, `claimSeq`, `timeMs`, Spielerposition) |
| `PickupGrant (3)` | S3.6 | Besitzer → Partner | 31 B | Einmalige, autoritative Vergabe (`netId`, `winner`, `PickupKind`, `itemHash`, `amount`, `pos`) |
| `PickupDeny (4)` | S3.6 | Besitzer → Anfrager | 10 B | Ablehnung (`AlreadyTaken`, `NotOwned`, `TooFar`, `Invalid`) |
| `PropBroken (5)` | S3.6 | Besitzer → Partner | 23 B | Zerstörtes Fragment eines geteilten S3.1-`Thing::Object` (`netId`, `partIndex`, `pos`) |

Alle Decoder prüfen exakt auf Mindest-/Exaktlänge, gültige Enum-Bereiche, `doorId != 0`, `netId != 0`, Weltgrenzen (`|pos| <= 50.000 m`), Ratio-Grenzen (`[-10000, +10000]`), `count <= 64` (ohne Duplikate im Snapshot) und `amount <= 10.000.000`.

---

## 2. S3.5 · Türen, Tore, Schranken

- **Interaktions- & Schadens-Watchlist (null Bulk-Lock-Faults):** Statt verbotener Bulk-Scans (`_GET_OBJECT_FROM_DOOR_HASH`) sammelt `WorldPropController` (`plugin/worldprops.cpp`) konkrete Tür-Objekte aus:
  1. S2.4-Türinteraktionen (`PED::IS_PED_OPENING_DOOR` / `PED::_GET_PED_INTERACTION_ENTITY` / `GestureReader::localObject`),
  2. freiem Zielen (`GET_ENTITY_PLAYER_IS_FREE_AIMING_AT`),
  3. Schadens-/Kollisionsquellen an Spieler oder Auto (`GET_LAST_ENTITY_TO_DAMAGE_ENTITY`),
  4. bereits geteilten S3.1-Objekten.
  Jedes Objekt wird in `O(1)` per `_GET_DOOR_FROM_ENTITY` (`0x00D31BCE46639701`) auf seine **volle 64-Bit-`doorId`** abgebildet und in eine Watchlist (max. 64 Türen) aufgenommen, die mit `5 Hz` gepollt wird (`< 0,1 ms`/Tick).
- **64-Bit-ABI & persistente Setter:** Alle Door-Natives werden direkt über `lh::invoke<...>(kHash, doorId64, ...)` aufgerufen (kein 32-Bit-`Hash`-Abschnitt!). `_REQUEST_DOOR_FLAGS(id, TRUE, 1, 0, 0)`, `_SET_DOOR_LOCK_STATE`, `_SET_DOOR_OPEN_RATIO(..., 2)` und `_CLOSE_DOOR` wirken persistent und sind damit immun gegen die ~17–21 Hz VODKA-Skript-Tickrate.
- **Konfliktauflösung & Autorität:**
  - **Normale Türen:** Last-Writer-Wins über monotone `epoch` pro Tür; bei Gleichstand gewinnt der Host (`byHost`), gefolgt von neuerem Zeitstempel. Eine **400-ms-Echo-Sperre** verhindert Ping-Pong nach dem Anwenden eines fremden Updates.
  - **Missions-Türen (`kDoorFlagMission`):** Strikt Host-autoritativ — der Gast kann sie lokal weder überschreiben noch per manipuliertem Paket beim Host erzwingen.
  - **64er-Ringtabelle & Reconnect-Snapshot:** Übersteigen aktive Overrides 64 Türen, verdrängt die Ringtabelle die älteste Nicht-Missions-Tür. Bei Reconnect (`keepDoors = true`) bleiben alle 64 Einträge erhalten und gehen beim Beitritt als `DoorSnapshot` an den Gast. Ist eine Tür noch außerhalb der Streaming-Reichweite, wird ihre Anwendung zwischengespeichert (`deferredDoorApplies_`) und automatisch nachgeholt, sobald der Spieler `< 120 m` herankommt.

---

## 3. S3.6 · Objekte, Pickups, Beute (+ `OV-07`)

- **Schutz fremder Pickup-Kopien:** Jede gespawnte oder übergebene S3.1-`Thing::Pickup`-Kopie wird in `plugin/shared.cpp` sofort mit `BLOCK_PICKUP_FROM_PLAYER_COLLECTION(e, TRUE)`, `SET_PICKUP_NOT_LOOTABLE(e, TRUE)` und `PREVENT_COLLECTION_OF_PORTABLE_PICKUP(e, TRUE, TRUE)` gegen unkoordinierte lokale Selbst-Entnahme geschützt.
- **Owner-First-Vergabe (genau einmal):**
  - Nähert sich der Nicht-Besitzer einer sichtbaren `Thing::Pickup`-Kopie (`<= 2,0 m`), sendet `WorldPropSync` gedrosselt (`500 ms` Retry, `3 s` Verfall) ein `PickupClaim`.
  - Der S3.1-Besitzer prüft Besitz, noch nicht vergebene `NetId` (128er-Dedup-Ring `awardedRing_`) und Distanz (`<= 8,0 m` Latenz-Toleranz). Der erste gültige Anspruch gewinnt einmalig `PickupGrant`, der Besitzer entfernt die S3.1-Entity sofort (`SharedWorld::removeById`), und jeder spätere oder doppelte Anspruch erhält `PickupDeny::AlreadyTaken`.
  - Hebt der Besitzer sein eigenes Pickup zuerst lokal auf, meldet `claimLocalOwnedPickup` denselben `PickupGrant` an den Partner, sodass die Kopie sofort verschwindet.
- **Typisierte Sofort-Wirkung & S6.4/S7.1-Hook:**
  - `Health`: erhöht lokale LP über `SET_ENTITY_HEALTH` (bis `GET_ENTITY_MAX_HEALTH`).
  - `Armour`: füllt GTA-VI-Körperzonen-Rüstung (`VI_SET_PED_VITAL` `0..5`).
  - `Weapon` / `Ammo`: gibt Waffe per `LuzHook::giveWeapon` bzw. Munition per `SET_PED_AMMO_BY_TYPE` (`kAddReasonDefault = 0xE4DF46D5`).
  - `Cash`: ruft den optionalen `CashGrantHook` (Schnittstelle für S6.4/S7.1-Koop-Profil) auf und zeigt eine Luz-Feed-Meldung, ohne das lokale Spielstand-Bargeld vorzeitig zu verändern.
  - `GenericProp`: löst die Kopie sauber auf und meldet den Fund im Feed.
- **Zerstörbare Objekte (`PropBroken`):** Interagierte dynamische Objekte (`_IS_DYNAMIC_OBJECT`) werden in S3.1 übernommen. Bricht ein geteiltes `Thing::Object` beim Besitzer (`HAS_OBJECT_BEEN_BROKEN`), sendet `WorldPropSync` einmalig `PropBroken`, und die Remote-Kopie bricht ihr Fragment per `_DAMAGE_OBJECT_FRAGMENT_BY_INDEX`.
- **Behebung von `OV-07` (`plugin/shared.cpp`):** Die S3.3-Gast-Bereinigung schont nun zusätzlich alle Peds in Innenräumen (`INTERIOR::GET_INTERIOR_FROM_ENTITY != 0`) sowie stationäre Scenario-Peds (`PED::IS_PED_USING_ANY_SCENARIO == TRUE`), sodass Laden-Kassierer und Kiosk-Verkäufer unberührt bleiben.

---

## 4. Diagnose, Einstellungen & Reproduzieren

- **F4 → Diagnose → Türen & Pickups (S3.5/S3.6):** Zeigt aktive Türen (`n/64`), Watchlist, ausstehende Streaming-Applies, Tür-Updates/Snapshots/Echo-Unterdrückungen/Konflikte, Pickup-Claims/-Grants/-Denies/-Gewinner sowie zerbrochene Objekte.
- **S1.9-CSV & Snapshot:** Spalten `ev_worldprop_in,ev_worldprop_out` in `netlog-*.csv` sowie eigener `WorldProps (S3.5/S3.6)`-Block in `diag-*.txt`.
- **Einstellungen (`[world]` in `LuzLink.ini`, F4 → Einstellungen & `LuzLink.luz.json`):** `doors`, `pickups`, `objects`, `worldprops_probe`.

```powershell
cmake -S . -B build/s35 -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="../luzhook"
cmake --build build/s35 --config Release
powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/s35
python -I tools/test-worldprops.py build/s35
```
