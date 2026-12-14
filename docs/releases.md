# 📦 Version history

**English** · [Deutsch](releases.de.md) · [README](../README.md) · [Detailed changelog (German)](../CHANGELOG.md) · [All downloads](https://github.com/acuteflower/luzlink/releases)

LuzLink was built in a very short, very busy stretch. Versions marked **release** have a download; the others are development steps.

Both players need the same major and minor version.

## 0.19.2 · `OV-28` Wanted Ping-Pong Fix & `OV-29` Reliable Vehicle Boarding

**Release candidate** · 14 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.19.2) *(wire-compatible with `0.19.x`; includes verified `LuzHook.dll` `2,242,048` B)*

- 🚨 **`OV-28` Wanted Ping-Pong & Singular Grammar Fix (`core/wanted.*`, `core/companion.h`, `tools/fakepeer.cpp`, `plugin/ghost.cpp`)**: fixes `fakepeer` passing `{0,0,0}` / `sameVehicle=false` in companion mode, adds guest `kDecoupleCooldownMs` (`5,000 ms`) anti-flap protection + host-side spatial validation against contradictory `kWantedFlagSharedVehicle` reports, and corrects `"1 star"` / `"1 Stern"` singular formatting (`tests/wanted.inc` regression check added)
- 🚗 **`OV-29` Vehicle Boarding & Collision Fix (`core/companion.*`, `plugin/game.*`, `plugin/ghost.cpp`)**: walks `CompanionBrain` right up to the door (`vehApproachM = 3.6 m` → `<= 2.1 m`), speeds up `TASK_ENTER_VEHICLE` (`3.0`), warps immediately when pulling away (`>= 1.5 m/s && > 4.5 m` or `> 7.5 m`), places the ped beside the door before warping with multi-seat fallback + collision recovery, and shows real puppet coords in HUD until seated (`tests/companion.inc` updated)
- `kLinkVersion = 0x001302` (`0.19.2`), **`12,290` core checks (`0` failed)**, **`35/35` UDP suites `ALL PASSED`**, **`500/500` YSC-confirmed natives across `84` files (`1,578` call sites, `0` warnings)**, manifest `18` pages / `448` `i18n.de` keys (`0` missing), `LuzLink.asi` (`4,634,624` B), `fakepeer.exe` (`1,254,400` B), bundled `LuzHook.dll` (`2,242,048` B, `9/9` `luzhook\tools\test.ps1` `all passed`)

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.19.1 · `S1.11` Rooms & Friends Online, 5-Tab F4 Card, `EntitySync` 512 / Police Combat, `S14 V2` & `S15`/`LuzHook` Hardening

**Release candidate** · 14 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.19.1) *(requires `0.19.x` + bundled `LuzHook.dll` on both PCs)*

