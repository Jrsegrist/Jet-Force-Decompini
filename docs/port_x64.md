# Stage 5 (x86_64): the lockstep check and the MSVC build

The x86_64 build itself (N64 pointers as `__ptr32 __uptr`, src64.py, llfix64.py, the checks, the PORT_FIX_UB
twins of round 146) is in [port.md](port.md), "Stage 5: x86_64". This file is round 147's part: a tool that runs
two builds side by side and compares the game's RAM at every retrace, what it found, and the exe linked by MSVC.

## The lockstep check

`port/runner/lockstep.py` runs two stage-2 exes on the same scenario input, one after the other, each as the runner
runs it (window hidden, `--no-pace`, sound muted, no pictures), and compares their N64 RAM at every retrace:

    python3 port/runner/lockstep.py --a build/port/f32/jfg_stage2.exe --b build/port/f64/jfg_stage2.exe \
        --dlls-a C:\...\dll32 --dlls-b C:\...\dll64 --out C:\...\ls --states [NAMES]

Build the two with `stage2.py --fix-ub --out build/port/f32` and `stage2.py --fix-ub --x64 --out build/port/f64`;
the DLL folders hold each one's jfg_live.dll, SDL2.dll and DXC (live_build.sh with ARCH=x86 and ARCH=x64). With
`--states` each exe starts from its own saved state of the scenario its input goes on from and saves one for the
next, as `runner.py --states` does (in OUT/a and OUT/b); a split in a scenario resumed from a state saved after
its predecessor's split is marked as inherited. Everything goes to OUT (logs, traces, states, dumps, lockstep.txt
and lockstep.json); the game's RAM never leaves it.

**The exe's side** is port/platform/lockstep.c (host code, its data host-only, `.data$zzhost`):

- `--ram-trace FILE` (`--ram-every N`): at every N-th retrace (in the retrace event, every game thread stopped) a
  record of the retrace and a 32-bit hash (FNV-1a) of each 32 KB block of RDRAM, 256 blocks.
- `--ram-dump LIST --ram-dump-dir DIR`: the whole RDRAM at those retraces. At a split the script runs both exes
  again to the split (from the same state) with dumps at V-1 and V and lists the differing words with the nearest
  symbol of build/jfg.us.map.
- `--ram-watch A[,B,C,D]` (`--ram-watch-max N`): a hardware write watch (the debug registers of the main thread,
  where every game fiber runs, set from a helper thread; a vectored handler logs each write with the retrace, the
  new value, the writing instruction and the exe's return addresses on the stack).
- What the hash counts as 0, because it differs between two exes without being the game's state: a word holding
  an address in the exe image (0x40000000 up to the larger image's end, `--ram-span`, also with the KSEG0 bit) or
  in the fibers' stacks (0x58000000); words with values in `--ram-ignore-values`; the address ranges of
  `--ram-ignore`; and the buffers whose addresses the game keeps in a table, `--ram-ignore-fb TABLE:COUNT:SIZE`.

**What the script leaves out, and why** (every one found with a write watch on the first differing word):

| range | why it differs between builds |
|---|---|
| 0x800B9B50-0x800E94E0, the audio heap (m025's alHeapInit) | libultra's audio copies whole event and config records from the stack (alEvtqPostEvent/alEvtqNextEvent bcopy an ALEvent whose caller set only its type's fields; alCSPNew copies a debugFlags m025 never sets): stale stack bytes, never read |
| 0x80104F8C-0x80104F9C, the sound player's next event | the same: bytes 2-15 (the padding after the s16 type, and the message) |
| 0x80400000-0x80800000 | not the game's: the window's copy of the exe's data sections for the RSP (live_rt64.cpp hostSectionsInit; the game uses 4 MB) |
| values 0x80400000-0x80800000 | the window rewrites a display list's host address to the K0 address of that copy, in the game's RDRAM (hostToRdram) |
| the framebuffers (D_800A3910[3], 320 x 240 x 16 bits) | the window's renderer writes each frame back into them, the 32-bit and the x64 RT64 with different low bits, at times that depend on the GPU |

A game read of any of them would carry a difference into other memory, which the check still sees.

## Results (round 147)

32-bit against x86_64, both `--fix-ub`, with `--states`. Every split was found with a write watch on its first
differing word and was a read of bytes the game never set, so its value comes from the compiler's frame or data
layout; each got a whole-body twin under `#if defined(PORT_HOST) && defined(PORT_FIX_UB)` (the ROM bodies are
unchanged, `make` still gives the ROM):

| scenario, retrace | what differed | cause | twin |
|---|---|---|---|
| 06/07, 12197 | D_80103700 (the debug text lines) | debug_text_add copies 32 bytes from its string whatever its length: past a short string into its caller's stack or the data after a literal | src/69050.c debug_text_add: copies up to the NUL, then zeros |
| 04, 9501 | four beam objects' rotations | anim_path_spawn_object's 10-byte `setup` on the stack; m028's init reads yRotation/xRotation at 0xA/0xC past it | src/76C20.c anim_path_spawn_object: a zeroed 0x40-byte entry |
| 06/07, 12509 | four lights' colours and light_update's tables | m126's init never sets its light parameters' r, g, b | src/modules/m126.c func_m126_00000 (inside its NON_MATCHING block): black |
| 06/07, 14821 | one word of the player's object 0xAC state | func_80032130 never sets bytes 0xA-0xB of its 12-byte spawn entry, which func_800275CC copies | src/2BAA0.c func_80032130: zeros |

With the first three: 01-05 identical to the end (20,000 retraces); every later scenario's split, 07-44, was the
fourth one carried in its predecessor's saved state (one word, the game otherwise in step). With all four (and the src64.py fix below): 01-05 identical to the end,
06 and 07 identical up to retrace 16562; at 16563 one word differs (0x801FD6A0, 0x04240030 against 0x04200030),
not looked into yet. The whole set was not run again (8 hours and more; round 148).

A lesson: src64.py found the places to mark by compiling each file without PORT_FIX_UB, so a twin's pointer
casts stayed unmarked, and the x86_64 exe loaded 8 bytes for a 4-byte N64 pointer in func_80032130's twin (a
fault at 14820). src64.py now scans a file that has twins a second time with PORT_FIX_UB on and adds the marks of
both scans (the round 146 twins were never marked either). Likewise stage2.py's rl_lines took a function's first
definition (the twin) for the lines of its module calls, so func_80032130's call site went unmatched in the default
builds (512 of 513); it now maps the calls of both definitions.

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

How far it got (round 147): it builds (513/513 call sites, state layout OK), boots, and runs in lockstep with the
clang/mingw x64 exe: 01_boot_logos identical to the end (800 retraces). Not done yet: runner.py on it (its
pictures) and the other scenarios.

## Files

- port/runner/lockstep.py, port/platform/lockstep.c (hooks: host.c's option loop, os_thread.c's retrace event)
- port/platform/host_x64.masm: the x86_64 build's assembly (fiber switch, TEB words, x87 control word, the module
  trap), MASM, for llvm-ml and ml64; guards.asm generated by stage2.py; port/platform/host_msvc.masm (`--msvc` only)
- port/tools/stage2.py `--msvc`; port/tools/src64.py (the second scan with PORT_FIX_UB)
- the twins: src/69050.c, src/76C20.c, src/modules/m126.c, src/2BAA0.c
