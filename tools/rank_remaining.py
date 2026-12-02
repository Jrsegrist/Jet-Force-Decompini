#!/usr/bin/env python3
"""rank_remaining.py: every function that does not match yet, ranked easiest first.

A function is "remaining" when the build takes it from assembly: an INCLUDE_ASM
line (with or without a NON_MATCHING C body) or a raw `asm` segment of the yaml.
The list is the one tools/progress.py counts as not decompiled (main segment
from build/jfg.us.elf and its map, modules from build/runlink/modules.map).

Each NON_MATCHING body is measured with tools/ccs_side.py --summary (the body
installed alone; with --nm, the whole file compiled -DNON_MATCHING, as a
fallback when the body does not compile alone): our length in words, our frame
and the ROM's, the positional diffs and the aligned rows that differ. No new
differ: the numbers are ccs_side's.

Ranking rule (the table is printed in this order):
  1. NON_MATCHING bodies at the ROM's length, by aligned rows that differ,
     then by ROM size (smallest first);
  2. NON_MATCHING bodies of another length, by length difference, then rows;
  3. functions with no C at all, by ROM size (smallest first);
  4. bodies that could not be measured (compile error), by ROM size;
  5. hand-written assembly (an NM body or comment that says "hand-written",
     or a raw asm segment of the yaml): never matchable, by ROM size.
Bands (printed at the end): NM rows 0, 1-5, 6-20, 21-100, over 100, and no C.

The table has names, sizes and counts only (no ROM bytes or disassembly).

Usage: tools/rank_remaining.py OUT.txt [-j N] [--only REGEX] [--no-measure]
Needs a built tree (`make`) and `make extract`.
"""
import argparse
import os
import queue
import re
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import progress as P  # noqa: E402

DEF_RE = re.compile(r"^[A-Za-z_][^;{}()\n=]*?\b(\w+)\s*\([^;{}]*?\)\s*\{", re.M)
INC_RE = re.compile(r'^\s*INCLUDE_ASM\(\s*"[^"]*"\s*,\s*(\w+)\s*\)', re.M)
SUM_RE = re.compile(r"words: object (\d+), ROM (\d+); frame object 0x([0-9A-F]+), ROM 0x([0-9A-F]+); "
                    r"positional diffs (\d+); aligned rows that differ (\d+)")
HW = "hand-written"


class Func:
    def __init__(self, name, seg, src, words):
        self.name, self.seg, self.src, self.words = name, seg, src, words
        self.kind = "noC"      # NM, noC, asm (raw segment)
        self.hw = False
        self.ours = self.frame = self.rframe = self.pos = self.rows = None
        self.how = ""
        self.err = ""
        self.cname = None      # the C name of an NM body that defines FUNC under another name


def strip_comments(t):
    t = re.sub(r"/\*.*?\*/", "", t, flags=re.S)
    return re.sub(r"//[^\n]*", "", t)


