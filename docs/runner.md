*For anyone checking the port by hand: how to run its test scenarios yourself, read the report, and change what is tested.*

# The port's test runner

The runner plays the port through a list of **scenarios** (boot to the logos, the title, the menus, the opening
story ...) with scripted controller input, saves a picture at chosen moments, checks each one, and writes a
**report page** that opens in your browser. It needs nothing but WSL (Ubuntu) and your ROM, which the port
already uses.

Everything it makes goes to `JFGPortBuild\runner` in your Windows home folder, **outside the repository**:

| folder | what |
| --- | --- |
| `report\index.html` | the report page (opened at the end of every run) |
| `runs\NAME\` | the last run of each scenario: `log.txt`, the input it used, `frames\` (full-size pictures) |
| `refs\NAME\` | the reference pictures you blessed |
| `build.txt` | the build's output |

The pictures come from your ROM: never put them in the repository.

## Run it

All the files are in `port\runner\` of the repository (in Explorer: `\\wsl.localhost\Ubuntu\home\...\jetforcegemini\port\runner`).

1. **Everything:** double-click `run_all.bat`. A black window shows the progress; when it is done, the report
   opens in your browser and the window waits for a key.
2. **Some scenarios:** double-click `run_one.bat`. It lists the scenarios; type one or more names (the start of a
   name is enough, e.g. `03`) and press Enter. Add `--watch` after the names to see them in the window at real speed.
3. **Keep the pictures as the references:** after a run whose pictures look right in the report, double-click
   `bless.bat` (see "References" below).

Each run first builds what changed (the matching build with `make`, then the port's exe, then the window's DLL if
its sources changed). That takes a few seconds when nothing changed, and a few minutes after big changes.

The scenarios run with their window **hidden**: it is placed off the screen, with no taskbar button, and doesn't
take the keyboard, so you can go on working; the pictures are saved all the same. To see the window, add `--show`
(full speed) or `--watch` (real speed). A shown window must be left alone until it closes by itself (closing it
early counts as a failure). The whole set takes a few minutes.

From a Windows command prompt the same `.bat` files take options, for example
`run_one.bat 01 02 --watch`, `run_all.bat --show`, or `run_all.bat --no-build`. All the options:
`runner.bat --help`.

## Read the report

- At the top: how many scenarios passed or failed, and a table with each one's result, how far it got (retraces
  reached of those asked for), and how long it took.
- Then one box per scenario, with a small picture for each checkpoint. Click a picture to see it full size.
  With a reference, the reference is shown on the right.
- A failed scenario says **why** in red, shows **the end of its log**, and, for a crash or a stub, the place in
  the code (function and file) where it stopped. The full log is linked at the top of the box.

What counts as a failure:

| failure | meaning |
| --- | --- |
| crash (exit 4, `FAULT`) | the exe crashed |
| stub (exit 2, `STUB`) | the game called code that has no C yet |
| hang | no new retrace for `hang` seconds (default 30), or the exe's own 8-second watchdog (exit 5) |
| time limit | the run took longer than `time_limit` seconds |
| ended early | the run stopped before the retraces asked for (or you closed the window) |
| checkpoint | a picture is missing (not reached), black, or too different from its reference |

A checkpoint marked **WARN** passed, with a note: usually "no reference yet". A scenario is also marked WARN when
the window's DLL saw triangles that name a vertex slot no G_VTX of their task loaded (its end line `live: N
triangles named a vertex ...`, with the first lists' addresses earlier in the log): that is how RSP vertices or
triangles loaded at the wrong data width show, before they draw a spike.

"Retrace" is the N64's screen refresh: 60 a second. Retrace 600 is 10 seconds of game time.

## Scenarios

Each scenario is a text file in `port\runner\scenarios\`. They run in file-name order, which is why they start
with a number. Open one in Notepad to see the format; for example:

    title    = The title screen
    retraces = 1400            # how long to run (60 retraces = 1 second)
    window   = fast            # watch: real speed; fast: as fast as it goes; none: no window, no pictures

    [checkpoints]
    # RETRACE  [label]      [compare [TOLERANCE]]  [dark]
    1200       title menu   compare

    [input]
    # READ  WHAT  [for N]
    300   START  for 6

**Settings** (one per line, `name = value`; all but `retraces` may be left out):

| setting | meaning | default |
| --- | --- | --- |
| `title` | the name shown in the report | the file name |
| `retraces` | how many retraces to run | (needed) |
| `window` | `watch` (real speed, shown: you can watch it), `fast` (full speed, the window hidden unless `--show`), `none` (no window: the pictures aren't checked, only how far the run got) | `fast` |
| `input` | input files from `port\runner\inputs\`, separated by commas | none |
| `hang` | seconds without a new retrace that count as a hang | 30 |
| `time_limit` | seconds the whole run may take | from `retraces` |
| `tolerance` | how different from the reference a picture may be: 0 = identical, 255 = completely different | 3 |
| `min_lit` | the percentage of a picture that must not be black | 0.5 |
| `picture` | which picture to check: `window` (what the window shows) or `n64` (the game's own framebuffer) | `window` |
| `audio` | `on` or `off` | `on` |
| `extra` | more options for the exe (for experts) | none |

**Checkpoints** (under `[checkpoints]`, one per line): the retrace, then any words as a label, then:
- `compare` to compare the picture with its reference (optionally followed by a tolerance for this picture only);
- `dark` if the picture is meant to be black (a fade), so the black check is skipped.

Every checkpoint saves a picture and checks that it isn't black.

**To add a scenario**, copy a file in `scenarios\`, give it a new name (the number sets its place), and edit it.
To find the right retrace for a checkpoint, run the scenario once with checkpoints every few hundred retraces
(e.g. 300, 600, 900 ...), look at the pictures in the report, and keep the ones you want. Pick moments when the
picture holds still for a while: the window's picture is the last one it showed, which during a fade or a
camera move can be a frame early or late from one run to the next. (The game's own picture, `picture = n64`, is
exactly the same on every run, but it can lack what only the renderer draws.)

## Input

Controller 1's buttons and stick, as lines under `[input]` in the scenario, or in a file in `port\runner\inputs\`
named by `input = ...` (several files are combined). Each line is:

    READ   WHAT   [for N]

- **READ**: when it starts, counted in controller reads. The game reads the controller once a frame, so read N
  is about **retrace 2N** (read 300 is about 10 seconds in).
- **WHAT**: buttons, the stick, or both:
  - buttons: `A B Z START L R`, the D-pad `DUP DDOWN DLEFT DRIGHT`, the C buttons `CUP CDOWN CLEFT CRIGHT`;
    several together with `+` (`A+Z`);
  - the stick: `stick up`, `stick left`, `stick right 100` (how far, up to 127; 80 if left out), or
    `stick X Y` (each -128 to 127; up and right are positive);
  - `nothing` lets go of everything.
- **for N**: hold it for N reads, then let go. Without `for`, it holds until the next line.

Lines with `for` can overlap: `10 stick up for 100` then `20 A for 5` walks up and presses A while walking.
Anything after `#` is a comment.

