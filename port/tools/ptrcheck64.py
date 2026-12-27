#!/usr/bin/env python3
"""Pointer-width audit of the port's game C for the x86_64 build (docs/port.md, stage 5).

The x86_64 build keeps N64 RAM at 0x80000000 with N64 layouts: every pointer stored in N64 memory (a record field,
an element of N64 data, a variable the matching build places in RDRAM) must stay 4 bytes (`T * N64P`,
port/include/port_n64ptr.h; empty in the IDO and 32-bit builds).  This reads clang's AST of every translation unit
the port compiles (x86_64, stage 1's flags, ultralib's headers from the marked copies of ulhdr64.py) and reports what
still has a host-width (8-byte) pointer, or what reads or forms one from N64 memory:

  FIELD  record.field   a pointer field of a record (struct/union) of the game, ultralib or the platform's N64 side
  FNPTR  record.field   a function pointer field (marked with N64P too: llfix64.py casts each call through one)
  VAR    name           a file-scope variable holding a pointer that no C file defines: it lives in N64 memory (main's
                        data image, a module's data in assembly)
  CAST   file:line      a cast to a pointer to a host-width pointer (`*(u8 **) p` reads 8 bytes of N64 memory)
  SIZEOF file:line      sizeof of a host-width pointer type (a table of N64 pointers sized with it is twice as big)
  PADD   file:line      pointer arithmetic with a pointer cast to a signed int (`m += (s32) buf`)

and, for information only (the x86_64 build's IR pass, port/tools/llfix64.py, rewrites every one of them):

  SEXT   file:line      a signed 32-bit int cast to a pointer: an address >= 0x80000000 would sign-extend; llfix64.py
                        makes every int -> pointer conversion of a 32-bit value zero-extend
  VARG   file:line      an N64 pointer passed in a variadic position (4 bytes where the callee reads 8): llfix64.py
                        widens it
  KNR    file:line      the same, passed to a function without a prototype (main's module calls through
                        func_80054530 among them)

Records the port keeps only on the host (the platform's own bookkeeping) are listed in ALLOW with a reason; a
finding is a key ("FIELD record.field", fnmatch patterns allowed: "FIELD HostRec.*").  Exit status 1 when anything
not allowed is found outside the informational kinds.

usage (from the repository root, after `make`):
  port/tools/ptrcheck64.py [--allow FILE] [--out FILE] [--jobs N] [--files F.c ...] [--ulinc DIR]

The commands are stage 1's (port/tools/stage1.py COMMON, for x86_64); the platform's game-side files
(port/platform/*.c except host.c, audio_hostio.c and lockstep.c, port/game/*.c) are read with stage 2's flags.  Adapted from the
Blast Decorps port's port/tools/ptrcheck64.py (MIT, same author).
"""
import argparse
import collections
import concurrent.futures
import fnmatch
import glob
import os
import re
import subprocess
import sys

import stage1 as s1

HERE = os.path.dirname(os.path.abspath(__file__))
INFO = {"SEXT", "VARG", "KNR"}

ANY = re.compile(r"^([ |`-]*)\w+ 0x[0-9a-f]+ ")
# a signed integer of at most 32 bits: sign-extends when cast to a 64-bit pointer
SIGNED32 = {"int", "short", "signed char", "char", "long", "s32", "s16", "s8"}
DECL = re.compile(r"^(?P<indent>[ |`-]*)(?P<kind>RecordDecl|FieldDecl|VarDecl|CStyleCastExpr|TypedefDecl|FunctionDecl)"
                  r" 0x[0-9a-f]+ (?P<rest>.*)$")
TYPE = re.compile(r"'([^']*)'(?::'([^']*)')?")
LOCTOK = re.compile(r"(?:([^\s<>,()]+\.[ch]):(\d+):\d+|line:(\d+):\d+)")
CALLEE_NAME = re.compile(r"\b(?:Function|Var|ParmVar|Field) 0x[0-9a-f]+ '(\w+)'|->(\w+) 0x|\.(\w+) 0x")


def first_type(rest):
    ms = TYPE.findall(rest)
    if not ms:
        return None
    a, b = ms[0]
    return b or a


