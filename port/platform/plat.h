/* The headless platform layer: internal interfaces.  Included by the files
 * that replace libultra's thread, message, timer and device code; they are
 * compiled with the game's headers (ultralib's <ultra64.h>), so OSThread,
 * OSMesgQueue, OSIoMesg ... have the layout the game's C uses.
 *
 * Adapted from the Blast Corps port's src/platform/plat.h
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author). */
#ifndef PLAT_H
#define PLAT_H

#include "ultra64.h"
#include "PR/rcp.h"
#include "plat_host.h"

#ifndef VI_NTSC_CLOCK
#define VI_NTSC_CLOCK 48681812
#endif

/* plain byte loops (the game files' libc is the SDK's, the host's isn't in reach) */
static inline void PORT_MEMCPY(void *d, const void *s, u32 n) {
    u8 *dd = d;
    const u8 *ss = s;
    while (n--) *dd++ = *ss++;
}
static inline void PORT_MEMSET_ZERO(void *d, u32 n) {
    u8 *dd = d;
    while (n--) *dd++ = 0;
}
static inline void PORT_MEMSET_FF(void *d, u32 n) {
    u8 *dd = d;
    while (n--) *dd++ = 0xFF;
}

/* CPU count rate (osGetCount / osGetTime units): 46.875 MHz.  One NTSC field
 * (VI retrace) every 781250 counts = 60 Hz. */
#define PLAT_COUNT_HZ 46875000u
#define PLAT_VI_PERIOD 781250u

extern u64 plat_now;      /* virtual time in count units */
extern u32 plat_vi_count; /* retraces so far */

enum {
    PEV_VI = 1,  /* retrace (re-armed every PLAT_VI_PERIOD) */
    PEV_TIMER,   /* the timer list's Compare interrupt */
    PEV_SP_DONE, /* RSP task finished: OS_EVENT_SP */
    PEV_DP_DONE  /* RDP full sync: OS_EVENT_DP */
};
void plat_event_add(u64 when, int kind, void *p);
void plat_event_remove(int kind, void *p);
int plat_advance(void);
void plat_spin_until(u64 t);
void plat_post_event(int event);
OSThread *plat_running(void);
const char *plat_thread_name(OSThread *t);

void plat_vi_retrace(void);       /* os_hw.c */
void plat_report_cic(void);       /* os_hw.c: the CIC answer and the game's two checks */
void plat_timer_fire(void);       /* os_thread.c */

typedef struct {
    u32 gfx_tasks;
    u32 aud_tasks;
    u32 other_tasks;
    u32 pi_dmas;
    u64 pi_bytes;
    u32 si_dmas;
    u32 thread_switches;
    u32 module_installs;
} PlatStats;
extern PlatStats plat_stats;

#endif
