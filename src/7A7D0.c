/*
 * Object collision: collision spheres, pushing objects apart, line tests and box cells.
 */
#include "common.h"

typedef struct Vec3f {
    f32 x, y, z;
} Vec3f;

typedef struct Obj7EHeader {
    /* 0x00 */ u8 pad0[0x71];
    /* 0x71 */ s8 unk71;
} Obj7EHeader;

typedef struct Obj7EData {
    /* 0x000 */ f32 mtx[2][4][4];  // JFG: double-buffered inverse transform
    /* 0x080 */ f32 mtx2[2][4][4]; // JFG: double-buffered transform
    /* 0x100 */ f32 bboxMin[3];
    /* 0x10C */ f32 bboxMax[3];
    /* 0x118 */ f32 prevX;
    /* 0x11C */ f32 prevY;
    /* 0x120 */ f32 prevZ;
    /* 0x124 */ s16 prevRoll;
    /* 0x126 */ s16 prevPitch;
    /* 0x128 */ s16 prevYaw;
    /* 0x12A */ u8 unk12A;
    /* 0x12B */ u8 mtxIndex;
    /* 0x12C */ s16 unk12C;
    /* 0x12E */ s16 unk12E;
    /* 0x130 */ s16 unk130;
    /* 0x132 */ u8 unk132;
    /* 0x133 */ u8 modelIndex;
    /* 0x134 */ struct ObjContact7E * N64P contacts; // JFG: up to 10 records of what touched the object (unk132 used)
} Obj7EData;

typedef struct Obj7E {
    /* 0x00 */ s16 yaw;
    /* 0x02 */ s16 pitch;
    /* 0x04 */ s16 roll;
    /* 0x06 */ u8 pad6[2];
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x1C - 0x18];
    /* 0x1C */ f32 unk1C; // JFG: copied into an object's contact record (func_8007F280)
    /* 0x20 */ f32 unk20;
    /* 0x24 */ f32 unk24;
    /* 0x28 */ u8 pad28[0x2E - 0x28];
    /* 0x2E */ s16 segmentID;
    /* 0x30 */ u8 pad30[0x3A - 0x30];
    /* 0x3A */ s8 modelIndex;
    /* 0x3B */ u8 pad3B[0x40 - 0x3B];
    /* 0x40 */ Obj7EHeader * N64P header;
    /* 0x44 */ u8 pad44[0x48 - 0x44];
    /* 0x48 */ s16 type;
    /* 0x4A */ s16 unk4A;
    /* 0x4C */ struct Obj7EFlags * N64P flags;
    /* 0x50 */ u8 pad50[0x5C - 0x50];
    /* 0x5C */ Obj7EData * N64P data;
    /* 0x60 */ u8 pad60[0x68 - 0x60];
    /* 0x68 */ struct Obj7EState * N64P state;
    /* 0x6C */ struct Obj7EModel * N64P * N64P modelInstances;
} Obj7E;

/* JFG: one collision sphere of a model: centred on a vertex (0xC bytes) */
typedef struct ModelSphereDef {
    /* 0x00 */ u16 vertex;
    /* 0x02 */ u8 pad2[0x8 - 0x2];
    /* 0x08 */ f32 radius;
} ModelSphereDef;

/* JFG: a model triangle (0x10 bytes, as DKR's Triangle) */
typedef struct Triangle7E {
    /* 0x00 */ u8 flags;
    /* 0x01 */ u8 vi[3];
    /* 0x04 */ s16 uv[3][2];
} Triangle7E;

/* JFG: a model's triangle batch (0x10 bytes; only the fields used here) */
typedef struct ModelBatch7E {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 verticesOffset;
    /* 0x08 */ s16 facesOffset; // the batch's first triangle (DKR facesOffset)
    /* 0x0A */ u8 padA[2];
    /* 0x0C */ u32 flags;
} ModelBatch7E;

/* JFG: a 14-byte record per triangle of a model's collision edge info */
typedef struct EdgeRecord7E {
    /* 0x00 */ u16 plane;         // the triangle's plane in ModelEdges7E.planes
    /* 0x02 */ u16 edgePlanes[3]; // JFG: a plane per edge (bit 15: facing the other way)
    /* 0x08 */ u8 pad8[6];
} EdgeRecord7E;

/* JFG: a plane a*x + b*y + c*z + d = 0 */
typedef struct Plane7E {
    /* 0x00 */ f32 a, b, c, d;
} Plane7E;

/* JFG: a model's collision edge info (only the fields used here) */
typedef struct ModelEdges7E {
    /* 0x00 */ EdgeRecord7E * N64P records; // per triangle
    /* 0x04 */ u32 * N64P cellMasks;        // JFG: per triangle, the box cells it touches (as box_range_cell_mask)
    /* 0x08 */ u8 * N64P edgeFlags; // JFG: per triangle, bit n = edge n is a collision edge
    /* 0x0C */ Plane7E * N64P planes;
} ModelEdges7E;

typedef struct ModelHeader7E {
    /* 0x00 */ u8 pad0[0x16];
    /* 0x16 */ s16 numBatches;
    /* 0x18 */ u8 pad18[0x20 - 0x18];
    /* 0x20 */ Triangle7E * N64P triangles;
    /* 0x24 */ ModelBatch7E * N64P batches;
    /* 0x28 */ u8 pad28[0x38 - 0x28];
    /* 0x38 */ ModelSphereDef * N64P spheres;
    /* 0x3C */ u8 pad3C[0x4E - 0x3C];
    /* 0x4E */ s8 animated; // JFG: sphere positions come from the animated vertex list
    /* 0x4F */ u8 pad4F[0x60 - 0x4F];
    /* 0x60 */ ModelEdges7E * N64P edges;
} ModelHeader7E;

/* JFG: a vertex (0xA bytes) */
typedef struct Vertex7E {
    /* 0x00 */ s16 x, y, z;
    /* 0x06 */ u8 pad6[4];
} Vertex7E;

typedef struct Obj7EModel {
    /* 0x00 */ ModelHeader7E * N64P header;
    /* 0x04 */ Vertex7E * N64P vertices;
    /* 0x08 */ u8 pad8[0xC - 0x8];
    /* 0x0C */ ModelEdges7E * N64P edges; // JFG: this instance's own edge info (else the header's)
    /* 0x10 */ u8 pad10[0x70 - 0x10];
    /* 0x70 */ f32 * N64P animVerts; // JFG: x, y, z per sphere
    /* 0x74 */ u8 pad74[0x8C - 0x74];
    /* 0x8C */ s16 bboxMin[3];
    /* 0x92 */ s16 bboxMax[3];
} Obj7EModel;

typedef struct Obj7EFlags {
    /* 0x00 */ u8 pad0[0x6];
    /* 0x06 */ s16 unk6; // JFG: what objects of types 0xAA and 0xAC add to what they touch's unk130
    /* 0x08 */ u8 pad8[0x2];
    /* 0x0A */ u16 flags;
} Obj7EFlags;

typedef struct Obj7EState {
    /* 0x00 */ s16 unk0;
    /* 0x02 */ u8 pad2[0x1C - 0x2];
    /* 0x1C */ s32 unk1C;
    /* 0x20 */ u8 pad20[0x70 - 0x20];
    /* 0x70 */ struct Obj7E * N64P unk70; // JFG: for object type 0xA2, an object of type 0x76 (func_800809F4)
} Obj7EState;

extern s32 D_801047E0;
extern Obj7E * N64P * N64P D_801047E4;
extern void * N64P D_801047E8;
extern void * N64P D_801047EC;
extern s32 * N64P D_801047F4; // JFG: per entry, an object address (> 0) or 0 for a triangle
extern s16 * N64P D_801047F8; // JFG: per entry, the batch of the triangle
extern s16 * N64P D_801047FC; // JFG: per entry, the triangle
extern struct ObjEdge * N64P D_80104800; // JFG: the object edge list

/* JFG: an object entry of D_801047F4 holds the object's KSEG0 address with bit 31 cleared (so it reads > 0; a
   triangle entry's record address keeps bit 31 set). Under IDO this is the original spelling. On a host build
   (PORT_HOST) RDRAM is mapped at 0x80000000 too, so the address is the same, but it goes through u32 and the
   compiler's uintptr_t so that a 64-bit host zero-extends it instead of sign-extending an s32. */
#ifdef PORT_HOST
#define EDGE_ENTRY_OBJ(e) ((struct Obj7E *) (__UINTPTR_TYPE__) ((u32) (e) | 0x80000000U))
#else
#define EDGE_ENTRY_OBJ(e) ((struct Obj7E *) ((e) | 0x80000000))
#endif
void *mempool_alloc_safe(s32 size, u32 colourTag);
void mempool_free(void *data);

void collision_buffers_alloc(void) {
    D_801047E4 = mempool_alloc_safe(0x140, 0xFFFF);
    D_801047E8 = mempool_alloc_safe(0x400, 0xFFFF);
    D_801047EC = mempool_alloc_safe(0x400, 0xFFFF);
}

/* DKR include/level.h LevelHeader, reduced (JFG offsets) */
typedef struct LevelHeader {
    /* 0x00 */ u8 pad0[0xEE];
    /* 0xEE */ s16 unkEE;
    /* 0xF0 */ s16 unkF0;
} LevelHeader;
LevelHeader *level_header(void);

void collision_level_buffers_alloc(void) {
    LevelHeader *header;

    D_801047E0 = 0;
    header = level_header();
    D_80104800 = mempool_alloc_safe(header->unkF0 * 0x30, 0xFFFF);
    D_801047F4 = mempool_alloc_safe(header->unkEE * 4, 0xFFFF);
    D_801047F8 = mempool_alloc_safe(header->unkEE * 2, 0xFFFF);
    D_801047FC = mempool_alloc_safe(header->unkEE * 2, 0xFFFF);
}

void collision_level_buffers_free(void) {
    mempool_free(D_80104800);
    mempool_free(D_801047F4);
    mempool_free(D_801047F8);
    mempool_free(D_801047FC);
}

/* Size: 0x34 bytes */
typedef struct CollisionSphere {
    /* 0x00 */ u8 pad0[0xA];
    /* 0x0A */ u16 flags;
    /* 0x0C */ Vec3f pos;
    /* 0x18 */ Vec3f prevPos;
    /* 0x24 */ f32 radius;
    /* 0x28 */ f32 radius2;
    /* 0x2C */ s16 unk2C; // JFG: the damage it took (func_8007A534)
    /* 0x2E */ u8 unk2E;
    /* 0x2F */ u8 unk2F;  // JFG: the damage it passes on, in percent (100: all of it; 255: all its set's)
    /* 0x30 */ u32 reset : 1;
    /* 0x30 */ u32 noLineHits : 1; // JFG: func_8007C2E8 skips the sphere
    /* 0x30 */ u32 shield : 1;     // JFG: a hit on it stops the shot (func_8007A534)
    /* 0x30 */ u32 pad30 : 29;
} CollisionSphere;

typedef struct SphereSet {
    /* 0x00 */ s16 rotation[3];
    /* 0x06 */ s16 unk6;
    /* 0x08 */ u8 active : 1;
    /* 0x08 */ u8 unk8_6 : 1;
    /* 0x08 */ u8 hitBehind : 1;   // JFG: the last shot came from behind (func_8007A534)
    /* 0x08 */ u8 hitByPlayer : 1; // JFG: the last shot was a player's
    /* 0x08 */ u8 hitKind : 4;     // JFG: the last shot's weapon
    /* 0x09 */ u8 unk9;
    /* 0x0A */ u16 unkA;
    /* 0x0C */ Vec3f pos;
    /* 0x18 */ Vec3f prevPos;
    /* 0x24 */ f32 radius;
    /* 0x28 */ f32 radius2;
    /* 0x2C */ s16 unk2C;
    /* 0x2E */ u8 unk2E;
    /* 0x2F */ u8 unk2F;
    /* 0x30 */ u8 unk30;
    /* 0x31 */ u8 unk31;
    /* 0x32 */ s16 count;
    /* 0x34 */ f32 unk34;
    /* 0x38 */ f32 unk38;
    /* 0x3C */ void * N64P unk3C; // JFG: the object that last hit the set (func_8007C2E8's first argument, func_8007D168)
    /* 0x40 */ CollisionSphere * N64P spheres;
} SphereSet;

void func_800492DC(Obj7E *obj, Vec3f *v);

/* JFG: set up an object's hit set (at obj+0x4C): its centre offset by the rotated (rx, ry, rz) times the
   scale, the scaled radii and the other values, then place its collision spheres on the model as
   obj_update_collision_spheres does, with fresh radii. */
void obj_collision_spheres_init(Obj7E *obj, s32 arg1, s32 arg2, s32 arg3, s16 rx, s16 ry, s16 rz, f32 radius, f32 radius2,
                   f32 arg9, f32 arg10, u16 argB) {
    f32 pos[3];
    SphereSet *set;
    s32 i;
    CollisionSphere *sphere;
    Obj7EModel *model;
    ModelHeader7E *header;
    f32 *anim;
    ModelSphereDef *def;
    Vertex7E *vert;

    set = (SphereSet *) obj->flags;
    if (set == NULL) {
        return;
    }
    set->unk6 = arg1;
    set->unk30 = arg2;
    set->unk31 = 0;
    set->unk9 = arg3;
    set->rotation[0] = rx;
    set->rotation[1] = ry;
    set->rotation[2] = rz;
    set->prevPos.x = obj->x;
    set->prevPos.y = obj->y;
    set->prevPos.z = obj->z;
    if (rx | ry | rz) {
        pos[0] = rx;
        pos[1] = ry;
        pos[2] = rz;
        func_800492DC(obj, (Vec3f *) pos);
        set->prevPos.x += pos[0] * obj->scale;
        set->prevPos.y += pos[1] * obj->scale;
        set->prevPos.z += pos[2] * obj->scale;
    }
    set->pos.x = set->prevPos.x;
    set->pos.y = set->prevPos.y;
    set->pos.z = set->prevPos.z;
    set->radius = obj->scale * radius;
    set->radius2 = obj->scale * radius2;
    set->unk34 = arg9;
    set->unk38 = arg10;
    set->unk2E = 100;
    set->unk2F = 100;
    set->active = TRUE;
    set->unk2C = 0;
    set->unk8_6 = FALSE;
    set->unkA = argB;
    if (set->count == 0) {
        return;
    }
    if (obj->unk4A == 0xE6) {
        return;
    }
    i = set->count;
    sphere = set->spheres;
    model = obj->modelInstances[0];
    header = model->header;
    anim = model->animVerts;
    def = header->spheres;
    do {
        if (header->animated) {
            sphere->prevPos.x = *anim++;
            sphere->prevPos.y = *anim++;
            sphere->prevPos.z = *anim++;
        } else {
            vert = &model->vertices[def->vertex];
            pos[0] = vert->x;
            pos[1] = vert->y;
            pos[2] = vert->z;
            func_800492DC(obj, (Vec3f *) pos);
            sphere->prevPos.x = pos[0] + obj->x;
            sphere->prevPos.y = pos[1] + obj->y;
            sphere->prevPos.z = pos[2] + obj->z;
        }
        i--;
        sphere->radius2 = sphere->radius = def->radius * obj->scale;
        sphere++;
        def++;
    } while (i > 0);
}

f32 sqrtf(f32 x);

/* JFG: fit the hit set around its collision spheres (at the model's animated positions): the centre of their
   bounding box, a radius reaching its corner (in 3D when unk30 is 1, else on XZ with the half height in
   radius2), and the centre's offset from the object. */
void obj_hit_set_fit(Obj7E *obj, SphereSet *set) {
    s32 i;
    f32 minX;
    f32 minY;
    f32 minZ;
    f32 maxX;
    f32 maxY;
    f32 maxZ;
    f32 x0;
    f32 y0;
    f32 z0;
    f32 x1;
    f32 y1;
    f32 z1;
    f32 cx;
    f32 cy;
    f32 cz;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 d;
    f32 *anim;
    CollisionSphere *sphere;

    anim = obj->modelInstances[obj->modelIndex]->animVerts;
    sphere = set->spheres;
    minX = anim[0] - sphere->radius;
    minY = anim[1] - sphere->radius2;
    minZ = anim[2] - sphere->radius;
    maxX = anim[0] + sphere->radius;
    maxY = anim[1] + sphere->radius2;
    maxZ = anim[2] + sphere->radius;
    anim += 3;
    sphere++;
    for (i = 1; i < set->count; i++) {
        x0 = anim[0] - sphere->radius;
        y0 = anim[1] - sphere->radius2;
        z0 = anim[2] - sphere->radius;
        x1 = anim[0] + sphere->radius;
        y1 = anim[1] + sphere->radius2;
        z1 = anim[2] + sphere->radius;
        if (x0 < minX) {
            minX = x0;
        }
        if (y0 < minY) {
            minY = y0;
        }
        if (z0 < minZ) {
            minZ = z0;
        }
        if (maxX < x1) {
            maxX = x1;
        }
        if (maxY < y1) {
            maxY = y1;
        }
        if (maxZ < z1) {
            maxZ = z1;
        }
        anim += 3;
        sphere++;
    }
    cx = (minX + maxX) * 0.5f;
    cz = (minZ + maxZ) * 0.5f;
    dx = maxX - cx;
    dz = maxZ - cz;
    d = dx * dx + dz * dz;
    if (set->unk30 == 1) {
        cy = (minY + maxY) * 0.5f;
        dy = maxY - cy;
        set->radius = set->radius2 = sqrtf(dy * dy + d);
    } else {
        set->radius = sqrtf(d);
        cy = (minY + maxY) * 0.5f;
        set->radius2 = maxY - cy;
    }
    set->pos.x = cx;
    set->pos.y = cy;
    set->pos.z = cz;
    set->rotation[0] = cx - obj->x;
    set->rotation[1] = cy - obj->y;
    set->rotation[2] = cz - obj->z;
}

void obj_hit_set_fit(Obj7E *obj, SphereSet *set);

/* JFG: move an object's collision spheres to its current model vertices (keeping the previous positions). */
void obj_update_collision_spheres(Obj7E *obj, SphereSet *set) {
    s32 i;
    CollisionSphere *sphere;
    f32 pos[3];
    Obj7EModel *model;
    ModelHeader7E *header;
    f32 *anim;
    ModelSphereDef *def;
    Vertex7E *vert;

    if (set->count == 0) {
        return;
    }
    if (obj->unk4A == 0xE6) {
        return;
    }
    i = set->count;
    sphere = set->spheres;
    model = obj->modelInstances[0];
    header = model->header;
    anim = model->animVerts;
    def = header->spheres;
    do {
        sphere->flags &= ~0x60;
        sphere->prevPos.x = sphere->pos.x;
        sphere->prevPos.y = sphere->pos.y;
        sphere->prevPos.z = sphere->pos.z;
        if (header->animated) {
            sphere->pos.x = *anim++;
            sphere->pos.y = *anim++;
            sphere->pos.z = *anim++;
        } else {
            vert = &model->vertices[def->vertex];
            pos[0] = vert->x;
            pos[1] = vert->y;
            pos[2] = vert->z;
            func_800492DC(obj, (Vec3f *) pos);
            sphere->pos.x = pos[0] + obj->x;
            sphere->pos.y = pos[1] + obj->y;
            sphere->pos.z = pos[2] + obj->z;
        }
        i--;
        if (sphere->reset) {
            sphere->radius2 = sphere->radius = def->radius * obj->scale;
            sphere->reset = FALSE;
            sphere->prevPos.x = sphere->pos.x;
            sphere->prevPos.y = sphere->pos.y;
            sphere->prevPos.z = sphere->pos.z;
        }
        sphere++;
        def++;
    } while (i > 0);
    if (obj->type == 1) {
        obj_hit_set_fit(obj, set);
    }
}

/* JFG: an object as func_8007A534 sees it (only the fields used there) */
typedef struct CollHeader7A {
    /* 0x00 */ u8 pad0[0x2F];
    /* 0x2F */ u8 unk2F;
} CollHeader7A;

typedef struct ObjColl7A {
    /* 0x00 */ s16 rotation[3]; // yaw, pitch, roll
    /* 0x06 */ u8 pad6[2];
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x1C - 0x18];
    /* 0x1C */ f32 unk1C; // JFG: a velocity; a fifth of a shot's is passed on to what it hits
    /* 0x20 */ f32 unk20;
    /* 0x24 */ f32 unk24;
    /* 0x28 */ u8 pad28[0x2C - 0x28];
    /* 0x2C */ s16 unk2C;
    /* 0x2E */ u8 pad2E[0x40 - 0x2E];
    /* 0x40 */ CollHeader7A * N64P header;
    /* 0x44 */ u8 pad44[0x48 - 0x44];
    /* 0x48 */ s16 type;
    /* 0x4A */ u8 pad4A[0x4C - 0x4A];
    /* 0x4C */ SphereSet * N64P set;
    /* 0x50 */ u8 pad50[0x54 - 0x50];
    /* 0x54 */ f32 * N64P unk54;
    /* 0x58 */ u8 pad58[0x5C - 0x58];
    /* 0x5C */ Obj7EData * N64P data;
    /* 0x60 */ u8 pad60[0x68 - 0x60];
    /* 0x68 */ void * N64P state;
    /* 0x6C */ u8 pad6C[0x7C - 0x6C];
    /* 0x7C */ u8 * N64P unk7C; // JFG: bit 1 cleared when a shot pushes the object
    /* 0x80 */ u8 pad80[0x8C - 0x80];
    /* 0x8C */ struct ObjColl7A * N64P unk8C; // JFG: the owner (types 0xA4 and 0xA5)
} ObjColl7A;

/* JFG: what func_8007C2E8 reports per hit (as LineObjHit) */
typedef struct HitRec7A {
    /* 0x00 */ ObjColl7A * N64P obj;
    /* 0x04 */ SphereSet * N64P set;
    /* 0x08 */ CollisionSphere * N64P part; // the sphere hit, or the set itself
    /* 0x0C */ f32 dist2;
    /* 0x10 */ f32 x;
    /* 0x14 */ f32 y;
    /* 0x18 */ f32 z;
} HitRec7A;

/* JFG: the states func_8007A534 reads, by object type (only the fields used there) */
typedef struct CollState18 {
    /* 0x00 */ u32 pad0 : 28;
    /* 0x00 */ u32 noStats : 1; // JFG: hits on it count for no stats
    /* 0x00 */ u32 pad0b : 3;
    /* 0x04 */ u8 pad4[0x24 - 0x4];
    /* 0x24 */ ObjColl7A * N64P unk24;
    /* 0x28 */ u8 pad28[0x55 - 0x28];
    /* 0x55 */ u8 unk55;
    /* 0x56 */ u8 pad56[0x64 - 0x56];
    /* 0x64 */ ObjColl7A * N64P lastOwner; // JFG: a shot's owner, three times in ten
    /* 0x68 */ u8 pad68[0xA6 - 0x68];
    /* 0xA6 */ s16 unkA6; // JFG: no collisions unless > 0
} CollState18;

typedef struct CollState24 {
    /* 0x00 */ u8 pad0[0x28];
    /* 0x28 */ u16 flags;
} CollState24;

typedef struct CollState98 {
    /* 0x000 */ u8 pad0[0xA38];
    /* 0xA38 */ ObjColl7A * N64P owner;
    /* 0xA3C */ u8 padA3C[0xA48 - 0xA3C];
    /* 0xA48 */ f32 x;
    /* 0xA4C */ f32 y;
    /* 0xA50 */ f32 z;
    /* 0xA54 */ u8 padA54[0xA78 - 0xA54];
    /* 0xA78 */ s16 unkA78; // JFG: no hits while 0
} CollState98;

typedef struct CollStateAE {
    /* 0x000 */ u8 pad0[0x6C4];
    /* 0x6C4 */ ObjColl7A * N64P owner;
    /* 0x6C8 */ f32 x;
    /* 0x6CC */ f32 y;
    /* 0x6D0 */ f32 z;
} CollStateAE;

