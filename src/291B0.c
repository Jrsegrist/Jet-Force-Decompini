/*
 * Level object behaviours and helpers: spawning from lists, emitters, light objects, colour-cycling sprites,
 * the zone table, damage and distance tests.
 */
#include "common.h"

typedef struct SpawnEntry {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[0x46];
    /* 0x50 */ u8 unk50;
    /* 0x54 */ s32 unk54;
} SpawnEntry;
extern SpawnEntry * N64P * N64P D_800F6B04;
extern s32 D_800F6B08;
void *spawn_object(SpawnEntry *entry, s32 arg1);

/* JFG: spawn entry index at (x, y, z) (0x800285B0). */
void spawn_object_from_list(s16 index, s16 x, s16 y, s16 z, s32 arg4, s32 arg5) {
    SpawnEntry *entry;

    if (index >= D_800F6B08) {
        // the file's one debug string (no code references it); placed here as a guess
        stubbed_printf("explosion %d out of range\n", index);
        return;
    }
    entry = D_800F6B04[index];
    entry->x = x;
    entry->y = y;
    entry->z = z;
    entry->unk50 = arg4;
    entry->unk54 = arg5;
    spawn_object(entry, 1);
}

/* Size: 0x24 bytes */
typedef struct Emitter {
    u8 pad0[0x24];
} Emitter;
typedef struct EmitterObject {
    /* 0x00 */ u8 pad0[0x70];
    /* 0x70 */ Emitter * N64P emitters;
} EmitterObject;
typedef struct EmitterHeader {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ s16 * N64P emitterIDs;
    /* 0x10 */ u8 pad10[0x20];
    /* 0x30 */ u8 emitterCount;
} EmitterHeader;
void emitter_init(Emitter *emitter, s32 behaviourID, s32 particleID);

/* JFG: set up the object's emitters (in the given buffer); returns the bytes used (0x8002863C). */
s32 obj_init_emitter(EmitterObject *obj, Emitter *emitters, EmitterHeader *header) {
    s32 i;

    obj->emitters = emitters;
    for (i = 0; i < header->emitterCount; i++) {
        emitter_init(&obj->emitters[i], (u8) (header->emitterIDs[i] >> 8), (u8) header->emitterIDs[i]);
    }
    return (header->emitterCount * sizeof(Emitter) + 3) & ~3;
}

/* JFG: an object header's light (217C0.c ObjectHeaderLight). Size: 0x18 bytes */
typedef struct LightHeader29 {
    /* 0x00 */ u8 unk0;
    /* 0x01 */ u8 unk1;
    /* 0x02 */ u8 unk2;
    /* 0x03 */ s8 unk3;
    /* 0x04 */ u16 unk4;
    /* 0x06 */ s16 homeX;
    /* 0x08 */ s16 homeY;
    /* 0x0A */ s16 homeZ;
    /* 0x0C */ u16 radius;
    /* 0x0E */ u16 unkE;
    /* 0x10 */ u8 colourR;
    /* 0x11 */ u8 colourG;
    /* 0x12 */ u8 colourB;
    /* 0x13 */ u8 intensity;
    /* 0x14 */ s16 colourCycleID;
    /* 0x16 */ u8 unk16;
    /* 0x17 */ u8 unk17;
} LightHeader29;

/* JFG: an object header's corona (245D0.c CoronaHeader). Size: 0x20 bytes */
typedef struct CoronaHeader29 {
    /* 0x00 */ u8 active;
    /* 0x01 */ u8 size;
    /* 0x02 */ s16 rotation[3];
    /* 0x08 */ f32 offset[3];
    /* 0x14 */ u8 colour[4];
    /* 0x18 */ s16 spriteID;
    /* 0x1A */ s16 unk1A;
    /* 0x1C */ s16 unk1C;
    /* 0x1E */ s8 attachPoint;
    /* 0x1F */ u8 visible;
} CoronaHeader29;

/* JFG: an object entry an explosion spawns (0x22 bytes) */
typedef struct ExplosionSpawn {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[0x22 - 0xA];
} ExplosionSpawn;

/* JFG: an object entry an explosion spawns once, at its time (0x1C bytes) */
typedef struct ExplosionEvent {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ s16 time;
    /* 0x0C */ u8 padC[0x1C - 0xC];
} ExplosionEvent;

/* JFG: the level entry of a light object (also the explosions) */
typedef struct LevelObjectEntry_LightObj {
    /* 0x00 */ u8 pad0[0x10];
    /* 0x10 */ s16 * N64P triggerStart; // per particle trigger: the time span it runs
    /* 0x14 */ s16 * N64P triggerEnd;
    /* 0x18 */ ExplosionSpawn * N64P spawns; // repeated spawns: the time span and the interval
    /* 0x1C */ s16 * N64P spawnEnd;
    /* 0x20 */ u8 * N64P spawnStart;
    /* 0x24 */ u8 * N64P spawnInterval;
    /* 0x28 */ ExplosionEvent * N64P events;
    /* 0x2C */ u8 pad2C[4];
    /* 0x30 */ u8 numTriggers;
    /* 0x31 */ u8 numFlags; // the number of spawns
    /* 0x32 */ u8 numEvents;
    /* 0x33 */ u8 pad33;
    /* 0x34 */ s16 endTime;
    /* 0x36 */ s16 lightRadius;
    /* 0x38 */ s16 lightColourCycle;
    /* 0x3A */ s16 coronaSize;
    /* 0x3C */ s16 coronaColourCycle;
    /* 0x3E */ s16 shakeTimes[3]; // the camera shake: the rate after each of these times
    /* 0x44 */ s16 shakeRates[3];
    /* 0x4A */ s16 zoneSize;
    /* 0x4C */ u8 zoneValue;
    /* 0x4D */ u8 pad4D;
    /* 0x4E */ s16 zoneTime;
    /* 0x50 */ s8 zoneUnk1F;
    /* 0x51 */ u8 pad51[3];
    /* 0x54 */ s32 zoneUnk20;
} LevelObjectEntry_LightObj;

/* JFG: a colour cycle (0x10 bytes) */
typedef struct ColourCycle29 {
    /* 0x00 */ s32 index;
    /* 0x04 */ s32 unk4;
    /* 0x08 */ u8 colour[4]; // set by the colour cycle
    /* 0x0C */ s32 * N64P table;   // table[0]: the number of steps
} ColourCycle29;

/* JFG: the state of a light object */
typedef struct LightObjState {
    /* 0x00 */ s16 unk0;
    /* 0x02 */ u8 pad2[2];
    /* 0x04 */ f32 unk4;
    /* 0x08 */ void * N64P light;
    /* 0x0C */ void * N64P corona;
    /* 0x10 */ ColourCycle29 cycle;
    /* 0x20 */ LevelObjectEntry_LightObj * N64P entry;
    /* 0x24 */ u8 * N64P flags;
    /* 0x28 */ u8 pad28[8];
    /* 0x30 */ u8 flagBuffer[1];
} LightObjState;

