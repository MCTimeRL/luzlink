# 📦 Version history

**English** · [Deutsch](releases.de.md) · [README](../README.md) · [Detailed changelog (German)](../CHANGELOG.md) · [All downloads](https://github.com/acuteflower/luzlink/releases)

LuzLink was built in a very short, very busy stretch. Versions marked **release** have a download; the others are development steps.

Both players need the same major and minor version.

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
