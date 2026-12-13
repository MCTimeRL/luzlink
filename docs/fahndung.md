# S3.4 Polizei und Fahndung (Realistische Koop-Fahndung)

Stand: 2026-12-13 · Protokoll 5 (`Ev::Wanted = 20`, INI `[world]`, Spieltest-Port `27329`, Engine-Belege in [research/fahndung.md](research/fahndung.md)).

---

## 1. Leitidee: Realistisch statt globaler Zwangs-Fahndung

In einem offenen Story-Koop mit unabhängigen Wegen (S9.1) wäre es unrealistisch, wenn Jason in Vice City eine Bank ausraubt und Lucia 800 m entfernt am Strand plötzlich ebenfalls 4 Sterne bekommt. Deshalb arbeitet S3.4 standardmäßig im **Nahbereichs-Modus (`WantedMode::Proximity`)**:

| Situation | Verhalten von LuzLink (Standard: `wanted_mode=1`, `wanted_radius=120 m`) |
|---|---|
| **Weit auseinander (`> 120 m`)** | **Unabhängig:** Begeht einer ein Verbrechen, erhält **nur er** Fahndungssterne und lokale Polizei. Der andere bleibt bei `0★` (bzw. bei seiner eigenen unabhängigen Fahndung). Es wird kein `Ev::Wanted` gesendet, und der lokale Polizei-Dispatch des Gasts bleibt voll aktiv. |
| **Zusammen Verbrechen begehen (`<= 120 m` oder im selben Fahrzeug)** | **Gekoppelt (Host-Autorität):** Steigen die Sterne bei Host oder Gast in Reichweite (oder sitzen beide im selben Auto), koppeln sich beide in eine **gemeinsame Fahndung**. Gast-Taten gehen als `CrimeReport` an den Host; der Host setzt die verbindliche Sternstufe und teilt sie per `Ev::Wanted` (`State`) mit. |
| **In eine laufende Schießerei einsteigen** | Hat ein Spieler bereits aktive Fahndung (`spotted`, nicht versteckt) und der Partner kommt in unmittelbare Nähe (`<= min(Radius * 0,45, 55 m)`) für **2 s** oder steigt ins Fluchtauto ein, wird er als Komplize gekoppelt. |
| **Gemeinsame Flucht & Abhängen** | Bleiben beide zusammen, führt der Host die Fahndung: Der Gast unterdrückt eigene doppelte Streifen-Spawns, der Host teilt seine aktiven Streifenwagen und Polizisten automatisch über **S3.1** und macht die Gast-Puppe per **F5** zum Ziel der Host-Polizei. Hängt der Host die Polizei ab (`0★`), verschwinden die Sterne bei **beiden** gleichzeitig. |
| **Während einer Verfolgung trennen (`> Radius + 60 m` = `180 m` für `3 s`)** | **Sauberes Entkoppeln ohne Exploit:** Beide entkoppeln sich in getrennte Verfolgungen, **behalten aber jeweils ihre aktuellen Sterne** (kein kostenloses Löschen durch Wegfahren!). Beim Gast wird der lokale Polizei-Dispatch sofort wieder eingeschaltet, sodass jeder allein entkommen muss. |
| **Klassischer Modus / Aus** | Über `F4 → Einstellungen → Fahndungs-Sync` oder `[world] wanted_mode` umschaltbar auf `Immer gemeinsam` (`2`) oder `Aus` (`0`). |

---

## 2. Protokoll (`Ev::Wanted = 20`)

Alle Fahndungsnachrichten laufen geordnet und zuverlässig über den S1.2-Ereigniskanal (`core/include/luzlink/wanted.h`, `core/src/wanted.cpp`), exakt 28 Bytes festes, bounds-geprüftes Format:

| Feld | Typ | Bedeutung |
|---|---|---|
| `Msg::Event`, `Ev::Wanted` | `uint8_t`, `uint8_t` | `7`, `20` (reserviert laut [richtlinien.md](richtlinien.md) §2.2) |
| `op` | `uint8_t` | `0 = State` (Host → Gast), `1 = CrimeReport` (Gast → Host), `2 = Decouple` (Trennung / Aus) |
| `stars` | `uint8_t` | `0..6` (hart geprüft `<= 6`) |
| `flags` | `uint8_t` | `Coupled (1<<0)`, `Spotted (1<<1)`, `Clear (1<<2)`, `SharedVehicle (1<<3)`, `BringingHeat (1<<4)`, `HasCrimePos (1<<5)` |
| `mode` | `uint8_t` | Host-Richtlinie `0 = Off`, `1 = Proximity`, `2 = Always` |
| `radiusM` | `uint16_t` | Host-Kopplungsradius `40..400 m` (oder `0` = unverändert) |
| `seq` | `uint32_t` | Monotone Sequenznummer gegen verspätete/veraltete Pakete |
| `timeMs` | `uint32_t` | Sender-Zeitstempel |
| `crimePos` | `3 × int32_t` | Tat-/Sichtungsort in 1-cm-Quantisierung (`|pos| <= 50.000 m`) |

**Sicherheit & Robustheit:**
- **Defense-in-Depth beim Host:** Ein `CrimeReport` des Gasts wird im `Proximity`-Modus auch serverseitig gegen Abstand (`<= radiusM`), Tatort-Abstand und gleiches Fahrzeug geprüft; zu weit entfernte Meldungen werden abgewiesen (`crimesIgnoredFar`).
- **Kein ungewolltes Löschen:** Ein `Clear` des Hosts löscht die Sterne beim Gast **nur**, wenn der Gast tatsächlich gekoppelt war — ein weit entfernter Gast mit eigener Fahndung behält seine Sterne.
- **Selbstheilung beim gekoppelten Gast:** Da beim gekoppelten Gast keine eigenen Polizeistreifen spawnen, kann der lokale GTA-VI-Timer versuchen, die Sterne vorzeitig abzubauen, während der Host noch im Gefecht steht. Solange die Kopplung aktiv ist, hält `WantedSync` die Gast-Sterne auf `authStars` synchron, bis der Host `Clear` oder `Decouple` meldet.

---

## 3. Spielanbindung (`plugin/wanted.h/cpp` & `plugin/shared.cpp`)

Alle verwendeten Natives wurden vorab offline an `game_scarlett_master.exe` (`1.0.2.1`) verifiziert ([research/fahndung.md](research/fahndung.md)):

1. **Keine doppelten Streifen beim Gast:** Während `coupled && stars > 0` setzt der Gast persistent `PED::SET_CREATE_RANDOM_COPS(FALSE)` sowie auf dem aktiven Wanted-Incident (`LAW::_GET_WANTED_INCIDENT_FOR_PED(me, 0, FALSE)`) `PLAYER::SET_DISPATCH_COPS_FOR_PLAYER(incidentId, FALSE)` und `LAW::_SET_INCIDENT_DISPATCH_ENABLED(incidentId, FALSE)`. Beim Entkoppeln, Fahndungsende oder Verlassen der Sitzung wird alles sauber auf `TRUE` zurückgesetzt.
2. **Host teilt aktive Polizei über S3.1:** Solange `wanted_.shouldShareCops()` aktiv ist (`coupled && stars > 0 && wanted_cops=1`), übernimmt der Host im bestehenden 5-Hz-Umgebungsscan von `SharedWorld` (ohne zusätzlichen `GET_PED_NEARBY_*`-Aufruf!) nahe Streifenwagen (`_IS_LAW_ENFORCEMENT_VEHICLE` / `IS_VEHICLE_SIREN_ON`, max. 4/Scan bis 110 m, inkl. Insassen) und Polizisten (`_IS_PED_A_COP` / im Kampf mit Spieler oder Puppe, max. 6/Scan bis 85 m). Story-Leads, `Body::owns()` und Puppe bleiben streng geschützt.
3. **Host-Polizei greift auch den Partner an (F5):** Solange `coupled && stars > 0 && wanted_target_peer=1`, sichert der Host die bisherige Relationship-Gruppe der Gast-Puppe (`GET_PED_RELATIONSHIP_GROUP_HASH`) und weist ihr am konkreten Ped-Handle die Gruppe von `PLAYER_PED_ID()` zu (`SET_PED_RELATIONSHIP_GROUP_HASH`). Beim Ende der Fahndung, Entkoppeln oder vor `puppet_.destroy()` wird die ursprüngliche Gruppe wiederhergestellt — Story-`PERSCHAR` bleiben unberührt.
4. **S5.6 / S6.1-Anbindung:** `WantedController::reportCrime(minStars, crimePos, now)` stellt eine direkte Schnittstelle bereit, über die kommende Säulen (Treffer auf geteilte NPCs/Cops in S5.6, Explosionen S3.7, Ladenüberfälle S6.1) Taten sofort einspeisen können.

