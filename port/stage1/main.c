/* Stage 1 of the port (docs/port.md): the headless link's host side.
 *
 * Maps the N64's RDRAM at 0x80000000 (as the Blast Corps port's rdram.c does:
 * github.com/Jrsegrist/Blast-Decorps, blastcorps/port/src/rdram.c, MIT, by the
 * same author), then calls the game's boot entry, mainproc (src/boot.c).  Every
 * symbol the game's C doesn't define is a generated trap (stubs.c, written by
 * port/tools/stage1.py) that calls stage1_stub_hit with its own name: the run
 * stops at the first one and says which.  A fault on the way is reported with
 * its code and addresses instead.
 *
 * Built as host code: Windows headers, no game headers, no prelude.
 */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RDRAM_BASE 0x80000000u
#define RDRAM_SIZE 0x800000u /* 8 MB: the game uses the first 4 (no Expansion Pak) */

extern void mainproc(void);

static int map_rdram(void) {
    void *p = VirtualAlloc((void *) (uintptr_t) RDRAM_BASE, RDRAM_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p != (void *) (uintptr_t) RDRAM_BASE) {
        fprintf(stderr, "stage1: VirtualAlloc(0x%08X) failed (got %p, error %lu)\n", RDRAM_BASE, p,
                (unsigned long) GetLastError());
        return -1;
    }
    /* N64 memory will hold 4-byte pointers (stage 2): every host address the
     * game can be handed must be below 4 GB (fixed image base, no ASLR) */
    {
        int local;
        void *heap = malloc(64);
        uintptr_t top = (uintptr_t) 1 << 32;
        if ((uintptr_t) heap >= top || (uintptr_t) &local >= top || (uintptr_t) &map_rdram >= top)
            fprintf(stderr, "stage1: note: host memory above 4 GB (heap %p, stack %p, code %p)\n", heap,
                    (void *) &local, (void *) &map_rdram);
        free(heap);
    }
    return 0;
}

static LONG WINAPI on_fault(EXCEPTION_POINTERS *e) {
    EXCEPTION_RECORD *r = e->ExceptionRecord;
    printf("stage1: FAULT code 0x%08lX at %p", (unsigned long) r->ExceptionCode, r->ExceptionAddress);
    if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2)
        printf(" (%s 0x%llX)", r->ExceptionInformation[0] == 0 ? "read" : r->ExceptionInformation[0] == 1 ? "write"
                                                                                                          : "execute",
               (unsigned long long) r->ExceptionInformation[1]);
    printf("\n");
    fflush(stdout);
    ExitProcess(3);
    return EXCEPTION_CONTINUE_SEARCH;
}

/* called by every generated trap: the first one ends the run.  With the
 * environment variable STAGE1_CONTINUE=N (a diagnostic only: the game then
 * runs on with whatever the trap leaves in the return register) the traps
 * return instead, and the run stops at the N-th distinct one */
__declspec(noinline) void stage1_stub_hit(const char *name, void *ret) {
    static int limit = -1, seen;
    static const char *names[256];
    int i;
    if (limit < 0) {
        const char *e = getenv("STAGE1_CONTINUE");
        limit = e ? atoi(e) : 0;
        if (limit > 256) limit = 256;
    }
    if (limit == 0) {
        printf("stage1: FIRST STUB HIT: %s (returning to %p)\n", name, ret);
        fflush(stdout);
        ExitProcess(2);
    }
    for (i = 0; i < seen; i++)
        if (names[i] == name) return;
    names[seen++] = name;
    printf("stage1: stub %d: %s (returning to %p)\n", seen, name, ret);
    if (seen >= limit) {
        fflush(stdout);
        ExitProcess(2);
    }
}

int main(int argc, char **argv) {
    (void) argc;
    (void) argv;
    setvbuf(stdout, NULL, _IONBF, 0);
    SetUnhandledExceptionFilter(on_fault);
    if (map_rdram()) return 1;
    printf("stage1: RDRAM mapped at 0x%08X (0x%X bytes); calling mainproc\n", RDRAM_BASE, RDRAM_SIZE);
    mainproc();
    printf("stage1: mainproc returned\n");
    return 0;
}
