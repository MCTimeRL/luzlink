# Säule 15: In-Game-Handy, `BuckMe`-Erweiterung & Cross-Save-Handelsbrücke (`handy-bruecke.md`)

**Status:** **Umgesetzt (`✓` · Phase 1 Analyse + `/grill-me` + Phase 2 `S15.1–S15.6` + Tab-0-Send-Klickfix vollständig in **`0.17.0`** (`build/` & `..\luzhook\build\Release`), Live-Tests `PT15-01..06` offen)**
**Forschungs-Basis:** [research/handy.md](research/handy.md) · [research/ysc-natives-1.0.2.1.md](research/ysc-natives-1.0.2.1.md) · **Wirtschafts-Basis (`S7`):** [wirtschaft.md](wirtschaft.md) · **Regeln & Registry:** [richtlinien.md](richtlinien.md) (`Ev::PhoneTrade = 34`, Port `27340`, `[phonetrade]`, `build/s15`)

---

## 1. Ausgangslage & Warum Säule 15 nötig ist

Host und Mitspieler spielen im Story-Modus von GTA VI zwei getrennte Figuren (**Jason** und **Lucia**) mit **getrennten Spielständen / Inventaren**:
- Jeder besitzt sein eigenes Geld (**Bargeld** in `pocket` `0xA20ABAC2` [Legacy-Fallback `0x7B78A969`] & **BuckMe-Konto** in `bank_checking` `0x33D93B8C`, vgl. Screenshot `$63.870` lila / `$312` grün), seine eigenen **Waffen, Aufsätze & Munition** sowie Verbrauchsgüter/Items.
- `S7` (`economy.h` / `economy.cpp`) deckt bisher nur grundlegende Gast-Profil-Persistenz (`profile-guest.json`), manuelle Geldtransfers über `F4` (`pocket`-orientiert) und 8 Katalog-Items ab — aber **keinen** immersiven **In-Game-Handy-Ablauf** (`BuckMe` / eigene Koop-App) und **keinen** vollständigen **Waffen-/Aufsatz-/Munitions-/Inventar-Handel mit Escrow & Anti-Dupe**.

### Übergeordnetes Ziel von `S15`
1. **Immersive Handy-Integration:** Eine eigene, frei designte **Koop-App** im In-Game-Handy **und/oder** eine **Partner-Überweisung direkt in `BuckMe`** — ermittelt durch eine tiefgehende Engine-/Gamefile-Analyse in **Phase 1**.
2. **Vollständige Cross-Save-Handelsbrücke:** Atomarer, duplikationssicherer Transfer zwischen den beiden getrennten Spielständen/Charakteren für:
   - **Geld** (BuckMe-Konto ↔ BuckMe-Konto bzw. Bargeld-Übergabe von Hand zu Hand),
   - **Waffen inkl. Aufsätze, Livery/Tint & Munition** (Abzug beim Sender → Verifikation → Übergabe beim Empfänger),
   - **Items / Munitionspakete / Panzerung / Verbrauchsgüter** (`S7.7`-Erweiterung).
3. **Bonus-Option (falls die Handy-Technik perfekt trägt):** Integration / Steuerung von **LuzLink-Menü** und ggf. **LuzMenu** als App(s) direkt aus dem Handy heraus!

---

## 2. Zweistufiger Ablauf: Phase 1 (Analyse) → `/grill-me` → Phase 2 (`/goal`)

