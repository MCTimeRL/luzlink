# LuzLink: Fern-Missions-Entities (S8.3), Figurenwechsel-Modus (S8.5), Dialoge & Anrufe (S8.6) und Koop-Speichern (S8.10)

Stand: 2026-12-13 (GTA VI `1.0.2.1` Build `1794606036` unter VODKA · Protokoll 5 · reservierte Slots `Ev::Dialogue = 29` & `Ev::MissionState = 28` · Testport `27334`).

Dieses Dokument beschreibt die vier Story-Koop-Erweiterungen **S8.3**, **S8.5**, **S8.6** und **S8.10**, die auf [mission.md](mission.md), [story.md](story.md), [wirtschaft.md](wirtschaft.md) und den offline verifizierten Engine-Befunden in [docs/research/dialoge.md](research/dialoge.md) aufbauen.

---

## 1. Überblick & Zusammenspiel

| Säule | Ziel | Wire-Slot / Sub-Op | Kern-Klassen |
|---|---|---|---|
| **S8.3** | Fern-Missions-Entities bis **250 m** (statt `60/80 m` bzw. `140/150 m`) mit Eviction-Schutz & Kollisions-Vorladen (`> 150 m`) | `Ev::Entity = 11` + `Msg::Entity = 9` (`kDescMission`) | `EntityConfig::missionEnterDist/LeaveDist`, `SharedWorld::setMissionRange` |
| **S8.5** | Sichtbare **Charakterrad-Sperre (`[story] wheel`)** in F4/Manifest + **`[story] switch_mode=restore\|swap`** für Story-Figurenwechsel | `Ev::Cutscene = 30` (Sub-Typ `0x85`) + `Ev::Role = 6` | `StorySwitchMode` (`mission.h`), `Ghost::tick` & `setStoryWheelGuard/SwitchMode` |
| **S8.6** | Synchronisierte Story-/Missionsdialoge, `luzui`-Untertitel-Leiste unten mittig, „Partner telefoniert“-Hinweis oben mittig & optionales Puppen-Speech-Replay | **`Ev::Dialogue = 29`** (`DialogueOp 1..5`) | `DialogueSync` (`core/include/luzlink/dialogue.h`), `DialogueController` (`plugin/dialogue.h`), `Card::paintHud` |
| **S8.10** | Koordinierter Koop-Speicher-Checkpoint: Host erkennt Auto-Save / Missions-Abschluss → Gast sichert sein `CoopProfile` atomar (Einzelspieler-Spielstand bleibt unberührt) + `SaveAck` | **`Ev::MissionState = 28`** (`MissionOp::SaveCheckpoint = 8`, `SaveAck = 9`, kollisionsfrei zu S8.2 `1..7` & `StoryCoopOp 20..26`) | `MissionSync::requestSaveCheckpoint/takePendingGuestSave/sendSaveAck`, `EconomyController::saveProfileNow` |

---

## 2. S8.3 — Fern-Missions-Entities bis 250 m

- **Problem:** In normalen Freeroam-Situationen übernimmt `SharedWorld` Host-Missions-Peds bis `60 m` und Host-Missions-Fahrzeuge bis `80 m`; `EntitySync::publish` blendet Entities jenseits von `kEnter/kLeave = 140/150 m` aus. Bei weitläufigen Story-Missionen (Konvoi, Scharfschützen-Overwatch, Hubschrauber-Anflug) verschwinden Missionsziele dadurch zu früh beim Gast.
- **Lösung (`[story] far_missions=1`):**
  1. Solange eine Host-Mission aktiv ist (`mission_.active() && mission_.config().farMissionEntities`), ruft `Ghost::tick` `shared_.setMissionRange(true, 250.f)` auf.
  2. `SharedWorld` erweitert daraufhin die Host-Adoption für `ENTITY::IS_ENTITY_A_MISSION_ENTITY(...)` (mit `EntityPriority::Mission` und `kDescMission`) auf **`250 m`**, ohne die normalen `scanNearby`-Obergrenzen oder das `< 1,0 ms`-Frame-Budget zu sprengen.
  3. `EntitySync::publish` (`core/src/entities.cpp`) verwendet für Entities mit `kDescMission` automatisch `missionEnterDist = 235 m` und `missionLeaveDist = 250 m`, während normale `Ambient`-Entities weiterhin streng bei `140/150 m` begrenzt bleiben.
  4. Beim Gast spawnen `kDescMission`-Entities bis `250 m`; zwischen `150 m` und `250 m` fordert `SharedWorld` gedrosselt (`1× / 2 s`) `STREAMING::REQUEST_COLLISION_AT_COORD` an, damit Ziel-Fahrzeuge/Peds nicht durch den Boden fallen.
  5. Die Anzahl aktiver Fern-Missions-Entities (`> 150 m`) erscheint in `F4 → Diagnose → Mission, Fern-Entities & Save` und in `diag-*.txt` (`far=`).

