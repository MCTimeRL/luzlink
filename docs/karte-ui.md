# Säule 16 (`S16`): Karten-UI, Unabhängige Wegpunkte & Interaktiver Partner-Dot

Deckt **`S16.1–S16.5`** ab. Stand: **vollständig im Code gebaut (`◐` `build/s16`, 2026-12-13, bereit zur Spielabnahme `UI16-01..UI16-07`)**, Protokoll **`Ev::MapUi = 33`** (belegt), Testport **`27339`**, INI-Sektion **`[mapui]`**.
Alle Engine-Befunde zu GTA VI `1.0.2.1` stehen in [research/karte-ui.md](research/karte-ui.md), Testfälle `UI16-01..UI16-07` in [live-tests.md](live-tests.md). *(Hinweis: `S15` ist im Masterplan bewusst als freier Platzhalter belassen.)*

| Teil | Wo | Aufgabe | Skript-Last |
|---|---|---|---|
| **Core (`luzlink-core`)** | `core/include/luzlink/mapui.h`, `core/src/mapui.cpp`, `core/include/luzlink/comms.h` | Getrennte Dual-Waypoints, Beifahrer-Minimap-Stack (Sichern/Wiederherstellen), `FollowPartner`-Tracking-Logik, `Ev::MapUi = 33` Wire-Codec (Bounds-geprüft) | `0` (ohne Spiel-Header) |
| **Plugin (Fiber & Blips)** | `plugin/mapui.h`, `plugin/mapui.cpp`, `plugin/comms.cpp`, `plugin/ghost.cpp` | Eigener + Partner-Wegpunkt-Blip (`0x1857A152u` + Farbe/Skala), Beifahrer-GPS-Route ohne Echo, Follow-Updates (`>= 1 s` / `>= 15 m`), Pause-Map-SEH-Bridge | `< 0,05 ms`/Tick (`4 Hz` Polls) |
| **UI (`luzui` Render-Thread)** | `plugin/card.cpp`, `plugin/card_comms.cpp`, `plugin/card_mapui.cpp`, `plugin/view.h` | `MapUiProbe` (SEH read-only `g_pauseMap` @ `0x74FC260`), Pause-Map-HUD-Ausblendung (`+0x490`), Pause-Map-Hover-Infokarte (`+0x4BC` / `+0x430`), Einzelklick-Handler, kompakte Beifahrer-Navi-Pille an Minimap, F4-Schalter | `0,00 ms` Skript-Last |
| **Tests & Tooling** | `tests/mapui.inc`, `tools/fakepeer.cpp`, `tools/test-mapui.py`, `manifests/LuzLink.luz.json` | Offline-State-/Fuzz-Tests, `fakepeer --scenario mapui` (Port `27339`), 2-Prozess-UDP-Suite & `i18n.de`-Einträge | — |

---

## 1. Kernfunktionen (`S16.1 – S16.5`)

### `S16.1` Unabhängige Koop-Wegpunkte — Beide auf Karte & Minimap sichtbar
Löst die alte Einschränkung aus `S10.3` (`WaypointMode::Adopt` überschrieb bisher blind den eigenen Wegpunkt):
- **Volle Unabhängigkeit:** Host und Gast können jederzeit unabhängig voneinander eigene GTA-Wegpunkte setzen und löschen. Keiner überschreibt das Ziel des anderen; es gibt keinen `1,5 s`-Host-Konflikt-Zwang mehr.
- **Doppelte Kartenanzeige:**
  - **Dein Wegpunkt:** der normale native GTA-VI-Wegpunkt mit GPS-Route.
  - **Partner-Wegpunkt:** erscheint gleichzeitig auf Weltkarte **und** Minimap als eigener, optisch klar vom Spieler-Dot unterscheidbarer Ziel-Blip (`kMarkerStyle = 0x1857A152u`, Partner-Farbe nach Figur Jason Blau / Lucia Orange bzw. eigenem Maßstab/Puls-Modifikator, deutlich kleiner/anders als der Spieler-Dot).
- **Rückwärtskompatibilität:** Bestehende `Ev::Comms (22)` `WaypointSet` / `WaypointClear`-Ereignisse speisen `DualWaypointSync` nahtlos mit, sodass `comms.inc` / `test-comms.py` vollständig grün bleiben.

