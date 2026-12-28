# How the port works

The game's five program files are translated function by function from x86 to C++ (`port/generate_er.py`, with the recompiler of UG1VITA in `port/recompiler/`). That gives 2,625 functions in `port/generated/`, compiled for the Vita's ARM processor. The translated code runs on a runtime that answers the game's Windows calls (`port/src/lib/`, from UG1VITA, with additions) and on a layer for the Vita's hardware (`port/src/platform/`: GPU, threads, cores, log, settings). What is particular to this game is in `port/src/port/`.

The source has no comments: these documents explain it.

56 of the game's functions also have a native version, written in C++ for speed or to change what they do. They are listed under `NATIVE` in `generate_er.py`. The translated versions stay in the program: `translated=on` in `er.cfg` uses them, to compare.

## What differs from the original

- The Vita's buttons and the touch screen replace keyboard and mouse ([controls](#controls)). There is no mouse pointer; the stick and the D-pad go from button to button.
- The menus have no Quit button: it did nothing on the Vita. The options page has no graphics settings: resolution 960x544, 32 bits, shadows, textures at full size, filtering and car reflections are fixed.
- Nothing is stretched on the 16:9 display. The menus stay 4:3 in the middle, and their backgrounds go on to the ends of the display, darker towards the ends. The instruments of a race keep their proportions and stay at their side. The race shows as much in height as the original at 4:3 (60 degrees) and more at the sides (91 degrees instead of 80).
- The logo of GameTop stays for 2 seconds instead of 5, and any button skips it.
- The hint for the nitro shows the Circle button in place of the word SPACE. The port makes that picture itself from the game's own (see [Files and loading](#files-and-loading)).
- The game saves only when it is left with Quit. The port saves before and after each race and after the options page.
- Fog is left out. The game uses it only on cars, from 0 to 800 metres, where it does not show.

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

## Source files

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

## The display

The menus (`uix86.dll`) scale themselves to the height of the display, in the middle, and paint the rest black (0x693f1f). The race display (`cgamex86.dll`) scaled across by width/640 and down by height/480. `screen.cpp` gives both the same scale and places each instrument by the function that draws it: place, map and position at the left; time, lap, speed and nitro at the right, 6 pixels from the edge.

The backgrounds of the menus are JPEG pictures of 1024x1024 with a frame of one dark pixel. Beside the menus they go on with their outermost column inside that frame, in 12 steps from full light to 30%.

The Vita's GPU does not end a view at the edges of its viewport: a triangle that reaches beyond them is drawn beyond them, up to the edges of the display. The emulator cuts at the viewport. On the Vita the window backwards therefore showed more than its frame, up to version 0.5. Since version 0.6, when that view clears its depth, `opengl.cpp` sets the depth around its box to 0, the nearest, so that nothing of the view that tests the depth is drawn there; draws of the view that do not test the depth test it after all, at depth 0, and pass only inside the box. The race code reports the box of that view (`screen.cpp`, 0x667166); the menus are left as they were. The region clip of the GPU would not do: it works in tiles of 32x32 pixels.

The game makes the angle of view in height the angle across times height/width (0x6658da). That is right only for small angles: at 960x544 everything was 14% too high, and even at 4:3 on Windows it was 9%. The port works it out with the tangents. The window backwards (an option) gets its own proportions.

`autoexec.cfg` may hold other graphics settings, from the options of version 0.2 or before. They are set to the best after it has run (0x40765b), before the renderer starts.

## Pictures

The renderer asks for each picture of a texture by name (0x5750e6). The port finds it in `game.pak` and hands it to three threads on the other cores (`pictures.cpp`), and the game goes on with a picture of one pixel in its place. A thread unpacks the file, reads the TGA or JPEG, makes the smaller copies, compresses them (BC1, or BC2 with alpha) and, since version 0.4, also writes them into GPU memory. Without compression the textures do not fit in GPU memory. Pictures of the menus and the display have no smaller copies and stay uncompressed.

