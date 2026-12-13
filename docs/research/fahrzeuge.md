# Engine- & ABI-Befunde: Fahrzeuge S4.2–S4.7 (`game_scarlett_master.exe` `1.0.2.1`)

Verifiziert mit `python -I ..\luzhook\tools\native_handler.py` am Binary `game_scarlett_master.exe` (Build `1794606036`, `1.0.2.1`) ohne GTA-V-Annahmen.

---

## 0. S4.2 / S4.3 Sitze, Einsteigen, Fahrerwechsel & Drive-by

- Verifizierte Sitz- und Einstiegs-Natives: `VEHICLE::GET_PED_IN_VEHICLE_SEAT` (`0x8F49AC9944BF22DD`, **nicht** das fehlbenannte `0x011502588BA7C4E6`!), `VEHICLE::IS_VEHICLE_SEAT_FREE` (`0x355B131B1FAD3E4E`, **nicht** `0xB24186B0315E971B`!), `PED::GET_SEAT_PED_IS_USING`, `PED::GET_SEAT_PED_IS_TRYING_TO_ENTER`, `PED::IS_PED_GETTING_INTO_A_VEHICLE`, `PED::GET_VEHICLE_PED_IS_ENTERING`, `PED::SET_PED_INTO_VEHICLE`, 6-Arg-GTA-VI-ABI von `TASK::TASK_ENTER_VEHICLE` sowie `TASK::TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT`.
- Verifizierte Drive-by-Signatur: `MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY` (`p9 = ignoreEntity` zum Ignorieren des geteilten Fahrzeugs, `p10 = targetEntity`).

---

## 1. S4.4 Fahrzeug-Aussehen (Mod-Items, Schmutz, Fenstertönung, Kennzeichen)

1. **Keine GTA-V-Einzelsetter für Fenstertönung, Kennzeichentyp oder Kennzeichentext in `1.0.2.1`:**
   - Der vollständige Caller-Scan auf die Fahrzeug-Mod-Komponente `0x04E68150` (`--callers 0x4E68150`) belegt:
     - `_GET_VEHICLE_WINDOW_TINT` (`0x7B4F18B61EF608EC`, Handler `0x04A87500` → `0x04AAA4C0`) und `GET_VEHICLE_PLATE_TYPE` (`0x326D86CE4371B078`, Handler `0x04A87090` → `0x04AAA7A0`) sind reine Leseabfragen auf Mod-Item-Slots (z. B. Slot-Hash `0xF67067EF` für Fenstertönung) in der `0x04E68150`-Komponente.
     - Sämtliche optische Anpassung (Lack, Preset, Felgen, Karosserieteile, Fenstertönung, Kennzeichenstil) läuft in GTA VI `1.0.2.1` einheitlich über `_GET_CURRENT_VEHICLE_ITEM` (`0xDE8970004F3DF5DE`), `_GET_MOD_ITEMS_ON_VEHICLE` (`0xA94B764BC661FD57`), `_APPLY_VEHICLE_PRESET_BY_HASH` (`0x6641A3E95C5A9BCF`), `_ADD_MOD_ITEM_TO_VEHICLE` (`0xF8D9720AB9633C40`), `_REMOVE_MOD_ITEM_FROM_VEHICLE` (`0xBAF45734DD937C4E`) sowie `GET_VEHICLE_DIRT_LEVEL` / `SET_VEHICLE_DIRT_LEVEL` (`[0.0f, 1.0f]`).
     - `_RESET_VEHICLE_NUMBER_PLATE_TEXT` (`0x627BE048D91DF1C7`, Handler `0x04A8D8A0`) ruft `0x04E681D0` → `0x03D45840` auf, es existiert jedoch kein `GET_VEHICLE_NUMBER_PLATE_TEXT`- oder `SET_VEHICLE_NUMBER_PLATE_TEXT`-Native in `1.0.2.1`. Das Feld `plateText` (max. 8 ASCII-Zeichen, optional über `kDescHasPlateText`, 0 B wenn leer) wird dennoch abwärtskompatibel in `Description` vorbereitet.
   - **Verbotene Falsche Freunde (`docs/richtlinien.md` §4):** Niemals `GET_VEHICLE_COLOURS`, `GET_NUMBER_OF_VEHICLE_COLOURS`, `SET_VEHICLE_LIVERY` oder `SET_VEHICLE_EXTRA` aufrufen.