/* JFG: an object, reduced to what obj_init_light_object uses */
typedef struct LightObj {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 flags;
    /* 0x08 */ u8 pad8[4];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x3C - 0x18];
    /* 0x3C */ void * N64P unk3C;
    /* 0x40 */ u8 pad40[0x68 - 0x40];
    /* 0x68 */ LightObjState * N64P state;
    /* 0x6C */ u8 pad6C[0x84 - 0x6C];
    /* 0x84 */ s32 triggers; // the particle triggers to run
} LightObj;

void colour_cycle_init(void *cycle, s32 assetID);
void *light_add_from_object_header(LightObj *obj, LightHeader29 *header);
void *corona_add(LightObj *owner, CoronaHeader29 *header);
void zone_add(f32 x, f32 y, f32 z, f32 size, f32 value, f32 time, s32 arg6, s32 arg7);

/* JFG: init a light object from its level entry: a light, a corona (with a colour cycle) and a zone,
   each if the entry has one. */
void obj_init_light_object(LightObj *obj, LevelObjectEntry_LightObj *entry) {
    LightObjState *state;
    s32 i;
    LightHeader29 lightHeader;
    CoronaHeader29 coronaHeader;

    state = obj->state;
    state->corona = NULL;
    state->light = NULL;
    state->flags = state->flagBuffer;
    state->unk0 = 0;
    state->entry = entry;
    state->unk4 = 0;
    obj->flags |= 0x400;
    obj->unk3C = NULL;
    if (entry->shakeTimes[0] == 0) {
        state->unk4 = entry->shakeTimes[0] * 0.003051851f;
    }
    for (i = 0; i < entry->numFlags; i++) {
        state->flags[i] = 0;
    }
    if (entry->lightRadius) {
        lightHeader.unk0 = 1;
        lightHeader.unk1 = 3;
        lightHeader.unk2 = 0x21;
        lightHeader.unk3 = -1;
        lightHeader.unk4 = 0;
        lightHeader.homeX = 0;
        lightHeader.homeY = 0;
        lightHeader.homeZ = 0;
        lightHeader.intensity = 255;
        lightHeader.radius = entry->lightRadius;
        lightHeader.unkE = entry->lightRadius;
        lightHeader.colourCycleID = entry->lightColourCycle;
        lightHeader.unk16 = 0;
        lightHeader.unk17 = 0;
        state->light = light_add_from_object_header(obj, &lightHeader);
    }
    if (entry->coronaSize) {
        colour_cycle_init(&state->cycle, entry->coronaColourCycle);
        coronaHeader.active = 1;
        coronaHeader.spriteID = -1;
        coronaHeader.size = 0;
        coronaHeader.rotation[0] = 0;
        coronaHeader.rotation[1] = 0;
        coronaHeader.rotation[2] = 0;
        coronaHeader.offset[0] = 0.0f;
        coronaHeader.offset[1] = 0.0f;
        coronaHeader.offset[2] = 0.0f;
        coronaHeader.colour[0] = state->cycle.colour[0];
        coronaHeader.colour[1] = state->cycle.colour[1];
        coronaHeader.colour[2] = state->cycle.colour[2];
        coronaHeader.colour[3] = state->cycle.colour[3];
        coronaHeader.unk1A = entry->coronaSize;
        coronaHeader.unk1C = entry->coronaSize;
        coronaHeader.attachPoint = -1;
        state->corona = corona_add(obj, &coronaHeader);
    }
    if (entry->zoneSize && entry->zoneTime && entry->zoneValue) {
        zone_add(obj->x, obj->y, obj->z, entry->zoneSize, entry->zoneValue, entry->zoneTime / 60.0f,
                      entry->zoneUnk1F, entry->zoneUnk20);
    }
}

/* JFG: what an explosion updates in its corona and light */
typedef struct ExplosionCorona {
    /* 0x00 */ u8 pad0[0x38];
    /* 0x38 */ u8 colour[4];
} ExplosionCorona;
typedef struct ExplosionLight {
    /* 0x00 */ u8 pad0[0x48];
    /* 0x48 */ ColourCycle29 cycle;
} ExplosionLight;

void obj_spawn_particle(LightObj *obj, s32 updateRate);
void update_colour_cycle(void *cycle, s32 updateRate);
void corona_free(void *corona);
void light_remove(void *light);
void cam_shake_on(void);
void cam_shake_off(void);
void cam_shake_near_point(f32 x, f32 y, f32 z, f32 radius, f32 strength);
s32 rand_range(s32 min, s32 max);
void free_object(void *obj);

/* JFG: an explosion's update: the particle triggers, repeated and one-off spawns at its position, the camera
 * shake by the time, the corona and the light fading by their colour cycles; at the end time everything goes */
void obj_explosion_update(LightObj *obj, s32 updateRate) {
    LightObjState *state;
    s16 prev;
    UNUSED s32 pad;
    ColourCycle29 *lightCycle;
    LevelObjectEntry_LightObj *entry;
    s32 i;
    ExplosionEvent *event;
    ExplosionSpawn *spawn;
    ExplosionCorona *corona;
    ExplosionLight *light;
    ColourCycle29 *cycle;

    state = obj->state;
    entry = state->entry;
    prev = state->unk0;
    state->unk0 += updateRate;
    obj->triggers = 0;
    for (i = 0; i < entry->numTriggers; i++) {
        if (state->unk0 >= entry->triggerStart[i] && state->unk0 < entry->triggerEnd[i]) {
            obj->triggers |= 1 << i;
        }
    }
    obj_spawn_particle(obj, updateRate);
    for (i = 0; i < entry->numFlags; i++) {
        if (state->unk0 >= entry->spawnStart[i] && state->unk0 < entry->spawnEnd[i]) {
            if (state->flags[i] < updateRate) {
                spawn = &entry->spawns[i];
                spawn->x = obj->x;
                spawn->y = obj->y;
                spawn->z = obj->z;
                state->flags[i] = entry->spawnInterval[i] + state->flags[i] - updateRate;
                spawn_object((SpawnEntry *) spawn, 1);
            } else {
                state->flags[i] -= updateRate;
            }
        }
    }
    event = entry->events;
    for (i = 0; i < entry->numEvents; i++, event++) {
        if (event->time >= prev && state->unk0 >= event->time) {
            event->x = obj->x;
            event->y = obj->y;
            event->z = obj->z;
            spawn_object((SpawnEntry *) event, 1);
        }
    }
    for (i = 0; entry->shakeTimes[i] < state->unk0 && i != 2; i++) {
    }
    state->unk4 += (f32) updateRate * (f32) entry->shakeRates[i] * 0.003051851f;
    corona = state->corona;
    cycle = &state->cycle;
    if (corona != NULL) {
        update_colour_cycle(cycle, updateRate);
        if (cycle->index < *cycle->table - 1) {
            corona->colour[0] = cycle->colour[0];
            corona->colour[1] = cycle->colour[1];
            corona->colour[2] = cycle->colour[2];
            corona->colour[3] = cycle->colour[3];
        } else {
            corona_free(state->corona);
            state->corona = NULL;
        }
    }
    if (state->light != NULL) {
        update_colour_cycle(&state->cycle, updateRate);
        cycle = &((ExplosionLight *) state->light)->cycle;
        // fakematch: the copy sets the order of the two loads' registers
        if (*cycle->table == (lightCycle = cycle)->index + 1) {
            light_remove(state->light);
            state->light = NULL;
        }
    }
    if (state->unk0 >= entry->endTime) {
        cam_shake_on();
        if (state->light != NULL) {
            light_remove(state->light);
        }
        if (state->corona != NULL) {
            corona_free(state->corona);
        }
        free_object(obj);
    } else if (state->unk4 > 2.0f) {
        cam_shake_off();
        cam_shake_near_point(obj->x, obj->y, obj->z, 1000.0f, rand_range(0, state->unk4));
    }
}

