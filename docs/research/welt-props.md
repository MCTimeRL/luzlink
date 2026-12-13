# Forschung S3.5 & S3.6: Türen, Pickups & zerstörbare Objekte (GTA VI `1.0.2.1`)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (PE-Zeitstempel `1794606036`, Xbox Series `1.0.2.1` unter VODKA).
Alle Handler unten wurden offline mit `python -I ..\luzhook\tools\native_handler.py` geprüft und mit [native-quellen.md](native-quellen.md) abgeglichen.

---

## 1. S3.5 Türsystem (`OBJECT` / Door-System)

### 1.1 Kritischer 64-Bit-`doorId`-ABI-Befund

In `..\luzhook\sdk\inc\natives.h` sind manche Tür-Natives (z. B. `IS_DOOR_CLOSED(Hash p0)` und `_DOOR_SYSTEM_CHECK_ACTION_FLAG(Hash p0, int p1)`) mit 32-Bit-`Hash` deklariert. Die Disassembly-Prüfung zeigt jedoch eindeutig: **Alle GTA-VI-Door-System-Natives arbeiten mit einer vollen 64-Bit-`doorId` (`uint64_t`)!**

- `OBJECT::_GET_DOOR_FROM_ENTITY` (`0x00D31BCE46639701`, Handler `0x03CD1AA0` → `0x03CE29F0`):
  - Eingabe: 16-Byte-`Entity` (`vmovups xmm0, xmmword ptr [rax]`)
  - Ausgabe: `mov qword ptr [rcx], rax` (**volle 64-Bit-`doorId`**, `0` falls kein Tür-Objekt)
- **Konsequenz für LuzLink:** Alle Door-Natives werden in `plugin/worldprops.cpp` direkt per `lh::invoke<...>(kNativeHash, doorId64, ...)` mit `uint64_t` aufgerufen (niemals auf 32-Bit-`Hash` kürzen!).

### 1.2 Verifizierte Door-Natives (100 % persistent — keine `*_THIS_FRAME`-Lücken bei ~17–21 Hz VODKA-Tickrate)

| Native | Hash | Handler / Callee | Verifizierte ABI & Verhalten |
|---|---|---|---|
| `_GET_DOOR_FROM_ENTITY` | `0x00D31BCE46639701` | `0x03CD1AA0` → `0x03CE29F0` | `(Entity) -> uint64_t doorId` (null-sicher, kein Bulk-Lock-Fault) |
| `_HAS_DOOR_BEEN_REGISTERED` | `0xFE4F0AC3A113154B` | `0x03CD37E0` → `0x03CE16F0` | `(uint64_t doorId) -> BOOL` (`rcx = qword ptr [rax]`) |
| `DOOR_SYSTEM_GET_IS_PHYSICS_LOADED` | `0x03F702CB2068322B` | `0x03CD02B0` → `0x03CE3B40` | `(uint64_t doorId) -> BOOL` |
| `_GET_DOOR_TARGET_OPEN_RATIO` | `0xA35FFAE3A19190C1` | `0x03CD1C10` → `0x03CE2930` | `(uint64_t doorId) -> float` (liest FP16 `[door + 0xEE]`, `vcvtph2ps`, `0.0f` bei null) |
| `IS_DOOR_CLOSED` | `0xEEBA5EB63ACE1175` | `0x03CD3FE0` → `0x03CE1310` | `(uint64_t doorId) -> BOOL` (liest aktuelles Ist-Ratio FP16 `[door + 0xEA]` und vergleicht `|r| < eps`) |
| `_IS_DOOR_OPEN` | `0x53E6C6D4AD58F0D5` | `0x03CD4040` → `0x03CE12A0` | `(uint64_t doorId, float threshold) -> BOOL` |
| `_IS_BROKEN_DOOR` | `0xDD4AA653EA2F8271` | `0x03CD3A80` → `0x03CE1560` | `(uint64_t doorId) -> BOOL` (prüft `([door + 0x34] & 0x280000) == 0x80000`) |
| `_GET_DOOR_IS_FLAG_SET` | `0x582304C39FD40485` | `0x03CD1B50` → `0x03CE2990` | `(uint64_t doorId, uint64_t flag) -> BOOL` (liest `[door + 0x38]`, null-sicher) |
| `_REQUEST_DOOR_FLAGS` | `0x395269F19E3F424E` | `0x03CD5FF0` → `0x017CA540` | `(uint64_t doorId, BOOL scripted, int flagsToSet, int flagsMask, int flagsExtra) -> void`; persistent, zum Aufschließen `(id, TRUE, 1, 0, 0)` (bestätigt in VISE `world-doors-1.0.2.1.md`) |
| `_SET_DOOR_LOCK_STATE` | `0x1DE879FD25AF2169` | `0x03CD6E00` → `0x03CDE040` | `(uint64_t doorId, int state) -> void` (schreibt `[door + 0x10]` persistent) |
| `_SET_DOOR_OPEN_RATIO` | `0xD86113579EC79365` | `0x03CD6E50` → `0x0208DA80` | `(uint64_t doorId, float ratio, BOOL requestDoor, int flags) -> void` (`flags = 2` persistent, null-sicher über `0x017CA600`) |
| `_CLOSE_DOOR` | `0xA1F27C0D57E673AA` | `0x03CCE670` → `0x05DAD990` | `(uint64_t doorId, BOOL force, int flags) -> void` |

