# LuzLink: Verbindliche Entwicklungs-Richtlinien & Protokoll-Registry

Stand: 2026-12-13 (ab LuzLink `0.13.0`, Protokoll 5 · GTA VI `1.0.2.1` Build `1794606036` unter VODKA).

Dieses Dokument ist die **verbindliche technische Leitplanke für alle Säulen-Agenten**. Der Overseer prüft alle Einbauten regelmäßig gegen diese Vorgaben und protokolliert Befunde sowie offene Korrekturaufträge in [öffentlicher Prüfstand](release-checks.md).

---

## 1. Rollenverteilung & Pflichtlektüre vor jedem Start

1. **Beauftragung:** Der Projektleiter weist jedem Agenten gezielt seine Säule / Aufgabe zu.
2. **Pflichtlektüre vor der ersten Codezeile:**
   - Diese Datei ([docs/richtlinien.md](richtlinien.md)) — insbesondere die **reservierte ID-Registry (§2)** und die **GTA-VI-Blacklist (§4)**.
   - [docs/research/native-quellen.md](research/native-quellen.md) — **verifizierte externe Native-/ABI-Audits (`VISE v0.5.0` 1.051 ABI-Patches & `re-deep`-Berichte, `ragetools` Structs/Enums, `NotHGM`/`shyncf`-Hashes sowie fertige Engine-RVAs aus dem lokalen VODKA-Runner-Quellcode)**.
   - [öffentlicher Prüfstand](release-checks.md) — offene Qualitätsmängel, Integrationshinweise und konkrete Korrekturaufträge prüfen.
   - Den jeweiligen Säulen-Abschnitt in [docs/masterplan.md](masterplan.md) sowie bestehende Detail-/Research-Docs in `docs/` und `docs/research/`.
3. **Datei-Zuständigkeiten in der Doku:**
   - Jeder Säulen-Agent pflegt seine eigene Subsystem-Doku `docs/<thema>.md` (und Engine-Funde in `docs/research/<thema>.md`) und trägt neue Spieltests in [docs/live-tests.md](live-tests.md) sowie seinen Abschnitt in [CHANGELOG.md](../CHANGELOG.md) ein.
   - Der **Overseer** führt [öffentlicher Prüfstand](release-checks.md), hält [docs/masterplan.md](masterplan.md), [docs/konzept.md](konzept.md) und das Testabend-Runbook in [docs/live-tests.md](live-tests.md) übergreifend synchron und prüft alle Änderungen.

---

## 2. Verbindliche Protokoll- & Ressourcen-Registry (Kollisionsschutz)

Alle Agenten arbeiten im selben Repository (`dev\luzlink`). **Niemals eigene `Msg`-, `Ev`- oder `StateKey`-Nummern durch bloßes „+1 ans Ende hängen“ vergeben!** Jede Säule nutzt ausschließlich ihren unten vorab reservierten Slot. Wird ein zusätzlicher Slot benötigt, muss er zuerst hier in den freien Reserve-Pool eingetragen werden.

### 2.1 Zustandsnachrichten `Msg` (`uint8_t`, `core/include/luzlink/wire.h`)

Unzuverlässiger Echtzeit-Kanal (`Link::send`) sowie Zeitstrahl-Einträge für Geist (`F9`) und `.lzlg`-Aufnahmen.

| ID | Enum-Name | Säule | Status | Payload / Zweck |
|---|---|---|---|---|
| `1` | `Msg::Ped` | S1.1 / S2.3 | **belegt** | `PedState` (30 / 38 B, 18 `Move`-Werte, `sharedVehicle`-Bit) |
| `2` | `Msg::Vehicle` | S4.1 / S1.8 | **belegt** | `VehicleState` (31 / 39 B, vom Fahrer gesendet) |
| `3` | `Msg::Hello` | S1.2 / S1.3 | **belegt** | Handshake-Marker (Legacy/Wire) |
| `4` | `Msg::Bye` | S1.2 | **belegt** | Geordnetes Sitzungsende |
| `5` | `Msg::Combat` | S5.1 / S5.2 | **belegt** | `CombatState` (24 B: Waffe, Flags, Zielpunkt, Schusszähler) |
| `6` | `Msg::World` | S3.2 | **belegt** | `WorldState` (18 B: Uhrzeit & Wetter-Blend vom Host, 1 Hz) |
| `7` | `Msg::Event` | S1.2 | **belegt** | Hülle für zuverlässige Ereignisse (`Ev`, `events.h`) |
| `8` | `Msg::Animation` | S2.4 | **belegt** | Laufende Pose/Interaktion (40 B, 400 ms Refresh & `.lzlg`) |
| `9` | `Msg::Entity` | S3.1 | **belegt** | `EntityMessage` Zustandsstrom pro geteilter `NetId` |
| `10` | `Msg::Vitals` | S2.7 | **belegt** | `VitalsState` (18 B: Leben, 6-Zonen-Rüstung, Ausdauer) |
| `11` | `Msg::Appearance` | S2.6 | **belegt** | Outfit, Kits & Oberfläche für Geist (`F9`) und `.lzlg` |
| `12` | `Msg::VehicleDetail` | **S4.4–S4.7** | **belegt** | `VehicleDetailState` (23 B: Schaden, Reifen/Scheiben/Türen, RAGE-VI-Licht/Blinker/Hupe, `VehicleKind`, Rotor/Fahrwerk/Anker) |
| `13` | `Msg::AimOrMelee` | **S5.3–S5.5** | **belegt** | `AimOrMeleeState` (15 B: Nahkampf-Haltung, Ziel-`NetId`, Waffe, `swingSeq`, inkl. `.lzlg`) |
| `14` | `Msg::FarPresence` | **S9.1 / S9.2 / S3.10** | **belegt** | `FarPresenceState` (26 B: 1-Hz-Fern-Blip-Koordinate, Heading, Tempo, `interiorId` & Flags `> 320 m`) |
| `15` | `Msg::Population` | **S3.3** | **belegt** | `PopulationState` (17 B: Modus, Flags, Ambient-Budget & persistente Dichte-Caps Host → Gast) |
| `16` | `Msg::StorySync` | **S8.4–S8.9** | **belegt** | `StorySyncState` (`storycoop.h`: Story-/Begleiter-/Zuschau-Kamerastrom auf `StateKey 11`) |
| `17..31` | *(frei)* | Reserve | offen | Nur nach Reservierung in dieser Tabelle vergeben |

