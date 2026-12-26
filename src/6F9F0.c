/*
 * The glitch effect, the wave and framebuffer effects and the effect slots (0x8006EDF0-0x8006FBF0), from the assembly.
 * The boundary with 69050.c is ours, not the original one: the original file also owns the tables before
 * 0x800A6D10, which stay extracted from the ROM because they include the debug font. This file's .data is only
 * func_8006F084's three phases (0x800A6D10-0x800A6D20).
 */
#include "common.h"
#include "modules/gfx.h"
#include "69050.h"

extern s32 D_800A6D00;
extern u8 D_800A6D08;
extern u8 D_800A6D0C;

void glitch_effect_start(s32 arg0) {
    if (arg0) {
        D_800A6D00 = 0x20;
    } else {
        D_800A6D00 = 1;
    }
    D_800A6D08 = 1;
    D_800A6D0C = 1;
}

void glitch_effect_stop(s32 arg0) {
    if (arg0) {
        D_800A6D00 = 0;
    } else {
        D_800A6D00 = 0x20;
    }
    D_800A6D08 = 0;
}

extern s32 D_800A6D00;

s32 glitch_effect_get(void) {
    return D_800A6D00;
}

extern u8 D_80102CE0;
extern u8 D_80102CE1;
extern u8 D_80102CE2;
extern u8 D_80102CE3;
extern u8 D_80102CE4;
extern u8 D_80102CE5;
extern s32 D_800A6D04;
extern s32 gVideoLastFramebuffer; // JFG: the framebuffer to show next
extern Gfx D_800A6BB8[];
s32 rand_range(s32 min, s32 max);
void func_8006F550(Gfx **dList, s32 type, s32 a, s32 b, s32 c, s32 d, s32 e, s32 f, s32 g);

/**
 * JFG: while D_800A6D00 runs (1..32, counting up or down by D_800A6D08), fade the D_80102CE0 colours,
 * redraw the last frame once D_800A6D0C is set, tint the screen and print three random 8-bit binary strings.
 */
void glitch_effect_draw(Gfx **dList) {
    s32 i;
    s32 j;
    s32 value;
    s32 y;
    u32 width;
    u32 height;
    char text[20];
    char *p;

    if (D_800A6D00) {
        fb_size(&width, &height);
        if (D_800A6D00 < 33) {
            D_80102CE0 = ((D_800A6D00 * -255) >> 5) + 255;
            D_80102CE1 = ((D_800A6D00 * -16) >> 5) + 255;
            D_80102CE2 = ((D_800A6D00 * -196) >> 5) + 255;
            D_80102CE3 = 0;
            D_80102CE4 = (D_800A6D00 * 16) >> 5;
            D_80102CE5 = (D_800A6D00 * 4) >> 5;
            if (D_800A6D08) {
                D_800A6D00++;
            } else {
                D_800A6D00--;
            }
        }
        if (D_800A6D0C) {
            D_800A6D04 = 1;
            func_8006F550(dList, gVideoLastFramebuffer, width, height, 0, 0, width, height, 0);
        }
        D_800A6D0C = 1;
        gDPSetPrimColor((*dList)++, 0, 0, 0, 255, 0, D_800A6D00 * 5);
        gSPDisplayList((*dList)++, D_800A6BB8);
        rendermode_reset(dList);
        y = 200;
        i = 3;
        while (i--) {
            value = rand_range(0, 255);
            p = text;
            j = 8;
            while (j--) {
                *p++ = (value & 1) + '0';
                value >>= 1;
            }
            *p = '\0';
            debug_text_add(40, y, text);
            y += 6;
        }
    }
}

extern u8 D_800A6D0C;

void glitch_effect_skip_redraw(void) {
    D_800A6D0C = 0;
}

/* JFG: a level header (only the field used here) */
typedef struct LevelHeader69 {
    /* 0x00 */ u8 pad0[0xF6];
    /* 0xF6 */ u8 unkF6; // JFG: the strength of the wave effect below
} LevelHeader69;
LevelHeader69 *level_header(void);
s32 func_8004966C(s16 angle); /* sine of a 16-bit angle (fixed point) */

/*
 * JFG: fill the rows top..bottom-1 between x1 and x2 with one-pixel rectangles whose colour is a wave made of
 * three sines (phases at 0x800A6D10/14/18, a third of a circle apart at first, advanced by speed each call), when
 * the level has a strength (unkF6). The phases are static here: no store through a pointer can reach them, so IDO
 * keeps them in registers across the display list writes, as the ROM does.
 */
