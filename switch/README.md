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

### 68000 translation passes

The optional Switch passes apply to all seven games and the BIOS. They group straight-line, fixed-cost
register instructions under one cycle check. The last instruction can cross the budget and still
uses its original interrupt timing. A short budget or entry inside the group uses the individual
instructions. Bus accesses and variable-cost instructions break a group. Hooks, watches, special bus
timing and single-instruction check builds disable these fast paths.

Use `GUNRUN_M68K_OPT=all switch/translate_games.sh /path/to/roms` to enable the passes, or pick a
subset of `regions,flags,locals,dbra` separated by commas. Rebuild after translating. Docker accepts
the same variable when given a ROM folder. Translate again with `GUNRUN_M68K_OPT=none` (the default)
to restore the baseline. Builds that skip translation reuse the last selection.
`flags` skips overwritten condition codes and `locals` keeps repeated register references in C++ locals.
Both require `regions`. The independent `dbra` pass batches taken iterations of a self-targeting countdown.
The existing RAM poll optimization stays enabled in both translations. The translator reports static
counts in `$GUNRUN_OUT/translate/games/<game>/log.txt`.

Run `python3 switch/tests/optimizer_test.py` and `python3 switch/tests/ram_poll_test.py` to compare
synthetic programs with the interpreter on the host.

### Compiler optimizations

Release builds use link-time optimization (LTO) for the engine and Switch front end. The generated game
files and Arisa libraries compile separately. Use `GUNRUN_LTO=OFF switch/build.sh` to disable LTO.

Profile-guided optimization (PGO) is optional. It trains ten engine source files on the console using the
scripted gameplay described under Testing. Use the same checkout, compiler, ROM sets and build directory
for both stages. Training disables LTO and streams GCC counters over nxlink when GunRun exits. It can run
slowly. Measure the build made with `USE` for performance.

1. With devkitPro and the games already translated, run `GUNRUN_PGO=GENERATE switch/build.sh`.
2. Put an `autotest.ini` on the Switch with your games in `target`, `gameplay=1`, `capture=0` and
   `game_frames=1600`. Start the netloader and capture the entire nxlink session, including the lines after
   the test result. With the default build directory, use
   `nxlink -s -a "$SWITCH" -p gunrun/gunrun.nro out/switch/gunrun.nro > training.log 2>&1`.
3. Run `python3 switch/import_pgo.py out/switch training.log`. Substitute your CMake build directory if
   you set `GUNRUN_OUT` or `GUNRUN_BUILD_DIR`.