### 2.2 Zuverlässige Ereignisse `Ev` (`uint8_t`, `core/include/luzlink/events.h`)

Geordnet, genau einmal zugestellt, bei Bedarf automatisch bis `256 KB` fragmentiert (`Link::post`).

| ID | Enum-Name | Säule | Status | Payload / Zweck |
|---|---|---|---|---|
| `1` | `Ev::Profile` | S1.3 | **belegt** | Name, Figur, LuzLink-Version, aktive Mod-Liste |
| `2` | `Ev::World` | S3.2 | **belegt** | Zuverlässiger Wetterwechsel vom Host |
| `3` | `Ev::Probe` | S1.2 | **belegt** | Kanal-Test Hinweg (200 Events + 64 KB Blob) |
| `4` | `Ev::ProbeEcho` | S1.2 | **belegt** | Kanal-Test Echo |
| `5` | `Ev::Notice` | S1.2 / S10.7 | **belegt** | Kurzmeldung für den Luz-Feed |
| `6` | `Ev::Role` | S1.5 / S2.1 | **belegt** | Rollenzuteilung & gemeinsamer Tausch (`Assign/Ask/Cancel/Go`) |
| `7` | `Ev::Pause` | S1.7 | **belegt** | Pausemenü / Ladebildschirm über `pauseBeat`-Thread |
| `8` | `Ev::Motion` | S2.3 | **belegt** | Zeitgestempelter Sonderbewegungs-Wechsel |
| `9` | `Ev::SyncCheck` | S1.9 / S12.6 | **belegt** | 5-s-Desync-Abgleich über alle 6 Achsen inkl. `Census` |
| `10` | `Ev::Animation` | S2.4 | **belegt** | Beginn, Ablösung und Ende von Gesten & Interaktionen |
| `11` | `Ev::Entity` | S3.1 | **belegt** | `Create/Hide/Delete/Ask/Deny/Give/Confirm/Update` |
| `12` | `Ev::Speech` | **S2.8** | **belegt** | Ambient-Speech-Kontext (`speech.h`, `[ghost] speech=1` Standard an, 35-m-Filter) |
| `13` | `Ev::Vitals` | S2.7 | **belegt** | `Initial`, `Died`, `Respawned`, `ArmourBroken` |
| `14` | `Ev::Appearance` | S2.6 | **belegt** | Kanonische Outfit-Kits + Oberflächenwerte im Koop |
| `15` | `Ev::Damage` | **S5.6 / S5.7 / S5.9** | **belegt** | `DamageEvent` (40 B: `Hit`, S5.7 `Killed`, S5.9 `FriendlyFireSync`, 6-Zonen-Rüstung) |
| `16` | `Ev::Downed` | **S5.8** | **belegt** | `DownedEvent` (30 B: Niederschlag, Bleedout-Timer, `ReviveStart/Cancel/Complete`, `GiveUp`, `Respawn`, `BothDownRespawn`) |
| `17` | `Ev::VehicleAction` | **S4.2–S4.10** | **belegt (`1..19`)** | Sub-Tags `1..7` S4.2/S4.3 (`vehicles.h`), `8..14` S4.5/S4.6 (`vehdetail.h`), `15..18` S4.9/S4.10 (`vehowner.h`), `19` S4.2+ Autoradio (`vehicles.h`) |
| `18` | `Ev::ProjectileExplosion` | **S3.7 / S5.4** | **belegt (`1..6`)** | Sub-Tag `1..4`: autoritative Explosion & TTL-Feuer (`explosions.h`); Sub-Tag `5..6`: S5.4 `ThrowStart`/Update (`throwables.h`) |
| `19` | `Ev::Melee` | **S5.5** | **belegt** | `MeleeEvent` (30 B: `Strike`/`Heavy`/`Kick`/`Shove`/`Takedown`, Ziel, Heading, Impuls) |
| `20` | `Ev::Wanted` | **S3.4 / S6.2 / S6.5** | **belegt** | `WantedEvent` (28 B: `State`, `CrimeReport`, `Decouple`, Nahbereichs- & Host-Autoritäts-Fahndung) |
| `21` | `Ev::WorldProp` | **S3.5 / S3.6** | **belegt** | `WorldPropOp 0..5`: 64-Bit-Tür-Overrides/`DoorSnapshot`, Owner-First-Pickup-Vergabe & `PropBroken` (`worldprops.h`) |
| `22` | `Ev::Comms` | **S10.3 / S10.4 / S10.5** | **belegt (`1..4`)** | Sub-Tag `1` Chat, `2` `WaypointSet`, `3` `WaypointClear`, `4` S10.4 `Ping3D` (`comms.h`) |
| `23` | `Ev::Robbery` | **S6.1–S6.5** | **belegt** | `RobberyEvent` (32 B: `StoreThreat/State`, `LootClaim/Grant/Deny/Split`, `HostageIntimidate/Reaction`, `EscapeCover/Clear`, `robbery.h`) |
| `24` | `Ev::Economy` | **S7.1–S7.7** | **belegt (`1..10, 15, 20..29`)** | `1..10` `EconomyEvent` (`economy.h`), `15` `WeaponModsEvent` (S7.4 Aufsätze/Schalldämpfer/Taschenlampe), `20..29` `ShopEvent` (`shops.h`: Läden, Werkstatt, Unterkünfte, 4-Slot-Garage, `+6 h`-Schlaf) |
| `25` | `Ev::Presence` | **S9.2 / S9.3 / S9.4 / S9.5** | **belegt** | Interior-Betreten/-Verlassen + Portal-Tracker-Refresh, Nebenaktivität (`presence.h`), Partner-Flug-/Missions-Einladung |
| `26` | `Ev::Resync` | **S12.6** | **belegt** | Gezielte Desync-Selbstheilung (`resync.h`: `Request`, `EntitySummary`, `Ack` über alle 5 Achsen) |
| `27` | `Ev::SaveTransfer` | **S8.1 / S8.10** | **belegt** | Stückweiser SARC-Spielstand-Transfer (`<= 4 MiB`, `8 KiB`/Tick, SHA-256-gebunden, `story.h`) |
| `28` | `Ev::MissionState` | **S8.2 / S8.8 / S8.9 / S8.10** | **belegt** | `MissionEvent` (`mission.h`) + `StoryCoop` Ziele/Checkpoints/`CompanionHint`/`StoryDigest`/`SaveCheckpoint` (`storycoop.h` / `dialogue.h`) |
| `29` | `Ev::Dialogue` | **S8.6** | **belegt** | Gesprächszeilen, `luzui`-Untertitel, Speech-Context & Handy-Anruf-Status (`dialogue.h`) |
| `30` | `Ev::Cutscene` | **S8.7 / S8.5** | **belegt** | Sub-Typ `0x85`: S8.5 Story-Switch-Ruhephase (`story.h`); S8.7 `fwAnimScene`-Lockstep & Kino-Blende (`storycoop.h`) |
| `31` | `Ev::WorldState` | **S3.9** | **belegt** | Host → Gast Laufzeit-Weltzustand (`Snapshot`/`Diff`: 64-Bit-IPLs, Interior-EntitySets & Story-Flow-Digest) |
| `32` | `Ev::Interaction` | **S14.4** | **belegt** | Ziel-Fokus-Aktionen (`Greet`/`Ack`/`CompanionHold`/`ActionHint`, `interaction.h`, 15 B <= 24 B) |
| `33` | `Ev::MapUi` | **S16.5** | **belegt** | Karten-UI, Dual-Wegpunkt-Besitzer/Tracking (`WaypointSyncState`/`FollowNotify`/`RouteAck`, `mapui.h`, 22 B <= 28 B) |
| `34` | `Ev::PhoneTrade` | **S15.1** | **reserviert** | Handy-, `BuckMe`- & Cross-Save-Handelsbrücke (`Offer`/`Accept`/`Escrow`/`Commit`/`Rollback`, `phonetrade.h`) |
| `35` | `Ev::Friend` | **S1.11** | **belegt** | Freundesliste: `Hello` (PlayerId + Name) beidseitig beim Verbinden, `Secret` (32-B-Raumgeheimnis) Host → Gast (`room.h`, `docs/raeume.md`) |
| `36..47` | *(frei)* | Reserve | offen | Nur nach Reservierung in dieser Tabelle vergeben |

