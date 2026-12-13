# Externe Native-Datenbanken, ABI-Audits & Runner-Quellen (GTA VI `1.0.2.1`)

Stand: 2026-12-13 (Overseer-Recherche über GitHub & lokalen VODKA-Runner-Quellcode für Build `1794606036` / `xboxsx-930`).

Dieses Dokument zeigt allen Säulen-Agenten (und `LuzHook`), **wo die vollständigsten, sichersten und im Spiel verifizierten Native-Signaturen, Struct-Layouts, Hashes und Engine-Hooks liegen** — und welche kritischen Fallen in ungefilterten Community-Listen (`ragetools` `estimate low` / `listing-guess`) stecken.

---

## 1. Warum unsere aktuelle `natives.h` noch gefährliche Fallen enthält

`LuzHook` generiert `sdk/inc/natives.h` aktuell über `tools/merge_names.py` + `tools/gen_natives.py` aus:
1. `modpapi/scripthook-vi` (`data/natives-1794606036.json` — solide Zell-Zählung, aber 4.569–4.776 Einträge `unnamed` und grobe Typen wie 32-Bit-`Hash` statt `uint64_t` für Modelle).
2. `ragetools/vi-natives` (`dist/natives.json`, Stand `2026-12-08` — 6.829 Namen, davon aber **1.112 `estimate low`** und **366 `listing-guess`**!).
3. `letilav0/VISE` & `NotHGM/gta6-hash-database` — bisher wurden daraus **nur Namen und Parameternamen** übernommen, **nicht** aber die verifizierten x64-Parametertypen, Multi-Cell-Returns, Stub-Markierungen und Crash-Korrekturen!

---

## 2. Die Top-Quellen auf GitHub (Stand `2026-12-13`)

### A. `letilav0/VISE` (`v0.5.0`, MIT-Lizenz, Update `2026-12-12 23:38Z`) — **Wichtigste Sicherheits- & RE-Quelle**
Repository: `https://github.com/letilav0/VISE`

1. **100 % Binary-Disassembly-Audit aller 6.829 Handler (`docs/ragetools-pr-patches.json` & `docs/ragetools-prs/`):**
   - Deckt **1.051 konkrete ABI-Fehler** in `ragetools/vi-natives` auf, sauber aufgeteilt in maschinenlesbare JSON-Pakete:
     - **`phase1-critical-45.json` (45 harte Crash-Gefahren):** 28 Natives, die `16–80 Byte` (2–10 Zellen per `vmovups`) in den Return-Buffer schreiben, aber als 1-Zellen-`Any` deklariert waren (Stack-/Return-Buffer-Overflow!), plus 17 Out-Pointer-/16-Byte-Handle-Mismatches.
     - **`phase2-high-192.json` (192 schwere ABI- & Namensfehler):** 64-Bit-`u64`-Modell-/Hash-Breiten, gepackte `Vector2`-Parameter, AVX2-`ymm`-By-Value-Structs und gefährliche Fehlbenennungen.
     - **`phase3-medium-cleanup.json` (814 Bereinigungen):** Markiert **109 NOOP-/Konstant-Stubs** und hebt **453 `Any`-Parameter** auf exakte x64-Typen.
   - **Kritische Namens-Korrekturen aus dem Audit (sofort für LuzLink beachten!):**
     | Hash | Alter Fehlname in älteren Listen | Echte, disassemblierte Funktion in `1.0.2.1` | Relevanz |
     |---|---|---|---|
     | `0x3CDC5451252F7504` | `PLAYER::SET_PLAYER_INVINCIBLE` | **`PLAYER::SET_POLICE_IGNORE_PLAYER`** (`CWanted+0x10` Bit 11; echte Unverwundbarkeit ist `ENTITY::SET_ENTITY_INVINCIBLE` `0x3BD903475A3C78C9`) | **S3.4 Polizei** |
     | `0x2142081B5B71B7FE` | `ENTITY::FREEZE_ENTITY_POSITION` | `ENTITY::_SET_CARRIABLE_PICKUP_LIGHT` (echtes `FREEZE_ENTITY_POSITION` ist `0x294E68AB82610485`) | **Alle Säulen** |
     | `0x011502588BA7C4E6` | `VEHICLE::GET_PED_IN_VEHICLE_SEAT` | `VEHICLE::GET_LAST_PED_IN_VEHICLE_SEAT` (echtes **`GET_PED_IN_VEHICLE_SEAT`** ist **`0x8F49AC9944BF22DD`**) | **S4.2 / S4.3** |
     | `0xB24186B0315E971B` | `VEHICLE::IS_VEHICLE_SEAT_FREE` | Fehlzuordnung (echtes **`IS_VEHICLE_SEAT_FREE`** ist **`0x355B131B1FAD3E4E`**) | **S4.2 / S4.3** |
     | `0x8D3BF9249A7145EE` | `STREAMING::HAS_MODEL_LOADED` | 3-Arg-Getter (echtes **`HAS_MODEL_LOADED`** ist **`0x622A2E49ED7C4747`**, `u64 -> bool`) | **S3.1 / Spawning** |
     | `0x28E82D6395957260` | `_DOES_OUTFIT_EXIST(hash, 0)` | **CRASH bei `(hash, 0)`!** Arg 0 ist ein ungeprüfter `u8`-Tabellenindex → zwingend **`(0, hash)`** (gilt auch für `_DOES_KIT_EXIST`) | **S2.6 / S7** |
     | `0x279EBA5C6B88DD2F` | `_GET_ELEMENTS_OF_OUTFIT(col, &ptr, flags)` | **CRASH bei 8-Byte-Out-Puffer!** Schreibt **24 Byte (3 Zellen)** in `out` → mindestens 32-Byte-Puffer übergeben! | **S2.6 / S7** |
     | `0xD3102DEA56E81C60` | `TASK_START_SCENARIO_IN_PLACE` (9 Zellen) | **CRASH-Gefahr** laut ABI-Audit — Signatur vor Aufruf prüfen! | **S2.4** |

