# Forschung S3.8: Tiere & Wildlife-Natives (GTA VI `1.0.2.1`)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` Build `1794606036` (`native_handler.py`).

Dieses Dokument prüft die Tier-Erkennungs- und Zustands-Natives in GTA VI `1.0.2.1`, damit **S3.8** Alligatoren, Hunde, Vögel und weitere Wildtiere sauber über das bestehende S3.1- (`Thing::Ped`) und S3.3-System synchronisieren kann, ohne Menschen-spezifische Outfit-Aufrufe oder falsche `IS_PED_HUMAN`-Annahmen auszulösen.

---

## 1. Verifizierte Native-Handler

| Native | ID (64-Bit) | Handler-RVA | Signatur | Disassembly-Befund |
|---|---|---|---|---|
| `ENTITY::GET_IS_ANIMAL` | `0x0BAB99D665EFF0E3` | `0x03C0B060` → `0x02084930` → `0x04E72530` | `(Entity e) -> BOOL` | Prüft `entityType == 3` (`CPed`) und wertet den ModelInfo-Tier-Eintrag (`0xABBEED8`) aus. **Fail-closed:** liefert bei ungültigem Handle oder Nicht-Ped sauber `FALSE`. |
| `ENTITY::_GET_IS_DANGEROUS_ANIMAL` | `0x78CFC908AAEA8DE0` | `0x03C0B2B0` → `0x05DAAE90` | `(Entity e) -> BOOL` | Prüft `CPed` (`+0x30 == 3`), liest ModelInfo (`0x04FAB120` → `[+0x1A0]`) und wertet das Raubtier-/Gefahrenflag aus (`0x062DE20`, `and al, 1`). Fail-closed (`FALSE`). |
| `ENTITY::_GET_IS_LARGE_ANIMAL` | `0xCE42637BF7010096` | `0x03C0B310` → `0x05DAAE30` | `(Entity e) -> BOOL` | Prüft `CPed` (`+0x30 == 3`), liest `[modelInfo + 0xEC]` (`0x0688E20`). Unterscheidet Großwild (Alligator, Hirsch, Hund) von Kleintieren/Vögeln. Fail-closed (`FALSE`). |
| `PED::IS_PED_HUMAN` | `0x566D8862467FF9E2` | `0x04BD0A10` → `0x02144D20` | `(Entity e) -> BOOL` | **Vorsicht:** Bei ungültigem/NULL-Handle springt `0x02144D38` direkt zu `mov al, 1` (`TRUE`)! Niemals blind als `!IS_PED_HUMAN(e)` ohne Vorab-Check nutzen — **`ENTITY::GET_IS_ANIMAL(e)` ist strikt vorzuziehen**. |
| `FLOCK::_SET_ANIMAL_IS_WILD` | `0x320C3FF45146827B` | `0x03C05330` → `0x03C37710` | `(Entity e, int toggle)` | Realer Handler für Wildtier-KI-Steuerung (auf Remote-Kopien bleibt KI über `SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(TRUE)` gesperrt). |

---

## 2. Architekturbefunde für S3.8 in S3.1 & S3.3

1. **Tiere sind `CPed` (`Thing::Ped`):**
   - `PED::GET_PED_NEARBY_PEDS` (`0x8173B594DC070A03`, in `SharedWorld` via `getNearbyEntities(..., FALSE, ...)`) liefert sowohl menschliche Passanten als auch Tiere im Nahbereich.
   - `STREAMING::IS_MODEL_A_PED` (`0x292E82253C0F6216`) und `LuzHook::spawnPed(model64, ...)` akzeptieren 64-Bit-Tiermodelle direkt (sofern immer die volle 64-Bit-Modell-ID per `lh::invoke<BOOL>(..., uint64_t)` geprüft wird — Regel §4 der Richtlinien).
2. **Schutz vor Menschen-spezifischen Outfit-/Kit-Aufrufen:**
   - Auf Tieren (`kDescAnimal`) dürfen weder `_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` noch `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` noch menschliche Gesten/Hände-hoch-Aufgaben laufen. `SharedWorld::readDescription` und `applyDescription` überspringen den Ped-Kit-Pfad vollständig, sobald `kDescAnimal` gesetzt ist.
3. **Fliegende Vögel & vertikale Bewegung:**
   - Im Gegensatz zu menschlichen Fußgängern bewegen sich Vögel frei in 3D (Z-Geschwindigkeit / Höhe über Grund). `SharedWorld::followEntity` prüft für Tiere mit signifikanter Vertikalbewegung (`|vel.z| > 0.4 m/s` oder Höhe über Grund) direkte 3D-Positions-/Geschwindigkeitsführung statt bodengebundener `TASK_GO_TO_COORD_ANY_MEANS`-Aufrufe, damit Vögel in der Luft nicht zu Boden gezogen werden.
4. **S3.3-Gleichberechtigung & Sofort-Promotion bei Gefahr:**
   - Im Modus `PopulationMode::NearShared` laufen nahe Umgebungstiere ohne künstlichen Sonderdeckel gleichberechtigt mit Passanten im S3.3-Ambient-Budget (und werden vom Gast genauso sauber mitbereinigt, falls lokal ungeteilt).
   - Gefährliche, angreifende, angeschossene, berührte oder angezielte Tiere (`_GET_IS_DANGEROUS_ANIMAL` im Nahbereich, `IS_PED_IN_COMBAT`, `HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY`) steigen jederzeit — auch wenn S3.3 aus oder im `SplitLocal`-Modus ist — auf `EntityPriority::Interacted` auf.
5. **Keine Blacklist-Fallen:**
   - `PED::_IS_BLOODY` ist der bekannte Fehl-Alias für `PED::_IS_ANIMAL_SKINNED` (`0xE63EAC6E775AA9B4`) und bleibt gemäß `docs/richtlinien.md` §4 gesperrt.
