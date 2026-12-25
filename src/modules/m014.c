/*
 * Runlink module 14: part of the HUD (still mostly assembly).
 * Family: menus and screens (docs/runlink.md, "Module families").
 */
#include "module.h"
#include "gfx.h"

extern void menu_assetgroup_free(void *images); /* frees a list of loaded images */
extern void func_m006_00EFC();
extern void *D_800FF3F8[]; /* the loaded menu images */
extern void menu_item_free(s32 image);

extern void menu_assetgroup_load(void *images); /* loads a list of images */
extern void menu_assetgroup_reset(void *images);
extern s32 func_m013_00000(void);
extern void func_8004DDAC(s32 arg0, s32 arg1, s32 arg2);
extern void func_m006_00C74(void);
extern void func_m006_01134(void);
extern u8 D_800FF310;
static void func_m014_010D8(void);

/* The module's .data (still assembly) */
extern u8 rl_m014_04440[]; /* images */
extern u8 rl_m014_04460[];

/* The module's .bss (still assembly) */
extern s32 rl_m014_04890;
extern s32 rl_m014_0489C;
extern s16 rl_m014_04894;
extern s16 rl_m014_04896;
extern s16 rl_m014_04898;

void func_m014_00000(void) {
    func_m013_00000();
    func_8004DDAC(0, 0, 0);
    menu_assetgroup_load(rl_m014_04440);
    menu_assetgroup_reset(rl_m014_04460);
    func_m014_010D8();
    func_m006_00C74();
    func_m006_01134();
    rl_m014_04894 = 0;
    rl_m014_04896 = 0;
    rl_m014_04898 = 0;
}

/* The part of the player's state that 00074 reads */
typedef struct M014Player {
    /* 0x000 */ s8 unk0; /* (with unk1: picks the weapons, char_record_lookup) */
    /* 0x001 */ s8 unk1;
    /* 0x002 */ u8 pad2[0xFC - 0x2];
    /* 0x0FC */ s32 unkFC;
    /* 0x100 */ u8 pad100[0x10D - 0x100];
    /* 0x10D */ u8 unk10D;
    /* 0x10E */ u8 pad10E[0x1CA - 0x10E];
    /* 0x1CA */ s16 yaw;
    /* 0x1CC */ u8 pad1CC[0x1F9 - 0x1CC];
    /* 0x1F9 */ u8 unk1F9;
    /* 0x1FA */ u8 pad1FA[0x50C - 0x1FA];
    /* 0x50C */ Object * N64P unk50C;
    /* 0x510 */ u8 pad510[0x53E - 0x510];
    /* 0x53E */ s16 unk53E; /* the ammo of weapons 3, 4 and 6 */
    /* 0x540 */ u16 unk540;
    /* 0x542 */ u8 unk542; /* the level of weapon 0 */
    /* 0x543 */ u8 pad543[0x568 - 0x543];
    /* 0x568 */ u8 unk568;
    /* 0x569 */ u8 pad569[0x58C - 0x569];
    /* 0x58C */ s16 unk58C; /* (out of 3600) */
    /* 0x58E */ u8 pad58E[0x592 - 0x58E];
    /* 0x592 */ s16 unk592; /* a timer */
} M014Player;

extern Gfx *D_800FF398;
extern void func_80055B80(Gfx **dl);
extern void func_80055C00(Gfx **dl, void *tex, s32 flags, s32 arg3); /* sets a texture */
extern s32 rl_m014_04528;     /* .data (still assembly): the arrow's blink timer */
extern u8 rl_m014_044D8[];    /* its triangle */
extern u8 rl_m014_044E8[];    /* its vertices, pointing left */
extern u8 rl_m014_04508[];    /* and right */

/* Blinks an arrow to the left or right when `angle` is more than 0xA00 off the player's yaw (called from
   00B30) (module m014, 0x00074). */
#ifdef PORT_HOST
/* Port: the player's flag word at 0x540 as host bit-fields: the aim lock is the low four bits of byte
   0x541 (2BAA0.c's host RacerFlags). */
typedef struct M014AimLock {
    u32 pad : 8;
    u32 aimLock : 4;
    u32 rest : 20;
} M014AimLock;

/* Port: twin of the function below. The ROM tests the aim lock as the low four bits of the halfword at 0x540
   (bits 19-16 of the big-endian word, where IDO puts the bit-field); on the little-endian host those bits are
   other flags, so the host build reads the bit-field. */
