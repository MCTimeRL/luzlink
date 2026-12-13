# Kampf: Waffen, Zielen, Schüsse (M3)

Stand 2026-12-12, LuzLink 0.3.x, mit dem Fake-Mitspieler getestet (T50–T50d).

## Funktioniert

- **Waffe in der Hand:** `GET_SELECTED_PED_WEAPON` beim Sender (unbewaffnet: 0, `_GET_DEFAULT_UNARMED_WEAPON_HASH` gibt
  0x5595784F), bei der Puppe `giveWeapon` (LuzHook-API) und `SET_CURRENT_PED_WEAPON(ped, w, TRUE, 0, FALSE, FALSE, 0)`.
  Pistole 0x9FCAD864 gegeben und gehalten.
- **Schüsse:** `IS_PED_SHOOTING` ist im Frame eines Schusses wahr, gezählt jeden Frame; die Puppe schießt mit
  `MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS(von, nach, 0, TRUE, waffe, puppe, TRUE, -1, FALSE)`, Schaden 0.
- **Zielen erkennen:** `IS_AIM_CAM_ACTIVE` und `_IS_PED_AIMING(me)` halten, `IS_PLAYER_FREE_AIMING` flackert.
  Kamerarotation `GET_FINAL_RENDERED_CAM_ROT(2)` in Radiant; Richtung (-sin yaw · cos pitch, cos yaw · cos pitch,
  sin pitch) passt zur Blickrichtung.

## Offen: die Puppe zielen lassen

- Die GTA-V-Befehle `TASK_AIM_GUN_AT_COORD`, `TASK_AIM_GUN_AT_ENTITY`, `TASK_AIM_GUN_SCRIPTED`, `TASK_SHOOT_AT_COORD`,
  `SET_PED_SHOOTS_AT_COORD` gibt es in VI nicht (ihre VI-Hashes fehlen in der Tabelle).
- `_SET_PED_FORCE_AIM(ped, TRUE)` + `_SET_GAME_AIM_TARGET_FOR_PED`: `_IS_PED_AIMING` bleibt 0.
- `TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD(ped, nach, ziel, tempo, radius, 0, 0, muster, {})` (Handler bestätigt: 13
  Zellen) zielt **nur unterwegs**: Ziel 1 m entfernt, Tempo 1 → zielt nach 1,5 s, bei Ankunft (2,9 s) nicht mehr. Eigener
  Standpunkt oder Ziel innerhalb des Radius (p4 = 2) → nie. p5 = 1 ging auch nicht.
- Ideen: beim Gehen den Task mit einem Punkt voraus immer neu setzen, sobald `_IS_PED_AIMING` abfällt (0.3.4-Versuch,
  nicht getestet); im Stand `TASK_SHOOT_WITH_WEAPON(ped, struct*)` (RDR3-Form, Struktur unbekannt) erforschen.
