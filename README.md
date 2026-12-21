# Extreme Racers on PS Vita

A native PS Vita port of Extreme Racers, a free Windows racing game of 2008 from GameTop, made with the Cipher Game Engine. The game's x86 code is translated to C++ ahead of time and compiled for the Vita's ARM processor. OpenGL, the sound library BASS and the parts of Windows that the game uses are replaced by native code. Nothing is emulated while you play.

| | |
|---|---|
| ![The championship page](docs/images/menu.jpg) | ![A race on the first track](docs/images/race.jpg) |
| ![A race with the window backwards](docs/images/mirror.jpg) | ![The end of a race](docs/images/finish.jpg) |

Pictures from Vita3K at 960x544, the size of the Vita's display.

This is an unofficial fan port, made without permission from GameTop. This repository holds no game files, no translated game code and no decompiled code. The installer in the [releases](https://github.com/mctery/extreme-racers-vita/releases) holds no game files either, but it contains the game's code, translated. Either way you need the game's own files, from GameTop's installer. GameTop gave the game away on its website, but its page for it answered 404 on 21 Dec 2026. See [The game, its files and its rights](docs/1-game.md).

## Install the release

1. Install Extreme Racers from GameTop's `extreme_racers.exe` on a Windows PC, or unpack it with `innoextract extreme_racers.exe` (the game is then in `app/`).
2. Copy the game's folder to the Vita as `ux0:data/ExtremeRacers/`, so that `ux0:data/ExtremeRacers/game.exe` exists.
3. Install `ExtremeRacers.vpk` from the release with VitaShell. The settings and the progress are kept in `ux0:data/ExtremeRacers/`.

The hint for the nitro then says SPACE instead of Circle: only `scripts/prepare.py` changes that picture.

## Status

Version 0.6 of 21 Dec 2026. Menus, the championship of ten races, single races on all five tracks, options, pause and saving work. The picture fills the Vita's display at 960x544 without being stretched, and the graphics settings are fixed at the best.

| Measured on a Vita | Version 0.1 | Version 0.4 | Version 0.6 |
|---|---|---|---|
| Frame rate in a race | 18 to 55 fps | 60 fps through a whole race | 59 to 60 fps, with the window backwards as well |
| Main thread per frame | 18 to 56 ms | 7 to 10 ms on average, at most 14 | Not measured |
| Start until the main menu | 15 to 20 s | 5.2 s, of which the logo stays 2 | 4.6 to 5.3 s |
| Loading a race | about 30 s | 2.1 s | 1.8 to 2.1 s |

Version 0.4 removed a hitch of 0.1 seconds and a gap in the sound when the music of a race begins. Version 0.5 puts the game's files into the installer, so the game is one VPK, and 0.6 makes the window backwards end at its frame on the Vita. 0.6 was played on a Vita at 60 fps, and the picture of the window backwards stays in its frame. See [Results on the Vita](docs/4-on-the-vita.md).

An entry for the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store is ready in `psvitaalive/`. It has not been sent.

## What you need

- A Vita or PS TV with HENkaku or Enso, and VitaShell. [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) is optional: with it the port also uses the fourth core.
- The game's installer `extreme_racers.exe` from GameTop, SHA-256 `31f4f1565d4c21dd30fac82d5ad2ca62d4ec282a5b720b749ea0819b3b97b089`.
- A Mac or Linux computer with [VitaSDK](https://vitasdk.org) (in `$VITASDK` or `tools/vitasdk/`), [innoextract](https://constexpr.org/innoextract/) 1.9 or later, and Python 3 with capstone 5.0.7 and Pillow.

## Build it yourself

From the top folder of this repository:

```zsh
python3 -m venv tools/venv && tools/venv/bin/pip install capstone==5.0.7 Pillow
innoextract -d original/raw extreme_racers.exe                              # the game, in original/raw/app/
tools/venv/bin/python scripts/prepare.py original/raw/app releases/ExtremeRacers   # the files for the Vita
scripts/libopenmpt.sh                                                       # the music library, once
cd port
for m in game renderer gamex86 cgame ui; do
  ../tools/venv/bin/python generate_er.py --module $m --game ../original/raw/app --out generated/$m
done
../tools/venv/bin/python build.py --release                                 # build/er.vpk with the game, title ID ERACERS01
```

Then install `port/build/er.vpk` with VitaShell. It contains the game's files from `releases/ExtremeRacers/`, so it is for your own Vita only. `scripts/to_vita.sh vpk` sends it over VitaShell's FTP server and compares it afterwards. The settings, the progress and the log are kept in `ux0:data/ExtremeRacers/`, and a game file there is used instead of the installer's. `build.py --game-files ''` builds the installer without the game, as in the releases; then copy `releases/ExtremeRacers/` to `ux0:data/ExtremeRacers/` (`scripts/to_vita.sh data`). The port checks the SHA-256 of the game's five program files when it starts, and shows a message if they are missing or of another version.

## Controls

| Vita | In a race | In menus |
|---|---|---|
| Left stick | Steer | To the next button |
| D-pad | Steer, accelerate, brake | To the next button |
| Cross, R | Accelerate | Press (Cross) |
| Square, L | Brake, reverse | |
| Circle | Nitro | Back |
| Triangle | Camera | |
| Start | Pause | |
| Touch | | Press a button |

There is no mouse pointer. The options page lists these buttons in place of the graphics settings. The game's settings and the progress of the championship are saved before and after each race.

## Folders

| Folder | Contents | In git |
|---|---|---|
| `port/` | The port: `src/`, `include/`, `recompiler/`, `shaders/`, `tests/`, `assets/` | Yes |
| `port/generated/`, `port/analysis_*.json` | Translated game code, and what the translator found in the game | No |
| `port/build/`, `port/tmp/` | Compiled files, test results | No |
| `docs/` | Documents, and pictures of the game for this page (`docs/images/`) | Yes |
| `psvitaalive/` | Entry for the PSVitaAlive store, with its icon. Not sent yet | Yes |
| `scripts/` | Preparing, installing, measuring, decompiling | Yes |
| `analysis/` | Decompiled code and strings of the game (not in git), logs from a Vita (`vita_logs/`, in git) | Partly |
| `original/` | The unpacked game | No |
| `releases/` | The files for the Vita and the installers, which contain the game | No |
| `livearea/` | Icon and LiveArea pictures made from the game's own menu picture by `scripts/livearea.py`. Without it the installer gets the plain ones in `port/assets/` | No |
| `emu/`, `emu2/` | Two copies of Vita3K for tests | No |
| `tools/` | VitaSDK, Python, libopenmpt, Ghidra and Java for it, innoextract | No |

## Documents

1. [The game, its files and its rights](docs/1-game.md)
2. [How the port works](docs/2-port.md)
3. [Tests and speed](docs/3-testing.md)
4. [Results on the Vita](docs/4-on-the-vita.md)
5. [Commands, settings and tools](docs/5-commands.md)

## Credits

The recompiler and the Windows runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun (MIT, [licence](port/LICENSE.ug1vita)), by way of the SuperChix '76 port. JPEG files are read with [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) ([licence](port/src/third_party/jpeg/LICENSE.md)), the game's archive is unpacked with [libdeflate](https://github.com/ebiggers/libdeflate) 1.24 (MIT), music is played with [libopenmpt](https://lib.openmpt.org) 0.8.11 (BSD) and OGG sounds are decoded with stb_vorbis (public domain). The font of messages on the screen is Aileron (CC0). Built with [VitaSDK](https://vitasdk.org), tested with [Vita3K](https://vita3k.org), analysed with [Ghidra](https://ghidra-sre.org) and capstone.
