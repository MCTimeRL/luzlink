# S2.4 · Interaktionen im Story-Build

13.12.2026 · VI 1.0.2.1 unter VODKA · [Konzept](../animationen.md)

## Was die lokalen Quellen belegen

Die Prüfung von [natives.h](../../../luzhook/sdk/inc/natives.h) belegt die Namen und deklarierten
Parameter des SDK. Ihre tatsächliche Wirkung auf die Puppe ist noch offen.

- Der vorhandene Mitschnitt `mods\Luz\dev\LuzTrace.log` enthält um 21:05:01.506 vier Aufrufe von
  `_HOLD_INTERACTION`. Der Zähler enthält keine Zuordnung zu Tür, Sitz oder Kasse. In einem
  anderen Fenster um 18:18:29.104 waren es null Aufrufe von `TASK_HANDS_UP` und
  `TASK_START_SCENARIO_IN_PLACE_HASH`. Daraus folgt keine Aussage über die Funktionsfähigkeit.
- `_HOLD_INTERACTION` nimmt einen einzelnen Integer. Ein kontrollierter Ziel-Ped fehlt in
  der Signatur. Den Aufruf auf dem Gast zu wiederholen könnte seine eigene Interaktion auslösen.
  Die Puppe bekommt deshalb nur lokale Darstellungsaufträge.
- `IS_ENTITY_PLAYING_ANIM` und `GET_ENTITY_ANIM_CURRENT_TIME` prüfen bekannte Paare. Ein
  universeller Leser des aktuellen Dictionary- und Clip-Namens wurde im SDK nicht gefunden.
  `_CREATE_ANIM_CLIP_NODE_FROM_DICTIONARY` ist als „estimate low“ markiert.
  `PLAY_ENTITY_SCRIPTED_ANIM` erwartet einen untypisierten zweiten Parameter. Ob er einen
  einzelnen Knoten oder eine vollständige Anforderung erwartet, ist ungeklärt.
- `ANIMSCENE` hat eigene Szenenreferenzen. Eine solche Referenz ist nur im Ursprungsspiel gültig.
  Beteiligte, Bindung und Ablauf einer vollständigen Szene sind eigene Forschungsfragen für S8.
- Die Szenarioabfragen für Punkt und Typ sind im SDK als „guide“ markiert. Zu prüfen sind
  der Positionstyp, `FIND_SCENARIO_OF_TYPE_HASH` und die Argumente von
  `TASK_START_SCENARIO_IN_PLACE`. Falls ein Sitz bereits besetzt ist, hat die lokale Figur Vorrang.
- Die Objektsuche nimmt einen 32-Bit-Hash an, während LuzLink Modelle mit 64 Bit liest.
  Bei bestehender S3.1-ID entfällt die Suche. Das volle Modell wird in beiden Fällen geprüft. Ob die unteren 32 Bit für die Suche
  genügen, bleibt im Spiel zu prüfen. `_GET_PED_INTERACTION_ENTITY` kann auch leer sein.

## Nächster Messdurchlauf zu F3

Jeweils nur eine Aktion aufnehmen. Zuerst eine Ruhephase, dann Beginn, Halten und Ende.
Mit `trace count` passende Aufrufe finden. Für den zweiten Durchlauf den erkannten Namen
einzeln verfolgen. Die Zeit mit den Zeilen `LuzLink: pose` im LuzHook.log vergleichen.
Die Pose-Codes sind 0 Ende, 1 Hände, 2 Telefon, 3 Szenario, 4 Tür, 5 Gegenstand und 6 Clip.

1. Tür und Kasse getrennt testen. Modell, Ort, Interaktionswert und Besitzer festhalten.
2. Sitz und Liege auf Typ, Ortsabweichung und Freigabe beim Aufstehen prüfen.
3. Am Telefon Zustand bei Öffnen, Wechsel und Schließen mit der sichtbaren Haltung vergleichen.
4. Bei einer bekannten Geste Dictionary, Clip und Aufrufreihenfolge erfassen. Vor Freigabe
   des Knotentests klären, was der zweite Parameter des Abspielbefehls tatsächlich enthält.
5. Sichtbare Ergebnisse mit Körperart, Build und Uhrzeit in [A01–A08](../live-tests.md#s24-animationen-und-gesten) eintragen.
