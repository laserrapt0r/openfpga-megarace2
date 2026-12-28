<img src="docs/platform.png" alt="MegaRace II" width="521">

# MegaRace II for Analogue Pocket

**English** · [Deutsch](README.de.md)

An [openFPGA](https://www.analogue.co/developer) core that runs the DOS game *MegaRace II* (Cryo Interactive /
Mindscape, 1996) on the Analogue Pocket.

The core runs the **unchanged original program** from your SD card: it translates the x86 code while the game is
running and answers the DOS, BIOS, VGA, mouse and sound calls the game makes. **No game data is part of this repository
or of its releases** – you need your own copy of the game.

> **Status:** version 0.3.2, playable on the Analogue Pocket. Intro, menus, videos, races on all six tracks and saved games
> work. The game has been played through on the device.

## Installation

1. Unzip the release archive into the root of the SD card and merge the folders.
2. Install the game from GOG.com on a computer (English, French or German version). Put two files per language
   into `Assets/megarace2/common/` on the SD card:

   | File on the SD card | What it is |
   |---|---|
   | `megarace2-XX.gog` | the file `MEGARACE2.gog` from the game folder, unmodified |
   | `megarace2-XX.zip` | a ZIP file you make yourself: `M.EXE`, all `*.INI`, `*.DIG`, `*.HLZ` and `*.DAT` files and the folders `CARS`, `DATA640`, `MUSIC`, `OBJS`, `RESO`, `SFX`, `SOURIS` and `TEXTE` |

   `XX` is the language: `en`, `fr` or `de`. One language is enough; you can also install several.
   Zipping the whole game folder without `MEGARACE2.gog` works as well. Tested files:

   | Language | File | Size | MD5 |
   |---|---|---|---|
   | Deutsch (`de`) | `MEGARACE2.gog` | 899,244,032 bytes | `ae6092ebf8704a9fb207cb8351136239` |
   | | `M.EXE` | 1,112,031 bytes | `f8649e7e36fa77ee3d812288df3bac55` |
   | English (`en`) | `MEGARACE2.gog` | 913,346,560 bytes | `707cae769d3fb7783fa482c2ba9c2625` |
   | | `M.EXE` | 1,110,335 bytes | `a6c3421d5dedfc84b56f11b5b24c3475` |
   | Français (`fr`) | `MEGARACE2.gog` | 872,980,480 bytes | `6c272fd4e9e00e9a507c4f65c254f013` |
   | | `M.EXE` | 1,112,015 bytes | `9b0bc7842f73d18b6d84ff32c7699004` |

   ```
   SHA-256
   4ce2fb3f628c9db3e7107199727fba72ca5f874e397966f53a2b43b6fdc8eac5  de MEGARACE2.gog
   3d9c967a00c6dd15814adff51f09d830608c5c5c11cfdfe45a075e6fc64524fa  de M.EXE
   825c2e7aef595d6e48954844e6b7c4a6609e09eb6dcf20669392e522979fb866  en MEGARACE2.gog
   146a180879a7229b63455d1e828393a9490552b6af3145e78cb5df0ede085920  en M.EXE
   dbc156c6f460ff4ced50035258ccb8a5ac704007752edc83996a46b3f7e3bf79  fr MEGARACE2.gog
   03e3f879c412a090351c44447d1694df19ab062d99ed2b82f171ff2b440fd9a2  fr M.EXE
   ```

   `M.EXE` must be exactly one of these versions. Updaters such as pupdate and Pocket Sync cannot download these files.

3. Start *MegaRace II* from the Pocket's core list (group *Computer*) and choose the entry of your language. Each language
   has its own settings and saved games.

## Controls

| Button | In the race | In the menus |
|---|---|---|
| D-pad, left stick | Steer | Move the pointer |
| A | Accelerate | Click; "Yes" when the game asks a question |
| B | Brake | Back; "No" when the game asks a question |
| R / L | Fire forward / backward | Name field: next / previous letter |
| X | Next front weapon | Right click; name field: delete a letter |
| Y | Next rear weapon | Name field: add a letter |
| Start | Pause bar; skip a video | Back |
| Select | Fire backward | Enter |