static void hud_turn_arrow_blink(s16 *angle, M014Player *p, s32 updateRate) {
    rl_m014_04528 += updateRate;
    if (((M014AimLock *) &p->unk540)->aimLock && (rl_m014_04528 & 0x10)) {
        s16 d = *angle - p->yaw;

        if (d < -0xA00 || d > 0xA00) {
            func_80055B80(&D_800FF398);
            func_80055C00(&D_800FF398, NULL, 7, 0);
            gDPSetEnvColor(D_800FF398++, 0xFF, 0xFF, 0xFF, 0x00);
            gDPSetPrimColor(D_800FF398++, 0, 0, 0xFF, 0xFF, 0xFF, 0x80);
            if (d < -0x800) {
                gSPVertexJFG(D_800FF398++, rl_m014_044E8 + 0x80000000, 4, 0);
            } else {
                gSPVertexJFG(D_800FF398++, rl_m014_04508 + 0x80000000, 4, 0);
            }
            gSPPolygon(D_800FF398++, rl_m014_044D8 + 0x80000000, 1, 0);
            gDPPipeSync(D_800FF398++);
            gDPSetPrimColor(D_800FF398++, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        }
    }
}
#else
static void hud_turn_arrow_blink(s16 *angle, M014Player *p, s32 updateRate) {
    rl_m014_04528 += updateRate;
    if ((p->unk540 & 0xF) && (rl_m014_04528 & 0x10)) {
        s16 d = *angle - p->yaw;

        if (d < -0xA00 || d > 0xA00) {
            func_80055B80(&D_800FF398);
            func_80055C00(&D_800FF398, NULL, 7, 0);
            gDPSetEnvColor(D_800FF398++, 0xFF, 0xFF, 0xFF, 0x00);
            gDPSetPrimColor(D_800FF398++, 0, 0, 0xFF, 0xFF, 0xFF, 0x80);
            if (d < -0x800) {
                gSPVertexJFG(D_800FF398++, rl_m014_044E8 + 0x80000000, 4, 0);
            } else {
                gSPVertexJFG(D_800FF398++, rl_m014_04508 + 0x80000000, 4, 0);
            }
            gSPPolygon(D_800FF398++, rl_m014_044D8 + 0x80000000, 1, 0);
            gDPPipeSync(D_800FF398++);
            gDPSetPrimColor(D_800FF398++, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF);
        }
    }
}
#endif

/* What char_record_lookup returns: the player's weapons */
typedef struct M014Weapons {
    /* 0x00 */ u8 pad0[0x2];
    /* 0x02 */ s16 unk2;
    /* 0x04 */ u8 pad4[0xA - 0x4];
    /* 0x0A */ u16 owned; /* a bit per weapon */
    /* 0x0C */ u8 padC[0x14 - 0xC];
    /* 0x14 */ u16 unk14[16]; /* per weapon: the first number shown */
    /* 0x34 */ u16 unk34[16]; /* and the second */
    /* 0x54 */ u8 pad54[0x70 - 0x54];
    /* 0x70 */ u8 weapon; /* the weapon in hand */
} M014Weapons;

/* A menu item (D_800FF780, size 0x20; the main segment's MenuItem), as used here */
typedef struct M014MenuItem {
    /* 0x00 */ u8 pad0[0x4];
    /* 0x04 */ s16 unk4;
    /* 0x06 */ s16 image;
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 posX;
    /* 0x10 */ f32 posY;
    /* 0x14 */ f32 unk14;
    /* 0x18 */ f32 unk18;
    /* 0x1C */ f32 unk1C;
} M014MenuItem;

extern M014MenuItem D_800FF780[];
extern Object **func_8000E464(s32 *count); /* the players */
extern M014Weapons *char_record_lookup(s32 a, s32 b);

extern void func_8005A0D0(s32 item); /* draws a menu item */
extern s32 D_800A51CC; /* the text opacity */
extern void screen_line_add_raw(s32 x, s32 y, s32 number, s32 digits, s32 flag); /* screen_line_add_raw */
extern u8 rl_m014_03E70[];

/* A line of the scope's overlay (size 10) */
typedef struct M014Line {
    /* 0x0 */ s16 x1;
    /* 0x2 */ s16 y1;
    /* 0x4 */ s16 x2;
    /* 0x6 */ s16 y2;
    /* 0x8 */ s16 colour;
} M014Line;

/* The scope's state (the held object's unk68), as 00220 reads it */
typedef struct M014Scope {
    /* 0x00 */ u8 pad0[0x1C];
    /* 0x1C */ s16 zoom;
    /* 0x1E */ u8 pad1E[0x48 - 0x1E];
    /* 0x48 */ f32 x; /* the sight's offset from the screen centre */
    /* 0x4C */ f32 y;
    /* 0x50 */ Object * N64P target;
    /* 0x54 */ s32 locked;
    /* 0x58 */ u8 pad58[0x5C - 0x58];
    /* 0x5C */ u8 lock;
    /* 0x5D */ s8 unk5D;
    /* 0x5E */ s16 unk5E;
    /* 0x60 */ u8 pad60[0x94 - 0x60];
    /* 0x94 */ struct {
        u32 unk31 : 1;
        u32 marks : 1; /* draw the sight's side marks */
        u32 rest : 30;
    } flags;
} M014Scope;

extern void func_80054EA0(u32 *width, u32 *height); /* the frame buffer size */
extern void fb_scale_coords(s32 *x, s32 *y);
extern void screen_line_add(s16 x1, s16 y1, s16 x2, s16 y2, u8 colour);
extern void debug_text_add(s16 x, s16 y, char *text);
extern void func_800496B0(s32 arg0, Vec3s *angles, f32 *in, f32 *out);
extern s32 func_80041E58(f32 x, f32 y, f32 z, f32 *screenX, f32 *screenY, u8 toView); /* projects to the screen */
extern Vertex *D_800FF3A0;
extern u8 D_800A51BC;
extern u8 D_800A51B4;
extern s8 rl_m014_04798[]; /* .data (still assembly): the sight centre's vertices (x, y pairs) */

/*
 * The scope's overlay (called from 00B30 with whether it is zoomed): the sight's corners round its offset;
 * zoomed, the frame, the compass strip with its ticks, its marker for the player's yaw and the zoom level;
 * otherwise the sight's centre (coloured by the target's state), its side marks, and the lock-on box round
 * the target on screen.
 */
static void func_m014_00220(Object *obj, s32 zoomed) {
    s32 x1;
    s16 cx;
    s16 cy;
    M014Scope *s;
    s16 bx;
    s16 by;
    s32 x2;
    s32 x;
    s32 y;
    s32 i;
    s32 j;
    M014Line *e;
    s32 y1;
    s32 y2;
    s32 r;
    s32 g;
    s32 b;
    s32 a;
    s32 dr;
    s32 dg;
    s32 db;
    s32 da;
    u32 width;
    u32 height;
    s32 t;
    Vertex *v;
    s8 *p;
    s32 off;
    s32 px;
    s32 py;
    s32 n;
    Object *target;
    s16 *ofs;
    Vec3f pos;
    f32 sx;
    f32 sy;

    s = obj->unk68;
    cx = s->x;
    cy = s->y;
    func_80054EA0(&width, &height);
    bx = (width >> 1) + cx;
    by = (height >> 1) - cy;
    for (i = 0; i < 4; i++) {
        e = (M014Line *) (rl_m014_03E70 + 0x7C0);
        j = 0;
        do {
            if (i & 1) {
                x1 = bx - e->x1;
                x2 = bx - e->x2;
            } else {
                x1 = bx + e->x1;
                x2 = bx + e->x2;
            }
            if (i & 2) {
                y1 = by - e->y1;
                y2 = by - e->y2;
            } else {
                y1 = by + e->y1;
                y2 = by + e->y2;
            }
            screen_line_add(x1, y1, x2, y2, e->colour);
            j++;
            e++;
        } while (j != 2);
    }
    if (zoomed) {
        e = (M014Line *) (rl_m014_03E70 + 0x6BC);
        for (i = 0; i < 26; i++) {
            screen_line_add(e->x1, e->y1, e->x2, e->y2, e->colour);
            e++;
        }
        x = 272;
        y = 192;
        fb_scale_coords(&x, &y);
        e = (M014Line *) (rl_m014_03E70 + 0x808);
        for (i = 0; i < 22; i++) {
            screen_line_add(e->x1 + x, e->y1 + y, e->x2 + x, e->y2 + y, e->colour);
            e++;
        }
        screen_line_add(52, 30, 268, 30, 0);
        for (i = 0, x = 52; i < 37; i++, x += 6) {
            if (i == 0 || i == 18 || i == 36) {
                y = 24;
            } else if (i == 9 || i == 27) {
                y = 26;
            } else {
                y = 28;
            }
            screen_line_add(x, y, x, 29, 0);
        }
        debug_text_add(45, 17, "-180");
        debug_text_add(159, 17, "0");
        debug_text_add(264, 17, "180");
        x = (obj->trans.rotation.y_rotation * 108) >> 15;
        x = 160 - x;
        screen_line_add(x, 31, x, 36, 0);
        D_800FF780[12].posX = 114.0f;
        D_800FF780[12].posY = -72.0f;
        D_800FF780[12].unk4 = -(obj->trans.rotation.z_rotation * 2);
        D_800A51B4 = D_800A51BC = 0;
        D_800A51CC = 160;
        func_8005A0D0(12);
        D_800A51B4 = D_800A51BC = 255;
        D_800A51CC = 255;
        i = 0;
        if (s->zoom < 100 && (s->zoom & 4)) {
            i = 1;
        }
        screen_line_add_raw(32, 192, s->zoom, 4, i);
        return;
    }
    func_80055B80(&D_800FF398);
    gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, 255);
    func_80055C00(&D_800FF398, NULL, 0x15, 0);
    gSPVertexJFG(D_800FF398++, (u32) D_800FF3A0 + 0x80000000, 13, 0);
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x800008E8, 4, 0);
    gDPPipeSync(D_800FF398++);
    if (s->target != NULL) {
        if (s->unk5D != 0) {
            t = (s->unk5D << 16) / 20;
            r = 255;
            g = 32;
            b = 16;
            a = 192;
            dr = -191;
            dg = 223;
            db = 16;
            da = -64;
        } else {
            t = (s->unk5E << 16) / 90;
            r = 64;
            g = 255;
            b = 32;
            a = 128;
            dr = 191;
            dg = -223;
            db = -16;
            da = 64;
        }
        r = ((dr * t) >> 16) + r;
        g = ((dg * t) >> 16) + g;
        b = ((db * t) >> 16) + b;
        a = ((da * t) >> 16) + a;
    } else {
        r = 64;
        g = 255;
        b = 32;
        a = 128;
    }
    v = D_800FF3A0;
    for (i = 0; i < 12; i++) {
        v->x = rl_m014_04798[i << 1] + cx;
        v->y = rl_m014_04798[(i << 1) + 1] + cy;
        v->z = 0;
        v->r = r;
        v->g = g;
        v->b = b;
        v->a = a;
        v++;
    }
    D_800FF3A0 = v;
    i = 0;
    if (s->flags.marks) {
        e = (M014Line *) (rl_m014_03E70 + 0x7D4);
        for (; i != 5; i++) {
            if ((e->colour & 0xF) == 13) {
                off = -1;
            } else {
                off = 0;
            }
            screen_line_add(bx + e->x1, by + e->y1, bx + e->x2, by + e->y2, e->colour);
            screen_line_add(bx - e->x1 + off, by + e->y1, bx - e->x2 + off, by + e->y2, e->colour);
            e++;
        }
    }
    if (s->target != NULL && s->locked) {
        target = s->target;
        ofs = (s16 *) target->interactObj;
        pos.x = ofs[0] * target->trans.scale;
        pos.y = ofs[1] * target->trans.scale;
        pos.z = ofs[2] * target->trans.scale;
        func_800496B0(1, &target->trans.rotation, &pos.x, &pos.x);
        pos.x += target->trans.x_position;
        pos.y += target->trans.y_position;
        pos.z += target->trans.z_position;
        if (func_80041E58(pos.x, pos.y, pos.z, &sx, &sy, 1)) {
            px = sx;
            py = sy;
            j = 0x21 - s->lock; /* (j: now the box's size) */
            p = (s8 *) (rl_m014_03E70 + 0x940);
            n = 16;
            while (n--) {
                screen_line_add(p[0] * j + px, p[1] * j + py, p[2] * j + px, p[3] * j + py, 16);
                p += 4;
            }
        }
    }
}

