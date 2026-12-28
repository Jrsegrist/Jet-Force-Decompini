*For contributors: the plan for a native Windows build of Jet Force Gemini from this decompilation, and where it stands.*

# The native port

The goal is a working C version of the game, built natively for Windows, done the way the Blast
Corps port was (github.com/Jrsegrist/Blast-Decorps, `blastcorps/port`, MIT, by the same author; its
platform layer, renderer integration and tools are the starting point, with credit). The matching
ROM build is separate and stays byte-identical: nothing under `port/` is part of it.

## Decisions (the same as Blast Corps')

- Licence: MIT for the port's own code; no GPL dependencies.
- Renderer: RT64 (MIT).
- One build: MSVC x64 through CMake. A clang build may exist only as an automatic check.
- Memory: N64 RAM mapped at 0x80000000 in the process; N64 data keeps its N64 layout.
- Assets: read from the user's own ROM at run time; no game data in the repository or binaries.
- Behaviour: exact original behaviour first; higher frame rates, widescreen and the like later, as
  options.
- Saves: in the N64 formats (FlashRAM, Controller Pak), so they interchange with emulators.

The game code is compiled from the NON_MATCHING bodies (`-DNON_MATCHING`).

## Runlink modules

Most game code is in the 157 runlink modules ([runlink.md](runlink.md)), which the game loads into its
heap, relocates and unloads at run time; a call into a module that isn't loaded goes to a trap that
loads it first. The port links every module's C into the executable and keeps the game's loader
logic for its bookkeeping: the same heap blocks, slots, unload timers, init and shutdown calls and
failure paths, with installing a module meaning "restore its data, clear its bss, mark it loaded"
instead of copying and relocating MIPS code. Calls from the main segment, which the C spells as calls
to the trap (`func_80054530`), get their real target through a source annotation that expands to the
trap in the matching build; calls between modules go through generated guards so they still load
their module. Module sections still in assembly are read from the ROM when the module is installed.

## Copy-protection and boot checks

None of them reads module code or data in RAM as a checksum or compare, so linking the modules in
needs nothing special for them. What each reads, which the platform layer must supply as the N64
would:

- the cartridge through the PI: modules 71 and 98 DMA 16 bytes of the ROM's boot area with
  `dmacopy` and compare two words (read natively, so the port's PI swaps those bytes as words; module 71's
  failure swaps a level's textures for the wrong ones); 111 and 133 read one cartridge word with `IO_READ` at
  `osRomBase | offset` (callers in 12D50.c and 76C20.c);
- the PIF over the SI: module 45 sends the CIC-6105 challenge (module 36's 16-byte key, its own C
  data) and reads back the response into main's bss (`D_800FD7A8`), which 2BAA0.c and module 16
  check later;
- RDRAM words that the boot code leaves behind, through KSEG1 (0xA0000000 + physical): module 156
  and `drm_check_rdram_a`/`_b` (84DA0.c, called first thing in `thread3_main`, which also clears
  them); the port must seed these words and map KSEG1 onto the same memory;
- module 144 always passes; `osCicId` and `osTvType` (NTSC) must read as on the N64.

What the game expects back from the CIC-6105 challenge, from its C: module 45 copies the 16 bytes
at PIF RAM 0x30 into `D_800FD7A8`; module 16 compares its halfword at +4 with 0xDB4F, and 2BAA0.c
(`func_80037550`) its halfword at +0xC with 0xE773 (big-endian halfwords: bytes DB 4F and E7 73).
The published documentation describes the command but not the CIC's algorithm (Round 82), so by the
user's decision (Round 83) the port's PIF model answers with exactly the bytes those two checks read:
DB 4F at 0x34 and E7 73 at 0x3C of PIF RAM, the other response bytes zero (unknown, and never checked
by the game). No CIC algorithm is implemented. The PIF clears only the status byte 0x3F after a
command. Those two compares read the bytes as halfwords, so on a little-endian host they need a
byte-order-neutral spelling as well (src/ fixes in Round 83); the run's report evaluates both checks
byte by byte.

One boot step does change code in RAM: `code_patch_addiu_666` (45750.c, from `init_game`) rewrites
an `addiu rt, zero, 0x666` in each of the allocator functions in memory.c (the table at
0x800A3360) into `move rt, ra`. With the patch, `mempool_alloc_safe`, `mempool_alloc` and
`mempool_alloc_fixed` pass their return address to `runlink_symbol_nearest`, and the heap slot's
colour tag becomes the caller's module and offset (`module << 24 | offset`, module 0 for main);
`mempool_free`'s copy only fills a local. So no code is read as data, but heap metadata depends on
the N64 address of every allocating call site, in main and in the modules. Under option A the
callers are native code: the port needs each allocating call site's N64 identity (an annotation
like RL_CALL, or a table from the matching build) to give the same tags, wherever the tags are
read.

## Stages

0. Audit and a compile census: `port/tools/spike_census.py OUTDIR` compiles every game, module and
   ultralib wrapper file with clang 18 for x86_64 and i686 Windows (syntax only, or `--objects` for
   the undefined-symbol census) and counts the diagnostics by kind. Output goes to OUTDIR, outside
   the repository.
1. A headless clang link of all objects against generated stubs, booting to the first stub:
   `port/tools/stage1.py --run` ([port/README.md](../port/README.md)). All 346 files compile and
   link (four of them, until their src/ fixes land, with the known type errors as warnings); the
   exe maps RDRAM, enters `mainproc` and stops at its first stub, `__osGetSR` (libultra assembly,
   called by `osInitialize`). Run on past the stubs, the next stop is a fault on the first
   hardware register read (SI status, 0xA4800018): the platform layer's work.
   `port/tools/rl_calls.py` lists each main-segment module call with its target from the ROM's
   import table (output stays local).
2. The platform layer (threads, virtual clock, PI from the ROM, SI, VI, audio and graphics tasks),
   main's data image from the ROM, byte order by type, the module system: headless to the title
   screen, compared with an emulator. **Stage 2a** (`port/tools/stage2.py --run`, see
   [port/README.md](../port/README.md)): a 32-bit headless build (N64 layout, so main's data image
   needs only its byte order) with Blast Corps' platform layer adapted, main's data image loaded
   from the user's ROM with byte order from the original code's access widths, the boot checks fed
   N64 values, and the module trap and loader bookkeeping of option A. The boot runs through
   `osInitialize`, the thread start-up, the scheduler, `init_game` (memory, video, PI, graphics
   set-up, the module tables), the first module install (36, the start-up module), the controller
   wait and the CIC check module, and the game systems' set-up. **Stage 2b** adds the load layer
   (`port/platform/assets.c`): every asset the boot reads has a schema written from the C that
   reads it, applied to each DMA from the ROM and to each inflated asset, so the game's records
   arrive in host byte order by type (the sound banks included: the audio manager runs, its tasks
   dropped). The start-up module finishes and the main loop sends its graphics tasks (the first at
   retrace 40); the boot then goes on into the first level load (the level header and model,
   textures, sprites). Assets no schema covers yet are listed by the run. **Stage 2c** adds the
   object system's assets (object maps, whose entries take each behaviour's view of its entry from
   its init function's C; object headers; object models; animations; the sequence commands), the
   fonts and glyphs, screen images, movies, the troop body descriptions and the music sequences'
   headers, the CIC answer, and keeps each of main's module call sites a separate host call. The
   first level (the intro) loads fully and its objects spawn; the main loop then stops at its first
   frame in `func_8001448C` (12D50.c), which is still assembly (its .rodata string holds a
   ROM-only name). With that one function stubbed (`--stubs`, a survey only) the run goes on for
   3600 retraces: the intro's frames, then the next level (the title menu) loads at retrace 1003.