- 🧩 **`S1.11` 6-Digit Rooms, Persistent Friends Online & Redesigned 5-Tab F4 Card (`core/room.*`, `core/friendnet.*`, `plugin/rooms.cpp`, `plugin/card.*`, `docs/raeume.md`)**: create/join sessions with 6-digit codes exchanged live via read-only BitTorrent DHT (`"ro":1`, BEP 5) + LAN broadcast (`Packet 0x16 Room` subbytes 1–7, KRPC `'d'`, `Ev::Friend = 35`), persist up to 32 DPAPI-protected friends in `friends.dat` with live online/hosting presence & 1-click Join/Request/Invite actions, plus a redesigned 5-tab F4 card (**Play · Co-op · Connection · Settings · Diagnostics**), invite decline actions (`Mission`/`Presence`/`Property`), `Card::K` widened to `uint16_t`, and ~50 EN/DE bilingual status notifications
- 🛡️ **`EntitySync` 512, Two-Pass Priority Scheduling & Police/Hostile Combat Sync (`core/entities.*`, `core/population.*`, `core/wanted.*`, `core/damage.*`, `plugin/shared.*`, `plugin/ghost.cpp`, `plugin/damage.cpp`, `plugin/wanted.cpp`, `plugin/safe_ecs.h`)**: raises entity sync pool to `512` per side (`160` ambient, `384` `SwissWorldScanner` hits/kind, `240/265 m` population distances), schedules high-priority `Interacted`/`Mission`/`PlayerVehicle`/police entities ahead of ambient traffic, adds `kCombatFlagPolice` / `kCombatFlagShooting` / `CombatTarget` + hostile NPC hit sync (`kDmgFlagNpcHostile`), and smooths vehicle catch-up nudging (`>= 3.0 m` excess-only in `Puppet::applyVehicle`)
- 💑 **`S14 V2`, `S15` PhoneTrade, `LuzHook` & `S11.2` Presentation (`core/interaction.*`, `core/companion.*`, `plugin/phonetrade.cpp`, `plugin/gxt_hook.*`, `..\luzhook\src\cash.cpp`, `..\luzhook\src\outfit.cpp`)**: adds close-range `Kiss`, `HoldHands` (side-by-side walk), `CallOver`, distance bands (`4–30 m`), `FlyToPartner`/`PingPartner`/`OpenBuckMe`/`BoardTogether`/`RobberySignal` & GXT prompt labels; fixes 3rd-person `nativePhoneRunning` overlay gating + stale cash resets; adds `LuzHook` SEH Swiss-table cash lookup & bank slot hashes + removes blacklisted `VI_REQUEST_PED_OUTFIT_ASYNC` fallback; adds live `AnimPostFx_Play` hash tracer (`[hud] skycam_postfx_trace`)
- ✅ **In-game confirmed milestones updated (`README`, `docs/ingame-tests.md`)**: Health/armour/stamina/death (`V01–V05`), distance streaming (`STREAM-ST01..04`), independent interiors/activities (`PR02`, `PR04`), edge compass arrows (`CH11`), diagnostics tab & CSV (`D01`, `D02`, `D04`), auto/manual desync resync (`RS01`, `RS02`), and 1-click install/update/uninstall scripts (`IN01`, `IN02`)
- `kLinkVersion = 0x001301` (`0.19.1`), Discord RPC (`v0.19`), **`12,279` core checks (`0` failed)**, **`35/35` UDP suites `ALL PASSED`**, **`500/500` YSC-confirmed natives across `84` files (`1,566` call sites, `0` warnings)**, manifest `18` pages / `448` `i18n.de` keys, `LuzLink.asi` (`4,632,064` B), bundled `LuzHook.dll` (`2,242,048` B, `9/9` `luzhook\tools\test.ps1` `all passed`)

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.18.1 · Frame-smooth `AsyncSpawn` & `beginGiveWeapon`, orphan cleanup & `stress` test

**Release candidate** · 14 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.18.1) *(wire-compatible with `0.18.x`; update bundled `LuzHook.dll` on both PCs)*

- ⚡ **Zero-hitch multi-tick spawns & weapon grants (`plugin/async_spawn.h`, `body.*`, `game.*`, `ghost.cpp`, `gunplay.*`, `phonetrade.*`, `shared.*`, `shops.cpp`, `vehowner.cpp`, `worldprops.*`, `dev/luzhook` `sdk/inc/main.h` + `src/spawn.cpp`)**: moves all remaining blocking entity/vehicle/ped/weapon spawns (puppet + car, role swap body, throwables, weapon grants in puppet/body/PhoneTrade/WorldProps, garage & personal vehicles, and shared world traffic/peds) into multi-tick `AsyncSpawn` / `AsyncGive` & `beginGiveWeapon` tasks so traffic & swaps no longer freeze ticks for `50–700 ms`
- 🧹 **Orphan spawn cleanup & spawn-table guard (`LuzHook` `src/core.*`, `src/spawn.cpp`, `src/tracked.cpp`)**: cancelled, timed-out, or unloaded-plugin async spawns are automatically deleted (`pollSpawn(0, nullptr)` via `sweepSpawns()`), full spawn tables refuse requests before creating entities, alternating entity types skip full task-type table scans, and shared spawns abort cleanly when hidden or re-owned mid-spawn
- 🧪 **Live traffic-churn stress harness (`tools/fakepeer.cpp`, `docs/live-tests.md` `LT1`)**: `fakepeer --listen --port 27335 --scenario stress` streams `24` vehicles & peds cycling every `2 s` for single-PC `PROF slow tick` verification
- `kLinkVersion = 0x001201` (`0.18.1`), **`8,394` core checks**, **`34/34` UDP suites `ALL PASSED`**, **`499/499` YSC-confirmed natives across `83` files (`0` warnings)**, bundled `LuzHook.dll` (`2,229,760` B, `selftest`/`reloadtest`/`luz/coretest` `PASS`)

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.18.0 · 2-PC Parity: outfit/hair/nails kits, vehicle presets & police, 32 world blips, character voice/GXT subtitles, held props & smooth walk

