# S15 Engine- & Handy-Analyse (`research/handy.md`)

Voranalyse für **Säule 15 (`S15` Handy-, `BuckMe`- & Handels-Brücke)** auf GTA VI `1.0.2.1` (`1794606036`) und VODKA (`darner.exe` / `larp`).
**Wichtig:** Dieser Stand dokumentiert alle bereits **verifizierten** Binary-, Native- und Asset-Fakten sowie die exakten **Phase-1-Forschungsziele**, bevor Phase 2 im `/goal`-Modus Code ändert.

---

## 1. Verifizierte Fakten aus `game_scarlett_master.exe`, RPF9/TTPF & VODKA

### 1.1 UI-Middleware: Scaleform GFx + Rockstar `fwui` (kein NoesisUI!)
Aus dem Rohstring-Scan von `D:\Games\Grand Theft Auto VI\game\game_scarlett_master.exe` (`120.181.760` B) und `darner.exe` (`21.650.432` B):
- **Scaleform GFx aktiv:** `ScaleformStore`, `scaleform.gfx`, `scaleform.gfx.MouseCursorEvent`, `scaleform.gfx.Extensions.enabled`, `scaleform.gfx.Extensions.noInvisibleAdvance`, `Scaleform::Render::DrawableImage`, `Scaleform::Render::HAL::PopMask`, `ExternalInterface` samt `"Warning: ExternalInterface.call - handler is not installed."`, `font_lib_efigs.swf`, `gfxfontlib.swf`, `gamepad_icons.gfx`, `scaleform_shaders_*`.
- **`rockstar.fwui` aktiv:** `fwuiObjectBase%p`, `fwuiMapInstanceTXD_%s`, `rockstar.fwui.display.TiledImage`, sowie lose UI-Datenpfade unter `platform:/data/ui/loose/...` (`uiConditionStore`, `feeds/uiFeedConditions`, `helpDataset_core`, `main_colortable`, `map/data/...`).
- **Kein NoesisUI:** `0` Treffer auf `Noesis` im Game-Binary.
- **Handy-Hinweise im Binary & VODKA:**
  - `Phone_SoundSet_Default` im Game-Binary, jedoch **keine** Klartext-Literale wie `BuckMe`, `CELL_PHONE`, `MobilePhone` oder `uiapp` in `game_scarlett_master.exe` → die eigentlichen Handy-Layouts, App-Registrierungen, Grafiken und Logik-Skripte liegen verpackt/gehasht in den **RPF9-Archiven** bzw. TTPF-Datenbanken!
  - In VODKA (`larp-game/src/hooks.rs:1491`) existiert eine eigene Render-Phase `(29, "phone")` neben `(30, "hud")` und `(31, "front end")`; `darner.exe` erwähnt explizit `"// afterwards, so opaque phone/interface pixels retain their own colour."`.
  - In VODKA (`larp-game/src/hooks.rs:2179–2186`) wurden beim First-Person-Hook erste Phone-Offets notiert: Director Phone Flags `+0xBEB..+0xBEE`, Camera Switch `title+0x1DBBD50`, First-Person-Phone-Kamera-Metadata `0xE7F48565`.

### 1.2 Archive & UI-Dateien auf Platte (`D:\Games\Grand Theft Auto VI\game\`)
| Datei / Pfad | Format / Magic | Größe | Relevanz für Phase 1 |
|---|---|---:|---|
| `script.rpf` | `9FPR` (`RPF9`) | `4.358.960` B | Dekompilierbare/untersuchbare `.ysc`-Skripte (Handy-Controller, `BuckMe`-Logik, App-Dispatch, Cash-/Inventar-Transaktionen) |
| `common.rpf` | `9FPR` (`RPF9`) | `6.642.192` B | UI-Definitionen, Metadaten, Items/Loadouts, Configs |
| `data.rpf` | `9FPR` (`RPF9`) | `481.544.304` B | `platform:/data/ui/loose/...` (`uiConditionStore`, Apps, Menüs, Scaleform `.gfx`?) |
| `textures.rpf` | `9FPR` (`RPF9`) | `192.585.024` B | UI-Textur-Dictionaries / Icons (falls nicht komplett in TTPF) |
| `data\ttdb\ui\platform.ttpf` | `RDS5` | `222.976` B | UI-Asset-Streaming-Datenbank (klein, sehr gut inspizierbar!) |
| `data\ttdb\ui\ttdb_ui.ttpf` | `RDS5` | `845.115.648` B | Hochauflösende UI-Texturen/Sprites inkl. Handy-App-Icons & Screens |

