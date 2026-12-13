# S3.1 · Geteilte Entities

Entwurf vom 13.12.2026 für [Säule 3](masterplan.md). Die erste Abnahme ist ein einzelnes
Auto von fakepeer. Danach folgen Besitzwechsel, Distanz, Wiederbeitritt und Last.

## Verantwortung und Identität

- Die Engine kennt lokale 16-Byte-Referenzen. Ausschließlich der Adapter im Skript-Fiber
  übersetzt sie in Netz-IDs und zurück. Keine Adresse und kein Handle verlässt den Rechner.
- Jede Verbindung beginnt leer. Host und Gast vergeben fortlaufend IDs aus getrennten Hälften
  eines 16-Bit-Werts, 0 ist ungültig. Eine ID bleibt auch nach Übergabe dieselbe. Bis zum
  Verbindungswechsel gibt es keine Wiederverwendung einer gelöschten ID. Pro Ursprung höchstens
  64 Einträge, einschließlich vorübergehend ausgeblendeter. Bei Erschöpfung bleibt Neues lokal.
- Der Ursprung legt die ID fest. Der aktuelle Besitzer allein liest Physik und KI aus und darf
  Zustände, Ausblenden und Löschen senden. Die Gegenstelle hält eine Kopie. Nur explizit
  übernommene Dinge werden geteilt. Die Hauptfiguren und die Puppe bleiben im Figurenpfad.
  Keine Populationsübernahme (S3.3), keine Pickup-Belohnung, keine Missionslogik.
- Auf dem Draht stehen Art (Fahrzeug, Ped, Objekt, Pickup), 64-Bit-Modell, Erscheinung
  (Farbe/Variante) und Zustand. Ein Pickup ist zuerst eine sichtbare Objektkopie.
  Das SDK-Modellverzeichnis prüft vor dem Erzeugen Art und Schlüssel. Unbekannte Modelle,
  Hauptfiguren und ungesicherte Native-Signaturen werden nicht erzwungen.

## Nachrichten und Invarianten

| Nachricht | Transport | Wirkung |
|---|---|---|
| Create | zuverlässig | Vollbild mit Beschreibung und erster Probe. Nur aus fremdem ID-Bereich oder Wiederkehr einer bekannten Kopie |
| Hide | zuverlässig | Kopie entfernen, Bindung des Besitzers und Identität für Rückkehr behalten |
| Delete | zuverlässig | endgültig austragen, auch nach Hide |
| Ask / Deny | zuverlässig | Kopie bittet um Besitz, Besitzer kann ablehnen, etwa bei besetztem Fahrersitz |
| Give / Confirm | zuverlässig | letzter Stand vom bisherigen Besitzer, Übergang zur nächsten Epoche, Bestätigung vom neuen |
| Entity | neuester Zustand | ID, Epoche, Senderzeit, Position, Geschwindigkeit, Drehung und artspezifische Daten |

Eine Epoche wechselt bei Wiederkehr und Übergabe. Vor dem Create, nach Hide/Delete,
aus einer alten Epoche oder vom falschen Besitzer eintreffende Zustände sind wirkungslos.
Die letzte Probe im Give ist verbindlich. Der Geber stellt das Schreiben vor der Übergabe ein
und wartet auf Confirm. Nur der Anfragende kann Give annehmen. Es gibt keine einseitige
Rücknahme bei Paketverlust. Der zuverlässige Kanal wiederholt die Übergabe, ein Abbruch
beendet die Verbindung. Beim Wechsel der Uhr wird der Interpolationspuffer neu aufgebaut.

## Sichtbarkeit, Zeit und Aufwand

- Abstand zur **letzten Position des Empfängers**, in drei Dimensionen. Eintritt bis 140 m,
  Austritt über 150 m. Das 10-m-Band verhindert ständiges Anlegen und Löschen am Rand.
  Ohne Partnerposition kein erstes Create. Rückkehr erhält immer ein neues Vollbild.
- Je ID ein eigener Sendetermin und Schlüssel. Das bestehende S1.8 liefert Intervalle,
  Staufaktor, Priorität und Budget. Gefahrene Autos verwenden den Fahrzeugkanal, sonst
  nahe und ferne Dinge. Bei Hide, Delete und Give ausstehende Zustände der ID verwerfen.
  Unveränderte Dinge brauchen nur eine Auffrischung. Zustände sind selbständig decodierbar.
- Die Proben verwenden das Playout der Figur, Hermite-Interpolation, kurze Extrapolation
  und danach Stillstand. Gangart, Lenkung und Belegung gehören zur jeweiligen Probe.
  Die Puppe nutzt das gemeinsame Auto direkt. Es darf kein zweites Auto dafür entstehen.
  Geist und Aufnahmen behalten ihren bisherigen Fahrzeugpfad.
- Kopien beim Erzeugen als Mission-Entity markieren, über LuzHook verfolgen und gegen
  lokale KI und Schaden schützen. Pro Durchlauf höchstens ein wartender Spawn, bei
  Fehlschlag verzögert erneut versuchen. Beim Verlassen ausschließlich selbst erzeugte
  Kopien löschen. Fremde Originale und Fahrzeuge mit lokalem Spieler bleiben erhalten.
- Nach Verbindungswechsel alle fremden Kopien und alten Puffer verwerfen. Überlebende
  eigene Entities erneut anmelden und bei bekannter Partnerposition vollständig senden.
  Der Abzug umfasst die geteilten Dinge im Interessenbereich der laufenden Spielinstanz.
- S1.9 vergleicht Anzahl und stabilen Hash des aktiven Bestands in ID-Reihenfolge,
  einschließlich Modell, Besitzer und Epoche. Bewegliche Werte und lokale Handles gehören
  nicht in den Vergleich. Fehler beim tatsächlichen Erzeugen separat protokollieren.

## Abnahme

Offline beide Richtungen mit echter Link-Verbindung prüfen. Abdecken müssen wir getrennte
IDs, Kapazität, alle vier Arten, unvollständige und ungültige Daten, verspätete Zustände,
Übergabe und Ablehnung, Randflattern, Wiederaufbau, Hash, 50 Dinge sowie Verlust und Duplikate.
Anschließend zwei fakepeers über UDP. Sichtprüfung im Spiel getrennt in
[live-tests.md](live-tests.md) führen. Erst nach dieser Prüfung gilt der Punkt als bestätigt.
