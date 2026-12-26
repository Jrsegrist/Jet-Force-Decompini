#!/usr/bin/env python3
"""IR pass of the 64-bit build (docs/port.md, stage 5): what clang 18 gets wrong, or what x86_64 does differently
from the N64, for code with 4-byte N64 pointers (`T * N64P` = `__ptr32 __uptr`, LLVM `ptr addrspace(271)`).

The game C is compiled to LLVM IR (stage2.py --x64), this rewrites the .ll in place, and llc-style clang -c makes
the object.  Rewrites:

 1. A call through an N64 function pointer (`call addrspace(271) void %fp(...)`): clang 18's x86 backend loads 8
    bytes for it (`jmpq *4(%rax)` style) or fails ("Cannot select X86ISD::CALL").  The callee is cast to a host
    pointer first and called as an ordinary pointer.
 2. An N64 pointer passed where the callee reads a host pointer: a variadic position, or a call to a function
    declared without a prototype (main's module calls through func_80054530, whose real target takes host
    pointers).  4 bytes would go where 8 are read: the argument is widened (zero-extended) first.
 3. A signed 32-bit int converted to a pointer (`sext i32` then `inttoptr`): on the N64 it is the same 32 bits;
    here an address >= 0x80000000 would sign-extend into 0xFFFFFFFF8xxxxxxx.  Such a sext becomes a zext, and a
    negative constant converted to a pointer becomes its 32-bit value (so `(u8 *) -1` still equals `(u8 *) s32`).
 4. Alignment over 4 on memory accesses and globals: x86_64 aligns arrays of 16 bytes or more to 16 and may use
    aligned SSE moves on them, but N64 data (main's image, module data) is only as aligned as the N64 needs.
    Every `align` above 4 becomes 4, except stack slots (alloca), function definitions and the globals defined
    here, whose alignment over 8 becomes 8 (the 32-bit build's most: a display list in the exe's data must stay
    8-aligned, as the RSP reads it).  (From the Blast Decorps port's llalign64.py, MIT, same author.)
 5. A host address in an N64 pointer of a static initializer (`addrspacecast (ptr @x to ptr addrspace(271))`):
    the asm printer cannot lower that cast; `inttoptr (i32 ptrtoint (ptr @x to i32) ...)` is the same value (the
    image is below 4 GB) and becomes a 32-bit relocation.

usage: port/tools/llfix64.py FILE.ll [...]   (prints counts; exit 1 on a form it doesn't know)
"""
import re
import sys

AS = r"addrspace\((?:270|271)\)"
CALL = re.compile(r"^(?P<pre>\s*(?:%[-\w.$]+ = )?(?:tail |musttail |notail )?call )(?P<as>addrspace\((?:270|271)\) )"
                  r"(?P<rest>.*)$")
CALLEE = re.compile(r"(%[-\w.$]+|@[-\w.$]+|addrspacecast \(ptr (@[-\w.$]+) to ptr " + AS + r"\))\(")
SEXT = re.compile(r"^\s*(%[-\w.$]+) = sext i32 (.+?) to i64(?:, !.*)?\s*$")   # (-g: `, !dbg !N` after it)
NEGPTR = re.compile(r"inttoptr \(i64 (-\d+) to ptr")
ALIGN = re.compile(r"\balign (8|16|32|64)\b")
# a global defined here (not `external`): its own placement, kept 8-aligned like the 32-bit build's (display lists
# in the exe's data must be: the RSP reads them at 8-byte addresses)
GLOBALDEF = re.compile(r"^@[-\w.$\"]+ = (?!.*\bexternal\b).*\b(?:global|constant)\b")
DECLARE = re.compile(r"^declare .*?@([-\w.$]+)\((.*)\)")
CALLSITE = re.compile(r"^(?P<pre>\s*(?:%[-\w.$]+ = )?(?:tail |musttail |notail )?call )(?P<mid>.*?)"
                      r"(?P<callee>@[-\w.$]+|%[-\w.$]+)\((?P<args>.*)\)(?P<post>[^()]*)$")


def split_args(s):
    out, depth, cur = [], 0, ""
    for ch in s:
        if ch in "([{<":
            depth += 1
        elif ch in ")]}>":
            depth -= 1
        if ch == "," and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    if cur.strip():
        out.append(cur)
    return out


def fixed_params(mid):
    """the explicit function type of a call (`i32 (ptr, ...)`): number of fixed parameters if variadic, else None"""
    m = re.search(r"\(([^()]*)\)\s*$", mid.strip())
    if not m or "..." not in m.group(1):
        return None
    ps = [p for p in split_args(m.group(1)) if p.strip()]
    return len(ps) - 1


def fix_const_casts(ln):
    """constant `addrspacecast (ptr X to ptr addrspace(27x))` (X any constant: @g, getelementptr (...), null):
    (new line, count)"""
    out, i, k = "", 0, 0
    while True:
        j = ln.find("addrspacecast (ptr ", i)
        if j < 0:
            return out + ln[i:], k
        p, depth = j + len("addrspacecast "), 0
        q = p
        while q < len(ln):
            if ln[q] == "(":
                depth += 1
            elif ln[q] == ")":
                depth -= 1
                if depth == 0:
                    break
            q += 1
        inner = ln[p + 1:q]
        m = re.match(r"^ptr (.*) to ptr (" + AS + r")$", inner)
        if not m:
            out += ln[i:q + 1]
            i = q + 1
            continue
        x, a = m.group(1), m.group(2)
        out += ln[i:j] + ("null" if x == "null" else "inttoptr (i32 ptrtoint (ptr %s to i32) to ptr %s)" % (x, a))
        i = q + 1
        k += 1