In the pause bar the D-pad moves the pointer and A clicks. Docked, the triggers accelerate and brake. The layout expects
the game's default keys.

### Picture size and speed

The game sets its own frame rate: 25 frames per second when driving freely, and about 12 to 40 on the racing line, rising
with the speed of the car. If the hardware cannot keep up, the game slows down instead of skipping frames; the core makes up
delays of up to 240 ms.

The game's setup screen offers two picture sizes, *low* and *high* (default). In simulator measurements of
75 seconds per track, races in the high size average 22 to 25 frames per second at the game's intended speed; only the busiest
scenes of track 4 fall behind (1.6 % on average over the run).

The core outputs races and videos with the game's 400 lines. *Core Settings > Races and videos* in the Pocket menu switches
to 480 lines, in the hand and docked; the change applies at once and is remembered.

Settings and saved games are kept in the Pocket's `Saves` folder. The game can only save between two races of a
championship. The picture next to the list shows what is in a slot.

### Naming saved games

No keyboard is needed: select a slot in the load/save screen, choose the letters with L and R, add the next one with Y and
delete with X. The first press replaces the default name "No save". The name is stored when you save. To rename an existing
saved game, load it, change the name and save it to the same slot. Loading replaces the championship in progress, so save
that first. Replays can be named the same way when you save them after a race.

### Game mechanics

How the opponents behave, how rubber banding works and what the cars and weapons really do is described in
[Game mechanics](docs/GAME_MECHANICS.md).

## How it works

The core is an app for [openfpgaOS](https://github.com/openfpgaOS), which provides a 95 MHz RISC-V CPU, a small GPU,
video and audio on the Pocket's FPGA. On top of it, this project provides what the game needs:

- a translator that turns x86 code (386 and FPU) into RISC-V code block by block, and an interpreter for the rest
- the DOS, DOS extender, BIOS, VGA, VESA, mouse, CD-ROM and Sound Blaster functions the game uses
- the game's CD image and files, read from the SD card

The repository contains no code and no data from the game. The source only names the addresses where the project steps in,
for example to copy a finished picture to the screen. The game's own routines always run from your `M.EXE`.

It is not a general DOS emulator; other games will not work.

## Building

You need Docker, Git, a shell and Python 3. From the repository root:

```sh
tools/setup.sh                      # once: fetches the openfpgaOS SDK, builds the compiler image
tools/pocket.sh                     # build/megarace2.elf
python3 -I tools/paket.py           # dist/megarace2-pocket-v0.3.2.zip
tools/deploy.sh <SD card> <game folder>   # copies the package and your game files to the card
```

`deploy.sh` also makes `megarace2-XX.zip` from the game folder. Structure, tests and limits are described in
[docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md) (German).

## Credits

- [openfpgaOS and its SDK](https://github.com/openfpgaOS/openfpgaSDK) by ThinkElastic (Apache-2.0): FPGA core,
  operating system and libraries. The release contains a modified build, see [fpga/README.md](fpga/README.md); the bitstream
  includes parts by others, see [docs/openfpgaCore_NOTICE.txt](docs/openfpgaCore_NOTICE.txt).
- [musl](https://musl.libc.org/) (MIT): the C library
- libgcc (GPL-3.0-or-later with the GCC Runtime Library Exception): compiler support routines
- [Cephes](https://www.netlib.org/cephes/) by Stephen L. Moshier: polynomial coefficients for sine, cosine and arctangent

The full license texts and notices are in `Cores/laserrapt0r.MegaRace2/LICENSE.txt` inside the release archive.

*MegaRace II* belongs to its respective owners. This project is not affiliated with or endorsed by them, GOG or Analogue.
The platform image was made for this project and uses no graphics from the game.

## Use of AI

This project was made with AI: the source code, tests, documentation and the script that draws the platform image were
written by Claude (Anthropic) using Claude Code, directed and tried out on the Pocket by laserrapt0r. No AI runs in the
core itself.

## License

GPL-3.0-or-later, see [LICENSE](LICENSE). It covers the files of this repository, not the game.
