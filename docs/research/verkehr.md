# Forschung F13: Verkehr, Passanten & Populations-Natives (S3.3) — GTA VI 1.0.2.1 (Build 1794606036)

Stand: 2026-12-13. Alle unten dokumentierten Native-Handler, Globals, Rücksetz-Pfade und Wertbereiche wurden offline
direkt an `game_scarlett_master.exe` (Build `1794606036`) mit `dev/luzhook/tools/native_handler.py` und
RVA-/Xref-Analyse der `.text`/`.data`-Sektionen verifiziert (kein Raten aus GTA V).

---

## 1. Kernfrage F13: Werden `*_THIS_FRAME`-Density-Natives pro Render-Frame oder pro Skript-Tick zurückgesetzt?

**Antwort (binär belegt): Sie werden JEDEN Engine-Frame (~60+ FPS) zurückgesetzt — nicht pro VODKA-Skript-Tick (~17–21 Hz)!**

1. **Ped-Dichte-Reset (`0x0062F310`):**
   - Aufrufkette: Engine-Loop-Task `0x03922DD0` → `0x0062F2A0` → Thunk `0x0062F300` → `0x0062F310`.
   - Maschinenbefehle:
     ```asm
     0062F310  vbroadcastss ymm0, dword ptr [0x05FC6ED8]   ; 8 × 1.0f
     0062F319  vmovups ymmword ptr [0x06DD5880], ymm0       ; setzt 0x06DD5880..0x06DD589F auf 1.0f zurück
     ```
   - Betroffene `*_THIS_FRAME`-Globals:
     - `0x06DD5880` ← `PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME` (`0x20E10293D13ADD21` → `0x03B6D4F0`, direkter Store)
     - `0x06DD5888` ← `PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME` (`0x1DF591DA54F2AAC0` → `0x03B6D500`, `vminss`)
     - `0x06DD588C` ← `PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME` (`0x5E3FC76785AA9EBC` → `0x03B6D520`, `vminss`)
   - **Konsequenz bei ~18–20 Hz VODKA-Skript-Tickrate:** Würde man beim Gast *nur* `*_THIS_FRAME` setzen, stünden die
     Multiplikatoren in 2–3 von je 3–4 Engine-Frames wieder auf `1.0f` — es entstünden deutliche Spawn-Lücken.

2. **Fahrzeug-Dichte-Reset (`0x0095C700`):**
   - Aufrufkette: Engine-Loop-Task `0x02E26C50` → `0x0095C640` → `0x0095C690` → `0x0095C700`.
   - Maschinenbefehle:
     ```asm
     0095C700  vbroadcastss xmm0, dword ptr [0x05FC6ED8]   ; 1.0f
     0095C709  mov dword ptr [0x0A4A7D20], 0x3F800000      ; Parked-This-Frame = 1.0f
     0095C713  vmovlps qword ptr [0x0A4A7D14], xmm0        ; Random- & Roads-This-Frame = {1.0f, 1.0f}
     ```
   - Betroffene `*_THIS_FRAME`-Globals:
     - `0x0A4A7D14` ← `VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` (`0x6F1E15F3E06E2BBB` → `0x0095C720`)
     - `0x0A4A7D18` ← `VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_ON_ROADS_THIS_FRAME` (`0x48E24B3273B0167D` → `0x031091C0`)
     - `0x0A4A7D20` ← `VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` (`0xC729E2B501205689` → `0x0095C760`)
     - `VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME` (`0x03D84ECC9F9C8B14` → `0x04A9E360`) ruft sowohl `0x0095C720`
       (`0x0A4A7D14`) als auch `0x0095C760` (`0x0A4A7D20`) auf.
   - **Hinweis:** Die drei Fahrzeug-`*_THIS_FRAME`-Setter verwenden alle dieselbe `1.0f`/Minimum-Logik (falls aktueller
     Wert ≈ `1.0f`, übernehmen; sonst `vminss`).

---

## 2. Lösung: Verifizierte PERSISTENTE Dichte-Obergrenzen (werden NIE pro Frame zurückgesetzt!)

Die Volltext-Xref-Analyse von `.text` beweist, dass GTA VI `1.0.2.1` für Fahrzeuge **und** Passanten echte
**persistente Obergrenzen (Caps)** besitzt, die in den Frame-Resets `0x0062F310` und `0x0095C700` **nicht** berührt
werden und direkt per `vminss` in die effektive Populations-Dichte eingehen:

