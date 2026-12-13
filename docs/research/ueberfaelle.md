# Engine- & ABI-Befunde: Überfälle, Geiseln, Beute & Flucht S6.1–S6.5 (`game_scarlett_master.exe` `1.0.2.1`)

Verifiziert mit `python -I ..\luzhook\tools\native_handler.py` am Binary `game_scarlett_master.exe` (Build `1794606036`, `1.0.2.1`) sowie gegen `..\luzhook\src\cash.cpp`.

---

## 1. S6.4 Geld, Wallet-Auszahlung & Kassen-/Tresen-Beute

1. **Wichtige Falle — `GET_PED_MONEY` / `SET_PED_MONEY` ist NICHT das Spieler-Wallet!**
   - Disassembly von `GET_PED_MONEY` (`0x45784518C096EBA4` → `0x04BE9680`: `movzx eax, word ptr [rax + 0x54]`) und `SET_PED_MONEY` (`0x797B3E4A563769F1` → `0x04BE03F0`: `mov word ptr [rax + 0x54], si`): verwaltet lediglich das 16-Bit-NPC-Taschengeld bei Tod/Drop, **nicht** das echte Spieler-Bargeld.
2. **Echtes Spieler-Bargeld in GTA VI `1.0.2.1` (`LuzHook`-SDK-Brücke):**
   - Das Spieler-Bargeld ist das Inventar-Item `currency_cash` (JOAAT **`0x7C407083`**).
   - **Lesen (Skript-Fiber):**
     1. Inventar-Handle holen: `lh::invoke<uint32_t>(0x5C09919CEC2DCB5Dull, playerPed)` (`kInventoryOfPed`).
     2. Bestand lesen: `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, 0x7C407083u, TRUE)` (`0x0368842118780FA2`, Handler `0x03E8A820` → `0x03EA75E0`).
   - **Schreiben / Auszahlen (Skript-Fiber, hot-reload-sicher per `GetProcAddress`):**
     - `LuzHook.dll` exportiert `LH_API int setStoryCash(long long amount)` (`dev\luzhook\src\cash.cpp`): setzt den genauen Bargeldbestand (`0..999.999.999`). Rückgabewert `1` = sofort erledigt, `2` = asynchrone Erstsuche läuft (in den nächsten Frames erneut aufrufen), `0` = nicht verfügbar (dann Fallback auf virtuelles Koop-Ledger bis S7.1).
3. **Kassen- & Objekt-Beute (`ENTITY::_GET_LEFTOVER_LOOT_CASH_AMOUNT` / `_SET_LOOT_CASH_AMOUNT`):**
   - `_GET_LEFTOVER_LOOT_CASH_AMOUNT` (`0xFAEE8DE190FD4A1A`, Handler `0x03E866B0` → `0x05EFF4F0`, `(Entity) -> int`): null-sicher, liefert verbleibendes Beute-Bargeld an einem Loot-Objekt/Ped.
   - `_SET_LOOT_CASH_AMOUNT` (`0xBBBABB267446647A`, Handler `0x03E90AC0` → `0x0582A390`, `(Entity, int) -> BOOL`): schreibt `[lootComp + 0x1F0]` (lehnt negative Werte ab, gibt `FALSE` zurück falls das Objekt keine Loot-Komponente besitzt).
   - `_REGISTER_LOOTABLE_ENTITY` (`0x588B18CEA936D6EB`, Handler `0x03C10650` → `0x020837D0`, `(Entity) -> BOOL`).
   - Geldbündel auf Ladentresen sind in `1.0.2.1` reguläre Object-Pool-Props (`prop_am_com_cash_pile_used_02a` / `_03a` / `_04a`, vgl. [native-quellen.md](native-quellen.md)).

---

## 2. S6.1 & S6.3 Kassierer, Bedrohung & Geiseln

Alle Task- und Ziel-Natives sind im Binary persistent (keine `*_THIS_FRAME`-Lücken bei ~17–21 Hz VODKA-Tickrate):