void func_8006F084(Gfx **dList, s32 x1, s32 top, s32 x2, s32 bottom, s32 speed) {
    static s16 phase1 = 0;
    static s16 phase2 = 0x5555;
    static s16 phase3 = (s16) 0xAAAA;
    LevelHeader69 *level;
    s32 y;
    s32 sin1;
    s32 sin2;
    s32 sin3;
    s32 strength;
    s32 highA;
    s32 baseA;
    s32 lowA;
    s32 r;
    s32 g;
    s32 b;
    s32 a;
    s32 p1;
    s32 p2;
    s32 p3;
    UNUSED s16 pad1;
    UNUSED s16 pad2;
    UNUSED s16 pad3;

    level = level_header();
    if (level == NULL || level->unkF6 == 0) {
        return;
    }
    func_80055C00(dList, NULL, 4, 0);
    gDPSetCombineMode((*dList)++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    phase1 += ((speed * 0x2000) >> 4);
    phase2 += ((speed * -0x3C00) >> 4);
    phase3 += ((speed * 0x1800) >> 4);
    p1 = phase1 + top * 0x400;
    p2 = phase2 + top * 0xBA2;
    p3 = phase3 + top * 0x28F;
    highA = (level->unkF6 * 88) >> 7;
    baseA = (level->unkF6 * 80) >> 7;
    lowA = (level->unkF6 * 72) >> 7;
    for (y = top; y < bottom; y++) {
        if (y) {} // fakematch
        // the three calls share a line: IDO schedules by source line
        sin1 = func_8004966C(p2); sin2 = func_8004966C(p1); sin3 = func_8004966C(p3);
        strength = (sin3 * 64 + sin2 * 192 + sin1 * 96) >> 8;
        if (strength < 0) {
            strength = -strength;
            r = 8;
            g = 0x20;
            b = 0xA0;
            a = lowA;
        } else {
            r = 0x80;
            g = 0xC0;
            b = 0xFF;
            a = highA;
        }
        if (strength > 0x10000) {
            strength = 0x10000;
        }
        r = (((r - 0x20) * strength) >> 16) + 0x20;
        g = (((g - 0x78) * strength) >> 16) + 0x78;
        b = (((b - 0xFF) * strength) >> 16) + 0xFF;
        a = (((a - baseA) * strength) >> 16) + baseA;
        gDPSetPrimColor((*dList)++, 0, 0, r, g, b, a);
        gDPFillRectangle((*dList)++, x1, y, x2, y + 1);
        gDPPipeSync((*dList)++);
        p1 += 0x400;
        p2 += 0xBA2;
        p3 += 0x28F;
    }
    rendermode_reset(dList);
}

typedef struct ScreenEffect {
    /* 0x00 */ s32 type;
    /* 0x04 */ s16 unk4;
    /* 0x06 */ s16 unk6;
    /* 0x08 */ s16 unk8;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ s32 unk10;
} ScreenEffect;
extern s32 D_800A6E18;
extern ScreenEffect D_80102CE8[4];

/* JFG: queue a screen effect (up to 4 per frame). */
void screen_effect_queue(s32 type, s32 a, s32 b, s32 c, s32 d, s32 e, s32 f, s32 g) {
    ScreenEffect *fx;

    if (D_800A6E18 < 4) {
        fx = &D_80102CE8[D_800A6E18++];
        fx->type = type;
        fx->unk4 = a;
        fx->unk6 = b;
        fx->unk8 = c;
        fx->unkA = d;
        fx->unkC = e;
        fx->unkE = f;
        fx->unk10 = g;
    }
}

void func_8006F550(Gfx **dList, s32 type, s32 a, s32 b, s32 c, s32 d, s32 e, s32 f, s32 g);

/* JFG: draw the queued screen effects and empty the queue. */
void screen_effects_draw(Gfx **dList) {
    s32 i;
    ScreenEffect *fx = D_80102CE8;

    for (i = 0; i < D_800A6E18; i++, fx++) {
        func_8006F550(dList, fx->type, fx->unk4, fx->unk6, fx->unk8, fx->unkA, fx->unkC, fx->unkE, fx->unk10);
    }
    D_800A6E18 = 0;
}

/* The texture rectangle of the older GBI (as in printf.c). */
#ifndef G_RDPHALF_CONT
#define G_RDPHALF_CONT 0xB2
#endif
#define gSPTextureRectangleOld(pkt, xl, yl, xh, yh, tile, s, t, dsdx, dtdy)                   \
    {                                                                                         \
        Gfx *_g = (Gfx *) (pkt);                                                              \
        _g->words.w0 = (_SHIFTL(G_TEXRECT, 24, 8) | _SHIFTL(xh, 12, 12) | _SHIFTL(yh, 0, 12)); \
        _g->words.w1 = (_SHIFTL(tile, 24, 3) | _SHIFTL(xl, 12, 12) | _SHIFTL(yl, 0, 12));     \
        gImmp1(pkt, G_RDPHALF_2, (_SHIFTL(s, 16, 16) | _SHIFTL(t, 0, 16)));                   \
        gImmp1(pkt, G_RDPHALF_CONT, (_SHIFTL(dsdx, 16, 16) | _SHIFTL(dtdy, 0, 16)));          \
    }
s32 fb_mode(void);
extern Gfx D_800A6D20[]; // JFG: render modes for a plain copy
extern Gfx D_800A6D48[]; // JFG: render modes for a tinted copy
extern Gfx D_800A6D70[]; // JFG: the texture image command and the slice loading commands
extern Gfx D_800A6DA8[]; // JFG: the same for display modes 2 and 3

/*
 * JFG: draw a framebuffer image (width pixels per row) as 4-row texture rectangles from (x1, y1) to (x2, y2),
 * tinted by the glitch colours when D_800A6D04 is set, else by colour.
 */
void func_8006F550(Gfx **dList, s32 image, s32 width, s32 height, s32 x1, s32 y1, s32 x2, s32 y2, s32 colour) {
    Gfx *table;
    s32 img;
    s32 s;
    s32 prevY;

    switch (fb_mode()) {
        default:
            table = D_800A6D70;
            break;
        case 3:
            table = D_800A6DA8;
            break;
        case 2:
            table = D_800A6DA8;
            break;
    }
    if (D_800A6D04) {
        D_800A6D04 = 0;
        gSPDisplayList((*dList)++, D_800A6D48);
        gDPSetPrimColor((*dList)++, 0, 0, D_80102CE0, D_80102CE1, D_80102CE2, 255);
        gDPSetEnvColor((*dList)++, D_80102CE3, D_80102CE4, D_80102CE5, 255);
    } else {
        gSPDisplayList((*dList)++, D_800A6D20);
        gDPSetColor((*dList)++, G_SETPRIMCOLOR, colour);
    }
    img = image + width * y1 * 2;
    s = x1 << 5;
    x1 <<= 2;
    y1 <<= 2;
    x2 <<= 2;
    y2 <<= 2;
    while (y1 < y2) {
        (*dList)->words.w0 = table->words.w0;
        (*dList)->words.w1 = img;
        (*dList)++;
        gDkrDmaDisplayList((*dList)++, (u8 *) (table + 1) + 0x80000000, 6);
        img += (width << 2) * 2; // 4 rows of 16-bit pixels (two steps: folded, IDO shifts width once)
        prevY = y1;
        y1 += 16;
        if (y2 < y1) {
            y1 = y2;
        }
        gSPTextureRectangleOld((*dList)++, x1, prevY, x2, y1, 0, s, 0, 0x400, 0x400);
    }
    rendermode_reset(dList);
    gDPSetPrimColor((*dList)++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor((*dList)++, 255, 255, 255, 255);
}

typedef void (*ScreenEffectFunc)(s32 slot, s32 arg, s32 arg2);
extern s32 D_80102D40[4];
extern s32 D_80102D54;
extern void * N64P D_80102D60[4];
extern void * N64P D_80102D78[4];
extern u8 D_80102D9C[4];
extern ScreenEffectFunc D_800A6E1C[4];
void func_80054530();
s32 runlink_load_target_module(void *addr); /* returns a value (51AD0.c): that keeps IDO off v0 after the call */

/* JFG: clear the four effect slots; a slot is flagged when its handler is the unloaded-module trap. */
void effect_slots_init(void) {
    s32 i;

    D_80102D54 = 0;
    i = 4;
    while (i--) {
        D_80102D60[i] = NULL;
        D_80102D78[i] = NULL;
        D_80102D9C[i] = (D_800A6E1C[i] == (ScreenEffectFunc) func_80054530);
    }
}

/* JFG: call the handlers of the effect slots flagged in D_80102D54, then clear the flags. */
void effect_slots_update(void) {
    s32 i = 4;

    while (i--) {
        if ((1 << i) & D_80102D54) {
            runlink_load_target_module(D_800A6E1C + i);
            if (D_800A6E1C[i] != NULL) {
                D_800A6E1C[i](i, D_80102D40[i], 0);
            }
        }
    }
    D_80102D54 = 0;
}

/* JFG: start effect slot (1-4) with a width x height byte pair: two cleared buffers of that size, then its handler. */
void effect_slot_start(s32 slot, u8 *dims) {
    u8 *buf1;
    u8 *buf2;
    s32 count;

    slot--;
    D_80102D54 |= 1 << slot;
    D_80102D40[slot] = (s32) dims;
    if (D_80102D60[slot] == NULL) {
        D_80102D60[slot] = buf1 = mempool_alloc_safe(dims[1] * dims[0], 0xFFFF);
        D_80102D78[slot] = buf2 = mempool_alloc_safe(dims[1] * dims[0], 0xFFFF);
        if (D_80102D60[slot] == NULL || D_80102D78[slot] == NULL) {
            D_80102D60[slot] = NULL;
            D_80102D78[slot] = NULL;
            return;
        }
        count = dims[1] * dims[0];
        while (count--) {
            *buf1++ = 0;
            *buf2++ = 0;
        }
        runlink_load_target_module(D_800A6E1C + slot);
        if (D_800A6E1C[slot] != NULL) {
            D_800A6E1C[slot](slot, D_80102D40[slot], 1);
        }
    }
}

/* JFG: free the four effect slots' buffers; flagged slots get the unloaded-module trap back. */
void effect_slots_free(void) {
    s32 i = 4;

    while (i--) {
        if (D_80102D60[i] != NULL) {
            mempool_free(D_80102D60[i]);
            mempool_free(D_80102D78[i]);
            D_80102D60[i] = NULL;
            D_80102D78[i] = NULL;
        }
        if (D_80102D9C[i]) {
            D_800A6E1C[i] = (ScreenEffectFunc) func_80054530;
        }
    }
    D_80102D54 = 0;
}