/* JFG: the level entry of object 0x73 (0x22 bytes) */
typedef struct LevelObjectEntry73 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 pad3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[2];
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ s16 unk10;
    /* 0x12 */ s16 unk12;
    /* 0x14 */ u8 pad14[4];
    /* 0x18 */ s16 unk18;
    /* 0x1A */ u8 pad1A[2];
    /* 0x1C */ s16 unk1C;
    /* 0x1E */ u8 pad1E[4];
} LevelObjectEntry73;


/* JFG: spawn an object 0x73 at (x, y, z); the four values are scaled by 327.67 (1.0 = 0x7FFF). */
void object73_spawn_at(s16 x, s16 y, s16 z, f32 a, f32 b, f32 c, f32 d, s16 arg7, u8 arg8) {
    LevelObjectEntry73 entry;

    entry.size = sizeof(LevelObjectEntry73);
    entry.objectID = 0x73;
    entry.unkC = a * 327.67f;
    entry.unkE = b * 327.67f;
    entry.unk10 = c * 327.67f;
    entry.unk12 = d * 327.67f;
    entry.x = x;
    entry.unk18 = arg7;
    entry.unk1C = arg8;
    entry.y = y;
    entry.z = z;
    spawn_object((SpawnEntry *) &entry, 1);
}

/* JFG: a 10 byte coloured vertex */
typedef struct ColVertex {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 y;
    /* 0x04 */ s16 z;
    /* 0x06 */ u8 r;
    /* 0x07 */ u8 g;
    /* 0x08 */ u8 b;
    /* 0x09 */ u8 a;
} ColVertex;

extern u8 D_800A11B0;
extern f32 D_800F6B10[20];
f32 func_80049C34(s32 angle); /* sine of a 16-bit angle */
f32 func_80049C30(s32 angle); /* cosine of a 16-bit angle */
void *load_texture(s32 id);
void colour_cycle_init(void *cycle, s32 assetID);

/* JFG: init: (once) the sine/cosine table of 10 angles, then the 40 vertices (white, y 0), the sizes from the
 * entry, the texture and two colour cycles. */
void obj_init_col_vertices(u8 *obj, u8 *entry) {
    u8 *state;
    s32 i;
    f32 scale;

    if (D_800A11B0) {
        f32 *table = D_800F6B10;
        s32 angle;

        for (i = 0, angle = 0; i < 10; i++, angle += 0x1999) {
            *table++ = func_80049C34(angle);
            *table++ = func_80049C30(angle);
        }
        D_800A11B0 = 0;
    }
    state = *(u8 **) (obj + 0x68);
    for (i = 0; i < 40; i++) {
        ((ColVertex *) state)[i].y = 0;
        ((ColVertex *) state)[i].r = 255;
        ((ColVertex *) state)[i].g = 255;
        ((ColVertex *) state)[i].b = 255;
        ((ColVertex *) state)[i].a = 255;
    }
    scale = 0.003051851f;
    *(s16 *) (obj + 2) = *(s16 *) (entry + 0xA);
    *(f32 *) (state + 0x198) = *(s16 *) (entry + 0xE) * scale;
    *(f32 *) (state + 0x194) = *(s16 *) (entry + 0xC) * scale;
    *(f32 *) (state + 0x19C) = *(s16 *) (entry + 0x10) * scale;
    *(f32 *) (state + 0x1A0) = *(s16 *) (entry + 0x12) * scale;
    *(f32 *) (state + 0x1A4) = *(s16 *) (entry + 0x14) * scale;
    *(f32 *) (state + 0x1A8) = *(s16 *) (entry + 0x16) * scale;
    *(s16 *) (state + 0x1D8) = *(s16 *) (entry + 0x18);
    *(u16 *) (state + 0x1D6) = *(u16 *) (entry + 0x1C);
    *(void **) (state + 0x190) = load_texture(*(s16 *) (entry + 0x1A));
    state[0x1DA] = 0;
    *(s16 *) (state + 0x1D4) = entry[0x20] << 8;
    *(s32 *) (state + 0x1CC) = 0;
    *(s32 *) (state + 0x1D0) = 0;
    colour_cycle_init(state + 0x1AC, entry[0x1E]);
    colour_cycle_init(state + 0x1BC, entry[0x1F]);
    *(s32 *) (obj + 0x3C) = 0;
}

/* JFG: a shockwave ring's state (obj_init_col_vertices sets it up) */
typedef struct ShockState {
    /* 0x000 */ ColVertex verts[2][20]; // double-buffered: an inner and an outer vertex for each of 10 angles
    /* 0x190 */ u8 * N64P texture;
    /* 0x194 */ f32 radius;
    /* 0x198 */ f32 innerRadius;
    /* 0x19C */ f32 speed;
    /* 0x1A0 */ f32 innerSpeed;
    /* 0x1A4 */ f32 decay;
    /* 0x1A8 */ f32 innerDecay;
    /* 0x1AC */ u8 cycle1[0x10];
    /* 0x1BC */ u8 cycle2[0x10];
    /* 0x1CC */ s32 texFrame;
    /* 0x1D0 */ s32 texFlags;
    /* 0x1D4 */ u16 alpha;
    /* 0x1D6 */ u16 fade;
    /* 0x1D8 */ s16 timer;
    /* 0x1DA */ u8 buffer;
} ShockState;

/* JFG: a triangle with its texture coordinates (16 bytes) */
typedef struct ShockTri {
    /* 0x00 */ u8 flags;
    /* 0x01 */ u8 vi0, vi1, vi2;
    /* 0x04 */ s16 uv[3][2];
} ShockTri;

void tex_animate_texture(u8 *texture, s32 *frame, s32 *flags, s32 updateRate);
extern s16 D_800F2D60;
extern s16 D_800F2D64;
extern ShockTri D_800F2D68[20];

