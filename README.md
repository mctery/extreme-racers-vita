# Extreme Racers on PS Vita

An unofficial port of Extreme Racers, a racing game for Windows from 2008 that GameTop gave away for free. It has five tracks, five cars and a championship of ten races, each three laps against five rivals.

The game's own code is translated to C++ and runs natively on the Vita at 960x544 and 60 fps. The port holds none of the game's files.

| | |
|:---:|:---:|
| ![The championship page](docs/images/menu.jpg) | ![A race on the first track](docs/images/race.jpg) |
| Championship | Race |
| ![A race with the rear-view mirror](docs/images/mirror.jpg) | ![The end of a race](docs/images/finish.jpg) |
| Rear-view mirror | Finish |

## Install

You need:

- a PS Vita with HENkaku or Enso, and VitaShell
- your own copy of GameTop's installer `extreme_racers.exe`, which GameTop no longer offers (SHA-256 `31f4f1565d4c21dd30fac82d5ad2ca62d4ec282a5b720b749ea0819b3b97b089`)

Steps:

1. Copy `extreme_racers.exe` to `ux0:data/ExtremeRacers/` on the Vita.
2. Install `ExtremeRacers.vpk` from the [latest release](https://github.com/mctery/extreme-racers-vita/releases/latest) with VitaShell.
3. Start the game. The first start unpacks the game, which takes about half a minute and 45 MB.

After that, `extreme_racers.exe` can be deleted. To update, install the new VPK over the old one; the progress is kept.

The folder of the game installed on a Windows PC works as well: copy its contents to `ux0:data/ExtremeRacers/`. [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) is optional and lets the port use the fourth core.

## Controls

| Button | In a race | In menus |
|---|---|---|
| Left stick | Steer | Move |
| D-pad | Steer, accelerate, brake | Move |
| Cross | Accelerate | Select |
| R | Accelerate | |
| Square, L | Brake, reverse | |
| Circle | Nitro | Back |
| Triangle | Camera | |
| Start | Pause | |
| Touch | | Select |

## Test results

Measured on a PS Vita:

| | 0.1 | 0.4 | 0.6 | 0.7 |
|---|---|---|---|---|
| Frame rate in a race | 18 to 55 fps | 60 fps | 59 to 60 fps | Not measured |
| Start until the main menu | 15 to 20 s | 5.2 s | 4.6 to 5.3 s | 5.1 s |
| Loading a race | about 30 s | 2.1 s | 1.8 to 2.1 s | 1.8 to 2.0 s |

The whole championship was played through with version 0.7 without errors.

## Build

You need [VitaSDK](https://vitasdk.org), Python 3, innoextract and your own `extreme_racers.exe`. Set `VITASDK`, then run in the top folder:

```sh
python3 -m venv tools/venv
tools/venv/bin/pip install capstone==5.0.7 Pillow
scripts/libopenmpt.sh

innoextract -d original/raw extreme_racers.exe
tools/venv/bin/python scripts/prepare.py original/raw/app releases/ExtremeRacers

cd port
for m in game renderer gamex86 cgame ui; do
  ../tools/venv/bin/python generate_er.py --module $m --game ../original/raw/app --out generated/$m
done
../tools/venv/bin/python build.py --release --game-files '' --plain-art
```

The installer is `port/build/er.vpk`. How the port works in detail is in the [README of version 0.7](https://github.com/mctery/extreme-racers-vita/blob/5d8b657/README.md#how-the-port-works).

## Rights

The port is not made or endorsed by GameTop and is published without its permission. The installer contains the game's code, translated, but none of its files. Do not share the game's files, or an installer built with them.

## Credits

| Used for | Project |
|---|---|
| Recompiler, Windows runtime | [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun (MIT, [licence](port/LICENSE.ug1vita)) |
| Reading Windows programs | pefile ([licence](port/recompiler/disasm/LICENSE.pefile)) |
| JPEG pictures | [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) ([licence](port/src/third_party/jpeg/LICENSE.md)) |
| The game's archive | [libdeflate](https://github.com/ebiggers/libdeflate) (MIT, [licence](port/src/third_party/libdeflate/COPYING)) |
| GameTop's installer | [LZMA SDK](https://www.7-zip.org/sdk.html) by Igor Pavlov (public domain), with what [innoextract](https://constexpr.org/innoextract/) by Daniel Scharrer shows of the format |
| Music | [libopenmpt](https://lib.openmpt.org) (BSD) |
| OGG sounds | stb_vorbis (public domain) |
| Font of messages | Aileron (CC0) |
| Tools | [VitaSDK](https://vitasdk.org), [Vita3K](https://vita3k.org), [Ghidra](https://ghidra-sre.org), capstone |

This software is based in part on the work of the Independent JPEG Group.
