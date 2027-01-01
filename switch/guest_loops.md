# Profiling the 68000 at 1×

The host profiler runs the same scripted inputs as the Switch autotest, starting with fresh backup
RAM. It counts 68000 cycles in the interpreter at 12 MHz. A standard frame has 202,752 cycles.
The host's execution speed does not affect that budget. This is a separate experiment from timing
the Switch renderer or optimizing the C++ generated for an unchanged guest program.

## Running a comparison

Build in a separate host directory. The profiling option selects the profiler in place of the ROM
extractor. Give it your local ROM folder and a game ID. Redirect stdout for the instruction histogram.
The summary goes to stderr.

```bash
D=/data/Builds/gunrun-nx/guest-loops/host
cmake -S switch/tools -B "$D" -DGUNRUN_GUEST_PROFILE=ON
cmake --build "$D" -j6
cd "$D"
./guest_profile /path/to/roms mslug2 --windows > base.csv 2> base.stats
./guest_profile /path/to/roms mslug2 --windows 84524 84528 98ba4 > stride.csv 2> stride.stats
```

With no addresses the tool profiles the original program and reports matching candidates executed at
least 100,000 times. Addresses are hex and depend on the ROM revision. Check the baseline suggestions
before trying them. Trials match instruction patterns and replace instructions only in the host's
loaded image after the title skip. The unmodified interpreter charges the actual replacement instructions.
No files in the ROM folder are changed. There is no Switch runtime patch option.

Each run has 900 warm-up frames and 2,700 measured frames. With `--windows`, every 30 measured frames
start at a checkpoint on the original timeline. After each trial the profiler restores the board,
checks its state hash, and runs the unmodified program with the same inputs to reach the next checkpoint.
It leaves a window unmodified if the saved PC lies inside a relocated sequence. Omit `--windows` to
measure continuous play, where earlier timing changes can affect subsequent action.

- Each CSV row covers a PC in the fixed first MiB. The first three counters are for frames classified
  on time. The `late_` counters cover the other frames. Add both for the total. `back` counts transfers
  to the same or a lower PC within 4 KiB. `target` is the last such destination.
- Summary spans use direct backward branches up to 512 bytes taken at least 1,000 times. Their cycle
  counts sum instruction costs at addresses in the span, excluding callees outside it. Spans can overlap.
  `outside` counts instructions outside the fixed window. Interrupt entry and stopped time also consume budget.
- The board samples registers and PC just before vertical blank to estimate lateness. A wait loop that
  changes registers can look busy. The number of executions of the instruction after the main wait
  gives a second indicator of update cadence. Add `hits` and `late_hits` at the marker PC below.
  Changed picture checksums include animation and raster effects. Neither measure is a gameplay FPS counter.

## Matched 30-frame windows

The unmodified checkpoint controls reproduced the uninterrupted instruction histograms byte for byte
in all seven games. Each arrow compares the control with the trial. Scan cost is guest cycles in the
indicated address span divided by executions of its first PC, rounded to the nearest cycle.

| Game | Scan span | Cycles per slot | Frames flagged late | Wait marker | Wait exits |
|---|---|---:|---:|---|---:|
| Metal Slug | 002CEC–002D56 | 117 → 66 | 518 → 407 | 00200C | 1,285 → 1,285 |
| 2 | 0844EE–084532 | 94 → 86 | 1,637 → 1,629 | 001658 | 1,211 → 1,215 |
| 2 Turbo | 0844EE–084532 | 94 → 86 | 1,485 → 1,468 | 0D8008 | 1,306 → 1,308 |
| X | 008426–00847E | 70 → 62 | 799 → 800 | 003A42 | 1,349 → 1,350 |
| 3 | 00BDAC–00BE04 | 70 → 62 | 583 → 578 | 005CE4 | 1,335 → 1,336 |
| 4 | 0A5FDC–0A6034 | 70 → 62 | 796 → 789 | 001E30 | 1,344 → 1,344 |
| 5 | 0071D8–007230 | 70 → 62 | 1,768 → 1,736 | 000EFC | 1,304 → 1,306 |

Use the start of the scan for Metal Slug, X, 3, 4 and 5. For 2 and Turbo, use the three addresses in
the example. The last address is in a separate object scan at 098AD4–098BAE. The trial left one window
unchanged in 4 and two in 5. Host and Lite late counts differ in some titles, particularly 3. Compare
within a runner only.

## What changed

- **Metal Slug** tests the indexed status byte once and skips three more bit tests when it is zero.
  The scan saved about 4,640 cycles per frame. The main wait at 001FE2–00200A absorbed almost the
  entire difference. Both runs had 1,442 picture changes and 1,285 wait exits.
- **2 and Turbo** replace immediate word additions to address registers with signed displacement
  `LEA` instructions. Each costs 8 cycles instead of 12, has the same width, and preserves the flags.
- **X, 3, 4 and 5** test bit 7 via a byte sign test before clearing it. The original scan wrote back
  even on empty slots. The trial keeps the clear on occupied slots and shortens a branch to make room.
  More than 99.9% of the slots were empty. These games already used `LEA` for their strides.

The byte tests assume ordinary RAM and no concurrent change between the test and the clear. Flags
can differ until the next overwrite. Interrupts, alternate entry points and other levels have not
been validated. All timing changes can shift which input or raster position the game sees.

## Continuous play and sensitivity

In uninterrupted play the three address substitutions increased wait exits from 1,211 to 1,219 in
2 and 1,306 to 1,309 in Turbo. The first two substitutions alone produced 1,219 and 1,299, and the
third alone produced 1,178 and 1,288. X, 3, 4 and 5 had exactly the original wait-exit counts in
uninterrupted play. Lower scan cost did not reliably translate into additional updates.

An additional host experiment at 0844EE in 2 and Turbo feeds the watchdog once on entry to the scan
instead of once per slot. With all three address substitutions too, it produced 1,219 and 1,311 exits
in matched windows, but only 1,185 and 1,296 in uninterrupted play. There were no watchdog resets in
these runs. The changed I/O schedule and the regression make this unsuitable for normal play.

The strongest result is a reproducible reduction in cycles spent scanning, with little overall change
in cadence. Keep the trials host-only. A useful next target is work on the update path that repeatedly
crosses a vertical blank deadline, measured by how often it misses the intended update interval.