---

## 3. S8.5 — Charakterrad-Sperre & Figurenwechsel-Modus

- **`[story] wheel` (`0` = aus, `1` = an):** Jetzt direkt in **F4 → Einstellungen** und in `manifests/LuzLink.luz.json` sichtbar schaltbar (`story.wheel`). Aktiviert die Solo-Charakterrad-Eingabesperre (`PAD::DISABLE_CONTROL_ACTION(0, 0x972F8D1E, TRUE)`).
- **`[story] switch_mode` (`restore` \| `swap`):**
  - **`restore` (Standard):** Nach Ende eines erzwungenen Story-Figurenwechsels (`IS_PLAYER_SWITCH_IN_PROGRESS: true → false`) stellt LuzLink wie bisher zuverlässig die vereinbarte Koop-Rolle (`body_.setTarget(roles_.mine(), true, true)`) wieder her und leert den Playout-Puffer sauber.
  - **`swap`:** Falls der Story-Wechsel die lokale Spielfigur tatsächlich auf die Partner-Rolle (`roles_.theirs()`) gewechselt hat, stößt LuzLink statt eines sofortigen Rückschnappens kontrolliert `roles_.ask(now)` an, sodass beide Spieler kooperativ die Rollen tauschen können.

---

## 4. S8.6 — Dialoge, Untertitel, Handy-Anrufe & Speech-Replay (`Ev::Dialogue = 29`)

### 4.1 Offline verifizierte GTA-VI-1.0.2.1-Natives

Alle genutzten Lese-Natives wurden vorab in [docs/research/dialoge.md](research/dialoge.md) gegen `game_scarlett_master.exe` (`1.0.2.1`, Build `1794606036`) geprüft (NULL-geprüft, keine Blacklist-Treffer, 2-Hz-Abfrage im Skript-Fiber `< 0,05 ms`):
- `AUDIO::_IS_ANY_CONVERSATION_PLAYING` (`0x6BB86CE0A5ECA795`)
- `AUDIO::_IS_PED_IN_ANY_CONVERSATION` (`0xEE263907AB4E780E`)
- `AUDIO::IS_SCRIPTED_SPEECH_PLAYING` (`0x338F7B0B33655E72`) & `AUDIO::IS_ANY_SPEECH_PLAYING` (`0xA05C61368D6F8DCA`)
- `MOBILE::_GET_PLAYER_MOBILE_PHONE_MODE` (`0xEE08AEB317290C94`)
- `game::lastSpeech(ped)` (`0x897996699400483D`) & optional `game::speak(puppet, ctx)` (`0xD72BDB9D71FB0122`)

### 4.2 Protokoll (`Ev::Dialogue = 29`)

| `DialogueOp` | ID | Nutzdaten (bounds-geprüft) | Zweck |
|---|---:|---|---|
| `ConversationStart` | `1` | `seq`, `conversationId`, `flags`, `speaker (<= 32 B)` | Beginn eines laufenden Story-/Missionsgesprächs |
| `Line` | `2` | `seq`, `conversationId`, `speechContext`, `durationMs (1000..15000)`, `flags`, `speaker (<= 32 B)`, `text (<= 160 B)` | Untertitelzeile + optionaler Speech-Hash |
| `ConversationEnd` | `3` | `seq`, `conversationId` | Ende des Gesprächs (`800 ms` Debounce) |
| `PhoneCallStart` | `4` | `seq`, `phoneMode (<= 32)`, `flags`, `speaker (<= 32 B)` | Partner startet Handy-Anruf / Handy-Nutzung |
| `PhoneCallEnd` | `5` | `seq`, `flags` | Partner beendet Handy-Anruf (`800 ms` Debounce, `90 s` Stale-Fallback) |

- **Schutzmechanismen (`core/src/dialogue.cpp`):** 32er-`seq`-Dedup-Ring, Ratenlimit (`<= 6 Zeilen / 5 s`), UTF-8-sichere Längenbegrenzung, überlaufsichere `timeDiff`-Ablauftimer (`durationMs` & `90 s` Stale-Telefon-Reset).
- **Render-Thread-Overlays (`plugin/card.cpp`, `paintHud` — null Spielaufrufe!):**
  - **Untertitel-Leiste unten mittig (`h - 56 * s`):** Dunkle Glasleiste mit Akzent-Sprechernamen und weißem Text, kollisionsfrei unterhalb von Downed-/Missions-/Cutscene-Bannern (`h - 108 * s`).
  - **„Partner telefoniert“-Hinweis oben mittig (`28 * s`):** Dezente Pille mit grünem Statuspunkt, solange `dlgPeerPhone.active` gilt.
