# Forschung F13: GTA VI `1.0.2.1` Ziel-Fokus-Prompts & Interaktionen (`_UI_PROMPT_*`, `PLAYER_INTERACTION`)

Stand: 2026-12-13 · Geprüft an `game_scarlett_master.exe` (Build `1794606036`) & `natives-1794606036.json` per Capstone-Disassembly.

---

## 1. Kern-Erkenntnis für Säule 14 (`LT`-Fokus-Menü auf Partner-Ped)

Im Spiel zeigt GTA VI beim unbewaffneten Anvisieren (`LT` gehalten) unten rechts ein natives Kontext-Menü über dem Zielnamen:

```
  TALK   (A)
  TAUNT  (X)
─────────────
  JASON  (LT)
```

Die Disassembly von `game_scarlett_master.exe` beweist, dass das vollständige RAGE-Prompt- & Ped-Fokus-System vorhanden, aber für eigenen deutschen Text streng getypt ist:

---

## 2. Verifizierte Natives, RVAs & ABI-Schranken

| Native | Hash | RVA / Kette | Parameter / ABI | Disassembly-Befund & Sicherheitsstatus |
|---|---|---|---|---|
| `PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY` | `0x3CD0DB1EC11E0857` | `0x4501370` → `0x020F4C30` | `(int player, Entity* out, bool p2, bool p3) -> BOOL` | **Corroborated & null-sicher:** prüft Player/Ped/Int-Komponenten (`+0x10C8`, `+0x10E8`), `0x1FFFF`-Maske. Ideal um zu erkennen, ob der Spieler die Partner-Puppe mit `LT` anvisiert (`out` in `alignas(16)`!). |
| `PLAYER::_MODIFY_PLAYER_UI_PROMPT_FOR_PED` | `0x0658B9CA5C24C812` | `0x4504010` → `0x04514F70` → `0x0223BBE0` | `(int player, Entity ped, uint promptHash, int mode, bool show)` | **Null-sicher:** speichert pro Ped-ECS-Handle im Bucket (`+0x1098` → `0x0223BBE0`) Override-Flags. Damit lassen sich z. B. störende Standard-Prompts (`TAUNT`) gezielt auf `puppet_` ausblenden. |
| `HUD::_UI_PROMPT_REGISTER_BEGIN` | `0xA5AE6BE6FB06821B` | `0x44FBAD0` → `0x0451D0A0` | `() -> int prompt` | Allokiert Prompt-Struktur (`0xD00` Bytes) und registriert Handle im Prompt-Manager (`0xD3B910`). |
| `HUD::_UI_PROMPT_SET_CONTROL_ACTION` | `0x6B5F7DA74ACAD48B` | `0x450B7C0` → `0x0450C860` → `0x00B1B050` → `0x00508D50` | `(int prompt, Hash inputHash) -> int` | Löst Control-Hash in der Swiss-Table (`0x0AB77B90`) auf bis zu 4 Slots auf (`+0x30`, max 4). |
| **`HUD::UI_PROMPT_SET_TEXT`** | `0x62CFE87AB90C8339` | `0x0450C210` → `0x00508EC0` → `0x022DB6C0` | `(int prompt, int textLabelHash)` | **⚠️ KEIN RAW C-STRING!** Arg 1 ist ein 32-Bit-GXT-/TextLabel-Hash (`0x01816DD0` → `0x03756DB0` löst ihn gegen geladene GXT-Tabellen auf und speichert in `rcx+0xB50`). Niemals `const char*` als `int` übergeben! |
| `HUD::UI_PROMPT_SET_TAG` | `0xD1E3705136AD7FE8` | `0x0450C240` → `0x00508DB0` | `(int prompt, Any tag)` | Schreibt 64-Bit-Tag in `rcx+0xBD0`. |
| `HUD::_UI_PROMPT_CONTEXT_SET_VOLUME` (`_ENTITY`) | `0x998BDC41B2EF8BF9` | `0x450AD20` → `0x0450CC50` → `0x00350170` | `(int prompt, Entity e)` | Bindet den Prompt räumlich/kontextuell an ein Ped- oder Fahrzeug-Entity. |
| `HUD::_UI_PROMPT_CONTEXT_SET_POINT` / `_RADIUS` | `0xD3C7B04C517B3A11` / `0x48835B97F38E7FFE` | `0x450AD80` / `0x450ADE0` | `(int, Vector3)` / `(int, float)` | Orts-/Radius-Bindung ohne Entity (nützlich für Fahrzeuge/Objekte/Downed). |
| `HUD::UI_PROMPT_SET_HOLD_MODE` / `_AUTO_FILL_MODE` / `_STANDARD_MODE` | `0x8790E747CED66069` / `0xC83EBA29C316CD18` / `0x66888BE43399A986` | `0x450B930` / `0x450BEC0` | `(int, int)` bzw. `(int, int, int)` | Natives Halten-Füllen (Ring im Prompt) vs. Einzeldruck. |
| `HUD::_UI_PROMPT_REGISTER_END` / `_DELETE` | `0x5DD527460855D969` / `0xB2EC30A6FF121772` | `0x450AED0` / `0x450AE80` | `(int prompt)` | Aktiviert bzw. löscht Prompt-Handle sauber. **`_UI_PROMPT_DELETE` zwingend in `onScriptGone` (`Einfg`) aufrufen!** |
| `HUD::_UI_PROMPT_IS_JUST_PRESSED` / `_HAS_HOLD_MODE_COMPLETED` | `0xE2C0533AD878339E` / `0xBF10F9E81F09A0F9` | `0x450AFE0` / `0x450AF80` | `(int prompt) -> BOOL` | Polling-Abfrage im Skript-Tick. |
| `PLAYER::_CREATE_INTERACTION_PROMPT_WITH_PARAMS` | `0xD3CF049D2B06083D` | `0x4504D60` → `0x045141E0` | 18 Args → `int` | Höheres GTA-VI-Interaktions-Prompt-Objekt (gepaart mit `_REMOVE_INTERACTION_PROMPT` `0xD00BBC05BA38C563` / `_SET_INTERACTION_ACTION_LABEL` `0x6377BDA09140EF83`). |
| **`PLAYER::_SET_INTERACTION_ACTION_TEXT`** | `0xDA932CAEE92F54FB` | `0x45077B0` → `0x045112C0` → `0x02055010` | `(int action, Any textObj)` | **⚠️ SPERRFALLE FÜR NORMALE STRINGS!** `0x02055010` prüft Script-Heap (`[rip+0x8B7915D]`); liegt der Zeiger **nicht** im 2-MB-RAGE-Skriptheap, dereferenziert `0x0205503F` sofort **`*(ptr + 0x18)`** als `vtable`-Objekt! **NIEMALS** rohe C++-Strings übergeben! |
| `HUD::DOES_TEXT_LABEL_EXIST` | `0x8BA6C1B45C849525` | Verifiziert | `(int hash) -> BOOL` | Prüft gefahrlos vorab, ob ein GXT-Hash im aktuellen Build aufgelöst werden kann. |
| `PLAYER::_ADD_PLAYER_INTERACTIVE_FOCUS_PRESET_ON_ENTITY` | `0x1C4C804DE367770C` | `0x44FDBD0` | 15 Args | Nativ-Preset-Focus (mit `DISABLE_PLAYER_INTERACTIVE_FOCUS_PRESET` `0xBDA0EE0E3985B6EF`), ebenfalls Script-Heap-prüfend. |

