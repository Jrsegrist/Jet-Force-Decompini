/* The windowed build's renderer and window (jfg_live.dll, port/live/): the C
 * interface between the game's exe (the i686 clang/mingw build of
 * port/tools/stage2.py, which loads the DLL at run time when started with
 * --window) and the DLL (MSVC Win32: SDL2, RT64).  Plain C types and the cdecl
 * convention only, so the two compilers agree; no C runtime objects cross it.
 *
 * Modelled on the Blast Corps port's HostLive hooks (plat_host.h) and its
 * src/live/live_rt64.cpp (github.com/Jrsegrist/Blast-Decorps, blastcorps/port;
 * MIT, by the same author). */
#ifndef JFG_LIVE_H
#define JFG_LIVE_H

#ifdef __cplusplus
extern "C" {
#endif

#define JFG_LIVE_VERSION 1

/* the VI registers of the picture on screen (the values libultra would write) */
typedef struct JfgViRegs {
    unsigned status, origin, width, intr, burst, v_sync, h_sync, leap, h_start, x_scale, v_start, v_burst, y_scale;
} JfgViRegs;

typedef struct JfgLiveConfig {
    unsigned version;           /* JFG_LIVE_VERSION */
    unsigned char *rdram;       /* N64 RDRAM as the process maps it (0x80000000), 8 MB */
    unsigned rdram_size;
    int vulkan;                 /* 0: Direct3D 12, 1: Vulkan */
    int pace;                   /* 1: 60 retraces per second of real time; 0: as fast as possible */
    unsigned scale;             /* window size: 320x240 times this */
    const char *dump_dir;       /* where --dump-frames writes its PNGs (NULL: no dumps) */
    const unsigned *dump_at;    /* retrace numbers to save (ascending), dump_count of them */
    unsigned dump_count;
    unsigned dump_every;        /* and every N retraces (0: never) */
    void (*log)(const char *line); /* the exe's log (stdout) */
} JfgLiveConfig;

typedef int (*JfgLiveStartFn)(const JfgLiveConfig *config);
/* a graphics task: the microcode's text and data and the display list (physical addresses) */
typedef void (*JfgLiveGfxTaskFn)(unsigned ucode, unsigned ucode_data, unsigned dl, unsigned dl_size);
/* every retrace: the VI's registers (the picture on screen); returns 0 when the window was closed */
typedef int (*JfgLiveViFn)(const JfgViRegs *regs, unsigned vi_count);
/* controller 1 (N64 button bits, stick -80..80) */
typedef void (*JfgLiveInputFn)(unsigned short *buttons, signed char *stick_x, signed char *stick_y);
typedef void (*JfgLiveEndFn)(void);
/* saved states: the renderer's two frame counts (NULL: not wanted); jfg_live_counters, optional */
typedef void (*JfgLiveCountersFn)(unsigned *get, const unsigned *set);
/* --play (stage 4), both optional: jfg_live_can_rumble, whether the game controller that plays can rumble; and
 * jfg_live_rumble, the Rumble Pak's motor (1 running, 0 stopped) for it to feel.  The exe also passes the settings
 * file to the DLL as the environment variable JFG_PLAY=FILE (its [keyboard] and [controller] bindings; stage 6: its
 * [video] settings and the settings overlay, live_play.h).  Without --play the exe clears JFG_PLAY. */
typedef int (*JfgLiveCanRumbleFn)(void);
typedef void (*JfgLiveRumbleFn)(int on);
/* sound: one AI buffer, frames 16-bit L,R pairs (host order) at rate Hz; jfg_live_audio, optional
   (port/live/live_audio.cpp; the exe gives it only in a paced, shown window that saves no pictures) */
typedef void (*JfgLiveAudioFn)(const short *lr, unsigned frames, unsigned rate);
/* stage 6, optional: jfg_live_quit, the run is to stop (--play's console handler: the console window was closed, or
 * Ctrl+C): the next jfg_live_vi returns 0, as after Esc, also while the settings overlay is open.  Any thread. */
typedef void (*JfgLiveQuitFn)(void);

#ifdef __cplusplus
}
#endif

#endif