### 1.3 Verbotene Muster (Freeze-/Blacklist-Schutz)

- `_GET_OBJECT_FROM_DOOR_HASH` (`0x99F2649F4A35382E`) und Bulk-Door-Scans dürfen **niemals** in Schleifen gerufen werden (Lock-Fault friert alle Spielskripte ein; [native-quellen.md](native-quellen.md) §2.A).
- Stattdessen nutzt LuzLink eine **Interaktions- & Schadens-Watchlist** (max. 64 aktive Türen): S2.4-Türinteraktion (`PED::IS_PED_OPENING_DOOR` + `PED::_GET_PED_INTERACTION_ENTITY`), freies Zielen (`GET_ENTITY_PLAYER_IS_FREE_AIMING_AT`) sowie letzte Schadensquelle an Spieler/Auto (`GET_LAST_ENTITY_TO_DAMAGE_ENTITY`) liefern ein konkretes `Entity`, das per `_GET_DOOR_FROM_ENTITY` in `O(1)` auf seine `doorId64` abgebildet wird. Die Watchlist wird mit `5 Hz` gepollt (`< 0,1 ms` pro Tick).

---

## 2. S3.6 Pickups & zerstörbare Objekte

### 2.1 Verifizierte Pickup- & Object-Natives

| Native | Hash | Handler / Callee | Verifizierte ABI & Verhalten |
|---|---|---|---|
| `BLOCK_PICKUP_FROM_PLAYER_COLLECTION` | `0x8F449242470AF9DF` | `0x04C17810` → `0x04C19250` | `(Entity, BOOL) -> void` (setzt Pickup-Flag `0x2B` persistent; null-sicher für reguläre Props) |
| `SET_PICKUP_NOT_LOOTABLE` | `0x0DE5F3C56D17809F` | `0x04C17930` → `0x04C19110` | `(Entity, BOOL) -> void` (persistent; sperrt lokale Selbst-Entnahme auf fremden S3.1-Pickup-Kopien) |
| `PREVENT_COLLECTION_OF_PORTABLE_PICKUP` | `0x91D6BFDC6D5104A0` | `0x04C160F0` → `0x04C1CFD0` | `(Entity, BOOL, BOOL) -> void` (sperrt tragbare Pickups) |
| `DOES_PICKUP_EXIST` | `0x52BF8B2E503E358A` | `0x04C12F20` → `0x04C20390` | `(Entity) -> BOOL` |
| `DOES_PICKUP_OBJECT_EXIST` | `0x0825515C26104924` | `0x04C12F80` → `0x04C20320` | `(Entity) -> BOOL` |
| `REMOVE_PICKUP` | `0x5132D54DCD772753` | `0x04C16310` → `0x04C1CC90` | `(Entity) -> void` |
| `HAS_OBJECT_BEEN_BROKEN` | `0xB633BC1D754048F3` | `0x04C13EE0` → `0x04C1EB80` | `(Entity, BOOL) -> BOOL` (erkennt zerstörte Fragmente an geteilten `Thing::Object`-Props) |
| `_DAMAGE_OBJECT_FRAGMENT_BY_INDEX` | `0x406466F555530CC3` | `0x04C12D80` → `0x04C20410` | `(Entity, int partIndex) -> void` (zerbricht Fragment `0` an einer Remote-Kopie bei `PropBroken`) |
| `_IS_DYNAMIC_OBJECT` | `0x1FC35DBBC3E4B1EF` | `0x03CD40A0` → `0x05DAD610` | `(Entity) -> BOOL` |
| `_HAS_OBJECT_BEEN_DAMAGED` | `0x025CAFF2ACF09065` | `0x04C13F50` → `0x04C1EB40` | `(Entity) -> BOOL` |
| `GET_CLOSEST_OBJECT_OF_TYPE` | `0xB6C9BC961EBC05DD` | `0x04C132F0` → `0x04C20020` | `(Entity, float, uint64_t model64, BOOL, BOOL, BOOL) -> Entity` — **Achtung: Arg 2 (`[rax + 0x18]`) ist 64-Bit-Modellschlüssel!** |
| `WEAPON::SET_PED_AMMO_BY_TYPE` | `0xEE189281A02E1E0F` | `0x04A90910` → `0x05BEBE90` | `(Entity, Hash ammoType, int amount, Hash addReason)` (`kAddReasonDefault = 0xE4DF46D5`) |

### 2.2 Verifizierte `OV-07`-Schutz-Natives (Gast-Ambient-Bereinigung in `plugin/shared.cpp`)

| Native | Hash | Handler / Callee | Zweck |
|---|---|---|---|
| `INTERIOR::GET_INTERIOR_FROM_ENTITY` | `0xA89B909E4BE89767` | `0x03E85E00` → `0x007BA550` | `(Entity) -> int` (`!= 0` → Ped in Innenraum/Laden, von S3.3-Gast-Bereinigung ausnehmen) |
| `PED::IS_PED_USING_ANY_SCENARIO` | `0x7F07AEBCA854B5CF` | `0x0445FC30` → `0x020F3240` | `(Entity, BOOL) -> BOOL` (`TRUE` → ruhender Laden-Kassierer/Kiosk-Scenario-Ped, schonen) |
