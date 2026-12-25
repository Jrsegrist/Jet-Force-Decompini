*For contributors to the native port: what is under `port/`, how to build the current stage, and where its parts come from.*

# port/

The native Windows port of Jet Force Gemini, built from this decompilation's C. The plan, the
decisions and the stages are in [docs/port.md](../docs/port.md). Nothing here is part of the
matching ROM build, and nothing here holds data from the ROM: the port reads the user's own ROM at
run time, and every tool that reads the ROM prints to the terminal or writes outside the repository.

## Layout

| path | what |
| --- | --- |
| `include/port_prelude.h` | forced into every game, module and libultra file of the port build (`-include`): the host types and the asm-processor directives (`INCLUDE_ASM`, `INCLUDE_RODATA`) as plain declarations |
| `include/port_ultratypes.h` | libultra's scalar types at fixed host widths (replaces `<PR/ultratypes.h>`) |
| `include/port_n64ptr.h` | the N64-pointer marks (`N64P`, `N64FN`, `N64_IPTR`, ...) for keeping N64 data in its N64 layout in a 64-bit build; not used by the sources yet |
| `stage1/main.c` | stage 1's host side: RDRAM mapped at 0x80000000, a fault reporter, the trap handler, then the game's boot entry (`mainproc`) |
| `tools/stage1.py` | stage 1's build: compile, link against generated stubs, run |
| `tools/rl_calls.py` | the RL_CALL checker: each main-segment call into a module, with its target from the ROM's import table |
| `tools/argcheck.py` | calls passing fewer arguments than the callee's C takes (and main's module calls, with `--trap`) |
| `tools/n64elf.py` | reads the matching build's MIPS ELF files (shared by the tools) |
| `tools/spike_census.py` | stage 0's compile census (diagnostics by kind, undefined symbols) |
| `tools/stage2.py` | stage 2's build: the headless i686 exe with the platform layer and its generated tables; run |
| `platform/host.c`, `platform/plat_host.h` | stage 2's host side: options, the ROM, the N64 address space, main's data image, fibers, the fault reporter and watchdog, scripted input (`--input`) |
| `platform/os_thread.c`, `platform/plat.h` | threads, messages, events, timers and the virtual clock (libultra's scheduler, on fibers) |
| `platform/os_hw.c` | osInitialize, caches, VI, PI (the ROM, byte order by table), a minimal FlashRAM, the PIF (SI), SP/DP tasks (graphics tasks to the window, audio tasks to the interpreter), the AI FIFO |
| `platform/audio_asp.c`, `audio_out.c`, `audio_hostio.c` | stage 4: the audio microcode's interpreter, its bus to RDRAM and the capture, the AI's buffers to a WAV or the window (docs/port.md "Stage 4: audio") |
| `platform/assets.c` | the load layer: each asset's schema (its record types, from the C that reads it), applied to every DMA from the ROM and to every inflated asset |
| `platform/runlink.c` | the module trap and the loader's bookkeeping (option A, as far as the boot needs) |
| `game/handwritten.c`, `game/inflate.c` | C for hand-written assembly the boot reaches (16-bit angle maths, matrices, the random generator, the inflate block decoder) |
| `live/` | stage 3a's `jfg_live.dll` (MSVC Win32): the window, RT64 and input; `jfg_live.h` is its C interface with the exe |
| `cmake/`, `rt64/patches/` | RT64's pinned commit and this port's patches to it (32-bit Windows, native RDRAM layout, the F3DDKR microcode) |
| `tools/live_build.sh` | builds `jfg_live.dll` from WSL with Visual Studio's x86 tools |
| `runner/` | the offline test runner (double-click `run_all.bat`): scripted scenarios, checked pictures, a report page; see [docs/runner.md](../docs/runner.md) |

## Stage 1: the headless link

    make                         # the matching build: its ELF and map name every address
    port/tools/stage1.py --run   # build/port/stage1/jfg_stage1.exe, run to its first stub

Every `src/*.c`, `src/modules/*.c` and `src/ultra/**/*.c` is compiled by clang 18 for
x86_64-w64-mingw32 with `-DNON_MATCHING -DPORT_HOST`, and linked by mingw-w64 (image base
0x40000000, no ASLR, no relocations: RIP-relative code reaches RDRAM, and host addresses stay
below 4 GB). Each symbol the C doesn't define is resolved from the matching build:

- another name of something the C defines: an alias;
- code: a generated trap that prints its own name (`stubs.c`);
- main-segment data, and ROM offsets the code takes the address of: an absolute symbol at its N64
  address (`abs.ld`), in the RDRAM the host maps (zero until stage 2 loads the data image);
- a module's code or data by its image offset (`func_`/`D_`/`rl_mNNN_XXXXX`): a trap, or a place in
  one zero array per module image.

The exe maps RDRAM, calls `mainproc` and stops at the first trap, printing its name and its
caller (the script resolves it with addr2line). `STAGE1_CONTINUE=N` in the environment (a
diagnostic only) lets the traps return and stops at the N-th distinct one or at a fault. Files
that need the known type errors downgraded to compile are listed: they are the src/ fixes their
owners make; `--strict` leaves them out of the link instead. Output, logs and the exe stay in
`build/port/stage1/`.

## Stage 2: the headless boot

    make                                       # the matching build
    port/tools/stage2.py --run -- --no-audio   # build/port/stage2/jfg_stage2.exe, run on baserom.us.z64

A 32-bit build (clang 18 for i686-w64-mingw32, large address aware): N64 data keeps its N64 layout
(4-byte pointers), so main's asm-only data can be loaded from the ROM as it is and only needs its byte
order changed. The 64-bit build waits for the N64-pointer marks (Blast Corps went the same way:
32-bit first, then x86_64 with `__ptr32`). The exe takes the ROM's path on its command line or in
`JFG_ROM`.

- **Platform layer** (`platform/`): every name it defines replaces the game's definition (the
  defining object's symbol is renamed `port_orig_NAME` with llvm-objcopy; where the game's own file
  also calls it, that file gets a forced `#pragma weak` instead). Game threads are fibers,
  scheduled as libultra does; time is virtual (a retrace every 781250 counts) and moves when every
  thread waits, and a little on each osGetTime/osGetCount.
