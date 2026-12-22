#!/usr/bin/env python3
"""The port's offline test runner: plays scripted scenarios on the stage-2 exe and writes a report page.

    python3 port/runner/runner.py                  run every scenario (port/runner/scenarios/*.txt)
    python3 port/runner/runner.py NAME [NAME ...]  run only these (file names without .txt, or a unique start)
    python3 port/runner/runner.py --bless [NAME]   run, then keep the checkpoint pictures as the references
    python3 port/runner/runner.py bless [NAME]     keep the last run's pictures as the references (no new run)
    python3 port/runner/runner.py --shared [NAME ...]  the same, sharing runs where that is proved safe
    python3 port/runner/runner.py chains [NAME ...]    which scenarios --shared would run in one run, and why not
    python3 port/runner/runner.py list             list the scenarios
    python3 port/runner/runner.py convert FILE     print a stage-2 --input file in the runner's input format
    python3 port/runner/runner.py record NAME [--from SCENARIO]
                                                   play in the window; what you do becomes scenario NAME
    (`fast` scenarios run with the window hidden off the screen; --show shows it)

Standard library only.  How to use it and how to write a scenario: docs/runner.md.  The scenario format is
parsed by read_scenario() and the input format by read_input(); both are described at the top of each
scenario file as well.

Everything the runner writes (the runs' logs and pictures, the references, the report) goes to a folder
outside the repository (--out; by default JFGPortBuild\\runner in your Windows home folder): the pictures
are made from your ROM and must never be committed.
"""
import argparse
import bisect
import glob
import hashlib
import html
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import threading
import time
import zlib

ROOT = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
RUNNER = os.path.join(ROOT, "port", "runner")
SCENARIOS = os.path.join(RUNNER, "scenarios")
INPUTS = os.path.join(RUNNER, "inputs")
BUILD = os.path.join(ROOT, "build", "port", "runner")
EXE = os.path.join(BUILD, "jfg_stage2.exe")
LIVE_DLLS = ("jfg_live.dll", "SDL2.dll", "dxcompiler.dll", "dxil.dll")
ADDR2LINE = "i686-w64-mingw32-addr2line"

# controller 1's buttons (libultra's bits)
BUTTONS = {
    "A": 0x8000, "B": 0x4000, "Z": 0x2000, "START": 0x1000,
    "DUP": 0x0800, "DDOWN": 0x0400, "DLEFT": 0x0200, "DRIGHT": 0x0100,
    "L": 0x0020, "R": 0x0010,
    "CUP": 0x0008, "CDOWN": 0x0004, "CLEFT": 0x0002, "CRIGHT": 0x0001,
}
STICK_WORDS = {"up": (0, 1), "down": (0, -1), "left": (-1, 0), "right": (1, 0)}
STICK_DEFAULT = 80

# what each exit code of the exe means (port/platform/host.c)
EXIT_MEANING = {
    0: "finished",
    1: "the exe did not accept its options",
    2: "a trap stub was hit (code with no C yet)",
    3: "a fatal error in the platform layer",
    4: "a crash (fault)",
    5: "a hang (the exe's own watchdog: no progress for 8 s)",
    6: "the saved state did not fit this run (refused: the runner then runs it from the power-on)",
}


class ScenarioError(Exception):
    pass


# ---- input --------------------------------------------------------------------------------------------

def parse_num(tok):
    return int(tok, 0)


def is_number(tok):
    try:
        parse_num(tok)
        return True
    except ValueError:
        return False


def parse_what(words, where):
    """the part of an input line after its read number: buttons, a stick position, `nothing`, `for N`.
    Returns (buttons, stick or None, length or None, nothing)."""
    buttons, stick, length, nothing = 0, None, None, False
    i = 0
    toks = []
    for w in words:
        toks += [t for t in w.replace("+", " + ").split() if t != "+"]
    while i < len(toks):
        t = toks[i]
        u = t.upper()
        if u in BUTTONS:
            buttons |= BUTTONS[u]
            i += 1
        elif t.lower() in ("nothing", "release", "none"):
            nothing = True
            i += 1
        elif t.lower() == "for":
            if i + 1 >= len(toks) or not is_number(toks[i + 1]):
                raise ScenarioError("%s: `for` needs a number of reads" % where)
            length = parse_num(toks[i + 1])
            if length <= 0:
                raise ScenarioError("%s: `for` needs a number above 0" % where)
            i += 2
        elif t.lower() == "stick":
            if i + 1 < len(toks) and toks[i + 1].lower() in STICK_WORDS:
                dx, dy = STICK_WORDS[toks[i + 1].lower()]
                amount = STICK_DEFAULT
                i += 2
                if i < len(toks) and is_number(toks[i]):
                    amount = parse_num(toks[i])
                    i += 1
                stick = (dx * amount, dy * amount)
            elif i + 2 < len(toks) and is_number(toks[i + 1]) and is_number(toks[i + 2]):
                stick = (parse_num(toks[i + 1]), parse_num(toks[i + 2]))
                i += 3
            else:
                raise ScenarioError("%s: `stick` needs X Y (numbers) or up/down/left/right" % where)
            if not all(-128 <= v <= 127 for v in stick):
                raise ScenarioError("%s: the stick goes from -128 to 127" % where)
        else:
            raise ScenarioError("%s: I don't know `%s` (buttons: %s; or stick, nothing, for)" % (
                where, t, " ".join(BUTTONS)))
    if nothing and (buttons or stick):
        raise ScenarioError("%s: `nothing` can't go with buttons or the stick" % where)
    if not nothing and not buttons and stick is None:
        raise ScenarioError("%s: no buttons, no stick and not `nothing`" % where)
    return buttons, stick, length, nothing


def raw_lines_to_events(lines, where):
    """a stage-2 --input file (`@READ BUTTONS X Y` or `BUTTONS X Y`, each holding until the next) as events"""
    events, idx = [], 0
    for n, line in enumerate(lines, 1):
        s = line.split("#", 1)[0].strip()
        if not s:
            continue
        if s.startswith("@"):
            parts = s[1:].replace(",", " ").split()
            idx = parse_num(parts[0])
            parts = parts[1:]
        else:
            parts = s.replace(",", " ").split()
        vals = [parse_num(p) for p in parts] + [0, 0]
        b, x, y = vals[0], vals[1], vals[2]
        events.append({"at": idx, "buttons": b & 0xFFFF, "stick": (x, y), "len": None, "nothing": False,
                       "absolute": True, "where": "%s line %d" % (where, n)})
        idx += 1
    return events


def is_raw_input(lines):
    content = [ln.split("#", 1)[0].strip() for ln in lines]
    content = [c for c in content if c]
    return bool(content) and all(all(is_number(t) for t in c.lstrip("@").replace(",", " ").split()) for c in content)


def read_input(lines, where):
    """The runner's input lines: `READ  WHAT  [for N]`.  WHAT is button names (A B Z START L R DUP DDOWN DLEFT
    DRIGHT CUP CDOWN CLEFT CRIGHT, joined with + or spaces), `stick X Y` or `stick up|down|left|right [AMOUNT]`,
    or `nothing`.  `for N` holds it for N controller reads and then lets go; without `for` it holds until the
    next line.  The game reads controller 1 once a frame: every second retrace."""
    events = []
    for n, line in enumerate(lines, 1):
        s = line.split("#", 1)[0].strip()
        if not s:
            continue
        w = "%s line %d" % (where, n) if where else "input line %d" % n
        toks = s.split()
        if not is_number(toks[0]):
            raise ScenarioError("%s: an input line starts with the read number" % w)
        buttons, stick, length, nothing = parse_what(toks[1:], w)
        events.append({"at": parse_num(toks[0]), "buttons": buttons, "stick": stick, "len": length,
                       "nothing": nothing, "absolute": False, "where": w})
    return events


def events_to_raw(events):
    """the events as stage-2 --input lines: one `@READ BUTTONS X Y` at every change"""
    evs = sorted(enumerate(events), key=lambda e: (e[1]["at"], e[0]))
    starts = sorted(set(e["at"] for _, e in evs))
    # `nothing` (and a stage-2 line, which sets the whole state) ends everything active when it starts: each line
    # ends at the first such line after it (in (read, order)), if that comes before its own end
    cutters = [(e["at"], order) for order, e in evs if e["nothing"] or e["absolute"]]
    ivs = []
    for order, e in evs:
        if e["len"] is not None:
            end = e["at"] + e["len"]
        else:
            i = bisect.bisect_right(starts, e["at"])
            end = starts[i] if i < len(starts) else None
        j = bisect.bisect_right(cutters, (e["at"], order))
        if j < len(cutters) and (end is None or end > cutters[j][0]):
            end = cutters[j][0]
        ivs.append({"start": e["at"], "end": end, "order": order, "e": e})
    points = sorted(set([0] + [iv["start"] for iv in ivs] + [iv["end"] for iv in ivs if iv["end"] is not None]))
    out, last = [], None
    active, k = [], 0
    for p in points:
        # (ivs are in start order; a line that has ended never starts again)
        while k < len(ivs) and ivs[k]["start"] <= p:
            active.append(ivs[k])
            k += 1
        active = [iv for iv in active if iv["end"] is None or iv["end"] > p]
        b = 0
        stick = (0, 0)
        best = None
        for iv in active:
            b |= iv["e"]["buttons"]
            if iv["e"]["stick"] is not None and (best is None or (iv["start"], iv["order"]) > best):
                best = (iv["start"], iv["order"])
                stick = iv["e"]["stick"]
        state = (b, stick[0], stick[1])
        if state != last:
            out.append("@%d 0x%04X %d %d" % (p, state[0], state[1], state[2]))
            last = state
    return out


