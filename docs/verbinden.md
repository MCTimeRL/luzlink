# S1.10 Verbinden ohne Basteln

Der Host öffnet eine Sitzung, kopiert einen Einladungscode, schickt ihn (z. B. über Discord), der Gast fügt ihn ein.
Keine IP abtippen, kein VPN, kein fremder Server, der mitliest. Stand: gebaut und auf einem PC geprüft
(`tools/test-verbinden.py`), im Spiel noch offen ([live-tests.md](live-tests.md), Port `27336`).

> **Seit S1.11 der „lange Weg“.** Im F4 steht jetzt oben der Raum mit sechs Ziffern und die Freundesliste
> ([raeume.md](raeume.md)); beide liefern unter der Haube genau diesen Einladungscode, nur frisch im Moment des
> Beitretens. Ein vorher verschickter Code kann veralten (Adressen beim Erzeugen eingefroren, siehe raeume.md
> „Warum“).

## Was der Spieler sieht (F4)

| Wo | Zeile | Wofür |
|---|---|---|
| Sitzung, als Host | **Einladungscode** | Enter kopiert ihn. „wird vorbereitet“, bis STUN und Router geantwortet haben (höchstens 3,5 s) |
| Sitzung, als Host | **Antwortcode des Gasts** | Nur nötig, wenn der Gast nicht durchkommt: seinen `LR-…` einfügen, Enter |
| Sitzung, als Gast | **Beitreten** | Einladungscode (auch mitten in einer eingefügten Nachricht) oder wie bisher eine Adresse |
| Sitzung, als Gast | **Dein Antwortcode** | Erscheint, wenn 3 s lang nichts antwortet |
| Sitzung, ohne Sitzung | **Im Netz** | Wartende Hosts im selben Netz, ein Enter tritt bei |
| Verbindung | **Verbindungsart** | LAN · IPv6 · Direkt · UPnP · Relay · VPN, dazu „Schlüssel geprüft“. Steht auch in der Statuspille |
| Einstellungen | Im Netz suchen · Router-Port öffnen · IPv6 nutzen | Die Schalter aus `[net]` |
| Diagnose | **Verbinden (S1.10)** | STUN-Antworten, Punch-Pakete, LAN-Meldungen, Antwort des Routers |

## Die Stufen

Der Gast versucht alle Wege des Codes gleichzeitig; der erste, der antwortet und den richtigen Schlüssel hat, gewinnt.

1. **LAN-Suche.** Ein wartender Host sendet einmal pro Sekunde ein Beacon an die Broadcast-Adressen seiner Netze
   (Port `27314`). Die Karte lauscht dort, solange sie offen ist.
2. **Einladungscode** `LZ-…`: LAN-Adressen (höchstens drei, VPNs wie Tailscale eingeschlossen), die öffentliche
   Adresse laut STUN, die Freigabe des Routers, globale IPv6-Adressen, das Relay, und der Fingerabdruck (8 Byte
   SHA-256) des Host-Schlüssels. Base32 nach Crockford mit CRC-16: Groß/Klein, Leerzeichen, Striche und `O/0`, `I/L/1`
   sind egal.
3. **Router-Freigabe**: erst NAT-PMP, dann UPnP-IGD, Laufzeit 1 h, zur Hälfte erneuert, beim Verlassen
   zurückgenommen. Sitzt der Router selbst hinter einem zweiten NAT, steht seine Adresse nicht im Code.
4. **Hole-Punching** mit Antwortcode `LR-…`: der Gast schickt ihn zurück, der Host sendet 30 s lang alle 250 ms ein
   Punch-Paket an die Adressen darin. Kommt eines an, ruft der Gast auf genau diesem Weg an.
5. **Relay** (freiwillig, selbst betrieben): `python tools\relay.py` auf einem Rechner mit offenem UDP-Port, beim
   Host `[net] relay=host:27400`. Es steht im Code und wird erst nach 2,5 s ohne direkten Weg benutzt.

Wechselt während der Sitzung die Adresse (NAT vergibt einen neuen Port), folgt die Verbindung dem neuen Weg, sobald
ein gültig verschlüsseltes, neueres Paket von dort kommt. Über das Relay gilt das nicht für den Weg zum Relay: dort
meldet man sich erst nach einem Verbindungsabbruch neu an.

## Sicherheit

- Der Code enthält den Fingerabdruck des Host-Schlüssels. Antwortet jemand mit einem anderen Schlüssel, wird er
  abgelehnt („wrong key“ im Log, Warnung in der Karte). Der Sicherheitscode muss dann nicht mehr verglichen werden.
- Ohne Code (LAN-Suche oder Adresse) bleibt es beim Vergleich des Sicherheitscodes.
- Wer den Einladungscode hat, kann beitreten, solange der Platz frei ist, und sieht deine Adressen darin. Nur an den
  Mitspieler schicken.