- **Address space**: RDRAM at 0x80000000 and again at 0xA0000000 (KSEG1, one file mapping), the RCP
  registers at 0xA4000000 as zeroed memory, the cartridge at 0xB0000000 as words (IO_READ). The
  boot's RDRAM check words (84DA0.c) are seeded; osInitialize reports NTSC, a cold boot, CIC 6105.
- **Main's data image**: 0x800A0660-0x800B0B50 copied from the user's ROM at start-up, each element
  then put into host order by the width the original code reads it at (`image_tab.c`, generated
  from the matching build's MIPS loads and stores; `widths.txt` lists the guesses), and each word
  pointing at code or data the host build defines aimed at the host object.
- **PI byte order**: the runlink tables and the asset table are swapped as they are read, and so are the two
  16-byte runs of boot code (ROM 0xDC0 and 0xF80) that the copy-protection modules 98 and 71 read as words.
- **Assets by record type** (`platform/assets.c`, the approach of Blast Corps' load layer): each
  asset the game reads has a schema written from the C that reads it (the struct is named in each
  comment): a walker that lays the asset's fields out over a per-byte width map, following counts
  and offsets in the big-endian original. Every PI DMA from the ROM then swaps the fields wholly
  inside the bytes it copied, so loading one record or the whole asset gives the same bytes.
  Compressed assets stay bytes on the DMA; `gzip_inflate` (replaced) finds the asset from the DMA
  that brought its input and swaps the output by the asset's inflated schema. The maps are built
  at run time from your ROM. The run prints an `asset:` line the first time each asset is read or
  inflated (its schema, or `NO SCHEMA`), and the bytes a schema leaves untyped.
  `game/inflate.c` was checked against zlib (as a test oracle only) on every compressed object
  model, level model and texture of the ROM: 8515 of 8515 identical.
  The sequence commands (0x42) are walked with the game's own command length table (main data,
  already loaded when the asset is first read). Object maps (0x1D): each entry's fields past the
  common start come from its behaviour's init function: `entry_tab.c` (generated like `rl_tab.c`,
  never committed) lists, per behaviour of `run_object_init_func`, the fields of the entry struct
  its init function takes and the `ENTRY_*` reads in its body.
- **Modules (option A, the boot's part)**: `func_80054530` is a trampoline: the host return address
  is looked up in `rl_tab.c` (main's call sites, from your ROM's import table through rl_calls.py's
  reading; built locally, never committed), the module is installed (the loader's checks, its heap
  block, its init entry; release and unload free it again) and the target's C is entered with the
  caller's arguments.  The game's C is compiled with clang's tail merging and common-code sinking and
  hoisting off, so that two identical trap calls on different lines keep separate host call sites.
- **NON_MATCHING bodies under another name** than their `INCLUDE_ASM` (58CC0.c `screenimage_draw` for
  `func_80058204`): the asm name is aliased to the C one, since the matching ELF only has the asm name.
- **The CIC-6105 challenge** (module 45): the PIF answers with only the bytes the game's own checks read
  (response halfword +4 = 0xDB4F, m016; +0xC = 0xE773, 2BAA0.c `func_80037550`), the rest zero; no CIC
  algorithm is implemented (the user's decision).  The run's report shows the answer and both checks.
- The exe prints `trace:` lines (threads created and switched, module installs, the first graphics
  and audio tasks, a summary every 60 retraces) and stops at the first graphics task (`--gfx N`), a
  trap (`STUB`), a fault (with the return addresses on the stack, named by the script) or the
  watchdog (8 s without progress). `--no-audio` keeps the audio manager's thread from starting; with
  audio on (the default) the banks are in host order and the audio tasks run on the microcode
  interpreter (stage 4; `--no-asp` drops them, `--wav FILE` writes the sound). `--stubs N` lets N traps return 0 before the run stops (a
  survey of what is still missing, not a faithful run).

## Stage 3a: a window

    port/tools/stage2.py                                   # the exe, as in stage 2
    port/tools/live_build.sh /mnt/c/SOME/FOLDER            # jfg_live.dll (+ SDL2, DXC DLLs) next to it
    build/port/stage2/jfg_stage2.exe ROM --window [--dump-frames 300,900 --dump-dir DIR]

`--window` loads `jfg_live.dll` from the exe's folder (`port/live/`: MSVC Win32, SDL2 and RT64), which
opens a 960x720 window (`--scale N`), draws every graphics task with RT64 and shows the picture the VI
points at on every retrace, paced to 60 retraces a second (`--no-pace`: as fast as it goes). Esc or
closing the window ends the run. The game is unchanged: it hears that its tasks finished in the
platform's virtual time, as in the headless run. Controller 1 comes from the keyboard (arrows: stick,
X: A, C: B, Z or Space: Z, Enter: Start, A/S: L/R, I J K L: C buttons, T F G H: D-pad) or the first SDL
game controller, the Blast Corps port's defaults; or, headless or windowed, from a file with `--input FILE`
(the Blast Corps port's format: one line per controller read, `BUTTONS STICK_X STICK_Y`, decimal or 0x hex,
`@N BUTTONS X Y` places a line at read N, a line holds until the next, `#` starts a comment; the game reads
controller 1 once per frame, every second retrace; the run logs each change). `--dump-frames LIST` (and `--dump-every N`) saves the
pictures of those retraces as PNGs in `--dump-dir` (`--hidden` keeps the window off the screen and still saves them;
`--record FILE` writes each change of controller 1 to FILE in the `--input` format, F12 marking a checkpoint; the
exe passes these two to `jfg_live.dll` as the environment variables `JFG_WINDOW=hidden` and `JFG_RECORD=FILE`;
`--watchdog N` sets the watchdog to N seconds, 0 off; `--toggle1 N` sets player 1's controller option (0 or 1, the
ROM's default is 1) in the default settings (no scenario uses it since round 121; it is for running with the option off,
where the game aims with its aim lock, and for input recorded that way); the runner's `record.bat` turns a recording into a scenario,
[docs/runner.md](../docs/runner.md)) (`jfg_RETRACE_n64.png`: the framebuffer the VI shows,
read back from RDRAM; `jfg_RETRACE_window.png`: the window as presented). They are pictures of the
user's ROM: keep them out of the repository.

