# Forschung S3.7: Feuer, Explosionen & Zerstörung (GTA VI `1.0.2.1`)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` Build `1794606036` (`native_handler.py`).

Dieses Dokument hält die offline disassemblierten Handler, Parameter-ABIs und kritischen Speicher-/Ausrichtungsfallen im Namespace `FIRE` und bei `VEHICLE::EXPLODE_VEHICLE` für **S3.7** (und die künftige Mitnutzung von `Ev::ProjectileExplosion = 18` durch **S5.4**) fest.

---

## 1. Verifizierte Native-Handler & ABIs

| Native | ID (64-Bit) | Handler-RVA | Zellen / Signatur | Befund aus Disassembly |
|---|---|---|---|---|
| `FIRE::ADD_EXPLOSION` | `0x6256DACF8290A709` | `0x03C04930` → `0x0593BE00` | `(Vector3 pos, int type, float damageScale, BOOL audible, BOOL invisible, float cameraShake)` (7 Zellen) | `pos` (`+0x00..0x0F`), `type` (`+0x10`), `damageScale` (`+0x18`), `audible` (`+0x20`), `invisible` (`+0x28`), `cameraShake` (`+0x30`). Schreibt `damageScale` nach `[rdi+0x3C]`, `audible`/`invisible` nach `+0x54/+0x55`, `cameraShake` nach `+0x48`. Bei `damageScale = 0.0f` rein visuell/akustisch + Kamerawackeln ohne Fremdschaden. |
| `FIRE::IS_EXPLOSION_IN_SPHERE` | `0x27D3446F29D227B9` | `0x03C0E9D0` → `0x03C2BCB0` | `(int type, Vector3 pos, float radius) -> BOOL` (4 Zellen) | `type` (`+0x00`, `-1` für jeden Typ), `pos` (`+0x08..0x17`), `radius` (`+0x18`). |
| `FIRE::IS_EXPLOSION_IN_AREA` | `0xEC5DA52C7C6E45BC` | `0x03C0E8D0` | `(int type, Vector3 min, Vector3 max) -> BOOL` | Bounding-Box-Abfrage; für Nahbereichs-Erkennung ist `IS_EXPLOSION_IN_SPHERE` kompakter. |
| `FIRE::START_SCRIPT_FIRE` | `0xFBAFC777947C9E81` | `0x03C170A0` → `0x03C22D80` → `0x029E8970` | `(Vector3 pos, float spreadOrRadius, Any managedStrPtr, float durationOrScale, int flags) -> int` (6 Zellen) | **KRITISCHE FALLE (siehe §2.1):** Arg `p2` (`+0x18`) ist ein RAGE-VI-Managed-Pointer! Ist `p2 != 0`, dereferenziert der Handler `byte ptr [rdx + 0x14]` (Test auf Bit `0x04`). Bei `p2 == 0` verzweigt er sauber auf `xor r8d, r8d` (`nullptr`). **Immer `0` für `p2` übergeben!** |
| `FIRE::STOP_FIRE_IN_RANGE` | `0x42BDE8F724C70DB8` | `0x03C174E0` → `0x03C225D0` | `(Vector3 pos, float radius)` (3 Zellen) | Löscht aktive Feuer im Umkreis `radius` um `pos`. Pflichtweg zum Beenden abgelaufener/gestoppter Skript-Feuer (es existiert in `1.0.2.1` kein `FIRE::REMOVE_SCRIPT_FIRE`!). |
| `FIRE::GET_CLOSEST_FIRE_POS` | `0x80BB7D9E49B9049A` | `0x03C08F80` → `0x03C315E0` → `0x05484060` | `(Any alignedOutVec4Ptr, Vector3 searchPos) -> BOOL` (3 Zellen) | **KRITISCHE FALLE (siehe §2.2):** `0x03C315E0` lädt und schreibt `[rcx]` mit **`vmovaps xmmword ptr`** (16 Byte, 16-Byte-Alignment Pflicht!). Iteriert den echten Engine-Feuer-Pool (`0xAB83ED0..0xAB83EF0`). |
| `FIRE::GET_NUMBER_OF_FIRES_IN_RANGE` | `0x0519E1F7069E8439` | `0x03C0BC20` → `0x03C2E250` | `(Vector3 pos, float radius) -> int` (3 Zellen) | Schneller Vorab-Check (`> 0`), bevor `GET_CLOSEST_FIRE_POS` aufgerufen wird. |
| `FIRE::IS_ENTITY_ON_FIRE` | `0x31DA83C1E4283C8E` | `0x03C0E2C0` → `0x02083AE0` | `(Entity e) -> BOOL` (2 Zellen) | Prüft 16-Byte-Entity-Handle sauber; liefert `FALSE` bei ungültigem Handle. |
| `FIRE::START_ENTITY_FIRE` | `0x5BB297DD3B238BE7` | `0x03C16D70` → `0x03C231A0` | `(Entity e, float p1, int p2, int p3)` (5 Zellen) | Entzündet eine Entity (in S3.7 nur für geteilte S3.1-Kopien beim Empfänger genutzt, sofern `IS_ENTITY_ON_FIRE` vom Besitzer gemeldet wurde). |
| `FIRE::STOP_ENTITY_FIRE` | `0x3BF3E1677C6F8AE2` | `0x03C17470` → `0x03C226A0` | `(Entity e, BOOL p1, BOOL p2)` (4 Zellen) | Löscht Entity-Feuer gezielt beim Besitzer-Ende oder Verlassen. |
| `VEHICLE::EXPLODE_VEHICLE` | `0x13A896288A231261` | `0x04A81600` → `0x04AB5E70` | `(Entity veh, BOOL unused, BOOL isInvisible, Entity culprit)` (6 Zellen) | Liest `veh` (`+0x00`), `isInvisible` (`+0x18`, `+0x10` wird ignoriert), `culprit` (`+0x20`). |

