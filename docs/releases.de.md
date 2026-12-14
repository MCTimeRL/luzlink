# 📦 Versionsgeschichte

[English](releases.md) · **Deutsch** · [README](../README.de.md) · [Ausführliches Changelog](../CHANGELOG.md) · [Alle Downloads](https://github.com/acuteflower/luzlink/releases)

LuzLink ist in sehr kurzer, sehr dichter Zeit entstanden. Versionen mit **Release** haben einen Download, die anderen sind Entwicklungsschritte.

Beide Spieler brauchen dieselbe Haupt- und Nebenversion.

## 0.19.2 · `OV-28` Fahndungs-Ping-Pong-Fix & `OV-29` Zuverlässiger Auto-Einstieg

**Release Candidate** · 14. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.19.2) *(protokollkompatibel zu `0.19.x`; inkl. geprüfter `LuzHook.dll` `2.242.048` B)*

- 🚨 **`OV-28` Fahndungs-Ping-Pong- & Singular-Fix (`core/wanted.*`, `core/companion.h`, `tools/fakepeer.cpp`, `plugin/ghost.cpp`)**: `fakepeer` speist im Companion-Modus jetzt `companion.position()` und `inSharedVehicle()` ein statt `{0,0,0}`/`false`; `WantedSync` schützt per Gast-`kDecoupleCooldownMs` (`5000 ms`) sowie Host-Plausibilitätsprüfung gegen widersprechende `kWantedFlagSharedVehicle`-Berichte; Singular `"1 Stern"` / `"1 star"` ergänzt (`tests/wanted.inc`-Regressionstest)
- 🚗 **`OV-29` Zuverlässiger Auto-Einstieg & Kollisionsschutz (`core/companion.*`, `plugin/game.*`, `plugin/ghost.cpp`)**: `CompanionBrain` läuft bis `3,6 m` / `<= 2,1 m` an die Tür heran; `Puppet::apply()` nutzt Einstiegstempo `3,0`, sofortigen Warp beim Losfahren (`>= 1,5 m/s && > 4,5 m` oder `> 7,5 m`), Vorpositionierung neben die Tür inkl. Beifahrer-Ausweichsitz, Kollisions-Schutz sowie echte UI-Position bis zum Sitzen (`tests/companion.inc` erweitert)
- `kLinkVersion = 0x001302` (`0.19.2`), **`12.290` Core-Checks (`0` Fehler)**, **`35/35` UDP-Suiten `ALL PASSED`**, **`500/500` YSC-Natives über `84` Dateien (`1.578` Call-Sites, `0` Warnungen)**, Manifest `18` Seiten / `448` `i18n.de`-Keys (`0` fehlend), `LuzLink.asi` (`4.634.624` B), `fakepeer.exe` (`1.254.400` B), gebündelte `LuzHook.dll` (`2.242.048` B, `9/9` `luzhook\tools\test.ps1` `all passed`)

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.19.1 · `S1.11` Räume & Freunde online, 5-Tab-F4-Menü, `EntitySync` 512 / Polizei-Kampf-Sync, `S14 V2` & `S15`/`LuzHook`-Härtung

**Release Candidate** · 14. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.19.1) *(erfordert `0.19.x` + gebündelte `LuzHook.dll` auf beiden PCs)*

