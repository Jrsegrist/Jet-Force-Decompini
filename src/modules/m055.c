/*
 * Runlink module 55: plays texture "movies". A movie (from a table of
 * definitions) streams its frames from ROM into four frame buffers; a player
 * slot advances its time (looping, ping-pong or one shot) and loads the frames
 * it needs, and the render function blends the current frame with the next one
 * as screen rectangles, in strips that fit the texture memory.
 * Family: none: engine and set-up code (counted with the other object behaviours in docs/runlink.md).
 */
#include "module.h"

/* One movie in the definition table */
typedef struct M055MovieDef {
    /* 0x0 */ s16 width;
    /* 0x2 */ s16 height;
    /* 0x4 */ s16 frameCount;
    /* 0x6 */ u8 format;
    /* 0x7 */ u8 fps;
    /* 0x8 */ s32 romOffset;
    /* 0xC */ s32 frameSize;
} M055MovieDef;

/* A movie player slot */
typedef struct M055Player {
    /* 0x00 */ s8 movie; /* -1: free */
    /* 0x01 */ u8 depthCode;
    /* 0x02 */ u8 flags; /* 1: backwards, 2: ping-pong, 4: loop, 0x80: just started */
    /* 0x03 */ u8 brightness;
    /* 0x04 */ s32 time; /* frame << 8 */
    /* 0x08 */ s16 x;
    /* 0x0A */ s16 y;
    /* 0x0C */ u8 padC[2];
    /* 0x0E */ s8 curBuffer;
    /* 0x0F */ s8 nextBuffer;
    /* 0x10 */ s8 bufferFrame[4];
    /* 0x14 */ u8 * N64P buffers[4];
} M055Player;

extern M055MovieDef * N64P D_80104E50; /* the movie definitions */
extern M055Player D_80104E58[3];
extern void *func_8004A57C(s32 size, u32 colour);                     /* DKR mempool_alloc_safe */
extern void func_8004AA80(void *data);                                /* DKR mempool_free */
extern s32 func_8004D530(u32 asset, void *dst, s32 offset, s32 size); /* DKR asset_load */
extern void func_80054F90(void);
extern void func_80055B80(Gfx **gfx); /* resets the render settings */

void func_m055_0022C(M055Player *player);

static u32 sDrawModeFull[10] = {
    0xE7000000, 0x00000000, 0xB6000000, 0x00010001, 0xFC22AA03,
    0x1F0C93FF, 0xEF100C0F, 0x03024000, 0xB8000000, 0x00000000,
};
static u32 sDrawModeScaled[10] = {
    0xE7000000, 0x00000000, 0xB6000000, 0x00010001, 0xFC22AA03,
    0x1F0C93FF, 0xEF102C0F, 0x00112048, 0xB8000000, 0x00000000,
};

M055Player *func_m055_00000(s32 movie, s32 x, s32 y, s32 brightness, s32 flags) {
    M055Player *player;
    M055MovieDef *def;
    s32 slot;
    s32 i;
    s32 bits;
    s32 size;
    s32 offset;

    player = D_80104E58;
    slot = 2;
    while (player->movie >= 0 && slot--) {
        player++;
    }
    if (slot < 0) {
        return NULL;
    }
    def = &D_80104E50[movie];
    switch (def->format) {
        case 0:
            bits = 32;
            player->depthCode = 0;
            break;
        case 1:
            bits = 4;
            player->depthCode = 3;
            break;
        case 2:
            bits = 8;
            player->depthCode = 2;
            break;
        case 3:
            bits = 16;
            player->depthCode = 1;
            break;
        default:
            bits = 0;
            player->depthCode = 0;
            break;
    }
    size = def->width * bits * def->height >> 3;
    if (size != 0) {
        player->movie = movie;
        player->flags = flags | 0x80;
        player->brightness = brightness;
        player->time = 0;
        player->x = x;
        player->y = y;
        player->curBuffer = -1;
        player->nextBuffer = -1;
        for (i = 0; i < 4; i++) {
            player->bufferFrame[i] = -1;
            player->buffers[i] = func_8004A57C(size, -1);
        }
        if (player->buffers[0] == NULL || player->buffers[1] == NULL || player->buffers[2] == NULL ||
            player->buffers[3] == NULL) {
            func_m055_0022C(player);
            player = NULL;
        } else {
            offset = def->romOffset;
            player->bufferFrame[0] = 0;
            func_8004D530(0x46, player->buffers[0], offset, def->frameSize);
            offset = def->romOffset + def->frameSize;
            player->bufferFrame[1] = 1;
            func_8004D530(0x46, player->buffers[1], offset, def->frameSize);
            func_80054F90();
        }
    }
    return player;
}

void func_m055_0022C(M055Player *player) {
    s32 i;

    if (player != NULL && player->movie != -1) {
        player->movie = -1;
        for (i = 0; i < 4; i++) {
            if (player->buffers[i] != NULL) {
                func_8004AA80(player->buffers[i]);
                player->buffers[i] = NULL;
            }
        }
    }
}

