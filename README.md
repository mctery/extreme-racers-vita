# Extreme Racers on PS Vita

An unofficial port of Extreme Racers to the PS Vita. Extreme Racers is a racing game for Windows from 2008 that GameTop gave away for free: five tracks, five cars and a championship of ten races, each race three laps against five rivals. The game's own code is translated to C++ ahead of time and runs natively on the Vita; nothing is emulated. The picture fills the display at 960x544 without being stretched. The port is not made or endorsed by GameTop and holds none of the game's files.

| | |
|---|---|
| ![The championship page](docs/images/menu.jpg) | ![A race on the first track](docs/images/race.jpg) |
| ![A race with the rear-view mirror](docs/images/mirror.jpg) | ![The end of a race](docs/images/finish.jpg) |

## Install

You need a PS Vita with HENkaku or Enso and VitaShell, and your own copy of the game: GameTop's installer `extreme_racers.exe`, SHA-256 `31f4f1565d4c21dd30fac82d5ad2ca62d4ec282a5b720b749ea0819b3b97b089`. GameTop no longer offers it.

1. Install the game on a Windows PC, or unpack the installer with `innoextract extreme_racers.exe` (the game is then in `app/`).
2. Copy the game's folder to the Vita as `ux0:data/ExtremeRacers/`, so that `ux0:data/ExtremeRacers/game.exe` exists.
3. Install `ExtremeRacers.vpk` from the [releases](https://github.com/mctery/extreme-racers-vita/releases) with VitaShell.

The settings and the progress are kept in `ux0:data/ExtremeRacers/`. The game's hint for the nitro says SPACE: on the Vita it is Circle. [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker) is optional: with it the port also uses the fourth core. To build the port yourself, see [Commands, settings and tools](docs/5-commands.md).

## Test results

Measured on a PS Vita:

| | Version 0.1 | Version 0.4 | Version 0.6 |
|---|---|---|---|
| Frame rate in a race | 18 to 55 fps | 60 fps | 59 to 60 fps, with the rear-view mirror as well |
| Start until the main menu | 15 to 20 s | 5.2 s | 4.6 to 5.3 s |
| Loading a race | about 30 s | 2.1 s | 1.8 to 2.1 s |

Version 0.6 was played on a Vita in three races without errors, and the picture in the rear-view mirror stays in its frame. More in [Results on the Vita](docs/4-on-the-vita.md).
