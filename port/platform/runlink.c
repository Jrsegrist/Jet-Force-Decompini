/* Runlink modules, option A (docs/port.md), as far as the boot needs:
 * every module's C is linked into the program; the game's loader keeps its
 * bookkeeping, and installing a module means "take its heap block, mark it
 * loaded, run its init entry" instead of copying and relocating MIPS code.
 *
 * - func_80054530, the trap every main-segment call into a module goes
 *   through: a trampoline that looks up its call site (the host return
 *   address) in the generated site table, installs the target's module (the
 *   trap's lazy load) and tail-jumps to the target's C with the caller's
 *   arguments still on the stack (i686 cdecl); 0 when the install fails, as
 *   the ROM's trap returns.
 * - runlink_module_install (51AD0.c's, made weak in that file by stage2.py):
 *   the same checks and the same heap block as the original, without the
 *   copy and the relocations.
 *
 * The site table (rl_tab.c) comes from the main imports table of the user's
 * ROM (port/tools/rl_calls.py's reading), so it is built locally and never
 * committed.  The module sections still in assembly are filled from the ROM at
 * each install (module_data_load), and the module data in C goes back to its
 * initial values (module_cdata_reset).  Calls between modules go through
 * generated guards (port_rl_guard). */
#include "plat.h"

typedef struct {
    u32 ret; /* host return address of the call */
    u32 sym; /* runlink symbol: module << 20 | offset */
    const void *fn;
} PortRlSite;
typedef struct {
    u32 sym;
    const void *fn;
} PortRlFn;
extern const PortRlSite port_rl_sites[];
extern const u32 port_rl_nsites;
extern const PortRlFn port_rl_fns[];
extern const u32 port_rl_nfns;
typedef struct {
    u32 addr; /* a word of main's data (its N64 address) */
    u32 sym;  /* the module function it points at: module << 20 | offset */
    const void *fn;
} PortRlWord;
extern const PortRlWord port_rl_words[];
extern const u32 port_rl_nwords;
void func_80054530();

/* src/51AD0.c's module table entry (0x20 bytes) */
typedef struct {
    s32 unk0; /* the module's block (0 when not loaded) */
    s32 unk4; /* ROM offset */
    s32 unk8; /* text, data, bss sizes */
    s32 unkC;
    s32 unk10;
    u16 relocSize;
    u16 unk16;
    s32 initOffset;
    s32 runOffset;
} PortModuleEntry;
typedef struct {
    s32 unk0;
    s32 module;
} PortModuleSlot;

extern PortModuleEntry * N64P gRunlinkModules;
extern PortModuleSlot D_800FEAD8[16];
extern s32 gForcedColourTag2;
void *mempool_alloc_safe(s32 size, u32 colourTag);
void mempool_free(void *data);
s32 mempool_free_timer_get(void);
void mempool_free_timer(s32 state);
void *mempool_alloc_fixed(s32 size, u8 *address, u32 colourTag);

static const void *module_fn(u32 sym) {
    u32 i;
    for (i = 0; i < port_rl_nfns; i++)
        if (port_rl_fns[i].sym == sym) return port_rl_fns[i].fn;
    return NULL;
}

/* ---- module data still in assembly ------------------------------------------
 * The modules whose .data/.rodata (the image's data block) or .bss are still
 * assembly have one zeroed blob each (stage 1's stage1_mNNN_image, laid out as
 * the module's image), which their C reaches through rl_mNNN_XXXXX names.  At
 * each install, as the original loader copies the image, the blob's data block
 * is read from the ROM (words into host order, with the runs the C reads at
 * other widths from image_tab.c's port_mod_runs), its .bss is cleared, and the
 * whole-word relocations in the data block are applied from the image's own
 * relocation tables: module code becomes the host function of that runlink
 * symbol, module data the blob, main data its N64 address. */