- Der Schlüssel des Hosts gilt für eine Sitzung (auch beim Fortsetzen nach einem Neustart), liegt mit Windows-DPAPI
  für deinen Benutzer geschützt in `mods\Luz\LuzLink\identity.key` und wird beim Verlassen gelöscht. Danach gibt es
  einen neuen Code. Sitzungsschlüssel entstehen trotzdem bei jedem Handshake neu (beide Seiten steuern Zufall bei).

## Was wer sieht

| Wer | Sieht |
|---|---|
| STUN-Server (`stun.cloudflare.com`, `stun.l.google.com`) | Deine öffentliche IP und den Port, nur beim Hosten oder beim Beitreten per Code. Abschaltbar: `[net] stun=off` |
| Dein Router | Die Bitte, den Port weiterzuleiten (`[net] upnp=0` schaltet das ab) |
| Ein Relay | Beide Adressen, Größe und Zeitpunkt der Pakete, den Verbindungsaufbau im Klartext (Namen, Versionen). Spieldaten sind Ende-zu-Ende verschlüsselt |
| Alle im LAN | Das Beacon: Name, Figur, Versionen, Port, Schlüssel-Fingerabdruck |
| `diag-*.txt`, `LuzHook.log` | Adressen (öffentliche, Partner, Router). Codes werden nie hineingeschrieben. Vor dem Weitergeben ansehen |

## Einstellungen (`settings\LuzLink.ini`, `[net]`)

| Schlüssel | Standard | Bedeutung |
|---|---|---|
| `lan` | `1` | Beacon senden und Hosts im Netz anzeigen |
| `upnp` | `1` | Router um die Freigabe bitten (NAT-PMP und UPnP) |
| `ipv6` | `1` | IPv6 nutzen (Dual-Stack-Socket, Adresse in den Code) |
| `stun` | leer = `auto` | `off` oder eigene Liste `host:port,host:port` |
| `relay` | leer | `host:port` des eigenen Relays (nur beim Host nötig) |

## Grenzen

- **Windows-Firewall:** Beim Hosten und für die LAN-Suche muss das Spiel eingehende UDP-Pakete bekommen dürfen. Fragt
  Windows, entscheidest du. Die Regel per Installer kommt mit S12.8. Der Antwortcode öffnet den Weg auch ohne Regel
  oft, weil dann beide Seiten zuerst senden.
- **Zwei strenge NATs** (symmetrisch, CGNAT auf beiden Seiten) ohne IPv6: nur Relay oder VPN.
- **Spiel beendet, ohne zu verlassen:** Die Router-Freigabe läuft nach höchstens 1 h von selbst aus. Router, die nur
  dauerhafte Freigaben kennen (UPnP-Fehler 725), behalten sie, bis man die Sitzung beim nächsten Mal verlässt oder sie
  im Router löscht.
- Der Antwortcode braucht STUN, um von außen erreichbare Adressen zu kennen.

## Aufbau

| Datei | Inhalt |
|---|---|
| `core/include/luzlink/path.h` | Adressen, Wegarten, Kandidaten |
| `invite.h/.cpp` | Codes, Punch, Beacon, RelayHello (reine Funktionen, bounds-geprüft) |
| `nat.h/.cpp` | STUN, NAT-PMP, SSDP, HTTP/SOAP (reine Funktionen) |
| `portmap.h/.cpp` | Router-Freigabe (blockierend, nur in einem Arbeits-Thread) |
| `connect.h/.cpp` | `Connector` (STUN, Codes, Punch, Relay, Beacon) und `LanDirectory`, ohne Sockets |
| `link.h/.cpp` | Mehrere Kandidaten, Fingerabdruck-Prüfung, Wegwechsel |
| `plugin/meeting.h/.cpp` | Verdrahtung im Spiel: Threads, Schlüsseldatei, `[net]` |
| `tools/relay.py` | Das Relay (nur Standardbibliothek; 64 Räume, Vergessen nach 60 s) |

Neue Pakettypen: `0x13 Punch`, `0x14 Beacon`, `0x15 RelayHello` ([richtlinien.md](richtlinien.md) §2). Protokoll
bleibt 5, Aufnahmen (`.lzlg`) sind nicht betroffen. Netz-Log: Spalten `meet_in, meet_out, path`.

## Ohne Spiel prüfen

```powershell
python -I tools\test-verbinden.py build\s110
```

Zwei `fakepeer` finden sich per Code, per Punch, über das Relay und per LAN-Meldung; STUN-Server, NAT-PMP- und
UPnP-Router sind Attrappen auf `127.0.0.1`, nichts verlässt den PC. Von Hand:

```powershell
.\build\s110\Release\fakepeer.exe --listen --port 27336 --scenario invite --stun stun.cloudflare.com:3478
```
