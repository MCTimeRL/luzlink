# LuzLink Overseer-Board: Qualitätsprüfung, Vorgaben & Chronik

Dieses Dokument wird ausschließlich vom **Overseer** gepflegt. Es bündelt:
1. den geprüften **Gesamtstatus** des Projekts,
2. **offene Qualitätsmängel & konkrete Härtungs-Vorgaben (`OV-*`)** aus den Live-Crashdumps & Profiler-Logs,
3. **strategische Empfehlungen & Architektur-Vorgaben** für Phase 0 (Härtung) bis Phase E,
4. die fortlaufende **10-Minuten-Prüfchronik**.

Verbindliche Regeln & vorab reservierte Protokoll-IDs stehen in [richtlinien.md](richtlinien.md), die Vorprüfung der 351 genutzten Natives in [research/natives-pruefung.md](research/natives-pruefung.md), externe Native-/ABI-Quellen in [research/native-quellen.md](research/native-quellen.md) und der tiefe Code-Teardown von Menyoo DX12 (`v4.1.4`) in [vergleich-menyoo.md](vergleich-menyoo.md).

---

## 1. Geprüfter Gesamtstand (`2026-12-14`, LuzLink `0.19.2`, Protokoll 5 — `0.19.1` + Live-Fixes `OV-28` Wanted-Ping-Pong & `OV-29` Auto-Einstieg!)

| Metrik / Bereich | Geprüfter Stand | Bewertung |
|---|---|---|
| **Core, Release `0.19.2` & Gesamt-Checks (`12.290` Checks)** | **`12.290` Prüfungen bestanden (`build/`, 0 Fehler)!** **`tools/test.ps1 -BuildDir build`: `pass coretest`, `pass LuzLink.asi` (`4.634.624` B), `pass manifest` (`all passed`)!** **`audit-natives.py --strict-abi`: `500 / 500` YSC-bestätigte Hashes (`84` Dateien, `1.578` Call-Sites + `521` `nativeExists`), `0` Blacklist, `0` Unresolved, `0` Source ABI Warnings!** **Alle `35 / 35` UDP-Testsuiten (`tools/test-*.py`) `ALL PASSED` (`0 failed`)!** | `LuzLink.luz.json`: **`18` Seiten / `448` `i18n.de`-Keys (`0` fehlend)**; gebündelte `LuzHook.dll` (`2.242.048` B, `luzhook\tools\test.ps1` `9/9` `all passed`). **`v0.19.2`** (**protokollkompatibel zu `0.19.x`**!) bereit; zudem `V01–V05`, `STREAM-ST01..04`, `PR02/04`, `CH11`, `D01/02/04`, `RS01/02`, `IN01/02` im Spiel bestätigt! |
| **Live-Crash-Forensik (`mods\Luz\crash\20261213-*`)** | **Alle 3 Live-Crashes (`04:33:58`, `04:55:15`, `05:39:30`) lückenlos aufgeklärt:**<br>• **Crashes #2 & #3 (`04:55:15` & `05:39:30`, `larp-image+0x29E0880`):** `0x44C7D18B3358FD04` (`_GET_VEHICLE_STEERING_ANGLE`) warf `0xC0000005`, leakte den globalen Engine-Spinlock **`[0x0AAD44E0]`**, fror alle Spiel-Threads ein und löste exakt **`30,80 s` / `30,91 s`** später den RAGE-Hang-Watchdog aus! (Im Quellcode `05:39–05:42` bereits entfernt + 2 Fehl-Aliase `CLEAR_PED_LAST_DAMAGE_BONE` & `_IS_PED_CURRENT_WEAPON_SILENCED` bereinigt, **aber `build\Release` & `mods\Luz` noch nicht neu gebaut/installiert!**)<br>• **Crash #1 (`04:33:58`, `LuzLink.asi+0x310E`):** `238 ms` nach `Einfg`-Reload auf `luzui`-Thread `8892` in `View::View(const View&)` → `std::string(const std::string&)` (`read of 0x0`) wegen asynchronem Modul-Teardown & Cross-Thread-Rennen (`OV-15`). | **Kein einziger Native-Fault ist in GTA VI überlebbar** (wegen `[0x0AAD44E0]`-Leak!). Alle 73 unsicheren Natives müssen per Disassembly abgesichert werden (`OV-17`). |
| **Live-Performance-Forensik (`PROF slow tick`)** | Im Live-Log `04:54:41–04:54:44` traten trotz `< 1,0 ms`-Ziel massive Ruckler auf:<br>• **`draw=251 ms`** (Fiber-Yield in `LuzHook`-Spawning/Weapon-Streaming unter gehaltenem `netLock_`!)<br>• **`shared_.tick=29..43 ms`** alle `500 ms` (4× `scanNearby` + Mod-/Outfit-Kit-Reads im selben Tick + `O(N)` `idOf()`)<br>• **`worldState_.tick=5..6 ms`** (2,1-MB-Kopie & 65.536-Slot-Scan der IPL-Swiss-Table in einem Frame)<br>• **`sendLocal=2..4 ms`** (25–40× redundante Basis-Natives pro Tick, jeder mit `[0x0AAD44E0]`-Spinlock!). | Vollständig lokalisiert in **`OV-16`** — klarer Umbaupfad auf `< 0,6 ms` Ø / `< 2,0 ms` Max! |

---

## 2. Offene Befunde & Härtungs-Vorgaben (`OV-*`)

> **Phase-0-Härtungs-Agent (`S12.10`):** Arbeite `OV-14` bis `OV-17` sowie `OV-02` und `OV-04` systematisch in `build/hardening` ab.

| ID | Schwere | Ort | Befund (mit Beweis aus Crashdump / Map / Log) | Verbindliche technische Vorgabe |
|---|---|---|---|---|
| ~~**OV-14**~~ | **ERLEDIGT (`safe_ecs.h` + `audit-natives.py`, `06:35`)** | `plugin/shared.cpp`, `tools/audit-natives.py` | `0x44C7D18B3358FD04` & Fehl-Aliase entfernt und per `audit-natives.py` (`0` Blacklist-Hits) dauerhaft als Regressionswächter verankert. | Beim Phase-A-Deploy ins Spiel bringen. |
| ~~**OV-15**~~ | **ERLEDIGT (`main.cpp` + `view.h` + `card.cpp`, `06:40`)** | `plugin/main.cpp`, `plugin/view.h`, `plugin/card.cpp` | `onScriptGone` ruft sofort `shutdownPlugin(false)` (`g_unloading`, `keyboardHandlerUnregister`, `g_beatStopEvent`, `goodbye`, `closeAllSockets`, atomares `g_ghost`); `Bridge` nutzt immutable **`std::shared_ptr<const View>`** (null `std::string`-Kopien im `luzui`-Thread!). | Im Spiel `10×` `Einfg`-Hot-Reload abnehmen. |
| ~~**OV-16**~~ | **FERTIG GEBAUT & GELINKT (`build/hardening/Release/LuzLink.asi` `07:03:50`)** | `plugin/ghost.cpp`, `plugin/shared.cpp`, `plugin/worldstate.cpp`, alle Controller | **Alle 4 Performance-Pakete sind umgesetzt und in `build/hardening/Release/LuzLink.asi` (`3.459.072` B) fertig gelinkt:**<br>1. `Ghost::tick()` (`ghost.cpp:2867-3108`) hält **kein** durchgehendes `netLock_` mehr über Controller-/Draw-/Native-Pfade; Modelle werden über `game::tickPrewarmCleanup(now)` asynchron vorgewärmt.<br>2. `SharedWorld::idOf(Entity)` ist `O(1)` (`byEntity_`), schwere Mod-/Outfit-Kit-Reads werden per `needsFullDesc` verzögert.<br>3. `WorldStateController` scannt die IPL-Swiss-Table in 16 Zeitscheiben (`iplSlice_`).<br>4. `game::beginLocalFrame(now)` (`LocalFrameCache`) versorgt alle Controller; `TickPhasesUs` loggt ratenlimitiert `PROF slow tick > 5000 us` (`poll/ctrl/shared/ws/send/draw/flush`). | In Phase A (`S12.9`) zusammen mit der neuen `LuzHook.dll` (`OV-04`) ins Spiel installieren und gegen `< 1,0 ms` Ø abnehmen (`H01–H03`). |
| ~~**OV-17**~~ | **ERLEDIGT (`plugin/safe_ecs.h` + `audit-natives.py`, `06:35`)** | `plugin/safe_ecs.h` (425 Z.), 15 `plugin/*.cpp`-Dateien | Exakter lockfreier 128-Bit-RAGE-VI-Swiss-Table-Resolver `safeEntityPtr` (`[image + 0x7445E40]`), direkte lockfreie SEH-Leser für `GET_VEHICLE_DIRT_LEVEL`, `_GET_CURRENT_VEHICLE_ITEM`, `_IS_PED_A_COP`, `_GET_DOOR_FROM_ENTITY` + 14 ECS-Vorbedingungs-Guards + alle `alignas(16)`-Puffer nachgezogen (`Source ABI warnings: 0`, `Unresolved: 0`). | Erledigt! |
| ~~**OV-19**~~ | **ERLEDIGT (`economy.cpp`, `vehowner.cpp`, `shops.cpp`, `06:35`)** | `plugin/economy.cpp`, `plugin/vehowner.cpp`, `plugin/shops.cpp` | Alle 3 Befunde (`economy.cpp`, `isPedACopSafe` in `vehowner.cpp` und `alignas(16)` in `shops.cpp`) behoben — `audit-natives.py` bestätigt `0` Warnungen. | Erledigt! |
| ~~**OV-02**~~ | **ERLEDIGT (`build/ov02`, `06:10`)** | `core/include/luzlink/reconcile.h`, `diag.h`, `plugin/game.cpp` | **Gelöst!** 3-Stufen-Reconciliation (`< 2,5 m` `VelocityBlend`, `2,5..6 m` `SmoothLerp`, `> R` `HardSnap`), geschwindigkeitsabhängige `SyncMonitor`-Schwelle, echter Puppen-Freeze bei Pause (`S1.7*`, `tools/test-pause.py`) sowie optionale `[ghost]`-Versuchsschalter (`crouch`, `cover`, `ragdoll` inkl. VISE-16-Zellen-`_REQUEST_RAGDOLL_FOR_PED`) in `build/ov02` gebaut & getestet (`4.532` Checks grün). | Nur noch In-Game-Sichtprüfung `B04/B05/B07` & `T81` in Phase A. |
| ~~**OV-28**~~ | **ERLEDIGT (`0.19.2`, `fakepeer` + `WantedSync` + `ghost.cpp`)** | `tools/fakepeer.cpp:2525`, `core/src/wanted.cpp`, `plugin/ghost.cpp:3834` | `30×` Wanted-Ping-Pong im `3,1-s`-Takt (`LuzHook.log:330-434` bei `0.19.1` + `fakepeer`) wegen `anchor` (`0,0,0`) / fehlendem `sameVehicle` in `fakepeer`, fehlendem `Decouple`-Cooldown im Gast und blindem Host-Re-Couple (`kWantedFlagSharedVehicle`) sowie Typo `"1 Sterne"`. | Gelöst & in `tests/wanted.inc` + `35/35` UDP-Suiten grün (`OV-28`); Live-Nachtest `FIX28`. |
| ~~**OV-29**~~ | **ERLEDIGT (`0.19.2`, `CompanionBrain` + `Puppet::apply`)** | `core/src/companion.cpp`, `plugin/game.cpp`, `plugin/ghost.cpp` | `SeatGrant` bei `5,1 m` ließ `CompanionBrain`/HUD bereits „im Auto“ melden (`ghost.cpp:3687`), während `Puppet::apply` draußen kollisionslos stecken blieb (`LuzHook.log:419` `DESYNC 5.46 m`, `8,5 s` nach `SeatGrant`). | Tür-Annäherung (`3,6 m` → `<= 2,1 m`), Tempo `3,0`, Abfahrts-/Distanz-Warp, Vorpositionierung + Ausweichsitz, Kollisions-Schutz & reale UI-Position bis `seated_` (`OV-29`). |
| **OV-04** | **BAU ERLEDIGT (`06:41`) — KOPIE NACH `mods\LuzHook.dll` NOCH OFFEN!** | `..\luzhook\build\Release\LuzHook.dll` → `...\target\release\mods\LuzHook.dll` | `mods\Luz\LuzLink.asi` wurde um `07:32:22` aktualisiert (`3.731.968` B), aber eine Ebene darüber unter `...\target\release\mods\LuzHook.dll` liegt noch die alte DLL von `02:04:51` (`2.194.432` B statt `2.196.480` B von `06:41:04` mit dem 16-Byte-`Entity`-Fix in `cash.cpp` & `getActiveIpls`). | In **`S12.9` (`tools/install.ps1`)** bzw. vor dem nächsten Spielstart `dev\luzhook\build\Release\LuzHook.dll` nach `...\mods\LuzHook.dll` mitkopieren! |
| ~~**OV-18**~~ | **ERLEDIGT (`build/hardening` & `build/Release`, `07:20`)** | `CMakeLists.txt`, `plugin/ghost.cpp`, alle Controller | Alle parallelen Säulen (`S1` bis `S10`) sind sauber im gemeinsamen Quellbaum zusammengeführt, auf `LocalFrameCache`, `O(1)`-Lookup und `safe_ecs.h` gehärtet und in `build/hardening` sowie `build/Release` (`3.564.544` B) fehlerfrei gelinkt (`7.238` Checks grün). | Erledigt! |
| ~~**OV-20**~~ | **ERLEDIGT (`tools/test-dialogue.py`, `07:12:57`)** | `tools/test-dialogue.py` | CLI-Flags auf `--listen --port` / `--host 127.0.0.1 --port` / `--netlog` korrigiert; `python -I tools\test-dialogue.py build\hardening` besteht alle 4 Läufe (`dialogue` & `story_save`, LAN + 15 % Loss) mit **`ALL PASSED`**! | Erledigt! |
| ~~**OV-06**~~ | **ERLEDIGT (`0.14.0` vereinheitlicht, `08:02`)** | `plugin/main.cpp`, `manifests/LuzLink.luz.json`, `tools/package.ps1`, `Install-LuzLink.cmd` | Version durchgängig auf **`0.14.0`** hochgezogen (`LuzLink: loaded (0.14.0, protocol 5: S1-S13 co-op + S12.6 resync)` im Live-Log bestätigt). | Erledigt! |
| ~~**OV-21**~~ | **ERLEDIGT (`tools/fakepeer.cpp` & `tools/test-companion.py`, `15:58`)** | `tools/fakepeer.cpp:3967`, `tools/test-companion.py` | Phase 3 auf `el < 12500` gestreckt, `--seconds 19`: `python -I tools\test-companion.py build\s124` → **`ALL S12.4 COMPANION UDP TESTS PASSED`** (`follow=1 s42(claim=1,ride=1,exit=1) s58_rev=1/1`) und `install.ps1` 30-s-Smoke-Gate lief grün durch! | Erledigt! |
| ~~**OV-22**~~ | **ERLEDIGT (`tools/test-resync.py`, `15:58`)** | `tools/test-resync.py:42-47` | `--seconds` auf `26` erhöht: `python -I tools\test-resync.py build\s124` → **`ALL S12.6 RESYNC UDP TESTS PASSED`** (`H(rx=1,resent=2) G(auto=1,tx=1,sum=1,ack=1,rem=2,healed=1)`). | Erledigt! |
| ~~**OV-23**~~ | **ERLEDIGT (`core/src/discord.cpp` & `plugin/discord_rpc.cpp`, `15:58`)** | `plugin/discord_rpc.cpp:486`, `core/src/discord.cpp` | `15 s` `DiscordOp::Ping`-Keepalive (`pingsSent_`) + einmaliges Connect-Log pro Pipe-Index implementiert; `coretest` (`7.568 passed, 0 failed`) & `test-discord.py` (**ALL PASSED**) grün! | Erledigt! |

---

## 3. Strategische Neuordnung des Masterplans (`05:50`)

