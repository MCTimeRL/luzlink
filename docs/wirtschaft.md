# Wirtschaft, Unterkünfte & Inventar (S7.1, S7.6, S7.7)

> **Protokoll-Slot:** `Ev::Economy = 24` (zuverlässiger Kanal, [richtlinien.md](richtlinien.md) §2)  
> **INI-Sektion:** `[economy]` (`settings\LuzLink.ini` & `manifests/LuzLink.luz.json`)  
> **Engine-Grundlagen:** [research/wirtschaft.md](research/wirtschaft.md) (offline geprüft gegen `game_scarlett_master.exe` GTA VI `1.0.2.1`, Build `1794606036`)  
> **Live-Testport:** `27333` ([live-tests.md](live-tests.md#s71-s76-s77-wirtschaft-unterkünfte--inventar-port-27333))

---

## 1. Überblick

Säule 7 trennt die gemeinsame Koop-Wirtschaft sauber von den Einzelspieler-Spielständen:

1. **S7.1 — Geld & Gast-Koop-Profil:**
   - **Host** spielt auf seinem Story-Bargeld (`currency_cash`, `0x7C407083`).
   - **Gast** sichert beim Beitritt automatisch sein Einzelspieler-Bargeld (`spBackupCash_`), lädt ein persistentes Koop-Profil aus `mods\Luz\LuzLink\profile-<rolle>.json` (Bargeld, Waffen-Loadout, Outfit-Hash, bis zu 4 Garagen-Fahrzeuge, Immobilien-Register und S7.7-Inventar) und stellt beim Verlassen der Sitzung das Einzelspieler-Bargeld sauber wieder her.
   - **Atomare Geld-Transfers & Beute-Gutschriften:** Über `Ev::Economy = 24` (`CashTransfer`, `CashGrant`, `CashAck`) können beide Spieler Geld überweisen (`max. $10.000.000`, Sliding-Window-Ratenlimit `6 Transfers / 10 s`, 64er-`txId`-Duplikat-Ring, automatische Rückbuchung bei Ablehnung oder `8 s`-Timeout). S3.6-`WorldPropController` (`setCashHook`) und S6.4-Überfallbeute docken direkt an `EconomyController` an.
   - **Non-blocking Cash-Brücke:** Schreibt Bargeld dynamisch über `GetProcAddress(LuzHook.dll, "setStoryCash")` (hot-reload-sicher); bei Rückgabe `2` (asynchroner Speicher-Scan läuft noch) erfolgt ein nicht-blockierender Retry nach `>= 250 ms` — niemals Fiber-Yield, `< 0,1 ms` pro Tick.

2. **S7.6 — Unterkünfte, Garagen & Immobilien:**
   - Registriert aktuelle Innenräume (`GET_INTERIOR_FROM_ENTITY` + `IS_VALID_INTERIOR` + `GET_ROOM_KEY_FROM_ENTITY`) oder Standorte als geteilte Unterkunft/Garage (`PropertyRecord`, max. 16 Immobilien).
   - **Zugriffsmodus:** Konfigurierbar über `[economy] property_access=everyone|invite|private` (`Alle` / `Mit Einladung` / `Privat`), live synchronisiert über `PropertyAccessUpdate`.
   - **Einladungen & S3.9-Abgleich:** `PropertyInvite` (30 s Gültigkeit) + `PropertyInviteReply` bringt den Partner sauber an den Immobilien-Eingang (`REQUEST_COLLISION_AT_COORD` + `SET_ENTITY_COORDS_NO_OFFSET`), während S3.9 `WorldStateController` die aktiven Interior-EntitySets abgleicht.
   - **4 Garagen-Slots im Koop-Profil:** Jeder Spieler kann bis zu `4` Fahrzeuge (64-Bit-Modell-Hash, Kennzeichen, Farben, Zuordnung) im Koop-Profil speichern — aufbauend auf S4.9.

3. **S7.7 — Inventar-Items:**
   - Katalog aus 8 verifizierten Koop-Items (`Snack`, `Energydrink`, `Medkit`, `Leichte Weste`, `Schwere Weste`, `Munitionspaket`, `Dietrich`, `Werkzeugset`) plus beliebige Custom-32-Bit-Hashes (`max. 32 Slots`, stapelbar bis `kMaxItemStack = 99`).
   - **Sichere Engine-Effekte ohne `[0x0AAD44E0]`-Risiko:** Gesperrte RAGE-Script-VM-typgeprüfte Schreib-Natives (`_INVENTORY_ADD_ITEMS`, `_INVENTORY_SPEND_ITEM`, `_INVENTORY_USE_STACKABLE_ITEM`, `_INVENTORY_TRANSFER_ITEM`) und GTA Vs Sekunden-Timer `PED::SET_PED_ARMOUR` werden **nicht** aufgerufen. Heilung nutzt `SET_ENTITY_HEALTH`, Westen füllen GTA VIs echte 6-Zonen-Rüstung (`readArmourZones` / `applyArmourZones`), Munitionspakete nutzen `GET_SELECTED_PED_WEAPON` + `GET_PED_AMMO_TYPE_FROM_WEAPON` + `SET_PED_AMMO_BY_TYPE`.
   - **Partner-Übergabe:** `ItemTransfer` + `ItemAck` mit atomarer Reservierung, 64er-Dedup-Ring und automatischer Rückbuchung bei vollem Partner-Inventar oder Timeout.

---

## 2. Protokoll (`Ev::Economy = 24`)

Alle Nachrichten starten mit `[Msg::Event (uint8), Ev::Economy (24), EconomyOp (uint8)]`:

| `EconomyOp` | Wert | Richtung | Zweck & Schutz |
|---|---:|---|---|
| `CashTransfer` | `1` | Beide | Geld-Überweisung (`txId`, `amount` `1..10.000.000`), dedupliziert & ratenlimitiert |
| `CashGrant` | `2` | Host → Gast | Beute-/Pickup-/Startgeld-Gutschrift (`txId`, `amount`, `CashGrantSource`) |
| `CashAck` | `3` | Empfänger → Sender | Bestätigung oder Ablehnung (`accepted`, `EconomyDenyReason`, `newBalance`); löst bei `false` Rollback aus |
| `ProfileDigest` | `4` | Beide (0,2 Hz) | Profil-Zusammenfassung (`walletCash`, `propertyCount`, `garageCount`, `inventoryCount`, `digestHash`, `roleTag`) |
| `PropertySync` | `5` | Host → Gast | Liste bis 16 geteilter Unterkünfte/Garagen (`propertyId`, `kind`, `interiorId`, `roomKey`, `entrancePos`, `access`, `name`) |
| `PropertyAccessUpdate` | `6` | Host → Gast | Live-Änderung des Zugriffsmodus (`Everyone` / `InviteOnly` / `Private`) |
| `PropertyInvite` | `7` | Beide | 30-s-Einladung in Unterkunft oder Garage (`inviteId`, `propertyId`, `interiorId`, `entrancePos`, `name`) |
| `PropertyInviteReply` | `8` | Empfänger → Sender | Annahme (`accepted=1`) oder Ablehnung (`0`) |
| `ItemTransfer` | `9` | Beide | Übergabe von `1..20` Stück eines Inventar-Items (`txId`, `itemHash`, `itemKind`, `quantity`, `mode`, `dropPos`) |
| `ItemAck` | `10` | Empfänger → Sender | Bestätigung oder Ablehnung (`InventoryFull` / `Disabled` / `DuplicateTx`); löst bei `false` Rollback aus |

---

## 3. Gast-Koop-Profil (`mods\Luz\LuzLink\profile-<rolle>.json`)

Reiner C++-JSON-Serializer und bounds-geprüfter Parser in `core/src/economy.cpp` (ohne Fremdbibliothek):

- Felder: `version`, `role`, `wallet_cash`, `saved_at`, `outfit_hash`, `weapons[]` (max. 16), `garage[]` (max. 4), `properties[]` (max. 16), `inventory[]` (max. 32).
- Korrupte, abgeschnittene, negative oder übergroße JSON-Dateien (`> 64 KB`) werden sauber abgewiesen; fehlt das Profil, startet der Gast mit `CoopProfile::makeStarter` (`starter_cash`, 3× Snack, 1× Medkit, 1× Leichte Weste).
- Autosave alle `15 s` bei Änderungen (`profileDirty_`) sowie sofort bei `onLeave()` / `reset()`.

---

## 4. Einstellungen (`[economy]` in `settings\LuzLink.ini`)

| Schlüssel | Standard | Bedeutung |
|---|---|---|
| `enabled` | `1` | Master-Schalter für S7.1, S7.6 und S7.7 |
| `guest_profile` | `1` | Gast-Koop-Profil laden/speichern & Einzelspieler-Bargeld sichern/wiederherstellen |
| `cash_transfers` | `1` | Geld-Überweisungen & S3.6/S6.4-Beute-Gutschriften |
| `starter_cash` | `2500` | Startgeld für ein neu angelegtes Gast-Koop-Profil (`0..1.000.000`) |
| `properties` | `1` | S7.6 geteilte Unterkünfte, Einladungen & 4 Garagen-Slots |
| `property_access` | `everyone` | Zugriffsmodus: `everyone`, `invite` oder `private` |
| `inventory` | `1` | S7.7 Koop-Inventar-Items & Partner-Übergabe |
| `probe` | `0` | Ausführliches Diagnose-Logging in `LuzHook.log` |

---

## 5. Diagnose, F4-UI & Automatisierte Tests

- **Diagnose (`S1.9`):** `EvKind::Economy`, CSV-Spalten `ev_econ_in,ev_econ_out`, Abschnitt `Economy (S7.1/S7.6/S7.7)` in `diag-*.txt`, F4-Diagnosezeile „Wirtschaft, Immobilien & Inventar (S7)“ sowie Zähler `Econ` in der Events-Zeile.
- **F4-Sitzungsaktionen:** „500 $ an Partner senden“, „Unterkunft / Garage teilen“, „Partner in Unterkunft einladen“, „Immobilien-Einladung annehmen“ (bei aktiver Einladung), „Auto in Garagen-Slot sichern“, „Snack essen (+25 LP)“ und „Medkit an Partner geben“.
- **Offline-Tests:** `tests/economy.inc` in `coretest` (alle 10 Ops Round-Trip, Truncation + 256× Junk-Fuzzing, JSON-Persistenz, Cash-Konservierung/Dedup/Rate-Limit/Rollback/32-Bit-Timer-Wrap, Property-Zugriff & Invites, Inventar-Rollback, 30 % Verlust über `SimNet`, CSV-Spaltenprüfung).
- **2-Prozess-UDP-Test:** `python -I tools/test-economy.py build/s7` (ephemerer Port `0`, LAN + 15 % DSL-Verlust) prüft `fakepeer --scenario economy`, `--scenario property` und `--scenario inventory`.