- 🧩 **`S1.11` 6-stellige Räume, Freunde online & neues 5-Tab-F4-Menü (`core/room.*`, `core/friendnet.*`, `plugin/rooms.cpp`, `plugin/card.*`, `docs/raeume.md`)**: 6-stellige Raumcodes ohne eigenen Server über lesendes BitTorrent-DHT (`"ro":1`, BEP 5) + LAN-Broadcast (`Packet 0x16 Room` Unterbytes 1–7, KRPC `'d'`, `Ev::Friend = 35`), DPAPI-geschützte `friends.dat` (bis zu 32 Freunde, Live-Online-/Hosting-Status, Anfragen/Einladungen & 1-Klick-Beitritt), 5-Tab-F4-Karte (**Spielen · Koop · Verbindung · Einstellungen · Diagnose**), Ablehnen-Buttons für Immobilien-/Missions-/Aktivitäts-Einladungen, `Card::K` auf `uint16_t` erweitert und ~50 zweisprachige EN/DE-Meldungen
- 🛡️ **`EntitySync` 512, Zweiphasen-Priorität & Polizei-/Kampf-Sync (`core/entities.*`, `core/population.*`, `core/wanted.*`, `core/damage.*`, `plugin/shared.*`, `plugin/ghost.cpp`, `plugin/damage.cpp`, `plugin/wanted.cpp`, `plugin/safe_ecs.h`)**: hebt Entitäts-Sync auf `512` pro Seite (`160` Ambient, `384` `SwissWorldScanner`-Treffer/Art, `240/265 m` Abstände), priorisiert `Interacted`/`Mission`/`PlayerVehicle`/Polizei vor Straßenverkehr, ergänzt `kCombatFlagPolice` / `kCombatFlagShooting` / `CombatTarget` + feindliche NPC-Treffer (`kDmgFlagNpcHostile`) sowie sanftes Fahrzeug-Aufschließen (`>= 3,0 m` in `Puppet::applyVehicle`)
- 💑 **`S14 V2`, `S15` PhoneTrade, `LuzHook` & `S11.2` Präsentation (`core/interaction.*`, `core/companion.*`, `plugin/phonetrade.cpp`, `plugin/gxt_hook.*`, `..\luzhook\src\cash.cpp`, `..\luzhook\src\outfit.cpp`)**: neu Küssen, Hände halten (Nebeneinander-Gehen), Herrufen, Entfernungsbänder (`4–30 m`), `FlyToPartner`/`PingPartner`/`OpenBuckMe`/`BoardTogether`/`RobberySignal` & GXT-Prompts; korrigiertes 3rd-Person-Handy-Gating + kein Cache-Relikt bei Konto-Wechsel; `LuzHook` Swiss-Table-Konto-Scan & gesperrten `VI_REQUEST_PED_OUTFIT_ASYNC`-Fallback entfernt; dazu Live-`AnimPostFx_Play`-Hash-Tracer (`[hud] skycam_postfx_trace`)
- ✅ **Im Spiel bestätigt & im Repo nachgezogen (`README`, `docs/ingame-tests.md`)**: Leben/Rüstung/Ausdauer/Tod (`V01–V05`), Entfernungs-Streaming weit auseinander (`STREAM-ST01..04`), getrennte Innenräume/Aktivitäten (`PR02`, `PR04`), Bildschirmrand-Pfeile (`CH11`), Diagnose-Tab & CSV (`D01`, `D02`, `D04`), Desync-Erkennung/Resync (`RS01`, `RS02`) sowie 1-Klick-Install/Update/Uninstall (`IN01`, `IN02`)
- `kLinkVersion = 0x001301` (`0.19.1`), Discord RPC (`v0.19`), **`12.279` Core-Checks (`0` Fehler)**, **`35/35` UDP-Suiten `ALL PASSED`**, **`500/500` YSC-Natives über `84` Dateien (`1.566` Call-Sites, `0` Warnungen)**, Manifest `18` Seiten / `448` `i18n.de`-Keys, `LuzLink.asi` (`4.632.064` B), gebündelte `LuzHook.dll` (`2.242.048` B, `9/9` `luzhook\tools\test.ps1` `all passed`)

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.18.1 · Frame-glatte `AsyncSpawn` & `beginGiveWeapon`, Geister-Cleanup & `stress`-Lasttest

**Release Candidate** · 14. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.18.1) *(protokollkompatibel zu `0.18.x`; gebündelte `LuzHook.dll` auf beiden PCs mitaktualisieren)*

