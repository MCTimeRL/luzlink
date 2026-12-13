# Offline-Engine-Prüfung: S8.1*, S8.4*, S8.7, S8.8 & S8.9 (Story-Koop)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036` unter VODKA).
Alle verwendeten Natives wurden vorab offline mit `python -I ..\luzhook\tools\native_handler.py <hash> --depth 1` geprüft und gegen [richtlinien.md](../richtlinien.md) §4 (Blacklist & `[0x0AAD44E0]`-Spinlock-Gesetz), [blips.md](blips.md), [story.md](story.md) und [mission.md](mission.md) abgeglichen.

---

## 1. S8.1* Spielstand-Schutz (`H10`) & Aktivierung (`F9`)

| Native | Hash | Handler → Callee | Disassembly-Befund |
|---|---|---|---|
| `MISC::_IS_AUTO_SAVE_PENDING` | `0xCAF5A18E7A234107` | `0x0445F840` → `0x04482E20` | Prüft `dword ptr [gameBase + 0x9DF77C4] == 7` (sonst `0x28bc8a0`). **100 % null-sicher** (reine Status-Abfrage). |
| `SCRIPT::_SAVEGAME_IS_LOAD_PENDING` | `0x91C7DC428878E14F` | `0x04461D70` → `0x0447F5D0` | Liest **`byte ptr [gameBase + 0x9DF77C0]`**. **100 % null-sicher.** |
| `MISC::_REQUEST_AUTO_SAVE` | `0x84760FFBBA83E5AF` | `0x04460FB0` → `0x04481C60` | Prüft **`byte ptr [gameBase + 0x9DF77C0] == 0`**; ist das Byte ungleich `0`, kehrt der Handler sofort mit `false` zurück (ohne `0x28bb740` aufzurufen). |
| `MISC::_QUEUE_SAVEGAME_OPERATION` | `0x25B9A814D864F969` | `0x03E8EB30` → `0x03E9A200` | Akzeptiert nur `op <= 1` (`cmp ecx, 1; jbe 0x28bb810`), kein frei parametrierbarer Slot-Live-Load. |
| `MISC::_SLOT_HAS_VALID_SAVEGAME` | `0xAF10CDDE830690ED` | `0x03E92500` → `0x03E95000` | Akzeptiert nur `slot <= 1` (`cmp ecx, 1; jbe 0x28bb8d0`). |

### Architektur-Folgerung für `H10` & `F9`
1. **Kein blindes Engine-Byte-Überschreiben:** `[gameBase + 0x9DF77C0]` steuert auch `_SAVEGAME_IS_LOAD_PENDING`; unbestätigtes Dauer-Setzen im Speicher könnte reguläre Lade-/Skript-Übergänge blockieren.
2. **Absturzsicherer Zwei-Schichten-Schutz (`H10`):**
   - Bei Gast-Beitritt sichert LuzLink den Save-Ordner per `savesBackup("before-luzlink-story")`.
   - Zusätzlich setzt `StoryCoopController` die lokalen SARC-Slot-Dateien unter `getSavesPath()` temporär auf **`FILE_ATTRIBUTE_READONLY`** und protokolliert die gesperrten Pfade + Backup-Namen atomar in `mods\Luz\LuzLink\story-save-guard.ini`. Selbst wenn GTA VI ein Autosave auf Platte schreiben will, blockiert das Betriebssystem den Schreibzugriff; bei `Leave`, `Einfg`-Hot-Reload oder beim nächsten Start nach einem Crash räumt die Sentinel-Datei alle `READONLY`-Flags sauber wieder auf.
3. **Kontrolliertes Staging (`F9`):** Da `1.0.2.1` kein verifiziertes, absturzfreies In-Place-Live-Load-Native für fremde SARC-Container bereitstellt, stellt LuzLink den SHA-256-geprüften `StorySession::guestSlot()` kontrolliert als Staging-Paket (`mods\Luz\LuzLink\staged-host-story.bin` + Metadaten) bereit und meldet `liveLoadCapable = false, stagedReady = true` über `StoryDigest` (Sub-Op `24`).

---

## 2. S8.4* Begleiter-Steuerung & Cutscene-Freigabe (`F11`)

| Native | Hash | Handler → Callee | Disassembly-Befund |
|---|---|---|---|
| `ANIMSCENE::_IS_CUTSCENE_PLAYING` | `0x5729033625EDA6F2` | `0x04BF56C0` → `0x01D7B350` | Prüft `0x1d7b380`, null-sicher, bereits in `body.cpp` & `mission.cpp` bewährt. |
| `ANIMSCENE::IS_ENTITY_PLAYING_ANIM_SCENE` | `0x44F20B4EC549384F` | `0x03C0E450` → `0x0162C1A0` | Volle 16-Byte-`Entity`-Zelle (`vmovups xmm0`), prüft `test rax, rax` vor Zugriff. **Null-sicher.** |
| `TASK::GET_SCRIPT_TASK_STATUS` | `0x79CD772A880E4147` | `0x044BF470` → `0x044F5070` | Volle 16-Byte-`Entity`, prüft `test rdx, rdx`. **Null-sicher.** |

- **Umsetzung:** Während lokaler oder vom Host gemeldeter Cutscenes (`S8.7`) gibt `StoryCoopController::shouldReleasePuppet()` die Puppen-Steuerung sofort frei und wartet nach Ende **`500 ms` Ruhe**, bevor die Puppe wieder übernommen wird. Außerhalb von Cutscenes liest der Host `VI_GET_SECONDARY_PLAYER_PED` mit `2 Hz` (Position, Fahrzeug, Kampf, Entfernung) und sendet `CompanionHint` (Sub-Op `23`) + Live-Koordinate in `Msg::StorySync = 16`.

