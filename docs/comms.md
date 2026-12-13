# S10: Partner-Blip, gemeinsamer Wegpunkt, 3D-Pings, Text-Chat und Partner-Anzeige

Deckt S10.1 (Blip), S10.3 (Wegpunkt), **S10.4 (3D-Pings)**, S10.5 (Chat) und **S10.8 / S10.8* (Partner-HUD & Bildschirmrand-Kompasspfeile)** ab. Stand: offline geprüft, **im Spiel noch ungeprüft** ([CH01–CH12](live-tests.md), Port `27330`). Befunde zu den Natives: [research/blips.md](research/blips.md) · [research/comms-ping.md](research/comms-ping.md).

| Teil | Wo |
|---|---|
| Zustände, Regeln, Wire-Format | `core/include/luzlink/comms.h`, `core/src/comms.cpp` (ohne Spiel) |
| Blips, Wegpunkt, Versand (nur Skript-Fiber) | `plugin/comms.h`, `plugin/comms.cpp` |
| Chat-Zeile und Partner-Anzeige (Render-Thread) | `plugin/card_comms.cpp` |
| Tasten | `plugin/main.cpp` |

## Partner-Blip (S10.1)

- Steht die Puppe sichtbar in der Nähe (bis 140 m), hängt der Blip **an der Figur** (`ADD_BLIP_FOR_ENTITY`).
- Ab 150 m, oder wenn die Puppe versteckt oder geparkt ist, sitzt er **an der Position** (`ADD_BLIP_FOR_COORD`). Er wird
  höchstens zehnmal pro Sekunde und erst ab 0,5 m Bewegung versetzt.
- Farbe nach Figur: Jason blau, Lucia orange (`blip_colour=0`: Spielfarbe).
- Kein Blip bleibt liegen: Er verschwindet mit der Sitzung. Nach `Einfg` (Neuladen) räumt LuzLink die Blips der vorigen
  Ladung anhand von `[comms] live_blips` (Prozess-ID und Handles) weg.
- Liefert der Figuren-Blip kein Handle, schaltet LuzLink für diese Sitzung auf Positions-Blips um
  (`LuzHook.log`: `no entity blip`). `blip_entity=0` erzwingt das.
- `[world] far_blip=0` (S3.10) blendet den Blip weiterhin aus, solange die Puppe fern geparkt ist. Den früheren eigenen
  Fern-Blip von S3.10 gibt es nicht mehr; es gibt genau einen Partner-Blip.

**Grenzen:** Der Name steht nicht am Blip (dafür bräuchte das Spiel ein verwaltetes String-Objekt, Absturzrisiko) und der
Blip dreht sich nicht (kein passendes Native). Name, Entfernung und Richtungspfeil zeigt die Partner-Anzeige. Ob der
Figuren-Blip und die Farbe im Spiel greifen, ist noch zu prüfen.

## Gemeinsamer Wegpunkt (S10.3)

LuzLink liest viermal pro Sekunde den eigenen Karten-Wegpunkt und schickt Änderungen zuverlässig.

| `waypoint` | Eigener Wegpunkt | Wegpunkt des Mitspielers |
|---|---|---|
| `0` aus | bleibt privat (ein schon geteilter wird zurückgenommen) | wird nicht gezeigt |
| `1` Marker (Standard) | wird geteilt | zusätzlicher Blip |
| `2` übernehmen | wird geteilt | wird dein Wegpunkt, mit Route |

- Ein übernommener Wegpunkt geht nicht als „eigener“ zurück (kein Echo).
- Wer weniger als 40 m vor dem Ziel ist und es verliert, ist angekommen: Beim Mitspieler bleibt der übernommene
  Wegpunkt stehen.
- Setzen beide innerhalb von 1,5 s einen Wegpunkt, gilt der des Hosts.

## Text-Chat (S10.5)

- **`Y`** (einstellbar) öffnet die Zeile, solange ein Mitspieler verbunden ist, oder `F4 → Sitzung → Nachricht schreiben`.
  `Enter` sendet, `Esc` (Controller: `B`) bricht ab, `Strg+V` fügt ein. Schreiben geht nur mit der Tastatur.
- Solange die Zeile offen ist (und 0,4 s danach), bekommt das Spiel keine Tastatur. Der erste Druck auf die Chat-Taste
  erreicht das Spiel noch für höchstens einen Skript-Tick.
- Höchstens 180 Zeichen (UTF-8, Umlaute und Emoji zählen als eins). Steuerzeichen und doppelte Leerzeichen entfallen.
- Spam-Schutz: 4 Zeilen sofort, dann eine alle 1,5 s. Der Empfänger verwirft mehr als 8 auf einmal (dann eine pro
  Sekunde). Alte oder doppelte Folgenummern werden verworfen.
- Die letzten 24 Zeilen bleiben für die Sitzung. Geschlossen zeigt das Overlay die neuesten 6 für 12 s, offen 10.
  Eingehende Zeilen stehen auch im Luz-Feed.

## 3D-Welt-Pings (S10.4)