typedef struct CollStateA2 {
    /* 0x00 */ u8 pad0[0x5C];
    /* 0x5C */ s32 unk5C;
    /* 0x60 */ u8 unk60;
    /* 0x61 */ u8 pad61[0x70 - 0x61];
    /* 0x70 */ ObjColl7A * N64P owner;
    /* 0x74 */ u8 pad74[0x7C - 0x74];
    /* 0x7C */ s8 weapon;
} CollStateA2;

typedef struct CollStateA3 {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ s32 unkC;
    /* 0x10 */ u8 unk10;
    /* 0x11 */ u8 pad11[0x18 - 0x11];
    /* 0x18 */ ObjColl7A * N64P owner;
} CollStateA3;

typedef struct CollState9E {
    /* 0x00 */ u8 pad0[0x20];
    /* 0x20 */ ObjColl7A * N64P owner;
    /* 0x24 */ u8 pad24[0x39 - 0x24];
    /* 0x39 */ s8 weapon;
} CollState9E;

typedef struct CollStateA8 {
    /* 0x00 */ u8 pad0[0x8];
    /* 0x08 */ s8 weapon;
    /* 0x09 */ u8 pad9[0xC - 0x9];
    /* 0x0C */ ObjColl7A * N64P owner;
} CollStateA8;

typedef struct CollStateOwn0 {
    /* 0x00 */ ObjColl7A * N64P owner;
} CollStateOwn0;

typedef struct CollStateOwn10 {
    /* 0x00 */ u8 pad0[0x10];
    /* 0x10 */ ObjColl7A * N64P owner;
} CollStateOwn10;

typedef struct CollState40 {
    /* 0x00 */ u8 pad0[0x18];
    /* 0x18 */ s16 spin[3];
} CollState40;

typedef struct CollState99 {
    /* 0x00 */ u8 pad0[0x30];
    /* 0x30 */ s32 unk30;
    /* 0x34 */ u8 pad34[0x7A - 0x34];
    /* 0x7A */ s16 spin[3];
} CollState99;

typedef struct CollState9B {
    /* 0x00 */ u8 pad0[0x8];
    /* 0x08 */ s16 unk8;
} CollState9B;

typedef struct CollPlayer7A {
    /* 0x00 */ u8 pad0[0x13];
    /* 0x13 */ u8 unk13; // JFG: top four bits: a knock-back timer (func_8007A534 starts it at 15)
} CollPlayer7A;

typedef struct CollPlayerState7A {
    /* 0x000 */ u8 pad0[0x6C];
    /* 0x06C */ f32 unk6C; // JFG: a push (x, z)
    /* 0x070 */ f32 unk70;
    /* 0x074 */ u8 pad74[0x149 - 0x74];
    /* 0x149 */ u8 unk149;
} CollPlayerState7A;

struct PairObj7D;
struct CollQuery;
struct CollObj;
struct PlayerObject;
ObjColl7A **func_80005E98(s32 *first, s32 *last);
void func_800496B0(s32 n, s16 *rotation, f32 *in, f32 *out); // DKR: vec3f_rotate
void func_8007D168(struct PairObj7D *a, SphereSet *sa, struct PairObj7D *b, SphereSet *sb);
s32 func_8007C2E8(void *owner, struct CollQuery *query, s32 count, struct CollObj **objs, struct CollObj **hitObj,
                  struct CollObj *self);
s32 func_80048E2C(s32 min, s32 max);
s32 func_80049C84(f32 x, f32 z);
s32 func_80049D80(s32 a, s32 b); // b - a wrapped to -0x8000..0x7FFF (hand-written asm: takes and returns full words)
f32 func_80049C30(s32 angle);    // cosine of a 16-bit angle
f32 func_80049C34(s32 angle);    // sine of a 16-bit angle
void audspat_play_sound_at_position(u16 soundId, f32 x, f32 y, f32 z, u8 flags, void **handlePtr);
void stats_kill_add(s32 weapon);
void stats_hit_add(s32 weapon);
s32 multiplayer_score_kill(struct PlayerObject *killer, struct PlayerObject *victim);
ObjColl7A *func_8000E4D0(s32 index);
void func_8003B590(u8 *obj, s32 index);
void *func_80054530(); // a module function (patched in by the runtime linker)
extern u8 D_800A4FC4;  // JFG: a multiplayer game

#ifdef PORT_HOST
/* The host's twin of func_8007A534 below (the same body but for these two helpers).
 * A hit on a set with no collision spheres (the drones' vertical cylinders, kind 2) is reported by func_8007C2E8
 * with the set itself as the sphere, and the ROM then reads the set's kind byte (unk30) and the bytes after it as
 * the sphere's flag word: noLineHits is the kind's 0x40 bit there (clear for kinds 1 and 2). The host lays
 * bit-fields out from the low bit, where kind 2 read as noLineHits, so every hit on such a set passed through with
 * no damage. hit_no_line_hits reads IDO's bit for a set hit. */
static s32 hit_no_line_hits(CollisionSphere *sphere, SphereSet *set) {
    if ((void *) sphere == (void *) set) {
        return (set->unk30 & 0x40) != 0;
    }
    return sphere->noLineHits;
}

/* The ROM takes the sphere's index as a pointer difference, also when the set itself was hit (a difference across
 * objects, undefined in C). RDRAM is at the same addresses on the host, so this is the ROM's own arithmetic: the
 * byte difference, divided (truncating, as MIPS div does) by the sphere size. */
static s32 hit_sphere_index(CollisionSphere *sphere, SphereSet *set) {
    return (s32) ((u32) (__UINTPTR_TYPE__) sphere - (u32) (__UINTPTR_TYPE__) set->spheres) /
           (s32) sizeof(CollisionSphere);
}

void func_8007A534(void) {
    s32 i;
    s32 j;
    ObjColl7A *obj;
    SphereSet *set;
    s32 first;
    s32 last;
    s32 countA;
    s32 countB;
    s32 prevHp;
    ObjColl7A *other;
    SphereSet *oset;
    CollisionSphere *sphere;
    ObjColl7A *owner;
    ObjColl7A **listA;
    ObjColl7A **listB;
    f32 pt[3];
    CollStateA2 *stA2;
    ObjColl7A **list;
    s32 k;
    s32 kind;
    CollState98 *st98;
    CollStateAE *stAE;
    s32 killed; // the target's health before the hit, then whether the hit killed it
    s16 d;
    UNUSED s32 pad2;
    s16 angle;
    s32 dmg;
    Obj7EData *data;
    CollPlayer7A *pl;
    CollPlayerState7A *ps;
    f32 r;
    f32 dx;
    HitRec7A *hits;
    CollState18 *st18;
    f32 dz;
    s32 a;
    s32 fl;
    f32 *pos;
    ObjColl7A *target;
    CollState18 *ownSt;
    CollState24 *targetSt;
    UNUSED s32 pad[3];

    list = func_80005E98(&first, &last);
    listA = D_801047E8;
    listB = D_801047EC;
    countA = 0;
    countB = 0;
    D_801047E0 = 0;
    for (i = first; i < last; i++) {
        obj = list[i];
        if (obj->type == 0x18) {
            st18 = obj->state;
            if (st18->unkA6 <= 0 || st18->unk55 != 0) {
                continue;
            }
        }
        set = obj->set;
        if (set != NULL) {
            if (obj->type == 0x98) {
                st98 = obj->state;
                set->prevPos.x = obj->x;
                set->prevPos.y = obj->y;
                set->prevPos.z = obj->z;
                set->pos.x = st98->x;
                set->pos.y = st98->y;
                set->pos.z = st98->z;
            } else if (obj->type == 0xAE) {
                stAE = obj->state;
                set->prevPos.x = obj->x;
                set->prevPos.y = obj->y;
                set->prevPos.z = obj->z;
                set->pos.x = stAE->x;
                set->pos.y = stAE->y;
                set->pos.z = stAE->z;
            } else {
                set->prevPos.x = set->pos.x;
                set->prevPos.y = set->pos.y;
                set->prevPos.z = set->pos.z;
                if (obj->type == 2) {
                    pos = obj->state;
                    set->pos.x = pos[0];
                    set->pos.y = pos[1];
                    set->pos.z = pos[2];
                } else {
                    set->pos.x = obj->x;
                    set->pos.y = obj->y;
                    set->pos.z = obj->z;
                }
            }
            if (set->rotation[0] | set->rotation[1] | set->rotation[2]) {
                pt[0] = set->rotation[0];
                pt[1] = set->rotation[1];
                pt[2] = set->rotation[2];
                func_800496B0(1, obj->rotation, pt, pt);
                set->pos.x += pt[0] * obj->scale;
                set->pos.y += pt[1] * obj->scale;
                set->pos.z += pt[2] * obj->scale;
            }
            if ((set->unk9 & 8) && D_801047E0 < 0x50) {
                data = obj->data;
                if (data->unk12E == 0) {
                    data->prevX = obj->x;
                    data->prevY = obj->y;
                    data->prevZ = obj->z;
                    data->prevYaw = obj->rotation[0];
                    data->prevPitch = obj->rotation[1];
                    data->prevRoll = obj->rotation[2];
                    data->unk12E = 1;
                }
                D_801047E4[D_801047E0] = (Obj7E *) obj;
                D_801047E0++;
            }
            if ((set->unkA & 1) && (set->unk9 & 4) && countB < 0x100) {
                *listB++ = obj;
                countB++;
            }
            if ((set->unkA & 1) && (set->unk9 & 0x13) && countA < 0x100) {
                *listA++ = obj;
                countA++;
                set->unk3C = 0;
                set->unkA &= ~0x60;
                obj_update_collision_spheres((Obj7E *) obj, set);
            }
        }
    }
    for (i = 0; i < countA; i++) {
        obj = ((ObjColl7A **) D_801047E8)[i];
        set = obj->set;
        if (set->unk9 & 2) {
            for (j = 0; j < countA; j++) {
                if (i != j) {
                    other = ((ObjColl7A **) D_801047E8)[j];
                    if (obj->type == 0x18 && other->type == 0x18 && func_80054530(obj, other) == NULL) {
                        continue;
                    }
                    oset = other->set;
                    r = set->radius + oset->radius;
                    r *= r;
                    dx = set->pos.x - oset->pos.x;
                    dz = set->pos.z - oset->pos.z;
                    if (dx * dx + dz * dz < r &&set->pos.y - set->radius2 <= oset->pos.y + oset->radius2 &&
                        oset->pos.y - oset->radius2 <= set->pos.y + set->radius2) {
                        func_8007D168((struct PairObj7D *) obj, set, (struct PairObj7D *) other, oset);
                    }
                }
            }
        }
    }
    for (i = 0; i < countB; i++) {
        obj = ((ObjColl7A **) D_801047EC)[i];
        set = obj->set;
        switch (obj->type) {
            case 0xA3:
                owner = ((CollStateA3 *) obj->state)->owner;
                break;
            case 0xA2:
                stA2 = obj->state;
                owner = stA2->owner;
                break;
            case 0x9E:
                owner = ((CollState9E *) obj->state)->owner;
                break;
            case 0x9F:
                owner = ((CollStateOwn10 *) obj->state)->owner;
                break;
            case 0xA0:
                owner = ((CollStateOwn10 *) obj->state)->owner;
                break;
            case 0x98:
                st98 = obj->state;
                owner = st98->owner;
                break;
            case 0x2C:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0x99:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xA4:
                owner = obj->unk8C;
                break;
            case 0xA5:
                owner = obj->unk8C;
                break;
            case 0x97:
                owner = obj;
                break;
            case 0xAC:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xAA:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xAB:
                owner = ((CollStateOwn10 *) obj->state)->owner;
                break;
            case 0xAD:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xAE:
                stAE = obj->state;
                owner = stAE->owner;
                break;
            case 0xA8:
                owner = ((CollStateA8 *) obj->state)->owner;
                break;
            default:
                owner = NULL;
                break;
        }
        if (obj->type == 0x98 && st98->unkA78 == 0) {
            continue;
        }
        j = func_8007C2E8(obj, (struct CollQuery *) set, countA, D_801047E8, (struct CollObj **) &hits,
                          (struct CollObj *) owner);
        for (k = 0; k < j && set->unk6 > 0; k++) {
            other = hits[k].obj;
            oset = hits[k].set;
            sphere = hits[k].part;
            prevHp = oset->unk6;
            if (other->type == 0x18 && obj->type == 0x98) {
                func_80054530(other);
            }
            if (hit_no_line_hits(sphere, oset) || sphere->unk2F == 0 || oset->unk6 < 0) {
                if (obj->type == 0xA2) {
                    if (oset->unk6 >= 0) {
                        stA2->unk60 = 1;
                        stA2->unk5C = 0;
                        obj->x = hits[k].x;
                        obj->y = hits[k].y;
                        obj->z = hits[k].z;
                        break;
                    }
                    continue;
                }
                if (obj->type == 0xA3) {
                    if (oset->unk6 >= 0) {
                        ((CollStateA3 *) obj->state)->unk10 = 1;
                        ((CollStateA3 *) obj->state)->unkC = 0;
                        obj->x = hits[k].x;
                        obj->y = hits[k].y;
                        obj->z = hits[k].z;
                        break;
                    }
                    continue;
                }
            }
            oset->unk31 = hit_sphere_index(sphere, oset);
            oset->hitByPlayer = FALSE;
            kind = 15;
            if (other->unk7C != NULL && obj->type != 0x98) {
                other->unk1C += obj->unk1C * 0.2f;
                other->unk20 += obj->unk20 * 0.2f;
                other->unk24 += obj->unk24 * 0.2f;
                if (other->type == 0x40) {
                    ((CollState40 *) other->state)->spin[0] = func_80048E2C(-5000, 5000);
                    ((CollState40 *) other->state)->spin[1] = func_80048E2C(-5000, 5000);
                    ((CollState40 *) other->state)->spin[2] = func_80048E2C(-5000, 5000);
                } else if (other->type == 0x99) {
                    ((CollState99 *) other->state)->spin[0] = func_80048E2C(-5000, 5000);
                    ((CollState99 *) other->state)->spin[1] = func_80048E2C(-5000, 5000);
                    ((CollState99 *) other->state)->spin[2] = func_80048E2C(-5000, 5000);
                    ((CollState99 *) other->state)->unk30 = 0;
                }
                *other->unk7C &= ~2;
            }
            d = func_80049D80(other->rotation[0],
                              func_80049C84(obj->x - obj->set->prevPos.x, obj->z - obj->set->prevPos.z));
            oset->hitBehind = d >= 0x4000 || d < -0x3FFF;
            switch (obj->type) {
                case 0xA3:
                    kind = 3;
                    break;
                case 0xA2:
                    kind = ((CollStateA2 *) obj->state)->weapon;
                    break;
                case 0xA4:
                    kind = 14;
                    break;
                case 0x9E:
                    kind = ((CollState9E *) obj->state)->weapon;
                    break;
                case 0x98:
                    kind = 4;
                    break;
                case 0xA8:
                    kind = ((CollStateA8 *) obj->state)->weapon;
                    break;
            }
            oset->hitKind = kind;
            if (other != NULL && other->type == 0x18) {
                st18 = other->state;
                if (owner != NULL) {
                    target = st18->unk24;
                    ownSt = owner->state;
                    targetSt = target->state;
                    if (owner->type == 0x18) {
                        if (ownSt->unk24 == target && !(targetSt->flags & 0x2000)) {
                            continue;
                        }
                        if (func_80048E2C(1, 10) < 4) {
                            st18->lastOwner = owner;
                        }
                    }
                    if (owner->type == 1) {
                        func_80054530(other, owner);
                        oset->hitByPlayer = TRUE;
                    }
                }
                if (obj->type == 0xA3 || obj->type == 0xA2 || obj->type == 0x99) {
                    audspat_play_sound_at_position(0x98, other->x, other->y, other->z, 4, NULL);
                }
                if (oset->unk6 > 0 && !st18->noStats) {
                    switch (obj->type) {
                        case 0xA3:
                            stats_hit_add(3);
                            break;
                        case 0xA2:
                            if (owner != NULL && owner->type == 1) {
                                stats_hit_add(((CollStateA2 *) obj->state)->weapon);
                            }
                            break;
                        case 0x99:
                            stats_hit_add(9);
                            break;
                        case 0x9E:
                            stats_hit_add(((CollState9E *) obj->state)->weapon);
                            break;
                    }
                }
            }
            killed = oset->unk6;
            if (other->type == 0x9B && killed > 0) {
                ((CollState9B *) other->state)->unk8 = 0;
            } else if (sphere != (CollisionSphere *) oset && sphere->shield) {
                set->unk6 = 0;
            } else {
                dmg = sphere->unk2F;
                if (dmg == 100) {
                    dmg = set->unk6;
                } else if (dmg == 0xFF) {
                    dmg = killed;
                } else {
                    dmg = set->unk6 * 0.01f * sphere->unk2F;
                }
                sphere->unk2C += dmg;
                if (oset->unk6 >= set->unk6) {
                    set->unk6 = 0;
                } else if (oset->unk6 > 0) {
                    set->unk6 -= oset->unk6;
                }
                oset->unk6 -= dmg;
            }
            if (set->unk6 <= 0) {
                if (obj->type == 0x98) {
                    st98->x = hits[k].x;
                    st98->y = hits[k].y;
                    st98->z = hits[k].z;
                } else if (obj->type == 0xAE) {
                    stAE->x = hits[k].x;
                    stAE->y = hits[k].y;
                    stAE->z = hits[k].z;
                } else {
                    obj->x = hits[k].x;
                    obj->y = hits[k].y;
                    obj->z = hits[k].z;
                }
            }
            if (other->type == 1 && killed >= 0x100 && oset->unk6 < 0x100) {
                killed = TRUE;
            } else if (other->type != 1 && killed > 0 && oset->unk6 <= 0) {
                killed = TRUE;
            } else {
                killed = FALSE;
            }
            if (killed) {
                if (D_800A4FC4) {
                    if (owner != NULL) {
                        multiplayer_score_kill((struct PlayerObject *) owner, (struct PlayerObject *) other);
                    }
                } else if (other->type == 0x18 && !st18->noStats) {
                    switch (obj->type) {
                        case 0xA3:
                            stats_kill_add(3);
                            break;
                        case 0xA2:
                            if (owner != NULL && owner->type == 1) {
                                stats_kill_add(((CollStateA2 *) obj->state)->weapon);
                            }
                            break;
                        case 0xA4:
                            stats_kill_add(14);
                            break;
                        case 0x9E:
                            stats_kill_add(((CollState9E *) obj->state)->weapon);
                            break;
                        case 0x98:
                            stats_kill_add(4);
                            break;
                        case 0xA8:
                            stats_kill_add(((CollStateA8 *) obj->state)->weapon);
                            break;
                    }
                }
            }
            if (other->type == 1 && obj->type == 0x2C) {
                pl = owner->state;
                if ((pl->unk13 >> 4) == 0) {
                    pl->unk13 |= 0xF0;
                    angle = func_80049C84(set->pos.x - set->prevPos.x, set->pos.z - set->prevPos.z);
                    ps = func_8000E4D0(0)->state;
                    ps->unk149 = 40;
                    ps->unk6C = func_80049C34(angle) * 10.0f;
                    ps->unk70 = func_80049C30(angle) * 10.0f;
                }
            }
            if (other->type == 0x18 && prevHp != oset->unk6 && obj->type != 0x98) {
                fl = other->header->unk2F;
                a = 255;
                if (other->unk54 != NULL) {
                    a = *other->unk54 * 255.0f;
                }
                ((void (*)(f32, f32, f32, s32, s32)) func_80054530)(hits[k].x, hits[k].y, hits[k].z, a, fl);
            }
            if (owner != NULL && other->set != NULL && (obj->type == 0xA2 || obj->type == 0x9E) &&
                other->type == 0x18 && owner->type == 1) {
                if (other->unk2C == 0xB7) {
                    if (!killed) {
                        func_8003B590((u8 *) owner, 10);
                    } else {
                        func_8003B590((u8 *) owner, 11);
                    }
                } else {
                    if (!killed) {
                        func_8003B590((u8 *) owner, 6);
                    } else {
                        func_8003B590((u8 *) owner, 8);
                    }
                }
            }
            if (obj->type == 0x97) {
                func_80054530(other, obj, &hits[k]);
            }
            if (other->type == 0x6C) {
                func_80054530(other, obj, &hits[k]);
            }
        }
    }
}
#else
#ifdef NON_MATCHING
/**
 * JFG: the frame's object collisions. Over the object list's active range: each object's hit set follows the object
 * (types 0x98 and 0xAE from their state, type 2 from its state point, the set's offset turned with the object),
 * flagged sets go into the moved-object list (their previous transform kept, at most 0x50) and enabled ones into
 * the shot list (unk9 & 4) and the solid list (unk9 & 0x13; their spheres updated), at most 0x100 each. Solid sets
 * that test pairs (unk9 & 2) meet every other solid set they touch (vertical cylinders; two type 0x18 objects only
 * if a module function lets them) through func_8007D168. Each shot (with its owner by type) is swept against the
 * solid sets (func_8007C2E8; type 0x98 only while its state allows) and its hits taken nearest first while it has
 * damage left: a hit it passes through (a sphere marked noLineHits or passing no damage, or a set out of health)
 * ends shots 0xA2 and 0xA3 there; otherwise the set records the shot (its sphere, whether from behind, the weapon),
 * a pushed object gets a fifth of the shot's velocity (a spin for types 0x40 and 0x99), a type 0x18 target notes
 * its owner, plays the hit sound and counts hit stats, the damage (the sphere's percentage of the shot's) is taken
 * from the set and the shot (a shield sphere stops it), a shot out of damage stops at the hit, a kill counts score
 * or kill stats, type 0x2C knocks the player back, and module functions see the hit.
 * NON_MATCHING: a first body written from the ROM (1312 words for the ROM's 1306, the ROM's frame and declared stack
 * slots; 415 aligned rows: loop 3's hit offset starts as k * 28, the float-argument module call goes through a cast
 * (jalr), t-register numbering), checked equal to the ROM by simulation.
 * NOT PORTABLE: the sphere index is a pointer difference also taken when the set itself was hit; CollState18.noStats and the CollisionSphere/SphereSet flags are
 * IDO bit-field positions (bit 3 of the big-endian word at 0, and so on).
 */