> **Bereits bewiesener Scaleform-Injektionsweg in VODKA (`larp-formats/src/gfx.rs` & `larp-game/src/prompts/hook.rs`):**
> VODKA ersetzt in `1.0.2.1` bereits zur Laufzeit beim UI-Movie-Streaming (`movie_address` für `HandedOver`=`0` / `LoadedByAMovie`=`3` und `class_lookup`) ganze **Scaleform `.gfx`-Movies im Speicher** inklusive neu injiziertem ActionScript-Bytecode (`DO_ABC` Tag 82, z. B. `larpFrame`) und Vektor-Shapes/Sprites — **ohne** `.rpf`-Archive auf Platte umpacken zu müssen!
> Genau diesen Mechanismus muss Phase 1 als Top-Kandidat für das GTA-VI-Handy (`BuckMe` + eigene App!) prüfen.

### 1.3 Verifizierte UI-, Handy-, Geld-, Waffen- & Inventar-Natives (`natives-1794606036.json`)
| Bereich | Verifizierte Natives / Exporte | Hinweis / Status |
|---|---|---|
| **Handy & UIApps** | `PED::IS_PED_RUNNING_MOBILE_PHONE_TASK` (`0x7D0DA88AD501AD08`, RVA `0x4BD18B0`), `UIAPPS::_CLOSE_ALL_UIAPPS` (`0xDCF3A5ED52848F08`, RVA `0x44BC860`) | Viele Phone-/UIApp-/Scaleform-Natives stecken noch in `_UNNAMED` (`2.821` Stück) bzw. rund um RVA `0x44BB..0x44CF` (`0x44BC860`-Nachbarschaft) → in Phase 1 gezielt disassemblieren! |
| **DataBinding & UIEvents** | `DATABINDING` (`_DATABINDING_ADD_DATA_CONTAINER_BY_HASH`, `_DATABINDING_ADD_DATA_CONTAINER_FROM_PATH_BY_HASH`, `_DATABINDING_ADD_DATA_INT_BY_HASH`, `_DATABINDING_WRITE_DATA_INT`, `DATABINDING_READ_INT`, … `0x44BBD50..0x44CE6A0`), `UIEVENTS` (`EVENTS_UI_IS_PENDING` `0x44CC5C0`, `EVENTS_UI_PEEK_MESSAGE` `0x44CCBA0`, `EVENTS_UI_POP_MESSAGE` `0x44CCC00`) | Rockstar-typische RAGE-9-UI-Brücke zwischen `.ysc`-Skripten und `fwui`/Scaleform-Apps! Hochinteressant: Welche Container-/Path-Hashes nutzt das Handy bzw. `BuckMe`? |
| **Geld (`Pocket` vs. `Bank`/`BuckMe`)** | `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` (`0x5C09919CEC2DCB5D`), `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` (`0x0368842118780FA2`), Item `currency_cash` (`0x7C407083`), Container **Pocket** (`0x7B78A969`, grüner HUD-Wert) & **Bank / BuckMe** (`0x33D93B8C`, lila HUD-Wert) | `LuzHook::setStoryCash()` (`cash.cpp`) priorisiert aktuell **nur `kPocket`** (`0x7B78A969`)! Für echte `BuckMe`-Überweisungen muss Phase 1 prüfen, ob `filter`-Arg bei `ITEM_COUNT_WITH_ITEMID` bzw. das `[entry + 0x40]`-Containerfeld in `cash.cpp` separat Bank vs. Bargeld steuern kann (plus ggf. Cheat-/Transaktions-Weg bei Saldo `0` im Bank-Container). |
| **Waffen, GUID & Munition** | `LuzHook::giveWeapon(ped, WEAPONSPEC_*)` (`VI_GIVE_ITEM_TO_PED_ASYNC` `0xF6B90B9A3B4F8493`), `WEAPON::_REMOVE_WEAPON_FROM_PED_BY_GUID` (`0x6E7EEB7AAE3C48EA`), `INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID`, `INVENTORY::INVENTORY_GET_INVENTORY_ITEM`, `INVENTORY::_INVENTORY_GET_FULL_INVENTORY_ITEM_DATA`, `INVENTORY::_INVENTORY_SWAP_INVENTORY_ITEM`, `INVENTORY::_INVENTORY_CREATE_ITEM_COLLECTION_WITH_FILTER`, `WEAPON::SET_PED_AMMO_BY_TYPE`, `WEAPON::SET_AMMO_IN_CLIP`, `WEAPON::_GET_AMMO_IN_PED_WEAPON_FROM_GUID`, `ITEMDATABASE::_ITEMDATABASE_GET_COMPONENT_ITEM` (`0x3E8D880`) | Bestehende `S7`-Brücke synchronisiert nur Loadouts beim Join (`CoopProfile::weapons`) & Waffen-Mods optisch (`plugin/shops.cpp` / `plugin/gunplay.cpp`), besitzt aber **noch kein** sicheres atomares Geben/Abziehen (Take-from-Sender → Escrow → Grant-to-Receiver) inkl. Aufsätzen und Munition. |
| **Prompts & Overlay-Fallback** | `HUD::_UI_PROMPT_*` (`28` Natives), `TXD` (`REQUEST_STREAMED_TXD`), `LuzHook::drawRect`/`drawText`/`drawImage`/`createTexture`, `luzui` (`D2D1`-Present-Overlay in `dev/luzhook/luz/src/ui/overlay.cpp`) | Wichtig als präziser Plan B/C (Pixelgenaues Handy-Overlay am Screen-Rect, falls native RPF/Scaleform-App-Injection harte Signaturen/Limits hat — oder als UI-Host für ein „LuzLink Handy-App“-Portal!). |