| Bereich | Native | Hash | Ziel-Global | Wertbereich & Verhalten |
|---|---|---|---|---|
| **Fahrzeuge (Zufall + Geparkt)** | `VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP(float)` | `0x5500241FDEFFE663` | `0x0A4A7D1C` **und** `0x0A4A7D24` | Ruft `0x03109200` (`[0x0A4A7D1C] = xmm0`) und `0x03109210` (`[0x0A4A7D24] = xmm0`). Beide werden **nie** pro Frame zurückgesetzt! Effektive Zufalls-Fahrzeugdichte `0x0513F300` klemmt an `0x0513F348` via `vminss xmm0, xmm0, [0x0A4A7D1C]`; effektive Park-Fahrzeugdichte `0x04F566A0` klemmt an `0x04F566B8` via `vminss xmm0, xmm0, [0x0A4A7D24]`. |
| **Fahrzeuge Reset (Random)** | `VEHICLE::_CLEAR_AMBIENT_VEHICLE_RANGE_MULTIPLIER()` | `0x3210EACB106ACAB4` | `0x0A4A7D1C = 1.0f` | Lädt `[0x05FC6ED8]` (`1.0f`) und springt zu `0x03109200`. *(Anmerkung: `SET_AMBIENT_VEHICLE_RANGE_MULTIPLIER_THIS_FRAME` `0xFA3FF61B2CBDA50C` ist in rage.tools ungenau benannt — es schreibt ebenfalls direkt den persistenten Cap `0x0A4A7D1C`!)* |
| **Fahrzeuge Reset (Parked)** | `VEHICLE::_CLEAR_PARKED_VEHICLE_DENSITY_MULTIPLIER()` | `0xEDDCDDDD92A5C845` | `0x0A4A7D24 = 1.0f` | Lädt `[0x05FC6ED8]` (`1.0f`) und springt zu `0x03109210`. |
| **Passanten (Ambient)** | `POPULATION::_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER(float)` | `0x370CEFE995818886` | `0x06D31B58` | Prüft streng `0.0f <= xmm0 <= 1.0f` (sonst No-Op) und speichert persistent nach `0x06D31B58` (Initialwert in `.data`: `1.0f`). Wird **nie** pro Frame zurückgesetzt! Die Ped-Populationsrechnung klemmt an `0x000405C3..0x000405D7` direkt per `vminss xmm0, [0x06D31B58], xmm7`. Rücksetzung: Aufruf mit `1.0f`. |

**Strategie in LuzLink S3.3 (lückenlos bei ~18–20 Hz VODKA-Tickrate & Hot-Reload-sicher):**
- Beim Aktivieren der Gast-Unterdrückung (`PopulationMode::NearShared`):
  1. Persistente Obergrenzen setzen: `VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP(vehCap)` und
     `POPULATION::_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER(pedCap)` (Standard `0.0f` im Nahbereich).
  2. Zusätzlich pro Skript-Tick die `*_THIS_FRAME`-Multiplikatoren (inkl. `SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME`
     für Szenario-Peds) als Gürtel-und-Hosenträger setzen.
- Beim Deaktivieren (Trennung `> 130 m`, Verbindungsabbruch, `reset()`, `leave()`, SkyCam/Pause) **sowie einmalig beim
  Skript-Start nach Hot-Reload (`Einfg`)**:
  - Persistente Obergrenzen sauber auf `1.0f` zurücksetzen (`_SET_VEHICLE_DENSITY_MULTIPLIER_CAP(1.0f)`,
    `_CLEAR_AMBIENT_VEHICLE_RANGE_MULTIPLIER()`, `_CLEAR_PARKED_VEHICLE_DENSITY_MULTIPLIER()`,
    `_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER(1.0f)`).
  - Da alle vier reine zustandslose Float-Schreibzugriffe sind, kann ein `Einfg`-Hot-Reload niemals einen verwaisten
    Skript-Thread-Eintrag hinterlassen.

---

## 3. Geprüfte Alternativen & erkannte Fallen (NICHT oder nur gezielt nutzen)

