#!/usr/bin/env python3
"""Probe many variants of one function: each variant replaces FUNC's
definition (or its INCLUDE_ASM line) in a scratch copy of SRC, which is run
through probe.py (main segment) or modprobe.py (runlink modules); one result
line per variant.

VARIANTS has blocks headed '=== label'. A block's body is one of
  - a full C definition (with any declarations it needs before it);
  - replacement lines 'old ||| new' (every non-blank line has ' ||| '),
    applied once each, in order, to FUNC's current definition ('\\n' in
    old/new is a newline);
  - nothing: FUNC as it is in SRC (a baseline).
An '=== PRE' block holds lines 'old --- new' (or 'old ||| new') applied to
the whole of SRC before every variant. permdecl.py writes VARIANTS files.
SRC itself is never changed.

A module file (src/modules/mNNN.c, or any file with --module mNNN) is
compiled as modules.mk does (game flags plus -I include/modules) and compared
with the module image by modprobe.py; extra cc flags (-DNON_MATCHING) are
passed to the compiler. A static is reported at its object offset: give the
variant a global func_mNNN_XXXXX name to compare it at its module offset.
"""
import argparse
import contextlib
import io
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import common as C  # noqa: E402


def find_def(src, name):
    """(start, end) of NAME's definition in SRC (with a comment right above it),
    or of its INCLUDE_ASM line; None if neither is there."""
    m = re.search(r"^(?![ \t])[^\n;{}]*\b%s\s*\([^;{]*\)\s*\{" % re.escape(name), src, re.M)
    if not m:
        m2 = re.search(r'^INCLUDE_ASM\("[^"]+", %s\);\n' % re.escape(name), src, re.M)
        return (m2.start(), m2.end()) if m2 else None
    start = m.start()
    cm = re.search(r"(/\*(?:(?!\*/).)*\*/\n)$", src[:start], re.S)
    if cm:
        start = cm.start()
    i = m.end()
    depth = 1
    while depth:
        c = src[i]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        i += 1
    if src[i:i + 1] == "\n":
        i += 1
    return start, i


def split_pair(line, seps):
    for s in seps:
        if s in line:
            a, b = line.split(s, 1)
            return a.replace("\\n", "\n"), b.replace("\\n", "\n")
    return None


def read_variants(path):
    """([(old, new) PRE replacements], [(label, kind, body)]) with kind
    'def', 'rep' (body = list of (old, new)) or 'base'."""
    pre, variants = [], []
    for b in re.split(r"^=== ", open(path).read(), flags=re.M):
        if not b.strip():
            continue
        head, _, body = b.partition("\n")
        label = head.strip()
        lines = [x for x in body.splitlines() if x.strip()]
        if label == "PRE":
            pre += [p for p in (split_pair(x, (" --- ", " ||| ")) for x in lines) if p]
        elif not lines:
            variants.append((label, "base", None))
        elif all(" ||| " in x for x in lines):
            variants.append((label, "rep", [split_pair(x, (" ||| ",)) for x in lines]))
        else:
            variants.append((label, "def", body))
    return pre, variants


def apply_variant(src, func, kind, body):
    """SRC with FUNC replaced as the variant says, or an error string."""
    rng = find_def(src, func)
    if rng is None:
        return None, "FUNC NOT FOUND"
    if kind == "base":
        return src, None
    if kind == "rep":
        fn = src[rng[0]:rng[1]]
        for a, c in body:
            if a not in fn:
                return None, "NOT FOUND: %r" % a[:60]
            fn = fn.replace(a, c, 1)
        return src[:rng[0]] + fn + src[rng[1]:], None
    return src[:rng[0]] + body.rstrip("\n") + "\n" + src[rng[1]:], None


def probe_main(tmp, want, tag, show, cflags):
    """(compile failed?, selected result lines, full output) from probe.py."""
    cmd = [sys.executable, os.path.join(HERE, "probe.py"), "--tag", tag, "--no-syms"]
    cmd += ["--show"] if show else []
    r = subprocess.run(cmd + [tmp] + cflags, capture_output=True, text=True, cwd=C.ROOT)
    out = r.stdout + r.stderr
    lines = [x for x in out.splitlines() if " DIFF " in x or " MATCH (" in x]
    sel = [x for x in lines if x.split()[0] == want] or [x for x in lines if " DIFF " in x]
    return bool(r.returncode), sel, out


