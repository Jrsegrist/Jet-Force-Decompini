# RT64 for the windowed build (port/live): the pinned commit (the Blast Corps
# port's pin) and this port's patches (port/rt64/patches), applied in order.
# The one place both are listed: port/live/CMakeLists.txt reads it, and so does
# fetch_rt64.cmake when it runs on its own (port/tools/live_build.sh).
#   0001  32-bit Windows (MSVC Win32): the _WIN64 tests that mean "Windows",
#         the x86 SDL2 and DXC libraries
#   0002  the same for plume (src/contrib/plume)
#   0003  RDRAM in the port's own layout (RT64_NATIVE_HOST_LAYOUT), from the
#         Blast Corps port's patch 0003
#   0004  the game's microcode (F3DDKR, Diddy Kong Racing's family) and a way
#         to choose a GBI without hashing the microcode
#   0005  frame groups (fps148): workloads the host marks auxiliary (the game's
#         small textures of its own) are drawn once and left out of the frame
#         interpolation's matching; a larger workload ring (docs/port_fps.md)
set(JFG_RT64_COMMIT 43373749dac9bbc1b653e6a02aed40a9e1783bed)
set(JFG_RT64_PATCH_NAMES
    0001-win32.patch
    0002-plume-win32.patch
    0003-native-host-layout.patch
    0004-f3ddkr.patch
    0005-frame-groups.patch
)
