/*
 * Runlink module 94: a trigger that runs one action once its game flag is set.
 * Family: switches and targets (docs/runlink.md, "Module families").
 */
#include "module.h"

typedef struct M094Setup {
    LevelObjectEntryCommon common;
    /* 0x0A */ u8 flag;
    /* 0x0B */ u8 arg;
    /* 0x0C */ u8 action;
    /* 0x0D */ s8 level;
} M094Setup;

/* The action's argument: stored as a halfword (0 to 0xFF), and passed to most actions as that halfword's low byte
   (bits 7-0). Port: that byte is the second on the N64 but the first on a little-endian host, so a host build
   (PORT_HOST) declares the two bytes in reverse, which puts each at the same bits of the halfword; under IDO it is the
   original layout (the ROM is unchanged). */
#ifdef PORT_HOST
typedef union M094Arg {
    s16 h;
    struct {
        u8 lo; /* bits 7-0 */
        u8 hi; /* bits 15-8 */
    } b;
} M094Arg;
#else
typedef union M094Arg {
    s16 h;
    struct {
        u8 hi; /* bits 15-8 */
        u8 lo; /* bits 7-0 */
    } b;
} M094Arg;
#endif

typedef struct M094Trigger {
    /* 0x0 */ s16 flag; /* -1 once done */
    /* 0x2 */ s16 level;
    /* 0x4 */ M094Arg arg;
    /* 0x6 */ u16 action;
} M094Trigger;

extern s16 func_800468B0(void);

/* Init: copies the flag, level, argument and action from the level entry */
void func_m094_00000(Object *obj, M094Setup *setup) {
    M094Trigger *t = OBJ_STATE(obj, M094Trigger);

    t->flag = setup->flag;
    t->level = setup->level;
    t->arg.h = setup->arg;
    t->action = setup->action;
}

/* Control (every frame): in its level, once the flag is set, runs its action (one of six) and stops */
void func_m094_00030(Object *obj, s32 updateRate) {
    M094Trigger *t;

    if (OBJ_STATE(obj, M094Trigger)->flag >= 0) {
        t = OBJ_STATE(obj, M094Trigger);
        if (func_800468B0() == t->level && game_flag_get(t->flag) != 0) {
            switch (t->action) {
                case 0:
                    sequence_hold();
                    break;
                case 1:
                    sequence_resume();
                    break;
                case 2:
                    anim_path_enable_run(t->arg.b.lo);
                    break;
                case 3:
                    anim_path_disable_run(t->arg.b.lo);
                    break;
                case 4:
                    func_80076928(t->arg.b.lo);
                    break;
                case 5:
                    sequence_start(t->arg.h);
                    break;
            }
            t->flag = -1;
        }
    }
}