### Phase 1: Tiefenanalyse Handy, `BuckMe`, `.rpf`/Scaleform/`fwui` & Machbarkeit *(Pflicht-Stopp vor Umsetzung!)*
Der Agent probiert **jeden technisch denkbaren Weg** systematisch aus (Details & Checkliste in [research/handy.md](research/handy.md)):
- **Untersuchungsstränge:**
  - **Weg A:** Scaleform-`.gfx`- / `DO_ABC`-Injektion zur Laufzeit über den Movie-Loader (analog VODKA `prompts/hook.rs`) — Icon im Handy-Raster, neue App-Page oder `BuckMe`-Kontakt/Button „An Partner überweisen“.
  - **Weg B:** Inspektion von `script.rpf`, `common.rpf`, `data.rpf`, `textures.rpf`, `ttdb\ui\platform.ttpf` (`RPF9`/`RDS5`) & `platform:/data/ui/loose/...` — wie sind Handy-Apps, `BuckMe` und `.ysc`-Skripte aufgebaut? Sind direkte Modifikationen oder Loose-Overrides sauber möglich?
  - **Weg C:** `fwui` / `DATABINDING` / `UIEVENTS` / `UIAPPS` + `_UNNAMED`-Natives (`0x44BB..0x44CE`) — lassen sich Apps oder `BuckMe`-Empfänger über die native DataBinding-/Event-Schicht einspeisen?
  - **Weg D:** Hybrid-Portal (`IS_PED_RUNNING_MOBILE_PHONE_TASK` / Render-Phase `29` / Handy-Bildschirm-Anker + `luzui` D2D1 UI) als hochflexible Eigen-UI direkt im Handy-Bildschirm inkl. Bewertung für **LuzLink / LuzMenu im Handy**.
  - **Wirtschafts-/Inventar-Unterbau:** Trennung `bank` (`0x33D93B8C`, Root-Fallback `0x3EB4E114`) vs. `pocket` (`0xA20ABAC2`, Legacy `0x7B78A969`) über `_INVENTORY_GET_CHARACTER_ROOT_GUID` (`0x3A4F8A203A40DC55`) in `cash.cpp`, sowie Null-Fault-Prüfung (`native_handler.py`) für Waffen-/Komponenten-/GUID-Entfernen & -Geben.
- **Phase-1-Exit-Gate (Zwischenstand):**
  - Vollständige Machbarkeits-Matrix (`Weg A` vs. `B` vs. `C` vs. `D`) mit konkreten Beweisen (Movie-Namen, RPF9/DataBinding-Keys, PoC-Ergebnisse, Frame-Zeit, 2-PC-Verteilbarkeit).
  - Konkreter Architektur-Vorschlag (1. Empfehlung + Alternativen) für: *Eigene App vs. `BuckMe`-Umbau*, *Umfang Geld/Waffen/Items* und *LuzLink/LuzMenu-App-Eignung*.
  - **Dann STOP für `/grill-me` mit dem Projektleiter!**

---

### Phase 2: Vollaufbau der Handelsbrücke im `/goal`-Modus *(nach `/grill-me`-Freigabe)*

