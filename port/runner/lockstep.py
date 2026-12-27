#!/usr/bin/env python3
"""The lockstep check of two builds (docs/port_x64.md): both exes play the same scenario input, each writes a hash of
the game's RAM at every retrace, and the first retrace where they differ is reported with the words that differ.

    python3 port/runner/lockstep.py --a EXE --b EXE --dlls-a DIR --dlls-b DIR --out C:\\...\\ls [--states] [NAMES]

--a/--b are two stage-2 exes (WSL paths; e.g. `stage2.py --fix-ub --out build/port/f32` and `stage2.py --fix-ub --x64
--out build/port/f64`), --dlls-a/--dlls-b folders holding each one's window DLLs (jfg_live.dll, SDL2.dll, DXC; copied
next to the exe).  Each exe runs the scenario as the runner does (its window hidden, --no-pace, its sound muted, no
pictures), one after the other, with `--ram-trace` (port/platform/lockstep.c: a 32-bit hash of each 32 KB block of
RDRAM; the words holding the exe's own addresses count as 0, from 0x40000000 up to the larger exe's image end on
both sides, `--ram-span`).  With --states each exe starts from its own saved state of the scenario its input goes on
from, and saves one for the next, as runner.py --states does (in OUT/a and OUT/b).

A scenario resumed from a state its predecessor saved after a split of its own would split at once, on the words the
state carries.  So (--states, unless --no-carry) both exes are first run from that state for one retrace with a RAM
dump, and the words that differ there are left out of the scenario's compare ("carried"); a scenario identical apart
from them is reported as such, and is not counted as identical.

At the first differing retrace V both exes are run again up to V (from the state the traced run started from) with
`--ram-dump V-1,V` and the differing words are listed with the nearest main-segment symbol (build/jfg.us.map).  With
--every N (hash every N-th retrace: faster), that run also traces every retrace and dumps the N+1 retraces up to V,
which gives the first differing retrace exactly.  The result per scenario: identical to the end, or the split's
retrace and words.  Everything goes to OUT (a Windows drive; never the repository): logs, traces, states, dumps,
lockstep.txt and lockstep.json.  The game's RAM never leaves OUT.
"""
import argparse
import bisect
import json
import os
import re
import shutil
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import runner  # noqa: E402

TRACE_MAGIC = b"JFGLST1\0"
DUMP_MAGIC = b"JFGRAM1\0"
HDR = struct.Struct("<8I")
RAM_BASE = 0x80000000
RAM_SIZE = 0x800000
MAPFILE = os.path.join(runner.ROOT, "build", "jfg.us.map")
MAX_CARRY = 80      # ranges of carried words lockstep.c takes besides IGNORE (its MAX_IGNORE is 96)
MAX_REFINE = 32     # the most retraces a refining run dumps (--every)

# N64 memory left out of the compare (the exe's --ram-ignore and the dump diff): the audio library copies whole
# event and config records from the stack (libultra's alEvtqPostEvent/NextEvent bcopy an ALEvent of which the
# caller set only the fields its type uses; alCSPNew copies the config's debugFlags, which m025 never sets), so the
# unset bytes are whatever each build's stack held, on the N64 as well (IDO's frames).  The audio code reads only
# the fields each event type sets.  Write watches (--ram-watch) found every such word at retrace 1 of 01 here.
IGNORE = [
    (0x800B9B50, 0x800E94E0, "the audio heap (m025's alHeapInit of D_800B9B50, 0x2F990 bytes: the synthesizer's, "
                             "sequence players' and sound player's records, events among them)"),
    (0x80104F8C, 0x80104F9C, "the sound player's next event (audiosfx.c SfxPlayer at 0x80104F60, nextEvent at "
                             "0x2C): bytes 2-15 (the padding after its s16 type, and the message), unset by the "
                             "events it posts for itself"),
    # not the game's: the window's copy of the exe's data sections for the RSP (live_rt64.cpp hostSectionsCopy),
    # refreshed before every task (the game uses the lower 4 MB only, osMemSize 4 MB), so it differs between exes
    (0x80400000, 0x80800000, "the upper 4 MB: port/live's copy of the exe's data for the RSP (live_rt64.cpp "
                             "hostSectionsInit), which is each exe's own"),
]
# word values counted as 0 wherever they are (lockstep.c --ram-ignore-values), as the exe's own addresses: the window
# rewrites a display list's host address to the K0 address of its copy in the upper 4 MB (live_rt64.cpp hostToRdram),
# in the game's RDRAM, and the copies of the two exes' data differ
IGNORE_VALUES = [(0x80400000, 0x80800000)]
# the game's framebuffers (lockstep.c --ram-ignore-fb): 55130.c keeps their addresses in D_800A3910[3] (0: none),
# each 320 x 240 x 16 bits (the 4 MB game's only mode).  The window's renderer writes each frame back into them
# (port/live, RT64), and the 32-bit and x64 renderers' pixels differ in the last bits, at times that depend on the GPU;
# a game read of them would carry a difference into other memory, which the check still sees
FB = (0x800A3910, 3, 320 * 240 * 2)
# and the depth buffer (55130.c zbuffer_alloc: its address in gVideoDepthBuffer, 0 when freed; main finds the word in
# build/jfg.us.map): the renderer writes it back as well where the game clears it as a colour image (48's menu 8)
ZB_SYMBOL = "gVideoDepthBuffer"
FBS = [FB]
SPAN = [0]  # the larger of the two exes' images: lockstep.c's --ram-span (main sets it)


