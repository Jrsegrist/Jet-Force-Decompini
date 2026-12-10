#!/usr/bin/env python3
"""Calls that leave the callee reading arguments the caller never passed (or passed at another width).

On the N64 a call passes its first four arguments in a0-a3, so a function the original wrote taking nothing,
or called with fewer arguments than it has parameters, still hands the callee whatever those registers held:
usually the caller's own arguments, passed on untouched. That is how a few ROM functions really work (round 92's
func_m003_1477C, round 93's func_m003_0CF40). On the host the arguments are on the stack, and the missing
ones are garbage. A float passed through a call with no prototype is promoted to double, which on the host
also shifts every later argument.

This tool compiles every game C file the port builds (src/*.c, src/modules/*.c, port/game/*.c) with the port's
own flags (stage 1/2: PORT_HOST, NON_MATCHING) and reads clang's AST:

  SHORT       a call through a declaration with no prototype that passes fewer arguments than the
              function's C definition (in any file) has parameters;
  PROTOSHORT  the same through a prototype that disagrees with the definition;
  FLOATPARAM  an unprototyped call to a function whose definition takes an f32: the argument arrives as a double.

With --trap it also checks main's calls into the modules (the trap, func_80054530), whose targets only the
ROM's import table knows (port/tools/rl_calls.py, from YOUR ROM; that output is never committed):

  TRAPSHORT   a site passing fewer arguments than its target's definition has parameters;
  TRAPFLOAT   a site passing a double where its target takes an f32.

Each hit still has to be read: a parameter that is written before it is read (m117's spawnLight) is harmless.
To fix one, find what the ROM's register held at the call (the caller's code) and pass that in a whole-body
PORT_HOST twin of the caller.

Usage (from the repository root, after `make`):
  port/tools/argcheck.py [--trap] [--rom baserom.us.z64] [--jobs N]
"""
import argparse
import collections
import concurrent.futures
import glob
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import stage1 as s1  # noqa: E402

TARGET = "i686-w64-mingw32"
FLAGS = [("--target=" + TARGET if a.startswith("--target=") else a) for a in s1.COMMON if a != "-c"]
FLAGS += ["-fsyntax-only", "-Xclang", "-ast-dump", "-fno-color-diagnostics"]

NODE = re.compile(r"^([ |`-]*)([A-Za-z]+)")
# a node's start: `<file:L:C`, `<line:L:C` or `<col:C` (the same line as the node before)
LOC = re.compile(r"<(?:[\w./-]+\.[ch]|line):(\d+):\d+")
FILE_LOC = re.compile(r"<([\w./-]+\.[ch]):\d+:")
# a reference to a function: the expression's type (as seen at the call), then the function's name
FUNC_REF = re.compile(r"'([^']*)'(?::'[^']*')? Function 0x[0-9a-f]+ '(\w+)'")
DECL = re.compile(r"FunctionDecl 0x[0-9a-f]+ (?:prev 0x[0-9a-f]+ )?<[^>]*> (?:col:\d+|line:\d+:\d+|[\w./-]+:\d+:\d+)"
                  r"(?: used| referenced| implicit| invalid)* (\w+) '([^']*)'")
TRAP = "func_80054530"


def game_files():
    return sorted(glob.glob("src/*.c")) + sorted(glob.glob("src/modules/*.c")) + sorted(glob.glob("port/game/*.c"))


