# Forschung S3.9: Laufzeit-Weltzustand — Engine-IPL-Tabelle & Interior-EntitySets (GTA VI `1.0.2.1`)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` Build `1794606036` (`native_handler.py`).

Dieses Dokument belegt die verifizierten Native-ABIs **und** die internen Engine-Speicherstrukturen für aktive IPLs und Interior-EntitySets in GTA VI `1.0.2.1`. Damit kann der Host in **S3.9** den aktiven Weltzustand direkt und ohne vollständiges IPL-Namen-Raten auslesen und über den reservierten Kanal **`Ev::WorldState = 31`** an den Gast spiegeln (und bei Sitzungsende rückstandsfrei auf den Ausgangszustand des Gasts zurückrollen).

---

## 1. Verifizierte IPL-Natives & 64-Bit-Hash-ABI

| Native | ID (64-Bit) | Handler-RVA | Interne Kette | Disassembly-Befund |
|---|---|---|---|---|
| `STREAMING::IS_IPL_ACTIVE_HASH` | `0xEF42C48328864646` | `0x044698F0` | `0x0243CB70` → `0x023D7400` | Liest **`mov rcx, qword ptr [rax]`** (**64-Bit-Hash!**). Liefert `state != 3`. |
| `STREAMING::REQUEST_IPL_HASH` | `0x85651925A68983A5` | `0x04469F30` | `0x023D7590` → `0x023D72A0(hash, dl=0)` | Liest **`mov rcx, qword ptr [rax]`** (**64-Bit-Hash!**). Setzt Zustand `0` (angefordert/aktiv) in der Engine-IPL-Tabelle. |
| `STREAMING::REMOVE_IPL` | `0x4BFEB469A5C1A308` | `0x04469D40` | `0x023D75C0` → `0x023D72A0(hash, dl=3)` | Liest **`mov rcx, qword ptr [rax]`** (**64-Bit-Hash!**). Setzt Zustand `3` (entfernt/inaktiv). |

> **Wichtige ABI-Warnung:** In `sdk/inc/natives.h` ist `REQUEST_IPL_HASH(Hash p0)` mit 32-Bit-`Hash` deklariert, was 64-Bit-IPL-Hashes abschneiden würde! LuzLink ruft alle drei Natives daher zwingend über `lh::invoke<...>(nativeId, uint64_t(iplHash))` mit voller 64-Bit-Zelle auf.

---

## 2. Interne Engine-IPL-Swiss-Table (`0x023D7400`, Build `1794606036`)

Disassembly-Beleg aus `0x023D7400`:
```asm
023D7402  mov    r9d, dword ptr [rip + 0x7a2051f]  ; [image + 0x9DF7928] = uint32_t numGroups (2er-Potenz)
023D7417  mov    rdx, qword ptr [rip + 0x7a20512]  ; [image + 0x9DF7930] = uint8_t* groups
023D7439  imul   r11, r8, 0x210                    ; Gruppen-Stride = 0x210 Byte
023D7440  vmovdqa xmm1, xmmword ptr [rdx + r11]    ; 16 Swiss-Table-Kontrollbytes (+0x00..+0x0F)
023D745A  add    r11, 0x10                         ; 16 Slots ab +0x10
023D7466  shl    edi, 5                            ; Slot-Stride = 0x20 (32 Byte)
023D7469  cmp    qword ptr [r11 + rdi], rcx        ; slot + 0x00 = uint64_t iplHash
023D74AC  mov    al, byte ptr [r10 + rdx + 0x28]   ; slot + 0x18 = uint8_t state (3 = entfernt, != 3 = aktiv)
```

- **Belegter Slot:** `(ctrl[i] & 0x80) == 0` (`h2` = `iplHash & 0x7F`; leere/gelöschte Slots haben Bit 7 gesetzt).
- **Gültigkeitsprüfung:** `numGroups > 0 && numGroups <= 4096 && (numGroups & (numGroups - 1)) == 0 && groups != nullptr`, jeder Lesezugriff SEH-geschützt + `VirtualQuery`-geprüft und hart an `getGameVersion() == 1794606036` gekoppelt.
- **Zustandswert:** `state != 3` bedeutet „IPL aktiv / angefordert“; `state == 3` bedeutet „IPL explizit entfernt“. So erkennt der Host **alle** dynamischen Story-/Skript-IPL-Änderungen ohne externe Namensliste!

---

## 3. Verifizierte Interior-EntitySet-Natives & `CInteriorProxy`-Pool (`0x03E93AB0`)

