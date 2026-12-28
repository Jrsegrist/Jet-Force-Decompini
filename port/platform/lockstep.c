/* RAM traces for the lockstep check of two builds (stage 5, docs/port.md; port/runner/lockstep.py), compiled as host
 * code like host.c.  All of its data is host-only (.data$zzhost: a saved state neither holds nor restores it).
 *
 *   --ram-trace FILE   at every N-th retrace (--ram-every N, default 1) one record: the retrace, then a 32-bit hash
 *                      of each 32 KB block of RDRAM (256 blocks)
 *   --ram-dump LIST    at these retraces ("1000,1001"), the whole RDRAM to --ram-dump-dir DIR (ram_RETRACE.bin)
 *   --ram-ignore LO-HI,...  N64 address ranges (hex) the hash leaves out (lockstep.py gives them, with the reasons)
 *   --ram-span HEX     the masked image range's size, if larger than this exe's (below)
 *   --ram-ignore-values LO-HI,...  word values (hex) the hash counts as 0, as the exe's own addresses
 *   --ram-ignore-fb TABLE:COUNT:SIZE[,...]  buffers (hex) whose addresses the game keeps at TABLE, left out (below)
 *   --ram-watch A,...  a hardware write watch (below)
 *
 * The two exes keep some of their own addresses in N64 memory (pointers to the exe's functions and data, also with
 * the KSEG0 bit set, and to the threads' stacks at 0x58000000), which differ between them; the hash counts such a
 * word as 0.  (So a float that happens to look like one, 2.0 up to the image's end, isn't checked either.)  Every
 * file starts with the exe's ranges, so the script can apply the same rule to the dumps.  The hash is taken in the
 * retrace event, before the window's frame and the game's retrace messages, while every game thread is stopped. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "plat_host.h"

#define HOSTONLY __attribute__((section(".data$zzhost")))
#define RAM_BASE 0x80000000u
#define RAM_WORDS (0x800000u / 4)
#define BLOCKS 256u
#define BLOCK_WORDS (RAM_WORDS / BLOCKS)
#define FIB_LO 0x58000000u /* host.c's FIBER_AREA, FIBER_MAX * (FIBER_STACK + FIBER_GUARD) bytes */
#define FIB_SIZE (24u * ((1u << 20) + 0x1000u))
#define MAX_DUMPS 64

HOSTONLY static HANDLE g_trace = INVALID_HANDLE_VALUE;
HOSTONLY static const char *g_trace_path;
HOSTONLY static unsigned g_every = 1;
HOSTONLY static unsigned g_dump_at[MAX_DUMPS];
HOSTONLY static unsigned g_ndump;
HOSTONLY static const char *g_dump_dir;
HOSTONLY static uint32_t g_img_lo, g_img_size;
/* --ram-span HEX: the masked range's size, when larger than this exe's image (lockstep.py gives the larger of the two
 * exes' images, so a value between the two ends counts the same on both sides) */
HOSTONLY static uint32_t g_span, g_mask_size;
/* --ram-ignore LO-HI,...: N64 address ranges the hash skips (lockstep.py's fixed list, and the words a scenario
 * resumed from a saved state carries from a split before it) */
#define MAX_IGNORE 96
HOSTONLY static uint32_t g_ignore[MAX_IGNORE][2];
HOSTONLY static unsigned g_nignore;
/* --ram-ignore-values LO-HI,...: word values (hex) the hash counts as 0 wherever they are, as the exe's own addresses
 * (lockstep.py: pointers into the window's copy of the exe's data in the upper 4 MB, which it writes into the game's
 * display lists) */
#define MAX_IGNORE_VALUES 4
HOSTONLY static uint32_t g_ignore_values[MAX_IGNORE_VALUES][2];
HOSTONLY static unsigned g_nignore_values;
/* --ram-ignore-fb TABLE:COUNT:SIZE[,TABLE:COUNT:SIZE...] (hex): COUNT words at the N64 address TABLE hold buffers of
 * SIZE bytes the hash leaves out, read again at every retrace (lockstep.py: the game's framebuffers and its depth
 * buffer, which the window's renderer writes back into RDRAM, each build's renderer its own pixels) */