void func_8007A534(void) {
    s32 i;
    s32 j;
    ObjColl7A *obj;
    SphereSet *set;
    s32 first;
    s32 last;
    s32 countA;
    s32 countB;
    s32 prevHp;
    ObjColl7A *other;
    SphereSet *oset;
    CollisionSphere *sphere;
    ObjColl7A *owner;
    ObjColl7A **listA;
    ObjColl7A **listB;
    f32 pt[3];
    CollStateA2 *stA2;
    ObjColl7A **list;
    s32 k;
    s32 kind;
    CollState98 *st98;
    CollStateAE *stAE;
    s32 killed; // the target's health before the hit, then whether the hit killed it
    s16 d;
    UNUSED s32 pad2;
    s16 angle;
    s32 dmg;
    Obj7EData *data;
    CollPlayer7A *pl;
    CollPlayerState7A *ps;
    f32 r;
    f32 dx;
    HitRec7A *hits;
    CollState18 *st18;
    f32 dz;
    s32 a;
    s32 fl;
    f32 *pos;
    ObjColl7A *target;
    CollState18 *ownSt;
    CollState24 *targetSt;
    UNUSED s32 pad[3];

    list = func_80005E98(&first, &last);
    listA = D_801047E8;
    listB = D_801047EC;
    countA = 0;
    countB = 0;
    D_801047E0 = 0;
    for (i = first; i < last; i++) {
        obj = list[i];
        if (obj->type == 0x18) {
            st18 = obj->state;
            if (st18->unkA6 <= 0 || st18->unk55 != 0) {
                continue;
            }
        }
        set = obj->set;
        if (set != NULL) {
            if (obj->type == 0x98) {
                st98 = obj->state;
                set->prevPos.x = obj->x;
                set->prevPos.y = obj->y;
                set->prevPos.z = obj->z;
                set->pos.x = st98->x;
                set->pos.y = st98->y;
                set->pos.z = st98->z;
            } else if (obj->type == 0xAE) {
                stAE = obj->state;
                set->prevPos.x = obj->x;
                set->prevPos.y = obj->y;
                set->prevPos.z = obj->z;
                set->pos.x = stAE->x;
                set->pos.y = stAE->y;
                set->pos.z = stAE->z;
            } else {
                set->prevPos.x = set->pos.x;
                set->prevPos.y = set->pos.y;
                set->prevPos.z = set->pos.z;
                if (obj->type == 2) {
                    pos = obj->state;
                    set->pos.x = pos[0];
                    set->pos.y = pos[1];
                    set->pos.z = pos[2];
                } else {
                    set->pos.x = obj->x;
                    set->pos.y = obj->y;
                    set->pos.z = obj->z;
                }
            }
            if (set->rotation[0] | set->rotation[1] | set->rotation[2]) {
                pt[0] = set->rotation[0];
                pt[1] = set->rotation[1];
                pt[2] = set->rotation[2];
                func_800496B0(1, obj->rotation, pt, pt);
                set->pos.x += pt[0] * obj->scale;
                set->pos.y += pt[1] * obj->scale;
                set->pos.z += pt[2] * obj->scale;
            }
            if ((set->unk9 & 8) && D_801047E0 < 0x50) {
                data = obj->data;
                if (data->unk12E == 0) {
                    data->prevX = obj->x;
                    data->prevY = obj->y;
                    data->prevZ = obj->z;
                    data->prevYaw = obj->rotation[0];
                    data->prevPitch = obj->rotation[1];
                    data->prevRoll = obj->rotation[2];
                    data->unk12E = 1;
                }
                D_801047E4[D_801047E0] = (Obj7E *) obj;
                D_801047E0++;
            }
            if ((set->unkA & 1) && (set->unk9 & 4) && countB < 0x100) {
                *listB++ = obj;
                countB++;
            }
            if ((set->unkA & 1) && (set->unk9 & 0x13) && countA < 0x100) {
                *listA++ = obj;
                countA++;
                set->unk3C = 0;
                set->unkA &= ~0x60;
                obj_update_collision_spheres((Obj7E *) obj, set);
            }
        }
    }
    for (i = 0; i < countA; i++) {
        obj = ((ObjColl7A **) D_801047E8)[i];
        set = obj->set;
        if (set->unk9 & 2) {
            for (j = 0; j < countA; j++) {
                if (i != j) {
                    other = ((ObjColl7A **) D_801047E8)[j];
                    if (obj->type == 0x18 && other->type == 0x18 && func_80054530(obj, other) == NULL) {
                        continue;
                    }
                    oset = other->set;
                    r = set->radius + oset->radius;
                    r *= r;
                    dx = set->pos.x - oset->pos.x;
                    dz = set->pos.z - oset->pos.z;
                    if (dx * dx + dz * dz < r &&set->pos.y - set->radius2 <= oset->pos.y + oset->radius2 &&
                        oset->pos.y - oset->radius2 <= set->pos.y + set->radius2) {
                        func_8007D168((struct PairObj7D *) obj, set, (struct PairObj7D *) other, oset);
                    }
                }
            }
        }
    }
    for (i = 0; i < countB; i++) {
        obj = ((ObjColl7A **) D_801047EC)[i];
        set = obj->set;
        switch (obj->type) {
            case 0xA3:
                owner = ((CollStateA3 *) obj->state)->owner;
                break;
            case 0xA2:
                stA2 = obj->state;
                owner = stA2->owner;
                break;
            case 0x9E:
                owner = ((CollState9E *) obj->state)->owner;
                break;
            case 0x9F:
                owner = ((CollStateOwn10 *) obj->state)->owner;
                break;
            case 0xA0:
                owner = ((CollStateOwn10 *) obj->state)->owner;
                break;
            case 0x98:
                st98 = obj->state;
                owner = st98->owner;
                break;
            case 0x2C:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0x99:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xA4:
                owner = obj->unk8C;
                break;
            case 0xA5:
                owner = obj->unk8C;
                break;
            case 0x97:
                owner = obj;
                break;
            case 0xAC:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xAA:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xAB:
                owner = ((CollStateOwn10 *) obj->state)->owner;
                break;
            case 0xAD:
                owner = ((CollStateOwn0 *) obj->state)->owner;
                break;
            case 0xAE:
                stAE = obj->state;
                owner = stAE->owner;
                break;
            case 0xA8:
                owner = ((CollStateA8 *) obj->state)->owner;
                break;
            default:
                owner = NULL;
                break;
        }
        if (obj->type == 0x98 && st98->unkA78 == 0) {
            continue;
        }
        j = func_8007C2E8(obj, (struct CollQuery *) set, countA, D_801047E8, (struct CollObj **) &hits,
                          (struct CollObj *) owner);
        for (k = 0; k < j && set->unk6 > 0; k++) {
            other = hits[k].obj;
            oset = hits[k].set;
            sphere = hits[k].part;
            prevHp = oset->unk6;
            if (other->type == 0x18 && obj->type == 0x98) {
                func_80054530(other);
            }
            if (sphere->noLineHits || sphere->unk2F == 0 || oset->unk6 < 0) {
                if (obj->type == 0xA2) {
                    if (oset->unk6 >= 0) {
                        stA2->unk60 = 1;
                        stA2->unk5C = 0;
                        obj->x = hits[k].x;
                        obj->y = hits[k].y;
                        obj->z = hits[k].z;
                        break;
                    }
                    continue;
                }
                if (obj->type == 0xA3) {
                    if (oset->unk6 >= 0) {
                        ((CollStateA3 *) obj->state)->unk10 = 1;
                        ((CollStateA3 *) obj->state)->unkC = 0;
                        obj->x = hits[k].x;
                        obj->y = hits[k].y;
                        obj->z = hits[k].z;
                        break;
                    }
                    continue;
                }
            }
            oset->unk31 = sphere - oset->spheres;
            oset->hitByPlayer = FALSE;
            kind = 15;
            if (other->unk7C != NULL && obj->type != 0x98) {
                other->unk1C += obj->unk1C * 0.2f;
                other->unk20 += obj->unk20 * 0.2f;
                other->unk24 += obj->unk24 * 0.2f;
                if (other->type == 0x40) {
                    ((CollState40 *) other->state)->spin[0] = func_80048E2C(-5000, 5000);
                    ((CollState40 *) other->state)->spin[1] = func_80048E2C(-5000, 5000);
                    ((CollState40 *) other->state)->spin[2] = func_80048E2C(-5000, 5000);
                } else if (other->type == 0x99) {
                    ((CollState99 *) other->state)->spin[0] = func_80048E2C(-5000, 5000);
                    ((CollState99 *) other->state)->spin[1] = func_80048E2C(-5000, 5000);
                    ((CollState99 *) other->state)->spin[2] = func_80048E2C(-5000, 5000);
                    ((CollState99 *) other->state)->unk30 = 0;
                }
                *other->unk7C &= ~2;
            }
            d = func_80049D80(other->rotation[0],
                              func_80049C84(obj->x - obj->set->prevPos.x, obj->z - obj->set->prevPos.z));
            oset->hitBehind = d >= 0x4000 || d < -0x3FFF;
            switch (obj->type) {
                case 0xA3:
                    kind = 3;
                    break;
                case 0xA2:
                    kind = ((CollStateA2 *) obj->state)->weapon;
                    break;
                case 0xA4:
                    kind = 14;
                    break;
                case 0x9E:
                    kind = ((CollState9E *) obj->state)->weapon;
                    break;
                case 0x98:
                    kind = 4;
                    break;
                case 0xA8:
                    kind = ((CollStateA8 *) obj->state)->weapon;
                    break;
            }
            oset->hitKind = kind;
            if (other != NULL && other->type == 0x18) {
                st18 = other->state;
                if (owner != NULL) {
                    target = st18->unk24;
                    ownSt = owner->state;
                    targetSt = target->state;
                    if (owner->type == 0x18) {
                        if (ownSt->unk24 == target && !(targetSt->flags & 0x2000)) {
                            continue;
                        }
                        if (func_80048E2C(1, 10) < 4) {
                            st18->lastOwner = owner;
                        }
                    }
                    if (owner->type == 1) {
                        func_80054530(other, owner);
                        oset->hitByPlayer = TRUE;
                    }
                }
                if (obj->type == 0xA3 || obj->type == 0xA2 || obj->type == 0x99) {
                    audspat_play_sound_at_position(0x98, other->x, other->y, other->z, 4, NULL);
                }
                if (oset->unk6 > 0 && !st18->noStats) {
                    switch (obj->type) {
                        case 0xA3:
                            stats_hit_add(3);
                            break;
                        case 0xA2:
                            if (owner != NULL && owner->type == 1) {
                                stats_hit_add(((CollStateA2 *) obj->state)->weapon);
                            }
                            break;
                        case 0x99:
                            stats_hit_add(9);
                            break;
                        case 0x9E:
                            stats_hit_add(((CollState9E *) obj->state)->weapon);
                            break;
                    }
                }
            }
            killed = oset->unk6;
            if (other->type == 0x9B && killed > 0) {
                ((CollState9B *) other->state)->unk8 = 0;
            } else if (sphere != (CollisionSphere *) oset && sphere->shield) {
                set->unk6 = 0;
            } else {
                dmg = sphere->unk2F;
                if (dmg == 100) {
                    dmg = set->unk6;
                } else if (dmg == 0xFF) {
                    dmg = killed;
                } else {
                    dmg = set->unk6 * 0.01f * sphere->unk2F;
                }
                sphere->unk2C += dmg;
                if (oset->unk6 >= set->unk6) {
                    set->unk6 = 0;
                } else if (oset->unk6 > 0) {
                    set->unk6 -= oset->unk6;
                }
                oset->unk6 -= dmg;
            }
            if (set->unk6 <= 0) {
                if (obj->type == 0x98) {
                    st98->x = hits[k].x;
                    st98->y = hits[k].y;
                    st98->z = hits[k].z;
                } else if (obj->type == 0xAE) {
                    stAE->x = hits[k].x;
                    stAE->y = hits[k].y;
                    stAE->z = hits[k].z;
                } else {
                    obj->x = hits[k].x;
                    obj->y = hits[k].y;
                    obj->z = hits[k].z;
                }
            }
            if (other->type == 1 && killed >= 0x100 && oset->unk6 < 0x100) {
                killed = TRUE;
            } else if (other->type != 1 && killed > 0 && oset->unk6 <= 0) {
                killed = TRUE;
            } else {
                killed = FALSE;
            }
            if (killed) {
                if (D_800A4FC4) {
                    if (owner != NULL) {
                        multiplayer_score_kill((struct PlayerObject *) owner, (struct PlayerObject *) other);
                    }
                } else if (other->type == 0x18 && !st18->noStats) {
                    switch (obj->type) {
                        case 0xA3:
                            stats_kill_add(3);
                            break;
                        case 0xA2:
                            if (owner != NULL && owner->type == 1) {
                                stats_kill_add(((CollStateA2 *) obj->state)->weapon);
                            }
                            break;
                        case 0xA4:
                            stats_kill_add(14);
                            break;
                        case 0x9E:
                            stats_kill_add(((CollState9E *) obj->state)->weapon);
                            break;
                        case 0x98:
                            stats_kill_add(4);
                            break;
                        case 0xA8:
                            stats_kill_add(((CollStateA8 *) obj->state)->weapon);
                            break;
                    }
                }
            }
            if (other->type == 1 && obj->type == 0x2C) {
                pl = owner->state;
                if ((pl->unk13 >> 4) == 0) {
                    pl->unk13 |= 0xF0;
                    angle = func_80049C84(set->pos.x - set->prevPos.x, set->pos.z - set->prevPos.z);
                    ps = func_8000E4D0(0)->state;
                    ps->unk149 = 40;
                    ps->unk6C = func_80049C34(angle) * 10.0f;
                    ps->unk70 = func_80049C30(angle) * 10.0f;
                }
            }
            if (other->type == 0x18 && prevHp != oset->unk6 && obj->type != 0x98) {
                fl = other->header->unk2F;
                a = 255;
                if (other->unk54 != NULL) {
                    a = *other->unk54 * 255.0f;
                }
                ((void (*)(f32, f32, f32, s32, s32)) func_80054530)(hits[k].x, hits[k].y, hits[k].z, a, fl);
            }
            if (owner != NULL && other->set != NULL && (obj->type == 0xA2 || obj->type == 0x9E) &&
                other->type == 0x18 && owner->type == 1) {
                if (other->unk2C == 0xB7) {
                    if (!killed) {
                        func_8003B590((u8 *) owner, 10);
                    } else {
                        func_8003B590((u8 *) owner, 11);
                    }
                } else {
                    if (!killed) {
                        func_8003B590((u8 *) owner, 6);
                    } else {
                        func_8003B590((u8 *) owner, 8);
                    }
                }
            }
            if (obj->type == 0x97) {
                func_80054530(other, obj, &hits[k]);
            }
            if (other->type == 0x6C) {
                func_80054530(other, obj, &hits[k]);
            }
        }
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_8007A534);
#endif
#endif

typedef struct CollObjHeader {
    /* 0x00 */ u8 pad0[0x14];
    /* 0x14 */ u16 flags; // JFG: 0x40 = solid for line tests
} CollObjHeader;

typedef struct CollInteract {
    /* 0x00 */ u8 pad0[0x30];
    /* 0x30 */ u8 kind;
} CollInteract;

typedef struct CollObj {
    /* 0x00 */ u8 pad0[0x10];
    /* 0x10 */ Vec3f pos;
    /* 0x1C */ u8 pad1C[0x40 - 0x1C];
    /* 0x40 */ CollObjHeader * N64P header;
    /* 0x44 */ u8 pad44[0x48 - 0x44];
    /* 0x48 */ s16 type;
    /* 0x4A */ u8 pad4A[0x4C - 0x4A];
    /* 0x4C */ CollInteract * N64P interactObj;
} CollObj;

/* JFG: a line test start point (with two scales) */
typedef struct LinePoint {
    /* 0x00 */ Vec3f pos;
    /* 0x0C */ f32 unkC;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ u8 pad14[0x30 - 0x14];
} LinePoint;

/* JFG: what the level line test reports (0x28 bytes read here; func_80018808 writes 0x2C, so a host build gives
   it the whole record: see 2BAA0.c's TrackHit2BAA0) */
#ifdef PORT_HOST
typedef struct LineHit {
    /* 0x00 */ u8 pad0[0x2C];
} LineHit;
#else
typedef struct LineHit {
    /* 0x00 */ u8 pad0[0x28];
} LineHit;
#endif

s32 func_80018808(s32 arg0, LinePoint *from, Vec3f *to, LineHit *hit, s32 flags, s32 arg5);
CollObj **objGetObjList(s32 *first, s32 *last);
/* JFG: object line/sphere query; start/end are filled in by the caller (0x54 bytes) */
typedef struct CollQuery {
    /* 0x00 */ Vec3f unk0;
    /* 0x0C */ Vec3f end;
    /* 0x18 */ Vec3f start;
    /* 0x24 */ f32 unk24;
    /* 0x28 */ f32 unk28;
    /* 0x2C */ u8 pad2C[0x54 - 0x2C];
} CollQuery;

s32 func_8007C2E8(void *owner, CollQuery *query, s32 count, CollObj **objs, CollObj **hitObj, CollObj *self);

/* JFG: whether the line from (x1, y1, z1) to (x2, y2, z2) hits the level (1) or how many solid objects other
 * than self and other it hits.
 * NOT PORTABLE: the ROM passes &result (12 bytes) as the 0x54-byte query: in IDO's frame `to` and `from` lie right
 * above it, so the query's end is `to`, its start `from.pos` and its sizes from.unkC/unk10 (1.0f). A host compiler
 * lays the frame out its own way (the i686 build reads `hit`'s stale bytes there), so with PORT_FIX_UB
 * (stage2.py --fix-ub) the host's twin below builds that query itself. */
#if defined(PORT_HOST) && defined(PORT_FIX_UB)
s32 collision_line_test_objects(CollObj *self, CollObj *other, f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2) {
    LineHit hit;
    s32 first;
    s32 last;
    LinePoint from;
    Vec3f to;
    CollQuery query;
    CollObj * N64P index;
    CollObj * N64P * N64P objs;
    CollObj * N64P obj;
    CollObj * N64P * N64P list;
    s32 count = 0;

    from.unkC = 1.0f;
    from.unk10 = 1.0f;
    from.pos.x = x1;
    from.pos.y = y1;
    from.pos.z = z1;
    to.x = x2;
    to.y = y2;
    to.z = z2;
    if (func_80018808(0, &from, &to, &hit, 0x2000, 0)) {
        return 1;
    }
    objs = objGetObjList(&first, &last);
    list = D_801047EC;
    while (first < last) {
        obj = objs[first++];
        if (obj != self && obj != other && obj->interactObj != NULL && (obj->header->flags & 0x40)) {
            list[count++] = obj;
        }
    }
    if (count > 0) {
        query.end = to;
        query.start = from.pos;
        query.unk24 = from.unkC;
        query.unk28 = from.unk10;
        count = func_8007C2E8(0, &query, count, list, &index, self);
    }
    return count;
}
#else
s32 collision_line_test_objects(CollObj *self, CollObj *other, f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2) {
    UNUSED s32 pad;
    LineHit hit;
    s32 first;
    s32 last;
    LinePoint from;
    Vec3f to;
    Vec3f result;
    CollObj *index;
    CollObj **objs;
    CollObj *obj;
    CollObj **list;
    s32 count = 0;

    from.unkC = 1.0f;
    from.unk10 = 1.0f;
    from.pos.x = x1;
    from.pos.y = y1;
    from.pos.z = z1;
    to.x = x2;
    to.y = y2;
    to.z = z2;
    if (func_80018808(0, &from, &to, &hit, 0x2000, 0)) {
        return 1;
    }
    objs = objGetObjList(&first, &last);
    list = D_801047EC;
    while (first < last) {
        obj = objs[first++];
        if (obj != self && obj != other && obj->interactObj != NULL && (obj->header->flags & 0x40)) {
            list[count++] = obj;
        }
    }
    if (count > 0) {
        count = func_8007C2E8(0, (CollQuery *) &result, count, list, &index, self);
    }
    return count;
}
#endif

/* JFG: how many solid objects (interaction kind 1 or 2, type not skipType1/2) the line from start to end hits;
 * *dist gets the distance from start to the hit object. */
s32 line_count_solid_hits(CollObj *self, Vec3f *start, Vec3f *end, f32 *dist, s32 skipType1, s32 skipType2) {
    s32 first;
    s32 last;
    CollQuery query;
    CollObj **objs;
    CollObj *hitObj;
    CollObj *obj;
    CollObj **list;
    s32 count = 0;

    query.start.x = start->x;
    query.start.y = start->y;
    query.start.z = start->z;
    query.end.x = end->x;
    query.end.y = end->y;
    query.end.z = end->z;
    query.unk24 = 1.0f;
    query.unk28 = 1.0f;
    objs = objGetObjList(&first, &last);
    list = D_801047EC;
    while (first < last) {
        obj = objs[first++];
        if (obj->interactObj != NULL && (obj->header->flags & 0x40) &&
            (obj->interactObj->kind == 1 || obj->interactObj->kind == 2) && skipType1 != obj->type &&
            skipType2 != obj->type) {
            list[count++] = obj;
        }
    }
    if (count > 0) {
        count = func_8007C2E8(0, &query, count, list, &hitObj, self);
        if (count > 0 && dist != NULL) {
            *dist = sqrtf((query.start.x - hitObj->pos.x) * (query.start.x - hitObj->pos.x) +
                          (query.start.y - hitObj->pos.y) * (query.start.y - hitObj->pos.y) +
                          (query.start.z - hitObj->pos.z) * (query.start.z - hitObj->pos.z));
        }
    }
    return count;
}

/* JFG: an object hit by the player's aim line, as func_8007BCD0 reads it */
typedef struct AimObj {
    /* 0x00 */ u8 pad0[0x40];
    /* 0x40 */ CollObjHeader * N64P header;
    /* 0x44 */ u8 pad44[0x48 - 0x44];
    /* 0x48 */ s16 type;
    /* 0x4A */ s16 unk4A;
    /* 0x4C */ struct AimInteract * N64P interact;
    /* 0x50 */ u8 pad50[0x93 - 0x50];
    /* 0x93 */ u8 unk93[4]; // JFG: per player
    /* 0x97 */ u8 unk97[4]; // JFG: per player: the part index, or 0xFF
    /* 0x9B */ u8 unk9B[4]; // JFG: per player
} AimObj;

typedef struct AimInteract {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 unk6;
} AimInteract;

/* JFG: one part of a hit object (0x34 bytes) */
typedef struct AimPart {
    /* 0x00 */ u8 pad0[0x2F];
    /* 0x2F */ u8 enabled;
    /* 0x30 */ u32 unk30_31 : 1;
    /* 0x30 */ u32 unk30_30 : 1;
    /* 0x30 */ u32 unk30_29 : 1;
    /* 0x30 */ u32 unk30_rest : 29;
} AimPart;

typedef struct AimTarget {
    /* 0x00 */ u8 pad0[8];
    /* 0x08 */ u32 unk8_31 : 1;
    /* 0x08 */ u32 unk8_30 : 1;
    /* 0x08 */ u32 unk8_rest : 30;
    /* 0x0C */ u8 padC[0x2F - 0xC];
    /* 0x2F */ u8 enabled;
    /* 0x30 */ u8 pad30[0x40 - 0x30];
    /* 0x40 */ AimPart * N64P parts;
} AimTarget;

/* JFG: what func_8007C2E8 reports for the object hit */
typedef struct AimHit {
    /* 0x00 */ AimObj * N64P obj;
    /* 0x04 */ AimTarget * N64P target;
    /* 0x08 */ AimPart * N64P part;
    /* 0x0C */ u8 padC[4];
    /* 0x10 */ Vec3f pos;
} AimHit;

/* JFG: the line query as func_8007BCD0 lays it out on its stack */
typedef struct AimQuery {
    /* 0x00 */ Vec3f unk0;
    /* 0x0C */ Vec3f end;
    /* 0x18 */ Vec3f start;
    /* 0x24 */ f32 unk24;
    /* 0x28 */ f32 unk28;
    /* 0x2C */ u8 pad2C[0x44 - 0x2C];
} AimQuery;

typedef struct AimRacer {
    /* 0x000 */ s8 player;
    /* 0x001 */ s8 character;
    /* 0x002 */ u8 pad2[0xC4 - 0x2];
    /* 0x0C4 */ s32 soundHandle;
    /* 0x0C8 */ u8 padC8[0x1A8 - 0xC8];
    /* 0x1A8 */ AimObj * N64P targets[6];
    /* 0x1C0 */ u8 targetParts[6];
    /* 0x1C6 */ s16 unk1C6; // JFG: the aim angles
    /* 0x1C8 */ s16 unk1C8;
} AimRacer;

typedef struct AimChar {
    /* 0x00 */ u8 pad0[0x70];
    /* 0x70 */ u8 unk70;
} AimChar;

typedef struct AimModelHeader {
    /* 0x00 */ u8 pad0[0x2F];
    /* 0x2F */ u8 unk2F;
} AimModelHeader;

typedef struct AimModel {
    /* 0x00 */ AimModelHeader * N64P header;
} AimModel;

typedef struct AimSelf {
    /* 0x00 */ u8 pad0[0x3A];
    /* 0x3A */ s8 modelIndex;
    /* 0x3B */ u8 pad3B[0x68 - 0x3B];
    /* 0x68 */ AimRacer * N64P racer;
    /* 0x6C */ AimModel * N64P * N64P modelInstances;
} AimSelf;

AimChar *char_record_lookup(s32 player, s32 character);
void player_aim_origin_get(AimSelf *obj, AimRacer *racer, f32 *x, f32 *y, f32 *z);
void func_8004944C(s16 *rotation, f32 *vec); // DKR: vec3f_rotate_py
u16 input_held(s32 player);
void sound_play(u16 soundID, s32 *handlePtr);

/**
 * JFG: the line from the player's aim origin, range units along its aim angles, against the solid objects;
 * *dist (if given) gets the distance to the object hit. Returns whether it hits one (0 if that object or part is
 * one the aim ignores), and records the object (and part) in the racer's target slots.
 * As in the ROM, only vec[2] is set before func_8004944C reads vec, and the count is cleared (to return 0) where
 * the part is to be ignored.
 */
s32 func_8007BCD0(AimSelf *self, f32 range, f32 *dist) {
    s32 first;
    s32 last;
    AimRacer *racer;
    s32 count;
    s32 i;
    s16 rot[3];
    f32 vec[3];
    AimQuery query;
    AimHit *hit;
    AimObj *obj;
    AimModel *model;
    AimObj **list;
    u8 part;
    u8 bit30;
    u8 enabled;
    u8 bit29;
    UNUSED s32 pad;
    AimChar *ch;
    AimObj **objs;

    racer = self->racer;
    ch = char_record_lookup(racer->player, racer->character);
    count = 0;
    player_aim_origin_get(self, racer, &query.start.x, &query.start.y, &query.start.z);
    rot[0] = racer->unk1C6;
    rot[1] = racer->unk1C8;
    rot[2] = 0;
    vec[2] = -range;
    func_8004944C(rot, vec);
    query.end.x = vec[0] + query.start.x;
    query.end.y = vec[1] + query.start.y;
    query.end.z = vec[2] + query.start.z;
    query.unk24 = 1.0f;
    query.unk28 = 1.0f;
    objs = (AimObj **) objGetObjList(&first, &last);
    list = D_801047EC;
    while (first < last) {
        obj = objs[first++];
        if (obj->interact != NULL && (obj->header->flags & 0x40)) {
            list[count++] = obj;
        }
    }
    if (count > 0) {
        count = func_8007C2E8(0, (CollQuery *) &query, count, (CollObj **) list, (CollObj **) &hit, (CollObj *) self);
        if (count > 0 && dist != NULL) {
            vec[0] = query.start.x - hit->pos.x;
            vec[1] = query.start.y - hit->pos.y;
            vec[2] = query.start.z - hit->pos.z;
            *dist = sqrtf(vec[0] * vec[0] + vec[1] * vec[1] + vec[2] * vec[2]);
        }
    }
    if (count != 0) {
        obj = hit->obj;
        if (ch->unk70 == 9) {
            if (obj->type != 1 && obj->type != 0x5A && obj->type != 0x18) {
                return FALSE;
            }
        }
        if (obj->type == 0x18 && obj->unk4A == 0xE6) {
            return FALSE;
        }
        if (obj->type == 1 && obj->interact != NULL && obj->interact->unk6 < 0x100) {
            return FALSE;
        }
        model = self->modelInstances[self->modelIndex];
        part = 0xFF;
        if ((AimPart *) hit->target == hit->part || model->header == NULL || !model->header->unk2F) {
            bit30 = hit->target->unk8_30;
            enabled = hit->target->enabled;
            bit29 = FALSE;
        } else {
            part = hit->part - hit->target->parts;
            enabled = hit->part->enabled;
            bit30 = hit->part->unk30_30;
            bit29 = hit->part->unk30_29;
        }
        if (bit29) {
            count = 0;
        }
        if (!bit29 && enabled) {
            if (!bit30 && (ch->unk70 == 1 || ch->unk70 == 9) && (input_held(0) & 0x10)) {
                i = 5;
                do {
                    if (racer->targets[i] == NULL ||
                        ((obj->header->flags & 0x4000) && obj == racer->targets[i] && part != racer->targetParts[i])) {
                        if (racer->soundHandle == 0) {
                            sound_play(0x1D, &racer->soundHandle);
                        }
                        racer->targets[i] = obj;
                        racer->targetParts[i] = part;
                        if (ch->unk70 == 9) {
                            obj->unk93[racer->player] = 3;
                            obj->unk9B[racer->player] = 1;
                            obj->unk97[racer->player] = 0xFF;
                        } else {
                            obj->unk93[racer->player] = 4;
                            obj->unk9B[racer->player] = 1;
                            obj->unk97[racer->player] = part;
                        }
                        break;
                    }
                    if (obj == racer->targets[i]) {
                        break;
                    }
                } while (i--);
            } else if (obj != racer->targets[5]) {
                if (racer->targets[5] != NULL) {
                    racer->targets[5]->unk93[racer->player] = 0;
                }
                if (racer->soundHandle == 0) {
                    sound_play(0x1D, &racer->soundHandle);
                }
                racer->targets[5] = obj;
                racer->targetParts[5] = part;
                switch (ch->unk70) {
                    case 0:
                    case 2:
                    case 3:
                    case 5:
                    case 7:
                    case 8:
                        obj->unk93[racer->player] = 2;
                        break;
                    case 4:
                    case 6:
                    case 11:
                    case 12:
                    case 14:
                        obj->unk93[racer->player] = 1;
                        break;
                    case 1:
                        obj->unk93[racer->player] = 4;
                        break;
                    case 9:
                        obj->unk93[racer->player] = 3;
                        break;
                    case 10:
                    case 13:
                        obj->unk93[racer->player] = 5;
                        break;
                }
                obj->unk97[racer->player] = 0xFF;
                obj->unk9B[racer->player] = 1;
                if (obj->type == 0x6C || obj->type == 0x82) {
                    obj->unk97[racer->player] = part;
                    racer->targetParts[5] = part;
                }
            }
        }
    }
    return count != 0;
}

/* JFG: a hit func_8007C2E8 reports (0x1C bytes; *hitObj points at the nearest) */
typedef struct LineObjHit {
    /* 0x00 */ CollObj * N64P obj;
    /* 0x04 */ SphereSet * N64P set;
    /* 0x08 */ void * N64P part; // the set itself, or the collision sphere hit
    /* 0x0C */ f32 dist2;  // the squared distance along the line
    /* 0x10 */ Vec3f pos;
} LineObjHit;

#ifdef NON_MATCHING
extern LineObjHit D_80104808[40];
s32 func_80018024(f32 *start, f32 *dir, f32 *base, f32 *axis, f32 radius, f32 *in, f32 *out);
s32 func_800183D4(f32 *origin, f32 *dir, f32 *centre, f32 radius, f32 *tNear, f32 *tFar);

/**
 * NON_MATCHING: a first body written from the ROM: the ROM's length and frame (642 words, 0x158) with every declared
 * slot, 54 aligned rows differ (R126: an empty test of owner at the top of the box test, from 60; R124, from 204;
 * R123's annealed body with its no-op initialisers, casts and most empty tests dropped). R126 left: one saved
 * register (ours s6 where the ROM has s0, 13 rows), the plane block's f8/f10 swap, fp/s6 (3 rows).
 * R124 left: the ROM keeps &dir (sp + 0x13C) in fp for the calls and owner in s7 (ours rebuilds &dir at
 * each call, owner in fp), so found/setMin take s6/s7 where the ROM has s0/s6; a few FP temporaries. The box test is
 * a do/while (the ROM's index starts as a constant), and the sort's flag lives in k. The sort's inner loop is written
 * `while (TRUE) { ...; if (j == last) break; }`: as a for or do/while IDO unrolls it (817 words).
 * Checked equal to the ROM by simulation (round 76); the R124 body only respells it (operand order, the swap values
 * through r, the record copies' order, the sort's j reset at its top) and adds two empty tests.
 * NOT PORTABLE: noLineHits is the second bit from the top of the sphere's flag word (IDO's bitfield order).
 * JFG: the swept sphere (query->unk24; query->unk28 as its half height) from query->start to query->end against
 * the hit sets of count objects from objs (not self; and not type 1 objects when self is of type 2): a set whose
 * box (its radius and half height around its centre) overlaps the move's box is hit as a vertical cylinder (set
 * kind 2: the start inside it, crossing its top or bottom, or its side, func_80018024) or a sphere (kind 1). A set
 * hit with no collision spheres is recorded as it is, else each of its spheres the line reaches (not marked
 * noLineHits) is recorded; with owner, the set records it (unk3C) and the set and sphere are flagged. Up to 40
 * hits go into D_80104808 (*hitObj), sorted nearest first; returns how many.
 */
s32 func_8007C2E8(void *owner, CollQuery *query, s32 count, CollObj **objs, CollObj **hitObj, CollObj *self) {
    s32 n;
    CollObj *obj;
    SphereSet *set;
    f32 len;
    f32 dir[3];
    f32 dist;
    f32 boxMin[3];
    f32 boxMax[3];
    f32 base[3];
    f32 axis[3];
    f32 setMin[3];
    f32 setMax[3];
    f32 ny;
    f32 d;
    f32 hitX;
    f32 hitY;
    f32 hitZ;
    f32 r;
    f32 top;
    f32 d0;
    f32 d1;
    f32 dx;
    f32 t;
    f32 t2;
    s32 j;
    f32 dz;
    CollisionSphere *sphere;
    s32 k;
    s32 found = 0; /* 0 here only for the empty test before the sort (every object may be skipped) */
    s32 plane;
    s32 last;
    UNUSED s32 pad;
    LineObjHit *rec;
    s32 skipType;

    if (count <= 0) {
        return 0;
    }
    dir[0] = query->end.x - query->start.x;
    dir[1] = query->end.y - query->start.y;
    dir[2] = query->end.z - query->start.z;
    len = dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2];
    if (0.0f < len) {
        len = sqrtf(len);
        dir[0] = dir[0] / len;
        dir[1] /= len;
        dir[2] = dir[2] / len;
        n = 0;
    } else {
        return 0;
    }
    boxMin[0] = query->start.x;
    boxMin[1] = query->start.y;
    boxMin[2] = query->start.z;
    boxMax[0] = query->end.x;
    boxMax[1] = query->end.y;
    boxMax[2] = query->end.z;
    if (boxMin[0] > boxMax[0]) {
        r = boxMin[0];
        boxMin[0] = boxMax[0];
        boxMax[0] = r;
    }
    if (boxMax[1] < boxMin[1]) {
        r = boxMin[1];
        boxMin[1] = boxMax[1];
        boxMax[1] = r;
    }
    if (boxMax[2] < boxMin[2]) {
        r = boxMin[2];
        boxMin[2] = boxMax[2];
        boxMax[2] = r;
    }
    boxMin[0] -= query->unk24;
    boxMin[1] -= query->unk28;
    boxMin[2] -= query->unk24;
    boxMax[0] = query->unk24 + boxMax[0];
    boxMax[1] = boxMax[1] + query->unk28;
    boxMax[2] = boxMax[2] + query->unk24;
    axis[0] = 0.0f;
    axis[2] = 0.0f;
    skipType = -1;
    axis[1] = 1;
    if (self && 2 == self->type) {
        skipType = 1;
    }
    *hitObj = (CollObj *) D_80104808;
    do {
        obj = *objs++;
        set = (SphereSet *) obj->interactObj;
        if (obj != self && obj->type != skipType) {
            found = TRUE;
            setMin[0] = set->pos.x - set->radius;
            setMin[1] = set->pos.y - set->radius2;
            setMin[2] = set->pos.z - set->radius;
            setMax[0] = set->pos.x + set->radius;
            setMax[1] = set->pos.y + set->radius2;
            k = 0;
            setMax[2] = set->pos.z + set->radius;
            do {
                if (owner) {} /* empty test (owner is a parameter): moves the saved registers toward the ROM's */
                if (boxMin[k] < setMin[k] && boxMax[k] < setMin[k]) {
                    found = FALSE;
                } else if (setMax[k] < boxMin[k] && boxMax[k] > setMax[k]) {
                    found = FALSE;
                }
                k++;
            } while (k < 3 && found);
            if (found) {
                r = query->unk24 + set->radius;
                found = FALSE;
                if (2 == set->unk30) {
                    base[0] = set->pos.x;
                    base[1] = set->pos.y - set->radius2 - query->unk28;
                    base[2] = set->pos.z;
                    top = set->pos.y + set->radius2 + query->unk28;
                    if (base[1] <= query->start.y && query->start.y <= top) {
                        dx = query->start.x - base[0];
                        dz = query->start.z - base[2];
                        if (dx * dx + dz * dz <= r * r) {
                            hitX = query->start.x;
                            hitY = query->start.y;
                            hitZ = query->start.z;
                            t = 0.0f;
                            found = TRUE;
                        }
                    } else {
                        plane = FALSE;
                        if (base[1] >= query->start.y && query->end.y > base[1]) {
                            d = base[1];
                            plane = TRUE;
                            ny = -1.0f;
                        } else if (query->start.y >= top && query->end.y < top) {
                            ny = 1;
                            d = -top;
                            plane = TRUE;
                        }
                        if (plane) {
                            d0 = ny * query->start.y + d;
                            t = d0 / (d0 - (d1 = ny * query->end.y + d)) * len;
                            hitX = dir[0] * t + query->start.x;
                            hitY = dir[1] * t + query->start.y;
                            hitZ = dir[2] * t + (*query).start.z; /* `(*query).`: the ROM's load order */
                            dx = hitX - set->pos.x;
                            dz = hitZ - set->pos.z;
                            if (dx * dx + dz * dz <= r * r) {
                                found = TRUE;
                            }
                        }
                    }
                    if (!found && func_80018024(&query->start.x, dir, base, axis, r, &t, &t2)) {
                        hitX = dir[0] * t + query->start.x;
                        hitY = t * dir[1] + query->start.y;
                        hitZ = dir[2] * t + query->start.z;
                        if (base[1] <= hitY && hitY <= top && t >= 0.0f && len >= t) {
                            found = TRUE;
                        }
                    }
                } else if (1 == set->unk30 && func_800183D4(&query->start.x, dir, &set->pos.x, r, &t, &t2)) {
                    hitX = t * dir[0] + query->start.x;
                    hitY = dir[1] * t + query->start.y;
                    hitZ = t * dir[2] + query->start.z;
                    if ((0.0f <= t && len >= t) || (t < 0.0f && 0.0f < t2)) {
                        found = TRUE;
                    }
                }
                if (found && !set->count) {
                    D_80104808[n].dist2 = t * t;
                    D_80104808[n].obj = obj;
                    D_80104808[n].set = set;
                    D_80104808[n].part = set;
                    D_80104808[n].pos.x = hitX;
                    D_80104808[n].pos.y = hitY;
                    D_80104808[n].pos.z = hitZ;
                    n++;
                    if (owner) {
                        set->unk3C = owner;
                        set->unkA = 0x40 | set->unkA;
                    }
                } else if (found && set->count) {
                    sphere = set->spheres;
                    k = 0;
                    do {
                        if (!sphere->noLineHits &&
                            func_800183D4(&query->start.x, dir, &sphere->pos.x, r = query->unk24 + sphere->radius, &t,
                                          &t2) &&
                            ((t >= 0.0f && len >= t) || (0 > t && t2 > 0.0f))) {
                            if (n) {} /* empty test (n is always set): splits the block */
                            hitX = dir[0] * t + query->start.x;
                            hitY = dir[1] * t + query->start.y;
                            hitZ = dir[2] * t + query->start.z;
                            D_80104808[n].obj = obj;
                            D_80104808[n].set = set;
                            D_80104808[n].part = sphere;
                            D_80104808[n].pos.x = hitX;
                            D_80104808[n].dist2 = t * t;
                            D_80104808[n].pos.y = hitY;
                            D_80104808[n].pos.z = hitZ;
                            n++;
                            if (owner) {
                                sphere->flags = sphere->flags | 0x40;
                                set->unk3C = owner;
                                set->unkA = 0x20 | set->unkA;
                            }
                        }
                        k++;
                        sphere++;
                    } while (k < set->count && 40 > n);
                }
            }
        }
    } while (0 < --count && n < 40);
    /* bubble sort, nearest first */
    do {
        j = 0;
        if (found) {} /* empty test (found is initialised): keeps it live to here, as the ROM's registers show */
        k = TRUE;
        if ((last = n - 1) > 0) {
            rec = D_80104808;
            while (TRUE) {
                j++;
                if ((dist = rec[0].dist2) > rec[1].dist2) {
                    obj = rec[0].obj;
                    set = rec[0].set;
                    sphere = rec[0].part;
                    hitX = rec[0].pos.x;
                    hitY = rec[0].pos.y;
                    hitZ = rec[0].pos.z;
                    rec[0].obj = rec[1].obj;
                    rec[0].set = rec[1].set;
                    rec[0].part = rec[1].part;
                    rec[0].pos.z = rec[1].pos.z;
                    rec[0].pos.x = rec[1].pos.x;
                    rec[0].pos.y = rec[1].pos.y;
                    rec[1].pos.y = hitY;
                    rec[1].pos.z = hitZ;
                    rec[1].obj = obj;
                    rec[1].set = set;
                    rec[0].dist2 = rec[1].dist2;
                    rec[1].part = sphere;
                    rec[1].dist2 = dist;
                    rec[1].pos.x = hitX;
                    k = FALSE;
                }
                rec++;
                if (j == last) {
                    break;
                }
            }
        }
    } while (!k);
    return n;
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_8007C2E8);
#endif

