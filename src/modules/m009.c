/*
 * Runlink module 9: a front-end map screen (still mostly assembly).
 * Family: menus and screens (docs/runlink.md, "Module families").
 */
#include "module.h"
#include "gfx.h"

/* the .rodata strings the data refers to (first in .rodata) */
INCLUDE_ASM("asm/nonmatchings/modules/m009/ro", rodata);

extern void menu_assetgroup_free(void *images); /* frees a list of loaded images */

extern void menu_assetgroup_load(void *images); /* loads a list of images */
extern void menu_assetgroup_reset(void *images);
extern void runlink_module_release(s32 module); /* unloads a runlink module */
extern void func_m005_00010(void);
extern s32 D_800FECCC;

/* A world's icon on the map (size 0x30) */
typedef struct M009Icon {
    /* 0x00 */ s16 image;     /* its D_800FF3F8 texture */
    /* 0x02 */ s16 glowImage; /* -1: none */
    /* 0x04 */ u8 radius;
    /* 0x05 */ u8 pad5;
    /* 0x06 */ s16 x;
    /* 0x08 */ s16 y;
    /* 0x0A */ s8 frameTime;  /* the frames between steps of the model's texture scroll (02978) */
    /* 0x0B */ u8 padB;
    /* 0x0C */ s16 scrollU;   /* that step */
    /* 0x0E */ s16 scrollV;
    /* 0x10 */ s16 glowScrollU; /* the glow's scroll, per frame */
    /* 0x12 */ s16 glowScrollV;
    /* 0x14 */ u8 pad14[0x18 - 0x14];
    /* 0x18 */ s8 parent;        /* -1: none; else the world model this one circles (00690) */
    /* 0x19 */ u8 pad19[0x1C - 0x19];
    /* 0x1C */ f32 orbitScaleZ;  /* the circle's depth, relative to its radius */
    /* 0x20 */ s16 orbitYaw;     /* the circle's rotation */
    /* 0x22 */ s16 unk22;        /* the model's starting unk4D6 */
    /* 0x24 */ s16 unk24;        /* and unk4D8 */
    /* 0x26 */ s16 orbitSpeed;   /* per frame */
    /* 0x28 */ s16 orbitRadius;
    /* 0x2A */ s16 unk2A;        /* added to the model's unk4D6 each update */
    /* 0x2C */ s16 unk2C;        /* and to unk4D8 */
    /* 0x2E */ u8 pad2E[0x30 - 0x2E];
} M009Icon;

#ifdef NON_MATCHING
static void func_m009_03D0C(M009Icon *icon);
#define rl_m009_03D0C func_m009_03D0C
#else
extern void rl_m009_03D0C(M009Icon *icon);
#endif

/* The module's .data (still assembly) */
extern u8 rl_m009_043F8[];
extern u8 rl_m009_04400[]; /* the map's icons */
extern u8 rl_m009_04424[];
extern M009Icon rl_m009_0448C[11];
extern s32 rl_m009_04908;

/* A menu item (D_800FF780, size 0x20), as used here */
typedef struct M009MenuItem {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 y;
    /* 0x04 */ s16 z;
    /* 0x06 */ s16 object; /* its D_800FF3F8 object */
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 posX;
    /* 0x10 */ f32 posY;
    /* 0x14 */ u8 pad14[0x1C - 0x14];
    /* 0x1C */ s8 model;
    /* 0x1D */ u8 pad1D[0x20 - 0x1D];
} M009MenuItem;

/* A place on the map (size 0xC; a kind of 0xFF ends the list) */
typedef struct M009Place {
    /* 0x0 */ u8 kind;  /* 0: a world model, else a menu item */
    /* 0x1 */ u8 index;
    /* 0x2 */ u8 world;
    /* 0x3 */ u8 shown; /* set each frame by 00690: the character can go there */
    /* 0x4 */ f32 scale; /* the map's scale there */
    /* 0x8 */ s16 unk8; /* the map's rl_m009_097BC heads for it there */
    /* 0xA */ u8 padA[0xC - 0xA];
} M009Place;

/* A world model drawn on the map (size 0x4E0): a disc of 23 triangles around vertex 0, and a second
   one for its glow */
typedef struct M009Model {
    /* 0x000 */ Triangle tris[23];
    /* 0x170 */ Vertex verts[24];
    /* 0x260 */ Triangle glowTris[23];
    /* 0x3D0 */ Vertex glowVerts[24];
    /* 0x4C0 */ u8 * N64P tex; /* (its first byte: the texture's size) */
    /* 0x4C4 */ u8 * N64P glowTex;
    /* 0x4C8 */ M009Icon * N64P icon;
    /* 0x4CC */ s16 x;
    /* 0x4CE */ s16 y;
    /* 0x4D0 */ s16 depth; /* the drawing order (deepest first) and the model's shrink */
    /* 0x4D2 */ s16 unk4D2;
    /* 0x4D4 */ s16 orbitAngle;
    /* 0x4D6 */ s16 unk4D6;
    /* 0x4D8 */ s16 unk4D8;
    /* 0x4DA */ u8 shown;
    /* 0x4DB */ u8 pad4DB[0x4E0 - 0x4DB];
} M009Model;

/* The game's save data, as used here */
typedef struct M009Character {
    /* 0x00 */ u16 flags; /* >> 5: the level the character is in */
    /* 0x02 */ u8 pad2[0x66 - 0x2];
    /* 0x66 */ u16 unk66;
    /* 0x68 */ u8 pad68[0x76 - 0x68];
} M009Character;
typedef struct M009Save {
    /* 0x000 */ u8 unk0; /* the low two bits: the character */
    /* 0x001 */ u8 pad1[0x1C0 - 0x1];
    /* 0x1C0 */ u16 unk1C0;
    /* 0x1C2 */ u8 pad1C2[0x1D0 - 0x1C2];
    /* 0x1D0 */ M009Character characters[2];
} M009Save;

extern M009MenuItem D_800FF780[];
extern Object *D_800FF3F8[]; /* the menu's objects */
extern M009Save *get_settings(void);
extern s32 leveltable_world(s32 level);
extern s32 game_flag_get(s32 flag);
extern s32 runlink_module_loaded(s32 module);
extern void func_m005_0004C(s32 count, s32 sizeX, s32 sizeY, s32 sizeZ, u32 colourFrom, u32 colourTo, s32 fade);
extern s32 D_m019_013D8;
static void map_place_pick(s32 index);
static void map_tex_frames_set(Object *obj, s32 frame, s32 frames);

extern u8 rl_m009_0441C[];
extern M009Place rl_m009_0469C[];
extern s32 rl_m009_0490C; /* the place picked */
extern s32 rl_m009_04914; /* the character picked */

/* The module's .bss (still assembly) */
extern M009Model rl_m009_04990[];
extern f32 rl_m009_09790; /* the map's scroll */
extern f32 rl_m009_09794;
extern f32 rl_m009_09798;
extern f32 rl_m009_0979C;
extern f32 rl_m009_097A0; /* where the map heads for */
extern f32 rl_m009_097A4;
extern s32 rl_m009_097A8; /* the time it takes */
extern f32 rl_m009_097AC; /* the map's scale */
extern s32 rl_m009_097B0;
extern s32 rl_m009_097B4;
extern s32 rl_m009_097B8;
extern s32 rl_m009_097BC;
extern s32 rl_m009_097C0;
extern s32 rl_m009_097C4; /* the player */
extern s32 rl_m009_097C8;

/* Sets the map screen up (once): its images, icons and fade, the place the map starts at and the place of
   the character picked */