#define MAX_FB 16
#define MAX_FB_SPECS 4
HOSTONLY static uint32_t g_fb_table[MAX_FB_SPECS], g_fb_count[MAX_FB_SPECS], g_fb_size[MAX_FB_SPECS];
HOSTONLY static unsigned g_nfb;
/* the hash's time (QueryPerformanceCounter ticks), logged every 5000 records */
HOSTONLY static long long g_hash_ticks;
HOSTONLY static unsigned g_hash_records;

/* --ram-watch A[,B,C,D]: a hardware write watch (the main thread's debug registers; the game's threads are fibers on
 * it) on up to four RDRAM words: every write is logged with the retrace, the word's new value, the writing
 * instruction and the exe's return addresses on the stack (addr2line names them), at most --ram-watch-max (200) */
HOSTONLY static uint32_t g_watch[4];
HOSTONLY static unsigned g_nwatch, g_watch_max = 200, g_watch_hits;
HOSTONLY static HANDLE g_watch_thread;
extern unsigned plat_vi_count;

static LONG CALLBACK watch_hit(EXCEPTION_POINTERS *e) {
    CONTEXT *c = e->ContextRecord;
    unsigned k, n = 0;
    uintptr_t pc, sp, p;
    if (e->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !(c->Dr6 & 0xF)) return EXCEPTION_CONTINUE_SEARCH;
#if defined(__x86_64__)
    pc = (uintptr_t) c->Rip, sp = (uintptr_t) c->Rsp;
#else
    pc = (uintptr_t) c->Eip, sp = (uintptr_t) c->Esp;
#endif
    for (k = 0; k < 4; k++) {
        if (!(c->Dr6 & (1u << k)) || k >= g_nwatch || g_watch_hits >= g_watch_max) continue;
        g_watch_hits++;
        host_log("trace: vi %u watch %08X = %08X by 0x%08X stack", plat_vi_count, (unsigned) g_watch[k],
                 (unsigned) *(volatile uint32_t *) (uintptr_t) g_watch[k], (unsigned) pc);
        for (p = sp & ~(uintptr_t) 3; n < 8 && p < sp + 0x400; p += 4) {
            uint32_t v = *(const uint32_t *) p;
            if (v - g_img_lo - 0x1000u < g_img_size - 0x1000u) {
                host_log(" 0x%08X", (unsigned) v);
                n++;
            }
        }
        host_log("\n");
    }
    c->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static DWORD WINAPI watch_arm(void *main_thread) {
    CONTEXT c;
    unsigned k;
    SuspendThread((HANDLE) main_thread);
    memset(&c, 0, sizeof c);
    c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    GetThreadContext((HANDLE) main_thread, &c);
    c.Dr7 = 0;
    for (k = 0; k < g_nwatch; k++) {
        (&c.Dr0)[k] = g_watch[k];
        c.Dr7 |= (1u << (2 * k)) | (0x1u << (16 + 4 * k)) | (0x3u << (18 + 4 * k)); /* local, on writes, 4 bytes */
    }
    if (!SetThreadContext((HANDLE) main_thread, &c)) host_log("lockstep: can't set the write watch (%lu)\n", GetLastError());
    ResumeThread((HANDLE) main_thread);
    return 0;
}

static void watch_start(void) {
    HANDLE me, t;
    if (g_img_size == 0) {
        extern char __ImageBase;
        const IMAGE_NT_HEADERS *nt =
            (const IMAGE_NT_HEADERS *) (&__ImageBase + ((const IMAGE_DOS_HEADER *) &__ImageBase)->e_lfanew);
        g_img_lo = (uint32_t) (uintptr_t) &__ImageBase;
        g_img_size = (uint32_t) nt->OptionalHeader.SizeOfImage;
    }
    AddVectoredExceptionHandler(1, watch_hit);
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &me, 0, FALSE, DUPLICATE_SAME_ACCESS);
    t = CreateThread(NULL, 0, watch_arm, me, 0, NULL);
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
    g_watch_thread = me;
    host_log("lockstep: write watch on %u word(s) from %08X\n", g_nwatch, (unsigned) g_watch[0]);
}

