#!/usr/bin/env python3
"""The game C for the 64-bit build, with 4-byte N64 pointers everywhere the C keeps a pointer in memory
(docs/port.md, stage 5).

The N64 game C was written for 4-byte pointers, and the port's 32-bit build compiles it as it is.  The 64-bit
build keeps the N64 layouts: record fields, data in N64 memory and every variable keep 4-byte pointers
(`T * N64P`, port/include/port_n64ptr.h).  The record fields and N64-memory variables carry the mark in src/
itself (port/tools/mark64.py, checked by ptrcheck64.py); this tool marks the rest in copies under OUT, the files
the 64-bit build compiles (src/, include/ and port/game/ are never changed by it):

  every variable (file-scope or local), field and typedef   all its pointer levels: `T **p` -> `T * N64P * N64P p`
  a function parameter or return type                       all levels but the outermost, which stays in a
                                                            register at host width: `Gfx **dl` -> `Gfx * N64P *dl`
  a cast                                                    the same: `*(u8 **) p` reads 4 bytes
  sizeof(type)                                              all levels: sizeof(u8 *) is 4, as on the N64
  a function pointer (variable, field, typedef)            its own `(*` levels only; its parameters and return
                                                            value are the call's (registers)

So the game C runs with 4-byte pointers in memory, as in the 32-bit build, and host-width pointers only in
registers and at calls.  The places come from clang's AST of the 32-bit build (stage 2's i686 flags, where the
marks are empty and the C compiles cleanly): each declaration's range and name, each cast's and sizeof's range.
A place inside a macro is edited where the macro's text is (its spelling).

usage: port/tools/src64.py [--out DIR] [--jobs N] [--files F.c ...]
"""
import argparse
import bisect
import collections
import concurrent.futures
import glob
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import stage1 as s1  # noqa: E402

TOPS = ("src", "include", "port/game", "lib/ultralib/include", "lib/ultralib/src")
NODE = re.compile(r"^(?P<indent>[ |`-]*)(?P<kind>\w+) 0x[0-9a-f]+ (?:(?:prev|parent) 0x[0-9a-f]+ )*(?P<rest>.*)$")
LOC = re.compile(r"(?:line:(?P<l2>\d+):(?P<c2>\d+)|col:(?P<c3>\d+)|(?P<inv>invalid sloc)"
                 r"|(?P<file><scratch space>|<built-in>|[^\s:<>,']+):(?P<l1>\d+):(?P<c1>\d+))")
TYPE = re.compile(r"'([^']*)'(?::'([^']*)')?")
FN_TYPE = re.compile(r"\(\*+(?:\[\d*\])*\)\s*\(")
DECLS = ("FieldDecl", "VarDecl", "TypedefDecl", "ParmVarDecl", "FunctionDecl")


class LocState:
    def __init__(self):
        self.file, self.line = None, 0

    def parse(self, s, i):
        """one location at s[i:] (with an optional ` <Spelling=...>`): ((file, line, col), spelling or None, end)"""
        m = LOC.match(s, i)
        if not m:
            return None, None, i
        if m.group("inv"):
            loc = None
        elif m.group("file"):
            self.file, self.line = m.group("file"), int(m.group("l1"))
            loc = (self.file, self.line, int(m.group("c1")))
        elif m.group("l2"):
            self.line = int(m.group("l2"))
            loc = (self.file, self.line, int(m.group("c2")))
        else:
            loc = (self.file, self.line, int(m.group("c3")))
        j = m.end()
        spell = None
        if s.startswith(" <Spelling=", j):
            spell, _, j = self.parse(s, j + len(" <Spelling="))
            j += 1  # '>'
        return loc, spell, j