The main thread takes finished pictures at each frame and each new picture. Who draws with a picture that is not ready waits for it, or makes it himself if no thread has begun it. At the end of loading a race, that wait is the last part of the loading page (see [Results on the Vita](4-on-the-vita.md#loading-a-race)).

The CPU writes to GPU memory in a scattered order: each level is stored in Morton order. Up to version 0.3 the main thread did that for every picture. Since version 0.4 the threads do it, and blocks are written in squares of 4x4, so that 128 or 256 bytes follow each other instead of 8 or 16. The bytes are the same as before; a check of all sizes and levels from 4x4 to 1024x1024 compared them.

The reflection map `env01_*` is a cube map; its sides are read at once (0x577d10, 0x576a60). The alpha channel of its pictures holds the strength of the reflection, about 18% on average. Ignoring it makes the cars beige.

## Sound

`bass.cpp` replaces BASS 2.3 and BASS_FX as far as `game.exe` uses them: samples with one channel each, the engine sound as a looped stream whose speed changes, and the tracker music (MO3, played by libopenmpt). A thread on core 2 mixes everything to 48 kHz stereo in blocks of 10.7 ms.

A second thread decodes sounds and music: the calls that load them only read the header, and what is started before it is ready begins once it is. Loading the music takes 3 seconds on the Vita, so it is kept when the game frees it: the game loads the same piece for the menus and for each race.

The game moves the music to another part when a menu or a race begins (`BASS_ChannelSetPosition`). libopenmpt then plays the piece from its start to there without sound, which takes 57 to 100 ms on the Vita. Up to version 0.3 the mixer did that while it held the lock of the sound, so the sound stopped for up to 0.1 seconds, and the main thread waited for the lock at its next sound call: a frame of 0.1 seconds when the music of a race began, a few seconds after the race appeared. Since version 0.4 the second thread moves the music, and the mixer leaves the music out until it is there.

## Files and loading

- Since version 0.5 the installer holds the game's files in `app0:ExtremeRacers/`, so one VPK is enough. `ux0:data/ExtremeRacers/` comes first: a file there is used instead of the installer's, and everything the game and the port write goes there (settings and progress in `game/autoexec.cfg`, `registry.txt`, `er.log`). `file.cpp` lists both folders as one and makes the folders that a written file needs. A Vita that still has the game in `ux0:data/ExtremeRacers/` from an older version goes on using those files.
- Since version 0.7 the port unpacks the game itself, with a progress bar, when its installer holds no game files, `ux0:data/ExtremeRacers/extreme_racers.exe` is there and one of the eight files it needs is missing (`installer.cpp`). It knows only GameTop's installer: Inno Setup 5.5.7, 41,751,216 bytes. Each file is its own LZMA stream at a fixed place in it; `scripts/inno_map.py` lists the places from the installer's own table. The five program files were stored with Inno Setup's filter for x86 calls, which the port undoes. Each file is written as `.part`, checked against its SHA-256 and only then renamed, so an unpacking that was broken off goes on at the next start. A `game/autoexec.cfg` that is there already is kept: it holds the progress. On the Vita it uses an LZMA dictionary of 8 MB.
- The port also makes the hint for the nitro, `game/textures/lang_independent_gui/nitrohelp_txt.tga`, when it is in neither folder: it takes the picture from `game.pak`, clears the word SPACE and draws the Circle button there (`nitro_ring.h`, from `scripts/nitro_ring.py`). The result has the same bytes as the picture of `scripts/prepare.py`.
- The display shows the progress bar until the game's first frame replaces it; only then does a thread free its memory. Freed at once, it crashed the emulator, which went on showing the freed memory.
- `game.pak` is read into memory in the background from the start on, 43 MB. What the game asks for comes first. `preload=off` reads it from the card each time instead.
- While a race is loaded the engine asks for about 690 files that do not exist. Each question cost 3 to 9 ms on the memory card. `file.cpp` answers them from the list of the folder.
- The engine reads `autoexec.cfg` through `MultiByteToWideChar` with a buffer one character too short and relies on Windows filling it anyway. Before `kernel32.cpp` did the same, no key was bound and the car did not move.

## Things worth knowing

- Input goes straight to three engine functions: 0x407b16 (key), 0x407b29 (mouse), 0x407b3c (axis). The renderer's own path without DirectInput is broken for arrow keys.
- The pointer still exists for the game: the chosen button is the one under it. The port moves it and leaves out its picture.
- The game itself hides the arrows of the language on the options page (they are at x = 8000) and does not draw those of the camera mode.
- Shadows are only drawn within 40 metres.
- The engine calls `Sleep(0)` once per frame. The shortest wait of the Vita takes 0.4 ms, so the port does not wait there.
- The server of the engine reports "Server time glitch" when it was not called for more than 0.5 seconds, and then catches up. That happens after each loading, before the countdown of a race begins, and does no harm.
- With `translated=on`, races with many cars in view run out of vertex memory and parts of the picture are missing. With the native functions this does not happen.

## How the code became faster

Version 0.1 drew a race at 18 to 55 fps on the Vita. For version 0.2 the functions that took most of a frame were written natively: the collisions of boxes with the track (`fastphysics.cpp`), what can be seen and the particles (`fastrender.cpp`), and the drawing of surfaces with all passes of a material at once (`surfaces.cpp`). Lit vertices and shadows are worked out by two more threads. Version 0.3 ran at 60 fps through a whole race on the Vita, with 6 to 9 ms of the main thread per frame. See [Tests and speed](3-testing.md#speed) for how this was measured before there was a Vita at hand.
