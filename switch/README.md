# GunRun for Nintendo Switch

Metal Slug, 2, 2 Turbo, X, 3, 4 and 5 on the Switch, from your own ROM sets. Metal Slug 6 (Atomiswave) and XX
(Xbox 360) run on other hardware and are not part of this port.

- **Game:** `lib/neogecomp`, a Neo Geo board: 68000, Z80, YM2610 and video. The games' 68000 and Z80 programs are
  translated to C++ ahead of time and run as ARM code. What the translator could not reach runs on the interpreters.
- **Picture:** `game_picture.cpp`, drawn with deko3d under the UI. Each frame of the game is shown exactly once.
- **Sound:** `sound_queue.hpp` resamples it to 48 kHz and keeps it in step with the display (`tests/sound_test.cpp`
  checks it on a PC); `audio_audren.cpp` plays it, on a thread of its own.
- **Menus:** `gunrun_screen.cpp`, made with Arisa (`third_party/arisa`).

## Building

You need your own ROM sets, git, and either Docker or devkitPro. Get the code with its submodule (the menus' library):

```bash
git clone --recursive https://github.com/falk/gunrun-nx.git
cd gunrun-nx
```

In a clone made without `--recursive`, run `git submodule update --init`.

### With Docker

```bash
docker/build.sh /path/to/roms        # makes out/gunrun.nro
```

The folder holds the ROM sets as [Installing](#installing) names them. It is only read. The first build makes the Docker
image with the whole toolchain, then:

1. `switch/translate_games.sh` turns the games' programs into C++, for the games it finds.
2. The compiler builds that and the rest into one program, for all of those games.

All seven games take about 20 minutes on 12 processors, and the program is about 145 MB. Later builds only make what
changed. `docker/build.sh` without a folder uses the games translated before.

| Setting | |
|---|---|
| `GUNRUN_OUT=/some/dir` | puts everything there instead of in `out/`. All seven games need about 13 GB there |
| `JOBS=4` | uses four processors instead of all of them. Lower it if memory runs out |

### With devkitPro

With devkitA64 (GCC 16), `libnx`, `deko3d`, `uam` and `switch-zlib`, and for the translation python3, cmake, zlib and a
C++ compiler for your computer:

```bash
switch/translate_games.sh /path/to/roms
switch/build.sh                      # makes out/switch/gunrun.nro
```

`GUNRUN_OUT` works here too, and `GUNRUN_JOBS` sets the number of processors.

### Do not share your build

> [!IMPORTANT]
> The translated code is made from the games, and `gunrun.nro` holds it. Keep both to yourself. Do not commit, upload or
> pass them on.

`docker/build.sh` with no ROMs and an empty output folder makes a program with nothing from the games in it. The games
run in it, but on interpreters. A Switch is then too slow to take the arcade board's slowdown away at 60 fps: choose *As
the arcade* in the options.

## Installing

1. Copy `gunrun.nro` to `/switch/gunrun/gunrun.nro` on the SD card.
2. Put the ROM sets in `/switch/gunrun/roms/`: `neogeo.zip`, and `mslug.zip`, `mslug2.zip`, `mslug2t.zip`,
   `mslugx.zip`, `mslug3.zip`, `mslug4.zip`, `mslug5.zip` as you have them. Metal Slug 2 Turbo needs `mslug2.zip` too.
3. Start hbmenu by holding R while opening a game (not from the Album, which leaves programs too little memory and
   time).

Without any ROMs, a built-in Neo Geo hardware test can be started instead.

## Controls

| Button | In the game |
|---|---|
| D-pad, left stick | Move |
| `Y` | Shoot |
| `X`, `ZR` | Rapid fire while held |
| `B` | Jump |
| `A`, `R` | Grenade |
| `L` | The board's fourth button |
| `+` | Start (a second controller's `+` joins as player 2) |
| `-`, or `ZL` + `ZR` | Pause menu |

`+`, `-`, `L` and `R` together quit. The game also pauses when you come back from the HOME menu or from sleep.

## Options

- **Picture size:** *Widescreen* fills the screen. *4:3* is the shape of the arcade monitor. *Pixel perfect* gives every
  game pixel the same whole number of screen pixels (3x at 720p, 4x at 1080p).
- **Look:** *Sharp* pixels, *Smooth* edges (after xBR), or *CRT* with scanlines.
- **Slowdown in busy scenes:** *As the arcade* keeps the board's own slowdown. *None* (the default)
  runs its 68000 at five times its speed and *Less* at twice. With *None* nearly all of it is gone: Metal Slug 2 and
  2 Turbo still slow down in about 4 of 100 frames of the test below.
- **Free play:** Start begins a game without coins. Off, the pause menu has *Insert coin*.
- **Start at the title screen:** skips the BIOS's start.
- **Home console version:** starts the games as the AES does. Applies the next time a game is started.
- **Volume** and **Show frame rate** do what they say.

The pause menu can also save, load, restart the game and choose another one. Each game has one save. Saves are in
`/switch/gunrun/saves/` on the SD card.

## Testing

`/switch/gunrun/autotest.ini` makes the program play by itself, then log and quit:

```
target=mslug,mslug2    several games in one run
game_frames=3600       measured from frame 900 on, when all of them are past their menus
gameplay=1             run right, shoot, jump and throw grenades
cpu_speed=1            1 to 5
picture_look=0         0 sharp, 1 smooth, 2 CRT
picture_size=0         0 pixel perfect, 1 4:3, 2 widescreen
```

A game passes only with no missed refresh, no dropped picture and no gap in the sound. `[AUTOTEST] result` lines in
`/switch/gunrun/gunrun.log` have the numbers.

Measured on a Switch Lite with the default options (slowdown *None*, widescreen): 2700 frames of shooting in the early
part of each game, not every level. A frame has 16.67 ms:

| Game | fps | Missed | Work per frame, average | 99 of 100 under | Longest |
|---|---|---|---|---|---|
| Metal Slug | 60.00 | 0 | 6.7 ms | 7.3 ms | 7.6 ms |
| Metal Slug 2 | 60.00 | 0 | 7.9 ms | 9.5 ms | 10.4 ms |
| Metal Slug 2 Turbo | 60.00 | 0 | 8.2 ms | 9.8 ms | 10.7 ms |
| Metal Slug X | 60.00 | 0 | 8.8 ms | 9.3 ms | 9.6 ms |
| Metal Slug 3 | 60.00 | 0 | 7.8 ms | 9.2 ms | 10.1 ms |
| Metal Slug 4 | 60.00 | 0 | 7.0 ms | 8.0 ms | 8.3 ms |
| Metal Slug 5 | 60.00 | 0 | 7.6 ms | 8.7 ms | 9.4 ms |

`switch/test_ryubing.sh` runs it in Ryubing on the desktop: `RYUBING_APP` is the emulator's program and
`RYUJINX_CONFIG_DIR` its folder. The emulator shows whether things work, not how fast a Switch is.

### Places the translator cannot find

The translator follows fixed jumps and calls. Where a game computes an address, it needs to be told: `entries/` lists
such places, as seen while the games ran. They are addresses only, nothing from the programs. A place that is missing is
not a fault: the interpreter runs it, only slower.
