# LuzLink: Konzept

Stand 2026-12-13, LuzLink 0.13.0 (Protokoll 5). Grundentscheidungen vom 2026-12-12 (mit dir), technischer Fahrplan in
[masterplan.md](masterplan.md), verbindliche Entwicklungsregeln & Protokoll-Registry in [richtlinien.md](richtlinien.md),
laufendes Qualitäts-Board in [öffentlicher Prüfstand](release-checks.md):

| Frage | Entscheidung |
|---|---|
| Spieler | **2, Koop**: Jason und Lucia, jeder spielt eine der beiden Hauptfiguren |
| Umfang | **alles gemeinsam**: Freeroam zuerst, dann die Story zu zweit (§5) |
| Hosting | **einer hostet** im eigenen Spiel (Listen-Server), kein eigener Server |
| Layer | **nur VODKA** (beide Spieler gleicher Build, gleiche Version) |
| Veröffentlichung | **privat entwickeln**, Veröffentlichung später entscheiden |
| Test | eine zweite Person mit eigenem PC |
| Name, Repo | **LuzLink**, eigenes Repository (`dev\luzlink`), LuzHook-SDK als Abhängigkeit |

Die Recherche dahinter (Prior Art, Risiken, Ideen) steht im Konzept-Entwurf der ersten Sitzung. Hier steht, was gilt.

## 1. Warum eigene Netcode

Die Netzwerkschicht von RAGE ist im Story-Build ein Stub ([research/netcode.md](research/netcode.md)). Wir können
die Synchronisation des Spiels nicht wie FiveM wiederverwenden. LuzLink schickt selbst, was jeder Spieler tut, und
zeigt den anderen als **Puppe**: einen Ped, den LuzLink steuert ([research/puppet.md](research/puppet.md)).

## 2. Aufbau

```
dev\luzlink\
  core\       luzlink-core: Zustände, Wire-Format, Puffer und Interpolation, Aufnahmen, simulierte Leitung.
              Kein Spiel, alles in tests\coretest.cpp geprüft.
  plugin\     LuzLink.asi: liest den eigenen Spieler, steuert die Puppe, zeichnet das Statusfeld. Natives nur im
              Skript-Fiber von LuzHook.
  manifests\  LuzLink.luz.json: Luz (F3) zeigt LuzLink und seine Einstellungen.
  tests\      coretest (offline), ingame\*.run (LuzHooks In-Game-Tests).
  docs\       dieses Konzept, research\ (Funde), live-tests.md (der nächste Testabend).
```

