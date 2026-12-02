#!/usr/bin/env python3
"""The RL_CALL checker: where each module call in a main-segment C file goes.

Main-segment C calls into the runlink modules through the trap
(`func_80054530(...)`, docs/runlink.md): the real target is not in the
source, only in the ROM's main imports table, keyed by the call site's
address.  This tool reads that table (and the global symbol and module
tables) from YOUR ROM, locally, and lists every entry whose site falls in the
given C file's object in the matching build (build/jfg.us.elf and its map),
with the module function it is sent to, named by address (func_mNNN_XXXXX:
module NNN, offset XXXXX in its image, as the rest of the project names it).

  - jal sites (R_MIPS_26) are checked to be `jal func_80054530` in the build;
  - each is given its function and its place among that function's calls to
    the trap, with a source hint: the line of the k-th `func_80054530` in the
    function's C body (a hint only: IDO keeps call order in practice, but a
    NON_MATCHING body need not, and the count is checked: COUNT MISMATCH);
  - code pointers in .data (R_MIPS_32, kind 3: counted from main's data
    start) and %hi/%lo pairs are listed too.

Stage 2 (docs/port.md) turns this into source annotations (RL_CALL); the tool
will then compare each annotation with the table.  Not yet.

ITS OUTPUT IS ROM-DERIVED: print it to the terminal or a scratch folder
outside the repository; never commit it.  The ROM's name tables are never
read.

Usage (from the repository root, after `make`):
  port/tools/rl_calls.py [--rom baserom.us.z64] FILE.c [FILE.c ...]
  port/tools/rl_calls.py --summary          (counts per main-segment object)
  (an assembly object from --summary can be named too: asm/data/data_A7410.data)
"""
import argparse
import collections
import hashlib
import os
import re
import struct
import sys

from n64elf import Elf

# ROM layout (US 1.0; docs/runlink.md)
IMPORTS = 0x1ECF220     # u32 count, then 8-byte entries
SYMTAB = 0x1ED0270      # u32 per symbol: module << 20 | offset
NSYMS = 2372
MODTAB = 0x1ED2780      # 0x20 per module
NMODS = 157
MAIN_TEXT = 0x80000450  # import sites and module-0 symbols count from here
MAIN_DATA = 0x800A0660  # modules 4093/4094
MAIN_BSS = 0x800B0B50   # module 4095
TRAP = 0x80054530
SHA1_US10 = "493ced9008dbe932d6e91179b68e8630cf23a023"
RTYPE = {2: "R_MIPS_32", 4: "R_MIPS_26", 5: "R_MIPS_HI16", 6: "R_MIPS_LO16"}


def load_rom(path):
    d = bytearray(open(path, "rb").read())
    m = bytes(d[:4])
    if m == b"\x37\x80\x40\x12":            # .v64
        d[0::2], d[1::2] = d[1::2], d[0::2]
    elif m == b"\x40\x12\x37\x80":          # .n64
        for i in range(0, len(d) - 3, 4):
            d[i:i + 4] = d[i:i + 4][::-1]
    elif m != b"\x80\x37\x12\x40":
        sys.exit("rl_calls: %s is not an N64 ROM image" % path)
    if hashlib.sha1(d).hexdigest() != SHA1_US10:
        print("rl_calls: WARNING: %s is not Jet Force Gemini (USA) 1.0 (SHA-1 differs); the table offsets are "
              "that ROM's" % path, file=sys.stderr)
    return bytes(d)


def be32(d, o):
    return struct.unpack_from(">I", d, o)[0]


def rom_tables(rom):
    n = be32(rom, IMPORTS)
    if not 0 < n < 0x10000:
        sys.exit("rl_calls: the imports table count (%d) is not plausible" % n)
    imports = []
    for i in range(n):
        word, info = struct.unpack_from(">II", rom, IMPORTS + 4 + 8 * i)
        imports.append({"word": word, "offset": info >> 8, "type": (info >> 4) & 15, "kind": info & 15})
    syms = [be32(rom, SYMTAB + 4 * i) for i in range(NSYMS)]
    text_size = {m: be32(rom, MODTAB + 0x20 * (m - 1) + 8) for m in range(1, NMODS + 1)}
    return imports, syms, text_size


