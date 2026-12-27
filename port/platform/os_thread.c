/* Threads, message queues, events, timers and the virtual clock.
 *
 * From the Blast Corps port's src/platform/os_thread.c and os_time.c
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author), without its emulator-synchronisation options.
 *
 * Model: libultra's single-CPU priority scheduler, run cooperatively.  Every
 * game thread is a host fiber; exactly one runs at a time, and control only
 * changes hands where libultra would switch threads: a thread blocks
 * (osRecvMesg on an empty queue, osSendMesg on a full one), readies a
 * higher-priority thread, or an "interrupt" (retrace, timer, RSP/RDP done)
 * readies a thread that outranks the running one.  Run queues are ordered by
 * priority, FIFO among equals.
 *
 * Time is virtual (count units, 46.875 MHz) and moves when every game thread
 * is blocked (the clock jumps to the next event), and by a little on each
 * osGetTime/osGetCount (so a busy-wait on the clock gets somewhere).  The
 * idle thread is parked when it lowers itself to OS_PRIORITY_IDLE: the host
 * loop plays its part. */
#include "plat.h"

#define MAX_THREADS 16

typedef struct {
    OSThread *t;
    HostFiber fiber;
    void (*entry)(void *);
    void *arg;
    int alive;
    int ran;
} HostThread;

static HostThread g_threads[MAX_THREADS];
static HostFiber g_main_fiber;
static OSThread *g_running; /* NULL while the host loop runs */
/* N64P (include/n64ptr.h): a thread's queue field points at these lists as at a message queue's */
static OSThread * N64P g_runq;    /* ready threads, highest priority first */
static OSThread * N64P g_active;  /* all created threads (tlnext) */
static OSThread *g_idle;    /* parked idle thread */

u64 plat_now;
u32 plat_vi_count;
PlatStats plat_stats;

OSThread *plat_running(void) {
    return g_running;
}

static HostThread *host_of(OSThread *t) {
    int i;
    for (i = 0; i < MAX_THREADS; i++)
        if (g_threads[i].t == t) return &g_threads[i];
    return NULL;
}

const char *plat_thread_name(OSThread *t) {
    static char buf[4][32];
    static int k;
    char *b = buf[k++ & 3], *p = b;
    u32 id, a = (u32) t, i;
    const char *hex = "0123456789ABCDEF";
    if (t == NULL) return "host";
    id = (u32) t->id;
    if (id >= 10) *p++ = '0' + (id / 10) % 10;
    *p++ = '0' + id % 10;
    *p++ = '@';
    for (i = 0; i < 8; i++) *p++ = hex[(a >> (28 - 4 * i)) & 0xF];
    *p = 0;
    return b;
}

/* ---- queues ------------------------------------------------------------ */

static void enqueue(OSThread * N64P *q, OSThread *t) {
    OSThread * N64P *pp = q;
    while (*pp != NULL && (*pp)->priority >= t->priority) pp = &(*pp)->next;
    t->next = *pp;
    *pp = t;
    t->queue = q;
}

static OSThread *pop(OSThread * N64P *q) {
    OSThread *t = *q;
    if (t != NULL) {
        *q = t->next;
        t->next = NULL;
        t->queue = NULL;
    }
    return t;
}

static void unlink_thread(OSThread *t) {
    OSThread * N64P *pp = t->queue;
    if (pp == NULL) return;
    while (*pp != NULL && *pp != t) pp = &(*pp)->next;
    if (*pp == t) *pp = t->next;
    t->next = NULL;
    t->queue = NULL;
}

/* ---- switching --------------------------------------------------------- */

static void note_switch(OSThread *from, OSThread *to) {
    HostThread *h = to ? host_of(to) : NULL;
    plat_stats.thread_switches++;
    if (plat_stats.thread_switches <= host_opts.trace_switches || (h != NULL && !h->ran))
        host_log("trace: vi %u switch %u: %s -> %s%s\n", (unsigned) plat_vi_count, (unsigned) plat_stats.thread_switches,
                 plat_thread_name(from), plat_thread_name(to), h != NULL && !h->ran ? " (first run)" : "");
    if (h != NULL) h->ran = 1;
}

