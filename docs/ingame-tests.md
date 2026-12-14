# LuzLink 0.19.2 · Ingame-Tests zum Mitmachen

**[Ergebnis melden](https://github.com/acuteflower/luzlink/issues/new?template=playtest.md)** · [Offene Testberichte](https://github.com/acuteflower/luzlink/issues?q=is%3Aissue+is%3Aopen+%22%5BPlaytest%5D%22+in%3Atitle) · [Detailprotokoll](live-tests.md) · [Masterplan](masterplan.md) · [Build-Prüfung](release-checks.md)

**English** · Pick one test below. Every linked ID opens the original procedure and expected result in German. Report in English or German. Include the build, whether you used one or two PCs and what each player actually saw. **Offen** means unverified, **Nachtest** means retest, **Belegt** means a previous run passed in its stated setup. Start with **CH03** for text chat or **PR02** for interiors. A local companion test cannot confirm two-player behaviour.

Stand 14. Dezember 2026 · Windows x64 · VODKA · Spiel 1.0.2.1 (1794606036) · LuzHook (mit `0.19.x`-Update gebündelt) · Protokoll 5 · **LuzLink 0.19.2**.

[Fallindex](#vollständiger-fallindex) · [Mitmachen](#einen-test-übernehmen) · [Zwei-PC-Abnahme](#freigabe-auf-zwei-pcs) · [Handy (`0.19.2`), Fokusmenü, Karte & Preflight](#fokusmenü-karten-ui-und-vorab-checkliste-0150) · [Archiv](#frühere-ergebnisse-und-offene-forschung)

## Was zuerst geprüft werden muss

Im lokalen Spieltest (`0.14.0`) mit einem simulierten Mitspieler am 13. Dezember von 16:22 bis 16:50 traten vier Probleme auf. **Die technischen Korrekturen (`OV-24`–`OV-27`) stecken ab `0.15.0` im Build** (`FIX26` lief am 13.12. ab `19:02` 10 Minuten lokal ohne `PROF slow tick`), **offizielle Nachtests mit aktuellem Begleiter und zwei PCs stehen noch aus.** Die folgenden Werte sind Abnahmekriterien für den Nachtest:

| Priorität | Beobachtung | So prüft ihr die Korrektur | Bestanden, wenn … |
|---|---|---|---|
| **FIX27 · kritisch** | Die Anzeige beim Wiederbeleben blieb stehen. Steuerung blockiert. | Zuerst mit dem Testbegleiter automatisch helfen lassen. Danach auf zwei PCs die Hilfe einmal abschließen und einmal abbrechen. Nur mit gesichertem Teststand. | Nach rund 2 s steht die Figur mit 50 % Leben auf und ist steuerbar. Bei Abbruch endet das Warten spätestens 4 s nach Ablauf der Haltezeit. Beide Fälle getrennt melden. |
| **FIX24 · hoch** | Der Beifahrer öffnete die Tür und blieb davor stehen. | Fünf verschiedene Wagen nacheinander benutzen, darunter einen tiefen Sportwagen. Pro Versuch Einstieg, Sitz und Ausstieg beobachten. | Fünf von fünf Einstiegen enden auf dem Beifahrersitz. Niemand steht nach Abfahrt neben dem Auto. Bei Verzögerung Zeit bis zum Sitzen melden. |
| **FIX25 · hoch** | Der Partnerpunkt fehlte auf der Karte. | Bei 10, 80, 200 und über 350 Metern jeweils Minimap und Pausekarte prüfen. Danach Sitzung verlassen. Reload separat beim Testbegleiter prüfen. | Der Punkt folgt auf beiden Karten, erscheint genau einmal und verschwindet nach dem Verlassen oder Reload. |
| **FIX26 · hoch** | Im dichten Verkehr stieg die gemessene Zeit pro Plugin-Frame deutlich an. | Zwei Minuten verbunden im Stadtverkehr fahren. In F4 → Diagnose Zahl aktiver Fahrzeuge, Durchschnitt und Maximum festhalten. Zielauslastung 24/24. | Durchschnitt unter 1,0 ms, Maximum unter 2,5 ms und keine Meldung „PROF slow tick“. Bei geringerer Last als Teiltest kennzeichnen. |

FIX24–27 entsprechen OV-24–27. Sie überschneiden sich mit CP03, CH01, TR04 und CP04/C08. Ein früheres positives Ergebnis zu einem verwandten Test schließt diese Befunde nicht. **Bei blockierter Steuerung oder unerwartetem Speicherverhalten den Versuch beenden.** Keine Fortschrittsversuche mit dem einzigen Spielstand.

## Einen Test übernehmen

1. **Fall auswählen.** Suche unten nach der ID. Prüfe [vorhandene Berichte](https://github.com/acuteflower/luzlink/issues?q=is%3Aissue+Playtest). Ein unabhängiger zweiter Versuch ist willkommen. Für die ersten Tests braucht ihr keine Entwicklungsumgebung.
2. **Umgebung festhalten.** Beide Versionen und Installationswege notieren. Eigene Spielstände getrennt sichern. Ausschließlich vertrauenswürdige Partner einladen. Für Missions- und Transferprüfungen nur entbehrliche Testprofile nutzen.
3. **Auf beiden Seiten beobachten.** Eine Person führt die Aktion aus, die andere beschreibt das Ergebnis. Dann Rollen tauschen. Notieren, wann die Ansichten zum ersten Mal voneinander abweichen. Ein Lauf mit F9 ist eine lokale Wiedergabe. Ein Test mit `fakepeer` simuliert einen Netzwerkpartner. Nur zwei echte Spiele zählen als Zwei-PC-Test.
4. **Auch Erfolge melden.** Beispiel für einen Titel: `[Playtest] PR02 · 0.14.0 · 2 PCs · LAN`. Pro Fall bestanden, fehlgeschlagen, teilweise oder blockiert angeben. Eigene Screenshots nur mit Zustimmung beider Spieler und ohne Codes, Adressen, Kontonamen oder Chats. Keine Spielstände, Rohlogs oder Dumps posten.
5. **Status aktualisieren.** Per Pull Request in der passenden Zeile die ID, Version, Testart, Datum und den Issue-Link ergänzen. Ein Fehlversuch bleibt bis zum belegten Nachtest sichtbar. Bei unterschiedlichen Ergebnissen beide Umgebungen vermerken. Keine Änderung allein aufgrund eines erfolgreichen Builds.

### Drei kurze Einstiege

| Fall | Ablauf | Beobachtung |
|---|---|---|
| CH03 · Chat | Beide öffnen den Chat mit Y. Einer schreibt „Hallo äöü @€“, der andere antwortet. | Text und Sonderzeichen kommen einmal und in der richtigen Reihenfolge an. Nach dem Schließen ist die normale Steuerung zurück. |
| PR02 · Innenräume | Einer geht in einen Laden, der andere wartet draußen. Danach gemeinsam hinein und nacheinander wieder hinaus. | Vergleicht, wo der andere steht, wann er sichtbar ist und ob beim Wiedereintritt eine zweite Figur auftaucht. |
| CH10 · Bewegter Ping | Ein Spieler markiert mit B ein gemeinsames Auto. Der andere bewegt es und hält wieder an. | Der Marker bleibt auf beiden Bildschirmen am selben Fahrzeug. Unterschiede zwischen einer Markierung am Boden und am Auto notieren. |

## Freigabe auf zwei PCs

| Etappe | Noch benötigter Nachweis |
|---|---|
| A · Lokaler Spieltest | Die vier Nachtests oben, anschließend [Alltagstest 2.1–2.8](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L56-L69) und [Spezialszenarien 3A–3E](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L71-L79) mit dokumentiertem Ergebnis pro Abschnitt. |
| B · Neue Installation | IN02 mit einer Person, die das Paket noch nie installiert hat. Einladungscode, LAN, optional Discord-Anfrage, Direktbeitritt und Kaltstart separat protokollieren. F4, Rollen und Verlassen prüfen. |
| C · T42 | Nach den kritischen Nachtests 30 Minuten Freispiel mit zwei echten PCs. Gemeinsame Fahrt, Sitztausch, Trennung über 350 m, Treffen, Innenraum, Pause, Disconnect und Wiederbeitritt. Jeweils Host und Gast vergleichen. |
| D · Story | Auf gesicherten Profilen eine benannte Mission vom Start bis zum Abschluss spielen. Ziele, Dialoge, Cutscene, Figurenwechsel, Checkpoint und Neuladen dokumentieren. Beide lokalen Speicherstände nach dem Neustart kontrollieren. Pro Mission einen eigenen Bericht. |
| Kampagne | Jede weitere Mission, Verzweigung und Wiederaufnahme separat erfassen. Eine erfolgreich beendete Mission bestätigt nur den protokollierten Verlauf. |

## Vollständiger Fallindex

[Sitzung](#sitzung-und-frühere-tests) · [Bewegung](#bewegung) · [Welt](#gemeinsame-objekte) · [Fahrzeuge](#mitfahren) · [Hilfe](#niederschlag-und-hilfe) · [Überfälle](#überfälle) · [Profil](#koop-profil) · [Story](#story-und-spielstand) · [Chat](#karte-und-chat) · [Discord](#discord) · [Installation](#begleiter-abgleich-und-installation)

Die verlinkten IDs öffnen jeweils die **genaue Zeile mit Ablauf und Erwartung** im eingefrorenen [Detailprotokoll](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1). Dort genannte alte Versionsnummern und Build-Ordner gehören zum damaligen Versuch. Für neue Berichte auf beiden PCs denselben aktuellen Build verwenden. T42 beschreibt heute den Zwei-PC-Lauf oben.

**265 Detailfälle in 35 Gruppen** · 210 ausdrücklich offen, 11 ohne eingetragenes Ergebnis, 6 zur erneuten Sichtprüfung und 38 mit früherem bzw. aktuellem Erfolgsnachweis. Damit fehlen bei **227** Fällen vollständige positive Nachweise in dieser Liste. Die Zahlen zählen Prüfzeilen, keine einzigartigen Funktionen. Leere Ergebnisfelder zählen als offen. T75 und T83 enthalten jeweils einen späteren erfolgreichen Nachtest. Am `14.12.2026` vom Projektleiter im Spiel bestätigt: Vitalwerte (`V01–V05`), Fern-Streaming (`STREAM-ST01..04`), Eigenständigkeit (`PR02`, `PR04`), Randpfeile (`CH11`), Diagnose-Tab & Desync-Erkennung (`D01`, `D02`, `D04`, `RS01`, `RS02`) sowie 1-Klick-Skripte (`IN01`, `IN02`).

Die sechs alten ST-Nummern wurden zweimal vergeben. Beim Melden immer **STREAM-ST01…06** für Entfernung oder **STORY-ST01…06** für Spielstände verwenden. Die Zusatzprüfungen FIX24–27, Netzvarianten und Entwicklungsfälle stehen separat und fließen nicht in die 265 ein.

### Sitzung und frühere Tests

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [T63](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L96) | F4 und HUD | Nachtest |
| [T64](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L97) | Beitritt | Belegt |
| [T65](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L98) | Kanaltest | Belegt |
| [T66](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L99) | Controller | Offen |
| [T67](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L100) | Reload in Sitzung | Belegt |
| [T68](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L101) | Geist nach Neustart | Offen |
| [T69](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L102) | Gleiche Builds | Belegt |
| [T70](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L103) | Versionshinweise | Belegt |
| [T71](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L104) | Plugin abweisen | Belegt |
| [T72](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L105) | Build abweisen | Belegt |
| [T73](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L106) | Eigene Figur | Belegt |
| [T74](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L107) | Rollen beim Beitritt | Belegt |
| [T75](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L108) | Tausch in beide Richtungen | Belegt |
| [T76](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L109) | Solo-Wechsel abfangen | Offen |
| [T77](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L110) | Austritt | Belegt |
| [T78](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L111) | Partner pausiert | Belegt |
| [T78a](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L112) | Stillstand bei Pause | Offen |
| [T79](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L113) | Eigene Pause | Belegt |
| [T80](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L114) | Host kehrt zurück | Belegt |
| [T81](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L115) | Fortsetzen | Belegt |
| [T82](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L116) | Bewusst verlassen | Belegt |
| [T83](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L117) | Senderate erholt sich | Belegt |
| [T84](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L118) | Uploadgrenze | Belegt |
| [T85](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L119) | Fahrzeugmodell | Belegt |
| [T95](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L120) | Stimme | Nachtest → LK03 |
| [T96](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L121) | Wiederholte Sprache | Nachtest → LK03 |
| [T92](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L122) | Kopfbewegung | Nachtest → LK01/02 |
| [T93](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L123) | Blickkontakt | Nachtest → LK01/02 |
| [T94](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L124) | Blick im Auto | Nachtest → LK01/02 |
| [T62](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L125) | Übergangseffekte | Offen |
| [T42](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L126) | Zwei echte PCs | Offen |
| [T10b](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L127) | Autowechsel | Offen |
| [T19](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L128) | Lucia als Geist | Offen |
| [T13](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L129) | Entfernung beim Reload | Offen |
| [T11](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L130) | Schlechte Leitung | Offen |
| [T12](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L131) | Aufnahme abspielen | Offen |
| [T20](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L132) | Zehn Minuten Geist | Offen |

### Diagnose

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [D01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L144) | Statuswerte | Belegt |
| [D02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L145) | Abweichung erkennen | Belegt |
| [D03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L146) | Kurzer Ausfall | Offen |
| [D04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L147) | CSV | Belegt |
| [D05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L148) | Leitung simulieren | Offen |
| [D06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L149) | Szenarien | Offen |

### Einladungen

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [VB01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L158) | Code erstellen | Offen |
| [VB02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L159) | Code einfügen | Offen |
| [VB03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L160) | LAN | Offen |
| [VB04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L161) | Routerdiagnose | Offen |
| [VB05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L162) | Internetbeitritt | Offen |
| [VB06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L163) | Antwortcode | Offen |
| [VB07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L164) | Reload als Host | Offen |

### Spielfigur

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [T86](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L173) | Ausrüstung beim Wechsel | Offen |
| [T87](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L174) | Sitz behalten | Offen |
| [T88](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L175) | Zustand beim Austritt | Offen |
| [T89](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L176) | Tod | Offen |
| [T90](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L177) | Reload | Offen |
| [T91](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L178) | Manueller Spielstand | Offen |

### Bewegung

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [B01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L187) | Drehung | Offen |
| [B02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L188) | Sprung | Offen |
| [B03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L189) | Schwimmen | Offen |
| [B04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L190) | Ducken | Offen |
| [B04a](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L191) | Deckung | Offen |
| [B05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L192) | Sturz | Offen |
| [B05a](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L193) | Aufstehen | Offen |
| [B06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L194) | Leiter | Offen |
| [B07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L195) | Paketverlust | Offen |
| [B07a](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L196) | Wiedergabe | Offen |

### Gesten

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [A01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L206) | Hände heben | Offen |
| [A02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L207) | Telefon | Offen |
| [A03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L208) | Sitzen | Offen |
| [A04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L209) | Tür und Kasse | Offen |
| [A05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L210) | Abbruch | Offen |
| [A06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L211) | Gegenstelle | Offen |
| [A07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L212) | Aufnahme | Offen |
| [A08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L213) | Clip-Paar | Offen |

### Aussehen

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [O01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L223) | Zustandswechsel | Offen |
| [O02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L224) | Diagnose | Offen |
| [O03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L225) | Nässe | Offen |
| [O04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L226) | Umziehen | Offen |
| [O05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L227) | Tausch | Offen |
| [O06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L228) | Aufnahme | Offen |

### Vitalwerte

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [V01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L237) | Namensschild | Belegt |
| [V02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L238) | Statuskarte | Belegt |
| [V03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L239) | Echo | Belegt |
| [V04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L240) | Trefferanzeige | Belegt |
| [V05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L241) | Ausdauer | Belegt |
| [V06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L242) | Aufnahme | Offen |

### Gemeinsame Objekte

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [E01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L252) | Erzeugen | Offen |
| [E02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L253) | Fahrer übernimmt | Offen |
| [E03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L254) | Entfernung | Offen |
| [E04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L255) | Mehrere Objekte | Offen |
| [E05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L256) | Menschenmenge | Offen |
| [E06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L257) | Diagnose | Offen |
| [E07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L258) | Wiederbeitritt | Offen |
| [E08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L259) | Übergabe | Offen |
| [E09](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L260) | Fahrzeugdetails | Offen |
| [E10](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L261) | Zähler | Offen |
| [E11](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L262) | Passanten | Offen |
| [E12](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L263) | Mission | Offen |

### Verkehr

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [TR01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L272) | Population | Offen |
| [TR02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L273) | Übernahme | Offen |
| [TR03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L274) | Trennungsabstand | Offen |
| [TR04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L275) | Bandbreite | Offen · FIX26 |
| [TR05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L276) | Zwei PCs | Offen |
| [TR06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L277) | Reload | Offen |

### Fahndung

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [W01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L283) | Sterne in der Nähe | Offen |
| [W02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L284) | Große Distanz | Offen |
| [W03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L285) | Host | Offen |
| [W04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L286) | Trennung | Offen |
| [W05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L287) | Polizei | Offen |
| [W06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L288) | Einstellungen | Offen |

### Türen und Gegenstände

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [WP01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L294) | Türzustand | Offen |
| [WP02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L295) | Schranke | Offen |
| [WP03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L296) | Wiederbeitritt | Offen |
| [WP04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L297) | Einsammeln | Offen |
| [WP05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L298) | Gleichzeitige Nutzung | Offen |
| [WP06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L299) | Einstellungen | Offen |

### Weltereignisse

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [EX01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L305) | Effekte | Offen |
| [EX02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L306) | Zähler | Offen |
| [EX03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L307) | Fahrzeugzustand | Offen |
| [EX04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L308) | Optionale Einstellungen | Offen |

### Tiere

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [AN01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L314) | Erzeugung | Offen |
| [AN02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L315) | Zwei PCs | Offen |
| [AN03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L316) | Zustandsänderung | Offen |

### Weltzustand

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [WS01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L322) | Gebiete | Offen |
| [WS02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L323) | Reload | Offen |
| [WS03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L324) | Innenräume | Offen |
| [WS04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L325) | Diagnose | Offen |

### Entfernung und Streaming

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [STREAM-ST01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L331) | Nah und fern | Belegt |
| [STREAM-ST02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L332) | Zum Partner | Belegt |
| [STREAM-ST03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L333) | Distanzwechsel | Belegt |
| [STREAM-ST04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L334) | Über 350 m | Belegt |
| [STREAM-ST05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L335) | Reload | Offen |
| [STREAM-ST06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L336) | CSV | Offen |

### Mitfahren

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [VH01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L345) | Einsteigen | Offen |
| [VH02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L346) | Beifahreransicht | Offen |
| [VH03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L347) | Sitztausch | Offen |
| [VH04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L348) | Leerer Fahrersitz | Offen |
| [VH05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L349) | Volles Auto | Offen |
| [VH06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L350) | Diagnose | Offen |

### Fahrzeugdetails

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [VD01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L356) | Darstellung | Offen |
| [VD02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L357) | Schaden | Offen |
| [VD03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L358) | Lack und Tuning | Offen |
| [VD04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L359) | Licht und Hupe | Offen |
| [VD05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L360) | Fahrzeugtypen | Offen |
| [VD06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L361) | Diagnose | Offen |

### Fahrzeuge und Besitz

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [VH07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L370) | Eigenes Auto | Offen |
| [VH08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L371) | Profil | Offen |
| [VH09](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L372) | Zurückholen | Offen |
| [VH10](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L373) | Übernahme | Offen |
| [VH11](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L374) | Straßenverkehr | Offen |
| [VH12](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L375) | Diagnose | Offen |
| [VH13](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L376) | Blockierte Tür | Offen |
| [VH14](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L377) | Motorrad und Cabrio | Offen |
| [VH15](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L378) | Radio | Offen |
| [VH16](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L379) | Anhänger | Offen |

### Kampfanimationen

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [KA01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L389) | Darstellung | Offen |
| [KA02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L390) | Effekte | Offen |
| [KA03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L391) | Bewegung | Offen |
| [KA04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L392) | Flugbahn | Offen |
| [KA05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L393) | Gegenstelle | Offen |
| [KA06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L394) | Optionen | Offen |
| [KA07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L395) | Beifahreransicht | Offen |

### Treffer und Nahkampf

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [C01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L404) | Animationen | Offen |
| [C02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L405) | Fahrzeugzustand | Offen |
| [C03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L406) | Spielerschaden | Offen |
| [C04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L407) | NPC-Zustand | Offen |
| [C05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L408) | Zähler | Offen |
| [C06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L409) | Diagnose | Offen |

### Niederschlag und Hilfe

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [C07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L418) | Partner am Boden | Offen |
| [C08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L419) | Hilfe auf zwei PCs | Offen · FIX27 |
| [C09](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L420) | Respawn | Offen |
| [C10](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L421) | Beide am Boden | Offen |
| [C11](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L422) | Animationswechsel | Offen |
| [C12](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L423) | Diagnose | Offen |

### Überfälle

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [RB01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L432) | Simulation | Offen |
| [RB02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L433) | Laden | Offen |
| [RB03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L434) | NPC-Reaktion | Offen |
| [RB04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L435) | Geteilte Beute | Offen |
| [RB05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L436) | Flucht | Offen |
| [RB06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L437) | Diagnose | Offen |

### Koop-Profil

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [EC01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L446) | Simulation | Offen |
| [EC02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L447) | Gastkonto | Offen |
| [EC03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L448) | Geld senden | Offen |
| [EC04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L449) | Unterkunft | Offen |
| [EC05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L450) | Garage | Offen |
| [EC06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L451) | Inventar | Offen |
| [EC07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L452) | Übergabe | Offen |
| [EC08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L453) | Diagnose | Offen |

### Einkaufen

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [LA01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L463) | Simulation | Offen |
| [LA02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L464) | Schnellkauf | Offen |
| [LA03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L465) | Ladenausstattung | Offen |
| [LA04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L466) | Werkstatt | Offen |
| [LA05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L467) | Gemeinsam schlafen | Offen |
| [LA06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L468) | Tuning speichern | Offen |

### Story und Spielstand

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [STORY-ST01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L476) | Angebot annehmen | Offen |
| [STORY-ST02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L477) | Testprofile | Offen |
| [STORY-ST03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L478) | Transferabbruch | Offen |
| [STORY-ST04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L479) | Erzwungener Wechsel | Offen |
| [STORY-ST05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L480) | Figurenrad | Offen |
| [STORY-ST06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L481) | Verbindungsabbruch | Offen |

### Missionsbeginn

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [M01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L490) | Startsignal | Offen |
| [M02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L491) | Einladung | Offen |
| [M03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L492) | Gastzustand | Offen |
| [M04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L493) | Manueller Start | Offen |
| [M05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L494) | Echte Mission | Offen |
| [M06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L495) | Diagnose | Offen |

### Story-Koop

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [SC01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L504) | Simulation | Offen |
| [SC02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L505) | Autosave-Schutz | Offen |
| [SC03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L506) | Regie übernimmt | Offen |
| [SC04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L507) | Zwischensequenz | Offen |
| [SC05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L508) | Ziele | Offen |
| [SC06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L509) | Zuschauerkamera | Offen |

### Dialoge und Checkpoints

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [DG01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L518) | Simulation | Offen |
| [DG02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L519) | Dialog und Sprache | Offen |
| [DG03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L520) | Handyanruf | Offen |
| [DG04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L521) | Checkpoint | Offen |
| [DG05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L522) | Speicherrechte | Offen |
| [DG06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L523) | Entfernte Figuren | Offen |
| [DG07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L524) | Figurenrad | Offen |
| [DG08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L525) | Diagnose | Offen |

### Innenräume und Nebenaktivitäten

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [PR01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L534) | Simulation | Offen |
| [PR02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L535) | Verschiedene Innenräume | Belegt |
| [PR03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L536) | Übergänge | Offen |
| [PR04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L537) | Parallele Aktivitäten | Belegt |
| [PR05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L538) | Einladung | Offen |
| [PR06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L539) | Diagnose | Offen |

### Karte und Chat

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [CH01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L548) | Partnerpunkt | Offen · FIX25 |
| [CH02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L549) | Nachrichten | Offen |
| [CH03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L550) | Sonderzeichen | Offen |
| [CH04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L551) | Abbruch | Offen |
| [CH05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L552) | Wegpunkt | Offen |
| [CH06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L553) | Vitalanzeige | Offen |
| [CH07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L554) | Fernanzeige | Offen |
| [CH08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L555) | Verlassen | Offen |
| [CH09](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L556) | 3D-Ping | Offen |
| [CH10](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L557) | Bewegtes Ziel | Offen |
| [CH11](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L558) | Randpfeil | Belegt |
| [CH12](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L559) | Diagnose | Offen |

### Übergänge

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [FX01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L568) | Vorschau | Offen |
| [FX02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L569) | Filter | Offen |
| [FX03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L570) | Kamera | Offen |
| [FX04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L571) | Einblenden | Offen |
| [FX05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L572) | Rückkehr | Offen |
| [FX06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L573) | Reload | Offen |

### Discord

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [DC01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L582) | Verbindung | Offen |
| [DC02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L583) | Anzeige | Offen |
| [DC03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L584) | Aktivität | Offen |
| [DC04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L585) | Einladung | Offen |
| [DC05](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L586) | Beitrittsanfrage | Offen |
| [DC06](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L587) | Direktbeitritt | Offen |
| [DC07](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L588) | Kaltstart | Offen |
| [DC08](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L589) | Datenschutz | Offen |

### Blick, Stimme und Wechsel

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [LK01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L598) | Augenkontakt | Offen |
| [LK02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L599) | Blickpriorität | Offen |
| [LK03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L600) | Stimme | Offen |
| [ST81](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L601) | Spielstand aktivieren | Offen |
| [ST85](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L602) | Figurenwechsel | Offen |

### Begleiter, Abgleich und Installation

| Test und Prüfschritte | Prüfthema | Stand |
|---|---|---|
| [CP01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L611) | Nahbereich | Offen |
| [CP02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L612) | Nachlaufen | Offen |
| [CP03](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L613) | Beifahrer | Offen · FIX24 |
| [CP04](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L614) | Automatische Hilfe | Offen · FIX27 |
| [RS01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L615) | Automatische Korrektur | Belegt |
| [RS02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L616) | Manueller Abgleich | Belegt |
| [IN01](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L617) | Testinstallation | Belegt |
| [IN02](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L618) | Partner-ZIP | Belegt |

## Zusätzliche Netztests und frühere Planungs-IDs

Diese Varianten bleiben für neue Berichte getrennt. Sie überschneiden sich mit dem Fallindex. Für sie ist im [alten Netzplan](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L648-L656) keine eigene Ergebnis-Spalte vorhanden.

| ID | Offener Versuch | Erwartung |
|---|---|---|
| N01 | Lokaler UDP-Rundlauf | Lokale Gegenstelle antwortet, Status und Messwerte stimmen. |
| N02 | Zwei PCs im selben LAN | Host sichtbar, Beitritt erfolgreich, beide Figuren sichtbar. |
| N03 | Zwei PCs über Tailscale | Gleicher Ablauf wie N02, Verbindungsart getrennt angeben. |
| N04 | Spieler beendet das Spiel und kehrt zurück | Figur verschwindet und erscheint genau einmal wieder. |
| N05 | Nur einer pausiert | Pause wird angezeigt, nach Rückkehr stimmen Position und Steuerung. |

[Frühere Sammelziele](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L658-L674) werden über die heutigen Fälle geprüft. F01–F06 betreffen Mitfahrt, Karte, Zeit und Wetter, Treffen, Chat und Dauerlauf. K01–K05 gehören zu Darstellung, Treffern, Hilfe und Fahndung. S01–S08 betreffen Figuren, Speichern, Wechsel, Missionen, Gastschutz und den vollständigen Missionslauf. Für Zeit und Wetter zusätzlich auf beiden PCs zur selben Spielminute Uhr und Himmel vergleichen, auch nach erneutem Beitritt.

<a name="fokusmenü-karten-ui-und-vorab-checkliste-0150"></a>

## Handy-Brücke (`0.16.0`), Fokusmenü, Karten-UI und Vorab-Checkliste

Ab **LuzLink `0.15.0`** (`IN14`, `UI16`, `PF01`) bzw. **`0.16.0`** (`PT15`) im Build enthalten und offline getestet; Live-Bestätigung im Spiel und auf zwei PCs noch offen ([Details in live-tests.md](live-tests.md)):

| ID | Bereich & Versuch | Erwartung | Stand |
|---|---|---|---|
| PT15-01 | Smartphone öffnen → Kacheln & nativen `BuckMe`-Banner prüfen (`S15.2`). | `LuzLink`- (mit rotem Badge) & `LuzMenu`-Kachel sichtbar; im `BuckMe` erscheint violettes Koop-Banner, `L` öffnet 3-Tab-App. | Offen |
| PT15-02 | Kartenweit per `BuckMe` Geld senden + `$0`-Empfänger-Gegenprobe (`S15.3`). | `bank_checking` sauber verbucht; ohne Konto automatisch Fallback ins Bargeld (`pocket`) — `0 $` Verlust. | Offen |
| PT15-03 | `< 6 m` Bargeld übergeben & Waffe inkl. Aufsätzen/Munition übertragen (`S15.4`). | Waffe wechselt atomar inkl. Aufsätzen & Munition beim Bestätigen (`0` Native-Faults, `0` Dupe); Distanzcheck greift. | Offen |
| PT15-04..06 | Ablehnung/Timeout/Disconnect-Rollback, Eingabesperre, `Einfg`-Reload & `diag-*.txt` (`S15.1`/`S15.6`). | Vollständige Rückbuchung (auch über `phonetrade_ledger.bin`), kein Eingabeleck, CSV `ev_phonetrade_in/out` & `436/436` `i18n.de`. | Offen |
| IN14-01 | Zu Fuß aus `< 3,5 m` den Partner mit `RMB` / `LT` anvisieren. | Ohne Anvisieren kein ungefragtes Eckmenü; beim Anvisieren verschwinden `TALK`/`TAUNT` (`CInteractionManager`), Luz-HUD-Aktionen erscheinen sauber über `JASON/LUCIA` und Null-Lag-Kopfschild klebt flüssig über dem Partner. | Offen |
| IN14-02 | Tausch halten, anschließend grüßen (`Q`/`A`) und `500 $` übertragen (`G`/`X`). | Fortschritt sichtbar, Rollen wechseln, Gruß erscheint beim Gegenüber und Geld wird exakt verbucht. | Offen |
| IN14-03 | Zweite Seite öffnen, Aktion beginnen, Abstand `> 4 m` erhöhen; danach hilfsbedürftigen Partner fokussieren. | Halten bricht ab, Wiederbeleben rückt an Stelle 1. | Offen |
| IN14-04 | Im selben Wagen über 1-Zeilen-Auto-Pille Sitze tauschen (`T`); Begleiter warten/folgen schalten. | Kompakte Pille im Auto, richtiger Sitzwechsel & klarer Begleiter-Befehl. | Offen |
| IN14-05 | Mitten im Menü zwischen Tastatur und Controller wechseln. | Symbole passen zur Eingabe, keine doppelte Spielaktion. | Offen |
| IN14-06 | Mit aktivem Menü `Einfg` neu laden; Diagnose & deutsche Beschriftungen prüfen. | Keine verwaisten Prompts (`_MODIFY_PLAYER_UI_PROMPT` sauber zurück), Zähler & Bericht vorhanden. | Offen |
| UI16-01 | Host und Gast setzen getrennte Wegpunkte auf Karte & Minimap (`S16.1`). | Beide Wegpunkte gleichzeitig sichtbar; kein Überschreiben auf der Gegenseite. | Offen |
| UI16-02..03 | Als Beifahrer beim Fahrer mit Wegpunkt einsteigen; einmal mitfahren, einmal eigenen neuen Wegpunkt setzen (`S16.2`). | Übernahme der Fahrer-Route mit Navi-Pille & Rückkehr des eigenen Ziels nach Ausstieg; manuell neu gesetzter Beifahrer-Punkt bleibt erhalten. | Offen |
| UI16-04..07 | Pause-Karte (`Esc` / `M`) öffnen, auf Partner-Dot & Ziel-Dot klicken (`S16.3`/`S16.4`). | Koop-HUD blendet auf der Karte aus, Hover-Infokarte erscheint, 1× Klick setzt Live-Folgewegpunkt bzw. übernimmt Ziel (`Einfg`-sicher). | Offen |
| PF01 | Vor dem ersten Verbinden **Vorab-Checkliste (`Preflight`)** testen: Schnellspeichern, Backup & optionaler 2-Stufen-Unlock. | Speicherwarnung, Schnellspeicher-Status (`_QUEUE_SAVEGAME_OPERATION`), Backup in `mods\Luz\backups` und `Einfg`-Cleanup sauber. | Teilbelegt lokal |

## Frühere Ergebnisse und offene Forschung

[Archiv mit 47 Ergebniszeilen](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L678-L728) · [Technische Ausgangsprüfung](https://github.com/acuteflower/luzlink/blob/14df9211596f0dddb13230221f030b9c406958ff/docs/live-tests.md?plain=1#L43-L54) · [Forschungsfragen](masterplan.md). Im Archiv stehen teilweise mehrere Versuchsnummern in einer Zeile. Die Ergebnisse reichen von einzelnen Engine-Beobachtungen bis zu früheren lokalen Sitzungen. Sie sind getrennt von den aktuellen Freigabekriterien zu lesen.

Für Entwickler bleiben die Übergangseffekte (F1), Laden nach dem Figurenwechsel (F2), Ladenabläufe und Konten (F3, F7, F8), Aktivierung eines übertragenen Spielstands (F9), Missionsregie und Figurenwechsel (F10–F12), Fokusmenü (F13) und Kartensymbole (F14) zu prüfen. Für die Spielerabnahme zählen sichtbare Ergebnisse und reproduzierbare Schritte.

## Ergebnisprotokoll

Neue bestätigte Berichte mit Datum, Fall-ID, Build, Testart und Quelle hier ergänzen. Für jeden Lauf die Einstufung im Fallindex und die Summen oben gemeinsam aktualisieren. Erst nach einem erfolgreichen Nachtest einen bekannten Fehler schließen.

| Datum | Fall | Build und Umgebung | Ergebnis | Nachweis |
|---|---|---|---|---|
| 13.12.2026 | FIX24–FIX27 | 0.14.0 · ein PC mit Testbegleiter | Vier Befunde, Nachtests offen | [Beobachtungen und Kriterien](#was-zuerst-geprüft-werden-muss) |
| 13.12.2026 | FIX26 / PF01 | 0.14.0 (`build/s14_hud` + `LuzHook.dll` neu) · ein PC lokal (19:02–19:12) | 10 min stabil ohne `PROF slow tick` / Fault; `Preflight` Quicksave/Backup/Unlock liefen lokal durch (2-PC- & `fakepeer`-Nachtest für `0.15.0` offen) | [LuzHook.log-Prüfung (`19:08`/`19:18`)](overseer.md) |
| 14.12.2026 | V01–V05, STREAM-ST01..04, PR02/PR04, CH11, D01/D02/D04, RS01/RS02, IN01/IN02 | bis `0.19.1` · bestätigte Live-Läufe | Durch Projektleiter bestätigt: Leben/Rüstung/Ausdauer/Tod-Anzeigen, Entfernungs-Streaming weit auseinander, getrennte Innenräume/Nebenaktivitäten, Bildschirmrand-Pfeile, Diagnose-Tab & Desync-Erkennung/Resync sowie 1-Klick-Install/Update/Uninstall-Skripte (`PT15`, `IN14`, `UI16`, `R1–R12` & `FIX24–27` weiter offen) | Projektleiter-Abnahme (`0.19.1`) |
