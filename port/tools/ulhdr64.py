#!/usr/bin/env python3
"""ultralib's headers with the N64-pointer marks, for the 64-bit build (docs/port.md, stage 5).

Adapted from the Blast Decorps port's port/tools/ulhdr64.py (github.com/Jrsegrist/Blast-Decorps; MIT, by the same
author).  The game C, the libultra/n_audio objects and the platform compile against ultralib's headers, which the
N64 build uses unchanged.  The records in N64 memory (the game's, the SDK's it shares, the audio heap's) keep their
N64 layout in the 64-bit build, so their pointer fields get N64P here, in copies under OUT, which the 64-bit build
puts before ultralib on the include path.  The submodule is never edited.

Every header and .c of ultralib's include/ and src/ is copied (a quoted include looks in the including file's own
directory first, so an ultralib .c a wrapper includes must be the copy too, or it would find the plain header next
to it).

usage: port/tools/ulhdr64.py [--list FILE] [--out DIR]
  LIST lines:  PATH LINE NAME        N64P after every '*' of the declaration on that line (which must name NAME)
               PATH LINE NAME fn     a function pointer: N64P after its `(*` star only (its parameters and return
                                     type stay as declared)
  PATH is relative to lib/ultralib; '#' starts a comment line.  port/tools/mark64.py writes the list from a
  ptrcheck64.py report.
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from mark64 import star_insert  # noqa: E402

UL = "lib/ultralib"


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--list", default=os.path.join(HERE, "ultralib_n64ptr.txt"))
    ap.add_argument("--out", default="build/port/ulinc64")
    args = ap.parse_args()
    edits = {}
    for raw in open(args.list):
        raw = raw.strip()
        if not raw or raw.startswith("#"):
            continue
        p = raw.split()
        edits.setdefault(p[0], []).append((int(p[1]), p[2], len(p) > 3 and p[3] == "fn"))
    copied, errors = 0, []
    for top in ("include", "src"):
        for d, _, fs in os.walk(os.path.join(UL, top)):
            for fn in fs:
                if not fn.endswith((".h", ".c")):
                    continue
                rel = os.path.relpath(os.path.join(d, fn), UL).replace(os.sep, "/")
                src = open(os.path.join(UL, rel), encoding="latin-1", newline="").read()
                if rel in edits:
                    lines = src.split("\n")
                    for ln, name, fn_only in edits[rel]:
                        line = lines[ln - 1]
                        if not re.search(r"\b%s\b" % re.escape(name), line):
                            errors.append("%s:%d doesn't declare %s: %s" % (rel, ln, name, line.strip()))
                            continue
                        new, k = star_insert(line, fn_only)
                        if not k:
                            errors.append("%s:%d has no pointer star to mark: %s" % (rel, ln, line.strip()))
                        lines[ln - 1] = new
                    src = "\n".join(lines)
                dst = os.path.join(args.out, rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                old = None
                if os.path.exists(dst):
                    old = open(dst, encoding="latin-1", newline="").read()
                if old != src:   # unchanged copies keep their time stamps
                    with open(dst, "w", encoding="latin-1", newline="") as f:
                        f.write(src)
                copied += 1
    missing = sorted(set(edits) - set(
        os.path.relpath(os.path.join(d, f), UL).replace(os.sep, "/")
        for top in ("include", "src") for d, _, fs in os.walk(os.path.join(UL, top)) for f in fs))
    if missing:
        errors.append("listed files not in ultralib: %s" % " ".join(missing))
    if errors:
        sys.exit("\n".join("ulhdr64: " + e for e in errors))
    print("ulhdr64: %d files copied to %s, %d of them marked (%d lines)"
          % (copied, args.out, len(edits), sum(len(v) for v in edits.values())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
