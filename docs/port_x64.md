# Stage 5 (x86_64): the lockstep check and the MSVC build

The x86_64 build itself (N64 pointers as `__ptr32 __uptr`, src64.py, llfix64.py, the checks, the PORT_FIX_UB
twins of round 146) is in [port.md](port.md), "Stage 5: x86_64". This file is rounds 147 and 148: a tool that runs
two builds side by side and compares the game's RAM at every retrace, what it found, and the exe linked by MSVC.

## The lockstep check

`port/runner/lockstep.py` runs two stage-2 exes on the same scenario input, one after the other, each as the runner
runs it (window hidden, `--no-pace`, sound muted, no pictures), and compares their N64 RAM at every retrace:

    python3 port/runner/lockstep.py --a build/port/f32/jfg_stage2.exe --b build/port/f64/jfg_stage2.exe \
        --dlls-a C:\...\dll32 --dlls-b C:\...\dll64 --out C:\...\ls --states --every 4 [NAMES]

Build the two with `stage2.py --fix-ub --out build/port/f32` and `stage2.py --fix-ub --x64 --out build/port/f64`;
the DLL folders hold each one's jfg_live.dll, SDL2.dll and DXC (live_build.sh with ARCH=x86 and ARCH=x64). With
`--states` each exe starts from its own saved state of the scenario its input goes on from and saves one for the
next, as `runner.py --states` does (in OUT/a and OUT/b). Everything goes to OUT (logs, traces, states, dumps,
lockstep.txt and lockstep.json); the game's RAM never leaves it. The whole set takes about 70 minutes with
`--every 4` (round 148; round 147's run of the same did not finish in 8 hours).

**The exe's side** is port/platform/lockstep.c (host code, its data host-only, `.data$zzhost`):

- `--ram-trace FILE` (`--ram-every N`): at every N-th retrace (in the retrace event, every game thread stopped) a
  record of the retrace and a 32-bit hash of each 32 KB block of RDRAM, 256 blocks (four interleaved
  rotate-xor-multiply lanes; the exe logs the hash's time every 5000 records).
- `--ram-dump LIST --ram-dump-dir DIR`: the whole RDRAM at those retraces.
- `--ram-watch A[,B,C,D]` (`--ram-watch-max N`): a hardware write watch (the debug registers of the main thread,
  where every game fiber runs, set from a helper thread; a vectored handler logs each write with the retrace, the
  new value, the writing instruction and the exe's return addresses on the stack).
- What the hash counts as 0, because it differs between two exes without being the game's state: a word holding
  an address in the exe image (0x40000000 up to the larger image's end, `--ram-span`, also with the KSEG0 bit) or
  in the fibers' stacks (0x58000000); words with values in `--ram-ignore-values`; the address ranges of
  `--ram-ignore` (up to 96); the buffers whose addresses the game keeps in memory, `--ram-ignore-fb
  TABLE:COUNT:SIZE[,...]`; and the address bits of a G_VTX command whose address word counts as 0 (below).

**The script's side:**

- At the first differing retrace both exes run again from the state the traced run started from (not the state
  that run saved itself, which comes after the split: round 147's dump runs replayed from the power-on because of
  that, most of its 8 hours) with dumps there, and the differing words are listed with the nearest symbol of
  build/jfg.us.map. With `--every N` that run also traces every retrace and dumps the last N+1, which gives the
  first differing retrace exactly.
- A scenario resumed from a state its predecessor saved after a split would split at once on the words the state
  carries. Unless `--no-carry`, both exes first run from that state for one retrace with a dump; the differing
  words are left out of that scenario's compare (as `--ram-ignore` ranges) and the result says "identical apart
  from the carried words", which does not count as identical. (Round 148's first runs: 07's state carried no word
  of 06's split, so 08's own split was found in the same run.)

**What the check leaves out, and why** (every one found with a write watch on the first differing word):

| what | why it differs between builds |
|---|---|
| 0x800B9B50-0x800E94E0, the audio heap (m025's alHeapInit) | libultra's audio copies whole event and config records from the stack (alEvtqPostEvent/alEvtqNextEvent bcopy an ALEvent whose caller set only its type's fields; alCSPNew copies a debugFlags m025 never sets): stale stack bytes, never read |
| 0x80104F8C-0x80104F9C, the sound player's next event | the same: bytes 2-15 (the padding after the s16 type, and the message) |
| 0x80400000-0x80800000 | not the game's: the window's copy of the exe's data sections for the RSP (live_rt64.cpp hostSectionsInit; the game uses 4 MB) |
| values 0x80400000-0x80800000 | the window rewrites a display list's host address to the K0 address of that copy, in the game's RDRAM (hostToRdram) |
| the framebuffers (D_800A3910[3], 320 x 240 x 16 bits) | the window's renderer writes each frame back into them, the 32-bit and the x64 RT64 with different low bits, at times that depend on the GPU |
| the depth buffer (gVideoDepthBuffer, 55130.c zbuffer_alloc; round 148) | the same, where the game clears it as a colour image (48's menu 8 at retrace 36901: written only by jfg_live.dll, and cleared at 36905 by the 32-bit one only) |
| bits 17-18 of a G_VTX word (at an 8-byte boundary) whose next word counts as 0 (round 148) | gfx.h's gSPVertexJFG puts the vertex address & 6 there; for vertices in the exe (m001's drops in its .bss, drop_render) that is the exe's own address: 4 in the 32-bit exe, 0 in the x64 one (06 at 16563) |

A game read of any of them would carry a difference into other memory, which the check still sees.

## Results

32-bit against x86_64, both `--fix-ub`, with `--states`. Every split was found with a write watch on its first
differing word. The reads of bytes the game never set got a whole-body twin under
`#if defined(PORT_HOST) && defined(PORT_FIX_UB)` (the ROM bodies are unchanged, `make` still gives the ROM):

| round | scenario, retrace | what differed | cause | fix |
|---|---|---|---|---|
| 147 | 06/07, 12197 | D_80103700 (the debug text lines) | debug_text_add copies 32 bytes from its string whatever its length: past a short string into its caller's stack or the data after a literal | src/69050.c debug_text_add: copies up to the NUL, then zeros |
| 147 | 04, 9501 | four beam objects' rotations | anim_path_spawn_object's 10-byte `setup` on the stack; m028's init reads yRotation/xRotation at 0xA/0xC past it | src/76C20.c anim_path_spawn_object: a zeroed 0x40-byte entry |
| 147 | 06/07, 12509 | four lights' colours and light_update's tables | m126's init never sets its light parameters' r, g, b | src/modules/m126.c func_m126_00000 (inside its NON_MATCHING block): black |
| 147 | 06/07, 14821 | one word of the player's object 0xAC state | func_80032130 never sets bytes 0xA-0xB of its 12-byte spawn entry, which func_800275CC copies | src/2BAA0.c func_80032130: zeros |
| 148 | 06/07, 16563 | 0x801FD6A0, a G_VTX word (0x04240030 / 0x04200030) | the vertex address bits in the command (above): the exe's own | the check's G_VTX rule |
| 148 | 08, 33877 | 0x80310EEC, a ripple trail vertex's z (0x9A40 / 0x5DF0) | ripple_trail_create sets only r, g, b of each vertex in its pool block; the block's last user kept a pointer there (an N64 address on the N64, a host one in the port), whose low half stays | src/69050.c ripple_trail_create: zeroes the block |
| 148 | 47, 37603 | a health upgrade's game flag (0x5F / 0) | spawn_level_replacement builds a 0xC-byte entry for kind 0xE9; m104's init reads its flag at 0xC | src/59060.c spawn_level_replacement: zeroes the entry first |
| 148 | 44, 36905 | the player light's colour and light_update's tables (504 words) | func_80032130 never sets its light header's colourR/G/B (32-bit 0xFF, x64 0) | src/2BAA0.c func_80032130 (the round 147 twin): 0, 0, 0 |
| 148 | 48, 36906 | 19126 words after the second framebuffer | the depth buffer, written back by the renderer | the check leaves it out |

**Round 148: all 60 scenarios identical to the end** (4169 s, `--every 4`, ls3), 32-bit against x86_64.

Lessons: src64.py found the places to mark by compiling each file without PORT_FIX_UB, so a twin's pointer casts
stayed unmarked (round 147: the x86_64 exe loaded 8 bytes for a 4-byte N64 pointer in func_80032130's twin); it now
scans a file that has twins a second time with PORT_FIX_UB on. stage2.py's rl_lines now maps the module calls of
both definitions of a twinned function (512 of 513 call sites otherwise). A stale host pointer is masked only while
the whole word holds it: once the game overwrites part of it (ripple_trail_create's r, g), the rest shows.

The twins only exist in `--fix-ub` builds, off by default (the scenarios from 11 on were recorded on the default
32-bit build, see port.md Stage 5); the default 32-bit build still passes the whole set, 60/60.

## The MSVC x64 build

    python3 port/tools/stage2.py --fix-ub --msvc --out build/port/stage2msvc

`--msvc` is `--x64` linked by Microsoft's link.exe against the static MSVC runtime (libcmt, libucrt,
libvcruntime) instead of mingw's ld and msvcrt. It needs Visual Studio's C++ tools and a Windows SDK on the Windows
side (stage2.py finds the newest `VC/Tools/MSVC/*/bin/Hostx64/x64/link.exe` under `C:\Program Files\Microsoft
Visual Studio` and the newest SDK under `C:\Program Files (x86)\Windows Kits\10`) and runs link.exe from WSL. Tested with VS 18
(MSVC 14.51) and SDK 10.0.26100.

What is the same: the game's C goes through the same clang 18 pipeline (src64.py, llfix64.py's IR pass) and stays
on the x86_64-w64-mingw32 triple. Both triples make COFF with the same Windows x64 calling convention, but clang's
msvc target ignores `-mno-ms-bitfields`, so it would lay out the N64 structs' bitfields the MSVC way; the mingw
triple keeps the N64 layout. Only host files that include Windows or C runtime headers (host.c, audio_hostio.c,
lockstep.c) are compiled with `--target=x86_64-pc-windows-msvc` and the MSVC/SDK headers (`-isystem`, since -imsvc
is clang-cl's).

What changed for it:

- The GCC inline assembly of the x64 build is now in port/platform/host_x64.masm (MASM syntax: the fiber switch
  and start, the TEB words, the x87 control word and the module trap at 0x80054530), assembled by llvm-ml for both
  x64 builds (ml64 takes it with `/Ta`; the name is .masm because ci_rom_free rejects tracked .s/.asm files); the module guards stage2.py generates are guards.asm. handwritten.c's sqrtss
  uses `__builtin_ia32_sqrtss` on x64. The i686 build keeps its inline assembly.
- host_msvc.masm has `___chkstk_ms` (mingw's stack probe, which clang's mingw-triple objects call and the MSVC
  runtime does not have).
- The game's own `memcpy` and `_itoa` collide with the runtime's: stage2.py links a copy of each object with them
  renamed (llvm-objcopy, `port_game_memcpy`/`port_game_itoa`); `/FORCE:MULTIPLE` left the runtime's memmove unbound.
- The modules' weak `__rl_init`/`__rl_fini` defaults conflict in link.exe (LNK1227) and are stripped from the copies.
- The N64 addresses (undefined_syms, the place symbols) are absolute symbols in a generated abs_msvc.s, aliases are
  `/ALTERNATENAME`. link.exe adds the image base to an absolute symbol for REL32 fixups but not for ADDR32/ADDR64
  ones (switch tables in .rdata), so the symbols hold image-relative values and stage2.py adds the base to the
  ADDR fixups at them in the copies (coff_rebase_abs). Place symbols come from the previous link's map (relinked
  until stable).
- link.exe puts uninitialised section pieces after all initialised ones whatever their names, which put module
  .bss outside the saved state's markers: under `--msvc` the module .bss sections are emitted as initialised
  `.data$jfgmNNNc`.
- `/BASE:0x40000000 /FIXED /DYNAMICBASE:NO /HIGHENTROPYVA:NO`, `/OPT:NOREF /OPT:NOICF`, a map and a PDB; the state
  layout check and the runlink call-site check read link.exe's map (and the objects' line tables).

**The runner on it:** `port/runner/run64.py --msvc` builds and runs the MSVC exe (`--fix-ub` for the twins,
`--exe-dir DIR` with `--no-build` for an exe already built there).

How far it got (round 148):

- In lockstep with the clang/mingw x64 exe (both `--fix-ub`, `--states --every 4`): **all 60 identical to the end**
  (3746 s). Round 147 had run 01 only.
- The runner on the default MSVC exe (no twins, as the scenarios were recorded; `run64.py --msvc --states`): 01-22
  and 45-48 pass, all 26 of the scenarios the default clang x64 exe passes (round 146).
- What keeps it from being the play build: nothing in the exe itself as far as these show; the scenarios from 23 on
  (and 49-60) were recorded on the 32-bit build, whose results there come from stale stack bytes no x64 exe repeats
  (port.md Stage 5), so the runner can't vouch for an x64 exe past 22 until they are recorded again on `--fix-ub`
  builds; the play build would then be `--fix-ub --msvc`. It also needs Visual Studio and a Windows SDK (link.exe
  run from WSL), where the clang/mingw exe needs only the WSL toolchain.

## Files

- port/runner/lockstep.py, port/platform/lockstep.c (hooks: host.c's option loop, os_thread.c's retrace event)
- port/runner/run64.py (`--msvc`, `--fix-ub`, `--exe-dir`)
- port/platform/host_x64.masm: the x86_64 build's assembly (fiber switch, TEB words, x87 control word, the module
  trap), MASM, for llvm-ml and ml64; guards.asm generated by stage2.py; port/platform/host_msvc.masm (`--msvc` only)
- port/tools/stage2.py `--msvc`; port/tools/src64.py (the second scan with PORT_FIX_UB)
- the twins: src/69050.c (debug_text_add, ripple_trail_create), src/76C20.c, src/modules/m126.c, src/2BAA0.c,
  src/59060.c (spawn_level_replacement)
