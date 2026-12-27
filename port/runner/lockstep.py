#!/usr/bin/env python3
"""The lockstep check of two builds (docs/port.md, "Stage 5: x86_64"): both exes play the same scenario input, each
writes a hash of the game's RAM at every retrace, and the first retrace where they differ is reported with the words
that differ.

    python3 port/runner/lockstep.py --a EXE --b EXE --dlls-a DIR --dlls-b DIR --out C:\\...\\ls [--states] [NAMES]

--a/--b are two stage-2 exes (WSL paths; e.g. `stage2.py --fix-ub --out build/port/f32` and `stage2.py --fix-ub --x64
--out build/port/f64`), --dlls-a/--dlls-b folders holding each one's window DLLs (jfg_live.dll, SDL2.dll, DXC; copied
next to the exe).  Each exe runs the scenario as the runner does (its window hidden, --no-pace, its sound muted, no
pictures), one after the other, with `--ram-trace` (port/platform/lockstep.c: a 32-bit hash of each 32 KB block of
RDRAM; the words holding the exe's own addresses count as 0, from 0x40000000 up to the larger exe's image end on
both sides, `--ram-span`).  With --states each exe starts from its own saved state
of the scenario its input goes on from, and saves one for the next, as runner.py --states does (in OUT/a and OUT/b);
a scenario resumed from a state saved after that scenario's own split is marked so (its split is inherited).

At the first differing retrace V both exes are run again up to V with `--ram-dump V-1,V` and the differing words are
listed with the nearest main-segment symbol (build/jfg.us.map).  The result per scenario: identical to the end, or
the split's retrace and words.  Everything goes to OUT (a Windows drive; never the repository): logs, traces, states,
dumps and lockstep.txt.  The game's RAM never leaves OUT.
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


def base_cmd(side, sc, rom_w):
    _, inp = runner.prepare_run_dir(sc, side.out)
    cmd = [side.exe] + runner.exe_args(sc, rom_w, runner.wslpath("-w", inp) if inp else None, None)
    if sc["audio"] != "off":
        cmd.append("--mute")
    return cmd + ["--ram-span", "%X" % SPAN[0],
                  "--ram-ignore-values", ",".join("%X-%X" % r for r in IGNORE_VALUES), "--ram-ignore-fb", "%X:%X:%X" % FB]


def run_traced(side, sc, args, rom_w):
    """one exe on the scenario with a RAM trace: (exit code, why stopped, last retrace, resumed, trace path)"""
    side.use()
    trace = os.path.join(side.out, "traces", sc["name"] + ".bin")
    if os.path.exists(trace):
        os.remove(trace)
    cmd = base_cmd(side, sc, rom_w) + ["--ram-trace", runner.wslpath("-w", trace), "--ram-every", str(args.every),
                                       "--ram-ignore", ",".join("%X-%X" % (lo, hi) for lo, hi, _ in IGNORE)]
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
    rx = re.compile(r"^\s+0x(?:00000000)?(8[0-9a-f]{7})\s+([A-Za-z_][\w]*)\s*$")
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
    h = HDR.unpack_from(data, 8)
    return h, struct.unpack_from("<%dI" % (RAM_SIZE // 4), data, 8 + HDR.size)


def masked(v, h):
    """lockstep.c's rule: the exe's image (also with the KSEG0 bit) and the threads' stacks count as 0"""
    lo, size, flo, fsize = h[1], h[2], h[3], h[4]
    if (v - lo) & 0xFFFFFFFF < size or ((v ^ 0x80000000) - lo) & 0xFFFFFFFF < size or (v - flo) & 0xFFFFFFFF < fsize:
        return 0
    if any(a <= v < b for a, b in IGNORE_VALUES):
        return 0
    return v