---

## 4. Einstellungen (`[world]` in `LuzLink.ini` & `LuzLink.luz.json`) & Diagnose

| Schlüssel (`[world]`) | Standard | Wirkung |
|---|---|---|
| `wanted_mode` | `1` | `0` = Aus (unabhängig), `1` = Nahbereich (realistisch), `2` = Immer gemeinsam |
| `wanted_radius` | `120` | Kopplungsradius in Metern (`40..400 m`, Trennungs-Hysterese `+60 m`) |
| `wanted_cops` | `1` | Host teilt aktive Polizisten & Streifenwagen über S3.1 |
| `wanted_target_peer` | `1` | Host weist Partner-Puppe Spieler-Relationship-Gruppe zu (F5) |
| `wanted_probe` | `0` | Ausführliches Log in `LuzHook.log` |

- **F4 → Einstellungen → Welt & Polizei (S3.4):** Modus (`Aus` / `Nahbereich (Realistisch)` / `Immer gemeinsam`) und Radius (`80 / 120 / 180 / 250 m`) live umschaltbar.
- **F4 → Diagnose → Fahndung & Polizei (S3.4):** Zeigt Modus, Radius, `Gekoppelt`/`Unabhängig`, Sterne (autoritative vs. lokale), Entfernung, Gast-Dispatch-Status, Host-Polizei-Sharing, F5-Status und Ereigniszähler (`Stand`, `Taten`, `fern ignoriert`, `Trennung`).
- **S1.9 CSV & Bericht:** Spalten `ev_wanted_in,ev_wanted_out` in `netlog-*.csv` sowie eigener Block `Wanted (S3.4): ...` in `diag-*.txt`.

---

## 5. Offline- & Loopback-Prüfung

- **Core-Tests (`tests/wanted.inc` in `coretest.exe`):** Wire-Roundtrip, Truncation, Trailing Bytes, Out-of-Range, Fuzzing, Fern-Isolation (450 m), Nah-Kopplung & Eskalation (25 m), gemeinsames Abhängen, Trennungs-Hysterese ohne Stern-Verlust, Einstieg in laufende Schießerei vs. Verstecken, gleiches Fahrzeug, `Always`/`Off`, 32-Bit-Zeitüberlauf und 30-%-Paketverlust über verschlüsseltes `Link` + `SimNet` + CSV-Zähler.
- **`fakepeer` (`--scenario wanted`):** Unterstützt `--wanted-mode off|proximity|always`, `--wanted-radius M`, `--wanted-stars 0..6` und `--wanted-crime 1..6`.
- **Automatisierter 2-Prozess-UDP-Test (`tools/test-wanted.py`, ephemerer Port `0`):** Prüft alle vier Hauptfälle Ende-zu-Ende über echtes verschlüsseltes UDP (`together_cycle`, `guest_crime_nearby`, `far_apart_independent`, `always_mode_far`).