---

## 2. Verifizierte Absturz- und Kompatibilitätsfallen

### 2.1 `START_SCRIPT_FIRE` Arg 3 (`p2`) darf niemals ein roher Integer oder C-String sein
Im Handler `0x03C170A0`:
```asm
03C170C5  mov    rdx, qword ptr [rcx + 0x18]
03C170C9  test   rdx, rdx
03C170CC  je     0x3c170dd
03C170CE  test   byte ptr [rdx + 0x14], 4
...
03C170DD  xor    r8d, r8d
```
In GTA V war Arg 4 von `START_SCRIPT_FIRE(x,y,z, maxChildren, isGasFire)` ein Integer/Bool. In GTA VI `1.0.2.1` ist die dritte Zelle ein **RAGE-VI-Managed-Pointer** (optionaler Feuer-Typ-String). Ein Wert wie `1` crasht sofort mit Access Violation auf `0x00000015`. LuzLink übergibt daher immer `0` (`Any(0)`).

### 2.2 `GET_CLOSEST_FIRE_POS` benötigt zwingend `alignas(16) float out[4]`
In `0x03C315E0`:
```asm
03C315E5  vmovaps xmm0, xmmword ptr [rcx]
...
03C31611  vmovaps xmmword ptr [rsi], xmm0
```
Ein normales 12-Byte-`Vector3` auf dem Stack ist nur 4-Byte-aligned und nur 12 Byte groß → `vmovaps` löst `#GP` (Crash) oder 4-Byte-Stack-Korruption aus. LuzLink übergibt ausschließlich `alignas(16) float outPos[4] = {};` an `GET_CLOSEST_FIRE_POS`.

### 2.3 `PLAYER::REMOVE_SCRIPT_FIRE_POSITION` (`0x35DECF1A3B15507B`) ist KEIN `REMOVE_SCRIPT_FIRE`
Der Handler `0x03E8F330` nimmt **0 Argumente** und liegt im Namespace `PLAYER`. Zum Beenden synchronisierter Bodenfeuer wird deshalb `FIRE::STOP_FIRE_IN_RANGE(pos, 2.5f)` verwendet (plus harte TTL-Begrenzung in `core/include/luzlink/explosions.h`, Standard 20 s).

---

## 3. Folgerungen für S3.7 & S5.4

- **Kein `*_THIS_FRAME`-Problem:** Weder `ADD_EXPLOSION` noch `START_SCRIPT_FIRE` noch `START_ENTITY_FIRE` hängen an 60-Hz-Per-Frame-Settern — voll kompatibel mit der ~17–21-Hz-VODKA-Skript-Tickrate (`OV-03`).
- **Keine Kettenreaktion:** Beim Empfänger werden S3.1-Kopien bereits mit `SET_ENTITY_INVINCIBLE(TRUE)` geführt; zusätzlich ruft der Empfänger `ADD_EXPLOSION` standardmäßig mit `damageScale = 0.0f` auf (`[world] explosion_damage=0`), und jede lokal erzeugte Remote-Explosion wird in ein kurzlebiges Echo-Unterdrückungsfenster (Position + Zeit) eingetragen, damit der Empfänger die gerade selbst abgespielte Partner-Explosion niemals zurückmeldet.
- **S5.4-Kompatibilität:** `Ev::ProjectileExplosion = 18` nutzt einen expliziten Sub-Tag (`Explosion = 1`, `FireStart = 2`, `FireStop = 3`, `EntityFire = 4`, reserviert `ThrowStart = 5`, `ThrowCancel = 6`), damit S5.4 später bruchfrei denselben reservierten Event-Slot nutzt.
