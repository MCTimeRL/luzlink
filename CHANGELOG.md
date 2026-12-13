# Changelog

## Release-Kandidat `0.14.0` · S12.4* Autonomer Begleiter-`fakepeer`, S12.6* Desync-Selbstheilung, S12.8 1-Klick-Verteilung, S12.9 Rauchtest-Installer & `OV-21..OV-23` (2026-12-13)

- **S12.4* Autonomer Begleiter-`fakepeer` (neuer Standardmodus) + `OV-21`**
  ([Doku](docs/begleiter.md) · [`core/include/luzlink/companion.h`](core/include/luzlink/companion.h),
  [`core/src/companion.cpp`](core/src/companion.cpp), [`tools/fakepeer.cpp`](tools/fakepeer.cpp),
  [`tests/companion.inc`](tests/companion.inc), [`tools/test-companion.py`](tools/test-companion.py)):
  - Neuer spielunabhängiger `CompanionBrain`-Core ersetzt das starre 4-m-Spiegel-Echo als Standardmodus von `fakepeer` (ohne `--scenario` bzw. `--scenario companion`; altes Spiegel-Echo bleibt unter `fakepeer echo` / `--scenario echo` und alle 28 bestehenden Szenarien bleiben unangetastet).
  - Steht `< 20 m` (`--leash`) entspannt am eigenen Ort (`Move::Still`, S2.5-Blickkontakt), folgt ab `>= 20 m` einer aufgezeichneten 256-Punkte-Boden-Brotkrumenspur (inkl. `z`-Höhe) mit `Sprint/Run/Walk/Swim`-Stufen und sauberer `3,2 m`-Hysterese, fährt über das echte **S4.2-Protokoll** (`SeatClaim → SeatGrant → RidingPassenger → SeatRelease`) als Beifahrer ohne Geister-Spiegelauto mit, akzeptiert **S4.3-Fahrerwechsel**, belebt per **S5.8** automatisch wieder, spiegelt **S9.2-Innenräume** und unterstützt optional `--assist-combat`.
  - `test-companion.py` (`build/s124`) mit paralleler Pipe-Entleerung (`ThreadPoolExecutor`) **ALL PASSED** (`follow=1, s42(claim=1,ride=1,exit=1), s58_rev=1/1`).
- **S12.6* Automatische Desync-Selbstheilung (`Ev::Resync = 26`) + `OV-22`**
  ([Doku](docs/resync.md) · [`core/include/luzlink/resync.h`](core/include/luzlink/resync.h),
  [`core/src/resync.cpp`](core/src/resync.cpp), [`core/include/luzlink/entities.h`](core/include/luzlink/entities.h),
  [`core/src/entities.cpp`](core/src/entities.cpp), [`core/include/luzlink/diag.h`](core/include/luzlink/diag.h),
  [`core/src/diag.cpp`](core/src/diag.cpp), [`plugin/shared.h`](plugin/shared.h),
  [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp),
  [`plugin/card.h`](plugin/card.h), [`plugin/card.cpp`](plugin/card.cpp),
  [`tests/resync.inc`](tests/resync.inc), [`tools/test-resync.py`](tools/test-resync.py)):
  - Nach `2` aufeinanderfolgenden `5 s`-`DESYNC`-Checks (außerhalb von Pause/`SkyCam`/Cutscenes) fordert `ResyncController` gezielt nur die betroffenen Achsen (`World`, `Roles`, `WorldState/IPLs`, `Entities`-Create/Update-Delta + `EntitySummary`-Waisenbereinigung, frisches Positionssample — niemals Zwangs-Teleport) mit `15 s`-Cooldown nach.
  - F4-Werkzeug **„Welt neu abgleichen (S12.6)“**, `diag-*.txt`-Block `Resync (S12.6)` und CSV-Spalten `ev_resync_in,ev_resync_out`; `test-resync.py` (10 % Verlust + 20 ms Latenz) **ALL PASSED** (`auto=1, tx=1, sum=1, ack=1, rem=2, healed=1`).
- **S13.1* Discord-Pipe-Keepalive & ruhiges Reconnect-Logging (`OV-23`)**
  ([`core/include/luzlink/discord.h`](core/include/luzlink/discord.h), [`core/src/discord.cpp`](core/src/discord.cpp),
  [`plugin/discord_rpc.h`](plugin/discord_rpc.h), [`plugin/discord_rpc.cpp`](plugin/discord_rpc.cpp),
  [`tests/discord.inc`](tests/discord.inc)):
  - Sendet bei ruhender Pipe alle `15 s` einen leichten `DiscordOp::Ping`-Keepalive-Frame gegen den 30-s-Idle-Timeout von Discord Desktop und protokolliert `Discord RPC connected on IPC pipe X` nur beim Erst-Connect, Pipe-Wechsel oder `[discord] probe=1`.
- **S12.9 Kontrollierter Rauchtest-Installer & S12.8 1-Klick-Mitspieler-Paket `v0.14.0` (`OV-06`)**
  ([Doku](docs/verteilung.md) · [`tools/install.ps1`](tools/install.ps1), [`tools/package.ps1`](tools/package.ps1),
  [`tools/dist/Install-LuzLink.cmd`](tools/dist/Install-LuzLink.cmd),
  [`tools/dist/Update-LuzLink.cmd`](tools/dist/Update-LuzLink.cmd),
  [`tools/dist/Uninstall-LuzLink.cmd`](tools/dist/Uninstall-LuzLink.cmd),
  [`docs/live-tests.md`](docs/live-tests.md)):
  - Version einheitlich auf **`0.14.0`** (`kLinkVersion = 0x000E00`, Manifest, F4-Karte, Discord-Tooltip, Paket); F4-Handshake zeigt bei Versionsabweichung direkt das benötigte `LuzLink-v<Partner>-win64.zip` + `Update-LuzLink.cmd`.
  - `tools/install.ps1 -BuildDir build\s124` (Gate: `coretest 7568/0`, `audit-natives 442/0`, `i18n.de 366/0`, `30 s` Begleiter-Smoke-Test, `LuzHook.log` `0` FAULTs, Backup + Auto-Rollback, `OV-04` `LuzHook.dll`-Sync) erfolgreich gelaufen; `dist\LuzLink-v0.14.0-win64.zip` (`2,41 MB`, 9 Dateien inkl. `LuzHook.dll` & Windows-Defender-UDP-Firewall-Skripten) + `SHA256SUMS.txt` gebaut & verifiziert.
  - S12.9-Abnahme-Zähler im Kopf von [docs/live-tests.md](docs/live-tests.md) ergänzt samt Live-Tests `CP01–CP04`, `RS01–RS02`, `IN01–IN02`.

## Bereit zur Spielabnahme · S2.5 Blick & Kopf, S2.8 Stimme (Ambient Speech), S8.1* Host-Stand-Aktivierung & S8.5* Figurenwechsel-Schutz (2026-12-13)

