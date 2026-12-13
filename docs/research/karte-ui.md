# Forschung S16: Native Pause-Karte, Wegpunkte, GPS & UI-Sicherheit (GTA VI `1.0.2.1`)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (PE-Zeitstempel `1794606036`, Xbox Series `1.0.2.1` unter VODKA).
Alle Angaben wurden direkt gegen `natives-1794606036.json` und per Capstone-Disassembly gegen `game_scarlett_master.exe` geprüft.
Wie in [richtlinien.md](../richtlinien.md) §4 vorgeschrieben gilt: **Offizielle In-Game-Kalibrierung (`F15`) beim ersten Start von S16 markiert alle Laufzeit-Werte vor dem Aktivieren als geprüft.**

---

## 1. Übersicht der verifizierten Map- & Wegpunkt-Natives

| Native | Hash | Handler (`1.0.2.1`) | Verifizierte ABI & Bedeutung |
|---|---|---|---|
| `HUD::IS_WAYPOINT_ACTIVE` | `0x3954A11BDFD4E440` | `0x044C0DE0` → `0x00D8A740` | `() -> BOOL`, liest `@0x74FC268` (`+0x08` / `+0x2e`). Im Spiel bewährt (`LuzMenu`). |
| `MAP::_GET_WAYPOINT_COORDS` | `0x3C0878C4D64CF2F8` | `0x044BE440` → `0x044F6450` | `() -> Vector3`, liest `@0x74FC268`. Im Spiel bewährt. |
| `HUD::_SET_NEW_WAYPOINT_AT_COORD` | `0x43D5F41AED047FF0` | `0x044C3730` → `0x044EDDA0` → `0x022E06E0` | `(float x, float y, float z, int p3)`, `p3 = 0`. Sperrt `[0x0AAD44E0]`, setzt Wegpunkt auf `@0x74FC268`. |
| `HUD::SET_WAYPOINT_OFF` | `0xFDF2CBC60573BE17` | `0x044C4050` → `0x036BFF20` → `0x022ADAA0` | `() -> None`, löscht aktiven eigenen Wegpunkt. |
| `MAP::BLIP_ADD_FOR_COORDS` | `0x09692FFDAAB262AC` | `0x044BBFE0` → `0x044F8F20` | `(Hash style, Vector3) -> int`. **Wichtig (`OV-25`):** Style `1u` fällt in `0x02A57640` durch → zwingend `0x1857A152u` (`blip_style_objective`) o. ä. verifizierten Hash verwenden! |
| `MAP::BLIP_ADD_FOR_ENTITY` | `0x2591839EDC08B3D0` | `0x044BC040` → `0x044F8DE0` | `(Hash style, Entity, Hash key, int, Vector3, BOOL) -> int`. |
| `MAP::_BLIP_SET_STYLE` | `0x67B53D6E12269B48` | `0x044BC630` | `(int blip, Hash style) -> BOOL`, null-sicher. |
| `HUD::SET_BLIP_COORDS` | `0x1DC2B631B0098B0A` | `0x044C28C0` | `(int blip, Vector3) -> BOOL`, null-sicher. |
| `HUD::SET_BLIP_SCALE` | `0x84D05DA82C78BBE9` | `0x044BCE30` | `(int blip, float scale) -> BOOL`, null-sicher. |
| `MAP::_BLIP_OVERRIDE_COLOUR` | `0xB8122E322D15FD34` | `0x044BC410` | `(int blip, BOOL on, int colourHash) -> BOOL` (`COLOR_BLUE` `0x20D8288E`, `COLOR_ORANGE` `0x142600A0`, `COLOR_OBJECTIVE` `0x0490DEB3`). |
| `HUD::REMOVE_BLIP` | `0xB8555AB50D3C3625` | `0x044C2080` | **Zeiger-ABI:** `uint64_t cell = handle; REMOVE_BLIP(&cell);`. |
| `HUD::GET_BLIP_COORDS` | `0x684259FCDFE3CE68` | `0x044BE560` | `(int blip) -> Vector3`. |
| `MAP::_SET_PAUSEMAP_COORDS_WITH_RADIUS` | `0xB8D738A41F77B3E7` | `0x044C3850` → `0x044EDC60` → `0x022C9D80` | `(Vector3, float radius, BOOL)` auf `g_pauseMap` (`+0x470`, `+0x480`, `+0x485`). |
| `MAP::_CLEAR_PAUSEMAP_COORDS` | `0xBFD357D58360B320` | `0x044BD350` | `() -> None`. |
| `PATHFIND::GET_GPS_BLIP_ROUTE_FOUND` / `_LENGTH` | `0x41605FF979625534` / `0x0A37557A444BA3C3` | `0x0445E010` / `0x0445E060` | Route gefunden (`bool`) / verbleibende Streckenlänge (`int`) für UI-Anzeigen & Beifahrer-Pille. |