---

## 2. S4.5 Fahrzeugschaden & Explosionen

Alle 18 geprüften Schadens-Natives sind im Binary persistent (keine `*_THIS_FRAME`-Lücken bei ~17–21 Hz VODKA-Skript-Tickrate) und null-sicher gegen ungültige Handles (`0x00D35050` Typprüfung auf `CVehicle` `0xF820AAA9`):

| Native | Hash | Handler → Ziel | Verifizierte x64-Signatur & Hinweise |
|---|---|---|---|
| `GET_VEHICLE_ENGINE_HEALTH` | `0xBC4DDF7E6F240053` | `0x04A865D0` → `0x01733D60` | `(Entity) -> float` (typisch `-4000..1000`, `< 300` Qualm, `<= 0` Brand/Ausfall) |
| `SET_VEHICLE_ENGINE_HEALTH` | `0x74B9AB107423A466` | `0x04A93100` → `0x04A9D900` | `(Entity, float)` |
| `GET_VEHICLE_BODY_HEALTH` | `0x81CC3E91BDEEC47A` | `0x04A86150` → `0x01A9C9C0` | `(Entity) -> float` (`0..1000`) |
| `SET_VEHICLE_BODY_HEALTH` | `0x0D73985FAA33551B` | `0x04A91FD0` → `0x04A9EE20` | `(Entity, float)` |
| `GET_VEHICLE_PETROL_TANK_HEALTH` | `0x92AF6741E1A564CA` | `0x04A87020` → `0x04AAA890` | `(Entity) -> float` (`-1000..1000`) |
| `SET_VEHICLE_PETROL_TANK_HEALTH` | `0x1C4136B3954D6E71` | `0x04A94170` → `0x04A9CA40` | `(Entity, float)` |
| `IS_VEHICLE_TYRE_BURST` | `0x0522993D57192214` | `0x04A8AAF0` → `0x04AA6B90` | `(Entity, int wheelIdx 0..7, BOOL onRim) -> BOOL` |
| `SET_VEHICLE_TYRE_BURST` | `0x7EBEF0D1E7E88C8D` | `0x04A94C70` → `0x04A9BDF0` | `(Entity, int wheelIdx, BOOL onRim, float dmg)` (`1000.0f` für sofortigen Platzer) |
| `SET_VEHICLE_TYRE_FIXED` | `0xE96DF8FD94B93678` | `0x04A94CE0` → `0x04A9BD80` | `(Entity, int wheelIdx)` |
| `SET_VEHICLE_TYRES_CAN_BURST` | `0xCAEF901A142F5B16` | `0x04A94D40` → `0x04A9BB90` | `(Entity, BOOL)` |
| `IS_VEHICLE_WINDOW_INTACT` | `0xC1FA4ED3F186EF59` | `0x04A8ABD0` → `0x04AA6B30` | `(Entity, int winIdx 0..7) -> BOOL` |
| `SMASH_VEHICLE_WINDOW` | `0x6E20D1C36CF323AE` | `0x04A95660` → `0x04A9ABB0` | `(Entity, int winIdx)` |
| `IS_VEHICLE_DOOR_DAMAGED` | `0x1CCF9BB8A9653CFA` | `0x04A89F80` → `0x04AA79A0` | `(Entity, int doorIdx 0..7) -> BOOL` |
| `_IS_VEHICLE_DOOR_BROKEN` | `0xFD52CBFD168644A9` | `0x04A89F20` → `0x04AA7A30` | `(Entity, int doorIdx 0..7) -> BOOL` (prüft Tür-Slot über `0x04F1BF10` / `0x051F88F0`) |
| `GET_VEHICLE_DOOR_ANGLE_RATIO` | `0x098A5D55219FEBD4` | `0x04A86410` → `0x04AAC040` | `(Entity, int doorIdx 0..7) -> float` (`0.0` zu, `> 0.25` offen) |
| `SET_VEHICLE_DOOR_OPEN` | `0x5B98DBEDAAF31C6D` | `0x04A92E20` → `0x04A9DAD0` | `(Entity, int doorIdx, BOOL loose, BOOL openInstantly)` |
| `SET_VEHICLE_DOOR_SHUT` | `0xE02F15F695C3DB46` | `0x04A92E90` → `0x04A9D9C0` | `(Entity, int doorIdx, BOOL closeInstantly)` |
| `SET_VEHICLE_DOOR_BROKEN` | `0x5E39287F699930DF` | `0x04A92BC0` → `0x04A9E090` | `(Entity, int doorIdx, BOOL deleteDoor)` |
| `SET_VEHICLE_EXPLODES_ON_HIGH_EXPLOSION_DAMAGE` | `0x989E1E5C5BFD6C63` | `0x04A93240` → `0x04A9D810` | `(Entity, BOOL)` |
| `EXPLODE_VEHICLE` | `0x13A896288A231261` | `0x04A81600` → `0x04AB5E70` | `(Entity veh, BOOL isAudible, BOOL isInvisible, Entity instigator)` (6 Zellen: 2× 16-B-`Entity`, 2× `BOOL`) |

