# Results on the Vita

The figures come from `er.log` on the Vita, with `timing_log=on` in `er.cfg`. `scripts/to_vita.sh log` gets it, and the logs are kept in `analysis/vita_logs/`.

## Version 0.7

Made on 22 Dec 2026: the port unpacks the game from GameTop's installer (see [Files and loading](2-port.md#files-and-loading)). Before it was sent, the data folder and the `eboot.bin` of 0.6 were copied to `vita/backup/extremeracers_2026-12-22_before_0.7/` of the top folder. `scripts/to_vita.sh exe` and `vpk` sent the installer and the VPK, both the same on the Vita by SHA-256. The data folder then held no game files, only the log, `registry.txt` and the progress in `game/`. The user installed first the release VPK with plain pictures, then the same `eboot.bin` with the pictures of `livearea/` for their own Vita (`releases/ExtremeRacers_0.7_own.vpk`, not published), and played (`er_2026-12-22_2126.log`).

| | Version 0.7 |
|---|---|
| Unpacking | 7 of 8 files in 31.9 s; `game/autoexec.cfg` was there and kept. The hint for the nitro made. All files with the right sizes, no `.part` left |
| Start until the main menu | 37.1 s with the unpacking, so about 5 s without it |
| The progress | Kept: after the races `autoexec.cfg` differs from the copy before only in the last chosen race, car and colour |
| Progress picture | Freed after the game's first frame, as in the emulator |
| `game.pak` in memory after | 3.8 s |
| Loading a race | 1.20 s, 1.35 s and 0.77 s |
| Errors | None |

`timing_log` was off, so the log has no frame rates.