extern s8 is_game_paused(void);    /* is the game paused */
extern u8 D_800A321C;
extern Object * N64P D_800A32B8;          /* the cabinet whose screen is open */
extern char * N64P * N64P gMenuText;            /* the game's texts */
extern Mtx *D_800FF39C;
extern u8 rl_m014_03E70[]; /* .data (still assembly): the panel's vertices and triangles */
extern void func_80040D64(Gfx **dl, Mtx **mtx); /* mtx_ortho */
extern void func_80042134(MtxF *mtx);                      /* identity */
extern void func_800498E8(f32 x, f32 y, f32 z, MtxF *mtx); /* translation */
extern void func_80048D84(MtxF *mtx, Mtx *out);            /* to a fixed-point Mtx */
extern void func_80056000(s32 arg0);
extern void func_8006FC54(s32 font);
extern void func_8006FC68(s32 r, s32 g, s32 b, s32 a, s32 opacity);
extern void func_8006FCA8(Gfx **dl, s32 x, s32 y, char *text, s32 flags);
extern void screen_line_add_raw(s32 x, s32 y, s32 number, s32 digits, s32 flag); /* screen_line_add_raw */
extern void func_m013_00008(Object *obj, M014Player *p, s32 updateRate);
extern void func_m006_00000(Object *obj, s32 health, s32 arg2, s32 updateRate);
extern void func_m006_012D4(M014Player *p, s32 updateRate);
extern void func_m006_0107C(s32 *x, s32 *y);
static void hud_weapon_wheel_update(s32 updateRate);
static s32 results_screen_update(s32 updateRate);
static void hud_weapon_panel(s32 updateRate);
static void hud_item6_slide(s32 updateRate);
static void hud_bar_draw(s32 value, s32 max, s32 x1, s32 y1, s32 x2, s32 y2, s32 alpha);

/* The behaviour data of what the player holds, as 00B30 reads it */
typedef struct M014Held {
    /* 0x00 */ u8 pad0[0x94];
    /* 0x94 */ u32 unk94; /* bit 31 */
} M014Held;

#ifdef PORT_HOST
/* The held object's flag word at 0x94 as a bit-field (2BAA0.c's AimFlags; the scope's M014Scope flags) */
typedef struct M014HeldFlags {
    /* 0x00 */ u8 pad0[0x94];
    /* 0x94 */ u32 unk31 : 1;
    /* 0x94 */ u32 rest : 31;
} M014HeldFlags;

/* Port: twin of the function below. The ROM tests bit 31 of the held object's big-endian word at 0x94 with a
   shift, where IDO puts the bit-field that 2BAA0.c reads and writes (AimFlags.unk31, the drone flown by the
   second controller); on the little-endian host that field is the word's bit 0, so the host build reads the
   bit-field. */
/*
 * The one-player HUD: the weapon panel, the arrow, the health and a timer bar that fades in while
 * unk592 runs (or 02CF4's screen while rl_m014_04896 is set)
 */
void func_m014_00B30(Object *obj, s32 updateRate) {
    M014Player *p;
    UNUSED s32 pad;
    MtxF mtx;
    s32 x;
    s32 y;

    if (rl_m014_04896 != 0) {
        results_screen_update(updateRate);
    } else if (obj != NULL) {
        if (!is_game_paused()) {
            if (D_800FF310 == 0 && D_800A321C == 0 && D_800A32B8 == NULL) {
                p = obj->unk68;
                if (p->unk568 == 5 || p->unk568 == 11 || p->unkFC != 0) {
                    func_m013_00008(obj, p, updateRate);
                }
                func_80040D64(&D_800FF398, &D_800FF39C);
                if (p->unk50C != NULL &&
                    (p->unk10D == 1 || ((M014HeldFlags *) p->unk50C->unk68)->unk31)) {
                    func_m014_00220(p->unk50C, p->unk10D & 1);
                }
                if (p->unk10D == 0 && p->unk1F9 == 0) {
                    if (p->unk568 != 5) {
                        hud_turn_arrow_blink((s16 *) obj, p, updateRate);
                    }
                    hud_weapon_wheel_update(updateRate);
                    hud_weapon_panel(updateRate);
                    if (p->unk592 > 0) {
                        p->unk592 -= updateRate;
                        rl_m014_04898 += updateRate * 2;
                        if (rl_m014_04898 >= 256) {
                            rl_m014_04898 = 255;
                        }
                    }
                    if (rl_m014_04898 > 0) {
                        if (p->unk592 <= 0) {
                            rl_m014_04898 -= updateRate * 2;
                            if (rl_m014_04898 < 0) {
                                rl_m014_04898 = 0;
                            }
                        }
                        func_80055B80(&D_800FF398);
                        func_80042134(&mtx);
                        func_800498E8(-50.0f, -80.0f, 0.0f, &mtx);
                        func_80048D84(&mtx, D_800FF39C);
                        {
                            Gfx *g = D_800FF398++;

                            g->words.w0 = 0x01000040;
                            g->words.w1 = (u32) D_800FF39C + 0x80000000;
                            D_800FF39C = (Mtx *) ((u8 *) D_800FF39C + 0x40);
                        }
                        func_80055C00(&D_800FF398, D_800FF3F8[26], 0, 0);
                        gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, rl_m014_04898);
                        gDPSetEnvColor(D_800FF398++, 0, 0, 0, 255);
                        gSPVertexJFG(D_800FF398++, rl_m014_03E70 + 0x80000340, 25, 0);
                        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000430, 10, 1);
                        func_80055C00(&D_800FF398, D_800FF3F8[27], 0, 0);
                        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x800004D0, 12, 1);
                        func_80055B80(&D_800FF398);
                        func_80055C00(&D_800FF398, NULL, 4, 0);
                        gDPSetPrimColor(D_800FF398++, 0, 0, 0, 0x28, 0x32, (rl_m014_04898 * 0x60) >> 8);
                        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000590, 4, 1);
                        gDPPipeSync(D_800FF398++);
                        func_80055B80(&D_800FF398);
                        hud_bar_draw(p->unk58C, 3600, -45, -86, 66, -92, rl_m014_04898);
                        func_80040D64(&D_800FF398, &D_800FF39C);
                        func_8006FC54(2);
                        func_8006FC68(0, 255, 255, 255, rl_m014_04898);
                        x = -50;
                        y = -80;
                        func_m006_0107C(&x, &y);
                        x += 5;
                        y -= 10;
                        func_8006FCA8(&D_800FF398, x, y, gMenuText[457], 0);
                        screen_line_add_raw(x + 128, y + 9, (s32) ((p->unk58C * 100.0f) / 3600.0f), 3,
                                      (s32) ((p->unk58C * 100.0f) / 3600.0f) < 10);
                    }
                    func_80056000(0);
                    func_m006_00000(obj, obj->interactObj->hitPoints >> 8,
                                    char_record_lookup(p->unk0, p->unk1)->unk2, updateRate);
                    func_80056000(1);
                    func_m006_012D4(p, updateRate);
                    hud_item6_slide(updateRate);
                }
            }
        }
    }
}
#else
/*
 * The one-player HUD: the weapon panel, the arrow, the health and a timer bar that fades in while
 * unk592 runs (or 02CF4's screen while rl_m014_04896 is set)
 */
