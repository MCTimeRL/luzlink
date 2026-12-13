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
| Ducken und Deckung | Standardmäßig kurzer Duckauftrag. B04 aktiviert versuchsweise Schleichgang und Anlehnen. | Haltung, Fußkontakt, Ausstieg und Übergang zum Lauf prüfen. |
| Ragdoll | Lokale Physik ohne laufende Schübe. B05 kann einmal pro Sturz eine Pose anfordern. | Annahme der Anfrage, sichtbaren Sturz und Aufstehen einzeln prüfen. |

## P2 · Bahnabgleich (OV-02)

Maßgeblich sind der räumliche Abstand zum Abspielziel und das horizontale Zieltempo v in m/s.
Als lineare Skalierung wählen wir R = 6 + 0,75 × min(v, 8) Meter. Bei 4 m/s sind das 9 m,
ab 8 m/s sind es 12 m. Der separate SyncMonitor warnt nach anhaltendem XY-Fehler ab
5 + 0,35 × v Metern. Eine Warnung versetzt die Puppe nicht.

| Abstand d | Eingriff pro Tick |
|---|---|
| d < 2,5 m | VelocityBlend ohne Positionsschreibzugriff. Die Ruhetoleranz im Stand bleibt erhalten. |
| 2,5 m ≤ d ≤ R | SmoothLerp baut vom Überschuss über 2,5 m den Anteil 1 − exp(−3 × dt) ab. dt ist auf 0,1 s begrenzt. Danach folgt der Geschwindigkeitsimpuls. |
| d > R | HardSnap setzt Ziel und Zielgeschwindigkeit. Nur dieser Eingriff zählt als Sprung in der Korrekturstatistik. |

Der Impuls beträgt 2,5 × Restfehler pro Sekunde, begrenzt auf min(8, 3 + Restabstand) m/s.
Lokale Sturzphysik, Szenarien und Fahrzeugsteuerung behalten ihre eigenen Regeln.
P1 bleibt der direkte Vergleich per Platzierung. Geliehene Story-Figuren erhalten keine neuen
Leiter-, Wasser-, Duck- oder Fallschirmaufträge. Türen, Sitzen und Hinlegen gehören zu S2.4.

## S1.7 · Pause

Beim Wechsel in die Netzpause setzt die Puppe ihre Geschwindigkeit auf null und friert ein.
Das gilt auch für ihr eigenes Fahrzeug, sofern der lokale Spieler nicht darin sitzt.
Gemeinsame Fahrzeuge und bereits bestehende Sperren bleiben unangetastet. Beim Fortsetzen
oder Abbau löst die Puppe nur selbst gesetzte Sperren. Die Pause unterbricht das Abspielen.
Beim Fortsetzen starten Bewegungs- und Fahrzeugpuffer ohne alte Hochrechnung.

## B04 und B05 · Versuche

Unter `[ghost]` sind `crouch`, `cover` und `ragdoll` zunächst 0. Für die Abnahme einzeln
auf 1 stellen, `cover` auf beiden Seiten. Nur die selbst erzeugte Puppe erhält die Aufträge.
Deckung bleibt nach einem beobachteten Eintritt oder Zielen aus Deckung bei Stillstand,
Gehen oder Ducken unter 1 m Abstand und unter 1,25 m/s aktiv. Ein Verlassen am selben Ort
kann so unerkannt bleiben. Die Haltung beim Zielen, an Ecken und beim Loslaufen separat prüfen.
Die Ragdoll-Anfrage wartet auf einen freien lokalen Bewegungszustand und wird pro durchgehender
Sturzmeldung höchstens einmal gestellt. Details in [den Native-Befunden](research/bewegung.md).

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

### Nachprüfung S1.7 und OV-02 am 13.12.2026

- Release x64 unter `build/ov02` mit `tools/test.ps1 -BuildDir build/ov02`. 4.532 Prüfungen,
  0 Fehler. Plugin und Manifest bestanden. Warnungen C4244 und C4324 im gemeinsamen Build.
- `tests/reconcile.inc` prüft Sperrbesitz, Grenzwerte, Richtungswechsel bei 17, 18,5, 21 und
  60 Hz, Monitor, Deckung und Request-Daten.
- `python -I tools/test-pause.py build/ov02` mit zwei lokalen Prozessen auf freiem UDP-Port.
  Pause und Fortsetzung in den Sekundenintervallen 5 und 15. Dazwischen keine Ped-Pakete
  in den vollständigen Messintervallen, danach 21. Die Messung belegt den Netzwerkablauf.
- `python -I tools/test-gestures.py build/ov02` bestätigt den S2.4-Übergang mit je zwei
  zuverlässigen Ereignissen und sieben Aktualisierungen auf beiden Seiten. Der frühere
  separate S2.4-Build unter `build/s24` bestand 1.665 Prüfungen sowie Plugin und Manifest.
- [T78a, B04a, B05a und B07a](live-tests.md) bleiben bis zum Spieltest offen.
