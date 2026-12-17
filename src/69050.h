#ifndef _69050_H_
#define _69050_H_

/* What 69050.c and 6F9F0.c share. */

#include "common.h"

/* JFG: a textured two-triangle quad with two vertex frames (ripple_quad_draw) */
typedef struct RippleTexture {
    /* 0x00 */ u8 width;
    /* 0x01 */ u8 height;
    /* 0x02 */ u8 pad2[4];
    /* 0x06 */ s16 flags;
    /* 0x08 */ u8 pad8[0x12 - 0x8];
    /* 0x12 */ u16 numFrames; // JFG: in 1/256 frame units, as texFrame
} RippleTexture;

/* DKR f3ddkr.h: runs a display list of numberOfCommands commands */
#define gDkrDmaDisplayList(pkt, address, numberOfCommands)                                           \
    {                                                                                                \
        Gfx *_g = (Gfx *) (pkt);                                                                     \
        _g->words.w0 = (_SHIFTL(7, 24, 8) | _SHIFTL((numberOfCommands), 16, 8) |                      \
                        _SHIFTL((numberOfCommands * 8), 0, 16));                                     \
        _g->words.w1 = (unsigned int) (address);                                                     \
    }

void rendermode_reset(Gfx **dList);
void mempool_free(void *data);
void *mempool_alloc_safe(s32 size, u32 colourTag);
void func_80055C00(Gfx **dList, RippleTexture *tex, s32 flags, s32 frame);
void fb_size(u32 *width, u32 *height);
void debug_text_add(s16 x, s16 y, char *text); // 69050.c
void effect_slots_init(void);                  // 6F9F0.c

#endif