f32 sqrtf(f32 x);

typedef struct PushPlayer {
    /* 0x000 */ u8 pad0[0x190];
    /* 0x190 */ u8 flags190;
    /* 0x191 */ u8 pad191[0x1F9 - 0x191];
    /* 0x1F9 */ u8 unk1F9;
    /* 0x1FA */ u8 pad1FA[0x354 - 0x1FA];
    /* 0x354 */ f32 pushX;
    /* 0x358 */ f32 pushY;
    /* 0x35C */ f32 pushZ;
} PushPlayer;

/* JFG: the state of an object of type 0x18 (a troop member, m003's M003Member), the bit used here: IDO's bit 8 of
   the member's word 0 (byte 2's low bit). The word is a bit-field, which the host lays out from the low bit where IDO
   starts at the top, so a host build (PORT_HOST) declares flags where that bit lands in the host's word (bit 23);
   under IDO it is the original byte. */
#ifdef PORT_HOST
typedef struct PushInfo {
    /* 0x00 */ u32 pad0_0 : 23;
    /* 0x00 */ u32 flags : 1;
    /* 0x00 */ u32 pad0_24 : 8;
} PushInfo;
#else
typedef struct PushInfo {
    /* 0x00 */ u8 pad0[2];
    /* 0x02 */ u8 flags;
} PushInfo;
#endif

typedef struct PushObj {
    /* 0x00 */ u8 pad0[0x48];
    /* 0x48 */ s16 type;
    /* 0x4A */ u8 pad4A[0x68 - 0x4A];
    /* 0x68 */ void * N64P data;
} PushObj;

/* JFG: push the player (horizontally) out of every sphere of another object's set its spheres overlap (0x8007CCF0). */
void player_spheres_push_out(PushObj *obj, SphereSet *set, PushObj *other, SphereSet *otherSet) {
    PushPlayer *player = obj->data;
    s32 flag = 0;
    s32 i;
    s32 j;
    CollisionSphere *a;
    CollisionSphere *b;
    PushInfo *info;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 r;
    f32 d;
    f32 f;

    if (other->type == 0x18) {
        info = other->data;
        if (!(info->flags & 1)) {
            flag = 0x80;
        }
    } else if (other->type == 0x5A && player->unk1F9) {
        return;
    }
    a = set->spheres;
    for (i = 0; i < set->count; i++, a++) {
        b = otherSet->spheres;
        for (j = 0; j < otherSet->count; j++, b++) {
            dx = (a->pos.x + player->pushX) - b->pos.x;
            dy = a->pos.y - b->pos.y;
            dz = (a->pos.z + player->pushZ) - b->pos.z;
            r = a->radius + b->radius;
            d = sqrtf(dx * dx + dz * dz);
            if (-r < dy && dy < r && d < r) {
                if (d != 0.0f) {
                    f = (r - d) / d;
                    player->pushX += dx * f;
                    player->pushZ += dz * f;
                } else {
                    player->pushZ -= d;
                }
                player->flags190 |= flag;
            }
        }
    }
}

/* JFG: push a sphere (position and radius) out of every sphere of the set it overlaps. */
void spheres_push_out(f32 *x, f32 *y, f32 *z, f32 radius, SphereSet *set) {
    s32 i = set->count;
    f32 px = *x;
    f32 py = *y;
    f32 pz = *z;
    CollisionSphere *sphere = set->spheres;
    f32 dx, dy, dz, r, d2, d, f;

    while (i--) {
        dx = px - sphere->pos.x;
        dy = py - sphere->pos.y;
        dz = pz - sphere->pos.z;
        r = sphere->radius + radius;
        d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < r * r && d2 != 0.0f) {
            d = sqrtf(d2);
            f = (r - d) / d;
            px += dx * f;
            py += dy * f;
            pz += dz * f;
        }
        sphere++;
    }
    *x = px;
    *y = py;
    *z = pz;
}

/* JFG: TRUE if the sphere overlaps any sphere of the set (0x8007D0B4). */
s32 sphere_overlaps_set(CollisionSphere *sphere, SphereSet *set) {
    s32 i = set->count;
    CollisionSphere *other = set->spheres;
    f32 x = sphere->pos.x;
    f32 y = sphere->pos.y;
    f32 z = sphere->pos.z;
    f32 radius = sphere->radius;
    f32 dx, dy, dz, r;

    while (i--) {
        dx = other->pos.x - x;
        dy = other->pos.y - y;
        dz = other->pos.z - z;
        r = other->radius + radius;
        r *= r;
        other++;
        if (dx * dx + dy * dy + dz * dz < r) {
            return TRUE;
        }
    }
    return FALSE;
}

/* JFG: an object as func_8007D168 sees it (only the fields used there) */
typedef struct PairHeader7D {
    /* 0x00 */ u8 pad0[0x14];
    /* 0x14 */ u16 flags;
    /* 0x16 */ u8 pad16[0x2F - 0x16];
    /* 0x2F */ u8 unk2F;
} PairHeader7D;

typedef struct PairObj7D {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x39 - 0x18];
    /* 0x39 */ u8 unk39;
    /* 0x3A */ u8 pad3A[0x40 - 0x3A];
    /* 0x40 */ PairHeader7D * N64P header;
    /* 0x44 */ u8 pad44[0x48 - 0x44];
    /* 0x48 */ s16 type;
    /* 0x4A */ s16 unk4A;
    /* 0x4C */ SphereSet * N64P set;
    /* 0x50 */ u8 pad50[0x54 - 0x50];
    /* 0x54 */ f32 * N64P unk54;
    /* 0x58 */ u8 pad58[0x68 - 0x58];
    /* 0x68 */ void * N64P state;
    /* 0x6C */ u8 pad6C[0xA0 - 0x6C];
    /* 0xA0 */ u8 unkA0; // JFG: set: no pair collisions
} PairObj7D;

/* JFG: a player's state (type 1), the fields used here */
typedef struct PairPlayer7D {
    /* 0x000 */ s8 player;
    /* 0x001 */ s8 character; // JFG: bits 0-1 both set: func_8007D168 hands a player pair to a module
    /* 0x002 */ u8 unk2;
    /* 0x003 */ u8 unk3;      // JFG: bit 3 (bit 3 of the big-endian word at 0)
    /* 0x004 */ u8 pad4[0x190 - 0x4];
    /* 0x190 */ u8 flags190;
    /* 0x191 */ u8 pad191[0x50C - 0x191];
    /* 0x50C */ PairObj7D * N64P unk50C;
} PairPlayer7D;