- Kurzer Tastendruck auf **`B`** (einstellbar über `[comms] ping_key=66`, oder **F4 → Sitzung → 3D-Ping setzen (S10.4)**) führt genau einmal einen offline verifizierten Kamera-Raycast (`START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE` + `GET_SHAPE_TEST_RESULT` mit `alignas(16)`-Puffern, `0 ms` Leerlaufkosten) bis `200 m` aus (Himmel-Fallback: `45 m` vor der Kamera).
- Trifft der Strahl eine geteilte S3.1-Entity (`SharedWorld::idOf(entityHit) != 0`), heftet sich der Ping über `targetNetId` live an diese Figur oder dieses Fahrzeug (`PingKind::Entity`, bei feindlichem Ped im Kampf automatisch `PingKind::Danger`) und wandert mit.
- Ein schneller Doppel-Tipp innerhalb von `700 ms` auf denselben Punkt (`<= 4 m`) oder dieselbe Entity eskaliert den Ping automatisch auf **`PingKind::Danger`** (roter Puls + Doppelpuls-Ton).
- Maximal ein aktiver Ping pro Spieler gleichzeitig, `6 s` Lebensdauer (sanftes Ausblenden in der letzten Sekunde, überlaufsicher über `timeDiff`), Ratenlimit (`3` Burst, dann `1 / 1,5 s`; Empfänger `6` Burst, `1 / s`), non-blocking In-Memory-PCM-Ping-Ton (`[comms] ping_sound=1`).

## Partner-Anzeige & Bildschirmrand-Kompasspfeile (S10.8 / S10.8*)

Oben links, solange keine Karte offen ist: Figur (J/L) und Name, Entfernung mit Richtungspfeil (oben = Blickrichtung der
Kamera), Lebens- und Rüstungsbalken, roter Blitz bei Treffern, dazu `AM BODEN`, `pausiert`, `hakt`, `im Fahrzeug`,
`weit weg` und die Entfernung zum Ziel des Mitspielers. Sie nutzt nur, was ohnehin ankommt (kein neuer Netzverkehr) und
funktioniert auch, wenn der Mitspieler hinter dir oder Kilometer entfernt ist. Aus: `[hud] partner=0`.

- **Bildschirmrand-Kompasspfeile (S10.8*, `[hud] edge_arrows=1`):** Sobald der Partner oder ein aktiver S10.4-3D-Ping außerhalb des Sichtfelds liegt, erscheint ein dezenter Richtungspfeil in Rollen- bzw. Ping-/Gefahrenfarbe am Bildschirmrand (`computeEdgeArrow`) mit Entfernungsangabe — ohne zusätzliche Spiel-Natives und komplett im Render-Thread (`card_comms.cpp`).

## Protokoll

`Ev::Comms = 22`, zuverlässig und geordnet. Kein neuer `Msg`-Typ, kein StateKey.

```
[Msg::Event][22][kind u8][flags u8][seq u32][timeMs u32] …
  kind 1 Chat            [n u16][n Bytes UTF-8]        n ≤ 720
  kind 2 WaypointSet     [x i32][y i32][z i32]         Zentimeter
  kind 3 WaypointClear                                 flags 1: übernommene Wegpunkte bleiben
  kind 4 Ping3D          [x,y,z i32 cm][netId u16][pingKind u8]  27 B fix; flags 0x01=Entity, 0x02=Danger
```

Zu kurze, zu lange und unbekannte Ereignisse werden verworfen und als `bad` gezählt.

## Einstellungen (`settings\LuzLink.ini`)

| Sektion / Schlüssel | Standard | Bedeutung |
|---|---|---|
| `[comms] blip` | `1` | Partner-Blip |
| `[comms] blip_entity` | `1` | Blip an der Figur, wenn nah (`0`: immer an der Position) |
| `[comms] blip_colour` | `1` | Farbe nach Figur |
| `[comms] waypoint` | `1` | `0` aus, `1` Marker, `2` übernehmen |
| `[comms] chat` | `1` | Text-Chat |
| `[comms] chat_key` | `89` | virtueller Tastencode (`89` = `Y`) |
| `[comms] ping` | `1` | 3D-Welt- & Entity-Pings (S10.4) |
| `[comms] ping_sound` | `1` | kurzer, nicht-blockierender Ping-Ton |
| `[comms] ping_key` | `66` | virtueller Tastencode (`66` = `B`) |
| `[hud] partner` | `1` | Partner-Anzeige |
| `[hud] edge_arrows` | `1` | Bildschirmrand-Kompasspfeile für Partner & Off-Screen-Pings (S10.8*) |

## Diagnose

- `F4 → Diagnose → Karte & Chat (S10)`: Chat und Wegpunkte gesendet/empfangen, Blip-Art, Verworfenes.
- `diag-*.txt`: Block `Comms (S10)`. CSV: Spalten `ev_comms_in`, `ev_comms_out`.
- `LuzHook.log`: Zeilen `LuzLink: comms (S10): …` (Einstellungen, Blip-Wechsel).

## Prüfen ohne Spiel

```powershell
fakepeer --listen --port 27330 --scenario chat --verbose
```

Der Ablauf je Verbindung: Gruß, Wegpunkt, Zeile mit Umlauten und Emoji, 10 Zeilen auf einmal, Wegpunkt weg, neuer
Wegpunkt. Auf getippte Zeilen antwortet er mit `re: …`.

```powershell
python -I tools\test-comms.py build/s10
```

Zwei echte `fakepeer`-Prozesse über UDP (freier Port), einmal sauber, einmal mit 30 % Verlust, Latenz, Jitter und
Duplikaten. Die Core-Tests stehen in `tests/comms.inc`.
