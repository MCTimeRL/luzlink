# Säule 15: In-Game-Handy, `BuckMe`-Erweiterung & Cross-Save-Handelsbrücke (`handy-bruecke.md`)

**Status:** **In Planung (`○`) — Phasen-Modell mit Pflicht-Zwischenstand vor `/grill-me` & `/goal`**
**Forschungs-Basis:** [research/handy.md](research/handy.md) · **Wirtschafts-Basis (`S7`):** [wirtschaft.md](wirtschaft.md) · **Regeln & Registry:** [richtlinien.md](richtlinien.md) (`Ev::PhoneTrade = 34`, Port `27340`, `[phonetrade]`, `build/s15`)

---

## 1. Ausgangslage & Warum Säule 15 nötig ist

Host und Mitspieler spielen im Story-Modus von GTA VI zwei getrennte Figuren (**Jason** und **Lucia**) mit **getrennten Spielständen / Inventaren**:
- Jeder besitzt sein eigenes Geld (**Bargeld** in `pocket` `0x7B78A969` & **BuckMe-Konto** in `bank` `0x33D93B8C`, vgl. Screenshot `$63.870` lila / `$312` grün), seine eigenen **Waffen, Aufsätze & Munition** sowie Verbrauchsgüter/Items.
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
  - **Wirtschafts-/Inventar-Unterbau:** Trennung `bank` (`0x33D93B8C`) vs. `pocket` (`0x7B78A969`) in `cash.cpp`, sowie Null-Fault-Prüfung (`native_handler.py`) für Waffen-/Komponenten-/GUID-Entfernen & -Geben.
- **Phase-1-Exit-Gate (Zwischenstand):**
  - Vollständige Machbarkeits-Matrix (`Weg A` vs. `B` vs. `C` vs. `D`) mit konkreten Beweisen (Movie-Namen, RPF9/DataBinding-Keys, PoC-Ergebnisse, Frame-Zeit, 2-PC-Verteilbarkeit).
  - Konkreter Architektur-Vorschlag (1. Empfehlung + Alternativen) für: *Eigene App vs. `BuckMe`-Umbau*, *Umfang Geld/Waffen/Items* und *LuzLink/LuzMenu-App-Eignung*.
  - **Dann STOP für `/grill-me` mit dem Projektleiter!**

---

### Phase 2: Vollaufbau der Handelsbrücke im `/goal`-Modus *(nach `/grill-me`-Freigabe)*

| Teilschritt | Inhalt & Architektur | Kernanforderungen |
|---|---|---|
| **S15.1 · Protokoll, Ledger & Escrow-State-Machine (`core/`)** | Neues Header `core/include/luzlink/phonetrade.h` + `core/src/phonetrade.cpp` auf **`Ev::PhoneTrade = 34`**. | Zwei-Phasen-Escrow (`Offer` → `Reserve/Lock` → `Accept/Reject` → `Commit` / `Rollback`), eindeutige `txId` + Replay-/Dupe-Schutz, Bounds-Checking gegen korrupte Pakete, persistentes Transaktions-Ledger (`trade-ledger.json`) gegen Geld-/Waffen-Verlust oder Verdopplung bei Verbindungsabbruch/Crash! |
| **S15.2 · Handy-App &/oder `BuckMe`-UI-Brücke (`plugin/`)** | Umsetzung der in Phase 1 / `/grill-me` gewählten Handy-Integration (Weg A/B/C/D). | Nahtlose Bedienung im Handy (Tastatur & Gamepad ohne ungewollte Spielfigur-Aktionen via `blockGameInput`), klare Darstellung von Jason ↔ Lucia, aktueller `BuckMe`- & Bargeld-Anzeige beider Seiten und Push-Benachrichtigung bei eingehendem Angebot/Transfer. |
| **S15.3 · Geld-Brücke (`BuckMe`-Konto & Bar-Übergabe)** | Getrennte Konten-Logik (`bank` `0x33D93B8C` für `BuckMe`, `pocket` `0x7B78A969` für direkte Bar-Übergabe) über gehärtete `LuzHook`-Helfer (`setStoryCash` erweitern oder kontengenau steuern). | Verifizierter Betragsabzug beim Sender **vor** `Commit`; atomares Gutschreiben beim Empfänger; Rückbuchung auf Sender bei Timeout (`escrow_timeout_ms`), Ablehnung oder Disconnect; Tages-/Pro-Tx-Schutzlimit (`max_cash_per_tx`) konfigurierbar. |
| **S15.4 · Waffen-, Aufsatz- & Munitions-Handel** | Echter Item-/Waffen-Tausch über `WEAPON` + `INVENTORY` + `ITEMDATABASE` + `LuzHook::giveWeapon`. | Überträgt `weaponSpecHash`, Aufsätze (`componentHashes[]`), Munitionsmenge (`ammoClip` + `ammoReserve`) und optional Tint/Camo; entfernt Waffe beim Sender atomar (`_REMOVE_WEAPON_FROM_PED_BY_GUID` / geprüfte Variante) und gewährt sie dem Empfänger ohne `WAIT` unter `netLock_` & mit 0 Native-Faults (`native_handler.py` Pflicht!). |
| **S15.5 · Item-, Munitions- & Direkt-Tausch-Modus** | Übertragung von Munition, Panzerungsplatten, Medkits (`S7.7`-Katalog) sowie optional direkter „Waffe / Paket in der Hand übergeben“-Geste im Nahbereich (`proximity_req_m`). | Saubere Entlastung bei Distanz (digitales `BuckMe` geht weltweit, physische Waffen-/Paket-Übergabe wahlweise im Nahbereich oder über Kurier/Stash — Festlegung im `/grill-me`). |
| **S15.6 · Optional: LuzLink / LuzMenu im Handy + Diagnose, `fakepeer` & Tests** | Falls in Phase 1 + `/grill-me` freigegeben: eigene App-Seiten / Launcher für Koop-Steuerung und Mod-Schnellzugriff direkt im Handy. | `diag.h`/`diag.cpp` (`Ev::PhoneTrade`), `LuzLink.luz.json` (`100 %` `i18n.de`), `tools/fakepeer.cpp` `--scenario phonetrade`, `tools/test-phonetrade.py` (Clean LAN + 30 % Loss + Anti-Dupe-/Disconnect-Rollback-Tests), `coretest`-Suite + `< 1,0 ms` Tick-Budget! |

---

## 3. Abnahme-Kriterien (Phase 2 DoD)
- **0 Native-Faults (`[0x0AAD44E0]`-sicher)**, **`< 1,0 ms` Ø Frame-Zeit**, keine `VirtualQuery`-Scans auf dem heißen Pfad (`cash.cpp`-Suche strikt einmalig/asynchron im Hintergrund).
- **Null Duplikation & Null Verlust:** Simulierter Verbindungsabbruch mitten im Escrow in `test-phonetrade.py` & `coretest` beweist exakte Konservierung der Summe (`Sender + Empfänger == konstant`).
- **Vollständige Integration** nach [richtlinien.md](richtlinien.md) (§2 Registry & §5 DoD 1–7).
