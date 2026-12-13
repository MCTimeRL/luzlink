# S2.3 Bewegung

Arbeitsstand 13.12.2026 · [Masterplan](masterplan.md) · [SDK-Befund](research/bewegung.md) · [Spieltests](live-tests.md#s23-bewegung)

## Was beide sehen sollen

Die andere Figur dreht sich im Stand, nimmt Anlauf, springt einmal, landet und läuft weiter.
Auf dem Weg über ein Hindernis darf kein Laufauftrag die Aktion abbrechen. Im Wasser und an
Leitern zählt auch die Höhe. Die eigene Figur bleibt unter lokaler Kontrolle. Die Puppe bekommt
ausschließlich lokal gewählte Befehle. Der Partner liefert Bewegung, Ort und Blickrichtung.

## Vom Spieler bis zur Puppe

1. Der Skript-Fiber liest bei jedem Self-Sendetermin den wichtigsten Zustand. Tod und Fahrzeug
   gehen vor. Danach folgen Ragdoll, Tauchen, Schwimmen, Leiter, Überspringen, Klettern,
   freier Fall mit Schirm, offener Schirm, Sprung, Fall, übrige Luftphase, Deckung, Ducken und Gangart.
   Bewegungen vollständig zwischen zwei Abtastungen bleiben eine Grenze, besonders bei 10 Hz.
2. Jedes Ped-Paket enthält weiter genau ein Bewegungsbyte mit dem Modellbit aus S1.8.
   Die bisherigen Werte 0–10 bleiben erhalten. Neu sind Vault (11), Dive (12), Ladder (13),
   Duck (14), Cover (15), FreeFall (16) und Parachute (17). Beide Seiten brauchen den neuen Stand.
3. Im Netz kommt für Eintritt, Wechsel und Ende einer Sonderbewegung einmal zuverlässig
   [Motion](kanal.md) hinzu. Gangartwechsel, Wiederholungen und das Einsteigen bleiben im
   Zustandsstrom. Das Ereignis enthält ein volles Ped-Paket mit Modell und derselben Senderzeit
   (40 Byte mit Ereigniskopf vor Transport). Damit lässt sich eine fehlende Probe an der richtigen
   Stelle einsetzen, ohne Koordinaten oder Modell aus der Zukunft zu übernehmen.
4. Der Empfänger prüft Länge, Typ und Fußzustand. Gleiche Zeiten zählen nur einmal. Das Ereignis
   verändert weder den Uhrversatz noch das zwischengespeicherte Modell. Nach Ablauf der Abspielzeit
   verwirft der Empfänger es. Eine zu spät zugestellte Aktion würde sonst nach der Landung starten.
   Vor der ersten fälligen Probe und beim Halten nach einem Aussetzer startet keine neue Aktion.
   Zwischen Fußproben wechselt die Bewegung erst am Zeitstempel, während die Position interpoliert.
5. F9 und Aufnahmen behalten das Ped-Format. F9 begrenzt den horizontalen Abstand, erhält aber
   Sonderbewegung und vertikales Tempo. fakepeer erzeugt beim Echo und Abspielen die Ereignisse
   aus seinen ausgehenden Proben mit seiner eigenen Uhr. F11 allein prüft keine zuverlässige Zustellung.

## Darstellung in P2

| Situation | Verhalten | Abnahme |
|---|---|---|
| Stand und Lauf | Kürzester Drehweg mit höchstens 4 bzw. 8 rad/s, Zeitschritt auf 100 ms begrenzt. | Kein Vollkreis beim Wechsel über ±π. |
| Sprung, Kante | Beim Eintritt ausrichten und einmal springen bzw. klettern. Ein Wechsel zwischen Vault und Climb startet keinen zweiten Auftrag. | Kein Nachspringen nach einem Fall, Weiterlaufen nach der Landung. |
| Wasser | Ziel eine halbe Sekunde voraus, alle 400 ms erneuern. Die Korrektur nutzt auch Z. | Untertauchen, Auftauchen und Ufer ohne bleibenden Höhenfehler. |
| Leiter und Schirm | Eigene Puppe erhält beim Eintritt einen Leiter-, Freifall- oder Schirmauftrag. | Richtung und Animation am realen Objekt prüfen. |
| Ducken und Deckung | Kurzer Duckauftrag bei eigener Puppe, solange kein Zielauftrag läuft. | Haltung endet wieder. Schleichen und dauerhaftes Anlehnen bleiben zu klären. |
| Ragdoll | Lokale Physik erlauben, keine laufenden Schübe. Beim Aufstehen größeren Versatz korrigieren. | Keine erzwungene Pose und kein Gleiten am Boden. |

Der Bahnabgleich addiert höchstens 4 m/s zur gemeldeten Geschwindigkeit. Bei mehr als 4 m Fehler
wird die Puppe platziert. Nach Sonderbewegungen wird über 1 m Höhenfehler ausgeglichen.
P1 bleibt der direkte Vergleich per Platzierung. Geliehene Story-Figuren erhalten keine neuen
Leiter-, Wasser-, Duck- oder Fallschirmaufträge. Türen, Sitzen und Hinlegen gehören zu S2.4.

## Prüfen

Im getrennten Build mit `cmake --build build/motion --config Release` und
`powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/motion`.
Coretest prüft die Übergänge, Drehgrenzen, Tiefenkorrektur, Formate, kaputte Pakete,
Zeitüberlauf und einen Sprung im zuverlässigen Kanal unter Verlust. Sichtbare Bewegungen
brauchen die Spieltests B01–B07. Erst danach den jeweiligen Stand im Masterplan hochsetzen.

### Offline-Protokoll vom 13.12.2026

- `coretest` im isolierten x64-Build unter `build/motion` mit 1.272 bestandenen Prüfungen, 0 Fehlern.
- Abschlusslauf mit den parallelen Änderungen im gemeinsamen Arbeitsbaum, 1.331 Prüfungen,
  0 Fehler. Release-Build von LuzLink.asi und fakepeer erfolgreich. `tools/test.ps1` meldete
  für coretest, Plugin und Manifest jeweils `pass`. Compilerwarnungen C4244 und C4456 bleiben.
- Der Testkanal simuliert 30 % Verlust, 10 % Duplikate und 20 % Umordnung. Das Sprungereignis
  kam genau einmal vor den 1.000 Prüfereignissen an. Der große Datenblock blieb intakt.
- Der Puffertest setzt eine fehlende Sprungprobe vor einer bereits empfangenen Landung ein,
  verwirft die doppelte Zeit und hält die Reihenfolge über den 32-Bit-Zeitüberlauf.
- Diese Prüfungen messen Übertragung und Abspielentscheidungen. Die sichtbaren Posen im Spiel
  sind weiterhin offen.