static void dispatch_from_thread(void) {
    OSThread *next = pop(&g_runq), *from = g_running;
    note_switch(from, next);
    if (next == NULL) {
        g_running = NULL;
        host_fiber_switch(g_main_fiber);
    } else {
        HostThread *h = host_of(next);
        g_running = next;
        next->state = OS_STATE_RUNNING;
        host_fiber_switch(h->fiber);
    }
}

static void enqueue_and_yield(OSThread * N64P *q) {
    if (q != NULL) enqueue(q, g_running);
    dispatch_from_thread();
}

static void maybe_preempt(void) {
    if (g_running != NULL && g_runq != NULL && g_running->priority < g_runq->priority) {
        g_running->state = OS_STATE_RUNNABLE;
        enqueue_and_yield(&g_runq);
    }
}

static void fiber_main(void *arg) {
    HostThread *h = arg;
    h->entry(h->arg);
    osDestroyThread(NULL);
}

/* ---- threads ----------------------------------------------------------- */

void osCreateThread(OSThread *t, OSId id, void (*entry)(void *), void *arg, void *sp, OSPri pri) {
    HostThread *h = host_of(t);
    int i;
    (void) sp; /* game stacks stay unused; fibers have host stacks */
    if (h == NULL) {
        for (i = 0; i < MAX_THREADS && g_threads[i].t != NULL; i++) {}
        if (i == MAX_THREADS) host_fatal("osCreateThread: too many threads");
        h = &g_threads[i];
    } else if (h->fiber != NULL) {
        host_fiber_delete(h->fiber);
    }
    h->t = t;
    h->entry = entry;
    h->arg = arg;
    h->alive = 1;
    h->ran = 0;
    h->fiber = host_fiber_create(fiber_main, h);
    t->next = NULL;
    t->priority = pri;
    t->queue = NULL;
    t->tlnext = g_active;
    g_active = t;
    t->state = OS_STATE_STOPPED;
    t->flags = 0;
    t->id = id;
    t->fp = 0;
    host_log("trace: vi %u thread create %s pri %d entry 0x%08X\n", (unsigned) plat_vi_count, plat_thread_name(t),
             (int) pri, (unsigned) (u32) entry);
}

void osStartThread(OSThread *t) {
    /* --no-audio: the audio manager's thread (id -4, src/2610.c) is never started (a diagnostic: its
     * synthesizer reads the sound banks, which are still in the ROM's byte order) */
    if (host_opts.audio_off && t->id == -4) {
        host_log("trace: vi %u thread %s held (--no-audio)\n", (unsigned) plat_vi_count, plat_thread_name(t));
        return;
    }
    switch (t->state) {
        case OS_STATE_WAITING:
            t->state = OS_STATE_RUNNABLE;
            enqueue(&g_runq, t);
            break;
        case OS_STATE_STOPPED:
            if (t->queue == NULL || t->queue == &g_runq) {
                t->state = OS_STATE_RUNNABLE;
                enqueue(&g_runq, t);
            } else {
                t->state = OS_STATE_WAITING;
                enqueue(t->queue, t);
                {
                    OSThread *w = pop(t->queue);
                    w->state = OS_STATE_RUNNABLE;
                    enqueue(&g_runq, w);
                }
            }
            break;
        default:
            break;
    }
    maybe_preempt();
}

void osDestroyThread(OSThread *t) {
    OSThread * N64P *pp;
    HostThread *h;
    if (t == NULL) t = g_running;
    if (t == NULL) return;
    if (t->state != OS_STATE_STOPPED) unlink_thread(t);
    for (pp = &g_active; *pp != NULL; pp = &(*pp)->tlnext) {
        if (*pp == t) {
            *pp = t->tlnext;
            break;
        }
    }
    t->state = OS_STATE_STOPPED;
    h = host_of(t);
    host_log("trace: vi %u thread destroy %s\n", (unsigned) plat_vi_count, plat_thread_name(t));
    if (t == g_running) {
        if (h) h->alive = 0;
        dispatch_from_thread();
        host_fatal("destroyed thread resumed");
    }
    if (h != NULL) {
        host_fiber_delete(h->fiber);
        h->fiber = NULL;
        h->alive = 0;
    }
}

