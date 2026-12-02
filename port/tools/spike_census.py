#!/usr/bin/env python3
"""Stage-0 port spike: compile every game C file with a host compiler and count
the diagnostics by category.

Each file is compiled once, syntax only (-fsyntax-only: nothing is written),
with the NON_MATCHING bodies selected (-DNON_MATCHING), by clang 18 for
Windows targets (the compiler the Blast Corps port's clang check uses):
x86_64-w64-mingw32 (the port's target: 64-bit pointers) and, for comparison,
i686-w64-mingw32 (32-bit pointers), so the pointer-width problems stand apart
from the rest. The matching build is not touched.

Groups: game (src/*.c), modules (src/modules/*.c), ultra (src/ultra/**.c,
the ultralib wrappers, with the library's own flags).

Usage (from the repository root):
  port/tools/spike_census.py OUTDIR [--jobs N] [--only game,modules,ultra] [--objects]
writes OUTDIR/<target>/<file>.txt (each file's diagnostics) and prints the
census: errors and warnings per category, per group and target, the files
that fail, and the most common first errors. With --objects (x86_64 only) it
compiles to OUTDIR/obj instead and prints the symbols that no object defines,
by kind: what a link of all the C would still need. Output stays in OUTDIR
(keep it out of the repository).
"""
import argparse
import collections
import concurrent.futures
import glob
import os
import re
import shutil
import subprocess

CLANG = "clang-18"
TARGETS = ["x86_64-w64-mingw32", "i686-w64-mingw32"]
COMMON = [
    "-fsyntax-only", "-std=gnu89", "-nostdinc", "-fms-extensions", "-ferror-limit=0",
    "-fno-builtin", "-Wno-unknown-pragmas", "-fdiagnostics-show-option",
    "-D_LANGUAGE_C", "-D_FINALROM", "-DNDEBUG", "-DNON_MATCHING", "-DPORT_HOST",
    "-D_MIPS_SZLONG=32", "-D_MIPS_SIM=1", "-DBUILD_VERSION=VERSION_I", '-DBUILD_VERSION_STRING="2.0I"',
    "-Wall", "-Wno-unused", "-Wno-missing-braces",
]
UL = "lib/ultralib"
GAME_INC = ["-Iinclude", "-Isrc", "-I" + UL + "/include", "-I" + UL + "/include/PR",
            "-I" + UL + "/include/compiler/modern_gcc"]
MOD_INC = ["-Iinclude/modules"] + GAME_INC
UL_INC = ["-I" + UL, "-I" + UL + "/include", "-I" + UL + "/include/PR",
          "-I" + UL + "/include/compiler/modern_gcc", "-I" + UL + "/src/libc", "-Isrc", "-Iinclude",
          "-DF3DEX_GBI_2"]

DIAG = re.compile(r"^(\S+?):(\d+):(\d+): (error|warning|fatal error): (.*?)(?: \[(-W[^\],]+)[^\]]*\])?$")


def groups(only):
    g = collections.OrderedDict()
    g["game"] = (sorted(glob.glob("src/*.c")), GAME_INC)
    g["modules"] = (sorted(glob.glob("src/modules/*.c")), MOD_INC)
    g["ultra"] = (sorted(glob.glob("src/ultra/**/*.c", recursive=True)), UL_INC)
    return collections.OrderedDict((k, v) for k, v in g.items() if k in only)


def category(sev, msg, flag):
    if flag:
        return flag
    m = msg
    m = re.sub(r"'[^']*'", "'X'", m)
    m = re.sub(r"\d+", "N", m)
    return m[:90]


def run(target, path, inc, outdir, objdir=None):
    cmd = [CLANG, "--target=" + target] + COMMON + inc + [path]
    if objdir:
        cmd[cmd.index("-fsyntax-only")] = "-c"
        cmd += ["-o", os.path.join(objdir, path.replace("/", "__") + ".o")]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    out = p.stderr
    dst = os.path.join(outdir, target, path.replace("/", "__") + ".txt")
    with open(dst, "w") as f:
        f.write(out)
    diags = []
    for line in out.splitlines():
        m = DIAG.match(line)
        if m:
            fname, ln, col, sev, msg, flag = m.groups()
            if sev == "fatal error":
                sev = "error"
            diags.append((sev, category(sev, msg, flag), fname, int(ln), msg))
    return path, p.returncode, diags


def sym_category(s):
    """What an undefined symbol is, by its name."""
    if s.startswith("func_80054530"):
        return "module trap (calls into runlink modules)"
    if re.match(r"(func|D)_m\d{3}_", s) or s.startswith("rl_m"):
        return "runlink module symbol"
    if re.match(r"func_8[0-9A-F]{7}$", s):
        return "main function without C (asm)"
    if re.match(r"(D|jtbl|bss)_8[0-9A-F]{7}", s):
        return "main data defined in asm / by address"
    if re.match(r"_*os|__os|_*osVi|__ll|__ull|__d_|__f_", s):
        return "libultra (asm or platform)"
    if s.endswith(("ROM_START", "ROM_END", "TextStart", "TextEnd", "DataStart", "DataEnd")) or "_START" in s \
            or "_END" in s:
        return "linker / ROM layout symbol"
    if s.startswith("__include_asm_") or s.startswith("__"):
        return "compiler / runtime"
    return "other named symbol"