Example (`inputs\to_name_entry.txt`): START a few times through the title, A on PLAY, the stick to move on the
name keyboard, A on its end key.

The exe's own input format (`@READ BUTTONS X Y` lines, as `--input` takes) is accepted too. To turn such a file
into the format above: `runner.bat convert FILE` from a command prompt in `port\runner` (with a WSL path to FILE).

### Recording your own input

You can play a stretch yourself and keep it as a new scenario:

1. Double-click `record.bat`. It lists the scenarios and asks:
   - **a name** for the new scenario, e.g. `06_my_walk` (the number sets its place in the list);
   - **where to start**: Enter starts from the boot; the name of a scenario (e.g. `05`) first plays that
     scenario's input, as fast as it goes, up to its last retrace, and then hands the controller to you.
2. The window opens. Play with the keyboard or a game controller (the keys are below). Press **F12** at moments
   whose picture the scenario should check (pick moments that hold still). Press **Esc**, or close the window,
   when you are done.
3. The runner writes `scenarios\NAME.txt` and `inputs\NAME_input.txt` (in the repository's `port\runner`), with a
   checkpoint at each F12 (or one near the end if you pressed none), then plays the new scenario back once with
   the window hidden and opens the report.
4. If the pictures in the report are right, bless them: `bless.bat`, then the name.

From then on the new scenario runs with the others. It checks the game's own picture (`picture = n64`), which is
the same on every run. The input file is plain text in the format above: edit it like any other (a line per
change of the controller; `for N` where a press was let go). Recorded stick positions are exact numbers
(`stick 80 0` or `stick right`, `stick -37 55`).

From a command prompt: `runner.bat record NAME [--from SCENARIO] [--retraces N]` (`--retraces` stops by itself
after N retraces; `--no-check` skips the play-back). The raw recording, the log and the F12 pictures are in
`JFGPortBuild\runner\record\NAME\`.

The keys: the stick is the arrow keys (or a controller's left stick); A = `X`, B = `C`, Z = `Z` or Space,
START = Enter, L = `A`, R = `S`, the C buttons = `I` `J` `K` `L` (or the right stick), the D-pad = `T` `F` `G` `H`.
A connected game controller works too.

(How it works: the window's DLL writes each change of controller 1, as the game reads it, to a file in the exe's
`--input` format, `@READ BUTTONS X Y`; the runner turns that into the format above. Reads are counted from the boot,
so a recording replays exactly. Avoid holding the window by its title bar for long while you play: Windows stops
the game while a window is dragged, and after 8 seconds without progress the exe's watchdog ends the run; what
was recorded until then is kept.)

## References

A reference is a picture you have checked and want later runs to look like. Checkpoints marked `compare` are
compared with theirs; with no reference yet they pass with a note.

1. Run the scenarios (`run_all.bat`).
2. Look at the pictures in the report. If they are right, double-click `bless.bat` and type the scenario names
   (or `ALL`). This copies the **last run's** pictures into `refs\`.
3. From then on, a picture that differs from its reference by more than the tolerance fails, and the report shows
   the two side by side.

To bless while running: `run_one.bat NAME --bless`. To forget a reference, delete its file from `refs\NAME\`.
After a change that is meant to change the pictures (a renderer fix, say), check the new pictures and bless again.

## Shared runs (`--shared`)

Most scenarios replay an earlier scenario's input and then some more, so the whole set replays the start of the
game dozens of times. With `--shared` (`runner.bat --shared`, or `run_all.bat --shared`) a scenario rides inside a
longer scenario's run when that is **proved** to be the same game up to its own last retrace: the longer run saves the
pictures of every scenario riding in it, and each one is judged against its own references as if it had run alone.
The output is the same as without `--shared`: a `run: NAME (...)` line and a `PASS|WARN|FAIL in N s, retrace R` line
per scenario (the time is when the shared run reached that scenario's last retrace), the same report (each riding
scenario's box says whose run it was in), and `runs\NAME\` with its pictures, its input and its log (the shared run's
log up to its last retrace, with a first line saying so).

**The rule.** Scenario A rides in scenario B's run only if the game sees exactly what it would see in A's own run, up
to A's last retrace:

1. The same settings the exe gets: `window`, `picture`, `audio` and `extra`, and both with input or both without (with
   no input file the exe takes the window's own input instead).
2. A's input files (then its `[input]` lines) are the start of B's, in the same order.
3. The controller is the same at every read that happens before A's last retrace. The runner works out controller 1's
   state at every read for both scenarios (as the exe will play them: a line without `for` holds until the next line
   of *all* the files, so A's last line can end earlier in B), and finds the first read D where they differ. Read D
   must come **after** A's last retrace. Reads are counted from the boot, one per controller read of the game (about
   one every two retraces in play, fewer during loads), so the retrace a read comes at is only known from a run: the
   exe logs `trace: vi V controller read R` each time the buttons change, and reads only go forward in time, so a
   logged read R at or before D that came at retrace V after A's end proves read D came after it too.

The check is made twice. Before a run, from the last logs in `runs\` (B's log must prove 3; A's own log can show it
broken: a read at or past D logged before A's end); with no such log yet (a new output folder) A runs alone. After
the run, from the shared run's own log; a scenario it can't prove, or one the run didn't get past (a crash, a hang),
then runs alone, as without `--shared`. Scenarios whose inputs agree at every read (01 and 02, 04 and 05) always
share. A run saves at most 256 pictures, so a run carries no more scenarios than that allows; `watch` scenarios
always run alone.

`runner.bat chains` lists which scenarios would share and, for each one that runs alone though its input is the
start of a longer one's, why. With today's scenarios most of them can't share: each scenario's input file starts
where the previous one's input ends, which is some retraces before the previous scenario's run ends, so the next
input already moves the stick or presses a button before the shorter scenario's last picture (scenario 38's run ends
at retrace 195600, and scenario 39's input starts at read 95000, which comes at about retrace 195460). A scenario
whose next input started only after its own last retrace would share. In round 130 the ones that share are 01 (in
02's run), 04 (in 05's), and 09 and 27 (each proved by a button press at its next input's first read, logged after
its end).

## Saved states (`--states`)

Most scenarios replay an earlier scenario's input and then go on, so without help the whole set plays the start of
the game again for every scenario. With `--states` a scenario's run starts from where the scenario before it left
off: at the end of a run the exe saves the whole machine (the game's memory, the platform layer's state and every
game thread's stack) to a file, and the next scenario's exe loads that file instead of booting. `--power-on` runs
every scenario from the boot, as before.

**Which state a scenario starts from.** Scenario A is B's predecessor when A has the same settings (as for shared
runs: `window`, `picture`, `audio`, `extra`, input or none), A's input files and lines are the start of B's, and A is
shorter; of several such scenarios the longest is taken. A's run saves a state when some scenario has A as its
predecessor: the latest moment before the first controller read where any of those scenarios' inputs differs from
A's (the runner works out that read from the inputs, as for shared runs), no later than A's end. B starts from the
latest saved state that

1. was made by the same exe, DLLs and settings (each state carries a key: a hash of all three);
2. is before B's end and at least 30 retraces before B's first checkpoint (the window's renderer starts afresh with
   the run, so it gets some retraces before the first picture);
3. was saved before the first read where B's input differs from the input of the scenario that saved it. The exe
   checks this again itself: a state holds a hash of the controller at every read before it, and a run whose input
   differs there refuses the state (exit 6); the runner then runs from the boot.

Otherwise B runs from the boot. A state left by a different build is never used (its key differs), and a scenario
whose predecessor hasn't run yet in this output folder runs from the boot; so run the scenarios in order (the whole
set does) for the most benefit.

The report's box for a scenario says which state it started from. The states are in the output folder's `states\`
(`NAME.state` and `NAME.json`, one per scenario, the latest only). **They hold the game's memory, which comes from
your ROM: never put them in the repository.**

**Why it gives the same pictures.** A state is taken only at a moment when every game thread is switched out, in
the host loop between two steps of the virtual clock, and it holds everything the next steps read: RDRAM, the
RCP's registers, the writable data of every game, library and platform object (the exe links them between two
marker objects, and `stage2.py` checks from the link map that nothing else is in between), and each game thread's
stack and saved registers. The threads' stacks are at fixed addresses (the exe makes them itself, at 0x58000000), so
the pointers into them stay right. With a window it also holds the renderer's two frame counts: RT64 seeds the noise
of the colour combiner and of its random dither from them, and without them see-through panels and static textures
came out with other noise. What is left out is what the exe makes again: the rest of the window and its renderer,
the ROM's file caches, and the options. A run from a state is the same game as the run from the boot from that
retrace on. Round 131 compared every checkpoint picture of the whole set both ways, byte for byte: all were the same
except, in 30 of the game's own pictures, a few pixels of the rightmost column, which the game never draws and which
keeps what the renderer's own copy of the screen left there (docs/port.md, stage 3zv). Every scenario passes either
way; the whole set took 20 minutes with `--states` and about 3.3 hours without. Until that column is settled the
default stays `--power-on`.

With `--states`, `--shared` adds little: a scenario that would ride in a longer one's run now starts from its
predecessor's state anyway, and only scenarios with the very same input (01 in 02's run, 04 in 05's, 08 in 44's)
still share. It does no harm and stays an option.

## Going to a level (`goto`)

A scenario can change to any level without playing its way there:

    goto = 66000 91 0          # from retrace 66000: level 91, entrance 0

`goto = RETRACE LEVEL [ENTRANCE [CHARACTER [MODE]]]` (several, separated by commas, in retrace order). At the first
moment from that retrace on when the game has no level change of its own under way, the exe sets the variables the
game's level change uses (the level, the entrance, the character, the menu mode and the level's region) with a
countdown of one frame, and the game's own code then stores the player, frees the old level and loads the new one, as
after any exit. Only the fade and the music's fade are left out. The character is the current one unless given (the
game's number; the log's `goto` line shows the one used). The menu mode is the current one unless given; another one
opens that mode's menu set with the level, as the game's own level changes from the menus do: level 0 with mode 4 is
the options page, 17 the world map, 8 the multiplayer set-up, 18 the multiplayer scores, and level 360 with mode 23
the credits (59060.c menu_set_open; mode 16 is play). The exe option is
`--goto RETRACE:LEVEL[:ENTRANCE[:CHARACTER[:MODE]]],...`; a run with it logs `trace: vi V level N begins` whenever a
level starts.

Start the scenario from a known state: give it the input of a scenario that ends in play (e.g. `input =` the same
files as 43) and a goto after that scenario's end. With `--states` it then starts from that scenario's saved state
(a goto scenario never saves a state itself, and a state is used only if it is from before the first goto). A level
reached this way has the character's health, weapons and game flags of that moment, so things that depend on
earlier levels (doors, keys, troops) may not be as in a played game.

## Good to know

- The runner uses its own copy of the exe (`build\port\runner` in the repository), so it doesn't disturb other
  builds.
- If the build fails, the report says so; `build.txt` has the details.
- `runner.py` is plain Python (no extra packages). Its options: `runner.bat --help`.