---

## 3. Schlussfolgerung für die S14-Umsetzung (Sichere Doppel-Strategie)

1. **Native Engine-Integration ist möglich**, hat aber zwei klare Grenzen:
   - `_UI_PROMPT_*` braucht entweder existierende GXT-TextLabel-Hashes (`UI_PROMPT_SET_TEXT`) oder eine in `LuzHook` geprüfte GXT-Lookup-Erweiterung auf `0x03756DB0`, um eigene deutsche Labels nativ darzustellen.
   - Ohne GXT-Registrierung oder passende `INPUT_*`-Hashes aus `0x0AB77B90` zeigt `_UI_PROMPT_*` sonst leere/englische Platzhalter oder falsche Tastensymbole.
2. **Optimaler Plan (`Auto`-Hybrid):**
   - **Fokus-Erkennung nativ (`0,03 ms`):** `GET_PLAYER_INTERACTION_TARGET_ENTITY` (+ Fallback-Vektorblick/Abstand) steuert den aktiven Kontext (`Partner zu Fuß`, `Am Boden`, `Gemeinsames Auto`, `Begleiter-Befehl`).
   - **Kontext-Slot-Darstellung:**
     - **A) Native-Schiene** (wenn GXT-Label-Hook / verifizierte `INPUT_*`-Actions aktiv): registriert echte `_UI_PROMPT_*`-Einträge (samt nativer Kreis-Füllung & Controller-Icon) direkt im `JASON (LT)`/`LUCIA (LT)`-Panel und räumt sie per `_UI_PROMPT_DELETE` sauber wieder ab.
     - **B) Pixelgleiches `luzui` Bottom-Right Native-Anchor-Menü (`0,00 ms` Skriptlast im D2D1-Renderthread):** Solange dynamische deutsche Texte mit Preisen/Rollen (`Charakter tauschen`, `500 $ geben`, `Medkit geben`, `Fahrersitz tauschen`) nötig sind oder `native` GXT-Labels fehlen, zeichnet `luzui` den identisch gestalteten Prompt-Stapel bündig direkt über dem unteren rechten `JASON (LT)` / `LUCIA (LT)`-Bereich (mit runden Button-/Taste-Glyphen und animiertem Kreis-Haltebalken) — und ersetzt damit die bisherige schwebende Kopf-Pille `"T halten · Charakter tauschen"`.
   - **Offline-/In-Game-Vorprüfung vor erster Implementierung (`S14.1`):**
     - Swiss-Table `0x0AB77B90` im laufenden Prozess/EXE nach den gängigen `INPUT_*`-Hashes (`INPUT_CONTEXT`, `INPUT_FRONTEND_*`, `INPUT_TALK`, `INPUT_RELOAD`, `INPUT_INTERACT_*`) auslesen;
     - `0x03756DB0` (TextLabel-Auflösung) auf sichere In-Memory-GXT-Registrierung bzw. existierende GTA-VI-Hashes testen (optional in `LuzHook.dll` mit SEH-Schutz);
     - Sichtbare Koordinate der `TALK`/`TAUNT`/`JASON (LT)`-Container für 16:9 & Ultrawide exakt kalibrieren, damit sich beim `LT`-Fokus **nichts** überlagert.

