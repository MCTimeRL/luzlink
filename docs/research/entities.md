# Forschung: Geteilte Entities (S3.1) — GTA VI 1.0.2.1 (Build 1794606036)

Stand: 2026-12-13. Alle unten genannten Native-Signaturen, Speicherlayouts und Wertbereiche wurden offline direkt an
`game_scarlett_master.exe` (Build `1794606036`) mit `dev/luzhook/tools/native_handler.py` verifiziert (kein Raten aus
GTA-V-Dokumentation).

---

## 1. Einheitliches RAGE-VI-Managed-Value-Array (3 Subsysteme)

GTA VI liefert mehrere Listen-Natives **nicht** mehr über GTA-V-artige Flachpuffer (`int buf[N]` mit `buf[0] = size`),
sondern über dasselbe interne RAGE-VI-Managed-Value-Array (Allokator `0xAEB590`, Push `0xE5EEE0`):

| Offset | Typ | Bedeutung |
|---|---|---|
| `+0x08` | `uint32_t` | Anzahl Elemente (`count`) |
| `+0x0C` | `uint32_t` | Kapazität (`capacity`) |
| `+0x10` | `uint32_t` | Elementgröße in Bytes (`stride`) |
| `+0x14` | `uint8_t` | Flags (`bit 0 == 0` → Elemente liegen direkt inline ab `+0x28`) |
| `+0x28` | `uint8_t[count * stride]` | Inline-Elemente |

**GC-Write-Barrier-Prüfung:** Alle drei Out-Pointer-Natives prüfen vor dem Schreiben der Card-Table explizit, ob die
übergebene Zieladresse innerhalb des Managed Heaps liegt (`[0xABCE1E8 .. +0x1000000]`). Ein normaler Stack-Zeiger
(`uint64_t arrPtr = 0; &arrPtr`) überspringt die Card-Table sauber und ist im laufenden Skript-Fiber (sofort vor dem
nächsten `scriptWait` unter SEH ausgelesen) 100 % sicher.

| Subsystem | Native | Hash | Übergabe | `stride` | Element-Layout |
|---|---|---|---|---|---|
| **Ped-Outfits (S2.6 / S3.1)** | `MISC::_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` | `0x21657BA953693A3B` | Rückgabewert `uint64_t` | `16` | `{u32 kit, u32 variant, u32 flags, u32 extra}` |
| **Fahrzeug-Mods (S3.1)** | `VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE` | `0xA94B764BC661FD57` | `(Vehicle, uint64_t* outArr)` | `4` | `uint32_t modItemHash` (aus `CVehicleModComponent` `[+0x304]/[+0x308] → [item+0x20]`) |
| **Nahe Peds (S3.1)** | `PED::GET_PED_NEARBY_PEDS` | `0x8173B594DC070A03` | `(Ped, uint64_t* outArr, int ignorePedType)` | `16` | `Entity {u64 a, u64 b}` (über `0x1FBBAC0`) |
| **Nahe Fahrzeuge (S3.1)** | `PED::GET_PED_NEARBY_VEHICLES` | `0x05DEF27D30079634` | `(Ped, uint64_t* outArr)` | `16` | `Entity {u64 a, u64 b}` (über `0x1FBBAC0`) |

> **Wichtig:** Würde man `GET_PED_NEARBY_PEDS` oder `GET_PED_NEARBY_VEHICLES` wie in GTA V mit einem flachen
> `int[32]`-Array aufrufen, überschreibt GTA VI die ersten 8 Bytes mit dem Managed-Array-Zeiger!

---

## 2. Fahrzeug-Aussehen, Lack & Tuning in GTA VI

### 2.1 Verifizierte echte Natives (alle über `CVehicleModComponent` `0x4E68150` / `0x4EC8C40`)

GTA VI vereinheitlicht Fahrzeug-Lack, Felgen, Karosserieteile, Liverys und Tuning über das neue **Vehicle-Mod-Item-System**
(analog zum Ped-Kit-System aus S2.6):

