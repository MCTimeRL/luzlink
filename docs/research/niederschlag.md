# LuzLink Engine-Forschung: S5.8 Niederschlag/Wiederbeleben (F6) & S5.10 Nachladen/Waffenrad

Stand: 2026-12-13 · Verifiziert per Disassembly (`python -I ..\luzhook\tools\native_handler.py`) an `game_scarlett_master.exe` (GTA VI `1.0.2.1` Build `1794606036`).

---

## 1. Verifizierte Natives für S5.8 (F6 — Abfangen vor `Wasted`, Bodenpose, Revive & Respawn)

| Native | Hash | Handler | Zellen / ABI | Befund & sichere Verwendung |
|---|---|---|---|---|
| `PED::SET_PED_DIES_WHEN_INJURED` | `0x3AF3ADE13DC2D490` | `0x04BD8AC0` → `0x04BE13E0` | 3 (`Entity, BOOL`) | Geprüfte CPed-Auflösung (`0x526e340`) + ECS-Lookup (`0x4ef6280`) mit NULL-Checks. `FALSE` im Koop verhindert vorzeitigen Verletzungstod; bei Leave/Reload zwingend auf `TRUE` zurückstellen. |
| `PLAYER::SET_PLAYER_CONTROL` | `0xD9EE36D7A7D55161` | `0x04507D60` → `0x04510D70` | 3 (`int player, BOOL on, int flags`) | Persistentes Flag mit NULL-Check (`0x4510d80`). `SET_PLAYER_CONTROL(PLAYER_ID(), FALSE, 256)` sperrt Laufen/Waffen im Niederschlag, lässt aber Kamera-Umschauen frei (`SPC_LEAVE_CAMERA_CONTROL_ON`). Bei Revive/Respawn/Leave/Load immer auf `TRUE, 0` zurücksetzen! |
| `PLAYER::DISABLE_PLAYER_FIRING` | `0x2A060376D68F6D60` | `0x044FE3D0` → `0x0451A430` | 2 (`Any, BOOL`) | Corroborated. Sperrt Waffenschüsse des lokalen Spielers über `[0xab56e38]` mit NULL-Checks. |
| `PLAYER::SET_PLAYER_INVINCIBLE` | `0x7FB384F8DD8F14DF` | `0x04508020` → `0x045109E0` | 2 (`int player, BOOL`) | Persistenter Schutz während Niederschlag (`Downed`) und 2-s-Aufsteh-Schonzeit nach Revive; stets sauber mit `ENTITY::SET_ENTITY_INVINCIBLE` kombiniert und bei Ende/Leave/Reload deaktiviert. |
| `TASK::TASK_COWER` | `0x716F71EAC14E0161` | `0x044C4A80` → `0x044EA840` | 6 (`Entity, int ms, Entity threat, int flags`) | Corroborated (4 Argumente in GTA VI!). Erzeugt eine zuverlässige geduckte Boden-/Schutzhaltung ohne externe Anim-Dictionaries (funktioniert auf lokalem Spieler und Puppe). |
| `ENTITY::FREEZE_ENTITY_POSITION` | `0x294E68AB82610485` | `0x03C08A00` → `0x03C32630` | 3 (`Entity, BOOL`) | Corroborated. Fixiert den Spieler im Niederschlag sauber am Boden ohne Wegdriften. |
| `PED::RESURRECT_PED` | `0x74639FCA8E43717C` | `0x04BD5550` → `0x04BE41A0` | 2 (`Entity`) | Corroborated, vollständige NULL-Guards (`0x526e340` → `0x4e23920` → `0x4eda820`). Sicherer Rettungs-Fallback vor `SkyCam`-Koop-Respawn, falls die Engine dennoch `IS_ENTITY_DEAD` erreichte (z. B. Fahrzeug-Explosion). |