typedef struct {
    unsigned module;
    unsigned char *blob;
    unsigned text, data, bss;
} PortModBlob;
extern const PortModBlob port_mod_blobs[];
extern const unsigned port_mod_nblobs;
extern const unsigned port_mod_runs[][3];
extern const unsigned port_mod_nruns;
extern const unsigned port_mod_images_rom, port_mod_symtab_rom;

static u32 rom_be32(u32 off) {
    const u8 *p = host_opts.rom + off;
    if (off + 4 > host_opts.rom_size) return 0;
    return (u32) p[0] << 24 | (u32) p[1] << 16 | (u32) p[2] << 8 | p[3];
}

static const PortModBlob *blob_of(u32 module) {
    u32 i;
    for (i = 0; i < port_mod_nblobs; i++)
        if (port_mod_blobs[i].module == module) return &port_mod_blobs[i];
    return NULL;
}

/* a module data word that points at module code with no C function behind it */
static void module_code_without_c(void) {
    host_fatal("a call through a module's data reached module code that has no C function");
}

/* where module << 20 | offset is in this process: 0 if nowhere known */
static u32 runlink_addr(u32 sym) {
    u32 m = sym >> 20, off = sym & 0xFFFFF;
    const PortModBlob *b;
    if (m == 4093 || m == 4094) return 0x800A0660u + off; /* main's .rodata/.data: the data image */
    if (m == 4095) return 0x800B0B50u + off;             /* main's .bss */
    if (m == 0 || m > 157) return 0;                     /* main's code: no table of host functions here */
    if (off < (u32) gRunlinkModules[m].unk8) {
        const void *f = module_fn(sym);
        return (u32) (f != NULL ? f : (const void *) module_code_without_c);
    }
    b = blob_of(m);
    return b != NULL ? (u32) b->blob + off : 0;
}

/* the module's image in the ROM: the table's offset from the images, made absolute at boot (51AD0.c's install DMAs
 * from entry->unk4 as it is) */
static u32 module_image_rom(s32 module) {
    u32 img = (u32) gRunlinkModules[module].unk4;
    if (img < port_mod_images_rom) img += port_mod_images_rom;
    return img;
}

/* A whole word of a module's data that names a symbol of another module (kind 0, R_MIPS_32), as 51AD0.c's
 * runlink_reloc_target resolves it: the symbol, or the trap while its module is not loaded (for data symbols too:
 * the ROM gives every unloaded R_MIPS_32 target the trap).  So a table of functions in another module (module 3's
 * body updates, sBodyUpdates) holds the trap until that module is installed, and the caller's
 * runlink_load_target_module installs it, as on the N64. */
static u32 module_word_target(s32 module, u32 sym, u32 addend) {
    u32 m = sym >> 20, target;
    if (m >= 1 && m <= 157 && (s32) m != module && gRunlinkModules[m].unk0 == 0) return (u32) func_80054530;
    target = runlink_addr(sym);
    return target != 0 ? target + addend : 0;
}

/* Calls fn for every whole word in module's data block that its relocation tables fill (both tables), with the
 * entry's kind, its symbol word and the word's offset in the image */
typedef void (*ModWordFn)(s32 module, const PortModBlob *b, u32 img, u32 kind, u32 word, u32 off, void *arg);
static void module_data_words(s32 module, ModWordFn fn, void *arg) {
    const PortModBlob *b = blob_of((u32) module);
    PortModuleEntry *entry = &gRunlinkModules[module];
    u32 img, k, i;
    if (b == NULL) return;
    img = module_image_rom(module);
    for (k = 0; k < 2; k++) {
        u32 tab = img + b->text + b->data + (k ? entry->relocSize : 0), size = k ? entry->unk16 : entry->relocSize;
        for (i = 0; i + 8 <= size; i += 8) {
            u32 word = rom_be32(tab + i), info = rom_be32(tab + i + 4), off = info >> 8;
            if (((info >> 4) & 15) != 2 || off < b->text || off + 4 > b->text + b->data) continue;
            fn(module, b, img, info & 15, word, off, arg);
        }
    }
}