def undefined_census(objdir, results):
    defined, undefined = set(), collections.Counter()
    nm = "llvm-nm-18" if shutil.which("llvm-nm-18") else "x86_64-w64-mingw32-nm"
    for o in sorted(glob.glob(os.path.join(objdir, "*.o"))):
        out = subprocess.run([nm, o], capture_output=True, text=True).stdout
        for line in out.splitlines():
            parts = line.split()
            if len(parts) == 2 and parts[0] == "U":
                undefined[parts[1]] += 1
            elif len(parts) == 3 and parts[1] not in ("U", "u"):
                defined.add(parts[2])
    missing = {s: n for s, n in undefined.items() if s not in defined}
    nobj = len(glob.glob(os.path.join(objdir, "*.o")))
    print("objects: %d of %d files compiled" % (nobj, len(results)))
    print("undefined symbols after linking every object: %d distinct (%d references)" % (
        len(missing), sum(missing.values())))
    # The project's alias lists: names.txt (func_X = name) and undefined_syms
    # (name = other; or name = 0xADDR;).
    alias = collections.defaultdict(set)
    addr = {}
    for fn in ("names.txt", "undefined_syms.us.txt"):
        if not os.path.exists(fn):
            continue
        for line in open(fn):
            m = re.match(r"^\s*(\w+)\s*=\s*(\w+)\s*;?", line)
            if not m:
                continue
            a, b = m.groups()
            if b.startswith("0x"):
                addr[a] = int(b, 16)
            else:
                alias[a].add(b)
                alias[b].add(a)
    cat = collections.defaultdict(list)
    for s in missing:
        if any(t in defined for t in alias.get(s, ())):
            cat["defined in C under another name (alias list)"].append(s)
            continue
        named = [t for t in alias.get(s, ()) if re.match(r"(func|D)_8[0-9A-F]{7}$", t)]
        if s not in addr and named:
            a = int(named[0][-8:], 16)
            addr[s] = a
        if s in addr:
            a = addr[s]
            if 0x80000400 <= a < 0x800A0660:
                cat["main text address: asm function or microcode (named)"].append(s)
            elif 0x800A0660 <= a < 0x80400000:
                cat["main data defined in asm / by address"].append(s)
            else:
                cat["fixed address outside main (%s)" % ("low memory" if a < 0x80000400 else "other")].append(s)
            continue
        cat[sym_category(s)].append(s)
    for k, v in sorted(cat.items(), key=lambda kv: -len(kv[1])):
        print("  %5d  %s   e.g. %s" % (len(v), k, ", ".join(sorted(v, key=lambda s: -missing[s])[:6])))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("outdir")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--only", default="game,modules,ultra")
    ap.add_argument("--objects", action="store_true",
                    help="x86_64 only: compile to objects (OUTDIR/obj) and print the undefined-symbol census")
    args = ap.parse_args()
    only = args.only.split(",")
    targets = TARGETS[:1] if args.objects else TARGETS
    objdir = os.path.join(args.outdir, "obj") if args.objects else None
    for t in targets:
        os.makedirs(os.path.join(args.outdir, t), exist_ok=True)
    if objdir:
        os.makedirs(objdir, exist_ok=True)
    gs = groups(only)
    jobs = []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
        for t in targets:
            for gname, (files, inc) in gs.items():
                for f in files:
                    jobs.append((t, gname, ex.submit(run, t, f, inc, args.outdir, objdir)))
        results = [(t, g, fut.result()) for t, g, fut in jobs]
    if objdir:
        undefined_census(objdir, results)
        return

    for t in TARGETS:
        print("=" * 78)
        print("target %s" % t)
        for gname in gs:
            rs = [r for tt, g, r in results if tt == t and g == gname]
            fail = [r for r in rs if r[1] != 0]
            ne = sum(1 for r in rs for d in r[2] if d[0] == "error")
            nw = sum(1 for r in rs for d in r[2] if d[0] == "warning")
            ue = len({(d[2], d[3], d[4]) for r in rs for d in r[2] if d[0] == "error"})
            uw = len({(d[2], d[3], d[4]) for r in rs for d in r[2] if d[0] == "warning"})
            print("-- %s: %d files, %d fail, %d errors (%d distinct sites), %d warnings (%d distinct)" % (
                gname, len(rs), len(fail), ne, ue, nw, uw))
            for sev in ("error", "warning"):
                c = collections.Counter(d[1] for r in rs for d in r[2] if d[0] == sev)
                if c:
                    print("   %ss by category:" % sev)
                    for k, v in c.most_common(25):
                        print("     %6d  %s" % (v, k))
            if fail:
                ferr = collections.Counter()
                for r in fail:
                    first = next(d for d in r[2] if d[0] == "error") if any(d[0] == "error" for d in r[2]) else None
                    if first:
                        ferr[first[1]] += 1
                print("   first error per failing file, by category:")
                for k, v in ferr.most_common(12):
                    print("     %6d  %s" % (v, k))
                worst = sorted(fail, key=lambda r: -sum(1 for d in r[2] if d[0] == "error"))[:12]
                print("   files with the most errors: " + ", ".join(
                    "%s(%d)" % (os.path.basename(r[0]), sum(1 for d in r[2] if d[0] == "error")) for r in worst))
        # where the errors are reported (headers vs sources)
        where = collections.Counter()
        for tt, g, r in results:
            if tt != t:
                continue
            for d in r[2]:
                if d[0] == "error":
                    where[d[2] if not d[2].endswith(".c") else "(the .c files)"] += 1
        print("-- errors by reporting file (headers named): " + ", ".join(
            "%s:%d" % kv for kv in where.most_common(10)))


if __name__ == "__main__":
    main()
