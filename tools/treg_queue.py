#!/usr/bin/env python3
"""treg_queue.py: replay IDO's temporary-register queue for one function, ours against the ROM.

ugen (IDO's code generator) hands out the expression temporaries t6 t7 t8 t9 t0 t1 t2 t3 t4 t5 from a
FIFO free list: an allocation takes the head, a freed register goes to the tail. The t-registers uopt
gave to variables anywhere in the function are out of the list for the whole function. So one
temporary more or fewer, or two temporaries freed in the other order, renumbers every later
t-register. This tool finds where that happens.

It runs tools/ccs_side.py (its compile, its parsers, its cc -S <-> object <-> ROM pairing), reads each
temporary's life off our `cc -S` output (ugen's order, before as1 schedules it), and replays the queue
twice in that order: with our registers, and with the registers the ROM has in the paired words (a
temporary as1 removed from the object is invisible in the ROM too: it gets the model's head). Every
allocation where the ROM's register is not the head of the ROM's own modelled queue is a divergence:
  ROM skips N    the ROM's register was N places down the queue. Read as "hidden": the ROM took N more
                 temporaries than ours since the last agreeing allocation (the tool then moves them to
                 the tail), or as "order": the registers ahead of it were freed in another order (they
                 stay). The reading printed is the one the next allocations agree with.
  no temp        ours takes a temporary; the ROM has the value in a register that is not one (a uopt
                 register, or as1 forwarded it): the ROM's queue is one step behind from here.
  ROM only       the ROM takes a temporary where ours has none (or has a uopt register).
  held           ours takes a new temporary for a value; the ROM takes none: its register there is one it
                 took for an earlier temporary of ours and has used ever since (the ROM's own life of the
                 register runs from that word to this one). One value kept in a temporary across
                 statements. (Before this reading existed it showed as "ROM skips N (order)".) A skipped
                 register that the ROM still holds in the same way is flagged on the "ROM skips" line.
Because the ROM replay follows the ROM's own queue, a shift is reported once, where it starts, not at
every later instruction: each divergence is one thing to fix in the C, and the row count of ccs_side.py
is no guide while several are open (fixing one can raise it). Read the first divergence first: later
ones may follow from how the tool resolved it. "model check" counts our own allocations that don't
follow the model; a divergence marked [ours is off the model here too] means little. A divergence
marked [invisible in the ROM ...] was placed by inference: as1 folded that temporary away (sll+srl bit
tests, a double mask, a forwarded load), so the cause is in that statement but maybe one temporary to
the side. "pool" is the free list each side works with: if the two differ, uopt gave a variable a
t-register on one side only, and that is the thing to fix. uopt's registers are found from evidence,
printed after each one. Ours, in cc -S: a t-register whose life crosses a block boundary (a branch, a
label, a call) holds a variable, unless every allocation of it sits at the head of the queue; "model's
guess" marks one dropped only because the queue fits better without it. The ROM's: a t-register that
stands, in the paired words, where ours has a variable ("as ours": the same uopt t-register; "our v0":
a v/a register of ours that lives across blocks) at least as often as where ours has a temporary. (The
ROM's own lives are no evidence: as1 forwards loads and splits macros across blocks.) No register is
taken out of the ROM's pool on a guess. The pairing needs our code at (or within a word or two of) the
ROM's length: on a body that is longer or shorter a warning is printed, the words are paired by
mnemonic, fixed registers and stack offsets as well as can be done, and divergences near the words
that have no partner mean little. `--trace L700:L716` selects the instructions of those C lines (cc -S
is not in line order); `--trace 150:180` is a cc -S index range.

`--slots` adds the spill slots: every stay of a value in an $sp slot (one store and the loads of it), ours
beside the ROM's stay in the paired word, with the instruction that set the stored register, the number
of loads and the C line; then the slots by offset with the number of stays on each side. A value the ROM
keeps one word higher or lower (a temporary word more or fewer above it) shows as a `*` row, and the
by-offset table shows which side has the extra word. Stays follow code order, not control flow. With
`--brief` only the stays that differ are listed.

What the kinds have meant so far (the C that fixed them):
  hidden 1-2     a no-op conversion the original had (an `(s16)` cast on a narrower store), a value
                 reloaded or computed at another place, an empty-if block split (m003 04D08)
  hidden N, then the same registers N places down again a little later: the ROM evaluated a later
                 operand first (an argument held in a variable set before the call; `a * b + c` for
                 `c + a * b`)
  order          two values die in the other order (a call's argument set up after the conversion)
  no temp        the original kept the value in a variable (assign it inside its first use), or read a
                 global twice so that uopt gave it a register (an empty if on it stands in for that)
  one temp fewer, shown as two "order" lines at a bit-field store: `f++` / `f--` masks once where
                 `f = f + 1` masks twice; a field read with lbu is a u8 bit-field
  held           a value read once and used in two statements (func_80039FCC's tail: the ROM loads `best`
                 once for `hit = best->hit` and a later store of it; no C found for that one yet)

examples:
  .venv/bin/python3 tools/treg_queue.py func_m003_10600 --nm
  .venv/bin/python3 tools/treg_queue.py func_8005D93C --nm --all
  .venv/bin/python3 tools/treg_queue.py func_m003_01EB8 --nm --fp --trace L1312:L1333
  .venv/bin/python3 tools/treg_queue.py func_m003_10600 --nm --file build/match/try/m003.c --brief
  .venv/bin/python3 tools/treg_queue.py func_8002CF6C --nm --brief --slots
Options --file/--asm/--module/--nm are ccs_side.py's. Scratch output: build/match/ccs_side-TAG/.
"""
import argparse
import bisect
import difflib
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ccs_side as S  # noqa: E402

