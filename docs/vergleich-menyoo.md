# Tiefenanalyse & Code-Teardown: Menyoo DX12 (`v4.1.4`) vs. LuzLink

Stand: 2026-12-13 · Geprüfte Quellen aus [`joeplenty/menyoo-dx12`](https://github.com/joeplenty/menyoo-dx12) (Stand Commit `8c69422`, Release `v4.1.4` vom `2026-12-13 01:35Z`):
- Offener C99-Wire-Header [`crates/menyoo-mp-proto/include/menyoo_mp_proto.h`](https://github.com/joeplenty/menyoo-dx12/blob/main/crates/menyoo-mp-proto/include/menyoo_mp_proto.h) (3.061 Zeilen, `MYCP` v3 + `MYRL` v1)
- Offenes RVA-/Hook-Schema [`config/rvas.example.json`](https://github.com/joeplenty/menyoo-dx12/blob/main/config/rvas.example.json) (Schema v57, 1.826 Zeilen, ~1.000 benannte Engine-Globals, Struct-Offsets, Hooks & interne Funktionen)
- Offenes Plugin-SDK [`crates/menyoo-plugin-sdk/src/lib.rs`](https://github.com/joeplenty/menyoo-dx12/blob/main/crates/menyoo-plugin-sdk/src/lib.rs), `PS5_CROSSPLAY_ARCHITECTURE.md`, `MULTIPLAYER.md`, `MP_WIRE_PROTOCOL.md`, `KNOWN_ISSUES.md`, `CHANGELOG.md` (`v3.2.0` bis `v4.1.4`)
- Echte Zwei-Spieler-Bugreports & Entwickler-Diagnosen in GitHub Issues **`#30`**, **`#52`**, **`#54`**, **`#101`**, **`#106`**, **`#111`**, **`#114`**, **`#115`**, **`#123`**, **`#125`**.

*(Hinweis: Der eigentliche Trainer-/Overlay-Kern `dxgi.dll` / `version.dll` ist Closed Source; durch das 1.826-zeilige RVA-Schema, den vollständigen C99-Protokoll-Header, die detaillierten Changelog-Root-Causes und die offenen Issue-Threads lässt sich die interne Funktionsweise jedoch bis auf Funktions- und Byte-Ebene exakt rekonstruieren.)*

---

## 1. Gesamtarchitektur im direkten Vergleich

| Dimension | Menyoo DX12 (`v4.1.4`) | LuzLink (`0.13.0+` / Stand nach S1.10, S3, S4, S5, S10) | Urteil |
|---|---|---|---|
| **Grundziel** | DX12-Trainer & Mod-Menü mit angebautem **2–16-Spieler-Free-Roam** („Menyoo Online“), Party-Modi & leichtem Story-Assist | Reiner **2-Spieler-Story-Koop (Jason & Lucia)**, der sich wie ein nativer Koop-Modus des Spiels anfühlt | Verschiedene Ligen beim Story-Fokus; direkte Konkurrenz beim Einstiegskomfort |
| **Injektion & Engine-Zugriff** | Eigener `dxgi.dll`- / `version.dll`-DX12-Swapchain-Proxy + **~1.000 direkte Speicher-RVAs/Hooks** (`Schema v57`; öffentlich `0x0` in `rvas.example.json`, intern im Closed-Source-Binary hinterlegt) | Schlankes `.asi`-Plugin auf **LuzHook**; nutzt **64-Bit-Native-Hashes** + offline disassemblierte Handler-ABIs & Pattern-Bridges (null Adressdateien für Nutzer) | **LuzLink robuster & sauberer** (keine Swapchain-/XeFG-/OptiScaler-Device-Removals wie Menyoo `#98`/`#106`) |
| **Kryptografie & Sicherheit** | **Null Verschlüsselung, null Authentifizierung, null Replay-Schutz.** Alle `MYCP`- und `MYRL`-Pakete laufen im **Klartext** über zwei fremde Oracle-Cloud-VPS-Relays (`147.224.15.4` US, `130.61.47.123` Frankfurt) | **ECDH P-256 + HKDF-SHA256 + AES-256-GCM** (Windows CNG), 128er-Replay-Fenster, **8-Byte-SHA-256-Schlüssel-Fingerabdruck direkt im `LZ-…`-Einladungscode** (S1.10) | **Haushoher Vorsprung für LuzLink** |
| **Zuverlässiger Kanal** | Kein echter generischer ARQ-Kanal mit Fragmentierung: `PKT_STATE` (160 B fix), kleine Einzel-Events (`<= 80 B` mit Dedup) und `PKT_STATE_BAG` (max. 24 Items/Mods, Flag `RETRANSMIT`) | Vollwertiger **selektiver ACK + RFC-6298-RTO-Kanal** bis **256 KB Fragmentierung**, geordnete Zustellung, Prioritäts-Pacer (S1.2 / S1.8) | **Haushoher Vorsprung für LuzLink** (trägt bis zu 128 Outfit-Kits, 128 Fahrzeug-Mods, Tür-/IPL-Snapshots & später Spielstände) |
| **Verbinden (NAT / UX)** | 6-stelliger Raumcode (`K7M-9P2`) über 2 eingebaute öffentliche Relays + STUN + UPnP/NAT-PMP + IPv6 + Per-NIC-LAN-Beacon + automatische Firewall-Regel im Installer | **S1.10 gerade gebaut ([verbinden.md](verbinden.md)):** Serverloser `LZ-…`-Code (STUN + NAT-PMP + UPnP + IPv6 + LAN + Key-Fingerprint), `LR-…`-Rückcode für Hole-Punching, Per-NIC-LAN-Beacon (`:27314`), optionales E2E-Relay (`tools/relay.py`) | Menyoo hat 2 vorbetriebene Public-VPS-Relays & Firewall-Installer-Regel voraus; LuzLink braucht dafür keinen fremden Klartext-Server |
| **Reale Spielreife vs. Doku** | Sehr werbliche Doku („Zero-Flicker“, „1:1“), aber **Issue `#101` vom 12.12. abends auf `v4.1.2` an 2 echten PCs (Tailscale 30–70 ms)** meldet: *„Fahren im selben Auto klappt gut, aber Treffer zwischen Spielern haben null Wirkung, Schläge zeigen Zufallsanimationen, Remote-Aktionen kaum spielbar“* (Notfall-Patch `v4.1.4` heute Nacht `01:35Z`) | **`4.313` Offline-Checks + 16 echte 2-Prozess-UDP-Loopback-Tests grün**, tiefere Protokolle für Welt/Fahrzeuge/Kampf — aber **großer In-Game-Abnahmestau** (`T42` mit 2 echten PCs steht noch aus!) | **Wichtigste Lehre:** Echte 2-PC-Tests decken sofort Dinge auf, die auf dem Papier „fertig“ klingen! |

---

## 2. Wie Menyoo genau die Probleme löst, die bei uns heikel oder noch ungetestet sind

Hier steckt der eigentliche Goldschatz für uns — die konkreten Engine-Mechanismen aus `rvas.example.json`, `PS5_CROSSPLAY_ARCHITECTURE.md`, `CHANGELOG.md` und den Issue-Analysen:

### 2.1 Puppen-Bewegung, Rutschen, Unsichtbarkeit & unser `5–8 m`-Desync (`OV-02`, S2.3, S9.2)
In den Issues **`#30`** und **`#52`** hatte Menyoo exakt dieselben Phänomene (unsichtbare Puppe trotz sichtbarem Namensschild; gleitende/springende Puppe). Seine funktionierenden Gegenmaßnahmen:
1. **Drei-Stufen-Korrektur ohne `SetMatrix`-Kampf (`sync_math.rs` & `#52`):**
   - Solange Lauf-/Sprint-Tasks aktiv sind, greift **bis `12 m` kein harter Matrix-Set** ein (`< 2,5 m` reiner `VelocityBlend`, `2,5..6,0 m` `SmoothLerp`, erst `> 6,0 m` — beim Sprinten noch weiter geöffnet — `HardSnap`). Dazu ein **100-ms-Jitter-Buffer mit kubischer Hermite-Spline** und gedämpftem Dead-Reckoning bis `450 ms`.
   - **Direkter Nutzen für unser `OV-02` (`Puppet: XY 5.08–8.01 m` beim Sprint):** Unsere feste `5,0 m`-Desync-Schwelle im `SyncMonitor` (und zu frühe harte Snaps beim Sprinten mit ~18,5 Hz Skript-Tickrate) ist für Sprint/Fahrzeug zu eng — eine geschwindigkeitsabhängige Schwelle (`5 m + 0.35 s * speed`) ist exakt richtig.
2. **Portal-Tracker-Refresh gegen unsichtbare Puppen (`v3.4.0` / `v4.0.0`):**
   - Bewegt man ein Remote-Ped per Koordinaten/Velocity über Interior-/Portal-Grenzen hinweg, aktualisiert RAGE VI seinen Raum-/Portal-Tracker nicht immer von selbst — die Engine cullt das Ped dann komplett unsichtbar, während nur das 3D-Namensschild weiterwandert (`#30`, `#52`)!
   - **Merker für S9.2 & unsere Spieltests:** Wenn eine Puppe beim Betreten eines Gebäudes unsichtbar wird, liegt es am Interior-/Portal-Tracker (`INTERIOR` / `reset_entity_alpha`), nicht am Spawner!
3. **34 Ped-Config-Flags + Per-Tick-Reset-Flags (`v4.0.0`):**
   - Verhindert, dass lokale RAGE-KI auf der Puppe eigenmächtig ausweicht, stolpert oder wegläuft (`>= 200 ms` Retask-Debounce).

### 2.2 Zielen (`S5.3`), Schießen (`S5.2`), Werfen (`S5.4`) & Nahkampf (`S5.5/S5.6`)
Issue **`#101`** und die Changelogs `v4.1.3`/`v4.1.4` zeigen vier harte Engine-Fallen, die wir direkt für unsere In-Game-Abnahme (`KA01–KA05`, `C01–C06`) nutzen können:
1. **Lauf-Task überschreibt Ziel-Task (`v4.1.3` Zeile 43):**
   - Ein neu gesetzter Walk-/Run-Task bricht in RAGE VI aktives `CTaskGun` / Zielen sofort ab! Unser `AimController` (`S5.3`) trennt `Walking` (`TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD`) und `Standing` (Drehung + Arm-/Kopf-IK) bereits sauber — beim Spieltest genau darauf achten, dass `Puppet::apply` im Zielmodus keinen konkurrierenden `TASK_GO_TO_COORD_ANY_MEANS` nachfeuert!
2. **Interne C++-Ziel-Tasks existieren im Binary trotz fehlendem Script-Native (`rvas.example.json` Z. 1354–1355, 1561):**
   - Obwohl `TASK_AIM_GUN_AT_COORD` in der Script-Native-Tabelle von `1.0.2.1` fehlt, ruft Menyoo intern `task_aim_gun_at_coord` / `task_force_shoot_at_coord_while_aiming` direkt über Funktions-RVA auf! Falls unsere `S5.3`-Arm-IK im Stand beim Spieltest unnatürlich wirkt, können wir genau diese interne Funktion per **Pattern-Scan in `LuzHook`** (ohne fragile `rvas.json`!) als sauberen SDK-Helfer bereitstellen.
3. **Werfer-/Wurfwaffen nicht über `SHOOT_SINGLE_BULLET_BETWEEN_COORDS` schicken (`v4.1.3` Zeile 42):**
   - Erzeugt sonst echte doppelte Raketen/Granaten — **haben wir in `S5.2`/`S5.4` ([kampf.md](kampf.md) §2) bereits vorab exakt so abgefangen!**
4. **Nahkampf-Kegel & Treffer-Feedback (`#101` → `v4.1.4` Zeile 11):**
   - Ohne Vorwärts-Kegel-Prüfung schlug die Remote-Puppe bei Menyoo auf zufällige entfernte Passanten ein. Zudem braucht `SHOOT_SINGLE_BULLET_BETWEEN_COORDS` die Schützen-Puppe als `ownerPed`, damit Schuss-Audio und Treffer-Events sauber feuern, plus Schmerz-Audio (`play_pain`) beim Treffer.

### 2.3 Fahrzeuge: TAA-Flimmern, natürliches Einsteigen, Abwurf-Schutz & Radio (`S4`)
1. **Physik-Sync-Commit gegen TAA-/Matrix-Flimmern (`v3.7.1`, `v4.0.0`):**
   - Bei 60–120+ FPS flimmerten fremde Autos in Menyoo wegen TAA-Ghosting, solange nur die Render-/Weltmatrix gesetzt wurde, ohne den Physik-Interpolator nachzuziehen (`commit_phys_sync` + Winkelgeschwindigkeits-PD-Regler mit `0,08 rad` Deadband + geparkte Hysterese-Totzone). Sehr wertvoller Hinweis, falls wir in `S3.1/S4.1` bei hohen FPS leichtes Fahrzeug-Zittern sehen!
2. **Natürliches Beifahrer-Einsteigen unter `3 m/s` (`v4.1.4` Zeile 8):**
   - Steht oder rollt das Partner-Auto langsam (`< 3 m/s`, Abstand `< 8 m`), läuft die Puppe zur Tür und spielt die echte Tür-Öffnen-Animation (`TASK_ENTER_VEHICLE`), mit automatischem Fallback auf `SET_PED_INTO_VEHICLE`, falls der Fahrer losrast. Schöner Feinschliff für `S4.2`!
3. **Motorrad-/Beifahrer-Abwurfschutz (`v4.1.3` Zeile 44):**
   - `SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE` auf Mitfahrern verhindert unfreiwillige Abwürfe bei Latenz-Rucklern auf Bikes/Autos.
4. **Autoradio-Synchronisation (`EVT_VEH_RADIO`, `v4.0.1` / `v4.1.3`):**
   - Kleines, aber extrem atmosphärisches Koop-Detail: Sitzen beide im selben Auto, hört der Beifahrer automatisch denselben Radiosender wie der Fahrer (`MYCP_EVT_VEH_RADIO`, `station_hash`).

### 2.4 Körperwechsel (`S2.1`) & Outfits (`S2.6`) — Wo Menyoo im Spiel böse gecrasht ist (`#114`, `#115`, `#123`, `#125`)
Die offenen Issues zeigen, wie gefährlich ungeschützte Eingriffe am Protagonisten in GTA VI `1.0.2.1` sind:
- **Issue `#115` (Reproduzierbarer Crash in Kapitel-1-Mission *Day Release* / Hydroblast → erzwungener Wechsel auf Lucia):** Menyoo crashte mit `0xC0000005`, weil ein gecachter Heap-Page-Check beim Freigeben von Jasons Waffenkomponenten ins Leere las — **und** ein invertiertes Protagonisten-Mapping + hartcodierter `180 cm`-Default streckte Lucia dauerhaft auf Jasons Größe (`180 cm` statt `~167,5 cm`)! *Bestätigt zu 100 % unsere Entscheidung in `S2.1`, keinerlei Körpergrößen/Stats ungefragt zu überschreiben und alle RAGE-VI-Arrays nur im selben Tick ohne Cross-Frame-Pointer-Cache zu lesen!*
- **Issue `#114` (Kein Stehend-Nahkampf nach Ped-Swap):** Nach einem Modellwechsel konnte der Spieler stehende NPCs nicht mehr schlagen, bis `set_ped_rel_group_hash` (Spielergruppe) **und** `set_ped_brawling_style` (Protagonisten-Kampfstil) neu gesetzt wurden! **Wichtiger Prüfpunkt für unseren In-Game-Test `T86` (`S2.1` `Body`):** Gleich testen, ob der Gast nach der Umwandlung zu Lucia/Jason im Stand normal zuschlagen kann!
- **Issue `#125` (Verschwindende NPC-Kleidung nach Wegfahren):** Kopierte NPC-Outfits verschwanden und machten die Figur nackt, sobald der Spender-NPC ausgestreamt wurde (`pin_outfit_record` fehlte). Unsere `S2.6`-Outfit-Collection-Bridge (`_REQUEST_OUTFIT_PRELOAD` + Collection) unbedingt in `O01–O05` auch über >300 m Fahrtstrecke gegenprüfen!

### 2.5 Story-Koop & Zwischensequenzen (`S8` — `F10` im Header entschlüsselt!)
Ein Blick in `menyoo_mp_proto.h` (Zeilen 542–577 & 618–660) und `rvas.example.json` (Zeilen 1525–1538) entzaubert Menyoos „1:1 Story Co-Op“ — und liefert uns gleichzeitig **zwei extrem nützliche Bausteine für Phase D (`S8`)**:
1. **Kein Spielstand-Sync:** Menyoo überträgt weder Savegames noch Story-Flow-Variablen, kennt keine festen Jason/Lucia-Rollen und keinen Spielstand-Schutz.
2. **Pragmatischer Missionsziel-Blip + „Zum Ziel des Hosts“ (`EVT_MISSION_OBJECTIVE`):**
   - Der Host liest `get_active_mission_hash` und die Koordinate der aktiven Missionsroute (`get_primary_blip_handle` → `get_blip_coords`) und sendet `{ mission_active, mission_hash, objective_pos[3], blip_sprite, blip_color }`. Der Gast sieht den gelben Zielpunkt auf seiner Minimap und hat einen Knopf **„Zum Ziel des Hosts fliegen“** (`S8.8` / `S9.4`).
3. **Echter Lockstep-Cutscene-Mechanismus (`fwAnimScene` — beantwortet `F10` / `S8.7`!):**
   - GTA-VI-Zwischensequenzen laufen über **`ANIM_SCENE`** (`get_active_cutscene_anim_scene`, `anim_scene_get_playback_list_hash`, `create_anim_scene_raw`, `load_anim_scene`, `is_anim_scene_loaded`, `start_anim_scene`, `set_anim_scene_origin_mat`, `set_anim_scene_rate`).
   - Der Host sendet `CUTSCENE_START { scene_hash, playback_list_hash, time_ms, origin[3], yaw_deg }`, periodisch `CUTSCENE_SYNC { scene_hash, time_ms }`, `CUTSCENE_END` sowie `CUTSCENE_SKIP_VOTE` — während der Cutscene gibt der Gast die Steuerung des Story-Begleiters (`S8.4`) kurz an die Engine zurück, damit keine Doppelgänger im Bild stehen!

---

## 3. Konkrete Checkliste: Was wir abgucken & was wir besser machen

### Direkt abgucken / übernehmen (hoher Mehrwert, geringer Aufwand)
1. **Ein-Klick-Installer mit Windows-Firewall-Regel (`S12.8`, Phase B):** `Install-LuzLink.cmd` / `LuzInstaller` trägt automatisch die eingehende UDP-Regel für das Spiel (Profil *Privat*) ein und entfernt sie bei Deinstallation — verhindert 80 % aller „Verbindet nicht“-Probleme beim ersten 2-PC-Abend (`T42`, wo unsere neue **S1.10**-Pipeline mit `LZ-…`-Code jetzt schon bereitsteht!).
2. **3-Stufen-Bewegungskorrektur & geschwindigkeitsabhängige Desync-Toleranz (`OV-02`):** Bis `~2,5 m` nur sanfter `VelocityBlend`, beim Sprinten kein Matrix-Kampf und `SyncMonitor`-Schwelle `5 m + 0.35 s * speed`.
3. **Nahkampf-/Körperwechsel-Check in `T86` (`#114`):** Prüfen, ob unsere umgewandelte Gast-Figur (`S2.1`) ihren Protagonisten-Brawling-Style behält, und bei `S4.2` `SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE` für Beifahrer/Motorräder + optionalen **Autoradio-Sync** im selben Auto ergänzen.
4. **Für Phase D (`S8.4` / `S8.7` / `S8.8`):** `ANIM_SCENE`-Lockstep (`scene_hash` + `playback_list_hash` + `origin` + `time_ms` + Freigabe des Begleiter-Peds während der Cutscene) sowie **„Zum Missionsziel des Hosts fliegen“**.

### Wo LuzLink schon heute klar überlegen ist (und unseren Vorsprung ausbaut)
1. **Echte Ende-zu-Ende-Verschlüsselung & Schlüssel-Fingerabdruck im `LZ-…`-Einladungscode (`S1.2` + `S1.10`)** statt unverschlüsseltem Klartext-UDP über fremde Server.
2. **Tiefe GTA-VI-Synchronisation statt 24-Item-Deckel:** Bis zu **128 Outfit-Kits + Oberflächenwerte** (`S2.6`), **128 Fahrzeug-Mod-Items + beidseitiger Reifen-/Scheiben-/Tür-/LP-Schaden + Fahrzeugtyp-Physikprofile + Privatfahrzeug-Rechte & Carjacking** (`S4.2–S4.10`), **realistische Nahbereichs-Polizeifahndung ohne Doppel-Spawns** (`S3.4`), **64-Bit-Türen, Owner-First-Pickups, Laufzeit-IPLs/Interior-EntitySets & 320-m-Streaming-Parken** (`S3.5–S3.10`) sowie **6-Zonen-Rüstungsschaden, Zielen & Werfen** (`S5.2–S5.9`).
3. **Echter Jason-&-Lucia-Story-Koop mit Spielstand-Schutz (`S1.5`, `S2.1`, `S12.1`)** und **4.313 automatisierten Tests** statt ungeprüfter Werbeversprechen — sofern wir jetzt konsequent **Phase A (In-Game-Abnahme des gebauten `2,55 MB`-Standes!)** durchziehen!