#ifdef NON_MATCHING
/* JFG: update a shockwave ring: grow both radii (speeds decay per frame), count down or fade out (freed when
   faded), colour cycles, the current buffer's inner/outer vertex rings, the texture u coordinates, the texture
   animation, then swap buffers.
   NON_MATCHING: ROM length and frame since `s32 b` (was 2 words long); the ROM keeps one register holding 10 for
   both the buffer offset multiply and the uv loop bound (a3); here the 10s are separate. */
void func_800291BC(u8 *obj, s32 updateRate) {
    s32 i;
    ColVertex *v;
    f32 *table;
    ShockState *state;
    s32 n;
    f32 size;
    f32 ratio;
    f32 mid;
    s16 hi;
    s16 lo;
    s16 a;
    s32 b; // only ever holds hi or a (s16 values)
    s16 t;
    ShockTri *tri;
    ColVertex *outer;
    s32 k;

    state = *(ShockState **) (obj + 0x68);
    state->radius += state->speed * updateRate;
    state->innerRadius += state->innerSpeed * updateRate;
    for (i = 0; i < updateRate; i++) {
        state->speed *= state->decay;
        state->innerSpeed *= state->innerDecay;
    }
    if (state->timer > 0) {
        state->timer -= updateRate;
    } else {
        n = state->fade * updateRate;
        if (n < state->alpha) {
            state->alpha -= n;
        } else {
            free_object(obj);
            return;
        }
    }
    i = 0;
    update_colour_cycle(state->cycle1, updateRate);
    update_colour_cycle(state->cycle2, updateRate);
    k = state->buffer * 20;
    v = (ColVertex *) ((u8 *) state + k * 10);
    outer = v + 1;
    size = state->radius;
    if (size < 0.0f) {
        size = 0.0f;
    }
    table = D_800F6B10;
    for (; i < 10; i++) {
        outer->x = table[0] * size;
        v->x = table[0] * state->innerRadius;
        outer->z = table[1] * size;
        v->z = table[1] * state->innerRadius;
        table += 2;
        outer += 2;
        v += 2;
    }
    ratio = (state->radius / state->innerRadius) * ((state->texture[0] - 1) << 3);
    mid = (state->texture[0] - 1) << 4;
    D_800F2D60 = hi = mid + ratio;
    D_800F2D64 = lo = mid - ratio;
    D_800F2D68[0].uv[2][0] = hi;
    a = lo;
    b = hi;
    tri = &D_800F2D68[1];
    for (i = 1; i != 10; i++) {
        tri[0].uv[1][0] = a;
        tri[0].uv[2][0] = b;
        tri[1].uv[2][0] = a;
        tri += 2;
        t = a;
        a = b;
        b = t;
    }
    tex_animate_texture(state->texture, &state->texFrame, &state->texFlags, updateRate);
    state->buffer ^= 1;
}
#else
INCLUDE_ASM("asm/nonmatchings/291B0", func_800291BC);
#endif

void *cam_get_active_camera(void);
void mtx_cam_push(Gfx **dList, Mtx **mtx, void *trans, f32 scaleY, f32 offsetY);
void func_80055C00(Gfx **dList, void *model, s32 flags, s32 alpha);
void func_80041DC0(Gfx **dList);
extern u8 D_F2D58[];
extern u8 D_F2E58[];

/* JFG: a 10 byte vertex of the 0x68 block's two buffers */
typedef struct Vertex10 {
    /* 0x00 */ u8 pad0[10];
} Vertex10;

#ifdef NON_MATCHING
/* NON_MATCHING: same length and frame; the colour words' `or` chains are built in another order (the ROM goes
   r, g, b, a; IDO puts a first here) and the temporaries after them differ. The ROM multiplies the buffer index
   by 20 and then by 10, hence `* 20 * sizeof(Vertex10)`. */
/* JFG: draw the object (its 0x68 block): face the camera when 0x2 is set, colours from the block, the model at
 * 0x190, then its two 20-vertex buffers (the current one at 0x1DA) with the textures at D_F2D58/D_F2E58. */
/* A colour command (gDPSetEnvColor/gDPSetPrimColor with m = l = 0) without _SHIFTL's masks */
#define COLOUR_CMD(pkt, cmd, r, g, b, a)                                         \
    {                                                                            \
        Gfx *_g = (Gfx *) (pkt);                                                 \
        _g->words.w0 = (cmd);                                                    \
        _g->words.w1 = ((r) << 24) | ((g) << 16) | ((b) << 8) | ((a) & 0xFF);    \
    }
void func_80029688(Gfx **dList, Mtx **mtx, u8 *obj) {
    Gfx *gfx;
    Mtx *mats;
    u8 *state;
    void *cam;

    gfx = *dList;
    mats = *mtx;
    gDPPipeSync(gfx++);
    if (*(s16 *) (obj + 2) != 0) {
        cam = cam_get_active_camera();
        *(s16 *) obj = -*(s16 *) cam;
    }
    state = *(u8 **) (obj + 0x68);
    if (*(s16 *) (*(u8 **) (state + 0x190) + 6) & 0x40) {
        COLOUR_CMD(gfx++, 0xFB000000, state[0x1B4], state[0x1B5], state[0x1B6], *(s32 *) (state + 0x1D0));
    } else {
        COLOUR_CMD(gfx++, 0xFB000000, state[0x1B4], state[0x1B5], state[0x1B6], 255);
    }
    COLOUR_CMD(gfx++, 0xFA000000, state[0x1C4], state[0x1C5], state[0x1C6], *(u16 *) (state + 0x1D4) >> 8);
    mtx_cam_push(&gfx, &mats, obj, 1.0f, 0.0f);
    func_80055C00(&gfx, *(void **) (state + 0x190), 0x20E, *(s32 *) (state + 0x1D0) << 8);
    {
        Gfx *_g = gfx++;
        _g->words.w0 =
            ((((OS_K0_TO_PHYSICAL(state + state[0x1DA] * 20 * sizeof(Vertex10)) & 6) | 0xA0) & 0xFF) << 16) | 0x040000D0;
        _g->words.w1 = OS_K0_TO_PHYSICAL(state + state[0x1DA] * 20 * sizeof(Vertex10));
    }
    {
        Gfx *_g = gfx++;
        _g->words.w1 = (u32) D_F2D58;
        _g->words.w0 = 0x05F10100;
    }
    {
        Gfx *_g = gfx++;
        _g->words.w1 = (u32) D_F2E58;
        _g->words.w0 = 0x05310040;
    }
    func_80041DC0(&gfx);
    gDPSetEnvColor(gfx++, 255, 255, 255, 255);
    gDPSetPrimColor(gfx++, 0, 0, 255, 255, 255, 255);
    *dList = gfx;
    *mtx = mats;
}
#undef COLOUR_CMD
#else
INCLUDE_ASM("asm/nonmatchings/291B0", func_80029688);
#endif