void func_m055_002A0(M055Player *player, s32 updateRate) {
    s32 last;
    s32 step;
    s32 offset;
    s32 next;
    s32 curBuffer;
    s32 nextBuffer;
    s32 cur;
    s32 i;
    M055MovieDef *def;

    if (player != NULL && player->movie != -1) {
        def = &D_80104E50[player->movie];
        if (player->flags & 4) {
            last = (def->frameCount << 8) - 1;
        } else {
            last = (def->frameCount - 1) << 8;
        }
        if (player->flags & 0x80) {
            player->flags &= ~0x80;
        } else {
            step = ((def->fps << 8) / 60) * updateRate;
            do {
                if (player->flags & 1) {
                    player->time -= step;
                    if (player->time < 0) {
                        if (player->flags & 4) {
                            if (player->flags & 2) {
                                player->time = -player->time;
                                player->flags &= ~1;
                            } else {
                                player->time += last;
                            }
                        } else {
                            player->time = 0;
                        }
                    }
                } else {
                    player->time += step;
                    if (last < player->time) {
                        if (player->flags & 2) {
                            player->time = (last - player->time) + last;
                            player->flags |= 1;
                        } else if (player->flags & 4) {
                            player->time -= last;
                        } else {
                            player->time = last;
                        }
                    }
                }
            } while (player->time < 0 || last < player->time);
        }
        curBuffer = -1;
        cur = player->time >> 8;
        next = cur + 1;
        nextBuffer = -1;
        if (next >= def->frameCount) {
            next = 0;
        }
        i = 4;
        while (i--) {
            if (cur == player->bufferFrame[i]) {
                curBuffer = i;
            }
            if (next == player->bufferFrame[i]) {
                nextBuffer = i;
            }
        }
        if (curBuffer < 0) {
            i = 4;
            while (i--) {
                if (i != nextBuffer && i != player->curBuffer && i != player->nextBuffer) {
                    offset = def->romOffset + cur * def->frameSize;
                    player->bufferFrame[i] = cur;
                    curBuffer = i;
                    func_8004D530(0x46, player->buffers[i], offset, def->frameSize);
                    break;
                }
            }
        }
        if (nextBuffer < 0) {
            i = 4;
            while (i--) {
                if (i != curBuffer && i != player->curBuffer && i != player->nextBuffer) {
                    offset = def->romOffset + next * def->frameSize;
                    player->bufferFrame[i] = next;
                    nextBuffer = i;
                    func_8004D530(0x46, player->buffers[i], offset, def->frameSize);
                    break;
                }
            }
        }
        player->curBuffer = curBuffer;
        player->nextBuffer = nextBuffer;
    }
}

/* Draw the player's current frame with its next one blended in by the time's low byte, at `scale`, in strips of as
   many rows as half of the texture memory (0x800 bytes) holds. The two immediate commands after the rectangle are
   written through g: gImmp1's own pointer would cost a frame word each. (The compiler moved the division for
   `rows` behind the test of height; a movie has a width.) */
void func_m055_005B4(M055Player *player, Gfx **dl, f32 scale) {
    s32 width;
    s32 height;
    s32 blend;
    s32 x;
    s32 xh;
    s32 y;
    s32 prevY;
    M055MovieDef *def;
    u8 *texA;
    u8 *texB;
    u32 lineBytes;
    s32 rows;
    s32 n;
    s32 step;
    Gfx *g;
    UNUSED s32 pad;

    if (player != NULL && player->movie != -1) {
        def = (M055MovieDef *) ((u8 *) D_80104E50 + player->movie * sizeof(M055MovieDef));
        texA = player->buffers[player->curBuffer];
        width = def->width;
        height = def->height;
        texB = player->buffers[player->nextBuffer];
        blend = player->time & 0xFF;
        if (scale == 1.0f) {
            gSPDisplayList((*dl)++, sDrawModeFull);
        } else {
            gSPDisplayList((*dl)++, sDrawModeScaled);
        }
        gDPSetPrimColor((*dl)++, 0, 0, player->brightness, player->brightness, player->brightness, 255);
        gDPSetEnvColor((*dl)++, blend, blend, blend, blend);
        lineBytes = width * 2;
        rows = (0x800 / (s32) lineBytes) & ~1;
        x = player->x << 2;
        prevY = player->y << 16;
        y = prevY;
        xh = (s32) (width * scale * 4.0f) + x;
        step = 1024.0f / scale;
        scale *= 65536.0f;
        while (height != 0) {
            if (rows < height) {
                n = rows;
                height -= rows;
            } else {
                n = height;
                height = 0;
            }
            y += (s32) (n * scale);
            gDPLoadMultiBlockS((*dl)++, texB, 0x100, 1, G_IM_FMT_RGBA, G_IM_SIZ_16b, width, n, 0,
                                  G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
            gDPLoadTextureBlockS((*dl)++, texA, G_IM_FMT_RGBA, G_IM_SIZ_16b, width, n, 0,
                                  G_TX_CLAMP, G_TX_CLAMP, 0, 0, 0, 0);
            /* a texture rectangle (F3D: G_RDPHALF_2 then G_RDPHALF_CONT) */
            g = (*dl)++;
            g->words.w0 = _SHIFTL(G_TEXRECT, 24, 8) | _SHIFTL(xh, 12, 12) | _SHIFTL(y >> 14, 0, 12);
            g->words.w1 = _SHIFTL(0, 24, 3) | _SHIFTL(x, 12, 12) | _SHIFTL(prevY >> 14, 0, 12);
            g = (*dl)++;
            g->words.w1 = 0;
            g->words.w0 = _SHIFTL(0xB3, 24, 8);
            g = (*dl)++;
            g->words.w0 = _SHIFTL(0xB2, 24, 8);
            g->words.w1 = _SHIFTL(step, 16, 16) | _SHIFTL(step, 0, 16);
            prevY = y;
            texA += n * lineBytes;
            texB += n * lineBytes;
        }
        func_80055B80(dl);
        gDPSetPrimColor((*dl)++, 0, 0, 255, 255, 255, 255);
        gDPSetEnvColor((*dl)++, 255, 255, 255, 255);
    }
}
