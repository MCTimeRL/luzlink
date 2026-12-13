# S1.2: Der Kanal (LuzLink-Protokoll 4)

Stand 2026-12-12, LuzLink 0.6.0. Masterplan: [masterplan.md](masterplan.md) S1.2. Code: `core/include/luzlink/link.h`,
`core/include/luzlink/crypto.h`, `core/include/luzlink/events.h`, Tests: `tests/coretest.cpp` (testCrypto, testChannel…).

## 1. Ziele

| Ziel | Heißt konkret |
|---|---|
| **Sicher** | Alles nach dem Handshake ist **verschlüsselt und echt** (AES-256-GCM). Wer mitliest, sieht nur Rauschen. Wer Pakete fälscht, verändert oder wiederholt, wird verworfen. Ein Fremder kann sich nicht in eine laufende Sitzung drängen. Jede Sitzung hat neue Schlüssel (Forward Secrecy). |
| **Zuverlässig** | Ereignisse kommen **genau einmal und in Reihenfolge** an, auch bei 30 % Verlust, vertauschten oder doppelten Paketen. Große Nachrichten (bis 256 KB, später ein Spielstand in Teilen) werden zerlegt und wieder zusammengesetzt. |
| **Schnell** | Kein Warten auf einen Takt: Was in einem Frame gesendet wird, geht **am Ende desselben Frames** raus, Zustände und Ereignisse zusammen in einem Paket. Verlorenes wird nach etwa **einer Rundlaufzeit** neu gesendet, nicht nach einem festen Timeout. Kein Kopf-der-Schlange-Stau für Zustände: Sie bleiben unzuverlässig, nur das Neueste zählt. |
| **Modern** | Ein Ansatz wie bei QUIC und aktuellen Spiele-Netzcodes: Ephemeres ECDH, HKDF, AEAD, Paketnummern statt Byte-Strom, Acks mit Bitfeld, RTT-Schätzung nach RFC 6298, Replay-Fenster. Alles mit Windows-Bordmitteln (CNG/BCrypt), **ohne fremde Bibliothek**. |
| **Sichtbar** | Ping, Verlust, Datenrate, Ereignisse in der Leitung und ein **Sicherheitscode** zum Vergleichen stehen in der F4-Karte. |

## 2. Handshake

```
Gast                                                Host
 │  Hello  {magic, Protokoll, Session, Build, LuzHook,        │
 │          Figur, Name, öffentlicher Schlüssel G, Nonce Ng} │
 │ ────────────────────────────────────────────────────────▶ │  (alle 0,5 s, bis Antwort)
 │                                                          │  prüft Protokoll und Build: sonst Refuse
 │  Welcome {dasselbe für den Host: H, Nh}                   │  leitet die Schlüssel ab
 │ ◀──────────────────────────────────────────────────────── │
 │  leitet die Schlüssel ab                                  │
 │  Data (Ping), verschlüsselt ───────────────────────────▶ │  entschlüsselt: verbunden
 │ ◀────────────────────────────── Data (Pong), verschlüsselt │
 │  verbunden                                                │
```

- **Schlüsseltausch:** ECDH auf P-256, beide Schlüsselpaare frisch pro Sitzung (Forward Secrecy).
- **Ableitung:** HKDF-SHA256. Salt = Ng ‖ Nh. Info = „LuzLink 4“ ‖ SHA-256(Hello ‖ Welcome). So sind alle Felder
  des Handshakes (Build, Figur, Name) mit den Schlüsseln verbunden. Wer eins ändert, bekommt falsche Schlüssel.
- Heraus kommen: ein Schlüssel Gast→Host, ein Schlüssel Host→Gast (je 32 Byte), zwei Nonce-Präfixe (je 4 Byte),
  der **Sicherheitscode** (6 Ziffern) und die Verbindungs-ID.
- **Schlüsselbestätigung:** Erst wenn ein verschlüsseltes Paket der anderen Seite echt entschlüsselt wird, gilt die
  Verbindung als steht. Ein Angreifer ohne Schlüssel kommt nie bis „verbunden“. Der private Schlüssel wird gleich
  nach der Ableitung gelöscht.
- **Ältere LuzLinks** (vor 0.6.0) bekommen ihre eigene Hello-Form mit Protokoll 4 zurück und zeigen „anderes
  Protokoll“.
- **Sicherheitscode:** Beide sehen in der Karte dieselben 6 Ziffern (z. B. `482 913`). Vergleicht ihr sie (Discord,
  Telefon), ist sicher, dass niemand dazwischen sitzt (Man-in-the-Middle). Das Prinzip ist das von Signal und
  WhatsApp.
