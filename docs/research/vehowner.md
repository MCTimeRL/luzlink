# GTA VI `1.0.2.1` Engine- & ABI-Befunde: S4.9 Eigene Fahrzeuge & S4.10 NPC-Autos klauen

Verifiziert per Disassembly (`python -I ..\luzhook\tools\native_handler.py`) gegen `game_scarlett_master.exe` (Build `1794606036`, VODKA) am 2026-12-13.

> **Hinweis (`OV-11`):** Bewusst separat von [fahrzeuge.md](fahrzeuge.md) abgelegt, damit parallele Arbeiten an S4.4–S4.7 konfliktfrei bleiben.

---

## 1. Verifizierte Natives (ABI, Zellenanzahl & Handler-RVAs)

| Native | Hash | Handler-RVA | Callee | Zellen / ABI | Persistenz / Hinweise |
|---|---|---|---|---|---|
| `PED::IS_PED_JACKING` | `0xE2049E25B51B006E` | `0x04BD0E20` | `0x02144C20` | 2 (`Entity -> BOOL`) | Corroborated; prüft aktives Herauszerren |
| `PED::GET_JACK_TARGET` | `0x6042CBD2AB795862` | `0x04BCB490` | `0x04BEB240` | 2 (`Entity -> Entity`) | Corroborated; liefert das Opfer-Ped (16-Byte-Handle) |
| `PED::IS_PED_BEING_JACKED` | `0x20E676EC65B6801D` | `0x04BCFCC0` | `0x02145040` | 2 (`Entity -> BOOL`) | Corroborated; prüft ob Ped gerade herausgezerrt wird |
| `PED::GET_PEDS_JACKER` | `0x93E1FB3064ED723C` | `0x04BCDCA0` | `0x04BE94B0` | 2 (`Entity -> Entity`) | Corroborated; liefert den Dieb (16-Byte-Handle) |
| `VEHICLE::SET_VEHICLE_DOORS_LOCKED` | `0xF8A2AA2669087595` | `0x04A92FE0` | `0x00FC4FD0` | 3 (`Entity, int -> void`) | **Persistent** (`1` offen, `2` gesperrt, `3` für Spieler gesperrt); keine `*_THIS_FRAME`-Lücke bei ~18 Hz (`OV-03`) |
| `VEHICLE::GET_VEHICLE_DOOR_LOCK_STATUS` | `0xB0DB962C379802EB` | `0x04A86480` | `0x04AABFF0` | 2 (`Entity -> int`) | Corroborated; liest aktuellen Lock-Status |
| `VEHICLE::_SET_VEHICLE_DOORS_LOCKED_FOR_PED` | `0x88EA2F09E464074E` | `0x04A92F30` | `0x05B355A0` | 5 (`Entity veh, Entity ped, BOOL`) | **Persistent**; sperrt gezielt den lokalen Spieler für fremde gesperrte Privatfahrzeuge (S4.9 `PersonalVehAccess::Locked`) |
| `VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY` | `0xFE1F80AD8D9CCCDA` | `0x04A94020` | `0x00F26720` | 5 (`Entity, BOOL, int, BOOL -> BOOL`) | Corroborated (**4 Argumente** in GTA VI statt 2 in GTA V; Aufruf mit `FALSE, 0, FALSE`) |
| `TASK::TASK_LEAVE_VEHICLE` | `0x5B6F41FD2C24319E` | `0x044C74A0` | `0x044E1EA0` | 9 (`Entity ped, Entity veh, int flags, Entity, Any, int`) | Corroborated; bereits in `plugin/game.cpp` produktiv im Einsatz |
| `TASK::TASK_FLEE_PED` | `0x9202831602BAE8A5` | `0x044C5260` | `0x044E8D00` | 6 (`Entity ped, Entity target, int, int`) | Corroborated (`TASK_SMART_FLEE_PED` existiert in GTA VI `1.0.2.1` nicht!); sichere Defaults `0, -1` |
| `TASK::TASK_COMBAT_PED` | `0xF8453B7B0E991B7B` | `0x044C4990` | `0x044EA980` | 8 (`Entity ped, Entity target, Hash, int, int, int`) | Corroborated (**6 Argumente** in GTA VI statt 4 in GTA V); sichere Defaults `0, 0, 16, 0` |

---

## 2. Architektur-Konsequenzen für S4.9 & S4.10

1. **Kein GTA-V-`TASK_SMART_FLEE_PED`:** In GTA VI `1.0.2.1` heißt der direkte Nachfolger `TASK::TASK_FLEE_PED(ped, target, 0, -1)` (6 Zellen, keine Managed-Pointer).
2. **S4.9 Partner-Zugriffsschutz ohne `*_THIS_FRAME`-Flackern:** `VEHICLE::_SET_VEHICLE_DOORS_LOCKED_FOR_PED(veh, localPed, TRUE)` und `VEHICLE::SET_VEHICLE_DOORS_LOCKED(veh, 2)` sind persistent und wirken lückenlos bei ~18 Hz Skript-Tickrate (`OV-03`). Bei `PersonalVehAccess::PassengerOnly` bleiben Türen offen, während S4.2 (`SeatClaim` / Auto-Redirect) und S4.3 (`DriverProtected`) den Fahrersitz hart sperren (`AccessDenied`).
3. **S4.9 Spawnen neben dem Spieler nach `SkyCam`:** Nutzt `spawnVehicle(model64, pos, headingDeg, &veh)` (64-Bit-Modellprüfung aus S3.1), setzt mit `VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(veh, FALSE, 0, FALSE)` sauber auf den Boden und wendet anschließend alle gespeicherten S4.4-Mod-Items/Preset/Schmutz an — ohne jemals GTA-VI-Blacklist-Natives (`GET_VEHICLE_COLOURS`, `SET_VEHICLE_LIVERY`, 32-Bit-`IS_MODEL_VALID`) aufzurufen.
4. **S4.10 Carjacking-Erkennung:** Kombiniert `PED::IS_PED_JACKING(me)` + `PED::GET_JACK_TARGET(me)` mit `PED::IS_PED_GETTING_INTO_A_VEHICLE(me)` + `PED::GET_VEHICLE_PED_IS_ENTERING(me, FALSE)` für fremdbesessene S3.1/S3.3-Fahrzeuge, auf deren Fahrersitz `-1` ein NPC (kein Spieler und nicht die Partner-Puppe!) sitzt. Dadurch greift `CarjackStart` sofort zu Beginn der Tür-Öffnen-Animation, sodass der Besitzer den NPC-Fahrer rechtzeitig auswirft und Sitz `-1` für den S3.1-Besitzwechsel (`Ask → Give → Confirm`) freigibt.