---

## 3. S4.6 Licht, Fernlicht, Blinker & Hupe — Kritische Entdeckung (`0x0006BEE0`)

Die Disassemblierung von `SET_VEHICLE_LIGHTS`, `SET_VEHICLE_FULLBEAM`, `SET_VEHICLE_INDICATOR_LIGHTS` und `_GET_LIGHTS_STATE` zeigt das neue **Hash-basierte RAGE-VI-Lichtkanalsystem** (Komponente `0x04E9DBE0`, Swiss-Table-Lookup `0x0006BEE0` auf 32-Bit-Lichtkanal-Hashes):

- **`_GET_LIGHTS_STATE(Entity veh, int lightChannelHash)` (`0x67AB7A0838693A63`, Handler `0x04A83F70` → `0x04AB14C0` → `0x0006BD00`):**
  - Erwartet in `Arg 1` **keinen Index `0/1/2`**, sondern den exakten 32-Bit-Lichtkanal-Hash aus `.rdata`:
    | Kanal | Global-RVA | Verifizierter 32-Bit-Hash | Zugehöriger Setter |
    |---|---|---|---|
    | Abblendlicht / Scheinwerfer | `0x06700B88` | **`0xC6A2C4F2`** | `SET_VEHICLE_LIGHTS(veh, 2)` an / `SET_VEHICLE_LIGHTS(veh, 1)` aus (`0x6AD351829D60F5F1`; `0x058E0259: cmp edi, 3` — nur `0..2` gültig!) |
    | Fernlicht (Fullbeam) | `0x06700B8C` | **`0xE3A0BAC9`** | `SET_VEHICLE_FULLBEAM(veh, BOOL)` (`0x9408EC238C9C66B2`) |
    | Blinker (`turnSignal = TRUE`, links) | `0x06700B84` | **`0xE91D4563`** | `SET_VEHICLE_INDICATOR_LIGHTS(veh, TRUE, BOOL)` (`0x1561A233A564614A`) |
    | Blinker (`turnSignal = FALSE`, rechts) | `0x066CEA30` | **`0xF9C8D7FC`** | `SET_VEHICLE_INDICATOR_LIGHTS(veh, FALSE, BOOL)` (`0x1561A233A564614A`) |
- **Hupe (Verifiziert):**
  - `PED::_IS_PED_PRESSING_HORN(Ped driver)` (`0x379EC409C764E2E7`, Handler `0x04BD1390` → `0x04BE7370`): prüft Ped-Zeitstempel-Slot `0xC5` gegen den Spiel-Timer `[0xABBEF40]` (`< 250 ms` → `TRUE`).
  - `VEHICLE::_PLAY_VEHICLE_HORN_FOR_DURATION(Vehicle, int durationMs)` (`0x73018455AC002583`, Handler `0x04A8C540` → `0x04AA5940`).
  - `VEHICLE::_STOP_VEHICLE_HORN(Vehicle)` (`0xF11E7CCD193A47CC`, Handler `0x04A95A40` → `0x04A9A770`).