/* "LO-HI,LO-HI" (hex) into r: the number of ranges */
static unsigned parse_ranges(const char *p, uint32_t (*r)[2], unsigned max) {
    unsigned n = 0;
    while (*p && n < max) {
        char *end, *end2;
        unsigned long lo = strtoul(p, &end, 16), hi;
        if (end == p || *end != '-') break;
        hi = strtoul(end + 1, &end2, 16);
        if (end2 == end + 1) break;
        r[n][0] = (uint32_t) lo;
        r[n++][1] = (uint32_t) hi;
        p = *end2 == ',' ? end2 + 1 : end2;
    }
    if (*p) host_log("lockstep: more than %u ranges, or a bad one, at \"%.40s\": ignored\n", max, p);
    return n;
}

int port_lockstep_option(int argc, char **argv, int *i) {
    const char *a = argv[*i];
    unsigned k;
    if (!strcmp(a, "--ram-watch") && *i + 1 < argc) {
        const char *p = argv[++*i];
        while (*p && g_nwatch < 4) {
            char *end;
            unsigned long v = strtoul(p, &end, 16);
            if (end == p) break;
            g_watch[g_nwatch++] = (uint32_t) v & ~3u;
            p = *end == ',' ? end + 1 : end;
        }
        watch_start();
    } else if (!strcmp(a, "--ram-ignore") && *i + 1 < argc) {
        g_nignore = parse_ranges(argv[++*i], g_ignore, MAX_IGNORE);
        for (k = 0; k < g_nignore; k++) g_ignore[k][0] &= ~3u;
    } else if (!strcmp(a, "--ram-ignore-fb") && *i + 1 < argc) {
        char *end = argv[++*i];
        unsigned total = 0;
        g_nfb = 0;
        while (*end && g_nfb < MAX_FB_SPECS) {
            const char *p = end;
            g_fb_table[g_nfb] = (uint32_t) strtoul(p, &end, 16);
            if (end == p) break;
            g_fb_count[g_nfb] = *end == ':' ? (uint32_t) strtoul(end + 1, &end, 16) : 0;
            g_fb_size[g_nfb] = *end == ':' ? (uint32_t) strtoul(end + 1, &end, 16) : 0;
            if (total + g_fb_count[g_nfb] > MAX_FB) g_fb_count[g_nfb] = MAX_FB - total;
            total += g_fb_count[g_nfb++];
            if (*end == ',') end++;
        }
    } else if (!strcmp(a, "--ram-ignore-values") && *i + 1 < argc) {
        g_nignore_values = parse_ranges(argv[++*i], g_ignore_values, MAX_IGNORE_VALUES);
    } else if (!strcmp(a, "--ram-watch-max") && *i + 1 < argc) {
        g_watch_max = (unsigned) strtoul(argv[++*i], NULL, 0);
    } else if (!strcmp(a, "--ram-trace") && *i + 1 < argc) {
        g_trace_path = argv[++*i];
    } else if (!strcmp(a, "--ram-every") && *i + 1 < argc) {
        g_every = (unsigned) strtoul(argv[++*i], NULL, 0);
        if (g_every == 0) g_every = 1;
    } else if (!strcmp(a, "--ram-dump") && *i + 1 < argc) {
        const char *p = argv[++*i];
        while (*p && g_ndump < MAX_DUMPS) {
            char *end;
            unsigned long v = strtoul(p, &end, 0);
            if (end == p) break;
            g_dump_at[g_ndump++] = (unsigned) v;
            p = *end == ',' ? end + 1 : end;
        }
    } else if (!strcmp(a, "--ram-span") && *i + 1 < argc) {
        g_span = (uint32_t) strtoul(argv[++*i], NULL, 16);
    } else if (!strcmp(a, "--ram-dump-dir") && *i + 1 < argc) {
        g_dump_dir = argv[++*i];
    } else {
        return 0;
    }
    return 1;
}

static void put(HANDLE h, const void *p, unsigned n) {
    DWORD done;
    if (!WriteFile(h, p, n, &done, NULL) || done != n) host_fatal("lockstep: can't write (%lu)", GetLastError());
}

