# Prüfung der Natives mit unsicherem Namen & S12.10-Disassembly-Audit (2026-12-13)

Anlass: `_GET_VEHICLE_STEERING_ANGLE` (`0x44C7D18B3358FD04`, nur „exe-behaviour-medium“) stürzte im Spiel zweimal auf echten Autos nach einem `nullptr`-Lookups (`0x04EC2D10`) ab; wegen des globalen Handler-Spinlocks `[0x0AAD44E0]` (`call 0x4b40` / `jmp 0x4d9dab0`) blockierten alle Spiel-Threads bis zum RAGE-Watchdog-Crash `30,8 s` später (`larp-image+0x29E0880`, OV-14 / OV-17).

Im Rahmen von **Phase 0 / S12.10** wurde der komplette Plugin-Bestand mit `tools/audit-natives.py --strict-abi --json build/hardening/native-audit.json` gegen `../luzhook/src/native_table.inc` und `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036`, Disassembly `--depth 2`) geprüft.

## Gesamtergebnis (`audit-natives.py --strict-abi`)

- **Gescannte Plugin-Dateien:** `68`
- **Aufrufstellen gesamt:** `1.337` (`+ 368 nativeExists(...)`)
- **Eindeutige aufgerufene Native-Hashes:** `439`
  - `>= corroborated`: `288`
  - `< corroborated` (riskant): `151`
  - `*_THIS_FRAME`-Natives: `7`
- **Nicht aufgelöste Aufrufstellen:** `0`
- **Blacklist-Treffer (`docs/richtlinien.md` §4):** `0`
- **Quellcode-ABI-Warnungen (32-Bit-Modelle / fehlendes `alignas(16)` / unsicheres Alignment):** `0`
- **Disassembly-Abdeckung (`game_scarlett_master.exe`, `--depth 2`):** `439 / 439` (alle `439` rufen im Prolog `[0x0AAD44E0]` auf)
  - ECS-Component-Lookup `0x04EC2D10`: `1` (`VEHICLE::SET_VEHICLE_HANDBRAKE` `[corroborated]`, zusätzlich in `safe_ecs.h` via `canSetVehicleHandbrake` vor-geprüft)
  - `unguarded_derefs`-Hinweise unter `< corroborated`: `23` (alle überprüft und über ECS-Vorbedingungen, ScriptThreadTable-Guards oder SEH-Ersatzleser abgesichert)
  - Ausgerichtete SIMD-Pointer-Schreiber (`alignas(16)` geprüft): `234`
  - Multi-Cell-Rückgaben: `38`

## Bekannte Ausfälle, Falsch-Aliase & lockfreie ECS-Ersatzleser

- **Entfernt wegen Crash / Watchdog-Freeze (`0x04EC2D10`):**
  - `_GET_VEHICLE_STEERING_ANGLE` (`0x44C7D18B3358FD04`) und `SET_VEHICLE_STEER_BIAS` (`0x04EC2D10`-Risk) vollständig aus `shared.cpp` entfernt.
- **Lockfreie SEH-ECS-Leser in [`plugin/safe_ecs.h`](../../plugin/safe_ecs.h) (ohne Spinlock `[0x0AAD44E0]`):**
  - `_GET_CURRENT_VEHICLE_ITEM`: ersetzt durch `ecs::readCurrentVehicleItemSafe(veh)` (`shared.cpp`; dem SDK-Bridge-Aufruf `getVehMods` wird `nullptr` für `outBase` übergeben, sodass auch eine ältere `LuzHook.dll` niemals ungeschützt aufruft).
  - `GET_VEHICLE_DIRT_LEVEL`: ersetzt durch `ecs::readVehicleDirtLevelSafe(veh, dirt)` (`shared.cpp`).
  - `_IS_PED_A_COP`: ersetzt durch `ecs::isPedACopSafe(ped)` (`robbery.cpp`, `shared.cpp`, `vehowner.cpp`).
  - `_GET_DOOR_FROM_ENTITY` (`0x00D31BCE46639701` faultet nach `call 0x135EE10` auf Nicht-Türen): ersetzt durch `ecs::getDoorFromEntitySafe(obj)` (`worldprops.cpp`, verifiziert gegen `OBJECT::_HAS_DOOR_BEEN_REGISTERED`).
  - `SET_MISSION_FLAG`-Lesen beim Start (`0x98F84A8`): Baseline lockfrei über `ecs::safeReadVal` (`mission.cpp`).
  - Tier-/Umgebungs-Guards: `ecs::isAnimalSafe`, `ecs::isDangerousAnimalSafe` (`0x78CFC908AAEA8DE0`), `ecs::isLargeAnimalSafe` (`0xCE42637BF7010096`), `ecs::hasScriptThreadTable()` (`[rax+0x248]`), `ecs::canUsePedSeat`, `ecs::canUsePedIntelligence`, `ecs::canUsePedSky`, `ecs::canApplyOutfitCollection`, `ecs::canUsePedKitData`, `ecs::canUsePedWetness`, `ecs::canMutateVehModItems`, `ecs::canSetVehicleHandbrake`, `ecs::canQueryLawVehicle`, `ecs::canQueryVehicleWindow`, `ecs::canSetTyresCanBurst`, `ecs::canDamageObjectFrag`.
- **Falsch zugeordnete Aliase (deaktiviert / ersetzt):**
  - `CLEAR_PED_LAST_DAMAGE_BONE` ist in GTA VI `_CLEAR_PED_PATH_PROFILE_OVERRIDE` (entfernt aus `damage.cpp` und `game.cpp`).
  - `_IS_PED_CURRENT_WEAPON_SILENCED` ist `_IS_PED_CURRENT_WEAPON_HOLSTERED` (deaktiviert).
  - Harmlose Aliase (`PLAYER_ID`, `GET_SELECTED_PED_WEAPON`, `TASK_START_SCENARIO_IN_PLACE`, `_GET_DEFAULT_AMMO_TYPE_FOR_WEAPON`, `_GET_LAST_DAMAGE_DEALT_BY_ENTITY`, `_GET_WANTED_LAST_KNOWN_POSITION`) inhaltlich bestätigt.