def host_ptr(t):
    """does type string t (canonical) contain a pointer that is not __ptr32?  (clang prints an address-space
    pointer's qualifiers in front of the pointee, `__uptr __ptr32 unsigned char *`, so count them)"""
    if t is None:
        return False
    if is_fnptr(t):
        # a function pointer (or a pointer to an array): only its own `(*` counts (parameters and return type are
        # the call's, not memory); clang prints its qualifiers before the star or, in an array of them, after it
        return re.search(r"\(\s*(?:__[us]ptr __ptr32\s*\*|\*\s*__ptr32 __[us]ptr)", t) is None
    return t.count("__ptr32") < t.count("*")


def is_fnptr(t):
    return t is not None and re.search(r"\((?:\s*__[us]ptr __ptr32)?\s*\*", t) is not None


def ptr_to_host_ptr(t):
    """T ** or T *const * etc.: a pointer whose pointee is a host-width pointer"""
    if t is None or is_fnptr(t):
        return False
    return t.count("*") >= 2 and t.count("__ptr32") < t.count("*") - 1


def outer_n64(t):
    """is type string t (canonical) an N64 pointer (`T * N64P`): is its outermost pointer __ptr32?  clang prints the
    address space on the pointee, `__uptr __ptr32 char *`, so only `__uptr __ptr32` between the last two `*`
    counts."""
    if t is None or "*" not in t:
        return False
    k = t.rfind("*")
    seg = t[t.rfind("*", 0, k) + 1:k]
    return re.search(r"__[us]ptr __ptr32\b", seg) is not None


def fn_params(t):
    """the parameters of a callee's type: (number of fixed parameters, variadic?, no prototype?), or None"""
    if t is None or not t.rstrip().endswith(")"):
        return None
    s = t.rstrip()
    depth, k = 0, len(s) - 1
    while k >= 0:
        if s[k] == ")":
            depth += 1
        elif s[k] == "(":
            depth -= 1
            if depth == 0:
                break
        k -= 1
    if k < 0:
        return None
    inner = s[k + 1:-1].strip()
    if inner == "":
        return (0, False, True)
    if inner == "void":
        return (0, False, False)
    parts, depth, cur = [], 0, ""
    for ch in inner:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        if ch == "," and depth == 0:
            parts.append(cur.strip())
            cur = ""
        else:
            cur += ch
    parts.append(cur.strip())
    if parts and parts[-1] == "...":
        return (len(parts) - 1, True, False)
    return (len(parts), False, False)


class Found(dict):
    """finding key -> {location: type}: a record field or a variable can be declared in several files"""

    def setdefault(self, key, tv):
        t, where = tv
        dict.setdefault(self, key, {}).setdefault(where, t)


