# Tests and speed

## Tests in the emulator

The tests run in Vita3K on a Mac, with scripts. `port/play.sh <tag> [seconds]` installs the build in `emu/`, reads a test script from standard input, takes a picture of the window at each `shot` and stops at the end of the script. Pictures go to `port/tmp/shots/`, the log to `port/tmp/<tag>.log`. The commands of a script are listed at the top of `port/src/port/input.cpp`. `EMU=emu2` uses the second emulator, so two tests can run at once; more is too much for a Mac with 8 GB. `EBOOT=<file>` runs another build, `CFG="key=value ..."` adds settings to `er.cfg`. The script puts the game's original settings file back before each run.

| Test in `port/tests/` | What it does |
|---|---|
| `full_race.txt` | A race of the championship, three laps against five rivals, driven by the game's own driver, with result and unlocking |
| `soak.sh` | A: ten races after one another, each ended after a few seconds. B: three races of one lap with result and unlocking |
| `champion.sh` | All ten races of the championship with six cars, 8 seconds each, in both emulators |
| `tracks.sh` | A single race on each of the four tracks after the first, 25 seconds each |
| `shadow.sh` | Shadows at a wall and with six cars |
| `same.sh` | Pictures of the native functions against the translated ones |
| `snaps.sh`, `loads.sh` | Snapshots of races and of loading for `scripts/replay.py` |
| `bundled.sh` | The game's files only in the installer, an empty data folder: a short race and back to the menu. Checks that the written files land in the data folder and that nothing in the installer's folder changes |
| `unpack.sh` | Only GameTop's installer in an empty data folder, no game files in the port's installer: the port unpacks the game, then a short race and back to the menu. Checks that the unpacked files are the same as `releases/ExtremeRacers/` and that no `.part` file is left |

`scripts/check_native.sh` runs the same frames with native and with translated functions and compares the game's memory afterwards.

The emulator is no measure of speed. It compiles the GPU programs of each new track as it meets them, so the first seconds on a track can be slow there, and the first race often stands still for a second ("Server time glitch" in the log).

## Version 0.7

Made on 22 Dec 2026: the port unpacks the game from GameTop's installer and makes the hint for the nitro (see [Files and loading](2-port.md#files-and-loading)).

