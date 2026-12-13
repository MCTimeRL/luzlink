# Kampf: Waffe, Schüsse, Zielen, Werfen (S5.1–S5.4)

Stand 2026-12-13. Offline geprüft (`coretest`, `fakepeer --scenario combat`, `tools/test-combat.py`), **im Spiel noch
nicht** ([live-tests.md](live-tests.md#s51s54-waffen-zielen-schüsse-werfen-port-27328-konzept)).
[Engine-Befunde](research/combat.md). Treffer, Schaden, Nahkampf und Niederschlag (S5.5–S5.9) gehören nicht hierher.

## Aufbau

| Teil | Datei | Aufgabe |
|---|---|---|
| Waffenklassen, Schussplan | `core/include/luzlink/weapons.h` | Was ein Waffen-Hash ist; wie viele Kugeln ein Schuss nachspielt |
| Zielhaltung | `core/include/luzlink/aim.h` | Wann die Puppe die Waffe hebt, Armziele, Rückstoß |
| Geschosse | `core/include/luzlink/throwables.h` | Sender- und Empfänger-Automat, Codec |
| Puppe | `plugin/game.cpp` | Schüsse, Ziel-Tasks, Arm-IK |
| Geschosse im Spiel | `plugin/gunplay.cpp` | Eigene Projektile verfolgen, fremde als Attrappe zeigen |

## 1. Waffe in der Hand (S5.1)

`CombatState` (`Msg::Combat = 5`, 24 Byte) trägt Waffe, Flags, Zielpunkt und den Schusszähler; das Format ist
unverändert. Neu ist nur das Flag `kSilenced = 8` (Schalldämpfer). Ältere Stände ignorieren es.

## 2. Schüsse (S5.2)

Die Puppe schießt so oft, wie dein Zähler gestiegen ist, mit Schaden 0.

- Schrot: 8 Körner je Schuss mit etwa 2° Streuung, das erste genau aufs Ziel, ein Knall je Schuss.
- Grenzen je Zustand: höchstens 6 Schüsse und 16 Kugeln, damit ein Paket-Stau keine Salve auslöst.
- Schalldämpfer: kein Knall.
- **Werfer, Wurfwaffen, Nahkampf und Gegenstände schießen keine Kugeln.** Der Kugel-Befehl würde bei Werfern und
  Wurfwaffen ein echtes zweites Projektil erzeugen (Befund §5); sie laufen über S5.4.

## 3. Zielen (S5.3)

`AimController` entscheidet je Skript-Tick:

| Modus | Wann | Wie |
|---|---|---|
| `Off` | weder Ziel-Flag noch Schuss, oder die Waffe kann nicht zielen | normales Verhalten |
| `Walking` | zielt und geht (ab 0,6 m/s, zurück unter 0,3) | `TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD`, dazu Arm-IK, solange `_IS_PED_AIMING` 0 ist |
| `Standing` | zielt im Stand | Drehung zum Ziel, Arm- und Kopf-IK |
| `Vehicle` | zielt auf einem Beifahrersitz | `TASK_VEHICLE_AIM_AT_COORD` alle 600 ms |

Zeiten in Millisekunden statt Frames (17–21 Hz unter VODKA, `OV-03`): Das Ziel-Flag hält 350 ms, ein Schuss 800 ms.
Der Rückstoß hebt die Mündung je Waffenklasse (höchstens 0,25 rad) und klingt mit τ = 0,12 s ab. Schweigt der Partner
1 s, sinkt die Waffe. Den Begleiter, den die Story ausleiht, lässt LuzLink bei seinen eigenen Tasks.

Abschaltbar: `[combat] aim` (ganz) und `arm_ik` (nur die Arme).

## 4. Werfen und Raketen (S5.4)

Das Spiel des Werfers entscheidet allein, wohin das Geschoss fliegt und wann es hochgeht. Der Partner sieht eine
harmlose Attrappe (ohne Kollision, unverwundbar, eingefroren) und die eine Explosion, die der Werfer meldet.

**Sender.** Solange eine Wurf- oder Werferwaffe in der Hand ist (und 4 s danach), fragt das Plugin je Tick
`GET_PROJECTILE_OF_PROJECTILE_TYPE_WITHIN_DISTANCE` (150 m). Ein neues Projektil → `ThrowStart`; dann höchstens alle
200 ms eine Korrektur (16 je Sekunde zusammen), nach 400 ms Stillstand `Rest` (Haftbombe). Verschwindet es, sucht das
Plugin im Umkreis von 8 m eine Explosion: gefunden → `Exploded` plus S3.7-Explosion an dieser Stelle, sonst `Gone`.
Zeigt das Spiel nach einem Schuss 300 ms lang gar kein Projektil, geht ein **geschätzter** Wurf aus Kamerarichtung
und Standardtempo raus (ohne Korrekturen und ohne Explosion).

**Nur eine Explosion.** Solange ein eigenes Geschoss fliegt (und 1,5 s danach), meldet der S3.7-Scanner keine
geratene Explosion „bei der Spielfigur“ (`claimBlasts`), sonst käme sie doppelt und an der falschen Stelle.

**Empfänger.** Die Attrappe nimmt das Modell des Projektils, wenn es ein gültiges Objekt ist, sonst Molotow-Flasche
oder Dose. Zwischen Korrekturen rechnet er die Bahn weiter (höchstens 0,5 s), nach 4 s ohne Nachricht verschwindet
sie, ein geschätzter Wurf nach 2,5 s. Höchstens 8 gleichzeitig. Beim Verlassen und bei `Einfg` sind alle weg.

**Schaden.** Die Explosion beim Partner folgt S3.7: standardmäßig nur sicht- und hörbar
(`[world] explosion_damage=0`). Wer wen trifft, ist Sache von S5.6.

### Protokoll

Reliabel über `Ev::ProjectileExplosion = 18`, in den für S5.4 reservierten Sub-Tags:

| Sub | Inhalt |
|---|---|
| `5` ThrowStart | Id u16, Zeit u32, Waffe u32, Modell u64, Art u8 (Wurf/Rakete), geschätzt u8, Position 3×i32, Tempo 3×i16 |
| `6` Update/Ende | Id u16, Zeit u32, Zustand u8 (Moving/Rest/Exploded/Gone), Position, Tempo |

Zu kurze, zu lange und unsinnige Pakete werden verworfen. `Msg::AimOrMelee = 13` (StateKey 8) wird für S5.3/S5.4
**nicht** gebraucht: `CombatState` genügt. Der Platz bleibt für S5.5/S5.8 frei.

## 5. Einstellungen und Diagnose

`settings\LuzLink.ini`, Abschnitt `[combat]` (auch in F4 und im Manifest):

| Schlüssel | Standard | Wirkung |
|---|---|---|
| `aim` | 1 | Puppe zielt |
| `arm_ik` | 1 | Arme und Kopf per IK zum Ziel |
| `throwables` | 1 | Geschosse senden und zeigen |
| `probe` | 0 | Jedes Geschoss ins `LuzHook.log` |

- **F4 → Diagnose → Kampf (S5.2–S5.4):** Zielmodus, Schüsse, Kugeln, gedämpfte, Würfe gesendet/gezeigt,
  Explosionen, gerade unterwegs.
- `diag-*.txt`: Zeile `Gunplay (S5): …`; Vorfälle `combat (S5.4): …`.
- `netlog-*.csv`: Wurf-Events zählen in `ev_expl_in,ev_expl_out`, Zustände in `cbt`.
- `LuzHook.log`: `combat: puppet aim … -> …`, `combat: your projectile … seen/gone`, `combat: partner throws …`.

## 6. Ungeprüft und bekannte Grenzen

- **Im Spiel offen:** ob die Arm-IK bei den Teilen 3/4 die Arme richtig hebt (Nummern aus GTA V); ob das
  Projektil-Native das eigene Geschoss liefert und ob dessen Referenz und Modell brauchbar sind; welche
  Explosionsart Granate, Molotow und Rakete melden.
- Das Spiel nennt je Abfrage nur **ein** Projektil einer Waffe. Mehrere gleichzeitig (Haftbomben) werden nur
  verfolgt, wenn die Referenzen gültig sind; sonst sieht der Partner eines.
- Geschosse weiter als 150 m werden nicht mehr verfolgt.
- Molotow-Feuer am Boden gehört zu S3.7 (Skript-Feuer), nicht hierher.
- Die Attrappe fliegt ohne Rauchspur.

## 7. Prüfen ohne Spiel

```powershell
python tools\test-combat.py build\s5
```

`fakepeer --scenario combat` läuft in 12-s-Runden: Pistole im Stand (0–2 s), Schrot (2–3), Schalldämpfer (3–4),
Zielen im Gehen (4–5,5), Granate (6–7,5), Rakete (8,5–9,2), geschätzter Wurf (10), Waffe weg (11–12).
