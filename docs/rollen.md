# S1.5 Rollen und S2.1 die eigene Figur

Stand 2026-12-13, LuzLink 0.8.0. Code: `core/include/luzlink/roles.h` (Regeln, Tausch), `plugin/body.h` (Umwandlung).

## Regeln

1. **Einer ist Lucia, einer ist Jason.** Nie beide dieselbe.
2. **Der Host behält seine Figur.** Der Gast wird beim Verbinden automatisch die andere. Wer also als Jason zu
   einem Jason geht, ist danach Lucia.
3. **Allein wechseln geht nicht**, solange die Sitzung läuft. Wechselt das Spiel dich um (Figurenwahl, Story),
   setzt LuzLink dich innerhalb einer Sekunde zurück und sagt warum.
4. **Tauschen geht nur gemeinsam.**
   - Jeder fragt einmal: neben dem Mitspieler (unter 3,5 m) **T halten** (Pad: Steuerkreuz links, 0,7 s), oder in
     der Karte „Charakter tauschen“.
   - Unter dem Namensschild steht dann „T halten · Charakter tauschen“. Hat der andere schon gefragt, steht dort
     „Lucia will tauschen · T halten“.
   - Die Frage gilt 20 s. Fragt der andere in der Zeit auch, entscheidet der Host und schickt „Go“, und beide wechseln
     sofort. Nochmal T halten nimmt die eigene Frage zurück.
5. **Sachen:** Die Waffe in der Hand kommt mit auf die neue Figur. Geld und Fortschritt bleiben, wie im Spiel, bei
   der Figur im eigenen Spielstand.
6. **Sitzungsende:** Jeder bekommt die Figur des Spiels zurück, mit der er hineinging, dort wo er steht.

Warum so: Wenn nur der Host wechseln dürfte, bestimmt einer allein, was der andere spielt. Ganz ohne Tausch wäre es
zu starr, denn Missionen verlangen später die eine oder die andere Figur (S8.5).

## Die Umwandlung (S2.1)

Im Spiel ausprobiert am 2026-12-12 (T73, per Konsole):

1. Eine Figur der Wunsch-Hauptfigur erzeugen (`spawnPed`), sichtbar schalten (sie kommt versteckt, aber angezogen,
   wie bei T32).
2. `_CHANGE_PLAYER_TO_PED(PLAYER_ID(), Figur, false, false, false)` → true, der Spieler steuert sie sofort.
3. Die verlassene Hauptfigur des Spiels bleibt als NPC stehen. LuzLink **parkt** sie (unsichtbar, ohne Kollision,
   eingefroren) und holt sie beim Zurückwechseln an die aktuelle Stelle zurück.
4. Zurück geht genauso: `_CHANGE_PLAYER_TO_PED` auf die Figur des Spiels (über `VI_GET_PERSISTENT_CHARACTER` +
   `_GET_PERSCHAR_PED_INDEX`). Eine eigene Figur, die man verlässt, wird gelöscht; geht das bei einer Hauptfigur
   nicht (wie bei der Puppe), wird sie geparkt.

## Ablauf im Netz (Ev::Role)

| Ereignis | Von | Inhalt |
|---|---|---|
| Assign | Host, beim Verbinden | Host ist X, Gast ist Y |
| Ask | jeder | „ich will tauschen“ |
| Cancel | jeder | zurückgenommen oder abgelaufen |
| Go | nur der Host | ab jetzt Host X, Gast Y; Zähler, damit ein doppeltes Go nur einmal wirkt |

**Der Tausch tauscht die Körper** (seit 2026-12-13, 00:19): Jeder übernimmt die Puppe seines Mitspielers, an der
eigenen Stelle (genau derselbe Mittelpunkt, `SET_ENTITY_COORDS_NO_OFFSET`). Der eigene alte Körper wird an der
Stelle des Mitspielers zu dessen Puppe. Nichts wird erzeugt oder gelöscht. Vorher wurde die Puppe neu erzeugt; das
Spiel gab dabei manchmal seine eigene Story-Figur heraus, und nach der Freigabe stand sie wieder da (ein zweiter
Jason). Eine Story-Figur gibt die Puppe deshalb nie mehr frei, sie versteckt sie nur.

## Offen

Siehe auch das vollständige S2.1-Konzept in [figur.md](figur.md) (Fahrzeug- und Sitzerhaltung, vollständiger
Waffen- und Munitionstransfer auch zurück beim Sitzungsende, SkyCam-Umwandlung, 2-Slot-Pool, automatisches
Spielstand-Backup und PERSCHAR-Selbstheilung nach Neuladen).

- **Speichern** als LuzLinks Figur: Spielstand wird vor der ersten Umwandlung automatisch gesichert (`savesBackup`),
  Autosaves werden protokolliert; Verhalten beim Laden eines so gespeicherten Stands bleibt im Spiel zu prüfen (F2 / T91).
- Der echte Interaktionsdialog des Spiels bei NPCs ist noch nicht erforscht. Bis dahin zeigt LuzLink seinen eigenen
  Hinweis.
