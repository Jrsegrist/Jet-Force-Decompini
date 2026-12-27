#!/usr/bin/env python3
"""Stage 2a of the port (docs/port.md): the headless clang build with the
platform layer (port/platform/), main's data image from the user's ROM, run
as far into boot as it goes.

A 32-bit build (i686-w64-mingw32, large address aware) for now: N64 data
keeps its N64 layout there (4-byte pointers), so main's data image, which
the game's C reads through its own declarations, needs only its byte order
changed.  The 64-bit build needs the N64-pointer marks in the game's headers
first (Blast Corps went the same way: 32-bit, then x86_64 with __ptr32).

Steps (all output under OUTDIR, default build/port/stage2, outside git):

1. compile every src/*.c, src/modules/*.c and src/ultra/**/*.c as stage 1
   does (its flags, for i686), only the files that changed; the platform
   layer (port/platform/*.c) with the game's headers, host.c as host code.
2. the platform's definitions replace the game's: every object that
   defines a name the platform defines gets that definition renamed to
   port_orig_NAME (llvm-objcopy), so the platform's wins and can still call
   the original.
3. probe link, then stubs for what nothing defines (stage 1's rules, see
   stage1.py: aliases, traps that name themselves, absolute N64 addresses,
   module image blobs), with main's data recognised by address.
4. image tables (image_tab.c), from the matching build (build/jfg.us.elf and
   the module objects): for main's .data/.rodata, the width the original
   code reads each element at (a scan of the MIPS loads and stores: lui/%lo
   pairs in main's text, %lo relocations in the module objects; strings by
   shape; 4 where nothing says otherwise), and every word that points at
   code or data the host build defines (aimed at the host object at run
   time).  Plus the ROM tables a PI DMA swaps (runlink and asset tables).
   Addresses and widths only: no ROM bytes.  `--widths-report` lists the
   symbols whose width is a guess.
5. link: OUTDIR/jfg_stage2.exe (image base 0x40000000, large address aware,
   no ASLR), twice: the second time with the tables made from the user's
   ROM between the two (rl_tab.c: main's module call sites; entry_tab.c:
   each behaviour's view of its level entry, from its init function's C).
6. run (--run): `jfg_stage2.exe ROM` under `timeout`, its output in
   OUTDIR/run.txt, addresses in the output named with addr2line.  The ROM is
   the user's (baserom.us.z64, or --rom PATH); the exe reads it at run time.

Usage (from the repository root, after `make`):
  port/tools/stage2.py [--out OUTDIR] [--jobs N] [--run] [--timeout S] [--rom PATH] [--clean] [-- EXE ARGS]
"""
import argparse
import bisect
import collections
import concurrent.futures
import glob
import os
import re
import struct
import subprocess
import sys
import tempfile

import stage1 as s1
from n64elf import Elf

TARGET = "i686-w64-mingw32"
GCC = "i686-w64-mingw32-gcc"
ADDR2LINE = "i686-w64-mingw32-addr2line"
OBJCOPY = "llvm-objcopy-18"
OBJDUMP = "llvm-objdump-18"
GNU_OBJCOPY = "i686-w64-mingw32-objcopy"   # (llvm-objcopy can't rename COFF sections)
NM = "llvm-nm-18"
ML = "llvm-ml-18"   # the x86_64 build's MASM files (host_x64.masm, guards.asm)
PFX = "_"   # i686 C symbols carry a leading underscore

COMMON = [("--target=" + TARGET if a.startswith("--target=") else a) for a in s1.COMMON]
# Main's module calls are told apart by their host return address (rl_tab.c), so clang must not merge two
# identical trap calls from different C lines into one call instruction (tail merging in the branch folder,
# sinking or hoisting common code in SimplifyCFG): each ROM call site keeps its own host call.
COMMON += ["-mllvm", "-enable-tail-merge=false", "-mllvm", "-simplifycfg-sink-common=false",
           "-mllvm", "-simplifycfg-hoist-common=false"]
PLAT_FLAGS = ["-Iport/platform", "-Wall", "-Wno-unknown-pragmas", "-Wno-pointer-to-int-cast",
              "-Wno-int-to-pointer-cast", "-Wno-unused-function", "-fno-common"]
# Saved states (host.c, docs/runner.md "Save states") copy the writable data of every object but host.c, which the
# link puts between two marker objects (write_state_marks): so no object may leave a variable in COMMON, which the
# linker puts after everything else's .bss.  Tentative definitions become real ones (the game's C has no duplicate
# definitions: the link would say so).
NO_COMMON = ["-fno-common"]
HOST_CFLAGS = ["--target=" + TARGET, "-c", "-O1", "-g", "-Wall", "-Iport/platform"] + s1.FP_FLAGS
# module files: tentative definitions as real ones, so all of a module's C data is in its own .data/.bss
MODULE_FLAGS = ["-fno-common"]
LDFLAGS = ["-Wl,--image-base,0x40000000", "-Wl,--disable-dynamicbase", "-Wl,--large-address-aware",
           "-Wl,--disable-reloc-section"]

# Stage 5 (docs/port.md): --x64 builds the same exe for x86_64 (use_x64).  The game C is compiled from
# port/tools/src64.py's copies (every pointer the C keeps in memory 4 bytes, `__ptr32 __uptr`), through LLVM IR
# with port/tools/llfix64.py's fixes, and the platform with the same headers.
X64 = False
SRC64 = "build/port/src64"


def use_x64():
    global X64, TARGET, GCC, ADDR2LINE, GNU_OBJCOPY, PFX, COMMON, HOST_CFLAGS, LDFLAGS
    X64 = True
    TARGET = "x86_64-w64-mingw32"
    GCC = "x86_64-w64-mingw32-gcc"
    ADDR2LINE = "x86_64-w64-mingw32-addr2line"
    GNU_OBJCOPY = "x86_64-w64-mingw32-objcopy"
    PFX = ""   # (x86_64 C symbols have no leading underscore)
    COMMON = [("--target=" + TARGET if a.startswith("--target=") else a) for a in COMMON if a != "-DPORT_N64PTR_HOST"]
    HOST_CFLAGS = [("--target=" + TARGET if a.startswith("--target=") else a) for a in HOST_CFLAGS]
    # (no high-entropy ASLR: the heap and the DLLs stay where they always are; the image base keeps every address
    # of the exe below 4 GB, as N64 pointers to it need; x86_64 images are large-address-aware anyway)
    LDFLAGS = [a for a in LDFLAGS if a != "-Wl,--large-address-aware"] + ["-Wl,--disable-high-entropy-va"]

# Stage 5's MSVC x64 build (--msvc, docs/port.md): the exe linked by MSVC's link.exe against MSVC's static C
# runtime (libcmt, libucrt, libvcruntime), with the window DLL MSVC builds anyway (live_build.sh ARCH=x64).  The host
# files (host.c, audio_hostio.c, lockstep.c: the C runtime and Windows) are compiled by clang for the MSVC target
# with MSVC's and the Windows SDK's headers; the game C and the platform files that see the game's headers stay on the
# mingw triple through llfix64.py's IR, because the MSVC target lays bit-fields out MSVC's way whatever the flags
# (-mno-ms-bitfields is ignored there) and the game's structs need the N64's layout.  Both are Windows x64 COFF with
# the same calling convention.  link.exe has no linker scripts: abs.ld's names become /ALTERNATENAME and absolute
# symbols (link_msvc).  (GNU ld -r into one object first was tried: its weak externals pointed at the wrong symbols,
# and link.exe called the symbol table corrupt.)
MSVC = None   # use_msvc: {"link", "inc", "lib"}
IMAGE_BASE = 0x40000000
MSVC_LIBS = ["libcmt.lib", "libucrt.lib", "libvcruntime.lib", "kernel32.lib", "user32.lib", "gdi32.lib",
             "winmm.lib", "advapi32.lib", "shell32.lib", "ole32.lib", "oldnames.lib"]


def use_msvc():
    global MSVC, HOST_CFLAGS
    vc = sorted(glob.glob("/mnt/c/Program Files/Microsoft Visual Studio/*/*/VC/Tools/MSVC/*/bin/Hostx64/x64/link.exe"))
    inc = sorted(glob.glob("/mnt/c/Program Files (x86)/Windows Kits/10/Include/10.*/ucrt"))
    if not vc or not inc:
        sys.exit("stage2: --msvc needs Visual Studio's C++ tools (link.exe) and the Windows 10/11 SDK")
    root = vc[-1][:-len("/bin/Hostx64/x64/link.exe")]
    sdk = inc[-1][:-len("/ucrt")]
    lib = sdk.replace("/Include/", "/Lib/")
    MSVC = {"link": vc[-1], "inc": [root + "/include", sdk + "/ucrt", sdk + "/um", sdk + "/shared"],
            "lib": [root + "/lib/x64", lib + "/ucrt/x64", lib + "/um/x64"]}
    HOST_CFLAGS = ["--target=x86_64-pc-windows-msvc", "-c", "-O1", "-g", "-Wall", "-Iport/platform",
                   "-D_CRT_SECURE_NO_WARNINGS", "-Wno-unknown-pragmas"] + s1.FP_FLAGS
    for d in MSVC["inc"]:
        HOST_CFLAGS += ["-isystem", d]   # (clang's gcc-style driver: clang-cl's -imsvc)


def winpath(p):
    return subprocess.run(["wslpath", "-w", os.path.abspath(p)], capture_output=True, text=True).stdout.strip()


def is_host_file(p):
    """the files compiled as host code (the C runtime and Windows headers), not with the game's headers"""
    return p.endswith(("/host.c", "/audio_hostio.c", "/lockstep.c"))


# definitions the platform replaces that their own file also calls: made weak in that file (a forced
# `#pragma weak`), so every call, the file's own included, reaches the platform's (the others are renamed)
WEAK = {"src/51AD0.c": ["runlink_module_install", "runlink_module_run", "runlink_module_release",
                        "runlink_module_unload", "runlink_module_load_from_slot", "runlink_load_target_module"]}

MAIN_VRAM, MAIN_ROM = 0x80000400, 0x1000
RDRAM = (0x80000000, 0x80800000)

# ROM tables the game reads by type straight after a PI DMA (ROM-layout
# symbols from the matching build; widths per record field)
PI_TABLES = [
    ("runlink_modtab_ROM_START", "runlink_modtab_ROM_END", "444442244", "module table (ModuleEntry, 51AD0.c)"),
    ("runlink_symtab_ROM_START", "runlink_symtab_ROM_END", "4", "runlink symbol table"),
    ("runlink_main_imports_ROM_START", "runlink_main_imports_ROM_END", "4", "main's import table"),
    ("runlink_nameoffs_ROM_START", "runlink_nameoffs_ROM_END", "4", "name offsets"),
    ("__ASSETS_LUT_START", "__ASSETS_LUT_END", "4", "asset lookup table"),
]

# Level entry views beyond the behaviour's init function (entry_layouts): (behaviour, struct in the init
# function's file).  m135's aim points (71) are read as M135AimEntry by the room camera and the screen camera
# (its screen region s16 x, y and size), though their init function takes only the common start.
ENTRY_VIEWS = [
    (71, "M135AimEntry"),
    # m135's room camera (70): its init takes the common start, its control reads the distances, heights and
    # fog (s16 near and far) as M135CamEntry; left in ROM order, the fog came out wrong and the room black
    (70, "M135CamEntry"),
    # m080's flyers (22): the init reads the texture and scale bytes, the control the home range (u16 at 0xA)
    (22, "M080Entry"),
]

# Level entry views read by main's object loop functions (run_object_loop_func) from a struct in another file:
# (behaviour, struct, the file that declares it).  They add to the init function's view, or stand alone when the
# behaviour has no init case.
ENTRY_LOOP_VIEWS = [
    # the fog changer (9, 12D50.c obj_loop_fogchanger): its init (m136) reads only the distance byte at 0xA; the
    # loop reads s16 near, far and switch time at 0xE-0x13.  Left in ROM order they were -13821, -4093 and 30720
    # in place of 970, 1008 and 120, and the fog thickened over minutes until it hid Juno
    (9, "LevelObjectEntry_FogChanger", "src/12D50.c"),
    # the trigger zone (52, 25A70.c obj_loop_zone_trigger; no init case): u16 radii at 0xA and 0xC, s16 at 0x12
    # (its sound to start with the animation path) and 0x14 (a sound)
    (52, "LevelObjectEntry_ZoneTrigger", "src/25A70.c"),
    # the weather area (11, m134): its init reads only the s16 at 0xA; its control (func_m134_00020) reads the
    # entry again as M134Weather: s16 at 0xC, 0xE, 0x10 and 0x14, bytes at 0x12 and 0x13
    (11, "M134Weather", "src/modules/m134.c"),
    # the corona (65): its init case calls corona_from_level_entry(obj) (217C0.c), whose one parameter gives no
    # init view; it reads bytes at 0xA-0xD, 0x10 and 0x13 and the u16 at 0xE (the light's size: level 237's
    # corona has 848, read in ROM order as 20483)
    (65, "CoronaEntry", "src/217C0.c"),
    # the marker point (97, no init case): the player set-up reads the s16 angle at 0xA (53C0.c SetupPointEntry),
    # the boss modules m050-m052 the u16 radius at 0xC (their arena entry), and m068 both as M068MarkSetup
    (97, "M068MarkSetup", "src/modules/m068.c"),
]

# ROM ranges outside the build's symbols that the game reads as words after a PI DMA: the boot-code words the
# copy-protection modules compare (m071 reads 0xF80 and m098 0xDC0 with func_8004D640, then compares the first
# two words).  Left in ROM order, m071's check failed, and m024 then swapped every level texture for the texture
# with the same index in the global table (the stretched, wrong level textures of stage 3c).
PI_ROM_WORDS = [
    (0xDC0, 0xDD0, "4", "boot code words (m098's check)"),
    (0xF80, 0xF90, "4", "boot code words (m071's check)"),
]