| Test | Result |
|---|---|
| `installer.cpp` built for the Mac, on an empty folder | The eight files and the hint the same, byte for byte, as `releases/ExtremeRacers/`, in 1.8 s. A second run unpacked nothing, in 0.2 s |
| `tests/unpack.sh` | Unpacked 8 of 8 files in 4.8 to 12 s (slower with both emulators running), hint made, menu, race and back. No `.part` left |
| The first `unpack.sh` | The emulator crashed before the menu. With only `game.exe` to unpack it crashed too; with only the hint to make it did not. Cause: the progress picture was freed while the emulator still showed it. Fixed as described in [Files and loading](2-port.md#files-and-loading); the log then says when the picture was freed, after the game's first frame |
| `game.pak` and `uix86.dll` missing, installer there | 2 of 8 files unpacked, then menu, race and back |
| A wrong `extreme_racers.exe` of 1 MB | The message "The game could not be unpacked" with the reason, then the port stops |
| A long path and a hash of 128 characters on the message screen | Broken over lines instead of running off the screen |
| `tests/bundled.sh` | Menu, race and back to the menu, no unpacking |
| `full_race.txt` with the window backwards | First place in 1:59, a new track and a new car unlocked, as before |
| `build.py --release` | 257 objects, no warnings |

## After version 0.6

On 22 Dec 2026 the comments were taken out of the port's own code (not out of `port/src/third_party/`, `pefile.py` and `ordlookup/`, and not the licence of `port/vita.ld`), and the crash notice, the default data folder, the audio dump and the executable's name for GetModuleHandle got this game's names.

| Test | Result |
|---|---|
| The C and C++ files, read by `gcc -fpreprocessed` before and after | The same tokens |
| The Python files, as `ast` reads them, docstrings aside | The same |
| The shell scripts, `zsh -n` | No errors |
| `generate_er.py` for all five modules | The same code as before |
| `build.py --release` | 255 objects, no warnings |
| `tests/bundled.sh` | Menu, race and back to the menu, no errors |
| `full_race.txt` with the window backwards | First place in 1:59, a new track and a new car unlocked, as before |

## Version 0.6

| Test | Result |
|---|---|
| A race with the window backwards and `view_spill=40`, without and with the change | Without it the view reached 40 pixels beyond its frame, as on the Vita; with it, it ended at the frame |
| The same at normal settings | The window backwards and the race look as with 0.5 |
| `full_race.txt` with the window backwards | First place in 1:59, a new track and a new car unlocked |
| `soak.sh` A | Ten races loaded and left, no errors |
| The installer of the release (`--game-files '' --plain-art`) with the game's folder as innoextract unpacks it, in `ux0:data/ExtremeRacers/` | Menu, race and back to the menu, as with the folder that `scripts/prepare.py` makes |
| The menus | Unchanged: the change applies only to the box of the window backwards. Applied to every view in a part of the display, it left a dark patch in a corner of the championship page in some runs |

## Version 0.5

| Test | Result |
|---|---|
| `bundled.sh` | Started from the installer's files alone, `game.pak` kept in memory, the engine sound read from `app0:ExtremeRacers/`, menu, race and back. The game wrote `game/autoexec.cfg` and `game/logfile.txt` into a new `game/` folder of the data folder. The installer's folder was unchanged |
| Game files in both places, as on a Vita that had version 0.4 | The data folder's files were used, `engine.wav` from `ux0:data/ExtremeRacers/` |
| `soak.sh` A, game files only in the data folder | Ten races loaded and left, no errors |

## Version 0.4

| Test | Result |
|---|---|
| Screens of 0.3 and 0.4 side by side | Main menu and pause page: the same to the last pixel apart from the noise of JPEG. Championship page: only the turning car differs |
| `full_race.txt` | First place in 1:59, a new track and a new car unlocked, as before |
| `champion.sh` | All ten races drawn right, 55 to 59 fps in the emulator, no errors |
| `soak.sh` A | Ten races loaded and left, no errors |
| `tracks.sh` | 56 to 60 fps on all four tracks, 0.8 to 1.9 ms of the main thread per frame, as with 0.3 under the same conditions |
| `shadow.sh` | Passed |
| Moving the music | "music moved to part 62" for the menus and "part 0" for the race, in 2 to 39 ms in the emulator, while the mixer goes on |
| Pictures as slow as on the Vita (`picture_delay=40`) | The race waits at the end of loading as on the Vita; the main thread only waits, the threads put the pictures into GPU memory |
| `scripts/replay.py` on the loading of a race | The same as 0.3 within 3 ms |

The swizzle of blocks in squares (see [Pictures](2-port.md#pictures)) was checked on the Mac against the old way, one block at a time: 2,061 levels of all three formats and all sizes from 4x4 to 1024x1024, the same bytes.

## Version 0.3

| Test | Result |
|---|---|
| Pictures of the pages: logo, main menu, championship, single race, options, race, pause, result, "Congratulations" | Nothing stretched. The menus fill the display. The white page of the logo stays white to the ends |
| Options: no graphics settings, the arrows left out of the choice with the D-pad, a change accepted and saved | Passed |
| A settings file with the low graphics settings | The game starts with the best and saves those |
| Race with the window backwards, the four cameras, nitro hint, three laps with result and unlocking (`full_race.txt`) | Passed, first place in 1:59 as before |
| `champion.sh`, `tracks.sh`, `shadow.sh` | Passed, no errors |

## Version 0.2

| Test | Result |
|---|---|
| `full_race.txt` | Passed: first place in 1:59. The next track and a new car were unlocked |
| `soak.sh` | Passed. Memory in use stays at 29 MB |
| `champion.sh`, `tracks.sh` | Passed, no errors in the logs |
| `shadow.sh` | Passed |
| `same.sh` | The same pictures, apart from parts that the translated functions leave out when they run out of vertex memory |
| Options, pause, question, back to the menu | Passed |
| `check_native.sh`: 60 frames of race 8 | The collisions leave the same memory behind. Matrices, particles and wheels differ in the last digits of some floats |
| `replay.py --alignment`: memory accesses that the Vita refuses and the emulator allows | None, in two races, the start, loading, and the work of the helper threads |

## Speed

Before a Vita was at hand, the speed was estimated with `scripts/replay.py`. It takes a snapshot of the memory from the emulator (`snap` in a test script) and runs the main thread in Unicorn, with a cost for each instruction as on the Cortex-A9 at 444 MHz (`scripts/a9.py`, `scripts/loadtime.c`). Waiting for the memory card and writing to GPU memory are not part of it. For version 0.1 the Vita needed 1.0 to 1.3 times as long as this estimate in races.

| Main thread, ms per frame in the estimate | Version 0.1 | Version 0.2 |
|---|---|---|
| Race 1, four places, frame in the middle of the order | 26 to 37 | 3.0 to 3.6 |
| Race 1, longest frame | 70 | 5.8 |
| Race 8, which has the most to draw: middle, longest | | 3.1 to 4.4, 6.8 |
| Race 8 with the window backwards: middle, longest | | 6.3, 8.3 |

| Loading, main thread in the estimate | Version 0.2 |
|---|---|
| Start, until the logo | 0.3 s |
| A race | 0.6 s, and about 2 s of work for pictures shared by the other cores |

The wider view of version 0.3 has more to draw. Race 8 at about the same moments with both views, 12 frames each: the main thread needs 2.1 to 4.0 ms per frame with the view of 0.2 and 2.3 to 5.7 with that of 0.3, 12% more on average. In the emulator a frame has up to 22% more triangles. The most vertex memory a frame used was 1.1 MB of 4 MB. On the Vita, version 0.3 then ran at 60 fps through a race ([results](4-on-the-vita.md)).

The loading of a race in the estimate, version 0.3: frames of 138 and 280 ms (the track), then frames of 4 to 40 ms, about 0.6 s in all. The first frame of the race takes 684 ms in the estimate, of which 672 ms are 35 pictures that the main thread makes itself there, because the estimate has no other threads.

Snapshots of version 0.1 in race 1 are kept in `port/tmp/snaps/` (`r0` to `r3`, with `er.elf`). `replay.py --display 1.2 --long 5` lists the longest frames and why they are long, `--cache` adds the processor's caches.
