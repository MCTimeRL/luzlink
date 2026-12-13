# Forschung S3.10: Streaming, Kollision & Fern-Blip (GTA VI `1.0.2.1`)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (PE-Zeitstempel `1794606036`, Xbox Series `1.0.2.1` unter VODKA).
Alle Handler wurden offline mit `python -I ..\luzhook\tools\native_handler.py` geprüft und mit [native-quellen.md](native-quellen.md) abgeglichen.

---

## 1. Kollisions-Nachladen (`STREAMING` / `ENTITY`)

| Native | Hash | Handler / Callee | Verifizierte ABI & Verhalten |
|---|---|---|---|
| `STREAMING::REQUEST_COLLISION_AT_COORD` | `0x9D5FCC36F5C8DF0E` | `0x04469E80` → `0x0446BD00` → `0x00C1B9E0` | `(Vector3) -> void` (16-Byte-`xmm0`, fordert Kollisions-Tiles an Koordinate nach, ohne den Spieler-Streaming-Fokus wegzuziehen) |
| `STREAMING::REQUEST_ADDITIONAL_COLLISION_AT_COORD` | `0xAF2E76B07C5728E9` | `0x0445C680` → `0x0446BD00` | Identischer interner Zielpunkt wie `REQUEST_COLLISION_AT_COORD` |
| `ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG` | `0x12B7F8D164611CE5` | `0x03C14600` → `0x02083230` → `0x01524FD0` | `(Entity, BOOL) -> void` (persistent; `xor bl, 1` setzt das Entity-Collision-Load-Bit, null-sicher) |
| `ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY` | `0xAD4630A3414E9FF6` | `0x03C0CE60` → `0x02084750` | `(Entity) -> BOOL` (liest Matrix-Position `[ent + 0x70]` und fragt Streaming-Kollisions-Manager `[0x0AAD3E50]` ab) |
| `INTERIOR::GET_INTERIOR_FROM_ENTITY` | `0xA89B909E4BE89767` | `0x03E85E00` → `0x007BA550` | `(Entity) -> int` (`0` im Freien, sonst Interior-ID für `Msg::FarPresence`) |

**Wichtiger Hinweis zur Tickrate (~17–21 Hz VODKA):**
- `SET_ENTITY_LOAD_COLLISION_FLAG`, `FREEZE_ENTITY_POSITION`, `SET_ENTITY_VISIBLE` und `SET_ENTITY_COLLISION` sind alle **persistent** (keine `*_THIS_FRAME`-Lücken).
- `REQUEST_COLLISION_AT_COORD` wird während `StreamingIn` (bis `HAS_COLLISION_LOADED_AROUND_ENTITY == TRUE` oder max. `1,5 s` Sicherheits-Timeout) sowie im Randbereich `100–320 m` gedrosselt mit `5 Hz` (`200 ms`) aufgerufen (`< 0,05 ms`/Tick).

---

## 2. Fern-Partner-Blip (`MAP` / `HUD`)

| Native | Hash | Handler / Callee | Verifizierte ABI & Verhalten |
|---|---|---|---|
| `MAP::BLIP_ADD_FOR_COORDS` | `0x09692FFDAAB262AC` | `0x044BBFE0` → `0x044F8F20` | `(Hash style, Vector3 pos) -> int blipHandle`; sicher sichtbarer Style `1` (bestätigt in [native-quellen.md](native-quellen.md) §2.A) |
| `HUD::SET_BLIP_COORDS` | `0x1DC2B631B0098B0A` | `0x044C28C0` → `0x044EF2D0` | `(int blipHandle, Vector3 pos) -> BOOL` (null-sicher über `0x015446D0`) |
| `HUD::REMOVE_BLIP` | `0xB8555AB50D3C3625` | `0x044C2080` → `0x05E53300` | **Achtung Zeiger-ABI!** `0x05E53335 mov r8d, dword ptr [rsi]` dereferenziert `Arg 0` als Zeiger auf eine Handle-Zelle → zwingend `uint64_t cell = handle; HUD::REMOVE_BLIP(reinterpret_cast<uint64_t>(&cell));`! |

**Sicherheit beim Parken & Hot-Reload (`Einfg`):**
- Beim Ausblenden (`> 320 m`) wird die Puppe **nicht** gelöscht (schützt geliehene Story-Leads / `PERSCHAR` und verhindert Neuspawn-Ruckler), sondern über `Puppet::setFarParked(true)` unsichtbar, kollisionsfrei und eingefroren geparkt; das temporäre Nicht-S3.1-Geist-Fahrzeug (`veh_`) wird beim Wegfahren sauber aufgeräumt und bei Rückkehr automatisch neu erstellt.
- Der Fern-Blip wird über einen RAII-/Reset-Wrapper beim Wechsel zurück auf `Near`, bei Verbindungsverlust, `leave()` und vor dem Entladen sicher per `REMOVE_BLIP(&cell)` entfernt (kein Blip-Leak).