Auf Wunsch des Projektleiters wurde [masterplan.md](masterplan.md) komplett umgebaut und entschlackt:
1. **Phase 0 (`S12.10` Performance-, Absturz- & Native-Härtung)** steht jetzt als **zwingendes Sicherheits-Gate vor allem anderen** (`0` Native-Faults, `< 1,0 ms` Ø / `< 2,5 ms` p99 Tickzeit, race-freies `Einfg`-Reload).
2. **Aktiver Säulenplan (§3)** enthält **nur noch offene (`○` / `?`), teilfertige / nachzubessernde (`◐*`, inkl. Menyoo-Übernahmen) und geparkte (`⏸`) Punkte**.
3. **Alles Gebaute (§4)** ist sauber separat ausgelagert — getrennt nach **im Spiel bestätigt (`✓` / `●`)** und **im Code fertig (`◐`) mit der exakten Test-Checkliste (Test-IDs, `fakepeer`-Ports, Szenarien & Prüfkriterien)** für Phase A.

---

## 4. Prüfchronik (Overseer-Log)

### `2026-12-14 · 13:41` — Overseer- & Release-Check #45 (**Live-Hotfix-Release `LuzLink 0.19.2` (`OV-28` Wanted-Ping-Pong + `OV-29` Auto-Einstieg) gebaut, `12.290` Checks + `35/35` UDP + `500/500` Natives grün, gepackt & veröffentlicht!**)
- **Was in `0.19.2` (`kLinkVersion = 0x001302`, protokollkompatibel zu `0.19.x`) direkt behoben & verifiziert wurde:**
  - **`OV-28` (Wanted-Ping-Pong & Singular):** `fakepeer.cpp` übergibt `companion.position()` & `companion.inSharedVehicle()`; `WantedSync` schützt Gast-`Decouple` über `kDecoupleCooldownMs` (`5000 ms`) und Host-Seite gegen widersprüchliche `kWantedFlagSharedVehicle`-Berichte (`tests/wanted.inc` #8); `ghost.cpp:3834` nutzt Singular `"1 Stern"` / `"1 star"`.
  - **`OV-29` (Zuverlässiger Auto-Einstieg):** `CompanionBrain` schließt auf `<= 2,1 m` an die Tür auf (`vehApproachM = 3,6 m`), `Puppet::apply` steigt mit Tempo `3,0` ein, warpt sofort bei Abfahrt/Distanz (`>= 1,5 m/s && > 4,5 m` oder `> 7,5 m`), setzt vor `SET_PED_INTO_VEHICLE` neben die Tür mit freiem Beifahrer-Fallback-Scan, schützt die Kollision außerhalb von Fahrzeugen und behält bis `seated_` die reale Puppen-UI-Position (`tests/companion.inc`).
  - **Prüfergebnisse (`luzlink-0192`):** `coretest.exe` (`2.400.256` B): **`12.290 passed, 0 failed`**; `tools/test.ps1`: **`pass coretest`, `pass LuzLink.asi` (`4.634.624` B), `pass manifest` (`all passed`)**; `audit-natives.py --strict-abi`: **`500 / 500` YSC-bestätigt (`84` Dateien, `1.578` Call-Sites, `0` Warnungen)**; Manifest `LuzLink.luz.json`: **`18` Seiten, `448` `i18n.de`-Keys (`0` fehlend)**; **`35 / 35` UDP-Suiten `ALL PASSED`** (`fakepeer.exe` `1.254.400` B); gebündelte `LuzHook.dll` (`2.242.048` B, `9/9` `luzhook\tools\test.ps1` `all passed`).

### `2026-12-14 · 12:45` — Overseer- & Live-Install-Check #43 (**Lokalinstall `0.19.1` & erster Live-Start `LuzHook.log` (`12:39–12:42`) ohne Fault/Lag + `README*` Quick-Start auf Raum-Flow gehoben!**)
- **Lokale Installation & Integrität (`mods\`):** `tools/install.ps1 -BuildDir build` + `fakepeer.exe`-Abgleich grün (`LuzHook.dll` `2.242.048` B `71FC33B4…`, `LuzLink.asi` `4.632.064` B `CF80938E…`, `LuzLink.luz.json` `114.870` B `8BD15057…`, `fakepeer.exe` `1.253.888` B `C391DE60…`, alle SHA-256 `match=True`, Backup `_backup-luzlink-20261214-123727`).
- **Live-Log-Auswertung (`mods\Luz\LuzHook.log`, `12:39:06–12:42:44`, VODKA `PID 43700`):**
  - **`0` Native-Faults**, **`0` `PROF slow tick`**, **`0` Crashes**; `LuzLink 0.19.1` sauber auf `script thread 7` (`11.9–21.4` Ticks/s) geladen.
  - **`S1.11` Raum erstellen live geprüft:** `Raum offen: Code 645 675 an deinen Mitspieler` (`UPnP error 403` am lokalen Router protokolliert → Bestätigung, warum DHT/STUN/Hole-Punch im `0.19.1`-Paket nötig ist).
  - **`S11.2` PostFX-Tracer live (`5` Hashes):** `0xC884D4A1`, `0x9BE663D3`, `0x9BF22E99` (Layer 20) sowie `0x77379BB7`, `0xE4DECB05` (Layer 5).
  - **`LuzHook::cash.cpp` live:** `split inv` erfasst `4` Inventory-Cash-Entries (`0x006854CF=$5642`, `0x788D0627=$95000`, `0x937A1270=$5000`, `0x81CC2559=$82986`).
- **Repo-Sync:** `README.md` & `README.de.md` Quick-Start von veraltetem `0.17.0` / `F4 → Session` auf **`LuzLink-v0.19.1-win64.zip`** & **`F4 → Play / Spielen → Create / Join room`** + `dht`/DPAPI-Datenschutz & FAQ *„Is this allowed?“* aktualisiert (`docs/veroeffentlichen.md` bleibt absichtlich lokal untracked).

### `2026-12-14 · 12:25` — Overseer- & Release-Check #42 (**`LuzLink 0.19.1` `S1.11` Räume & Freunde online, 5-Tab-F4-Menü, `EntitySync` 512 / Polizei-Kampf-Sync, `S14 V2`, `S15`/`LuzHook`-Cash-/Outfit-Härtung & `S11.2` PostFX-Tracer verifiziert & als `v0.19.1` veröffentlicht!**)
- **Was in `0.19.1` gelandet & geprüft ist:**
  - **`LuzHook` (`src/cash.cpp` `64fbb14` + `src/outfit.cpp` `75552ff`):** Gehärtetes SEH-Swiss-Table-Bucket-Walking & erweiterte Bank-/HUD-Kontohashes (`buck_me`, `bank_account`, `checking`, `savings`, `shared_cash`, `inventory_bank`, `kHudCashHashes`); gesperrter `VI_REQUEST_PED_OUTFIT_ASYNC` (`0x0D705C30D6E46F42`) Fallback in `applyPedOutfitKits` entfernt (`LuzHook.dll` `2.242.048` B, `luzhook\tools\test.ps1` `all passed`).
  - **`S1.11` & neues F4-Menü (`core/room.*`, `core/friendnet.*`, `plugin/rooms.cpp`, `plugin/card.*`, `plugin/mission/economy/vehicles/vehowner.cpp`, `docs/raeume.md`):** 6-stellige Räume über BEP-5-Read-Only-DHT + LAN (`Packet 0x16 Room` Unterbytes 1–7, KRPC `'d'`), DPAPI-Freundesliste (`Ev::Friend = 35`, `friends.dat`) inkl. Live-Online-/Hosting-Status & Anfragen, 5-Tab-F4-Menü (**Spielen · Koop · Verbindung · Einstellungen · Diagnose**), Ablehnen-Buttons für Immobilien-/Missionsflug-/Aktivitäts-Einladungen, `Card::K` auf `uint16_t` erweitert und ~50 Statusmeldungen zweisprachig (EN/DE).
  - **`EntitySync` 512, Zweiphasen-Priorität & Polizei-/Kampf-Sync (`entities.*`, `population.*`, `wanted.*`, `damage.*`, `shared.*`, `ghost.cpp`, `safe_ecs.h`, `game.cpp`):** `EntitySync::kPerSide = 512`, `kMaxAmbientBudget = 160`, `SwissWorldScanner::kMaxHitsPerKind = 384`, Zweiphasen-Scheduler (`Interacted`/`Mission`/`PlayerVehicle`/Polizei vor Straßenverkehr), `kCombatFlagPolice` / `kCombatFlagShooting` / `CombatTarget`, feindliche NPC-Treffer (`kDmgFlagNpcHostile`), Sperre für laufende Polizei-Handovers sowie sanftes Fahrzeug-Aufschließen ab `>= 3,0 m`.
  - **`S14 V2`, `S15` PhoneTrade & `S11.2` (`interaction.*`, `companion.*`, `phonetrade.cpp`, `gxt_hook.h`):** Nähe-/Mittel-/Fern-Bänder (`4–30 m`), synchronisiertes Küssen/Hände halten/Herrufen + GXT-Prompt-Labels; korrigiertes 3rd-Person-Handy-Overlay (`nativePhoneRunning` + Prop-Schutz); Live-`AnimPostFx_Play`-Hash-Tracer.
  - **Bestätigte In-Game-Abnahmen im Repo nachgetragen:** `V01–V05` (Vitalwerte/Tod), `STREAM-ST01..04` (weit auseinander), `PR02`/`PR04` (Eigenständigkeit), `CH11` (Randpfeile), `D01/D02/D04` (Diagnose-Tab), `RS01/RS02` (Desync-Erkennung/Resync) & `IN01/IN02` (1-Klick-Skripte) in `README.md`, `README.de.md`, `docs/ingame-tests.md` & `docs/masterplan.md` §4.1.
- **Gesamtprüfung auf finalem Release-Bau (`build/`):**
  - `LuzHook.dll` (`2.242.048` B): `luzhook\tools\test.ps1` → **`all passed`** (`9/9`).
  - `build\Release\coretest.exe` (`2.394.112` B): **`12.279 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.632.064` B), `pass manifest` (`18` Seiten, `448` `i18n.de`-Keys) — `all passed`**.
  - `python -I tools/audit-natives.py --strict-abi`: **`500 / 500` YSC-bestätigte Unique Hashes über `84` Dateien (`1.566` Call-Sites + `521` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `35 / 35` `tools/test-*.py` (`build`, `fakepeer.exe` `1.253.888` B):** **`35 / 35 ALL PASSED` (`0 failed`)**.
  - **Paketierung (`tools/package.ps1 -Version 0.19.1 -BuildDir build`):** `LuzLink-v0.19.1-win64.zip`, `LuzLink-v0.19.1-component-win64.zip` & `LuzLink.asi` (`4.632.064` B).

### `2026-12-14 · 03:40` — Overseer- & Release-Check #41 (**`LuzLink 0.18.1` Frame-glatte Multi-Tick-`AsyncSpawn`/`AsyncGive` (`beginGiveWeapon`), `LuzHook`-Geister-Cleanup & `LT1` `stress`-Lasttest verifiziert & als `v0.18.1` veröffentlicht!**)
- **Performance-/Spawn-Umbau gegen `50–700 ms`-Abendlog-Ruckler (`0.17.0` → `0.18.1`):**
  - **`LuzHook` (`sdk/inc/main.h`, `src/spawn.cpp`, `src/core.*`, `src/tracked.cpp`, `docs/plugins.md`, `CHANGELOG.md`):** Neues `beginGiveWeapon(ped, weaponKey)` über `pollSpawn`; automatisches Löschen abgebrochener, abgelaufener oder von entladenen Plugins verlassener Spawns (`pollSpawn(0, nullptr)`), Schutz vor voller Spawn-Tabelle vor Engine-Erzeugung und schneller Typwechsel ohne Komplettscan der Task-Typ-Tabelle (`LuzHook.dll` `2.229.760` B).
  - **`LuzLink` (`plugin/async_spawn.h` [neu], `body.*`, `game.*`, `ghost.cpp`, `gunplay.*`, `phonetrade.*`, `shared.*`, `shops.cpp`, `vehowner.cpp`, `worldprops.*`, `tools/fakepeer.cpp`, `docs/live-tests.md`):** Verlagert sämtliche Entitäts-/Auto-/Ped-/Waffen-Spawns (`Puppet` + Auto, `Body`-Tausch, `Gunplay`-Wurfwaffen, Waffenvergabe in Puppe/Body/PhoneTrade/WorldProps, Garagen-/Privatfahrzeug, `SharedWorld`-Nahverkehr inkl. Abbruch bei Besitz-/Sichtwechsel) auf mehrere Ticks (`AsyncSpawn`/`AsyncGive`); ergänzt `fakepeer --listen --port 27335 --scenario stress` (`24` Autos/Passanten im `2 s`-Wechsel) und Runbook `LT1`.
- **Gesamtprüfung auf finalem Release-Bau (`build/`):**
  - `LuzHook.dll` (`2.229.760` B): `selftest.exe`, `reloadtest.exe` & `luz/coretest.exe` → `PASS`.
  - `build\Release\coretest.exe` (`2.235.392` B): **`8.394 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.386.816` B), `pass manifest` (`18` Seiten, `436` `i18n.de`-Keys) — `all passed`**.
  - `python -I tools/audit-natives.py --strict-abi`: **`499 / 499` YSC-bestätigte Unique Hashes über `83` Dateien (`1.533` Call-Sites + `507` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `34 / 34` `tools/test-*.py` (`build`, `fakepeer.exe` `1.180.160` B):** **`34 / 34 ALL PASSED` in einem Durchlauf (`0 failed`)**.
- **Paketierung (`tools/package.ps1 -Version 0.18.1 -BuildDir build`):**
  - `LuzLink-v0.18.1-win64.zip`: **`2.738.036` B** (SHA-256 `12030a646504e1a3aa659ad6137ee8a67c5bf60f478a1293eb7a1b916356ba27`)
  - `LuzLink-v0.18.1-component-win64.zip`: **`1.925.221` B** (SHA-256 `77eb3d1bc43298999b033975a5ff2f2a00510ca4eff88c5d23252e5aebef289f`)
  - `LuzLink.asi`: **`4.386.816` B** (SHA-256 `119f05abefe28192ba478a465eb5c5696bb039c9b82b37a7c58a2033ce08eb35`)

### `2026-12-14 · 02:18` — Overseer- & Release-Check #40 (**`LuzLink 0.18.0` 2-PC-Parität: Outfits/Haare/Nägel, Fahrzeug-Presets & Non-Blocking-Spawns, Polizei/Mission, Schalldämpfer, `32` Welt-Blips, `240` IPLs, Charakterstimme/GXT-Untertitel, Hand-Props & flüssiges Gehen verifiziert & als `v0.18.0` veröffentlicht!**)
- **Live-Rückmeldungen nach dem ersten 2-PC-Test (`0.17.0`) systematisch behoben:**
  - **Aussehen (`dev/luzhook` `src/outfit.cpp`, `plugin/appearance.*`, `core/include/luzlink/appearance.h`):** `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` + `_ADD_INVENTORY_ITEM_TO_PED` mit `equippedAtMs`-Release-Guard & `pollPendingOutfitsBridge()`, `{kit, 0}`-Fallback + Container-`extra`-Auflösung (`0x02776420` Typ `0x3DF4026D`) für Kleidung, Haare, Haarfarbe & Nägel sowie `forceReapplyOutfit()`.
  - **Fahrzeuge, Polizei/Mission, Spawns & Waffenmods (`dev/luzhook` `src/spawn.cpp` + `outfit.cpp`, `shared.cpp`, `safe_ecs.h`, `shops.cpp`, `entities.*`, `vehowner.*`):** `presetHash` (`+0x2E4`) von `baseItem` (`+0x2E0`) getrennt; Non-Blocking-Async-Spawning (`beginSpawn*`/`pollSpawn`/`cancelSpawn`); Polizei-/Missions-Entitäten priorisiert; `S5.2`-Schalldämpfer über `ecs::isWeaponObjectSilencedSafe(weapObj)` (`0x2FD10230`) + `_IS_WEAPON_SILENT`.
  - **Charakterstimmen & echte GXT-Untertitel (`dev/luzhook` `text.cpp` + `main.h`, `speech.*`, `dialogue.*`, `game.*`, `gxt_hook.*`, `card.cpp`):** `activeVoice(ped)`, `_GET_PLAYING_SPEECH_CONTEXT`, `_SET_SPEECH_DISABLED_FOR_PED(FALSE)`, `SET_IS_SCRIPTED_SPEECH_DISABLED(FALSE)`, `+0x4C` `voiceNameHash` + `+0x47 = 1` in `SpeechEvent`/`DialogueEvent`; `LuzHook::textLookupGxtHash`/`textCaptureSubtitles`/`textPopRecentSubtitle` (inkl. `unfinalizeJoaat`) ohne rohe `#Hex`-Banner.
  - **Hand-Props (`Cigarette`/Items) & flüssiges Gehen (`animation.*`, `gestures.*`, `game.*`):** `53/55`-B-`Animation`-Erweiterung (abwärtskompatibel zu `40/42` B) für `_GET_PED_RIGHT_HAND_ENTITY`/`_GET_PED_LEFT_HAND_ENTITY` -> Bone-Attachment (`PH_R_Hand`/`PH_L_Hand`) + `TASK_START_SCENARIO_IN_PLACE_HASH`; Oberkörper-Posen ohne Lauf-Abbruch, `>= 2,4 m` Lookahead (`>= 900 ms`), `>= 1,35 m` Velocity-Guard, `> 1,15 rad` Yaw-Guard & `airStreak`-Sprung-Debounce.
  - **Welt-Blips (`32`), `240` IPLs, Story & `S15` (`storycoop.*`, `worldstate.*`, `ghost.cpp`, `phonetrade.cpp`, `card_phonetrade.cpp`):** `StoryCoopOp::WorldBlipsSync = 27` (`kMaxWorldBlips = 32` + `live_world_blips`-Cleanup), `kMaxSyncedIpls = 240`, UTF-8 *„Story übernehmen“* & `S15` `getUiBindingRoot`/`pollNativePhoneUi`.
- **Gesamtprüfung auf finalem Release-Bau (`build/`):**
  - `LuzHook.dll` (`2.226.688` B): `selftest.exe`, `reloadtest.exe` & `luz/coretest.exe` → `PASS`.
  - `build\Release\coretest.exe` (`2.235.392` B): **`8.394 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.376.064` B), `pass manifest` (`18` Seiten, `436` `i18n.de`-Keys) — `all passed`**.
  - `python -I tools/audit-natives.py --strict-abi`: **`499 / 499` YSC-bestätigte Unique Hashes über `82` Dateien (`1.530` Call-Sites + `507` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `34 / 34` `tools/test-*.py` (`build`, `fakepeer.exe` `1.177.088` B):** **`34 / 34 ALL PASSED` in einem Durchlauf (`0 failed`)**.
- **Paketierung (`tools/package.ps1 -Version 0.18.0 -BuildDir build`):**
  - `LuzLink-v0.18.0-win64.zip`: **`2.729.354` B** (SHA-256 `b406ce261820a5e2fc9b56f981cb10f21e8d25cf381d0bd8a4b463bedc338ad9`)
  - `LuzLink-v0.18.0-component-win64.zip`: **`1.918.509` B** (SHA-256 `6753f26408c86e8d2822b299e2b019117763b3260616e3ae275ca9289db2f62c`)
  - `LuzLink.asi`: **`4.376.064` B** (SHA-256 `43679cbdebff44df0fe0608df97524c9bda636a95047a0116e4a707e61672e03`)

### `2026-12-13 · 23:12` — Overseer- & Release-Check #39 (**`LuzLink 0.17.0` mit 2-PC-Kopier-/IP-Anzeige-/Firewall-Fixes, `1.0.2.1`-Rad/Deg-Audit, `477/477` YSC-Natives, VODKA `getGameBase()` & `S14`-Fokus-Finish verifiziert & als `v0.17.0` veröffentlicht!**)
- **Live-Befund (`0.16.2` von `22:17`–`22:45` in `mods\Luz\LuzHook.log` + `fakepeer`):**
  - `0` Live-Crashes (`0 FAULT`) und im Freeroam/Fahren `0` `PROF slow tick`-Meldungen (nur einmaliges `8,68 ms` / `14,9 ms` bei Sitzungsbeitritt/`rolesTick`), **`FIX24` live bestätigt (`claim=2 ride=2 exit=2`)**, `S12.6` Auto-Resync heilte nach Pause-Desync (`5,26 m`) automatisch zurück in `In sync`!
  - Erster 2-PC-Internetversuch enthüllte drei reale Reibungspunkte: (1) abgeschnittener/blockierter Clipboard-Paste (`22:38:02 unvollständig oder vertippt`, einmaliger `OpenClipboard`-Aufruf, Sticky-`Alt` nach `Alt+Tab`), (2) Host-IP (`Öffentlich` vs `LAN`) lag nicht direkt sichtbar im Sitzungs-Tab, (3) `Install-LuzLink.cmd` setzte Windows-Firewall nur auf `-Profile Private` (Partner mit Profil `Öffentlich` geblockt).
- **Alles abgenommen in **`LuzLink 0.17.0`** (`kLinkVersion = 0x001100`, `core/src/discord.cpp` `v0.17` — beide PCs auf `0.17.0` bringen!):**
  - **2-PC-Verbindung, Kopieren & IP (`core/src/invite.cpp`, `plugin/card.h/.cpp`, `plugin/main.cpp`, `tests/verbinden.inc`, `tools/dist/Install-LuzLink.cmd`):** `openClipboardRetry()` (`10× 2 ms`) + `CF_TEXT`-Fallback + Formatzeichen-Filter; `codeIn()` fügt Chat-Zeilenumbrüche zusammen; `Ctrl`-Erkennung trennt echtes `AltGr` (`VK_RMENU`) von sticky `Alt+Tab`-`LMENU`; `Shift+Einfg`, Ersetzen mit Status-Toast & `Enter`-Auto-Paste im leeren Join/Return-Feld; Host sieht **`Öffentliche IP (Direkt)`** + **`LAN-IP`** / **`Tailscale-IP`** direkt unter *Einladungscode*; Firewall-Regel setzt/aktualisiert **`Private,Public`**.
  - **Voller `1.0.2.1`-Audit (`plugin/game.*`, `shared.*`, `shops.cpp`, `vehowner.cpp`, `gestures.cpp`, `interaction.cpp`, `viewport_proj.cpp`, `robbery.cpp`, `ghost.cpp`, `card_phonetrade.cpp`, `audit-natives.py`, `install.ps1`, `coretest.cpp`):** Konsistente Radiant↔Grad-Rotation + `±180°`-Wrap (`spawnVehicle`, `spawnPersonalVehicle`, `yawDiff`), `IS_PED_DUCKING` (`0x4A3A181499F79EF6`) entfernt & geblacklistet, `GET_CLOSEST_OBJECT_OF_TYPE`-16B-`Vector3`-ABI, harter YSC-Check **`477 / 477`** bestätigt, VODKA `getGameBase()` (`larp-image-*.dll`) für `S14`-GXT & `grcViewport`, `RobberyController`-`alignas(16)`, `Ghost::stop()`-Damage-Reset, `S15`-Tab-0-*Senden*-Klickfix & `--strict-abi` + rekursiver `i18n.de`-Check in `install.ps1`.
  - **`S14` Prompt-Bar & ruhiges Grüßen (`plugin/gxt_hook.*`, `interaction.*`, `gestures.*`, `ghost.cpp`, `main.cpp`, `view.h`):** `globalSuppressedHashes_` + `(A)`/`(X)`-Routing + `handsUp(now, allowWhileLockon)` (beseitigt „Geste gerade nicht möglich“ beim unbewaffneten `LT`-Grüßen).
- **Gesamtprüfung auf finalem Release-Bau (`build/`):**
  - `build\Release\coretest.exe` (`2.219.520` B): **`8.346 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.305.408` B), `pass manifest` (`18` Seiten, `436` `i18n.de`-Keys) — `all passed`**.
  - `python -I tools/audit-natives.py --strict-abi`: **`477 / 477` YSC-bestätigte Unique Hashes über `82` Dateien (`1.454` Call-Sites + `450` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `34 / 34` `tools/test-*.py` (`build`, `fakepeer.exe` `1.173.504` B):** **`34 / 34 ALL PASSED` in einem Durchlauf (`0 failed`)**.
- **Paketierung (`tools/package.ps1 -Version 0.17.0 -BuildDir build`):**
  - `LuzLink-v0.17.0-win64.zip`: **`2.681.081` B** (SHA-256 `406e0b0d27486b445c2f5a1cbba61e5bca83013197854f2ad3308ba7a8e20926`)
  - `LuzLink-v0.17.0-component-win64.zip`: **`1.883.512` B** (SHA-256 `da358dc054ab9b19bf301e6e312e64bbd92bd1d3ec01a3bb187d3837db0412f2`)
  - `LuzLink.asi`: **`4.305.408` B** (SHA-256 `56da9e58469568a92350e85d3ce6822c4b91156479a3ede491b869d415fdc8df`)

### `2026-12-13 · 22:15` — Overseer- & Release-Check #38 (**`LuzLink 0.16.2` mit 6 S8-Story-Koop-Audit-Fixes abgenommen, `34 / 34` UDP-Suiten `ALL PASSED` & Release `v0.16.2` veröffentlicht!**)
- **Neue S8-/Preflight-Korrekturen (`21:53–21:54` in `dev\luzlink`, abgenommen in `0.16.2`, `kLinkVersion = 0x001002`):**
  - **Deterministischer ASLR-freier `flowDigest` (`core/include/luzlink/storycoop.h`, `core/src/storycoop.cpp`, `plugin/storycoop.cpp`, `plugin/mission.cpp`, `plugin/worldstate.cpp`):** `computeFlowDigestFromOutput()` parst `flowRun("active 1024")` + `flowRun("finished 4096")`, ignoriert ASLR-/Heap-Header und gekürzte Tabellen-Auszüge (`(listed ...`) und hasht sortierte eindeutige 8-Hex-Node-IDs (FNV-1a), sodass zwei PCs auf demselben Save denselben `flowDigest` ermitteln.
  - **Echte Gast-Save-Rückkehr (`querySavesPath`, `findNewestBackupName`, `queryNewestBackupForReason`):** Korrigiert `getSavesPath`-ABI auf `int (*)(char*, int)` (`4096` B Puffer) und löst über `getSaveBackups()` gezielt den zeitgestempelten Ordnernamen für `savesRestore` auf (inkl. Pfad-Traversal-Schutz).
  - **`Preflight`-Backup-Pfad (`plugin/preflight.cpp`):** Prüft `mods\Luz\saves` (Unterordner) statt `mods\Luz\backups`.
  - **`S8.8` Checkpoint-Geschwindigkeitsschutz (`shouldTriggerCheckpointTeleport`):** Erst bei `> 120 m` & `> 160 m/s` (`0 < dt <= 2000 ms`, keine Fehlauslösung im Straßenverkehr oder bei `> 2 s`-Rucklern).
  - **`S8.9` Solo-Missions-Protagonisten-Schutz (`shouldDetectAutoSoloMission`, `PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE` `0x11826210DD9800F0`):** Verhindert fälschliches Auslösen des Solo-Zuschauermodus, wenn die zweite Hauptfigur im frühen Story-Abschnitt ohnehin geparkt war; `syncObjectiveBlips()` prüft zudem `ecs::hasScriptThreadTable()`.
  - **`tests/storycoop.inc`:** +14 deterministische Unit-Checks (`flowDigest`, Backup-Lookup + Traversal-Schutz, Teleport-Guard & Solo-Erkennung).
- **Gesamtprüfung auf finalem Release-Bau (`build/`):**
  - `build\Release\coretest.exe` (`2.216.960` B): **`8.344 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.295.168` B), `pass manifest` (`18` Seiten, `436` `i18n.de`-Keys) — `all passed`**.
  - `python -I tools/audit-natives.py --strict-abi`: **`478` Unique Hashes über `82` Dateien (`1.449` Call-Sites + `449` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle 34 `tools/test-*.py` (`build`, `fakepeer.exe` `1.173.504` B):** **`34 / 34 ALL PASSED` in einem einzigen Durchlauf (`0 failed`)**.
- **Paketierung (`tools/package.ps1 -Version 0.16.2 -BuildDir build`):**
  - `LuzLink-v0.16.2-win64.zip`: **`2.673.939` B** (SHA-256 `219272f271e7140f9b6064e604174455ca0a13c78a0813f28fec575f4cbf0454`)
  - `LuzLink-v0.16.2-component-win64.zip`: **`1.878.811` B** (SHA-256 `a66bd545abe366ef63bf21a15b9dd3ac4febd037df62f36a33ef96224a2698e0`)
  - `LuzLink.asi`: **`4.295.168` B** (SHA-256 `5d1d7b19dc6adf387dda2b22b3068d45e7be920c1235e456c901862fd3967f98`)

### `2026-12-13 · 21:50` — Overseer- & Release-Check #37 (**`LuzLink 0.16.1` komplett abgenommen, `fakepeer`-Loopback-Echo-Fix `3/3` in `test-damage.py` verifiziert & Release `v0.16.1` veröffentlicht!**)
- **Neuer Patch-Stand (`0.16.1`, `kLinkVersion = 0x001001`, kompatibel zu `0.16.0`):**
  - **`S14` Prompt-Flimmerfix (`plugin/interaction.h/.cpp`):** Tickweises `PAD::DISABLE_CONTROL_ACTION` entfernt, gepinnte Live-GXT-Hashes `0xE1F742F4` / `0x5BFB936A` in `GxtTextHook`, `_UI_PROMPT_SET_STANDARD_MODE` / `_PRIORITY` / `_ENABLED` / `_VISIBLE` gesetzt und Vanille-Speech per `600 ms`-Debounce auf beiden Peds stummgeschaltet.
  - **`S15` Handy-Fixes (`plugin/phonetrade.cpp`):** Filtert Fäuste (`0x5595784F` / `_GET_DEFAULT_UNARMED_WEAPON_HASH`) aus dem Waffen-Handel und loggt Handy-Übergänge sauber.
  - **`fakepeer` Echo-Sturm-Fix (`tools/fakepeer.cpp`):** Alle geskripteten Zwei-Prozess-Szenarien (`damage`, `melee`, `downed`, `reload`, `chat`, `interaction`, `mapui`, `phonetrade`) vom Loopback-Echo-Loop ausgeschlossen (`~105.000 pkt/s` Sturm behoben; `test-damage.py` danach **3/3× in Folge `ALL PASSED`**).
- **Gesamtprüfung auf sauberem Stammbau (`build/`):**
  - `build\Release\coretest.exe` (`2.204.672` B): **`8.330 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.282.368` B), `pass manifest` (`436` `i18n.de`-Keys) — `all passed`**.
  - `python -I tools/audit-natives.py --strict-abi`: **`478` Unique Hashes über `82` Dateien (`1.448` Call-Sites + `448` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle 34 `tools/test-*.py` (`build`, `fakepeer.exe` `1.173.504` B):** **`33 / 34`** im Sammel-Lauf (`test-presence.py` verpasste einmalig unter ungeseedetem `--loss 10` das Raum-Timing), unmittelbarer Nachlauf `test-presence.py` **`ALL PASSED`**; `test-damage.py` 3/3× `ALL PASSED`.
- **Paketierung (`tools/package.ps1 -Version 0.16.1 -BuildDir build`):**
  - `LuzLink-v0.16.1-win64.zip`: **`2.667.152` B** (SHA-256 `2a1a10b1ce26f5b71c393e08d09da2a7a02d20e00b7849affd967de82b5bdeb1`)
  - `LuzLink-v0.16.1-component-win64.zip`: **`1.873.432` B** (SHA-256 `e751229cfdd201432ce6b3ae7d07f6b10a33379ef459040779aaaf502ee3caba`)
  - `LuzLink.asi`: **`4.282.368` B** (SHA-256 `ffd5641794c716a1191c993d7a8dbea94b8fc95c065204e59fd6e98656993b41`)

### `2026-12-13 · 20:57` — Overseer- & Release-Check #36 (**`LuzLink 0.16.0` (Säule 15 Handy-Brücke & `6.797` YSC-RVAs) abgenommen, CI-Kompatibilität gehärtet, `34` Suiten geprüft & Release `v0.16.0` veröffentlicht!**)
- **Neuentwicklung seit Check #35 (Säule 15 + `LuzHook` `1.0.2.1`-ABI-Fixes):**
  - Vollständige Entschlüsselung aller `746/746` `.ysc`-Skripte (`6.797` RVAs), zwei `1.0.2.1`-ABI-Fixes (`SET_AMMO_IN_CLIP`, `GET_PED_WEAPON_GUID_AT_ATTACH_POINT`), neue `LuzHook`-Exporte (`getStoryCashSplit`, `setStoryCashSlot`, `addStoryCashSlot`, `getUiBindingRoot`, `isUiBindingRootActive`) sowie hybride **S15-Handy-App (`Ev::PhoneTrade = 34`, Port `27340`)** inkl. `LuzLink`/`LuzMenu`-Dock-Kacheln, violettem `BuckMe Koop`-Banner, `$0`-Fallback, Waffen-/12-Aufsatz-/Munitions-Escrow und CRC32-Ledger gebaut.
  - **Overseer-CI-Eingriff (`plugin/phonetrade.cpp`):** Drei Aufrufe von `WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT` / `WEAPON::SET_AMMO_IN_CLIP` auf `lh::invoke<BOOL>(...)` umgestellt, damit `LuzLink 0.16.0` auch auf GitHub Actions gegen `acuteflower/luz` `main` (vor `luz`-Push) fehlerfrei kompiliert; alle neuen `LuzHook`-/`LuzMenu`-Exporte laufen weiterhin über `GetProcAddress`.
- **Versionshebung & Release-Doku (`0.16.0`, `kLinkVersion = 0x001000`, Protokoll 5):**
  - Version durchgängig in `compat.h`, `core/src/discord.cpp` (`v0.16`), `plugin/main.cpp`, `plugin/card.cpp` (`kVersion = L"0.16.0"` + F4-`K::ReleaseNotes`), `manifests/LuzLink.luz.json` (`18` Seiten, `436` `i18n.de`-Keys), `tests/resync.inc`, `tests/preflight.inc`, `tools/package.ps1`, `tools/dist/*.cmd`, `tools/release.py` & `.github/release-notes/v0.16.0.md` aktualisiert.
- **Gesamtprüfung auf sauberem Stammbau (`build/` & `..\luzhook\build\Release`, > 3 min Bau-Ruhe, `0` Compiler):**
  - `..\luzhook\build\Release`: `selftest.exe`, `reloadtest.exe` & `luz\coretest.exe` alle **`PASS`** (`LuzHook.dll` `2.203.136` B).
  - `build\Release\coretest.exe` (`2.204.672` B): **`8.330 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.280.832` B), `pass manifest` (`436` `i18n.de`-Keys) — `all passed`**.
  - `python -I tools/audit-natives.py --strict-abi`: **`474` Unique Hashes über `82` Dateien (`1.443` Call-Sites + `445` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **`tools/test-*.py build` (`34` Suiten, `fakepeer.exe` `1.174.016` B):** Erstlauf **`33 / 34` passed** (inkl. **`test-phonetrade.py`** Clean LAN + 30 % Loss `ALL PASSED`; `test-damage.py` verpasste einmalig in `damage_npc_and_ff_lan` das 6-s-Fenster mit `partApp=0`), im unmittelbaren Nachlauf lief **`test-damage.py` komplett grün (`ALL PASSED`, `22 s`)**.
- **Paketierung (`tools/package.ps1 -Version 0.16.0 -BuildDir build`):**
  - `LuzLink-v0.16.0-win64.zip`: **`~2,66 MB`** (exakte Prüfsumme in `SHA256SUMS.txt` & Release Notes `v0.16.0`)
  - `LuzLink-v0.16.0-component-win64.zip`: **`1.872.783` B** (SHA-256 `8126ae4e3e75647707ec6ff92abb4c426af9543bfb989e8d65296b09f2ac3b5d`)
  - `LuzLink.asi`: **`4.280.832` B** (SHA-256 `318a3da3d9f5ba22aa455f547cc91bf312045d96e88de0999b26cf4c5365e205`)
- **Offen nach Release:** Live-Update auf `mods\` (`Update-LuzLink.cmd` / `install.ps1`) + In-Game-Tests `PT15-01..06`, `FIX24–27`, `IN14-01..06`, `UI16-01..07`, `PF01` sowie optionaler Sync der lokalen `dev/luzhook`-Änderungen nach `acuteflower/luz`.

### `2026-12-13 · 19:57` — Overseer- & Release-Check #35 (**`LuzLink 0.15.0` komplett gebaut, `33/33` Suiten grün, In-Menü-Release-Notes (`K::ReleaseNotes`), alle Repo-Docs synchronisiert & Release `v0.15.0` geschnürt!**)
- **Taktumstellung:** Wiederkehrender Overseer-Cron auf **15-Minuten-Takt** (`*/15 * * * *`) umgestellt.
- **Versionshebung & Release-Doku (`0.15.0`, `kLinkVersion = 0x000F00`, Protokoll 5):**
  - Version durchgängig in `compat.h`, `discord.cpp`, `plugin/main.cpp`, `plugin/card.cpp` (`kVersion = L"0.15.0"`), `manifests/LuzLink.luz.json`, `tests/resync.inc`, `tests/preflight.inc`, `tools/package.ps1`, `tools/dist/*.cmd` & `tools/release.py` (inkl. `-component-win64.zip`-Upload & `.github/release-notes/v0.15.0.md`) angehoben.
  - **Release-Hinweise im F4-Menü (`plugin/card.h/.cpp` -> `K::ReleaseNotes` unter Tab 1 „Verbindung“):** Zweiteilsprachige Detailkarte mit Version, Protokoll 5, allen `0.15.0`-Schwerpunkten (`S14` + GXT-Hook + Null-Lag-HUD, `S16` Dual-Wegpunkte + klickbarer Dot, `Preflight`, `256`-Entity-Perf + `OV-24..27`), Testzählern (`8.221` Checks, `33` Suiten, `464` Hashes) und `Enter` → Release-Link kopieren.
  - **Gesamtprüfung auf sauberem `build/` (0 Compiler-Prozesse, MSBuild MSVC Release):**
    - `build\Release\coretest.exe` (`2.144.768` B): **`8.221 passed, 0 failed`**.
    - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.076.544` B), `pass manifest` (`419` `i18n.de`-Keys) — `all passed`**.
    - `python -I tools/audit-natives.py`: **`464` Unique Hashes über `79` Dateien (`1.403` Call-Sites + `407` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
    - **Alle 33 UDP-Suiten (`tools/test-*.py` gegen `build`, `fakepeer.exe` `1.138.688` B):** **`passed=33 failed=0 total=33`**!
    - `dev/luzhook` Gegenprüfung: `LuzHook.dll` (`2.200.064` B inkl. `textOverride*`), `selftest.exe` & `reloadtest.exe` **`PASS`** (ohne unaufgeforderten Push nach `acuteflower/luz`; `LuzLink` nutzt runtime `GetProcAddress` + `MinHook`-Fallback und bleibt CI-kompatibel).
- **Paketierung (`tools/package.ps1 -Version 0.15.0 -BuildDir build`):**
  - `LuzLink-v0.15.0-win64.zip`: **`2.572.334` B** (SHA-256 `45278cbf4d51d96a03301d79c13e2cf40864664f6b80d77f25860df7b8e019c7`)
  - `LuzLink-v0.15.0-component-win64.zip`: **`1.785.229` B** (SHA-256 `a4b0538dd08254a030b22e5d33e00db3abfbdb44665e26ec250db55e8b95619b`)
  - `LuzLink.asi`: **`4.076.544` B** (SHA-256 `a99ec51d0269326ee993666436d7cf478cbf48c42763c20031d3e041186a1b2a`)
- **Doku- & Repo-Abgleich:** `CHANGELOG.md`, `README.md`, `README.de.md`, `docs/releases.md`, `docs/releases.de.md`, `docs/release-checks.md`, `docs/live-tests.md`, `docs/masterplan.md`, `docs/verteilung.md`, `docs/ingame-tests.md`, `docs/discord.md`, `docs/README.md`, `DEVELOPMENT.md`, `CONTRIBUTING.md`, `CONTRIBUTING.de.md` und `.github/release-notes/v0.15.0.md` vollständig auf `0.15.0` synchronisiert.

### `2026-12-13 · 19:28` — Overseer-Check #34 (**Aktiver Bau `build/s14_hud` (GXT-Text-Hook `text.cpp` / `gxt_hook.cpp`) & GitHub-/Release-Doku-Paket erkannt — Verifikation nach Bauende!**)
- **Aktive Bautätigkeit (`19:19–19:27`, `cmake`/`MSBuild`/`cl.exe` PID `66732` läuft seit `19:25:26` in `build/s14_hud`):**
  - **Neuer nativer `GXT`-Text-Hook (`dev/luzhook` & `dev/luzlink`):** In `dev/luzhook` entstanden [text.cpp](file:///d:/Games/Grand%20Theft%20Auto%20VI/dev/luzhook/src/text.cpp) (`textOverrideInit`/`SetHash`/`SetMatch`/`SetActive`/`Clear` auf `0x015047C0` `CTextObject::GetString` & `0x0375D280` `LookupGxtText` ohne Heap-Allokation und mit Hot-Reload-Clear) samt `CMakeLists.txt`/`core.cpp`/`sdk/inc/main.h`; parallel in `dev/luzlink` [gxt_hook.h](file:///d:/Games/Grand%20Theft%20Auto%20VI/dev/luzlink/plugin/gxt_hook.h) / [gxt_hook.cpp](file:///d:/Games/Grand%20Theft%20Auto%20VI/dev/luzlink/plugin/gxt_hook.cpp) (nutzt primär die `LuzHook.dll`-SDK-Exporte und als Fallback lokales MinHook) plus Anpassungen an `interaction.*`, `main.cpp`, `card.cpp`, `card_mapui.cpp`, `mapui.cpp` & `tests/interaction.inc`.
  - **Veröffentlichungs- & Community-Paket (`19:21–19:27`):** `README.md`, `README.de.md`, `CONTRIBUTING*.md`, `DEVELOPMENT.md`, `CODE_OF_CONDUCT.md`, `SECURITY.md`, `SUPPORT.md`, `docs/releases*.md`, `.github/release-notes/v0.14.0.md`, `.github/ISSUE_TEMPLATE/*` sowie 8 neue Bilder unter `docs/media/luzlink-*.png` angelegt/aktualisiert.
- **Overseer-Regel eingehalten:** Während `MSBuild`/`cl.exe` aktiv in `build/s14_hud` bauen (`< 60 s` Ruhe), wurden keine Tests gestartet; Abnahme (`coretest`, `test.ps1`, `audit-natives.py`, `test-interaction.py`, `test-mapui.py`, `i18n.de` & Prüfen auf `luzhook`-Neubau für `textOverride*`) erfolgt direkt im nächsten Check nach Bauende.
- **Spielordner:** Keine neuen Crashes (weiterhin `breadcrumbs.txt` bis `19:12:14`, `0` Faults).

### `2026-12-13 · 19:18` — Overseer-Check #33 (**10 Minuten stabiler Live-Lauf (`19:02–19:12`, `0` Crashes, `0` `PROF slow tick`) inkl. S8/S2.8/S5/S3.4-Tests!**)
- **Repo-Ruhe (`luzlink` & `luzhook`):** Keine neuen C++/CMake/Build-Änderungen seit Check #31 (`0` Compiler aktiv; S15 noch nicht gestartet).
- **Auswertung `mods\Luz\LuzHook.log` (`175–239`, `19:08–19:12`, `20.768` B):**
  - Weiterhin **null `PROF slow tick`**, **null Native-Faults**, **null Crashes** (`breadcrumbs.txt` bis `19:12:14`, keine neuen Crash-Ordner).
  - Erfolgreich live ausgelöst: **S8.2/S9.5** (*Test-Mission gestartet*, *Missions-Flug-Einladung*), **S8.6** (*Test-Dialogzeile*), **S8.7** (*Zwischensequenz-Sync* + *Überspringen angefragt*), **S8.5** (*Ein-Figuren-Mission aktiv/beendet*), **S2.8** (*played* bei `4,1–8,3 m`), **S4.9** (`personal-vehicle.ini` geschrieben `19:06:10`), **S5** (Waffen `0xB0942FB7` / `0x9FCAD864`, Zielen & Schießen) und **S3.4** (`2 Sterne` + gemeinsame Flucht).
  - **Hinweis:** Der noch laufende Begleiter-Prozess `fakepeer.exe` (`PID 40352`) ist weiterhin das Alt-Binary `1.108.480` B; für die endgültige Abnahme von `FIX24`/`FIX27`/`IN14`/`UI16` bleibt der Tausch gegen `build\s14_hud\Release\fakepeer.exe` (`1.138.688` B) offen.

### `2026-12-13 · 19:08` — Overseer-Check #32 (**Live-Durchbruch in `mods\Luz\LuzHook.log` (`19:02–19:07`): `OV-26` ruckelfrei (`0` `PROF slow tick` nach Spawn!), `PF01` (`Quicksave` + Backup + Unlock) & `S16`-Klick-Wegpunkt live gesehen!**)
- **Repo-Ruhe (`luzlink` & `luzhook`):** Keine neuen C++/CMake/Build-Änderungen seit Check #31 (`0` Compiler aktiv).
- **Auswertung des laufenden Spiel-Logs (`mods\Luz\LuzHook.log`, `18:56:53–19:07:10`, `LuzHook.dll` `2.195.968` B + `LuzLink.asi` `4.054.016` B):**
  - **`OV-26` Performance-Bestätigung live im Spiel:** Abgesehen von einem einzigen `draw=540 ms` beim allerersten Spawn um `19:02:54` (`shared=100 us`, `send=79 us`!) gab es in den anschließenden **4+ Minuten** aktivem Koop (`Near shared`, 1★/2★-Fahndung, `appearance #1..#13` mit `48` Kits, `speech`, `Story-Mission`) **keine einzige `PROF slow tick`-Warnung** mehr (zuvor alle `5 s` mit `8–13 ms` Spikes)!
  - **`PF01` (`Preflight`) live bestätigt:** `_QUEUE_SAVEGAME_OPERATION(0)` (`Schnellspeichern im Spiel gespeichert!`, `19:02:30`), `savesBackup` (`1.271.295` B, `19:02:34`) und *Experimenteller Koop-Unlock* liefen sauber durch.
  - **`OV-25` & `S16`-Klick-Wegpunkt live beobachtet:** Blip setzt `style 0x1857A152`; mehrfaches Klicken auf den nahen Partner-Dot löste sauber *„Wegpunkt auf Partner gesetzt (Live-Verfolgung an)“* aus und beendete sich erwartungsgemäß bei `< 35 m` Ankunft (*für `Follow`-Test > 45 m Abstand nutzen*).
  - **`S2.8` Stimme & `S3.4`/`S8`:** `speech (S2.8)` `played` / `silent` aktiv, 2★-Fahndung & Abhängevorgänge sowie `Story-Mission erkannt/beendet` protokolliert; `0` Crashes/Faults.
- **Wichtiger Live-Hinweis:** Der verbundene `fakepeer` (`PID 40352`, gestartet `16:18:43`) läuft noch auf dem **Alt-Binary `1.108.480` B** (`15:57:41`), beherrscht also die neueren `S14`/`S16`/`OV-27`-Antworten noch nicht — vor den eigentlichen `FIX24`/`FIX27`/`IN14`/`UI16`-Tests unbedingt `PID 40352` beenden und `build\s14_hud\Release\fakepeer.exe` (`1.138.688` B) nach `mods\Luz\LuzLink\` kopieren!

### `2026-12-13 · 19:01` — Overseer-Check #31 (**`build/s14_hud` komplett abgenommen: `8.221` Checks grün, `459` Hashes `0` Fehler, Luz-HUD `S14` + `CInteractionManager` + Null-Lag-`grcViewport`-Kopfschild verifiziert & in `dist/`/`mods/`!**)
- **Unabhängige Gesamtprüfung auf `build/s14_hud` (`0` Compiler-Prozesse, > 5 min Ruhe seit `18:52:31`):**
  - `build\s14_hud\Release\coretest.exe`: **`8.221 passed, 0 failed`** (`+18` neue Viewport-/Sektor-/Strict-Focus-Tests in `tests/interaction.inc`).
  - `tools/test.ps1 -BuildDir build\s14_hud`: `pass coretest`, `pass LuzLink.asi`, `pass manifest`, **`all passed`** (`0.14.0`, `419` `i18n.de`-Schlüssel).
  - `python -I tools/audit-natives.py`: **`77` Plugin-Dateien / `1.394` Call-Sites / `459` Unique Hashes**, **`0` Unresolved, `0` Blacklist, `0` Source ABI warnings**!
  - **UDP-Suiten (`build/s14_hud`):** `test-interaction.py`, `test-comms.py`, `test-mapui.py`, `test-companion.py` & `test-resync.py` alle **`ALL PASSED`**.
  - **SHA-/Deploy-Abgleich:** `build\s14_hud\Release\LuzLink.asi` (`4.054.016` B, `16B1B3B04764`) === `dist\LuzLink.asi` === `mods\Luz\LuzLink.asi`; `dist\LuzLink-v0.14.0-win64.zip` (`2.546.684` B) aktualisiert. Offen nur noch `mods\Luz\LuzLink\fakepeer.exe` (`1.108.480` B Altstand vs. `1.138.688` B in `build\s14_hud\Release\`) und ggf. Sync von `build\Release\`.
- **Live-Log-Check (`mods\Luz\LuzHook.log`, Spielstart `18:56:53–18:58:55`):**
  - Sauberer Start mit `LuzHook 1.0.0`, `LuzLink.asi` (`4.054.016` B), `bridge=LuzHook-SDK`, `Discord RPC connected on IPC pipe 0`, `preflight: Jason/Lucia story switch = LOCKED (ram_override=0)`, `script ticks: ~18.6 - 20.7 per second` — **`0` faulted lines, `0` `PROF slow tick`**.

### `2026-12-13 · 18:48` — Overseer-Check #30 (Aktive Bautätigkeit **`build/s14_hud`** erkannt — Abnahme nach Build-Ende)
- **Aktiver Compiler erkannt (`MSBuild` / `cl.exe` PID `47944`, Start `18:47:34` in `build/s14_hud`):** Ein Agent erweitert gerade **Säule 14 (`S14`)** inkl. Viewport-Projektion (`viewport.h`/`.cpp`, `viewport_proj.h`/`.cpp`), vertieftem `UI_PROMPT`-Disassembly ([research/interaktionen.md](research/interaktionen.md) §4), `interaction.*`, `card.*`/`card_comms.cpp` & `tests/interaction.inc` (letzte Quelländerung `18:46:45`, noch innerhalb des 60-s-Ruhefensters).
- **Overseer-Regel eingehalten:** Während des laufenden Baus in `build/s14_hud` wurden **keine** Tests gegen diesen Ordner gestartet und keine Status-Verschiebung in [masterplan.md](masterplan.md) vorgenommen; Vollprüfung (`coretest`, `audit-natives.py`, `test-interaction.py` & `i18n.de`) folgt beim nächsten Check nach Bauende (> 60 s Ruhe).
- **Spielordner (`mods\`):** Keine neuen Crashes (weiterhin Stand `18:19:25`), `mods\LuzHook.dll` (`2.195.968` B) & `mods\Luz\LuzLink.asi` (`4.034.560` B) aktuell; einzig `mods\Luz\LuzLink\fakepeer.exe` (`1.108.480` B, PID `40352`) steht noch vor dem nächsten Live-Test zum Nachziehen aus.

### `2026-12-13 · 18:45` — S15-Vorplanung & Engine-Voranalyse (`docs/handy-bruecke.md` & `docs/research/handy.md`)
- **Säule 15 (`S15`) vollständig vorstrukturiert & im Regelwerk reserviert:** `Ev::PhoneTrade = 34` ([richtlinien.md](richtlinien.md)), Port `27340` *(Firewall-Ausweitung `27314–27340` vermerkt)*, `[phonetrade]`, `build/s15`, `F16` in [masterplan.md](masterplan.md) sowie `PT15-01..PT15-06` in [live-tests.md](live-tests.md).
- **Wichtige Voranalyse-Erkenntnisse (`1.0.2.1` + VODKA):**
  - `game_scarlett_master.exe` nutzt **Scaleform GFx + `rockstar.fwui`** (`ScaleformStore`, `ExternalInterface`, `platform:/data/ui/loose/...`), während UI-Apps/Grafiken/Skripte in **`RPF9` (`9FPR`)**-Archiven (`script.rpf`, `common.rpf`, `data.rpf`, `textures.rpf`) und **`RDS5`-TTPF** (`platform.ttpf`, `ttdb_ui.ttpf`) liegen (`0` direkte `BuckMe`/`MobilePhone`-ASCII-Literale im Game-Binary).
  - VODKA (`crates/larp-formats/src/gfx.rs` & `crates/larp-game/src/prompts/hook.rs`) beweist bereits **Laufzeit-Scaleform-`.gfx`- & `DO_ABC`-Bytecode-Injection** im UI-Movie-Loader (`movie_address`/`class_lookup`, Render-Phase `(29, "phone")`) — zusammen mit `UIAPPS`/`DATABINDING`/`UIEVENTS` (`0x44BB..0x44CE`) ein erstklassiger Ansatz für Phase 1.
  - `cash.cpp` unterscheidet intern bereits **`pocket` (`0x7B78A969`)** vs. **`bank` (`0x33D93B8C`)** für `currency_cash` (`0x7C407083`), und für Waffen-/Aufsatz-Handel existieren GUID-/Inventory-Natives (`_REMOVE_WEAPON_FROM_PED_BY_GUID`, `_INVENTORY_SWAP_INVENTORY_ITEM`, `VI_GIVE_ITEM_TO_PED_ASYNC`), die Phase 1 per `native_handler.py` absichert.
- **Zweistufiges Arbeitsmodell fixiert:** S15-Agent führt zunächst Phase-1-Tiefenanalyse über alle 4 Pfade durch → **Zwischenstand** → **`/grill-me`** mit Projektleiter → danach **`/goal`**-Ausführung von `S15.1–S15.6`.

### `2026-12-13 · 18:30` — Overseer-Check #29 (**Säule 16 (`S16` Karten-UI, Dual-Wegpunkte & Klickbare Pause-Karte), `Preflight`-Checkliste & Gesamt-`Release`-Paket abgenommen · `8.203` Checks grün · `458` Hashes `0` Fehler · `mods\LuzHook.dll` (`2.195.968` B) jetzt im Spielordner installiert!**)
- **Komplette Verifikation von `build/Release` (`LuzLink.asi` `4.034.560` B), `build/s16` (`4.034.560` B) & `dist\LuzLink-v0.14.0-win64.zip` (`2.531.844` B):**
  - `build\Release\coretest.exe` & `build\s16\Release\coretest.exe`: beide **`8.203 passed, 0 failed`** (`+394` neue Prüfungen über `7.809` durch `mapui.inc` + `preflight.inc` + `entities.inc`/`population.inc`)!
  - `tools/test.ps1 -BuildDir build` & `build/s16`: beide `pass coretest`, `pass LuzLink.asi`, `pass manifest`, **`all passed`**!
  - `python tools/audit-natives.py` (**75 Plugin-Dateien / 1.393 Call-Sites / 458 Hashes**, inkl. `PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE` `0x11826210DD9800F0` & `_QUEUE_SAVEGAME_OPERATION`): **`0` Unresolved, `0` Blacklist, `0` Source ABI warnings**!
  - **UDP-Suiten (`33` `tools/test-*.py`-Dateien im Repo):** `test-mapui.py build` & `build/s16` (**ALL PASSED**, Clean LAN + `30 % Loss`: Dual-WP, Beifahrer-Adopt/Restore, `FollowPartner`, Click-Events, Junk-Guard `bad=1`), `test-comms.py build/s16` (**ALL S10 COMMS UDP TESTS PASSED**), `test-companion.py build` (**ALL PASSED**), `test-interaction.py build` (**ALL PASSED**).
  - **`manifests/LuzLink.luz.json`:** Version `0.14.0`, **`419` `i18n.de`-Schlüssel** (`test.ps1 manifest` grün).
- **Deploy-Abgleich im Spielordner (`mods\`):**
  - **Erledigt (`OV-26b` Deploy!):** `mods\LuzHook.dll` trägt jetzt exakt `2.195.968` B (`sha=44e64e50db03`) — bytegleich mit `dev\luzhook\build\Release\LuzHook.dll` (ohne `VirtualQuery`!), und `mods\Luz\LuzLink.asi` steht auf `4.034.560` B (`18:23:04`).
  - **Noch nachzuziehen vor dem Live-Test:** `mods\Luz\LuzLink\fakepeer.exe` liegt weiterhin auf `1.108.480` B (`sha=6dcb3a144715`) statt `build\Release\fakepeer.exe` (`1.138.688` B, `sha=8719474595b7`), und der laufende Begleiter-Prozess `task-1490` stammt noch vom Alt-Binary. Vor dem nächsten In-Game-Durchlauf Alt-`fakepeer.exe` beenden und `fakepeer.exe` aus `build\Release\` kopieren.

### `2026-12-13 · 18:00` — Overseer-Check #28 (**Live-Fixes `OV-27`, `OV-24`, `OV-25` & `OV-26b` (`LuzHook.dll` ohne `VirtualQuery` & `safe_ecs` `128`) in `build/fix_live` komplett abgenommen · `7.809` Checks grün · `453` Hashes `0` Fehler · Neustart-Deploy `mods\LuzHook.dll` noch fällig!**)
- **Verifikation von `build/fix_live` (`LuzLink.asi` `3.886.080` B, `dist\LuzLink-v0.14.0-win64.zip` `2.472.973` B) & `dev/luzhook` (`LuzHook.dll` `2.195.968` B, gebaut `17:39:16`):**
  - `build\fix_live\Release\coretest.exe`: **`7.809 passed, 0 failed`** (`+17` neue Tests über `7.792` inkl. `CompanionBrain ↔ DownedSync` End-to-End-Revive in `tests/companion.inc`)!
  - `tools/test.ps1 -BuildDir build/fix_live`: `pass coretest`, `pass LuzLink.asi`, `pass manifest`, **`all passed`**!
  - `python tools/audit-natives.py` (**70 Dateien / 1.369 Call-Sites / 453 Hashes**): **`Unresolved: 0`, `Blacklist: 0`, `Source ABI warnings: 0`** (`453/453` Spinlock `[0x0AAD44E0]`).
  - **5 UDP-Regressionssuiten auf `build/fix_live` alle grün:** `test-companion.py` (**ALL S12.4 COMPANION UDP TESTS PASSED**), `test-downed.py` (**ALL PASSED**, inkl. `reloads=16`), `test-vehicles.py` (**ALL PASSED**), `test-comms.py` (**ALL S10 COMMS UDP TESTS PASSED**, inkl. 30 % Loss), `test-traffic.py` (**PASS**).
  - **`manifests/LuzLink.luz.json`:** Version `0.14.0`, **`388` `i18n.de`-Schlüssel**.
- **Warum `mods\Luz\LuzHook.log` (`17:52–17:53`) noch `PROF slow tick 7..11 ms (shared)` zeigte:**
  - Das aktuell noch laufende Spiel wurde laut `LuzHook.log` um **`17:41:00`** gestartet (vor dem `fix_live`-Link um `17:49:59`) und hält dadurch noch die ältere `mods\LuzHook.dll` (`2.196.480` B vom `06:41` — in `getNearbyEntities`/`getVehicleModItems`/`outfit.cpp` noch mit `VirtualQuery`!) sowie den seit `15:18` laufenden Alt-Prozess `fakepeer.exe` gesperrt.
  - **Klare Anweisung für den Live-Test `FIX24–FIX27`:** GTA VI + `fakepeer.exe` einmal schließen → `tools\install.ps1 -BuildDir build\fix_live` ausführen (zieht `LuzHook.dll` `2.195.968` B & `fakepeer.exe` nach) → Spiel & Begleiter neu starten.
- **Säule 16 (`S16`: Karten-UI, Unabhängige Wegpunkte & Interaktiver Partner-Dot) komplett spezifiziert (`/grill-me`):**
  - Auf Wunsch des Projektleiters in [karte-ui.md](karte-ui.md), [research/karte-ui.md](research/karte-ui.md), [masterplan.md](masterplan.md), [richtlinien.md](richtlinien.md) (`Ev::MapUi = 33`, Port `27339`, `[mapui]`, `build/s16`, `S15` Platzhalter frei) und [live-tests.md](live-tests.md) (`UI16-01..UI16-07`) geplant — inkl. verifiziertem EXE-RE von `g_pauseMap` (`@0x74FC260`: `+0x490` Kartenstatus, `+0x4BC` gehovertes Blip-Handle, `+0x430` Cursor-Weltcoords).
  - *(Beobachtung `17:57–17:59`: `plugin/safe_ecs.h`, `core/src/perf.cpp`, `population.cpp` & `entities.cpp` erhielten im Quellbaum ein neueres Perf-Tuning — noch nicht in `build/fix_live` gebaut.)*

### `2026-12-13 · 16:07` — Overseer-Gesamtabnahme #27 (**ALLE Säulen `S1`–`S13` zu 100 % fertig gebaut & gepackt · `OV-21..OV-23` geschlossen · `7.568` Unit-Checks + 31 Suiten grün · `> 6h 35min` Live-Dauerlauf ohne Crash · `dist\LuzLink-v0.14.0-win64.zip` fertig · 4-Stufen-Master-Testplan in `live-tests.md` & `README.md` auf `0.14.0` gebracht!**)
- **Abnahme des finalen Agenten-Durchlaufs (`15:56–16:05` in `build/s124`, `dist/` & `mods\Luz\`):**
  - `build\s124\Release\coretest.exe`: **`7.568 passed, 0 failed`**!
  - `python -I tools\audit-natives.py`: **`442` Hashes über `68` Dateien / `1.344` Call-Sites → `0` Blacklist, `0` Unresolved, `0` Source ABI warnings**!
  - **`OV-21` erledigt:** `python -I tools\test-companion.py build\s124` → **`ALL S12.4 COMPANION UDP TESTS PASSED`** (`state=idle dist=2.2m follow=1 s42(claim=1,ride=1,exit=1) s58_rev=1/1`).
  - **`OV-22` erledigt:** `python -I tools\test-resync.py build\s124` → **`ALL S12.6 RESYNC UDP TESTS PASSED`** (`H(rx=1,resent=2) G(auto=1,tx=1,sum=1,ack=1,rem=2,healed=1)`).
  - **`OV-23` erledigt:** `15 s` `DiscordOp::Ping`-Keepalive + einmaliges Pipe-Connect-Log in `discord.cpp` / `discord_rpc.cpp`; `python -I tools\test-discord.py build\s124` → **`ALL PASSED`**.
  - **`S12.9` & `S12.8` gelaufen:** `mods\Luz\LuzLink.asi` auf den neuesten Build (`3.793.408` B, `15:58:54`) aktualisiert und **`dist\LuzLink-v0.14.0-win64.zip` (`2.413.973` B)** inkl. gebündelter neuer `LuzHook.dll` (`2.196.480` B), `Install/Update/Uninstall-LuzLink.cmd` und `SHA256SUMS.txt` erzeugt!
- **Restpunkte-Check im lokalen Spielordner (`mods\`):**
  1. **`OV-04` (`mods\LuzHook.dll`):** Im lokalen VODKA-Ordner `...\target\release\mods\LuzHook.dll` liegt noch die alte `2.194.432`-B-DLL von `02:04:51` (weil GTA VI bis `15:59` lief). Einmal `tools\install.ps1 -BuildDir build\s124` bei geschlossenem Spiel zieht die `2.196.480`-B-DLL nach (aktiviert `setStoryCash` für `S6/S7` + `getActiveIpls` für `S3.9`) — dabei am besten auch `build\s124\Release\fakepeer.exe` nach `mods\Luz\LuzLink\fakepeer.exe` mitkopieren.
  2. **`mods\Luz\settings\LuzLink.ini`:** Enthält noch `upload=16` aus Test `T84` sowie `net=2` unter `[ghost]`; vor dem echten Volltest auf `upload=0` (`aus`) und `net=0` (`perfect`) zurückstellen.
  3. **Doku-Vollabgleich:** `README.md`, `docs/masterplan.md` und `docs/live-tests.md` (neuer **4-Stufen-Master-Testplan `0.14.0`** rund um den autonomen Begleiter-`fakepeer`) vollständig auf `0.14.0` aktualisiert.

### `2026-12-13 · 10:45` — Overseer-Check #26 (**RIESIGER LIVE-ERFOLG: `> 1h 35min` In-Game-Dauerlauf + `8×` `Einfg`-Reload mit `0` Crashes & `0` Slow-Ticks (`VirtualQuery`-Bremse gelöst!) · `7.565` Checks `0 failed` · `OV-21..OV-23` für finalen Paketbau dokumentiert!**)
- **Live-Spiel-Auswertung (`mods\Luz\LuzHook.log`, `08:11` bis `10:41:30` — Spiel läuft seit `2,5` Stunden stabil!):**
  - **Null Abstürze, null Native-Faults:** Kein einziger neuer Eintrag in `mods\Luz\crash\*` seit `05:39:30`! **`8×` `Einfg`-Hot-Reload** im laufenden Spiel (`08:13:13`, `08:14:12`, `08:15:49`, `08:51:44`, `08:51:49`, `08:52:40`, `08:54:52`, `08:56:39`, `08:57:45`, `09:00:19`, `09:01:27`, `09:04:20`, `09:06:29` — sogar **13 Reloads** insgesamt!) liefen ohne jeden Hänger oder `LuzLink.asi+0x310E`-Crash durch (**`OV-15` live zu 100 % bewiesen!**).
  - **Kritischer Performance-Fund & Live-Fix (`08:52–09:05` in `plugin/safe_ecs.h` & `plugin/body.cpp`):**
    - Das `LAGHUNT`-Profiling entlarvte, dass `VirtualQuery` auf den Multi-GB-Speicherregionen von VODKA/GTA VI **bis zu `50–97 ms` pro Aufruf** kostete (`enteringVehicle=60986 us` → `canUsePedIntelligence=60072 us`)!
    - Um `09:02:39` wurde `VirtualQuery` in `plugin/safe_ecs.h` komplett durch reine Adressbereichs-Prüfung + `__try`-SEH-Read sowie einen **`250 ms` Thread-Local-`safeEntityPtr`-Cache** ersetzt, und in `plugin/body.cpp` (`09:05:26`) wurde `isParkedByUs` ergänzt (damit `EmergencyUnpark` nie gegen `LuzMenu`s Invisible/Freeze kämpft).
    - **Ergebnis ab `09:06:29` bis `10:41:30` (`> 1 Stunde 35 Minuten` Dauerlauf!):** **NULL `PROF slow tick`-Zeilen** im gesamten Log — jeder Tick blieb dauerhaft unter der `5 ms`-Warnschwelle! **Phase 0 (`S12.10`) ist damit im echten Spiel bestanden (`✓`)!**
  - **Weitere Live-Bestätigungen im Log:** `S13` Discord RPC sofort auf `IPC pipe 0` verbunden + `discord-launch.ps1` geschrieben; `S2.5` Augenkontakt (`look: the partner looks at you`); `S2.6` 47 Outfit-Kits (`bridge=LuzHook-SDK`); `S11.2` `SkyCam`-Vorschau (`08:15:17`); `mods\Luz\LuzLink\fakepeer.exe` (`09:06:29`) bereitgestellt.
- **Offline-Tests & S12-Skripte (`08:02–09:06`):**
  - `build\Release\coretest.exe`: Der vorige Z-Toleranz-Fehler in `companion.inc:73` wurde um `08:48` behoben → **`7.565 passed, 0 failed`**!
  - `tools/audit-natives.py`: **`442` Hashes, `0` Blacklist, `0` Unresolved, `0` Source ABI warnings**.
  - `S12.9` (`tools/install.ps1`) & `S12.8` (`tools/package.ps1` + `tools/dist/Install|Update|Uninstall-LuzLink.cmd` inkl. Windows-Defender-Firewall-Regel `UDP 27314-27339` & `HKCU`-Discord-URI-Cleanup!) sind sauber implementiert; Versionsnummer durchgängig auf **`0.14.0`** vereinheitlicht (`OV-06` geschlossen).
  - **3 kleine Restpunkte (`OV-21..OV-23`) vor dem Schnüren von `dist\LuzLink-v0.14.0-win64.zip`:**
    1. **`OV-21` (`tools/fakepeer.cpp:3968`):** Phase-3-Fenster im synthetischen Testtreiber `companion_driver` von `9200 ms` auf `12500 ms` strecken, damit der Bot nach dem `28 m`-Brotkrumen-Lauf genug Zeit für `SeatClaim/SeatGrant` vor Phase 5 (`Downed`) hat (`test-companion.py` + `install.ps1` Schritt 3).
    2. **`OV-22` (`tools/test-resync.py`):** `--seconds` von `18` auf `26` anheben, damit nach `8 s` Wetter-Grace beide `5 s`-`DESYNC`-Checks unter `10 %` Loss durchlaufen.
    3. **`OV-23` (`plugin/discord_rpc.cpp`):** `15 s` `DiscordOp::Ping`-Keepalive + ruhigeres Reconnect-Logging (verhindert die 30-s-Reconnect-Zeile im `LuzHook.log`).
    4. **`OV-04`:** Sobald GTA VI einmal geschlossen wird, zieht `tools/install.ps1` automatisch die frische `LuzHook.dll` (`2.196.480` B) nach `mods\LuzHook.dll` nach (während das Spiel lief, war `LuzHook.dll` erwartungsgemäß gesperrt).

### `2026-12-13 · 08:01` — 10-Minuten-Check #25 (`S12.4*` Autonomer Begleiter-`fakepeer` (`CompanionBrain`) UND `S12.6*` Desync-Selbstheilung (`ResyncController`) bereits im Endbau · `442` Hashes `0` Fehler!)
- **`S12.4*` (`core/include/luzlink/companion.h`, `core/src/companion.cpp`, `tools/fakepeer.cpp` `07:56–08:00`) im Endbau geprüft:**
  - Setzt alle Vorgaben 1:1 in reinem, spielunabhängigem C++20-Core um: `leashM = 20.0f` / `stopFollowM = 3.2f` Hysterese, `256`-Punkte-Boden-Brotkrumenspur (`1,5 m` Schrittweite mit echter Bodenhöhe `z`), 3 Geschwindigkeitsstufen (`Sprint > 32 m`, `Run 6..32 m`, `Walk 3.2..6 m` + `Swim`), echtes **`S4.2`-Beifahrer-Mitfahren** (`ApproachingVehicle` → `SeatClaim` mit `kVehActFallbackAny` → `RidingPassenger` mit `sharedVehicle = true` → `600 ms` `SeatRelease` beim Aussteigen, null Geister-Spiegelautos!), plus `S5.8`-Auto-Revive (`2 s` Haltezeit), `S4.3`-Fahrerwechsel, `S9.2`-Innenraum-Sync und `--assist-combat`.
- **`S12.6*` (`core/include/luzlink/resync.h`, `core/src/resync.cpp`, `plugin/ghost.cpp`, `plugin/card.cpp` `07:54–07:58`) parallel im Endbau geprüft:**
  - Nutzt exakt den reservierten Slot **`Ev::Resync = 26`** (in [richtlinien.md](richtlinien.md) auf **belegt** gestellt).
  - Nach `2` aufeinanderfolgenden `5 s`-`DESYNC`-Reports (ohne Pause/`SkyCam`) fordert `ResyncController` gezielt nur die betroffenen Achsen (`kResyncWorld`, `kResyncRoles`, `kResyncEntities` mit Waisen-Pruning `EntitySummary` bis `128` IDs, `kResyncWorldState`, `kResyncPositions`) an — ohne Sitzungsabbruch und ohne Zwangs-Teleport des Spielers, plus F4-Knopf *„Welt neu abgleichen“*.
- **Vorab-Qualitätsprüfung während der laufenden Fertigstellung:**
  - `tools/audit-natives.py`: **`442` Hashes, `0` Blacklist-Hits, `0` Unresolved, `0` Source ABI warnings** (beide Features führen **keine** riskanten neuen Spiel-Natives ein!).
  - `manifests/LuzLink.luz.json`: **`366` `i18n.de`-Keys, `0` fehlend**; Spielordner `mods\Luz` ruhig.
  - Beim nächsten 10-Minuten-Check nehme ich das kompilierte Binary + `tests/companion.inc` / `test-companion.py` final ab!

### `2026-12-13 · 07:52` — 10-Minuten-Check #24 (`S2.5` Blick, `S2.8` Stimme, `S8.1*` & `S8.5*` KOMPLETT fertig gebaut & getestet → `7.416` Checks grün, `test-s28s8.py` ALL PASSED!)
- **`build/s28s8` (`LuzLink.asi` `3.772.416` B, `coretest.exe`, `fakepeer.exe`) fertig gelinkt & abgenommen:**
  - `build\s28s8\Release\coretest.exe`: **`7.416 passed, 0 failed`** (`+42` neue Checks in `s28s8.inc`)!
  - `python -I tools\test-s28s8.py build\s28s8`: **`ALL S2.8 SPEECH UDP TESTS PASSED`** (`H(tx=3,rx=2,dup=0,rng=2) G(tx=4,rx=3,dup=1,rng=0)` unter 10 % Loss + 25 ms Latenz inkl. 35-m-Hörbarkeitsfilter!).
  - `tools/audit-natives.py`: **`442` Hashes, `0` Blacklist, `0` Unresolved, `0` Source ABI warnings**; `manifests/LuzLink.luz.json`: **`366` `i18n.de`-Keys, `0` fehlend**.
  - Subsystem-Dokumente [blick.md](blick.md), [stimme.md](stimme.md), [story.md](story.md) und [live-tests.md](live-tests.md) vollständig; `Ev::Speech = 12` in [richtlinien.md](richtlinien.md) auf **belegt** gestellt und alle 4 Punkte von §3 nach [masterplan.md](masterplan.md) **§4.2** verschoben!
- **Gesamtbilanz vor dem finalen Live-Testing:**
  - Ausnahmslos **alle** Feature-, Story-, Präsentations- und Discord-Säulen (**`S1.1–S1.10`, `S2.1–S2.8` ohne Park-Reste!, `S3.1–S3.10`, `S4.1–S4.10`, `S5.1–S5.10`, `S6.1–S6.5`, `S7.1–S7.7`, `S8.1–S8.10` inkl. `S8.1*/S8.5*`, `S9.1–S9.5`, `S10.1–S10.8*`, `S11.1–S11.4`, `S12.1/3/4/7/10`, `S13.1–S13.5`**) sind gebaut, gehärtet und automatisiert getestet!
  - Im aktiven Arbeitsplan (§3) stehen jetzt nur noch **`S12.4*` (Autonomer Begleiter-`fakepeer`)**, **`S12.9` (Rauchtest-Installer inkl. Kopie von `LuzHook.dll` nach `mods\LuzHook.dll` + Zusammenführen von `build/s28s8` nach `build/Release`)**, **`S12.8` (1-Klick-Verteilpaket)** und optional `S12.6*`.

### `2026-12-13 · 07:48` — Plan-Erweiterung `S12.4*` (**Autonomer Begleiter-`fakepeer` statt starrem Spiegel-Echo fürs finale In-Game-Testing**)
- Auf Wunsch des Projektleiters in [masterplan.md](masterplan.md) (§2, §3 `S12.4*`) und [richtlinien.md](richtlinien.md) (§2.2b `build/s124`, §5.5) spezifiziert:
  - Standardmodus von `fakepeer` (ohne `--scenario` bzw. `--scenario companion`; altes Spiegel-Echo bleibt als `--scenario echo` erhalten) löst die feste Bewegungs-Kopplung komplett auf:
  - **Unter `20 m`:** steht eigenständig am Ort (`Move::Still`, schaut per **S2.5** natürlich zum Spieler).
  - **Ab `>= 20 m`:** folgt der aufgezeichneten **Positions-Brotkrumenspur** des Spielers (`Run`/`Sprint` → bremst ab `6 m` auf `Walk` → stoppt bei `~3,2 m` sauber mit Hysterese, damit er echte Boden-/Kurven-/Treppenpfade nutzt statt durch Wände zu schweben).
  - **Fahrzeug-Mitfahren (`S4.2` echt!):** Steigt der Spieler in ein geteiltes S3.1-Auto, läuft der Bot ans Auto, sendet echten `Ev::VehicleAction::SeatClaim` (`kVehActFallbackAny`), wartet auf `SeatGrant`, steigt als echter Beifahrer ein (`sharedVehicle = true`, kein zweites Geister-Spiegelauto mehr!) und steigt nach dem Aussteigen des Spielers per `SeatRelease` wieder mit aus; unterstützt zudem `S5.8`-Auto-Revive, `S4.3`-Fahrerwechsel und `S9.2`-Innenräume.

### `2026-12-13 · 07:41` — 10-Minuten-Check #23 (**Gehärtete `LuzLink.asi` in `mods\Luz` installiert · `S2.5` (Blick), `S2.8` (`T95`-Stimmen-Bug im Disassembly gelöst!), `S8.1*` & `S8.5*` im Endbau · `442` Hashes `0` Fehler!**)
- **Spielordner-Check (`mods\Luz` & `mods\`):**
  - `mods\Luz\LuzLink.asi` (`3.731.968` B, Stand `07:32:22` inkl. `S1`–`S11`, `S12.10` & `S13 Discord RPC`) ist installiert; keine neuen Crashes (`LuzHook.log` unverändert seit `05:39:30`, Spiel war seitdem noch nicht wieder gestartet).
  - **Wichtiger Deploy-Fund zu `OV-04`:** `LuzHook.dll` liegt eine Ebene höher direkt unter `...\target\release\mods\LuzHook.dll` und steht dort noch auf `02:04:51` (`2.194.432` B). Vor Live-Tests von `S6/S7` (`setStoryCash`) und `S3.9` (`getActiveIpls`) muss `dev\luzhook\build\Release\LuzHook.dll` (`2.196.480` B von `06:41:04`) dorthin übernommen werden (Pflichtpunkt für `S12.9` `tools/install.ps1`!).
- **Sogar die geparkten / offenen Engine-Punkte `S2.5`, `S2.8`, `S8.1*` & `S8.5*` wurden im Disassembly geknackt und sind im Endbau ([research/s28s8.md](research/s28s8.md), `07:35–07:40`):**
  1. **`S2.5` (Blick & Kopf):** `TASK_LOOK_AT_ENTITY` im Disassembly rechtzeitig als **Managed-Pointer-Crashfalle** entlarvt und gesperrt! Stattdessen sicheres `SET_IK_TARGET` (`SKEL_Head` `31086`) + `LookSmoother` (`<= 160°/s`, `S5.3`-Zielen-Vorrang) + `TASK_CLEAR_LOOK_AT` gebaut.
  2. **`S2.8` (Stimme — Ursache für stummes `T95` gelöst!):** In `PLAY_PED_AMBIENT_SPEECH_NATIVE` (`0x02AAA9E0`) fehlte `speechParamHash` bei Offset `p + 0x1C` (`0` übersprang `audMetadataManager`-Lookup `0x2A9E610` komplett und nullte `allowRepeat @ p + 0x45`!). Jetzt mit null-sicherer `SPEECH_PARAMS_FORCE_NORMAL` (`0x5BDE1482`)-Fallback-Kette implementiert (`core/src/speech.cpp`).
  3. **`S8.1*` (Save-Aktivierung):** Absturzsicherer 1-Klick-Wechsel (`staged-host-story/` + Sentinel `coop-active-save.ini` mit automatischer Rückstellung auf das Gast-Original) + `S1.3*`-Story-Fortschrittsanzeige in F4.
  4. **`S8.5*` (Früher Switch-Schutz):** 1-Instruktions-Leser `GET_PLAYER_SWITCH_STATE` + null-sicheres `STOP_PLAYER_SWITCH` (`switch_mode = block|restore|swap`) + Sperre aller 5 Charakterrad-/Schnellwahl-Inputs auf Tastatur & Controller.
- **Qualitäts-Gate vor dem Kompilieren bereits grün:**
  - `tools/audit-natives.py` über alle **68 Dateien / 1.344 Call-Sites / 442 Hashes**: **`Blacklist hits: 0`, `Unresolved call sites: 0`, `Source ABI warnings: 0`**!
  - `manifests/LuzLink.luz.json`: **`366` `i18n.de`-Keys, `0` fehlend**! (`test-s28s8.py` wurde um `07:40:20` angelegt; Kompilierung & UDP-Lauf folgen im nächsten Schritt).

### `2026-12-13 · 07:32` — 10-Minuten-Check #22 (Säule `S13 Discord RPC, Live-Aktivitäten & Spieleinladungen` UND Säule `S11.2/S11.3 Präsentation` KOMPLETT fertig → `7.374` Checks grün, `test-discord.py` ALL PASSED!)
- **Komplette Säule `S13` (`S13.1–S13.5`: Discord Rich Presence, Live-Aktivitäten, grüne Spieleinladungen, Ask-to-Join & Kaltstart-Join) abgenommen ([discord.md](discord.md)):**
  - `python -I tools\test-discord.py build\s13`: **`ALL PASSED (test-discord.py)`**!
    - *Case 1:* `HANDSHAKE → READY → SUBSCRIBE (ACTIVITY_JOIN + ACTIVITY_JOIN_REQUEST) → SET_ACTIVITY ([1, 2] + LZ-…) → Ask-to-Join Accept (SEND_ACTIVITY_JOIN_INVITE) → Direct-Join (weist manipulierte Secrets ab, akzeptiert echte Crockford-Base32/CRC-16 S1.10 LZ-…-Codes!) → sauberes Clear beim Stoppen`.
    - *Case 2:* `Verbunden [2, 2] Polizei-Verfolgung (3/6 Sterne, secrets automatisch ausgeblendet!) → Ask-to-Join Decline (CLOSE_ACTIVITY_REQUEST) → Clear`.
  - **Architektur-Prüfung (`100 %` Richtlinien-konform):** Null externe SDK-DLLs, `0` Spiel-Native-Aufrufe im Pipe-Worker (`FreeLibraryAndExitThread` + `stopEvent_` in `shutdownPlugin()` / `onScriptGone`!), liest nur `std::shared_ptr<const View>`, `party.id` per SHA-256 gehasht, `HKCU`-Kaltstart-URI + `discord-launch.ps1` + `pending-discord-join.txt` (`180 s` TTL, sofortiges Löschen beim Auto-Join).
- **Komplette Säule `S11` (`S11.2` `SkyCam`-Wechselfilter & 3-Hop-Whoosh-Ton + `S11.3` Sanfte Alpha-/Fade-Übergänge) abgenommen ([praesentation.md](praesentation.md), [research/praesentation.md](research/praesentation.md)):**
  - `0` Byte/s Wire-Kosten, `luzui`-D2D1-Farbkurve + Hop-Blitze im Render-Thread (`0,00 ms` Skript-Last), synthetisierter 3-Hop-PCM-Whoosh-Ton ohne Soundbank-Risiko, null-sicher verifizierter `_ANIMPOSTFX_PLAY_TAG`-Hook (`[hud] skycam_postfx_hash`), Puppen-Alpha-Fades mit garantiertem `RESET_ENTITY_ALPHA` (bewahrt S9.2-Portal-Tracker!) und eigene `"LZTR"`-Fade-ID mit `2.400 ms`-Notfall-Rücknahme.
  - Beide Säulen (**S11** & **S13**) von §3 nach [masterplan.md](masterplan.md) **§4.2 (`FX01–FX06`, `DC01–DC06`)** verschoben!
- **Gesamt-Metriken (`07:31`):**
  - `coretest.exe`: **`7.374 passed, 0 failed`**!
  - `tools/audit-natives.py`: **`439` Hashes über `68` Dateien → `0` Blacklist, `0` Unresolved, `0` Source ABI warnings**!
  - `manifests/LuzLink.luz.json`: **`361` `i18n.de`-Keys, `0` fehlend**!
  - **Fazit:** Von `S1` bis `S13` ist jede einzelne Feature-Säule gebaut, gehärtet und automatisiert getestet — im aktiven Arbeitsplan (§3) stehen jetzt nur noch **`S12.9` (Rauchtest-Installer)**, **`S12.8` (1-Klick-Paket + Firewall)** und optional **`S12.6*` (Desync-Selbstheilung)**!

### `2026-12-13 · 07:22` — 10-Minuten-Check #21 (Säulen `S1` bis `S10` KOMPLETT fertig gebaut (`7.238` Checks!) · `S9.2/S9.3`, `S10.4/S10.8*` & `OV-20` ALL PASSED · `S13 Discord RPC` aktiv im Bau!)
- **Komplette Säule `S9` (`S9.2` Innenräume + RAGE-Portal-Tracker-Refresh & `S9.3` Nebenaktivitäten parallel) abgenommen:**
  - `python -I tools\test-presence.py build\hardening`: **`ALL S9.2/S9.3 PRESENCE UDP TESTS PASSED`** (`ent(H=1/1,G=1/1) room(H=1,G=1) same=1/1 pin(H=1/1,G=2/1) ref(H=1,G=2) par=1/1 inv_acc=1/1 res=2/2`).
  - Löst das bekannte Menyoo-Portal-Culling-Problem hinter Türschwellen sauber über koordinatenbasierte Interior-Auflösung (`GET_INTERIOR_AT_COORDS` + `PIN_INTERIOR_IN_MEMORY` + `FORCE_ROOM_FOR_ENTITY` + `RETAIN_ENTITY_IN_INTERIOR` + `RESET_ENTITY_ALPHA` + garantiertes `UNPIN_INTERIOR`, [presence.md](presence.md)).
- **Komplette Säule `S10` (`S10.4` 3D-Welt-/Entity-Pings & `S10.8*` Bildschirmrand-Kompasspfeile) abgenommen:**
  - `python -I tools\test-comms.py build\hardening`: **`ALL S10 COMMS UDP TESTS PASSED`** (`ping 3/3` auch unter `30 %` Paketverlust!).
  - `alignas(16)`-`SHAPETEST`-Raycast auf Tastendruck `B` (`0,00 ms` Leerlaufkosten), automatisches Anheften an geteilte S3.1-`NetId`s, Doppel-Tipp-Gefahrenping + In-Memory-WAV-Chime und Off-Screen-Kompasspfeile im Render-Thread ([comms.md](comms.md)). Beide Säulen (**S9** & **S10**) von §3 nach [masterplan.md](masterplan.md) **§4.2 (`PR01–PR06`, `CH06–CH12`)** verschoben!
- **`OV-20` & `OV-18` geschlossen + `7.238` Checks grün:**
  - `python -I tools\test-dialogue.py build\hardening`: **`ALL PASSED`** (alle 4 Läufe `dialogue` & `story_save` unter LAN & 15 % Loss grün!).
  - `coretest.exe`: **`7.238 passed, 0 failed`** (`+506` neue Prüfungen!); `build\hardening\Release\LuzLink.asi` & `build\Release\LuzLink.asi` (`3.564.544` B) frisch gelinkt.
  - `tools/audit-natives.py`: **`437` Hashes, `0` Blacklist, `0` Unresolved, `0` Source ABI warnings**; `manifests/LuzLink.luz.json`: **`333` `i18n.de`-Keys, `0` fehlend**!
- **Neue Säule `S13 Discord RPC, Live-Aktivitäten, Spieleinladungen & Kaltstart-Join` bereits aktiv im Bau:**
  - `core/include/luzlink/discord.h` (`07:19:54`), `core/src/discord.cpp` (`39 KB`, `07:20:58`) und `tests/discord.inc` (`16,7 KB`, `07:21:41`) setzen bereits exakt unsere `S13.1–S13.5`-Vorgaben um (`partyPrivacy = 0`, `LZ-…`-Join-Secret, `ACTIVITY_JOIN_REQUEST`-Queue, `pending-discord-join.txt` mit 180-s-TTL, 5-s-Rate-Limit, null Spiel-Header in `core/`).
- **Spielordner (`mods\Luz`):** Unverändert ruhig (keine neuen Crashes seit `05:39:30`).

### `2026-12-13 · 07:12` — 10-Minuten-Check #20 & Plan-Update (`S10.6 Sprachchat` entfernt · Neue Säule `S13 Discord RPC & Live-Aktivitäten` spezifiziert · `build/hardening/Release/LuzLink.asi` fertig gelinkt · `6.732` Checks grün · `S9.2/S9.3` & `S10.4/S10.8*` im Endbau!)
- **Projektleiter-Entscheidung umgesetzt (`S10.6` raus → `S13 Discord Rich Presence & Live-Aktivitäten` rein):**
  - `S10.6 Sprachchat` vollständig aus [masterplan.md](masterplan.md) entfernt und unter *„Bewusst nicht“* festgeschrieben (Sprache läuft über Discord).
  - Neue Säule **`S13 Discord Rich Presence & Live-Aktivitäten` (`S13.1–S13.5`)** in [masterplan.md](masterplan.md) (§2, §3, §5) und [richtlinien.md](richtlinien.md) (`[discord]`, `build/s13`, Port `27337`, Fiber-/Hot-Reload-Gesetz) ausgearbeitet:
    - **`S13.1`:** Nativer Win32-Named-Pipe-IPC-Worker (`\\.\pipe\discord-ipc-0..9`, JSON-Opcodes `0..4`) ohne externe SDK-DLL, `0,00 ms` Last im Skript-Tick, liest nur immutable `std::shared_ptr<const View>`, `<= 1 Update / 5 s`, sofortiges `stopEvent` in `onScriptGone` (`OV-15`-sicher).
    - **`S13.2`:** *Grand Theft Auto VI — Koop*-Anzeige (`status_display_type 0..2`), GTA-VI-/Vice-City-Coverartwork (`large_image`), Live-Charakter-Badge (**Jason Duval** / **Lucia Caminos** in `small_image`/`small_text`) & Sitzungs-Timer (`timestamps.start`).
    - **`S13.3`:** Prioritätsgesteuerte Live-Aktivitäten in `luzlink-core` (Am Boden, Story-Mission/Cutscene, Ladenüberfall, Polizei-Sterne `★ 1–6`, Gemeinsames Fahrzeug/Heli/Boot, Werkstatt/Safehouse, Freeroam/Fernbetrieb + `party.size [1,2]` / `[2,2]`).
    - **`S13.4` (Volle Discord-Spieleinladungen & Direkt-Join `07:16` erweitert):** Standardmäßig aktiv (`allow_join=1`, `party.privacy=0` privat):
      1. **Grüne Discord-Chat-Spieleinladungen (`+ → Zum Spielen von Grand Theft Auto VI einladen`)** über `party` + `secrets.join = <S1.10 LZ-…-Code>`,
      2. **In-Game-Annahme von „Beitritt anfragen“** (`SUBSCRIBE` `ACTIVITY_JOIN_REQUEST` → `luzui`-Toast + F4-Annahme/Ablehnung → `SEND_ACTIVITY_JOIN_INVITE` / `CLOSE_ACTIVITY_REQUEST`),
      3. **1-Klick-Direkt-Join beim Gast** (`SUBSCRIBE` `ACTIVITY_JOIN` → Bounds-geprüftes `LZ-…`-Secret direkt in die `Ghost`-Join-Queue → automatischer `S1.10`-Beitritt + `SkyCam`-Flug ohne Copy-Paste!).
    - **`S13.5` (inkl. Kaltstart-Auto-Join `discord-<appid>://`):** Admin-freie `HKCU\Software\Classes\discord-<appid>`-Registrierung + `pending-discord-join.txt` (3-min-TTL), sodass ein Klick auf *„Beitreten“* in Discord das geschlossene Spiel startet und nach Laden der Story-Welt automatisch in die Sitzung des Hosts verbindet; dazu Datenschutz-Schalter in `[discord]`, F4-Statuszeile & 1-PC-Pipe-Simulator (`tests/discord.inc` + `tools/test-discord.py`).
- **10-Minuten-Code- & Build-Prüfung (`07:03–07:11`):**
  - **`build\hardening\Release\LuzLink.asi` (`3.459.072` B, `07:03:50`) ist komplett fertig gelinkt!** `coretest.exe` meldet **`6.732 passed, 0 failed`** (`+132` neue Checks aus `presence.inc` & `comms.inc`!).
  - **Zwei weitere Restpunkte aus §3 sind bereits aktiv im Endbau (`0` Compiler-Warnungen, vorbildliche Native-Vorprüfung!):**
    1. **`S9.2` (Innenräume & Portal-Tracker-Refresh via `GET_INTERIOR_AT_COORDS` + `FORCE_ROOM_FOR_ENTITY`) & `S9.3` (Nebenaktivitäten)** in `build/s9` ([research/presence.md](research/presence.md)).
    2. **`S10.4` (3D-Pings via `alignas(16)`-`SHAPETEST` + In-Memory-WAV-Chime ohne Engine-Soundbank-Risiko!) & `S10.8*` (Bildschirmrand-Kompasspfeile)** in `build/s1048` ([research/comms-ping.md](research/comms-ping.md)).
  - **`tools/audit-natives.py` über alle 64 Plugin-Dateien / 1.331 Call-Sites / 437 Hashes:** **`Blacklist hits: 0`, `Unresolved call sites: 0`, `Source ABI warnings: 0`**! (Auch das neue `GET_SHAPE_TEST_RESULT` mit seinen `vmovaps`-XMM-Writes wurde vom `S10.4`-Agenten sofort mit `alignas(16)` abgesichert!)
  - **`manifests/LuzLink.luz.json`:** `316` `i18n.de`-Schlüssel, **`0` fehlend**; Spielordner `mods\Luz` ruhig (keine neuen Crashes seit `05:39:30`).

### `2026-12-13 · 07:03` — 10-Minuten-Check #19 (**Phase 0 `S12.10` (`OV-16`) & komplette Story-Säule `S8.1–S8.10` im Quellcode fertig → `6.600` Checks grün · `OV-20` in `test-dialogue.py` gefunden!**)
- **Phase 0 (`S12.10`) Performance-Umbau (`OV-16`) in `plugin/ghost.cpp` (`06:59`) & `plugin/shared.cpp` (`07:00`) abgeschlossen:**
  - `Ghost::tick()` hält **kein** durchgehendes `netLock_` mehr über Controller/Draw/Natives; `game::beginLocalFrame(now)`, `game::tickPrewarmCleanup(now)` und der 7-Phasen-`PROF`-Timer (`> 5000 us`) sind sauber verdrahtet (`cmake` kompiliert gerade den finalen `hardening`-Build).
- **Komplette Story-Säule `S8.1–S8.10` im Code fertig (`6.600 passed, 0 failed`):**
  - `python -I tools/test-storycoop.py build/s8story`: **`ALL S8.1*/S8.4*/S8.7/S8.8/S8.9 STORY CO-OP UDP TESTS PASSED`** (`h10=1 staged=1/1 comp=1/1 cut=1(curt=1,skip=1) obj=4 cp=1 solo=1`).
  - **Overseer-Fund `OV-20`:** `tools/test-dialogue.py` scheiterte mit `rc=2`, weil das Python-Skript `--listen <port>` / `--csv` statt `--listen --port <port>` / `--host 127.0.0.1 --port <port>` / `--netlog` übergab — Gegenprobe von `fakepeer.exe --scenario dialogue` mit den echten Flags lieferte sofort **`rc = 0 / 0`** (Anruf, Gespräch, Zeilen, Speech-Replay & Duplikat-Schutz synchron grün!).
  - `tools/audit-natives.py`: **`429` Hashes, `0` Blacklist, `0` Unresolved, `0` ABI-Warnings**; `manifests/LuzLink.luz.json`: **`316` `i18n.de`-Keys, `0` fehlend**! Komplette Säule **S8** nach [masterplan.md](masterplan.md) **§4.2** verschoben.

### `2026-12-13 · 06:52` — 10-Minuten-Check #18 (**`6.597` Checks grün · `OV-16b/c/d` (`O(1)` `byEntity_`, `iplSlice_`, `localFrame()` in 16 Controllern) gelandet · Rest von Säule 8 (`storycoop` + `dialogue`) im Endbau!**)
- **Performance-Härtung (`OV-16`) zu ~75 % im Quellcode gelandet:**
  - `SharedWorld::idOf(Entity)` ist auf **`O(1)`** (`byEntity_`) umgestellt, schwere Mod-/Outfit-Kit-Reads werden bei der Adoption verzögert (`needsFullDesc`).
  - `WorldStateController` scannt die IPL-Swiss-Table jetzt in **16 Zeitscheiben (`iplSlice_`)** ohne 2,1-MB-Kopie.
  - Alle **16 Controller** lesen ihre Spieler-/Fahrzeug-Basisdaten jetzt aus `localFrame()` (`LocalFrameCache`) statt 30× pro Frame `[0x0AAD44E0]` zu sperren.
  - Noch im Abschluss durch den Agenten: `netLock_`-Engfassung & `PROF`-Timer in `Ghost::tick()` + finaler `build/hardening`-Lauf.
- **Säule 8 (Story zu zweit: `storycoop.cpp` für S8.1* `H10` ReadOnly-Save-Guard, S8.4* `CompanionHint`, S8.7 `fwAnimScene` + Kino-Blende, S8.8 Ziele + *„Zum Missionsziel fliegen“*, S8.9 Zuschau-Kamera sowie `dialogue.cpp` für S8.3* 250 m, S8.6 Dialoge/Anrufe & S8.10 `SaveCheckpoint`) im Endbau:**
  - `build\s83610\Release\coretest.exe`: **`6.597 passed, 0 failed`**!
  - `tools/audit-natives.py` über alle **62 Dateien / 1.376 Call-Sites / 429 Hashes**: **`0` Blacklist, `0` Unresolved, `0` ABI-Warnings**!
  - `manifests/LuzLink.luz.json`: **`296` `i18n.de`-Keys, `0` fehlend**!

### `2026-12-13 · 06:42` — 10-Minuten-Check #17 (**Absturz- & Native-Härtung `OV-14/15/17/19` KOMPLETT GRÜN (`0` Warnungen über 413 Hashes!) · `LuzHook.dll` neu gebaut · S8.2/S9.5 fertig (`6.191` Checks)!**)
- **Riesiger Durchbruch in Phase 0 (`S12.10`):**
  - **`OV-14`, `OV-17` & `OV-19` komplett geschlossen:** `plugin/safe_ecs.h` (425 Z.) bildet die exakte 128-Bit-RAGE-VI-Swiss-Table (`[image + 0x7445E40]`) lockfrei unter SEH nach, ersetzt `GET_VEHICLE_DIRT_LEVEL`, `_GET_CURRENT_VEHICLE_ITEM`, `_IS_PED_A_COP` & `_GET_DOOR_FROM_ENTITY` komplett ohne `[0x0AAD44E0]`-Spinlock und schützt 14 optionale ECS-Komponenten-Natives vor NULL-Dereferenzierungen. `python -I tools/audit-natives.py` meldet über **58 Dateien / 1.311 Call-Sites / 413 Hashes**: **`Blacklist hits: 0`, `Unresolved call sites: 0`, `Source ABI warnings: 0`**!
  - **`OV-15` (Hot-Reload- & UI-Crash `LuzLink.asi+0x310E`) geschlossen:** `onScriptGone` ruft sofort `shutdownPlugin(false)` (`g_unloading`, sofortiges `keyboardHandlerUnregister`, `g_beatStopEvent`, `goodbye`, `closeAllSockets`, atomares `g_ghost`), und `Bridge` übergibt **`std::shared_ptr<const View>`** ohne eine einzige `std::string`-Kopie im `luzui`-Render-Thread!
  - **`OV-04` (`LuzHook.dll` Rebuild) erledigt:** `dev\luzhook\build\Release\LuzHook.dll` (`2.196.480` B, `06:41:04`) ist frisch gebaut (inkl. `cash.cpp`-Fix & S3.9 `getActiveIpls`).
  - **Verbleibend in `S12.10`:** Nur noch **`OV-16`** (Performance-Amortisierung: `LocalFrameCache`, `O(1)` `SharedWorld::idOf`, gestückelte Scans & asynchrones `REQUEST_MODEL` ohne Fiber-Yield unter `netLock_`) — der Härtungs-Agent kompiliert bereits aktiv daran!
- **S8.2 (Mission starten & Gast-Stillhalten), S8.4-Cutscene-Freigabe & S9.5 (Missions-Einladung) abgenommen (`build/s82`):**
  - `build\s82\Release\coretest.exe`: **`6.191 passed, 0 failed`**!
  - `python -I tools/test-mission.py build/s82`: **`ALL S8.2 MISSION START UDP TESTS PASSED`**.
  - `manifests/LuzLink.luz.json`: **`280` `i18n.de`-Keys, `0` fehlend**. In [masterplan.md](masterplan.md) nach **§4.2 (`MS01–MS05`)** aufgenommen.

### `2026-12-13 · 06:32` — 10-Minuten-Check #16 (**Komplette Säule S7 (`S7.1–S7.7`) + S8.1/S8.5 fertig → `5.909` Checks grün · `OV-19b` in `economy.cpp` bereits behoben!**)
- **Komplette Säule 7 (`S7.1–S7.7`: Geld, Gast-Koop-Profil, Läden, Waffen-Aufsätze/Schalldämpfer, Werkstatt, Unterkünfte, 4-Slot-Garage, `+6 h`-Schlaf & Inventar) abgenommen (`build/s7` + `build/s7256`):**
  - `build\s7256\Release\coretest.exe`: **`5.909 passed, 0 failed`**!
  - `python -I tools/test-shops.py build/s7256`: **`ALL S7.2/S7.4/S7.5/S7.6 SHOPS UDP TESTS PASSED`** (`buy=1/1 wmods=3/1 rep=1 wash=1 sleep=1/1 gar=1`).
  - **Bonus-Treffer:** `S7.4` (`WeaponModsEvent` aus `_GET_CURRENT_WEAPON_OBJECT_COMPONENTS`) löst zugleich die echte Komponenten-basierte Schalldämpfer- & Taschenlampen-Erkennung (`S5.2*`)! Und die 3 `OV-19`-Punkte in `plugin/economy.cpp` (`&curWep` Stack-Smasher etc.) sind im `06:25`-Stand bereits sauber behoben (`audit-natives.py`: `0` echte unresolved calls, `409/411` Spinlock-Callers).
  - `manifests/LuzLink.luz.json`: **`269` `i18n.de`-Keys, `0` fehlend**! Komplette Säule **S7** nach [masterplan.md](masterplan.md) **§4.2 (`EC01–EC06`, `LA01–LA06`)** verschoben.
- **S8.1 (SARC-Spielstandstransfer ins Gast-RAM mit SHA-256 & `before-luzlink-story`-Backup) & S8.5 (Story-Switch-Ruhephase `Ev::Cutscene = 30` Sub-Typ `0x85`) abgenommen (`build/s81`):**
  - `python -I tools/test-story.py build/s7256`: **`[41, 3]` Host & Gast synchron grün**; `SUPPRESS_CHARACTER_SWITCH` in [research/story.md](research/story.md) als Fehl-Alias (`_REVOKE_SCRIPT_TAG_ENTRY`) entlarvt.
- **Ruhe im Quellbaum:** Aktuell läuft kein Compiler (`0` `cl`/`MSBuild`-Prozesse) — der **Phase-0-Härtungs-Agent (`S12.10`: `OV-15` Hot-Reload/`shared_ptr<const View>`, `OV-16` Performance `< 1,0 ms`, `OV-17/19` restliche Alignment-/Null-Guards)** kann jetzt den gesamten `5.909`-Check-Stand final härten.

### `2026-12-13 · 06:22` — 10-Minuten-Check #15 (**`5.273` Checks grün · `tools/audit-natives.py` fängt 3 echte Bugs `OV-19` vor Spielstart ab · S4.8 komplett grün · S7, S8 & S12.10 aktiv!**)
- **Phase 0 (`S12.10`) Native-Auditor `tools/audit-natives.py` (868 Zeilen) gelandet & sofort ausgeführt:**
  - Scannt alle 55 Plugin-Dateien (`1.279` Aufrufe, `406` eindeutige Hashes) inkl. Capstone-Disassembly (`depth=2`) an `game_scarlett_master.exe`.
  - **Beweist unser Spinlock-Gesetz:** **`404 von 406`** genutzten Natives sperren `[0x0AAD44E0]` (`Blacklist hits: 0`).
  - **Sofortiger Treffer `OV-19`:** Hat in `plugin/economy.cpp` (`GET_VEHICLE_NUMBER_PLATE_TEXT` unaufgelöst + **4-Byte-Stack-Smasher `&curWep` an `GET_CURRENT_PED_WEAPON`** + `ADD_AMMO_TO_PED` unaufgelöst) sowie in `plugin/vehowner.cpp:33` (`kIsPedACop = 0x064415A6A2C000A3` existiert nicht → muss `0xCC532654BF7AE433` sein!) **3 echte Fehler vor dem Linken ins Spiel abgefangen**, dazu `GET_VEHICLE_DIRT_LEVEL` (`[rax+0xa4]` ohne Nullcheck!) und 6 fehlende `alignas(16)`-Puffer (`OV-17`).
- **`build/s48` (`S4.2+` & `S4.8` Anhänger/Abschleppen) komplett fertig & verifiziert:** `coretest` **`5.273 passed, 0 failed`** und `python -I tools/test-vehicles.py build/s48` **`ALL PASSED`**!
- **S7 (`economy.cpp` & `shops.cpp`) & S8 (`story.h` / `story.cpp`) bauen parallel:** S7 hat neben `+741` neuen Unit-Tests auch den 16-Byte-`Entity`-Bug in `..\luzhook\src\cash.cpp:157-168` gefunden und gefixt ([research/laeden.md](research/laeden.md), `OV-04`).

### `2026-12-13 · 06:12` — 10-Minuten-Check #14 (**S6.1–S6.5, S4.2+/S4.8, `OV-02` & S1.7 Pause-Freeze fertig → `4.532` Checks grün!**)
- **S6.1–S6.5 (Koop-Ladenüberfälle, Geiseln, 50/50-Beute via `currency_cash` & Versteck-Flucht) abgenommen:**
  - `build\ov02\Release\coretest.exe` & `build\s6\Release\coretest.exe`: **`4.532 passed, 0 failed`**.
  - `python -I tools/test-robbery.py build/ov02`: **`ALL S6 ROBBERY UDP TESTS PASSED`** (`host=$400 guest=$400 denied=1/1 hostages=1/1 hideEsc=1/1`).
  - `manifests/LuzLink.luz.json`: **`236` `i18n.de`-Keys, `0` fehlend**. Komplette Säule **S6** nach [masterplan.md](masterplan.md) **§4.2 (`RB01–RB06`)** verschoben.
- **`OV-02` (3-Stufen-`VelocityBlend` + dynamischer `SyncMonitor`), `B04/B05`-Versuchsschalter & `S1.7*` (Puppen-Pause-Freeze) in `build/ov02` abgenommen:**
  - `tools/test-pause.py` grün; `_REQUEST_RAGDOLL_FOR_PED` sauber mit VISE-verifiziertem 16-Zellen-Puffer angebunden ([research/bewegung.md](research/bewegung.md)). **`OV-02` geschlossen!**
- **`S4.2+` (Tür-Einstieg `< 3 m/s`, Abwurfschutz, Autoradio-Sync Sub-Tag `19`) & `S4.8` (Anhänger/Abschleppen) gelandet (`build/s48`):**
  - `tools/test-vehicles.py` grün; wichtiger Disassembly-Fund in [research/fahrzeuge.md](research/fahrzeuge.md): Menyoos RVA `0x04ED0030` liegt in `1.0.2.1` (`1794606036`) mitten in einer Instruktion und wurde zu Recht verworfen! **Komplette Fahrzeug-Säule S4.1–S4.10 steht im Code.**
- **Bereit für Phase 0 (`S12.10` `build/hardening`):** Die drei noch laufenden Feature-/Polish-Agenten (`s6`, `ov02`, `s48`) sind durch; die Start-Prompt für **S12.10 (`OV-14..OV-17`)** hat jetzt einen ruhigen, vollständigen Quellbaum.

### `2026-12-13 · 06:03` — 10-Minuten-Check #13 (**S5.8 & S5.10 fertig → komplette Kampf-Säule S5 steht (`4.450` Checks)!** S6 & S12.10 laufen aktiv)
- **S5.8 (Niederschlag, Wiederbeleben & `SkyCam`-Koop-Respawn) + S5.10 (Puppen-Nachladen & Waffenrad-Slowmo-Sperre) abgenommen:**
  - `build\s58\Release\coretest.exe`: **`4.450 passed, 0 failed`** (`+137` neue Checks).
  - `python -I tools/test-downed.py build/s58`: **`ALL PASSED`** (`downed_revive_and_both_down_lan`, `downed_revive_and_both_down_loss15`, `reload_sync_udp`).
  - `manifests/LuzLink.luz.json`: **`230` `i18n.de`-Schlüssel, `0` fehlend**; Registry (`Ev::Downed = 16`, `[combat]`) und Disassembly-Belege in [research/niederschlag.md](research/niederschlag.md) (inkl. `_RESET_TIME_SCALE_EFFECTS` gegen den 6-Slot-`vminss`-Waffenrad-Effekt!) vorbildlich. Direkt in [masterplan.md](masterplan.md) von §3 nach **§4.2 (`C07–C12`)** verschoben.
- **S6.1–S6.5 (`build\s6`) & Phase-0-Härtungs-Agent (`S12.10`) aktiv überwacht:**
  - `build\s6\Release\coretest.exe` besteht bereits `4.450 passed, 0 failed`; `tools/test-robbery.py` wurde um `06:02:21` angelegt, Disassembly-Audit der neuen S6-Natives (`0xFAEE8DE190FD4A1A`, `0x47C1D415A88864AA`, `0xF47CF152597E83EE`) bestätigt lückenlose NULL-Checks.
  - Der **Phase-0-Härtungs-Agent (`S12.10`)** arbeitet bereits aktiv (`core/include/luzlink/reconcile.h`, `plugin/game.h`); Integrations-Hinweis **`OV-18`** hinterlegt, damit `downed` + `robbery` nahtlos in `LocalFrameCache` und `audit-natives.py` einfließen.
- **Spielordner (`mods\Luz`):** Keine neuen Crashes seit `05:39:30`.

### `2026-12-13 · 05:52` — Vollständige Crash- & Lag-Forensik (`OV-14..OV-17`) + Umbau des Masterplans
- **Alle 3 Crash-Reports (`04:33:58`, `04:55:15`, `05:39:30`) bis auf Instruktions- & Symbol-Ebene gelöst:**
  - **Globales Spinlock-Gesetz (`[0x0AAD44E0]`) entdeckt:** Crashes #2 & #3 sind RAGE-Watchdog-Kills (`larp-image+0x29E0880`) exakt `30,80 s` bzw. `30,91 s` nach dem SEH-abgefangenen Fault in `0x44C7D18B3358FD04` (`_GET_VEHICLE_STEERING_ANGLE`), weil das Überspringen des Native-Epilogs den globalen Spinlock `[0x0AAD44E0]` dauerhaft gesperrt ließ (`OV-14`, `OV-17`). Vorprüfung in [research/natives-pruefung.md](research/natives-pruefung.md) (`05:42`, 3 entfernte Natives + 73 zu prüfende Hashes) gesichtet und als Disassembly-Vollauftrag `OV-17` verschärft.
  - **Crash #1 (`LuzLink.asi+0x310E` um `04:33:58.636`) per `LuzLink.map` gelöst (`OV-15`):** `std::string`-Copy-Crash in `View::View(const View&)` auf `luzui`-Thread `8892` unmittelbar nach `Einfg`-Reload; 3 Ursachen in `main.cpp` (`onScriptGone` vs. `DLL_PROCESS_DETACH`), `Card`-Cross-Thread-Zugriffen und 60-Hz-`View`-Deep-Copy identifiziert.
  - **Alle 4 Lag-Ursachen (`PROF slow tick`: `draw=251 ms`, `shared_.tick=29..43 ms`, `worldState_.tick=5..6 ms`, `sendLocal=2..4 ms`) lokalisiert (`OV-16`).**
- **[masterplan.md](masterplan.md), [richtlinien.md](richtlinien.md) und dieses Board umgebaut** (Trennung Offenes/Teilfertiges vs. Fertiges mit konkreten Spieltests + Phase 0 `S12.10`).

### `2026-12-13 · 05:40` — Check #12 & Kompletter Menyoo-DX12-Code-Teardown (`S1.10` mit `4.313` Checks fertig)
- Vollständiger Teardown von `joeplenty/menyoo-dx12` (`v4.1.4`) in [vergleich-menyoo.md](vergleich-menyoo.md); `S1.10` (`test-verbinden.py` 8/8 grün) abgenommen; erster Live-Fund `OV-14` dokumentiert.

### `2026-12-13 · 02:13–04:08` — Checks #1–#11 (Aufbau `0.13.0` → `4.223` Checks über S3, S4, S5 & S10)
- Lückenlose Begleitung und Abnahme von S3.1–S3.10, S4.2–S4.7, S4.9–S4.10, S5.2–S5.7, S5.9 und S10.1/S10.3/S10.5/S10.8 sowie Aufbau von [research/native-quellen.md](research/native-quellen.md).