def image_size(exe):
    """a PE file's SizeOfImage"""
    with open(exe, "rb") as f:
        head = f.read(0x400)
    pe = struct.unpack_from("<I", head, 0x3C)[0]
    if head[pe:pe + 4] != b"PE\0\0":
        raise SystemExit("lockstep: %s is not a PE file" % exe)
    return struct.unpack_from("<I", head, pe + 24 + 56)[0]


class Side:
    def __init__(self, tag, exe, dlls, out):
        self.tag, self.exe, self.dlls = tag, os.path.realpath(exe), dlls
        self.build = os.path.dirname(self.exe)
        self.out = os.path.join(out, tag)
        os.makedirs(os.path.join(self.out, "traces"), exist_ok=True)

    def use(self):
        """runner.py's functions read the exe and its folder from these"""
        runner.BUILD, runner.EXE = self.build, self.exe

    def copy_dlls(self):
        for d in runner.LIVE_DLLS:
            src = os.path.join(self.dlls, d)
            if not os.path.exists(src):
                raise SystemExit("lockstep: %s has no %s" % (self.dlls, d))
            shutil.copy2(src, os.path.join(self.build, d))


def quiet_copy(sc):
    """the scenario as lockstep runs it: no pictures, more time (the hash takes some)"""
    s = dict(sc)
    s["checkpoints"] = []
    s["time_limit"] = sc["time_limit"] * 4 + 600
    s["hang"] = max(sc["hang"], 60)
    return s


def ignore_arg(extra):
    """lockstep.c's --ram-ignore: IGNORE and the carried words' ranges"""
    return ",".join("%X-%X" % (lo, hi) for lo, hi in [(r[0], r[1]) for r in IGNORE] + list(extra))


def base_cmd(side, sc, rom_w):
    _, inp = runner.prepare_run_dir(sc, side.out)
    cmd = [side.exe] + runner.exe_args(sc, rom_w, runner.wslpath("-w", inp) if inp else None, None)
    if sc["audio"] != "off":
        cmd.append("--mute")
    return cmd + ["--ram-span", "%X" % SPAN[0],
                  "--ram-ignore-values", ",".join("%X-%X" % r for r in IGNORE_VALUES), "--ram-ignore-fb", ",".join("%X:%X:%X" % f for f in FBS)]


def run_traced(side, sc, args, rom_w, carried):
    """one exe on the scenario with a RAM trace: (exit code, why stopped, last retrace, resumed, trace path)"""
    side.use()
    trace = os.path.join(side.out, "traces", sc["name"] + ".bin")
    if os.path.exists(trace):
        os.remove(trace)
    cmd = base_cmd(side, sc, rom_w) + ["--ram-trace", runner.wslpath("-w", trace), "--ram-every", str(args.every),
                                       "--ram-ignore", ignore_arg(carried)]
    logpath = os.path.join(side.out, "runs", sc["name"], "log.txt")
    a = argparse.Namespace(states=args.states, everyone=args.everyone)
    rc, stopped, vi, secs, resumed = runner.run_with_states(a, side.out, [sc], sc, cmd, logpath,
                                                            runner.window_env(sc, args), None)
    print("  %s: exit %s%s, retrace %d, %d s%s" % (side.tag, rc, " (%s)" % stopped if stopped else "", vi, secs,
                                                   ", from %s's state at %d" % (resumed["from"], resumed["vi"])
                                                   if resumed else ""), flush=True)
    return rc, stopped, vi, resumed, trace