INT_POOL = ["r14", "r15", "r24", "r25", "r8", "r9", "r10", "r11", "r12", "r13"]
FP_POOL = ["f4", "f6", "f8", "f10", "f16", "f18"]
INPLACE = {"addu", "add", "subu", "sub", "and", "or", "xor", "nor", "sll", "srl", "sra", "mul", "slt", "sltu",
           "add.s", "sub.s", "mul.s", "div.s", "add.d", "sub.d", "mul.d", "div.d"}
SCRATCH = re.compile(r"(trunc|round|ceil|floor)\.w\.[sd]")
FIXED = {"r0", "r29", "r30", "r31"} | {"r%d" % k for k in range(16, 24)}
SAVED = {"r%d" % k for k in list(range(16, 24)) + [30, 31]} | {"f%d" % k for k in range(20, 32)}
RESULT = {"r2", "r3", "f0", "f1", "f2", "f3"}
ENTRY = {"r4", "r5", "r6", "r7", "f12", "f13", "f14", "f15"}


class Temp:
    """one life of a temporary register: defined at `start`, freed after its last use"""

    def __init__(self, reg, start):
        self.reg, self.start, self.uses, self.pos = reg, start, [], 0
        self.rom = None  # the ROM's register for it, when a paired word shows it
        self.rom_only = self.inferred = False
        self.rom_at = None
        self.rom_words = []  # the ROM words that show it

    @property
    def end(self):
        return self.uses[-1] if self.uses else self.start


def c_ops(ci):
    """([registers defined], [registers used]) of a cc -S instruction"""
    regs = list(ci.regs)
    d = None if ci.mn.startswith("c.") else ci.dest()
    if d is None:
        return [], regs
    if SCRATCH.fullmatch(ci.mn) and len(regs) == 3:
        return [d, regs[2]], [regs[1]]
    if regs and regs[0] == d:
        uses = regs[1:]
        if len(ci.ops) == 2 and ci.mn in INPLACE:
            uses.append(d)
        return [d], uses
    return [d], [r for r in regs if r != d]


def m_ops(x):
    """the same for a machine word"""
    regs = list(x.regs)
    d = None if x.mn.startswith("c.") else x.dest()
    if d is None:
        return [], regs
    if x.mn in ("mtc1", "ctc1"):
        return [d], regs[:1]
    return [d], regs[1:]


def lives(seq, ops_of, pool):
    live, out = {}, []
    for i, x in enumerate(seq):
        defs, uses = ops_of(x)
        for k, u in enumerate(uses):
            if u in pool:
                if u not in live:
                    live[u] = Temp(u, i)
                    out.append(live[u])
                if not live[u].uses or live[u].uses[-1] != i:
                    live[u].uses.append(i)
                    live[u].pos = k
        for d in defs:
            if d in pool and d not in uses:
                live[d] = Temp(d, i)
                out.append(live[d])
    return out


def spans(t, cuts, seq=None):
    """a life over a block boundary (CUTS: the sorted indexes that start a block), or one used before any
    definition: the register holds one of uopt's variables there, not a temporary. With SEQ (the cc -S
    instructions), a life inside one of ugen's own branching macros doesn't count: the float-to-unsigned
    conversion (cfc1 ... cvt.w ... ctc1, with its internal labels) keeps the saved FCSR and its result in
    temporaries across its own branches, all on one C line."""
    if bool(t.uses) and t.uses[0] == t.start:
        return True
    if bisect.bisect(cuts, t.start) >= bisect.bisect(cuts, t.end):
        return False
    if seq is not None and macro_life(t, seq):
        return False
    return True


def merge_macro(temps, seq):
    """one of ugen's conversion macros sets its result register on each of its branch paths: those
    definitions are one temporary, not one each"""
    out, last = [], {}
    for t in temps:
        p = last.get(t.reg)
        if (p is not None and p.start < t.start and seq[p.start].line == seq[t.start].line
                and macro_life(p, seq) and macro_life(t, seq)
                and all(seq[i].line == seq[t.start].line for i in range(p.start, t.start + 1))):
            p.uses = sorted(set(p.uses + [t.start] + t.uses) - {p.start})
            continue
        last[t.reg] = t
        out.append(t)
    return out


def macro_life(t, seq):
    """a life whose instructions are all on one C line inside an FCSR-saving conversion macro"""
    lo, hi = t.start, t.end
    line = seq[lo].line
    if not line or any(seq[i].line != line for i in range(lo, hi + 1)):
        return False
    a = lo
    while a > 0 and seq[a - 1].line == line and lo - a < 40:
        a -= 1
    b = hi
    while b + 1 < len(seq) and seq[b + 1].line == line and b - hi < 40:
        b += 1
    mns = [seq[i].mn for i in range(a, b + 1)]
    return "cfc1" in mns and "ctc1" in mns and any(m.startswith("cvt.w.") for m in mns)