void func_m014_00B30(Object *obj, s32 updateRate) {
    M014Player *p;
    UNUSED s32 pad;
    MtxF mtx;
    s32 x;
    s32 y;

    if (rl_m014_04896 != 0) {
        results_screen_update(updateRate);
    } else if (obj != NULL) {
        if (!is_game_paused()) {
            if (D_800FF310 == 0 && D_800A321C == 0 && D_800A32B8 == NULL) {
                p = obj->unk68;
                if (p->unk568 == 5 || p->unk568 == 11 || p->unkFC != 0) {
                    func_m013_00008(obj, p, updateRate);
                }
                func_80040D64(&D_800FF398, &D_800FF39C);
                if (p->unk50C != NULL &&
                    (p->unk10D == 1 || (((M014Held *) p->unk50C->unk68)->unk94 >> 31))) {
                    func_m014_00220(p->unk50C, p->unk10D & 1);
                }
                if (p->unk10D == 0 && p->unk1F9 == 0) {
                    if (p->unk568 != 5) {
                        hud_turn_arrow_blink((s16 *) obj, p, updateRate);
                    }
                    hud_weapon_wheel_update(updateRate);
                    hud_weapon_panel(updateRate);
                    if (p->unk592 > 0) {
                        p->unk592 -= updateRate;
                        rl_m014_04898 += updateRate * 2;
                        if (rl_m014_04898 >= 256) {
                            rl_m014_04898 = 255;
                        }
                    }
                    if (rl_m014_04898 > 0) {
                        if (p->unk592 <= 0) {
                            rl_m014_04898 -= updateRate * 2;
                            if (rl_m014_04898 < 0) {
                                rl_m014_04898 = 0;
                            }
                        }
                        func_80055B80(&D_800FF398);
                        func_80042134(&mtx);
                        func_800498E8(-50.0f, -80.0f, 0.0f, &mtx);
                        func_80048D84(&mtx, D_800FF39C);
                        {
                            Gfx *g = D_800FF398++;

                            g->words.w0 = 0x01000040;
                            g->words.w1 = (u32) D_800FF39C + 0x80000000;
                            D_800FF39C = (Mtx *) ((u8 *) D_800FF39C + 0x40);
                        }
                        func_80055C00(&D_800FF398, D_800FF3F8[26], 0, 0);
                        gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, rl_m014_04898);
                        gDPSetEnvColor(D_800FF398++, 0, 0, 0, 255);
                        gSPVertexJFG(D_800FF398++, rl_m014_03E70 + 0x80000340, 25, 0);
                        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000430, 10, 1);
                        func_80055C00(&D_800FF398, D_800FF3F8[27], 0, 0);
                        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x800004D0, 12, 1);
                        func_80055B80(&D_800FF398);
                        func_80055C00(&D_800FF398, NULL, 4, 0);
                        gDPSetPrimColor(D_800FF398++, 0, 0, 0, 0x28, 0x32, (rl_m014_04898 * 0x60) >> 8);
                        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000590, 4, 1);
                        gDPPipeSync(D_800FF398++);
                        func_80055B80(&D_800FF398);
                        hud_bar_draw(p->unk58C, 3600, -45, -86, 66, -92, rl_m014_04898);
                        func_80040D64(&D_800FF398, &D_800FF39C);
                        func_8006FC54(2);
                        func_8006FC68(0, 255, 255, 255, rl_m014_04898);
                        x = -50;
                        y = -80;
                        func_m006_0107C(&x, &y);
                        x += 5;
                        y -= 10;
                        func_8006FCA8(&D_800FF398, x, y, gMenuText[457], 0);
                        screen_line_add_raw(x + 128, y + 9, (s32) ((p->unk58C * 100.0f) / 3600.0f), 3,
                                      (s32) ((p->unk58C * 100.0f) / 3600.0f) < 10);
                    }
                    func_80056000(0);
                    func_m006_00000(obj, obj->interactObj->hitPoints >> 8,
                                    char_record_lookup(p->unk0, p->unk1)->unk2, updateRate);
                    func_80056000(1);
                    func_m006_012D4(p, updateRate);
                    hud_item6_slide(updateRate);
                }
            }
        }
    }
}
#endif

static void func_m014_010D8(void) {
    rl_m014_0489C = 0;
    rl_m014_04890 = 0;
    D_800FF310 = 0;
}

/* The player's flags at 0x540, as 010F4 reads them */
typedef struct M014Flags {
    /* 31 */ u32 pad : 2;
    /* 29 */ u32 turn : 2; /* 1: left, 2: right */
    /*  0 */ u32 rest : 28;
} M014Flags;

/* Swings the weapon wheel (item 0) left or right with a sound, slides item 4 out while its timer (the word
   at its 0x1C) runs and back after, and keeps the weapon in hand (called from 00B30) (module m014, 0x010F4). */
static void hud_weapon_wheel_update(s32 updateRate) {
    s32 count;
    M014MenuItem *wheel;
    M014MenuItem *item;
    M014Player *p;
    Object **players;
    M014Weapons *w;
    s32 *sound; /* (a pointer set before the calls: IDO then reloads the address at each use, as the ROM does) */
    UNUSED s32 pad1;

    wheel = &D_800FF780[0];
    item = &D_800FF780[4];
    sound = &rl_m014_04890;
    players = func_8000E464(&count);
    if (count > 0) {
        p = (*players)->unk68;
        w = char_record_lookup(p->unk0, p->unk1);
        if (((M014Flags *) &p->unk540)->turn & 1) {
            *(s16 *) &item->unk1C = func_80005064(240);
            wheel->unk1C -= 27.0f;
            if (rl_m014_04890 != 0) {
                sound_stop(rl_m014_04890);
            }
            func_80001248(0x8B, sound);
        }
        if (((M014Flags *) &p->unk540)->turn & 2) {
            *(s16 *) &item->unk1C = func_80005064(240);
            wheel->unk1C += 27.0f;
            if (rl_m014_04890 != 0) {
                sound_stop(rl_m014_04890);
            }
            func_80001248(0x8B, sound);
        }
        wheel->unk1C *= 0.875f;
        if (*(s16 *) &item->unk1C != 0) {
            if (item->posY > -30.0f) {
                item->posY -= updateRate * 4;
            }
            if (item->posY < -30.0f) {
                item->posY = -30.0f;
            }
            *(s16 *) &item->unk1C -= updateRate;
            if (*(s16 *) &item->unk1C < 0) {
                *(s16 *) &item->unk1C = 0;
            }
        } else if (item->posY < 46.0f) {
            item->posY += updateRate * 4;
            if (item->posY > 46.0f) {
                item->posY = 46.0f;
            }
        }
        rl_m014_0489C = w->weapon;
    }
}

extern void func_80042134(MtxF *mtx);                      /* identity */
extern void func_80049874(f32 x, f32 y, f32 z, MtxF *mtx); /* scale */
extern void func_800498E8(f32 x, f32 y, f32 z, MtxF *mtx); /* translation */
extern void func_80048D84(MtxF *mtx, Mtx *out);            /* to a fixed-point Mtx */
extern void func_80040D64(Gfx **dl, Mtx **mtx);
extern void func_800408C0(Gfx **dl); /* sets the viewport's scissor */
extern void menu_item_load(s32 image);
extern void func_80056000(s32 arg0);
extern void func_8005A0D0(s32 item); /* draws a menu item */
extern Mtx *D_800FF39C;
extern s32 D_800A51CC; /* the text opacity */
extern u8 rl_m014_03E70[]; /* .data (still assembly): the weapon wheel's display list, vertices and triangles */

/*
 * The weapon wheel (item 4's strip, when one player
 * plays): the owned weapons above and below the one in hand, 27 apart, each image loaded while shown and freed
 * otherwise, the one in hand full size and the others at 0.75. (The scissor is written out: the ROM ors its
 * second word bottom edge first.)
 */