def fix(text):
    lines = text.split("\n")
    knr = set()
    for ln in lines:
        m = DECLARE.match(ln)
        if m and m.group(2).strip() == "...":
            knr.add(m.group(1))
    n = {"call": 0, "arg": 0, "sext": 0, "negptr": 0, "align": 0, "init": 0}
    out, tmp = [], [0]

    def fresh():
        tmp[0] += 1
        return "%%__llfix%d" % tmp[0]

    # 3: sext i32 -> i64 used only by inttoptr: zext (per function)
    body, func = [], []
    for ln in lines:
        func.append(ln)
        if ln.startswith("}"):
            body.append(func)
            func = []
    body.append(func)
    lines = []
    for f in body:
        text_f = "\n".join(f)
        for i, ln in enumerate(f):
            m = SEXT.match(ln)
            if not m:
                continue
            v = m.group(1)
            # (debug-info uses, `metadata i64 %v`, describe the value and don't count)
            uses = re.findall(r"(?<!metadata i64 )" + re.escape(v) + r"(?![-\w.$])", text_f)
            ptr_uses = re.findall(r"inttoptr i64 " + re.escape(v) + r" to ptr(?![-\w.$])", text_f)
            if len(uses) - 1 == len(ptr_uses) and ptr_uses:
                f[i] = ln.replace(" = sext i32 ", " = zext i32 ", 1)
                n["sext"] += 1
        lines.extend(f)

    for ln in lines:
        s = ln.lstrip()
        # 5: static initializers / constant operands
        if "addrspacecast (ptr " in ln and not CALL.match(ln):
            ln, k = fix_const_casts(ln)
            n["init"] += k
        # 3: negative constants as pointers
        if "inttoptr (i64 -" in ln:
            ln, k = NEGPTR.subn(lambda m: "inttoptr (i64 %d to ptr" % ((int(m.group(1)) & 0xFFFFFFFF)
                                                                      if int(m.group(1)) >= -0x80000000
                                                                      else int(m.group(1))), ln)
            n["negptr"] += k
        # 4: alignment
        if not s.startswith("define ") and " alloca " not in ln and ALIGN.search(ln):
            if GLOBALDEF.match(ln):
                ln, k = re.subn(r"\balign (16|32|64)\b", "align 8", ln)   # (a definition: as the 32-bit build)
            else:
                ln, k = ALIGN.subn("align 4", ln)
            n["align"] += k
        # 1: calls through N64 function pointers
        m = CALL.match(ln)
        if m:
            rest = m.group("rest")
            c = CALLEE.search(rest)
            if not c:
                sys.exit("llfix64: unknown call form: " + ln.strip())
            if c.group(2):
                callee = c.group(2)
            else:
                callee = fresh()
                ind = re.match(r"^\s*", ln).group(0)
                out.append("%s%s = addrspacecast ptr %s %s to ptr" % (ind, callee, m.group("as").strip(), c.group(1)))
            ln = m.group("pre") + rest[:c.start()] + callee + "(" + rest[c.end():]
            n["call"] += 1
        # 2: N64 pointers in variadic positions or to unprototyped callees
        cm = CALLSITE.match(ln) if (" call " in ln or s.startswith("call ")) else None
        if cm and "ptr addrspace(27" in cm.group("args"):
            callee = cm.group("callee")
            nfix = fixed_params(cm.group("mid"))
            if nfix is not None or (callee.startswith("@") and callee[1:] in knr):
                args = split_args(cm.group("args"))
                start = nfix if nfix is not None else 0
                pre = []
                for i in range(start, len(args)):
                    a = args[i].strip()
                    am = re.match(r"^ptr (" + AS + r")((?: \w+)*) (\S+)$", a)
                    if am:
                        v = fresh()
                        ind = re.match(r"^\s*", ln).group(0)
                        pre.append("%s%s = addrspacecast ptr %s %s to ptr" % (ind, v, am.group(1), am.group(3)))
                        args[i] = " ptr%s %s" % (am.group(2), v) if i else "ptr%s %s" % (am.group(2), v)
                        n["arg"] += 1
                if pre:
                    out.extend(pre)
                    # (a call without an explicit function type takes its type from the arguments again)
                    ln = cm.group("pre") + cm.group("mid") + callee + "(" + ",".join(args) + ")" + cm.group("post")
        out.append(ln)
    return "\n".join(out), n


def main():
    total = {}
    for path in sys.argv[1:]:
        text = open(path).read()
        new, n = fix(text)
        if new != text:
            with open(path, "w") as f:
                f.write(new)
        for k, v in n.items():
            total[k] = total.get(k, 0) + v
    print("llfix64: %d files %s" % (len(sys.argv) - 1, total))
    return 0


if __name__ == "__main__":
    sys.exit(main())