def diff_dumps(pa, pb, syms, limit=60):
    ha, wa = read_dump(pa)
    hb, wb = read_dump(pb)
    keys = [s[0] for s in syms]
    rows = []
    skip = [(lo, hi) for lo, hi, _ in IGNORE]
    for w in (wa, wb):   # (the framebuffers each side has)
        for k in range(FB[1]):
            p = w[(FB[0] - RAM_BASE) // 4 + k]
            if RAM_BASE <= p < RAM_BASE + RAM_SIZE:
                skip.append((p & ~3, p + FB[2]))
    for i in range(len(wa)):
        x, y = wa[i], wb[i]
        if masked(x, ha) != masked(y, hb):
            addr = RAM_BASE + i * 4
            if not any(lo <= addr < hi for lo, hi in skip):
                rows.append((addr, x, y))
    lines = ["%d words differ" % len(rows)]
    for addr, x, y in rows[:limit]:
        k = bisect.bisect_right(keys, addr) - 1
        name = "%s+0x%X" % (syms[k][1], addr - syms[k][0]) if k >= 0 else "?"
        fx = struct.unpack("<f", struct.pack("<I", x))[0]
        fy = struct.unpack("<f", struct.pack("<I", y))[0]
        lines.append("  %08X  a %08X  b %08X  (%g / %g)  %s" % (addr, x, y, fx, fy, name))
    return len(rows), lines


def run_dumps(side, sc, args, rom_w, at):
    """the exe again up to the last of `at` (from the state its traced run used), dumping RDRAM there"""
    side.use()
    d = os.path.join(side.out, "dumps", sc["name"])
    os.makedirs(d, exist_ok=True)
    s = dict(sc)
    s["retraces"] = max(at) + 1
    s["gotos"] = tuple(g for g in sc["gotos"] if g[0] < s["retraces"])
    cmd = base_cmd(side, s, rom_w) + ["--ram-dump", ",".join(str(v) for v in at), "--ram-dump-dir",
                                      runner.wslpath("-w", d)]
    start = 0
    if args.states:
        load = runner.pick_state([sc], args.everyone, side.out)
        if load is not None and load[1]["vi"] < min(at):
            cmd += ["--state-load", runner.wslpath("-w", os.path.join(runner.states_dir(side.out), load[0] + ".state")),
                    "--state-key", runner.state_key(sc)]
            start = load[1]["vi"]
    logpath = os.path.join(side.out, "runs", sc["name"], "dump_log.txt")
    rc, stopped, vi = runner.run_exe(cmd, logpath, s, runner.exe_env(runner.window_env(s, args)), None, start)
    print("  %s dumps: exit %s%s, retrace %d" % (side.tag, rc, " (%s)" % stopped if stopped else "", vi), flush=True)
    return [os.path.join(d, "ram_%06d.bin" % v) for v in at]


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
    ap.add_argument("--every", type=int, default=1, help="hash every N-th retrace (default 1)")
    ap.add_argument("--no-dumps", action="store_true", help="don't run again for the differing words at a split")
    ap.add_argument("--show", action="store_true", help=argparse.SUPPRESS)
    args = ap.parse_args()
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
    results_path = os.path.join(out, "lockstep.json")
    results = {}
    if os.path.exists(results_path):
        with open(results_path) as f:
            results = json.load(f)
    report = []
    t0 = time.time()
    for sc0 in scs:
        sc = by_name[sc0["name"]]
        print("lockstep: %s (%d retraces)" % (sc["name"], sc["retraces"]), flush=True)
        runs = [run_traced(s, sc, args, rom_w) for s in sides]
        r = {"name": sc["name"], "retraces": sc["retraces"], "exit": [x[0] for x in runs],
             "resumed": [x[3] for x in runs]}
        if not all(os.path.exists(x[4]) for x in runs):
            r["verdict"] = "no trace (exit %s / %s)" % (runs[0][0], runs[1][0])
        else:
            c = compare_traces(runs[0][4], runs[1][4])
            r.update(c)
            inherited = None
            for x in runs:
                p = x[3] and results.get(x[3]["from"])
                if p and p.get("split") is not None and p["split"] <= x[3]["vi"]:
                    inherited = x[3]["from"]
            if c["split"] is not None:
                r["verdict"] = "SPLIT at retrace %d (%d blocks of 0x%X bytes: first at %08X)%s" % (
                    c["split"], len(c["blocks"]), c["block_bytes"], RAM_BASE + c["blocks"][0] * c["block_bytes"],
                    "; from %s's state, which split before it" % inherited if inherited else "")
                if not args.no_dumps:
                    at = [v for v in (c["split"] - args.every, c["split"]) if v >= c["first"]]
                    dumps = [run_dumps(s, sc, args, rom_w, at) for s in sides]
                    for i, v in enumerate(at):
                        if os.path.exists(dumps[0][i]) and os.path.exists(dumps[1][i]):
                            n, lines = diff_dumps(dumps[0][i], dumps[1][i], syms)
                            r.setdefault("words", {})[str(v)] = lines
                            if v == c["split"]:
                                r["nwords"] = n
            elif any(x[0] != 0 or x[1] for x in runs):
                r["verdict"] = "different ends (exit %s / %s), identical over retraces %s-%s" % (
                    runs[0][0], runs[1][0], c["first"], c["last"])
            elif c["last"] is None or c["ends"][0] < sc["retraces"] - args.every:
                r["verdict"] = "short traces (compared %s-%s)" % (c["first"], c["last"])
            else:
                r["verdict"] = "identical to the end (retraces %d-%d, %d compared)" % (c["first"], c["last"], c["n"])
        results[sc["name"]] = r
        with open(results_path, "w") as f:
            json.dump(results, f, indent=1)
        line = "lockstep: %s: %s" % (sc["name"], r["verdict"])
        print(line, flush=True)
        report.append(line)
        for v, lines in sorted(r.get("words", {}).items()):
            block = ["  at retrace %s: %s" % (v, lines[0])] + ["  " + x for x in lines[1:]]
            report.extend(block)
            print("\n".join(block), flush=True)
    same = [n for n in (s["name"] for s in scs) if results[n]["verdict"].startswith("identical")]
    report.append("lockstep: %d/%d identical to the end (%d s)" % (len(same), len(scs), time.time() - t0))
    with open(os.path.join(out, "lockstep.txt"), "w") as f:
        f.write("\n".join(report) + "\n")
    print(report[-1])
    return 0 if len(same) == len(scs) else 1


if __name__ == "__main__":
    sys.exit(main())
