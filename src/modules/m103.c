/*
 * Runlink module 103: a small creature that shrinks while it is hurt and dies at zero health.
 * Family: other object behaviours (docs/runlink.md, "Module families").
 */
#include "common.h"

typedef struct M103Setup {
    u8 pad0[0xA];
    u8 unkA;
    u8 unkB;
    u8 unkC;
    u8 unkD;
} M103Setup;

typedef struct M103Health {
    u8 pad0[0x6];
    s16 unk6;
} M103Health;

typedef struct M103State {
    f32 unk0;
    s16 unk4; /* last health */
    s8 unk6;  /* hurt timer */
    u8 unk7;
} M103State;

typedef struct M103Object {
    u8 pad0[0x8];
    f32 unk8;
    f32 unkC;
    f32 unk10;
    f32 unk14;
    u8 pad18[0x4C - 0x18];
    M103Health * N64P unk4C;
    u8 pad50[0x84 - 0x50];
    s32 unk84;
    M103State unk88;
} M103Object;

extern void obj_collision_spheres_init(M103Object *, s32, s32, s32, s32, s32, s32, f32, f32, f32, f32, s32);
extern void runlink_unload_timer_set(s32 module, u16 timer, u8 value);
extern s32 obj_anim_frame_advance(M103Object *, f32, f32);
extern void obj_spawn_bonus(f32, f32, f32, u8);
extern void func_8005F5AC(M103Object *, s32);
extern void func_800079B8(M103Object *);

s32 D_m103_00240 = 103; /* the module's number */

/* Init: sets scale, collider, a rate, the bonus kind, and remembers the current health */
void func_m103_00000(M103Object *obj, M103Setup *setup) {
    M103State *state = &obj->unk88;

    obj->unk8 = setup->unkA * 0.01f;
    obj_collision_spheres_init(obj, setup->unkB << 8, 1, 1, 0, 0, 0, obj->unk8 * 20.0f, obj->unk8 * 20.0f, -1.0f, 1.0f, 0x11);
    state->unk0 = setup->unkD * 0.001f;
    state->unk4 = obj->unk4C->unk6;
    state->unk6 = 0;
    state->unk7 = setup->unkC;
}

/* Control (every frame): shrinks faster for 15 frames after a hit; at zero health drops a bonus, frees */
void func_m103_00110(M103Object *obj, s32 updateRate) {
    M103State *state;

    runlink_unload_timer_set(D_m103_00240, 2, 2);
    state = &obj->unk88;
    if (obj->unk4C->unk6 > 0) {
        if (obj->unk4C->unk6 < state->unk4) {
            state->unk6 = 15;
        }
        state->unk4 = obj->unk4C->unk6;
        if (state->unk6 > 0) {
            obj_anim_frame_advance(obj, 0.0667f, updateRate);
            state->unk6 -= updateRate;
        } else {
            obj_anim_frame_advance(obj, 0.01f, updateRate);
        }
    } else {
        obj_spawn_bonus(obj->unkC, obj->unk10, obj->unk14, obj->unk88.unk7);
        obj->unk84 = 1;
        func_8005F5AC(obj, 2);
        func_800079B8(obj);
    }
}