- **`port/live/jfg_live.h`**: the C interface between the exe (clang/mingw i686) and the DLL (MSVC
  Win32): plain types, cdecl, no C runtime objects across it.
- **`port/live/live_rt64.cpp`**: window, RT64 set-up (RDRAM = the process's N64 memory at
  0x80000000, `RT64_NATIVE_HOST_LAYOUT`), VI registers, pacing, input, frame dumps.
- **`port/live/CMakeLists.txt`**: RT64 at the Blast Corps port's pinned commit with `rt64/patches`
  (`cmake/rt64_pin.cmake`, `cmake/fetch_rt64.cmake`), the official DXC v1.9.2609 and SDL2 2.26.3
  releases (SHA-256 checked), all downloaded into the build folder, never committed.
- **`port/tools/live_build.sh DIR`**: mirrors `port/live`, `port/cmake` and `port/rt64` to a folder
  on a Windows drive, prepares RT64 there with WSL's git, and builds with Visual Studio's x86 tools
  (MSVC over `\\wsl.localhost` is slow), then copies the DLLs next to the exe.
- **The platform's hooks** (`platform/`): `host.c` loads the DLL (`HostLive` in `plat_host.h`);
  `os_hw.c` hands each graphics task to it, gives it the VI registers libultra would write (the
  mode's registers, the framebuffer's physical address plus the field's origin) on every retrace,
  and reads controller 1 from it in the PIF.
- **RT64 patches** (`rt64/patches`, applied in order): 0001 and 0002 build RT64 and plume for 32-bit
  Windows (`_WIN64` tests that mean "Windows", the x86 SDL2 and DXC libraries, a 32-bit bit scan,
  `CALLBACK` on the window hook, `VK_NULL_HANDLE`); 0003 is the Blast Corps port's
  `RT64_NATIVE_HOST_LAYOUT` patch as it is; 0004 adds F3DDKR (`src/gbi/rt64_gbi_f3ddkr.cpp`: the
  commands, from the game's C and DKR's `f3ddkr.h`), a way to choose a GBI by name
  (`Interpreter::forceUCodeGBI`) and three RSP helpers it uses.

**Stage 3b** (the picture past the title):
- **Text**: the font code table `gFontConversionTable` (`gFontConversionTable`, u8, read through a local by
  707F0.c `fontConvertString`) was swapped as words by the data image (the scan saw no read of it), so
  every character took the code of its neighbour in the same word ('P' drew 'S', 'E' drew 'F').
  `stage2.py`'s `WIDTH_OVERRIDES` now gives it width 1 (and `D_800A0838`, the RSP's texture offsets of
  a model without animated textures, width 2).
- **Title art**: the game issued every draw; RT64 dropped the orthographic ones.  RT64 inverts its
  projection to place a matrix set directly, and F3DDKR's camera slot under `mtx_ortho` is the game's
  orthographic matrix (40240.c `func_80042134`: w = half the screen width, no z row or column), which
  is singular, so every vertex came out NaN.  The handler now gives RT64 an invertible stand-in
  (a 1 on the diagonal of each empty axis); the vertices still use the game's matrix.