### 2.2b Klartext-Pakettypen `Packet` (`uint8_t`, erstes Byte, `core/include/luzlink/link.h`)

| Wert | Name | Säule | Status |
|---|---|---|---|
| `0x03` | `OldHello` | S1.3 | belegt (Abweisung alter Versionen) |
| `0x10` / `0x11` / `0x12` | `Hello` / `Welcome` / `Refuse` | S1.2 / S1.3 | belegt |
| `0x20` | `Data` | S1.2 | belegt (verschlüsselt) |
| `0x13` | `Punch` | **S1.10** | **belegt**: Hole-Punch-Sonde (Sitzung + Nonce, sonst nichts) |
| `0x14` | `Beacon` | **S1.10** | **belegt**: LAN-Beacon (Name, Figur, Port, Schlüssel-Fingerabdruck) |
| `0x15` | `RelayHello` | **S1.10** | **belegt**: Anmeldung am selbst gehosteten Relay |
| `0x16` | `Room` | **S1.11** | **belegt**: Raum-Treffen, 2. Byte `1` Probe · `2` Answer (Einladungscode, HMAC) · `3` Knock (`room.h`); **S1.11b** Freunde online `4` Status · `5` Anfrage · `6` JoinAsk · `7` JoinCode (`friendnet.h`); `8..255` frei |
| `0x17..0x1F` | *(frei)* | Reserve | nur nach Eintrag hier |
| `0x64` (`'d'`) | KRPC | **S1.11** | **belegt**: BitTorrent-DHT-Antworten (bencode-Dictionary, BEP 5) auf dem Spielsocket; nur Antworten auf eigene Anfragen werden ausgewertet |

