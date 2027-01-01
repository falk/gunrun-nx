# Cross-game 68000 profiling at 1×

The host interpreter ran the original programs with fresh backup RAM, no speed multiplier and
no Enhanced scans. Each game had 900 warm-up frames and 2,700 measured frames of the Switch
gameplay script. This measures guest execution. Timing and scripted outcomes can differ on the Lite.

## Logic cadence

The profiler observes the object dispatcher calling the frame-sync task after visiting other
handlers. This counts completed task-list passes, including during transitions. Individual objects
can skip work. The counter makes no assumption that a new picture means a new logic update.
Independently it counts exits from the sync task's wait loop. The two counts agree within one
pass in each run, as expected when a measured interval starts or ends inside that task.

| Game | Passes | Wait exits | Updates/s at 60 Hz pacing | Updates/s at 12 MHz guest time | Gaps of 1 / 2 / >2 frames | Frames flagged late |
|---|---:|---:|---:|---:|---:|---:|
| Metal Slug | 1,286 | 1,285 | 28.58 | 28.19 | 13 / 1,225 / 46 | 518 |
| 2 | 1,211 | 1,211 | 26.91 | 26.55 | 0 / 972 / 238 | 1,637 |
| 2 Turbo | 1,306 | 1,306 | 29.02 | 28.63 | 8 / 1,206 / 91 | 1,485 |
| X | 1,350 | 1,349 | 30.00 | 29.59 | 72 / 1,203 / 73 | 799 |
| 3 | 1,335 | 1,335 | 29.67 | 29.26 | 14 / 1,276 / 44 | 583 |
| 4 | 1,345 | 1,344 | 29.89 | 29.48 | 102 / 1,128 / 113 | 796 |
| 5 | 1,303 | 1,304 | 28.96 | 28.56 | 26 / 1,161 / 116 | 1,768 |

The two rate columns divide passes by 45 seconds at display pace and 45.6192 seconds at
202,752 cycles per guest frame. Two frames was the most frequent gap between consecutive
wait exits in every title. One-frame catch-ups offset many three-frame gaps in X and 4.
A gap over two frames can also reflect an intentional pause or a boundary crossing. The
pre-VBlank late-frame heuristic alone substantially overstates lost updates in these runs.

## Shared work

Values are millions of guest cycles summed across the listed games. Long intervals run from
one wait exit to the next when their frame numbers differ by more than two. The flagged column
uses the older pre-VBlank check independently. Excess subtracts each game's average cost per
two-frame interval multiplied by its number of long intervals. Games with more long intervals
contribute more. Excess is an association with long updates, not a prediction of cycles saved.

| Matched region and example PC | Games | Long | Flagged | Excess |
|---|---|---:|---:|---:|
| Eight-record search, 44-byte stride, 098A7E | 2, Turbo | 18.36 | 75.87 | 8.73 |
| Interrupt entry and register restore, 000F54 | 2, Turbo | 15.16 | 33.60 | 5.91 |
| Bit-0 slot scan, 0844CC | 2, Turbo | 7.96 | 23.89 | 0.003 |
| Position and previous-position update, 002EA6 | 2, Turbo, X, 3, 4, 5 | 7.76 | 50.63 | 1.43 |
| Coordinate and bounds processing, 01DF06 | 3, 4, 5 | 7.48 | 45.73 | 3.30 |
| Coordinate-indexed byte lookup, 0974BC | 2, Turbo | 7.46 | 31.68 | 3.35 |
| Relative coordinate conversion, 002F5A | 2, Turbo, X, 3, 4, 5 | 5.17 | 29.80 | 2.18 |
| Bit-7 slot scan, 0083F0 | X, 3, 4, 5 | 4.55 | 12.93 | 0.014 |

Start with 098A7E in 2 and Turbo. In 2 this search cost 56,225 cycles per long interval
versus 27,996 per regular interval. The interrupt wrapper also runs more in longer intervals,
so its cost may be a consequence of elapsed time. The two position helpers are the broadest
targets. The original game's largest separate region was a three-channel table lookup and
5-bit color pack at 013624 (22.28 million long-interval cycles). Inspect its transition
behavior before treating it as steady gameplay.

## Reproduce

Build the [host profiler](guest_loops.md) with GUNRUN_GUEST_PROFILE enabled. From the repo root run

```bash
D=/data/Builds/gunrun-nx/cross-profile
cmake -S switch/tools -B "$D/host" -G Ninja -DGUNRUN_GUEST_PROFILE=ON
cmake --build "$D/host" -j8
python3 switch/tools/cross_profile.py "$D" --tool "$D/host/guest_profile" --roms /path/to/roms -j4
c++ -std=c++20 switch/tests/guest_updates_test.cpp -o "$D/test" && "$D/test"
```

The output includes updates.csv, per-frame counters, instruction histograms, regions.csv
(all local regions), and shared.csv (one row per game per match with the exact PCs charged).
Keep the extracted .bin program windows private. While present, rerun with just the output
directory to repeat analysis without emulating. The original eight histogram columns matched
the earlier unmodified profiles for every game. No watchdog resets occurred.

The analyzer removes each known sync polling range and joins executed PCs by fallthrough
and direct local branches up to 1 KiB, excluding call edges. Within each region it compares
six-instruction sequences in address order, ignoring register numbers except A7, absolute
addresses and displacements. Each sequence must be unique in both games and the union of
matches must cover at least 40% of each region. Every pair in a family must match. Only
matched PCs contribute to shared totals, once per PC. The region start may precede the
first matched PC. These are candidates for review, with descriptive names inferred from the
instructions. Matching cannot establish equivalent behavior. Banked code, BIOS, unrecognized
instructions and callees outside a region do not contribute to its totals.