---

## 4. Vertiefende Disassembly-Befunde (`1.0.2.1` Build `1794606036`, Nachtrag 2026-12-13)

### 4.1 Warum echte native Ersetzung deutscher Prompts limitiert ist — und wie Vanilla `TALK`/`TAUNT` sauber verschwindet

1. **`UI_PROMPT_SET_TEXT` (`0x62CFE87AB90C8339` → `0x0508EC0` → `0x022DB6C0` → `0x01816DD0` → `0x03756D50`):**
   - `0x01816DD0` übergibt strikt `r8d = gxtHash` und `r9 = nullptr` an `0x03756D50`. GTA VI `1.0.2.1` besitzt keinen `VAR_STRING`-/Literal-Native (geprüft in `natives-1794606036.json`).
   - Direktaufrufe in den internen refcounted String-Pool `0x8FDCA48` (`0x03756DB0` / Destruktor `0x011E2830`) sind für ASI-Hot-Reload (`Einfg`) unsicher, und `_UI_PROMPT_SET_CONTROL_ACTION` unterstützt nur feste GTA-`INPUT_*`-Actions statt frei belegbarer `T`/`Q`/`G`/`Tab`-Tasten oder Seitenwechsel (`1/2`).
2. **Echte `TALK`/`TAUNT`-Unterdrückung über `CInteractionManager` (`[image + 0xA9B3E18]`):**
   - Die frühere Vermutung `0xA65EBAB4` war ein falscher RDR2-Hash. Die echten GTA-VI-`1.0.2.1`-Lockon-Input-Hashes im `.rdata`-Block `0x6191A80` lauten:
     - `INPUT_INTERACT_LOCKON` = `0xF8982F00`
     - `INPUT_INTERACT_LOCKON_NEG` = `0x26A18F47`
     - `INPUT_INTERACT_LOCKON_POS` = `0xF63A17F9`
     - `INPUT_INTERACT_LOCKON_ROB` = `0x9FA5AD07`
   - `PLAYER::_MODIFY_PLAYER_UI_PROMPT` (`0x0F91BE31F8AE2B9E` → `0x0223BB10` → `0x036D5170`) schlägt im globalen `CInteractionManager` (`mgr = *(void**)(image + 0xA9B3E18)`) über `0x00040480` alle registrierten Prompts (`count = *(uint32_t*)(mgr + 0xAC)`, `prompts[i] = *(void**)(mgr + 0xB0 + i*8)`, `hash = *(uint32_t*)(p + 0x24)`) nach und setzt `mode=1` → `*(uint8_t*)(p + 0x600)` (Sichtbarkeit) bzw. `mode=0` → `*(uint8_t*)(p + 0x601)` (Aktiviert).
   - `0x04F9FED0` prüft, ob ein Prompt aktiv ist (`state = *(int32_t*)(p + 0x70)` ∈ `{1, 7, 8, 9}`).
   - **Sichere Strategie:** Sobald der Spieler die Partner-Puppe aktiv anvisiert (`GET_PLAYER_INTERACTION_TARGET_ENTITY == puppetPed`), liest das Plugin die aktuell aktiven Prompt-Hashes lesend unter SEH aus `CInteractionManager` aus, blendet sie gezielt über die offiziellen Natives `_MODIFY_PLAYER_UI_PROMPT_FOR_PED(player, puppet, hash, 1/0, FALSE)` + temporäres `_MODIFY_PLAYER_UI_PROMPT(player, hash, 1/0, FALSE)` aus und stellt **jeden einzelnen Hash** sofort bei Fokusverlust, Sitzungsende und in `onScriptGone` (`Einfg`) sauber wieder auf `TRUE`.

