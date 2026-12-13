# Forschung S10.1 / S10.3 / S10.5: Blips, Wegpunkt und Namen (GTA VI `1.0.2.1`)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (PE-Zeitstempel `1794606036`, Xbox Series `1.0.2.1` unter VODKA).
Alle Handler offline mit `python -I ..\luzhook\tools\native_handler.py` disassembliert und mit
[native-quellen.md](native-quellen.md) sowie den öffentlichen VISE-Notizen zu Blips und GPS-Route abgeglichen.
**Nichts in diesem Dokument ist im laufenden Spiel bestätigt, wenn es nicht ausdrücklich so dasteht.**

---

## 1. Blips

| Native | Hash | Handler / Callee | Verifizierte ABI & Verhalten |
|---|---|---|---|
| `MAP::BLIP_ADD_FOR_COORDS` | `0x09692FFDAAB262AC` | `0x044BBFE0` → `0x044F8F20` | `(Hash style, Vector3) -> int`; Style `1` wird gezeichnet |
| `MAP::BLIP_ADD_FOR_ENTITY` | `0x2591839EDC08B3D0` | `0x044BC040` → `0x044F8DE0` | `(Hash style, Entity, Hash, int, Vector3, BOOL) -> int`; Argument-Zellen `+0x00`, `+0x08` (16 B Entity), `+0x18`, `+0x20`, `+0x28`, `+0x38`. Liefert `0`, wenn das Entity nicht auflösbar ist. |
| `HUD::SET_BLIP_COORDS` | `0x1DC2B631B0098B0A` | `0x044C28C0` → `0x044EF2D0` | `(int, Vector3) -> BOOL`, null-sicher |
| `HUD::DOES_BLIP_EXIST` | `0xBF7F4C4E327D05E8` | — | `(int) -> BOOL` |
| `HUD::REMOVE_BLIP` | `0xB8555AB50D3C3625` | `0x044C2080` → `0x05E53300` | **Zeiger-ABI:** `Arg 0` zeigt auf eine Handle-Zelle (`uint64_t cell = handle; REMOVE_BLIP(&cell)`) |
| `MAP::BLIP_ADD_MODIFIER` | `0x40E921D099D2C9B5` | → `0x044F8BA0` | `(int, Hash)`, null-sicher |
| `MAP::_BLIP_SET_STYLE` | `0x67B53D6E12269B48` | `0x044BC630` → `0x05AAC6F0` | `(int, Hash) -> BOOL`, null-sicher |
| `HUD::SET_BLIP_SCALE` | `0x84D05DA82C78BBE9` | `0x044BCE30` → `0x044F7DB0` | `(int, float) -> BOOL`, null-sicher (`corroborated`) |
| `HUD::SET_BLIP_SPRITE` | `0xF812ADA38B08B2CD` | `0x044C29C0` → `0x00C1BA00` → `0x013017A0` | `(int, Hash, BOOL)`, null-sicher (`corroborated`), **Achtung:** `0x013017A0` überschreibt `[rsi+0x20]` bei unbekanntem Hash mit `nullptr` → nur mit verifiziertem Sprite-Hash aufrufen (`[comms] blip_sprite=`)! |
| `_BLIP_OVERRIDE_COLOUR` | `0xB8122E322D15FD34` | `0x044BC410` → `0x044F8A80` → `0x29E9CB0` | `(int blip, BOOL an, int farbe)`; speichert `(farbe << 32) \| 1`. Die Farbe ist ein Farbnamen-Hash. |

**Styles (`OV-25`, 2026-12-13 korrigiert):** `0x1857A152` (`blip_style_objective`) wird in `[0x999AA00]` aufgelöst und sichtbar gezeichnet. Style **`1u`** erzeugt zwar per `BLIP_ADD_FOR_COORDS` ein Handle, schlägt aber im asynchronen Style-Lookup `0x02A57640 → 0x13CAC80([0x999AA00], 1u)` mit `nullptr` fehl (Blip bleibt unsichtbar!). Daher nutzt `comms.cpp` jetzt durchgängig `kPartnerStyle = 0x1857A152u` + `_BLIP_SET_STYLE` + `SET_BLIP_SCALE`.
`0xFAAB68A9`, `0x19365607`, `0xC07FFF62`, `0x318C617C`, `0x9A7FB0BF`, `0x48C76438` liefern ein Handle, zeichnen aber nichts.