| Native | Hash | Handler → Ziel | Verifizierte x64-Signatur & Hinweise |
|---|---|---|---|
| `PLAYER::GET_ENTITY_PLAYER_IS_FREE_AIMING_AT` | `0xF47CF152597E83EE` | `0x044FF1E0` → `0x045188C0` | `(int playerIdx, Entity* outEntity) -> BOOL` (`rdx = arg1`, 16-B-`Entity`-Out-Pointer) |
| `PLAYER::IS_PLAYER_FREE_AIMING_AT_ENTITY` | `0x978EC2DA73983EE3` | `0x045030C0` → `0x04515A50` | `(int playerIdx, Entity) -> BOOL` |
| `PED::_IS_PED_INTIMIDATED` | `0x47C1D415A88864AA` | `0x04BD0D20` → `0x05E8F0E0` | `(Entity ped) -> BOOL` (null-sicher) |
| `PED::IS_PED_USING_ANY_SCENARIO` | `0x7F07AEBCA854B5CF` | `0x0445FC30` → `0x020F3240` | `(Entity ped, BOOL includeNonTask) -> BOOL` (3 Zellen; Kassierer im Ruhezustand in Läden sind Scenario-Peds) |
| `LAW::_GET_IS_PED_SPOTTED_BY_LAW` | `0xEF280E0ED5DFF234` | `0x03E85F00` → `0x05A144A0` | `(Entity ped, int flags) -> BOOL` (3 Zellen; `flags=0`, prüft Sichtkontakt zu Polizei) |
| `TASK::TASK_HANDS_UP` | `0x865806EF0D154CE6` | `0x044C6A30` → `0x044E4910` | `(Entity ped, int durationMs, Entity facingPed, int timeToFaceMs, int flags)` (7 Zellen) |
| `TASK::UPDATE_TASK_HANDS_UP_DURATION` | `0x876C37CB56703502` | `0x044CBDF0` → `0x044D2130` | `(Entity ped, int durationMs)` (hält Hände hoch ohne Animations-Reset) |
| `TASK::TASK_COWER` | `0x716F71EAC14E0161` | `0x044C4A80` → `0x044EA840` | `(Entity ped, int durationMs, Entity threatPed, int flags)` (6 Zellen) |
| `TASK::TASK_FLEE_PED` | `0x9202831602BAE8A5` | `0x044C5260` → `0x044E8D00` | `(Entity ped, Entity threatPed, int flags, int durationMs)` (6 Zellen) |
| `TASK::TASK_COMBAT_PED` | `0xF8453B7B0E991B7B` | `0x044C4990` → `0x044EA980` | `(Entity ped, Entity targetPed, Hash, int, int, int)` (8 Zellen) |

---

## 3. S6.2 & S6.5 Flucht und Verstecken (Innenräume & Fahrzeug-/Lackwechsel)

- Baut direkt auf den in [fahndung.md](../fahndung.md) & [research/fahndung.md](fahndung.md) verifizierten Law-Natives (`LAW::_GET_IS_PED_SPOTTED_BY_LAW(ped, 0)`, `PLAYER::CLEAR_PLAYER_WANTED_LEVEL`) sowie `INTERIOR::GET_INTERIOR_FROM_ENTITY` (`0xA89B909E4BE89767`) auf.
- Die Deckungs- und Versteck-Signale (`EscapeCover` mit `kRobFlagHidden`/`kRobFlagDisguised`/`kRobFlagUnseen` sowie `EscapeClear`) laufen sauber über das für S6 reservierte `Ev::Robbery = 23` (32 B fix); sobald beide gekoppelten Spieler `4 s` lang gedeckt und ungesehen bleiben, ruft der Host `WantedController::clearCoupledEscape()` auf und sendet `EscapeClear`, sodass beide gemeinsam auf `0★` fallen (keine Änderung am `Ev::Wanted = 20`-Wire-Format nötig).
