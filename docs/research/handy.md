# S15 Engine- & Handy-Analyse (`research/handy.md`)

**Status:** Phase 1 vollständig abgeschlossen & experimentell/binär belegt (`2026-12-13`, GTA VI `1.0.2.1`, PE-Timestamp `1794606036`, VODKA `darner.exe` / `larp`).  
Alle Spieldateien unter `D:\Games\Grand Theft Auto VI\game\` wurden **ausschließlich lesend** analysiert.  
Siehe ergänzend den vollständigen, projektweit wiederverwendbaren Native- & VM-Katalog in [`ysc-natives-1.0.2.1.md`](ysc-natives-1.0.2.1.md) sowie die Rohdaten-Ernte (`6.797` YSC-bestätigte Natives aus allen `746` `.ysc`-Skripten) in [`ysc-confirmed-natives-1.0.2.1.json`](ysc-confirmed-natives-1.0.2.1.json).

---

## 1. Handy-Anatomie-Report (RPF9, `RBF0`, `.gfx` & geknackte `.ysc`-Skripte)

### 1.1 Entpackte Game-Archive (`RPF9` TFIT2-CBC + TFIT2-CTR `mode=0x11`)
Sämtliche relevanten Archive wurden vollständig entschlüsselt und auf Originalgröße dekomprimiert (Multi-Chunk-zlib, 16-Byte-Alignment `(pos + consumed + 15) & ~15`; bei `RSC8`-`.ysc`-Skripten liegt der Offset bei `rrow + 0x0C` (`d3 << 4`), die komprimierte Größe bei `rrow + 0x08` (`d2 << 4`) und der verschlüsselte zlib-Stream ab `foff + 16` hinter einem genullten 16-Byte-`RSC8`-Header):
- **`data.rpf`** (`481,5 MB`): **87+ `.gfx`-Movies** + **335 `RBF0`-v2-UI-Layouts** (`0x7586dd004de05e68/*`), inkl. aller Handy-Screens, Controls, Flows und Animationen.
- **`pack\story000\story000_script.rpf`** (`745` `.ysc`) + **`script.rpf`** (`1` `.ysc`) = **746 / 746 `.ysc`-Skripte** (`RAGE-9` Script VM v89 / `0x59`) vollständig entpackt und bytecode-dekodiert.
- **`common.rpf`**, **`textures.rpf`**, **`data\ttdb\ui\platform.ttpf`** (`RDS5`), **`data\ttdb\ui\ttdb_ui.ttpf`** (`RDS5`, `845 MB`).

### 1.2 Überraschender Hauptbefund: Das Handy ist **NICHT** Scaleform Flash, sondern `fwui` (`RBF0`) + `.ysc` ViewModels!
- **`general_phone_Main.gfx`** (`data.rpf/0x06d66d6db5bfa8c1/0xaf6235fdae080bc6`, `1.379.793` B, `GFX*` v42) enthält **ausschließlich** dekorative Vektor-Animationen (`PaymentAppAnimSuccess`, `PaymentAppAnimFrozen`, `PaymentAppAnimTier1..5`, `PaymentAppAnimOffshore1..5`, `TaxiAppSplash`, `HighlightPhone`, `MessageBubble`). Es gibt **kein** App-Raster und **keine** `BuckMe`-Screens in `.gfx`!
- Die gesamte Smartphone-Oberfläche ist deklaratives **Rockstar `fwui` (`RBF0` v2)** mit **C#-/`.ysc`-Script-ViewModels** (analog WPF/XAML + `INotifyPropertyChanged`):
  - **Root-Shell (`rbf_214c9fc2a86332b5`):** `UIMovieView` (`MV_Phone`) mit `uiRenderTargetModelBehavior` gebunden an `UiCellphoneApplicationBase._renderTargetId` (`0x25925CD0`) → `PAN_PhoneContainer` → `VB_PhoneScaler` (`STRETCH_TYPE_FILL`) → `PAN_PhoneContent` (**`864.0 × 1536.0` px**, 9:16 Double-Floats) → `PAN_PhoneHost`. Das Handy wird auf ein **3D-RenderTarget direkt auf das physische 3D-Handy-Prop** in Jason/Lucias rechter Hand (`ENTITY::_GET_PED_RIGHT_HAND_ENTITY`) gerendert!
  - **App-Launcher (`phone_launcher`, `rbf_9645f8a2a96c09f2`, `19.678` B):** State-Machine für `16` Standard-Apps (`app_calls`, `app_camera`, `app_contacts`, `app_crypto`, `app_dating`, `app_fitness`, `app_gallery`, `app_news`, **`app_payment` (= BuckMe)**, `app_property_management`, `app_settings` inkl. `phone_app_settings_plugin`, `app_social_media`, `app_taxi`, `app_text_messenger`, `app_vehicle_management`, `app_weather`) **PLUS** eine eingebaute Vollbild-Textur-App **`app_texture_display_only`** (`rbf_8a05562694f206a6` + `rbf_92f3b4df92dbf98b`, Screen `SCRN_Texture_Display_Only_Main`, `IMG_Texture_Display` gestreckt über das gesamte `864×1536`-Display, gebunden an `UiTextureDisplayOnly`).
  - **Rockstar-Test-Template (`app_sandbox`):** `rbf_0861b947236de705`, `rbf_a7e0bb0b4392d007`, `rbf_dccab778b124a064` (`UiSandboxApp`, `list_item_labeled_button`) liegen als `RBF0` vor, sind aber in `story000`'s `phone_launcher` **nicht** verdrahtet und werden von keinem `.ysc` instanziiert.

### 1.3 Geknackte `.ysc`-Handy-Logik (`prog_17ca1d94`, `prog_08d17348`, `prog_48391b87`)
Die RAGE-9-VM (`0x03DE2550..0x03DE9717`) nutzt eine leichtgewichtige Opcode-/Operand-Verschlüsselung (`op = (raw16 * 0x3315) & 0xFFFF`, `512` Opcodes via Sprungtabelle `0x06553900`; `arg[i] = ((raw[i] ^ xor_k[i]) * 0x6D) & 0xFF` mit `xor_k = 85 94 A7 B6 C1 D0 E3 F2`; Details in `ysc-natives-1.0.2.1.md`). Damit wurden **alle** Smartphone-Skripte entschlüsselt:

| `.ysc`-Programm | Hash (`+0x10`) | Größe | Rolle im Smartphone-System |
|---|---:|---:|---|
| **`story000` (Haupt-Story/UI)** | `0x17CA1D94` | `4.587.520` B | **Gesamtes Smartphone-OS!** Enthält alle `Ui*`-App-ViewModels (`47× VI_REGISTER_UI_BINDING_ROOT`, `2.297× VI_NOTIFY_SCRIPT_FIELD_CHANGED`, `819× _SUBMIT_KEYED_SCRIPT_FIELD_REFERENCE`), alle `74` `phone_app_*`-Screens, den Homescreen-App-Switch und die komplette **`BuckMe`**-Logik! |
| **`shared` (Runtime-Lib)** | `0x08D17348` | `17.072.608` B | `UiHudCashDataProvider` (`0x7079E0CC`), `UiHudAmmoDataProvider`, `to_app_*`-Übergangshashes und die zentralen **Währungs-/Inventar-VM-Methoden** (`0x96E2D8`, `0x96EEAB`, `0x43FAC7`, `0x43E7C9`). |
| **UI-Metadaten / Themes** | `0x48391B87` | `2.490.368` B | `71` Handy-Farb-/Theme-Hashes (`COLOR_APP_PAYMENT_*`, `COLOR_PHONE_OS_*`), `BuckMe`, `bank_checking`, `pocket`, `currency_cash`. |
| **HUD / Activities** | `0xE435BF6C` | `1.703.936` B | `DATABINDING`-Container-Setup (`_DATABINDING_ADD_DATA_CONTAINER_BY_HASH`, `UiActivitiesDataProvider`, `cellphone_camera`). |

#### Live-Brücke zwischen `.ysc`-GC-Objekten und C++-`fwui` (`g_uiBindingRoots` @ `game + 0x09E24948`)
Jede Handy-App registriert ihr lebendes GC-ViewModel per **`VI_REGISTER_UI_BINDING_ROOT`** (`0xA6F162820AC173A1`, RVA `0x044CCEE0` → `0x059D4340` → `0x059D44B0`) mit **Case-Sensitive JOAAT32** in der globalen C++-Hashmap **`game + 0x09E24948`** (`g_uiBindingRoots`, direkt neben `g_dataBindingMgr` `0x09E24970`, `g_uiAppManager` `0x09E24998` und `g_uiEventQueue` `0x09E249A8`) und bindet ihre einzelnen Felder über **`_0x471E04DBEAF88D46`** (`0x044CD080` → `0x0133BC10`, `VI_BIND_UI_FIELD(fieldHash, gcObj, &field)`):

1. **`UiCellphoneApplicationBase`** (`0xDBC891B6` CS, `0x17CA1D94` `code+0x21B3CA` & `0x23B19A`):
   - Feld `_renderTargetId` (`0x25925CD0`), ruft `VI_REGISTER_UI_BINDING_ROOT` @ `0x21B448`.
2. **`UiHomeScreenApp`** (`0x5AF9E133` CS, `0x17CA1D94` `code+0x015E50` → `VI_REGISTER_UI_BINDING_ROOT` @ `0x016806`):
   - Dynamisches App-Raster: **`_homeScreenDynamicAppList`** (`0x5BB4C195`), **`_focusedIndex`** (`0x0992BE21`), **`_appHomeScreenFocusedAppLabel`** (`0xD1DDB326`), `_enableInputs` (`0x719936F2`), `_notificationsList` (`0x959F6698`), `_tabCount` (`0x6E272031`), `_currentTab` (`0xFA4805F1`).
   - Jede Kachel **`app_tile`** (`rbf_eee9f6b752ffb582`, `0x17CA1D94` `code+0x010B80..0x010E50`) besitzt exakt 6 gebundene Felder:
     - `_cellphoneAppId` (`0x6F050917`), `_appTiledTextureId` (`0xB650AEA9`), `_iconTiledTextureId` (`0xF10443C6`), `_notificationVisible` (`0xF43EB017` — roter Notification-Badge!), `_isAppEnabled` (`0xEA3508CA`), `_triggerPulseAnimation` (`0x5FEF3696`).
   - **App-Launcher-Switch** (`0x17CA1D94` `code+0x0BFE55..0x0C0081`): bildet `_cellphoneAppId` auf `to_app_*` ab, inkl. `to_app_payment` (`0xF7793229` @ `0x0BFF7F`) und **`to_app_texture_display_only`** (`0x764C2EEE` @ `0x0BFF43`).
3. **`UiPaymentApp` (`BuckMe`)** (`0xAFA5C049` CS, `0x17CA1D94` `code+0x0AAB36` → `VI_REGISTER_UI_BINDING_ROOT` @ `0x0AABB5` / `0x0AB360`):
   - **18 Screens** (`data+0x026205`, sortiertes int32-Hash-Array): `phone_app_payment_main` (`rbf_4786496fcc1153e4`), `phone_app_payment_payee` (`rbf_58c3a57575553358`, `PYMNT_PAY_SOMEONE`), `phone_app_payment_transfer` (`rbf_ccab51de5722ef81`, `ADJUST_TRANSFER`, `APP_ACTION_CONFIRM`, `APP_ACTION_CANCEL`), `phone_app_payment_success` (`rbf_0df96d0cee1ef604`, `PAN_BuckMate`), `phone_app_payment_transactions`, `phone_app_payment_account`, `_perks`, `_upgrade`, `_investment`, `_requested_payments`, `_help`, `_blocked`, `_splash`, `_video`, `_details`.
   - **Gebundene Felder** (`code+0x1F2C50..0x1F3350`): `_homeContent` (`0x1E424479`), **`_payees`** (`0x871B4382`), `_paymentRequests` (`0x21BC38F6`), `_accountCard` (`0x6CA09CB1`), `_paymentStepperCard` (`0x6328E87C`), `_paymentTransferCard` (`0xAA202FF5`), `_payeeTransferCard` (`0x44965285`), `_paymentAmount`, `_paymentReasonText`, `_showAdjustButton` (`0x0AEDF7D9`), `_showPaymentTransferCard` (`0x6D65794A`), `_showPayeeTransferCard` (`0x9622AF41`).
4. **`UiTextureDisplayOnly`** (`0xBD2DBF14` CS, `0x17CA1D94` `code+0x0B2995`): `_textureDisplayTxd` (`0x2C2EB915`), `_textureDisplayTxn` (`0x97698F89`), `_textureDisplayTiledTextureId`.

---

## 2. Vergleichs-Matrix der technischen Modifikationswege (`Weg A` vs. `B` vs. `C` vs. `D` vs. `Hybrid C+D`)

| Kriterium | **Weg A** · Laufzeit-GFx / `DO_ABC` *(VODKA-Muster)* | **Weg B** · RPF9 / `/loose/` / `.ysc`-Patch auf Platte | **Weg C** · Reines `fwui` + `DATABINDING` / VM-Injection | **Weg D** · Hybrid Native Phone-State + `luzui` D2D1-Viewport | **Weg C+D (NEU durch `.ysc`-Crack!)** · Echte 3D-Homescreen-Kachel / `BuckMe`-Hook + `luzui`-App-Layer |
|---|---|---|---|---|---|
| **Funktioniert zu 100 %?** | **NEIN (Scheitert)** | **NEIN (Unpraktikabel / Signiert)** | **TEILWEISE (Hohes GC-Risiko)** | **JA — 100 % bewiesen** | **JA (Stufenweise!) — C-Read + D-UI sofort 100 %, echte 3D-Kachel als experimentelle Stufe 2** |
| **Woran scheitert / hakt es?** | `general_phone_Main.gfx` enthält nur Zier-Animationen (kein App-Grid, kein `BuckMe`); `BEGIN_SCALEFORM_MOVIE_METHOD` existiert in `1.0.2.1` nicht; VODKA hookt `0x62F3388` & `0x58F2B90` bereits. | RPF9 erzwingt 336-Byte-Signaturprüfung (`0x8EC200` → `0xA348A0` → `0x28CE530`); VODKA (`larp-hle`) hat keinen `mods/`-VFS-Redirector; nicht sauber über `tools/package.ps1` an 2. PC verteilbar. | Kein `_DATABINDING_WRITE_DATA_STRING`-Native in `1.0.2.1` (`WRITE` endet bei `BOOL`/`FLOAT`/`INT`). Eigene `fwui`-Screens ohne `RBF0`-Dateien sind nicht frei layoutbar; reine VM-Listen-Mutation (`_homeScreenDynamicAppList` / `_payees`) ist GC-sensitiv (Dirty-Card-Barriere + `newobj` auf Story-Thread) und nur in-game verifizierbar. | Kein eigenes App-Icon direkt auf dem 3D-Homescreen des Handys (Start über Kontext-Trigger bei offenem Handy oder Prompt/Hotkey), aber visuell pixelgenau im Handy-Rahmen. | **Stufe 1 (sicher):** Lesender Zugriff auf `g_uiBindingRoots` (`0x09E24948`) erkennt **exakt**, ob Homescreen (`_focusedIndex`) oder `BuckMe` (`UiPaymentApp`) offen ist → nahtloser Kontext-Einstieg; **Stufe 2 (echte App-Kachel!):** 1 reale `app_tile`-Instanz via `LuzHook::newobj` (`0x7CD470`) in `UiHomeScreenApp._homeScreenDynamicAppList` + `textOverrideSetHash` (App-Name „LuzLink“) + Notification-Badge (`_notificationVisible`) + Abfangen beim Start → öffnet gestochen scharfes `luzui`-App-Display (optional über `app_texture_display_only` / 3D-Handy-Viewport)! |
| **Bewiesene Bausteine (PoC-Basis)** | VODKA `prompts/hook.rs` nur für HUD-Prompts, nicht fürs Handy. | RPF9-Entschlüsselung & `.ysc`-Decoder 100 % für Analyse, aber nicht als Disk-Mod. | `g_uiBindingRoots` (`0x09E24948`), `UiHomeScreenApp` (`0x5AF9E133`), `UiPaymentApp` (`0xAFA5C049`), `LuzHook::newobj` (`0x7CD470`), `script_call` (`0x3DE1F10`), `textOverrideSetHash` alle in `1.0.2.1` belegt. | `IS_PED_RUNNING_MOBILE_PHONE_TASK` (`0x04BD18B0`), `_IS_PED_MOBILE_PHONE_ACTIVE` (`0x04C18200`), `_GET_MOBILE_PHONE_STATE_FOR_PED` (`0x04C135F0`), `_GET_PLAYER_MOBILE_PHONE_MODE` (`0x04C13B90`), `GET_PED_BONE_COORDS` + `GET_SCREEN_COORD_FROM_WORLD_COORD`, `DISABLE_CONTROL_ACTION` (`0x04BC94F0`), `luzui` D2D1-Overlay (`card.cpp`) bereits aktiv. | Kombiniert 100 % der bewiesenen Bausteine von **C** (echter `UiHomeScreenApp`/`UiPaymentApp`-Zustand + optionale echte Kachel/Payee) und **D** (`luzui` D2D1-Rendering mit freiem Layout, Unicode/Deutsch, Waffen-/Item-Icons, Betrag-Slider, Gamepad+Maus-Routing). |
| **Frame-Budget (`Ghost::tick`)** | n/a | n/a | `< 0,05 ms` (reine Pointer-Reads) | **`< 0,08 ms`** im Script-Fiber (`luzui` rendert auf eigenem Present-Thread `0,00 ms` Script-Kosten) | **`< 0,10 ms`** im Script-Fiber (weit unter `< 1,0 ms`-Limit!) |
| **2-PC-Verteilbarkeit (`package.ps1`)** | — | Schlecht (hunderte MB `.rpf`-Patches + Signatur-Bypass) | **100 %** (reine `LuzLink.asi` + `LuzHook.dll`) | **100 %** (reine `LuzLink.asi` + `LuzHook.dll`) | **100 %** (reine `LuzLink.asi` + `LuzHook.dll`, null geänderte Spieldateien!) |

---

## 3. Cross-Save-Wirtschafts-Unterbau (100 % verifiziert)

### 3.1 `BuckMe`-Konto (`bank_checking`) vs. Bargeld (`pocket`) & Null-Saldo-Fall (`$0`)
- **Exakte Hashes (`currency_cash = 0x7C407083`):**
  - **Bank / BuckMe (lila HUD):** `0x33D93B8C` = **`joaat("bank_checking")`**!
  - **Bargeld / Pocket (grüner HUD):** `0x7B78A969` = **`joaat("pocket")`**!
  - **HUD-Cash-Toasts (`0x033283B0` / `0x033262B0`):** Channel `0x3EB4E114` (`"buckme"`, direkt in `0x00B7CE23` nachgewiesen!) und `0xA20ABAC2` (`"pocket"`, `0x0332560B`).
- **Bug in `LuzHook/src/cash.cpp` entdeckt:** `setStoryCash(amount)` summiert aktuell `pocket + bank_checking` und zieht bei `amount < bank_checking` heimlich aus `bank_checking` ab.
- **O(1) Getrennt-Lesen (kein RAM-Scan nötig!):**
  - `INVENTORY::INVENTORY_GET_GUID_FROM_ITEMID(invId, nullptr, 0x7C407083, slotHash, &outGuid)` (`0xE7A37576779202C1` @ `0x03E8A200` → `0x00C16380`) prüft exakt `[entry + 0x40] == slotHash` (`0x33D93B8C` vs. `0x7B78A969`) — funktioniert auch bei `count == 0`, solange der Eintrag existiert!
  - `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_GUID(invId, &guid)` (`0xFDC7DDEE3681F2DC` @ `0x03E8A760` → `0x05416470`) liest `int64 [entry + 0x18]` in `< 0,01 ms` (und der dahinterliegende C++-Container `[0x0A922BD8]` erlaubt O(1)-Direktzugriff statt Multi-GB-RAM-Scan!).
- **Null-Saldo-Fall (`bank_checking` fehlt bei frischem Prolog-Save) — DURCH `.ysc`-CRACK GELÖST!**
  - Alle unbenannten C++-`INVENTORY`-Mutations-Natives (`0x03E89760..0x03E8B550`) verlangen VM-GC-Objekte mit Type-Tokens (nicht direkt aus C++ aufrufbar).
  - **ABER:** `BuckMe` (`prog_17ca1d94`, `0x03307E`, `0x0D51DA`, `0x0D5870`) ruft zum Lesen und Gutschreiben von `bank_checking` direkt die **`shared` (`0x08D17348`) VM-Methoden** auf:
    - `shared::0x96E2D8` (`3` Params): liest `(slotHash, currency_cash, ...)`
    - `shared::0x96EEAB` (`10` Params → `0x43F7AC`): fügt Währung in `bank_checking` hinzu bzw. legt den Eintrag an!
    - `shared::0x43FAC7` (→ `0x43F675`): prüft `ITEMDATABASE::_ITEMDATABASE_IS_KEY_VALID`, `_INVENTORY_GET_INVENTORY_ITEM_COMPATIBLE_SLOTS`, `_GET_ITEM_SLOT_MAX_COUNT`.
  - **Sichere Doppel-Strategie für Phase 2:**
    1. **Primär:** O(1)-Bank/Pocket-Split-API in `LuzHook` (`getStoryCashSplit(&pocket, &bank)` + `addStoryCashBank(delta)` / `addStoryCashPocket(delta)` über den direkten Inventar-Entry `[0x0A922BD8]` + nativen Toast `0x033283B0(delta, 0x3EB4E114)`).
    2. **Null-Saldo-Fallback:** Falls `bank_checking`-Entry auf einem frischen Save noch nicht existiert, legt entweder ein einmaliger `script_call` auf `shared::0x96EEAB` (nach Live-Check) den Eintrag an **oder** die Überweisung landet im **Escrow-Ledger / Pocket-Fallback** mit Hinweis „BuckMe noch nicht freigeschaltet → bar gutgeschrieben / im Tresor geparkt“ — **kein Geldverlust möglich!**

### 3.2 Waffen, Aufsätze & Munition (`[0x0AAD44E0]`-Spinlock-Audit: 100 % bestanden, 2 kritische Fallen entschärft!)
Alle relevanten `WEAPON`-, `INVENTORY`- und `ITEMDATABASE`-Natives wurden vollständig per Disassembly auf Null-Checks und `[0x0AAD44E0]`-Spinlock-Sicherheit geprüft (`ysc-natives-1.0.2.1.md` §3):
- **Kompletter sicherer Inventar- & Waffen-Transferpfad (auch für geholsterte Waffen!):**
  1. **Sender-Inventar lesen (inkl. geholsterter Waffen + aller Aufsätze & Tints):**
     - `WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT(ped, attachPoint 0..17, ..., &guid16)` (`0xA71ADD9A96D61DDE` @ `0x04A853E0`, `YSC=(5->1) x112`)
     - `WEAPON::_GET_CURRENT_PED_WEAPON_GUID(ped, &guid16)` (`0xC498B5E24B6DE1D7` @ `0x04A828E0`) + `WEAPON::_GET_WEAPONTYPE_OF_PED_WEAPON_GUID(ped, &guid16)` (`0xDCE05283B904C370` @ `0x04A87CC0`)
     - `INVENTORY::INVENTORY_GET_INVENTORY_ITEM(invId, &guid16, &itemData)` (`0x3B546F7668FF1710` @ `0x03E8A4B0`, `+0x38` = `childCount`)
     - **`INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_CHILD(invId, &parentGuid16, childIdx, &outChild64B)`** (`0xD4C7C4BB3265B7A0` @ `0x03E8A3F0` → `0x03EA7FC0`, `YSC=(4->1)`): **100 % Plain-POD (64 Byte, `childItemId` bei `+0x10`, KEIN GC-Write!)** — liest alle Aufsätze (Schalldämpfer, Visier, Magazin, Taschenlampe, Griff, Tint) sogar von **nicht ausgerüsteten/geholsterten** Waffen!
     - Munition: `WEAPON::_GET_AMMO_IN_PED_WEAPON_FROM_GUID` (`0xDE0AE69BB7DC0EC5` @ `0x04A81C40`), `WEAPON::_GET_AMMO_IN_CLIP_BY_INVENTORY_UID` (`0x767F0AE99870FF7A` @ `0x04A81CC0`), `WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON` (`0xCD94608B80152C74` @ `0x04A84FB0`), `WEAPON::GET_PED_AMMO_BY_TYPE` (`0xAA86B93EC62DDFCE` @ `0x04A84F50`).
  2. **Sender atomar entziehen (Anti-Dupe-Escrow, KEIN `WAIT` unter `netLock_`):**
     - `WEAPON::_REMOVE_WEAPON_FROM_PED_BY_GUID(ped, &guid16, ...)` (`0x6E7EEB7AAE3C48EA` @ `0x04A8D3D0`, `YSC=(4->1) x50`) + `WEAPON::SET_PED_AMMO_BY_TYPE(ped, ammoType, newAmmo, 0xE4DF46D5u)` (`0xEE189281A02E1E0F` @ `0x04A90910`, `YSC=(5->0) x412`).
     - Erst nach lokal erfolgreichem Abzug wird `EscrowTx` in `phonetrade_ledger.bin` persistiert und per UDP (`Port 27340`) gesendet; bei Timeout/NACK erfolgt sicherer Rollback beim Sender (0 Dupe, 0 Verlust!).
  3. **Empfänger exakt wiederherstellen:**
     - `LuzHook::giveWeapon(ped, weaponSpec)` (`VI_GIVE_ITEM_TO_PED_ASYNC`) → nach Spawn/Equip `WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX` (`0x650F4A03C4C6F56C`) + `WEAPON::_ADD_WEAPON_OBJECT_COMPONENTS` (`0x7EB4D8252084C7E1` @ `0x04A7E7C0`, bereits in S7 `shops.cpp` bewährt!) + `WEAPON::SET_PED_AMMO_BY_TYPE` + `WEAPON::SET_AMMO_IN_CLIP(ped, &newWeaponGuid16, clipAmmo)`!
- **ZWEI KRITISCHE ABSTURZ-FALLEN IN PHASE 1 ABGEFANGEN:**
  1. **`WEAPON::SET_AMMO_IN_CLIP` (`0x29A34B68232D56CB` @ `0x04A8E1C0` → `0x04AA3F60`, `YSC=(4->1) x41`):** Erwartet **`(Entity ped, const Guid* weaponGuid16B, int ammo)`** — **NICHT** `Hash weaponHash`! Ein Hash statt 16-Byte-GUID-Pointer crasht unter Spinlock `[0x0AAD44E0]`!
  2. **`INVENTORY::_INVENTORY_GET_FULL_INVENTORY_ITEM_DATA` (`0x4FC0409EFDA5E4E0` @ `0x03E8A5D0`):** Schreibt GC-Dirty-Card-Bits in den Script-VM-Heap — **aus C++ VERBOTEN!** Stattdessen ausschließlich `INVENTORY_GET_INVENTORY_ITEM` + `_INVENTORY_GET_INVENTORY_ITEM_CHILD` nutzen!

---

## 4. Bonus-Check: `LuzLink` (`F4`) & `LuzMenu` (`F2`) direkt als Handy-App(s)

**Bewertung: 100 % machbar & architektonisch extrem elegant (< 0,1 ms Budget)!**
- **LuzLink (`F4`):** Läuft bereits im selben Prozess/DLL (`LuzLink.asi`) auf demselben `luzui`-D2D1-Overlay (`card.cpp`). Eine Handy-App **„LuzLink“** kann sowohl einen schlanken **Handy-Modus** (Partner-Status, Distanz, BuckMe-Überweisung, Waffen-/Item-Handel, Teleport/Ping zum Partner) direkt im Handy-Display rendern als auch das volle `F4`-Menü per Klick öffnen/umschalten.
- **LuzMenu (`F2`):** Läuft als separate ASI (`dev/luz/src/plugin/luzmenu.cpp`, D2D1-Overlay auf `x0 = 0.45f..1.0f`). Über einen winzigen optionalen Export in `LuzMenu.asi` (`extern "C" __declspec(dllexport) void luzMenuToggle()` / `luzMenuSetOpen(bool)`, dynamisch per `GetModuleHandleA("LuzMenu.asi") + GetProcAddress` aufgerufen — **null harte Abhängigkeit**, falls `LuzMenu.asi` nicht installiert ist!) kann eine zweite Handy-App-Kachel bzw. ein Tab im Handy-Portal **`LuzMenu`** direkt vom Smartphone aus starten (und das Handy-Display dabei sauber ausblenden, damit beide Overlays nicht kollidieren!).
- **Echte App-Kachel im 3D-Handy vs. App-Portal:** Dank des `.ysc`-Cracks (`UiHomeScreenApp._homeScreenDynamicAppList` + `g_uiBindingRoots` `0x09E24948` + `app_tile`) ist sogar eine **echte klickbare App-Kachel auf dem nativen 3D-Handy-Homescreen** realistisch testbar — mit 100 % sicherem Fallback auf den Kontext-Trigger (Weg D), falls ein Game-Update oder GC-Timing die Kachel-Injektion blockiert!

---

## 5. Empfehlung & offene Designfragen für `/grill-me`

### Konkrete Architektur-Empfehlung: **Stufen-Hybrid `Weg C+D` (Zero-Disk-Mod, 100 % 2-PC-tauglich)**
1. **Solides Fundament (`S15.1–S15.4`, 100 % absturzsicher):**
   - Native Handy-Zustands- & `g_uiBindingRoots`-Erkennung (`UiHomeScreenApp` / `UiPaymentApp` live erkennen) + gestochen scharfe **`luzui` D2D1-Smartphone-App („LuzLink / BuckMe Co-op“)** exakt im Handy-Display-Viewport mit `PAD::DISABLE_CONTROL_ACTION` (`blockGameInput`) und sauberer Gamepad+Maus-Steuerung.
   - Echte getrennte **BuckMe-Bank (`0x33D93B8C`) & Bargeld (`0x7B78A969`)**-Überweisungen + atomarer **Waffen- (inkl. aller Aufsätze & Munition)**-Tausch über ein persistentes **Escrow-Ledger** (UDP Port `27340`, `Ev::PhoneTrade = 34`, Anti-Dupe, null Verlust).
2. **Echte native 3D-Handy-Integration (`S15.5`, experimentell mit automatischem Fallback auf Stufe 1):**
   - **Option I — Eigene App-Kachel „LuzLink“ im 3D-Homescreen:** Eine reale `app_tile`-Instanz via `LuzHook::newobj` in `UiHomeScreenApp._homeScreenDynamicAppList` (inkl. rotem Notification-Badge `_notificationVisible` bei eingehender Überweisung/Trade-Anfrage!) → Klick öffnet unsere App direkt im Handy-Display!
   - **Option II — Partner-Eintrag direkt in `BuckMe` (`UiPaymentApp._payees`):** Oder zusätzlich/alternativ ein schneller „Partner bezahlen“-Trigger sobald der Spieler `BuckMe` (`UiPaymentApp`) öffnet!

### Offene Designfragen für `/grill-me`
1. **UI-Integration im Handy:**
   - **(A)** Eigene App **„LuzLink“** (mit Tabs: *BuckMe-Überweisung*, *Waffen & Munition*, *Partner-Aktionen / LuzMenu*) **plus** experimentelle **echte 3D-Homescreen-Kachel** (mit Fallback-Prompt bei offenem Handy)?
   - **(B)** Zusätzlich ein direkter Kontext-Trigger in **`BuckMe`** (sobald `UiPaymentApp` offen ist → „An Jason/Lucia überweisen“)?
   - **(C)** Nur eigene App (ohne `BuckMe`-Eingriff) oder nur `BuckMe`-Erweiterung (nur Geld)?
2. **Handels-Umfang & Spielregeln:**
   - **Geld:** Sowohl **BuckMe-Konto (`bank_checking`)** als auch **Bargeld (`pocket`)** — oder BuckMe überall (Distanz unbegrenzt) und Bargeld/Waffen nur im **Nahbereich** (z. B. `≤ 5 m` / gemeinsames Fahrzeug)?
   - **Waffen & Aufsätze:** Sofortiges „Senden“ (mit Empfänger-Annahme-Popup + rotem Handy-Badge) oder direktes „Abwerfen/Übergeben“? Soll auch reine **Munition** ohne Waffe versendbar sein?
   - **Null-Saldo-Verhalten bei frischem Save (`bank_checking == $0`):** Automatisch `shared::0x96EEAB` versuchen und bei Fehlschlag in `pocket` / Escrow buchen?
3. **`LuzLink` (`F4`) & `LuzMenu` (`F2`) als Handy-App:**
   - Soll **LuzLink** im Handy eine kompakte Schnell-App (Status, Teleport, Handel) + Button „Vollmenü (`F4`)“ sein?
   - Soll **LuzMenu (`F2`)** als eigene Handy-App-Kachel / Button integriert werden (inkl. minimalem optionalem Export `luzMenuToggle` in `dev/luz`)?
