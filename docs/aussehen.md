# S2.6 Aussehen: Kleidung, Frisur, Tattoos, Schmuck, Brille & Oberfläche

Stand 2026-12-13. Status: **gebaut & offline getestet; Spieltests O01–O06 offen** ([live-tests.md](live-tests.md#s26-aussehen)).
Engine- und Native-Befunde stehen in [research/aussehen.md](research/aussehen.md).

## 1. Ziel & Grundregeln

Beide Spieler sehen sich so, wie sie sich angezogen, gestylt und in der Welt bewegt haben:

- **Ebene 1 — Basis-Outfit:** `PED::_GET_EQUIPPED_OUTFIT_FOR_PED` und `ENTITY::_GET_ENTITY_APPEARANCE_HASH` (sowie rein lesend `PERSCHAR::_GET_ACTIVE_PERSCHAR_OUTFIT_HASH` als Diagnose-/Fallback-Referenz).
- **Ebene 2 — Ausgerüstete Kits:** Die komplette Liste aller am Ped aktiven Kits (Kleidungsteile, Frisur, Tattoos, Schmuck, Brille) über die neue, build-unabhängige LuzHook-Bridge `getPedOutfitKits` / `applyPedOutfitKits` (`dev/luzhook/src/outfit.cpp`), mit identischem SEH-geschütztem Direkt-Fallback in LuzLink (funktioniert sofort nach `Einfg`-Reload auch vor einem Spielneustart).
- **Ebene 3 — Dynamische Oberfläche:** Dreck (`_GET_PED_DIRT_LEVEL` / `_SET_OUTFIT_DIRT_LEVEL` / `CLEAR_PED_ENV_DIRT`), Nässe inkl. Haar-Nässe (`_GET_PED_WETNESS_LEVEL`, `_GET_PED_WETNESS_AMOUNT`, `SET_PED_WETNESS_ENABLED_THIS_FRAME`, `_SET_PED_WETNESS_AMOUNT`, `_SET_OUTFIT_WETNESS_LEVEL`, `_SET_PED_HAIR_WETNESS`, `SET_PED_WETNESS_HEIGHT`, `CLEAR_PED_WETNESS`), Schweiß (`_GET_PED_SWEAT` / `SET_PED_SWEAT` / `_CLEAR_PED_SWEAT`) sowie Blut & Sauberkeit (`_GET_PED_DAMAGE_CLEANLINESS` / `_SET_PED_DAMAGE_CLEANLINESS`, `APPLY_PED_BLOOD_DAMAGE_BY_ZONE`, `CLEAR_PED_BLOOD_DAMAGE`).

**Spielstand-Schutz:** S2.6 arbeitet **strikt am Ped-Objekt** (`puppet_.ped()`). Es schreibt niemals in Story-`PERSCHAR`-Records (`_SET_PERSCHAR_OUTFIT` o. Ä.). Bei Rollen- oder Körperwechsel (S1.5 / S2.1) und nach Puppen-Respawn erzwingt S2.6 sofort ein frisches Senden der eigenen Figur und ein vollständiges Neuanwenden des Partner-Aussehens auf der neuen Puppe — mit Modell-Wächter, damit Lucias Kits während eines Tauschs niemals auf Jason landen.

## 2. Protokoll & Bandbreite (`core/include/luzlink/appearance.h`)

- **Echter Koop (`Source::Net`):** Zuverlässiges, geordnetes Ereignis `Ev::Appearance` (`14`) über den verschlüsselten Kanal (S1.2).
- **Lokaler Geist (`F9`) & Aufnahmen (`Shift+F9`/`F10`):** Zeitgestempeltes `Msg::Appearance` (`11`) durch `SimNet` und in `.lzlg`-Dateien (so sind Aussehen und Oberfläche allein am PC testbar).
- **Kanonisierung (`sanitizeAppearance`):**
  - Kits mit Hash `0` werden verworfen, verbleibende Kits deterministisch sortiert, nach `(kit, variant)` dedupliziert und auf höchstens `128` Einträge begrenzt — Engine-Reihenfolge-Rauschen erzeugt daher null unnötigen Traffic.
  - Oberflächenwerte sind als `uint16_t` mit Schrittweite `0,002` kodiert (`0,000..131,070`: exakt für `0,0`, `1,0` und `100,0`, NaN/Inf/Negativ werden auf `0` geklemmt).
  - `cleanliness` wird streng auf `0..3` oder `0xFF` (unbekannt) validiert.
- **Auslöser & Drosselung (`AppearanceSender`):**
  - Sofort bei Verbindung, Rollen-/Körperwechsel (`forceResend`), Modellwechsel, Outfit-Hash- oder Kit-Änderung (mit kurzer `150 ms`-Entprellung beim Durchblättern im Laden).
  - Reine Oberflächenänderungen nur bei Abweichung **≥ 5 %** (bzw. beim Wechsel `0 ↔ >0` oder `cleanliness`-Sprung) mit maximal **1 Hz** Rate-Limit. Im Ruhezustand: **0 B/s**.
- **Anwenden & Halten (`AppearanceApplier`):**
  - Dreistufige Outfit-Kaskade: (1) `applyPedOutfitKits(ped, baseOutfit, kits, 0)`, (2) falls abgelehnt: `applyPedOutfitKits(ped, 0, kits, 0)` (nur Kit-Sammlung), (3) skalarer Fallback `PED::_SET_PRESET_OUTFIT_FOR_PED(ped, baseOutfit)`.
  - Bei Fehlschlag direkt nach Spawn: Backoff-Retry (alle `1,5 s`, höchstens 3 Versuche je Digest).
  - Solange der Partner nass ist, ruft `tickPuppet` jeden Frame `SET_PED_WETNESS_ENABLED_THIS_FRAME` und frischt aktive Oberflächenwerte alle `2 s` auf, damit GTA VIs lokales Trocknen/Verblassen die Puppe nicht wegdriften lässt.

## 3. Bedienung, Diagnose & Testwerkzeuge

- **Einstellungen (`settings\LuzLink.ini` & `LuzLink.luz.json`, Seite „Aussehen“):**
  - `[appearance] enabled=1` — Aussehen-Sync an/aus
  - `[appearance] surface=1` — Dreck/Nässe/Schweiß/Blut an/aus
  - `[appearance] probe=1` — Diagnose-Log in `LuzHook.log` (erkannte Hashes, Kit-Anzahl, Methode & Rücklese-Prüfung)
- **F4-Karte → Diagnose → „Aussehen (S2.6)“:** Zeigt aktive Bridge (`LuzHook-SDK` vs. `Direkt-Fallback`), Sende-/Empfangs- und Apply-Zähler, Methode sowie die kompakte Zusammenfassung von dir und deinem Partner (`0xOUTFIT · N Kits · Dreck X% · Nass Y% · Schw Z%`). Dieselben Daten landen in `diag-*.txt` und in den neuen CSV-Spalten `appear_in,appear_out,ev_appear_in,ev_appear_out`.
- **`fakepeer`:**
  - `--scenario appearance`: 20-Sekunden-Zyklus neben dir (sauber → durchnässt → matschig → verschwitzt → blutig).
  - Feste Werte: `--outfit 0xHASH`, `--kit 0xHASH[:0xVARIANT]` (mehrfach nutzbar), `--dirt 0..1`, `--wet 0..1`, `--sweat 0..1`, `--blood 0..1`, `--cleanliness 0..3`.
  - Ohne feste Flags spiegelt `fakepeer` im Echo-Modus deine Oberflächenwerte (und bei gleicher Figur auch Outfit/Kits) zurück.
