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

## 2b. Im Spiel bestätigt (Testabend 2026-12-12)

- **Lucia = `0x6B13B6B43F959856`** (player_story000_00), **Jason = `0xFBF1DAE41545B75D`** (player_story000_01).
- `VI_GET_SECONDARY_PLAYER_PED` gibt im Freeroam immer die zweite Hauptfigur zurück, mit demselben Handle. Ist sie
  nicht in der Welt, steht sie geparkt bei (4000, 4000, 2500); sonst an ihrer echten Stelle.
- Ein gespawnter Ped mit dem Modell einer Hauptfigur ist **unsichtbar** (nur das Namensschild des Geists stand
  da). Vermutlich fehlt das PERSCHAR-Outfit. Darum nimmt LuzLink 0.1.2 die zweite Hauptfigur des Spiels als Puppe.
- Headings sind Radiant.
- **Die zweite Hauptfigur lässt sich versetzen, aber die KI holt sie zurück** (T03b): 10 m weg gesetzt, kam sie zu dir
  zurückgelaufen. Für die Übernahme (Geist ab 0.1.2, M5) muss ihr Begleiter-Verhalten jeden Frame überstimmt oder
  abgeschaltet werden. T03c: kein Skript ruft dabei ein TASK_-Native; das Folgen ist Engine-Verhalten (Begleiter).
  Der Geist überstimmt es, indem er jeden Frame Geschwindigkeit und Gangart setzt (reicht, T07b).
- **Der Geist mit der zweiten Hauptfigur funktioniert** (T07b, LuzLink 0.1.2): Mit F9 folgt dir der echte Jason
  sichtbar. Die Übernahme der Figur, Kern von M5, ist damit grundsätzlich möglich.
- Alt-Tab pausiert das Spiel nicht, das Pausemenü schon (`GET_GAME_TIMER` steht). Für zwei Spieler: Öffnet einer das
  Pausemenü, steht seine Welt; der andere läuft weiter (H7).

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

- **M1–M4** brauchten nichts davon, solange eine gespawnte Puppe sichtbar wäre. Sie ist es nicht (T07): Entweder
  die zweite Hauptfigur ist die Puppe (Frage 3 wird damit schon für M2 wichtig), oder wir finden heraus, wie ein
  gespawnter Hauptcharakter sein Outfit bekommt (`_SET_PERSCHAR_OUTFIT`, die beiden „managed object“-Zellen von
  `VI_CREATE_PED_ASYNC`).
- **M5** (Story zu zweit) hängt an Frage 3: Lässt sich die zweite Hauptfigur übernehmen, wird sie die Puppe des
  Gasts. Wenn nicht, bleibt die gespawnte Puppe, und die zweite Hauptfigur wird versteckt. Das wäre schlechter, weil
  Missionsskripte die echte Figur erwarten.

## 2c. Der geparkte Jason (T18, 2026-12-12)

Ist Jason nicht in der Welt, gibt `VI_GET_SECONDARY_PLAYER_PED` trotzdem ein Ped zurück, bei (4000, 4000, 2504):
unsichtbar, ohne Kollision. Ihn zu bewegen geht. `SET_ENTITY_VISIBLE` und `SET_ENTITY_COLLISION` wirken nicht, auch
jeden Frame gesetzt nicht (`IS_ENTITY_VISIBLE` und `IS_ENTITY_VISIBLE_TO_SCRIPT` bleiben 0). Er ist eine leere Hülle
des PERSCHAR-Systems, ohne geladenes Aussehen, wie der selbst gespawnte Lead (T07). Kandidat, ihn zu laden:
`_FORCE_SPAWN_PERSCHAR` über `_GET_PERSCHAR_INDEX_FROM_PED_INDEX` (T25).

T25: `_GET_PERSCHAR_INDEX_FROM_PED_INDEX` gibt einen eigenen Index (anderer Handle), `_FORCE_SPAWN_PERSCHAR` darauf
gibt die vorhandene Hülle zurück, die unsichtbar bleibt. Nächster Versuch: erst `_FORCE_DESPAWN_PERSCHAR`, dann
neu spawnen (T25b).

T25b–f (per `LuzConsole.run`): Despawn löscht die Hülle, das System legt sofort eine neue bei (4000, 4000, 2500) an.
Die Namen im System sind `PLAYER_JASON` und `PLAYER_LUCIA` (für `VI_GET_PERSISTENT_CHARACTER`,
`_GET_PERSCHAR_MODEL_NAME`, `_RESET_PERSCHAR_SCHEDULE`, …). `_GET_PERSCHAR_OUTFIT` gibt bei beiden 0.
`_RESET_PERSCHAR_SCHEDULE "PLAYER_JASON"` und Force-Spawn ändern nichts. Offen: was das System entscheiden lässt, ob
die Figur in der Welt ist (Schedule-Werte, Spawn-Bedingungen); offline im Code zu lesen.

Offline (2026-12-12): `_FORCE_SPAWN_PERSCHAR` holt über `0x445600` den Eintrag, fragt `0x4FDEC90` nach seinem Ped und
spawnt (`0x16C3F40`, Flag 1) nur, wenn es keins gibt; die Hülle zählt als Ped, also passiert nichts.
`_SET_PERSCHAR_SCHEDULE (uint Figur, int Plan)` schreibt den Plan als Hash (über `0x12F050`) an Eintrag+0x120 und
gibt ihn an Untereinträge (+0x130, Anzahl +0x138) weiter; welche Pläne es gibt, steht nicht im Handler.
`VI_GET_PERSCHAR_CHARACTER_HASH` nimmt den **Index**, nicht das Ped: Lucia = -799506017, Jason = 120274932 (Trace).
Seit 19:04 läuft ein Trace aller PERSCHAR-Natives: Er soll zeigen, was die Story aufruft, wenn Jason in die Welt kommt
(T26).

