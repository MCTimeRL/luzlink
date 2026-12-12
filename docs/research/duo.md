# Jason und Lucia zu zweit: Funde und offene Fragen

Build 1.0.2.1, offline gelesen am 2026-12-12. Status: **vermutet**, nichts davon im Spiel bestätigt.

## 1. Es gibt nur Spieler 0

- `GET_PLAYER_INDEX` (`0x4501320`) schreibt **immer 0**.
- `NETWORK_IS_PLAYER_ACTIVE` ist nur für 0 wahr ([netcode.md](netcode.md)).

Ein zweiter Spieler im Sinne der Engine ist nicht vorgesehen. Der Gast ist beim Host also kein „Player", sondern ein
Ped, den LuzLink steuert. Beim Gast ist er selbst Spieler 0, wie immer.

## 2. Die zweite Hauptfigur ist ein „persistenter Charakter"

`VI_GET_SECONDARY_PLAYER_PED` (`0x4500980`) ruft `0x20F4DB0`:

1. liest einen globalen Zeiger `[0xA94B7A8]` und darin einen Index bei `+0x138`;
2. sucht damit ein Objekt (`0x5168730`), nimmt dessen `+0x38` und gibt es an `0x4FDEC90` weiter;
3. macht daraus eine Entity-Referenz (`0x2A6520`, Typ 2).

`native_handler.py --similar` zeigt, wer `0x4FDEC90` noch benutzt: `_FORCE_SPAWN_PERSCHAR`,
`_GET_PERSCHAR_PED_INDEX`, `_RETASK_PERSISTENT_CHARACTER` (alle *guide*) und mehrere unbenannte. Die zweite
Hauptfigur ist demnach ein Ped des **PERSCHAR-Systems** (persistente Charaktere). Dieses System gibt ihr ihre KI-
Aufgaben (folgen, warten, Missionsrollen) und spawnt sie bei Bedarf neu.

**Was das für den Host heißt:** Damit der Gast die zweite Hauptfigur übernehmen kann, muss LuzLink ihre KI
anhalten, ohne dass das PERSCHAR-System sie zurückholt oder neu spawnt. Kandidaten:

| Native | Idee |
|---|---|
| `CLEAR_PED_TASKS_IMMEDIATELY` + `SET_BLOCKING_OF_NON_TEMPORARY_EVENTS` | wie bei unseren Puppen; hält das? |
| `TASK_PERSISTENT_CHARACTER` (`TASK`, corroborated) | gibt die Figur womöglich ans System *zurück*: zum Beenden der Übernahme |
| `_RETASK_PERSISTENT_CHARACTER` (guide) | dasselbe, unsicher |
| `VI_GET_PERSISTENT_CHARACTER` (verified-descriptive) | eine Figur über ihren Hash holen; vielleicht beide Hauptfiguren |
| `_CREATE_PERSISTENT_CHARACTER`, `_FORCE_SPAWN_PERSCHAR` (guide) | wenn die zweite Figur gerade nicht in der Welt ist |

## 3. Offene Fragen (für den Testabend, [../live-tests.md](../live-tests.md))

1. Welcher Modell-Key ist Jason, welcher Lucia? (`player_story000_00` = `0x6B13B6B43F959856`,
   `player_story000_01` = `0xFBF1DAE41545B75D`)
2. Gibt `VI_GET_SECONDARY_PLAYER_PED` im Freeroam eine Figur zurück, auch wenn sie nicht neben dir steht? Was sonst?
3. Lässt sich die zweite Hauptfigur bewegen (`SET_ENTITY_COORDS`) und bleibt sie dort, oder holt die KI sie zurück?
4. Ändert `SET_PLAYER_MODEL 0 <anderer Key> true` die eigene Figur (Gast-Seite)? Was passiert danach mit der
   zweiten Hauptfigur des Gasts: verschwindet sie, gibt es dann zwei gleiche?
5. Was passiert beim Figurenwechsel der Story mit beidem?
6. Speichert das Spiel eine geänderte Figur mit (Gefahr für den Spielstand)? Immer mit Sicherung testen.

## 4. Daraus folgt für die Planung

- **M1–M4** brauchen nichts davon: Der Gast erscheint beim Host als eigene Puppe (gespawnt), wie im Geist.
- **M5** (Story zu zweit) hängt an Frage 3: Lässt sich die zweite Hauptfigur übernehmen, wird sie die Puppe des
  Gasts. Wenn nicht, bleibt die gespawnte Puppe, und die zweite Hauptfigur wird versteckt. Das wäre schlechter, weil
  Missionsskripte die echte Figur erwarten.