### F6-Erkenntnis (Abfangen vor `Wasted`)
- Bei ~17–21 Hz Skript-Tickrate unter VODKA reicht es nicht, erst bei `hp == 0` einzugreifen, da ein Treffer die LP in einem Render-Frame auf `0` bringen kann.
- Lösung: Im Koop überwacht `DownedController` jeden Tick `hp = GET_ENTITY_HEALTH(me)` und `maxHp = GET_ENTITY_MAX_HEALTH(me, FALSE)`.
  - Fällt `hp <= downThreshold` (Standard: `max(15, maxHp * 10 %)` — bzw. tödlicher S5.6-Partner-Treffer), klemmt LuzLink `SET_ENTITY_HEALTH(me, downThreshold)` **vor** `0`, setzt `SET_ENTITY_INVINCIBLE(TRUE)` + `SET_PLAYER_INVINCIBLE(TRUE)` + `SET_PLAYER_CONTROL(FALSE, 256)` + `TASK_COWER` und tritt in `DownedPhase::Downed` (30 s Bleedout) ein.
  - Schlägt trotzdem ein unvermeidbarer Soforttod zu (z. B. Fahrzeug-Explosion -> `IS_ENTITY_DEAD(me)`), erkennt `DownedController` den Soforttod, wechselt sauber in den Koop-Respawn-Pfad (ohne die Host-Weltuhr zu verstellen) und arbeitet Hand-in-Hand mit `Body::EmergencyUnpark` (S2.1).

---

## 2. Verifizierte Natives für S5.10 (Nachladen, Munition & Waffenrad)

| Native | Hash | Handler | Zellen / ABI | Befund & sichere Verwendung |
|---|---|---|---|---|
| `PED::IS_PED_RELOADING` | `0x739BA6AEDB4EFF39` | `0x04BD1550` → `0x02144A40` | 2 (`Entity -> BOOL`) | Corroborated; bereits in `LocalReader::readCombat` aktiv (`CombatState::kReloading = 4`). |
| `WEAPON::MAKE_PED_RELOAD` | `0x008104EC861E1AEE` | `0x04A8BDA0` → `0x04AA6150` | 2 (`Entity -> BOOL`) | Corroborated! Prüft `CPed` (`0x526e340`), aktive Waffe (`0x51cada0` + `0x52ce3c0`) und startet die Nachlade-Task (`0x50aa7c0`, `edx = -1`) mit vollständigen NULL-Checks. |
| `WEAPON::SET_AMMO_IN_CLIP` | `0x29A34B68232D56CB` | `0x04A8E1C0` → `0x04AA3F50` | 4 (`Entity, Hash, int -> BOOL`) | Corroborated! Vor `MAKE_PED_RELOAD(puppet)` kurzzeitig auf `0` (bei aktiver Reserve-Munition) gesetzt, damit die Engine die Nachlade-Animation zuverlässig auslöst statt sie bei vollem Magazin zu überspringen. |
| `WEAPON::SET_PED_INFINITE_AMMO` | `0x293DE5FCF74F740B` | `0x04A90B70` → `0x04AA08E0` | 4 (`Entity, BOOL, Hash`) | Unendliche Reserve-Munition auf der Partner-Puppe (`weapon`), während das Magazin für `MAKE_PED_RELOAD` normal nachladen kann. |
| `WEAPON::SET_PED_INFINITE_AMMO_CLIP` | `0x494358BE0455E1F9` | `0x04A90C30` → `0x04AA0800` | 3 (`Entity, BOOL`) | Corroborated. Bleibt auf der Puppe `FALSE` (sonst überspringt `MAKE_PED_RELOAD` das Nachladen) — stattdessen reicht `SET_PED_INFINITE_AMMO(ped, TRUE, weapon)` + periodisches `SET_AMMO_IN_CLIP` außerhalb von Reloads. |
| `MISC::SET_TIME_SCALE` | `0xAF7AB7A9697D509F` | `0x03E91720` → `0x03E957B0` | 1 (`float`) | **Wichtiger Engine-Fund:** Schreibt `[0x6dd88f4]` und bildet danach `vminss` über 6 Engine-TimeScale-Slots (`[0x6dd88f0..0x6dd8908]`)! Alleiniges `SET_TIME_SCALE(1.0f)` kann einen langsameren Waffenrad-Slot (`0.25f`) **nicht** überstimmen (`min(1.0, 0.25) = 0.25`). |
| `MISC::_RESET_TIME_SCALE_EFFECTS` | `0xE682DACD61620579` | `0x03E8FAD0` → `0x03E972C0` | 0 (`void`) | Setzt aktive TimeScale-Effekte / Slow-Mo-Holds über das Engine-Subsystem `0x1dc5300` zurück (`_RESET_SPEEDUP_HOLD`). Zusammen mit `SET_TIME_SCALE(1.0f)` die verifizierte Methode für `[combat] no_wheel_slowmo=1` in Koop-Sitzungen. |
