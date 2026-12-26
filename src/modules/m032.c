/*
 * Runlink module 32: characters that talk to the player (lines picked from a
 * table by the character's object ID), and a bobbing object that turns,
 * moves its light with it and fades out once it is told to.
 * Family: other object behaviours (docs/runlink.md, "Module families").
 */
#include "module.h"

/* One spoken line: a sound and how many variants follow it */
typedef struct M032Line {
    /* 0x0 */ s16 sound;
    /* 0x2 */ u8 pad2;
    /* 0x3 */ s8 variants;
} M032Line;

/* A speaker kind's animation (12 bytes) */
typedef struct M032Pose {
    /* 0x0 */ s16 unk0; /* (kind 18's: nonzero lets 002E8 pick kind 18) */
    /* 0x2 */ s16 anim;
    /* 0x4 */ f32 speed; /* the animation's speed (002E8) */
    /* 0x8 */ f32 unk8;
} M032Pose;

/* What a character says, by object ID. Size 0x38 */
typedef struct M032Lines {
    /* 0x00 */ s16 objectID; /* -1 ends the table */
    /* 0x02 */ s16 yaw;      /* added to the setup's facing */
    /* 0x04 */ M032Pose * N64P poses; /* by kind */
    /* 0x08 */ M032Line * N64P lines;
    /* 0x0C */ s8 * N64P reactions; /* by the part hit: 0 or 1 picks the kind by the hit's flag, else at random */
    /* 0x10 */ f32 unk10; /* kind 13: the frame of sound 0xFA */
    /* 0x14 */ f32 unk14; /* kind 13: the frame of m007's effect */
    /* 0x18 */ f32 unk18; /* kind 13: emitters unk20 between these frames */
    /* 0x1C */ f32 unk1C;
    /* 0x20 */ u16 unk20;
    /* 0x22 */ s16 unk22; /* kind 13: the effect's distance in front */
    /* 0x24 */ f32 unk24; /* kind 14: the frame of m007 0284C */
    /* 0x28 */ f32 unk28; /* kind 14: emitters unk30 between these frames */
    /* 0x2C */ f32 unk2C;
    /* 0x30 */ u32 unk30;
    /* 0x34 */ u32 unk34; /* the emitters while none are set */
} M032Lines;

/* A speaker's state (obj->unk68) */
typedef struct M032Speaker {
    /* 0x00 */ u8 kind;
    /* 0x01 */ s8 unk1; /* its settings flag is still clear (01D2C) */
    /* 0x02 */ s16 yaw;
    /* 0x04 */ f32 x;
    /* 0x08 */ f32 y;
    /* 0x0C */ f32 z;
    /* 0x10 */ f32 radius;
    /* 0x14 */ f32 radiusSq; /* times a .rodata factor */
    /* 0x18 */ f32 unk18;
    /* 0x1C */ f32 unk1C;
    /* 0x20 */ f32 unk20;
    /* 0x24 */ f32 unk24;
    /* 0x28 */ f32 unk28;
    /* 0x2C */ s32 sound;
    /* 0x30 */ s8 unk30; /* a countdown (002E8) */
    /* 0x31 */ u8 unk31;
    /* 0x32 */ u8 flag; /* its bit in the settings' flags from 8 on */
    /* 0x33 */ u8 kind2;
    /* 0x34 */ u8 unk34;
    /* 0x35 */ u8 unk35;
    /* 0x36 */ u8 unk36;
    /* 0x37 */ u8 unk37;
} M032Speaker;

/* A speaker's level entry */
typedef struct M032SpeakerSetup {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 pad2[2];
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ s16 radius; /* 0: kind 2, else kind 0 */
    /* 0x0C */ u8 scale;
    /* 0x0D */ u8 unkD;
    /* 0x0E */ u8 unkE;
    /* 0x0F */ u8 flag;
    /* 0x10 */ s16 yaw;
    /* 0x12 */ s8 unk12;
    /* 0x13 */ s8 unk13;
} M032SpeakerSetup;

/* The parts of the object header used here */
typedef struct M032Header {
    /* 0x00 */ f32 scale;
    /* 0x04 */ u8 pad4[0xB4 - 0x4];
    /* 0xB4 */ s16 unkB4;
    /* 0xB6 */ s16 unkB6;
    /* 0xB8 */ s16 unkB8;
    /* 0xBA */ u8 unkBA;
    /* 0xBB */ u8 padBB;
    /* 0xBC */ f32 unkBC;
    /* 0xC0 */ f32 unkC0;
} M032Header;

/* A model instance and its model, as used here */
typedef struct M032Model {
    /* 0x00 */ u8 pad0[0x11];
    /* 0x11 */ u8 unk11; /* animated textures */
    /* 0x12 */ u8 pad12[0x4E - 0x12];
    /* 0x4E */ s8 unk4E;
} M032Model;
typedef struct M032Inst {
    /* 0x00 */ M032Model * N64P model;
    /* 0x04 */ u8 pad4[0xA - 0x4];
    /* 0x0A */ s8 unkA;
    /* 0x0B */ s8 matrixIndex;
    /* 0x0C */ u8 padC[0x10 - 0xC];
    /* 0x10 */ u8 * N64P matrices[5];
} M032Inst;

typedef struct M032BobSetup {
    LevelObjectEntryCommon common;
    /* 0x0A */ u8 height;
    /* 0x0B */ u8 rising;
    /* 0x0C */ f32 scale;
} M032BobSetup;

/* The bobbing object's data (obj->unk68) */
typedef struct M032Bob {
    /* 0x0 */ f32 baseY;
    /* 0x4 */ f32 height;
    /* 0x8 */ s16 phase;
    /* 0xA */ s16 rising;
} M032Bob;

typedef struct M032BobState {
    /* 0x0 */ s32 fading;
    /* 0x4 */ s32 alpha;
} M032BobState;