def main_funcs():
    os.chdir(ROOT)
    elf, mapfile = "build/jfg.us.elf", "build/jfg.us.map"
    if not os.path.exists(elf):
        sys.exit("rank_remaining: build first (make)")
    funcs = P.functions(elf)
    objs = P.text_objects(mapfile)
    for start, end, obj in objs:
        if obj.startswith("build/src/"):
            for off, size, name in P.static_functions(obj):
                if size and start + off < end and start + off not in funcs:
                    funcs[start + off] = (size, name)
    cache = {}
    out = []
    for addr, (size, name) in sorted(funcs.items()):
        region = next((r[0] for r in P.REGIONS if r[1] <= addr < r[2]), None)
        if region is None:
            continue
        obj = next((o for s, e, o in objs if s <= addr < e), None)
        if obj is None:
            continue
        if obj.startswith("build/src/"):
            src = obj[len("build/"):-2] + ".c"
            if not os.path.exists(src):
                continue
            if src not in cache:
                cache[src] = P.include_asm_addrs(src)
            if addr not in cache[src]:
                continue
            out.append(Func("func_%08X" % addr, region, src, size // 4))
        else:
            f = Func("func_%08X" % addr, region, obj, size // 4)
            f.kind, f.hw = "asm", True
            out.append(f)
    return out


def module_funcs():
    out = []
    mapfile = P.MODULE_MAP
    if not os.path.exists(mapfile):
        sys.exit("rank_remaining: %s missing (make)" % mapfile)
    mods = []
    for line in open(mapfile):
        if line.startswith("#") or not line.strip() or line.startswith(" "):
            continue
        mods.append((line.split()[0], line.split()[5]))
    for name, obj in mods:
        src = obj[len("build/"):-2] + ".c" if obj.startswith("build/src/modules/") else None
        flist = "asm/nonmatchings/modules/%s/functions.txt" % name
        if not src or not os.path.exists(src) or not os.path.exists(flist):
            continue
        asm = set(INC_RE.findall(strip_comments(open(src).read())))
        for fl in open(flist):
            if fl.startswith("#") or not fl.strip():
                continue
            fname, _, size = fl.split()
            if fname in asm:
                out.append(Func(fname, name, src, int(size, 16) // 4))
    return out


def nm_blocks(text):
    """[(C part, [INCLUDE_ASM names of the #else part])] for every `#ifdef NON_MATCHING` block"""
    out = []
    lines = text.split("\n")
    k = 0
    while k < len(lines):
        if lines[k].strip() != "#ifdef NON_MATCHING":
            k += 1
            continue
        depth, part, body, other = 0, 0, [], []
        k += 1
        while k < len(lines):
            s = lines[k].strip()
            if s.startswith("#if"):
                depth += 1
            elif s.startswith("#endif"):
                if depth == 0:
                    break
                depth -= 1
            elif s.startswith("#else") and depth == 0:
                part = 1
                k += 1
                continue
            (other if part else body).append(lines[k])
            k += 1
        names = INC_RE.findall("\n".join(other))
        if names:
            out.append(("\n".join(body), names))
        k += 1
    return out


def c_name(f, body, names):
    """the name the NM body defines FUNC under, when it is not FUNC itself (paired by position)"""
    defs = DEF_RE.findall(strip_comments(body))
    if any(d.lower() == f.name.lower() for d in defs):
        return None
    asms = [n for n in names if n not in ("data", "bss", "rodata")]
    if len(defs) == len(asms) and f.name in asms:
        return defs[asms.index(f.name)]
    return None


def classify(funcs):
    texts = {}
    blocks = {}
    for f in funcs:
        if f.kind == "asm":
            continue
        if f.src not in texts:
            texts[f.src] = open(f.src).read()
            blocks[f.src] = nm_blocks(texts[f.src])
        t = texts[f.src]
        for body, names in blocks[f.src]:
            if f.name.lower() in [n.lower() for n in names]:
                f.kind = "NM"
                f.hw = HW in body[:2000].lower()
                f.cname = c_name(f, body, names)
                break
        if f.kind != "NM":
            m = re.search(r'INCLUDE_ASM\("[^"]*",\s*%s\)' % re.escape(f.name), t, re.I)
            if m:
                before = t[max(0, m.start() - 400):m.start()]
                f.hw = HW in before.lower()


def measure(f, tags):
    tag = tags.get()
    try:
        for nm in (False, True):
            cmd = [sys.executable, "tools/ccs_side.py", f.name, "--summary", "--tag", tag]
            if f.cname:
                cmd[2:3] = [f.cname, "--asm", f.name]
                if re.fullmatch(r"m\d{3}", f.seg):
                    cmd += ["--module", f.seg]
            if nm:
                cmd.append("--nm")
            try:
                r = subprocess.run(cmd, capture_output=True, text=True, cwd=ROOT, timeout=900)
            except subprocess.TimeoutExpired:
                f.err = "timeout"
                continue
            m = SUM_RE.search(r.stdout)
            if m:
                f.ours, words = int(m.group(1)), int(m.group(2))
                f.frame, f.rframe = int(m.group(3), 16), int(m.group(4), 16)
                f.pos, f.rows = int(m.group(5)), int(m.group(6))
                f.how = "nm" if nm else ""
                f.err = ""
                if words != f.words:
                    f.err = "ROM words %d (.s) vs %d (map)" % (words, f.words)
                return
            f.err = ((r.stderr or r.stdout).strip().splitlines() or ["no summary"])[-1][:60]
    finally:
        tags.put(tag)


def rank_key(f):
    if f.hw:
        return (5, f.words, 0, f.name)
    if f.kind == "NM" and f.rows is not None:
        if f.ours == f.words:
            return (1, f.rows, f.words, f.name)
        return (2, abs(f.ours - f.words), f.rows, f.name)
    if f.kind == "NM":
        return (4, f.words, 0, f.name)
    return (3, f.words, 0, f.name)


def band(f):
    if f.kind != "NM" or f.hw:
        return None
    if f.rows is None:
        return "unmeasured"
    for lim, name in ((0, "0"), (5, "1-5"), (20, "6-20"), (100, "21-100")):
        if f.rows <= lim:
            return name
    return ">100"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog=__doc__.split("\n\n", 1)[1],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out", help="the plain-text table to write")
    ap.add_argument("-j", type=int, default=4, help="ccs_side runs at once (default 4)")
    ap.add_argument("--only", help="measure and list only functions whose name matches this regex")
    ap.add_argument("--no-measure", action="store_true", help="list without running ccs_side")
    args = ap.parse_args()

    os.chdir(ROOT)
    funcs = main_funcs() + module_funcs()
    if args.only:
        funcs = [f for f in funcs if re.search(args.only, f.name)]
    classify(funcs)
    todo = [f for f in funcs if f.kind == "NM" and not args.no_measure]
    tags = queue.Queue()
    for k in range(max(1, args.j)):
        tags.put("rank%d" % k)
    done = [0]
    lock = threading.Lock()

    def job(f):
        measure(f, tags)
        with lock:
            done[0] += 1
            print("[%d/%d] %s %s" % (done[0], len(todo), f.name,
                                     f.err or "%d/%d words, %d rows" % (f.ours, f.words, f.rows)),
                  file=sys.stderr, flush=True)
    with ThreadPoolExecutor(max_workers=max(1, args.j)) as ex:
        list(ex.map(job, todo))

    funcs.sort(key=rank_key)
    lines = ["# Remaining functions, easiest first (tools/rank_remaining.py; ranking rule in its --help)",
             "# kind: NM = NON_MATCHING C body, noC = INCLUDE_ASM only, asm = raw asm segment; hw = hand-written",
             "# words: ROM size / ours; frame: ours/ROM (hex); pos = positional diffs; rows = aligned rows "
             "that differ (ccs_side --summary; 'nm' = measured with --nm)",
             "%-5s %-24s %-16s %-28s %-5s %-11s %-11s %5s %5s %s" % (
                 "rank", "function", "segment", "file", "kind", "words", "frame", "pos", "rows", "note")]
    for k, f in enumerate(funcs, 1):
        words = "%d/%s" % (f.words, f.ours if f.ours is not None else "-")
        frame = "%X/%X" % (f.frame, f.rframe) if f.frame is not None else "-"
        note = " ".join(x for x in ("hw" if f.hw else "", f.how, f.err) if x)
        lines.append("%-5d %-24s %-16s %-28s %-5s %-11s %-11s %5s %5s %s" % (
            k, f.name, f.seg.replace("main: ", "main-"), os.path.relpath(f.src, ROOT) if os.path.isabs(f.src)
            else f.src, f.kind, words, frame, "-" if f.pos is None else f.pos,
            "-" if f.rows is None else f.rows, note))
    counts = {}
    for f in funcs:
        b = band(f)
        if b is None:
            b = "hand-written" if f.hw else "no C"
        counts[b] = counts.get(b, 0) + 1
    lines.append("")
    lines.append("# bands: " + ", ".join("%s %d" % (b, counts.get(b, 0)) for b in
                                         ("0", "1-5", "6-20", "21-100", ">100", "unmeasured", "no C",
                                          "hand-written")) + "; total %d" % len(funcs))
    with open(args.out, "w") as fh:
        fh.write("\n".join(lines) + "\n")
    print(lines[-1])


if __name__ == "__main__":
    main()