def scan(cmd, path):
    """one translation unit: (places [dict], parameters whose address the C takes {(function, index)}) or
    (None, clang's errors)"""
    r = subprocess.run(cmd + ["-fsyntax-only", "-Xclang", "-ast-dump", "-fno-color-diagnostics", path],
                       capture_output=True, text=True, errors="replace")
    if r.returncode != 0:
        return None, r.stderr[-2000:]
    st = LocState()
    places, taken = [], set()
    funcs = {}       # indent -> [function name, parameters so far]
    params = {}      # ParmVarDecl address -> (function, index)
    lines = r.stdout.splitlines()
    for idx, line in enumerate(lines):
        m = NODE.match(line)
        if not m:
            continue
        kind, rest = m.group("kind"), m.group("rest")
        indent = len(m.group("indent"))
        begin = bspell = name = nspell = None
        j = 0
        if rest.startswith("<"):
            begin, bspell, j = st.parse(rest, 1)
            if rest.startswith(", ", j):
                _, _, j = st.parse(rest, j + 2)
            j = rest.find(">", j) + 1
            if rest.startswith(" ", j) and LOC.match(rest, j + 1):
                name, nspell, j = st.parse(rest, j + 1)
        if kind == "UnaryOperator" and "prefix '&'" in rest and idx + 1 < len(lines):
            dm = re.search(r"DeclRefExpr 0x[0-9a-f]+ .* ParmVar (0x[0-9a-f]+) ", lines[idx + 1])
            if dm and dm.group(1) in params:
                taken.add(params[dm.group(1)])
            continue
        if kind not in DECLS and kind not in ("CStyleCastExpr", "UnaryExprOrTypeTraitExpr"):
            continue
        tm = TYPE.search(rest, j)
        t = (tm.group(2) or tm.group(1)) if tm else ""
        if kind in DECLS:
            nm = re.match(r"\s*(?:(?:used|referenced|invalid|implicit) )*(\w+) '", rest[j:])
            if kind == "FunctionDecl":
                funcs[indent] = [nm.group(1) if nm else None, 0]
                if re.search(r"\bimplicit\b", rest[:tm.start() if tm else len(rest)]):
                    continue
            fi = None
            if kind == "ParmVarDecl":
                f = funcs.get(indent - 2)
                if f and f[0]:
                    fi = (f[0], f[1])
                    f[1] += 1
                    params["0x" + line.split(" 0x", 1)[1].split()[0]] = fi
            if begin is None or name is None:
                continue
            places.append(dict(kind=kind, begin=begin, bspell=bspell, name=name, nspell=nspell, type=t,
                               ident=nm.group(1) if nm else None, fi=fi))
        elif kind == "CStyleCastExpr":
            if begin is not None:
                places.append(dict(kind=kind, begin=begin, bspell=bspell, name=None, nspell=None, type=t,
                                   ident=None, fi=None, tu=path))
        else:
            sm = re.search(r"\bsizeof '([^']*)'(?::'([^']*)')?", rest)
            if not sm or begin is None:
                continue
            # the type form has no child expression
            nxt = NODE.match(lines[idx + 1]) if idx + 1 < len(lines) else None
            if nxt and len(nxt.group("indent")) > indent:
                continue
            places.append(dict(kind="sizeof", begin=begin, bspell=bspell, name=None, nspell=None,
                               type=sm.group(2) or sm.group(1), ident=None, fi=None))
    return places, taken


class Text:
    def __init__(self, path):
        self.data = open(path, "rb").read().decode("latin-1")
        self.starts = [0] + [m.end() for m in re.finditer("\n", self.data)]

    def off(self, line, col):
        if line - 1 >= len(self.starts):
            return None
        return self.starts[line - 1] + col - 1


def stars(text, a, b):
    """the pointer stars of text[a:b] outside comments, [] and {}: [(offset, paren depth)]"""
    out, i, depth, sq, br = [], a, 0, 0, 0
    while i < b:
        c = text[i]
        if text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = (j + 2) if j >= 0 else b
            continue
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = j if j >= 0 else b
            continue
        if c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
        elif c == "[":
            sq += 1
        elif c == "]":
            sq -= 1
        elif c == "{":
            br += 1
        elif c == "}":
            br -= 1
        elif c == "*" and not sq and not br:
            out.append((i, depth))
        i += 1
    return out


def matching(text, i):
    """index of the ')' closing the '(' at text[i]"""
    depth = 0
    while i < len(text):
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return None


def param_end(text, i):
    depth = 0
    while i < len(text):
        c = text[i]
        if c in "([":
            depth += 1
        elif c in ")]":
            if depth == 0:
                return i
            depth -= 1
        elif c == "," and depth == 0:
            return i
        i += 1
    return i


def want(path):
    p = os.path.normpath(path).replace(os.sep, "/")
    return any(p == t or p.startswith(t + "/") for t in TOPS)


