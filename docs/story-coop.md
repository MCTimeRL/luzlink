# S8.1*, S8.4*, S8.7, S8.8 & S8.9 — Story-Koop (Spielstand-Schutz, Begleiter, Cutscenes, Missionsziele & Solo-Zuschau-Kamera)

Dieses Subsystem baut direkt auf dem bestehenden [S8.1/S8.5 Spielstandstransfer & Figurenwechsel](story.md) sowie der S8.2-Missionsstart-Erkennung auf und schließt die zentralen Story-Koop-Bausteine für **Jason & Lucia** ab.

Alle verwendeten GTA-VI-`1.0.2.1`-Natives wurden vorab offline gegen `game_scarlett_master.exe` (Build `1794606036`) geprüft und in [docs/research/story-coop.md](research/story-coop.md) belegt.

---

## 1. Protokoll-Belegung (100 % kollisionsfrei nach `docs/richtlinien.md` §2)

### Echtzeit-Strom: `Msg::StorySync = 16` (`StateKey 11`, `Channel::Self`)
- Sendet **`0 B/s` im Leerlauf**; aktiviert sich automatisch nur bei laufender Cutscene (`5 Hz`), Begleiter-Hinweis (`5 Hz`), aktivem primärem Missionsziel (`5 Hz`) oder aktiver Solo-Zuschau-Kamera (`20 Hz`).
- Bitmaskierte Felder (`kStorySyncCutscene = 0x01`, `kStorySyncSpectateCam = 0x02`, `kStorySyncCompanionHint = 0x04`, `kStorySyncObjectivePos = 0x08`), vollständig bounds-geprüft (`|pos| <= kWorldLimit`, Radiant-Rotationen `|rot| <= 2π`, `fov ∈ [10..140]`, `r.atEnd()`).

### Zuverlässige Cutscene-Ereignisse: `Ev::Cutscene = 30` (Sub-Ops `1..5`, disjunkt zu S8.5 `0x85`)

| Sub-Op | Name | Richtung | Bedeutung |
|---|---|---|---|
| `1` | `Start` | Host → Gast | Startet `fwAnimScene`-Lockstep (`sceneId`, `sceneHash`, `playbackListHash`, `origin`, `yawDeg`, `timeMs`, `label`) |
| `2` | `End` | Host → Gast | Beendet Cutscene, hebt Kino-Blende auf und startet das `500 ms`-Ruhefenster für S8.4* |
| `3` | `SkipVote` | Beide | Spieler schlägt Überspringen vor (10 s Timeout) |
| `4` | `SkipCommit` | Host → Gast | Beidseitige Zustimmung (oder Host-Entscheid bei `cutscene_skip_mutual=0`) → Cutscene übersprungen |
| `5` | `GuestStatus` | Gast → Host | Rückmeldung, ob `NativeLockstep` oder `FallbackCurtain` (Weg b) aktiv ist |

### Zuverlässige Story-Koop-Ereignisse: `Ev::MissionState = 28` (Sub-Ops `20..26`, disjunkt zu S8.2 `1..7`)

| Sub-Op | Name | Richtung | Bedeutung |
|---|---|---|---|
| `20` | `ObjectivesSync` | Host → Gast | Bis zu **4 gelbe Missions-Blips** (`pos`, `radius`, `colorHash`, `styleHash`, `flags`) + Zieltext (`<= 80 B`) |
| `21` | `CheckpointReset` | Host → Gast | Checkpoint- oder Fehlschlag-Rückholung (`pos`, `headingRad`, `Checkpoint/Failed/Retry`, `label`) |
| `22` | `SoloMissionState` | Host → Gast | Ein-Figuren-Mission aktiv/beendet + `autoSpectate`-Flag |
| `23` | `CompanionHint` | Host → Gast | S8.4* Begleiter-Hinweis (`Follow/MoveTo/EnterVehicle/Combat/ScriptedScene`, `pos`, `targetNetId`, Text) |
| `24` | `StoryDigest` | Beide | S8.1*/S1.3* 64-Bit-`flowDigest`, `slotHashPrefix`, H10-Schreibschutz- & F9-Staging-Flags |
| `25` | `SaveStageStatus` | Gast → Host | Bestätigung nach geschütztem Staging (`Staged`) bzw. Freigabe (`Restored`) |
| `26` | `SpectatorMode` | Gast → Host | Gast meldet aktiven Modus (`Zuschau-Kamera` vs. `Freigang`) |