## Gezielte Prüfung der Hochfrequenz-, Fahrzeug-, Tier- und `unguarded_deref`-Natives (`< corroborated`)

### 1. Explizit im Disassembly geprüfte Fahrzeug- & Tier-Natives (`shared.cpp`, `vehdetail.cpp`, `safe_ecs.h`)

| Hash | Name (`native_table.inc`) | Confidence | Disasm-Befund | Absicherung im Code |
|---|---|---|---|---|
| `0x2BD8340A7E0612F6` | `VEHICLE::IS_VEHICLE_SIREN_ON` | `inferred-medium` | `ug=0`, `sa=1` | Vorbedingung `DOES_ENTITY_EXIST` + `IS_ENTITY_A_VEHICLE` in `shared.cpp` / `vehowner.cpp` |
| `0x67AB7A0838693A63` | `_UNNAMED::_GET_LIGHTS_STATE` | `rage.tools iter1-medium` | `ug=0`, `sa=1` | `alignas(16)`-Puffer, existiert/Fahrzeug geprüft (`shared.cpp`, `vehdetail.cpp`) |
| `0x326D86CE4371B078` | `VEHICLE::GET_VEHICLE_PLATE_TYPE` | `inferred-medium` | `ug=2` (`0x4F014B0` → `+0x1c`, `0x389AB0` → `+0x30`), `sa=2` | Nur einmal bei Fahrzeug-Adoption/`readDescription` (budgetiert max. 1/Tick) auf existentem `CVehicle` mit gethrotteltem Retry (`shared.cpp`) |
| `0x7B4F18B61EF608EC` | `_UNNAMED::_GET_VEHICLE_WINDOW_TINT` | `rage.tools iter1-medium` | `ug=0`, `sa=1` | Nur auf validiertem Fahrzeug in `readDescription` (`shared.cpp`) |
| `0x1A222320871FDED3` | `_UNNAMED::_IS_LAW_ENFORCEMENT_VEHICLE` | `rage.tools exe-behaviour-medium` | `ug=0`, `sa=1` | Vorbedingung `ecs::canQueryLawVehicle(v)` + `nativeExists` (`shared.cpp`, `vehowner.cpp`) |
| `0x78CFC908AAEA8DE0` | `ENTITY::_GET_IS_DANGEROUS_ANIMAL` | `rage.tools estimate low` | `ug=0`, `sa=1` | Gekapselt in `ecs::isDangerousAnimalSafe` nach Tier-Check (`safe_ecs.h`, `shared.cpp`) |
| `0xCE42637BF7010096` | `ENTITY::_GET_IS_LARGE_ANIMAL` | `rage.tools estimate low` | `ug=0`, `sa=1` | Gekapselt in `ecs::isLargeAnimalSafe` nach Tier-Check (`safe_ecs.h`) |

### 2. Alle 23 `< corroborated`-Natives mit `unguarded_deref`-Disassembly-Muster

