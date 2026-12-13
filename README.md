[![LuzLink · GTA VI story mode co-op](docs/brand/hero-luzlink.png)](https://acuteflower.github.io/luz/luzlink.html)

# LuzLink · Two-player co-op for GTA VI story mode

**[↓ Download for Windows](https://github.com/acuteflower/luzlink/releases/tag/v0.14.0)** · [Website](https://acuteflower.github.io/luz/luzlink.html) · [Deutsch](README.de.md) · [LuzHook & SDK](https://github.com/acuteflower/luz) · [Collaborate](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) · [GitHub Issues](https://github.com/acuteflower/luzlink/issues/new/choose) · [In-game test tracker](docs/ingame-tests.md)

Play Jason and Lucia in GTA VI story mode. LuzLink connects two PCs over LAN or an encrypted peer-to-peer connection. Discord invites are optional.

> **0.14.0 · Release Candidate** · Windows x64 · VODKA · GTA VI `1.0.2.1` / `1794606036`

> Use matching versions and separate save backups. Mission and save sync are experimental. A complete two-PC campaign has yet to be verified. No GTA Online or game files included.

## What can we do together?

**Spend the afternoon on opposite sides of the city. Meet up for a job. Leave in the same car.**

You’re at the garage putting the finishing touches on your favourite ride. Your friend is halfway across town, already inside the store you planned to visit together. A ping lands on a moving car. By the time you catch up, the quiet drive home has turned into a police chase and you’re negotiating who gets to drive.

That’s the idea behind LuzLink. You each play a lead on your own PC, with your own camera, controls and plans. Here’s what’s built into the release candidate and what we’re taking through [in-game testing](docs/ingame-tests.md).

### Go your own way, then find each other again

- **Split up across the map.** Go for a swim, explore an interior or start a side activity while your friend stays outside. Send an invitation when you want company or use the SkyCam trip to catch up.
- **Give directions that move.** Press **B** on a passing car to tag the car itself. Double-tap for danger, share a waypoint or open **Y** to agree on a rendezvous. Screen-edge arrows help when your friend is out of view.
- **Swap lives for a while.** Meet on foot and hold **T** to request a Jason/Lucia swap. Look for each other’s outfits, gestures, glances and even the difference between someone who walked here and someone who swam.

### Make the car part of the story

Pick up your friend, switch seats and let the next driver pick the radio station. Compare the paint, wheels, broken panels, lights and horn from both seats. Take a bike out, try a boat, test a flight or see whether the trailer is still attached when you arrive.

Found a keeper? Save a personal vehicle, call it back later, visit the workshop and try the **four-slot garage**. [Shared rides](docs/fahrzeuge.md) · [Vehicle ownership](docs/vehowner.md)

### Share the job, the payout and the aftermath

A store robbery has a whole co-op sequence. The clerk reacts, the register changes, the crew collects the payout and the escape continues outside. The default split is **50/50**. You can compare that with the finder-keeps-all setting.

Police attention depends on where each player is. Around you, LuzLink tracks traffic, pedestrians, wildlife, doors, pickups, time and weather. If one player goes down, the other can try to help. **Revival can currently get stuck in the companion test.** See [FIX27](docs/ingame-tests.md#was-zuerst-geprüft-werden-muss) before testing it.

### Have a life between missions

Send money, pass over a medkit, restock snacks, invite your partner home or propose sleeping until six in-game hours have passed. Both players get a say. The guest has a separate co-op profile, so you can test what carries over between evenings. [Co-op economy](docs/wirtschaft.md) · [Stores and garages](docs/laeden.md)

### Follow the story from two perspectives

The experimental story tools cover mission invitations, shared objectives, cutscenes, subtitles, phone calls and checkpoints. If a sequence only has room for one lead, the guest can follow through a spectator camera or head back to free roam. One especially useful test is to compare the last line of dialogue and the first objective after a cutscene on both PCs.

**A full two-PC campaign is still unverified.** Use disposable test profiles for save transfers and keep independent backups. [Story co-op](docs/story-coop.md) · [Dialogue and checkpoints](docs/dialoge.md)

### Help us put it through its paces

**[Browse every in-game test](docs/ingame-tests.md)** · **[Submit a result](https://github.com/acuteflower/luzlink/issues/new?template=playtest.md)** · [See existing reports](https://github.com/acuteflower/luzlink/issues?q=is%3Aissue+Playtest)

Got ten minutes? Try **CH10** with a moving vehicle or **PR02** at a shop entrance. The tracker links every ID to its exact procedure. It also lists four known issues with boarding, the map marker, performance in traffic and revival. Successful runs are just as welcome as bug reports. English and German are both fine.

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

<!-- community:start -->
## Collaborate with us

We welcome collaborations, from a single evening of playtesting to a shared launcher integration. You can start with a short idea in English or German.

- **Play together** — Try the same trip on two PCs. If a passenger disappears, tell us where the two views first differ and whether reconnecting helps.
- **Build an integration** — Working on a launcher or another co-op mod? Share your target build and how players install updates. We can compare dependencies and plan a small compatibility test.
- **Show both perspectives** — We would love paired screenshots, short clips and setup guides. Tell us how to credit you. Hide invite codes, addresses and Discord names before sharing.

[Propose a collaboration](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) · [Contributing](https://github.com/acuteflower/luzlink/blob/main/CONTRIBUTING.md) · [Screenshot guide](https://github.com/acuteflower/luz/blob/main/docs/brand/ingame/README.md)

<!-- community:end -->

## If you get stuck

- **No F4 menu?** Check the active VODKA folder for `mods/LuzHook.dll`, `mods/Luz/LuzLink.asi` and `mods/Luz/LuzLink.luz.json`, then restart.
- **No connection?** Try LAN first and check F4 → Diagnostics. Direct peers may see your IP. Keep codes, saves and raw logs private.
- **Maintenance** · `Update-LuzLink.cmd` / `Uninstall-LuzLink.cmd` · [SHA-256](https://github.com/acuteflower/luzlink/releases/download/v0.14.0/SHA256SUMS.txt)

[Test results (DE)](docs/release-checks.md) · [Build & SDK](DEVELOPMENT.md) · [Verbindung](docs/verbinden.md) · [Discord](docs/discord.md) · [Story](docs/story-coop.md) · [Changelog](CHANGELOG.md) · [MIT](LICENSE)

Independent fan project. No affiliation with Rockstar Games or Take-Two.
