#!/bin/bash
# Build jfg_live.dll (port/live/CMakeLists.txt: the window, RT64 and input of
# the windowed build) from WSL with MSVC for 32-bit Windows, and put it with
# its DLLs (SDL2, DXC) next to the stage-2 exe.
#
#   port/tools/live_build.sh DIR [EXEDIR]
#     DIR     a folder on a Windows drive (a WSL path: /mnt/c/...) for the
#             sources' mirror (DIR/src), RT64 at the pinned commit with
#             port/rt64/patches (DIR/rt64), the DXC and SDL2 downloads
#             (DIR/thirdparty) and the build (DIR/b).  MSVC compiling over
#             \\wsl.localhost is slow, so the build runs there.
#     EXEDIR  where the DLLs go (default build/port/stage2)
#   environment: JOBS  parallel compiles (default 4)
#                ARCH  x86 (default: the 32-bit game exe) or x64 (stage 5's
#                      x86_64 exe, docs/port.md); one DIR per ARCH
#
# RT64 is prepared with WSL's git by cmake/fetch_rt64.cmake, so the Windows
# side needs no git.  A tree with a .jfg_dev file in it is left as it is (for
# working on the patches: port/rt64/README.md).
#
# From the Blast Corps port's tools/msvc_build.sh
# (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same author).
set -e
port=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$port/.." && pwd)
dir=$1
exedir=${2:-$root/build/port/stage2}
case "$dir" in /mnt/[a-z]/*) ;; *) echo "live_build: $dir is not on a Windows drive" >&2; exit 1 ;; esac
mkdir -p "$dir/src/port" "$dir/thirdparty"
for d in live cmake rt64; do
  mkdir -p "$dir/src/port/$d"
  rsync -a --no-times --checksum --delete "$port/$d/" "$dir/src/port/$d/"
done

rt64="$dir/rt64"
if [ ! -f "$rt64/.jfg_dev" ]; then
  cmake -DDEST="$rt64" -P "$dir/src/port/cmake/fetch_rt64.cmake" ||
    { echo "live_build: RT64 could not be prepared in $rt64" >&2; exit 1; }
fi

vswhere="/mnt/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
[ -x "$vswhere" ] || { echo "live_build: no Visual Studio (vswhere.exe not found)" >&2; exit 1; }
vs=$("$vswhere" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 \
     -property installationPath | tr -d '\r')
[ -n "$vs" ] || { echo "live_build: no Visual Studio with the C++ tools" >&2; exit 1; }
wdir=$(wslpath -w "$dir")
arch=${ARCH:-x86}
case "$arch" in x86) vsarch=x86 ;; x64) vsarch=amd64 ;; *) echo "live_build: ARCH is x86 or x64" >&2; exit 1 ;; esac
defs="-DCMAKE_BUILD_TYPE=Release -DJFG_THIRDPARTY=$wdir\\thirdparty -DJFG_RT64_SOURCE=$wdir\\rt64 -DJFG_ARCH=$arch"
bat="$dir/build.bat"
{
  echo '@echo off'
  echo "call \"$vs\\Common7\\Tools\\VsDevCmd.bat\" -arch=$vsarch -host_arch=amd64 -no_logo >nul 2>nul"
  echo "cd /d \"$wdir\""
  echo "if not exist b\\build.ninja cmake -G Ninja -S src\\port\\live -B b $defs || exit /b 1"
  echo "cmake --build b -j ${JOBS:-4} --target jfg_live"
} | sed 's/$/\r/' > "$bat"
cd "$dir"
cmd.exe /c "$(wslpath -w "$bat")" 2>&1 | grep -v "vswhere.exe' is not recognized\|^operable program or batch file"
rc=${PIPESTATUS[0]}
[ "$rc" = 0 ] || exit "$rc"
mkdir -p "$exedir"
cp -u "$dir/b/jfg_live.dll" "$dir/b/SDL2.dll" "$dir/b/dxcompiler.dll" "$dir/b/dxil.dll" "$exedir/"
echo "live_build: jfg_live.dll and its DLLs in $exedir"