/* JFG: the state of a shot-like object (types 0x40, 0x99-0x9C, 0xA1), the fields used here */
typedef struct PairShot7D {
    /* 0x00 */ PairObj7D * N64P owner;
    /* 0x04 */ PairObj7D * N64P prevOwner;
    /* 0x08 */ s16 unk8;
    /* 0x0A */ u8 padA[0x82 - 0xA];
    /* 0x82 */ u8 flags;
} PairShot7D;

/* JFG: the state of objects of types 0xA6 and 0xA7, the fields used here */
typedef struct PairBeam7D {
    /* 0x00 */ u8 unk0;
    /* 0x01 */ u8 unk1;
    /* 0x02 */ u8 pad2[0xA0 - 0x2];
    /* 0xA0 */ PairObj7D * N64P owner;
} PairBeam7D;

/* JFG: the state of an object of type 0x18 (a troop member, m003's M003Member), the fields used here: IDO's bits 8
   (unk2 & 1) and 3 (`headless`: one of the forest's people, not an enemy) of the member's word 0. That word is a
   bit-field, which the host lays out from the low bit where IDO starts at the top, so a host build (PORT_HOST)
   declares the fields where those bits land in the host's word: unk2 is the host's bit 23 and headless the host's
   bit 28. Under IDO unk2 is bits 15-8 (read as the byte at 2, as the ROM does) and headless bit 3 (the ROM reads the
   word: lw; sll 28; bltz). */
#ifdef PORT_HOST
typedef struct PairInfo7D {
    /* 0x00 */ u32 pad0_0 : 23;
    /* 0x00 */ u32 unk2 : 1;
    /* 0x00 */ u32 pad0_24 : 4;
    /* 0x00 */ u32 headless : 1;
    /* 0x00 */ u32 pad0_29 : 3;
} PairInfo7D;
#else
typedef struct PairInfo7D {
    /* 0x00 */ u32 pad0_16 : 16;
    /* 0x00 */ u32 unk2 : 8;
    /* 0x00 */ u32 pad0_4 : 4;
    /* 0x00 */ u32 headless : 1;
    /* 0x00 */ u32 pad0_0 : 3;
} PairInfo7D;
#endif

/* JFG: a character record, the fields used here */
typedef struct PairChar7D {
    /* 0x00 */ u8 pad0[0x26];
    /* 0x26 */ u16 unk26;
    /* 0x28 */ u8 pad28[0x46 - 0x28];
    /* 0x46 */ u16 unk46; // JFG: unk26's limit
} PairChar7D;

/* JFG: what a module function returns for an object of type 0x18, the field used here: bit 3 of the word at 0x24
   (the ROM reads the word: lw; sll 28; bltz). The host build keeps the earlier byte view: bit 3 of the byte at
   0x27 (NOT PORTABLE either way: what the host stores there is not checked). */
#ifdef PORT_HOST
typedef struct PairModResult7D {
    /* 0x00 */ u8 pad0[0x27];
    /* 0x27 */ u8 pad27_0 : 3;
    /* 0x27 */ u8 bit3 : 1;
    /* 0x27 */ u8 pad27_4 : 4;
} PairModResult7D;
#else
typedef struct PairModResult7D {
    /* 0x00 */ u8 pad0[0x24];
    /* 0x24 */ u32 pad24_4 : 28;
    /* 0x24 */ u32 bit3 : 1;
    /* 0x24 */ u32 pad24_0 : 3;
} PairModResult7D;
#endif

struct PointPair;
void obj_move_with_points(Obj7E *obj, struct PointPair *pair, f32 x2, f32 y2, f32 z2, f32 x, f32 y, f32 z);
void music_jingle_play(u8 seqID);
void free_object(void *object);
void audspat_play_sound_at_position(u16 soundId, f32 x, f32 y, f32 z, u8 flags, void **handlePtr);
void spawn_object_from_list(s16 index, s16 x, s16 y, s16 z, s32 arg4, s32 arg5);
void stats_kill_add(s32 weapon);
void stats_hit_add(s32 weapon);
void func_8003B590(u8 *obj, s32 index);
void func_80032128(void *obj);
void *func_80054530(); // a module function (patched in by the runtime linker)
/* The module trap called with three floats and two ints; needs `func_80054530_fffii = 0x80054530;` in
   undefined_syms.us.txt (a prototyped alias gives the ROM's jal; a cast function pointer gives jalr). */
void func_80054530_fffii(f32 x, f32 y, f32 z, s32 a, s32 b);

#ifdef NON_MATCHING
/**
 * JFG: two objects whose hit sets (sa, sb) touch. Two players go to a module function (when both have bits 0-1 of
 * their second state byte set). Otherwise the higher-typed object (obj) meets the other: objects marked unkA0 are
 * skipped, and shots skip their owners. A type 0x99 shot hitting a player counts a hit in the player's character
 * record (up to its limit) and is freed. With a player: type 2 objects are pushed out of the player's spheres (as
 * their state point), a type 0x18 object either goes to a module function or flags the player, 0x3D and 0x86 are
 * ignored. Then by obj's type: shots (0x99) play a sound, go to module functions and add kills and hits, 0x9A
 * explodes (a sound and object 0x10), 0xA1 spawns object 0xE, 0x9B, 0xA6 and 0xA7 set state values; any other pair
 * is pushed apart, horizontally if either set is of kind 2, the push shared by the sets' weights (a negative weight
 * does not move; a player against a fixed object takes all of it), and both sets record the hit.
 * NON_MATCHING: a first body written from the ROM (851 words for the ROM's 844, the ROM's frame 0x90 and stack
 * slots; 492 aligned rows, mostly t-register numbering and the push weights' block), checked equal to it by
 * simulation. The bit-3 tests are 1-bit bit-fields of the words, as the ROM reads them (lw; sll 28; bltz).
 * NOT PORTABLE: PairModResult7D's bit (see its declaration).
 */
void func_8007D168(PairObj7D *a, SphereSet *sa, PairObj7D *b, SphereSet *sb) {
    f32 dx;
    f32 dy;
    f32 dz;
    f32 d;
    f32 r;
    f32 f;
    f32 wA;
    f32 wB;
    PairObj7D *other;
    PairObj7D *obj;
    PairObj7D *owner;
    PairShot7D *shot;
    PairPlayer7D *player;
    PairChar7D *chr;
    PairInfo7D *info;
    f32 sum;
    UNUSED s32 pad;
    f32 *pts;
    f32 x0;
    f32 y0;
    f32 z0;
    PairShot7D *st;
    PairInfo7D *ost;
    PairModResult7D *res;

    if (a->type == 1 && b->type == 1) {
        if ((((PairPlayer7D *) a->state)->character & 3) == 3 && (((PairPlayer7D *) b->state)->character & 3) == 3) {
            func_80054530(a, b);
        }
        return;
    }
    if (a->type < b->type) {
        obj = b;
        other = a;
    } else {
        obj = a;
        other = b;
    }
    if (obj->unkA0 != 0 || other->unkA0 != 0) {
        return;
    }
    switch (obj->type) {
        case 0x9B:
            owner = ((PairShot7D *) obj->state)->owner;
            if (owner != NULL) {
                if (owner == other) {
                    return;
                }
                if (owner->type == 1 && ((PairPlayer7D *) owner->state)->unk50C == other) {
                    return;
                }
            }
            break;
        case 0x40:
        case 0x9A:
        case 0x9C:
        case 0xA1:
            if (((PairShot7D *) obj->state)->owner == other) {
                return;
            }
            break;
        case 0xA6:
        case 0xA7:
            owner = ((PairBeam7D *) obj->state)->owner;
            if (owner != NULL) {
                if (owner == other) {
                    return;
                }
                if (owner->type == 1 && ((PairPlayer7D *) owner->state)->unk50C == other) {
                    return;
                }
            }
            break;
        case 0x99:
            shot = obj->state;
            if (shot->owner != other && (shot->flags & 0x20)) {
                return;
            }
            break;
    }
    if (other->type == 1 && obj->type == 0x99) {
        player = other->state;
        chr = (PairChar7D *) char_record_lookup(player->player, player->character);
        shot = obj->state;
        if (shot->owner == other) {
            if (!(shot->flags & 0x25)) {
                return;
            }
            chr->unk26++;
            if (chr->unk46 < chr->unk26) {
                chr->unk26 = chr->unk46;
            }
            music_jingle_play(0xD);
            free_object(obj);
            return;
        }
        if (shot->flags & 0x21) {
            chr->unk26++;
            if (chr->unk46 < chr->unk26) {
                chr->unk26 = chr->unk46;
            }
            music_jingle_play(0xD);
            free_object(obj);
            return;
        }
    }
    if (obj->set->spheres == NULL && other->set->spheres != NULL &&
        !sphere_overlaps_set((CollisionSphere *) obj->set, other->set)) {
        return;
    }
    if (other->type == 1) {
        switch (obj->type) {
            case 0x18:
                info = obj->state;
                if (info->headless) {
                    func_8003B590((u8 *) other, 9);
                    func_80054530(obj);
                    return;
                }
                if (obj->unk4A == 0x2CE) {
                    obj->set->unk6 = -0x400;
                    return;
                }
                if (obj->set->spheres == NULL) {
                    if (!(info->unk2 & 1)) {
                        ((PairPlayer7D *) other->state)->flags190 |= 0x80;
                    }
                    return;
                }
                break;
            case 2:
                pts = obj->state;
                x0 = pts[0];
                y0 = pts[1];
                z0 = pts[2];
                spheres_push_out(&pts[0], &pts[1], &pts[2], 12.0f, other->set);
                dx = pts[0] - x0;
                dy = pts[1] - y0;
                dz = pts[2] - z0;
                obj->x += dx;
                obj->y += dy;
                obj->z += dz;
                obj->set->pos.x += dx;
                obj->set->pos.y += dy;
                obj->set->pos.z += dz;
                return;
            case 0x3D:
            case 0x86:
                return;
        }
    }
    if (other->type == 0x18 && obj->type == 0x3D) {
        return;
    }
    switch (obj->type) {
        case 0x97:
            break;
        case 0x99:
            st = obj->state;
            if (other->header->flags & 0x8000) {
                func_80054530(obj, st);
                return;
            }
            if (other->type == 0x57) {
                other->set->unk6 = 0;
                st->flags |= 4;
                st->prevOwner = st->owner;
                break;
            }
            if (other->type == 0x18) {
                ost = other->state;
                res = func_80054530(other);
                if (!(st->flags & 4)) {
                    audspat_play_sound_at_position(0x9A, obj->x, obj->y, obj->z, 4, NULL);
                }
                if (res != NULL && res->bit3) {
                    func_80054530(other, obj);
                    st->flags |= 4;
                    st->prevOwner = st->owner;
                    if (ost->headless) {
                        return;
                    }
                    stats_kill_add(9);
                    stats_hit_add(9);
                    return;
                }
                func_80054530(obj, st);
                if (ost->headless) {
                    return;
                }
                stats_hit_add(9);
                return;
            }
            if (other->type == 1) {
                audspat_play_sound_at_position(0x9A, obj->x, obj->y, obj->z, 4, NULL);
                st->flags |= 4;
                st->prevOwner = st->owner;
                other->set->unk3C = obj;
                func_80032128(other);
                stats_kill_add(9);
                stats_hit_add(9);
                return;
            }
            break;
        case 0x9A:
            audspat_play_sound_at_position(0x22, obj->x, obj->y, obj->z, 4, NULL);
            spawn_object_from_list(0x10, obj->x, obj->y, obj->z, 100, 0);
            free_object(obj);
            return;
        case 0x9B:
            ((PairShot7D *) obj->state)->unk8 = 0;
            break;
        case 0xA1:
            if (other->type == 0x18 || other->type == 1) {
                func_80054530_fffii(obj->x, obj->y, obj->z, *obj->unk54 * 255.0f, other->header->unk2F);
            }
            spawn_object_from_list(0xE, obj->x, obj->y, obj->z, 100, 0);
            ((PairShot7D *) obj->state)->unk8 = 0;
            obj->unk39 = 0;
            break;
        case 0xA6:
        case 0xA7:
            ((PairBeam7D *) obj->state)->unk1 = 5;
            break;
        default:
            if (sa->unk34 < 0.0f) {
                if (a->type == 1 && sb->unk34 < 0.0f) {
                    wB = 0.0f;
                    wA = 1.0f;
                } else {
                    wB = 1.0f;
                    wA = 0.0f;
                }
            } else if (sb->unk34 < 0.0f) {
                if (b->type == 1 && sa->unk34 < 0.0f) {
                    wB = 1.0f;
                    wA = 0.0f;
                } else {
                    wB = 0.0f;
                    wA = 1.0f;
                }
            } else {
                sum = sa->unk34 + sb->unk34;
                wB = sb->unk34 / sum;
                wA = sa->unk34 / sum;
            }
            dx = sb->pos.x - sa->pos.x;
            dy = sb->pos.y - sa->pos.y;
            dz = sb->pos.z - sa->pos.z;
            r = sa->radius + sb->radius;
            if (a->type == 1 && sb->spheres != NULL) {
                player_spheres_push_out((PushObj *) a, sa, (PushObj *) b, sb);
            } else if (b->type == 1 && sa->spheres != NULL) {
                player_spheres_push_out((PushObj *) b, sb, (PushObj *) a, sa);
            } else if (sa->unk30 == 2 || sb->unk30 == 2) {
                d = sqrtf(dx * dx + dz * dz);
                if (d != 0.0f) {
                    f = r / d - 1.0f;
                    dx *= f;
                    dz *= f;
                }
                if (0.0f < wA) {
                    obj_move_with_points((Obj7E *) a, (struct PointPair *) sa, sa->pos.x, sa->prevPos.y, sa->pos.z,
                                         sa->pos.x - dx * wA, sa->pos.y, sa->pos.z - dz * wA);
                }
                if (0.0f < wB) {
                    obj_move_with_points((Obj7E *) b, (struct PointPair *) sb, sb->pos.x, sb->prevPos.y, sb->pos.z,
                                         sb->pos.x + dx * wB, sb->pos.y, sb->pos.z + dz * wB);
                }
            } else {
                d = sqrtf(dx * dx + dy * dy + dz * dz);
                if (d != 0.0f) {
                    f = r / d - 1.0f;
                    dx *= f;
                    dy *= f;
                    dz *= f;
                }
                if (0.0f < wA) {
                    obj_move_with_points((Obj7E *) a, (struct PointPair *) sa, sa->pos.x, sa->pos.y, sa->pos.z,
                                         sa->pos.x - dx * wA, sa->pos.y - dy * wA, sa->pos.z - dz * wA);
                }
                if (0.0f < wB) {
                    obj_move_with_points((Obj7E *) b, (struct PointPair *) sb, sb->pos.x, sb->pos.y, sb->pos.z,
                                         sb->pos.x + dx * wB, sb->pos.y + dy * wB, sb->pos.z + dz * wB);
                }
            }
            sa->unkA |= 0x20;
            sa->unk3C = b;
            sb->unkA |= 0x20;
            sb->unk3C = a;
            break;
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_8007D168);
#endif

/* JFG: a pair of points moved together with an object (only the fields used here) */
typedef struct PointPair {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ f32 x2;
    /* 0x1C */ f32 y2;
    /* 0x20 */ f32 z2;
} PointPair;

typedef struct SegmentBox {
    /* 0x00 */ s16 x1, y1, z1;
    /* 0x06 */ s16 x2, y2, z2;
} SegmentBox;

SegmentBox *block_boundbox(s32 segmentID);
s32 get_level_segment_index_from_position(f32 xPos, f32 yPos, f32 zPos);

/* JFG: move the pair's points to (x2, y2, z2) and (x, y, z), the object's state points with them (type 2) and
   the object by the first point's x offset on all three axes, then update its level segment. */
void obj_move_with_points(Obj7E *obj, PointPair *pair, f32 x2, f32 y2, f32 z2, f32 x, f32 y, f32 z) {
    s32 ix;
    s32 iy;
    s32 iz;
    f32 dx2;
    f32 dy2;
    f32 dz2;
    f32 dx;
    f32 dy;
    f32 dz;
    SegmentBox *box;
    f32 *pts;

    dx2 = x2 - pair->x2;
    dy2 = y2 - pair->y2;
    dz2 = z2 - pair->z2;
    dx = x - pair->x;
    dy = y - pair->y;
    dz = z - pair->z;
    pair->x2 += dx2;
    pair->y2 += dy2;
    pair->z2 += dz2;
    pair->x += dx;
    pair->y += dy;
    pair->z += dz;
    if (obj->type == 2) {
        pts = (f32 *) obj->state;
        pts[0] += dx;
        pts[1] += dy;
        pts[2] += dz;
        pts[3] += dx2;
        pts[4] += dy2;
        pts[5] += dz2;
    }
    /* (the game's own quirk: dx on all three axes) */
    obj->x += dx;
    obj->y += dx;
    obj->z += dx;
    if (obj->segmentID == -1) {
        obj->segmentID = get_level_segment_index_from_position(obj->x, obj->y, obj->z);
    } else {
        ix = obj->x;
        iy = obj->y;
        iz = obj->z;
        box = block_boundbox(obj->segmentID);
        if (box->x2 < ix || ix < box->x1 || box->y2 < iy || iy < box->y1 || box->z2 < iz || iz < box->z1) {
            obj->segmentID = get_level_segment_index_from_position(obj->x, obj->y, obj->z);
        }
    }
}

typedef struct RacerInfo {
    /* 0x00 */ s8 playerIndex;
} RacerInfo;

typedef struct RacerObj {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x68 - 0x18];
    /* 0x68 */ RacerInfo * N64P racer;
} RacerObj;

RacerObj **get_racer_objects(s32 *numRacers);

/* JFG: DKR's obj_dist_racer: the racers within radius of (x, y, z) (2D when is2dCheck), sorted nearest first. */
s32 obj_dist_racer(f32 x, f32 y, f32 z, f32 radius, s32 is2dCheck, RacerObj **sortObj) {
    f32 distances[8];
    s32 i;
    s32 j;
    RacerObj **racers;
    RacerObj *racerObj;
    RacerInfo *racer;
    f32 xDiff;
    f32 yDiff;
    f32 zDiff;
    s32 numRacers;
    f32 dist;
    s32 result;
    f32 swapf;

    result = 0;
    radius *= radius;
    racers = get_racer_objects(&numRacers);
    if (numRacers > 0) {
        do {
            racerObj = *racers++;
            racer = racerObj->racer;
            if (racer->playerIndex >= 0 && racer->playerIndex < 4) {
                xDiff = racerObj->x - x;
                zDiff = racerObj->z - z;
                dist = xDiff * xDiff + zDiff * zDiff;
                if (!is2dCheck) {
                    yDiff = racerObj->y - y;
                    dist += yDiff * yDiff;
                }
                if (dist < radius) {
                    distances[result] = sqrtf(dist);
                    sortObj[result] = racerObj;
                    result++;
                }
            }
        } while (--numRacers > 0);
        i = result - 1;
        while (i > 0) {
            j = 0;
            do {
                if (distances[j + 1] < distances[j]) {
                    swapf = distances[j];
                    racerObj = sortObj[j];
                    distances[j] = distances[j + 1];
                    sortObj[j] = sortObj[j + 1];
                    distances[j + 1] = swapf;
                    sortObj[j + 1] = racerObj;
                }
                j++;
            } while (j < i);
            i--;
        }
    }
    return result;
}

/* JFG: one player's multiplayer scores (0xA0 bytes; 45750.c has the whole record) */
typedef struct MultiPlayerScore {
    /* 0x00 */ u16 kills[4];  // JFG: by victim
    /* 0x08 */ u16 deaths[4]; // JFG: by killer
    /* 0x10 */ s16 score;
    /* 0x12 */ u8 pad12;
    /* 0x13 */ s8 lives;
    /* 0x14 */ u8 pad14[0xA0 - 0x14];
} MultiPlayerScore;
extern MultiPlayerScore D_800FED50[4];
extern u8 D_800A4FC4; // JFG: a multiplayer game
extern u8 D_800A4FD8; // JFG: the multiplayer game type

typedef struct PlayerState {
    /* 0x00 */ s8 player;
} PlayerState;

typedef struct PlayerObject {
    /* 0x00 */ u8 pad0[0x48];
    /* 0x48 */ s16 behaviorId;
    /* 0x4A */ u8 pad4A[0x68 - 0x4A];
    /* 0x68 */ PlayerState * N64P state;
} PlayerObject;

void *func_80054530(); // a module function (patched in by the runtime linker)

/* JFG: in a multiplayer game, score killer's kill of victim (both players); TRUE if it was scored. */
s32 multiplayer_score_kill(PlayerObject *killer, PlayerObject *victim) {
    PlayerState *k;
    PlayerState *v;

    if (D_800A4FC4 && killer->behaviorId == 1 && victim->behaviorId == 1) {
        k = killer->state;
        v = victim->state;
        D_800FED50[k->player].kills[v->player]++;
        D_800FED50[v->player].deaths[k->player]++;
        if ((D_800A4FD8 & 0x30) == 0x30) {
            D_800FED50[v->player].lives--;
        }
        if (killer != victim) {
            D_800FED50[k->player].score++;
        } else {
            D_800FED50[k->player].score--;
        }
        func_80054530(k, 0x9F);
        return TRUE;
    }
    return FALSE;
}

Obj7E **collision_objects_get(s32 *count) {
    *count = D_801047E0;
    return D_801047E4;
}

void obj_update_matrices(Obj7E *obj, s32 arg1);
void func_8007E794(Obj7E *obj);

void func_8007E4A0(Obj7E *obj) {
    Obj7EData *data = obj->data;
    s8 value = obj->header->unk71;

    if (value >= 0) {
        data->modelIndex = value;
    } else {
        data->modelIndex = obj->modelIndex;
    }
    obj_update_matrices(obj, 1);
    obj_update_matrices(obj, 1);
    func_8007E794(obj);
}

void func_8007E504(void) {
    s32 i;
    Obj7E *obj;
    Obj7EData *data;
    s8 value;

    for (i = 0; i < D_801047E0; i++) {
        obj = D_801047E4[i];
        data = obj->data;
        value = obj->header->unk71;
        if (value >= 0) {
            data->modelIndex = value;
        } else {
            data->modelIndex = obj->modelIndex;
        }
        obj_update_matrices(obj, 0);
        if (data->unk12C != 0) {
            func_8007E794(obj);
        }
        data->unk12E = 0;
        data->unk132 = 0;
        data->unk130 = 0;
        data->unk12A = 0;
    }
}

/* DKR's ObjectTransform layout */
typedef struct Obj7ETransform {
    /* 0x00 */ s16 yaw;
    /* 0x02 */ s16 pitch;
    /* 0x04 */ s16 roll;
    /* 0x06 */ s16 flags;
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
} Obj7ETransform;

void func_8004A014(Obj7ETransform *trans, f32 mtx[4][4]); // JFG: matrix from an (inverse-order) transform
void func_80049DC0(Obj7E *obj, f32 mtx[4][4]);            // JFG: matrix from an object's transform

/* JFG: if the object moved or turned (or force is set), rebuild its transform and inverse matrices (double-buffered). */
void obj_update_matrices(Obj7E *obj, s32 force) {
    Obj7EData *data = obj->data;
    Obj7ETransform trans;

    if (obj->x != data->prevX || obj->y != data->prevY || obj->z != data->prevZ || obj->yaw != data->prevYaw ||
        obj->pitch != data->prevPitch || obj->roll != data->prevRoll) {
        data->unk12C = 1;
    } else {
        data->unk12C = 0;
    }
    if (data->unk12C || force) {
        data->mtxIndex ^= 1;
        obj->yaw &= 0xFFF0;
        obj->pitch &= 0xFFF0;
        obj->roll &= 0xFFF0;
        trans.x = -obj->x;
        trans.y = -obj->y;
        trans.z = -obj->z;
        trans.scale = 1.0f / obj->scale;
        trans.roll = -obj->roll;
        trans.pitch = -obj->pitch;
        trans.yaw = -obj->yaw;
        func_8004A014(&trans, data->mtx[data->mtxIndex]);
        func_80049DC0(obj, data->mtx2[data->mtxIndex]);
    }
}

