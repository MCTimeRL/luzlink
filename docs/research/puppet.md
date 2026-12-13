# Die Puppe: einen Ped wie einen Spieler aussehen lassen

Stand 2026-12-12. Status: **Plan und erste Umsetzung (LuzLink 0.1, Geist), nichts im Spiel bestätigt.**

## 1. Stufen

| Stufe | Technik | In 0.1 |
|---|---|---|
| **P1 teleport** | jeden Frame `SET_ENTITY_COORDS`, `SET_ENTITY_HEADING`, `SET_ENTITY_VELOCITY` | ja (F10) |
| **P2 velocity** | `SET_ENTITY_VELOCITY` = gesendete Geschwindigkeit + 4/s × Abweichung; Teleport erst ab 3 m; Gangart über `SET_PED_DESIRED_MOVE_BLEND_RATIO` (0/1/2/3), Kopf über `SET_PED_DESIRED_HEADING` + `SET_ENTITY_HEADING` | ja, Standard |
| **P2 task** | `TASK_GO_STRAIGHT_TO_COORD` zu einem Punkt vor dem Ziel, alle ~250 ms neu | nein: Parameter (12 Zellen) unbekannt |
| **P3 motion** | Bewegungszustand der Engine (Move-Network, Gait, Zielwinkel) lesen und auf der Puppe setzen, per Byte-Muster | nein, Forschung |

Fahrzeuge: Die Puppe sitzt per `SET_PED_INTO_VEHICLE` in einem gespawnten Fahrzeug desselben Modells. Das Fahrzeug
wird jeden Frame gesetzt (Position, Rotation Reihenfolge 2, Geschwindigkeit). Steigt der Spieler aus, bleibt das Auto
stehen; steigt er in ein anderes, wird das alte gelöscht.

## 1b. Im Spiel (2026-12-12, LuzLink 0.1.2, mit dem echten Jason)

- **P2 velocity funktioniert:** Die Puppe geht, rennt und sprintet mit den normalen Animationen des Spiels. Gangart
  über `SET_PED_DESIRED_MOVE_BLEND_RATIO` plus Geschwindigkeit reicht; P2 task ist dafür nicht nötig. Manchmal noch
  Aussetzer (noch nicht beschrieben).
- **P1 teleport:** Die Puppe fliegt hinterher, ohne Laufanimation. Bleibt nur als Messmodus.
- **Fahrzeug, jeden Frame versetzt** (0.1.3): Höhe stimmt mit `SET_ENTITY_COORDS_NO_OFFSET`, aber die Reifen drehen
  sich nicht und es rutscht. Seit 0.1.4 fährt es über `SET_ENTITY_VELOCITY` (T10d prüft, ob sich die Reifen dann drehen).

## 2. Was der Geist misst

Das Statusfeld (oben links) zeigt pro Frame:

- **miss**: wie weit die Puppe von dem Punkt entfernt steht, an den sie im Frame davor geschickt wurde. Bei P1 zeigt
  das, ob `SET_ENTITY_COORDS` einen Versatz hat (z. B. Füße statt Mitte: ein konstanter Wert um 1 m). Bei P2 zeigt
  es, wie gut die Geschwindigkeit trägt.
- **interpolated / extrapolated / held**: ob genug Daten da sind (bei „poor" sind Lücken normal).
- **lost**: Pakete, die die simulierte Leitung verworfen hat.

## 3. Was im Spiel zu klären ist

Steht als T01–T10 in [../live-tests.md](../live-tests.md). Die wichtigsten:

1. **Kopf-Richtung in Grad oder Radiant?** `plugins.md` sagt Radiant, die Konsole rechnet `GET_ENTITY_HEADING` als
   Grad (console.cpp, `spawn`). LuzLink nimmt Grad (`kDegPerRad` in `plugin/game.cpp`). Sieht die Puppe in die
   falsche Richtung, ist es umgekehrt.
2. **Läuft die Puppe sichtbar** (Beine bewegen sich) bei P2, oder gleitet sie? Wenn sie gleitet: Die Gangart reicht
   ohne Task nicht, dann muss P2 task erforscht werden (`trace TASK_GO_STRAIGHT_TO_COORD` während einer Mission, in der
   ein NPC irgendwohin läuft, liefert die echten Parameter).
3. **Sitzindex:** Ist der Fahrer `-1` wie in GTA V? (`GET_SEAT_PED_IS_USING me` im Auto)
4. **Fahrzeug-Rotation:** Passt `GET_ENTITY_ROTATION veh 2` zu `SET_ENTITY_ROTATION ... 2`?
5. **Löschen:** Verschwindet die Puppe beim Ausschalten (F9), oder bleibt sie stehen ([netcode.md](netcode.md) §3)?

## 4. Bekannte Schwächen von 0.1

- **Einfg (alle Plugins neu laden) lässt die Puppe stehen.** Beim Entladen darf das Plugin keine Natives rufen.
  Abhilfe: F9 vor Einfg, auf Dauer H2 in LuzHook ([../konzept.md](../konzept.md) §6).
- Kein Springen, Klettern, Schwimmen oder Ragdoll auf der Puppe. Diese Zustände werden gesendet (`Move`), aber nur
  P2 nutzt sie (Ragdoll und Tod: Teleport statt Ziehen).
- Waffen, Zielen und Schießen fehlen ganz (M4).
- Das Namensschild nutzt `GET_SCREEN_COORD_FROM_WORLD_COORD` (corroborated), dessen Ausgabe-Zeiger geraten sind.
  Erscheint kein Schild: `hud.tags=0` und in die Liste.

## 1c. Die eigene Puppe (T32–T36b, 2026-12-12)

- Ein gespawnter Lead ist versteckt (visible aus, Alpha 0), aber angezogen; sichtbar geschaltet ist er ganz da.
- Zu Fuß braucht er einen Bewegungsauftrag: nur geschoben steht er in seiner Steh-Animation. `TASK_GO_TO_COORD_ANY_MEANS`
  alle 0,4 s zu einem Punkt eine halbe Sekunde voraus plus das Schieben von P2: er läuft mit Animation.
- Vor dem Einsteigen den Auftrag löschen (sonst fährt er selbst), Drehgeschwindigkeit des Autos nullen: Fahren „klappt
  super“.