static void func_m014_01328(UNUSED s32 updateRate) {
    M014MenuItem *items;
    s32 i;
    s32 n;
    u16 mask;
    s32 count;
    f32 y;
    Object **players;
    M014Weapons *w;
    s32 start;
    MtxF mtx;
    f32 scaleY;
    s16 ys[8];
    s16 ids[6];

    items = D_800FF780;
    players = func_8000E464(&count);
    if (count != 1) {
        return;
    }
    if (items[4].posY >= 46.0f) {
        return;
    }
    w = char_record_lookup(((M014Player *) (*players)->unk68)->unk0, ((M014Player *) (*players)->unk68)->unk1);
    scaleY = 46.0f - items[4].posY;
    func_80042134(&mtx);
    func_800498E8(-121.0f, items[4].posY + 2.0f, items[4].unk14, &mtx);
    func_80049874(1.0f, scaleY, 1.0f, &mtx);
    func_80048D84(&mtx, D_800FF39C);
    func_80055B80(&D_800FF398);
    gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor(D_800FF398++, 0, 0, 0, 255);
    func_80055C00(&D_800FF398, NULL, 0, 0);
    gDPSetEnvColor(D_800FF398++, 0x00, 0x28, 0x32, 0x60);
    gDPSetPrimColor(D_800FF398++, 0, 0, 0x00, 0x1E, 0x5A, 0x00);
    { Gfx *_g = D_800FF398++; _g->words.w0 = 0x07020010; _g->words.w1 = (u32) (rl_m014_03E70 + 0x80000000); }
    {
        Gfx *_g = D_800FF398++;
        _g->words.w0 = 0x01000040;
        _g->words.w1 = (u32) D_800FF39C + 0x80000000;
    }
    D_800FF39C = (Mtx *) ((u8 *) D_800FF39C + 0x40);
    gSPVertexJFG(D_800FF398++, rl_m014_03E70 + 0x800002F8, 5, 0);
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000320, 2, 1);
    gDPPipeSync(D_800FF398++);
    func_80040D64(&D_800FF398, &D_800FF39C);
    {
        Gfx *_g = D_800FF398++;
        _g->words.w0 = (G_SETSCISSOR << 24) | (((s32) ((items[4].posX + 160.0f - 16.0f) * 4.0f) & 0xFFF) << 12) | 0x120;
        _g->words.w1 = ((s32) ((120.0f - items[4].posY) * 4.0f) & 0xFFF) | (((s32) ((items[4].posX + 160.0f + 16.0f) * 4.0f) & 0xFFF) << 12);
    }
    start = (D_800FF780[0].unk1C + 12.0f) + (D_800FF780[4].posY - -30.0f);
    n = 0;
    mask = 1 << w->weapon;
    y = start;
    i = w->weapon;
    while (y > -46.0f) {
        if (w->owned & (1 << i)) {
            mask |= 1 << i;
            ys[n] = y;
            ids[n] = i;
            n++;
            y -= 27.0f;
        }
        if (i == 0) {
            i = 15;
        } else {
            i--;
        }
    }
    i = w->weapon + 1;
    if (i >= 15) {
        i = 0;
    }
    y = start + 27;
    while (y < 62.0f) {
        if (w->owned & (1 << i)) {
            mask |= 1 << i;
            ys[n] = y;
            ids[n] = i;
            n++;
            y += 27.0f;
        }
        if (i == 15) {
            i = 0;
        } else {
            i++;
        }
    }
    for (i = 0; i < 16; i++) {
        if (mask & (1 << i)) {
            if (D_800FF3F8[i + 10] == NULL) {
                menu_item_load(i + 10);
            }
        } else if (D_800FF3F8[i + 10] != NULL) {
            menu_item_free(i + 10);
        }
    }
    items->scale = 1.0f;
    func_80056000(0);
    D_800A51CC = 255;
    for (i = 0; i < n; i++) {
        items->posY = ys[i];
        items->image = ids[i] + 10;
        func_8005A0D0(0);
        items->scale = 0.75f;
        D_800A51CC = 160;
        func_80056000(1);
    }
    D_800A51CC = 255;
    func_80056000(0);
    func_800408C0(&D_800FF398);
}

/* Frees the images 10 to 25 */
static void free_images(void) {
    s32 i;

    for (i = 0; i < 16; i++) {
        if (D_800FF3F8[i + 10] != NULL) {
            menu_item_free(i + 10);
        }
    }
}

void func_m014_019E4(void) {
    rl_m014_04894 = 0xF0;
}

/* Slides menu item 6 in while 019E4's timer runs, and out again after (module m014, 0x019F4). */
static void hud_item6_slide(s32 updateRate) {
    if (rl_m014_04894 != 0) {
        if (D_800FF780[6].posX < 69.0f) {
            D_800FF780[6].posX += updateRate * 8;
            if (D_800FF780[6].posX > 69.0f) {
                D_800FF780[6].posX = 69.0f;
            }
        }
        rl_m014_04894 -= updateRate;
        if (rl_m014_04894 < 0) {
            rl_m014_04894 = 0;
        }
    } else if (D_800FF780[6].posX > -91.0f) {
        D_800FF780[6].posX -= updateRate * 8;
        if (D_800FF780[6].posX < -91.0f) {
            D_800FF780[6].posX = -91.0f;
        }
    }
}

/* A level's best result (size 8) */
typedef struct M014Record {
    /* 0x0 */ u8 score;
    /* 0x1 */ u8 unk1;
    /* 0x2 */ u16 unk2;
    /* 0x4 */ u32 time;
} M014Record;

/* The saved game, as far as used here */
typedef struct M014Save {
    /* 0x000 */ u8 pad0[3];
    /* 0x003 */ s8 unk3;
    /* 0x004 */ u8 score;
    /* 0x005 */ u8 unk5;
    /* 0x006 */ u8 unk6;
    /* 0x007 */ u8 pad7[0x334 - 0x7];
    /* 0x334 */ M014Record records[32];
    /* 0x434 */ u8 pad434[0x474 - 0x434];
    /* 0x474 */ u32 unk474[16];
    /* 0x4B4 */ u32 unk4B4[16];
    /* 0x4F4 */ u16 unk4F4[16];
    /* 0x514 */ u32 time;
} M014Save;

/* A player's message queue (D_800FF1D0, one per player; m006's M006Queue) */
typedef struct M014Queue {
    /* 0x00 */ s16 timer;
    /* 0x02 */ s16 current; /* the message shown */
    /* 0x04 */ u8 pad4[0x50 - 0x4];
} M014Queue;

extern M014Queue D_800FF1D0[];
extern M014Save *get_settings(void);
extern void func_8006FC8C(s32 r, s32 g, s32 b, s32 a);
extern int func_800639E8(char *buf, char *fmt, ...); /* sprintf */

extern s32 rl_m014_047F0[]; /* .data (still assembly): the counts panel's eight vertex x positions */

/*
 * The HUD's side panels (called from 0292C): the message panel (item 5, the player's current message in a
 * scissor box while it is out), the counts panel (item 6: its sliding vertices, item 13's three images and the
 * save's three counts) and the fixed panel round the weapon wheel (01328). `item` points at item 5, then 6, then
 * 13.
 * Not portable as the ROM has it: the definition is old-style with two parameters (the ROM never homes a2), and
 * 0292C calls it with the image as a third argument.
 */