| Teilschritt | Inhalt & Architektur | Kernanforderungen |
|---|---|---|
| **S15.1 · Protokoll, Ledger & Escrow-State-Machine (`core/`)** | `core/include/luzlink/phonetrade.h` + `core/src/phonetrade.cpp` auf **`Ev::PhoneTrade = 34`**. | **Umgesetzt (`✓`):** Zwei-Phasen-Escrow (`Offer` → `Accept`/`Decline`/`Cancel`/`StatusSync`), eindeutige 64-Bit-`txId` + 256er-Replay-/Dupe-Ring, striktes Bounds-/Steuerzeichen-Checking, persistentes CRC32-Binär-Ledger (`phonetrade_ledger.bin`, Magic `LZPT` v1) mit Crash-Recovery bei Neustart, Distanz- und Rate-Limit-Schutz. |
| **S15.2 · Hybrid C+D Handy-UI (`plugin/card_phonetrade.cpp`)** | Read-only `g_uiBindingRoots`-Erkennung (`UiHomeScreenApp` `0x5AF9E133`, `UiPaymentApp` `0xAFA5C049`) + 3D-Prop-Projektion (`_GET_PED_RIGHT_HAND_ENTITY` / `PH_R_Hand` + `grcViewport`) + `fruitOS`/`BuckMe` D2D1-App. | **Umgesetzt (`✓`):** Zwei runde Row-4-Kacheln (Col 3 **LuzLink** mit rotem Live-Badge & Col 4 **LuzMenu** bei geladener `LuzMenu.asi`, `[L]`/`[M]`, D-Pad oder Mausklick) direkt in den leeren Slots des 4×4-Handy-Rasters, natives violettes **BuckMe Koop-Schnellblatt** in `UiPaymentApp`, 3-Tab-`fruitOS`-App (**BuckMe**, **Stash**, **Link**) streng innerhalb des 3D-Displays, 0 Natives auf Render-Thread. |
| **S15.3 · Geld-Brücke (`BuckMe`-Konto & Bar-Übergabe)** | Getrennte O(1)-Konten (`bank_checking` `0x33D93B8C` & `pocket` `0xA20ABAC2` via `_INVENTORY_GET_CHARACTER_ROOT_GUID`) über `LuzHook`-SDK-Exporte (`getStoryCashSplit`, `setStoryCashSlot`, `addStoryCashSlot`) + CInventory-SEH-Leser. | **Umgesetzt (`✓`):** `BuckMe` kartenweit mit sofortiger Gutschrift, automatischer `$0`-Konto→Bargeld-Fallback (`zero_bank_pocket_fallback=1`) gegen Geldverlust bei frischen Spielständen, Bargeld im Nahbereich (`max_handover_dist_m=6.0` oder gleiches Auto, `0` = überall), Rückbuchung bei Fehler/Disconnect. |
| **S15.4 · Waffen-, Aufsatz- & Munitions-Handel** | `[0x0AAD44E0]`-geprüfter Holster-/Slot-Scanner (`GET_PED_WEAPON_GUID_AT_ATTACH_POINT` + `_INVENTORY_GET_INVENTORY_ITEM_CHILD` Plain-POD) + `_REMOVE_WEAPON_FROM_PED_BY_GUID` + nicht-blockierender 2-Tick-Grant (`giveWeapon` außerhalb `netLock_`). | **Umgesetzt (`✓`):** Überträgt Waffe inkl. bis zu 12 Aufsätzen, Clip- & Reserve-Munition mit Empfänger-Bestätigung (**Annehmen / Ablehnen**), automatischem Rollback bei Ablehnung/Timeout (`45 s`)/Disconnect und ABI-Fixes für `SET_AMMO_IN_CLIP` & `GET_PED_WEAPON_GUID_AT_ATTACH_POINT` in `LuzHook` + `plugin/game.cpp`. |
| **S15.5 · Standalone-Munition & Distanzregeln** | Munitions-Pools nach `ammoTypeHash` (`GET_PED_AMMO_BY_TYPE` / `SET_PED_AMMO_BY_TYPE`) mit Escrow-Annahme. | **Umgesetzt (`✓`):** Digitales `BuckMe` weltweit, physisches Bargeld / Waffen / Munition im Nahbereich (`6 m` oder gemeinsames Fahrzeug; in INI/F4 auf `0 m` = überall umstellbar). |
| **S15.6 · LuzLink/LuzMenu im Handy, Diagnose, `fakepeer` & Tests** | Tab 2 *Menüs* (`F4`-Vollmenü + `LuzMenu` `F2` via dynamischem `GetProcAddress("luzMenuToggle")` ohne harte Abhängigkeit), `diag.h/.cpp`, Manifest & Test-Suite. | **Umgesetzt (`✓`):** `ev_phonetrade_in,ev_phonetrade_out` in `TrafficLog`-CSV, `diag-*.txt` Block `PhoneTrade (S15)`, `manifests/LuzLink.luz.json` (`18` Seiten, `436` `i18n.de`-Schlüssel, `0` fehlend), `fakepeer --scenario phonetrade`, `tools/test-phonetrade.py` (Clean LAN + 30 % Loss), `coretest` (`8.330 passed, 0 failed`), `audit-natives.py --strict-abi` (`0` Warnungen). |

---

## 3. Abnahme-Kriterien (Phase 2 DoD — alle geprüft auf `build/s15`)
- **0 Native-Faults (`[0x0AAD44E0]`-sicher):** `python -I tools/audit-natives.py --strict-abi` → **`474` Unique Hashes, `0` Unresolved, `0` Blacklist, `0` Source ABI Warnings**; 2 echte 1.0.2.1-ABI-Bugs in `LuzHook` (`SET_AMMO_IN_CLIP`, `GET_PED_WEAPON_GUID_AT_ATTACH_POINT`) + `plugin/game.cpp` behoben.
- **Null Duplikation & Null Verlust:** `coretest` (`8.330 passed, 0 failed`) & `python -I tools/test-phonetrade.py build/s15` (Clean LAN + 30 % Loss / 30 ms Lag) beweisen atomare Konservierung, `$0`-Konto-Fallback, Decline-/Timeout-/Disconnect-/Crash-Ledger-Rollback und Anti-Dupe-Schutz.
- **Vollständige Integration & Isolation (`S12.9`):** Gebaut ausschließlich in `dev/luzlink/build/s15` und `dev/luzhook/build/s15` (inkl. `selftest.exe` `PASS`, `6 of 6 engine patterns resolved`, `LuzMenu.asi`); kein unangekündigtes Überschreiben des Live-Spiels.

## 4. INI-Referenz (`[phonetrade]` in `LuzLink.ini`)
- `enabled=1` · `native_tiles=1` · `buckme_prompt=1` · `luzmenu_tile=1`
- `max_handover_dist_m=6.0` (`0` = überall) · `escrow_timeout_sec=45` · `max_cash_tx=1000000` · `zero_bank_pocket_fallback=1`