4. Run `GUNRUN_PGO=USE switch/build.sh`. Train again after changing the engine or compiler.
   A normal `switch/build.sh` returns to the default build without feedback.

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
- **Slowdown in busy scenes** defaults to *As the arcade*, which preserves the original timing.
  *Enhanced* keeps the 68000 at 1× and uses a faster scan of empty slots in 2, 2 Turbo, X, 3, 4 and 5.
  This changes guest timing and can change gameplay. The first Metal Slug uses its original scan.
  *Search (2/Turbo)* separately enables an experimental 1× object search in 2 and 2 Turbo.
  It changes the timing of empty-record searches and leaves the other games unchanged.
  *Less* and *None* run the 68000 at 2× and 5× respectively, without the scan enhancement.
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
cpu_speed=1            1 to 10 for tests only. Normal play defaults to 1
slot_scan=0            1 selects Enhanced at cpu_speed=1
object_search=0        1 selects the 2/Turbo object search at cpu_speed=1
picture_look=0         0 sharp, 1 smooth, 2 CRT
picture_size=0         0 pixel perfect, 1 4:3, 2 widescreen
```

A game passes only with no missed refresh, no dropped picture and no gap in the sound. Read the
`[AUTOTEST] result` lines over nxlink. Debug and Profile builds also write them to `/switch/gunrun/gunrun.log`.
The `board_slow` count estimates how often the emulated 68000 was still busy just before vertical blank.
The estimate can flag a wait loop that changes registers, especially in Metal Slug X. Use the refresh,
picture and audio counters to check whether the Switch kept up.

### Native object search

Regenerate both games with `switch/translate_games.sh` before building. The translator checks
the loop at 098AD4 and the cursor update at 098BA0. At runtime the native path checks the
live cursor, owner address, RAM bounds and remaining cycle budget. It can skip four or two
consecutive 44-byte records when all candidate pointers are null. A non-null candidate
still goes through the original owner, parent and collision checks.

The 68000 budget stays at 202,752 cycles per frame. The replacement models an unrolled
search at 72 cycles of setup and bookkeeping plus 24 per record and two more on final exit.
This changes guest timing. The original loop costs 128 cycles per null record, 90 on an
owner match and two more on exit. The two menu enhancements are independent experiments.
For an isolated A/B test set `slot_scan=0` and vary only `object_search`.

The nxlink `[AUTOTEST] logic` line counts completed task-list traversals at the indirect
call at 002470. After visiting another task, a dispatch to 0015BA marks a pass. The
counter retains a traversal in progress at the warm-up boundary. UPS divides passes
by elapsed display time. A second counter at 001658 records exits from the sync wait
in both games. Long gaps span more than two display frames between exits. Individual
objects may skip work, and scripted play can diverge after a timing change.

### Enhanced slot scans

Re-run `switch/translate_games.sh` with the ROM folder before building. The translator recognizes two
loop layouts from their instructions. Existing generated code has no scan hooks. The menu setting
is saved as `slot_scan` independently of the optional compiler passes in `GUNRUN_M68K_OPT`.

The native routine checks the live flag bytes of eight consecutive 16-byte RAM entries. It can skip
a group only if every slot is empty, the pointers and limit fit the scan, and the whole group fits
before the next scheduled event. Occupied groups, the final partial stretch and short budgets use
the original instructions. There is no persistent index to restore with save states.

At 1× each frame still has 202,752 cycles. Enhanced mode models an unrolled 68000 loop. The bit-7
variant uses eight 20-cycle tests and 40 cycles to advance both pointers, compare and branch.
The bit-0 variant uses eight 24-cycle tests, the same 40-cycle tail and one 16-cycle watchdog write
per group. The original loop wrote the watchdog once per slot. This is a timing estimate for the
replacement algorithm. It does not preserve the exact timing of the cartridge program.

The nxlink `[AUTOTEST] slots` line counts completed scans, skipped empty slots and estimated cycles
saved after warm-up. `resets` reports watchdog resets since boot. Completed scans are a measure of
guest progress through this routine only. They are distinct from displayed frames and `board_slow`.

### Guest loop profiling

[Cross-game profiling at 1×](cross_profile.md) measures task-list updates per second and ranks shared routines in long updates.

[Profiling the 68000 at 1×](guest_loops.md) covers the host profiler, experimental in-memory
instruction substitutions, and results for all seven games. Normal Switch builds use the original
guest instructions and timing unless you select *Enhanced* or a speed multiplier.

### Switch Lite measurements

#### Object search at 1×

The grey Lite ran the same two-game Release NRO (LTO on, PGO off) with Search on and
then off. Both runs used Sharp, Widescreen, 900 warm-up and 2,700 measured scripted
frames per game. Only `object_search` varied. The slot optimization stayed off.
Pairs below show *As the arcade* → *Search (2/Turbo)*.

| Game | Task passes | Updates/s | Long gaps | Mean host ms/frame | Records batched |
|---|---:|---:|---:|---:|---:|
| Metal Slug 2 | 1,199 → 1,252 | 26.64 → 27.82 | 261 → 184 | 6.28 → 6.32 | 227,040 |
| Metal Slug 2 Turbo | 1,310 → 1,148 | 29.11 → 25.51 | 87 → 314 | 5.92 → 6.45 | 195,074 |

Both held 60 display fps with zero missed refreshes, dropped pictures, audio underruns
or watchdog resets. Wait exits matched task passes within one at the measurement boundary.
An earlier run missed some markers on interpreter single steps near interrupts. These
results use the corrected instrumentation on both paths. The two games saved an estimated
7,012 and 5,944 guest cycles per frame respectively, but Turbo regressed. Leave Search
off for Turbo. The scripted inputs can reach different scenes as timing changes.

#### Native slot scans at 1×

The grey Lite ran the same Release NRO (LTO on, PGO off) once per mode, with Sharp and
Widescreen. Only `slot_scan` changed. Each game ran 900 warm-up frames followed by 2,700
measured frames of scripted gameplay. Pairs show *As the arcade* → *Enhanced*. Work is
average host time per frame. The final column is the modeled guest saving per frame.

| Game | Work (ms) | Estimated late frames | Completed scans | Cycles saved/frame |
|---|---:|---:|---:|---:|
| Metal Slug | 5.20 → 5.26 | 518 → 518 | 0 → 0 | 0 |
| Metal Slug 2 | 6.37 → 6.28 | 1,669 → 1,397 | 1,197 → 1,225 | 6,440 |
| Metal Slug 2 Turbo | 6.05 → 6.41 | 1,424 → 1,712 | 1,309 → 1,282 | 6,725 |
| Metal Slug X | 6.14 → 6.12 | 797 → 760 | 1,350 → 1,350 | 5,162 |
| Metal Slug 3 | 5.90 → 5.95 | 998 → 983 | 1,335 → 1,345 | 5,149 |
| Metal Slug 4 | 4.16 → 4.25 | 796 → 547 | 1,345 → 1,345 | 5,149 |
| Metal Slug 5 | 5.69 → 5.63 | 1,766 → 1,732 | 1,303 → 1,301 | 4,975 |

Both runs held 60 fps with zero missed refreshes, dropped pictures, audio underruns or
watchdog resets. The original Metal Slug has no matching loop and served as a control.
The late-frame estimate checks whether the 68000 appears to be waiting just before VBlank.
In 4 it fell substantially with no change in scan completions. Neither counter measures
gameplay fps, and changing timing can change the scene reached with the same inputs.
Both counters improved in 2 and 3 and regressed in Turbo. Host work showed no consistent
reduction. Enhanced stays opt-in.

#### Shared translator passes at 1×

The grey Lite ran two baseline and two optimized runs with the same LTO and engine PGO profile.
One baseline was the previous session's run with the same NRO and settings. Each run used 3,600 frames
of scripted gameplay per game, including 900 warm-up frames, with Sharp and Widescreen. Times below are
average work in milliseconds per measured frame. The final column counts estimated board slowdowns
per 2,700 frames and matched in all four runs.

| Game | Baseline 1 | Baseline 2 | All passes 1 | All passes 2 | Board slowdowns |
|---|---:|---:|---:|---:|---:|
| Metal Slug | 5.17 | 5.13 | 5.05 | 5.17 | 518 |
| Metal Slug 2 | 6.20 | 6.16 | 6.20 | 6.19 | 1,669 |
| Metal Slug 2 Turbo | 5.82 | 5.85 | 5.82 | 5.86 | 1,424 |
| Metal Slug X | 6.02 | 5.91 | 5.81 | 5.84 | 797 |
| Metal Slug 3 | 5.80 | 5.75 | 5.80 | 5.81 | 998 |
| Metal Slug 4 | 4.01 | 4.09 | 4.13 | 4.05 | 796 |
| Metal Slug 5 | 5.29 | 5.38 | 5.36 | 5.42 | 1,766 |

All runs held 60 fps with zero missed refreshes, dropped pictures or sound gaps. Across games, the
two-run means were about 5.47 ms for both builds. Metal Slug X averaged 0.14 ms less work. The NRO
grew from 149,906,361 to 152,921,017 bytes. The small overall change and larger binary are why these
passes remain opt-in. The translator found 32,717 regions across the seven games and BIOS, with 48,403
redundant flag updates removed on the guarded paths. No self-targeting DBRA sites matched.

#### Earlier renderer and compiler measurements

For the renderer and compiler comparison, each build ran the same 900 measured gameplay frames in Metal
Slug 2, X, 3 and 4 at 5×. The table shows average work per frame in milliseconds. Each row includes the
changes from the row above. All four builds held 60 fps.

| Build | Metal Slug 2 | X | 3 | 4 |
|---|---:|---:|---:|---:|
| Previous renderer, no LTO | 6.92 | 8.06 | 6.37 | 4.75 |
| NEON sprite blend and fewer FIX map reads | 6.62 | 7.77 | 6.05 | 4.48 |
| Release with LTO | 6.16 | 7.35 | 5.59 | 4.19 |
| Release with LTO and PGO | 6.08 | 7.26 | 5.42 | 4.04 |

The longer runs below used the same native build with **LTO and optional PGO**, trained at 5× on all seven
games. The first 900 of 3,600 frames were excluded. Both speeds held 60 fps with sharp pixels and widescreen,
with no missed refreshes, dropped pictures or audio underruns. These tests cover early gameplay. Later levels
may differ.

Work per frame in milliseconds (16.67 ms available). The 10× columns use the
autotest override.

| Game | 5× average | 5× p99 | 5× longest | 10× average | 10× p99 | 10× longest |
|---|---:|---:|---:|---:|---:|---:|
| Metal Slug | 5.50 | 6.17 | 6.56 | 5.89 | 6.70 | 6.83 |
| Metal Slug 2 | 5.76 | 7.53 | 8.40 | 5.69 | 6.98 | 7.68 |
| Metal Slug 2 Turbo | 5.83 | 7.65 | 8.53 | 5.62 | 6.94 | 7.66 |
| Metal Slug X | 7.29 | 7.97 | 8.19 | 9.05 | 9.82 | 9.99 |
| Metal Slug 3 | 5.59 | 7.00 | 7.82 | 5.57 | 6.51 | 7.17 |
| Metal Slug 4 | 4.04 | 5.46 | 5.96 | 4.07 | 4.92 | 5.44 |
| Metal Slug 5 | 4.91 | 6.25 | 7.33 | 4.84 | 5.69 | 6.61 |

`switch/test_ryubing.sh` runs it in Ryubing on the desktop: `RYUBING_APP` is the emulator's program and
`RYUJINX_CONFIG_DIR` its folder. The emulator shows whether things work, not how fast a Switch is.

### RAM polling loops

The 68000 translator can skip whole repetitions of short byte polling loops when the operands are in work RAM.
The CPU still stops at the same instruction for each event. Reads from hardware registers run normally.
Run `switch/translate_games.sh` again with your ROM folder after updating the translator, or pass the folder to
`docker/build.sh`. Previously generated C++ keeps the old loops.

`python3 switch/tests/ram_poll_test.py` compares the generated code with the interpreter using a small synthetic
program. It needs a host C++23 compiler and zlib.

### Places the translator cannot find

The translator follows fixed jumps and calls. Where a game computes an address, it needs to be told: `entries/` lists
such places, as seen while the games ran. They are addresses only, nothing from the programs. A place that is missing is
not a fault: the interpreter runs it, only slower.