/* A sprite object with two colour cycles, set up from its level entry */
typedef struct ChromaSpriteState {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 y;
    /* 0x04 */ s16 z;
    /* 0x06 */ s16 age;
    /* 0x08 */ u8 opacity;
    /* 0x09 */ u8 animRate;
    /* 0x0A */ u8 padA[6];
    /* 0x10 */ u8 colourCycle1[0x10];
    /* 0x20 */ u8 colourCycle2[0x10];
    /* 0x30 */ void * N64P entry;
} ChromaSpriteState;
typedef struct ChromaSpriteObject {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ s16 unk4;
    /* 0x06 */ u8 pad6[2];
    /* 0x08 */ f32 scale;
    /* 0x0C */ u8 padC[0x28 - 0xC];
    /* 0x28 */ f32 animFrame;
    /* 0x2C */ u8 pad2C[0x39 - 0x2C];
    /* 0x39 */ u8 opacity;
    /* 0x3A */ u8 pad3A[2];
    /* 0x3C */ s32 unk3C;
    /* 0x40 */ u8 pad40[0x28];
    /* 0x68 */ ChromaSpriteState * N64P data;
    /* 0x6C */ void * N64P * N64P sprite;
} ChromaSpriteObject;
typedef struct ChromaSpriteEntry {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[2];
    /* 0x0C */ s16 lifetime;
    /* 0x0E */ s16 spriteID;
    /* 0x10 */ u8 pad10[2];
    /* 0x12 */ u16 scale;
    /* 0x14 */ u8 fadeOut;
    /* 0x15 */ u8 fadeIn;
    /* 0x16 */ u8 unk16;
    /* 0x17 */ u8 colourCycle1;
    /* 0x18 */ u8 colourCycle2;
    /* 0x19 */ u8 pad19;
    /* 0x1A */ u16 spin;
} ChromaSpriteEntry;
void sprite_free(void *sprite);
void *tex_load_sprite(s32 spriteID, s32 arg1);
void colour_cycle_init(void *cycle, s32 assetID);

/* JFG: (re)set a sprite object from its entry (0x8002993C). */
void chroma_sprite_reset(ChromaSpriteObject *obj, ChromaSpriteEntry *entry) {
    ChromaSpriteState *data = obj->data;

    sprite_free(*obj->sprite);
    *obj->sprite = tex_load_sprite(entry->spriteID, 0);
    obj->scale = entry->scale * 0.001f;
    data->x = entry->x;
    data->y = entry->y;
    data->z = entry->z;
    data->opacity = 0;
    data->age = 0;
    data->animRate = entry->unk16;
    data->entry = entry;
    obj->unk3C = 0;
    colour_cycle_init(data->colourCycle1, entry->colourCycle1);
    colour_cycle_init(data->colourCycle2, entry->colourCycle2);
}

void free_object(void *obj);
void update_colour_cycle(void *cycle, s32 updateRate);
s32 sprite_anim_advance(void *sprite, s32 *flags, u32 updateRate, f32 *frame, u32 speed); // animate a sprite

/* JFG: the sprite object's loop: fade in, then after its lifetime fade out and free it; spin and animate. */
void obj_loop_chroma_sprite(ChromaSpriteObject *obj, s32 updateRate) {
    ChromaSpriteState *data;
    ChromaSpriteEntry *entry;
    void *sprite;
    s32 flags;
    u16 opacity;
    s32 fade;

    flags = 1;
    data = obj->data;
    sprite = *obj->sprite;
    entry = (ChromaSpriteEntry *) data->entry;
    if (sprite == NULL) {
        free_object(obj);
        return;
    }
    data->age += updateRate;
    if (data->age >= entry->lifetime) {
        fade = updateRate;
        fade *= entry->fadeOut;
        if (fade < data->opacity) {
            data->opacity -= fade;
        } else {
            free_object(obj);
            return;
        }
    } else if (data->opacity < 0xFF) {
        opacity = data->opacity + updateRate * entry->fadeIn;
        if (opacity >= 0x100) {
            opacity = 0xFF;
        }
        data->opacity = opacity;
    }
    obj->unk4 += updateRate * entry->spin;
    obj->opacity = data->opacity;
    update_colour_cycle(data->colourCycle1, updateRate);
    update_colour_cycle(data->colourCycle2, updateRate);
    sprite_anim_advance(sprite, &flags, data->animRate, &obj->animFrame, updateRate);
}

/* A sphere (centre and radius) in a fixed table of 16. Size: 0x24 bytes */
typedef struct Zone {
    /* 0x00 */ f32 x;
    /* 0x04 */ f32 y;
    /* 0x08 */ f32 z;
    /* 0x0C */ f32 size;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ f32 value;
    /* 0x18 */ f32 unk18;
    /* 0x1C */ s16 unk1C; // frames left (0: unused)
    /* 0x1E */ u8 unk1E;
    /* 0x1F */ s8 unk1F; // weapon for the kill count (100: none)
    /* 0x20 */ void * N64P unk20; // the object that made the zone
} Zone;
extern Zone D_800F6B60[16];
extern s32 D_800A11B4;

/* JFG: mark all 16 zones unused and zero D_800A11B4 (the zone test is skipped while it is zero) (0x80029B78). */
void zones_reset(void) {
    Zone *zone = D_800F6B60;
    s32 i = 16;
    while (i--) {
        zone->unk1C = 0;
        zone++;
    }
    D_800A11B4 = 0;
}

/* JFG: add a zone: the first unused one, or (all 16 in use) the one with the smallest value. */
void zone_add(f32 x, f32 y, f32 z, f32 size, f32 value, f32 time, s32 arg6, s32 arg7) {
    Zone *zone = D_800F6B60;
    Zone *other;
    s32 i;

    i = 15; // before the test: IDO then keeps both loops' `15 != 0` guards
    if (D_800A11B4 < 16) {
        while (i-- && zone->unk1C != 0) {
            zone++;
        }
        D_800A11B4++;
    } else {
        other = &D_800F6B60[1];
        while (i--) {
            if (other->value < zone->value) {
                zone = other;
            }
            other++;
        }
    }
    zone->x = x;
    zone->y = y;
    zone->z = z;
    zone->size = size;
    zone->unk10 = 16384.0f / size;
    zone->unk1C = time * 60.0f;
    zone->value = value;
    zone->unk18 = value / zone->unk1C;
    zone->unk1E = 1;
    zone->unk1F = arg6;
    zone->unk20 = (void *) arg7; // NOT PORTABLE: callers pass the owner object as an s32
}

/* The parts of an object func_80029CFC reads */
typedef struct ZoneObjHeader {
    /* 0x00 */ u8 pad0[0x14];
    /* 0x14 */ u16 flags; // 0x2000: zones act on the object
} ZoneObjHeader;