**Release candidate** · 14 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.18.0) *(requires both players on `0.18.x`)*

- 👗 **Outfit, Hair, Colour & Nails Parity (`dev/luzhook` `src/outfit.cpp`, `plugin/appearance.*`, `core/include/luzlink/appearance.h`)**: calls `_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` + `_ADD_INVENTORY_ITEM_TO_PED` (`equippedAtMs` release guard + `pollPendingOutfitsBridge()`) instead of collection filtering alone, adds `{kit, 0}` fallback and explicit container `extra` kit resolution (`0x02776420` type `0x3DF4026D`) for hair/colour/nails, and forces reapply on ped swaps (`forceReapplyOutfit()`)
- 🚗 **Vehicle Presets/Mods, Async Spawns, Police & Suppressor (`dev/luzhook` `src/spawn.cpp` + `src/outfit.cpp`, `shared.cpp`, `safe_ecs.h`, `shops.cpp`, `entities.*`, `vehowner.*`)**: splits `presetHash` (`vehComp+0x2E4` via `readVehiclePresetHashSafe` & `_APPLY_VEHICLE_PRESET_BY_HASH`) from `baseItem` (`vehComp+0x2E0`), runs non-blocking async spawns (`beginSpawn*` / `pollSpawn` / `cancelSpawn`) eliminating spawn hitches, prioritizes law-enforcement & mission entities, and checks real suppressor state via `ecs::isWeaponObjectSilencedSafe(weapObj)` + `_IS_WEAPON_SILENT`
- 🗣️ **Character Voices, Live GXT Subtitles, Held Props & Fluid Locomotion (`dev/luzhook` `text.cpp`, `speech.*`, `dialogue.*`, `animation.*`, `gestures.*`, `game.*`, `gxt_hook.*`, `card.cpp`)**: unlocks ped speech & passes `voiceHash` (`GET_AMBIENT_VOICE_NAME_HASH` -> `+0x4C` / `+0x47`), polls `_GET_PLAYING_SPEECH_CONTEXT`, captures localized GXT/cutscene subtitles via `LuzHook::textLookupGxtHash`/`textPopRecentSubtitle` (with exact `unfinalizeJoaat` inverse) and suppresses raw `#hex` fallback banners when ambient speech has no text; syncs handheld objects (`_GET_PED_RIGHT_HAND_ENTITY` / `_GET_PED_LEFT_HAND_ENTITY`) attached async to hand bones (`53/55`-byte extended `Animation` packet, legacy `40/42`-byte compatible) with `TASK_START_SCENARIO_IN_PLACE_HASH` fallback, lets upper-body poses walk cleanly, smooths `TASK_GO_TO_COORD_ANY_MEANS` (`>= 2.4 m`, `900 ms`) & yaw/velocity guards, and adds `airStreak` stair-jump debounce
- 🗺️ **World Blips (`32`), `240` IPLs, Story Prompt & `S15` (`storycoop.*`, `worldstate.*`, `ghost.cpp`, `phonetrade.cpp`, `card_phonetrade.cpp`)**: mirrors up to `32` host map blips (`StoryCoopOp::WorldBlipsSync = 27`, crash-safe `live_world_blips` cleanup), expands `kMaxSyncedIpls` to `240`, fixes UTF-8 *„Story übernehmen“* prompt & integrates `S15` `getUiBindingRoot`/`pollNativePhoneUi` fixes
- `kLinkVersion = 0x001200` (`0.18.0`), Discord RPC (`v0.18`), **`8,394` core checks**, **`34/34` UDP suites `ALL PASSED`**, **`499/499` YSC-confirmed natives (`0` warnings)**

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.17.0 · 2-PC connection/paste & IP display fixes, `1.0.2.1` rad/deg & YSC `477/477` audit & S14 VODKA finish