---

## 3. S8.7 Zwischensequenzen (`fwAnimScene`-Lockstep + Kino-Blende)

| Native | Hash | Handler → Callee | Disassembly-Befund |
|---|---|---|---|
| `ANIMSCENE::_IS_ANIM_SCENE_REGISTERED` | `0x900CAA52D9109732` | `0x04BF52F0` → `0x04C07980` | Prüft `0x1d7b380` → `0x3158f80`. **Null-sicher.** |
| `ANIMSCENE::CREATE_ANIM_SCENE` | `0x6E60C14FB1196778` | `0x04BF3120` → `0x04C0D080` | `(int sceneHash, Any flags, int playbackListHash, BOOL p3, BOOL p4) -> Any`. Nur aufrufen, wenn `_IS_ANIM_SCENE_REGISTERED(sceneHash) == TRUE`! |
| `TASK::_GET_ANIM_SCENE_STATE` | `0x61728345F34C2E6E` | `0x04BF4C90` → `0x04C07C40` | Schlägt Handle über `[0xAB739C0]` nach (`0x2AA6C00`), prüft `test rax, rax; je 0x4C07C64` → liest `[rax+0x19C]`. **Null-sicher.** |
| `CAM::_INITIATE_SCREEN_FADE_OUT` | `0xF9D89F596FC8A650` | `0x03CD38F0` → `0x03CE15F0` | 8 Args `(fadeId, durationMs, r, g, b, flagA, flagB, fadeType)` (`vi-natives`). |
| `CAM::_REVOKE_SCREEN_FADE_OUT` | `0x4CEEDCC24AA10604` | `0x03CD6350` → `0x03CDEE60` | 3 Args `(fadeId, durationMs, flag)` (`vi-natives`). |
| `CAM::IS_SCREEN_FADED_OUT` / `IS_SCREEN_FADED_IN` | `0x20D007B80AB8D37F` / `0x0430B50DC8065BD9` | `0x03CD4910` / `0x03CD48C0` | Corroborated, 0 Args, null-sicher. |

- **Fallback-Strategie:** Nur bei positivem `_IS_ANIM_SCENE_REGISTERED(sceneHash)` wird der native `ANIMSCENE`-Start versucht; bei allen anderen/unbenannten Story-Cutscenes greift sofort der absturzsichere **Kino-Blenden-Fallback (Weg b)** mit `_INITIATE_SCREEN_FADE_OUT` (eindeutige ID `0x4C5A4353`) + `luzui`-Kino-Banner und garantierter `_REVOKE_SCREEN_FADE_OUT`-Freigabe bei Ende, Leave oder `Einfg`.

---

## 4. S8.8 Missionsziele & S8.9 Zuschau-Kamera

| Native | Hash | Handler → Callee | Disassembly-Befund |
|---|---|---|---|
| `MAP::BLIP_ADD_FOR_COORDS` | `0x09692FFDAAB262AC` | `0x044BBFE0` → `0x044F8F20` | Bewährt (`comms.cpp`), Style `0x1857A152` (`blip_style_objective`). |
| `HUD::_BLIP_OVERRIDE_COLOUR` | `0xB8122E322D15FD34` | `0x044BC410` → `0x044F8A80` | Farbe `COLOR_OBJECTIVE = 0x0490DEB3` (Gelb). |
| `HUD::REMOVE_BLIP` | `0xB8555AB50D3C3625` | `0x044C2080` → `0x05E53300` | Zeiger-ABI: **immer `alignas(16) uint64_t cell`** übergeben! |
| `HUD::GET_BLIP_FROM_ENTITY` / `GET_BLIP_COORDS` | `0x4292902F92D3BE57` / `0x684259FCDFE3CE68` | Verifiziert | Null-sicher; Host liest bis zu 4 Missions-Entity-/Wegpunkt-Ziele aus. |
| `CAM::GET_GAMEPLAY_CAM_COORD` | `0xF467A691A6ACDFDF` | `0x03CD1E40` → `0x05DAD6B0` | Liest Kamera-Singleton `0x5073C10` (`+0x1B0`), corroborated. |
| `CAM::GET_GAMEPLAY_CAM_ROT` | `0xA7D6A859FDAD2D4A` | `0x03CD1FC0` → `0x03CE1FF0` | Liest Euler-Rotation (**Radiant**, Order `2`!) aus `0x5073C10`, corroborated. |
| `CAM::GET_GAMEPLAY_CAM_FOV` | `0x311391AF095691A5` | `0x03CD1EA0` → `0x03CE2080` | Liest `float [rax+0x1D0]` aus `0x5073C10`, corroborated. |
| `CAM::CREATE_CAMERA_WITH_PARAMS` / `SET_CAM_COORD` / `SET_CAM_ROT` / `SET_CAM_FOV` / `SET_CAM_ACTIVE` / `DESTROY_CAM` / `RENDER_SCRIPT_CAMS` | `0xD81D29F467466460` … `0x1B6BD1B0CCD7EE98` | Alle corroborated (`0x03CD*`), live in `skycam.cpp` bewährt! | **Winkel-Gesetz:** `CREATE_CAMERA_WITH_PARAMS` und `SET_CAM_ROT` erwarten **Radiant** (`skycam.cpp:56`)! |