static void func_m014_01AD8(p, updateRate)
    M014Player *p;
    s32 updateRate;
{
    MtxF mtx;
    f32 x;
    f32 textX;
    f32 textY;
    s32 i;
    Vertex *src;
    M014MenuItem *item;
    s32 shown;
    M014MenuItem *item6;
    s32 n;
    char *text;
    M014Queue *queue;
    s16 left; /* (an s16, so the ROM converts its 69 at run time) */
    s32 right;
    s32 top;
    char buf[12];
    M014Save *save;

    item = &D_800FF780[5];
    item6 = &D_800FF780[6];
    save = get_settings();
    x = item->posX - -78.0f;
    func_80042134(&mtx);
    func_800498E8(-82.0f, item->posY, item->unk14, &mtx);
    func_80049874(x, 1.0f, 1.0f, &mtx);
    func_80048D84(&mtx, D_800FF39C);
    func_80055B80(&D_800FF398);
    gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor(D_800FF398++, 0, 0, 0, 255);
    func_80055C00(&D_800FF398, D_800FF3F8[27], 0, 0);
    {
        Gfx *_g = D_800FF398++;
        _g->words.w0 = 0x01000040;
        _g->words.w1 = (u32) D_800FF39C + 0x80000000;
    }
    D_800FF39C = (Mtx *) ((u8 *) D_800FF39C + 0x40);
    gSPVertexJFG(D_800FF398++, rl_m014_03E70 + 0x80000248, 9, 0);
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000298, 4, 1);
    gDPPipeSync(D_800FF398++);
    func_80055C00(&D_800FF398, NULL, 0, 0);
    gDPSetEnvColor(D_800FF398++, 0x00, 0x28, 0x32, 0x60);
    gDPSetPrimColor(D_800FF398++, 0, 0, 0x00, 0x1E, 0x5A, 0x00);
    { Gfx *_g = D_800FF398++; _g->words.w0 = 0x07020010; _g->words.w1 = (u32) (rl_m014_03E70 + 0x80000000); }
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x800002D8, 2, 1);
    if (item->posX > -78.0f) {
        queue = &D_800FF1D0[p->unk0];
        text = gMenuText[queue->current];
        gDPPipeSync(D_800FF398++);
        func_8006FC54(2);
        textX = item->posX - 122.0f + 90.0f;
        textY = 120.0f - item->posY;
        gDPSetScissor(D_800FF398++, G_SC_NON_INTERLACE, 82, 120.0f - (item->posY + 8.0f),
                      item->posX + 160.0f, 120.0f - (item->posY - 8.0f));
        func_8006FC68(0, 0, 0, 255, 255);
        func_8006FCA8(&D_800FF398, textX, textY, text, 8);
        func_8006FC68(0, 255, 255, 255, 255);
        func_8006FCA8(&D_800FF398, textX + 1.0f, textY + 1.0f, text, 8);
        func_800408C0(&D_800FF398);
    }
    shown = item6->posX > -91.0f;
    if (shown) {
        func_80042134(&mtx);
        item = &D_800FF780[6];
        x = item->posX - -91.0f;
        func_800498E8(-91.0f, item->posY, item->unk14, &mtx);
        func_80048D84(&mtx, D_800FF39C);
        gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, 255);
        gDPSetEnvColor(D_800FF398++, 0, 0, 0, 255);
        func_80055C00(&D_800FF398, D_800FF3F8[27], 0, 0);
        {
            Gfx *_g = D_800FF398++;
            _g->words.w0 = 0x01000040;
            _g->words.w1 = (u32) D_800FF39C + 0x80000000;
        }
        D_800FF39C = (Mtx *) ((u8 *) D_800FF39C + 0x40);
        /* the panel's vertices: the right four follow its slide */
        gSPVertexJFG(D_800FF398++, (u32) D_800FF3A0 + 0x80000000, 9, 0);
        src = (Vertex *) (rl_m014_03E70 + 0x248);
        /* (i < 8, written as the ROM's loop test: the entry's address against the table's end) */
        for (i = 0; &rl_m014_047F0[i] < &rl_m014_047F0[8]; i++) {
            if (i < 4) {
                D_800FF3A0->x = rl_m014_047F0[i];
            } else {
                D_800FF3A0->x = rl_m014_047F0[i] + x;
            }
            D_800FF3A0->y = src->y;
            D_800FF3A0->z = src->z;
            D_800FF3A0->r = src->r;
            D_800FF3A0->g = src->g;
            D_800FF3A0->b = src->b;
            D_800FF3A0->a = src->a;
            src++;
            D_800FF3A0++;
        }
        right = item6->posX - 5.0f + 160.0f;
        top = 120.0f - item6->posY - 8.0f;
        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000298, 4, 1);
        gDPPipeSync(D_800FF398++);
        func_80055C00(&D_800FF398, NULL, 0, 0);
        gDPSetEnvColor(D_800FF398++, 0x00, 0x28, 0x32, 0x60);
        gDPSetPrimColor(D_800FF398++, 0, 0, 0x00, 0x1E, 0x5A, 0x00);
        { Gfx *_g = D_800FF398++; _g->words.w0 = 0x07020010; _g->words.w1 = (u32) (rl_m014_03E70 + 0x80000000); }
        gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x800002D8, 2, 1);
        left = 69;
        gDPSetScissor(D_800FF398++, G_SC_NON_INTERLACE, left, top, right, top + 17);
        func_80040D64(&D_800FF398, &D_800FF39C);
        D_800FF780[13].posX = D_800FF780[6].posX - -91.0f + -251.0f + 20.0f;
        textY = 62.0f; /* (a constant the ROM doesn't fold into 117 - 62) */
        D_800FF780[13].posY = textY;
        n = D_800FF780[13].posX + 180.0f;
        D_800FF780[13].unk18 = 1.0f;
        item = &D_800FF780[13];
        func_8005A0D0(13);
        item->posX += 48.0f;
        item->unk18 = 2.0f;
        func_8005A0D0(13);
        item->posX += 48.0f;
        item->unk18 = 0.0f;
        func_8005A0D0(13);
        func_8006FC54(2);
        func_8006FC68(255, 255, 255, 255, 255);
        func_8006FC8C(0, 0, 0, 0);
        func_800639E8(buf, "%d", save->score);
        func_8006FCA8(&D_800FF398, n, 117.0f - textY, buf, 0);
        n += 48;
        func_800639E8(buf, "%d", save->unk5);
        func_8006FCA8(&D_800FF398, n, 117.0f - textY, buf, 0);
        n += 48;
        func_800639E8(buf, "%d", save->unk6);
        func_8006FCA8(&D_800FF398, n, 117.0f - textY, buf, 0);
        D_800A51CC = 255;
        func_800408C0(&D_800FF398);
    }
    func_80042134(&mtx);
    func_800498E8(-141.0f, 107.0f, 0.0f, &mtx);
    func_80048D84(&mtx, D_800FF39C);
    {
        Gfx *_g = D_800FF398++;
        _g->words.w0 = 0x01000040;
        _g->words.w1 = (u32) D_800FF39C + 0x80000000;
    }
    D_800FF39C = (Mtx *) ((u8 *) D_800FF39C + 0x40);
    func_80055C00(&D_800FF398, D_800FF3F8[26], 0, 0);
    gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor(D_800FF398++, 0, 0, 0, 255);
    gSPVertexJFG(D_800FF398++, rl_m014_03E70 + 0x80000010, 21, 0);
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x800000D8, 6, 1);
    func_80055C00(&D_800FF398, D_800FF3F8[27], 0, 0);
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000138, 10, 1);
    func_80055C00(&D_800FF398, D_800FF3F8[29], 0, 0);
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x800001D8, 4, 1);
    func_80055C00(&D_800FF398, NULL, 0, 0);
    gDPPipeSync(D_800FF398++);
    gDPSetEnvColor(D_800FF398++, 0x00, 0x28, 0x32, 0x60);
    gDPSetPrimColor(D_800FF398++, 0, 0, 0x00, 0x1E, 0x5A, 0x00);
    { Gfx *_g = D_800FF398++; _g->words.w0 = 0x07020010; _g->words.w1 = (u32) (rl_m014_03E70 + 0x80000000); }
    gSPPolygon(D_800FF398++, rl_m014_03E70 + 0x80000218, 3, 0);
    func_m014_01328(updateRate);
    func_80040D64(&D_800FF398, &D_800FF39C);
    gDPPipeSync(D_800FF398++);
    gDPSetEnvColor(D_800FF398++, 0, 0, 0, 255);
    gDPSetPrimColor(D_800FF398++, 0, 0, 255, 255, 255, 255);
    func_80056000(1);
    func_8005A0D0(4);
    func_8005A0D0(5);
    func_8005A0D0(6);
}

/* A filled box (59060.c's MenuBox) */
typedef struct M014Box {
    s16 x1, y1, x2, y2;
    s32 colour;
} M014Box;

extern s32 weapon_ammo_capacity(M014Weapons *w, s32 weapon); /* the weapon's ammo capacity */
extern void menu_fill_boxes(Gfx **dl, s32 count, M014Box *boxes, s32 arg3);
extern void menu_digits_draw(s32 number, s32 x, s32 y, s32 font, s32 digits, s32 arg5, s32 arg6); /* draws a number */
#define rl_m014_04810 (*(s32 *) (rl_m014_03E70 + 0x9A0)) /* .data (still assembly): the weapon last shown */
extern M014Box rl_m014_0447C[7]; /* the ammo bar's boxes */

/*
 * The weapon panel: the weapon's image (loaded when it changes), the ammo bar (six boxes from red to
 * green as the ammo fills), item 7's fade and the weapon's two numbers (called from 00B30) (module m014, 0x0292C).
 */
