# GTA VI `1.0.2.1` Engine- & ABI-Befunde: S5.5 Nahkampf & S5.6 Treffer/Schaden

Verifiziert per Disassembly (`python -I ..\luzhook\tools\native_handler.py`) gegen `game_scarlett_master.exe` (Build `1794606036`, VODKA) am 2026-12-13.

---

## 1. Verifizierte Natives (ABI, Zellenanzahl & Handler-RVAs)

| Native | Hash | Handler-RVA | Callee | Zellen / ABI | Befund / Besonderheiten |
|---|---|---|---|---|---|
| `PED::APPLY_DAMAGE_TO_PED` | `0x29C0E72B968EA831` | `0x04BD88B0` | `0x04BE15B0` | **8** (`Entity victim, int dmg, int mode, Entity attacker, BOOL, Hash weapon`) | Corroborated (**6 Argumente** in GTA VI statt 3 in GTA V!); `edx` = `dmg` (`vcvtsi2ss`), `r9` = 16-Byte-`attacker` (`Entity{}` erlaubt), `p5` = `weaponHash` |
| `ENTITY::SET_ENTITY_HEALTH` | `0x742054EA53D89812` | `0x03C13BE0` | `0x03C273D0` | 7 (`Entity, int hp, Entity instigator, BOOL, BOOL`) | Verified-medium; setzt exakte HP (inkl. `0` für garantierte Todes-Ausführung) |
| `ENTITY::HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY` | `0xEEBC537984918413` | *(in S2.7 aktiv)* | — | 6 (`Entity victim, Entity damager, BOOL, BOOL -> BOOL`) | In `Puppet::pollHit` produktiv verifiziert |
| `ENTITY::_GET_LAST_DAMAGE_DEALT_BY_ENTITY` | `0xB5D4E8F5...` *(Alias in `natives.h`)* | *(in S2.7 aktiv)* | — | (`Entity victim, Entity damager, Any outWeaponHash -> float`) | Liefert Rohschaden + schreibt `uint32_t weaponHash` in `alignas(16)`-Puffer |
| `PED::GET_PED_LAST_DAMAGE_BONE` | `0x42615B6328A69F09` | *(in S2.7 aktiv)* | — | (`Entity victim, Any outBone -> BOOL`) | Schreibt `int32_t boneId` in `alignas(16)`-Puffer |
| `PED::IS_PED_IN_MELEE_COMBAT` | `0xE152AEA6B1DF64D3` | `0x04BD0AF0` | `0x02144CD0` | 2 (`Entity -> BOOL`) | Corroborated; aktiv während Nahkampf-Haltung/Schlagabtausch |
| `PED::GET_MELEE_TARGET_FOR_PED` | `0xED6802C6E75C1611` | `0x04BCB5B0` | `0x04BEB080` | 2 (`Entity -> Entity`) | Corroborated; liefert das anvisierte 16-Byte-Nahkampfziel |
| `PED::IS_PED_PERFORMING_MELEE_ACTION` | `0x0667F0282335E6E2` | `0x04BD1300` | `0x04BE73C0` | **4** (`Entity, int mask, Hash actionHash -> BOOL`) | Corroborated; **Wildcard-Fund (`0x04BE741E`)**: `mask = -1, actionHash = 0` liefert `TRUE` für jede laufende `CTaskMeleeActionResult`-Aktion (Schlag, Tritt, Takedown) |
| `PED::IS_PED_BEING_STEALTH_KILLED` | `0x2163A20D79C4DC10` | `0x04BCFD40` | `0x04BE8030` | 2 (`Entity -> BOOL`) | Corroborated; erkennt Stealth-Takedown am Opfer |
| `ENTITY::APPLY_FORCE_TO_ENTITY` | `0xCCC0F63B0EA170A2` | `0x03C05850` | — | **13** (`Entity, int forceType, Vector3 force, Vector3 offset, int boneIdx, BOOL, BOOL, BOOL, BOOL, BOOL`) | Corroborated; sicherer physikalischer Impuls für Nahkampf-Schubs & Todes-Ragdoll (da GTA-V-`SET_PED_TO_RAGDOLL` in `1.0.2.1` **nicht existiert**) |
| `WEAPON::GET_WEAPONTYPE_GROUP` | `0xAE6600DA1235EB35` | `0x04A87C60` | `0x0213C320` | 1 (`Hash -> Hash`) | Corroborated; unterscheidet Nahkampf-/Schusswaffen-Gruppen |

---

## 2. Kritische GTA-VI-`1.0.2.1`-Befunde für S5.5 & S5.6

1. **Kein GTA-V-`SET_PED_TO_RAGDOLL`:** Statt eines nicht vorhandenen Ragdoll-Setters nutzt LuzLink `PED::SET_PED_CAN_RAGDOLL(ped, TRUE)` in Verbindung mit `ENTITY::APPLY_FORCE_TO_ENTITY(ped, 1, toGame(impulse), Vector3{}, 0, FALSE, FALSE, TRUE, FALSE, TRUE)` (corroborated).
2. **`IS_PED_PERFORMING_MELEE_ACTION(ped, -1, 0)`:** Durch Disassembly von `0x04BE73C0` bestätigt: Mit `actionHash == 0` und `mask < 0` (`-1`, getestet per `test cx, cx; js 0x4be74ac`) liefert das Native zuverlässig `TRUE` bei jeder aktiven Schlag-/Tritt-/Takedown-Aktion, ohne projektspezifische interne Action-Hashes raten zu müssen.
3. **6-Zonen-Rüstungsabzug (`S2.7` → `S5.6`):** Beim lokalen Spieler (Friendly Fire `friendly_fire=1`) wird Schaden zuerst von der zum getroffenen Knochen passenden aktiven Rüstungszone (`VI_GET_PED_VITAL` / `VI_SET_PED_VITAL` Slots `0..5`) und danach von `ENTITY::SET_ENTITY_HEALTH` abgezogen; alle ungenutzten `-1`-Zonen bleiben unberührt.
4. **S3.1-Kopien & Treffererkennung:** Fremde S3.1-Peds/-Tiere behalten `SET_ENTITY_INVINCIBLE(TRUE)` + `SET_ENTITY_CAN_BE_DAMAGED(TRUE)` (wie `Puppet::keepInvincible`), damit die lokale Engine Treffer (`HAS_ENTITY_BEEN_DAMAGED_BY_ENTITY`, `_GET_LAST_DAMAGE_DEALT_BY_ENTITY`, `GET_PED_LAST_DAMAGE_BONE`) exakt erkennt, ohne lokal vorab LP abzuziehen — der Besitzer rechnet allein autoritativ.