void func_m009_00000(s32 mode) {
    M009Place *p;
    s32 i;
    s32 world;
    s32 found;
    M009Save *save;
    M009Icon *icon;
    Object *obj;

    if (rl_m009_04908 == 0) {
        if ((rl_m009_097C0 = mode) == 1) {
            rl_m009_097C4 = D_m019_013D8;
        } else {
            rl_m009_097C4 = 0;
        }
        D_800FECCC = 1;
        menu_assetgroup_load(rl_m009_043F8);
        menu_assetgroup_load(rl_m009_04400);
        menu_assetgroup_reset(rl_m009_0441C);
        menu_assetgroup_reset(rl_m009_04424);
        obj = D_800FF3F8[106];
        obj->modelIndex = 0;
        rl_m009_09790 = 0.0f;
        rl_m009_09794 = 0.0f;
        rl_m009_097B4 = 0;
        icon = rl_m009_0448C;
        for (i = 0; i < 11; i++, icon++) {
            rl_m009_03D0C(icon);
        }
        if (runlink_module_loaded(5)) {
            rl_m009_097B0 = 0;
        } else {
            rl_m009_097B0 = 1;
        }
        func_m005_0004C(800, 400, 400, 300, -1, 0xFF, 300);
        rl_m009_097A8 = 0;
        rl_m009_0490C = 0;
        if (rl_m009_0469C[rl_m009_0490C].kind == 0) {
            rl_m009_09798 = rl_m009_04990[rl_m009_0469C[rl_m009_0490C].index].x << 8;
            rl_m009_0979C = rl_m009_04990[rl_m009_0469C[rl_m009_0490C].index].y << 8;
        } else {
            rl_m009_09798 = D_800FF780[rl_m009_0469C[rl_m009_0490C].index].posX * 256.0f;
            rl_m009_0979C = D_800FF780[rl_m009_0469C[rl_m009_0490C].index].posY * 256.0f;
        }
        rl_m009_097A0 = rl_m009_09798;
        rl_m009_097A4 = rl_m009_0979C;
        rl_m009_097AC = rl_m009_0469C[rl_m009_0490C].scale;
        rl_m009_097BC = rl_m009_0469C[rl_m009_0490C].unk8;
        rl_m009_097B8 = 0;
        save = get_settings();
        if (game_flag_get(0)) {
            save->unk1C0 |= 0x40;
        }
        if (game_flag_get(2)) {
            save->characters[1].unk66 |= 0x200;
        }
        rl_m009_04914 = save->unk0 & 3;
        map_tex_frames_set(D_800FF3F8[72], rl_m009_04914 << 8, 3);
        rl_m009_04908 = 1;
        world = leveltable_world((u32) save->characters[rl_m009_04914].flags >> 5);
        p = rl_m009_0469C;
        found = 0;
        i = 0;
        while (p->kind != 0xFF && !found) {
            if (world == p->world) {
                found = 1;
                map_place_pick(i);
                rl_m009_09798 = rl_m009_097A0;
                rl_m009_0979C = rl_m009_097A4;
                rl_m009_09790 = rl_m009_09798;
                rl_m009_09794 = rl_m009_0979C - 120.0f;
            } else {
                i++;
                p++;
            }
        }
        rl_m009_097C8 = 0;
    }
}

void func_m009_003A8(void) {
    func_m005_00010();
    if (rl_m009_097B0) {
        runlink_module_release(5);
    }
    menu_assetgroup_free(rl_m009_043F8);
    menu_assetgroup_free(rl_m009_04400);
    D_800FECCC = 0;
    rl_m009_04908 = 0;
}

void func_m009_00408(void) {
    s32 i;
    M009Icon *icon;

    menu_assetgroup_load(rl_m009_04400);
    menu_assetgroup_reset(rl_m009_04424);
    rl_m009_097B4 = 0;
    icon = rl_m009_0448C;
    for (i = 0; i < 11; i++, icon++) {
        rl_m009_03D0C(icon);
    }
}

extern Gfx *D_800FF398;
extern void *D_800FF39C;
extern void func_80040D64(Gfx **dl, void *mtx);
#ifdef NON_MATCHING
static void func_m009_02978(M009Model *model, s32 updateRate);
#else
extern void rl_m009_02978(M009Model *model, s32 updateRate); /* the static at 02978 (still assembly) */
#define func_m009_02978 rl_m009_02978
#endif
static void map_world_model_draw(M009Model *model);
static void map_item_draw(s32 index);

/* Draws the icon of a world on the map at (x, y) */
void func_m009_00478(s32 world, s32 x, s32 y, s32 updateRate) {
    M009Place *p;
    s32 found;
    M009Model *model;

    rl_m009_09790 = 0.0f;
    p = rl_m009_0469C;
    rl_m009_09794 = 0.0f;
    found = 0;
    if (p->kind != 0xFF) {
        do {
            if (world == p->world) {
                found = 1;
                if (p->kind == 0) {
                    model = &rl_m009_04990[p->index];
                    model->x = x;
                    model->y = y;
                    func_80040D64(&D_800FF398, &D_800FF39C);
                    func_m009_02978(model, updateRate);
                    map_world_model_draw(model);
                } else {
                    D_800FF780[p->index].posX = x;
                    D_800FF780[p->index].posY = y;
                    D_800FF780[16].x += updateRate * 256;
                    D_800FF780[17].x += updateRate << 7;
                    D_800FF780[44].x += updateRate << 7;
                    D_800FF780[18].x -= updateRate * 160;
                    D_800FF780[14].x += updateRate << 8;
                    D_800FF780[20].x += updateRate << 8;
                    D_800FF780[43].x += updateRate << 8;
                    D_800FF780[43].y += updateRate << 5;
                    D_800FF780[15].x += updateRate << 8;
                    map_item_draw(p->index);
                }
            }
            p++;
        } while (p->kind != 0xFF && !found);
    }
}

void func_m009_0066C(void) {
    menu_assetgroup_free(rl_m009_04400);
}

#ifdef NON_MATCHING
/* A character's record in the saved settings (0x76 bytes each, from get_settings() + 0x15C; m018's
   char_record_lookup gives the same records) */
typedef struct M009Record {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ u16 unk4;   /* the low five bits: passed to func_80046334 with the level */
    /* 0x06 */ u8 pad6[0x64 - 0x6];
    /* 0x64 */ u16 worlds; /* a bit per world the character can go to */
    /* 0x66 */ u8 pad66[0x71 - 0x66];
    /* 0x71 */ u8 world;   /* the world the character is in */
    /* 0x72 */ u8 pad72[0x74 - 0x72];
    /* 0x74 */ u16 level;  /* >> 5: the level the character is at */
} M009Record;
#define M009_RECORDS(save) ((M009Record *) ((u8 *) (save) + 0x15C))

/* A path between two places on the map (0x14 bytes; a `from` of 0xFF ends the list) */
typedef struct M009Link {
    /* 0x00 */ u8 from;
    /* 0x01 */ u8 to;
    /* 0x02 */ u8 dirTo;          /* the stick direction from `from` to `to`: 0 left, 1 right, 2 up, 3 down */
    /* 0x03 */ u8 dirBack;        /* and from `to` back */
    /* 0x04 */ s16 points[4][2];  /* the line drawn (x, y); a third or fourth x of -1: no more points */
} M009Link;

/* What render_ortho_triangle_image draws an image with (m018's M018Sprite) */
typedef struct M009Sprite {
    /* 0x00 */ ObjectTransform trans;
    /* 0x18 */ u8 pad18[0x28 - 0x18];
    /* 0x28 */ f32 unk28;
} M009Sprite;

extern u8 rl_m009_043A0[];         /* .data: the two triangles of a place's marker */
extern s8 rl_m009_043C0[8];        /* the marker's four vertices: x offset, and y times the height step */
extern s16 rl_m009_04438[];        /* the map's dots: x, y pairs ending at an x of -1 */
extern s16 rl_m009_0475C[];        /* per world (4 halfwords): the world, then each character's level there */
extern M009Link rl_m009_047DC[];   /* the paths */
extern s32 rl_m009_04910;
extern s8 D_800FF3D8[];            /* the stick's x moves this frame, per player */
extern s8 D_800FF3DC[];            /* and its y moves */
extern u8 D_800A5068;              /* every place open (a cheat) */
extern u8 D_800A4FC0;
extern void *D_800FF3A0;
extern u16 func_80043510(s32 player); /* the buttons pressed */
extern void func_80000F2C(void);        /* stops the music */
extern void settings_clear_stats(void);
extern s32 leveltable_region(s32 level);
extern void func_80046334(s32 *level, s32 *arg1, s32 *arg2);
extern void func_m019_00324(s32 level, s32 character, s32 arg2, s32 arg3);
extern void func_m019_001B0(s32 screen);
extern void level_goto(s32 level, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5);
extern void func_8004DFC4(Gfx **dl, void *mtx, s32 arg2); /* draws the background */
extern void func_m038_00000(void);
extern void func_80055B80(Gfx **dl);
extern void func_80055C00(Gfx **dl, void *tex, s32 flags, s32 arg3); /* loads a texture */
extern void set_active_camera(s32 camera);
extern void viewport_apply(Gfx **dl, void *mtx);
extern void func_8003F7F4(f32 fov, s32 arg1); /* sets the field of view */
extern void func_80040E64(Gfx **dl, void *mtx);
extern void render_ortho_triangle_image(Gfx **dl, void *mtx, void *vtx, M009Sprite *sprite, void *tex, s32 arg5,
                                        u8 alpha);