INI für S1.11: `[net] dht=` (Startknoten, `off` schaltet die Raumsuche übers Internet ab); neue Sektion `[friends]` (`id=` eigene PlayerId, `remember=`, `online=` Online-Status S1.11b). Freundesliste in `mods\Luz\LuzLink\friends.dat` (DPAPI).
INI für S1.10: Schlüssel in `[net]` (`stun=`, `upnp=`, `ipv6=`, `lan=`, `relay=`); neue Sektion `[invite]` (reserviert). INI für **S14**: `[interaction]`. INI für **S15 (reserviert)**: `[phonetrade]`. INI für **S16**: `[mapui]`.
Bauordner: S1.10 `build/s110` · S9.2/S9.3 `build/s9` · S10.4/S10.8* `build/s1048` · **S12.4* Begleiter-`fakepeer` `build/s124`** · S12.9 `build/s129` · **S12.10 Härtung & Performance `build/hardening`** · **S13 Discord RPC `build/s13`** · **Live-Fix (`OV-24..OV-26`) `build/fix_live`** · **S14 Ziel-Fokus-Interaktionen `build/s14`** · **S15 Handy- & Handels-Brücke `build/s15`** · **S16 Karten-UI `build/s16`** · **S1.11 Räume & Freunde `build/rooms`**.

### 2.3 `Link::send` State-Keys (`uint32_t`, Deduplizierung im S1.8-Budget)

| Key | Kanal (`Channel`) | Belegung |
|---|---|---|
| `1` | `Channel::Self` | `Msg::Ped` (eigene Figur) |
| `2` | `Channel::Vehicle` | `Msg::Vehicle` (eigenes gefahrenes Auto, Nicht-S3.1-Pfad) |
| `3` | `Channel::Combat` | `Msg::Combat` (Waffe, Zielen, Schüsse) |
| `4` | `Channel::World` | `Msg::World` (Uhrzeit & Wetter) |
| `5` | `Channel::Self` | `Msg::Animation` (laufende Geste/Pose) |
| `6` | `Channel::Combat` | `Msg::Vitals` (Leben, Rüstung, Ausdauer) |
| `7` | `Channel::Vehicle` | `Msg::VehicleDetail` (**S4.4–S4.7** Schaden, RAGE-VI-Licht/Blinker/Hupe & Fahrzeugtyp-Details) |
| `8` | `Channel::Combat` | `Msg::AimOrMelee` (**S5.5** Nahkampf-Haltung & Zielbindung) |
| `9` | `Channel::World` | `Msg::FarPresence` (**S3.10 / S9.1** 1-Hz-Fern-Präsenz & Fern-Blip `> 320 m`) |
| `10` | `Channel::World` | `Msg::Population` (**S3.3** Nahbereichs-Verkehr & Dichte-Caps) |
| `11` | `Channel::Self` | `Msg::StorySync` (**S8.4 / S8.9** Begleiter-Koordinate & Zuschau-Kamera) |
| `0x10000u \| NetId` | `Vehicle` / `Near` / `Far` | **S3.1 `EntitySync`** (`65537..131071`, exklusiv für geteilte Entities!) |

### 2.4 Isolierte Build-Ordner, `fakepeer`-Testports & INI-Sektionen

1. **Build-Isolierung (Pflicht bei paralleler Arbeit):**
   - Niemals unkoordiniert im gemeinsamen Hauptordner `build/` kompilieren, während andere Agenten oder das Spiel aktiv sind (PDB-/ASI-Sperrkonflikte!).
   - Jeder Säulen-Agent kompiliert und prüft in seinem eigenen Unterordner `build/<saeule>`:
     ```powershell
     cmake -S . -B build/<saeule> -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="../luzhook"
     cmake --build build/<saeule> --config Release
     powershell -ExecutionPolicy Bypass -File tools/test.ps1 -BuildDir build/<saeule>
     ```
   - Erst für die vom Projektleiter gewünschte finale Bereitstellung wird `build/` aktualisiert.
2. **`fakepeer`-Port-Zuweisung:**
   - Automatisierte Python-Tests (`tools/test-*.py`) binden **immer** einen freien ephemeren Port (`socket.bind(('127.0.0.1', 0))`).
   - Für manuelle Spieltests in `docs/live-tests.md` gelten feste Standardports pro Säule:
     `27315` Spielstandard · `27320–27323` Basis/Kompatibilität · `27324` S2.4 Gesten · `27325` S2.6 Aussehen · `27326` S2.7 Vitalwerte · `27327` S4 Fahrzeuge · `27328` S5 Kampf · `27329` S3.3–S3.7 Welt/Polizei/Türen · `27330` S10 HUD/Comms · `27331` S3.1 Entities · `27332` S6 Überfälle · `27333` S7 Läden · `27334` S8 Story · `27335` S9 Unabhängig/Interiors · `27336` **S1.10** Verbinden (Einladungscode, Hole-Punching) · `27337` **S13** Discord RPC / Live-Aktivitäten · `27338` **S14** Ziel-Fokus-Interaktionen · **`27339` S16 Karten-UI & Wegpunkte** · **`27340` S15 Handy- & Handels-Brücke** *(bei Umsetzung Firewall-Regel `27314–27339` auf `27314–27340` in `package.ps1` / `dist/*.cmd` mitziehen)* · `27314` **S1.10** LAN-Beacon (Broadcast, fest, nicht für Spielverkehr).