void osSetThreadPri(OSThread *t, OSPri pri) {
    if (t == NULL) t = g_running;
    if (t == NULL) return;
    if (t == g_running && pri == OS_PRIORITY_IDLE) {
        t->priority = pri;
        t->state = OS_STATE_RUNNABLE;
        g_idle = t;
        host_log("trace: vi %u thread %s is the idle thread (parked)\n", (unsigned) plat_vi_count, plat_thread_name(t));
        dispatch_from_thread();
        host_fatal("idle thread resumed");
    }
    if (t->priority != pri) {
        t->priority = pri;
        if (t != g_running && t->state != OS_STATE_STOPPED && t->queue != NULL) {
            OSThread * N64P *q = t->queue;
            unlink_thread(t);
            enqueue(q, t);
        }
        maybe_preempt();
    }
}

OSPri osGetThreadPri(OSThread *t) {
    if (t == NULL) t = g_running;
    return t ? t->priority : 0;
}

OSId osGetThreadId(OSThread *t) {
    if (t == NULL) t = g_running;
    return t ? t->id : 0;
}

void osYieldThread(void) {
    if (g_running == NULL) return;
    g_running->state = OS_STATE_RUNNABLE;
    enqueue_and_yield(&g_runq);
}

/* ---- messages ---------------------------------------------------------- */

void osCreateMesgQueue(OSMesgQueue *mq, OSMesg *msg, s32 count) {
    mq->mtqueue = NULL;
    mq->fullqueue = NULL;
    mq->validCount = 0;
    mq->first = 0;
    mq->msgCount = count;
    mq->msg = msg;
}

static void block_on(OSThread * N64P *q) {
    if (g_running == NULL) host_fatal("blocking message call outside a game thread");
    g_running->state = OS_STATE_WAITING;
    enqueue_and_yield(q);
}

static void wake_one(OSThread * N64P *q) {
    OSThread *t = pop(q);
    if (t != NULL) {
        t->state = OS_STATE_RUNNABLE;
        enqueue(&g_runq, t);
        maybe_preempt();
    }
}

s32 osSendMesg(OSMesgQueue *mq, OSMesg msg, s32 flag) {
    while (mq->validCount >= mq->msgCount) {
        if (flag != OS_MESG_BLOCK) return -1;
        block_on(&mq->fullqueue);
    }
    mq->msg[(mq->first + mq->validCount) % mq->msgCount] = msg;
    mq->validCount++;
    wake_one(&mq->mtqueue);
    return 0;
}

s32 osJamMesg(OSMesgQueue *mq, OSMesg msg, s32 flag) {
    while (mq->validCount >= mq->msgCount) {
        if (flag != OS_MESG_BLOCK) return -1;
        block_on(&mq->fullqueue);
    }
    mq->first = (mq->first + mq->msgCount - 1) % mq->msgCount;
    mq->msg[mq->first] = msg;
    mq->validCount++;
    wake_one(&mq->mtqueue);
    return 0;
}

static void clock_tick(void);

/* A poll of an empty queue (OS_MESG_NOBLOCK) takes a little time, as a read of the clock does: the game
 * busy-waits on one (audio.c func_80000B80, during a level load) for a message that only a retrace's work
 * sends, and with no time passing it would wait for ever. */
s32 osRecvMesg(OSMesgQueue *mq, OSMesg *msg, s32 flag) {
    while (mq->validCount == 0) {
        if (flag == OS_MESG_NOBLOCK) {
            clock_tick();
            return -1;
        }
        block_on(&mq->mtqueue);
    }
    if (msg != NULL) *msg = mq->msg[mq->first];
    mq->first = (mq->first + 1) % mq->msgCount;
    mq->validCount--;
    wake_one(&mq->fullqueue);
    return 0;
}

