# S3.8: Tiere & Wildtiere (Wildlife)

Stand: 2026-12-13 · Protokoll 5 · Nutzt S3.1 (`Msg::Entity = 9`, `Ev::Entity = 11`) & S3.3 (`Msg::Population = 15`), INI `[world]`, Testport `27329`.
Engine- & Disassembly-Belege: [docs/research/tiere.md](research/tiere.md).

---

## 1. Ziel & Einbettung in S3.1 / S3.3

Alligatoren, Hunde, Vögel und weitere Wildtiere in GTA VI sind intern `CPed`-Instanzen (`Thing::Ped`). S3.8 integriert sie ohne neue Protokoll-IDs direkt in die bestehende S3.1- und S3.3-Pipeline:

- **Gleichberechtigte Nahbereichs-Teilung (S3.3):** Im `NearShared`-Modus werden nahe Umgebungstiere ohne künstlichen Sonderdeckel gleichberechtigt neben Passanten in das S3.3-Ambient-Kontingent (`<= 32` Slots) aufgenommen und beim Gast im Nahbereich sauber mitbereinigt.
- **Sofortige Interaktions- & Gefahren-Übernahme (S3.1):** Gefährliche Tiere (`ENTITY::_GET_IS_DANGEROUS_ANIMAL` im Umkreis `<= 35 m`), angreifende Tiere (`IS_PED_IN_COMBAT`), sowie beschossene, angezielte oder angefahrene Tiere steigen jederzeit — auch wenn S3.3 ausgeschaltet oder im `SplitLocal`-Modus ist — auf `EntityPriority::Interacted` auf.

---

## 2. Protokoll-Erweiterungen (ohne neue Msg-/Ev-IDs)

- **`Description::flags` (`core/include/luzlink/entities.h`):**
  - `kDescAnimal` (`1 << 3`): kennzeichnet ein nicht-menschliches Tier-Ped.
  - `kDescDangerousAnimal` (`1 << 4`): Raubtier / gefährliches Tier (Alligator, angreifender Hund etc.).
  - `kDescLargeAnimal` (`1 << 5`): Großtier (Abgrenzung zu Kleintieren & Vögeln).
- **`EntityFrame::pedFlags`:**
  - `kPedFlagAnimalAlerted` (`1 << 6`): alarmiertes / angreifendes / fliegendes Tier.
  - `kPedFlagOnFire` (`1 << 7`): brennendes Ped/Tier (Brücke zu S3.7).
- **Wire- & Sanitizer-Schutz (`core/src/entities.cpp`, `core/src/wire.cpp`):**
  - `sanitizeDescription` entfernt bei `kDescAnimal` alle menschlichen Outfit-/Kit-Felder (`outfitHash`, `appearanceHash`, `kits`, `kDescHasPedKits`).
  - `readEntity` weist ungültige Kombinationen ab (z. B. Tier-Flags auf `Thing::Vehicle`, `kDescDangerousAnimal` ohne `kDescAnimal`, oder `kDescAnimal` zusammen mit `kDescHasPedKits`).

---

## 3. Tiergerechte Behandlung im Plugin (`plugin/shared.cpp`)

1. **Sichere Erkennung:** Nutzt das offline verifizierte, fail-closed arbeitende `ENTITY::GET_IS_ANIMAL` (`0x0BAB99D665EFF0E3`) statt `!IS_PED_HUMAN` (da `IS_PED_HUMAN` bei ungültigen Handles `TRUE` liefert).
2. **Kein Outfit-/Gesten-Overhead:** Auf Tieren werden niemals `_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED`, `applyPedOutfitKits` oder `TASK_HANDS_UP` aufgerufen.
3. **3D-Flugführung für Vögel:** Bei Tieren mit vertikaler Bewegung (`|vel.z| > 0,4 m/s`) oder Kleintieren mit Höhenversatz nutzt `SharedWorld::followEntity` direkte 3D-Positions-/Geschwindigkeits- und Rotationsführung statt bodengebundener `TASK_GO_TO_COORD_ANY_MEANS`-Aufrufe.
4. **S3.3-Schutz (`OV-07`):** Die Gast-Ambient-Bereinigung schont weiterhin Innenraum- und Scenario-Peds (Laden-Kassierer) über `GuestCleanupCandidate::indoorScenario`.

---

## 4. Einstellungen, Diagnose & Ein-PC-Tests

- **INI (`[world]` in `LuzLink.ini` & `LuzLink.luz.json`):** `wildlife=1`.
- **Diagnose (S1.9):** Anzeige der geteilten Tieranzahl in `EntityStats::animals` und `PopulationStats::ambientAnimals` (F4 → Diagnose → Verkehr & Passanten / Geteilte Welt).
- **Ein-PC-Test (`fakepeer`):**
  - `fakepeer.exe --listen --port 27329 --scenario wildlife --verbose`
  - Automatisierter 2-Prozess-UDP-Test (freier Port `0`, 10 % Verlust): `python -I tools/test-wildlife.py build/s3789`
