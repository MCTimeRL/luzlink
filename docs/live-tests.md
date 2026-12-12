# Testabend: was im Spiel zu klären ist

Für M0 und M1. Jeder Test sagt, was zu tun ist und was das Ergebnis bedeutet. **Immer auf einem Spielstand, den du
verlieren darfst** (LuzHook sichert beim Start; `saves backup luzlink` in der Konsole macht eine Sicherung jetzt).

Vorbereitung:

1. LuzHook mit Dev-Modus (`dev=1` in `mods\Luz\settings\LuzHook.ini`).
2. LuzLink bauen und installieren: `cmake --build build --config Release`, dann `tools\install.ps1`.
3. Spiel unter VODKA starten, Storymodus, zu Fuß an einem ruhigen Ort.

Ergebnisse direkt hier eintragen (Spalte „Ergebnis") und danach in `docs\research\`.

## A. Ohne Geist (Konsole, `` ` ``)

| # | Was tun | Wofür | Ergebnis |
|---|---|---|---|
| T01 | `GET_ENTITY_MODEL me` (oder `luzlink-basics.run`) | Ist deine Figur lead A (`0x6B13…9856`) oder lead B (`0xFBF1…B75D`)? Mit der aktiven Figur notieren (Jason/Lucia) | |
| T02 | `VI_GET_SECONDARY_PLAYER_PED`, dann `GET_ENTITY_MODEL $n` und `GET_ENTITY_COORDS $n false` | Gibt es die zweite Hauptfigur gerade, und wo? Einmal, wenn sie neben dir ist, einmal, wenn nicht | |
| T03 | `SET_ENTITY_COORDS $n here false false false false -1.0` (n = die zweite Hauptfigur), 10 s warten, `GET_ENTITY_COORDS $n false` | Bleibt sie, wohin wir sie setzen, oder holt die KI sie zurück? (duo.md Frage 3) | |
| T04 | `GET_SEAT_PED_IS_USING me` als Fahrer, dann als Beifahrer | Sitzindex: Fahrer `-1`? | |
| T05 | `GET_ENTITY_HEADING me` | Grad (bis 360) oder Radiant (bis 6,28)? | |
| T06 | Spiel in den Hintergrund (Alt-Tab), 5 s, zurück; dann Pausemenü auf, 5 s, zu. Danach `GET_GAME_TIMER` vorher/nachher vergleichen | Läuft das Spiel im Hintergrund weiter? Für zwei Spieler wichtig (H7) | |

## B. Mit dem Geist (LuzLink 0.1)

| # | Was tun | Wofür | Ergebnis |
|---|---|---|---|
| T07 | **F9**: der Geist erscheint (die andere Hauptfigur), läuft 2 s hinter dir. Nochmal **F9** | Spawnt die Puppe? Verschwindet sie beim Ausschalten (DELETE_ENTITY mit Zeiger)? `LuzHook.log` lesen | |
| T08 | Geist an, **F10** bis „P1 teleport": geradeaus laufen, rennen. „miss" im Statusfeld ablesen | Hat `SET_ENTITY_COORDS` einen Versatz (miss konstant um 1 m)? Blickt die Puppe richtig (T05)? | |
| T09 | **F10** auf „P2 velocity": gehen, rennen, sprinten, Kurven, Treppe | Bewegen sich die Beine (Gangart) oder gleitet sie? Bleibt miss unter 0,5 m? | |
| T10 | Ins Auto, fahren: langsam, schnell, Kurven, Rampe | Spawnt das Auto mit, sitzt die Puppe am Steuer, folgt es ruckelfrei? Kippt die Rotation? | |
| T11 | **F11** durch die Leitungen bis „poor", dabei laufen und fahren | Wie schlecht wird es bei 180 ms, 10 % Verlust? Wann steht „held"? | |
| T12 | **Shift+F9** (Aufnahme), 1 Minute fahren, **Shift+F9**. Dann **Shift+F10** | Spielt die Aufnahme dort ab, wo sie entstand? Liegt die Datei in `mods\Luz\LuzLink\`? | |
| T13 | Geist an, dann **Einfg** (Plugins neu laden) | Erwartet: die Puppe bleibt als Leiche stehen (bekannte Schwäche, H2). Stimmt das? | |
| T14 | Geist an, Namensschild über der Puppe? | `GET_SCREEN_COORD_FROM_WORLD_COORD` mit geratenen Zeigern | |

## C. Was danach kommt

- Fällt T09 durch (Gleiten): `trace TASK_GO_STRAIGHT_TO_COORD` und `trace TASK_FOLLOW_NAV_MESH_TO_COORD` während einer
  Mission, in der NPCs laufen, um die echten Parameter zu sehen.
- Klappt T03: Die Übernahme der zweiten Hauptfigur (M5) ist realistisch.
- Mit dem zweiten PC erst ab M2 (Netz).