static void ranges(void) {
    extern char __ImageBase;
    const IMAGE_NT_HEADERS *nt =
        (const IMAGE_NT_HEADERS *) (&__ImageBase + ((const IMAGE_DOS_HEADER *) &__ImageBase)->e_lfanew);
    g_img_lo = (uint32_t) (uintptr_t) &__ImageBase;
    g_img_size = (uint32_t) nt->OptionalHeader.SizeOfImage;
    g_mask_size = g_span > g_img_size ? g_span : g_img_size;
}

static void header(HANDLE h, const char *magic, unsigned vi) {
    uint32_t w[8];
    put(h, magic, 8);
    w[0] = vi;
    w[1] = g_img_lo;
    w[2] = g_mask_size;
    w[3] = FIB_LO;
    w[4] = FIB_SIZE;
    w[5] = BLOCKS;
    w[6] = BLOCK_WORDS * 4;
    w[7] = g_every;
    put(h, w, sizeof w);
}

static void dump(unsigned vi) {
    char path[MAX_PATH];
    HANDLE h;
    snprintf(path, sizeof path, "%s\\ram_%06u.bin", g_dump_dir ? g_dump_dir : ".", vi);
    h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) host_fatal("lockstep: can't create %s (%lu)", path, GetLastError());
    header(h, "JFGRAM1", vi);
    put(h, (const void *) (uintptr_t) RAM_BASE, RAM_WORDS * 4);
    CloseHandle(h);
    host_log("trace: vi %u RDRAM dumped to %s\n", vi, path);
}

static inline uint32_t rotl32(uint32_t x, unsigned r) {
    return (x << r) | (x >> (32u - r));
}

/* the masking rule (the header's ranges; lockstep.py's is_masked() is the same): 1 if the word counts as 0 */
static inline uint32_t masked_value(uint32_t v, uint32_t lo, uint32_t size, uint32_t vlo, uint32_t vlen) {
    return (v - lo < size) | ((v ^ 0x80000000u) - lo < size) | (v - FIB_LO < FIB_SIZE) | (v - vlo < vlen);
}

/* one block's hash: four interleaved lanes (rotate, xor the word, multiply), so the multiplies don't wait on each other;
 * the first --ram-ignore-values range is tested inline, any others in the slow loop with the address ranges */
static uint32_t hash_block(const uint32_t *w, uint32_t at, const uint32_t (*ign)[2], unsigned nign) {
    const uint32_t lo = g_img_lo, size = g_mask_size;
    const uint32_t vlo = g_nignore_values ? g_ignore_values[0][0] : 0;
    const uint32_t vlen = g_nignore_values ? g_ignore_values[0][1] - g_ignore_values[0][0] : 0;
    uint32_t h0 = 0x811C9DC5u, h1 = 0x01000193u, h2 = 0x9E3779B9u, h3 = 0x85EBCA6Bu;
    unsigned k, j;
    int slow = nign > 0 || g_nignore_values > 1;
    for (k = 0; k < BLOCK_WORDS; k += 4) {
        uint32_t v0 = w[k], v1 = w[k + 1], v2 = w[k + 2], v3 = w[k + 3];
        uint32_t z0 = masked_value(v0, lo, size, vlo, vlen), z1 = masked_value(v1, lo, size, vlo, vlen);
        uint32_t z2 = masked_value(v2, lo, size, vlo, vlen), z3 = masked_value(v3, lo, size, vlo, vlen);
        if (slow) {
            uint32_t a = at + k * 4;
            for (j = 1; j < g_nignore_values; j++) {
                uint32_t l = g_ignore_values[j][0], n = g_ignore_values[j][1] - g_ignore_values[j][0];
                z0 |= v0 - l < n, z1 |= v1 - l < n, z2 |= v2 - l < n, z3 |= v3 - l < n;
            }
            for (j = 0; j < nign; j++) {
                z0 |= a - ign[j][0] < ign[j][1] - ign[j][0];
                z1 |= a + 4 - ign[j][0] < ign[j][1] - ign[j][0];
                z2 |= a + 8 - ign[j][0] < ign[j][1] - ign[j][0];
                z3 |= a + 12 - ign[j][0] < ign[j][1] - ign[j][0];
            }
        }
        /* a G_VTX command (display lists are 8-byte pairs of words) whose address word counts as 0: its byte 1 holds
         * that address & 6 (gfx.h gSPVertexJFG), the exe's own like the address (m001's drops in the exe's .bss) */
        if ((v0 >> 24) == 0x04 && z1) v0 &= ~0x00060000u;
        if ((v2 >> 24) == 0x04 && z3) v2 &= ~0x00060000u;
        h0 = (rotl32(h0, 5) ^ (z0 ? 0 : v0)) * 0x9E3779B1u;
        h1 = (rotl32(h1, 5) ^ (z1 ? 0 : v1)) * 0x9E3779B1u;
        h2 = (rotl32(h2, 5) ^ (z2 ? 0 : v2)) * 0x9E3779B1u;
        h3 = (rotl32(h3, 5) ^ (z3 ? 0 : v3)) * 0x9E3779B1u;
    }
    return h0 ^ rotl32(h1, 8) ^ rotl32(h2, 16) ^ rotl32(h3, 24);
}

