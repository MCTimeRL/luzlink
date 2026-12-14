<div align="center">

[![LuzLink · Story-Koop zu zweit für GTA VI](docs/brand/hero-luzlink.png)](https://acuteflower.github.io/luz/luzlink.de.html)

# LuzLink

### Jason und Lucia. Zwei Spieler. Eine Stadt.

**GTA 6 im Story-Modus zu zweit spielen, per LAN oder verschlüsselter Direktverbindung.**

[![Release](https://img.shields.io/github/v/release/acuteflower/luzlink?include_prereleases&style=for-the-badge&label=release&color=ff5aa3)](https://github.com/acuteflower/luzlink/releases)
[![Build](https://img.shields.io/github/actions/workflow/status/acuteflower/luzlink/build.yml?branch=main&style=for-the-badge&label=build)](https://github.com/acuteflower/luzlink/actions/workflows/build.yml)
![Plattform](https://img.shields.io/badge/Windows-x64-b997ff?style=for-the-badge)
![Spielversion](https://img.shields.io/badge/GTA%20VI-1.0.2.1-78eddc?style=for-the-badge)
[![Lizenz](https://img.shields.io/badge/Lizenz-MIT-ffc98a?style=for-the-badge)](LICENSE)

[![LuzLink für Windows herunterladen](https://img.shields.io/badge/%E2%AC%87%20%20DOWNLOAD%20F%C3%9CR%20WINDOWS-0.19.2-ff5aa3?style=for-the-badge&labelColor=171427)](https://github.com/acuteflower/luzlink/releases/tag/v0.19.2)

[Features](#features) · [Screenshots](#screenshots) · [Schnellstart](#schnellstart) · [Steuerung](#steuerung) · [Versionen](#versionen) · [Mitmachen](#mitmachen) · [FAQ](#faq)

[English](README.md) · **Deutsch** · [Website](https://acuteflower.github.io/luz/luzlink.de.html)

</div>

> [!IMPORTANT]
> **LuzLink 0.19.2 ist ein Release Candidate.** Ihr braucht beide dieselbe Nebenversion (`0.19.x`) und GTA VI `1.0.2.1` (Build `1794606036`) unter VODKA (gebündelte `LuzHook.dll` auf beiden PCs mitaktualisieren). Sichert vorher eure Spielstände. Ein kompletter Durchlauf auf zwei PCs ist noch nicht bestätigt, und genau dafür brauchen wir [eure Testberichte](#testen).

---

## Warum LuzLink?

**Nachmittags jeder am anderen Ende der Stadt. Abends zusammen einen Laden überfallen. Und auf der Flucht darüber streiten, wer fährt.**

Du stehst noch in der Werkstatt und suchst die richtige Farbe für deinen Wagen. Dein Mitspieler hat schon den Laden gefunden, den ihr euch zusammen anschauen wolltet. Plötzlich wandert seine Markierung über die Karte. Er sitzt längst im nächsten Auto.

Ihr spielt beide eine Hauptfigur, **jeder am eigenen PC**, mit eigener Kamera, eigener Steuerung und eigenen Plänen.

<table>
<tr>
<td width="33%" valign="top">

### 🤝 In Sekunden zusammen
Einladungscode kopieren, einfügen, fertig. Im LAN findet ihr euch von selbst. Kein Server nötig.

</td>
<td width="33%" valign="top">

### 🚗 Gemeinsam unterwegs
Beifahrersitz, Drive-by, Fahrerwechsel, gemeinsames Tuning, Schaden und Radio.

</td>
<td width="33%" valign="top">

### 🌆 Eine gemeinsame Stadt
Verkehr, Passanten, Polizei, Türen, Pickups, Explosionen, Tiere, Uhrzeit und Wetter.

</td>
</tr>
<tr>
<td valign="top">

### 💰 Das große Ding
Als Crew einen Laden ausnehmen, Geiseln in Schach halten, 50/50 teilen und abhauen.

</td>
<td valign="top">

### 🎬 Story zu zweit
Experimenteller Missionsabgleich mit gemeinsamen Zielen, Cutscenes, Dialogen und Checkpoints.

</td>
<td valign="top">

### 🔒 Privat von Grund auf
Direktverbindung, AES-256-GCM-Verschlüsselung und ein sechsstelliger Code zum Vergleichen.

</td>
</tr>
</table>

<a name="screenshots"></a>

## 📸 Screenshots

<table>
<tr>
<td width="50%"><img src="docs/media/luzlink-ride.png" alt="Screenshot-Platzhalter: Fahrer und Beifahrer in einem Auto"></td>
<td width="50%"><img src="docs/media/luzlink-session.png" alt="Screenshot-Platzhalter: die F4-Sitzungskarte"></td>
</tr>
<tr>
<td align="center"><sub>Die gemeinsame Fahrt</sub></td>
<td align="center"><sub>Hosten und Beitreten über die F4-Karte</sub></td>
</tr>
<tr>
<td><img src="docs/media/luzlink-host.png" alt="Screenshot-Platzhalter: Treffpunkt aus Sicht des Hosts"></td>
<td><img src="docs/media/luzlink-guest.png" alt="Screenshot-Platzhalter: Treffpunkt aus Sicht des Gasts"></td>
</tr>
<tr>
<td align="center"><sub>Treffpunkt · Sicht des Hosts</sub></td>
<td align="center"><sub>Derselbe Moment · Sicht des Gasts</sub></td>
</tr>
<tr>
<td><img src="docs/media/luzlink-ping.png" alt="Screenshot-Platzhalter: Pings und Chat"></td>
<td><img src="docs/media/luzlink-heist.png" alt="Screenshot-Platzhalter: Ladenüberfall"></td>
</tr>
<tr>
<td align="center"><sub>Pings und Chat</sub></td>
<td align="center"><sub>Der Ladenüberfall</sub></td>
</tr>
</table>

<div align="center"><sub>Echte Spielaufnahmen folgen. <a href="docs/media/README.md">Schickt uns eure</a>, wir nennen euch als Urheber.</sub></div>

<a name="features"></a>

## ✨ Features

Alles hier steckt in **0.19.2**. Die Markierung zeigt, wie weit ein Feature belegt ist:

| Zeichen | Bedeutung |
|:---:|---|
| ✅ | **Im Spiel gesehen**, in mindestens einem Testlauf (oft mit simuliertem Partner oder einem früheren Build) |
| 🧪 | **Gebaut und offline getestet**, wartet auf Tester im Spiel |

<details open>
<summary><b>🤝 Verbinden und Sitzungen</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Eigener verschlüsselter, zuverlässiger UDP-Kanal (AES-256-GCM), der Paketverlust wegsteckt |
| ✅ | **F4-Koop-Karte** mit fünf Tabs **Spielen · Koop · Verbindung** (inkl. **Versionshinweise im Menü**) · **Einstellungen · Diagnose** + Ablehnen-Buttons für Einladungen |
| ✅ | **Vorab-Checkliste** beim ersten Verbinden: Speicherhinweis, Schnellspeichern im Spiel, 1-Klick-Backup & 2-Stufen-Unlock |
| ✅ | Versions- und Mod-Check beim Verbinden: Unterschiede werden benannt, statt abzustürzen |
| ✅ | Pause-Erkennung: Der Partner sieht, dass du pausierst, und eine unterbrochene Sitzung lässt sich fortsetzen |
| ✅ | Senderate, die sich an euren Upload anpasst |
| 🧪 | **6-stellige Räume & Freunde online (`S1.11`)**: Raumcode über BitTorrent-DHT + LAN teilen (ohne eigenen Server) oder direkt über DPAPI-Freundesliste mit Live-Online-Status & 1-Klick-Anfrage beitreten |
| 🧪 | **Einladungscodes** (`LZ-…`) und Antwortcodes (`LR-…`): kein IP-Abtippen |
| 🧪 | Automatische **LAN-Suche** |
| 🧪 | Router-Port öffnen (UPnP / NAT-PMP), Hole-Punching, IPv6 und optional ein eigenes Relay |

Details: [Räume & Freunde](docs/raeume.md) · [Verbinden](docs/verbinden.md) · [Kanal](docs/kanal.md) · [Handshake](docs/handshake.md) · [Bandbreite](docs/bandbreite.md)

</details>

<details>
<summary><b>🧍 Jason und Lucia</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Jeder spielt eine der beiden Hauptfiguren, gewählt beim Beitritt |
| ✅ | **Rollentausch**: nebeneinander **T** halten |
| ✅ | Dein Partner geht, rennt und sprintet durch deine Welt |
| ✅ | **Null-Lag-Namensschild** über deinem Partner (Live-GPU-Kameraprojektion, 0,00 ms Skriptlast) |
| 🧪 | **Ziel-Fokus-Menü (`S14` + `S14 V2`)**: Partner anvisieren (`RMB`/`LT`, `4–30 m`) für Rollentausch, **Küssen**, **Hände halten** (Nebeneinander-Gehen), **Herrufen**, Grüßen, `500 $`, Medkit, Revive, Fahrersitz & 1-Zeilen-Auto-Pille (unterdrückt Vanille-`TALK`/`TAUNT`, native GXT-Prompts) |
| 🧪 | Springen, Klettern, Schwimmen, Tauchen, Deckung, Leitern und Ragdoll |
| 🧪 | Gesten, Handy-Pose und Szenario-Animationen |
| 🧪 | Kopfbewegung und Augenkontakt |
| 🧪 | Gesprochene Sätze aus dem Mund der Partnerfigur |
| 🧪 | Outfits, Dreck, Nässe, Schweiß und Blut |
| ✅ | Balken für Leben, Rüstung und Ausdauer, Trefferblitz und Todesmeldungen |

Details: [Rollen](docs/rollen.md) · [Eigene Figur](docs/figur.md) · [Bewegung](docs/bewegung.md) · [Animationen](docs/animationen.md) · [Blick](docs/blick.md) · [Stimme](docs/stimme.md) · [Aussehen](docs/aussehen.md) · [Vitalwerte](docs/vitalwerte.md)

</details>

<details>
<summary><b>🌆 Eine gemeinsame Welt</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Die Uhrzeit des Hosts |
| 🧪 | Wetter |
| 🧪 | Geteilte Fahrzeuge und Figuren (**bis 512 Entities/Seite, 160 Ambient** via lockfreiem 16-Slice-Scanner `384` Treffer/Art) mit Zweiphasen-Priorität & Polizei-/Kampf-Sync |
| 🧪 | Derselbe Verkehr und dieselben Passanten, wenn ihr nah beieinander seid |
| 🧪 | Gemeinsame Fahndungssterne und Polizei ohne doppelte Streifen |
| 🧪 | Türen und Tore |
| 🧪 | Pickups und Beute, die nur einmal eingesammelt werden können |
| 🧪 | Explosionen und Feuer ohne endlose Kettenreaktionen |
| 🧪 | Tiere, auch Vögel und Raubtiere |
| 🧪 | Karten- und Innenraum-Änderungen aus dem Spiel des Hosts |
| ✅ | Weit auseinander unterwegs: Das Entfernungs-Streaming sichert die Partnerfigur und hält sie auf der Karte |

Details: [Entities](docs/entities.md) · [Verkehr](docs/verkehr.md) · [Fahndung](docs/fahndung.md) · [Türen und Pickups](docs/welt-props.md) · [Explosionen](docs/explosionen.md) · [Tiere](docs/tiere.md) · [Weltzustand](docs/weltzustand.md) · [Streaming](docs/streaming.md)

</details>

<details>
<summary><b>🚗 Fahrzeuge</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Deinen Partner flüssig fahren sehen |
| 🧪 | Mitfahren, aus dem Fenster schießen, das Radio des Fahrers hören |
| 🧪 | Fahrersitz tauschen bei laufendem Motor |
| 🧪 | Lack, Tuning, Schmutz und Kennzeichen |
| 🧪 | Schaden: Motor, Karosserie, platte Reifen, kaputte Scheiben, Türen |
| 🧪 | Scheinwerfer, Fernlicht, Blinker und Hupe |
| 🧪 | Autos, Motorräder, Boote, Jetskis, Helikopter und Flugzeuge |
| 🧪 | Anhänger und Abschleppen |
| 🧪 | **Eigenes Fahrzeug**: merken, rufen und festlegen, wer fahren darf |
| 🧪 | Autos aus dem Verkehr klauen: Der Fahrer steigt auf beiden Bildschirmen aus |

Details: [Gemeinsame Fahrten](docs/fahrzeuge.md) · [Eigene Fahrzeuge](docs/vehowner.md)

</details>

<details>
<summary><b>🔫 Kampf und Wiederbeleben</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Waffe in der Hand, Mündungsfeuer und Kugeln |
| 🧪 | Zielen und Rückstoß |
| 🧪 | Granaten, Molotows, Haftbomben und Raketen |
| 🧪 | Nahkampf und lautlose Takedowns |
| 🧪 | Schaden an geteilten NPCs; wer liegt, bleibt auf beiden PCs liegen |
| 🧪 | Friendly Fire, standardmäßig **aus** und vom Host schaltbar |
| 🧪 | **Zu Boden gehen und aufgeholfen bekommen** mit **E** (siehe [bekannte Probleme](#bekannte-probleme)) |
| 🧪 | Koop-Respawn neben dem Partner, ohne Zeitsprung ins Krankenhaus |
| 🧪 | Nachladeanimationen und keine Zeitlupe im Waffenrad |

Details: [Kampf](docs/kampf.md) · [Schaden](docs/schaden.md) · [Niederschlag](docs/niederschlag.md)

</details>

<details>
<summary><b>💰 Überfälle, Geld und Läden</b></summary>
<br>

| | Feature |
|:---:|---|
| 🧪 | **Ladenüberfall zu zweit**, schneller, wenn beide den Kassierer bedrohen |
| 🧪 | Geiseln, die die Hände heben, sich ducken, fliehen oder sich wehren |
| 🧪 | Beute **50/50** oder „Finder behält alles“ |
| 🧪 | Gemeinsamer Alarm, Flucht und Versteck |
| 🧪 | Geld überweisen – inkl. kartenweitem **`BuckMe Koop`-Konto (`$0`-Konto-Fallback)** & Bar-Übergabe direkt über die **In-Game-Handy-App (`S15`)** |
| 🧪 | **Cross-Save-Waffen-, Aufsatz- & Munitions-Handel (`S15`)**: Treuhand im Handy mit Bestätigung, bis zu 12 Waffen-Aufsätze, Anti-Dupe-Ring, Timeout-/Disconnect-Rollback & CRC32-Crash-Recovery-Ledger |
| 🧪 | **Handy-Kacheln & Menüs (`S15`)**: LuzLink- & LuzMenu-App-Kacheln direkt im Smartphone-Display und violettes `BuckMe`-Schnellbanner |
| 🧪 | Eigenes Koop-Profil für den Gast, sein Story-Geld bleibt unangetastet |
| 🧪 | Acht Koop-Items wie Snacks, Medkits und Westen zum Benutzen und Weitergeben |
| 🧪 | Läden, Waffen-Aufsätze und Werkstatt zum Reparieren und Waschen |
| 🧪 | Geteilte Unterkünfte mit Einladungen und **Garage mit vier Stellplätzen** |
| 🧪 | Sechs Spielstunden schlafen, wenn beide zustimmen |

Details: [Überfälle](docs/ueberfaelle.md) · [Wirtschaft](docs/wirtschaft.md) · [Läden und Garage](docs/laeden.md) · [Handy-Handelsbrücke (`S15`)](docs/handy-bruecke.md)

</details>

<details>
<summary><b>🎬 Story-Koop (experimentell)</b></summary>
<br>

| | Feature |
|:---:|---|
| 🧪 | Story-Spielstand des Hosts an den Gast übertragen, geprüft und vorher gesichert |
| 🧪 | Missionserkennung und Einladung zum Mitmachen |
| 🧪 | Gemeinsame Missionsziele und „Zum Ziel des Hosts fliegen“ |
| 🧪 | Cutscenes im Gleichschritt, mit Kino-Blende als Ersatz und Abstimmung zum Überspringen |
| 🧪 | Story-Dialoge, Untertitel und Telefonate |
| 🧪 | Zuschauerkamera, wenn eine Passage nur Platz für eine Figur hat |
| 🧪 | Checkpoints und Speichern |
| 🧪 | Schutz vor versehentlichem Figurenwechsel |

> Ein vollständiger Kampagnendurchlauf auf zwei PCs ist **noch nicht bestätigt**. Nutzt entbehrliche Testprofile und sichert eure Spielstände separat.

Details: [Spielstandübertragung](docs/story.md) · [Story-Koop](docs/story-coop.md) · [Dialoge](docs/dialoge.md)

</details>

<details>
<summary><b>🗺️ Freiheit, Karte und Kommunikation</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Jeder macht sein Ding: Innenräume und Nebenaktivitäten, während der andere etwas anderes tut |
| 🧪 | Per Himmelskamera zum Partner fliegen |
| 🧪 | **Unabhängige Dual-Wegpunkte** für Host und Gast, gleichzeitig auf Karte und Minimap sichtbar |
| 🧪 | **Beifahrer-Minimap-Navi**: Im Auto des Fahrers wird dessen GPS-Route mit Pille übernommen und beim Aussteigen dein eigenes Ziel wiederhergestellt |
| 🧪 | **Klickbare Pause-Karte**: Klick auf den Partnerpunkt folgt live, Klick auf seinen Zielpunkt übernimmt die Route; HUD blendet auf der Karte sauber aus |
| 🧪 | **3D-Pings** mit **B**; ein markiertes Auto behält den Marker beim Fahren. Doppelt drücken warnt vor Gefahr |
| ✅ | Pfeile am Bildschirmrand, wenn der Partner außer Sicht ist |
| 🧪 | Textchat im Spiel mit **Y** |

Details: [Karte, Pings und Chat](docs/comms.md) · [Karten-UI & Wegpunkte](docs/karte-ui.md) · [Fokus-Menü](docs/interaktionen.md) · [Innenräume und Aktivitäten](docs/presence.md)

</details>

<details>
<summary><b>🎨 Präsentation und Discord</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Flug mit der Himmelskamera beim Beitreten |
| ✅ | Discord-Rich-Presence-Verbindung |
| 🧪 | Figuren-Badge und Live-Aktivität in Discord |
| 🧪 | Discord-Spieleinladungen und „Beitritt anfragen“, auch bei geschlossenem Spiel |
| 🧪 | Übergangsfilter, Ton und weiche Blenden |
| 🧪 | Oberfläche auf Deutsch und Englisch |

Sprachchat übernimmt bewusst Discord. Details: [Discord](docs/discord.md) · [Präsentation](docs/praesentation.md)

</details>

<details>
<summary><b>🛠️ Werkzeuge, Diagnose und Sicherheit</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Geist-Modus (**F9**): die eigene Bewegung abspielen, ganz ohne zweiten PC |
| ✅ | Hot-Reload beim Entwickeln |
| ✅ | Diagnose-Tab mit Ping, Datenverkehr, Frame-Zeit und CSV-Netzlog |
| ✅ | Desync-Erkennung mit automatischem Neuabgleich |
| 🧪 | Aufnahme, Wiedergabe und simulierte schlechte Leitungen |
| ✅ | Skripte für Installation, Update und Deinstallation per Doppelklick |

Details: [Diagnose](docs/diagnose.md) · [Resync](docs/resync.md) · [Simulierter Partner](docs/begleiter.md) · [Verteilung](docs/verteilung.md)

</details>

### 🔭 Live-Testfokus

Steckt ab **`0.19.2`** komplett im Paket und wartet auf die gemeinsame Spielprobe ([Ablauf in live-tests.md](docs/live-tests.md)):

- [ ] **Räume, Freunde online & 5-Tab-F4-Menü (`R1–R12`, `S1.11`)**: 6-stellige BitTorrent-DHT-/LAN-Räume, DPAPI-Freundesliste mit Online-Status, Ablehnen-Buttons sowie `EntitySync 512` & Polizei-/Kampf-Sync prüfen ([Räume-Doku](docs/raeume.md))
- [ ] **In-Game-Handy- & Cross-Save-Handelsbrücke (`PT15-01`–`PT15-06`, Port `27340`)**: `BuckMe Koop`, `$0`-Fallback, Bar-Übergabe, Waffen-/Aufsatz-/Munitions-Treuhand, Rollback und `LuzLink`/`LuzMenu`-Kacheln im Spiel prüfen ([Konzept](docs/handy-bruecke.md) · [Analyse](docs/research/handy.md))
- [ ] **Zwei-PC- & Begleiter-Abnahme (`FIX24`–`FIX27`, `IN14-01..06`, `UI16-01..07`, `PF01`)**: Nachtests aller Features und Korrekturen im [Test-Tracker](docs/ingame-tests.md)

<a name="schnellstart"></a>

## 🚀 Schnellstart

**Ihr braucht:** zwei Windows-PCs (x64), auf beiden GTA VI `1.0.2.1` (`1794606036`) unter VODKA und dieselbe LuzLink-Version.

| Schritt | Wer | Was tun |
|:---:|---|---|
| **1** | Beide | Spiel schließen. Das komplette `LuzLink-v0.19.2-win64.zip` entpacken und `Install-LuzLink.cmd` (oder `Update-LuzLink.cmd` zum Behalten von `LuzLink.ini`, `friends.dat` & Profilen) starten. [LuzHook](https://github.com/acuteflower/luz) ist enthalten |
| **2** | Host | Story-Modus laden, **F4 → Spielen → Raum erstellen** (Vorab-Speichercheck bestätigen) und dem Partner den **sechsstelligen Raumcode** durchsagen (oder später direkt über die Freundesliste einladen) |
| **3** | Gast | **F4 → Spielen → Raum beitreten** und den sechsstelligen Code eingeben (oder den Freund direkt auswählen / im LAN bzw. über **Andere Wege** `LZ-…` & Discord nutzen) |
| **4** | Beide | Den **sechsstelligen Sicherheitscode** per Sprache vergleichen, im freien Spiel treffen, Fokus-Menü (`RMB`/`LT`) testen und ein geparktes Auto markieren (`B`) |

Der Installer kann Adminrechte anfragen, um eine Firewall-Regel für die UDP-Ports 27314–27340 (`Privat & Öffentlich`) anzulegen.

<a name="steuerung"></a>

## 🎮 Steuerung

| Taste | Aktion |
|:---:|---|
| <kbd>F4</kbd> | Koop-Karte |
| <kbd>T</kbd> / Steuerkreuz links (halten) | Rollen tauschen, wenn ihr nebeneinander steht |
| <kbd>Y</kbd> | Chat: <kbd>Enter</kbd> sendet, <kbd>Esc</kbd> bricht ab |
| <kbd>B</kbd> | Ping (doppelt für Gefahr) |
| <kbd>E</kbd> (2 s halten) | Partner wiederbeleben |
| <kbd>Umschalt</kbd>+<kbd>F11</kbd> | Hände hoch |
| <kbd>F9</kbd> | Einzeltest mit Geist an / aus |

Entwicklertasten und alle Einstellungen stehen im [technischen Leitfaden](DEVELOPMENT.md).

## 🔐 Verbindung und Privatsphäre

- Die Daten laufen **direkt zwischen den beiden PCs** (oder über ein Relay, das ihr selbst aufsetzt) und sind mit AES-256-GCM verschlüsselt.
- Dein Mitspieler kann deine IP-Adresse sehen. Teile Einladungscodes nur mit Leuten, denen du vertraust.
- Für den Einladungscode werden öffentliche **STUN**-Server nach deiner öffentlichen Adresse gefragt; die Raum- und Freundessuche nutzt das öffentliche BitTorrent-**DHT** als nur lesender Knoten (`"ro":1`, undurchsichtige Hashes — nie dein Raumcode). Beides lässt sich in den Einstellungen abschalten (`[net] dht=off`, `[net] stun=off`).
- Gespeicherte Freundes-Geheimnisse (`friends.dat`) bleiben lokal auf deinem PC und sind per Windows-DPAPI verschlüsselt.
- LuzLink ist kostenlos & Open Source (MIT), enthält **keine Spieldateien**, verbindet nur Freunde im Offline-Story-Modus und fasst GTA Online nicht an.

<a name="versionen"></a>

## 📦 Versionen

| Version | Datum | Höhepunkte |
|---|---|---|
| **[0.19.2](https://github.com/acuteflower/luzlink/releases/tag/v0.19.2)** · aktuell | 14.12.2026 | **`OV-28` Fahndungs-Ping-Pong- & `OV-29` Auto-Einstieg-Fixes**: stoppt den 3,1-s-Toast-Spam im Auto (`fakepeer`-Companion-Koordinaten/-Fahrzeugstatus + `WantedSync`-Cooldown & „1 Stern“-Singular), läuft näher an die Beifahrertür (`3,6 m` → `<= 2,1 m`), nutzt Einstiegstempo `3,0`, sofortigen Warp bei Abfahrt/Distanz, Vorpositionierung, Beifahrer-Ausweichsitz & Kollisionsschutz (**`12.290` Checks, `35/35` UDP-Suiten, `500/500` YSC-Natives über `84` Dateien**) |
| **[0.19.1](https://github.com/acuteflower/luzlink/releases/tag/v0.19.1)** | 14.12.2026 | **`S1.11` 6-stellige Räume & Freunde online**, überarbeitetes **5-Tab-F4-Menü** (+ Ablehnen-Buttons, `Card::K uint16_t`, ~50 EN/DE-Meldungen), **`EntitySync` 512 & Polizei-/Kampf-Sync** (Zweiphasen-Priorität, `160` Ambient), **`S14 V2`** Küssen/Hände halten/Herrufen & GXT-Prompts, **3rd-Person-`PhoneTrade`-Fix & `LuzHook`-Konto-/Outfit-Härtung** (`LuzHook.dll` `2.242.048` B), **`S11.2` PostFX-Tracer** & flüssiges Auto-Aufschließen (**`12.279` Checks, `35/35` UDP-Suiten, `500/500` YSC-Natives über `84` Dateien**) |
| **[0.18.1](https://github.com/acuteflower/luzlink/releases/tag/v0.18.1)** | 14.12.2026 | Ruckelfreie Multi-Tick-`AsyncSpawn` / `AsyncGive` (`beginGiveWeapon`) gegen 50–700-ms-Verkehrs-/Tausch-Hänger, Geister-Cleanup (`pollSpawn(0, nullptr)` + Typ-Scan-Fix), `fakepeer --scenario stress` (`24` Autos/Passanten im Wechsel) & `LT1`-Prüfplan (`8.394` Checks, `34/34` UDP-Suiten, `499/499` YSC-Natives über `83` Dateien) |
| **[0.18.0](https://github.com/acuteflower/luzlink/releases/tag/v0.18.0)** | 14.12.2026 | Outfit/Haare/Farbe/Nägel (`_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` + `{kit,0}`/`extra`), getrenntes Fahrzeug-`presetHash` (`+0x2E4`), asynchrone Spawns (`beginSpawn*`/`pollSpawn`), Polizei-/Missions-Parität & Schalldämpfer-Sync, `32` Welt-Blips & `240` IPLs, Charakter-`voiceHash` + echte GXT-Untertitel, Hand-Props & flüssiges Gehen (`8.394` Checks, `34/34` UDP-Suiten, `499/499` YSC-Natives) |
| **[0.17.0](https://github.com/acuteflower/luzlink/releases/tag/v0.17.0)** | 13.12.2026 | Robustes `Strg+V` / `Umschalt+Einfg` / `Enter`-Auto-Paste + Umbruch-`codeIn`, direkte Host-IP-Anzeige (`Öffentlich`/`LAN`), Firewall `Privat & Öffentlich`, Rad/Deg-Fahrzeugrotation & ±180°-Wrap, `477/477` YSC-Natives (`IS_PED_DUCKING`-Blacklist), VODKA `getGameBase()` für `S14`-GXT/Viewport & ruhiges Grüßen (`8.346` Checks, `34/34` UDP-Suiten) |
| **[0.16.2](https://github.com/acuteflower/luzlink/releases/tag/v0.16.2)** | 13.12.2026 | Gehärteter S8-Story-Koop: deterministischer ASLR-freier `flowDigest`, echte `getSavesPath`/`getSaveBackups`-Gast-Save-Rückkehr, Preflight `mods\Luz\saves`, `> 120 m & > 160 m/s` Checkpoint-Schutz, Solo-Protagonist- & Blip-Guard (`8.344` Checks, `34/34` UDP-Suiten) |
| **[0.16.1](https://github.com/acuteflower/luzlink/releases/tag/v0.16.1)** | 13.12.2026 | Flimmerfreie native `TALK`/`TAUNT`-Prompts (`S14`, gepinnte GXT-Hashes + `600 ms` Speech-Silence), S15 Fäuste-Filter `0x5595784F` & Handy-Log, `fakepeer`-Echo-Fix (`34` UDP-Suiten geprüft) |
| **[0.16.0](https://github.com/acuteflower/luzlink/releases/tag/v0.16.0)** | 13.12.2026 | In-Game-Handy-App, `BuckMe Koop` & Cross-Save-Konto-/Bar-/Waffen+12-Aufsatz-/Munitions-Treuhand (`S15`), `6.797` YSC-RVAs + 2 ABI-Fixes, aktualisierte `LuzHook.dll` & F4-Release-Notes |
| **[0.15.0](https://github.com/acuteflower/luzlink/releases/tag/v0.15.0)** | 13.12.2026 | Ziel-Fokus-Menü (`S14`) + GXT-Hook & Null-Lag-Kopfschild, Karten-UI (`S16` Dual-Wegpunkte & klickbarer Dot), Vorab-Checkliste, 256-Entity-Perf + Fixes `OV-24..27`, Release Notes im F4-Menü |
| **[0.14.0](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)** | 13.12.2026 | Deutlich mehr Story-Koop, Einladungscodes, Discord, automatischer Neuabgleich, 1-Klick-Installer |
| [0.12.0-rc.1](https://github.com/acuteflower/luzlink/releases/tag/v0.12.0-rc.1) | 13.12.2026 | Erster öffentlicher Release Candidate: verschlüsselter Kanal, Rollen, gemeinsame Welt, Gesten, Vitalwerte |

[Ganze Versionsgeschichte](docs/releases.de.md) · [Ausführliches Changelog](CHANGELOG.md) · [Prüfsummen für 0.19.2](https://github.com/acuteflower/luzlink/releases/download/v0.19.2/SHA256SUMS.txt)

<a name="bekannte-probleme"></a>

### ⚠️ Bekannte Probleme & offene Nachtests (`0.19.2`)

Gefunden in früheren `0.14.0`–`0.19.1`-Tests. **Die Live-Fixes `OV-28`/`OV-29`, `FIX24`–`FIX27` (`OV-24`–`OV-27`) sowie alle `0.18.0`–`0.19.1`-Pakete stecken komplett in `0.19.2`**; Live-Nachtests auf `0.19.2` (`FIX28`, `FIX24`, `R1–R12`, `LT1`, `PT15`) stehen noch aus, siehe [Test-Übersicht](docs/ingame-tests.md#was-zuerst-geprüft-werden-muss).

| ID | Stand in `0.19.2` | Kurzfassung |
|---|---|---|
| FIX24 | In `0.19.2` nachgehärtet (`OV-29`, Nachtest offen) | Zügiger Einstieg (`3,0`), Abfahrts-Warp, Tür-Vorpositionierung, Ausweichsitz & Kollisionsschutz |
| FIX28 | Fix in `0.19.2` gebaut (`OV-28`, Nachtest offen) | Stoppt 3,1-s-Fahndungs-Ping-Pong (`WantedSync` + `fakepeer`) & korrigiert Singular „1 Stern“ |
| FIX25 | Fix gebaut (Nachtest offen) | Blip-Style auf verifiziertes `0x1857A152` umgestellt |
| FIX26 | `0` Slow-Ticks im 10-Min-Lokallauf (24/24- & 2-PC-Test offen) | `FrameBudgetGovernor`, lockfreier `SwissWorldScanner`, `VirtualQuery` entfernt |
| FIX27 | Fix gebaut (Nachtest offen) | **`BeingRevived`-Timeout & `downSeq_++` gegen Steuerungs-Lock.** Weiterhin mit gesichertem Spielstand testen, bis der Nachtest bestätigt ist |

<a name="testen"></a>

## 🧪 Testet mit uns

Ganz ohne Programmieren. **Zehn Minuten und ein einziger Testfall helfen schon.**

1. Einen Fall aus der [Test-Übersicht](docs/ingame-tests.md) wählen. Gut zum Einstieg: **CH03** (Chat), **PR02** (Ladentür), **CH10** (Ping auf fahrendem Auto).
2. Spielen und notieren, was **jeder** von euch gesehen hat.
3. [Ergebnis melden](https://github.com/acuteflower/luzlink/issues/new?template=playtest.md). Erfolge zählen genauso wie Fehler.

<a name="mitmachen"></a>

## 💜 Mitmachen

| Du bist… | Du kannst… | Hier geht's los |
|---|---|---|
| 🎮 **Spieler** | Zu zweit testen, Fehler und Erfolge melden | [Test-Übersicht](docs/ingame-tests.md) |
| 📸 **Creator** | Screenshots, Clips und Anleitungen schicken | [Medien-Leitfaden](docs/media/README.md) |
| 🌍 **Übersetzer** | Texte verbessern oder eine Sprache ergänzen | [Übersetzungen](CONTRIBUTING.de.md#uebersetzungen) |
| 💻 **Entwickler** | Probleme beheben, Features bauen, Tests schreiben | [Entwickler-Leitfaden](CONTRIBUTING.de.md#code) |
| 🔌 **Mod- oder Launcher-Autor** | Eine Integration mit uns planen | [Vorschlag](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) |

Der **[Leitfaden zum Mitmachen](CONTRIBUTING.de.md)** erklärt alles. Deutsch und Englisch sind beide willkommen.

<!-- community:start -->
## Mach mit bei LuzLink

Wir freuen uns über Kooperationen. Ob ihr einen Abend mit uns testet oder LuzLink in euren Launcher integrieren möchtet, eine kurze Idee auf Deutsch oder Englisch reicht für den Anfang.

- **Gemeinsam testen** — Fahrt zu zweit dieselbe Strecke. Verschwindet der Beifahrer, beschreibt die erste Abweichung zwischen euren Ansichten und ob ein erneuter Beitritt hilft.
- **Eine Integration entwickeln** — Ihr entwickelt einen Launcher oder eine andere Koop-Mod? Nennt uns euren Ziel-Build und den Updateweg. Gemeinsam können wir Abhängigkeiten prüfen und einen ersten Kompatibilitätstest planen.
- **Beide Perspektiven zeigen** — Wir freuen uns über Bildpaare, kurze Clips und Anleitungen. Sagt uns, wie wir euch nennen dürfen. Blendet vor dem Teilen Codes, Adressen und Discord-Namen aus.

[Kooperation vorschlagen](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) · [Mitmachen](https://github.com/acuteflower/luzlink/blob/main/CONTRIBUTING.md) · [Screenshot-Leitfaden](https://github.com/acuteflower/luz/blob/main/docs/brand/ingame/README.md)

<!-- community:end -->

<a name="faq"></a>

## ❓ FAQ

<details>
<summary><b>Ist das GTA Online?</b></summary>

Nein. LuzLink verbindet zwei Story-Modus-Spiele direkt miteinander und hat mit GTA Online nichts zu tun.
</details>

<details>
<summary><b>Brauchen wir einen Server oder eine Portfreigabe?</b></summary>

Meistens nicht. Einer hostet im eigenen Spiel. LuzLink probiert LAN, IPv6, die automatische Portfreigabe des Routers und Hole-Punching. Blockt ein Netz alles, helfen ein VPN wie Tailscale oder das eigene Relay.
</details>

<details>
<summary><b>Können mehr als zwei Leute spielen?</b></summary>

Nein. LuzLink ist für genau zwei gebaut: Jason und Lucia.
</details>

<details>
<summary><b>Brauchen beide das Spiel?</b></summary>

Ja, jeder braucht eine eigene Kopie und einen eigenen PC. LuzLink liefert keine Spieldateien mit.
</details>

<details>
<summary><b>Kann mein Spielstand kaputtgehen?</b></summary>

LuzLink sichert vor riskanten Schritten und hält das Koop-Profil des Gasts getrennt, der Story-Koop ist aber experimentell. Macht eine eigene Sicherung.
</details>

<details>
<summary><b>Wie aktualisiere oder entferne ich es?</b></summary>

`Update-LuzLink.cmd` oder `Uninstall-LuzLink.cmd` aus dem Download-Paket starten, bei geschlossenem Spiel.
</details>

<details>
<summary><b>Ist das erlaubt?</b></summary>

LuzLink ist ein kostenloses MIT-Open-Source-Fanprojekt ohne Spieldateien, läuft ausschließlich mit Freunden im Offline-Story-Modus und berührt GTA Online nicht. Unabhängiges Fanprojekt ohne Verbindung zu Rockstar Games oder Take-Two Interactive.
</details>

## 🩺 Wenn etwas hakt

| Problem | Das hilft |
|---|---|
| **F4** fehlt | Im aktiven VODKA-Ordner `mods/LuzHook.dll`, `mods/Luz/LuzLink.asi` und `mods/Luz/LuzLink.luz.json` prüfen und neu starten |
| Keine Verbindung | Erst LAN testen und **F4 → Diagnose** ansehen |
| Versionen passen nicht | Auf beiden PCs dasselbe Release installieren |
| Etwas anderes | [Issue eröffnen](https://github.com/acuteflower/luzlink/issues/new/choose). Codes, Adressen, Spielstände und Rohlogs privat halten |

## 📚 Dokumentation

[Doku-Übersicht](docs/README.md) · [Bauen und Entwickeln](DEVELOPMENT.md) · [Mitmachen](CONTRIBUTING.de.md) · [Versionsgeschichte](docs/releases.de.md) · [Hilfe](SUPPORT.md) · [Sicherheit](SECURITY.md)

---

<div align="center">

**Teil der Luz-Familie** · [Luz Mod-Manager & LuzHook SDK](https://github.com/acuteflower/luz)

Wenn ihr GTA 6 zusammen spielen wollt, hilft ein ⭐ anderen, das Projekt zu finden.

<sub><a href="LICENSE">MIT-Lizenz</a> · Unabhängiges Fanprojekt ohne Verbindung zu Rockstar Games oder Take-Two Interactive.</sub>

</div>
