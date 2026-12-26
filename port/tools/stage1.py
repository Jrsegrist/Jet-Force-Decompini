#!/usr/bin/env python3
"""Stage 1 of the port (docs/port.md): a headless clang x86_64 link of every
game, module and libultra C file, run to the first symbol nothing defines.

Steps (all output under OUTDIR, default build/port/stage1, outside git):

1. compile: every src/*.c, src/modules/*.c and src/ultra/**/*.c with clang 18
   for x86_64-w64-mingw32, -DNON_MATCHING -DPORT_HOST, port/include/
   port_prelude.h forced in (host types, INCLUDE_ASM / INCLUDE_RODATA).  A file
   that fails is compiled again with the known type errors downgraded to
   warnings (--relax, the default) and listed: those are the src/ fixes its
   owners make (scratchpad notes); with --strict it stays out of the link.
2. probe link: the objects and the host side (port/stage1/main.c) linked
   without stubs; the linker's "undefined reference" list is exactly what the
   C doesn't define (the mingw libraries supply what they can).
3. stubs: each undefined name is resolved from the matching build
   (build/jfg.us.elf and the module objects build/src/modules/mNNN.o, read
   here; nothing from the ROM):
   - another name for something the C defines (same address in the ELF: the
     names.txt and undefined_syms aliases): an alias;
   - code (a function symbol, or an address in an executable section): a trap
     that prints its own name (stubs.c, stage1_stub_hit);
   - main-segment data at an N64 address (from the ELF, or from a D_8XXXXXXX
     name): an absolute symbol at that address in the RDRAM the host side
     maps at 0x80000000 (stage 2 loads the data image there; for now it is
     zero); a ROM offset the code only takes the address of is absolute too;
   - a module's code or data by its image offset (func_/D_/rl_mNNN_XXXXX,
     with the module sizes from build/runlink/modules.map): code is a trap,
     data a name at its offset in one zero array per module image;
   - anything else: a zero array of its own (listed as unknown).
   Written to stubs.c and abs.ld (a linker script of assignments).
4. link: OUTDIR/jfg_stage1.exe (image base 0x40000000, no ASLR, no
   relocations: RIP-relative code reaches RDRAM and every host address stays
   below 4 GB, as in the Blast Corps port's port64.mk).
5. run (--run): the exe under `timeout`, its output in OUTDIR/run.txt, and
   the first stub's caller resolved with addr2line.

Usage (from the repository root, after `make`):
  port/tools/stage1.py [--out OUTDIR] [--jobs N] [--strict] [--run] [--timeout S]
"""
import argparse
import collections
import concurrent.futures
import glob
import os
import re
import subprocess
import sys

from n64elf import Elf, is_exec

CLANG = "clang-18"
TARGET = "x86_64-w64-mingw32"
GCC = "x86_64-w64-mingw32-gcc"
NM = "llvm-nm-18"
ADDR2LINE = "x86_64-w64-mingw32-addr2line"
UL = "lib/ultralib"

# Float maths as the N64's FPU does it (round 99, docs/port.md stage 3p): every float operation rounded to single
# precision on its own.  The i686 target's default is x87, which keeps intermediates in 80-bit registers and rounds
# them only when stored; SSE scalar maths rounds each operation to its type (float to 32 bits, double to 64:
# FLT_EVAL_METHOD 0, which port_prelude.h checks).  No contraction into fused multiply-adds (the R4300 has none),
# and no -ffast-math.  Every compile of game code (stages 1 and 2, the platform layer, port/game, host.c and the
# generated tables) takes these from here.
FP_FLAGS = ["-msse2", "-mfpmath=sse", "-ffp-contract=off"]
COMMON = [
    "-c", "--target=" + TARGET, "-std=gnu89", "-nostdinc", "-fms-extensions", "-mno-ms-bitfields",
    "-fno-builtin", "-fcommon", "-O1", "-g", "-fwrapv", "-fno-strict-aliasing",
    "-fno-optimize-sibling-calls", "-fno-inline-functions", "-fno-auto-import"] + FP_FLAGS + [
    "-Xclang", "-disable-lifetime-markers", "-w", "-ferror-limit=50",
    "-Iport/include", "-include", "port_prelude.h",
    "-D_LANGUAGE_C", "-D_FINALROM", "-DNDEBUG", "-DNON_MATCHING", "-DPORT_HOST", "-DPORT_N64PTR_HOST",
    "-D_MIPS_SZLONG=32", "-D_MIPS_SIM=1", "-DBUILD_VERSION=VERSION_I", '-DBUILD_VERSION_STRING="2.0I"',
]
# -disable-lifetime-markers: IDO gives every block's locals their own frame slots for the whole function, and the
# C relies on it in places (func_m003_07E88 spawns from a block-scoped entry after its block). Without lifetime
# markers clang keeps such a local's storage, and the stores to it, for the whole function too (round 97).
# The errors the stage-0 census found in the sources (int <-> pointer
# assignments, a bare `return;` in an int function, implicit declarations),
# as warnings: stage 1 still links those files; the src/ fixes remove the need.
RELAX = ["-Wno-error=int-conversion", "-Wno-error=return-type", "-Wno-error=return-mismatch",
         "-Wno-error=implicit-function-declaration", "-Wno-error=incompatible-pointer-types",
         "-Wno-error=incompatible-function-pointer-types", "-Wno-unknown-warning-option"]
