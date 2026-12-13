# Kampf: Waffen, Zielen, Schüsse (M3)

Stand 2026-12-12, LuzLink 0.3.x, mit dem Fake-Mitspieler getestet (T50–T50d).

## 1. Funktioniert

- **Waffe in der Hand:** `GET_SELECTED_PED_WEAPON` beim Sender (unbewaffnet: 0, `_GET_DEFAULT_UNARMED_WEAPON_HASH` gibt
  0x5595784F), bei der Puppe `giveWeapon` (LuzHook-API) und `SET_CURRENT_PED_WEAPON(ped, w, TRUE, 0, FALSE, FALSE, 0)`.
  Pistole 0x9FCAD864 gegeben und gehalten.
- **Schüsse:** `IS_PED_SHOOTING` ist im Frame eines Schusses wahr, gezählt jeden Frame; die Puppe schießt mit
  `MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(von, nach, 0, TRUE, waffe, puppe, TRUE, -1, FALSE)`, Schaden 0.
- **Zielen erkennen:** `IS_AIM_CAM_ACTIVE` und `_IS_PED_AIMING(me)` halten, `IS_PLAYER_FREE_AIMING` flackert.
  Kamerarotation `GET_FINAL_RENDERED_CAM_ROT(2)` in Radiant; Richtung (-sin yaw · cos pitch, cos yaw · cos pitch,
  sin pitch) passt zur Blickrichtung.

## 2. Die Puppe zielen lassen (Stand 0.3.x)

- Die GTA-V-Befehle `TASK_AIM_GUN_AT_COORD`, `TASK_AIM_GUN_AT_ENTITY`, `TASK_AIM_GUN_SCRIPTED`, `TASK_SHOOT_AT_COORD`,
  `SET_PED_SHOOTS_AT_COORD` gibt es in VI nicht (ihre VI-Hashes fehlen in der Tabelle).
- `_SET_PED_FORCE_AIM(ped, TRUE)` + `_SET_GAME_AIM_TARGET_FOR_PED`: `_IS_PED_AIMING` bleibt 0.
- `TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD(ped, nach, ziel, tempo, radius, 0, 0, muster, {})` (Handler bestätigt: 13
  Zellen) zielt **nur unterwegs**: Ziel 1 m entfernt, Tempo 1 → zielt nach 1,5 s, bei Ankunft (2,9 s) nicht mehr. Eigener
  Standpunkt oder Ziel innerhalb des Radius (p4 = 2) → nie. p5 = 1 ging auch nicht.
- Ideen: beim Gehen den Task mit einem Punkt voraus immer neu setzen, sobald `_IS_PED_AIMING` abfällt (0.3.4-Versuch,
  nicht getestet); im Stand `TASK_SHOOT_WITH_WEAPON(ped, struct*)` (RDR3-Form, Struktur unbekannt) erforschen.

## 3. Offline-Prüfung 2026-12-13: Kugeln (S5.2)

`game_scarlett_master.exe` 1.0.2.1, mit `python -I ..\luzhook\tools\native_handler.py`. Im Spiel noch ungeprüft.

- `SHOOT_SINGLE_BULLET_BETWEEN_COORDS` `0x389F90D37989AB34` (Handler `0x3E844A0` → `0x3EB4010` → `0x3EB3A90`):
  `(von, nach, schaden, p3, waffe, schütze, hörbar, tempo, unsichtbar)`. Baut eine temporäre Waffe und ruft
  `CWeapon::Fire` (`0xE0A0A0` → `0xE0A370`), das nach Feuerart verzweigt.

## 4. Gefunden, aber nicht verwendet

- `TASK_SHOOT_WITH_WEAPON` `0xD675188DF7556A17` (`0x44C8CF0` → `0x44DBE60`): nimmt eine Struktur und könnte echte
  Kugeln verschießen.
- `_SET_PED_FORCE_AIM` `0x5B0D5C1759968CEC`: setzt nur Bit 9 bei `weaponManager+0x174`; hebt die Waffe nicht.
- `_GET_PROJECTILE_LAUNCHED_BY_PED` `0x45C31B9F8782A497` (`0x4A857D0` → `0x2568890`): liefert nur im selben Frame
  etwas; bei 17–21 Skript-Ticks je Sekunde unzuverlässig.
- Munition-nach-GUID-Natives: nur „guide“-Vertrauen; Schüsse zählt weiter `IS_PED_SHOOTING`.

## 5. Projektile (S5.4)

- Feuerart 3 (Projektil) in `CWeapon::Fire`: **Der Kugel-Befehl erzeugt bei Werfern und Wurfwaffen ein echtes
  Projektil.** Deshalb schießt die Puppe mit diesen Waffen nie.
- `GET_PROJECTILE_OF_PROJECTILE_TYPE_WITHIN_DISTANCE` `0x9EFA59526A876795` (`0x3E86F10` → `0x3EB0380` →
  `0x2568940`): Zellen `(ped, waffenHash, distanz, outPos*, outEntity*, nurRuhende, nurVomPed)`. `outPos` ist ein
  16-Byte-ausgerichteter `float[4]`, `outEntity` eine 16-Byte-Skriptreferenz. Verlangt Munition mit Feuerart 3,
  durchsucht den Pool `[0x99AAF70]` und liefert höchstens **ein** Projektil.
- `_IS_WEAPON_THROWABLE` `0xED257DEECF183E94` (für Hashes, die nicht in der Liste stehen).
- `EXPLODE_PROJECTILES` `0x2A22DD533106013E` (nicht verwendet: die Attrappe ist kein Projektil).

## 6. Zielen, Arme, Schalldämpfer (S5.3)

- `SET_IK_TARGET` `0x903113263CD8863E` (`0x4BD7220` → `0x4BE2A80`): `(ped, teil, entity, knochen, vec3, flags,
  blendIn, blendOut)`. Teil 1 Kopf, 3/4 Arme (in GTA V: 3 links, 4 rechts). `SET_PED_CAN_ARM_IK`
  `0xEC4B37BE93C4B292`.
- `TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD` `0xC7A4753FEECEA54C` (13 Zellen): zielt nur unterwegs (siehe §2), braucht
  ~1,5 s zum Anheben und wird deshalb nur erneuert, wenn nötig (`aimWalkStale`).
- `TASK_VEHICLE_AIM_AT_COORD` `0x07BB43F0BB83E161`.
- `_IS_PED_AIMING` `0x4A3021953243129D`: liest Bit 0 bei `[Komponente+0xE6A]`.
- `_IS_PED_CURRENT_WEAPON_SILENCED` `0x272EFAD142263DCA` (Namensraum `WEAPON`, „guide“-Vertrauen, Alias
  „HOLSTERED“): liest am Waffenobjekt `+0x11C8` Bit 3. **Im Spiel zu bestätigen.**
