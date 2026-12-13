# S2.6 Forschung: GTA VI Outfit-, Kit- und Oberflächen-Natives (Build 1.0.2.1)

Stand 2026-12-13. Alle Befunde wurden offline direkt gegen `game_scarlett_master.exe` (PE-Zeitstempel `1794606036`) mit
`dev/luzhook/tools/native_handler.py` verifiziert.

## 1. Kern-Erkenntnis: kein GTA-V-Drawable-System, sondern Kit-Arrays & Outfit-Collections

GTA VI hat weder `GET/SET_PED_COMPONENT_VARIATION` noch `GET/SET_PED_PROP_INDEX`. Stattdessen verwaltet die Engine das
komplette Aussehen (Kleidung, Frisur, Tattoos, Schmuck, Brille) über **Outfit-Kits** und temporäre
**Outfit-Collections**.

Die Disassemblierung der Handler zeigt, dass für das Lesen und Anwenden **keine riskanten `*_ASYNC`-Task-Tokens**
(wie `VI_REQUEST_PED_OUTFIT_ASYNC`) und **keine fest einkodierten Spiel-RVAs** nötig sind:

### Lesen aller ausgerüsteten Kits am Ped
- **`MISC::_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED(Entity ped)`** (`0x21657BA953693A3B`, Handler `0x03E85540` → `0x03EB21E0`, 84 Skript-Call-Sites):
  - Löst `CPed` → `+0x9C` → Appearance-Komponente (`0x50A16E0`) auf, liest Anzahl `[comp+0x160]`, allokiert ein
    RAGE-VI-Managed-Value-Array (Typ-Hash `0x6DDABCF4A2420781`, `0x00AEB590`) und kopiert jeden Eintrag via
    `0x19F1710` + `0x00E5EEE0` als **16-Byte-Struktur** `{u32 kit, u32 variant, u32 flags, u32 extra}` hinein.
  - **Verifiziertes Managed-Array-Layout (`0x00AEB590` / `0x00E5EEE0`):**
    - `+0x08` (`uint32_t`): Elementanzahl `count`
    - `+0x10` (`uint32_t`): Elementgröße `stride` (`16` Bytes)
    - `+0x14` (`uint8_t`): Flags (Bit 0 = `0` → Inline-Value-Array, Bit 0 = `1` → 8-Byte-Referenzen)
    - `+0x28`: Beginn der Inline-Elemente (`arr + 0x28 + i * stride`)
  - Auf demselben Skript-Fiber-Tick unmittelbar nach `nativeCall()` (vor `scriptWait()`, also vor jedem GC-Lauf) unter
    SEH-Schutz gelesen in **`LuzHook::getPedOutfitKits`** (`dev/luzhook/src/outfit.cpp`).

### Anwenden beliebiger Outfits & Kit-Listen direkt auf einen Ped
Keiner der Collection-Write-Natives erwartet einen Managed-Pointer — alle nehmen reine Skalar-/64-Bit-Wertzellen:

| Native | ID | Handler | Verifizierte Parameter-ABI |
|---|---|---|---|
| `PLAYER::_REQUEST_OUTFIT_COLLECTION` | `0xF3C87E2F9F2FF6B1` | `0x03E8F4A0` | `() -> int col` (`(int16_t)col == -1` ungültig) |
| `MISC::_INSERT_OUTFIT_COLLECTION_ITEM` | `0x702229C7017811F7` | `0x03E82810` → `0x03EB9560` → `0x01D8E120` | `(int col, uint64_t packed)` mit `low32 = kitHash`, `high32 = variantHash` (validiert via `0x00065FB0` + `0x03E47940`; Kit-Bundles über `0x03E479A0` rekursiv aufgelöst) |
| `MISC::_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` | `0x445E49C55E96BD9E` | `0x03E84630` → `0x03EB3960` → `0x02772770` | `(int col, uint64_t baseOutfitPacked, Entity ped, int flags)` — `low32(baseOutfitPacked)` optionaler Basis-Outfit-Hash (`0` = nur Collection-Items), wendet direkt auf `CPed` an |
| `_UNNAMED::_RELEASE_OUTFIT_COLLECTION` | `0x8D7FC24751107432` | `0x03E8EE50` | `(int col) -> void` (immer freigeben!) |
| `MISC::_REQUEST_OUTFIT_PRELOAD` | `0xF2713A2FA9ED06EC` | `0x03E8F780` | `(int outfitHash)` — Preload vor Apply |
| `PED::_SET_PRESET_OUTFIT_FOR_PED` | `0x047A20AA90AD25A6` | `0x04BDB2C0` → `0x02964D80` | `(Entity ped, int outfitHash) -> bool` — schreibt `[obj+0x314]` nach Validierung (`0x014739B0`); skalarer Fallback |
| `PED::_GET_EQUIPPED_OUTFIT_FOR_PED` | `0xC876053467457493` | `0x03E855A0` → `0x03EB2130` | `(Entity ped) -> int outfitHash` |
| `ENTITY::_GET_ENTITY_APPEARANCE_HASH` | `0x191D55E268D66BAE` | `0x03C09A00` | `(Entity ped) -> int` |
| `PERSCHAR::_GET_ACTIVE_PERSCHAR_OUTFIT_HASH` | `0x191BF9A5317725A0` | `0x03E848E0` | `(Hash perschar, BOOL stored) -> int` — **nur lesend** als Diagnose-/Fallback-Wert genutzt |

