# Offline-Engine-Verifikation: S11.2 (`SkyCam`-Filter & Ton) & S11.3 (Sanfte Alpha-/Fade-Übergänge)

Stand: 2026-12-13 · Binary: `game_scarlett_master.exe` (GTA VI `1.0.2.1`, Build `1794606036` unter VODKA) · Tool: `..\luzhook\tools\native_handler.py` + Capstone x64.

---

## 1. Disassembly-Prüfung der `ANIMPOSTFX`-, `ENTITY`-Alpha-, `TIMECYCLE`- und `CAM`-Fade-Natives

Alle für S11.2 und S11.3 in Betracht kommenden Natives wurden vor dem ersten Codezeilen-Einsatz auf Ebene 1 und 2 gegen `game_scarlett_master.exe` geprüft (Blacklist & `[0x0AAD44E0]`-Spinlock-Gesetz in [richtlinien.md](../richtlinien.md) §4):

| Native | Hash | Handler → Innere Funktion | Status | Disassembly-Befund |
|---|---|---|---|---|
| `GRAPHICS::_ANIMPOSTFX_PLAY_TAG` (`_PLAY_ANIMPOSTFX_STACKHASH`) | `0x4750A74C6472A2B3` | `0x03C0FC80` → `0x05DAABF0` → `0x00B2CB00` | **guide · NULL-SICHER** | Übergibt `(uint32_t stackHash, 0x14, 0, xmm3, 0)` an `0xB2CB00`. Ruft `0x2B5650(stackHash)` auf und prüft **`test rax, rax; je 0xB2CDD6`** — unbekannte oder nicht geladene Hashes kehren sauber ohne Fault zurück! |
| `GRAPHICS::_ANIMPOSTFX_STOP_STACKHASH_POSTFX` (`_STOP_ANIMPOSTFX_STACKHASH`) | `0x0A91EC79125A3413` | `0x03C17370` → `0x03C227E0` → `0x00B2C820` | **guide · NULL-SICHER** | Ruft `0x28DFCD0(stackHash, 0x14)` → **`test al, al; je 0xB2CA97`** und prüft aktive Listenlänge (`and edx, 0xFFFFFF; je 0xB2C89C`). 100 % null-sicher. |
| `GRAPHICS::_ANIMPOSTFX_IS_STACKHASH_PLAYING` | `0x651F95D81107C58A` | `0x03C0D5F0` → `0x03C2CD90` → `0x00313300` | **guide · NULL-SICHER** | Prüft `word ptr [0xAB76120] == 0`, ruft `0x28E0010` → **`test rax, rax; je 0x313334`**. |
| `ENTITY::SET_ENTITY_ALPHA` | `0xE2618458F20896D4` | `0x03C12E30` → `0x03C27E70` → `0x03C27EC0` | **corroborated · NULL-SICHER** | Volle 16-Byte-`Entity`-Zelle (`vmovups xmm0`). Doppelter NULL-Check (`test rax, rax` + `test rcx, rcx; je 0x3C27F3B` + `call 0x25F65E0; test al, al; je 0x3C27F3B`). `skin=FALSE` (`r8b=0`) setzt Bit `0x400` für sauberes visuelles Alpha (`0..255`). |
| `ENTITY::GET_ENTITY_ALPHA` | `0xB050D415E44AFE9D` | `0x03C097E0` → `0x03C31120` → `0x03C31160` | **corroborated · NULL-SICHER** | Prüft `test rcx, rcx` (liefert `0xFF` bei NULL) vor Weiterleitung an `0x55AF990`. |
| `ENTITY::RESET_ENTITY_ALPHA` | `0xB88626548BB4610B` | Verifiziert in [presence.md](presence.md) | **corroborated · NULL-SICHER** | Stellt nach Abschluss des Alpha-Einblendens (`255`) das native Voll-Deckungs-Rendering wieder her (wichtig für S9.2-Portal-Tracker). |
| `CAM::_INITIATE_SCREEN_FADE_OUT` | `0xF9D89F596FC8A650` | `0x03CD38F0` → `0x03CE15F0` | **vi-natives · NULL-SICHER** | 8 Args `(fadeId, durationMs, r, g, b, flagA, flagB, fadeType)`. Eigene eindeutige `fadeId = 0x4C5A5452` (`"LZTR"`), kollisionsfrei zu `StoryCoopController` (`0x4C5A4353` `"LZCS"`). |
| `CAM::_REVOKE_SCREEN_FADE_OUT` | `0x4CEEDCC24AA10604` | `0x03CD6350` → `0x03CDEE60` | **vi-natives · NULL-SICHER** | 3 Args `(fadeId, durationMs, flag)`. Garantiert aufgerufen nach Timeout (`<= 2500 ms`), beim Verlassen und bei `Einfg`. |
| `GRAPHICS::SET_TRANSITION_OUT_OF_TIMECYCLE_MODIFIER` / `CLEAR_TIMECYCLE_MODIFIER` | `0xDF26AA2B44938F80` / `0x29CB6E04F1C0B50D` | `0x03C167D0` / `0x03C066F0` | **corroborated · NULL-SICHER** | Bewusst **nicht** im SkyCam-Standardpfad verwendet, um laufende Story-/Wetter-Timecycles nicht zu überschreiben. |