- **Abweisen** (Refuse, unverschlüsselt) mit Grund: anderes Protokoll, anderer Spiel-Build, schon jemand verbunden.
- **Wiederholte Hellos** (verlorenes Welcome) bekommen dasselbe Welcome noch einmal, ohne neue Schlüssel. Eine neue
  Session-Nummer (der Gast hat neu gestartet) heißt neuer Handshake.
- **Schutz:** höchstens 8 Handshakes pro Sekunde (ECDH kostet Rechenzeit). Während eine Verbindung steht, werden
  fremde Hellos ignoriert.

## 3. Pakete

```
Data-Paket:  [Typ 1][Verbindungs-ID 4][Paketnummer 8]  │ AES-256-GCM( Inhalt ) │ [Tag 16]
             └──── Klartext, als AAD mit geprüft ────┘

Inhalt:      [Ack 8][Ack-Bits 16] dann Stücke:
               1 State   [Länge 2][Nachricht]                      unzuverlässig (Figur, Auto, Kampf)
               2 Event   [Nr 4][Flags 1][Länge 2][Daten]           zuverlässig, geordnet; Flag 1: es folgt mehr
               4 Bye                                               Verlassen
               5 Ping    [Zeit 4]   6 Pong [Zeit 4]                Keep-alive, RTT ohne Ereignisse
```

- **Nonce** = Präfix der Richtung (4) ‖ Paketnummer (8). Sie ist nie zweimal gleich, denn Nummern steigen nur, und
  jede Richtung hat eigenen Schlüssel und Präfix.
- **Replay-Fenster:** 128 Pakete. Älteres oder schon Gesehenes wird verworfen, und zwar erst *nach* der Prüfung des
  Tags, damit gefälschte Pakete das Fenster nicht verschieben.
- **Größe:** Höchstens 1200 Byte pro Paket (passt in jede MTU, auch über Tailscale/WireGuard).

## 4. Zuverlässigkeit

- Jedes Paket trägt **Ack** (die höchste empfangene Paketnummer) und **128 Ack-Bits** (die 128 davor). Ein Ack kommt so
  mehrfach an, auch wenn Pakete verloren gehen.
- Der Sender merkt sich pro Paket, welche Ereignisse drin waren. Ist das Paket bestätigt, sind sie es auch.
- **Neu senden:** nach RTO = SRTT + 4 · RTTVAR (RFC 6298), mindestens 30 ms, höchstens 1 s, mit Verdopplung bei
  erneutem Verlust. Dazu **schnelles Neusenden**: Wird ein Paket bestätigt, das 3 Nummern nach einem unbestätigten
  kam, und ist das ältere schon länger als 9/8 der Rundlaufzeit unterwegs, gilt es als verloren, und seine
  Ereignisse gehen sofort neu raus (wie bei QUIC; nur überholte Pakete zählen so nicht als verloren).
- **Reihenfolge:** Ereignisse haben fortlaufende Nummern. Der Empfänger liefert sie nur in Reihenfolge aus und puffert
  vorausgeeilte (bis 4096). Doppelte werden verworfen.
- **Zerlegen:** Nachrichten über 1000 Byte werden in Teile mit „es folgt mehr“ zerlegt und beim Empfänger
  zusammengesetzt (höchstens 256 KB).
- **Fluss:** Höchstens 96 unbestätigte Ereignis-Teile gleichzeitig unterwegs (die 128 Ack-Bits decken sie ab), der
  Rest wartet in der Schlange.
- **Ping:** Ist 100 ms lang nichts gesendet worden, geht ein Ping raus. So bleiben Ack, RTT und Keep-alive frisch.
  5 s Stille heißt die Verbindung ist verloren.

## 5. Ereignisse im Spiel (Msg::Event, 0.6.0)

| Ereignis | Wofür |
|---|---|
| `Profile` | Name, Figur, Version. Kommt beim Verbinden und bei Änderung. Die Karte zeigt den Namen des anderen. |
| `World` (jetzt zuverlässig bei Änderung) | Wetterwechsel des Hosts kommt garantiert an. Die Uhr läuft daneben als Zustand weiter. |
| `Animation` (Ev 10) | [S2.4](animationen.md) · Beginn, Wechsel und Ende mit Senderzeit und laufender Nummer. Eine aktive Pose wird zusätzlich als Zustand (Msg 8) alle 400 ms aufgefrischt. |
| `Motion` (8) | [S2.3](bewegung.md) · Vollständige Ped-Probe beim Wechsel einer Sonderbewegung. Der Zeitstempel dient auch zum Erkennen von Duplikaten. |
| `Probe` und `ProbeEcho` | **Kanal-Test** aus der Karte: 200 Ereignisse plus eine 64-KB-Nachricht hin und zurück. Gemessen wird, ob alles vollständig und in Reihenfolge ankam und wie lange es dauerte. |
| `Notice` | Kurzmeldung an den anderen (erscheint im Luz-Feed). Grundlage für Chat (S10.5). |

