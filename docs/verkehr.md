# S3.3 · Verkehr und Passanten (Gemeinsamer Nahbereich)

Stand: 2026-12-13. Masterplan: [masterplan.md](masterplan.md) S3.3 · Engine-Forschung F13:
[research/verkehr.md](research/verkehr.md) · Fundament: [S3.1 Geteilte Entities](entities.md) &
[S1.8 Bandbreite/Pacer](bandbreite.md).

---

## 1. Ziel & Betriebsmodi

Wo beide Spieler zusammen sind, sehen beide dieselben Autos (inkl. Fahrer/Insassen) und Fußgänger — ohne dass sich
doppelter Zufallsverkehr überlagert oder das S3.1-Limit (`128` Entities/Seite) für Spielerfahrzeuge, Interaktionen oder
Missions-Entities verdrängt wird.

S3.3 arbeitet in drei klar getrennten Zuständen (`PopulationMode` in `core/include/luzlink/population.h`):

1. **`Off` (nur Interaktion, S3.3a):** Bei `[world] traffic=0`, `[world] traffic_budget=0` oder ohne Verbindung gilt
   weiterhin reines Interaktions-Sharing aus S3.1 (Fahrzeuge/Passanten werden erst bei Kontakt, Schuss, Zielen oder
   Einsteigen geteilt).
2. **`NearShared` (gemeinsamer Nahbereich, S3.3b):** Sind beide Spieler mindestens `1,0 s` lang `<= 115 m` entfernt
   (`[world] traffic_radius`, Hysterese `115 m` ein / `130 m` aus, `1,5 s` Austrittshaltezeit):
   - Der **Host** übernimmt per gedrosseltem `2 Hz`-Scan (`getNearbyEntities`) eine streng budgetierte Auswahl naher
     Ambient-Fahrzeuge (samt Fahrer/Insassen) und Fußgänger in S3.1 mit niedrigster Priorität
     **`EntityPriority::Ambient`** (`< Prop < Interacted < Mission < PlayerVehicle`).
   - Der **Gast** drosselt lokale Zufallsspawns lückenlos über die in F13 verifizierten **persistenten** GTA-VI-Obergrenzen
     (`VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP`, `POPULATION::_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER` plus
     `*_THIS_FRAME`-Begleitung) und bereinigt im `2 Hz`-Takt höchstens `3` ungeteilte Nah-Ambient-Entities pro Scan
     (bevorzugt außerhalb des Blickfelds und von außen nach innen).
3. **`SplitLocal` (getrennte Gebiete, S3.3c / S9.1):** Trennen sich beide Spieler dauerhaft über `> 130 m` (oder bei
   Verbindungsabbruch / Host-Funkstille `> 4 s` / SkyCam / Pause):
   - Der **Host** gibt alle eigenen `EntityPriority::Ambient`-Einträge sauber über `EntitySync::remove` frei (beim Host
     fahren sie als normale Engine-NPCs weiter, beim Gast verschwinden die Kopien). Alle aufgestiegenen
     `Interacted`-/Missions-/Spieler-Entities bleiben unberührt.
   - Der **Gast** setzt die persistenten Dichte-Obergrenzen sofort wieder auf `1.0f` zurück — rückstandsfreier lokaler
     Verkehr ohne Flackern.

---

## 2. Protokoll & Budgetierung (`Msg::Population = 15`, StateKey `10`)

- **Kanal:** `Channel::World` (`priorityOf(Channel::World)`), StateKey `10` (`kStateKeyPopulation`,
  [richtlinien.md](richtlinien.md) §2). Host → Gast sofort bei Modus-/Flag-/Budget-Wechsel sowie als `1 Hz`-Heartbeat.
- **Drahtformat (`PopulationState`, 17 Byte, bounds-geprüft):**
  `u8 Msg::Population (15)` · `u32 timeMs` · `u8 mode (0..2)` · `u8 flags` (`SuppressVehicles`, `SuppressPeds`,
  `Congested`, `HostSuspended`) · `u8 ambientBudget (0..32)` · `u8 ambientVehicles` · `u8 ambientPeds` ·
  `u16 enterDistM (20..300)` · `u16 leaveDistM (enter..350)` · `u8 densityCapVeh (0..255)` ·
  `u8 densityCapPed (0..255)` · `u8 seq`.