# main data the scan sees read only through pointers, whose element width the code that reads it gives
WIDTH_OVERRIDES = {
    "D_800A2EC4": 2,   # the bone poser's default command list, u16 pairs (func_80073E80, port/game/handwritten.c)
    "gFontConversionTable": 1,   # each character's font code from ' ', u8 (707F0.c fontConvertString reads it through a local)
    "D_800A0838": 2,   # the texture offsets of a model with no animated textures, s16 (53C0.c), read by the RSP
    # (a string: the widths of one record's fields, repeated over the symbol)
    "D_800A0BEC": "444 1111",   # muzzle flash pieces (53C0.c MuzzlePart, read through `part` in func_8000C0B8)
    "D_800A0C0C": "444 1111",
    "D_800A0C1C": "444 1111",
    # vertices and triangles only the RSP reads (F3DDKR's Vertex {s16 x, y, z; u8 rgba} and Triangle {u8 flags,
    # v0-v2; s16 uv[3][2]}, in host order for the windowed build): the muzzle flash pieces' (the MuzzlePart
    # records above point at them) and 53C0.c's beam and quad
    "D_800A09A8": "1111 222222",
    "D_800A09C8": "222 1111",
    "D_800A09F0": "1111 222222",
    "D_800A0A3C": "222 1111",
    "D_800A0A70": "1111 222222",
    "D_800A0AB0": "222 1111",
    "D_800A0AF0": "1111 222222",
    "D_800A0B30": "222 1111",
    "D_800A0B78": "1111 222222",
    # menu items' defaults (59060.c MenuItem, 0x20 bytes, copied field by field by menu_item_reset): indexed at
    # widths 1, 2 and 4, which the scan can only treat as words
    "D_800A51DC": "2222 44444 1111",
    # each character's effect meshes (2BAA0.c PlayerMeshSet, 0x10 bytes): indexed at widths 1 and 2
    "D_800A18FC": "11 2222222",
    # each character's start level (45750.c D_800A3314[4], s16, read in a loop through a moving pointer, so the scan
    # saw only the first element as a halfword; the second character of a new game started in level 0x6D01)
    "D_800A3314": "2",
    # weapon info (2BAA0.c gWeaponInfo, 0x30 bytes, read through `info`: bytes 0-7, s16 spreads at 8 and 0xA, floats
    # 0xC-0x20 (m015 M015WeaponInfo), s16 0x24 and 0x28 (45750.c char_record_reset), the unread rest as s16); as
    # bytes, a new character's ammo came out byte-swapped and the HUD's 3-digit counter wrote past RDRAM. 16
    # records, 0x800A1490-0x800A1790; the build names bytes inside it (D_800A1492, D_800A1496 and D_800A1553,
    # 2BAA0.c), so each name takes the pattern from its place in a record (2, 6 and 3 bytes in). (The table's own
    # name is only a linker PROVIDE, not in the ELF's symbols: a key may also be an address, "0x800A1490".)
    "0x800A1490": "11111111 22 444444 222222",
    "D_800A1492": "111111 22 444444 222222 11",
    "D_800A1496": "11 22 444444 222222 111111",
    "D_800A1553": "11111 22 444444 222222 111",
    # each weapon's hit sounds, one per surface kind (u16 x3, 6-byte records: 2BAA0.c weapon_fire_standard hands
    # D_800A1850[weapon] to the shot, m109 plays hitSounds[surface] when it hits). Read only through that pointer,
    # so it was loaded as words: each pair of IDs came out swapped (weapon 0's surface 2 sound read 0x14 for
    # 0x9F). Its neighbour D_800A1790 (the hit particles, s32 x3) is words.
    "D_800A1850": "2",
    # the characters' voice sound sets (2BAA0.c SoundSet, 8 bytes: u8 count, flags, 2 bytes, a pointer to s16 sound
    # IDs; player_voice_play picks one that differs from the last). The table is split at a byte name (D_800A26C5,
    # one byte in: the pattern starts there). Their ID lists are s16. As words, a set's count came out 0 and the
    # pick looped for ever on Juno's first jump after landing (the watchdog).
    "D_800A26C4": "1111 4",
    "D_800A26C5": "111 4 1",
    "D_800A25CC": "2",
    "D_800A25EC": "2",
    "D_800A2618": "2",
    "D_800A263C": "2",
    "D_800A265C": "2",
    "D_800A2664": "2",
    "D_800A266C": "2",
    "D_800A2674": "2",
    "D_800A267C": "2",
    "D_800A2684": "2",
    "D_800A268C": "2",
    "D_800A2694": "2",
    "D_800A269C": "2",
    "D_800A26B0": "2",
    "D_800A26BC": "2",
    # the textured particles' shapes and triangles (m026 particle_list_new gives them to the triangle and rectangle
    # lists; 5DA60.c func_8005D93C reads the shape as s16 (x, y) pairs and points the RSP at the triangles, three
    # tables per list: for 64- and 32-wide and other textures). Read only through those pointers, so they were
    # loaded as words: a rectangle's first triangle named vertex 0x40 (found by the DLL's unloaded-vertex check).
    "D_800A5F9C": "2",
    "D_800A5FA8": "1111 222222",
    "D_800A6128": "2",
    "D_800A6138": "1111 222222",
    # the screen transitions (69050.c FadeTransition: u8 type, red, green, blue; u16 duration, endTimer), handed to
    # transition_begin by address, so they were loaded as words: the type read the blue byte and duration and
    # endTimer swapped. A run copy read the level start's (45750.c D_800A32EC, ROM type 0x83, 20 frames) as type 0,
    # duration 0, endTimer 20: no transition ran, and check_fadeout_transition stayed true after every level load
    # (the end timer never counted down), so level_goto never started its fade (D_800A32FC/D_800A3304) and waited
    # 10 retraces instead of 30. D_800A3304 holds two (the second, at 0x800A330C, a 15-frame fade); 5B700.c's
    # thunder flash (gThunderTransition) is one, then words.
    "D_800A32EC": "1111 22",
    "D_800A32F4": "1111 22",
    "D_800A32FC": "1111 22",
    "D_800A3304": "1111 22",
    "gThunderTransition": "1111 22 444444",
    # the shape transitions' tables (transition_init_shape: s16 (x, y) coordinates, u8 vertex positions, alphas and
    # triangle indices; types 1-5), read only through those pointers
    "D_800A6810": "2",
    "D_800A6848": "2",
    "D_800A68BC": "2",
    "D_800A6880": "1",
    "D_800A688C": "1",
    "D_800A6898": "1",
    "D_800A68B0": "1",
    "D_800A68EC": "1",
    "D_800A68F8": "1",
    "D_800A6904": "1",
    "D_800A6918": "1",
    # func_8006E188's marker shapes for line types 4-7: s8 (dx, dy) pairs, read only through `pat` (lb 0 and lb 1)
    "D_800A6968": "1",
    "D_800A698C": "1",
    "D_800A69AC": "1",
    "D_800A69CC": "1",
    # the saved settings' defaults (59060.c D_800FF318, copied as 32 words when nothing is saved; its names there):
    # 25 record words, the characters' word, the u16 team modes and two u8 mode masks, four bytes (flags, 0x6D,
    # gLanguage, gOptionScreenOffset), two u16 volumes, then bytes (sound mode, four player toggles, unlock bits). As
    # words the screen offset came out -112 for 0, the sound mode 1 for 0, players 3 and 4's toggles 0 for 1, and the
    # game modes to pick from (0x6B, m062) none for 2.
    "D_800A34AC": "4444444444444444444444444 4 2 11 1111 22 111111111111",
}

# module data still in assembly whose widths the %lo scan gets wrong (module_blobs; record patterns as above, by
# rl_ name). m004's 0x1660 block is a display list (14 words: the shadow texture's load, which the texture's
# header points at), two MtxF (the shadow camera's projection and view, 32 floats) and the shadow viewport (Vp,
# 8 s16, read by the RSP), then the copy count (s8) and its padding; the scan saw only that byte (lb
# %lo(rl_m004_01660 + 0xC8) in the assembly), so the whole block was left as bytes: the floats and commands
# byte-reversed, the shadow textures never drawn (all zero) and the main frame's texture load running garbage.
#
# m014 (the HUD): its data is read through pointers made from a few names (rl_m014_03E70 + offset in the C), so the
# scan saw no width and the whole block was loaded as words. The RSP-only vertices (s16 x, y, z, u8 r, g, b, a) and
# triangles (u8 flags and three indices, s16 texture coordinates) came out byte-reversed: the message panel's first
# triangle named vertex 0x40, never loaded, and drew a spike across the screen when the panel slid in (the first
# hut). Also the scope's line lists (M014Line, s16), the sight's s8 points and box corners, the ammo bar's boxes
# (M014Box: four s16 and a colour) and the two image lists (s16, ending at -1: read as words, the first list ended
# one image early).
#
# The same in the other modules whose C points the RSP at their still-assembly data (round 92; each layout from the C,
# checked against the module's data.s), with the tables next to them that the C reads at other widths:
# - m008 (drops and their marks): 6 triangles (a drop's streak, two pairs; a mark's two).
# - m018 (the front end and the pause screens): the s16 asset lists given to menu_assetgroup_*, each weapon's u16 bit,
#   the items' u8 texture ids, the arrows' s8 frames and ids, the prompt's s16 opacity, the s8 part list; the page
#   arrow's 6 vertices and its triangle sit inside the region of the asset list at 06930 (with the s16 item table at
#   06938, the s32 model ids at 069D0 and the s16 item lists at 069E8). As words, an asset list's halfwords came out
#   swapped (the -1 end in the wrong place), the weapon bits paired wrongly, and the arrow's triangle named vertex
#   0x40.
# - m061 (the deathmatch HUD): one region from rl_m061_02FA0 (the C reaches it by offsets): the dial's triangles and
#   vertices, the message bar's, the radar's, the sweep's s16 angle and s32, a display list, the s16 asset and image
#   lists (0x510-0x588: no reader found, left as words).
# - m067 (an enemy pair: jump points, rocks, a bolt): the hit spheres' u8 pairs, the four death event lists (M067Event), the bolt's 4
#   triangles and 5 vertices (the 6th loaded vertex runs into .rodata, which is words).
# - m068: the trail's 2 triangles (given to func_8000A300), the strips' widths, the core's 7 vertices (8 loaded; the
#   last runs into the triangles) and 6 triangles, its two colours.
# - m069 (a multiplayer game): the crosshair's s8 lines and points, its 4 triangles; the .rodata after them (strings,
#   then floats) shares the region.
_M014_V = "2221111"      # Vertex
_M014_T = "1111222222"   # Triangle
_M014_LINE = "22222"     # M014Line
_M014_BOX = "22224"      # M014Box
_M067_EVENT = "4111111244" + "22"   # M067Event (0x18 bytes)
MODULE_WIDTH_OVERRIDES = {
    "rl_m004_01660": "4" * 14 + "4" * 32 + "2" * 8 + "1" * 8,
    # +0: a display list (2 commands); +0x10: 20 vertices; +0xD8: 23 triangles (the weapon wheel's); +0x248: 8
    # vertices; +0x298: 6 triangles (the side panels'); +0x2F8: 4 vertices; +0x320: 2 triangles; +0x340: 24 vertices;
    # +0x430: 26 triangles (the panel round the wheel)
    "rl_m014_03E70": ("4444" + _M014_V * 20 + _M014_T * 23 + _M014_V * 8 + _M014_T * 6 + _M014_V * 4 + _M014_T * 2 +
                      _M014_V * 24 + _M014_T * 26),
    "rl_m014_04440": "2",
    "rl_m014_04460": "2",
    "rl_m014_0447C": _M014_BOX * 7 + "44",
    "rl_m014_044D8": _M014_T,
    "rl_m014_044E8": _M014_V * 3 + "2",
    "rl_m014_04508": _M014_V * 3 + "2",
    # the blink timer, then the scope's lines (26, 2, 5 at +0x6BC/+0x7C0/+0x7D4 from rl_m014_03E70, 22 at +0x808,
    # each list padded to a word) and the sight's 4 triangles (+0x8E8)
    "rl_m014_04528": "4" + _M014_LINE * 33 + "2" + _M014_LINE * 22 + "22" + _M014_T * 4,
    "rl_m014_04798": "1",   # the sight centre's s8 x, y pairs (+0x928) and the lock box's s8 corners (+0x940)
    "rl_m014_04814": _M014_BOX,
    "rl_m008_01660": _M014_T * 6,
    "rl_m018_06684": "2",
    "rl_m018_0668C": "2",
    "rl_m018_06694": "2",
    "rl_m018_066A0": "2",
    "rl_m018_066F8": "2",
    "rl_m018_06718": "2",
    "rl_m018_06724": "2",
    "rl_m018_0676C": "1",
    "rl_m018_067BC": "1",
    "rl_m018_067C0": "1",
    "rl_m018_067C4": "2",
    "rl_m018_067E0": "2",
    "rl_m018_067E8": "2",
    "rl_m018_06808": "1",
    "rl_m018_06810": "2",
    "rl_m018_0681C": "2",
    "rl_m018_0692C": "2",
    # 06930 list, 06938 item table (s16, to -1), 069D0 s32 x6, 069E8 s16 x4, 069F0 6 vertices, pad, 06A30 a triangle
    "rl_m018_06930": "2" * 0x50 + "4" * 6 + "2" * 4 + _M014_V * 6 + "22" + _M014_T,
    # +0: 18 triangles; +0x120: 20 vertices; +0x1E8: 2 triangles (the message bar); +0x208: 4 vertices; +0x230: 2
    # triangles; +0x250: 16 (sTriangles); +0x350: 8; +0x3D0: 9 vertices (10 loaded); +0x430: 2 triangles; +0x450: 4
    # vertices; +0x478: the sweep's s16 angle; +0x47C: s32; +0x480: a display list (3 x 2 words); +0x4B0: sAssets;
    # +0x500: sImages; +0x510: unknown (words)
    "rl_m061_02FA0": (_M014_T * 18 + _M014_V * 20 + _M014_T * 2 + _M014_V * 4 + _M014_T * 2 + _M014_T * 16 +
                      _M014_T * 8 + _M014_V * 9 + "222" + _M014_T * 2 + _M014_V * 4 + "22" + "4" + "4" * 12 +
                      "2" * 40 + "2" * 8 + "4" * 30),
    "rl_m067_044F0": "1",
    "rl_m067_04700": _M067_EVENT,
    "rl_m067_047C0": _M067_EVENT,
    "rl_m067_048C8": _M067_EVENT,
    "rl_m067_049A0": _M067_EVENT,
    "rl_m067_04C88": _M014_T * 4,
    "rl_m067_04CC8": _M014_V * 5 + "222" + "4" * 96,
    "rl_m068_12630": _M014_T * 2 + "4" * 9 + _M014_V * 7 + "222" + _M014_T * 6 + "4" * 4,
    "rl_m069_01F08": "1",
    "rl_m069_01F50": "1",
    "rl_m069_01F68": _M014_T * 4 + "44" + "1" * 0x38 + "4" * 6,
}