- ⚡ **Ruckelfreie Multi-Tick-Spawns & Waffenvergabe (`plugin/async_spawn.h`, `body.*`, `game.*`, `ghost.cpp`, `gunplay.*`, `phonetrade.*`, `shared.*`, `shops.cpp`, `vehowner.cpp`, `worldprops.*`, `dev/luzhook` `sdk/inc/main.h` + `src/spawn.cpp`)**: verlagert alle restlichen Entitäts-/Auto-/Ped-/Waffen-Spawns (Puppe+Auto, Rollentausch, Wurfwaffen, Waffen in Puppe/Body/PhoneTrade/WorldProps, Garage/Privatfahrzeug und geteilter Verkehr) auf `AsyncSpawn` / `AsyncGive` & `beginGiveWeapon` ohne `50–700 ms`-Tick-Hänger
- 🧹 **Geister-Cleanup & Spawn-Tabellen-Schutz (`LuzHook` `src/core.*`, `src/spawn.cpp`, `src/tracked.cpp`)**: abgebrochene, abgelaufene oder beim Plugin-Unload offene Async-Spawns löscht `LuzHook` wieder (`pollSpawn(0, nullptr)` über `sweepSpawns()`), volle Spawn-Tabellen lehnen vor Engine-Erzeugung ab, wechselnde Spawn-Typen scannen nicht mehr jedes Mal die gesamte Typ-Tabelle, und geteilte Spawns brechen bei Besitz-/Sichtwechsel sauber ab
- 🧪 **`LT1`-Lasttest (`tools/fakepeer.cpp`, `docs/live-tests.md`)**: `fakepeer --listen --port 27335 --scenario stress` hält `24` Autos & Passanten um den Gast und tauscht alle `2 s` einige aus
- `kLinkVersion = 0x001201` (`0.18.1`), **`8.394` Core-Checks**, **`34/34` UDP-Suiten `ALL PASSED`**, **`499/499` YSC-Natives über `83` Dateien (`0` Warnungen)**, gebündelte `LuzHook.dll` (`2.229.760` B, `selftest`/`reloadtest`/`luz/coretest` `PASS`)

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.18.0 · 2-PC-Parität: Outfit/Haare/Nägel, Fahrzeug-Presets & Polizei, Welt-Blips, Stimmen/Untertitel, Hand-Props & flüssiges Gehen

**Release Candidate** · 14. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.18.0) *(beide PCs brauchen `0.18.x`)*