def fn_param_stars(text, k):
    """the stars to mark in the parameter list starting with the '(' at text[k]: every pointer level of each
    parameter but its outermost (as for a function's own parameters)"""
    e = matching(text, k)
    if e is None:
        return []
    out, depth, start = [], 0, k + 1
    for i in range(k + 1, e + 1):
        c = text[i]
        if c in "([{":
            depth += 1
        elif c in ")]}" and i != e:
            depth -= 1
        if (c == "," and depth == 0) or i == e:
            ss = [o for o, d in stars(text, start, i) if d == 0]
            out += ss[:-1]
            start = i + 1
    return out


def fn_list_after(text, a, b):
    """for a function-pointer declarator in text[a:b] ... : the '(' of its parameter list (after the `(*...)`)"""
    k = text.find("(*", a, b + 400)
    if k < 0:
        return None
    e = matching(text, k)
    if e is None:
        return None
    m = re.compile(r"\s*\(").match(text, e + 1)
    return m.end() - 1 if m else None


def macro_args(text, k):
    """[(start, end)] of the arguments of the call whose '(' is text[k]"""
    e = matching(text, k)
    if e is None:
        return []
    out, i = [], k + 1
    while i <= e:
        j = param_end(text, i)
        out.append((i, j))
        if j >= e:
            break
        i = j + 1
    return out


def macro_arg_stars(texts, tx, k, e, own, t, tu):
    """a cast in a macro whose type comes from a parameter (`#define F(o, type) (*(type *) o)`, used as
    `F(obj, Rec **)`): the AST has only the macro's text, so the uses in the translation unit's own file are
    marked, at the argument: (file, its stars) or None.  An argument is taken when it is a type whose stars and the
    macro's own make the cast's; every level is marked but the outermost (the macro's last star, or the argument's
    last when the macro has none)."""
    if "(" in t or tu is None or not want(tu):
        return None
    ls = tx.data.rfind("\n", 0, k) + 1
    dm = re.compile(r"[ \t]*#[ \t]*define[ \t]+(\w+)\(([^)]*)\)").match(tx.data, ls)
    if not dm:
        return None
    params = [p.strip() for p in dm.group(2).split(",")]
    inner = set(re.findall(r"\w+", tx.data[k + 1:e]))
    idx = [i for i, p in enumerate(params) if p in inner]
    if len(idx) != 1:
        return None
    idx = idx[0]
    path = os.path.normpath(tu).replace(os.sep, "/")
    if path not in texts:
        texts[path] = Text(path)
    ut = texts[path]
    offs = []
    for m in re.finditer(r"\b%s\s*\(" % re.escape(dm.group(1)), ut.data):
        if re.match(r"[ \t]*#[ \t]*define\b", ut.data[ut.data.rfind("\n", 0, m.start()) + 1:]):
            continue
        args = macro_args(ut.data, m.end() - 1)
        if idx >= len(args):
            continue
        i, j = args[idx]
        ss = stars(ut.data, i, j)
        # a type name and its stars, no more (an expression argument is never a type)
        if ss and len(ss) + own == t.count("*") and re.match(r"^\s*[A-Za-z_][\w\s]*\*[\s*]*$", ut.data[i:j]):
            offs += [o for o, _ in (ss if own else ss[:-1])]
    return (path, offs) if offs else None


