<div align="center">

# 💜 Contributing to LuzLink

**Every shared drive you report makes the next one better.**

**English** · [Deutsch](CONTRIBUTING.de.md)

[Playtest](#playtest) · [Report a bug](#bugs) · [Ideas](#ideas) · [Screenshots](#media) · [Translations](#translations) · [Code](#code) · [Pull requests](#pull-requests)

</div>

---

Thank you for being here. You don't need to write code to make a real difference: LuzLink has far more features than a single person can test, and many of them can only be judged by **two people at two PCs**.

## Pick your way in

| I want to… | Time | What you need | Go to |
|---|---|---|---|
| Try one feature and report back | 10 min | The game and LuzLink | [Playtest](#playtest) |
| Report something broken | 5 min | What you saw | [Bugs](#bugs) |
| Suggest a feature | 5 min | An idea | [Ideas](#ideas) |
| Share screenshots or clips | 15 min | A nice moment in game | [Screenshots](#media) |
| Improve German or English texts | 30 min | A text editor | [Translations](#translations) |
| Fix or build something | evenings | Visual Studio 2022 | [Code](#code) |
| Integrate LuzLink into a launcher or mod | varies | A short proposal | [Collaboration](https://github.com/acuteflower/luzlink/issues/new?template=collaboration.md) |

English and German are both welcome, everywhere.

<a name="playtest"></a>

## 🧪 Playtest

This is where help is needed most. The [in-game test tracker](docs/ingame-tests.md) lists **265+ classic test cases** plus **`0.19.2`** rooms/friends (**R1–R12**), **`OV-28`/`OV-29`** wanted/boarding retests (**FIX28**), spawn/parity checks, in-phone trading (**PT15**), native focus menu (**IN14**), map UI (**UI16**), pre-flight (**PF01**), and critical retests (**FIX24–27**).

1. **Pick a case** and check the [existing reports](https://github.com/acuteflower/luzlink/issues?q=is%3Aissue+Playtest). A second independent run is welcome too.
2. **Note your setup**: LuzLink version on both PCs, game build, LAN or internet, one PC or two.
3. **Watch from both sides.** One player does the thing, the other describes what happened. Then swap.
4. **[Submit the result](https://github.com/acuteflower/luzlink/issues/new?template=playtest.md)**: passed, failed, partial or blocked. One case per issue.

**Good first cases**

| Case | What you do | What to watch |
|---|---|---|
| **CH03** · Chat | Both press <kbd>Y</kbd> and exchange messages with umlauts | Messages arrive once, in order; controls come back after closing |
| **PR02** · Interiors | One enters a shop, the other waits, then both go in and out | Where is your partner, when are they visible, do you ever see two of them? |
| **CH10** · Moving ping | One pings a car with <kbd>B</kbd>, the other drives it away | The marker stays on the same car on both screens |

> [!WARNING]
> Back up your saves first. Stop the test if your controls lock up or your save behaves strangely. Never run story progress tests on your only save.

What counts as proof: a run with the <kbd>F9</kbd> ghost is a local replay, a run with `fakepeer` uses a simulated partner, and **only two real games count as a two-PC test**. Please say which one you did.

<a name="bugs"></a>

## 🐞 Report a bug

[Open a bug report](https://github.com/acuteflower/luzlink/issues/new?template=session.md). The most useful reports answer these:

- Which versions run on **each** PC (GTA VI, VODKA, LuzHook, LuzLink)?
- What did you do, step by step?
- Where did the two screens **first** differ?
- Does reconnecting help? How often does it happen?
- What do the counters in **F4 → Diagnostics** say?

<a name="ideas"></a>

## 💡 Suggest a feature

[Open a feature request](https://github.com/acuteflower/luzlink/issues/new?template=feature.md) and describe the **moment** you want to have together ("we want to…"), not only the technical solution. Check the [roadmap](docs/masterplan.md) first. Some things are out of scope on purpose:

- more than two players, public server browsers, kick or ban systems
- our own voice chat (Discord does that well)
- trainer cheats inside co-op
- anything for GTA Online

<a name="media"></a>

## 📸 Screenshots, clips and guides

The README still shows placeholders, and we would love to fill them with your moments. The [media guide](docs/media/README.md) lists every open slot with size and file name.

Only share captures you made yourself. Hide invite codes, IP addresses, account names and chat. Tell us how you want to be credited.

<a name="translations"></a>

## 🌍 Translations

LuzLink ships English and German.

| Texts | Where |
|---|---|
| Settings, hotkeys and help in the Luz menu | `manifests/LuzLink.luz.json`, under `i18n.de`. The key is the exact English string |
| F4 co-op card | `plugin/card.cpp`, as `tr(L"English", L"Deutsch")` pairs |
| Player docs | `README.md` and `README.de.md`, `CONTRIBUTING.md` and `CONTRIBUTING.de.md`. Please change both copies together |

Every visible string in the manifest needs a matching German entry. A third language needs a code change first, so please open a proposal before translating.

<a name="code"></a>

## 💻 Code

### Set up

You need Windows x64, **Visual Studio 2022** (Desktop development with C++), **CMake 3.21+** and **Python 3.10+**. LuzLink builds against [LuzHook](https://github.com/acuteflower/luz), checked out **next to** this repository:

```powershell
git clone https://github.com/acuteflower/luz.git luzhook
git clone https://github.com/acuteflower/luzlink.git luzlink
```

```powershell
cmake -S luzhook -B luzhook/build -G "Visual Studio 17 2022" -A x64
cmake --build luzhook/build --config Release --target LuzHook
```

```powershell
cd luzlink
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DLUZHOOK_DIR="../luzhook"
cmake --build build --config Release
powershell -ExecutionPolicy Bypass -File tools\test.ps1
```

`tools\test.ps1` runs every check that needs no game, the same one CI runs. **You can contribute without owning the game** as long as your change lives in `core/`.

### Where things live

| Folder | Contents |
|---|---|
| `core/` | Game-independent logic: protocol, crypto, state machines, codecs |
| `plugin/` | Everything that talks to the game, and the F4 card |
| `tests/` | `coretest` and its per-subsystem `.inc` files |
| `tools/` | `fakepeer` (simulated partner), network tests, packaging, installer |
| `manifests/` | Settings and translations shown in the Luz menu |
| `docs/` | One document per subsystem; engine findings in `docs/research/` |

### Test without a second PC

| Tool | What it does |
|---|---|
| <kbd>F9</kbd> in game | Replays your own movement as a ghost |
| `build\Release\fakepeer.exe --listen --port 27315 --verbose` | A simulated partner that follows you, rides along and revives you ([details](docs/begleiter.md)) |
| `fakepeer --scenario <name>` | Scripted situations: vehicles, combat, story and more |
| `python -I tools/test-<area>.py build` | Two-process network test, partly with packet loss |

### Ground rules

These exist because breaking them crashes the game or damages saves. The full list is in [the engineering rules](docs/richtlinien.md) (German).

1. **`core/` knows nothing about the game.** No game headers there, and every rule gets a test.
2. **Distrust every packet.** Decoders reject short, corrupt, NaN or out-of-range data.
3. **Game natives run on the script thread only.** Never from the render thread, a helper thread or `DllMain`.
4. **Stay within the frame budget**: under 1 ms per tick on average.
5. **Never harm a save.** Don't delete or permanently alter the story leads.
6. **Protocol IDs are reserved.** Take `Msg`, `Ev`, state keys and ports only from the registry in the rules, so changes don't collide.
7. **New engine calls need evidence** in `docs/research/`. A faulting native can freeze the whole game.

### Definition of done

- [ ] Logic in `core/` with tests in `coretest`, `0 failed`
- [ ] A `fakepeer` scenario or network test where it makes sense
- [ ] New messages show up in the diagnostics
- [ ] Old recordings (`.lzlg`) still load
- [ ] New visible texts exist in English **and** German
- [ ] A short document in `docs/` and in-game test steps
- [ ] An entry in [CHANGELOG.md](CHANGELOG.md)

<a name="pull-requests"></a>

## 🔀 Pull requests

1. For anything bigger than a small fix, **open an issue first** so we can agree on the direction.
2. Fork, then create a focused branch, for example `fix/passenger-door`.
3. One topic per commit. Say what changed and why, in plain words.
4. Open the pull request against `main` and fill in the template.
5. Say what you **tested** and what still **needs a second PC**. Both are fine, guessing is not.

For network changes, describe how an older peer behaves. Every pull request is built and tested by CI.

## 🚫 Please never upload

- game files, extracted assets or other people's artwork
- saves, memory dumps, raw logs
- invite codes, IP addresses, account names, tokens

## 🤗 Community

Be kind and assume good faith. Our [code of conduct](CODE_OF_CONDUCT.md) is short. Questions go to [support](SUPPORT.md), security problems are described in the [security policy](SECURITY.md).

By contributing, you agree that your contribution is licensed under the [MIT License](LICENSE). Research taken from elsewhere must say where it came from.