| Native | Hash | Befund aus `game_scarlett_master.exe` | Entscheidung in S3.3 |
|---|---|---|---|
| `MISC::_INSERT_POP_MULTIPLIER_SPHERE` | `0x2E89A454BD6A8373` | **Stub!** Schreibt nur `0xFFFFFFFFFFFFFFFF` (`-1`) ins Rückgabefeld und kehrt zurück (`0x03E828EE`). | **Nicht verwenden!** |
| `POPULATION::DISABLE_AMBIENT_ROAD_POPULATION` / `ENABLE_AMBIENT_ROAD_POPULATION` | `0x577DA37A39233D5C` / `0x1ADD715E436F420B` | Trägt die Skript-Thread-ID (`0x04F61E80`) in die globale Liste `0x07F4AC78` (`0x031088C0`) ein / entfernt sie (`0x03108C00`). | **Meiden:** Ein Hot-Reload (`Einfg`) löscht die Skript-Fiber, ohne dass die alte Thread-ID zwingend sauber ausgetragen wird; die zustandslosen Caps (§2) sind überlegen und absturz-/reload-sicher. |
| `VEHICLE::SET_VEHICLE_POPULATION_BUDGET` | `0x9A7EE6A1D6661AD0` | Akzeptiert nur `0..2` (`cmp ecx, 2; jbe 0x32380d0`), schreibt `[0x510C780() + 0xAC]`. | Nicht nötig; `_SET_VEHICLE_DENSITY_MULTIPLIER_CAP` erlaubt stufenloses `[0.0f, 1.0f]`. |
| `POPULATION::_ENABLE_AMBIENT_POPULATION_TYPE` | `0xBEF170AE2373F20A` | Setzt persistente Bytes `0x06D31B5C..0x06D31B5F` für `type 0..3` (`.data` initial `1,1,1,1`). | Reserve; `_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER` ist sauberer und greift ohne Seitenwirkung auf Sub-Systeme. |
| `POPULATION::_SET_AMBIENT_POPULATION_SUBTYPES_ENABLED` | `0xC1414CDE12049AED` | Setzt persistente Bytes `0x06D31B60..0x06D31B62` per Bitmaske `1/2/4`. | Reserve (s. o.). |
| `POPULATION::_SET_DENSITY_SCALE_1..6` | `0xF9FD66AF8509B6C3` etc. | Schreibt `[0x09274018 + cat*4 + 8]` geklemmt auf `[0.0f, 1.0f]`, wird über SIMD-Reset `0x03B68D40` zurückgesetzt. | Nicht benötigt (gleiche Frame-Reset-Problematik wie `*_THIS_FRAME`). |

---

## 4. Verifizierte Populations-Typen (`ENTITY::GET_ENTITY_POPULATION_TYPE`)

- **Native:** `ENTITY::GET_ENTITY_POPULATION_TYPE(Entity)` (`0x492847A4521D779D` → `0x03C2FD10` → `0x03C2FD60`).
- **Disassembly:**
  - Extrahiert 4 Bits ab Bit 18 aus `[entity + 0xE8]` (`mov ecx, 0x412; bextr ecx, dword ptr [rax + 0xE8], ecx`).
  - Bildet Rohwerte `1..8` über die Tabelle `0x06536C64` auf `{1, 3, 4, 5, 6, 7, 8, 9}` ab (Rohwert `0` oder `> 8` → `0`).
  - Abgleich mit `ENTITY::IS_ENTITY_A_MISSION_ENTITY` (`0xB24B442EEC7E6F09`, [research/entities.md](entities.md) §4):
    Prüft `(dword[entity + 0xE8] & 0x380000) == 0x180000`, was exakt den Rohwerten `6` (`0x180000` → Rückgabewert **`7`**)
    und `7` (`0x1C0000` → Rückgabewert **`8`**) entspricht!
- **Verbindliche Filterregel für S3.3 (Host-Sharing & Gast-Bereinigung):**
  - Als **Ambient-Verkehr / -Passant** gelten ausschließlich Entities, die **alle** Bedingungen erfüllen:
    1. `!ENTITY::IS_ENTITY_A_MISSION_ENTITY(e)`
    2. `GET_ENTITY_POPULATION_TYPE(e)` liegt in `{1, 3, 4, 5, 6}` (niemals `0`, `7`, `8` oder `9`)
    3. Nicht geschützt: nicht `PLAYER_PED_ID()`, nicht `playerCar()`, nicht `puppet`, nicht `VI_GET_SECONDARY_PLAYER_PED()`,
       nicht `Body::owns(e)`, kein `IS_PED_A_PLAYER`, kein Story-Lead (`kLeadA`/`kLeadB`), kein Story-`PERSCHAR`
       (`!PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(e).valid()`), und nicht bereits in `SharedWorld` registriert (`idOf(e) == 0`).
    4. Bei Fahrzeugen zusätzlich: kein Insasse darf geschützt, Missions-Entity oder bereits geteilt sein.
