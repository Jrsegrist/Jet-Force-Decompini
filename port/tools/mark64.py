#!/usr/bin/env python3
"""Put the N64-pointer mark (N64P, port/include/port_n64ptr.h; empty in the IDO and 32-bit builds) into the
declarations ptrcheck64.py lists (docs/port.md, stage 5).

For each FIELD, FNPTR and VAR finding of a ptrcheck64.py report (one line per declaration), the declaration's line
gets `N64P` after its pointer stars:
- a data pointer: after every `*` of the line outside comments (`u8 *a, **b;` -> `u8 * N64P a, * N64P * N64P b;`);
- a function pointer (FNPTR, or a VAR whose type is one): after the `(*` star only, so its parameters stay host
  pointers (`void (*fn)(u8 *)` -> `void (* N64P fn)(u8 *)`).
Lines in src/, include/ and port/ are edited in place; ultralib's (lib/ultralib/..., never edited) go to the list
that ulhdr64.py applies to its copies (port/tools/ultralib_n64ptr.txt): `PATH LINE NAME [fn]`.  A line with no star
to mark (a typedef'd pointer type, a declaration split over lines) is listed for a hand decision.

usage: port/tools/mark64.py REPORT [--dry-run] [--ul-list FILE]
"""
import argparse
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
UL = "lib/ultralib/"


def star_insert(line, fn_only):
    """N64P after the line's pointer stars outside comments (only the `(*` ones if fn_only); (new line, count)"""
    out, i, n, changed, in_c = [], 0, len(line), 0, False
    while i < n:
        if in_c:
            j = line.find("*/", i)
            if j < 0:
                out.append(line[i:])
                break
            out.append(line[i:j + 2])
            i, in_c = j + 2, False
            continue
        if line.startswith("/*", i):
            out.append("/*")
            i, in_c = i + 2, True
            continue
        if line.startswith("//", i):
            out.append(line[i:])
            break
        if line[i] == "*" and not re.match(r"\s*N64P\b", line[i + 1:]):
            before = line[:i].rstrip()
            if not fn_only or before.endswith("("):
                out.append("* N64P ")
                changed += 1
                i += 1
                # the mark carries its own space: drop the one that followed the star
                if i < n and line[i] == " ":
                    i += 1
                continue
        out.append(line[i])
        i += 1
    return "".join(out), changed


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("report")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--ul-list", default=os.path.join(HERE, "ultralib_n64ptr.txt"))
    args = ap.parse_args()
    todo = collections.defaultdict(dict)   # path -> {line: (fn_only, name, kind)}
    for raw in open(args.report):
        p = raw.rstrip("\n").split("\t")
        if len(p) < 3 or p[0].startswith(("allowed ", "info ")):
            continue
        kind, key = p[0].split(None, 1)
        if kind not in ("FIELD", "FNPTR", "VAR"):
            continue
        m = re.match(r"(.+):(\d+)$", p[2])
        if not m:
            continue
        path, ln = os.path.normpath(m.group(1)), int(m.group(2))
        name = key.split(".")[-1]
        fn_only = kind == "FNPTR" or bool(re.search(r"\(\s*\*", p[1]))
        prev = todo[path].get(ln)
        todo[path][ln] = (fn_only and (prev is None or prev[0]), name, kind)
    ul_rows, edited, marks, manual = [], 0, 0, []
    for path in sorted(todo):
        if path.startswith(UL):
            for ln, (fn_only, name, kind) in sorted(todo[path].items()):
                ul_rows.append("%s %d %s%s" % (path[len(UL):], ln, name, " fn" if fn_only else ""))
            continue
        if not path.startswith(("src/", "include/", "port/")):
            manual.append("%s: outside src/, include/ and port/" % path)
            continue
        lines = open(path, encoding="utf-8", newline="").read().split("\n")
        changed = False
        for ln, (fn_only, name, kind) in sorted(todo[path].items()):
            old = lines[ln - 1]
            if not re.search(r"\b%s\b" % re.escape(name), old) and not name.startswith("anon@"):
                manual.append("%s:%d %s %s: the line doesn't name it: %s" % (path, ln, kind, name, old.strip()))
                continue
            new, k = star_insert(old, fn_only)
            if not k:
                if "N64P" not in old:
                    manual.append("%s:%d %s %s: no star to mark: %s" % (path, ln, kind, name, old.strip()))
                continue
            lines[ln - 1] = new
            marks += k
            changed = True
        if changed and not args.dry_run:
            with open(path, "w", encoding="utf-8", newline="") as f:
                f.write("\n".join(lines))
        edited += changed
    if ul_rows and not args.dry_run:
        old = []
        if os.path.exists(args.ul_list):
            old = [x.rstrip("\n") for x in open(args.ul_list)]
        keep = [x for x in old if x.startswith("#") or not x.strip()]
        rows = sorted(set(x for x in old if x.strip() and not x.startswith("#")) | set(ul_rows),
                      key=lambda r: (r.split()[0], int(r.split()[1])))
        with open(args.ul_list, "w") as f:
            f.write("\n".join(keep + rows) + "\n")
    print("mark64: %d files edited, %d marks; %d ultralib lines listed (%s)" % (edited, marks, len(ul_rows), args.ul_list))
    for x in manual:
        print("  by hand: " + x)
    return 0


if __name__ == "__main__":
    sys.exit(main())
