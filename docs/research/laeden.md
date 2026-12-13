# Engine- & ABI-Befunde: Läden, Werkstatt & Immobilien S7.2 / S7.5 / S7.6 (`game_scarlett_master.exe` `1.0.2.1`)

Verifiziert mit `python -I ..\luzhook\tools\native_handler.py --depth 2` am Binary `game_scarlett_master.exe` (Build `1794606036`, `1.0.2.1`) sowie gegen `..\luzhook\src\cash.cpp`, `..\luzhook\src\core.cpp` und `..\luzhook\docs\MONEY-LOOKS-MOVEMENT.md`.

---

## 1. Kritischer Cash-Native-Audit (Warum `cash` bisher haken konnte!)

Auf ausdrückliche Prüfung wurden alle Geld- und Inventar-Natives im Disassembly gegen `LuzHook` (`src/cash.cpp` + `src/core.cpp`) geprüft — dabei wurden **zwei konkrete Befunde** entdeckt:

1. **Root-Cause-Bug in `dev\luzhook\src\cash.cpp:157-168` (`callCount()`):**
   - `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` (`0x5C09919CEC2DCB5D`, Handler `0x03E8A2D0` → `0x03EA8150`) lädt per `03E8A2F6 vmovups xmm0, xmmword ptr [rax]` **alle 16 Byte (2 64-Bit-Zellen: `ped.lo` + `ped.hi`)** des `Entity`-Handles und übergibt beide Zellen an `0x03EA8150` → `0x526E340` → `0x4372D0` (liefert `0xFFFFFFFF` bei ungültigem Handle).
   - `LuzHook`s `nativeInit()` (`src/core.cpp:973`) setzt nur `g_argc = 0`, **nullt `g_args[]` aber nicht**.
   - `cash.cpp::callCount()` schob bisher nur **1 Zelle** (`nativePush64(ped)`), statt beider Zellen (`pedRet[0]`, `pedRet[1]`)! Beim zweiten Aufruf von `callCount()` innerhalb von `prove()` / `setCash()` stand in `g_args[1]` noch der alte Wert `0x7C407083` (`kCashItem`) vom vorherigen `kItemCount`-Aufruf → `_INVENTORY_GET_INVENTORY_ID_FROM_PED` erhielt ein korruptes 16-Byte-`Entity`, gab `-1` zurück, `prove()` fand 0 Einträge und `setStoryCash` scheiterte!
   - **Behoben in `dev\luzhook\src\cash.cpp`:** `callCount()` liest jetzt `pedRet[0]` + `pedRet[1]`, pusht beide 64-Bit-Zellen an `kInventoryOfPed` und prüft `inv != 0 && inv != 0xFFFFFFFFu`. *(Wichtig: `LuzHook.dll` beim nächsten Deploy mitbauen!)*
2. **Falscher Freund entlarvt — `_SET_ITEM_COUNT_FOR_PED` (`0xB6F2FCB5C3519AD7`) ist KEIN Cash-Setter!**
   - Disassembly von `0xB6F2FCB5C3519AD7` (Handler `0x04BD7370` → `0x04BE29E0` → `0x02FFC180` → `0x02FEC7D0`): greift auf `[rcx + 0x710]` (`CPedInteraction` / Animations-Interaktionsknoten) zu — es handelt sich um `_SET_INTERACTION_ITEM_FOR_PED`, **nicht** um Inventar-Bargeld!
   - **Fazit:** Es existiert in `1.0.2.1` weiterhin kein einfaches Native zum direkten Schreiben von `currency_cash` (`0x7C407083`). Lesen erfolgt über die zwei geprüften `INVENTORY`-Natives mit vollem 16-Byte-`Entity`, Schreiben über `LuzHook::setStoryCash` (per `GetProcAddress`, asynchroner Retry bei `rc == 2`) plus sauberem virtuellem Koop-Ledger-Fallback falls `LuzHook.dll` noch nicht aktualisiert ist.

---

## 2. Verifizierte S7.2-, S7.5- & S7.6-Natives (alle 100 % NULL-geprüft nach `call 0x4b40`)

