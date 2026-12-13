# GTA VI `1.0.2.1` (`1794606036`) — YSC-Bestätigte Natives, Fixes & RAGE-9 VM-Funde

**Erzeugt:** `2026-12-13` im Rahmen von S15 Phase 1 (Nur-Lese-Analyse von `game_scarlett_master.exe`, `script.rpf` und `pack\story000\story000_script.rpf`).  
**Rohdaten-Vollabzug (alle `6.797` aus den `746` `.ysc`-Skripten bestätigten Natives):** [`ysc-confirmed-natives-1.0.2.1.json`](ysc-confirmed-natives-1.0.2.1.json).

---

## 1. RAGE-9 `.ysc` (v89 / `0x59`) & `RPF9`-Entschlüsselungsspezifikation

### 1.1 `RPF9` `RSC8` `.ysc`-Extraktion (`746 / 746` Skripte)
- Resource-Row (`col 0xba180afb232d1b4b`, `5 × u32`): `foff = base_off + (d3 << 4)`, `csz = d2 << 4`.
- Die ersten `16` Bytes ab `foff` sind der genullte `RSC8`-Header; der **TFIT2-CTR (`mode=0x11`, strided `head`/`s_enc`/`s_skip`/`tail`)**-verschlüsselte Multi-Chunk-zlib-Stream beginnt bei **`foff + 16`** (`byte_off = 0`).
- Jeder zlib-Chunk (`0x78 ..`) wird auf 16-Byte-Grenzen vorangetrieben: `pos = (pos + consumed + 15) & ~15`.

### 1.2 RAGE-9 VM Bytecode- & Operand-Verschlüsselung (`0x03DE2550..0x03DE9717`)
Direkt aus dem VM-Interpreter in `game_scarlett_master.exe` (`0x03DE257D..0x03DE2612`):
- **Opcode-Entschlüsselung (2 Byte):** `op = (u16_raw * 0x3315) & 0xFFFF` (`512` Opcodes `0..511`, Sprungtabelle `@ 0x06553900`, `472` eindeutige Handler).
- **Operand-Entschlüsselung (bis zu 8 Byte nach dem 2-Byte-Opcode):**
  - `mul_w = 0x006D` (`0x0615957C`), `xor_k = 85 94 A7 B6 C1 D0 E3 F2` (`0x06178EE0`).
  - `arg[i] = ((raw[i] ^ xor_k[i]) * 0x6D) & 0xFF` (Umkehrung zum Suchen: `enc[i] = ((val[i] * 0xE5) & 0xFF) ^ xor_k[i]`).
- **Wichtige Opcodes:**
  - `op 46 / 47`: `PUSH_U32` (`4`-Byte-Literal; häufig Case-Sensitive JOAAT32!)
  - `op 52` (`raw 0xDC64`): `LDSTR` / Konstanten-Objekt aus `[prog + 0xF0]` (`0x03DE76A7`)
  - `op 131` (`raw 0xAB37`): `ENTER` (`hi_nibble = params`, `lo_nibble = locals`, `0x03DE5929`)
  - `op 133` (`0x03DE57F7`): `CALL_EXT (u8 importIdx, u32 codeOff)` über `[prog + 0x148]`
  - `op 134` (`0x03DE5984`): `CALL_EXT16 (u8 importIdx, u16 codeOff)`
  - **`op 139` (`raw 0xCD1F`, `0x03DE7411`): `CALL_NATIVE (u32 handlerRva, u8 argc, u8 retc)`** — addiert `ImageBase` aus `0x098C1810` (berechnet in `0x01C18379` als `0x01D109B0 - (ror32(prog[+0x24], 12) ^ prog[+0x10])`) und springt direkt in den Native-Handler!
  - `op 158` (`0x03DE58D7`): `SWITCH` über Sprungtabelle in `[prog + 0xF0]`.