def site(e):
    """The patched address: from main's text start, or for kind 3 from its data start (runlink_reloc's
    `type == 3` branch in src/51AD0.c: the section base D_800FEAB8[2], gMusicPlayer = 0x800A0660)."""
    return (MAIN_DATA if e["kind"] == 3 else MAIN_TEXT) + e["offset"]


def target_name(sym, text_size):
    mod, off = sym >> 20, sym & 0xFFFFF
    if 1 <= mod <= NMODS:
        return ("func_m%03d_%05X" if off < text_size[mod] else "D_m%03d_%05X") % (mod, off)
    if mod == 0:
        return "func_%08X" % (MAIN_TEXT + off)
    if mod in (4093, 4094):
        return "D_%08X" % (MAIN_DATA + off)
    if mod == 4095:
        return "D_%08X" % (MAIN_BSS + off)
    return "(module %d offset 0x%X)" % (mod, off)


SECLINE = re.compile(r"^ \.(text|data|rodata|bss)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+build/(\S+)\.o\s*$")


def map_ranges(mapfile):
    """object (src/X) -> list of (section, start, end) from the matching build's map."""
    r = collections.defaultdict(list)
    for line in open(mapfile):
        m = SECLINE.match(line)
        if m:
            sec, a, n, obj = m.group(1), int(m.group(2), 16), int(m.group(3), 16), m.group(4)
            if n:
                r[obj].append((sec, a, a + n))
    return r


def functions_in(elf, lo, hi):
    """(address, [names]) of the code symbols in [lo, hi), sorted."""
    by = collections.defaultdict(list)
    for s in elf.symbols:
        sec = elf.section_of(s)
        # code symbols, and the alias files' absolute names inside the object's text
        # (`rain_update = 0x8005c040`: an INCLUDE_ASM function whose label is local)
        if (sec is None or not (sec["flags"] & 4)) and s["shndx"] != 0xFFF1:
            continue
        if lo <= s["value"] < hi and (s["type"] == 2 or s["bind"] == 1) and not s["name"].startswith((".", "L")) \
                and not s["name"].endswith(".NON_MATCHING"):
            if s["name"] not in by[s["value"]]:
                by[s["value"]].append(s["name"])
    for a in by:   # a C name first, then the address name
        by[a].sort(key=lambda n: (n.startswith("func_"), n))
    return sorted(by.items())


def c_bodies(path):
    """name -> (first line, [(line number, text)]) of each function definition in the C file."""
    lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
    out = {}
    defn = re.compile(r"^(?![#/*\s])(?!typedef\b)(?!extern\b)(?!struct\b)(?!union\b)(?!enum\b)"
                      r"(?!INCLUDE_)[^;=(]*?\b(\w+)\s*\(")
    def code(t):
        return re.sub(r"/\*.*?\*/", "", t.split("//")[0]).rstrip()

    i = 0
    while i < len(lines):
        m = defn.match(lines[i])
        if m and not code(lines[i]).endswith((";", ",")) and m.group(1) not in ("if", "while", "for", "switch"):
            name = m.group(1)
            j = i
            while j < min(i + 6, len(lines)) and "{" not in code(lines[j]) and not code(lines[j]).endswith(";") \
                    and (j == i or code(lines[j])):
                j += 1
            if j < min(i + 6, len(lines)) and "{" in code(lines[j]):
                k = j
                while k < len(lines) and lines[k].rstrip() != "}":
                    k += 1
                out.setdefault(name, (i + 1, [(n + 1, lines[n]) for n in range(j, min(k + 1, len(lines)))]))
                i = k
        i += 1
    return out


def trap_uses(body):
    hits = []
    for n, t in body:
        code = re.sub(r"/\*.*?\*/", "", t.split("//")[0])
        # a call: the trap's name (or a typed alias of it, func_80054530_xxx), then `(`,
        # directly or through a cast: `((T) func_80054530)(...)`
        for _ in re.finditer(r"\bfunc_80054530\w*\s*\)?\s*\(", code):
            hits.append((n, t.strip()))
    return hits


