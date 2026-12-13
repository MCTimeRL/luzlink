# S2.5 Blick und Kopf

**Geparkt (2026-12-13, T92):** Das Spiel bestätigte den Blick (`_IS_PED_LOOKING_AT_COORD` = 1), im Spiel sah es
aber nicht richtig aus. Frei umschauen gibt es in VI außer beim Zielen kaum, und das Zielen der Puppe ist selbst
offen (S5). Darum aus per Standard (`[ghost] look=1` schaltet es an); es kommt mit dem Zielen wieder.

Die Puppe schaut dorthin, wohin ihr Spieler schaut.

## Woher die Richtung kommt

Jeder CombatState trägt `aim`: einen Punkt 50 m entlang der Kamera des Senders (`readCombat`). Er geht mit jedem
Zustand mit (30 Hz), es braucht keine neue Nachricht.

## Wohin der Kopf geht (`core/include/luzlink/look.h`, offline getestet)

- Die Richtung vom Kopf der Puppe zum Kamerapunkt, 10 m weit: so stimmt die Richtung, auch wenn die Kamera hinter
  der Figur steht.
- **Dich ansehen:** Geht die Blicklinie höchstens 1,5 m an deinem Kopf vorbei und bist du näher als 25 m (und vor
  der Kamera), schaut die Puppe genau auf deinen Kopf.
- **Reichweite:** höchstens 100° neben dem Körper. Weiter hinten bleibt der Kopf, wie er ist (der Körper dreht sich
  ohnehin mit der Bewegung).

## Wie (plugin/game.cpp, `Puppet::lookAround`)

VI hat kein `TASK_LOOK_AT_COORD` mehr (nur `TASK_LOOK_AT_ENTITY`). Genommen wird die Kopf-IK:
`SET_IK_TARGET(ped, 1 = Kopf, keine Figur, -1, Punkt, 0, 250 ms ein, 250 ms aus)`, jedes Bild, mit
`SET_PED_CAN_HEAD_IK`. Im Auto bleibt der Kopf dem Spiel. Nach 2 s fragt LuzLink einmal `_IS_PED_LOOKING_AT_COORD`
und schreibt die Antwort ins Log (bis zu sechsmal): so sieht man im Log, ob es wirkt.

## Offen

- Greift `SET_IK_TARGET` in VI nicht, ist der Ersatz `TASK_LOOK_AT_ENTITY` auf ein unsichtbares Ziel am Punkt.
- Die Augen allein (ohne Kopf) und ein weicheres Nachziehen, wenn die Kamera schnell schwenkt.