Alle unten aufgeführten Natives wurden bis `--depth 2` auf lückenlose Entity-/Komponenten-Nullchecks geprüft (kein `[0x0AAD44E0]`-Spinlock-Leak möglich, vgl. [richtlinien.md](../richtlinien.md) §4):

| Native | Hash | Handler → Ziel | Signatur & Null-Sicherheitsnachweis |
|---|---|---|---|
| `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` | `0x5C09919CEC2DCB5D` | `0x03E8A2D0` → `0x03EA8150` | `(Entity [16 B]) -> int` (`-1` bei ungültig; `0x526E340` RTTI + `0x50AB0D0` Nullcheck) |
| `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` | `0x0368842118780FA2` | `0x03E8A820` → `0x03EA75E0` | `(int inv, Hash itemId, BOOL) -> int` (`currency_cash = 0x7C407083`) |
| `VEHICLE::SET_VEHICLE_FIXED` | `0x562E51A9867EED7D` | `0x04A93300` → `0x04A9D780` | `(Entity veh) -> void` (`0xD35050` `CVehicle`-RTTI `0xF820AAA9` + Nullcheck) |
| `VEHICLE::SET_VEHICLE_DIRT_LEVEL` | `0x116EA2F58A73CB9F` | `0x04A92AA0` → `0x05E8B700` | `(Entity veh, float [0.0..1.0]) -> void` (`0xD35050` + `0x4EC8C40` Nullcheck + Clamp `[0..1]`) |
| `INTERIOR::GET_INTERIOR_FROM_ENTITY` | `0xA89B909E4BE89767` | `0x03E85E00` → `0x007BA550` | `(Entity) -> int` (`0x7BA630` + `0x4D9D7A0` Nullchecks; `0` = außen) |
| `INTERIOR::GET_ROOM_KEY_FROM_ENTITY` | `0x14AD5039F891B91F` | `0x03E876E0` → `0x03EAFC50` | `(Entity) -> Hash` (`0x7BA630` + `0x4D9D7A0` + `0x4F57870` Bounds-/Nullchecks) |
| `CLOCK::SET_CLOCK_TIME` | `0x04D21127C5AD3A60` | `0x03CD69A0` → `0x03CDE5E0` | `(int h, int m, int s, BOOL imm) -> void` (`verified-high`, kein Entity-Dereference) |
| `CLOCK::ADD_TO_CLOCK_TIME` | `0x88FE2CC95483DAE3` | `0x03CCD6D0` → `0x03CEB050` | `(int h, int m, int s) -> void` (`corroborated`, für abgestimmtes S7.6-Schlafen) |
| `PED::_FORCE_SET_PED_ARMOUR_ON_BODY_PART` | `0xD4074D363491668F` | `0x04BCA200` → `0x04BE2490` | `(Entity ped, float val, int zone 0..5, BOOL dmg) -> void` (`0x526E340` + `cmp edx, 5` + Nullcheck; für F4-Kiosk-Weste) |

### 2b. S7.4 Waffen-Aufsätze, Tints/Finishes & Taschenlampe (alle 100 % NULL-geprüft)

