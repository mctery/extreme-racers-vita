# Extreme Racers on PS Vita

An unofficial port of Extreme Racers to the PS Vita. Extreme Racers is a racing game for Windows from 2008 that GameTop gave away for free: five tracks, five cars and a championship of ten races, each race three laps against five rivals. The game's own code is translated to C++ ahead of time and runs natively on the Vita; nothing is emulated. The picture fills the display at 960x544 without being stretched. The port is not made or endorsed by GameTop and holds none of the game's files.

| | |
|---|---|
| ![The championship page](docs/images/menu.jpg) | ![A race on the first track](docs/images/race.jpg) |
| ![A race with the rear-view mirror](docs/images/mirror.jpg) | ![The end of a race](docs/images/finish.jpg) |

## Install

You need a PS Vita with HENkaku or Enso and VitaShell, and your own copy of the game: GameTop's installer `extreme_racers.exe`, SHA-256 `31f4f1565d4c21dd30fac82d5ad2ca62d4ec282a5b720b749ea0819b3b97b089`. GameTop no longer offers it.

1. Copy `extreme_racers.exe` to the Vita as `ux0:data/ExtremeRacers/extreme_racers.exe`.
2. Install `ExtremeRacers.vpk` from the [releases](https://github.com/mctery/extreme-racers-vita/releases) with VitaShell.
3. Start the game. The first start unpacks the game from the installer into `ux0:data/ExtremeRacers/`. This needs about 45 MB more on the memory card; the installer can be deleted afterwards.

The folder of the game installed on a Windows PC works as well: copy it to `ux0:data/ExtremeRacers/`, so that `ux0:data/ExtremeRacers/game.exe` exists. The settings and the progress are kept in `ux0:data/ExtremeRacers/`. [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) is optional: with it the port also uses the fourth core. To build the port yourself, see [Building the port](#building-the-port).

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

The options page lists these buttons in place of the graphics settings.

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
| `view_edges=off` | For tests: the window backwards no longer ends at its edges ([The display](#the-display)) |
| `snapshot=<name>` | Writes a snapshot before the game starts |
| `input_script=<file>` | Plays a test script |
| `sound_record=on` | Writes what the mixer plays to `sound.pcm` |

## Test results

Measured on a PS Vita:

| | Version 0.1 | Version 0.4 | Version 0.6 |
|---|---|---|---|
| Frame rate in a race | 18 to 55 fps | 60 fps | 59 to 60 fps, with the rear-view mirror as well |
| Start until the main menu | 15 to 20 s | 5.2 s | 4.6 to 5.3 s |
| Loading a race | about 30 s | 2.1 s | 1.8 to 2.1 s |

Version 0.7 unpacked the game from the installer on a Vita in 32 seconds at its first start and kept the progress. The whole championship was then played through on it without errors; the start until the main menu took 5.1 s and a race loaded in 1.8 to 2.0 s. Its last session, with races 8 to 10, had no errors in the log.
Version 0.6 was played on a Vita in three races without errors, and the picture in the rear-view mirror stays in its frame.

What changed from version to version:

| Version | Change |
|---|---|
| 0.7 | The port unpacks the game from GameTop's installer and makes the hint for the nitro itself |
| 0.6 | The window backwards ends at its frame |
| 0.5 | A build can hold the game's files in its installer |
| 0.4 | No hitch and no gap in the sound when the music of a race begins: the longest block of the mixer went from 100.5 to 1.8 ms |
| 0.3 | The picture fills the display without being stretched, the graphics are fixed at the best, 60 fps through a race |
| 0.2 | Faster loading, no mouse pointer, no Quit button, the functions that took most of a frame written natively |
| 0.1 | The first build that ran on a Vita, at 18 to 55 fps |

## How the port works

The game's five program files are translated function by function from x86 to C++ (`port/generate_er.py`, with the recompiler of UG1VITA in `port/recompiler/`). That gives 2,625 functions in `port/generated/`, compiled for the Vita's ARM processor. The translated code runs on a runtime that answers the game's Windows calls (`port/src/lib/`, from UG1VITA, with additions) and on a layer for the Vita's hardware (`port/src/platform/`: GPU, threads, cores, log, settings). What is particular to this game is in `port/src/port/`.

The source has no comments: this file explains it.

56 of the game's functions also have a native version, written in C++ for speed or to change what they do. They are listed under `NATIVE` in `generate_er.py`. The translated versions stay in the program: `translated=on` in `er.cfg` uses them, to compare.

### What differs from the original

- The Vita's buttons and the touch screen replace keyboard and mouse ([controls](#controls)). There is no mouse pointer; the stick and the D-pad go from button to button.
- The menus have no Quit button: it did nothing on the Vita. The options page has no graphics settings: resolution 960x544, 32 bits, shadows, textures at full size, filtering and car reflections are fixed.
- Nothing is stretched on the 16:9 display. The menus stay 4:3 in the middle, and their backgrounds go on to the ends of the display, darker towards the ends. The instruments of a race keep their proportions and stay at their side. The race shows as much in height as the original at 4:3 (60 degrees) and more at the sides (91 degrees instead of 80).
- The logo of GameTop stays for 2 seconds instead of 5, and any button skips it.
- The hint for the nitro shows the Circle button in place of the word SPACE. The port makes that picture itself from the game's own (see [Files and loading](#files-and-loading)).
- The game saves only when it is left with Quit. The port saves before and after each race and after the options page.
- Fog is left out. The game uses it only on cars, from 0 to 800 metres, where it does not show.

### Source files

| File in `port/src/port/` | Job |
|---|---|
| `opengl.cpp` | OpenGL 1.2 on the Vita's GXM: matrices, lighting, reflections, shadows, textures |
| `surfaces.cpp` | Draws the surfaces of a frame. A material becomes a list of passes that `opengl.cpp` draws at once |
| `fastrender.cpp` | What can be seen, matrices, particles |
| `fastphysics.cpp` | Collisions of boxes with the track, the same as the original to the last bit |
| `fastload.cpp`, `pak.cpp` | `game.pak` in memory, unpacked with libdeflate |
| `pictures.cpp`, `blockcompress.cpp` | Textures: read, made smaller, compressed and put into GPU memory by other cores |
| `bass.cpp`, `vorbis.c` | Replaces `bass.dll` and `bass_fx.dll`: sounds, the engine sound, music with libopenmpt, OGG with stb_vorbis |
| `input.cpp` | Buttons, sticks, touch, menu navigation, saving, test scripts |
| `screen.cpp` | Proportions of menus, instruments and the view of a race, the options page, the fixed graphics settings |
| `localnet.cpp` | The UDP connection of the engine to itself |
| `console.cpp` | Engine messages in the log |
| `snapshot.cpp` | Writes the memory to a file for `scripts/replay.py` |
| `installer.cpp` | Unpacks the game from GameTop's installer and makes the hint for the nitro |
| `notice.cpp` | A message or a progress bar on the screen: missing game files, unpacking, a crash |
| `native.h`, `neon.h` | What the native functions share |
| `main.cpp`, `window_extra.cpp`, others | Start, window, files |

### The display

The menus (`uix86.dll`) scale themselves to the height of the display, in the middle, and paint the rest black (0x693f1f). The race display (`cgamex86.dll`) scaled across by width/640 and down by height/480. `screen.cpp` gives both the same scale and places each instrument by the function that draws it: place, map and position at the left; time, lap, speed and nitro at the right, 6 pixels from the edge.

The backgrounds of the menus are JPEG pictures of 1024x1024 with a frame of one dark pixel. Beside the menus they go on with their outermost column inside that frame, in 12 steps from full light to 30%.

The Vita's GPU does not end a view at the edges of its viewport: a triangle that reaches beyond them is drawn beyond them, up to the edges of the display. The emulator cuts at the viewport. On the Vita the window backwards therefore showed more than its frame, up to version 0.5. Since version 0.6, when that view clears its depth, `opengl.cpp` sets the depth around its box to 0, the nearest, so that nothing of the view that tests the depth is drawn there; draws of the view that do not test the depth test it after all, at depth 0, and pass only inside the box. The race code reports the box of that view (`screen.cpp`, 0x667166); the menus are left as they were. The region clip of the GPU would not do: it works in tiles of 32x32 pixels.

The game makes the angle of view in height the angle across times height/width (0x6658da). That is right only for small angles: at 960x544 everything was 14% too high, and even at 4:3 on Windows it was 9%. The port works it out with the tangents. The window backwards (an option) gets its own proportions.

`autoexec.cfg` may hold other graphics settings, from the options of version 0.2 or before. They are set to the best after it has run (0x40765b), before the renderer starts.

### Pictures

The renderer asks for each picture of a texture by name (0x5750e6). The port finds it in `game.pak` and hands it to three threads on the other cores (`pictures.cpp`), and the game goes on with a picture of one pixel in its place. A thread unpacks the file, reads the TGA or JPEG, makes the smaller copies, compresses them (BC1, or BC2 with alpha) and, since version 0.4, also writes them into GPU memory. Without compression the textures do not fit in GPU memory. Pictures of the menus and the display have no smaller copies and stay uncompressed.

The main thread takes finished pictures at each frame and each new picture. Who draws with a picture that is not ready waits for it, or makes it himself if no thread has begun it. At the end of loading a race, that wait is the last part of the loading page (see [Test results](#test-results)).

The CPU writes to GPU memory in a scattered order: each level is stored in Morton order. Up to version 0.3 the main thread did that for every picture. Since version 0.4 the threads do it, and blocks are written in squares of 4x4, so that 128 or 256 bytes follow each other instead of 8 or 16. The bytes are the same as before; a check of all sizes and levels from 4x4 to 1024x1024 compared them.

The reflection map `env01_*` is a cube map; its sides are read at once (0x577d10, 0x576a60). The alpha channel of its pictures holds the strength of the reflection, about 18% on average. Ignoring it makes the cars beige.

### Sound

`bass.cpp` replaces BASS 2.3 and BASS_FX as far as `game.exe` uses them: samples with one channel each, the engine sound as a looped stream whose speed changes, and the tracker music (MO3, played by libopenmpt). A thread on core 2 mixes everything to 48 kHz stereo in blocks of 10.7 ms.

A second thread decodes sounds and music: the calls that load them only read the header, and what is started before it is ready begins once it is. Loading the music takes 3 seconds on the Vita, so it is kept when the game frees it: the game loads the same piece for the menus and for each race.

The game moves the music to another part when a menu or a race begins (`BASS_ChannelSetPosition`). libopenmpt then plays the piece from its start to there without sound, which takes 57 to 100 ms on the Vita. Up to version 0.3 the mixer did that while it held the lock of the sound, so the sound stopped for up to 0.1 seconds, and the main thread waited for the lock at its next sound call: a frame of 0.1 seconds when the music of a race began, a few seconds after the race appeared. Since version 0.4 the second thread moves the music, and the mixer leaves the music out until it is there.

### Files and loading

- Since version 0.5 the installer holds the game's files in `app0:ExtremeRacers/`, so one VPK is enough. `ux0:data/ExtremeRacers/` comes first: a file there is used instead of the installer's, and everything the game and the port write goes there (settings and progress in `game/autoexec.cfg`, `registry.txt`, `er.log`). `file.cpp` lists both folders as one and makes the folders that a written file needs. A Vita that still has the game in `ux0:data/ExtremeRacers/` from an older version goes on using those files.
- Since version 0.7 the port unpacks the game itself, with a progress bar, when its installer holds no game files, `ux0:data/ExtremeRacers/extreme_racers.exe` is there and one of the eight files it needs is missing (`installer.cpp`). It knows only GameTop's installer: Inno Setup 5.5.7, 41,751,216 bytes. Each file is its own LZMA stream at a fixed place in it; `scripts/inno_map.py` lists the places from the installer's own table. The five program files were stored with Inno Setup's filter for x86 calls, which the port undoes. Each file is written as `.part`, checked against its SHA-256 and only then renamed, so an unpacking that was broken off goes on at the next start. A `game/autoexec.cfg` that is there already is kept: it holds the progress. On the Vita it uses an LZMA dictionary of 8 MB.
- The port also makes the hint for the nitro, `game/textures/lang_independent_gui/nitrohelp_txt.tga`, when it is in neither folder: it takes the picture from `game.pak`, clears the word SPACE and draws the Circle button there (`nitro_ring.h`, from `scripts/nitro_ring.py`). The result has the same bytes as the picture of `scripts/prepare.py`.
- The display shows the progress bar until the game's first frame replaces it; only then does a thread free its memory. Freed at once, it crashed the emulator, which went on showing the freed memory.
- `game.pak` is read into memory in the background from the start on, 43 MB. What the game asks for comes first. `preload=off` reads it from the card each time instead.
- While a race is loaded the engine asks for about 690 files that do not exist. Each question cost 3 to 9 ms on the memory card. `file.cpp` answers them from the list of the folder.
- The engine reads `autoexec.cfg` through `MultiByteToWideChar` with a buffer one character too short and relies on Windows filling it anyway. Before `kernel32.cpp` did the same, no key was bound and the car did not move.

### Things worth knowing

- Input goes straight to three engine functions: 0x407b16 (key), 0x407b29 (mouse), 0x407b3c (axis). The renderer's own path without DirectInput is broken for arrow keys.
- The pointer still exists for the game: the chosen button is the one under it. The port moves it and leaves out its picture.
- The game itself hides the arrows of the language on the options page (they are at x = 8000) and does not draw those of the camera mode.
- Shadows are only drawn within 40 metres.
- The engine calls `Sleep(0)` once per frame. The shortest wait of the Vita takes 0.4 ms, so the port does not wait there.
- The server of the engine reports "Server time glitch" when it was not called for more than 0.5 seconds, and then catches up. That happens after each loading, before the countdown of a race begins, and does no harm.
- With `translated=on`, races with many cars in view run out of vertex memory and parts of the picture are missing. With the native functions this does not happen.

### How the code became faster

Version 0.1 drew a race at 18 to 55 fps on the Vita. For version 0.2 the functions that took most of a frame were written natively: the collisions of boxes with the track (`fastphysics.cpp`), what can be seen and the particles (`fastrender.cpp`), and the drawing of surfaces with all passes of a material at once (`surfaces.cpp`). Lit vertices and shadows are worked out by two more threads. Version 0.3 ran at 60 fps through a whole race on the Vita, with 6 to 9 ms of the main thread per frame. See [Tests and speed](#speed) for how this was measured before there was a Vita at hand.

## Building the port

### Setting up

| What | Where | How |
|---|---|---|
| VitaSDK | `$VITASDK`, or `tools/vitasdk/` | [vitasdk.org](https://vitasdk.org). `port/build.py` and `scripts/replay.py` take `$VITASDK` first |
| Python 3 | `tools/venv/` | `python3 -m venv tools/venv`, then `tools/venv/bin/pip install capstone==5.0.7 Pillow`, and `unicorn` for the estimates |
| libopenmpt 0.8.11 for the Vita | `tools/libopenmpt-src/vita/` | `scripts/libopenmpt.sh` downloads, checks and builds it, in about 5 minutes on an M1 Mac. On 21 Dec 2026 its 152 object files were the same, byte for byte, as those of the library that versions 0.1 to 0.4 were built with |
| innoextract 1.9 | anywhere | `brew install innoextract` on a Mac. Only to translate the game and for `scripts/prepare.py`: on the Vita the port unpacks the installer itself |
| Vita3K | `emu/`, `emu2/` | Two copies, each with the firmware installed, for the tests |
| Ghidra 12.2 and Java | `tools/ghidra/`, `tools/jdk/` | `scripts/ghidra/get.sh` downloads and checks them. Only for decompiling |

### Commands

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

### Scripts

| Script in `scripts/` | Use |
|---|---|
| `prepare.py` | The files for the Vita, from the unpacked game |
| `inno_map.py` | The places of the game's files in GameTop's installer, for the table in `port/src/port/installer.cpp` |
| `nitro_ring.py` | The Circle button of the hint for the nitro, as `port/src/port/nitro_ring.h` |
| `to_vita.sh` | Sends the installer and the files to the Vita and compares them, gets the log |
| `libopenmpt.sh` | Builds libopenmpt for the Vita |
| `livearea.py` | Bubble icon and LiveArea from the game's menu picture |
| `plain_art.py` | The plain icon and LiveArea in `port/assets/`, without the game's artwork |
| `replay.py`, `a9.py`, `loadtime.c` | The estimate of the main thread on the Vita's processor ([Speed](#speed)) |
| `check_native.sh`, `probe_guest.py`, `memdiff.py` | Native against translated functions, by the memory they leave |
| `decompile.sh`, `ghidra/` | Ghidra without its window: decompiles a program into a C file |
| `fn.py`, `x86dis.py`, `glnames.py` | A function decompiled or disassembled; names of the OpenGL pointers in the decompiled renderer |
| `peinfo.py`, `strings16.py` | Sections, imports and strings of a Windows program |
| `sheet.py`, `winlist.swift` | Pictures on one sheet; the window of the emulator for screenshots |

### Folders

| Folder | Contents | In git |
|---|---|---|
| `port/` | The port: `src/`, `include/`, `recompiler/`, `shaders/`, `tests/`, `assets/` | Yes |
| `port/generated/`, `port/analysis_*.json` | Translated game code, and what the translator found in the game | No |
| `port/build/`, `port/tmp/` | Compiled files, test results | No |
| `docs/images/` | The pictures of the game in this file | Yes |
| `psvitaalive/` | Entry for the PSVitaAlive store, with its icon. Not sent yet | Yes |
| `scripts/` | Preparing, installing, measuring, decompiling | Yes |
| `analysis/` | Decompiled code and strings of the game (not in git), logs from a Vita (`vita_logs/`, in git) | Partly |
| `original/` | The unpacked game, and GameTop's installer | No |
| `releases/` | The files for the Vita and the installers, which contain the game | No |
| `livearea/` | Icon and LiveArea pictures made from the game's own menu picture by `scripts/livearea.py`. Without it the installer gets the plain ones in `port/assets/` | No |
| `emu/`, `emu2/` | Two copies of Vita3K for tests | No |
| `tools/` | VitaSDK, Python, libopenmpt, Ghidra and Java for it, innoextract | No |

### Notes

- Work in the emulators, not on the Vita, until a change is tested. Two emulators at once are the most a Mac with 8 GB can take.
- `port/tmp/` holds test results and the snapshots of version 0.1 in race 1 (`snaps/r0` to `r3` with `er.elf`).
- On the owner's computer `tools/venv` and `tools/vitasdk` are links to a copy shared with another project.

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

### Speed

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

The wider view of version 0.3 has more to draw. Race 8 at about the same moments with both views, 12 frames each: the main thread needs 2.1 to 4.0 ms per frame with the view of 0.2 and 2.3 to 5.7 with that of 0.3, 12% more on average. In the emulator a frame has up to 22% more triangles. The most vertex memory a frame used was 1.1 MB of 4 MB. On the Vita, version 0.3 then ran at 60 fps through a race ([results](#test-results)).

The loading of a race in the estimate, version 0.3: frames of 138 and 280 ms (the track), then frames of 4 to 40 ms, about 0.6 s in all. The first frame of the race takes 684 ms in the estimate, of which 672 ms are 35 pictures that the main thread makes itself there, because the estimate has no other threads.

Snapshots of version 0.1 in race 1 are kept in `port/tmp/snaps/` (`r0` to `r3`, with `er.elf`). `replay.py --display 1.2 --long 5` lists the longest frames and why they are long, `--cache` adds the processor's caches.

### The log

Every five seconds, with `timing_log=on`:

| Line | Meaning |
|---|---|
| `opengl: <fps>, ... <ms> between frames (at most <ms>, <n> too long)` | Main thread: time per frame without the wait for the display. "Too long" counts frames over 16.6 ms |
| `pictures: <n> made in <ms> of the threads, waited <n> times, <ms>` | Pictures made, and how long the main thread waited for them |
| `bass: <ms> per block of 10.7 ms, most <ms>` | The mixer of the sound. "Most" over 10.7 ms means the sound stopped for a moment |
| `perf: ...` | The GPU and the threads, from the platform layer |

Once: `loading: menu|race after <ms>` from the last frame of a menu or race to the first of the next, `pak: all of it in memory after <ms>`, `bass: music of 828 KB ... loaded in <ms>`.

## The game and its files

Extreme Racers is a racing game for Windows from GameTop, of 2008. GameTop gave it away on its website. On 21 Dec 2026 its pages for the game answered 404 and the user found it no longer offered; GameTop's page on itch.io does not have it either. It has five tracks, five cars and a championship of ten races; tracks and cars open up as races are won. A race has three laps against five rivals.

### Files

The installer is `extreme_racers.exe`, an Inno Setup 5.5.7 installer, SHA-256 `31f4f1565d4c21dd30fac82d5ad2ca62d4ec282a5b720b749ea0819b3b97b089`. innoextract 1.9 unpacks it into `original/raw/app/`; since version 0.7 the port unpacks the files it needs on the Vita itself ([Files and loading](#files-and-loading)). No trial, serial number or licence check was found in it.

| File | Job | Needed on the Vita |
|---|---|---|
| `game.exe` | Engine: files, console, network, sound, input | Yes |
| `rendererx86.dll` | OpenGL 1.2 renderer, export `GetRenderAPI` | Yes |
| `game/gamex86.dll` | Rules, cars, rivals (server) | Yes |
| `game/cgamex86.dll` | Race display, camera, pause (client) | Yes |
| `game/uix86.dll` | Menus | Yes |
| `game/game.pak` | Everything else, a ZIP file of 43 MB, SHA-256 `c2f09431bb846542fd1ed5e00b07095c5800797e5d0bb150320d8e5f2a44580a` | Yes |
| `game/autoexec.cfg` | Settings and key bindings. The game writes the progress of the championship into it | Yes |
| `game/engine_sounds/engine.wav` | The engine sound, read from the folder | Yes |
| `bass.dll`, `bass_fx.dll` | Sound library | No, replaced by the port |
| `desktop.exe`, `*.ico`, `*.url` | GameTop's own program and links | No |

`scripts/prepare.py` copies the needed files unchanged into `releases/ExtremeRacers/` and adds one picture: the hint "Press SPACE to use nitro boost" with the circle button in place of the word SPACE. The game takes a file in the folder before the one in `game.pak`. Since version 0.7 the port makes the same picture itself when it is missing.

What `game.pak` holds, by type:

| Type | Files | Packed | Unpacked |
|---|---|---|---|
| TGA pictures | 267 | 26.3 MB | 65.7 MB |
| MDL models | 1,578 | 9.3 MB | 23.7 MB |
| BSP tracks | 5 | 2.9 MB | 5.7 MB |
| JPEG pictures | 34 | 1.3 MB | 1.5 MB |
| MO3 music | 2 | 1.1 MB | 1.4 MB |
| WAV and OGG sounds | 28 | 1.4 MB | 1.5 MB |

In all tests only `music/music0.mo3` was played. It holds the music of the menus, from part 62, and of the races, from part 0, 33 or 106 as the track says.

### The engine

The engine is the Cipher Game Engine, build 2865 of 8 Feb 2008, by Rik Heywood and RH Systems Ltd. It was sold by Synaptic Soup as a [licensed engine](https://gamedeveloper.com/game-platforms/synaptic-soup-releases-new-version-of-cipher-engine). It is laid out like Quake 3: an engine, a renderer, a server part with the rules, a client part with the display, and the menus, each in its own file. The engine talks to itself over UDP, even with one player. No public source code was found.

All four DLL files are linked for the same address, 0x10000000. The port moves them to addresses of their own, as the Windows loader does:

| File | Address in the port | Functions |
|---|---|---|
| `game.exe` | 0x400000 | 896 |
| `rendererx86.dll` | 0x560000 | 864 |
| `game/gamex86.dll` | 0x630000 | 252 |
| `game/cgamex86.dll` | 0x660000 | 317 |
| `game/uix86.dll` | 0x690000 | 296 |

All files are Visual C++ 6 programs and are not packed.

### How it was analysed

REA for the imports, exports and a first look; Ghidra 12.2 to decompile all functions into `analysis/decomp/` (`scripts/decompile.sh`); capstone for single functions (`scripts/x86dis.py`). The decompiled code is not in git.

## Rights

The copyright notice of the installer names GameTop Pte. Ltd. That the game was free, or that GameTop no longer offers it, does not allow others to give it away or to publish works made from it, and the terms on GameTop's website give no such right. The owner of the engine may have rights in it as well. Nobody at GameTop has been contacted (support@gametop.com).

So this repository holds only the port's own code. The releases on GitHub hold an installer built without the game's files and with the port's own pictures (`build.py --game-files '' --plain-art`). It contains the game's code, translated, and is published without GameTop's permission. Not in git, and not to be given to anyone:

- the game's files (`original/`, `releases/ExtremeRacers/`);
- the translated game code (`port/generated/`) and what the translator found in the game (`port/analysis_*.json`);
- the decompiled code and the strings of the game (`analysis/`);
- an installer built with the game's files, the default of `build.py` since version 0.5;
- pictures made from the game's artwork (`livearea/`).

An installer with the game's files would need GameTop's permission.

The four pictures in `docs/images/`, taken in the emulator, show the game's artwork. They are public by the user's decision of 22 Dec 2026.

## PSVitaAlive store

`psvitaalive/` holds an entry for the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store. It has not been sent. The store passes new releases of a listed port on by itself when the tag is a plain higher version number such as `v0.7` and the release has exactly one `.vpk` file, so a release is published only after it was played on a Vita.

## Builds

| Version | Date | SHA-256 of the installer |
|---|---|---|
| 0.1 | 20 Dec 2026 | `55b2172c4f15a6b12a1e69987d7c96fbd2caf7349d0620c7e93a533f347a510a` |
| 0.2 | 20 Dec 2026 | `373fc82a4a2332f9df05400d725def44e41885d2558d2f86b4f1ce4d027dbffb` |
| 0.3 | 21 Dec 2026 | `988eefd5c6e64744bce9410ca90aa61989847c17876da218607c5637700d10b1` |
| 0.4 | 21 Dec 2026 | `b3a58cd2081f4cad3c7363cd9cf75443c62a65ab4b020c9d907e445af7086c8d` |
| 0.5 | 21 Dec 2026 | `ad694df9a661f44f63eae4f96335580c76aeddff61128a48228f9a6e65996a79`, 45.6 MB with the game's files |
| 0.6 | 21 Dec 2026 | `9937be95f8ef6445531c6c35f37afbc97a7f87dbb66ccb8b465998d38d25d41e` |
| 0.6, release on GitHub | 21 Dec 2026 | `8b00fb8e72974f5bcc4d18a006b52753ebdd632d8d28d90aa155adcba8dbf7f9`, without the game's files, plain pictures, the same `eboot.bin` |
| 0.7 | 22 Dec 2026 | `fac4299fba8371f4de2aae75f3d0bcd6ee0e68e7bf5c05c581b215314c66241d`, without the game's files, plain pictures. Played on a Vita on 22 Dec 2026, release `v0.7` on GitHub since 28 Dec 2026 |

Only installers without the game's files are published. `scripts/to_vita.sh vpk` sends an installer to `ux0:/downloads/` over the FTP server of VitaShell and compares the copy read back; it is installed by hand in VitaShell.

## Credits

- The recompiler and the Windows runtime come from [UG1VITA](https://github.com/NDRWhun/UG1VITA) by NDRWhun (MIT, [licence](port/LICENSE.ug1vita)).
- The recompiler reads Windows programs with pefile ([licence](port/recompiler/disasm/LICENSE.pefile)).
- JPEG files are read with [libjpeg-turbo](https://github.com/libjpeg-turbo/libjpeg-turbo) ([licence](port/src/third_party/jpeg/LICENSE.md)). This software is based in part on the work of the Independent JPEG Group.
- The game's archive is unpacked with [libdeflate](https://github.com/ebiggers/libdeflate) 1.24 (MIT, [licence](port/src/third_party/libdeflate/COPYING)).
- GameTop's installer is unpacked with the LZMA decoder of the [LZMA SDK](https://www.7-zip.org/sdk.html) by Igor Pavlov, from [7-Zip](https://github.com/ip7z/7zip) 26.06 (public domain). How Inno Setup stores its files, and its filter for x86 calls, were learnt from [innoextract](https://constexpr.org/innoextract/) by Daniel Scharrer (zlib licence).
- Music is played with [libopenmpt](https://lib.openmpt.org) 0.8.11 (BSD).
- OGG sounds are decoded with stb_vorbis (public domain).
- The font of messages on the screen is Aileron (CC0).
- Built with [VitaSDK](https://vitasdk.org), tested with [Vita3K](https://vita3k.org), analysed with [Ghidra](https://ghidra-sre.org) and capstone.