def scan(path):
    """(path, {name: (parameter count, type, path)} of the definitions, [call dicts]) from one file's AST"""
    inc = s1.MOD_INC if path.startswith("src/modules/") else s1.GAME_INC
    p = subprocess.Popen([s1.CLANG] + FLAGS + inc + [path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         text=True, errors="replace")
    defs, calls = {}, []
    stack = []   # (depth, kind, info)
    line = 0
    in_file = False

    def close(done):
        if done[1] == "CallExpr" and done[2]["callee"] is not None:
            calls.append(done[2])
        elif done[1] == "FunctionDecl" and done[2]["body"]:
            defs[done[2]["name"]] = (done[2]["nparams"], done[2]["type"], path)

    for raw in p.stdout:
        m = NODE.match(raw)
        if not m:
            continue
        depth = len(m.group(1)) // 2
        kind = m.group(2)
        fm = FILE_LOC.search(raw)
        if fm:
            in_file = fm.group(1) == path
        lm = LOC.search(raw)
        if lm:
            line = int(lm.group(1))
        while stack and stack[-1][0] >= depth:
            close(stack.pop())
        parent = stack[-1] if stack else None
        if kind == "CallExpr":
            stack.append((depth, kind, {"callee": None, "type": "", "nargs": -1, "file": path, "line": line,
                                        "here": in_file, "promoted": []}))
        elif kind == "FunctionDecl" and depth == 1:
            d = DECL.search(raw)
            stack.append((depth, kind, {"name": d.group(1) if d else "?", "type": d.group(2) if d else "",
                                        "nparams": 0, "body": False}))
        else:
            stack.append((depth, kind, None))
        if parent is not None and parent[0] == depth - 1:
            if parent[1] == "CallExpr":
                parent[2]["nargs"] += 1
                if parent[2]["nargs"] > 0 and "'double' <FloatingCast>" in raw:
                    parent[2]["promoted"].append(parent[2]["nargs"])
            elif parent[1] == "FunctionDecl":
                if kind == "ParmVarDecl":
                    parent[2]["nparams"] += 1
                elif kind == "CompoundStmt":
                    parent[2]["body"] = True
        # the callee: the first function reference under a call's first child
        if kind == "DeclRefExpr":
            for fr in reversed(stack[:-1]):
                if fr[1] == "CallExpr":
                    if fr[2]["callee"] is None and fr[2]["nargs"] == 0:
                        f = FUNC_REF.search(raw)
                        if f:
                            fr[2]["callee"], fr[2]["type"] = f.group(2), f.group(1)
                    break
    while stack:
        close(stack.pop())
    p.wait()
    return path, defs, calls


def param_types(ftype):
    if ftype.endswith("()"):
        return []
    return [t.strip() for t in ftype.split("(", 1)[-1].rstrip(")").split(",")]


def is_float(t):
    return re.match(r"(f32|float)$", t) is not None


def check_calls(defs, calls):
    hits = []
    for c in calls:
        if not c["here"] or c["callee"] is None or c["callee"].startswith(TRAP):
            continue
        d = defs.get(c["callee"])
        if d is None or d[1].endswith("...)"):
            continue
        where = "%s:%d %s" % (c["file"], c["line"], c["callee"])
        noproto = c["type"].endswith("()")
        if c["nargs"] < d[0]:
            hits.append("%s %s passes %d of %d (definition '%s' in %s)" % (
                "SHORT" if noproto else "PROTOSHORT", where, c["nargs"], d[0], d[1], d[2]))
        elif noproto and any(is_float(t) for t in param_types(d[1])):
            hits.append("FLOATPARAM %s: no prototype in scope, the definition '%s' (%s) takes an f32"
                        % (where, d[1], d[2]))
    return hits


def check_trap(defs, calls, rom):
    """main's module calls against their targets (rl_calls.py's table from the ROM)"""
    import rl_calls
    from n64elf import Elf
    imports, syms, text_size = rl_calls.rom_tables(rl_calls.load_rom(rom))
    elf = Elf("build/jfg.us.elf")
    ranges = rl_calls.map_ranges("build/jfg.us.map")
    out = []
    for path in sorted(glob.glob("src/*.c")):
        if TRAP in open(path, encoding="utf-8", errors="replace").read():
            rl_calls.report(path, elf, ranges, imports, syms, text_size, out)
    target = {}
    unplaced = collections.Counter()
    cur = None
    for s in out:
        m = re.match(r"== (\S+):", s)
        if m:
            cur = m.group(1)
        m = re.search(r"#\d+\s+-> (\S+)\s+(\S+\.c):(\d+)", s)
        if m:
            target[("src/" + m.group(2), int(m.group(3)))] = m.group(1)
        elif re.search(r"#\d+\s+-> ", s):
            unplaced[cur] += 1
    byline = collections.defaultdict(list)
    for c in calls:
        if c["callee"] and c["callee"].startswith(TRAP) and c["here"]:
            byline[(c["file"], c["line"])].append(c)
    hits, checked, notes = [], 0, []
    for key, tgt in sorted(target.items()):
        cs = byline.get(key)
        d = defs.get(tgt)
        if not cs or d is None:
            notes.append("%s:%d -> %s: %s" % (key[0], key[1], tgt, "no trap call parsed on that line" if not cs
                                                else "the target has no C definition by that name"))
            continue
        checked += 1
        c = cs[0]
        types = param_types(d[1])
        if c["nargs"] < d[0]:
            hits.append("TRAPSHORT %s:%d -> %s passes %d of %d (definition '%s')" % (
                key[0], key[1], tgt, c["nargs"], d[0], d[1]))
        for k in c["promoted"]:
            if k - 1 < len(types) and is_float(types[k - 1]):
                hits.append("TRAPFLOAT %s:%d -> %s: argument %d is a double, the target takes %s" % (
                    key[0], key[1], tgt, k, types[k - 1]))
    return hits, checked, notes, dict(unplaced)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--trap", action="store_true", help="also check main's module calls (needs the ROM)")
    ap.add_argument("--rom", default="baserom.us.z64")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    args = ap.parse_args()
    defs, calls = {}, []
    files = game_files()
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for _, d, c in ex.map(scan, files):
            for k, v in d.items():
                defs.setdefault(k, v)
            calls += c
    print("%d files, %d function definitions, %d calls" % (len(files), len(defs), len(calls)))
    hits = check_calls(defs, calls)
    for h in hits:
        print(h)
    print("%d call(s) to read" % len(hits))
    if args.trap:
        th, checked, notes, unplaced = check_trap(defs, calls, args.rom)
        for n in notes:
            print("note:", n)
        if unplaced:
            print("note: module calls with no source line (rl_calls COUNT MISMATCH or no C body):", unplaced)
        for h in th:
            print(h)
        print("trap: %d sites checked, %d to read" % (checked, len(th)))


if __name__ == "__main__":
    main()