**Release candidate** · 13 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.17.0) *(requires both players on `0.17.x`)*

- 📋 **2-PC paste, direct Host IP view & Windows Firewall (`core/src/invite.cpp`, `plugin/card.cpp`, `plugin/main.cpp`, `Install-LuzLink.cmd`)**: retries `OpenClipboard` (up to `10× 2 ms`) + `CF_TEXT` fallback & strips invisible zero-width Unicode chars; repairs line-wrapped `LZ-…` / `LR-…` chat codes in `codeIn()`; fixes sticky-`Alt+Tab` `LMENU` vs `AltGr` (`VK_RMENU`) blocking `Ctrl+V`; adds `Shift+Insert`, clean replace-on-paste with toast feedback, and `Enter` auto-paste when Join/Return is empty; displays Host **`Public IP (Direct)`** (`publicAddr`) + **`LAN IP`** / **`Tailscale IP`** right below `Invite code`; opens `UDP 27314-27340` for **`Private,Public`** profiles
- 🧭 **`1.0.2.1` Rad/Deg rotation, `477/477` YSC audit & VODKA base (`game.*`, `shared.*`, `shops.cpp`, `vehowner.cpp`, `gestures.cpp`, `audit-natives.py`)**: fixes radians↔degrees entity/vehicle rotation + `±180°` `std::remainder` wrap (`spawnVehicle`, `spawnPersonalVehicle`, `yawDiff`), blacklists misnamed `IS_PED_DUCKING` (`0x4A3A181499F79EF6` = `_IS_PED_EFFECT_ACTIVE`), fixes `GET_CLOSEST_OBJECT_OF_TYPE` 16B `Vector3`+`uint64_t` ABI, cross-checks all **`477/477`** unique invoked hashes against `ysc-confirmed-natives-1.0.2.1.json`, and switches `verifiedGameBase*()` to VODKA's `getGameBase()` (`larp-image-*.dll`) for `S14` GXT & `grcViewport`
- 🎯 **`S14` native prompt bar & quiet lock-on greet (`gxt_hook.*`, `interaction.*`, `gestures.*`, `ghost.cpp`, `main.cpp`)**: adds dynamic vanilla label suppression (`globalSuppressedHashes_`), clean `(A)`/`(X)` prompt routing, and `handsUp(now, allowWhileLockon)` for quiet unarmed greeting + robbery `alignas(16)` / Tab-0 Send click fix
- `kLinkVersion = 0x001100` (`0.17.0`), Discord RPC (`v0.17`), **`8,346` core checks**, **`34/34` UDP suites `ALL PASSED`**, **`477/477` YSC-confirmed natives (`0` warnings)**

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.16.2 · Hardened S8 story co-op, deterministic flowDigest & safe guest save restore

**Release candidate** · 13 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.16.2)