2. **In-Game geprüfte Deep-RE-Berichte (`docs/re-deep/*-1.0.2.1.md`, MIT) — Direkte Lösungen für LuzLink-Säulen:**
   - **S3.3 Verkehr & Passanten (`world-time-density-1.0.2.1.md` & `ped-spawning-population-1.0.2.1.md`):**
     - `SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME`, `SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` und `SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` allein zeigten im Spiel **keine Wirkung** auf die Fahrzeug-Globals (`image+0x6DC9B8C`), und die Ped-Globals (`image+0x6DD5880..0x6DD58A0`) werden **jeden Render-Frame** auf `1.0` zurückgesetzt (bei ~19 Hz Skript-Ticks lassen `*_THIS_FRAME`-Aufrufe also Zwischenframes offen!). Siehe unten §3 zur sauberen Lösung über den VODKA-Runner!
     - **Wichtig für S3.3 & S6.1:** Laden-Kassierer und Kiosk-Verkäufer sind im Ruhezustand **Scenario-Peds** (`IS_PED_USING_ANY_SCENARIO` `0x7F07AEBCA854B5CF`) und werden erst bei Überfall-Beginn zu Missions-Peds — S3.3 darf beim Gast **niemals** Scenario-Peds in Läden löschen!
   - **S12 / Allgemeines Koop-Gameplay — Waffenrad-Zeitlupe abschalten (`world-time-density-1.0.2.1.md`):**
     - Das Öffnen des Waffenrads setzt Time-Scale-Kanal 2 (`image+0x6DD88F8`) auf `0.10` (Einzelspieler-Zeitlupe!). Ein `u32 = 1` auf den **Time-Scale-Lock `image+0x98F8278`** verhindert Skript-/Waffenrad-Zeitlupe während einer aktiven Koop-Sitzung komplett!
   - **S2.8 Stimme — Lösung für das geparkte `T95` (`ambient-speech-1.0.2.1.md`):**
     - Exaktes 9-Zellen-Struct für `PLAY_PED_AMBIENT_SPEECH_NATIVE` (`0xD72BDB9D71FB0122`): `[0, 0, contextHash, 0xA7D938A5FFFFFFFF, 0x0000000400000000, 2, 0, 0, 0x0001010100000002]` (mit Byte `+0x12 = 1` für High-Level-Kontexte und `+0x14 != 0` Force-Play). Gespawnte Leads haben initial Ambient-Voice `0` (Protagonisten-Voice-Hashes: `0x257E5BAC` und `0x2FE5AF54`).
   - **S2.6 Aussehen & S2.3/S5.8 Ragdoll (`outfits-and-peds-tasks-1.0.2.1.md`):**
     - Falls `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` im Spieltest `O04` Kleidungswechsel verschluckt: Der verifizierte Vollweg ist `_COPY_PED_OUTFIT_TO_COLLECTION` + `_GET_ELEMENTS_OF_OUTFIT(col, buf32B, 1)` (`flag=1` enthält Körper/Kopf/Haare!) + `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` + `_ADD_INVENTORY_ITEM_TO_PED`.
     - `REQUEST_RAGDOLL_FOR_PED` (`0x54B629567F80CD9A`) nimmt einen 16-Zellen-Block (`cell[0] = 0x4349E22B | (uint64_t(minMs) << 32)`, `cell[1] = maxMs`).
     - `TASK_GO_STRAIGHT_TO_COORD` (`0xB0E190742894A84B`) nimmt einen 10-Zellen-Struct-Block (`0x50` Bytes: Pos, Speed, Timeout `-1`, Heading `40000.0f`, Entity).
   - **S10.1 Blips & S6.1 Ladenüberfall (`blips-and-cash-1.0.2.1.md`, `docs/gps-route.md`):**
     - `MAP::BLIP_ADD_FOR_COORDS(style, pos)` (`0x09692FFDAAB262AC`), `MAP::SET_BLIP_COORDS(blip, pos)` (`0x1DC2B631B0098B0A`) und `MAP::REMOVE_BLIP(&blipCell)` (`0xB8555AB50D3C3625`, **Zeiger!**). **Achtung:** Viele Style-Hashes (`friendly`, `player`, `companion`) zeichnen nichts — sicher sichtbar sind Style **`1`** und `0x1857A152` (`blip_style_objective`).
     - Ladenüberfall-Geldbündel auf dem Tresen sind **keine Pickups**, sondern reguläre Object-Pool-Props (`prop_am_com_cash_pile_used_02a` / `_03a` / `_04a`), Auszahlung läuft über `_SET_ITEM_COUNT_FOR_PED`!
   - **S3.5 Türen (`world-doors-1.0.2.1.md`):**
     - Aufschließen: `OBJECT::_REQUEST_DOOR_FLAGS(doorId64, true, 1, 0, 0)` (`0x395269F19E3F424E`); Öffnen: `OBJECT::_SET_DOOR_OPEN_RATIO(doorId64, ratio, false, 2)`. **Niemals** `_GET_DOOR_FROM_HASH` / `_GET_OBJECT_FROM_DOOR_HASH` in Bulk-Schleifen rufen (friert alle Spielskripte per Lock-Fault ein!).
   - Weitere Berichte dort: `law-peds-world-1.0.2.1.md` (S3.4, Wanted-Natives nehmen **16-Byte-Ped-Handle** statt Player-Index!), `explosions-radio-weapons-1.0.2.1.md` (S3.7/S5.4), `inventory-weapons-combat-1.0.2.1.md` (S5/S7.7), `interiors-props-timecycles-1.0.2.1.md` (S9.2), `script-engine-and-mission-starts-1.0.2.1.md` & `stage-tables-1.0.2.1.md` & `docs/objective-text.md` (S8).

