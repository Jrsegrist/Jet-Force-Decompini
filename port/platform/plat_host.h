/* Host (Windows) services for the platform layer.  No libultra types here, so
 * this header is shared by host.c (which sees <windows.h>) and the files that
 * see the game's <ultra64.h>.
 *
 * Adapted from the Blast Corps port's src/platform/plat_host.h
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port, MIT, by the same
 * author), cut down to what the headless JFG boot uses. */
#ifndef PLAT_HOST_H
#define PLAT_HOST_H

#if defined(__GNUC__) || defined(__clang__)
#define PORT_PRINTF(f, a) __attribute__((format(printf, f, a)))
#define PORT_NORETURN __attribute__((noreturn))
#define PORT_RETADDR() __builtin_return_address(0)
#else
#define PORT_PRINTF(f, a)
#define PORT_NORETURN __declspec(noreturn)
#define PORT_RETADDR() _ReturnAddress()
#endif

typedef void *HostFiber;

/* Turn the calling (main) thread into a fiber; returns it. */
HostFiber host_fiber_init(void);
/* A new fiber running fn(arg) on its own host stack (the game's N64 stacks
 * are too small for host code and stay unused). */
HostFiber host_fiber_create(void (*fn)(void *), void *arg);
void host_fiber_switch(HostFiber f);
void host_fiber_delete(HostFiber f);

void host_log(const char *fmt, ...) PORT_PRINTF(1, 2);
PORT_NORETURN void host_fatal(const char *fmt, ...) PORT_PRINTF(1, 2);
PORT_NORETURN void host_exit(int code);
extern int host_verbose;
/* zeroed host memory for the platform's own tables */
void *host_calloc(unsigned n);
void host_free(void *p);
/* the last milestone reached (printed by the watchdog and at exit) */
void host_milestone(const char *what);

/* Run options (host.c parses them; the platform reads them). */
typedef struct HostOpts {
    const char *rom_path;
    unsigned char *rom;        /* the ROM image (big-endian .z64 order) */
    unsigned rom_size;
    unsigned max_vis;          /* stop after this many retraces (0 = never) */
    unsigned gfx_after;        /* stop once this many graphics tasks have been sent (0 = never) */
    unsigned gfx_cycles;       /* RSP+RDP time of a graphics task (counts) */
    unsigned aud_cycles;       /* RSP time of an audio task */
    unsigned count_per_call;   /* counts charged per osGetTime/osGetCount (busy-waits move on) */
    unsigned stub_limit;       /* traps that may return before the run stops (0: the first stops it) */
    unsigned trace_switches;   /* log the first N thread switches */
    int audio_off;             /* --no-audio: the audio manager's thread is never started */
} HostOpts;
extern HostOpts host_opts;

/* the first stub hit ends the run (host.c; called from the generated traps) */
void stage_stub_hit(const char *name, void *ret);

/* The windowed build (--window, stage 3a): jfg_live.dll's entry points
 * (port/live/jfg_live.h), loaded by host.c; NULL in a headless run. */
typedef struct HostViRegs {
    unsigned status, origin, width, intr, burst, v_sync, h_sync, leap, h_start, x_scale, v_start, v_burst, y_scale;
} HostViRegs;
typedef struct HostLive {
    void (*gfx_task)(unsigned ucode, unsigned ucode_data, unsigned dl, unsigned dl_size);
    int (*vi)(const HostViRegs *regs, unsigned vi_count); /* 0: the window was closed */
    void (*input)(unsigned short *buttons, signed char *stick_x, signed char *stick_y);
    /* aud144: the AI's buffers (16-bit L,R pairs, host order) at rate Hz; NULL: no sound (audio_hostio.c) */
    void (*audio)(const short *lr, unsigned frames, unsigned rate);
} HostLive;
extern const HostLive *host_live;

/* --input FILE (host.c): controller 1 read by read from a file; scripted() is 0 without it */
int host_input_scripted(void);
void host_input_read(unsigned index, unsigned short *buttons, signed char *x, signed char *y);

/* --play (stage 4): the FlashRAM kept in a save file and a Rumble Pak in controller 1.  Without --play none of
 * these is called and the devices are as in the runner's runs (flash reads as erased, no pak). */
void plat_play_init(unsigned char *flash, int rumble_pak); /* os_hw.c: the 128 KB image (N64 order); pak 0/1/2=auto */
void plat_play_flush(void);                                /* os_hw.c: at the end, the image to the file if changed */
void host_save_write(const unsigned char *image, unsigned size); /* host.c: the save file, through a temporary file */
int host_rumble_available(void);                           /* host.c: the window's game controller can rumble */
void host_rumble(int on);                                  /* host.c: the Rumble Pak's motor, to that controller */

/* x64147: the lockstep check's RAM traces (lockstep.c; stage 5) */
int port_lockstep_option(int argc, char **argv, int *i);   /* host.c's option loop: 1 if it took argv[*i] */
void port_lockstep_retrace(unsigned vi);                   /* os_thread.c: at every retrace */

#endif