# Module data still in assembly whose layout the scan can't see, by image offset range: module -> [(start, end,
# record widths, record size)], applied last; the widths must add up to the record size.  The scan takes a width from loads against a name, but the module's own assembly
# reaches its data as the section start plus an offset, and C reaches tables through pointers, so a range can get
# its section start's width.  m003 (the troops; its first troop is in the village north of the first hut):
#   17A10  the animations' part rows (M003PartRow: f32 x4, then two u8[4]; 39 of them) - were words
#   17DB8  the animation entries (M003Anim: s16, u8, u8, then a u32 of bit-fields; m003.c declares those fields
#          at IDO's bits for a host build) - were bytes
#   19430  a u8 countdown (the members see nothing while it runs), 19448 u8[4] - were words
#   19460  the per-body sounds (M003SlotSound: u16, u16, u8, u8, u16) - were halfwords
#   197F0  kind 0x67's joints' body parts (u8[8]) - were halfwords
# m087 (breakable objects: the crates): the settings entries (M087Entry, 0x20 bytes: u8 x4, s16 object ID, s8, u8,
#   s32, s16, u16, f32 x3, s16 points, s16 minimum damage), reached only by address, so they were words: the
#   default entry's points (0x400) and minimum damage (1) came out swapped, and every shot under 1024 did nothing.
#   1224-1384 and 1390-14B0 (the Vec3f at 1384 stays words).
# m022, m032, m068, m126: the transition each hands to transition_begin (FadeTransition, as main's above). m126's
#   (a white flash, ROM 40 FF FF FF, 1 frame, end 5) was words: a run copy read type 0xFF, duration 5, end 1. m032's
#   was halfwords (type and red swapped).
# m047: the effect's rotation per kind of object (s16 [6][4]: y, x, z, pad; func_m047_01BAC picks a row by object
#   ID), reached only by address, so it was words: y and x came out swapped and z read the pad (a run copy read
#   1792 -5376 0 for the ROM's -5376 1792 12288).
# m135: the selectors' model and frame per selection (M135Frame, 8 bytes: func_m135_021F8 reads the u8 model at 2
#   and the u8 frame at 3 of record sel->unk14; nothing reads the other bytes). Reached only by address, so it was
#   words: the model read byte 1 and the frame byte 0 of each record. 0x29D0-0x2A68 is 19 records, up to the s16
#   table at 0x2A68. Bytes 0-3 as bytes; 4-7 hold 0 or one set bit (1 to 0x40000), a mask, so a word.
# m006: the time formats func_m006_015EC/017AC hand to sprintf (13 strings of 4 bytes at 0x1AC0, its .rodata, still
#   assembly), reached only by address, so they were words: each string came out reversed, its NUL first, and every
#   time printed empty. The f32 at 0x1AF4 stays a word. (The two f64 after it are read only at 50 Hz; the module
#   loader has no 8-byte width, so they stay words.)
# m101 (the breakable pane, first met in level 129): the 40 shards' corners (u8 [40][6] at 0x1040) and the pane's 4
#   vertices (Vertex, 10 bytes, at 0x1134, read by the RSP), reached only by address, so they were words: the quad's
#   corners read (-256, 256, -1) (-1, 0, 256) ... for the ROM's (256, -256, 0) (256, 256, 0) ..., and each shard
#   took another shard's corners. (The module's number, a word, is between them.)
# The modules no scenario had run by round 120, read against their C (whose matched functions read what the ROM reads)
# and their data.s. All of these were words unless said otherwise:
# m007 (the hint pages and talk texts): the boxes behind the text (s8, hint_boxes_fill) and the two texts of pages
#   without one (bytes).
# m009 (the map screen): the marker's 2 triangles; its s8 corners and the discs' u8 shades; the s16 image lists, dots
#   and rectangles; the icons (M009Icon, 0x30 bytes: the f32 at 0x1C), the places (M009Place, 0xC: the f32 at 4), the
#   s16 levels per world and the paths (M009Link, 0x14); the s16 at 4918.
# m018 (the front end): the box's display list (words, loaded as halfwords), the character screen's items (M018Pair: an
#   s32 text, two bytes, an s16; loaded as bytes) and the f32 at 67B8 (bytes too).
# m022 (the training tasks): the ranks' and items' texts (s16), the tasks' goals (M022Goals, 0x40 bytes), the
#   transition after the one it starts (no reader found) and the marker's level entry (s16 x5).
# m028 (a beam): the rings' f32 widths were loaded as halfwords (the s16 pair after them has the same name in the C),
#   and that pair, one value per kind, as words.
# m031 (a race): the pick-ups per race, the s16 text positions, the u8 colours, the s16 sounds, the speed gauge's boxes
#   (59060.c MenuBox: s16 x4 and a colour) and the last picture's offset (the others' two halves are equal).
# m068 (a boss): its two trails' s16 parameters after their pointers, the u8 ground kinds (halfwords), and the core's 7
#   vertices and 6 triangles: rl_m068_12630's pattern covered them until the C named 12650, 12674 and 126C0.
# m069 (a multiplayer game): the shot's hit sounds (u16 x3 per weapon kind, as main's D_800A1850) and the s16 text
#   positions. (The s32 hit particles before the sounds are words.)
# m080: 8 triangles and 6 corners (s16 x3).
# m143: the picture copied in once and the parts' s8 points (bytes).
# Left as they are, as nothing reads them: m142's part names and m004's file names for debug_trace_add (text, words).
# Round 132, the modules first run in round 131 (by goto):
# m060 (the replacement lists for map entries of object 0x12E, single player: 59060.c spawn_level_replacement): the
#   lists (s16 [4] per entry: object ID and two values) at 0x10-0x910, reached only through the table pointer
#   func_m060_00000 returns, so they were words: each entry's ID and first value came out swapped, so no ID matched
#   a case and levels 110, 144, 145, 200, 221, 270, 355 and 356 spawned no replacement at all (run: m104, m107 and
#   m132 install there now). The table at 0x910 (s32
#   level, three list pointers) stays words. m053's .data (0x33E0-0x3820) is read by nothing (no code names it).
# Round 132, the modules first run in round 132 (goto with a character or a menu mode):
# m061 (the deathmatch results): its four rank pictures at 0x3528 are 4E610.c TexturedRect pairs (texture, frame,
#   s16 x and y, then the end of the list) that func_8004F02C reads; as words x and y swap, which shows nothing
#   only because both are -8. Its 0x34B0-0x3528 is read by no C. m009's widths were set before it ran; m017, m037
#   (NON_MATCHING data in C), m040, m051, m052, m059 and m062 have no data in assembly.
MODULE_REGION_WIDTHS = {
    "m003": [(0x17A10, 0x17DB8, "4444 1111 1111", 0x18), (0x17DB8, 0x19278, "2114", 8), (0x19430, 0x19434, "1", 1),
             (0x19448, 0x1944C, "1", 1), (0x19460, 0x19610, "22112", 8), (0x197F0, 0x197F8, "1", 1)],
    "m087": [(0x1224, 0x1384, "1111 2 1 1 4 2 2 4 4 4 2 2", 0x20), (0x1390, 0x14B0, "1111 2 1 1 4 2 2 4 4 4 2 2", 0x20)],
    "m022": [(0x3214, 0x3240, "2", 2), (0x3240, 0x33C0, "2 11" + "112" * 6 + "2112" * 5 + "222", 0x40),
             (0x33FC, 0x340C, "1111 22", 8), (0x3444, 0x3450, "2", 2)],
    "m032": [(0x31C4, 0x31CC, "1111 22", 8)],
    "m068": [(0x124CC, 0x124EC, "44 2222", 0x10), (0x12500, 0x12508, "1111 22", 8), (0x125D0, 0x125D4, "1", 1),
             (0x12674, 0x126C0, _M014_V * 7 + "222", 0x4C), (0x126C0, 0x12720, _M014_T, 0x10)],
    "m126": [(0x1254, 0x125C, "1111 22", 8)],
    "m047": [(0x25A0, 0x25D0, "2", 2)],
    "m135": [(0x29D0, 0x2A68, "1111 4", 8)],
    "m006": [(0x1AC0, 0x1AF4, "1", 1)],
    "m101": [(0x1040, 0x1130, "1", 1), (0x1134, 0x115C, _M014_V, 10)],
    "m007": [(0x2960, 0x2A20, "1", 1)],
    "m009": [(0x43A0, 0x43C0, _M014_T, 0x10), (0x43C0, 0x43F8, "1", 1), (0x43F8, 0x448C, "2", 2),
             (0x448C, 0x469C, "22 11 22 11 2222 1111 1111 4 22222222", 0x30), (0x469C, 0x475C, "1111 4 22", 0xC),
             (0x475C, 0x47DC, "2", 2), (0x47DC, 0x4908, "1111 22222222", 0x14), (0x4918, 0x491C, "2", 2)],
    "m018": [(0x6670, 0x6680, "4", 4), (0x6774, 0x67B4, "4 11 2", 8), (0x67B8, 0x67BC, "4", 4)],
    "m028": [(0x1BB0, 0x1BD8, "4", 4), (0x1BD8, 0x1BDC, "2", 2)],
    "m031": [(0x3D8C, 0x3DFC, "2", 2), (0x3E18, 0x3E28, "1", 1), (0x3E28, 0x3EC8, "2", 2), (0x3ED8, 0x3F48, "2", 2),
             (0x3F50, 0x3F70, "2", 2), (0x404C, 0x4050, "2", 2), (0x40FC, 0x4108, "2", 2),
             (0x4158, 0x4338, _M014_BOX, 0xC)],
    "m069": [(0x1C60, 0x1CC0, "2", 2), (0x1D58, 0x1DD0, "2", 2)],
    "m080": [(0x1490, 0x1510, _M014_T, 0x10), (0x1510, 0x1534, "2", 2)],
    "m143": [(0x2BC0, 0x2F64, "1", 1)],
    "m060": [(0x10, 0x910, "2", 2)],
    "m061": [(0x3528, 0x3588, "4422 4422", 0x18)],
}

# module data still in assembly read as a table of C records with pointers to other records (module_data_view):
# rl_ name -> (the C file, the record struct). m032's speakers (M032Lines: s16 object ID and yaw, then pointers to
# the poses, lines and reactions; floats; u16/s16) were read as halfwords throughout, so every pointer came out
# half-swapped and its relocation pointed nowhere (a NULL pose: the first level's speaker init faulted).
MODULE_DATA_VIEWS = {
    "rl_m032_02F24": ("src/modules/m032.c", "M032Lines"),
}

LOAD_STORE = {0x20: (1, "l"), 0x24: (1, "l"), 0x28: (1, "s"), 0x21: (2, "l"), 0x25: (2, "l"), 0x29: (2, "s"),
              0x23: (4, "l"), 0x2B: (4, "s"), 0x31: (4, "f"), 0x39: (4, "s"), 0x37: (8, "l"), 0x3F: (8, "s"),
              0x35: (8, "f"), 0x3D: (8, "s"), 0x22: (4, "l"), 0x26: (4, "l"), 0x2A: (4, "s"), 0x2E: (4, "s")}
CALLER_SAVED = [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 31]


# ---- compile ---------------------------------------------------------------------------------------

def depfile_inputs(d):
    """the files a make-style depfile (clang -MD) lists as the object's inputs, or None if it can't be read"""
    try:
        with open(d) as f:
            text = f.read()
    except OSError:
        return None
    text = text.replace("\\\n", " ")
    if ":" not in text:
        return None
    # "OBJ: IN IN ..." (the objects' paths are relative, with no colon; spaces in a name come escaped)
    body = text.split(":", 1)[1]
    names, cur, i = [], "", 0
    while i < len(body):
        c = body[i]
        if c == "\\" and i + 1 < len(body) and body[i + 1] in " #":
            cur += body[i + 1]
            i += 2
            continue
        if c.isspace():
            if cur:
                names.append(cur)
            cur = ""
        else:
            cur += c
        i += 1
    if cur:
        names.append(cur)
    return names


def stale_input(o, d, path, deps):
    """why the object must be compiled again (an input newer than it, or missing), or None if it is up to date.
    The inputs are the source, `deps`, and every header the last compile read (its depfile)."""
    if not os.path.exists(o):
        return "no object"
    inputs = depfile_inputs(d)
    if inputs is None:
        return "no dependency list"
    t = os.path.getmtime(o)
    for x in (path,) + tuple(deps) + tuple(inputs):
        try:
            if os.path.getmtime(x) > t:
                return "%s changed" % x
        except OSError:
            return "%s is gone" % x
    return None


def compile_cached(out, path, flags, force, deps=(), src=None, ir=False):
    """compile one file unless its object is newer than the source, `deps` and every header the source included
    (clang -MD writes that list next to the object at each compile).  The fourth value is the compiler's errors
    on a failure, or why the file was compiled again.  src: the file to compile, when not path itself (the 64-bit
    build's marked copy); ir: through LLVM IR and llfix64.py (the 64-bit build)."""
    o = s1.objname(out, path)
    d = o[:-2] + ".d"
    src = src or path
    why = "forced" if force else stale_input(o, d, src, deps)
    if why is None:
        return path, o, "cached", ""
    if ir:
        import llfix64
        ll = o[:-2] + ".ll"
        # the front end's IR, before any optimisation (-disable-llvm-passes): each int -> pointer conversion is still
        # its own sext + inttoptr there (the optimiser folds them into the arithmetic around them)
        p = subprocess.run(flags + ["-S", "-emit-llvm", "-Xclang", "-disable-llvm-passes", "-MD", "-MF", d, "-MT", o,
                                    src, "-o", ll], capture_output=True, text=True, timeout=600)
        if p.returncode == 0:
            with open(ll) as f:
                text = f.read()
            new, _ = llfix64.fix(text)
            with open(ll, "w") as f:
                f.write(new)
            # the object from the fixed IR: optimised (-O1, as the 32-bit build) and generated, with the same
            # code-generation options (-mllvm ...)
            cg = [x for i, x in enumerate(flags) if x == "-mllvm" or (i and flags[i - 1] == "-mllvm")]
            p = subprocess.run([s1.CLANG, "--target=" + TARGET, "-c", "-O1", "-g", "-w"] + cg + [ll, "-o", o],
                               capture_output=True, text=True, timeout=600)
            if p.returncode == 0:
                os.remove(ll)
                return path, o, "ok", "(compiled: %s)\n" % why
        if os.path.exists(d):
            os.remove(d)
        return path, None, "fail", p.stderr
    p = subprocess.run(flags + ["-MD", "-MF", d, src, "-o", o], capture_output=True, text=True, timeout=600)
    if p.returncode == 0:
        return path, o, "ok", "(compiled: %s)\n" % why
    if os.path.exists(d):
        os.remove(d)
    return path, None, "fail", p.stderr


RL_EXTERN = re.compile(r"^extern\b[^;]*?\brl_(m\d{3})_([0-9A-F]{5})\s*\(([^;]*)\)\s*;", re.M)
# a parameter the default promotions change (no prototype can agree with it)
PROMOTED = re.compile(r"\b(u8|s8|u16|s16|f32|char|short|float)\b(?!\s*\*)")


def static_rl_aliases(path):
    """module C that calls one of its own static functions by the assembly's local name (m061 rl_m061_019E0, m067
    rl_m067_0025C): the rl_ name made an alias of the static C function, in a header forced into that file (a
    static has no symbol the link could alias, and one called only by the rl_ name isn't even emitted). The
    declaration has no prototype, so the file's own prototyped extern agrees with it; a name with a parameter the
    promotions change is left out with a message (none so far: m017 and m068 `#define` theirs)."""
    text = open(path, encoding="utf-8", errors="replace").read()
    out = []
    for mod, off, params in sorted(set(RL_EXTERN.findall(text))):
        rl, fn = "rl_%s_%s" % (mod, off), "func_%s_%s" % (mod, off)
        if len(re.findall(r"\b%s\b" % rl, text)) < 2 or re.search(r"^#define\s+%s\b" % rl, text, re.M):
            continue   # declared, never called; or the file already maps it to the C function
        if not re.search(r"^static\b[^;{=]*\b%s\s*\([^;]*?\)\s*\{" % fn, text, re.M):
            continue
        if PROMOTED.search(params):
            print("  static alias left out (a promoted parameter): %s %s" % (path, rl))
            continue
        out.append("void %s() __attribute__((alias(\"%s\")));\n" % (rl, fn))
    return out


MOD_FN = re.compile(r"func_m(\d{3})_[0-9A-F]{5}$")


def nm_undefined(obj):
    """names (without the i686 underscore) an object uses but doesn't define"""
    out = subprocess.run([NM, "--undefined-only", obj], capture_output=True, text=True).stdout
    return set(p[-1][len(PFX):] for p in (line.split() for line in out.splitlines()) if p and p[-1].startswith(PFX))


def module_guards(out, objs, objs2, mod_num, defined, jobs):
    """calls between modules: in the ROM a module's import of another module's function goes through the trap, which
    installs that module first (m032 starting a hint in m007 is what loads m007; main then runs m007's frame work
    only while it is loaded). Each module object's references to another module's C function are renamed to
    port_guard_<name> (GNU-style objcopy --redefine-sym on a copy), and guards.c defines each guard: install the
    module (runlink.c port_rl_guard, the trap's checks), then jump to the function with the caller's arguments
    still on the stack (i686 cdecl), or return 0 when the install fails, as the trap does."""
    with concurrent.futures.ThreadPoolExecutor(jobs) as ex:
        undef = list(ex.map(lambda o: nm_undefined(o) if o in mod_num else set(), objs))
    res, guards = [], set()
    for o, o2, u in zip(objs, objs2, undef):
        hits = sorted(n for n in u if MOD_FN.match(n) and int(MOD_FN.match(n).group(1)) != mod_num.get(o, -1)
                      and n in defined)
        if not hits:
            res.append(o2)
            continue
        go = o2[:-2] + ".guard.o"
        cmd = [OBJCOPY]   # (every build: the names depend on what the other modules define)
        for n in hits:
            cmd += ["--redefine-sym", "%s%s=%sport_guard_%s" % (PFX, n, PFX, n)]
        subprocess.run(cmd + [o2, go], check=True)
        res.append(go)
        guards.update(hits)
    if X64:
        # x86_64: guards.asm (MASM, for llvm-ml or MSVC's ml64; GCC inline assembly in guards.c before round 147),
        # the argument registers kept across the install (as host_x64.masm's trap does)
        with open(os.path.join(out, "guards.asm"), "w") as f:
            f.write("; generated by port/tools/stage2.py: calls between modules install the callee's module first\n")
            f.write("EXTERN port_rl_guard:PROC\n")
            for n in sorted(guards):
                f.write("EXTERN %s:PROC\n" % n)
            f.write(".code\n")
            for n in sorted(guards):
                f.write("port_guard_%s PROC\n" % n)
                f.write("    push rcx\n    push rdx\n    push r8\n    push r9\n    sub rsp, 104\n")
                f.write("".join("    movdqu xmmword ptr [rsp+%d], xmm%d\n" % (32 + 16 * k, k) for k in range(4)))
                f.write("    mov ecx, %d\n    call port_rl_guard\n" % int(MOD_FN.match(n).group(1)))
                f.write("".join("    movdqu xmm%d, xmmword ptr [rsp+%d]\n" % (k, 32 + 16 * k) for k in range(4)))
                f.write("    add rsp, 104\n    pop r9\n    pop r8\n    pop rdx\n    pop rcx\n")
                f.write("    test eax, eax\n    jz none_%s\n    jmp %s\nnone_%s:\n    xor eax, eax\n    ret\n" % (n, n, n))
                f.write("port_guard_%s ENDP\n" % n)
            f.write("END\n")
    with open(os.path.join(out, "guards.c"), "w") as f:
        f.write("/* generated by port/tools/stage2.py: calls between modules install the callee's module first */\n")
        if X64:
            f.write("/* (x86_64: guards.asm) */\n")
        for n in sorted(guards):
            if X64:
                continue
            f.write('__asm__(".text\\n.globl %sport_guard_%s\\n%sport_guard_%s:\\n"\n' % (PFX, n, PFX, n))
            f.write('        "    pushl $%d\\n    call %sport_rl_guard\\n    addl $4, %%esp\\n"\n'
                    % (int(MOD_FN.match(n).group(1)), PFX))
            f.write('        "    testl %%eax, %%eax\\n    jz 1f\\n    jmp %s%s\\n"\n' % (PFX, n))
            f.write('        "1:  xorl %eax, %eax\\n    xorl %edx, %edx\\n    ret\\n");\n')
    return res, guards


def module_data_c(o, path):
    """a module object with its .data, .rdata and .bss renamed .data$jfgmNNNb/br/c (cached), and whether it has any:
    the linker sorts .data$* sections by name, so the module's C data lands between mod_data.c's markers a and d.
    .rdata goes there too (writable, and reset at each install like the rest): on the N64 a module's .rodata is RAM,
    loaded again at each install, and module code may write it. m041 rotates its string literals in place (the
    character room's scrolling digits, func_m041_008B4); in the host's read-only .rdata that faulted (clang also puts
    never-written statics such as m041's sStrings there)."""
    num = os.path.basename(path)[1:-2]
    ro = o[:-2] + ".mdat.o"
    if not os.path.exists(ro) or os.path.getmtime(ro) < os.path.getmtime(o) or \
            os.path.getmtime(ro) < os.path.getmtime(__file__):
        # (--msvc: the .bss made initialised data too: link.exe puts a section's uninitialised pieces after all of
        # its initialised ones whatever their names, past mod_data.c's marker d and state_z.c's)
        subprocess.run([GNU_OBJCOPY, "--rename-section", ".data=.data$jfgm%sb" % num,
                        "--rename-section", ".rdata=.data$jfgm%sbr,alloc,load,contents,data" % num,
                        "--rename-section", ".bss=.data$jfgm%sc%s" % (num, ",alloc,load,contents,data" if MSVC else ""),
                        o, ro], check=True)
    sizes = subprocess.run([OBJDUMP, "-h", o], capture_output=True, text=True).stdout
    has = any(len(p) >= 3 and p[1] in (".data", ".rdata", ".bss") and int(p[2], 16) > 0
              for p in (line.split() for line in sizes.splitlines()))
    return ro, has