---

### B. Weitere wertvolle GitHub-Datenbanken für `1.0.2.1`

| Repository | Lizenz | Was es zusätzlich zu unserer `natives.h` liefert |
|---|---|---|
| **`modpapi/scripthook-vi` (`v0.5.0`)** | CC BY 4.0 | `nativedb/db/1794606036/native_table_full.json` (exakte Entity-Klassenprüfung `CPed`/`CVehicle`/`CObject` pro Handler, `pointer_access`, `task_type`, `async_callers`, `guide-order-conflict`-Warnliste für 52 falsche Namen!) sowie `names/*.tsv` (`vehicle_presets.tsv`, `ped_models.tsv`, `loadouts.tsv`, `script_hashes.tsv`, `weapons.tsv`). |
| **`ragetools/vi-natives` (`main`)** | Offen (Code/Fakten) | Neben `dist/natives.json` vor allem **`structs/b930.json`**, **`enums/b930.json`** (RAGE-9-Parser-Structs & Enums!) und **`game-events/*.md`** (713 Engine-Events für Kampf, Verbrechen, Wahrnehmung). |
| **`shyncf-source/gta6-runtime-hashes`** | Offen | Live aus `1.0.2.1` gedumpte Hash-Kataloge nach Kategorien: `clothing.tsv`, `inventory_items.tsv`, `shop_items.tsv`, `weapons_and_variants_2.tsv`, `liveries_and_patterns.tsv`, `missions_and_objectives.tsv`, `npc_roles.tsv`, `phone_and_social.tsv`, `vehicles.tsv`. |
| **`NotHGM/gta6-hash-database`** | MIT | 1,1 Mio. JOAAT-Hashes + entschlüsselte Savegame-Strukturen (`data/save/items.tsv`, `missions_and_tasks.tsv`, `robbery_locations.tsv`, `slots.tsv`, `stat_bases.tsv`). |
| **`openRAGE-org/gta6-natives`** | CC0 1.0 | `natives/xbox-scarlett-1.0.2.1` + `docs/analysis-xbox-scarlett-1.0.2.1.md` & `opcodes.json` (RAGE-9-VM-Opcodes & Call-Frequenzen). |