extern void func_m005_0050C(Gfx **dl, f32 focal);
extern void func_m005_00434(f32 velX, f32 velY, f32 velZ, s32 updateRate);
extern void func_800496B0(s32 count, s16 *rotation, f32 *in, f32 *out); /* DKR: vec3f_rotate */
extern s32 fb_mode(void);
extern void func_8006FC54(s32 font);
extern void func_8006FC68(s32 r, s32 g, s32 b, s32 a, s32 opacity);
extern void func_8006FCA8(Gfx **dl, s32 x, s32 y, char *text, s32 flags);
extern int func_800639E8(char *buf, char *fmt, ...); /* sprintf */
extern char *get_world_name(s32 world);
extern void zbuffer_clear_rect(Gfx **dl, u32 width, u32 height, s32 ulx, s32 uly, s32 lrx, s32 lry);
extern void cam_fov_scale_set(f32 x, f32 y);
extern void func_8005A0D0(s32 item); /* draws a menu item */
void func_m009_02FB0(s16 x1, s16 y1, s16 x2, s16 y2);
void func_m009_0343C(s32 updateRate);
void func_m009_039F0(void);

/* A world's bit in a record's worlds (the assembly's plain sllv; the worlds in the place table are below 16,
   so the shift stays in range) */
#define M009_BIT(n) (1 << (n))

/* Display-list addresses are 32-bit words. The pointer goes through size_t (pointer-sized on every build: 32 bits
   under IDO, the host's own width on a port build) before it is narrowed, so one spelling serves both compilers and
   no pointer is cast straight to a narrower integer. */
#define M009_ADDR(p) ((u32) (size_t) (p))

/*
 * NON_MATCHING: a first body, written from the ROM's assembly and checked against it by simulation.
 * The map screen's update and draw, each frame:
 * - With the A button (0x8000), a character that can go to the place picked goes there: to the level it is at
 *   in that world if it is in it (when picking a character), else to its level for that world from the table
 *   at 0475C.
 * - The stick moves along a path to the next open place (a sound either way).
 * - The map's scroll, scale and height step ease towards the place picked.
 * - It draws the background, the map's dots, the menu items of the open places, the world models (circling
 *   their parents, sorted deepest first), a grid, the paths, each open place's marker, and the places' names
 *   and positions, then the character carousel (0343C) and the menu items over the map.
 * - B (0x4000) when picking a character leaves the screen.
 */