GAME_INC = ["-Iinclude", "-Isrc", "-I" + UL + "/include", "-I" + UL + "/include/PR",
            "-I" + UL + "/include/compiler/modern_gcc"]
MOD_INC = ["-Iinclude/modules"] + GAME_INC
UL_INC = ["-I" + UL, "-I" + UL + "/include", "-I" + UL + "/include/PR",
          "-I" + UL + "/include/compiler/modern_gcc", "-I" + UL + "/src/libc", "-Isrc", "-Iinclude",
          "-DF3DEX_GBI_2"]
HOST_CFLAGS = ["--target=" + TARGET, "-c", "-O1", "-g", "-Wall"] + FP_FLAGS
LDFLAGS = ["-Wl,--image-base,0x40000000", "-Wl,--disable-dynamicbase", "-Wl,--disable-high-entropy-va",
           "-Wl,--disable-reloc-section"]

MAIN_TEXT = (0x80000400, 0x800A0660)
RDRAM = (0x80000000, 0x80800000)
# RIP-relative reach from the image (base 0x40000000) for an absolute symbol
ABS_REACH = 0xC0000000
UNKNOWN_SIZE = 0x1000


def groups():
    return [("game", sorted(glob.glob("src/*.c")), GAME_INC),
            ("modules", sorted(glob.glob("src/modules/*.c")), MOD_INC),
            ("ultra", sorted(glob.glob("src/ultra/**/*.c", recursive=True)), UL_INC)]


def objname(out, path):
    return os.path.join(out, "obj", path.replace("/", "__")[:-2] + ".o")


def compile_one(out, path, inc, relax):
    o = objname(out, path)
    cmd = [CLANG] + COMMON + inc + [path, "-o", o]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    if p.returncode == 0:
        return path, o, "ok", ""
    first = p.stderr
    if not relax:
        return path, None, "fail", first
    p2 = subprocess.run(cmd[:1] + RELAX + cmd[1:], capture_output=True, text=True, timeout=600)
    if p2.returncode == 0:
        return path, o, "relaxed", first
    return path, None, "fail", p2.stderr


# ---- steps ---------------------------------------------------------------------------------------

def nm_symbols(objs):
    """(defined names, Counter of undefined names) over the host objects."""
    defined, undefined = set(), collections.Counter()
    for i in range(0, len(objs), 200):
        out = subprocess.run([NM, "--no-sort"] + objs[i:i + 200], capture_output=True, text=True).stdout
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 2 and parts[0] in ("U", "w"):
                undefined[parts[1]] += 1
            elif len(parts) == 3 and parts[1] not in ("U", "w"):
                defined.add(parts[2])
    return defined, undefined


def link(out, objs, extra, mapfile=None):
    rsp = os.path.join(out, "link.rsp")
    with open(rsp, "w") as f:
        for o in objs + extra:
            f.write(o + "\n")
    cmd = [GCC, "-o", os.path.join(out, "jfg_stage1.exe"), "@" + rsp] + LDFLAGS
    if mapfile:
        cmd.append("-Wl,-Map=" + mapfile)
    return subprocess.run(cmd, capture_output=True, text=True)


UNDEF = re.compile(r"undefined reference to `([^']+)'")
MULTI = re.compile(r"multiple definition of `([^']+)'")


def read_modmap(path):
    """build/runlink/modules.map: module -> (text, data, bss) sizes."""
    mm = {}
    for line in open(path):
        p = line.split()
        if len(p) >= 5 and re.match(r"m\d{3}$", p[0]):
            mm[p[0]] = (int(p[2], 16), int(p[3], 16), int(p[4], 16))
    return mm


