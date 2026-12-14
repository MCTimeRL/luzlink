# Changelog

## LuzLink 0.19.2 · `OV-28` Fahndungs-Ping-Pong-Fix & `OV-29` Zuverlässiger Auto-Einstieg (Protokoll 5, 2026-12-14 — protokollkompatibel zu `0.19.x`!)

- **Live-Fix `OV-28` (`S3.4 / S12.4*`: Fahndungs-Toast-Ping-Pong & „1 Sterne“-Typo behoben)**
  ([`tools/fakepeer.cpp`](tools/fakepeer.cpp), [`core/include/luzlink/wanted.h`](core/include/luzlink/wanted.h),
  [`core/src/wanted.cpp`](core/src/wanted.cpp), [`core/include/luzlink/companion.h`](core/include/luzlink/companion.h),
  [`plugin/ghost.cpp`](plugin/ghost.cpp), [`tests/wanted.inc`](tests/wanted.inc)):
  - `fakepeer` übergibt im Companion-Modus jetzt `companion.position()` in `ws.localPos` sowie `companion.inSharedVehicle()` in `ws.sameVehicle` (statt auf `anchor` `{0,0,0}` / `false` zu stehen, wodurch bei gemeinsamer Autofahrt `> 180 m` vom Weltursprung im `3,1-s`-Takt *Gemeinsame Fahndung* ↔ *Getrennte Flucht* wechselte).
  - `WantedSync` setzt beim Gast nach `WantedOp::Decouple` eine `kDecoupleCooldownMs` (`5000 ms`) Anti-Flatter-Sperre (`decoupleCooldownUntil_`), und der Host koppelt fremde `kWantedFlagSharedVehicle`-Berichte nicht mehr blind an, solange seine eigene räumliche Sicht (`!lastSameVehicle_ && lastDist_ > splitRadius`) widerspricht (neuer Regressionstest in `tests/wanted.inc`).
  - Singular/Plural in [`plugin/ghost.cpp`](plugin/ghost.cpp): `"Gemeinsame Fahndung: 1 Stern"` / `"Shared wanted level: 1 star"`.
- **Live-Fix `OV-29` (`S4.2 / S12.4*`: Zuverlässiger Auto-Einstieg, Ausweichsitz & Kollisionsschutz)**
  ([`core/include/luzlink/companion.h`](core/include/luzlink/companion.h), [`core/src/companion.cpp`](core/src/companion.cpp),
  [`plugin/game.h`](plugin/game.h), [`plugin/game.cpp`](plugin/game.cpp), [`plugin/ghost.cpp`](plugin/ghost.cpp),
  [`tests/companion.inc`](tests/companion.inc)):
  - `CompanionBrain` läuft bis `vehApproachM = 3,6 m` heran und schreitet bis `<= 2,1 m` an die Tür weiter, während er auf `SeatGrant` wartet.
  - `Puppet::apply()` steigt zügiger ein (`TASK_ENTER_VEHICLE` mit Tempo `3,0`), erzwingt bei anfahrendem Fahrzeug (`>= 1,5 m/s && > 4,5 m`) bzw. `> 7,5 m` Abstand sofortigen `Warp`, setzt die Puppe vor `SET_PED_INTO_VEHICLE` sauber neben die Fahrzeugtür, weicht bei besetztem oder blockiertem Hauptsitz über `GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS` auf freie Beifahrersitze aus, schützt aktiv gegen hängende `SET_ENTITY_COLLISION(..., FALSE)`-Reste außerhalb des Fahrzeugs und verhindert fehlleitendes `DESYNC`-Melden während laufender Einstiegsanimation.
  - `Ghost::draw` meldet für HUD/Marker die reale Puppenposition, solange `!puppet_.seated()` während laufendem Einstieg gilt.
- **Version, F4-Menü & Verifikation (`0.19.2`, `kLinkVersion = 0x001302`, protokollkompatibel zu `0.19.x`!):**
  - `build\Release\coretest.exe` (`2.400.256` B): **`12.290 passed, 0 failed`**.
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.634.624` B), `pass manifest` — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`500 / 500` YSC-bestätigte Unique Hashes über `84` Dateien (`1.578` Call-Sites + `521` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `35 / 35` `tools/test-*.py` (`build`, `fakepeer.exe` `1.254.400` B):** **`35 / 35 ALL PASSED` (`0 failed`)**; Manifest `manifests/LuzLink.luz.json` (`18` Seiten, `448` `i18n.de`-Keys, `0` fehlend); gebündelte `LuzHook.dll` (`2.242.048` B, `luzhook\tools\test.ps1` `9/9 all passed`).

## LuzLink 0.19.1 · `S1.11` Räume & Freunde online, 5-Tab-F4-Menü, `EntitySync` 512 / Polizei-Kampf-Sync, `S14 V2` & `S15`/`LuzHook`-Härtung (Protokoll 5, 2026-12-14 — erfordert `0.19.x` auf beiden PCs!)

- **Ursache „Einladungscode verbindet nicht“ (Abend 13.12.):** Der Code friert die Adressen beim Erzeugen ein, auch die von außen sichtbare (STUN/UPnP). Neu geöffnete Sitzung, Port-Ausweichen (`27315+i`) oder neue Router-Zuordnung machen einen vorher verschickten Code wertlos; der Gast bekam nur „ruft 4 Adressen an“. Räume tauschen die Adressen erst beim Beitreten aus ([`docs/raeume.md`](docs/raeume.md)).
- **Räume mit sechsstelligem Code ([`core/include/luzlink/room.h`](core/include/luzlink/room.h), [`core/src/room.cpp`](core/src/room.cpp), [`plugin/rooms.cpp`](plugin/rooms.cpp), [`plugin/meeting.cpp`](plugin/meeting.cpp)):** „Raum erstellen“ zeigt z. B. `482 913`, der Mitspieler tippt die Ziffern bei „Raum beitreten“. Gefunden über das öffentliche BitTorrent-DHT (nur lesender Knoten, `get_peers`/`announce_peer` vom Spielsocket) und per LAN-Broadcast; HMAC-gesicherte Probe/Antwort liefert den frischen Einladungscode, danach der normale S1.10-Beitritt mit erzwungenem Host-Fingerabdruck. Der Host klopft zurück (NAT in beide Richtungen offen). Ein Raum kommt nach einem Neustart unter demselben Code zurück (`[session]`).
- **Freundesliste:** Nach dem ersten Spiel tauschen beide eine PlayerId aus, der Host übergibt ein 256-Bit-Raumgeheimnis (`Ev::Friend` 35). Nächstes Mal drückt jeder im F4 auf den Namen des anderen, ohne Code; wer öffnet, entscheidet die PlayerId. Gespeichert DPAPI-geschützt in `mods\Luz\LuzLink\friends.dat`, `[friends] remember=` schaltet es ab, Entf (zweimal) entfernt.
- **Freunde online ([`core/include/luzlink/friendnet.h`](core/include/luzlink/friendnet.h), [`core/src/friendnet.cpp`](core/src/friendnet.cpp), [`plugin/rooms.cpp`](plugin/rooms.cpp)):** Die Freundesliste zeigt, wer gerade im Spiel ist: **online**, **hostet**, **spielt gerade**. Hostet ein Freund, tritt Enter seiner Sitzung bei (sein Einladungscode kommt frisch über den Freundeskanal, sein Router wird per Klopfen geöffnet). Ist er nur online, geht eine **Anfrage** raus (hostest du, eine **Einladung**); er nimmt im F4 an oder lehnt ab, danach hostet einer und der andere tritt von selbst bei. Eigener kleiner Socket im Netz-Thread (läuft auch im Pausemenü), DHT-Fund pro Freundespaar unter einem eigenen Presence-Schlüssel, Status alle 10 s, offline nach 35 s. Abschaltbar mit `[friends] online=0`.
- **F4 neu aufgebaut ([`plugin/card.cpp`](plugin/card.cpp)):** fünf Tabs **Spielen · Koop · Verbindung · Einstellungen · Diagnose**. „Spielen“ zeigt ohne Sitzung nur Raum erstellen / Raum beitreten / Freunde und darunter „Andere Wege“ (Einladungscode, Adresse, Erneut beitreten, LAN, Discord); beim Warten den großen Raumcode, Zustand und die Ausweichwege; verbunden nur Mitspieler, Gesundheit, Hinfliegen, Chat, Ping, Figuren und Verlassen. Missionen, Autos, Geld & Läden wandern in „Koop“ (gruppiert), Testaktionen und Vorschauen in „Diagnose“, die Raum-/DHT-Zahlen in die Diagnosezeile „Verbinden“.
- **IDs ([`docs/richtlinien.md`](docs/richtlinien.md)):** `Packet 0x16 Room` (Unterbytes 1–3 Raum, 4–7 Freunde online), KRPC `'d'`, `Ev 35 Friend`, `[friends]` (`id`, `remember`, `online`), `[net] dht=` (`off` = nur LAN). Manifest: drei neue Einstellungen mit `i18n.de`.
- **Prüfung der übrigen Säulen (14.12.):**
  - **Einladungen ablehnen ([`plugin/card.cpp`](plugin/card.cpp)):** Immobilien-, Missionsflug- und Aktivitäts-Einladungen hatten im F4 nur „Annehmen“; `Cmd::MissionDeclineInvite` / `PresenceDeclineInvite` / `EconReplyPropInvite 0` gab es, aber keine Zeile löste sie aus. Der Partner wartete bis zum Ablauf. Jetzt je eine Zeile „… ablehnen“.
  - **`Card::K` auf `uint16_t` ([`plugin/card.h`](plugin/card.h)):** Die Menü-Schlüssel hatten mit 256 Einträgen das `uint8_t` voll; jeder weitere wäre still auf `Host`/`Join` umgebrochen.
  - **Meldungen zweisprachig ([`plugin/mission.cpp`](plugin/mission.cpp), [`plugin/economy.cpp`](plugin/economy.cpp), [`plugin/vehicles.cpp`](plugin/vehicles.cpp), [`plugin/vehowner.cpp`](plugin/vehowner.cpp)):** Rund 50 Meldungen (Missionen, Geld, Immobilien, Inventar, Sitzplätze, Privatfahrzeuge) waren nur deutsch; sie folgen jetzt wie der Rest der Windows-Sprache.
  - **LuzHook ohne gesperrten Native ([`../luzhook/src/outfit.cpp`](../luzhook/src/outfit.cpp)):** Der Outfit-Fallback rief `VI_REQUEST_PED_OUTFIT_ASYNC(ped, hash, 0, 0)` auf, der laut [`docs/richtlinien.md`](docs/richtlinien.md) §4 gesperrt ist; `audit-natives.py` prüft nur `plugin/` und sah es nicht. Jetzt nur noch `_SET_PRESET_OUTFIT_FOR_PED`. Ausnahme `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` (Abbruch-Token, kein Delegate) in §4 dokumentiert.
- **`EntitySync` 512, Zweiphasen-Priorität & Polizei-/Kampf-Sync ([`core/include/luzlink/entities.h`](core/include/luzlink/entities.h), [`core/src/entities.cpp`](core/src/entities.cpp), [`core/include/luzlink/population.h`](core/include/luzlink/population.h), [`core/src/population.cpp`](core/src/population.cpp), [`core/src/wanted.cpp`](core/src/wanted.cpp), [`core/include/luzlink/damage.h`](core/include/luzlink/damage.h), [`plugin/shared.cpp`](plugin/shared.cpp), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/wanted.cpp`](plugin/wanted.cpp), [`plugin/damage.cpp`](plugin/damage.cpp), [`plugin/safe_ecs.h`](plugin/safe_ecs.h), [`plugin/game.cpp`](plugin/game.cpp), [`tools/test-traffic.py`](tools/test-traffic.py)):**
  - Erhöht `EntitySync::kPerSide` von `256` auf **`512`**, `kMaxAmbientBudget` von `96` auf **`160`**, `kMinReservedHighPrioSlots` auf **`96`** und `SwissWorldScanner::kMaxHitsPerKind` von `160` auf **`384`** (`enterDist` bis `240 m` / `leaveDist` bis `265 m`).
  - Zweiphasen-Prioritätsplanung stellt sicher, dass `Interacted`/`Mission`/`PlayerVehicle`/Polizeieinheiten immer **vor** normalem Straßenverkehr zuverlässig repliziert werden; aktiver Polizei-Handover wird im Gefecht gesperrt.
  - Synchronisiert Polizei-/Feind-Kampfstatus über `kCombatFlagPolice`, `kCombatFlagShooting`, `CombatTarget` (`Owner`/`Peer`/`Auto`), `combatWeapon` & feindliche NPC-Treffer (`kDmgFlagNpcHostile`); ergänzt in [`plugin/game.cpp`](plugin/game.cpp) sanftes Fahrzeug-Aufschließen ab `>= 3,0 m` (`Puppet::applyVehicle`).
- **`S14 V2`, `S15` PhoneTrade, `S11.2` PostFX-Tracer & `LuzHook`-Cash-Scan ([`core/include/luzlink/interaction.h`](core/include/luzlink/interaction.h), [`core/src/companion.cpp`](core/src/companion.cpp), [`plugin/phonetrade.cpp`](plugin/phonetrade.cpp), [`plugin/gxt_hook.h`](plugin/gxt_hook.h), [`../luzhook/src/cash.cpp`](../luzhook/src/cash.cpp)):**
  - **`S14 V2`:** Nähe-/Mittel-/Fern-Bänder (`Close <= 2.8 m`, `Mid 2.8..9.0 m`, `Far > 9.0 m`, Reichweite `4–30 m`), **Küssen**, **Hände halten** (Nebeneinander-Gehen), **Herrufen**, `FlyToPartner`/`PingPartner`/`OpenBuckMe`/`BoardTogether`/`RobberySignal` & native GXT-Prompts.
  - **`S15` & `LuzHook`:** Fix für 3rd-Person-Handy-Overlay (`nativePhoneRunning` + Prop-Check ohne Schwebe-Overlay), kein Alt-Kontocache nach Save-Wechsel sowie in [`../luzhook/src/cash.cpp`](../luzhook/src/cash.cpp) (`64fbb14`) SEH-Swiss-Table-Bucket-Scan + zusätzliche Bank-/HUD-Hashes (`buck_me`, `bank`, `bank_account`, `checking`, `savings`, `shared_cash`, `inventory_bank`, `kHudCashHashes`).
  - **`S11.2`:** Live-Hash-Tracer auf `AnimPostFx_Play` (`0x00B2CB00`) über `[hud] skycam_postfx_trace`.
- **Im Spiel bestätigte Testfelder im Repo aktualisiert ([`README.md`](README.md), [`README.de.md`](README.de.md), [`docs/ingame-tests.md`](docs/ingame-tests.md)):** Vitalwerte (`V01–V05`), Fern-Streaming (`STREAM-ST01..04`), Eigenständigkeit (`PR02`, `PR04`), Randpfeile (`CH11`), Diagnose-Tab & CSV (`D01`, `D02`, `D04`), Desync-Erkennung/Resync (`RS01`, `RS02`) sowie 1-Klick-Skripte (`IN01`, `IN02`) als bestätigt (`✅` / `Belegt`) markiert.
- **Version, F4-Menü & Verifikation (`0.19.1`, `kLinkVersion = 0x001301` — erfordert `0.19.x` & aktualisierte `LuzHook.dll` auf beiden PCs!):**
  - `kLinkVersion = 0x001301` (`0.19.1`), Discord RPC (`v0.19`), `plugin/card.cpp` (`kVersion = L"0.19.1"`, `K::ReleaseNotes`), `manifests/LuzLink.luz.json` (`18` Seiten, `448` `i18n.de`-Keys), `tests/*`, `tools/dist/*.cmd`, `tools/package.ps1`, `tools/release.py` & [`.github/release-notes/v0.19.1.md`](.github/release-notes/v0.19.1.md).
  - `LuzHook.dll` (`2.242.048` B, Commits `64fbb14` + `75552ff`): `luzhook\tools\test.ps1` (`selftest`, `reloadtest`, `overlaytest`, `coretest`, `uishot`, `menushot`, `installertest`, `installershot`, `manifests`) → **`all passed`**.
  - `build\Release\coretest.exe` (`2.394.112` B): **`12.279 passed, 0 failed`** (inkl. Raum-/Freunde-, bencode-, `friendnet`- & `EntitySync`-512-/Kampf-Tests).
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.632.064` B), `pass manifest` — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`500 / 500` YSC-bestätigte Unique Hashes über `84` Dateien (`1.566` Call-Sites + `521` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `35 / 35` `tools/test-*.py` (`build`, `fakepeer.exe` `1.253.888` B, inkl. [`tools/test-room.py`](tools/test-room.py)):** **`35 / 35 ALL PASSED` (`0 failed`)**.
  - **Pakete (`dist/`, inkl. gebündelter `LuzHook.dll` `2.242.048` B):** `LuzLink-v0.19.1-win64.zip` (SHA-256 in `SHA256SUMS.txt` auf Release `v0.19.1`), `LuzLink-v0.19.1-component-win64.zip` & `LuzLink.asi` (`4.632.064` B).
- **Im Spiel noch offen:** `R1–R12`, `LT1`, `PT15-01..06`, `IN14-01..06`, `UI16-01..07`, `FIX24–FIX27` & `PF01` siehe [`docs/live-tests.md`](docs/live-tests.md).

## LuzLink 0.18.1 · Frame-glatte Async-Spawns & `beginGiveWeapon`, Geister-Cleanup & `stress`-Lasttest (Protokoll 5, 2026-12-14)

- **Ruckler beim Spawnen behoben ([`plugin/async_spawn.h`](plugin/async_spawn.h), [`plugin/body.cpp`](plugin/body.cpp), [`plugin/game.cpp`](plugin/game.cpp), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/gunplay.cpp`](plugin/gunplay.cpp), [`plugin/phonetrade.cpp`](plugin/phonetrade.cpp), [`plugin/shared.cpp`](plugin/shared.cpp), [`plugin/shops.cpp`](plugin/shops.cpp), [`plugin/vehowner.cpp`](plugin/vehowner.cpp), [`plugin/worldprops.cpp`](plugin/worldprops.cpp), `dev/luzhook` [`sdk/inc/main.h`](../luzhook/sdk/inc/main.h) + [`src/spawn.cpp`](../luzhook/src/spawn.cpp) + [`src/core.cpp`](../luzhook/src/core.cpp) + [`src/tracked.cpp`](../luzhook/src/tracked.cpp)):**
  - Im ersten 2-PC-Abendlog (`0.17.0`) stand das LuzLink-Skript `65×` länger als `50 ms` still (Median `193 ms`, max. `699 ms`, zusammen `14,3 s`), `63×` direkt nach einem Spawn; Mitspieler und geteilter Verkehr froren solange ein.
  - Jetzt entstehen alle restlichen Spawns & Waffenvergaben über `AsyncSpawn` / `AsyncGive` & `LuzHook::beginGiveWeapon` asynchron über mehrere Ticks: Mitspielerfigur (`Puppet`) und ihr Auto, der neue Körper beim Rollenwechsel (`Body`), geworfene Gegenstände (`Gunplay`), Waffenvergaben (Puppe, Rollenwechsel, Handy-Tausch `PhoneTrade`, aufgehobene Waffen `WorldProps`) sowie Garagen- und eigenes Fahrzeug (`Shops`/`VehOwner`) und der geteilte Nahverkehr (`SharedWorld`).
- **Keine Geisterreste mehr & `LuzHook`-Spawn-Schutz:**
  - Abgebrochene, abgelaufene oder verlassene Spawns löscht `LuzHook` automatisch wieder (`pollSpawn(0, nullptr)` via `sweepSpawns()`); eine volle Spawn-Tabelle lehnt Anfragen ab, bevor die Engine etwas erzeugt, und wechselnde Spawn-Typen (Fahrzeug/Ped/Objekt) scannen die Task-Typ-Tabelle nicht mehr jedes Mal komplett.
  - Geteilte Objekte, die während des Spawnens unsichtbar werden oder den Besitzer wechseln, brechen ihren Async-Spawn sauber ab (erfordert aktualisierte `LuzHook.dll` `2.229.760` B).
- **Stresstest (`LT1` in [`tools/fakepeer.cpp`](tools/fakepeer.cpp) & [`docs/live-tests.md`](docs/live-tests.md)):**
  - `fakepeer --listen --port 27335 --scenario stress` hält `24` Autos & Passanten um den Gast und tauscht alle `2 s` einige aus.
- **Version, F4-Menü & Verifikation (`0.18.1`, `kLinkVersion = 0x001201` — wire-kompatibel zu `0.18.x`, `LuzHook.dll` mitaktualisieren!):**
  - `kLinkVersion = 0x001201` (`0.18.1`), `plugin/card.cpp` (`kVersion = L"0.18.1"`, `K::ReleaseNotes`), `manifests/LuzLink.luz.json` (`18` Seiten, `436` `i18n.de`-Keys), `tests/*`, `tools/dist/*.cmd`, `tools/package.ps1`, `tools/release.py` & [`.github/release-notes/v0.18.1.md`](.github/release-notes/v0.18.1.md).
  - `LuzHook.dll` (`2.229.760` B): `selftest.exe`, `reloadtest.exe` & `luz/coretest.exe` → **`PASS`**.
  - `build\Release\coretest.exe`: **`8.394 passed, 0 failed`** (`2.235.392` B).
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.386.816` B), `pass manifest` — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`499 / 499` YSC-bestätigte Unique Hashes über `83` Dateien (`1.533` Call-Sites + `507` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `34 / 34` `tools/test-*.py` (`build`, `fakepeer.exe` `1.180.160` B):** **`34 / 34 ALL PASSED` (`0 failed`)**.
  - **Pakete (`dist/`, inkl. gebündelter `LuzHook.dll` `2.229.760` B):** `LuzLink-v0.18.1-win64.zip` (SHA-256 in `SHA256SUMS.txt` auf Release `v0.18.1`), `LuzLink-v0.18.1-component-win64.zip` & `LuzLink.asi` (`4.386.816` B).

## LuzLink 0.18.0 · 2-PC-Parität: Outfit/Haare/Nägel, Fahrzeug-Presets & Polizei, Welt-Blips, Charakterstimmen/Untertitel, Hand-Props & flüssiges Gehen (Protokoll 5, 2026-12-14)

- **Aussehen: Kleidung, Haare, Haarfarbe & Nägel (`dev/luzhook` [`src/outfit.cpp`](../luzhook/src/outfit.cpp), [`plugin/appearance.cpp`](plugin/appearance.cpp), [`core/include/luzlink/appearance.h`](core/include/luzlink/appearance.h)):**
  - **Echte Kit-Anwendung statt bloßem Collection-Filter:** Ruft nach `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` gezielt `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` + `_ADD_INVENTORY_ITEM_TO_PED` auf (mit `equippedAtMs`-Release-Guard und `pollPendingOutfitsBridge()`), sodass getragene Kleidung, Frisur, Haarfarbe & Nägel tatsächlich auf dem Ped erscheinen.
  - **`{kit, 0}`-Fallback & Container-Extra-Auflösung (`0x02776420`, Typ `0x3DF4026D`):** Fällt bei abgelehntem `(kit, variant)`-Pack auf `(kit, 0)` zurück und fügt fehlende Container-`extra`-Hashes direkt ein; erzwingt beim Ped-/Rollenwechsel saubere Neuanwendung (`forceReapplyOutfit()`).
- **Fahrzeuge, Polizei, Missions-Entitäten & Waffen-Schalldämpfer (`dev/luzhook` `src/spawn.cpp` + `src/outfit.cpp`, [`plugin/shared.cpp`](plugin/shared.cpp), [`plugin/safe_ecs.h`](plugin/safe_ecs.h), [`plugin/shops.cpp`](plugin/shops.cpp), [`core/include/luzlink/entities.h`](core/include/luzlink/entities.h), [`core/include/luzlink/vehowner.h`](core/include/luzlink/vehowner.h)):**
  - **`baseItem` vs. `presetHash` getrennt:** Liest `vehComp+0x2E4` (`readVehiclePresetHashSafe`) getrennt von `baseItem` (`vehComp+0x2E0`) in `Description` & `PersonalVehRecord` und ruft `_APPLY_VEHICLE_PRESET_BY_HASH` ausschließlich mit `presetHash` auf — Fahrzeuge/Tuning-Presets werden beim Partner nicht mehr falsch überschrieben.
  - **Asynchrones Non-Blocking-Spawning (`beginSpawnObject`/`beginSpawnVehicle`/`beginSpawnPed`/`pollSpawn`/`cancelSpawn`):** Verhindert Frame-Hänger/Ruckler beim gleichzeitigen Spawnen geteilter Fahrzeuge, Props & Peds; priorisiert Polizei-/Einsatz- & Missions-Entitäten sauber.
  - **S5.2-Schalldämpfer-Erkennung (`ecs::isWeaponObjectSilencedSafe`):** Prüft an der aktuellen Waffen-Entity (`GET_CURRENT_PED_WEAPON_ENTITY_INDEX`) `CWeaponComponentSuppressor` (`0x2FD10230`) sowie `_IS_WEAPON_SILENT` statt der fehlerhaften Fehl-Alias-Prüfung.
- **Charakterstimmen & echte lokalisierte GXT-/Cutscene-Untertitel (`dev/luzhook` [`sdk/inc/main.h`](../luzhook/sdk/inc/main.h) + `src/text.cpp`, [`core/include/luzlink/speech.h`](core/include/luzlink/speech.h), [`core/include/luzlink/dialogue.h`](core/include/luzlink/dialogue.h), [`plugin/game.cpp`](plugin/game.cpp), [`plugin/dialogue.cpp`](plugin/dialogue.cpp), [`plugin/gxt_hook.cpp`](plugin/gxt_hook.cpp), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/card.cpp`](plugin/card.cpp)):**
  - **Stimmen-Sync & Entriegelung (`voiceHash`):** Ermittelt `activeVoice` (`GET_AMBIENT_VOICE_NAME_HASH`), liest aktive Sprache vorab über `_GET_PLAYING_SPEECH_CONTEXT`, entsperrt Puppen-Sprachausgabe (`_SET_SPEECH_DISABLED_FOR_PED(FALSE)` + `SET_IS_SCRIPTED_SPEECH_DISABLED(FALSE)`) und schreibt `voiceNameHash` an Request `+0x4C` (`+0x47 = 1`), abwärtskompatibel übertragen in `SpeechEvent` & `DialogueEvent`.
  - **Echte Untertitel ohne `#1234184`-Hex-Balken:** `LuzHook::textLookupGxtHash`, `textCaptureSubtitles` & `textPopRecentSubtitle` liefern echte GXT-/Cutscene-Untertitel (inkl. exakter 32-Bit-JOAAT-Bijection-Inverse `unfinalizeJoaat`); reine Umgebungs-Sprachzeilen ohne GXT-Text spielen den 3D-Charakterton stumm auf der Puppe ab, ohne rohe `#Hex`-Platzhalter auf dem Bildschirm einzublenden.
- **Hand-Props (`Zigarette`/Items), Szenarien & flüssige Lokomotion ([`core/include/luzlink/animation.h`](core/include/luzlink/animation.h), [`core/src/animation.cpp`](core/src/animation.cpp), [`plugin/gestures.cpp`](plugin/gestures.cpp), [`plugin/game.cpp`](plugin/game.cpp)):**
  - **Hand-Props an `PH_R_Hand`/`PH_L_Hand`:** `GestureReader` trennt gehaltene Nicht-Waffen-Objekte (`_GET_PED_RIGHT_HAND_ENTITY` / `_GET_PED_LEFT_HAND_ENTITY`) sauber von Welt-Ankern; `GesturePlayer` spawnt Props asynchron über `beginSpawnObject` und hängt sie per `GET_PED_BONE_INDEX` + `ATTACH_ENTITY_TO_ENTITY` an den Hand-Bone (erweitertes 53/55-B-`Animation`-Paket, abwärtskompatibel zu 40/42 B).
  - **Flüssigeres Gehen & Posen:** Oberkörper-Posen (`Hands`, `Phone`, gehaltene `Item`-Props, `Clip`) brechen die Fortbewegung nicht mehr ab; `TASK_GO_TO_COORD_ANY_MEANS` projiziert `>= 2,4 m` voraus (`>= 900 ms` Refresh), `SET_ENTITY_VELOCITY` greift erst bei `>= 1,35 m` Drift, `SET_ENTITY_HEADING` erst ab `> 1,15 rad`, `moveOf` entprellt Treppen-/Bordstein-Sprünge (`airStreak`) und Szenarien fallen bei fehlendem Punkt auf `TASK_START_SCENARIO_IN_PLACE_HASH` zurück.
