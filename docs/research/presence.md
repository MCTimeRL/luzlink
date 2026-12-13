# Offline-Engine-Prüfung: S9.2 Innenräume & Portal-Tracker-Refresh + S9.3 Nebenaktivitäten parallel

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036` unter VODKA).
Alle verwendeten Natives wurden vorab offline mit `python -I ..\luzhook\tools\native_handler.py <hash> --depth 1` geprüft und gegen [richtlinien.md](../richtlinien.md) §4 (Blacklist & `[0x0AAD44E0]`-Spinlock-Gesetz) sowie [vergleich-menyoo.md](../vergleich-menyoo.md) §2.1 (Portal-Tracker-Bug `#30`/`#52`) abgeglichen.

---

## 1. S9.2 Verifizierte `INTERIOR`- & Portal-Tracker-Natives (0 `[0x0AAD44E0]`-Leak-Risiko)

| Native | Hash | Handler → Callee | Signatur / Disassembly-Befund |
|---|---|---|---|
| `INTERIOR::GET_INTERIOR_FROM_ENTITY` | `0xA89B909E4BE89767` | Verifiziert (`shops.cpp`) | `(Entity) -> int`: liefert lokale Interior-ID (`0` im Freien). **Null-sicher.** |
| `INTERIOR::GET_ROOM_KEY_FROM_ENTITY` | `0x14AD5039F891B91F` | Verifiziert (`shops.cpp`) | `(Entity) -> Hash`: liefert Raum-Hash innerhalb eines Gebäudes. **Null-sicher.** |
| `INTERIOR::GET_KEY_FOR_ENTITY_IN_ROOM` | `0x61E0B9FCD8284908` | `0x03E86270` → `0x03EB1220` | `(Entity) -> Hash`: volle 16-Byte-`Entity`, zweifacher NULL-Check (`test rax, rax; je 0x3eb12a0`), liest `[rax+0xA0]`. **Null-sicher.** |
| `INTERIOR::GET_INTERIOR_AT_COORDS` | `0xA3B96F8F322C9361` | `0x03E85D40` → `0x01B824C0` | `(Vector3) -> int`: löst die lokale Interior-ID zu einer Weltkoordinate auf (wichtig, weil lokale Interior-IDs zwischen Host und Gast abweichen können!). **Null-sicher.** |
| `INTERIOR::IS_VALID_INTERIOR` | `0xA6086093FE83E4CE` | `0x03E89C20` → `0x03EA0540` | `(int) -> BOOL`: prüft Pool-Index und Generation gegen `[0x9E576C8]`. **Null-sicher.** |
| `INTERIOR::IS_INTERIOR_READY` | `0x2BA240376BEA9F2D` | Corroborated | `(int) -> BOOL`: prüft, ob das Interior fertig gestreamt ist. **Null-sicher.** |
| `INTERIOR::PIN_INTERIOR_IN_MEMORY` | `0x4097FE9742C2CC15` | `0x03E8E980` → `0x03E9A260` | `(int) -> void`: prüft `0x7cd910` vor dem Pinning. Hält das Partner-Interior geladen, solange der Partner darin ist. **Null-sicher.** |
| `INTERIOR::UNPIN_INTERIOR` | `0x7EB09FAAF802E5F4` | `0x03E92FC0` → `0x03E942A0` | `(int) -> void`: prüft `0x7cd910`; **muss** beim Verlassen des Interiors, Trennen oder `Einfg`-Reload zwingend aufgerufen werden. **Null-sicher.** |
| `INTERIOR::FORCE_ROOM_FOR_ENTITY` | `0xB36896BA43D65676` | `0x03E84810` → `0x03EB37F0` | `(Entity, int interior, Hash roomKey)`: prüft zuerst `0x3ea0540(interior)`, dann zweifach Entity (`test rax, rax` + `0x7ba630`), dann Pool-Generation `[0x9E576C8]`. Aktualisiert den RAGE-Interior-/Portal-Tracker direkt! **100 % null-sicher.** |
| `INTERIOR::CLEAR_ROOM_FOR_ENTITY` | `0x4035EC575E89D2A4` | `0x03E83270` → `0x03EB85E0` | `(Entity) -> void`: zweifacher NULL-Check (`test rax, rax` + `0x7ba630`). Hebt den erzwungenen Raum sauber auf, sobald der Partner wieder im Freien steht. **Null-sicher.** |
| `INTERIOR::RETAIN_ENTITY_IN_INTERIOR` | `0xA0E940A3A429E98C` | `0x03E8FD40` → `0x03E96F70` | `(Entity, int interior)`: zweifacher NULL-Check, bindet die Puppe stabil an den Ziel-Interior-Proxy. **Null-sicher.** |
| `ENTITY::RESET_ENTITY_ALPHA` | `0xB88626548BB4610B` | `0x03C11D20` → `0x03C28C10` | `(Entity) -> void`: NULL-Check auf `Entity`, setzt Alpha nach Portal-Übergang zurück, damit die Puppe nicht ausgeblendet hängen bleibt. **Null-sicher.** |

### Warum `GET_INTERIOR_AT_COORDS` statt blinder Remote-`interiorId`?
In RAGE VI können dynamische Interior-Handles (`int`) je nach Streaming-Reihenfolge zwischen zwei PCs unterschiedlich vergeben sein. Deshalb überträgt S9.2 über `Ev::Presence (25)` **sowohl** `interiorId` + `roomKey` **als auch** die exakte Weltposition `pos` (`portalPos`). Auf der Empfängerseite löst `PresenceController` das Ziel-Interior zuerst über `GET_INTERIOR_AT_COORDS(pos)` auf (mit Fallback auf `interiorId` nur bei lokal gültigem `IS_VALID_INTERIOR`), pinnt es sauber per `PIN_INTERIOR_IN_MEMORY`, wartet auf `IS_INTERIOR_READY` und führt dann den Portal-Tracker-Refresh (`FORCE_ROOM_FOR_ENTITY` + `RETAIN_ENTITY_IN_INTERIOR` + `RESET_ENTITY_ALPHA` + `SET_ENTITY_VISIBLE(puppet, TRUE)`) aus!

---

## 2. S9.3 Nebenaktivitäten parallel

| Native / Quelle | Hash | Befund |
|---|---|---|
| `TASK::IS_PED_USING_ANY_SCENARIO` | `0x7F07AEBCA854B5CF` | Bereits in `robbery.cpp` mit 2-Arg-ABI `(Entity, BOOL)` verifiziert und `audit-natives.py`-sauber. Erkennt laufende Szenario-/Minispiel-Aktivitäten ohne Risiko. |
| `HUD::_UI_IS_MISSION_HUD_ITEM_VISIBLE` | `0x2500C6A2BC6DF401` | Verifiziert in `mission.cpp` (null-geschützt). |
| `localFrame()` (`LocalFrameCache`) | `plugin/game.h` | Liefert `me`, `myPos`, `inVeh`, `myCar` ohne zusätzliche `[0x0AAD44E0]`-Spinlock-Aufrufe! |

- **Verworfene Aliase:** `_ACTIVITY_SEND_EVENT_*`, `_TELEMETRY_ACTIVITY_*`, `_GET_TRACKED_ACTIVITY_GUIDS` sind unbestätigte `estimate low`/`r1-medium`-Aliase (teilweise Telemetrie- bzw. Blackboard-Wrapper) und werden **nicht** aufgerufen.