/* the object's hit data (0x4C) */
typedef struct ZoneHitData {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 health;
    /* 0x08 */ u8 flag7 : 1;
    /* 0x08 */ u8 flag6 : 1;
    /* 0x08 */ u8 behind : 1; // the zone is behind the object (more than 90 degrees off its yaw)
    /* 0x08 */ u8 flags0 : 5;
    /* 0x09 */ u8 pad9[3];
    /* 0x0C */ f32 pos[3];
    /* 0x18 */ u8 pad18[0xC];
    /* 0x24 */ f32 radius;
    /* 0x28 */ f32 height; // half height of the cylinder (mode 2)
    /* 0x2C */ u8 pad2C[4];
    /* 0x30 */ u8 mode;    // 1: sphere, 2: cylinder
    /* 0x31 */ u8 pad31[0x3C - 0x31];
    /* 0x3C */ s32 unk3C;
} ZoneHitData;

typedef struct ZoneCrate {
    /* 0x00 */ u8 pad0[2];
    /* 0x02 */ s16 health;
    /* 0x04 */ f32 radius;
} ZoneCrate;

typedef struct ZoneRacer {
    /* 0x000 */ u8 pad0[0x536];
    /* 0x536 */ s16 damage;
} ZoneRacer;

typedef struct ZoneOwner {
    /* 0x00 */ u32 unk4 : 28;
    /* 0x00 */ u32 noKill : 1; // no kill is counted
    /* 0x00 */ u32 unk0 : 3;
} ZoneOwner;

typedef struct ZoneState {
    /* 0x000 */ u8 pad0[0x12A];
    /* 0x12A */ u8 hit;
    /* 0x12B */ u8 pad12B[5];
    /* 0x130 */ s16 damage;
} ZoneState;

/* JFG: the object's bounce state's flag byte (53C0.c Bounce53.flags; `resting` is its 2, at rest).
   Port: IDO lays bit-fields out from the top bit, host compilers from the low bit, and 53C0.c and 7A7D0.c test and
   clear the same byte with masks (`flags & 2`, `&= ~2`). So a host build (PORT_HOST) declares the fields in reverse,
   which puts each at IDO's bit; under IDO it is the original declaration (the ROM is unchanged). */
#ifdef PORT_HOST
typedef struct ZonePush {
    /* 0x00 */ u8 flags0 : 1;
    /* 0x00 */ u8 resting : 1;
    /* 0x00 */ u8 flags7 : 6;
} ZonePush;
#else
typedef struct ZonePush {
    /* 0x00 */ u8 flags7 : 6;
    /* 0x00 */ u8 resting : 1;
    /* 0x00 */ u8 flags0 : 1;
} ZonePush;
#endif

typedef struct ZoneObj {
    /* 0x00 */ s16 yaw;
    /* 0x02 */ u8 pad2[0xA];
    /* 0x0C */ f32 pos[3];
    /* 0x18 */ u8 pad18[4];
    /* 0x1C */ f32 velX;
    /* 0x20 */ f32 velY;
    /* 0x24 */ f32 velZ;
    /* 0x28 */ u8 pad28[0x18];
    /* 0x40 */ ZoneObjHeader * N64P header;
    /* 0x44 */ u8 pad44[4];
    /* 0x48 */ s16 behaviourID;
    /* 0x4A */ u8 pad4A[2];
    /* 0x4C */ ZoneHitData * N64P hitData;
    /* 0x50 */ u8 pad50[0xC];
    /* 0x5C */ ZoneState * N64P state;
    /* 0x60 */ u8 pad60[8];
    /* 0x68 */ void * N64P unk68; // ZoneCrate, ZoneRacer or ZoneOwner by behaviour
    /* 0x6C */ u8 pad6C[0x10];
    /* 0x7C */ ZonePush * N64P push;
    /* 0x80 */ u8 pad80[8];
    /* 0x88 */ s32 unk88;
} ZoneObj;

struct WaveObject;
struct SphereObject;
struct DamageObject;
struct BoxObject;
extern s32 D_800A333C;
extern s32 D_800A3348;
extern ZoneObj * N64P D_800A3340;
extern void * N64P D_800A3344;
ZoneObj **objGetObjList(s32 *start, s32 *end);
f32 sqrtf(f32 x);
s32 func_80049C84(f32 x, f32 z); // arctangent as a 16-bit angle
s32 func_80049D80(s32 a, s32 b); // b - a wrapped to -0x8000..0x7FFF (hand-written asm: takes and returns full words)
void stats_kill_add(s32 weapon);
s32 multiplayer_score_kill(ZoneObj *killer, ZoneObj *victim);
void func_80054530(ZoneObj *obj, Zone *zone, f32 strength); // a module function (patched in by the runtime linker)
void wave_vector_scale(struct WaveObject *obj, f32 t, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz);
f32 sphere_distance_min(f32 *pos, struct SphereObject *obj, f32 maxDist);
s32 obj_apply_damage(struct DamageObject *obj, s32 damage);
s32 func_8002AC3C(struct BoxObject *obj, f32 *sphere, f32 *distSq);

/* JFG: the zones act on the objects that take them (header flag 0x2000): each object's sphere or cylinder (by
 * behaviour) is tested against every zone in use, and a hit damages or pushes it by the zone's value scaled by
 * the cosine of the distance; then every zone in use runs down its frames and value. */
