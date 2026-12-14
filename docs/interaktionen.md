# Säule 14 (`S14`): Native Ziel-Fokus-Interaktionen im `LT`-Menü

Stand: 2026-12-14 · Status: **gebaut inkl. `S14 V2` in `LuzLink 0.19.1` (Küssen, Hände halten, Herrufen, `4–30 m` Fokus & GXT-Prompt-Labels; `build` verifiziert, bereit zur Spielabnahme `IN14-01 .. IN14-06`)** · Protokoll: **`Ev::Interaction = 32`** (belegt in [richtlinien.md](richtlinien.md)) · Port: **`27338`** · INI: **`[interaction]`**.
Engine-Grundlagen & Disassembly: [research/interaktionen.md](research/interaktionen.md).

---

## 1. Idee & Spielgefühl

Bisher blendete LuzLink den Hinweis **„T halten · Charakter tauschen“** nur lose unter der schwebenden Namenspille über dem Partner ein, während GTA VI gleichzeitig beim Anvisieren des Partners (`LT` gehalten / Rechtsklick unbewaffnet) unten rechts sein natives Fokus-Menü anzeigt (`TALK (A)` · `TAUNT (X)` · Trennlinie · `JASON (LT)`).

**Säule 14** holt Koop-Aktionen **dort hinein, wo der Spieler beim Anschauen seines Partners ohnehin hinschaut**:
- Schaust du den Partner im Nahbereich an (oder drückst `LT` / Fokus), erscheinen kontextabhängig nur die gerade passenden Koop-Aktionen sauber im unteren rechten Interaktions-Menü (mit Tastatur- und Gamepad-Glyphen sowie rundem Halte-Indikator).
- Stehst du **nicht** im Fokus auf den Partner (oder im Kampf), bleibt der Bildschirm komplett aufgeräumt — außer bei kritischen Situationen wie **Am Boden (`S5.8` Wiederbeleben `< 3,0 m`)**, die sofort als priorisierte Interaktion greifen.
- Bestehende Koop-Subsysteme (`S1.5` Rollentausch, `S5.8` Wiederbeleben, `S4.3` Fahrerwechsel, `S7.1/S7.7` Geld/Items, `S9.3/S9.5` Einladungen, `S2.4/S2.8` Gesten & Stimme, `S12.4*` Begleiter-Befehle) werden **angebunden statt dupliziert**.

---

## 2. Teilfunktionen (`S14.1 – S14.5`)

### `S14.1` Ziel-Fokus-Erkennung & Native-Prompt-Brücke
- **Natives Ziel-Polling (`0,03 ms`/Tick):** Fragt pro Skript-Tick `PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY` (`0x3CD0DB1EC11E0857`, `alignas(16)`) ab. Trifft es die Partner-Puppe (`target == puppet`) — oder greift bei PC-Tastatur-Fokus ein definierter Blickwinkel-/Nahbereichs-Fokus (`<= 3,5 m`, Blickwinkel `<= 32°` ohne freie Schusswaffe) — geht der Interaktionskontext aktiv auf den Partner.
- **Vanille-Prompt-Steuerung:** Über `PLAYER::_MODIFY_PLAYER_UI_PROMPT_FOR_PED` (`0x0658B9CA5C24C812`) lässt sich beim Partner optional das störende GTA-`TAUNT` unterdrücken (`[interaction] hide_vanilla_taunt=1`), sodass Partner-Interaktionen und Spiel-Prompts sauber harmonieren.
- **Zweistufiges Darstellungs-Backend (`[interaction] style=auto|native|anchor`):**
  1. **Native `_UI_PROMPT_*`-Schiene:** Registriert geprüfte `_UI_PROMPT_*`-Handles (`_UI_PROMPT_REGISTER_BEGIN` → `_UI_PROMPT_SET_CONTROL_ACTION` → `_UI_PROMPT_CONTEXT_SET_VOLUME(puppet)` → `UI_PROMPT_SET_HOLD_MODE` → `_UI_PROMPT_REGISTER_END`) sobald passende `INPUT_*`-Control-Hashes (`0x0AB77B90`) und sichere TextLabels (`0x03756DB0` / virtuelle GXT-Brücke in `LuzHook`) verifiziert sind. Alle Handles werden bei Kontextwechsel, Trennen und **`Einfg` (`onScriptGone`)** garantiert per `_UI_PROMPT_DELETE` gelöscht.
  2. **Pixelgleiche „Native-Anchor“ `luzui`-Schiene (immer `0,00 ms` Skriptlast):** Rendert dynamische deutsche Koop-Zeilen (inkl. Preisen, Inventarmengen, Haltering und automatischer `Gamepad`/`Tastatur`-Glyphen-Umschaltung) bündig im exakt abgestimmten Stil direkt **über/an der unteren rechten `JASON (LT)` / `LUCIA (LT)`-Leiste** — ohne Überlappung mit GTA-VI-eigenen `TALK`/`TAUNT`-Zeilen (verschiebbarer Anchor-Offset je nach aktiven Vanille-Zeilen!).