static void hud_weapon_panel(s32 updateRate) {
    s32 count;
    s32 shown;
    s32 ammo;
    s32 alpha;
    s32 red;
    s32 green;
    s32 image; /* then the ammo bar's level */
    M014Box *b;
    M014MenuItem *item;
    M014Weapons *weapons;
    M014Player *p;
    M014Weapons *w;

    p = (*func_8000E464(&count))->unk68;
    w = char_record_lookup(p->unk0, p->unk1);
    shown = rl_m014_04810;
    weapons = w; /* (a copy: the ROM spills the pointer after reading the old weapon) */
    image = weapons->weapon + 10;
    if (shown != weapons->weapon) {
        shown = weapons->weapon;
        rl_m014_04810 = weapons->weapon;
        if (shown != -5) { /* (always true: weapon is a u8) */
            menu_item_free(image);
        }
    }
    D_800FF780[1].image = image;
    func_m014_01AD8(p, updateRate, image); /* (a third argument the old-style definition doesn't take) */
    if (D_800FF3F8[image] == NULL) {
        menu_item_load(image);
    }
    func_80056000(0);
    func_8005A0D0(1);
    if (weapons->weapon == 0) {
        image = p->unk542;
        alpha = 0xFF;
    } else if (weapons->weapon == 3 || weapons->weapon == 6 || weapons->weapon == 4) {
        ammo = weapon_ammo_capacity(weapons, weapons->weapon);
        image = p->unk53E;
        if (weapons->weapon == 3) {
            ammo -= 32;
            image -= 32;
        }
        image = 252 - image * 252 / ammo;
        alpha = 0xFF;
    } else {
        image = 0;
        alpha = 0x55;
    }
    b = &rl_m014_0447C[1];
    ammo = 5; /* (now the box counter) */
    do {
        if (image >= 42) {
            red = 0xFF;
            green = 0;
            image -= 42;
        } else {
            red = image * 6;
            green = 0xFF - red;
            image = 0;
        }
        b->colour = (red << 24) | (green << 16) | alpha;
        b++;
    } while (ammo--);
    menu_fill_boxes(&D_800FF398, 7, rl_m014_0447C, 0);
    item = &D_800FF780[7];
    if (D_800FF780[4].posY < 46.0f) {
        item->unk18 -= item->unk18 * 0.125f;
    } else {
        item->unk18 += (1.0f - item->unk18) * 0.125f;
    }
    func_8005A0D0(7);
    func_80056000(1);
    menu_digits_draw(weapons->unk14[weapons->weapon], D_800FF780[9].posX, D_800FF780[9].posY, 8, 3, 0xFFFF00A0, 0xFFFF0040);
    menu_digits_draw(weapons->unk34[weapons->weapon], D_800FF780[10].posX, D_800FF780[10].posY, 9, 3, -0x60, -0xC0);
}

void func_m014_02CC0(void) {
    menu_assetgroup_free(rl_m014_04440);
    free_images();
    func_m006_00EFC();
}

extern M014Save *get_settings(void);
extern void func_8006FC8C(s32 r, s32 g, s32 b, s32 a);
extern int func_800639E8(char *buf, char *fmt, ...); /* sprintf */
extern void func_m006_010D8(s32 *x, s32 *y);
extern void func_8005A0D0(s32 item); /* draws a menu item */
static void results_best_stat_draw(s32 index, s32 weapon, s32 x, s32 y);
extern u8 rl_m014_04814[]; /* .data (still assembly) */
extern s32 rl_m014_04820;  /* the screen's timer */
extern s32 rl_m014_04824;  /* the blink timer */
extern s32 rl_m014_048A0;  /* .bss (still assembly) */
extern s32 rl_m014_048A4;
extern s32 rl_m014_048A8;
extern s32 rl_m014_048AC;
extern s32 rl_m014_048B0;

/*
 * The end-of-level results screen: each line appears (with a sound) as the timer passes it: the stats, the
 * three best stats and the time, with the new records blinking (module m014, 0x02CF4).
 */
static s32 results_screen_update(s32 updateRate) {
    s32 old;
    char buf[80];
    s32 x;
    s32 y;
    M014Save *save;
    M014MenuItem *item;

    save = get_settings();
    old = rl_m014_04820;
    {
        if (rl_m014_04820 < 300) {
            rl_m014_04820 += updateRate;
        }
        if (old == 0 || (old < 30 && rl_m014_04820 >= 30) ||
            (old < 60 && rl_m014_04820 >= 60 && rl_m014_048A0 != -1) ||
            (old < 90 && rl_m014_04820 >= 90 && rl_m014_048A4 != -1) ||
            (old < 120 && rl_m014_04820 >= 120 && rl_m014_048A8 != -1) || (old < 150 && rl_m014_04820 >= 150)) {
            func_80001248(0x190, 0);
        }
    }
    menu_fill_boxes(&D_800FF398, 1, (M014Box *) rl_m014_04814, 0);
    func_8006FC54(2);
    func_8006FC8C(0, 0, 0, 0);
    func_8006FC68(255, 255, 0, 255, 255);
    func_8006FCA8(&D_800FF398, 160, 33, gMenuText[509], 12);
    func_80040D64(&D_800FF398, &D_800FF39C);
    func_80056000(0);
    rl_m014_04824 -= updateRate;
    if (rl_m014_04824 < 0) {
        rl_m014_04824 += 90;
    }
    if (rl_m014_04820 >= 30) {
        func_8006FCA8(&D_800FF398, 25, 50, gMenuText[387], 0);
        func_8006FC68(255, 255, 255, 255, 255);
        func_8006FCA8(&D_800FF398, 85, 70, gMenuText[505], 0);
        func_8006FCA8(&D_800FF398, 85, 90, gMenuText[506], 0);
        func_8006FCA8(&D_800FF398, 85, 110, gMenuText[507], 0);
        func_800639E8(buf, "%d", save->score);
        func_8006FCA8(&D_800FF398, 78, 70, buf, 1);
        func_800639E8(buf, "%d", save->unk5);
        func_8006FCA8(&D_800FF398, 78, 90, buf, 1);
        func_800639E8(buf, "%d", save->unk6);
        func_8006FCA8(&D_800FF398, 78, 110, buf, 1);
        if (rl_m014_048AC != 0 && rl_m014_04824 >= 31) {
            func_8006FC68(255, 255, 0, 255, 255);
            func_8006FCA8(&D_800FF398, 78, 80, gMenuText[508], 0);
        }
        item = &D_800FF780[13];
        x = 45;
        y = 72;
        func_m006_010D8(&x, &y);
        item->posX = x;
        item->posY = y;
        item->unk18 = 1.0f;
        func_8005A0D0(13);
        item->posY -= 20.0f;
        item->unk18 = 2.0f;
        func_8005A0D0(13);
        item->posY -= 20.0f;
        item->unk18 = 0.0f;
        func_8005A0D0(13);
    }
    if (rl_m014_04820 >= 60 && rl_m014_048A0 != -1) {
        results_best_stat_draw(0, rl_m014_048A0, 140, 50);
    }
    if (rl_m014_04820 >= 90 && rl_m014_048A4 != -1) {
        results_best_stat_draw(1, rl_m014_048A4, 140, 110);
    }
    if (rl_m014_04820 >= 120 && rl_m014_048A8 != -1) {
        results_best_stat_draw(2, rl_m014_048A8, 140, 170);
    }
    if (rl_m014_04820 >= 150) {
        f32 t;
        s32 h;
        s32 m;
        s32 s;

        func_8006FC68(255, 255, 0, 255, 255);
        func_8006FCA8(&D_800FF398, 25, 130, gMenuText[510], 0);
        func_8006FC68(255, 255, 255, 255, 255);
        t = save->time / (f32) 60; /* ((f32) 60: the ROM loads 60.0f again for the minutes) */
        h = (s32) t / 3600;
        t -= h * 3600.0f;
        m = (s32) t / 60;
        t -= m * 60.0f;
        s = t;
        func_800639E8(buf, "%02d:%02d:%02d.%02d", h, m, s, (s32) ((t - s) * 100.0f));
        func_8006FCA8(&D_800FF398, 25, 150, buf, 0);
        if (rl_m014_048B0 != 0 && rl_m014_04824 >= 31) {
            func_8006FC68(255, 255, 0, 255, 255);
            func_8006FCA8(&D_800FF398, 25, 140, gMenuText[508], 0);
        }
    }
    func_80056000(1);
    return 1;
}

extern void menu_item_load(s32 image); /* loads a menu image */
extern s32 D_800A51CC;                /* the text opacity */

/*
 * One of the results screen's three best stats: its title, the stat (the most used weapon's count, its
 * accuracy or its kills) and the weapon's name and image (called from 02CF4) (module m014, 0x03418).
 */