- **`.ysc`-Header-Offsets:** `+0x10` `u32 progHash`, `+0x28/+0x30` TypeRecords (`0x88` B), `+0xE8` `code_ptr`, `+0xF0` `data_ptr`, `+0xF8` `u32 code_sz, u32 data_sz`, `+0x144/+0x148` Imports (`24` B).

---

## 2. Gesamtergebnis des 746-Skripte-Native-Audits (`ysc-confirmed-natives-1.0.2.1.json`)

- **Gescannte `.ysc`-Programme:** `746` (`745` aus `story000_script.rpf` + `1` aus `script.rpf`).
- **Eindeutige per `op 139` aufgerufene Native-RVAs:** **`6.797`** (von `6.829` Einträgen in `dev/luzhook/data/natives-1794606036.json`).
- **Abweichungen bei `argc` / `retc` gegenüber `natives-1794606036.json`:** **`0`** (alle `6.797` RVAs stimmen zu 100 % mit der VM-Zellenanzahl überein; `0` mehrdeutige Signaturen!).
- **Davon bisher als `unnamed` / `guide` / `guide-order-conflict` / `inferred` markiert, jetzt aber durch YSC-Aufrufe bestätigt:** `4.542` `unnamed`, `550` `guide`, `53` `guide-order-conflict`, `251` `inferred-*`, `147` `scout-high`, `32` `vi-natives`.

---

## 3. Neu identifizierte / binär + YSC-verifizierte Natives & KRITISCHE FIXES

### 3.1 Kritische Fallen & Signatur-Fixes (sofort für `LuzHook` & `LuzLink` beachten!)
| Native | ID / RVA | Kritischer Befund / Fix |
|---|---|---|
| **`WEAPON::SET_AMMO_IN_CLIP`** | `0x29A34B68232D56CB` / `0x04A8E1C0` → `0x04AA3F60` (`YSC 4->1, x41`) | **SIGNATUR-FALLE (GEFIXT)!** Nimmt **`(Entity ped, const Guid* weaponGuid16B, int ammo)`** (`4` VM-Zellen: 2× Entity + 1× Pointer + 1× Int) — **NICHT** `Hash weaponHash`! Ein Hash statt Pointer crasht unter Spinlock `[0x0AAD44E0]`! In `natives-1794606036.json` & `plugin/game.cpp:1249` gefixt. |
| **`WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT`** | `0xA71ADD9A96D61DDE` / `0x04A853E0` → `0x01079670` (`YSC 5->1, x112`) | **SIGNATUR-FALLE (GEFIXT)!** In `natives-1794606036.json` war `p1` als 32-Bit-`int` getypt — real ist **`p1` (`[rax+0x10]`) der 64-Bit-Pointer `Any outGuid16B`** und `p2` (`[rax+0x18]`) der `int attachPoint`! 32-Bit-Truncation hätte unter `[0x0AAD44E0]` gecrasht; in `natives-1794606036.json` auf `["entity","any","int","bool"]` gefixt! |
| **`INVENTORY::_INVENTORY_GET_FULL_INVENTORY_ITEM_DATA`** | `0x4FC0409EFDA5E4E0` / `0x03E8A5D0` (`YSC 2->1, x91`) | **GC-FALLE (VERBOTEN aus C++!)** Schreibt GC-Dirty-Card-Bits (`young_space`/`old_space`). Aus C++ stattdessen `INVENTORY_GET_INVENTORY_ITEM` + `_INVENTORY_GET_INVENTORY_ITEM_CHILD` nutzen! |
| **`LuzHook::setStoryCash()`** (`cash.cpp`) | Engine `0x00B7C940..0x00B7CE4C` | **SPLIT-BUG:** `setStoryCash()` summiert `pocket` (`0x7B78A969`) + `bank_checking` (`0x33D93B8C`) und zieht bei `amount < bank_checking` ungewollt vom Bankkonto ab. Fix: O(1)-Split über `INVENTORY_GET_GUID_FROM_ITEMID` + `[0x0A922BD8]` / `0x05416470`. |