def edits_for(place, texts, taken):
    """(file, [offsets of the stars to mark]) for one place, or (None, None)"""
    kind, begin, bspell, name, nspell, t = (place[k] for k in ("kind", "begin", "bspell", "name", "nspell", "type"))
    loc = bspell if bspell else begin
    if loc is None or loc[0] is None or not want(loc[0]):
        return None, None
    path = os.path.normpath(loc[0]).replace(os.sep, "/")
    if path not in texts:
        if not os.path.exists(path):
            return None, None
        texts[path] = Text(path)
    tx = texts[path]
    a = tx.off(loc[1], loc[2])
    if a is None:
        return None, None
    is_fn = FN_TYPE.search(t) is not None
    if kind in ("CStyleCastExpr", "sizeof"):
        k = a if kind == "CStyleCastExpr" else tx.data.find("(", a)
        if kind == "sizeof" and not tx.data.startswith("sizeof", a):
            return None, None
        if k < 0 or tx.data[k] != "(":
            return None, None
        e = matching(tx.data, k)
        if e is None:
            return None, None
        ss = stars(tx.data, k + 1, e)
        if is_fn:
            pl = fn_list_after(tx.data, k + 1, e)
            return path, (fn_param_stars(tx.data, pl) if pl is not None and pl < e else [])
        if kind == "CStyleCastExpr":
            if len(ss) < t.count("*") and not is_fn:
                got = macro_arg_stars(texts, tx, k, e, len(ss), t, place.get("tu"))
                if got:
                    return got
            return path, [o for o, _ in ss[:-1]]
        return path, [o for o, _ in ss]
    # declarations: the text from the range's start to the name (both in the same file, not in a macro)
    if bspell or nspell or name is None or name[0] != begin[0]:
        return None, None
    named = place["ident"] is not None
    if kind == "ParmVarDecl" and not named:
        b = param_end(tx.data, a)
    else:
        b = tx.off(name[1], name[2])
        # the name must be where the AST says (else the location is not what it seems: leave it)
        if b is None or not tx.data.startswith(place["ident"], b):
            return None, None
    if b is None or b < a:
        return None, None
    if "*/" in tx.data[a:b] and "/*" not in tx.data[a:b]:
        return None, None
    # one declaration: no ';' or directive between its start and its name outside braces (a start inside a macro
    # definition is printed as that, with the name where the macro is used)
    flat = re.sub(r"\{[^{}]*\}", "", re.sub(r"\{[^{}]*\}", "", tx.data[a:b]))
    if ";" in flat or "#" in flat:
        return None, None
    seg_a = a
    # several declarators sharing one type (`T *a, *b;`): only this one's stars
    depth, k = 0, a
    while k < b:
        c = tx.data[k]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == "," and depth == 0:
            seg_a = k + 1
        k += 1
    ss = stars(tx.data, seg_a, b)
    if kind == "FunctionDecl":
        if "(" in tx.data[seg_a:b]:
            return None, None
        return path, [o for o, _ in ss[:-1]]
    extra = []
    if is_fn:
        # its own `(*` levels, and its parameter list's stars by the parameter rule
        ss = [(o, d) for o, d in ss if d >= 1]
        if named:
            m = re.compile(r"[\w\s\[\]]*\)\s*\(").match(tx.data, b)
            if m:
                extra = fn_param_stars(tx.data, m.end() - 1)
        else:
            pl = fn_list_after(tx.data, a, b)
            if pl is not None:
                extra = fn_param_stars(tx.data, pl)
    if kind == "ParmVarDecl":
        if place["fi"] in taken or (named and re.match(r"\w*\s*\[", tx.data[b:b + 200])):
            # its address is taken (`&param` must be an N64 pointer's address), or `T *a[]`: every level
            return path, [o for o, _ in ss] + extra
        return path, [o for o, _ in ss[:-1]] + extra
    return path, [o for o, _ in ss] + extra


def commands(fix_ub=False):
    common = [("--target=i686-w64-mingw32" if a.startswith("--target=") else a) for a in s1.COMMON]
    common = [a for a in common if a not in ("-c", "-w")] + ["-w"]
    out = []
    for gname, files, inc in s1.groups():
        for p in files:
            out.append((p, [s1.CLANG] + common + inc))
    for p in sorted(glob.glob("port/game/*.c")):
        out.append((p, [s1.CLANG] + common + s1.GAME_INC + ["-Iport/platform"]))
    # x64147: a file with PORT_FIX_UB twins is scanned once more with them on, so the twins' casts are marked too
    # (the marks are offsets in the file: the two scans' marks add up)
    for p, c in list(out) if fix_ub else []:
        with open(p, "rb") as f:
            if b"PORT_FIX_UB" in f.read():
                out.append((p, c + ["-DPORT_FIX_UB"]))
    return out


def inc64(inc, out):
    """an include list of stage 1 / 2 with every marked tree replaced by its copy under out"""
    res = []
    for a in inc:
        if a.startswith("-I") and want(a[2:]) or a in ("-Ilib/ultralib",):
            res.append("-I" + os.path.join(out, a[2:]))
        else:
            res.append(a)
    return res