Im Spiel: `mods\Luz\LuzLink.asi`, `mods\Luz\LuzLink.luz.json`, Einstellungen in `mods\Luz\settings\LuzLink.ini`,
Aufnahmen in `mods\Luz\LuzLink\`.

**Seit M2 / 0.6.0 (Protokoll 5):** Kein ENet und keine Fremdbibliothek — LuzLink nutzt einen eigenen, nicht-blockierenden
UDP-Kanal (`core/src/udp.cpp`, `core/src/link.cpp`) mit ECDH P-256, HKDF-SHA256 und AES-256-GCM über Windows CNG
([kanal.md](kanal.md), [handshake.md](handshake.md)). Regulär sendet und empfängt der Skript-Fiber am Frame-Ende; steht
das Spiel im Pausemenü oder Ladebildschirm, hält ein reiner Netz-Herzschlag-Thread (`pauseBeat`, ohne Natives, S1.7) die
Verbindung am Leben. Der Host ist einer der beiden Spieler. Verbindung über direkte IP mit Portfreigabe oder ein
virtuelles LAN (Tailscale, ZeroTier). Kein fremder Server, nichts zu Rockstar oder Xbox.

## 3. Synchronisation

| Was | Wer bestimmt | Wie |
|---|---|---|
| Eigene Figur (Position, Gangart, Waffe, Gesundheit) | jeder für sich | 30 Hz Zustand, unzuverlässig |
| Fahrzeug | der Fahrer nach bestätigter Übergabe | eigener Fahrzeugkanal über S3.1, Sitz in der Figur |
| Geteilte Entities | pro ID ein Besitzer | [S3.1](entities.md), zuverlässiger Lebenszyklus und gepackte Zustände |
| Treffer auf den anderen | der Schütze meldet, das Opfer übernimmt | zuverlässiges Ereignis |
| Zeit, Wetter, Fahndung | der Host | 1 Hz und bei Änderung |
| Story, Missionen, Missions-Entities | der Host | §5 |
| Verkehr, Passanten | jeder für sich (anfangs) | später: der Host in der Nähe beider |

[S3.1 Gemeinsame Welt](entities.md) verbindet lokale Referenzen mit 16-Bit-Netz-IDs.
Die Kopie folgt dem Besitzer. Nach einer Übergabe oder Rückkehr verwirft der Empfänger
die alten Proben. Der Bestand im Interessenbereich fließt in S1.9 ein.
[SDK-Befund und offene Prüfungen](research/entities.md).

[S2.4 Animationen und Gesten](animationen.md) nutzt dieselbe Abspielzeit für Pose und Körper.
Ein lokaler Szenariopunkt oder ein räumlich geprüftes Objekt gibt das Ziel vor. Weltänderungen
bleiben beim Besitzer. [Forschungsstand und offene Clip-Fragen](research/animationen.md).

[S2.3 Bewegung](bewegung.md) ergänzt die Zustände um zuverlässige Aktionswechsel. Die Puppe
ordnet beide nach derselben Senderzeit ein. [SDK-Befund und offene Posen](research/bewegung.md).

Die Puppe wird ~100 ms in der Vergangenheit gezeigt (Playout) und zwischen zwei Zuständen geblendet (Hermite). Über
den neuesten hinaus wird höchstens 250 ms entlang der Geschwindigkeit weitergerechnet, dann gehalten. Die Uhr des
anderen wird aus den schnellsten Paketen geschätzt (`Playout` in `core/include/luzlink/interp.h`).

## 4. Fahrplan

**Abgelöst durch [masterplan.md](masterplan.md)** (2026-12-12): zwölf Säulen, fünf Ausbaustufen, alle Unterpunkte. Die Tabelle unten ist der ursprüngliche Fahrplan.

| Phase | Ziel | Fertig, wenn … |
|---|---|---|
| **M0** Forschung | Die Fragen aus [live-tests.md](live-tests.md): Puppen-Natives, Kopf-Richtung, Sitze, die zweite Hauptfigur, Pause | jede Frage im Spiel beantwortet und in `research\` eingetragen |
| **M1** Geist *(0.1, gebaut)* | Eigene Bewegung über die simulierte Leitung auf eine Puppe der anderen Hauptfigur | Puppe läuft, rennt und fährt glaubwürdig hinterher, auch bei „poor" |
| **M2** Netz | ENet, Host und Beitritt, Handshake (Build, Versionen), Puppe des echten Mitspielers | ihr seht euch, über LAN und über Tailscale |
| **M3** Freeroam zu zweit | Fahrzeuge (Fahrer und Beifahrer), Blips, Namensschild, Zeit und Wetter vom Host, Teleport zum anderen, Chat | 30 Minuten zusammen ohne Absturz |
| **M4** Kampf | Waffen, Zielen, Treffer, Tod und Wiederbeleben, gemeinsame Fahndung | eine Schießerei zu zweit fühlt sich fair an |
| **M5** Duo-Story | §5 | eine Mission zu zweit durchgespielt |

## 5. Jason und Lucia: die Story zu zweit

Das Spiel hat schon zwei Hauptfiguren, oft gleichzeitig in der Welt (`VI_GET_SECONDARY_PLAYER_PED`). Der Plan:

1. **Rollen:** Der Host spielt die Figur, die sein Spielstand gerade steuert, der Gast die andere. Beim Gast ist die
   eigene Figur die andere Hauptfigur (`SET_PLAYER_MODEL`, noch ungeprüft), und der Host erscheint als Puppe.
2. **Beim Host** ist der Gast **keine neue Puppe**, sondern die zweite Hauptfigur des Spiels selbst. LuzLink übernimmt
   sie (Position, Gangart, Fahrzeug) statt der KI. Die Missionsskripte des Hosts arbeiten so mit „ihrer" Lucia (bzw.
   Jason) weiter, als wäre nichts. Das ist der Kern der Idee.
3. **Spielstand:** Der Host ist die Story. Beim Beitritt bekommt der Gast den Stand des Hosts (eine Kopie, sein
   eigener wird vorher gesichert und danach zurückgelegt). Damit stehen beide am selben Punkt der Story.
4. **In Missionen:** Missions-Peds und -Fahrzeuge gibt es zuerst nur beim Host. Der Gast braucht von ihnen Puppen
   (Welt-Sync für ausgewählte Entities, Besitz beim Host). Das ist die größte Arbeit und kommt nach M4.
5. **Figurenwechsel** (die Story schaltet zwischen Jason und Lucia um): Die Rollen tauschen nicht. Wer Lucia ist,
   bleibt Lucia; LuzLink fängt den Wechsel ab oder folgt ihm mit beiden. Muss erforscht werden.

Offene Fragen dazu stehen in [research/duo.md](research/duo.md).

## 6. Was LuzHook dafür bekommen soll

Wie im Entwurf (H1–H11), jeweils wenn eine Phase es braucht, als eigener Commit in LuzHook:

- **H2 (gebaut, 0.1.1, ungetestet):** Entities eines Plugins beim Entladen löschen, über `entityTrack`. Heute bleibt eine Puppe nach Einfg (Neuladen) als
  Leiche stehen, weil `DllMain` keine Natives aufrufen darf. Der Weg ist da: `DELETE_ENTITY` nimmt einen Zeiger auf
  die Referenz und löscht nur, was das eigene Skript erzeugt hat ([research/netcode.md](research/netcode.md) §3).
- H1 (Spawnen ohne zu warten) mit M2, H5 (Texteingabe für den Chat) mit M3, H7 (kein Pausieren): Alt-Tab pausiert nicht (T06), nur das
  Pausemenü hält das Spiel an; H7 betrifft also nur das Pausemenü, H10 (Autosave-Sperre) mit M5.

## 7. Arbeitsweise

Wie bei LuzHook ([../../luzhook/docs/workflow.md](../../luzhook/docs/workflow.md)) und verbindlich geregelt in
[richtlinien.md](richtlinien.md): vorab reservierte Protokoll-IDs nutzen, isoliert in `build/<saeule>` bauen, die
Offline-Tests grün (`tools\test.ps1`), erst offline + `fakepeer`, dann im Spiel unter VODKA, kein Release ohne
Spieltest. Funde nach `docs\research\`, Fragen für den Testabend nach `docs\live-tests.md`, Prüfstatus in
[öffentlicher Prüfstand](release-checks.md).
