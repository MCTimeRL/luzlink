# S7.2, S7.4, S7.5 & S7.6 — Läden, Waffen-Aufsätze, Werkstatt & Unterkünfte

Dieses Subsystem ergänzt das bestehende [Wirtschafts- und Profil-Subsystem (S7.1/S7.6/S7.7)](wirtschaft.md) um alle kooperativen Interaktionen in **Läden (S7.2)**, **Waffenläden & Waffen-Aufsätzen (S7.4)**, **Werkstätten & Fahrzeug-Tuning (S7.5)** sowie **Unterkünften, 4-Platz-Tuning-Garage und kooperativem Schlafen (S7.6)**.

Alle verwendeten GTA-VI-`1.0.2.1`-Natives wurden vorab offline gegen `game_scarlett_master.exe` (inkl. Prüfung der `[0x0AAD44E0]`-Spinlock-Pfade) sowie an `LuzHook` verifiziert — siehe [docs/research/laeden.md](research/laeden.md).

---

## 1. Kernbefund: `LuzHook`-Bargeld-Fix (`cash.cpp`)

Bei der Überprüfung des echten Spieler-Bargelds (`currency_cash = 0x7C407083`) wurde die Ursache gefunden, weshalb Bargeld-Gutschriften/-Abbuchungen über `LuzHook.dll` (`setStoryCash`) teilweise scheiterten:

- `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` (`0x5C09919CEC2DCB5D`, Handler `0x03E8A2D0` → `0x03EA8150`) lädt per `vmovups xmm0, xmmword ptr [rax]` eine **vollständige 16-Byte-`Entity`** (zwei 64-Bit-Zellen `ped[0]` und `ped[1]`).
- `LuzHook::nativeInit()` setzt nur `g_argc = 0`, löscht `g_args[]` aber nicht.
- `dev/luzhook/src/cash.cpp::callCount()` hatte bisher nur 1 Zelle übergeben; beim zweiten Aufruf innerhalb von `prove()`/`setStoryCash()` stand in `g_args[1]` noch der alte Item-Hash `0x7C407083`, wodurch der Inventar-Lookup `-1` lieferte und `setStoryCash` abbrach.
- **Fix:** `dev/luzhook/src/cash.cpp` übergibt jetzt beide Zellen `pedRet[0]`/`pedRet[1]` und prüft `inv != 0 && inv != 0xFFFFFFFFu`. Auch `ShopController::readWalletCash()` liest das Bargeld im selben 16-Byte-Format und ruft `setStoryCash` hot-reload-sicher per `GetProcAddress(GetModuleHandleW(L"LuzHook.dll"), "setStoryCash")` mit nicht-blockierendem `rc == 2`-Retry (`>= 250 ms`) auf.

> [!IMPORTANT]
> Nach dem Fix in `dev/luzhook/src/cash.cpp` muss **`LuzHook.dll`** neu gebaut und im Spiel eingesetzt werden, damit `setStoryCash` im Spiel zuverlässig greift.

---

## 2. Protokoll (`Ev::Economy = 24`, kollisionsfreie Sub-Opcodes)

`Ev::Economy = 24` wird sauber mit [S7.1/S7.6/S7.7 (`EconomyOp 1..10`)](wirtschaft.md) geteilt. `ShopEvent` und `WeaponModsEvent` nutzen ausschließlich streng disjunkte Sub-Opcodes (`15` und `20..29`):

### S7.4 `WeaponModsEvent` (Sub-Opcode `15`, variable Länge `15..79 B`)

| Feld | Typ | Bedeutung |
|---|---|---|
| `subOp` | `uint8` | `15` (`kShopOpWeaponMods`) |
| `flags` | `uint8` | Bit 0 `Flashlight` (Taschenlampe an), Bit 1 `Silenced` (Schalldämpfer) |
| `tintIndex` | `uint8` | Reserve / Finish-Index (`0` bei reinen GTA-VI-Komponenten-Hashes) |
| `count` | `uint8` | Anzahl Komponenten (`0..16`) |
| `seq` | `uint16` | Monotone Sequenznummer (Duplikat-Schutz) |
| `weaponHash` | `uint32` | Aktive Waffen-Hash (`0` = unbewaffnet) |
| `components[count]` | `uint32[]` | Komponenten- und Finish-/Tint-Hashes aus `_GET_CURRENT_WEAPON_OBJECT_COMPONENTS` |

### S7.2 / S7.5 / S7.6 `ShopEvent` (Sub-Opcodes `20..29`, `36 B` fix)