---

## 2. Verhalten der fünf Säulen-Teile

### S8.1* Spielstand-Schutz (`H10`), kontrolliertes Staging (`F9`) & S1.3*-Story-Digest
- **H10 Gast-Autosave-Schreibschutz:** Beim Beitritt als Gast sichert `StoryCoopController` den Spielstand-Ordner über `savesBackup("before-luzlink-story")`, setzt alle regulären SARC-Dateien unter `getSavesPath()` temporär auf **`FILE_ATTRIBUTE_READONLY`** und schreibt eine absturzsichere Sentinel-Datei `mods\Luz\LuzLink\story-save-guard.ini`. Beim Verlassen, `Einfg`-Reload **oder beim nächsten Start nach einem Crash** werden sämtliche `READONLY`-Flags automatisch gelöst.
- **F9 Kontrolliertes Staging:** Sobald der Gast über [S8.1](story.md) einen SHA-256-geprüften Host-Slot in `StorySession::guestSlot()` hält, kann er unter **F4 → Sitzung → Host-Spielstand stagen (geschützt, S8.1)** den Container nach `mods\Luz\LuzLink\staged-host-story.bin` schreiben (inkl. SHA-256-Prüfsumme und Rücksicherungs-Sentinel). Da `1.0.2.1` kein absturzfreies In-Place-Live-Load-Native bietet ([docs/research/story-coop.md](research/story-coop.md)), bleibt das laufende Originalspiel unangetastet.
- **S1.3*-Story-Digest:** Beide Seiten tauschen beim Verbinden ihren 64-Bit-`flowDigest` (`StoryDigest`) aus; bei Abweichung weist F4 sofort darauf hin, eine Story-Kopie anzubieten.

### S8.4* Zweite Hauptfigur in Missionen & Cutscenes (`F11`)
- **Automatische Regie-Freigabe:** Während lokaler oder über S8.7 gemeldeter Cutscenes gibt `StoryCoopController::shouldReleasePuppet(now)` die Puppen-Steuerung sofort an die RAGE-Regie frei und hält nach Szenenende ein **`500 ms`-Ruhefenster**, bevor die Puppe wieder übernommen wird (`SyncMonitor` pausiert in dieser Zeit sauber).
- **Begleiter-Hinweise (`F11`):** Außerhalb von Cutscenes beobachtet der Host `VI_GET_SECONDARY_PLAYER_PED` mit `2 Hz` (Position, Fahrzeug, Gefecht, Abstand) und spiegelt Änderungen per `CompanionHint` + `Msg::StorySync` als dezenten `luzui`-Hinweis an den Gast — ohne den Gast fremdzusteuern.

### S8.7 Zwischensequenzen (`fwAnimScene`-Lockstep + Kino-Blende + Skip-Abstimmung)
- Erkennt der Host eine laufende Zwischensequenz (`ANIMSCENE::_IS_CUTSCENE_PLAYING`) oder wird ein Test in F4 gestartet, sendet er `CutsceneOp::Start` und streamt den Fortschritt (`timeMs`) über `Msg::StorySync`.
- Ist `sceneHash` beim Gast registriert (`_IS_ANIM_SCENE_REGISTERED`), startet der Gast die native `ANIM_SCENE` (`CREATE_ANIM_SCENE`); andernfalls greift sofort der absturzsichere **Kino-Blenden-Fallback (Weg b)** mit `_INITIATE_SCREEN_FADE_OUT` + `luzui`-Banner („ZWISCHENSEQUENZ BEIM HOST · XX s · F4: Überspringen“).
- **Überspringen:** Standardmäßig (`cutscene_skip_mutual=1`) müssen **beide** Spieler zustimmen (`SkipVote` → `SkipCommit`); bei `cutscene_skip_mutual=0` beendet der Host sofort für beide.

