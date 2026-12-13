# Fahrzeuge: Mitfahren, Fahrerwechsel, Aussehen, Schaden, Licht/Hupe & Fahrzeugarten (S4.2–S4.7)

Aufbauend auf **S3.1** (Geteilte Entities) und **S4.1** (Fahren) decken **S4.2 bis S4.7** den gesamten Fahrzeug-Lebenszyklus im Koop über ein gemeinsames, kollisionsfreies Protokoll ab:

- **S4.2 Mitfahren & Drive-by** ([vehicles.h](../core/include/luzlink/vehicles.h) · [plugin/vehicles.cpp](../plugin/vehicles.cpp)): Automatisches Umleiten beim Einsteigen an partner-gefahrenen S3.1-Autos auf freie Beifahrersitze (`Ev::VehicleAction = 17` Sub-Tags `1..4`: `SeatClaim`, `SeatGrant`, `SeatDeny`, `SeatRelease`), Fahrersitz-Schutz (`DriverProtected`), ruhigere Mitfahrt (`14 m`-Snap-Schwelle) und Drive-by-Schüsse ohne Eigenkollision (`SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY`).
- **S4.3 Fahrerwechsel und Besitz** ([vehicles.h](../core/include/luzlink/vehicles.h) · [plugin/vehicles.cpp](../plugin/vehicles.cpp)): Kooperativer Fahrersitz-Tausch (`Ev::VehicleAction = 17` Sub-Tags `5..7`: `DriverSwapAsk`, `DriverSwapAccept`, `DriverSwapDeny`) und nahtlose S3.1-Besitzübergabe (`Ask → Give → Confirm`) bei leerem Fahrersitz mit Erhalt von laufendem Motor (`kVehFlagEngineOn`), Handbremse und Geschwindigkeit.
- **S4.4 Aussehen:** Live-2-Hz-Überwachung auf eigenen Spielerfahrzeugen (`Life::Update` ohne Respawn für Preset, bis zu 128 Mod-Items und Schmutz `[0..1]`), immer angewandter Schmutzpegel auch auf Serienfahrzeugen sowie abwärtskompatibel vorbereitetes optionales `plateText`-Feld (`kDescHasPlateText`, max. 8 ASCII-Zeichen, `0 B` wenn leer).
- **S4.5 Schaden & Explosionen (beidseitig):** Synchronisiert Motor-/Karosserie-/Tank-LP, platte Reifen (inkl. Felge), geplatzte Scheiben, abgerissene Türen und Explosionen — **beidseitig**: auch ein Nicht-Besitzer kann Reifen zerschießen, Scheiben einschlagen oder eine geteilte Fahrzeugkopie sprengen und meldet neue Schäden zuverlässig an den Besitzer zurück (mit Echo-Sperre, Replay-Schutz und Explosions-Latch gegen Kettenreaktionen).
- **S4.6 Licht, Fernlicht, Blinker, Hupe & Türen:** Verifiziertes RAGE-VI-Lichtkanal-Hashsystem (`0xC6A2C4F2` Scheinwerfer, `0xE3A0BAC9` Fernlicht, `0xE91D4563` Blinker links, `0xF9C8D7FC` Blinker rechts), Hupe (`_IS_PED_PRESSING_HORN` → `_PLAY_VEHICLE_HORN_FOR_DURATION` / `_STOP_VEHICLE_HORN`) sowie manuell geöffnete Türen, Motorhaube (`4`) und Kofferraum (`5`).
- **S4.7 Alle Fahrzeugarten:** Gecachte 64-Bit-Modellklassifikation (`Car`, `Bike`, `Bicycle`, `Quad`, `Boat`, `Jetski`, `Heli`, `Plane`) mit typ-spezifischen Physik-, Snap- und Extrapolationsprofilen, Heli-Rotordrehzahl (`SET_HELI_BLADES_SPEED`), Flugzeug-Fahrwerk (`GET_LANDING_GEAR_STATE` / `CONTROL_LANDING_GEAR`) und Bootsanker (`IS_BOAT_ANCHORED` / `SET_BOAT_ANCHOR`).

Alle binär verifizierten Native-Hashes und ABIs aus `game_scarlett_master.exe` (`1.0.2.1` Build `1794606036`) stehen in [docs/research/fahrzeuge.md](research/fahrzeuge.md).

---

## 1. Protokoll & Koexistenz mit S4.2/S4.3

Kern-Logik: [vehdetail.h](../core/include/luzlink/vehdetail.h) · [vehdetail.cpp](../core/src/vehdetail.cpp)  
Plugin-Brücke: [plugin/vehdetail.h](../plugin/vehdetail.h) · [plugin/vehdetail.cpp](../plugin/vehdetail.cpp)