static void results_best_stat_draw(s32 index, s32 weapon, s32 x, s32 y) {
    f32 savedX;
    f32 savedY;
    f32 accuracy;
    s32 imageX;
    s32 imageY;
    char buf[80];
    M014MenuItem *item;
    M014Save *save;

    save = get_settings();
    func_8006FC68(255, 255, 0, 255, 255);
    func_8006FCA8(&D_800FF398, x, y, gMenuText[index + 459], 0);
    func_8006FC68(255, 255, 255, 255, 255);
    switch (index) {
        case 0:
            func_8006FCA8(&D_800FF398, x + 40, y + 30, gMenuText[334], 0);
            func_800639E8(buf, "%d", save->unk4F4[weapon]);
            func_8006FCA8(&D_800FF398, x + 140, y + 30, buf, 1);
            break;
        case 1:
            func_8006FCA8(&D_800FF398, x + 40, y + 30, gMenuText[178], 0);
            if (save->unk474[weapon] == 0) {
                accuracy = 0.0f;
            } else {
                accuracy = ((f32) save->unk4B4[weapon] / (f32) save->unk474[weapon]) * 100.0f;
            }
            func_800639E8(buf, "%.2f%%", &accuracy);
            func_8006FCA8(&D_800FF398, x + 140, y + 30, buf, 1);
            break;
        case 2:
            func_8006FCA8(&D_800FF398, x + 40, y + 30, gMenuText[462], 0);
            func_800639E8(buf, "%d", save->unk474[weapon]);
            func_8006FCA8(&D_800FF398, x + 140, y + 30, buf, 1);
            break;
    }
    func_8006FCA8(&D_800FF398, x + 40, y + 13, gMenuText[weapon + 57], 0);
    if (D_800FF3F8[weapon + 10] == NULL) {
        menu_item_load(weapon + 10);
    }
    D_800FF780[0].scale = 1.0f;
    D_800A51CC = 255;
    savedX = D_800FF780[0].posX;
    savedY = D_800FF780[0].posY;
    imageX = x + 18;
    imageY = y + 24;
    item = &D_800FF780[0];
    func_m006_010D8(&imageX, &imageY);
    item->posX = imageX;
    item->posY = imageY;
    item->image = weapon + 10;
    func_8005A0D0(0);
    item->posX = savedX;
    item->posY = savedY;
    D_800A51CC = 255;
    func_80056000(0);
}

/* What func_8004470C returns, as used here */
typedef struct M014Level {
    /* 0x000 */ u8 pad0[0x102];
    /* 0x102 */ u8 record;
} M014Level;

extern M014Save *get_settings(void);
extern M014Level *func_8004470C(void);
extern s32 game_flag_get(s32 flag);
extern void func_80047EFC(s32 flag, s32 value);
extern void func_80000510(u8 seqID);
extern void func_8004842C(s32 arg0);
extern s8 * N64P D_800FD7B8;

/* .bss, still assembly */
extern s16 rl_m014_04896;
extern s32 rl_m014_048A0;
extern s32 rl_m014_048A4;
extern s32 rl_m014_048A8;
extern s32 rl_m014_048AC;
extern s32 rl_m014_048B0;

/* At the end of a level: finds the best of the stats and updates the level's record */
void func_m014_037F4(void) {
    M014Level *level;
    M014Record *rec;
    s32 i;
    s32 changed;
    s32 maxA;
    u32 maxB;
    f32 best;
    f32 ratio;
    s32 sum;
    M014Save *save;

    save = get_settings();
    level = func_8004470C();
    rl_m014_04896 = 1;
    best = 0.0f;
    maxA = 0;
    maxB = 0;
    rl_m014_048A0 = -1;
    rl_m014_048A4 = -1;
    rl_m014_048A8 = -1;
    sum = 0;
    for (i = 0; i < 16; i++) {
        if (maxB < save->unk474[i]) {
            maxB = save->unk474[i];
            rl_m014_048A8 = i;
        }
        if (save->unk4B4[i] != 0) {
            ratio = (f32) save->unk4B4[i] / (f32) save->unk474[i];
            if (best < ratio) {
                best = ratio;
                rl_m014_048A4 = i;
            }
        }
        if (maxA < save->unk4F4[i]) {
            maxA = save->unk4F4[i];
            rl_m014_048A0 = i;
        }
        sum += save->unk4F4[i];
    }
    changed = 0;
    rec = &save->records[level->record];
    if (rec->unk2 < sum) {
        rec->unk2 = sum;
        changed = 1;
    }
    rl_m014_048AC = 0;
    rl_m014_048B0 = 0;
    if (rec->score < save->score) {
        s32 total;
        s32 target;

        rec->score = save->score;
        changed = 1;
        rec->unk1 = save->unk5;
        rec->time = save->time;
        rl_m014_048AC = 1;
        target = 0;
        total = 0;
        for (i = 0; i < 31; i++) {
            target += D_800FD7B8[i];
            total += save->records[i].score;
        }
        if (target == total && !game_flag_get(0x58)) {
            func_80047EFC(0x58, 1);
        }
    } else if (save->time < rec->time && save->score >= rec->score) {
        rec->time = save->time;
        rl_m014_048B0 = 1;
        changed = 1;
    }
    if (changed) {
        func_80000510(0x2A);
        func_8004842C(save->unk3);
    } else {
        func_80000510(0x2A);
    }
}

extern char * N64P * N64P gMenuText; /* the game's texts */
extern s32 func_800706D4(char *text, s32 x, s32 font); /* DKR get_text_width */
extern int func_800639E8(char *buf, char *fmt, ...); /* sprintf */
extern void func_m157_00000(Gfx **dl, u8 shape, s32 x, s32 y, s32 width, s32 height, u32 colour);
extern void func_8006FC54(s32 font);
extern void func_8006FC8C(s32 r, s32 g, s32 b, s32 a);
extern void func_8006FC68(s32 r, s32 g, s32 b, s32 a, s32 opacity);
extern void func_8006FCA8(Gfx **dl, s32 x, s32 y, char *text, s32 flags);
extern char *get_world_name(s32 world);

/* Draws a box with the region's name, its world's name and a numbered line under it */
void func_m014_03AD4(Gfx **dl, s32 region, s32 world, s32 number, s32 alpha) {
    char buf[32];
    char *name;
    s32 width;
    s32 width2;

    name = gMenuText[region + 407];
    width = func_800706D4(name, 2, 1) + 40;
    func_800639E8(buf, "%d %s\n", number, gMenuText[458]);
    width2 = func_800706D4(buf, 2, 1) + 40;
    if (width < width2) {
        width = width2;
    }
    func_m157_00000(dl, 0, 160 - (width >> 1), 51, width, 46, (alpha * 164) >> 8);
    func_8006FC54(2);
    func_8006FC8C(0, 0, 0, 0);
    func_8006FC68(0, 192, 192, 255, alpha);
    func_8006FCA8(dl, 159, 61, name, 12);
    func_8006FCA8(dl, 159, 74, get_world_name(world), 12);
    func_8006FC68(192, 192, 192, 255, alpha);
    func_8006FCA8(dl, 159, 87, buf, 12);
}

/* A colour cycle (55130.c's) */
typedef struct M014ColourCycle {
    /* 0x00 */ s32 unk0;
    /* 0x04 */ s32 unk4;
    /* 0x08 */ u8 colour[4];
    /* 0x0C */ void * N64P source;
} M014ColourCycle;

extern void func_m006_0107C(s32 *x, s32 *y);
extern void colour_cycle_init(M014ColourCycle *cycle, s32 assetID);
extern void update_colour_cycle(M014ColourCycle *cycle, s32 updateRate);

/*
 * A bar from (x1, y1) to (x2, y2) in 4-pixel steps, coloured along colour cycle 0x3B, bright up to
 * value / max of its length and dim after (called from 00B30) (module m014, 0x03C68).
 */
static void hud_bar_draw(s32 value, s32 max, s32 x1, s32 y1, s32 x2, s32 y2, s32 alpha) {
    M014Box *b;
    s32 x;
    s32 width;
    s32 split;
    s32 n;
    s32 left;
    s32 range;
    M014ColourCycle cycle;
    M014Box boxes[64];
    UNUSED s32 padB[3];

    n = 0;
    if (max != 0) {
        func_m006_0107C(&x1, &y1);
        func_m006_0107C(&x2, &y2);
        b = boxes;
        width = x2 - x1;
        split = (((x2 - x1) * ((value << 16) / max)) >> 16) + x1;
        /* (one line: IDO schedules by line) */
        range = width; for (x = x1 + 4; x < x2; x += 4) {
            left = x - 2;
            if (x < split) {
                max = 0xFF;
            } else {
                max = 0x30;
            }
            max = (max * alpha) >> 8;
            colour_cycle_init(&cycle, 0x3B);
            update_colour_cycle(&cycle, (func_80005064(60) * (left - x1)) / range);
            b->x1 = left;
            b->y1 = y1;
            b->x2 = x;
            b->y2 = y2;
            b->colour = ((cycle.colour[2] << 8) | ((cycle.colour[1] << 16) | (cycle.colour[0] << 24))) | max;
            b++;
            n++;
        }
        menu_fill_boxes(&D_800FF398, n, boxes, 0);
    }
}

INCLUDE_ASM("asm/nonmatchings/modules/m014", data);

/* (.rodata: C, and the assembly functions' own from ro/) */

INCLUDE_ASM("asm/nonmatchings/modules/m014", bss);