typedef struct {
    s32 target;    /* the module being installed or released */
    int installed; /* 1: point the words at it; 0: clear them (the ROM's release writes 0 to an R_MIPS_32) */
    u32 count;
} WordsArg;

static void relink_word(s32 module, const PortModBlob *b, u32 img, u32 kind, u32 word, u32 off, void *arg) {
    WordsArg *a = arg;
    u32 s;
    if (kind != 0) return;
    s = rom_be32(port_mod_symtab_rom + 4 * word);
    if ((s32) (s >> 20) != a->target) return;
    *(u32 *) (b->blob + off) = a->installed ? module_word_target(module, s, rom_be32(img + off)) : 0;
    a->count++;
}

/* 51AD0.c's install and release also walk every other loaded module's relocations: an install points the loaded
 * modules' references to the new module at it, a release points them at the trap (calls) or 0 (whole words).  Here
 * only the whole words of the modules' data in assembly need it (module C reaches other modules through guards). */
static void module_words_of_others(s32 module, int installed) {
    s32 i;
    WordsArg a;
    a.target = module;
    a.installed = installed;
    for (i = 1; i <= 157; i++) {
        if (i == module || gRunlinkModules[i].unk0 == 0) continue;
        a.count = 0;
        module_data_words(i, relink_word, &a);
        if (a.count)
            host_log("trace: vi %u module %03d: %u data words of module %03d %s\n", (unsigned) plat_vi_count,
                     (int) module, (unsigned) a.count, (int) i, installed ? "point at it" : "cleared");
    }
}

static void module_data_load(s32 module) {
    const PortModBlob *b = blob_of((u32) module);
    PortModuleEntry *entry = &gRunlinkModules[module];
    u32 img, i, k, unresolved = 0, applied = 0, traps = 0;
    if (b == NULL) return;
    img = module_image_rom(module);
    if (b->text != (u32) entry->unk8 || b->data != (u32) entry->unkC || img + b->text + b->data > host_opts.rom_size)
        host_fatal("module %03d: the ROM's image (text 0x%X, data 0x%X) is not the build's", (int) module,
                   (unsigned) entry->unk8, (unsigned) entry->unkC);
    PORT_MEMCPY(b->blob + b->text, host_opts.rom + img + b->text, b->data);
    for (i = 0; i < b->bss; i++) b->blob[b->text + b->data + i] = 0;
    for (i = 0; i + 4 <= b->data; i += 4) {
        u8 *p = b->blob + b->text + i, t;
        t = p[0], p[0] = p[3], p[3] = t;
        t = p[1], p[1] = p[2], p[2] = t;
    }
    for (i = 0; i < port_mod_nruns; i++) {
        u32 sym = port_mod_runs[i][0], off = sym & 0xFFFFF, n = port_mod_runs[i][1], w = port_mod_runs[i][2];
        if (sym >> 20 != (u32) module) continue;
        PORT_MEMCPY(b->blob + off, host_opts.rom + img + off, n);
        for (k = 0; w == 2 && k + 2 <= n; k += 2) {
            u8 t = b->blob[off + k];
            b->blob[off + k] = b->blob[off + k + 1];
            b->blob[off + k + 1] = t;
        }
    }
    /* the relocation tables follow the data block: the whole-word entries that land in it */
    for (k = 0; k < 2; k++) {
        u32 tab = img + b->text + b->data + (k ? entry->relocSize : 0), size = k ? entry->unk16 : entry->relocSize;
        for (i = 0; i + 8 <= size; i += 8) {
            u32 word = rom_be32(tab + i), info = rom_be32(tab + i + 4), off = info >> 8, target = 0;
            u32 *p;
            if (((info >> 4) & 15) != 2 || off < b->text || off + 4 > b->text + b->data) continue;
            p = (u32 *) (b->blob + off);
            if ((info & 15) == 1) {
                target = runlink_addr((u32) module << 20 | (word + *p)); /* a section start + the offset */
            } else if ((info & 15) == 0) {
                target = module_word_target(module, rom_be32(port_mod_symtab_rom + 4 * word), *p);
                traps += target == (u32) func_80054530;
            }
            if (target == 0) unresolved++;
            *p = target;
            applied++;
        }
    }
    host_log("trace: vi %u module %03d data: 0x%X bytes from the ROM, %u pointers (%u to nothing known: 0; %u to the "
             "trap)\n", (unsigned) plat_vi_count, (int) module, (unsigned) b->data, (unsigned) applied,
             (unsigned) unresolved, (unsigned) traps);
}