- **Pacer-Skalierung & Hochprioritäts-Schutz:**
  - Harter Ambient-Deckel: max. `32` Slots (`kMaxAmbientBudget`, Standard `24`). Mindestens `32` Slots in
    `EntitySync::kPerSide (128)` bleiben stets für `Interacted`/`Mission`/`PlayerVehicle` reserviert.
  - Bei Netzstau (`Pacer::scale() < 0.95` oder `Pacer::congested()`) skaliert `effectiveBudget()` proportional herunter
    (`× scale`, bei `congested` zusätzlich `× 0.75`); überschüssige entfernteste Ambient-Entities (inkl. sitzender
    Ambient-Insassen) werden sauber zurückgegeben (`selectAmbientTrim`).
  - **Sofortiger Prioritäts-Aufstieg (`EntitySync::promote`):** Sobald ein Spieler ein Ambient-Auto betritt, anvisiert,
    anschießt, rammt oder per Besitzwechsel (`Life::Ask` → `Give`) übernimmt, steigt es sofort auf `Interacted` bzw.
    `PlayerVehicle` auf — und überlebt damit spätere Budget-Kürzungen und Trennungen.
  - **Kandidaten-Bewertung:** `selectAmbientCandidates()` priorisiert fahrende Straßenfahrzeuge nahe der Mitte zwischen
    beiden Spielern und rechnet Insassen-Slots (`1 + occupants`) vorab an, damit keine fahrerlosen Geisterautos entstehen.

---

## 3. Strikter Entity- & Hot-Reload-Schutz

Vor jeder Host-Übernahme und jeder Gast-Bereinigung greifen doppelte Sicherheitsfilter (Core-Prädikat
`canCleanGuestAmbient` + Plugin-Guards):

- **Niemals berührt:** `PLAYER_PED_ID()`, eigenes Auto (`playerCar()`), Partner-Puppe, `VI_GET_SECONDARY_PLAYER_PED()`,
  `Body::owns(e)`, `PED::IS_PED_A_PLAYER(e)`, Story-Leads (`kLeadA`/`kLeadB`), Story-`PERSCHAR`
  (`PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(e).valid()`), Missions-Entities (`IS_ENTITY_A_MISSION_ENTITY`),
  bereits geteilte S3.1-Entities (`idOf(e) != 0`), nicht-Ambient-Populations-Typen (`GET_ENTITY_POPULATION_TYPE` außerhalb
  `{1, 3, 4, 5, 6}`) sowie Fahrzeuge mit einem geschützten oder geteilten Insassen.
- **Hot-Reload (`Einfg`):** Da alle persistenten Dichte-Caps reine Float-Globals sind ([research/verkehr.md](research/verkehr.md) §2),
  setzt `SharedWorld::load()` beim Skript-Start sowie `SharedWorld::reset()` beim Verlassen/Trennen alle Caps zuverlässig
  auf `1.0f` zurück. Niemals Natives in `DllMain` oder Destruktoren.

---

## 4. Einstellungen, Diagnose & Prüfung

- **INI (`[world]` in `LuzLink.ini` & `manifests/LuzLink.luz.json`):**
  - `traffic = 1` (Nahbereichs-Verkehr & Passanten an/aus)
  - `traffic_budget = 24` (`0..32`, `0` = nur Interaktion)
  - `traffic_radius = 115` (`60..130 m`, Austritt = `radius + 15 m`, max. `145 m`)
  - `traffic_suppress = 1` (Gast-Dichte-Cap & unauffällige Nah-Bereinigung)
  - `traffic_probe = 0` (Detail-Logs in `LuzHook.log`)
- **Diagnose (S1.9):**
  - `TrafficLog` zählt `MsgKind::Population` (`pop_in,pop_out` in `netlog-*.csv`), zeigt `Verkehr` unter Zuständen/s,
    eine eigene F4-Diagnosezeile **„Verkehr & Passanten (S3.3)“** sowie den Block `Traffic & peds (S3.3)` in `diag-*.txt`.
- **Abnahme:**
  - Offline: `tests/population.inc` in `coretest.exe` (Codec-Fuzzing, 32-Bit-Zeitüberlauf, Hysterese, Pacer-Drosselung,
    Eviction/Promotion, Cleanup-Filter, 30-%-Verlust über `SimNet`, `.lzlg`-Kompatibilität).
  - Live-UDP: `fakepeer --scenario traffic` / `traffic_split` + automatisierter Zwei-Prozess-Test
    [tools/test-traffic.py](../tools/test-traffic.py).
  - Spieltests `TR01–TR06` auf Port `27329` in [live-tests.md](live-tests.md#s33-verkehr-und-passanten-port-27329-konzept).