| Hash | Name | Confidence | Disassembly (`depth <= 2`) | Absicherung / Vorbedingung |
|---|---|---|---|---|
| `0x0368842118780FA2` | `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` | `guide` | `call 0x2EB75F0` → `[rax]` | Nur nach `nativeExists` + gültigem Ped/Inventory-ID-Check (`_INVENTORY_GET_INVENTORY_IS_VALID`) |
| `0x1FC35DBBC3E4B1EF` | `_UNNAMED::_IS_DYNAMIC_OBJECT` | `rage.tools iter1-medium` | `call 0x4E8F3D0` → `vmovaps [rax]`, `0x55DB994` | Nur nach `DOES_ENTITY_EXIST` + `IS_ENTITY_AN_OBJECT` (`shared.cpp`) |
| `0x21657BA953693A3B` | `MISC::_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` | `vi-natives` | `call 0x4F61F30` → `[rax+0x248]` / `[rdi+0x250]` | Vorbedingung `ecs::canUsePedKitData(ped)` + `hasScriptThreadTable`-Kontext (`appearance.cpp`) |
| `0x277BE279758C4C86` | `_UNNAMED::_GET_PED_INTERACTION_ENTITY` | `rage.tools iter1-medium` | `call 0x4DA10F0` → `[rax+0x660]` | Vorbedingung `ecs::canUsePedIntelligence(p)` (`gestures.cpp`, `worldprops.cpp`) |
| `0x326D86CE4371B078` | `VEHICLE::GET_VEHICLE_PLATE_TYPE` | `inferred-medium` | `0x4F014B0` / `0x389AB0` | Existenz-/Typ-Check, nur einmal in `readDescription` (`shared.cpp`) |
| `0x395269F19E3F424E` | `CAM::_APPLY_CONTROL_FLAG_UPDATE` | `scout-high` | `call 0x55DB994` → `[rax+8]` | Im Script-Kontext nach `nativeExists` + gültigem Tür-/Prop-Ziel (`worldprops.cpp`) |
| `0x3C0878C4D64CF2F8` | `MAP::_GET_WAYPOINT_COORDS` | `guide` | Tail-Jump `0x22ADAB0` auf `0xD8A760` (OV-14) | Nur wenn `IS_WAYPOINT_ACTIVE() != 0`, `Vector3` auf Stack (`comms.cpp`, `storycoop.cpp`) |
| `0x3F1794613C2B48AB` | `PED::_CHANGE_PED_STAMINA` | `guide` | `call 0x4DF8430` → `[rax+0x40]` | Nur auf validem lokalem Player-Ped (`body.cpp`) |
| `0x49EC11AA34BD501D` | `PED::_GET_PED_MAX_STAMINA` | `guide` | `call 0x4E59150` → `[rax+0x2b]` | Nur auf validem lebendigem Ped (`body.cpp`, `game.cpp`) |
| `0x4CEEDCC24AA10604` | `CAM::_REVOKE_SCREEN_FADE_OUT` | `vi-natives` | `call 0x4D9C140` → `[rax+0x10]` | Nur nach `nativeExists`, gekoppelt an aktiven `curtainActive_`-Zustand (`storycoop.cpp`) |
| `0x5729033625EDA6F2` | `AUDIO::_IS_CUTSCENE_PLAYING` | `rage.tools iter1-medium` | `call 0x4F61F30` → `[rax+0x248]` | Hart gegated durch `ecs::hasScriptThreadTable()` (`body.cpp`, `mission.cpp`, `storycoop.cpp`) |
| `0x6E60C14FB1196778` | `AUDIO::CREATE_ANIM_SCENE` | `rage.tools exe-behaviour+list` | `call 0x4F61F30` → `[rax+0x248]` | Hart gegated durch `ecs::hasScriptThreadTable()` + `_IS_ANIM_SCENE_REGISTERED` (`storycoop.cpp`) |
| `0x76C5574A88A5E358` | `PED::_GET_PED_STAMINA` | `guide` | `call 0x4DF8430` → `[rax+0x40]` | Nur auf validem lebendigem Ped (`body.cpp`, `game.cpp`) |
| `0x8F449242470AF9DF` | `OBJECT::BLOCK_PICKUP_FROM_PLAYER_COLLECTION` | `guide-order-conflict` | `call 0xA54D90` → `[rax+0x20]` | Nur direkt auf von LuzLink erzeugter Pickup-Kopie in `protectRemotePickupCopy` (`shared.cpp`) |
| `0x9021C1961FBF4B10` | `_UNNAMED::GET_LOCAL_PLAYER_AIM_STATE` | `rage.tools model-verified-medium` | `call 0x19F8490` → `[rax]` | Nur bei aktivem lokalem `PLAYER_PED_ID()` (`game.cpp`) |
| `0xA94B764BC661FD57` | `_UNNAMED::_GET_MOD_ITEMS_ON_VEHICLE` | `rage.tools exe-ghidra-adjudicated` | `call 0x51A42F0` → `[rax+8]` | `alignas(16)`-Pointer, `ManagedArray`-Header (`count @ +0x08`, `stride @ +0x10`, `flags @ +0x14`) SEH-gelesen (`shared.cpp`) |
| `0xBAF45734DD937C4E` | `_UNNAMED::_REMOVE_MOD_ITEM_FROM_VEHICLE` | `rage.tools exe-ghidra-adjudicated` | Tail-Jump `0x3D1E200` / `0x4E68150` | Vorbedingung `ecs::canMutateVehModItems(veh)` (`shared.cpp`) |
| `0xC6083B9EAAA46238` | `_UNNAMED::_GET_WANTED_INCIDENT_FOR_PED` | `rage.tools exe-behaviour-medium` | `call 0x81740` → `[rax]` | Nur bei validem Ped (`wanted.cpp`) |
| `0xD4074D363491668F` | `_UNNAMED::_FORCE_SET_PED_ARMOUR_ON_BODY_PART` | `rage.tools exe-ghidra-medium` | `call 0x2B84B60` → `[rax+0x10]`, `0x4E59150` | Nur bei validem Player-Ped nach `nativeExists` (`shops.cpp`) |
| `0xD72BDB9D71FB0122` | `AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE` | `guide-order-conflict` | `call 0x7D20B0` → `[rax+8]` | `alignas(16)` `uint8_t p[0x60]` Request-Struct, Speech-Context-Hash ohne externen String (`game.cpp`) |
| `0xEF280E0ED5DFF234` | `_UNNAMED::_GET_IS_PED_SPOTTED_BY_LAW` | `rage.tools estimate low` | `call 0x81740` → `[rax]` | Nur nach `nativeExists` + gültigem Player-Ped (`robbery.cpp`, `wanted.cpp`) |
| `0xF9D89F596FC8A650` | `CAM::_INITIATE_SCREEN_FADE_OUT` | `vi-natives` | `call 0x4D9C140` → `[rax+0x10]` | Nur nach `nativeExists` im Curtain-Fallback (`storycoop.cpp`) |
| `0xFE57F85A8AD78DFE` | `PED::_SET_PED_DAMAGE_CLEANLINESS` | `guide` | `call 0x4EF4040` → `[rax+8]` | Gültiger existenter Ped + `nativeExists` (`appearance.cpp`) |

### 3. `*_THIS_FRAME`-Multiplikatoren & Engine-Reset-Verhalten (`shared.cpp`)

Bei `~18 Hz` VODKA-Skript-Tickrate (~3–4 Render-Frames pro Skript-Tick) würden reine `*_THIS_FRAME`-Natives zwischen den Ticks auf `1.0` zurückspringen, weil der Engine-Render-Reset folgende Globals überschreibt:
- `0x03D84ECC9F9C8B14` (`SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME`), `0x6F1E15F3E06E2BBB` (`SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME`) → `0xA4A7D14`
- `0xC729E2B501205689` (`SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME`) → `0xA4A7D20`
- `0x48E24B3273B0167D` (`_SET_VEHICLE_DENSITY_MULTIPLIER_ON_ROADS_THIS_FRAME`) → `0xA4A7D18`
- `0x20E10293D13ADD21` (`SET_PED_DENSITY_MULTIPLIER_THIS_FRAME`) → `0x6DD5880`
- `0x1DF591DA54F2AAC0` (`_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME`) → `0x6DD5888`
- `0x5E3FC76785AA9EBC` (`SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME`) → `0x6DD588C`

Daher setzt `SharedWorld::applyDensityCaps` in `plugin/shared.cpp` persistente Upper-Caps (`_SET_VEHICLE_DENSITY_MULTIPLIER_CAP` `0x5500241FDEFFE663`, `_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER` `0x370CEFE995818886`) und räumt beide beim Shutdown / Hot-Reload über `restoreDensityCaps()` wieder sauber auf.

### 4. Vollständige Prüfliste aller 151 verwendeten Natives unter `corroborated`

Alle `151` eindeutigen Hashes stammen direkt aus `build/hardening/native-audit.json` (`0` nicht aufgelöst, `0` ABI-Warnungen, `0` Blacklist-Treffer; `sa`/`mc`/`ug` = Disassembly-Zähler aus `game_scarlett_master.exe`):

