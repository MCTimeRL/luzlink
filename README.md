# LuzLink

Two-player co-op for GTA VI story mode: Jason and Lucia, each playing one lead, one hosting over an encrypted, reliable UDP channel. A plugin for **[LuzHook](https://github.com/acuteflower/luz)** in the visual language of the Luz family.

> **0.12.0-rc.1 · Pre-Release (in testing)** · VODKA only · Build 1.0.2.1 · Direct peer-to-peer / LAN / Tailscale only. Never contacts Rockstar or Xbox services.

## Highlights

- **Encrypted, reliable channel (Protocol 5)** — ECDH P-256 + HKDF-SHA256 + AES-256-GCM via Windows CNG, 6-digit safety code, 128-packet replay window, selective ACK + RFC 6298 RTO.
- **Co-op Card (`F4`)** — Native Luz glass UI (`luzui`): Host, Join, Reconnect, Fly to partner, Compatibility check (build, LuzLink, LuzHook, active mods), Diagnostics tab (live traffic, desync monitor, CSV net log, one-click diagnostic report).
- **Roles & Character Swap** — Host keeps their lead, guest gets the other lead automatically (`Body` lifecycle with vehicle seat & full weapon/ammo transfer, SkyCam join flight, safe save backup before switching); swap leads together with `T` / D-pad Left.
- **Shared World & Movement** — Time & weather sync, bandwidth pacing & upload budget, pause/reconnect/crash-resume, shared entities (vehicles, peds, objects, pickups), movement states, gestures & interactions, vitals (health, armour zones, stamina), and appearance/outfit kit synchronisation.
- **Ghost & Offline Testing (`F9`)** — Local loopback ghost with simulated network lines (`perfect`, `LAN`, `DSL`, `far`, `poor`), `.lzlg` recording/playback, and `fakepeer.exe` for testing without a second PC.

## Install

### Recommended: Luz Installer
Download **`LuzInstaller.exe`** from **[Luz Releases](https://github.com/acuteflower/luz/releases)**. It detects your VODKA installation automatically, installs `LuzHook` as a required dependency alongside `LuzLink`, and keeps everything up to date (with live in-game hot-reload).

### Manual
1. Install **[Luz / LuzHook](https://github.com/acuteflower/luz/releases)** first (`LuzHook >= 1.0.0-rc.1`).
2. Download `LuzLink-v0.12.0-rc.1-win64.zip` from [Releases](https://github.com/acuteflower/luzlink/releases).
3. Copy `mods\Luz\LuzLink.asi` and `mods\Luz\LuzLink.luz.json` into your VODKA `mods\Luz\` folder.
4. Start story mode and press <kbd>F4</kbd> for the co-op card.

## Keys

| Key | Action |
|---|---|
| <kbd>F4</kbd> | Open / close the LuzLink co-op card |
| <kbd>T</kbd> / D-pad Left (hold) | Request lead swap next to your partner |
| <kbd>F9</kbd> | Local ghost on / off |
| <kbd>F10</kbd> | Puppet mode: P1 teleport / P2 velocity |
| <kbd>F11</kbd> | Simulated line: perfect, LAN, DSL, far, poor |
| <kbd>Shift</kbd>+<kbd>F11</kbd> | Hands up / down (on foot) |
| <kbd>Shift</kbd>+<kbd>F9</kbd> | Start / save `.lzlg` recording (`mods\Luz\LuzLink\`) |
| <kbd>Shift</kbd>+<kbd>F10</kbd> | Play back latest recording |

Settings: in-game via Luz (<kbd>F3</kbd>) → LuzLink, or `mods\Luz\settings\LuzLink.ini`.

## Building

Requires Windows x64, Visual Studio 2022 (Desktop C++), CMake 3.21+, and a built **[acuteflower/luz](https://github.com/acuteflower/luz)** checkout beside this repository (`..\luzhook` or pass `-DLUZHOOK_DIR=...`):

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="..\luzhook"
cmake --build build --config Release
powershell -ExecutionPolicy Bypass -File tools\test.ps1
powershell -ExecutionPolicy Bypass -File tools\package.ps1 -Version 0.12.0-rc.1
```

## Documentation

- [Masterplan](docs/masterplan.md) · [Konzept](docs/konzept.md) · [Testabend / Live Tests](docs/live-tests.md)
- Subsystems: [Kanal](docs/kanal.md) · [Handshake](docs/handshake.md) · [Rollen](docs/rollen.md) · [Figur](docs/figur.md) · [Bewegung](docs/bewegung.md) · [Animationen](docs/animationen.md) · [Aussehen](docs/aussehen.md) · [Vitalwerte](docs/vitalwerte.md) · [Entities](docs/entities.md) · [Diagnose](docs/diagnose.md)
- Research: [Netcode](docs/research/netcode.md) · [Jason & Lucia](docs/research/duo.md) · [Puppe](docs/research/puppet.md) · [Combat](docs/research/combat.md) · [Aussehen](docs/research/aussehen.md)
- [Changelog](CHANGELOG.md)

---

<sub>[MIT](LICENSE) · Independent fan project for offline / peer-to-peer story mode. Not affiliated with Rockstar Games or Take-Two Interactive.</sub>