void func_m009_00690(s32 updateRate) {
    M009Save *save;
    M009Record *rec;
    M009Place *place;
    M009Link *link;
    M009Model *model;
    M009Model **p;
    M009Icon *icon;
    M009MenuItem *item;
    Gfx *gfx;
    UNUSED Vertex *v; /* (unused now; keeps its frame word) */
    s16 *dot;
    s16 *entry;
    M009Sprite sprite;
    M009Model *sorted[11];
    s16 rotation[3];
    f32 offset[3];
    char buf[32];
    f32 oldX;
    f32 oldY;
    f32 scale;
    s32 left;
    s32 right;
    s32 up;
    s32 down;
    s32 level;
    s32 sub;
    s32 sub2;
    s32 world;
    s32 character;
    s32 found;
    s32 next;
    s32 shown;
    s32 swapped;
    s32 i;
    s32 k;
    s32 x;
    s32 y;
    s32 x1;
    s32 y1;
    s32 x2;
    s32 y2;
    s32 x3;
    s32 y3;
    s32 d;

    left = right = up = down = FALSE;
    if (rl_m009_04908 == 0) {
        return;
    }
    save = get_settings();
    func_8000E4D0(0);

    /* A: go to the place picked */
    if ((func_80043510(rl_m009_097C4) & 0x8000) && rl_m009_097C8 == 0) {
        rec = &M009_RECORDS(save)[rl_m009_04914];
        if ((M009_BIT(rl_m009_0469C[rl_m009_0490C].world) & rec->worlds) || D_800A5068 != 0) {
            level = -1;
            func_80001248(0x16D, NULL);
            world = rl_m009_0469C[rl_m009_0490C].world;
            if (rec->world == world) {
                func_80000F2C();
                settings_clear_stats();
                world = rl_m009_0469C[rl_m009_0490C].world;
            }
            if (rec->world == world && rl_m009_097C0 == 1) {
                level = rec->level >> 5;
                sub = rec->level & 0x1F;
            } else if (level == -1) {
                entry = rl_m009_0475C;
                /* JFG: an s16 compared with 0xFFFF, so the end mark never matches (the ROM's compare too): the
                   table must hold the world */
                if (entry[0] != 0xFFFF) {
                    do {
                        if (entry[0] == world) {
                            sub = 0;
                            level = entry[1 + rl_m009_04914];
                        } else {
                            entry += 4;
                        }
                    } while (level == -1 && entry[0] != 0xFFFF);
                }
            }
            if (level != -1) {
                if (leveltable_region(level) != 0 || level != rec->level >> 5) {
                    rec->unk4 &= 0xFFE0;
                }
                sub2 = rec->unk4 & 0x1F;
                func_80046334(&level, &sub, &sub2);
                rec->unk4 = (sub2 & 0x1F) | (rec->unk4 & 0xFFE0);
                if (rl_m009_097C0 == 1) {
                    character = rl_m009_04914;
                    if ((character & 3) == 3) {
                        character = D_800A4FC0;
                        rl_m009_04914 = character;
                    }
                    func_m019_00324(level, character, sub, 0x10);
                } else {
                    level_goto(level, rl_m009_04914, 0, 0x10, 1, 0);
                }
            }
        }
    }

    oldX = rl_m009_09790;
    oldY = rl_m009_09794;
    func_8004DFC4(&D_800FF398, &D_800FF39C, 0);
    func_m038_00000();
    func_80055B80(&D_800FF398);
    gfx = D_800FF398++;
    gfx->words.w0 = 0xBC000002;
    gfx->words.w1 = 0;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xB6000000;
    gfx->words.w1 = 0x1001;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xF8000000;
    gfx->words.w1 = 0xFFFFFFFF;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xBC000008;
    gfx->words.w1 = 0x64009867;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xE7000000;
    gfx->words.w1 = 0;
    set_active_camera(0);
    viewport_apply(&D_800FF398, NULL);
    func_8003F7F4(52.0f, 1);

    /* The stick */
    if (rl_m009_097C8 == 0) {
        if (D_800FF3D8[rl_m009_097C4] < -32) {
            left = TRUE;
        } else if (D_800FF3D8[rl_m009_097C4] > 32) {
            right = TRUE;
        }
        if (D_800FF3DC[rl_m009_097C4] < -32) {
            down = TRUE;
        } else if (D_800FF3DC[rl_m009_097C4] > 32) {
            up = TRUE;
        }
    }
    if (rl_m009_097A8 == 0) {
        link = rl_m009_047DC;
        found = FALSE;
        if (link->from != 0xFF) {
            do {
                if (rl_m009_0490C == link->from && rl_m009_0469C[link->to].shown &&
                    rl_m009_0469C[link->from].shown &&
                    ((left && link->dirTo == 0) || (right && link->dirTo == 1) || (down && link->dirTo == 3) ||
                     (up && link->dirTo == 2))) {
                    next = link->to;
                    found = TRUE;
                } else if (rl_m009_0490C == link->to && rl_m009_0469C[link->to].shown &&
                           rl_m009_0469C[link->from].shown &&
                           ((left && link->dirBack == 0) || (right && link->dirBack == 1) ||
                            (down && link->dirBack == 3) || (up && link->dirBack == 2))) {
                    next = link->from;
                    found = TRUE;
                }
                link++;
            } while (link->from != 0xFF && !found);
        }
        if (found) {
            func_80001248(0x16B, NULL);
            map_place_pick(next);
        } else if (left || right || up || down) {
            func_80001248(0x16E, NULL);
        }
    }

    /* The map eases towards the place picked */
    if (rl_m009_097A8 != 0) {
        rl_m009_097A8 -= updateRate;
        if (rl_m009_097A8 < 0) {
            rl_m009_097A8 = 0;
        }
    } else {
        for (i = 0; i < updateRate; i++) {
            rl_m009_09790 += (rl_m009_09798 - rl_m009_09790) * 0.125f;
            rl_m009_09794 += ((rl_m009_0979C - 120.0f) - rl_m009_09794) * 0.125f;
            rl_m009_097AC += (rl_m009_0469C[rl_m009_0490C].scale - rl_m009_097AC) * 0.1f;
        }
    }
    for (i = 0; i < updateRate; i++) {
        rl_m009_097BC += (rl_m009_0469C[rl_m009_0490C].unk8 - rl_m009_097BC) >> 3;
        rl_m009_0979C += (rl_m009_097A4 - rl_m009_0979C) * 0.125f;
        rl_m009_09798 += (rl_m009_097A0 - rl_m009_09798) * 0.125f;
    }

    /* The map's dots */
    func_80040E64(&D_800FF398, &D_800FF39C);
    sprite.trans.rotation.z_rotation = 0;
    sprite.trans.rotation.x_rotation = 0;
    sprite.trans.rotation.y_rotation = 0;
    sprite.trans.z_position = 0.0f;
    sprite.unk28 = 0.0f;
    sprite.trans.scale = 0.5f;
    func_80055B80(&D_800FF398);
    gfx = D_800FF398++;
    gfx->words.w0 = 0xE7000000;
    gfx->words.w1 = 0;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xFA000000;
    gfx->words.w1 = 0xFFFFFFFF;
    dot = rl_m009_04438;
    if (dot[0] != -1) {
        do {
            sprite.trans.x_position = dot[0] - rl_m009_09790 * 0.75f;
            sprite.trans.y_position = 120.0f - (dot[1] - rl_m009_09794 * 0.75f);
            dot += 2;
            render_ortho_triangle_image(&D_800FF398, &D_800FF39C, &D_800FF3A0, &sprite, D_800FF3F8[66], 5, 0xFF);
        } while (dot[0] != -1);
    }
    func_m005_0050C(&D_800FF398, 256.0f);
    func_80040E64(&D_800FF398, &D_800FF39C);

    /* Which places are open; the open menu items */
    place = rl_m009_0469C;
    if (place->kind != 0xFF) {
        do {
            if ((M009_BIT(place->world) & M009_RECORDS(save)[rl_m009_04914].worlds) || D_800A5068 != 0) {
                place->shown = 1;
            } else {
                place->shown = 0;
            }
            if (place->world == 1 && game_flag_get(0x5D)) {
                place->shown = 0;
            }
            if (place->kind == 1 && place->shown) {
                map_item_draw(place->index);
            }
            place++;
        } while (place->kind != 0xFF);
    }

    /* The world models: those with a parent circle it */
    func_80055B80(&D_800FF398);
    model = rl_m009_04990;
    p = sorted;
    i = 0;
    do {
        icon = model->icon;
        shown = FALSE;
        if (icon->parent != -1) {
            offset[0] = func_80049C34(model->orbitAngle) * icon->orbitRadius;
            offset[1] = 0.0f;
            offset[2] = func_80049C30(model->orbitAngle) * icon->orbitRadius * icon->orbitScaleZ;
            rotation[0] = icon->orbitYaw;
            rotation[1] = model->unk4D6;
            rotation[2] = model->unk4D8;
            func_800496B0(1, rotation, offset, offset);
            model->x = (s32) (rl_m009_04990[icon->parent].x + offset[0]);
            model->y = (s32) (rl_m009_04990[icon->parent].y + offset[1]);
            model->depth = (s32) (rl_m009_04990[icon->parent].depth + offset[2]);
            model->orbitAngle += icon->orbitSpeed * updateRate;
            model->unk4D6 += icon->unk2A;
            model->unk4D8 += icon->unk2C;
        }
        *p = model;
        k = (icon->parent != -1) ? icon->parent : i;
        i++;
        place = rl_m009_0469C;
        if (place->kind != 0xFF) {
            do {
                if (place->kind == 0 && k == place->index &&
                    (M009_BIT(place->world) & M009_RECORDS(save)[rl_m009_04914].worlds)) {
                    shown = TRUE;
                }
                place++;
            } while (!shown && place->kind != 0xFF);
        }
        if (D_800A5068 != 0) {
            shown = TRUE;
        }
        p++;
        model->shown = shown;
        model++;
    } while (i != 11);
    do {
        swapped = FALSE;
        for (p = sorted; p < &sorted[10]; p++) {
            if (p[0]->depth < p[1]->depth) {
                model = p[0];
                p[0] = p[1];
                p[1] = model;
                swapped = TRUE;
            }
        }
    } while (swapped);
    sprite.trans.scale = 1.0f;
    sprite.unk28 = 0.0f;
    for (p = sorted; p < &sorted[11]; p++) {
        model = *p;
        func_m009_02978(model, updateRate);
        if (model->shown) {
            func_80040D64(&D_800FF398, &D_800FF39C);
            map_world_model_draw(model);
        }
    }

    /* A grid of 50-pixel squares, scrolled at 1.5 times the map */
    gfx = D_800FF398++;
    gfx->words.w0 = 0xE7000000;
    gfx->words.w1 = 0;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xBA001402;
    gfx->words.w1 = 0;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xFCFFFFFF;
    gfx->words.w1 = 0xFFFDF6FB;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xFA000000;
    gfx->words.w1 = 0x00400080;
    for (x = -150; x < 1100; x += 50) {
        x1 = x - (s32) (rl_m009_09790 * 1.5f);
        x2 = x1 + 50;
        if (x1 < 320 && x2 > 0) {
            for (y = -100; y != 1150; y += 50) {
                y1 = (s32) (y - rl_m009_09794 * 1.5f);
                y2 = y1 + 50;
                if (y1 < 240 && y2 > 0) {
                    func_m009_02FB0(x1, y1, x2, y1);
                    func_m009_02FB0(x1, y1, x1, y2);
                }
            }
        }
    }

    /* The paths between open places */
    func_80055B80(&D_800FF398);
    gfx = D_800FF398++;
    gfx->words.w0 = 0xBA001402;
    gfx->words.w1 = 0;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xFCFFFFFF;
    gfx->words.w1 = 0xFFFDF6FB;
    gfx = D_800FF398++;
    gfx->words.w0 = 0xFA000000;
    gfx->words.w1 = 0x00FF0080;
    if (fb_mode() & 1) {
        scale = 0.75f;
    } else {
        scale = 1.0f;
    }
    link = rl_m009_047DC;
    if (link->from != 0xFF) {
        do {
            if (rl_m009_0469C[link->from].shown && rl_m009_0469C[link->to].shown) {
                x = (s32) (rl_m009_09790 * scale);
                x1 = (s32) (link->points[0][0] * scale) - x + 160;
                y = (s32) rl_m009_09794;
                y1 = link->points[0][1] - y;
                x2 = (s32) (link->points[1][0] * scale) - x + 160;
                y2 = link->points[1][1] - y;
                func_m009_02FB0(x1, y1, x2, y2);
                if (link->points[2][0] != -1) {
                    x3 = (s32) (link->points[2][0] * scale) - (s32) (rl_m009_09790 * scale) + 160;
                    y3 = link->points[2][1] - (s32) rl_m009_09794;
                    func_m009_02FB0(x2, y2, x3, y3);
                    if (link->points[3][0] != -1) {
                        x1 = (s32) (link->points[3][0] * scale) - (s32) (rl_m009_09790 * scale) + 160;
                        y1 = link->points[3][1] - (s32) rl_m009_09794;
                        func_m009_02FB0(x3, y3, x1, y1);
                    }
                }
            }
            link++;
        } while (link->from != 0xFF);
    }

    /* Each open place's marker, raised or lowered by its height step */
    func_80055C00(&D_800FF398, NULL, 0, 0);
    func_80040D64(&D_800FF398, &D_800FF39C);
    gfx = D_800FF398++;
    gfx->words.w0 = 0xFA000000;
    gfx->words.w1 = 0xFFFFFFFF;
    place = rl_m009_0469C;
    if (place->kind != 0xFF) {
        do {
            if (place->shown) {
                if (place->kind == 0) {
                    model = &rl_m009_04990[place->index];
                    x = model->x - (s32) rl_m009_09790;
                    y = (120 - model->y) + (s32) rl_m009_09794;
                } else {
                    item = &D_800FF780[place->index];
                    x = (s32) (item->posX - (f32) (s32) rl_m009_09790);
                    y = (s32) (120.0f - (item->posY - (f32) (s32) rl_m009_09794));
                }
                x -= 30;
                d = place->unk8 - rl_m009_097BC;
                if (d > 5000) {
                    d = 5000;
                }
                if (d < -5000) {
                    d = -5000;
                }
                d >>= 8;
                if (d < 2) {
                    if (d > 0) {
                        d = 2;
                    } else if (d >= -1 && d < 0) {
                        d = -2;
                    }
                }
                gfx = D_800FF398++;
                gfx->words.w0 =
                    ((((M009_ADDR(D_800FF3A0) + 0x80000000) & 6) | 0x20) & 0xFF) << 16 | 0x04000000 | 0x30;
                gfx->words.w1 = M009_ADDR(D_800FF3A0) + 0x80000000;
                for (k = 0; k < 4; k++) {
                    /* each field through the global, as the ROM reloads it */
                    ((Vertex *) D_800FF3A0)->x = x - rl_m009_043C0[k * 2];
                    ((Vertex *) D_800FF3A0)->y = rl_m009_043C0[k * 2 + 1] * d + y;
                    ((Vertex *) D_800FF3A0)->z = 0;
                    ((Vertex *) D_800FF3A0)->r = 0;
                    ((Vertex *) D_800FF3A0)->g = 0xA0;
                    ((Vertex *) D_800FF3A0)->b = 0;
                    ((Vertex *) D_800FF3A0)->a = 0xFF;
                    D_800FF3A0 = (Vertex *) D_800FF3A0 + 1;
                }
                gfx = D_800FF398++;
                gfx->words.w0 = 0x05110020;
                gfx->words.w1 = M009_ADDR(rl_m009_043A0) + 0x80000000;
            }
            place++;
        } while (place->kind != 0xFF);
    }

    /* Each place's name and position (the picked one brighter) */
    place = rl_m009_0469C;
    i = 0;
    if (place->kind != 0xFF) {
        do {
            if (place->kind == 0) {
                x = rl_m009_04990[place->index].x;
                y = rl_m009_04990[place->index].y;
            } else {
                x = (s32) D_800FF780[place->index].posX;
                y = (s32) D_800FF780[place->index].posY;
            }
            x = x - (s32) rl_m009_09790 + 160;
            y = (s32) (y - rl_m009_09794);
            func_8006FC54(2);
            if (i == rl_m009_0490C) {
                func_8006FC68(0xFF, 0xFF, 0, 0xFF, 0xFF);
            } else {
                func_8006FC68(0, 0xFF, 0, 0xFF, 0xFF);
            }
            if (place->shown) {
                func_8006FCA8(&D_800FF398, x + 30, y - 15, get_world_name(place->world), 0);
                func_8006FC54(3);
                if (i == rl_m009_0490C) {
                    func_8006FC68(0x62, 0x62, 0, 0xFF, 0xFF);
                } else {
                    func_8006FC68(0, 0x62, 0, 0xFF, 0xFF);
                }
                func_800639E8(buf, "(%03d, %03d)", x - 160, y - 120);
                func_8006FCA8(&D_800FF398, x + 27, y + 6, buf, 0);
                func_800639E8(buf, "%04d", place->unk8 - rl_m009_0469C[rl_m009_0490C].unk8);
                func_8006FCA8(&D_800FF398, x + 27, y + 15, buf, 0);
            }
            place++;
            i++;
        } while (place->kind != 0xFF);
    }

    func_m009_039F0();
    viewport_apply(&D_800FF398, NULL);
    func_80040E64(&D_800FF398, &D_800FF39C);
    func_m009_0343C(updateRate);
    zbuffer_clear_rect(&D_800FF398, 320, 240, 0, 0, 319, 239);
    cam_fov_scale_set(1.0f, 1.0f);
    func_8003F7F4(52.0f, 1);
    func_80040E64(&D_800FF398, &D_800FF39C);
    func_8005A0D0(0x13);
    func_8005A0D0(0x20);
    func_8003F7F4(52.0f, 1);
    func_m005_00434(0.5f - (rl_m009_09790 - oldX), rl_m009_09794 - oldY, 0, updateRate);
    D_800FF780[16].x += updateRate << 8;
    D_800FF780[17].x += updateRate << 7;
    D_800FF780[18].x -= updateRate * 160;
    D_800FF780[14].x += updateRate << 8;
    D_800FF780[44].x += updateRate << 7;
    D_800FF780[15].x += updateRate << 8;
    D_800FF780[20].x += updateRate << 8;
    D_800FF780[43].x += updateRate << 8;
    D_800FF780[43].y += updateRate << 5;

    /* B leaves the character screen */
    if (rl_m009_097C0 == 1 && (func_80043510(rl_m009_097C4) & 0x4000)) {
        func_m019_001B0(1);
        rl_m009_097C8 = 1;
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/modules/m009/ro", func_m009_00690);
#endif

/* Picks map place `index`: the map heads for its world model or menu item (module m009, 0x02880). */
static void map_place_pick(s32 index) {
    M009Place *p;

    rl_m009_0490C = index;
    p = &rl_m009_0469C[index];
    if (p->kind == 0) {
        rl_m009_097A0 = rl_m009_04990[p->index].x;
        rl_m009_097A4 = rl_m009_04990[p->index].y;
    } else {
        rl_m009_097A0 = D_800FF780[p->index].posX;
        rl_m009_097A4 = D_800FF780[p->index].posY;
    }
    if (rl_m009_097A8 == 0) {
        rl_m009_097A8 = 15;
    }
}

/*
 * Scrolls the textures of a world model on the map: the glow's every frame, the disc's a step at a time
 * (each triangle's first UV wraps within the texture, the other two keep their offsets from it)
 */
#ifdef NON_MATCHING
/*
 * Matches (staged): IDO drops a static that only asm calls, so this stays asm until its caller
 * func_m009_00690 is C. Each loop has its own triangle pointer, the first set before the scroll steps.
 */
static void func_m009_02978(M009Model *model, s32 updateRate) {
    s32 i;
    s32 du, dv;
    s32 maskU, maskV;
    s32 u, v;
    s32 du1, dv1, du2, dv2;
    M009Icon *icon;
    Triangle *tri;
    Triangle *tri2;

    icon = model->icon;
    if (model->glowTex != NULL) {
        tri = model->glowTris;
        du = icon->glowScrollU * updateRate;
        dv = icon->glowScrollV * updateRate;
        maskU = (model->glowTex[0] << 5) - 1;
        maskV = (model->glowTex[1] << 5) - 1;
        for (i = 0; i < 23; i++) {
            u = tri->uv[0][0];
            v = tri->uv[0][1];
            du1 = tri->uv[1][0] - u;
            dv1 = tri->uv[1][1] - v;
            du2 = tri->uv[2][0] - u;
            dv2 = tri->uv[2][1] - v;
            u = (u + du) & maskU;
            v = (v + dv) & maskV;
            tri->uv[0][0] = u;
            tri->uv[0][1] = v;
            tri->uv[1][0] = du1 + u;
            tri->uv[1][1] = dv1 + v;
            tri->uv[2][0] = du2 + u;
            tri->uv[2][1] = dv2 + v;
            tri++;
        }
    }
    model->unk4D2 -= updateRate;
    if (model->tex != NULL && model->unk4D2 < 0) {
        model->unk4D2 += icon->frameTime;
        maskU = (model->tex[0] << 5) - 1;
        maskV = (model->tex[1] << 5) - 1;
        du = icon->scrollU;
        dv = icon->scrollV;
        tri2 = model->tris;
        for (i = 0; i < 23; i++) {
            u = tri2->uv[0][0];
            v = tri2->uv[0][1];
            du1 = tri2->uv[1][0] - u;
            dv1 = tri2->uv[1][1] - v;
            du2 = tri2->uv[2][0] - u;
            dv2 = tri2->uv[2][1] - v;
            u = (u + du) & maskU;
            v = (v + dv) & maskV;
            tri2->uv[0][0] = u;
            tri2->uv[0][1] = v;
            tri2->uv[1][0] = du1 + u;
            tri2->uv[1][1] = dv1 + v;
            tri2->uv[2][0] = du2 + u;
            tri2->uv[2][1] = dv2 + v;
            tri2++;
        }
    }
}
#else
#undef func_m009_02978
INCLUDE_ASM("asm/nonmatchings/modules/m009", func_m009_02978);
#endif

/* Fills the rectangle between two corners (in any order), clipped to the 320x240 screen (called from 00690) */
void func_m009_02FB0(s16 x1, s16 y1, s16 x2, s16 y2) {
    s32 t;

    if (x2 < x1) {
        t = x1;
        x1 = x2;
        x2 = t;
    }
    if (y2 < y1) {
        t = y1;
        y1 = y2;
        y2 = t;
    }
    if (x2 == x1) {
        x2++;
    }
    y2++;
    if (x1 < 0) {
        x1 = 0;
    }
    if (x2 >= 320) {
        x2 = 319;
    }
    if (y1 < 0) {
        y1 = 0;
    }
    if (y2 >= 240) {
        y2 = 239;
    }
    if (x2 > 0 && x1 < 319 && y2 > 0 && y1 < 239) {
        gDPFillRectangle(D_800FF398++, x1, y1, x2, y2);
    }
}

extern void func_80042134(MtxF *mtx);                          /* identity */
extern void func_80049874(f32 x, f32 y, f32 z, MtxF *mtx);     /* scale */
extern void func_800498E8(f32 x, f32 y, f32 z, MtxF *mtx);     /* translation */
extern void func_80048D84(MtxF *mtx, void *out);               /* to a fixed-point Mtx */
extern void func_80055C00(Gfx **dl, void *tex, s32 flags, s32 arg3); /* loads a texture */

/*
 * Draws a world model on the map: its body and, if it has one, its glowing layer, shrunk by its depth.
 * (Commands: the matrix, 25 vertices, 16 + 7 triangles; then pipe sync and the glow's prim colour.) (module m009, 0x030E8).
 */
static void map_world_model_draw(M009Model *model) {
    u32 *glow = *(u32 **) ((u8 *) model + 0x4C8);
    MtxF mtx;
    f32 scale = 1.0f - (*(s16 *) ((u8 *) model + 0x4D0) * 0.5f) / 60.0f;
    Gfx *g;

    func_80042134(&mtx);
    func_80049874(scale, scale, scale, &mtx);
    func_800498E8(model->x - rl_m009_09790, 120.0f - (model->y - rl_m009_09794), 0.0f, &mtx);
    func_80048D84(&mtx, D_800FF39C);
    g = D_800FF398++;
    g->words.w0 = 0x01000040;
    g->words.w1 = (u32) D_800FF39C + 0x80000000;
    D_800FF39C = (u8 *) D_800FF39C + 0x40;
    {
        Gfx *_g = D_800FF398++;
        u32 v = (u32) model + 0x80000170;

        _g->words.w0 = ((((v & 6) | 0xC0) & 0xFF) << 16) | 0x04000000 | 0xF8;
        _g->words.w1 = v;
    }
    func_80055C00(&D_800FF398, *(void **) ((u8 *) model + 0x4C0), 1, 0);
    { Gfx *_g = D_800FF398++; _g->words.w0 = 0x05F10100; _g->words.w1 = (u32) model + 0x80000000; }
    { Gfx *_g = D_800FF398++; _g->words.w0 = 0x05610070; _g->words.w1 = (u32) model + 0x80000100; }
    if (*(void **) ((u8 *) model + 0x4C4) != NULL) {
        func_80042134(&mtx);
        func_80049874(scale, scale, scale, &mtx);
        func_800498E8(model->x - rl_m009_09790, 120.0f - (model->y - rl_m009_09794), 0.0f, &mtx);
        func_80048D84(&mtx, D_800FF39C);
        g = D_800FF398++;
        g->words.w0 = 0x01000040;
        g->words.w1 = (u32) D_800FF39C + 0x80000000;
        D_800FF39C = (u8 *) D_800FF39C + 0x40;
        {
            Gfx *_g = D_800FF398++;
            u32 v = (u32) model + 0x800003D0;

            _g->words.w0 = ((((v & 6) | 0xC0) & 0xFF) << 16) | 0x04000000 | 0xF8;
            _g->words.w1 = v;
        }
        gDPPipeSync(D_800FF398++);
        func_80055C00(&D_800FF398, *(void **) ((u8 *) model + 0x4C4), 5, 0);
        g = D_800FF398++;
        g->words.w0 = 0xFA000000;
        g->words.w1 = glow[5];
        { Gfx *_g = D_800FF398++; _g->words.w0 = 0x05F10100; _g->words.w1 = (u32) model + 0x80000260; }
        { Gfx *_g = D_800FF398++; _g->words.w0 = 0x05610070; _g->words.w1 = (u32) model + 0x80000360; }
    }
}

extern u16 func_80043510(s32 player); /* the buttons pressed */
extern s32 func_m018_03B44(s32 i, s32 dir); /* the next character along */

extern s32 rl_m009_04910; /* .data (still assembly): the way the characters turn, -1 or 1 */
extern s16 rl_m009_04918; /* frames before the stick is read again */
extern s16 rl_m009_097CC; /* the angle the characters turn to */

/* Turns the character carousel with the stick, and picks the place of the character picked (called from 00690) */
void func_m009_0343C(s32 updateRate) {
    s32 angle;
    s32 start;
    s32 wrap;
    s32 i;
    s32 moved;
    s32 found;
    s32 world;
    UNUSED s32 pad1;
    UNUSED s32 pad2;
    M009Place *p;
    M009MenuItem *item; /* the carousel's menu item */

    if (updateRate < rl_m009_04918) {
        rl_m009_04918 -= updateRate;
    } else {
        rl_m009_04918 = 0;
    }
    moved = FALSE;
    if ((func_80043510(rl_m009_097C4) & 2) && rl_m009_04918 == 0 && rl_m009_097C8 == 0) {
        i = rl_m009_04914;
        rl_m009_04914 = func_m018_03B44(rl_m009_04914, -1);
        if (i != rl_m009_04914) {
            rl_m009_097CC -= 0x8000;
            rl_m009_04910 = -1;
            rl_m009_04918 = 7;
            moved = TRUE;
        }
    } else if ((func_80043510(rl_m009_097C4) & 1) && rl_m009_04918 == 0 && rl_m009_097C8 == 0) {
        i = rl_m009_04914;
        rl_m009_04914 = func_m018_03B44(rl_m009_04914, 1);
        if (i != rl_m009_04914) {
            rl_m009_097CC += 0x8000;
            rl_m009_04910 = 1;
            rl_m009_04918 = 7;
            moved = TRUE;
        }
    }
    if (moved) {
        world = leveltable_world((u32) get_settings()->characters[rl_m009_04914].flags >> 5);
        p = rl_m009_0469C;
        found = FALSE;
        i = 0;
        while (p->kind != 0xFF && !found) {
            if (world == p->world) {
                found = TRUE;
                map_place_pick(i);
            } else {
                i++;
                p++;
            }
        }
    }
    item = &D_800FF780[19];
    angle = item->x;
    i = 0;
    start = angle;
    if (rl_m009_04910 == -1 && angle < rl_m009_097CC) {
        wrap = 1;
        angle += 0x10000;
    } else if (rl_m009_04910 == 1 && rl_m009_097CC < angle) {
        wrap = 2;
        angle -= 0x10000;
    } else {
        wrap = 0;
    }
    for (i = 0; i < updateRate; i++) {
        angle += (rl_m009_097CC - angle) >> 4;
    }
    item->x = angle;
    if (wrap == 1) {
        angle -= 0x10000;
    } else if (wrap == 2) {
        angle += 0x10000;
    }
    if (angle < 0) {
        angle += 0x8000;
    }
    if (start < 0) {
        start += 0x8000;
    }
    if ((rl_m009_04910 == 1 && start <= 0x4000 && angle > 0x4000) ||
        (rl_m009_04910 == -1 && start > 0x4000 && angle <= 0x4000)) {
        map_tex_frames_set(D_800FF3F8[72], rl_m009_04914 << 8, 3);
    }
}

/* A texture of a model, as 037E4 uses it (m135's 02834 is the same function) */
typedef struct M009Texture {
    /* 0x00 */ u8 pad0[0x12];
    /* 0x12 */ u16 frames; /* times 256 */
    /* 0x14 */ u8 pad14[2];
    /* 0x16 */ s16 frameSize;
} M009Texture;

/* A model's texture table entry (8 bytes) */
typedef struct M009ModelTexture {
    /* 0x0 */ M009Texture * N64P texture;
    /* 0x4 */ u8 pad4[4];
} M009ModelTexture;

typedef struct M009Model3D {
    /* 0x00 */ u8 pad0[0x18];
    /* 0x18 */ M009ModelTexture * N64P textures;
    /* 0x1C */ u8 pad1C[0x2C - 0x1C];
    /* 0x2C */ u8 batchCount;
} M009Model3D;

/* A batch's texture animation (8 bytes) */
typedef struct M009TexAnim {
    /* 0x0 */ s16 frame;
    /* 0x2 */ s16 frame2; /* < 0: none */
    /* 0x4 */ u32 flags;  /* the low byte: the texture; 0x10000: set by 037E4 */
} M009TexAnim;

typedef struct M009Instance {
    /* 0x00 */ M009Model3D * N64P model;
    /* 0x04 */ u8 pad4[0xB - 0x4];
    /* 0x0B */ s8 buffer;
    /* 0x0C */ u8 padC[0x74 - 0xC];
    /* 0x74 */ M009TexAnim * N64P texAnims;
    /* 0x78 */ s16 * N64P texOffsets[2];
} M009Instance;

/* Sets the frames of the object's animated textures `frames` long to `frame` (the second one to the
   next frame), and writes each batch's texture offsets (module m009, 0x037E4). */
static void map_tex_frames_set(Object *obj, s32 frame, s32 frames) {
    M009Instance *inst = obj->modelInstances[obj->modelIndex];
    M009Model3D *model = inst->model;
    M009TexAnim *a = inst->texAnims;
    M009Texture *tex;
    s16 *out;
    s32 i;
    s32 idx;

    frames <<= 8;
    if (a == NULL) {
        return;
    }
    out = inst->texOffsets[inst->buffer];
    for (i = 0; i < model->batchCount; i++) {
        idx = a->flags & 0xFF;
        tex = model->textures[idx].texture;
        if ((a->flags & 0x10000) && frames == tex->frames) {
            a->frame = frame;
            if (a->frame2 >= 0) {
                frame += 0x100;
                if (frame >= tex->frames) {
                    frame -= 0x100;
                }
                a->frame2 = frame;
            }
        }
        if (a->frame2 >= 0) {
            *out++ = (a->frame2 >> 8) * tex->frameSize;
        }
        *out++ = (a->frame >> 8) * tex->frameSize;
        a++;
    }
}

extern void *D_800FF3A0;
extern void func_800221F0(Object *obj, void *model, void *shading, s32 arg3);
extern void func_8000DB94(Gfx **dl, void *mtx, void *vtx, Object *obj);

/* Draws menu item `index`'s object at the item's place on the map (module m009, 0x03908). */
static void map_item_draw(s32 index) {
    M009MenuItem *item = &D_800FF780[index];
    Object *obj = D_800FF3F8[item->object];

    if (item->object == 0x7F) {
        func_800221F0(obj, obj->modelInstances[0], obj->shading, 0);
    }
    obj->trans.x_position = item->posX - rl_m009_09790;
    obj->trans.y_position = 120.0f - (item->posY - rl_m009_09794);
    obj->trans.rotation.y_rotation = item->x;
    obj->trans.rotation.x_rotation = item->y;
    obj->trans.rotation.z_rotation = item->z;
    obj->modelIndex = item->model;
    obj->trans.scale = item->scale;
    func_8000DB94(&D_800FF398, &D_800FF39C, &D_800FF3A0, obj);
}

extern void func_80055B80(Gfx **dl);
extern s16 rl_m009_0444C[8][4]; /* .data (still assembly): eight rectangles on the map */

/* Fills the map's eight rectangles, scaled and moved with the map and clipped to the screen (called from
   00690) */
void func_m009_039F0(void) {
    s32 i;
    s32 x1;
    s32 y1;
    s32 x2;
    s32 y2;
    s32 cx;
    s32 cy;
    s32 ox;
    s32 oy;
    s16 *r;

    r = rl_m009_0444C[0];
    func_80055B80(&D_800FF398);
    gDPSetCycleType(D_800FF398++, G_CYC_1CYCLE);
    gDPSetCombineMode(D_800FF398++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPSetPrimColor(D_800FF398++, 0, 0, 0x00, 0xFF, 0x00, 0x80);
    cx = rl_m009_09798;
    cy = rl_m009_0979C;
    ox = rl_m009_09790;
    oy = rl_m009_09794;
    for (i = 0; i < 8; i++) {
        x1 = *r++ * rl_m009_097AC + cx - ox + 160.0f;
        y1 = *r++ * rl_m009_097AC + cy - oy;
        x2 = *r++ * rl_m009_097AC + cx - ox + 160.0f;
        y2 = *r++ * rl_m009_097AC + cy - oy;
        if (x1 < 0) {
            x1 = 0;
        }
        if (y1 < 0) {
            y1 = 0;
        }
        if (x2 > 320) {
            x2 = 320;
        }
        if (y2 > 240) {
            y2 = 240;
        }
        if (x2 >= 0 && y2 >= 0 && x1 <= 320 && y1 <= 240) {
            gDPFillRectangle(D_800FF398++, x1, y1, x2 + 1, y2 + 1);
        }
    }
    func_80055B80(&D_800FF398);
}

#ifdef NON_MATCHING
extern u8 rl_m009_043C8[24]; /* the shade of each vertex of a world model's disc */
extern u8 rl_m009_043E0[24]; /* and of its glow */

/* 367 -> 164 diffs with the empty ifs on i, v, glowV and glowTri in the loop */
/*
 * Sets up the next world model: a disc of 23 triangles round a centre vertex for the icon, and one for
 * its glow. Same length, frame and stores; the four triangle and vertex pointers get other s-registers,
 * the glow radius is spilled where the ROM keeps it in f30, and the hoisted uv terms take other slots.
 * JFG: with no glow texture the ROM reads glowSize unset (whatever its register held) for the glow triangles'
 * uvs. The IDO body below does the same (setting it costs 47 rows); the host build (PORT_HOST) takes a whole-body
 * twin that sets it to 0 first, so its value is defined there. The two bodies differ only in that line.
 */
#ifdef PORT_HOST
static void func_m009_03D0C(M009Icon *icon) {
    M009Model *model;
    Triangle *tri;
    Triangle *glowTri;
    Vertex *v;
    s32 glowSize;
    Vertex *glowV;
    s32 size;
    s32 i;
    s32 angle;
    s32 u;
    s32 w;
    f32 glowRadius;
    f32 sine;
    f32 cosine;
    UNUSED s32 pad;
    UNUSED s32 pad2;
    UNUSED s32 pad3;
    UNUSED s32 pad4;

    model = &rl_m009_04990[rl_m009_097B4++];
    model->x = icon->x;
    model->depth = 0;
    model->unk4D2 = 0;
    model->y = icon->y;
    model->tex = (u8 *) D_800FF3F8[icon->image];
    if (icon->glowImage != -1) {
        model->glowTex = (u8 *) D_800FF3F8[icon->glowImage];
    } else {
        model->glowTex = NULL;
    }
    model->icon = icon;
    model->unk4D6 = icon->unk22;
    model->unk4D8 = icon->unk24;
    size = (model->tex[0] >> 1) - 1;
    glowSize = 0; /* host only: the ROM leaves it unset when there is no glow texture */
    if (model->glowTex != NULL) {
        glowSize = (model->glowTex[0] >> 1) - 1;
    }
    glowRadius = icon->radius + 3.0f;
    model->glowVerts[0].x = 0;
    model->glowVerts[0].y = 0;
    model->glowVerts[0].z = 0;
    model->verts[0].x = model->glowVerts[0].x;
    model->verts[0].y = model->glowVerts[0].y;
    model->verts[0].z = model->glowVerts[0].z;
    model->verts[0].r = rl_m009_043C8[0];
    model->glowVerts[0].r = rl_m009_043E0[0];
    model->verts[0].g = rl_m009_043C8[0];
    model->glowVerts[0].g = rl_m009_043E0[0];
    model->verts[0].b = rl_m009_043C8[0];
    model->glowVerts[0].b = rl_m009_043E0[0];
    model->verts[0].a = 0xFF;
    model->glowVerts[0].a = 0xFF;
    tri = model->tris;
    glowTri = model->glowTris;
    v = &model->verts[1];
    glowV = &model->glowVerts[1];
    angle = 0;
    u = func_80048E2C(0, 32) << 5;
    w = func_80048E2C(0, 32) << 5;
    for (i = 1; i != 24; i++) {
        if (i) {
        }
        if (i) {
        }
        sine = func_80049C34(angle);
        cosine = func_80049C30(angle);
        v->x = icon->radius * sine;
        v->y = icon->radius * cosine;
        glowV->z = 0;
        v->z = glowV->z;
        glowV->x = glowRadius * sine;
        glowV->y = glowRadius * cosine;
        v->r = rl_m009_043C8[i];
        v->g = rl_m009_043C8[i];
        v->b = rl_m009_043C8[i];
        glowV->a = 0xFF;
        v->a = 0xFF;
        glowV->r = rl_m009_043E0[i];
        glowV->g = rl_m009_043E0[i];
        glowV->b = rl_m009_043E0[i];
        v++;
        glowV++;
        glowTri->flags = 0x40;
        tri->flags = 0x40;
        glowTri->vi0 = 0;
        tri->vi0 = 0;
        glowTri->vi1 = i;
        if (v) {
        }
        if (v) {
        }
        tri->vi1 = i;
        glowTri->vi2 = i + 1;
        tri->vi2 = i + 1;
        tri->uv[0][0] = (size + 1) << 5;
        if (glowV) {
        }
        if (glowV) {
        }
        tri->uv[0][1] = (size + 1) << 5;
        tri->uv[1][0] = ((size + 1) << 5) + (size << 5) * sine;
        tri->uv[1][1] = ((size + 1) << 5) + (size << 5) * cosine;
        tri->uv[2][0] = func_80049C34(angle + 0xB21) * (size << 5) + ((size + 1) << 5);
        tri->uv[2][1] = func_80049C30(angle + 0xB21) * (size << 5) + ((size + 1) << 5);
        tri++;
        glowTri->uv[0][0] = ((glowSize + 1) << 5) + u;
        glowTri->uv[0][1] = ((glowSize + 1) << 5) + w;
        glowTri->uv[1][0] = ((glowSize + 1) << 5) + (glowSize << 3) * sine + u;
        glowTri->uv[1][1] = ((glowSize + 1) << 5) + (glowSize << 5) * cosine + w;
        glowTri->uv[2][0] = func_80049C34(angle + 0xB21) * (glowSize << 3) + ((glowSize + 1) << 5) + u;
        glowTri->uv[2][1] = func_80049C30(angle + 0xB21) * (glowSize << 5) + ((glowSize + 1) << 5) + w;
        glowTri++;
        if (glowTri) {
        }
        if (i) {
        }
        if (i) {
        }
        if (glowTri) {
        }
        angle += 0xB21;
    }
    glowTri--;
    tri--;
    glowTri->vi2 = 1;
    tri->vi2 = 1;
}
#else
static void func_m009_03D0C(M009Icon *icon) {
    M009Model *model;
    Triangle *tri;
    Triangle *glowTri;
    Vertex *v;
    s32 glowSize;
    Vertex *glowV;
    s32 size;
    s32 i;
    s32 angle;
    s32 u;
    s32 w;
    f32 glowRadius;
    f32 sine;
    f32 cosine;
    UNUSED s32 pad;
    UNUSED s32 pad2;
    UNUSED s32 pad3;
    UNUSED s32 pad4;

    model = &rl_m009_04990[rl_m009_097B4++];
    model->x = icon->x;
    model->depth = 0;
    model->unk4D2 = 0;
    model->y = icon->y;
    model->tex = (u8 *) D_800FF3F8[icon->image];
    if (icon->glowImage != -1) {
        model->glowTex = (u8 *) D_800FF3F8[icon->glowImage];
    } else {
        model->glowTex = NULL;
    }
    model->icon = icon;
    model->unk4D6 = icon->unk22;
    model->unk4D8 = icon->unk24;
    size = (model->tex[0] >> 1) - 1;
    if (model->glowTex != NULL) {
        glowSize = (model->glowTex[0] >> 1) - 1;
    }
    glowRadius = icon->radius + 3.0f;
    model->glowVerts[0].x = 0;
    model->glowVerts[0].y = 0;
    model->glowVerts[0].z = 0;
    model->verts[0].x = model->glowVerts[0].x;
    model->verts[0].y = model->glowVerts[0].y;
    model->verts[0].z = model->glowVerts[0].z;
    model->verts[0].r = rl_m009_043C8[0];
    model->glowVerts[0].r = rl_m009_043E0[0];
    model->verts[0].g = rl_m009_043C8[0];
    model->glowVerts[0].g = rl_m009_043E0[0];
    model->verts[0].b = rl_m009_043C8[0];
    model->glowVerts[0].b = rl_m009_043E0[0];
    model->verts[0].a = 0xFF;
    model->glowVerts[0].a = 0xFF;
    tri = model->tris;
    glowTri = model->glowTris;
    v = &model->verts[1];
    glowV = &model->glowVerts[1];
    angle = 0;
    u = func_80048E2C(0, 32) << 5;
    w = func_80048E2C(0, 32) << 5;
    for (i = 1; i != 24; i++) {
        if (i) {
        }
        if (i) {
        }
        sine = func_80049C34(angle);
        cosine = func_80049C30(angle);
        v->x = icon->radius * sine;
        v->y = icon->radius * cosine;
        glowV->z = 0;
        v->z = glowV->z;
        glowV->x = glowRadius * sine;
        glowV->y = glowRadius * cosine;
        v->r = rl_m009_043C8[i];
        v->g = rl_m009_043C8[i];
        v->b = rl_m009_043C8[i];
        glowV->a = 0xFF;
        v->a = 0xFF;
        glowV->r = rl_m009_043E0[i];
        glowV->g = rl_m009_043E0[i];
        glowV->b = rl_m009_043E0[i];
        v++;
        glowV++;
        glowTri->flags = 0x40;
        tri->flags = 0x40;
        glowTri->vi0 = 0;
        tri->vi0 = 0;
        glowTri->vi1 = i;
        if (v) {
        }
        if (v) {
        }
        tri->vi1 = i;
        glowTri->vi2 = i + 1;
        tri->vi2 = i + 1;
        tri->uv[0][0] = (size + 1) << 5;
        if (glowV) {
        }
        if (glowV) {
        }
        tri->uv[0][1] = (size + 1) << 5;
        tri->uv[1][0] = ((size + 1) << 5) + (size << 5) * sine;
        tri->uv[1][1] = ((size + 1) << 5) + (size << 5) * cosine;
        tri->uv[2][0] = func_80049C34(angle + 0xB21) * (size << 5) + ((size + 1) << 5);
        tri->uv[2][1] = func_80049C30(angle + 0xB21) * (size << 5) + ((size + 1) << 5);
        tri++;
        glowTri->uv[0][0] = ((glowSize + 1) << 5) + u;
        glowTri->uv[0][1] = ((glowSize + 1) << 5) + w;
        glowTri->uv[1][0] = ((glowSize + 1) << 5) + (glowSize << 3) * sine + u;
        glowTri->uv[1][1] = ((glowSize + 1) << 5) + (glowSize << 5) * cosine + w;
        glowTri->uv[2][0] = func_80049C34(angle + 0xB21) * (glowSize << 3) + ((glowSize + 1) << 5) + u;
        glowTri->uv[2][1] = func_80049C30(angle + 0xB21) * (glowSize << 5) + ((glowSize + 1) << 5) + w;
        glowTri++;
        if (glowTri) {
        }
        if (i) {
        }
        if (i) {
        }
        if (glowTri) {
        }
        angle += 0xB21;
    }
    glowTri--;
    tri--;
    glowTri->vi2 = 1;
    tri->vi2 = 1;
}
#endif
#else
INCLUDE_ASM("asm/nonmatchings/modules/m009", func_m009_03D0C);
#endif

INCLUDE_ASM("asm/nonmatchings/modules/m009", data);

/* (.rodata: C, and the assembly functions' own from ro/) */

INCLUDE_ASM("asm/nonmatchings/modules/m009", bss);