/* JFG: the object's world bounding box: its model's box transformed by its current matrix
 * (same pattern as func_8007E9E0). xform[j][i] is read as the byte offset (j * 4 + i) * 4 (as func_8007E9E0),
 * which gives the ROM's loop shape and min pointer. The model and matrix are looked up through cur, a second
 * pointer to the object's data (the ROM's frame has its word); with data alone, i and the column pointer swap
 * registers. */
void func_8007E794(Obj7E *obj) {
    Obj7EData *data;
    f32 (*xform)[4];
    Obj7EModel *model;
    s32 i;
    s32 j;
    f32 *lo;
    f32 *hi;
    f32 a;
    f32 b;
    Obj7EData *cur;
    s16 min[3];
    s16 max[3];

    cur = obj->data;
    model = obj->modelInstances[cur->modelIndex];
    xform = cur->mtx2[cur->mtxIndex];
    data = cur;
    data->bboxMin[0] = xform[3][0];
    data->bboxMin[1] = xform[3][1];
    data->bboxMin[2] = xform[3][2];
    data->bboxMax[0] = data->bboxMin[0];
    data->bboxMax[1] = data->bboxMin[1];
    data->bboxMax[2] = data->bboxMin[2];
    min[0] = (f32) model->bboxMin[0];
    min[1] = (f32) model->bboxMin[1];
    min[2] = (f32) model->bboxMin[2];
    max[0] = (f32) model->bboxMax[0];
    max[1] = (f32) model->bboxMax[1];
    max[2] = (f32) model->bboxMax[2];
    lo = data->bboxMin;
    hi = data->bboxMax;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            a = *(f32 *) ((u8 *) xform + (j * 4 + i) * 4) * min[j];
            b = *(f32 *) ((u8 *) xform + (j * 4 + i) * 4) * max[j];
            if (a < b) {
                lo[i] += a;
                hi[i] += b;
            } else {
                lo[i] += b;
                hi[i] += a;
            }
        }
    }
}

/* JFG: transform a bounding box (min and max corners) by a matrix, giving the box around the result. The element
 * mtx[i][j] is read as a byte offset, (i * 4 + j) * 4 from mtx: that keeps j as the outer counter (mtx + j * 4
 * recomputed each pass) and gives the inner loop its i * 4 counter and walking column pointer. */
void func_8007E9E0(f32 mtx[4][4], f32 *min, f32 *max) {
    f32 newMin[4];
    s32 i;
    f32 newMax[4];
    s32 j;
    f32 a;
    f32 b;
    UNUSED s32 pad;

    newMin[0] = 0.0f;
    newMin[1] = 0.0f;
    newMin[2] = 0.0f;
    newMax[0] = 0.0f;
    newMax[1] = 0.0f;
    newMax[2] = 0.0f;
    newMin[3] = 1.0f;
    newMax[3] = 1.0f;
    for (j = 0; j < 4; j++) {
        for (i = 0; i < 4; i++) {
            a = *(f32 *) ((u8 *) mtx + (i * 4 + j) * 4) * min[i];
            b = *(f32 *) ((u8 *) mtx + (i * 4 + j) * 4) * max[i];
            if (a < b) {
                newMin[j] += a;
                newMax[j] += b;
            } else {
                newMin[j] += b;
                newMax[j] += a;
            }
        }
    }
    min[0] = newMin[0];
    min[1] = newMin[1];
    min[2] = newMin[2];
    max[0] = newMax[0];
    max[1] = newMax[1];
    max[2] = newMax[2];
}

extern s32 D_801047F0; // JFG: the number of entries
s32 box_range_cell_mask(s16 *box, s32 minX, s32 minY, s32 minZ, s32 maxX, s32 maxY, s32 maxZ);

/**
 * JFG: collect the collision objects whose boxes the box from a to b touches (not exclude; at most 16, nearest
 * first), then list each object and those of its triangles in the cells the box covers (in batches matching mask1
 * unless they match mask2; mask1 -1: every batch, triangles with an edge flag 0x38), up to the level's limit.
 * The first loop is a guarded do-while with the list pointer loaded inside the guard; the empty if on level (set by
 * then) gives that block the extra uopt block the ROM's colouring needs (likely a compiled-out check). The later
 * loops share k (the box-test counter) as their object index. pad is the word of a local the original had (without
 * it the frame is 8 bytes short).
 */
void func_8007EB6C(f32 *a, f32 *b, s32 mask1, s32 mask2, Obj7E *exclude) {
    LevelHeader *level;
    Obj7E *objs[16];
    s32 count;
    s32 i;
    s32 j;
    s32 k;
    s32 inside;
    f32 dists[16];
    f32 dx;
    f32 dy;
    f32 dz;
    Obj7E *obj;
    f32 boxA[4];
    f32 boxB[4];
    Obj7EData *data;
    Obj7EModel *model;
    ModelHeader7E *header;
    ModelEdges7E *edges;
    UNUSED s32 pad;
    s32 batch;
    s32 tri;
    s32 start;
    s32 end;
    s32 useAll;
    s32 flags;
    u32 mask;
    s32 minX;
    s32 minY;
    s32 minZ;
    s32 maxX;
    s32 maxY;
    s32 maxZ;
    u32 masks[16];
    Obj7E **list;

    level = level_header();
    count = 0;
    i = 0;
    if (D_801047E0 > 0) {
        list = D_801047E4;
        if (level) {}
        do {
            obj = list[i];
            if (obj == exclude) {
                continue;
            }
            if (!(obj->flags->flags & 1)) {
                continue;
            }
            data = obj->data;
            inside = TRUE;
            for (k = 0; k < 3 && inside; k++) {
                if (a[k] < data->bboxMin[k] && b[k] < data->bboxMin[k]) {
                    inside = FALSE;
                } else if (data->bboxMax[k] < a[k] && data->bboxMax[k] < b[k]) {
                    inside = FALSE;
                }
            }
            if (inside && count < 16) {
                dx = data->bboxMin[0] - a[0];
                dy = data->bboxMin[1] - a[1];
                dz = data->bboxMin[2] - a[2];
                objs[count] = obj;
                dists[count] = dx * dx + dy * dy + dz * dz;
                j = count;
                while (j > 0 && dists[j] < dists[j - 1]) {
                    dx = dists[j]; // dx as the swap temporary
                    dists[j] = dists[j - 1];
                    dists[j - 1] = dx;
                    obj = objs[j];
                    objs[j] = objs[j - 1];
                    objs[j - 1] = obj;
                    j--;
                }
                count++;
                if (count >= 16) {
                    i = D_801047E0;
                }
            }
        } while (++i < D_801047E0);
    }
    for (k = 0; k < count; k++) {
        obj = objs[k];
        data = obj->data;
        model = obj->modelInstances[data->modelIndex];
        boxA[0] = a[0];
        boxA[1] = a[1];
        boxA[2] = a[2];
        boxA[3] = 1.0f;
        boxB[0] = b[0];
        boxB[1] = b[1];
        boxB[2] = b[2];
        boxB[3] = 1.0f;
        func_8007E9E0(data->mtx[data->mtxIndex], boxA, boxB);
        minX = boxA[0];
        minY = boxA[1];
        minZ = boxA[2];
        maxX = boxB[0];
        maxY = boxB[1];
        maxZ = boxB[2];
        masks[k] = box_range_cell_mask(model->bboxMin, minX, minY, minZ, maxX, maxY, maxZ);
    }
    if (mask1 == -1) {
        useAll = TRUE;
    } else {
        useAll = FALSE;
    }
    D_801047F0 = 0;
    for (k = 0; k < count; k++) {
        obj = objs[k];
        data = obj->data;
        model = obj->modelInstances[data->modelIndex];
        header = model->header;
        if (model->edges != NULL) {
            edges = model->edges;
        } else {
            edges = header->edges;
        }
        mask = masks[k];
        D_801047F4[D_801047F0] = (s32) obj & 0x7FFFFFFF;
        D_801047F0++;
        for (batch = 0; batch < header->numBatches; batch++) {
            flags = header->batches[batch].flags;
            start = header->batches[batch].facesOffset;
            end = header->batches[batch + 1].facesOffset;
            if (!(flags & mask2) && !useAll && (flags & mask1)) {
                start = end;
            }
            for (tri = start; tri < end; tri++) {
                start = edges->cellMasks[tri] & mask; // start (dead here) holds the triangle's cells
                if (useAll) {
                    if ((edges->edgeFlags[tri] & 0x38) && (start & 0xFF) && (start & 0xFF00)) {
                        D_801047F4[D_801047F0] = (s32) &edges->records[tri];
                        D_801047F8[D_801047F0] = batch;
                        D_801047FC[D_801047F0] = tri;
                        D_801047F0++;
                    }
                } else if (obj->type == 0x37) {
                    if ((start & 0xFF) && (start & 0xFF00)) {
                        D_801047F4[D_801047F0] = (s32) &edges->records[tri];
                        D_801047F8[D_801047F0] = batch;
                        D_801047FC[D_801047F0] = tri;
                        D_801047F0++;
                    }
                } else if ((start & 0xFF) && (start & 0xFF00) && (start & 0xFF0000)) {
                    D_801047F4[D_801047F0] = (s32) &edges->records[tri];
                    D_801047F8[D_801047F0] = batch;
                    D_801047FC[D_801047F0] = tri;
                    D_801047F0++;
                }
                if (D_801047F0 >= level->unkEE) {
                    batch = header->numBatches;
                    tri = end;
                    k = count;
                }
            }
        }
    }
}

/* JFG: what the sweep tests fill in (12D50.c's SweepHit) */
typedef struct SweepHit7E {
    /* 0x00 */ Obj7E * N64P obj;
    /* 0x04 */ f32 pos[3];
    /* 0x10 */ f32 normal[3];
    /* 0x1C */ f32 unk1C; // JFG: the squared length of the move up to the contact
    /* 0x20 */ u32 unk20; // JFG: the batch flags of the triangle hit
    /* 0x24 */ u8 unk24;
    /* 0x25 */ u8 unk25; // JFG: 0x10 floor, 0x20 wall, 0x40 ceiling
    /* 0x26 */ u8 unk26;
    /* 0x27 */ s8 unk27; // JFG: counts changes of the object hit
} SweepHit7E;

/* JFG: an object's record of something that touched it (0x1C bytes) */
typedef struct ObjContact7E {
    /* 0x00 */ f32 x, y, z; // JFG: where, in the object's space
    /* 0x0C */ f32 unkC, unk10, unk14; // JFG: the toucher's unk1C..unk24
    /* 0x18 */ u8 flags;
    /* 0x19 */ u8 pad19[3];
} ObjContact7E;

s32 func_80049C84(f32 x, f32 z);
f32 func_80049C30(s32 angle); // cosine of a 16-bit angle
void func_80048B60(f32 *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz);
void func_8004A2FC(f32 *mtx, f32 *in, f32 *out);

#ifdef NON_MATCHING
/**
 * NON_MATCHING: a first body written from the ROM, at the ROM's length and frame (611 words, 0x150) with its stack
 * slots but for nd (spilled here, kept in f28 there), 450 aligned diffs: s-register numbering (to/hit/j get s2/s3/s4,
 * the ROM s1/s2/s3) and the FP temporaries throughout.
 * JFG: sweep a sphere (radius, the pushed-out distance radius2) moving from `from` to `to` against the entries'
 * object triangles (each object other than self, in its own space and scale): for the first triangle whose plane
 * the move crosses at a point inside the triangle's edge planes, fill in hit, push `to` out of the plane (flags 1
 * and 0x80: slide; else stand on floors, push off walls and ceilings), record the contact in the object (self
 * only, floors only) and count self's push on it. Type 0x37 objects transform `from` through a module function
 * instead of their matrices. As in the ROM, radius2 is divided by every object's scale in turn, and the object
 * values a triangle entry uses are those of the last object entry (func_8007EB6C always lists an object before
 * its triangles).
 */
s32 func_8007F280(Obj7E *self, f32 *from, f32 *to, SweepHit7E *hit, f32 radius, u16 flags, f32 radius2) {
    Obj7E *obj;
    Obj7EData *data;
    Obj7EModel *model;
    s32 i;
    ModelHeader7E *header;
    ModelEdges7E *edges;
    EdgeRecord7E *record;
    s32 entry;
    f32 *mtx;
    f32 plane[4];
    f32 p[3];
    s32 j;
    s32 inside;
    u32 edge;
    u32 flip;
    Plane7E *edgePlane;
    f32 nx;
    f32 ny;
    f32 nz;
    f32 nd;
    f32 d1;
    f32 d0;
    f32 hitX;
    f32 dist;
    f32 hitY;
    f32 hitZ;
    f32 q0;
    f32 q1;
    f32 q2;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 scale;
    f32 len;
    ObjContact7E *contact;
    s32 result;
    f32 t;

    result = 0;
    for (i = 0; i < D_801047F0; i++) {
        entry = D_801047F4[i];
        if (entry > 0) {
            obj = EDGE_ENTRY_OBJ(entry);
            data = obj->data;
            model = obj->modelInstances[data->modelIndex];
            header = model->header;
            if (model->edges != NULL) {
                edges = model->edges;
            } else {
                edges = header->edges;
            }
            mtx = data->mtx[data->mtxIndex][0];
            scale = obj->scale;
            radius2 /= scale;
            if (obj->type == 0x37) {
                p[0] = from[0];
                p[1] = from[1];
                p[2] = from[2];
                func_80054530(obj, &p[0], &p[1], &p[2]);
            } else if (data->unk12C != 0) {
                func_80048B60(data->mtx[data->mtxIndex ^ 1][0], from[0], from[1], from[2], &dx, &dy, &dz);
                func_80048B60(data->mtx2[data->mtxIndex][0], dx, dy, dz, &p[0], &p[1], &p[2]);
            } else {
                p[0] = from[0];
                p[1] = from[1];
                p[2] = from[2];
            }
        } else if (obj != self) {
            record = (EdgeRecord7E *) entry;
            func_8004A2FC(mtx, &edges->planes[record->plane].a, plane);
            nx = plane[0] * scale;
            ny = plane[1] * scale;
            nz = plane[2] * scale;
            nd = plane[3] * scale - radius;
            d1 = nx * to[0] + ny * to[1] + to[2] * nz + nd;
            if (d1 < 0.0f) {
                d0 = nx * p[0] + ny * p[1] + p[2] * nz + nd;
                if (0.0f <= d0) {
                    t = d0 / (d0 - d1);
                    dx = (to[0] - p[0]) * t;
                    dy = (to[1] - p[1]) * t;
                    dz = (to[2] - p[2]) * t;
                    hitX = p[0] + dx - radius * nx;
                    hitY = p[1] + dy - radius * ny;
                    hitZ = p[2] + dz - radius * nz;
                    inside = TRUE;
                    j = 0;
                    func_80048B60(mtx, hitX, hitY, hitZ, &q0, &q1, &q2);
                    for (; j < 3 && inside; j++) {
                        edge = record->edgePlanes[j];
                        flip = edge & 0x8000;
                        edgePlane = &edges->planes[edge ^ flip];
                        dist = edgePlane->a * q0 + edgePlane->b * q1 + edgePlane->c * q2 + edgePlane->d;
                        if (flip) {
                            dist = -dist;
                        }
                        if (radius2 < dist) {
                            inside = FALSE;
                        }
                    }
                    if (inside) {
                        hit->unk1C = dx * dx + dy * dy + dz * dz;
                        result = 1;
                        if (flags & 0x81) {
                            if (flags & 1) {
                                radius += 0.1f;
                                to[0] = radius * nx + hitX;
                                to[1] = radius * ny + hitY;
                                to[2] = radius * nz + hitZ;
                            } else {
                                d1 = 0.1f - d1;
                                to[0] += d1 * nx;
                                to[1] += d1 * ny;
                                to[2] += d1 * nz;
                            }
                            hit->pos[0] = nx;
                            hit->pos[1] = ny;
                            hit->pos[2] = nz;
                            if (ny >= 0.707f) {
                                hit->unk25 |= 0x10;
                            } else if (ny <= -0.866f) {
                                hit->unk25 |= 0x40;
                            } else {
                                hit->unk25 |= 0x20;
                            }
                        } else if (ny >= 0.707f) {
                            to[1] = -(to[2] * nz + nx * to[0] + nd) / ny + 0.1f;
                            hit->pos[0] = nx;
                            hit->pos[1] = ny;
                            hit->pos[2] = nz;
                            hit->unk25 |= 0x10;
                        } else if (ny <= -0.866f) {
                            d1 = 0.1f - d1;
                            to[0] += d1 * nx;
                            to[1] += d1 * ny;
                            to[2] += d1 * nz;
                            hit->unk25 |= 0x40;
                        } else {
                            /* a wall: push out horizontally, by the plane distance over the cosine of the
                             * slope of the push */
                            nd = -d1;
                            hitX = to[0] + nd * nx;
                            hitY = to[1] + nd * ny;
                            hitZ = to[2] + nd * nz;
                            dx = to[0] - hitX;
                            dy = to[1] - hitY;
                            dz = to[2] - hitZ;
                            dx = func_80049C30((s16) func_80049C84(dy, sqrtf(dx * dx + dz * dz)));
                            if (dx != 0.0f) {
                                d1 = (nd + 0.1f) / dx;
                                len = sqrtf(nx * nx + nz * nz);
                                to[0] += d1 * (nx / len);
                                to[2] += d1 * (nz / len);
                            } else {
                                to[0] = hitX;
                                to[1] = hitY;
                                to[2] = hitZ;
                            }
                            hit->unk25 |= 0x20;
                        }
                        hit->normal[0] = nx;
                        hit->normal[1] = ny;
                        hit->normal[2] = nz;
                        hit->unk24 = 0;
                        hit->unk20 = header->batches[D_801047F8[i]].flags;
                        if (obj != hit->obj) {
                            hit->obj = obj;
                            hit->unk27++;
                        }
                        if (self != NULL) {
                            if (data->contacts != NULL && (hit->unk25 & 0x10) && data->unk132 < 10) {
                                contact = &data->contacts[data->unk132];
                                func_80048B60(mtx, to[0], to[1], to[2], &contact->x, &contact->y, &contact->z);
                                contact->unkC = self->unk1C;
                                contact->unk10 = self->unk20;
                                contact->unk14 = self->unk24;
                                contact->flags = flags;
                                data->unk132++;
                            }
                            if (self->type == 0xA4) {
                                data->unk130 += 0x2D00;
                            } else if (self->type == 0xA5) {
                                data->unk130 += 0xF00;
                            } else if (self->type == 0xAC || self->type == 0xAA) {
                                data->unk130 += self->flags->unk6;
                            }
                            data->unk12A = 1;
                        }
                        i = D_801047F0;
                    }
                }
            }
        }
    }
    return result;
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_8007F280);
#endif

/* JFG: a collision edge of an object's model (0x30 bytes, as 12D50's TrackEdge) */
typedef struct ObjEdge {
    /* 0x00 */ f32 x0, y0, z0;
    /* 0x0C */ f32 x1, y1, z1;
    /* 0x18 */ f32 dirX, dirY, dirZ; // the unit vector from the first end to the second
    /* 0x24 */ f32 length;
    /* 0x28 */ Obj7E * N64P obj;
    /* 0x2C */ s16 batch;
    /* 0x2E */ s16 unk2E; // JFG: set from the triangle's flag bit (edge << 2)
} ObjEdge;

extern s32 D_801047F0; // JFG: the number of entries
extern s32 D_80104804; // JFG: the number of object edges

#ifdef NON_MATCHING
s32 func_80018024(f32 *start, f32 *dir, f32 *base, f32 *axis, f32 radius, f32 *in, f32 *out);
s32 func_800183D4(f32 *origin, f32 *dir, f32 *centre, f32 radius, f32 *tNear, f32 *tFar);

/**
 * NON_MATCHING: a first body written from the ROM: the ROM's frame (0x120) and declared slots, 632 of 634 words,
 * 170 aligned rows differ (the ROM reads data->mtxIndex once, keeping it across the first func_80048B60 call in a
 * byte temp; s-registers obj/i/found/&p are s5/s6/s7/fp in the ROM; FP temporaries).
 * JFG: 12D50's func_80017794 for the object edge list (D_80104800, func_800805F4): sweep a sphere of the given
 * radius from `from` to `to` against each object edge, in the edge's object's space (as func_8007F280 puts `from`
 * there: type 0x37 through a module function, data->unk12C through last frame's inverse then this frame's
 * transform, else as is; worked out again only when the object changes), as a cylinder around the edge
 * (func_80018024; the hit must fall within the edge) or else a sphere at either end (func_800183D4). The first
 * edge hit within the move stops the sweep: the contact normal (from the edge to the sphere's centre at contact,
 * over the radius) is the plane `to` is pushed out of (flag 1 puts `to` at the contact centre instead; flags 0x81
 * slide, else floors, ceilings and walls as func_8007F280). hit gets the squared distance to the contact, the
 * normal, the kind (unk25 0x10/0x20/0x40), the edge's batch flags and unk2E, and the object (unk27 counts
 * changes). Returns 1 on a hit. As in the ROM, `from`'s move (dir, len) is the one worked out for the last object
 * change, and is used unset if the first edge's object is NULL.
 */