/* ---- events ------------------------------------------------------------ */

static struct {
    OSMesgQueue *mq;
    OSMesg msg;
} g_events[OS_NUM_EVENTS];

void osSetEventMesg(OSEvent e, OSMesgQueue *mq, OSMesg msg) {
    if (e < OS_NUM_EVENTS) {
        g_events[e].mq = mq;
        g_events[e].msg = msg;
    }
}

void plat_post_event(int e) {
    if (e >= 0 && e < OS_NUM_EVENTS && g_events[e].mq != NULL) {
        if (osSendMesg(g_events[e].mq, g_events[e].msg, OS_MESG_NOBLOCK) < 0 && host_verbose)
            host_log("event %d: queue full, dropped\n", e);
    }
}

/* interrupt masks and the status register: nothing is asynchronous here, so
 * they only need to round-trip their values */
static OSIntMask g_intmask = OS_IM_ALL;
OSIntMask osSetIntMask(OSIntMask im) {
    OSIntMask old = g_intmask;
    g_intmask = im;
    return old;
}
OSIntMask osGetIntMask(void) {
    return g_intmask;
}
u32 __osDisableInt(void) {
    return 1;
}
void __osRestoreInt(u32 im) {
    (void) im;
}
/* COP0 Status as a thread sees it: CU1, all interrupts unmasked, IE */
u32 __osGetSR(void) {
    return 0x2000FF01;
}
void __osSetSR(u32 v) {
    (void) v;
}
u32 __osGetCause(void) {
    return 0;
}
u32 __osGetFpcCsr(void) {
    return 0x01000800;
}
u32 __osSetFpcCsr(u32 v) {
    (void) v;
    return 0x01000800;
}

/* ---- virtual-time events ------------------------------------------------ */

#define MAX_PEV 64
typedef struct {
    u64 when;
    u64 seq;
    int kind;
    void *p;
} PEvent;
static PEvent g_pev[MAX_PEV];
static int g_npev;
static u64 g_seq;

void plat_event_add(u64 when, int kind, void *p) {
    if (g_npev == MAX_PEV) host_fatal("event queue full");
    g_pev[g_npev].when = when;
    g_pev[g_npev].seq = g_seq++;
    g_pev[g_npev].kind = kind;
    g_pev[g_npev].p = p;
    g_npev++;
}

void plat_event_remove(int kind, void *p) {
    int i;
    for (i = 0; i < g_npev; i++) {
        if (g_pev[i].kind == kind && g_pev[i].p == p) {
            g_pev[i] = g_pev[--g_npev];
            i--;
        }
    }
}

static int next_event(void) {
    int i, best = -1;
    for (i = 0; i < g_npev; i++) {
        if (best < 0 || g_pev[i].when < g_pev[best].when ||
            (g_pev[i].when == g_pev[best].when &&
             ((g_pev[i].kind == PEV_VI) > (g_pev[best].kind == PEV_VI) ||
              ((g_pev[i].kind == PEV_VI) == (g_pev[best].kind == PEV_VI) && g_pev[i].seq < g_pev[best].seq))))
            best = i;
    }
    return best;
}

