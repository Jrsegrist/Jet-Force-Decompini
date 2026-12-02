*For contributors: the plan for a native Windows build of Jet Force Gemini from this decompilation, and where it stands.*

# The native port

The goal is a working C version of the game, built natively for Windows, done the way the Blast
Corps port was (github.com/Jrsegrist/Blast-Decorps, `blastcorps/port`, MIT, by the same author; its
platform layer, renderer integration and tools are the starting point, with credit). The matching
ROM build is separate and stays byte-identical: nothing under `port/` is part of it.

## Decisions (the same as Blast Corps')

- Licence: MIT for the port's own code; no GPL dependencies.
- Renderer: RT64 (MIT).
- One build: MSVC x64 through CMake. A clang build may exist only as an automatic check.
- Memory: N64 RAM mapped at 0x80000000 in the process; N64 data keeps its N64 layout.
- Assets: read from the user's own ROM at run time; no game data in the repository or binaries.
- Behaviour: exact original behaviour first; higher frame rates, widescreen and the like later, as
  options.
- Saves: in the N64 formats (FlashRAM, Controller Pak), so they interchange with emulators.

The game code is compiled from the NON_MATCHING bodies (`-DNON_MATCHING`).

## Runlink modules

Most game code is in the 157 runlink modules ([runlink.md](runlink.md)), which the game loads into its
heap, relocates and unloads at run time; a call into a module that isn't loaded goes to a trap that
loads it first. The port links every module's C into the executable and keeps the game's loader
logic for its bookkeeping: the same heap blocks, slots, unload timers, init and shutdown calls and
failure paths, with installing a module meaning "restore its data, clear its bss, mark it loaded"
instead of copying and relocating MIPS code. Calls from the main segment, which the C spells as calls
to the trap (`func_80054530`), get their real target through a source annotation that expands to the
trap in the matching build; calls between modules go through generated guards so they still load
their module. Module sections still in assembly are read from the ROM when the module is installed.

## Stages

0. Audit and a compile census: `port/tools/spike_census.py OUTDIR` compiles every game, module and
   ultralib wrapper file with clang 18 for x86_64 and i686 Windows (syntax only, or `--objects` for
   the undefined-symbol census) and counts the diagnostics by kind. Output goes to OUTDIR, outside
   the repository.
1. A headless clang link of all objects against generated stubs, booting to the first stub.
2. The platform layer (threads, virtual clock, PI from the ROM, SI, VI, audio and graphics tasks),
   main's data image from the ROM, byte order by type, the module system: headless to the title
   screen, compared with an emulator.
3. The MSVC CMake build, RT64 with the game's graphics microcode, window and input.
4. The audio microcode interpreter, saves, rumble.
5. Whole-game verification against an emulator; then options.