def events(temps, rev, alloc_first):
    """[(kind, cc -S index, Temp)] in the order the model applies them"""
    at = {}
    for t in temps:
        at.setdefault(t.start, ([], []))[0].append(t)
        if t.end != t.start:
            at.setdefault(t.end, ([], []))[1].append(t)
    ev = []
    for i in sorted(at):
        al, fr = at[i]
        fr = sorted(fr, key=lambda t: -t.pos if rev else t.pos)
        a = []
        for t in al:
            a.append(("alloc", i, t))
            if t.end == t.start:
                a.append(("free", i, t))
        f = [("free", i, t) for t in fr]
        ev += a + f if alloc_first else f + a
    return ev


ROTATE = [0]  # --rotate: ugen's free list at the function head, rotated left by this many places


class State:
    def __init__(self, pool, q=None, held=None, freed=None):
        self.pool = pool
        if q is None:
            k = ROTATE[0] % len(pool) if pool else 0
            q = list(pool[k:]) + list(pool[:k])
        self.q = q
        self.held = held or {}
        self.freed = freed or {}

    def copy(self):
        return State(self.pool, list(self.q), dict(self.held), dict(self.freed))


def step(st, e, reg_of):
    """apply one event; an allocation returns (kind, register, queue before, position)"""
    kind, i, t = e
    if kind == "free":
        r = st.held.pop(t, None)
        if r is not None and r not in st.q:
            st.q.append(r)
            st.freed[r] = i
        return None
    want = reg_of(t)
    before = list(st.q)
    if want is not None and want not in st.pool:
        return ("none", want, before, 0)
    if want is None:
        if not st.q:
            return None
        st.held[t] = st.q.pop(0)
        return ("pred", st.held[t], before, 0)
    pos = -1
    if want in st.q:
        pos = st.q.index(want)
        st.q.remove(want)
    else:
        for o in [o for o, r in st.held.items() if r == want]:
            del st.held[o]
    st.held[t] = want
    if t.rom_only:
        return ("romonly", want, before, pos)
    return ("ok" if pos == 0 else "off", want, before, pos)


def rotate(st, ahead):
    st.q = [r for r in st.q if r not in ahead] + [r for r in ahead if r in st.q]


def replay(ev, pool, given, look=8, held=None):
    """[(event, kind, register, queue before, position, reading, {register: freed at})], allocations only.
    HELD(temp) is true where the ROM's register for it is one the ROM never freed (reading "held")."""
    st = State(pool)
    out, snaps, forced = [], [], {}
    for e in ev:
        e[2].inferred = False

    def reg_of(t):
        return forced.get(id(t)) or given(t)

    def retry(k):
        """an invisible temporary before event K that must have taken another register for K to fit"""
        for k0, st0, n0 in reversed(snaps):
            for alt in st0.q[1:3]:
                s2 = st0.copy()
                forced[id(ev[k0][2])] = alt
                res = [step(s2, e2, reg_of) for e2 in ev[k0:k + 1]]
                if not any(x and x[0] == "off" for x in res[1:]):
                    return k0, st0, n0
                del forced[id(ev[k0][2])]
        return None

    k = 0
    while k < len(ev):
        e = ev[k]
        snap = (k, st.copy(), len(out))
        res = step(st, e, reg_of)
        k += 1
        if res is None:
            continue
        kind, reg, before, pos = res
        kept = bool(held and kind == "off" and pos > 0 and held(e[2]))
        if kind == "pred":
            snaps.append(snap)
        elif kind == "off" and pos != 0 and not kept and id(e[2]) not in forced and snaps:
            again = retry(k - 1)
            if again:
                ev[again[0]][2].inferred = True
                k, st = again[0], again[1]
                del out[again[2]:]
                snaps = []
                continue
        if kind in ("ok", "off"):
            snaps = []
        reading = "held" if kept else ""
        if kind in ("off", "romonly") and pos > 0 and not kept:
            scores = []
            for hyp in ("order", "hidden"):
                s2 = st.copy()
                if hyp == "hidden":
                    rotate(s2, before[:pos])
                bad = seen = 0
                for e2 in ev[k:]:
                    r2 = step(s2, e2, reg_of)
                    if r2 and r2[0] in ("ok", "off"):
                        seen += 1
                        bad += r2[0] == "off"
                        if seen >= look:
                            break
                scores.append((bad, hyp))
            reading = min(scores)[1]
            if reading == "hidden":
                rotate(st, before[:pos])
        out.append((e, kind, reg, before, pos, reading, dict(st.freed)))
    return out


def fit(temps, full, cross, rev, af):
    """our free list (FULL without uopt's t-registers) and the replay with it. The registers in CROSS have
    a life over a block boundary: uopt's, unless every allocation of one sits at the head of the queue.
    After that a register is dropped only when the queue fits clearly better without it (a guess)."""
    def run(pool):
        return replay(events([t for t in temps if t.reg in pool], rev, af), pool, lambda t: t.reg)

    def offs(res):
        return sum(1 for x in res if x[1] == "off")

    pool = [r for r in full if r not in cross]
    res = run(pool)
    while len(pool) >= 3:  # (an empty pool: every register crosses a block boundary; main() says so)
        good, bad = {}, {}
        for x in res:
            if x[1] == "ok":
                good[x[2]] = good.get(x[2], 0) + 1
            elif x[1] == "off":
                for rg in [x[2]] + x[3][:max(x[4], 0)]:
                    bad[rg] = bad.get(rg, 0) + 1
        worst = max(pool, key=lambda rg: bad.get(rg, 0) - good.get(rg, 0))
        if bad.get(worst, 0) < 2 or bad[worst] <= good.get(worst, 0):
            break
        pool.remove(worst)
        res = run(pool)
    for r in cross:
        p2 = [x for x in full if x in pool or x == r]
        res2 = run(p2)
        mine = [x for x in res2 if x[2] == r]
        if mine and all(x[1] == "ok" for x in mine) and offs(res2) <= offs(res):
            pool, res = p2, res2
    return pool, res