/* What obj->unk70 points at here: an attachment point */
typedef struct M032Attach {
    /* 0x00 */ u8 pad0[0xE];
    /* 0x0E */ s16 yRotation;
    /* 0x10 */ s16 xRotation;
    /* 0x12 */ u8 pad12[0x1A - 0x12];
    /* 0x1A */ s16 x;
    /* 0x1C */ s16 y;
    /* 0x1E */ s16 z;
} M032Attach;

/* What *obj->light points at here */
typedef struct M032Light {
    /* 0x00 */ u8 pad0[0x8];
    /* 0x08 */ Vec3f pos;
} M032Light;

extern void func_80003614(s32 handle); /* stops a positioned sound */
extern s32 func_80009A04(Object *obj, f32 dx, f32 dy, f32 dz); /* DKR objMoveXYZ */
extern void func_8005F5AC(Object *obj, s32 updateRate);
extern void light_intensity_set(M032Light *light, u8 intensity);

extern M032Lines rl_m032_02F24[]; /* the lines of each character */
extern Object * N64P rl_m032_031CC;     /* the character the player is talking to */

void func_m032_0241C(Object *obj, s16 sound, s8 variants);

extern void func_8003D21C(M032Inst *inst, M032Model *model, Object *obj, f32 arg3, f32 arg4);
extern s32 rl_m032_01D2C(M032Speaker *st);
extern s32 rl_m032_01DD8(M032Speaker *st);

/* The speaker's init: its place, reach and lines (by its object ID), animation and settings flag */
void func_m032_00000(Object *obj, M032SpeakerSetup *setup) {
    M032Speaker *st = obj->unk68;
    M032Lines *l;
    M032Pose *pose;
    f32 r;
    M032Inst *inst;
    M032Model *model;

    st->yaw = obj->trans.rotation.y_rotation;
    st->x = setup->x;
    st->y = setup->y;
    st->z = setup->z;
    st->radius = setup->radius;
    r = st->radius;
    st->radiusSq = r * r * 0.64f;
    st->unk18 = setup->unkD;
    st->unk1C = setup->unk12 * 2;
    st->unk20 = setup->unk13 * 2;
    st->unk30 = 0;
    st->unk24 = 0.0f;
    st->unk31 = setup->unkE;
    obj->trans.rotation.y_rotation = setup->yaw;
    obj->trans.scale = ((M032Header *) obj->header)->scale * setup->scale * 0.01f;
    l = rl_m032_02F24;
    while (l->objectID != setup->objectID && l->objectID >= 0) {
        l++;
    }
    pose = l->poses;
    obj->trans.rotation.y_rotation += l->yaw;
    if (setup->radius != 0) {
        st->kind = 0;
    } else {
        st->kind = 2;
    }
    st->unk28 = pose[st->kind].unk8;
    st->flag = setup->flag;
    st->unk34 = 0;
    st->unk35 = 0;
    st->unk36 = 0;
    st->unk37 = 0;
    st->kind2 = st->kind;
    obj_anim_set(obj, pose[st->kind].anim, 0.0f);
    obj_collision_spheres_init(obj, 0x100, ((M032Header *) obj->header)->unkBA, 1, ((M032Header *) obj->header)->unkB4,
                  ((M032Header *) obj->header)->unkB6, ((M032Header *) obj->header)->unkB8,
                  ((M032Header *) obj->header)->unkBC, ((M032Header *) obj->header)->unkC0, -1.0f, 1.0f, 0x11);
    inst = *(M032Inst **) obj->modelInstances;
    model = inst->model;
    st->unk1 = rl_m032_01D2C(st);
    *(s32 *) &obj->state[4] = rl_m032_01DD8(st);
    if (model->unk4E > 0) {
        func_8003D21C(inst, model, obj, 1.0f, 0.0f);
        inst->unkA = 0;
    }
    rl_m032_031CC = NULL;
}

#ifdef NON_MATCHING
/* What obj->interactObj points at, as read here. The flags word's bit 29 (0x20000000) swaps the two
   reactions; the ROM reads it as a bit-field (`sll 2; bltz`).
   Port: IDO lays bit-fields out from the top bit, host compilers from the low bit, so a host build
   (PORT_HOST) declares the word's fields in reverse, which keeps `swap` at bit 29 of the u32 (the same bit
   the earlier `flags & 0x20000000` read); under IDO it is the original declaration. */
#ifdef PORT_HOST
typedef struct M032Hit {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 hitPoints; /* < 0x100: hit this frame */
    /* 0x08 */ u32 flagsLo : 29;
    /* 0x08 */ u32 swap : 1;
    /* 0x08 */ u32 flagsHi : 2;
    /* 0x0C */ u8 padC[0x31 - 0xC];
    /* 0x31 */ u8 part;       /* the part hit (the lines' reactions index) */
} M032Hit;
#else
typedef struct M032Hit {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 hitPoints; /* < 0x100: hit this frame */
    /* 0x08 */ u32 flagsHi : 2;
    /* 0x08 */ u32 swap : 1;
    /* 0x08 */ u32 flagsLo : 29;
    /* 0x0C */ u8 padC[0x31 - 0xC];
    /* 0x31 */ u8 part;       /* the part hit (the lines' reactions index) */
} M032Hit;
#endif

/* The player object's data (unk68), as read here */
typedef struct M032Player {
    /* 0x000 */ u8 pad0[0x1F9];
    /* 0x1F9 */ u8 unk1F9; /* set while a character is answering it */
    /* 0x1FA */ u8 pad1FA[0x568 - 0x1FA];
    /* 0x568 */ u8 unk568; /* 0xB: the button does not start an answer */
    /* 0x569 */ u8 pad569[0x5C8 - 0x569];
    /* 0x5C8 */ s16 unk5C8; /* raised to at least 10 */
} M032Player;