- **`VEHICLE::_GET_CURRENT_VEHICLE_ITEM(Vehicle)` (`0xDE8970004F3DF5DE` → `0x4AB3520`):**
  Liest `[modComp + 0x2E0]` → `uint32_t` aktueller Basis-/Preset-Hash des Fahrzeugs (`0`, falls keiner).
- **`VEHICLE::_GET_MOD_ITEMS_ON_VEHICLE(Vehicle, uint64_t* outArr)` (`0xA94B764BC661FD57` → `0x4AB04A0`):**
  Liest alle angelegten Mod-Item-Hashes aus `[modComp + 0x304]` (Anzahl) und `[modComp + 0x308]` (Item-Pointer-Array,
  Hash bei `[item + 0x20]`) in ein `stride=4`-Managed-Array. Bei `outArr != 0` wird das bestehende Array per `0x3DE0440`
  geleert, bei `0` neu über `0xAEB590` angelegt.
- **`VEHICLE::_APPLY_VEHICLE_PRESET_BY_HASH(Vehicle, int presetHash)` (`0x6641A3E95C5A9BCF` → `0x4ABD8E0` → `0x3815BE0`):**
  Prüft `presetHash` per Binärsuche in der Preset-Tabelle `[0xA922F18]` und wendet das Preset an (ungültige/0-Hashes sind
  ein sicherer No-Op).
- **`VEHICLE::_ADD_MOD_ITEM_TO_VEHICLE(Vehicle, int modItem)` (`0xF8D9720AB9633C40` → `0x4ABE000` → `0x3D1E490`):**
  Prüft `modItem` per Binärsuche im Mod-Item-Register `[0xAB83EB8]` (`[item + 0x20] == modItem`) und rüstet das Teil bzw.
  den Lack/die Felge direkt an `CVehicleModComponent` aus (sicherer No-Op bei unbekanntem Hash).
- **`VEHICLE::_REMOVE_MOD_ITEM_FROM_VEHICLE(Vehicle, int modItem)` (`0xBAF45734DD937C4E` → `0x4AA5360` → `0x3D1E200`):**
  Entfernt ein zuvor ausgerüstetes Mod-Item sauber (wichtig für `Life::Update`, z. B. beim Entfernen eines Spoilers oder
  Umlackieren ohne Respawn).
- **`VEHICLE::SET_VEHICLE_MOD_KIT(Vehicle, int kit)` (`0x3A33F4F946FA55EE` → `0x4A9CCF0`):**
  **Achtung:** Anders als in GTA V (`0` zum Aktivieren) lehnt GTA VI `kit <= 0 && kit != -1` explizit ab
  (`test esi, esi; setle cl; cmp esi, -1; setne dl; test cl, dl; jne ret`)! Nur `-1` oder positive/Hash-Werte wirken.
- **`VEHICLE::GET_VEHICLE_DIRT_LEVEL(Vehicle)` (`0x08DEC77710F86AAA` → `0x4AAC0E0`) & `SET_VEHICLE_DIRT_LEVEL(Vehicle, float)` (`0x116EA2F58A73CB9F` → `0x5E8B700`):**
  Lesen/schreiben `[0x4EC8C40 + 0xA4]`. **Achtung:** Wertebereich ist in GTA VI strikt **`[0.0f, 1.0f]`**
  (`[0x5FC6ED8] = 1.0f`, nicht GTA V `0..15`!). Werte `< 0` oder `> 1` werden verworfen.
- **`VEHICLE::GET_VEHICLE_PLATE_TYPE(Vehicle)` (`0x326D86CE4371B078`):** Liest über `0x4E68150`.
- **`VEHICLE::GET_IS_VEHICLE_ENGINE_RUNNING` (`0xD33613CFE552CF8A`) / `SET_VEHICLE_ENGINE_ON` (`0x3465D18749B305EB`):**
  Motorstatus (für laufende / abgestellte geteilte Autos).
- **`VEHICLE::IS_VEHICLE_SIREN_ON` (`0x2BD8340A7E0612F6`) / `SET_VEHICLE_SIREN` (`0xBF8DB1700AE93DC1`):**
  Sirenenstatus (Einsatzfahrzeuge).
- **`VEHICLE::SET_VEHICLE_LIGHTS` (`0x6AD351829D60F5F1`):** Lichtmodus (`0` normal, `1` aus, `2`/`3` an).