### S8.8 Missionsziele, Checkpoints & „Zum Missionsziel des Hosts fliegen“
- Host sammelt bis zu **4 aktive gelbe Missions-Blips** (`COLOR_OBJECTIVE = 0x0490DEB3`, Style `0x1857A152` `blip_style_objective`) samt Zieltext und sendet `ObjectivesSync` (Sub-Op `20`). Auf dem Gast verwaltet `StoryCoopController` bis zu 4 echte gelbe Karten-Blips inkl. `alignas(16)`-`REMOVE_BLIP` und PID-gestempeltem Leak-Schutz (`[story] live_obj_blips=`) sowie einem `luzui`-Zielbanner.
- Über **F4 → Sitzung → Zum Missionsziel des Hosts fliegen (S8.8)** startet der Gast einen sanften **`SkyCam`-Flug** direkt zum primären Missionsziel (`Ghost::flyToPosition`).
- Erkennt der Host während einer aktiven Mission einen Checkpoint-/Fehlschlag-Sprung (`> 45 m`) oder sendet manuell **Checkpoint hier senden**, holt `CheckpointReset` den Gast per sanftem `SkyCam`-Flug zum neuen Checkpoint zurück.

### S8.9 Ein-Figuren-Missionen (Auto-Zuschau-Kamera & jederzeit Freigang)
- Erkennt der Host während einer laufenden Mission, dass `VI_GET_SECONDARY_PLAYER_PED` geparkt/abwesend ist (`>= 2 s`), oder aktiviert manuell **Ein-Figuren-Mission starten (S8.9)**, sendet er `SoloMissionState(active=true, autoSpectate=true)`.
- Der Gast wechselt **automatisch in die flüssige Host-Zuschau-Kamera** (`CREATE_CAMERA_WITH_PARAMS` + `SET_CAM_COORD/ROT/FOV` über 20-Hz-`Msg::StorySync = 16`, exponentiell geglättet, eigener Körper sicher geparkt/unverwundbar).
- Jederzeit kann der Gast über **F4 → Sitzung → Zuschau-Kamera verlassen → Freigang (S8.9)** in den freien Modus wechseln (und genauso wieder zurück). Endet die Ein-Figuren-Mission oder die Sitzung (`Leave` / `Einfg`), wird die Kamera sofort sauber zerstört und der Gast freigegeben.

---

## 3. Einstellungen (`[story]` in `LuzLink.ini` & `LuzLink.luz.json`)

| Schlüssel | Standard | Wirkung |
|---|---|---|
| `autosave_lock` | `1` | S8.1* H10 Gast-Autosave-Schreibschutz + Backup + Crash-Recovery |
| `save_staging` | `1` | S8.1* F9 Kontrolliertes Host-Save-Staging |
| `companion_hints` | `1` | S8.4* Begleiter-Hinweise & `500 ms`-Cutscene-Freigabe |
| `cutscene_sync` | `1` | S8.7 `fwAnimScene`-Lockstep & Kino-Blenden-Fallback |
| `cutscene_skip_mutual` | `1` | S8.7 Beide Spieler müssen zum Überspringen zustimmen (`0` = Host entscheidet) |
| `mission_objectives` | `1` | S8.8 Bis zu 4 gelbe Missions-Blips, SkyCam-Flug & Checkpoint-Rückholung |
| `solo_auto_spectate` | `1` | S8.9 Automatisches Zuschauen bei Ein-Figuren-Missionen (jederzeit in F4 auf Freigang) |
| `story_probe` | `0` | Zusätzliche S8-Diagnosezeilen in `LuzHook.log` |

---

## 4. Diagnose & Tests (`build/s8story`)

- **F4 → Diagnose → `Story-Koop (S8.1*/S8.4*/S8.7–S8.9)`:** H10-Status, Staging-Status, Story-Digest-Abgleich, Cutscene-Modus/Drift/Skip-Votes, Missionsziele (`0/4..4/4`), Checkpoints, Solo-/Zuschau-Status und `Msg::StorySync`-Zähler.
- **CSV & Bericht:** `story_in,story_out`, `ev_cutscene_in,ev_cutscene_out`, `ev_mission_in,ev_mission_out` in `netlog-*.csv` sowie Block `Story Co-op (S8.1*/S8.4*/S8.7/S8.8/S8.9)` in `diag-*.txt`.
- **Reproduzierbare Prüfungen:**
  ```powershell
  .\build\s8story\Release\coretest.exe
  powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/s8story
  python -I tools/test-storycoop.py build/s8story
  ```
- **Manuelle Spieltests:** `SC01–SC06` auf Port `27334` in [docs/live-tests.md](live-tests.md).
