#!/usr/bin/env python3
"""The runner on the x86_64 exe (docs/port.md, "Stage 5: x86_64").

Takes every runner.py option and runs runner.py's own code; only the build changes: the exe is
`port/tools/stage2.py --x64` in build/port/runner64 (built with clang for x86_64-w64-mingw32, N64 RAM still at
0x80000000), and the window's DLLs come from an x64 build of port/live (`env ARCH=x64 bash
port/tools/live_build.sh DIR`). Give --out and --live-dir folders of their own: the saved states, pictures and
the DLL are the x64 build's.

    python3 port/runner/run64.py --out C:\\...\\r64 --live-dir C:\\...\\x64 --states 01_boot
"""
import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import runner  # noqa: E402

runner.BUILD = os.path.join(runner.ROOT, "build", "port", "runner64")
runner.EXE = os.path.join(runner.BUILD, "jfg_stage2.exe")
runner.ADDR2LINE = "x86_64-w64-mingw32-addr2line"


def build64(args, out, need_window):
    """make (the matching build), stage2.py --x64 into build/port/runner64, and the x64 DLLs"""
    os.makedirs(out, exist_ok=True)
    logpath = os.path.join(out, "build.txt")
    with open(logpath, "w") as log:
        if not runner.step(log, "make (the matching build and its ROM check)", ["make"], 3600):
            return "`make` failed (see %s)" % logpath
        cmd = [sys.executable, "port/tools/stage2.py", "--x64", "--out", os.path.relpath(runner.BUILD, runner.ROOT),
               "--rom", args.rom]
        if not runner.step(log, "the x86_64 stage-2 exe (port/tools/stage2.py --x64)", cmd, 3600):
            return "port/tools/stage2.py --x64 failed (see %s)" % logpath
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
    sys.exit(runner.main())
