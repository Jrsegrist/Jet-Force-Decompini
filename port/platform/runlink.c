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
 * committed.  Still to do (stage 2b): calls between modules (generated
 * guards), data snapshots for re-installs, unload/release, slots, and the
 * module sections still in assembly. */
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

extern PortModuleEntry *gRunlinkModules;
extern PortModuleSlot D_800FEAD8[16];
extern s32 gForcedColourTag2;
void *mempool_alloc_safe(s32 size, u32 colourTag);
void mempool_free(void *data);

static const void *module_fn(u32 sym) {
    u32 i;
    for (i = 0; i < port_rl_nfns; i++)
        if (port_rl_fns[i].sym == sym) return port_rl_fns[i].fn;
    return NULL;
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
    if (entry->initOffset != -1) {
        const void *f = module_fn((u32) module << 20 | (u32) entry->initOffset);
        if (f == NULL) host_fatal("module %03d: its init entry +0x%X has no C", (int) module, (unsigned) entry->initOffset);
        ((void (*)(void)) f)();
    }
    return TRUE;
}

extern u16 *D_800FEB58; /* the unload timers (10-bit timer, 6 bits: cleared together here) */
extern s32 D_800A38F0;  /* set while a module is unloaded into a slot */

static PortModuleSlot *slot_of(s32 module) {
    s32 i;
    for (i = 0; i < 16; i++)
        if (module == D_800FEAD8[i].module) return &D_800FEAD8[i];
    return NULL;
}

/* 51AD0.c's runlink_module_run: the module's run entry (its shutdown work when it is released) */
void runlink_module_run(s32 module) {
    PortModuleEntry *entry = &gRunlinkModules[module];
    const void *f;
    if (entry->runOffset == -1) return;
    if (entry->unk0 == 0 && slot_of(module) != NULL)
        host_fatal("module %03d: run entry while it is in a slot (not done yet)", (int) module);
    if (entry->unk0 == 0) return;
    f = module_fn((u32) module << 20 | (u32) entry->runOffset);
    if (f == NULL) host_fatal("module %03d: its run entry +0x%X has no C", (int) module, (unsigned) entry->runOffset);
    ((void (*)(void)) f)();
}

/* runlink_module_release / _unload: the original's bookkeeping (run entry, block freed, entry and timer
 * cleared); there is nothing to re-point at the trap, since nothing was relocated */
static void release(s32 module, int run) {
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
    host_log("trace: vi %u module %03d released\n", (unsigned) plat_vi_count, (int) module);
}

void runlink_module_release(s32 module) {
    release(module, D_800A38F0 == 0);
}

void runlink_module_unload(s32 module) {
    release(module, 1);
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

/* the trap itself: the caller's return address and arguments stay where they
 * are, and the target returns straight to the caller */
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