| Kanal / ID | Reservierter Slot | Größe / Rate | Zweck |
|---|---|---|---|
| **`Msg::VehicleDetail`** | `12` (`StateKey 7`, `Channel::Vehicle`) | 23 B fix (`5 Hz` bei Änderung, `1 Hz` Heartbeat) | `VehicleDetailState`: `netId`, `VehicleKind`, Motor-/Karosserie-/Tank-LP, Bitmasken für Reifen (`tyreBurstMask`, `tyreRimMask`), Scheiben (`windowBrokenMask`), Türen (`doorOpenMask`, `doorBrokenMask`), `detailFlags` (Licht, Fernlicht, Blinker L/R, Hupe, Anker, Explodiert, 3-Bit-Fahrwerk `0..4`, Cabrio-Dach), `rotorSpeed`, `damageEpoch` |
| **`Ev::VehicleAction`** | `17` (**Sub-Tags `8..14`**) | 19 B zuverlässig | `VehicleDetailAction`: `8 = Horn`, `9 = DoorToggle`, `10 = TyreBurst`, `11 = WindowSmash`, `12 = DoorBreak`, `13 = VehicleExplode`, `14 = DamageDelta` (Sub-Tags `1..7` bleiben vollständig frei für S4.2/S4.3 `vehicles.h`!) |
| **`Ev::Entity` (`Life::Update`)** | `11` (S3.1) | variabel (`0 B` Zusatz bei leerem Kennzeichen) | S4.4: `Description` um optionales `plateText` (`kDescHasPlateText`, max. 8 ASCII-Zeichen) erweitert; 2-Hz-Live-Watcher auf eigenem Spielerfahrzeug |

---

## 2. Beidseitiger Fahrzeugschaden (S4.5) ohne Echo-Schleifen

1. **Besitzer → Partner (`kVehDetailActFromOwner = 1`):**
   - Der Fahrzeugbesitzer pollt eigene Fahrzeuge mit bis zu `5 Hz` (`< 0,2 ms`/Tick durch Round-Robin-Budget: eigenes Auto + max. 4 weitere Fahrzeuge) und sendet `Msg::VehicleDetail` sowie zuverlässige Kanten (`Horn`, `DoorToggle`, `TyreBurst`, `WindowSmash`, `DoorBreak`, `VehicleExplode`).
2. **Nicht-Besitzer → Besitzer (`kVehDetailActFromOwner = 0`, `[vehicles] remote_damage=1`):**
   - Geteilte Fahrzeugkopien bleiben lokal schadensfähig (`SET_ENTITY_INVINCIBLE(FALSE)`, `SET_VEHICLE_TYRES_CAN_BURST(TRUE)`).
   - Erkennt der Nicht-Besitzer außerhalb der `600 ms`-Echo-Sperre (`echoSuppressMs`) einen neuen platten Reifen, eine neue zerstörte Scheibe, eine abgerissene Tür, eine Explosion oder einen deutlichen LP-Abfall (`>= 75 LP`), meldet er das Ereignis zuverlässig (gedrosselt auf max. `4/s`) an den Besitzer zurück.
   - Der Besitzer prüft Sequenznummer (Replay-Schutz), Explosions-Latch (maximal eine Explosion pro `NetId` bis zur Reparatur) und Monotonie (kein gespooftes Heilen), wendet den Schaden auf sein echtes Fahrzeug an und bestätigt autoritativ zurück.

---

## 3. Fahrzeugtyp-Profile (S4.7)

Die 64-Bit-Modellprüfung (`IS_THIS_MODEL_A_*` über volle 64-Bit-`lh::invoke`-Zelle, einmalig pro Modell gecacht) steuert sowohl `SharedWorld::followEntity` (S3.1) als auch `Puppet::applyVehicle` (S4.1 / F9 / `.lzlg`):

| `VehicleKind` | Snap-Schwelle | Extrapolation | Z-Korrektur | Besonderheiten |
|---|---|---|---|---|
| `Car` | `8 m` (`14 m` Mitfahrer) | `250 ms` | `1.0×` | Volle Türen `0..5`, Scheiben `0..5`, Reifen `0..7`, Licht/Fernlicht/Blinker/Hupe |
| `Bike` / `Bicycle` / `Quad` | `6–8 m` | `200–250 ms` | `1.0×` | Neigung (`rot.y`) erhalten, keine unnötigen Tür-/Scheiben-Abfragen, `2`/`4` Reifen |
| `Boat` / `Jetski` | `9–10 m` | `280–300 ms` | **`0.35×`** | Sanfte Wellen-Z-Führung gegen Auftriebs-Kampf, keine Handbremse, `SET_BOAT_ANCHOR` |
| `Heli` | **`16 m`** | **`350 ms`** | `1.0×` | Bis `35°`/Frame Lagekorrektur, keine Handbremse, `SET_HELI_BLADES_SPEED` |
| `Plane` | **`28 m`** | **`450 ms`** | `1.0×` | Hohe Luftgeschwindigkeit bis `300 m/s`, `35°`/Frame, `CONTROL_LANDING_GEAR` |