- **F3DDKR 0x02**: the texture offsets of animated textures (see the handler's header comment).
  Lights and `G_LINE3D` stay no-ops: the game lights its vertices on the CPU, never sets `G_LIGHTING`
  or loads a light, and builds no `G_LINE3D` (it appears only in its display-list printer).
- **Input**: the PIF answer's buttons are a native u16 for libultra's read format (they were written
  big-endian, so no button reached the game); `--input FILE` scripts controller 1.

**Stage 3c** (into the first level):
- **The menu font's 'L' with a bar on top** came from RT64, not the game: at a window scale of 3, RT64's
  default 2D mode (`Upscale2D::ScaledOnly`: 1:1 texture rectangles sampled on the native pixel grid) put each
  glyph's top sub-row one native row above its first texel row, where the tile (mask 8) wraps into TMEM the
  glyph doesn't use. Every glyph of that font starts at row 0, so each got a bar; it stood out where it
  changed a letter's shape ('L'). Scale 1 and 4 were clean, and the game's framebuffer always was. `live_rt64.cpp` now sets
  `Upscale2D::All`.
- **Asset 0x2D** (`3C470.c` `model_asset_block_load`, kept at the model's 0x58): one s8 per animation and
  bone, which `func_8003D21C` copies into the bones (`PoseModel3D.boneFrames`): bytes.
- **The name entry's repeated glyph** is the game's: m042's keyboard starts with its cursor on the first key
  (`sCursorKey = 0`), and A adds that key's character each time.
- **Object models' environment-map stream** (0x27, the section at header offset 0x70; 235E0.c
  `func_8002333C`, which reads its u16 flags and s16 offsets natively) now has a schema: groups of a count
  byte, a direction byte and a u16, then per entry an s16 normal offset and s16 triangle offsets (bit 0: another
  follows). Left as bytes, its offsets were read byte-swapped and the texture words were written over other
  memory (seen as a broken path node in m047 when the first level loaded). The sections at 0x68 and 0x6C stay
  bytes: the lighting routines read them bytewise.
- **A poll of an empty message queue takes a little virtual time** (`os_thread.c` `osRecvMesg` with
  `OS_MESG_NOBLOCK`, as `osGetCount` does). The level load busy-waits on one (audio.c `func_80000B80`) for a
  message that only a retrace's work sends, so without that the run hung at the first level's load.
- Each frame dump's log line now carries the F3DDKR counters (triangles, texture offset tables 0x02, offsets
  applied).

**Stage 3d** (the first level's geometry):
- **The level's textures were the wrong ones.** When m024 loads a level model it calls m071, which DMAs 16
  bytes of the boot code (ROM 0xF80) and compares the first two words with two constants; if they differ it
  replaces every texture id of the level with its own index, so the level is drawn with the first textures of
  the global table (stretched, clamped and black surfaces). The DMA'd bytes were left in the ROM's order, so the
  words never matched. `stage2.py`'s `PI_ROM_WORDS` now has the PI swap those bytes as words (and m098's 0xDC0
  run, read the same way). The geometry itself, the batches and F3DDKR's handling of them were right.