def report(path, elf, ranges, imports, syms, text_size, out):
    obj = path[:-2] if path.endswith(".c") else path
    if obj not in ranges and "src/" + os.path.basename(obj) in ranges:
        obj = "src/" + os.path.basename(obj)
    if obj not in ranges:
        out.append("%s: not in the matching build's map (a module or library file?)" % path)
        return None
    secs = ranges[obj]
    text = [(a, b) for s, a, b in secs if s == "text"]
    sites = []
    for e in imports:
        addr = site(e)
        sec = next((s for s, a, b in secs if a <= addr < b), None)
        if sec:
            sites.append((addr, sec, e))
    sites.sort(key=lambda t: t[0])
    out.append("== %s: %d entries in its sections (%s)" % (
        path, len(sites), ", ".join("%s %08X-%08X" % s for s in secs)))
    bodies = c_bodies(path) if os.path.exists(path) else {}
    funcs = []
    for a, b in text:
        funcs += functions_in(elf, a, b)
    per_func = collections.OrderedDict()
    others = []
    bad = 0
    for addr, sec, e in sites:
        tgt = target_name(syms[e["word"]], text_size) if e["kind"] in (0, 3) and e["word"] < len(syms) \
            else "(kind %d word 0x%X)" % (e["kind"], e["word"])
        if sec == "text" and e["type"] == 4:
            w = elf.word(addr)
            ok = w is not None and (w >> 26) == 3 and ((w & 0x3FFFFFF) << 2 | (addr & 0xF0000000)) == TRAP
            if not ok:
                bad += 1
            f = None
            for fa, names in funcs:
                if fa <= addr:
                    f = (fa, names)
            key = f if f else (0, ["?"])
            per_func.setdefault(key[0], (key[1], []))[1].append((addr, tgt, ok))
        else:
            others.append((addr, sec, e, tgt))
    for fa, (names, calls) in per_func.items():
        body = None
        for n in names:
            if n in bodies:
                body = bodies[n]
                break
        uses = trap_uses(body[1]) if body else []
        note = ""
        if body is None:
            note = "  (no C body found: assembly only)"
        elif len(uses) != len(calls):
            note = "  COUNT MISMATCH: %d calls in the C body, %d sites" % (len(uses), len(calls))
        out.append("  %s (%s) at %08X: %d module call(s)%s" % (
            names[0], ", ".join(names[1:]) or "-", fa, len(calls), note))
        for k, (addr, tgt, ok) in enumerate(calls):
            hint = ""
            if k < len(uses) and len(uses) == len(calls):
                hint = "  %s:%d  %s" % (os.path.basename(path), uses[k][0], uses[k][1][:70])
            out.append("    %08X +0x%-4X #%-2d -> %-18s%s%s" % (
                addr, addr - fa, k + 1, tgt, "" if ok else "  NOT jal func_80054530 in the build", hint))
    for addr, sec, e, tgt in others:
        w = elf.word(addr)
        out.append("  %s %08X %-11s kind %d -> %s%s" % (sec, addr, RTYPE.get(e["type"], str(e["type"])), e["kind"],
                                                       tgt, "  (word in the build: %08X)" % w if w is not None
                                                       else ""))
    if bad:
        out.append("  WARNING: %d jal entries are not `jal func_80054530` in the build (wrong text base?)" % bad)
    return len(sites)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("files", nargs="*")
    ap.add_argument("--rom", default="baserom.us.z64")
    ap.add_argument("--elf", default="build/jfg.us.elf")
    ap.add_argument("--map", default="build/jfg.us.map")
    ap.add_argument("--summary", action="store_true", help="entry counts per main-segment object")
    args = ap.parse_args()
    if not args.files and not args.summary:
        ap.error("name a C file, or --summary")
    rom = load_rom(args.rom)
    imports, syms, text_size = rom_tables(rom)
    elf = Elf(args.elf)
    ranges = map_ranges(args.map)
    if args.summary:
        cnt = collections.Counter()
        outside = 0
        for e in imports:
            addr = site(e)
            hit = [o for o, secs in ranges.items() if any(a <= addr < b for s, a, b in secs)]
            if hit:
                cnt[(hit[0], e["type"])] += 1
            else:
                outside += 1
        objs = sorted({o for o, t in cnt})
        print("%d import entries; %d outside any mapped object" % (len(imports), outside))
        for o in objs:
            print("  %-28s %s" % (o + ".c" if o.startswith("src/") else o + " (assembly)",
                                  ", ".join("%s %d" % (RTYPE.get(t, t), cnt[(o, t)])
                                                     for t in sorted({t for oo, t in cnt if oo == o}))))
        return
    out = []
    for f in args.files:
        report(f, elf, ranges, imports, syms, text_size, out)
    print("\n".join(out))


if __name__ == "__main__":
    main()