T26–T28: Das Laden ruft `_CREATE_PERSISTENT_CHARACTER`, `_SET_PERSCHAR_SCHEDULE (Figur, 0)` und
`_FORCE_SPAWN_PERSCHAR` für beide Hauptfiguren (Thread 152); der Anruf per Handy ruft Plan 0 + Spawn noch einmal.
Dasselbe Rezept von uns (Plan 0, Despawn, Spawn im selben Frame) gibt einen sichtbaren Jason an seinem Plan-Ort,
solange die Story ihn in der Welt haben will; hält sie ihn fern (nach einem verpassten Treffen), wieder eine Hülle.
Der Zustand „in der Welt“ gehört also der Story. Für den Koop braucht es eine eigene sichtbare Figur (Outfit).

## 2d. Was es draußen schon gibt (Webrecherche 2026-12-12)

- **4PlayersCoop** (vyksav, Open Source, LarpCity + ScriptHook VI, Build 1.0.2.1): 2–4 Spieler **lokal auf einem
  Bildschirm**, Freunde über **Parsec**-Streaming; nur der Host braucht Spiel und Mod. Kein Netz-Sync.
- Ein privater Build mit zwei Spielern über Netz (LevelUp, Nov. 2026), Quelle nicht öffentlich; „Menyoo Online“ und
  „ViceOnline“ werben mit Koop, ungeprüft.
- **VISE** (letilav0/VISE, MIT): Framework mit eigenem Natives-Katalog; Dokument „Deep RE 2: Player Swap, PersChar“:
  `_CHANGE_PLAYER_TO_PED` (0x0AB768C90340657C) tauscht synchron die Spielfigur, `_CHANGE_PLAYER_PERSCHAR_ASYNC`
  (0xA0A1CFBB9A79C349, scriptResId 0, nie -1), `SET_PLAYER_MODEL` ist dort ohne Wirkung.
- **ragetools/vi-natives** (`natives.json`, Quelle von rage.tools): 6829 Natives mit Namen, Parametern, Beschreibung;
  **107 PERSCHAR-Natives** (wir haben 17). Kandidaten: `_SHOULD_PERSCHAR_USE_SCHEDULE`, `_ALLOW_PERSCHAR_SPAWN`,
  `_SET_PERSCHAR_POSITION`, `_GET_PERSCHAR_POSITION`, `_FORCE_SPAWN_PERSCHAR_ASYNC`, `_IS_PERSISTENT_CHARACTER_ENTITY_READY`,
  `_GET_ACTIVE_PERSCHAR_OUTFIT_HASH` (beide tragen 0x9D26590D), `_GET_HANDLE_OF_PERSCHAR_OUTFIT`, und für gespawnte Peds
  `REQUEST_META_PED_COMPONENT` (0x79066333149CF13C). Ungeprüft übernommen; im Spiel zu testen.

## 2e. Nach der Native-Übernahme (T30, 2026-12-12)

- Geparkt heißt: Der PERSCHAR-Eintrag steht weit weg (an seinem Plan-Ort, `_GET_PERSCHAR_POSITION`), die Figur ist
  nicht „entity ready“ (`_IS_PERSISTENT_CHARACTER_ENTITY_READY "PLAYER_JASON"` false); das System hält dann nur die
  Hülle bei (4000, 4000, 2500).
- `_SET_PERSCHAR_POSITION idx x y z` wird übernommen, holt ihn aber nicht in die Welt (3 s gewartet).
  `_FORCE_DESPAWN_PERSCHAR` setzt die Position auf den Plan-Ort zurück, auch nach `_PERSCHAR_FREEZE_SCHEDULE` und
  `_OVERRIDE_PERSCHAR_SCHEDULE`.
- **`_FORCE_SPAWN_PERSCHAR_ASYNC idx 0 0` stürzt ab**: Es gibt ein Task-Objekt zurück, das beim Fertigwerden den
  Delegate (p1) braucht; mit 0 liest das Spiel 0x50008. Nur mit einem echten Delegate benutzen (wie die Skripte).
- Nächster Versuch (T31): Ausräumen, Position setzen, synchron `_FORCE_SPAWN_PERSCHAR`, alles im selben Frame.

T31: Ausräumen, Position setzen und synchron spawnen im selben Frame: die Position springt zurück, nur Hülle. Tagesplan
war schon 0; Plan 0 + Ausräumen + Spawnen: Hülle. Wann die Story ihn in die Welt lässt (nach dem Laden einmal, nach
einem Anruf), bestimmt ein Zustand, den diese Befehle nicht ändern. Weiter mit einer eigenen Figur (T32).

## 2f. Gelöst: eine eigene, sichtbare Hauptfigur (T32, 2026-12-12)

Ein mit `spawn ped 0xFBF1DAE41545B75D` (CREATE_PED-Weg von LuzHook) erzeugter Jason kommt **versteckt** hoch
(`IS_ENTITY_VISIBLE` false, `GET_ENTITY_ALPHA` 0), ist aber vollständig angezogen: `SET_ENTITY_VISIBLE true` und
`SET_ENTITY_ALPHA 255 false` zeigen den ganzen Jason (im Spiel gesehen). T07s „nur das Namensschild“ war genau das,
kein fehlendes Outfit. LuzLink 0.1.12 nimmt den Jason des Spiels nur, wenn er sichtbar in der Welt ist, sonst einen
eigenen. Für M2 heißt das: Die Figur des anderen Spielers ist immer darstellbar, unabhängig von der Story.