| Native | Hash | Handler → Ziel | Signatur & Disassembly-Befund |
|---|---|---|---|
| `WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX` | `0x650F4A03C4C6F56C` | `0x04A82850` → `0x0213CE40` | `(Entity ped, int slot=0) -> Entity` (`0x526E340` Ped-RTTI + `0x50E1520` Nullcheck + Slot-Bitmaske `0x60F`) |
| `WEAPON::_GET_CURRENT_WEAPON_OBJECT_COMPONENTS` | `0x27977681D72C2E0B` | `0x04A82B50` → `0x04AB32D0` → `0x04AB3340` | `(Entity weapObj, uint64_t* outManagedArr) -> BOOL`: liefert RAGE-VI-Managed-Array (`count @ +0x08`, `stride @ +0x10`, `u32 hashes @ +0x28`) aller Aufsätze **und** Waffen-Finishes/Tints; 100 % Null-geprüft |
| `WEAPON::_ADD_WEAPON_OBJECT_COMPONENTS` | `0x7EB4D8252084C7E1` | `0x04A7E7C0` → `0x04ABDAB0` | `(Entity weapObj, ManagedU32Array* arr) -> BOOL`: liest exakt `count @ +0x08`, `stride @ +0x10`, `u32 elems @ +0x28` (kein GC-/Vtable-Zugriff auf `arr`, Stack-Struct sicher); 100 % Null-geprüft |
| `WEAPON::_IS_FLASHLIGHT_ON_WEAPON_OBJECT` | `0x0EDAF24C4F42011D` | `0x04A88E90` → `0x04AA8610` | `(Entity weapObj) -> BOOL`: sucht Komponente `0x0A370096` in `[CWeapon+0x758]` und liest `byte [comp+0x2C] & 1`; 100 % Null-geprüft |
| `WEAPON::_SET_FLASHLIGHT_ON_WEAPON_OBJECT` | `0xF293FF178DF6CD4B` | `0x04A8F6D0` → `0x04AA2170` | `(Entity weapObj, BOOL on) -> void`: sucht Komponente `0x0A370096` und schaltet Taschenlampe um; 100 % Null-geprüft |
| `WEAPON::_IS_WEAPON_MOD_ON_WEAPON_OBJECT` | `0x0BBE7D0D80981DB3` | `0x04A8B2B0` → `0x04AA68C0` | `(Entity weapObj, Hash modHash) -> BOOL`: prüft gezielt ob ein Aufsatz-Hash auf dem Waffenobjekt montiert ist; 100 % Null-geprüft |
| *(Falscher Name)* `GET_WEAPON_OBJECT_TINT_INDEX` | `0xCBF8B37FBB89EB79` | `0x04A87C00` → `0x04AA9930` | Liest `[CWeapon + 0x10]` = **`_GET_WEAPON_TYPE_FROM_OBJECT`** (Waffen-Hash, kein Tint-Index!). Tints/Finishes sind in GTA VI `1.0.2.1` reguläre Komponenten-Hashes aus `_GET_CURRENT_WEAPON_OBJECT_COMPONENTS`! |

---

## 3. F8-Erkenntnis (Shop- & Werkstatt-Skripte auf umgewandelter S2.1-Gastfigur)

Da Story-Shop- und Werkstatt-Skripte in GTA VI `1.0.2.1` unter Umständen an das aktive Story-`PERSCHAR` gebunden sind (offene Live-Prüfung `F8`), baut LuzLink zweigleisig:
1. **Nativer Weg (Standard):** Beide Spieler nutzen normale Läden/Werkstätten frei im Spiel; `EconomyController` erkennt Interior-Eintritt, Shop-Kassierer, Bargeld-Sprünge (`currency_cash`-Abnahme) und Live-Änderungen (S2.6 Outfits, S4.4 Fahrzeug-Mods, S5.2 Waffen) und synchronisiert Präsenz, Tuning & Reparaturen sofort über `Ev::Economy (24)` + S2.6/S4.4.
2. **F4-Koop-Fallback (für `F8`):** Falls ein Spiel-Shop/Werkstatt-Skript beim S2.1-Gast nicht reagiert, bietet **F4 → Sitzung** direkte, synchronisierte Alternativen mit realer `currency_cash`-Abbuchung (oder Ledger-Fallback):
   - **S7.2 Schnell-Kiosk:** Snacks (volle LP, `$100`) & Schutzweste (100 % Torso-Rüstung, `$250`).
   - **S7.5 Schnell-Werkstatt:** Fahrzeug reparieren (`SET_VEHICLE_FIXED`, `$250`) & Fahrzeug waschen (`SET_VEHICLE_DIRT_LEVEL(0.0)`, `$50`) — inkl. sofortiger S4.5/S4.4-Synchronisation an den Partner.
   - **S7.6 Unterkünfte & 4-Slot-Garage:** Bis zu 4 getunte Fahrzeuge in `mods\Luz\LuzLink\garage.ini` speichern/abrufen, Partner ins aktuelle Interior/Safehouse einladen und **kooperatives Schlafen (+6 Stunden)** mit Zwei-Spieler-Zustimmung auslösen.
