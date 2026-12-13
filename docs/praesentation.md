# S11.2 `SkyCam`-Wechselfilter & 3-Sprung-Whoosh-Ton + S11.3 Sanfte Alpha-/Fade-Übergänge

Dieses Dokument beschreibt Architektur, Konfiguration, Engine-Absicherung und Bedienung der Präsentations-Säulen **S11.2 (`SkyCam`-Filter & Ton)** und **S11.3 (Sanfte Alpha-/Fade-Übergänge)** in LuzLink.

- **Offline-Engine-Verifikation:** [`docs/research/praesentation.md`](research/praesentation.md) (`_ANIMPOSTFX_PLAY_TAG`, `_ANIMPOSTFX_STOP_STACKHASH_POSTFX`, `SET_ENTITY_ALPHA`, `RESET_ENTITY_ALPHA`, `_INITIATE_SCREEN_FADE_OUT`, `_REVOKE_SCREEN_FADE_OUT` gegen `game_scarlett_master.exe` `1.0.2.1` geprüft)
- **Wire-Kosten:** **0 Byte/s** (100 % lokale Präsentation, keine neuen `Msg`-/`Ev`-IDs, volle `.lzlg`-Kompatibilität)
- **INI-Sektion & Manifest:** `[hud]` (`skycam_fx`, `skycam_sound`, `skycam_postfx_hash`, `transitions`)
- **Live-Test-Port:** `27323` (`FX01–FX06` in [`docs/live-tests.md`](live-tests.md#s112--s113-skycam-filter-whoosh-ton--sanfte-übergänge-port-27323-konzeptpraesentationmd))

---

## 1. S11.2 — Filter & 3-Sprung-Whoosh-Ton beim `SkyCam`-Flug

`SkyCam` (`plugin/skycam.h/cpp`) fliegt beim Beitritt, „Zum Mitspieler fliegen“, S5.8-Koop-Respawn, S8.8-Missionsziel-Flug, S9.3-Aktivitäts-Einladung und in der F4-Vorschau in **3 Aufstiegs-Hops** (`40 m → 220 m → 750 m`), schwenkt oben über die Stadt (`Pan`) und landet in **3 Abstiegs-Hops** (`220 m → 40 m → 8 m`).

`PresentationEngine` (`core/include/luzlink/presentation.h`, `core/src/presentation.cpp`) beobachtet `SkyCam::skyPhase()` und `phaseElapsedMs()` und erzeugt deterministisch:

1. **Cineastischer `luzui`-D2D1-Wechselfilter (`0,00 ms` Skript-Fiber-Last, 60–144 FPS):**
   - Sanfter Vollbild-Farbfilter, der in der Höhe kühles Vice-City-Blaugrün zeigt und beim Abstieg auf Lucia/Jason in warmes Abendgold überblendet.
   - Mehrstufige dunkle Rand-Vignette rund um die Höhenkamera.
   - Knackige `200 ms`-Lichtimpulse (`skyFlashAlpha`) exakt auf jedem der 3 Aufstiegs-Hops, beim Schwenk (`Pan`) und an jedem der 3 Abstiegs-Hops.
   - Wird im Render-Thread (`Card::paintPresentation`) hinter der F4-Karte gezeichnet — komplett ohne Spiel-Natives.
2. **Optionaler Engine-PostFX-Hook (`FX2`):**
   - Über `[hud] skycam_postfx_hash=<hex|dec>` (Standard `0`) kann ein live getractes GTA-VI-PostFX-StackHash direkt an das offline null-sicher verifizierte `_ANIMPOSTFX_PLAY_TAG` (`0x4750A74C6472A2B3`) übergeben werden; bei `SkyPhase::Exit`/`Off`, `Leave` und `Einfg` wird garantiert `_ANIMPOSTFX_STOP_STACKHASH_POSTFX` (`0x0A91EC79125A3413`) aufgerufen.
3. **Synthetisierter 3-Sprung-Whoosh-Ton (null Soundbank-Absturzrisiko):**
   - `plugin/presentation.cpp` synthetisiert einmalig 8 leichtgewichtige 16-Bit-22050-Hz-Mono-PCM-WAV-Puffer im RAM (`AscendHop1..3`, `PanWhoosh`, `DescendHop1..3`, `LandSoft`: tiefer Sub-Bass-Impuls + frequenzmodulierter Luftzug-Whoosh mit ansteigender bzw. abfallender Tonhöhe).
   - Wiedergabe über `PlaySoundW(..., SND_MEMORY | SND_ASYNC | SND_NODEFAULT)` (`< 0,02 ms`, kein Engine-Spinlock `[0x0AAD44E0]`, kein Blockieren).

---

## 2. S11.3 — Sanfte Alpha-/Fade-Übergänge

| Auslöser | Effekt | Technische Absicherung |
|---|---|---|
| **Puppen-Spawn & S3.10-Fern-Rückkehr** | Sanftes Puppen-Alpha-Einblenden `0 → 255` in `450 ms` (`smoothstep`) | `ENTITY::SET_ENTITY_ALPHA(ped, α, FALSE)`, am Ende zwingend `ENTITY::RESET_ENTITY_ALPHA(ped)` (erhält S9.2-Portal-Tracker) |
| **Verbindungsabbruch / Partner verloren** | Puppen-Alpha-Ausblenden `255 → 0` in `550 ms` vor `puppet_.destroy()` + kühle Trennungs-Blende (`600 ms`) | Sofortiger sauberer Abbruch & Freigabe bei Reconnect, `Leave` oder `Einfg` |
| **Wiederbelebung (`S5.8` Revive / Boden-Respawn)** | Smaragdgoldener Erholungs-Randimpuls (`700 ms`, keine Schwarzblende im Kampf!) + Puppen-Alpha-Reset | Blendet die Sicht im Gefecht nicht aus |
| **Checkpoint-Rückholung (`S8.8`)** | Weiche Schwarzblende (`350 ms` Ausblenden → `450 ms` Halten → `450 ms` Einblenden) | Kombiniert `luzui`-Schleier mit `CAM::_INITIATE_SCREEN_FADE_OUT` / `_REVOKE_SCREEN_FADE_OUT` (eigene `fadeId = 0x4C5A5452` `"LZTR"`, harte `2400 ms`-Notfall-Rücknahme) |
| **Figur-Rückkehr (`Body::restore`)** | Dezente Übergangs-Blende (`500 ms`) | Rein visuell im Render-Thread |

---

## 3. Einstellungen (`settings\LuzLink.ini` & `manifests/LuzLink.luz.json`)

Sektion `[hud]`:

| Schlüssel | Standard | Bedeutung |
|---|---:|---|
| `skycam_fx` | `1` | S11.2 Cineastischer `SkyCam`-Wechselfilter, Vignette & Hop-Impulse |
| `skycam_sound` | `1` | S11.2 Synthetisierter 3-Sprung-Whoosh-Ton |
| `skycam_postfx_hash` | `0` | Optionales GTA-VI-PostFX-StackHash für `FX2` (`_ANIMPOSTFX_PLAY_TAG`, `0` = aus) |
| `transitions` | `1` | S11.3 Sanfte Puppen-Alpha- & Bildschirm-Übergänge |

---

## 4. F4-Bedienung, Diagnose & Tests

- **F4 → Sitzung → Präsentation (S11.2 / S11.3):**
  - **SkyCam-Effekt & Ton testen (S11.2):** Startet jederzeit (auch offline!) einen kompletten 3-Sprung-Flug direkt über der aktuellen Position.
  - **Sanften Übergang testen (S11.3):** Spielt reihum Revive-, Checkpoint- und Trennungs-Blenden (+ Puppen-Alpha-Einblenden) ab.
- **F4 → Diagnose:** Zeile **Präsentation & Übergänge (S11.2/S11.3)** sowie Abschnitt `Presentation (S11.2/S11.3)` in `diag-*.txt`.
- **Unit-Tests:** `tests/presentation.inc` in `coretest.exe` prüft den gesamten 8-Cue-SkyCam-Zyklus, PostFX-Start/Stop-Symmetrie, Puppen-Alpha-Ein-/Ausblenden inkl. `RESET_ENTITY_ALPHA`, Revive/Checkpoint/Disconnect/BodyRestore-Kurven, `uint32_t`-Überlauf sowie sofortige Notfall-Rücknahme der nativen Schwarzblende beim Ausschalten.
