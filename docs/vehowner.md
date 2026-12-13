# S4.9 & S4.10 — Eigene Fahrzeuge & NPC-Autos klauen

Stand: 2026-12-13 · Baut auf S3.1 ([SharedWorld](entities.md)), S3.3 ([Verkehr](verkehr.md)), S3.4 ([Fahndung](fahndung.md)), S4.2–S4.4 ([Fahrzeuge](fahrzeuge.md)) und den Offline-Engine-Befunden in [docs/research/vehowner.md](research/vehowner.md) auf.

---

## 1. Überblick & Ziele

- **S4.9 Eigene Fahrzeuge (Garagen-Snapshot, Mitbringen nach SkyCam & Zugriffsrechte):**
  - Dein eigenes getuntes Fahrzeug (64-Bit-Modell + sämtliche S4.4-Mod-Items, Preset, Schmutz, Fenstertönung, Kennzeichentyp/-text) wird lokal in `mods\Luz\LuzLink\personal-vehicle.ini` gesichert (dein Spielstand bleibt unangetastet, S7.6-kompatibel).
  - Als Gast wird dein gespeichertes Privatfahrzeug nach dem SkyCam-Beitrittsflug auf Wunsch (`[vehicles] bring_on_join=1`) automatisch neben dir auf sicherem Boden (`VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY`) bereitgestellt, mit höchster S3.1-Priorität (`EntityPriority::PlayerVehicle` + `kDescPersonalVehicle` in `Description::flags` Bit 7) geteilt und niemals durch Ambient-Traffic verdrängt.
  - Über **F4 → Sitzung** lassen sich jederzeit **„Aktuelles Auto merken“**, **„Eigenes Fahrzeug rufen“** und der **„Privatfahrzeug-Zugriff“** umschalten:
    - **`Alle` (`Everyone`):** Partner darf frei fahren und mitfahren.
    - **`Nur Beifahrer` (`PassengerOnly`):** Partner darf einsteigen und mitfahren, aber Sitz `-1`, Auto-Takeover und Carjacking werden hart blockiert (automatische Umlenkung auf freien Beifahrersitz).
    - **`Gesperrt` (`Locked`):** Türen sind persistent für den Partner gesperrt (`VEHICLE::_SET_VEHICLE_DOORS_LOCKED_FOR_PED` + `SET_VEHICLE_DOORS_LOCKED`, `OV-03`-sicher ohne `*_THIS_FRAME`-Flackern).
- **S4.10 NPC-Autos klauen (Carjacking-Übergabe auf S3.3-Verkehrsautos):**
  - Klaut ein Spieler ein fremdbesessenes S3.1/S3.3-Verkehrsauto mit aktivem NPC-Fahrer (erkannt über `PED::IS_PED_JACKING` / `GET_JACK_TARGET` sowie `IS_PED_GETTING_INTO_A_VEHICLE` + Sitz `-1`), sendet `VehOwnerController` zuverlässig `CarjackStart` (`Ev::VehicleAction = 17`, Sub-Tag `15`).
  - Der bisherige Fahrzeugbesitzer prüft Schutzregeln (Missionen `MissionPinned`, menschliche Fahrer `PlayerDriver`, geschützte Privatfahrzeuge `PersonalLocked`), wirft bei Freigabe den NPC sauber aus Sitz `-1` (`TASK::TASK_LEAVE_VEHICLE`), löst eine authentische Reaktion gegen den Dieb aus (`TASK::TASK_FLEE_PED` für Zivilisten, `TASK::TASK_COMBAT_PED` für bewaffnete NPCs & Polizisten), stuft das Auto auf `EntityPriority::PlayerVehicle` und den NPC auf `EntityPriority::Interacted` hoch, meldet den Vorfall optional an S3.4 (`WantedController::reportCrime`, 1★ Zivil / 2★ Polizei) und öffnet ein `4,5 s` langes Driver-Yield-Fenster (`f.seats &= ~1u`), sodass der Dieb das Auto sofort per S3.1 `Ask → Give → Confirm` bei laufendem Motor übernimmt.

---

## 2. Protokoll (`Ev::VehicleAction = 17`, Sub-Tags `15..18`)