- 👗 **Aussehen: Kleidung, Haare, Haarfarbe & Nägel (`dev/luzhook` `src/outfit.cpp`, `plugin/appearance.*`, `core/include/luzlink/appearance.h`)**: ruft `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` + `_ADD_INVENTORY_ITEM_TO_PED` (`equippedAtMs`-Release-Guard + `pollPendingOutfitsBridge()`) auf, ergänzt `{kit, 0}`-Fallback & Container-`extra`-Auflösung (`0x02776420` Typ `0x3DF4026D`) und erzwingt Reapply nach Ped-Wechsel (`forceReapplyOutfit()`)
- 🚗 **Fahrzeug-Presets/-Tuning, asynchrone Spawns, Polizei & Schalldämpfer (`dev/luzhook` `src/spawn.cpp` + `src/outfit.cpp`, `shared.cpp`, `safe_ecs.h`, `shops.cpp`, `entities.*`, `vehowner.*`)**: trennt `presetHash` (`vehComp+0x2E4` via `readVehiclePresetHashSafe` & `_APPLY_VEHICLE_PRESET_BY_HASH`) von `baseItem` (`vehComp+0x2E0`), nutzt Non-Blocking-Spawns (`beginSpawn*` / `pollSpawn` / `cancelSpawn`) gegen Spawn-Ruckler, priorisiert Polizei-/Missions-Entitäten und prüft Schalldämpfer über `ecs::isWeaponObjectSilencedSafe(weapObj)` + `_IS_WEAPON_SILENT`
- 🗣️ **Charakterstimme, echte GXT-Untertitel, Hand-Props & flüssiges Gehen (`dev/luzhook` `text.cpp`, `speech.*`, `dialogue.*`, `animation.*`, `gestures.*`, `game.*`, `gxt_hook.*`, `card.cpp`)**: entsperrt Ped-Sprachausgabe & sendet `voiceHash` (`GET_AMBIENT_VOICE_NAME_HASH` -> `+0x4C` / `+0x47`), liest `_GET_PLAYING_SPEECH_CONTEXT`, erfasst echte GXT-/Cutscene-Untertitel per `LuzHook::textLookupGxtHash`/`textPopRecentSubtitle` (inkl. `unfinalizeJoaat`) ohne rohe `#Hex`-Banner; synct Hand-Props (`_GET_PED_RIGHT_HAND_ENTITY` / `_GET_PED_LEFT_HAND_ENTITY`, 53/55-B-`Animation`, abwärtskompatibel zu 40/42 B) per Bone-Attachment (`PH_R_Hand`/`PH_L_Hand`) & `TASK_START_SCENARIO_IN_PLACE_HASH`-Fallback, lässt Oberkörper-Posen flüssig mitlaufen (`>= 2,4 m` Lookahead, `>= 1,35 m` Velocity-Schwelle, `> 1,15 rad` Yaw-Guard) und entprellt Stufen-Sprünge (`airStreak`)
- 🗺️ **Welt-Blips (`32`), `240` IPLs, Story-Abfrage & `S15` (`storycoop.*`, `worldstate.*`, `ghost.cpp`, `phonetrade.cpp`, `card_phonetrade.cpp`)**: spiegelt bis zu `32` aktive Host-Blips (`StoryCoopOp::WorldBlipsSync = 27`, `live_world_blips`-Bereinigung), hebt `kMaxSyncedIpls` auf `240`, korrigiert *„Story übernehmen“*-UTF-8 & `S15`-`getUiBindingRoot`/`pollNativePhoneUi`-Fixes
- `kLinkVersion = 0x001200` (`0.18.0`), Discord RPC (`v0.18`), **`8.394` Core-Checks**, **`34/34` UDP-Suiten `ALL PASSED`**, **`499/499` YSC-Natives (`0` Warnungen)**

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.17.0 · 2-PC-Kopier-/IP-Fixes, `1.0.2.1`-Rad/Deg- & YSC-`477/477`-Audit & `S14`-VODKA-Finish

**Release Candidate** · 13. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.17.0) *(beide PCs brauchen `0.17.x`)*