### `S16.2` Verlustfreie Minimap-Übernahme beim Mitfahren im Partner-Auto
- **Auslöser:** Lokaler Spieler sitzt als **Beifahrer** im selben Fahrzeug wie der Partner (`sameVehicle && !localIsDriver`) und der Partner hat einen aktiven Wegpunkt (`peerWaypoint.active`).
- **Verlustfreier Lebenszyklus:**
  1. **Sichern & Übernehmen:** Beim Einsteigen (oder sobald der Fahrer unterwegs einen Wegpunkt setzt) merkt sich `PassengerNavController` deinen bisherigen eigenen Wegpunkt (`savedOwnWaypoint_`) und setzt auf deiner Minimap per `HUD::_SET_NEW_WAYPOINT_AT_COORD` automatisch die GPS-Route zum Ziel des Fahrers.
  2. **Echo-Sperre (`adoptedFromDriver_`):** Die übernommene Fahrer-Route wird **nicht** als „neuer eigener Wegpunkt“ über das Netz zurückgemeldet.
  3. **Manueller Vorrang im Auto:** Setzt du während der Fahrt bewusst einen **eigenen neuen Wegpunkt**, respektiert `S16.2` deinen Wunsch (`manualOverrideInRide_ = true`) — deine Route wird für diese Fahrt nicht wieder automatisch vom Fahrer überschrieben, bis du sie löschst oder neu einsteigst.
  4. **Automatische Rückkehr beim Aussteigen:** Steigst du aus (oder endet die gemeinsame Fahrt / verlässt der Partner das Ziel), räumt `S16.2` die Beifahrer-Route auf und stellt deinen gesicherten `savedOwnWaypoint_` automatisch wieder per `_SET_NEW_WAYPOINT_AT_COORD` her (oder räumt sauber auf, falls du vorher keinen hattest).
- **Minimap-Navi-Pille (`luzui`):** Während die übernommene Fahrer-Route aktiv ist, erscheint dezent an der Minimap eine schmale Status-Pille (z. B. *„Route von Jason · 1,2 km“*; darunter bei gesichertem Ziel klein *„Dein Ziel pausiert“*).

### `S16.3` Interaktive GTA-VI-Pause-Karte (`g_pauseMap` @ `0x74FC260`): Hover, Einzelklick & Live-Verfolgung
Basierend auf dem in GTA VI `1.0.2.1` verifizierten Pause-Map-Manager (`g_pauseMap` @ `0x74FC260`, Details in [research/karte-ui.md](research/karte-ui.md)):
- **Sichere SEH-Erkennung (`MapUiProbe`, 0 Natives im Render-Thread):**
  - Läuft nur bei bestätigtem Build (`1794606036`, ansonsten sauberer F4-/Minimap-Fallback ohne Absturz).
  - Liest lockfrei unter `__try/__except`:
    - `g_pauseMap + 0x490` → Pause-Karte aktiv/offen,
    - `g_pauseMap + 0x4BC` (+ Radius-Fallback gegen `g_pauseMap + 0x430` Cursor-Weltposition) → ob der Karten-Cursor gerade auf dem **Partner-Dot** oder dem **Partner-Wegpunkt-Dot** liegt.
- **Hover-Infokarte auf der Pause-Karte (`luzui`):**
  - Fährt man auf GTA VIs nativer Pause-Karte über den **Partner-Dot**, blendet `luzui` eine kompakte Glas-Infokarte ein: *Name, Figur (Jason/Lucia), Status (im Auto / zu Fuß / Am Boden / pausiert), Entfernung* + klare Aktion **`Linksklick / A: Wegpunkt auf Partner (folgt live)`**.
  - Fährt man über den **Partner-Wegpunkt-Dot**, zeigt die Infokarte: *„Ziel von Jason/Lucia · X km“* + **`Linksklick / A: Partner-Route übernehmen`**.
- **Einzelklick-Sofortaktion (ohne Popup-Menü):**
  - **1× Klick auf Partner-Dot:** Setzt sofort deinen Wegpunkt auf den Partner **und aktiviert „Partner-Ziel live verfolgen“ (`FollowPartner`)**.
    - Solange `FollowPartner` aktiv ist und der Partner sich weiterbewegt, zieht `LuzLink` deinen Wegpunkt ratenlimitiert (`>= 1000 ms`, ab `>= 15 m` Bewegung) sanft mit.
    - **Sauberer Auto-Stopp:** Sobald du selbst manuell einen anderen Wegpunkt setzt, den Wegpunkt ausschaltest (`SET_WAYPOINT_OFF`) oder auf `<= 35 m` beim Partner ankommst, endet `FollowPartner` selbstständig mit kurzer Toast-Bestätigung.
  - **1× Klick auf Partner-Wegpunkt-Dot:** Übernimmt direkt das Ziel des Partners als deinen nativen Wegpunkt (statisch am Zielpunkt, damit `FollowPartner` dabei beendet wird).
  - **Übrige Karte unberührt:** Außerhalb der beiden Koop-Dots bleiben Klicks & Wegpunkt-Bedienung der nativen GTA-VI-Karte zu 100 % unverändert.