typedef struct {
    u32 addr;  /* the word looked for */
    s32 found; /* the module its relocation names, -1 if none */
} FindArg;

static void find_word(s32 module, const PortModBlob *b, u32 img, u32 kind, u32 word, u32 off, void *arg) {
    FindArg *a = arg;
    (void) module, (void) img;
    if (a->found >= 0 || (u32) (b->blob + off) != a->addr) return;
    if (kind == 0) a->found = (s32) (rom_be32(port_mod_symtab_rom + 4 * word) >> 20);
    else a->found = module; /* a word into its own module (loaded) */
}

/* ---- module data in C ---------------------------------------------------------
 * A module's C data (its object's .data and .bss) is linked between two markers
 * (stage2.py: the object's sections renamed .data$jfgmNNNb/c, the markers in
 * .data$jfgmNNNa/d of mod_data.c, which the linker sorts by name).  The original
 * loader copies a module's data again at every install, so a module installed a
 * second time starts from its initial values, not from what it left behind: the
 * ranges are copied once, before the first module install (nothing has run module
 * code then), and each install copies its module's range back. */
typedef struct {
    unsigned module;
    unsigned char *start, *end;
} PortModCData;
extern const PortModCData port_mod_cdata[];
extern const unsigned port_mod_ncdata;
/* per port_mod_cdata entry: the range's initial bytes (host memory: kept out of a saved state, host.c, and made
 * again before one is restored) */
__attribute__((section(".data$zzhost"))) static unsigned char **g_cdata_initial;

void port_rl_cdata_capture(void) {
    u32 i;
    if (g_cdata_initial != NULL) return;
    g_cdata_initial = host_calloc(port_mod_ncdata * sizeof *g_cdata_initial + 1);
    for (i = 0; i < port_mod_ncdata; i++) {
        const PortModCData *d = &port_mod_cdata[i];
        if (d->end <= d->start || (i > 0 && d->start < port_mod_cdata[i - 1].end))
            host_fatal("module %03d: its C data bounds are out of order (%p-%p)", (int) d->module,
                       (void *) d->start, (void *) d->end);
        g_cdata_initial[i] = host_calloc(d->end - d->start);
        PORT_MEMCPY(g_cdata_initial[i], d->start, d->end - d->start);
    }
}

static void module_cdata_reset(s32 module) {
    u32 i, k, n, changed;
    port_rl_cdata_capture();
    for (i = 0; i < port_mod_ncdata; i++) {
        const PortModCData *d = &port_mod_cdata[i];
        if (d->module != (unsigned) module) continue;
        n = d->end - d->start;
        for (k = 0, changed = 0; k < n; k++) changed += d->start[k] != g_cdata_initial[i][k];
        PORT_MEMCPY(d->start, g_cdata_initial[i], n);
        if (changed)
            host_log("trace: vi %u module %03d C data: 0x%X bytes, %u back to their initial values\n",
                     (unsigned) plat_vi_count, (int) module, (unsigned) n, (unsigned) changed);
    }
}

/* Main's data words that point into a module (the ROM's import table, R_MIPS_32 entries: the effect slots' handlers,
 * 6F9F0.c's D_800A6E1C): the ROM's install applies main's imports of the module, so each such word then holds the
 * module's function, and its release points them back at the trap (51AD0.c's runlink_load_target_module finds the
 * word's import and installs the module when a caller finds the trap there).  Here: the function's C, or the trap. */