def write_mod_data(out, mods):
    """mod_data.c: the markers around each module's C data, and their table (runlink.c module_cdata_reset)"""
    with open(os.path.join(out, "mod_data.c"), "w") as f:
        f.write("/* generated by port/tools/stage2.py: the bounds of each module's C data (.data and .bss) */\n")
        for n in mods:
            f.write('__attribute__((section(".data$jfgm%s" "a"))) unsigned char port_mdata_a%s[1] = {1};\n' % (n, n))
            f.write('__attribute__((section(".data$jfgm%s" "d"))) unsigned char port_mdata_d%s[1] = {1};\n' % (n, n))
        f.write("typedef struct { unsigned module; unsigned char *start, *end; } PortModCData;\n")
        f.write("const PortModCData port_mod_cdata[] = {\n")
        for n in mods:
            f.write("    {%d, port_mdata_a%s, port_mdata_d%s},\n" % (int(n), n, n))
        f.write("    {0, 0, 0}};\nconst unsigned port_mod_ncdata = %d;\n" % len(mods))


def write_state_marks(out):
    """state_a.c / state_z.c: the marker objects linked first and last (before host.c) around every object whose
    writable data a saved state copies (host.c): their .data, their .bss, and the sorted .data$jfg* sections (the
    modules' C data, between .data$jfg0 and .data$jfgz)"""
    for end in ("a", "z"):
        sec = "0" if end == "a" else "z"
        text = ("/* generated by port/tools/stage2.py: the %s of the data a saved state copies (host.c) */\n"
                "unsigned char port_state_data_%s[4] = {1};\n"
                "unsigned char port_state_bss_%s[4];\n"
                '__attribute__((section(".data$jfg%s"))) unsigned char port_state_sorted_%s[4] = {1};\n' % (
                    "start" if end == "a" else "end", end, end, sec, end))
        path = os.path.join(out, "state_%s.c" % end)
        if not os.path.exists(path) or open(path).read() != text:
            with open(path, "w") as f:
                f.write(text)


MAP_INPUT = re.compile(r"^ (\S+)?\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$")