---

## 2. Die 4 technischen Lösungswege für Phase-1-Tiefenforschung

Der S15-Agent soll in **Phase 1 systematisch jeden denkbaren Weg durchtesten und mit Belegen vergleichen**, bevor im `/grill-me` die finale Architektur gewählt wird:

| Pfad | Technischer Ansatz | Chancen | Risiken / Hürden zu prüfen |
|---|---|---|---|
| **Pfad A · Laufzeit-GFx / `movie_address`-Injection** *(analog VODKA `prompts/hook.rs`)* | Scaleform-Loader (`ScaleformStore` / Streaming-Request) im Speicher abfangen, das Handy-`.gfx` bzw. `BuckMe`-`.gfx` identifizieren (`movie_address`-Log), App-Icon/Page per SWF/DO_ABC (`larpFrame`-Technik) + `ExternalInterface`/`DATABINDING` injizieren. | 100 % nativer Look, keine geänderten Spieldateien auf Platte, funktioniert auch in 2-PC-Koop sofort über `LuzLink.asi` / `LuzHook.dll`! | Benötigt exakte Adressen/Signatur von `ScaleformStore`-Loader & `ExternalInterface`/AS3-Struktur im Handy-Movie; `CFX`-komprimierte GFx-Dateien bräuchten zlib/Decompression vor dem Patchen. |
| **Pfad B · RPF9 / `/loose/` / `script.rpf`- & `uiConditionStore`-Modding** | RPF9-Header (`9FPR`) & `data.rpf` / `script.rpf` / `common.rpf` mit Open-Source-RAGE-9-Wissen (z. B. `Percy6Stars`/`Vice-Lens`-Strukturen) inspizieren; prüfen ob `game_scarlett_master.exe` `platform:/data/ui/loose/...` oder `mods/`-Overrides lädt und welche `.ysc`-Skripte das Handy (`BuckMe`, Home-Grid, `UIAPPS`) steuern. | Ermöglicht tiefstes Verständnis der echten Handy-App-Registrierung, `DATABINDING`-Keys, Sound-Sets und `.ysc`-Events (`Phone_SoundSet_Default`, `BuckMe`). | Gepackte `.rpf`-Edits sind für Mitspieler-Distribution (`.zip`) schwerfälliger als reine Code-Injection; VODKA-DStorage-Hash-/Integritätsprüfungen checken! |
| **Pfad C · `fwui` + `DATABINDING` + `UIEVENTS` Native-/Memory-Hook** | `UIAPPS` / `DATABINDING` / `UIEVENTS` und benachbarte `_UNNAMED`-Natives (`0x44BB..0x44CE`) disassemblieren + zur Laufzeit protokollieren, während der Spieler das Handy öffnet, Apps durchblättert und `BuckMe` nutzt. Herausfinden, ob Apps dynamisch aus einem DataBinding-Array oder UI-Registry-Container gespeist werden! | Könnte über reine Engine-Datenstrukturen (ohne Binary-SWF-Rebuilding!) eine neue App in die App-Liste eintragen **oder** einen eigenen Button in `BuckMe` einfügen + Events direkt in C++ empfangen! | Unbekannt, ob App-Liste im `DATABINDING`-Tree statisch aus `.gfx`/Script kommt oder dynamisch auslesbar/erweiterbar ist. |
| **Pfad D · Hybrid: Native Handy-Erkennung + Pixel-exaktes `luzui`-Display-Portal** | Handy bleibt nativ animiert (`IS_PED_RUNNING_MOBILE_PHONE_TASK` / Render-Phase `29` / Director Phone Flags / Scaleform-Transform im Handy-Viewport), und genau über dem Handy-Bildschirm-Rechteck (oder als eigener nativ aussehender Screen-App-Layer) rendert `luzui` (D2D1) beliebige interaktive Apps (*LuzTrade*, *BuckMe Co-op*, optional *LuzLink & LuzMenu Handy-Portal*). | 100 % frei gestaltbar (Unicode/Deutsch, Item-Icons, Slider, Betragsfeld, Gamepad/Maus-Routing via `blockGameInput`), null Risiko von `DO_ABC`-Abstürzen, sofort als Fallback oder Hybrid mit Pfad A/C nutzbar! | Muss Smartphone-Animation, Kamera-Zoom und Input-Sperre sauber synchronisieren; wirkt ohne native Homescreen-Kachel (Pfad A/C) weniger nahtlos, falls kein App-Slot im nativen Handy-Grid liegt. |

