# The frame rate in gameplay (round 148)

Round 148 (fps148), after Stage 7 in docs/port.md (round 147: the `framerate` key, the game's rate, cuts).
`--play` only, with `framerate` above `original`; players' side: docs/play.md, "Settings". With the defaults
nothing changes (see "Default runs" below).

## Why the in-between pictures stopped

In much of the game the game sends extra graphics tasks each frame besides the main one. Each extra task draws
only into a small image of its own:

- it sets the colour image to an 8-bit intensity (I8) image 64 pixels wide, at an address that depends on the
  model (seen: 2E92C0, 2EBD80, 2F2FC0, 302A40, 30CC40, 30F500, 312740, 32BA80, 32EC80, 333AC0, 33A900, 3414C0,
  344280, 345D80, 34AF80, 34B200, 34C280, 366180);
- it fills the image, sets a viewport and a camera matrix, and draws one character model with its bone matrices,
  untextured: a silhouette, which looks like the source of that character's shadow;
- it comes before the frame's main task (320 wide, the VI's width); one extra task per such model, 0 to 8 a
  frame (8 in the opening story).

RT64 (pinned 43373749, patches 0001-0004) makes one game frame of each workload (`curFrame.set(..., 1)`) and
matches it with the workload before. With extra tasks:

1. the main workload was matched with an extra task's workload: nothing matched, so no motion in between;
2. each workload sets the interpolated frame counters and the colour image list that the present thread reads
   to decide on interpolation; the extra task's workload set them to one picture;
3. the main workload's in-between pictures were cut short as soon as any newer workload waited
   (`skipWorkloadNow`), and the next frame's extra task always did.

Where the game drew no extra task (round 147's one-task stretches) all of this worked already.

Stretches with extra tasks in scenario 14's input (fast, to retrace 50806): 3442-11438 (the opening story, 1-8 a
frame), 14822-27870 (scenario 06's level, 1), 31290-40246 (1-2), 41564-42525 (scenario 10's place, 1-3),
43845-44579 (3), 45307-50806 (1).

## The fix

**RT64 patch 0005** (port/rt64/patches/0005-frame-groups.patch, applied by port/cmake/rt64_pin.cmake):

- `State::setAuxiliaryWorkload(bool)` before the full sync marks the workload being built (`Workload::auxiliary`,
  copied in `fullSync`, cleared in `Workload::reset`);
- the render thread draws an auxiliary workload once, as it is (its own `auxFrame`, matched with an empty frame,
  weights 1 and 0), and leaves the game frames, the frame counters, the colour image list and the original rate
  alone;
- a main workload is matched with the last main workload, wherever it is in the ring; in-between pictures are cut
  short only when a newer main workload waits;
- the ring holds 16 workloads (`WORKLOAD_QUEUE_SLOTS`, four times `WORKLOAD_QUEUE_SIZE`, which stays 4 for the
  texture cache). With no auxiliary workload among the last 16 written the writer waits exactly as on RT64's ring
  of four (at most three ahead). With them it may use the whole ring, but it leaves the last main workload's slot
  alone while a main workload the render thread can already see is still to be drawn. It never waits on the
  workload it is writing, which the render thread cannot see yet (the first version did, and hung at 6 extra tasks
  a frame);
- if the slot was taken anyway, the next main workload is matched with nothing (counted: `mainUnmatched`).

**Host side** (port/live/live_rt64.cpp, marked fps148): the display-list walk (`walkTask`) also records each
task's G_SETCIMG count, its widest width and its last address. When the frame rate is above the game's own, a task
whose colour images are all narrower than the VI width (VI width at least 160) is extra. It is marked with
`setAuxiliaryWorkload(true)` and is not given a rate (`interpTask` runs only for main tasks). Other tasks are marked
`false`. Changes in the number of extra tasks a frame are logged (at most 300 lines), the 600-retrace report counts
them, and the end report gives the counts marked, drawn as auxiliary and unmatched.

Testing: `JFG_INTERP_AUX=0` turns the marking off (round 147's behaviour, for comparison); `JFG_DISPLAY_HZ` and
`JFG_INTERP_LOG` as in Stage 7.

## Checks (round 148)

States saved by a fast `--play` run of the scenario's input (`--state-save`), then hidden, paced `--play` runs from
them at `framerate = 120` with `JFG_DISPLAY_HZ=120`, `--mute`, `--watchdog 20`, 300 retraces each, window and RDRAM
pictures at 16 retraces in a row. The same state was run with `JFG_INTERP_AUX=0` for comparison:

| Scene | Retraces | Extra tasks a frame | Pictures a game frame | With `JFG_INTERP_AUX=0` |
|---|---|---|---|---|
| 06, the first level | 15300-15600 | 1 | 3.38 | 1.01 |
| 14, the forest door | 49700-50000 | 1 | 3.40 | 1.01 |
| 10, past the door (game at 20) | 41900-42200 | 3 | 4.88 | 1.01 |

- No main workload was unmatched, and every extra task was drawn as auxiliary.
- The build from a fresh RT64 fetch with the patch file applied gives 3.31 in 14 (the same state).
- The RDRAM pictures are the same with and without the marking: the game is unchanged.
- In the window pictures, marked, consecutive retraces differ at every retrace in 06 and 14, and at two of three
  retraces in 10 (game frames every third retrace; mean absolute differences in steps of about the same size).
  Unmarked, they change only when the game's frame changes.
- In the survey run (scenario 14 fast to 50806), 22327 extra tasks were marked and drawn as auxiliary, with 0
  unmatched.

Pacing is the same with and without the marking (about 57 retraces a second, 20-28 over 20 ms in 300).

## Default runs

With `framerate = original`, and in every run without `--play`, the host never marks a task: every workload is a
main one, `auxRecent` stays 0 and the writer waits as on the ring of four. The only change is memory: the ring
array has 16 workloads instead of 4. The runner's whole set (`--states`) gives 60 of 60.

## Known problems

- The extra images are drawn once per game frame, so the shadows they make change at the game's own rate.
- Objects that jump within one game frame without a camera cut (a teleport, an object put back at its start)
  smear for that frame, as in round 147. Camera cuts are still detected by the round 147 rules.
- More extra tasks than the ring holds in a frame, or a writer a whole ring ahead, leaves a main frame
  unmatched: it is shown without in-between pictures (counted in the end report). This was not seen in the runs.
- The classification relies on the VI width: a game task drawing only a narrower colour image that is part of the
  frame would be drawn without in-betweens. None was seen (all were the 64-wide I8 images).