Kapselung als **`LuzHook::applyPedOutfitKits`** (`dev/luzhook/src/outfit.cpp`), mit identischem Fallback in
`dev/luzlink/plugin/appearance.cpp`, falls `LuzLink.asi` per `Einfg` neu geladen wird, bevor `LuzHook.dll` neu gestartet wurde.

## 2. Verifizierte Oberflächen-Natives (Dreck, Nässe, Schweiß, Blut)

Alle Werte wurden im Disassembly auf Komponenten-Offsets und Wertebereiche geprüft:

| Bereich | Getter | Setter / Clear | Verifiziertes Verhalten & Bereich |
|---|---|---|---|
| **Dreck** | `PED::_GET_PED_DIRT_LEVEL` (`0xE9FD50E9639E69CC`) | `PED::_SET_OUTFIT_DIRT_LEVEL` (`0x93CA7214A2F6FBF2`), `PED::CLEAR_PED_ENV_DIRT` (`0x597BAD5A9A7A26AA`) | Setter klemmt hart auf **`[0.0, 1.0]`** (`[0x5FC6ED8] = 1.0f`) und schreibt `[damageComp+0x97C]` |
| **Nässe** | `PED::_GET_PED_WETNESS_LEVEL` (`0x0D0B08D30A857C71`, `[+0x3A4]`), `PED::_GET_PED_WETNESS_AMOUNT` (`0x4C68AA237855126A`, `max([+0x3A0], [+0x3AC])`) | `PED::_SET_PED_WETNESS_AMOUNT` (`0x8F175D3406300A44`), `PED::_SET_OUTFIT_WETNESS_LEVEL` (`0xF035151831499B64`, `[+0x3A8]`), `PED::_SET_PED_HAIR_WETNESS` (`0x10128FD6A87EE4A5`), `PED::SET_PED_WETNESS_HEIGHT` (`0x2DA8E55FBB349BB8`), `PED::SET_PED_WETNESS_ENABLED_THIS_FRAME` (`0xF84ACFE64AB7A1B6`), `PED::CLEAR_PED_WETNESS` (`0x255BC181638DF889`) | `_SET_PED_WETNESS_AMOUNT` setzt alle drei Felder `[+0x3A0]`, `[+0x3A4]`, `[+0x3AC]` und klemmt auf **`[0.0, 1.0]`**; `SET_PED_WETNESS_ENABLED_THIS_FRAME` muss bei Nässe pro Frame gerufen werden |
| **Schweiß** | `PED::_GET_PED_SWEAT` (`0x3EBFABE9D5A7677E`, `[wetComp+0x374]`) | `PED::SET_PED_SWEAT` (`0xA69C82E0D84FBFA0`), `PED::_CLEAR_PED_SWEAT` (`0xEBD9415696ACCF5C`) | Lesen/Schreiben desselben Floats `[wetComp+0x374]` (setzt Override-Flag `[+0x368]=1`); negativer Wert bricht Override ab |
| **Blut / Sauberkeit** | `PED::_GET_PED_DAMAGE_CLEANLINESS` (`0x0174F4B57710012A`, `[vitals+0x4DC]`) | `PED::_SET_PED_DAMAGE_CLEANLINESS` (`0xFE57F85A8AD78DFE`), `PED::APPLY_PED_BLOOD_DAMAGE_BY_ZONE` (`0x4D5D9DF525455468`), `PED::CLEAR_PED_BLOOD_DAMAGE` (`0x5A5BA7E8701DD98A`) | `_SET_PED_DAMAGE_CLEANLINESS` prüft streng `cmp esi, 3; ja` → nur **`0..3`** gültig; `APPLY_PED_BLOOD_DAMAGE_BY_ZONE` wirkt auf dieselbe Damage-Komponente (`0x4F12500`) wie Dreck und Haar-Nässe |

## 3. Bewusst gemiedene Fallen

- **`VI_REQUEST_PED_OUTFIT_ASYNC` (`0x0D705C30D6E46F42`):** Async-Task-Native mit programmabhängigem Task-Token; ohne
  gesicherten Token besteht Absturzgefahr. Durch die synchrone Collection-Apply-Brücke nicht nötig.
- **`PERSCHAR::_SET_PERSCHAR_OUTFIT` / `_SET_ACTIVE_PERSCHAR_OUTFIT_HASH`:** Mutieren globale Story-PERSCHAR-Records
  und gefährden den Spielstand des Hosts; bleiben in S2.6 komplett unangetastet.
- **Fehl-Aliase in älteren Native-Listen:** `_IS_DIRTY`, `_IS_COVERED_IN_BLOOD` (aliasen `IS_CONVERSATION_PED_DEAD`) und
  `_IS_BLOODY` (aliast `_IS_ANIMAL_SKINNED`) dürfen niemals verwendet werden.
