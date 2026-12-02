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
| `tools/n64elf.py` | reads the matching build's MIPS ELF files (shared by the tools) |
| `tools/spike_census.py` | stage 0's compile census (diagnostics by kind, undefined symbols) |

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

## RL_CALL checker

    port/tools/rl_calls.py src/45750.c        # each module call site in the file, with its target
    port/tools/rl_calls.py --summary          # entries per object

Main-segment C spells every call into a module as a call to the trap, `func_80054530(...)`; the
real target is only in the ROM's main imports table. The tool reads that table, the global symbol
table and the module table from your ROM (never its name tables), and lists each site in the
file's object in the matching build with its function, its place among the function's trap calls,
the target by address name (`func_mNNN_XXXXX`), and a source hint (the k-th trap call in the C
body, with a check that the counts agree). **Its output is ROM-derived: never commit it.**

## Credits

- The Blast Corps port (github.com/Jrsegrist/Blast-Decorps, `blastcorps/port`, MIT, by the same
  author) is the starting point: `include/port_ultratypes.h` and `include/port_n64ptr.h` are its
  files, and `stage1/main.c` maps RDRAM as its `src/rdram.c` does. Its link layout (image base,
  absolute N64 symbols, traps for undefined functions: `port64.mk`, `tools/gensyms.py`) is the
  model for `tools/stage1.py`.
- The runlink table formats are documented in [docs/runlink.md](../docs/runlink.md).