static void module_words(s32 module, int installed) {
    u32 i;
    for (i = 0; i < port_rl_nwords; i++) {
        const PortRlWord *w = &port_rl_words[i];
        u32 *word = (u32 *) w->addr;
        if ((s32) (w->sym >> 20) != module) continue;
        if (installed && w->fn == NULL)
            host_fatal("module %03d: main's data word %08X points at +0x%05X, which has no C function", (int) module,
                       (unsigned) w->addr, (unsigned) (w->sym & 0xFFFFF));
        *word = installed ? (u32) w->fn : 0; /* the ROM's release and unload write 0 to an R_MIPS_32 */
        host_log("trace: vi %u module %03d: main's data word %08X %s\n", (unsigned) plat_vi_count, (int) module,
                 (unsigned) w->addr, installed ? "points at its function" : "cleared");
    }
}

s32 runlink_module_install(s32 module);

/* 51AD0.c's runlink_load_target_module: a word that still holds the trap is looked up among main's imports, then
 * among the loaded modules' data words, and the module it points into is installed (which writes the word, above);
 * FALSE if the word isn't the trap or no relocation fills it.  (The original searches the relocation tables in
 * RDRAM, which the port never relocates from.) */
s32 runlink_load_target_module(u32 *addr) {
    u32 i;
    s32 m;
    FindArg a;
    if (*addr != (u32) func_80054530) return FALSE;
    for (i = 0; i < port_rl_nwords; i++)
        if (port_rl_words[i].addr == (u32) addr) {
            runlink_module_install((s32) (port_rl_words[i].sym >> 20));
            return TRUE;
        }
    a.addr = (u32) addr;
    a.found = -1;
    for (m = 1; m <= 157 && a.found < 0; m++)
        if (gRunlinkModules[m].unk0 != 0) module_data_words(m, find_word, &a);
    if (a.found < 0) return FALSE;
    if (a.found >= 1 && a.found <= 157) runlink_module_install(a.found);
    return TRUE;
}

s32 runlink_module_install(s32 module) {
    PortModuleEntry *entry = &gRunlinkModules[module];
    s32 i;
    if (entry->unk0 != 0) return TRUE;
    for (i = 0; i < 16; i++)
        if (module == D_800FEAD8[i].module) return FALSE;
    gForcedColourTag2 = module;
    entry->unk0 = (s32) mempool_alloc_safe(entry->unk8 + entry->unkC + entry->unk10 + entry->relocSize, 0x7F7F7FFF);
    gForcedColourTag2 = -1;
    if (entry->unk0 == 0) {
        host_log("trace: vi %u module %03d: install failed (out of memory)\n", (unsigned) plat_vi_count, (int) module);
        return FALSE;
    }
    /* the original's temporary buffer for the extra relocations, for the heap's sake */
    if (entry->unk16) {
        void *extra = mempool_alloc_safe(entry->unk16, 0x7F7F7FFF);
        if (extra == NULL) {
            mempool_free((void *) entry->unk0);
            entry->unk0 = 0;
            return FALSE;
        }
        mempool_free(extra);
    }
    plat_stats.module_installs++;
    if (plat_stats.module_installs == 1) host_milestone("first module install");
    host_log("trace: vi %u module %03d installed: block %08X (+%X), init %s\n", (unsigned) plat_vi_count, (int) module,
             (unsigned) entry->unk0, (unsigned) (entry->unk8 + entry->unkC + entry->unk10 + entry->relocSize),
             entry->initOffset == -1 ? "none" : "yes");
    module_data_load(module);
    module_cdata_reset(module);
    module_words(module, 1);
    module_words_of_others(module, 1);
    if (entry->initOffset != -1) {
        const void *f = module_fn((u32) module << 20 | (u32) entry->initOffset);
        if (f == NULL) host_fatal("module %03d: its init entry +0x%X has no C", (int) module, (unsigned) entry->initOffset);
        ((void (*)(void)) f)();
    }
    return TRUE;
}