def describe_state(b, x, y):
    names = [n for n, bit in BUTTONS.items() if b & bit]
    parts = []
    if names:
        parts.append("+".join(names))
    if (x, y) != (0, 0):
        word = {v: k for k, v in STICK_WORDS.items()}
        dx = (x > 0) - (x < 0)
        dy = (y > 0) - (y < 0)
        if (dx == 0 or dy == 0) and (dx, dy) in word and abs(x or y) == STICK_DEFAULT:
            parts.append("stick %s" % word[(dx, dy)])
        else:
            parts.append("stick %d %d" % (x, y))
    return " ".join(parts) if parts else "nothing"


def convert_raw(lines):
    """a stage-2 --input file in the runner's format (for `convert`)"""
    raw = events_to_raw(raw_lines_to_events(lines, "file"))
    states = []
    for r in raw:
        p, b, x, y = r[1:].split()
        states.append((int(p), int(b, 16), int(x), int(y)))
    out = []
    i = 0
    while i < len(states):
        p, b, x, y = states[i]
        nxt = states[i + 1] if i + 1 < len(states) else None
        if (b, x, y) == (0, 0, 0):
            if out:
                out.append("%-6d nothing" % p)
            i += 1
            continue
        if nxt is not None and (nxt[1], nxt[2], nxt[3]) == (0, 0, 0):
            out.append("%-6d %s for %d" % (p, describe_state(b, x, y), nxt[0] - p))
            i += 2
            continue
        out.append("%-6d %s" % (p, describe_state(b, x, y)))
        i += 1
    return out


# ---- scenarios ----------------------------------------------------------------------------------------

SETTINGS = {
    "title": str, "retraces": int, "window": str, "hang": int, "time_limit": int, "input": str,
    "audio": str, "picture": str, "min_lit": float, "tolerance": float, "extra": str, "goto": str,
}


def read_goto(val, where):
    """`goto = RETRACE LEVEL [ENTRANCE [CHARACTER [MODE]]], ...`: the level changes, as the exe's --goto list"""
    items = []
    for part in [p.strip() for p in val.split(",") if p.strip()]:
        toks = part.replace(":", " ").split()
        if not 2 <= len(toks) <= 5 or not all(is_number(t) for t in toks):
            raise ScenarioError("%s: goto is `RETRACE LEVEL [ENTRANCE [CHARACTER [MODE]]]`, several separated by "
                                "commas" % where)
        n = [parse_num(t) for t in toks]
        if items and n[0] <= items[-1][0]:
            raise ScenarioError("%s: goto's retraces must go up" % where)
        items.append(tuple(n))
    return tuple(items)


def read_scenario(path):
    """A scenario file: `key = value` settings, then a [checkpoints] section and an optional [input] section.
    Lines starting with # are comments."""
    name = os.path.splitext(os.path.basename(path))[0]
    sc = {"name": name, "path": path, "title": name, "retraces": None, "window": "fast", "hang": 30,
          "time_limit": None, "input": None, "audio": "on", "picture": "window", "min_lit": 0.5,
          "tolerance": 3.0, "extra": "", "goto": "", "checkpoints": [], "input_lines": []}
    section = None
    with open(path, encoding="utf-8") as f:
        lines = f.read().splitlines()
    for n, line in enumerate(lines, 1):
        where = "%s line %d" % (os.path.basename(path), n)
        s = line.split("#", 1)[0].strip()
        if not s:
            continue
        if s.startswith("[") and s.endswith("]"):
            section = s[1:-1].strip().lower()
            if section not in ("checkpoints", "input"):
                raise ScenarioError("%s: unknown section [%s] (there are [checkpoints] and [input])" % (where, section))
            continue
        if section == "input":
            sc["input_lines"].append((line, where))
            continue
        if section == "checkpoints":
            sc["checkpoints"].append(read_checkpoint(s, where))
            continue
        if "=" not in s:
            raise ScenarioError("%s: expected `setting = value`" % where)
        key, val = (x.strip() for x in s.split("=", 1))
        key = key.lower().replace(" ", "_")
        if key not in SETTINGS:
            raise ScenarioError("%s: unknown setting `%s` (settings: %s)" % (where, key, ", ".join(SETTINGS)))
        try:
            sc[key] = SETTINGS[key](val) if SETTINGS[key] is not str else val
        except ValueError:
            raise ScenarioError("%s: `%s` needs a number" % (where, key))
    if not sc["retraces"] or sc["retraces"] <= 0:
        raise ScenarioError("%s: `retraces = N` is missing" % os.path.basename(path))
    sc["window"] = sc["window"].lower()
    if sc["window"] not in ("watch", "fast", "none"):
        raise ScenarioError("%s: window is watch, fast or none" % os.path.basename(path))
    if sc["picture"] not in ("window", "n64"):
        raise ScenarioError("%s: picture is window or n64" % os.path.basename(path))
    if sc["audio"] not in ("on", "off"):
        raise ScenarioError("%s: audio is on or off" % os.path.basename(path))
    sc["gotos"] = read_goto(sc["goto"], os.path.basename(path))
    for cp in sc["checkpoints"]:
        if cp["at"] > sc["retraces"]:
            raise ScenarioError("%s: checkpoint %d is past the end of the run (retraces = %d)" % (
                os.path.basename(path), cp["at"], sc["retraces"]))
    if len(sc["checkpoints"]) > 256:
        raise ScenarioError("%s: at most 256 checkpoints" % os.path.basename(path))
    if sc["time_limit"] is None:
        speed = 60 if sc["window"] == "watch" else 40
        sc["time_limit"] = sc["retraces"] // speed + 180
    sc["events"] = input_events(sc)
    return sc


def read_checkpoint(s, where):
    """`RETRACE [label words] [compare [TOLERANCE]] [dark]`"""
    toks = s.split()
    if not is_number(toks[0]):
        raise ScenarioError("%s: a checkpoint line starts with the retrace number" % where)
    cp = {"at": parse_num(toks[0]), "compare": False, "tolerance": None, "dark": False, "label": ""}
    label = []
    i = 1
    while i < len(toks):
        t = toks[i].lower()
        if t == "compare":
            cp["compare"] = True
            if i + 1 < len(toks):
                try:
                    cp["tolerance"] = float(toks[i + 1])
                    i += 1
                except ValueError:
                    pass
        elif t == "dark":
            cp["dark"] = True
        else:
            label.append(toks[i])
        i += 1
    cp["label"] = " ".join(label)
    return cp


def input_events(sc):
    """the scenario's input: its input files (`input = a.txt, b.txt`), then its [input] lines"""
    events = []
    for name in [x.strip() for x in (sc["input"] or "").split(",") if x.strip()]:
        for base in (os.path.dirname(sc["path"]), INPUTS, ROOT):
            if os.path.exists(os.path.join(base, name)):
                p = os.path.join(base, name)
                break
        else:
            raise ScenarioError("%s: input file %s not found (looked next to the scenario and in %s)" % (
                os.path.basename(sc["path"]), name, os.path.relpath(INPUTS, ROOT)))
        with open(p, encoding="utf-8") as f:
            lines = f.read().splitlines()
        if is_raw_input(lines):
            events += raw_lines_to_events(lines, name)
        else:
            events += read_input(lines, name)
    if sc["input_lines"]:
        for line, where in sc["input_lines"]:
            events += read_input([line], where)
    return events


def find_scenarios(names):
    files = sorted(glob.glob(os.path.join(SCENARIOS, "*.txt")))
    if not names:
        return files
    picked = []
    for n in names:
        n = n[:-4] if n.endswith(".txt") else n
        exact = [f for f in files if os.path.basename(f)[:-4] == n]
        start = [f for f in files if os.path.basename(f).startswith(n)]
        hits = exact or start
        if len(hits) != 1:
            raise ScenarioError("no single scenario called %s (%s)" % (
                n, "several: " + ", ".join(os.path.basename(h)[:-4] for h in hits) if hits else "none"))
        if hits[0] not in picked:
            picked.append(hits[0])
    return picked


# ---- paths --------------------------------------------------------------------------------------------

def wslpath(flag, p):
    r = subprocess.run(["wslpath", flag, p], capture_output=True, text=True)
    if r.returncode != 0 or not r.stdout.strip():
        raise SystemExit("runner: wslpath %s %s failed: %s" % (flag, p, r.stderr.strip()))
    return r.stdout.strip()


def windows_home():
    r = subprocess.run(["cmd.exe", "/c", "echo %USERPROFILE%"], capture_output=True, text=True, cwd="/mnt/c")
    home = r.stdout.strip().splitlines()[-1].strip() if r.stdout.strip() else ""
    if not home or "%" in home:
        raise SystemExit("runner: can't find your Windows home folder: give --out")
    return wslpath("-u", home)


# ---- building -----------------------------------------------------------------------------------------

def step(log, what, cmd, timeout, cwd=ROOT):
    print("build: %s" % what, flush=True)
    log.write("\n==== %s: %s\n" % (what, " ".join(cmd)))
    log.flush()
    try:
        r = subprocess.run(cmd, cwd=cwd, stdout=log, stderr=subprocess.STDOUT, timeout=timeout)
    except subprocess.TimeoutExpired:
        return False
    return r.returncode == 0


def same_tree(a, b):
    r = subprocess.run(["diff", "-rq", a, b], capture_output=True, text=True)
    return r.returncode == 0


def build(args, out, need_window):
    """make (the matching build), stage2.py (the exe) into build/port/runner, and the window's DLLs"""
    os.makedirs(out, exist_ok=True)
    logpath = os.path.join(out, "build.txt")
    with open(logpath, "w") as log:
        if not step(log, "make (the matching build and its ROM check)", ["make"], 3600):
            return "`make` failed (see %s)" % logpath
        # (stage2.py's cache follows each file's headers: a changed .h recompiles what includes it)
        cmd = [sys.executable, "port/tools/stage2.py", "--out", os.path.relpath(BUILD, ROOT), "--rom", args.rom]
        if not step(log, "the stage-2 exe (port/tools/stage2.py)", cmd, 3600):
            return "port/tools/stage2.py failed (see %s)" % logpath
        if not need_window:
            return None
        live = args.live_dir
        mirror_ok = all(same_tree(os.path.join(ROOT, "port", d), os.path.join(live, "src", "port", d))
                        for d in ("live", "cmake", "rt64"))
        have = all(os.path.exists(os.path.join(live, "b", d)) for d in LIVE_DLLS)
        if args.dll == "build" or (args.dll == "auto" and not (mirror_ok and have)):
            if not step(log, "the window's DLL (port/tools/live_build.sh %s)" % live,
                        ["bash", "port/tools/live_build.sh", live, BUILD], 7200):
                return "port/tools/live_build.sh failed (see %s)" % logpath
        else:
            if not have:
                return "no jfg_live.dll in %s/b: build it with port/tools/live_build.sh" % live
            if not mirror_ok:
                print("build: (the DLL in %s was built from other port/live sources; used as it is)" % live)
            for d in LIVE_DLLS:
                shutil.copy2(os.path.join(live, "b", d), os.path.join(BUILD, d))
    return None