| Native | ID (64-Bit) | Handler-RVA | Signatur | Befund |
|---|---|---|---|---|
| `INTERIOR::GET_INTERIOR_FROM_ENTITY` | `0xA89B909E4BE89767` | `0x03E85E00` → `0x007BA550` | `(Entity e) -> int` | Liefert `0` im Freien, sonst gültige `CInteriorProxy`-Handle-ID (`> 0`). |
| `INTERIOR::GET_INTERIOR_AT_COORDS` | `0xA3B96F8F322C9361` | `0x03E85D40` → `0x01B824C0` | `(Vector3 pos) -> int` | Bestimmt die lokale Interior-ID an beliebigen Koordinaten (für den Gast, um Ziel-Interiors über Koordinaten zu adressieren!). |
| `INTERIOR::IS_INTERIOR_ENTITY_SET_ACTIVE` | `0xEDA0A7BDCD7EF35D` | `0x03E93510` → `0x03E93AB0` → `0x01425530` | `(int interior, int setHash) -> BOOL` | Prüft aktives EntitySet direkt im `CInteriorProxy`. |
| `INTERIOR::ACTIVATE_INTERIOR_ENTITY_SET` | `0xEE3128C6E8B2F554` | `0x03E82440` → `0x03EB97B0` | `(int interior, int setHash, int p2, BOOL p3)` | Aktiviert ein EntitySet (`p2 = 0`, `p3 = TRUE` für sofortiges Anwenden). |
| `INTERIOR::DEACTIVATE_INTERIOR_ENTITY_SET` | `0xF85AE000CC47E5D3` | `0x03E93140` → `0x03E94020` | `(int interior, int setHash, BOOL remove)` | Deaktiviert ein EntitySet (`remove = TRUE`). |
| `INTERIOR::_IS_INTERIOR_ENTITY_SET_VALID` | `0x8EF037D92A900E8F` | `0x03E935D0` → `0x03E93940` | `(int interior, int setHash) -> BOOL` | Prüft, ob ein EntitySet-Hash im Interior existiert. |

### Internes `CInteriorProxy`-Layout (`0x03E93AB0` + `0x03E93AF4` + `0x01425530`):
```asm
03E93AC3  mov    rcx, qword ptr [rip + 0x5fc3bfe]  ; [image + 0x9E576C8] = CInteriorProxy-Pool
03E93ACA  mov    eax, edi                          ; interiorId (> 0 laut 0x7CD910)
03E93ACC  shr    eax, 8                            ; slot = interiorId >> 8
03E93ACF  mov    rdx, qword ptr [rcx + 0x28]       ; uint32_t* flagsArray
03E93AD6  andn   r8d, edx, dword ptr [rcx + 0x30]  ; ((~flag) & poolMask) == 0
03E93ADE  shl    edi, 0x18                         ; Generation-Check: ((flag ^ (id << 24)) & 0x7F000000) == 0
03E93AF4  mov    rdx, qword ptr [rcx]              ; uint8_t* poolData
03E93AFC  imul   eax, dword ptr [rcx + 8]          ; offset = slot * poolStride
03E93B03  mov    ecx, dword ptr [rdx + rax + 0xfc] ; uint32_t activeSetCount
03E93B0A  mov    rdx, qword ptr [rdx + rax + 0x100]; uint8_t* activeSets (Element-Stride = 0x18!)
0142553E  cmp    dword ptr [rdx], r8d              ; entry + 0x00 = uint32_t entitySetHash
```

- **Adressierung über Koordinaten statt roher Pool-IDs:** Da `interiorId`-Handles zwischen Host und Gast durch leicht andere Streaming-Reihenfolge variieren können, überträgt LuzLink Interior-EntitySets immer zusammen mit der **Interior-Ankerkoordinate** (`Vec3 anchorPos`), sodass der Gast das Ziel-Interior über `INTERIOR::GET_INTERIOR_AT_COORDS(anchorPos)` (mit Fallback auf eigenes aktuelles Interior bei Distanz `< 15 m`) stabil auflöst.

---

## 4. SDK-Brücke & Hot-Reload-Strategie

- `LuzHook` exportiert zwei neue SEH-geschützte C-Helfer (`getActiveIpls` und `getInteriorEntitySets`), die diese verifizierten Tabellen für Build `1794606036` auslesen.
- `LuzLink.asi` löst beide Exporte dynamisch per `GetProcAddress(GetModuleHandleW(L"LuzHook.dll"), ...)` auf und bringt **identische SEH-geschützte Direkt-Fallbacks** (über `getGameBase()` + `getGameVersion() == 1794606036`) sowie einen **INI-/Katalog-Fallback** für fremde Builds mit — damit funktioniert `Einfg` (Hot-Reload) sofort ohne Spielneustart.
- Zusätzlich prüft der Host optional per `LuzHook::flowRun("", ...)` (ebenfalls dynamisch per `GetProcAddress`) einen kompakten 64-Bit-Story-Flow-Digest, der in `Ev::WorldState` mitreist, damit S3.9 den Gast schon vor S8.1 sichtbar warnen kann, falls beide an unterschiedlichen Story-Ständen stehen.