---

## 3. Was der VODKA-Runner selbst bereits im Quellcode hat (lokal vorhanden!)

Der vollständige Rust-Quellcode unseres Ziel-Runners liegt lokal unter `%LOCALAPPDATA%\AmericasLauncher\sources\vodka\crates\` und enthält für Build `1.0.2.1` (`b99f876b74d4a77f`) fertig verifizierte Engine-RVAs und Strukturen:

1. **Echte Render-Frame-Populationssteuerung (`larp-hle/src/population.rs` & `larp-game/src/hooks.rs:2141`):**
   - VODKA hookt direkt die 5 Engine-Dichte-Getter, die **jeden Frame** einen `float` in `xmm0` liefern:
     `ped_desired_scale` (`0x40580`), `ped_density` (`0x4ED4F00`), `ped_scenario_density` (`0xE9F40`), `vehicle_density` (`0x513F300`), `vehicle_parked_density` (`0x4F566A0`).
   - Vorteil gegenüber `SET_*_DENSITY_MULTIPLIER_THIS_FRAME`: Wirkt unabhängig von der ~19-Hz-Skript-Tickrate auch auf den Straßenverkehr!
2. **Fahrzeugklassen, Pause-Bytes & Kameras (`larp-hle/src/vehicle.rs`):**
   - Exakte Fahrzeugart `eVehicleType` unter `[modelInfo + 0x1DC]`: `0=car, 1=plane, 2=quad, 5=heli, 6=blimp, 7=bike, 8=bicycle, 9..11=boat, 12..13=train` (perfekt für **S4.7 Alle Fahrzeugarten**!).
   - Pause-Flags (`USER_PAUSE = 0xABBE2E0`, `MENU_PAUSE = 0xABBE2E1`), `on_mission_flag = 0x9E40E38` (`hooks.rs:2097`, nützlich für **S8.2**!), Kamera-Direktoren (`CAM_GAMEPLAY_DIRECTOR`, `CAM_CINEMATIC_DIRECTOR`).
3. **RAGE-Control-System (`larp-hle/src/native_actions.rs`):**
   - Komplette `INPUT_*`-JOAAT-Tabelle und `CONTROL_SIZE = 0x160` (`DISABLE_CONTROL_ACTION`-Bit bei `+0x158 & 0x02`).
4. **Xbox-GDK-Spielstand-Container unter VODKA (`larp-hle/src/modules/xgamesave/layout.rs`):**
   - Exaktes On-Disk-Format (`<safe_name>~<fnv1a64>`, `blobs`, `manifest` mit `u32 LE`-Strings, Versionen `v1`, `v2`…) unter `%LOCALAPPDATA%\larp\data` — die exakte Grundlage für **S8.1 / S12.1**!