| Sub-Op | Name | Richtung | Bedeutung |
|---|---|---|---|
| `20` | `ShopState` | Beide | Laden betreten/verlassen (`flags`: inShop/inMenu, `kind`, `interiorId`, `pos`) |
| `21` | `ShopPurchase` | Beide | Kauf-Quittung (`kind`, `param = itemHash/quickKind`, `amount`, `flags`: quickAction/realCash) |
| `22` | `WorkshopState` | Beide | Werkstatt mit geteiltem Fahrzeug (`targetNetId`, `interiorId`, `inWorkshop`) |
| `23` | `WorkshopService` | Beide | Schnell-Service oder Tuning (`kind = Repair/Wash/Tune`, `targetNetId`, `amount`) → wendet Reparatur/Wäsche beim Partner sofort am Fahrzeug an |
| `24` | `SafehousePresence` | Beide | Aufenthalt in Unterkunft/Garage (`interiorId`, `param = roomKey`, `pos`) |
| `25` | `SafehouseInvite` | Beide | 30-s-Einladung in die eigene Unterkunft (`interiorId`, `pos`) |
| `26` | `SleepAsk` | Beide | Kooperative Schlaf-Anfrage (`param = hours`, Standard `+6 h`, 30 s Timeout) |
| `27` | `SleepCancel` | Beide | Schlaf-Anfrage abbrechen |
| `28` | `SleepCommit` | Host → Gast | Beide haben zugestimmt → Host ruft `CLOCK::ADD_TO_CLOCK_TIME(+6, 0, 0)` und teilt den Zeitfortschritt über S3.7 |
| `29` | `GarageRecall` | Beide | Abruf eines getunten Garagen-Fahrzeugs (`kind = Slot 0..3`, `targetNetId`, `pos`) |

---

## 3. Verhalten der vier Säulen-Teile

### S7.2 Läden betreten & kaufen (+ `F8`-Fallback)
- Beide Spieler können frei und gleichzeitig Läden betreten. `ShopController` erkennt mit `2 Hz` Interior-Aufenthalte (`GET_INTERIOR_FROM_ENTITY`) sowie echte `currency_cash`-Abbuchungen während eines Ladenaufenthalts und meldet sie per `ShopState` / `ShopPurchase` an den Partner.
- **Resilienz für Gast-Körper (`F8`):** Falls ein In-Game-Ladenmenü für den Gast-Körper nicht triggert, stehen unter **F4 → Sitzung** sofortige Schnell-Käufe bereit:
  - **Quick-Shop: Snacks (`$100`)** → heilt `+40 LP` bis `MaxHealth`.
  - **Quick-Shop: Munition `+120` (`$150`)** → füllt aktuelle Waffe über `WEAPON::ADD_AMMO_TO_PED`.
  - **Quick-Shop: Schutzweste (`$250`)** → setzt Torso-Rüstung über `PED::_FORCE_SET_PED_ARMOUR_ON_BODY_PART(me, 1, 100.0f)`.
- Jeder Schnell-Kauf prüft bei aktivem `real_cash=1` zuerst das echte `currency_cash`-Guthaben und bucht den Preis asynchron über `setStoryCash` ab.

### S7.4 Waffenladen & Waffen-Aufsätze
- Bei jedem Waffenwechsel oder Kauf eines Aufsatzes/Finishes liest `ShopController` das aktive Waffen-Objekt (`GET_CURRENT_PED_WEAPON_ENTITY_INDEX(me, 0)`), das RAGE-VI-`ManagedArray` aus `_GET_CURRENT_WEAPON_OBJECT_COMPONENTS` (per SEH-geschütztem Leser mit verifizierten Offsets `count @ +0x08`, `stride @ +0x10`, `elems @ +0x28`) und den Taschenlampen-Zustand (`_IS_FLASHLIGHT_ON_WEAPON_OBJECT`).
- **GTA-VI-Besonderheit:** Waffen-Finishes/Tints sind in `1.0.2.1` reguläre Komponenten-Hashes in derselben Komponenten-Liste (das historische `GET_WEAPON_OBJECT_TINT_INDEX` liest in GTA VI den Waffentyp).
- Empfängt der Partner `WeaponModsEvent`, wendet `ShopController` alle Komponenten (über eine stack-allokierte `alignas(16) ManagedU32Array16`-Struktur an `_ADD_WEAPON_OBJECT_COMPONENTS`) sowie den Taschenlampen-Status (`_SET_FLASHLIGHT_ON_WEAPON_OBJECT`) sofort auf das Waffen-Objekt der Partner-Puppe an.

### S7.5 Werkstatt & Fahrzeug-Tuning
- Tuning-Änderungen des Fahrers werden über die bestehende S4.4-/S4.5-Fahrzeug-Synchronisation live zum Partner übertragen; `WorkshopState` schützt Mitfahrer und zeigt den Werkstatt-Status in der Diagnose an.
- **F4-Schnell-Werkstatt** (falls das Werkstatt-Skript für den Gast nicht triggert):
  - **Werkstatt: Reparieren (`$250`)** → `VEHICLE::SET_VEHICLE_FIXED(veh)` lokal und per `WorkshopService::Repair` sofort am geteilten Fahrzeug des Partners.
  - **Werkstatt: Waschen (`$50`)** → `VEHICLE::SET_VEHICLE_DIRT_LEVEL(veh, 0.0f)` lokal und beim Partner.