class ModuleProbe:
    """modprobe.py run in-process on one module, the ROM read once."""

    def __init__(self, module, tag, cflags):
        sys.path.insert(0, C.TOOLS)
        import modprobe
        import runlink_split
        self.mp = modprobe
        self.mp.MOD_CFLAGS = modprobe.MOD_CFLAGS + list(cflags)
        self.module = module
        self.me = int(module[1:])
        self.outdir = C.workdir("var-mod", tag)
        L = runlink_split.LAYOUT[C.VERSION]
        self.rom = C.read_rom()
        self.ent = struct.unpack_from(">IIIIIHHii", self.rom, L["modtab"] + 32 * (self.me - 1))
        start = L["modules"] + self.ent[1]
        self.img = self.rom[start:start + self.ent[2]]
        self.img_full = self.rom[start:start + self.ent[2] + self.ent[3]]
        self.dis = C.disassembler(pseudos=False)

    def run(self, tmp, want, show):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            self.mp.probe_file(tmp, self.module, self.me, self.rom, self.img, self.img_full, self.ent,
                               self.outdir, show, self.dis)
        out = buf.getvalue()
        if "compile failed" in out.split("\n", 1)[0]:
            return True, [], out
        head = re.search(r"^== .*?\): (.*)$", out, re.M)
        res = head.group(1).split("; ") if head else []
        sel = [x for x in res if x.split()[0] == want] or [x for x in res if " diff " in x]
        return False, sel, out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 epilog="example: tools/match/var.py src/gzip.c func_80001234 vars.txt --stop")
    ap.add_argument("src", help="the C file")
    ap.add_argument("func", help="the function (C name, func_XXXXXXXX or func_mNNN_XXXXX)")
    ap.add_argument("variants", help="the variants file")
    ap.add_argument("--name", help="probe line to report (default FUNC, else every DIFF line)")
    ap.add_argument("--show", metavar="LABEL", help="print the full probe output (with disassembly) for LABEL")
    ap.add_argument("--stop", action="store_true", help="stop at the first variant that MATCHes")
    ap.add_argument("--tag", default="", help="own scratch directories (parallel runs)")
    ap.add_argument("--module", metavar="mNNN", help="compare with this runlink module (default: from "
                    "a src/modules/mNNN.c path)")
    ap.usage = ("%(prog)s [-h] [--name N] [--show LABEL] [--stop] [--tag T] [--module mNNN] "
                "src func variants [cc flags]")
    args, cflags = ap.parse_known_args()

    srcp = os.path.abspath(args.src)
    mm = re.search(r"(?:^|/)src/modules/(m\d{3})\.c$", os.path.relpath(srcp, C.ROOT))
    module = args.module or (mm.group(1) if mm else None)
    if module and not re.match(r"m\d{3}$", module):
        ap.error("--module must look like m020")
    src0 = open(srcp).read()
    pre, variants = read_variants(args.variants)
    for a, c in pre:
        src0 = src0.replace(a, c)
    tmp = os.path.join(C.workdir("var", args.tag), os.path.basename(srcp))
    want = args.name or args.func
    mprobe = ModuleProbe(module, args.tag, cflags) if module else None
    try:
        for label, kind, body in variants:
            src, err = apply_variant(src0, args.func, kind, body)
            if err:
                print("%-12s %s" % (label, err))
                continue
            with open(tmp, "w") as f:
                f.write(src)
            show = args.show == label
            if mprobe:
                failed, sel, out = mprobe.run(tmp, want, show)
            else:
                failed, sel, out = probe_main(tmp, want, args.tag or "var", show, cflags)
            if failed:
                print("%-12s COMPILE FAIL %s" % (label, out[-600:].replace("\n", " | ")))
            else:
                print("%-12s %s" % (label, " ; ".join(sel) if sel else "ALL MATCH"))
            if show:
                print(out)
            sys.stdout.flush()
            if args.stop and not failed and sel and " MATCH" in sel[0]:
                break
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)


if __name__ == "__main__":
    main()