---

## 2. Forschungsfrage `F1` / `FX2`: PostFX- & Sound-Strings im Binary

Eine Volltextsuche in `game_scarlett_master.exe` (`1.0.2.1`) zeigt:
- ASCII-PostFX-Namen (`SwitchHUDIn`, `SwitchShort*` o. ä.) sind im Binary gestrippt und liegen ausschließlich als gehashte Metadaten in den gepackten RPF-Skript-/PostFX-Containerdateien.
- Einziger erhaltener Switch-Audio-Klassenname im Binary ist `audSwitchSound` / `SwitchSound`.

### Architekturentscheidung für maximale Stabilität & Authentizität

1. **S11.2 Switch-Filter (Zwei-Schichten-Design):**
   - **Primär (immer aktiv, `0,00 ms` Skript-Fiber-Last, 60–144 FPS):** `luzui`-D2D1-Vollbild-Überlagerung im Render-Thread (`Card::paint`) mit sanftem Vice-City-Farbfilter (kühles Höhen-Blaugrün oben, warmes Lucia/Jason-Gold beim Abstieg), cineastischer Rand-Vignette und knackigen `180 ms`-Hop-Lichtimpulsen an jedem der 3 Aufstiegs-Hops, beim Schwenk (`Pan`) und an den 3 Abstiegs-Hops.
   - **Optionaler Engine-PostFX-Hook (`FX2`):** Über `[hud] skycam_postfx_hash=<hex|dec>` (Standard `0`) kann jederzeit ein live getractes GTA-VI-PostFX-StackHash direkt an das offline als null-sicher verifizierte `_ANIMPOSTFX_PLAY_TAG` (`0x4750A74C6472A2B3`) übergeben werden, mit garantiertem `_ANIMPOSTFX_STOP_STACKHASH_POSTFX` (`0x0A91EC79125A3413`) bei Flugende, Leave und `Einfg`.
2. **S11.2 Drei-Sprung-Whoosh-Ton ohne Soundbank-Risiko:**
   - Analog zu S10.4 ([comms-ping.md](comms-ping.md) §2) generiert `plugin/presentation.cpp` einmalig beim ersten Abruf leichtgewichtige In-Memory-PCM-WAV-Puffer (`22050 Hz`, 16-bit Mono) für die 3 Aufstiegs-Hops (tiefer Sub-Bass-Impuls + ansteigender Luftzug-Whoosh), den Höhen-Schwenk (`Pan`) und die 3 Abstiegs-Hops (fallender Whoosh + weicher Lande-Impuls) und spielt sie asynchron per `PlaySoundW(..., SND_MEMORY | SND_ASYNC | SND_NODEFAULT)` ab (`< 0,02 ms`, null Spinlock-Kontakt, null Soundbank-Absturzrisiko).
3. **S11.3 Sanfte Alpha-/Fade-Übergänge:**
   - **Puppen-Alpha (`SET_ENTITY_ALPHA` + `RESET_ENTITY_ALPHA`):** Sanftes Einblenden (`0 → 255` in `450 ms`) bei Puppen-Spawn, Rückkehr aus S3.10-Fern-Parken und Kollisions-Entfrieren; sanftes Ausblenden (`255 → 0` in `550 ms`) bei Verbindungsabbruch/Partner-Trennung vor dem Aufräumen. Nach Erreichen von `255` wird stets `RESET_ENTITY_ALPHA` gerufen, damit S9.2-Portal-Tracker und Original-Alpha von geborgten Story-Leads unberührt bleiben.
   - **Bildschirm-Übergänge:** Sanfter smaragdgoldener Wiederbelebungs-Impuls bei S5.8-Revive (keine Schwarzblende mitten im Gefecht!), echte Schwarzblende (`_INITIATE_SCREEN_FADE_OUT` / `_REVOKE_SCREEN_FADE_OUT` mit eigener `fadeId = 0x4C5A5452` + `luzui`-Schleier + harter `2500 ms`-Notfall-Rücknahme) bei S8.8-Checkpoint-Rückholung, und kühle Übergangs-Blende bei Verbindungsabbruch / Körper-Wiederherstellung.