- 📋 **2-PC-Einfügen, direkte Host-IP-Anzeige & Windows-Firewall (`core/src/invite.cpp`, `plugin/card.cpp`, `plugin/main.cpp`, `Install-LuzLink.cmd`)**: `OpenClipboard`-Retry (`10× 2 ms`) + `CF_TEXT`-Fallback & Filter unsichtbarer Unicode-Zeichen; `codeIn()` fügt umbrochene `LZ-…` / `LR-…`-Codes zusammen; `Ctrl`-Check trennt echtes `AltGr` (`VK_RMENU`) von sticky `Alt+Tab`-`LMENU`; `Shift+Einfg`, Ersetzen mit Status-Toast & `Enter`-Auto-Paste im leeren Join/Return-Feld; Host sieht direkt unter *Einladungscode* **`Öffentliche IP (Direkt)`** + **`LAN-IP`** / **`Tailscale-IP`**; Firewallregel öffnet `UDP 27314-27340` für **`Private,Public`**
- 🧭 **`1.0.2.1`-Rad/Deg-Rotation, `477/477`-YSC-Audit & VODKA-Base (`game.*`, `shared.*`, `shops.cpp`, `vehowner.cpp`, `gestures.cpp`, `audit-natives.py`)**: exakte Radiant↔Grad-Rotation + `±180°`-`std::remainder`-Wrap (`spawnVehicle`, `spawnPersonalVehicle`, `yawDiff`), Fehl-Alias `IS_PED_DUCKING` (`0x4A3A181499F79EF6`) geblacklistet, `GET_CLOSEST_OBJECT_OF_TYPE` per 16B `Vector3`+`uint64_t`-ABI, **`477/477`** Hashes gegen `ysc-confirmed-natives-1.0.2.1.json` bestätigt, und `verifiedGameBase*()` nutzt unter VODKA `getGameBase()` (`larp-image-*.dll`) für `S14`-GXT & `grcViewport`
- 🎯 **`S14`-Prompt-Bar & ruhiges Grüßen (`gxt_hook.*`, `interaction.*`, `gestures.*`, `ghost.cpp`, `main.cpp`)**: globale Unterdrückung störender Vanille-Labels (`globalSuppressedHashes_`), sauberes `(A)`/`(X)`-Routing, `handsUp(now, allowWhileLockon)`, Robbery-`alignas(16)` & Tab-0-*Senden*-Klickfix
- `kLinkVersion = 0x001100` (`0.17.0`), Discord RPC (`v0.17`), **`8.346` Core-Checks**, **`34/34` UDP-Suiten `ALL PASSED`**, **`477/477` YSC-Natives (`0` Warnungen)**

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.16.2 · S8-Story-Koop-Härtung: deterministischer `flowDigest` & echte Gast-Save-Rückkehr

**Release Candidate** · 13. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.16.2)

- 🛡️ **Deterministischer ASLR-freier `flowDigest` (`computeFlowDigestFromOutput`)**: stellt `snapshotFlowDigestOnce()` (gemeinsam für `StoryCoopController`, `MissionController` & `WorldStateController`) auf `flowRun("active 1024")` + `flowRun("finished 4096")` um, ignoriert ASLR-/Heap-Header und gekürzte Dumps und hasht sortierte 8-Hex-Node-IDs — zwei getrennte PCs auf demselben Save liefern nun exakt denselben Digest
- 💾 **Echte Gast-Save-Rückkehr & Preflight-Ordner**: korrigiert die `getSavesPath`-ABI auf `int (*)(char*, int)` (`4096` B), löst über `getSaveBackups()` (`findNewestBackupName` mit Traversal-Schutz) den zeitgestempelten Ordnernamen für `savesRestore` auf und prüft in `PreflightManager` gezielt `mods\Luz\saves` statt `mods\Luz\backups`
- 🧭 **`S8.8`/`S8.9`-Schutzregeln im Spiel**: Checkpoint-Auto-Erkennung greift erst ab `> 120 m` und `> 160 m/s` (`dt <= 2000 ms`, keine Fehlauslösung auf der Autobahn), prüft `PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE` (`0x11826210DD9800F0`) vor Missionsstart (kein falscher Solo-Spectator bei geparktem Partner) und schützt `kOverrideBlipColour` mit `ecs::hasScriptThreadTable()`
- Kompatibel zu `0.16.0`/`0.16.1` (`8.344` Core-Checks, `34/34` UDP-Suiten `ALL PASSED`, `478` Native-Hashes ohne ABI-Warnungen), aktualisierte **F4 → Verbindung → Versionshinweise (`0.16.2`)**

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.16.1 · Flimmerfreie `S14`-Fokus-Prompts, `S15`-Fäuste-Filter & `fakepeer`-Echo-Fix

**Release Candidate** · 13. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.16.1)