- **F4-Fallback:** Unter `F4 → Sitzung` stehen dieselben Aktionen (*„Wegpunkt auf Partner (live folgen)“* & *„Partner-Wegpunkt übernehmen“*) jederzeit als Ein-Klick-Zeilen bereit.

### `S16.4` Intelligenter HUD- & Minimap-Schutz (`luzui`, `0,00 ms` Skriptlast)
- Sobald `MapUiProbe` (`+0x490`) bzw. das aktive Pause-Menü eine geöffnete native GTA-Karte meldet, blendet `luzui` **Partner-Box oben links, 3D-Namensschilder über Köpfen, Bildschirmrand-Kompasspfeile (`S10.8*`) und den geschlossenen In-Game-Chat** sanft aus — kein Overlay überdeckt mehr GTA VIs Karte! Sobald die Karte schließt, blenden alle Elemente wieder sauber ein.
- Der bestehende Hinweis aus `docs/comms.md` (*„Oben links, solange keine Karte offen ist“*) wird damit endlich echt durchgesetzt.

### `S16.5` Protokoll `Ev::MapUi = 33`, Diagnose (`S1.9`), Manifest, `fakepeer` & Tests
- **Protokoll `Ev::MapUi = 33`** (zuverlässig, geordnet, `<= 28 B`, Codec in `core/src/mapui.cpp`):
  - Synchronisiert präzise Wegpunkt-Besitzer/Modus-Metadaten, z. B. `WaypointSyncState` (`ownActive`, `ownPos`, `trackingPartner`), `FollowNotify` (*„Partner hat Wegpunkt auf dich gesetzt“* optional als dezenter Feed-Hinweis) und Diagnose-Echo.
  - **Striktes Misstrauen gegen jedes Paket:** Ungültige Ops/Flags, NaN/Inf oder Koordinaten außerhalb `|xyz| <= kWorldLimit` werden sauber mit `false` abgewiesen (`RateLimiter` gegen Spam).
- **Diagnose (`S1.9`):**
  - `EvKind::MapUi`, CSV-Spalten `ev_mapui_in,ev_mapui_out`, F4-Diagnose-Zeile *„Karten-UI & Wegpunkte (S16)“* (Eigener/Partner-Wegpunkt, Beifahrer-Adopt-Status, `FollowPartner` aktiv, Pause-Map-Probe-Status `RE ok | Fallback`) und Block `MapUi (S16)` in `diag-*.txt`.
- **Einstellungen (`[mapui]` in `settings\LuzLink.ini` & `F4 → Einstellungen` + `manifests/LuzLink.luz.json` 100 % `i18n.de`):**
  - `enabled=1`, `independent_waypoints=1`, `passenger_adopt=1`, `clickable_dots=1`, `follow_partner_wp=1`, `hide_hud_on_map=1`, `minimap_pill=1`, `hover_card=1`, `pause_map_re=1`, `follow_interval_ms=1000`, `arrive_dist_m=35`, `diag_probe=0` (`1` loggt `F15`-MapState-Übergänge ins `LuzHook.log`).
- **`fakepeer` & Prüfungen:**
  - `fakepeer --scenario mapui` (Standard-Testport `27339`): setzt unabhängigen eigenen Wegpunkt, wechselt in Fahrer-Rolle mit aktivem Ziel (`S16.2` Beifahrer-Minimap-Übernahme testen!), bewegt sich für `FollowPartner`-Nachführung (`S16.3`) und verarbeitet `Ev::MapUi = 33`.
  - 2-Prozess-UDP-Suite `tools/test-mapui.py` (ephemerer Port, Clean LAN & `30 % Loss`): prüft Dual-Waypoints, verlustfreie Beifahrer-Adopt/Restore-Sequenz, `FollowPartner`-Tracking + Ankunft + `Ev::MapUi`-Junk-Schutz.
