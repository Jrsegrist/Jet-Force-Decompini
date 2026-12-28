#!/usr/bin/env python3
"""The runner on the x86_64 exe (docs/port.md, "Stage 5: x86_64"; docs/port_x64.md).

Takes every runner.py option and runs runner.py's own code; only the build changes: the exe is
`port/tools/stage2.py --x64` in build/port/runner64 (built with clang for x86_64-w64-mingw32, N64 RAM still at
0x80000000), and the window's DLLs come from an x64 build of port/live (`env ARCH=x64 bash
port/tools/live_build.sh DIR`). Give --out and --live-dir folders of their own: the saved states, pictures and
the DLL are the x64 build's.

    python3 port/runner/run64.py --out C:\\...\\r64 --live-dir C:\\...\\x64 --states 01_boot

Options of its own (taken out before runner.py reads the rest):
  --msvc        the exe linked by MSVC's link.exe (`stage2.py --msvc`), in build/port/runner64msvc
  --fix-ub      with the PORT_FIX_UB twins (`stage2.py --fix-ub`; the scenarios were recorded without them)
  --exe-dir DIR an exe already built in DIR (with --no-build; its window DLLs must be next to it)
"""
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import runner  # noqa: E402

OWN = {"msvc": False, "fix_ub": False}


def own_options(argv):
    """take run64.py's own options out of argv (the rest is runner.py's)"""
    rest, i = [], 0
    exe_dir = None
    while i < len(argv):
        a = argv[i]
        if a == "--msvc":
            OWN["msvc"] = True
        elif a == "--fix-ub":
            OWN["fix_ub"] = True
        elif a == "--exe-dir" and i + 1 < len(argv):
            i += 1
            exe_dir = argv[i]
        else:
            rest.append(a)
        i += 1
    name = "runner64" + ("msvc" if OWN["msvc"] else "") + ("fixub" if OWN["fix_ub"] else "")
    runner.BUILD = os.path.realpath(exe_dir) if exe_dir else os.path.join(runner.ROOT, "build", "port", name)
    runner.EXE = os.path.join(runner.BUILD, "jfg_stage2.exe")
    return rest


runner.BUILD = os.path.join(runner.ROOT, "build", "port", "runner64")
runner.EXE = os.path.join(runner.BUILD, "jfg_stage2.exe")
runner.ADDR2LINE = "x86_64-w64-mingw32-addr2line"


def build64(args, out, need_window):
    """make (the matching build), stage2.py --x64 (or --msvc) into the build folder, and the x64 DLLs"""
    os.makedirs(out, exist_ok=True)
    logpath = os.path.join(out, "build.txt")
    with open(logpath, "w") as log:
        if not runner.step(log, "make (the matching build and its ROM check)", ["make"], 3600):
            return "`make` failed (see %s)" % logpath
        flags = (["--msvc"] if OWN["msvc"] else ["--x64"]) + (["--fix-ub"] if OWN["fix_ub"] else [])
        cmd = [sys.executable, "port/tools/stage2.py"] + flags + ["--out", os.path.relpath(runner.BUILD, runner.ROOT),
                                                                  "--rom", args.rom]
        if not runner.step(log, "the x86_64 stage-2 exe (port/tools/stage2.py %s)" % " ".join(flags), cmd, 3600):
            return "port/tools/stage2.py %s failed (see %s)" % (" ".join(flags), logpath)
        if not need_window:
            return None
        live = args.live_dir
        have = all(os.path.exists(os.path.join(live, "b", d)) for d in runner.LIVE_DLLS)
        if args.dll == "build" or not have:
            if not runner.step(log, "the window's x64 DLL (ARCH=x64 port/tools/live_build.sh %s)" % live,
                               ["env", "ARCH=x64", "bash", "port/tools/live_build.sh", live, runner.BUILD], 7200):
                return "port/tools/live_build.sh failed (see %s)" % logpath
        else:
            for d in runner.LIVE_DLLS:
                shutil.copy2(os.path.join(live, "b", d), os.path.join(runner.BUILD, d))
        # an x86 DLL can't load into the x64 exe: say so plainly rather than as a failed run
        r = subprocess.run(["x86_64-w64-mingw32-objdump", "-f", os.path.join(runner.BUILD, "jfg_live.dll")],
                           capture_output=True, text=True)
        if "x86-64" not in r.stdout:
            return "%s/b/jfg_live.dll is not an x64 DLL (build it with ARCH=x64)" % live
    return None


runner.build = build64

if __name__ == "__main__":
    sys.argv[1:] = own_options(sys.argv[1:])
    sys.exit(runner.main())