def stays(seq):
    """the stays of values in $sp slots, in code order (not by control flow): [[offset, index of the store
    (None: a slot read with no store before it), [indexes of the loads]]], and {offset: index} of the slots
    whose address is taken. The slots of the saved registers are left out."""
    saved, written, left = set(), set(), None
    for x in seq:
        if x.sp_off is not None and x.sp_kind == "store" and x.regs[0] in SAVED and x.regs[0] not in written:
            saved.add(x.sp_off)
        if x.dest():
            written.add(x.dest())
        if left is not None:
            break  # (the delay slot of the first branch or call may still hold a prologue store)
        if x.is_branch or x.is_jump:
            left = 1
    cur, out, addr = {}, [], {}
    for i, x in enumerate(seq):
        if x.sp_off is None or x.sp_off in saved:
            continue
        if x.sp_kind == "addr":
            addr.setdefault(x.sp_off, i)
        elif x.sp_kind == "store":
            cur[x.sp_off] = [x.sp_off, i, []]
            out.append(cur[x.sp_off])
        elif x.sp_off in cur:
            cur[x.sp_off][2].append(i)
        elif x.mn in ("lb", "lbu", "lh", "lhu") and x.sp_off & ~3 in cur:
            cur[x.sp_off & ~3][2].append(i)  # the low byte or half of a stored word
        else:
            cur[x.sp_off] = [x.sp_off, None, [i]]
            out.append(cur[x.sp_off])
    return out, addr


def kept_value(seq, i):
    """what the store at index I puts in its slot: the instruction that set the stored register"""
    reg = seq[i].regs[0]
    if reg == "r0":
        return "0"
    for p in range(i - 1, max(-1, i - 80), -1):
        x = seq[p]
        if x.is_call and p + 1 < i and reg in RESULT:
            return "result of " + " ".join(x.text().split())
        if x.dest() == reg:
            return " ".join(x.text().split())
    return S.rname(reg) + (" as on entry" if reg in ENTRY else " (set far above)")


