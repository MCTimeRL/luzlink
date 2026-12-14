# S1.11 Räume & Freunde: zusammenkommen mit sechs Ziffern

Stand 0.19.1. Baut auf S1.10 ([verbinden.md](verbinden.md)) auf und ersetzt es nicht: Der Einladungscode
`LZ-…` bleibt der „lange Weg“ (eigenes Relay, VPN, ohne Internet-Suche). Neu ist der kurze Weg, und er steht im F4
ganz oben.

## Warum

Live-Abend 2026-12-13 (0.17.0, `crash\20261213-231245-no-report\LuzHook.log`, du als Gast): Der Einladungscode rief
vier Adressen eine Minute lang an, keine antwortete, kein „falscher Schlüssel“. Zwei Minuten später verband
`92.209.51.206:57443` direkt in 84 ms. **Ursache:** Der Code war veraltet. Er friert die Adressen beim Erzeugen ein,
auch die von außen sichtbare (STUN/UPnP). Öffnet der Host die Sitzung neu, rutscht auf den nächsten Port
(`27315+i`) oder vergibt der Router eine neue Zuordnung, zeigt ein vorher verschickter Code ins Leere. `resume()`
behielt zwar den Schlüssel, aber nicht die Adressen. Dazu bekam der Gast keine Rückmeldung außer „ruft 4 Adressen
an“. Das Log der Gegenseite fehlt noch zur Bestätigung (live-tests.md).

Räume lösen das grundsätzlich: Die Adressen werden **im Moment des Beitretens** ausgetauscht, nicht vorher
verschickt.

## Wie es sich anfühlt

| Wer | Was er tut |
|---|---|
| A | F4 → **Raum erstellen** → sieht `482 913` (Enter kopiert) und sagt es durch |
| B | F4 → **Raum beitreten** → tippt `482913` → Enter |
| beide | ein paar Sekunden später verbunden, Schlüssel geprüft, B fliegt zu A |
| danach | beide stehen in der **Freundesliste**: nächstes Mal drückt jeder auf den Namen des anderen, ganz ohne Code |

## Ablauf

```
Raumcode "482913"
  key       = SHA256("LuzLink room 1 code 482913")             (RoomKey, 32 B)
  infohash  = SHA256("LuzLink room 1 dht " + key)[0..20]       (öffentlich, verrät den Code nicht direkt)
  tag       = HMAC(key, "LuzLink room 1 tag")[0..4]

Host:  announce_peer(infohash, implied_port) im BitTorrent-Mainline-DHT, vom Spielsocket aus, alle 10 s
       (verbunden: alle 60 s, damit ein Neustart wieder gefunden wird)
Gast:  get_peers(infohash) alle 4 s → Liste von Adressen; dazu LAN-Broadcast × Ports 27315..27324
Gast → jede Adresse:  Probe  [0x16][1][tag][nonce16][HMAC16]
Host → Gast:          Answer [0x16][2][tag][nonce16][len][Einladungscode][HMAC16]   (≤ 20/s)
Host → Gast:          Knock  [0x16][3][tag][HMAC16]   (öffnet den eigenen NAT zum Gast hin)
Gast:  Einladungscode prüfen → normaler S1.10-Beitritt: zuerst die Adresse, von der die Antwort kam,
       dann alle Adressen des Codes; Fingerabdruck des Host-Schlüssels wird erzwungen
```

Die DHT-Seite ist ein **nur lesender Knoten** (`"ro":1`, BEP 43): LuzLink beantwortet keine fremden Anfragen und
nimmt nicht am Routing teil. Startknoten: `router.bittorrent.com`, `dht.transmissionbt.com`, `router.utorrent.com`,
`dht.libtorrent.org` (`[net] dht=` überschreibt, `off` schaltet die Internet-Suche ab; LAN geht weiter). Antworten
werden streng geprüft (`bdecode` mit Tiefe 8, 512 Elementen, keinem Rest), nur auf eigene Transaktions-IDs.

## Freunde

- Jeder hat eine **PlayerId** (16 Zufallsbytes, `[friends] id=`; kein Geheimnis, nur ein Name für die Liste).
- Nach dem Verbinden schicken beide `Ev::Friend Hello` (Id + Name). Der Host erzeugt für ein neues Paar ein
  **32-Byte-Geheimnis** und schickt es verschlüsselt im Kanal (`Secret`), der Gast speichert es.
- Freundesraum: `key = SHA256("LuzLink room 1 friend " + secret)`. Wer die kleinere PlayerId hat, öffnet den Raum,
  der andere sucht ihn, egal wer zuerst drückt.
- Gespeichert in `mods\Luz\LuzLink\friends.dat`, verschlüsselt per DPAPI für den Windows-Benutzer, höchstens 32
  Einträge, die ältesten fallen heraus. Entf (zweimal) im F4 entfernt einen Freund. `[friends] remember=0` schaltet
  das Merken ab (dann schickt man auch kein `Hello`).

## Freunde online (S1.11b)

Solange das Spiel läuft, sieht die Freundesliste im F4, wer gerade da ist:

| Status | Enter im F4 |
|---|---|
| **hostet** | tritt seiner Sitzung bei (egal ob Raumcode, Einladungscode oder Freundesraum) |
| **online** | schickt eine **Anfrage**; nochmal Enter nimmt sie zurück. Hostest du selbst, ist es eine **Einladung** in deine Sitzung |
| **spielt gerade / tritt bei** | nichts (schon in einer Sitzung) |
| **offline** | wartet im gemeinsamen Freundesraum, bis der Freund auf deinen Namen drückt (wie bisher) |