/* The speaker's state in the object (OBJ_STATE) */
typedef struct M032SpeakerState {
    /* 0x0 */ u8 pad0[4];
    /* 0x4 */ s32 active; /* 01DD8's condition when set up: 0 frees the object */
    /* 0x8 */ u8 pad8[3];
    /* 0xB */ u8 unkB;
} M032SpeakerState;

extern void rl_m032_01D84(M032Speaker *st);
extern s16 rl_m032_02068(s16 angle, s16 target, s16 steps);
extern void rl_m032_025F0(Object *obj, void *walk, void *anim);
extern u8 rl_m032_031C4[]; /* a screen transition */
extern s32 func_80049C84(f32 x, f32 z); /* the angle of a direction */
extern u16 func_80043510(s32 player); /* the buttons pressed */
extern void func_80048518(s32 arg0);
extern void func_80000510(u8 song); /* plays a song */
extern s32 transition_begin(void *transition);
extern f32 func_80049BEC(f32 rate, s32 updateRate);
extern void func_800221F0(Object *obj, M032Inst *inst, ObjectShading *shading, u8 *mtx);
extern void obj_tex_animate(Object *obj, M032Model *model, M032Inst *inst, s32 updateRate);
extern void func_800035E8(s32 handle, f32 x, f32 y, f32 z); /* moves a positioned sound */
extern void func_m007_00148(s32 hint, s32 arg1);
extern void func_m007_00D6C(void);
extern s32 func_m007_00D80(void);
extern s32 func_m007_00D90(void);
extern void func_m007_00DA0(void);
extern s32 func_m007_00DE0(void);
extern void func_m007_02704(f32 x, f32 y, f32 z, f32 angle, f32 scale);
extern void func_m007_0284C(void);

/*
 * The speaker's update: a state machine on st->kind, with the animation of each kind in its poses.
 * - Hit: the kinds that stand or walk react (0x10 or 0x11, by the part hit).
 * - The player close enough, in its height band and facing it (or pressing the button) starts kind 3:
 *   it turns to stand in front of the player (3, 4), faces it (5) and answers through m007 (6/7, 8/9);
 *   m007 ends it (13, 14: an effect and a sound at set frames) or the player walks away.
 * - Kind 0 wanders round its home point, kind 1 turns to st->yaw first; 2 stands; 10-12, 15-18 play once.
 * Then it moves along its facing at the eased speed and keeps its animation, particles and sound going.
 * NON_MATCHING: a first body written from the ROM; 32 aligned rows at the ROM's frame and length: rate's
 * float copy for the anim calls sits at sp+0x30 (the ROM's 0x34; the reaction switch's temp word is above
 * it in ours) and the two `diff = target - rot` reads load rot first. The hit flags' bit 29 is a
 * bitfield (the ROM's `sll 2; bltz` with one temp spent before it).
 * The ROM's reaction test is `beq 0; beq 1; b default` (a switch); the yaw calls of kinds 15-17 have their
 * arguments loaded before the kind stores (dx/dz first); `target` is assigned inside rl_m032_02068's argument
 * (the ROM stores it just before that call and reloads it after).
 * The locals are declared in the order of the ROM's stack slots (dx at the top, angle lowest), and the
 * original's frame has no word for a hit pointer, a squared distance, a frame value, a kind copy or a
 * reaction: the hit record is read through obj->interactObj, angle carries the reaction,
 * dist the squared distance and prev the animation frame (each where the other value is dead).
 * The ROM tests kinds 0x10 and 0x11 before the kind list (a switch with empty cases gives a jump table).
 */