s32 func_8007FC0C(f32 *from, f32 *to, SweepHit7E *hit, f32 radius, u16 flags) {
    s32 i;
    Obj7E *obj;
    Obj7EData *data;
    ModelHeader7E *header;
    Obj7EModel *model;
    f32 in;
    f32 out;
    f32 p[3];
    f32 dir[3];
    f32 len;
    f32 nx;
    f32 ny;
    f32 nz;
    f32 d;
    f32 distTo;
    f32 wx;
    f32 wy;
    f32 wz;
    f32 t;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 px;
    f32 py;
    f32 pz;
    ObjEdge *edge;
    s32 found;

    obj = NULL;
    found = 0;
    for (i = 0; i < D_80104804; i++) {
        if (obj != D_80104800[i].obj) {
            data = D_80104800[i].obj->data;
            model = D_80104800[i].obj->modelInstances[data->modelIndex];
            if (hit) {} // no code; changes register allocation (hit is the argument, always set)
            obj = D_80104800[i].obj;
            header = model->header;
            if (obj->type == 0x37) {
                p[0] = from[0];
                p[1] = from[1];
                p[2] = from[2];
                func_80054530(obj, &p[0], &p[1], &p[2]);
            } else if (data->unk12C != 0) {
                func_80048B60(data->mtx[data->mtxIndex ^ 1][0], from[0], from[1], from[2], &dx, &dy, &dz);
                func_80048B60(data->mtx2[data->mtxIndex][0], dx, dy, dz, &p[0], &p[1], &p[2]);
            } else {
                p[0] = from[0];
                p[1] = from[1];
                p[2] = from[2];
            }
            dx = to[0] - p[0];
            dy = to[1] - p[1];
            dz = to[2] - p[2];
            len = dx * dx + dy * dy + dz * dz;
            if (0.0f < len) {
                len = sqrtf(len);
                dir[0] = dx / len;
                dir[1] = dy / len;
                dir[2] = dz / len;
            }
        }
        if (0.0f < len) {
            edge = &D_80104800[i];
            if (func_80018024(p, dir, &edge->x0, &edge->dirX, radius, &in, &out) && 0.0f <= in && in <= len) {
                px = p[0] + dir[0] * in;
                py = p[1] + dir[1] * in;
                pz = p[2] + dir[2] * in;
                dx = px - edge->x0;
                dy = py - edge->y0;
                dz = pz - edge->z0;
                t = (dx * edge->dirX + dy * edge->dirY + dz * edge->dirZ) /
                    (edge->dirZ * edge->dirZ + (edge->dirX * edge->dirX + edge->dirY * edge->dirY));
                if (0.0f <= t && t <= edge->length) {
                    found = 1;
                    dx = edge->dirX * t + edge->x0;
                    dy = edge->dirY * t + edge->y0;
                    ny = py - dy;
                    dz = edge->dirZ * t + edge->z0;
                    nx = px - dx;
                    nz = pz - dz;
                }
            }
            if (!found && func_800183D4(p, dir, &edge->x0, radius, &in, &out) && 0.0f <= in && in <= len) {
                found = 1;
                px = dir[0] * in + p[0];
                py = dir[1] * in + p[1];
                pz = dir[2] * in + p[2];
                nx = px - edge->x0;
                ny = py - edge->y0;
                nz = pz - edge->z0;
            }
            if (!found && func_800183D4(p, dir, &edge->x1, radius, &in, &out) && 0.0f <= in && in <= len) {
                found = 1;
                px = dir[0] * in + p[0];
                py = dir[1] * in + p[1];
                pz = dir[2] * in + p[2];
                nx = px - edge->x1;
                ny = py - edge->y1;
                nz = pz - edge->z1;
            }
            if (found) {
                nz /= radius;
                nx /= radius;
                ny /= radius;
                d = -(px * nx + py * ny + pz * nz);
                distTo = to[2] * nz + (nx * to[0] + ny * to[1]) + d;
                if (flags & 0x81) {
                    if (flags & 1) {
                        to[0] = px;
                        to[1] = py;
                        to[2] = pz;
                    } else {
                        distTo = 0.1f - distTo;
                        to[0] += distTo * nx;
                        to[1] += distTo * ny;
                        to[2] += distTo * nz;
                    }
                    hit->pos[0] = nx;
                    hit->pos[1] = ny;
                    hit->pos[2] = nz;
                    if (ny >= 0.707f) {
                        hit->unk25 |= 0x10;
                    } else if (ny <= -0.866f) {
                        hit->unk25 |= 0x40;
                    } else {
                        hit->unk25 |= 0x20;
                    }
                } else if (ny >= 0.707f) {
                    to[1] = -(to[2] * nz + nx * to[0] + d) / ny + 0.1f;
                    hit->pos[0] = nx;
                    hit->pos[2] = nz;
                    hit->unk25 |= 0x10;
                    hit->pos[1] = ny;
                } else if (ny <= -0.866f) {
                    distTo = 0.1f - distTo;
                    to[0] += distTo * nx;
                    to[1] += distTo * ny;
                    to[2] += distTo * nz;
                    hit->unk25 |= 0x40;
                } else {
                    t = -distTo;
                    wx = to[0] + t * nx;
                    wy = to[1] + t * ny;
                    wz = to[2] + t * nz;
                    dx = to[0] - wx;
                    dy = to[1] - wy;
                    dz = to[2] - wz;
                    dx = func_80049C30((s16) func_80049C84(dy, sqrtf(dx * dx + dz * dz)));
                    if (dx != 0.0f) {
                        distTo = (t + 0.1f) / dx;
                        t = sqrtf(nx * nx + nz * nz);
                        px = nx / t;
                        pz = nz / t;
                        to[0] += distTo * px;
                        to[2] += distTo * pz;
                    } else {
                        to[0] = wx;
                        to[1] = wy;
                        to[2] = wz;
                    }
                    hit->unk25 |= 0x20;
                }
                hit->unk1C = in * in;
                hit->normal[0] = nx;
                hit->normal[1] = ny;
                hit->unk24 = 0;
                hit->normal[2] = nz;
                hit->unk20 = header->batches[edge->batch].flags;
                hit->unk26 = edge->unk2E;
                if (obj != hit->obj) {
                    hit->obj = obj;
                    hit->unk27++;
                }
                i = D_80104804;
            }
        }
    }
    return found;
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_8007FC0C);
#endif
void func_80048B60(f32 *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz);

/**
 * JFG: build the object edge list from the entries, as track_edges_build does for the level: an object entry
 * selects the object (its current model and transform), a triangle entry adds the model triangle's marked
 * edges, transformed to world space (zero-length edges are skipped), up to the level header's limit.
 */
void func_800805F4(void) {
    Obj7E *obj;
    UNUSED s32 pad[3];
    Obj7EModel *model;
    ModelHeader7E *header;
    ModelEdges7E *edges;
    UNUSED s32 pad2[3];
    LevelHeader *level;
    f32 *mtx;
    UNUSED s32 pad3[3];
    s32 i;
    s32 j;
    s32 k;
    s32 bit;
    s32 batch;
    s32 entry;
    s32 tri;
    Triangle7E *triangle;
    Vertex7E *verts;
    Vertex7E *va;
    Vertex7E *vb;
    ObjEdge *edge;
    f32 dx;
    f32 dy;
    f32 dz;

    level = level_header();
    D_80104804 = 0;
    for (i = 0; i < D_801047F0; i++) {
        entry = D_801047F4[i];
        if (entry > 0) {
            obj = EDGE_ENTRY_OBJ(entry);
            model = obj->modelInstances[obj->data->modelIndex];
            header = model->header;
            if (model->edges != NULL) {
                edges = model->edges;
            } else {
                edges = header->edges;
            }
            mtx = obj->data->mtx2[obj->data->mtxIndex][0];
        } else {
            batch = D_801047F8[i];
            tri = D_801047FC[i];
            triangle = &header->triangles[tri];
            verts = &model->vertices[header->batches[batch].verticesOffset];
            for (j = 0; j < 3; j++) {
                bit = 1 << j;
                if (edges->edgeFlags[tri] & bit) {
                    edge = &D_80104800[D_80104804];
                    k = j + 1;
                    if (k >= 3) {
                        k = 0;
                    }
                    va = &verts[triangle->vi[j]];
                    vb = &verts[triangle->vi[k]];
                    func_80048B60(mtx, va->x, va->y, va->z, &edge->x0, &edge->y0, &edge->z0);
                    func_80048B60(mtx, vb->x, vb->y, vb->z, &edge->x1, &edge->y1, &edge->z1);
                    dx = edge->x1 - edge->x0;
                    dy = edge->y1 - edge->y0;
                    dz = edge->z1 - edge->z0;
                    edge->length = sqrtf(dx * dx + dy * dy + dz * dz);
                    if (edge->length > 0.0f) {
                        edge->dirX = dx / edge->length;
                        edge->dirY = dy / edge->length;
                        edge->dirZ = dz / edge->length;
                        edge->obj = obj;
                        edge->batch = D_801047F8[i];
                        edge->unk2E = 0;
                        if (header->triangles[tri].flags & (bit << 2)) {
                            edge->unk2E = 1;
                        }
                        if (++D_80104804 >= level->unkF0) {
                            i = D_801047F0;
                            j = 3;
                        }
                    }
                }
            }
        }
    }
}

/* JFG: what func_800809F4 fills in (12D50.c's TrackLineHit, 0x2C bytes) */
typedef struct ObjLineHit7E {
    /* 0x00 */ Obj7E * N64P obj;
    /* 0x04 */ f32 pos[3];
    /* 0x10 */ f32 plane[4];
    /* 0x20 */ f32 dist;
    /* 0x24 */ u32 flags;
    /* 0x28 */ s32 surface;
} ObjLineHit7E;

/* JFG: the line-hit counts of an object of type 0x76 (its state) */
typedef struct ObjHitCounts7E {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ u16 unk4;
    /* 0x06 */ u16 unk6;
    /* 0x08 */ s32 unk8; // unk6 - unk4
} ObjHitCounts7E;

s32 line_clip_box(f32 *x0, f32 *y0, f32 *z0, f32 *x1, f32 *y1, f32 *z1, f32 *min, f32 *max, f32 *tEnterOut,
                  f32 *tLeaveOut);

#ifdef NON_MATCHING
/**
 * JFG: the object part of func_80018808's line test: the line from `from` to `to` against the entries' objects (flag
 * bit 0 set). Each object's box the line passes through (up to 16, sorted by where the line enters them; `from` is
 * first moved with the object if it moved, or by a module function for type 0x37) is searched in that order for the
 * nearest triangle (in the object's space) whose plane the line crosses from the front, inside the triangle's edge
 * planes, skipping batches with any of `flags`; the search stops after the first object with a hit. hit gets the
 * object, the point and plane back in world space (the plane scaled by the object's scale), the distance and the
 * batch flags (surface 0xFF). With self set, the object is marked touched and, for self types 0xA2/0x9E/0xA3/0xA8,
 * gets self's unk6 added to its unk130 (in a multiplayer game, a 0xA2 hitting a 0x78 first counts the hit in its
 * owner's 0x76 object). Returns 1 on a hit.
 * NON_MATCHING: a first body written from the ROM (782 of 793 words, 437 aligned rows differ since R138 carried t and x0 through the dead z0 and y0; the ROM's frame 0x378
 * since R138's five-word pad after the declared locals, a stand-in for the ROM's f22 save and its other extra words
 * below them; every declared slot sits at the ROM's offset from the frame top), checked equal to the ROM by
 * simulation. The ROM keeps the edge-plane
 * values a..d in registers in the edge loop, so t and 0.0f go to f20/f22 (here f12/f20), and the box pointer `next`
 * in t1 spilled around the calls (here s4), which shifts the s-registers of the first loop.
 */
s32 func_800809F4(Obj7E *self, f32 *from, f32 *to, ObjLineHit7E *hit, s32 flags) {
    Obj7E *objs[16];
    Obj7E *obj;
    Obj7EData *data;
    Obj7EModel *model;
    ModelHeader7E *header;
    ModelEdges7E *edges;
    Plane7E *planes;
    Plane7E *plane;
    f32 *mtx;
    Plane7E *bestPlane;
    Vec3f *next;
    EdgeRecord7E *record;
    Vec3f froms[16];
    Vec3f *fromPtrs[16];
    f32 tEnters[16];
    f32 best[3];
    f32 p[3];
    f32 dx;
    f32 dy;
    f32 dz;
    s32 minX;
    s32 maxX;
    s32 minY;
    s32 maxY;
    s32 minZ;
    s32 maxZ;
    s32 ix1;
    s32 iy1;
    f32 x0;
    f32 y0;
    f32 z0;
    f32 x1;
    f32 y1;
    f32 z1;
    f32 tEnter;
    f32 tLeave;
    f32 px;
    f32 py;
    f32 pz;
    f32 qx;
    f32 qy;
    f32 qz;
    s32 iz1;
    f32 distTo;
    f32 distFrom;
    f32 t;
    f32 dist;
    f32 side;
    s32 edge;
    s32 flip;
    s32 inside;
    s32 i;
    s32 j;
    s32 k;
    s32 count;
    s32 tri;
    s32 end;
    s32 result;
    u32 bits;
    u32 mask;
    Vec3f *fromP;
    s32 b;
    ObjHitCounts7E *counts;
    u32 masks[16];
    Obj7E *owner;
    s32 diff;
    u32 bestFlags;
    UNUSED s32 pad[5]; // stands in for what the ROM has below the declared locals (its f22 save and more) (R138)

    count = 0;
    next = froms;
    for (i = 0; i < D_801047E0; i++) {
        obj = D_801047E4[i];
        if (obj->flags->flags & 1) {
            data = obj->data;
            if (obj->type == 0x37) {
                p[0] = from[0];
                p[1] = from[1];
                p[2] = from[2];
                func_80054530(obj, &p[0], &p[1], &p[2]);
            } else if (data->unk12C != 0) {
                func_80048B60(data->mtx[data->mtxIndex ^ 1][0], from[0], from[1], from[2], &dx, &dy, &dz);
                func_80048B60(data->mtx2[data->mtxIndex][0], dx, dy, dz, &p[0], &p[1], &p[2]);
            } else {
                p[0] = from[0];
                p[1] = from[1];
                p[2] = from[2];
            }
            x0 = p[0];
            y0 = p[1];
            z0 = p[2];
            x1 = to[0];
            y1 = to[1];
            z1 = to[2];
            if (line_clip_box(&x0, &y0, &z0, &x1, &y1, &z1, data->bboxMin, data->bboxMax, &tEnter, &tLeave)) {
                model = obj->modelInstances[data->modelIndex];
                mtx = data->mtx[data->mtxIndex][0];
                func_80048B60(mtx, x0, y0, z0, &px, &py, &pz);
                func_80048B60(mtx, x1, y1, z1, &qx, &qy, &qz);
                minX = px;
                minY = py;
                if (hit) {} // no code; changes register allocation (hit is the argument, always set)
                minZ = pz;
                ix1 = qx;
                iy1 = qy;
                iz1 = qz;
                maxX = ix1;
                if (ix1 < minX) {
                    maxX = minX;
                    minX = ix1;
                }
                maxY = iy1;
                if (iy1 < minY) {
                    maxY = minY;
                    minY = iy1;
                }
                maxZ = iz1;
                if (iz1 < minZ) {
                    maxZ = minZ;
                    minZ = iz1;
                }
                masks[count] = box_range_cell_mask(model->bboxMin, minX, minY, minZ, maxX, maxY, maxZ);
                tEnters[count] = tEnter;
                objs[count] = obj;
                fromPtrs[count] = next;
                next->x = p[0];
                next->y = p[1];
                next->z = p[2];
                next++;
                for (j = count; j > 0 && tEnters[j] < tEnters[j - 1]; j--) {
                    obj = objs[j];
                    mask = masks[j];
                    fromP = fromPtrs[j];
                    tEnter = tEnters[j];
                    tEnters[j] = tEnters[j - 1];
                    tEnters[j - 1] = tEnter;
                    objs[j] = objs[j - 1];
                    objs[j - 1] = obj;
                    masks[j] = masks[j - 1];
                    masks[j - 1] = mask;
                    fromPtrs[j] = fromPtrs[j - 1];
                    fromPtrs[j - 1] = fromP;
                }
                count++;
                if (count >= 16) {
                    i = D_801047E0;
                }
            }
        }
    }
    result = 0;
    if (count == 0) {
        return 0;
    }
    for (i = 0; i < count && !result; i++) {
        obj = objs[i];
        data = obj->data;
        mask = masks[i];
        fromP = fromPtrs[i];
        model = obj->modelInstances[data->modelIndex];
        header = model->header;
        if (model->edges != NULL) {
            edges = model->edges;
        } else {
            edges = header->edges;
        }
        planes = edges->planes;
        mtx = data->mtx[data->mtxIndex][0];
        func_80048B60(mtx, fromP->x, fromP->y, fromP->z, &px, &py, &pz);
        func_80048B60(mtx, to[0], to[1], to[2], &qx, &qy, &qz);
        dx = qx - px;
        dy = qy - py;
        dz = qz - pz;
        tLeave = 1.0f;
        for (b = 0; b < header->numBatches; b++) {
            tri = header->batches[b].facesOffset;
            end = header->batches[b + 1].facesOffset;
            if (header->batches[b].flags & flags) {
                tri = end;
            }
            for (; tri < end; tri++) {
                bits = edges->cellMasks[tri] & mask;
                record = &edges->records[tri];
                inside = FALSE;
                if (obj->type == 0x37 && (bits & 0xFF) && (bits & 0xFF00)) {
                    inside = TRUE;
                } else if ((bits & 0xFF) && (bits & 0xFF00) && (bits & 0xFF0000)) {
                    inside = TRUE;
                }
                if (inside) {
                    plane = &planes[record->plane];
                    distTo = plane->a * qx + plane->b * qy + plane->c * qz + plane->d;
                    if (distTo < 0.0f) {
                        distFrom = plane->a * px + plane->b * py + plane->c * pz + plane->d;
                        if (0.0f <= distFrom) {
                            t = (z0 = distFrom / (distFrom - distTo)); // (through z0, set again three lines on: R138)
                            inside = TRUE;
                            x0 = (y0 = dx * t + px); // (through y0, set again on the next line: R138)
                            y0 = dy * t + py;
                            z0 = dz * t + pz;
                            for (k = 0; k < 3 && inside; k++) {
                                edge = record->edgePlanes[k];
                                flip = edge & 0x8000;
                                edge ^= flip;
                                plane = &planes[edge];
                                dist = plane->a * x0 + plane->b * y0 + plane->c * z0 + plane->d;
                                side = dist;
                                if (flip) {
                                    side = -dist;
                                }
                                if (0.0f < side) {
                                    inside = FALSE;
                                }
                            }
                            if (inside && t < tLeave) {
                                tLeave = t;
                                best[0] = x0;
                                best[1] = y0;
                                best[2] = z0;
                                bestFlags = header->batches[b].flags;
                                bestPlane = &planes[record->plane];
                                result = 1;
                            }
                        }
                    }
                }
            }
        }
    }
    if (result) {
        hit->obj = obj;
        if (hit) {} // no code; changes register allocation (hit is the argument, always set)
        func_80048B60(data->mtx2[data->mtxIndex][0], best[0], best[1], best[2], &hit->pos[0], &hit->pos[1],
                      &hit->pos[2]);
        func_8004A2FC(data->mtx[data->mtxIndex][0], &bestPlane->a, hit->plane);
        hit->plane[0] *= obj->scale;
        hit->plane[1] *= obj->scale;
        hit->plane[2] *= obj->scale;
        hit->plane[3] *= obj->scale;
        dx = hit->pos[0] - from[0];
        dy = hit->pos[1] - from[1];
        dz = hit->pos[2] - from[2];
        hit->dist = sqrtf(dx * dx + dy * dy + dz * dz);
        hit->flags = bestFlags;
        hit->surface = 0xFF;
        if (self != NULL) {
            data->unk12A = 1;
            if (self->type == 0xA2 || self->type == 0x9E || self->type == 0xA3 || self->type == 0xA8) {
                if (D_800A4FC4 && self->type == 0xA2 && obj->type == 0x78) {
                    owner = self->state->unk70;
                    if (owner != NULL && owner->type == 0x76) {
                        diff = obj->flags->unk6 - data->unk130;
                        counts = (ObjHitCounts7E *) owner->state;
                        if (diff > 0 && diff <= self->flags->unk6) {
                            if (obj->unk4A == 0x245) {
                                counts->unk4++;
                            } else {
                                counts->unk6++;
                            }
                            counts->unk8 = counts->unk6 - counts->unk4;
                        }
                    }
                }
                data->unk130 += self->flags->unk6;
            }
        }
    }
    return result;
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_800809F4);
#endif

/* JFG: an object edge crossed by a line (func_80081658) */
typedef struct EdgeHit7E {
    /* 0x00 */ f32 x0, y0, z0; // the edge's ends, in the object's space
    /* 0x0C */ f32 x1, y1, z1;
    /* 0x18 */ f32 along;      // where the line crosses it, 0..1 from the first end
    /* 0x1C */ Plane7E * N64P plane; // the plane of the edge's triangle
} EdgeHit7E;

/**
 * JFG: the object twin of func_80019888: the first object edge (among the entries' triangle edges marked in
 * edgeFlags >> 3) that the line from..to, taken into the object's space by its inverse transform, passes through,
 * taking each edge as a wall 10 units high: its ends, the crossing point along it and its triangle's plane go to
 * out, the object to outObj. Returns 1 or -1 for the side the line crosses from, 0 if none. As in the ROM, the
 * object values are only set by an earlier object entry.
 */
