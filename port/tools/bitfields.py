#!/usr/bin/env python3
"""Every bit-field struct the port compiles, and every function that reads or writes its bit-fields.

IDO lays bit-fields out from the most significant bit of their storage unit; clang on the host (little-endian,
-mno-ms-bitfields) from the least significant. Where a struct's storage is only ever written and read through
its own bit-fields by host C, the two layouts never meet and nothing is wrong. They meet when the bytes come
from somewhere else, or are reached another way:

  - data loaded from the ROM (assets, module data, asm-only main data) in IDO's layout;
  - the same storage read or written through a byte, halfword or word member (a union, a cast, a mask);
  - a struct whose bytes are copied to or from such data.

Rounds 92-94 found three such faults (the m003 troop group byte, the collision set's kind byte, the emitter's
set index). This tool lists the candidates for that audit; deciding each one still needs reading the code.

It compiles every game C file (src/*.c, src/modules/*.c, port/game/*.c) with the port's own flags (PORT_HOST,
NON_MATCHING, as stage 1/2) and reads clang's AST:

  - each record (struct or union) with a bit-field: where it is declared, whether that declaration sits under
    an `#if`/`#ifdef` naming PORT_HOST (already a host-only declaration), and its bit-fields (type, width);
  - each use of one of its bit-fields, by function and file: R (read), W (written), RW (both: ++, |=, ...).

With --overlaps MIN_OFFSET it lists, instead, every plain (non-bit-field) scalar member of any record that covers
the storage unit of a bit-field in some record, at that offset or above (clang's record layouts): another view of
one object that reads the same word with a mask (round 95: the player's flag word at 0x540, read as a halfword
`& 0xF` for its aim lock) shows up there. Unrelated structs share small offsets, so read each hit; raw
`(u16 *) (p + 0x540)` reads have no record and still need a text search for the offset.

Usage (from the repository root, after `make`):
  port/tools/bitfields.py [--jobs N] [--record NAME] [--brief]
  port/tools/bitfields.py --overlaps 0x40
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
BASE = [("--target=" + TARGET if a.startswith("--target=") else a) for a in s1.COMMON if a != "-c"]
BASE += ["-fsyntax-only", "-fno-color-diagnostics"]
FLAGS = BASE + ["-Xclang", "-ast-dump"]
LFLAGS = BASE + ["-Xclang", "-fdump-record-layouts"]

NODE = re.compile(r"^([ |`-]*)([A-Za-z]+)")
FILE_LOC = re.compile(r"<([\w./-]+\.[ch]):(\d+):\d+")
LINE_LOC = re.compile(r"<line:(\d+):\d+")
ADDR = re.compile(r"^[ |`-]*[A-Za-z]+ (0x[0-9a-f]+)")
RECORD = re.compile(r"RecordDecl 0x[0-9a-f]+ (?:prev 0x[0-9a-f]+ )?(?:parent 0x[0-9a-f]+ )?<[^>]*> "
                    r"(?:col:\d+|line:\d+:\d+|[\w./-]+:\d+:\d+)(?: implicit| referenced| used)* (struct|union)"
                    r"(?: (\w+))?(?: definition)?$")
FIELD = re.compile(r"FieldDecl 0x[0-9a-f]+ <[^>]*> (?:col:\d+|line:\d+:\d+|[\w./-]+:\d+:\d+)"
                   r"(?: implicit| referenced)* (\w*) ?'([^']*)'")
TYPEDEF = re.compile(r"TypedefDecl 0x[0-9a-f]+ <[^>]*> (?:col:\d+|line:\d+:\d+|[\w./-]+:\d+:\d+)"
                     r"(?: referenced| implicit)* (\w+) '(?:struct|union) ([^']*)'")
UNNAMED = re.compile(r"\(unnamed (?:struct|union) at ([\w./-]+):(\d+):\d+\)")
MEMBER = re.compile(r"MemberExpr 0x[0-9a-f]+ <[^>]*> '[^']*'(?::'[^']*')? lvalue bitfield (?:->|\.)(\w+) "
                    r"(0x[0-9a-f]+)")
FUNC = re.compile(r"FunctionDecl 0x[0-9a-f]+ (?:prev 0x[0-9a-f]+ )?<[^>]*> (?:col:\d+|line:\d+:\d+|[\w./-]+:\d+:\d+)"
                  r"(?: used| referenced| implicit| invalid)* (\w+) '")
OPER = re.compile(r"(BinaryOperator|CompoundAssignOperator|UnaryOperator) .*'([^']+)'(?: [\w:'<>]*)*$")
VALUE = re.compile(r"value: Int (\d+)")


def game_files():
    return sorted(glob.glob("src/*.c")) + sorted(glob.glob("src/modules/*.c")) + sorted(glob.glob("port/game/*.c"))


def scan(path):
    """(records {key: rec}, uses [(key, field, kind, function, path)]) from one file's AST"""
    inc = s1.MOD_INC if path.startswith("src/modules/") else s1.GAME_INC
    p = subprocess.Popen([s1.CLANG] + FLAGS + inc + [path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         text=True, errors="replace")
    records, uses = {}, []
    field_rec = {}        # FieldDecl address -> record key
    typedefs = {}         # record key or struct name -> typedef names
    stack = []            # [depth, kind, info]
    cur_file, cur_line = path, 0
    func, func_file = None, None
    for raw in p.stdout:
        m = NODE.match(raw)
        if not m:
            continue
        depth = len(m.group(1)) // 2
        kind = m.group(2)
        fm = FILE_LOC.search(raw)
        if fm:
            cur_file, cur_line = fm.group(1), int(fm.group(2))
        else:
            lm = LINE_LOC.search(raw)
            if lm:
                cur_line = int(lm.group(1))
        while stack and stack[-1][0] >= depth:
            stack.pop()
        parent = stack[-1] if stack else None
        info = {"n": 0}
        if parent is not None:
            parent[2]["n"] += 1
            info["index"] = parent[2]["n"] - 1
        if kind == "FunctionDecl" and depth == 1:
            f = FUNC.search(raw)
            func = f.group(1) if f else "?"
            func_file = cur_file
        elif depth == 1:
            func = None
        if kind == "RecordDecl" and raw.rstrip().endswith("definition"):
            r = RECORD.search(raw.rstrip())
            key = "%s:%d" % (cur_file, cur_line)
            info["record"] = key
            records.setdefault(key, {"kind": r.group(1) if r else "struct", "tag": (r.group(2) if r else None),
                                     "file": cur_file, "line": cur_line, "fields": [], "bitfields": 0})
        elif kind == "FieldDecl" and parent is not None and "record" in parent[2]:
            fd = FIELD.search(raw)
            key = parent[2]["record"]
            info["field"] = {"name": fd.group(1) if fd else "?", "type": fd.group(2) if fd else "?", "width": None}
            if key in records and len(records[key]["fields"]) < 400:
                if not any(x["name"] == info["field"]["name"] and x["name"] for x in records[key]["fields"]):
                    records[key]["fields"].append(info["field"])
            a = ADDR.match(raw)
            if a:
                field_rec[a.group(1)] = key
        elif kind == "ConstantExpr" and parent is not None and "field" in parent[2]:
            info["width_of"] = parent[2]["field"]
        elif kind == "TypedefDecl":
            t = TYPEDEF.search(raw)
            if t:
                u = UNNAMED.search(t.group(2))
                target = "%s:%s" % (u.group(1), u.group(2)) if u else t.group(2).split(":")[0].strip()
                typedefs.setdefault(target, set()).add(t.group(1))
        elif kind == "MemberExpr":
            me = MEMBER.search(raw)
            if me and me.group(2) in field_rec:
                info["use"] = (field_rec[me.group(2)], me.group(1))
                use_kind = "R"
                if parent is not None and info.get("index") == 0:
                    o = OPER.search(parent[2].get("raw", ""))
                    if o:
                        op = o.group(2)
                        if parent[1] == "BinaryOperator" and op == "=":
                            use_kind = "W"
                        elif parent[1] == "CompoundAssignOperator":
                            use_kind = "RW"
                if parent is not None and parent[1] == "UnaryOperator" and ("'++'" in parent[2].get("raw", "") or
                                                                            "'--'" in parent[2].get("raw", "")):
                    use_kind = "RW"
                if parent is not None and parent[1] == "UnaryOperator" and "'&'" in parent[2].get("raw", ""):
                    use_kind = "ADDR"
                if func is not None and func_file == path:
                    uses.append((field_rec[me.group(2)], me.group(1), use_kind, func, path))
        if raw.lstrip(" |`-").startswith("value: Int") and parent is not None and "width_of" in parent[2]:
            parent[2]["width_of"]["width"] = int(VALUE.search(raw).group(1))
        if kind in ("BinaryOperator", "CompoundAssignOperator", "UnaryOperator"):
            info["raw"] = raw.rstrip()
        stack.append([depth, kind, info])
    p.wait()
    for key, rec in records.items():
        rec["bitfields"] = sum(1 for f in rec["fields"] if f["width"] is not None)
        names = set(typedefs.get(key, set()))
        if rec["tag"]:
            names |= typedefs.get(rec["tag"], set())
        rec["names"] = sorted(names)
    return {k: v for k, v in records.items() if v["bitfields"]}, uses


def host_guard(path, line, cache={}):
    """the #if conditions naming PORT_HOST that are active at path:line ('PORT_HOST' or 'else of PORT_HOST')"""
    if path not in cache:
        try:
            cache[path] = open(path, encoding="utf-8", errors="replace").read().split("\n")
        except OSError:
            cache[path] = []
    stack = []
    for text in cache[path][:max(0, line - 1)]:
        t = text.strip()
        if re.match(r"#\s*if", t):
            stack.append([t, False])
        elif re.match(r"#\s*el", t) and stack:
            stack[-1][1] = True
        elif re.match(r"#\s*endif", t) and stack:
            stack.pop()
    out = []
    for cond, other in stack:
        if "PORT_HOST" in cond:
            negated = cond.startswith("#ifndef") or "!" in cond
            out.append("not host" if negated != other else "host")
    return ",".join(out)


LAYOUT_LINE = re.compile(r"^\s*(\d+)(?::(\d+)-(\d+))? \| ( *)(.*\S)\s*$")
SCALAR = {"u8": 1, "s8": 1, "char": 1, "unsigned char": 1, "signed char": 1, "u16": 2, "s16": 2, "short": 2,
          "unsigned short": 2, "u32": 4, "s32": 4, "int": 4, "unsigned int": 4, "long": 4, "unsigned long": 4,
          "f32": 4, "float": 4}


def layouts(path):
    """[(record, [(byte offset, size, bits or None, type, name)])] from clang's record layout dump of one file"""
    inc = s1.MOD_INC if path.startswith("src/modules/") else s1.GAME_INC
    out = subprocess.run([s1.CLANG] + LFLAGS + inc + [path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         text=True, errors="replace").stdout
    recs, cur = [], None
    for line in out.split("\n"):
        m = LAYOUT_LINE.match(line)
        if not m:
            continue
        off, b0, b1, indent, rest = int(m.group(1)), m.group(2), m.group(3), len(m.group(4)), m.group(5)
        if indent == 0:
            cur = (rest, [])
            recs.append(cur)
            continue
        if cur is None:
            continue
        typ, _, name = rest.rpartition(" ")
        typ = re.sub(r"\b(volatile|const)\b", "", typ).strip()
        if b0 is not None:
            cur[1].append((off, SCALAR.get(typ, 4), (off * 8 + int(b0), int(b1) - int(b0) + 1), typ, name))
        elif typ.endswith("*"):
            cur[1].append((off, 4, None, typ, name))
        elif typ in SCALAR:
            cur[1].append((off, SCALAR[typ], None, typ, name))
    return path, recs


def overlaps(files, jobs, min_offset):
    """plain (non-bit-field) scalar members of any record that cover the storage unit of a bit-field elsewhere"""
    seen = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as ex:
        for path, recs in ex.map(layouts, files):
            for name, fields in recs:
                seen.setdefault((name, tuple(fields)), path)
    units = collections.defaultdict(set)     # (unit offset, unit size) -> {record (file)}
    plain = collections.defaultdict(set)     # byte offset -> {(size, record, type name, file)}
    for (name, fields), path in seen.items():
        for off, size, bits, typ, fname in fields:
            if bits is not None:
                start = bits[0] // (size * 8) * size
                units[(start, size)].add("%s (%s)" % (name, path))
            else:
                plain[off].add((size, name, "%s %s" % (typ, fname), path))
    for (start, size) in sorted(units):
        if start < min_offset:
            continue
        hits = set()
        for o in range(start - 3, start + size):
            for psize, name, what, path in plain.get(o, ()):
                if o + psize > start and o < start + size and not what.split(" ")[-1].startswith("pad"):
                    hits.add("0x%X %s.%s (%s)" % (o, name, what, path))
        if hits:
            print("== bit-field unit at 0x%X (%d bytes) in: %s" % (start, size, "; ".join(sorted(units[(start, size)]))))
            for h in sorted(hits):
                print("   plain:", h)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--record", help="only records whose name, tag or file:line contains this")
    ap.add_argument("--brief", action="store_true", help="one line per record")
    ap.add_argument("--overlaps", type=lambda s: int(s, 0), metavar="MIN_OFFSET",
                    help="instead: plain members of any record at the offset of a bit-field unit (from MIN_OFFSET)")
    args = ap.parse_args()
    if args.overlaps is not None:
        overlaps(game_files(), args.jobs, args.overlaps)
        return
    records, uses = {}, []
    files = game_files()
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        for r, u in ex.map(scan, files):
            for k, v in r.items():
                if k in records:
                    records[k]["names"] = sorted(set(records[k]["names"]) | set(v["names"]))
                else:
                    records[k] = v
            uses += u
    byrec = collections.defaultdict(lambda: collections.defaultdict(collections.Counter))
    for key, field, kind, func, path in uses:
        byrec[key]["%s %s" % (path, func)][kind + ":" + field] += 1
    print("%d files, %d records with bit-fields, %d bit-field uses" % (len(files), len(records), len(uses)))
    for key in sorted(records):
        rec = records[key]
        label = "/".join(rec["names"]) or (rec["kind"] + " " + rec["tag"] if rec["tag"] else "(anonymous)")
        if args.record and args.record not in label and args.record not in key:
            continue
        guard = host_guard(rec["file"], rec["line"])
        users = byrec.get(key, {})
        print("== %s %s at %s%s: %d bit-fields, used in %d functions" % (
            rec["kind"], label, key, " [%s]" % guard if guard else "", rec["bitfields"], len(users)))
        if args.brief:
            continue
        for f in rec["fields"]:
            if f["width"] is not None:
                print("   %-20s %-10s :%d" % (f["name"], f["type"], f["width"]))
        for where in sorted(users):
            print("   use %s: %s" % (where, " ".join("%s%s" % (k, "x%d" % n if n > 1 else "")
                                                    for k, n in sorted(users[where].items()))))


if __name__ == "__main__":
    main()