3. **INI- & Manifest-Sektionen (`LuzLink.ini` & `LuzLink.luz.json`):**
   - Belegt: `[net]`, `[session]`, `[ghost]`, `[hud]`, `[body]`, `[animation]`, `[appearance]`, `[entities]`, `[world]` (S3.3–S3.10), `[vehicles]` (S4.2–S4.10), `[combat]` (S5.1–S5.10), `[robbery]` (S6.1–S6.5), `[economy]` (S7.1–S7.7), `[story]` (S8.1–S8.10), `[presence]` (S9.2/S9.3), `[comms]` (S10, ohne eigenen Sprachchat), **`[discord]` (S13.1–S13.5)**, **`[interaction]` (S14.1–S14.5)**, **`[phonetrade]` (S15, reserviert)**, **`[mapui]` (S16.1–S16.5)**, **`[friends]` (S1.11)**, `[diag]`.
   - Details zu **`[mapui]`** (S16): `enabled`, `independent_waypoints`, `passenger_adopt`, `clickable_dots`, `follow_partner_wp`, `hide_hud_on_map`, `minimap_pill`, `hover_card`, `pause_map_re`, `follow_interval_ms`, `arrive_dist_m`, `diag_probe`.
   - Details zu **`[interaction]`** (S14): `enabled`, `style` (`auto`/`native`/`anchor`), `hide_vanilla_taunt`, `keep_pill_fallback`, `max_range_m`, `vehicle_context`, `companion_orders`, `hold_swap_ms`, `hold_revive_ms`.
   - Details zu **`[discord]`** (S13): `enabled`, `allow_join`, `auto_accept_friends`, `launch_cmd`, `show_character`, `show_activity`, `show_partner`, `status_display`, `app_id`. Kaltstart-URI-Handler ausschließlich ohne Admin-Zwang unter `HKCU\Software\Classes\discord-<appid>` (mit sauberem Entfernen im Uninstaller `S12.8` und über F4).
   - **Übersetzungs-Pflicht:** Jeder sichtbare String in `manifests/LuzLink.luz.json` (`description`, `hotkeys.what`, Seitentitel, `label`, `help`, `options.label`) **muss** einen zeichengleichen Schlüssel unter `"i18n": { "de": { ... } }` besitzen!

---

## 3. Harte Architektur- & Laufzeitgesetze

1. **`luzlink-core` kennt kein Spiel:**
   - Jede Zustandsmaschine, Besitz-Arbitrierung, Quantisierung, Pufferung und Protokolllogik liegt ohne Spiel-Header in `core/` und wird in `tests/coretest.cpp` getestet.
   - **Misstraue jedem Paket:** Alle Wire-Decoder (`Reader`) müssen kurze, korrupte, NaN/Inf- oder Out-of-Range-Pakete (`|pos| > kWorldLimit`, ungültige Enum-Werte, leere/überlange Listen) mit `false` abweisen — niemals UB oder Crash (`coretest`-Junk-Fuzzing Pflicht).
2. **Strikte Thread- & Fiber-Trennung:**
   - Spiel-Natives dürfen **ausschließlich** im Skript-Fiber (`plugin/main.cpp` → `Ghost::tick`) aufgerufen werden.
   - **Null Natives** im `luzui`-Render-Thread (`card.cpp` liest nur `View` und legt Befehle atomar ab; auch **`S16` `MapUiProbe`** auf `g_pauseMap` @ `0x74FC260` arbeitet **strikt read-only unter `__try/__except`-SEH ohne Natives und ohne `VirtualQuery`**!), **null Natives** im `pauseBeat`-Thread (`Ghost::pauseBeat` fasst unter `netLock_` nur `Link` und `Udp` an), **null Natives** im **S13-Discord-IPC-Thread** (`\\.\pipe\discord-ipc-0..9` liest ausschließlich immutable `std::shared_ptr<const View>`, hält `<= 1 Update / 5 s` ein, nutzt keine fremde SDK-DLL und stoppt sofort per `stopEvent` in `onScriptGone`!), **null Natives** in `DllMain` / Destruktoren beim Entladen!