extern u16 * N64P D_800FEB58; /* the unload timers (10-bit timer, 6 bits: cleared together here) */
extern s32 D_800A38F0;  /* set while a module is unloaded into a slot */

static PortModuleSlot *slot_of(s32 module) {
    s32 i;
    for (i = 0; i < 16; i++)
        if (module == D_800FEAD8[i].module) return &D_800FEAD8[i];
    return NULL;
}

/* 51AD0.c's runlink_module_load_from_slot.  The pause screen moves modules into slots: their code's memory goes
 * back to the heap, their data, bss and relocations stay where they are.  Loading one back reads its code again
 * and relocates it from the relocations kept in the block; the host's blocks hold no relocations (and need none),
 * so here it is the original's heap steps and bookkeeping alone.  The module's data is not read again: it keeps
 * what the module left in it, as on the N64, and its init entry does not run. */
void runlink_module_load_from_slot(s32 module) {
    PortModuleEntry *entry = &gRunlinkModules[module];
    PortModuleSlot *slot = slot_of(module);
    s32 timer;
    if (slot == NULL) return;
    timer = mempool_free_timer_get();
    mempool_free_timer(0);
    mempool_free((void *) (slot->unk0 + entry->unk8));
    mempool_free_timer(timer);
    entry->unk0 = (s32) mempool_alloc_fixed(entry->unk8 + entry->unkC + entry->unk10 + entry->relocSize,
                                            (u8 *) slot->unk0, 0x7F7F7FFF);
    if (entry->unk0 == 0) {
        host_log("trace: vi %u module %03d: not loaded back from its slot (its memory is taken)\n",
                 (unsigned) plat_vi_count, (int) module);
        return;
    }
    if (entry->unk16) { /* the buffer for the extra relocations, for the heap's sake */
        void *extra = mempool_alloc_safe(entry->unk16, 0x7F7F7FFF);
        if (extra == NULL) {
            mempool_free((void *) entry->unk0);
            return;
        }
        timer = mempool_free_timer_get();
        mempool_free_timer(0);
        mempool_free(extra);
        mempool_free_timer(timer);
    }
    slot->module = 0xFFB;
    host_log("trace: vi %u module %03d loaded back from its slot: block %08X\n", (unsigned) plat_vi_count,
             (int) module, (unsigned) entry->unk0);
}

/* 51AD0.c's runlink_module_run: the module's run entry (its shutdown work when it is released), the module first
 * loaded back if it is in a slot */
void runlink_module_run(s32 module) {
    PortModuleEntry *entry = &gRunlinkModules[module];
    const void *f;
    if (entry->runOffset == -1) return;
    if (entry->unk0 == 0) runlink_module_load_from_slot(module);
    if (entry->unk0 == 0) return;
    f = module_fn((u32) module << 20 | (u32) entry->runOffset);
    if (f == NULL) host_fatal("module %03d: its run entry +0x%X has no C", (int) module, (unsigned) entry->runOffset);
    ((void (*)(void)) f)();
}

/* runlink_module_release / _unload: the original's bookkeeping (run entry, block freed, entry and timer
 * cleared), main's data words to the module cleared, and with a release (not an unload, which walks only main's
 * relocations) the loaded modules' data words to it too; the code needs nothing, since nothing was relocated */
static void release(s32 module, int run, int others) {
    PortModuleEntry *entry = &gRunlinkModules[module];
    PortModuleSlot *slot;
    if (run) runlink_module_run(module);
    if (entry->unk0 == 0) {
        slot = slot_of(module);
        if (slot != NULL) {
            mempool_free((void *) (slot->unk0 + entry->unk8));
            slot->module = 0xFFB;
        }
        return;
    }
    mempool_free((void *) entry->unk0);
    entry->unk0 = 0;
    D_800FEB58[module] = 0;
    module_words(module, 0);
    if (others) module_words_of_others(module, 0);
    host_log("trace: vi %u module %03d released\n", (unsigned) plat_vi_count, (int) module);
}

