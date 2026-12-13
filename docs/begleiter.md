# S12.4* · Autonomer Begleiter-`fakepeer`

Stand 13.12.2026 · Bauordner `build/s124` · [Engine-/Test-Checkliste](live-tests.md#s124-s126-s128--s129--begleiter-fakepeer-desync-selbstheilung--verteilung-port-27315)

Startet man `fakepeer` ohne spezielles `--scenario` (oder mit `--scenario companion`), klebt der Bot nicht mehr starr im 4-m-Abstand an jeder Bewegung, sondern agiert als eigenständiger zweiter Spieler (`core/include/luzlink/companion.h`, `core/src/companion.cpp`). Das alte 4-m-Spiegel-Echo bleibt explizit über `fakepeer echo` bzw. `fakepeer --scenario echo` vollständig erhalten; alle 28 bestehenden `--scenario <name>`-Automatiktests bleiben unangetastet.

## Verhalten (`CompanionBrain`)

1. **Entspanntes Stehen im Nahbereich (`< 20 m`, `--leash <m>`):**
   - Solange du dich im Umkreis von `20 m` bewegst, bleibt der Begleiter ruhig an seinem eigenen Platz (`Move::Still`), spiegelt keine Schritte/Sprünge und dreht Kopf/Blick über **S2.5** (`CombatState::aim`) natürlich in deine Richtung.
2. **Brotkrumen-Nachlauf (`>= 20 m → <= 3,2 m` Hysterese):**
   - Zeichnet alle `~1,5 m` echte begehbare Bodenpunkte (inkl. Bodenhöhe `z`, max. `256` Wegpunkte) auf und folgt ihnen um Ecken, Treppen und Türen statt per Luftlinie durch Wände.
   - Geschwindigkeitsstufen: `> 32 m` `Move::Sprint` (`7,2 m/s`), `6..32 m` `Move::Run` (`4,5 m/s`), `3,2..6 m` `Move::Walk` (`1,6 m/s`), `Move::Swim` im Wasser, Notfall-Nachzug erst bei extremem Teleport `> 250 m`.
3. **Echtes S4.2-Mitfahren in geteilten Fahrzeugen:**
   - Steigst du in ein geteiltes S3.1-Fahrzeug ein (`sharedVehicle && vehicle != 0`), läuft der Begleiter bis auf `<= 4,5 m` ans Auto, schickt einen echten `Ev::VehicleAction::SeatClaim` (`kVehActFallbackAny`), wartet auf dein `SeatGrant` und fährt ruhig als Beifahrer mit (`sharedVehicle = true`, kein zweites Geister-Spiegelauto).
   - Nach deinem Aussteigen schickt er nach `600 ms` `SeatRelease`, steigt neben der Beifahrertür aus und wartet wieder eigenständig.
4. **Kooperatives Mitspielen:**
   - Nimmt **S4.3-Fahrerwechsel** (`DriverSwapAsk` → `DriverSwapAccept`) an und hält das Auto an.
   - Belebt dich bei **S5.8-Niederschlag** automatisch wieder (läuft zu dir, schickt `ReviveStart` → `2 s` → `ReviveComplete`).
   - Folgt durch **S9.2-Innenräume** (`Ev::Presence` `InteriorEnter` / `InteriorRoomChange` / `InteriorExit`), antwortet im Chat (`re: ...`) und unterstützt optional im Gefecht mit **`--assist-combat`**.

## Aufruf & Prüfung

```powershell
# Neuer Standardmodus (autonomer Begleiter, Port 27315):
.\build\s124\Release\fakepeer.exe --listen --port 27315 --verbose

# Optional engerer Radius & Gefechtsunterstützung:
.\build\s124\Release\fakepeer.exe --listen --port 27315 --leash 15 --assist-combat --verbose

# Altes 4-m-Spiegel-Echo (für Spiegeltests erhalten):
.\build\s124\Release\fakepeer.exe --listen --port 27315 --scenario echo --verbose

# Automatisierte 2-Prozess-UDP-Prüfung (ephemerer Port 0):
python -I tools/test-companion.py build/s124
```