3. **Reale Skript-Tickrate (~17–21 Hz) & 1,0-ms-Frame-Budget:**
   - Unter VODKA läuft der aktive Spiel-Skript-Thread real oft nur mit **17–21 Ticks/s** (`LuzHook.log`: `script ticks: ~18.5 per second`), nicht garantiert mit 60 Hz!
   - **Kritisch für `*_THIS_FRAME`-Natives:** Vor der Nutzung jedes `*_THIS_FRAME`-Natives (z. B. `SET_PED_DENSITY_MULTIPLIER_THIS_FRAME`, `SET_PED_WETNESS_ENABLED_THIS_FRAME`) muss mit `..\luzhook\tools\native_handler.py` am Binary geprüft werden, ob die Engine das Flag pro Render-Frame (60+ FPS) oder pro Skript-Update zurücksetzt — setzt sie es pro Render-Frame zurück, entstehen bei ~19 Hz Skript-Ticks Lücken, sofern kein persistenter Setter/Override existiert!
   - Niemals feste Frame-Dauern (`16 ms`) unterstellen; Zeitdifferenzen immer aus der echten Uhr berechnen und nach oben begrenzen (`dt <= 0.1f`).
   - Der gesamte `Ghost::tick()` darf im Schnitt **< 1,0 ms** und in der Spitze (`p99`, ohne einmaligen Sitzungsstart) **< 2,5 ms** brauchen (`TrafficSec::tickAvgUs` / `tickMaxUs`, S12.5 / S12.10):
     - **Einmaliger `FrameContext` pro Tick:** Häufige Basis-Natives (`PLAYER_PED_ID`, `PLAYER_ID`, `DOES_ENTITY_EXIST(me)`, `GET_ENTITY_COORDS(me)`, `GET_ENTITY_MODEL(me)`, `IS_PED_IN_ANY_VEHICLE(me)`, `GET_VEHICLE_PED_IS_USING(me)`, `VI_GET_SECONDARY_PLAYER_PED`) werden **einmal zu Beginn von `Ghost::tick()`** gelesen und an alle 13 Controller durchgereicht (statt 25–40× pro Tick den globalen Engine-Spinlock `[0x0AAD44E0]` anzufassen).
     - **Kein Fiber-Yield (`WAIT`) unter `netLock_` & Zeitscheiben-Pflicht:** Operationen, die in `LuzHook` auf Modell-Streaming warten und den Fiber per `WAIT(0)` abgeben (`spawnPed`, `spawnVehicle`, `spawnObject`, `givePedWeapon`), dürfen **niemals** `netLock_` über einen Yield hinweg festhalten (`draw=251 ms`-Freeze!) — Modelle vorab per `REQUEST_MODEL` + `HAS_MODEL_LOADED` asynchron über Ticks vorwärmen! Schwere Scans (`SharedWorld` Interaktions-/Ambient-Scans, Mod-/Outfit-Kit-Reads, `WorldState` 4.096-Gruppen-IPL-Scan) müssen strikt über mehrere Ticks gestückelt werden (nie 4 `scanNearby`-Läufe oder 2,1-MB-Kopien im selben Frame) und `Entity <-> NetId` in `O(1)` nachschlagen.
4. **Ein Installierer, Rauchtest vor jedem Neuladen (S12.9, ab 2026-12-13):**
   - Nur **ein** Agent (oder `tools/install.ps1`) installiert ins laufende Spiel und schickt `reload`. Säulen-Agenten installieren nie selbst, sie melden „bereit“ mit Build-Ordner und Testständen.
   - Vor jedem Neuladen: Rauchtest (laden, keine „faulted“-Zeile, 30 s `fakepeer`, Log prüfen). Fällt er durch, wird der vorige Build zurückgelegt und der Verursacher benannt.
   - Nach einem „script … faulted“ wird **nicht** ein zweites Mal blind neu geladen (2026-12-13 hing das Spiel dabei). Erst den vorigen Build zurücklegen, dann einmal neu laden.
5. **Abnahme & Härtung vor Ausbau (Phase 0 & Phase A):** Bevor neue Gameplay-Säulen beginnen, wird Phase 0 (**S12.10 Performance-, Absturz- & Native-Härtung**) abgeschlossen und der Abnahme-Stau in `docs/live-tests.md` gesenkt (Masterplan §5).
6. **Race-freie Hot-Reload-Fähigkeit (`Einfg`):**
   - Beim Löschen des Skript-Fibers (`onScriptGone` in `plugin/main.cpp`) müssen **sofort** `keyboardHandlerUnregister(onKey)` und `closeAllSockets()` ausgeführt sowie Zugriffe auf `g_ghost` / `g_card` atomar stillgelegt werden — **nicht erst** in `DllMain(DLL_PROCESS_DETACH)`, da `luzui`-Render- und `pauseBeat`-Threads ein Modul-Refcount halten und das alte Modul sonst noch >100 ms parallel zum bereits neu geladenen `LuzLink.asi` Tastendrücke, Ports und `Bridge::view()`-Kopien (`Crash #1 LuzLink.asi+0x310E`) bedient! Alle `Card`-Zugriffe zwischen `onKey` (Input-Thread) und `Card::tick/paint` (`luzui`-Thread) müssen thread-sicher sein.
   - Wird `LuzHook` um neue C-Exporte erweitert (wie `getPedOutfitKits`, `getVehicleModItems`, `getActiveIpls`), muss `LuzLink.asi` diese immer dynamisch über `GetProcAddress(GetModuleHandleW(L"LuzHook.dll"), ...)` auflösen und einen SEH-geschützten, **unter 0,5 ms budgetierten** Direkt-Fallback mitbringen.

---

## 4. GTA-VI-1.0.2.1-Blacklist & verifizierte Engine-Fallen

Diese Fehler führten im Spiel nachweislich zu Abstürzen, korrupten Stacks oder kaputten Hauptfiguren — **ausnahmslos verboten**:

| Thema | Verboten (Crash / Bug) | Pflicht-Weg in LuzLink |
|---|---|---|
| **`*_ASYNC`-Natives** | Niemals mit `0`-Delegate aufrufen (`_FORCE_SPAWN_PERSCHAR_ASYNC(..., 0, 0)` crasht bei `0x50008`, T30; `VI_REQUEST_PED_OUTFIT_ASYNC` meiden, auch nicht als Fallback in LuzHook `src/outfit.cpp`). Ausnahme: `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC(col, 0, 0)`, dort ist die `0` ein Abbruch-Token, das der Handler (`0x03E840E0` → `0x3EB5E50`) nur als Wert kopiert; seit `0.18.0` live. | Synchrone Alternativen nutzen (z. B. Outfit-Collection-Bridge `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED`). |
| **Story-`PERSCHAR` & Hauptfiguren** | Niemals `_SET_PERSCHAR_OUTFIT` / `_SET_ACTIVE_PERSCHAR_OUTFIT_HASH` schreiben; **niemals** `DELETE_ENTITY` oder `SET_ENTITY_AS_NO_LONGER_NEEDED` auf Story-Leads (`original_`, `VI_GET_SECONDARY_PLAYER_PED`, `_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p).valid()`) oder Peds mit `Body::owns(e) == true` rufen! | Nur am konkreten Ped-Handle arbeiten; Story-Figuren ausschließlich parken/verstecken; vor jeder Übernahme `Body::owns(e)` und Lead-Modell-Guards prüfen. |
| **64-Bit-Modelle vs. `Hash`** | `STREAMING::IS_MODEL_VALID(static_cast<Hash>(model64))` schneidet die oberen 32 Bit ab (`types.h`: `Hash = uint32_t`) und schlägt bei 64-Bit-Modellen fehl! | Immer volle 64-Bit-Zelle über `lh::invoke<BOOL>(nativeHash, uint64_tModel)` übergeben ([research/entities.md](research/entities.md) §3). |
| **RAGE-VI-Managed-Arrays** | `_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED`, `_GET_MOD_ITEMS_ON_VEHICLE`, `GET_PED_NEARBY_PEDS`, `GET_PED_NEARBY_VEHICLES` niemals mit flachem GTA-V-`int[]`-Puffer aufrufen! | Liefern Managed-Array-Pointer (`count @ +0x08`, `stride @ +0x10`, Elemente `@ +0x28`). Nur über die SEH-geschützten LuzHook-Helfer + SEH-Fallback im selben Tick vor `scriptWait()` lesen! |
| **Globales Spinlock-Leak-Gesetz (`[0x0AAD44E0]`)** | **NIEMALS darauf vertrauen, dass `LuzHook`s SEH-Wrapper einen Native-Fault schadlos abfängt!** Fast jeder GTA-VI-Native-Handler sperrt im Prolog den globalen Engine-Spinlock `[0x0AAD44E0]` (`call 0x4b40`). Wirft der Handler danach `0xC0000005` und `LuzHook` fängt ihn außen ab, wird der Epilog (`jmp 0x4d9dab0`) übersprungen → **`[0x0AAD44E0]` bleibt dauerhaft gesperrt, alle Spiel-/Physik-Threads frieren sofort ein und nach exakt `30,8 s` tötet der RAGE-Hang-Watchdog (`larp-image+0x29E0880`, Write to `0x0`) den Prozess!** (Nachgewiesen in Crashes `20261213-045515` & `20261213-053930`!) | **Null-Fault-Pflicht:** Jedes in `plugin/*.cpp` aufgerufene Native (insbesondere alle 73 Natives unter `"corroborated"` aus [research/natives-pruefung.md](research/natives-pruefung.md)) **muss** per `..\luzhook\tools\native_handler.py` auf fehlende ECS-/Komponenten-Null-Checks geprüft sein! Hat ein Handler nach `call 0x4b40` einen ungeschützten Komponenten-Dereferenzierer, darf das Native **nicht** gerufen werden (stattdessen direkter, SEH-geschützter Read-Helfer ohne Lock). |
| **Falsche Freunde & verbotene Natives** | `GET_VEHICLE_COLOURS` (= `_GET_VEHICLE_DIMENSIONS`, **Stack-Smasher!**), `GET_NUMBER_OF_VEHICLE_COLOURS`, `SET_VEHICLE_LIVERY`, `SET_VEHICLE_EXTRA`, `_IS_DIRTY`, `_IS_COVERED_IN_BLOOD`, `_IS_BLOODY`, **`VEHICLE::_GET_VEHICLE_STEERING_ANGLE` (`0x44C7D18B3358FD04` — Spinlock-Leak + Watchdog-Crash!)**, **`CLEAR_PED_LAST_DAMAGE_BONE` (= `_CLEAR_PED_PATH_PROFILE_OVERRIDE`!)**, **`_IS_PED_CURRENT_WEAPON_SILENCED` (= `_IS_PED_CURRENT_WEAPON_HOLSTERED`!)**, `IS_THIS_MODEL_A_CAR` (= `_IS_THIS_MODEL_A_BUS`!), `_BLIP_SET_TEXT` mit C-String (Managed-String-Crash), **`_SET_INTERACTION_ACTION_TEXT` (`0xDA932CAEE92F54FB`) mit C-String (`0x0205503F` dereferenziert `[arg+0x18]`!)**, `UI_PROMPT_SET_TEXT` (`0x62CFE87AB90C8339`) mit Pointer statt `int` GXT-Hash, **`BLIP_ADD_FOR_COORDS` mit Style `1u` (`0x02A57640` löst `1u` in `[0x999AA00]` nicht auf → unsichtbarer Blip!)**, `START_SCRIPT_FIRE` Arg 3 != `0` (Managed-Pointer-Crash). | Fahrzeug-Optik über Mod-Items (`_GET_CURRENT_VEHICLE_ITEM` / `_GET_MOD_ITEMS_ON_VEHICLE`); Blips über verifizierten JOAAT-Style (`0x1857A152` `blip_style_objective` + `SET_BLIP_SPRITE`/`SET_BLIP_SCALE`); UI-Prompts über GXT-Hash oder `luzui`-Anchor ([research/interaktionen.md](research/interaktionen.md)); vor jedem neuen Native Signatur & Alias gegen `native_table.inc`, `VISE v0.5.0` ([research/native-quellen.md](research/native-quellen.md)) und `native_handler.py` verifizieren! |
| **Winkeleinheiten** | Grad und Radiant mischen. | `GET_ENTITY_HEADING` & `spawnPed` = **Radiant**; `GET_ENTITY_ROTATION` (Order 2) & `spawnVehicle` = **Grad**! |
| **Wertebereiche** | GTA-V-Bereiche raten (`SET_VEHICLE_DIRT_LEVEL` `0..15`, `SET_VEHICLE_MOD_KIT(..., 0)`). | `SET_VEHICLE_DIRT_LEVEL`, `_SET_OUTFIT_DIRT_LEVEL`, `_SET_PED_WETNESS_AMOUNT` klemmen hart auf **`[0.0f, 1.0f]`**; `SET_VEHICLE_MOD_KIT` lehnt `0` ab (`-1` oder gültiger Hash); `_SET_PED_DAMAGE_CLEANLINESS` nur **`0..3`**. |