### 3.2 Neu bestätigte & disassemblierte `fwui` / `UIAPPS` / `MOBILE`-Natives
Alle folgenden Natives wurden sowohl im x64-Disassembly (`[0x0AAD44E0]`-Spinlock geprüft) als auch in den echten Phone-`.ysc`-Skripten (`0x17CA1D94`, `0x08D17348`) verifiziert:

| Name / Funktionsrolle | ID | RVA | YSC `(a->r)` & Aufrufe | C++-Ziel / Sicherheit |
|---|---|---|---|---|
| `PED::IS_PED_RUNNING_MOBILE_PHONE_TASK` | `0x7D0DA88AD501AD08` | `0x04BD18B0` | `3->1` (`x526`) | Null-sicher (Plain POD) |
| `MOBILE::_IS_PED_MOBILE_PHONE_ACTIVE` | `0x7030AF245D52AA90` | `0x04C18200` | `2->1` (`x20`) | Null-sicher (von `UiHomeScreenApp` genutzt!) |
| `MOBILE::_GET_MOBILE_PHONE_STATE_FOR_PED` | `0xA0567FFC02A30D36` | `0x04C135F0` | `2->1` (`x267`) | Liest `int32 [CPlayerPhoneComponent + 0x70]`, null-sicher |
| `MOBILE::_GET_PLAYER_MOBILE_PHONE_MODE` | `0xEE08AEB317290C94` | `0x04C13B90` | `2->1` (`x1`) | Liest `int32 [CPlayerPhoneComponent + 0x90]`, null-sicher |
| `MOBILE::_SET_MOBILE_PHONE_STATE_FOR_PED` | `0xC0E4642E65478112` | `0x04C16E80` | `3->0` | Schreibt Phone-State |
| `MOBILE::_0x540105F37D54FE21` *(Phone-Control in `UiHomeScreenApp`)* | `0x540105F37D54FE21` | `0x04C128E0` | `3->0` (`x75`) | → `0x04C221A0(ped, ptr)` direkt neben `_IS_PED_MOBILE_PHONE_ACTIVE` |
| `UIAPPS::_CLOSE_ALL_UIAPPS` | `0xDCF3A5ED52848F08` | `0x044BC860` | `0->1` (`x2`) | `g_uiAppManager` (`0x09E24998`), null-sicher |
| `UIEVENTS::EVENTS_UI_IS_PENDING` | `0x9C0D08DD9812A586` | `0x044CC5C0` | `1->1` (`x3`) | `g_uiEventQueue` (`0x09E249A8`), Plain-Read |
| `UIEVENTS::EVENTS_UI_PEEK_MESSAGE` | `0x0D8086C86FDC8EFC` | `0x044CCBA0` | `2->1` (`x4`) | `g_uiEventQueue` (`0x09E249A8`), Plain-Read |
| `UIEVENTS::EVENTS_UI_POP_MESSAGE` | `0x0B7137C67175DC96` | `0x044CCC00` | `1->0` (`x6`) | `g_uiEventQueue` (`0x09E249A8`) |
| `UIAPPS::VI_REGISTER_UI_BINDING_ROOT` | `0xA6F162820AC173A1` | `0x044CCEE0` | `2->0` (`x103`) | → `0x059D4340` → **`g_uiBindingRoots` (`0x09E24948`)** (nimmt GC-Objekt!) |
| `UIAPPS::_0x471E04DBEAF88D46` *(neu: `VI_BIND_UI_FIELD`)* | `0x471E04DBEAF88D46` | `0x044CD080` | `3->0` (`x3918`) | → `0x0133BC10(fieldHash, &gcObj, &field)` (GC-Barriere!) |
| `UIAPPS::VI_NOTIFY_SCRIPT_FIELD_CHANGED` | `0x635B9DBEC306DF1D` | `0x044CC9A0` | `1->0` (`x5532`) | → `0x01517F10(fieldPtr)` (`INotifyPropertyChanged`) |
| `UIAPPS::_SUBMIT_KEYED_SCRIPT_FIELD_REFERENCE` | `0x329EE9EE5730DA8C` | `0x044CC950` | `2->0` (`x1175`) | → `0x044D1200(keyHash, fieldPtr)` |
| `UIAPPS::_0x5AF1636DA00F3260` *(GC-Binding-Check)* | `0x5AF1636DA00F3260` | `0x044CD140` | `1->1` (`x230`) | GC-Barriere (nicht roh aus C++!) |
| `UIAPPS::_0x74EC2C525D399F5C` *(Unregister UI Binding Root)* | `0x74EC2C525D399F5C` | `0x044CE460` | `1->0` (`x167`) | GC-Barriere (nicht roh aus C++!) |
| `UIAPPS::_0x0621945AFE1CE937` *(Check UI Binding/Type Key)* | `0x0621945AFE1CE937` | `0x044CC510` | `1->1` (`x248`) | → `0x044D15C0(hash)`, null-sicher |
| `UIAPPS::_0x6798EC4CB000A1CB` (`_REGISTER_PAGE_CALLBACK`) | `0x6798EC4CB000A1CB` | `0x044CCF90` | `2->0` (`x25`) | → `0x05BEFFC0` (`g_uiAppManager`) |
| `UIAPPS::_0x89ED4E3CEB6ADDBD` (`_UIAPP_GET_HANDLE_BY_HASH`) | `0x89ED4E3CEB6ADDBD` | `0x044CD3B0` | `1->1` (`x76`) | `g_uiAppManager` |