def read_trace(path):
    """(header words, iterator of (retrace, block hashes))"""
    f = open(path, "rb")
    if f.read(8) != TRACE_MAGIC:
        f.close()
        raise ValueError("%s is not a RAM trace" % path)
    h = HDR.unpack(f.read(HDR.size))
    nb = h[5]
    rec = struct.Struct("<%dI" % (1 + nb))

    def records():
        with f:
            while True:
                b = f.read(rec.size)
                if len(b) < rec.size:
                    return
                w = rec.unpack(b)
                yield w[0], w[1:]
    return h, records()


def compare_traces(pa, pb):
    """{"first", "last", "n", "split", "blocks", "ends"}: the retraces both traces have, compared in order"""
    ha, ra = read_trace(pa)
    hb, rb = read_trace(pb)
    res = {"first": None, "last": None, "n": 0, "split": None, "blocks": [], "block_bytes": ha[6],
           "image_a": "%08X+%X" % (ha[1], ha[2]), "image_b": "%08X+%X" % (hb[1], hb[2])}
    a, b = next(ra, None), next(rb, None)
    ends = [None, None]
    while a is not None and b is not None:
        if a[0] < b[0]:
            a = next(ra, None)
            continue
        if b[0] < a[0]:
            b = next(rb, None)
            continue
        if res["first"] is None:
            res["first"] = a[0]
        res["last"] = a[0]
        res["n"] += 1
        if a[1] != b[1]:
            res["split"] = a[0]
            res["blocks"] = [i for i in range(len(a[1])) if a[1][i] != b[1][i]]
            break
        ends = [a[0], b[0]]
        a, b = next(ra, None), next(rb, None)
    res["ends"] = ends
    return res


