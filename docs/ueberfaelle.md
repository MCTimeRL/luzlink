# S6.1–S6.5 Koop-Überfälle, Geiseln, Beute & Flucht

> **Status:** Implementiert (Core, Plugin, F4-UI, Diagnose/CSV, `fakepeer`, automatisierte Unit- & UDP-Tests).  
> **S6.6 (Große Coups / Heists)** ist gemäß Projektvorgabe pausiert.  
> **Engine-Nachweis:** [docs/research/ueberfaelle.md](research/ueberfaelle.md) (offline geprüft gegen `game_scarlett_master.exe` `1.0.2.1` Build `1794606036` + `LuzHook`).  
> **Manuelle Spieltests:** [docs/live-tests.md](live-tests.md#s61s65-überfälle-geiseln-beute--flucht-port-27332-konzept) (Port `27332`, `RB01–RB06`).

---

## 1. Architektur & Übersicht

Säule 6 verknüpft die bestehenden Subsysteme **S3.1** (`SharedWorld`), **S3.4** (`WantedController`), **S5.2–S5.6** (Zielen/Kampf) und die **`LuzHook`-Cash-Bridge** (`setStoryCash`) zu einem konsistenten Zwei-Spieler-Überfallsystem über ein einziges reserviertes zuverlässiges Event (**`Ev::Robbery = 23`**):

| Teilsäule | Verantwortung | Autorität |
|---|---|---|
| **S6.1 Ladenüberfall zu zweit** | Zustandsautomat `Idle → Threatened → Emptying → LootReady → Escaping → Cooldown`; Kassierer-Bedrohung durch Host und/oder Gast (**1,5× schneller**, wenn beide gleichzeitig zielen), Adoption des Kassierers in S3.1 | **Host-autoritativ** |
| **S6.2 Fahndung zu zweit (Alarm-Hook)** | Sofortige 2★-Alarmkopplung beim Start eines Ladenüberfalls über `WantedController::reportCrime(2, pos, now)` inkl. gemeinsamer Host-Polizei (S3.4) | **Host-autoritativ (S3.4)** |
| **S6.3 Einschüchtern & Geiseln** | Kunden/Passanten `< 16 m` im Visier werden in S3.1 übernommen; Nicht-Besitzer melden `HostageIntimidate` an den Besitzer, der deterministisch `HandsUp` / `Cower` / `Flee` / `Fight` berechnet und synchronisiert (max. 24 aktive Geiseln, Auto-Release nach `12 s`) | **Besitzer-autoritativ (S3.1)** |
| **S6.4 Beute teilen & Geld auszahlen** | Atomare Host-Vergabe mit 32er-Claim-Ring gegen Doppel-Beute (`LootClaim → LootGrant / LootDeny / LootSplit`); **50/50-Teilung** (Standard) oder **Finder behält alles**; Auszahlung des echten Bargelds über dynamisches `GetProcAddress("setStoryCash")` in `LuzHook.dll` + verifizierten `currency_cash`-Stand (`0x7C407083`) | **Host-autoritativ** |
| **S6.5 Flucht und Verstecken** | Synchronisation des Deckungsstatus (`EscapeCover`: Versteck-Interior außerhalb des überfallenen Ladens oder ungesehener Fahrzeugwechsel bei `!spotted`); sobald **beide** gekoppelten Spieler `4 s` lang gedeckt und ungesehen bleiben, löst der Host `WantedController::clearCoupledEscape()` für gemeinsame `0★` aus | **Host-autoritativ** |

---

## 2. Protokoll (`Ev::Robbery = 23`)

Alle S6-Ereignisse nutzen das festlängige **32-Byte-Wire-Format** (`Msg::Event` + `Ev::Robbery = 23` + 30 Nutzdatenbytes, bounds-geprüft in `core/src/robbery.cpp`, voll rückwärtskompatibel mit alten `.lzlg`-Dateien):

| `RobberyOp` | ID | Richtung | Zweck |
|---|---:|---|---|
| `StoreThreat` | 0 | Gast → Host | Gast zielt/schießt auf Ladenkassierer (`targetNetId`, `robberyId = storeKey`, `amount = engineLootCash`, Flags `Armed`/`Firing`) |
| `StoreState` | 1 | Host → Gast | Autoritativer Überfall-Status (`RobberyPhase`, `progress 0..100 %`, `amount`, `kRobFlagSplit5050`) |
| `LootClaim` | 2 | Gast → Host | Atomare Beute-Anforderung (automatisch bei lokalem Bargeldsprung oder manuell in F4) |
| `LootGrant` | 3 | Host → Gast | Zusage mit dem berechneten Gast-Anteil (`takerShare`) |
| `LootDeny` | 4 | Host → Gast | Ablehnung bei Doppel-Anforderung (32er-Claim-Ring) |
| `LootSplit` | 5 | Host → Gast | Gutschrift des 50/50-Partneranteils (`partnerShare`), wenn der Host die Kasse geleert hat |
| `HostageIntimidate` | 6 | Nicht-Besitzer → Besitzer | Einschüchterungs-Anfrage für geteilten S3.1-Passanten (`progress = distM`, Flags `Armed`/`Firing`) |
| `HostageReaction` | 7 | Besitzer → Partner | Synchronisierte Geisel-Reaktion (`HandsUp`, `Cower`, `Flee`, `Fight`, `Released`) |
| `EscapeCover` | 8 | Beide ↔ Beide | S6.5 Deckungsstatus (`kRobFlagInHideout`, `kRobFlagDisguised`, `kRobFlagUnseen`) |
| `EscapeClear` | 9 | Host → Gast | Gemeinsame Versteck-/Tarnungs-Flucht abgeschlossen (`0★` für beide) |

---

## 3. Bargeld-Auszahlung (S6.4) & S7.1-Vorbereitung

GTA VI `1.0.2.1` verwaltet das Spieler-Bargeld **nicht** über `PED::SET_PED_MONEY` (das betrifft nur 16-Bit-NPC-Taschengeld), sondern über das Inventar-Item `currency_cash` (`0x7C407083`).

- **Lesen (Script-Fiber):** `INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, 0x7C407083, TRUE)` (`0x0368842118780FA2`) erkennt lokale Kassen-Gewinne (Sprung `+$25..+$50.000` innerhalb von `10 s` nach einem Überfall).
- **Schreiben (`Einfg`-Hot-Reload-sicher):** `RobberyController` löst `setStoryCash(long long amount)` dynamisch per `GetProcAddress(GetModuleHandleW(L"LuzHook.dll"), "setStoryCash")` auf:
  - Rückgabewert `1`: Bargeld sofort angepasst.
  - Rückgabewert `2`: Asynchroner Erst-Scan in `LuzHook` läuft → automatischer Retry in den nächsten Skript-Ticks (`pendingCashDelta_`).
  - Rückgabewert `0` / fehlender Export: Sauberer Ledger-Fallback (`CashDelta`-Struktur bereit für S7.1 Geld-Sync) + Luz-Feed-Hinweis, kein Absturz.
- **Anti-Inflation bei 50/50:** Hat die Engine dem Finder bereits den vollen Kassenbetrag (`$800`) gutgeschrieben (`engineAlreadyCredited = true`), bucht `RobberySync` beim Finder `-partnerShare` (`-$400`) ab und überweist `+$400` an den Partner — in Summe entstehen exakt `$800`.

---

## 4. Konfiguration (`settings\LuzLink.ini` · `[robbery]` & F4-Menü)

Alle Optionen sind sowohl über **F4 → Einstellungen → Überfälle (S6.1–S6.5)** als auch im Luz-Manifest (`manifests/LuzLink.luz.json`, 100 % `i18n.de`) konfigurierbar:

| Schlüssel | Standard | Wirkung |
|---|---|---|
| `[robbery] enabled` | `1` | Aktiviert S6.1 Koop-Ladenüberfälle & S6.2 2★-Alarmkopplung |
| `[robbery] hostages` | `1` | Aktiviert S6.3 Geiseln & synchronisierte Einschüchterungs-Reaktionen |
| `[robbery] split_mode` | `split` | `split` = 50/50 teilen (Standard), `taker` = Finder behält alles |
| `[robbery] hideout_escape` | `1` | Aktiviert S6.5 koordinierte Versteck- & Fahrzeugtarnungs-Flucht |
| `[robbery] probe` | `0` | Zusätzliche S6-Diagnosezeilen in `LuzHook.log` |

Zusätzlich erscheint in **F4 → Sitzung** während `RobberyPhase::LootReady` die Aktion **„Kassen-Beute nehmen“**, um eine bereite Kasse auch manuell atomar anzufordern.

---

## 5. Diagnose & Ein-PC-Tests

- **F4 → Diagnose → Überfälle & Geiseln (S6.1–S6.5):** Zeigt Phase, Fortschritt, aktive Geiseln, Gesamtbeute/geteilte Beute, abgelehnte Doppel-Claims, Versteck-Fluchten (`L/P`), Cash-Bridge-Status (`LuzHook Cash-SDK` vs. `Ledger-Fallback`) und eventuelle ausstehende Cash-Deltas.
- **CSV (`netlog-*.csv`):** Spalten `ev_rob_in,ev_rob_out`.
- **Snapshot (`diag-*.txt`):** Abschnitt `Robbery (S6.1-S6.5)`.
- **Unit-Tests (`tests/robbery.inc`):** Wire-Roundtrip für alle 10 Ops, Truncation/Fuzzing, 2-Spieler-1,5×-Fortschritt, 50/50-Teilung + Anti-Double-Loot, Geisel-Reaktionen & Timeout, S6.5 Beide-vs.-Einer-Versteck, `uint32_t`-Überlauf sowie 30-%-Paketverlust über `SimNet`.
- **Automatisierter 2-Prozess-UDP-Test (ephemerer Port `0`):**
  ```powershell
  python -I tools/test-robbery.py build/s6
  ```
- **Manueller Ein-PC-Test gegen das Spiel (Port `27332`):**
  ```powershell
  .\build\s6\Release\fakepeer.exe --listen --port 27332 --scenario robbery --verbose
  ```
