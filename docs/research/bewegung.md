# S2.3 · Befund vom 13.12.2026

Zielbuild VI 1.0.2.1 unter VODKA. Lokale Quellen sind das [LuzHook-SDK](../../../luzhook/sdk/inc/natives.h),
`plugin/game.cpp`, `plugin/ghost.cpp` und T05, T16b, T33–T36 aus [live-tests.md](../live-tests.md).
Der folgende Befund stammt aus der Codeprüfung. Neue Beobachtungen im Spiel stehen aus.

- Bereits vor S2.3 wurden Luft, Fall, Schwimmen, Ragdoll und ein gemeinsamer Kletterzustand
  übertragen. P2 konnte im selben Bild nach TASK_JUMP wieder ein Laufziel setzen. Der F9-Abstand
  überschrieb in der Nähe auch die Höhe des Geschwindigkeitsvektors und die Aktion.
- T05 bestätigt Radiant. Der bisherige Mindestschritt von 1/60 s machte die Drehgeschwindigkeit
  bei hohen Bildraten abhängig von der Bildrate.
- IS_PED_JUMPING kann laut bisherigem Code ausbleiben. IS_ENTITY_IN_AIR bleibt als Ersatz nach
  der Fallprüfung. An einer abfallenden Kante auf Fehlstarts achten.
- IS_PED_SWIMMING_UNDER_WATER und IS_PED_VAULTING sind im SDK getrennt. Die Leiterabfrage
  _IS_PED_CLIMBING_LADDER trägt nur den Hinweis „guide“. Die Parameter von TASK_CLIMB_LADDER,
  TASK_SKY_DIVE und TASK_PARACHUTE sowie Schirmzustand 2 sind im Spiel zu bestätigen.
- IS_PED_DUCKING hat mehrere Aliase. IS_PED_GOING_INTO_COVER und IS_PED_AIMING_FROM_COVER
  erfassen nur Teilphasen. Für B04 jeweils im Stand, beim Schleichen, Anlehnen und Verlassen
  vergleichen. TASK_DUCK ist eine Annäherung. Der SDK-Eintrag GET_PED_CROUCH_MOVEMENT hat
  zwei Entity-Parameter und widersprüchliche Aliase. Kein gesicherter Schleichschalter.

## Handlerprüfung am 13.12.2026 · Build 1794606036

Mit `native_handler.py` aus LuzHook geprüft. Die Signaturen belegen den Aufruf,
die sichtbare Wirkung braucht B04/B05.

- S1.7 nutzt `_IS_ENTITY_FROZEN` (0xA848BFF0F7C2B682), `SET_ENTITY_VELOCITY`
  (0x91692E90E3664484) und `FREEZE_ENTITY_POSITION` (0x294E68AB82610485).
- OV-02 nutzt `SET_ENTITY_COORDS_NO_OFFSET` (0x53E25C7ADC65CCAE) beim sanften
  Abgleich. Der Erhalt des Schrittzyklus mit TRUE, TRUE, FALSE, −1 bleibt visuell zu prüfen.
- B04 · `TASK_SET_CROUCH_MOVEMENT` (0x19790927DA74AB5D) liest vier Zellen.
  Der ganzzahlige Modus akzeptiert 0 bis 4. Versuch mit 1/TRUE und 0/FALSE zum Lösen.
  `TASK_PUT_PED_DIRECTLY_INTO_COVER` (0x941E0131BE8DC6C1) liest 13 Zellen.
  Zielpunkt, Richtung und die Zuordnung zur lokalen Deckungsfläche sind im Spiel offen.
- B05 · `SET_PED_CAN_RAGDOLL` erlaubt den Sturz. `_REQUEST_RAGDOLL_FOR_PED`
  (0x54B629567F80CD9A) erhält über den dritten Slot einen Zeiger auf 16 ausgerichtete
  64-Bit-Zellen gemäß [VISE-Befund](native-quellen.md). Zelle 0 enthält unten 0x4349E22B
  und oben 350 ms, Zelle 1 enthält 750 ms, der Rest ist null. Die Rückgabe wird protokolliert.