**Was in `natives-1794606036.json` NICHT existiert:**
- **0 Natives** für `CURSOR`, `MOUSE`, `IS_PAUSE_MENU_ACTIVE`, `GET_PAUSE_MENU_STATE` oder direkte Pause-Map-Klick-Callbacks (`UIAPPS` hat in `1.0.2.1` nur `_CLOSE_ALL_UIAPPS`).
- **Achtung RDR2-Namenskollisionen:** Frühere Notizen führten `0x4099BB3CF947ADCE` / `0xFD65655FBAC675BE` unter Scripted-GPS-Namen. In GTA VI `1.0.2.1` liegen diese Hashes bei `0x3C17180` / `0x3C17590` mitten zwischen `START_SCRIPT_FIRE` / `STOP_ENTITY_FIRE` / `ANIMPOSTFX` und **sind keine GTA-VI-GPS-Slots!** Sie werden in S16 **nicht** angefasst.

---

## 2. Reverse-Engineering der nativen Pause-Karte (`g_pauseMap` @ `0x74FC260`)

Über den Disassembly-Einstieg von `MAP::_SET_PAUSEMAP_COORDS_WITH_RADIUS` (`0x44C3850`), `_GET_WAYPOINT_COORDS` (`0x44BE440`), `MAP::_SET_MINIMAP_ZONE` (`0x44C2C00`) und dem UI-Map-Controller `uiMap` (`0x264F180..0x26510D2`, Audio-Cue `"Hit_1"` @ `0x67894DD`) wurde der globale Pause-Map-Manager in `game_scarlett_master.exe` (`1.0.2.1`) identifiziert:

| Offset / Symbol | Zugriffspfad im Disassembly | Typ & Bedeutung | S16-Verwendung |
|---|---|---|---|
| **Basiszeiger `g_pauseMap`** | `0x14178A960`: `mov rax, [imageBase + 0x74FC260]` | `uintptr_t` (Engine-Singleton) | Nur lesen auf Build `1794606036` unter `__try`/`__except`-SEH + kanonischem Adresscheck (`>= 0x10000 && < 0x7FFFFFFFFFFF`). |
| **`g_pauseMap + 0x490`** | `0xB83FC0`: `mov ecx, [rcx + 0x490]` (gerufen von `0x44EF0A0` / `0x44F1440` `cmp [rbx], 0x9099abe4`) | `uint32_t` (aktiver Map-/UI-State-Hash) | **`S16.4` Karten-Offen-Erkennung:** Sobald der Pause-Map-Zustand aktiv ist, blenden in `luzui` Namensschilder, Partner-Box, Randpfeile & geschlossener Chat sauber aus (`F15`-Log bestätigt exakte State-Hashes im Spiel!). |
| **`g_pauseMap + 0x4BC`** *(+ `0x4B8`, `0x4C0`, `0x4C4`)* | `0x22DDFD0` (`0x23248FB`: `[g_pauseMap + 0x4BC] = hoveredBlipHandle`), verglichen in `0x178A8F3` mit `[blip + 0x140]` und in `0x17C30B0..0x17C3120` auf `!= -1` | `int32_t` (angewähltes/gehovertes Blip-Handle, `-1` / `0` = keins) | **`S16.3` Direkt-Hover auf Partner-Dot & Partner-Wegpunkt-Dot:** Vergleich gegen `partnerBlipHandle` und `partnerWaypointBlipHandle`! |
| **`g_pauseMap + 0x430`** | `0x22DDCC0`: `vmovaps xmm0, [rcx + 0x430]` (Fallback in `0x5DF3CF`, wenn kein Override in `+0x470`) | `float[4]` (`x, y, z, w` Fadenkreuz-/Cursor-Weltkoordinate) | **Radius-Fallback für Dot-Hover & Klick-Plausibilität** (falls Cursor knapp neben Blip-Sprite liegt, z. B. `< zoom-abhängiger Fangradius`). |
| **`g_pauseMap + 0x440`** | `0x22DDCD0`: `vmovaps [rcx + 0x440], xmm0` (gesetzt von `uiMap` `0x2650FD2` / `0x264F752`) | `float[4]` (uiMap-Fokus-/Cursor-Position) | Sekundäre Cursor-Kontrolle / Plausibilitätsabgleich zu `+0x430` in `F15`. |
| **`g_pauseMap + 0x486`** | `0x44EDC40` (`0x44C38B0`): `mov byte [rax + 0x486], bl` | `uint8_t` Flag | Zusätzlicher Pause-Map-Statusindikator für `F15`. |