---

## 4. S4.7 Alle Fahrzeugarten — Kritische 64-Bit-Modell-ABI!

Sämtliche `IS_THIS_MODEL_A_*`-Natives in `1.0.2.1` laden **`mov rcx, qword ptr [rax]`** — also den **vollen 64-Bit-Modell-Hash**! Der generierte Wrapper `VEHICLE::IS_THIS_MODEL_A_BOAT(Hash)` (`Hash = uint32_t`) würde 64-Bit-Modelle abschneiden und muss daher über `lh::invoke<BOOL>(nativeHash, uint64_tModel)` aufgerufen werden:

| Native | Hash | Handler → Ziel | ABI & Zweck |
|---|---|---|---|
| `IS_THIS_MODEL_A_BIKE` | `0xDEDA33888CCE42E0` | `0x04A89780` → `0x0213BE40` | `(uint64_t model) -> BOOL` (Motorrad) |
| `IS_THIS_MODEL_A_BICYCLE` | `0xD7CA5AE9D45F5198` | `0x04A89720` → `0x0213BE90` | `(uint64_t model) -> BOOL` (Fahrrad) |
| `IS_THIS_MODEL_A_QUADBIKE` | `0xEAFCEB0E8164EABF` | `0x04A899C0` → `0x0213BCA0` | `(uint64_t model) -> BOOL` (Quad) |
| `IS_THIS_MODEL_A_BOAT` | `0xA48BC4EA86630383` | `0x04A897E0` → `0x0213BDF0` | `(uint64_t model) -> BOOL` (Boot) |
| `_IS_THIS_MODEL_A_JETSKI` | `0xB9874E62FB539C94` | `0x04A89900` → `0x0213BD20` | `(uint64_t model) -> BOOL` (Jetski) |
| `IS_THIS_MODEL_A_HELI` | `0x6241EB3F464A92E9` | `0x04A898A0` → `0x0213BD70` | `(uint64_t model) -> BOOL` (Hubschrauber) |
| `IS_THIS_MODEL_A_PLANE` | `0x535078529427C5E3` | `0x04A89960` → `0x0213BCE0` | `(uint64_t model) -> BOOL` (Flugzeug) |
| `SET_HELI_BLADES_SPEED` | `0xA8495F4E84092CC4` | `0x04A8FC60` → `0x04AA1CE0` | `(Entity, float 0..1)` (Heli-Rotor) |
| `GET_LANDING_GEAR_STATE` | `0xE0A329F24C24000F` | `0x04A83D70` → `0x04AB1680` | `(Entity) -> int` (`0` ausgefahren, `1` fährt ein, `2` fährt aus, `3` eingefahren, `4` defekt) |
| `CONTROL_LANDING_GEAR` | `0xEA900015AEBAFFA7` | `0x04A80000` → `0x04AB9EB0` | `(Entity, int state)` |
| `IS_BOAT_ANCHORED` | `0x9189233313C710AC` | `0x04A889A0` → `0x04AA8C00` | `(Entity) -> BOOL` |
| `SET_BOAT_ANCHOR` | `0xFA46D9A65154FBB0` | `0x04A8E620` → `0x05E8B8E0` | `(Entity, BOOL)` |

## S4.1+, S4.2+ und S4.8 · Offline-Prüfung vom 13.12.2026

Geprüft mit `python -I ../luzhook/tools/native_handler.py <Hash oder RVA> --depth 1` am Build 1794606036, dazu die Folgezweige einzeln und die Aliase in `src/native_table.inc`. Die Befunde belegen die ABI. Animation, hörbarer Senderwechsel und tatsächliche Abwurfreaktion bleiben Spieltests. Keine neuen `*_THIS_FRAME`-Aufrufe.