s32 func_80081658(f32 *from, f32 *to, EdgeHit7E *out, Obj7E **outObj) {
    s32 result;
    s32 j;
    s32 k;
    s32 side;
    ModelHeader7E *header;
    Obj7EModel *model;
    ModelEdges7E *edges;
    Obj7E *obj;
    f32 *mtx;
    s32 tri;
    f32 p[3];
    f32 q[3];
    f32 dir[3];
    f32 n[3];
    f32 v[3];
    f32 a[3];
    f32 b[3];
    f32 e[3];
    UNUSED s32 pad0;
    Triangle7E *triangle;
    Vertex7E *verts;
    u8 flags;
    s32 i;
    Vertex7E *va;
    Vertex7E *vb;
    f32 d;
    f32 t;
    s32 addr;
    UNUSED s32 pad1;

    result = 0;
    for (i = 0; i < D_801047F0 && !result; i++) {
        addr = D_801047F4[i];
        if (addr > 0) {
            obj = (Obj7E *) (addr | 0x80000000);
            model = obj->modelInstances[obj->data->modelIndex];
            header = model->header;
            if (model->edges != NULL) {
                edges = model->edges;
            } else {
                edges = header->edges;
            }
            mtx = obj->data->mtx[obj->data->mtxIndex][0];
            func_80048B60(mtx, from[0], from[1], from[2], &p[0], &p[1], &p[2]);
            func_80048B60(mtx, to[0], to[1], to[2], &q[0], &q[1], &q[2]);
            dir[0] = q[0] - p[0];
            dir[1] = q[1] - p[1];
            dir[2] = q[2] - p[2];
        } else {
            k = D_801047F8[i];
            tri = D_801047FC[i];
            triangle = &header->triangles[tri];
            verts = &model->vertices[header->batches[k].verticesOffset];
            flags = edges->edgeFlags[tri];
            flags = (u32) flags >> 3;
            if (flags & 7) {
                for (j = 0; j < 3; j++) {
                    if (flags & (1 << j)) {
                        k = j + 1;
                        if (k >= 3) {
                            k = 0;
                        }
                        va = &verts[triangle->vi[j]];
                        vb = &verts[triangle->vi[k]];
                        a[0] = va->x;
                        a[1] = va->y;
                        a[2] = va->z;
                        b[0] = vb->x;
                        b[1] = vb->y;
                        b[2] = vb->z;
                        e[0] = b[0] - a[0];
                        e[1] = b[1] - a[1];
                        e[2] = b[2] - a[2];
                        v[0] = 0.0f;
                        v[1] = 10.0f;
                        v[2] = 0.0f;
                        n[0] = v[1] * e[2] - v[2] * e[1];
                        n[1] = v[2] * e[0] - v[0] * e[2];
                        n[2] = v[0] * e[1] - v[1] * e[0];
                        d = dir[0] * n[0] + dir[1] * n[1] + dir[2] * n[2];
                        if (d != 0.0f) {
                            if (d < 0.0f) {
                                side = -1;
                            } else {
                                side = 1;
                            }
                            v[0] = (a[0] - p[0]) * n[0];
                            v[1] = (a[1] - p[1]) * n[1];
                            v[2] = (a[2] - p[2]) * n[2];
                            t = (v[0] + v[1] + v[2]) / d;
                            if (t >= 0.0f && t <= 1.0f) {
                                v[0] = p[0] + dir[0] * t;
                                v[1] = p[1] + dir[1] * t;
                                v[2] = p[2] + dir[2] * t;
                                d = e[0] * e[0] + e[1] * e[1] + e[2] * e[2];
                                v[0] = (v[0] - a[0]) * e[0];
                                v[1] = (v[1] - a[1]) * e[1];
                                v[2] = (v[2] - a[2]) * e[2];
                                t = (v[0] + v[1] + v[2]) / d;
                                if (t >= 0.0f && (v[0] + v[1] + v[2]) / d <= 1.0f) {
                                    result = side;
                                    out->x0 = a[0];
                                    out->y0 = a[1];
                                    out->z0 = a[2];
                                    out->x1 = b[0];
                                    out->y1 = b[1];
                                    out->z1 = b[2];
                                    // the mask changes nothing on a u16, but the ROM's register order needs it
                                    out->plane = edges->planes + (edges->records[tri].plane & 0xFFFF);
                                    out->along = t;
                                    *outObj = obj;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return result;
}

/* JFG: find the object edge (flag bits 3-5 of its triangle) that continues the line: one ending at
   the line's start (line[6] < 0.5) or starting at its end; copies its ends to out and returns 1. */
s32 func_80081CB8(f32 *line, f32 *out) {
    s32 found;
    s32 i;
    s32 j;
    s32 k;
    ModelHeader7E *header;
    Obj7EModel *model;
    ModelEdges7E *edges;
    Obj7E *obj;
    UNUSED s32 pad0;
    s32 start[3];
    s32 end[3];
    Triangle7E *triangle;
    Vertex7E *verts;
    Vertex7E *va;
    Vertex7E *vb;
    u8 flags;
    Obj7EData *data;
    s32 sx;
    s32 sy;
    s32 sz;
    s32 ex;
    s32 ey;
    s32 ez;

    start[0] = line[0];
    start[1] = line[1];
    start[2] = line[2];
    end[0] = line[3];
    end[1] = line[4];
    end[2] = line[5];
    found = 0;
    for (i = 0; i < D_801047F0 && !found; i++) {
        if (D_801047F4[i] > 0) {
            obj = EDGE_ENTRY_OBJ(D_801047F4[i]);
            data = obj->data;
            model = obj->modelInstances[data->modelIndex];
            header = model->header;
            if (model->edges != NULL) {
                edges = model->edges;
            } else {
                edges = header->edges;
            }
        } else {
            j = D_801047F8[i];
            k = D_801047FC[i];
            triangle = &header->triangles[k];
            verts = &model->vertices[header->batches[j].verticesOffset];
            flags = edges->edgeFlags[k];
            flags = (u32) flags >> 3;
            if (flags & 7) {
                for (j = 0; j < 3; j++) {
                    if (flags & (1 << j)) {
                        k = j + 1;
                        if (k >= 3) {
                            k = 0;
                        }
                        va = &verts[triangle->vi[j]];
                        sx = start[0];
                        sy = start[1];
                        sz = start[2];
                        ex = end[0];
                        ey = end[1];
                        ez = end[2];
                        vb = &verts[triangle->vi[k]];
                        if (line[6] < 0.5f) {
                            if (sx == vb->x && sy == vb->y && sz == vb->z) {
                                found = 1;
                                out[0] = va->x;
                                out[1] = va->y;
                                out[2] = va->z;
                                out[3] = vb->x;
                                out[4] = vb->y;
                                out[5] = vb->z;
                            }
                        } else if (ex == va->x && ey == va->y && ez == va->z) {
                            found = 1;
                            out[0] = va->x;
                            out[1] = va->y;
                            out[2] = va->z;
                            out[3] = vb->x;
                            out[4] = vb->y;
                            out[5] = vb->z;
                        }
                    }
                }
            }
        }
    }
    return found;
}

/* JFG: every moving type-0x5B object (other than self) that is moving down and whose box overlaps
 * the box spanned by a and b gets state->unk0 = -32000 and flag bit 0 cleared. */
void falling_objects_hit_box(f32 *a, f32 *b, Obj7E *self) {
    s32 i;
    s32 j;
    Obj7E *obj;
    Obj7EData *data;
    Obj7EState *state;
    s32 hit;
    f32 dy;

    for (i = 0; i < D_801047E0; i++) {
        obj = D_801047E4[i];
        data = obj->data;
        if (obj->type == 0x5B && obj != self && data->unk12C && (obj->flags->flags & 1)) {
            dy = obj->y - data->prevY;
            if (dy < 0.0f) {
                j = 0;
                hit = TRUE;
                do {
                    if (a[j] < data->bboxMin[j] && b[j] < data->bboxMin[j]) {
                        hit = FALSE;
                    } else if (data->bboxMax[j] < a[j] && data->bboxMax[j] < b[j]) {
                        hit = FALSE;
                    }
                    j++;
                } while (j < 3 && hit);
                if (hit) {
                    state = obj->state;
                    state->unk1C = 1;
                    state->unk0 = -32000;
                    obj->flags->flags &= ~1;
                }
            }
        }
    }
}

#ifdef NON_MATCHING
/**
 * JFG: the highest point of a moving object's underside that a sphere touches from below (a ceiling over the
 * sphere at pos with the given radius): every moving object other than ignore (type 0x37, or with unk12C set)
 * whose box overlaps the sphere's box, each of its down-facing triangles (plane normal y < -0.707, in batches
 * without flags 0x880) in the box cells the sphere covers: where the sphere's centre projects inside the
 * triangle within the radius, the projected point, else the nearest point of each edge within the radius, taken
 * back to world space; the lowest such y goes to *outY (which starts at pos[1] + radius) and that object is
 * returned (NULL if none). The search stops at the first object that gave a point. An edge whose nearest point
 * lies past its far end is tested at its first end (as the ROM does).
 * NON_MATCHING: a first body written from the ROM (IDO -O2), verified against it by simulation: 679 of 682 words,
 * the ROM's frame 0x1F8 (the ROM keeps scale, r * r and, around the edge-plane loop, the projected y in memory, and
 * holds 0.0 in f20 there; the saved FPRs then take other values). The edge-plane test is a for loop (found then
 * lives in memory and &qx/&qy in saved registers, as in the ROM); the edge parameter is computed once into t and the
 * second bound written out again, so IDO computes both divisions as the ROM does.
 */
Obj7E *func_800822D8(f32 *pos, f32 radius, Obj7E *ignore, f32 *outY) {
    ModelBatch7E *batch;
    u32 cell;
    f32 d0;
    f32 c1;
    f32 d2;
    Obj7E *result;
    s32 in;
    Obj7EModel *model;
    ModelHeader7E *header;
    ModelEdges7E *edges;
    f32 m2;
    f32 *mtx;
    Plane7E *planes;
    f32 min[3];
    f32 max[3];
    f32 n[4];
    f32 a[3];
    f32 b[3];
    f32 e[3];
    f32 x;
    f32 y;
    f32 z;
    f32 qx;
    f32 qy;
    f32 qz;
    f32 px;
    f32 py;
    f32 pz;
    Obj7E *obj;
    Obj7EData *data;
    s32 j;
    s32 hit;
    s32 k;
    s32 k1;
    EdgeRecord7E *rec;
    Triangle7E *tri;
    Vertex7E *verts;
    Vertex7E *va;
    Vertex7E *vb;
    f32 r;
    Plane7E *pl;
    f32 scale;
    f32 nx;
    f32 ny;
    f32 nz;
    f32 nd;
    s32 i;
    u32 ep;
    u32 flip;
    s32 bi;
    s32 f;
    f32 d;
    f32 dist;
    s32 end;
    s32 found;
    f32 t;
    f32 len2;
    u32 mask;

    min[0] = pos[0] - radius;
    min[1] = pos[1] - radius;
    min[2] = pos[2] - radius;
    max[0] = pos[0] + radius;
    max[1] = pos[1] + radius;
    max[2] = pos[2] + radius;
    found = FALSE;
    result = NULL;
    *outY = pos[1] + radius;
    for (i = 0; i < D_801047E0 && !found; i++) {
        obj = D_801047E4[i];
        data = obj->data;
        if (obj != ignore && (obj->flags->flags & 1) && (obj->type == 0x37 || data->unk12C)) {
            j = 0;
            in = TRUE;
            do {
                if (min[j] < data->bboxMin[j] && max[j] < data->bboxMin[j]) {
                    in = FALSE;
                } else if (data->bboxMax[j] < min[j] && data->bboxMax[j] < max[j]) {
                    in = FALSE;
                }
                j++;
            } while (j < 3 && in);
            if (in) {
                model = obj->modelInstances[data->modelIndex];
                header = model->header;
                if (model->edges != NULL) {
                    edges = model->edges;
                } else {
                    edges = header->edges;
                }
                planes = edges->planes;
                scale = obj->scale;
                mtx = data->mtx[data->mtxIndex][0];
                func_80048B60(mtx, pos[0], pos[1], pos[2], &px, &py, &pz);
                r = obj->scale * radius;
                d0 = r * r;
                mask = box_range_cell_mask(model->bboxMin, (s16) px - (s16) r, (s16) py - (s16) r, (s16) pz - (s16) r,
                                           (s16) px + (s16) r, (s16) py + (s16) r, (s16) pz + (s16) r);
                for (bi = 0; bi < header->numBatches; bi++) {
                    f = header->batches[bi].facesOffset;
                    end = header->batches[bi + 1].facesOffset;
                    if (header->batches[bi].flags & 0x880) {
                        f = end;
                    }
                    for (; f < end; f++) {
                        cell = edges->cellMasks[f] & mask;
                        rec = &edges->records[f];
                        hit = FALSE;
                        if (obj->type == 0x37 && (cell & 0xFF) && (cell & 0xFF00)) {
                            hit = TRUE;
                        } else if ((cell & 0xFF) && (cell & 0xFF00) && (cell & 0xFF0000)) {
                            hit = TRUE;
                        }
                        if (hit) {
                            func_8004A2FC(mtx, (f32 *) &planes[rec->plane], n);
                            nx = n[0] * scale;
                            ny = n[1] * scale;
                            nz = n[2] * scale;
                            nd = n[3] * scale;
                            if (ny < -0.707f) {
                                x = pos[0];
                                y = pos[1];
                                z = pos[2];
                                dist = nx * x + ny * y + nz * z + nd;
                                if (-radius < dist && dist < radius) {
                                    x -= dist * nx;
                                    y -= dist * ny;
                                    z -= dist * nz;
                                    func_80048B60(mtx, x, y, z, &qx, &qy, &qz);
                                    hit = TRUE;
                                    for (k = 0; k < 3 && hit; k++) {
                                        ep = rec->edgePlanes[k];
                                        flip = ep & 0x8000;
                                        pl = &planes[ep ^ flip];
                                        nx = pl->a;
                                        ny = pl->b;
                                        nz = pl->c;
                                        nd = pl->d;
                                        d = nx * qx + ny * qy + nz * qz + nd;
                                        if (flip) {
                                            d = -d;
                                        }
                                        if (0.0f < d) {
                                            hit = FALSE;
                                        }
                                    }
                                    if (hit && y < *outY) {
                                        *outY = y;
                                        result = obj;
                                        found = TRUE;
                                    }
                                }
                                verts = &model->vertices[header->batches[bi].verticesOffset];
                                tri = &header->triangles[f];
                                for (k = 0; k < 3; k++) {
                                    k1 = k + 1;
                                    if (k1 >= 3) {
                                        k1 = 0;
                                    }
                                    va = &verts[tri->vi[k]];
                                    vb = &verts[tri->vi[k1]];
                                    a[0] = va->x;
                                    a[1] = va->y;
                                    a[2] = va->z;
                                    b[0] = vb->x;
                                    b[1] = vb->y;
                                    b[2] = vb->z;
                                    e[0] = b[0] - a[0];
                                    e[1] = b[1] - a[1];
                                    e[2] = b[2] - a[2];
                                    len2 = e[0] * e[0] + e[1] * e[1] + e[2] * e[2];
                                    dist = (px - a[0]) * e[0];
                                    t = (dist + (y = (py - a[1]) * e[1]) + (pz - a[2]) * e[2]) / len2;
                                    if (t >= 0.0f && (dist + (py - a[1]) * e[1] + (pz - a[2]) * e[2]) / len2 <= 1.0f) {
                                        x = e[0] * t + a[0];
                                        c1 = e[1] * t + a[1];
                                        z = e[2] * t + a[2];
                                        qx = px - x;
                                        qy = py - c1;
                                        qz = pz - z;
                                        if (qx * qx + qy * qy + qz * qz < d0) {
                                            func_80048B60(data->mtx2[data->mtxIndex][0], x, c1, z, &qx, &qy, &qz);
                                            if (qy < *outY) {
                                                *outY = qy;
                                                result = obj;
                                                found = TRUE;
                                            }
                                        }
                                    } else {
                                        qx = px - a[0];
                                        qy = py - a[1];
                                        qz = pz - a[2];
                                        if (qx * qx + qy * qy + qz * qz < d0) {
                                            func_80048B60(data->mtx2[data->mtxIndex][0], a[0], a[1], a[2], &qx, &qy,
                                                          &qz);
                                            if (qy < *outY) {
                                                *outY = qy;
                                                result = obj;
                                                found = TRUE;
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return result;
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_800822D8);
#endif

/* JFG: an object height under a point: the plane's height there, its scaled a/b/c and the object */
typedef struct ObjHeight {
    /* 0x00 */ f32 y;
    /* 0x04 */ f32 a;
    /* 0x08 */ f32 b;
    /* 0x0C */ f32 c;
    /* 0x10 */ Obj7E * N64P obj;
} ObjHeight;

typedef struct ModelPlanes7E {
    /* 0x00 */ u8 * N64P faces; // JFG: 14 bytes per triangle, the plane index first
    /* 0x04 */ u8 pad4[0xC - 0x4];
    /* 0x0C */ f32 (* N64P normals)[4];
} ModelPlanes7E;

typedef struct ModelHeader2D8 {
    /* 0x00 */ u8 pad0[0x16];
    /* 0x16 */ s16 numberOfBatches;
    /* 0x18 */ u8 pad18[0x20 - 0x18];
    /* 0x20 */ Triangle7E * N64P triangles;
    /* 0x24 */ struct ModelBatch2D8 * N64P batches;
    /* 0x28 */ u8 pad28[0x60 - 0x28];
    /* 0x60 */ ModelPlanes7E * N64P planes;
} ModelHeader2D8;

typedef struct ModelBatch2D8 {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 verticesOffset;
    /* 0x08 */ s16 facesOffset;
    /* 0x0A */ u8 padA[2];
    /* 0x0C */ u32 flags;
} ModelBatch2D8;

typedef struct ObjModel2D8 {
    /* 0x00 */ ModelHeader2D8 * N64P header;
    /* 0x04 */ Vertex7E * N64P vertices;
    /* 0x08 */ u8 pad8[0xC - 0x8];
    /* 0x0C */ ModelPlanes7E * N64P planes; // JFG: this instance's own planes (else the header's)
} ObjModel2D8;

extern ObjHeight D_80104C68[20];
extern ObjHeight * N64P D_80104DF8[20];
void func_8004A2FC(f32 *mtx, f32 *in, f32 *out);

#ifdef NON_MATCHING
/**
 * JFG: every object height under (x, z), as func_8001B078 (12D50) finds the level's: the moving objects whose box
 * holds the point (up to 16), then each up-facing triangle of their current model (batches with any of flags, or
 * 0x880, are skipped) whose transformed corners hold the point in x/z, up to 20; sorted from the highest down,
 * *heights gets the sorted list and the count is returned. inside doubles as the sort's done flag.
 * NON_MATCHING: a first body written from the ROM: the ROM's frame (0x198) and length (536 words; the plane's
 * a/b/c are read before the up-facing test, as the ROM loads them). The ROM keeps the model header in s6 and the
 * total in s7 and scales the vertex indices by shifts; IDO here keeps 10 in a saved register and multiplies,
 * which moves the saved registers round (written out as shifts, the indices give the ROM's s2-s6).
 * R137: two empty ifs on heights; 207 aligned rows differ (register allocation; R138: vOff's value carried through
 * the dead end, from 257).
 */
s32 func_80082D80(f32 x, f32 z, s32 flags, ObjHeight ***heights) {
    Obj7E *list[16];
    Obj7E *obj;
    s32 i;
    Obj7EData *data;
    ObjModel2D8 *model;
    ModelPlanes7E *planes;
    ModelHeader2D8 *header;
    s32 inside;
    s32 total;
    f32 (*normals)[4];
    f32 *pointMtx;
    f32 *mtx;
    ModelBatch2D8 *batch;
    s32 vOff;
    s32 end;
    f32 plane[4];
    f32 scale;
    f32 nx;
    f32 ny;
    f32 nz;
    f32 d;
    f32 x0;
    f32 y0;
    f32 z0;
    f32 x1;
    f32 y1;
    f32 z1;
    f32 x2;
    f32 y2;
    f32 z2;
    Vertex7E *verts;
    Triangle7E *tri;
    Vertex7E *v0;
    s32 m;
    s32 count;
    Vertex7E *v1;
    Vertex7E *v2;
    s32 test1;
    s32 test2;
    ObjHeight **waves;
    s32 b;
    s32 f;
    ObjHeight *wave;

    *heights = NULL;
    count = 0;
    for (i = 0; i < D_801047E0; i++) {
        obj = D_801047E4[i];
        if (obj->flags->flags & 1) {
            data = obj->data;
            inside = FALSE;
            if (data->bboxMin[0] <= x && x <= data->bboxMax[0] && data->bboxMin[2] <= z && z <= data->bboxMax[2]) {
                inside = TRUE;
            }
            if (inside) {
                list[count++] = obj;
            }
            if (count >= 16) {
                i = D_801047E0;
            }
        }
    }
    if (count == 0) {
        return 0;
    }
    flags |= 0x880;
    total = 0;
    for (m = 0; m < count; m++) {
        obj = list[m];
        data = obj->data;
        model = (ObjModel2D8 *) obj->modelInstances[data->modelIndex];
        header = model->header;
        if (model->planes != NULL) {
            planes = model->planes;
        } else {
            planes = header->planes;
        }
        normals = planes->normals;
        mtx = data->mtx[data->mtxIndex][0];
        if (heights) {} // no code; changes register allocation (heights is the argument, never reassigned)
        pointMtx = data->mtx2[data->mtxIndex][0];
        scale = obj->scale;
        for (b = 0; b < header->numberOfBatches; b++) {
            batch = &header->batches[b];
            f = batch->facesOffset;
            vOff = (end = batch->verticesOffset); // (through end, set again on the next line: R138)
            end = batch[1].facesOffset;
            if (heights) {} // no code; changes register allocation (heights is the argument, never reassigned)
            if (batch->flags & flags) {
                f = end;
            }
            for (; f < end; f++) {
                func_8004A2FC(mtx, normals[*(u16 *) (planes->faces + f * 14)], plane);
                inside = FALSE;
                nx = plane[0];
                ny = plane[1];
                nz = plane[2];
                if (0.0f < ny) {
                    verts = &model->vertices[vOff];
                    tri = &header->triangles[f];
                    v0 = verts + tri->vi[0];
                    v1 = verts + tri->vi[1];
                    v2 = verts + tri->vi[2];
                    nx *= scale;
                    ny *= scale;
                    nz *= scale;
                    d = plane[3] * scale;
                    func_80048B60(pointMtx, v0->x, v0->y, v0->z, &x0, &y0, &z0);
                    func_80048B60(pointMtx, v1->x, v1->y, v1->z, &x1, &y1, &z1);
                    func_80048B60(pointMtx, v2->x, v2->y, v2->z, &x2, &y2, &z2);
                    test1 = (x2 - x1) * (z - z1) <= (z2 - z1) * (x - x1);
                    test2 = (x1 - x0) * (z - z0) <= (z1 - z0) * (x - x0);
                    if (test2 == test1) {
                        test2 = (x0 - x2) * (z - z2) <= (z0 - z2) * (x - x2);
                        if (test1 == test2) {
                            inside = TRUE;
                        }
                    }
                    if (inside) {
                        D_80104C68[total].a = nx;
                        D_80104C68[total].b = ny;
                        D_80104C68[total].c = nz;
                        D_80104C68[total].obj = obj;
                        D_80104C68[total].y = -((nx * x + nz * z + d) / ny);
                        total++;
                    }
                    if (total >= 20) {
                        f = end;
                        b = header->numberOfBatches;
                        m = count;
                    }
                }
            }
        }
    }
    waves = D_80104DF8;
    wave = D_80104C68;
    // clang-format off
    for (m = 0; m < total; m++) { waves[m] = &wave[m]; }
    // clang-format on
    do {
        m = 0;
        inside = TRUE;
        for (; m < total - 1; m++) {
            if (waves[m]->y < waves[m + 1]->y) {
                wave = waves[m];
                waves[m] = waves[m + 1];
                waves[m + 1] = wave;
                inside = FALSE;
            }
        }
    } while (!inside);
    *heights = D_80104DF8;
    return total;
}
#else
INCLUDE_ASM("asm/nonmatchings/7A7D0", func_80082D80);
#endif

/* JFG: the C form of func_8001D464 for three axes: clamp the range to the box, split each axis of the box into
 * 8 cells and return a 24-bit mask of the cells the range overlaps (x in bits 0-7, z in 8-15, y in 16-23). */
s32 box_range_cell_mask(s16 *box, s32 minX, s32 minY, s32 minZ, s32 maxX, s32 maxY, s32 maxZ) {
    s32 mask;
    s32 bit;
    u32 i;
    s16 step;
    s16 cellEnd;
    s16 cellStart;

    if (box == NULL) {
        return 0;
    }
    if (maxX < box[0]) {
        maxX = box[0];
    }
    if (minX < box[0]) {
        minX = box[0];
    }
    if (maxY < box[1]) {
        maxY = box[1];
    }
    if (minY < box[1]) {
        minY = box[1];
    }
    if (maxZ < box[2]) {
        maxZ = box[2];
    }
    if (minZ < box[2]) {
        minZ = box[2];
    }
    if (box[3] < maxX) {
        maxX = box[3];
    }
    if (box[3] < minX) {
        minX = box[3];
    }
    if (box[4] < maxY) {
        maxY = box[4];
    }
    if (box[4] < minY) {
        minY = box[4];
    }
    if (box[5] < maxZ) {
        maxZ = box[5];
    }
    if (box[5] < minZ) {
        minZ = box[5];
    }
    mask = 0;
    bit = 1;
    step = ((box[3] - box[0]) >> 3) + 1;
    cellEnd = box[0];
    cellEnd = step + cellEnd;
    cellStart = box[0];
    for (i = 0; i < 8; i++) {
        if (cellEnd >= minX && maxX >= cellStart) {
            mask |= bit;
        }
        cellEnd += step;
        cellStart += step;
        bit <<= 1;
    }
    step = ((box[5] - box[2]) >> 3) + 1;
    cellEnd = box[2];
    cellEnd = step + cellEnd;
    cellStart = box[2];
    for (i = 0; i < 8; i++) {
        if (cellEnd >= minZ && maxZ >= cellStart) {
            mask |= bit;
        }
        cellEnd += step;
        cellStart += step;
        bit <<= 1;
    }
    step = ((box[4] - box[1]) >> 3) + 1;
    cellEnd = box[1];
    cellEnd = step + cellEnd;
    cellStart = box[1];
    for (i = 0; i < 8; i++) {
        if (cellEnd >= minY && maxY >= cellStart) {
            mask |= bit;
        }
        cellEnd += step;
        cellStart += step;
        bit <<= 1;
    }
    return mask;
}

typedef struct MassInfo {
    /* 0x00 */ u8 pad0[0x34];
    /* 0x34 */ f32 mass;
} MassInfo;

typedef struct MassObject {
    /* 0x00 */ u8 pad0[0x1C];
    /* 0x1C */ Vec3f velocity;
    /* 0x28 */ u8 pad28[0x4C - 0x28];
    /* 0x4C */ MassInfo * N64P info;
} MassObject;

/* JFG: the velocity of two objects together, each weighted by its share of the total mass. */
void velocity_mass_weighted(MassObject *a, MassObject *b, f32 *x, f32 *y, f32 *z) {
    f32 massA;
    f32 massB;
    f32 shareA;
    f32 shareB;
    f32 total;

    if (a != NULL && b != NULL) {
        massA = a->info->mass;
        massB = b->info->mass;
        if (massA <= 0.0f) {
            if (massB <= 0.0f) {
                shareA = 0.5f;
                shareB = 0.5f;
            } else {
                shareA = 1.0f;
                shareB = 0.0f;
            }
        } else if (massB <= 0.0f) {
            shareA = 0.0f;
            shareB = 1.0f;
        } else {
            total = massA + massB;
            shareA = massA / total;
            shareB = massB / total;
        }
        *x = a->velocity.x * shareA + b->velocity.x * shareB;
        *y = a->velocity.y * shareA + b->velocity.y * shareB;
        *z = a->velocity.z * shareA + b->velocity.z * shareB;
    } else if (a == NULL && b == NULL) {
        *x = 0.0f;
        *y = 0.0f;
        *z = 0.0f;
    } else if (a == NULL) {
        *x = b->velocity.x;
        *y = b->velocity.y;
        *z = b->velocity.z;
    } else {
        *x = a->velocity.x;
        *y = a->velocity.y;
        *z = a->velocity.z;
    }
}