- **Welt-Blips (`32`), IPL-Kapazität (`240`), Story-Abfrage & `S15`-Fixes ([`core/include/luzlink/storycoop.h`](core/include/luzlink/storycoop.h), [`core/include/luzlink/worldstate.h`](core/include/luzlink/worldstate.h), [`plugin/storycoop.cpp`](plugin/storycoop.cpp), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/phonetrade.cpp`](plugin/phonetrade.cpp), [`plugin/card_phonetrade.cpp`](plugin/card_phonetrade.cpp)):**
  - **Welt- & Missions-Blips (`StoryCoopOp::WorldBlipsSync = 27`, `kMaxWorldBlips = 32`):** Spiegelt aktive Welt-, Laden-, Aktivitäts- & Missions-Blips vom Host zum Gast (inkl. Aufräumen verwaister `live_world_blips` nach Absturz/Reload); `kMaxSyncedIpls = 240`, sauberes UTF-8 *„Story übernehmen“* in `offerHostStoryAuto` sowie `S15`-`getUiBindingRoot`/`pollNativePhoneUi`-Fixes.
- **Version, Discord RPC, F4-Menü & Verifikation (`0.18.0`, `kLinkVersion = 0x001200` — beide PCs auf `0.18.0` aktualisieren!):**
  - `kLinkVersion = 0x001200` (`0.18.0`), `core/src/discord.cpp` (`v0.18`), `plugin/card.cpp` (`kVersion = L"0.18.0"`, Kompatibilitätshinweis `0.18.x`, `K::ReleaseNotes`), `manifests/LuzLink.luz.json` (`18` Seiten, `436` `i18n.de`-Keys), `tests/*`, `tools/*` & [`.github/release-notes/v0.18.0.md`](.github/release-notes/v0.18.0.md).
  - `build\Release\coretest.exe`: **`8.394 passed, 0 failed`** (`2.235.392` B).
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.376.064` B), `pass manifest` — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`499 / 499` YSC-bestätigte Unique Hashes über `82` Dateien (`1.530` Call-Sites + `507` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `34 / 34` `tools/test-*.py` (`build`, `fakepeer.exe` `1.177.088` B):** **`34 / 34 ALL PASSED` (`0 failed`)**.
  - **Pakete (`dist/`, inkl. gebündelter `LuzHook.dll` `2.226.688` B):** `LuzLink-v0.18.0-win64.zip` (SHA-256 in `SHA256SUMS.txt` auf Release `v0.18.0`), `LuzLink-v0.18.0-component-win64.zip` & `LuzLink.asi` (`4.376.064` B).

## LuzLink 0.17.0 · 2-PC-Verbindungs-/Kopier-Fixes, voller `1.0.2.1`-Rad/Deg-Audit (`477/477` YSC-Natives) & `S14`-GXT/Viewport-Finish (Protokoll 5, 2026-12-13)

- **2-PC-Verbindungs-, Kopier-/Einfüge- & Firewall-Fixes ([`core/src/invite.cpp`](core/src/invite.cpp), [`plugin/card.h`](plugin/card.h), [`plugin/card.cpp`](plugin/card.cpp), [`plugin/main.cpp`](plugin/main.cpp), [`tests/verbinden.inc`](tests/verbinden.inc), [`tools/dist/Install-LuzLink.cmd`](tools/dist/Install-LuzLink.cmd)):**
  - **Zuverlässiges Einfügen & Kopieren (`openClipboardRetry`, `CF_TEXT`, Unicode-Bereinigung):** Bis zu `10×` `OpenClipboard`-Retry (`2 ms`), `CF_TEXT`-Fallback, Filter unsichtbarer Unicode-Formatzeichen (`\u200B..`, `\uFEFF`, `\u2060`) sowie sicheres Ersetzen statt Anhängen bei `Strg+V` und **`Umschalt+Einfg`** mit direkter Status-Meldung (`Code eingefügt` / `Zwischenablage leer`).
  - **Discord-/Chat-Umbruch-Reparatur (`codeIn()`):** Fügt mehrzeilig oder um `-` umbrochene `LZ-…`- / `LR-…`-Codes beim Einfügen automatisch nahtlos zusammen (unit-getestet in `tests/verbinden.inc`).
  - **Sticky-Alt-/AltGr-Fix (`plugin/main.cpp`) & Auto-Paste bei `Enter`:** `Strg+V` reagiert nur auf echtes `AltGr` (`VK_RMENU`) nicht mehr abweisend (immun gegen hängendes `Alt+Tab`-`VK_LMENU`). Steht das Feld *Beitreten* bzw. *Antwortcode des Gasts* noch leer und liegt bereits ein gültiger Code oder eine numerische IP in der Zwischenablage, füllt **`Enter`** das Feld sofort aus und meldet *„nochmal Enter zum Beitreten“*.
  - **Direkte Host-IP-Anzeige im Sitzungs-Tab (`K::Address`):** Zeigt beim Hosten direkt unter *Einladungscode* / *Antwortcode des Gasts* sofort **`Öffentliche IP (Direkt)`** (`meet.publicAddr`) sowie **`LAN-IP`** / **`Tailscale-IP`** (`IP:Port`, `Enter` kopiert) an.
  - **Windows-Firewall-Profil erweitert (`Install-LuzLink.cmd`):** Legt `LuzLink Co-op UDP (27314-27340)` (oder aktualisiert bestehende Regeln via `Set-NetFirewallRule`) jetzt für **`Private,Public`** an, sodass Partner-PCs mit Windows-Standardprofil *Öffentlich* nicht blockiert werden.
- **Voller `1.0.2.1`-Engine-, Rotations- & YSC-Native-Audit (`plugin/game.*`, `plugin/shared.*`, `plugin/shops.cpp`, `plugin/vehowner.cpp`, `plugin/gestures.cpp`, `plugin/interaction.cpp`, `plugin/viewport_proj.cpp`, `plugin/robbery.cpp`, `plugin/ghost.cpp`, `plugin/card_phonetrade.cpp`, `tools/audit-natives.py`, `tools/install.ps1`, `tests/coretest.cpp`):**
  - **Echte Rad/Deg-Rotationskonvertierung (`rotRadToDeg` / `rotDegToRad` / `std::remainder(..., 360.f)`):** Korrigiert `GET_ENTITY_ROTATION` / `SET_ENTITY_ROTATION`, `safe_ecs`-Snapshots, `spawnVehicle` / `spawnPersonalVehicle` sowie `yawDiff` auf konsistente Radiant↔Grad-Umrechnung inkl. sauberem `±180°`-Wrap (`coretest.cpp`).
  - **Fehl-Alias `IS_PED_DUCKING` (`0x4A3A181499F79EF6`) entfernt & geblacklistet:** Enttarnt als `_IS_PED_EFFECT_ACTIVE` (`0x04BD0260 -> 0x02DBE800`); verhindert falsches Ducken bei aktiven Ped-Effekten.
  - **`GET_CLOSEST_OBJECT_OF_TYPE`-ABI-Fix (`0xB6C9BC961EBC05DD`) & `477 / 477` YSC-Native-Prüfung:** Ruft `GET_CLOSEST_OBJECT_OF_TYPE` sicher über `lh::invoke<Entity>(..., Vector3, ..., uint64_t)` auf; `tools/audit-natives.py` gleicht jetzt jeden genutzten Hash hart gegen `ysc-confirmed-natives-1.0.2.1.json` ab (**`477 / 477`** bestätigt!).
  - **VODKA `getGameBase()` für `S14`-GXT-Hook & `grcViewport`-Namensschild:** `verifiedGameBaseInteraction()` und `verifiedGameBase()` nutzen unter VODKA `getGameBase()` (`larp-image-*.dll`) statt `GetModuleHandleW(nullptr)` (`larp.exe`).
  - **Weitere Audit-Fixes:** `RobberyController` mit `alignas(16)` + `activeLocalPlayerId()`, `damage_.reset(...)` in `Ghost::stop()`, Tab-0-*Senden*-Klick (`phoneTab0Row_ = 3`) in `card_phonetrade.cpp`, vollständige `i18n.de`-Prüfung und `--strict-abi` in `tools/install.ps1`.
- **`S14`-Fokus-Bar & ruhiges Grüßen (`plugin/gxt_hook.*`, `plugin/interaction.*`, `plugin/gestures.*`, `plugin/ghost.cpp`, `plugin/main.cpp`, `plugin/view.h`):**
  - Dynamische globale Unterdrückung störender Vanille-Prompt-Labels (`globalSuppressedHashes_`), saubere `(A)`/`(X)`-Routing-Bits (`nativeSlot0Pressed`/`nativeSlot1Pressed`) in `interaction.cpp` sowie `GestureReader::handsUp(now, allowWhileLockon)` für stilles unbewaffnetes Grüßen im `LT`/`RMB`-Fokus.
- **Version, Discord RPC, F4-Menü & Verifikation (`0.17.0`, `kLinkVersion = 0x001100` — beide PCs auf `0.17.0` aktualisieren!):**
  - `kLinkVersion = 0x001100` (`0.17.0`), `core/src/discord.cpp` (`v0.17`), `plugin/card.cpp` (`kVersion = L"0.17.0"`, Kompatibilitätshinweis `0.17.x`, `K::ReleaseNotes`), `manifests/LuzLink.luz.json` (`18` Seiten, `436` `i18n.de`-Keys), `tests/*`, `tools/*` & [`.github/release-notes/v0.17.0.md`](.github/release-notes/v0.17.0.md).
  - `build\Release\coretest.exe`: **`8.346 passed, 0 failed`** (`2.219.520` B).
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.305.408` B), `pass manifest` — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`477 / 477` YSC-bestätigte Unique Hashes über `82` Dateien (`1.454` Call-Sites + `450` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle `34 / 34` `tools/test-*.py` (`build`, `fakepeer.exe` `1.173.504` B):** **`34 / 34 ALL PASSED` (`0 failed`)**.
  - **Pakete (`dist/`, inkl. gebündelter `LuzHook.dll` `2.203.136` B):** `LuzLink-v0.17.0-win64.zip` (SHA-256 in `SHA256SUMS.txt` auf Release `v0.17.0`), `LuzLink-v0.17.0-component-win64.zip` & `LuzLink.asi` (`4.305.408` B).

## LuzLink 0.16.2 · S8-Story-Koop-Härtung: deterministischer `flowDigest`, echte Save-Rückkehr & Solo-/Checkpoint-Schutz (Protokoll 5, 2026-12-13)

- **`S8` Story-Koop & Gast-Spielstand-Rückkehr ([`core/include/luzlink/storycoop.h`](core/include/luzlink/storycoop.h), [`core/src/storycoop.cpp`](core/src/storycoop.cpp), [`plugin/storycoop.cpp`](plugin/storycoop.cpp), [`plugin/storycoop.h`](plugin/storycoop.h), [`plugin/mission.cpp`](plugin/mission.cpp), [`plugin/worldstate.cpp`](plugin/worldstate.cpp), [`tests/storycoop.inc`](tests/storycoop.inc)):**
  - **Deterministischer ASLR-/Heap-freier `flowDigest` (`computeFlowDigestFromOutput`):** Parst `flowRun("active 1024")` und `flowRun("finished 4096")`, ignoriert ASLR-/Heap-Header und gekürzte Tabellen-Auszüge (`(listed ...`) und hasht ausschließlich deduplizierte, sortierte 8-stellige Hex-Node-IDs (FNV-1a), sodass zwei PCs auf demselben Speicherstand denselben `flowDigest` liefern (auch gemeinsam genutzt durch `MissionController` & `WorldStateController`).
  - **Echte Gast-Save-Rückkehr (`querySavesPath`, `findNewestBackupName`, `queryNewestBackupForReason`):** Behebt die `getSavesPath`-ABI-Signatur auf `int (*)(char*, int)` (`4096` B Puffer) und löst über `getSaveBackups()` gezielt den neuesten zeitgestempelten Backup-Ordnernamen für `before-luzlink-coop-activate` bzw. `before-luzlink-story` auf (inkl. Pfad-Traversal-Schutz), sodass `savesRestore(...)` beim Verlassen oder Crash-Recovery zuverlässig greift.
  - **`S8.8` Checkpoint-Geschwindigkeitsschutz (`shouldTriggerCheckpointTeleport`):** Erhöht den Schwellenwert auf `> 120 m` innerhalb `0 < dt <= 2000 ms` bei `> 160 m/s` — verhindert Fehlauslösungen durch Autobahnfahrten oder `> 2 s`-Frame-Ruckler.
  - **`S8.9` Solo-Missions-Erkennung (`shouldDetectAutoSoloMission` & `PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE` `0x11826210DD9800F0`):** Verfolgt den Vor-Missions-Status der zweiten Hauptfigur, sodass ein bereits im frühen Story-Abschnitt geparkter Partner nicht fälschlich den Solo-Zuschauermodus auslöst.
  - **`syncObjectiveBlips()`-Script-Thread-Guard:** Schützt `kOverrideBlipColour` zusätzlich per `ecs::hasScriptThreadTable()`.
- **Preflight-Backup-Pfad ([`plugin/preflight.cpp`](plugin/preflight.cpp)):**
  - Durchsucht `mods\Luz\saves` (statt `mods\Luz\backups`) gezielt nach Unterordnern für die Vorab-Checkliste.
- **Version, F4-Menü & Verifikation (`0.16.2`, `kLinkVersion = 0x001002`, abwärtskompatibel zu `0.16.0` / `0.16.1`):**
  - Version & F4-`K::ReleaseNotes` auf **`0.16.2`** aktualisiert (`compat.h`, `plugin/main.cpp`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`, `tests/resync.inc`, `tests/preflight.inc`, `tools/package.ps1`, `tools/dist/*.cmd`, `tools/release.py`, [`.github/release-notes/v0.16.2.md`](.github/release-notes/v0.16.2.md)).
  - `build\Release\coretest.exe`: **`8.344 passed, 0 failed`** (`2.216.960` B).
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.295.168` B), `pass manifest` (`18` Seiten, `436` `i18n.de`-Keys) — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`478` Unique Hashes über `82` Dateien (`1.449` Call-Sites + `449` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle 34 `tools/test-*.py` (`build`, `fakepeer.exe` `1.173.504` B):** **`34 / 34 ALL PASSED` in einem einzigen Sammel-Durchlauf (`0 failed`)**.
  - **Pakete (`dist/`, inkl. gebündelter `LuzHook.dll` `2.203.136` B):** `LuzLink-v0.16.2-win64.zip` (SHA-256 in `SHA256SUMS.txt` auf Release `v0.16.2`), `LuzLink-v0.16.2-component-win64.zip` & `LuzLink.asi` (`4.295.168` B).

## LuzLink 0.16.1 · Flimmerfreie `TALK`/`TAUNT`-Prompts (`S14`), `S15`-Fäuste-Filter & `fakepeer`-Echo-Sturm-Fix (Protokoll 5, 2026-12-13)

- **`S14` Flimmerfreie native `TALK`/`TAUNT`-Fokus-Prompts ([`plugin/interaction.h`](plugin/interaction.h), [`plugin/interaction.cpp`](plugin/interaction.cpp)):**
  - Tickweises `PAD::DISABLE_CONTROL_ACTION(0, kHashLockonPos/Neg, TRUE)` entfernt, da GTA VI die nativen Prompt-Zeilen sonst jeden Tick versteckt und zwischen `~25 Hz`-Skript-Ticks flimmern ließ.
  - Gepinnte Live-GXT-Hashes **`0xE1F742F4`** (*„Talk“*) & **`0x5BFB936A`** (*„Taunt“*) in `GxtTextHook` (`O(1)`-Ersetzung plus String-Matching-Fallback), explizites `_UI_PROMPT_SET_STANDARD_MODE` / `_UI_PROMPT_SET_PRIORITY(2)` / `_UI_PROMPT_SET_ENABLED` / `_UI_PROMPT_SET_VISIBLE` sowie `600 ms`-Debounce-Fenster für `STOP_CURRENT_PLAYING_AMBIENT_SPEECH` auf Spieler & Partner-Ped.
- **`S15` Handy-Brücke Live-Fixes ([`plugin/phonetrade.cpp`](plugin/phonetrade.cpp)):**
  - Filtert GTA VI `1.0.2.1` „Unarmed/Fäuste“ (**`0x5595784F`** plus dynamisches `_GET_DEFAULT_UNARMED_WEAPON_HASH`) zuverlässig aus dem übertragbaren Waffen-Inventar heraus und ergänzt Übergangslogs (`LuzLink S15: phone active=...`) in `LuzHook.log`.
- **Test-Infrastruktur ([`tools/fakepeer.cpp`](tools/fakepeer.cpp)):**
  - Loopback-Echo-Bypass um alle geskripteten Zwei-Prozess-Szenarien (`damage`, `melee`, `downed`, `reload`, `chat`, `interaction`, `mapui`, `phonetrade`) erweitert — verhindert `~105.000`-Paket/s-Echo-Stürme (`test-damage.py` nun **3/3× in Folge `ALL PASSED`**).
- **Version, F4-Menü & Verifikation (`0.16.1`, `kLinkVersion = 0x001001`, abwärtskompatibel zu `0.16.0`):**
  - Version & F4-`K::ReleaseNotes` auf **`0.16.1`** aktualisiert (`compat.h`, `plugin/main.cpp`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`, `tests/resync.inc`, `tests/preflight.inc`, `tools/package.ps1`, `tools/dist/*.cmd`, `tools/release.py`, [`.github/release-notes/v0.16.1.md`](.github/release-notes/v0.16.1.md)).
  - `build\Release\coretest.exe`: **`8.330 passed, 0 failed`** (`2.204.672` B).
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.282.368` B), `pass manifest` (`18` Seiten, `436` `i18n.de`-Keys) — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`478` Unique Hashes über `82` Dateien (`1.448` Call-Sites + `448` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **Alle 34 `tools/test-*.py` (`build`, `fakepeer.exe` `1.173.504` B):** **`33 / 34`** im Sammel-Durchlauf (inkl. `test-damage.py`, `test-interaction.py`, `test-phonetrade.py`; einmaliges ungeseedetes `--loss 10`-Rennen in `test-presence.py`), **`test-presence.py` im unmittelbaren Nachlauf `ALL PASSED`**, plus **`3 / 3`** in-Folge-Passes in `test-damage.py`.
  - **Pakete (`dist/`, inkl. gebündelter `LuzHook.dll` `2.203.136` B):** `LuzLink-v0.16.1-win64.zip` (SHA-256 in `SHA256SUMS.txt` auf Release `v0.16.1`), `LuzLink-v0.16.1-component-win64.zip` & `LuzLink.asi` (`4.282.368` B).

## LuzLink 0.16.0 · S15 In-Game-Handy-App, `BuckMe Koop`, Cross-Save-Handelsbrücke & 1.0.2.1-ABI-Fixes (Protokoll 5, 2026-12-13)

- **Version & Release-Doku im Spiel & Repo (`0.16.0`, `kLinkVersion = 0x001000`):**
  - Versionssprung von `0.15.0` auf **`0.16.0`** über `compat.h` (`0x001000`), `core/src/discord.cpp` (`v0.16`), `plugin/main.cpp`, `plugin/card.cpp` (`kVersion = L"0.16.0"` + aktualisierte F4-`K::ReleaseNotes`), `manifests/LuzLink.luz.json` (`18` Seiten, `436` `i18n.de`-Keys), `tests/resync.inc` & `tests/preflight.inc`, `tools/package.ps1`, `tools/dist/Install-LuzLink.cmd` / `Update-LuzLink.cmd`, `tools/release.py` und [`.github/release-notes/v0.16.0.md`](.github/release-notes/v0.16.0.md).
  - **CI-Kompatibilität (`plugin/phonetrade.cpp`):** `WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT` & `WEAPON::SET_AMMO_IN_CLIP` über `lh::invoke<BOOL>(...)` direkt per korrigiertem 16-Byte-`Guid*`-ABI aufgerufen (`GetProcAddress` für alle neuen `LuzHook`-/`LuzMenu`-Exporte), sodass der GitHub-Actions-Build auch gegen `acuteflower/luz` `main` sauber baut.
- **Vollabnahme auf finalem Release-Build (`build/`, MSVC Release, inkl. neu gebautem `..\luzhook\build\Release`):**
  - `..\luzhook\build\Release`: `selftest.exe`, `reloadtest.exe` & `luz/coretest.exe` alle **`PASS`** (`LuzHook.dll` `2.203.136` B inkl. S15-Exporten & `textOverride*`).
  - `LuzLink` `coretest.exe`: **`8.330 passed, 0 failed`** (`2.204.672` B).
  - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.280.832` B), `pass manifest` (`18` Seiten, `436` `i18n.de`-Keys) — `all passed`**.
  - `tools/audit-natives.py --strict-abi`: **`474` Unique Hashes über `82` Plugin-Dateien (`1.443` Call-Sites + `445` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - **2-Prozess-UDP-Suiten (`tools/test-*.py` gegen `build`, `fakepeer.exe` `1.174.016` B, `34` Suiten):** Erstlauf `33 / 34` bestanden (`test-phonetrade.py` Clean LAN + 30 % Loss `ALL PASSED`; `test-damage.py` mit einmaligem Timing-Rennen in `damage_npc_and_ff_lan`), im unmittelbaren Nachlauf **`test-damage.py` komplett `ALL PASSED`** (damit alle `34` Suiten bestätigt).
  - **Verteilpakete (`tools/package.ps1 -Version 0.16.0 -BuildDir build`, inkl. gebündelter `LuzHook.dll` `2.203.136` B):**
    - `LuzLink-v0.16.0-win64.zip` (`~2,66 MB`, SHA-256 in `SHA256SUMS.txt` auf GitHub Release `v0.16.0`)
    - `LuzLink-v0.16.0-component-win64.zip` (`1.872.783` B · SHA-256 `8126ae4e3e75647707ec6ff92abb4c426af9543bfb989e8d65296b09f2ac3b5d`)
    - `LuzLink.asi` (`4.280.832` B · SHA-256 `318a3da3d9f5ba22aa455f547cc91bf312045d96e88de0999b26cf4c5365e205`)

### Enthaltene Säule-15-Entwicklung (`0.16.0`)

### S15 · In-Game-Handy, `BuckMe`-Koop, Cross-Save-Handelsbrücke & LuzLink/LuzMenu im Handy (`build/s15` + `..\luzhook\build\s15`, 2026-12-13)

- **Phase-1-Tiefenanalyse & RAGE-9-YSC-Entschlüsselung (`1.0.2.1`, Build `1794606036`):**
  ([`docs/research/handy.md`](docs/research/handy.md), [`docs/research/ysc-natives-1.0.2.1.md`](docs/research/ysc-natives-1.0.2.1.md), [`docs/research/ysc-confirmed-natives-1.0.2.1.json`](docs/research/ysc-confirmed-natives-1.0.2.1.json)):
  - Vollständige Entschlüsselung aller `746/746` `.ysc`-Skripte (`story000_script.rpf` + `script.rpf`) inkl. RAGE-9-VM-v89-Opcode-/Operanden-Chiffre und Extraktion von **`6.797` YSC-bestätigten Native-RVAs** (`0` Abweichungen zur DB).
  - Nachweis der `fwui`-DataBinding-Swiss-Table `g_uiBindingRoots` (`game+0x09E24948`: `UiHomeScreenApp` `0x5AF9E133`, `UiPaymentApp` / BuckMe `0xAFA5C049`, `UiCellphoneApplicationBase` `0xDBC891B6`) sowie der getrennten `currency_cash`-Container `bank_checking` (`0x33D93B8C`) vs. `pocket` (`0x7B78A969`).
- **Companion-Fixes & Exporte in `LuzHook` + `LuzMenu` (`..\luzhook\build\s15`):**
  - **Zwei echte 1.0.2.1-ABI-Bugs behoben** (`natives-1794606036.json`, `sdk/inc/natives.h`, `src/native_table.inc` + Live-Crash-Fix in [`plugin/game.cpp`](plugin/game.cpp)): `WEAPON::SET_AMMO_IN_CLIP` (`0x29A34B68232D56CB`, erwartet 16-Byte-`Guid*` statt 32-Bit-Hash) und `WEAPON::GET_PED_WEAPON_GUID_AT_ATTACH_POINT` (`0xA71ADD9A96D61DDE`, Arg 1 = 64-Bit-`outGuid*`, Arg 2 = `int attachPoint`). Alle S15-Natives auf `verified-high` hochgestuft.
  - Neue O(1)-Exporte in `LuzHook.dll` (`src/cash.cpp`, `sdk/inc/main.h`): `getStoryCashSplit`, `setStoryCashSlot`, `addStoryCashSlot`, `getUiBindingRoot`, `isUiBindingRootActive` (rein lesend unter SEH, 0 `VirtualQuery` in Ticks, `selftest.exe` `6/6` Patterns `PASS`).
  - Optionale dynamische Exporte in `LuzMenu.asi` (`luz/src/plugin/luzmenu.cpp`): `luzMenuIsOpen`, `luzMenuToggle`, `luzMenuSetOpen` (von `LuzLink.asi` rein optional über `GetProcAddress` aufgerufen).
- **S15.1–S15.6 Protokoll, Anti-Dupe-Escrow & Hybrid-C+D-Smartphone-App (`Ev::PhoneTrade = 34`, Port `27340`, `[phonetrade]`):**
  ([`core/include/luzlink/phonetrade.h`](core/include/luzlink/phonetrade.h), [`core/src/phonetrade.cpp`](core/src/phonetrade.cpp), [`plugin/phonetrade.h`](plugin/phonetrade.h), [`plugin/phonetrade.cpp`](plugin/phonetrade.cpp), [`plugin/card_phonetrade.cpp`](plugin/card_phonetrade.cpp), [`core/include/luzlink/diag.h`](core/include/luzlink/diag.h), [`core/src/diag.cpp`](core/src/diag.cpp), [`manifests/LuzLink.luz.json`](manifests/LuzLink.luz.json), [`tools/fakepeer.cpp`](tools/fakepeer.cpp), [`tools/test-phonetrade.py`](tools/test-phonetrade.py), [`tools/dist/Uninstall-LuzLink.cmd`](tools/dist/Uninstall-LuzLink.cmd)):
  - **2-Kachel-Handy-Dock (`LuzLink` mit rotem Live-Badge + `LuzMenu`)**, violettes **`BuckMe Koop`-Schnellbanner** im nativen `BuckMe` sowie **3-Tab-`luzui`-Smartphone-App** (*BuckMe*, *Waffen & Munition*, *Partner & Menüs* inkl. `F4` & `LuzMenu` `F2`) mit sauberer `blockGameInput`-Sperre.
  - **Geld-, Waffen-, Aufsatz- & Munitions-Handel:** Kartenweites `BuckMe` mit automatischem `$0`-Konto→Bargeld-Fallback, Nahbereichs-Bargeld & -Waffen (`6 m` oder gleiches Fahrzeug, `0 m` = überall), vollständige Aufsatz-Übertragung über `_INVENTORY_GET_INVENTORY_ITEM_CHILD` + `_ADD_WEAPON_OBJECT_COMPONENTS`, 2-Tick-Grant außerhalb `netLock_`, 256er-Anti-Dupe-Ring, Timeout-/Decline-/Disconnect-Rollback und persistentes CRC32-Crash-Recovery-Ledger (`phonetrade_ledger.bin`).
  - **Firewall-Konsistenz:** `Uninstall-LuzLink.cmd` auf `27314-27340` angeglichen (passend zu `Install-LuzLink.cmd`).
- **Verifikation (`build/s15`, isoliert nach `S12.9`, kein Live-Überschreiben):**
  - `..\luzhook\build\s15\Release\selftest.exe`: **`PASS`** (`6 of 6 engine patterns resolved`, `6820` Natives).
  - `tools/test.ps1 -BuildDir build/s15`: **`pass coretest` (`8.330 passed, 0 failed`), `pass LuzLink.asi`, `pass manifest` (`18` Seiten, `436` `i18n.de`-Schlüssel, `0` fehlend) — `all passed`**.
  - `python -I tools/test-phonetrade.py build/s15`: **Clean LAN + 30 % Loss / 30 ms Lag (`ev_phonetrade_in/out` CSV) — `ALL PASSED`** (sowie `test-mapui.py build/s15` `ALL PASSED`).
  - `python -I tools/audit-natives.py --strict-abi`: **`474` Unique Hashes (`82` Dateien) · `0` Unresolved, `0` Blacklist, `0` Source ABI Warnings**.

## LuzLink 0.15.0 · Fokus-Menü, Karten-UI, Vorab-Checkliste, 256-Entity-Performance & Release-Doku im F4-Menü (Protokoll 5, 2026-12-13)

- **Version & Release-Doku im Spiel & Repo (`0.15.0`, `kLinkVersion = 0x000F00`):**
  - Versionssprung von `0.14.0` auf **`0.15.0`** über `compat.h` (`0x000F00`), `plugin/main.cpp`, `plugin/card.cpp` (`kVersion = L"0.15.0"`), Discord-Rich-Presence-Tooltip (`v0.15`), `manifests/LuzLink.luz.json`, `tools/package.ps1`, `Install-LuzLink.cmd` / `Update-LuzLink.cmd` (`UDP 27314-27340`) und `tools/release.py` (`prerelease` + `.github/release-notes/v0.15.0.md`).
  - **Release-Hinweise direkt im F4-Menü (`K::ReleaseNotes` unter Tab 1 „Verbindung“):** Zeigt `LuzLink 0.15.0`, `kLinkVersion`, alle Kern-Neuerungen (S14-Fokusmenü + GXT-Hook, S16 Karten-UI + Dual-Wegpunkte, Vorab-Checkliste, 256-Entity-Perf + `OV-24..27`), die geprüften Testzähler sowie mit `Enter` das direkte Kopieren des GitHub-Release-Links in die Zwischenablage.
  - **Vollabnahme auf finalem Release-Build (`build/`, MSVC Release):**
    - `coretest.exe`: **`8.221 passed, 0 failed`** (`2.144.768` B).
    - `tools/test.ps1 -BuildDir build`: **`pass coretest`, `pass LuzLink.asi` (`4.076.544` B), `pass manifest` (`419` `i18n.de`-Schlüssel) — `all passed`**.
    - `tools/audit-natives.py`: **`464` Unique Hashes über `79` Plugin-Dateien (`1.403` Call-Sites + `407` `nativeExists`) — `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
    - **Alle 33 2-Prozess-UDP-Testsuiten (`tools/test-*.py` gegen `build`, `fakepeer.exe` `1.138.688` B):** **`33 / 33 passed, 0 failed`**!
    - **Verteilpakete (`tools/package.ps1 -Version 0.15.0 -BuildDir build`, inkl. gebündelter `LuzHook.dll` `2.200.064` B):**
      - `LuzLink-v0.15.0-win64.zip` (`2.572.334` B · SHA-256 `45278cbf4d51d96a03301d79c13e2cf40864664f6b80d77f25860df7b8e019c7`)
      - `LuzLink-v0.15.0-component-win64.zip` (`1.785.229` B · SHA-256 `a4b0538dd08254a030b22e5d33e00db3abfbdb44665e26ec250db55e8b95619b`)
      - `LuzLink.asi` (`4.076.544` B · SHA-256 `a99ec51d0269326ee993666436d7cf478cbf48c42763c20031d3e041186a1b2a`)

### Enthaltene Einzeländerungen seit `0.14.0`

### Natives GTA-VI-Interaktionsmenü (GXT-Hook `TALK`/`TAUNT` + `_UI_PROMPT_*`), MapUI-HUD-Fix & Partner-Karten-Blip (`build/s14_hud` + `LuzHook.dll`, 2026-12-13)

- **KRITISCHER FIX · Verschwundenes Koop-HUD & Partner-Kopfschild (`plugin/mapui.cpp`, `plugin/card_mapui.cpp`):**
  - `MapUiProbe::sample()` hatte `0x9099ABE4` auch bei laufendem Skript-Fiber (`!gamePaused`) als offene Pause-Karte gewertet und `pauseMapHideHud_` im normalen Spiel dauerhaft auf `true` gesetzt (komplettes Koop-HUD & Kopfschild ausgeblendet + falsche Karten-Klicks bei LMB). `mapOpen` ist ab sofort bei aktivem Skript-Fiber zwingend `false` und lernt die Live-Gameplay-Baseline sauber mit.
- **Echte native GTA-VI-Ersetzung für `TALK` & `TAUNT` + zusätzliche `_UI_PROMPT_*`-Zeilen**
  ([`..\luzhook\src\text.cpp`](..\luzhook\src\text.cpp), [`..\luzhook\sdk\inc\main.h`](..\luzhook\sdk\inc\main.h),
  [`plugin/gxt_hook.h`](plugin/gxt_hook.h), [`plugin/gxt_hook.cpp`](plugin/gxt_hook.cpp),
  [`plugin/interaction.cpp`](plugin/interaction.cpp), [`plugin/card.cpp`](plugin/card.cpp), [`plugin/main.cpp`](plugin/main.cpp)):
  - Neuer heiß-reload-sicherer **GXT-Text-Hook** (`0x015047C0` `CTextObject::GetString` + `0x0375D280` `LookupGxtText`) als SDK-Export in `LuzHook.dll` (`textOverrideInit/SetHash/SetMatch/SetActive/Clear`, automatisch geleert in `reloadPlugins()`) **plus** automatischer lokaler MinHook-Fallback in `LuzLink.asi` (sauber ausgehängt in `onScriptGone` / `DllMain`), damit er sofort nach `Einfg`-Reload funktioniert.
  - Automatische Erkennung von `TALK`/`REDEN`/`TAUNT`/`PROVOZIEREN` direkt am Rückgabe-String (ohne manuelles Hash-Ablesen) — **nur solange die Partner-Puppe anvisiert wird**: ersetzt nativ Texte (`CHARAKTER TAUSCHEN`, `GRÜSSEN / SPRUCH`), fängt die Lockon-Eingaben (`INPUT_INTERACT_LOCKON_POS` `0xF63A17F9` & `INPUT_INTERACT_LOCKON_NEG` `0x26A18F47`) ab und unterdrückt Vanilla-Beleidigungen (`DISABLE_CONTROL_ACTION` + `_DEBOUNCE_CONTROL_ACTION` + `STOP_CURRENT_PLAYING_AMBIENT_SPEECH`).
  - Registriert zusätzlich Slot 3 & 4 (`500 $ GEBEN`, `WEITERE (1/2)` / `BEGLEITER`) als echte native `_UI_PROMPT_*`-Zeilen über die synthetischen GXT-Hashes `0x7A4C0001`/`0x7A4C0002` und blendet im aktiven nativen Modus das Luz-HUD-Overlay zu Fuß komplett aus (im gemeinsamen Auto bleibt die schmale 1-Zeilen-Pille; in F4 jederzeit auf `Native-Anchor (luzui)` umschaltbar).
- **Partner-Karten-Blip: echter Partnername statt `"Objective"` & Buddy-/Spieler-Stil**
  ([`plugin/comms.h`](plugin/comms.h), [`plugin/comms.cpp`](plugin/comms.cpp), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`docs/research/blips.md`](docs/research/blips.md)):
  - Setzt über `_UNNAMED::_SET_BLIP_LABEL_KEY` (`0xDDBB343E2839E45E`) + `GxtTextHook` (`0x7A4C0010` / `0x7A4C0011`) den echten Namen des Partners (z. B. `Jason (fakepeer)` bzw. `Wegpunkt · Jason`) statt `"Objective"`.
  - Prüft `[base + 0x999AA00]` (`0x013CAC80`) sicher unter SEH auf `blip_style_buddy` (`0x811F9939`) / `blip_style_mp_player` / `blip_style_player` (mit garantiertem Fallback `0x1857A152`) und wendet zusätzlich `MAP::BLIP_ADD_MODIFIER` + `MAP::_BLIP_OVERRIDE_COLOUR` in der Rollenfarbe an.

## S14/HUD-Überarbeitung · Luz-HUD-Interaktionsmenü (streng beim Anvisieren + `TALK`/`TAUNT`-Unterdrückung) & Null-Lag-Partner-Kopfschild (`build/s14_hud`, 2026-12-13)

- **Echte Engine-Prüfung & saubere Unterdrückung von GTA VI `TALK`/`TAUNT` auf der Partner-Puppe**
  ([Forschungsnachtrag](docs/research/interaktionen.md) · [`plugin/interaction.h`](plugin/interaction.h),
  [`plugin/interaction.cpp`](plugin/interaction.cpp), [`core/include/luzlink/interaction.h`](core/include/luzlink/interaction.h),
  [`core/src/interaction.cpp`](core/src/interaction.cpp), [`plugin/main.cpp`](plugin/main.cpp)):
  - Disassembly-Beweis an `game_scarlett_master.exe` (`1.0.2.1` Build `1794606036`): `HUD::UI_PROMPT_SET_TEXT` akzeptiert ausschließlich vorregistrierte 32-Bit-GXT-Hashes (kein `VAR_STRING`/Literal-Native; Direktaufrufe in den internen Pool `0x8FDCA48` sind nicht `Einfg`-Hot-Reload-sicher), und `_UI_PROMPT_SET_CONTROL_ACTION` kennt nur feste GTA-`INPUT_*`-Actions.
  - Der frühere falsche RDR2-Hash `0xA65EBAB4` wurde durch die in `1.0.2.1` verifizierten Lockon-Hashes (`0x26A18F47` `INPUT_INTERACT_LOCKON_NEG`, `0xF63A17F9` `INPUT_INTERACT_LOCKON_POS`, `0x9FA5AD07` `INPUT_INTERACT_LOCKON_ROB`) sowie lesendes SEH-Auslesen der aktiven Prompts in `CInteractionManager` (`[image+0xA9B3E18]`, `0x040480` / `0x04F9FED0`) ersetzt: Sobald der Spieler die Partner-Puppe anvisiert, werden Vanilla-`TALK`/`TAUNT` über `PLAYER::_MODIFY_PLAYER_UI_PROMPT_FOR_PED` + zeitlich gekapseltes `PLAYER::_MODIFY_PLAYER_UI_PROMPT` (`0x0F91BE31F8AE2B9E`) ausgeblendet und beim Loslassen / Verlassen / `Einfg`-Reload garantiert wiederhergestellt.
  - **Strenges Anvisieren (`RMB` / `LT`):** Der ungefragte Nahbereichs-Fallback (`gazeFocus`) wurde entfernt — zu Fuß blendet das Menü nun ausschließlich beim aktiven Anvisieren (`GET_PLAYER_INTERACTION_TARGET_ENTITY == puppet` bzw. gehaltenes `RMB`/`LT`) weich ein.
  - **Schlanke 1-Zeilen-Auto-Pille (`compactVehicleBar`):** Im gemeinsamen Fahrzeug erscheint statt einer 4-zeiligen Box eine kompakte einzeilige Luz-HUD-Pille (`[T] Fahrersitz (halten) · [G] Türen · [Q] Ping`).
- **Luz-HUD-Design & weiches Ein-/Ausblenden ([`plugin/card.h`](plugin/card.h), [`plugin/card.cpp`](plugin/card.cpp)):**
  - Dunkles Indigo-Glas (`0x171427`), Lavendel-Rahmen (`0xF5DFFF`), charakteristische **Luz Pink→Aqua-Verlaufskante**, `J`/`L`-Rollen-Badge, 24-Segment-Haltering und kubisches Ease-Out-Fade + leichtes Slide-In (`170 ms` rein / `140 ms` raus). Sitzt bei unterdrücktem `TALK`/`TAUNT` bündig über dem `JASON`-Anker unten rechts (ohne Überlappung).
- **Flüssiges Null-Lag-Kopfschild über dem Partner (Live-Render-Thread-Kameraprojektion, 0,00 ms Skript-Fiber-Last)**
  ([`core/include/luzlink/viewport.h`](core/include/luzlink/viewport.h), [`core/src/viewport.cpp`](core/src/viewport.cpp),
  [`plugin/viewport_proj.h`](plugin/viewport_proj.h), [`plugin/viewport_proj.cpp`](plugin/viewport_proj.cpp),
  [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp),
  [`plugin/view.h`](plugin/view.h), [`plugin/card_comms.cpp`](plugin/card_comms.cpp)):
  - Projiziert die aktuelle 3D-Kopfposition des Partners (direkt aus `CEntity+0x70` mit `32,0 m`-Sektor-Entpackung aus `0x04DC3790`, abgesichert gegen alte Zeiger) auf **jedem einzelnen D2D1-Present-Frame** durch GTA VIs Live-GPU-`grcViewport` (`[image+0xA94D9F0] + 0x10`, `0x04F1D350` + `0x99FECF8/FC`, kein `VirtualQuery`, keine Natives) — kein ~50-ms-Nachziehen mehr beim schnellen Umschauen! Dieselbe Live-Projektion glättet auch 3D-Welt-Pings.
  - Kompaktes Luz-HUD-Kopfschild: Pink→Aqua-Akzentlinie, kleiner `J`/`L`-Rollenpunkt, Name + Live-Distanz, schlanke HP-/Rüstungsleiste, sanfte Entfernungs-Skalierung (`1,0x → 0,78x`) und weiches Rand-Fading.
- **Verifikation (`build/s14_hud`):** `coretest: 8221 passed, 0 failed` (inkl. neuer Viewport-/Sektor-/Strict-Focus-Tests in [`tests/interaction.inc`](tests/interaction.inc)), `tools/test.ps1 -BuildDir build/s14_hud` (`all passed`), `tools/audit-natives.py` (`459` Hashes · `0 Unresolved`, `0 Blacklist`, `0 ABI warnings`), `test-interaction.py` & `test-companion.py` alle grün.

## High-Density Shared World (`64`/`96` Ambient · `256`/Seite) & Lock-Free Direct-ECS Spike-Elimination (`build/hardening` + `build`, 2026-12-13)

- **Sofortige Beseitigung der `shared`- (`12,99 ms`) & `send`- (`4,09 ms`) Lag-Spitzen ohne Spiel-Neustart (`VirtualQuery`-Bypass):**
  ([`plugin/appearance.cpp`](plugin/appearance.cpp), [`plugin/shared.cpp`](plugin/shared.cpp)):
  - Ursache im Live-Spiel: Eine ältere geladene `LuzHook.dll` (vor `OV-26b`) nutzte bei `getPedOutfitKits` (42 Slots), `getVehicleModItems` (32 Slots) und `getNearbyEntities` weiterhin `VirtualQuery`-Einzelprüfungen (`33–43` Kernel-Syscalls pro Aufruf → `4–13 ms` Frame-Spikes).
  - `LuzLink.asi` umgeht diese Alt-Exporte jetzt direkt mit eigenen **Bulk-SEH-`safeRead`-Lesern** (`fallbackGetPedOutfitKits`, `fallbackGetVehicleModItems`, `fallbackGetNearbyEntities` mit genau 1 strukturiertem SEH-Block-Read statt Dutzender Kernel-Calls), sodass der Fix sofort nach `Einfg`-Hot-Reload greift. Hintergrund-Re-Read der eigenen Ped-Kits auf `15 s` gedrosselt (bei Modellwechsel oder Force-Sync weiterhin sofort).
- **Lock-Free Direct-ECS-Turbo (`1.0.2.1`, Build `1794606036`) & 16-Slice Swiss-Table World-Scanner:**
  ([`plugin/safe_ecs.h`](plugin/safe_ecs.h), [`plugin/shared.h`](plugin/shared.h), [`plugin/shared.cpp`](plugin/shared.cpp)):
  - Alle `CEntity`-Offsets offline im Disassembly von `game_scarlett_master.exe` verifiziert (`+0x20/+0x5C` → `[0x76D5CC0/C98/CA0]+0x60` 64-Bit-ModelHash, `+0x30` EntityType, `+0x40..0x6F` Rotationsmatrix in Radiant passend zu `GET_ENTITY_ROTATION(..., 2)`, `+0x70..0x7F` Sektor-Weltposition mit `32.0f`-Skala, `+0x9C` ECS-ID, `+0xE8` `isMission` & `popType`-LUT `[0x6536C64]`).
  - `safeEntityPtr()` auf einen O(1) 512-Slot 2-Way-Cache umgestellt (`invalidateEntityPtr()` / `safeEntityPtrFresh()`).
  - Neuer 16-Slice **`SwissWorldScanner`** auf `[0x7445E40 / 0x7445E48]` (bis zu `160` Fahrzeuge + `160` Peds pro Durchlauf ohne das 32-Entity-Limit von `GET_PED_NEARBY_*` und mit **0** Spinlock-Natives `[0x0AAD44E0]`), plus automatischem Native-Fallback auf anderen Spielversionen.
  - `SharedWorld::readFrame()`, `exists()`, `position()`, `modelOfFast()` und `isProtected()` lesen lockfrei direkt aus `CEntity*`; bis zu `24` Owned-Entities/Tick lockfrei (`16`/`10` unter Governor-Last), `kMaxSlowFlagsPerTick = 4` für seltene Native-Flags (Sirene/Lichter/Türen).
- **Massiv erhöhte Synchronisations-Kapazität bei voller Optik & niedrigem UDP-Traffic:**
  ([`core/include/luzlink/entities.h`](core/include/luzlink/entities.h), [`core/src/entities.cpp`](core/src/entities.cpp),
  [`core/include/luzlink/population.h`](core/include/luzlink/population.h), [`core/src/population.cpp`](core/src/population.cpp),
  [`core/include/luzlink/perf.h`](core/include/luzlink/perf.h), [`core/src/perf.cpp`](core/src/perf.cpp),
  [`plugin/shared.cpp`](plugin/shared.cpp)):
  - Kapazität erhöht auf **`256` Entities pro Seite** (`EntitySync::kPerSide = 256`), **`64` Standard / `96` Max Ambient** (`kMaxAmbientBudget = 96`, `48` reservierte High-Prio-Slots) und **`150 m` Ambient-Radius** (`165 m` Leave-Hysterese, `145 m` Gast-Cleanup, `165/180 m` Entity-Relevanz).
  - **100 % volle Fahrzeug-Mods & 42-Slot-Ped-Kits auch für Ambient**, strikt zeitlich auf maximal **1 schweres `readDescription` bzw. `applyDescription` alle `400 ms`** (`PerfGovernor::allowHeavyDescTimed`) entzerrt und niemals auf Scan-Ticks gestapelt.
  - **Park-/Stillstands-Drosselung & Distanz-Staffelung:** Stehende Ambient-Fahrzeuge (`< 0,08 m` Drift & `< 0,15 m/s`) senden im Core nur noch `0,5 Hz` Keepalive (`2000 ms`) statt `12 Hz`, aktive Ambient-Entities sind nach Distanz gestaffelt (`12 / 6 / 3 Hz`); auf Gast-Seite überspringt `followEntity()` unnötige `SET_ENTITY_*`-Native-Schreibvorgänge bei geparkten Fahrzeugen und staffelt Updates nach Distanz (`<= 50 m` jeder Tick, `50–105 m` /2, `> 105 m` /3) inkl. lockfreier `600 ms`-Remote-Prüfung.
- **Verifikation (`build/hardening` + `build`, Release):**
  - `coretest.exe` (inkl. neuem `testHighDensitySharedPerf` in [`tests/coretest.cpp`](tests/coretest.cpp)): **`8.203 passed, 0 failed`** in beiden Builds.
  - `python -I tools/audit-natives.py --strict-abi`: **`458` Hashes (`75` Dateien) · `0 Unresolved`, `0 Blacklist`, `0 Source ABI warnings`**.
  - `tools/test.ps1 -BuildDir build`: **`all passed`**.
  - Alle **`33 / 33`** Python-UDP-Suiten (`tools/test-*.py`, inkl. `test-entities.py` `crowd=50`, `test-traffic.py`, `test-streaming.py`, `test-vehdetail.py`, `test-vehicles.py`, `test-vehowner.py`, `test-verbinden.py`): **`0 failed`**.
  - 2-Prozess-Loopback-LAN-Check (`fakepeer.exe`): **`0,2 ms` Ping (`± 0,0 ms` Var, `0 %` Loss)**.

## Vorab-Checkliste beim ersten Verbinden · Speicher-Hinweis, Jason/Lucia-Wechsel-Gate & 2-stufiges Experimentelles Unlock (`build/preflight`, 2026-12-13)

- **Interaktive Vorab-Checkliste beim ersten Verbinden pro Spielsitzung**
  ([`core/include/luzlink/preflight.h`](core/include/luzlink/preflight.h),
  [`core/src/preflight.cpp`](core/src/preflight.cpp),
  [`plugin/preflight.h`](plugin/preflight.h),
  [`plugin/preflight.cpp`](plugin/preflight.cpp),
  [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp),
  [`plugin/view.h`](plugin/view.h), [`plugin/main.cpp`](plugin/main.cpp),
  [`plugin/card.h`](plugin/card.h), [`plugin/card.cpp`](plugin/card.cpp),
  [`tests/preflight.inc`](tests/preflight.inc)):
  - Beim ersten **Hosten**, **Beitreten** (inkl. *Zuletzt*, *LAN*, *Discord-Join* & *Discord-Einladung*) pro Spielsitzung öffnet die F4-Karte automatisch eine kompakte Vorab-Checkliste mit klarem **Speicher-Hinweis** (Schutz vor Spielstand-Schäden/Abstürzen) und dem Live-Status des **Jason/Lucia-Charakterwechsels** (geprüft über das offline-verifizierte GTA-VI-`1.0.2.1`-Native `PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE` `0x11826210DD9800F0`). Nach einmaliger Bestätigung wird die ursprüngliche Verbindungsaktion direkt ausgeführt und für die laufende Sitzung gemerkt.
  - **1-Klick-Sicherung, In-Game-Schnellspeichern & H10-Autosave-Schutz direkt in der Checkliste:**
    - **Schnellspeichern im Spiel** über die offline-verifizierten Natives `MISC::_QUEUE_SAVEGAME_OPERATION(0)` (`0x25B9A814D864F969`) & `MISC::_GET_STATUS_OF_SAVEGAME_OPERATION(0)` (`0x086AC7EAE4F9A5D4`) mit klarer Rückmeldung, falls GTA VI das Speichern gerade sperrt (z. B. während einer Mission).
    - **1-Klick-Spielstand-Backup** via `LuzHook::savesBackup` (`GetProcAddress`-gebunden) inkl. Anzeige des Zeitstempels des letzten Backups in `mods\Luz\backups`.
    - Direkter Zugriff auf den **H10-Autosave-Schreibschutz** (`K::StoryAutosaveLock`).
  - **2-stufiges Experimentelles Unlock** (wenn der Jason/Lucia-Wechsel im Story-Prolog noch gesperrt ist):
    - **Stufe 1 — Sicherer Koop-Bypass (Standard):** Legt automatisch ein Backup (`before-luzlink-exp-unlock`) an, schaltet das Verbinden frei und erzwingt für die Partner-Puppe den sicheren eigenen Spawn-Pfad (`T32`), ohne gesperrte Story-`PERSCHAR`-Records anzufassen (`!preflight_.forceSpawnedPuppet()`).
    - **Stufe 2 — Experten-RAM-Switch-Flag (optional mit Warnung):** Erfordert zwingend ein vorheriges Backup (`before-luzlink-ram-switch`), setzt das in `1.0.2.1` (`Build 1794606036`) verifizierte Switch-Flag `[[image + 0xA94B7A8] + 0x13C]` temporär unter SEH auf `1` und stellt den Originalwert beim Ausschalten oder beim `Einfg`-Hot-Reload (`Ghost::goodbye()`) sauber wieder her.
  - **Partner-Handshake-Readiness-Check (`Ev::Profile` & F4-Verbindungs-Tab):**
    - Abwärtskompatibles optionales Schluss-Byte `coopFlags` an `ProfileEvent` (`core/include/luzlink/events.h`, `core/src/events.cpp`) + neuer Kompatibilitäts-Check `Check::Kind::Readiness` (`core/include/luzlink/compat.h`, `core/src/compat.cpp`) im F4-Verbindungs-Tab samt einmaliger Warnmeldung beim Verbinden, falls der Partner noch keinen freigeschalteten Jason/Lucia-Wechsel hat oder im experimentellen Modus spielt.
  - **Persistente `[session]`-Einstellungen & Manifest (`i18n.de`):**
    - Neue Einstellungen `session.preflight_warn` (Standard `1`), `session.experimental_unlock` (`0`) und `session.experimental_ram_switch` (`0`) in `settings\LuzLink.ini`, im F4-Einstellungs-Tab und vollständig zweisprachig in [`manifests/LuzLink.luz.json`](manifests/LuzLink.luz.json).
  - **Verifikation (`build/preflight`):** `coretest: 8203 passed, 0 failed` (inkl. `tests/preflight.inc`), `tools/test.ps1 -BuildDir build/preflight` (`all passed`), `tools/audit-natives.py` (`458` Hashes · `0 Unresolved`, `0 Blacklist`, `0 ABI warnings`), UDP-Regressionen (`test-companion`, `test-story`, `test-storycoop`) alle grün.

## Bereit zur Spielabnahme · S16 (`S16.1–S16.5`) Karten-UI, Unabhängige Dual-Wegpunkte & Interaktive Pause-Karte (`build/s16`, 2026-12-13)

- **S16.1–S16.5 Karten-UI, Dual-Wegpunkte, Beifahrer-Minimap-Übernahme, `g_pauseMap`-SEH-Sonde & `Ev::MapUi = 33`**
  ([Konzept](docs/karte-ui.md) · [Engine-Befunde](docs/research/karte-ui.md) ·
  [`core/include/luzlink/mapui.h`](core/include/luzlink/mapui.h), [`core/src/mapui.cpp`](core/src/mapui.cpp),
  [`core/include/luzlink/events.h`](core/include/luzlink/events.h), [`core/include/luzlink/diag.h`](core/include/luzlink/diag.h),
  [`core/src/diag.cpp`](core/src/diag.cpp), [`plugin/mapui.h`](plugin/mapui.h), [`plugin/mapui.cpp`](plugin/mapui.cpp),
  [`plugin/comms.h`](plugin/comms.h), [`plugin/comms.cpp`](plugin/comms.cpp), [`plugin/view.h`](plugin/view.h),
  [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/main.cpp`](plugin/main.cpp),
  [`plugin/card.h`](plugin/card.h), [`plugin/card.cpp`](plugin/card.cpp), [`plugin/card_mapui.cpp`](plugin/card_mapui.cpp),
  [`manifests/LuzLink.luz.json`](manifests/LuzLink.luz.json), [`tests/mapui.inc`](tests/mapui.inc),
  [`tools/fakepeer.cpp`](tools/fakepeer.cpp), [`tools/test-mapui.py`](tools/test-mapui.py),
  [`docs/richtlinien.md`](docs/richtlinien.md), [`docs/masterplan.md`](docs/masterplan.md)):
  - **Core (`luzlink-core`, spielheader-frei):**
    - `DualWaypointSync` (`S16.1`): vollkommen unabhängige eigene & Partner-Wegpunkte ohne gegenseitiges Überschreiben (100 % rückwärtskompatibel zu `Ev::Comms = 22`).
    - `PassengerNavController` (`S16.2`): übernimmt beim Mitfahren im Partner-Auto dessen GPS-Route ohne Netz-Echo, sichert den eigenen Wegpunkt verlustfrei, respektiert manuelle Beifahrer-Überschreibungen während der Fahrt und stellt das eigene Ziel beim Aussteigen automatisch wieder her.
    - `FollowPartnerController` & `resolvePauseMapHover()` (`S16.3`): ratenbegrenzte Live-Verfolgung (`>= 1000 ms`, `>= 15 m` Bewegung, automatischer Stopp bei `<= 35 m` Ankunft, manuellem Löschen oder eigenem neuen Wegpunkt) sowie präzise Hover-Erkennung über `+0x4BC` Blip-Handle + `+0x430` Cursor-Weltkoordinaten-Fallback.
    - Bounds-geprüfter 22-Byte-Wire-Codec (`<= 28 B`) für **`Ev::MapUi = 33`** (`WaypointSyncState`, `FollowNotify`, `RouteAck`) mit NaN-/Inf-/Weltgrenzen-Schutz, `Seq`-Deduplizierung, Sliding-Window-`MapUiRateLimiter` und deterministischem Junk-Fuzzing in `tests/mapui.inc`.
  - **Plugin, Read-Only-SEH `MapUiProbe` & `luzui` (`0,00 ms` Render-Thread-Last):**
    - `MapUiProbe` liest GTA VI `1.0.2.1` (`getGameVersion() == 1794606036`) `g_pauseMap` (`0x74FC260`: `+0x490` State-Hash, `+0x486` Flag, `+0x4B8/+0x4BC/+0x4C0` Hovered-Blip, `+0x430` Cursor-Weltcoords) strikt read-only mit kanonischer Zeigerprüfung + `__try/__except`-SEH (**null `VirtualQuery`**, **null Natives im Render-Thread**), `[mapui] diag_probe=1` (`F15`-Kalibrierungslog `<= 4 Hz`) und automatischem `F4`-Fallback.
    - `S16.1`: `PartnerComms` zeichnet den Partner-Wegpunkt parallel über den verifizierten Stil `0x1857A152u` in Partnerfarbe mit unterscheidbarer Skala (`0,85` vs. `1,15`) und aktivierter Echo-Sperre während S16-Route-Übernahmen.
    - `S16.2 / S16.3 / S16.4`: `card_mapui.cpp` blendet bei offener Pause-Karte automatisch Namensschilder, Partner-Box, Status-Pille, Randpfeile, 3D-Pings und geschlossenen Chat aus (`S16.4`), zeichnet beim Hovern auf Partner- oder Ziel-Dot die Glas-Infokarte mit direktem 1-Klick (`Linksklick` / `A` ohne Menü -> `FollowPartner` bzw. Route übernehmen) und zeigt im Gameplay oberhalb der Minimap die kompakte Beifahrer-/Live-Follow-Navi-Pille (`S16.2`).
  - **Diagnose (`S1.9`), Manifest (`i18n.de`), `fakepeer` & Verifikation (`build/s16`):**
    - `EvKind::MapUi` (`ev_mapui_in,ev_mapui_out` CSV), `MapUi (S16)`-Zeile in `diag-*.txt` und `F4 → Diagnose`, komplette `[mapui]`-Sektion inkl. `409/409` `i18n.de`-Schlüsseln (`0` fehlend) in `manifests/LuzLink.luz.json` und `F4`-Schnellaktionen.
    - `coretest.exe` (`build/s16`): **`8.203 passed, 0 failed`**, `tools/test.ps1 -BuildDir build/s16`: **`all passed`**, `tools/audit-natives.py`: **`458` Hashes · `0` Unresolved, `0` Blacklist, `0` ABI warnings**, `tools/test-mapui.py build/s16` (LAN + `30 % Loss`) & `tools/test-comms.py build/s16`: **beide `ALL PASSED`**.

## Live-Fixes `OV-27`, `OV-24`, `OV-25` & `OV-26b` (`build/fix_live` + `LuzHook.dll`, 2026-12-13)

- **OV-27 (KRITISCHER SOFTLOCK · `S5.8 / S12.4*`: `WIRD VOM MITSPIELER WIEDERBELEBT...`)**
  ([`core/include/luzlink/companion.h`](core/include/luzlink/companion.h), [`core/src/companion.cpp`](core/src/companion.cpp),
  [`core/include/luzlink/downed.h`](core/include/luzlink/downed.h), [`core/src/downed.cpp`](core/src/downed.cpp),
  [`tests/companion.inc`](tests/companion.inc)):
  - `CompanionBrain` verwendet jetzt für ausgehende `DownedEvent`s einen eigenen monotonen Sequenzzähler `downSeq_++` statt `peerDownedSeq_` für `ReviveStart` & `ReviveComplete` wiederzuverwenden (beseitigt das stille Verwerfen von `ReviveComplete` durch `DownedSync::seenSeq()`!).
  - `DownedSync` schützt `DownedPhase::BeingRevived` zusätzlich mit einem Failsafe-Timeout (`reviveHoldMs + 4000 ms` → automatischer Rückfall auf `Downed`) sowie Notfall-Aufgeben (`Backspace`) während `BeingRevived`, sodass kein Spieler mehr im Revive-Zustand hängenbleiben kann.
  - Neuer End-to-End-Unit-Test (`CompanionBrain ↔ DownedSync`, `StandUpRevived`, `deduped == 0`, Timeout-Recovery & Notfall-GiveUp) in `tests/companion.inc`.
- **OV-24 (`S4.2 / S12.4*`: Zuverlässiges Auto-Einsteigen der Partner-Puppe)**
  ([`core/include/luzlink/vehicles.h`](core/include/luzlink/vehicles.h), [`core/src/vehicles.cpp`](core/src/vehicles.cpp),
  [`plugin/game.cpp`](plugin/game.cpp), [`tests/vehicles.inc`](tests/vehicles.inc)):
  - `Boarding::kTimeoutMs` und `TASK_ENTER_VEHICLE` von `3500 ms` auf `6000 ms` angehoben, damit die Puppe bei niedrigen Sportwagen die Beifahrertür vollständig öffnen und einsteigen kann.
  - Nach `BoardingStep::Warp` (`SET_PED_INTO_VEHICLE`) prüft `Puppet::apply()` jetzt zwingend `PED::IS_PED_IN_ANY_VEHICLE && GET_VEHICLE_PED_IS_USING == veh_`, bevor `seated_ = true` gesetzt wird (bei Fehlschlag direkter Retry im Folgetick), und überwacht während `seated_ == true` fortlaufend, dass die Puppe noch wirklich auf dem Ziel-Sitz sitzt.
- **OV-25 (`S10.1`: Sichtbarer Partner-Blip auf Minimap & Weltkarte)**
  ([`plugin/comms.h`](plugin/comms.h), [`plugin/comms.cpp`](plugin/comms.cpp), [`docs/research/blips.md`](docs/research/blips.md)):
  - `kPartnerStyle` vom ungültigen `1u` (fehlschlagender Lookup in `[0x999AA00]`) auf den in `1.0.2.1` verifizierten Stil **`0x1857A152u` (`blip_style_objective`)** umgestellt und über `styleBlip()` konsequent mit `MAP::_BLIP_SET_STYLE` (`0x67B53D6E12269B48`), `HUD::SET_BLIP_SCALE` (`0x84D05DA82C78BBE9`, Standard `1,15`, `[comms] blip_scale=`) und optionalem `HUD::SET_BLIP_SPRITE` (`0xF812ADA38B08B2CD`, `[comms] blip_sprite=0`, nur bei verifiziertem Hash ≠ 0) gestylt.
- **OV-26b (`S12.10 / S12.5`: `VirtualQuery`-Entfernung in `LuzHook.dll` & `safe_ecs.h` `hits[128]`)**
  ([`plugin/safe_ecs.h`](plugin/safe_ecs.h), `..\luzhook\src\outfit.cpp`, `..\luzhook\src\cash.cpp`, `..\luzhook\src\flow.cpp`, `..\luzhook\src\spawn.cpp`):
  - Alle heißen `VirtualQuery`-Seiten-Schleifen in `LuzHook.dll` (`outfit.cpp`, `cash.cpp`, `flow.cpp`, `spawn.cpp`) durch kanonische Bereichsprüfung + `__try`/`__except`-SEH ersetzt und `LuzHook.dll` neu gebaut.
  - Thread-local `safeEntityPtr`-Cache in `plugin/safe_ecs.h` von `32` auf **`128` Slots** erweitert (eliminiert Swiss-Table-Thrashing bei 30 Shared-Entities + 32 Scan-Kandidaten).
- **Verifikation (`build/fix_live`):** `coretest: 7809 passed, 0 failed`, `tools/test.ps1 -BuildDir build/fix_live` (`all passed`), `tools/audit-natives.py` (`453` Hashes · `0 Unresolved`, `0 Blacklist`, `0 ABI warnings`), alle 5 UDP-Suites (`test-companion`, `test-downed`, `test-vehicles`, `test-comms`, `test-traffic`) grün, installiert via `tools/install.ps1 -BuildDir build\fix_live` und gepackt in `dist\LuzLink-v0.14.0-win64.zip` (inkl. frischer `LuzHook.dll`).

## Bereit zur Spielabnahme · S14 (`S14.1–S14.5`) Native Ziel-Fokus-Interaktionen im `LT`-Menü (2026-12-13)

- **S14.1–S14.5 Ziel-Fokus-Interaktionen, `luzui` Bottom-Right Native-Anchor, `_UI_PROMPT_*`-Brücke & `Ev::Interaction = 32`**
  ([Konzept](docs/interaktionen.md) · [Engine-Befunde](docs/research/interaktionen.md) ·
  [`core/include/luzlink/interaction.h`](core/include/luzlink/interaction.h),
  [`core/src/interaction.cpp`](core/src/interaction.cpp), [`core/include/luzlink/events.h`](core/include/luzlink/events.h),
  [`core/include/luzlink/diag.h`](core/include/luzlink/diag.h), [`core/src/diag.cpp`](core/src/diag.cpp),
  [`core/include/luzlink/companion.h`](core/include/luzlink/companion.h), [`core/src/companion.cpp`](core/src/companion.cpp),
  [`plugin/interaction.h`](plugin/interaction.h), [`plugin/interaction.cpp`](plugin/interaction.cpp),
  [`plugin/view.h`](plugin/view.h), [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp),
  [`plugin/main.cpp`](plugin/main.cpp), [`plugin/card.h`](plugin/card.h), [`plugin/card.cpp`](plugin/card.cpp),
  [`manifests/LuzLink.luz.json`](manifests/LuzLink.luz.json), [`tests/interaction.inc`](tests/interaction.inc),
  [`tools/fakepeer.cpp`](tools/fakepeer.cpp), [`tools/test-interaction.py`](tools/test-interaction.py),
  [`docs/richtlinien.md`](docs/richtlinien.md)):
  - **Core (`luzlink-core`, spielunabhängig):**
    - `InteractionContextResolver` für alle 5 Kontexte (`None`, `PedFoot`, `PedDowned`, `SharedVehicle`, `Companion`), Seitenwechsel (max. `4` Slots/Seite), `dt <= 0,1 s`-gedeckelten Halte-Timer mit Abbruch-Guards (`Pause`, `Chat`, `F4`, `Distanz`, Fokusverlust), Live-`InputKind` (`Keyboard`/`Controller`) und Sliding-Window-`RateLimiter`.
    - Bounds-checked 15-Byte-Wire-Codec (`<= 24 B`) für **`Ev::Interaction = 32`** (`Greet`, `Ack`, `CompanionHold`, `ActionHint`) mit `Seq`-Deduplizierung, Flag-/Op-Validierung und deterministischem Junk-Fuzzing in `tests/interaction.inc`.
    - `CompanionBrain::setHold(bool)` pausiert und reaktiviert das autonome `20 m`-Nachlaufen auf Zuruf (`Ev::Interaction::CompanionHold`).
  - **Plugin, GTA-VI-1.0.2.1-Safety & `luzui` Bottom-Right Native-Anchor:**
    - Natives Fokus-Polling über `PLAYER::GET_PLAYER_INTERACTION_TARGET_ENTITY` (`0x3CD0DB1EC11E0857`, `alignas(16)`) + sanfter Nahblick-Fallback (`<= 4 m`, `<= 32°` unbewaffnet), optionale Vanille-`TAUNT`-Unterdrückung per `PLAYER::_MODIFY_PLAYER_UI_PROMPT_FOR_PED` (`0x0658B9CA5C24C812`), geprüfte `_UI_PROMPT_*`-Brücke (`UI_PROMPT_SET_TEXT` strikt nur mit per `DOES_TEXT_LABEL_EXIST` bestätigtem `int` GXT-Hash, niemals `const char*`; `_SET_INTERACTION_ACTION_TEXT` nie verwendet) mit atomarer Handle-Tabelle und garantiertem `_UI_PROMPT_DELETE` (`0xB2EC30A6FF121772`) beim Verlassen, Kontextwechsel und sofort in `onScriptGone` (`Einfg`).
    - Pixelgleiches `luzui` Bottom-Right *Native-Anchor*-Menü (`Card::paintInteractionAnchor`, `0,00 ms` Skriptlast, runder Haltering, automatische Tastatur-/Xbox-Glyphen, automatischer Offset über `TALK`/`TAUNT` bei aktivem `LT`) — ersetzt bei `keep_pill_fallback=0` die alte schwebende `"T halten · Charakter tauschen"`-Kopf-Pille.
    - Direkte Anbindung bestehender Subsysteme ohne Duplikate (`S1.5` Rollentausch, `S5.8` Wiederbeleben, `S4.3` Fahrersitz tauschen, `S4.9` Türsperre, `S7.1` `500 $`, `S7.7` Medkit, `S9.3/S9.5` Einladungen, `S2.4/S2.8` Gruß + Stimme, `S12.4*` Begleiter Warten/Folgen) samt 1-Tick-Tastenschutz für `Q`/`G`/`Tab`/`H`/`T`/`E`.
  - **Diagnose (`S1.9`), Manifest, `fakepeer` & Verifikation (`build/s14`):**
    - `EvKind::Interaction`, CSV-Spalten `ev_int_in,ev_int_out`, F4-Diagnose-Zeile `Ziel-Fokus & Interaktionen (S14)` und `diag-*.txt`-Block `Interaction (S14)`; INI `[interaction]` & `manifests/LuzLink.luz.json` (`i18n.de: 388/388, 0 missing`).
    - `fakepeer --scenario interaction` (Port `27338`) + 2-Prozess-UDP-Test `tools/test-interaction.py` (ephemerer Port, Clean LAN & 30 % Verlust): **ALL PASSED** (`greet=1 comp=2 hint=1 ack=3 bad=1 rate=1 csv_int=5/3`).
    - **`coretest: 7792 passed, 0 failed`**, **`tools/test.ps1 -BuildDir build/s14` `all passed`**, **`tools/audit-natives.py` `0 unresolved, 0 blacklist, 0 ABI warnings`** (`70` Dateien, `450` Hashes).

## Leistungs-Optimierung (`< 1,0 ms`-Budget, S12.5) · `FrameBudgetGovernor`, Priority-Tiered Sampling & Phasen-Telemetrie (2026-12-13)

- **S12.5 Frame-Budget-Optimierung (`~7–12 ms` → `< 1,0 ms` bei 100 % voller Qualität)**
  ([Doku](docs/diagnose.md) · [`core/include/luzlink/perf.h`](core/include/luzlink/perf.h),
  [`core/src/perf.cpp`](core/src/perf.cpp), [`core/include/luzlink/diag.h`](core/include/luzlink/diag.h),
  [`core/src/diag.cpp`](core/src/diag.cpp), [`plugin/shared.h`](plugin/shared.h),
  [`plugin/shared.cpp`](plugin/shared.cpp), [`plugin/appearance.h`](plugin/appearance.h),
  [`plugin/appearance.cpp`](plugin/appearance.cpp), [`plugin/game.h`](plugin/game.h),
  [`plugin/game.cpp`](plugin/game.cpp), [`plugin/gestures.h`](plugin/gestures.h),
  [`plugin/gestures.cpp`](plugin/gestures.cpp), [`plugin/ghost.h`](plugin/ghost.h),
  [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/view.h`](plugin/view.h),
  [`plugin/main.cpp`](plugin/main.cpp), [`plugin/card.cpp`](plugin/card.cpp),
  [`tests/perf.inc`](tests/perf.inc)):
  - **Ursachenanalyse aus Live-`LuzHook.log`:** Alle GTA-VI-Natives akquirieren den globalen Engine-Spinlock `[0x0AAD44E0]` (~`14 µs`/Call). Bei ~`19 Hz` VODKA-Skript-Tickrate (`dt ≈ 52 ms`) lief `SharedWorld::tick()` zuvor auf allen 30 eigenen Entities ungebremst (`now - sampled < 30` übersprang nie) mit ~`500–700` Spinlock-Calls/Tick (`shared = 6,0–11,0 ms`), plus `sendLocal`-Spitzen (`1,3–3,0 ms`) durch häufiges 47-Kit-Outfit-Polling, 6 redundante Aim-Getter, 12 Vital-Max-Abfragen und ungedrosseltes Gesten-Polling.
  - **`SharedWorld`-Prioritäts- & Round-Robin-Sampling (`shared`: ~20× schneller bei 100 % Qualität):**
    - `PlayerVehicle` (`30 ms`) und `Mission` (`50/120 ms`) behalten volle Tickrate; `Ambient` (`200/350 ms`) und `Interacted` (`85/160 ms`) laufen über einen fairen Round-Robin-Slice (`max. 5 Entities/Tick`), exakt passend zur `EntitySync::publish()`-Sendeperiode.
    - 2-Native-Fast-Path (`pos + rot` + gecachte Flags/Sitze) zwischen Slow-Flag-Fenstern (`200–500 ms`), gecachtes `maxPassengers`, velocity-abgeleitete Gangart für Ambient-Passanten (spart 14-Native-`movementOf()`), gestaffeltes `exists()`-Validating (`600 ms`), kein gestapeltes `readDescription` auf Scan-Ticks und kein doppeltes `GET_PED_IN_VEHICLE_SEAT(-1)`.
  - **`sendLocal`-Entschlackung (`send`: ~8× ruhiger):**
    - `AppearanceSync`: günstiger Hash-Check alle `500 ms`, vollständiges 47-Kit-`readKits` nur bei Hash-Änderung oder `3,5 s`-Fallback, Oberflächenwerte alle `1,0 s`.
    - `LocalReader`: cached `maxHp`, `unarmedHash`, `staminaMax` & `armourMax[6]` (`5 s`), teilt `hp` zwischen `read()` & `readVitals()`, spart unbewaffnet alle Aim-/Reload-Natives und nutzt bewaffnet nur `IS_AIM_CAM_ACTIVE || _IS_PED_AIMING`.
    - `GestureReader::read()` gedrosselt auf `150 ms` (~7 Hz) mit sofortigem Reset bei Zustandswechsel/`handsUp`.
  - **Core `FrameBudgetGovernor` & F4-Phasen-Inspektor:**
    - Reiner C++-Governor (`core/include/luzlink/perf.h`) hält bei `< 1,5 ms` dauerhaft **Volle Qualität** (100 % S3.3-Kontingent `24/24`, Slice `5/Tick`) und greift erst bei anhaltender Überlast (`> 1,5 ms` / `> 2,5 ms`) sanft dämpfend ein (Erholung `< 0,9 ms` über `3 s`).
    - `TrafficLog` aggregiert jetzt pro Sekunde sowohl Schnitt (`tickAvgPhasesUs`) als auch Spitze (`tickPeakPhasesUs`) aller Phasen (`shared / send / ctrl / poll / draw / flush`), live sichtbar im F4-Diagnose-Inspektor **„Leistung (Frame)“** und im `diag-*.txt`-Block `Frame Budget (S12.5)`.
  - **Verifikation (`build/perf`):** `coretest: 7792 passed, 0 failed` (inkl. `tests/perf.inc`), `tools/test.ps1 -BuildDir build/perf` (`all passed`), `tools/audit-natives.py` (`0 Unresolved, 0 Blacklist, 0 ABI warnings`), UDP-Tests (`test-companion.py`, `test-resync.py`, `test-traffic.py`, `test-entities.py`) grün, Rauchtest-Installation via `tools/install.ps1 -BuildDir build\perf` und aktualisiertes Paket `dist\LuzLink-v0.14.0-win64.zip`.

## Release-Kandidat `0.14.0` · Low-Ping-Architektur, S12.4* Begleiter, S12.6* Desync-Selbstheilung, S12.8/S12.9 & `OV-21..OV-23` (2026-12-13)

- **Low-Ping & Jitter-Eliminierung + Live-Log-Tick-Glättung (`kProtocol = 5` 100 % kompatibel)**
  ([`core/include/luzlink/link.h`](core/include/luzlink/link.h), [`core/src/link.cpp`](core/src/link.cpp),
  [`core/include/luzlink/udp.h`](core/include/luzlink/udp.h), [`core/src/udp.cpp`](core/src/udp.cpp),
  [`core/include/luzlink/pacer.h`](core/include/luzlink/pacer.h), [`core/src/pacer.cpp`](core/src/pacer.cpp),
  [`core/include/luzlink/interp.h`](core/include/luzlink/interp.h), [`plugin/ghost.h`](plugin/ghost.h),
  [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/main.cpp`](plugin/main.cpp),
  [`plugin/appearance.h`](plugin/appearance.h), [`plugin/appearance.cpp`](plugin/appearance.cpp),
  [`plugin/shared.h`](plugin/shared.h), [`plugin/shared.cpp`](plugin/shared.cpp),
  [`tools/fakepeer.cpp`](tools/fakepeer.cpp), [`tests/coretest.cpp`](tests/coretest.cpp)):
  - **Ursache behoben (`112 ms ± 52 ms` auf LAN `127.0.0.1`):** UDP wurde bisher nur im `~18 Hz`-VODKA-Skript-Fiber (`~55 ms`/Tick) gepumpt, `onAck` speiste verzögerte Piggyback-Data-ACKs direkt in `srtt_`/`rttvar_`, und `flushNet(now)` nutzte den alten Tick-Start-Zeitstempel (+5–16 ms).
  - **Dedizierter event-gesteuerter UDP-I/O-Thread (`netIoThread`, `THREAD_PRIORITY_ABOVE_NORMAL`):** Wartet über `WSAEventSelect(FD_READ)` + `WSAWaitForMultipleEvents` (`256 KB` Socket-Puffer, `OV-15`-hot-reload-fest über `g_beatStopEvent` + `FreeLibraryAndExitThread`), entkoppelt `kPing`/`kPong` und zuverlässige `kEvent`-ACKs komplett vom `18 Hz`-Skript-Tick und vereint den S1.7-Pause-Heartbeat.
  - **Mikrosekunden-RTT & Median-of-5-/MAD-Filter:** Aktive `4 Hz`-`kPing`/`kPong`-Sonden (5 Byte, opaker 4-Byte-Token im 16er-Ring, `kProtocol = 5`-kompatibel), Piggyback-ACK-Isolation (`onAck` vergiftet aktive `kPong`-RTT nicht mehr), wrap-sichere `int32_t`-Zeitdifferenzen gegen Phantom-Timeouts, `Pacer`-LAN-Schutz (`kMinRttCeiling = 180 ms`), exakte Socket-Empfangszeiten (`Delivery::recvMs`) + glattes adaptives `Playout::adaptTarget` (`75..160 ms` statt starrer `120 ms`, solange `[net] delay=` nicht manuell gesetzt ist).
  - **Live-Log-Tick-Spitzen (`sendLocal = 2,0–3,8 ms`, `shared = 4,6–13,6 ms`) entschärft:** `AppearanceSync` liest die 42 Outfit-Kits nur bei Hash-Änderung/Force oder alle `2 s` (`pollLocal` auf `400 ms`); `SharedWorld` verzichtet auf periodische `readDescription`-Re-Polls auf `Ambient`-Entities, prüft `O(1)` `idOf(e)` vor `isProtected(e)`, überspringt Passagiersitz-Schleifen bei geparkten leeren Fahrzeugen und deckelt Scan-Inspektionen per Round-Robin auf `12` Entities/Tick.
  - **Verifikation (`build/hardening` & `build` Release):** `coretest: 7792 passed, 0 failed`, `tools/test.ps1`: `all passed`, `audit-natives.py --strict-abi`: `70` Dateien / `450` Hashes / `0` Fehler, **`32/32`** `tools/test-*.py`-Suiten grün, 2-Prozess-`fakepeer`-LAN-Benchmark: **`0,4 ms ± 0,1 ms`** (Gast) / **`0,6 ms ± 0,4 ms`** (Host) statt `112 ms ± 52 ms`.

- **S12.4* Autonomer Begleiter-`fakepeer` (neuer Standardmodus) + `OV-21`**
  ([Doku](docs/begleiter.md) · [`core/include/luzlink/companion.h`](core/include/luzlink/companion.h),
  [`core/src/companion.cpp`](core/src/companion.cpp), [`tools/fakepeer.cpp`](tools/fakepeer.cpp),
  [`tests/companion.inc`](tests/companion.inc), [`tools/test-companion.py`](tools/test-companion.py)):
  - Neuer spielunabhängiger `CompanionBrain`-Core ersetzt das starre 4-m-Spiegel-Echo als Standardmodus von `fakepeer` (ohne `--scenario` bzw. `--scenario companion`; altes Spiegel-Echo bleibt unter `fakepeer echo` / `--scenario echo` und alle 28 bestehenden Szenarien bleiben unangetastet).
  - Steht `< 20 m` (`--leash`) entspannt am eigenen Ort (`Move::Still`, S2.5-Blickkontakt), folgt ab `>= 20 m` einer aufgezeichneten 256-Punkte-Boden-Brotkrumenspur (inkl. `z`-Höhe) mit `Sprint/Run/Walk/Swim`-Stufen und sauberer `3,2 m`-Hysterese, fährt über das echte **S4.2-Protokoll** (`SeatClaim → SeatGrant → RidingPassenger → SeatRelease`) als Beifahrer ohne Geister-Spiegelauto mit, akzeptiert **S4.3-Fahrerwechsel**, belebt per **S5.8** automatisch wieder, spiegelt **S9.2-Innenräume** und unterstützt optional `--assist-combat`.
  - `test-companion.py` (`build/s124`) mit paralleler Pipe-Entleerung (`ThreadPoolExecutor`) **ALL PASSED** (`follow=1, s42(claim=1,ride=1,exit=1), s58_rev=1/1`).
- **S12.6* Automatische Desync-Selbstheilung (`Ev::Resync = 26`) + `OV-22`**
  ([Doku](docs/resync.md) · [`core/include/luzlink/resync.h`](core/include/luzlink/resync.h),
  [`core/src/resync.cpp`](core/src/resync.cpp), [`core/include/luzlink/entities.h`](core/include/luzlink/entities.h),
  [`core/src/entities.cpp`](core/src/entities.cpp), [`core/include/luzlink/diag.h`](core/include/luzlink/diag.h),
  [`core/src/diag.cpp`](core/src/diag.cpp), [`plugin/shared.h`](plugin/shared.h),
  [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp),
  [`plugin/card.h`](plugin/card.h), [`plugin/card.cpp`](plugin/card.cpp),
  [`tests/resync.inc`](tests/resync.inc), [`tools/test-resync.py`](tools/test-resync.py)):
  - Nach `2` aufeinanderfolgenden `5 s`-`DESYNC`-Checks (außerhalb von Pause/`SkyCam`/Cutscenes) fordert `ResyncController` gezielt nur die betroffenen Achsen (`World`, `Roles`, `WorldState/IPLs`, `Entities`-Create/Update-Delta + `EntitySummary`-Waisenbereinigung, frisches Positionssample — niemals Zwangs-Teleport) mit `15 s`-Cooldown nach.
  - F4-Werkzeug **„Welt neu abgleichen (S12.6)“**, `diag-*.txt`-Block `Resync (S12.6)` und CSV-Spalten `ev_resync_in,ev_resync_out`; `test-resync.py` (10 % Verlust + 20 ms Latenz) **ALL PASSED** (`auto=1, tx=1, sum=1, ack=1, rem=2, healed=1`).
- **S13.1* Discord-Pipe-Keepalive & ruhiges Reconnect-Logging (`OV-23`)**
  ([`core/include/luzlink/discord.h`](core/include/luzlink/discord.h), [`core/src/discord.cpp`](core/src/discord.cpp),
  [`plugin/discord_rpc.h`](plugin/discord_rpc.h), [`plugin/discord_rpc.cpp`](plugin/discord_rpc.cpp),
  [`tests/discord.inc`](tests/discord.inc)):
  - Sendet bei ruhender Pipe alle `15 s` einen leichten `DiscordOp::Ping`-Keepalive-Frame gegen den 30-s-Idle-Timeout von Discord Desktop und protokolliert `Discord RPC connected on IPC pipe X` nur beim Erst-Connect, Pipe-Wechsel oder `[discord] probe=1`.
- **S12.9 Kontrollierter Rauchtest-Installer & S12.8 1-Klick-Mitspieler-Paket `v0.14.0` (`OV-06`)**
  ([Doku](docs/verteilung.md) · [`tools/install.ps1`](tools/install.ps1), [`tools/package.ps1`](tools/package.ps1),
  [`tools/dist/Install-LuzLink.cmd`](tools/dist/Install-LuzLink.cmd),
  [`tools/dist/Update-LuzLink.cmd`](tools/dist/Update-LuzLink.cmd),
  [`tools/dist/Uninstall-LuzLink.cmd`](tools/dist/Uninstall-LuzLink.cmd),
  [`docs/live-tests.md`](docs/live-tests.md)):
  - Version einheitlich auf **`0.14.0`** (`kLinkVersion = 0x000E00`, Manifest, F4-Karte, Discord-Tooltip, Paket); F4-Handshake zeigt bei Versionsabweichung direkt das benötigte `LuzLink-v<Partner>-win64.zip` + `Update-LuzLink.cmd`.
  - `tools/install.ps1 -BuildDir build\s124` (Gate: `coretest 7568/0`, `audit-natives 442/0`, `i18n.de 366/0`, `30 s` Begleiter-Smoke-Test, `LuzHook.log` `0` FAULTs, Backup + Auto-Rollback, `OV-04` `LuzHook.dll`-Sync) erfolgreich gelaufen; `dist\LuzLink-v0.14.0-win64.zip` (`2,41 MB`, 9 Dateien inkl. `LuzHook.dll` & Windows-Defender-UDP-Firewall-Skripten) + `SHA256SUMS.txt` gebaut & verifiziert.
  - S12.9-Abnahme-Zähler im Kopf von [docs/live-tests.md](docs/live-tests.md) ergänzt samt Live-Tests `CP01–CP04`, `RS01–RS02`, `IN01–IN02`.

## Bereit zur Spielabnahme · S2.5 Blick & Kopf, S2.8 Stimme (Ambient Speech), S8.1* Host-Stand-Aktivierung & S8.5* Figurenwechsel-Schutz (2026-12-13)

- **S2.5 Blick & Kopf + S2.8 Stimme (Ambient Speech) + S8.1* Host-Stand-Aktivierung & S1.3* Story-Prüfung + S8.5* Figurenwechsel-Schutz**
  ([Blick](docs/blick.md) · [Stimme](docs/stimme.md) · [Story](docs/story.md) · [Engine-Befunde](docs/research/s28s8.md) ·
  `core/include/luzlink/look.h`, `core/include/luzlink/speech.h`, `core/src/speech.cpp`,
  `core/include/luzlink/compat.h`, `core/src/compat.cpp`, `core/include/luzlink/story.h`, `core/src/story.cpp`,
  `core/include/luzlink/mission.h`, `core/src/mission.cpp`, `plugin/game.h`, `plugin/game.cpp`,
  `plugin/mission.cpp`, `plugin/storycoop.h`, `plugin/storycoop.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`,
  `tests/s28s8.inc`, `tools/fakepeer.cpp`, `tools/test-s28s8.py`, `docs/live-tests.md`):
  - **Offline-Engine-Disassembly (`game_scarlett_master.exe` 1.0.2.1):**
    - `TASK_LOOK_AT_ENTITY` (`0x794E332BFAC1C285`) als Absturzfalle für normale `Entity`-Handles nachgewiesen (`0x044C7530 → 0x044E1620` erwartet interne RAGE-Objektzeiger) und strikt vermieden; `TASK_CLEAR_LOOK_AT` (`0x4E646976F07FB0E2`), `GET_PLAYER_SWITCH_STATE` (`0xF138ABC713B17A4C`) und `STOP_PLAYER_SWITCH` (`0xF96536DD12A0B022`) als 100 % null-sicher verifiziert.
    - Ursache des stillen `T95`-Verhaltens von `PLAY_PED_AMBIENT_SPEECH_NATIVE` (`0xD72BDB9D71FB0122`) bei `0x02AAA9E0 → 0x02A9E610 → 0x0591B310` gefunden: fehlender `speechParamHash` an `p + 0x1C` und `allowRepeat = 0` an `p + 0x45`.
    - `_QUEUE_SAVEGAME_OPERATION` (`0x028BB810 → 0x0289F220`) nimmt nur `op <= 1` ohne Slot-/Pfadparameter — kein Live-SARC-Hot-Swap in 1.0.2.1 möglich.
  - **S2.5 Blick & Kopf (`[ghost] look=1` Standard):**
    - Neuer `LookSmoother` (`<= 160°/s` Nachführ-Limit, `2,5°` Totzone, `350 ms` Augenkontakt-Hysterese) mit striktem S5.3-Ziel-Vorrang (`yieldedToAim`), hybrider Kopf-IK (`SET_IK_TARGET` direkt auf lokalen `SKEL_Head = 31086` bei Augenkontakt, geglätteter Weltpunkt sonst) und sauberem `TASK_CLEAR_LOOK_AT`.
  - **S2.8 Stimme / Ambient Speech (`[ghost] speech=1` Standard, `Ev::Speech = 12`):**
    - `game::speak()` repariert mit `p + 0x1C` Fallback-Kette (`SPEECH_PARAMS_FORCE_NORMAL` / `ALLOW_REPEAT` / `STANDARD`) + `p + 0x45 = 1`; reiner Core `SpeechSync` mit Baseline-Schutz, 16-Einträge-Dedup-Ring, Ratenlimit und `35 m`-Hörbarkeitsfilter; F4-Testaktion *„Test-Sprachzeile senden (S2.8)“*.
  - **S8.1* Crash-sichere Host-Stand-Aktivierung (`F9`/`H10`) & S1.3* Story-Fortschrittsvergleich:**
    - `unpackStorySlot(...)` + 1-Klick-Aktion *„Host-Stand aktivieren (mit Backup, S8.1)“* mit zwingendem `savesBackup("before-luzlink-coop-activate")`, Staging unter `staged-host-story/<SARCxxxx>/`, `coop-active-save.ini`-Sentinel und automatischem `savesRestore` per `GetProcAddress`; neuer `Check::Kind::Story`-Eintrag im F4-Verbindungs-Tab.
  - **S8.5* Zweistufiger Figurenwechsel-Schutz (`F12`, `[story] wheel=1`, `switch_mode=block|restore|swap`):**
    - Erweiterte 5-Hash-Charakterrad- & Schnellwahl-Sperre (Tastatur + Gamepad) standardmäßig im Koop aktiv; Früherkennung per `GET_PLAYER_SWITCH_STATE` + sofortiger Abbruch per `STOP_PLAYER_SWITCH` im Modus `block` **nur außerhalb aktiver Story-Missionen** (erzwungene Story-Wechsel laufen unangetastet durch `Ev::Cutscene 0x85`).
  - **Diagnose, Manifest & Verifikation (`build/s28s8`):**
    - F4-Diagnose-Zeile `DiagLookSpeech` & `diag-*.txt`-Block `Look & Speech (S2.5/S2.8) + Switch (S8.5)`, `manifests/LuzLink.luz.json` (`0 missing i18n.de`), `coretest: 7416 passed, 0 failed`, `tools/test.ps1 -BuildDir build/s28s8` (`all passed`), `tools/test-s28s8.py build/s28s8` (`PASS speech_s28_udp`), `tools/test-story.py` & `tools/test-storycoop.py` (`ALL PASSED`), `tools/audit-natives.py` (`0 unresolved, 0 blacklist, 0 ABI warnings`); [Live-Tests LK01–LK03, ST81, ST85](docs/live-tests.md#s25-s28-s81--s85--blick-stimme-host-stand-aktivierung--figurenwechsel-schutz-ports-27324--27334) offen.

## Bereit zur Spielabnahme · S13 (S13.1–S13.5) Discord Rich Presence, Live-Aktivitäten, Spieleinladungen & Kaltstart-Beitritt (2026-12-13)

- **S13.1–S13.5 Discord RPC & 1-Klick-Koop-Lobby**
  ([Doku](docs/discord.md) · [`core/include/luzlink/discord.h`](core/include/luzlink/discord.h),
  [`core/src/discord.cpp`](core/src/discord.cpp), [`core/include/luzlink/discord_pipe.h`](core/include/luzlink/discord_pipe.h),
  [`core/src/discord_pipe.cpp`](core/src/discord_pipe.cpp), [`plugin/discord_rpc.h`](plugin/discord_rpc.h),
  [`plugin/discord_rpc.cpp`](plugin/discord_rpc.cpp), [`plugin/view.h`](plugin/view.h), [`plugin/main.cpp`](plugin/main.cpp),
  [`plugin/ghost.h`](plugin/ghost.h), [`plugin/ghost.cpp`](plugin/ghost.cpp), [`plugin/card.h`](plugin/card.h),
  [`plugin/card.cpp`](plugin/card.cpp), [`manifests/LuzLink.luz.json`](manifests/LuzLink.luz.json),
  [`tests/discord.inc`](tests/discord.inc), [`tools/fakepeer.cpp`](tools/fakepeer.cpp),
  [`tools/test-discord.py`](tools/test-discord.py), [`docs/live-tests.md`](docs/live-tests.md)):
  - **S13.1 Native Win32-Named-Pipe-IPC (`\\.\pipe\discord-ipc-0..9`):**
    - Vollständig ohne externe `discord-rpc.dll`/Social-SDK-DLL; bounds-geprüftes `[uint32_le op, uint32_le len]`-Framing (`<= 64 KiB`), sicherer JSON-Parser (`<= 16` Schachtelungsebenen), `5 s`-Rate-Limit, `15 s`-Reconnect-Backoff.
    - **`0,00 ms` im Skript-Tick & `OV-15`-Hot-Reload-fest:** Eigener Hintergrund-Worker liest ausschließlich immutable `std::shared_ptr<const View>`, nutzt `PeekNamedPipe` + `stopEvent` + `FreeLibraryAndExitThread`, schickt bei `Einfg` sofort `SET_ACTIVITY: null` und ruft **null Spiel-Natives** auf.
  - **S13.2 & S13.3 GTA-VI-Anzeige, Charakter-Badges & dynamische Live-Aktivitäten:**
    - Unterstützt `status_display_type` (`0 = Spielname`, `1 = Zustand`, `2 = Details`), GTA-VI-Artwork-Keys (`gtavi_coop`, `gtavi_story`, `gtavi_heist`, `gtavi_chase`), dynamische Lead-Badges (`char_jason` / `char_lucia` live bei `T`-Rollentausch) und Sitzungs-Timer (`timestamps.start`).
    - Prioritätsleiter über alle Subsysteme: Niederschlag/Wiederbelebung (`S5.8`) > Zwischensequenz/Story-Mission (`S8.2`/`S8.7`) > Ladenüberfall (`S6.1`) > Polizei-Verfolgung (`★ 1–6`, `S3.4`) > Heli/Flugzeug/Boot/Drive-by/Gemeinsames Fahrzeug (`S4`) > Werkstatt/Safehouse/Laden/Nebenaktivität/Innenraum (`S7`/`S9`) > Freeroam (`> 320 m` getrennt + `· Pausiert`), inkl. SHA-256-abgeleiteter `party.id` (`[1, 2]` / `[2, 2]`, `privacy: 0`).
  - **S13.4 Volle Discord-Spieleinladungen (`+ → Zum Spielen einladen`), Ask-to-Join & 1-Klick-Direktbeitritt:**
    - Host übergibt bei `allow_join=1` seinen S1.10-`LZ-…`-Einladungscode als `secrets.join` (bei vollem `[2, 2]` automatisch entfernt; bei `allow_join=0` sauberer Info-Button-Modus ohne `secrets`-Kollision).
    - Abonniert `ACTIVITY_JOIN` und `ACTIVITY_JOIN_REQUEST`: eingehende Beitrittsanfragen erscheinen als `luzui`-Toast + ganz oben in F4 → *Sitzung* (`SEND_ACTIVITY_JOIN_INVITE` / `CLOSE_ACTIVITY_REQUEST`, `60 s` TTL, optional `auto_accept_friends=1`); eingehende `ACTIVITY_JOIN`-Secrets werden streng über S1.10 `decodeInvite()` geprüft und direkt als `Cmd::Join` (S1.10 + `SkyCam`-Anflug) gestartet.
  - **S13.5 Kaltstart-Auto-Join (`HKCU\Software\Classes\discord-<appid>`), Datenschutz, Diagnose & Offline-Tests:**
    - Admin-freie HKCU-Registrierung/Entfernung in F4 samt `mods\Luz\LuzLink\discord-launch.ps1` und `pending-discord-join.txt` (`180 s` TTL, Sofort-Löschung beim Einlesen, Vorrang vor `S1.7` `resume()`).
    - Neue Sektion `[discord]` in `LuzLink.ini` & `manifests/LuzLink.luz.json` (`i18n.de: 361/361, 0 missing`), F4-Diagnose-Zeile + `diag-*.txt`-Block `Discord RPC (S13)` (ohne Klartext-Einladungscodes), Live-Tests `DC01–DC08` (Port `27337`).
    - Verifiziert in `build/s13`: `coretest: 7374 passed, 0 failed`, `tools/test-discord.py build/s13` **ALL PASSED** (ohne installiertes Discord), `tools/test.ps1 -BuildDir build/s13` **all passed**, `tools/audit-natives.py --risky` (`0 unresolved, 0 blacklist, 0 ABI warnings`).

## In Arbeit · S11.2 `SkyCam`-Wechselfilter & Whoosh-Ton + S11.3 Sanfte Alpha-/Fade-Übergänge (2026-12-13)

- **S11.2 Filter & 3-Sprung-Whoosh-Ton beim `SkyCam`-Flug (`FX2`) sowie S11.3 Sanfte Alpha-/Fade-Übergänge (`[hud]`)**
  ([Konzept](docs/praesentation.md) · [Engine-Befunde](docs/research/praesentation.md) · `core/include/luzlink/presentation.h`,
  `core/src/presentation.cpp`, `plugin/presentation.h`, `plugin/presentation.cpp`, `plugin/skycam.h`, `plugin/game.h`,
  `plugin/game.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`,
  `plugin/card.cpp`, `manifests/LuzLink.luz.json`, `tests/presentation.inc`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    `GRAPHICS::_ANIMPOSTFX_PLAY_TAG` (`0x4750A74C6472A2B3`), `_ANIMPOSTFX_STOP_STACKHASH_POSTFX`
    (`0x0A91EC79125A3413`), `_ANIMPOSTFX_IS_STACKHASH_PLAYING` (`0x651F95D81107C58A`), `ENTITY::SET_ENTITY_ALPHA`
    (`0xE2618458F20896D4`), `GET_ENTITY_ALPHA`, `RESET_ENTITY_ALPHA` sowie `CAM::_INITIATE_SCREEN_FADE_OUT` /
    `_REVOKE_SCREEN_FADE_OUT` (eigene kollisionsfreie `fadeId = 0x4C5A5452` `"LZTR"`) per Disassembly als 100 %
    null-sicher verifiziert (`audit-natives.py`: 68 Dateien / 439 Unique-Hashes, `0 unresolved`, `0 blacklist`,
    `0 Source ABI warnings`).
  - **S11.2 `SkyCam`-Wechselfilter, Hop-Lichtimpulse, optionales `FX2`-PostFX & 3-Sprung-Whoosh-Ton:**
    Reiner Core-Sequenzer `PresentationEngine` für alle 8 Flug-Cues (`AscendHop1..3`, `PanWhoosh`, `DescendHop1..3`,
    `LandSoft`), `luzui`-D2D1-Vollbild-Wechselfilter (kühles Höhen-Blaugrün → warmes Abstiegs-Gold, Rand-Vignette,
    `200 ms`-Hop-Impulse auf dem Render-Thread bei `0,00 ms` Skript-Last), optionaler `[hud] skycam_postfx_hash`-Hook
    für `_ANIMPOSTFX_PLAY_TAG` mit garantierter Stop-Symmetrie sowie 8 einmalig im RAM synthetisierte 16-Bit-PCM-Whoosh-
    WAVs (`PlaySoundW` `SND_MEMORY | SND_ASYNC`, null Soundbank-Risiko).
  - **S11.3 Sanfte Alpha-/Fade-Übergänge:**
    Sanftes Puppen-Alpha-Einblenden (`0 → 255` in `450 ms`, abgeschlossen durch `RESET_ENTITY_ALPHA`) bei Spawn und
    S3.10-Fern-Rückkehr, sanftes Puppen-Alpha-Ausblenden (`255 → 0` in `550 ms`) vor `puppet_.destroy()` bei
    Verbindungsabbruch, smaragdgoldener Revive-Randimpuls bei S5.8-Wiederbelebung, weiche Schwarzblende inkl. harter
    `2400 ms`-Notfall-Rücknahme bei S8.8-Checkpoints sowie Übergangs-Blende bei Trennung und `Body::restore`.
  - **F4-Vorschau, Diagnose, Manifest & Tests (`build/s11`):**
    Offline- & Online-Vorschauaktionen in **F4 → Sitzung** (*„SkyCam-Effekt & Ton testen (S11.2)“*, *„Sanften Übergang
    testen (S11.3)“*), Diagnose-Zeile `DiagPresentation` & `Presentation (S11.2/S11.3)`-Block in `diag-*.txt`, 3 neue
    `[hud]`-Schalter in `manifests/LuzLink.luz.json` (`i18n.de: 361/361, 0 missing`), `tests/presentation.inc`
    (`coretest: 7374 passed, 0 failed`), `tools/test.ps1 -BuildDir build/s11` (`all passed`) und UDP-Regression
    `tools/test-presence.py build/s11` (ALL PASSED); [Spieltests FX01–FX06](docs/live-tests.md#s112--s113-skycam-filter-whoosh-ton--sanfte-übergänge-port-27323-konzeptpraesentationmd) (Port `27323`) offen.

## Abgeschlossen · Phase 0 / S12.10 Performance-, Absturz- & Native-Härtung (`OV-14`..`OV-17` & `OV-02`) (2026-12-13)

- **Phase-0-Vollhärtung ohne neue Gameplay-Features**
  ([Native-Prüfung](docs/research/natives-pruefung.md) · `tools/audit-natives.py`, `plugin/safe_ecs.h`,
  `plugin/main.cpp`, `plugin/view.h`, `plugin/card.h`, `plugin/card.cpp`, `plugin/card_comms.cpp`,
  `plugin/game.h`, `plugin/game.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `plugin/worldstate.h`,
  `plugin/worldstate.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`, `core/include/luzlink/diag.h`,
  `core/src/diag.cpp`, `core/include/luzlink/worldstate.h`, `core/src/worldstate.cpp`, `tests/coretest.cpp`,
  `../luzhook/luz/src/ui/overlay.cpp`, `../luzhook/src/outfit.cpp`):
  - **Paket A — Native-, Spinlock- & ABI-Absicherung (`OV-14` / `OV-17`):**
    - Neues statisches & Disassembly-Audit-Skript [`tools/audit-natives.py`](tools/audit-natives.py)
      (`--strict-abi`, `--depth 2` auf `game_scarlett_master.exe`): `68` Plugin-Dateien, `1.337` Aufrufstellen,
      `439` eindeutige Native-Hashes (`288 >= corroborated`, `151 < corroborated`, `7` `*_THIS_FRAME`-Globals),
      `0` Blacklist-Treffer (`docs/richtlinien.md` §4), `0` nicht aufgelöste Aufrufe, `0` Quellcode-ABI-Warnungen.
    - Abgesicherte ECS-/Entity-Vorbedingungen und lockfreie SEH-Leser in [`plugin/safe_ecs.h`](plugin/safe_ecs.h)
      (`readCurrentVehicleItemSafe`, `readVehicleDirtLevelSafe`, `isPedACopSafe`, `getDoorFromEntitySafe`,
      `hasScriptThreadTable`, `isAnimalSafe`, `isDangerousAnimalSafe`, `isLargeAnimalSafe`, `canMutateVehModItems`,
      `canUsePedSeat`, `canUsePedIntelligence`, `canSetVehicleHandbrake`, `canUsePedSky`, `canApplyOutfitCollection`,
      `canUsePedKitData`, `canUsePedWetness`, `canQueryLawVehicle`, `canQueryVehicleWindow`, `canSetTyresCanBurst`,
      `canDamageObjectFrag`); `_IS_CUTSCENE_PLAYING` (`body.cpp`, `mission.cpp`, `storycoop.cpp`) und
      `CREATE_ANIM_SCENE` (`storycoop.cpp`) mit `ecs::hasScriptThreadTable()` gegated; `SET_VEHICLE_STEER_BIAS`
      (`0x04EC2D10`) entfernt; vollständige `151`-Native-Prüfliste in
      [docs/research/natives-pruefung.md](docs/research/natives-pruefung.md) dokumentiert.
  - **Paket B — Race-freies `Einfg`-Hot-Reload & UI-Thread-Sicherheit (`OV-15`):**
    - `shutdownPlugin(bool)` mit atomarem `g_unloading`, sofortigem `keyboardHandlerUnregister` + `closeAllSockets` +
      `DiscordRpc::stop()` + `PresentationController::stopAudio()` (`PlaySoundW(nullptr, nullptr, 0)` gegen
      Async-Memory-WAV-UAF) in `onScriptGone` (idempotent zu `DllMain(DLL_PROCESS_DETACH)`), Event-Signal
      `g_beatStopEvent` für `pauseBeat` (`< 0,1 ms`) und `std::atomic<Ghost*> g_ghost` in `plugin/main.cpp`.
    - `Bridge::publish(std::shared_ptr<const View>)` mit unveränderlichen Snapshots ohne String-/Vektor-Tiefenkopien
      im `luzui`-Render-Thread (`plugin/view.h`), atomare UI-Zustände (`amount_`, `hudShown_`,
      `chatResetPending_`) und renderthread-exklusives `close()` in `Card` (`plugin/card.h`, `plugin/card.cpp`,
      `plugin/card_comms.cpp`), sowie `std::atomic` / `SRWLOCK g_wakeLock` im `luzui`-Overlay
      (`../luzhook/luz/src/ui/overlay.cpp`).
  - **Paket C — Performance-Umbau & Tick-Profiler (`OV-16` / `S12.5`):**
    - `netLock_` in `Ghost` eng auf `pollNet`, `flushNet`, `stop`, `goodbye`, Handshakes und punktuelle
      `link_`-Aufrufe begrenzt (`inControllers_`-Guard im synchronen Controller-Pfad — **niemals** über `draw()` oder
      `WAIT`), plus asynchroner 64-Bit-Model-Prewarmer (`prewarmModel64` mit `0x9DB903CF05D701C5` / `0x622A2E49ED7C4747`)
      in `Puppet`, `Body`, `Gunplay` und `SharedWorld::spawnCopy` (kein `251 ms`-Fiber-Blockieren mehr).
    - `SharedWorld` (`plugin/shared.h/.cpp`): `O(1)`-Hash-Index `byEntity_`, `allowedCache_`, entkoppelte
      Interaktions-/Ambient-Scans (`scanPhase_` @ `100 ms` vs. `ambPhase_` @ `250 ms` auf getrennten Ticks) und
      harte Tick-Budgets (`max. 2` Adoptions, `max. 1` schweres `readDescription` priorisiert für `PlayerVehicle`,
      `max. 1` `spawnCopy`, `max. 1` `applyDescription` pro Tick).
    - `WorldStateController` (`core/include/luzlink/worldstate.h`, `core/src/worldstate.cpp`, `plugin/worldstate.cpp`):
      `IplSliceAccumulator` zerlegt den Swiss-Table-IPL-Scan in **16 Zeitscheiben à 256 Gruppen** (`<= 132 KiB`/Tick).
    - Einmaliger `LocalFrameCache` pro Tick (`beginLocalFrame`) über `Ghost`, `LocalReader`, `SharedWorld` und alle
      Controller; `checksDirty_` drosselt `View`-Vergleiche auf `<= 4 Hz` bzw. Ereignisse; dauerhafter 7-Phasen-Profiler
      (`TickPhasesUs`: `pollNet`, `controllers`, `shared`, `worldState`, `sendLocal`, `draw`, `flushNet`) in `diag-*.txt`
      mit ratenlimitiertem `PROF slow tick > 5,0 ms`-Log ins `LuzHook.log`.
  - **Paket D & E — Bewegungsglätte (`OV-02`), Timer & Verifikation:**
    - `SyncMonitor::localThreshold(speed)` (`5.0f + 0.35f * speed`), 3-Stufen-Korrektur (`reconcile`), sowie `uint32_t`-Rollover-
      und `0`-Sentinel-Schutz (`timeDiff`, `now ? now : 1`) in `plugin/game.cpp` & `plugin/ghost.cpp`.
    - Neue Regressionstests (`testHardening()`) in `tests/coretest.cpp` (`IplSliceAccumulator`, `TickPhasesUs`,
      32-Bit-Timer-Rollover, `OV-02` & Wire/Link-Fuzzing): **`coretest` komplett grün**,
      `tools/test.ps1` (`all passed` für `build` & `build/hardening`), **`audit-natives.py --strict-abi` (`0` Fehler)**
      und **alle `28 / 28` Python-UDP-Suiten (`tools/test-*.py`) bestanden** (nach Anpassung des `story_save`-Verlust-Timeouts
      in `tools/test-dialogue.py` von `5 s` auf `7 s` analog `tools/test-mission.py` bei unveränderten Assertions).

## In Arbeit · S9.2 Innenräume & RAGE-Portal-Tracker-Refresh + S9.3 Nebenaktivitäten parallel (2026-12-13)

- **S9.2 Innenräume & RAGE-Portal-Tracker-Refresh sowie S9.3 Parallele Nebenaktivitäten (`Ev::Presence = 25`, `[world]`)**
  ([Konzept](docs/presence.md) · [Engine-Befunde](docs/research/presence.md) · `core/include/luzlink/presence.h`,
  `core/src/presence.cpp`, `plugin/presence.h`, `plugin/presence.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`,
  `tools/fakepeer.cpp`, `tools/test-presence.py`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    Alle 14 verwendeten `INTERIOR`-, `ENTITY`- und `TASK`-Natives (u. a. `GET_INTERIOR_AT_COORDS`,
    `PIN_INTERIOR_IN_MEMORY`, `UNPIN_INTERIOR`, `IS_INTERIOR_READY`, `FORCE_ROOM_FOR_ENTITY`,
    `CLEAR_ROOM_FOR_ENTITY`, `RETAIN_ENTITY_IN_INTERIOR`, `RESET_ENTITY_ALPHA`, `SET_ENTITY_VISIBLE`,
    `IS_PED_USING_ANY_SCENARIO`) per Disassembly auf NULL-Sicherheit und ABI verifiziert (`0 unresolved`,
    `0 blacklist`, `0 Source ABI warnings`, 437 Unique-Hashes geprüft).
  - **Core-Protokoll & Zustandsmaschine (`Ev::Presence = 25`, `PresenceOp 1..7`):**
    Bounds-geprüfter Wire-Codec für `InteriorEnter`, `InteriorRoomChange`, `InteriorExit`, `ActivityState`,
    `ActivityInvite`, `ActivityInviteReply` und `ActivityResult` inkl. 32er-Dedup-Ring, `250 ms` Türschwellen-Debounce,
    `1000 ms` Portal-Refresh-Cooldown, `1500 ms` SyncMonitor-Portal-Mute, überlaufsicherer `30 s`-Einladungs-Ablaufzeit
    und gleichzeitiger Non-Interference-Verfolgung unabhängiger Nebenaktivitäten.
  - **Plugin-Integration (`PresenceController`, `LocalFrameCache`, `< 0,05 ms @ 2 Hz`):**
    Koordinatenbasierte Interior-Auflösung (`GET_INTERIOR_AT_COORDS` mit `IS_VALID_INTERIOR`-Fallback), asynchrones
    Vorladen (`PIN_INTERIOR_IN_MEMORY` + `IS_INTERIOR_READY`), automatischer + manueller RAGE-Portal-Tracker-Refresh
    (`FORCE_ROOM_FOR_ENTITY` + `RETAIN_ENTITY_IN_INTERIOR` + `RESET_ENTITY_ALPHA` + `SET_ENTITY_VISIBLE`),
    garantierte `CLEAR_ROOM_FOR_ENTITY`/`UNPIN_INTERIOR`-Aufräumung bei Exit/Leave/`Einfg`, automatische
    Szenario-Erkennung außerhalb von Missionen sowie F4-Steuerung und optionale SkyCam-Beitrittsflüge.
  - **Diagnose, F4-UI, Manifest & Tests (`build/s9`):**
    `EvKind::Presence` + CSV-Spalten `ev_pres_in,ev_pres_out`, `Interiors & Activities (S9.2/S9.3)`-Block in
    `diag-*.txt`, F4-Sitzungsaktionen, Diagnose-Zeile & `[world]`-Schalter, 4 neue `[world]`-Einstellungen in
    `manifests/LuzLink.luz.json` mit 100 % `i18n.de`-Abdeckung, `tests/presence.inc`
    (`coretest: 7238 passed, 0 failed`), `tools/test.ps1 -BuildDir build/s9` (`all passed`), `fakepeer --scenario
    presence`, 2-Prozess-UDP-Test `tools/test-presence.py` (ephemerer Port `0`, 10 % Verlust + 25 ms Latenz:
    ALL PASSED), Regressionen (`test-streaming.py` & `test-storycoop.py` ALL PASSED);
    [Spieltests PR01–PR06](docs/live-tests.md#s92--s93-innenräume-portal-tracker--nebenaktivitäten-parallel-port-27335-konzeptpresencemd) (Port `27335`) offen.

## In Arbeit · S10.4 3D-Welt-Pings & S10.8* Bildschirmrand-Kompasspfeile (2026-12-13)

- **S10.4 3D-Pings (`Ev::Comms = 22` Sub-Tag `Ping3D = 4`) und S10.8* Bildschirmrand-Kompasspfeile**
  ([Konzept](docs/comms.md) · [Engine-Befunde](docs/research/comms-ping.md) · `core/include/luzlink/comms.h`,
  `core/src/comms.cpp`, `plugin/comms.h`, `plugin/comms.cpp`, `plugin/card_comms.cpp`, `plugin/ghost.h`,
  `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`,
  `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    `SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE` (`0x5CE1AA79C886F927`) und
    `SHAPETEST::GET_SHAPE_TEST_RESULT` (`0xAEF704E212175383`) per Disassembly geprüft (`0x01ABA22C`/`0x01ABA236`
    schreiben `endCoords`/`surfaceNormal` per `vmovaps` → zwingend `alignas(16)`-Puffer, `p5=TRUE` filtert sauber
    auf Ped/Vehicle/Object; `audit-natives.py`: `0 unresolved`, `0 blacklist`, `0 Source ABI warnings`).
  - **S10.4 3D-Pings (`Ping3D = 4`, `27 B` fix):**
    Kurzer Tastendruck (`B`, konfigurierbar via `[comms] ping_key`, oder **F4 → Sitzung → 3D-Ping setzen**) markiert
    den anvisierten Kamerapunkt oder heftet sich live an eine geteilte S3.1-Entity (`targetNetId`), eskaliert bei
    Doppel-Tipp (`<= 700 ms`, `<= 4 m`) automatisch auf `PingKind::Danger` (roter Puls), hält `6 s` (32-Bit-wrap-sicher,
    Ratenlimit `3` Burst / `1,5 s`) und spielt einen nicht-blockierenden In-Memory-PCM-Ping-Ton (`[comms] ping_sound=1`).
  - **S10.8* Bildschirmrand-Kompasspfeile (`computeEdgeArrow`, `[hud] edge_arrows=1`):**
    Sobald der Partner oder ein aktiver S10.4-Ping außerhalb des Sichtfelds liegt, zeigt `card_comms.cpp` (Render-Thread,
    null Spielaufrufe) eine dezente Rollen-/Ping-Pille mit gerichtetem Pfeil und Distanz am Bildschirmrand.
  - **Diagnose, Manifest & Tests (`build/s1048`):** Ping-Zähler in `DiagComms` & `diag-*.txt` (`Comms (S10)`),
    4 neue `[comms]`/`[hud]`-Einstellungen + Hotkey `B` in `manifests/LuzLink.luz.json` (**`i18n.de: 337/337, 0 missing`**),
    erweiterte Unit-Tests in `tests/comms.inc` (`coretest: 7238 passed, 0 failed`), `fakepeer --scenario chat` +
    2-Prozess-UDP-Test `tools/test-comms.py build/s1048` (`ALL S10 COMMS UDP TESTS PASSED`, sauber & 30 % Verlust) sowie
    `tools/test.ps1 -BuildDir build/s1048` (`all passed`);
    [Spieltests CH09–CH12](docs/live-tests.md#s10-karte-chat-und-partner-anzeige-port-27330-konzept) (Port `27330`) offen.

## In Arbeit · S8.3 Fern-Missions-Entities, S8.5 Figurenwechsel-Modus, S8.6 Dialoge/Anrufe & S8.10 Koop-Speichern (2026-12-13)

- **S8.3 Fern-Missions-Entities (`250 m`), S8.5 Charakterrad-Sperre & `switch_mode=restore|swap`, S8.6 Dialoge, Untertitel, Handy-Anrufe & Speech-Replay (`Ev::Dialogue = 29`) und S8.10 Koordiniertes Koop-Speichern (`SaveCheckpoint`/`SaveAck` auf `Ev::MissionState = 28`)**
  ([Konzept](docs/dialoge.md) · [Engine-Befunde](docs/research/dialoge.md) · `core/include/luzlink/dialogue.h`,
  `core/src/dialogue.cpp`, `core/include/luzlink/mission.h`, `core/src/mission.cpp`, `core/include/luzlink/entities.h`,
  `core/src/entities.cpp`, `plugin/dialogue.h`, `plugin/dialogue.cpp`, `plugin/mission.h`, `plugin/mission.cpp`,
  `plugin/shared.h`, `plugin/shared.cpp`, `plugin/economy.h`, `plugin/economy.cpp`, `plugin/ghost.h`,
  `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`,
  `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    Alle 6 neuen Lese-Natives (`AUDIO::_IS_ANY_CONVERSATION_PLAYING`, `AUDIO::IS_ANY_SPEECH_PLAYING`,
    `AUDIO::IS_SCRIPTED_SPEECH_PLAYING`, `AUDIO::_IS_PED_IN_ANY_CONVERSATION`,
    `MOBILE::_GET_PLAYER_MOBILE_PHONE_MODE`, `MISC::_IS_AUTO_SAVE_PENDING`) per Disassembly auf NULL-Sicherheit und
    ABI verifiziert (`0 unresolved`, `0 blacklist`, `0 Source ABI warnings`).
  - **S8.6 Dialoge, Untertitel & Handy-Anrufe (`Ev::Dialogue = 29`):**
    Bounds-geprüfter Wire-Codec (`ConversationStart`, `Line`, `ConversationEnd`, `PhoneCallStart`, `PhoneCallEnd`) mit
    32er-Dedup-Ring, Ratenlimit (`<= 6 Zeilen / 5 s`) und überlaufsicherem Ablauftimer; `2-Hz`-Observer im Skript-Fiber,
    `luzui`-Untertitel-Leiste unten mittig, „Partner telefoniert“-Pille oben mittig sowie optionales Puppen-Speech-Replay
    (`game::speak`, umschaltbar via `[story] dialogue_speech=1`) und F4-Test-Dialogzeile.
  - **S8.3 Fern-Missions-Entities (`250 m`):**
    Erweitert Host-Missions-Adoption (`SharedWorld`) und `EntitySync::publish`-Sichtweite für `kDescMission` während
    aktiver Host-Missionen auf `235/250 m` inkl. gedrosseltem `REQUEST_COLLISION_AT_COORD` (`> 150 m`), während
    `Ambient`-Entities strikt bei `140/150 m` bleiben.
  - **S8.5 Figurenwechsel-Optionen:**
    `[story] wheel` (Charakterrad-Sperre) sichtbar in F4 & Manifest sowie `[story] switch_mode=restore|swap`
    (`restore`: vereinbarte Koop-Rollen sicher wiederherstellen; `swap`: bei Story-Figurenwechsel kooperativen
    Rollentausch `roles_.ask` anstoßen).
  - **S8.10 Koordiniertes Koop-Speichern (`MissionOp::SaveCheckpoint = 8` / `SaveAck = 9`):**
    Host erkennt Auto-Saves (`_IS_AUTO_SAVE_PENDING` fallende Kante), Missions-Abschlüsse (`MissionOp::End{Passed}`)
    sowie den manuellen F4-Button „Koop-Fortschritt speichern (S8.10)“; Gast sichert `profile-<rolle>.json` atomar
    (`.tmp` → `MoveFileExW`) ohne seinen Einzelspieler-Spielstand anzutasten und bestätigt mit Digest (`SaveAck`).
  - **Diagnose, Manifest & Tests (`build/s83610`):** `EvKind::Dialogue`, CSV `ev_dlg_in,ev_dlg_out`, `Dialogue & Calls
    (S8.6)` & erweiterter `Mission & Save`-Block in `diag-*.txt`, F4-Diagnose/Aktionen/Einstellungen, 9 neue `[story]`-
    Schalter in `manifests/LuzLink.luz.json` mit 100 % `i18n.de`-Abdeckung (`311/311, 0 missing`), `tests/dialogue.inc`
    (`coretest: 6600 passed, 0 failed`), `fakepeer --scenario dialogue` & `--scenario story_save`, 2-Prozess-UDP-Test
    `tools/test-dialogue.py` (Port `0`, LAN + 15 % DSL-Verlust, ALL PASSED), Regressionen (`test-mission.py` &
    `tools/test.ps1 -BuildDir build/s83610` ALL PASSED);
    [Spieltests DG01–DG08](docs/live-tests.md#s83-s85-s86--s810-fern-missions-entities-figurenwechsel-dialoge--speichern-port-27334) (Port `27334`) offen.

## In Arbeit · S8.1*, S8.4*, S8.7, S8.8 & S8.9 Story-Koop (Save-Guard, Begleiter, Cutscenes, Ziele & Solo-Zuschau-Kamera) (2026-12-13)

- **S8.1* Gast-Autosave-Schutz (`H10`) & Staging (`F9`), S8.4* Begleiter-Hinweise & Cutscene-Freigabe (`F11`), S8.7 `fwAnimScene`-Cutscenes & Kino-Blende, S8.8 Missionsziele/Checkpoints & „Zum Missionsziel fliegen“ und S8.9 Solo-Auto-Zuschau-Kamera**
  ([Konzept](docs/story-coop.md) · [Engine-Befunde](docs/research/story-coop.md) · `core/include/luzlink/storycoop.h`,
  `core/src/storycoop.cpp`, `plugin/storycoop.h`, `plugin/storycoop.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    Alle verwendeten `SAVE`-, `ANIMSCENE`-, `CAM`-, `FADE`- und `BLIP`-Natives offline geprüft (`0 blacklist`,
    `0 unresolved`, `alignas(16)` bei `REMOVE_BLIP`). Disassembly belegt, dass `[gameBase + 0x9DF77C0]` sowohl
    `_SAVEGAME_IS_LOAD_PENDING` als auch `_REQUEST_AUTO_SAVE` steuert und `1.0.2.1` keinen frei parametrierbaren
    In-Place-Slot-Live-Load anbietet → absturzsicherer Zwei-Schichten-Schutz (`H10` + `F9`).
  - **Protokoll (100 % kollisionsfrei zu S8.2 `1..7` & S8.5 `0x85`):**
    - **`Msg::StorySync = 16`** (`StateKey 11`, `Channel::Self`, `0 B/s` im Leerlauf): bitmaskierter Echtzeit-Strom für
      Cutscene-Zeit, 20-Hz-Zuschau-Kamera (`camPos`, Radiant-Rotation, `fov`), Begleiter-Position und primäres Missionsziel.
    - **`Ev::Cutscene = 30` (Sub-Ops `1..5`):** `Start`, `End`, `SkipVote`, `SkipCommit`, `GuestStatus`.
    - **`Ev::MissionState = 28` (Sub-Ops `20..26`):** `ObjectivesSync` (bis zu 4 gelbe Blips + Zieltext),
      `CheckpointReset`, `SoloMissionState`, `CompanionHint`, `StoryDigest` (`S1.3*`), `SaveStageStatus`, `SpectatorMode`.
  - **Umsetzung aller 5 Säulen-Teile:**
    - **S8.1*:** Absturzsicherer H10-Schreibschutz (`FILE_ATTRIBUTE_READONLY` + `before-luzlink-story` +
      `story-save-guard.ini` mit Crash-Recovery), F9-Staging nach `staged-host-story.bin` und S1.3*-`flowDigest`-Abgleich.
    - **S8.4*:** Automatische Puppen-Freigabe während Cutscenes mit `500 ms`-Ruhefenster + `F11`-Begleiter-Hinweise
      (`VI_GET_SECONDARY_PLAYER_PED`) als HUD-Cue statt Zwangssteuerung.
    - **S8.7:** Nativer `ANIMSCENE`-Start bei registriertem `sceneHash` + automatischer Kino-Blenden-Fallback (Weg b,
      `_INITIATE/_REVOKE_SCREEN_FADE_OUT` + `luzui`-Banner) + beidseitige Skip-Abstimmung (per `[story]` umschaltbar).
    - **S8.8:** Bis zu 4 gelbe Missions-Blips (`COLOR_OBJECTIVE = 0x0490DEB3`, PID-Leak-Schutz), Zieltext-Banner,
      **F4 „Zum Missionsziel des Hosts fliegen“** (`SkyCam`) und automatische Checkpoint-/Fehlschlag-Rückholung.
    - **S8.9:** Bei Ein-Figuren-Missionen wechselt der Gast automatisch in die geglättete Host-Zuschau-Kamera
      (`CREATE_CAMERA_WITH_PARAMS`, sicher geparkter Gast-Körper) und kann jederzeit in F4 zwischen Zuschau-Kamera und
      Freigang umschalten.
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::StorySync`, CSV `story_in,story_out`, `Story Co-op` in `diag-*.txt`,
    F4-Sitzungsaktionen, Diagnosezeile, HUD-Banner & 8 neue `[story]`-Einstellungen mit 100 % `i18n.de`-Abdeckung
    (`296/296, 0 missing`), `tests/storycoop.inc` (`coretest: 6597 passed, 0 failed`), `fakepeer --scenario storycoop`,
    2-Prozess-UDP-Test `tools/test-storycoop.py` (Port `0`, 10 % Verlust + 25 ms Lag, ALL PASSED) + Regressionen
    (`test-story.py`, `test-mission.py`, `test-shops.py` ALL PASSED);
    [Spieltests SC01–SC06](docs/live-tests.md#s81-s84-s87-s88--s89-story-koop-port-27334-konzept) (Port `27334`) offen.

## In Arbeit · S8.2 Mission starten, Host-Vorrang & Flug-Einladung (2026-12-13)

- **S8.2 Mission starten (`Ev::MissionState = 28`, Host-Erkennung, Gast-Stillhalten & 30-s-`SkyCam`-Flug-Einladung)**
  ([Konzept](docs/mission.md) · [Engine-Befunde](docs/research/mission.md) · `core/include/luzlink/mission.h`,
  `core/src/mission.cpp`, `plugin/mission.h`, `plugin/mission.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `tools/audit-natives.py`):**
    `MISC::SET_MISSION_FLAG` (`0xA57D0A7C46C570F5` → schreibt globales Byte `[gameBase + 0x98F84A8]`), lockfreier
    SEH-Baseline-Read auf `0x98F84A8`, `ANIMSCENE::_IS_CUTSCENE_PLAYING` (`0x5729033625EDA6F2`),
    `HUD::_UI_IS_MISSION_HUD_ITEM_VISIBLE` (`0x2500C6A2BC6DF401`) und edge-only `LuzHook::flowRun` verifiziert
    (`0 unresolved`, `0 blacklist`); Fehl-Alias `IS_PLAYER_IN_CUTSCENE` (`_IS_PLAYER_IN_VEHICLE_TASK`) verworfen.
  - **Protokoll (`Ev::MissionState = 28`):** Bounds-geprüfter Wire-Codec für alle 7 Ops (`Start`, `Heartbeat`, `End`,
    `Invite`, `InviteReply`, `GuestConflict` sowie S8.8-Anker `Objective`) mit 32er-Dedup-Ring, 600-/1500-ms-Hysterese
    und `15 s`-Stale-Heartbeat-Fallback.
  - **Strikter Host-Vorrang & Gast-Stillhalten:** Gast sichert beim Beitritt seine `[0x98F84A8]`-Baseline, dämpft
    Solo-Missions-Trigger über `SET_MISSION_FLAG(TRUE)` und stellt die Baseline beim Verlassen/`Einfg`-Hot-Reload
    garantiert wieder her; bei lokalem Solo-Trigger meldet der Gast `GuestConflict` (max. `1 / 10 s`).
  - **Flug-Einladung (S9.5) & Cutscene-Freigabe (S8.4):** Automatische 30-s-`SkyCam`-Flug-Einladung bei Missionsstart
    (**F4 → Sitzung → Zur Mission des Hosts fliegen**), manueller F4-Test-Missions-Trigger für Ein-PC-Proben sowie
    saubere Puppen-/SyncMonitor-Freigabe während laufender Missions-Cutscenes (`cutscene_release=1`).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::MissionState`, CSV `ev_mission_in,ev_mission_out`,
    `Mission Start (S8.2)` in `diag-*.txt`, F4-Diagnosezeile „Story-Missionsstart (S8.2)“, Manifest-Seite
    „Story & Missions“ (`[story]`) mit 100 % `i18n.de`-Abdeckung (`273/273, 0 missing`), `tests/mission.inc`
    (`coretest: 6191 passed, 0 failed`), `fakepeer --scenario mission`, 2-Prozess-UDP-Test `tools/test-mission.py`
    (Port `0`, LAN + 15 % DSL-Verlust, ALL PASSED) & `tools/test.ps1 -BuildDir build/s82` (`all passed`);
    [Spieltests M01–M06](docs/live-tests.md#s82-mission-starten-port-27334) (Port `27334`) offen.

## In Arbeit · S7.2, S7.4, S7.5 & S7.6 Läden, Waffen-Aufsätze, Werkstatt & Unterkünfte (+ `LuzHook` Bargeld-Fix) (2026-12-13)

- **S7.2 Läden & `F8`-Schnell-Käufe, S7.4 Waffenladen & Waffen-Aufsätze, S7.5 Werkstatt & Live-Reparatur/-Wäsche und S7.6 Unterkünfte, 4-Platz-Tuning-Garage & kooperatives Schlafen**
  ([Konzept](docs/laeden.md) · [Engine-Befunde](docs/research/laeden.md) · `core/include/luzlink/shops.h`,
  `core/src/shops.cpp`, `plugin/shops.h`, `plugin/shops.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`,
  `../luzhook/src/cash.cpp`):
  - **Ursachen-Fix für `LuzHook`-Bargeld (`../luzhook/src/cash.cpp`):** Disassembly von
    `INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED` (`0x5C09919CEC2DCB5D`, `0x03E8A2D0 → 0x03EA8150`) belegt
    16-Byte-`Entity`-Aufruf (`vmovups xmm0, xmmword ptr [rax]`). `callCount()` übergibt jetzt beide 64-Bit-Zellen
    `pedRet[0]`/`pedRet[1]`, sodass `g_args[1]` nicht mehr mit `kCashItem` (`0x7C407083`) verschmutzt wird und
    `setStoryCash` zuverlässig funktioniert (`LuzHook.dll` neu bauen!).
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Null-Sicherheit und ABI aller S7.2-/S7.4-/S7.5-/S7.6-Natives
    verifiziert (`GET_CURRENT_PED_WEAPON_ENTITY_INDEX`, `_GET_CURRENT_WEAPON_OBJECT_COMPONENTS` mit RAGE-VI-`ManagedArray`-Layout
    `count @ +0x08 / stride @ +0x10 / elems @ +0x28`, `_ADD_WEAPON_OBJECT_COMPONENTS`, `_IS/_SET_FLASHLIGHT_ON_WEAPON_OBJECT`,
    `SET_VEHICLE_FIXED`, `SET_VEHICLE_DIRT_LEVEL`, `ADD_TO_CLOCK_TIME`, `_FORCE_SET_PED_ARMOUR_ON_BODY_PART`);
    Schein-Natives (`_SET_ITEM_COUNT_FOR_PED`, `GET_WEAPON_OBJECT_TINT_INDEX`) ausgeschlossen.
  - **Protokoll (`Ev::Economy = 24`, kollisionsfrei zu S7.1/S7.6/S7.7 `EconomyOp 1..10`):**
    Sub-Opcode `15` (`WeaponModsEvent`, variable Länge `15..79 B`, 0..16 Komponenten + Taschenlampen-/Schalldämpfer-Flags)
    und Sub-Opcodes `20..29` (`ShopEvent`, `36 B` fix: `ShopState`, `ShopPurchase`, `WorkshopState`, `WorkshopService`,
    `SafehousePresence`, `SafehouseInvite`, `SleepAsk`, `SleepCancel`, `SleepCommit`, `GarageRecall`).
  - **S7.2 + S7.4 + S7.5 + S7.6 Plugin-Umsetzung:**
    - S7.2: Freies gleichzeitiges Einkaufen + `currency_cash`-Abbuchungserkennung + F4-Schnell-Käufe (`Snacks $100`,
      `+120 Munition $150`, `Torso-Schutzweste $250`) als `F8`-Gast-Fallback.
    - S7.4: Automatisches Auslesen (SEH-gesichert) und Anwenden aller Waffen-Aufsätze/Finishes sowie der Waffen-Taschenlampe
      auf die Partner-Puppe beim Waffenwechsel und nach Käufen.
    - S7.5: Beifahrerschutz, Live-Sync über S4.4/S4.5 sowie F4-Schnell-Werkstatt (`Reparieren $250`, `Waschen $50`) mit
      sofortiger Übernahme am Fahrzeug des Partners.
    - S7.6: Unterkunfts-Präsenz & 30-s-Einladung, 4-Platz-Tuning-Garage (`mods\Luz\LuzLink\garage.ini` über S4.4/S4.9
      `SharedWorld::readVehicleDescription`/`spawnPersonalVehicle`) und kooperatives Schlafen (`+6 h`, nur bei Zustimmung beider).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Economy` (`ev_econ_in,ev_econ_out`), `Shops, Weapon Mods & Workshops
    (S7.2/S7.4/S7.5/S7.6)` in `diag-*.txt`, F4-Diagnosezeile, F4-Sitzungsaktionen & 6 neue `[economy]`-Einstellungen in
    `manifests/LuzLink.luz.json` mit 100 % `i18n.de`-Abdeckung (`269/269, 0 missing`), `tests/shops.inc`
    (`coretest: 5909 passed, 0 failed`), `fakepeer --scenario shops`, 2-Prozess-UDP-Test `tools/test-shops.py` (Port `0`,
    10 % Verlust + 25 ms Lag, ALL PASSED), Regressionen (`test-economy.py`, `test-robbery.py`, `test-wanted.py`,
    `tools/test.ps1 -BuildDir build/s7256` ALL PASSED);
    [Spieltests LA01–LA06](docs/live-tests.md#s72-s74-s75--s76-läden-waffen-aufsätze-werkstatt--unterkünfte-port-27333-konzept) (Port `27333`) offen.

## In Arbeit · S8.1 Spielstandskopie und S8.5 Figurenwechsel · 13.12.2026

- [Story](docs/story.md) mit expliziter Freigabe über F4, Gast-Backup, fragmentiertem Transfer über `Ev::SaveTransfer (27)`, SHA-256 und isoliertem RAM-Slot. Bereinigung bei Sitzungswechsel. Aktiver Gastspielstand bleibt unverändert. F9 und H10 offen.
- `Ev::Cutscene (30)` mit Untertyp 0x85 für Figurenwechsel, Regiepause und erneute Rollenzuweisung. Versuchsweise Radsperre über `story.wheel`. [F12-Befunde](docs/research/story.md) und [ST01–ST06](docs/live-tests.md#s81-und-s85-story).
- Diagnose, CSV, Core-Tests, `fakepeer --scenario story` und `tools/test-story.py`. Kein geändertes Aufnahmeformat.
- Build-Integration in `plugin/shops.cpp` mit SDK-Signaturen der Lebenspunkte und vorhandener Fahrzeugvorlage `Description::baseItem`.

## In Arbeit · S7.1, S7.6, S7.7 Wirtschaft, Unterkünfte & Inventar (2026-12-13)

- **S7.1 Geld & Gast-Koop-Profil, S7.6 Unterkünfte, Garagen & Immobilien und S7.7 Inventar-Items**
  ([Konzept](docs/wirtschaft.md) · [Wirtschaft](docs/wirtschaft.md) · `core/include/luzlink/economy.h`,
  `core/src/economy.cpp`, `plugin/economy.h`, `plugin/economy.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`,
  `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`, `manifests/LuzLink.luz.json`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `[0x0AAD44E0]`-Spinlock-Prüfung):**
    Lese-Natives (`_INVENTORY_GET_INVENTORY_ID_FROM_PED`, `_INVENTORY_GET_INVENTORY_IS_VALID`,
    `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID` für `currency_cash` `0x7C407083`, `GET_INTERIOR_FROM_ENTITY`,
    `IS_VALID_INTERIOR`, `GET_ROOM_KEY_FROM_ENTITY`) und `_APPLY_INVENTORY_ITEM_TO_PED` sicher verifiziert; vier
    RAGE-Script-VM-typgeprüfte Schreib-Natives (`_INVENTORY_ADD_ITEMS`, `_INVENTORY_SPEND_ITEM`,
    `_INVENTORY_USE_STACKABLE_ITEM`, `_INVENTORY_TRANSFER_ITEM`) sowie `PED::SET_PED_ARMOUR` (Sekunden-Timer) als
    gesperrt dokumentiert.
  - **Protokoll (`Ev::Economy = 24`):** Bounds-geprüfter Wire-Codec für alle 10 Ops (`CashTransfer`, `CashGrant`,
    `CashAck`, `ProfileDigest`, `PropertySync`, `PropertyAccessUpdate`, `PropertyInvite`, `PropertyInviteReply`,
    `ItemTransfer`, `ItemAck`) inkl. 64er-`txId`-Duplikat-Ring, Sliding-Window-Ratenlimit (`6 / 10 s`) und
    automatischem Rollback bei Ablehnung oder `8 s`-Timeout.
  - **S7.1 Gast-Koop-Profil & Bargeld:** Host bleibt auf Story-Bargeld; Gast sichert beim Beitritt sein
    Einzelspieler-Bargeld, lädt `mods\Luz\LuzLink\profile-<rolle>.json` (Bargeld, Waffen, Outfit, 4 Garagen-Slots,
    Immobilien, Inventar) über nicht-blockierendes `GetProcAddress(LuzHook.dll, "setStoryCash")` (`rc == 2`-Retry
    `>= 250 ms`), speichert periodisch & beim Verlassen und stellt das Einzelspieler-Bargeld sauber wieder her;
    direkte Anbindung an `WorldPropController::setCashHook` (S3.6) und Beute-Gutschriften (S6.4).
  - **S7.6 Unterkünfte & Garagen:** Registrierung & Teilen von Unterkünften/Garagen (`Alle` / `Mit Einladung` / `Privat`),
    30-s-Partner-Einladung mit sicherem Kollisions-Vorladen (S3.9-Interior-EntitySet-kompatibel) und bis zu 4
    Garagen-Fahrzeug-Slots im Koop-Profil (aufbauend auf S4.9).
  - **S7.7 Inventar-Items:** 8 Katalog-Items (`Snack`, `Energydrink`, `Medkit`, `Leichte/Schwere Weste` über GTA VIs
    6-Zonen-Rüstung `VI_GET/SET_PED_VITAL`, `Munitionspaket`, `Dietrich`, `Werkzeugset`) mit Profil-Persistenz,
    Verbrauchseffekten und atomarer Partner-Übergabe.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Economy`, CSV `ev_econ_in,ev_econ_out`, `Economy (S7.1/S7.6/S7.7)` in
    `diag-*.txt`, F4-Sitzungsaktionen, F4-Diagnosezeile & `[economy]`-Einstellungen, Manifest-Seite „Economy & Inventory“
    mit 100 % `i18n.de`-Abdeckung (`250/250, 0 missing`), `tests/economy.inc` (`coretest: 5909 passed, 0 failed`),
    `fakepeer --scenario economy|property|inventory`, 2-Prozess-UDP-Test `tools/test-economy.py` (Port `0`, LAN + 15 %
    DSL-Verlust, ALL PASSED) & `tools/test.ps1 -BuildDir build/s7` (`all passed`);
    [Spieltests EC01–EC08](docs/live-tests.md#s71-s76-s77-wirtschaft-unterkünfte--inventar-port-27333) (Port `27333`) offen.

## In Arbeit · S1.7 und S2.3+ (OV-02) · 13.12.2026

- [Partnerpause und Bewegungsabgleich](docs/bewegung.md) mit aktiver Sperre, sauberem Wiederanlauf, drei Korrekturstufen und tempoabhängiger [Diagnose](docs/diagnose.md). Kein neues Paketformat.
- Schleichgang, Deckung und Ragdoll als einzeln zuschaltbare Versuche. [Handlerbefunde](docs/research/bewegung.md) und [Spieltests](docs/live-tests.md) T78a, B04a, B05a und B07a ergänzt. Spielabnahme offen.
- Isolierter Build unter `build/ov02`. 4.532 Core-Prüfungen bestanden, Plugin und Manifest bestanden. Zwei lokale UDP-Prozesse bestätigen Pause und Wiederanlauf sowie die Gestenübertragung.

## In Arbeit · S6.1–S6.5 Überfälle, Geiseln, Beute & Flucht (S6.6 pausiert) (2026-12-13)

- **S6.1 Ladenüberfall zu zweit, S6.2 Fahndungs-Alarmkopplung, S6.3 Einschüchtern & Geiseln, S6.4 Beute teilen & Cash-Auszahlung und S6.5 Flucht & Verstecken (S6.6 Große Coups pausiert)**
  ([Konzept](docs/ueberfaelle.md) · [Engine-Befunde](docs/research/ueberfaelle.md) · `core/include/luzlink/robbery.h`,
  `core/src/robbery.cpp`, `plugin/robbery.h`, `plugin/robbery.cpp`, `plugin/wanted.h`, `plugin/wanted.cpp`,
  `plugin/ghost.h`, `plugin/ghost.cpp`, `plugin/view.h`, `plugin/main.cpp`, `plugin/card.h`, `plugin/card.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1 + `LuzHook`):** Nachweis, dass `GET_PED_MONEY`/`SET_PED_MONEY`
    nur 16-Bit-NPC-Taschengeld betrifft, während echtes Spieler-Bargeld über Inventar-Item `currency_cash` (`0x7C407083`)
    gelesen (`_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID`) und über `LuzHook.dll` `setStoryCash` (hot-reload-sicher per
    `GetProcAddress` mit asynchronem `rc==2`-Retry) ausgezahlt wird; ABI-Prüfung aller Ziel-, Szenario-, Law-Spotted-,
    Loot-Cash- und Geisel-Task-Natives (`GET_ENTITY_PLAYER_IS_FREE_AIMING_AT`, `_IS_PED_INTIMIDATED`,
    `IS_PED_USING_ANY_SCENARIO(ped, FALSE)`, `LAW::_GET_IS_PED_SPOTTED_BY_LAW(ped, 0)`, `_GET_LEFTOVER_LOOT_CASH_AMOUNT`,
    `TASK_HANDS_UP`, `UPDATE_TASK_HANDS_UP_DURATION`, `TASK_COWER`, `TASK_FLEE_PED`, `TASK_COMBAT_PED`).
  - **Protokoll (`Ev::Robbery = 23`, 32 B fix):** Bounds-geprüfter Wire-Codec für alle 10 Ops (`StoreThreat`, `StoreState`,
    `LootClaim`, `LootGrant`, `LootDeny`, `LootSplit`, `HostageIntimidate`, `HostageReaction`, `EscapeCover`, `EscapeClear`).
  - **S6.1 + S6.2 Ladenüberfall & Alarmkopplung:** Host-autoritativer Zustandsautomat (`Idle → Threatened → Emptying →
    LootReady → Escaping → Cooldown`), 1,5× schnellerer Fortschritt beim gleichzeitigen Bedrohen zu zweit, automatische
    S3.1-Adoption des Kassierers und sofortige 2★-Kopplung über `WantedController::reportCrime`.
  - **S6.3 Geiseln & Einschüchtern:** Besitzer-autoritative Reaktionen (`HandsUp` / `Cower` / `Flee` / `Fight` / `Released`,
    max. 24 aktive Geiseln, 12-s-Auto-Release) für Kunden/Passanten `< 16 m`.
  - **S6.4 Atomare Beute-Teilung (50/50 Standard):** 32er-Claim-Ring verhindert Doppel-Beute; konfigurierbar über
    `[robbery] split_mode=split|taker`; Anti-Inflations-Korrektur (`-partnerShare`) bei lokaler Engine-Gutschrift,
    echte Bargeld-Auszahlung über `setStoryCash` und S7.1-kompatibler `CashDelta`-Ledger-Fallback.
  - **S6.5 Koordinierte Versteck- & Tarnungs-Flucht:** Sobald beide gekoppelten Spieler `4 s` lang in einem fremden
    Versteck-Interior oder ungesehen in einem gewechselten Fluchtfahrzeug bleiben, löscht `WantedController::clearCoupledEscape()`
    samt `EscapeClear` die Fahndung für beide gemeinsam auf `0★`.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Robbery`, CSV `ev_rob_in,ev_rob_out`, `Robbery (S6.1-S6.5)` in
    `diag-*.txt`, F4-Diagnosezeile „Überfälle & Geiseln (S6.1–S6.5)“, F4-Sitzungsaktion „Kassen-Beute nehmen“,
    5 `[robbery]`-Manifest-Einträge mit 100 % `i18n.de`-Abdeckung (`224/224, 0 missing`), `tests/robbery.inc`
    (`coretest: 4532 passed, 0 failed`), `fakepeer --scenario robbery`, automatisierter 2-Prozess-UDP-Test
    `tools/test-robbery.py` (10 % Verlust + 25 ms Lag, ephemerer Port `0`) & `tools/test.ps1 -BuildDir build/s6`
    (`all passed`); [Spieltests RB01–RB06](docs/live-tests.md#s61s65-überfälle-geiseln-beute--flucht-port-27332-konzept) (Port `27332`) offen.

## In Arbeit · S4.1+, S4.2+ und S4.8 (13.12.2026)

- [Fahrzeuge](docs/fahrzeuge.md) erhalten Tür-Einstieg, Abwurfschutz, Fahrer-Radio und S3.1-Gespanne mit NetId-Anker. Das Szenario `passenger` prüft Senderwechsel und Abschleppen. E04 bei über 90 FPS bleibt offen. Die vorgeschlagene Physikadresse liegt mitten in einer Instruktion.

## In Arbeit · S5.8 Niederschlag/Wiederbeleben & S5.10 Nachladen/Waffenrad — Abschluss Säule 5 (2026-12-13)

- **S5.8 Tod, Niederschlag, Wiederbeleben & Koop-Respawn + S5.10 Nachladen, Munition & Waffenrad (Säule 5 im Code 100 % fertig!)**
  ([Konzept](docs/niederschlag.md) · [Engine-Befunde](docs/research/niederschlag.md) · `core/include/luzlink/downed.h`,
  `core/src/downed.cpp`, `plugin/downed.h`, `plugin/downed.cpp`, `plugin/game.h`, `plugin/game.cpp`, `plugin/damage.h`,
  `plugin/damage.cpp`, `plugin/card.cpp`, `plugin/card_comms.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 13 S5.8-/S5.10-Natives
    (`SET_PED_DIES_WHEN_INJURED`, `SET_PLAYER_CONTROL`, `DISABLE_PLAYER_FIRING`, `SET_PLAYER_INVINCIBLE`, 6-Zellen-`TASK_COWER`,
    `FREEZE_ENTITY_POSITION`, `RESURRECT_PED`, `MAKE_PED_RELOAD`, `SET_AMMO_IN_CLIP`, `SET_PED_INFINITE_AMMO`,
    `SET_PED_INFINITE_AMMO_CLIP` sowie Entdeckung der `vminss`-Logik in `SET_TIME_SCALE` + `_RESET_TIME_SCALE_EFFECTS`
    `0xE682DACD61620579` für echte Waffenrad-Zeitlupen-Neutralisierung).
  - **Protokoll (`Ev::Downed = 16`, 30 B fix):** Bounds-geprüfter Wire-Codec für `Downed`, `ReviveStart`, `ReviveCancel`,
    `ReviveComplete`, `GiveUp`, `Respawn` und `BothDownRespawn` inkl. 32er-`seq`-Dedup-Ring.
  - **S5.8 Niederschlag, Revive & Koop-Respawn (F6):** Fängt lokale LP vor `0` (sowie tödliche S5.6-Partnertreffer)
    in eine 30-s-Niederschlag-Phase ab (`SET_ENTITY_INVINCIBLE` + `SET_PLAYER_CONTROL(FALSE, 256)` + Bodenpose +
    Countdown-Banner mit `Rücktaste`-Aufgeben-Haltebalken); Partner belebt auf `< 2,5 m` per 2-s-`E`-Haltebalken unter
    dem Namensschild wieder (pausiert Bleedout, 50 % LP + 2 s Schonzeit); Bleedout/Aufgeben startet `SkyCam`-Koop-Respawn
    ohne Uhr-Zeitsprung (`BothDownRespawn` bei beiden am Boden, `RESURRECT_PED`-Fallback bei Soforttod, garantierte
    Steuerungs-Freigabe bei Leave/`Einfg`).
  - **S5.10 Nachladen & Waffenrad:** `Puppet::setCombat` spielt `CombatState::kReloading` über `SET_PED_INFINITE_AMMO_CLIP(FALSE)` +
    `SET_PED_INFINITE_AMMO` + `SET_AMMO_IN_CLIP(0)` + `MAKE_PED_RELOAD` echt auf der Partner-Puppe ab; `[combat] no_wheel_slowmo=1`
    neutralisiert die Einzelspieler-Waffenrad-Zeitlupe im Koop über `_RESET_TIME_SCALE_EFFECTS` + `SET_TIME_SCALE(1.0f)`.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Downed`, CSV `ev_down_in,ev_down_out`, `Downed & Reload (S5.8/S5.10)` in
    `diag-*.txt`, F4-Diagnosezeile „Niederschlag & Nachladen (S5.8/S5.10)“, S10.8-Partner-HUD `AM BODEN (XX s)` / `WIRD BELEBT`,
    7 neue `[combat]`-Manifest-Einträge mit 100 % `i18n.de`-Abdeckung (`217/217, 0 missing`), `tests/downed.inc`
    (`coretest: 4450 passed, 0 failed`), `fakepeer --scenario downed|reload`, automatisierter 2-Prozess-UDP-Test
    `tools/test-downed.py` (LAN + 15 % DSL-Verlust) & `tools/test.ps1 -BuildDir build/s58` (`all passed`);
    [Spieltests C07–C12](docs/live-tests.md#s58--s510-niederschlag-wiederbeleben--nachladen-port-27328-konzept) offen.

## In Arbeit · S1.10 Verbinden ohne Basteln (2026-12-13)

- **Einladungscode statt IP** ([Konzept](docs/verbinden.md)): F4 → Hosten zeigt `LZ-…` zum Kopieren; beim Beitreten
  einfügen. Alle Wege werden gleichzeitig versucht: LAN/VPN, öffentliche Adresse (STUN), IPv6, Router-Freigabe
  (NAT-PMP, UPnP), Relay. Der Code trägt den Fingerabdruck des Host-Schlüssels, ein falscher Host wird abgewiesen.
- **Antwortcode** `LR-…` für Hole-Punching, **LAN-Suche** („Im Netz“), eigenes **Relay** `tools/relay.py`.
- Verbindungsart (LAN · IPv6 · Direkt · UPnP · Relay · VPN) in Statuspille und F4; neue Schalter „Im Netz suchen“,
  „Router-Port öffnen“, „IPv6 nutzen“, STUN-Wahl (`[net]`, mit `i18n.de`); Diagnose-Zeile, `diag-*.txt`-Block,
  CSV-Spalten `meet_in,meet_out,path`.
- Pakettypen `0x13 Punch`, `0x14 Beacon`, `0x15 RelayHello`; Protokoll bleibt 5, `.lzlg` unverändert.
- Geprüft: `coretest` 4313/0, `tools/test.ps1`, `tools/test-verbinden.py` (8 Fälle) und alle übrigen
  `tools/test-*.py` gegen `build/s110`. **Im Spiel noch nicht geprüft** ([VB01–VB07](docs/live-tests.md)).

## In Arbeit · S5.5 Nahkampf & Takedowns + S5.6 Treffer & Schaden (inkl. S5.7 & S5.9) (2026-12-13)

- **S5.5 Nahkampf & Takedowns + S5.6 Autoritative Treffer & Schaden (inkl. S5.7 NPC-Todesbestätigung & S5.9 Friendly Fire)**
  ([Konzept](docs/schaden.md) · [Engine-Befunde](docs/research/kampf.md) · `core/include/luzlink/damage.h`,
  `core/src/damage.cpp`, `plugin/damage.h`, `plugin/damage.cpp`, `plugin/shared.h`, `plugin/shared.cpp`,
  `plugin/ghost.h`, `plugin/ghost.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 11 Kampf-Natives —
    insbesondere 6-Arg-/8-Zellen-ABI von `PED::APPLY_DAMAGE_TO_PED` (`0x29C0E72B968EA831`), 7-Zellen-`SET_ENTITY_HEALTH`,
    `IS_PED_IN_MELEE_COMBAT`, `GET_MELEE_TARGET_FOR_PED`, `IS_PED_PERFORMING_MELEE_ACTION(ped, -1, 0)` (erkennt jede
    aktive `CTaskMeleeActionResult`), `IS_PED_BEING_STEALTH_KILLED`, `GET_WEAPONTYPE_GROUP` sowie Bestätigung, dass
    `SET_PED_TO_RAGDOLL` in GTA VI `1.0.2.1` nicht existiert (stattdessen `SET_PED_CAN_RAGDOLL` + 13-Zellen-`APPLY_FORCE_TO_ENTITY`).
  - **Protokoll (`Ev::Damage = 15`, `Ev::Melee = 19`, `Msg::AimOrMelee = 13` auf `StateKey 8`):**
    Bounds-geprüfte Festlängen-Codecs (`40 B` `DamageEvent` für `Hit`/`Killed`/`FriendlyFireSync`, `30 B` `MeleeEvent`
    für `Strike`/`Heavy`/`Kick`/`Shove`/`Takedown`, `15 B` `AimOrMeleeState` im `Channel::Combat`, voll `.lzlg`-kompatibel).
  - **S5.6 Schaden, Aggregation & 6-Zonen-Rüstung:** Same-Tick-Bündelung für Schrotflinten/SMGs bei ~19 Hz Skript-Tickrate,
    Sliding-Window-Ratenbremse (`<= 16/s`, 32-Bit-überlaufsicher), 64er-`hitId`-Dedup-Ring, Kopfschuss-Erkennung
    (`2,0×` auf NPCs, `1,5×` auf Partner), GTA-VI-6-Zonen-Rüstungsabzug (`VI_GET_PED_VITAL`/`VI_SET_PED_VITAL`, ohne
    `-1/-1`-Slots anzutasten) und S3.4-Fahndungs-Hook (`WantedController::reportCrime`).
  - **S5.7 NPC-Todesbestätigung & S5.9 Friendly Fire:** Zuverlässiges `DamageOp::Killed` mit `killedConfirmed`-Sperre
    gegen veraltete `EntityFrame`-Wiederbelebung; `[combat] friendly_fire=0` Standard mit Defense-in-Depth auf Sender-
    und Empfängerseite, umschaltbar in F4 und vom Host über `FriendlyFireSync` synchronisiert.
  - **S5.5 Nahkampf & Takedowns:** Nahkampf-Haltung (`0 Hz` idle, `5 Hz` aktiv), `Ev::Melee` auf steigender Flanke
    inkl. Takedown-Erkennung (`IS_PED_BEING_STEALTH_KILLED`), Ausrichtung in Radiant (T05) und physischem Stagger-/Schubs-Impuls
    ohne Doppelschaden (LP/Rüstung laufen ausschließlich über S5.6).
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::AimOrMelee`, `EvKind::Damage`, `EvKind::Melee`, CSV-Spalten
    `melee_in,melee_out,ev_dmg_in,ev_dmg_out,ev_melee_in,ev_melee_out`, `Combat & Melee (S5.5/S5.6)`-Block in `diag-*.txt`,
    F4-Diagnosezeile „Kampf & Nahkampf (S5.5/S5.6)“, F4-Schalter „Friendly Fire (S5.9)“, 6 neue `[combat]`-Einträge mit
    100 % `i18n.de`-Abdeckung (`193/193`, `0 missing`) in `manifests/LuzLink.luz.json`, `tests/damage.inc` (`4223 passed,
    0 failed`), `fakepeer --scenario damage|melee` sowie automatisierter 2-Prozess-UDP-Test `tools/test-damage.py` (LAN +
    15 % DSL-Verlust); [Spieltests C01–C06](docs/live-tests.md#s55--s56-nahkampf-takedowns-treffer--schaden-port-27328-konzept) offen.

## In Arbeit · S10.1, S10.3, S10.5, S10.8 Blip, Wegpunkt, Chat, Partner-Anzeige (2026-12-13)

- **Partner-Blip (S10.1):** Punkt auf Minimap und Karte, an der Figur oder ab 150 m an der Position, in Figurenfarbe,
  ohne liegen bleibende Blips. Ersetzt den eigenen Fern-Blip von S3.10 (`[world] far_blip` gilt weiter).
- **Wegpunkt (S10.3):** Teilen als zusätzlicher Blip oder als eigener Wegpunkt (`[comms] waypoint`).
- **Chat (S10.5):** Taste `Y`, höchstens 180 Zeichen UTF-8, Spam-Schutz; das Spiel bekommt beim Tippen keine
  Tastatur.
- **Partner-Anzeige (S10.8):** Figur, Leben, Rüstung, Treffer-Blitz, Entfernung mit Richtungspfeil (`[hud] partner`).
- **Protokoll und Diagnose:** `Ev::Comms = 22`, F4-Zeilen, `diag-*.txt`, CSV `ev_comms_in/out`, Manifest mit
  deutscher Übersetzung.
- **Prüfung:** `tests/comms.inc`, `fakepeer --scenario chat`, `tools/test-comms.py`; `tools/test-streaming.py`
  läuft etwas länger (OV-10). **Im Spiel noch ungeprüft** ([Konzept](docs/comms.md),
  [Befunde](docs/research/blips.md), [CH01–CH08](docs/live-tests.md)).

## In Arbeit · S5.1–S5.4 Waffe, Schüsse, Zielen, Werfen (2026-12-13)

- **Zielen (S5.3):** Die Puppe hebt die Waffe im Stand, im Gehen und vom Beifahrersitz, mit Arm-/Kopf-IK und
  Rückstoß; Haltezeiten in Millisekunden, damit bei ~20 Skript-Ticks nichts flackert.
- **Schüsse (S5.2):** Schrot mit 8 Körnern, Schalldämpfer ohne Knall (`CombatState`-Flag 8, Format unverändert),
  höchstens 6 Schüsse je Zustand. Werfer und Wurfwaffen schießen keine Kugeln mehr (das erzeugte echte zweite
  Projektile).
- **Werfen und Raketen (S5.4):** Der Partner sieht Geschosse als harmlose Attrappe; die Explosion meldet allein der
  Werfer (`Ev::ProjectileExplosion = 18`, Sub-Tags 5/6). Der S3.7-Scanner rät währenddessen keine zweite.
- **F4, Manifest, Diagnose:** Seite „Kampf“ mit `[combat] aim`, `arm_ik`, `throwables`, `probe` (deutsch übersetzt),
  Diagnosezeile und `diag-*.txt`.
- **Prüfung:** `tests/gunplay.inc`, `fakepeer --scenario combat`, `tools/test-combat.py`. **Im Spiel noch ungeprüft**
  ([Konzept](docs/kampf.md), [Befunde](docs/research/combat.md), [KA01–KA07](docs/live-tests.md)).

## In Arbeit · S4.9 Eigene Fahrzeuge & S4.10 NPC-Autos klauen (2026-12-13)

- **S4.9 Eigene Fahrzeuge (Garagen-Snapshot, Mitbringen & Zugriffsrechte) + S4.10 NPC-Autos klauen (Carjacking)**
  ([Konzept](docs/vehowner.md) · [Engine-Befunde](docs/research/vehowner.md) · `core/include/luzlink/vehowner.h`,
  `core/src/vehowner.cpp`, `core/include/luzlink/entities.h`, `core/src/entities.cpp`, `plugin/vehowner.h`,
  `plugin/vehowner.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 11 Natives
    (`IS_PED_JACKING`, `GET_JACK_TARGET`, `IS_PED_BEING_JACKED`, `GET_PEDS_JACKER`, persistentes
    `SET_VEHICLE_DOORS_LOCKED` & `_SET_VEHICLE_DOORS_LOCKED_FOR_PED`, 4-Arg-`SET_VEHICLE_ON_GROUND_PROPERLY`,
    6-Zellen-`TASK_FLEE_PED` statt nicht-existentem `TASK_SMART_FLEE_PED`, 6-Arg-`TASK_COMBAT_PED` und
    `TASK_LEAVE_VEHICLE`).
  - **Protokoll (`Ev::VehicleAction = 17` Sub-Tags `15..18` + `Description::flags` Bit 7 `kDescPersonalVehicle`):**
    Kollisionsfrei neben S4.2/S4.3 (`1..7`) und S4.5/S4.6 (`8..14`). Festes, bounds-geprüftes 16-Byte-Wire-Format
    für `CarjackStart`, `CarjackAck` (inkl. `CarjackReaction` & `CarjackDenyReason`), `PersonalVehSync` und
    `PersonalVehDismiss`.
  - **S4.9 Eigene Fahrzeuge:** Lokaler Garagen-Snapshot (`mods\Luz\LuzLink\personal-vehicle.ini` mit 64-Bit-Modell,
    S4.4-Mod-Items, Preset, Schmutz, Fenstertönung & Kennzeichen), automatisches Bereitstellen neben dem Gast nach
    dem SkyCam-Beitrittsflug (`bring_on_join=1`), F4-Aktionen „Aktuelles Auto merken“ & „Eigenes Fahrzeug rufen“ sowie
    konfigurierbarer Partner-Zugriff (`Alle` / `Nur Beifahrer` / `Gesperrt`) mit persistentem Tür-Lock und harter
    S3.1-Takeover-Sperre.
  - **S4.10 NPC-Autos klauen:** Erkennt Carjacking auf fremdbesessenen S3.1/S3.3-Verkehrsautos mit NPC-Fahrer, wirft
    den NPC beim Besitzer sauber aus Sitz `-1` (Flucht via `TASK_FLEE_PED` bzw. Gegenwehr via `TASK_COMBAT_PED` für
    bewaffnete NPCs/Polizisten), stuft Auto auf `PlayerVehicle` & NPC auf `Interacted` hoch, meldet Diebstähle
    optional an S3.4 (`WantedController::reportCrime`, 1★/2★) und übergibt das Auto über ein 4,5-s-Yield-Fenster
    nahtlos per S3.1 `Ask → Give → Confirm` an den Dieb.
  - **Diagnose, UI, Manifest & Tests:** F4-Diagnosezeile „Eigene Autos & Klauen (S4.9/S4.10)“,
    `Personal & Carjack (S4.9/S4.10)`-Block in `diag-*.txt`, CSV `ev_veh_in,ev_veh_out`, 6 neue `[vehicles]`-Schalter
    mit 100 % `i18n.de`-Abdeckung (`155/155`, `0 missing`) in `manifests/LuzLink.luz.json`, `tests/vehowner.inc`
    (inkl. 256x Junk-Fuzzing, 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`, `3492 passed, 0 failed`),
    `fakepeer --scenario personal|carjack` sowie automatisierter 2-Prozess-UDP-Test `tools/test-vehowner.py` (LAN +
    15 % DSL-Verlust); [Spieltests VH07–VH12](docs/live-tests.md#s49--s410-eigene-fahrzeuge--npc-autos-klauen-port-27327-konzept) offen.

## In Arbeit · S4.4 Aussehen + S4.5 Schaden + S4.6 Licht/Hupe/Türen + S4.7 Alle Fahrzeugarten (2026-12-13)

- **S4.4–S4.7 Fahrzeugdetails, beidseitiger Schaden, Licht/Hupe & Fahrzeugarten** ([Konzept](docs/fahrzeuge.md) ·
  [Engine-Befunde](docs/research/fahrzeuge.md) · `core/include/luzlink/vehdetail.h`, `core/src/vehdetail.cpp`,
  `plugin/vehdetail.h`, `plugin/vehdetail.cpp`, `core/include/luzlink/entities.h`, `core/src/entities.cpp`,
  `plugin/shared.h`, `plugin/shared.cpp`, `plugin/game.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):**
    - S4.4-Nachweis über `--callers 0x4E68150`: GTA VI `1.0.2.1` nutzt das einheitliche Mod-Item-System für Lack,
      Preset, Felgen, Fenstertönung und Kennzeichentyp (keine GTA-V-Einzelsetter).
    - S4.6-Entdeckung im RAGE-VI-Lichtsystem (`0x0006BEE0` Swiss-Table): `_GET_LIGHTS_STATE` (`0x67AB7A0838693A63`)
      erwartet exakte 32-Bit-Lichtkanal-Hashes (`0xC6A2C4F2` Scheinwerfer, `0xE3A0BAC9` Fernlicht, `0xE91D4563`
      Blinker links, `0xF9C8D7FC` Blinker rechts); Hupe über `PED::_IS_PED_PRESSING_HORN` (`0x379EC409C764E2E7`),
      `_PLAY_VEHICLE_HORN_FOR_DURATION` und `_STOP_VEHICLE_HORN`.
    - S4.7-Entdeckung: Alle `IS_THIS_MODEL_A_*`-Natives lesen volle **64-Bit-Modell-Hashes** (`mov rcx, qword ptr [rax]`)
      und werden über volle 64-Bit-`lh::invoke`-Zellen gecacht aufgerufen; plus `SET_HELI_BLADES_SPEED`,
      `GET_LANDING_GEAR_STATE` / `CONTROL_LANDING_GEAR`, `IS_BOAT_ANCHORED` / `SET_BOAT_ANCHOR`.
  - **Protokoll (`Msg::VehicleDetail = 12` auf `StateKey 7` + `Ev::VehicleAction = 17` Sub-Tags `8..14`):**
    Vollständig kollisionsfrei neben S4.2/S4.3 (`Sub-Tags 1..7`). 23-Byte-`VehicleDetailState` (`5 Hz` bei Änderung,
    `1 Hz` Heartbeat) und 19-Byte-`VehicleDetailAction` (`Horn`, `DoorToggle`, `TyreBurst`, `WindowSmash`, `DoorBreak`,
    `VehicleExplode`, `DamageDelta`).
  - **S4.4 Live-Aussehen:** 2-Hz-Live-Watcher am eigenen Spielerfahrzeug (sofortiges `Life::Update` ohne Respawn),
    Schmutzpegel (`[0..1]`) jetzt auch bei Serienfahrzeugen angewendet, optionales `Description::plateText`
    (`kDescHasPlateText`, max. 8 ASCII-Zeichen, `0 B` wenn leer).
  - **S4.5 Beidseitiger Fahrzeugschaden:** Auch Nicht-Besitzer können geteilte Fahrzeugkopien beschädigen, Reifen
    zerschießen, Scheiben einschlagen oder sprengen (`[vehicles] remote_damage=1`) und melden neue Schäden mit
    Echo-Sperre (`600 ms`), Replay-Schutz und einmaligem Explosions-Latch an den Besitzer zurück.
  - **S4.7 Fahrzeugtyp-Profile (`VehicleKind`):** Eigene Snap-/Extrapolations-/Wellen-Z-Profile für `Car`, `Bike`,
    `Bicycle`, `Quad`, `Boat`, `Jetski`, `Heli` (`16 m` / `350 ms`, Rotor) und `Plane` (`28 m` / `450 ms`, Fahrwerk,
    bis `300 m/s`) sowohl in `SharedWorld` (S3.1) als auch in `Puppet` (S4.1 / F9 / `.lzlg`).
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::VehicleDetail` + CSV-Spalten `veh_detail_in,veh_detail_out`,
    `VehicleDetails (S4.4-S4.7)`-Block in `diag-*.txt`, F4-Diagnosezeile „Fahrzeugdetails & Typen (S4.4–S4.7)“,
    `[vehicles]`-Schalter (`damage`, `remote_damage`, `lights_horn`, `type_profiles`, `live_appearance`, `detail_probe`)
    mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`, `tests/vehdetail.inc` (inkl. 500x Junk-Fuzzing,
    32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario veh_damage|veh_types` sowie automatisierter
    2-Prozess-UDP-Test `tools/test-vehdetail.py`;
    [Spieltests VD01–VD06](docs/live-tests.md#s44s47-fahrzeug-aussehen-schaden-lichthupe--fahrzeugarten-port-27327-konzept) offen.

## In Arbeit · S4.2 Mitfahren & S4.3 Fahrerwechsel und Besitz (2026-12-13)

- **S4.2 Mitfahren & Drive-by + S4.3 Fahrerwechsel und Besitz** ([Konzept](docs/fahrzeuge.md) ·
  [Engine-Befunde](docs/research/fahrzeuge.md) · `core/include/luzlink/vehicles.h`, `core/src/vehicles.cpp`,
  `plugin/vehicles.h`, `plugin/vehicles.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `plugin/game.h`,
  `plugin/game.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis aller 10 Fahrzeug-,
    Sitz- und Drive-by-Natives (`GET_PED_IN_VEHICLE_SEAT`, `IS_VEHICLE_SEAT_FREE`, `GET_SEAT_PED_IS_USING`,
    `GET_SEAT_PED_IS_TRYING_TO_ENTER`, `IS_PED_GETTING_INTO_A_VEHICLE`, `GET_VEHICLE_PED_IS_ENTERING`,
    `SET_PED_INTO_VEHICLE`, 6-Arg-GTA-VI-ABI von `TASK_ENTER_VEHICLE`, `TASK_SHUFFLE_TO_NEXT_VEHICLE_SEAT` sowie
    Parameterzuordnung von `MISC::SHOOT_SINGLE_BULLET_BETWEEN_COORDS_IGNORE_ENTITY` mit `p9 = ignoreEntity` und
    `p10 = targetEntity`).
  - **Protokoll (`Ev::VehicleAction = 17`):** Kompaktes, bounds-geprüftes 14-Byte-Wire-Format mit Sub-Tags
    `SeatClaim` / `SeatGrant` / `SeatDeny` / `SeatRelease` / `DriverSwapAsk` / `DriverSwapAccept` / `DriverSwapDeny`
    (Sub-Tags `8..15` für S4.5/S4.6 reserviert), besitzer-autoritativer Sitzreservierung (5-s-TTL, 32-Bit-überlaufsicher),
    strikt geschütztem Fahrersitz (`DriverProtected`) und kooperativem Tausch-Zustandsautomat.
  - **Plugin-Integration (S4.2):** Automatisches Umleiten beim Einsteigen an partner-gefahrenen S3.1-Autos auf den
    nächsten freien Beifahrersitz (`TASK_ENTER_VEHICLE` ohne Herausziehen des Fahrers), Drive-by-Schüsse der Puppe
    von echten Ped-/Fensterkoordinaten mit Ignorieren der gemeinsamen Karosserie, Sitzwechsel-Nachführung auf der Puppe
    (`seatedSeat_`) sowie ruhigere Mitfahrt (`14 m`-Snap-Schwelle in `SharedWorld::followEntity` während Mitfahrt/Einstieg).
  - **Plugin-Integration (S4.3):** Nahtlose S3.1-Besitzübergabe (`Ask → Give → Confirm`) bei leerem Fahrersitz oder
    kooperativem Fahrersitz-Tausch (F4 → „Fahrersitz tauschen“) mit Erhalt von laufendem Motor (`kVehFlagEngineOn`),
    Handbremse und Geschwindigkeit; korrigiertes Driver-Yield-Bit in `SharedWorld::tick` verhindert `Life::Deny`, wenn
    der lokale Spieler Beifahrer ist oder den Sitz kooperativ abgibt.
  - **Diagnose, UI, Manifest & Tests:** `EvKind::VehicleAction` + CSV-Spalten `ev_veh_in,ev_veh_out`,
    `Vehicles (S4.2/S4.3)`-Block in `diag-*.txt`, F4-Diagnosezeile „Fahrzeuge & Mitfahren (S4.2/S4.3)“, F4-Sitzungsaktion
    „Fahrersitz tauschen“, neue INI-Sektion `[vehicles]` (`passenger_redirect`, `auto_takeover`, `auto_swap`, `driveby`,
    `probe`) mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`, `tests/vehicles.inc` (inkl. Junk-Fuzzing,
    32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`, `3304 passed, 0 failed`), `fakepeer --scenario passenger` sowie
    automatisierter 2-Prozess-UDP-Test `tools/test-vehicles.py` (LAN + 15 % DSL-Verlust);
    [Spieltests VH01–VH06](docs/live-tests.md#s42--s43-mitfahren-drive-by-und-fahrerwechsel-port-27327-konzept) offen.

## In Arbeit · S3.10 Streaming und Entfernung (2026-12-13)

- **S3.10 Streaming, Entfernungs-Hysterese & 1-Hz-Fernpräsenz** ([Konzept](docs/streaming.md) ·
  [Engine-Befunde](docs/research/streaming.md) · `core/include/luzlink/streaming.h`, `core/src/streaming.cpp`,
  `plugin/streaming.h`, `plugin/streaming.cpp`, `plugin/game.h`, `plugin/game.cpp`, `plugin/ghost.h`, `plugin/ghost.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis für
    `REQUEST_COLLISION_AT_COORD` (`0x9D5FCC36F5C8DF0E`), `SET_ENTITY_LOAD_COLLISION_FLAG` (`0x12B7F8D164611CE5`),
    `HAS_COLLISION_LOADED_AROUND_ENTITY` (`0xAD4630A3414E9FF6`), `MAP::BLIP_ADD_FOR_COORDS` (`0x09692FFDAAB262AC`),
    `HUD::SET_BLIP_COORDS` (`0x1DC2B631B0098B0A`) sowie die Pointer-ABI von `HUD::REMOVE_BLIP` (`0xB8555AB50D3C3625` —
    erwartet zwingend `&cell`, keinen nackten Integer).
  - **Protokoll (`Msg::FarPresence = 14`, `kStateKeyFarPresence = 9`, `Channel::World`):** 26-Byte-Fernpräsenzpaket mit
    1 Hz (`timeMs`, cm-Position, `heading`, `speed`, `interiorId`, `flags`) ersetzt bei >320 m die 30-Hz-Nahstreams
    (`Ped`, `Vehicle`, `Combat`, `Animation`, >95 % Bandbreitenersparnis) und bleibt abwärtskompatibel zu `PedState`-Peers.
  - **3-Zonen-Zustandsautomat (`Near` / `StreamingIn` / `Far`):** Hysterese `280 m / 320 m` (2 s Haltezeit), sicheres
    Parken statt Löschen der Puppe (schützt geliehene Story-`PERSCHAR`), Stummschalten des `SyncMonitor` im Fern-/Einladebetrieb,
    Kollisions-Vorladung mit `1,5 s`-Sicherheits-Timeout beim Wiedereintritt und `5 Hz`-Vorladung im äußeren Nahring (`>= 100 m`),
    sofortige Freigabe & Zielkoordinate für `SkyCam`-Partnerflüge sowie automatisch aufgeräumter Fern-Blip (`[world] far_blip=1`).
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::FarPresence` + CSV-Spalten `far_in,far_out`, `Streaming (S3.10)`-Block
    in `diag-*.txt`, F4-Diagnosezeile „Streaming & Entfernung (S3.10)“, `[world]`-Einstellungen (`streaming`, `streaming_hide`,
    `far_blip`, `streaming_probe`) mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`, `tests/streaming.inc`
    (inkl. 500x Junk-Fuzzing, 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario far|far_cycle` sowie
    automatisierter 2-Prozess-UDP-Test `tools/test-streaming.py`;
    [Spieltests ST01–ST06](docs/live-tests.md#s310-streaming-und-entfernung-port-27335-konzept) offen.

## In Arbeit · S3.7 Explosionen & Feuer + S3.8 Tiere + S3.9 Laufzeit-Weltzustand (2026-12-13)

- **S3.7 Feuer, Explosionen & Zerstörung** ([Konzept](docs/explosionen.md) · [Engine-Befunde](docs/research/explosionen.md) ·
  `core/include/luzlink/explosions.h`, `core/src/explosions.cpp`, `plugin/explosions.h`, `plugin/explosions.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis für `FIRE::ADD_EXPLOSION`,
    `FIRE::IS_EXPLOSION_IN_SPHERE`, `FIRE::START_SCRIPT_FIRE` (Arg 3 ist ein RAGE-VI-Managed-Pointer → strikt `0`
    übergeben, kein GTA-V-Integer!), `FIRE::STOP_FIRE_IN_RANGE` (kein `FIRE::REMOVE_SCRIPT_FIRE` in `1.0.2.1`),
    `FIRE::GET_CLOSEST_FIRE_POS` (erfordert zwingend `alignas(16) float[4]` wegen `vmovaps xmmword ptr [rcx]`!) sowie
    `FIRE::IS_ENTITY_ON_FIRE` / `START_ENTITY_FIRE` / `STOP_ENTITY_FIRE`.
  - **Protokoll (`Ev::ProjectileExplosion = 18`):** Sub-Tag-Struktur (`Explosion`, `FireStart`, `FireStop`, `EntityFire`,
    plus reservierte Sub-Tags `ThrowStart` / `ThrowCancel` für S5.4), sicherer Standard `[world] explosion_damage=0`
    (`damageScale = 0.0f`, optional umschaltbar auf `1`), 12-m-/1500-ms-Echo-Unterdrückung gegen Kettenreaktionen,
    Replay-/Raten-Schutz, 16-Bit-TTL-Feuer (`20 s`, max. 32 aktiv, sauberes Löschen bei Verlassen/Reload) und direkte
    S3.4-`WantedController::reportCrime`-Kopplung bei Gast-Explosionen nahe dem Host.
- **S3.8 Tiere & Wildtiere** ([Konzept](docs/tiere.md) · [Engine-Befunde](docs/research/tiere.md) ·
  `core/include/luzlink/entities.h`, `core/src/entities.cpp`, `core/src/wire.cpp`, `core/include/luzlink/population.h`,
  `core/src/population.cpp`, `plugin/shared.h`, `plugin/shared.cpp`):
  - **Offline-Engine-Verifikation:** `ENTITY::GET_IS_ANIMAL` (`0x0BAB99D665EFF0E3`), `_GET_IS_DANGEROUS_ANIMAL`
    (`0x78CFC908AAEA8DE0`) und `_GET_IS_LARGE_ANIMAL` (`0xCE42637BF7010096`) als fail-closed arbeitende ModelInfo-Checks
    verifiziert (`IS_PED_HUMAN` liefert bei ungültigen Handles `TRUE` und wird daher nicht für die Tier-Erkennung genutzt).
  - **S3.1- & S3.3-Integration ohne neue Msg-/Ev-IDs:** `kDescAnimal` / `kDescDangerousAnimal` / `kDescLargeAnimal` +
    `kPedFlagAnimalAlerted` / `kPedFlagOnFire` in `entities.h`; striktes Auslassen menschlicher Outfit-Kits & `TASK_HANDS_UP`
    auf Tieren; 3D-Flugführung für Vögel; sofortige Promotion gefährlicher/angreifender Tiere auf `EntityPriority::Interacted`;
    gleichberechtigte Teilnahme naher Umgebungstiere am S3.3-Ambient-Budget ohne Sonderdeckel (`[world] wildlife=1`).
- **S3.9 Laufzeit-Weltzustand der Story — IPLs & Interior-EntitySets** ([Konzept](docs/weltzustand.md) ·
  [Engine-Befunde](docs/research/weltzustand.md) · `core/include/luzlink/worldstate.h`, `core/src/worldstate.cpp`,
  `plugin/worldstate.h`, `plugin/worldstate.cpp`, `..\luzhook\sdk\inc\main.h`, `..\luzhook\src\outfit.cpp`):
  - **Offline-Engine-Verifikation & LuzHook-SDK-Brücke:** Vollständiges Layout der internen GTA-VI-1.0.2.1-IPL-Swiss-Table
    (`image + 0x9DF7928 / 0x9DF7930`, Gruppen-Stride `0x210`, 64-Bit-IPL-Hashes, `state != 3` aktiv) und des
    `CInteriorProxy`-EntitySet-Arrays (`image + 0x9E576C8`, `+0xFC` Count, `+0x100` Array, Stride `0x18`) disassembliert,
    als SEH-geschützte `LuzHook`-SDK-Exporte `getActiveIpls` & `getInteriorEntitySets` umgesetzt und per `GetProcAddress` +
    identischem SEH-Direkt-Fallback (plus optionalem `[world] world_extra_ipls`-Katalog) hot-reload-sicher eingebunden.
    64-Bit-IPL-Natives (`IS_IPL_ACTIVE_HASH`, `REQUEST_IPL_HASH`, `REMOVE_IPL`) über volle 64-Bit-`lh::invoke`-Zellen gerufen.
  - **Protokoll (`Ev::WorldState = 31`, im Reserve-Pool von `docs/richtlinien.md` §2.2 reserviert):** Host → Gast `Snapshot`
    + minimaler `Diff` (0 B im Leerlauf) + `AckRequest`, koordinaten-adressierte Interior-EntitySets (inkl. Nachziehen
    `< 60 m`), Story-Flow-Digest-Vergleich (`flowRun`) als Frühwarnung vor S8.1 sowie vollständiges Gast-Baseline-Tracking
    mit exaktem Rückrollen aller Overrides bei Sitzungsende/Reload.
- **Diagnose, UI, Manifest & Tests:** `EvKind::ProjectileExplosion` & `EvKind::WorldState` + CSV-Spalten
  `ev_expl_in,ev_expl_out,ev_wstate_in,ev_wstate_out`, Blöcke in `diag-*.txt`, F4-Diagnosezeilen „Explosionen & Feuer (S3.7)“
  und „Weltzustand & IPLs (S3.9)“, `[world]`-Einstellungen mit 100 % `i18n.de`-Abdeckung in `manifests/LuzLink.luz.json`,
  `tests/explosions.inc`, `tests/wildlife.inc`, `tests/worldstate.inc` (inkl. Junk-Fuzzing, Zeitüberlauf & 30-%-Verlust über
  `SimNet`), `fakepeer --scenario explosion|wildlife|worldstate` sowie automatisierte 2-Prozess-UDP-Tests
  `tools/test-explosion.py`, `tools/test-wildlife.py` und `tools/test-worldstate.py`;
  [Spieltests EX01–EX04, AN01–AN03, WS01–WS04](docs/live-tests.md#s37-feuer-explosionen--zerstörung-port-27329-konzept) offen.

## In Arbeit · S3.5 Türen & Tore + S3.6 Objekte, Pickups & Beute (2026-12-13)

- [Türen, Pickups & zerstörbare Objekte](docs/welt-props.md) & [Engine-/ABI-Befunde](docs/research/welt-props.md)
  (`core/include/luzlink/worldprops.h`, `core/src/worldprops.cpp`, `plugin/worldprops.h`, `plugin/worldprops.cpp`,
  `plugin/shared.h`, `plugin/shared.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Disassembly-Nachweis, dass sämtliche
    GTA-VI-Door-System-Natives (`_GET_DOOR_FROM_ENTITY`, `_HAS_DOOR_BEEN_REGISTERED`, `_GET_DOOR_TARGET_OPEN_RATIO`,
    `IS_DOOR_CLOSED`, `_IS_BROKEN_DOOR`, `_REQUEST_DOOR_FLAGS`, `_SET_DOOR_LOCK_STATE`, `_SET_DOOR_OPEN_RATIO`,
    `_CLOSE_DOOR`) volle **64-Bit-`doorId`** erwarten (kein 32-Bit-`Hash`-Abschnitt!) und persistent ohne `*_THIS_FRAME`-Lücken
    wirken; zudem `BLOCK_PICKUP_FROM_PLAYER_COLLECTION`, `SET_PICKUP_NOT_LOOTABLE`, `HAS_OBJECT_BEEN_BROKEN`,
    `_DAMAGE_OBJECT_FRAGMENT_BY_INDEX` und 64-Bit-Modell-ABI für `GET_CLOSEST_OBJECT_OF_TYPE` belegt.
  - **S3.5 Türen, Tore & Schranken (`Ev::WorldProp = 21`):** 64er-Tür-Ringtabelle mit Last-Writer-Wins (monotone Epoche,
    Host-Tiebreak, 400-ms-Echo-Sperre), strikter Host-Autorität für Missions-Türen (`kDoorFlagMission`), `DoorSnapshot`
    bei Join/Reconnect, verzögerter Anwendung beim Nachstreamen (`< 120 m`) sowie gefahrloser `5 Hz`-Interaktions- &
    Schadens-Watchlist (S2.4-Türgriff, freies Zielen, Kollision/Schaden — null Bulk-Lock-Faults).
  - **S3.6 Pickups & zerstörbare Objekte (`Ev::WorldProp = 21` + S3.1):** Remote-`Thing::Pickup`-Kopien persistent gegen
    lokale Selbst-Entnahme gesperrt; Owner-First-Arbitrierung (`PickupClaim` → einmaliges `PickupGrant` + `SharedWorld::removeById`
    bzw. `PickupDeny::AlreadyTaken`), typisierte Sofort-Wirkung (`Health`, `Armour`, `Weapon`, `Ammo`, `Cash`-Hook für
    S6.4/S7.1 + Feed) sowie Adoption dynamischer Objekte und Fragment-Sync (`PropBroken`).
  - **Overseer-Befund `OV-07` mitbehoben (`plugin/shared.cpp`):** S3.3-Gast-Bereinigung schont jetzt Peds in Innenräumen
    (`INTERIOR::GET_INTERIOR_FROM_ENTITY != 0`) sowie stationäre Scenario-Peds (`PED::IS_PED_USING_ANY_SCENARIO`).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::WorldProp` + CSV-Spalten `ev_worldprop_in,ev_worldprop_out`,
    `WorldProps (S3.5/S3.6)`-Block in `diag-*.txt`, F4-Diagnosezeile „Türen & Pickups (S3.5/S3.6)“, `[world]`-Schalter
    (`doors`, `pickups`, `objects`, `worldprops_probe`) mit vollständiger `i18n.de`-Übersetzung in `manifests/LuzLink.luz.json`,
    `tests/worldprops.inc` (inkl. Junk-Fuzzing, 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario doors`
    / `pickups` sowie automatisierter 2-Prozess-UDP-Test `tools/test-worldprops.py`;
    [Spieltests WP01–WP06](docs/live-tests.md#s35--s36-türen-pickups-und-objekte-port-27329-konzept) offen.

## In Arbeit · S3.3 Verkehr und Passanten (2026-12-13)

- [Verkehr und Passanten](docs/verkehr.md) & [F13 Engine-/ABI-Befunde](docs/research/verkehr.md)
  (`core/include/luzlink/population.h`, `core/src/population.cpp`, `core/include/luzlink/entities.h`,
  `core/src/entities.cpp`, `plugin/shared.h`, `plugin/shared.cpp`):
  - **Offline-F13-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Nachgewiesen, dass `*_THIS_FRAME`-Dichte-Multiplikatoren
    jeden Engine-Frame zurückgesetzt werden (`0x0062F310` / `0x0095C700`), GTA VI aber echte **persistente Obergrenzen**
    besitzt (`VEHICLE::_SET_VEHICLE_DENSITY_MULTIPLIER_CAP` `0x5500241FDEFFE663` für Zufalls- und Park-Fahrzeuge sowie
    `POPULATION::_SET_MAX_AMBIENT_PED_DENSITY_MULTIPLIER` `0x370CEFE995818886` für Ambient-Peds), die bei ~17–21 Hz
    VODKA-Tickrate lückenlos greifen und sich bei Trennung/`Einfg`-Hot-Reload zustandslos auf `1.0f` zurücksetzen lassen.
    `MISC::_INSERT_POP_MULTIPLIER_SPHERE` als Stub identifiziert; `ENTITY::GET_ENTITY_POPULATION_TYPE` (`{1, 3..6}` Ambient
    vs. `7/8` Mission) binär belegt.
  - **Core-Zustandsautomat & Protokoll (`Msg::Population = 15`, StateKey `10`, `EntityPriority::Ambient`):**
    17-Byte-Drahtformat (Host → Gast, `Channel::World`), `115 m / 130 m`-Nahbereichs-Hysterese mit Haltezeiten,
    `Pacer`-Stau-Skalierung (harter Ambient-Deckel `<= 32` bei garantierter `32`-Slot-Reserve für `Interacted`/`Mission`/
    `PlayerVehicle`), sofortiger Prioritäts-Aufstieg (`EntitySync::promote` & automatischer Aufstieg bei Übergabe),
    Kandidaten-Bewertung inkl. Insassen-Slot-Budget, gruppiertes Trimmen sowie Gast-Timeout-/Trennungs-Rückfall (`4 s`).
  - **Plugin-Adapter & strikter Schutz:** Gedrosselter `2 Hz`-Host-Scan & unauffällige Gast-Bereinigung (max. `3`/Scan,
    bevorzugt außerhalb des Blickfelds) mit striktem Schutz für Spieler, eigenes Auto, Puppe, `Body::owns`, Story-`PERSCHAR`,
    Missions-Entities, S3.1-Einträge und Fahrzeuge mit geschützten Insassen.
  - **Diagnose, UI, Manifest & Tests:** `MsgKind::Population` + CSV-Spalten `pop_in,pop_out`, Block in `diag-*.txt`,
    F4-Diagnosezeile „Verkehr & Passanten (S3.3)“, `[world]`-Einstellungen (`traffic`, `traffic_budget`, `traffic_radius`,
    `traffic_suppress`, `traffic_probe`) mit vollständiger `i18n.de`-Übersetzung in `manifests/LuzLink.luz.json`,
    `tests/population.inc` (inkl. 32-Bit-Zeitüberlauf & 30-%-Verlust über `SimNet`), `fakepeer --scenario traffic` /
    `traffic_split` sowie 2-Prozess-UDP-Test `tools/test-traffic.py`;
    [Spieltests TR01–TR06](docs/live-tests.md#s33-verkehr-und-passanten-port-27329-konzept) offen.

## In Arbeit · S3.4 Polizei und Fahndung (2026-12-13)

- [Realistische Koop-Fahndung](docs/fahndung.md) & [Engine-/ABI-Befunde](docs/research/fahndung.md)
  (`core/include/luzlink/wanted.h`, `core/src/wanted.cpp`, `plugin/wanted.h`, `plugin/wanted.cpp`, `plugin/shared.cpp`):
  - **Offline-Engine-Verifikation (`game_scarlett_master.exe` 1.0.2.1):** Verifiziertes ABI für `GET_PLAYER_WANTED_LEVEL` /
    `VI_RAISE_PLAYER_WANTED_LEVEL` / `CLEAR_PLAYER_WANTED_LEVEL` (alle auf `Entity`), `SET_CREATE_RANDOM_COPS` (persistent,
    kein `*_THIS_FRAME`) sowie die kritische GTA-VI-Besonderheit `SET_DISPATCH_COPS_FOR_PLAYER(incidentId, toggle)` +
    `LAW::_SET_INCIDENT_DISPATCH_ENABLED(incidentId, toggle)` über `LAW::_GET_WANTED_INCIDENT_FOR_PED(ped, 0, FALSE)`.
  - **Realistischer Nahbereichs-Modus als Standard (`WantedMode::Proximity`, `radius = 120 m`):** Gemeinsame Fahndung nur,
    wenn beide zusammen Verbrechen begehen (`<= 120 m` oder im selben Auto) oder direkt in eine laufende Schießerei einsteigen
    (`<= 55 m`, 2 s Haltezeit). Weit auseinander bleiben Fahndungssterne und lokale Polizei streng unabhängig. Trennen sich
    beide während einer Verfolgung (`> 180 m` für 3 s), entkoppeln sie sich ohne Stern-Lösch-Exploit und fliehen getrennt weiter.
    Optional umschaltbar auf `Immer gemeinsam` oder `Aus`.
  - **Protokoll (`Ev::Wanted = 20`), S3.1-Polizei-Sharing & F5-Zielerfassung:** Bounds-geprüfter 28-Byte-Codec (`State`,
    `CrimeReport`, `Decouple`) mit Host-Abstandsprüfung, Sequenzschutz und Gast-Dispatch-Sperre (keine Doppel-Polizei);
    Host teilt bei gekoppelter Fahndung aktive Streifenwagen (`_IS_LAW_ENFORCEMENT_VEHICLE` / Sirene) und Polizisten
    (`_IS_PED_A_COP` / im Kampf) über S3.1 und weist der Gast-Puppe temporär die Spieler-Relationship-Gruppe zu (F5).
  - **Diagnose, UI, Manifest & Tests:** `EvKind::Wanted` + CSV-Spalten `ev_wanted_in,ev_wanted_out`, Block in `diag-*.txt`,
    F4-Diagnosezeile „Fahndung & Polizei (S3.4)“, F4-Einstellungen unter `[world]`, vollständige `i18n.de`-Übersetzungen in
    `manifests/LuzLink.luz.json` (inkl. Behebung von `OV-01`), `tests/wanted.inc` (inkl. 30-%-Verlust über `SimNet`),
    `fakepeer --scenario wanted` sowie automatisierter 2-Prozess-UDP-Test `tools/test-wanted.py`;
    [Spieltests W01–W06](docs/live-tests.md#s34-polizei-und-fahndung-port-27329-konzept) offen.

## 0.13.0 · S3.1 Vollausbau: Gemeinsame Welt (2026-12-13)

- [Geteilte Entities](docs/entities.md) & [Engine-/ABI-Befunde](docs/research/entities.md) (`core/include/luzlink/entities.h`,
  `core/src/entities.cpp`, `core/src/wire.cpp`, `plugin/shared.h`, `plugin/shared.cpp`, `dev/luzhook/src/outfit.cpp`):
  - **LuzHook-SDK-Bridge + Hot-Reload-Fallback:** Neue build-unabhängige, SEH-geschützte Exporte `getVehicleModItems`,
    `applyVehicleModItems` und `getNearbyEntities` (alle aus `game_scarlett_master.exe` 1.0.2.1 verifiziert, einheitliches
    RAGE-VI-Managed-Value-Array). `LuzLink.asi` löst sie dynamisch per `GetProcAddress` mit identischem Direkt-Fallback auf.
  - **Volle Fahrzeug- & Ped-Beschreibungen + `Life::Update`:** Synchronisiert GTA-VI-Fahrzeug-Mod-Items (`_GET_MOD_ITEMS_ON_VEHICLE` /
    `_ADD_MOD_ITEM_TO_VEHICLE` / `_REMOVE_MOD_ITEM_FROM_VEHICLE`), Basis-Preset (`_GET_CURRENT_VEHICLE_ITEM` /
    `_APPLY_VEHICLE_PRESET_BY_HASH`), Schmutz (`[0..1]`), Fenstertönung, Kennzeichentyp sowie volle Ped-Outfit-Kits (bis 128,
    Wiederverwendung der S2.6-Bridge) — inkl. zuverlässigem `Life::Update` ohne Respawn und 0 Zusatzbytes bei leeren Listen.
  - **Ped-Bewegung, Sitzbindung & Fahrzeugstatus:** `EntityFrame` trägt `pedFlags` (Tot, Ragdoll, Flucht, Kampf, Hände hoch,
    Im Fahrzeug) + `vehicleId`/`seat` (`SET_PED_INTO_VEHICLE` in geteiltem Auto) sowie `vehFlags` (Motor, Licht, Sirene, Tot,
    Handbremse). Geteilte Peds laufen über `TASK_GO_TO_COORD_ANY_MEANS` + sanfte Korrektur statt zu rutschen.
  - **Übernahme, Missionen, Distanz-Übergabe & Härtung:** 128 Entities/Seite mit Prioritäts-Eviction (`Prop < Interacted < Mission < PlayerVehicle`)
    und Create-Burst-Pacing (`maxReliablePerTick = 8`); Übernahme eigener Treffer/Kollisionen + Auto-Insassen + automatische
    Host-Missions-Übernahme mit Pinning (S8.3-Vorbereitung); 64-Bit-Modellvalidierung (`IS_MODEL_VALID` direkt mit `uint64_t`);
    automatische Ped-Distanz-Übergabe (>35 m / <20 m, 2 s Haltezeit, 5 s Cooldown); gehärteter Ex-Besitzer-Lebenszyklus für
    übergebene native Engine-Fahrzeuge/-Peds.
  - **Diagnose, Einstellungen & Tests:** F4-Diagnosezeile „Geteilte Welt (S3.1)“, Block in `diag-*.txt`, Manifest-Seite
    `[entities]` (`enabled`, `missions`, `ped_handoff`, `appearance`, `probe`), `fakepeer`-Szenarien `convoy` & `handoff`,
    erweiterte Offline- (`tests/entities.inc`) und Live-UDP-Tests (`tools/test-entities.py`); [Spieltests E01–E12](docs/live-tests.md#s31-gemeinsame-welt) offen.

## In Arbeit · S2.6 Aussehen (2026-12-13)

- [Aussehen](docs/aussehen.md) ([Engine- & Native-Befunde](docs/research/aussehen.md), `core/include/luzlink/appearance.h`,
  `core/src/appearance.cpp`, `plugin/appearance.h`, `plugin/appearance.cpp`, `dev/luzhook/src/outfit.cpp`):
  - **LuzHook-SDK-Bridge (`getPedOutfitKits`, `applyPedOutfitKits`):** Offline aus `game_scarlett_master.exe` (1.0.2.1)
    verifiziertes ABI ohne feste RVAs — liest alle ausgerüsteten Kits (Kleidung, Frisur, Tattoos, Schmuck, Brille) aus
    dem Managed-Value-Array von `MISC::_GET_EQUIPPED_ITEM_KIT_DATA_FOR_PED` (SEH-geschützt) und wendet beliebige
    Kit-Listen + Basis-Outfit über temporäre Outfit-Collections (`_REQUEST_OUTFIT_COLLECTION` →
    `_INSERT_OUTFIT_COLLECTION_ITEM` → `_FORCE_APPLY_OUTFIT_FROM_COLLECTION_TO_PED` → `_RELEASE_OUTFIT_COLLECTION`)
    direkt auf die Puppe an; identischer Direkt-Fallback in LuzLink für sofortiges Hot-Reload per `Einfg`.
  - **Protokoll & Drosselung (`Ev::Appearance = 14`, `Msg::Appearance = 11`):** Kanonische, deduplizierte Kit-Liste
    (bis 128 Kits) + Basis-/Appearance-Hash + Dreck, Nässe (inkl. Haar-Nässe & `SET_PED_WETNESS_ENABLED_THIS_FRAME`),
    Schweiß, Blut und Sauberkeit (`0..3`). Zuverlässig im Koop, zeitgestempelt in lokalem Geist (`F9`) und `.lzlg`-Aufnahmen.
    Sofort bei Beitritt, Rollen-/Körpertausch und Kleidungswechsel; reine Oberflächenänderungen ab ≥ 5 % (bzw. `0 ↔ >0`)
    mit max. 1 Hz. Arbeitet strikt am Ped (Story-`PERSCHAR` unberührt), mit Modell-Wächter, 3-stufiger Apply-Kaskade,
    Retry-Backoff und 2-s-Oberflächen-Auffrischung.
  - **Diagnose, Einstellungen & `fakepeer`:** F4-Diagnose-Zeile „Aussehen (S2.6)“, Eintrag in `diag-*.txt`, CSV-Spalten
    (`appear_in/out`, `ev_appear_in/out`), Manifest-/INI-Seite `[appearance]` (`enabled`, `surface`, `probe`), sowie
    `fakepeer --scenario appearance` und `--outfit/--kit/--dirt/--wet/--sweat/--blood/--cleanliness`.
    Offline-Tests (`testAppearance`) grün; [Spieltests O01–O06](docs/live-tests.md#s26-aussehen) offen.

## In Arbeit · S2.7 Gesundheit, Rüstung, Ausdauer (2026-12-13)

- [Vitalwerte](docs/vitalwerte.md) (`core/include/luzlink/vitals.h`, `core/src/vitals.cpp`):
  - **Synchronisation (`Msg::Vitals = 10`, `Ev::Vitals = 13`):** Eigene 18-Byte-Nachricht (1 Hz Heartbeat + sofort bei
    Schaden/Heilung/Rüstungsänderung, Ausdauer auf 5 Hz gedrosselt) mit echten Ist-/Max-Werten für Leben, GTA-VI-Körperzonen-Rüstung
    (`VI_GET_PED_VITAL 0..5`, `-1/-1`-sicher + Einmal-Probe-Log ins `LuzHook.log`) und Ausdauer (`_GET_PED_STAMINA`, Zehntel).
    Kritische Übergänge (`Initial`, `Died`, `Respawned`, `ArmourBroken`) laufen zusätzlich zuverlässig über den Event-Kanal;
    `.lzlg`-Aufnahmen bleiben voll kompatibel (inkl. Fallback auf `PedState::health`).
  - **Puppe, Charakterwechsel & S5.6-Fundament:** Puppe bleibt lokal dauerhaft unverwundbar (`SET_ENTITY_INVINCIBLE` +
    `SET_ENTITY_CAN_BE_DAMAGED=TRUE` + defensiver LP-Schutz); `Puppet::pollHit()` beobachtet lokale Treffer (Waffe, Knochen,
    Schaden) als S5.6-Schnittstelle ohne lokalen LP-Abzug. `Body` (S2.1) nimmt Rüstungszonen und Ausdauer beim Rollenwechsel mit.
  - **Anzeige, Diagnose & `fakepeer`:** Namensschild mit Lebens- und Rüstungsbalken (grün/gelb/rot, „TOT“, 350-ms-Trefferblitz),
    F4-Zeile „Partner-Vitalwerte“ (Sitzung & Verbindung inkl. Ist/Max-Detailansicht), Feed-Meldung bei Tod/Respawn, S1.9-Zähler
    (`vitals_in/out`, `ev_vitals_in/out` im CSV & F4-Diagnose-Tab), `fakepeer --scenario vitals` + `--health/--armour/--stamina`.
    Offline-Tests (`testVitals`) und Live-UDP-Test grün; [Spieltests V01–V06](docs/live-tests.md#s27-gesundheit-rüstung-ausdauer) offen.

## 0.12.0 · S3.1 Gemeinsame Welt (2026-12-13)

- [Entity-Sync](docs/entities.md) für Fahrzeuge, Peds, Objekte und sichtbare Pickup-Kopien.
  Getrennte Netz-IDs, zuverlässiger Lebenszyklus und Übergabe, Zustandsstrom pro ID,
  Sichtbereich, Wiederbeitritt, S1.9-Abgleich und CSV. Die Puppe kann das geteilte Auto benutzen.
- Für beide Teilnehmer denselben Build verwenden. Das Kennzeichen für geteilte Fahrzeuge
  im PedState erfordert die neue Minor-Version. Ältere Aufnahmen bleiben lesbar.
- fakepeer mit `entity`, `entities`, `crowd` und `takeover`, coretest und
  `tools/test-entities.py`. [Spieltests E01–E08](docs/live-tests.md) offen.

## In Arbeit · S2.4 Animationen und Gesten (2026-12-13)

- [Gesten und Interaktionen](docs/animationen.md) (`core/include/luzlink/animation.h`, `plugin/gestures.h/cpp`):
  - Umschalt+F11 **und** F4 → Sitzung („Hände hoch / Hände runter“, Controller-tauglich) schalten Hände hoch/runter;
    echte Interaktionen (Telefon, Sitz, Tür, Gegenstand) lösen den 3-s-Timer sofort ab.
  - Telefon (inkl. sauberem `_DESTROY_MOBILE_PHONE_FOR_PED`-Aufräumen und Probe-Log), Szenariopunkte (inkl.
    500-ms-Prüflog), Tür und Gegenstand (S3.1-ID oder Objekt-/Anker-Facing ohne Heading-Überschreibung sowie
    `_GET_ITEM_INTERACTION_ENTITY_FROM_PED`-Fallback) und Hex-/Dezimal-Clip-Katalog in `[animation]` (`nodes=0` Standard).
  - Zuverlässige Wechsel (`Ev 10`), laufende Zustände (`Msg 8`, Same-Timestamp-Serial-Ersetzung & 32-Bit-Wrap),
    Aufnahmen (inkl. `forceRefresh()` bei Aufnahmestart in laufender Pose, A07), F4-Diagnose-Zähler (`Animation`),
    CSV und `fakepeer --scenario gesture --pose hands|phone|cycle`. Ingame-Abnahme A01–A08 offen.

## 0.11.0 · S1.9 Diagnose, Netz-Log und Desync-Anzeige (2026-12-13)

- **S1.9 Diagnose** ([docs/diagnose.md](docs/diagnose.md), `core/include/luzlink/diag.h`, `core/src/diag.cpp`):
  - **Netz-Log pro Sekunde (`TrafficLog`):** Zählt alle Paket-, Zustands- (`Ped`, `Vehicle`, `Combat`, `World`),
    Ereignis- (`Profile`, `World`, `Probe`, `Notice`, `Role`, `Pause`, `Motion`, `SyncCheck`) und Steuerarten
    (`Hello`, `Welcome`, `Refuse`, `Data`, `Bye`, `Ping`, `Pong`) pro Sekunde nach Anzahl und Bytes (Ein/Aus),
    zusammen mit Retransmits, verworfenen Paketen, S1.8-Budget (`statesHeld`, `statesDropped`, `pacerScale`),
    Playout-Anteilen (`Interp`/`Extrap`/`Held`), Puppenfehler, Sprüngen (`snaps`) und Frame-Rechenzeit (µs, S12.5).
    120-s-Ringpuffer + 64 Vorfälle; optionales CSV-Log (`mods\Luz\LuzLink\netlog-*.csv`, max. 10 Dateien) und
    Ein-Klick-Bericht (`mods\Luz\LuzLink\diag-*.txt`).
  - **Desync-Anzeige & S12.6-Fundament (`SyncMonitor`, `PosHistory`, `Ev::SyncCheck = 9`):** Alle 5 s Abgleich über
    sechs Achsen (Puppe lokal, Playout, latenzfreier Spiegel-Positionsabgleich zum selben Zeitstempel `T`, Rollen,
    Weltzeit/Wetter, Entity-Hash für S3.1/S12.6) mit Ampel (`Synchron` / `Abweichung` / `DESYNC`), Hysterese und
    Schutz gegen Fehlalarme bei Partner-Pause oder SkyCam-Flug.
  - **F4-Karte & Statuspille:** Eigener 4. Tab **Diagnose** (Synchronität, Pakete/s, Leistung, CSV-Log, Bericht
    speichern, optionale Leitungssimulation auch für echte Sitzungen). Statuspille meldet `· DRIFT`, `· DESYNC`,
    `· LOG` und `· SIM`.
  - **SimNet & `fakepeer`:** `SimNet` unterstützt jetzt Doppelpakete (`dup`), periodische Totalaussetzer (`blackout`)
    und getaggte UDP-Ziele. `fakepeer` hat `--net`, `--lag`, `--jitter`, `--loss`, `--dup`, `--blackout`, `--seed`,
    Szenarien (`--scenario circle|drive|shoot|burst|desync`), gezielte Desync-Injektion (`--desync pos|weather|role|entity`),
    `--netlog <pfad.csv>` und `--verbose`. Offline-Tests (`testDiag`, `testSimNetDiag`) grün; Spieltests D01–D06 offen.

## In Arbeit · S2.1 Die eigene Figur (2026-12-13)

- [Die eigene Figur](docs/figur.md) (`core/include/luzlink/body.h`, `plugin/body.cpp`): vollständiger
  Körper-Lebenszyklus mit offline getestetem Zustandsautomaten (`BodyController`, `BodySlotPool`, `WeaponQueue`).
  - **Fahrzeug & Sitz:** Fahrersitz/Beifahrersitz bleiben beim Umwandeln, Tauschen und Wiederherstellen erhalten.
  - **Alle Waffen & Munition:** Vollständiger Katalogtransfer (`weaponlist.h`) inkl. Munition über nicht-blockierende
    Warteschlange – hinein, beim Tausch und beim Sitzungsende zurück auf die Original-Figur. Gesundheit und Fahndung
    kommen mit; `SET_PED_INFINITE_AMMO_CLIP` wird beim Übernehmen einer Puppe sauber zurückgesetzt.
  - **SkyCam-Beitritt:** Gast wird bereits oben in 750 m Höhe unsichtbar umgewandelt und landet nahtlos als seine Figur.
  - **Sicherheit:** Kontext-Gate (Tod, Switch, Cutscene, Ragdoll, Fall, Einsteigen), verzögertes `restore()` ohne
    Original-Verlust, `EmergencyUnpark` bei Respawn auf geparkter Figur, 2-Slot-Pool ohne Leak (`Body::owns` schützt
    vor `Puppet`), automatisches Spielstand-Backup (`savesBackup("before-luzlink-body")`), Autosave-Wächter und
    PERSCHAR-Selbstheilung nach `Insert`-Neuladen (`[body]` in `LuzLink.ini`).
  - F4-Karte: Zeile „Körper“ und Notfall-Aktion „Original-Figur wiederherstellen“. Offline-Tests (`testBody`),
    Spieltests T86–T91 offen.

## In Arbeit · S2.3 Bewegung (2026-12-13)

- [Bewegung](docs/bewegung.md) mit zeitgestempelten Wechseln über `Motion` (Ev 8), auch bei fakepeer.
  Standdrehung, Sprung und Klettern, Leiter, Tauchtiefe, Ducken, Deckungsphasen und Fallschirm in P2.
  F9 hält Abstand und erhält dabei die vertikale Bewegung.
- Offline am 13.12.2026 im separaten Release-Build geprüft. 1.331 Prüfungen im gemeinsamen Stand
  bestanden, Plugin und Manifest geprüft. Keine Installation für diesen Test.
- Spieltests B01–B07 offen. Dauerhafte Deckung, Schleichgang und erzwungene Ragdoll-Pose bleiben offen.

## 0.10.0 · Senderaten und Budget (2026-12-13)

- **S1.8 Bandbreite** (`pacer.h`): Jede Art Zustand hat eine Rate nach Wichtigkeit: deine Figur und dein Auto
  30 Hz, Nahes 20 Hz, Fernes 2 Hz (`Pacer::rateFor` nach Entfernung, für S3.1), die Welt 1 Hz.
  - **Staukontrolle:** Verlust über 3 % (schnelles Maß `recentLoss`, jedes Paket zählt 1/16) oder ein Ping 150 ms über dem besten bremst alles auf 70 % (höchstens
    einmal pro Sekunde, bis ein Viertel, deine Figur nie unter 10 Hz). Jede ruhige Sekunde bringt 10 % zurück.
  - **Budget:** `Link::send` mit Priorität und Schlüssel; `setStateBudget` (Upload-Grenze, Karte und `[net]
    upload`). Was nicht passt, wartet ein Bild als neuester Stand, das Unwichtigste zuerst. Ereignisse, Acks und
    Pings zählen nicht.
  - **Gepackt:** Das Modell (8 Bytes) geht nur bei Änderung und einmal pro Sekunde mit: Figur 30 statt 38 Bytes,
    Auto 31 statt 39. Aufnahmen von vorher lesen sich weiter (an der Länge erkannt).
  - Karte: „Senderate“ (Verbindung), „Upload-Grenze“ (Einstellungen). Offline getestet: Raten, Drosseln und
    Erholen, Budget mit Prioritäten, Schlüssel, altes Format.
- fakepeer: `--drop N` (verwirft N % des Eingangs, 20 s an, 20 s aus).

## 0.9.0 · Pause, Aussetzer, Fortsetzen (2026-12-13)

- **S1.7 Pause:** Läuft das Spiel ohne Skripte (Pausemenü, Ladebildschirm), hält ein eigener LuzLink-Faden die
  Verbindung am Leben und meldet dem Mitspieler „pausiert“ (neues Ereignis `Pause`, Ev 7). Karte: „MITSPIELER
  PAUSIERT“, Namensschild „· pausiert“. Der Faden ruft keine Spielbefehle auf; Zustände aus der Pause verfallen,
  Ereignisse warten auf das nächste Bild.
- **Aussetzer:** Die Verbindung hält jetzt 12 s Stille aus (vorher 5 s). Ab 1,5 s zeigt die Karte „VERBINDUNG HAKT“.
  Bricht sie doch ab, behältst du deine Figur eine Minute lang: kommt der Mitspieler wieder, geht es dort weiter.
- **Fortsetzen nach Neustart:** Die laufende Sitzung steht in `settings\LuzLink.ini` `[session]`. Nach einem
  Neustart oder Absturz innerhalb von 15 Minuten hostet LuzLink wieder bzw. tritt mit dem Flug wieder bei, sobald
  du 3 s in der Welt bist. Absichtliches Verlassen löscht das. Schalter „Nach Neustart fortsetzen“ (`[net] resume`).
- fakepeer: `--pause-every N` (alle N s für 10 s pausiert).

## 0.8.0 · Rollen und Figurentausch (2026-12-13)

- **S1.5 Rollen** ([docs/rollen.md](docs/rollen.md)): Einer ist Lucia, einer Jason. Der Host behält seine Figur,
  der Gast wird automatisch die andere.
  - Allein wechseln ist während der Sitzung gesperrt: LuzLink setzt dich zurück.
  - **Charakter tauschen** nur gemeinsam: neben dem Mitspieler T halten (Pad: Steuerkreuz links) oder in der Karte.
    Fragen beide innerhalb von 20 s, tauschen beide sofort (der Host entscheidet).
  - Neues Ereignis `Role` (Assign, Ask, Cancel, Go). `roles.h` ist offline getestet: Zuteilung, Tausch in beide
    Richtungen, doppeltes Go, Ablauf, Go vom Gast wird ignoriert.
- **S2.1 Die eigene Figur** (`body.h`): `_CHANGE_PLAYER_TO_PED` auf eine eigene, sichtbare Hauptfigur (T73 per
  Konsole geprüft).
  - Die verlassene Figur des Spiels wird geparkt. Die Waffe in der Hand kommt mit.
  - Beim Sitzungsende geht es zurück in die Figur des Spiels.
- Die Puppe folgt der Rolle des Mitspielers und wird nach einem Tausch neu erzeugt.
- Karte: unter Sitzung die Zeilen „Figuren“ und „Charakter tauschen“. Unter dem Namensschild der Tausch-Hinweis mit
  Haltebalken.
- fakepeer: Er teilt als Host die Rollen zu und stimmt einem Tausch nach 2 s zu (`--no-swap`: nie).

## 0.7.0 · Versionen und Kompatibilität (2026-12-12)

- **Protokoll 5** (S1.3, [docs/handshake.md](docs/handshake.md)).
  - Das Hello trägt die LuzLink-Version.
  - Der Host weist ab bei anderem Protokoll, anderem Spiel-Build oder anderer LuzLink-Haupt-/Nebenversion. Ein
    anderer Patch geht durch.
  - Das Refuse nennt jetzt Build, LuzLink- und LuzHook-Version des Hosts. Ein 0.6.0-Gast hört „anderes Protokoll“,
    statt nur zu warten.
  - Der Host meldet, wen er abgewiesen hat und warum.
- **Profil mit Mod-Liste:** Name und Version jedes eingeschalteten Mods aus seinem Luz-Manifest. LuzLink und LuzHook
  stehen auf eigenen Zeilen.
- **Regeln in `compat.h`**, offline getestet: Sperre oder Hinweis für Spiel-Build, LuzLink, LuzHook, Figuren (beide
  dieselbe) und Mods (fehlt / andere Version).
- **Karte:**
  - Neuer Abschnitt **Kompatibilität** unter Verbindung, fünf Zeilen mit grün/gelb/rot. Das Detail nennt beide Seiten
    und jeden Mod-Unterschied.
  - Der Zustand zeigt die Zahl der Hinweise.
  - Abweisungen stehen als deutscher Satz mit beiden Versionen.
- fakepeer: `--as-version`, `--as-build`, `--as-hook`, `--lead lucia|jason`, `--mods "A 1.0,B 2"`.

## 0.6.0 · Der Kanal und die Luz-Karte (2026-12-12)

- **Protokoll 4: ein verschlüsselter, zuverlässiger Kanal** (S1.2, [docs/kanal.md](docs/kanal.md)).
  - Handshake mit ECDH P-256 und HKDF-SHA256 über den ganzen Handshake. Jedes Paket ist AES-256-GCM, alles mit
    Windows-CNG, ohne fremde Bibliothek.
  - Replay-Fenster mit 128 Paketen. Abweisen mit Grund (Protokoll, Spiel-Build, schon besetzt).
  - Sicherheitscode zum Vergleichen (6 Ziffern).
  - Zustände bleiben unzuverlässig. Ereignisse kommen genau einmal und in Reihenfolge an, bis 256 KB, in Teilen.
  - Acks mit 128 Bits, RTO nach RFC 6298, schnelles Neusenden. Alles eines Frames geht am Ende des Frames in einem
    Paket raus. Ping und Pong bei Stille.
  - coretest: Testvektoren, Angriffe, 1000 Ereignisse und 256 KB bei 30 % Verlust.
- Ereignisse (`events.h`): Profil (Name, Figur), Wetterwechsel des Hosts (jetzt sicher), Kanal-Test (Probe und
  Echo), Kurzmeldung.
- **Die F4-Karte im Luz-Design** (luzui, wie Luz und LuzMenu), eine Karte zur Zeit (CardLock 3). Tabs:
  - **Sitzung:** Hosten, Beitreten, Erneut, Zum Mitspieler fliegen (S9.4), Verlassen, deine Adressen (Enter
    kopiert).
  - **Verbindung:** Zustand, Mitspieler, Ping mit Balken, Verlust, Daten, Verschlüsselung, Sicherheitscode,
    Ereignisse, Kanal testen.
  - **Einstellungen:** Name, Port, Statusanzeige, Namensschild.
- Bei geschlossener Karte: Statusanzeige oben links und Namensschild mit Entfernung, beide im Luz-Stil. Meldungen
  gehen in den Luz-Feed.
- Das alte F4-Fenster und das Textfeld (lobby, hud) sind weg.
- Nach T63: Der Kopf heißt „luz LINK“. LuzMenu (LuzHook) blendet seine HUD-Anzeigen unter jeder Luz-Karte aus, nicht
  nur unter Luz. Pad-Tasten zählen nur einmal (LuzHook gibt sie schon als Tasten weiter). Links/rechts wechselt
  immer den Tab, Esc/B geht Schritt für Schritt zurück. Beim Entladen (Neuladen, Spielende) bekommt der Mitspieler
  sofort ein Bye statt 5 s Stille. Das Kanal-Testergebnis steht auf Deutsch. Virtuelle Adapter (Hyper-V, WSL, VirtualBox, VMware) stehen nicht mehr unter „Deine Adressen“.
- fakepeer spricht Protokoll 4: Er zeigt den Sicherheitscode, schickt den Kanal-Test zurück und zeigt Ping, Verlust
  und Ereignisse.

## 0.5.0 · Flug beim Beitreten (2026-12-12)

- Beim Beitreten fliegt eine Skript-Kamera wie beim Figurenwechsel des Spiels in drei Sprüngen hoch (40, 220,
  750 m), wartet oben auf die Verbindung, schwenkt zum Host und springt dort herunter. Oben wirst du unbemerkt neben
  den Host gesetzt (zu Fuß 2 m hinter ihm, im Auto mit dem Auto 4 m neben ihm): Beitreten heißt jetzt, beim Host zu
  landen. Ohne Antwort nach 15 s kommt sie dort herunter, wo du warst.
- fakepeer `--stand X Y Z`: ein Host, der woanders steht.

## 0.4.1 · Adresse tippen (2026-12-12)

- Im Join-Feld kommen Ziffern, Punkt und Doppelpunkt direkt von der Taste, unabhängig vom Layout (deutsches Layout:
  „127.0.0.1:27320“ kam als „127.0.0.1.2320“ an). Der Port darf auch nach Leerzeichen, Komma, Schrägstrich stehen oder
  als fünfte Zahl (`127.0.0.1.27320`).

## 0.4.0 · Gemeinsame Welt: Zeit und Wetter (2026-12-12)

- Neue Nachricht **World** (Protokoll 3): Der Host schickt jede Sekunde Uhrzeit und Wetter (`GET_CURR_WEATHER_STATE`:
  vorher, nachher, Übergang), der Gast übernimmt sie (`SET_CLOCK_TIME` ab 2 Spielminuten Abweichung,
  `SET_CURR_WEATHER_STATE`).
- Zielen der Puppe zurückgestellt (VI hat keinen Ziel-Befehl mehr, siehe `docs/research/combat.md`); Waffe in der Hand
  und Schüsse bleiben.
- fakepeer `--listen --time HH:MM --weather NAME|0xHASH`: ein Fake-Host, dem das Spiel als Gast beitritt.

## 0.3.1 · Zielen (2026-12-12)

- Zielen über `_SET_PED_FORCE_AIM` und `_SET_GAME_AIM_TARGET_FOR_PED` jeden Frame, die Puppe läuft mit ihrem eigenen
  Gang-Task weiter. Der Ziel-Task aus 0.3.0 hielt nur die Waffe (T50).

## 0.3.0 · Waffen (2026-12-12)

- Neue Nachricht **Combat** (Protokoll 2: 0.2.x und 0.3 verbinden sich nicht miteinander): Waffe in der Hand, Zielen,
  Nachladen, Zielpunkt (50 m entlang der Kamera), Schusszähler.
- Die Puppe nimmt die Waffe in die Hand (`giveWeapon`, `SET_CURRENT_PED_WEAPON`), zielt im Stehen und Gehen
  (`TASK_GO_TO_COORD_WHILE_AIMING_AT_COORD`, alle 0,4 s) und schießt mit (`SHOOT_SINGLE_BULLET_BETWEEN_COORDS`, ohne
  Schaden: Treffer kommen später vom Schützen). Das Log schreibt `combat:`-Zeilen, was davon griff.
- fakepeer spiegelt auch Waffe, Zielen und Schüsse.

## 0.2.1 · Co-op-Fenster (2026-12-12)

- **F4 öffnet das Co-op-Fenster**: Host a session, Join (Adresse tippen oder Strg+V, auch `ip:port`), den letzten Host
  wieder, Leave. Zeigt die eigenen Adressen (LAN, Tailscale) mit Port. Hält Tastatur und Pad-Navigation vom Spiel fern.
  Pfeile/Tab, Enter, Rücktaste, Esc; am Pad Steuerkreuz, A, B. `[net] role` entfällt, `host=` merkt den letzten Host.
- Sockets werden beim Entladen geschlossen (nach einem Neuladen war Port 27315 belegt, T41); ist der Port belegt, nimmt
  der Host den nächsten freien (bis +9) und zeigt ihn.

## 0.2.0 · M2: echtes Netz (2026-12-12)

- **F4** (F8 gehört World Smith): Co-op über UDP. `[net] port=27315`, `delay=120`. Handshake mit Protokollversion,
  Keep-alive alle 2 s, nach 5 s Stille verloren und automatisch neu verbunden, Bye beim Verlassen. Nur der eine
  Partner wird gehört. Die Puppe ist die Figur, die der Partner spielt (beide dürfen Lucia sein).
- `core/link.h` (Verbindung, ohne Socket, offline getestet) und `core/udp.h` (Winsock, nicht blockierend, im Fiber).
- `fakepeer.exe`: ein zweiter Spieler ohne zweiten PC. Spiegelt dich 4 m rechts neben dir zurück (`echo`) oder spielt
  eine Aufnahme (`play datei.lzlg`), über echtes UDP.
- coretest: Handshake, Keep-alive, Timeout, Neuverbindung, Bye, fremde Absender, falsches Protokoll, echte Sockets.

## 0.1.14 · aus dem Testabend (2026-12-12)

- Vor dem Einsteigen verliert die eigene Puppe ihren Gehbefehl (der „egal wie“-Befehl fährt sonst womöglich selbst);
  Motor an; die Drehgeschwindigkeit des Geist-Autos wird nach dem Setzen der Rotation genullt. Das Auto wackelte
  ständig (T36).

## 0.1.13 · aus dem Testabend (2026-12-12)

- LuzLinks eigene Puppe bekommt alle 0,4 s `TASK_GO_TO_COORD_ANY_MEANS` zu einem Punkt eine halbe Sekunde voraus,
  Tempo nach der Gangart; angekommen `TASK_STAND_STILL`. Ohne Auftrag stand sie nur und sprang hinterher (T33; T34
  zeigte, dass der Auftrag sie laufen lässt). Der Jason des Spiels braucht das nicht (er hat den des Begleiters).

## 0.1.12 · aus dem Testabend (2026-12-12)

- Eine gespawnte Hauptfigur wird sichtbar geschaltet (`SET_ENTITY_VISIBLE`, Alpha 255): Sie kam versteckt hoch, ist aber
  vollständig angezogen (T32). Damit hat LuzLink immer eine sichtbare Puppe.
- Ist die Hauptfigur des Spiels geparkt (unsichtbare Hülle), nimmt LuzLink eine eigene statt der Hülle.

## 0.1.11 · aus dem Testabend (2026-12-12)

- Zu Fuß blickt die Puppe in deine Richtung, um höchstens 50° zum Nachziehen hin gedreht; ganz in Gehrichtung nur, wenn
  du stehst und sie aufholt (ab 1,2 m/s). Sie drehte sich sonst noch manchmal um (T22).
- Das Geist-Auto hält in 7 m Abstand an, wo es ist, statt seitlich um dich herumzurutschen (T10e).

## 0.1.10 · aus dem Testabend (2026-12-12)

- `[ghost] wake=1` (aus als Standard): Eine geparkte Hauptfigur wird vor der Übernahme wie beim Laden des Spiels in
  die Welt geholt (Tagesplan 0, Hülle ausräumen, spawnen; T26). Wirkt nur, wenn die Story sie in der Welt haben will
  (T27, T28), und ändert ihren Tagesplan, darum aus.

## 0.1.9 · aus dem Testabend (2026-12-12)

- Eine unsichtbare zweite Hauptfigur zählt als geparkt, auch wenn sie neben dir steht (nach einem Neuladen der Plugins
  blieb die Hülle dort stehen); bei F9 aus geht sie in den Parkplatz zurück.

## 0.1.8 · aus dem Testabend (2026-12-12)

- Der übernommene geparkte Jason wird jeden Frame wieder sichtbar gemacht und bekommt Kollision, wenn das Spiel sie ihm
  nimmt (T18b: einmal reichte nicht; Log „visible 0, collision off“). Nach 1,5 s schreibt das Log, was daraus wurde.

## 0.1.7 · aus dem Testabend (2026-12-12)

- Der geparkte Jason (außerhalb der Welt) wird bei der Übernahme sichtbar gemacht, gelöst und bekommt Kollision; bei F9
  aus wird alles wie vorher (versteckt, festgehalten). Übernommen wurde er, aber er erschien nicht (T18).
- Das Log nennt bei der Übernahme, wie das Spiel ihn hatte (geparkt oder neben dir, sichtbar, Alpha, Kollision).

## 0.1.6 · aus dem Testabend (2026-12-12)

- Die Puppe blickt, wohin sie geht, und dreht sich höchstens 8 rad/s: Das Nachziehen lenkt sie auf deine Spur zurück,
  statt sie seitlich zu schieben. Der Nullpunkt der Blickrichtung wird aus deinem eigenen Laufen gelernt.
- Steht sie, wo sie soll, wird sie nicht mehr geschoben (wirkte im Stehen komisch).
- Springst oder kletterst du, tut die Puppe es an derselben Stelle (`TASK_JUMP`, `TASK_CLIMB`); dabei, beim Liegen
  und Aufstehen wird sie nicht geschoben. Neuer Bewegungszustand `Climb` (hinten angefügt, alte Aufnahmen bleiben
  lesbar).
- Aussteigen mit Animation (`TASK_LEAVE_VEHICLE`), nach 3 s notfalls sofort.
- Geist-Auto dreht sich höchstens 20° pro Frame und Achse (drehte sich einmal kurz um).

## 0.1.5 · aus dem Testabend (2026-12-12)

- Liegst du (Ragdoll, tot), wartet die Puppe stehend, statt mitzufallen: Sie ging dabei kurz in eine komische Pose
  (T16).
- Liegt sie weiter zurück, rennt sie nach (Nachziehen bis 8 m/s, je weiter, desto stärker); ein Sprung erst ab 12 m
  statt 5 m (T16: teleportierte sich noch).

## 0.1.4 · aus dem Testabend (2026-12-12)

- Geist-Auto in P2 über seine Geschwindigkeit gefahren (plus Nachziehen bis 6 m/s), versetzt nur ab 8 m Abstand;
  Handbremse jeden Frame aus: Es wurde jeden Frame versetzt, die Reifen drehten sich nicht, es rutschte (T10c).
- Der Geist hält Abstand zu dir (2,5 m zu Fuß, 7 m im Auto) und wartet dort, statt in dich zu fahren. Nur der Geist:
  ein echter Mitspieler bekommt keinen Abstand.

## 0.1.3 · aus dem Testabend (2026-12-12)

- Geist-Auto und Teleports über `SET_ENTITY_COORDS_NO_OFFSET`, plus ein gelernter Höhenausgleich: Das Auto schwebte
  0,9 m über dem Boden (T10).
- Gangart fließend aus dem Tempo statt aus vier Schaltern, über ~0,2 s geglättet; Nachziehen höchstens 3 m/s, ein
  Sprung erst ab 5 m: Ruckeln und kleine Teleports beim Wechsel Gehen/Rennen (T09b).
- Die Puppe fällt nur, wenn du fällst; liegt sie oder steht auf, wird sie nicht geschoben (rutschte am Boden).
- F9 aus: Jason bleibt, wo die Puppe stand, und folgt dir wieder wie im Spiel. Nur wer geparkt war (außerhalb der
  Welt), geht dorthin zurück.

## 0.1.2 · nach dem ersten Testabend (2026-12-12)

- Headings sind Radiant (T05), nicht Grad: Puppe und Spawn rechnen jetzt im Maß des Spiels.
- Die Puppe ist der Jason (bzw. die Lucia) des Spiels selbst, wenn das Spiel ihn gerade hat (`VI_GET_SECONDARY_PLAYER_PED`):
  Ein gespawnter Hauptcharakter zeigt nur sein Namensschild, keinen Körper (T07). Er wird nie gelöscht und steht nach
  F9 wieder, wo er war. `[ghost] puppet=0` spawnt wie bisher.
- Statusfeld: Abweichung getrennt nach waagrecht und Höhe (für T08); die Puppe heißt Jason oder Lucia (T01).

## 0.1.1 · nicht im Spiel getestet

- Das Geist-Auto fährt durch dein Auto hindurch statt hinein (keine Kollision mit deinem Fahrzeug, nicht nur mit dir).
- Autowechsel: Die Puppe steigt erst aus, dann geht das alte Geist-Auto; ist die Puppe trotzdem weg, kommt sie nach
  2 s wieder.
- H2: Puppe und Geist-Auto meldet LuzLink bei LuzHook an (`entityTrack`); beim Neuladen (Einfg) löscht LuzHook sie.
  Braucht den LuzHook vom 2026-12-12 abends.

## 0.1.0 · nicht im Spiel getestet

Der Anfang: Konzept, Forschung und der Geist (M1).

- **luzlink-core**: Spieler- und Fahrzeugzustand, Wire-Format (38 bzw. 39 Bytes, quantisiert, jede Lesung geprüft),
  Puffer mit Hermite-Interpolation und kurzer Extrapolation, Playout mit Uhr-Schätzung, simulierte Leitung (Lag,
  Jitter, Verlust), Aufnahmen (`.lzlg`). `coretest`: 56 Prüfungen, darunter Kreis und Zickzack über LAN, DSL und
  „poor".
- **LuzLink.asi**: der Geist. Deine Bewegung über die simulierte Leitung auf einer Puppe der anderen Hauptfigur;
  Puppen-Modi P1 (teleport) und P2 (velocity + Gangart); Fahrzeuge; Aufnahme und Wiedergabe; Statusfeld und
  Namensschild im LuzHook-Overlay; Manifest für Luz.
- **Forschung** (offline): Die NETWORK-Natives sind Stubs, es gibt nur Spieler 0; `DELETE_ENTITY` nimmt einen Zeiger
  und löscht nur Entities des eigenen Skripts; die zweite Hauptfigur gehört zum PERSCHAR-System.