def print_slots(oins, rins, o2r, line_of, brief):
    """the --slots listing: every stay of a value in an $sp slot, ours beside the ROM's (BRIEF: only the
    stays that differ)"""
    (ost, oaddr), (rst, raddr) = stays(oins), stays(rins)
    ofr, rfr = S.frame_of(oins), S.frame_of(rins)

    def key(s):
        return s[1] if s[1] is not None else s[2][0]

    def value(seq, s):
        return kept_value(seq, s[1]) if s[1] is not None else "(no store: the caller's, or through &)"

    def span(seq, s):
        return ("%d" % len(s[2])) + (", to +%03X" % seq[s[2][-1]].off if s[2] else "")

    rkey = {key(s): s for s in rst}
    print("-- spill slots (frame: ours 0x%X, ROM 0x%X). One row per stay: a store to an $sp slot and the loads of "
          "it, in code order (not by control flow); the saved registers are left out. * = the ROM keeps that "
          "value in another slot; + = a stay only the ROM has; - = only ours%s" % (
              ofr, rfr, " (--brief: only those rows)" if brief else ""))
    print("     %-6s %-6s %-5s %-38s %-26s %s" % ("ours", "ROM", "at", "value: what set the stored register",
                                                  "loads ours | ROM", "C line"))
    seen, ours_at, lines = set(), {}, {}
    for s in ost:
        r = rkey.get(o2r.get(key(s)))
        if r is not None and id(r) in seen:
            r = None
        v = value(oins, s)
        where = line_of(oins[key(s)])
        if where and where.split(":")[0] not in lines.setdefault(s[0], []):
            lines[s[0]].append(where.split(":")[0])
        if r is not None:
            seen.add(id(r))
            rv = value(rins, r)
            if rv != v:
                v += "  (ROM: %s)" % rv
            if r[0] != s[0] and s[0] not in ours_at.setdefault(r[0], []):
                ours_at[r[0]].append(s[0])
        if brief and r is not None and r[0] == s[0]:
            continue
        print("   %s 0x%-4X %-6s +%03X  %-38s %-26s %s" % (
            "-" if r is None else ("*" if r[0] != s[0] else " "), s[0], "0x%X" % r[0] if r is not None else "",
            oins[key(s)].off, v, span(oins, s) + (" | " + span(rins, r) if r is not None else ""), where))
    for r in rst:
        if id(r) not in seen:
            print("   + %-6s 0x%-4X +%03X  %-38s %-26s (the ROM's offset)" % (
                "", r[0], rins[key(r)].off, value(rins, r), "| " + span(rins, r)))
    print("   slots by offset: stays ours / ROM, the C lines of ours")
    for off in sorted({s[0] for s in ost + rst} | set(oaddr) | set(raddr), reverse=True):
        no, nr = (sum(1 for s in st if s[0] == off) for st in (ost, rst))
        notes = [n for n, c in (("address taken in ours", off in oaddr), ("address taken in the ROM", off in raddr),
                                ("a parameter's home or stack argument", off >= max(ofr, rfr)),
                                ("ROM only", not no and off not in oaddr), ("ours only", not nr and off not in raddr),
                                ("ours keeps these at %s" % ", ".join("0x%X" % x for x in ours_at.get(off, [])),
                                 off in ours_at)) if c]
        got = lines.get(off, [])
        print("   %s 0x%-4X %2d / %-2d  %s" % ("*" if (no == 0) != (nr == 0) or off in ours_at else " ", off, no, nr,
                                             "; ".join(notes + [" ".join(got[:8] + ["..."] * (len(got) > 8))] * bool(got))))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], epilog=__doc__.split("\n\n", 1)[1],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("func", help="func_XXXXXXXX, func_mNNN_XXXXX or a main-segment C name")
    ap.add_argument("--file", help="the C file (a scratch copy works)")
    ap.add_argument("--asm", help="the .s / INCLUDE_ASM name, when FUNC is a C name")
    ap.add_argument("--module", help="mNNN, for a module function not named func_mNNN_XXXXX")
    ap.add_argument("--nm", action="store_true", help="compile the whole file with -DNON_MATCHING")
    ap.add_argument("--fp", action="store_true", help="replay the float temporaries (f4 f6 f8 f10 f16 f18) instead")
    ap.add_argument("--all", action="store_true", help="print every divergence in full (default: the first, "
                    "then one line each)")
    ap.add_argument("--brief", action="store_true", help="one line per divergence (for sweeps)")
    ap.add_argument("--context", type=int, default=6, help="cc -S instructions shown each side of a divergence")
    ap.add_argument("--trace", metavar="A:B", help="also print every event with both queues for cc -S indexes A "
                    "to B, or for the instructions of C lines A to B (with L: L6400:L6500)")
    ap.add_argument("--slots", action="store_true", help="also list the $sp slots each side spills to, with the "
                    "value kept there at each stay")
    ap.add_argument("--rotate", default="0", metavar="N|auto", help="start ugen's free list rotated left by N "
                    "places (on big functions ugen's list at the head is where its previous pass over the "
                    "function ended, not t6..t5); 'auto' picks the rotation that fits our own code best")
    ap.add_argument("--tag", default="treg", help="ccs_side's scratch directory tag")
    args = ap.parse_args()

    cmd = [sys.executable, os.path.join(HERE, "ccs_side.py"), args.func, "--keep", "--no-lines", "--tag", args.tag]
    for opt in ("asm", "module"):
        if getattr(args, opt):
            cmd += ["--" + opt, getattr(args, opt)]
    if args.file:
        cmd += ["--file", os.path.abspath(args.file)]
    if args.nm:
        cmd.append("--nm")
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=S.ROOT)
    m = re.search(r"^(\w+): cc -S (\S+) \| object (\S+) \| ROM (\S+)$", r.stdout, re.M)
    if r.returncode or not m:
        sys.exit("treg_queue: ccs_side.py failed:\n" + (r.stdout + r.stderr)[-2000:])
    cname = m.group(1)
    sfile, ofile, rom_s = (os.path.join(S.ROOT, m.group(k)) for k in (2, 3, 4))
    words = re.search(r"^\s+words: .*$", r.stdout, re.M)
    src = open(sfile[:-2] + ".c", errors="replace").read().split("\n")

    dis = S.C.disassembler(pseudos=False)
    cins, _ = S.parse_ccs(sfile, cname)
    rins, vram = S.read_rom_s(rom_s, dis)
    oins, err = S.read_obj(ofile, cname, dis, vram)
    if err:
        sys.exit("treg_queue: " + err)
    oseg, osigs = S.obj_segments(oins)
    cseg, csigs = S.ccs_segments(cins)
    S.match_ccs(oins, oseg, S.map_segments(osigs, csigs), cins, cseg)
    S.rescue(oins, cins)
    o2r = {}
    uneven = len(oins) != len(rins)

    def sig(x):
        # at another length the mnemonics alone pair runs of stores badly: add what as1 can't change
        return (x.mn, x.sp_off, tuple(r for r in x.regs if r in FIXED)) if uneven else x.mn
    sm = difflib.SequenceMatcher(None, [sig(x) for x in oins], [sig(x) for x in rins], autojunk=False)
    for tag, i1, i2, j1, j2 in sm.get_opcodes():
        if tag in ("equal", "replace"):
            for k in range(min(i2 - i1, j2 - j1)):
                o2r[i1 + k] = j1 + k
    r2o = {v: k for k, v in o2r.items()}

    full = FP_POOL if args.fp else INT_POOL
    temps = merge_macro(lives(cins, c_ops, full), cins)

    where = [next((tp.obj.idx for tp in ci.tpls if tp.primary and tp.obj is not None), None) for ci in cins]

    def paired(tp):
        """(object word, ROM word) of a cc -S template when both exist and are the same instruction"""
        o = tp.obj
        ri = o2r.get(o.idx) if o is not None else None
        if ri is None or rins[ri].mn != o.mn or len(rins[ri].regs) != len(o.regs):
            return None, None
        i = tp.ci.idx
        near = [p for p in where[max(0, i - 3):i] + where[i + 1:i + 4] if p is not None]
        if near and min(abs(o.idx - p) for p in near) > 16:
            return None, None  # ccs_side matched a far word (as1's copy of a branch target): no evidence
        return o, rins[ri]

    def rom_of(t):
        """[(ROM word, ROM register)] standing where our life T has its register, from the paired words"""
        cand = []
        for i in [t.start] + t.uses:
            for tp in cins[i].tpls:
                o, r_ = paired(tp)
                if o is None:
                    continue
                hit = [k for k, x in enumerate(o.regs) if x == t.reg]
                if (not hit and i == t.start and t.reg in full and tp.primary and o.dest() is not None
                        and o.dest() not in full and r_.dest() in full):
                    hit = [o.regs.index(o.dest())]  # as1 retargeted ours; the ROM still shows a temporary
                cand += [(r_.idx, r_.regs[k]) for k in hit]
        return cand

    # the ROM's register for each of our temporaries
    claimed = set()
    for t in temps:
        cand = rom_of(t)
        for j in (t.start - 1, t.start - 2):
            # as1 folded the instruction before into this one (sll+srl, lbu+and 255): its word has our register
            if cand or j < 0 or t.reg in c_ops(cins[j])[0]:
                break
            for tp in cins[j].tpls:
                o, r_ = paired(tp)
                if o is not None and tp.primary and o.dest() == t.reg:
                    cand.append((r_.idx, r_.dest()))
        if cand:
            t.rom = cand[0][1]
            claimed |= {c for c in cand if c[1] == t.rom}
            t.rom_words = sorted(c[0] for c in cand if c[1] == t.rom)

    # our side: the model's two free-order choices and uopt's registers, settled on our own code
    ccut = sorted({c.idx for c in cins if c.labels} | {c.idx + 1 for c in cins if c.is_br()})
    ocross = [r for r in full if any(t.reg == r and spans(t, ccut, cins) for t in temps)]
    best = None
    if args.rotate == "auto":
        rots = range(len(full))
    else:
        try:
            rots = [int(args.rotate)]
        except ValueError:
            sys.exit("treg_queue: --rotate takes a number or 'auto'")
    for rot in rots:
        ROTATE[0] = rot
        for rev in (False, True):
            for af in (False, True):
                opool, ours = fit(temps, full, ocross, rev, af)
                off = sum(1 for x in ours if x[1] == "off")
                if best is None or (off, -len(opool), rot) < best[0]:
                    best = ((off, -len(opool), rot), rev, af, opool, ours)
    (off, _, rot), rev, af, opool, ours = best
    ROTATE[0] = rot
    ourq = {id(x[0][2]): x for x in ours}

    # the ROM's uopt registers: a t-register that stands where ours has a variable (one of our uopt
    # t-registers, or a v/a register's life over a block boundary) more often than where ours has a
    # temporary. The ROM's own lives are no evidence: as1 forwards loads and splits macros across blocks.
    var, tmp, rvar = {}, {}, {}
    for t in temps:
        if t.rom in full:
            d = tmp if t.reg in opool else var
            d[t.rom] = d.get(t.rom, 0) + 1
            if t.reg not in opool:
                rvar.setdefault(t.rom, "as ours" if t.rom == t.reg else "our " + S.rname(t.reg))
    for t in lives(cins, c_ops, ["f0", "f2", "f12", "f14"] if args.fp else ["r%d" % k for k in range(2, 8)]):
        got = [c[1] for c in rom_of(t)] if t.uses and t.uses[0] != t.start and spans(t, ccut) else []
        r = max(got, key=got.count) if got else None
        if r in full and got.count(r) > 1:
            var[r] = var.get(r, 0) + 1
            rvar.setdefault(r, "our " + S.rname(t.reg))
    rvar = {r: why for r, why in rvar.items() if var[r] >= tmp.get(r, 0)}
    rpool = [r for r in full if r not in rvar]
    rlives = lives(rins, m_ops, full)

    # temporaries only the ROM shows, placed by the cc -S index of the paired word
    key, last = [], 0
    for ri in range(len(rins)):
        o = r2o.get(ri)
        if o is not None and oins[o].ccs is not None:
            last = oins[o].ccs.ci.idx
        key.append(last)
    extra = []
    for rt in rlives:
        o = r2o.get(rt.start)
        if rins[rt.start].mn == "cfc1" or any((ri, rt.reg) in claimed for ri in [rt.start] + rt.uses):
            continue
        if rt.reg not in rpool or (o is not None and oins[o].mn == rins[rt.start].mn and oins[o].dest() in full):
            continue  # a uopt register; or ours has a temporary in that word too (as1's copy of a branch target)
        near = [t for t in temps if t.rom is None and t.reg in opool and abs(t.start - key[rt.start]) <= 4]
        if near:  # an invisible temporary of ours stands there: the ROM shows its register
            min(near, key=lambda t: abs(t.start - key[rt.start])).rom = rt.reg
            continue
        t = Temp(rt.reg, key[rt.start])
        t.uses = [max(key[rt.end], key[rt.start])] if rt.uses else []
        t.rom, t.rom_only, t.rom_at = rt.reg, True, rt.start
        extra.append(t)

    def kept_life(reg, ri, before):
        """(our earlier temporary, the ROM's life of REG) when the ROM took REG before its word RI, for an
        earlier temporary of ours that began before cc -S index BEFORE, and still uses it at RI or later"""
        for rt in rlives:
            if rt.reg == reg and rt.start < ri <= rt.end:
                for t0 in temps:
                    if t0.rom == reg and t0.start < before and any(rt.start <= w < ri for w in t0.rom_words):
                        return t0, rt
        return None

    def held_of(t):
        """a value the ROM holds in one temporary where ours takes a second one for it"""
        return kept_life(t.rom, t.rom_words[0], t.start) if t.rom_words and not t.rom_only else None

    for t in temps:
        t.rom_only = t.reg not in opool
    rom = replay(events([t for t in temps + extra if t.reg in opool or t.rom in rpool], rev, af), rpool,
                 lambda t: t.rom if t.rom or t.reg in opool else "-", held=held_of)
    div = [x for x in rom if x[1] in ("off", "none", "romonly")]
    nheld = sum(1 for x in div if x[5] == "held")

    def nm(regs):
        return " ".join(S.rname(x) for x in regs) or "(empty)"

    def words_of(j):
        o = next((tp.obj for tp in cins[j].tpls if tp.primary and tp.obj is not None), None)
        if o is None:
            o = next((tp.obj for tp in cins[j].tpls if tp.obj is not None), None)
        r_ = rins[o2r[o.idx]] if o is not None and o.idx in o2r else None
        return o, r_

    def row(j, mark=" "):
        o, r_ = words_of(j)
        return "  %s %5d L%-5s %-32s %-34s %s" % (
            mark, j, cins[j].line or "", cins[j].text()[:32],
            ("+%03X %s" % (o.off, o.text()))[:34] if o is not None else "(as1 removed it)",
            ("+%03X %s" % (r_.off, r_.text()))[:34] if r_ is not None else "")

    def cline(n):
        return src[n - 1].strip()[:100] if n and 0 < n <= len(src) else ""

    print("treg_queue %s (%s temporaries): %d cc -S instructions" % (cname, "float" if args.fp else "integer",
                                                                    len(cins)))
    if words:
        print(words.group(0).rstrip())
    if uneven:
        print("   WARNING: our code is %d words, the ROM's %d: the pairing may be unreliable. Divergences near "
              "words with no partner mean little; bring the body to the ROM's length first." % (len(oins), len(rins)))
    print("   pool (ours): %s%s" % (nm(opool), "".join("; uopt has " + ", ".join(
        "%s (%s)" % (S.rname(r), "crosses blocks" if r in ocross else "model's guess") for r in x) for x in [
        [x for x in full if x not in opool]] if x)))
    print("   pool (ROM):  %s%s%s" % (nm(rpool), "".join("; uopt has " + ", ".join(
        "%s (%s)" % (S.rname(r), rvar[r]) for r in x) for x in [[x for x in full if x in rvar]] if x),
        "  <== NOT OURS: uopt's use of the t-registers differs" if rpool != opool else ""))
    kind_ = "float" if args.fp else "integer"
    if not [r for r in full if r not in ocross]:
        print("   NOTE: our %s pool starts EMPTY: every one of %s has a life over a block boundary in our cc -S, so "
              "the model first counts them all as uopt's%s." % (kind_, nm(full), (
                  "; %s came back only because each of its allocations sits at the head of the queue" % nm(opool))
                  if opool else " and none came back: there is nothing of ours to replay"))
    if not rpool:
        print("   NOTE: the ROM's %s pool is EMPTY (every register stands where ours has a variable): the replay "
              "below can't place a temporary, so each line only shows where the ROM keeps that value. Compare "
              "uopt's registers by hand (ccs_side.py)." % kind_)
    print("   model check (ours): %d allocations, %d off the FIFO model; frees %s the allocation, operands %s" % (
        len(ours), off, "after" if af else "before", "right to left" if rev else "left to right")
        + ("; free list at the head rotated by %d" % rot if rot else ""))
    if args.rotate == "0" and any(x[1] == "off" for x in ours[:10]):
        print("   (ours is off the model near the head: on a big function ugen's free list there can be where its "
              "previous pass ended, so head divergences may be artefacts; try --rotate auto)")
    print("   ROM replay: %d allocations seen in the ROM, %d predicted (invisible), %d divergences (%s)" % (
        sum(1 for x in rom if x[1] in ("ok", "off")), sum(1 for x in rom if x[1] == "pred"), len(div),
        ", ".join("%d %s" % (sum(1 for x in div if x[1] == k) - (nheld if k == "off" else 0), n) for k, n in
                  (("off", "ROM skips"), ("none", "no temp"), ("romonly", "ROM only"))) + ", %d held" % nheld))
    if not div and opool and rpool and not (words and "MATCH" in words.group(0)):
        print("   the %s temporaries follow the ROM's queue: what still differs is not a temporary (uopt's "
              "registers, scheduling%s)" % ("float" if args.fp else "integer", "" if args.fp else "; try --fp"))

    lastok = None
    n = 0
    for x in rom:
        (_, i, t), kind, reg, before, pos, reading, freed = x
        if kind == "ok":
            lastok = x
            continue
        if kind == "pred":
            continue
        n += 1
        mine = ourq.get(id(t))
        ci = cins[i]
        if kind == "none":
            what = "no temp: ours takes %s, the ROM has the value in %s" % (S.rname(t.reg), S.rname(reg))
        elif kind == "romonly":
            what = "ROM only: the ROM takes %s where ours has %s" % (S.rname(reg), (
                "no temporary (+0x%03X %s)" % (rins[t.rom_at].off, " ".join(rins[t.rom_at].text().split())))
                if t.rom_at is not None else "the uopt register " + S.rname(t.reg))
        elif pos < 0:
            what = "the ROM takes %s, which the model still holds (a value live across this point?)" % S.rname(reg)
        elif reading == "held":
            t0, rt = held_of(t)
            what = "held: ours takes %s; the ROM takes nothing, it still has the value in %s from cc -S %d (L%s)" % (
                S.rname(t.reg), S.rname(reg), t0.start, cins[t0.start].line)
        else:
            what = "ROM skips %d (%s): ours takes %s, the ROM %s, %s in its queue" % (
                pos, reading, S.rname(t.reg), S.rname(reg), ("%d places down" % pos) if pos > 1 else "second")
        flag = "  [ours is off the model here too]" if mine and mine[1] == "off" else ""
        ri = t.rom_words[0] if t.rom_words else t.rom_at
        still = []  # skipped registers the ROM has not freed: the model's queue is wrong about them
        if kind in ("off", "romonly") and pos > 0 and reading != "held" and ri is not None:
            still = [(rg, k) for rg, k in ((rg, kept_life(rg, ri, i)) for rg in before[:pos]) if k and k[0].end < i]
            for rg, (t0, rt) in still:
                flag += "  [the ROM still holds %s from cc -S %d (L%s): a held value, not a skipped temporary]" % (
                    S.rname(rg), t0.start, cins[t0.start].line)
        if t.inferred:
            flag += "  [invisible in the ROM: the next visible allocation fits only if this one took %s]" % S.rname(reg)
        if (n > 1 and not args.all) or args.brief:
            print("#%-3d cc -S %5d L%-5s %s%s" % (n, i, ci.line or "", what, flag))
            continue
        print("== divergence %d of %d: %s%s" % (n, len(div), what, flag))
        print("   at cc -S %d, C line %s: %s" % (i, ci.line, cline(ci.line)))
        print("   ROM queue before: %s" % nm(before))
        if mine:
            print("   our queue before: %s" % nm(mine[3]))
        if lastok is not None:
            j = lastok[0][1]
            print("   last agreeing allocation: %s at cc -S %d (L%s) %s" % (
                S.rname(lastok[2]), j, cins[j].line, " ".join(cins[j].text().split())))
        if reading == "held":
            t0, rt = held_of(t)
            print("   ROM:  %s taken at +0x%03X (%s), used until +0x%03X (%s)" % (
                S.rname(reg), rins[rt.start].off, " ".join(rins[rt.start].text().split()), rins[rt.end].off,
                " ".join(rins[rt.end].text().split())))
            print("   ours: %s taken at cc -S %d (L%s) %s, freed after cc -S %d (L%s); then %s here for the same "
                  "value" % (S.rname(t0.reg), t0.start, cins[t0.start].line, " ".join(cins[t0.start].text().split()),
                             t0.end, cins[t0.end].line, S.rname(t.reg)))
            print("   reading: the original kept one value in a temporary from line %s to line %s: evaluated once "
                  "and used in both places, where ours loads or computes it twice. (If the next allocation "
                  "then reads \"skips 1 (hidden)\", ugen did take a temporary and as1 forwarded the reload.)" % (
                      cins[t0.start].line, ci.line))
        elif kind == "off" and pos > 0:
            for rg in before[:pos + 1]:
                j = freed.get(rg)
                print("   ROM model: %s was freed after %s" % (S.rname(rg), (
                    "cc -S %d (L%s) %s" % (j, cins[j].line, " ".join(cins[j].text().split())))
                    if j is not None else "nothing yet"))
            if reading == "hidden":
                print("   reading: the ROM took %d more temporar%s between the last agreeing allocation and here "
                      "(or freed %s late)" % (pos, "y" if pos == 1 else "ies", nm(before[:pos])))
            else:
                print("   reading: the ROM freed %s before %s: those values died in the other order in the "
                      "original" % (S.rname(reg), nm(before[:pos])))
        shown = None
        for j in range(max(0, i - args.context), min(len(cins), i + args.context + 1)):
            if cins[j].line != shown:
                shown = cins[j].line
                print("        %5s| %s" % (shown or "", cline(shown)))
            print(row(j, ">" if j == i else " "))

    if args.trace:
        a, b = args.trace.split(":")
        if a[:1] == "L":  # by C line: cc -S is not in line order, so select, don't span
            sel = [c.idx for c in cins if c.line and int(a[1:]) <= c.line <= int(b.lstrip("L"))]
        else:
            sel = list(range(int(a), min(int(b) + 1, len(cins))))
        rq = {id(x[0][2]): x for x in rom}
        print("-- trace %s: %d cc -S instructions (allocations: ours [queue before] | ROM [queue before])" % (
            args.trace, len(sel)))
        for k, j in enumerate(sel):
            if k and j != sel[k - 1] + 1:
                print("        ...")
            print(row(j))
            for t in temps + extra:
                mo, ro = ourq.get(id(t)), rq.get(id(t))
                if not mo and not ro:
                    continue
                if t.start == j:
                    print("          alloc %-3s [%s] | ROM %s %-3s [%s]%s" % (
                        S.rname(t.reg) if mo else "-", nm(mo[3]) if mo else "",
                        ro[1] if ro else "-", S.rname(ro[2]) if ro else "", nm(ro[3]) if ro else "",
                        "  (freed at once)" if t.end == t.start else ""))
                elif t.end == j:
                    print("          free  %-3s | ROM %s" % (S.rname(t.reg) if mo else "-",
                                                             S.rname(t.rom) if t.rom else "(predicted)"))

    if args.slots:
        def line_of(o):
            n = o.ccs.ci.line if o.ccs is not None else None
            return "L%s: %s" % (n, cline(n)[:60]) if n else ""
        print_slots(oins, rins, o2r, line_of, args.brief)


if __name__ == "__main__":
    main()