void func_m032_002E8(Object *obj, s32 updateRate) {
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist;
    f32 prev;
    f32 rate;
    s16 r;
    s16 target;
    s16 ended;
    s16 diff;
    M032Model *model;
    M032Inst *inst;
    M032Speaker *st;
    Object *player;
    M032Player *pdata;
    M032Pose *poses;
    M032Lines *l;
    s32 angle;

    st = obj->unk68;
    rate = updateRate;
    player = NULL;
    ended = FALSE;
    if (OBJ_STATE(obj, M032SpeakerState)->active == 0) {
        func_800079B8(obj);
        return;
    }
    l = rl_m032_02F24;
    while (l->objectID != obj->objectID && l->objectID >= 0) {
        l++;
    }
    poses = l->poses;
    obj->trans.rotation.y_rotation -= l->yaw;
    obj->particleEmittersEnabled = 0;

    if (((M032Hit *) obj->interactObj)->hitPoints < 0x100) {
        if (st->kind != 0x10 && st->kind != 0x11 && (st->kind == 0 || st->kind == 1 || st->kind == 2 || st->kind == 10 || st->kind == 11 || st->kind == 12 || st->kind == 15)) {
            st->unk34 = 1;
            angle = l->reactions[((M032Hit *) obj->interactObj)->part];
            switch (angle) {
                case 0:
                    if (!((M032Hit *) obj->interactObj)->swap) {
                        st->kind = 0x10;
                    } else {
                        st->kind = 0x11;
                    }
                    break;
                case 1:
                    if (!((M032Hit *) obj->interactObj)->swap) {
                        st->kind = 0x11;
                    } else {
                        st->kind = 0x10;
                    }
                    break;
                default:
                    st->kind = (func_80048E2C(1, 10) >= 6) ? 0x10 : 0x11;
                    break;
            }
            st->unk28 = poses[st->kind].unk8;
            obj_anim_set(obj, poses[st->kind].anim, 0.0f);
        }
        ((M032Hit *) obj->interactObj)->hitPoints = 0x100;
    }

    if (st->unk35 < 2 && st->unk36 == 0 && (st->kind == 0 || st->kind == 1 || st->kind == 11 || st->kind == 12)) {
        player = func_8000E4D0(0);
        if (player != NULL && player->interactObj != NULL && player->interactObj->hitPoints >= 0x100) {
            pdata = player->unk68;
            dx = obj->trans.x_position - player->trans.x_position;
            dy = player->trans.y_position - obj->trans.y_position;
            dz = obj->trans.z_position - player->trans.z_position;
            diff = func_80049C84(dx, dz) - player->trans.rotation.y_rotation - 0x8000;
            if (dx * dx + dz * dz < st->unk18 * st->unk18 && st->unk20 < dy && dy < st->unk1C && diff >= -0x2AA9 &&
                diff < 0x2AAA &&
                ((rl_m032_01D2C(st) && st->unk34 == 0) ||
                 ((func_80043510(0) & 0x8000) && pdata->unk568 != 0xB))) {
                st->kind = 3;
                st->unk28 = poses[3].unk8;
                obj_anim_set(obj, poses[3].anim, obj->unk28);
                pdata->unk1F9 = 1;
                if (pdata->unk5C8 < 10) {
                    pdata->unk5C8 = 10;
                }
                func_80048518(10);
                rl_m032_01D84(st);
                if (st->radius != 0.0f) {
                    st->unk35++;
                }
            } else {
                player = NULL;
            }
        }
    }

    switch (st->kind) {
        case 0:
            dx = st->x - obj->trans.x_position;
            dz = st->z - obj->trans.z_position;
            if (st->unk30 >= 31) {
                st->unk30 = 30;
            } else if (st->unk30 > 0) {
                st->unk30 = st->unk30 - updateRate;
            }
            if (OBJ_STATE(obj, M032SpeakerState)->unkB != 0) {
                st->kind = 15;
                st->kind2 = 0;
                st->unk28 = poses[15].unk8;
                obj_anim_set(obj, poses[15].anim, 0.0f);
            } else if (st->unk36 != 0) {
                if (dx * dx + dz * dz < 144.0f || updateRate >= st->unk37) {
                    st->unk36 = 0;
                    st->unk37 = 0;
                    st->unk30 = 60;
                } else {
                    st->unk37 = st->unk37 - updateRate;
                }
            } else if (st->unk35 >= 2) {
                st->unk36 = 1;
                st->unk35 = 0;
                st->unk37 = 240;
                rl_m032_025F0(obj, st, poses);
            } else if (st->radiusSq < dx * dx + dz * dz && st->unk30 <= 0) {
                st->kind = 1;
                st->kind2 = 0;
                angle = func_80049C84(dx, dz);
                st->yaw = func_80048E2C(-0x720, 0x720) + angle;
                st->unk28 = poses[1].unk8;
                obj_anim_set(obj, poses[1].anim, obj->unk28);
            } else {
                player = func_8000E4D0(0);
                if (player != NULL) {
                    dx = obj->trans.x_position - player->trans.x_position;
                    dz = obj->trans.z_position - player->trans.z_position;
                    if (st->unk34 == 0) {
                        dist = dx * dx + dz * dz;
                        if (40000.0f < dist && dist < 640000.0f) {
                            r = func_80048E2C(0, 1000);
                            if (r >= 995) {
                                st->kind = 1;
                                st->yaw = func_80049C84(-dx, -dz);
                                st->unk28 = poses[1].unk8;
                                obj_anim_set(obj, poses[1].anim, obj->unk28);
                                if (r == 1000 && poses[18].unk0 != 0) {
                                    st->kind2 = 18;
                                } else if (r >= 999 || !rl_m032_01D2C(st)) {
                                    st->kind2 = 12;
                                } else {
                                    st->kind2 = 11;
                                }
                            }
                        }
                    }
                    player = NULL;
                }
            }
            obj_anim_frame_advance(obj, poses[0].speed * st->unk24, rate);
            break;
        case 1:
            obj->trans.rotation.y_rotation = rl_m032_02068(obj->trans.rotation.y_rotation, st->yaw, updateRate);
            diff = st->yaw - obj->trans.rotation.y_rotation;
            if (diff >= -0x3FF && diff < 0x400) {
                prev = obj->unk28;
                st->kind = st->kind2;
                angle = st->kind;
                if (angle != 10 && angle != 11 && angle != 12 && angle != 18) {
                    st->kind = 0;
                    st->unk30 = 30;
                } else {
                    prev = 0.0f;
                }
                st->unk28 = poses[st->kind].unk8;
                obj_anim_set(obj, poses[st->kind].anim, prev);
            }
            obj_anim_frame_advance(obj, poses[1].speed * st->unk24, rate);
            break;
        case 2:
            obj_anim_frame_advance(obj, poses[2].speed, rate);
            player = func_8000E4D0(0);
            if (player != NULL && player->interactObj != NULL && player->interactObj->hitPoints >= 0x100) {
                pdata = player->unk68;
                if (((func_80043510(0) & 0x8000) && pdata->unk568 != 0xB) ||
                    (rl_m032_01D2C(st) && st->unk34 == 0)) {
                    dx = obj->trans.x_position - player->trans.x_position;
                    dy = player->trans.y_position - obj->trans.y_position;
                    dz = obj->trans.z_position - player->trans.z_position;
                    if (dx * dx + dz * dz < st->unk18 * st->unk18 && st->unk20 < dy && dy < st->unk1C) {
                        if (obj->objectID == 0x264) {
                            diff = func_80049C84(-dx, -dz) - player->trans.rotation.y_rotation;
                            if (diff >= -0x1554 && diff < 0x1555) {
                                st->kind = 5;
                                pdata->unk1F9 = 1;
                            }
                        } else {
                            diff = player->trans.rotation.y_rotation - obj->trans.rotation.y_rotation;
                            if (diff >= -0x1554 && diff < 0x1555) {
                                diff = func_80049C84(dx, dz) - obj->trans.rotation.y_rotation;
                                if (diff < -0x6AAA || diff >= 0x6AAB) {
                                    if (st->unk34 != 0) {
                                        st->kind = 7;
                                    } else {
                                        st->kind = 6;
                                    }
                                    pdata->unk1F9 = 1;
                                }
                            }
                        }
                        if (pdata->unk1F9 != 0) {
                            if (pdata->unk5C8 < 10) {
                                pdata->unk5C8 = 10;
                            }
                            st->unk28 = poses[st->kind].unk8;
                            obj_anim_set(obj, poses[st->kind].anim, 0.0f);
                            func_80048518(10);
                            rl_m032_01D84(st);
                        }
                    }
                }
            }
            break;
        case 3:
            func_80048518(10);
            player = func_8000E4D0(0);
            if (player != NULL) {
                dx = player->trans.x_position - func_80049C34(player->trans.rotation.y_rotation) * 80.0f -
                     obj->trans.x_position;
                dz = player->trans.z_position - func_80049C30(player->trans.rotation.y_rotation) * 80.0f -
                     obj->trans.z_position;
                obj->trans.rotation.y_rotation =
                    rl_m032_02068(obj->trans.rotation.y_rotation, target = func_80049C84(dx, dz), updateRate);
                diff = target - obj->trans.rotation.y_rotation;
                if (diff >= -0xFF && diff < 0x100) {
                    st->kind = 4;
                    st->unk30 = 120;
                    st->unk28 = poses[4].unk8;
                    obj_anim_set(obj, poses[4].anim, obj->unk28);
                }
                /* the frame passed as the update rate, as the ROM does */
                obj_anim_frame_advance(obj, poses[3].speed * st->unk24, obj->unk28);
            }
            break;
        case 4:
            func_80048518(10);
            player = func_8000E4D0(0);
            if (player != NULL) {
                dx = player->trans.x_position - func_80049C34(player->trans.rotation.y_rotation) * 80.0f -
                     obj->trans.x_position;
                dz = player->trans.z_position - func_80049C30(player->trans.rotation.y_rotation) * 80.0f -
                     obj->trans.z_position;
                if (dx * dx + dz * dz < 64.0f) {
                    st->kind = 5;
                    st->unk28 = poses[5].unk8;
                    obj_anim_set(obj, poses[5].anim, obj->unk28);
                } else if (updateRate < st->unk30) {
                    st->unk30 = st->unk30 - updateRate;
                } else {
                    st->kind = 3;
                    st->unk28 = poses[3].unk8;
                    obj_anim_set(obj, poses[3].anim, obj->unk28);
                }
                obj_anim_frame_advance(obj, poses[4].speed * st->unk24, rate);
            }
            break;
        case 5:
            func_80048518(10);
            player = func_8000E4D0(0);
            if (player != NULL) {
                obj->trans.rotation.y_rotation = rl_m032_02068(
                    obj->trans.rotation.y_rotation,
                    target = func_80049C84(player->trans.x_position - obj->trans.x_position,
                                           player->trans.z_position - obj->trans.z_position),
                    updateRate);
                diff = target - obj->trans.rotation.y_rotation;
                if (diff >= -0xFF && diff < 0x100) {
                    if (st->unk34 != 0) {
                        st->kind = 7;
                    } else {
                        st->kind = 6;
                    }
                    st->unk28 = poses[st->kind].unk8;
                    obj_anim_set(obj, poses[st->kind].anim, 0.0f);
                }
                obj_anim_frame_advance(obj, poses[5].speed * st->unk24, rate);
            }
            break;
        case 6:
            func_80048518(10);
            player = func_8000E4D0(0);
            if (1.0f == obj->unk28) {
                st->kind = 8;
                st->unk28 = poses[8].unk8;
                obj_anim_set(obj, poses[8].anim, 0.0f);
                rl_m032_031CC = obj;
                func_m007_00148(st->unk31, st->unk1);
            }
            obj_anim_frame_advance(obj, poses[6].speed, rate);
            break;
        case 7:
            func_80048518(10);
            player = func_8000E4D0(0);
            if (1.0f == obj->unk28) {
                st->kind = 9;
                st->unk28 = poses[9].unk8;
                obj_anim_set(obj, poses[9].anim, 0.0f);
                rl_m032_031CC = obj;
                if (obj->objectID != 0x304) {
                    func_m007_00148(0x2B, st->unk1);
                } else {
                    func_m007_00148(0x2C, st->unk1);
                }
            }
            obj_anim_frame_advance(obj, poses[7].speed, rate);
            break;
        case 8:
            func_80048518(10);
            player = func_8000E4D0(0);
            if (st->sound != 0) {
                if (obj->animationID != poses[8].anim) {
                    obj_anim_set(obj, poses[8].anim, obj->unk28);
                }
                obj_anim_frame_advance(obj, poses[8].speed, rate);
            } else {
                if (obj->animationID != poses[2].anim) {
                    obj_anim_set(obj, poses[2].anim, obj->unk28);
                }
                obj_anim_frame_advance(obj, poses[2].speed, rate);
            }
            if (func_m007_00D80() == 0) {
                ended = TRUE;
                rl_m032_031CC = NULL;
            } else if (func_m007_00D90() == 1) {
                st->kind = 13;
                st->unk28 = poses[13].unk8;
                obj_anim_set(obj, poses[13].anim, 0.0f);
                rl_m032_031CC = NULL;
            } else if (func_m007_00D90() != 0) {
                st->kind = 14;
                st->unk28 = poses[14].unk8;
                obj_anim_set(obj, poses[14].anim, 0.0f);
                func_80000510(0x46);
                rl_m032_031CC = NULL;
            }
            break;
        case 9:
            func_80048518(10);
            player = func_8000E4D0(0);
            if (st->sound != 0) {
                if (obj->animationID != poses[9].anim) {
                    obj_anim_set(obj, poses[9].anim, obj->unk28);
                }
                obj_anim_frame_advance(obj, poses[9].speed, rate);
            } else {
                if (obj->animationID != poses[19].anim) {
                    obj_anim_set(obj, poses[19].anim, obj->unk28);
                }
                obj_anim_frame_advance(obj, poses[19].speed, rate);
            }
            if (func_m007_00D80() == 0) {
                ended = TRUE;
                rl_m032_031CC = NULL;
            }
            break;
        case 10:
            if (1.0f == obj->unk28) {
                if (0.0f == st->radius) {
                    st->kind = 2;
                } else if (st->unk36 != 0) {
                    rl_m032_025F0(obj, st, poses);
                } else {
                    st->kind = 0;
                    st->unk30 = 15;
                }
                st->unk28 = poses[st->kind].unk8;
                obj_anim_set(obj, poses[st->kind].anim, obj->unk28);
            }
            obj_anim_frame_advance(obj, poses[10].speed, rate);
            break;
        case 11:
            if (1.0f == obj->unk28) {
                st->kind = 0;
                st->unk28 = poses[0].unk8;
                st->unk30 = 15;
                obj_anim_set(obj, poses[0].anim, obj->unk28);
            }
            obj_anim_frame_advance(obj, poses[11].speed, rate);
            break;
        case 12:
            if (1.0f == obj->unk28) {
                st->kind = 0;
                st->unk28 = poses[0].unk8;
                st->unk30 = 15;
                obj_anim_set(obj, poses[0].anim, obj->unk28);
            }
            obj_anim_frame_advance(obj, poses[12].speed, rate);
            break;
        case 13:
            func_80048518(10);
            if (1.0f == obj->unk28) {
                st->kind = 8;
                st->unk28 = poses[8].unk8;
                obj_anim_set(obj, poses[8].anim, obj->unk28);
                func_m007_00DA0();
            }
            prev = obj->unk28;
            obj_anim_frame_advance(obj, poses[13].speed, rate);
            if (prev < l->unk10 && l->unk10 <= obj->unk28) {
                func_80001248(0xFA, NULL);
            } else if (prev < l->unk14 && l->unk14 <= obj->unk28) {
                dist = l->unk22;
                dx = func_80049C34(obj->trans.rotation.y_rotation) * dist + obj->trans.x_position;
                dz = func_80049C30(obj->trans.rotation.y_rotation) * dist + obj->trans.z_position;
                func_m007_02704(dx, obj->trans.y_position + 30.0f, dz, 8.0f, 1.0f);
                transition_begin(rl_m032_031C4);
                func_80001248(6, NULL);
            }
            if (l->unk18 < obj->unk28 && obj->unk28 < l->unk1C) {
                obj->particleEmittersEnabled = l->unk20;
            }
            break;
        case 14:
            func_80048518(10);
            prev = obj->unk28;
            obj_anim_frame_advance(obj, poses[14].speed, rate);
            if (prev < l->unk24 && l->unk24 <= obj->unk28) {
                func_m007_0284C();
            }
            if (l->unk28 < obj->unk28 && obj->unk28 < l->unk2C) {
                obj->particleEmittersEnabled = l->unk30;
            }
            break;
        case 15:
            obj_anim_frame_advance(obj, poses[15].speed, rate);
            if (OBJ_STATE(obj, M032SpeakerState)->unkB == 0) {
                if (st->unk34 != 0 && (player = func_8000E4D0(0)) != NULL) {
                    dx = player->trans.x_position - obj->trans.x_position;
                    dz = player->trans.z_position - obj->trans.z_position;
                    st->kind = 1;
                    st->kind2 = 10;
                    st->yaw = func_80049C84(dx, dz);
                    player = NULL;
                } else if (st->unk36 != 0) {
                    rl_m032_025F0(obj, st, poses);
                } else {
                    st->kind = 0;
                }
                st->unk28 = poses[st->kind].unk8;
                obj_anim_set(obj, poses[st->kind].anim, 0.0f);
            }
            break;
        case 16:
        case 17:
            obj_anim_frame_advance(obj, poses[st->kind].speed, rate);
            if (1.0f <= obj->unk28) {
                if (OBJ_STATE(obj, M032SpeakerState)->unkB == 0 || st->radius == 0.0f) {
                    player = func_8000E4D0(0);
                    if (player != NULL) {
                        if (0.0f == st->radius) {
                            st->kind = 10;
                        } else {
                            dx = player->trans.x_position - obj->trans.x_position;
                            dz = player->trans.z_position - obj->trans.z_position;
                            st->kind = 1;
                            st->kind2 = 10;
                            st->yaw = func_80049C84(dx, dz);
                            player = NULL;
                        }
                    } else if (st->unk36 != 0) {
                        rl_m032_025F0(obj, st, poses);
                    } else {
                        st->kind = 0;
                    }
                } else {
                    st->kind = 15;
                }
                st->unk28 = poses[st->kind].unk8;
                obj_anim_set(obj, poses[st->kind].anim, 0.0f);
            }
            break;
        case 18:
            obj_anim_frame_advance(obj, poses[18].speed, rate);
            if (1.0f <= obj->unk28) {
                st->kind = 0;
                st->unk28 = poses[0].unk8;
                obj_anim_set(obj, poses[0].anim, 0.0f);
            }
            break;
    }

    /* the player leaves (the button, m007, or the answer ended) */
    if (player != NULL && st->kind != 13) {
        pdata = player->unk68;
        if (st->unk1 == 0 || st->kind == 8 || st->kind == 9) {
            if ((func_80043510(0) & 0x1000) || func_m007_00DE0() || ended) {
                if (st->kind == 9) {
                    st->kind = 8;
                    st->unk28 = poses[8].unk8;
                    obj_anim_set(obj, poses[8].anim, 0.0f);
                    func_m007_00148(st->unk31, st->unk1);
                } else {
                    rl_m032_031CC = NULL;
                    if (0.0f < st->radiusSq) {
                        dx = st->x - obj->trans.x_position;
                        dz = st->z - obj->trans.z_position;
                        st->kind = 1;
                        st->kind2 = 0;
                        if (st->radiusSq < dx * dx + dz * dz) {
                            st->yaw = func_80049C84(dx, dz);
                        } else {
                            st->yaw = obj->trans.rotation.y_rotation + 0x8000;
                        }
                    } else {
                        st->kind = 2;
                    }
                    st->unk1 = 0;
                    st->unk28 = poses[st->kind].unk8;
                    obj_anim_set(obj, poses[st->kind].anim, obj->unk28);
                    pdata->unk1F9 = 0;
                    func_m007_00D6C();
                }
            }
        }
    }

    st->unk24 = (1.0f - func_80049BEC(0.95f, updateRate)) * (st->unk28 - st->unk24) + st->unk24;
    obj->velocity.z = st->unk24;
    func_8004944C(&obj->trans.rotation, &obj->velocity);
    obj->trans.rotation.y_rotation += l->yaw;
    func_80009A04(obj, obj->velocity.x * rate, obj->velocity.y * rate, obj->velocity.z * rate);
    if (obj->particleEmittersEnabled == 0) {
        obj->particleEmittersEnabled |= l->unk34;
    }
    if (obj->particleEmittersEnabled != 0) {
        inst = ((M032Inst **) obj->modelInstances)[obj->modelIndex];
        if (inst != NULL && inst->unkA != 0) {
            model = inst->model;
            func_8003D21C(inst, model, obj, 1.0f, 0.0f);
            func_800221F0(obj, inst, obj->shading, inst->matrices[inst->matrixIndex]);
            if (model->unk11 > 0) {
                obj_tex_animate(obj, model, inst, inst->unkA);
            }
            inst->unkA = 0;
        }
        func_8005F5AC(obj, updateRate);
    }
    if (st->sound != 0) {
        func_800035E8(st->sound, obj->trans.x_position, obj->trans.y_position, obj->trans.z_position);
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/modules/m032/ro", func_m032_002E8);
#endif

extern u8 *get_settings(void);

/* Whether the speaker's settings flag is still clear (called from 00000 and 002E8 with the speaker's state) */
s32 func_m032_01D2C(M032Speaker *st) {
    s32 byte = st->flag >> 3;
    s32 bit = 0x80 >> (st->flag & 7);

    if (get_settings()[byte + 8] & bit) {
        return FALSE;
    }
    return TRUE;
}

/* Sets the speaker's settings flag (called from 002E8 with the speaker's state) */
void func_m032_01D84(M032Speaker *st) {
    s32 byte = st->flag >> 3;
    s32 bit = 0x80 >> (st->flag & 7);

    get_settings()[byte + 8] |= bit;
}

/* A character's record, as read here */
typedef struct M032Items {
    /* 0x0 */ u8 pad0[0xA];
    /* 0xA */ u16 flags; /* bit per weapon owned */
} M032Items;

/* The game settings, as read here */
typedef struct M032Settings {
    /* 0x000 */ u8 pad0[0x236];
    /* 0x236 */ u16 unk236;
} M032Settings;

extern s32 char_id_of_player(s32 player);
extern M032Items *char_record_lookup(s32 player, s32 character);
extern s32 character_has_item(s32 player, s32 character, s32 item);
extern int player_chars_have_item(s32 item);
extern s32 game_flag_get(s32 flag);

/* Whether the speaker's condition (chosen by its flag byte) holds: game flags, items, the character */
s32 func_m032_01DD8(M032Speaker *st) {
    s32 character;
    M032Items *items;
    M032Settings *settings;

    character = char_id_of_player(0) & 3;
    items = char_record_lookup(0, character);
    settings = (M032Settings *) get_settings();
    switch (st->flag) {
        case 1:
            if (character == 1 && st->unk1) {
                break;
            }
            return FALSE;
        case 2:
            if (character == 1 && settings->unk236 == 0x400) {
                break;
            }
            return FALSE;
        case 3:
            if (!game_flag_get(0x17) && st->unk1) {
                break;
            }
            return FALSE;
        case 4:
            if (!character_has_item(0, character, 1)) {
                break;
            }
            return FALSE;
        case 5:
            if (st->unk1) {
                break;
            }
            return FALSE;
        case 6:
            if (!game_flag_get(0)) {
                break;
            }
            return FALSE;
        case 7:
            if (!player_chars_have_item(0x15)) {
                break;
            }
            return FALSE;
        case 8:
            return TRUE;
        case 9:
            if (!player_chars_have_item(0x11)) {
                break;
            }
            return FALSE;
        case 10:
            if (!character_has_item(0, character, 1)) {
                break;
            }
            return FALSE;
        case 11:
            if (character == 1 && !game_flag_get(0x5F)) {
                break;
            }
            return FALSE;
        case 12:
            if (!game_flag_get(3)) {
                break;
            }
            return FALSE;
        case 13:
            return TRUE;
        case 14:
            if (!game_flag_get(0x20)) {
                break;
            }
            return FALSE;
        case 15:
            return TRUE;
        case 16:
            if (!game_flag_get(0x22)) {
                break;
            }
            return FALSE;
        case 17:
            if (!game_flag_get(0x23)) {
                break;
            }
            return FALSE;
        case 18:
            if (!game_flag_get(0x63)) {
                break;
            }
            return FALSE;
        case 19:
            if (character == 0 && !(items->flags & 0x20)) {
                break;
            }
            return FALSE;
        case 20:
            if (!game_flag_get(0x24)) {
                break;
            }
            return FALSE;
        case 21:
            return TRUE;
    }
    return TRUE;
}

/*
 * Turns `angle` towards `target` the shorter way, an eighth of the way (at most 364) for each of `steps`
 * (the forward difference d becomes the step)
 */
s16 func_m032_02068(s16 angle, s16 target, s16 steps) {
    s32 back;
    s32 d;

    while (steps--) {
        d = (u16) (target - angle);
        back = (u16) (angle - target);
        if (back < d) {
            d = -back >> 3;
            if (d < -364) {
                d = -364;
            }
        } else {
            d = d >> 3;
            if (d > 364) {
                d = 364;
            }
        }
        angle += d;
    }
    return angle;
}

void func_m032_02110(Object *obj, M032BobSetup *setup) {
    M032Bob *b = obj->unk68;

    b->baseY = obj->trans.y_position;
    b->height = setup->height;
    b->phase = 0;
    b->rising = setup->rising;
    if (b->rising != 0) {
        b->phase = -0x3000;
    }
    if (obj->unk70 != NULL) {
        b->baseY -= ((M032Attach *) obj->unk70)->y;
    }
    obj->trans.scale = obj->header->scale * setup->scale;
    OBJ_STATE(obj, M032BobState)->fading = 0;
    OBJ_STATE(obj, M032BobState)->alpha = 255;
}

void func_m032_021B8(Object *obj, s32 updateRate) {
    f32 height;
    Vec3s rot;
    void **model;
    M032Light *light;
    M032Attach *attach;
    M032Bob *b;

    obj->trans.rotation.y_rotation += updateRate << 8;
    b = obj->unk68;
    b->phase += updateRate << 7;
    model = obj->modelInstances[0];
    if (model != NULL && *model != NULL && ((s8 *) *model)[0x4E] != 0) {
        obj_anim_frame_advance(obj, 0.1667f, updateRate);
    }
    height = b->height;
    if (b->rising != 0) {
        if (b->phase >= 0) {
            b->rising = 0;
        } else {
            height = b->rising;
        }
    }
    height = func_80049C34(b->phase) * height + b->baseY - obj->trans.y_position;
    func_80009A04(obj, 0.0f, height, 0.0f);
    obj->particleEmittersEnabled = 1;
    func_8005F5AC(obj, updateRate);
    if (OBJ_STATE(obj, M032BobState)->fading) {
        obj->trans.flags |= 4;
        OBJ_STATE(obj, M032BobState)->alpha -= updateRate * 4;
    }
    if (OBJ_STATE(obj, M032BobState)->alpha <= 0) {
        func_800079B8(obj);
        return;
    }
    if (obj->light != NULL && (light = *(M032Light **) obj->light) != NULL) {
        light->pos.x = 0.0f;
        light->pos.y = 0.0f;
        light->pos.z = -16.0f;
        attach = obj->unk70;
        if (attach != NULL) {
            rot.y_rotation = attach->yRotation - obj->trans.rotation.y_rotation;
            rot.x_rotation = attach->xRotation;
            rot.z_rotation = 0;
            func_8004944C(&rot, &light->pos);
            light->pos.x += attach->x;
            light->pos.y += attach->y;
            light->pos.z += attach->z;
        }
        light_intensity_set(light, ((u8 *) obj->state)[7]);
    }
}

/* Plays one of a line's variants at the speaker, stopping the last one */
void func_m032_0241C(Object *obj, s16 sound, s8 variants) {
    M032Speaker *s = obj->unk68;

    if (s->sound != 0) {
        func_80003614(s->sound);
    }
    if (variants >= 2) {
        sound += func_80048E2C(0, variants - 1);
    }
    func_80003410(sound, obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, 4, &s->sound);
}

/* Says the character's line number `line` */
void func_m032_024C4(Object *obj, s32 line) {
    M032Lines *l = rl_m032_02F24;
    M032Line *e;

    while (l->objectID != obj->objectID && l->objectID >= 0) {
        l++;
    }
    /* &l->lines[line - 1]: the index pre-shifted onto the s16 scaling (4-byte lines) */
    e = (M032Line *) ((s16 *) l->lines + ((line - 1) << 1));
    func_m032_0241C(obj, e->sound, e->variants);
}

/* The character being talked to answers */
void func_m032_02540(void) {
    Object *obj = rl_m032_031CC;
    M032Lines *l;
    M032Speaker *s;

    if (obj != NULL) {
        l = rl_m032_02F24;
        s = obj->unk68;
        while (l->objectID != obj->objectID && l->objectID >= 0) {
            l++;
        }
        if (s->kind == 8) {
            func_m032_0241C(obj, l->lines[5].sound, l->lines[5].variants);
        } else {
            func_m032_0241C(obj, l->lines[6].sound, l->lines[6].variants);
        }
    }
}

/* Where a character walks to, as 025F0 uses it */
typedef struct M032Walk {
    /* 0x00 */ u8 state;
    /* 0x01 */ u8 pad1;
    /* 0x02 */ s16 yaw;
    /* 0x04 */ f32 x;
    /* 0x08 */ f32 y;
    /* 0x0C */ f32 z;
    /* 0x10 */ u8 pad10[0x28 - 0x10];
    /* 0x28 */ f32 speed;
    /* 0x2C */ u8 pad2C[0x33 - 0x2C];
    /* 0x33 */ u8 unk33;
} M032Walk;

/* An animation and its speed */
typedef struct M032Anim {
    /* 0x00 */ u8 pad0[0xE];
    /* 0x0E */ s16 anim;
    /* 0x10 */ u8 pad10[0x14 - 0x10];
    /* 0x14 */ f32 speed;
} M032Anim;

extern s32 func_80049C84(f32 x, f32 z); /* the angle of a direction */

/* Starts walking to the walk's point with animation `anim` (called from 002E8) */
void func_m032_025F0(Object *obj, M032Walk *walk, M032Anim *anim) {
    walk->state = 1;
    walk->unk33 = 0;
    walk->yaw = func_80049C84(walk->x - obj->trans.x_position, walk->z - obj->trans.z_position);
    walk->speed = anim->speed;
    obj_anim_set(obj, anim->anim, obj->unk28);
}

INCLUDE_ASM("asm/nonmatchings/modules/m032", data);

/* (.rodata: C, and the assembly functions' own from ro/) */