def scan(cmd, f):
    """one translation unit: (findings, file-scope variables defined, pointer externs {name: {where: type}})"""
    r = subprocess.run(cmd + ["-fsyntax-only", "-Xclang", "-ast-dump", "-fno-color-diagnostics", f],
                       capture_output=True, text=True, errors="replace")
    found = Found()
    defined, externs = set(), Found()
    if r.returncode != 0:
        found.setdefault("ERROR %s" % f, ("clang errors: " + r.stderr[-600:].replace("\n", " | "), f))
    stack = []
    curfile, curline = None, 0
    sext = None
    estack = []
    calls = []
    for line in r.stdout.splitlines():
        m = DECL.match(line)
        g0 = ANY.match(line)
        if g0:
            d0 = len(g0.group(1))
            while estack and estack[-1][0] >= d0:
                estack.pop()
            kind0 = re.match(r"^[ |`-]*(\w+)", line).group(1)
            t0 = first_type(line[g0.end():])
            if kind0 == "CStyleCastExpr" and "<PointerToIntegral>" in line and t0 in SIGNED32:
                for d, kd, td in reversed(estack):
                    if kd in ("ParenExpr", "ImplicitCastExpr", "CStyleCastExpr"):
                        continue
                    if kd in ("BinaryOperator", "CompoundAssignOperator") and td and "*" in td:
                        lm2 = LOCTOK.findall(line.split(">")[0] if "<" in line else "")
                        ln = curline
                        for fl, a1, a2 in lm2:
                            ln = int(a1) if fl else int(a2) if a2 else ln
                            break
                        found.setdefault("PADD %s:%d" % (curfile or "?", ln), (t0, "%s:%d" % (curfile, ln)))
                    break
            estack.append((d0, kind0, t0))
        if sext is not None:
            g = ANY.match(line)
            if g and len(g.group(1)) > sext[0]:
                ot = first_type(line[g.end():])
                if ot in SIGNED32 and not re.search(r"\bIntegerLiteral 0x", line):
                    found.setdefault(sext[1], (ot, sext[2]))
                sext = None
        lpart = line.split(">")[0] if "<" in line else ""
        locs = LOCTOK.findall(lpart)
        first = None
        for fl, ln, ln2 in locs:
            if fl:
                curfile, curline = fl, int(ln)
            elif ln2:
                curline = int(ln2)
            if first is None:
                first = (curfile, curline)
        if g0:
            while calls and calls[-1][0] >= d0:
                calls.pop()
            if calls and calls[-1][0] == d0 - 2:
                c = calls[-1]
                idx = c[2]
                c[2] += 1
                if idx == 0:
                    c[3] = fn_params(t0)
                elif c[3] is not None:
                    nfix, var, noproto = c[3]
                    if (noproto or (var and idx - 1 >= nfix)) and outer_n64(t0):
                        k = "KNR" if noproto else "VARG"
                        here = "%s:%d" % (c[1][0] or "?", c[1][1])
                        found.setdefault("%s %s" % (k, here), ("%s arg %d of %s()" % (t0, idx, c[4] or "?"), here))
            elif calls and calls[-1][2] == 1 and calls[-1][4] is None:
                nm = CALLEE_NAME.search(line)
                if nm:
                    calls[-1][4] = nm.group(1) or nm.group(2) or nm.group(3)
            if kind0 == "CallExpr":
                calls.append([d0, first or (curfile, curline), 0, None, None])
        sz = re.search(r"UnaryExprOrTypeTraitExpr 0x[0-9a-f]+ <[^>]*> '[^']*' sizeof '([^']*)'(?::'([^']*)')?", line)
        if sz:
            st = sz.group(2) or sz.group(1)
            if host_ptr(st) and not is_fnptr(st) and st.rstrip().endswith("*"):
                here = "%s:%d" % (curfile or "?", curline)
                found.setdefault("SIZEOF %s" % here, (st, here))
        if not m:
            continue
        depth = len(m.group("indent"))
        kind, rest = m.group("kind"), m.group("rest")
        while stack and stack[-1][0] >= depth:
            stack.pop()
        where = first or (curfile, curline)
        src = "%s:%d" % (where[0] or "?", where[1])
        if kind == "RecordDecl":
            nm = re.search(r"\b(struct|union) (\w+)", rest)
            if nm and nm.group(2) == "definition":
                nm = None
            name = nm.group(2) if nm else "anon@%s:%d" % (where[0] or "?", where[1])
            stack.append((depth, name))
            continue
        if kind in ("TypedefDecl", "FunctionDecl"):
            continue
        t = first_type(rest)
        if kind == "FieldDecl":
            fm = re.search(r"\b(\w+) '", rest)
            fname = fm.group(1) if fm else "?"
            rec = stack[-1][1] if stack else "?"
            if is_fnptr(t) and host_ptr(t):
                found.setdefault("FNPTR %s.%s" % (rec, fname), (t, src))
            elif host_ptr(t):
                found.setdefault("FIELD %s.%s" % (rec, fname), (t, src))
        elif kind == "VarDecl":
            # file-scope only (a direct child of the translation unit: `|-VarDecl` / `` `-VarDecl ``)
            if depth != 2:
                continue
            vm = re.search(r"\b(\w+) '", rest)
            vname = vm.group(1) if vm else "?"
            if not re.search(r"\bextern\b", rest):
                defined.add(vname)
            elif host_ptr(t):
                externs.setdefault(vname, (t, src))
        elif kind == "CStyleCastExpr":
            here = "%s:%d" % (where[0] or "?", where[1])
            if ptr_to_host_ptr(t):
                found.setdefault("CAST %s" % here, (t, src))
            if "<IntegralToPointer>" in rest and t and t.count("__ptr32") < t.count("*"):
                sext = (depth, "SEXT %s" % here, src)
    return found, defined, externs