def check_state_layout(mapfile, host_obj):
    """the link map: every object of ours (the obj/ folder and the generated tables) has its .data and .bss between
    the state markers, host.c's are outside them, and no object of ours is in COMMON.  Returns the problems."""
    cur, pend, rows = None, None, []
    with open(mapfile, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = re.match(r"^(\.\w+)\s", line)
            if m:
                cur = m.group(1)
                continue
            if cur not in (".data", ".bss"):
                continue
            m = re.match(r"^ (\S+)\s*$", line)
            if m:
                pend = m.group(1)
                continue
            m = MAP_INPUT.match(line)
            if m:
                rows.append((m.group(1) or pend, int(m.group(2), 16), int(m.group(3), 16), m.group(4).strip()))
                pend = None
    out = os.path.dirname(mapfile)
    marks = {}
    for sec, a, n, obj in rows:
        base = os.path.basename(obj)
        if base in ("state_a.o", "state_z.o"):
            marks[(sec if not sec.startswith(".data$") else ".sorted", base[6])] = a
    problems = []
    if len(marks) != 6:
        return ["the state markers are missing from the map (%s)" % sorted(marks)]
    for sec, a, n, obj in rows:
        if n == 0 or not obj.startswith(out):
            continue
        base = os.path.basename(obj)
        if base in ("state_a.o", "state_z.o"):
            continue
        kind = ".sorted" if sec.startswith(".data$") else sec
        if sec == "COMMON":
            problems.append("%s has 0x%X bytes in COMMON" % (obj, n))
            continue
        if kind not in (".data", ".bss", ".sorted"):
            continue
        inside = marks[(kind, "a")] <= a and a + n <= marks[(kind, "z")]
        host_only = obj == host_obj or sec.startswith(".data$zzhost")
        if inside == host_only:
            problems.append("%s's %s (0x%X bytes at 0x%X) is %s the state markers" % (
                obj, sec, n, a, "inside" if inside else "outside"))
    return problems


def nm_defined(obj):
    """global names (without the i686 underscore) an object defines"""
    out = subprocess.run([NM, "--no-sort", "--defined-only", "--extern-only", obj], capture_output=True,
                         text=True).stdout
    names = set()
    for line in out.splitlines():
        p = line.split()
        if len(p) == 3 and p[2].startswith(PFX):
            names.add(p[2][len(PFX):])
    return names


# ---- symbols -----------------------------------------------------------------------------------------

def elf_syms(elf):
    by_name, by_addr = {}, collections.defaultdict(list)
    for s in elf.symbols:
        if s["shndx"] == 0:
            continue
        by_name.setdefault(s["name"], s)
        by_addr[s["value"]].append(s["name"])
    return by_name, by_addr


NM_BLOCK = re.compile(r"^#ifdef NON_MATCHING\n(.*?)^#else\s*\nINCLUDE_ASM\(\"[^\"]+\",\s*(\w+)\);\s*\n#endif", re.S | re.M)
C_DEF = re.compile(r"^[A-Za-z_][\w \t\*]*?\b(\w+)\s*\([^;{)]*\)\s*\{", re.M)


def nm_body_aliases():
    """asm name -> C name, for NON_MATCHING bodies written under another name than their INCLUDE_ASM's
    (58CC0.c screenimage_draw for func_80058204): the matching ELF only has the asm name"""
    out = {}
    for path in sorted(glob.glob("src/*.c") + glob.glob("src/modules/*.c")):
        text = open(path, encoding="utf-8", errors="replace").read()
        for m in NM_BLOCK.finditer(text):
            defs = [d for d in C_DEF.findall(m.group(1)) if d not in ("if", "while", "for", "switch")]
            if m.group(2) not in defs and len(defs) == 1:
                out[m.group(2)] = defs[0]
    return out


def offset_names():
    """name -> (variable, offset) from undefined_syms.us.txt's `name = variable + offset;` lines"""
    out = {}
    with open("undefined_syms.us.txt", encoding="utf-8") as f:
        for line in f:
            m = re.match(r"\s*(\w+)\s*=\s*([A-Za-z_]\w*)\s*\+\s*(0x[0-9A-Fa-f]+|\d+)\s*;", line)
            if m:
                out[m.group(1)] = (m.group(2), int(m.group(3), 0))
    return out


def resolve(out, undefined, native, elf, modmap, text_end, img_end):
    """stage 1's rules (stage1.resolve), for i686 names, with main's data told from its code by address"""
    by_name, _ = elf_syms(elf)
    addr_native = {}
    for s in elf.symbols:
        if s["name"] in native and s["shndx"] != 0:
            addr_native.setdefault(s["value"], s["name"])
    nm_alias = nm_body_aliases()
    inside = offset_names()
    dec = collections.OrderedDict()
    blobs = collections.OrderedDict()
    for name in sorted(undefined):
        if nm_alias.get(name) in native:
            dec[name] = ("alias", nm_alias[name])
            continue
        if name in inside and inside[name][0] in native:
            # a place inside a variable the C defines (gOptionMusicVolume = D_800FF318 + 0x72): the same place in the
            # host's variable. At its N64 address it was separate, zeroed memory: the saved settings were never seen
            dec[name] = ("offset",) + inside[name]
            continue
        s = by_name.get(name)
        if s is not None:
            a = s["value"]
            if a in addr_native and addr_native[a] != name:
                dec[name] = ("alias", addr_native[a])
            elif MAIN_VRAM <= a < text_end:
                dec[name] = ("trap", "0x%08X" % a)
            elif RDRAM[0] <= a < RDRAM[1] or a < s1.ABS_REACH:
                dec[name] = ("abs", a)
            elif s1.is_exec(elf.section_of(s)) or s["type"] == 2:
                dec[name] = ("trap", "0x%08X" % a)
            else:
                dec[name] = ("array", s1.UNKNOWN_SIZE, "address 0x%08X out of reach" % a)
            continue
        m = re.match(r"(?:func|D)_(8[0-9A-F]{7})$", name)
        if m and int(m.group(1), 16) in addr_native:
            # an address name of something the C defines under its own name (func_8008A600 = alHeapInit)
            dec[name] = ("alias", addr_native[int(m.group(1), 16)])
            continue
        m = re.match(r"D_(8[0-9A-F]{7})$", name)
        if m and RDRAM[0] <= int(m.group(1), 16) < RDRAM[1]:
            dec[name] = ("abs", int(m.group(1), 16))
            continue
        m = re.match(r"(?:func|D|rl)_m(\d{3})_([0-9A-F]{5})$", name)
        if m and "m" + m.group(1) in modmap:
            mod, off = "m" + m.group(1), int(m.group(2), 16)
            text, data, bss = modmap[mod]
            fn = "func_%s_%05X" % (mod, off)
            if off < text and name.startswith("rl_") and fn in native:
                # module C calling one of its own functions by the assembly's local name (m032 rl_m032_01D2C): the
                # C function; it was a place in the image blob, and the call ran the blob's zeros
                dec[name] = ("alias", fn)
            elif off < text:
                dec[name] = ("trap", "%s image+0x%X (.text)" % (mod, off))
            elif off <= text + data + bss:
                blobs[mod] = text + data + bss
                dec[name] = ("blob", mod, off)
            else:
                dec[name] = ("array", s1.UNKNOWN_SIZE, "%s offset 0x%X past its image" % (mod, off))
            continue
        if re.match(r"func_", name) or name.startswith("__os") or name.startswith("os"):
            dec[name] = ("trap", "by name")
        else:
            dec[name] = ("array", s1.UNKNOWN_SIZE, "unknown")

    with open(os.path.join(out, "stubs.c"), "w") as f:
        f.write("/* generated by port/tools/stage2.py: every symbol the C doesn't define */\n")
        f.write("void stage_stub_hit(const char *name, void *ret);\n")
        f.write("#define TRAP(n) __attribute__((noinline)) int n(void) "
                "{ stage_stub_hit(#n, __builtin_return_address(0)); return 0; }\n")
        for mod, size in blobs.items():
            f.write("__attribute__((aligned(16))) unsigned char stage2_%s_image[0x%X];\n" % (mod, max(size, 16)))
        for name, d in dec.items():
            if d[0] == "trap":
                f.write("TRAP(%s) /* %s */\n" % (name, d[1]))
            elif d[0] == "array":
                f.write("__attribute__((aligned(16))) unsigned char %s[0x%X]; /* %s */\n" % (name, d[1], d[2]))
    with open(os.path.join(out, "abs.ld"), "w") as f:
        f.write("/* generated by port/tools/stage2.py */\n")
        for name, d in dec.items():
            if d[0] == "alias":
                f.write("%s%s = %s%s;\n" % (PFX, name, PFX, d[1]))
            elif d[0] == "offset":
                f.write("%s%s = %s%s + 0x%X;\n" % (PFX, name, PFX, d[1], d[2]))
            elif d[0] == "abs":
                f.write("%s%s = 0x%08X;\n" % (PFX, name, d[1]))
            elif d[0] == "blob":
                f.write("%s%s = %sstage2_%s_image + 0x%X;\n" % (PFX, name, PFX, d[1], d[2]))
    return dec


# ---- widths: how the original code reads main's data ----------------------------------------------

def scan_main_text(elf, lo, hi, img_lo, img_hi, func_starts, acc):
    """lui/%lo address pairs in main's text (a simple register tracker)"""
    a = lo
    regs = [None] * 32
    while a < hi:
        w = elf.word(a)
        if w is None:
            a += 4
            continue
        if a in func_starts:
            regs = [None] * 32
        op, rs, rt, rd = w >> 26, (w >> 21) & 31, (w >> 16) & 31, (w >> 11) & 31
        imm = w & 0xFFFF
        simm = imm - 0x10000 if imm & 0x8000 else imm
        if op == 0x0F:
            regs[rt] = ((imm << 16) & 0xFFFFFFFF, False)
        elif op == 0x09:
            regs[rt] = ((regs[rs][0] + simm) & 0xFFFFFFFF, regs[rs][1]) if regs[rs] else None
        elif op == 0 and (w & 0x3F) in (0x20, 0x21):   # add / addu (the hand-written code uses add)
            x, y = regs[rs], regs[rt]
            regs[rd] = (x[0], True) if x and not y else (y[0], True) if y and not x else None
        elif op in LOAD_STORE:
            width, kind = LOAD_STORE[op]
            if regs[rs]:
                addr = (regs[rs][0] + simm) & 0xFFFFFFFF
                if img_lo <= addr < img_hi:
                    acc.append((addr, width, regs[rs][1]))
            if kind == "l":
                regs[rt] = None
        elif op == 3:
            for r in CALLER_SAVED:
                regs[r] = None
        elif op == 0:
            regs[rd] = None
        elif 0x08 <= op <= 0x0E:
            regs[rt] = None
        elif op == 0x11 and rs in (0, 2):
            regs[rt] = None
        regs[0] = None
        a += 4


def read_rel_elf(path):
    """a relocatable big-endian MIPS ELF: (sections, symbols, relocations of the text sections)"""
    d = open(path, "rb").read()
    if d[:4] != b"\x7fELF" or d[5] != 2:
        return None
    e_shoff, = struct.unpack_from(">I", d, 0x20)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from(">HHH", d, 0x2E)
    sh = [struct.unpack_from(">10I", d, e_shoff + i * e_shentsize) for i in range(e_shnum)]

    def cstr(off):
        return d[off:d.index(b"\0", off)].decode("latin-1")

    names = [cstr(sh[e_shstrndx][4] + s[0]) for s in sh]
    syms = []
    for s in sh:
        if s[1] == 2:
            strtab = sh[s[6]]
            for k in range(s[5] // 16):
                st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack_from(">IIIBBH", d, s[4] + k * 16)
                syms.append((cstr(strtab[4] + st_name) if st_name else "", st_value, st_shndx))
    out = []
    for i, s in enumerate(sh):
        if s[1] != 9:   # SHT_REL
            continue
        tgt = s[7]
        if not names[tgt].startswith(".text"):
            continue
        tsec = sh[tgt]
        for k in range(s[5] // 8):
            r_off, r_info = struct.unpack_from(">II", d, s[4] + k * 8)
            if (r_info & 0xFF) != 6:   # R_MIPS_LO16
                continue
            sym = syms[r_info >> 8]
            insn, = struct.unpack_from(">I", d, tsec[4] + r_off)
            out.append((sym[0], sym[2], insn))
    return out


def mod_text_syms(path):
    """offset -> [names] of the code symbols of a module object (its .text)"""
    d = open(path, "rb").read()
    e_shoff, = struct.unpack_from(">I", d, 0x20)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from(">HHH", d, 0x2E)
    sh = [struct.unpack_from(">10I", d, e_shoff + i * e_shentsize) for i in range(e_shnum)]

    def cstr(off):
        return d[off:d.index(b"\0", off)].decode("latin-1")

    names = [cstr(sh[e_shstrndx][4] + s[0]) for s in sh]
    out = collections.defaultdict(list)
    for s in sh:
        if s[1] != 2:
            continue
        strtab = sh[s[6]]
        for k in range(s[5] // 16):
            st_name, st_value, st_size, st_info, st_other, st_shndx = struct.unpack_from(">IIIBBH", d, s[4] + k * 16)
            if st_name and 0 < st_shndx < len(names) and names[st_shndx] == ".text":
                out[st_value].append(cstr(strtab[4] + st_name))
    return out


def module_functions(native):
    """[(runlink symbol, native name)] for every module function the host build defines"""
    out = []
    for path in sorted(glob.glob("build/src/modules/m[0-9][0-9][0-9].o")):
        mod = int(os.path.basename(path)[1:4])
        for off, names in mod_text_syms(path).items():
            nat = [n for n in names if n in native and not n.startswith("__rl_")]   # (weak aliases, in many)
            if nat:
                out.append((mod << 20 | off, sorted(nat, key=lambda n: n.startswith("func_"))[0]))
    return sorted(out)


def rl_lines(rom_path):
    """(source file, line) -> [runlink symbol] of main's module calls (rl_calls.py's reading of the ROM's
    import table; the k-th trap call in a C body is the k-th site in the function)"""
    import rl_calls as rc
    rom = rc.load_rom(rom_path)
    imports, syms, text_size = rc.rom_tables(rom)
    elf = Elf("build/jfg.us.elf")
    ranges = rc.map_ranges("build/jfg.us.map")
    out = collections.defaultdict(list)
    problems = []
    for path in sorted(glob.glob("src/*.c")):
        obj = path[:-2]
        if obj not in ranges:
            continue
        secs = ranges[obj]
        text = [(a, b) for s, a, b in secs if s == "text"]
        sites = sorted((rc.site(e), e) for e in imports
                       if e["type"] == 4 and e["kind"] == 0 and any(a <= rc.site(e) < b for a, b in text))
        if not sites:
            continue
        funcs = []
        for a, b in text:
            funcs += rc.functions_in(elf, a, b)
        bodies = rc.c_bodies(path)
        twins = twin_bodies(rc, path, bodies)
        per = collections.OrderedDict()
        for addr, e in sites:
            f = None
            for fa, names in funcs:
                if fa <= addr:
                    f = (fa, names)
            per.setdefault(f[0] if f else 0, (f[1] if f else ["?"], []))[1].append(syms[e["word"]])
        for fa, (names, calls) in per.items():
            body = next((bodies[n] for n in names if n in bodies), None)
            # x64147: a function with a PORT_FIX_UB twin has two definitions; each build compiles one of them
            for body in [body] + [twins[n] for n in names if n in twins][:1]:
                uses = rc.trap_uses(body[1]) if body else []
                if len(uses) != len(calls):
                    problems.append("%s %s: %d trap calls in C, %d sites" % (path, names[0], len(uses), len(calls)))
                    continue
                for (line, _), sym in zip(uses, calls):
                    out[(os.path.basename(path), line)].append(sym)
    return out, problems


def twin_bodies(rc, path, bodies):
    """x64147: name -> the second definition of a function defined twice in the file (a PORT_FIX_UB twin and the
    ROM's body under #else), with its own line numbers (c_bodies keeps the first)"""
    with open(path, encoding="utf-8", errors="replace") as f:
        lines = f.read().split("\n")
    if not any("PORT_FIX_UB" in ln for ln in lines):
        return {}
    for first, body in bodies.values():
        for n in range(first - 1, body[-1][0] if body else first):
            lines[n] = ""
    with tempfile.NamedTemporaryFile("w", suffix=".c", delete=False) as f:
        f.write("\n".join(lines))
    try:
        return rc.c_bodies(f.name)
    finally:
        os.unlink(f.name)


CALL = re.compile(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$")


def trap_calls(exe):
    """[(call address, return address)] of every call to func_80054530 in the exe"""
    trap = None
    if MSVC:   # (link.exe's exe has no symbol table: its map)
        a = msvc_publics(os.path.join(os.path.dirname(exe), "jfg_stage2.map")).get("func_80054530")
        trap = "0x%x " % a if a else None
    for line in subprocess.run([NM, exe], capture_output=True, text=True).stdout.splitlines() if not MSVC else []:
        p = line.split()
        if len(p) == 3 and p[2] == PFX + "func_80054530":
            trap = "0x%x " % int(p[0], 16)
    if trap is None:
        return []
    p = subprocess.run(["llvm-objdump-18", "-d", "--no-show-raw-insn", exe], capture_output=True, text=True)
    out, pending = [], None
    for line in p.stdout.splitlines():
        m = CALL.match(line)
        if not m:
            continue
        a = int(m.group(1), 16)
        if pending is not None:
            out.append((pending, a))
            pending = None
        # (the trap's aliases, func_80054530_ret ..., share its address: match the address)
        if m.group(2).startswith("call") and (m.group(3) + " ").startswith(trap):
            pending = a
    return out


def msvc_lines(exe, addrs):
    """--msvc: "file:line" of code addresses in link.exe's exe, from the objects' own DWARF (link.exe keeps none): the
    function around each address (the map's symbols, with their objects), then addr2line on that object at the
    function's offset in its .text plus the distance"""
    syms = sorted((a, n, obj) for n, a, obj, g in msvc_symbols(os.path.join(os.path.dirname(exe), "jfg_stage2.map"))
                  if g.startswith(".text") and obj in MSVC.get("objs", {}))
    keys = [s[0] for s in syms]
    offs, res = {}, []
    by_obj = collections.defaultdict(list)
    for i, a in enumerate(addrs):
        k = bisect.bisect_right(keys, a) - 1
        if k < 0:
            continue
        fa, fn, obj = syms[k]
        if obj not in offs:
            offs[obj] = {}
            for line in subprocess.run([NM, MSVC["objs"][obj]], capture_output=True, text=True).stdout.splitlines():
                p = line.split()
                if len(p) == 3 and p[1] in "tT":
                    offs[obj].setdefault(p[2], int(p[0], 16))
        if fn in offs[obj]:
            by_obj[obj].append((i, offs[obj][fn] + a - fa))
    res = ["??:0"] * len(addrs)
    for obj, lst in by_obj.items():
        q = subprocess.run([ADDR2LINE, "-e", MSVC["objs"][obj], "-j", ".text"] + ["0x%x" % o for _, o in lst],
                           capture_output=True, text=True)
        for (i, _), w in zip(lst, q.stdout.splitlines()):
            res[i] = w
    return res


def rl_sites(exe, lines):
    calls = trap_calls(exe)
    if not calls:
        return [], []
    if MSVC:
        where = msvc_lines(exe, [c for c, _ in calls])
    else:
        q = subprocess.run([ADDR2LINE, "-e", exe] + ["0x%x" % c for c, _ in calls], capture_output=True, text=True)
        where = q.stdout.splitlines()
    used = collections.Counter()
    sites, unknown = [], []
    for (c, r), w in zip(calls, where):
        f, _, ln = w.split(" (discriminator")[0].rpartition(":")
        key = (os.path.basename(f), int(ln) if ln.isdigit() else -1)
        lst = lines.get(key, [])
        if used[key] < len(lst):
            sites.append((r, lst[used[key]]))
            used[key] += 1
        else:
            unknown.append("%08X %s:%s" % (c, key[0], key[1]))
    return sorted(sites), unknown


def rl_words(rom_path):
    """[(address, runlink symbol)] of main's data words that point into a module (the ROM's import table: R_MIPS_32,
    counted from main's data start): the ROM's install writes each with its module's function, its release puts
    the trap back (runlink.c)"""
    import rl_calls as rc
    imports, syms, _ = rc.rom_tables(rc.load_rom(rom_path))
    return sorted((rc.site(e), syms[e["word"]]) for e in imports if e["type"] == 2 and e["kind"] == 3)


def write_rl_tab(out, sites, fns, words=()):
    names = dict(fns)
    with open(os.path.join(out, "rl_tab.c"), "w") as f:
        f.write("/* generated by port/tools/stage2.py: main's module call sites, from the user's ROM's import table.\n"
                " * ROM-derived: stays in the build directory, never committed. */\n")
        for n in sorted(set(names.values())):
            f.write("extern char %s[];\n" % n)
        f.write("typedef struct { unsigned ret, sym; const void *fn; } PortRlSite;\n")
        f.write("const PortRlSite port_rl_sites[] = {\n")
        for r, sym in sites:
            f.write("    {0x%08X, 0x%08X, %s},\n" % (r, sym, names.get(sym, "0")))
        f.write("    {0, 0, 0}};\nconst unsigned port_rl_nsites = %d;\n" % len(sites))
        f.write("typedef struct { unsigned sym; const void *fn; } PortRlFn;\n")
        f.write("const PortRlFn port_rl_fns[] = {\n")
        for sym, n in fns:
            f.write("    {0x%08X, %s},\n" % (sym, n))
        f.write("    {0, 0}};\nconst unsigned port_rl_nfns = %d;\n" % len(fns))
        f.write("typedef struct { unsigned addr, sym; const void *fn; } PortRlWord;\n")
        f.write("const PortRlWord port_rl_words[] = {\n")
        for a, sym in words:
            f.write("    {0x%08X, 0x%08X, %s},\n" % (a, sym, names.get(sym, "0")))
        f.write("    {0, 0, 0}};\nconst unsigned port_rl_nwords = %d;\n" % len(words))


# ---- level object entries: each behaviour's view of its entry (for assets.c's object map schema) ----------

TYPEDEF = re.compile(r"typedef\s+struct\s+(\w+)\s*\{(.*?)\}\s*(\w+)\s*;", re.S)
FIELD = re.compile(r"/\*\s*0x([0-9A-Fa-f]+)\s*\*/\s*([^;]+);")
SCALAR = {"s8": 1, "u8": 1, "char": 1, "s16": 2, "u16": 2, "s32": 4, "u32": 4, "f32": 4, "int": 4, "f64": 8}
ENTRY_MACRO = {"U8": 1, "S8": 1, "U16": 2, "S16": 2, "U32": 4, "S32": 4, "F32": 4}


def parse_decl(decl):
    """a member declaration -> (type, name, element count, is pointer, bit-field width or None)"""
    bits = None
    if ":" in decl:
        decl, b = decl.split(":", 1)
        try:
            bits = int(b.strip(), 0)
        except ValueError:
            bits = 1
    decl = decl.strip()
    n = 1
    for d in re.findall(r"\[([^\]]*)\]", decl):
        try:
            n *= int(eval(d, {}))
        except Exception:
            n = 0
    core = re.sub(r"\[[^\]]*\]", "", decl)
    toks = core.replace("*", " * ").split()
    if len(toks) < 2:
        return None
    # (N64P: the x86_64 build's mark on pointers in N64 memory, include/n64ptr.h; not the type)
    typ = [t for t in toks[:-1] if t not in ("struct", "const", "volatile", "*", "signed", "UNUSED", "N64P")]
    return (typ[-1] if typ else "?", toks[-1], n, "*" in core, bits)


def c_structs(text):
    """struct name -> [(offset, type, name, element count, is pointer)]: from the `/* 0xNN */` annotations, or,
    in a struct without them, laid out as IDO does (natural alignment; bit-fields packed into their type's unit)"""
    text = re.sub(r"//[^\n]*", "", text)
    raw = {}
    for m in TYPEDEF.finditer(text):
        body = m.group(2)
        if "{" in body:
            continue   # (nested struct or union bodies: not laid out here)
        ann = FIELD.findall(body)
        decls = [d.strip() for d in re.sub(r"/\*.*?\*/", "", body, flags=re.S).split(";") if d.strip()]
        raw[m.group(1)] = raw[m.group(3)] = (ann, decls)
    out, sizes = {}, {}

    def size_align(typ, ptr, depth=0):
        if ptr:
            return 4, 4
        if typ in SCALAR:
            return SCALAR[typ], SCALAR[typ]
        if typ in raw and depth < 6:
            layout(typ, depth + 1)  # fills sizes[typ]
            if typ in sizes:
                return sizes[typ]
        return None, None

    def layout(name, depth=0):
        if name in out:
            return out[name]
        ann, decls = raw[name]
        fields = []
        if ann:
            end, align = 0, 1
            out[name] = fields
            for off, d in ann:
                p = parse_decl(re.sub(r"/\*.*?\*/", "", d))
                if p:
                    fields.append((int(off, 16),) + p[:4])
                    sz, al = size_align(p[0], p[3], depth)
                    if sz:
                        end = max(end, int(off, 16) + sz * max(p[2], 1))
                        align = max(align, al)
            sizes[name] = ((end + align - 1) // align * align, align)
            return fields
        off, align, unit = 0, 1, None   # unit: (start, size, bits used) of the open bit-field unit
        for d in decls:
            p = parse_decl(d)
            if p is None:
                out[name] = []
                return []
            typ, fname, n, ptr, bits = p
            sz, al = size_align(typ, ptr, depth)
            if sz is None:
                out[name] = fields
                sizes[name] = (None, None)
                return fields
            align = max(align, al)
            if bits is not None:
                if unit and unit[1] == sz and unit[2] + bits <= 8 * sz:
                    unit = (unit[0], sz, unit[2] + bits)
                    continue
                off = (off + al - 1) // al * al
                unit = (off, sz, bits)
                fields.append((off, typ, fname, 1, False))
                off += sz
                continue
            unit = None
            off = (off + al - 1) // al * al
            fields.append((off, typ, fname, n, ptr))
            off += sz * n
        sizes[name] = ((off + align - 1) // align * align, align)
        out[name] = fields
        return fields

    for name in list(raw):
        layout(name)
    return out


def struct_widths(structs, name, base, acc, depth=0):
    for off, typ, fname, n, ptr in structs.get(name, []):
        if fname.startswith("pad") or n == 0 or depth > 4:
            continue
        if not ptr and SCALAR.get(typ) == 1 and n > 8:
            continue   # (a byte blob standing for fields not described yet, m136's `b`: no view)
        w = 4 if ptr else SCALAR.get(typ)
        if w is None and typ in structs:
            size = max([o + (4 if p else SCALAR.get(t, 0)) * k for o, t, _, k, p in structs[typ]] or [0])
            for k in range(n):
                struct_widths(structs, typ, base + off + k * size, acc, depth + 1)
            continue
        for k in range(n if w else 0):
            acc.setdefault(base + off + k * w, w)


def entry_layouts(lines, fns):
    """behaviour -> (init function, {offset: width}) from run_object_init_func's cases (53C0.c), each case's
    init function (a module function through the ROM's import table, or a main one by name), its entry
    parameter's struct and the ENTRY_* reads in its body"""
    names = dict(fns)
    src = open("src/53C0.c", encoding="utf-8", errors="replace").read().splitlines()
    start = next((i for i, l in enumerate(src)
                  if l.startswith("void run_object_init_func(") and l.rstrip().endswith("{")), None)
    if start is None:
        return {}
    init, pending = {}, []
    for i in range(start + 1, len(src)):
        l = src[i]
        if l.startswith("}"):
            break
        cases = re.findall(r"case\s+((?:0x)?[0-9A-Fa-f]+):", l)
        if cases:
            pending += [int(c, 0) for c in cases]
            continue
        c = re.match(r"\s*(\w+)\(", l)
        if pending and c:
            fn = c.group(1)
            if fn == "func_80054530":
                syms = lines.get(("53C0.c", i + 1), [])
                fn = names.get(syms[0]) if syms else None
            for b in pending:
                init[b] = fn
        pending = []
    texts = {p: open(p, encoding="utf-8", errors="replace").read()
             for p in sorted(glob.glob("src/*.c") + glob.glob("src/modules/*.c"))}
    common = c_structs(open("include/modules/object.h").read())
    out = {}
    for b, fn in sorted(init.items()):
        if not fn:
            continue
        for path, text in texts.items():
            m = re.search(r"^[A-Za-z_][\w \t\*]*\b%s\(([^)]*)\)\s*\{" % re.escape(fn), text, re.M)
            if not m:
                continue
            params = [p.strip() for p in m.group(1).split(",")]
            if len(params) < 2:
                break
            pm = re.match(r"(?:struct\s+)?(\w+)\s*\*\s*(\w+)$", params[1])
            pname = pm.group(2) if pm else params[1].split()[-1].lstrip("*")
            body_end = text.find("\n}", m.end())
            body = text[m.end():body_end if body_end > 0 else len(text)]
            structs = dict(common)
            structs.update(c_structs(text))
            acc = {}
            # (the explicit reads first: they win over a struct's view of the same bytes)
            for mac, off in re.findall(r"ENTRY_(\w+)\(\s*%s\s*,\s*((?:0x)?[0-9A-Fa-f]+)\s*\)" % re.escape(pname),
                                       body):
                if mac in ENTRY_MACRO:
                    acc.setdefault(int(off, 0), ENTRY_MACRO[mac])
            types = [pm.group(1)] if pm else []
            types += re.findall(r"\(\s*(?:struct\s+)?(\w+)\s*\*\s*\)\s*%s\b" % re.escape(pname), body)
            # views of the entry that other functions of the module take (through an object's level_entry)
            types += [t for (beh, t) in ENTRY_VIEWS if beh == b]
            for t in types:
                if t in structs:
                    struct_widths(structs, t, 0, acc)
            out[b] = (fn, acc)
            break
    for b, t, path in ENTRY_LOOP_VIEWS:
        structs = dict(common)
        structs.update(c_structs(texts[path]))
        fn, acc = out.get(b, ("(loop view %s)" % t, {}))
        if t not in structs:
            raise SystemExit("ENTRY_LOOP_VIEWS: no struct %s in %s" % (t, path))
        struct_widths(structs, t, 0, acc)
        out[b] = (fn, acc)
    return out


def write_entry_tab(out, layouts):
    with open(os.path.join(out, "entry_tab.c"), "w") as f:
        f.write("/* generated by port/tools/stage2.py: each behaviour's level entry fields, from its init function's C\n"
                " * (the function found through the user's ROM's import table): stays in the build directory. */\n")
        f.write("typedef struct { short behaviour; const char *layout; } PortEntryLayout;\n")
        f.write("const PortEntryLayout port_entry_layouts[] = {\n")
        for b, (fn, acc) in sorted(layouts.items()):
            size = max([o + w for o, w in acc.items()] or [0])
            lay = ["."] * size
            for o, w in sorted(acc.items()):
                if all(c == "." for c in lay[o:o + w]):
                    lay[o] = str(w)
                    for k in range(1, w):
                        lay[o + k] = "-"
            f.write("    {%d, \"%s\"}, /* %s */\n" % (b, "".join(lay), fn))
        f.write("    {-1, 0}};\n")


def scan_module_objects(by_name, img_lo, img_hi, acc):
    n = 0
    for path in sorted(glob.glob("build/src/modules/m*.o")):
        rel = read_rel_elf(path)
        if not rel:
            continue
        for name, shndx, insn in rel:
            if shndx != 0 or not name or name not in by_name:
                continue
            op = insn >> 26
            if op not in LOAD_STORE:
                continue
            imm = insn & 0xFFFF
            simm = imm - 0x10000 if imm & 0x8000 else imm
            addr = (by_name[name]["value"] + simm) & 0xFFFFFFFF
            if img_lo <= addr < img_hi:
                acc.append((addr, LOAD_STORE[op][0], False))
                n += 1
    return n


def module_blobs(dec, modmap):
    """the modules whose .data/.rodata/.bss is still (partly) assembly: the stubs' blob of each (its image, text +
    data + bss; runlink.c fills the data from the ROM at each install), and the runs of the data the C reads at
    another width than words (lo relocations against rl_mNNN_XXXXX names in the matching module objects, the
    names giving the image offset; as for main's data, one width read at a name covers it up to the next name).
    [(module number, blob name, text, data, bss)], [(module << 20 | offset, length, width)]"""
    mods = sorted(set(d[1] for d in dec.values() if d[0] == "blob"))
    seen = {m: collections.defaultdict(set) for m in mods}
    for path in sorted(glob.glob("build/src/modules/m*.o")):
        for name, _, insn in read_rel_elf(path) or []:
            mm = re.match(r"rl_(m\d{3})_([0-9A-F]{5})$", name or "")
            if not mm or mm.group(1) not in seen:
                continue
            ws = seen[mm.group(1)][int(mm.group(2), 16)]
            if (insn >> 26) in LOAD_STORE:
                ws.add(LOAD_STORE[insn >> 26][0])
    blobs, runs = [], []
    for m in mods:
        text, data, bss = modmap[m]
        num = int(m[1:])
        blobs.append((num, "stage2_%s_image" % m, text, data, bss))
        w = bytearray([4]) * data
        starts = sorted(o for o in seen[m] if text <= o < text + data)
        for i, s in enumerate(starts):
            ws = seen[m][s]
            e = starts[i + 1] if i + 1 < len(starts) else text + data
            pat = MODULE_WIDTH_OVERRIDES.get("rl_%s_%05X" % (m, s))
            if pat:
                rec = b"".join(bytes([int(d)]) * int(d) for d in pat.replace(" ", ""))
                w[s - text:e - text] = (rec * ((e - s) // len(rec) + 1))[:e - s]
                continue
            k = 4 if not ws or 4 in ws else min(ws)
            if k != 4:
                w[s - text:e - text] = bytes([k]) * (e - s)
        for name, (path, typ) in MODULE_DATA_VIEWS.items():
            if name.startswith("rl_%s_" % m):
                module_data_view(m, int(name[-5:], 16), path, typ, text, data, starts, w)
        for lo, hi, pat, size in MODULE_REGION_WIDTHS.get(m, []):
            rec = b"".join(bytes([int(d)]) * int(d) for d in pat.replace(" ", ""))
            if len(rec) != size or not (text <= lo < hi <= text + data) or (hi - lo) % len(rec):
                sys.exit("stage2: MODULE_REGION_WIDTHS %s %05X-%05X: not the record size, outside the data or not "
                         "whole records"
                         % (m, lo, hi))
            w[lo - text:hi - text] = rec * ((hi - lo) // len(rec))
        i = 0
        while i < data:
            j = i
            while j < data and w[j] == w[i]:
                j += 1
            if w[i] != 4:
                runs.append((num << 20 | (text + i), j - i, w[i]))
            i = j
    return blobs, runs


def struct_size(structs, typ):
    fields = structs.get(typ, [])
    end = max([o + (4 if p else SCALAR.get(t) or struct_size(structs, t)) * max(k, 1) for o, t, _, k, p in fields]
              or [0])
    align = 4 if any(p or SCALAR.get(t, 4) == 4 for _, t, _, _, p in fields) else \
        (2 if any(SCALAR.get(t) == 2 for _, t, _, _, _ in fields) else 1)
    return (end + align - 1) // align * align


def module_data_view(m, start, path, typ, text, data, starts, w):
    """MODULE_DATA_VIEWS: the widths of a table of `typ` records at image offset `start` (up to the next name) and,
    through its pointer fields, of the arrays they point at (each up to the next pointer target or name), from the
    C that reads them; the pointers' targets from the module's data.s (`.word rl_mNNN_XXXXX + 0xOFF`, made by
    `make extract` from your ROM, as the module tables are)"""
    structs = c_structs(open(path, encoding="utf-8", errors="replace").read())
    words = {}
    for line in open("asm/nonmatchings/modules/%s/data.s" % m, encoding="utf-8", errors="replace"):
        g = re.match(r"\s*/\* ([0-9A-F]{5}) \*/ \.word rl_%s_([0-9A-F]{5})(?: \+ 0x([0-9A-F]+))?" % m, line)
        if g:
            words[int(g.group(1), 16)] = int(g.group(2), 16) + int(g.group(3) or "0", 16)
    bounds = sorted(set(starts) | set(words.values()) | {text + data})
    done = set()

    def walk(t, s, depth):
        if (t, s) in done or depth > 4 or not text <= s < text + data:
            return
        done.add((t, s))
        e = next(b for b in bounds if b > s)
        if t in SCALAR:
            w[s - text:e - text] = bytes([SCALAR[t]]) * (e - s)
            return
        size = struct_size(structs, t)
        if not size:
            return
        w[s - text:e - text] = b"\x01" * (e - s)   # (pads and unknown bytes: left in ROM order)
        for base in range(s, e, size):
            acc = {}
            struct_widths(structs, t, base, acc)
            for o, k in acc.items():
                if o + k <= e:
                    w[o - text:o - text + k] = bytes([k]) * k
            for off, ft, _, n, ptr in structs.get(t, []):
                if ptr and (ft in structs or ft in SCALAR) and base + off in words:
                    walk(ft, words[base + off], depth + 1)

    walk(typ, start, 0)


def looks_like_text(b):
    if len(b) < 2 or b[-1] != 0:
        return False
    run, best = 0, 0
    for c in b:
        if c == 0:
            run = 0
        elif 32 <= c < 127 or c in (9, 10, 13):
            run += 1
            best = max(best, run)
        else:
            return False
    return best >= 3


# The characters' collision poses (2BAA0.c PoseTarget, 0x14 bytes: a pointer to a list of pointers to the pose's
# points, four bytes (m016 RacerPose: the ground, wall and ceiling masks at 5-7), s32 steps, two floats), one table
# per character kind (2BAA0.c func_8002E9F0 picks it). Each point is a PosePointInfo (2BAA0.c, 0x14 bytes: f32 x,
# y, z, radius; u8 flags, rotate; 2 bytes not read). All are read through pointers, so the scan guessed words: the
# ground mask came out as another byte and Juno never landed (m016 stayed in its in-air state, falling animation).
# The tables are named; the point lists and the points are found by following the tables' pointers in the
# matching build's data.
POSE_TABLES = ["D_800A1BF8", "D_800A20B4", "D_800A23A8", "D_800A23BC", "D_800A25A0"]
POSE_TARGET = "4 1111 4 4 4"
POSE_POINT = "4444 1111"


def pose_overrides(elf, img_lo, img_hi):
    """WIDTH_OVERRIDES entries for the pose tables and every point record they reach (by address)"""
    by_name, by_addr = elf_syms(elf)
    starts = sorted(a for a in by_addr if img_lo <= a < img_hi) + [img_hi]
    import bisect

    def end_of(a):
        return starts[bisect.bisect_right(starts, a)]

    out = {}
    for name in POSE_TABLES:
        if name not in by_name:
            print("  (no %s in the ELF: its pose widths are left out)" % name)
            continue
        t = by_name[name]["value"]
        out[name] = POSE_TARGET
        for rec in range(t, end_of(t) - 0x13, 0x14):
            lst = elf.word(rec)
            if lst is None or not img_lo <= lst < img_hi:
                continue
            for p in range(lst, end_of(lst), 4):
                pt = elf.word(p)
                if pt is not None and img_lo <= pt < img_hi and pt in by_addr:
                    out["0x%08X" % pt] = POSE_POINT
    return out


# The characters' animation sound events (2BAA0.c anim_sound_events_play): D_800A2BC0 points each character at a
# list of AnimSoundList records (0xC bytes: s8 anim, a pointer to the events, u8 count; ended by anim -1), and each
# event is an AnimSoundEvent (8 bytes: f32 frame, u8 kind, u8 id). All are read through pointers, so the scan
# guessed words: on the host every record's anim and count read 0 and the -1 never came, so the walk ran past the
# list's end on every call until some later bytes matched the animation (no event ever played). After a C-right
# press in level 27 Juno's animation matched a byte with a count after it and the events were read at 0xFFFFB440
# (a fault, round 110).
# The lists and event arrays are found by following the table's pointers in the matching build's data.
ANIM_SOUND_TABLE = "D_800A2BC0"
ANIM_SOUND_LIST = "1111 4 1111"
ANIM_SOUND_EVENT = "4 1111"


def anim_sound_overrides(elf, img_lo, img_hi):
    """WIDTH_OVERRIDES entries for the animation sound lists and their event arrays (by address)"""
    by_name, by_addr = elf_syms(elf)
    starts = sorted(a for a in by_addr if img_lo <= a < img_hi) + [img_hi]
    import bisect

    def end_of(a):
        return starts[bisect.bisect_right(starts, a)]

    out = {}
    if ANIM_SOUND_TABLE not in by_name:
        print("  (no %s in the ELF: the animation sound widths are left out)" % ANIM_SOUND_TABLE)
        return out
    t = by_name[ANIM_SOUND_TABLE]["value"]
    for p in range(t, end_of(t), 4):
        lst = elf.word(p)
        if lst is None or not img_lo <= lst < img_hi or lst not in by_addr:
            continue
        out["0x%08X" % lst] = ANIM_SOUND_LIST
        for rec in range(lst, end_of(lst) - 0xB, 0xC):
            head = elf.word(rec)
            if head is None or head >> 24 == 0xFF:
                break
            ev = elf.word(rec + 4)
            if ev is not None and img_lo <= ev < img_hi and ev in by_addr:
                out["0x%08X" % ev] = ANIM_SOUND_EVENT
    return out


def image_widths(elf, img_lo, img_hi, text_end, report):
    by_name, by_addr = elf_syms(elf)
    func_starts = set(s["value"] for s in elf.symbols if s["shndx"] != 0 and s["type"] == 2)
    func_starts |= set(s["value"] for s in elf.symbols if s["name"].startswith("func_8"))
    acc = []
    scan_main_text(elf, MAIN_VRAM, text_end, img_lo, img_hi, func_starts, acc)
    nmain = len(acc)
    nmod = scan_module_objects(by_name, img_lo, img_hi, acc)
    # the image's symbols, in address order (each one runs to the next)
    starts = sorted(set(a for a in by_addr if img_lo <= a < img_hi) | {img_lo})
    import bisect

    def sym_of(a):
        i = bisect.bisect_right(starts, a) - 1
        return starts[i], (starts[i + 1] if i + 1 < len(starts) else img_hi)

    direct = collections.defaultdict(set)
    indexed = collections.defaultdict(set)
    for addr, width, idx in acc:
        if idx:
            indexed[sym_of(addr)[0]].add(width)
        else:
            direct[addr].add(width)
    w = bytearray([4]) * (img_hi - img_lo)
    conflicts, guessed, strings = [], [], 0
    for s in starts:
        e = sym_of(s)[1]
        ws = indexed.get(s, set())
        known = [k for n in by_addr.get(s, []) + ["0x%08X" % s] for k in [WIDTH_OVERRIDES.get(n)] if k]
        if known and isinstance(known[0], str):
            # a record pattern: the fields' widths, whatever the scan saw
            rec = b"".join(bytes([int(d)]) * int(d) for d in known[0].replace(" ", ""))
            w[s - img_lo:e - img_lo] = (rec * ((e - s) // len(rec) + 1))[:e - s]
            continue
        if len(ws) == 1:
            k = next(iter(ws))
            if k != 4:
                w[s - img_lo:e - img_lo] = bytes([k]) * (e - s)
        elif len(ws) > 1:
            # a record array with fields of several widths: words where words are read (pointers and
            # u32s right; the narrower fields of such records are listed as conflicts)
            conflicts.append((s, "indexed at widths %s" % sorted(ws)))
            k = 4 if 4 in ws else min(ws)
            w[s - img_lo:e - img_lo] = bytes([k]) * (e - s)
        elif not any(a in direct for a in range(s, e)):
            # read only through pointers: a known width (WIDTH_OVERRIDES), a string by its shape, else words
            # (a guess, listed)
            raw = b"".join(struct.pack(">I", elf.word(a) or 0) for a in range(s & ~3, e, 4))[s & 3:][:e - s]
            if known:
                w[s - img_lo:e - img_lo] = bytes([known[0]]) * (e - s)
            elif looks_like_text(raw):
                w[s - img_lo:e - img_lo] = b"\x01" * (e - s)
                strings += 1
            else:
                guessed.append(s)
    for a, ks in direct.items():
        k = 4 if 4 in ks and a % 4 == 0 else min(ks)
        if len(ks) > 1:
            conflicts.append((a, "read at widths %s" % sorted(ks)))
        if k != 4 or len(ks) > 1:
            w[a - img_lo:a - img_lo + k] = bytes([k]) * k
        else:
            w[a - img_lo:a - img_lo + 4] = b"\x04" * 4
    runs = []
    i = 0
    n = len(w)
    while i < n:
        k = w[i]
        j = i
        while j < n and w[j] == k:
            j += 1
        if k != 4:
            runs.append((img_lo + i, j - i, k))
        i = j
    if report:
        with open(report, "w") as f:
            f.write("# main data widths: %d accesses from main's text, %d from module objects\n" % (nmain, nmod))
            f.write("# %d symbols read at no known width (4 assumed), %d strings, %d conflicts (words where words are "
                    "read, else the smaller width)\n"
                    % (len(guessed), strings, len(conflicts)))
            for s in guessed:
                f.write("guess4 %08X %s\n" % (s, " ".join(by_addr.get(s, ["?"]))))
            for a, why in conflicts:
                f.write("conflict %08X %s %s\n" % (a, " ".join(by_addr.get(sym_of(a)[0], ["?"])), why))
    return runs, (nmain, nmod, len(guessed), strings, len(conflicts)), w


def image_pointers(elf, img_lo, img_hi, text_end, data_end, native, wmap):
    """words of the image that point at code or data the host build defines"""
    by_name, by_addr = elf_syms(elf)
    objs = []   # (start, end, native name)
    starts = sorted(a for a in by_addr if MAIN_VRAM <= a < data_end)
    for i, a in enumerate(starts):
        names = [n for n in by_addr[a] if n in native]
        if not names:
            continue
        sym = by_name[names[0]]
        end = a + sym["size"] if sym["size"] else (starts[i + 1] if i + 1 < len(starts) else data_end)
        objs.append((a, end, names[0]))
    import bisect
    keys = [o[0] for o in objs]
    ptrs = []
    for a in range(img_lo, img_hi, 4):
        if wmap[a - img_lo] != 4:
            continue
        v = elf.word(a)
        if v is None or not (MAIN_VRAM <= v < data_end):
            continue
        i = bisect.bisect_right(keys, v) - 1
        if i < 0:
            continue
        s, e, name = objs[i]
        if v < text_end and v != s:
            continue   # into code: only function starts
        if s <= v < e:
            ptrs.append((a, v - s, name))
    return ptrs


def write_image_tab(out, img_lo, img_hi, runs, ptrs, pi, mods=((), ()), mod_rom=(0, 0)):
    with open(os.path.join(out, "image_tab.c"), "w") as f:
        f.write("/* generated by port/tools/stage2.py from the matching build: addresses and widths only */\n")
        f.write("const unsigned port_img_vram = 0x%08X, port_img_rom = 0x%X, port_img_size = 0x%X;\n" % (
            img_lo, img_lo - MAIN_VRAM + MAIN_ROM, img_hi - img_lo))
        f.write("const unsigned port_img_runs[][3] = {\n")
        for a, n, k in runs:
            f.write("    {0x%08X, 0x%X, %d},\n" % (a, n, k))
        f.write("    {0, 0, 0}};\nconst unsigned port_img_nruns = %d;\n" % len(runs))
        for name in sorted(set(p[2] for p in ptrs)):
            f.write("extern char %s[];\n" % name)
        f.write("typedef struct { unsigned at, off; const void *host; } PortImgPtr;\n")
        f.write("const PortImgPtr port_img_ptrs[] = {\n")
        for a, off, name in ptrs:
            f.write("    {0x%08X, 0x%X, %s},\n" % (a, off, name))
        f.write("    {0, 0, 0}};\nconst unsigned port_img_nptrs = %d;\n" % len(ptrs))
        f.write("typedef struct { unsigned start, end; const char *widths, *what; } PortPiSwap;\n")
        f.write("const PortPiSwap port_pi_swaps[] = {\n")
        for lo, hi, widths, what in pi:
            f.write('    {0x%X, 0x%X, "%s", "%s"},\n' % (lo, hi, widths, what))
        f.write("    {0, 0, 0, 0}};\nconst unsigned port_pi_nswaps = %d;\n" % len(pi))
        lut = [t for t in pi if t[3] == "asset lookup table"]
        f.write("const unsigned port_assets_lut = 0x%X, port_assets_base = 0x%X;\n" % (
            (lut[0][0], lut[0][1]) if lut else (0, 0)))
        # the modules whose data is still assembly (module_blobs): runlink.c fills each blob's data at install
        blobs, mruns = mods
        for b in blobs:
            f.write("extern unsigned char %s[];\n" % b[1])
        f.write("typedef struct { unsigned module; unsigned char *blob; unsigned text, data, bss; } PortModBlob;\n")
        f.write("const PortModBlob port_mod_blobs[] = {\n")
        for num, name, text, data, bss in blobs:
            f.write("    {%d, %s, 0x%X, 0x%X, 0x%X},\n" % (num, name, text, data, bss))
        f.write("    {0, 0, 0, 0, 0}};\nconst unsigned port_mod_nblobs = %d;\n" % len(blobs))
        f.write("const unsigned port_mod_runs[][3] = {\n")
        for sym, n, k in mruns:
            f.write("    {0x%08X, 0x%X, %d},\n" % (sym, n, k))
        f.write("    {0, 0, 0}};\nconst unsigned port_mod_nruns = %d;\n" % len(mruns))
        f.write("const unsigned port_mod_images_rom = 0x%X, port_mod_symtab_rom = 0x%X;\n" % mod_rom)


# ---- main ------------------------------------------------------------------------------------------

def asm_obj(src, o):
    """a MASM file (the x86_64 build's assembly) assembled with llvm-ml (MSVC's ml64 takes the same file)"""
    os.makedirs(os.path.dirname(o), exist_ok=True)
    p = subprocess.run([ML, "-m64", "-c", "-Fo", o, src], capture_output=True, text=True)
    if p.returncode:
        sys.exit("stage2: %s: %s" % (src, (p.stdout + p.stderr)[:4000]))
    return o


def link(out, objs, extra, mapfile=None, host=()):
    """the exe (mingw's gcc and ld; with --msvc and `host`, the MSVC objects, link_msvc)"""
    if MSVC and host:   # (in link order: the host objects last)
        return link_msvc(out, [o for o in objs if o not in host], [o for o in objs if o in host], extra, mapfile)
    rsp = os.path.join(out, "link.rsp")
    with open(rsp, "w") as f:
        for o in objs + extra:
            f.write(o + "\n")
    cmd = [GCC, "-o", os.path.join(out, "jfg_stage2.exe"), "@" + rsp] + LDFLAGS
    if mapfile:
        cmd.append("-Wl,-Map=" + mapfile)
    return subprocess.run(cmd, capture_output=True, text=True)


def coff_rebase_abs(path, names, delta):
    """link.exe applies an absolute symbol's value as an image-relative address to a pc-relative fixup (REL32: the
    image base added) but as it stands to a full address (ADDR32, ADDR64); so with the values image-relative
    (link_msvc), every ADDR32 and ADDR64 fixup of the object at a symbol of `names` gets the image base added to its
    addend (the bytes in place).  Returns how many."""
    with open(path, "rb") as f:
        data = bytearray(f.read())
    nsec = struct.unpack_from("<H", data, 2)[0]
    symtab, nsym = struct.unpack_from("<II", data, 8)
    opt = struct.unpack_from("<H", data, 16)[0]
    strtab = symtab + nsym * 18

    def symname(i):
        raw = data[symtab + i * 18:symtab + i * 18 + 8]
        if raw[:4] == b"\0\0\0\0":
            off = strtab + struct.unpack_from("<I", raw, 4)[0]
            return data[off:data.index(b"\0", off)].decode("latin-1")
        return raw.rstrip(b"\0").decode("latin-1")
    cache, n = {}, 0
    for s in range(nsec):
        h = 20 + opt + s * 40
        raw_ptr, rel_ptr = struct.unpack_from("<II", data, h + 20)
        nrel = struct.unpack_from("<H", data, h + 32)[0]
        for r in range(nrel):
            va, si, typ = struct.unpack_from("<IIH", data, rel_ptr + r * 10)
            if typ not in (1, 2):   # IMAGE_REL_AMD64_ADDR64, ADDR32
                continue
            if si not in cache:
                cache[si] = symname(si) in names
            if cache[si]:
                at = raw_ptr + va
                if typ == 1:
                    struct.pack_into("<Q", data, at, (struct.unpack_from("<Q", data, at)[0] + delta) & (2 ** 64 - 1))
                else:
                    struct.pack_into("<I", data, at, (struct.unpack_from("<I", data, at)[0] + delta) & 0xFFFFFFFF)
                n += 1
    if n:
        with open(path, "wb") as f:
            f.write(data)
    return n


def abs_ld_names(path):
    """abs.ld's assignments: [(name, target or None, value)]: an alias (target, 0), a place in another object
    (target, offset), or an absolute address (None, value)"""
    res = []
    rx = re.compile(r"^(\w+) = (?:0x([0-9A-Fa-f]+)|([A-Za-z_]\w*)(?: \+ 0x([0-9A-Fa-f]+))?);$")
    with open(path) as f:
        for line in f:
            m = rx.match(line.strip())
            if m and m.group(2):
                res.append((m.group(1), None, int(m.group(2), 16)))
            elif m:
                res.append((m.group(1), m.group(3), int(m.group(4), 16) if m.group(4) else 0))
    return res


def link_msvc(out, game, host, extra, mapfile):
    """--msvc: link.exe, with MSVC's runtime, at the same fixed image base without relocations: the game's objects
    in the same order (the state markers among them), the host objects, and abs.ld's names, which link.exe has no
    linker scripts for: an alias as /ALTERNATENAME, an N64 address as an absolute symbol (abs_msvc.s), and a place
    in another object's variable (module images, the C's variables) also as an absolute symbol, its address read from
    the previous link's map (absolute symbols take no room, so the link again puts everything at the same addresses;
    linked again until no such address changes).  Returns a CompletedProcess like link's (link.exe's messages in
    stderr)."""
    exe = os.path.join(out, "jfg_stage2.exe")
    mapfile = mapfile or os.path.join(out, "jfg_stage2.map")
    # A copy of each game object for link.exe: (1) every module names its runlink init and fini by weak aliases
    # (__rl_init, __rl_fini: module.h, for the ROM's module link); mingw's ld takes the first, link.exe refuses
    # different defaults for one weak name; nothing of the port's calls them: left out.  (2) The game's own memcpy
    # (ultralib's libc) and _itoa (printf.c) under other names, with every call of the game's to them: in mingw's
    # link they served everyone; link.exe would have two definitions (the runtime's memcpy.obj also holds the
    # memmove the runtime needs, and forcing past the duplicate left memmove at address 0).  (3) coff_rebase_abs:
    # the full-address fixups at the absolute names.
    names = []
    for e in extra:
        names += abs_ld_names(e)
    aliases = dict((n, t) for n, t, v in names if t is not None and v == 0)
    places = [(n, t, v) for n, t, v in names if t is not None and v != 0]

    def resolve(n, seen=()):
        """an alias's final name (an alias of an alias, or of a place, followed)"""
        t = aliases.get(n)
        return n if t is None or t in seen else resolve(t, seen + (n,))
    absolute = dict((n, v) for n, t, v in names if t is None)
    place_of = dict((n, (t, v)) for n, t, v in places)
    for n in sorted(aliases):   # (an alias of an absolute name or of a place: one itself)
        r = resolve(n)
        if r in absolute:
            absolute[n] = absolute[r]
        elif r in place_of:
            places.append((n,) + place_of[r])
    abs_names = set(absolute) | set(n for n, _, _ in places)
    key = os.path.join(out, "abs_msvc_names.txt")
    text = "\n".join(sorted(abs_names)) + "\n"
    fresh = not os.path.exists(key) or open(key).read() != text
    if fresh:
        with open(key, "w") as f:
            f.write(text)
    game = list(game)
    for i, o in enumerate(game):
        o2 = o[:-2] + ".msvc.o"
        if fresh or not os.path.exists(o2) or os.path.getmtime(o2) < os.path.getmtime(o) or \
                os.path.getmtime(o2) < os.path.getmtime(__file__):
            cmd = [OBJCOPY, "--redefine-sym", "memcpy=port_game_memcpy", "--redefine-sym", "_itoa=port_game_itoa"]
            if os.path.basename(o).startswith("src__modules__"):
                cmd += ["--strip-symbol=__rl_init", "--strip-symbol=__rl_fini"]
            subprocess.run(cmd + [o, o2], check=True)
            coff_rebase_abs(o2, abs_names, IMAGE_BASE)
        game[i] = o2
    MSVC["objs"] = dict((os.path.basename(o), o) for o in game)   # (rl_sites: the objects' own lines)
    known = {}
    for npass in range(4):
        s = os.path.join(out, "abs_msvc.s")
        with open(s, "w") as f:
            # (link.exe takes an absolute symbol's value as relative to the image base, as Blast Decorps'
            # gensyms.py linkcoff writes them)
            f.write("# generated by port/tools/stage2.py --msvc: abs.ld's absolute names and places, image-relative\n")
            for n, v in sorted(absolute.items()):
                f.write(".globl %s\n%s = 0x%X\n" % (n, n, (v - IMAGE_BASE) & 0xFFFFFFFF))
            for n, t, v in places:
                f.write(".globl %s\n%s = 0x%X\n" % (n, n, (known.get(resolve(t), IMAGE_BASE) + v - IMAGE_BASE) & 0xFFFFFFFF))
        so = os.path.join(out, "abs_msvc.o")
        p = subprocess.run([s1.CLANG, "--target=" + TARGET, "-c", s, "-o", so], capture_output=True, text=True)
        if p.returncode:
            return p
        cmd = [MSVC["link"], "/NOLOGO", "/OUT:" + winpath(exe), "/MACHINE:X64", "/SUBSYSTEM:CONSOLE",
               "/BASE:0x40000000", "/FIXED", "/DYNAMICBASE:NO", "/HIGHENTROPYVA:NO", "/INCREMENTAL:NO",
               "/OPT:NOREF", "/OPT:NOICF", "/DEBUG", "/PDB:" + winpath(exe[:-4] + ".pdb"), "/MAP:" + winpath(mapfile),
               "/IGNORE:4078", "/IGNORE:4217", "/IGNORE:4286"]
        cmd += ["/LIBPATH:" + winpath(d) for d in MSVC["lib"]]
        lrsp = os.path.join(out, "link_msvc.rsp")
        with open(lrsp, "w") as f:
            for n in sorted(aliases):
                r = resolve(n)
                if n in absolute or any(n == x[0] for x in places):
                    continue
                f.write("/ALTERNATENAME:%s=%s\n" % (n, r))
            for o in list(game) + [so] + list(host) + MSVC_LIBS:
                f.write('"%s"\n' % (winpath(o) if o.endswith(".o") else o))
        p = subprocess.run(cmd + ["@" + winpath(lrsp)], capture_output=True, text=True, cwd=out)
        res = subprocess.CompletedProcess(cmd, p.returncode, p.stdout, p.stdout + p.stderr)
        if p.returncode == 0:
            os.chmod(exe, 0o755)   # (link.exe's file has no execute bit for WSL)
        if p.returncode or not places:
            return res
        pub = dict((x[0], x[1]) for x in msvc_symbols(mapfile))
        new = dict((resolve(t), pub.get(resolve(t), 0)) for _, t, _ in places)
        if new == known:
            return res
        known = new
    res.stderr += "\nstage2: the places in other objects' variables kept moving between links\n"
    res.returncode = 1
    return res


MAP_SYM = re.compile(r"^\s*([0-9a-fA-F]{4}):([0-9a-fA-F]{8})\s+(\S+)\s+([0-9a-fA-F]{16})\s+(?:f\s+)?(?:i\s+)?(\S+)\s*$")
MAP_GROUP = re.compile(r"^\s*([0-9a-fA-F]{4}):([0-9a-fA-F]{8})\s+([0-9a-fA-F]{8})H\s+(\S+)\s+(\w+)\s*$")


def msvc_symbols(mapfile):
    """[(name, address, object, section group)] from link.exe's map (public and static symbols)"""
    groups, res = [], []
    with open(mapfile, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = MAP_GROUP.match(line)
            if m:
                groups.append((int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16), m.group(4)))
                continue
            m = MAP_SYM.match(line)
            if m:
                sec, off = int(m.group(1), 16), int(m.group(2), 16)
                g = next((x[3] for x in groups if x[0] == sec and x[1] <= off < x[1] + max(x[2], 1)), "")
                res.append((m.group(3), int(m.group(4), 16), m.group(5), g))
    return res


def msvc_publics(mapfile):
    """{name: address} from link.exe's map"""
    res = {}
    for n, a, _, _ in msvc_symbols(mapfile):
        res.setdefault(n, a)
    return res


def check_state_layout_msvc(mapfile, host_objs):
    """check_state_layout for link.exe's map, by symbols: every symbol of the game's objects in .data, .bss or the
    sorted .data$jfg* sections lies between that kind's markers, every host object's and .data$zzhost's outside"""
    syms = msvc_symbols(mapfile)
    at = dict((n, a) for n, a, _, _ in syms)
    marks = {}
    for kind, a, z in ((".data", "port_state_data_a", "port_state_data_z"), (".bss", "port_state_bss_a",
                                                                          "port_state_bss_z"),
                       (".sorted", "port_state_sorted_a", "port_state_sorted_z")):
        if a not in at or z not in at:
            return ["the state markers are missing from the map (%s, %s)" % (a, z)]
        marks[kind] = (at[a], at[z])
    hosts = set(os.path.basename(o) for o in host_objs)
    problems = []
    for n, a, obj, g in syms:
        kind = ".sorted" if g.startswith(".data$jfg") else ".data" if g == ".data" else ".bss" if g == ".bss" else None
        host_only = g.startswith(".data$zzhost") or obj in hosts
        if not obj.endswith(".o") or n.startswith("port_state_"):
            continue
        if kind is None and not host_only:
            continue
        inside = any(lo <= a < hi for lo, hi in marks.values())
        if inside == host_only:
            problems.append("%s (%s, %s at 0x%X) is %s the state markers" % (n, obj, g, a,
                                                                           "inside" if inside else "outside"))
    return problems


def name_addrs(exe, text):
    """addr2line for every 0x4XXXXXXX address in the run's output"""
    addrs = sorted(set(int(x, 16) for x in re.findall(r"0x(4[0-9A-Fa-f]{7})\b", text)))
    lines = []
    for a in addrs[:60]:
        q = subprocess.run([ADDR2LINE, "-f", "-e", exe, "0x%x" % (a - 1)], capture_output=True, text=True)
        p = q.stdout.split("\n")
        lines.append("  0x%08X %s %s" % (a, p[0] if p else "?", os.path.relpath(p[1]) if len(p) > 1 and p[1] else ""))
    return lines


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", default="build/port/stage2")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--run", action="store_true")
    ap.add_argument("--timeout", type=int, default=120)
    ap.add_argument("--rom", default="baserom.us.z64")
    ap.add_argument("--clean", action="store_true", help="recompile everything")
    ap.add_argument("--ssp", action="store_true",
                    help="a diagnostic build (default folder build/port/stage2ssp): the game's C with stack canaries, "
                         "so a function that writes past its own frame is named when it returns")
    ap.add_argument("--x64", action="store_true",
                    help="stage 5 (docs/port.md): the x86_64 exe (default folder build/port/stage2x64): the game C from "
                         "src64.py's marked copies, through llfix64.py")
    ap.add_argument("--fix-ub", action="store_true",
                    help="build the host twins of the game code whose result on the N64 depends on its own stack "
                         "frame (PORT_FIX_UB; docs/port.md, Stage 5): ROM-faithful, but the runner's scenario inputs "
                         "and pictures were made without them (give --out a folder of its own)")
    ap.add_argument("--msvc", action="store_true",
                    help="stage 5 (docs/port.md): the x86_64 exe linked by MSVC's link.exe with MSVC's C runtime "
                         "(default folder build/port/stage2msvc; implies --x64)")
    ap.add_argument("args", nargs="*", help="arguments for the exe (after --)")
    args = ap.parse_args()
    out = args.out
    if args.msvc:
        args.x64 = True
        use_msvc()
        if out == ap.get_default("out"):
            out = "build/port/stage2msvc"
    if args.x64:
        use_x64()
        if MSVC:
            use_msvc()   # (its host flags over use_x64's)
        if out == ap.get_default("out"):
            out = "build/port/stage2x64"
        r = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "src64.py"),
                            "--out", SRC64, "--jobs", str(max(args.jobs, 4))], capture_output=True, text=True)
        print(r.stdout.strip())
        if r.returncode:
            sys.exit("stage2: src64.py failed:\n" + r.stderr[-3000:])
    game_flags = list(COMMON) + NO_COMMON
    if args.ssp:
        if out == ap.get_default("out"):
            out = "build/port/stage2ssp"
        game_flags += ["-fstack-protector-all"]
    if args.fix_ub:
        game_flags += ["-DPORT_FIX_UB"]
    os.makedirs(os.path.join(out, "obj"), exist_ok=True)
    if not os.path.exists("build/jfg.us.elf"):
        sys.exit("stage2: build/jfg.us.elf is missing: run `make` first")

    # 1. compile
    jobs = []
    weak_hdr = {}
    os.makedirs(os.path.join(out, "weak"), exist_ok=True)
    for src, names in WEAK.items():
        h = os.path.join(out, "weak", os.path.basename(src)[:-2] + ".h")
        text = "/* generated by port/tools/stage2.py: the platform layer replaces these */\n" + \
            "".join("#pragma weak %s\n" % n for n in names)
        if not os.path.exists(h) or open(h).read() != text:
            with open(h, "w") as f:
                f.write(text)
        weak_hdr[src] = h
    n_static_alias = 0
    for src in sorted(glob.glob("src/modules/m*.c")):
        lines = static_rl_aliases(src)
        if not lines or src in weak_hdr:
            continue
        h = os.path.join(out, "weak", os.path.basename(src)[:-2] + ".h")
        text = "/* generated by port/tools/stage2.py: rl_ names of this file's static functions */\n" + "".join(lines)
        if not os.path.exists(h) or open(h).read() != text:
            with open(h, "w") as f:
                f.write(text)
        weak_hdr[src] = h
        n_static_alias += len(lines)
    # modules: no common symbols, so all of a module's C data is in its object's .data and .bss (module_data_c);
    # the flags file makes a change of these flags recompile the modules
    mod_flags = os.path.join(out, "weak", "module_flags.txt")
    if not os.path.exists(mod_flags) or open(mod_flags).read() != " ".join(MODULE_FLAGS):
        with open(mod_flags, "w") as f:
            f.write(" ".join(MODULE_FLAGS))
    # every compile's flags in one file that each object depends on: a change of flags (stage 1's COMMON or
    # FP_FLAGS, these) recompiles everything, not only the files whose source changed
    all_flags = os.path.join(out, "weak", "game_flags.txt")
    text = "\n".join(" ".join(f) for f in (game_flags, HOST_CFLAGS, PLAT_FLAGS)) + "\n"
    if not os.path.exists(all_flags) or open(all_flags).read() != text:
        with open(all_flags, "w") as f:
            f.write(text)
    if X64:
        import src64

        def inc_of(inc):
            return src64.inc64(inc, SRC64)
    else:
        def inc_of(inc):
            return inc
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
        for gname, files, inc in s1.groups():
            for p in files:
                extra, deps = ([], ()) if p not in weak_hdr else (["-include", weak_hdr[p]], (weak_hdr[p],))
                if gname == "modules":
                    extra, deps = extra + MODULE_FLAGS, deps + (mod_flags,)
                if X64:   # (the objects come from llfix64.py's IR)
                    deps = deps + ("port/tools/llfix64.py",)
                jobs.append((gname, ex.submit(compile_cached, out, p, [s1.CLANG] + game_flags + inc_of(inc) + extra,
                                              args.clean, deps + (all_flags,),
                                              os.path.join(SRC64, p) if X64 else None, X64)))
        for p in sorted(glob.glob("port/platform/*.c")) + sorted(glob.glob("port/game/*.c")):
            ir = False
            # (audio_hostio.c: the audio's files and sound, stage 4; lockstep.c: the lockstep check's RAM traces, stage 5)
            if is_host_file(p):
                flags = [s1.CLANG] + HOST_CFLAGS
            else:
                flags = [s1.CLANG] + COMMON + inc_of(s1.GAME_INC) + PLAT_FLAGS
                flags = [x for x in flags if x != "-w"]
                ir = X64
            src = os.path.join(SRC64, p) if X64 and p.startswith("port/game/") else None
            jobs.append(("platform", ex.submit(compile_cached, out, p, flags, True, (), src, ir)))
        res = [(g, j.result()) for g, j in jobs]
    objs, plat, failed, mod_objs, mod_num = [], [], [], {}, {}
    with open(os.path.join(out, "compile.txt"), "w") as f:
        for g, (path, o, status, err) in res:
            f.write("== %s %s %s\n%s" % (g, path, status, err))
            if status == "fail":
                failed.append(path)
                print("  FAILED: %s\n%s" % (path, err[:3000]))
            elif g == "platform":
                plat.append(o)
            elif g == "modules":
                o, mod_objs[path] = module_data_c(o, path)
                mod_num[o] = int(os.path.basename(path)[1:-2])
                objs.append(o)
            else:
                objs.append(o)
    cnt = collections.Counter(g for g, _ in res)
    print("compile: %d files (%s), %d recompiled, %d failed" % (
        len(res), ", ".join("%s %d" % kv for kv in cnt.items()),
        len([1 for _, r in res if r[2] == "ok"]), len(failed)))
    if failed:
        sys.exit(1)
    if X64:   # (the x86_64 build's assembly: the fiber switch, the TEB, the trap; round 147)
        plat.append(asm_obj("port/platform/host_x64.masm", s1.objname(out, "port/platform/host_x64.c")))
        if MSVC:   # (libgcc's ___chkstk_ms, for the mingw-triple objects)
            plat.append(asm_obj("port/platform/host_msvc.masm", s1.objname(out, "port/platform/host_msvc.c")))
    print("static aliases: %d rl_ names of module statics" % n_static_alias)

    # 2. the platform's definitions win
    plat_names = set()
    for o in plat:
        plat_names |= nm_defined(o)
    renamed, objs2 = collections.Counter(), []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
        defs = list(ex.map(nm_defined, objs))
    weak_objs = {s1.objname(out, src): set(names) for src, names in WEAK.items()}
    for o, d in zip(objs, defs):
        hit = sorted((d & plat_names) - weak_objs.get(o, set()))
        if not hit:
            objs2.append(o)
            continue
        ro = o[:-2] + ".port.o"
        cmd = [OBJCOPY]
        for n in hit:
            cmd += ["--redefine-sym", "%s%s=%sport_orig_%s" % (PFX, n, PFX, n)]
            renamed[n] += 1
        subprocess.run(cmd + [o, ro], check=True)
        objs2.append(ro)
    print("platform: %d names; replaced in the game's objects: %s" % (len(plat_names), " ".join(sorted(renamed))))
    defined = set()
    for d in defs:
        defined |= d
    objs2, guards = module_guards(out, objs, objs2, mod_num, defined, args.jobs)
    print("guards: %d module functions called from other modules (their module installed first)" % len(guards))

    # 3. probe link and stubs
    native = set()
    for d in defs:
        native |= d
    native = (native - set(renamed)) | plat_names
    p = link(out, objs2 + plat, [])
    with open(os.path.join(out, "probe_link.txt"), "w") as f:
        f.write(p.stderr)
    # (ld prints C names: the i686 underscore already taken off; image_tab.c comes later)
    missing = set(n for n in s1.UNDEF.findall(p.stderr) if not n.startswith(("port_img_", "port_pi_", "port_rl_", "port_assets_",
                                                                         "port_entry_", "port_mod_", "port_guard_",
                                                                         "port_state_")))
    msvc_host = [o for o in plat if MSVC and is_host_file(o[:-2].replace("__", "/") + ".c")]
    if msvc_host:
        # (--msvc: what only the MSVC-compiled host files need is MSVC's runtime's, not a stub's: mingw's probe
        # link can't see it)
        host_undef = set()
        for o in msvc_host:
            host_undef |= nm_undefined(o)
        with concurrent.futures.ThreadPoolExecutor(args.jobs) as ex:
            game_undef = set().union(*ex.map(nm_undefined, [o for o in objs2 + plat if o not in msvc_host]))
        missing -= host_undef - game_undef
    multi = sorted(set(s1.MULTI.findall(p.stderr)))
    print("probe link: %d names undefined, %d defined twice" % (len(missing), len(multi)))
    for m in multi[:20]:
        print("  multiple definition: " + m)
    elf = Elf("build/jfg.us.elf")
    by_name, _ = elf_syms(elf)

    def sym(n, default):
        return by_name[n]["value"] if n in by_name else default

    text_end = sym("main_TEXT_END", 0x800A0660)
    img_lo, img_hi = sym("main_DATA_START", 0x800A0660), sym("main_RODATA_END", 0x800B0B50)
    data_end = sym("main_BSS_END", 0x80106000)
    dec = resolve(out, missing, native, elf, s1.read_modmap("build/runlink/modules.map"), text_end, img_hi)
    kinds = collections.Counter(d[0] for d in dec.values())
    print("stubs: " + ", ".join("%s %d" % kv for kv in sorted(kinds.items())))
    with open(os.path.join(out, "stubs.txt"), "w") as f:
        for name, d in dec.items():
            f.write("%-32s %s\n" % (name, " ".join(str(x) for x in d)))

    # 4. image tables
    poses = pose_overrides(elf, img_lo, img_hi)
    WIDTH_OVERRIDES.update(poses)
    print("poses: %d tables and points given their record widths" % len(poses))
    sounds = anim_sound_overrides(elf, img_lo, img_hi)
    WIDTH_OVERRIDES.update(sounds)
    print("animation sounds: %d lists and event arrays given their record widths" % len(sounds))
    runs, stats, wmap = image_widths(elf, img_lo, img_hi, text_end, os.path.join(out, "widths.txt"))
    native_final = native | set(n for n, d in dec.items() if d[0] in ("trap", "array"))
    ptrs = image_pointers(elf, img_lo, img_hi, text_end, data_end, native_final, wmap)
    pi = []
    for lo_n, hi_n, widths, what in PI_TABLES:
        if lo_n in by_name and hi_n in by_name:
            pi.append((by_name[lo_n]["value"], by_name[hi_n]["value"], widths, what))
        else:
            print("  (no %s in the ELF: its PI swap is left out)" % lo_n)
    pi.extend(PI_ROM_WORDS)
    mods = module_blobs(dec, s1.read_modmap("build/runlink/modules.map"))
    write_image_tab(out, img_lo, img_hi, runs, ptrs, pi, mods,
                    (sym("runlink_modules_ROM_START", 0), sym("runlink_symtab_ROM_START", 0)))
    print("modules: %d with data still in assembly (filled from the ROM at install), %d runs not words" % (
        len(mods[0]), len(mods[1])))
    print("image: main data 0x%08X-0x%08X: %d accesses from main's text, %d from modules; %d symbols guessed as words, "
          "%d strings, %d conflicts; %d runs not words; %d pointers to host objects (%s/widths.txt)" % (
              (img_lo, img_hi) + stats + (len(runs), len(ptrs), out)))

    def gen_obj(c):
        o = os.path.join(out, c[:-2] + ".o")
        p = subprocess.run([s1.CLANG, "--target=" + TARGET, "-c", "-O1", "-g", "-w", "-fno-builtin"] + s1.FP_FLAGS +
                           [os.path.join(out, c), "-o", o], capture_output=True, text=True)
        if p.returncode:
            sys.exit("stage2: %s: %s" % (c, p.stderr[:4000]))
        return o

    # 5. link: once with no call sites, then with the sites the first exe has (the table is data
    # only, after the code: the code's addresses don't move; checked)
    fns = module_functions(native_final)
    write_rl_tab(out, [], fns)
    write_entry_tab(out, {})
    cdata = sorted(os.path.basename(p)[1:-2] for p, has in mod_objs.items() if has)
    write_mod_data(out, cdata)
    print("module data in C: %d modules (put back at each install)" % len(cdata))
    write_state_marks(out)
    gen = [gen_obj(c) for c in ("stubs.c", "image_tab.c", "rl_tab.c", "entry_tab.c", "mod_data.c", "guards.c")]
    if X64:
        gen.append(asm_obj(os.path.join(out, "guards.asm"), os.path.join(out, "guards_asm.o")))
    marks = [gen_obj(c) for c in ("state_a.c", "state_z.c")]
    host_obj = [o for o in plat if o.endswith("host.o")]
    rest = [o for o in plat if o not in host_obj]
    mapfile = os.path.join(out, "jfg_stage2.map")
    exe = os.path.join(out, "jfg_stage2.exe")
    for npass in (1, 2):
        # (the order: the state markers around everything a saved state copies, host.c after them)
        p = link(out, marks[:1] + objs2 + rest + gen + marks[1:] + host_obj, [os.path.join(out, "abs.ld")], mapfile,
                 msvc_host)
        with open(os.path.join(out, "link.txt"), "w") as f:
            f.write(p.stderr)
        if p.returncode:
            print("link: FAILED (%s)" % os.path.join(out, "link.txt"))
            print("\n".join(p.stderr.splitlines()[:30]))
            sys.exit(1)
        if npass == 1:
            if not os.path.exists(args.rom):
                print("rl: no ROM (%s): main's module calls stay unresolved" % args.rom)
                break
            lines, problems = rl_lines(args.rom)
            sites, unknown = rl_sites(exe, lines)
            calls1 = trap_calls(exe)
            words = rl_words(args.rom)
            write_rl_tab(out, sites, fns, words)
            print("rl: %d of main's data words point into modules" % len(words))
            gen[2] = gen_obj("rl_tab.c")
            layouts = entry_layouts(lines, fns)
            write_entry_tab(out, layouts)
            gen[3] = gen_obj("entry_tab.c")
            print("entries: %d behaviours' level entry views (%d with fields past the common start)" % (
                len(layouts), len([1 for _, a in layouts.values() if any(o >= 0xA for o in a)])))
            print("rl: %d module functions with C; %d of %d main call sites matched to the ROM's imports "
                  "(%d unmatched, %d C bodies whose counts differ)" % (len(fns), len(sites), len(calls1),
                                                                      len(unknown), len(problems)))
            with open(os.path.join(out, "rl_sites.txt"), "w") as f:
                f.write("\n".join(["unmatched " + u for u in unknown] + ["count " + x for x in problems]) + "\n")
        elif trap_calls(exe) != calls1:
            sys.exit("stage2: the call sites moved between the two links")
    if msvc_host:
        problems = check_state_layout_msvc(mapfile, msvc_host)
    else:
        problems = check_state_layout(mapfile, host_obj[0] if host_obj else "")
    for pr in problems[:20]:
        print("  state layout: " + pr)
    if problems:
        sys.exit("stage2: %d objects' data would be missed by a saved state, or taken in by one (see above)" %
                 len(problems))
    print("state: the saved data lies between the markers (%s)" % os.path.basename(mapfile))
    print("link: %s (%d bytes)" % (exe, os.path.getsize(exe)))

    # 6. run
    if args.run:
        rom = subprocess.run(["wslpath", "-w", os.path.realpath(args.rom)], capture_output=True,
                             text=True).stdout.strip() or args.rom
        try:
            r = subprocess.run(["timeout", str(args.timeout), "./" + exe, rom] + args.args,
                               capture_output=True, text=True, timeout=args.timeout + 30)
            text, rc = r.stdout + r.stderr, r.returncode
        except subprocess.TimeoutExpired:
            text, rc = "(timed out)\n", -1
        with open(os.path.join(out, "run.txt"), "w") as f:
            f.write(text)
            f.write("\n".join(name_addrs(exe, text)) + "\n")
        lines = text.splitlines()
        print("run: exit %d (%d lines, %s)" % (rc, len(lines), os.path.join(out, "run.txt")))
        print("\n".join(lines[-25:]))
        print("\n".join(name_addrs(exe, "\n".join(lines[-25:]))))


if __name__ == "__main__":
    main()
