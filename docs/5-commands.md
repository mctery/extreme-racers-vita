# Commands, settings and tools

## Setting up

| What | Where | How |
|---|---|---|
| VitaSDK | `$VITASDK`, or `tools/vitasdk/` | [vitasdk.org](https://vitasdk.org). `port/build.py` and `scripts/replay.py` take `$VITASDK` first |
| Python 3 | `tools/venv/` | `python3 -m venv tools/venv`, then `tools/venv/bin/pip install capstone==5.0.7 Pillow`, and `unicorn` for the estimates |
| libopenmpt 0.8.11 for the Vita | `tools/libopenmpt-src/vita/` | `scripts/libopenmpt.sh` downloads, checks and builds it, in about 5 minutes on an M1 Mac. On 21 Dec 2026 its 152 object files were the same, byte for byte, as those of the library that versions 0.1 to 0.4 were built with |
| innoextract 1.9 | anywhere | `brew install innoextract` on a Mac. Only to translate the game and for `scripts/prepare.py`: on the Vita the port unpacks the installer itself |
| Vita3K | `emu/`, `emu2/` | Two copies, each with the firmware installed, for the tests |
| Ghidra 12.2 and Java | `tools/ghidra/`, `tools/jdk/` | `scripts/ghidra/get.sh` downloads and checks them. Only for decompiling |

## Commands

From the top folder:

```zsh
innoextract -d original/raw extreme_racers.exe                                    # the game
tools/venv/bin/python scripts/prepare.py original/raw/app releases/ExtremeRacers   # the files for the Vita
cd port
../tools/venv/bin/python generate_er.py --module game --game ../original/raw/app --out generated/game
#   and the same for renderer, gamex86, cgame and ui
../tools/venv/bin/python build.py --release          # build/er.vpk with the game's files; without --release the translated code is built at -O1
cp build/er.vpk ../releases/ExtremeRacers.vpk
../scripts/to_vita.sh vpk                            # to ux0:/downloads/ over VitaShell's FTP server
../scripts/to_vita.sh exe                            # the installer original/extreme_racers.exe to ux0:/data/ExtremeRacers/
```

- The version number is `s_version` in `port/src/port/main.cpp`; `build.py` writes it into the installer.
- `build.py` puts the game's files from `releases/ExtremeRacers/` into the installer, in `app0:ExtremeRacers/` (45.6 MB in all). `--game-files ''` leaves them out; then the port unpacks them from `ux0:data/ExtremeRacers/extreme_racers.exe` (`scripts/to_vita.sh exe`), or they have to be in `ux0:data/ExtremeRacers/` already (`scripts/to_vita.sh data`). An installer with the game's files is for your own Vita only.
- `--plain-art` takes the icon and LiveArea of `port/assets/`, drawn by `scripts/plain_art.py`, even when `livearea/` is there. The installer of a release is built with `--game-files '' --plain-art`.
- After a change of `NATIVE` in `generate_er.py`, that module has to be generated again.
- `build.py` takes the icon and LiveArea from `livearea/` if it is there, else the plain ones from `port/assets/`. `scripts/livearea.py original/raw/app/game/game.pak livearea` makes them from the game's own menu picture, for your own Vita only.
- `scripts/to_vita.sh vpk|exe|data|log|check [address]`: the address of the Vita's FTP server is the second argument.
- `original/extreme_racers.exe` is GameTop's installer, for `to_vita.sh exe` and `port/tests/unpack.sh`. On the owner's computer it is a link to the copy in the downloads folder.

## Settings

In `ux0:data/ExtremeRacers/er.cfg`, one per line:

| Setting | Effect |
|---|---|
| `timing_log=on` | Writes frame times to `er.log` every five seconds, and each frame over 50 ms |
| `console_log=on` | Writes the engine's messages to `er.log` |
| `sound=off` | No sound |
| `translated=on` | Uses the translated functions where there are native ones |
| `preload=off` | Reads `game.pak` from the card each time instead of keeping it in memory |
| `picture_threads=off`, `vertex_threads=off` | Does this work on the main thread, for `replay.py` |
| `picture_delay=<ms>` | For tests: each picture takes that much longer, to be as slow as on the Vita |
| `view_spill=<pixels>` | For tests: views in a part of the display get a larger viewport than their scissor box, so that the emulator draws beyond the box as the Vita does |
| `view_edges=off` | For tests: the window backwards no longer ends at its edges ([The display](2-port.md#the-display)) |
| `snapshot=<name>` | Writes a snapshot before the game starts |
| `input_script=<file>` | Plays a test script |
| `sound_record=on` | Writes what the mixer plays to `sound.pcm` |

## Scripts

| Script in `scripts/` | Use |
|---|---|
| `prepare.py` | The files for the Vita, from the unpacked game |
| `inno_map.py` | The places of the game's files in GameTop's installer, for the table in `port/src/port/installer.cpp` |
| `nitro_ring.py` | The Circle button of the hint for the nitro, as `port/src/port/nitro_ring.h` |
| `to_vita.sh` | Sends the installer and the files to the Vita and compares them, gets the log |
| `libopenmpt.sh` | Builds libopenmpt for the Vita |
| `livearea.py` | Bubble icon and LiveArea from the game's menu picture |
| `plain_art.py` | The plain icon and LiveArea in `port/assets/`, without the game's artwork |
| `replay.py`, `a9.py`, `loadtime.c` | The estimate of the main thread on the Vita's processor ([Speed](3-testing.md#speed)) |
| `check_native.sh`, `probe_guest.py`, `memdiff.py` | Native against translated functions, by the memory they leave |
| `decompile.sh`, `ghidra/` | Ghidra without its window: decompiles a program into a C file |
| `fn.py`, `x86dis.py`, `glnames.py` | A function decompiled or disassembled; names of the OpenGL pointers in the decompiled renderer |
| `peinfo.py`, `strings16.py` | Sections, imports and strings of a Windows program |
| `sheet.py`, `winlist.swift` | Pictures on one sheet; the window of the emulator for screenshots |

## Folders

| Folder | Contents | In git |
|---|---|---|
| `port/` | The port: `src/`, `include/`, `recompiler/`, `shaders/`, `tests/`, `assets/` | Yes |
| `port/generated/`, `port/analysis_*.json` | Translated game code, and what the translator found in the game | No |
| `port/build/`, `port/tmp/` | Compiled files, test results | No |
| `docs/` | Documents, and the pictures of the game in the README (`docs/images/`) | Yes |
| `psvitaalive/` | Entry for the PSVitaAlive store, with its icon. Not sent yet | Yes |
| `scripts/` | Preparing, installing, measuring, decompiling | Yes |
| `analysis/` | Decompiled code and strings of the game (not in git), logs from a Vita (`vita_logs/`, in git) | Partly |
| `original/` | The unpacked game, and GameTop's installer | No |
| `releases/` | The files for the Vita and the installers, which contain the game | No |
| `livearea/` | Icon and LiveArea pictures made from the game's own menu picture by `scripts/livearea.py`. Without it the installer gets the plain ones in `port/assets/` | No |
| `emu/`, `emu2/` | Two copies of Vita3K for tests | No |
| `tools/` | VitaSDK, Python, libopenmpt, Ghidra and Java for it, innoextract | No |

## Notes

- Work in the emulators, not on the Vita, until a change is tested. Two emulators at once are the most a Mac with 8 GB can take.
- `port/tmp/` holds test results and the snapshots of version 0.1 in race 1 (`snaps/r0` to `r3` with `er.elf`).
- On the owner's computer `tools/venv` and `tools/vitasdk` are links to a copy shared with another project.