Teilt sich den reservierten Slot `Ev::VehicleAction = 17` kollisionsfrei mit S4.2/S4.3 (`Sub-Tags 1..7`) und S4.5/S4.6 (`Sub-Tags 8..14`). Festes 16-Byte-Wire-Format (`core/include/luzlink/vehowner.h` / `core/src/vehowner.cpp`):

| Offset | Typ | Feld | Bedeutung |
|---|---|---|---|
| `0` | `uint8` | `Msg::Event` | `7` |
| `1` | `uint8` | `Ev::VehicleAction` | `17` |
| `2` | `uint8` | `op` | `15` `CarjackStart`, `16` `CarjackAck`, `17` `PersonalVehSync`, `18` `PersonalVehDismiss` |
| `3` | `uint8` | `flags` | Bit 0 `Denied`, Bit 1 `ReportCrime` (alle übrigen Bits müssen `0` sein) |
| `4..5` | `uint16` | `vehId` | S3.1-Fahrzeug-`NetId` (`!= 0` bei `CarjackStart` / `CarjackAck`) |
| `6..7` | `uint16` | `driverId` | S3.1-`NetId` des NPC-Fahrers (`0`, falls ungeteilter lokaler Insasse) |
| `8..11` | `uint32` | `seq` | Monotone Sequenznummer |
| `12` | `uint8` | `param` | `PersonalVehAccess` (`0..2`) bei `PersonalVehSync` bzw. `CarjackDenyReason` (`0..6`) bei `Denied` |
| `13` | `uint8` | `reaction` | `CarjackReaction` (`0` None, `1` Flee, `2` Combat, `3` CopCombat) |
| `14..15` | `uint8[2]` | `reserved` | Müssen beide `0` sein (harte Validierung gegen Junk-Pakete) |

Zusätzlich trägt `Description::flags` Bit 7 (`kDescPersonalVehicle = 1u << 7`) die Markierung direkt in S3.1 `Life::Create` und `Life::Update`.

---

## 3. Einstellungen (`LuzLink.ini` `[vehicles]` & Manifest)

| Schlüssel (`[vehicles]`) | Standard | Wirkung |
|---|---|---|
| `personal` | `1` | Eigenes Fahrzeug als S4.9-Privatfahrzeug (`kDescPersonalVehicle`) markieren & Zugriffsrechte synchronisieren |
| `bring_on_join` | `1` | Gespeichertes Privatfahrzeug nach dem Gast-SkyCam-Beitrittsflug automatisch neben dir bereitstellen |
| `personal_access` | `0` | Partner-Zugriff: `0` Alle, `1` Nur Beifahrer, `2` Gesperrt |
| `carjack` | `1` | S4.10 NPC-Auto-Klauen & S3.3-Besitzübergabe synchronisieren |
| `carjack_wanted` | `1` | Geklaute Polizei-/Zivilfahrzeuge aus S3.3 an S3.4 (`WantedController::reportCrime`) melden |
| `owner_probe` | `0` | Ausführliches S4.9/S4.10-Ereignis-Logging nach `LuzHook.log` |

---

## 4. Diagnose, UI & Ein-PC-Tests

- **F4 → Sitzung:** Aktionen **„Aktuelles Auto merken“**, **„Eigenes Fahrzeug rufen“** und **„Privatfahrzeug-Zugriff“**.
- **F4 → Diagnose:** Zeile **„Eigene Autos & Klauen (S4.9/S4.10)“** zeigt aktive Privatfahrzeug-ID/Zugriff, abgeschlossene Carjackings und blockierte Fremdzugriffe.
- **`diag-*.txt` & CSV:** Eigener Block `Personal & Carjack (S4.9/S4.10)` in `diag-*.txt`; Events werden über `EvKind::VehicleAction` in `ev_veh_in,ev_veh_out` gezählt.
- **`fakepeer` & automatisierter 2-Prozess-Test:**
  - Ein-PC-Spieltest (Port `27327`):
    - `fakepeer --listen --port 27327 --scenario carjack --verbose`
    - `fakepeer --listen --port 27327 --scenario personal --verbose`
  - Automatisierter Zwei-Prozess-UDP-Test (freier Port `0`, LAN + 15 % DSL-Verlust): `python -I tools/test-vehowner.py build/s4910`
  - Spieltest-Checkliste: [VH07–VH12 in docs/live-tests.md](live-tests.md#s49--s410-eigene-fahrzeuge--npc-autos-klauen-port-27327-konzept)