# ---- PNG ------------------------------------------------------------------------------------------------

def png_read(path):
    """(width, height, RGB bytes) of an 8-bit RGB or RGBA PNG"""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    pos, idat, w = 8, [], None
    while pos < len(data):
        n, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            if depth != 8 or ctype not in (2, 6) or body[12] != 0:
                raise ValueError("only 8-bit RGB/RGBA PNGs")
        elif kind == b"IDAT":
            idat.append(body)
        elif kind == b"IEND":
            break
        pos += 12 + n
    bpp = 3 if ctype == 2 else 4
    raw = zlib.decompress(b"".join(idat))
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        ft = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if ft == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 255
        elif ft == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 255
        elif ft == 3:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 255
        elif ft == 4:
            for i in range(stride):
                a = line[i - bpp] if i >= bpp else 0
                b = prev[i]
                c = prev[i - bpp] if i >= bpp else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 255
        rows.append(bytes(line))
        prev = line
    rgb = b"".join(rows)
    if bpp == 4:
        rgb = bytes(b for i, b in enumerate(rgb) if i % 4 != 3)
    return w, h, rgb


def png_write(path, w, h, rgb):
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    stride = w * 3
    raw = b"".join(b"\x00" + rgb[y * stride:(y + 1) * stride] for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def thumbnail(src, dst, width=240):
    w, h, rgb = png_read(src)
    k = max(1, w // width)
    tw, th = w // k, h // k
    rows = []
    for y in range(th):
        row = rgb[(y * k) * w * 3:(y * k + 1) * w * 3]
        rows.append(b"".join(row[x * k * 3:x * k * 3 + 3] for x in range(tw)))
    png_write(dst, tw, th, b"".join(rows))


def lit_percent(rgb):
    """the share of pixels that aren't (nearly) black, in percent"""
    n = len(rgb) // 3
    if n == 0:
        return 0.0
    lit = sum(1 for i in range(0, len(rgb), 3) if max(rgb[i], rgb[i + 1], rgb[i + 2]) > 24)
    return 100.0 * lit / n


def difference(a, b):
    """mean absolute difference (0-255) per colour value, and the share of values off by more than 40"""
    if len(a) != len(b) or not a:
        return None, None
    diffs = [abs(x - y) for x, y in zip(a, b)]
    return sum(diffs) / len(diffs), 100.0 * sum(1 for d in diffs if d > 40) / len(diffs)


# ---- running --------------------------------------------------------------------------------------------

# Progress is read only from the lines that say where the game is, each matched at the start of its line (the
# exe's `trace:`/`asset:`/`report: vi N`, its `stopping:` lines, the DLL's dump, play-back-done, checkpoint and
# recording-end lines).  Any other number is not progress: the DLL's "playing back ... until retrace N" names where
# play-back will end, and a line can carry other numbers (an input file's reads, a game's own text).
VI_RE = re.compile(r"(?:trace|asset|report): vi (\d+)\b"
                   r"|live: (?:retrace|play-back done at retrace|checkpoint marked at retrace"
                   r"|recording ended at retrace) (\d+)\b"
                   r"|stopping: (?:the window was closed \(retrace (\d+)\)|(\d+) retraces reached)")
# and never more than this many retraces past the last progress at once: the exe reports at least every 60
# retraces, so a bigger step is a number that isn't the game's retrace (it would stop the hang check for good)
VI_MAX_STEP = 6000
# the DLL's end line from its unloaded-vertex check (port/live/live_rt64.cpp): a triangle naming a vertex slot no
# G_VTX of its task loaded is how a data-width fault in the RSP's vertices or triangles shows (a warning)
UNLOADED_RE = re.compile(r"^live: (\d+) triangles named a vertex", re.M)


def exe_args(sc, rom_w, input_w, frames_w):
    a = [rom_w, "--vis", str(sc["retraces"])]
    if sc["window"] != "none":
        a.append("--window")
        if sc["window"] == "fast":
            a.append("--no-pace")
        if sc["checkpoints"]:
            a += ["--dump-frames", ",".join(str(c["at"]) for c in sc["checkpoints"]), "--dump-dir", frames_w]
    else:
        a += ["--gfx", "0"]
    if sc["audio"] == "off":
        a.append("--no-audio")
    if input_w:
        a += ["--input", input_w]
    if sc["gotos"]:
        a += ["--goto", ",".join(":".join(str(v) for v in g) for g in sc["gotos"])]
    a += sc["extra"].split()
    return a


def exe_env(values):
    """the environment for the exe with these variables, which jfg_live.dll reads (port/live/live_rt64.cpp).  A
    Windows program started from WSL sees only the variables WSLENV names."""
    env = dict(os.environ)
    names = [n for n in env.get("WSLENV", "").split(":") if n and n.split("/")[0] not in values]
    for k, v in values.items():
        env[k] = v
        names.append(k)
    env["WSLENV"] = ":".join(names)
    return env


def window_env(sc, args):
    """a `fast` window is hidden (off the screen) unless --show; `watch` is always shown"""
    if sc["window"] == "fast" and not args.show:
        return {"JFG_WINDOW": "hidden"}
    return {}


def run_exe(cmd, logpath, sc, env=None, marks=None, start_vi=0):
    """run, watching the retrace count; returns (exit code or None, why it was stopped, last retrace).  `marks`
    ({retrace: None}) gets the seconds at which the run first reached each of its retraces.  A run resumed from a
    saved state starts at retrace `start_vi`."""
    state = {"vi": start_vi, "last": time.time(), "lines": 0}
    lock = threading.Lock()
    t0 = time.time()
    with open(logpath, "w", encoding="utf-8", errors="replace") as log:
        proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, cwd=BUILD, env=env)

        def reader():
            for raw in proc.stdout:
                line = raw.decode("utf-8", "replace")
                log.write(line)
                m = VI_RE.match(line)
                with lock:
                    state["lines"] += 1
                    if m:
                        v = int(next(g for g in m.groups() if g))
                        if state["vi"] < v <= state["vi"] + VI_MAX_STEP:
                            state["vi"] = v
                            state["last"] = time.time()
                            for k in [k for k, t in (marks or {}).items() if t is None and k <= v]:
                                marks[k] = state["last"] - t0
        th = threading.Thread(target=reader, daemon=True)
        th.start()
        stopped = None
        while proc.poll() is None:
            time.sleep(0.5)
            now = time.time()
            with lock:
                vi, last = state["vi"], state["last"]
            if now - t0 > sc["time_limit"]:
                stopped = "time limit: still running after %d s (time_limit)" % sc["time_limit"]
            elif vi == start_vi and now - t0 > sc["hang"] + 90:
                stopped = "hang: no retrace at all in the first %d s" % (sc["hang"] + 90)
            elif vi > start_vi and now - last > sc["hang"]:
                stopped = "hang: no new retrace for %d s (after retrace %d)" % (sc["hang"], vi)
            if stopped:
                proc.kill()
                break
        rc = proc.wait()
        th.join(10)
        if stopped:
            log.write("\n[runner] stopped the run: %s\n" % stopped)
            rc = None
    return rc, stopped, state["vi"]


def name_addresses(text):
    """the exe's addresses in the text (the fault's, then the stack's, in order), named with addr2line"""
    addrs = []
    for x in re.findall(r"0x(4[0-9A-Fa-f]{7})\b", text):
        if int(x, 16) not in addrs:
            addrs.append(int(x, 16))
    addrs = addrs[:24]
    out = []
    for a in addrs:
        try:
            q = subprocess.run([ADDR2LINE, "-f", "-e", EXE, "0x%x" % (a - 1)], capture_output=True, text=True,
                               timeout=60)
        except (OSError, subprocess.TimeoutExpired):
            return out
        p = q.stdout.split("\n")
        if p and p[0] and p[0] != "??":
            src = os.path.relpath(p[1], ROOT) if len(p) > 1 and p[1].startswith("/") else (p[1] if len(p) > 1 else "")
            out.append("0x%08X  %s  %s" % (a, p[0], src))
    return out


def check_picture(sc, cp, frames, refs, img_dir):
    """one checkpoint's picture: saved, not black, like the reference"""
    res = {"at": cp["at"], "label": cp["label"], "status": "pass", "notes": [], "thumb": None, "ref_thumb": None,
           "full": None, "lit": None, "diff": None, "off": None}
    if sc["window"] == "none":
        res["notes"].append("no picture (window = none): only checked that the run got here")
        return res
    pic = os.path.join(frames, "jfg_%06d_%s.png" % (cp["at"], sc["picture"]))
    if not os.path.exists(pic):
        res["status"] = "fail"
        res["notes"].append("no picture was saved at this retrace")
        return res
    res["full"] = pic
    other = os.path.join(frames, "jfg_%06d_%s.png" % (cp["at"], "n64" if sc["picture"] == "window" else "window"))
    res["other"] = other if os.path.exists(other) else None
    try:
        w, h, rgb = png_read(pic)
    except (ValueError, OSError, zlib.error) as e:
        res["status"] = "fail"
        res["notes"].append("the picture can't be read (%s)" % e)
        return res
    thumb = os.path.join(img_dir, "%s_%06d.png" % (sc["name"], cp["at"]))
    thumbnail(pic, thumb)
    res["thumb"] = thumb
    res["lit"] = lit_percent(rgb)
    if not cp["dark"] and res["lit"] < sc["min_lit"]:
        res["status"] = "fail"
        res["notes"].append("the picture is black (%.2f%% of it lit; at least %.2f%% wanted)" % (res["lit"], sc["min_lit"]))
    if cp["compare"]:
        ref = os.path.join(refs, sc["name"], "%06d_%s.png" % (cp["at"], sc["picture"]))
        tol = cp["tolerance"] if cp["tolerance"] is not None else sc["tolerance"]
        if not os.path.exists(ref):
            res["notes"].append("not compared: no reference yet (bless a good run to make one)")
            if res["status"] == "pass":
                res["status"] = "warn"
        else:
            rw, rh, rrgb = png_read(ref)
            rthumb = os.path.join(img_dir, "%s_%06d_ref.png" % (sc["name"], cp["at"]))
            thumbnail(ref, rthumb)
            res["ref_thumb"] = rthumb
            if (rw, rh) != (w, h):
                res["status"] = "fail"
                res["notes"].append("a different size from the reference (%dx%d, the reference %dx%d)" % (w, h, rw, rh))
            else:
                d, off = difference(rgb, rrgb)
                res["diff"], res["off"] = d, off
                if d > tol:
                    res["status"] = "fail"
                    res["notes"].append("differs from the reference: %.2f (tolerance %.2f; %.2f%% of values off by more "
                                        "than 40)" % (d, tol, off))
                else:
                    res["notes"].append("like the reference: %.2f (tolerance %.2f)" % (d, tol))
    return res


def raw_input_lines(sc):
    """the scenario's input as stage-2 --input lines (events_to_raw, kept: it is slow on long inputs)"""
    if "_raw" not in sc:
        sc["_raw"] = events_to_raw(sc["events"]) if sc["events"] else []
    return sc["_raw"]


def prepare_run_dir(sc, out):
    """the scenario's run folder with its frames folder emptied and its input written; (frames, input or None)"""
    run_dir = os.path.join(out, "runs", sc["name"])
    frames = os.path.join(run_dir, "frames")
    os.makedirs(frames, exist_ok=True)
    for old in glob.glob(os.path.join(frames, "jfg_*.png")):
        os.remove(old)
    inp = None
    if sc["events"]:
        inp = os.path.join(run_dir, "input.txt")
        with open(inp, "w") as f:
            f.write("# made by port/runner/runner.py from %s\n" % os.path.basename(sc["path"]))
            f.write("\n".join(raw_input_lines(sc)) + "\n")
    return frames, inp


def run_scenario(sc, args, out, img_dir):
    run_dir = os.path.join(out, "runs", sc["name"])
    frames, inp = prepare_run_dir(sc, out)
    input_w = wslpath("-w", inp) if inp else None
    cmd = [EXE] + exe_args(sc, wslpath("-w", os.path.realpath(args.rom)), input_w, wslpath("-w", frames))
    logpath = os.path.join(run_dir, "log.txt")
    wenv = window_env(sc, args)
    window = sc["window"] + (" (hidden)" if wenv else "")
    print("run: %s (%d retraces, window %s)" % (sc["name"], sc["retraces"], window), flush=True)
    rc, stopped, vi, secs, resumed = run_with_states(args, out, [sc], sc, cmd, logpath, wenv, None)
    with open(logpath, encoding="utf-8", errors="replace") as f:
        text = f.read()
    warns = []
    m = UNLOADED_RE.search(text)
    if m and int(m.group(1)):
        warns.append("%s triangles named a vertex slot no G_VTX of their task loaded (a data width? the log's "
                     "`live: task` lines give the triangle lists' addresses)" % m.group(1))
    return judge_run(sc, out, img_dir, {"rc": rc, "stopped": stopped, "vi": vi, "secs": secs, "text": text,
                                         "log": logpath, "frames": frames, "window": window, "warns": warns,
                                         "resumed": resumed})


def judge_run(sc, out, img_dir, run):
    """the scenario's result from its run (exit code, how it was stopped, retraces reached, time, log text,
    pictures); prints the result line and writes result.json"""
    rc, stopped, vi, secs, text = run["rc"], run["stopped"], run["vi"], run["secs"], run["text"]
    frames, logpath, window, warns = run["frames"], run["log"], run["window"], run["warns"]
    lines = text.splitlines()
    fails = []
    if stopped:
        fails.append(stopped)
    elif rc != 0:
        fails.append("exit %s: %s" % (rc, EXIT_MEANING.get(rc, "unexpected exit code")))
    first = next((ln for ln in lines if ln.startswith(("FAULT", "STUB", "WATCHDOG", "FATAL"))), None)
    if first and not stopped:
        fails.append(first.strip())
    if rc == 0 and not stopped:
        if "the window was closed" in text:
            fails.append("the window was closed before the end")
        elif vi < sc["retraces"]:
            fails.append("ended at retrace %d of %d" % (vi, sc["retraces"]))
    cps = []
    for cp in sc["checkpoints"]:
        if cp["at"] > vi:
            cps.append({"at": cp["at"], "label": cp["label"], "status": "fail", "notes": ["not reached"],
                        "thumb": None, "ref_thumb": None, "full": None, "lit": None, "diff": None, "off": None})
        else:
            cps.append(check_picture(sc, cp, frames, os.path.join(out, "refs"), img_dir))
    bad = [c for c in cps if c["status"] == "fail"]
    if bad:
        fails.append("%d of %d checkpoints failed" % (len(bad), len(cps)))
    tail = lines[-40:] if fails else []
    where = name_addresses("\n".join(tail)) if fails and os.path.exists(EXE) else []
    status = "fail" if fails else ("warn" if warns or any(c["status"] == "warn" for c in cps) else "pass")
    result = {"name": sc["name"], "title": sc["title"], "status": status, "fails": fails, "warns": warns, "seconds": secs,
              "retraces": sc["retraces"], "reached": vi, "exit": rc, "window": window, "checkpoints": cps,
              "tail": tail, "where": where, "log": logpath, "picture": sc["picture"], "frames": frames,
              "shared": run.get("shared"), "resumed": run.get("resumed")}
    with open(os.path.join(out, "runs", sc["name"], "result.json"), "w") as f:
        json.dump(result, f, indent=1)
    print("  %s in %.0f s, retrace %d%s" % (status.upper(), secs, vi, (": " + "; ".join(fails + warns))
                                            if fails or warns else ""), flush=True)
    return result


# ---- save states ------------------------------------------------------------------------------------------------
# A scenario whose input is the start of a longer one's (07's files are the start of 08's ...) is that scenario's game
# up to the first read where their controllers differ.  So the shorter one's run saves the machine's state
# (`--state-save`: the exe's latest moment before that read, at most its own end; port/platform/host.c), and the
# longer one starts from it (`--state-load`) instead of replaying the game from the power-on.  docs/runner.md "Save
# states".  A state is used only when:
# - it was made by the same exe and DLLs with the same settings (the key: a hash of them all; the exe checks it);
# - the controller is the same at every read before the moment saved, in both scenarios' inputs (the runner checks it
#   with the inputs, the exe again with a hash of the reads it replaced);
# - the run's first picture comes at least STATE_MARGIN retraces after it (the window's renderer starts afresh with
#   the resumed run, and draws from the next frame on).
# Otherwise, or when the exe refuses the state (exit 6), the scenario runs from the power-on.  The states are in the
# output folder's states\ (one per scenario, the latest): they hold RDRAM, so they are ROM-derived, and never
# belong in the repository.

STATE_MARGIN = 30
STATE_SAVED_RE = re.compile(r"^trace: vi \d+ state saved at retrace (\d+) \(read (\d+)\)", re.M)
STATE_REFUSED_RE = re.compile(r"^state: refused [^\n]*?: ([^\n]*)$", re.M)
_DIGESTS = {}


def states_dir(out):
    d = os.path.join(out, "states")
    os.makedirs(d, exist_ok=True)
    return d


def build_digest(sc):
    """a hash of the exe and, for a run with a window, its DLLs (as built for this run)"""
    files = [EXE] + ([os.path.join(BUILD, d) for d in LIVE_DLLS] if sc["window"] != "none" else [])
    k = tuple(files)
    if k not in _DIGESTS:
        h = hashlib.sha256()
        for p in files:
            with open(p, "rb") as f:
                for chunk in iter(lambda: f.read(1 << 20), b""):
                    h.update(chunk)
        _DIGESTS[k] = h.hexdigest()
    return _DIGESTS[k]


def state_key(sc):
    """what a state must have been made with to be used for sc: the exe, the DLLs and the settings the game sees"""
    return hashlib.sha256((build_digest(sc) + repr(game_settings(sc))).encode()).hexdigest()[:40]


def predecessor(b, everyone):
    """the longest shorter scenario whose input files and lines are the start of b's, with b's settings (or None)"""
    best = None
    for a in everyone:
        if a["name"] == b["name"] or game_settings(a) != game_settings(b) or a["retraces"] >= b["retraces"]:
            continue
        if a["gotos"]:                  # (a run with a level change of its own saves no state)
            continue
        sa = input_sources(a)
        if input_sources(b)[:len(sa)] != sa:
            continue
        if best is None or (a["retraces"], a["name"]) > (best["retraces"], best["name"]):
            best = a
    return best


def save_reads(a, everyone):
    """(whether a's run saves a state, and before which read: None for any): it saves one when a scenario goes on
    from it, before the first read where any of those differs from it"""
    succ = [b for b in everyone if (predecessor(b, everyone) or {}).get("name") == a["name"]]
    if not succ or a["gotos"]:
        return False, None
    ds = [d for d in (first_difference(a, b) for b in succ) if d is not NO_DIVERGENCE]
    return True, (min(ds) if ds else None)


def read_state_info(out, name):
    try:
        with open(os.path.join(states_dir(out), name + ".json"), encoding="utf-8") as f:
            info = json.load(f)
    except (OSError, ValueError):
        return None
    if not os.path.exists(os.path.join(states_dir(out), name + ".state")):
        return None
    return info


def pick_state(members, everyone, out):
    """the latest saved state every one of these scenarios (one run) can start from: (scenario name, info) or None"""
    cps = [c["at"] for m in members for c in m["checkpoints"]]
    first_cp = min(cps) if cps else None
    end = min([m["retraces"] for m in members] + [g[0] for m in members for g in m["gotos"]])
    key = state_key(members[0])
    best = None
    for a in everyone:
        info = read_state_info(out, a["name"])
        if info is None or info.get("key") != key or info["vi"] >= end:
            continue
        if first_cp is not None and info["vi"] + STATE_MARGIN > first_cp:
            continue
        diffs = [first_difference(a, m) for m in members]
        if any(d is not NO_DIVERGENCE and d < info["reads"] for d in diffs):
            continue
        if best is None or info["vi"] > best[1]["vi"]:
            best = (a["name"], info)
    return best


def run_with_states(args, out, members, head, cmd, logpath, wenv, marks):
    """run cmd (head's run, carrying `members`, head included), from a saved state when one fits, saving one when a
    scenario goes on from head; (exit code, why stopped, retrace reached, seconds, {"from", "vi"} or None)"""
    extra, load, tmp, key = [], None, None, None
    if args.states:
        key = state_key(head)
        load = pick_state(members, args.everyone, out)
        save, d = save_reads(head, args.everyone)
        if save:
            tmp = os.path.join(states_dir(out), head["name"] + ".tmp")
            extra = ["--state-save", wslpath("-w", tmp), "--state-key", key]
            if d is not None:
                extra += ["--state-reads", str(d)]
    while True:
        c = list(cmd) + extra
        if load is not None:
            c += ["--state-load", wslpath("-w", os.path.join(states_dir(out), load[0] + ".state"))]
            if "--state-key" not in c:
                c += ["--state-key", key]
            print("  (from %s's saved state at retrace %d)" % (load[0], load[1]["vi"]), flush=True)
        t0 = time.time()
        rc, stopped, vi = run_exe(c, logpath, head, exe_env(wenv), marks, load[1]["vi"] if load else 0)
        secs = time.time() - t0
        if load is not None and rc == 6:
            with open(logpath, encoding="utf-8", errors="replace") as f:
                m = STATE_REFUSED_RE.search(f.read())
            print("  (%s's state refused: %s; from the power-on instead)" % (load[0], m.group(1) if m else "?"),
                  flush=True)
            load = None
            continue
        break
    if tmp is not None:
        with open(logpath, encoding="utf-8", errors="replace") as f:
            m = STATE_SAVED_RE.search(f.read())
        if rc == 0 and not stopped and m and os.path.exists(tmp):
            os.replace(tmp, os.path.join(states_dir(out), head["name"] + ".state"))
            with open(os.path.join(states_dir(out), head["name"] + ".json"), "w", encoding="utf-8") as f:
                json.dump({"vi": int(m.group(1)), "reads": int(m.group(2)), "key": key,
                           "from": load[0] if load else None, "when": time.strftime("%Y-%m-%d %H:%M")}, f)
            print("  (state saved at retrace %s, read %s)" % (m.group(1), m.group(2)), flush=True)
        elif os.path.exists(tmp):
            os.remove(tmp)
    resumed = {"from": load[0], "vi": load[1]["vi"]} if load else None
    return rc, stopped, vi, secs, resumed


# ---- shared runs (--shared) -----------------------------------------------------------------------------------
# A scenario whose input is the start of a longer scenario's input is that scenario's run up to its own last retrace,
# as long as the game sees the same controller at every read before then.  --shared runs each such group (a chain)
# once, as its longest member, saves every member's checkpoint pictures in that one run, and judges each member as
# if it had run alone.  docs/runner.md, "Shared runs", gives the rule; here is how it is checked:
# - before the run (plan_chains): the same settings the game can see, the member's input files (and [input] lines)
#   the start of the longer one's, and no earlier log showing the rule broken;
# - after the run (shared_verdict): the controller states of both inputs are compared read by read; from the first
#   read where they differ (D), the longer one's input must come only after the member's last retrace.  The exe logs
#   `trace: vi V controller read R` at every change of the buttons, and reads only go forward in time, so a logged
#   read R <= D at retrace V > the member's end proves read D came later still.  Without such a line the member is
#   run alone, as without --shared.

READ_LOG_RE = re.compile(r"^trace: vi (\d+) controller read (\d+):", re.M)
VERTEX_LOG_RE = re.compile(r"^live: task \d+: triangle \d+ of the list at \w+ .* names vertex", re.M)
MAX_DUMPS = 256             # the exe keeps at most 256 --dump-frames retraces (port/platform/host.c)
DEFAULT_STATES = False      # --states / --power-on
NO_DIVERGENCE = None        # first_difference(): the two inputs agree at every read


def input_sources(sc):
    """the scenario's input files and [input] lines, in order"""
    s = [("file", x.strip()) for x in (sc["input"] or "").split(",") if x.strip()]
    return s + [("line", ln.split("#", 1)[0].strip()) for ln, _ in sc["input_lines"]]


def game_settings(sc):
    """everything about a run besides its input and length that reaches the exe (or picks the picture checked)"""
    return (sc["window"], sc["picture"], sc["audio"], tuple(sc["extra"].split()), bool(sc["events"]))


def input_states(sc):
    """controller 1 as the exe sees it: [(read, (buttons, x, y))] at every change (before the first: nothing)"""
    if "_states" not in sc:
        st = []
        for ln in raw_input_lines(sc):
            p, b, x, y = ln[1:].split()
            st.append((int(p), (int(b, 16), int(x), int(y))))
        sc["_states"] = st
    return sc["_states"]


def first_difference(a, b):
    """the first read at which the two scenarios' controller states differ, or NO_DIVERGENCE"""
    sa, sb = input_states(a), input_states(b)
    ia = ib = 0
    ca = cb = (0, 0, 0)
    for p in sorted(set([0] + [r for r, _ in sa] + [r for r, _ in sb])):
        while ia < len(sa) and sa[ia][0] <= p:
            ca = sa[ia][1]
            ia += 1
        while ib < len(sb) and sb[ib][0] <= p:
            cb = sb[ib][1]
            ib += 1
        if ca != cb:
            return p
    return NO_DIVERGENCE


def read_times(text):
    """(read, retrace) of every controller read the log names (the exe logs each change of the buttons)"""
    return [(int(m.group(2)), int(m.group(1))) for m in READ_LOG_RE.finditer(text)]


def shared_verdict(times, d, end):
    """whether read d comes after retrace `end`, by these (read, retrace) pairs: ("proven" | "broken" | "unknown" |
    "no data", why)"""
    if d is NO_DIVERGENCE:
        return "proven", "the same controller at every read"
    before = [(v, r) for r, v in times if r <= d]
    after = [(v, r) for r, v in times if r >= d]
    if before and max(before)[0] > end:
        v, r = max(before)
        return "proven", "read %d (input differs from read %d) came at retrace %d, after %d" % (r, d, v, end)
    if after and min(after)[0] <= end:
        v, r = min(after)
        return "broken", "the input differs from read %d, and read %d came at retrace %d, by %d" % (d, r, v, end)
    if after:
        return "unknown", "the input differs from read %d, and no logged read shows whether it came after retrace %d" % (
            d, end)
    return "no data", "no logged read at or past %d" % d


def logged_times(out, name, cache):
    if name not in cache:
        p = os.path.join(out, "runs", name, "log.txt")
        try:
            with open(p, encoding="utf-8", errors="replace") as f:
                cache[name] = read_times(f.read())
        except OSError:
            cache[name] = []
    return cache[name]


def can_ride(sc, head, out, cache):
    """None if sc may ride in head's run (as far as is known before the run), else why not"""
    if game_settings(sc) != game_settings(head):
        return "other settings (window, picture, audio or extra)"
    if [g for g in head["gotos"] if g[0] <= sc["retraces"]] != [g for g in sc["gotos"] if g[0] <= sc["retraces"]]:
        return "another level change (goto) before its end"
    src, hsrc = input_sources(sc), input_sources(head)
    if hsrc[:len(src)] != src:
        return "its input files are not the start of %s's" % head["name"]
    d = first_difference(sc, head)
    if d is NO_DIVERGENCE:
        return None
    # The member's own last log can show the rule broken (up to read d both runs are the same game, so a read at or
    # past d logged by its end means read d came by then); only the longer one's last log can show it kept.
    own, why = shared_verdict(logged_times(out, sc["name"], cache), d, sc["retraces"])
    if own == "broken":
        return "its own last log: %s" % why
    verdict, why = shared_verdict(logged_times(out, head["name"], cache), d, sc["retraces"])
    if verdict != "proven":
        return "%s's last log: %s" % (head["name"], why if verdict != "no data" else "none, or not that far")
    return None


def plan_chains(scs, out):
    """the scenarios in chains: [{"head": longest, "members": [the others riding in its run]}] in file order of the
    heads, and the notes on pairs refused"""
    cache, chains, notes = {}, [], []
    for sc in sorted(scs, key=lambda s: (-s["retraces"], s["name"])):
        placed, refused = False, None
        for ch in chains if sc["window"] != "watch" else []:
            head = ch["head"]
            why = can_ride(sc, head, out, cache) if head["window"] != "watch" else "a watched run"
            dumps = set(c["at"] for s in [head] + ch["members"] + [sc] for c in s["checkpoints"])
            if why is None and len(dumps) > MAX_DUMPS:
                why = "more than %d checkpoints in one run" % MAX_DUMPS
            if why is None:
                ch["members"].append(sc)
                placed = True
                break
            if game_settings(sc) == game_settings(head) and \
                    input_sources(head)[:len(input_sources(sc))] == input_sources(sc):
                refused = "%s runs alone, not in %s's run: %s" % (sc["name"], head["name"], why)
        if not placed:
            chains.append({"head": sc, "members": []})
            if refused:
                notes.append(refused)   # (the shortest longer run it could have ridden in)
    for ch in chains:
        ch["members"].sort(key=lambda s: s["name"])
    chains.sort(key=lambda ch: ch["head"]["name"])
    return chains, notes


def log_until(text, end):
    """the log's lines up to the first that shows a retrace past `end`"""
    keep = []
    for line in text.splitlines(True):
        m = VI_RE.match(line)
        if m and int(next(g for g in m.groups() if g)) > end:
            break
        keep.append(line)
    return "".join(keep)


def run_chain(ch, args, out, img_dir):
    """one shared run: the results of the members it could judge, and [(scenario, why)] to run alone"""
    head, members = ch["head"], ch["members"]
    everyone = [head] + members
    shared = os.path.join(out, "runs", "_shared")
    if os.path.isdir(shared):
        shutil.rmtree(shared)
    frames = os.path.join(shared, "frames")
    os.makedirs(frames)
    inputs = {s["name"]: prepare_run_dir(s, out) for s in everyone}
    run_sc = dict(head)
    run_sc["checkpoints"] = [{"at": a} for a in sorted(set(c["at"] for s in everyone for c in s["checkpoints"]))]
    inp = inputs[head["name"]][1]
    cmd = [EXE] + exe_args(run_sc, wslpath("-w", os.path.realpath(args.rom)), wslpath("-w", inp) if inp else None,
                           wslpath("-w", frames))
    logpath = os.path.join(shared, "log.txt")
    wenv = window_env(head, args)
    window = head["window"] + (" (hidden)" if wenv else "")
    print("shared: %s's run (%d retraces) carries %s" % (head["name"], head["retraces"],
                                                         ", ".join(s["name"] for s in members)), flush=True)
    marks = {s["retraces"]: None for s in everyone}
    rc, stopped, vi, secs, resumed = run_with_states(args, out, everyone, head, cmd, logpath, wenv, marks)
    with open(logpath, encoding="utf-8", errors="replace") as f:
        text = f.read()
    times = read_times(text)
    clean = rc == 0 and not stopped
    results, alone = [], []
    for s in everyone:
        run_dir = os.path.join(out, "runs", s["name"])
        for c in s["checkpoints"]:
            for kind in ("n64", "window"):
                src = os.path.join(frames, "jfg_%06d_%s.png" % (c["at"], kind))
                if os.path.exists(src):
                    shutil.copy2(src, inputs[s["name"]][0])
        if s is head:
            shutil.copy2(logpath, os.path.join(run_dir, "log.txt"))
            warns = []
            m = UNLOADED_RE.search(text)
            if m and int(m.group(1)):
                warns.append("%s triangles named a vertex slot no G_VTX of their task loaded (a data width? the log's "
                             "`live: task` lines give the triangle lists' addresses)" % m.group(1))
            print("run: %s (%d retraces, window %s; the shared run)" % (s["name"], s["retraces"], window), flush=True)
            results.append(judge_run(s, out, img_dir, {
                "rc": rc, "stopped": stopped, "vi": vi, "secs": secs, "text": text, "warns": warns,
                "log": os.path.join(run_dir, "log.txt"), "frames": inputs[s["name"]][0], "window": window,
                "shared": head["name"], "resumed": resumed}))
            continue
        end = s["retraces"]
        if not (vi > end or (vi >= end and clean)):
            alone.append((s, "the shared run ended at retrace %d" % vi))
            continue
        verdict, why = shared_verdict(times, first_difference(s, head), end)
        if verdict != "proven":
            alone.append((s, why))
            continue
        part = log_until(text, end)
        own_log = os.path.join(run_dir, "log.txt")
        with open(own_log, "w", encoding="utf-8") as f:
            f.write("# [runner] %s rode in %s's shared run (runner.py --shared): its log up to retrace %d. %s.\n" % (
                s["name"], head["name"], end, why))
            f.write(part)
        warns = []
        n = len(VERTEX_LOG_RE.findall(part))
        if n:
            warns.append("triangles in %d list(s) named a vertex slot no G_VTX of their task loaded (a data width? the "
                         "log's `live: task` lines give the triangle lists' addresses)" % n)
        reached = marks.get(end)
        fails_time = reached is not None and reached > s["time_limit"]
        print("run: %s (%d retraces, window %s; in %s's shared run)" % (s["name"], end, window, head["name"]),
              flush=True)
        results.append(judge_run(s, out, img_dir, {
            "rc": None if fails_time else 0,
            "stopped": "time limit: the shared run reached retrace %d after %d s (time_limit %d)" % (
                end, reached, s["time_limit"]) if fails_time else None,
            "vi": end, "secs": reached if reached is not None else secs, "text": part, "warns": warns, "log": own_log,
            "frames": inputs[s["name"]][0], "window": window, "shared": head["name"], "resumed": resumed}))
    shutil.rmtree(shared)
    return results, alone


def run_shared(scs, args, out, img_dir):
    """--shared: every chain once, then whatever its run couldn't judge alone; the results in file order"""
    chains, notes = plan_chains(scs, out)
    for n in notes:
        print("shared: %s" % n, flush=True)
    by_name = {}
    for ch in chains:
        if not ch["members"]:
            by_name[ch["head"]["name"]] = run_scenario(ch["head"], args, out, img_dir)
            continue
        results, alone = run_chain(ch, args, out, img_dir)
        for r in results:
            by_name[r["name"]] = r
        for s, why in alone:
            print("shared: %s runs alone: %s" % (s["name"], why), flush=True)
            by_name[s["name"]] = run_scenario(s, args, out, img_dir)
    return [by_name[sc["name"]] for sc in scs]


# ---- recording ----------------------------------------------------------------------------------------------

CHECKPOINT_RE = re.compile(r"#\s*checkpoint retrace (\d+)")
END_RE = re.compile(r"#\s*end: retrace (\d+)")


def recorded_scenario(name, raw_lines, end, from_sc, when):
    """the scenario and input files (text) for a recording: the input in the runner's format, the checkpoints
    marked with F12 (or one near the end), the game's own picture checked (it is the same on every run)"""
    marks = sorted(set(int(m.group(1)) for m in (CHECKPOINT_RE.search(ln) for ln in raw_lines) if m))
    marks = [m for m in marks if 0 < m <= end]
    labels = ["mark %d" % i for i in range(1, len(marks) + 1)]
    if not marks and end > 60:
        marks, labels = [end - 30], ["near the end"]
    origin = "from the boot" if from_sc is None else "from the input of %s up to retrace %d" % (
        from_sc["name"], from_sc["retraces"])
    inp = ["# %s: controller 1 as recorded with `runner.py record` on %s (%s)." % (name, when, origin),
           "# READ  WHAT  [for N]   (docs/runner.md, \"Input\")"] + convert_raw(raw_lines)
    sc = ["# Recorded with `runner.py record` on %s (%s); see docs/runner.md." % (when, origin),
          "title    = %s (recorded)" % name,
          "retraces = %d" % end,
          "window   = fast",
          "picture  = n64           # the game's own picture: the same on every run",
          "input    = %s_input.txt" % name,
          "",
          "[checkpoints]",
          "# RETRACE  [label]      [compare [TOLERANCE]]  [dark]"]
    for m, label in zip(marks, labels):
        sc.append("%-10d %-12s compare" % (m, label))
    return "\n".join(sc) + "\n", "\n".join(inp) + "\n"


def record_paths(name, args):
    """the new scenario's and input's paths, and the scenario to start from (None: the boot); checked before the
    build, so a bad name stops at once"""
    if not re.match(r"^[A-Za-z0-9][A-Za-z0-9_-]*$", name):
        raise ScenarioError("a scenario name is letters, digits, - and _ (e.g. 06_my_walk)")
    # (not the scenario's own name: an input file is looked for next to the scenario first)
    sc_path, in_path = os.path.join(SCENARIOS, name + ".txt"), os.path.join(INPUTS, name + "_input.txt")
    for p in (sc_path, in_path):
        if os.path.exists(p):
            raise ScenarioError("%s already exists: pick another name" % os.path.relpath(p, ROOT))
    from_sc = read_scenario(find_scenarios([args.from_name])[0]) if args.from_name else None
    return sc_path, in_path, from_sc


def record(args, out, name, img_dir):
    """play in the window (from the boot, or from where scenario --from ends) and keep controller 1 as a new
    scenario: port/runner/scenarios/NAME.txt and port/runner/inputs/NAME_input.txt"""
    sc_path, in_path, from_sc = record_paths(name, args)
    rec_dir = os.path.join(out, "record", name)
    frames = os.path.join(rec_dir, "frames")
    os.makedirs(frames, exist_ok=True)
    raw = os.path.join(rec_dir, "recorded.txt")
    env = {"JFG_RECORD": wslpath("-w", raw)}
    if from_sc is not None:
        play = os.path.join(rec_dir, "play.txt")
        with open(play, "w") as f:
            f.write("# made by port/runner/runner.py from %s\n" % os.path.basename(from_sc["path"]))
            f.write("\n".join(events_to_raw(from_sc["events"])) + "\n")
        env.update({"JFG_PLAYBACK": wslpath("-w", play), "JFG_PLAYBACK_UNTIL": str(from_sc["retraces"])})
    cmd = [EXE, wslpath("-w", os.path.realpath(args.rom)), "--vis", str(args.retraces), "--window",
           "--dump-dir", wslpath("-w", frames)]
    print("record: the window opens%s. Play; F12 marks a checkpoint (a picture the scenario will check); close the "
          "window or press Esc to end." % ("" if from_sc is None else " and plays %s's input first, as fast as it goes "
                                          "(up to retrace %d)" % (from_sc["name"], from_sc["retraces"])), flush=True)
    rsc = {"time_limit": 24 * 3600, "hang": 60}
    rc, stopped, vi = run_exe(cmd, os.path.join(rec_dir, "log.txt"), rsc, exe_env(env))
    if not os.path.exists(raw):
        print("record: nothing was recorded (exit %s%s); see %s" % (rc, ", " + stopped if stopped else "",
                                                                    os.path.join(rec_dir, "log.txt")))
        return 1
    with open(raw, encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    ends = [int(m.group(1)) for m in (END_RE.search(ln) for ln in lines) if m]
    end = ends[-1] if ends else vi
    if rc not in (0, None) or stopped:
        print("record: the run ended with exit %s%s; the input up to retrace %d is kept" % (
            rc, ", " + stopped if stopped else "", end))
    if end <= 0:
        print("record: the game never got going; no scenario written")
        return 1
    sc_text, in_text = recorded_scenario(name, lines, end, from_sc, time.strftime("%Y-%m-%d %H:%M"))
    with open(in_path, "w") as f:
        f.write(in_text)
    with open(sc_path, "w") as f:
        f.write(sc_text)
    print("record: wrote %s and %s (%d retraces)" % (os.path.relpath(sc_path, ROOT), os.path.relpath(in_path, ROOT), end))
    if args.no_check:
        return 0
    print("record: playing it back once (window hidden) to check it replays", flush=True)
    args.states = False   # (from the power-on: the check is that the recording replays)
    t0 = time.time()
    result = run_scenario(read_scenario(sc_path), args, out, img_dir)
    info = {"when": time.strftime("%Y-%m-%d %H:%M"), "commit": commit_info(),
            "total": "the recording %s, played back in %s" % (name, fmt_secs(time.time() - t0))}
    path = write_report(out, [result], info)
    print("report: %s" % wslpath("-w", path))
    if not args.no_open:
        open_in_browser(path)
    print("record: %s. Look at the pictures in the report; if they are right, bless them: bless.bat %s" % (
        "it replays to the end" if result["status"] != "fail" else "the play-back FAILED (%s)" % "; ".join(result["fails"]),
        name))
    return 0 if result["status"] != "fail" else 1


# ---- blessing ---------------------------------------------------------------------------------------------

def bless(out, results):
    """the checkpoint pictures of these results become the references"""
    n = 0
    for r in results:
        dst = os.path.join(out, "refs", r["name"])
        os.makedirs(dst, exist_ok=True)
        for c in r["checkpoints"]:
            if c.get("full") and os.path.exists(c["full"]):
                shutil.copy2(c["full"], os.path.join(dst, "%06d_%s.png" % (c["at"], r["picture"])))
                n += 1
        if r["status"] == "fail":
            print("bless: note: %s failed (%s); its pictures were kept all the same" % (r["name"], "; ".join(r["fails"])))
    print("bless: %d pictures are now the references (%s)" % (n, os.path.join(out, "refs")))


def last_results(out, names):
    res = []
    for f in sorted(glob.glob(os.path.join(out, "runs", "*", "result.json"))):
        with open(f) as fh:
            r = json.load(fh)
        if not names or any(r["name"] == n or r["name"].startswith(n) for n in names):
            res.append(r)
    return res


# ---- the report -------------------------------------------------------------------------------------------

CSS = """
:root { --bg:#f7f7f5; --card:#fff; --ink:#1d1d1b; --muted:#6b6b66; --line:#e2e2dc; --pass:#1f7a4d; --pass-bg:#e3f3ea;
  --fail:#b3261e; --fail-bg:#fbe7e5; --warn:#8a5a00; --warn-bg:#fdf1d8; --code:#f0f0ec; }
@media (prefers-color-scheme: dark) { :root { --bg:#161615; --card:#1f1f1d; --ink:#ececE8; --muted:#a0a09a; --line:#33332f;
  --pass:#6fd39f; --pass-bg:#173326; --fail:#ff8a80; --fail-bg:#3a1a17; --warn:#f3c56b; --warn-bg:#3a2d12; --code:#272724; } }
* { box-sizing: border-box; }
body { margin:0; background:var(--bg); color:var(--ink); font:15px/1.5 system-ui, -apple-system, "Segoe UI", sans-serif; }
main { max-width: 1100px; margin: 0 auto; padding: 24px 16px 64px; }
h1 { font-size: 24px; margin: 0 0 4px; }
.sub { color: var(--muted); margin: 0 0 20px; }
.summary { display:flex; flex-wrap:wrap; gap:8px; margin: 0 0 24px; }
.pill { padding: 4px 12px; border-radius: 999px; font-weight:600; font-size: 14px; }
.pass { color: var(--pass); background: var(--pass-bg); } .fail { color: var(--fail); background: var(--fail-bg); }
.warn { color: var(--warn); background: var(--warn-bg); }
table.list { width:100%; border-collapse: collapse; margin: 0 0 28px; background: var(--card); border:1px solid var(--line);
  border-radius: 8px; overflow:hidden; }
table.list td, table.list th { text-align:left; padding: 8px 12px; border-bottom: 1px solid var(--line); vertical-align: top; }
table.list th { color: var(--muted); font-weight: 600; font-size: 13px; }
td.num { font-variant-numeric: tabular-nums; white-space: nowrap; }
section.sc { background: var(--card); border: 1px solid var(--line); border-radius: 8px; padding: 16px; margin: 0 0 20px; }
section.sc h2 { font-size: 18px; margin: 0 0 4px; display:flex; gap: 10px; align-items:center; flex-wrap: wrap; }
.meta { color: var(--muted); font-size: 14px; margin: 0 0 10px; }
ul.why { margin: 0 0 12px; padding-left: 20px; color: var(--fail); }
ul.note { margin: 0 0 12px; padding-left: 20px; color: var(--warn); }
.cps { display:grid; grid-template-columns: repeat(auto-fill, minmax(250px, 1fr)); gap: 12px; }
.cp { border: 1px solid var(--line); border-radius: 6px; padding: 8px; }
.cp img { width: 100%; height: auto; display:block; background:#000; border-radius: 4px; image-rendering: auto; }
.cp .pair { display:grid; grid-template-columns: 1fr 1fr; gap: 4px; }
.cp .cap { font-size: 13px; margin-top: 6px; }
.cp .cap b { font-variant-numeric: tabular-nums; }
.cp .note { color: var(--muted); font-size: 12px; }
.empty { aspect-ratio: 4/3; display:flex; align-items:center; justify-content:center; background: var(--code); color: var(--muted);
  border-radius: 4px; font-size: 13px; }
details { margin-top: 12px; }
pre { background: var(--code); padding: 10px; border-radius: 6px; overflow-x: auto; font-size: 12px; line-height: 1.4; }
a { color: inherit; }
"""


def rel(path, base):
    return os.path.relpath(path, base).replace(os.sep, "/")


def write_report(out, results, info):
    rep = os.path.join(out, "report")
    os.makedirs(rep, exist_ok=True)
    e = html.escape
    counts = {k: sum(1 for r in results if r["status"] == k) for k in ("pass", "warn", "fail")}
    h = ['<!doctype html><html lang="en"><head><meta charset="utf-8">',
         '<meta name="viewport" content="width=device-width, initial-scale=1">',
         "<title>Port test report</title><style>%s</style></head><body><main>" % CSS,
         "<h1>Port test report</h1>",
         '<p class="sub">%s &middot; %s &middot; %s</p>' % (e(info["when"]), e(info["commit"]), e(info["total"])),
         '<div class="summary">']
    for k, word in (("pass", "passed"), ("warn", "passed with notes"), ("fail", "failed")):
        if counts[k]:
            h.append('<span class="pill %s">%d %s</span>' % (k, counts[k], word))
    h.append("</div>")
    if info.get("build_error"):
        h.append('<section class="sc"><h2><span class="pill fail">build failed</span></h2><p>%s</p></section>' %
                 e(info["build_error"]))
    h.append('<table class="list"><tr><th>Scenario</th><th>Result</th><th>Reached</th><th>Time</th><th>Why</th></tr>')
    for r in results:
        h.append('<tr><td><a href="#%s">%s</a></td><td><span class="pill %s">%s</span></td>'
                 '<td class="num">%d / %d</td><td class="num">%s</td><td>%s</td></tr>' % (
                     e(r["name"]), e(r["title"]), r["status"], r["status"].upper(), r["reached"], r["retraces"],
                     fmt_secs(r["seconds"]), e("; ".join((r["fails"] + r.get("warns", []))[:2]))))
    h.append("</table>")
    for r in results:
        h.append('<section class="sc" id="%s"><h2>%s <span class="pill %s">%s</span></h2>' % (
            e(r["name"]), e(r["title"]), r["status"], r["status"].upper()))
        h.append('<p class="meta">%s.txt &middot; retrace %d of %d &middot; %s &middot; window: %s &middot; '
                 'pictures checked: %s &middot; <a href="%s">full log</a></p>' % (
                     e(r["name"]), r["reached"], r["retraces"], fmt_secs(r["seconds"]), e(r["window"]),
                     "the window's" if r["picture"] == "window" else "the game's own (n64)", e(rel(r["log"], rep))))
        if r.get("shared") and r["shared"] != r["name"]:
            h.append('<p class="meta">Run inside %s\'s run (--shared): the same input up to retrace %d.</p>' % (
                e(r["shared"]), r["retraces"]))
        if r.get("resumed"):
            h.append('<p class="meta">Started from %s\'s saved state at retrace %d (save states: the same game up to '
                     'there).</p>' % (e(r["resumed"]["from"]), r["resumed"]["vi"]))
        if r["fails"]:
            h.append('<ul class="why">%s</ul>' % "".join("<li>%s</li>" % e(f) for f in r["fails"]))
        if r.get("warns"):
            h.append('<ul class="note">%s</ul>' % "".join("<li>%s</li>" % e(f) for f in r["warns"]))
        if r["checkpoints"]:
            h.append('<div class="cps">')
            for c in r["checkpoints"]:
                h.append('<div class="cp">')
                if c["thumb"] and c["ref_thumb"]:
                    h.append('<div class="pair"><a href="%s"><img src="%s" alt="retrace %d"></a><img src="%s" '
                             'alt="reference"></div>' % (e(rel(c["full"], rep)), e(rel(c["thumb"], rep)), c["at"],
                                                         e(rel(c["ref_thumb"], rep))))
                elif c["thumb"]:
                    h.append('<a href="%s"><img src="%s" alt="retrace %d"></a>' % (
                        e(rel(c["full"], rep)), e(rel(c["thumb"], rep)), c["at"]))
                else:
                    h.append('<div class="empty">no picture</div>')
                cap = "retrace <b>%d</b>" % c["at"]
                if c["label"]:
                    cap += " &middot; %s" % e(c["label"])
                h.append('<div class="cap"><span class="pill %s">%s</span> %s</div>' % (
                    c["status"], c["status"].upper(), cap))
                notes = list(c["notes"])
                if c["lit"] is not None:
                    notes.insert(0, "%.1f%% lit" % c["lit"])
                if c["thumb"] and c["ref_thumb"]:
                    notes.append("left: this run, right: the reference")
                for n in notes:
                    h.append('<div class="note">%s</div>' % e(n))
                if c.get("other"):
                    h.append('<div class="note"><a href="%s">%s</a></div>' % (
                        e(rel(c["other"], rep)), "the window's picture" if r["picture"] == "n64" else "the game's own picture"))
                h.append("</div>")
            h.append("</div>")
        if r["tail"]:
            h.append("<details open><summary>The end of the log</summary><pre>%s</pre></details>" % e("\n".join(r["tail"])))
        if r["where"]:
            h.append("<details open><summary>Where (addresses in the log, named)</summary><pre>%s</pre></details>" %
                     e("\n".join(r["where"])))
        h.append("</section>")
    h.append('<p class="sub">Made by port/runner/runner.py. The pictures come from your ROM: keep them out of the '
             "repository.</p></main></body></html>")
    path = os.path.join(rep, "index.html")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(h))
    return path


def fmt_secs(s):
    s = int(round(s))
    return "%d:%02d" % (s // 60, s % 60) if s >= 60 else "%d s" % s


def commit_info():
    r = subprocess.run(["git", "log", "-1", "--format=%h %s"], cwd=ROOT, capture_output=True, text=True)
    d = subprocess.run(["git", "status", "--porcelain", "--untracked-files=no"], cwd=ROOT, capture_output=True,
                       text=True)
    c = r.stdout.strip()[:90] or "(no git)"
    return c + (" (with local changes)" if d.stdout.strip() else "")


def open_in_browser(path):
    try:
        subprocess.run(["explorer.exe", wslpath("-w", path)], cwd="/mnt/c", capture_output=True, timeout=30)
    except (OSError, subprocess.TimeoutExpired):
        print("report: open %s in your browser" % path)


# ---- main ---------------------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0], formatter_class=argparse.RawDescriptionHelpFormatter,
                                 epilog="See docs/runner.md.")
    ap.add_argument("names", nargs="*", help="scenario names, or: list | bless [NAMES] | convert FILE | record NAME")
    ap.add_argument("--bless", action="store_true", help="after the run, keep its checkpoint pictures as the references")
    ap.add_argument("--watch", action="store_true", help="show every scenario at real speed (window = watch)")
    ap.add_argument("--show", action="store_true", help="show the window of `fast` scenarios (by default it is hidden, "
                                                       "off the screen; the pictures are saved either way)")
    ap.add_argument("--from", dest="from_name", metavar="SCENARIO",
                    help="record: play this scenario's input first (as fast as it goes), then hand over to you")
    ap.add_argument("--retraces", type=int, default=0,
                    help="record: stop after this many retraces (default: when you close the window)")
    ap.add_argument("--no-check", action="store_true", help="record: don't play the new scenario back afterwards")
    ap.add_argument("--out", help="where runs, references and the report go (default: JFGPortBuild\\runner in your "
                                  "Windows home folder); a Windows or WSL path")
    ap.add_argument("--rom", default=os.path.join(ROOT, "baserom.us.z64"), help="your ROM (default baserom.us.z64)")
    ap.add_argument("--no-build", action="store_true", help="use the exe as it is")
    ap.add_argument("--dll", choices=("auto", "copy", "build"), default="auto",
                    help="the window's DLL: build it when its sources changed (auto), only copy it, or always build")
    ap.add_argument("--live-dir", help="the DLL's build folder (default: JFGPortBuild in your Windows home folder)")
    ap.add_argument("--no-open", action="store_true", help="don't open the report in the browser")
    ap.add_argument("--shared", action="store_true",
                    help="run a scenario inside a longer one's run when that is proved to be the same game up to its end "
                         "(docs/runner.md, \"Shared runs\"); `chains` lists what would share")
    ap.add_argument("--states", dest="states", action="store_true", default=DEFAULT_STATES,
                    help="start each scenario from the saved state of the one its input goes on from, and save one for "
                         "the next (docs/runner.md, \"Save states\")%s" % (" (the default)" if DEFAULT_STATES else ""))
    ap.add_argument("--power-on", dest="states", action="store_false",
                    help="play every scenario from the power-on, saving and using no states%s" % (
                        "" if DEFAULT_STATES else " (the default)"))
    args = ap.parse_args()
    names = args.names

    try:
        if names[:1] == ["list"]:
            for f in find_scenarios([]):
                sc = read_scenario(f)
                print("%-28s %6d retraces  window %-5s  %d checkpoints  %s" % (
                    sc["name"], sc["retraces"], sc["window"], len(sc["checkpoints"]), sc["title"]))
            return 0
        if names[:1] == ["convert"]:
            if len(names) != 2:
                raise ScenarioError("convert takes one file")
            with open(names[1], encoding="utf-8") as f:
                print("\n".join(convert_raw(f.read().splitlines())))
            return 0
    except ScenarioError as err:
        print("runner: %s" % err)
        return 2

    home = None
    if args.out:
        out = wslpath("-u", args.out) if re.match(r"^[A-Za-z]:\\|^\\\\", args.out) else args.out
    else:
        home = windows_home()
        out = os.path.join(home, "JFGPortBuild", "runner")
    if args.live_dir:
        args.live_dir = wslpath("-u", args.live_dir) if re.match(r"^[A-Za-z]:\\", args.live_dir) else args.live_dir
    else:
        args.live_dir = os.path.join(home or windows_home(), "JFGPortBuild")
    if not out.startswith("/mnt/"):
        print("runner: --out must be on a Windows drive (/mnt/c/...), so the exe can write its pictures there")
        return 2
    os.makedirs(out, exist_ok=True)

    if names[:1] == ["chains"]:
        try:
            chains, notes = plan_chains([read_scenario(f) for f in find_scenarios(names[1:])], out)
        except ScenarioError as err:
            print("runner: %s" % err)
            return 2
        for ch in chains:
            print("%-28s %s" % (ch["head"]["name"], ("carries " + ", ".join(s["name"] for s in ch["members"]))
                                if ch["members"] else "alone"))
        for n in notes:
            print("  %s" % n)
        return 0

    if names[:1] == ["bless"]:
        res = last_results(out, names[1:])
        if not res:
            print("bless: no earlier run found in %s" % os.path.join(out, "runs"))
            return 1
        bless(out, res)
        return 0

    if names[:1] == ["record"]:
        if len(names) != 2:
            print("runner: record takes one name: the new scenario's (e.g. record 06_my_walk)")
            return 2
        if not os.path.exists(args.rom):
            print("runner: no ROM at %s (give --rom)" % args.rom)
            return 2
        img_dir = os.path.join(out, "report", "img")
        os.makedirs(img_dir, exist_ok=True)
        try:
            record_paths(names[1], args)
            err = None if args.no_build else build(args, out, True)
            if err:
                print("build: FAILED: %s" % err)
                return 1
            return record(args, out, names[1], img_dir)
        except ScenarioError as err2:
            print("runner: %s" % err2)
            return 2

    try:
        files = find_scenarios(names)
        scs = [read_scenario(f) for f in files]
    except ScenarioError as err:
        print("runner: %s" % err)
        return 2
    # every scenario (for save states: which one goes on from which), the ones to run among them
    picked = {sc["name"]: sc for sc in scs}
    args.everyone = []
    for f in find_scenarios([]):
        name = os.path.basename(f)[:-4]
        if name in picked:
            args.everyone.append(picked[name])
            continue
        try:
            args.everyone.append(read_scenario(f))
        except ScenarioError:
            pass
    if not scs:
        print("runner: no scenarios in %s" % SCENARIOS)
        return 2
    if args.watch:
        for sc in scs:
            sc["window"] = "watch"
            sc["time_limit"] = max(sc["time_limit"], sc["retraces"] // 60 + 180)
    if not os.path.exists(args.rom):
        print("runner: no ROM at %s (give --rom)" % args.rom)
        return 2

    t0 = time.time()
    info = {"when": time.strftime("%Y-%m-%d %H:%M"), "commit": commit_info()}
    rep = os.path.join(out, "report")
    img_dir = os.path.join(rep, "img")
    os.makedirs(img_dir, exist_ok=True)
    for old in glob.glob(os.path.join(img_dir, "*.png")):
        os.remove(old)
    results = []
    err = None if args.no_build else build(args, out, any(sc["window"] != "none" for sc in scs))
    if err:
        print("build: FAILED: %s" % err)
        info["build_error"] = err
    elif not os.path.exists(EXE):
        info["build_error"] = "no exe at %s" % EXE
    elif args.shared:
        results = run_shared(scs, args, out, img_dir)
    else:
        for sc in scs:
            results.append(run_scenario(sc, args, out, img_dir))
    info["total"] = "%d scenarios in %s" % (len(results), fmt_secs(time.time() - t0))
    path = write_report(out, results, info)
    print("report: %s" % wslpath("-w", path))
    if args.bless and results:
        bless(out, results)
    if not args.no_open:
        open_in_browser(path)
    ok = not info.get("build_error") and all(r["status"] != "fail" for r in results)
    print("runner: %s" % ("all passed" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