| Hash | Name (`native_table.inc`) | Confidence | `ug/sa/mc` | Primäre Stelle (`plugin/`) |
|---|---|---|---|---|
| `0x0174F4B57710012A` | `PED::_GET_PED_DAMAGE_CLEANLINESS` | `guide` | `0/1/0` | `appearance.cpp:286` |
| `0x0368842118780FA2` | `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` | `guide` | `1/0/0` | `economy.cpp:94` |
| `0x04745BDC452B1AF1` | `OBJECT::GET_OBJECT_TINT_INDEX` | `inferred-medium` | `0/1/0` | `shared.cpp:474` |
| `0x047A20AA90AD25A6` | `PED::_SET_PRESET_OUTFIT_FOR_PED` | `rage.tools estimate low` | `0/1/0` | `appearance.cpp:197` |
| `0x0522993D57192214` | `VEHICLE::IS_VEHICLE_TYRE_BURST` | `inferred-medium` | `0/1/0` | `vehdetail.cpp:171` |
| `0x093C2D7884DFB077` | `PERSCHAR::_FORCE_DESPAWN_PERSCHAR` | `guide` | `0/2/0` | `game.cpp:178` |
| `0x098A5D55219FEBD4` | `VEHICLE::GET_VEHICLE_DOOR_ANGLE_RATIO` | `rage.tools model-verified` | `0/1/0` | `vehdetail.cpp:188` |
| `0x0A91EC79125A3413` | `GRAPHICS::_ANIMPOSTFX_STOP_STACKHASH_POSTFX` | `guide` | `0/0/0` | `presentation.cpp:246` |
| `0x0AD17D3FEACC4526` | `_UNNAMED::_GET_WANTED_LAW_INCIDENT_POSITION` | `rage.tools exe-ghidra-medium` | `0/2/1` | `wanted.cpp:245` |
| `0x0B9CD4714F596CF2` | `ENTITY::_GET_LAST_AMOUNT_OF_DAMAGE_FROM_ENTITY` | `rage.tools exe-ghidra-medium` | `0/2/0` | `damage.cpp:242` |
| `0x0EDAF24C4F42011D` | `_UNNAMED::_IS_FLASHLIGHT_ON_WEAPON_OBJECT` | `rage.tools exe-behaviour-medium` | `0/1/0` | `shops.cpp:537` |
| `0x12D191DEF700EF66` | `WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH` | `guide` | `0/0/0` | `body.cpp:155` |
| `0x1561A233A564614A` | `VEHICLE::SET_VEHICLE_INDICATOR_LIGHTS` | `inferred-medium` | `0/1/0` | `vehdetail.cpp:294` |
| `0x191D55E268D66BAE` | `ENTITY::_GET_ENTITY_APPEARANCE_HASH` | `rage.tools iter2-medium` | `0/0/0` | `appearance.cpp:178` |
| `0x19790927DA74AB5D` | `TASK::TASK_SET_CROUCH_MOVEMENT` | `rage.tools context+layout` | `0/2/0` | `game.cpp:559` |
| `0x1A222320871FDED3` | `_UNNAMED::_IS_LAW_ENFORCEMENT_VEHICLE` | `rage.tools exe-behaviour-medium` | `0/1/0` | `shared.cpp:1718` |
| `0x1C090F3BAF70AFAC` | `TASK::_IS_PED_LOOKING_AT_COORD` | `guide` | `0/1/0` | `game.cpp:1112` |
| `0x1DE879FD25AF2169` | `_UNNAMED::_SET_DOOR_LOCK_STATE` | `rage.tools exe-ghidra-consensus-3` | `0/0/0` | `worldprops.cpp:191` |
| `0x1DF591DA54F2AAC0` | `PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `guide` | `0/0/0` | `shared.cpp:1133` |
| `0x1FC35DBBC3E4B1EF` | `_UNNAMED::_IS_DYNAMIC_OBJECT` | `rage.tools iter1-medium` | `2/1/0` | `shared.cpp:1002` |
| `0x20E10293D13ADD21` | `PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME` | `inferred-medium` | `0/0/0` | `shared.cpp:1131` |
| `0x21657BA953693A3B` | `MISC::_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` | `vi-natives` | `2/1/0` | `appearance.cpp:88` |
| `0x2500C6A2BC6DF401` | `_UNNAMED::_UI_IS_MISSION_HUD_ITEM_VISIBLE` | `rage.tools iter1-medium` | `0/0/0` | `mission.cpp:70` |
| `0x277BE279758C4C86` | `_UNNAMED::_GET_PED_INTERACTION_ENTITY` | `rage.tools iter1-medium` | `1/1/1` | `gestures.cpp:138` |
| `0x27977681D72C2E0B` | `_UNNAMED::_GET_DEFAULT_AMMO_LIST_FOR_WEAPON_OBJECT` | `rage.tools exe-ghidra-consensus` | `0/1/0` | `shops.cpp:470` |
| `0x293DE5FCF74F740B` | `WEAPON::SET_PED_INFINITE_AMMO` | `rage.tools context+layout` | `0/1/0` | `game.cpp:1159` |
| `0x2BD8340A7E0612F6` | `VEHICLE::IS_VEHICLE_SIREN_ON` | `inferred-medium` | `0/1/0` | `shared.cpp:553` |
| `0x2D63BC57552DFC2E` | `_UNNAMED::_CREATE_ANIM_CLIP_NODE_FROM_DICTIONARY` | `rage.tools estimate low` | `0/0/0` | `gestures.cpp:288` |
| `0x3210EACB106ACAB4` | `_UNNAMED::_CLEAR_AMBIENT_VEHICLE_RANGE_MULTIPLIER` | `rage.tools exe-behaviour-medium` | `0/0/0` | `shared.cpp:1095` |
| `0x326D86CE4371B078` | `VEHICLE::GET_VEHICLE_PLATE_TYPE` | `inferred-medium` | `2/2/0` | `shared.cpp:485` |
| `0x33332A5EA41F82F3` | `_UNNAMED::_IS_SCENARIO_OCCUPIED` | `rage.tools iter1-high` | `0/0/0` | `gestures.cpp:260` |
| `0x334FA1E99A0A0520` | `AUDIO::_PUSH_ENTITY_RADIO_OVERRIDE` | `rage.tools iter1-medium` | `0/2/0` | `vehicles.cpp:219` |
| `0x370CEFE995818886` | `POPULATION::_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER` | `rage.tools iter2-medium` | `0/0/0` | `shared.cpp:1099` |
| `0x379EC409C764E2E7` | `PED::_IS_PED_PRESSING_HORN` | `rage.tools exe-ghidra-consensus-3` | `0/0/0` | `vehdetail.cpp:206` |
| `0x37C62CA51CFFFBFF` | `_UNNAMED::_SET_INCIDENT_DISPATCH_ENABLED` | `rage.tools exe-ghidra-consensus-3` | `0/0/0` | `wanted.cpp:99` |
| `0x395269F19E3F424E` | `CAM::_APPLY_CONTROL_FLAG_UPDATE` | `scout-high` | `2/0/0` | `worldprops.cpp:194` |
| `0x3AF3ADE13DC2D490` | `PED::SET_PED_DIES_WHEN_INJURED` | `rage.tools model-verified` | `0/0/0` | `downed.cpp:77` |
| `0x3C0878C4D64CF2F8` | `MAP::_GET_WAYPOINT_COORDS` | `guide` | `1/1/1` | `comms.cpp:458` |
| `0x3EBFABE9D5A7677E` | `PED::_GET_PED_SWEAT` | `rage.tools exe-behaviour` | `0/0/0` | `appearance.cpp:282` |
| `0x3F1794613C2B48AB` | `PED::_CHANGE_PED_STAMINA` | `guide` | `1/1/0` | `body.cpp:195` |
| `0x406466F555530CC3` | `OBJECT::_DAMAGE_OBJECT_FRAGMENT_BY_INDEX` | `guide` | `0/1/0` | `worldprops.cpp:420` |
| `0x43D5F41AED047FF0` | `TASK::_SET_NEW_WAYPOINT_AT_COORD` | `rage.tools exe-behaviour-medium` | `0/6/0` | `comms.cpp:266` |
| `0x4750A74C6472A2B3` | `GRAPHICS::_ANIMPOSTFX_PLAY_TAG` | `guide` | `0/0/0` | `presentation.cpp:238` |
| `0x47C1D415A88864AA` | `PED::_IS_PED_INTIMIDATED` | `guide` | `0/0/0` | `robbery.cpp:260` |
| `0x48E24B3273B0167D` | `VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_ON_ROADS_THIS_FRAME` | `rage.tools exe-ghidra-consensus` | `0/0/0` | `shared.cpp:1130` |
| `0x4972AD4AA69BCBDB` | `PED::_IS_PED_CLIMBING_LADDER` | `guide` | `0/0/0` | `game.cpp:219` |
| `0x49EC11AA34BD501D` | `PED::_GET_PED_MAX_STAMINA` | `guide` | `1/0/0` | `body.cpp:147` |
| `0x4A3021953243129D` | `PED::_IS_PED_AIMING` | `rage.tools exe-behaviour-medium` | `0/1/0` | `game.cpp:340` |
| `0x4A3A181499F79EF6` | `PED::IS_PED_DUCKING` | `inferred-medium` | `0/0/0` | `game.cpp:229` |
| `0x4BFEB469A5C1A308` | `STREAMING::REMOVE_IPL` | `inferred-medium` | `0/0/0` | `worldstate.cpp:119` |
| `0x4CEEDCC24AA10604` | `CAM::_REVOKE_SCREEN_FADE_OUT` | `vi-natives` | `1/1/0` | `storycoop.cpp:383` |
| `0x4D5D9DF525455468` | `PED::APPLY_PED_BLOOD_DAMAGE_BY_ZONE` | `inferred-medium` | `0/0/0` | `appearance.cpp:398` |
| `0x4ED9D3B85094E07B` | `_UNNAMED::_REMOVE_ENTITY_RADIO_STATE_OVERRIDE` | `rage.tools iter2-medium` | `0/5/0` | `vehicles.cpp:40` |
| `0x5014CBD0304182E2` | `_UNNAMED::_SET_MOBILE_PHONE_TASK_STATE_FOR_PED` | `rage.tools exe-ghidra-adjudicated` | `0/0/0` | `gestures.cpp:193` |
| `0x513A2986E7829A0C` | `PERSCHAR::_SET_PERSCHAR_SCHEDULE` | `guide` | `0/0/0` | `game.cpp:177` |
| `0x535078529427C5E3` | `VEHICLE::IS_THIS_MODEL_A_PLANE` | `rage.tools model-verified-medium` | `0/0/0` | `vehdetail.cpp:91` |
| `0x5500241FDEFFE663` | `VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP` | `rage.tools exe-behaviour-medium` | `0/0/0` | `shared.cpp:1093` |
| `0x5729033625EDA6F2` | `AUDIO::_IS_CUTSCENE_PLAYING` | `rage.tools iter1-medium` | `1/0/0` | `body.cpp:309` |
| `0x582304C39FD40485` | `_UNNAMED::_GET_DOOR_IS_FLAG_SET` | `rage.tools exe-behaviour-medium` | `0/0/0` | `worldprops.cpp:175` |
| `0x58EB2497FA5FEFF1` | `TASK::_GET_ITEM_INTERACTION_ENTITY_FROM_PED` | `guide` | `0/1/1` | `gestures.cpp:140` |
| `0x5C09919CEC2DCB5D` | `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` | `guide` | `0/1/0` | `economy.cpp:91` |
| `0x6241EB3F464A92E9` | `VEHICLE::_0x6241EB3F464A92E9` | `unnamed` | `0/0/0` | `vehdetail.cpp:92` |
| `0x67AB7A0838693A63` | `_UNNAMED::_GET_LIGHTS_STATE` | `rage.tools iter1-medium` | `0/1/0` | `shared.cpp:551` |
| `0x6C024422F1CAC1EA` | `ENTITY::SET_ENTITY_ANGULAR_VELOCITY` | `inferred-medium` | `0/5/0` | `game.cpp:726` |
| `0x6E20D1C36CF323AE` | `_UNNAMED::SMASH_VEHICLE_WINDOW` | `rage.tools model-verified` | `0/3/0` | `vehdetail.cpp:272` |
| `0x6E60C14FB1196778` | `AUDIO::CREATE_ANIM_SCENE` | `rage.tools exe-behaviour+list` | `3/1/0` | `storycoop.cpp:392` |
| `0x7030AF245D52AA90` | `_UNNAMED::_IS_PED_MOBILE_PHONE_ACTIVE` | `rage.tools exe-ghidra-adjudicated` | `0/0/0` | `gestures.cpp:64` |
| `0x7042B9CCAD69C9EC` | `PLAYER::SET_DISPATCH_COPS_FOR_PLAYER` | `rage.tools model-verified-medium` | `0/0/0` | `wanted.cpp:97` |
| `0x70CEED7D1368EFE5` | `WEAPON::_GET_AMMO_RECOMMENDED_TYPE_FOR_WEAPON` | `guide` | `0/0/0` | `worldprops.cpp:244` |
| `0x73018455AC002583` | `_UNNAMED::_PLAY_VEHICLE_HORN_FOR_DURATION` | `rage.tools iter1-high` | `0/1/0` | `vehdetail.cpp:301` |
| `0x76C5574A88A5E358` | `PED::_GET_PED_STAMINA` | `guide` | `2/1/0` | `body.cpp:146` |
| `0x78CFC908AAEA8DE0` | `ENTITY::_GET_IS_DANGEROUS_ANIMAL` | `rage.tools estimate low` | `0/1/0` | `safe_ecs.h:391` |
| `0x7B4F18B61EF608EC` | `_UNNAMED::_GET_VEHICLE_WINDOW_TINT` | `rage.tools iter1-medium` | `0/1/0` | `shared.cpp:481` |
| `0x7EB4D8252084C7E1` | `_UNNAMED::_ADD_WEAPON_OBJECT_COMPONENTS` | `rage.tools exe-ghidra-medium` | `0/1/0` | `shops.cpp:487` |
| `0x7EBEF0D1E7E88C8D` | `VEHICLE::SET_VEHICLE_TYRE_BURST` | `inferred-medium` | `0/7/0` | `vehdetail.cpp:261` |
| `0x7FB384F8DD8F14DF` | `PLAYER::SET_PLAYER_INVINCIBLE` | `rage.tools model-verified-medium` | `0/0/0` | `downed.cpp:71` |
| `0x85651925A68983A5` | `STREAMING::REQUEST_IPL_HASH` | `guide-order-conflict` | `0/0/0` | `worldstate.cpp:114` |
| `0x88668B8DF3523C56` | `PERSCHAR::_FORCE_SPAWN_PERSCHAR` | `guide` | `0/2/1` | `game.cpp:179` |
| `0x88C97E5E37D82C5F` | `PLAYER::VI_RAISE_PLAYER_WANTED_LEVEL` | `inferred-medium` | `0/0/0` | `body.cpp:199` |
| `0x88EA2F09E464074E` | `VEHICLE::_SET_VEHICLE_DOORS_LOCKED_FOR_PED` | `rage.tools exe-behaviour-medium` | `0/2/0` | `vehowner.cpp:249` |
| `0x897996699400483D` | `AUDIO::_GET_LAST_PLAYED_SPEECH_FOR_PED` | `guide` | `0/0/0` | `game.cpp:1072` |
| `0x8F175D3406300A44` | `PED::_SET_PED_WETNESS_AMOUNT` | `guide` | `0/0/0` | `appearance.cpp:377` |
| `0x8F449242470AF9DF` | `OBJECT::BLOCK_PICKUP_FROM_PLAYER_COLLECTION` | `guide-order-conflict` | `1/3/0` | `shared.cpp:77` |
| `0x8F9A393434BD93EF` | `ENTITY::GET_LAST_ENTITY_TO_DAMAGE_ENTITY` | `rage.tools layout` | `0/1/1` | `game.cpp:648` |
| `0x9021C1961FBF4B10` | `_UNNAMED::GET_LOCAL_PLAYER_AIM_STATE` | `rage.tools model-verified-medium` | `1/0/0` | `game.cpp:341` |
| `0x90ADCA6520866CCA` | `TASK::_GET_SCENARIO_POINT_PED_IS_USING` | `guide` | `0/0/1` | `gestures.cpp:121` |
| `0x90BBF18029130F9D` | `OBJECT::_DESTROY_MOBILE_PHONE_FOR_PED` | `rage.tools exe-behaviour-medium` | `0/0/0` | `gestures.cpp:195` |
| `0x9189233313C710AC` | `VEHICLE::IS_BOAT_ANCHORED` | `rage.tools model-verified` | `0/1/0` | `vehdetail.cpp:212` |
| `0x9351E011CE38F58E` | `PERSCHAR::_GET_PERSCHAR_PED_INDEX` | `guide` | `0/2/1` | `body.cpp:271` |
| `0x9408EC238C9C66B2` | `VEHICLE::SET_VEHICLE_FULLBEAM` | `inferred-medium` | `0/1/0` | `vehdetail.cpp:292` |
| `0x966C9177B27F5C85` | `INVENTORY::_INVENTORY_GET_INVENTORY_IS_VALID` | `vi-natives` | `0/0/0` | `economy.cpp:93` |
| `0x96D7EF6B315A0371` | `_UNNAMED::_IS_SCENARIO_ASSET_VALID` | `rage.tools exe-behaviour-medium` | `0/0/0` | `gestures.cpp:258` |
| `0x9EFA59526A876795` | `MISC::GET_PROJECTILE_OF_PROJECTILE_TYPE_WITHIN_DISTANCE` | `inferred-medium` | `0/1/0` | `gunplay.cpp:53` |
| `0xA0567FFC02A30D36` | `_UNNAMED::_GET_MOBILE_PHONE_STATE_FOR_PED` | `rage.tools exe-behaviour-medium` | `0/0/0` | `gestures.cpp:106` |
| `0xA1F27C0D57E673AA` | `_UNNAMED::_CLOSE_DOOR` | `rage.tools exe-behaviour-medium` | `0/0/0` | `worldprops.cpp:199` |
| `0xA35FFAE3A19190C1` | `_UNNAMED::_GET_DOOR_TARGET_OPEN_RATIO` | `rage.tools exe-behaviour-medium` | `0/0/0` | `worldprops.cpp:166` |
| `0xA39D75E25DCB8010` | `_UNNAMED::_REMOVE_ENTITY_RADIO_OVERRIDE` | `rage.tools exe-ghidra-consensus` | `0/5/0` | `vehicles.cpp:41` |
| `0xA57D0A7C46C570F5` | `MISC::SET_MISSION_FLAG` | `inferred-medium` | `0/0/0` | `mission.cpp:102` |
| `0xA848BFF0F7C2B682` | `ENTITY::_IS_ENTITY_FROZEN` | `guide` | `0/1/0` | `game.cpp:536` |
| `0xA8495F4E84092CC4` | `VEHICLE::SET_HELI_BLADES_SPEED` | `rage.tools model-verified` | `0/2/0` | `vehdetail.cpp:314` |
| `0xA8FED2547BDA3A0F` | `WEAPON::_GET_PED_CURRENT_HELD_WEAPON` | `guide` | `0/0/0` | `body.cpp:156` |
| `0xA94B764BC661FD57` | `_UNNAMED::_GET_MOD_ITEMS_ON_VEHICLE` | `rage.tools exe-ghidra-adjudicated` | `1/1/0` | `shared.cpp:125` |
| `0xAA78625DD2FA8E44` | `TASK::_GET_SCENARIO_POINT_TYPE_PED_IS_USING` | `guide` | `0/0/0` | `gestures.cpp:124` |
| `0xB8122E322D15FD34` | `MAP::_BLIP_OVERRIDE_COLOUR` | `rage.tools estimate low` | `0/0/0` | `comms.cpp:370` |
| `0xB9874E62FB539C94` | `VEHICLE::_0xB9874E62FB539C94` | `unnamed` | `0/0/0` | `vehdetail.cpp:93` |
| `0xBAF45734DD937C4E` | `_UNNAMED::_REMOVE_MOD_ITEM_FROM_VEHICLE` | `rage.tools exe-ghidra-adjudicated` | `1/1/0` | `shared.cpp:163` |
| `0xBF3072E0CFFAE89E` | `PLAYER::IS_PLAYER_CONTROL_ON` | `rage.tools model-verified-medium` | `0/0/0` | `body.cpp:314` |
| `0xBF8DB1700AE93DC1` | `VEHICLE::SET_VEHICLE_SIREN` | `rage.tools model-verified-medium` | `0/1/0` | `shared.cpp:713` |
| `0xC0A55E5736330E13` | `VEHICLE::GET_ENTITY_ATTACHED_TO_TOW_TRUCK` | `inferred-medium` | `0/1/1` | `shared.cpp:1591` |
| `0xC0E4642E65478112` | `_UNNAMED::_SET_MOBILE_PHONE_STATE_FOR_PED` | `rage.tools exe-behaviour-medium` | `0/0/0` | `gestures.cpp:194` |
| `0xC2AFEF69CD5E1C47` | `PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX` | `guide` | `0/0/1` | `body.cpp:303` |
| `0xC6083B9EAAA46238` | `_UNNAMED::_GET_WANTED_INCIDENT_FOR_PED` | `rage.tools exe-behaviour-medium` | `1/0/0` | `wanted.cpp:139` |
| `0xCAF5A18E7A234107` | `_UNNAMED::_IS_AUTO_SAVE_PENDING` | `rage.tools iter1-medium` | `0/0/0` | `body.cpp:317` |
| `0xCCDE4ED762A365A5` | `_UNNAMED::_ARE_ANY_LAW_PEDS_AWARE_OF_PED` | `rage.tools exe-ghidra-consensus-3` | `0/0/0` | `wanted.cpp:239` |
| `0xCE42637BF7010096` | `ENTITY::_GET_IS_LARGE_ANIMAL` | `rage.tools estimate low` | `0/1/0` | `safe_ecs.h:398` |
| `0xD3102DEA56E81C60` | `TASK::_TASK_START_SCENARIO_IN_PLACE_2` | `guide` | `0/7/0` | `gestures.cpp:273` |
| `0xD33613CFE552CF8A` | `_UNNAMED::GET_IS_VEHICLE_ENGINE_RUNNING` | `rage.tools model-verified` | `0/1/0` | `shared.cpp:550` |
| `0xD4074D363491668F` | `_UNNAMED::_FORCE_SET_PED_ARMOUR_ON_BODY_PART` | `rage.tools exe-ghidra-medium` | `2/0/0` | `shops.cpp:259` |
| `0xD72BDB9D71FB0122` | `AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE` | `guide-order-conflict` | `1/2/0` | `game.cpp:1084` |
| `0xD7CA5AE9D45F5198` | `_UNNAMED::IS_THIS_MODEL_A_BICYCLE` | `rage.tools model-verified` | `0/0/0` | `vehdetail.cpp:96` |
| `0xD86113579EC79365` | `_UNNAMED::_SET_DOOR_OPEN_RATIO` | `rage.tools exe-behaviour-medium` | `0/0/0` | `worldprops.cpp:200` |
| `0xD9EE36D7A7D55161` | `PLAYER::SET_PLAYER_CONTROL` | `rage.tools model-verified` | `0/0/0` | `downed.cpp:72` |
| `0xDD4AA653EA2F8271` | `OBJECT::_IS_BROKEN_DOOR` | `rage.tools exe-ghidra-consensus-3` | `0/0/0` | `worldprops.cpp:174` |
| `0xDE9F8FD657BAD22C` | `TASK::_GET_SCENARIO_POINT_COORDS` | `guide` | `0/4/1` | `gestures.cpp:125` |
| `0xDEDA33888CCE42E0` | `_UNNAMED::IS_THIS_MODEL_A_BIKE` | `rage.tools model-verified` | `0/0/0` | `vehdetail.cpp:98` |
| `0xE0A329F24C24000F` | `VEHICLE::GET_LANDING_GEAR_STATE` | `inferred-medium` | `0/1/0` | `vehdetail.cpp:215` |
| `0xE682DACD61620579` | `PLAYER::_RESET_TIME_SCALE_EFFECTS` | `rage.tools exe-ghidra-consensus-3` | `0/1/0` | `downed.cpp:258` |
| `0xE762788D92177600` | `_UNNAMED::_TURN_ENTITY_RADIO_OFF` | `rage.tools exe-ghidra-consensus-3` | `0/5/0` | `vehicles.cpp:206` |
| `0xE96DF8FD94B93678` | `VEHICLE::SET_VEHICLE_TYRE_FIXED` | `inferred-medium` | `0/1/0` | `vehdetail.cpp:266` |
| `0xEA900015AEBAFFA7` | `_UNNAMED::CONTROL_LANDING_GEAR` | `rage.tools model-verified` | `0/3/0` | `vehdetail.cpp:311` |
| `0xEAFCEB0E8164EABF` | `VEHICLE::IS_THIS_MODEL_A_QUADBIKE` | `rage.tools model-verified-medium` | `0/0/0` | `vehdetail.cpp:99` |
| `0xEBD9415696ACCF5C` | `PED::_CLEAR_PED_SWEAT` | `rage.tools exe-behaviour` | `0/0/0` | `appearance.cpp:385` |
| `0xED257DEECF183E94` | `WEAPON::_IS_WEAPON_THROWABLE` | `guide` | `0/0/0` | `game.cpp:1178` |
| `0xEDDCDDDD92A5C845` | `_UNNAMED::_CLEAR_PARKED_VEHICLE_DENSITY_MULTIPLIER` | `rage.tools exe-ghidra-consensus` | `0/0/0` | `shared.cpp:1097` |
| `0xEE08AEB317290C94` | `_UNNAMED::_GET_PLAYER_MOBILE_PHONE_MODE` | `rage.tools exe-behaviour-medium` | `0/0/0` | `dialogue.cpp:52` |
| `0xEE263907AB4E780E` | `AUDIO::_IS_PED_IN_ANY_CONVERSATION` | `guide` | `0/1/0` | `dialogue.cpp:38` |
| `0xEF280E0ED5DFF234` | `_UNNAMED::_GET_IS_PED_SPOTTED_BY_LAW` | `rage.tools estimate low` | `1/0/0` | `robbery.cpp:297` |
| `0xEF42C48328864646` | `STREAMING::IS_IPL_ACTIVE_HASH` | `guide-order-conflict` | `0/0/0` | `worldstate.cpp:109` |
| `0xF11E7CCD193A47CC` | `_UNNAMED::_STOP_VEHICLE_HORN` | `rage.tools exe-behaviour` | `0/1/0` | `vehdetail.cpp:303` |
| `0xF293FF178DF6CD4B` | `WEAPON::_SET_FLASHLIGHT_ON_WEAPON_OBJECT` | `rage.tools exe-ghidra` | `0/1/0` | `shops.cpp:490` |
| `0xF3059961D8B11E46` | `STREAMING::_IS_MODEL_AN_OBJECT` | `guide` | `0/0/0` | `gunplay.cpp:73` |
| `0xF3C87E2F9F2FF6B1` | `PLAYER::_REQUEST_OUTFIT_COLLECTION` | `vi-natives` | `0/0/0` | `appearance.cpp:120` |
| `0xF851225DB2846A9D` | `_UNNAMED::_SET_INCIDENT_LAST_SEEN_COORDS` | `rage.tools exe-behaviour-medium` | `0/5/1` | `wanted.cpp:285` |
| `0xF8D9720AB9633C40` | `_UNNAMED::_ADD_MOD_ITEM_TO_VEHICLE` | `rage.tools iter2-medium` | `0/1/0` | `shared.cpp:171` |
| `0xF9D89F596FC8A650` | `CAM::_INITIATE_SCREEN_FADE_OUT` | `vi-natives` | `1/1/0` | `storycoop.cpp:375` |
| `0xFAEE8DE190FD4A1A` | `_UNNAMED::_GET_LEFTOVER_LOOT_CASH_AMOUNT` | `rage.tools exe-ghidra-medium` | `0/1/0` | `robbery.cpp:272` |
| `0xFC9DAA97C5BAA3B1` | `PLAYER::_IS_PLAYER_THIRD_PERSON_AIMING` | `rage.tools estimate low` | `0/0/0` | `game.cpp:339` |
| `0xFD52CBFD168644A9` | `VEHICLE::_IS_VEHICLE_DOOR_BROKEN` | `guide` | `0/5/0` | `vehdetail.cpp:186` |
| `0xFE4F0AC3A113154B` | `OBJECT::_HAS_DOOR_BEEN_REGISTERED` | `rage.tools exe-ghidra-consensus-3` | `0/0/0` | `safe_ecs.h:355` |
| `0xFE57F85A8AD78DFE` | `PED::_SET_PED_DAMAGE_CLEANLINESS` | `guide` | `1/1/0` | `appearance.cpp:392` |
| `0xFEFB9B03C69ACE9A` | `PED::IS_PED_OPENING_DOOR` | `rage.tools exe-ghidra-medium-official` | `0/0/0` | `gestures.cpp:65` |

## Regel

Neue Natives mit einer Angabe unter „corroborated“ vor Einsatz im Tick zwingend durch `python tools/audit-natives.py --strict-abi` sowie `..\luzhook\tools\native_handler.py --depth 2 <hash>` prüfen und bei ungeschützter Pointer-/ECS-Dereferenzierung entweder harte ECS-Vorbedingungen in `safe_ecs.h` vorschalten oder lockfrei über SEH direkt lesen. Stürzt ein Native dennoch ab, wird es in `docs/richtlinien.md` §4 gesperrt.