void func_80029CFC(s32 updateRate) {
    ZoneObj *obj;
    s32 first;
    s32 count;
    ZoneHitData *hitData;
    ZonePush *push;
    s32 mode;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 ox;
    f32 oy;
    f32 oz;
    f32 dist;
    f32 radius;
    f32 halfHeight;
    f32 range;
    f32 height;
    f32 strength;
    f32 rate;
    f32 *centre;
    Zone *zone;
    s32 i;
    s32 hit;
    s32 prev;
    ZoneObj **list;
    ZoneRacer *racer;
    ZoneCrate *crate;
    s16 diff;
    ZoneOwner *owner;

    if (D_800A11B4 > 0) {
        list = objGetObjList(&first, &count);
        rate = updateRate;
        D_800A333C = 4;
        D_800A3348 = 1;
        D_800A3340 = NULL;
        D_800A3344 = NULL;
        while (first < count) {
            obj = list[first++];
            hitData = obj->hitData;
            if (obj->header->flags & 0x2000) {
                D_800A3340 = obj;
                D_800A3344 = (u8 *) obj->header + 4;
                D_800A3348 = 1;
                mode = -1;
                push = NULL;
                switch (obj->behaviourID) {
                    case 0xA6:
                    case 0xA7:
                        if (hitData != NULL) {
                            radius = hitData->radius;
                            centre = obj->pos;
                            mode = 1;
                        }
                        break;
                    case 0x14:
                        crate = obj->unk68;
                        if (crate != NULL) {
                            radius = crate->radius;
                            centre = obj->pos;
                            mode = 1;
                        }
                        break;
                    case 1:
                    case 0x18:
                        if (hitData != NULL) {
                            radius = hitData->radius;
                            halfHeight = hitData->height;
                            mode = hitData->mode;
                            centre = hitData->pos;
                        }
                        break;
                    case 0x4E:
                    case 0x5B:
                    case 0x74:
                    case 0x84:
                        mode = 0xFF;
                        break;
                    case 0x6C:
                        radius = hitData->radius;
                        halfHeight = hitData->height;
                        mode = hitData->mode;
                        centre = hitData->pos;
                        break;
                    default:
                        push = obj->push;
                        if (push != NULL) {
                            radius = 0;
                            centre = obj->pos;
                            mode = 1;
                        }
                        break;
                }
                if (mode != -1) {
                    zone = D_800F6B60;
                    i = 16;
                    while (i--) {
                        // a zone not in use (or not marked for a pushed object) is skipped without moving on to
                        // the next one, as in the ROM
                        if (zone->unk1C <= 0) {
                            continue;
                        }
                        if (push != NULL && !(zone->unk1E & 1)) {
                            continue;
                        }
                        if (mode == 0xFF) {
                            radius = 0;
                            hit = func_8002AC3C((struct BoxObject *) obj, (f32 *) zone, &dist);
                        } else {
                            dx = centre[0] - zone->x;
                            dy = centre[1] - zone->y;
                            hit = FALSE;
                            range = zone->size + radius;
                            dz = centre[2] - zone->z;
                            if (mode == 2) {
                                height = zone->size + halfHeight;
                            }
                            range *= range;
                            dist = dx * dx + dz * dz;
                            if (dist < range) {
                                dist += dy * dy;
                                if (mode != 2) {
                                    if (dist < range) {
                                        hit = TRUE;
                                    }
                                } else if (-height < dy && dy < height) {
                                    hit = TRUE;
                                }
                            }
                        }
                        if (hit) {
                            if (hitData != NULL) {
                                hitData->unk3C = 0;
                            }
                            dist = sqrtf(dist) - radius;
                            if (dist < 0.0f) {
                                dist = 0.0f;
                            }
                            strength = zone->value * rate;
                            switch (obj->behaviourID) {
                                case 0xA6:
                                case 0xA7:
                                    strength *= func_80049C30(zone->unk10 * dist);
                                    hitData->health -= (s32) strength;
                                    break;
                                case 0x14:
                                    strength *= func_80049C30(zone->unk10 * dist);
                                    crate->health -= (s32) strength;
                                    if (crate->health < 0) {
                                        crate->health = 0;
                                    }
                                    break;
                                case 1:
                                    dist = sphere_distance_min((f32 *) zone, (struct SphereObject *) hitData, dist);
                                    strength *= func_80049C30(zone->unk10 * dist);
                                    if (hitData->health >= 0x100) {
                                        racer = obj->unk68;
                                        racer->damage += obj_apply_damage((struct DamageObject *) hitData, (s32) strength);
                                        if (hitData->health < 0x100 && zone->unk20 != 0) {
                                            multiplayer_score_kill(zone->unk20, obj);
                                        }
                                    }
                                    break;
                                case 0x18:
                                    dist = sphere_distance_min((f32 *) zone, (struct SphereObject *) hitData, dist);
                                    strength *= func_80049C30(zone->unk10 * dist);
                                    diff = func_80049D80(obj->yaw, func_80049C84(dx, dz));
                                    hitData->behind = diff >= 0x4000 || diff < -0x3FFF;
                                    prev = hitData->health;
                                    obj_apply_damage((struct DamageObject *) hitData, (s32) strength);
                                    if (hitData->health <= 0) {
                                        owner = obj->unk68;
                                        if (zone->unk1F != 100 && prev > 0 && !owner->noKill) {
                                            stats_kill_add(zone->unk1F);
                                        }
                                    }
                                    break;
                                case 0x4E:
                                case 0x74:
                                    if (obj->state != NULL) {
                                        strength *= func_80049C30(zone->unk10 * dist);
                                        obj->state->hit = 1;
                                        obj->state->damage += (s32) strength;
                                    }
                                    break;
                                case 0x5B:
                                case 0x84:
                                    strength *= func_80049C30(zone->unk10 * dist);
                                    obj->unk88 += (s32) strength;
                                    break;
                                case 0x6C:
                                    func_80054530(obj, zone, strength);
                                    break;
                                default:
                                    if (push != NULL) {
                                        wave_vector_scale((struct WaveObject *) zone, dist, dx, dy, dz, &ox, &oy, &oz);
                                        obj->velX += ox;
                                        obj->velY += oy;
                                        obj->velZ += oz;
                                        push->resting = 0;
                                    }
                                    break;
                            }
                        }
                        zone++;
                    }
                }
                D_800A3348 = 4;
            }
        }
        zone = D_800F6B60;
        i = 16;
        while (i--) {
            if (zone->unk1C != 0) {
                zone->unk1C -= updateRate;
                zone->unk1E &= ~1;
                if (zone->unk1C <= 0) {
                    zone->unk1C = 0;
                    D_800A11B4--;
                } else {
                    zone->value -= zone->unk18 * rate;
                }
            }
            zone++;
        }
    }
}

/* JFG: TRUE if a sphere of the given radius at the point touches a zone in use (the zone's own size is left out with ignoreSize). */
s32 zone_sphere_touches(f32 x, f32 y, f32 z, f32 radius, s32 ignoreSize) {
    Zone *zone;
    s32 i;
    s32 hit = FALSE;
    f32 dx, dy, dz;
    f32 r;

    if (D_800A11B4 != 0) {
        zone = D_800F6B60;
        i = 16;
        while (i--) {
            if (zone->unk1C != 0) {
                dx = zone->x - x;
                dy = zone->y - y;
                dz = zone->z - z;
                r = radius;
                if (!ignoreSize) {
                    r += zone->size;
                }
                r *= r;
                if (dx * dx + dy * dy + dz * dz < r) {
                    i = 0;
                    hit = TRUE;
                }
            }
            zone++;
        }
    }
    return hit;
}

f32 func_80049C30(s32 angle); // cosine of a 16-bit angle
f32 sqrtf(f32 x);

typedef struct WaveObject {
    /* 0x00 */ u8 pad0[0x10];
    /* 0x10 */ f32 unk10; // angle speed
    /* 0x14 */ f32 unk14; // amplitude
} WaveObject;

/* JFG: scale (x, y, z) to a length of at least 1 times the object's wave value at time t; y is kept at least
 * 1.5 away from 0. */
void wave_vector_scale(WaveObject *obj, f32 t, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz) {
    f32 scale;
    f32 k;

    scale = x * x + y * y + z * z;
    if (scale != 0.0f) {
        scale = 1.0f / sqrtf(scale);
        k = func_80049C30(obj->unk10 * t) * (0.1f * obj->unk14);
        if (k < 1.0f) {
            k = 1.0f;
        }
        scale *= k;
    }
    *ox = x * scale;
    *oy = y * scale;
    *oz = z * scale;
    if (*oy >= 0.0f) {
        if (*oy < 1.5f) {
            *oy = 1.5f;
        }
    } else if (*oy > -1.5f) {
        *oy = -1.5f;
    }
}