Eingehende Anfragen stehen ganz oben in der Liste mit **Annehmen / Ablehnen** und kommen als Meldung im Spiel.
Annehmen: Hostet der Fragende, trittst du ihm bei; sonst öffnest du eine Sitzung und er tritt von selbst bei.

**Wie:** Ein eigener kleiner UDP-Socket (`friends: online on UDP port …` im Log), offen solange das Spiel läuft und
die Liste nicht leer ist, betrieben vom Netz-Thread (also auch im Pausemenü). Pro Freundespaar:

```
presence key = SHA256("LuzLink room 1 presence " + secret)     (anders als der Freundesraum-Schlüssel)
infohash     = wie beim Raum, aus dem presence key
```

Jeder kündigt sich unter dem Infohash an und schaut nach dem anderen (ein Freund pro 5 s, abwesende zuerst alle
15 s, dann jede Minute; Neu-Ankündigung alle 4 min). Wer gefunden ist, bekommt alle 10 s einen **Status**; 35 s Stille
heißt offline. Pakete (`Packet 0x16`, zweites Byte):

| | Inhalt |
|---|---|
| `4` Status | Seite, Zähler, Status (online/hostet/spielt/tritt bei), Spielport |
| `5` Anfrage | fragen / annehmen / ablehnen / zurücknehmen |
| `6` JoinAsk | Nonce, Spielport und LAN-IPs des Fragenden |
| `7` JoinCode | dieselbe Nonce + der Einladungscode des Hosts |

Alle mit HMAC (16 B) über den Presence-Schlüssel; die **Seite** (kleinere PlayerId = 0) verhindert, dass das eigene
Echo aus dem DHT als Freund gilt. Beim Beitreten öffnet der Gast zuerst seinen Spielsocket und sucht nebenbei den
Freundesraum, fragt per JoinAsk nach dem Code und verbindet damit (Schlüssel geprüft); der Host klopft 15 s lang vom
Spielsocket an die Adressen aus dem JoinAsk, damit sein Router den Gast hereinlässt.

`[friends] online=0` schaltet das ab: kein Socket, niemand sieht dich, du siehst niemanden.

## Sicherheit & Privatsphäre

- **Ein sechsstelliger Code ist kein starkes Geheimnis** (10⁶ Möglichkeiten). Er reicht, um sich zu *finden*, nicht
  um sich zu *vertrauen*. Deshalb: Ein Raum nimmt nur so lange Gäste an, wie er offen ist, der Link selbst ist
  weiter Ende-zu-Ende verschlüsselt, und der **Sicherheitscode** im F4 bleibt der Beweis, dass ihr miteinander
  verbunden seid. Wer einen fremden Raum errät, landet in einem fremden Spiel, das voll ist („Busy“), sobald dort
  jemand verbunden ist.
- Ein DHT-Knoten sieht deine IP und einen Infohash, der wie jeder Torrent aussieht. Den Code kennt er nicht, er
  kann aber mit 10⁶ Versuchen den Infohash eines Codes nachrechnen und so sehen, *dass* jemand einen LuzLink-Raum
  geöffnet hat. Wer das nicht will: `[net] dht=off` und weiter LAN, Einladungscode oder Discord.
- Freundesräume nutzen 256 Bit: nicht zu erraten, nicht nachrechenbar.
- Online-Status: DHT-Knoten sehen deine IP unter einem Infohash, der ohne euer Geheimnis nicht zuzuordnen ist; dein
  Freund sieht deine IP (wie in jeder Sitzung). Ein abgefangenes, wiederholtes Statuspaket kann höchstens „online“
  vortäuschen; den Einladungscode gibt es nur auf eine frische Nonce.
- Antworten sind HMAC-gesichert: Nur wer den Code kennt, bekommt den Einladungscode, und nur eine Antwort auf die
  eigene, frische Probe wird angenommen.

## IDs (docs/richtlinien.md)

`Packet 0x16 Room` (Unterbytes 1–3 Raum, 4–7 Freunde online) · KRPC `'d'` (0x64) · `Ev 35 Friend` · `[friends]`
(`id`, `remember`, `online`) · `[net] dht=`.

## Tests

- `coretest` → `testRooms()` (Codes, bencode-Härte gegen Kürzungen/Bomben/Müll, Pakete, ein komplettes Treffen
  über einen nachgebauten DHT, falscher Code findet nichts, Freundesdatei).
- `coretest` → `testFriendsOnline()` (Pakete gegen Kürzungen/Bitkipper/Müll; drei Spieler über den Fake-DHT: A und B
  sehen sich, C mit anderem Geheimnis nie; Hosten, Code holen, Anfragen annehmen/ablehnen/zurücknehmen, offline).
- `tools/test-room.py build`: zwei `fakepeer --scenario invite --room 482913 --dht 127.0.0.1:<port>` gegen
  einen DHT-Knoten in Python; gleicher Code verbindet mit geprüftem Schlüssel und übergibt das Freundesgeheimnis,
  anderer Code verbindet nie. Dazu `--friend-secret <64 hex>`: der Host wird als „hostet“ gesehen, der Freund holt
  den Einladungscode und verbindet; mit anderem Geheimnis sieht niemand jemanden.
- Live: siehe [live-tests.md](live-tests.md) „S1.11“.
