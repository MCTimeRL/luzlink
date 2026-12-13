# S2.4 Animationen und Gesten

Arbeitsstand vom 13.12.2026 · [Masterplan](masterplan.md) · [SDK und Trace](research/animationen.md) · [A01–A08](live-tests.md#s24-animationen-und-gesten)

## Bedienung und Abnahme

**Umschalt+F11** (oder **F4 → Sitzung → Hände hoch**, auch per Controller) hebt zu Fuß für drei Sekunden die Hände;
ein zweiter Druck nimmt sie vorzeitig wieder herunter. Der Tastendruck landet im Skript-Fiber.
Die Karte hat Vorrang. Während der Wiedergabe, im Kameraflug, ohne Spielerkontrolle, beim Zielen,
im Wasser oder in einer erkannten Interaktion wird die Geste abgewiesen. Startet während der 3 s eine
echte Interaktion (Telefon, Sitz, Tür, Gegenstand), übernimmt diese sofort. Der Empfänger sieht die
von LuzLink ausgelöste Geste. Ein vom Spiel selbst veranlasstes Händeheben ist noch nicht erkennbar.

Die Puppe braucht P2 und einen eigenen Körper. Die von der Story geliehene Begleitfigur erhält
keinen Animationsauftrag, weil ihr laufender Auftrag der Story gehört. Für F9 bei Bedarf in
`settings\LuzLink.ini` unter `[ghost]` die Puppenwahl `puppet=0` verwenden. P1 bleibt der
Vergleich für die reine Position. Ein echtes zweites Spiel ist für A01 und A06 entbehrlich.

| Aktion | Lokale Erkennung | Darstellung beim Partner | Grenze |
|---|---|---|---|
| Hände hoch | Umschalt+F11 oder F4-Karte (Toggle) | Ein Auftrag, Dauer regelmäßig verlängert, gezieltes Ende | Dauer und Abbruch im Spiel prüfen |
| Telefon | Laufender Telefonauftrag oder aktives Handy | Telefonzustand + Auftrag auf der Puppe, sauberes Entfernen beim Ende (`_DESTROY_MOBILE_PHONE_FOR_PED`) | Gerät, Hand und Zustandswerte im Spiel prüfen (Probe-Log) |
| Sitzen oder Liegen | Aktiver Szenariopunkt mit Typ und Ort | Passenden freien Punkt suchen und dort Szenario starten (inkl. 500-ms-Prüflog) | Funktioniert nur für Handlungen, die VI als Szenario meldet |
| Tür | Türöffnung und gegebenenfalls Interaktionsobjekt | Zum passenden Objekt oder Ankerpunkt drehen (ohne Überschreiben durch Lauf-Heading) | Türbewegung und Griff fehlen |
| Gegenstand, etwa Kasse | Item-Auftrag, Zustandswert und Objekt (inkl. Fallback `_GET_ITEM_INTERACTION_ENTITY_FROM_PED`) | Zum passenden Objekt oder Ankerpunkt drehen (Probe-Log) | Erkennung der Kasse offen. Geld und Bestand gehören zu S6 |
| Geste aus einem Clip | Lokal eingetragenes Paar aus Dictionary und Clip | Optionaler Lade- und Abspielversuch | SDK-Aufruf experimentell, keine bestätigten Paare |

## Übertragung

Die Erkennung läuft bei der Abtastung der eigenen Figur. Gesten, die zwischen zwei Proben
beginnen und enden, können entgehen. Pro Probe gibt es eine dominante Pose. Hände, bekannte
Clips, Telefon, Szenario, Tür und Gegenstand werden in dieser Reihenfolge geprüft.
Sprung, Fall, Fahrzeuge, Tod und Zielen haben Vorrang. Während der Pose bleiben normale
Lauf- und Stillstehaufträge aus. Am Szenariopunkt übernimmt die lokale Animation die Position.

- Ein Wechsel bekommt eine neue laufende Nummer. Start, Ersatz und Ende (`Off`) gehen geordnet
  als `Ev::Animation` (10) über S1.2. Ein Wechsel enthält den vollständigen neuen Zustand.
- Solange eine Aktion anhält, folgt alle 400 ms eine vollständige Zustandsprobe `Msg::Animation`
  (8). Das sind höchstens 100 Nutzbytes pro Sekunde für eine unveränderte aktive Pose.
  Ohne Pose gibt es keinen laufenden Verkehr. Die Zustandsprobe nutzt den S1.8-Sendeschlüssel 5.
- Das Format belegt 40 Byte, als Ereignis 42. Nach dem Nachrichtentyp folgen Senderzeit und
  laufende Nummer (je 32 Bit), Pose (8), Schlüssel und Clip (je 32), Clip-Phase oder Objekt-ID (16), Objektmodell
  (64) und drei Zentimeterkoordinaten (je 32 Bit mit Vorzeichen). Lokale Handles und Zeiger
  verlassen den Prozess nie.
- Bis zu 64 Proben werden nach Senderzeit sortiert. Die Puppe wertet sie mit der Uhr ihrer
  Positionsdaten aus. Gleiche Zeitstempel mit älterer oder gleicher Nummer starten nichts erneut; eine
  streng neuere laufende Nummer am selben Zeitstempel ersetzt den Eintrag (so geht ein schnelles Ende nie
  verloren). Ein verlorener Beginn lässt sich aus der nächsten laufenden Probe rekonstruieren. Ohne Erneuerung
  endet die Darstellung nach 1.200 ms, bei gehaltenem Positionspuffer früher.
- Bei Pause, Verbindungswechsel, Körperübergabe und Neustart der Aufnahme wird der Puffer
  geleert. Beim Start einer Aufnahme während einer aktiven Pose erzwingt `forceRefresh()` sofort einen
  vollständigen Schlüsselzustand (A07). Vor dem Freigeben eines Körpers endet sein Auftrag. Hände und Telefon
  haben kurze erneuerbare Laufzeiten. Ein angefordertes Dictionary wird beim Ende oder bei Ladezeitüberschreitung freigegeben.
- F9 und Aufnahmen speichern die kompakte Zustandsform auch für Beginn und Ende. Alte Aufnahmen
  bleiben lesbar. Beide Netzpartner sollten denselben Build verwenden. Der ältere Leser kennt Typ 8 nicht.

## Weltbezug und S3.1

Ein Szenariopunkt muss beim Sender näher als 3 m liegen. Die Puppe sucht bei höchstens 2 m
Abstand nach demselben Typ und prüft auf Belegung und höchstens 50 cm Ortsabweichung.
Bei Objekten muss die lokale Suche innerhalb von 3 m zusätzlich das vollständige 64-Bit-Modell
und einen Ort im Abstand von höchstens 50 cm ergeben. Fehlt die Übereinstimmung, unterbleibt
die Ausrichtung. Bei bereits geteilten Objekten übernimmt der Sender die S3.1-ID aus
`SharedWorld::idOf`. Der Empfänger verwendet ausschließlich die sichtbare Bindung dieser ID
für Objekte oder Pickups. Bei einer fehlenden Bindung wird kein anderer Gegenstand ausgewählt.
Ohne ID bleibt die räumliche Suche bei identischen Nachbarn mehrdeutig. Beim Aufzeichnen wird
die sitzungsgebundene ID entfernt. Eine Animation beantragt keinen Besitz und ändert keinen
Weltzustand. Die tatsächliche Tür- oder Kassenaktion muss der jeweilige Besitzer ausführen.

## Clip-Katalog für die Forschung

In `[animation]` der LuzLink.ini können bis zu acht lokal ermittelte Zahlenpaare
`dict1`/`clip1` bis `dict8`/`clip8` stehen (dezimal oder hexadezimal mit `0x…`). Fehlende und Nullwerte sind deaktiviert.
Die Erkennung überträgt den normierten Fortschritt mit. Die Phase wird noch nicht auf der
Puppe eingestellt. Bei spätem Einstieg beginnt ein Clip daher gegebenenfalls von vorn.

`nodes=0` ist die Vorgabe. Bei `nodes=1` und lokal passendem Paar prüft die Puppe das Dictionary,
fordert es ohne Warteblock an und versucht höchstens eine Sekunde lang, den Clip zu starten.
Die Zuordnung von Animationsknoten und Abspielbefehl ist unbestätigt und kann instabil sein.
Vor Freigabe den [Forschungsplan](research/animationen.md) abarbeiten. Es sind keine geratenen
Hashwerte vorinstalliert.

## Reproduzieren

```powershell
cmake -S . -B build/gestures -G "Visual Studio 17 2022" -A x64
cmake --build build/gestures --config Release
powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/gestures
python -I tools/test-gestures.py build/gestures
```

Der Zusatztest startet zwei kurzlebige fakepeer-Prozesse auf einem freien lokalen Port und
wertet beide CSV-Protokolle aus. Für Sichtprüfung mit einem einzelnen Spiel startet
`build\Release\fakepeer.exe --listen --port 27324 --scenario gesture --pose cycle --seconds 120 --verbose`
einen Partner, der neben dem Spieler abwechselnd Hände hoch und Telefon durchläuft (Standard `--pose hands`:
alle sechs Sekunden für drei Sekunden Hände hoch; `--pose phone` testet gezielt das Telefon). Die vier
CSV-Spalten heißen `anim_in`, `anim_out`, `ev_anim_in` und `ev_anim_out` und erscheinen auch im F4-Diagnose-Tab.