- **Ersetzt alte Pille (`OV`):** Wenn `S14` aktiv ist (`enabled=1`, `keep_pill_fallback=0`), verschwindet das redundante `"T halten · Charakter tauschen"` unter der schwebenden Namenspille vollständig.

### `S14.2` Kontext-Matrix (alle Situationen aus einem Guss)

| Kontext | Auslöser | Sichtbare Aktionen (max. 3–4 pro Seite) | Verknüpftes Subsystem |
|---|---|---|---|
| **1. Partner zu Fuß fokussiert** | `LT` / Nahblick `< 3,5 m`, beide lebend & unbewaffnet | 1. **Charakter tauschen** (`T` / `Y` halten `700 ms`)<br>2. **Grüßen / Spruch** (`Q` / `A` kurz)<br>3. **500 $ geben** (`G` / `X` kurz)<br>4. **Weitere / Gegenstand & Einladung** (`Tab` / `RB` blättert auf Seite 2: *Medkit geben*, *Weste geben*, *Zu Aktivität/Mission einladen*, *Partner-Kopf-Geste*) | `S1.5` (`Ev::Role`), `S2.4/S2.8` + `Ev::Interaction`, `S7.1`, `S7.7`, `S9.3/S9.5` |
| **2. Partner am Boden (Priorität)** | Partner `Downed` & Distanz `< 3,0 m` (automatisch aktiv, auch ohne `LT`) | 1. **Wiederbeleben** (`E` / `X` halten `2,0 s` mit Live-Fortschrittsring)<br>2. **Medkit/Snack bereithalten** (falls Inventar vorhanden) | `S5.8` (`DownedController`) |
| **3. Gemeinsames Fahrzeug** | Beide sitzen im selben geteilten Wagen (`sameVeh`) | 1. **Fahrersitz tauschen** (`T` / `Y` halten `700 ms`)<br>2. **Türen sperren / entsperren** *(wenn Eigentümer `S4.9`)*<br>3. **Licht / Warnblinker / Beifahrer-Pingen** | `S4.3` (`VehicleController`), `S4.9`, `S4.6` |
| **4. Begleiter-Modus (`fakepeer`)** | Verbunden mit autonomem `companion`-Bot (`fakepeer`) | **„Hier warten“ / „Mir folgen“** (`H` / Seite 2) pausiert oder reaktiviert das `20 m`-Nachlaufen auf Zuruf | `S12.4*` + `Ev::Interaction` |

### `S14.3` Eingabe-Routing, Tastatur/Gamepad & Konfliktvermeidung
- **Automatische Eingabe-Erkennung:** Beobachtet letzte Tastatur- vs. XInput-/Pad-Eingabe (`core::InputKind::Keyboard | Controller`) und schaltet Button-Glyphen (`(T)`, `(E)`, `(G)`, `(Q)` vs. `(A)`, `(X)`, `(Y)`, `(RB)`) live um.
- **Konfliktschutz (`InteractionController`):**
  - Bei geöffnetem Chat (`Y`), `F4`-Karte, Pausemenü oder Tod/SkyCam wird jede Kontext-Aktion sofort stummgeschaltet und jeder laufende Haltebalken abgebrochen.
  - Wenn `LT` aktiv auf die Partner-Puppe zielt, unterdrückt LuzLink bei Betätigung einer Kontext-Taste unerwünschte Kollisionen (`DISBALE_CONTROL_ACTION` nur auf die jeweils verbrauchte Taste für 1 Tick, nie generelle Eingabesperre), damit das Spiel beim Tauschen/Geben nicht versehentlich zuschlägt oder abtaucht.
  - Für `Downed` (`E` / `X`) und `Swap` (`T` / `Y`) teilt sich `S14` exakt den bestehenden State mit `DownedController` und `RolesController` — kein doppelt ausgelöster Vorgang!