def commands64(out):
    """[(source, its copy, x86_64 clang command without -c/-o)] for every game translation unit"""
    common = [a for a in s1.COMMON if a not in ("-c", "-DPORT_N64PTR_HOST")]
    res = []
    for gname, files, inc in s1.groups():
        for p in files:
            res.append((p, os.path.join(out, p), [s1.CLANG] + common + inc64(inc, out)))
    for p in sorted(glob.glob("port/game/*.c")):
        res.append((p, os.path.join(out, p), [s1.CLANG] + common + inc64(s1.GAME_INC, out) + ["-Iport/platform"]))
    return res


def check(out, jobs):
    """compile every copy for x86_64 (syntax only): the errors left"""
    def one(c):
        r = subprocess.run(c[2] + ["-fsyntax-only", "-fno-color-diagnostics", c[1]], capture_output=True, text=True,
                           errors="replace")
        return c[0], r.returncode, r.stderr
    bad = 0
    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        for p, rc, err in ex.map(one, commands64(out)):
            if rc:
                bad += 1
                errs = [x for x in err.splitlines() if ": error: " in x]
                print("src64 check: %s: %d errors" % (p, len(errs)))
                for x in errs[:12]:
                    print("    " + x)
    print("src64 check: %d translation units fail" % bad)
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default="build/port/src64")
    ap.add_argument("--jobs", type=int, default=8)
    ap.add_argument("--check", action="store_true", help="then compile every copy for x86_64 and list the errors")
    ap.add_argument("--why", help="FILE:LINE: print the places that mark stars on that line")
    args = ap.parse_args()
    if args.why:
        f, ln = args.why.rsplit(":", 1)
        args.why = (f, int(ln))
    cmds = commands(fix_ub=True)
    marks = collections.defaultdict(set)
    texts = {}
    counts = collections.Counter()
    fails = []
    scanned, taken = [], set()
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
        for (path, _), (places, info) in zip(cmds, ex.map(lambda c: scan(c[1], c[0]), cmds)):
            if places is None:
                fails.append((path, info))
                continue
            scanned.append(places)
            taken |= info
    where = {}
    for places in scanned:
        for pl in places:
            f, offs = edits_for(pl, texts, taken)
            if not f or not offs:
                continue
            if args.why and args.why[0] == f:
                tx = texts[f]
                lines_hit = sorted(set(bisect.bisect_right(tx.starts, o) for o in offs))
                if args.why[1] in lines_hit:
                    print("src64 why: %s:%d from %r" % (f, args.why[1], pl))
            for o in offs:
                if (f, o) not in where:
                    where[(f, o)] = pl["kind"]
                    counts[pl["kind"]] += 1
            marks[f].update(offs)
    if fails:
        for p, e in fails:
            print("src64: %s doesn't compile (i686):\n%s" % (p, e))
        return 1
    # write every file of the trees, marked where needed
    nfiles = nmarks = 0
    for top in TOPS:
        for d, _, fs in os.walk(top):
            for fn in fs:
                if fn.startswith(".git"):
                    continue
                src = os.path.join(d, fn).replace(os.sep, "/")
                dst = os.path.join(args.out, src)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                if src in marks:
                    tx = texts.get(src) or Text(src)
                    data = tx.data
                    pieces, last = [], 0
                    for o in sorted(marks[src]):
                        if re.match(r"\s*N64P\b", data[o + 1:o + 12]):
                            continue
                        pieces.append(data[last:o + 1])
                        pieces.append(" N64P ")
                        last = o + 1
                        nmarks += 1
                    pieces.append(data[last:])
                    new = "".join(pieces).encode("latin-1")
                    old = open(dst, "rb").read() if os.path.exists(dst) else None
                    if old != new:
                        with open(dst, "wb") as f:
                            f.write(new)
                    nfiles += 1
                else:
                    if not os.path.exists(dst) or os.path.getmtime(dst) < os.path.getmtime(src) or \
                            os.path.getsize(dst) != os.path.getsize(src):
                        shutil.copyfile(src, dst)
    print("src64: %d translation units; %d files marked, %d marks added (by kind of place, before skipping the "
          "ones src/ has: %s; %d parameters whose address is taken) (%s)"
          % (len(cmds), nfiles, nmarks, dict(sorted(counts.items())), len(taken), args.out))
    if args.check:
        return check(args.out, args.jobs)
    return 0


if __name__ == "__main__":
    sys.exit(main())