- **S2.5 Blick & Kopf + S2.8 Stimme (Ambient Speech) + S8.1* Host-Stand-Aktivierung & S1.3* Story-Prüfung + S8.5* Figurenwechsel-Schutz**
  ([Blick](docs/blick.md) · [Stimme](docs/stimme.md) · [Story](docs/story.md) · [Engine-Befunde](docs/research/s28s8.md) ·
  `core/include/luzlink/look.h`, `core/include/luzlink/speech.h`, `core/src/speech.cpp`,
  `core/include/luzlink/compat.h`, `core/src/compat.cpp`, `core/include/luzlink/story.h`, `core/src/story.cpp`,
  `core/include/luzlink/mission.h`, `core/src/mission.cpp`, `plugin/game.h`, `plugin/game.cpp`,
  `plugin/mission.cpp`, `plugin/storycoop.h`, `plugin/storycoop.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`,
  `tests/s28s8.inc`, `tools/fakepeer.cpp`, `tools/test-s28s8.py`, `docs/live-tests.md`):
  - **Offline-Engine-Disassembly (`game_scarlett_master.exe` 1.0.2.1):**
    - `TASK_LOOK_AT_ENTITY` (`0x794E332BFAC1C285`) als Absturzfalle für normale `Entity`-Handles nachgewiesen (`0x044C7530 → 0x044E1620` erwartet interne RAGE-Objektzeiger) und strikt vermieden; `TASK_CLEAR_LOOK_AT` (`0x4E646976F07FB0E2`), `GET_PLAYER_SWITCH_STATE` (`0xF138ABC713B17A4C`) und `STOP_PLAYER_SWITCH` (`0xF96536DD12A0B022`) als 100 % null-sicher verifiziert.
    - Ursache des stillen `T95`-Verhaltens von `PLAY_PED_AMBIENT_SPEECH_NATIVE` (`0xD72BDB9D71FB0122`) bei `0x02AAA9E0 → 0x02A9E610 → 0x0591B310` gefunden: fehlender `speechParamHash` an `p + 0x1C` und `allowRepeat = 0` an `p + 0x45`.
    - `_QUEUE_SAVEGAME_OPERATION` (`0x028BB810 → 0x0289F220`) nimmt nur `op <= 1` ohne Slot-/Pfadparameter — kein Live-SARC-Hot-Swap in 1.0.2.1 möglich.
  - **S2.5 Blick & Kopf (`[ghost] look=1` Standard):**
    - Neuer `LookSmoother` (`<= 160°/s` Nachführ-Limit, `2,5°` Totzone, `350 ms` Augenkontakt-Hysterese) mit striktem S5.3-Ziel-Vorrang (`yieldedToAim`), hybrider Kopf-IK (`SET_IK_TARGET` direkt auf lokalen `SKEL_Head = 31086` bei Augenkontakt, geglätteter Weltpunkt sonst) und sauberem `TASK_CLEAR_LOOK_AT`.
  - **S2.8 Stimme / Ambient Speech (`[ghost] speech=1` Standard, `Ev::Speech = 12`):**
    - `game::speak()` repariert mit `p + 0x1C` Fallback-Kette (`SPEECH_PARAMS_FORCE_NORMAL` / `ALLOW_REPEAT` / `STANDARD`) + `p + 0x45 = 1`; reiner Core `SpeechSync` mit Baseline-Schutz, 16-Einträge-Dedup-Ring, Ratenlimit und `35 m`-Hörbarkeitsfilter; F4-Testaktion *„Test-Sprachzeile senden (S2.8)“*.
  - **S8.1* Crash-sichere Host-Stand-Aktivierung (`F9`/`H10`) & S1.3* Story-Fortschrittsvergleich:**
    - `unpackStorySlot(...)` + 1-Klick-Aktion *„Host-Stand aktivieren (mit Backup, S8.1)“* mit zwingendem `savesBackup("before-luzlink-coop-activate")`, Staging unter `staged-host-story/<SARCxxxx>/`, `coop-active-save.ini`-Sentinel und automatischem `savesRestore` per `GetProcAddress`; neuer `Check::Kind::Story`-Eintrag im F4-Verbindungs-Tab.
  - **S8.5* Zweistufiger Figurenwechsel-Schutz (`F12`, `[story] wheel=1`, `switch_mode=block|restore|swap`):**
    - Erweiterte 5-Hash-Charakterrad- & Schnellwahl-Sperre (Tastatur + Gamepad) standardmäßig im Koop aktiv; Früherkennung per `GET_PLAYER_SWITCH_STATE` + sofortiger Abbruch per `STOP_PLAYER_SWITCH` im Modus `block` **nur außerhalb aktiver Story-Missionen** (erzwungene Story-Wechsel laufen unangetastet durch `Ev::Cutscene 0x85`).
  - **Diagnose, Manifest & Verifikation (`build/s28s8`):**
    - F4-Diagnose-Zeile `DiagLookSpeech` & `diag-*.txt`-Block `Look & Speech (S2.5/S2.8) + Switch (S8.5)`, `manifests/LuzLink.luz.json` (`0 missing i18n.de`), `coretest: 7416 passed, 0 failed`, `tools/test.ps1 -BuildDir build/s28s8` (`all passed`), `tools/test-s28s8.py build/s28s8` (`PASS speech_s28_udp`), `tools/test-story.py` & `tools/test-storycoop.py` (`ALL PASSED`), `tools/audit-natives.py` (`0 unresolved, 0 blacklist, 0 ABI warnings`); [Live-Tests LK01–LK03, ST81, ST85](docs/live-tests.md#s25-s28-s81--s85--blick-stimme-host-stand-aktivierung--figurenwechsel-schutz-ports-27324--27334) offen.

## Bereit zur Spielabnahme · S13 (S13.1–S13.5) Discord Rich Presence, Live-Aktivitäten, Spieleinladungen & Kaltstart-Beitritt (2026-12-13)

- **S13.1–S13.5 Discord RPC & 1-Klick-Koop-Lobby**
  ([Doku](docs/discord.md) · [`core/include/luzlink/discord.h`](core/include/luzlink/discord.h),
  [`core/src/discord.cpp`](core/src/discord.cpp), [`core/include/luzlink/discord_pipe.h`](core/include/luzlink/discord_pipe.h),
  [`core/src/discord_pipe.cpp`](core/src/discord_pipe.cpp), [`plugin/discord_rpc.h`](plugin/discord_rpc.h),
  [`plugin/discord_rpc.cpp`](plugin/discord_rpc.cpp), [`plugin/view.h`](plugin/view.h), [`plugin/main.cpp`](plugin/main.cpp),
  [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/card.h`](plugin/card.h),
  [`plugin/card.cpp`](plugin/card.cpp), [`manifests/LuzLink.luz.json`](manifests/LuzLink.luz.json),
  [`tests/discord.inc`](tests/discord.inc), [`tools/fakepeer.cpp`](tools/fakepeer.cpp),
  [`tools/test-discord.py`](tools/test-discord.py), [`docs/live-tests.md`](docs/live-tests.md)):
  - **S13.1 Native Win32-Named-Pipe-IPC (`\\.\pipe\discord-ipc-0..9`):**
    - Vollständig ohne externe `discord-rpc.dll`/Social-SDK-DLL; bounds-geprüftes `[uint32_le op, uint32_le len]`-Framing (`<= 64 KiB`), sicherer JSON-Parser (`<= 16` Schachtelungsebenen), `5 s`-Rate-Limit, `15 s`-Reconnect-Backoff.
    - **`0,00 ms` im Skript-Tick & `OV-15`-Hot-Reload-fest:** Eigener Hintergrund-Worker liest ausschließlich immutable `std::shared_ptr<const View>`, nutzt `PeekNamedPipe` + `stopEvent` + `FreeLibraryAndExitThread`, schickt bei `Einfg` sofort `SET_ACTIVITY: null` und ruft **null Spiel-Natives** auf.
  - **S13.2 & S13.3 GTA-VI-Anzeige, Charakter-Badges & dynamische Live-Aktivitäten:**
    - Unterstützt `status_display_type` (`0 = Spielname`, `1 = Zustand`, `2 = Details`), GTA-VI-Artwork-Keys (`gtavi_coop`, `gtavi_story`, `gtavi_heist`, `gtavi_chase`), dynamische Lead-Badges (`char_jason` / `char_lucia` live bei `T`-Rollentausch) und Sitzungs-Timer (`timestamps.start`).
    - Prioritätsleiter über alle Subsysteme: Niederschlag/Wiederbelebung (`S5.8`) > Zwischensequenz/Story-Mission (`S8.2`/`S8.7`) > Ladenüberfall (`S6.1`) > Polizei-Verfolgung (`★ 1–6`, `S3.4`) > Heli/Flugzeug/Boot/Drive-by/Gemeinsames Fahrzeug (`S4`) > Werkstatt/Safehouse/Laden/Nebenaktivität/Innenraum (`S7`/`S9`) > Freeroam (`> 320 m` getrennt + `· Pausiert`), inkl. SHA-256-abgeleiteter `party.id` (`[1, 2]` / `[2, 2]`, `privacy: 0`).
  - **S13.4 Volle Discord-Spieleinladungen (`+ → Zum Spielen einladen`), Ask-to-Join & 1-Klick-Direktbeitritt:**
    - Host übergibt bei `allow_join=1` seinen S1.10-`LZ-…`-Einladungscode als `secrets.join` (bei vollem `[2, 2]` automatisch entfernt; bei `allow_join=0` sauberer Info-Button-Modus ohne `secrets`-Kollision).
    - Abonniert `ACTIVITY_JOIN` und `ACTIVITY_JOIN_REQUEST`: eingehende Beitrittsanfragen erscheinen als `luzui`-Toast + ganz oben in F4 → *Sitzung* (`SEND_ACTIVITY_JOIN_INVITE` / `CLOSE_ACTIVITY_REQUEST`, `60 s` TTL, optional `auto_accept_friends=1`); eingehende `ACTIVITY_JOIN`-Secrets werden streng über S1.10 `decodeInvite()` geprüft und direkt als `Cmd::Join` (S1.10 + `SkyCam`-Anflug) gestartet.
  - **S13.5 Kaltstart-Auto-Join (`HKCU\Software\Classes\discord-<appid>`), Datenschutz, Diagnose & Offline-Tests:**
    - Admin-freie HKCU-Registrierung/Entfernung in F4 samt `mods\Luz\LuzLink\discord-launch.ps1` und `pending-discord-join.txt` (`180 s` TTL, Sofort-Löschung beim Einlesen, Vorrang vor `S1.7` `resume()`).
    - Neue Sektion `[discord]` in `LuzLink.ini` & `manifests/LuzLink.luz.json` (`i18n.de: 361/361, 0 missing`), F4-Diagnose-Zeile + `diag-*.txt`-Block `Discord RPC (S13)` (ohne Klartext-Einladungscodes), Live-Tests `DC01–DC08` (Port `27337`).
    - Verifiziert in `build/s13`: `coretest: 7374 passed, 0 failed`, `tools/test-discord.py build/s13` **ALL PASSED** (ohne installiertes Discord), `tools/test.ps1 -BuildDir build/s13` **all passed**, `tools/audit-natives.py --risky` (`0 unresolved, 0 blacklist, 0 ABI warnings`).

## In Arbeit · S11.2 `SkyCam`-Wechselfilter & Whoosh-Ton + S11.3 Sanfte Alpha-/Fade-Übergänge (2026-12-13)

- **S11.2 Filter & 3-Sprung-Whoosh-Ton beim `SkyCam`-Flug (`FX2`) sowie S11.3 Sanfte Alpha-/Fade-Übergänge (`[hud]`)**
  ([Konzept](docs/praesentation.md) · [Engine-Befunde](docs/research/praesentation.md) · `core/include/luzlink/presentation.h`,
  `core/src/presentation.cpp`, `plugin/presentation.h`, `plugin/presentation.cpp`, `plugin/skycam.h`, `plugin/game.h`,
  `plugin/game.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`,
  `plugin/card.cpp`, `manifests/LuzLink.luz.json`, `tests/presentation.inc`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    `GRAPHICS::_ANIMPOSTFX_PLAY_TAG` (`0x4750A74C6472A2B3`), `_ANIMPOSTFX_STOP_STACKHASH_POSTFX`
    (`0x0A91EC79125A3413`), `_ANIMPOSTFX_IS_STACKHASH_PLAYING` (`0x651F95D81107C58A`), `ENTITY::SET_ENTITY_ALPHA`
    (`0xE2618458F20896D4`), `GET_ENTITY_ALPHA`, `RESET_ENTITY_ALPHA` sowie `CAM::_INITIATE_SCREEN_FADE_OUT` /
    `_REVOKE_SCREEN_FADE_OUT` (eigene kollisionsfreie `fadeId = 0x4C5A5452` `"LZTR"`) per Disassembly als 100 %
    null-sicher verifiziert (`audit-natives.py`: 68 Dateien / 439 Unique-Hashes, `0 unresolved`, `0 blacklist`,
    `0 Source ABI warnings`).
  - **S11.2 `SkyCam`-Wechselfilter, Hop-Lichtimpulse, optionales `FX2`-PostFX & 3-Sprung-Whoosh-Ton:**
    Reiner Core-Sequenzer `PresentationEngine` für alle 8 Flug-Cues (`AscendHop1..3`, `PanWhoosh`, `DescendHop1..3`,
    `LandSoft`), `luzui`-D2D1-Vollbild-Wechselfilter (kühles Höhen-Blaugrün → warmes Abstiegs-Gold, Rand-Vignette,
    `200 ms`-Hop-Impulse auf dem Render-Thread bei `0,00 ms` Skript-Last), optionaler `[hud] skycam_postfx_hash`-Hook
    für `_ANIMPOSTFX_PLAY_TAG` mit garantierter Stop-Symmetrie sowie 8 einmalig im RAM synthetisierte 16-Bit-PCM-Whoosh-
    WAVs (`PlaySoundW` `SND_MEMORY | SND_ASYNC`, null Soundbank-Risiko).
  - **S11.3 Sanfte Alpha-/Fade-Übergänge:**
    Sanftes Puppen-Alpha-Einblenden (`0 → 255` in `450 ms`, abgeschlossen durch `RESET_ENTITY_ALPHA`) bei Spawn und
    S3.10-Fern-Rückkehr, sanftes Puppen-Alpha-Ausblenden (`255 → 0` in `550 ms`) vor `puppet_.destroy()` bei
    Verbindungsabbruch, smaragdgoldener Revive-Randimpuls bei S5.8-Wiederbelebung, weiche Schwarzblende inkl. harter
    `2400 ms`-Notfall-Rücknahme bei S8.8-Checkpoints sowie Übergangs-Blende bei Trennung und `Body::restore`.
  - **F4-Vorschau, Diagnose, Manifest & Tests (`build/s11`):**
    Offline- & Online-Vorschauaktionen in **F4 → Sitzung** (*„SkyCam-Effekt & Ton testen (S11.2)“*, *„Sanften Übergang
    testen (S11.3)“*), Diagnose-Zeile `DiagPresentation` & `Presentation (S11.2/S11.3)`-Block in `diag-*.txt`, 3 neue
    `[hud]`-Schalter in `manifests/LuzLink.luz.json` (`i18n.de: 361/361, 0 missing`), `tests/presentation.inc`
    (`coretest: 7374 passed, 0 failed`), `tools/test.ps1 -BuildDir build/s11` (`all passed`) und UDP-Regression
    `tools/test-presence.py build/s11` (ALL PASSED); [Spieltests FX01–FX06](docs/live-tests.md#s112--s113-skycam-filter-whoosh-ton--sanfte-übergänge-port-27323-konzeptpraesentationmd) (Port `27323`) offen.

## Abgeschlossen · Phase 0 / S12.10 Performance-, Absturz- & Native-Härtung (`OV-14`..`OV-17` & `OV-02`) (2026-12-13)

- **Phase-0-Vollhärtung ohne neue Gameplay-Features**
  ([Native-Prüfung](docs/research/natives-pruefung.md) · `tools/audit-natives.py`, `plugin/safe_ecs.h`,
  `plugin/main.cpp`, `plugin/view.h`, `plugin/card.h`, `plugin/card.cpp`, `plugin/card_comms.cpp`,
  `plugin/game.h`, `plugin/game.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `plugin/worldstate.h`,
  `plugin/worldstate.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`, `core/include/luzlink/diag.h`,
  `core/src/diag.cpp`, `core/include/luzlink/worldstate.h`, `core/src/worldstate.cpp`, `tests/coretest.cpp`,
  `../luzhook/luz/src/ui/overlay.cpp`, `../luzhook/src/outfit.cpp`):
  - **Paket A — Native-, Spinlock- & ABI-Absicherung (`OV-14` / `OV-17`):**
    - Neues statisches & Disassembly-Audit-Skript [`tools/audit-natives.py`](tools/audit-natives.py)
      (`--strict-abi`, `--depth 2` auf `game_scarlett_master.exe`): `68` Plugin-Dateien, `1.337` Aufrufstellen,
      `439` eindeutige Native-Hashes (`288 >= corroborated`, `151 < corroborated`, `7` `*_THIS_FRAME`-Globals),
      `0` Blacklist-Treffer (`docs/richtlinien.md` §4), `0` nicht aufgelöste Aufrufe, `0` Quellcode-ABI-Warnungen.
    - Abgesicherte ECS-/Entity-Vorbedingungen und lockfreie SEH-Leser in [`plugin/safe_ecs.h`](plugin/safe_ecs.h)
      (`readCurrentVehicleItemSafe`, `readVehicleDirtLevelSafe`, `isPedACopSafe`, `getDoorFromEntitySafe`,
      `hasScriptThreadTable`, `isAnimalSafe`, `isDangerousAnimalSafe`, `isLargeAnimalSafe`, `canMutateVehModItems`,
      `canUsePedSeat`, `canUsePedIntelligence`, `canSetVehicleHandbrake`, `canUsePedSky`, `canApplyOutfitCollection`,
      `canUsePedKitData`, `canUsePedWetness`, `canQueryLawVehicle`, `canQueryVehicleWindow`, `canSetTyresCanBurst`,
      `canDamageObjectFrag`); `_IS_CUTSCENE_PLAYING` (`body.cpp`, `mission.cpp`, `storycoop.cpp`) und
      `CREATE_ANIM_SCENE` (`storycoop.cpp`) mit `ecs::hasScriptThreadTable()` gegated; `SET_VEHICLE_STEER_BIAS`
      (`0x04EC2D10`) entfernt; vollständige `151`-Native-Prüfliste in
      [docs/research/natives-pruefung.md](docs/research/natives-pruefung.md) dokumentiert.
  - **Paket B — Race-freies `Einfg`-Hot-Reload & UI-Thread-Sicherheit (`OV-15`):**
    - `shutdownPlugin(bool)` mit atomarem `g_unloading`, sofortigem `keyboardHandlerUnregister` + `closeAllSockets` +
      `DiscordRpc::stop()` + `PresentationController::stopAudio()` (`PlaySoundW(nullptr, nullptr, 0)` gegen
      Async-Memory-WAV-UAF) in `onScriptGone` (idempotent zu `DllMain(DLL_PROCESS_DETACH)`), Event-Signal
      `g_beatStopEvent` für `pauseBeat` (`< 0,1 ms`) und `std::atomic<Ghost*> g_ghost` in `plugin/main.cpp`.
    - `Bridge::publish(std::shared_ptr<const View>)` mit unveränderlichen Snapshots ohne String-/Vektor-Tiefenkopien
      im `luzui`-Render-Thread (`plugin/view.h`), atomare UI-Zustände (`amount_`, `hudShown_`,
      `chatResetPending_`) und renderthread-exklusives `close()` in `Card` (`plugin/card.h`, `plugin/card.cpp`,
      `plugin/card_comms.cpp`), sowie `std::atomic` / `SRWLOCK g_wakeLock` im `luzui`-Overlay
      (`../luzhook/luz/src/ui/overlay.cpp`).
  - **Paket C — Performance-Umbau & Tick-Profiler (`OV-16` / `S12.5`):**
    - `netLock_` in `Ghost` eng auf `pollNet`, `flushNet`, `stop`, `goodbye`, Handshakes und punktuelle
      `link_`-Aufrufe begrenzt (`inControllers_`-Guard im synchronen Controller-Pfad — **niemals** über `draw()` oder
      `WAIT`), plus asynchroner 64-Bit-Model-Prewarmer (`prewarmModel64` mit `0x9DB903CF05D701C5` / `0x622A2E49ED7C4747`)
      in `Puppet`, `Body`, `Gunplay` und `SharedWorld::spawnCopy` (kein `251 ms`-Fiber-Blockieren mehr).
    - `SharedWorld` (`plugin/shared.h/.cpp`): `O(1)`-Hash-Index `byEntity_`, `allowedCache_`, entkoppelte
      Interaktions-/Ambient-Scans (`scanPhase_` @ `100 ms` vs. `ambPhase_` @ `250 ms` auf getrennten Ticks) und
      harte Tick-Budgets (`max. 2` Adoptions, `max. 1` schweres `readDescription` priorisiert für `PlayerVehicle`,
      `max. 1` `spawnCopy`, `max. 1` `applyDescription` pro Tick).
    - `WorldStateController` (`core/include/luzlink/worldstate.h`, `core/src/worldstate.cpp`, `plugin/worldstate.cpp`):
      `IplSliceAccumulator` zerlegt den Swiss-Table-IPL-Scan in **16 Zeitscheiben à 256 Gruppen** (`<= 132 KiB`/Tick).
    - Einmaliger `LocalFrameCache` pro Tick (`beginLocalFrame`) über `Ghost`, `LocalReader`, `SharedWorld` und alle
      Controller; `checksDirty_` drosselt `View`-Vergleiche auf `<= 4 Hz` bzw. Ereignisse; dauerhafter 7-Phasen-Profiler
      (`TickPhasesUs`: `pollNet`, `controllers`, `shared`, `worldState`, `sendLocal`, `draw`, `flushNet`) in `diag-*.txt`
      mit ratenlimitiertem `PROF slow tick > 5,0 ms`-Log ins `LuzHook.log`.
  - **Paket D & E — Bewegungsglätte (`OV-02`), Timer & Verifikation:**
    - `SyncMonitor::localThreshold(speed)` (`5.0f + 0.35f * speed`), 3-Stufen-Korrektur (`reconcile`), sowie `uint32_t`-Rollover-
      und `0`-Sentinel-Schutz (`timeDiff`, `now ? now : 1`) in `plugin/game.cpp` & `plugin/ghost.cpp`.
    - Neue Regressionstests (`testHardening()`) in `tests/coretest.cpp` (`IplSliceAccumulator`, `TickPhasesUs`,
      32-Bit-Timer-Rollover, `OV-02` & Wire/Link-Fuzzing): **`coretest` komplett grün**,
      `tools/test.ps1` (`all passed` für `build` & `build/hardening`), **`audit-natives.py --strict-abi` (`0` Fehler)**
      und **alle `28 / 28` Python-UDP-Suiten (`tools/test-*.py`) bestanden** (nach Anpassung des `story_save`-Verlust-Timeouts
      in `tools/test-dialogue.py` von `5 s` auf `7 s` analog `tools/test-mission.py` bei unveränderten Assertions).

## In Arbeit · S9.2 Innenräume & RAGE-Portal-Tracker-Refresh + S9.3 Nebenaktivitäten parallel (2026-12-13)

- **S9.2 Innenräume & RAGE-Portal-Tracker-Refresh sowie S9.3 Parallele Nebenaktivitäten (`Ev::Presence = 25`, `[world]`)**
  ([Konzept](docs/presence.md) · [Engine-Befunde](docs/research/presence.md) · `core/include/luzlink/presence.h`,
  `core/src/presence.cpp`, `plugin/presence.h`, `plugin/presence.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`,
  `tools/fakepeer.cpp`, `tools/test-presence.py`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    Alle 14 verwendeten `INTERIOR`-, `ENTITY`- und `TASK`-Natives (u. a. `GET_INTERIOR_AT_COORDS`,
    `PIN_INTERIOR_IN_MEMORY`, `UNPIN_INTERIOR`, `IS_INTERIOR_READY`, `FORCE_ROOM_FOR_ENTITY`,
    `CLEAR_ROOM_FOR_ENTITY`, `RETAIN_ENTITY_IN_INTERIOR`, `RESET_ENTITY_ALPHA`, `SET_ENTITY_VISIBLE`,
    `IS_PED_USING_ANY_SCENARIO`) per Disassembly auf NULL-Sicherheit und ABI verifiziert (`0 unresolved`,
    `0 blacklist`, `0 Source ABI warnings`, 437 Unique-Hashes geprüft).
  - **Core-Protokoll & Zustandsmaschine (`Ev::Presence = 25`, `PresenceOp 1..7`):**
    Bounds-geprüfter Wire-Codec für `InteriorEnter`, `InteriorRoomChange`, `InteriorExit`, `ActivityState`,
    `ActivityInvite`, `ActivityInviteReply` und `ActivityResult` inkl. 32er-Dedup-Ring, `250 ms` Türschwellen-Debounce,
    `1000 ms` Portal-Refresh-Cooldown, `1500 ms` SyncMonitor-Portal-Mute, überlaufsicherer `30 s`-Einladungs-Ablaufzeit
    und gleichzeitiger Non-Interference-Verfolgung unabhängiger Nebenaktivitäten.
  - **Plugin-Integration (`PresenceController`, `LocalFrameCache`, `< 0,05 ms @ 2 Hz`):**
    Koordinatenbasierte Interior-Auflösung (`GET_INTERIOR_AT_COORDS` mit `IS_VALID_INTERIOR`-Fallback), asynchrones
    Vorladen (`PIN_INTERIOR_IN_MEMORY` + `IS_INTERIOR_READY`), automatischer + manueller RAGE-Portal-Tracker-Refresh
    (`FORCE_ROOM_FOR_ENTITY` + `RETAIN_ENTITY_IN_INTERIOR` + `RESET_ENTITY_ALPHA` + `SET_ENTITY_VISIBLE`),
    garantierte `CLEAR_ROOM_FOR_ENTITY`/`UNPIN_INTERIOR`-Aufräumung bei Exit/Leave/`Einfg`, automatische
    Szenario-Erkennung außerhalb von Missionen sowie F4-Steuerung und optionale SkyCam-Beitrittsflüge.
  - **Diagnose, F4-UI, Manifest & Tests (`build/s9`):**
    `EvKind::Presence` + CSV-Spalten `ev_pres_in,ev_pres_out`, `Interiors & Activities (S9.2/S9.3)`-Block in
    `diag-*.txt`, F4-Sitzungsaktionen, Diagnose-Zeile & `[world]`-Schalter, 4 neue `[world]`-Einstellungen in
    `manifests/LuzLink.luz.json` mit 100 % `i18n.de`-Abdeckung, `tests/presence.inc`
    (`coretest: 7238 passed, 0 failed`), `tools/test.ps1 -BuildDir build/s9` (`all passed`), `fakepeer --scenario
    presence`, 2-Prozess-UDP-Test `tools/test-presence.py` (ephemerer Port `0`, 10 % Verlust + 25 ms Latenz:
    ALL PASSED), Regressionen (`test-streaming.py` & `test-storycoop.py` ALL PASSED);
    [Spieltests PR01–PR06](docs/live-tests.md#s92--s93-innenräume-portal-tracker--nebenaktivitäten-parallel-port-27335-konzeptpresencemd) (Port `27335`) offen.

## In Arbeit · S10.4 3D-Welt-Pings & S10.8* Bildschirmrand-Kompasspfeile (2026-12-13)

- **S10.4 3D-Pings (`Ev::Comms = 22` Sub-Tag `Ping3D = 4`) und S10.8* Bildschirmrand-Kompasspfeile**
  ([Konzept](docs/comms.md) · [Engine-Befunde](docs/research/comms-ping.md) · `core/include/luzlink/comms.h`,
  `core/src/comms.cpp`, `plugin/comms.h`, `plugin/comms.cpp`, `plugin/card_comms.cpp`, `plugin/ghost.h`,
  `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`,
  `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    `SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE` (`0x5CE1AA79C886F927`) und
    `SHAPETEST::GET_SHAPE_TEST_RESULT` (`0xAEF704E212175383`) per Disassembly geprüft (`0x01ABA22C`/`0x01ABA236`
    schreiben `endCoords`/`surfaceNormal` per `vmovaps` → zwingend `alignas(16)`-Puffer, `p5=TRUE` filtert sauber
    auf Ped/Vehicle/Object; `audit-natives.py`: `0 unresolved`, `0 blacklist`, `0 Source ABI warnings`).
  - **S10.4 3D-Pings (`Ping3D = 4`, `27 B` fix):**
    Kurzer Tastendruck (`B`, konfigurierbar via `[comms] ping_key`, oder **F4 → Sitzung → 3D-Ping setzen**) markiert
    den anvisierten Kamerapunkt oder heftet sich live an eine geteilte S3.1-Entity (`targetNetId`), eskaliert bei
    Doppel-Tipp (`<= 700 ms`, `<= 4 m`) automatisch auf `PingKind::Danger` (roter Puls), hält `6 s` (32-Bit-wrap-sicher,
    Ratenlimit `3` Burst / `1,5 s`) und spielt einen nicht-blockierenden In-Memory-PCM-Ping-Ton (`[comms] ping_sound=1`).
  - **S10.8* Bildschirmrand-Kompasspfeile (`computeEdgeArrow`, `[hud] edge_arrows=1`):**
    Sobald der Partner oder ein aktiver S10.4-Ping außerhalb des Sichtfelds liegt, zeigt `card_comms.cpp` (Render-Thread,
    null Spielaufrufe) eine dezente Rollen-/Ping-Pille mit gerichtetem Pfeil und Distanz am Bildschirmrand.
  - **Diagnose, Manifest & Tests (`build/s1048`):** Ping-Zähler in `DiagComms` & `diag-*.txt` (`Comms (S10)`),
    4 neue `[comms]`/`[hud]`-Einstellungen + Hotkey `B` in `manifests/LuzLink.luz.json` (**`i18n.de: 337/337, 0 missing`**),
    erweiterte Unit-Tests in `tests/comms.inc` (`coretest: 7238 passed, 0 failed`), `fakepeer --scenario chat` +
    2-Prozess-UDP-Test `tools/test-comms.py build/s1048` (`ALL S10 COMMS UDP TESTS PASSED`, sauber & 30 % Verlust) sowie
    `tools/test.ps1 -BuildDir build/s1048` (`all passed`);
    [Spieltests CH09–CH12](docs/live-tests.md#s10-karte-chat-und-partner-anzeige-port-27330-konzept) (Port `27330`) offen.

## In Arbeit · S8.3 Fern-Missions-Entities, S8.5 Figurenwechsel-Modus, S8.6 Dialoge/Anrufe & S8.10 Koop-Speichern (2026-12-13)

- **S8.3 Fern-Missions-Entities (`250 m`), S8.5 Charakterrad-Sperre & `switch_mode=restore|swap`, S8.6 Dialoge, Untertitel, Handy-Anrufe & Speech-Replay (`Ev::Dialogue = 29`) und S8.10 Koordiniertes Koop-Speichern (`SaveCheckpoint`/`SaveAck` auf `Ev::MissionState = 28`)**
  ([Konzept](docs/dialoge.md) · [Engine-Befunde](docs/research/dialoge.md) · `core/include/luzlink/dialogue.h`,
  `core/src/dialogue.cpp`, `core/include/luzlink/mission.h`, `core/src/mission.cpp`, `core/include/luzlink/entities.h`,
  `core/src/entities.cpp`, `plugin/dialogue.h`, `plugin/dialogue.cpp`, `plugin/mission.h`, `plugin/mission.cpp`,
  `plugin/shared.h`, `plugin/shared.cpp`, `plugin/economy.h`, `plugin/economy.cpp`, `plugin/ghost.h`,
  `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`,
  `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    Alle 6 neuen Lese-Natives (`AUDIO::_IS_ANY_CONVERSATION_PLAYING`, `AUDIO::IS_ANY_SPEECH_PLAYING`,
    `AUDIO::IS_SCRIPTED_SPEECH_PLAYING`, `AUDIO::_IS_PED_IN_ANY_CONVERSATION`,
    `MOBILE::_GET_PLAYER_MOBILE_PHONE_MODE`, `MISC::_IS_AUTO_SAVE_PENDING`) per Disassembly auf NULL-Sicherheit und
    ABI verifiziert (`0 unresolved`, `0 blacklist`, `0 Source ABI warnings`).
  - **S8.6 Dialoge, Untertitel & Handy-Anrufe (`Ev::Dialogue = 29`):**
    Bounds-geprüfter Wire-Codec (`ConversationStart`, `Line`, `ConversationEnd`, `PhoneCallStart`, `PhoneCallEnd`) mit
    32er-Dedup-Ring, Ratenlimit (`<= 6 Zeilen / 5 s`) und überlaufsicherem Ablauftimer; `2-Hz`-Observer im Skript-Fiber,
    `luzui`-Untertitel-Leiste unten mittig, „Partner telefoniert“-Pille oben mittig sowie optionales Puppen-Speech-Replay
    (`game::speak`, umschaltbar via `[story] dialogue_speech=1`) und F4-Test-Dialogzeile.
  - **S8.3 Fern-Missions-Entities (`250 m`):**
    Erweitert Host-Missions-Adoption (`SharedWorld`) und `EntitySync::publish`-Sichtweite für `kDescMission` während
    aktiver Host-Missionen auf `235/250 m` inkl. gedrosseltem `REQUEST_COLLISION_AT_COORD` (`> 150 m`), während
    `Ambient`-Entities strikt bei `140/150 m` bleiben.
  - **S8.5 Figurenwechsel-Optionen:**
    `[story] wheel` (Charakterrad-Sperre) sichtbar in F4 & Manifest sowie `[story] switch_mode=restore|swap`
    (`restore`: vereinbarte Koop-Rollen sicher wiederherstellen; `swap`: bei Story-Figurenwechsel kooperativen
    Rollentausch `roles_.ask` anstoßen).
  - **S8.10 Koordiniertes Koop-Speichern (`MissionOp::SaveCheckpoint = 8` / `SaveAck = 9`):**
    Host erkennt Auto-Saves (`_IS_AUTO_SAVE_PENDING` fallende Kante), Missions-Abschlüsse (`MissionOp::End{Passed}`)
    sowie den manuellen F4-Button „Koop-Fortschritt speichern (S8.10)“; Gast sichert `profile-<rolle>.json` atomar
    (`.tmp` → `MoveFileExW`) ohne seinen Einzelspieler-Spielstand anzutasten und bestätigt mit Digest (`SaveAck`).
  - **Diagnose, Manifest & Tests (`build/s83610`):** `EvKind::Dialogue`, CSV `ev_dlg_in,ev_dlg_out`, `Dialogue & Calls
    (S8.6)` & erweiterter `Mission & Save`-Block in `diag-*.txt`, F4-Diagnose/Aktionen/Einstellungen, 9 neue `[story]`-
    Schalter in `manifests/LuzLink.luz.json` mit 100 % `i18n.de`-Abdeckung (`311/311, 0 missing`), `tests/dialogue.inc`
    (`coretest: 6600 passed, 0 failed`), `fakepeer --scenario dialogue` & `--scenario story_save`, 2-Prozess-UDP-Test
    `tools/test-dialogue.py` (Port `0`, LAN + 15 % DSL-Verlust, ALL PASSED), Regressionen (`test-mission.py` &
    `tools/test.ps1 -BuildDir build/s83610` ALL PASSED);
    [Spieltests DG01–DG08](docs/live-tests.md#s83-s85-s86--s810-fern-missions-entities-figurenwechsel-dialoge--speichern-port-27334) (Port `27334`) offen.

## In Arbeit · S8.1*, S8.4*, S8.7, S8.8 & S8.9 Story-Koop (Save-Guard, Begleiter, Cutscenes, Ziele & Solo-Zuschau-Kamera) (2026-12-13)

- **S8.1* Gast-Autosave-Schutz (`H10`) & Staging (`F9`), S8.4* Begleiter-Hinweise & Cutscene-Freigabe (`F11`), S8.7 `fwAnimScene`-Cutscenes & Kino-Blende, S8.8 Missionsziele/Checkpoints & „Zum Missionsziel fliegen“ und S8.9 Solo-Auto-Zuschau-Kamera**
  ([Konzept](docs/story-coop.md) · [Engine-Befunde](docs/research/story-coop.md) · `core/include/luzlink/storycoop.h`,
  `core/src/storycoop.cpp`, `plugin/storycoop.h`, `plugin/storycoop.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    Alle verwendeten `SAVE`-, `ANIMSCENE`-, `CAM`-, `FADE`- und `BLIP`-Natives offline geprüft (`0 blacklist`,
    `0 unresolved`, `alignas(16)` bei `REMOVE_BLIP`). Disassembly belegt, dass `[gameBase + 0x9DF77C0]` sowohl
    `_SAVEGAME_IS_LOAD_PENDING` als auch `_REQUEST_AUTO_SAVE` steuert und `1.0.2.1` keinen frei parametrierbaren
    In-Place-Slot-Live-Load anbietet → absturzsicherer Zwei-Schichten-Schutz (`H10` + `F9`).
  - **Protokoll (100 % kollisionsfrei zu S8.2 `1..7` & S8.5 `0x85`):**
    - **`Msg::StorySync = 16`** (`StateKey 11`, `Channel::Self`, `0 B/s` im Leerlauf): bitmaskierter Echtzeit-Strom für
      Cutscene-Zeit, 20-Hz-Zuschau-Kamera (`camPos`, Radiant-Rotation, `fov`), Begleiter-Position und primäres Missionsziel.
    - **`Ev::Cutscene = 30` (Sub-Ops `1..5`):** `Start`, `End`, `SkipVote`, `SkipCommit`, `GuestStatus`.
    - **`Ev::MissionState = 28` (Sub-Ops `20..26`):** `ObjectivesSync` (bis zu 4 gelbe Blips + Zieltext),
      `CheckpointReset`, `SoloMissionState`, `CompanionHint`, `StoryDigest` (`S1.3*`), `SaveStageStatus`, `SpectatorMode`.
  - **Umsetzung aller 5 Säulen-Teile:**
    - **S8.1*:** Absturzsicherer H10-Schreibschutz (`FILE_ATTRIBUTE_READONLY` + `before-luzlink-story` +
      `story-save-guard.ini` mit Crash-Recovery), F9-Staging nach `staged-host-story.bin` und S1.3*-`flowDigest`-Abgleich.
    - **S8.4*:** Automatische Puppen-Freigabe während Cutscenes mit `500 ms`-Ruhefenster + `F11`-Begleiter-Hinweise
      (`VI_GET_SECONDARY_PLAYER_PED`) als HUD-Cue statt Zwangssteuerung.
    - **S8.7:** Nativer `ANIMSCENE`-Start bei registriertem `sceneHash` + automatischer Kino-Blenden-Fallback (Weg b,
      `_INITIATE/_REVOKE_SCREEN_FADE_OUT` + `luzui`-Banner) + beidseitige Skip-Abstimmung (per `[story]` umschaltbar).
    - **S8.8:** Bis zu 4 gelbe Missions-Blips (`COLOR_OBJECTIVE = 0x0490DEB3`, PID-Leak-Schutz), Zieltext-Banner,
      **F4 „Zum Missionsziel des Hosts fliegen“** (`SkyCam`) und automatische Checkpoint-/Fehlschlag-Rückholung.
    - **S8.9:** Bei Ein-Figuren-Missionen wechselt der Gast automatisch in die geglättete Host-Zuschau-Kamera
      (`CREATE_CAMERA_WITH_PARAMS`, sicher geparkter Gast-Körper) und kann jederzeit in F4 zwischen Zuschau-Kamera und
      Freigang umschalten.
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::StorySync`, CSV `story_in,story_out`, `Story Co-op` in `diag-*.txt`,
    F4-Sitzungsaktionen, Diagnosezeile, HUD-Banner & 8 neue `[story]`-Einstellungen mit 100 % `i18n.de`-Abdeckung
    (`296/296, 0 missing`), `tests/storycoop.inc` (`coretest: 6597 passed, 0 failed`), `fakepeer --scenario storycoop`,
    2-Prozess-UDP-Test `tools/test-storycoop.py` (Port `0`, 10 % Verlust + 25 ms Lag, ALL PASSED) + Regressionen
    (`test-story.py`, `test-mission.py`, `test-shops.py` ALL PASSED);
    [Spieltests SC01–SC06](docs/live-tests.md#s81-s84-s87-s88--s89-story-koop-port-27334-konzept) (Port `27334`) offen.

## In Arbeit · S8.2 Mission starten, Host-Vorrang & Flug-Einladung (2026-12-13)

- **S8.2 Mission starten (`Ev::MissionState = 28`, Host-Erkennung, Gast-Stillhalten & 30-s-`SkyCam`-Flug-Einladung)**
  ([Konzept](docs/mission.md) · [Engine-Befunde](docs/research/mission.md) · `core/include/luzlink/mission.h`,
  `core/src/mission.cpp`, `plugin/mission.h`, `plugin/mission.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    `MISC::SET_MISSION_FLAG` (`0xA57D0A7C46C570F5` → schreibt globales Byte `[gameBase + 0x98F84A8]`), lockfreier
    SEH-Baseline-Read auf `0x98F84A8`, `ANIMSCENE::_IS_CUTSCENE_PLAYING` (`0x5729033625EDA6F2`),
    `HUD::_UI_IS_MISSION_HUD_ITEM_VISIBLE` (`0x2500C6A2BC6DF401`) und edge-only `LuzHook::flowRun` verifiziert
    (`0 unresolved`, `0 blacklist`); Fehl-Alias `IS_PLAYER_IN_CUTSCENE` (`_IS_PLAYER_IN_VEHICLE_TASK`) verworfen.
  - **Protokoll (`Ev::MissionState = 28`):** Bounds-geprüfter Wire-Codec für alle 7 Ops (`Start`, `Heartbeat`, `End`,
    `Invite`, `InviteReply`, `GuestConflict` sowie S8.8-Anker `Objective`) mit 32er-Dedup-Ring, 600-/1500-ms-Hysterese
    und `15 s`-Stale-Heartbeat-Fallback.
  - **Strikter Host-Vorrang & Gast-Stillhalten:** Gast sichert beim Beitritt seine `[0x98F84A8]`-Baseline, dämpft
    Solo-Missions-Trigger über `SET_MISSION_FLAG(TRUE)` und stellt die Baseline beim Verlassen/`Einfg`-Hot-Reload
    garantiert wieder her; bei lokalem Solo-Trigger meldet der Gast `GuestConflict` (max. `1 / 10 s`).
  - **Flug-Einladung (S9.5) & Cutscene-Freigabe (S8.4):** Automatische 30-s-`SkyCam`-Flug-Einladung bei Missionsstart
    (**F4 → Sitzung → Zur Mission des Hosts fliegen**), manueller F4-Test-Missions-Trigger für Ein-PC-Proben sowie
    saubere Puppen-/SyncMonitor-Freigabe während laufender Missions-Cutscenes (`cutscene_release=1`).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::MissionState`, CSV `ev_mission_in,ev_mission_out`,
    `Mission Start (S8.2)` in `diag-*.txt`, F4-Diagnosezeile „Story-Missionsstart (S8.2)“, Manifest-Seite
    „Story & Missions“ (`[story]`) mit 100 % `i18n.de`-Abdeckung (`273/273, 0 missing`), `tests/mission.inc`
    (`coretest: 6191 passed, 0 failed`), `fakepeer --scenario mission`, 2-Prozess-UDP-Test `tools/test-mission.py`
    (Port `0`, LAN + 15 % DSL-Verlust, ALL PASSED) & `tools/test.ps1 -BuildDir build/s82` (`all passed`);
    [Spieltests M01–M06](docs/live-tests.md#s82-mission-starten-port-27334) (Port `27334`) offen.

## In Arbeit · S7.2, S7.4, S7.5 & S7.6 Läden, Waffen-Aufsätze, Werkstatt & Unterkünfte (+ `LuzHook` Bargeld-Fix) (2026-12-13)

- **S7.2 Läden & `F8`-Schnell-Käufe, S7.4 Waffenladen & Waffen-Aufsätze, S7.5 Werkstatt & Live-Reparatur/-Wäsche und S7.6 Unterkünfte, 4-Platz-Tuning-Garage & kooperatives Schlafen**
  ([Konzept](docs/laeden.md) · [Engine-Befunde](docs/research/laeden.md) · `core/include/luzlink/shops.h`,
  `core/src/shops.cpp`, `plugin/shops.h`, `plugin/shops.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`,
  `../luzhook/src/cash.cpp`):
  - **Ursachen-Fix für `LuzHook`-Bargeld (`../luzhook/src/cash.cpp`):** Disassembly von
    `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` (`0x5C09919CEC2DCB5D`, `0x03E8A2D0 → 0x03EA8150`) belegt
    16-Byte-`Entity`-Aufruf (`vmovups xmm0, xmmword ptr [rax]`). `callCount()` übergibt jetzt beide 64-Bit-Zellen
    `pedRet[0]`/`pedRet[1]`, sodass `g_args[1]` nicht mehr mit `kCashItem` (`0x7C407083`) verschmutzt wird und
    `setStoryCash` zuverlässig funktioniert (`LuzHook.dll` neu bauen!).
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Null-Sicherheit und ABI aller S7.2-/S7.4-/S7.5-/S7.6-Natives
    verifiziert (`GET_CURRENT_PED_WEAPON_ENTITY_INDEX`, `_GET_CURRENT_WEAPON_OBJECT_COMPONENTS` mit RAGE-VI-`ManagedArray`-Layout
    `count @ +0x08 / stride @ +0x10 / elems @ +0x28`, `_ADD_WEAPON_OBJECT_COMPONENTS`, `_IS/_SET_FLASHLIGHT_ON_WEAPON_OBJECT`,
    `SET_VEHICLE_FIXED`, `SET_VEHICLE_DIRT_LEVEL`, `ADD_TO_CLOCK_TIME`, `_FORCE_SET_PED_ARMOUR_ON_BODY_PART`);
    Schein-Natives (`_SET_ITEM_COUNT_FOR_PED`, `GET_WEAPON_OBJECT_TINT_INDEX`) ausgeschlossen.
  - **Protokoll (`Ev::Economy = 24`, kollisionsfrei zu S7.1/S7.6/S7.7 `EconomyOp 1..10`):**
    Sub-Opcode `15` (`WeaponModsEvent`, variable Länge `15..79 B`, 0..16 Komponenten + Taschenlampen-/Schalldämpfer-Flags)
    und Sub-Opcodes `20..29` (`ShopEvent`, `36 B` fix: `ShopState`, `ShopPurchase`, `WorkshopState`, `WorkshopService`,
    `SafehousePresence`, `SafehouseInvite`, `SleepAsk`, `SleepCancel`, `SleepCommit`, `GarageRecall`).
  - **S7.2 + S7.4 + S7.5 + S7.6 Plugin-Umsetzung:**
    - S7.2: Freies gleichzeitiges Einkaufen + `currency_cash`-Abbuchungserkennung + F4-Schnell-Käufe (`Snacks $100`,
      `+120 Munition $150`, `Torso-Schutzweste $250`) als `F8`-Gast-Fallback.
    - S7.4: Automatisches Auslesen (SEH-gesichert) und Anwenden aller Waffen-Aufsätze/Finishes sowie der Waffen-Taschenlampe
      auf die Partner-Puppe beim Waffenwechsel und nach Käufen.
    - S7.5: Beifahrerschutz, Live-Sync über S4.4/S4.5 sowie F4-Schnell-Werkstatt (`Reparieren $250`, `Waschen $50`) mit
      sofortiger Übernahme am Fahrzeug des Partners.
    - S7.6: Unterkunfts-Präsenz & 30-s-Einladung, 4-Platz-Tuning-Garage (`mods\Luz\LuzLink\garage.ini` über S4.4/S4.9
      `SharedWorld::readVehicleDescription`/`spawnPersonalVehicle`) und kooperatives Schlafen (`+6 h`, nur bei Zustimmung beider).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Economy` (`ev_econ_in,ev_econ_out`), `Shops, Weapon Mods & Workshops
    (S7.2/S7.4/S7.5/S7.6)` in `diag-*.txt`, F4-Diagnosezeile, F4-Sitzungsaktionen & 6 neue `[economy]`-Einstellungen in
    `manifests/LuzLink.luz.json` mit 100 % `i18n.de`-Abdeckung (`269/269, 0 missing`), `tests/shops.inc`
    (`coretest: 5909 passed, 0 failed`), `fakepeer --scenario shops`, 2-Prozess-UDP-Test `tools/test-shops.py` (Port `0`,
    10 % Verlust + 25 ms Lag, ALL PASSED), Regressionen (`test-economy.py`, `test-robbery.py`, `test-wanted.py`,
    `tools/test.ps1 -BuildDir build/s7256` ALL PASSED);
    [Spieltests LA01–LA06](docs/live-tests.md#s72-s74-s75--s76-läden-waffen-aufsätze-werkstatt--unterkünfte-port-27333-konzept) (Port `27333`) offen.

## In Arbeit · S8.1 Spielstandskopie und S8.5 Figurenwechsel · 13.12.2026

- [Story](docs/story.md) mit expliziter Freigabe über F4, Gast-Backup, fragmentiertem Transfer über `Ev::SaveTransfer (27)`, SHA-256 und isoliertem RAM-Slot. Bereinigung bei Sitzungswechsel. Aktiver Gastspielstand bleibt unverändert. F9 und H10 offen.
- `Ev::Cutscene (30)` mit Untertyp 0x85 für Figurenwechsel, Regiepause und erneute Rollenzuweisung. Versuchsweise Radsperre über `story.wheel`. [F12-Befunde](docs/research/story.md) und [ST01–ST06](docs/live-tests.md#s81-und-s85-story).
- Diagnose, CSV, Core-Tests, `fakepeer --scenario story` und `tools/test-story.py`. Kein geändertes Aufnahmeformat.
- Build-Integration in `plugin/shops.cpp` mit SDK-Signaturen der Lebenspunkte und vorhandener Fahrzeugvorlage `Description::baseItem`.

## In Arbeit · S7.1, S7.6, S7.7 Wirtschaft, Unterkünfte & Inventar (2026-12-13)

- **S7.1 Geld & Gast-Koop-Profil, S7.6 Unterkünfte, Garagen & Immobilien und S7.7 Inventar-Items**
  ([Konzept](docs/wirtschaft.md) · [Engine-Befunde](docs/research/wirtschaft.md) · `core/include/luzlink/economy.h`,
  `core/src/economy.cpp`, `plugin/economy.h`, `plugin/economy.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `[0x0AAD44E0]`-Spinlock-Prüfung):**
    Lese-Natives (`_INVENTORY_GET_INVENTORY_ID_FROM_PED`, `_INVENTORY_GET_INVENTORY_IS_VALID`,
    `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` für `currency_cash` `0x7C407083`, `GET_INTERIOR_FROM_ENTITY`,
    `IS_VALID_INTERIOR`, `GET_ROOM_KEY_FROM_ENTITY`) und `_APPLY_INVENTORY_ITEM_TO_PED` sicher verifiziert; vier
    RAGE-Script-VM-typgeprüfte Schreib-Natives (`_INVENTORY_ADD_ITEMS`, `_INVENTORY_SPEND_ITEM`,
    `_INVENTORY_USE_STACKABLE_ITEM`, `_INVENTORY_TRANSFER_ITEM`) sowie `PED::SET_PED_ARMOUR` (Sekunden-Timer) als
    gesperrt dokumentiert.
  - **Protokoll (`Ev::Economy = 24`):** Bounds-geprüfter Wire-Codec für alle 10 Ops (`CashTransfer`, `CashGrant`,
    `CashAck`, `ProfileDigest`, `PropertySync`, `PropertyAccessUpdate`, `PropertyInvite`, `PropertyInviteReply`,
    `ItemTransfer`, `ItemAck`) inkl. 64er-`txId`-Duplikat-Ring, Sliding-Window-Ratenlimit (`6 / 10 s`) und
    automatischem Rollback bei Ablehnung oder `8 s`-Timeout.
  - **S7.1 Gast-Koop-Profil & Bargeld:** Host bleibt auf Story-Bargeld; Gast sichert beim Beitritt sein
    Einzelspieler-Bargeld, lädt `mods\Luz\LuzLink\profile-<rolle>.json` (Bargeld, Waffen, Outfit, 4 Garagen-Slots,
    Immobilien, Inventar) über nicht-blockierendes `GetProcAddress(LuzHook.dll, "setStoryCash")` (`rc == 2`-Retry
    `>= 250 ms`), speichert periodisch & beim Verlassen und stellt das Einzelspieler-Bargeld sauber wieder her;
    direkte Anbindung an `WorldPropController::setCashHook` (S3.6) und Beute-Gutschriften (S6.4).
  - **S7.6 Unterkünfte & Garagen:** Registrierung & Teilen von Unterkünften/Garagen (`Alle` / `Mit Einladung` / `Privat`),
    30-s-Partner-Einladung mit sicherem Kollisions-Vorladen (S3.9-Interior-EntitySet-kompatibel) und bis zu 4
    Garagen-Fahrzeug-Slots im Koop-Profil (aufbauend auf S4.9).
  - **S7.7 Inventar-Items:** 8 Katalog-Items (`Snack`, `Energydrink`, `Medkit`, `Leichte/Schwere Weste` über GTA VIs
    6-Zonen-Rüstung `VI_GET/SET_PED_VITAL`, `Munitionspaket`, `Dietrich`, `Werkzeugset`) mit Profil-Persistenz,
    Verbrauchseffekten und atomarer Partner-Übergabe.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Economy`, CSV `ev_econ_in,ev_econ_out`, `Economy (S7.1/S7.6/S7.7)` in
    `diag-*.txt`, F4-Sitzungsaktionen, F4-Diagnosezeile & `[economy]`-Einstellungen, Manifest-Seite „Economy & Inventory“
    mit 100 % `i18n.de`-Abdeckung (`250/250, 0 missing`), `tests/economy.inc` (`coretest: 5909 passed, 0 failed`),
    `fakepeer --scenario economy|property|inventory`, 2-Prozess-UDP-Test `tools/test-economy.py` (Port `0`, LAN + 15 %
    DSL-Verlust, ALL PASSED) & `tools/test.ps1 -BuildDir build/s7` (`all passed`);
    [Spieltests EC01–EC08](docs/live-tests.md#s71-s76-s77-wirtschaft-unterkünfte--inventar-port-27333) (Port `27333`) offen.

## In Arbeit · S1.7 und S2.3+ (OV-02) · 13.12.2026

- [Partnerpause und Bewegungsabgleich](docs/bewegung.md) mit aktiver Sperre, sauberem Wiederanlauf, drei Korrekturstufen und tempoabhängiger [Diagnose](docs/diagnose.md). Kein neues Paketformat.
- Schleichgang, Deckung und Ragdoll als einzeln zuschaltbare Versuche. [Handlerbefunde](docs/research/bewegung.md) und [Spieltests](docs/live-tests.md) T78a, B04a, B05a und B07a ergänzt. Spielabnahme offen.
- Isolierter Build unter `build/ov02`. 4.532 Core-Prüfungen bestanden, Plugin und Manifest bestanden. Zwei lokale UDP-Prozesse bestätigen Pause und Wiederanlauf sowie die Gestenübertragung.

## In Arbeit · S6.1–S6.5 Überfälle, Geiseln, Beute & Flucht (S6.6 pausiert) (2026-12-13)

- **S6.1 Ladenüberfall zu zweit, S6.2 Fahndungs-Alarmkopplung, S6.3 Einschüchtern & Geiseln, S6.4 Beute teilen & Cash-Auszahlung und S6.5 Flucht & Verstecken (S6.6 Große Coups pausiert)**
  ([Konzept](docs/ueberfaelle.md) · [Engine-Befunde](docs/research/ueberfaelle.md) · `core/include/luzlink/robbery.h`,
  `core/src/robbery.cpp`, `plugin/robbery.h`, `plugin/robbery.cpp`, `plugin/wanted.h`, `plugin/wanted.cpp`,
  `plugin/ghost.h`, `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `LuzHook`):** Nachweis, dass `GET_PED_MONEY`/`SET_PED_MONEY`
    nur 16-Bit-NPC-Taschengeld betrifft, während echtes Spieler-Bargeld über Inventar-Item `currency_cash` (`0x7C407083`)
    gelesen (`_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID`) und über `LuzHook.dll` `setStoryCash` (hot-reload-sicher per
    `GetProcAddress` mit asynchronem `rc==2`-Retry) ausgezahlt wird; ABI-Prüfung aller Ziel-, Szenario-, Law-Spotted-,
    Loot-Cash- und Geisel-Task-Natives (`GET_ENTITY_PLAYER_IS_FREE_AIMING_AT`, `_IS_PED_INTIMIDATED`,
    `IS_PED_USING_ANY_SCENARIO(ped, FALSE)`, `LAW::_GET_IS_PED_SPOTTED_BY_LAW(ped, 0)`, `_GET_LEFTOVER_LOOT_CASH_AMOUNT`,
    `TASK_HANDS_UP`, `UPDATE_TASK_HANDS_UP_DURATION`, `TASK_COWER`, `TASK_FLEE_PED`, `TASK_COMBAT_PED`).
  - **Protokoll (`Ev::Robbery = 23`, 32 B fix):** Bounds-geprüfter Wire-Codec für alle 10 Ops (`StoreThreat`, `StoreState`,
    `LootClaim`, `LootGrant`, `LootDeny`, `LootSplit`, `HostageIntimidate`, `HostageReaction`, `EscapeCover`, `EscapeClear`).
  - **S6.1 + S6.2 Ladenüberfall & Alarmkopplung:** Host-autoritativer Zustandsautomat (`Idle → Threatened → Emptying →
    LootReady → Escaping → Cooldown`), 1,5× schnellerer Fortschritt beim gleichzeitigen Bedrohen zu zweit, automatische
    S3.1-Adoption des Kassierers und sofortige 2★-Kopplung über `WantedController::reportCrime`.
  - **S6.3 Geiseln & Einschüchtern:** Besitzer-autoritative Reaktionen (`HandsUp` / `Cower` / `Flee` / `Fight` / `Released`,
    max. 24 aktive Geiseln, 12-s-Auto-Release) für Kunden/Passanten `< 16 m`.
  - **S6.4 Atomare Beute-Teilung (50/50 Standard):** 32er-Claim-Ring verhindert Doppel-Beute; konfigurierbar über
    `[robbery] split_mode=split|taker`; Anti-Inflations-Korrektur (`-partnerShare`) bei lokaler Engine-Gutschrift,
    echte Bargeld-Auszahlung über `setStoryCash` und S7.1-kompatibler `CashDelta`-Ledger-Fallback.
  - **S6.5 Koordinierte Versteck- & Tarnungs-Flucht:** Sobald beide gekoppelten Spieler `4 s` lang in einem fremden
    Versteck-Interior oder ungesehen in einem gewechselten Fluchtfahrzeug bleiben, löscht `WantedController::clearCoupledEscape()`
    samt `EscapeClear` die Fahndung für beide gemeinsam auf `0★`.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Robbery`, CSV `ev_rob_in,ev_rob_out`, `Robbery (S6.1-S6.5)` in
    `diag-*.txt`, F4-Diagnosezeile „Überfälle & Geiseln (S6.1–S6.5)“, F4-Sitzungsaktion „Kassen-Beute nehmen“,
    5 `[robbery]`-Manifest-Einträge mit 100 % `i18n.de`-Abdeckung (`224/224, 0 missing`), `tests/robbery.inc`
    (`coretest: 4532 passed, 0 failed`), `fakepeer --scenario robbery`, automatisierter 2-Prozess-UDP-Test
    `tools/test-robbery.py` (10 % Verlust + 25 ms Lag, ephemerer Port `0`) & `tools/test.ps1 -BuildDir build/s6`
    (`all passed`); [Spieltests RB01–RB06](docs/live-tests.md#s61s65-überfälle-geiseln-beute--flucht-port-27332-konzept) (Port `27332`) offen.

## In Arbeit · S4.1+, S4.2+ und S4.8 (13.12.2026)

- [Fahrzeuge](docs/fahrzeuge.md) erhalten Tür-Einstieg, Abwurfschutz, Fahrer-Radio und S3.1-Gespanne mit NetId-Anker. Das Szenario `passenger` prüft Senderwechsel und Abschleppen. E04 bei über 90 FPS bleibt offen. Die vorgeschlagene Physikadresse liegt mitten in einer Instruktion.

## In Arbeit · S5.8 Niederschlag/Wiederbeleben & S5.10 Nachladen/Waffenrad — Abschluss Säule 5 (2026-12-13)

- **S5.8 Tod, Niederschlag, Wiederbeleben & Koop-Respawn + S5.10 Nachladen, Munition & Waffenrad (Säule 5 im Code 100 % fertig!)**
  ([Konzept](docs/niederschlag.md) · [Engine-Befunde](docs/research/niederschlag.md) · `core/include/luzlink/downed.h`,
  `core/src/downed.cpp`, `plugin/downed.h`, `plugin/downed.cpp`, `plugin/game.h`, `plugin/game.cpp`, `plugin/damage.h`,
  `plugin/damage.cpp`, `plugin/card.cpp`, `plugin/card_comms.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 13 S5.8-/S5.10-Natives
    (`SET_PED_DIES_WHEN_INJURED`, `SET_PLAYER_CONTROL`, `DISABLE_PLAYER_FIRING`, `SET_PLAYER_INVINCIBLE`, 6-Zellen-`TASK_COWER`,
    `FREEZE_ENTITY_POSITION`, `RESURRECT_PED`, `MAKE_PED_RELOAD`, `SET_AMMO_IN_CLIP`, `SET_PED_INFINITE_AMMO`,
    `SET_PED_INFINITE_AMMO_CLIP` sowie Entdeckung der `vminss`-Logik in `SET_TIME_SCALE` + `_RESET_TIME_SCALE_EFFECTS`
    `0xE682DACD61620579` für echte Waffenrad-Zeitlupen-Neutralisierung).
  - **Protokoll (`Ev::Downed = 16`, 30 B fix):** Bounds-geprüfter Wire-Codec für `Downed`, `ReviveStart`, `ReviveCancel`,
    `ReviveComplete`, `GiveUp`, `Respawn` und `BothDownRespawn` inkl. 32er-`seq`-Dedup-Ring.
  - **S5.8 Niederschlag, Revive & Koop-Respawn (F6):** Fängt lokale LP vor `0` (sowie tödliche S5.6-Partnertreffer)
    in eine 30-s-Niederschlag-Phase ab (`SET_ENTITY_INVINCIBLE` + `SET_PLAYER_CONTROL(FALSE, 256)` + Bodenpose +
    Countdown-Banner mit `Rücktaste`-Aufgeben-Haltebalken); Partner belebt auf `< 2,5 m` per 2-s-`E`-Haltebalken unter
    dem Namensschild wieder (pausiert Bleedout, 50 % LP + 2 s Schonzeit); Bleedout/Aufgeben startet `SkyCam`-Koop-Respawn
    ohne Uhr-Zeitsprung (`BothDownRespawn` bei beiden am Boden, `RESURRECT_PED`-Fallback bei Soforttod, garantierte
    Steuerungs-Freigabe bei Leave/`Einfg`).
  - **S5.10 Nachladen & Waffenrad:** `Puppet::setCombat` spielt `CombatState::kReloading` über `SET_PED_INFINITE_AMMO_CLIP(FALSE)` +
    `SET_PED_INFINITE_AMMO` + `SET_AMMO_IN_CLIP(0)` + `MAKE_PED_RELOAD` echt auf der Partner-Puppe ab; `[combat] no_wheel_slowmo=1`
    neutralisiert die Einzelspieler-Waffenrad-Zeitlupe im Koop über `_RESET_TIME_SCALE_EFFECTS` + `SET_TIME_SCALE(1.0f)`.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Downed`, CSV `ev_down_in,ev_down_out`, `Downed & Reload (S5.8/S5.10)` in
    `diag-*.txt`, F4-Diagnosezeile „Niederschlag & Nachladen (S5.8/S5.10)“, S10.8-Partner-HUD `AM BODEN (XX s)` / `WIRD BELEBT`,
    7 neue `[combat]`-Manifest-Einträge mit 100 % `i18n.de`-Abdeckung (`217/217, 0 missing`), `tests/downed.inc`
    (`coretest: 4450 passed, 0 failed`), `fakepeer --scenario downed|reload`, automatisierter 2-Prozess-UDP-Test
    `tools/test-downed.py` (LAN + 15 % DSL-Verlust) & `tools/test.ps1 -BuildDir build/s58` (`all passed`);
    [Spieltests C07–C12](docs/live-tests.md#s58--s510-niederschlag-wiederbeleben--nachladen-port-27328-konzept) offen.

## In Arbeit · S1.10 Verbinden ohne Basteln (2026-12-13)

- **Einladungscode statt IP** ([Konzept](docs/verbinden.md)): F4 → Hosten zeigt `LZ-…` zum Kopieren; beim Beitreten
  einfügen. Alle Wege werden gleichzeitig versucht: LAN/VPN, öffentliche Adresse (STUN), IPv6, Router-Freigabe
  (NAT-PMP, UPnP), Relay. Der Code trägt den Fingerabdruck des Host-Schlüssels, ein falscher Host wird abgewiesen.
- **Antwortcode** `LR-…` für Hole-Punching, **LAN-Suche** („Im Netz“), eigenes **Relay** `tools/relay.py`.
- Verbindungsart (LAN · IPv6 · Direkt · UPnP · Relay · VPN) in Statuspille und F4; neue Schalter „Im Netz suchen“,
  „Router-Port öffnen“, „IPv6 nutzen“, STUN-Wahl (`[net]`, mit `i18n.de`); Diagnose-Zeile, `diag-*.txt`-Block,
  CSV-Spalten `meet_in,meet_out,path`.
- Pakettypen `0x13 Punch`, `0x14 Beacon`, `0x15 RelayHello`; Protokoll bleibt 5, `.lzlg` unverändert.
- Geprüft: `coretest` 4313/0, `tools/test.ps1`, `tools/test-verbinden.py` (8 Fälle) und alle übrigen
  `tools/test-*.py` gegen `build/s110`. **Im Spiel noch nicht geprüft** ([VB01–VB07](docs/live-tests.md)).

## In Arbeit · S5.5 Nahkampf & Takedowns + S5.6 Treffer & Schaden (inkl. S5.7 & S5.9) (2026-12-13)

- **S5.5 Nahkampf & Takedowns + S5.6 Autoritative Treffer & Schaden (inkl. S5.7 NPC-Todesbestätigung & S5.9 Friendly Fire)**
  ([Konzept](docs/schaden.md) · [Engine-Befunde](docs/research/kampf.md) · `core/include/luzlink/damage.h`,
  `core/src/damage.cpp`, `plugin/damage.h`, `plugin/damage.cpp`, `plugin/shared.h`, `plugin/shared.cpp`,
  `plugin/ghost.h`, `plugin/ghost.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 11 Kampf-Natives —
    insbesondere 6-Arg-/8-Zellen-ABI von `PED::APPLY_DAMAGE_TO_PED` (`0x29C0E72B968EA831`), 7-Zellen-`SET_ENTITY_HEALTH`,
    `IS_PED_IN_MELEE_COMBAT`, `GET_MELEE_TARGET_FOR_PED`, `IS_PED_PERFORMING_MELEE_ACTION(ped, -1, 0)` (erkennt jede
    aktive `CTaskMeleeActionResult`), `IS_PED_BEING_STEALTH_KILLED`, `GET_WEAPONTYPE_GROUP` sowie Bestätigung, dass
    `SET_PED_TO_RAGDOLL` in GTA VI `1.0.2.1` nicht existiert (stattdessen `SET_PED_CAN_RAGDOLL` + 13-Zellen-`APPLY_FORCE_TO_ENTITY`).
  - **Protokoll (`Ev::Damage = 15`, `Ev::Melee = 19`, `Msg::AimOrMelee = 13` auf `StateKey 8`):**
    Bounds-geprüfte Festlängen-Codecs (`40 B` `DamageEvent` für `Hit`/`Killed`/`FriendlyFireSync`, `30 B` `MeleeEvent`
    für `Strike`/`Heavy`/`Kick`/`Shove`/`Takedown`, `15 B` `AimOrMeleeState` im `Channel::Combat`, voll `.lzlg`-kompatibel).
  - **S5.6 Schaden, Aggregation & 6-Zonen-Rüstung:** Same-Tick-Bündelung für Schrotflinten/SMGs bei ~19 Hz Skript-Tickrate,
    Sliding-Window-Ratenbremse (`<= 16/s`, 32-Bit-überlaufsicher), 64er-`hitId`-Dedup-Ring, Kopfschuss-Erkennung
    (`2,0×` auf NPCs, `1,5×` auf Partner), GTA-VI-6-Zonen-Rüstungsabzug (`VI_GET_PED_VITAL`/`VI_SET_PED_VITAL`, ohne
    `-1/-1`-Slots anzutasten) und S3.4-Fahndungs-Hook (`WantedController::reportCrime`).
  - **S5.7 NPC-Todesbestätigung & S5.9 Friendly Fire:** Zuverlässiges `DamageOp::Killed` mit `killedConfirmed`-Sperre
    gegen veraltete `EntityFrame`-Wiederbelebung; `[combat] friendly_fire=0` Standard mit Defense-in-Depth auf Sender-
    und Empfängerseite, umschaltbar in F4 und vom Host über `FriendlyFireSync` synchronisiert.
  - **S5.5 Nahkampf & Takedowns:** Nahkampf-Haltung (`0 Hz` idle, `5 Hz` aktiv), `Ev::Melee` auf steigender Flanke
    inkl. Takedown-Erkennung (`IS_PED_BEING_STEALTH_KILLED`), Ausrichtung in Radiant (T05) und physischem Stagger-/Schubs-Impuls
    ohne Doppelschaden (LP/Rüstung laufen ausschließlich über S5.6).
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::AimOrMelee`, `EvKind::Damage`, `EvKind::Melee`, CSV-Spalten
    `melee_in,melee_out,ev_dmg_in,ev_dmg_out,ev_melee_in,ev_melee_out`, `Combat & Melee (S5.5/S5.6)`-Block in `diag-*.txt`,
    F4-Diagnosezeile „Kampf & Nahkampf (S5.5/S5.6)“, F4-Schalter „Friendly Fire (S5.9)“, 6 neue `[combat]`-Einträge mit
    100 % `i18n.de`-Abdeckung (`193/193`, `0 missing`) in `manifests/LuzLink.luz.json`, `tests/damage.inc` (`4223 passed,
    0 failed`), `fakepeer --scenario damage|melee` sowie automatisierter 2-Prozess-UDP-Test `tools/test-damage.py` (LAN +
    15 % DSL-Verlust); [Spieltests C01–C06](docs/live-tests.md#s55--s56-nahkampf-takedowns-treffer--schaden-port-27328-konzept) offen.

## In Arbeit · S10.1, S10.3, S10.5, S10.8 Blip, Wegpunkt, Chat, Partner-Anzeige (2026-12-13)

- **Partner-Blip (S10.1):** Punkt auf Minimap und Karte, an der Figur oder ab 150 m an der Position, in Figurenfarbe,
  ohne liegen bleibende Blips. Ersetzt den eigenen Fern-Blip von S3.10 (`[world] far_blip` gilt weiter).
- **Wegpunkt (S10.3):** Teilen als zusätzlicher Blip oder als eigener Wegpunkt (`[comms] waypoint`).
- **Chat (S10.5):** Taste `Y`, höchstens 180 Zeichen UTF-8, Spam-Schutz; das Spiel bekommt beim Tippen keine
  Tastatur.
- **Partner-Anzeige (S10.8):** Figur, Leben, Rüstung, Treffer-Blitz, Entfernung mit Richtungspfeil (`[hud] partner`).
- **Protokoll und Diagnose:** `Ev::Comms = 22`, F4-Zeilen, `diag-*.txt`, CSV `ev_comms_in/out`, Manifest mit
  deutscher Übersetzung.
- **Prüfung:** `tests/comms.inc`, `fakepeer --scenario chat`, `tools/test-comms.py`; `tools/test-streaming.py`
  läuft etwas länger (OV-10). **Im Spiel noch ungeprüft** ([Konzept](docs/comms.md),
  [Befunde](docs/research/blips.md), [CH01–CH08](docs/live-tests.md)).

## In Arbeit · S5.1–S5.4 Waffe, Schüsse, Zielen, Werfen (2026-12-13)

- **Zielen (S5.3):** Die Puppe hebt die Waffe im Stand, im Gehen und vom Beifahrersitz, mit Arm-/Kopf-IK und
  Rückstoß; Haltezeiten in Millisekunden, damit bei ~20 Skript-Ticks nichts flackert.
- **Schüsse (S5.2):** Schrot mit 8 Körnern, Schalldämpfer ohne Knall (`CombatState`-Flag 8, Format unverändert),
  höchstens 6 Schüsse je Zustand. Werfer und Wurfwaffen schießen keine Kugeln mehr (das erzeugte echte zweite
  Projektile).
- **Werfen und Raketen (S5.4):** Der Partner sieht Geschosse als harmlose Attrappe; die Explosion meldet allein der
  Werfer (`Ev::ProjectileExplosion = 18`, Sub-Tags 5/6). Der S3.7-Scanner rät währenddessen keine zweite.
- **F4, Manifest, Diagnose:** Seite „Kampf“ mit `[combat] aim`, `arm_ik`, `throwables`, `probe` (deutsch übersetzt),
  Diagnosezeile und `diag-*.txt`.
- **Prüfung:** `tests/gunplay.inc`, `fakepeer --scenario combat`, `tools/test-combat.py`. **Im Spiel noch ungeprüft**
  ([Konzept](docs/kampf.md), [Befunde](docs/research/combat.md), [KA01–KA07](docs/live-tests.md)).

## In Arbeit · S4.9 Eigene Fahrzeuge & S4.10 NPC-Autos klauen (2026-12-13)

- **S4.9 Eigene Fahrzeuge (Garagen-Snapshot, Mitbringen & Zugriffsrechte) + S4.10 NPC-Autos klauen (Carjacking)**
  ([Konzept](docs/vehowner.md) · [Engine-Befunde](docs/research/vehowner.md) · `core/include/luzlink/vehowner.h`,
  `core/src/vehowner.cpp`, `core/include/luzlink/entities.h`, `core/src/entities.cpp`, `plugin/vehowner.h`,
  `plugin/vehowner.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 11 Natives
    (`IS_PED_JACKING`, `GET_JACK_TARGET`, `IS_PED_BEING_JACKED`, `GET_PEDS_JACKER`, persistentes
    `SET_VEHICLE_DOORS_LOCKED` & `_SET_VEHICLE_DOORS_LOCKED_FOR_PED`, 4-Arg-`SET_VEHICLE_ON_GROUND_PROPERLY`,
    6-Zellen-`TASK_FLEE_PED` statt nicht-existentem `TASK_SMART_FLEE_PED`, 6-Arg-`TASK_COMBAT_PED` und
    `TASK_LEAVE_VEHICLE`).
  - **Protokoll (`Ev::VehicleAction = 17` Sub-Tags `15..18` + `Description::flags` Bit 7 `kDescPersonalVehicle`):**
    Kollisionsfrei neben S4.2/S4.3 (`1..7`) und S4.5/S4.6 (`8..14`). Festes, bounds-geprüftes 16-Byte-Wire-Format
    für `CarjackStart`, `CarjackAck` (inkl. `CarjackReaction` & `CarjackDenyReason`), `PersonalVehSync` und
    `PersonalVehDismiss`.
  - **S4.9 Eigene Fahrzeuge:** Lokaler Garagen-Snapshot (`mods\Luz\LuzLink\personal-vehicle.ini` mit 64-Bit-Modell,
    S4.4-Mod-Items, Preset, Schmutz, Fenstertönung & Kennzeichen), automatisches Bereitstellen neben dem Gast nach
    dem SkyCam-Beitrittsflug (`bring_on_join=1`), F4-Aktionen „Aktuelles Auto merken“ & „Eigenes Fahrzeug rufen“ sowie
    konfigurierbarer Partner-Zugriff (`Alle` / `Nur Beifahrer` / `Gesperrt`) mit persistentem Tür-Lock und harter
    S3.1-Takeover-Sperre.
  - **S4.10 NPC-Autos klauen:** Erkennt Carjacking auf fremdbesessenen S3.1/S3.3-Verkehrsautos mit NPC-Fahrer, wirft
    den NPC beim Besitzer sauber aus Sitz `-1` (Flucht via `TASK_FLEE_PED` bzw. Gegenwehr via `TASK_COMBAT_PED` für
    bewaffnete NPCs/Polizisten), stuft Auto auf `PlayerVehicle` & NPC auf `Interacted` hoch, meldet Diebstähle
    optional an S3.4 (`WantedController::reportCrime`, 1★/2★) und übergibt das Auto über ein 4,5-s-Yield-Fenster
    nahtlos per S3.1 `Ask → Give → Confirm` an den Dieb.
  - **Diagnose, UI, Manifest & Tests:** F4-Diagnosezeile „Eigene Autos & Klauen (S4.9/S4.10)“,
    `Personal & Carjack (S4.9/S4.10)`-Block in `diag-*.txt`, CSV `ev_veh_in,ev_veh_out`, 6 neue `[vehicles]`-Schalter
    mit 100 % `i18n.de`-Abdeckung (`155/155`, `0 missing`) in `manifests/LuzLink.luz.json`, `tests/vehowner.inc`
    (inkl. 256x Junk-Fuzzing, 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`, `3492 passed, 0 failed`),
    `fakepeer --scenario personal|carjack` sowie automatisierter 2-Prozess-UDP-Test `tools/test-vehowner.py` (LAN +
    15 % DSL-Verlust); [Spieltests VH07–VH12](docs/live-tests.md#s49--s410-eigene-fahrzeuge--npc-autos-klauen-port-27327-konzept) offen.

## In Arbeit · S4.4 Aussehen + S4.5 Schaden + S4.6 Licht/Hupe/Türen + S4.7 Alle Fahrzeugarten (2026-12-13)

- **S4.4–S4.7 Fahrzeugdetails, beidseitiger Schaden, Licht/Hupe & Fahrzeugarten** ([Konzept](docs/fahrzeuge.md) ·
  [Engine-Befunde](docs/research/fahrzeuge.md) · `core/include/luzlink/vehdetail.h`, `core/src/vehdetail.cpp`,
  `plugin/vehdetail.h`, `plugin/vehdetail.cpp`, `core/include/luzlink/entities.h`, `core/src/entities.cpp`,
  `plugin/shared.h`, `plugin/shared.cpp`, `plugin/game.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):**
    - S4.4-Nachweis über `--callers 0x4E68150`: GTA VI `1.0.2.1` nutzt das einheitliche Mod-Item-System für Lack,
      Preset, Felgen, Fenstertönung und Kennzeichentyp (keine GTA-V-Einzelsetter).
    - S4.6-Entdeckung im RAGE-VI-Lichtsystem (`0x0006BEE0` Swiss-Table): `_GET_LIGHTS_STATE` (`0x67AB7A0838693A63`)
      erwartet exakte 32-Bit-Lichtkanal-Hashes (`0xC6A2C4F2` Scheinwerfer, `0xE3A0BAC9` Fernlicht, `0xE91D4563`
      Blinker links, `0xF9C8D7FC` Blinker rechts); Hupe über `PED::_IS_PED_PRESSING_HORN` (`0x379EC409C764E2E7`),
      `_PLAY_VEHICLE_HORN_FOR_DURATION` und `_STOP_VEHICLE_HORN`.
    - S4.7-Entdeckung: Alle `IS_THIS_MODEL_A_*`-Natives lesen volle **64-Bit-Modell-Hashes** (`mov rcx, qword ptr [rax]`)
      und werden über volle 64-Bit-`lh::invoke`-Zellen gecacht aufgerufen; plus `SET_HELI_BLADES_SPEED`,
      `GET_LANDING_GEAR_STATE` / `CONTROL_LANDING_GEAR`, `IS_BOAT_ANCHORED` / `SET_BOAT_ANCHOR`.
  - **Protokoll (`Msg::VehicleDetail = 12` auf `StateKey 7` + `Ev::VehicleAction = 17` Sub-Tags `8..14`):**
    Vollständig kollisionsfrei neben S4.2/S4.3 (`Sub-Tags 1..7`). 23-Byte-`VehicleDetailState` (`5 Hz` bei Änderung,
    `1 Hz` Heartbeat) und 19-Byte-`VehicleDetailAction` (`Horn`, `DoorToggle`, `TyreBurst`, `WindowSmash`, `DoorBreak`,
    `VehicleExplode`, `DamageDelta`).
  - **S4.4 Live-Aussehen:** 2-Hz-Live-Watcher am eigenen Spielerfahrzeug (sofortiges `Life::Update` ohne Respawn),
    Schmutzpegel (`[0..1]`) jetzt auch bei Serienfahrzeugen angewendet, optionales `Description::plateText`
    (`kDescHasPlateText`, max. 8 ASCII-Zeichen, `0 B` wenn leer).
  - **S4.5 Beidseitiger Fahrzeugschaden:** Auch Nicht-Besitzer können geteilte Fahrzeugkopien beschädigen, Reifen
    zerschießen, Scheiben einschlagen oder sprengen (`[vehicles] remote_damage=1`) und melden neue Schäden mit
    Echo-Sperre (`600 ms`), Replay-Schutz und einmaligem Explosions-Latch an den Besitzer zurück.
  - **S4.7 Fahrzeugtyp-Profile (`VehicleKind`):** Eigene Snap-/Extrapolations-/Wellen-Z-Profile für `Car`, `Bike`,
    `Bicycle`, `Quad`, `Boat`, `Jetski`, `Heli` (`16 m` / `350 ms`, Rotor) und `Plane` (`28 m` / `450 ms`, Fahrwerk,
    bis `300 m/s`) sowohl in `SharedWorld` (S3.1) als auch in `Puppet` (S4.1 / F9 / `.lzlg`).
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::VehicleDetail` + CSV-Spalten `veh_detail_in,veh_detail_out`,
    `VehicleDetails (S4.4-S4.7)`-Block in `diag-*.txt`, F4-Diagnosezeile „Fahrzeugdetails & Typen (S4.4–S4.7)“,
    `[vehicles]`-Schalter (`damage`, `remote_damage`, `lights_horn`, `type_profiles`, `live_appearance`, `detail_probe`)
    mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`, `tests/vehdetail.inc` (inkl. 500x Junk-Fuzzing,
    32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario veh_damage|veh_types` sowie automatisierter
    2-Prozess-UDP-Test `tools/test-vehdetail.py`;
    [Spieltests VD01–VD06](docs/live-tests.md#s44s47-fahrzeug-aussehen-schaden-lichthupe--fahrzeugarten-port-27327-konzept) offen.

## In Arbeit · S4.2 Mitfahren & S4.3 Fahrerwechsel und Besitz (2026-12-13)

- **S4.2 Mitfahren & Drive-by + S4.3 Fahrerwechsel und Besitz** ([Konzept](docs/fahrzeuge.md) ·
  [Engine-Befunde](docs/research/fahrzeuge.md) · `core/include/luzlink/vehicles.h`, `core/src/vehicles.cpp`,
  `plugin/vehicles.h`, `plugin/vehicles.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `plugin/game.h`,
  `plugin/game.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 10 Fahrzeug-,
    Sitz- und Drive-by-Natives (`GET_PED_IN_VEHICLE_SEAT`, `IS_VEHICLE_SEAT_FREE`, `GET_SEAT_PED_IS_USING`,
    `GET_SEAT_PED_IS_TRYING_TO_ENTER`, `IS_PED_GETTING_INTO_A_VEHICLE`, `GET_VEHICLE_PED_IS_ENTERING`,
    `SET_PED_INTO_VEHICLE`, 6-Arg-GTA-VI-ABI von `TASK_ENTER_VEHICLE`, `TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT` sowie
    Parameterzuordnung von `MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY` mit `p9 = ignoreEntity` und
    `p10 = targetEntity`).
  - **Protokoll (`Ev::VehicleAction = 17`):** Kompaktes, bounds-geprüftes 14-Byte-Wire-Format mit Sub-Tags
    `SeatClaim` / `SeatGrant` / `SeatDeny` / `SeatRelease` / `DriverSwapAsk` / `DriverSwapAccept` / `DriverSwapDeny`
    (Sub-Tags `8..15` für S4.5/S4.6 reserviert), besitzer-autoritativer Sitzreservierung (5-s-TTL, 32-Bit-überlaufsicher),
    strikt geschütztem Fahrersitz (`DriverProtected`) und kooperativem Tausch-Zustandsautomat.
  - **Plugin-Integration (S4.2):** Automatisches Umleiten beim Einsteigen an partner-gefahrenen S3.1-Autos auf den
    nächsten freien Beifahrersitz (`TASK_ENTER_VEHICLE` ohne Herausziehen des Fahrers), Drive-by-Schüsse der Puppe
    von echten Ped-/Fensterkoordinaten mit Ignorieren der gemeinsamen Karosserie, Sitzwechsel-Nachführung auf der Puppe
    (`seatedSeat_`) sowie ruhigere Mitfahrt (`14 m`-Snap-Schwelle in `SharedWorld::followEntity` während Mitfahrt/Einstieg).
  - **Plugin-Integration (S4.3):** Nahtlose S3.1-Besitzübergabe (`Ask → Give → Confirm`) bei leerem Fahrersitz oder
    kooperativem Fahrersitz-Tausch (F4 → „Fahrersitz tauschen“) mit Erhalt von laufendem Motor (`kVehFlagEngineOn`),
    Handbremse und Geschwindigkeit; korrigiertes Driver-Yield-Bit in `SharedWorld::tick` verhindert `Life::Deny`, wenn
    der lokale Spieler Beifahrer ist oder den Sitz kooperativ abgibt.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::VehicleAction` + CSV-Spalten `ev_veh_in,ev_veh_out`,
    `Vehicles (S4.2/S4.3)`-Block in `diag-*.txt`, F4-Diagnosezeile „Fahrzeuge & Mitfahren (S4.2/S4.3)“, F4-Sitzungsaktion
    „Fahrersitz tauschen“, neue INI-Sektion `[vehicles]` (`passenger_redirect`, `auto_takeover`, `auto_swap`, `driveby`,
    `probe`) mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`, `tests/vehicles.inc` (inkl. Junk-Fuzzing,
    32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`, `3304 passed, 0 failed`), `fakepeer --scenario passenger` sowie
    automatisierter 2-Prozess-UDP-Test `tools/test-vehicles.py` (LAN + 15 % DSL-Verlust);
    [Spieltests VH01–VH06](docs/live-tests.md#s42--s43-mitfahren-drive-by-und-fahrerwechsel-port-27327-konzept) offen.

## In Arbeit · S3.10 Streaming und Entfernung (2026-12-13)

- **S3.10 Streaming, Entfernungs-Hysterese & 1-Hz-Fernpräsenz** ([Konzept](docs/streaming.md) ·
  [Engine-Befunde](docs/research/streaming.md) · `core/include/luzlink/streaming.h`, `core/src/streaming.cpp`,
  `plugin/streaming.h`, `plugin/streaming.cpp`, `plugin/game.h`, `plugin/game.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis für
    `REQUEST_COLLISION_AT_COORD` (`0x9D5FCC36F5C8DF0E`), `SET_ENTITY_LOAD_COLLISION_FLAG` (`0x12B7F8D164611CE5`),
    `HAS_COLLISION_LOADED_AROUND_ENTITY` (`0xAD4630A3414E9FF6`), `MAP::BLIP_ADD_FOR_COORDS` (`0x09692FFDAAB262AC`),
    `HUD::SET_BLIP_COORDS` (`0x1DC2B631B0098B0A`) sowie die Pointer-ABI von `HUD::REMOVE_BLIP` (`0xB8555AB50D3C3625` —
    erwartet zwingend `&cell`, keinen nackten Integer).
  - **Protokoll (`Msg::FarPresence = 14`, `kStateKeyFarPresence = 9`, `Channel::World`):** 26-Byte-Fernpräsenzpaket mit
    1 Hz (`timeMs`, cm-Position, `heading`, `speed`, `interiorId`, `flags`) ersetzt bei >320 m die 30-Hz-Nahstreams
    (`Ped`, `Vehicle`, `Combat`, `Animation`, >95 % Bandbreitenersparnis) und bleibt abwärtskompatibel zu `PedState`-Peers.
  - **3-Zonen-Zustandsautomat (`Near` / `StreamingIn` / `Far`):** Hysterese `280 m / 320 m` (2 s Haltezeit), sicheres
    Parken statt Löschen der Puppe (schützt geliehene Story-`PERSCHAR`), Stummschalten des `SyncMonitor` im Fern-/Einladebetrieb,
    Kollisions-Vorladung mit `1,5 s`-Sicherheits-Timeout beim Wiedereintritt und `5 Hz`-Vorladung im äußeren Nahring (`>= 100 m`),
    sofortige Freigabe & Zielkoordinate für `SkyCam`-Partnerflüge sowie automatisch aufgeräumter Fern-Blip (`[world] far_blip=1`).
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::FarPresence` + CSV-Spalten `far_in,far_out`, `Streaming (S3.10)`-Block
    in `diag-*.txt`, F4-Diagnosezeile „Streaming & Entfernung (S3.10)“, `[world]`-Einstellungen (`streaming`, `streaming_hide`,
    `far_blip`, `streaming_probe`) mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`, `tests/streaming.inc`
    (inkl. 500x Junk-Fuzzing, 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario far|far_cycle` sowie
    automatisierter 2-Prozess-UDP-Test `tools/test-streaming.py`;
    [Spieltests ST01–ST06](docs/live-tests.md#s310-streaming-und-entfernung-port-27335-konzept) offen.

## In Arbeit · S3.7 Explosionen & Feuer + S3.8 Tiere + S3.9 Laufzeit-Weltzustand (2026-12-13)

- **S3.7 Feuer, Explosionen & Zerstörung** ([Konzept](docs/explosionen.md) · [Engine-Befunde](docs/research/explosionen.md) ·
  `core/include/luzlink/explosions.h`, `core/src/explosions.cpp`, `plugin/explosions.h`, `plugin/explosions.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis für `FIRE::ADD_EXPLOSION`,
    `FIRE::IS_EXPLOSION_IN_SPHERE`, `FIRE::START_SCRIPT_FIRE` (Arg 3 ist ein RAGE-VI-Managed-Pointer → strikt `0`
    übergeben, kein GTA-V-Integer!), `FIRE::STOP_FIRE_IN_RANGE` (kein `FIRE::REMOVE_SCRIPT_FIRE` in `1.0.2.1`),
    `FIRE::GET_CLOSEST_FIRE_POS` (erfordert zwingend `alignas(16) float[4]` wegen `vmovaps xmmword ptr [rcx]`!) sowie
    `FIRE::IS_ENTITY_ON_FIRE` / `START_ENTITY_FIRE` / `STOP_ENTITY_FIRE`.
  - **Protokoll (`Ev::ProjectileExplosion = 18`):** Sub-Tag-Struktur (`Explosion`, `FireStart`, `FireStop`, `EntityFire`,
    plus reservierte Sub-Tags `ThrowStart` / `ThrowCancel` für S5.4), sicherer Standard `[world] explosion_damage=0`
    (`damageScale = 0.0f`, optional umschaltbar auf `1`), 12-m-/1500-ms-Echo-Unterdrückung gegen Kettenreaktionen,
    Replay-/Raten-Schutz, 16-Bit-TTL-Feuer (`20 s`, max. 32 aktiv, sauberes Löschen bei Verlassen/Reload) und direkte
    S3.4-`WantedController::reportCrime`-Kopplung bei Gast-Explosionen nahe dem Host.
- **S3.8 Tiere & Wildtiere** ([Konzept](docs/tiere.md) · [Engine-Befunde](docs/research/tiere.md) ·
  `core/include/luzlink/entities.h`, `core/src/entities.cpp`, `core/src/wire.cpp`, `core/include/luzlink/population.h`,
  `core/src/population.cpp`, `plugin/shared.h`, `plugin/shared.cpp`):
  - **Offline-Engine-Verifikation:** `ENTITY::GET_IS_ANIMAL` (`0x0BAB99D665EFF0E3`), `_GET_IS_DANGEROUS_ANIMAL`
    (`0x78CFC908AAEA8DE0`) und `_GET_IS_LARGE_ANIMAL` (`0xCE42637BF7010096`) als fail-closed arbeitende ModelInfo-Checks
    verifiziert (`IS_PED_HUMAN` liefert bei ungültigen Handles `TRUE` und wird daher nicht für die Tier-Erkennung genutzt).
  - **S3.1- & S3.3-Integration ohne neue Msg-/Ev-IDs:** `kDescAnimal` / `kDescDangerousAnimal` / `kDescLargeAnimal` +
    `kPedFlagAnimalAlerted` / `kPedFlagOnFire` in `entities.h`; striktes Auslassen menschlicher Outfit-Kits & `TASK_HANDS_UP`
    auf Tieren; 3D-Flugführung für Vögel; sofortige Promotion gefährlicher/angreifender Tiere auf `EntityPriority::Interacted`;
    gleichberechtigte Teilnahme naher Umgebungstiere am S3.3-Ambient-Budget ohne Sonderdeckel (`[world] wildlife=1`).
- **S3.9 Laufzeit-Weltzustand der Story — IPLs & Interior-EntitySets** ([Konzept](docs/weltzustand.md) ·
  [Engine-Befunde](docs/research/weltzustand.md) · `core/include/luzlink/worldstate.h`, `core/src/worldstate.cpp`,
  `plugin/worldstate.h`, `plugin/worldstate.cpp`, `..\luzhook\sdk\inc\main.h`, `..\luzhook\src\outfit.cpp`):
  - **Offline-Engine-Verifikation & LuzHook-SDK-Brücke:** Vollständiges Layout der internen GTA-VI-1.0.2.1-IPL-Swiss-Table
    (`image + 0x9DF7928 / 0x9DF7930`, Gruppen-Stride `0x210`, 64-Bit-IPL-Hashes, `state != 3` aktiv) und des
    `CInteriorProxy`-EntitySet-Arrays (`image + 0x9E576C8`, `+0xFC` Count, `+0x100` Array, Stride `0x18`) disassembliert,
    als SEH-geschützte `LuzHook`-SDK-Exporte `getActiveIpls` & `getInteriorEntitySets` umgesetzt und per `GetProcAddress` +
    identischem SEH-Direkt-Fallback (plus optionalem `[world] world_extra_ipls`-Katalog) hot-reload-sicher eingebunden.
    64-Bit-IPL-Natives (`IS_IPL_ACTIVE_HASH`, `REQUEST_IPL_HASH`, `REMOVE_IPL`) über volle 64-Bit-`lh::invoke`-Zellen gerufen.
  - **Protokoll (`Ev::WorldState = 31`, im Reserve-Pool von `docs/richtlinien.md` §2.2 reserviert):** Host → Gast `Snapshot`
    + minimaler `Diff` (0 B im Leerlauf) + `AckRequest`, koordinaten-adressierte Interior-EntitySets (inkl. Nachziehen
    `< 60 m`), Story-Flow-Digest-Vergleich (`flowRun`) als Frühwarnung vor S8.1 sowie vollständiges Gast-Baseline-Tracking
    mit exaktem Rückrollen aller Overrides bei Sitzungsende/Reload.
- **Diagnose, UI, Manifest & Tests:** `EvKind::ProjectileExplosion` & `EvKind::WorldState` + CSV-Spalten
  `ev_expl_in,ev_expl_out,ev_wstate_in,ev_wstate_out`, Blöcke in `diag-*.txt`, F4-Diagnosezeilen „Explosionen & Feuer (S3.7)“
  und „Weltzustand & IPLs (S3.9)“, `[world]`-Einstellungen mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`,
  `tests/explosions.inc`, `tests/wildlife.inc`, `tests/worldstate.inc` (inkl. Junk-Fuzzing, Zeitüberlauf & 30-%-Verlust über
  `SimNet`), `fakepeer --scenario explosion|wildlife|worldstate` sowie automatisierte 2-Prozess-UDP-Tests
  `tools/test-explosion.py`, `tools/test-wildlife.py` und `tools/test-worldstate.py`;
  [Spieltests EX01–EX04, AN01–AN03, WS01–WS04](docs/live-tests.md#s37-feuer-explosionen--zerstörung-port-27329-konzept) offen.

## In Arbeit · S3.5 Türen & Tore + S3.6 Objekte, Pickups & Beute (2026-12-13)

- [Türen, Pickups & zerstörbare Objekte](docs/welt-props.md) & [Engine-/ABI-Befunde](docs/research/welt-props.md)
  (`core/include/luzlink/worldprops.h`, `core/src/worldprops.cpp`, `plugin/worldprops.h`, `plugin/worldprops.cpp`,
  `plugin/shared.h`, `plugin/shared.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis, dass sämtliche
    GTA-VI-Door-System-Natives (`_GET_DOOR_FROM_ENTITY`, `_HAS_DOOR_BEEN_REGISTERED`, `_GET_DOOR_TARGET_OPEN_RATIO`,
    `IS_DOOR_CLOSED`, `_IS_BROKEN_DOOR`, `_REQUEST_DOOR_FLAGS`, `_SET_DOOR_LOCK_STATE`, `_SET_DOOR_OPEN_RATIO`,
    `_CLOSE_DOOR`) volle **64-Bit-`doorId`** erwarten (kein 32-Bit-`Hash`-Abschnitt!) und persistent ohne `*_THIS_FRAME`-Lücken
    wirken; zudem `BLOCK_PICKUP_FROM_PLAYER_COLLECTION`, `SET_PICKUP_NOT_LOOTABLE`, `HAS_OBJECT_BEEN_BROKEN`,
    `_DAMAGE_OBJECT_FRAGMENT_BY_INDEX` und 64-Bit-Modell-ABI für `GET_CLOSEST_OBJECT_OF_TYPE` belegt.
  - **S3.5 Türen, Tore & Schranken (`Ev::WorldProp = 21`):** 64er-Tür-Ringtabelle mit Last-Writer-Wins (monotone Epoche,
    Host-Tiebreak, 400-ms-Echo-Sperre), strikter Host-Autorität für Missions-Türen (`kDoorFlagMission`), `DoorSnapshot`
    bei Join/Reconnect, verzögerter Anwendung beim Nachstreamen (`< 120 m`) sowie gefahrloser `5 Hz`-Interaktions- &
    Schadens-Watchlist (S2.4-Türgriff, freies Zielen, Kollision/Schaden — null Bulk-Lock-Faults).
  - **S3.6 Pickups & zerstörbare Objekte (`Ev::WorldProp = 21` + S3.1):** Remote-`Thing::Pickup`-Kopien persistent gegen
    lokale Selbst-Entnahme gesperrt; Owner-First-Arbitrierung (`PickupClaim` → einmaliges `PickupGrant` + `SharedWorld::removeById`
    bzw. `PickupDeny::AlreadyTaken`), typisierte Sofort-Wirkung (`Health`, `Armour`, `Weapon`, `Ammo`, `Cash`-Hook für
    S6.4/S7.1 + Feed) sowie Adoption dynamischer Objekte und Fragment-Sync (`PropBroken`).
  - **Overseer-Befund `OV-07` mitbehoben (`plugin/shared.cpp`):** S3.3-Gast-Bereinigung schont jetzt Peds in Innenräumen
    (`INTERIOR::GET_INTERIOR_FROM_ENTITY != 0`) sowie stationäre Scenario-Peds (`PED::IS_PED_USING_ANY_SCENARIO`).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::WorldProp` + CSV-Spalten `ev_worldprop_in,ev_worldprop_out`,
    `WorldProps (S3.5/S3.6)`-Block in `diag-*.txt`, F4-Diagnosezeile „Türen & Pickups (S3.5/S3.6)“, `[world]`-Schalter
    (`doors`, `pickups`, `objects`, `worldprops_probe`) mit vollständiger `i18n.de`-Übersetzung in `manifests/LuzLink.luz.json`,
    `tests/worldprops.inc` (inkl. Junk-Fuzzing, 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario doors`
    / `pickups` sowie automatisierter 2-Prozess-UDP-Test `tools/test-worldprops.py`;
    [Spieltests WP01–WP06](docs/live-tests.md#s35--s36-türen-pickups-und-objekte-port-27329-konzept) offen.

## In Arbeit · S3.3 Verkehr und Passanten (2026-12-13)

- [Verkehr und Passanten](docs/verkehr.md) & [F13 Engine-/ABI-Befunde](docs/research/verkehr.md)
  (`core/include/luzlink/population.h`, `core/src/population.cpp`, `core/include/luzlink/entities.h`,
  `core/src/entities.cpp`, `plugin/shared.h`, `plugin/shared.cpp`):
  - **Offline-F13-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Nachgewiesen, dass `*_THIS_FRAME`-Dichte-Multiplikatoren
    jeden Engine-Frame zurückgesetzt werden (`0x0062F310` / `0x0095C700`), GTA VI aber echte **persistente Obergrenzen**
    besitzt (`VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP` `0x5500241FDEFFE663` für Zufalls- und Park-Fahrzeuge sowie
    `POPULATION::_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER` `0x370CEFE995818886` für Ambient-Peds), die bei ~17–21 Hz
    VODKA-Tickrate lückenlos greifen und sich bei Trennung/`Einfg`-Hot-Reload zustandslos auf `1.0f` zurücksetzen lassen.
    `MISC::_INSERT_POP_MULTIPLIER_SPHERE` als Stub identifiziert; `ENTITY::GET_ENTITY_POPULATION_TYPE` (`{1, 3..6}` Ambient
    vs. `7/8` Mission) binär belegt.
  - **Core-Zustandsautomat & Protokoll (`Msg::Population = 15`, StateKey `10`, `EntityPriority::Ambient`):**
    17-Byte-Drahtformat (Host → Gast, `Channel::World`), `115 m / 130 m`-Nahbereichs-Hysterese mit Haltezeiten,
    `Pacer`-Stau-Skalierung (harter Ambient-Deckel `<= 32` bei garantierter `32`-Slot-Reserve für `Interacted`/`Mission`/
    `PlayerVehicle`), sofortiger Prioritäts-Aufstieg (`EntitySync::promote` & automatischer Aufstieg bei Übergabe),
    Kandidaten-Bewertung inkl. Insassen-Slot-Budget, gruppiertes Trimmen sowie Gast-Timeout-/Trennungs-Rückfall (`4 s`).
  - **Plugin-Adapter & strikter Schutz:** Gedrosselter `2 Hz`-Host-Scan & unauffällige Gast-Bereinigung (max. `3`/Scan,
    bevorzugt außerhalb des Blickfelds) mit striktem Schutz für Spieler, eigenes Auto, Puppe, `Body::owns`, Story-`PERSCHAR`,
    Missions-Entities, S3.1-Einträge und Fahrzeuge mit geschützten Insassen.
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::Population` + CSV-Spalten `pop_in,pop_out`, Block in `diag-*.txt`,
    F4-Diagnosezeile „Verkehr & Passanten (S3.3)“, `[world]`-Einstellungen (`traffic`, `traffic_budget`, `traffic_radius`,
    `traffic_suppress`, `traffic_probe`) mit vollständiger `i18n.de`-Übersetzung in `manifests/LuzLink.luz.json`,
    `tests/population.inc` (inkl. 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario traffic` /
    `traffic_split` sowie 2-Prozess-UDP-Test `tools/test-traffic.py`;
    [Spieltests TR01–TR06](docs/live-tests.md#s33-verkehr-und-passanten-port-27329-konzept) offen.

## In Arbeit · S3.4 Polizei und Fahndung (2026-12-13)

- [Realistische Koop-Fahndung](docs/fahndung.md) & [Engine-/ABI-Befunde](docs/research/fahndung.md)
  (`core/include/luzlink/wanted.h`, `core/src/wanted.cpp`, `plugin/wanted.h`, `plugin/wanted.cpp`, `plugin/shared.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Verifiziertes ABI für `GET_PLAYER_WANTED_LEVEL` /
    `VI_RAISE_PLAYER_WANTED_LEVEL` / `CLEAR_PLAYER_WANTED_LEVEL` (alle auf `Entity`), `SET_CREATE_RANDOM_COPS` (persistent,
    kein `*_THIS_FRAME`) sowie die kritische GTA-VI-Besonderheit `SET_DISPATCH_COPS_FOR_PLAYER(incidentId, toggle)` +
    `LAW::_SET_INCIDENT_DISPATCH_ENABLED(incidentId, toggle)` über `LAW::_GET_WANTED_INCIDENT_FOR_PED(ped, 0, FALSE)`.
  - **Realistischer Nahbereichs-Modus als Standard (`WantedMode::Proximity`, `radius = 120 m`):** Gemeinsame Fahndung nur,
    wenn beide zusammen Verbrechen begehen (`<= 120 m` oder im selben Auto) oder direkt in eine laufende Schießerei einsteigen
    (`<= 55 m`, 2 s Haltezeit). Weit auseinander bleiben Fahndungssterne und lokale Polizei streng unabhängig. Trennen sich
    beide während einer Verfolgung (`> 180 m` für 3 s), entkoppeln sie sich ohne Stern-Lösch-Exploit und fliehen getrennt weiter.
    Optional umschaltbar auf `Immer gemeinsam` oder `Aus`.
  - **Protokoll (`Ev::Wanted = 20`), S3.1-Polizei-Sharing & F5-Zielerfassung:** Bounds-geprüfter 28-Byte-Codec (`State`,
    `CrimeReport`, `Decouple`) mit Host-Abstandsprüfung, Sequenzschutz und Gast-Dispatch-Sperre (keine Doppel-Polizei);
    Host teilt bei gekoppelter Fahndung aktive Streifenwagen (`_IS_LAW_ENFORCEMENT_VEHICLE` / Sirene) und Polizisten
    (`_IS_PED_A_COP` / im Kampf) über S3.1 und weist der Gast-Puppe temporär die Spieler-Relationship-Gruppe zu (F5).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Wanted` + CSV-Spalten `ev_wanted_in,ev_wanted_out`, Block in `diag-*.txt`,
    F4-Diagnosezeile „Fahndung & Polizei (S3.4)“, F4-Einstellungen unter `[world]`, vollständige `i18n.de`-Übersetzungen in
    `manifests/LuzLink.luz.json` (inkl. Behebung von `OV-01`), `tests/wanted.inc` (inkl. 30-%-Verlust über `SimNet`),
    `fakepeer --scenario wanted` sowie automatisierter 2-Prozess-UDP-Test `tools/test-wanted.py`;
    [Spieltests W01–W06](docs/live-tests.md#s34-polizei-und-fahndung-port-27329-konzept) offen.

## 0.13.0 · S3.1 Vollausbau: Gemeinsame Welt (2026-12-13)

- [Geteilte Entities](docs/entities.md) & [Engine-/ABI-Befunde](docs/research/entities.md) (`core/include/luzlink/entities.h`,
  `core/src/entities.cpp`, `core/src/wire.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `dev/luzhook/src/outfit.cpp`):
  - **LuzHook-SDK-Bridge + Hot-Reload-Fallback:** Neue build-unabhängige, SEH-geschützte Exporte `getVehicleModItems`,
    `applyVehicleModItems` und `getNearbyEntities` (alle aus `game_scarlett_master.exe` 1.0.2.1 verifiziert, einheitliches
    RAGE-VI-Managed-Value-Array). `LuzLink.asi` löst sie dynamisch per `GetProcAddress` mit identischem Direkt-Fallback auf.
  - **Volle Fahrzeug- & Ped-Beschreibungen + `Life::Update`:** Synchronisiert GTA-VI-Fahrzeug-Mod-Items (`_GET_MOD_ITEMS_ON_VEHICLE` /
    `_ADD_MOD_ITEM_TO_VEHICLE` / `_REMOVE_MOD_ITEM_FROM_VEHICLE`), Basis-Preset (`_GET_CURRENT_VEHICLE_ITEM` /
    `_APPLY_VEHICLE_PRESET_BY_HASH`), Schmutz (`[0..1]`), Fenstertönung, Kennzeichentyp sowie volle Ped-Outfit-Kits (bis 128,
    Wiederverwendung der S2.6-Bridge) — inkl. zuverlässigem `Life::Update` ohne Respawn und 0 Zusatzbytes bei leeren Listen.
  - **Ped-Bewegung, Sitzbindung & Fahrzeugstatus:** `EntityFrame` trägt `pedFlags` (Tot, Ragdoll, Flucht, Kampf, Hände hoch,
    Im Fahrzeug) + `vehicleId`/`seat` (`SET_PED_INTO_VEHICLE` in geteiltem Auto) sowie `vehFlags` (Motor, Licht, Sirene, Tot,
    Handbremse). Geteilte Peds laufen über `TASK_GO_TO_COORD_ANY_MEANS` + sanfte Korrektur statt zu rutschen.
  - **Übernahme, Missionen, Distanz-Übergabe & Härtung:** 128 Entities/Seite mit Prioritäts-Eviction (`Prop < Interacted < Mission < PlayerVehicle`)
    und Create-Burst-Pacing (`maxReliablePerTick = 8`); Übernahme eigener Treffer/Kollisionen + Auto-Insassen + automatische
    Host-Missions-Übernahme mit Pinning (S8.3-Vorbereitung); 64-Bit-Modellvalidierung (`IS_MODEL_VALID` direkt mit `uint64_t`);
    automatische Ped-Distanz-Übergabe (>35 m / <20 m, 2 s Haltezeit, 5 s Cooldown); gehärteter Ex-Besitzer-Lebenszyklus für
    übergebene native Engine-Fahrzeuge/-Peds.
  - **Diagnose, Einstellungen & Tests:** F4-Diagnosezeile „Geteilte Welt (S3.1)“, Block in `diag-*.txt`, Manifest-Seite
    `[entities]` (`enabled`, `missions`, `ped_handoff`, `appearance`, `probe`), `fakepeer`-Szenarien `convoy` & `handoff`,
    erweiterte Offline- (`tests/entities.inc`) und Live-UDP-Tests (`tools/test-entities.py`); [Spieltests E01–E12](docs/live-tests.md#s31-gemeinsame-welt) offen.

## In Arbeit · S2.6 Aussehen (2026-12-13)

- [Aussehen](docs/aussehen.md) ([Engine- & Native-Befunde](docs/research/aussehen.md), `core/include/luzlink/appearance.h`,
  `core/src/appearance.cpp`, `plugin/appearance.h`, `plugin/appearance.cpp`, `dev/luzhook/src/outfit.cpp`):
  - **LuzHook-SDK-Bridge (`getPedOutfitKits`, `applyPedOutfitKits`):** Offline aus `game_scarlett_master.exe` (1.0.2.1)
    verifiziertes ABI ohne feste RVAs — liest alle ausgerüsteten Kits (Kleidung, Frisur, Tattoos, Schmuck, Brille) aus
    dem Managed-Value-Array von `MISC::_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` (SEH-geschützt) und wendet beliebige
    Kit-Listen + Basis-Outfit über temporäre Outfit-Collections (`_REQUEST_OUTFIT_COLLECTION` →
    `_INSERT_OUTFIT_COLLECTION_ITEM` → `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` → `_RELEASE_OUTFIT_COLLECTION`)
    direkt auf die Puppe an; identischer Direkt-Fallback in LuzLink für sofortiges Hot-Reload per `Einfg`.
  - **Protokoll & Drosselung (`Ev::Appearance = 14`, `Msg::Appearance = 11`):** Kanonische, deduplizierte Kit-Liste
    (bis 128 Kits) + Basis-/Appearance-Hash + Dreck, Nässe (inkl. Haar-Nässe & `SET_PED_WETNESS_ENABLED_THIS_FRAME`),
    Schweiß, Blut und Sauberkeit (`0..3`). Zuverlässig im Koop, zeitgestempelt in lokalem Geist (`F9`) und `.lzlg`-Aufnahmen.
    Sofort bei Beitritt, Rollen-/Körpertausch und Kleidungswechsel; reine Oberflächenänderungen ab ≥ 5 % (bzw. `0 ↔ >0`)
    mit max. 1 Hz. Arbeitet strikt am Ped (Story-`PERSCHAR` unberührt), mit Modell-Wächter, 3-stufiger Apply-Kaskade,
    Retry-Backoff und 2-s-Oberflächen-Auffrischung.
  - **Diagnose, Einstellungen & `fakepeer`:** F4-Diagnose-Zeile „Aussehen (S2.6)“, Eintrag in `diag-*.txt`, CSV-Spalten
    (`appear_in/out`, `ev_appear_in/out`), Manifest-/INI-Seite `[appearance]` (`enabled`, `surface`, `probe`), sowie
    `fakepeer --scenario appearance` und `--outfit/--kit/--dirt/--wet/--sweat/--blood/--cleanliness`.
    Offline-Tests (`testAppearance`) grün; [Spieltests O01–O06](docs/live-tests.md#s26-aussehen) offen.

## In Arbeit · S2.7 Gesundheit, Rüstung, Ausdauer (2026-12-13)

- [Vitalwerte](docs/vitalwerte.md) (`core/include/luzlink/vitals.h`, `core/src/vitals.cpp`):
  - **Synchronisation (`Msg::Vitals = 10`, `Ev::Vitals = 13`):** Eigene 18-Byte-Nachricht (1 Hz Heartbeat + sofort bei
    Schaden/Heilung/Rüstungsänderung, Ausdauer auf 5 Hz gedrosselt) mit echten Ist-/Max-Werten für Leben, GTA-VI-Körperzonen-Rüstung
    (`VI_GET_PED_VITAL 0..5`, `-1/-1`-sicher + Einmal-Probe-Log ins `LuzHook.log`) und Ausdauer (`_GET_PED_STAMINA`, Zehntel).
    Kritische Übergänge (`Initial`, `Died`, `Respawned`, `ArmourBroken`) laufen zusätzlich zuverlässig über den Event-Kanal;
    `.lzlg`-Aufnahmen bleiben voll kompatibel (inkl. Fallback auf `PedState::health`).
  - **Puppe, Charakterwechsel & S5.6-Fundament:** Puppe bleibt lokal dauerhaft unverwundbar (`SET_ENTITY_INVINCIBLE` +
    `SET_ENTITY_CAN_BE_DAMAGED=TRUE` + defensiver LP-Schutz); `Puppet::pollHit()` beobachtet lokale Treffer (Waffe, Knochen,
    Schaden) als S5.6-Schnittstelle ohne lokalen LP-Abzug. `Body` (S2.1) nimmt Rüstungszonen und Ausdauer beim Rollenwechsel mit.
  - **Anzeige, Diagnose & `fakepeer`:** Namensschild mit Lebens- und Rüstungsbalken (grün/gelb/rot, „TOT“, 350-ms-Trefferblitz),
    F4-Zeile „Partner-Vitalwerte“ (Sitzung & Verbindung inkl. Ist/Max-Detailansicht), Feed-Meldung bei Tod/Respawn, S1.9-Zähler
    (`vitals_in/out`, `ev_vitals_in/out` im CSV & F4-Diagnose-Tab), `fakepeer --scenario vitals` + `--health/--armour/--stamina`.
    Offline-Tests (`testVitals`) und Live-UDP-Test grün; [Spieltests V01–V06](docs/live-tests.md#s27-gesundheit-rüstung-ausdauer) offen.

## 0.12.0 · S3.1 Gemeinsame Welt (2026-12-13)

- [Entity-Sync](docs/entities.md) für Fahrzeuge, Peds, Objekte und sichtbare Pickup-Kopien.
  Getrennte Netz-IDs, zuverlässiger Lebenszyklus und Übergabe, Zustandsstrom pro ID,
  Sichtbereich, Wiederbeitritt, S1.9-Abgleich und CSV. Die Puppe kann das geteilte Auto benutzen.
- Für beide Teilnehmer denselben Build verwenden. Das Kennzeichen für geteilte Fahrzeuge
  im PedState erfordert die neue Minor-Version. Ältere Aufnahmen bleiben lesbar.
- fakepeer mit `entity`, `entities`, `crowd` und `takeover`, coretest und
  `tools/test-entities.py`. [Spieltests E01–E08](docs/live-tests.md) offen.

## In Arbeit · S2.4 Animationen und Gesten (2026-12-13)

- [Gesten und Interaktionen](docs/animationen.md) (`core/include/luzlink/animation.h`, `plugin/gestures.h/cpp`):
  - Umschalt+F11 **und** F4 → Sitzung („Hände hoch / Hände runter“, Controller-tauglich) schalten Hände hoch/runter;
    echte Interaktionen (Telefon, Sitz, Tür, Gegenstand) lösen den 3-s-Timer sofort ab.
  - Telefon (inkl. sauberem `_DESTROY_MOBILE_PHONE_FOR_PED`-Aufräumen und Probe-Log), Szenariopunkte (inkl.
    500-ms-Prüflog), Tür und Gegenstand (S3.1-ID oder Objekt-/Anker-Facing ohne Heading-Überschreibung sowie
    `_GET_ITEM_INTERACTION_ENTITY_FROM_PED`-Fallback) und Hex-/Dezimal-Clip-Katalog in `[animation]` (`nodes=0` Standard).
  - Zuverlässige Wechsel (`Ev 10`), laufende Zustände (`Msg 8`, Same-Timestamp-Serial-Ersetzung & 32-Bit-Wrap),
    Aufnahmen (inkl. `forceRefresh()` bei Aufnahmestart in laufender Pose, A07), F4-Diagnose-Zähler (`Animation`),
    CSV und `fakepeer --scenario gesture --pose hands|phone|cycle`. Ingame-Abnahme A01–A08 offen.

## 0.11.0 · S1.9 Diagnose, Netz-Log und Desync-Anzeige (2026-12-13)

- **S1.9 Diagnose** ([docs/diagnose.md](docs/diagnose.md), `core/include/luzlink/diag.h`, `core/src/diag.cpp`):
  - **Netz-Log pro Sekunde (`TrafficLog`):** Zählt alle Paket-, Zustands- (`Ped`, `Vehicle`, `Combat`, `World`),
    Ereignis- (`Profile`, `World`, `Probe`, `Notice`, `Role`, `Pause`, `Motion`, `SyncCheck`) und Steuerarten
    (`Hello`, `Welcome`, `Refuse`, `Data`, `Bye`, `Ping`, `Pong`) pro Sekunde nach Anzahl und Bytes (Ein/Aus),
    zusammen mit Retransmits, verworfenen Paketen, S1.8-Budget (`statesHeld`, `statesDropped`, `pacerScale`),
    Playout-Anteilen (`Interp`/`Extrap`/`Held`), Puppenfehler, Sprüngen (`snaps`) und Frame-Rechenzeit (µs, S12.5).
    120-s-Ringpuffer + 64 Vorfälle; optionales CSV-Log (`mods\Luz\LuzLink\netlog-*.csv`, max. 10 Dateien) und
    Ein-Klick-Bericht (`mods\Luz\LuzLink\diag-*.txt`).
  - **Desync-Anzeige & S12.6-Fundament (`SyncMonitor`, `PosHistory`, `Ev::SyncCheck = 9`):** Alle 5 s Abgleich über
    sechs Achsen (Puppe lokal, Playout, latenzfreier Spiegel-Positionsabgleich zum selben Zeitstempel `T`, Rollen,
    Weltzeit/Wetter, Entity-Hash für S3.1/S12.6) mit Ampel (`Synchron` / `Abweichung` / `DESYNC`), Hysterese und
    Schutz gegen Fehlalarme bei Partner-Pause oder SkyCam-Flug.
  - **F4-Karte & Statuspille:** Eigener 4. Tab **Diagnose** (Synchronität, Pakete/s, Leistung, CSV-Log, Bericht
    speichern, optionale Leitungssimulation auch für echte Sitzungen). Statuspille meldet `· DRIFT`, `· DESYNC`,
    `· LOG` und `· SIM`.
  - **SimNet & `fakepeer`:** `SimNet` unterstützt jetzt Doppelpakete (`dup`), periodische Totalaussetzer (`blackout`)
    und getaggte UDP-Ziele. `fakepeer` hat `--net`, `--lag`, `--jitter`, `--loss`, `--dup`, `--blackout`, `--seed`,
    Szenarien (`--scenario circle|drive|shoot|burst|desync`), gezielte Desync-Injektion (`--desync pos|weather|role|entity`),
    `--netlog <pfad.csv>` und `--verbose`. Offline-Tests (`testDiag`, `testSimNetDiag`) grün; Spieltests D01–D06 offen.

## In Arbeit · S2.1 Die eigene Figur (2026-12-13)

- [Die eigene Figur](docs/figur.md) (`core/include/luzlink/body.h`, `plugin/body.cpp`): vollständiger
  Körper-Lebenszyklus mit offline getestetem Zustandsautomaten (`BodyController`, `BodySlotPool`, `WeaponQueue`).
  - **Fahrzeug & Sitz:** Fahrersitz/Beifahrersitz bleiben beim Umwandeln, Tauschen und Wiederherstellen erhalten.
  - **Alle Waffen & Munition:** Vollständiger Katalogtransfer (`weaponlist.h`) inkl. Munition über nicht-blockierende
    Warteschlange – hinein, beim Tausch und beim Sitzungsende zurück auf die Original-Figur. Gesundheit und Fahndung
    kommen mit; `SET_PED_INFINITE_AMMO_CLIP` wird beim Übernehmen einer Puppe sauber zurückgesetzt.
  - **SkyCam-Beitritt:** Gast wird bereits oben in 750 m Höhe unsichtbar umgewandelt und landet nahtlos als seine Figur.
  - **Sicherheit:** Kontext-Gate (Tod, Switch, Cutscene, Ragdoll, Fall, Einsteigen), verzögertes `restore()` ohne
    Original-Verlust, `EmergencyUnpark` bei Respawn auf geparkter Figur, 2-Slot-Pool ohne Leak (`Body::owns` schützt
    vor `Puppet`), automatisches Spielstand-Backup (`savesBackup("before-luzlink-body")`), Autosave-Wächter und
    PERSCHAR-Selbstheilung nach `Insert`-Neuladen (`[body]` in `LuzLink.ini`).
  - F4-Karte: Zeile „Körper“ und Notfall-Aktion „Original-Figur wiederherstellen“. Offline-Tests (`testBody`),
    Spieltests T86–T91 offen.

## In Arbeit · S2.3 Bewegung (2026-12-13)

- [Bewegung](docs/bewegung.md) mit zeitgestempelten Wechseln über `Motion` (Ev 8), auch bei fakepeer.
  Standdrehung, Sprung und Klettern, Leiter, Tauchtiefe, Ducken, Deckungsphasen und Fallschirm in P2.
  F9 hält Abstand und erhält dabei die vertikale Bewegung.
- Offline am 13.12.2026 im separaten Release-Build geprüft. 1.331 Prüfungen im gemeinsamen Stand
  bestanden, Plugin und Manifest geprüft. Keine Installation für diesen Test.
- Spieltests B01–B07 offen. Dauerhafte Deckung, Schleichgang und erzwungene Ragdoll-Pose bleiben offen.

## 0.10.0 · Senderaten und Budget (2026-12-13)

- **S1.8 Bandbreite** (`pacer.h`): Jede Art Zustand hat eine Rate nach Wichtigkeit: deine Figur und dein Auto
  30 Hz, Nahes 20 Hz, Fernes 2 Hz (`Pacer::rateFor` nach Entfernung, für S3.1), die Welt 1 Hz.
  - **Staukontrolle:** Verlust über 3 % (schnelles Maß `recentLoss`, jedes Paket zählt 1/16) oder ein Ping 150 ms über dem besten bremst alles auf 70 % (höchstens
    einmal pro Sekunde, bis ein Viertel, deine Figur nie unter 10 Hz). Jede ruhige Sekunde bringt 10 % zurück.
  - **Budget:** `Link::send` mit Priorität und Schlüssel; `setStateBudget` (Upload-Grenze, Karte und `[net]
    upload`). Was nicht passt, wartet ein Bild als neuester Stand, das Unwichtigste zuerst. Ereignisse, Acks und
    Pings zählen nicht.
  - **Gepackt:** Das Modell (8 Bytes) geht nur bei Änderung und einmal pro Sekunde mit: Figur 30 statt 38 Bytes,
    Auto 31 statt 39. Aufnahmen von vorher lesen sich weiter (an der Länge erkannt).
  - Karte: „Senderate“ (Verbindung), „Upload-Grenze“ (Einstellungen). Offline getestet: Raten, Drosseln und
    Erholen, Budget mit Prioritäten, Schlüssel, altes Format.
- fakepeer: `--drop N` (verwirft N % des Eingangs, 20 s an, 20 s aus).

## 0.9.0 · Pause, Aussetzer, Fortsetzen (2026-12-13)

- **S1.7 Pause:** Läuft das Spiel ohne Skripte (Pausemenü, Ladebildschirm), hält ein eigener LuzLink-Faden die
  Verbindung am Leben und meldet dem Mitspieler „pausiert“ (neues Ereignis `Pause`, Ev 7). Karte: „MITSPIELER
  PAUSIERT“, Namensschild „· pausiert“. Der Faden ruft keine Spielbefehle auf; Zustände aus der Pause verfallen,
  Ereignisse warten auf das nächste Bild.
- **Aussetzer:** Die Verbindung hält jetzt 12 s Stille aus (vorher 5 s). Ab 1,5 s zeigt die Karte „VERBINDUNG HAKT“.
  Bricht sie doch ab, behältst du deine Figur eine Minute lang: kommt der Mitspieler wieder, geht es dort weiter.
- **Fortsetzen nach Neustart:** Die laufende Sitzung steht in `settings\LuzLink.ini` `[session]`. Nach einem
  Neustart oder Absturz innerhalb von 15 Minuten hostet LuzLink wieder bzw. tritt mit dem Flug wieder bei, sobald
  du 3 s in der Welt bist. Absichtliches Verlassen löscht das. Schalter „Nach Neustart fortsetzen“ (`[net] resume`).
- fakepeer: `--pause-every N` (alle N s für 10 s pausiert).

## 0.8.0 · Rollen und Figurentausch (2026-12-13)

- **S1.5 Rollen** ([docs/rollen.md](docs/rollen.md)): Einer ist Lucia, einer Jason. Der Host behält seine Figur,
  der Gast wird automatisch die andere.
  - Allein wechseln ist während der Sitzung gesperrt: LuzLink setzt dich zurück.
  - **Charakter tauschen** nur gemeinsam: neben dem Mitspieler T halten (Pad: Steuerkreuz links) oder in der Karte.
    Fragen beide innerhalb von 20 s, tauschen beide sofort (der Host entscheidet).
  - Neues Ereignis `Role` (Assign, Ask, Cancel, Go). `roles.h` ist offline getestet: Zuteilung, Tausch in beide
    Richtungen, doppeltes Go, Ablauf, Go vom Gast wird ignoriert.
- **S2.1 Die eigene Figur** (`body.h`): `_CHANGE_PLAYER_TO_PED` auf eine eigene, sichtbare Hauptfigur (T73 per
  Konsole geprüft).
  - Die verlassene Figur des Spiels wird geparkt. Die Waffe in der Hand kommt mit.
  - Beim Sitzungsende geht es zurück in die Figur des Spiels.
- Die Puppe folgt der Rolle des Mitspielers und wird nach einem Tausch neu erzeugt.
- Karte: unter Sitzung die Zeilen „Figuren“ und „Charakter tauschen“. Unter dem Namensschild der Tausch-Hinweis mit
  Haltebalken.
- fakepeer: Er teilt als Host die Rollen zu und stimmt einem Tausch nach 2 s zu (`--no-swap`: nie).

## 0.7.0 · Versionen und Kompatibilität (2026-12-12)

- **Protokoll 5** (S1.3, [docs/handshake.md](docs/handshake.md)).
  - Das Hello trägt die LuzLink-Version.
  - Der Host weist ab bei anderem Protokoll, anderem Spiel-Build oder anderer LuzLink-Haupt-/Nebenversion. Ein
    anderer Patch geht durch.
  - Das Refuse nennt jetzt Build, LuzLink- und LuzHook-Version des Hosts. Ein 0.6.0-Gast hört „anderes Protokoll“,
    statt nur zu warten.
  - Der Host meldet, wen er abgewiesen hat und warum.
- **Profil mit Mod-Liste:** Name und Version jedes eingeschalteten Mods aus seinem Luz-Manifest. LuzLink und LuzHook
  stehen auf eigenen Zeilen.
- **Regeln in `compat.h`**, offline getestet: Sperre oder Hinweis für Spiel-Build, LuzLink, LuzHook, Figuren (beide
  dieselbe) und Mods (fehlt / andere Version).
- **Karte:**
  - Neuer Abschnitt **Kompatibilität** unter Verbindung, fünf Zeilen mit grün/gelb/rot. Das Detail nennt beide Seiten
    und jeden Mod-Unterschied.
  - Der Zustand zeigt die Zahl der Hinweise.
  - Abweisungen stehen als deutscher Satz mit beiden Versionen.
- fakepeer: `--as-version`, `--as-build`, `--as-hook`, `--lead lucia|jason`, `--mods "A 1.0,B 2"`.

## 0.6.0 · Der Kanal und die Luz-Karte (2026-12-12)

- **Protokoll 4: ein verschlüsselter, zuverlässiger Kanal** (S1.2, [docs/kanal.md](docs/kanal.md)).
  - Handshake mit ECDH P-256 und HKDF-SHA256 über den ganzen Handshake. Jedes Paket ist AES-256-GCM, alles mit
    Windows-CNG, ohne fremde Bibliothek.
  - Replay-Fenster mit 128 Paketen. Abweisen mit Grund (Protokoll, Spiel-Build, schon besetzt).
  - Sicherheitscode zum Vergleichen (6 Ziffern).
  - Zustände bleiben unzuverlässig. Ereignisse kommen genau einmal und in Reihenfolge an, bis 256 KB, in Teilen.
  - Acks mit 128 Bits, RTO nach RFC 6298, schnelles Neusenden. Alles eines Frames geht am Ende des Frames in einem
    Paket raus. Ping und Pong bei Stille.
  - coretest: Testvektoren, Angriffe, 1000 Ereignisse und 256 KB bei 30 % Verlust.
- Ereignisse (`events.h`): Profil (Name, Figur), Wetterwechsel des Hosts (jetzt sicher), Kanal-Test (Probe und
  Echo), Kurzmeldung.
- **Die F4-Karte im Luz-Design** (luzui, wie Luz und LuzMenu), eine Karte zur Zeit (CardLock 3). Tabs:
  - **Sitzung:** Hosten, Beitreten, Erneut, Zum Mitspieler fliegen (S9.4), Verlassen, deine Adressen (Enter
    kopiert).
  - **Verbindung:** Zustand, Mitspieler, Ping mit Balken, Verlust, Daten, Verschlüsselung, Sicherheitscode,
    Ereignisse, Kanal testen.
  - **Einstellungen:** Name, Port, Statusanzeige, Namensschild.
- Bei geschlossener Karte: Statusanzeige oben links und Namensschild mit Entfernung, beide im Luz-Stil. Meldungen
  gehen in den Luz-Feed.
- Das alte F4-Fenster und das Textfeld (lobby, hud) sind weg.
- Nach T63: Der Kopf heißt „luz LINK“. LuzMenu (LuzHook) blendet seine HUD-Anzeigen unter jeder Luz-Karte aus, nicht
  nur unter Luz. Pad-Tasten zählen nur einmal (LuzHook gibt sie schon als Tasten weiter). Links/rechts wechselt
  immer den Tab, Esc/B geht Schritt für Schritt zurück. Beim Entladen (Neuladen, Spielende) bekommt der Mitspieler
  sofort ein Bye statt 5 s Stille. Das Kanal-Testergebnis steht auf Deutsch. Virtuelle Adapter (Hyper-V, WSL, VirtualBox, VMware) stehen nicht mehr unter „Deine Adressen“.
- fakepeer spricht Protokoll 4: Er zeigt den Sicherheitscode, schickt den Kanal-Test zurück und zeigt Ping, Verlust
  und Ereignisse.

## 0.5.0 · Flug beim Beitreten (2026-12-12)

- Beim Beitreten fliegt eine Skript-Kamera wie beim Figurenwechsel des Spiels in drei Sprüngen hoch (40, 220,
  750 m), wartet oben auf die Verbindung, schwenkt zum Host und springt dort herunter. Oben wirst du unbemerkt neben
  den Host gesetzt (zu Fuß 2 m hinter ihm, im Auto mit dem Auto 4 m neben ihm): Beitreten heißt jetzt, beim Host zu
  landen. Ohne Antwort nach 15 s kommt sie dort herunter, wo du warst.
- fakepeer `--stand X Y Z`: ein Host, der woanders steht.

## 0.4.1 · Adresse tippen (2026-12-12)

- Im Join-Feld kommen Ziffern, Punkt und Doppelpunkt direkt von der Taste, unabhängig vom Layout (deutsches Layout:
  „127.0.0.1:27320“ kam als „127.0.0.1.2320“ an). Der Port darf auch nach Leerzeichen, Komma, Schrägstrich stehen oder
  als fünfte Zahl (`127.0.0.1.27320`).

## 0.4.0 · Gemeinsame Welt: Zeit und Wetter (2026-12-12)

- Neue Nachricht **World** (Protokoll 3): Der Host schickt jede Sekunde Uhrzeit und Wetter (`GET_CURR_WEATHER_STATE`:
  vorher, nachher, Übergang), der Gast übernimmt sie (`SET_CLOCK_TIME` ab 2 Spielminuten Abweichung,
  `SET_CURR_WEATHER_STATE`).
- Zielen der Puppe zurückgestellt (VI hat keinen Ziel-Befehl mehr, siehe `docs/research/combat.md`); Waffe in der Hand
  und Schüsse bleiben.
- fakepeer `--listen --time HH:MM --weather NAME|0xHASH`: ein Fake-Host, dem das Spiel als Gast beitritt.

## 0.3.1 · Zielen (2026-12-12)

- Zielen über `_SET_PED_FORCE_AIM` und `_SET_GAME_AIM_TARGET_FOR_PED` jeden Frame, die Puppe läuft mit ihrem eigenen
  Gang-Task weiter. Der Ziel-Task aus 0.3.0 hielt nur die Waffe (T50).

## 0.3.0 · Waffen (2026-12-12)

- Neue Nachricht **Combat** (Protokoll 2: 0.2.x und 0.3 verbinden sich nicht miteinander): Waffe in der Hand, Zielen,
  Nachladen, Zielpunkt (50 m entlang der Kamera), Schusszähler.
- Die Puppe nimmt die Waffe in die Hand (`giveWeapon`, `SET_CURRENT_PED_WEAPON`), zielt im Stehen und Gehen
  (`TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD`, alle 0,4 s) und schießt mit (`SHOOT_SINGLE_BULLET_BETWEEN_COORDS`, ohne
  Schaden: Treffer kommen später vom Schützen). Das Log schreibt `combat:`-Zeilen, was davon griff.
- fakepeer spiegelt auch Waffe, Zielen und Schüsse.

## 0.2.1 · Co-op-Fenster (2026-12-12)

- **F4 öffnet das Co-op-Fenster**: Host a session, Join (Adresse tippen oder Strg+V, auch `ip:port`), den letzten Host
  wieder, Leave. Zeigt die eigenen Adressen (LAN, Tailscale) mit Port. Hält Tastatur und Pad-Navigation vom Spiel fern.
  Pfeile/Tab, Enter, Rücktaste, Esc; am Pad Steuerkreuz, A, B. `[net] role` entfällt, `host=` merkt den letzten Host.
- Sockets werden beim Entladen geschlossen (nach einem Neuladen war Port 27315 belegt, T41); ist der Port belegt, nimmt
  der Host den nächsten freien (bis +9) und zeigt ihn.

## 0.2.0 · M2: echtes Netz (2026-12-12)

- **F4** (F8 gehört World Smith): Co-op über UDP. `[net] port=27315`, `delay=120`. Handshake mit Protokollversion,
  Keep-alive alle 2 s, nach 5 s Stille verloren und automatisch neu verbunden, Bye beim Verlassen. Nur der eine
  Partner wird gehört. Die Puppe ist die Figur, die der Partner spielt (beide dürfen Lucia sein).
- `core/link.h` (Verbindung, ohne Socket, offline getestet) und `core/udp.h` (Winsock, nicht blockierend, im Fiber).
- `fakepeer.exe`: ein zweiter Spieler ohne zweiten PC. Spiegelt dich 4 m rechts neben dir zurück (`echo`) oder spielt
  eine Aufnahme (`play datei.lzlg`), über echtes UDP.
- coretest: Handshake, Keep-alive, Timeout, Neuverbindung, Bye, fremde Absender, falsches Protokoll, echte Sockets.

## 0.1.14 · aus dem Testabend (2026-12-12)

- Vor dem Einsteigen verliert die eigene Puppe ihren Gehbefehl (der „egal wie“-Befehl fährt sonst womöglich selbst);
  Motor an; die Drehgeschwindigkeit des Geist-Autos wird nach dem Setzen der Rotation genullt. Das Auto wackelte
  ständig (T36).

## 0.1.13 · aus dem Testabend (2026-12-12)

- LuzLinks eigene Puppe bekommt alle 0,4 s `TASK_GO_TO_COORD_ANY_MEANS` zu einem Punkt eine halbe Sekunde voraus,
  Tempo nach der Gangart; angekommen `TASK_STAND_STILL`. Ohne Auftrag stand sie nur und sprang hinterher (T33; T34
  zeigte, dass der Auftrag sie laufen lässt). Der Jason des Spiels braucht das nicht (er hat den des Begleiters).

## 0.1.12 · aus dem Testabend (2026-12-12)

- Eine gespawnte Hauptfigur wird sichtbar geschaltet (`SET_ENTITY_VISIBLE`, Alpha 255): Sie kam versteckt hoch, ist aber
  vollständig angezogen (T32). Damit hat LuzLink immer eine sichtbare Puppe.
- Ist die Hauptfigur des Spiels geparkt (unsichtbare Hülle), nimmt LuzLink eine eigene statt der Hülle.

## 0.1.11 · aus dem Testabend (2026-12-12)

- Zu Fuß blickt die Puppe in deine Richtung, um höchstens 50° zum Nachziehen hin gedreht; ganz in Gehrichtung nur, wenn
  du stehst und sie aufholt (ab 1,2 m/s). Sie drehte sich sonst noch manchmal um (T22).
- Das Geist-Auto hält in 7 m Abstand an, wo es ist, statt seitlich um dich herumzurutschen (T10e).

## 0.1.10 · aus dem Testabend (2026-12-12)

- `[ghost] wake=1` (aus als Standard): Eine geparkte Hauptfigur wird vor der Übernahme wie beim Laden des Spiels in
  die Welt geholt (Tagesplan 0, Hülle ausräumen, spawnen; T26). Wirkt nur, wenn die Story sie in der Welt haben will
  (T27, T28), und ändert ihren Tagesplan, darum aus.

## 0.1.9 · aus dem Testabend (2026-12-12)

- Eine unsichtbare zweite Hauptfigur zählt als geparkt, auch wenn sie neben dir steht (nach einem Neuladen der Plugins
  blieb die Hülle dort stehen); bei F9 aus geht sie in den Parkplatz zurück.

## 0.1.8 · aus dem Testabend (2026-12-12)

- Der übernommene geparkte Jason wird jeden Frame wieder sichtbar gemacht und bekommt Kollision, wenn das Spiel sie ihm
  nimmt (T18b: einmal reichte nicht; Log „visible 0, collision off“). Nach 1,5 s schreibt das Log, was daraus wurde.

## 0.1.7 · aus dem Testabend (2026-12-12)

- Der geparkte Jason (außerhalb der Welt) wird bei der Übernahme sichtbar gemacht, gelöst und bekommt Kollision; bei F9
  aus wird alles wie vorher (versteckt, festgehalten). Übernommen wurde er, aber er erschien nicht (T18).
- Das Log nennt bei der Übernahme, wie das Spiel ihn hatte (geparkt oder neben dir, sichtbar, Alpha, Kollision).

## 0.1.6 · aus dem Testabend (2026-12-12)

- Die Puppe blickt, wohin sie geht, und dreht sich höchstens 8 rad/s: Das Nachziehen lenkt sie auf deine Spur zurück,
  statt sie seitlich zu schieben. Der Nullpunkt der Blickrichtung wird aus deinem eigenen Laufen gelernt.
- Steht sie, wo sie soll, wird sie nicht mehr geschoben (wirkte im Stehen komisch).
- Springst oder kletterst du, tut die Puppe es an derselben Stelle (`TASK_JUMP`, `TASK_CLIMB`); dabei, beim Liegen
  und Aufstehen wird sie nicht geschoben. Neuer Bewegungszustand `Climb` (hinten angefügt, alte Aufnahmen bleiben
  lesbar).
- Aussteigen mit Animation (`TASK_LEAVE_VEHICLE`), nach 3 s notfalls sofort.
- Geist-Auto dreht sich höchstens 20° pro Frame und Achse (drehte sich einmal kurz um).

## 0.1.5 · aus dem Testabend (2026-12-12)

- Liegst du (Ragdoll, tot), wartet die Puppe stehend, statt mitzufallen: Sie ging dabei kurz in eine komische Pose
  (T16).
- Liegt sie weiter zurück, rennt sie nach (Nachziehen bis 8 m/s, je weiter, desto stärker); ein Sprung erst ab 12 m
  statt 5 m (T16: teleportierte sich noch).

## 0.1.4 · aus dem Testabend (2026-12-12)

- Geist-Auto in P2 über seine Geschwindigkeit gefahren (plus Nachziehen bis 6 m/s), versetzt nur ab 8 m Abstand;
  Handbremse jeden Frame aus: Es wurde jeden Frame versetzt, die Reifen drehten sich nicht, es rutschte (T10c).
- Der Geist hält Abstand zu dir (2,5 m zu Fuß, 7 m im Auto) und wartet dort, statt in dich zu fahren. Nur der Geist:
  ein echter Mitspieler bekommt keinen Abstand.

## 0.1.3 · aus dem Testabend (2026-12-12)

- Geist-Auto und Teleports über `SET_ENTITY_COORDS_NO_OFFSET`, plus ein gelernter Höhenausgleich: Das Auto schwebte
  0,9 m über dem Boden (T10).
- Gangart fließend aus dem Tempo statt aus vier Schaltern, über ~0,2 s geglättet; Nachziehen höchstens 3 m/s, ein
  Sprung erst ab 5 m: Ruckeln und kleine Teleports beim Wechsel Gehen/Rennen (T09b).
- Die Puppe fällt nur, wenn du fällst; liegt sie oder steht auf, wird sie nicht geschoben (rutschte am Boden).
- F9 aus: Jason bleibt, wo die Puppe stand, und folgt dir wieder wie im Spiel. Nur wer geparkt war (außerhalb der
  Welt), geht dorthin zurück.

## 0.1.2 · nach dem ersten Testabend (2026-12-12)

- Headings sind Radiant (T05), nicht Grad: Puppe und Spawn rechnen jetzt im Maß des Spiels.
- Die Puppe ist der Jason (bzw. die Lucia) des Spiels selbst, wenn das Spiel ihn gerade hat (`VI_GET_SECONDARY_PLAYER_PED`):
  Ein gespawnter Hauptcharakter zeigt nur sein Namensschild, keinen Körper (T07). Er wird nie gelöscht und steht nach
  F9 wieder, wo er war. `[ghost] puppet=0` spawnt wie bisher.
- Statusfeld: Abweichung getrennt nach waagrecht und Höhe (für T08); die Puppe heißt Jason oder Lucia (T01).

## 0.1.1 · nicht im Spiel getestet

- Das Geist-Auto fährt durch dein Auto hindurch statt hinein (keine Kollision mit deinem Fahrzeug, nicht nur mit dir).
- Autowechsel: Die Puppe steigt erst aus, dann geht das alte Geist-Auto; ist die Puppe trotzdem weg, kommt sie nach
  2 s wieder.
- H2: Puppe und Geist-Auto meldet LuzLink bei LuzHook an (`entityTrack`); beim Neuladen (Einfg) löscht LuzHook sie.
  Braucht den LuzHook vom 2026-12-12 abends.

## 0.1.0 · nicht im Spiel getestet

Der Anfang: Konzept, Forschung und der Geist (M1).

- **luzlink-core**: Spieler- und Fahrzeugzustand, Wire-Format (38 bzw. 39 Bytes, quantisiert, jede Lesung geprüft),
  Puffer mit Hermite-Interpolation und kurzer Extrapolation, Playout mit Uhr-Schätzung, simulierte Leitung (Lag,
  Jitter, Verlust), Aufnahmen (`.lzlg`). `coretest`: 56 Prüfungen, darunter Kreis und Zickzack über LAN, DSL und
  „poor".
- **LuzLink.asi**: der Geist. Deine Bewegung über die simulierte Leitung auf einer Puppe der anderen Hauptfigur;
  Puppen-Modi P1 (teleport) und P2 (velocity + Gangart); Fahrzeuge; Aufnahme und Wiedergabe; Statusfeld und
  Namensschild im LuzHook-Overlay; Manifest für Luz.
- **Forschung** (offline): Die NETWORK-Natives sind Stubs, es gibt nur Spieler 0; `DELETE_ENTITY` nimmt einen Zeiger
  und löscht nur Entities des eigenen Skripts; die zweite Hauptfigur gehört zum PERSCHAR-System.