---

## 3. Konkrete Phase-1-Checkliste (Pflicht vor dem Zwischenstand)

1. **`RPF9` / `TTPF` / `.ysc` & `platform:/data/ui/loose` kartografieren:** Mit kleinem Python-Inspektor (Nur-Lesezugriff auf `game\script.rpf`, `common.rpf`, `data.rpf`, `ttdb\ui\platform.ttpf`) Verzeichnis-/Hash-Einträge nach Phone-, App-, `BuckMe`-, Browser-, `uiapp`-, `.gfx`- und `.ysc`-Namen absuchen.
2. **UI-Laufzeit-Monitor (`[phonetrade] diag_probe=1`):** Temporäre Nur-Lese-/Log-Sonde für `UIAPPS`/`DATABINDING`/`UIEVENTS` + `ScaleformStore`-Movie-Namen im Speicher (wie VODKA `prompts/hook.rs` — strikt SEH-sicher und ohne `[0x0AAD44E0]`-Spinlock-Risiko!) bauen, einmalig im Spiel Handy öffnen + **`BuckMe`** öffnen + Kontostand ansehen + beenden → exakte Movie-Namen, DataBinding-Pfade, `UIAPPS`-IDs und Render-Koordinaten dokumentieren.
3. **`BuckMe` Bank-Container `0x33D93B8C` vs. Pocket `0x7B78A969` prüfen:** In `LuzHook` (`src/cash.cpp`, `src/flow.cpp`) und im Spiel verifizieren, ob beide `currency_cash`-Container separat gelesen und atomar beschrieben werden können (`bank` für BuckMe-Überweisungen, `pocket` für Barübergaben).
4. **Waffen- & Inventar-Transaktionspfad testen:** Im `INVENTORY` / `WEAPON` / `ITEMDATABASE`-Disassembly (`native_handler.py`!) prüfen, wie bestehende Waffen (inkl. Aufsätze, Tint & Munition) beim Sender sicher ausgelesen, atomar entfernt (`_REMOVE_WEAPON_FROM_PED_BY_GUID` bzw. `INVENTORY`) und beim Empfänger mit identischen Mods wiederhergestellt werden — absolut frei von `0xC0000005` / Spinlock-Leaks.
5. **Bonus-Evaluation („LuzLink & LuzMenu als Handy-App“):** Bewerten, ob Pfad A/C/D ein gemeinsames Handy-App-Menü (oder Schnellstarter für `LuzLink` `F4` + `LuzMenu` `F2` bzw. native Handy-App-Unterseiten) ruckelfrei tragen kann (`< 1 ms` Budget!).
6. **Zwischenstand vorlegen → `/grill-me` → `/goal`!**