### `S14.4` Core-Logik (`core/`), Protokoll `Ev::Interaction = 32` & Diagnose (`S1.9`)
- **`core/include/luzlink/interaction.h` + `core/src/interaction.cpp`:** Rein plattformunabhängige Zustandsmaschine (ohne `<windows.h>` oder Spiel-Header!):
  - `InteractionContextResolver`: bestimmt aus Fokus-Zustand, Entfernung, `downed`, `sameVeh`, Guthaben/Inventar und Rolle die sortierte Aktionsliste (max. `4` Slots pro Seite + Seitenwechsel), prüft Halte-Timer (`dt <= 0.1s` begrenzt!), Abbruchbedingungen (`dist > maxRange`, Fokusverlust, Pause, Fahrzeugausstieg) und Cooldown-/`RateLimiter`.
  - **`Ev::Interaction = 32`** (Wire-Größe max. `24 B`, bounds-checked + Junk-Fuzzing in `coretest.exe`):
    - `InteractionOp::Greet` (`1`): kurzer Gruß / Spruch + Partner-Winken (`emoteId`, optionaler `voiceContext`), `S2.8` + `S2.4` auf Empfängerseite.
    - `InteractionOp::Ack` (`2`): Quittung / Statusantwort (`accepted`, `reason`).
    - `InteractionOp::CompanionHold` (`3`): schaltet im autonomen `fakepeer` (`companion`) oder auf Anfrage das Stehenbleiben/Folgen um (`hold=0|1`).
    - `InteractionOp::ActionHint` (`4`): optionale Feedback-Zeile im UI/Feed bei übergebenem Geschenk/Gruß.
  - Bestehende Aktionen (`RoleSwap`, `Revive`, `DriverSwap`, `CashTransfer`, `InventoryGive`, `Invite`) rufen weiterhin **direkt** die jeweiligen `Ev::Role`, `Ev::Downed`, `Ev::VehicleAction`, `Ev::Economy` und `Ev::Presence`-Methoden auf.
- **`S1.9` Diagnose:** `TrafficLog` erhält `ev_int_in` / `ev_int_out`, `F4 → Diagnose` einen Abschnitt *„Ziel-Fokus & Interaktionen (S14)“* (Fokus-Treffer, aktive Kontext-Seite, ausgelöste Aktionen pro Typ, Render-Modus) und `diag-*.txt` einen vollständigen Snapshot.

### `S14.5` Manifest, `i18n.de`, `fakepeer` & Prüfungen
- **INI `[interaction]` in `LuzLink.ini`:**
  - `enabled=1`, `style=auto` (`auto | native | anchor`), `hide_vanilla_taunt=1`, `keep_pill_fallback=0`, `max_range_m=4`, `vehicle_context=1`, `companion_orders=1`, `hold_swap_ms=700`, `hold_revive_ms=2000`.
- **Manifest `manifests/LuzLink.luz.json`:** Alle neuen Einstellungs- und Hilfstexte unter `F4 → Einstellungen → Interaktionen (S14)` mit vollständigem `i18n.de` (0 fehlende Schlüssel).
- **`fakepeer` (`Port 27338`, `--scenario interaction`) + `tools/test-interaction.py`:**
  - Simuliert Fokus auf Partner, Gruß (`Greet` → Echo/Ack), `CompanionHold`-Stopp/Resume, abgewiesene Fake-Pakete und Rate-Limit auf ephem. Port.
- **Bauordner:** Isoliert in **`build/s14`**; Abnahme im Spiel über **`IN14-01 .. IN14-06`** in [live-tests.md](live-tests.md).
