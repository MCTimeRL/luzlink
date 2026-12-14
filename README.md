<div align="center">

[![LuzLink · two-player story co-op for GTA VI](docs/brand/hero-luzlink.png)](https://acuteflower.github.io/luz/luzlink.html)

# LuzLink

### Jason and Lucia. Two players. One city.

**Two-player co-op for GTA VI story mode on PC, over LAN or an encrypted peer-to-peer connection.**

[![Release](https://img.shields.io/github/v/release/acuteflower/luzlink?include_prereleases&style=for-the-badge&label=release&color=ff5aa3)](https://github.com/acuteflower/luzlink/releases)
[![Build](https://img.shields.io/github/actions/workflow/status/acuteflower/luzlink/build.yml?branch=main&style=for-the-badge&label=build)](https://github.com/acuteflower/luzlink/actions/workflows/build.yml)
![Platform](https://img.shields.io/badge/Windows-x64-b997ff?style=for-the-badge)
![Game build](https://img.shields.io/badge/GTA%20VI-1.0.2.1-78eddc?style=for-the-badge)
[![License](https://img.shields.io/badge/license-MIT-ffc98a?style=for-the-badge)](LICENSE)

[![Download LuzLink for Windows](https://img.shields.io/badge/%E2%AC%87%20%20DOWNLOAD%20FOR%20WINDOWS-0.19.2-ff5aa3?style=for-the-badge&labelColor=171427)](https://github.com/acuteflower/luzlink/releases/tag/v0.19.2)

[Features](#features) · [Screenshots](#screenshots) · [Quick start](#quick-start) · [Controls](#controls) · [Versions](#versions) · [Contribute](#contribute) · [FAQ](#faq)

**English** · [Deutsch](README.de.md) · [Website](https://acuteflower.github.io/luz/luzlink.html)

</div>

> [!IMPORTANT]
> **LuzLink 0.19.2 is a release candidate.** You both need the same minor version (`0.19.x`) and GTA VI `1.0.2.1` (build `1794606036`) under VODKA (update bundled `LuzHook.dll` on both PCs). Back up your saves first. A complete two-PC campaign has not been verified yet, and [your test reports](#help-us-test) are how it gets there.

---

## Why LuzLink?

**Spend the afternoon on opposite sides of the city. Meet up for a job. Leave in the same car.**

You're at the garage putting the finishing touches on your favourite ride. Your friend is halfway across town, already inside the store you planned to visit together. A ping lands on a moving car. By the time you catch up, the quiet drive home has turned into a police chase and you're negotiating who gets to drive.

You each play a lead **on your own PC**, with your own camera, your own controls and your own plans.

<table>
<tr>
<td width="33%" valign="top">

### 🤝 Join in seconds
Copy an invite code, paste it, done. LAN games show up by themselves. No server to rent.

</td>
<td width="33%" valign="top">

### 🚗 Ride together
Passenger seat, drive-by, driver swap, shared tuning, damage and radio.

</td>
<td width="33%" valign="top">

### 🌆 One shared city
Traffic, pedestrians, police, doors, pickups, explosions, wildlife, time and weather.

</td>
</tr>
<tr>
<td valign="top">

### 💰 Pull the job
Rob a store as a crew, handle hostages, split the take 50/50 and lose the heat.

</td>
<td valign="top">

### 🎬 Story for two
Experimental mission sync with shared objectives, cutscenes, dialogue and checkpoints.

</td>
<td valign="top">

### 🔒 Private by design
Direct connection, AES-256-GCM encryption and a six-digit code you compare by voice.

</td>
</tr>
</table>

<a name="screenshots"></a>

## 📸 Screenshots

<table>
<tr>
<td width="50%"><img src="docs/media/luzlink-ride.png" alt="Screenshot placeholder: driver and passenger in one car"></td>
<td width="50%"><img src="docs/media/luzlink-session.png" alt="Screenshot placeholder: the F4 session card"></td>
</tr>
<tr>
<td align="center"><sub>The shared ride</sub></td>
<td align="center"><sub>Host and join from the F4 card</sub></td>
</tr>
<tr>
<td><img src="docs/media/luzlink-host.png" alt="Screenshot placeholder: meeting point, host view"></td>
<td><img src="docs/media/luzlink-guest.png" alt="Screenshot placeholder: meeting point, guest view"></td>
</tr>
<tr>
<td align="center"><sub>Meeting point · host view</sub></td>
<td align="center"><sub>The same moment · guest view</sub></td>
</tr>
<tr>
<td><img src="docs/media/luzlink-ping.png" alt="Screenshot placeholder: pings and chat"></td>
<td><img src="docs/media/luzlink-heist.png" alt="Screenshot placeholder: store job"></td>
</tr>
<tr>
<td align="center"><sub>Pings and chat</sub></td>
<td align="center"><sub>The store job</sub></td>
</tr>
</table>

<div align="center"><sub>Real in-game captures are on the way. <a href="docs/media/README.md">Send us yours</a> and get credited.</sub></div>

<a name="features"></a>

## ✨ Features

Everything below ships in **0.19.2**. The mark tells you how far each feature has been proven:

| Mark | Meaning |
|:---:|---|
| ✅ | **Seen working in game** in at least one test run (often with a simulated partner or an earlier build) |
| 🧪 | **Built and passing offline tests**, waiting for in-game playtesters |

<details open>
<summary><b>🤝 Connecting and sessions</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Own encrypted, reliable UDP channel (AES-256-GCM) that copes with packet loss |
| ✅ | **F4 co-op card** redesigned with five tabs: **Play, Co-op, Connection** (including in-menu **Release notes**), **Settings** and **Diagnostics**, plus invite decline actions |
| ✅ | **Pre-flight safety checklist** on first connect: save notice, in-game quicksave, 1-click save backup & 2-stage co-op unlock |
| ✅ | Version and mod check during the handshake, so mismatches are named instead of crashing |
| ✅ | Pause handling: your partner sees you paused, and a dropped session can resume |
| ✅ | Send rate that adapts to your upload |
| 🧪 | **6-digit rooms & Friends Online (`S1.11`)**: share a short room code over BitTorrent DHT + LAN (zero dedicated server), or connect from DPAPI-encrypted friend cards with live presence & 1-click requests/invites |
| 🧪 | **Invite codes** (`LZ-…`) and return codes (`LR-…`): no IP typing |
| 🧪 | Automatic **LAN discovery** |
| 🧪 | Router port opening (UPnP / NAT-PMP), hole punching, IPv6 and an optional self-hosted relay |

Details: [Rooms & friends](docs/raeume.md) · [Connecting](docs/verbinden.md) · [Channel](docs/kanal.md) · [Handshake](docs/handshake.md) · [Bandwidth](docs/bandbreite.md)

</details>

<details>
<summary><b>🧍 Jason and Lucia</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Each player is one of the two leads, chosen on join |
| ✅ | **Swap roles** by holding **T** next to each other |
| ✅ | Your partner walks, runs and sprints in your world |
| ✅ | **Zero-lag floating name tag** above your partner (GPU camera projection, 0.00 ms script cost) |
| 🧪 | **Target-focus action menu (`S14` + `S14 V2`)**: aim at your partner (`RMB` / `LT`) from `4–30 m` for swap, **Kiss**, **Hold Hands** (side-by-side walk), **Call Over**, greet, `$500` cash, medkit, revive, driver swap & 1-line car pill (vanilla `TALK`/`TAUNT` suppressed, native GXT prompts) |
| 🧪 | Jumping, climbing, swimming, diving, cover, ladders and ragdoll |
| 🧪 | Gestures, phone pose and scenario animations |
| 🧪 | Head tracking and eye contact |
| 🧪 | Spoken voice lines from your partner's character |
| 🧪 | Outfits, dirt, wetness, sweat and blood |
| ✅ | Health, armour and stamina bars, hit flash and death notices |

Details: [Roles](docs/rollen.md) · [Your character](docs/figur.md) · [Movement](docs/bewegung.md) · [Animations](docs/animationen.md) · [Gaze](docs/blick.md) · [Voice](docs/stimme.md) · [Appearance](docs/aussehen.md) · [Vitals](docs/vitalwerte.md)

</details>

<details>
<summary><b>🌆 One shared world</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | The host's time of day |
| 🧪 | Weather |
| 🧪 | Shared vehicles and characters (**up to 512 entities/side, 160 ambient** via lock-free 16-slice scanner `384` hits/kind) with two-pass priority scheduling & police/hostile combat sync |
| 🧪 | The same traffic and pedestrians when you're near each other |
| 🧪 | Shared wanted level and police, without double patrols |
| 🧪 | Doors and gates |
| 🧪 | Pickups and loot that can only be collected once |
| 🧪 | Explosions and fire, without endless chain reactions |
| 🧪 | Wildlife, including birds and predators |
| 🧪 | Map and interior changes made by the host's game |
| ✅ | Travel far apart: distance streaming keeps your partner safe and on the map |

Details: [Entities](docs/entities.md) · [Traffic](docs/verkehr.md) · [Wanted level](docs/fahndung.md) · [Doors and pickups](docs/welt-props.md) · [Explosions](docs/explosionen.md) · [Wildlife](docs/tiere.md) · [World state](docs/weltzustand.md) · [Streaming](docs/streaming.md)

</details>

<details>
<summary><b>🚗 Vehicles</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Watch your partner drive, smoothly |
| 🧪 | Ride as passenger, shoot from the window, hear the driver's radio station |
| 🧪 | Swap the driver's seat while the engine runs |
| 🧪 | Paint, tuning, dirt and licence plates |
| 🧪 | Damage: engine, bodywork, burst tyres, broken windows, doors |
| 🧪 | Headlights, high beam, indicators and horn |
| 🧪 | Cars, bikes, boats, jet skis, helicopters and planes |
| 🧪 | Trailers and towing |
| 🧪 | **Personal vehicle**: save it, call it back, decide who may drive it |
| 🧪 | Carjack traffic: the driver gets out on both screens |

Details: [Shared rides](docs/fahrzeuge.md) · [Vehicle ownership](docs/vehowner.md)

</details>

<details>
<summary><b>🔫 Combat and revive</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Weapon in hand, muzzle flash and bullets |
| 🧪 | Aiming and recoil |
| 🧪 | Grenades, molotovs, sticky bombs and rockets |
| 🧪 | Melee and stealth takedowns |
| 🧪 | Damage on shared NPCs; bodies stay down on both PCs |
| 🧪 | Friendly fire, **off** by default and switchable by the host |
| 🧪 | **Go down, get revived** by holding **E** (see [known issues](#known-issues)) |
| 🧪 | Co-op respawn next to your partner, no hospital time skip |
| 🧪 | Reload animations and no weapon-wheel slow motion |

Details: [Combat](docs/kampf.md) · [Damage](docs/schaden.md) · [Downed and revive](docs/niederschlag.md)

</details>

<details>
<summary><b>💰 Heists, money and shopping</b></summary>
<br>

| | Feature |
|:---:|---|
| 🧪 | **Store robbery for two**, faster when you both threaten the clerk |
| 🧪 | Hostages who raise their hands, cower, flee or fight |
| 🧪 | Loot split **50/50** or finder-keeps |
| 🧪 | Shared alarm, escape and hideout |
| 🧪 | Send money to each other, including map-wide **`BuckMe Co-op` bank transfers (`0` loss `$0` fallback)** and close-range pocket cash via the **in-game smartphone app (`S15`)** |
| 🧪 | **Cross-save weapon, attachment & ammo trade (`S15`)**: phone escrow with confirmation, up to 12 weapon attachments, anti-dupe ring, disconnect/timeout rollback, and CRC32 crash-recovery ledger |
| 🧪 | **In-phone tiles & menus (`S15`)**: LuzLink + LuzMenu homescreen tiles on the smartphone display and a native `BuckMe` quick banner |
| 🧪 | A separate co-op profile for the guest, so their own story money is left alone |
| 🧪 | Eight co-op items such as snacks, medkits and vests, to use or hand over |
| 🧪 | Stores, weapon attachments and a workshop to repair and wash |
| 🧪 | Shared safehouses with invites and a **four-slot garage** |
| 🧪 | Sleep six in-game hours, if you both agree |

Details: [Robberies](docs/ueberfaelle.md) · [Economy](docs/wirtschaft.md) · [Stores and garages](docs/laeden.md) · [Phone trade bridge (`S15`)](docs/handy-bruecke.md)

</details>

<details>
<summary><b>🎬 Story co-op (experimental)</b></summary>
<br>

| | Feature |
|:---:|---|
| 🧪 | Send the host's story save to the guest, verified and backed up first |
| 🧪 | Mission detection and an invitation to join |
| 🧪 | Shared mission objectives and "fly to the host's objective" |
| 🧪 | Cutscenes in step, with a cinematic curtain as fallback and a skip vote |
| 🧪 | Story dialogue, subtitles and phone calls |
| 🧪 | Spectator camera when a scene only has room for one lead |
| 🧪 | Checkpoint and save handling |
| 🧪 | Guard against accidental character switching |

> A full campaign run on two PCs is **still unverified**. Use disposable test profiles and keep independent save backups.

Details: [Save transfer](docs/story.md) · [Story co-op](docs/story-coop.md) · [Dialogue](docs/dialoge.md)

</details>

<details>
<summary><b>🗺️ Freedom, map and communication</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Go your own way: interiors and side activities while your partner does something else |
| 🧪 | Fly to your partner with the game's sky camera |
| 🧪 | **Independent dual waypoints** for host and guest, visible simultaneously on map & minimap |
| 🧪 | **Passenger minimap navigation**: riding with a driver adopts their GPS route with a HUD pill and restores yours on exit |
| 🧪 | **Clickable pause map**: click the partner dot to follow live or click their waypoint dot to adopt it; co-op HUD hides cleanly while the pause map is open |
| 🧪 | **3D pings** with **B**; a tagged car keeps its marker while it moves. Double-tap for danger |
| ✅ | Screen-edge arrows when your partner is out of view |
| 🧪 | In-game text chat with **Y** |

Details: [Map, pings and chat](docs/comms.md) · [Map UI & dual waypoints](docs/karte-ui.md) · [Focus menu](docs/interaktionen.md) · [Interiors and activities](docs/presence.md)

</details>

<details>
<summary><b>🎨 Presentation and Discord</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Sky-camera flight when you join |
| ✅ | Discord Rich Presence connection |
| 🧪 | Character badge and live activity in Discord |
| 🧪 | Discord game invites and "ask to join", even with the game closed |
| 🧪 | Transition filter, sound and soft fades |
| 🧪 | English and German interface |

Voice chat is left to Discord on purpose. Details: [Discord](docs/discord.md) · [Presentation](docs/praesentation.md)

</details>

<details>
<summary><b>🛠️ Tools, diagnostics and safety</b></summary>
<br>

| | Feature |
|:---:|---|
| ✅ | Ghost mode (**F9**): replay your own movement, no second PC needed |
| ✅ | Hot reload during development |
| ✅ | Diagnostics tab with ping, traffic, frame time and CSV network log |
| ✅ | Desync detection with automatic resync |
| 🧪 | Recording, playback and simulated bad connections |
| ✅ | One-click install, update and uninstall scripts |

Details: [Diagnostics](docs/diagnose.md) · [Resync](docs/resync.md) · [Simulated partner](docs/begleiter.md) · [Packaging](docs/verteilung.md)

</details>

### 🔭 Live test focus

Implemented in **`0.19.2`** and ready for community verification on real two-PC setups ([details in live-tests](docs/live-tests.md)):

- [ ] **Rooms, Friends Online & 5-Tab F4 Card (`R1–R12`, `S1.11`)**: verify 6-digit BitTorrent DHT + LAN rooms, DPAPI friends list live status, invite declines, and EntitySync 512 / police combat parity ([rooms architecture](docs/raeume.md))
- [ ] **In-game Smartphone & Cross-Save Trade (`PT15-01`–`PT15-06`, port `27340`)**: verify `BuckMe Co-op` bank transfers, `$0` fallback, close-range pocket cash, weapon + attachment + ammo escrow, rollback, and `LuzLink`/`LuzMenu` phone tiles ([architecture](docs/handy-bruecke.md) · [engine research](docs/research/handy.md))
- [ ] **Live Two-PC & Companion Retests (`FIX24`–`FIX27`, `IN14-01..06`, `UI16-01..07`, `PF01`)**: confirming every scenario in the [test tracker](docs/ingame-tests.md)

<a name="quick-start"></a>

## 🚀 Quick start

**You need:** two Windows x64 PCs, GTA VI `1.0.2.1` (`1794606036`) under VODKA on both, and the same LuzLink version.

| Step | Who | What to do |
|:---:|---|---|
| **1** | Both | Close the game. Extract the whole `LuzLink-v0.19.2-win64.zip` and run `Install-LuzLink.cmd` (or `Update-LuzLink.cmd` to keep `LuzLink.ini`, `friends.dat` & profiles). [LuzHook](https://github.com/acuteflower/luz) is included |
| **2** | Host | Load story mode, press **F4 → Play → Create room** (confirming the pre-flight save checklist), and tell your partner the **six-digit room code** (or later invite directly from the friends list) |
| **3** | Guest | **F4 → Play → Join room** and enter the six-digit code (or pick the host on your friends list / LAN; invite codes `LZ-…` and Discord sit under **Other ways**) |
| **4** | Both | Compare the **six-digit safety code** over voice, meet in free roam, test the focus menu (`RMB`/`LT`) and ping a parked car (`B`) |

The installer can ask for admin rights to add a firewall rule for UDP ports 27314–27340 (`Private,Public`).

<a name="controls"></a>

## 🎮 Controls

| Key | Action |
|:---:|---|
| <kbd>F4</kbd> | Co-op card |
| <kbd>T</kbd> / D-pad left (hold) | Swap roles while standing together |
| <kbd>Y</kbd> | Chat: <kbd>Enter</kbd> sends, <kbd>Esc</kbd> cancels |
| <kbd>B</kbd> | Ping (double-tap for danger) |
| <kbd>E</kbd> (hold 2 s) | Revive your partner |
| <kbd>Shift</kbd>+<kbd>F11</kbd> | Hands up |
| <kbd>F9</kbd> | Solo ghost on / off |

Developer keys and all settings are in the [technical guide](DEVELOPMENT.md).

## 🔐 Connection and privacy

- Traffic goes **directly between the two PCs** (or through a relay you set up yourself) and is encrypted with AES-256-GCM.
- Your partner can see your IP address. Only share invite codes with people you trust.
- To build an invite code, public **STUN** servers are asked for your public address; room & friend lookups query the public BitTorrent **DHT** as a read-only node (`"ro":1`, opaque hashes — never your room code). You can turn either off in the settings (`[net] dht=off`, `[net] stun=off`).
- Saved friend secrets (`friends.dat`) stay on your own PC and are DPAPI-encrypted for your Windows user.
- LuzLink is free & open-source, contains **no game files**, runs only offline co-op with friends, and does not touch GTA Online.

<a name="versions"></a>

## 📦 Versions

| Version | Date | Highlights |
|---|---|---|
| **[0.19.2](https://github.com/acuteflower/luzlink/releases/tag/v0.19.2)** · latest | 14 Dec 2026 | **`OV-28` Wanted ping-pong & `OV-29` reliable vehicle boarding fixes**: eliminates the 3.1 s Shared/Split wanted toast spam (`fakepeer` companion pos/vehicle sync + `WantedSync` decouple cooldown & `"1 star"` grammar), tightens companion door approach (`3.6 m` → `<= 2.1 m`), speeds up boarding (`3.0`), warps on pull-away/distance, adds door pre-placement, multi-seat fallback & collision guard (**`12,290` checks, `35/35` UDP suites, `500/500` YSC natives across `84` files**) |
| **[0.19.1](https://github.com/acuteflower/luzlink/releases/tag/v0.19.1)** | 14 Dec 2026 | **`S1.11` 6-digit rooms & persistent Friends Online**, redesigned **5-tab F4 card** (+ invite declines, `Card::K uint16_t`, ~50 bilingual EN/DE notices), **`EntitySync` 512 & police/hostile combat sync** (two-pass priority scheduling, `160` ambient), **`S14 V2`** Kiss/Hold Hands/Call Over & GXT prompts, **3rd-person `PhoneTrade` fix & `LuzHook` Swiss-table cash / `outfit.cpp` crash guard** (`LuzHook.dll` `2,242,048` B), **`S11.2` PostFX live tracer** & vehicle catch-up smoothness (**`12,279` checks, `35/35` UDP suites, `500/500` YSC natives across `84` files**) |
| **[0.18.1](https://github.com/acuteflower/luzlink/releases/tag/v0.18.1)** | 14 Dec 2026 | Multi-tick `AsyncSpawn` / `AsyncGive` (`beginGiveWeapon`) eliminating 50–700 ms traffic/swap spawn hitches, orphan spawn cleanup (`pollSpawn(0, nullptr)` + task-type scan fix), `fakepeer --scenario stress` (`24` cars/peds churn) & `LT1` runbook (`8,394` checks, `34/34` UDP suites, `499/499` YSC natives across `83` files) |
| **[0.18.0](https://github.com/acuteflower/luzlink/releases/tag/v0.18.0)** | 14 Dec 2026 | Outfit/hair/colour/nails kit fix (`_FETCH_OUTFIT_COLLECTION_KITS_ASYNC` + `{kit,0}`/`extra`), separated vehicle `presetHash` (`+0x2E4`), async non-blocking spawns (`beginSpawn*`/`pollSpawn`), police/mission parity & silencer sync, 32 world blips & 240 IPLs, character `voiceHash` + live GXT subtitles, held props & fluid locomotion (`8,394` checks, `34/34` UDP suites, `499/499` YSC natives) |
| **[0.17.0](https://github.com/acuteflower/luzlink/releases/tag/v0.17.0)** | 13 Dec 2026 | Reliable F4 `Ctrl+V` / `Shift+Ins` / Enter auto-paste + wrapped `codeIn`, Host Public/LAN IP view, `Private,Public` firewall rule, rad/deg vehicle rotation & ±180° wrap, `477/477` YSC-confirmed natives (`IS_PED_DUCKING` blacklisted), VODKA `getGameBase()` for `S14` GXT/Viewport & quiet greet (`8,346` checks, `34/34` UDP suites) |
| **[0.16.2](https://github.com/acuteflower/luzlink/releases/tag/v0.16.2)** | 13 Dec 2026 | Hardened S8 story co-op: deterministic ASLR-free `flowDigest`, real `getSavesPath`/`getSaveBackups` guest save restore, Preflight `mods\Luz\saves` lookup, `> 120 m & > 160 m/s` checkpoint guard, solo protagonist check & blip script-table guard (`8,344` checks, `34/34` UDP suites) |
| **[0.16.1](https://github.com/acuteflower/luzlink/releases/tag/v0.16.1)** | 13 Dec 2026 | Zero-flicker native `TALK`/`TAUNT` S14 prompts (pinned GXT hashes + `600 ms` silence), S15 unarmed `0x5595784F` filter + phone logging, `fakepeer` echo-storm fix (`34` UDP suites verified) |
| **[0.16.0](https://github.com/acuteflower/luzlink/releases/tag/v0.16.0)** | 13 Dec 2026 | In-game phone app, `BuckMe Co-op` & cross-save bank/cash/weapon+12-attachment/ammo escrow (`S15`), `6,797` YSC RVAs + 2 ABI fixes, updated `LuzHook.dll` & in-menu release notes |
| **[0.15.0](https://github.com/acuteflower/luzlink/releases/tag/v0.15.0)** | 13 Dec 2026 | Target-focus `S14` menu + native GXT hook & zero-lag nametags, `S16` dual waypoints & clickable map, pre-flight checklist, 256-entity high-density perf + `OV-24..27` fixes, in-menu release notes |
| **[0.14.0](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)** | 13 Dec 2026 | Much wider story co-op, invite codes, Discord, auto resync, one-click installer |
| [0.12.0-rc.1](https://github.com/acuteflower/luzlink/releases/tag/v0.12.0-rc.1) | 13 Dec 2026 | First public release candidate: encrypted channel, roles, shared world, gestures, vitals |

[Full version history](docs/releases.md) · [Detailed changelog](CHANGELOG.md) · [Checksums for 0.19.2](https://github.com/acuteflower/luzlink/releases/download/v0.19.2/SHA256SUMS.txt)

<a name="known-issues"></a>

### ⚠️ Known issues & open retests (`0.19.2`)

Found earlier in `0.14.0`–`0.19.1` tests. **Fixes `OV-28`/`OV-29`, `FIX24`–`FIX27` (`OV-24`–`OV-27`), and all `0.18.0`–`0.19.1` upgrades ship in `0.19.2`**; in-game / two-PC verification (`FIX28`, `FIX24`, `R1–R12`, `LT1`, `PT15`) remains open, see the [test tracker](docs/ingame-tests.md#was-zuerst-geprüft-werden-muss).

| ID | Status in `0.19.2` | Summary |
|---|---|---|
| FIX24 | Hardened in `0.19.2` (`OV-29`, retest open) | Faster approach/boarding (`3.0`), pull-away warp, door pre-placement, multi-seat fallback & collision guard |
| FIX28 | Fix built in `0.19.2` (`OV-28`, retest open) | Stops 3.1 s Wanted Shared/Split ping-pong spam (`WantedSync` + `fakepeer`) & `"1 star"` singular grammar |
| FIX25 | Fix built (retest open) | Blip style switched to `0x1857A152` for minimap & world map |
| FIX26 | `0` slow ticks in 10-min local log (2-PC / 24-car check open) | `FrameBudgetGovernor`, lock-free `SwissWorldScanner`, `VirtualQuery` removed |
| FIX27 | Fix built (retest open) | **`BeingRevived` timeout & `downSeq_++` guard against control lock.** Still test with backed-up save until retest confirms |

<a name="help-us-test"></a>

## 🧪 Help us test

No programming needed. **Ten minutes and one test case already help.**

1. Pick a case from the [in-game test tracker](docs/ingame-tests.md). Good first ones: **CH03** (chat), **PR02** (shop entrance), **CH10** (ping on a moving car).
2. Play it and note what **each** player saw.
3. [Submit your result](https://github.com/acuteflower/luzlink/issues/new?template=playtest.md). Passing runs count just as much as bugs.

<a name="contribute"></a>

## 💜 Contribute

| You are… | You can… | Start here |
|---|---|---|
| 🎮 **A player** | Test with a friend, report bugs and successes | [Test tracker](docs/ingame-tests.md) |
| 📸 **A creator** | Send screenshots, clips and guides | [Media guide](docs/media/README.md) |
| 🌍 **A translator** | Improve texts or add a language | [Translations](CONTRIBUTING.md#translations) |
| 💻 **A developer** | Fix issues, build features, write tests | [Developer guide](CONTRIBUTING.md#code) |
| 🔌 **A mod or launcher author** | Plan an integration with us | [Proposal](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) |

Read the **[contributing guide](CONTRIBUTING.md)** to get going. English and German are both welcome.

<!-- community:start -->
## Collaborate with us

We welcome collaborations, from a single evening of playtesting to a shared launcher integration. You can start with a short idea in English or German.

- **Play together** — Try the same trip on two PCs. If a passenger disappears, tell us where the two views first differ and whether reconnecting helps.
- **Build an integration** — Working on a launcher or another co-op mod? Share your target build and how players install updates. We can compare dependencies and plan a small compatibility test.
- **Show both perspectives** — We would love paired screenshots, short clips and setup guides. Tell us how to credit you. Hide invite codes, addresses and Discord names before sharing.

[Propose a collaboration](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) · [Contributing](https://github.com/acuteflower/luzlink/blob/main/CONTRIBUTING.md) · [Screenshot guide](https://github.com/acuteflower/luz/blob/main/docs/brand/ingame/README.md)

<!-- community:end -->

<a name="faq"></a>

## ❓ FAQ

<details>
<summary><b>Is this GTA Online?</b></summary>

No. LuzLink connects two story-mode games directly. It has nothing to do with GTA Online.
</details>

<details>
<summary><b>Do we need a server or a port forward?</b></summary>

Usually not. One player hosts in their own game. LuzLink tries LAN, IPv6, your router's automatic port opening and hole punching. If a network blocks all of them, a VPN such as Tailscale or the self-hosted relay helps.
</details>

<details>
<summary><b>Can more than two people play?</b></summary>

No. LuzLink is built for exactly two: Jason and Lucia.
</details>

<details>
<summary><b>Do we both need the game?</b></summary>

Yes. Each player needs their own copy and PC. LuzLink ships no game files.
</details>

<details>
<summary><b>Can it damage my save?</b></summary>

LuzLink backs up before the risky steps and keeps the guest's co-op profile separate, but story co-op is experimental. Keep your own backup.
</details>

<details>
<summary><b>How do I update or remove it?</b></summary>

Run `Update-LuzLink.cmd` or `Uninstall-LuzLink.cmd` from the download package, with the game closed.
</details>

<details>
<summary><b>Is this allowed?</b></summary>

LuzLink is a free, MIT-licensed open-source fan project with zero game files. It only connects two consenting players in offline story mode and never touches GTA Online. Independent fan project — not affiliated with, or endorsed by, Rockstar Games or Take-Two Interactive.
</details>

## 🩺 If you get stuck

| Problem | Try this |
|---|---|
| No **F4** menu | Check the active VODKA folder for `mods/LuzHook.dll`, `mods/Luz/LuzLink.asi` and `mods/Luz/LuzLink.luz.json`, then restart |
| No connection | Try LAN first and look at **F4 → Diagnostics** |
| Version mismatch | Install the same release on both PCs |
| Something else | [Open an issue](https://github.com/acuteflower/luzlink/issues/new/choose). Keep codes, addresses, saves and raw logs private |

## 📚 Documentation

[Documentation index](docs/README.md) · [Build and development](DEVELOPMENT.md) · [Contributing](CONTRIBUTING.md) · [Version history](docs/releases.md) · [Support](SUPPORT.md) · [Security](SECURITY.md)

---

<div align="center">

**Part of the Luz family** · [Luz mod manager & LuzHook SDK](https://github.com/acuteflower/luz)

If you'd like to play GTA VI together, a ⭐ helps others find the project.

<sub><a href="LICENSE">MIT License</a> · Independent fan project. Not affiliated with, or endorsed by, Rockstar Games or Take-Two Interactive.</sub>

</div>