### 3.3 100 % `[0x0AAD44E0]`-sichere `INVENTORY`-, `WEAPON`- & `ITEMDATABASE`-Natives
| Name | ID | RVA | YSC `(a->r)` | Zweck / Hinweis |
|---|---|---|---|---|
| `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` | `0x5C09919CEC2DCB5D` | `0x03E8A2D0` | `2->1` (`x292`) | Inventar-ID des Peds |
| `INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID` | `0xE7A37576779202C1` | `0x03E8A200` | `5->1` (`x1`) | → `0x00C16380`; trennt `bank_checking` (`0x33D93B8C`) & `pocket` (`0x7B78A969`) exakt! |
| `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID` | `0xFDC7DDEE3681F2DC` | `0x03E8A760` | `3->1` (`x1`) | → `0x05416470`; O(1) `int64 [entry + 0x18]` |
| `INVENTORY::INVENTORY_GET_INVENTORY_ITEM` | `0x3B546F7668FF1710` | `0x03E8A4B0` | `4->1` (`x21`) | Plain POD (`+0x38` = `childCount`) |
| **`INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD`** | **`0xD4C7C4BB3265B7A0`** | **`0x03E8A3F0`** | **`4->1` (`x2`)** | **→ `0x03EA7FC0`; 100 % Plain POD (64 B, `childItemId` @ `+0x10`)! Liest Aufsätze auch bei geholsterten Waffen!** |
| `INVENTORY::INVENTORY_GET_CHILDREN_IN_SLOT_COUNT` | `0x60C53ABAFCC11B47` | `0x03E8A0D0` | `3->1` (`x8`) | → `0x03EA83F0`; Plain POD |
| `WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT` | `0xA71ADD9A96D61DDE` | `0x04A853E0` | `5->1` (`x112`) | 18 Attach-Points (`0..17`), null-sicher |
| `WEAPON::_GET_CURRENT_PED_WEAPON_GUID` | `0xC498B5E24B6DE1D7` | `0x04A828E0` | `3->1` | GUID der aktiven Waffe |
| `WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID` | `0xDCE05283B904C370` | `0x04A87CC0` | `3->1` | Weapon-Hash zur GUID |
| `WEAPON::_REMOVE_WEAPON_FROM_PED_BY_GUID` | `0x6E7EEB7AAE3C48EA` | `0x04A8D3D0` | `4->1` (`x50`) | Atomares Entfernen beim Sender |
| `WEAPON::_GET_AMMO_IN_PED_WEAPON_FROM_GUID` | `0xDE0AE69BB7DC0EC5` | `0x04A81C40` | `3->1` (`x25`) | Gesamtmunition zur GUID |
| `WEAPON::_GET_AMMO_IN_CLIP_BY_INVENTORY_UID` | `0x767F0AE99870FF7A` | `0x04A81CC0` | `4->1` (`x11`) | Magazinstand zur GUID |
| `WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON` | `0xCD94608B80152C74` | `0x04A84FB0` | `3->1` (`x307`) | Munitionstyp-Hash |
| `WEAPON::GET_PED_AMMO_BY_TYPE` | `0xAA86B93EC62DDFCE` | `0x04A84F50` | `3->1` (`x357`) | Munitionsvorrat |
| `WEAPON::SET_PED_AMMO_BY_TYPE` | `0xEE189281A02E1E0F` | `0x04A90910` | `5->0` (`x412`) | Munition setzen (`reason = 0xE4DF46D5u`) |
| `WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX` | `0x650F4A03C4C6F56C` | `0x04A82850` | `3->2` (`x116`) | Weapon-Entity für Aufsatz-Sync |
| `WEAPON::_GET_CURRENT_WEAPON_OBJECT_COMPONENTS` | `0x27977681D72C2E0B` | `0x04A82B50` | `3->1` (`x1`) | Bewährt in S7 (`shops.cpp`) |
| `WEAPON::_ADD_WEAPON_OBJECT_COMPONENTS` | `0x7EB4D8252084C7E1` | `0x04A7E7C0` | `3->1` (`x1`) | Bewährt in S7 (`shops.cpp`) |
| `ITEMDATABASE::_ITEMDATABASE_GET_COMPONENT_ITEM` | `0x8DF3D1BE78AF0965` | `0x03E8D880` | `3->1` (`x5`) | Plain POD |