static void deliver(PEvent ev) {
    switch (ev.kind) {
        case PEV_VI:
            plat_vi_count++;
            host_milestone("retrace");
            port_lockstep_retrace((unsigned) plat_vi_count); /* x64147: the lockstep check's RAM traces */
            plat_event_add(ev.when + PLAT_VI_PERIOD, PEV_VI, NULL);
            if (plat_vi_count % 60 == 0)
                host_log("trace: vi %u: %u switches, %u gfx, %u audio, %u other tasks, %u PI DMAs (%u KB), %u SI\n",
                         (unsigned) plat_vi_count, (unsigned) plat_stats.thread_switches, (unsigned) plat_stats.gfx_tasks,
                         (unsigned) plat_stats.aud_tasks, (unsigned) plat_stats.other_tasks,
                         (unsigned) plat_stats.pi_dmas, (unsigned) (plat_stats.pi_bytes >> 10),
                         (unsigned) plat_stats.si_dmas);
            plat_vi_retrace();
            if (host_opts.max_vis && plat_vi_count >= host_opts.max_vis) {
                host_log("stopping: %u retraces reached\n", (unsigned) plat_vi_count);
                host_exit(0);
            }
            break;
        case PEV_TIMER:
            plat_timer_fire();
            break;
        case PEV_SP_DONE:
            plat_post_event(OS_EVENT_SP);
            break;
        case PEV_DP_DONE:
            plat_post_event(OS_EVENT_DP);
            break;
    }
}

int plat_advance(void) {
    int i = next_event();
    PEvent ev;
    if (i < 0) return 0;
    ev = g_pev[i];
    g_pev[i] = g_pev[--g_npev];
    if (ev.when > plat_now) plat_now = ev.when;
    deliver(ev);
    return 1;
}

/* time passes on the running thread until T: interrupts (and the threads
 * they ready) take their turn, as during a busy-wait */
void plat_spin_until(u64 t) {
    for (;;) {
        int i = next_event();
        if (i < 0 || g_pev[i].when > t) break;
        plat_advance();
    }
    if (plat_now < t) plat_now = t;
}

/* ---- the clock ---------------------------------------------------------- */

static u64 g_time_base; /* osSetTime: osGetTime() = plat_now - g_time_base */

static void clock_tick(void) {
    if (g_running != NULL) plat_spin_until(plat_now + host_opts.count_per_call);
    else plat_now += host_opts.count_per_call;
}

u32 osGetCount(void) {
    clock_tick();
    return (u32) plat_now;
}

OSTime osGetTime(void) {
    clock_tick();
    return plat_now - g_time_base;
}

void osSetTime(OSTime t) {
    g_time_base = plat_now - t;
}

/* ---- timers -------------------------------------------------------------- *
 * libultra's timer list: one Compare interrupt, each timer's countdown
 * relative to the one before it (Blast Corps' os_thread.c, which follows the
 * SDK's settimer.c / timerintr.c / stoptimer.c behaviour). */
#define MAX_TIMERS 16
static struct {
    OSTimer *t;
    u64 value;
} g_tlist[MAX_TIMERS];
static int g_ntimers;
static u64 g_timer_counter;

static void timer_set_intr(u64 tim) {
    g_timer_counter = plat_now;
    plat_event_remove(PEV_TIMER, NULL);
    plat_event_add(plat_now + tim, PEV_TIMER, NULL);
}

static int timer_insert(OSTimer *t, u64 value) {
    int i = 0, k;
    u64 tim = value;
    if (g_ntimers == MAX_TIMERS) host_fatal("osSetTimer: too many timers");
    while (i < g_ntimers && tim > g_tlist[i].value) tim -= g_tlist[i++].value;
    if (i < g_ntimers) g_tlist[i].value -= tim;
    for (k = g_ntimers; k > i; k--) g_tlist[k] = g_tlist[k - 1];
    g_tlist[i].t = t;
    g_tlist[i].value = tim;
    g_ntimers++;
    return i;
}

static int timer_find(OSTimer *t) {
    int i;
    for (i = 0; i < g_ntimers; i++)
        if (g_tlist[i].t == t) return i;
    return -1;
}

static void timer_unlink(int i) {
    for (; i + 1 < g_ntimers; i++) g_tlist[i] = g_tlist[i + 1];
    g_ntimers--;
}

int osStopTimer(OSTimer *t) {
    int i = timer_find(t);
    if (i < 0) return -1;
    if (i + 1 < g_ntimers) g_tlist[i + 1].value += g_tlist[i].value;
    timer_unlink(i);
    t->next = t->prev = NULL;
    if (g_ntimers == 0) plat_event_remove(PEV_TIMER, NULL);
    return 0;
}

