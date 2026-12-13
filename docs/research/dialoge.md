# Offline-Engine-Prüfung: Dialoge, Anrufe, Fern-Missions-Entities & Speichern (S8.3, S8.5, S8.6, S8.10)

Geprüft offline gegen `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036`) per `python -I ..\luzhook\tools\native_handler.py <hash> --depth 1`.

---

## 1. Verifizierte sichere S8.6-Dialog-, Sprach- & Handy-Natives (0 `[0x0AAD44E0]`-Leak-Risiko)

| Native | Hash | Handler | Signatur / Zellen | Disassembly-Befund |
|---|---|---|---|---|
| `AUDIO::_IS_ANY_CONVERSATION_PLAYING` | `0x6BB86CE0A5ECA795` | `0x04BF5460` | `(BOOL onlyCurrentScript) -> bool` (1 Zelle) | Fragt bei `FALSE` den globalen Audio-Conversation-Manager `[0xAB739C0]` über `0x4C078E0` ab. **Sicher.** |
| `AUDIO::IS_ANY_SPEECH_PLAYING` | `0xA05C61368D6F8DCA` | `0x04BF5580` | `(Entity ped) -> bool` (2 Zellen) | 128-Bit-`Entity`, vollständige NULL-Checks in `0x526E340` und `0x21467B0` (`test rcx, rcx` + `test rax, rax`). **Sicher.** |
| `AUDIO::IS_SCRIPTED_SPEECH_PLAYING` | `0x338F7B0B33655E72` | `0x04BF6A30` | `(Entity ped) -> bool` (2 Zellen) | 128-Bit-`Entity`, vollständige NULL-Checks in `0x526E340` und `0x21463D0`. Unterscheidet geskriptete Story-Dialoge von Ambient-Sprache. **Sicher.** |
| `AUDIO::_IS_PED_IN_ANY_CONVERSATION` | `0xEE263907AB4E780E` | `0x04BF5E10` | `(Entity ped, BOOL flag) -> bool` (3 Zellen) | 128-Bit-`Entity` + `BOOL`, NULL-geschützt in `0x526E340`, fragt `[0xAB739C0]` ab. **Sicher.** |
| `AUDIO::_GET_LAST_PLAYED_SPEECH_FOR_PED` | `0x897996699400483D` | Bereits in `game.cpp` (`lastSpeech`) | `(Entity ped) -> uint32` (2 Zellen) | Liefert den 32-Bit-Speech-Context-Hash der zuletzt gesprochenen Zeile für optionalen Speech-Replay-Versuch. **Sicher.** |
| `AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE` | `0xD72BDB9D71FB0122` | Bereits in `game.cpp` (`speak`) | `(Entity ped, Any params) -> bool` | Bereits in `plugin/game.cpp::speak()` für S2.8 verifiziert; wird bei `[story] dialogue_speech=1` optional auf der Partner-Puppe versucht, während das `luzui`-Untertitel-Overlay in jedem Fall lesbaren Text garantiert. **Sicher.** |
| `MOBILE::_GET_PLAYER_MOBILE_PHONE_MODE` | `0xEE08AEB317290C94` | `0x04C13B90` | `(Entity ped) -> int` (2 Zellen) | 128-Bit-`Entity`, vollständige NULL-Checks an jedem Hop (`0x526E340` → `0x4DA28F0` → `0x5245A70` → `test rax, rax` → `[rax+0x90]`). Erkennt aktiven Handy-Modus / Anruf. **Sicher.** |

---

## 2. Verifizierte S8.10-Speicher-Erkennung

| Native | Hash | Handler | Signatur / Zellen | Disassembly-Befund |
|---|---|---|---|---|
| `MISC::_IS_AUTO_SAVE_PENDING` | `0xCAF5A18E7A234107` | `0x0445F840` | `() -> bool` (0 Zellen) | Prüft in `0x4482E20` direkt `cmp dword ptr [0x9DF77C4], 7` (ohne Pointer-Dereferenzierung), bereits in `plugin/body.cpp` bewährt. Erkennt die fallende Kante eines abgeschlossenen Host-Saves (`pending: true -> false`), um dem Gast einen `SaveCheckpoint` zum synchronen Sichern von `profile-<rolle>.json` zu senden. **Sicher.** |

---

## 3. S8.3 & S8.5 Engine-Bezug

- **S8.3 (Fern-Missions-Entities `> 150 m`):** Baut auf `ENTITY::IS_ENTITY_A_MISSION_ENTITY` (`0xB24B442EEC7E6F09`, verifiziert) und `SharedWorld` (`kDescMission`) auf. Während einer aktiven Host-Mission (`mission_.active()`) erweitert `SharedWorld` die Host-Adoptions-Reichweite für Missions-Peds/-Fahrzeuge auf bis zu `250 m` (statt `60/80 m`), schützt `kDescMission`-Entities vor Ambient-Eviction und pre-streamt Kollision bei Annäherung des Gasts.
- **S8.5 (Story-Figurenwechsel):** Baut auf den in [research/story.md](story.md) verifizierten Natives `IS_PLAYER_SWITCH_IN_PROGRESS` (`0xAD6886E212DF34E0`) und `DISABLE_CONTROL_ACTION` (`0xF863094301664992`, `INPUT_CHARACTER_WHEEL = 0x972F8D1E`) auf und ergänzt eine umschaltbare Rollen-Strategie (`[story] switch_mode=restore|swap`) sowie vollständige F4-UI- und Manifest-Anbindung.