- **Main data read only through pointers, or indexed at several widths**: `WIDTH_OVERRIDES` also takes a record
  pattern (`"444 1111"`: the widths of one record's fields, repeated over the symbol), which wins over the scan.
  The muzzle flash pieces (53C0.c `MuzzlePart`) were guessed as words, so a u8 texture slot came from the byte
  beside it; the menu items' defaults (59060.c `MenuItem`, indexed at widths 1, 2 and 4) were words; a character's
  effect meshes (2BAA0.c `PlayerMeshSet`) were bytes. Vertices and triangles that only the RSP reads (the
  muzzle flash's, 53C0.c's beam and quad) get F3DDKR's field widths.
- **`stage2.py --ssp`** (a diagnostic build in `build/port/stage2ssp`): the game's C with clang's stack canaries;
  `host.c`'s `__stack_chk_fail` reports the function that wrote past its own frame when it returns. Matched C can
  write past a local into a word the IDO frame has to spare (a pad the original declared); the host's frame has
  no such word, so a saved register of the caller gets the value.
- The fault report prints the registers. The watchdog no longer shuts the renderer down from its own thread (with
  the game's thread suspended that waited for ever, and the process never ended).
- **Module data still in assembly** (33 modules' .data/.rodata or .bss, which their C reaches as `rl_mNNN_XXXXX`
  names in each module's blob) was all zeros: m135's camera targets then had no flags to pass, and its target
  search never ended. `runlink.c` now fills the blob at each install as the original loader copies the image: the
  data block from your ROM (words into host order, with the runs the C reads at other widths: `image_tab.c`'s
  `port_mod_runs`, from the matching module objects' %lo relocations against those names), the .bss cleared, and
  the image's own whole-word relocations in the data block applied (module code: the host function of that runlink
  symbol, or a trap if it has no C; module data: the blob; main data: its N64 address). Still to do: module data
  in C is not reset at a re-install.
- **Level entry views beyond the init function** (`ENTRY_VIEWS`): m135's aim points (behaviour 71) are read as
  `M135AimEntry` (the screen camera's s16 region) by other functions, though their init takes the common start.

**Stage 3e** (shadows, the character room, module data):
- **Module data in assembly with hand-given widths** (`MODULE_WIDTH_OVERRIDES`, record patterns by `rl_` name,
  as `WIDTH_OVERRIDES`): m004's 0x1660 block (the shadow texture's load list, the shadow camera's two MtxF and
  its Vp, then the copy count). Left as bytes, the shadow tasks drew nothing and the shadows were black outlines.
- **`ENTRY_VIEWS`** adds m135's room camera (70, `M135CamEntry`: its fog near and far were in ROM order, so the
  room was black) and m080's flyers (22, `M080Entry`).
- **Module data in C goes back to its initial values at each install** (`runlink.c` `module_cdata_reset`): each
  module object's `.data` and `.bss` are renamed `.data$jfgmNNNb`/`c` (GNU objcopy; llvm-objcopy can't rename COFF
  sections), the generated `mod_data.c` puts markers in `.data$jfgmNNNa`/`d`, and the linker sorts them by name, so
  each module's C data lies between its two markers. The ranges are copied before the first install; each install
  copies its module's range back and logs how many bytes changed. Module files are compiled with `-fno-common` so
  no module variable is left in COMMON.
- **`MODULE_DATA_VIEWS`** (rl_ name -> C file and record struct): a table of records in module data still in
  assembly, and the arrays its pointer fields reach (each up to the next pointer target or name), laid out from the
  C structs; the targets come from the module's `asm/nonmatchings/modules/mNNN/data.s` (`make extract`). Used for
  m032's speaker table.
- **`rl_mNNN_XXXXX` code names** that module C calls (its own functions by the assembly's local names) are aliases
  of the C function `func_mNNN_XXXXX` when there is one (a trap otherwise); they were places in the data blob.
- `WIDTH_OVERRIDES`: each character's start level (`D_800A3314`, s16) and the weapon table (`gWeaponInfo`, by the
  address names inside it); assets 0x43/0x44 (animation event lists) have schemas.

**Stage 3f** (Juno under control):
- **F3DDKR bone matrices** (`rt64/patches/0004`): `G_MTX` with 0x80 multiplies by the last slot-0 matrix (the
  camera), not by any matrix loaded without 0x80; objects' own matrices go to slot 1 and are not a bone's base.
- **Calls between modules** go through generated guards (`stage2.py` `module_guards`, `guards.c`; `runlink.c`
  `port_rl_guard`): each module object's references to another module's C functions are renamed to
  `port_guard_NAME`, which installs that module (the trap's checks) and jumps on with the caller's arguments.
- **Static functions called by their assembly names** (`static_rl_aliases`): a header forced into the module file
  makes the `rl_` name an alias of the static C function.
- **The characters' collision poses** (`POSE_TABLES`): the five pose tables, and the point lists and points their
  pointers reach in the matching build's data, take record widths (`pose_overrides`).
- **Assets** 0x04/0x05 (subtitles), 0x08-0x12 (module 7's hint table, offsets and texts) have schemas.
- `WIDTH_OVERRIDES`: the characters' voice sound sets (2BAA0.c `SoundSet`, split at a byte name) and their s16 ID
  lists (as words, a set's count read 0 and `player_voice_play` looped for ever on Juno's first jump).

**Stage 3g** (Juno's health, the water):
- **The boot words**: `host.c` `seed_boot_words` also leaves module 156's word (0xC86E2000 at 0xA00002E8). The player's
  update (2BAA0.c `func_80032A48`) asks module 156 on every frame and, when the word is missing, takes 0x40 hit
  points at random: Juno's health drained while she stood still.
- **The pool water** (a level batch with flag 0x4000, 12D50.c `track_texture_load`: an IA8 texture's two frames, the
  vertex colour lerped towards the white primitive colour, the texture's alpha) was drawn term by term and each term
  is right; its pale look is the game's combiner over a pale sand bed (docs/port.md, stage 3g).
- Runner scenario 06 (`06_juno_first_level`, input `juno_first_level.txt`): the boot to Juno's first level, the
  first talk, walking, jumping, firing and aiming, to retrace 22000.

**Stage 3h** (out of the pool basin, into the first hut):
- **The HUD's data** (m014, still assembly, read only through pointers made from `rl_m014_03E70` plus offsets, so the
  width scan saw nothing and loaded it all as words) has its widths by hand in `MODULE_WIDTH_OVERRIDES`: the RSP's
  vertices and triangles (the weapon wheel, the side panels, the arrows, the sight), the scope's line lists, the
  sight's s8 points, the ammo bar's boxes and the two s16 image lists. As words, the weapon panel's frame drew as loose
  bars, and the message panel's first triangle named vertex 0x40 (its bytes reversed), never loaded: a spike across the
  screen whenever the panel slid in (first seen in the first hut).
- Runner scenario 08 (`08_first_hut`, inputs `07_leave_pool_input.txt` then `08_first_hut_input.txt`): from the end
  of the user's recording to the first tribal hut, the King Bear's talk and his story of the invasion (ships, ants,
  the village burning), back in the hut, to retrace 36000. Its input past 07's was worked out with a waypoint
  autopilot in a run copy (Juno's position and the camera's yaw turned into the stick) and kept as plain input.

**Stage 3i** (data widths, the unloaded-vertex check):
- The other modules whose C draws vertices or triangles from their still-assembly data (m008, m018, m061, m067, m068,
  m069) have their regions' widths by hand in `MODULE_WIDTH_OVERRIDES` (layouts from the C, checked against each
  data.s; the comment there lists them), with the tables beside them the C reads at other widths (s16 asset lists,
  u16 bits, s8 points, event records). m008's drops (green, in an opening-story ship scene) now draw.
- `jfg_live.dll` checks each triangle list against the vertex slots the task's G_VTX commands loaded (F3DDKR's
  destination and append rules) and logs each list that names an unloaded slot (up to 40, once each), with a count
  at the end; the runner marks a scenario WARN when the count isn't 0. Its first find: the textured particles'
  shapes and triangles in main data (`D_800A5F9C`, `D_800A5FA8`, `D_800A6128`, `D_800A6138`; m026 gives them to
  the particle lists, 5DA60.c draws them), now in `WIDTH_OVERRIDES`. All shipped scenarios are quiet.
- Out of the hut and north through the village, the exe crashed (a NULL read) when the first troop member there was
  set up: module 3's func_m003_1477C (the members' init) is `void (void)` in the ROM and calls func_m003_0DF84 with
  nothing, so that gets the object and its level entry in a0/a1 as the init's caller left them; on the host it read
  garbage. A PORT_HOST twin passing both on (round 92, a src fix for the lead) gets past it, to a closed door
  beyond a villager. Runner scenario 09 (`09_village_door`, inputs 07, 08, then `09_village_door_input.txt`) goes
  there (now to retrace 37500: stage 3j); it needs that fix (without it, a crash at about retrace 36775).

**Stage 3j** (calls with missing arguments, the troop):
- `tools/argcheck.py` (below) found three more leftover-register cases: module 3's func_m003_0CF40, module 41's
  unprototyped call to the animation advance, and main's run_object_init_func, whose module inits get its `param`
  in a2 in the ROM (src fixes for the lead). Module 41's and run_object_init_func's change the game (the character
  room's scanner panel; the inits that read `param`), so the scenario inputs recorded before them part from the game
  at about retrace 18000.
- **`MODULE_REGION_WIDTHS`** (module -> [(start, end, record widths, record size)], image offsets, applied after the
  scan, the overrides and the views; stage2 stops when a pattern doesn't add up to its record size): ranges of
  module data in assembly that no name marks. Module 3 (the troops) needed it:
  its assembly reaches its data as the section start plus an offset and its C through pointers, so the animation
  part rows, the animation entries (with their bit-field word as a u32), two byte tables and the per-body sounds
  had the wrong widths.
- The troop that hung in the air by the village's closed door: module 3's bit-fields (the member's group byte,
  the body flags, the animation entries) are laid out from the top bit by IDO and from the low bit on the host; a
  body that does not burn set the host's `fireproof` on the sign bit the member update reads as "inactive", so the
  members were never updated. Host-only declarations of the three structs, and of module 155's view of the body
  flags (src fixes for the lead), fix it: the three drones come down, fly round the door and attack.
- All five src fixes are in the tree (round 93, the user's decision). Scenarios 07-09's inputs were made again on
  it with a run-copy waypoint autopilot along the old route (07 keeps the user's recording up to its own part); 08
  now ends at retrace 35400 back in the hut and 09 at 37500 by the door, before the drones attack. 06's scripted
  input is kept; the references of 06-09 need blessing again.

**Stage 3k** (past the door):
- Hits on a hit set with no spheres (the drones' cylinders) passed through on the host: func_8007A534 reads the
  set's kind byte as the sphere's bit-field flag word, and the host's `noLineHits` bit is set for kind 2. A
  host-only reading of IDO's bit (7A7D0.c, a src fix for the lead) lets the drones be shot down.
- The audio fault (alLoadParam on a wave table whose loop pointer was 1): an emitter that got no point set (all
  ten taken) keeps index 0xFF, and switching it off wrote set 255's "let go" byte past the array, onto a sound
  bank. The ROM does the same; the host skips that write (5DA60.c, a src fix).
- Runner scenario 10 (`10_past_the_door`, inputs 07-09, then `10_past_the_door_input.txt`, to retrace 46000):
  the drones shot down, through the door, the next level's start. It needs both src fixes.

**Stage 3l** (bit-field audit):
- `port/tools/bitfields.py` lists every bit-field record of the C with the port's flags (clang AST): its fields,
  whether a host-only declaration exists, and each function's reads and writes; `--record NAME` for one record,
  `--overlaps OFFSET` for plain members of other records at a bit-field unit's offset (raw casts need a text
  search). Faults are bit-fields whose storage is also masked or shifted, filled from ROM data in N64 order, or
  viewed in IDO's order elsewhere on the host.
- Five src fixes: the player's aim lock (2BAA0, m014, m053), m003's M003Flags4/M003Word4, M003Flags8 and
  M003Body24, and m136's way-point kind. Only M003Flags4 changes the game: scenario 10's input was made again on
  it (to retrace 44000; its references need blessing).
- The object headers' bounce settings (section 0xD0) are typed in port/platform/assets.c: left in N64 order, a
  bounce sound id was read byte-swapped and the spatial audio's group walk (func_8000380C) ran off the RAM.
- Runner scenario 11 (`11_forest_ants`, inputs 07-10, then `11_forest_ants_input.txt`, to retrace 47000): in the
  forest part, the two ants shot down, along the path to the crate by the second troop. It needs the assets fix.

**Stage 3m** (the rest of the bit-field audit, the crate's troop):
- Every record `bitfields.py` lists has a verdict (docs/port.md, stage 3m's table). Seven more src fixes, whole
  host declarations or a whole-body twin: 291B0's ZonePush, m155's M155Flags and M155Enemy, m136/m003's home byte
  0x34, m147's M147Gun, m031's M031Slot, m014's func_m014_00B30. Only M155Flags changes the game: the ants by the
  forest part's open ground move differently (from retrace 44438), so scenario 11's input was made again.
- Juno knocked down by the crate happens with and without the fixes (the member on the ground there, as she comes
  close); whether the real game does it is left for stage 5.
- Runner scenario 12 (`12_forest_north`, inputs 07-11, then `12_forest_north_input.txt`, to retrace 47500): past
  the crate (aiming at the troop member up in the trees, whom the shots don't reach), then north-west through the
  forest to about 100,-1900. It needs the m155 fix.

**Stage 3n** (the forest, round 97):
- The crate's knockdown was a port fault. 7A7D0's PushInfo and PairInfo7D read the troop member's word 0 as bytes
  and missed its headless bit, so touching the forest person by the crate hurt Juno. They are now whole host
  declarations. Scenarios 11 and 12 were made again on the fix (from retrace 45556).
- Stage 1 compiles with `-Xclang -disable-lifetime-markers`, and m003's func_m003_07E88 has a whole-body
  `PORT_HOST` twin with every shot kind's entry at function scope (the original spawns from a block-scoped local
  after its block; clang dropped kind 18's stores, and the garbage spawn faulted). The twin also starts `entry`
  at NULL for the kinds no level uses.
- The forest's edges Juno climbs are floor in the level data, not a port fault. The corner fall is left open for
  stage 5.
- Runner scenario 13 (`13_forest_door`, inputs 07-12, then `13_forest_door_input.txt`, to retrace 47380; 48330
  since round 98): east
  and north through the passage past a troop, then east along the open ground to the closed door at 2324,-2979.
  It needs the fixes above.

**Stage 3o** (the health drain, the forest door, round 98):
- The health drain at the forest door was a port fault. The explosion records (asset 0x40) were untyped, so
  their s16 zone size and time were read byte-swapped, and a 0.4 s zone lasted 102 s. port/platform/assets.c
  now types them, and one explosion costs Juno about 770 of her roughly 8700 health. The opening's
  explosions change 04 (9000), 05 (12000, 19800) and 06 (15600, 18600; the landing z goes from 1133 to 1142).
  Scenarios 07-13 were made again along the same routes, with new checkpoint times (13 now ends at retrace 48330).
- The object free (53C0's func_80007C68, NON_MATCHING body) read D_8010D7A8 + 5, a name taken from %hi
  without the %lo sign adjustment. The ROM reads D_800FD7A8 + 5, the CIC answer copy. With the wrong name the
  port never ran obj_unlink_dependants, and a reused block was corrupted. Fixed; 01-14's pictures are unchanged.
- Runner scenario 14 (`14_forest_door_open`, inputs 07-13, then `14_forest_door_open_input.txt`, to retrace
  55500): Juno fights troop 25's four ants on the open ground. The troop counts the door's group down, the door
  at 2324,-2979 unlocks and rises, and Juno goes through it.

**Stage 3r** (the next level's fog, round 101):
- **Level entry views read by main's object loops** (`stage2.py` `ENTRY_LOOP_VIEWS`: behaviour, struct, file).
  The fog changer's init (m136) reads only its distance byte. Main's `obj_loop_fogchanger` (12D50.c) reads s16
  near, far and switch time at 0xE-0x13, and those stayed in ROM order. They came out as -13821, -4093 and 30720
  instead of 970, 1008 and 120. After the level's first fog changer, the fog thickened for minutes until Juno
  was hidden 200 units in front of the camera. The trigger zone (52, 25A70.c `obj_loop_zone_trigger`, with no
  init case) gets its u16 radii and s16 sounds in the same way. Scenarios 01-15 all still pass at 0.0.
- Runner scenario 16 (`16_key_door`, inputs 07-15, then `16_key_door_input.txt`, to retrace 63000): Juno climbs
  to the plateau, gets key 1 from the talking character, goes up the ramp and through the key door, and enters
  level 237.

**Stage 3s** (level 237, round 102):
- **Every level entry read outside an init function now has a view.** Three behaviours had none, and their
  fields were read in ROM order: the weather area (11, m134's control reads s16 and bytes at 0xC-0x15,
  `M134Weather`), the corona (65, `corona_from_level_entry` in 217C0.c takes only the object, so the init gave
  no view; its u16 light size at 0xE, 848 in level 237, was read as 20483), and the marker point (97, no init
  case; the player set-up reads its s16 angle at 0xA, the boss modules its u16 radius at 0xC: `M068MarkSetup`).
  All three are in `ENTRY_LOOP_VIEWS`.
- Juno's death in level 237 is the game's damage rule: a strength-1 shot (512) on a 150% part (768), its
  burst's zone (about 1016 over five steps), and m016's death below 0x100 health (docs/port.md stage 3s).

**Stage 3t** (asset byte-order audit, round 103):
- **The misc colour cycles are typed** (`misc_colour_cycle` in assets.c: s32 count, s32 total, then
  {u8 colour[4]; s32 time}). As word arrays, their colour bytes were read reversed (80 80 80 FF as
  FF 80 80 80). No run changes; scenarios 01-16 all pass.
- The audit's other findings (docs/port.md stage 3t): the object-model batch's u8 texture offset at 0x0B is
  proved wrong (255 for 0) but its fix is held, because it moves the recorded runs from retrace 33956. Three
  untyped fields are latent (level header f32 0x28 and s16 0x10E/0x110, object header f32 0xCC): their readers
  or non-default values are not reached in the scenarios.

**Stage 3u** (batch fix, audit end, level 237, round 104):
- **The object-model batch's u8 texture offset (0x0B) is typed** (assets.c). It reached the game only through the
  shared random generator (`rand_range`): with -16384 as the offset, a texture animation skipped its random draws,
  so every later draw shifted. Scenarios 08-16 were made again (docs/port.md stage 3u).
- **m087's settings table is typed** (stage2.py `MODULE_REGION_WIDTHS`): loaded as words, a crate's points and
  minimum damage were swapped (1 and 1024 for 1024 and 1), so no shot broke one.
- Level header f32 0x28 and s16 0x10E/0x110 and object header f32 0xCC are typed; no run changes.
- Runner scenario 17 (`17_level_237`, inputs 07-16, then `17_level_237_input.txt`, to retrace 64800): with the
  ammo picked up in 14 and the health in 15, Juno shoots the level's enemy, opens the chest and leaves level 237.

## RL_CALL checker

    port/tools/rl_calls.py src/45750.c        # each module call site in the file, with its target
    port/tools/rl_calls.py --summary          # entries per object

Main-segment C spells every call into a module as a call to the trap, `func_80054530(...)`; the
real target is only in the ROM's main imports table. The tool reads that table, the global symbol
table and the module table from your ROM (never its name tables), and lists each site in the
file's object in the matching build with its function, its place among the function's trap calls,
the target by address name (`func_mNNN_XXXXX`), and a source hint (the k-th trap call in the C
body, with a check that the counts agree). **Its output is ROM-derived: never commit it.**

## Argument checker

    port/tools/argcheck.py            # calls in the game C that pass fewer arguments than the callee's C takes
    port/tools/argcheck.py --trap     # also main's module calls, against their targets (reads your ROM)

On the N64 the first four arguments travel in a0-a3, so a call that passes fewer arguments than the callee
takes still hands it whatever those registers held, and a few ROM functions rely on that (module 3's
func_m003_1477C and func_m003_0CF40 take nothing and pass their caller's a0/a1 on). On the host the missing
arguments are stack garbage. The tool compiles every game C file the port builds with the port's flags and reads
clang's AST: calls through a declaration with no prototype (or a disagreeing one) passing fewer arguments than
the function's C definition in any file has parameters (SHORT, PROTOSHORT), unprototyped calls to functions
taking an f32 (FLOATPARAM: the float arrives as a double), and with `--trap` main's calls into the modules,
whose targets come from `rl_calls.py` (TRAPSHORT, TRAPFLOAT; that part's output is ROM-derived: never commit
it). Each hit still needs reading: a parameter written before it is read is harmless (module 117's spawnLight).
For a real one, read what the ROM's register held at the call in the caller's code and pass it in a whole-body
`PORT_HOST` twin of the caller (a src change, for its owner).

## Credits

- The Blast Corps port (github.com/Jrsegrist/Blast-Decorps, `blastcorps/port`, MIT, by the same
  author) is the starting point: `include/port_ultratypes.h` and `include/port_n64ptr.h` are its
  files, and `stage1/main.c` maps RDRAM as its `src/rdram.c` does. Its link layout (image base,
  absolute N64 symbols, traps for undefined functions: `port64.mk`, `tools/gensyms.py`) is the
  model for `tools/stage1.py`. Stage 2's platform layer is adapted from its
  `src/platform/` (`os_thread.c`, `os_time.c`, `os_hw.c`, `os_si.c`, `plat_host.c`,
  `headless_main.c`, `plat.h`, `plat_host.h`): the fiber scheduler, message queues, events, the
  SDK timer list, the virtual clock, the VI/PI/SP/AI models and the host services; its byte-order
  and pointer tables (`swaptab.py`, the copy and pointer tables) are the model for `image_tab.c`.
- Stage 3a follows the Blast Corps port's windowed build: `live/live_rt64.cpp` adapts its
  `src/live/live_rt64.cpp` (window and RT64 set-up, VI registers, pacing, input defaults, the PNG
  writer), `live/CMakeLists.txt` its CMake RT64/DXC/SDL2 set-up, `cmake/fetch_rt64.cmake` is its file,
  `tools/live_build.sh` adapts its `tools/msvc_build.sh`, and `rt64/patches/0003-native-host-layout.patch`
  is its patch 0003 unchanged; patches 0001/0002 redo the 32-bit changes of its retired mingw patches
  for MSVC. `--input FILE` (`platform/host.c`) takes the format and the lookup of its
  `src/platform/input.c`.
- RT64 (github.com/rt64/rt64) is MIT; it is downloaded at build time, never committed. The F3DDKR
  handler is written from the game's own C and the DKR decompilation's `include/f3ddkr.h` (CC0), not
  from any microcode, emulator or GPL source.
- `game/inflate.c` is written from RFC 1951 (DEFLATE), not from any implementation.
- The runlink table formats are documented in [docs/runlink.md](../docs/runlink.md).