- 🎯 **Flimmerfreie native `TALK`/`TAUNT`-Prompts (`S14`)**: entfernt tickweises `DISABLE_CONTROL_ACTION`, pinnt `1.0.2.1`-GXT-Hashes (`0xE1F742F4` / `0x5BFB936A`), setzt Standard-Mode/Priorität/Sichtbarkeit und kappt Vanille-Sprachausgabe sauber für `600 ms`
- 📱 **Handy-Inventar- & Log-Fix (`S15`)**: filtert `0x5595784F` (`_GET_DEFAULT_UNARMED_WEAPON_HASH`) zuverlässig aus den tauschbaren Waffen und ergänzt `LuzLink S15: phone active=...`-Diagnosezeilen
- 🧪 **`fakepeer`-Echo-Sturm-Fix**: überspringt Loopback-Echo in allen geskripteten Zwei-Prozess-Szenarien (`damage`, `melee`, `downed`, `reload`, `chat`, `interaction`, `mapui`, `phonetrade`) für saubere `3/3`-Stabilität in `test-damage.py`
- Kompatibel zu `0.16.0`, aktualisierte **F4 → Verbindung → Versionshinweise (`0.16.1`)**

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.16.0 · In-Game-Handy-App, `BuckMe Koop` & Cross-Save-Handelsbrücke

**Release Candidate** · 13. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.16.0)

- 📱 **In-Game-Handy-Dock & 3-Tab-App (`S15`, `Ev::PhoneTrade = 34`, Port `27340`)**: Kacheln für **LuzLink** (mit rotem Benachrichtigungs-Badge) & **LuzMenu** direkt im Handy-Display, violettes **`BuckMe Koop`**-Schnellbanner im nativen `BuckMe` sowie 3-Tab-Smartphone-App (*BuckMe*, *Waffen & Munition*, *Partner & Menüs* mit `F4`/`LuzMenu`-Schnellstart) und sauberer Eingabesperre
- 💳 **Cross-Save-Geld-, Waffen-, Aufsatz- & Munitions-Treuhand**: kartenweite `BuckMe`-Überweisungen mit automatischem `$0`-Konto→Bargeld-Fallback, Nahbereichs-Bargeld & vollständige Holster-/Slings-Waffen (bis zu 12 Aufsätze + Clip-/Reserve-Munition), 256er-Anti-Dupe-Ring, `45 s`-Timeout-/Disconnect-Rollback & CRC32-Recovery-Ledger (`phonetrade_ledger.bin`)
- 🔬 **`1.0.2.1`-YSC-Entschlüsselung & ABI-Fixes**: `746/746` `.ysc`-Skripte entschlüsselt (`6.797` RVA-bestätigte Natives), 16-Byte-`Guid*`-ABI-Fixes für `SET_AMMO_IN_CLIP` (`0x29A34B68232D56CB`) & `GET_PED_WEAPON_GUID_AT_ATTACH_POINT` (`0xA71ADD9A96D61DDE`), gebündelte `LuzHook.dll` (`2.203.136` B) mit O(1)-Cash/Binding-Exporten & CI-sicherer Laufzeitauflösung (`GetProcAddress` / `lh::invoke`)
- 📜 **Release-Infos im Menü**: aktualisierte **F4 → Verbindung → Versionshinweise (`0.16.0`)** & `18`-Seiten-Luz-Manifest (`436` `i18n.de`-Schlüssel)

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.15.0 · Fokus-Menü, Karten-Upgrades, Vorab-Checkliste & High-Density-Performance

**Release Candidate** · 13. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.15.0)

![Screenshot-Platzhalter: die gemeinsame Fahrt](media/luzlink-ride.png)