3. The MSVC CMake build, RT64 with the game's graphics microcode, window and input. **Stage 3a** (a
   window, [port/README.md](../port/README.md)): `jfg_stage2.exe --window` loads `jfg_live.dll`, which
   opens an SDL2 window and hands every graphics task to RT64; the game still runs in the platform's
   virtual time, paced to 60 retraces a second. **The build choice:** the game stays in the 32-bit
   clang/mingw build of stage 2 (N64 layout, 4-byte pointers), and the window, input and RT64 are a
   32-bit DLL built with **MSVC for Win32** (`port/live/CMakeLists.txt`, driven from WSL by
   `port/tools/live_build.sh` as Blast Corps' `msvc_build.sh` does). The two meet only at a small C
   interface (`port/live/jfg_live.h`). Blast Corps' 32-bit RT64 build was mingw's, but it needed
   Microsoft's DirectX-Headers and the Linux DXC as extra downloads; Visual Studio (already installed
   for Blast Corps) has the Windows SDK's D3D12 headers, and only the RT64, DXC and SDL2 versions the
   Blast Corps port pins are fetched. RT64 needed `_WIN64` tests widened to `_WIN32` and the x86
   libraries chosen (patches 0001/0002). The one MSVC x64 build comes after the N64-pointer marks.
   **The microcode:** the game's is Rare's F3DDKR (Diddy Kong Racing's family), which RT64 does not
   know; patch 0004 adds a handler written from the game's C (the commands its display-list code
   builds; DKR's `f3ddkr.h` macros), and the DLL chooses it by name, since the microcode's bytes are
   never in the port's memory.
   **Stage 3b** (the picture, and past the title): the text was garbled because the font code table
   (read only through a local) was swapped as words by the data image, so it now has its width by hand;
   the title's art was drawn by the game but dropped by RT64, which inverts its projection and was
   handed the game's orthographic camera, a singular matrix (no z), so the handler gives RT64 an
   invertible stand-in; F3DDKR's 0x02 (the texture offsets of animated textures) is in; lights and
   `G_LINE3D` stay no-ops, as the game never uses them. The PIF now answers the buttons in the
   byte order libultra reads them, and `--input FILE` scripts controller 1: a scripted run goes
   through the title into its three choices and on to the next screen's load, where it stops at the
   first function with no C (`func_8000CC64`, the object draw dispatch).
   **Stage 3c** (from the menus into the first level): the bar on top of the menu font's 'L' was RT64's,
   not the game's: the glyph's image, its cache entry and its rectangle are right, and the game's own
   framebuffer (read back from RDRAM) shows a plain 'L'. At a window scale of 3, RT64's default 2D mode
   (1:1 texture rectangles sampled on the native pixel grid) put each glyph's top sub-row one native row
   above its first texel row, where the tile wraps into TMEM the glyph doesn't use; glyphs whose first
   row is row 0 (all of that font) got a bar. The DLL now asks RT64 to upscale texture rectangles too.
   Asset 0x2D (the per-model blocks `model_asset_block_load` reads) is one s8 per animation and bone
   (`func_8003D21C` copies them into the bones), so bytes. The name-entry screen's "one glyph repeated"
   is the game's behaviour: the keyboard's cursor starts on its first key and the scripted run pressed
   A without moving it. With `func_8000CC64` in, a scripted run (PLAY, game 1, the keyboard's end key)
   goes with no stub and no fault through the intro cutscene into the first level and runs there to
   retrace 6000. Two port bugs were in the way. First, object models' environment-map stream (model
   offset 0x70, read natively by 235E0.c `func_8002333C`) was left as bytes, so its s16 offsets were
   read byte-swapped and the texture coordinates were written over other memory (a path's node links,
   which then faulted in m047). The stream now has a schema. Second, the level load busy-waits with
   `osRecvMesg(..., OS_MESG_NOBLOCK)` (audio.c `func_80000B80`) for a message that only a retrace's
   work sends. Virtual time didn't pass on a poll, so the run hung; a poll now takes a little time,
   as a clock read does.
   **Stage 3d** (the first level): the level's stretched, black and misplaced-looking surfaces were the wrong
   textures, not wrong geometry. Loading a level model (m024) runs a copy-protection check (m071: 16 bytes of
   the boot code read from the cartridge, two words compared with constants); when it fails, every texture id of
   the level becomes its index, so the level is drawn with the first textures of the global table. The boot-code
   bytes were left in the ROM's byte order, so the words never matched. The PI now swaps those two 16-byte runs
   (m071's and m098's) as words, as it does the runlink and asset tables, and the ship's interior draws as it
   should. Scripted play then goes on through the opening sequence (the ship, Goldwood, the ship's corridors,
   the space flight) into the next room, to 20000 retraces with no stub, once these were fixed: main data
   records the width scan got wrong (now given as record patterns: the muzzle flash pieces and their vertices,
   the menu items' defaults, the characters' effect meshes); the data of the modules whose data is still
   assembly, which was all zeros (now read from the ROM at each install, with the image's relocations applied);
   a level entry view used outside the behaviour's init function. Two faults were matched C writing past a
   local into a word the IDO frame has to spare, which on the host was a saved register: a HitResult 4 bytes
   short of what func_80018808 writes, and the effect cone's point array one point short (src/ fixes, Round 87
   notes). `stage2.py --ssp` builds with stack canaries to find more of these.
   **Stage 3e** (shadows, the next room, module data): object shadows drew as hard black outlines. Module 4
   renders each shadow into a 64x64 8-bit texture with its own display list, matrices and viewport, which sit
   in its data still in assembly (0x1660); the width scan had seen only a byte read past that block (the copy
   count), so it was loaded as bytes, the matrices and commands came out byte-reversed, nothing was drawn into
   the textures and the main frame's texture load ran garbage commands. The block now has its widths by hand
   (`MODULE_WIDTH_OVERRIDES`), and the soft shadows draw. RT64 does write the 8-bit render target back to
   RDRAM for the game's blur. The "black room" after the space flight (module 135's character room) was not
   a framebuffer readback problem (RT64 writes the frame back, and the room's screen shows the camera's copy of
   it): the room camera reads its fog and distances from its level entry outside its init function, so they
   stayed in ROM byte order and the fog covered everything; `ENTRY_VIEWS` now gives that view (and m080's
   flyers' range). Module data in C is now put back to its initial values at every install, as the original
   loader copies the module's data again. From the character room, scripted play goes on through the Goldwood
   landing into Juno's first level (level 92, the player's module 16 loaded), with the camera following the
   stick, to retrace 18000 with no fault. On the way: each character's start level (an s16 table the code
   walks with a pointer, so the scan saw only its first element) came out byte-swapped and the game went to
   level 0x6D01; module 32's speaker table (records of halfwords, pointers and floats, read as halfwords
   throughout) gave its speakers NULL poses (`MODULE_DATA_VIEWS`: a record table and the arrays its pointers
   reach, laid out from the C structs and the module's data.s); module C that calls its own functions by
   their assembly names (`rl_m032_01D2C`) reached a place in the data blob instead of the C function; the
   weapon table (`gWeaponInfo`, bytes, s16s and floats in 0x30-byte records) had been loaded as bytes, so a new
   character's ammo was byte-swapped and the HUD's three-digit counter looped past RDRAM; assets 0x43/0x44 (the
   animation event lists) had no schema.
   **Stage 3f** (Juno under control): Juno's body wasn't drawn though her gun was. The game's CPU side was right
   (her bone matrices, their conversion, the display list); the F3DDKR handler multiplied a bone matrix (`G_MTX` with
   0x80) by the last matrix loaded without 0x80, which is any object's own matrix (slot 1, `mtx_cam_push`) as well
   as the camera's (slot 0, `cam_view_matrices_set`): only a slot-0 load is the bones' base now. With her drawn she
   lay flat: she never landed, because the characters' collision poses (2BAA0.c `PoseTarget` and `PosePointInfo`,
   main data read only through pointers, and the same records in modules 15-17's C data written as words) had
   their mask and flag bytes reversed; the main tables now get record widths from their pointers, and the module
   data needs a byte spelling on the host (a src change). Calls from one module into another now install the
   callee's module first, as the ROM's trap does: module 32 (a speaker) starts its talk in module 7, and the main loop
   only runs module 7's text box while it is loaded, so the talk never showed and the game waited (the "frozen
   picture"). Assets 0x08-0x12 (module 7's hint table, offsets and texts) and 0x04/0x05 (the subtitles) have
   schemas; module 7's plain text records read a kind byte and a 24-bit offset as one word, so they stay in the
   ROM's byte order and module 7 needs a byte-order-neutral reading (a src change). Module C calling its own static
   function by its assembly name (`rl_m061_019E0`, `rl_m067_0025C`) gets an alias, so the trap stubs are back to the
   12 libultra and RSP internals. The characters' voice sound sets (a byte count and a pointer to s16 IDs) were
   words, so the first jump after landing picked a voice for ever; they have their widths now. With the two src changes (module 7's
   text words, modules 15-17's pose bytes), scripted play then goes through the first talk, walks, jumps, fires and aims to retrace 22000 with no fault. The exe takes `--hidden` (a window kept off the screen that still saves its
   pictures), `--record FILE` (controller 1's changes in the `--input` format, for the runner's `record.bat`) and
   `--watchdog N` ([port/README.md](../port/README.md), [runner.md](runner.md)).
   **Stage 3g** (Juno's health, the water): Juno lost hit points while standing still. A hardware write
   watchpoint on her hit points (a diagnostic, not kept) found every loss in 2BAA0.c `func_80032A48`, the
   player's update, which takes 0x40 at random (about one frame in a hundred) unless module 156 says the boot
   left its word in RDRAM (0xC86E2000 at 0xA00002E8, a 6105 boot check). The port seeded only 84DA0.c's two
   words; it now seeds module 156's as well, and her health stays full. The pale, nearly opaque pool water was
   checked term by term and is what the game asks for, as far as the port can tell: the pool is a level batch
   with flag 0x4000 (12D50.c `track_texture_load`, not module 151's effect texture), whose combiner lerps the
   deep blue vertex colour towards the white primitive colour by an animated IA8 texture (two frames blended by
   the environment alpha) and takes that texture's alpha (about 0.5-0.8) over a pale sand bed, fogged. Drawn with
   each term alone (a diagnostic), the vertex colour, both texture tiles, the lerp and the bed are each right;
   only a reference picture from the hardware could say more. Scenario 06 (runner) plays Juno's first level to
   retrace 22000.
   **Stage 3h** (the first hut): the user recorded the way out of the pool basin (scenario 07); from its end, play
   goes through the next part of the level to the first tribal hut. The tan pyramids by the path are the level's own
   low-poly rocks (level geometry with its stone texture, not objects). Inside the hut a spike ran from the screen's
   corner to the middle: the HUD's message panel, sliding in, drew a triangle whose third vertex was never loaded.
   The HUD module's data (still assembly) is reached only through pointers, so it had been loaded as words, and its
   RSP vertices and triangles came out byte-reversed; the weapon panel's frame had always drawn as loose bars for the
   same reason. That block now has its widths by hand (vertices, triangles, the scope's lines, the sight's points,
   the ammo bar's boxes, the image lists).
   **Stage 3i**: the other modules whose C points the RSP at their still-assembly data (8, 18, 61, 67, 68, 69) have
   their regions' widths by hand too (from the C, checked against each data.s); in one of the opening story's
   ship scenes, module 8's green drops and their marks now draw (missing before). The window's DLL now checks every triangle
   against the vertex slots its task's G_VTX commands loaded and logs each list naming an unloaded slot; the runner
   turns a non-zero count into a warning. Its first find was in main data: the textured particles' triangles and
   shapes (m026 hands them to the particle lists), read only through pointers and so loaded as words. Out of the
   hut, north through the village, the first troop member's init crashed: module 3's func_m003_1477C takes and
   passes nothing in the ROM, leaving the object and its entry in a0/a1 for func_m003_0DF84; a host twin passes
   them on (a src fix pending). Scenario 09 reaches a closed door beyond a villager (retrace 37600).
   **Stage 3j**: calls that leave the callee reading arguments its caller never passed. `port/tools/argcheck.py`
   reads clang's AST of every game C file with the port's flags (and, with `--trap`, main's module calls against
   their targets from the ROM's import table). Three real cases, each a src fix for the lead as a whole-body
   `PORT_HOST` twin or a declaration: module 3's func_m003_0CF40 (one of the troop members' per-body updates,
   called as `update(member)`) takes nothing and calls func_m003_0C324 with nothing, so the ROM's 0C324 sees the
   member in a0; module 41's hub screen called the animation advance with no prototype in scope (speed promoted to
   double, the rate passed as an int; the ROM passes both as floats); and main's run_object_init_func never
   writes a2, so every module init it calls through the trap gets its `param` (0) as a third argument, and seven
   of them read it (module 66, 76, 80, 87, 104 and two of 136's: the flapping flyers' set-up, the pickups' drop to
   the ground, the height zones' registration among them). Module 41's fix makes the character room's scanner
   panel slide up as it should, and both it and run_object_init_func's change the game from the build the
   scenario inputs were recorded on: from about retrace 18000 on (the first talk) the recorded inputs of scenarios
   06-09 no longer lead to the same places, so those need recording again once the fixes are in.
   The troop that hung in the air by the village's closed door (behaviour 23, its three members, behaviour 24) was a
   port fault, three bit-field layouts in module 3 that the host lays out from the low bit where IDO starts at the
   top. The members' group byte: a body that does not burn sets `fireproof` in it, which on the host landed on the
   sign bit the member update tests for "inactive", so the members were never updated. The body descriptions'
   flags (gravity, aiming, burning; module 155 reads two of them through its own view) and the animation entries'
   bit-field word read the wrong bits too; host-only declarations put each field at IDO's bit (src fixes for the
   lead). With them the three drones come down and fly round the door at their own heights, and attack. The door
   (behaviour 7, group 2) opens when the troop is finished. Open: a run-copy autopilot that fires (Z) while
   turning to the nearest drone hit none before Juno died, so whether the shots should hit (aim, or a fault in the
   hits) is not known yet; and once, in the fight, the audio thread faulted on a wave table whose loop pointer
   was 1 (naudio_928E0.c alLoadParam). Module 3's still-assembly data also needed
   widths the scan can't see (its own assembly reaches the data as the section start plus an offset, its C through
   pointers): the animation part rows, the animation entries, two byte tables and the per-body sounds, given by
   range in stage2's new `MODULE_REGION_WIDTHS` (each entry states its record size: the per-body sounds were first
   given a 6-byte pattern for an 8-byte record, which misread the sound ids and is a likely cause of that audio
   fault). All five src fixes are in the tree now (the user's decision), and scenarios 07-09's inputs were made again
   on it with a run-copy waypoint autopilot along the old route: 07 keeps the user's recording up to its own part
   (read 10769) and re-makes the rest, out of the pool basin to the edge of the village; 08 goes to the hut, the King
   Bear's talk and story, and ends back in the hut at retrace 35400 (no buttons during the story: A next to the
   King Bear starts it again); 09 goes north through the village to the villager and the door and ends at 37500,
   before the drones, which now come down, attack. 06's scripted input is kept. Two full runner passes on that tree
   gave identical checkpoint pictures (34 of 34); 06-09's refs need blessing again.
   **Stage 3k** (past the door): Juno's shots did reach the drones but never hurt them. A drone's hit set has no
   collision spheres, and for such a set the hit test (7A7D0.c func_8007C2E8) reports the set itself as the
   sphere; func_8007A534 then reads the set's kind byte as the sphere's flag word, where IDO's `noLineHits` is the
   kind's 0x40 bit and the host's is its 0x02 bit, so every hit on a kind 2 set (a vertical cylinder: the drones)
   counted as passing through. A host-only reading of that bit (a src fix for the lead) lets them be shot down.
   The audio thread's fault on a wave table whose loop pointer was 1 was a write past an array: when every point
   particle set is taken (one fire effect holds all ten in the village), an emitter keeps the allocator's 0xFF,
   and switching it off (5DA60.c obj_disable_emitter) still marks set 255 as let go, one byte past the array's
   end; on the host that byte is a sound bank's wave table. The ROM has the same unchecked release; the port skips
   it for set 255 (a src fix). Found with a hardware write watchpoint (a diagnostic, not kept). The stray
   triangle at the door in scenario 09 (retrace 37300) is the level's own: one face of a small rock wedge at the
   wall's foot (its vertices shared exactly with the wedge's other faces); leaving it out opens a hole onto the
   painted backdrop. The large rainbow-coloured diamond near Juno in the fight is a drone seen from about 50 units
   (its flat wings). With both fixes, scenario 10 (a run-copy aiming autopilot, kept as plain input) shoots the
   three drones down by about retrace 37900, goes through the opened door, and the next level loads.
   **Stage 3l** (bit-field audit): IDO lays bit-fields out from the top bit of their unit, the host compilers from
   the low bit. Two views of the same bytes through bit-fields still agree on the host (each field stays in its
   byte, mirrored within it), so a bit-field is only a fault where the same storage is also reached with masks or
   shifts, where it is filled from ROM data kept in N64 order, or where another view of it was already put in
   IDO's order for the host. port/tools/bitfields.py lists every bit-field record of the C (clang's AST, the port's
   flags), whether a host-only declaration exists, and each function's reads and writes of its fields; `--overlaps`
   lists plain members of other records at a bit-field unit's offset. Five faults (src fixes, host-only declarations
   or whole-body twins): the player's aim lock (flag word 0x540) masked as `& 0xF` in 2BAA0, m014 and m053; module
   3's M003Flags4 and M003Word4, whose fields in the member's group byte disagreed with round 93's host-ordered
   M003Group (the fireproof test read `inactive`, the aiming tests and the animation pick read other aim bits);
   M003Flags8, masked in 01764 and 10600; M003Body24, a bit of the ROM body description; and module 136's troop
   init, which reads the way point's kind as `flags >> 6`. Only the M003Flags4 one changes the game the scenarios
   see: the drones above the village door fly differently from retrace 36541 and their shots now hurt Juno, so
   scenario 10's input was made again (the same run-copy aiming autopilot). Left as they are: the allocator's
   code patch (code_patch_addiu_666, above), the runlink tables (port/platform/runlink.c reads them itself) and the
   save records (stage 4). Past the door, in the forest part: two ants come at Juno on the open ground to the west
   (a run-copy aiming autopilot shoots them down), and the path leads west, north and east to a crate where a
   second troop waits. On the way the port faulted reading 0x80800008 in func_8000380C (a sound point's group
   walk): the object header's bounce settings (section 0xD0, 53C0.c BounceParams53) were left untyped by
   port/platform/assets.c, so a falling object's bounce sound 0x47 was read as 0x4700, whose spatial sound table
   entry, far past the table, gave group 51. The section is typed now (and the hit shape's x and z offsets).
   Scenario 11 (`11_forest_ants`) plays that route to retrace 47000.
   **Stage 3m** (the rest of the bit-field audit): every record the tool lists now has a verdict (the table below).
   Seven more faults, each a src fix (whole host declarations, one whole-body twin): the bounce state's
   flag byte (291B0.c's ZonePush: a zone's push cleared the host's bit 6 instead of the "at rest" 2 that 53C0.c and
   7A7D0.c test with masks, so a resting object never woke); module 155's order flags (M155Flags: since round 95 put
   module 3's view of that word, M003Flags4, in IDO's bit order on the host, its `alerted` bit no longer met module
   3's unk2, so a soldier never counted as alerted); module 155's view of the member's group byte (M155Enemy's unk7,
   the bit M003Group calls fireproof, landed on the host's `inactive`: order 8 froze the member); the troop home's
   byte 0x34 (module 136's M136Flags34 and module 3's M003Home34, read by module 3 as `& 3`); module 147's view of
   the body description's byte 0x27 (M147Gun, kept in N64 order by the load layer); module 31's view of a
   multiplayer slot's character (M031Slot, half of the u16 pair 45750.c already declares the other way round on
   the host); and module 14's test of the drone's word 0x94 with `>> 31` (a twin reads the bit-field). Only the
   M155Flags one changes the game the scenarios see: from retrace 44438 the second ant on the open ground takes
   another order, Juno's path parts by 45238, and scenario 11's input was made again (the same autopilot route).
   Juno knocked down by the crate at scenario 11's end is not one of these faults: it happens the same with and
   without them. The crate has two troops, each of one member: one on the ground beside the crate, one up in the
   trees above it. As Juno comes close to the ground one its animation changes and she is thrown back, 256 off her
   health. Whether the real game does that is not settled: when that member is shot the game's tally counts it
   with a crossed-out figure, as if it were one of the forest's people rather than an enemy, so stage 5 (an
   emulator) should check it. Scenario 12 (`12_forest_north`) leaves the ground member alone, aims at the one in the
   trees from 600,-900 (the shots don't reach it through the branches), then walks north and west through the
   forest to about 100,-1900 (retrace 46550). Past it the run-copy autopilot found no way on yet: north of there
   (z about -2150) and north and east of the crate Juno climbs the forest's edges (to a height of about 45-58) and
   sticks in the plants, and once, east of the crate (about 876,-749 at height 58), she walked off the edge and
   fell out of the world (health 0, then the game put her back at the forest's start). Whether the real game lets
   her up there is not checked yet (stage 5).
   **Stage 3n** (the forest, round 97): the knockdown by the crate was a port fault after all. The figure on the
   ground is one of the forest's people: its troop kind is in obj_id_is_special, so the member is made headless
   (M003Member word 0, IDO bit 3, the host's bit 28). 7A7D0.c reads that word as bytes in two places,
   player_spheres_push_out (PushInfo's `flags & 1`) and func_8007D168 (PairInfo7D's `unk2 & 1` and `unk3 & 8`).
   On the host those bytes held other bits, so touching the figure counted as touching an enemy: it set the
   player's byte 0x190 to 0x80, and m016's hit reaction took 256 off her health. A hardware watch on that byte
   caught the store. PushInfo and PairInfo7D are now whole host declarations in IDO's bit order (the table below).
   Now the figure reacts to Juno and she takes no damage. Runs part on scenario 11's input at retrace 45556, so
   scenarios 11 and 12 were made again (the same autopilot routes; their checkpoint times kept).
   Past scenario 12's end the way on is east to x 650, north through a passage (x 550-850) past a troop at
   841,-2400, then east along z -2950 to a closed door at 2324,-2979. On the way the port faulted in the player's
   init (reading 0x101), because a troop member had spawned a garbage object. In func_m003_07E88 each shot kind
   keeps its level entry in a block-scoped local and spawns from a pointer to it after the block. IDO's frame
   allows that, but in C the local's lifetime is over, and clang's lifetime markers let it drop kind 18's stores.
   Two fixes: stage 1 compiles with `-Xclang -disable-lifetime-markers` (on its own it changes no picture in 01-12),
   and the function has a whole-body PORT_HOST twin with every kind's entry at function scope. The twin also
   starts `entry` at NULL and spawns nothing then. The original leaves it unset for kinds 7-9, 11 and 20 up, but
   no level reaches those kinds: every animation entry's parts row is 0-38 or none, and rows 0-38 hold only
   kinds 0-6, 10 and 12-19.
   With the real kind-18 shots the troop at the passage hurts Juno. Scenario 13 (`13_forest_door`) walks that route
   to the door. Left open: the door did not open to the autopilot (aiming, shooting, walking into it). And Juno
   standing at the door is killed about 250 retraces later. A troop member on a height at 1805,300,-3110 fires a
   kind-0 shot (retrace 47556), and from retrace 47586 obj_apply_damage takes her health from 8448 to 0 in
   about 150 retraces, in many small hits. Whether one shot should do that much is not checked yet: it may be a
   port fault.
   The forest's edges are not a port fault. The banks Juno climbs are floor in the level data: their normals' y is
   0.894-0.897, against the 0.707 wall threshold, and they rise to vertical walls. A sweep log at the corner fall
   (876,-749) showed each plane test passing the same in the port's x87, in f32-per-operation and in f64. So the
   precision of the plane maths is not the cause there: she leaves past a triangle's edge. Whether the real game
   does the same is left for stage 5.
   An x87 note: stage 2 built for i686 with x87 extended precision until round 99. An SSE2 build parted from it
   early (a landing z of 1158 instead of 1133 at about retrace 15200). Stage 3p (round 99) made the switch, after
   auditing the float-to-int rounding, the transcendental helpers and the double maths.

   | verdict | records |
   | --- | --- |
   | consistent: host storage, every view a bit-field of the same layout (fine) | the player's word 0x540 (RacerFlags in 2BAA0 and m015-m017, M050-M053Flags, 53C0 MuzzleRacer, M013Player, M014Flags, M061Flags); the word at 0x620 (12D50 RacerUnk564, 2BAA0 PlayerFlags622, M095Data, M137Pack); the drone's word 0x94 (2BAA0 Flags94 and AimFlags, m014's scope flags); the collision sphere's word 0x30 (7A7D0 CollisionSphere, 2BAA0 PlayerHitSet2B, 53C0 ObjectPoint, M067Sphere, M068Joint, M143/M149ZoneFlags, 291B0 HitPart/DamageObject, the AimPart/AimTarget views); 7A7D0 SphereSet; 291B0 ZoneHitData/ZoneOwner; the troop member's word 0 and byte 6 (M003Member, the enemy views M138/M141/M146/M147/M148/M149/M151/M155Enemy, 7A7D0 CollState18, 51AD0 SpawnedState), M003Parts, M003Word10, M003Interact, M140Enemy; way points (M003Node, M154Node, 51AD0 TroopSetupPoint); the home's halfword 0x1A (M003Home, M136Kind, M143Troop, 51AD0 TroopSetupState); 44350 LevelListEntry; 4BC70 RumbleData; 51AD0 UnloadTimer; 69050 ScreenLine; 3C470 PoseData3D; 53C0 ObjectFlags53; M013Line (C data); M155Entry |
   | host-only declarations or accessors from earlier rounds | the u16 pairs (45750 CharacterData, 2BAA0 CharSave2B, M018Character, M058Player, M129Forms); m003's M003Group, M003BodyFlags, M003Anim, M003Flags4, M003Flags8, M003Word4, M003Body24; M155TroopInfo, M155Seen; M014AimLock, M053AimLock, M136AreaKind; accessors: 5DA60 GenDesc/LineDesc, M003Body's bounce, M154Kind's canOpen, MEMBER_SEEN, ENEMY_SEEN, TROOP_LEADER |
   | faults fixed in round 96 (src fixes) | 291B0 ZonePush; M155Flags (byte 3); M155Enemy (byte 7); M136Flags34 with M003Home34; M147Gun; M031Slot; m014 func_m014_00B30's `unk94 >> 31` (twin) |
   | faults fixed in round 97 (src fixes) | 7A7D0 PushInfo and PairInfo7D (byte views of the troop member's word 0: the headless bit and its neighbours) |
   | ROM tables the port reads itself, or code it doesn't run | 51AD0 ModuleReloc, RunlinkSymbol and the jump word of runlink_reloc_apply, 55130 TrapModuleReloc (port/platform/runlink.c); 45750 code_patch_addiu_666's two instruction views |
   | save records (stage 4: an N64-format save needs IDO's layout in the saved bytes) | 59060 SettingsFlags and its 55130 view VideoFlags (the saved settings at 0x6C), M031Record, M075Record |
   | no uses | ultralib's abi.h and gbi.h bit-field structs |

   **Stage 3o** (the health drain, the forest door, round 98): Juno at the forest door losing all her health to
   one shot was a port fault. The shot of the troop member on the height (1805,300,-3110) explodes into a level
   object of type 0x4B (asset 0x40, offsets in 0x3F; LevelObjectEntry_LightObj in 291B0.c). Its s16 zone size and
   time at 0x4A and 0x4E were never typed by the load layer, so they were read byte-swapped: 150 and 24 came out as
   -27136 and 6144. zone_add then got a zone that lasted 102 s at full strength, and obj_apply_damage took 255 a
   frame off her. port/platform/assets.c now types the explosion records: the entry itself (the common leaves and
   the light object's behaviour layout), its eight offsets, the s16 trigger and spawn-end arrays, the u8 spawn start
   and interval arrays, and the 0x22-byte spawn and 0x1C-byte event entries (an event's time at 0x0A). Every
   offset-derived array and entry group is checked against the record's end and skipped if it would run past
   it; none is skipped. Now a zone lasts 0.4 s with a value of 128 that decays to 0, and one hit costs Juno about
   770 of her roughly 8700 health. The opening's explosions are read right too: the picture changes at
   04's 9000 (1.8), 05's 12000 (0.2) and 19800, and 06's 15600 and 18600, where the camera shake differs and
   Juno's landing z goes from 1133 to 1142. 07-13 were made again along the same routes (the King Bear's talk starts later, so A is tapped for 1000 reads; the villager's talk by the
   village door holds Juno until about retrace 38000; the first forest ants are now aimed at from -450,-30). Each
   input cut starts with the state already held at that read. The checkpoint times moved with them.
   Retrace 46750 of the old scenario 13 (a close, broken-looking picture) is not broken geometry. The task's
   display list has 171 matrices, all ordinary. The few far vertices are the extra vertex F3DDKR's G_VTX count
   reads past each load, and no triangle uses one. The frames before it show two passage ants right at the camera,
   and 46750 is the same view with the red tint of a hit.
   The door at 2324,-2979 is a group door (behaviour 7; its group 1, locked, count 1). Troop 25 (four ants on
   the open ground, its leader at 1145,-3007) registers the door's group at the level's start
   (troop_members_number: obj_group_flag_first). When the troop's last member is gone, m003 counts the group down
   (func_m003_09840: obj_group_countdown); the count reaches 0, the door unlocks, and it rises when Juno comes to it.
   Scenario 14 (`14_forest_door_open`) fights the four ants (some also fall to the height member's explosions),
   then goes back east and through the door; the next area loads by retrace 55500.
   On another autopilot route past 13, the port faulted in free_3d_model (an object header's model count overwritten
   with a pointer). The NON_MATCHING body of func_80007C68 (the object free) tested D_8010D7A8 + 5 against 0x4F
   before obj_unlink_dependants. The symbol was named from %hi without the sign adjustment for a %lo >= 0x8000:
   the ROM forms 0x800FD7A8, the CIC answer copy, whose byte +5 is 0x4F. On the port the test always failed, so
   freed objects stayed in their troop member's prev/next list, and obj_list_insert_after later wrote into the
   reused block (a hardware watch caught the write). With the right symbol, 01-14's pictures are unchanged. A scan
   compares every D_ name in src/ and include/ whose low half is >= 0x8000 against the names the asm forms
   (port98's hiscan.py): this was the only name 0x10000 too high. The other high-half names it lists are only DKR
   names quoted in comments.

   **Stage 3p** (float maths as the N64 does it, round 99): game code is now built for SSE scalar floats, with
   every single-precision operation rounded on its own as the R4300 rounds it.
   - Flags: `FP_FLAGS` in port/tools/stage1.py (`-msse2 -mfpmath=sse -ffp-contract=off`, no fast-math) go to
     every compile of game C for the host: stage 1, and stage 2's game, module, ultralib and port/game objects,
     host.c and the generated tables. Stage 2 keeps the flags in `weak/game_flags.txt` and recompiles everything
     when they change. port_prelude.h stops the build unless `__FLT_EVAL_METHOD__` is 0. Before, stage 2 (i686)
     used x87 extended precision for all game logic; stage 1 (x86_64, headless link check only) was SSE already.
     The live DLL (MSVC, the renderer only) is unchanged (MSVC's x86 default is SSE2).
   - The game's FPU mode: osInitialize writes FCSR 0x01000800 and osCreateThread puts the same value in every
     thread's context (the exception handler restores it per thread): flush denormal results to zero (FS), the
     invalid-operation trap on (EV), round to nearest. A scan of all main and module code finds no other FCSR
     write than IDO's float-to-int idiom (`cfc1; ori 3; xori 2; ctc1; cvt.w.s; ctc1`: truncation, as C's cast)
     and its float-to-u32 form (FCSR 1 around a 2^31 test). The cvt.w.s outside the idiom (round to nearest) are
     all hand-written code: 49800 (func_80048D84, the atan func_80049C84) and 74A80's func_80074E50 in
     port/game/handwritten.c and 235E0 (round_to_s32), which round to nearest by hand (74A80's func_800743D0 has
     no host C: the port doesn't reach it). The game never changes the rounding mode otherwise. host.c sets
     MXCSR to match, in the main fiber and at every fiber's start (each fiber has its own MXCSR): FTZ on, DAZ
     off (the R4300 traps on a denormal operand
     rather than reading it as 0, and with FS no result is one), round to nearest, exceptions masked. The N64
     stops on an invalid operation (an unhandled exception); the port gets the default NaN and goes on.
   - libm: the game's sqrtf and sinf calls went to mingw-w64's libmingwex (x87 fsqrt and fsin), not the game's
     own code: nothing defined sqrtf, and ultralib's sinf object defines sinf only as a weak alias of `__sinf`,
     which a PE link answers from the library first. Now handwritten.c defines `sqrtf` (0x80097140, one
     `sqrtss`, as `sqrt.s`) and `sinf` (0x80097150, written from the assembly: the double-precision polynomial,
     with the ROM's constants read from main's data image, where they are typed as doubles). The compiled
     ultralib object can't serve: guint.h's `du` holds each double as two words in N64 order, and calling it hung
     the audio thread (osc_update -> alCents2Ratio). The link map now takes nothing from libmingwex or libm for
     game objects; libgcc gives only the 64-bit integer helpers.
   - Double maths stays double (SSE2): the game's sinf, the libc printing helpers and a few module expressions.
   - Left as is: an unsigned 32-bit int to float conversion of a value >= 2^31 rounds twice on the N64 (IDO's
     `cvt.s.w` and an add of 2^32) and once on the host. About 140 sites, many of them u8/u16 operands that can't
     reach it.
   - Proof: a run copy records the inputs and outputs (float bits) of the game's float functions on Juno's
     movement and collision path (12D50's sphere and cylinder sweeps func_800183D4 and func_80018024,
     line_clip_plane, the segment test func_8001AB84, the atan func_80049C84, sqrtf and sinf) while scenario
     06's input plays, and a script runs the ROM's own MIPS code for each call on an interpreter whose every
     single-precision operation is rounded on its own (double precision for the double operations, the FS flush,
     the RZ of the conversion idiom). On the SSE build all of them match bit for bit (20000 calls each from
     retrace 15000; sinf 145 calls from the boot). The x87 build fails func_80018024 (998 of 20000, outputs one or
     two units off in the last place). The same check found a port bug: handwritten.c's func_80049C84 scaled the
     ratio by 4096 where the ROM scales by 2048, so it read twice as far into the arctangent table (past its end
     for ratios over 0.5) and about two thirds of its answers were wrong angles. Fixed.
   - Play: on scenario 06's input the SSE build parts from the x87 build at retrace 2200 (the first retrace whose
     object transforms differ). Juno's landing z is 1142.0 in both (R98: 1142). The first talk now starts with
     the A press at read 6450 and the three presses close it, as the scenario describes.
   - Scenarios: 01-03 pass as before; 04 and 05 run to their end with other pictures at some checkpoints (the
     game's own float results differ from the x87 ones); 06 reaches its goals on its old input, with Juno a little
     elsewhere at three checkpoints. 07-14's inputs past
     the user's recording (read 10769) were made again with the run-copy autopilot along round 98's routes. The
     story in the first hut now runs earlier (08's checkpoints moved). At the village door the order changed: Juno
     shoots the drones first, and the villager's talk by the door comes after; with Juno at the door (45,-1988)
     the villager stops behind a tree (33,-1917) and the talk never ends, so she now walks round to 75,-1985 and
     taps A (10). 09 ends
     at the door (37000 retraces). In 14 the four ants are down and the door unlocked by about retrace 49500
     and Juno goes back through the door at 2324,-2979 as before (55500 shows the next area). Checkpoint times were
     rewritten where the events moved (08, 09, 10, 13, 14). The references in JFGPortBuild\runner\refs are the
     user's to bless: two of 04's, two of 05's, three of 06's and all of 07-14's checkpoints differ from them.
   **Stage 3q** (round 100): checks, and past the door.
   - Scenario 14's ammo counter (the weapon panel's number: m014 hud_weapon_panel draws the player's ammo of the
     weapon in hand, char record + 0x14) now reads 000 at its end where round 98's run read 096. That is the
     route, not the port: a run copy logged every change of that ammo. On round 99's input the pistol starts with 50
     at retrace 46000 and 50 shots take it to 0 by 49671; the ammo that killed troopers drop (model pieces of kind 3,
     25A70.c model_piece_update: +100 when the player comes within 40 units) all fade with Juno no nearer than 54
     units. On round 98's tree and input she passes two of them (retraces 49086 and 54218, +100 each) and 140 shots
     leave 96. Both ledgers balance.
   - Unsigned 32-bit int to float (the item left as is in 3p): no site can see a value >= 2^31, so nothing to fix.
     The host's sites come from clang's AST of everything the host compiles (64), main's from the ROM's IDO
     fix-ups (91; every wide one is one of the 64). They are u8/u16 or shifted operands, framebuffer and scissor
     sizes, the audio rate, a sequence clock, play-time counters (save time, shots and hits: months of play), and
     three audio ones: the effect's delay length (one effect, from a fixed table: 6512), the sequences' division
     (all 90 sequences read from the cartridge: 384) and the effect-parameter change (reached only from a
     sequence player event 25, which no code posts).
   - Past the door: the corridor behind scenario 14's door has three exits and no troops or doors; its far exit
     (1302,2054) ends the level (2BAA0.c's exit handling calls level_goto) and m014's end-of-level screen waits for
     A. The next level loads at retrace 56261 (Juno at -3187,-9). From each exit's setup entry (the bytes
     2BAA0.c reads): 4897,-400 leads to level 27, -3181,397 back to level 26 (entrance 1), 2291,-4312 to level 159
     and 1854,-1701 to level 237; none has flag conditions. Of its doors, 1823,708,-1725 is locked until the player
     has key 1, 3324,310,-2897 waits for group 2's count, and 2279,289,-4320 (group 10) asks its module. The level
     is drawn with the game's motion blur (its header's blur setting). Scenario 15 (`15_next_level`) plays 14's
     input, the walk to the far exit, one A press and the walk south to the objects at -2550,-1300, where Juno's
     health rises (to retrace 57500). No port fault was found on the way.
   - main's m018 change (func_m018_05C0C, a pause-menu screen of the character's items and keys, not the HUD)
     only renames: the same results.
   **Stage 3r** (round 101): the next level.
   - This level has no troops. Its object map (asset 0x1D, list 1, 4380 bytes, dumped entry by entry at
     load) has no troop-member ids and no troop leaders (behaviour 0x17), and func_80051EA4 finds an empty
     troop buffer. The only spawns refused are ids 5 (path points) and 0x69, which spawn_object always
     refuses. So the missing troop-leader lines in round 100's 8000 retraces come from the game data, not
     from a port fault.
   - Group 2 is a target switch (m125, behaviour 111, at 3260,404,-2755), not a troop. Its init registers the
     group with obj_group_flag_first(group, 0x40), the flag on the door at 3324,310,-2897 (flags 0x48,
     count 1). Shooting its 12 hit points away calls obj_group_countdown(2, 0x10) and unlocks the door. The
     switch refills after its time (124 frames) unless it is destroyed first. With 0 pistol ammo,
     weapon_fire_current (2BAA0.c) fires strength-0 shots. m109 gives those a hit size of 0x40, so each hit
     takes 64 of the switch's 3072. A run that held the aim on the switch logged each hit at 64, with the
     refill every 124 frames, so the door stays shut. That is the game's rule: the pistol ammo ran out on
     scenario 14's route (stage 3q).
   - Key 1 (the door at 1823,708,-1725 tests item 1) is given by the talking character (m032, behaviour 90, at
     1863,318,-4345, speaker flag 4: active while the character lacks item 1). No key object (id 601) and no
     m082 opener exists in this level. Walked there with A taps, the talk runs. The door-key report
     (character_has_item) reads 0 at retrace 60001 and 1 from 60501.
   - The fog changers' near, far and switch time were read in ROM order (port/README.md stage 3r,
     `ENTRY_LOOP_VIEWS`). After the first fog changer, the fog thickened for minutes until Juno was hidden.
     The trigger zone (52) had the same fault in its u16 and s16 fields.
   - The walls that stopped round 100's autopilot are level walls. At -2093,57,-1322 Juno touched a 235-unit
     vertical triangle (segment 2, batch 18, plane -0.853,0.076,0.516) about her radius away. At -993,56,-1165
     she touched a quad rising from 62 to 356 (segment 4, batch 5, triangles 38-39). Both batches collide
     (no 0x880 flag). A route that goes south around them reaches the corridor at x -270, the steps
     (-199,-2644 to 293,-2856) and the plateau at y 318.
   - The ramp to the key door winds up from the plateau. It goes east past x 2150, back west along
     z -2110 to x 1420, then north onto the upper floor at y 690. With key 1 the door at 1823,-1725 opens
     (flags 6), and the exit behind it (1854,-1701, level 237, no flag conditions) loads level 237, Juno at
     -1,-41,-3529. Level 237's own exit (2,50,-3464, radius 127) leads back to entrance 3 of this level. An
     autopilot that kept walking went back and forth through the two exits. On its second visit a type-24 object
     (a 10-sphere set, hp 3584, from map entry id 79 at 2,-66,-4387) hit Juno once with a type-160 shot (m130).
     That shot took her last 2014 health (of about 8700), and she died. Nothing shows a port fault there; not
     looked into further.
   - Scenario 16 (`16_key_door`, 07-15's inputs, then `16_key_door_input.txt`, to retrace 63000) plays the
     route: the walls, the corridor, the steps and the plateau, the talking character's key (A taps while
     walking), the ramp, the key door, and level 237, where Juno waits.
   **Stage 3s** (round 102): level 237.
   - The death in level 237 is the game's own damage, not a port fault. A logged replay of round 101's run
     shows each step. The type-24 enemy is the one member of troop leader map id 79 (behaviour 23). Its shots are
     built by m003 (func_m003_07E88 kind 15) as objectID 0x234 (behaviour 160, m130), with strength =
     leader entry byte 0x27 + 1 = 1. So m130 gives the shot (1 + 1) << 8 = 512 hit points. The hit took Juno's
     sphere 9, whose byte 0x2F (its percent, from the model point's u16 at 6) is 0x96 = 150, so it did
     512 * 1.5 = 768 (2014 to 1246). The shot then burst (m130: spawn_object_from_list(2, ...)), and the
     burst's zone took 252, 229, 202, 180 and 153 in five steps (obj_apply_damage shares each step over
     Juno's ten parts at their own percents), leaving 230. m016 sets the health to 0 when it falls below
     0x100: dead. The earlier type-162 hits match the same rule (256 * 150% = 384 on sphere 9, 256 on sphere 8,
     percent 100). Every field involved is a byte (the strength, the percent) except the model point's u16,
     which is typed (assets.c).
   - Entry views, all of them. Each behaviour whose loop or other non-init code reads its level entry was
     checked against its view. Three had none, and their fields stayed in ROM order:
     - 11, the weather area (m134): the control reads s16 at 0xC, 0xE, 0x10 and 0x14 and bytes at 0x12 and 0x13
       (M134Weather); the init reads only 0xA.
     - 65, the corona: corona_from_level_entry (217C0.c) takes only the object, so no init view was made. It
       reads the u16 at 0xE (the light's size; level 237's corona has 848, read as 20483).
     - 97, the marker point (no init case): the player set-up reads its s16 angle at 0xA (a level with one
       places the player there), the boss modules m050-m052 its u16 radius at 0xC, m068 both.
     All three are now in `ENTRY_LOOP_VIEWS`. The rest share their init's struct, read only bytes, or are
     unreachable (the range trigger's loop is not in run_object_loop_func). Behaviour 27's loop calls its own
     init again (func_m136_01CA4, checked with rl_calls.py); m022 calls the init functions of 96, 78, 102 and 103.
   - The run-copy autopilot now holds 1024 waypoints and says when a route is cut or finished.
   - Level 237 is a narrow tunnel south from the start (-1,-3529) with breakable crates (m087, behaviour 91) at
     -64,-3691, 42,-3848 and 29,-4042. The type-24 enemy stands at the far end (2,-66,-4387), and an m082
     opener (kind 2, a weapon or item) is behind it at 3,-64,-4702. The only exit (2,50,-3464) leads back.
     Juno arrives from scenario 16 with 2014 health and no pistol ammo. At the start she is safe: the enemy's
     shots burst on the crates. Any hit kills her: a 512 shot at 100% plus its burst leaves 360 (below
     0x100), as a logged run going south showed at retrace 63029. The tunnel is about 160 wide (a route west
     to x -300 stopped at x -82), so there is no way round. Firing from the start with the aim held did not
     reach the enemy. So scenario 16's end is not playable further; a route that keeps more health earlier
     is needed. No scenario 17 this round.
   **Stage 3t** (round 103): the asset byte-order audit, and level 237 again.
   - The audit went through every asset the game loads and every multi-byte field its C reads, and checked each
     one against assets.c's schemas. A field the schema leaves untyped, or types at another width, keeps the
     wrong byte order on the host. Each candidate was logged where the game reads it, in a run of scenario 16's
     whole input, and checked against the ROM's own values:

     | Asset | Record and field | Read by | Verdict |
     |---|---|---|---|
     | 0x18 misc | colour cycles: s32 count, s32 total, then {u8 colour[4]; s32 time} | 560B0.c colour_cycle_reset, update_colour_cycle (ids from level headers, lights, entries, m026, m061, m014, m037, m107, m126) | **fixed**: typed as words, the colour bytes were reversed (ROM 80 80 80 FF read as FF 80 80 80) |
     | 0x27 object models | batch: u8 padA at 0x0A, u8 texOffset at 0x0B | 3C470.c's three batch builders, m121 | **proved, held**: typed as one u16, every textured batch read 255 for 0; the fix moves the recorded runs (below) |
     | 0x1F level headers | f32 at 0x28 | m054 (craft vertical speed) | latent: untyped, so 230 reads as 3.7e-41, but m054 never runs in the scenarios |
     | 0x1F level headers | s16 at 0x10E, 0x110 | 2BAA0.c player camera (segments it does not record) | latent: -1 (the same either way) in all levels but two (20 and 8), which the scenarios do not reach |
     | 0x2F object headers | f32 farDistance at 0xCC | 53C0.c (draw the next attachment past it), m137 | latent: untyped; 8 headers have one (325, 800), none drawn in the scenarios |
     | 0x2F object headers | corona records: s16 rotation x3 at +2 | 245D0.c corona_add | bytes only in effect: all 17 records hold 0 |
     | 0x18 misc | pulse data (u16 x4, s32, u16 pairs) | 560B0.c init/update_pulsating_light_data | unreachable: every level header has -1 at 0xBC |
     | 0x1F, 0x2F, 0x27, 0x25, 0x3E, 0x40, 0x15, 0x36, 0x38, 0x3A, 0x3B, 0x2B, 0x44, 0x45, 0x13 | all other fields read | their views | covered |
     | 0x17, 0x20, 0x21, 0x31, 0x32, 0x39, 0x3D | | no code loads them | unreachable |

     The colour cycles are found by their shape (exactly 8 + 8 * count bytes, a count of 1-63, a total equal to
     the sum of the entries' times), since their ids come from many places. In the ROM that picks 48 items, all
     colour cycles; the rest stay word arrays. The fix changes no run: with and without it, scenario 16's input
     gives the same positions and trace counts to retrace 63300.
   - The batch fix (held for a decision, not committed): with texOffset read right, scenario 16's input still
     agrees to retrace 33856, but by 33956 Juno is at 159,0,106 instead of 150,0,106 (camera yaw -25070 against
     -25451), and the trace's DMA count parts at 33960. On the runner, 04 and 05 fail their 10500 picture
     (14.0, a texture) and 08-16 fail. Why a texture offset moves the camera is not known (the bad offset goes
     into the texture animation entries as s16 -16384; not proved). Landing it means re-recording 08-16.
   - The aim-mode pitch of round 102 was the autopilot's fault. In aim mode the stick does not move the camera:
     within +-40 it sets the aim offset (range 0xE38), and past +-45 it turns the body (yaw) or the turned pitch
     (0x1E2). The old autopilot read the camera, which stays put, so it never saw its aim. A new mode reads the
     aim from m016's aim state (racer 0x1C6/0x1C8) and steers it to the target; it settles within 33 and 4
     units.
   - Level 237 with 0 ammo and 2014 health is still not playable. Pistol shots without ammo do 64 and fly about
     490 units, and the enemy has 3584 health (56 hits). The crates shield both sides: from behind the second
     crate (44,-3785), 200 shots all stopped on it at z -3824. Walking south past it, Juno was killed by
     z -3862. The level's two full health pickups (-510,-4482 and -524,-4613) are beyond the tunnel wall. Ammo
     only comes from what killed troops drop, and the three small health pickups are in scenario 15's level.
     So the way on is to re-record from 14 (pick up ammo) and 15 (health). That was not done this round,
     because landing the batch fix would mean re-recording 08-16 anyway. No scenario 17.
   **Stage 3u** (round 104): the batch fix landed, the asset audit finished, scenarios 08-16 made again.
   - Why a texture offset moved Juno: through the shared random generator. With the batch's texture offset read
     as 255, each textured batch's texture animation entry got offset 255 << 14, which as its s16 is -16384.
     `tex_animate_texture` (560B0.c) draws `rand_range(0, 1000)` for an animation in its random-wait mode
     (flag 0x20000 without 0x40000, mode byte 0) once its frame is back in range; with -16384 the animation
     crawls up from a large negative frame for a long time and draws nothing. `rand_range` has one state for the
     whole game. In scenario 16's input both builds make the same draws to retrace 31390, where the fixed build
     makes one more (its animation is back in range: 33 draws against 32 in that retrace). From then on every
     later draw differs: the particles (5DA60.c) and, after the area load at 33856, the game's own random choices,
     which move Juno by 33956. Proof (run copies, a hook on `rand_range` logging each caller): with the texture
     animation's draws taken from a private generator in both builds, the runs with and without the fix are the
     same to retrace 63300 (0 of 485 position lines and 0 of 1055 trace lines differ). So the fix touches the game
     only through the random generator, the ROM byte is 0, and the fix is right and complete. It is in.
   - The asset audit's remaining items:

     | Asset | Record and field | Read by | Verdict |
     |---|---|---|---|
     | 0x27 object models | batch: u8 texOffset at 0x0B | 3C470.c batch builders, m121 | **fixed** (above) |
     | 0x1F level headers | f32 at 0x28; s16 at 0x10E, 0x110 | m054; 2BAA0.c player camera | **typed**; no run changes (scenario 16's input to 63300, with and without) |
     | 0x2F object headers | f32 farDistance at 0xCC | 53C0.c, m137 | **typed**; no run changes |
     | 0x2F object headers | hit description at 0x50 shared with the next section or past the end | m003 (24), m104 (61), m122 (153), m149 (135, 154), m150 (157), m068 (171, 151), 53C0.c's bounce (0xD0) | unreachable: 688 headers have their own, 15 share one with their coronas and 111 point at the end; none of those has a behaviour whose code reads it, and every header with bounce settings has its own |
     | 0x34 audio | bank files, instruments, sounds, waves, envelopes, key maps, loops, books; the sequence file; music and sound data | libaudio, audio.c | covered: the schemas match libaudio.h's structs and audio.h's |
     | 0x42 sequences | commands, paths, node bitstreams | 76C20.c (func_80077ABC reads u16 words only) | covered |
     | hints (m007) | choices, pages, text kinds | m007 | covered: M007Choice and M007PageRec match; no page count runs past its text |
     | m087 module data | settings entries (0x20 bytes: u8 x4, s16 object ID, s8, u8, s32, s16, u16, f32 x3, s16 points, s16 minimum damage) at 0x1224-0x1384 and 0x1390-0x14B0 | m087 (breakable objects: crates, barrels) | **fixed** in stage2.py (`MODULE_REGION_WIDTHS`): reached only by address, so loaded as words; the default entry read points 1 and minimum damage 1024 for the ROM's 1024 and 1, so no shot under 1024 broke a crate |

   - After the m087 fix the next level's barrels (scenario 15) and level 237's crates break as the ROM's data
     says (a run copy logged each entry as read: before, `points 1 min 1024`, object id 2817; after, `points 1024
     min 1`, object id 569).
   - Main's mt104 merge (9bc1fc5: m066, m068, m081 bodies) changes no play: scenario 14's re-made input to
     retrace 56000 gives the same positions and trace counts before and after it.
   - Scenarios 08-16 were made again along their old routes with the run-copy autopilot, in one chain from read
     10769 (the autopilot reproduces the old committed input exactly on the old tree, so the chain is the same
     tool). 07's input does not change; 08's changes from read 15696 (Juno leaving the hut). Changes of route:
     - 10: two waypoints after the villager's talk (60,-1990; 40,-2010): going straight south from 127,-1965 Juno
       caught on the tree east of the door.
     - 11: the autopilot starts at read 21240, when Juno stands at the forest part's start.
     - 14: the killed ants drop ammo (a kind-3 piece within 40 units of the player adds 100, 25A70.c
       model_piece_update). The fight is cut to 560 reads, Juno picks up three (100 rounds), and waits for the
       door at 900,-3320: nearer the door the height member's explosions killed her. She leaves with 100 rounds.
     - 15: A taps from 1302,2040 for the end-of-level screen, and all three small health pickups (946 to 1714).
     - 16: the same route; Juno enters level 237 at about retrace 63300 with 1714 health and 100 rounds.
     Every scenario's goal is kept; most checkpoints are 500-1500 retraces later than before.
   - Level 237 is played through (new scenario 17). From the start the aim autopilot (mode 12) fires the 100
     rounds' 256 shots at the enemy; seven hits (512 each) bring its 3584 to 0 by retrace 63280, before it shoots
     Juno. She walks down the middle of the tunnel past the crates to the chest (m082, kind 2) at 3,-64,-4702, and
     A there gives weapon 2 with 100 rounds (retrace 64050). Then she goes back north through the exit
     (2,50,-3464) to the key door of the level before (retrace 64480), health still 1714. No port fault was met on
     the way. Frames: the run copy's h_b run.

   **Stage 3v** (round 105): weapon 2's switch, the weapon tables, the module data audit, the transitions.
   - Switching to weapon 2 after scenario 17's end (C-up, read 30740) faulted at retrace 64505 in func_80056070
     (`sprite->numberOfFrames`, sprite 0x73000000), drawing the weapon wheel's image 12 (m014 func_m014_01328):
     `D_800FF3F8[12]` held garbage, so menu_item_load never ran for it. The worktree's own exe faults the same.
     The cause is a stack overrun. func_80018808 (12D50.c) writes a 0x2C-byte TrackLineHit (s32 surface at 0x28),
     but 2BAA0.c's TrackHit2BAA0 is 0x28 bytes. In func_8002CC70 the last word lands on its caller's saved
     register, func_8002CF6C's zone-track pointer (index 0xFF from then on). So from retrace 16810 the camera blend
     values `unk10[2]`, `[3]` and `[5]` were read and written at `D_800FF3F8 + 0x27..0x37`, over the menu image
     pointers 9-13. How it was found (run copies): a per-retrace poll of the image table; a hardware write watch
     (the store of `track->unk10[5]`); checks after each call in func_8002CF6C. A sweep of all 29 call sites found
     two more short records: 7A7D0.c LineHit and m069.c M069Hit. The fix gives each a whole-struct `PORT_HOST` twin
     of 0x2C bytes. It is a src fix, sent to the lead as a diff. It changes play: scenario 17's input with it
     matches the old run to retrace 24320 and differs from 24420 (scenario 07) on, so 07-17 must be made again on
     the fixed tree.
   - Weapon 2's record (gWeaponInfo + 0x60): object 0x50 (m109's shot) through weapon_fire_standard, strength 1
     (as the pistol), spread 0x300/0x180, sound 8. Its hit sounds are `D_800A1850[weapon]` (u16 x3, one per
     surface kind; m109 plays `hitSounds[surface]` and passes the ID to enemy_module_notify). The table is read
     only through that pointer, so it was loaded as words and each pair of IDs came out swapped. A run copy read
     the pistol's list as 15 19 20 (the third ID from weapon 1's record). With `"D_800A1850": "2"` it reads 19 15
     159, the ROM's 0x13 0x0F 0x9F. Play does not change: 17's whole input gives the same positions with the fix.
     The hit particles (D_800A1790, s32 x3) are words and right. Weapon 2 was not fired in a run, because the
     wheel fault above stops the switch.
   - m081's sparks: no shipped scenario draws one. A run-copy hook in func_m081_006F8 logs every draw with live
     sparks, and it logged nothing over 06's input or 17's whole input (01-05 never install m081). So mt104's colour
     change (83f5af1) can change no scenario's picture.
   - Module data audit: each loaded module's still-assembly data, comparing the C's declarations with stage 2's
     widths:
     - m047's effect rotations (`rl_m047_025A0`, s16 [6][4]) are reached only by address. A run copy read
       1792 -5376 0 for the ROM's -5376 1792 12288 (y and x swapped, z from the pad). **Fixed**
       (`MODULE_REGION_WIDTHS`). Pictures change (05 draws it at 8777); play does not (17's positions are the same).
     - m126's transition (`rl_m126_01254`) read type 0xFF, duration 5, end 1 for 0x40, 1, 5 (06, retrace 12864).
       See the transitions below.
     - m135's selector frames (`rl_m135_029D0`, u8 model and frame in 8-byte records) are words but never reached
       in a scenario. Not fixed this round; fixed in round 106 (stage 3w).
     - m006's two doubles are read only at 50 Hz (`D_800FECC0 == 50`), so never on the US build.
     - m003's tables end where the regions do: the words after 19350 and 19610 are function and data pointers.
     - The other differences the audit lists are placeholder `u8[]` declarations.
   - The screen transitions (69050.c FadeTransition: u8 type, red, green, blue; u16 duration, endTimer) are handed
     to transition_begin by address, so main's (45750.c `D_800A32EC/F4/FC`, `D_800A3304`, 5B700.c's
     `gThunderTransition`) were loaded as words: the type read the blue byte, and duration and endTimer swapped.
     - A hook on transition_begin (05, 06 and 17's inputs) read the level start's `D_800A32EC` (ROM 0x83, 20
       frames, end 0) as type 0, duration 0, end 20. So no transition ran, and check_fadeout_transition stayed true
       after every level load (the end timer never counts down).
     - Because of that, level_goto never started its fade (`D_800A32FC`/`D_800A3304` are never called after the
       boot) and waited 10 frames instead of 30. The other gates on check_fadeout_transition (module 2's call,
       the frame post-process, the rain) stayed shut too.
     - The modules' transitions are wrong the same way: m126's (words), m032's (halfwords), m022's and m068's.
     - The shape transitions' tables (`D_800A6810` etc., s16 coordinates and u8 indices) were words too.
     - The fix (widths for all of them) re-times every level change from the boot on, so every scenario would have
       to be made again. It was held this round (a patch in port105's scratchpad, with the stage2.py diff), with
       the hit-record fix above. Both landed in round 106, and every scenario was made again (stage 3w).
   - Past the key door: with the pistol (88 rounds; weapon 2 can't be selected until the fix above), the e1 routes
     from 17's end went down the ramp to the plateau but did not reach the target switch's door; no scenario 18.

   **Stage 3w** (round 106): both fixes in, every scenario made again, weapon 2 fired.
   - The hit-record twins (stage 3v) are in: 2BAA0.c TrackHit2BAA0, 7A7D0.c LineHit and m069.c M069Hit each have a
     whole-struct `PORT_HOST` twin of 0x2C bytes (the IDO build is unchanged).
   - The transition widths are in (stage2.py; the thunder flash is keyed by its C name `gThunderTransition`,
     since tools/rename.py scans port/).
     - A run copy logged every override's fields as the C reads them, and all equal the ROM's bytes: the five
       main records, the thunder flash, the twelve shape tables, and m022's, m032's, m068's and m126's records.
     - Every level start now runs the ROM's transition (type 0x83, 20 frames).
     - level_goto starts its fade and waits 30 frames, so the boot and menu loads land 20 retraces later.
     - During the story it still waits 10, because 76C20.c's sequence fade is running (its end timer, 39321,
       comes from the sequence data).
   - That exposed a port fault. With check_fadeout_transition no longer stuck on, m058 reaches m041's
     func_m041_008B4 in the character room.
     - That function rotates m041's string literals in place. On the host they were in read-only `.rdata`, so the
       write faulted at retrace 12202.
     - On the N64 a module's `.rodata` is RAM, loaded again at each install. So stage 2 now renames each module
       object's `.rdata` into the module's writable C data range (`.data$jfgmNNNbr`), which is restored at each
       install like the rest.
     - With that, the old 06 and 17 inputs run to their ends.
   - m135's selector frames (`rl_m135_029D0`, 19 records of 8 bytes) are typed "1111 4".
     - func_m135_021F8 reads the u8 model at 2 and the u8 frame at 3. Bytes 4-7 hold 0 or one set bit, so they
       stay a word.
     - With the bytes typed, a run copy read all 19 models and frames as the ROM has them.
     - Module 135 is never installed in a scenario, so no run changes.
   - Every scenario was made again (the lead re-blesses the references):
     - 01-03 do not change.
     - 04-05: every checkpoint is 18 retraces later, because the story starts later. Against the old pictures,
       6618, 9018 and 11418 are exact and the rest are within 7.1.
     - 06: the landing now ends about 200 retraces earlier. So the talk opened one A press early, and Juno was left
       standing. The talk presses and everything after them are now 100 reads earlier. From the talk on, the run
       is the old one 200 retraces earlier, with positions within a few units. The pool checkpoint moved from
       18600 to 18400; the bridge and talk checkpoints stay.
     - 07-17: made again with round 104's autopilot routes, chained from read 10769 as before. The waits on
       absolute reads (11880, 15600, 16470, 21240, 25900) keep 07-13 within a few retraces of the old timing.
       07's marks stay; 08's story is about 60 retraces earlier; 10's views are 20-45 later; 11-13 are about 6
       earlier.
     - 14: the fight left Juno with 941 health instead of 2482, and she waited at 880,-3312. Going straight for
       the door from there, she caught on the rock face at 1246,-3106. So one waypoint (1300,-3060) is added after
       the wait.
     - 15-17 are 190-245 retraces earlier. Level 237 starts at read 29918 instead of 30040, and 17 ends at 30608
       instead of 30730. Juno is back at the key door with weapon 2, 100 rounds and 1709 health (1714 before).
     - Each checkpoint moved to the frame nearest its old picture, within 100 retraces of the time predicted
       from the autopilot's waypoint events. The scenario files say what moved.
     - The whole set ran twice with identical pictures (79 of 79).
   - Weapon 2: the switch (C-up after 17's end) no longer faults (a run to retrace 65800).
     - It fires object 0x50 (behaviour type 162, as the pistol) through weapon_fire_standard.
     - The shot's damage is 256 and its sound is 8 (the pistol's, with rounds, is 3). Each shot takes one of
       the 100 rounds.
     - A run copy logged what the C reads, and all of it equals the ROM: the record's bytes 0-7 and its f32 at
       0x10, the hit particles (5, 12, 384) and the hit sounds (21, 17, 17).
     - A hit on the target switch took 256 from its health.
   - Past the key door with weapon 2: round 105's routes from 17's end, down the ramp and east to the target
     switch (m125 at 3260,404,-2755), with the mode-12 aim held on it.
     - Along the group-3 path points, 12 of 393 shots hit the switch. Its health climbs back to 3072 between hits,
       and its level reached only 1 before the 100 rounds ran out.
     - Along z -2950, Juno stopped at 2003,-2936, and picked up 50 more weapon 2 rounds at 3034,-2266.
     - No port fault was met to retrace 73000. The door was not reached, so there is no scenario 18.

   **Stage 3x** (round 107): the target switch's rule, the switch shot down, scenario 18.
   - The healing switch (m125) follows the game's own rule. The port runs func_m125_00120's NON_MATCHING body;
     its heal step is the ROM's instruction for instruction:
     - At init, `time` = normalise_time(the entry's u8 at 0x11) (unchanged at 60 Hz), the timer = `time`, and the
       maximum health = the u8 at 0x12 << 8.
     - Each update while 0 < health < maximum: if the update rate is below the timer, the timer counts down by it.
       Otherwise the timer goes back to `time` and the health back to the maximum (sound 0x194).
     - A hit does not reset the timer. So from the first hit the switch must be brought to 0 within `time`
       retraces. The level (0-4, the model's blend) is 4 - (health >> 8) / step, one less with a remainder
       (step = maximum >> 10). At level 4 it is done: its flag is set, sound 15, and group 2 is counted down.
   - The proof, from a run copy (hooks in m125, never committed):
     - The entry's bytes in memory are the ROM's (rom 0xC89A66, object id 72), each s16 swapped and the u8s in
       place: time 124, health 12 (3072), flag 101, group 2. The fields read the same.
     - The timer runs 124, 122, 120 ... by the update rate (2) once per update from the first hit. Later hits do not
       reset it, and at 2 it heals to 3072 and the timer is 124 again.
     - The shot's 256 and weapon 2's record were checked against the ROM in round 106. So no width, byte order,
       timer type or frame delta is wrong.
   - What opening it takes: 12 hits of 256 within 124 retraces. Weapon 2's refire time (record byte 5, 4 retraces;
     the pistol's is 12) allows 31 shots in that time with Z held.
     - The autopilot's Z taps (6 reads of 12) gave about 15, so R106's hits never added up.
     - The switch is a disc whose face, with its hit sphere (radius 10, 8 units west of its centre), looks west
       (yaw 14674). From the south the shots met its rim: the switch's own collision model (func_800809F4 in
       func_80018808's object pass) stops them 34 units short of the sphere. That model hit only adds to the
       object's damage counter (unk5C + 0x130), which m125 never reads (neither does its ROM code).
     - From the west, with the aim on the sphere and Z held, twelve hits in a row took it from 3072 to 0 in 52
       retraces.
   - The run-copy aim autopilot (mode 12) needs its yaw sign at -1 with the half-turn offset: with +1 its yaw is
     mirrored, which straight ahead is only a small error.
   - Past the switch: south past its door (group 2 at 3324,310,-2897: flags 0x50, count 0, its open state), down
     to the lower ground, north-east along the path points to the exit at 4897,-400 (reached round its west side,
     by 4850,-550), and into level 27 by about retrace 71300. Juno keeps 1709 health and 67 rounds. In level 27 a
     type-24 enemy hits her at about 73880. No port fault was met to retrace 76000.
   - New scenario 18 (from 17's end, to retrace 71800). Scenarios 01-17 do not change: nothing in port/ changed
     the game this round.

   **Stage 3y** (round 108): level 27's module widths, m006's time formats, scenario 19.
   - The modules level 27 installs (to retrace 77000) were all installed in 01-17 already. Their data still in
     assembly was checked for words the C reads as bytes or halfwords (as in round 105):
     - m003, m004 and m014: the C's `u8[]` names lie over regions already typed. m047 and m155 agree.
     - m142 0x14A0: a table of part names that only an unread pointer table points at.
     - m004 0x1730: source file names for debug_trace_add, never printed.
     - m006 0x1AC0, a fault: the 13 four-byte sprintf formats of func_m006_015EC and func_m006_017AC (pairs of
       "0%d" and "%d"), reached only by address. Loaded as words, each string came out reversed with its NUL
       first, so every time printed empty. They are now typed "1" (MODULE_REGION_WIDTHS). A run copy logged the
       bytes as loaded and what sprintf made of each format, with 7 and 42. Before the fix the bytes were
       `00 64 25 30 ...` and every result was empty. After it they are the ROM's (`30 25 64 00 ...`), giving "07",
       "042", "7" and "42".
     - The f32 after the formats stays a word. The two f64 after it are read only at 50 Hz. The module loader has
       no 8-byte width, so they stay words.
     - The callers (the pause screen's m018 and m040) are installed in no scenario, so no run changes. The whole
       set ran twice with identical pictures, and every checkpoint of 01-18 is as before.
   - Level 27 (exits: 617,67,-177 back to level 157; 1900,49,-1268 on to level 236). A run copy dumped the
     level's triangles and mapped the floor heights:
     - The west basin (x 300-1530) and the exit's basin (x 1640-2300) have no floor between them. Juno stops at
       x 1530.0, and jumps there reach y 161 without passing.
     - They join only across the southern ground (z -2360 to -3700): down a channel at x 450-850 from z -2000,
       east along z about -2880, then north up a channel at x 2440-2640 into the exit's basin.
   - The fights on the way in: the troops' shots take 256 a hit. A kill drops weapon 2 rounds (48 -> 98).
     - Fighting from far off, the shots do not reach. Juno dies by about retrace 73400.
     - When her health is under 0x100, m016's player state 10 plays song 0x38 and animation 0x17, then waits for a
       button press to restart. That is the game's own behaviour, not a port fault.
   - In the east channel, with 557 health left, every try so far has died:
     - A troop on the ledge at 2598,309,-2088 hits from above.
     - A troop by the exit (1877,-1443) fires a type-160 shot that hits for 512.
     - Going in without the opening fights loses more health in the west basin.
   - No port fault was met anywhere in level 27, to retrace 90000.
   - New scenario 19 (from 18's end, to retrace 76400), ending at the foot of the east channel (2520,-2650) with
     557 health and 56 rounds.

   **Stage 3z** (round 109): level 27's exit basin, and whether the damage there is the game's.
   - Level 27's pickups (a run copy logged each pickup's setup): three medium health pickups (m104 size 1, +1280
     each, never respawn) at 1062,0,-2667, 2111,0,-3392 and 2258,0,-2622; ammunition at 471,-2,-375 and
     643,0,-3293, and a capacity upgrade at 673,64,-1145. Scenarios 07-19 take none of them.
   - The troops by the east channel and the exit:
     - The ledge troop (2598,309,-2088) has one member with 256 health. One pistol hit kills it from range, for
       example from the 2258,-2622 pickup. From close below, the ledge's lip stops the shots.
     - The exit troop (1877,-1443) has one member with 3584 health. It fires a type-160 shot about every 140-150
       retraces. The shot hits for 512, and the burst after it adds a damage zone (value 120, 20 frames). Juno is
       held in hit-stun inside the zone, so it takes about 1300 more. One shot kills her from 1837.
     - The troop at 2142,59,-1542 has members of 768 that hit for 256 each. A door at 1891,-1375 (group 1) stands
       between the exit troop and the exit. Its count starts at 3 and was 2 after the exit troop died. What
       opens it has not been read yet.
   - The best route found so far plays from 19's end. Juno takes the 2258,-2622 pickup (557 -> 1837) and shoots
     the ledge troop from there. She takes the 1062,-2667 pickup by the west route (2861 after one hit), comes
     back up the east channel, and holds the aim on the exit troop from 2400,-2000. Its shot takes her to 691,
     and the pistol kills its member. She then reaches the door (1894,-1418) with 366 health, but the door is
     shut (count 2). The 2142,-1542 troop's members kill her there.
     - Aiming at that troop first instead (one of its members died, the other took two hits) takes too long. A
       member that followed her up from the south then hits her from behind (about 2503,-2705) and she dies.
     - 2111,-3392 was not reached. The ways tried from 2050,-2950 and from 1880,-3140 are blocked.
     - The pistol is down to about 29 rounds by then. Weapon 2 has none.
   - Is the damage the game's? A run copy compared the bytes the C reads with the ROM's big-endian bytes from the
     asset walker:
     - The burst's light-object entry (explosions asset, record at offset 372) as obj_init_light_object reads it:
       zoneSize 120, zoneValue 120, zoneTime 20. These are the same bytes as the record's 0x4A-0x4F.
     - Juno's intake path, once: zone_add got size 120, value 120, 1/3 s. Each 2-retrace step called
       obj_apply_damage with strengths 240 216 192 168 144 120 at distance 0, as the zone's value fell by 12 a
       step. Her health went 1325 1073 844 642 462 309 183, then 0.
     - The exit troop's level entry: the walker types 0x0A-0x35 as single bytes and 0x36 and 0x3A as halfwords.
       The home data the C builds from it has the ROM's values: spread 50 (in 16s), sight 30 (in 64s), view 90
       half-degrees, kind 190, flags 0x0289, member health 0x0E00 = 3584.
     - The shot's 512 matches round 98's damage diagnostic and round 102's verified level-237 death (512, then
       252 229 202 180 153).
     - Nothing differs, so the deaths are the game's difficulty and not a port fault. No port fault was found,
       no source changed, and scenarios 01-19 are as before. No scenario 20 yet.

   **Stage 3za** (round 110): what opens level 27's exit door, the way through it, and scenario 20.
   - The door at 1891,-1375 is a group door (behaviour 7):
     - Its init (m136 `func_m136_001FC`) sets the count to 0 and copies its group from entry byte 0x14 and its item
       from byte 0x12. It is locked when the item is not 0.
     - The count rises only by `obj_group_flag_first`. Troop leaders with a group (entry byte 0x31, at the level
       start) and m125 switches call it.
     - The count falls by `obj_group_countdown` when such a troop is done (m003 `func_m003_09840`). At 0 the door
       unlocks.
   - Level 27's door is group 1. Three troop leaders register it at the level start (count 3), and there is no
     switch:
     - the troop at 851,0,-2971 (4 members of 1280);
     - the exit troop at 1877,-1443 (1 member of 3584);
     - the troop at 2142,59,-1542 (2 members of 768).
   - These byte values were checked three ways: the asset walker's big-endian bytes (each field typed as a byte),
     what the C reads at init, and every group-1 entry in the level. Nothing else in level 27 has group 1.
   - Earlier routes had killed only the exit troop, which is why R109 found the count at 2.
   - The exit troop's fire rate:
     - Its attack animations (m003 entries 188/189: speeds 110 and 105 in 1/10000 per retrace, no repeat) are
       the bytes in m003's data, and one lasts 91-95 retraces.
     - When it ends, the member waits a random 15-40 updates, 30-80 retraces (`func_80048E2C` over the troop
       entry's bytes 0x2A and 0x2B, 0x0F and 0x28 in the ROM). Turning towards the target can add more.
     - R109's 140-150 retraces between shots falls inside that range of 121-175.
   - The way through (from 19's end):
     - Take the 2258,-2622 health and shoot the ledge troop.
     - Go back west along the southern ground and shoot the troop at 851,-2971 from 1300,-2850. Juno ends at
       1325 health with 13 pistol rounds.
     - A troop of one on the rise at 1191,236,-3635 (256 health, 512 a hit) kills her in the south-west unless
       it is shot first. From 1126,-3154 one pistol hit does it.
     - The ammunition at 643,-3293 is weapon 2's (0 -> 100).
     - The health at 1062,-2667 (813 -> 2093) can be reached only from the east (by 1700,-2930 and 1300,-2850).
       From 1126,-3154 or 1150,-2850 the ground stops her.
     - The ammunition at 471,-375, by the level start, is the pistol's (1 -> 100). She gets there north by 19's
       route and comes back the same way.
     - The capacity upgrade (673,64,-1145) was not reached. 2111,-3392 was not tried again.
     - She waits at 2400,-2000 with C-up (weapon 2), aimed at the exit troop and then the troop at 2142,-1542.
       That troop dies at 86809 (count 1) and the exit troop at 86977 (count 0: the door opens).
     - Juno goes out by the exit (1900,-1268) at 88655 with 1837 health. Level 236 loads at 88691.
   - There is no way east from 1357,-1500 to the exit troop. Weapon 2 used without a pause runs out of rounds
     before both troops die. With the troop at 2142,-1542 shot first, the exit troop's shot and burst kill Juno.
   - A port fault was found and is held back:
     - Pressing C-right in level 27 faulted the run copy: a read of 0xFFFFB440 in `anim_sound_events_play`
       (2BAA0.c).
     - The characters' animation sound lists (`D_800A2BC0` -> 0xC-byte records: s8 anim, an event pointer, u8
       count, ended by -1) and their events (f32, u8, u8) are main data read only through pointers. So the scan
       loaded them as words.
     - On the host every record's anim and count read 0 and the -1 was never seen, so each call walked off the end
       of its list. No animation sound event has ever played on the host.
     - The fix gives them their record widths in `port/tools/stage2.py`; the ROM's code reads lb +0, lw +4, lbu +8
       and lwc1/lbu/lbu.
     - It changes the game from retrace 14980 (one more random draw) and Juno's path from about 24420. So it waits
       for a re-make of 07-20 and is not in this round's tree.
   - New scenario 20 (from 19's end, to retrace 88760): out of level 27 into level 236. Scenarios 01-19 are as
     before.

   **Stage 3zb** (round 111): the animation sound lists' fix landed, and scenarios 07-20 made again.
   - The fix held in round 110 is in `port/tools/stage2.py` (`anim_sound_overrides`). It gives 31 symbols their
     record widths: 4 lists named by `D_800A2BC0` (6 characters, 2 of them with no list) and their 27 event
     arrays.
     - Each list record is "s8 anim, 3 pad, event pointer, u8 count, 3 pad", 0xC bytes. The ROM's
       `anim_sound_events_play` reads lb +0, lw +4 and lbu +8 and steps 0xC.
     - Each event is "f32 frame, u8, u8, 2 pad", 8 bytes. The ROM reads lwc1 +0, lbu +4 and lbu +5 and steps 8.
     - Every list ends with anim -1 inside its symbol, and every count fits its array. The spare room in three
       event arrays holds well-formed events that nothing points to.
   - The fix changes the game from retrace 14980, so scenarios 07-20 were made again with the run-copy autopilot.
     Scenarios 01-06 pass as before. Each scenario keeps its goal and end point, and its checkpoints are moved
     with the waypoints. The new input boundaries (reads) are 07 10769, 08 11881, 09 16471, 10 17507,
     11 21240, 12 22040, 13 22485, 14 23299, 15 23868, 16 24918, 17 27658, 18 28348, 19 31891 and 20 34187.
     - 07-12 follow the same routes, a few reads either way.
     - The forest door (13-14) needed a new route. Along the old one Juno died in 14's fight every time (more than
       twenty tries): troop 25's members and those of the passage troop (home 841,-2400) together took all her
       health. In 13 she now fights the passage troop after the passage, and it is down at about retrace 48910.
       14 is then one fight with troop 25 from 1800,-2960 (down at about 50100, Juno at 2059 health) and
       straight on to the door with no wait. Everything after it is about 4520 retraces earlier.
     - 15-18 follow the same routes. Juno takes level 237's chest weapon and comes into level 27 with 2827
       health.
     - 19 starts 60 reads after 18's route ends, not 309. Starting at 309, she was killed at 600,-2400 by the
       sniper on the rise. She reaches 2520,-2650 with about 780 health.
     - In 20, the troop at 851,-2971 has followed Juno east during 19. Its members stand about 2356,-2941, out
       of reach of the aim from 1300,-2850, and the old route died there five times. She now walks at its
       nearest member from 2300,-2850 (down at about 73530).
     - She also waits at 2520,-2400 to read 38820 before going up to 2400,-2000. Arriving earlier, the exit
       troop's shot and burst left her to the troop at 2142,-1542's members, in four tries out of four.
     - Now the door's count reaches 0 at about 81375, and she leaves by the exit with 401 health. Level 236
       loads at 83197. She is killed there soon after (by about 83500), so a scenario 21 needs a way past that.
   - No port fault was found in these runs. No other source changed.

   **Stage 3zc** (round 112): what kills Juno at the start of level 236, scenario 20's end changed, scenario 21.
   - Level 236 loads with Juno at 2492,0,-2266. Scenario 20 brought her there with 401 health. Standing still, she
     died at about retrace 83431 to one shot.
   - The shooter is the one member of a troop on a ledge above the start (leader at 2622,290,-2090, troop id 37,
     kind 140, member health 256). It fires a type-162 shot about every 115 retraces; the second one hit.
   - The hit took 256 from her sphere 8 (percent 100): 401 to 145. Below 0x100, m016 sets the health to 0. So one
     hit kills her from 401.
   - Is it the game's? A run copy logged both sides, and they agree:
     - The leader's level entry as the asset walker has it (the ROM's big-endian bytes): 0x34 = 01, 0x36-0x37 =
       00 8C, 0x38-0x39 = 0C 00, 0x3A-0x3B = 03 81, 0x3C-0x3D = 02 00.
     - The troop's home data the C builds from it (obj->unk68, as m003 reads it at each shot): 0x24-0x2D =
       0C 00 02 00 81 03 00 01 8C 00. So the speed bytes, the shot strength (0x27 = entry 0x3D = 0), the flags
       0x0381, the member health 0x100 and the kind 140 are the ROM's.
     - The shot (`func_m003_07E88` kind 0, object 0x50) gets strength 0 + 1 = 1. Behaviour 162's init
       (`func_m109_00000`, run as its NON_MATCHING body) gives it a hit size of strength << 8 = 256. The ROM's code
       does the same (`lbu 0xA`, `sll 8`; strength 0 gives 0x40).
     - The damage is 256 times the hit sphere's percent, the rule checked in round 102.
     - So the death is the game's own behaviour, not a port fault. No source changed.
   - From read 40090, a pistol aim from 2547,-2490 kills the ledge member (one hit, at range). Aiming from the start
     itself lands no hit before the member's. Walking south from the start to 2520,-2650 goes
     back out into level 27. With 401 health, though, every later try died at the first hit from the other troops.
   - Scenario 20's end is changed for more health (its goal and its checkpoints before read 38820 are kept):
     - Juno waits at 2520,-2400 until read 38980 instead of 38820. The exit troop's shot then never hits her.
     - The troop at 2142,-1542 is down at about 81350 and the exit troop at about 81750 (door count 0).
     - She leaves by the exit at about 83480. Level 236 loads at 83517 with 2315 health.
     - Waits to 38860 and 38900 died in level 27. A wait to 38940 got through with 1803.
     - Scenario 20 now ends at read 40250 and retrace 83590. Its last four checkpoints moved by 320-400 retraces.
   - Level 236 (a run copy dumped its triangles for a floor map):
     - Juno starts in a basin below ground level (x 1600-2800, z -2560 to -1440). It opens north on its west side
       onto the ground at z -1360 to -1040.
     - The western and eastern halves join only around z -800 (x 2320-3360).
     - Troops on the way: 2103,-1275 (2 members of 768); 2528,92,-1414 and 2552,91,-1396 (5 each); upper troops
       at 2372,506,-255 and 2430,498,-225 (3 each, their members come down to fight).
     - In the eastern half: a troop at 4198,-1206 (3 members), healths at 4440,-1360 and 5100,-1450, two more
       troops, two group doors and the exit (4811,885).
   - The way through the western half (the aim autopilot, holding Z):
     - From the start to 2547,-2490 and a 300-read aim. The ledge troop is down at about 83950 and the troop at
       2103,-1275 at about 84200.
     - The pistol rounds at 2668,-2027 (+20). North by 2000,-1900 to 1900,-1500 and a 150-read aim.
     - On to 2200,-1050 and a 250-read aim, then 2350,-980 and 2500,-900 with 300 each. The troops at 2528,-1414
       and 2552,-1396 are down at about 84990 and 85690, the upper ones at about 86060 and 86320.
     - East by 2750,-820 to 3000,-850. Juno has 2059 health and 21 pistol rounds there.
     - Going on east from 3000,-850 into the troop at 4198,-1206 (members at about 3900,134,-1200) has killed her
       every time so far, with 523 and 310 health.
   - New scenario 21 (from 20's end, read 40250, to retrace 87900): level 236's western half.

   **Stage 3zd** (round 113): level 236's eastern half, out into level 85, and scenario 22.
   - What is in level 236 to pick up (the pickups' inits, by object id and position):
     - Pistol rounds (id 232, a refill to the maximum of 100) at 2668,-2027 and 4783,-798. Both come back 8
       seconds after they are taken. Weapon 2's refill (id 232) is at 4673,-49,662, beyond the eastern half.
     - The pistol's capacity upgrade (id 231, once) at 2175,44,-1993. It was not reached from the basin.
     - Weapon 7's rounds (id 207) at 1819,-1396 and 1794,-1449. Juno does not have weapon 7, so they can't be taken.
     - Healths (id 169), none of which come back: three of +256 at 4436-4485,-1320..-1367 and three of +1280 at
       5067-5106,-1422..-1472. There is none in the western half.
   - The troop at 4198,-1206 (troop 38): three members, which hover at about 3900,134,-1200. Is it the game's? A run
     copy logged both sides, as in round 112:
     - The leader's level entry as the asset walker has it (the ROM's big-endian bytes): 0x34-0x35 = 02 00,
       0x36-0x37 = 00 29, 0x38-0x39 = 14 EC, 0x3A-0x3B = 0A 81, 0x3C-0x3D = 08 00.
     - The home data the C builds (as m003 reads it at each shot), 0x24-0x2D = 14 EC 08 00 81 0A 00 02 29 00: member
       health 0x200 = 512, kind 41, flags 0x0A81, shot strength 0 (entry 0x3D). These are the ROM's values.
     - Each shot (object 0x50) gets strength 0 + 1, and behaviour 162 makes that a hit of 256 (the rule checked in
       round 112). Every hit on Juno took 256.
     - At run time each member has 512 health, and Juno's pistol takes 256 a hit. So two hits kill a member.
     - Nothing differs. In round 112 the troop killed her because she came to it with 310-523 health. No source
       changed.
   - The east's other troops:
     - Troop 39 is one member (256 health) on a rise at 5700,321,-1140. When it is down, the group door at 4800,877
       opens. That door leads to the exit at 4811,885, which is in a trench north of the eastern floor. No way into
       the trench was found: the floor's northern lip (4660,-420) and the trench's southern tip (4500,-240) have no
       floor between them.
     - Troop 42 is 14 flying members (512 each, 384 a hit) based at 6248,486,-1051. They wake when Juno goes east of
       about x 3950. Its group door at 6225,-1046 guards the exit at 6347,-1033, which leads to level 85.
   - The ledge at 3224,-140 (where the path north-west of the join ends) has nothing past it. Walking off it, Juno
     falls (to y -981), dies, and the game restarts her at the level's start: full health (8704) and full pistol
     rounds. The restart spends one of her continues (a banner names the place and the continues left).
     - At the restart the level's objects initialise again. The doors register again. Every troop already down
       initialises as down and counts its door down again, so the group-2 door's count is 0 once more.
     - A death by a shot doesn't restart her in these runs: she lies there and the run goes on. Comparing both kinds
       of death with the real game waits for stage 5.
   - The way through:
     - From 21's end, go back west through the cleared half to the pistol rounds at 2668,-2027 (21 -> 100) and east
       again.
     - Aim from 3150,-920 and from 3500,-1100. Troop 38 is down at about 89920, and Juno keeps 1291 health.
     - Aim from 3700,-1150 at troop 39's member (the aim picks it by its troop home). It is down at about 91350, and
       troop 42 stays asleep. From 3564,-1125 the aim does not reach it. From 3800 or 4000 it does, but from 4000
       troop 42 wakes too.
     - Walk off the ledge to be restarted with 8704 health, then come back east by round 112's route.
     - Step to 4000,-1150 to wake troop 42, then back to 3600,-1120 and aim for 1000 reads. Its 14 members come to
       her and are down at about 95650 (8704 -> 4096 health). The door at 6225,-1046 opens.
     - Take the six healths (to 7424), then go by 5600,-1100 and 6100,-1046 out of the door. A walk with jump taps
       gets her over the low steps on the way: without them she stood at 3983,-1131 and 4596,-1360.
     - Level 85 loads at about 100630.
     - Fighting troop 42 without the restart (1291 health), or with her near its home, killed her every time.
   - New scenario 22 (from 21's end, read 42400, to retrace 100800): level 236's eastern half, out into level 85.
     Scenarios 01-21 are as before. No port fault was found, and no source changed.
   **Stage 3ze** (round 114): levels 85 and 54, out into level 97, and scenario 23.
   - Level 85 (a run copy logged its map at the load and every object's init):
     - Juno comes in at 17,1,951. Its exits: 23,-1380 on to level 54 (entrance 0), and 21,1155 back to level 236
       (entrance 1, the door she came by).
     - Five troops of one member each (leader entries, id 79): 50 at -105,-7,421 (kind 141, member health 2304), 5 at
       -418,-9,194 (kind 144, 768), 6 at -268,-8,-94 (kind 284, 1024), 7 at 0,-2,-25 and 8 at 308,-6,89 (kind 165,
       768 each). None has a group. Kinds 144, 284 and 165 are in obj_id_is_special (51AD0.c): they are people, not
       enemies. The one enemy is troop 50's member. Module 140, first installed here, picks its target among the
       people's troops (and Juno).
     - Pickups: three healths of +256 (id 169) at -129,65,-75, -47,70,-291 and 519,52,-161, each on top of a crate
       (id 135, 22 of them in stacks); weapon 7's rounds (id 207) at -545,112,-55 and 133,126,290; the pistol's
       capacity upgrade (id 231) at 56,64,107.
     - Troop 50's member dies to nine pistol hits (256 each) at about 100975 and drops a rounds piece (+100 within
       40 units, gone after 600 retraces). Then the way south to the far exit is open.
   - Data widths. Every module level 85 installs was installed before (and audited in round 108) except module
     140. That one is all C (one function; its only data, the module number, is C). Its bit-field `seen` (bit 0 of
     the member's halfword at 4 under IDO) is the host's bit 15, the same bit as module 3's host M003Flags4 and
     module 155's M155Seen. port105's audit over all of the level's modules gives the same list as round 108's. No
     fault.
   - Level 54: Juno comes in at 17,-8,877. Its exits: -40,60,-1300 on to level 97 (entrance 0, world 8) and
     16,25,1161 back to level 85. A bowl from z 1100 to -1100, with a pit (about 100 lower) across z -480..-880. A
     rim at x 570 goes round the pit's east side.
     - Troop 51 (leader at -39,-9,-1119): 16 flying members of 256 health each. Its group (1) is the door at
       -14,-10,-1258 before the far exit. Three one-member troops at about -410,-1130 are people again (never
       spawned in these runs).
     - Standing at the start without firing back, Juno is killed in about 60 retraces by some 70 shots. Is it the
       game's? A run copy logged each shot's spawn (func_m003_07E88) with its return address. Every one came from
       module 147's func_m147_000B8 (the swooping flyer), not from module 3.
     - Module 147 starts a swoop when module 3's check passes and two rolls of 0-50 sum under its home's byte
       0x0E. At the end of the swoop it fires six shots, two updates apart. That byte is module 136's copy of the
       leader entry's byte 0x18 (10 here). Behaviour 23's entry layout (stage2.py, generated from module 136's
       init) swaps only the u16s at 0-8, 0x36, 0x3A and 0x40, so 0x18 is held as the ROM has it.
     - Each shot has strength entry byte 0x3D + 1 = 1: 256 health (stage 3s). All of module 147 is C. No fault.
   - The way through:
     - In level 85, the aim at troop 50 from 17,700, its piece at -88,99 (37 -> 100 rounds), then south by -60,-20,
       60,-200, 60,-400, 30,-800 and 25,-1200 to the exit. Z+B fired at the crate at -131,-83 from -131,-140 did
       not get its health. A walk with jump taps onto that crate takes its health (+256), but that run died in level 54.
       The flyers' swoops are random, so a route's timing changes the fight.
     - In level 54, aim at the flyers from the start for 1300 reads (7424 -> 3200 health by 103431, then no more
       hits), walk to 17,300 and aim 700 more, then go round the pit by the east rim (400,100, 575,-400, 575,-900,
       300,-1000) to -14,-1100 and aim 300. The door is open; the exit fires at about 108501. Dropping into the pit
       instead left Juno below with no way out found.
     - The game then shows the area's end screen and waits. One A press loads level 97 (at about 108665), where
       Juno stands. In a run that went on pressing A, level 101 loaded at about 110533.
     - The flyers drop nothing. Every one of the 100 rounds is spent.
   - New scenario 23 (from 22's end, read 48850, to retrace 109400): levels 85 and 54, out into level 97.
     Scenarios 01-22 are as before. No port fault was found, and no source changed.
   **Stage 3zf** (round 115): level 97 and the cutscenes after it, the ship (level 35), into level 37, scenario 24.
   - Level 97 is a cutscene, not a level to play: Juno boards her pod on a landing pad and it lifts off out of the
     canyon. Its object map is 116 bytes: four id-265 entries and two id-15 entries, with no player start and no
     troops; module 3 and the player module 16 are not installed. It ends by itself at about retrace 110523 and loads
     level 101 (the pod in space, flying to a large ship), which loads level 102 at about 112421 (the pod lands in
     the ship's hangar), which loads level 35 at about 113061. Runs with and without A presses take the same
     retraces at every load, so the presses after scenario 23's end change nothing.
   - Every module that runs in these levels was listed by a run-copy hook in the trap and the guards (the first
     call of each module function, the first guard of each module). The "module installed" trace alone misses modules
     reached another way (round 114's module 147). Level 97 runs 003 004 008 012 013 014 024 026 030 036 047 071 073
     078 081 098 111 133 136, level 101 adds only 073's draw, level 102 nothing new. All were installed in 01-23 and
     audited before (round 108). port105's audit over all of them gives the same list as rounds 108 and 114 (the
     u8 placeholders in m003, m004 and m014 over regions already typed, m006's 50 Hz doubles). No fault.
   - Level 35 is the ship. Juno starts at 68,9,4 with the health and rounds she left level 54 with (3200, the pistol
     empty). Its exits lead to level 37 (two: -666,89,-574 and, upstairs, -661,650,-639), level 38 (-678,1157,156)
     and level 93 (80,71,139, behind a door at 76,0,137 that Juno can't open: the game says so). There are no troops.
     - Module 100 is first installed here: the pads (id 185) that top up the jet-pack fuel. It is all C, and its
       only datum is C. A run copy logged each pad's init next to its entry's bytes 0x0A-0x0F (20 00 20 3C 00 00 for
       both, at -31,576,-485 and -607,1088,214): radius 32, height range +0 to +32, unlimited uses, 60 seconds of
       fuel (3600). The entry's fields are bytes, read as the ROM has them.
     - At -404,-524 a talk with a character starts. It waits for A. When it ends (about 118324) the level loads again
       with Juno where she stood, and she can go on west through the door at -664,-573 to the exit at -666,-574.
       Level 37 loads at about 118532 with Juno at its start, -162,-20,-267.
   - Juno dies in level 37 within a few hundred retraces. Is it the game's? A run copy logged every
     obj_apply_damage with its caller, every damage zone, and every troop shot:
     - Standing at the start, a member of the troop at -1179,256,-580 throws a kind-18 shot (object 114, behaviour
       155). It bursts beside her at about 118826 (a light object: zone size 150, value 128, 24 frames, the record
       family checked in rounds 98 and 109), and the zone takes 3200 to 1964 in 2-retrace steps, as in round 109
       (strength twice the zone's value at distance 0, the value falling by value / steps). More shots finish her.
     - On another route the autopilot walked her on west into the first room. There a thrown shot burst on her
       (3200 to 1478), and then two barrels (id 570) went off beside her (zone size 120, value 100, 30 frames;
       those s16s are typed and read as the values above): 873, then 0.
     - Every hit came through the zone path (func_80029CFC calling obj_apply_damage). The shots' strengths are
       entry bytes, as in rounds 112-114. Nothing differs from the rules already checked, so these deaths are the
       game's: Juno comes to level 37 with no pistol rounds.
     - Level 37's troops: -1179,256,-580 and -284,128,-1504 (one member each, 256 health), -213,-96,-896 (kind
       189, 4096 health), -625,-32,-815 (kind 120: three members of 1536 that throw) and two of people. Its exits lead
       back to level 35 (two), and on to levels 40 and 86.
   - New scenario 24 (from 23's end, read 52830, to retrace 118760): the three cutscenes, level 35, the talk, and
     out into level 37, ending before the first blast. Scenarios 01-23 are as before. No port fault was found, and
     no source changed.
   **Stage 3zg** (round 116): arming Juno at scenario 24's end, level 37, out into level 40, and scenario 25.
   - What Juno can take in level 35. A run copy logged her weapons at the level's load: she owns weapons 0 (the
     pistol) and 2, both with 0 rounds. Each pickup's weapon is entry byte 0x0B (module 72's init):
     - weapon 3's rounds (id 207) at -594,576,281: Juno doesn't have weapon 3;
     - two capacity upgrades (id 231, module 72 kind 0xE7), the pistol's at -157,83,-168 and weapon 2's at
       -184,83,-59. They raise the maximum and give no rounds;
     - a health upgrade (id 233, module 104 kind 0xE9) at -603,230,-199: one more upgrade, and her health is set to
       the new maximum, (7 * 5 + 4) << 8 = 9984.
     So level 35 has no rounds for her weapons. What it has is the health upgrade and the pistol's capacity.
   - Level 35's floors (a run copy dumped the triangles, mapped by height band): the ground at y 0, a floor at y 83
     (the two capacity upgrades), a floor at y 160 west of it, and the health upgrade's small platform at y 230. No
     sloped floor joins them. Walking with jump taps gets up them from the mound at -60,58.
   - Scenario 24's end is changed (its goal, level 37 loaded, and its checkpoints to 118400 are kept). From read
     56900, after the talk, Juno goes up the floors by the pistol's capacity upgrade (100 -> 200) to the health
     upgrade (3200 -> 9984 at about 119700), then down and out by the exit at -666,-574. Coming at the exit from the
     north stops short of its trigger, so she goes by -606,-470 and -664,-573 as before. Level 37 loads at about
     119896. The scenario now ends at retrace 120100, with new checkpoints at 119000, 119700 and 120000.
   - Level 37 (a run copy logged its map at the load, every object, the troops and the triangles):
     - A ring of corridors at y -32, with a pit at y -96 (x -440..-120, z -780..-1300) and platforms at y 128.
     - Exits: 27,60,-256 and 279,528,-698 back to level 35; -1327,78,-832 on to level 40; -1023,546,-1879 on to level
       86. A door at -1311,0,-833 stands before the exit to level 40: group 1 (entry byte 0x14), type 3. Lifts
       (behaviour 54) at -4,212,-256 and -1273,213,-835.
     - Troops: one member of 256 on the west platform (-1179,256,-580, kind 140) and one on the south platform
       (-284,128,-1504, kind 140); a creature in the pit (-213,-96,-896, kind 189, 4096 health); three throwers
       (-625,-32,-815, kind 120, 1536 each); and two troops of people in the pit (kinds 285 and 287). The first four
       have entry byte 0x31 = 1, so the door's count starts at 4.
     - Pickups: the pistol's refill (id 232, comes back after 8 seconds) on a platform at -502,128,-63, weapon 3's
       rounds at -512,127,140 and its capacity upgrade at -1008,128,-1077. Five barrels (id 570).
     - The leaders' entries as the asset walker holds them (member health at 0x34-0x35 as bytes, kind at 0x36 and
       flags at 0x3A as halfwords, shot strength at 0x3D): 256, 256, 4096 and 1536 health, kinds 140, 140, 189
       and 120, strength 0 + 1 for the platform members. Every hit on Juno from them took 256 (the rule checked in
       round 112).
   - Data widths. Every module that runs in level 37 was listed by the run copy's trap and guard hook (round 115's),
     this time from the first retrace. Only module 93 had never run before: a target that sets a game flag when
     shot (behaviour 116, one at 253,542,-1527). It is all C, its data too. The ROM's init reads `lh 0xC`, `lh
     0xE`, `lbu 0xA` and `lbu 0xB`, and stage2's generated entry layout for behaviour 116 has bytes at 0x0A-0x0B
     and halfwords at 0x0C and 0x0E: the same. The run copy logged its init: flag 25, hit size 4 << 8, yaw
     0xBF7E (a misread would give 0x7EBF). No fault.
   - The way through (no deaths that look wrong: each one came from the shots and blasts whose data was checked):
     - Jump taps from the start to the refill (0 -> 200 rounds).
     - Back down to -300,-150 and the aim: the three throwers come to her and are down by about 121000.
     - The aim from the pit's rim at -480,-800 at the creature (down by about 122000), then from -600,-1350 at the south platform's
       member. The door's count is then 1.
     - Up to the refill again and the aim from there at the west platform's member. Aiming at it from the floor
       (-880,-600, -900,-260, -1050,-300) never hit it; standing by the shut door it wore her down to 0.
     - The count reaches 0 at about 124800 and the door opens. Juno leaves by the exit at about 125020 with 4263
       health and 175 rounds; level 40 loads at about 125050.
   - New scenario 25 (from 24's end, read 57660, to retrace 125300): level 37, out into level 40. Scenarios 01-23
     are as before. No port fault was found, and no source changed.
   **Stage 3zh** (round 117): level 40, out into level 39, and scenario 26.
   - Level 40 (a run copy logged its map at the load, every object, the troops and the triangles) is one hall: a
     floor at y 0 from x -3200 to 440 and z -2120 to 400, with six round raised structures in two rows (z about
     -360 and -1400) and a raised strip along the walls.
     - Juno starts at -47,12,172. Exits: -59,110,523 back to level 37, and -2764,132,-2277 on to level 39, up a
       slope south of the floor's south-west corner. A door at -2763,60,-2256 stands before the second: item 1,
       group 1, the same kind as level 37's door before its exit.
     - Troops: five throwers (kind 120, 768 health each) whose leader at -1341,0,-881 has entry byte 0x31 = 1, so
       they hold the door. They wait at five points across the hall. Two troops of five flyers (kind 84, 512 each,
       no group) sleep above the hall's middle, with homes at -894,926,-917 and -1936,926,-924.
     - Pickups: the pistol's refill (id 232) at 220,0,237 and weapon 2's at 215,0,161, both by the start; the
       pistol's capacity upgrade at -3103,0,-2063; six healths on top of the raised structures (y about 380). A
       module 93 target (flag 29) at -324,139,446.
   - Data widths. Every module that runs in level 40 was listed by the run copy's trap and guard hook: 003 004 006
     008 012 013 014 016 020 024 026 030 036 047 071 072 076 081 085 087 093 098 102 104 109 117 133 136 142 154 155
     156. All had run in earlier levels. port105's audit over them gives the same list as rounds 108 and 114-116
     (module 3's, 4's and 14's u8 placeholders over typed regions, module 6's 50 Hz doubles, module 142's names).
     No fault.
   - The deaths met on the way are the game's:
     - Going south past the first raised structure wakes the nearer flyer troop (it woke with Juno about 720 from
       its home's x,z, -894,-917, and not at 1000).
       Its members hover at y 222 and shoot (type 162 shots, 256 a hit). The leader's entry as held has member
       health 0x0200, kind 0x54, flags 0x0A81 and shot strength byte 0x3D = 0. These are the bytes of level 236's
       troop 38 (stage 3zd) but for the kind, and the hits match the rule checked in round 112.
     - The throwers' kind-18 shots burst into damage zones (size 150, value 128, 24 frames: the light-object
       record checked in rounds 98, 109 and 115). Juno's health falls in 2-retrace steps as the value falls,
       through the zone path (func_80029CFC calling obj_apply_damage).
     - Weapon 2 (C-up, 100 rounds from its refill) spent all its rounds in about 670 retraces at nothing in
       range. In that run the throwers never came north; why was not looked into.
   - The way through: take weapon 2's refill, step south-east to 80,-700 (far enough east that the flyers stay
     asleep; the throwers start towards her), and go back to stand on the pistol's refill. It tops her rounds up
     while she aims at whichever thrower is nearest. All five come and are down by about 127000, with one hit on
     her (4263 -> 4007). Then west along the north wall and south along the west wall, well away from the flyers'
     homes, over the capacity upgrade (the pistol's maximum 200 -> 300), to the door (count 0, open) and out by the
     exit. Level 39 loads at about 128896 with Juno at 4007 health and 159 rounds. Walking into the hall's middle instead woke the flyers, and with the
     throwers' bursts that killed her every time.
   - Level 39 (a first look only): Juno starts at -1100,-55,2595. A troop of three throwers (1536 each) at
     225,-64,2616 comes for her at once; standing still, she is down by about 131000. Its exits lead back to level
     40 and on to levels 129 (behind a group-1 door at -2,0,-478, held by a second thrower troop at -1348,-253),
     130 and 134. Module 128 runs for the first time here; it is all C, its data too.
   - New scenario 26 (from 25's end, read 60210, to retrace 129100): level 40, out into level 39. Scenarios 01-25
     are as before. No port fault was found, and no source changed.
   **Stage 3zi** (round 118): level 39, the platform over its pit, out into level 129, and scenario 27.
   - Level 39 (a run copy logged its map at the load, every object, the troops and the triangles) is two rooms at
     y -64 with a deep pit between them:
     - The south room (x -1560..440, z 1720..2800), where Juno starts at -1100,-55,2595, and the north room
       (z -400..680). In the pit, a walkway at y about -380 (x -640..-520) and a cross bridge (z 1160..1240), with a
       raised block in the middle that stops a walk along it; nothing leads from them up to either room. A ring of
       beams at y about 448 runs over everything.
     - Exits: -1107,92,2849 back to level 40 (south wall); 1,82,-500 on to level 129, behind a door at -2,0,-478
       (item 1, group 1); 1237,551,2262 to level 130 and -1838,584,95 to level 134, both on the beams.
     - Troops: three throwers (kind 120, 1536 each) at 225,-64,2616 in the south room; three more at
       -1348,-64,-253 in the north room, which hold the door (group 1); a troop of people (kind 286) at 194,9,2517.
     - Pickups: the pistol's refill (id 232) at -1378,-64,1724 by the south room's north edge; weapon 2's rounds at
       -266,93,2522 and weapon 3's at -1259,0,175; three healths (+1280 each) on a raised floor at y 82 by
       150,2440; weapon 2's capacity upgrade at 145,9,2167.
     - A platform (behaviour 49) goes round over the pit at y -70, 2.5 units a retrace, about 1600 retraces a lap:
       east along z ~1500 (x -1290 to 150), south along x ~150 (to z ~855), west along z ~855 (to x -1300) and north
       along x ~-1300. Behaviour-19 objects mark points over the pit.
   - Data widths. Every module that runs in level 39 was listed by the run copy's trap and guard hook: 003 004 006
     008 012 013 014 016 020 024 026 030 036 047 071 072 081 085 087 093 098 102 104 109 111 128 133 136 142 154 155
     156. Only module 128 had never run before: behaviour 141, one object here (504,448,-257) that sets a game flag
     when Juno comes within its radius and height range. It is all C, its data too. The ROM's init reads `lbu 0xC`,
     `lbu 0xD`, `lhu 0xA` (twice), `lbu 0xF`, `lb 0x10` and `lb 0x11`; stage2's generated entry layout for
     behaviour 141 has the halfword at 0x0A and bytes at 0x0C, 0x0D, 0x0F, 0x10 and 0x11: the same. The run copy
     logged its init (flag 8, scale 30, angle 0, radius 68, height range 0..32): the C's fields equal the ROM's
     bytes. port105's audit over the level's modules gives the same list as rounds 108 and 114-117. No fault.
   - The platform. Its init is func_800274FC (collision spheres, set kind 8), so 7A7D0.c lists it among the
     collision-mesh objects (D_801047E4), and func_8007EB6C hands its triangles to the player's collision. A run
     copy logged that list: the platform's model box is -60..55 across and -6..6 high at scale 2, so about 115
     either side of its centre, top at y -58. Its north side passes about 70 south of the south room's edge and its
     south side about 40 north of the north room's: walking off either edge drops Juno into the pit; a jump gets
     her across. Landed on its top, the player's collision (func_80034BB0) records it as the object stood on (hit
     kind 0x10 with the object) and player_platform_ride carries her round with it, x and z following the
     platform exactly.
   - The deaths met on the way are the game's:
     - Falling into the pit (walking off an edge, or off the walkway) takes her to y about -1690 and sets her health
       to 0. A run copy logged each restart (45750.c): entering a new region sets the continues D_800A3280 to 2 and
       the saved level D_800A3270 to the region's first level (37 here, region 7); a restart spends a continue and
       reloads level 39 with full health (9984); with none left the saved level, 37, loads.
     - The throwers' hits and bursts follow the rules checked in rounds 98, 109, 112 and 115.
   - The way through: the aim from the start until the first thrower troop is down (by about 130100); north-west to
     the pistol refill from the south (82 -> 300 rounds); east to the south room's edge at -560,1760; when the
     platform's centre is within 15 of -575,1505, a walk at it with A on the walk's sixth to eighth reads (she lands
     on its top); still while it goes round; when it is within 20 of -560,855, south with jump taps into the north
     room. There the aim until the second troop is down (the door's count is 0 by about 136550 and it opens), then
     by -200,-250 and 0,-400 through the door to the exit. Level 129 loads at about 136736 with Juno at 3239 health
     and 226 rounds. Standing still at level 129's start she is worn down from about 136900: next round's.
   - New scenario 27 (from 26's end, read 62140, to retrace 136900): level 39, out into level 129. Scenarios 01-26
     are as before. No port fault was found, and no source changed.
   **Stage 3zj** (round 119): level 129, its breakable panes' data widths, out into level 241, and scenario 28.
   - Level 129 (mapped as before, from a run copy's logs) is one hall going up to the west:
     - An arena at y 0 (x 0..1550, z -850..400) with the start in an alcove on its north side (576,9,421), terraces
       at y 128, 256, 384 and 512 west of it, and a corridor east (x 1550..1850, z -450..0) to a door.
     - Between the terraces a ramp runs from x -495 (y 36) up to the top terrace at x about -1950 (z -384..-128). It
       is a belt running down: its triangles have surface 3, and two behaviour-35 objects scroll their textures.
     - Exits: 594,71,751 back to level 39; 1872,85,-270 to level 241, behind a door at 1816,0,-269 (item 1, group 1);
       -1120,583,969 to level 134, off the top terrace's north corridor, with no door.
     - Troops: one sniper each (kind 140, 512 health, 512 a hit) at -275,223,-26 and -1002,352,-484; three throwers
       (kind 120, 1536 each) at 560,0,-725; flyers (kind 45, 512 each), three at -552,127,-786 and three at
       -598,159,200, which come when Juno nears the ramp; throwers at -858,253,215 (768), -1534,384,-665 and
       -1527,383,159 (1536 each) on the terraces; and five flyers (group 1, the east door's only holders) at
       1508,197,-83.
     - Pickups: refills (id 232) for the pistol at 795,0,398, weapon 2 at -1621,384,-850 and weapon 3 at
       -277,127,-108; weapon 14's capacity upgrade at 792,0,-1095; the health upgrade at -1088,573,563; healths (+1280
       each) on three blocks in the arena and five at the top terrace's south-west corner (-1719..-1837,512,-727..-858).
   - What hurts Juno there. Standing at the start she is dead by about 137230: the two snipers hit her for 512 (the
     shot's strength is their entry's byte 0x3D, 1, plus 1, times 256: module 109's rule, checked in round 112), the
     throwers for 256 and with bursts. Those are the game's. Side-stepping while she aims, she is hit twice (3239 to
     2727) and all three troops are down by 139516.
   - The belt pushes back a walk. The player's collision (2BAA0.c, func_80034BB0) sets a push away from a touched
     surface 3: 20.0 in every level but 8.0 in level 129 (the ROM compares the level's number with 0x81). Juno walks 4.0 a
     retrace, so at x about -498 she stays where she is, under fire from six flyers; with jumps she runs up unhurt.
   - The door's flyers. Their home's wake kind is 5 (entry byte 0x29): they come when an object whose header category
     is 8 is within 128 of the home, not when Juno is. That object is a behaviour-46 leader which waits at
     1689,210,-164 and, once Juno is near the ramp's top, flies a loop round the hall, about 1400 retraces a lap, the five
     behind it. They pass low only over the east of the arena.
   - Data widths. Modules run in level 129 on scenario 28's route: 003 004 006 008 010 012 013 014 016 020 024 026 030
     036 047 071 072 081 085 087 093 097 098 101 102 104 109 111 112 120 133 136 142 154 155 156. First ever: 101 and
     112, and 010, 097 and 120 when a mine goes off at about 142544. Level 241's load runs 094 for the first time.
     Module 112 (behaviour 167, four mines) reads its entry and its one table (bytes) as the ROM does; the .data of
     010, 094, 097 and 120 is words only, as stage2 takes it.
   - **Port fault fixed: module 101's pane** (behaviour 78, three panes, at z 435). Its data is still assembly and is
     reached only by address: the forty shards' corners (pairs of bytes, 0x1040) and the pane's four vertices (10-byte
     vertices, 0x1134). stage2 took both for words, so their bytes were reversed four at a time. A run copy logged
     them: the vertices read (-256, 256, -1), (-1, 0, 256) ... for the ROM's (256, -256, 0), (256, 256, 0) ..., and the
     first shard's corners 24,0 0,0 0,24 for 0,0 0,24 24,0. Each pane was drawn as slanted slivers instead of a whole
     sheet of glass. stage2's `MODULE_REGION_WIDTHS` now has both regions; the logged values are then the ROM's. Juno's
     positions are the same with and without the fix, and so are the pictures without a pane in view. No pane was
     broken in these runs: the shards are proved by their table only.
   - **Two port faults found in src/, not fixed in this stage** (proposed to the lead as a diff): a byte of a word or
     halfword picked by its big-endian index, which on the host is the other end.
     - Module 10 (sparks) writes a spark's alpha to byte 3 of its colour word (the ROM: `sb` at 0x27), but the colour
       is made and drawn as 0xRRGGBBAA. Logged in a run copy, a dying spark's word went EFFF80FF ... 4FFF80FF (red
       fades, alpha stays full); with the diff it goes FFFF80EF ... FFFF804F.
     - Module 94 (the flag trigger) stores its argument as a halfword and passes byte 1 of it (the ROM: `lbu` at 5 after
       `sh` at 4), always 0 on the host. Level 241 has nine, which stop animation paths 0 to 8. With their flags
       forced on in a run copy they stopped path 0 nine times; with the diff, each its own.
     - With the diff both files' IDO code and data are unchanged, and scenario 28's route gives the same positions and
       the same 20 pictures compared. No earlier scenario runs either module. Module 106's `flareAlpha` has the same
       pattern; no run here has checked it.
   - New scenario 28 (from 27's end, read 66061, to retrace 143300): the fight from the start, the refill, up the belt
     with jumps, the five healths (2727 to 9127), back down, the five flyers from the arena (down by 142546, the
     door opens) and out: level 241 loads at about 142880 with Juno at 9127 health and 283 rounds. Its checkpoint at
     141140 has the panes in view. Scenarios 01-27 are as before.
   **Stage 3zk** (round 120): level 241, the saved settings, the widths of modules no scenario runs, out to level 130,
   and scenario 29.
   - Level 241 (mapped as before, from a run copy's logs) is one hall (x -1620..1900, z -820..640) and, the first time
     Juno comes, a dead end:
     - Starts: -1464,18,-65 (from level 129), 484,47,-790 and 1729,18,-52. Exits: -1632,120,-83 back to level 129;
       1943,110,-70 to level 84, behind a door at 1903,54,-64 that stays shut until game flag 0 is set; 477,156,-775 to
       level 122, behind a pane (behaviour 49) at 477,58,-757 that shots don't break and an animation path moves.
     - Seven people (id 79) in alcoves, who don't attack. No pickups. Nothing there hurts her.
     - A target (id 494, module 93) at -1280,225,-648 sets game flag 0x18 when shot, and nine triggers (module 94) each
       stop an animation path at a flag: 0x18-0x1F paths 0, 3, 4, 7, 1, 6, 5, 8, and flag 0 path 2. The other seven
       targets are in levels 129 (0x1A at -1163,341,379, 0x1C at 1151,903,-876), 37 (0x19 at 253,542,-1527), 39 (0x1B at
       424,70,2718, 0x1E at 336,-431,1689, 0x1F at 385,1009,-433) and 40 (0x1D at -324,139,446).
     - Its modules: 003 004 006 010 012 013 014 016 024 026 030 036 047 071 081 093 094 098 111 133 136 137 154 156.
       Only 094 is new; its .data is words only.
   - **Port fault fixed: the saved settings were never read.** undefined_syms.us.txt names nine places inside 59060.c's
     settings block as `name = D_800FF318 + offset` (the language, the screen offset, the sound and music volumes, the
     sound mode, the players' controller options, the unlock bits). The C defines D_800FF318, so on the host it is a
     variable of the exe, but stage2 put the nine names at their N64 addresses: separate memory, all zero. A run copy
     logged the game setting its music volume to 0 at retrace 57 with 256 in the block. stage2 now puts such a name inside
     the host's variable (its stub count has `offset 9`). A check by address over all 1337 names stage2 leaves at an N64
     address found no others inside a variable of the C.
     - **The block's defaults** (D_800A34AC, copied when nothing is saved) were read as words only; they now have the
       ROM's widths (25 record words, a word, a halfword, six bytes, two halfwords, bytes).
     - What changes: the volumes are the ROM's (full, not 0), and player 1's controller option
       (options_player_toggle_get) is the ROM's default, on. That option changes how she aims and moves (2BAA0.c), so every input
       recorded before this stage plays differently from level 92 on: with it on, scenarios 06-28 fail from 18400 on. The
       exe has a new option, `--toggle1 N`, that sets it in the defaults, as a player could in the options menu;
       scenarios 06-29 used `extra = --toggle1 0` until round 121 (stage 3zl). A normal run has the ROM's default.
   - **Width audit: the modules no scenario runs.** The differences the audit listed were read against the matched C and
     the modules' data.s, and these are settled in `MODULE_REGION_WIDTHS` (the comment there lists each table): 007, 009,
     022, 028, 031, 068, 069, 080, 143 and three places left in 018. Left: 037 (its tables are C data on the host),
     061 and 067 (the audit's declarations are raw bytes, read through casts), and names only debug_trace_add reads.
     - One of them shows in the scenarios: 007's table at 0x2960 is the box behind talk text, signed bytes loaded as
       words (round 121 corrects this: 018's 0x6670 belongs to a box of the pause screens and changes none of these pictures).
       With it the dark see-through box is drawn, and a stray shape at 240,38 is gone. Every picture with
       such text changes in the same rectangle (x 88-303, y 15-110): 06 at 15600, 08 at 27438, 09 at 36978 and 16 at
       56250 need blessing again, and 17 at 59336, where the text is fading, changes within the limit. In 06, 09 and 17
       see-through things outside the box (the weapon panel, a character) also differ by a few colour steps either way
       (the cause: stage 3zl).
   - Out of level 241: back to level 129, up the belt and to the top terrace. Its north wall (z 435) has module 101's
     three panes; four pistol hits (1024) break one, and the corridor behind leads to level 134. The shards come out as
     the ROM's triangles, which proves stage 3zj's other table in a run. Standing in the terrace's middle (x above about
     -1800) she is in view of the two throwers below it.
     - Level 134 is a corridor (y 363) round three sides of a square from 502,-2731 to 491,-5240, with nothing in it.
     - It leads to the beams over level 39 (y 448, mostly 64 or 128 wide): down x -1620, east along z 1504, down x 496 and
       east at z 2272 to the exit at 1237,551,2262. At a run she slides about 100 units past a corner, into the pit.
     - Level 130 is a tunnel about 8000 long with three troops (id 79, 1024 health each, 256 a hit) homed at
       4,0,-492, -1065,0,-984 and -3361,0,-3291, and a door at -2409,0,-2226 that opens by itself. It ends in a ring-shaped
       chamber. The exit to level 131 (-2148,33,-6332) is down a passage south of it that is 48 high: Juno stops at its
       mouth, beside a sign and a machine (ids 478 and 426). Nine pickups (id 580) lie in the ring.
     - First ever there: modules 119 (those pickups), 139 (the list of things enemies go for) and 151 (a spider).
       Each one's .data is one word, its module number; they read no table and no entry bytes. No fault.
   - **The byte-of-a-word sweep.** src/ was searched for C that reads part of a wider value (round 119's two faults were
     of that kind). Modules 010, 094 and 106 are fixed (3141395). Five more are proposed to the lead as diffs, none in this
     stage: the aim lock (2BAA0.c and modules 13-17 and 53: proved in a run from 45305, and only seen with player 1's
     option off), the settings' flag byte and the race records, the way points' flags (51AD0.c, module 3), a line's alpha
     (5DA60.c) and the players' colours in module 69. The rest is harmless or listed as not proved.
   - New scenario 29 (from 28's end, read 69200, to retrace 152800): the target, the pane, levels 134 and 39, and level
     130 to its south chamber, with Juno at 8103 health and 221 rounds. Scenarios 01-28 play as before.
   **Stage 3zl** (round 121): scenarios 06-29 made again with the ROM's default controller option, the way on out of
   level 241 (scenario 30), and why see-through things change when an unrelated draw does.
   - **Scenarios 06-29 at option 1.** They no longer pass `--toggle1 0`. Each keeps its name, its goal and what its
     checkpoints show. With the option on:
     - A and B change places with C-up and C-down: jump is C-up, crouch C-down, the next weapon B, the previous one A.
       Talks, the chest and the end screens still take A.
     - The aim lock is off for player 1, so the aim has to follow a target by the stick alone. The option-0 input missed
       from level 92 on. The new one leads its targets, and side-steps in the fights from level 27 on.
     - 06 to 10 keep their timing: the jumps' button, plus the A presses kept for two talks. 11 on were worked out again
       with the run-copy autopilot along the same routes. The ends of 16 on move by between 1500 retraces
       earlier (22) and 1060 later (29).
     - Juno ends 29 with 8448 health and 231 rounds (before: 8103 and 221).
   - The aim lock's fix (2BAA0.c and modules 13-17 and 53) is in; 06-10 play the same with and without it. The 13 bodies
     matched beside it change nothing either: the same input gives the same health and position at each of 738 logged
     places to retrace 99800, and the same random numbers on the 43016 retraces compared.
   - `--toggle1` stays in the exe, though no scenario uses it: the aim lock and the turn limit beside it run for player 1
     only with the option off, and input recorded before this stage needs it.
   - **Level 241's way on.** Its sequence 0 has nine paths: eight move the panes over the eight alcoves, one a character.
     Each target's flag takes away one pane only (0x18 path 0, 0x19 3, 0x1A 4, 0x1B 7, 0x1C 1, 0x1D 6, 0x1E 5, 0x1F 8).
     - The pane before the exit at 477,156,-775 is path 4, so one target is enough: level 129's at -1163,341,379
       (1024 health, four pistol hits), in reach from the block at -736,352,11.
     - Game flag 0 is set by no target. Only sequence commands set it (0x78; all sequences of the ROM were parsed): level
       241's sequence 1 at 12.0 s and sequence 4 of levels 240, 378 and 380 at 12.6 s.
     - Over the alcove's sill (z -751, too steep to walk: a jump) the exit leads into the story: levels 378, 379, 344,
       380, 345, 380, about 4300 retraces, then back to the alcove at 484,47,-790. Flag 0 is set by then: the door at
       1903,54,-64 opens, and level 84, a hangar with a pod, loads.
     - The exit's table entry names level 122 in its low byte; its high byte (entry byte 0xB) is 1, so the level is
       0x17A = 378 (corrected in stage 3zm: no other choice is made on this visit).
     - New in a run: only module 048 (the afterimage effect, in levels 344 and 345). Its data is C data on the host, with
       one byte read as a byte; it reads no table and no entry bytes.
   - New scenario 30 (from **28's** end, not 29's, which is a dead end; read 69640, to retrace 153100): the target, the
     alcove, the scenes, and the door to level 84, with Juno at 5504 health and 290 rounds.
   - **The see-through difference of stage 3zk, answered.** RT64's pixel shader (RasterPS.hlsl) seeds each pixel's random
     number with the frame count, its place and the draw's number in the frame (`instanceIndex * y * x`). That number
     feeds the alpha dither and alpha compare, so one more draw before a see-through one changes its grain.
     - Proved at 36978 by taking 007's box back to its old widths: with RT64 as it is, 1500 pixels outside the box
       differ (largest 33 of 255); with a test build whose seed leaves out the draw's number, none do.
     - It is not a port fault. A picture with see-through things may change by such steps whenever a draw before them
       comes or goes.
   **Stage 3zm** (round 122): level 84's pod and what follows it, the pause screen's slots, level 130's way to 131.
   - **Level 84** (a hangar) has two exits. One at -11,-1035,-4099 goes back to level 241 (entrance 5). The other, at
     -33,-1168,-3402 beside the pod, has radius 238, needs no flag and no direction. Its entry names level 0x155 = 341,
     sequence 1, and region 5: the first use goes to level 341 and marks region 5 done for this character; later uses go
     straight to the end of the area. The pod itself (behaviour 95, module 073) only draws its engines' glow: no trigger,
     no flag.
     - The first use ends the area: the end-of-area statistics screen comes up over level 84 and waits for A or Start.
     - Level 341's sequence 1 (about 26 s, the pod leaving) sets game flag 0x60. Then, unless flags 0x5A, 0x5B and 0x5C are
       all set (level 212), the game goes to level 127 in mode 5: the character room, with the selected character's
       display (module 041) beside a walking figure.
     - With flag 0x60 set, the next load gives character 1 level 135 next (a 43.5 s scene, then level 158).
     - A pressed in the room (from retrace 155894 on) changed nothing up to retrace 167000 in a run. How the room is left
       is still open.
   - **Port fault fixed: closing the pause screen faulted.** Opening it (Start) moves modules 003, 004, 008, 013, 014 and
     016 into slots (runlink_module_move_to_slot: their code's memory is freed, their data, bss and relocations stay) and
     loads 018, 019, 020 and 038 over their code. Closing it, module 012 calls runlink_slots_unload_all, and 51AD0.c's
     runlink_module_load_from_slot reads each module's code again and walks the relocations in its block. The host's
     blocks hold no relocations, so the walk read a garbage symbol index and faulted in runlink_reloc_target (read of
     0x80CE6600 at retrace 154136). runlink.c now has its own runlink_module_load_from_slot (made weak in 51AD0.c by
     stage2.py's WEAK list): the original's heap steps (the slot's copy freed with the free timer off, the whole block
     taken again at the same address, the extra relocations' buffer taken and freed) and bookkeeping, with no relocation,
     no data reset and no init entry, as the ROM keeps a slotted module's data. A slotted module's run entry loads it back
     first, as the ROM's runlink_module_run does. In a run the six modules come back at retrace 155168 with no fault.
   - **Widths.** Modules new to a run: 018 (settled in round 120), 019, 020 and 038 (C data, read at its own types; 020's
     entry bytes through its entry view), 041 and 135 (the character room; 135's entry views and .data runs were already
     there), 022, 064, 088 and 118 (level 131). One fault, from mt122: func_8006E188's marker shapes for line types 4-7
     (D_800A6968, D_800A698C, D_800A69AC, D_800A69CC) were guessed as words; the matched code reads them only as s8 pairs
     through `pat` (`lb 0`, `lb 1`), and the ROM's bytes are small signed pairs (1 3 0 2 ...). They are bytes now.
   - **Level 130's way on.** Its id 426 is a weapon chest (module 082, kind 8: weapon 14), opened with A from its front;
     id 478 is a static prop that wants nothing. The passage south of the chamber (x -2186..-2122, z -5210 to about
     -6175) is 48 high: standing Juno is 53, crouched 39, crawling 26, so any character crawls through crouched (C-down).
     The exit to level 131 (-2148,33,-6332) needs no flag. Level 131 is a robot section (modules 118 and 088).
   - Correction to stage 3zl: the exit's level is 0x17A (above); there was no choice made on that visit.
   - New scenarios: 31 (from 30's end, to retrace 156500): the exit beside the pod, the end-of-area screen, level 341's
     scene and the character room. 32 (from 28's end, 29's route, to retrace 157200): Start and Start in level 130's
     south chamber (the pause screen, the slot fix), then the crawl down the passage to level 131.
   - Scenario 11's first checkpoint is at 45840 (the ant in view; was 46070) and 17's chest at 59200 (its text box shown;
     was 59210).
   **Stage 3zn** (round 123): out of level 127 (the character room), Vela's start (levels 66, 67, 4, 5),
   scenarios 33-34.
   - **How level 127 is left.** Level 341's sequence ends with level 127 in menu mode 5; mode 5's menu set is module 058
     (59060.c's menu_set_open, menu_set_results and menu_set_close send mode 5 to func_m058_00000, 00134 and 00894).
     The room's camera is module 135's behaviour 0x46 (func_m135_002BC):
     - L, R or the stick turn it between the characters on show (a target shows only while its flag in
       rl_m135_02A78 is set and the one in rl_m135_02A84 is not). A zooms onto the one shown (camera flag 2); B takes
       the zoom back. A again (flag 2 set) chooses it (flag 4) and plays its chosen animation.
     - With flag 4 set, module 058 waits 480 frames, or less if A is pressed on a later frame, fades out for 80 frames
       and calls level_goto with the chosen character's next level (character {1, 0, 2, 0}[target], mode 16). B in the
       room (not zoomed) goes back to the first unlocked level when D_800FF311 is set.
     - Round 122's run pressed A once after the room had loaded (two of its presses came before it): that was the
       zoom, never the choice. Three presses (zoom, choose, go) leave the room; the character shown first is Vela.
   - **Vela's start.** The room's level_goto leads to level 66 (a 38 s scene round a ship in space; its sequence ends
     with command 0x7A to level 67), not to level 135 as stage 3zm guessed from the next-level table.
     - Level 67 is a round hall. Vela starts on its centre pad (-334,-756,155) with the pistol (100 rounds) and 8704
       health; a talk follows (A pages it on, about twenty presses). The pad lies 59 units below its rim (y -698): a
       jump (C-up) gets onto it. The ring rises to y -677; the gallery with the three doors is at y -541, and the only
       stairs up are under the centre door (x -300 to -150, z 1050 to 1200; the slopes by the side doors are too steep).
     - Exits: 667,-475,1310 to level 4 behind a door that needs nothing; -1147,-487,1318 to level 51 (entrance 3) and
       -227,-478,1332 to level 74, both behind doors that need item 5.
     - Level 4 is a ring-shaped station: a gallery at y 570 along its north side, floors falling to y -48 in the south,
       and a balcony at y 700 round the south edge. Exits: back to 67 by the start, to level 5 by the gallery's east
       door (1208,568,926: item 3, group 5) and at 2624,-1,-351 (door at 2632,-48,-406: group 2, troop 18's five
       members of 768), to level 69 at -2651,60,-385 (door at -2644,-48,-412: group 1, troop 19's three), and to
       levels 5 and 69 from the balcony (doors needing nothing).
   - **Widths.** Module 015 (Vela's control, the twin of Juno's 016) runs for the first time. All its data is C, read
     at its own types; its host forms (the flag word's halves and bytes, PART_BYTES4 for the part sets' words) are the
     same five PORT_HOST blocks as 016's and 017's. No other module is new to a run: levels 66, 67 and 4 use modules
     the scenarios have run before. No port fault was found.
   - The split of 69050.c (its code from 0x8006EDF0 on is now 6F9F0.c) moved none of the code the port's comments
     name: FadeTransition, the ripple views and ScreenLine are still in 69050.c.
   - Runs that stop writing: twice (rounds 122 and 123) a run-copy run's output stopped in the middle of a line during
     a burst of diagnostic lines just after the boot, with no watchdog line (the exe's host_log is a plain write to
     stdout, so when the pipe stops draining the game thread waits in it, and the watchdog's own message waits behind
     it). The cause of the stall was not found. The runner is not exposed to the wait: run_exe reads the output on its
     own thread and stops a run whose retrace lines stop for `hang` seconds, whatever stopped them.
   - **Level 4's troops.** Walking east along the gallery and down into the bowl brings both troops out. Fired at as
     they came (Z), troop 19 was done at retrace 166550 and troop 18 at 167038; each set its group's door count to 0
     (obj_group_countdown), so the doors to level 69 and to level 5 opened. Vela left at 6400 health; the floor's east
     door led to level 5 (loaded at retrace 168082; Vela at -1266,-478,-1820). Level 5 runs no module new to a run, and
     no port fault was found.
   - New scenario 33 (from 31's end, to retrace 163600): the room left as Vela, level 66's scene, level 67's talk,
     the jump, the stairs and the door, and level 4's start. Its input ends at read 79000, where 34's begins.
   - New scenario 34 (from 33's end, to retrace 168800): level 4's gallery, the two troops, the east door and level
     5's start.

   **Stage 3zo** (round 124): level 5's ways on, level 4's gallery door, the output stall, scenario 35.
   - **Level 5.** Vela starts at entrance 1 (-1266,-446,-1820) in a low corridor (y -478 to -440) along the level's
     south side. From the level's map entries:
     - The exit to level 7 (2646,132,-251) is behind the door at 2567,79,-278 (item 1, group 1). Group 1 is troop 21
       (home 186,-294,-884, four members), so the door opens when that troop is done.
     - The exit to level 10's entrance 0 (2688,-404,-1771), at the corridor's east end, is behind the door at
       2674,-491,-1798 (item 1, group 2). Group 2 is held by a module 125 target switch at 2620,-382,-1591.
     - The exit to level 10's entrance 1 (2505,363,-2206) is behind an open door (item 0) on an upper corridor
       (y about 294). No floor was found that connects it with the low corridor: the steps under it end at y -165.
     - The doors back to level 4 include the west one at -1394,79,-323, which needs item 3.
   - **The switch.** Module 125's timer counts down while 0 < hp < max and refills hp when it runs out; hits do not
     restart it. With 12 x 256 hp, the switch needs twelve pistol hits within about 122 retraces. Aimed runs (the
     autopilot aiming from the racer's own aim angles) hit it only about once per 40 retraces, three hits before
     each refill. So the pistol, as the runs fired it, could not open group 2's door. The refill is the module's own
     rule (its code is the ROM's); no port fault was found in it. Whether another weapon is meant for it is open.
   - **The way north.** The level's floor triangles show that the "steps" north of the corridor at x -300 to -100
     and x 1200 to 1400 are a 127-unit ledge (y -431 to -304 at z -1530) under a 52-degree ramp. A run there
     bounced at the ledge. The walkable way is the gentle ramp at x 200 to 360: y -430 at z -1540, -298 at z -900
     (troop 21's home), -107 at z 0. From there a floor runs east along z 0 to x 2400 and south up to the y 80 floor
     with the level-7 door.
   - **Troop 21.** Its members fire at Vela from across the level (shots from 600 or more units away). Aimed runs from
     three stands on the ramp killed none of them: no member's object flag (ids 0 to 3 of level 5's region) was ever
     set. Vela died at about retrace 173200, and the level restarted. The way to level 7 stays shut.
   - **A countdown that is not a way on.** At a level change or restart, the dying level's teardown unlinks every
     troop member. The last member unlinked (func_m003_098A0, with all members spawned) calls func_m003_09840 with
     flag 0x10, which counts its group down on the old door object, and that object is freed next. So the logs of a
     restart show troop 21 "done" and its door's count at 0 even though no member died. The reloaded level's door
     is shut again. This is the game's own order (the same code); level 4 (region 0) and level 5 (region 1) reserve
     separate object-flag ids, and the ids do not overlap.
   - **Level 4's gallery east door** (1208,568,926: item 3, group 5). Behaviour 7's update (25A70.c func_80025A08)
     keeps a door locked while its item is non-zero. It unlocks when obj_group_countdown brings its group's count to
     0, or (for item 2 or more) when the player has item (item - 2), checked by character_has_item. No object in
     level 4 holds group 5 (troops 18, 19 and 20 are groups 2, 1 and 0, and there is no module 125), so the door
     needs item 1, a key. The only key object of that kind (module 108: key = type - 600) is in level 59, which is
     reached from levels 58, 60, 316 and 317; module 007's hint action 0 also gives item 1. Not reached in a run.
   - **The output stall.** Sixteen boots to retrace 400 with the burst of diagnostic lines (six one after another and
     five pairs started together) gave no stall, and all their output was identical. The stall could not be made
     again, so no change to host_log could be proved, and none was made. The runner already stops a run whose
     retrace lines stop (stage 3zn).
   - **Widths.** No module, level kind or effect is new to a run: level 5 installs only modules that earlier
     scenarios have run, and no port fault was found.
   - The live DLL (port/live) is unchanged since commit 3ccd77f; the round's runs use round 123's build of it.
   - New scenario 35 (from 34's input end, to retrace 172600): level 5's low corridor east, the ramp north, and the
     fight with troop 21's fire from three stands on the ramp. Its input ends at read 83600.

   **Stage 3zp** (round 125): weapon 2 from level 69's chest, level 5's switch, level 10, scenario 36.
   - **Weapons.** At level 5's start Vela owns only weapon 0 (the pistol, 76 rounds). The weapon table (0x30 bytes
     an entry at 0x800A1490) gives the pistol strength 1 and cooldown 12; weapon 2 strength 1, cooldown 4 and no
     heat; weapon 8 (a thrown bomb, object 0x72, behaviour 155, module 102) strength 10. Ammo pickups (module 072)
     only add rounds to a weapon already owned. Weapons come from chests (module 082, the kind picks the weapon):
     level 67 has a kind-5 chest (weapon 8), level 69 a kind-2 chest (weapon 2) at 311,186,-3613.
   - **Why the pistol cannot open the switch.** In func_80037550 (2BAA0.c) weapon 0 fires only while its heat (an
     8-bit racer field) is below 0xD3; each shot adds 0x2A and the heat falls by one a retrace. So after six quick
     shots it fires once per 42 retraces: within module 125's 124-retrace timer at most 8 of the 12 hits it needs.
     A run with the pistol measured exactly that (8 hits, then the refill). So the switch is meant for a faster
     weapon, and the nearest is weapon 2 in level 69.
   - **The way to it.** Level 4's door back to level 67 needs item 5, so level 67's chest is out of reach. From
     level 5's west exit (to level 4 entrance 4), round level 4's bowl to its open west door (troop 19 done), into
     level 69 (entrance 0). Its lower corridor (floor 166) ends in a 22-unit lip up to the chest's room (floor 186);
     a jump takes it. A chest opens on A when the player stands within the view's radius of a point 33 units in
     front of it, facing it. The opening holds the player until A, B or Start is pressed (module 082's phase 3).
   - **The upper corridor** of level 5 (y about 300, with the open door to level 10's entrance 1) starts at level
     5's entrance 2, which is reached only from level 4's balcony (y about 700); the balcony is reached from level
     69's upper corridor or level 5's upper corridor, not from level 4's bowl. It was not needed.
   - **Troop fire** (module 003): a member fires only while it sees its target: within its home's range, within its
     view angle, and with nothing on the line between them (collision_line_test_objects); a shooting animation
     with a firing part also needs 275 to 1200 units. Cover is anything on that line.
   - **The switch with weapon 2.** With B (next weapon) weapon 2 is in hand; from 2411,-448,-1633 the switch took
     twelve hits in 52 retraces, group 2's count reached 0, the door at 2674,-491,-1798 opened, and the exit took
     Vela to level 10's entrance 0. Level 10 draws normally.
   - **Widths.** Levels 69 and 10 install no module that earlier scenarios have not run, and no new level kind or
     effect was seen; no port fault was found. The live DLL (port/live) is unchanged since commit 3ccd77f.
   - New scenario 36 (from 34's input end, to retrace 185100): back through level 4 to level 69's chest, weapon 2,
     level 5's switch and door, level 10. Its input ends at read 89600.

   **Stage 3zq** (round 126): level 10's shield troop, back to level 5's deck for weapon 2's rounds, scenario 37.
   - **Level 10** (from its map). Entrances 0 (-467,177,-3414, lower west), 1 (-420,460,-3777, upper west), 2 and 3
     (east). The lower corridor (floor 166) and the upper corridor (447 to 455) are not joined by any floor. Exits:
     lower west to level 5 (entrance 4), lower east (1843,242,-3405) to level 8 entrance 0 behind the door at
     1831,166,-3411 (item 1, group 1), upper east to level 8 entrance 1 and upper west to level 5's upper corridor
     (both doors item 0). Troop 10 (home 971,176,-3411, kind 156) holds group 1 with three members (2560 health
     each) standing across the lower corridor at x 1530 to 1558; troop 9 (kind 286, one member) is in the upper
     corridor. No module is new to a run.
   - **Shields.** Kind 156's members carry shields. A member's collision set has seven spheres whose damage-pass
     byte (sphere 0x2F, from the model point's 0x06 by func_80007528) is 0x64 for six and 0 for the shield. In
     func_8007A534 a type-0xA2 shot that meets a sphere whose byte is 0 stops there with no damage. Both the pistol
     and weapon 2 fire type 0xA2, so shots from in front stop on the shields: a run with weapon 2 and 100 rounds,
     firing from x 1445 to 1514, did no damage to any member, and Vela died under their fire within 350 retraces. Only
     shots from beside or between them reach a body sphere (a pistol run got 5 hits in 80 retraces), not enough
     for 30 hits before she dies. Their spheres (radius 50) close the corridor from z -3281 to -3497, and the south
     strip's overhang leaves no headroom past them. This is the game's own rule, not a port fault.
   - **Restarts keep rounds.** A death restarts the level (continues 1, region 8, saved level 67) with 8704 health;
     the pistol is refilled to 100 and weapon 2 keeps the rounds it had.
   - **Level 5's deck.** Three weapon-2 pickups (module 072, 50 rounds each, at most 100) lie on the y 80 deck near
     2450,80,-660. From entrance 4 (the trench, y -478) jumps (C-up) get Vela out, west along the low walkway, up
     the ramp at x 250 (the block at x 446 to 704, z 0 to -300, stops the way east at y -26), east along the floor
     at z 120, and at x 2300 jumps take her up the steps (-120, -61 at z 50 to 100, -3 at z 0 to -100) to the
     deck (z -150 on). The deck is not joined to level 5's upper corridor (y about 300, z -2170 to -2390, x -1479
     to 2647), which runs between level 4 (entrance 5) and level 10's entrance 1; its ends are the only ways into
     it. So the way round troop 10 is level 10's upper corridor, reached through level 4 (stage 3zp: its balcony from
     level 69's upper corridor) or level 8 from another side. Not reached in a run.
   - **Widths.** Levels 10 and 5 install no module that earlier scenarios have not run, and no new level kind or
     effect was seen; no port fault was found. The live DLL (port/live) is unchanged since commit 3ccd77f.
   - New scenario 37 (from 36's input end, to retrace 188000): back west to level 5, its trench, ramp and steps to
     the deck, and both weapon-2 pickups (100 rounds). Its input ends at read 91200.

   **Stage 3zr** (round 127): troop 10's shields beaten from in front, level 10's east door, level 8, scenario 38.
   - **What passes a shield.** In func_8007A534 (7A7D0.c) a shot that meets a sphere with no line hits, or whose
     damage byte is 0, stops there if it is type 0xA2 or 0xA3 while the target has health; any other type goes on
     to the damage step, where the byte (0 %) makes the damage 0 and the shot is spent. So no line shot passes a
     shield. Zone damage (func_80029CFC, 291B0.c: explosions, barrels) reaches behaviour-24 members through
     obj_apply_damage with no sphere test, but the only bomb (weapon 8) is in level 67's chest, behind level 4's
     item-5 door. Item 5 (character item 3) is not a key object: no level map has a type-603 key.
   - **The upper corridors** do not go round troop 10. Levels 69 and 10 share one corridor plan (floor 166 below,
     447 to 463 above, not joined). The upper network (level 4's balcony, level 5's, 69's and 10's upper corridors,
     levels 8, 103, 51 and 52) is entered only beyond troop 10 (level 8) or through item-5 doors, and no level on
     the way has a lift (behaviour 49) or other mover.
   - **Level 7** (behind level 5's deck door at 2567, troop 21's group): exits to level 11 (door 732, item 1) and
     back to level 5's entrance 3; two troops. Level 11 leads on to levels 50 (item 0) and 91 (item 3). Not needed.
   - **Under the shield.** A kind-156 member's seven spheres (a run-copy dump): the shield (radius 31) sits 31 in
     front, 55 up; the two leg spheres (radius 12) sit 2 in front, 12 to each side, 15 up, below the shield's
     bottom (24 up at its front). A shot from in front at 120 to 160 units, aimed at a leg, passes under it: weapon
     2 kills a member in about ten shots (2560 health, 256 a hit). The third member stands on a floor 21
     higher; from the lower floor at 1420 to 1470,-3375 the shot
     to its legs is near level and clears both the lip and the shield. A killed member drops a 50-round weapon-2
     pickup. The members turn to face Vela but never move.
   - **The restart.** After a death the game waits for a button (Z here) before the level restarts, with 8704
     health, the troop whole and one continue fewer. So she stands under their fire first, dies with the 3328
     health she came with, and fights from the restart.
   - **Widths.** Levels 10 and 8 install no module that earlier scenarios have not run, and no new level kind or
     effect was seen; level 8 draws normally. No port fault was found. The live DLL (port/live) is unchanged since
     commit 3ccd77f.
   - New scenario 38 (from 37's input end, to retrace 195600): back to level 10, the death and restart, the three
     members, the east door and level 8's entrance 0. Its input ends at read 95000.

   **Stage 3zs** (round 128): level 8's speaker and chest, troop 21, level 7, scenarios 39 and 40.
   - **Level 8's lower floor** is a trench (floor 21) running from the east door to the west door, crossed by a
     walkway at 47; the north floor holds the speaker and a chest, the south floor a pickup. Its only ways on are
     back to level 10 and the west door to level 89, which needs character item 2 (door item 4: a key found only in
     level 205). The upper walk (653) is not joined to the lower floor. No troop, no hits on Vela.
   - **The speaker** (module 032, behaviour 90) is active while she lacks character item 1; it starts its talk by
     itself when she comes near, and with A through the talk its hint (module 007, action 0) gives item 1 in a box
     that waits for A. Item 1 is door item 3: level 5's west door, level 4's gallery east door, level 11's door to
     level 91.
   - **The chest** (module 082, kind 0) gives weapon 3 (strength 5, ten rounds) when A is pressed 33 units south of
     it facing north; its box closes with A. The south floor's pickup (type 0xE7) raises weapon 2's capacity from
     100 to 150.
   - **Item 5** (character item 3, which level 4's door to 67 and the west doors of levels 51 and 69 need) comes only
     from a kind-6 chest, and the only one is in level 170.
   - **Troop 21** (level 5's deck door at 2567): four members of 2048 health that roam the lower floor and fire a
     spinning shot (module 131). Weapon 2 from far mostly misses; weapon 3 at close range, then the game's own aim
     (a walk at the nearest member with Z taps) beats all four. A killed member drops weapon-2 rounds. With the
     group's count at 0 the deck door opens, and the exit behind it leads to level 7's entrance 0.
   - **Widths.** Module 131 is the only module new to the scenario set (level 8 and level 7's load install none):
     its setup, state and shot structs hold 32-bit words and pointers, the transform is 0x18 bytes on both builds,
     and its hit buffer already overlays the host HitResult's extra word. No new level kind or effect was seen. No
     port fault was found. The live DLL (port/live) is unchanged since commit 3ccd77f.
   - New scenario 39 (from 38's input end, to retrace 201600): level 8's speaker, chest and pickup, then back east
     through level 10 to level 5. Its input ends at read 98000.
   - New scenario 40 (from 39's input end, to retrace 208500): level 5's deck pickup, troop 21, the deck door and
     level 7's entrance 0. Its input ends at read 101500.

   **Stage 3zt** (round 129): level 7's two troops, a planned restart, level 11's walkways, scenario 41.
   - **Level 7** is a round hall. Vela comes in at entrance 0 (2782,-20,-393, east) with 1920 health, 66 pistol
     rounds and weapons 2 and 3 empty. The west door (732,-34,-391: item 1, group 1) leads to level 11; the east
     door back to level 5. Troop 22 (home 1910,-32,-389, five members of 768 on the floor) holds group 1. Troop 23
     (home 1821,409,-402, ten flyers of 512 that hover at y 153 over the hall's middle) holds no door. Both fire
     type-162 shots (256 a hit); standing still at the entrance she is dead by about retrace 209000.
   - **Pickups.** Crates (behaviour 54) carry weapon 2's rounds (2511,34,-256: 50) and four healths (+256 each);
     the pistol's refill lies on the floor by the entrance (2649,-498). Jumps (A) get her onto a crate. Each load of
     the level brought back the weapon-2 crate and the refill; the healths by 2014,-501 and 2565,-470 came back on
     the next load but gave nothing on the one after.
   - **The planned restart.** A death and a button press restart the level at entrance 0 with 8704 health, the
     pistol full and the troops whole; weapon 2 keeps its rounds. It spends the region's last continue (region 8,
     saved level 67): a second death, in level 7 or 11 (the same region), loads level 67. So the first life fetches
     weapon 2's rounds, and the second fetches them again (100), then aims at troop 22's nearest member from the
     refill: troop 22 is done at about 210500 (door 732's count reaches 0) and troop 23 at about 211000, with 4096
     health left. The troops stay done when the level loads again.
   - **Level 11.** From entrance 0 (-56,-116,-34) the way to level 91 (door -1921,-141,-77, item 3: Vela has
     character item 1) and to level 50 runs over narrow walkways at y -141, diagonal strips about 80 wide that join
     at the points of the behaviour-25 entries (behaviour 26 marks the strips). Below them is a floor at about -462;
     falling to it kills her. Five troops of three flyers (homes at y 727, z 588 and 760, x -525 to -1263) wake when
     she comes within about 500 to 600 of a home and drop into a column there, shooting (256 a hit). With the
     pistol from the walkway's first junction (-297,178) troop 45 was done in about 300 retraces for 5 to 7 hits.
     With about 4900 health at most from level 7's pickups, five troops cost more than she has,
     and there is no continue left. Healths elsewhere in the region: three (+1280 each, entry byte 1) in level 4 at
     about 228,-6,-1947 and a health upgrade (id 233) in level 69 at 1700,186,-3800. Not taken in a run yet.
   - **Widths.** Levels 7 and 11 install no module that earlier scenarios have not run (level 7's load: 72 modules
     run before it; 109 and 102 later, both run before), and no new level kind or effect was seen. No port fault
     was found. The live DLL (port/live) is unchanged since commit 3ccd77f.
   - New scenario 41 (from 40's input end, to retrace 212000): level 7's first life, the restart, the second life's
     pickups and the fight, a health crate, door 732 and level 11's entrance 0. Its input ends at read 103280.

   **Stage 3zu** (round 130): more health for Vela (level 69's upgrade), level 11's five troops, scenarios 42 and 43.
   - **Continues** (45750.c). level_load_pending sets D_800A3280 to 2 only when the new level's region (the level
     header's region, leveltable_region) differs from the current one (D_800FD7A4, not 0 or 0xFF), or after a game
     over; the same branch saves the level as the region's restart point and calls settings_clear_stats, which
     clears the region's bits and every object flag. level_next_select spends one continue per restart; with none
     left it loads the saved level with the game-over flag set, so the region starts over and its troops come back.
     No item gives a continue. A run copy printed every level's region: levels 4, 5, 7, 8, 10, 11, 50, 67, 69, 70
     and 91 are all region 8, so no level within reach gives one back.
   - **Health.** Module 104's kind 0xE9 (a health upgrade, once: a game flag remembers it) adds one upgrade and sets
     the health to the new maximum, (n * 5 + 4) << 8: for Vela 8704 -> 9984, a full refill. The small healths (+256,
     size 1 +1280) are freed when taken unless their entry asks for a respawn. So the way to more health is level
     69's upgrade at 1700,186,-3800, just south of its entrance 0 over a lip that a jump takes.
   - **The way there and back** from level 11: level 7 (entrance 1 to its east exit), level 5 (the deck, the steps,
     the floor at z 120, the ramp at x 250, the low corridor west), level 4 (entrance 4, round the bowl's south to
     the west door) and level 69; back by level 69's east exit to level 4's entrance 1 and round the bowl the other
     way. No troop is left on the way and no hit is taken. Level 5's three deck pickups (weapon 2, 50 each, taken
     in earlier scenarios) were there again, and level 7's pistol refill too, so she comes back with 150 and 100
     rounds.
   - **Level 11's troops** (module 003, func_m003_148C0, with the home data module 136 builds from the map entry):
     wake kind 1 (the closest player), a zone at the home's x and z, 832 below it (y about -105), radius 512 in x/z
     and 176 up and down. So a troop wakes when she comes within 512 of its home anywhere on the walkways, and
     every junction is within 512 of some home: all five troops (41 -896,588; 45 -525,588; 43 -1263,588; 42
     -1078,760; 44 -723,760) must be met. Their members drop 800 below the home and fire from there (256 a hit).
     Woken two at a time at the second and fourth junctions they took her from 9984 to 512 health; from stands
     chosen inside one home's range and just outside the other's (-438,328 for 44, then the junction for 41;
     -794,326 for 42, then the junction for 43) only to 5120. (The other troop's members still fired at her at
     both stands, though she stood 527 and 537 from its home; what woke them was not traced.) Troop 45 (the first
     junction) is done before the trip, with the pistol, and stays done (its object flag).
   - **The aim.** The run copy's aim autopilot now skips members whose troop home is still waiting (home byte 0x30
     = 0) and fires only when it has a target, so no rounds go to sleeping members (round 129's run had emptied
     weapon 2 on them).
   - **Level 91** (region 8: no continue). Vela arrives at entrance 0 (3655,83,-958) in a corridor (y 74, x 3600 to
     3700) running south to z about -1580; the exit to level 70 is at 5122,129,-1363, at the end of another corridor
     (x 4150 to 5250) reached from the lower floor south of it. A troop of one (kind 120) on a ledge at
     3132,503,-1552 hits her every few hundred retraces in the corridor. Not played on yet.
   - **Widths.** Levels 69, 4, 5, 7, 11 and 91 install no module that earlier scenarios have not run, and no new
     level kind or effect was seen. No port fault was found. The live DLL (port/live) is unchanged since commit
     3ccd77f.
   - New scenario 42 (from 41's input end, to retrace 221400): troop 45 from level 11's first junction, then back
     through levels 7, 5 and 4 to level 69's health upgrade. Its input ends at read 107950.
   - New scenario 43 (from 42's input end, to retrace 233700): back to level 11 with the pickups, its four troops
     from four stands, the walkways west and the door to level 91. Its input ends at read 114000.
   **Stage 3zv** (round 131): saved states in the runner, level changes by `goto`, main's data words into modules,
   scenarios 44-46.
   - **Saved states** (host.c, os_thread.c, stage2.py; docs/runner.md "Saved states"). At an idle moment of the host
     loop (every game thread switched out) the exe can write the whole machine to a file and a later process of the
     same exe can go on from there: RDRAM and the RCP's registers (pages not all zero), the writable data of every
     object but host.o (stage2.py links them between marker objects, state_a.o and state_z.o: .data, .bss and the
     sorted .data$jfg* sections of the modules' C data; the link map is checked; game, module, libultra and platform
     objects are built `-fno-common`, so no common symbol lies outside), every game thread's stack and switch record,
     and the renderer's two frame counts. The game threads now run on the exe's own fibers, with 1 MB stacks at fixed
     addresses from 0x58000000 (a guard page under each; an asm switch that keeps ebx/esi/edi/ebp, MXCSR and the x87
     control word, and the TEB's stack fields), so the pointers into them stay valid in the next process. Host-only
     caches go to `.data$zzhost` (assets.c's width maps; runlink.c's copy of the modules' initial C data, made again
     before a restore). A state carries a key (the runner's hash of exe, DLLs and settings) and a hash of controller
     1 at every read before it; a run whose key or input differs refuses it (exit 6).
   - **The renderer's noise.** A resumed run first drew the see-through weapon panel and the character room's static
     with other noise: RT64 seeds the combiner's NOISE input and its random dither from each framebuffer renderer's
     count of frames (RasterPS.hlsl). jfg_live.dll's new `jfg_live_counters` reads the two counts at a save and sets
     them at a restore (port/live: the DLL is built into JFGPortBuild\ug131).
   - **The proof.** The whole set with `--states --shared` (one run, round 131): every scenario passed against the
     lead's references, in 1190 s (the lead's last power-on run of 01-43 the same day: 11838 s of runs, 3.3 hours).
     Byte for byte against that power-on run's pictures: 514 of 544 the same, all window pictures among them; 30 of
     the game's own pictures (in 12, 13, 14, 22, 24, 33, 34, 36, 38, 41, 42) differ only in column 319, which the game
     never draws (1 to 153 pixels: content left there from earlier frames by RT64's copy of the framebuffer, which no
     state holds). 13 and 34 run from the power-on with this build are byte-identical to the lead's run, so the build
     changes no picture; the column is the one thing a resumed run still draws differently. Open: the runner keeps
     the power-on as its default until that is settled.
   - **Level changes by `goto`** (host.c `--goto`; scenario setting `goto`). From a chosen retrace the exe sets what
     level_goto sets (level, entrance, character, menu mode, region) with a countdown of one frame, so the game's
     level_load_pending makes the change; a run with gotos logs each level as it begins. A tour of all 412 levels
     from 06's input (500 retraces each, no window) listed the modules each one installs.
   - **Main's data words into modules.** The tour stopped in levels 106, 126, 138, 195, 211, 303 and 382 with
     "module call from 0x4004EC24: not in the site table" (effect_slot_start, 6F9F0.c). The ROM's import table has
     three R_MIPS_32 entries for main's data: the effect slots' handlers D_800A6E1C[0..2], pointing into modules
     151, 143 and 65. The ROM's install applies them, its release points them back at the trap, and
     runlink_load_target_module installs the module when a caller finds the trap there. The port never wrote them,
     so a slot's handler was the trap, called from a site the table can't name. Now stage2.py lists the words
     (`port_rl_words`, from the user's ROM) and runlink.c writes them at install and release, with its own
     runlink_load_target_module (made weak in 51AD0.c). The seven levels load; module 65 runs for the first time.
     The whole set's pictures are unchanged.
   - **Level 45** still faults in func_800275E8 (25A70.c): its entry's target word (+0xC) is 0x51F00000, not an
     object. Not yet traced: it may be the goto (a level entered without what normally comes before it) or the port.
   - **New scenarios 44, 45 and 46** (from 08's end, 08's input, Juno standing): 31 levels by goto, 700 retraces
     each, a checkpoint 600 retraces after each change (n64 pictures). They run 40 modules no other scenario runs:
     005 023 027 031 039 043 050 053 060 065 067 068 074 075 077 086 090 097 103 106 108 110 113 114 115 116 120
     124 127 129 132 134 138 141 143 145 146 149 150 153. No fault, no module data word to anything unknown, no
     asset width conflict and no renderer complaint in their logs; 36 modules have still never run. No references
     yet (to be blessed).

   **Stage 3zw** (round 132): level 45 traced, the module data widths of the modules run since round 131, goto with
   a menu mode, scenarios 47 and 48.
   - **Level 45's fault is the game's own.** The level's one sequence (0) spawns its path objects through
     anim_path_spawn_object (76C20.c), which hands spawn_object a 10-byte entry on its stack; path 1's object
     (behaviour 64) runs func_800275E8 (25A70.c), which reads a target pointer at +0xC and three bytes at +0x10, past
     the entry. In the ROM's frames (anim_path_spawn_object 0x40 with the entry at sp+0x30; sequence_paths_create 72,
     s1 saved at 36; sequence_start 24; anim_paths_spawn_all 32) +0xC is the slot of sequence_paths_create's saved s1,
     which holds level_load's s1, the level header's address, and +0x10 is a0's home. The ROM then reads the header's
     byte 0x3A (2) and word 0x6C (0x01000100) and loads through 0x01000108: a TLB miss, as the game maps no KUSEG
     pages (osUnmapTLBAll; only the debug map). The port faults in the same function, on another stale word. No exit
     in any level's map leads to 45 and no other sequence starts there: the level is not reached in play. goto is
     not the cause (level_goto also starts sequence 0), so neither the port nor goto is changed.
   - **m060's lists were words** (stage2.py MODULE_REGION_WIDTHS). spawn_level_replacement (59060.c) reads the
     replacement lists of m060 (s16 [4]: object, two values) through the table func_m060_00000 returns; as words each
     entry's object and first value were swapped, no object matched a case, and levels 110, 144, 145, 200, 221, 270,
     355 and 356 spawned none of their replacements. A run copy's print of the entries, before and after: object 30
     against 251, 255, 252, 293, 828 and 169. These levels now install m104, m107 and m132 as well. (No scenario
     reaches them but the new 47.)
   - **The width audit.** The modules first run in round 131: m031, m067, m068 and m143 had their widths from
     earlier rounds, m060 is fixed above, m053's .data is read by no code, m065's assembly data is not built (its
     NON_MATCHING C defines it) and m127's is all zero; the rest have their data in C. Bit-field views
     (bitfields.py) and call arguments (argcheck.py) show nothing new for them: their flag words are declared in
     the same order as the views they share (RacerFlags, M003Member, 7A7D0.c's word at 0x30, the troop kinds), so
     they agree on the host.
     The boss arenas' entry (behaviour 97, u16 radius at 0xC) was already typed through M068MarkSetup. Of the
     modules first run in this round, m061's four pictures at 0x3528 (TexturedRect pairs that func_8004F02C reads:
     s16 x and y at +8) were words; both are -8, so nothing showed, but they are now halves. m009's widths were set
     before it ran; m017, m037, m040, m051, m052, m059 and m062 have no assembly data.
   - **goto with a menu mode** (host.c `--goto`, runner.py; docs/runner.md). A fifth field sets the menu mode
     level_goto stores; the game's own menus change level this way (level_goto(0, 0, 0, 4, ...) for the options
     page), and menu_set_open (59060.c) opens that mode's set: 4 options, 17 world map, 8 multiplayer set-up, 18-22
     multiplayer scores, 23 credits (level 360), 3 title.
   - **New scenarios 47 and 48** (from 08's end, 08's input). 47: level 4 as character 2 (m017, the third
     character's control), the arenas 181 and 210 as characters 0 and 2 (m051, m052), and level 110 (m060's
     replacements). 48: the options page, world map, multiplayer set-up, credits, multiplayer scores and title menu
     by mode (m009, m037, m040, m059, m061, m062). 700 retraces each, a checkpoint 600 after each change. No
     references yet (to be blessed). The whole set with `--states` (1119 s): 01-46 pass against the lead's
     references; 47 and 48 run to their ends with no fault and no unknown module call (WARN: no references), and
     their pictures show each level and menu page drawn.
   - **Still never run (26).** m021 and m056 are empty. m054 (a craft) has no call site in main's import list and
     no module names it. Behaviours placed in no level's map and spawned by no code that ran: m066 (114), m070 (118),
     m079 (16), m080 (22), m083 (164, 165), m084 (113), m089 (37), m092 (77), m096 (89), m099 (21), m121 (36), m122
     (153), m123 (56). Enemies m144, m147, m148 and m152 come only from m003's troops of their kinds, none of which
     woke in a scenario. m002 starts when a level header's byte 0xC2 is set (none in the 412-level tour); m044 is
     installed by m136 for a level's audio lines; m049 is the soft shadow of objects whose shadow asks for it; m011
     is the path camera of a player state no scenario reaches; m029 is a special attack (m046 starts it); m095 is the
     flame weapon; m069 is the multiplayer target range (game type 6, chosen in the multiplayer set-up).

   **Stage 3zx** (round 133): module data words to modules not installed, and the never-run modules by name.
   - **A module's data word to another module's code now follows the ROM's loader** (port/platform/runlink.c).
     The port resolved every word in a module's data that points at another module's function (an R_MIPS_32
     relocation of kind 0) to the host function, whether or not that module was installed. The ROM's
     runlink_reloc_target (51AD0.c) gives such a word the trap address when the target module is not loaded; installing
     a module re-applies the relocations of every loaded module (and main) that target it; releasing one clears
     them (an R_MIPS_32 word becomes 0, a jump goes back to the trap). So in the port m003's body-update table
     (rl_m003_19350, one function per troop body) ran m147's code in level 54 without m147 being installed: no
     heap block, no reset of its C data. Now a word to a module not installed holds the trap; installing a module
     fills the words of the loaded modules that point at it (log `trace: vi V module NNN: N data words of module
     MMM point at it`), releasing it clears them, and runlink_load_target_module also installs a module when the
     trap was reached through such a word. Main's words go to 0 at a release, as in the ROM (they went back to the
     trap before). Level 54 now installs m147 when its first troop's body update finds the trap (`3 data words of
     module 003 point at it`), levels 143 and 273 install m148 the same way (273 also m151 and m141).
   - **New scenario 49** (from 08's end, 08's input): levels 54 (troops of kind 0x2B, m147), 143 and 273 (kind
     0xF5, m148; 273's troops shoot at Juno), 700 retraces each, a checkpoint 600 after each change. m148 runs for
     the first time; m147 is now installed before its code runs (scenario 23 reaches level 54 too). Their data:
     both are all C with no assembly data, and their views of module 3's member record (the bits at 25 and 26 of
     its first word, the s16 pair at 0xA8) are declared in the same order as M003Member's, so they agree on the
     host. No references yet (to be blessed).
   - **Three pictures change with it** (the whole set with `--states`, 1132 s: 01-43, 45, 46 and 48 pass against
     the lead's references; 49 runs to its end with no fault, WARN: no references): level 181 in 44 and in 47,
     and level 17 in 44. In level 181 the round-132 port ran m149 (the boss's body) through module 3's table
     before anything installed it; main's call installed it two retraces later and the install put m149's C data
     back to its first values (the log's `module 149 C data: ... 7 back to their initial values`), undoing what
     its code had set. Now module 3's runlink_load_target_module call installs m149 before its first update, as
     in the ROM (module 3's body update loads the target module, then calls), nothing is undone, and the boss
     goes on to attack (m120, m010 and m097 install at 36448-36450, which they did not before). The level 17
     picture comes later in the same run (636 installs against 631). New references for the three are the
     lead's to bless.
   - **m095 (the flame weapon, weapon 6)**: its pickup (object type 256) is placed only in the maps of levels 111
     and 137, which no scenario reaches and which are not among the multiplayer set-up's arenas (m062's lists).
     A goto there does not give a playable level: 111 places no player (a black picture), and in 137 the
     player's hit points read 0 on arrival and the level starts again every 32 retraces. Not traced against the
     ROM this round (no emulator run): left as found, m095 not run.
   - **Why the rest stay unreachable**, each checked once against the ROM's tables (the runlink symbol and
     relocation tables, each level's object maps and the object headers):
     - m144, m054, m021 and m056: no relocation in main or in any module targets them.
     - m002: main installs it only when a level header's byte 0xC2 is set (no level has it) and m003 only for a
       troop whose home kind is 0xE6; m152 is m003's body 19, also kind 0xE6. No map places a troop of kind 0xE6.
     - m044 (installed by m136 for behaviour 148) and m011 (behaviour 18's init), and the behaviour modules m066
       (114), m070 (118), m079 (16), m080 (22), m083 (164, 165), m084 (113), m089 (37), m092 (77), m096 (89), m099
       (21), m121 (36), m122 (153) and m123 (56): no level's map places an object of those behaviours.
     - m049: drawn for an object whose header byte 0x61 has bit 0x10; no object type has it.
     - m029: main installs it when the player's byte 0x19D reaches 2, which only m029's own code writes (m046's
       call is guarded by m029 being loaded).
     - m069 (game type 6): m062 sets the type from its third mode row, which it offers only when the saved unlock
       byte 0x6B is set (game flags 0x49-0x4C, set by m022's challenges at rank 4 or more). A fresh save has none,
       and no scenario's play sets them.

   **Stage 3zy** (round 134): levels 137 and 111 traced, and level 91.
   - **Levels 137 and 111 can't be played, in the ROM as in the port.** They are the only levels whose maps place the
     flame weapon's pickup (object type 256, weapon 6, module 95). Both are world 15, region 0, and their maps (542 and
     515) hold the same 13 entries: four player set-up points (behaviour 6, entrance 0, players 0-3) at z 2216 to
     3153, one behaviour-17 entry and eight weapon pickups (types 253-257) at z 2214 to 3146. No entry in any level's
     map leads to either level. Both headers name level model 90 (header 0x54), which levels 33, 90, 108, 140,
     175-178 and 273 use too (273 is played in scenario 49). Read straight from the ROM (asset 0x25, inflated with
     zlib as a test oracle), model 90 has one segment and the bounds x -655 to 655, y -178 to 154, z -635 to 675;
     the port loads the same numbers. move_object (53C0.c, DKR's objMoveXYZ) counts a position more than 1000 past
     the bounds (3000 above) as out of the level and restarts a player there (player_restart, which sets its hit
     points to 0; a run copy's write watch on them names it). Every set-up point and every pickup lies past z 1675,
     so the player is restarted on the frame she arrives, and the level is loaded again every 32 retraces; round
     133's "hit points 0" (137) and "no player" (111, a black picture) are both this. So m095 stays never run: its only
     pickup is out of reach. No port change.
   - **m069 still needs a save.** Its unlock flags (0x49-0x4C) are set only by m022's challenges at rank 4 or more,
     and in the whole set m022 is installed only in scenario 32 (levels 130 and 131). No scenario plays a challenge
     to rank 4, and writing the flags or a save the game didn't write is not allowed, so m069 stays not run.
   - **Level 91 is played to its exit** (new scenario 50). Its three rooms (north-west, south-west, east) are joined
     only high up: each room has a floor (y 0), a U-shaped shelf at 185 and a U-shaped ledge at 504, and the
     rooms meet through tunnels at about 580. The ways up are behaviour-49 lifts: lift A (2697,-1740) from the
     north-west shelf to its ledge, lift C moving east and west at 494 (z -3165, x 2150 to 2669), lift B (2671,-2820)
     from the south-west ledge to its shelf, lift D (from 3477,184,-3178 up to 3526,572,-3269) from the south-west
     shelf to the south tunnel. Each has a fixed period (A about 285 retraces, B 320, C 700, D 430), so the route
     holds still until a lift is at the right place. Four gaps need a jump (the button the run copy's autopilot
     taps is C-up): the north-west ledge's west arm (z -1345 to -1483), the strip's end to the west tunnel (x 1743
     to 1662, 20 up), the south-west shelf's east arm (z -2750 to -2875) and the exit corridor's 78-high step
     (z -1474). Round 130's route headed east from the entrance corridor, but no floor joins the corridor to the
     east room (there is none at x 3700-4000), so it stopped there. The troops: the five members of the troop at
     1473,581,-1725 come out along the ledge as she nears it (the troop still counts as waiting, so the autopilot
     aims at every troop's members there) and four are shot from the ledge's top, with the sniper at 3223; the
     last member (at the tunnel mouth) and the snipers at 3132 and 3254 from the strip; 3193 on the south-west
     ledge from lift C. The east room's troop (4661,185,-1761) is left alone and doesn't hit her. Vela reaches the
     exit door (5067,-1373) with 3584 health and level 70 loads at retrace 246308.
   - **New scenario 50** (from 43's input end, read 114000, to retrace 246400): the route above as plain input. It
     was worked out with the run copy's autopilot in five stages, each from a state saved at the stage before's last
     read (at each stage's first read the controller is neutral, as the joined input has it); the stage logs joined
     at those reads and played from scenario 43's state with no autopilot reach level 70 at 246308 on the same
     path. 14 checkpoints. No references yet (to be blessed).
   - **The whole set with `--states`** (1219 s): 01-49 pass against the lead's references; 50 runs to its end
     from 43's saved state with no fault (WARN: no references), its pictures showing the route's places and level
     70 at 246400. No module runs for the first time: every module 50 installs is installed by another scenario
     too.

   **Stage 3zz** (round 135): level 70, from scenario 50's end. Not yet played to its exit; what blocks it, and a
   way forward.
   - **The level.** Level 70 (world 6; map 475) is one octagonal room on one segment, floor at about y -40 from x
     850 to 2800 and z -150 to -700, with a corridor at z -350 to -450. Set-up points at 1224,-23,-379 (entrance 0)
     and 2499,-8,-371; exits at 926 (back to level 91) and 2734,3,-395 (to level 170) behind doors at 987 and 2673.
     The door at 2673 is a group door (group 1, count 1): it opens only when the one troop's members are all dead.
     That troop (1836,448,-389, kind 43) holds 12 m147 flyers of 512 hit points, hovering at fixed home points
     around x 2050-2100 (y 80, 200 and 320; z -275, -390, -505 and -635). Pickups: weapon 2's rounds (type 207, +50
     each, max 150) at 1405,-32,-220, 2010,-32,-527 and on a crate at 1500,34,-446; weapon 8's (not owned) at
     2192,-260 and 2154,-188.
   - **Who shoots her.** Vela arrives with 3584 health, 13 pistol rounds, weapons 2 and 3 owned with no rounds, and
     no continues (a death loads level 67). A flyer swoops when the troop's check passes: its target set, the
     line-of-sight test (range from the home's range byte, view angle, a clear object line) passes, the home is
     awake, and two random rolls of 0-50 sum under the attack chance (10). A swoop flies to a point 550-650 in front
     of her, closes to 600 and fires six shots of 256, two updates apart. The flyers fly through walls. Standing
     still or firing from the start she is dead by about 246570; running straight east she reaches the door with
     384. All of this is m147's and m003's own rules, the same as in level 54. No port fault was found.
   - **A cover spot.** Behind the crate at 1505,-450 (Vela at about 1434-1452,-461 to -473, which the run-copy
     autopilot reaches when its route east is blocked there), no flyer swoops for over 3500 retraces, even while she
     fires. The crate lies on the line from the home points. She arrives there with 1536 health after the pickup at
     1405,-220. From there her weapon-2 shots (type 162, 256 each, so two per flyer) mostly stop on the crate; only
     high-pitched ones clear it, and the run-copy aim (nearest member, pitch slewing between the three heights) hits
     1-2 times per 50 rounds. With weapon 2's three pickups (150 rounds) and 24 hits needed, the aim is what blocks
     the level: the next step is a fixed aim point per flyer (the hook's fixed-target mode) from a spot beside the
     crate.
   - **No new scenario; no module runs for the first time** (every module level 70 installs is installed by an
     earlier scenario too). port/live is unchanged, so no DLL build.

   **Stage 4a** (round 136): level 70's twelve flyers, killed from cover with fixed aim points, and its exit to
   level 170.
   - **The cover.** The crates are 64-unit boxes (y -32..32) at 1446..1509,-288..-225, 1473..1536,-482..-419,
     2069..2142,-573..-500 and 2081..2144,-299..-236. A member's sight test (m003 `func_m003_0C324`) is a clear
     object line from the member to Vela's middle, so the second crate hides her from the formation; her gun is
     about 10-14 x and 11-12 z off her position and 44 above her feet. A line test of gun to home point against the
     crates (grown by 4) and of home to her middle gives the spot 1405,-452: hidden from every home, and shots at
     points 10 above the top layer's homes (y 330) clear the crate's corner. From 1428 the same shots stop on the
     crate's west face; from 1338 they clear it but a member sees her. Aims at the y 200 and y 80 homes from the
     spot stop on the crate's top, so those were shot from the crate itself (1500,-446, where its weapon-2 pickup
     lies), two short trips with no swoop started.
   - **What the shots do.** Weapon 2's shots (type 162) take 256, two per flyer. With weapon 2 empty she fires the
     pistol (64 a shot, about one per 42 retraces), which still hits from the spot. While more than two flyers
     are left the formation refills a free top-layer home from below, so most kills are taken at the y 330 points;
     a swoop started before she reaches cover or while she is out on the crate still fires its six shots of 256
     (from wherever the flyer is), which is most of the damage taken: 3584 down to 768 by the eleventh kill. At
     about 256742 her health goes from 768 to 2048 (the game's own; not traced). The twelfth flyer dies at about
     256904.
   - **The exit.** With the troop's members all dead the group door at 2673 opens (count 0 at about 257330); she
     runs east through it and the exit at 2734,-395 loads level 170 at 257392 (region 8, no continues).
   - **New scenarios 51 and 52** (51 from 50's input end, read 120466, to retrace 257010, all twelve flyers dead;
     52 from there to 257700, the open door and level 170). Worked out with the run copy's autopilot (mode 12 aim
     with one fixed target point per waypoint) in seven stages, each from a state saved at the stage before's last
     read; the stage logs joined at those reads and played from scenario 50's state with no autopilot reach level
     170 at 257392 on the same path, with the same hits. No references yet (to be blessed).
   - No port fault was found; port/live is unchanged, so no DLL build.

   **Stage 4b** (round 137): level 170, Vela's health in level 70, and level 51.
   - **Vela's health jump in scenario 51 is the game's own.** At retrace 256742 her hit points go from 768 to 2048. A
     run copy's write watch on them names the writer: func_m104_001F0, the health pickups' control (m104, matching
     C). She is jumping over the crate at 1446..1509,-288..-225 (at 1480,59,-232), and the pickup on its top (object
     type 169, behaviour 61, at 1482,27,-255) is a medium one: its map entry's size byte is 1, so it adds 0x500
     (five units). Her record (player 0, character 0) has 7 health upgrades, so the ceiling is (7 * 5 + 4) << 8 =
     9984 and nothing is clamped. Level 70 has three such pickups (1586,-32,-530 and 2105,27,-537 too). No port
     fault.
   - **Level 170** (world 6, region 18, level model 146, map 575; only this level uses the model) is one tall round
     shaft. At the bottom a bowl: its rim at about y -650, its floor falling to about -770 at a radius of 150, and a
     pit there down to -850 (an autopilot route straight across walks into it and sticks). Above it rings at about
     y 210-290 and 300-410, each with a hole in the middle, and a floor at about 4540 near 75,-348. Set-up points:
     entrance 0 at -59,-694,327 (where level 70's exit puts her) and entrance 1 at 65,-643,-401. Two doors
     (behaviour 7, type 205): north at -98,-645,505 and south at 104,-645,-518; neither is a group door, and the
     south one rises as she comes. Two exits: -105,-581,527 back to level 70 (entrance 1) and 101,-569,-530 to
     level 51 (entrance 0). Four troops, all far up the shaft and none awake while she is at the bottom: 3,2250,-5
     (kind 329, five members) and single ones at -410,3180,-91 (kind 286), 75,4545,-348 and -334,4938,-73 (kind
     285). Behaviour 78 objects at about the shaft's axis (y 187, 77 and -787) and behaviour 76 lights up the
     shaft. One pickup: object type 231 (behaviour 66, the capacity upgrade's type) at 75,-841,-89, in the pit.
     No module is installed here that earlier scenarios don't install.
   - **Level 51** (world 6, region 7, model 43, map 455) is a hub: from the entrance corridor (1480,-293,-102, a door
     at 1410 behind her) two parallel ramps run south (west x 1400-1740, east x 2250-2600) from y -280 down to a
     cross hall at about y -480 (z -1650..-1950), and stairs go up from there to a gallery at y 290 (z -2200).
     Exits: 2638,-236,-102 (to level 67, behind the door at 2636,-288,-104, at the top of the east ramp), 2771,
     -434,-1770 (east end of the cross hall, to level 69), 1433,376,-2227 (to level 103) and 2602,358,-2234 (to
     level 52), both from the gallery behind doors at 1476 and 2552,294,-2209, and 1395,-232,-106 back to 170.
     Troops: 2005,-494,-1763 (kind 153, three members of 2048 hit points, who run up the west ramp at her as
     soon as she arrives) and two of kind 41 on the stairs and the gallery (1574,293,-2184 with nine members,
     2441,293,-2223 with six). Pickups: weapon 2's rounds at 1712,-369,-899 and 2321,-372,-911, a small health
     pickup (type 233) at 1470,-277,69 and a type-211 object at 2600,-198,-222. With 2048 health (and 37
     rounds; stage 4c) she is killed by about 258250 going down the west ramp (the trio meets her at about z
     -1100) and by about 258620 standing in the corridor; the first hit is at 258078. That fight is the next step.
   - **New scenario 53** (from 52's input end, read 126000, to retrace 258000): level 170 round the pit on the
     bowl's ring to the south door, and level 51 (loaded at 257804). Worked out with the run copy's autopilot
     from a state saved at level 170's start; the stage log joined at its first read and played from that state
     with no autopilot reaches level 51 at 257804 on the same path. No references yet (to be blessed).
   - No port fault was found; port/live is unchanged, so no DLL build.

   **Stage 4c** (round 138): level 51's kind-153 trio, and the kind-41 wall behind it.
   - **She has rounds.** Level 51 starts with 37 rounds of weapon 2 in hand (the capacity is 150); the pistol's
     shot (object type 0xA2, 256 damage) flies about 880 units and stops in the air, so from the corridor the trio
     (1200 units away) is out of reach.
   - **The trio's rules** (module 3's troop engine, from its home record and m003.c). Three members of 2048 hit
     points; behaviour mode 17 in every state (module 155's soldier control); awake from the level's start (its
     kind2 is 3, so no zone is needed). A member sees her when she is within unk1F * 64 = 5120 units, within
     unk20 * 91 (about 80 degrees) of its facing, and the line from her centre to its ear is clear
     (func_m003_0C324); then the troop is alerted (unk30 2 to 3), and a hit on a member alerts it too. Alerted,
     each member is moved by func_m155_02FD0 between path nodes at the corners of the troop's region (a 32-corner
     polygon covering both ramps and the cross hall, not the corridor's door passage or the middle block) and fires
     when it sees her (func_m003_0CAA4). Walking down the west ramp wakes them: one sees her from its home.
   - **Why body shots fail.** func_8007A534 (7A7D0.c) stops a type-0xA2 shot at the first sphere it meets that
     passes no damage (p 0) while that set has health. Each trio member has seven spheres: sphere 6 has p 0 and
     shields the body, sphere 4 (the head, radius 13) has p 0xC8 and takes 200%, 512 a hit. Of eleven shots at a
     member's middle, ten met it but only three did damage.
   - **What works**: the arch at z -983..-992 (open x 1487-1677 from the floor up) has walls on both sides. From the
     north side of the west jamb (1456,-935) she is out of sight of the hall. One member comes up to 1613,-390,
     -1048 and stands there shooting through the arch; aimed at its head from the jamb, four hits kill it (she
     keeps 1280 health and 24 rounds). The second stands at 1534,-420,-1323 and the third wanders the east side.
   - **What stops her next: the kind-41 wall.** The nine-member kind-41 troop hovers in a 3 x 3 wall at z about
     -1700 (x 1470, 1575, 1680; y -266, -166, -66; 512 hit points each, facing up the ramp). Any line from the jamb
     through the arch to the second trio member also opens to the wall's east columns, and the wall fires within
     ten retraces of seeing her (three hits at once, then a fourth: dead from 1280). Walking straight down the ramp
     towards exit 69 with 2048 health she is dead by 258360 at z -1190.
   - **Her health can be refilled first.** Two hits on the object just north of the entrance (near the small
     health pickup at 1470,-277,69: a behaviour-61 set; 15 shots, by 258024) and, if she is still standing
     at the entrance, her health goes from 2048 to 11264 at 258074, her ceiling ((8 * 5 + 4) << 8; module 104, the
     health pickups, is released just after). If she has already walked off it does not come. How the refill
     reaches her from about 170 units away (func_m104_001F0 gives health only within 32 units) was not traced.
   - **With 11264 health she passes everything** by walking: down the west ramp, through the arch, under the wall
     and east along the cross hall (z -1720) to its end at 2703,-494,-1749 by 258810, with 4561 left. There she
     stops: a vertical batch at x 2716 (z -1671..-1904, y -495..-229; batch flags 0x1408, where the walls around
     have 0x1008) and a row of thin posts at x 2733-2754 stand between her and exit 69 (2771,-434,-1770). Standing
     there she is killed by 259136. What opens that batch is not known yet; the door to level 67 and all three
     level-51 troops share group byte 5, so killing the troops is the first guess. The third troop (kind 41, six
     members at 2441,293,-2223) has not appeared yet.
   - **New scenario 54** (from 53's input end, read 126200, to retrace 258700): down the west ramp to the jamb and
     the trio member killed by head shots. Worked out with the run copy's autopilot (mode 12 aim at one fixed
     point) from a state saved at level 51's start; the stage log joined at its first read and played from that
     state with no autopilot gives the same path, hits and kill. No references yet (to be blessed).
   - **New scenario 55** (a second branch from 53's input end, read 126200, to retrace 258830): the refill, then
     down the west ramp and along the cross hall to its east end. The autopilot log cut at read 126700 and played
     from level 51's start with no autopilot gives the same path and health readings.
   - No port fault was found; port/live is unchanged, so no DLL build.

   **Stage 4d** (round 139): what closes level 51, from the code. No new place was reached, so no new scenario.
   - **The batch at x 2716 is a one-way wall.** Level batch flag 0x400 means "never drawn": render_level_segment
     (12D50.c) masks every pass with 0x10000400. The player's collision list (func_8001CE10, 1DA10.c) skips a batch
     only for none of the character's keep flags and any of its skip flags or 0x880 (Vela: 0xCE00A000 /
     0x4000000, 2BAA0.c), so batch 92 (0x1408, five triangles, plane (-1, 0, 0, 2716)) collides for every
     character, and the posts (batches 90/91, 0x1808) are drawn but never collide. The sphere sweep
     (func_80017094) stops a move only from the front of a plane to its back: the wall stops moves east across x
     2716 and lets moves west through. No code writes a level batch's flags, so it never opens.
   - **Exit 69 is the way back from level 69.** Its init (func_m136_00000) gives radius 104, no game-flag
     condition and a plane check with (-0.995, 0, 0.098, 2931.1): obj_loop_exit (25A70.c) sends her only within
     104 units and with x above about 2774, east of the wall. None of level 51's entrances 0-5 (goto) is east of
     the wall; arrivals from level 69 come in there and walk west through it.
   - **Group bytes.** obj_group_flag_first and obj_group_countdown (25A70.c) count only behaviour-7 objects (doors):
     a troop leader with a group adds one at set-up (troop_members_number, 51AD0.c) and takes it off when wiped
     (func_m003_09840), and at 0 the door's locked flag (8) is cleared. Read at run time, all three level-51 troops
     (ids 30, 31, 32) have group 0, so killing them opens nothing. The door to level 67 (2636,-288,-104) has group 4
     with count 0, and is locked with item byte 5: func_80025A08 unlocks it when the nearest player has item 3
     (character_has_item, bit 3 of the character record's item bytes at 0x66). She does not have it.
   - **The gallery can't be reached from below.** Its floor (y 290, z -2200..-2350, doors at 1476 and 2552 to the
     exits to 103 and 52, both without conditions) has no stairs or ramp down to the cross hall (within 900 units
     of 2050,-1950 the only level triangles facing up or down between y -400 and 280 are the ceilings at -230; the
     ramps from the corridor run north of that); entrances 2 and 5 (arrivals from levels
     103 and 52) are up there. So from level 170's side, level 51 leads only back to 170 until she has item 3.
   - **The refill.** The shots knock the health upgrade (object type 0xE9, at 1470,-277,69) away: it is a bouncing
     object (obj->unk7C), and func_800104C0 (53C0.c) moves it every update: out to z 115, off the wall, then in
     falling hops back toward the entrance, until it is 29.8 units from her at 258074. func_m104_001F0 then gives
     the upgrade (within 32 units): health (8 * 5 + 4) << 8 = 11264, written at func_m104_001F0 + 0x2B5. The
     game's own physics, no port fault.
   - **The red frame** (scenario 55, 258830) is the game's damage flash. On a hit the characters' control modules
     (m015/m016/m017) set racer->flash to 8 and, while it runs, call menu_draw_layout_box(0, player, 0xFF0000FF)
     (59060.c): func_8006F550 (6F9F0.c) draws the last framebuffer back over the player's view in 4-row texture
     rectangles with prim colour (255, 0, 0), which keeps only the red channel; the HUD is drawn after it. Fog
     (colour 35,11,27, near 1018), the level's vertex colours and the track lights don't change across the hit
     (display lists of 258820-258830 compared). The blessed reference shows the game's look.
   - No module was installed for the first time; no port fault was found; port/live is unchanged, so no DLL
     build. The next step is outside level 51: where item 3 comes from.

   **Stage 4e** (round 140): item 3, the door to level 67, and level 74.
   - **Where item 3 comes from, from the code.** Item bits are set only by character_item_give (45750.c; bit N of
     the character record's item bytes at 0x66, highest bit first). Its callers with a variable item are module 82's
     opener (behaviour 98; kind 6 gives item 3, kind 7 item 0x10, 17 0x16, 18 9, 19 1), module 108's key (behaviour
     60; item = object type - 600) and module 43 (items 0x10, 0x14, 0x16); the others give fixed items (modules 7,
     9, 15-17, 22), none of them 3. So item 3 comes from a kind-6 opener or a type-603 key.
   - **Where that is, from the level data.** Over every level's object maps: no type-603 key anywhere, and one
     kind-6 opener: level 170, object type 426 at -6,-841,-79, on the floor of the pit in the bowl (stage 4b), so
     the scenarios already pass over it. Doors that need item 3 (door entry 0x12 = 5): level 4 (-1205,570,918),
     51 (2636,-288,-104, to level 67), 58 (184,862,-2215), 67 (-1119,-532,1308 and -227,-540,1325, to levels 51 and
     74) and 69 (-680,166,-3414 and -497,445,-3774).
   - **The pit is covered.** The behaviour-78 object at y -787 on the shaft's axis (module 101) is a pane over the
     pit: walking onto the pit's middle she stands on it. Shot from above (aim at -6,-787,-40 from -5,10) it breaks
     on the fourth round of weapon 2 and she drops to the floor (y -841, a disc of radius about 170, walls 75 high).
   - **The opener** (module 82, matching C): phase 0 waits for A with the player within its radius (20) of a stand
     point 33 units in front of it (scaled by 0.1: about -6,-46), at most 8 above it, and facing it; then it turns
     (phase 1), opens (2) and at phase 3 gives the reward: kind 6 gives item 3 (character_item_give) with its hint.
     A, B or START closes it (phase 4). Her record's item byte goes from 0x40 (item 1) to 0x50.
   - **Out of the pit.** Jump taps (C-up) walking south-east take her up the pit's wall and the bowl, and the ring route
     of scenario 53 leads to the south door and level 51. Firing only four rounds at the pane leaves 33 rounds
     for level 51 (a longer aim spends them all in the pit, and level 51's refill then never comes).
   - **Level 51 with item 3.** The corridor from the entrance is shut to the east at x 1738 (the middle block), so
     the way to the door to level 67 is scenario 55's (the refill, the west ramp, the arch, the cross hall), then
     east to 2425,-1720 and north up the east ramp to 2636,-104. The door lets her through (func_80025A08 unlocks it
     when the nearest player has item 3) and the exit loads level 67 (entrance at -1046,-536,1301 on the gallery).
   - **Level 67's centre door** (-227,-540,1325) needs item 3 too; through it the exit at -227,-478,1332 loads level
     74 (map 479): she starts at -395,-141,-974, by the exit back to 67 (-427,-83,-1051). Its other exit, to level
     46 (610,846,1142), is behind a door of type 708 with group 1.
   - **New scenario 56** (a third branch from 52's input end, read 126000, to retrace 258580): level 170, the pane,
     the pit's opener (item 3 at about 258198), out of the pit and the south door; level 51 at about 258530.
     **New scenario 57** (from 56's end, to retrace 260000): level 51, the refill, the cross hall, the east ramp and
     the door; level 67 at 259920. **New scenario 58** (from 57's end, to retrace 260900): level 67's gallery and
     centre door; level 74 at 260626. Each was worked out with the run copy's autopilot from a state saved at its
     start; the stage logs joined and played from those states with no autopilot give the same positions, health
     and item byte every 20 reads. No references yet (to be blessed).
   - No module was installed for the first time (all of these runs' modules are installed by scenarios 07-53's
     chain); no port fault was found; port/live is unchanged, so no DLL build.

   **Stage 4f** (round 141): what opens level 74's door to level 46.
   - **From the code.** A door (behaviour 7, func_m136_001FC) takes its group from entry 0x14 and its item byte
     from 0x12; item byte 1 locks it (flag 8) and no item opens it (func_80025A08 unlocks by item only for 2 and
     up). Its lock is cleared only by obj_group_countdown (25A70.c): each call takes one off the door's count
     (0x4A) and at 0 clears flag 8. obj_group_flag_first adds one to the count. Their only callers (C and asm):
     troop_members_number (51AD0.c: every live troop leader, behaviour 23, with a group byte, entry 0x31, adds
     one, flag 0x20), func_80051EA4's end (a troop whose members' object flags are all set at level load counts
     down), func_m003_09840 (a troop wiped: from func_m003_098A0 when its live count reaches 0 with every member
     arrived, unless its home flags have 4 or its state is 9, which bring it back) and module 125's target switch
     (behaviour 111, group entry 0xA).
   - **From the level data.** Level 74 (maps 479 and 76) has one door: type 708 at 554,697,1015, item byte 1,
     group 1. Group 1 is one troop: the leader at -158,-141,-574 (id 41, 3 members, home flags 0x0299: no 4); the
     other troop (id 40, 5 members, on the upper rings) has group 0, and the level has no behaviour-111 switch (the
     ROM's only ones are in levels 5 and 157, group 2). At level 74's start the door holds flags 0x28 and count
     1. So the door opens when troop 41's three members are dead. In a run: the third falls at about 262850, the
     troop's live count goes to 0 (state 7), the door's count to 0 and its flags to 0x30.
   - **The level.** A lower floor (y -141, radius about 1000) round a central tower, three rings (radius about
     650-930) at y 143, 422 and 708, joined by ramps on the east side that each rise southward: lower floor to 143
     from 840,0 to 500,-685; 143 to 422 from 805,260 to 700,-473; 422 to 708 from 668,520 to 818,-219; so each
     ring is walked three quarters round (west) between ramps. The door stands on a fourth ramp off the top ring
     (from 390,820 up to 630,1205); the exit to level 46 is at 610,846,1142. Weapon-2 refills (150) at
     -298,-141,-1032, -641,422,-424 and 94,708,-753; no health pickup.
   - **Aim.** The autopilot's aim needs the yaw convention of the earlier rounds (yaw = -atan2(-dx,dz) + 0x8000):
     without it every shot flew away from the target. A member (type 156) has 7 hit spheres: the head (radius
     about 14, at feet+68) takes double, a shield sphere (radius 31) stops shots; 2560 hit points, 256 a body hit.
   - **New scenario 59** (from 58's end, read 127700, to retrace 262900): the refill, troop 41's three members
     (down at about 261360, 262130 and 262850), the door unlocked; 1371 health left, weapon 2 empty. Worked out
     with the run copy's autopilot from states saved at each stage's start; the stage logs joined and played from
     those states with no autopilot give the same positions, health, members, troop and door every 20 retraces.
     No references yet (to be blessed).
   - **Not yet level 46.** The climb from 59's end works (lower floor south of the tower, the three ramps, the
     refill at -641,422,-424) but troop 40's members on ring 422's north side and on the third ramp take the
     1371 health left: every try from there (fixed aim, nearest member, walking at them, standing back west) died
     near 148,837 or 668,520. The next step is to arrive with more health: spend less of it on troop 41 (59 loses
     2048 of 3419), or clear troop 40's ring-422 members from cover before the third ramp.
   - No module was installed for the first time; no port fault was found; port/live is unchanged, so no DLL build.

   **Stage 4g** (round 142): from level 74 to level 46. Reached in a planning run, not yet with 59's health.
   - **From the code.** A troop member sees its target (func_m003_0C324) only if its level segment was drawn this
     frame (D_800F31E0[seg + 1], set by the renderer from the camera segment's visibility bits and a frustum test
     of each segment's box), the target is within the home's range (unk1F * 64) and within unk20 * 91 of the
     member's facing (atan2(member - target), 65536 to the turn), and the line from the target to its eye is
     clear. It fires only when it sees and its troop is alerted (state unk30 3). A troop leaves state 3 only when
     no member blames anyone (the end of func_m003_14D4C: troop_blame_set on each member, then state 2); with
     unk91 bit 1 set troop_blame_set always blames the nearest player, so troop 40 (unk91 3) never calms down.
     Level 74 has 8 segments, its octants (x < 0 / > 0, z < 0 / > 0, y < 559 / > 559): members in segments the
     camera does not draw are blind, the others see her across the rings.
   - **The way.** From 59's end: the climb (lower floor south of the tower, the three ramps, the refill at
     -641,422,-424) to ring 422's south side, the third ramp, the top ring north, west and south, the door's ramp,
     the exit at 610,846,1142 (behaviour 8, radius 252, no condition). The exit calls level_goto, which pauses the
     game when the new level's region differs and waits for one A press; level 46 (map 449, region 0) then loads.
   - **Level 46.** Two exits: 642,119,-1121 back to level 74 (radius 151) and 615,6,191 to level 94 (radius
     255); she arrives near 638,51,-385, and walking +z takes the level-94 exit.
   - **Why not yet.** Every hit on the way after the climb comes from one member of troop 40 (801BF820 in the
     run copy), which walks between the top ring's north side and the third ramp and stands on the ramp; she has
     to pass it at close range. With her hit points raised (a diagnostic of the run copy only, in no scenario)
     the way from 59's end costs about 8 hits (2 on the climb, 2 on ring 422's south side, 2 to 4 on the third
     ramp, none on the top ring), about 2100 against the 1371 left. Alerted members back off to about 850 from
     her and come back; aiming at it from 583 away hit once in 141 rounds, and at close range it walks away.
   - **The next step.** Arrive with more health: a new branch from 58's end that spends less on troop 41 (59
     loses 2048 of 3419; about 1000 would do), then 59's climb timed to reach the third ramp while that member is
     at the top ring's north end.
   - No module was installed for the first time (every module the level-46 load installs is installed by the
     chain to level 74); no port fault was found; port/live is unchanged, so no DLL build.

   **Stage 4h** (round 143): level 74 with more health. Troop 41 now costs 1024 (scenario 60), but level 46 is
   still out of reach with real health.
   - **Scenario 60** (`60_level74_group1_east_door_unlocked`, a branch from 58's end beside 59). She sets off at
     once (59 stands 40 reads first and is hit for it), takes the refill at -298,-1032, then walks at the nearest
     of troop 41's members until about 250 away and aims at it. Its live count is 0 at 262448, the door unlocks
     (flags 0x30, count 0), and she has 2395 health (4 hits; 59 ends with 1371) and 9 rounds of weapon 2. Played
     back with no autopilot from a state at 58's end, it gives the same player, member, troop and door lines as
     the autopilot run (487 lines to 262470), on two builds of the run copy.
   - **Cover against troop 41.** From the sight test above, a member sees her only from a drawn segment, within
     5120, within 80 degrees of its facing and with a clear line. In scenario 60's run, 22 of the 43 dumps
     before the last kill have exactly one member seeing her and 12 have none. Two see her in 9 dumps: at
     647,5 (261502-261622) and at 687,-183 (261742-261828), both on the lower floor's east side. One hit lands
     there (261570). The other three land at 689,-149 from 262002 to 262132, from the last two members at close
     range.
   - **Troop 40 on the climb** (the climb as in 4f and 4g, from scenario 60's end; health raised in the run copy
     only, to measure the cost). The climb reaches level 46 for 10 hits, 2560 health. Four hits come from one
     member: one at the top of the first ramp, then three on ring 143's north side, where it stands on the
     route at -134,142,-797. Two land at the top of the second ramp, from a member on ring 422. Two land on the
     third ramp, from 801BF820 standing at 757,585,127 from 265462 to 266182. The last two land on the top
     ring's north-east, from a member standing at 553,707,-588. With real health the run takes the same hits,
     because her health does not steer the AI. She dies at the ninth, at 266206 on the top ring.
   - **Timing.** 801BF820 is on the top ring's north side only from 263662 to 264382, while she is still on
     ring 143 and the second ramp; from 265462 it holds the third ramp. Waiting 0 to 2850 reads at the start, or
     0 to 1500 reads on ring 422 at 148,837 before the third ramp, only draws more hits: every try died. Even a
     one-read change moves the later hits.
   - **Health in levels 67 and 74.** Health comes only from module 104 (behaviour 61: types 0xA9 and 0xE9).
     Neither level places a behaviour-61 object, and neither has the per-level replacement type 0x12E
     (spawn_level_replacement) or a behaviour-87 object (module 103, whose death drop is obj_spawn_bonus). A
     troop drops obj_spawn_bonus(home unk7B, entry byte 0x3E) when its last member dies (func_m003_09FF0). Kinds
     20 to 39 are type 0xA9, health of size kind - 20 (23 is 0xE9). But level 67's four troops have bonus 0
     (nothing) and level 74's two have 40 (nothing). A member's drop of kind 20 (func_m003_13D94, case 0x97) is
     for troop kind 0x97 only, and level 67's troops are kinds 0x11D-0x120, level 74's 0x9C. So nothing in
     levels 67 or 74 restores health.
   - **The next step.** Save two more hits, for example by killing the member on ring 143's north side with
     weapon 0 (the pickup at 220,143,-733 is next to it; one try with the autopilot's aim never hit it), or by
     getting through troop 41 with fewer hits. A death's restart in level 67 is the other lead, if the restart
     refills health; it has not been checked.
   - No module was installed for the first time; no port fault was found; port/live is unchanged, so no DLL
     build.
4. The audio microcode interpreter, saves, rumble.

   **Stage 4: saves, live play, rumble** (round 144, play144). A new exe option, `--play`, for playing at real
   speed (docs/play.md); the runner never passes it, so every runner run is the same as before.
   - **`--play`** (port/platform/host.c): a window, no retrace limit and no watchdog (unless given), and the
     settings in `jfg.ini` beside the exe (`--ini FILE` names another): `[game] rom`, `saves`, `rumble_pak`
     (`auto`, `1`, `0`), `[video] api`, `scale`, and the controls (`[keyboard]`, `[controller]`, read by the
     DLL from the file the exe names in `JFG_PLAY`). A missing ROM is a message box, not a console line. The
     ini format and the controls' sections are the Blast Decorps port's (CREDITS.md).
   - **The save device is the cartridge's FlashRAM** (1 Mbit, MX id 0x00C2001E; the library at 846F0): the
     game writes six save slots at pages 0, 0x80, 0x100, 0x180, 0x200, 0x280 (gSaveFilePages), each eleven pages
     of its 0x538-byte record and a checksum word at page base + 0x7F, and its settings at page 0x380. In play
     mode os_hw.c answers the MX command set (status, id, read, page program, sector and chip erase) from a
     128 KB image kept in the N64's byte order: the port's memory is little-endian, so each page DMA swaps by
     the record's field widths (the settings page, the record pages and the checksum page each have a width
     table, checked against 128 and 0x538 bytes at start). The image is `saves\jfg.fla` (the emulators' `.fla`
     format), read at start and written through a temporary file 30 retraces after the game's last flash
     command, and at exit. A file of the wrong size is left alone and nothing is saved. Without `--play` the
     old FlashRAM (status only, no image) is unchanged.
   - **The save proof** (a scripted run, then a second run from the boot): the first run goes to the file
     select, starts game 1, confirms the name and quits; at retrace 2189 the game erases sector 0 and programs
     pages 0-0xA and 0x7F, and the file is written once. Its checksum page holds the byte sum in big-endian
     order. The second run reads the file (73 page reads, no writes, file unchanged); slot 1 shows the saved
     game with its play time where the first run showed a new game, and A on it opens the game's options for
     that game instead of the name keyboard.
   - **Play checks** (round 145, pol145; hidden windows): with scenario 06's input under `--play` and no save,
     the game saves after the name entry, Start in the first level opens the pause menu, and Z there saves the
     game (sector 0 erased and pages 0-0xA and 0x7F programmed again, the file written; the checksum page
     big-endian, the record's play time a plausible big-endian word). A paced second run from the boot loads
     that game (the file select's game 1, then the first level) and is closed by a WM_CLOSE to the window: it
     stops at once with exit code 0 after the save's last write (nothing was left to write). A paced run with no
     input file, driven only by key messages to the window (Enter, X, an arrow), reaches the name keyboard and
     types on it, and Esc ends it the same way. Closing the console window instead ends the process without
     that last write (host.c sets no console handler): a known problem in docs/play.md.
   - **Rumble** (os_hw.c, ultralib J motor.c's protocol): with a Rumble Pak in, the PIF status of controller 1
     answers 0x01, reads of the pak's id area answer 0x80, write replies carry __osContDataCrc of the data,
     and writes to 0xC000 run the motor, which the DLL plays on the game controller(s) with SDL rumble (on for
     the share of the last eight retraces the motor ran, renewed while it runs). `rumble_pak = auto` has the
     pak in only while a playing game controller can rumble.
   - **Controls** (port/live/live_rt64.cpp): every connected game controller (one by default, `pad = N` or
     `any`), a dead zone (7000) and a sensitivity (100: the stick's full N64 range, ±80, at full tilt), and the
     Blast Decorps port's default map (docs/play.md). A virtual SDL controller and a synthetic keyboard, both
     driven by retrace, checked every default binding and a rebound ini against what the game read (a test
     hook, not committed).
   - **Pacing**: the DLL logs a `live: pacing:` line at the end of a paced run (retraces, rate, frame times).
     Measured on this machine (AMD Radeon integrated graphics, D3D12, window 960x720) with scenario 06's input
     under `--play` for 22000 retraces: 60.000 retraces a second over 366.65 s; between retraces mean 16.667 ms,
     median 16.667, 95% 18.139, 99% 21.526, max 85.352; 460 (2.1%) over 20 ms; no restart; the game drew 54.96
     frames a second (its own rate: a frame takes one retrace or more). The motor never ran in that run: the game
     raises rumble when the player is hit (func_8003733C) and in races, not when she fires, and scenario 06 has
     no hit; the pak itself was found and driven (101 reads, 194 writes: osMotorInit and the motor stops).
     With scenario 11's input under `--play` (the ants, from the boot, a Rumble Pak in, and a test build's
     virtual SDL controller that logs its rumble calls) the motor first runs at retrace 37550: 39 starts, in
     the game's two-on, two-off pulses, and the controller got rumble calls rising to half strength and back to
     0 after each hit (181 reads, 438 writes).

   **Stage 4: audio** (round 144). Audio tasks were dropped until now; they are run by an interpreter of the
   game's audio microcode, and the AI's buffers can be heard in the window or written to a WAV file.

   - **The microcode.** The audio task's OSTask names the boot code at 0x8009F250 (ROM 0x9FE50, 0x180 bytes), the
     microcode text at 0x8009DA10 (ROM 0x9E610, 0xF80 bytes, loaded at IMEM 0x080) and its data at 0x800AFC10 (ROM
     0xB0810, 0x800 bytes, loaded at DMEM 0). It is n_audio's command set (the game builds its lists with
     n_audio's `n_a*` macros) in a build of its own: a fixed frame of 0x170 bytes (184 samples), no segment table
     (a command's DMA address is its word's low 24 bits), DMEM offsets relative to the sample buffers at 0x500.
     The boot code is Rare's: before it loads the microcode it tests the RSP (vector flags, registers the OS leaves
     set) and writes 8 bytes back to its own image at the OSTask's ucode_boot address (a jump past the test for the
     next boot); it does not change the microcode or the sound. The port's OSTask holds host pointers for
     ucode_boot and ucode (stage 2 links the microcodes as host data), so nothing may DMA to them: the
     interpreter takes the microcode's data from the ROM and skips the boot code's write.
   - **DMEM**: 0x000-0x7FF the microcode's data (word 0 and word 8 relocated by the text's address at the start;
     a jump table of 16 entries at 0x010; constants at 0x030-0x0BF; the resampler's 64 four-tap filters at
     0x0C0); 0x2C0 the command buffer (0x140 bytes, 40 commands, per DMA); 0x400 the LOADADPCM table; 0x500 the
     sample buffers; 0x9E0/0xB50 the dry left/right and 0xCC0/0xE30 the wet left/right pairs; 0xFA0 a command's
     state block; 0xFB0-0xFCF the resampler's address vectors; 0xFC0 the OSTask; 0xFE0-0xFF1 SETVOL's values;
     0xFF8 the data's address; 0xFFC SETLOOP's address.
   - **Commands** (w0's top byte; "buf" is a DMEM offset from 0x500, "addr" a 24-bit RDRAM address):

     | # | Command | w0 | w1 | What it does |
     | --- | --- | --- | --- | --- |
     | 0 | GAIN | buf (low half) | gain: fraction << 16, integer | buf = sat(sat(buf * integer) * fraction >> 16) over a frame |
     | 1 | ADPCM | state addr | flags << 28 (1 start from zeros, 2 from SETLOOP's state), bytes << 16, input alignment << 12, out buf | 9-byte frames (scale << 4, predictor; 16 residuals of 4 bits) into 16-sample blocks with the LOADADPCM codebook; the output begins with the 16-sample state, the last 16 samples are saved (32 bytes) |
     | 2 | CLEARBUFF | buf | byte count (16 at least) | zero a buffer |
     | 3 | ENVMIXER | flags << 16 (1 start), right volume (low half) | state addr (80 bytes) | the frame at 0x500 into the dry and wet pairs, each side's volume ramping by its rate to its target (clamped), times the dry and wet gains; bit 0 of the parameters at 0xFEC/0xFEE inverts a side |
     | 4 | LOADBUFF | count << 12, buf | addr | RDRAM to DMEM (no DMA for count 0) |
     | 5 | RESAMPLE | state addr (16 bytes: 4 samples and the position's fraction) | first << 30 (1 zero state), pitch << 14 (UQ1.15), input offset << 2, output (0: 0x500, else 0x670) | 4-tap polyphase resampler over a frame of output; filter phase (position & 0xFFFF) >> 10 |
     | 6 | SAVEBUFF | count << 12, buf | addr | DMEM to RDRAM |
     | 7 | (overlay) | | | loads an overlay into IMEM; never used by the game |
     | 8 | (overlay words) | word | word | stores both at 0xFF0/0xFF4; never used |
     | 9 | SETVOL | flags << 16 (4, 2), value | two values | every call sets 0xFE0-0xFE4; flag 4 sets 0xFE6-0xFEA; flags 4 and 2 also 0xFF0, 0xFEC, 0xFEE (the envelope mixer's start values) |
     | 10 | DMEMMOVE | from buf | to buf << 16, byte count | copy within DMEM (16 bytes at least) |
     | 11 | LOADADPCM | byte count (low half) | addr | the codebook or filter table to DMEM 0x400 |
     | 12 | MIXER | gain (low half) | in buf << 16, out buf | out = sat((out * 0x7FFF * 2 + 0x8000 + in * gain * 2) >> 16) over a frame |
     | 13 | INTERLEAVE | | | the dry pair into L,R pairs at 0x500 (two frames) |
     | 14 | POLEF | flags << 16, gain or buf (low half) | state addr; top byte selects 0x670 | when the table's first word is 0: n_audio's two-pole low-pass on 0x500 or 0x670 (row 1 scaled by gain * 4 / 65536; the microcode reads its "no state" flag from bit 14 of the gain, as it tests bit 16 of w0 << 2); otherwise a second-order filter on the buffer in w0 (bypassed when the table's words 1-2 are 0) |
     | 15 | SETLOOP | | addr | the ADPCM loop state's address, kept at 0xFFC |

     A list is fetched 0x140 bytes at a time; every command takes 8 bytes. An empty list (data_size 0) would make
     the microcode fetch with a length of -1; the interpreter runs nothing for it (the game never sends one).
   - **RDRAM byte order** (port/platform/audio_out.c): the game's C writes the command list as host-order words and
     the codebooks, filter coefficients and loop states as host-order s16 (assets.c swaps the banks' books and loop
     states); sample data, the microcode's state blocks, the delay lines and the AI buffers stay in N64 order, as no
     C reads them. The interpreter's bus converts the first group to the RSP's big-endian view; its DMA kinds name
     which is which.
   - **The interpreter**, port/platform/audio_asp.c, adapted from the Blast Decorps port's aspmain.c (CREDITS.md):
     each command is the microcode's operations in its order with a model of the vector unit (accumulator width
     and clamping, VCO/VCC/VCE), not a reimplementation of n_audio. It runs in os_hw.c's osSpTaskStartGo for an
     M_AUDTASK, before the task's completion (which still comes in virtual time, as before). The RSP's DMEM and
     vector registers are platform data, so a saved state carries them.
   - **Test oracle**: cxd4's RSP interpreter (CC0; built in a scratch folder only, never committed) running the
     ROM's own boot code and microcode on tasks captured with `--audio-capture FILE` (each task's words, DMEM before
     it, and every DMA with its bytes). Of the first 1000 tasks from power-on (the title and its music, 42 MB of
     RSP writes) all 1000 match exactly, every written byte, and DMEM 0x800-0xFBF matches after each task. A second capture, scenario 07's input from power-on through
     the intro to the first level's village edge (13156 tasks, 530 MB of RSP writes), matches in all 13156 tasks too.
     Those lists use ADPCM, CLEARBUFF, ENVMIXER, LOADBUFF, RESAMPLE, SAVEBUFF, SETVOL, DMEMMOVE, LOADADPCM, MIXER,
     INTERLEAVE and SETLOOP; GAIN and POLEF did not come up in them and are checked only by reading.
     (A first try differed in every task: the boot code's write landed in the microcode text, because the
     harness placed both at the port's host pointers, which are 0x60 apart; at their N64 addresses, as on the
     console, it does not.)
   - **Sound.** os_hw.c's osAiSetNextBuffer hands each accepted buffer to audio_out.c at osViClock / dacrate Hz
     (22018 Hz in NTSC). `--wav FILE` writes them to a 16-bit stereo WAV (any run). The window plays them through
     SDL in jfg_live.dll (port/live/live_audio.cpp, an optional export `jfg_live_audio`): a queue held near 60 ms
     with a slight resampling (at most 0.5%) so the sound neither runs dry nor drifts behind. Sound plays only in
     a paced window that is on the screen: not with `--no-pace`, `JFG_WINDOW=hidden`, `--dump-frames` or
     `--dump-every`, `--mute`, `--no-audio` or `--no-asp` (which drops audio tasks as before). Headless runs and the
     runner's `window = fast` scenarios are silent. `--sound-test` (round 145) takes the window's sound path in
     any paced window, hidden or saving pictures too, but queues silence, and the DLL logs the queue's figures
     every minute (`live: sound queue minute N`: its mean, least and greatest length, the resampler's mean step,
     frames in and out): a check of the queue's drift with no sound out loud. A 12-minute run of scenario 44's
     input under `--play` (the boot, the story, the first level, the village, eleven levels by goto; hidden,
     paced, `--sound-test --wav`) kept the queue's mean at 58-69 ms in every minute but one, with no drop and no
     reset: no drift and no growing delay. In minute 10 one 0.5 s stall of the window (its pacing's one
     restart) raised the queue to 210 ms (mean 95), and the resampler took it back to 69 ms the next minute.
     The queue ran dry for a moment in six of the eleven minutes (a least length of 0), around the game's
     slower frames; in the WAV (63 MB, never committed) no 30-second stretch is silent.
   - **Timing.** Running the tasks changes no game timing: completion is still signalled in virtual time, and the
     game never reads what the microcode writes except the AI buffers' addresses. The runner's scenarios are
     headless or `window = fast`, so they stay silent; the interpreter runs in them all the same.
   - **Speed** (round 145, pol145). The interpreter took about half of a hidden run's time: scenarios 01, 05 and
     07 from the power-on, as the runner runs them, took 3.9, 125.2 and 183.4 s (312.5 s), and 2.1, 54.9 and
     101.2 s (158.3 s) with `--no-asp`. The platform layer is compiled with `-fno-inline-functions`, so each
     vector operation was a call with a switch per lane, and the vector loads and stores went a byte at a time.
     Now the vector unit's primitives are always inlined (the operation and element are constants at each call,
     so the switches fold away), the loads and stores move whole lanes when the element and address are even,
     a DMA that does not wrap goes straight to or from DMEM, and the bus copies N64-order data in one go. The same
     runs take 2.9, 81.8 and 125.6 s (210.3 s), with every picture identical. Checked bit for bit: scenario 07's
     13156 tasks captured with main's exe and replayed through main's and the new interpreter side by side (a
     scratch tool: every DMA read served from the capture, every write and DMEM compared) are identical, at 1345
     instead of 5281 microseconds a task (3.9 times faster); and 16000 random tasks (random DMEM, vector
     registers, RDRAM and lists of every command, GAIN and POLEF too) give identical states, while each of three
     planted one-line mistakes is caught. The runner keeps running the tasks (no `--no-asp`), so its scenarios
     go on checking the interpreter and their saved states.
5. Whole-game verification against an emulator; then options.

## Stage 5: x86_64

A second build of stage 2 for **x86_64 Windows** (`port/tools/stage2.py --x64`, into build/port/stage2x64), with
N64 RAM still at 0x80000000 and every record in N64 memory in its N64 layout. The 32-bit build is unchanged and
stays the runner's default; the x86_64 exe is run with `port/runner/run64.py` (runner.py's own code; only the build
differs, see below).

**Toolchain.** The same as stage 1: Ubuntu's clang 18.1.3 (Apache-2.0 with the LLVM exception) with
`--target=x86_64-w64-mingw32`, and mingw-w64's x86_64 gcc driver, binutils and runtime from apt for the link (the
GNU tools are only run; the mingw-w64 runtime and headers the exe links are under permissive licences). The window's
DLL is the same CMake project built with **MSVC x64**: `env ARCH=x64 bash port/tools/live_build.sh DIR`
(`JFG_ARCH=x64` in port/live/CMakeLists.txt picks the x64 SDL2, DXC and RT64 libraries; x86 stays the default).

**The design: 4-byte pointers in memory, host-width pointers in registers.** clang's `__ptr32 __uptr` (a 4-byte,
zero-extended pointer; `-fms-extensions`) is the mark `N64P` (port/include/port_n64ptr.h; include/n64ptr.h makes
it empty for IDO, and it is empty in the 32-bit build and in stage 1, `-DPORT_N64PTR_HOST`). The C keeps a pointer
in memory in a 4-byte slot as on the N64; pointers in registers, arguments and return values are 8 bytes, and
loading a `__ptr32` zero-extends it. Everything the game points at is below 4 GB: N64 RAM, the exe image at
0x40000000 (no high-entropy ASLR, no relocations) and the fibers' stacks at 0x58000000.

- **In src/ (the only src/ change, `make check` byte-identical):** `N64P` on every pointer field of a record and on
  every extern that lives in N64 memory (main's data image, module data in assembly): 2,177 marks put in by
  `port/tools/mark64.py` from the survey, and a few by hand where a declarator has no star of its own
  (`} * N64P obj;`, the extern list of src/3430.c). The host declarations of the platform that alias N64 memory
  carry it too (os_thread.c's queue pointers, os_hw.c's `__osPiTable`, runlink.c's module table externs).
- **ultralib** (no licence file: never copied into the repository): `port/tools/ulhdr64.py` writes marked copies of
  its headers and sources into build/ from the list `port/tools/ultralib_n64ptr.txt` (file, line, name: 170 lines
  in 20 files, ten of them typedefs such as `OSMesg` and the audio callbacks).
- **Everything else, at build time:** `port/tools/src64.py` reads clang's AST of every translation unit (the
  32-bit flags, where the C compiles cleanly) and writes marked copies of src/, include/, port/game/ and ultralib
  into build/port/src64: every variable, field and typedef all its pointer levels; parameters and return types all
  levels but the outermost (a parameter whose address the C takes: all levels); casts all but the outermost
  (`*(u8 **) p` reads 4 bytes); `sizeof(T *)` 4; function pointers their own `(*` only. A cast whose type comes from
  a macro parameter (`OBJ_FIELD(obj, T **, 0x78)`) is marked at the argument. 5,886 marks in 281 files.
- **`port/tools/llfix64.py`, an LLVM IR pass** between `clang -S -emit-llvm` and code generation, for what clang 18
  gets wrong or x86_64 does differently: (1) a call through a `__ptr32` function pointer loads 8 bytes or crashes
  the backend: the callee is cast to a host pointer first; (2) an N64 pointer passed in a variadic position or to a
  function without a prototype (main's module calls through func_80054530) is widened; (3) `sext i32` to a
  pointer becomes zext (an address >= 0x80000000 would sign-extend), and negative pointer constants their 32-bit
  value; (4) alignment above 4 becomes 4 on memory accesses and external globals (N64 data is 4-aligned; from
  Blast Decorps' llalign64.py), and above 8 becomes 8 on the globals a file defines (as the 32-bit build places
  them: a display list in the exe's data must stay 8-aligned, since the RSP, and RT64, read display lists at
  8-byte addresses; at 4 a G_DL into one ran from the 8-byte boundary below it, through other data); stack slots
  and functions keep theirs; (5) a host address in an N64 pointer of a static initializer becomes a 32-bit
  relocation. The IR is the front end's, before any optimisation (`-Xclang -disable-llvm-passes`): there each int
  to pointer conversion is still its own `sext` + `inttoptr` (the optimiser folds the `sext` into the arithmetic
  around it, out of the pass's reach); the fixed IR is then optimised at -O1, as the 32-bit build, and generated.
- **The platform's assembly for x86_64** (port/platform/host.c, runlink.c, the guards of stage2.py): the fiber
  switch saves the Win64 callee-saved registers (rbx, rbp, rdi, rsi, r12-r15, xmm6-15), MXCSR and the x87 control
  word, and the TEB's stack fields through gs; the module trap and guards keep rcx/rdx/r8/r9 and xmm0-3 with the
  stack 16-aligned; x86_64 symbols have no leading underscore. A fault anywhere on a game thread (a fiber) is
  reported with its registers and frames, also inside a DLL: Windows can't unwind an x64 exception out of a fiber
  to the process's handler, so the run would otherwise end with no word (exit 0xC0000005, which WSL shows as 5).

**The checks.** `port/tools/ptrcheck64.py` (adapted from Blast Decorps') lists every host-width pointer left where
N64 memory is: FIELD and FNPTR (record fields), VAR (externs no C file defines), CAST, SIZEOF and PADD (pointer
arithmetic through a signed int), plus SEXT, VARG and KNR, which llfix64.py rewrites (informational). The host-only
records of the platform are listed in `port/tools/ptrcheck64_allow.txt` with the reason. `--src64 DIR` checks the
copies the x86_64 build compiles. `port/tools/layout64.py` compiles every translation unit for i686 (the sources)
and x86_64 (the copies) with `-fdump-record-layouts-simple` and compares the size, alignment and field offsets of
every record declared in src/, include/, port/game/ and ultralib (records matched by name, or by file and line for
unnamed ones). Only ultralib's printf record differs (`_Pft`, a local of `_Printf` on the host stack, whose long
double is already not the N64's in the 32-bit build); it is left out by name.

**The survey (round 145).** ptrcheck64.py over the 355 files the port compiles, before any mark: 2,282 findings
at 2,609 places: FIELD 1,596 (game 772, modules 642, ultralib 158, platform 24), VAR 312 (game 224, modules 76,
platform 8, ultralib 4), CAST 311 (game 199, modules 112), FNPTR 40, PADD 16, SIZEOF 7; SEXT 353 informational.
Blast Decorps marked the same kinds by hand in its sources (`N64P` on fields and pinned globals, `N64FN` u32 fields
for function pointers, `N64_IPTR`/`N64_A32` on the int casts, `N64_DPTR` in initializers). Here only the
declarations of N64 memory are marked in src/; casts, sizeofs, locals and parameters are the build-time copies'
work, function pointers keep their types (llfix64.py fixes the calls) and initializers need nothing (fix 5).
After the marks: ptrcheck64 over the sources leaves CAST 311, SIZEOF 7, PADD 16 and the 46 files whose locals
clang rejects as they are (all src64.py's work); over the copies (`--src64`): **0** (KNR 137, VARG 31, SEXT 350,
PADD 16 informational). layout64.py: **879 records the same, 0 different**. stage2.py --x64: 357 files, 513 of
513 main call sites matched.

**Running it.** `python3 port/runner/run64.py --out C:\...\r64 --live-dir C:\...\x64 --states NAMES` builds
`stage2.py --x64` into build/port/runner64, copies the x64 DLLs from the live folder's b/ (building them with
ARCH=x64 when missing) and runs runner.py's scenarios with that exe.

**Round 145's result.** With `--states`, the x86_64 exe matches the references in **26 of the 60 scenarios**
(01-22 and 45-48); the 32-bit build, from the same sources, in 60 of 60. The game goes another way in
22_level236_east: its checkpoints still pass, but the pictures differ from retrace 94730 (0.005, growing to 1.7 at
99300), and the N64 RAM of the state saved at 99214 differs in 112,000 words against about 73,000 in every earlier
state (those are the exe's own addresses kept in N64 memory, which differ between the two exes). Every scenario
that goes on from 22's state (23-43, 50-60) fails from its first checkpoint; 44 and 49 (from 08's state, with a
level change) fail at some checkpoints after the change (44 at 36100 and 38900, 49 at 37500).
The cause is not found yet: the game code of both builds is the same C (only pointer widths differ), so the
suspects are what the two targets compute differently, such as float to unsigned conversions (x86_64 converts
through 64 bits) and the C library's math functions. Some pictures differ below the tolerance from the start
(01_boot_logos at 750 by 0.37), possibly the x64 build of RT64 (not checked).

Two lessons of the round. A display list in the exe's data must stay 8-aligned (llfix64.py rule 4). And a tool
that reads the C's declarations as text must skip the mark: stage2.py's parse_decl took `N64P` for the type of
`T * N64P f`, so the module data views (MODULE_DATA_VIEWS) stopped following pointer fields, 208 runs of module
data widths were missing from image_tab.c and both builds went another way from scenario 07 on.

**Round 146: the causes are two stack-frame-dependent functions of the game.** The bisection (per-retrace RAM
traces of both exes from power-on, a hardware write watch and execute breakpoints on the game's RNG word and the
differing object fields) found no compiler or library difference: two functions of the game C read or write past a
local, and what that does depends on how the compiler lays out the frame. The ROM gets one result from IDO's frame;
each host build gets its own, and the runner's scenario inputs and pictures were made on the 32-bit build's.

- `collision_line_test_objects` (src/7A7D0.c) passes the address of its 12-byte `result` as the 0x54-byte query of
  func_8007C2E8, which reads the line's end, start and sizes at 0xC-0x2B. In IDO's frame those are the locals `to`
  and `from` (the line itself); in the i686 frame they are the stale bytes of `hit`, which func_80018808 writes only
  on a level hit; in the x86_64 frame something else. In 22_level236_east a member's line-of-sight test then comes
  out the other way at retrace 84173 (the member's seen flag), and the run parts from there.
- `troop_anim_pick` (module m003) gathers the matching animation entries in `u8 list[8]`; a body with more than 8
  (anim 1 of the body met in 44: 20 and more) writes past it. In the i686 frame that is the saved esi, edi, ebx
  and ebp, so the callers' registers come back changed (the 32-bit build then stores 0x10 for kind 0 in the
  member's unk4B); x86_64's frame has other things there. 44 and 49 part at retrace 35506 and 35632.

The fix: whole-body twins of both under `#if defined(PORT_HOST) && defined(PORT_FIX_UB)`, built with `stage2.py
--fix-ub` (give it `--out` a folder of its own): the first builds the query from `to` and `from` as IDO's frame
has it, the second has room for every entry. With them, the 32-bit and the x86_64 exe take the same random
numbers at every retrace of 22 (to 99300), 44 (to 43200) and 49 (to 37600). They are off by default, because the
scenario inputs from 11 on were recorded on the 32-bit build's old line-of-sight: with the 7A7D0 twin alone the
32-bit default set passes 15 of 60 (01-10, 44-48). The default x86_64 exe (no twins) passes 26 of 60 with
`--states` (01-22 and 45-48, as in round 145: 22's checkpoints pass, but the state it saves is after the parting,
so 23-43 and 50-60 fail, and 44 and 49 fail at 2 and 1 checkpoints). An x86_64 exe can't copy the 32-bit build's
results in general (they come from stale stack bytes; a twin mimicking the i686 frame for 7A7D0 only moved 22's
parting to retrace 71849). Matching all 60 on both needs the scenarios recorded again on `--fix-ub` builds (not done).

**Round 147: lockstep and MSVC** ([port_x64.md](port_x64.md)). port/runner/lockstep.py runs two exes on a scenario
and compares the N64 RAM at every retrace (hashes, dumps at the split, a hardware write watch). 32-bit against
x86_64 (`--fix-ub`) it found four more reads of bytes the game never sets (debug_text_add, anim_path_spawn_object,
m126's init, func_80032130), each now a PORT_FIX_UB twin; 01-05 are identical, 06 now splits at retrace 16563. `stage2.py --msvc` links the x86_64 exe with link.exe and
the MSVC runtime (the inline assembly moved to host_x64.masm); it runs 01 in lockstep with the clang/mingw exe.

**Round 148** ([port_x64.md](port_x64.md)): lockstep 60/60, 32-bit against x86_64 and MSVC against clang x86_64; three more twins.

## Stage 6: settings, resolution, widescreen

Round 146 (enh146). Everything here belongs to `--play` (play.bat); runs without it, the runner's and the tools',
are unchanged. Players' side: docs/play.md, "Settings".

**The settings.** `jfg.ini`'s `[video]` section adds `fullscreen`, `window` (WxH), `resolution` (`window`, `n64`,
2-9 times 320x240; 9 = 2880x2160), `aspect` (4:3 to 4:1, or `window`), `msaa` (0/2/4/8), `filtering` (`aa`,
`linear`, `nearest`: RT64's upscale filter) and `textures` (`n64` three-point or `bilinear`), next to play144's `api`
and `scale`, which the exe reads. jfg_live.dll reads the new keys (port/live/live_play.cpp) from the file the exe
names in `JFG_PLAY`; the exe sets that only with `--play` and clears it otherwise, so a stray variable or a
jfg.ini next to the runner's exe can't reach a test run. They map onto RT64's user configuration (resolution mode
and multiplier, `aspectRatio` Original/Expand/Manual with `aspectTarget`, `antialiasing`, `filtering`,
`threePointFiltering`), taken from RT64's own defaults before `setup`: a key at its default leaves the field as it
was, so with every key at its default the configuration, and the picture, are the ones the port always had.
Widescreen is RT64's "expand": the 3D scene is drawn wider and the game's 2D (the HUD, the talk boxes) keeps its
4:3 place in the middle. `fullscreen` is the desktop's resolution (SDL's borderless fullscreen); a hidden test
window (`JFG_WINDOW=hidden`) never goes fullscreen.

**The settings overlay** (as Blast Decorps' live_menu.cpp, on RT64's inspector: ImGui with its SDL2 and
D3D12/Vulkan back ends). F1 or the controller's Back+Start opens it; the game then waits inside the retrace
(jfg_live_vi) while the overlay runs its own loop: RT64 is paused (`debuggerInspector.paused`, which presents the
last frame again), the ImGui frame is built on the main thread and drawn by a render hook on RT64's present
thread. Every setting changes at once (RT64's `updateUserConfig`, `updateMultisampling` for MSAA, SDL for the
window) except the graphics API (after a restart). On closing, the changed keys are written into the settings
file in place (other lines and comments kept; through a temporary file), the controller is ignored until its
buttons are let go, and the pacing starts over. `JFG_MENU_TEST=RETRACE:KEY=VALUE;...` (testing) opens it at that
retrace, makes the changes, saves a picture of it (`--dump-dir`) and closes it.

**Closing the console.** host.c installs a console control handler under `--play`: closing the console window
(or its Windows Terminal tab), Ctrl+C, Ctrl+Break, log-off and shut-down ask the DLL to stop (`jfg_live_quit`, an
optional export), the next retrace returns 0 as after Esc, and the main thread's `host_exit` writes the save and
the report. If the game has not stopped within 3 seconds (Windows ends a closing console's process after 5), the
handler runs `host_exit` itself; `host_exit` lets only one thread through.

**Checks (round 146).** Console events from a scratch tool that gives the game a windowless console of its own:
ClosePseudoConsole (what a terminal does when its window or tab closes: CTRL_CLOSE_EVENT), Ctrl+C and Ctrl+Break
each ended a hidden `--play` run through the normal exit (the handler's line, "stopping: the window was closed",
the FlashRAM report, exit code 0, about 0.1 s after the event). Scenario 06's input under `--play` (hidden,
`--no-pace`, pictures at 15150 and 15600), one run per setting: with no `[video]` keys the game's pictures match the
runner's references; each setting changes the window's picture as expected (`resolution = 4k`: RT64 reports drawing at
2880x2160 and the window's picture is the supersampled one; `n64`: 320x240, blocky; `aspect = 16:9` in a 1280x720
window: the world fills the width, the HUD where it was; `msaa = 4`, `textures = bilinear` and `filtering =
linear` change the picture; `filtering = nearest` equals `aa` wherever the window is a whole multiple of the drawn
size, and differs where it is not, as RT64's anti-aliased pixel scaling is meant to); the overlay test
saved its picture and rewrote the file's `[video]` lines. The runner with every setting changed in a jfg.ini next
to its exe and `JFG_PLAY` in the environment: no settings line in its logs, its pictures pass. The whole set with
`--states`: 60 of 60.

## Stage 7: frame rate

Round 147 (fps147). `--play` only, like stage 6; players' side: docs/play.md, "Settings".

`[video] framerate = original | display | N` (30-1000; the overlay: original, 60, 120, display) maps onto RT64's
`refreshRate` / `refreshRateTarget` (live_play.cpp `toRT64`; `original` keeps RT64's default; RT64 caps Manual at
the display's rate). RT64 draws the in-between pictures (its frame interpolation: the frame's camera, F3DDKR's
slot-0 matrix, and draw calls matched with the previous workload's). Nothing goes into the game's display lists.
jfg_live.dll adds (live_rt64.cpp, after Blast Decorps' `interpVi`/`interpTask`):
- the game's rate, the median of the last three intervals between VI origin changes, given to
  `State::setRefreshRate` before every task (RT64 clears it after each workload);
- cuts (rate 0: the frame shown as it is): more than 8 retraces without a task, or the camera (the task's first
  perspective slot-0 matrix: eye and view direction from columns 0, 1, 3 and row 3) moving over 400 units and 4
  times its last move, or turning over 40 degrees;
- a report every 600 retraces: game frames (VI swaps), tasks, pictures presented (the draw hook's count), rates, cuts;
- testing: `JFG_DISPLAY_HZ=N` (RT64 takes the display as N Hz, vsync off), `JFG_INTERP_LOG=1` (camera per frame).

**Not yet:** RT64 makes one frame of each workload (`curFrame.set(..., 1)`) and matches it with the one before.
In much of the game a second (or third) task each frame draws a 64-wide texture after the main task, so nothing
matches and only the game's frames are shown (one picture per game frame there). Needs an RT64 patch grouping a
frame's workloads. Objects that jump without a camera cut (a teleport) smear for one frame.
**Done in round 148 (fps148):** RT64 patch 0005 draws the extra tasks once and matches main with main: docs/port_fps.md.

**The overlay's black picture** (stage 6) had the same cause: RT64's pause redraws only the last workload (that
texture) and a new resolution or aspect had dropped every render target. Those two now drop the targets when the
overlay closes; until then the picture behind keeps the old size.

**Checks (round 147).** Scenario 06 under `--play`, hidden, paced: at 120 (`JFG_DISPLAY_HZ=120`) one-task stretches
report 300 game frames, 300 tasks, 900-1075 pictures per 600 retraces (3.0-3.6 per game frame at 30; RT64 skips
late ones); two-task stretches one picture per game frame. The RDRAM pictures equal the `original` run's at 18
retraces. At 12300-12315 the RDRAM pictures come in equal pairs, the window pictures all differ step by step.
Overlay with `resolution=4` / `aspect=16:9`: black behind it on main's DLL, the game's picture now.

## Stage 8: controls

Round 148 (cam148). `--play` only, off by default; full write-up docs/port_controls.md. `[controls] dualstick`:
live_controls.cpp `padRead` rewrites only controller 1's N64 buttons and stick (left stick y and sidestep
C-left/C-right, right stick x; with R the right stick aims, the left stick works the C buttons). `camera = orbital`:
render-only; before RT64 reads a task, every matrix built with the frame's camera (slot 0's VP) gets
X inv(VP) inv(G) VP, G the orbit about a point ahead of the eye; restored right after `processDisplayLists`.
Aiming eases it back (the game aims along its own view). Testing: `JFG_PAD_SCRIPT`, `JFG_CONTROLS_LOG`.