def load_syms():
    out = []
    # (a symbol, or an undefined_syms name: "PROVIDE (name = its address name)")
    rx = re.compile(r"^\s+0x(?:00000000)?(8[0-9a-f]{7})\s+(?:PROVIDE \()?([A-Za-z_][\w]*)(?:\s*=\s*\w+\))?\s*$")
    try:
        with open(MAPFILE, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = rx.match(line)
                if m:
                    out.append((int(m.group(1), 16), m.group(2)))
    except OSError:
        pass
    out.sort()
    return out


def read_dump(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != DUMP_MAGIC:
        raise ValueError("%s is not a RAM dump" % path)
    return HDR.unpack_from(data, 8), data[8 + HDR.size:8 + HDR.size + RAM_SIZE]


def is_masked(v, h):
    """lockstep.c's rule: the exe's image (also with the KSEG0 bit), the threads' stacks and IGNORE_VALUES count as 0"""
    lo, size, flo, fsize = h[1], h[2], h[3], h[4]
    if (v - lo) & 0xFFFFFFFF < size or ((v ^ 0x80000000) - lo) & 0xFFFFFFFF < size or (v - flo) & 0xFFFFFFFF < fsize:
        return True
    return any(a <= v < b for a, b in IGNORE_VALUES)


def masked(words, i, h):
    """word i (of a run starting 8-byte aligned) as lockstep.c hashes it: 0 if is_masked; a G_VTX command whose
    address word is masked without its byte 1 bits 1-2 (gfx.h gSPVertexJFG puts the address & 6 there)"""
    v = words[i]
    if is_masked(v, h):
        return 0
    if i % 2 == 0 and v >> 24 == 0x04 and i + 1 < len(words) and is_masked(words[i + 1], h):
        return v & ~0x00060000
    return v


def differing_words(pa, pb, extra=()):
    """the words of two dumps that differ under lockstep.c's rules: [(address, a, b)] (IGNORE, the framebuffers and
    the `extra` ranges left out)"""
    ha, da = read_dump(pa)
    hb, db = read_dump(pb)
    skip = [(lo, hi) for lo, hi, _ in IGNORE] + list(extra)
    for d in (da, db):   # (the framebuffers and depth buffer each side has)
        for table, count, size in FBS:
            for k in range(count):
                p = struct.unpack_from("<I", d, table - RAM_BASE + 4 * k)[0]
                if RAM_BASE <= p < RAM_BASE + RAM_SIZE:
                    skip.append((p & ~3, p + size))
    rows = []
    step = 4096
    for o in range(0, RAM_SIZE, step):
        if da[o:o + step] == db[o:o + step]:
            continue
        wa = struct.unpack_from("<%dI" % (step // 4), da, o)
        wb = struct.unpack_from("<%dI" % (step // 4), db, o)
        for i in range(step // 4):
            x, y = wa[i], wb[i]
            if x != y and masked(wa, i, ha) != masked(wb, i, hb):
                addr = RAM_BASE + o + i * 4
                if not any(lo <= addr < hi for lo, hi in skip):
                    rows.append((addr, x, y))
    return rows


def describe(rows, syms, limit=60):
    keys = [s[0] for s in syms]
    lines = ["%d words differ" % len(rows)]
    for addr, x, y in rows[:limit]:
        k = bisect.bisect_right(keys, addr) - 1
        name = "%s+0x%X" % (syms[k][1], addr - syms[k][0]) if k >= 0 else "?"
        fx = struct.unpack("<f", struct.pack("<I", x))[0]
        fy = struct.unpack("<f", struct.pack("<I", y))[0]
        lines.append("  %08X  a %08X  b %08X  (%g / %g)  %s" % (addr, x, y, fx, fy, name))
    return lines


def word_ranges(rows):
    """the rows' addresses as ranges of consecutive words: [(lo, hi)]"""
    out = []
    for addr, _, _ in rows:
        if out and out[-1][1] == addr:
            out[-1][1] = addr + 4
        else:
            out.append([addr, addr + 4])
    return [tuple(r) for r in out]


def run_dumps(side, sc, args, rom_w, at, resumed, carried, fine=False, tag="dumps"):
    """the exe again up to the last of `at`, from the state its traced run started from (`resumed`: its predecessor's,
    never the state the traced run saved itself, which comes after), dumping RDRAM there; with `fine`, a trace of every
    retrace as well.  The dump paths and the trace path (or None)."""
    side.use()
    d = os.path.join(side.out, tag, sc["name"])
    if os.path.isdir(d):
        shutil.rmtree(d)
    os.makedirs(d)
    s = dict(sc)
    s["retraces"] = max(at) + 1
    s["gotos"] = tuple(g for g in sc["gotos"] if g[0] < s["retraces"])
    cmd = base_cmd(side, s, rom_w) + ["--ram-dump", ",".join(str(v) for v in at), "--ram-dump-dir",
                                      runner.wslpath("-w", d)]
    trace = None
    if fine:
        trace = os.path.join(d, "fine.bin")
        cmd += ["--ram-trace", runner.wslpath("-w", trace), "--ram-every", "1", "--ram-ignore", ignore_arg(carried)]
    start = 0
    if resumed is not None:
        cmd += ["--state-load", runner.wslpath("-w", os.path.join(runner.states_dir(side.out), resumed["from"] + ".state")),
                "--state-key", runner.state_key(sc)]
        start = resumed["vi"]
    logpath = os.path.join(side.out, "runs", sc["name"], tag + "_log.txt")
    t0 = time.time()
    rc, stopped, vi = runner.run_exe(cmd, logpath, s, runner.exe_env(runner.window_env(s, args)), None, start)
    print("  %s %s: exit %s%s, retrace %d, %d s" % (side.tag, tag, rc, " (%s)" % stopped if stopped else "", vi,
                                                   time.time() - t0), flush=True)
    return [os.path.join(d, "ram_%06d.bin" % v) for v in at], trace


def carried_words(sides, sc, args, rom_w, results):
    """the words a scenario resumed from a predecessor's state carries from a split before it: (predecessor or None,
    [(lo, hi)] or None when too many, note)"""
    loads = []
    for s in sides:
        s.use()
        loads.append(runner.pick_state([sc], args.everyone, s.out))
    if not all(loads) or loads[0][0] != loads[1][0] or loads[0][1]["vi"] != loads[1][1]["vi"]:
        return None, [], None
    p, vi = loads[0][0], loads[0][1]["vi"]
    pr = results.get(p)
    if pr is None:
        return p, [], "%s has no result in this folder" % p
    clean = pr["verdict"].startswith("identical") and not pr.get("carried")
    if clean or (pr.get("split") is not None and pr["split"] > vi and not pr.get("carried")):
        return p, [], None
    resumed = {"from": p, "vi": vi}
    dumps = [run_dumps(s, sc, args, rom_w, [vi + 1], resumed, [], tag="carry")[0][0] for s in sides]
    if not all(os.path.exists(x) for x in dumps):
        return p, None, "no dump at retrace %d" % (vi + 1)
    rows = differing_words(dumps[0], dumps[1])
    for s in sides:
        shutil.rmtree(os.path.join(s.out, "carry", sc["name"]), ignore_errors=True)
    rr = word_ranges(rows)
    if len(rr) > MAX_CARRY:
        return p, None, "%d words (%d ranges) differ at %s's state (retrace %d): too many to leave out" % (
            len(rows), len(rr), p, vi)
    return p, rr, "%d words carried from %s's state (retrace %d)" % (len(rows), p, vi)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*", help="scenario names (default: all)")
    ap.add_argument("--a", required=True, help="the first exe (WSL path)")
    ap.add_argument("--b", required=True, help="the second exe")
    ap.add_argument("--dlls-a", help="the first exe's window DLLs (needed for scenarios with a window)")
    ap.add_argument("--dlls-b", help="the second exe's window DLLs")
    ap.add_argument("--out", required=True, help="a folder on a Windows drive (Windows or WSL path)")
    ap.add_argument("--rom", default=os.path.join(runner.ROOT, "baserom.us.z64"))
    ap.add_argument("--states", action="store_true", help="start from saved states, as runner.py --states")
    ap.add_argument("--every", type=int, default=1, help="hash every N-th retrace (default 1; at most %d)" % MAX_REFINE)
    ap.add_argument("--no-dumps", action="store_true", help="don't run again for the differing words at a split")
    ap.add_argument("--no-carry", action="store_true", help="don't leave out the words a saved state carries from a "
                                                            "split before it")
    ap.add_argument("--show", action="store_true", help=argparse.SUPPRESS)
    args = ap.parse_args()
    if not 1 <= args.every <= MAX_REFINE:
        print("lockstep: --every must be 1 to %d" % MAX_REFINE)
        return 2
    out = runner.wslpath("-u", args.out) if re.match(r"^[A-Za-z]:\\|^\\\\", args.out) else args.out
    if not out.startswith("/mnt/"):
        print("lockstep: --out must be on a Windows drive (/mnt/c/...)")
        return 2
    os.makedirs(out, exist_ok=True)
    try:
        scs = [runner.read_scenario(f) for f in runner.find_scenarios(args.names)]
        everyone = {sc["name"]: sc for sc in scs}
        for f in runner.find_scenarios([]):
            n = os.path.basename(f)[:-4]
            if n not in everyone:
                everyone[n] = runner.read_scenario(f)
    except runner.ScenarioError as err:
        print("lockstep: %s" % err)
        return 2
    args.everyone = [quiet_copy(everyone[n]) for n in sorted(everyone)]
    by_name = {sc["name"]: sc for sc in args.everyone}
    sides = [Side("a", args.a, args.dlls_a, out), Side("b", args.b, args.dlls_b, out)]
    SPAN[0] = max(image_size(s.exe) for s in sides)
    if any(sc["window"] != "none" for sc in scs):
        for s in sides:
            if not s.dlls:
                print("lockstep: --dlls-%s is needed (scenarios with a window)" % s.tag)
                return 2
            s.copy_dlls()
    rom_w = runner.wslpath("-w", os.path.realpath(args.rom))
    syms = load_syms()
    zb = [a for a, n in syms if n == ZB_SYMBOL]
    if len(zb) != 1:
        print("lockstep: %s not found in %s (run make first)" % (ZB_SYMBOL, MAPFILE))
        return 2
    FBS[:] = [FB, (zb[0], 1, FB[2])]
    results_path = os.path.join(out, "lockstep.json")
    results = {}
    if os.path.exists(results_path):
        with open(results_path) as f:
            results = json.load(f)
    report = []
    t0 = time.time()
    for sc0 in scs:
        sc = by_name[sc0["name"]]
        t1 = time.time()
        print("lockstep: %s (%d retraces)" % (sc["name"], sc["retraces"]), flush=True)
        pred, carried, note = (None, [], None)
        if args.states and not args.no_carry:
            pred, carried, note = carried_words(sides, sc, args, rom_w, results)
            if note:
                print("  (%s)" % note, flush=True)
        runs = [run_traced(s, sc, args, rom_w, carried or []) for s in sides]
        r = {"name": sc["name"], "retraces": sc["retraces"], "exit": [x[0] for x in runs],
             "resumed": [x[3] for x in runs], "carried": len(carried or []), "carry_note": note}
        if not all(os.path.exists(x[4]) for x in runs):
            r["verdict"] = "no trace (exit %s / %s)" % (runs[0][0], runs[1][0])
        else:
            c = compare_traces(runs[0][4], runs[1][4])
            r.update(c)
            inherited = None
            if carried is None:
                inherited = pred
            elif args.no_carry:
                for x in runs:
                    p = x[3] and results.get(x[3]["from"])
                    if p and p.get("split") is not None and p["split"] <= x[3]["vi"]:
                        inherited = x[3]["from"]
            with_carry = " (with %s)" % note if carried else ""
            if c["split"] is not None:
                r["verdict"] = "SPLIT at retrace %d (%d blocks of 0x%X bytes: first at %08X)%s%s" % (
                    c["split"], len(c["blocks"]), c["block_bytes"], RAM_BASE + c["blocks"][0] * c["block_bytes"],
                    "; from %s's state, which split before it" % inherited if inherited else "", with_carry)
                if not args.no_dumps and not inherited:
                    fine = args.every > 1
                    lo = c["ends"][0] if c["ends"][0] is not None else c["split"] - args.every
                    at = list(range(max(lo, c["first"] - 1, 0), c["split"] + 1)) if fine else \
                        [v for v in (c["split"] - 1, c["split"]) if v >= c["first"]]
                    got = [run_dumps(s, sc, args, rom_w, at, x[3], carried or [], fine=fine)
                           for s, x in zip(sides, runs)]
                    split = c["split"]
                    if fine and got[0][1] and got[1][1] and os.path.exists(got[0][1]) and os.path.exists(got[1][1]):
                        cf = compare_traces(got[0][1], got[1][1])
                        if cf["split"] is not None:
                            split = cf["split"]
                            r["coarse_split"], r["split"] = c["split"], split
                            r["verdict"] = r["verdict"].replace("at retrace %d " % c["split"],
                                                                "at retrace %d (hash every %d: %d) " % (
                                                                    split, args.every, c["split"]), 1)
                    for v in (split - 1, split):
                        if v in at:
                            i = at.index(v)
                            if os.path.exists(got[0][0][i]) and os.path.exists(got[1][0][i]):
                                rows = differing_words(got[0][0][i], got[1][0][i], carried or [])
                                r.setdefault("words", {})[str(v)] = describe(rows, syms)
                                if v == split:
                                    r["nwords"] = len(rows)
                    for g in got:
                        for p in g[0]:
                            if os.path.exists(p) and not any(p.endswith("ram_%06d.bin" % v) for v in (split - 1, split)):
                                os.remove(p)
            elif any(x[0] != 0 or x[1] for x in runs):
                r["verdict"] = "different ends (exit %s / %s), identical over retraces %s-%s%s" % (
                    runs[0][0], runs[1][0], c["first"], c["last"], with_carry)
            elif c["last"] is None or c["ends"][0] < sc["retraces"] - args.every:
                r["verdict"] = "short traces (compared %s-%s)" % (c["first"], c["last"])
            elif carried:
                r["verdict"] = "identical apart from the carried words to the end (retraces %d-%d, %d compared%s)" % (
                    c["first"], c["last"], c["n"], with_carry)
            elif inherited:
                r["verdict"] = "identical to the end, but from %s's state, which split before it" % inherited
            else:
                r["verdict"] = "identical to the end (retraces %d-%d, %d compared)" % (c["first"], c["last"], c["n"])
        r["seconds"] = int(time.time() - t1)
        results[sc["name"]] = r
        with open(results_path, "w") as f:
            json.dump(results, f, indent=1)
        line = "lockstep: %s: %s [%d s]" % (sc["name"], r["verdict"], r["seconds"])
        print(line, flush=True)
        report.append(line)
        for v, lines in sorted(r.get("words", {}).items()):
            block = ["  at retrace %s: %s" % (v, lines[0])] + ["  " + x for x in lines[1:]]
            report.extend(block)
            print("\n".join(block), flush=True)
    names = [s["name"] for s in scs]
    same = [n for n in names if results[n]["verdict"].startswith("identical to the end (")]
    carry = [n for n in names if results[n]["verdict"].startswith("identical apart")]
    report.append("lockstep: %d/%d identical to the end, %d more identical apart from words carried in a saved state "
                  "(%d s)" % (len(same), len(scs), len(carry), time.time() - t0))
    with open(os.path.join(out, "lockstep.txt"), "w") as f:
        f.write("\n".join(report) + "\n")
    print(report[-1])
    return 0 if len(same) == len(scs) else 1


if __name__ == "__main__":
    sys.exit(main())