def resolve(out, undefined, native, elf, modmap):
    """Decide each undefined name; write stubs.c and abs.ld; return the decisions."""
    by_name = {}
    addr_native = {}
    for s in elf.symbols:
        if s["name"] in by_name and by_name[s["name"]]["shndx"] != 0:
            continue
        by_name[s["name"]] = s
    for s in elf.symbols:
        if s["name"] in native and s["shndx"] != 0:
            addr_native.setdefault(s["value"], s["name"])

    dec = collections.OrderedDict()
    blobs = collections.OrderedDict()   # module -> image size (text + data + bss)
    for name in sorted(undefined):
        s = by_name.get(name)
        if s is not None and s["shndx"] != 0:
            sec = elf.section_of(s)
            a = s["value"]
            if a in addr_native and addr_native[a] != name:
                dec[name] = ("alias", addr_native[a])
            elif s["type"] == 2 or is_exec(sec) or (s["shndx"] == 0xFFF1 and MAIN_TEXT[0] <= a < MAIN_TEXT[1]):
                dec[name] = ("trap", "0x%08X" % a)
            elif a < ABS_REACH:
                # N64 RAM, or a ROM offset the code only takes the address of (D_A0838,
                # __ASSETS_LUT_START): the symbol's value is that number, as on the N64
                dec[name] = ("abs", a)
            else:
                dec[name] = ("array", UNKNOWN_SIZE, "address 0x%08X out of reach" % a)
            continue
        m = re.match(r"D_(8[0-9A-F]{7})$", name)
        if m and RDRAM[0] <= int(m.group(1), 16) < RDRAM[1]:
            dec[name] = ("abs", int(m.group(1), 16))   # main data by address, no label in the ELF
            continue
        m = re.match(r"(?:func|D|rl)_m(\d{3})_([0-9A-F]{5})$", name)
        if m and "m" + m.group(1) in modmap:
            # a module's own code or data by its offset in the module image (docs/runlink.md)
            mod, off = "m" + m.group(1), int(m.group(2), 16)
            text, data, bss = modmap[mod]
            if off < text:
                dec[name] = ("trap", "%s image+0x%X (.text)" % (mod, off))
            elif off <= text + data + bss:
                blobs[mod] = text + data + bss
                dec[name] = ("blob", mod, off)
            else:
                dec[name] = ("array", UNKNOWN_SIZE, "%s offset 0x%X past its image" % (mod, off))
            continue
        if re.match(r"func_", name) or name.startswith("__os") or name.startswith("os"):
            dec[name] = ("trap", "by name")
        else:
            dec[name] = ("array", UNKNOWN_SIZE, "unknown")

    with open(os.path.join(out, "stubs.c"), "w") as f:
        f.write("/* generated by port/tools/stage1.py: every symbol the C doesn't define */\n")
        f.write("void stage1_stub_hit(const char *name, void *ret);\n")
        f.write("#define TRAP(n) __attribute__((noinline)) void n(void) "
                "{ stage1_stub_hit(#n, __builtin_return_address(0)); }\n")
        for mod, size in blobs.items():
            f.write("__attribute__((aligned(16))) unsigned char stage1_%s_image[0x%X];\n" % (mod, max(size, 16)))
        for name, d in dec.items():
            if d[0] == "trap":
                f.write("TRAP(%s) /* %s */\n" % (name, d[1]))
            elif d[0] == "array":
                f.write("__attribute__((aligned(16))) unsigned char %s[0x%X]; /* %s */\n" % (name, d[1], d[2]))
    with open(os.path.join(out, "abs.ld"), "w") as f:
        f.write("/* generated by port/tools/stage1.py */\n")
        for name, d in dec.items():
            if d[0] == "alias":
                f.write("%s = %s;\n" % (name, d[1]))
            elif d[0] == "abs":
                f.write("%s = 0x%08X;\n" % (name, d[1]))
            elif d[0] == "blob":
                f.write("%s = stage1_%s_image + 0x%X;\n" % (name, d[1], d[2]))
    return dec


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default="build/port/stage1")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--strict", action="store_true", help="leave files that need --relax out of the link")
    ap.add_argument("--run", action="store_true", help="run the exe to its first stub")
    ap.add_argument("--timeout", type=int, default=60)
    args = ap.parse_args()
    out = args.out
    os.makedirs(os.path.join(out, "obj"), exist_ok=True)
    if not os.path.exists("build/jfg.us.elf"):
        sys.exit("stage1: build/jfg.us.elf is missing: run `make` first")

    # 1. compile
    jobs = []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
        for gname, files, inc in groups():
            for p in files:
                jobs.append((gname, ex.submit(compile_one, out, p, inc, not args.strict)))
        res = [(g, j.result()) for g, j in jobs]
    objs, relaxed, failed = [], [], []
    with open(os.path.join(out, "compile.txt"), "w") as f:
        for g, (path, o, status, err) in res:
            f.write("== %s %s %s\n%s" % (g, path, status, err))
            if o:
                objs.append(o)
            if status == "relaxed":
                relaxed.append(path)
            elif status == "fail":
                failed.append(path)
    cnt = collections.Counter(g for g, _ in res)
    print("compile: %d files (%s), %d objects, %d relaxed, %d failed" % (
        len(res), ", ".join("%s %d" % kv for kv in cnt.items()), len(objs), len(relaxed), len(failed)))
    for p in relaxed:
        print("  relaxed (type errors as warnings): " + p)
    for p in failed:
        print("  FAILED: " + p)

    host = os.path.join(out, "main.o")
    p = subprocess.run([CLANG] + HOST_CFLAGS + ["port/stage1/main.c", "-o", host], capture_output=True, text=True)
    if p.returncode:
        sys.exit("stage1: host side: " + p.stderr)

    # 2. probe link
    native, undef_refs = nm_symbols(objs)
    p = link(out, objs + [host], [])
    with open(os.path.join(out, "probe_link.txt"), "w") as f:
        f.write(p.stderr)
    missing = set(UNDEF.findall(p.stderr))
    multi = sorted(set(MULTI.findall(p.stderr)))
    print("probe link: %d names undefined (%d undefined in the objects by nm), %d defined twice" % (
        len(missing), len([s for s in undef_refs if s not in native]), len(multi)))
    for m in multi[:40]:
        print("  multiple definition: " + m)

    # 3. stubs
    elf = Elf("build/jfg.us.elf")
    dec = resolve(out, missing, native, elf, read_modmap("build/runlink/modules.map"))
    kinds = collections.Counter(d[0] for d in dec.values())
    print("stubs: " + ", ".join("%s %d" % kv for kv in sorted(kinds.items())))
    with open(os.path.join(out, "stubs.txt"), "w") as f:
        for name, d in dec.items():
            f.write("%-32s %s\n" % (name, " ".join(str(x) for x in d)))
    unknown = [n for n, d in dec.items() if d[0] == "array"]
    if unknown:
        print("  zero arrays (no address known): %d, e.g. %s" % (len(unknown), ", ".join(unknown[:8])))
    stubo = os.path.join(out, "stubs.o")
    p = subprocess.run([CLANG, "--target=" + TARGET, "-c", "-O1", "-g", "-w", "-fno-builtin"] + FP_FLAGS +
                       [os.path.join(out, "stubs.c"), "-o", stubo], capture_output=True, text=True)
    if p.returncode:
        sys.exit("stage1: stubs.c: " + p.stderr[:4000])

    # 4. link
    mapfile = os.path.join(out, "jfg_stage1.map")
    p = link(out, objs + [host, stubo], [os.path.join(out, "abs.ld")], mapfile)
    with open(os.path.join(out, "link.txt"), "w") as f:
        f.write(p.stderr)
    if p.returncode:
        print("link: FAILED (%s)" % os.path.join(out, "link.txt"))
        print("\n".join(p.stderr.splitlines()[:30]))
        sys.exit(1)
    exe = os.path.join(out, "jfg_stage1.exe")
    print("link: %s (%d bytes)" % (exe, os.path.getsize(exe)))

    # 5. run
    if args.run:
        try:
            r = subprocess.run(["timeout", str(args.timeout), "./" + exe if not exe.startswith("/") else exe],
                               capture_output=True, text=True, timeout=args.timeout + 30)
            text = r.stdout + r.stderr
            rc = r.returncode
        except subprocess.TimeoutExpired:
            text, rc = "(timed out)\n", -1
        with open(os.path.join(out, "run.txt"), "w") as f:
            f.write(text)
        print("run: exit %d" % rc)
        print("\n".join(text.splitlines()[-12:]))
        m = re.search(r"returning to (?:0x)?([0-9A-Fa-f]+)", text) or re.search(r" at (?:0x)?([0-9A-Fa-f]+)", text)
        if m:
            a = int(m.group(1), 16)
            for addr in (a - 1, a):
                q = subprocess.run([ADDR2LINE, "-f", "-i", "-e", exe, "0x%x" % addr], capture_output=True, text=True)
                print("  at 0x%x: %s" % (addr, " | ".join(q.stdout.split("\n"))))


if __name__ == "__main__":
    main()