- 🛡️ **Deterministic ASLR-free `flowDigest` (`computeFlowDigestFromOutput`)**: switches `snapshotFlowDigestOnce()` (shared by `StoryCoopController`, `MissionController`, and `WorldStateController`) to `flowRun("active 1024")` + `flowRun("finished 4096")`, ignores ASLR/heap header lines and truncated dumps, and hashes sorted unique 8-hex node IDs so two separate PCs produce identical digests
- 💾 **Real guest save restore & Preflight lookup**: fixes `getSavesPath` ABI signature to `int (*)(char*, int)` (`4096` B buffer), resolves timestamped backup folder names via `getSaveBackups()` (`findNewestBackupName` with traversal guard) so `savesRestore` reliably restores `before-luzlink-coop-activate`, and switches `PreflightManager` lookup from `mods\Luz\backups` to `mods\Luz\saves`
- 🧭 **S8.8 / S8.9 live guards**: raises checkpoint reset auto-detection to `> 120 m` at `> 160 m/s` (`dt <= 2000 ms`, no false highway/hitch teleports), tracks `PLAYER::_IS_OTHER_PROTAGONIST_AVAILABLE` (`0x11826210DD9800F0`) baseline before missions so parked early-story leads don't false-trigger solo spectator mode, and guards `kOverrideBlipColour` with `ecs::hasScriptThreadTable()`
- Wire-compatible with `0.16.0`/`0.16.1` (`8,344` core checks, `34/34` UDP suites `ALL PASSED`, `478` native hashes with `0` ABI warnings), updated **F4 → Connection → Release notes (`0.16.2`)**

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.16.1 · Zero-flicker S14 focus prompts, S15 unarmed filter & fakepeer echo fix

**Release candidate** · 13 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.16.1)

- 🎯 **Solid native `TALK`/`TAUNT` S14 prompts**: removes tick-level `DISABLE_CONTROL_ACTION` flicker, pins `1.0.2.1` GXT hashes (`0xE1F742F4` / `0x5BFB936A`), sets standard-mode/priority/visibility prompt flags, and mutes vanilla ambient speech cleanly for `600 ms`
- 📱 **Phone inventory & logging fix (`S15`)**: filters `0x5595784F` (`_GET_DEFAULT_UNARMED_WEAPON_HASH`) so Fists never appear in transferable weapons and adds `LuzLink S15: phone active=...` diagnostics
- 🧪 **`fakepeer` echo-storm fix**: skips loopback mirroring in all two-process scripted scenarios (`damage`, `melee`, `downed`, `reload`, `chat`, `interaction`, `mapui`, `phonetrade`), giving clean `3/3` consecutive `test-damage.py` passes
- Wire-compatible with `0.16.0`, updated **F4 → Connection → Release notes (`0.16.1`)**

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.16.0 · In-game phone app, BuckMe Co-op & cross-save trade bridge

**Release candidate** · 13 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.16.0)

- 📱 **In-game smartphone dock & 3-tab app (`S15`, `Ev::PhoneTrade = 34`, port `27340`)**: `LuzLink` (live badge) and `LuzMenu` tiles directly on the smartphone homescreen, purple **`BuckMe Co-op`** quick banner in native `BuckMe`, plus 3 app tabs (*BuckMe*, *Weapons & Ammo*, *Partner & Menus*) with clean game input lock
- 💳 **Cross-save money, weapon, attachment & ammo escrow**: map-wide `BuckMe` bank transfers with `$0` bank-to-pocket fallback (`zero_bank_pocket_fallback=1`), close-range cash & full holstered/sling weapons (up to 12 attachments + clip/reserve ammo) with 256-entry anti-dupe ring, `45 s` timeout/disconnect rollback & CRC32 persistent recovery ledger (`phonetrade_ledger.bin`)
- 🔬 **`1.0.2.1` YSC decryption & ABI fixes**: `746/746` `.ysc` scripts decoded (`6,797` RVA-confirmed natives), `SET_AMMO_IN_CLIP` (`0x29A34B68232D56CB`) & `GET_PED_WEAPON_GUID_AT_ATTACH_POINT` (`0xA71ADD9A96D61DDE`) 16-byte `Guid*` ABI fixed, bundled `LuzHook.dll` (`2.203.136` B) O(1) cash/binding exports & CI-safe runtime resolution (`GetProcAddress` / `lh::invoke`)
- 📜 **In-menu release notes**: updated **F4 → Connection → Release notes (`0.16.0`)** & `18`-page Luz manifest (`436` `i18n.de` keys)

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.15.0 · Focus menu, map upgrades, safety pre-flight and high-density performance

