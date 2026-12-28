# The game, its files and its rights

## The game

Extreme Racers is a racing game for Windows from GameTop, of 2008. GameTop gave it away on its website. On 21 Dec 2026 its pages for the game answered 404 and the user found it no longer offered; GameTop's page on itch.io does not have it either. It has five tracks, five cars and a championship of ten races; tracks and cars open up as races are won. A race has three laps against five rivals.

## Files

The installer is `extreme_racers.exe`, an Inno Setup 5.5.7 installer, SHA-256 `31f4f1565d4c21dd30fac82d5ad2ca62d4ec282a5b720b749ea0819b3b97b089`. innoextract 1.9 unpacks it into `original/raw/app/`; since version 0.7 the port unpacks the files it needs on the Vita itself ([Files and loading](2-port.md#files-and-loading)). No trial, serial number or licence check was found in it.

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

## The engine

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

## How it was analysed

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

An entry for the [PSVitaAlive](https://github.com/VegettoSan/PSVitaAlive) store is ready in `psvitaalive/`, made at the user's request on 21 Dec 2026 in the format of the store's [App JSON Generator](https://vegettosan.github.io/PSVitaAlive/tools/app-generator/index.html). It has not been sent.

- It links only to the installer of the release `v0.7` and to this repository. On 28 Dec 2026 that release was not published yet, at the user's word, so the link does not work until it is; the steps in the requirements are those of 0.7. The icon is the port's own (`port/assets/icon0.png`); the four pictures of the game are those in `docs/images/`. The long description is three sentences about the game only; the short description and the requirements follow the README.
- The installer contains the game's code, translated, without GameTop's permission. The store accepts only files that the sender may share, so it may refuse or remove the entry, and GameTop may ask for it to be removed.
- On 21 Dec 2026 the store's catalog had neither the ID `extreme-racers` nor the Title ID `ERACERS01`. The author `mctery` is there already, and `ports` with `racing` are official categories.
- The store looks for new releases of this repository by itself and passes them on to everyone who has the port, when the tag is a plain higher version number such as `v0.7` and the release has exactly one `.vpk` file. So publish a release only after it was played on a Vita. The store then copies the installer to archive.org and points its link there.
- On 21 Dec 2026 the user asked for an installer with the game's files in the store, so that the game plays at once. That was declined: it gives the whole game away, and the store copies each installer to archive.org. It would need GameTop's permission.
- To send it, put `psvitaalive/apps/extreme-racers.json` into `apps/` of the fork `mctery/PSVitaAlive` and open a pull request against `main` that says openly that GameTop has not given permission. The icon works only while this repository is public.
