#!/usr/bin/env python3
"""Check that every record in N64 memory has the same layout in the x86_64 build as in the 32-bit one.

Each game translation unit is compiled twice with -fdump-record-layouts-simple (syntax only): the source as it
is for i686-w64-mingw32 (the 32-bit build's target), and its marked copy from port/tools/src64.py for
x86_64-w64-mingw32. Every record declared in src/, include/, port/game/ or lib/ultralib/ must have the same
size, alignment and field offsets in both. Records are matched by kind, name and the file and line they are
declared on (the marks change columns, not lines), so unnamed records compare too. Records the port's host
code declares (port/platform) are host memory and may differ.

    python3 port/tools/layout64.py            (after stage2.py --x64 or src64.py has written build/port/src64)
"""
import argparse
import collections
import concurrent.futures
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import src64  # noqa: E402

DUMP = ["-Xclang", "-fdump-record-layouts-simple", "-fsyntax-only", "-fno-color-diagnostics"]
TYPE_RE = re.compile(r"^Type: (.*)$")
FIELD_RE = re.compile(r"^\s*(Size|Alignment|FieldOffsets):\s*(.*?)>?\s*$")
WHERE_RE = re.compile(r"\((unnamed|anonymous) (?:struct |union )?at ([^)]*?):(\d+):\d+\)")
KEEP = ("src/", "include/", "port/game/", "lib/ultralib/")
# records that never sit in N64 memory although a game file declares them: ultralib's printf record and its
# union (lib/ultralib/src/libc/xstdio.h), a local of _Printf on the host stack whose long double is already not
# the N64's 8 bytes in the 32-bit build
HOST_ONLY = re.compile(r"^(?:_Pft|union \(unnamed at lib/ultralib/src/libc/xstdio\.h:\d+\))$")


def norm(typ, out):
    """a record's key without columns or the copy folder"""
    def sub(m):
        f = m.group(2).replace("\\", "/")
        if f.startswith(out + "/"):
            f = f[len(out) + 1:]
        return "(%s at %s:%s)" % (m.group(1), os.path.normpath(f), m.group(3))
    return WHERE_RE.sub(sub, typ)


def file_of(key):
    m = re.search(r" at ([^:]+):\d+\)", key)
    return m.group(1) if m else None


def layouts(cmd, path, out):
    r = subprocess.run(cmd + DUMP + [path], capture_output=True, text=True, errors="replace")
    if r.returncode:
        return None, r.stderr
    res, cur = {}, None
    for line in r.stdout.splitlines():
        m = TYPE_RE.match(line)
        if m:
            cur = norm(m.group(1), out)
            res.setdefault(cur, {})
            continue
        m = FIELD_RE.match(line)
        if m and cur is not None:
            res[cur][m.group(1)] = m.group(2)
    return res, None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default="build/port/src64", help="src64.py's copy folder")
    ap.add_argument("--jobs", type=int, default=8)
    args = ap.parse_args()
    out = os.path.normpath(args.out)
    if not os.path.isdir(out):
        print("layout64: no %s (run port/tools/src64.py first)" % out)
        return 2
    c32 = dict(src64.commands())
    jobs = [(p, c32[p], p, cmd64, copy) for p, copy, cmd64 in src64.commands64(out) if p in c32]

    def one(j):
        p, cmd32, src, cmd64, copy = j
        a, ea = layouts(cmd32, src, out)
        b, eb = layouts(cmd64, copy, out)
        return p, a, b, ea or eb

    seen = {}
    bad = collections.OrderedDict()
    fails = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
        for p, a, b, err in ex.map(one, jobs):
            if err:
                fails += 1
                print("layout64: %s doesn't compile:\n%s" % (p, err[:2000]))
                continue
            for key, la in a.items():
                f = file_of(key)
                if f is not None and not f.startswith(KEEP) or HOST_ONLY.match(key):
                    continue
                lb = b.get(key)
                if lb is None:
                    bad.setdefault(key, "missing in the x86_64 build (%s)" % p)
                elif la != lb:
                    bad.setdefault(key, "%s: i686 %s, x86_64 %s" % (p, la, lb))
                else:
                    seen[key] = la
    for key, why in bad.items():
        print("layout64: %s: %s" % (key, why))
    print("layout64: %d translation units, %d records the same, %d differ, %d units fail"
          % (len(jobs), len(seen), len(bad), fails))
    return 1 if bad or fails else 0


if __name__ == "__main__":
    sys.exit(main())