**Release candidate** · 13 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.15.0)

![Screenshot placeholder: the shared ride](media/luzlink-ride.png)

- 🎯 **Target-focus action menu (`S14` + `S14/HUD`)**: aim at your partner (`RMB`/`LT`) for contextual quick actions (swap, greet, `$500` cash, medkit, revive, driver swap, companion orders), slim 1-line in-car bar, vanilla `TALK`/`TAUNT` suppression, native GXT text-hook (`textOverride*`), and zero-lag GPU `grcViewport` overhead nameplates
- 🗺️ **Map UI & independent dual waypoints (`S16`)**: separate host/guest waypoints, lossless passenger minimap adoption with HUD pill, clean pause-map HUD auto-hide, and clickable partner/waypoint dots with live follow
- 🛡️ **Pre-flight safety checklist (`Preflight`)**: first-connect save notice, in-game quicksave, 1-click save backup, protagonist-switch availability check, and optional safe 2-stage co-op unlock
- ⚡ **High-density world & live fixes (`OV-24`–`OV-27`)**: `256` entities/side, `96` ambient budget (`150 m`), 16-slice lock-free `SwissWorldScanner`, `VirtualQuery` elimination (`0` slow-tick logs in 10-min local run), `6000 ms` boarding + seat verification, `0x1857A152` map blip, and revive timeout softlock fix
- 📜 **In-menu release notes**: browse highlights directly in **F4 → Connection → Release notes (`0.15.0`)**

**Known issues / retests:** see the [README](../README.md#known-issues).

## 0.14.0 · Story co-op, wider and easier to join

**Release candidate** · 13 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)

![Screenshot placeholder: the shared ride](media/luzlink-ride.png)

- 🎬 Story co-op: save transfer, mission start, cutscenes, objectives, dialogue, spectator camera
- 🤝 Invite codes, LAN discovery, router port opening and relay support
- 💬 Discord Rich Presence, invites and ask-to-join
- 💰 Store robberies, economy, safehouses, garage and shops
- 🚗 Vehicle detail: tuning, damage, lights, boats and aircraft, personal vehicles
- 🔫 Combat, damage, revive and co-op respawn
- 🗺️ Pings, chat, partner blip and screen-edge arrows
- 🩹 Automatic desync repair
- 📦 One-click install, update and uninstall

**Known issues:** see the [README](../README.md#known-issues).

## 0.13.0 · The shared world

Development step. Vehicles and characters are fully described to the other side, including mods, and traffic is shared.

## 0.12.0-rc.1 · First public release candidate

**Release candidate** · 13 December 2026 · [Download](https://github.com/acuteflower/luzlink/releases/tag/v0.12.0-rc.1)

![Screenshot placeholder: meeting point](media/luzlink-host.png)

Encrypted channel, co-op card, Jason and Lucia roles, your own character, the first shared entities, gestures, vitals and appearance.

## Earlier development steps

| Version | What arrived |
|---|---|
| 0.11.0 | Diagnostics, network log and desync display |
| 0.10.0 | Send rates and upload budget |
| 0.9.0 | Pause, dropouts and resuming |
| 0.8.0 | Roles and character swap |
| 0.7.0 | Version and compatibility checks |
| 0.6.0 | Encrypted, reliable channel and the co-op card |
| 0.5.0 | Sky-camera flight when joining |
| 0.4.0 | Shared time and weather |
| 0.3.0 | Weapons |
| 0.2.0 | Real networking between two games |
| 0.1.x | The first ghost: your own movement played back |