void runlink_module_release(s32 module) {
    release(module, D_800A38F0 == 0, 1);
}

void runlink_module_unload(s32 module) {
    release(module, 1, 0);
}

/* the trap's lookup: the call site's target, its module installed; 0 if that fails */
const void *port_rl_resolve(u32 ret) {
    u32 lo = 0, hi = port_rl_nsites;
    const PortRlSite *s = NULL;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (port_rl_sites[mid].ret < ret) lo = mid + 1;
        else hi = mid;
    }
    if (lo < port_rl_nsites && port_rl_sites[lo].ret == ret) s = &port_rl_sites[lo];
    if (s == NULL) host_fatal("module call from 0x%08X: not in the site table", (unsigned) ret);
    if (host_verbose)
        host_log("rl: call from %08X to module %03d +0x%05X\n", (unsigned) ret, (int) (s->sym >> 20),
                 (unsigned) (s->sym & 0xFFFFF));
    if (!runlink_module_install((s32) (s->sym >> 20))) return NULL;
    if (s->fn == NULL)
        host_fatal("module call from 0x%08X: module %03d +0x%05X has no C function", (unsigned) ret,
                   (int) (s->sym >> 20), (unsigned) (s->sym & 0xFFFFF));
    return s->fn;
}

/* the guard of every call from one module into another (stage2.py module_guards, generated guards.c): the
 * callee's module installed first, as the ROM's trap does for a module's imports; 0 if that fails */
s32 port_rl_guard(s32 module) {
    if (host_verbose) host_log("rl: guard: module %03d\n", (int) module);
    return runlink_module_install(module);
}

/* the trap itself: the caller's return address and arguments stay where they
 * are, and the target returns straight to the caller */
#if defined(__x86_64__)
/* stage 5 (docs/port.md), the x86_64 build: the argument registers (rcx rdx r8 r9, xmm0-xmm3) kept across the
 * lookup, the stack 16-byte aligned with its 32-byte home area for the call */
__asm__(".text\n"
        ".globl func_80054530\n"
        "func_80054530:\n"
        "    movq (%rsp), %rax\n"
        "    pushq %rcx\n"
        "    pushq %rdx\n"
        "    pushq %r8\n"
        "    pushq %r9\n"
        "    subq $104, %rsp\n"
        "    movdqu %xmm0, 32(%rsp)\n"
        "    movdqu %xmm1, 48(%rsp)\n"
        "    movdqu %xmm2, 64(%rsp)\n"
        "    movdqu %xmm3, 80(%rsp)\n"
        "    movl %eax, %ecx\n"
        "    call port_rl_resolve\n"
        "    movdqu 32(%rsp), %xmm0\n"
        "    movdqu 48(%rsp), %xmm1\n"
        "    movdqu 64(%rsp), %xmm2\n"
        "    movdqu 80(%rsp), %xmm3\n"
        "    addq $104, %rsp\n"
        "    popq %r9\n"
        "    popq %r8\n"
        "    popq %rdx\n"
        "    popq %rcx\n"
        "    testq %rax, %rax\n"
        "    jz 1f\n"
        "    jmpq *%rax\n"
        "1:  ret\n");
#else
__asm__(".text\n"
        ".globl _func_80054530\n"
        "_func_80054530:\n"
        "    movl (%esp), %eax\n"
        "    pushl %eax\n"
        "    call _port_rl_resolve\n"
        "    addl $4, %esp\n"
        "    testl %eax, %eax\n"
        "    jz 1f\n"
        "    jmp *%eax\n"
        "1:  xorl %edx, %edx\n"
        "    ret\n");
#endif