### 4.2 Null-Lag-Kameraprojektion für das Partner-Kopfschild (`grcViewport` + Entity-Sektorkoordinaten)

Bisher projizierte `plugin/main.cpp` das Kopfschild im ~17–21-Hz-Skript-Fiber per `GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD` (`0x3374F13934AF2850`), was beim schnellen Umschauen ~50 ms Nachziehen im 60–144-Hz-D2D1-Renderthread erzeugte.

Disassembly-Kette von `GET_SCREEN_COORD_FROM_WORLD_COORD` (`0x03C0C570` → `0x029E3070` → `0x051FCC50` → `0x04FA03F0` → `0x04F1D2E0` → `0x04F1D350`):
- **Live-Viewport (`grcViewport`):** `vp = *(uint8_t**)(image + 0xA94D9F0) + 0x10` (Fallback-Array `image + 0xA94BBB0 + slot * 0x730`, Render-Slot `*(int*)(image + 0xA210CB8 + 0x5C)`).
- **4×4-Matrizen im Viewport (`0x04F1D350`):** `A = vp+0x00`, `B = vp+0x40`, `C = vp+0x80`, `D = vp+0x200` (Spaltenvektoren) → `Full = D * (C * (B * A))` → `clip = Full * (wx, wy, wz, 1)` → `screenPx = clip / clip.w`.
- **Bildschirm-Auflösung (`0x04FA0445`):** `resX = *(int32_t*)(image + 0x99FECF8)`, `resY = *(int32_t*)(image + 0x99FECFC)` → `normX = screenPx.x / resX`, `normY = screenPx.y / resY`.
- **Live-Entity-Weltkoordinaten (`GET_ENTITY_COORDS` `0x003501B0` → `0x04DC3790`, Konstante `0x6159C90 = {32, 32, 0, 0}`):**
  - Bei `entityPtr + 0x70` stehen 16 Bytes `{float lx, float ly, float lz, int16_t sx, int16_t sy}`.
  - Exakte Weltposition: `wx = lx + sx * 32.0f`, `wy = ly + sy * 32.0f`, `wz = lz`.
- Damit projiziert der D2D1-Renderthread das Kopfschild **auf jedem einzelnen Present-Frame (0,00 ms Skript-Fiber-Last, 0 Natives, kein `VirtualQuery`)** exakt mit der aktuellen GPU-Kamera — absolut flüssig beim Umschauen!