---
- **`_GET_VEHICLE_STEERING_ANGLE` (`0x44C7D18B3358FD04`) nie aufrufen:** Der Name ist nur „medium“ gesichert. Am 2026-12-13 ist es zweimal auf echten Autos abgestürzt (auch mit Typ-Prüfung), und das Spiel fror danach ein. `IS_THIS_MODEL_A_CAR` ist in VI dasselbe Native wie `_IS_THIS_MODEL_A_BUS`, also nicht als Auto-Test verwenden.
- **Speicher-Scans & `LuzHook.dll`-Helfer ohne `VirtualQuery` pro Element/Seite:** Eine Prüfung per `VirtualQuery` über GTA VIs Multi-GB-Adressraum kostet im laufenden Prozess mehrere Millisekunden (`10–50 ms`); nach dem Entfernen in `LuzLink` `safe_ecs.h` enthielten `luzhook/src/outfit.cpp` (`getPedOutfitKits`, `getVehicleModItems`, `getNearbyEntities`), `cash.cpp`, `flow.cpp` & `spawn.cpp` weiter `VirtualQuery`-Schleifen (`OV-26`: `send=1,5–4,3 ms` & `shared=6–19 ms` im Live-Log `16:22–16:29`)! Heiße Read-Pfade ausschließlich über kanonische Adresstests (`readableRange`) + `__try`/`__except` führen und in `SharedWorld` die `PROF`-Messung strikt **< 1,0 ms Ø** halten.

## 5. Definition of Done (Abnahme-Checkliste für jede Säule)

Eine Säule gilt erst dann als **gebaut (`◐`)** und bereit für den Spieltest, wenn **alle 7 Punkte** erfüllt sind:

1. **Core & Sicherheit:** Reine Logik in `core/`, alle Wire-/Event-Decoder bounds-checked und gegen Junk/Truncation/Replay/30-%-Loss in `tests/coretest.cpp` geprüft (`0 failed`).
2. **Registry-Treue:** Ausschließlich die für diese Säule reservierten `Msg`-, `Ev`-, `StateKey`-, INI- und Port-Werte aus §2 verwendet.
3. **Diagnose-Integration (S1.9):** Neue `Msg`-/`Ev`-Arten in `diag.h` / `diag.cpp` (`TrafficLog`, CSV-Header/Zeile, `diag-*.txt`, F4-Tab „Diagnose“) angebunden.
4. **Aufnahme-Kompatibilität:** Bestehende `.lzlg`-Dateien laden weiterhin fehlerfrei.
5. **Ein-PC-Testbarkeit (`fakepeer`):** Neues oder erweitertes `--scenario <name>` in `tools/fakepeer.cpp` plus nach Möglichkeit ein automatisierter Zwei-Prozess-UDP-Test (`tools/test-<saeule>.py` auf freiem Port). Der Standardlauf von `fakepeer` ohne `--scenario` ist ab **S12.4*** der **autonome Begleiter-Modus (`companion`)** (`20 m`-Nachlauf-Hysterese über Brotkrumen-Pfad + echtes `S4.2`-Beifahrer-Mitfahren statt starrem `4 m`-Spiegel-Echo; das alte Spiegel-Echo bleibt unter `--scenario echo` verfügbar, und kein bestehendes `--scenario` darf gebrochen werden!).
6. **Sprache & UI:** Englisch im C++-Code, Kommentaren und `LuzHook.log`; sauberes Deutsch in der F4-Karte (`plugin/card.cpp`), in `LuzLink.luz.json` (`i18n.de` vollständig!) und in `docs/`.
7. **Dokumentation:** Subsystem-Konzept `docs/<thema>.md` (und bei neuen Natives `docs/research/<thema>.md` mit Handler-/Disassembly-Beleg), klare Testschritte in `docs/live-tests.md` und Eintrag in `CHANGELOG.md`.
