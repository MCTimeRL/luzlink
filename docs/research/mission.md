# Offline-Engine-Prüfung: Mission starten & Gast-Stillhalten (S8.2)

Geprüft offline gegen `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036`) per `python -I ..\luzhook\tools\native_handler.py <hash> --depth 1` sowie gegen `..\luzhook\src\flow.cpp` und `..\luzhook\sdk\inc\natives.h`.

---

## 1. Verifizierte sichere Natives & Engine-Globals (0 `[0x0AAD44E0]`-Leak-Risiko)

| Native / Quelle | Hash / RVA | Handler | Signatur / Zellen | Disassembly-Befund |
|---|---|---|---|---|
| `ANIMSCENE::_IS_CUTSCENE_PLAYING` | `0x5729033625EDA6F2` | `0x04BF56C0` | `() -> bool` (0 Zellen) | Ruft `0x1D7B350` → `0x1D7B380`, gibt `bool` zurück, bereits in `plugin/body.cpp` bewährt. **Sicher.** |
| `MISC::SET_MISSION_FLAG` | `0xA57D0A7C46C570F5` | `0x03E90E40` | `(BOOL toggle) -> void` (1 Zelle) | Schreibt in `0x3E95DD0` exakt **ein globales Byte**: `mov byte ptr [gameBase + 0x98F84A8], cl; ret`. Keine Pointer-Dereferenzierung! **100 % sicher.** |
| Lockfreier Baseline-Read für `SET_MISSION_FLAG` | RVA `0x98F84A8` | Direkt-SEH (`Build 1794606036`) | `uint8_t` | Erlaubt das **lockfreie** Auslesen des exakten Engine-Mission-Flags ohne `[0x0AAD44E0]`-Spinlock — sowohl zur Host-Erkennung als auch zur Baseline-Sicherung beim Gast vor dem Stillhalten. |
| `HUD::_UI_IS_MISSION_HUD_ITEM_VISIBLE` | `0x2500C6A2BC6DF401` | `0x044CC3B0` | `() -> bool` (0 Zellen) | Prüft `qword ptr [0x9E24DE0]`, bei `NULL` sofort `xor eax, eax; ret`. Erkennt aktive Missionsziele / Missions-HUD. **Sicher.** |
| `ENTITY::IS_ENTITY_A_MISSION_ENTITY` | `0xB24B442EEC7E6F09` | `0x03C0D820` | `(Entity e) -> bool` (2 Zellen) | Bereits in `SharedWorld` genutzt (`shared_.info().stats.missionCount` steht ohne Extra-Aufruf bereit). **Sicher.** |
| `SCRIPT::SCRIPT_THREAD_ITERATOR_RESET` | `0x232797B2C6C7D147` | `0x04461FA0` | `() -> void` (0 Zellen) | Setzt Iterator-Index `[0x7BC3520] = 0`. **Sicher.** |
| `SCRIPT::SCRIPT_THREAD_ITERATOR_GET_NEXT_THREAD_ID` | `0x817C8283C31C04E9` | `0x04461F50` | `() -> int` (0 Zellen) | Iteriert `[0x9DF7858]` bis `[0x9DF7860]`, überspringt inaktive Threads (`state 4/5/6`). **Sicher.** |
| `SCRIPT::_GET_HASH_OF_THREAD` | `0xCA4D7C2F8DB34762` | `0x0445E410` | `(int threadId) -> uint32` (1 Zelle) | NULL-geschützt (`0x5E52510` prüft `test rax, rax`), liefert Programm-Hash eines laufenden Skript-Threads. **Sicher.** |
| `LuzHook::flowRun` | `GetProcAddress(LuzHook.dll, "flowRun")` | `..\luzhook\src\flow.cpp:823` | `int(const char*, char*, int)` | Liest aktive Story-Flow-Nodes aus den Skript-Heaps (`scanHeaps`). **Performance-Gesetz:** Niemals pro Frame pollen! Ausschließlich einmalig auf bestätigtem Missionsstart/-ende-Übergang für den 64-Bit-`flowDigest` abfragen. |

---

## 2. Verworfene / irreführende Aliase (nicht verwenden!)

| Native / Alias | Grund für Ablehnung |
|---|---|
| `IS_PLAYER_IN_CUTSCENE` | In `natives.h` lediglich ein `estimate low`-Alias für `_IS_PLAYER_IN_VEHICLE_TASK` — **keine** echte Cutscene-Prüfung! Stattdessen ausschließlich `ANIMSCENE::_IS_CUTSCENE_PLAYING` (`0x5729033625EDA6F2`) nutzen. |
| `SCRIPT::_ENABLE_GAMEMODE_ACTIVE_FLAG` (`0x6674573ADCBC327A`) | Schreibt zwar sicher ein globales Byte (`[0x9DF7850]`), aber Semantik im Story-Modus ist unbestätigt; für Gast-Stillhalten genügt das verifizierte `MISC::SET_MISSION_FLAG` (`[0x98F84A8]`) mit exakter Baseline-Wiederherstellung. |

---

## 3. S8.2-Architektur-Entscheidungen aus den Engine-Befunden

1. **Multi-Signal-Erkennung beim Host (2 Hz, `< 0,05 ms`/Tick) mit Hysterese:**
   - Ein Missionsstart gilt als erkannt, wenn entweder:
     - das globale Mission-Flag (`[0x98F84A8] != 0`) **oder** das Missions-HUD (`_UI_IS_MISSION_HUD_ITEM_VISIBLE()`) **oder** eine aktive Cutscene (`_IS_CUTSCENE_PLAYING()`) zusammen mit Missions-Entities (`SharedWorld::stats().missionCount > 0`) für **`>= 600 ms`** stabil aktiv bleibt (Entprellung verhindert Fehlalarme durch kurze Menü-/Übergangs-Blips).
   - Ein Missionsende gilt erst nach **`>= 1.500 ms`** ohne aktive Signale (verhindert falsches `MissionEnd` während kurzer Übergangs-Fades oder Cutscene-Wechsel!).
   - Ein manueller F4-Trigger (`Start / End test mission`) erlaubt Einzel-PC-Proben auch außerhalb einer Story-Mission.
2. **Gast-Stillhalten (`suppressGuestMissions`) mit garantiertem Restore:**
   - Bei Verbindungsaufbau als Gast liest `MissionController` die Baseline aus `[gameBase + 0x98F84A8]` (SEH-geschützt) und setzt danach `MISC::SET_MISSION_FLAG(TRUE)`, damit GTA VIs Solo-Missions-Launcher und Zufallsereignisse keine konkurrierende Gast-Mission starten.
   - Beim Verlassen (`onLeave`), Verbindungsverlust (`reset`) oder `Einfg`-Hot-Reload wird `MISC::SET_MISSION_FLAG(baseline)` bedingungslos zurückgeschrieben.
3. **Cutscene-Freigabe (S8.4-Hook):**
   - Solange Host `cutsceneActive = true` meldet (oder lokal `_IS_CUTSCENE_PLAYING()` aktiv ist), signalisiert `MissionController::shouldReleasePuppet()` an `Ghost`, die Puppen-Steuerung nicht gegen die RAGE-Choreografie kämpfen zu lassen.