### 2.2 Falsche Freunde in `natives.h` (NICHT aufrufen!)

| Name in `natives.h` | Hash | Tatsächliches Verhalten in 1.0.2.1 |
|---|---|---|
| `GET_VEHICLE_COLOURS` | `0x9CD285459F2C40F9` | Ist **`_GET_VEHICLE_DIMENSIONS`**! Liest `[entity + 0x40..0x50]` (Matrix/Bounding-Box-Vektoren). Aufruf mit `int*` würde den Stack zerschießen! |
| `GET_NUMBER_OF_VEHICLE_COLOURS` | `0xED2A9000E44053EB` | Ist `GET_NUM_BREAKABLE_VEHICLE_LOCK_OBJECTS` (`0x5082FA0`). |
| `SET_VEHICLE_EXTRA` | alias `_ACTIVATE_VEHICLE_FLAG_OVERRIDE` | Nur `exe-behaviour-medium`, nicht als Extra-Toggle gesichert. |
| `SET_VEHICLE_LIVERY` | alias `_PROTECT_VEHICLE_SIMULATION_FLAGS` | Niedrige Schätzung, nicht für Liverys aufrufen! |

---

## 3. Modellprüfung (64-Bit-Falle in `natives.h`!)

In `dev/luzhook/sdk/inc/types.h` ist `typedef uint32_t Hash;` definiert, GTA-VI-Modellschlüssel sind jedoch **64-Bit**
(`uint64_t`, z. B. Lucia `0x6B13B6B43F959856`). Die Maschinenbefehle der Streaming-Natives lesen alle eine **volle
64-Bit-Zelle** (`mov rcx, qword ptr [rax]` → `0xBF810`):

| Native | Hash | Geprüftes Bit in `CBaseModelInfo` | Aufruf |
|---|---|---|---|
| `STREAMING::IS_MODEL_VALID` | `0xF848F103C6D37271` | `0xBF810` → Index `!= 0x3FFFFF` | **`lh::invoke<BOOL>(hash, model64)`** |
| `STREAMING::IS_MODEL_IN_CDIMAGE` | `0x8E930071290C4928` | identisch (`0x166AE10`) | **`lh::invoke<BOOL>(hash, model64)`** |
| `STREAMING::IS_MODEL_A_VEHICLE` | `0xD21824F5CAB09D98` | `(byte[info + 0x99] & 7) == 5` | **`lh::invoke<BOOL>(hash, model64)`** |
| `STREAMING::IS_MODEL_A_PED` | `0x292E82253C0F6216` | `(byte[info + 0x99] & 7) == 6` | **`lh::invoke<BOOL>(hash, model64)`** |
| `STREAMING::_IS_MODEL_AN_OBJECT` | `0xF3059961D8B11E46` | `0xE2A370` / `(byte[info + 0x52] & 2) != 0` | **`lh::invoke<BOOL>(hash, model64)`** |

> **Falle behoben:** Ein Aufruf über `STREAMING::IS_MODEL_VALID(static_cast<Hash>(model))` schneidet die oberen 32 Bit ab
> und liefert für 64-Bit-Modelle immer `FALSE`. LuzLink ruft alle fünf direkt mit `uint64_t` über `lh::invoke` auf.

---

## 4. Interaktions-Auslöser, Missionen & Ped-Status

- **`ENTITY::IS_ENTITY_A_MISSION_ENTITY(Entity)` (`0xB24B442EEC7E6F09` → `0x20843F0`):**
  Prüft `(dword[entity + 0xE8] & 0x380000) == 0x180000`. Damit erkennt der Host zuverlässig Skript-/Missions-Entities
  (S8.3-Vorbereitung) — eigene Kopien und Spieler-/Lead-Peds werden vorab über Handle- und Modell-Guards ausgeschlossen.
- **`ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY(Entity victim, Entity attacker, BOOL, BOOL)` (`0xEEBC537984918413` → `0x20844C0`):**
  Erkennt in Kombination mit `GET_PED_NEARBY_PEDS` / `GET_PED_NEARBY_VEHICLES` gezielt NPCs und Fahrzeuge, die **ich**
  beschossen, geschlagen oder angefahren habe, ohne normalen Umgebungsverkehr (S3.3) anzufassen.
