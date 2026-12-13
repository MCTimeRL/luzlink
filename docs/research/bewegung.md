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
- SET_PED_CAN_RAGDOLL erlaubt einen Sturz. Es löst ihn nicht aus. Das SDK nennt
  _REQUEST_RAGDOLL_FOR_PED mit undokumentiertem Request. Vor einem erzwungenen Sturz zuerst
  Parameter und Rückkehr zur normalen Bewegung prüfen. Kein SET_PED_TO_RAGDOLL im SDK.