int osSetTimer(OSTimer *t, OSTime countdown, OSTime interval, OSMesgQueue *mq, OSMesg msg) {
    int at;
    if (timer_find(t) >= 0) osStopTimer(t);
    t->next = t->prev = NULL;
    t->interval = interval;
    t->value = countdown != 0 ? countdown : interval;
    t->mq = mq;
    t->msg = msg;
    at = timer_insert(t, t->value);
    if (at == 0) timer_set_intr(g_tlist[0].value);
    return 0;
}

void plat_timer_fire(void) {
    OSTimer *sent[MAX_TIMERS];
    int nsent = 0, i;
    for (;;) {
        OSTimer *t;
        u64 elapsed;
        if (g_ntimers == 0) {
            g_timer_counter = 0;
            break;
        }
        t = g_tlist[0].t;
        elapsed = plat_now - g_timer_counter;
        g_timer_counter = plat_now;
        if (elapsed < g_tlist[0].value) {
            g_tlist[0].value -= elapsed;
            timer_set_intr(g_tlist[0].value);
            break;
        }
        timer_unlink(0);
        t->value = t->interval;
        sent[nsent++] = t;
        if (t->interval != 0) timer_insert(t, t->interval);
    }
    for (i = 0; i < nsent; i++)
        if (sent[i]->mq != NULL) osSendMesg(sent[i]->mq, sent[i]->msg, OS_MESG_NOBLOCK);
}

/* ---- the host loop ------------------------------------------------------- */

void mainproc(void);

/* host.c: a moment when no game thread runs (every one is switched out, in dispatch_from_thread), where a saved
 * state can be taken (--state-save) */
void host_state_point(void);

static void host_loop(void) {
    for (;;) {
        OSThread *next = pop(&g_runq);
        if (next != NULL) {
            HostThread *h = host_of(next);
            note_switch(NULL, next);
            g_running = next;
            next->state = OS_STATE_RUNNING;
            host_fiber_switch(h->fiber);
            continue;
        }
        host_state_point();
        if (!plat_advance()) host_fatal("deadlock: no thread ready and no event pending");
    }
}

void plat_boot(void) {
    g_main_fiber = host_fiber_init();
    plat_event_add(PLAT_VI_PERIOD, PEV_VI, NULL);
    host_milestone("mainproc");
    mainproc();
    host_milestone("mainproc returned; scheduling threads");
    host_loop();
}

/* --state-load: everything here and in the game came back from the state (host.c state_load), taken at
 * host_state_point; the host loop goes on from there */
void plat_resume(void) {
    g_main_fiber = host_fiber_init();
    host_milestone("resumed from a saved state");
    host_loop();
}

void plat_report(void) {
    int i;
    host_log("report: vi %u, time %.3f s, %u thread switches, %u gfx tasks, %u audio tasks, %u other tasks, %u PI DMAs "
             "(%u KB), %u SI DMAs, %u module installs\n",
             (unsigned) plat_vi_count, (double) plat_now / PLAT_COUNT_HZ, (unsigned) plat_stats.thread_switches,
             (unsigned) plat_stats.gfx_tasks, (unsigned) plat_stats.aud_tasks, (unsigned) plat_stats.other_tasks,
             (unsigned) plat_stats.pi_dmas, (unsigned) (plat_stats.pi_bytes >> 10), (unsigned) plat_stats.si_dmas,
             (unsigned) plat_stats.module_installs);
    plat_report_cic();
    for (i = 0; i < MAX_THREADS; i++)
        if (g_threads[i].t != NULL)
            host_log("report: thread %s pri %d state %d%s%s\n", plat_thread_name(g_threads[i].t),
                     (int) g_threads[i].t->priority, (int) g_threads[i].t->state,
                     g_threads[i].t == g_running ? " (running)" : "", g_threads[i].t == g_idle ? " (idle)" : "");
}