---

## 4. Engine-Globals & VM-Einstiegspunkte (`1.0.2.1`)

| Symbol / Funktion | Adresse (`game+RVA`) | Bedeutung |
|---|---|---|
| **`g_uiBindingRoots`** | `0x09E24948` | Globale C++-Hashmap (`0x059D44B0`): `joaat_cs("UiHomeScreenApp")` (`0x5AF9E133`), `joaat_cs("UiPaymentApp")` (`0xAFA5C049`), `joaat_cs("UiCellphoneApplicationBase")` (`0xDBC891B6`), `joaat_cs("UiTextureDisplayOnly")` (`0xBD2DBF14`) → Live `ScriptDataSource` + GC-Objekt! |
| `g_dataBindingMgr` | `0x09E24970` | `DATABINDING`-Container-Manager |
| `g_uiAppManager` | `0x09E24998` | `UIAPPS`-Manager (`_CLOSE_ALL_UIAPPS`, `_REGISTER_PAGE_CALLBACK`) |
| `g_uiEventQueue` | `0x09E249A8` | `UIEVENTS`-Queue (`EVENTS_UI_PEEK_MESSAGE` / `POP_MESSAGE`) |
| Cash-Inventory-Pool | `0x0A922BD8` | O(1)-Lookup über `0x05416470` (ersetzt Multi-GB-RAM-Scan in `cash.cpp`) |
| Cash-Slot-Group-Resolver | `0x03338D40` (`[0xABB75A0]`) | Löst Slot-Gruppen in `bank_checking` / `pocket` auf |
| HUD-Cash-Toast-Emitter | `0x033283B0` / `0x033262B0` | Sendet native HUD-Toasts für `0x3EB4E114` (`"buckme"`) & `0xA20ABAC2` (`"pocket"`) |
| `shared` (`0x08D17348`) Currency-VM-Methoden | `code+0x96E2D8` (`3`p), `code+0x96EEAB` (`10`p), `code+0x43FAC7`, `code+0x43E7C9` (`2`p) | Rockstars eigene `BuckMe`-Methoden zum Lesen/Gutschreiben von `bank_checking` (`0x33D93B8C`) & `pocket` (`0x7B78A969`) |
