# Brute Force static recompilation

<a href="https://recomplauncher.com/game/bruteforce"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

An early Windows port of the original Xbox game, built with
[xboxrecomp](https://github.com/sp00nznet/xboxrecomp). The game is built on
your PC from a disc image of your own copy. This repository contains no game
executable, assets, or generated game code.

**This is experimental.** Tutorial gameplay runs, but the full game hasn't
been checked and networking isn't supported. See the
[current status](docs/STATUS.md).

## What you need

- **Your own disc image** of Brute Force for the original Xbox, as an `.iso`
  file (XISO or a full disc dump). The **North American** and
  **European (PAL)** releases work. The project is developed and tested on the
  North American one; the campaign hasn't been tested on the European one.
  Japanese, demo and modified discs are not supported
  ([exact versions](docs/USER_GUIDE.md#supported-game-versions)).
- **A PC** with 64-bit Windows 10 or 11, a Direct3D 11 graphics card, and
  about 6 GB of free space besides the disc image and the tools below.
- **These free tools**, because setup compiles the game:

| Tool | Notes |
| --- | --- |
| [Python](https://www.python.org/downloads/) 3.10 or later | After installing it, open a terminal and run `python -m pip install capstone==5.0.9`. If `python` isn't found, use `py` instead. |
| [Git](https://git-scm.com/downloads/win) | The installer's default options are fine. |
| [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) 2022 (17.5 or later) or 2026 | In the installer, select **Desktop development with C++**. |
| [CMake](https://cmake.org/download/) 3.20 or later | Visual Studio 2026 needs 4.2 or later. You can skip this if you installed **C++ CMake tools for Windows** with Visual Studio. |

## Set up with RecompLauncher

1. Install the tools above. If RecompLauncher is open, close and reopen it so
   that it finds them.
2. [Install RecompLauncher](https://recomplauncher.com/get), then find
   [Brute Force](https://recomplauncher.com/game/bruteforce) in it and
   install it.
3. Choose your disc image when asked. Setup downloads the public build
   components, checks and extracts your disc, and builds the game. This took
   about five minutes on a 16-thread PC and can take much longer on a slower
   one.
4. Press **Play**.

Your disc's files, the built game, saves and logs stay on your PC.

**After an update**, press **Set Up Again** if the game says its build is out
of date. It reuses the files from your disc.

### If something goes wrong

- **"Missing: ..."** Install the tool it names, close and reopen
  RecompLauncher, and set the game up again.
- **"Unsupported executable"** The disc image is a different version of the
  game. The message shows which region and version it found. Releases up to
  `v0.1.5` also refuse European discs and some North American images that work
  now, so update first.
- **Black screen when the game starts** On the game's page in RecompLauncher, set
  **Visibility reports** to **Synchronous**. It is one of the advanced options.
  This fixed it for one player.
- **Anything else** [Open an issue](https://github.com/Tzeentchnet/BruteForce/issues)
  and attach the log. A failed build step names its log file; the game's own
  log is in the data folder's `logs` folder.

## Settings

> [!NOTE]
> The options menu in the game and the graphics presets are newer than the
> latest release, `v0.1.7`, and will be in the next one. In `v0.1.7`, change the
> options on the game's page in RecompLauncher before you press **Play**; some
> have other names there.

Press **Escape** in the game, or hold **RB** and press **Start** on a
controller, to open the options menu. The window, resolution, upscaling, VSync,
frame rate limit and controls change at once; for the rest, the menu offers to restart the game.
The game keeps running behind the menu, so pause it first. The same options are
on the game's page in RecompLauncher, and the
[settings guide](docs/SETTINGS.md) explains every one, with pictures.

![The options menu's Game tab: graphics preset, resolution, upscaling, FSR 1 sharpness, sharper textures, texture filtering, VSync, frame rate limit and window mode; below them, buttons to restore all defaults, restart the game and quit it, and an explanation of the selected option](docs/images/settings.png)

*The options menu with the default settings, at the size of a 1280x800 handheld
screen.*

- **Game:** graphics presets from Low to Ultra, or each graphics option by
  itself; window or fullscreen (Alt+Enter or F11 also switches); sound; and
  English, Spanish, French, German or Italian for text, menus and speech. High
  draws at 4K and is the default. If the game runs slowly, choose a lower
  preset. Direct3D 11 is the default renderer. Vulkan is the other one, for
  graphics drivers with Vulkan 1.3.
- **Controls:** keyboard and mouse play, optional mouse aim (off by default)
  and the sticks. The keyboard, mouse and a controller all play as player 1.
- **Keys & buttons:** the key and controller button for each action. Remapping
  and the options menu haven't been tried with a real controller yet.
- **Advanced:** options for finding out what causes a problem. Leave these as
  they are otherwise.

The picture is always 4:3, with black bars in a wider window. Widescreen isn't
available yet.

## Manual setup

To build and run the game without RecompLauncher, or to work on the project,
follow [Manual setup](docs/USER_GUIDE.md#manual-setup) in the user guide.

## Documentation

- [Status](docs/STATUS.md): what works, what is experimental, and what
  remains open.
- [Settings](docs/SETTINGS.md): every option and control, with pictures, and the
  options menu in the game.
- [User guide](docs/USER_GUIDE.md): manual setup, supported versions, saves,
  runtime options, captures, and diagnostics.
- [Development and tests](docs/DEVELOPMENT.md): synthetic fixtures and
  validation commands.
- [Current findings](docs/FINDINGS.md): observed runtime behavior,
  measurements, and validation limits.
- [Next steps](docs/NEXTSTEPS.md): active work and completion gates.
- [Completed work](docs/COMPLETED.md): finished campaigns, fixed defects,
  and completed milestone steps moved out of next steps.
- [Architecture](docs/ARCHITECTURE.md): executable, game data, runtime, and
  asset organization.
- [Asset formats](docs/ASSETFORMATS.md): decoded resource formats and the
  Blender-importer plan for characters, props, and levels.
- [Rendering architecture](docs/RENDERING.md): graphics ownership,
  synchronization, presentation, and known differences.
- [Performance plan](docs/PERFPLAN.md): performance targets and phase status.
- [Upstream work](docs/UPSTREAM.md): framework patches and contribution
  status.

## Local and proprietary data

Do not commit or redistribute disc images, extracted assets, generated game
code, saves, screenshots of the game, captures, profiles, or runtime logs. The repository
documents fingerprints and structural observations without including game
content.

## Thanks to our contributors

Thank you to everyone who has improved the project with a pull request:

- [@SolberLight](https://github.com/SolberLight): support for the European
  (PAL) release and Visual Studio 2026, and the fix for ground drawn in the
  fog colour ([#13](https://github.com/Tzeentchnet/BruteForce/pull/13)).

## Acknowledgements

This project owes a great deal to the
[Blood Wake recompilation project](https://github.com/minimalice92/bloodwake-recomp)
for both inspiration and implementation details, particularly its rendering
work. Its prior art materially shaped Brute Force's renderer and overall
bring-up approach.

## License

Project-owned source is MIT-licensed. The linked executable includes xemu's
GPL-2.0-or-later DSP interpreter and is distributed, if at all, under
GPL-2.0-or-later as a combined work. Some components use
LGPL-2.0-or-later or LGPL-2.1-or-later.

See [LICENSE](LICENSE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md),
[`LICENSES/`](LICENSES/), and
[`src/xemu_dsp/NOTICE.md`](src/xemu_dsp/NOTICE.md).