- **Optionales Puppen-Speech-Replay (`[story] dialogue_speech=1`):** Versucht bei ankommenden `Line`-Events mit `speechContext != 0` zusätzlich `game::speak(puppet, speechContext)` auf der Partner-Puppe und zählt Erfolge/Stumm-Fälle (`speechReplayed / speechSilent`) getrennt, während der Untertitel immer lesbar bleibt (fängt S2.8 T95 sauber ab).

---

## 5. S8.10 — Koordiniertes Koop-Speichern (`SaveCheckpoint` / `SaveAck`)

- **Grundsatz:** Der Einzelspieler-Spielstand des Gasts wird niemals überschrieben. Der Host speichert wie gewohnt seine Story-Welt; der Gast sichert synchron dazu sein isoliertes **`CoopProfile`** (`mods\Luz\LuzLink\profile-<rolle>.json`) atomar per Temp-Datei + `MoveFileExW(..., MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`.
- **Auslöser beim Host (`[story] save_sync=1`):**
  1. **Host-Auto-Save / Story-Save:** `MissionController` pollt `MISC::_IS_AUTO_SAVE_PENDING` (`0xCAF5A18E7A234107`) mit `2 Hz` und erkennt die fallende Kante (`pending: true → false`) als abgeschlossene Speicherung → sendet `SaveCheckpoint{SaveReason::HostSave}` (mit `1,5 s`-Cooldown).
  2. **Missions-Abschluss (`MissionOp::End{Passed}`):** `MissionSync::finishHostMission` hängt automatisch `SaveCheckpoint{SaveReason::MissionPassed}` an.
  3. **Manueller Auslöser:** **F4 → Sitzung → Koop-Fortschritt speichern (S8.10)** sendet `SaveCheckpoint{SaveReason::Manual}` (bzw. sichert beim Gast sofort das `CoopProfile`).
- **Bestätigung:** Der Gast speichert `profile-<rolle>.json`, berechnet den 64-Bit-FNV-1a-Digest und antwortet mit `MissionOp::SaveAck{saveSeq, accepted, profileDigest}`.

---

## 6. INI-Einstellungen (`[story]`) & Diagnose

Alle Schalter liegen unter `[story]` in `settings\LuzLink.ini` und in `manifests/LuzLink.luz.json` („Story & Missionen“, 100 % `i18n.de`):

| Schlüssel | Standard | Bedeutung |
|---|---|---|
| `far_missions` | `1` | S8.3: Host-Missions-Entities bis `250 m` + Kollisions-Vorladen |
| `wheel` | `0` | S8.5: Solo-Charakterrad-Eingabesperre während Koop |
| `switch_mode` | `restore` | S8.5: `restore` (Rollen wiederherstellen) oder `swap` (Koop-Rollentausch anstoßen) |
| `save_sync` | `1` | S8.10: Automatische Gast-`CoopProfile`-Sicherung bei Host-Save / Missions-Ende |
| `dialogue` | `1` | S8.6: Dialog- & Anruf-Sync über `Ev::Dialogue (29)` |
| `subtitles` | `1` | S8.6: `luzui`-Untertitel-Leiste unten mittig |
| `phone_calls` | `1` | S8.6: „Partner telefoniert“-Hinweis oben mittig |
| `dialogue_speech` | `1` | S8.6: Optionales Puppen-Speech-Replay via `game::speak` |
| `dialogue_probe` | `0` | S8.6: Ausführliches Log in `LuzHook.log` |

**Diagnose & Tests:**
- `EvKind::Dialogue` + CSV-Spalten `ev_dlg_in,ev_dlg_out` in `netlog-*.csv` sowie `Dlg` in F4 → Diagnose → Ereignisse.
- `Dialogue & Calls (S8.6)`- und erweiterten `Mission & Save (S8.2/S8.3/S8.5/S8.10)`-Block in `diag-*.txt`.
- Unit-Tests: `tests/dialogue.inc` in `coretest` (Wire-Codecs, Truncation/256× Junk-Fuzzing, 32-Bit-Wrap, Ratenlimit, 250-m-S8.3-Sichtbarkeit, 30-%-Verlust über `SimNet`).
- Ein-PC-/`fakepeer`-Tests: `--scenario dialogue`, `--scenario story_save` & automatisierter 2-Prozess-UDP-Test `tools/test-dialogue.py` (Port `0`, LAN + 15 % DSL-Verlust).
- Spieltests: `DG01–DG08` in [docs/live-tests.md](live-tests.md#s83-s85-s86--s810-fern-missions-entities-figurenwechsel-dialoge--speichern-port-27334) (Port `27334`).