**Farbnamen** (als Zeichenketten in der EXE): `COLOR_BLUE` `0x20D8288E`, `COLOR_ORANGE` `0x142600A0`,
`COLOR_RED` `0x333FC632`, `COLOR_PERSONAL` `0x5C0394D0`, `COLOR_OBJECTIVE` `0x0490DEB3`.
Ob `_BLIP_OVERRIDE_COLOUR` den Punkt sichtbar umfärbt, ist **unbestätigt** (Spieltest; Einstellung abschaltbar).

`BLIP_ADD_FOR_ENTITY` hat nach den VISE-Notizen noch niemand im Spiel aufgerufen. Deshalb: liefert es `0`
(oder ist das Handle kurz darauf weg), fällt LuzLink für diese Verbindung auf den Koordinaten-Blip mit
`SET_BLIP_COORDS` zurück.

## 2. Name auf dem Blip & Buddy-Stil (Nachtrag 2026-12-13 mit `GxtTextHook`)

| Native | Befund |
|---|---|
| `0x6D506409F43F5177` (`_BLIP_SET_TEXT`) | erwartet ein **verwaltetes RAGE-String-Objekt** (`[ptr+0x18]`, danach vtable-Aufruf), keinen C-String → **nicht aufrufen** (Absturzgefahr) |
| **`0xDDBB343E2839E45E` (`_UNNAMED::_SET_BLIP_LABEL_KEY`)** | **Verifiziert (`044BC690` → `020F47F0` → `0C1B770`):** null-sicher, nimmt `(int blip, int gxtHash)`. Zusammen mit dem neuen **`GxtTextHook`** (`0x015047C0` + `0x0375D280` in `LuzHook.dll` & `LuzLink.asi`) lösen die synthetischen Hashes `0x7A4C0010` (Partnername, z. B. `"Jason (fakepeer)"`) und `0x7A4C0011` (`"Wegpunkt · Jason"`) sauber auf — damit verschwindet das frühere `"Objective"`-Label! |
| `0xE43D4BA6F6C22A5C` (`SET_BLIP_NAME_TO_PLAYER_NAME`) | Spielerindex; nur Spieler `0` existiert |
| `0x2DC925CBECF754D5` | liest nur das Blip-Argument |

**Buddy-/Spieler-Stil (`[base + 0x999AA00]`):** Über die aus `0x013CAC80` verifizierte binäre Suche im sortierten 40-Byte-Style-Array (`count = *(uint16_t*)(base + 0x999AA08)`) prüft `plugin/comms.cpp` zur Laufzeit gefahrlos zuerst **`0x811F9939` (`blip_style_buddy`, aus `0x27FE46E`)**, `blip_style_mp_player`, `blip_style_player`, `blip_style_friendly` und fällt nur bei Nicht-Existenz auf `0x1857A152` (`blip_style_objective`) zurück. Zusätzlich wird `MAP::BLIP_ADD_MODIFIER` (`0x40E921D099D2C9B5`) neben `MAP::_BLIP_OVERRIDE_COLOUR` gesetzt.

Ein Native für die Blickrichtung eines Blips wurde nicht gefunden. Den Richtungspfeil zeichnet deshalb das
Partner-HUD (Peilung relativ zur Kamera).

## 3. Karten-Wegpunkt (S10.3)

| Native | Hash | Handler | Verifizierte ABI & Verhalten |
|---|---|---|---|
| `HUD::IS_WAYPOINT_ACTIVE` | `0x3954A11BDFD4E440` | `0x044C0DE0` | `() -> BOOL` |
| `MAP::_GET_WAYPOINT_COORDS` | `0x3C0878C4D64CF2F8` | `0x044BE440` | `() -> Vector3` |
| `HUD::SET_WAYPOINT_OFF` | `0xFDF2CBC60573BE17` | `0x044C4050` | `()` |
| `_SET_NEW_WAYPOINT_AT_COORD` | `0x43D5F41AED047FF0` | `0x044C3730` → `0x044EDDA0` | vier Zellen `(float x, float y, float z, int p3)`, `p3 = 0` |

`IS_WAYPOINT_ACTIVE` + `_GET_WAYPOINT_COORDS` sind im Spiel bewährt (LuzMenu, Teleport zum Wegpunkt).
`_SET_NEW_WAYPOINT_AT_COORD` ist offline geprüft, im Spiel noch nicht.