def commands(ulinc):
    """[(file, clang command)] for every file the port compiles with the game's headers"""
    common = [("--target=x86_64-w64-mingw32" if a.startswith("--target=") else a) for a in s1.COMMON]
    common = [a for a in common if a not in ("-c", "-w", "-DPORT_N64PTR_HOST")] + ["-w"]
    ul =["-I" + ulinc + "/include", "-I" + ulinc + "/include/PR"] if ulinc else []
    if ulinc:
        ul += ["-I" + ulinc]
    out = []
    for gname, files, inc in s1.groups():
        for p in files:
            out.append((p, [s1.CLANG] + common + ul + inc))
    plat = [p for p in sorted(glob.glob("port/platform/*.c")) + sorted(glob.glob("port/game/*.c"))
            if not p.endswith(("/host.c", "/audio_hostio.c", "/lockstep.c"))]
    for p in plat:
        out.append((p, [s1.CLANG] + common + ul + s1.GAME_INC + ["-Iport/platform"]))
    return out


def area(path):
    p = (path or "?").replace("\\", "/")
    for pre, name in (("lib/ultralib/", "ultralib"), ("build/port/ulinc64/", "ultralib"), ("include/modules/", "modules"),
                      ("src/modules/", "modules"), ("include/", "game"), ("src/ultra/", "ultra"), ("src/", "game"),
                      ("port/", "platform")):
        if pre in p:
            return name
    return "other"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--allow", default=os.path.join(HERE, "ptrcheck64_allow.txt"))
    ap.add_argument("--out", default="build/port/ptrcheck64.txt")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--ulinc", default="build/port/ulinc64",
                    help="ultralib's headers with the marks (ulhdr64.py); '' for the plain ones")
    ap.add_argument("--files", nargs="*", help="only these files (their findings; VAR needs every file)")
    ap.add_argument("--src64", metavar="DIR",
                    help="check src64.py's marked copies in DIR (what the x86_64 build compiles) instead of the sources: "
                         "casts, sizeofs and locals are marked there; PADD is then informational (llfix64.py widens "
                         "the sign-extension)")
    args = ap.parse_args()
    ulinc = args.ulinc if args.ulinc and os.path.isdir(args.ulinc) else ""
    if args.src64:
        import src64
        INFO.add("PADD")
        common = [a for a in s1.COMMON if a not in ("-c", "-w", "-DPORT_N64PTR_HOST")] + ["-w"]
        cmds =[(copy, cmd + ["-w"]) for p, copy, cmd in src64.commands64(args.src64)]
        for p in sorted(glob.glob("port/platform/*.c")):
            if not p.endswith(("/host.c", "/audio_hostio.c", "/lockstep.c")):
                cmds.append((p, [s1.CLANG] + common + src64.inc64(s1.GAME_INC, args.src64) + ["-Iport/platform"]))
    else:
        cmds = commands(ulinc)
    if args.files:
        want = set(args.files)
        cmds = [c for c in cmds if c[0] in want]
    allow = set()
    if os.path.exists(args.allow):
        for line in open(args.allow):
            line = line.split("#")[0].strip()
            if line:
                allow.add(line)
    found, defined, externs = {}, set(), {}
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
        for f, d, e in ex.map(lambda c: scan(c[1], c[0]), cmds):
            for k, v in f.items():
                found.setdefault(k, {}).update(v)
            defined |= d
            for k, v in e.items():
                externs.setdefault(k, {}).update(v)
    for name, v in externs.items():
        if name not in defined:
            found.setdefault("VAR %s" % name, {}).update(v)
    bad, info, areas, locs = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    with open(args.out, "w") as o:
        for k in sorted(found):
            kind = k.split()[0]
            ok = any(fnmatch.fnmatchcase(k, a) for a in allow)
            tag = "allowed " if ok else "info " if kind in INFO else ""
            if not ok and kind not in INFO:
                bad[kind] += 1
                locs[kind] += len(found[k])
                areas["%s %s" % (kind, area(sorted(found[k])[0]))] += 1
            elif kind in INFO:
                info[kind] += 1
            # one line per place (a record or a variable declared in several files: every declaration)
            for fl, t in sorted(found[k].items()):
                o.write("%s%s\t%s\t%s\n" % (tag, k, t, fl))
    print("ptrcheck64: %d files; %d findings not allowed %s at %d places %s; by area %s; informational (llfix64.py) "
          "%s (%s)" % (len(cmds), sum(bad.values()), dict(sorted(bad.items())), sum(locs.values()),
                       dict(sorted(locs.items())), dict(sorted(areas.items())), dict(sorted(info.items())), args.out))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