- **`ENTITY::IS_ENTITY_TOUCHING_ENTITY(Entity a, Entity b)` (`0xB3C37BDC65DCFB59`):**
  Erkennt Rempler/Kollisionen mit dem eigenen Fahrzeug.
- **`PED::SET_PED_INTO_VEHICLE(Ped, Vehicle, int seat)` (`0x61E3F9C208A4F29D` → `0x4C03010`):**
  Setzt geteilte Ped-Kopien exakt auf denselben Sitz (`-1` Fahrer, `0..14` Beifahrer) in das zugehörige geteilte Fahrzeug.
- **`PED::IS_PED_DEAD_OR_DYING(Ped, BOOL)` (`0x7736AFC7CCE82124`):**
  Liefert `1` auch bei ungültigem Handle — immer nach `DOES_ENTITY_EXIST` prüfen.
- **`PED::IS_PED_RAGDOLL` (`0xA7E3A4AAB81B1688` → `(dword[+0x4AC] & 0xF) == 6`)**, **`PED::IS_PED_FLEEING` (`0xC7E07B7D44331FF4` → `bit 7 @ +0x3C1`)**, **`PED::IS_PED_IN_COMBAT(Ped, Entity{})` (`0x9959D871B7A60E03` → `0x50A0E20` mit `target == 0` für beliebigen Gegner)**.
- **Spawn-Winkeleinheiten (`dev/luzhook/src/spawn.cpp`):**
  `spawnPed` nutzt **Radiant** (wie `GET_ENTITY_HEADING`), `spawnVehicle` nutzt **Grad** (wie `GET_ENTITY_ROTATION.z`).

---

## 5. LuzHook-SDK-Bridge + Hot-Reload-Fallback

Analog zu S2.6 (`getPedOutfitKits` / `applyPedOutfitKits`) stellt LuzHook jetzt drei weitere build-unabhängige,
SEH-geschützte SDK-Helfer bereit (`dev/luzhook/src/outfit.cpp` & `sdk/inc/main.h`):

1. `getVehicleModItems(Vehicle veh, uint32_t* outItems, int maxItems, uint32_t* outBaseItem)`
2. `applyVehicleModItems(Vehicle veh, uint32_t baseItem, const uint32_t* items, int count)` (inkl. Diff-Entfernen über `_REMOVE_MOD_ITEM_FROM_VEHICLE` + Hinzufügen über `_ADD_MOD_ITEM_TO_VEHICLE` + `_APPLY_VEHICLE_PRESET_BY_HASH`)
3. `getNearbyEntities(Ped center, BOOL vehicles, Entity* out, int maxOut)` (liest das `stride=16`-Managed-Array von `GET_PED_NEARBY_PEDS` bzw. `GET_PED_NEARBY_VEHICLES`)

`LuzLink.asi` löst alle drei (genau wie die Outfit-Bridge) dynamisch per `GetProcAddress(GetModuleHandleW(L"LuzHook.dll"), ...)`
auf und fällt nahtlos auf einen identischen SEH-Direktpfad zurück, falls `vodka` noch mit einer älteren `LuzHook.dll` läuft.

---

## 6. Im Spiel noch zu bestätigen (Live-Tests E09–E12)

1. Welche konkreten Mod-Item-Hashes `_GET_MOD_ITEMS_ON_VEHICLE` für Straßenfahrzeuge vs. getunte Autos liefert (über
   `[entities] probe=1` im `LuzHook.log` sichtbar).
2. Ob `_APPLY_VEHICLE_PRESET_BY_HASH` vor `_ADD_MOD_ITEM_TO_VEHICLE` bei Lackwechseln sofort ohne Frame-Verzögerung greift
   oder beim ersten Apply noch gestreamte Assets nachlädt (wie bei Ped-Kits löst das Retry-Backoff bei Bedarf nach).
3. Wie viele Missions-Entities in einer typischen Story-Mission im 140-m-Radius gleichzeitig aktiv sind (`[entities] missions=1`).