- 🎯 **Ziel-Fokus-Menü (`S14` + `S14/HUD`)**: Partner anvisieren (`RMB`/`LT`) für Schnellaktionen (Rollentausch, Grüßen, `500 $`, Medkit, Revive, Fahrersitz, Begleiter-Befehle), schlanke 1-Zeilen-Auto-Pille, saubere `TALK`/`TAUNT`-Unterdrückung, nativer GXT-Text-Hook (`textOverride*`) & Null-Lag-GPU-Kopfschilder (`grcViewport`)
- 🗺️ **Karten-UI & getrennte Wegpunkte (`S16`)**: unabhängige Dual-Wegpunkte, verlustfreie Beifahrer-Minimap-Route mit Pille, HUD-Ausblendung auf Pause-Karte & klickbarer Partner-/Ziel-Dot mit Live-Verfolgung
- 🛡️ **Vorab-Checkliste (`Preflight`)**: Speicherhinweis vor dem ersten Verbinden, Schnellspeichern im Spiel, 1-Klick-Backup, Switch-Status-Prüfung & optionaler 2-Stufen-Unlock
- ⚡ **High-Density-Welt & Live-Fixes (`OV-24`–`OV-27`)**: `256` Entities/Seite, `96` Ambient (`150 m`), 16-Slice-`SwissWorldScanner`, `VirtualQuery`-Entfernung (`0` Slow-Tick-Warnungen im 10-Min-Lokaltest), `6000 ms`-Auto-Einstieg, `0x1857A152`-Karten-Blip & Revive-Timeout-Schutz
- 📜 **Release-Infos im Menü**: Höhepunkte direkt unter **F4 → Verbindung → Versionshinweise (`0.15.0`)** einsehen

**Bekannte Probleme / Nachtests:** siehe [README](../README.de.md#bekannte-probleme).

## 0.14.0 · Mehr Story-Koop, leichter beitreten

**Release Candidate** · 13. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)

![Screenshot-Platzhalter: die gemeinsame Fahrt](media/luzlink-ride.png)

- 🎬 Story-Koop: Spielstandübertragung, Missionsstart, Cutscenes, Ziele, Dialoge, Zuschauerkamera
- 🤝 Einladungscodes, LAN-Suche, Router-Portfreigabe und Relay
- 💬 Discord Rich Presence, Einladungen und „Beitritt anfragen“
- 💰 Ladenüberfälle, Wirtschaft, Unterkünfte, Garage und Läden
- 🚗 Fahrzeugdetails: Tuning, Schaden, Licht, Boote und Flugzeuge, eigene Fahrzeuge
- 🔫 Kampf, Schaden, Wiederbeleben und Koop-Respawn
- 🗺️ Pings, Chat, Partnerpunkt und Pfeile am Bildschirmrand
- 🩹 Automatische Desync-Reparatur
- 📦 Installation, Update und Deinstallation per Doppelklick

**Bekannte Probleme:** siehe [README](../README.de.md#bekannte-probleme).

## 0.13.0 · Die gemeinsame Welt

Entwicklungsschritt. Fahrzeuge und Figuren werden der Gegenseite vollständig beschrieben, samt Tuning, und der Verkehr wird geteilt.

## 0.12.0-rc.1 · Erster öffentlicher Release Candidate

**Release Candidate** · 13. Dezember 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.12.0-rc.1)

![Screenshot-Platzhalter: Treffpunkt](media/luzlink-host.png)

Verschlüsselter Kanal, Koop-Karte, die Rollen Jason und Lucia, die eigene Figur, erste geteilte Entities, Gesten, Vitalwerte und Aussehen.

## Frühere Entwicklungsschritte

| Version | Was dazukam |
|---|---|
| 0.11.0 | Diagnose, Netz-Log und Desync-Anzeige |
| 0.10.0 | Senderaten und Upload-Budget |
| 0.9.0 | Pause, Aussetzer und Fortsetzen |
| 0.8.0 | Rollen und Figurentausch |
| 0.7.0 | Versions- und Kompatibilitätsprüfung |
| 0.6.0 | Verschlüsselter, zuverlässiger Kanal und die Koop-Karte |
| 0.5.0 | Flug mit der Himmelskamera beim Beitreten |
| 0.4.0 | Gemeinsame Uhrzeit und Wetter |
| 0.3.0 | Waffen |
| 0.2.0 | Echtes Netz zwischen zwei Spielen |
| 0.1.x | Der erste Geist: die eigene Bewegung als Wiedergabe |