## 6. Die F4-Karte im Luz-Design

LuzLink zeichnet jetzt mit **luzui**, demselben Baukasten wie Luz (F3) und LuzMenu (F2): nachtblaue Glaskarte,
Neon-„luz“, Skyline im Kopf, Tabs mit Symbolen, heller Auswahlbalken, Detailbereich und Tastenhinweise. Es ist
**eine Karte zur Zeit**: Öffnet man Luz oder LuzMenu, schließt LuzLink (CardLock 3).

| Tab | Zeilen |
|---|---|
| **Sitzung** | Hosten · Beitreten (Adressfeld) · Zuletzt: … · Zu Jason/Lucia fliegen · Verlassen. Im Abschnitt „Deine Adressen“ jede Adresse mit Port (Tailscale, LAN). |
| **Verbindung** | Status mit Partner, Name und Figur · **Ping** mit Balken · Verlust · Hoch/Runter (kB/s) · Ereignisse in der Leitung, neu gesendete · **Verschlüsselung** (AES-256-GCM, P-256) · **Sicherheitscode** · **Kanal-Test**. |
| **Einstellungen** | Dein Name · Port · Statusanzeige an/aus · Namensschild an/aus. Geschrieben in `settings\LuzLink.ini`. |

- **Kopf rechts:** ein Punkt in der Farbe des Zustands (mintgrün verbunden, Bernstein wartend, Koralle abgewiesen)
  und der Ping.
- **Detailbereich:** Was die Zeile tut, für die Verbindung die Zahlen im Klartext („17 ms, kein Verlust in den letzten
  10 s“).
- **Bei geschlossener Karte:** eine kleine Statuspille oben rechts (Partner, Ping, Qualität) statt des alten
  Textfelds, und das **Namensschild** über dem anderen im Luz-Stil (Name, Entfernung).
- **Meldungen** (beigetreten, verloren, abgewiesen, Test fertig) gehen in den Luz-Feed und erscheinen wie alle
  Luz-Meldungen.
- **Bedienung** wie in Luz/LuzMenu: ↑↓ oder Num 8/2, Bild↑/↓ oder Num 7/9 für Tabs, Enter oder Num 5 wählt, Esc oder
  Num 0 zurück und schließt. Im Adressfeld wird getippt, Strg+V fügt ein. Pad: Steuerkreuz, A, B, LB/RB.

## 7. Prüfen

- **Offline (coretest):** Testvektoren für AES-GCM (NIST), HMAC-SHA256 (RFC 4231) und HKDF (RFC 5869).
  - Handshake mit Ablehnung und Neustart.
  - Fälschungen: ein Bit kippen, falscher Schlüssel, Replay, fremde Verbindungs-ID.
  - 1000 Ereignisse über eine Leitung mit 30 % Verlust, Vertauschung und Verdopplung: alle da, in Reihenfolge, genau
    einmal.
  - 256-KB-Nachricht in Teilen.
  - Zeit bis zur Zustellung bei Verlust.
- **Im Spiel (live-tests.md T63–T65):** Beitreten zum fakepeer über den neuen Kanal, die Karte ansehen, den Kanal-Test
  laufen lassen, Sicherheitscode vergleichen (fakepeer zeigt ihn in der Konsole).

## 8. Gemessen (coretest, 2026-12-12)

| Fall | Ergebnis |
|---|---|
| Handshake bei 10 ms Leitung, 16-ms-Frames | verbunden nach 4 Frames (64 ms) |
| Ein Ereignis auf sauberer Leitung | kommt mit dem nächsten Paket an, also nach der einfachen Leitungszeit |
| 1000 Ereignisse und 256 KB bei 30 % Verlust, 10 % Doppelten, 20 % Vertauschten, 25 ms Leitung | alles da, in Reihenfolge, genau einmal, in 3,0 s |
| Bit gekippt, fremde Adresse, Wiederholung, falsches Protokoll, falscher Build, Fremder während einer Sitzung | verworfen bzw. abgewiesen, Verbindung hält |
| AES-GCM, HMAC, HKDF, SHA-256 | Testvektoren aus NIST, RFC 4231, RFC 5869 stimmen |