---

## 4. Einstellungen (`[vehicles]`), Diagnose & Reproduzieren

- **INI / Manifest (`[vehicles]`):** `damage`, `remote_damage`, `lights_horn`, `type_profiles`, `live_appearance`, `detail_probe` (alle mit 100 % `i18n.de`-Übersetzung in `manifests/LuzLink.luz.json` und Laufzeitschaltern in **F4 → Einstellungen**).
- **Diagnose:** **F4 → Diagnose → `Fahrzeugdetails & Typen (S4.4–S4.7)`**, Zeile `Fahrzeugdetails` unter `Pakete je Typ`, Abschnitt `VehicleDetails (S4.4-S4.7)` in `diag-*.txt` sowie CSV-Spalten `veh_detail_in,veh_detail_out` (additiv neben `ev_veh_in,ev_veh_out`).

```powershell
# Isolierter Build & komplette Test-Suite in build/s44
cmake -S . -B build/s44 -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="../luzhook"
cmake --build build/s44 --config Release
powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/s44

# Automatisierter 2-Prozess-UDP-Test (ephemerer Port 0, 10 % Verlust, beidseitiger Schaden & Boot/Heli/Flugzeug)
python -I tools/test-vehdetail.py build/s44

# Manuelle fakepeer-Szenarien auf dem reservierten Fahrzeug-Port 27327
.\build\s44\Release\fakepeer.exe --listen --port 27327 --scenario veh_damage --verbose
.\build\s44\Release\fakepeer.exe --listen --port 27327 --scenario veh_types --verbose
```

## S4.1+, S4.2+ und S4.8

Bei einer geteilten Fahrt startet die eigene Beifahrerpuppe unter 3 m/s einmal den Tür-Task. Nach 3.500 ms oder ab 3 m/s setzt LuzLink sie direkt auf den freien Zielsitz. Ein abgeschlossener Einstieg bleibt unberührt. Beim umgeleiteten lokalen Einstieg setzt der Fallback zusätzlich eine gültige Sitzfreigabe zur laufenden Anfrage und einen weiterhin aktiven Einstieg voraus. Fahrerwechsel laufen separat. Eigene Puppen erhalten Abwurfschutz, geliehene Story-Figuren bleiben ausgenommen.

Der Fahrer sendet bei gemeinsamem Sitz im von ihm kontrollierten Fahrzeug über `Ev::VehicleAction` (17), Sub-Tag 19. Die zehn Bytes enthalten Msg, Ev, Tag, NetId (u16), Sequenz (u32) und Senderindex (u8, 255 ohne Sender). Abfrage höchstens viermal pro Sekunde, Auffrischung nach drei Sekunden. Nur der Mitfahrer im passenden Fahrzeug löst den Index lokal auf. Nach 6,5 Sekunden ohne gültiges Update, beim Aussteigen oder Rollenwechsel entfällt der Override. Die Diagnose zählt Versand, Empfang und erfolgreiche Aufrufe. CSV ergänzt `radio_in,radio_out`. Keine neuen Einstellungen oder Änderungen am Aufnahmeformat.

Ein Anhänger oder abgeschlepptes Fahrzeug erhält eine eigene S3.1-NetId. Bei gesetztem Bit 5 der Fahrzeugflags folgt die NetId des Zugfahrzeugs (u16) auf die Flags in Create, Give und Zustand. Die Kopie übernimmt die eigene Bewegung und zusätzlich die Positionsabweichung des interpolierten Zugfahrzeugs unter 6 m bei einem Gespannabstand unter 35 m. Ohne Anker bleibt der unabhängige Strom maßgebend. Es wird kein zweites physisches Gelenk erzeugt. Beide Seiten brauchen für Gespanne den erweiterten Decoder. Alte Aufnahmen ohne Zusatz bleiben lesbar.

Prüfung mit `python -I tools/test-vehicles.py build/s48`. Das erweiterte Szenario `passenger` nutzt einen zweiten Sultan als abgeschlepptes Testfahrzeug und prüft das Lösen beim Fahrerwechsel. [ABI und E04](research/fahrzeuge.md) und [Spieltests](live-tests.md).