---

## 3. Wichtige Laufzeit-Architektur: Pause-Menü vs. Skript-Fiber

1. **Skript-Fiber ruht im Pause-Menü:** Sobald GTA VI die Pause-Karte öffnet, wird der Spiel-Skript-Thread in VODKA pausiert (`docs/live-tests.md` `T06`, `netIoThread` erkennt nach `1,5 s` Pause und sendet Heartbeats).
2. **`luzui` (`LuzOverlay`) läuft dagegen durchgehend bei `60+ Hz` (`x0 = 0.0f` Vollbild!):**
   - `LuzLink` startet `luz::ui::start(g_card.get(), 0.f)` — der D2D1-/DirectComposition-Thread läuft also auch bei offenem Pause-Menü flüssig weiter!
   - **Strikte Richtlinie (`richtlinien.md` §3.2):** Im Render-Thread dürfen **niemals** Spiel-Natives (`[0x0AAD44E0]`) aufgerufen werden!
   - **Sichere Lösung für `S16`:**
     - **Passives Auslesen im Render-Thread / `MapUiProbe`:** `MapUiProbe` liest ausschließlich unter SEH (`__try/__except`) & Bereichsgrenzen-Prüfung (ohne `VirtualQuery`! vgl. `OV-26b`) `g_pauseMap` (`0x74FC260` → `+0x490`, `+0x4BC`, `+0x430`, `+0x440`) bei geöffnetem Overlay oder im gedrosselten `10..30 Hz`-Ui-Tick (`0,00 ms` Skriptlast!).
     - **Partner-Position & -Wegpunkt auch während Pause frisch:** Da `netIoThread` / `Ghost` beim Eintreffen von UDP-Paketen (im Pause-Heartbeat-Betrieb) Partner-Standort und Partner-Wegpunkt atomar in den aktuellen `View`-Snapshot spiegeln können (`View`-Publish ohne Natives!), sieht die Pause-Map-Hover-Infokarte in `luzui` selbst bei offenem Pause-Menü die aktuellen Entfernungen!
     - **Klick-Ausführung & Fallback:**
       - Erkennt `MapUiProbe` bei geöffneter Karte (`+0x490`) einen Linksklick (`VK_LBUTTON` Flanke oder Gamepad `A` im Hover-Fenster) auf **Partner-Dot** oder **Partner-Wegpunkt-Dot**, schiebt `Card` atomar ein `Cmd` (*„Wegpunkt auf Partner + Follow“* bzw. *„Partner-Wegpunkt übernehmen“*) in `Bridge` — optional zusammen mit kurzzeitigem `blockGameInput` im Klick-Moment oder sauberem Überschreiben direkt beim Schließen/nächsten aktiven Skript-Tick via `HUD::_SET_NEW_WAYPOINT_AT_COORD` (`p3 = 0`) + sofortiger visuellem Toast-Feedback *„Wegpunkt auf Partner gesetzt (Live-Verfolgung an)“*!
       - **Unbekannter Spiel-Build / Ausfall-Sicherheit:** Liefert `getGameVersion() != 1794606036` oder schlägt die SEH-/Pointer-Prüfung fehl, schaltet `MapUiProbe` automatisch ab (`pauseMapAvailable = false`) — null Abstürze, und **Dual-Waypoints (`S16.1`), verlustfreie Beifahrer-Minimap-Übernahme (`S16.2`), Minimap-Navi-Pille & `F4 → Sitzung`-Knöpfe** funktionieren zu 100 % nativ-basiert weiter!

---

## 4. Kalibrierungs-Checklist (`F15`, einmalig beim ersten In-Game-Lauf)

Vor Scharfschalten des Pause-Map-Klicks auf unbekannten State-Hash:
1. Beim ersten Öffnen von `Esc → Karte` einmalig die gelesenen Werte `mapState (+0x490)`, `hovered (+0x4B8/+0x4BC/+0x4C0)`, `cursorWorld (+0x430 / +0x440)` ratenlimitiert bei Änderung ins `LuzHook.log` / `diag-*.txt` schreiben (`[mapui] diag_probe=1`).
2. Bestätigen: (a) welcher exakte `uint32_t`-Hash in `+0x490` bei geschlossener vs. geöffneter Pause-Karte anliegt (`0x9099abe4` vs. Hash-Tabelle), (b) dass `+0x4BC` exakt das `partnerBlip`-/Marker-Handle meldet, sobald der Pause-Map-Cursor auf den Punkt bewegt wird, und (c) wie `+0x430` vs. `+0x440` den Weltkoordinaten entspricht.