void port_lockstep_retrace(unsigned vi) {
    unsigned i;
    if (g_trace_path == NULL && g_ndump == 0) return;
    if (g_mask_size == 0) ranges();
    for (i = 0; i < g_ndump; i++)
        if (g_dump_at[i] == vi) dump(vi);
    if (g_trace_path == NULL || vi % g_every) return;
    if (g_trace == INVALID_HANDLE_VALUE) {
        g_trace = CreateFileA(g_trace_path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                              NULL);
        if (g_trace == INVALID_HANDLE_VALUE)
            host_fatal("lockstep: can't create %s (%lu)", g_trace_path, GetLastError());
        header(g_trace, "JFGLST1", vi);
        host_log("trace: vi %u RAM trace to %s (every %u; exe image %08X+%X; %u ignored ranges)\n", vi, g_trace_path,
                 g_every, (unsigned) g_img_lo, (unsigned) g_img_size, g_nignore);
    }
    {
        uint32_t rec[1 + BLOCKS];
        uint32_t ign[MAX_IGNORE + MAX_FB][2]; /* --ram-ignore's ranges, then the buffers of --ram-ignore-fb */
        unsigned nign = 0;
        const uint32_t *w = (const uint32_t *) (uintptr_t) RAM_BASE;
        unsigned b, k, j;
        LARGE_INTEGER t0, t1;
        QueryPerformanceCounter(&t0);
        for (k = 0; k < g_nignore; k++, nign++) ign[nign][0] = g_ignore[k][0], ign[nign][1] = g_ignore[k][1];
        for (j = 0; j < g_nfb; j++)
            for (k = 0; k < g_fb_count[j]; k++) {
                uint32_t p = w[(g_fb_table[j] - RAM_BASE) / 4 + k];
                if (p - RAM_BASE < RAM_WORDS * 4) ign[nign][0] = p & ~3u, ign[nign++][1] = p + g_fb_size[j];
            }
        rec[0] = vi;
        for (b = 0; b < BLOCKS; b++) {
            uint32_t at = RAM_BASE + b * BLOCK_WORDS * 4, j;
            uint32_t mine[MAX_IGNORE + MAX_FB][2]; /* the ranges that touch this block */
            unsigned n = 0;
            for (j = 0; j < nign; j++)
                if (ign[j][0] < at + BLOCK_WORDS * 4 && ign[j][1] > at) mine[n][0] = ign[j][0], mine[n++][1] = ign[j][1];
            rec[1 + b] = hash_block(w + b * BLOCK_WORDS, at, (const uint32_t (*)[2]) mine, n);
        }
        put(g_trace, rec, sizeof rec);
        QueryPerformanceCounter(&t1);
        g_hash_ticks += t1.QuadPart - t0.QuadPart;
        if (++g_hash_records % 5000 == 0) {
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            host_log("trace: vi %u RAM hash %u records, %.2f ms each\n", vi, g_hash_records,
                     1000.0 * (double) g_hash_ticks / (double) f.QuadPart / g_hash_records);
        }
    }
}