/* JFG: a collision sphere of an object (0x34 bytes) */
typedef struct HitSphere {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0xC];
    /* 0x24 */ f32 radius;
    /* 0x28 */ u8 pad28[0xC];
} HitSphere;

typedef struct SphereObject {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0xC];
    /* 0x24 */ f32 radius;
    /* 0x28 */ u8 pad28[0x32 - 0x28];
    /* 0x32 */ s16 numSpheres;
    /* 0x34 */ u8 pad34[0xC];
    /* 0x40 */ HitSphere * N64P spheres;
} SphereObject;

f32 sqrtf(f32 x);

/* JFG: the distance from pos to the nearest surface of the object's spheres (the object itself when it has
 * none), at most maxDist and at least 0. */
f32 sphere_distance_min(f32 *pos, SphereObject *obj, f32 maxDist) {
    s32 n;
    HitSphere *sphere;
    f32 x, y, z, r;

    if (obj->numSpheres == 0) {
        n = 1;
        sphere = NULL;
    } else {
        sphere = obj->spheres;
        n = obj->numSpheres;
    }
    while (n--) {
        if (sphere == NULL) {
            x = obj->x;
            y = obj->y;
            z = obj->z;
            r = obj->radius;
        } else {
            x = sphere->x;
            y = sphere->y;
            z = sphere->z;
            r = sphere->radius;
            sphere++;
        }
        x -= pos[0];
        y -= pos[1];
        z -= pos[2];
        r = sqrtf(x * x + y * y + z * z) - r;
        if (r < maxDist) {
            maxDist = r;
        }
    }
    if (maxDist < 0.0f) {
        maxDist = 0.0f;
    }
    return maxDist;
}

/* JFG: a hit part of an object (0x34 bytes; HitSphere viewed for damage) */
typedef struct HitPart {
    /* 0x00 */ u8 pad0[0x2C];
    /* 0x2C */ s16 damage;
    /* 0x2E */ u8 pad2E;
    /* 0x2F */ u8 percent;
    /* 0x30 */ u32 unk31 : 1;
    /* 0x30 */ u32 unk30 : 1;
    /* 0x30 */ u32 unk29 : 1;
    /* 0x30 */ u32 unk0 : 29;
} HitPart;

typedef struct DamageObject {
    /* 0x00 */ u8 pad0[0x6];
    /* 0x06 */ s16 health;
    /* 0x08 */ u32 unk31 : 1;
    /* 0x08 */ u32 unk30 : 1;
    /* 0x08 */ u32 unk0 : 30;
    /* 0x0C */ u8 padC[0x2C - 0xC];
    /* 0x2C */ s16 damage;
    /* 0x2E */ u8 pad2E;
    /* 0x2F */ u8 percent;
    /* 0x30 */ u8 pad30;
    /* 0x31 */ s8 lastPart;
    /* 0x32 */ s16 numParts;
    /* 0x34 */ u8 pad34[0xC];
    /* 0x40 */ HitPart * N64P parts;
} DamageObject;

/* JFG: applies damage to the object, or shared out over its hit parts (scaled by each one's percent);
 * returns the damage dealt. */
s32 obj_apply_damage(DamageObject *obj, s32 damage) {
    s32 total;
    s32 n;
    s32 share;
    s32 dealt;
    HitPart *part;

    if (damage <= 0) {
        return 0;
    }
    total = 0;
    if (obj->numParts == 0) {
        if (!obj->unk30) {
            if (obj->percent != 100) {
                damage = (obj->percent * damage * 164) >> 14;
            }
            total = damage;
            obj->damage += damage;
            obj->health -= damage;
        }
    } else {
        part = obj->parts;
        share = damage / obj->numParts;
        n = obj->numParts;
        while (n--) {
            if (n == 0) {
                share = damage;
            }
            if (!part->unk29 && !part->unk30) {
                dealt = share;
                if (part->percent != 100) {
                    dealt = (part->percent * share * 164) >> 14;
                }
                total += dealt;
                obj->lastPart = part - obj->parts;
                damage -= share;
                part->damage += dealt;
                obj->health -= dealt;
            }
            part++;
        }
        if (total != 0) {
            obj->health -= damage;
            total += damage;
        }
    }
    return total;
}

f32 func_80049C34(s32 angle); // sine of a 16-bit angle

/* JFG: an object model with a bounding box */
typedef struct BoxModel {
    /* 0x00 */ u8 pad0[0x8C];
    /* 0x8C */ s16 bounds[6]; // min x, y, z, max x, y, z
} BoxModel;

typedef struct BoxObject {
    /* 0x00 */ s16 yaw;
    /* 0x02 */ u8 pad2[6];
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x3A - 0x18];
    /* 0x3A */ s8 modelIndex;
    /* 0x3B */ u8 pad3B[0x6C - 0x3B];
    /* 0x6C */ BoxModel * N64P * N64P models;
} BoxObject;

/* JFG: whether a sphere (x, y, z, radius) touches the object's current model's bounding box (turned by its yaw,
 * scaled); the squared distance outside the box goes to distSq (0 inside). */
s32 func_8002AC3C(BoxObject *obj, f32 *sphere, f32 *distSq) {
    s32 outside;
    f32 lx;
    f32 ly;
    f32 lz;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 lo;
    f32 hi;
    f32 d;
    f32 scale;
    f32 s;
    f32 c;
    s16 *bounds;
    BoxModel *model;

    model = obj->models[obj->modelIndex];
    if (model == NULL) {
        return 0;
    }
    scale = obj->scale;
    outside = 0;
    s = func_80049C34(-obj->yaw);
    c = func_80049C30(-obj->yaw);
    dx = sphere[0] - obj->x;
    dz = sphere[2] - obj->z;
    bounds = model->bounds;
    if (model) {} // model is set here
    lx = dx * c + dz * s;
    ly = sphere[1] - obj->y;
    lz = dz * c - dx * s;
    dx = 0.0f;
    lo = bounds[0] * scale;
    hi = bounds[3] * scale;
    if (lx < lo) {
        dx = lo - lx;
        outside = 1;
    } else if (hi < lx) {
        dx = lx - hi;
        outside = 1;
    }
    dy = 0.0f;
    lo = bounds[1] * scale;
    hi = bounds[4] * scale;
    if (ly < lo) {
        dy = lo - ly;
        outside = 1;
    } else if (hi < ly) {
        dy = ly - hi;
        outside = 1;
    }
    dz = 0.0f;
    lo = bounds[2] * scale;
    hi = bounds[5] * scale;
    if (lz < lo) {
        dz = lo - lz;
        outside = 1;
    } else if (hi < lz) {
        dz = lz - hi;
        outside = 1;
    }
    if (!outside) {
        *distSq = 0.0f;
        return 1;
    }
    d = dx * dx + dy * dy + dz * dz;
    *distSq = d;
    hi = sphere[3] * sphere[3]; // hi reused for the radius squared
    if (d < hi) {
        return 1;
    }
    return 0;
}