The user then played the whole championship with 0.7, from 22 to 26 Dec 2026, and reported on 28 Dec that the game was finished. The saved settings open the tenth race and the fifth car (`ui_last_open_mission "9"`, `ui_last_open_car "4"`), and the window backwards is on. Both logs begin anew at each start, so only the last session is left (`er_2026-12-28_2128.log`, and the game's own log `logfile_2026-12-28_2128.txt`, kept out of git): races 8, 9 and 10 of the championship on `trace03`, `trace06` and `trace02`.

| | Last session with 0.7 |
|---|---|
| Start until the main menu | 5.1 s, without unpacking again |
| `game.pak` in memory after | 3.4 s |
| Loading a race | 1.30 s and 0.70 s, 1.14 s and 0.66 s, 1.25 s and 0.50 s |
| Errors | None in `er.log`. The game's own log has only the warnings that it also writes in the emulator: missing fonts and models, `Invalid sound id`, and `snd_bass_StopSound` in each frame of the pause menu |
| The hint for the nitro | The copy on the Vita has the SHA-256 of `scripts/prepare.py`'s picture. The game shows it only while `is_need_show_nitro_help` is 1, and on this Vita it has been 0 since the first race on 20 Dec, so the hint did not appear in 0.7 |

## Version 0.6

Made on 21 Dec 2026: the window backwards ends at its frame (see [The display](2-port.md#the-display)). Otherwise the same as 0.5. `scripts/to_vita.sh vpk` sent it the same day, and the copy on the Vita has the same SHA-256; it was installed later that day. At the user's request `ux0:/data/ExtremeRacers/` was deleted before, so 0.6 is the first version on the Vita that reads the game only from its installer, and the progress started anew.

The user played it on 21 Dec 2026 (`analysis/vita_logs/er_2026-12-21_1454.log`, with `autoexec_2026-12-21_1454.cfg`). The `eboot.bin` read back from `ux0:/app/ERACERS01/` has the SHA-256 of 0.6, the same as in the release.

| | Version 0.6 | Version 0.5 |
|---|---|---|
| Game files | From the installer: `bass: stream app0:ExtremeRacers/game/engine_sounds/engine.wav`. The game wrote `game/autoexec.cfg` and `game/logfile.txt` into the new data folder | From the data folder |
| Start until the main menu | 5.3 s | |
| `game.pak` in memory after | 3.5 s | 4.0 s |
| Loading a race | 1.10 s and 0.74 s, then 1.10 s and 0.71 s | 1.4 s and 0.78 s, on another track |
| In a race | 59.9 to 60 fps in every window of driving after the first, which holds the loading, and no frame too long. In the pause menu 4 single frames of 17 to 32 ms, and once 0.48 s on the game's thread while the picture went on | 59.5 to 60 fps after the first window |
| Errors | None. The game's own log has the warnings of 0.5, and one more: `textures/worlds/gravel` is missing, as it is from `game.pak` | None |

Both races were on the first track of the championship (`trace05`). Each was left after 45 to 50 seconds of driving, by way of a screen of 50 draws without sound effects, the pause menu, in which the game stayed 3 and 6 minutes at 60 fps. There the game writes `snd_bass_StopSound` into its own log in each frame, 1.6 MB in all; it does so without the port too.

The window backwards was off in both races. In their first 45 seconds the Vita drew about 250 times per frame, as the emulator does on that track without it (240); with it the emulator draws about 410 times. The saved settings had it on afterwards (`game_backview "1"`), so the user switched it on during or after the second race.

A second run the same day (`er_2026-12-21_1505.log`) was one whole race on the second track of the championship (`trace01`) with the window backwards, and the user saw its picture stay in its frame. The Vita drew about 520 times per frame, as 0.5 did on that track with the window backwards (530), and ran at 59.0 to 60 fps while driving with no frame too long; 0.5 had 5 there, up to 38 ms. The start until the main menu took 4.6 s, `game.pak` was in memory after 3.4 s, and the race loaded in 1.33 s and 0.76 s. There were no errors, and no warning that the earlier runs did not have.

## Version 0.5

Made on 21 Dec 2026: the installer contains the game's files, so the game needs only the one VPK (see [Files and loading](2-port.md#files-and-loading)). Otherwise the same as 0.4. The user installed and played it the same day. Log: `er_2026-12-21_1341.log`. The old game files were still in `ux0:data/ExtremeRacers/` and were used, as intended: `game files: in the installer and the data folder`, `bass: stream ux0:data/...`, the archive in memory after 3978 ms. The race ran at 59.5 to 60 fps in every 5 seconds after the first, which had 56.8, loading a race took 1.4 seconds and a first frame of 0.78 seconds, as with 0.4, and no block of the mixer was late. The user reported that the window backwards showed more than its frame. In its log, `game files: in the installer and the data folder` and `bass: stream <path>` tell where the files came from, and `pak: all of it in memory after <ms>` how long reading the archive took (0.4: 3714 ms).

## Version 0.4

Made and sent on 21 Dec 2026. The user played one race the same day, about 105 seconds, and found it smooth and good to play. Log: `er_2026-12-21_0852.log`.

| | Version 0.3 | Version 0.4 |
|---|---|---|
| Frame rate in the race | 59.8 to 60.1 fps in every 5 seconds | The same |
| Main thread per frame | 6.4 to 8.8 ms on average over 5 seconds, at most 14.0 | 7.1 to 9.6 ms on average, at most 14.0. One frame of 26 ms when the race ended |
| The 5 seconds after loading, in which the music of the race begins | 56.1 fps, longest frame 110 ms | 60.0 fps, longest frame 18.7 ms |
| Longest block of the sound mixer | 100.5 ms | 1.8 ms |
| Start until the main menu | 5.3 seconds | 5.2 seconds |
| Loading a race | 1.4 seconds, then a first frame of 0.68 seconds behind the loading page | 1.36 seconds, then a first frame of 0.71 seconds behind the loading page |
| Back to the menu | Longest frame 0.60 seconds | Longest frame 0.52 seconds |

The hitch and the gap in the sound when the music of the race begins are gone: `bass: music moved to part 33 in 72 ms`, and no frame of that time is long. The music moved in 23 to 93 ms each time, on the second thread, and the main thread never waited for the lock of the sound.

Loading a race takes as long as before, about 2.1 seconds in all:

| In the log | Explanation |
|---|---|
| `loading: race after 1355 ms, 46 pictures not ready` | The loading page until the first frame of the race. 46 pictures were still being made |
| `frame 647: 523 ms`, nothing waited for | The game's own loading work, behind the loading page |
| `frame 666: 710 ms, of it pictures waited for 2 times 682 ms, 13 pictures to the GPU 0 ms` | The first frame of the race, still behind the loading page. It wrote nothing into GPU memory, but waited longer for pictures |
| `pictures: 141 made in 5818 ms of the threads, waited 3 times, 811 ms` | 41 ms per picture (version 0.3: 37), because the threads now also write the pictures into GPU memory. Three threads need about 1.9 seconds for the pictures of a race, nearly the whole loading |

The time that the main thread no longer spends on writing pictures, it now spends waiting for them: the threads that make the pictures are the slowest part. Loading would be shorter only with faster pictures, for example made on the computer beforehand, or kept in GPU memory between loads. The game's own work during loading, an estimated 1.1 seconds from the long frames that waited for nothing, would remain.

Lines added in version 0.4, besides those of [The log](#the-log):

- `bass: music moved to part <n> in <ms>`: how long moving the music took. Up to version 0.3 the sound stopped that long.
- `bass: a block took <ms>`: written for each block of the mixer over 20 ms, with what it waited for. There should be none.
- `frame <n>: <ms>, of it ...`: written for each frame of the main thread over 50 ms: how long it waited for pictures, how long it put pictures into GPU memory, how long it waited for the lock of the sound, and how many pictures were not ready.
- `loading: race after <ms>, <n> pictures not ready`: how many pictures the threads still had to make when the race was first drawn. It is also written when one frame takes over 0.5 seconds.

## Version 0.3

The user played one race of the championship on 21 Dec 2026, about 140 seconds with the window backwards on, and found it very smooth. Log: `er_2026-12-21_0542.log`.

| | Version 0.3 |
|---|---|
| Frame rate in the race | 59.8 to 60.1 fps in every 5 seconds. No frame over 16.6 ms after the first 10 seconds |
| Main thread per frame | 6.4 to 8.8 ms on average over 5 seconds, at most 14.0 |
| Start until the main menu | 5.3 seconds, of which the logo stays 2 |
| Loading a race | 1.4 seconds until the race is first drawn, which takes 0.7 seconds more |
| Back to the menu | 0.6 seconds, in one frame |

### Loading a race

What the log shows for the five seconds with the loading of the race, and what was found out from it on 21 Dec 2026:

| In the log | Explanation |
|---|---|
| `loading: race after 1400 ms` | The loading page, until the first frame of the race begins |
| Longest frame 684 ms | The first frame of the race, still behind the loading page. It waited for pictures that the threads had not made yet (228 ms, see the next line). The rest was most likely putting the pictures that were ready into GPU memory: the estimate of the game's own work in that frame is only 15 ms |
| `pictures: 130 made in 4863 ms of the threads, waited 11 times, 228 ms` | 37 ms per picture with three threads at once. The main thread waited for 11 pictures, 228 ms in all |
| `textures 866 uploads 21.7 MB` | The levels written into GPU memory. In version 0.3 the main thread did that, scattered, and it was not timed |
| `bass: ... most 100.53` and a frame of 99 ms a few seconds later | Moving the music to the part of the race when its music began. The mixer did it while it held the lock of the sound; the sound stopped and the main thread waited for the lock |

The same was seen when the menu music began at the start (a block of 57 ms and a frame of 57.5 ms) and on the way back to the menu (65 ms).

In the emulator, with `picture_delay=40` to make pictures as slow as on the Vita, the first frame of the race waits the same way, and the main thread spends almost nothing on putting pictures into GPU memory any more.

Version 0.4 therefore: moves the music on the second thread of the sound, without the lock; lets the threads that make the pictures also write them into GPU memory, in long runs; and logs each long frame with its parts. The loading page will still stay as long as the threads need for the pictures of the race. Its log will show how long that is.

## Version 0.2

On 21 Dec 2026 `scripts/to_vita.sh vpk` sent version 0.2. The user installed it, but had not played it when version 0.3 replaced it the same day.

What the user reported about version 0.1, and what 0.2 does:

| Report | Version 0.2 |
|---|---|
| Remove the mouse pointer | It is no longer drawn, neither in the menus nor in the pause. The stick and the D-pad go from button to button |
| Loading takes very long | The whole archive is kept in memory, other cores read the pictures, questions about files that do not exist no longer reach the memory card, and the music is loaded only once |
| Frame rate, a lot of stutter | The functions that took most of a frame are written natively |
| Quit does nothing and can go | Removed from the main menu |
| Touch works | Not changed |

## Version 0.1

The user played it on 20 Dec 2026. Log: `er_2026-12-20_first.log`. Touch worked, but loading was slow and races stuttered: 18 to 55 fps, 18 to 56 ms per frame on the main thread and 4 to 8 ms on the GPU. The start took 15 to 20 seconds and loading a race about 30.

## The log

Every five seconds, with `timing_log=on`:

| Line | Meaning |
|---|---|
| `opengl: <fps>, ... <ms> between frames (at most <ms>, <n> too long)` | Main thread: time per frame without the wait for the display. "Too long" counts frames over 16.6 ms |
| `pictures: <n> made in <ms> of the threads, waited <n> times, <ms>` | Pictures made, and how long the main thread waited for them |
| `bass: <ms> per block of 10.7 ms, most <ms>` | The mixer of the sound. "Most" over 10.7 ms means the sound stopped for a moment |
| `perf: ...` | The GPU and the threads, from the platform layer |

Once: `loading: menu|race after <ms>` from the last frame of a menu or race to the first of the next, `pak: all of it in memory after <ms>`, `bass: music of 828 KB ... loaded in <ms>`.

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
| 0.7 | 22 Dec 2026 | `fac4299fba8371f4de2aae75f3d0bcd6ee0e68e7bf5c05c581b215314c66241d`, without the game's files, plain pictures. Played on a Vita on 22 Dec 2026 |

`releases/ExtremeRacers.vpk` is the newest, `releases/old/` holds the others. Only the installer of the release, without the game's files, is published (see [Rights](1-game.md#rights)). None of the versions reads new settings from `er.cfg`, so the data folder on the Vita stays as it is when a new version is installed. The settings and the progress are in `ux0:data/ExtremeRacers/game/autoexec.cfg`.

## Sending files

`scripts/to_vita.sh vpk` sends the installer to `ux0:/downloads/` over the FTP server of VitaShell and compares the copy read back. It has to be installed by hand in VitaShell. Since version 0.5 the installer holds the game's files. `data` sends `releases/ExtremeRacers/`, which only an installer built without them (`build.py --game-files ''`) needs, and refuses when the folder is there already, because the progress is saved in it. `log` gets the log and the saved settings. Before anything on the Vita is replaced, copy it to the computer, and compare hashes after writing.