### S7.6 Unterkünfte, 4-Platz-Tuning-Garage & kooperatives Schlafen
- **Safehouse-Präsenz & Einladung:** Betritt ein Spieler ein Interior zu Fuß, wird dies über `SafehousePresence` gemeldet. Über **F4 → Sitzung → In Unterkunft einladen** sendet man eine 30-s-Einladung; der Partner nimmt sie per **Einladung annehmen** an (`REQUEST_COLLISION_AT_COORD` + sicherer Teleport vor dem Absetzen).
- **4-Platz-Tuning-Garage (`mods\Luz\LuzLink\garage.ini`):** Speichert bis zu 4 voll getunte Fahrzeuge (64-Bit-Modell, Primär-/Sekundär-/Perleffekt-/Felgenfarbe, Kennzeichen, Scheibentönung, Schmutz, alle S4.4-Mod-Items & Preset-Hashes via `SharedWorld::readVehicleDescription`) und spawnt sie per **Garagen-Platz wechseln / Fahrzeug speichern / Fahrzeug rufen** über `SharedWorld::spawnPersonalVehicle` direkt auf dem Boden neben dem Spieler (`GarageRecall`).
- **Kooperatives Schlafen (`+6 h`):** Über **F4 → Sitzung → Schlafen vorschlagen (+6 h)** fragt ein Spieler an (`SleepAsk`, 30 s Timeout). Erst wenn **beide** zustimmen, committet der Host (`SleepCommit`), schiebt die Weltuhr per `CLOCK::ADD_TO_CLOCK_TIME(6, 0, 0)` vor und S3.7 gleicht die neue Tageszeit sofort beim Gast an.

---

## 4. Einstellungen (`[economy]` in `LuzLink.ini` & `LuzLink.luz.json`)

| Schlüssel | Standard | Wirkung |
|---|---|---|
| `shops` | `1` | S7.2 Laden-Sync & F4-Schnell-Käufe aktivieren |
| `weapon_mods` | `1` | S7.4 Waffen-Aufsätze, Finishes & Taschenlampe mit der Partner-Puppe abgleichen |
| `workshops` | `1` | S7.5 Werkstatt-Sync, Beifahrerschutz & F4-Reparatur/Wäsche |
| `safehouses` | `1` | S7.6 Unterkünfte, 4-Platz-Garage & kooperatives Schlafen |
| `real_cash` | `1` | Echtes Spieler-Bargeld (`currency_cash` + `setStoryCash`) für F4-Käufe/Werkstatt nutzen |
| `shop_probe` | `0` | Zusätzliche S7.2–S7.6-Diagnosezeilen in `LuzHook.log` schreiben |

Alle Einstellungen stehen vollständig auf Deutsch (`i18n.de`) im Manifest `manifests/LuzLink.luz.json` und in **F4 → Einstellungen**.

---

## 5. Diagnose & Tests

- **F4 → Diagnose → `Läden, Waffen-Mods & Werkstatt (S7.2–S7.6)`:** zeigt Bargeld (`currency_cash`) & SDK-Status (`setStoryCash`), Laden-/Werkstatt-Status, gesendete/empfangene Waffen-Aufsätze, aktiven Schlaf-Status und belegte Garagenplätze (`0/4..4/4`).
- **CSV & Bericht:** Ereignisse laufen über `EvKind::Economy` (`ev_econ_in,ev_econ_out` in `netlog-*.csv`) sowie als Block `Shops, Weapon Mods & Workshops (S7.2/S7.4/S7.5/S7.6)` in `diag-*.txt` (ohne Formatbruch alter `.lzlg`-Dateien).
- **Automatisierte Prüfungen (`build/s7256`):**
  - Core-Unit-Tests (`tests/shops.inc`, inkl. Disjunktheits-Test gegen `EconomyOp 1..10`, Codec-Fuzzing, `garage.ini`-Roundtrip, `uint32_t`-Überlauf und 30-%-Verlust über `SimNet`):
    ```powershell
    .\build\s7256\Release\coretest.exe
    ```
  - 2-Prozess-UDP-End-to-End-Test (`fakepeer --scenario shops`, 10 % Verlust + 25 ms Lag, ephemerer Port `0`):
    ```powershell
    python -I tools/test-shops.py build/s7256
    ```
  - Gesamtabnahme (`coretest`, `LuzLink.asi`, Manifest):
    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/s7256
    ```
- **Manuelle Spieltests:** `LA01–LA06` auf Port `27333` in [docs/live-tests.md](live-tests.md).