- **E04** ist offen. `0x04ED0030` ist **kein Funktionsanfang**. Ab `0x04ED0020` sieht man bei `0x04ED002E` ein vier Byte langes `add rsp, 0x20`, danach Pops und bei `0x04ED0039` einen Sprung. Diese Adresse niemals als `commit_phys_sync` aufrufen. Der bestehende Winkel-Setter `03C12E90 → 05DAAB90` prüft die Ergebnisse von `7BA630` und `50BB780`. Den bisherigen Rotationspfad bis zum Vergleich bei >90 FPS beibehalten. Bei bestätigtem Zittern Winkelabweichung über ±π normalisieren, 0,08 rad Totzone und gedämpfte Winkelgeschwindigkeit gegen die bisherige Nullsetzung prüfen. Keine doppelte Matrix- und PD-Korrektur.
- **Sitz**. `B92F63573DF1AF55` bei `04BFA020 → 05803700` liest zwei 16-Byte-Handles, dann bei +32/+40/+48/+56 Timeout, Sitz, Tempo (float) und Flags. Gleiche ABI wie der bestehende Einstieg. `E4B883B7859ACA96` bei `04BF8DA0 → 04C034C0` liest einen Ped und einen int, akzeptiert unsigned 0 bis 4 nach Typprüfung. `04C03500` prüft Ped und Komponenten nach `1B61240`, `4EF6280` und `4EFD450`. Modus 1 gemäß Vorgabe nur für die eigene Puppe.
- **Tempo**. `5ACC207E04945AEF → 02084A20` nimmt ein Entity, prüft die Resultate von `7BA630` und `50BB780` und liefert einen float.
- **Radio**. Der [VISE-Abgleich für 1.0.2.1, §2](https://github.com/letilav0/VISE/blob/main/docs/re-deep/explosions-radio-weapons-1.0.2.1.md) bestätigt Index, Aus-Wert, Entity-Override-Zeiger und Entfernung. `3F95236C1750883B → 04BF4920 → 04C07EA0 → 017F1FF0` sucht die Stationsadresse in der lokalen Tabelle, bei Fehlschlag kommt 255 zurück. `FB9357464D7135EA → 04C07DD0 → 05335960` prüft den Index gegen +0x840 und liest den Hash über +0x360/+8 nach Nullprüfungen. Dasselbe Feld vergleicht `055ABF30`. Kein Sendername als C-String. Sonderwert `EBE23568` (Zufallspfad mit Division in `009C9040`) bleibt gesperrt.
- **Override**. `334FA1E99A0A0520` bei `04BF73E0` liest Entity und einen nicht leeren Zeiger. `01976EC0` prüft das Entity nach `350170` und reicht den Datensatz bei +8 an `01976F80`. Der liest bis einschließlich +0x29 relativ zum Nutzteil und übersetzt synchron in eine interne Struktur. 16-Byte-ausgerichteter 64-Byte-Speicher, Bereich 8 wie beim Entfernen, Stationshash bei absolut +12, übrige Felder null. `01976F50` prüft die Audio-Komponente nach `183B4C0`, der andere Zweig `04C05810` prüft den Handle und das Ergebnis von `245CFF0`. `A39D75E25DCB8010 → 04C046B0` löst die Senderbindung. Für 255 gilt `E762788D92177600 → 04BFB230` mit Entity und false, Rücknahme über `4ED9D3B85094E07B → 04C04620`. Beide prüfen das Entity und die optionale Audio-Komponente. Die Bedeutung der Nullwerte im Override und die Wirkung bei stummem Radio sind live zu bestätigen.
- **Gespann**. `613CF8BE307985DC → 04A87240 → 05E8BD40` prüft Handle, Ergebnis von `D35050` und `4E4F2A0`. Der Erfolgszweig `05E8BD85` schreibt über `2A6520` (Modus 2) in einen ausgerichteten Entity-Ausgabepuffer. `C0A55E5736330E13 → 04A82FB0 → 04AB2880` prüft Handle, Typ und `4DC40B0`, liefert über `1FBBAC0` ein Entity in zwei Zellen. Deshalb zusätzlich Fahrzeugtyp und Schutzregeln prüfen. Kein Attach-Aufruf auf fremden Originalen.
