[![LuzLink · GTA VI story mode co-op](https://raw.githubusercontent.com/acuteflower/luzlink/main/docs/brand/link.svg)](https://acuteflower.github.io/luz/luzlink.html)

# LuzLink · Two-player co-op for GTA VI story mode

**[↓ Download for Windows](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)** · [Website](https://acuteflower.github.io/luz/luzlink.html) · [Deutsch](README.de.md) · [LuzHook & SDK](https://github.com/acuteflower/luz) · [GitHub Issues](https://github.com/acuteflower/luzlink/issues/new/choose)

One of you drives. The other marks the next turn. Play Jason and Lucia on two PCs, share a car and switch leads without leaving the session. LuzLink is a GTA 6 story mode mod built on LuzHook.

> **0.14.0 · Release Candidate** · Windows x64 · VODKA · GTA VI `1.0.2.1` / `1794606036`

> Use matching versions and separate save backups. Mission and save sync are experimental. A complete two-PC campaign has yet to be verified. No GTA Online or game files included.

## Your first shared drive

1. **Both players** · Close the game. Extract the entire `LuzLink-v0.14.0-win64.zip` and run `Install-LuzLink.cmd`. The bundle includes LuzHook. The script can request admin rights for a private-network UDP rule (27314–27339).
2. **Host** · Load story mode, open **F4 → Session**, host and send your `LZ-` code privately.
3. **Guest** · Use **F4 → Session → Join**. Paste the code or pick the host on LAN. If an `LR-` reply appears, send it back privately.
4. **Meet up** · Compare the six digits over voice. Start in free roam, ping a parked car and check that both players see the passenger.

| In game | Key | Try it |
|---|---|---|
| Navigate | **B** | Mark a spot, double-tap for danger |
| Chat | **Y** | Enter sends, Esc cancels |
| Swap roles | **T** | Request while standing together |
| Revive | **E** | Hold for two seconds nearby |
| Solo test | **F9** | Replay your movement with a local ghost |

## If you get stuck

- **No F4 menu?** Check the active VODKA folder for `mods/LuzHook.dll`, `mods/Luz/LuzLink.asi` and `mods/Luz/LuzLink.luz.json`, then restart.
- **No connection?** Try LAN first and check F4 → Diagnostics. Direct peers may see your IP. Keep codes, saves and raw logs private.
- **Maintenance** · `Update-LuzLink.cmd` / `Uninstall-LuzLink.cmd` · [SHA-256](https://github.com/acuteflower/luzlink/releases/download/v0.14.0/SHA256SUMS.txt)

[Test results (DE)](docs/release-checks.md) · [Build & SDK](DEVELOPMENT.md) · [Verbindung](docs/verbinden.md) · [Discord](docs/discord.md) · [Story](docs/story-coop.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)

Independent fan project. No affiliation with Rockstar Games or Take-Two.
