/*
 * The object core. Functions in C here are from the Diddy Kong Racing
 * decompilation (CC0 1.0), src/objects.c; see CREDITS.md.
 */
#include "common.h"

#define BHV_RACER 1

typedef struct Vec3s {
    s16 x, y, z;
} Vec3s;

/* DKR include/structs.h, reduced to the fields used here (JFG offsets) */
typedef struct Object_Racer {
    /* 0x000 */ u8 pad0;
    /* 0x001 */ s8 unk1; // JFG: an index into D_800A0C2C (6 bytes each)
    /* 0x002 */ u8 pad2[0x3C - 0x2];
    /* 0x03C */ f32 prevX; // JFG: the position at the start of the frame
    /* 0x040 */ f32 prevY;
    /* 0x044 */ f32 prevZ;
    /* 0x048 */ f32 unk48;
    /* 0x04C */ u8 pad4C[0x64 - 0x4C];
    /* 0x064 */ f32 unk64; // DKR: unkD0
    /* 0x068 */ u8 pad68[0xA4 - 0x68];
    /* 0x0A4 */ u16 fogFlags; // JFG: a bit per player: draw with the flash fog colour
    /* 0x0A6 */ u8 padA6[0xFC - 0xA6];
    /* 0x0FC */ struct Object * N64P target; // JFG: the level's 0x61 object
    /* 0x100 */ u8 pad100[0x122 - 0x100];
    /* 0x122 */ s16 prevRotation[3]; // JFG: the angles at the start of the frame
    /* 0x128 */ u8 pad128[0x140 - 0x128];
    /* 0x140 */ s16 y_rotation_offset;
    /* 0x142 */ s16 z_rotation_offset;
    /* 0x144 */ s16 x_rotation_offset;
    /* 0x146 */ s16 unk146; // DKR: unk166
    /* 0x148 */ u8 pad148[0x197 - 0x148];
    /* 0x197 */ u8 unk197;
    /* 0x198 */ u8 pad198[0x1FA - 0x198];
    /* 0x1FA */ u8 unk1FA;
    /* 0x1FB */ u8 pad1FB[0x50C - 0x1FB];
    /* 0x50C */ struct Object * N64P companion; // JFG: a single player's companion (object 0x81)
    /* 0x510 */ u8 pad510[0x53C - 0x510];
    /* 0x53C */ s8 unk53C;
    /* 0x53D */ u8 pad53D[0x544 - 0x53D];
    /* 0x544 */ u8 unk544[0x550 - 0x544];
    /* 0x550 */ s32 unk550;
    /* 0x554 */ u8 pad554[0x598 - 0x554];
    /* 0x598 */ s32 effects[4];  // JFG: four effect meshes drawn at model points (0: none)
    /* 0x5A8 */ u8 pad5A8[0x5AC - 0x5A8];
    /* 0x5AC */ u8 effectAlpha[4]; // JFG: 0: off
    /* 0x5B0 */ s8 effectPoint[4]; // JFG: the model point each is drawn at
    /* 0x5B4 */ s8 effectMtx[4];   // JFG: the joint matrix each is drawn with
    /* 0x5B8 */ u8 pad5B8[0x5C0 - 0x5B8];
    /* 0x5C0 */ s32 unk5C0;
} Object_Racer;

typedef struct ObjectTransform {
    /* 0x00 */ s16 y_rotation;
    /* 0x02 */ s16 x_rotation;
    /* 0x04 */ s16 z_rotation;
    /* 0x06 */ s16 flags;
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x_position;
    /* 0x10 */ f32 y_position;
    /* 0x14 */ f32 z_position;
} ObjectTransform;

typedef struct ObjectUnk5C {
    /* 0x000 */ u8 pad0[0x134];
    /* 0x134 */ s32 unk134;
} ObjectUnk5C;

/* DKR include/structs.h */
typedef struct ObjHeaderParticleEntry {
    /* 0x00 */ s32 upper;
    /* 0x04 */ s32 lower;
} ObjHeaderParticleEntry;

/* JFG: the object header, reduced */
typedef struct ObjectHeader {
    /* 0x00 */ f32 scale;
    /* 0x04 */ char name[0x10]; // JFG: the crash screen shows it
    /* 0x14 */ u16 flags;
    /* 0x16 */ u8 pad16[0x18 - 0x16];
    /* 0x18 */ s16 unk18;
    /* 0x1A */ s8 numSpawned; // JFG: counted up by each spawn
    /* 0x1B */ u8 category; // JFG: obj_find_nearest_in_category searches by it
    /* 0x1C */ s16 unk1C;
    /* 0x1E */ s8 unk1E;
    /* 0x1F */ s8 numAttachments;
    /* 0x20 */ s8 numChildren;    // JFG: child objects (types in unk34)
    /* 0x21 */ s8 numSpriteSlots; // JFG: sprite slots (definitions in unk3C)
    /* 0x22 */ s8 particleCount;
    /* 0x23 */ u8 pad23[0x25 - 0x23];
    /* 0x25 */ s8 unk25; // JFG: words for the object's unk74
    /* 0x26 */ u8 unk26; // JFG: words for the object's unk78
    /* 0x27 */ u8 pad27[0x2E - 0x27];
    /* 0x2E */ u8 unk2E;
    /* 0x2F */ u8 pad2F;
    /* 0x30 */ s32 unk30; // JFG: offsets in the asset, made into pointers when loaded
    /* 0x34 */ s32 unk34;
    /* 0x38 */ s32 unk38;
    /* 0x3C */ s32 unk3C;
    /* 0x40 */ struct ObjHeaderParticleEntry * N64P objectParticles;
    /* 0x44 */ u8 pad44[0x48 - 0x44];
    /* 0x48 */ s32 unk48;
    /* 0x4C */ s32 unk4C;
    /* 0x50 */ s32 unk50;
    /* 0x54 */ f32 unk54;
    /* 0x58 */ u8 pad58[0x60 - 0x58];
    /* 0x60 */ s8 unk60; // JFG: the model loaded without flags 1 and 2
    /* 0x61 */ u8 unk61;
    /* 0x62 */ u8 unk62;
    /* 0x63 */ u8 unk63;
    /* 0x64 */ s16 unk64;
    /* 0x66 */ u16 unk66;
    /* 0x68 */ u8 pad68[0x72 - 0x68];
    /* 0x72 */ s8 unk72; // JFG: -1: no ripple
    /* 0x73 */ u8 pad73[0xA2 - 0x73];
    /* 0xA2 */ u8 scrollTexture;
    /* 0xA3 */ u8 scrollModel; // 0xFF: all
    /* 0xA4 */ s8 scrollU;
    /* 0xA5 */ s8 scrollV;
    /* 0xA6 */ u8 numberOfModelIds;
    /* 0xA7 */ u8 unkA7; // JFG: blocks of 0x24 bytes for the object's unk80
    /* 0xA8 */ u16 * N64P modelIds;
    /* 0xAC */ void * N64P * N64P assets; // JFG: the loaded model, texture or sprite of each ID
    /* 0xB0 */ s32 unkB0;
    /* 0xB4 */ s16 collRot[3]; // JFG: the collision spheres' set-up (obj_collision_spheres_init)
    /* 0xBA */ u8 collArg2;
    /* 0xBB */ u8 collArg3;
    /* 0xBC */ f32 collRadius;
    /* 0xC0 */ f32 collRadius2;
    /* 0xC4 */ f32 collArg9;
    /* 0xC8 */ f32 collArg10;
    /* 0xCC */ f32 farDistance; // JFG: > 0: past this distance the next attachment is drawn (func_8000CC64)
    /* 0xD0 */ s32 unkD0; // 0: none
    /* 0xD4 */ void * N64P unkD4;
    /* 0xD8 */ s16 unkD8; // -1: none
} ObjectHeader;

/* JFG: what an object's attachment list points at, reduced */
typedef struct ObjectAttachment {
    /* 0x00 */ struct ObjectModel53 * N64P model;
    /* 0x04 */ u8 * N64P vertices;
    /* 0x08 */ s8 unk8; // nonzero: the animation loops
    /* 0x09 */ s8 prevUnk8;
    /* 0x0A */ s8 unkA;
    /* 0x0B */ s8 matrixIndex;
    /* 0x0C */ u8 padC[0x10 - 0xC];
    /* 0x10 */ u8 * N64P matrices[5]; // JFG: 64-byte joint matrices, one buffer per matrixIndex
    /* 0x24 */ u16 animIndex;
    /* 0x26 */ u16 prevAnimIndex;
    /* 0x28 */ f32 unk28;
    /* 0x2C */ f32 prevUnk28;
    /* 0x30 */ f32 unk30;
    /* 0x34 */ f32 prevUnk30;
    /* 0x38 */ f32 animLength;
    /* 0x3C */ f32 prevAnimLength;
    /* 0x40 */ f32 unk40;
    /* 0x44 */ f32 prevUnk40;
    /* 0x48 */ u8 pad48[0x5C - 0x48];
    /* 0x5C */ s16 unk5C;
    /* 0x5E */ s16 unk5E;
    /* 0x60 */ u8 * N64P animData;
    /* 0x64 */ u8 * N64P prevAnimData;
    /* 0x68 */ f32 * N64P point; // JFG: a point (x, y, z) of the model
    /* 0x6C */ u8 pad6C[0x78 - 0x6C];
    /* 0x78 */ s16 * N64P texOffsets[2];
    /* 0x80 */ void * N64P unk80;
    /* 0x84 */ void * N64P unk84;
    /* 0x88 */ s16 unk88;
    /* 0x8A */ s16 unk8A;
} ObjectAttachment;

typedef struct Object {
    /* 0x00 */ ObjectTransform trans;
    /* 0x18 */ u8 pad18[0x20 - 0x18];
    /* 0x20 */ f32 unk20;
    /* 0x24 */ u8 pad24[0x28 - 0x24];
    /* 0x28 */ f32 animFrame;
    /* 0x2C */ s16 headerIndex; // JFG: the loaded header's index (try_free_object_header)
    /* 0x2E */ s16 segmentID;
    /* 0x30 */ f32 distanceToCamera; // JFG: negated view depth (sort_objects_by_dist)
    /* 0x34 */ f32 unk34; // JFG: the header's unk18 times the scale
    /* 0x38 */ u8 pad38;
    /* 0x39 */ u8 opacity;
    /* 0x3A */ s8 attachmentIndex;
    /* 0x3B */ s8 animIndex;
    /* 0x3C */ s32 levelEntry; // JFG: the level object entry it was spawned from

    /* 0x40 */ struct ObjectHeader * N64P header;
    /* 0x44 */ u8 * N64P vertices; // JFG: the vertices of the attachment last drawn (func_8000CC64)
    /* 0x48 */ s16 behaviorId;
    /* 0x4A */ s16 unk4A;
    /* 0x4C */ struct ObjectPoints * N64P unk4C;
    /* 0x50 */ struct ObjectSprite * N64P sprite;
    /* 0x54 */ void * N64P shade; // JFG: the lighting the object is drawn with
    /* 0x58 */ void * N64P unk58; // JFG: a ripple it makes (ripple_step_frame)
    /* 0x5C */ ObjectUnk5C * N64P unk5C;
    /* 0x60 */ struct ObjectUnk60 * N64P unk60;
    /* 0x64 */ struct ObjectSpriteSlot * N64P spriteSlots;
    /* 0x68 */ Object_Racer * N64P racer;
    /* 0x6C */ struct ObjectAttachment * N64P * N64P attachments; // JFG
    /* 0x70 */ struct ParticleEmitter * N64P particleEmitter;
    /* 0x74 */ void * N64P unk74; // JFG: header unk25 words
    /* 0x78 */ void * N64P unk78; // JFG: header unk26 words
    /* 0x7C */ u8 * N64P unk7C;
    /* 0x80 */ void * N64P unk80; // JFG: header unkA7 blocks of 0x24 bytes
    /* 0x84 */ u8 pad84[0x88 - 0x84];
    /* 0x88 */ s32 setupIndex;    // JFG: a setup point's player
    /* 0x8C */ s32 setupEntrance; // JFG: a setup point's entrance
    /* 0x90 */ u8 numSpriteSlots;
    /* 0x91 */ u8 unk91; // JFG: the header's unkA7
    /* 0x92 */ u8 pad92;
    /* 0x93 */ u8 markMode[4]; // JFG: per camera, the screen marker func_8000CC64 draws round it (0: none)
    /* 0x97 */ u8 unk97[4]; // JFG: set to 0xFF when spawned; per camera, the marked point (0xFF: the centre)
    /* 0x9B */ u8 markSize[4]; // JFG: per camera, the marker's half size / 2 (grows to 8)
    /* 0x9F */ u8 pad9F;
    /* 0xA0 */ u8 freed; // JFG: already on the free list
    /* 0xA1 */ u8 padA1;
    /* 0xA2 */ u8 unkA2; // JFG: nonzero: func_80007C68 calls particles_offset_by_position
    /* 0xA3 */ u8 padA3;
    /* 0xA4 */ struct Object * N64P prev;
    /* 0xA8 */ struct Object * N64P next;
    /* 0xAC */ f32 prevAnimFrame;
    /* 0xB0 */ f32 animSpeed;
} Object;

/* DKR include/structs.h */
typedef struct Vertex {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 y;
    /* 0x04 */ s16 z;
    /* 0x06 */ u8 r;
    /* 0x07 */ u8 g;
    /* 0x08 */ u8 b;
    /* 0x09 */ u8 a;
} Vertex;

/* DKR include/structs.h (Size 0x10) */
typedef struct Triangle {
    /* 0x00 */ u8 flags;
    /* 0x01 */ u8 vi0;
    /* 0x02 */ u8 vi1;
    /* 0x03 */ u8 vi2;
    /* 0x04 */ s16 uv[3][2];
} Triangle;

extern Gfx * N64P gObjectCurrDisplayList;
extern Mtx * N64P gObjectCurrMatrix;
extern Vertex * N64P gObjectCurrVertexList;

extern f32 gObjectOffsetY;

extern Object * N64P * N64P gObjPtrList;
extern Object *(* N64P gRacers)[10]; // Official Name: playerlist
extern Object * N64P * N64P gRacersByPort;
extern Vec3s gEnvmapPos[2];
extern s32 * N64P gAssetsMiscSection;    // Official Name: Ftables
extern s32 * N64P gAssetsMiscTable;      // Official Name: Findex
extern s32 gAssetsMiscTableLength; // Official Name: Fmax
extern s32 gNumRacers;
extern s32 gObjectCount;
extern s32 gObjectListStart;
extern s8 gNoBoundsCheck;

extern s8 D_800F2C60;
extern s32 D_800F2C6C;
extern s32 D_800F2C70;
extern s32 D_800F2CA8;
extern s32 D_800F2CAC;
extern s32 D_800F2CB8;
extern s32 D_800F2CBC;
extern s16 D_800F2CC0;
extern s16 D_800F2CC2;
extern s32 D_800F2CC4;
extern s32 D_800F2D08;
extern s32 D_800F2D1C; // JFG: the number of animated objects in D_800F2D18
extern s32 D_800F2D40;

/* JFG: reset the object system's variables (0x800047C0). */
void clear_object_pointers(void) {
    D_800F2C60 = 1;
    D_800F2C6C = 0;
    D_800F2C70 = 0;
    D_800F2D08 = 0;
    gNumRacers = 0;
    D_800F2D1C = 0;
    D_800F2CA8 = 0;
    D_800F2CAC = 0;
    D_800F2CB8 = 0;
    D_800F2CBC = 0;
    D_800F2CC4 = 0;
    D_800F2CC0 = 0;
    D_800F2CC2 = 0;
    D_800F2D40 = 0;
}

extern s32 D_800F2D14;
extern Object * N64P * N64P D_800F2CB4; // JFG: a second object list (D_800F2CB8 entries)
extern void * N64P D_800F2CF0[2];
void gParticlePtrList_flush(void);
void func_80007C68(Object *obj, s32 arg1);
void mempool_free(void *data);

/* JFG: free every object (and the type 0x18 ones of the second list), then reset the object system. */
void free_all_objects(void) {
    s32 i;
    s32 count;
    Object *obj;

    D_800F2D14 = 0;
    gParticlePtrList_flush();
    count = gObjectCount;
    for (i = 0; i < count; i++) {
        func_80007C68(gObjPtrList[i], 1);
    }
    count = D_800F2CB8;
    for (i = 0; i < count; i++) {
        obj = D_800F2CB4[i];
        if (obj->behaviorId == 0x18) {
            func_80007C68(obj, 1);
        }
    }
    D_800F2D08 = 0;
    gObjectCount = 0;
    gObjectListStart = 0;
    clear_object_pointers();
    mempool_free(D_800F2CF0[0]);
    mempool_free(D_800F2CF0[1]);
}

extern Object * N64P D_800A0834; // JFG: an object the searches skip
extern f32 D_800AA3FC;     // the search's starting distance (5000000000.0f), ahead of this file's .rodata split
Object **objGetObjList(s32 *arg0, s32 *cnt);
f32 point_distance_squared(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2);

/* JFG: the first word of a type 0x18 object's block */
typedef struct ObjectFlags53 {
    /* 0x00 */ u32 unk0_31 : 4;
    /* 0x00 */ u32 skip : 1; // bit 27: nearest-object searches skip it
} ObjectFlags53;

/* JFG: the nearest live object of the type (type 0x18 ones with bit 0x08000000 of their block's first
   word set are skipped). */
Object *obj_find_nearest_of_type(f32 x, f32 y, f32 z, u8 type) {
    Object *obj;
    Object *nearest;
    s32 start;
    s32 count;
    Object **list;
    s32 i;
    f32 best;
    f32 dist;

    list = objGetObjList(&start, &count);
    best = D_800AA3FC;
    nearest = NULL;
    for (i = start; i < count; i++) {
        obj = list[i];
        if (obj->freed) {
            continue;
        }
        if (obj != D_800A0834 && obj->behaviorId == type) {
            if (type == 0x18 && ((ObjectFlags53 *) obj->racer)->skip) {
                continue;
            }
            dist = point_distance_squared(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position,
                                          x, y, z);
            if (dist < best) {
                best = dist;
                nearest = obj;
            }
        }
    }
    return nearest;
}

/* JFG: the nearest live object whose header has the category (header byte 0x1B). */
Object *obj_find_nearest_in_category(f32 x, f32 y, f32 z, u8 category) {
    Object *obj;
    Object *nearest;
    s32 start;
    s32 count;
    Object **list;
    s32 i;
    f32 best;
    f32 dist;

    list = objGetObjList(&start, &count);
    best = 5000000000.0f;
    nearest = NULL;
    for (i = start; i < count; i++) {
        obj = list[i];
        if (obj->freed) {
            continue;
        }
        if (obj != D_800A0834 && obj->header->category == category) {
            dist = point_distance_squared(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position,
                                          x, y, z);
            if (dist < best) {
                best = dist;
                nearest = obj;
            }
        }
    }
    return nearest;
}

extern s8 D_800A0898;

void func_80004C64(u8 arg0) {
    D_800A0898 = arg0;
}

extern u16 * N64P D_800F2C9C;           // DKR: gObjectHeaderReferences
extern ObjectHeader * N64P * N64P D_800F2C98; // DKR: gLoadedObjectHeaders
extern s32 * N64P D_800F2C74;           // DKR: gAssetsObjectHeadersTable
extern void * N64P D_800F2CB0;          // DKR: gObjectMemoryPool
void *mempool_alloc_pool(void *pool, s32 size);
void *mempool_alloc_safe(s32 size, u32 colourTag);
s32 asset_load(u32 assetIndex, u32 address, s32 assetOffset, s32 size);
void *load_texture(s32 id);
void *tex_load_sprite(s32 id, s32 arg1);
void *object_model_init(s32 id, s32 arg1);
void *asset_cache2_get(s16 id);

/**
 * Set the object's header.
 * Search if the intended header is already loaded and use that.
 * Otherwise, allocate space and load it into ROM and set it to that.
 * JFG: falls back to the main pool, more offsets, and loads the header's models, textures and sprites.
 * DKR: load_object_header
 */
ObjectHeader *load_object_header(s32 index) {
    s32 assetOffset;
    s32 size;
    ObjectHeader *address;
    s32 i;

    if (D_800F2C9C[index] != 0) {
        D_800F2C9C[index]++;
        return D_800F2C98[index];
    }
    assetOffset = D_800F2C74[index];
    size = D_800F2C74[index + 1] - assetOffset;
    address = mempool_alloc_pool(D_800F2CB0, size);
    if (address == NULL && D_800A0898) {
        address = mempool_alloc_safe(size, 0xFFFF);
    }
    if (address != NULL) {
        asset_load(0x2F, (u32) address, assetOffset, size);
        address->unk48 = (u32) address + address->unk48;
        address->unk4C = (u32) address + address->unk4C;
        address->objectParticles = (ObjHeaderParticleEntry *) ((u32) address + (u32) address->objectParticles);
        address->unkB0 = (u32) address + address->unkB0;
        address->unk34 = (u32) address + address->unk34;
        address->unk38 = (u32) address + address->unk38;
        address->unk3C = (u32) address + address->unk3C;
        address->unk30 = (u32) address + address->unk30;
        address->modelIds = (u16 *) ((u32) address + (u32) address->modelIds);
        address->assets = (void **) ((u32) address + (u32) address->assets);
        address->unk50 = (u32) address + address->unk50;
        if (address->unkD0 != 0) {
            address->unkD0 = (u32) address + address->unkD0;
        }
        for (i = 0; i < address->numberOfModelIds; i++) {
            if ((address->modelIds[i] & 0xC000) == 0xC000) {
                address->assets[i] = load_texture(address->modelIds[i] & 0x3FFF);
            } else if (address->modelIds[i] & 0x8000) {
                address->assets[i] = tex_load_sprite(address->modelIds[i] & 0x3FFF, 1);
            } else {
                address->assets[i] = object_model_init(address->modelIds[i], 0);
            }
        }
        if (address->unkD8 != -1) {
            address->unkD4 = asset_cache2_get(address->unkD8);
        } else {
            address->unkD4 = NULL;
        }
        D_800F2C98[index] = address;
        D_800F2C9C[index] = 1;
    } else {
        return NULL;
    }
    return address;
}

extern u16 * N64P D_800F2C9C;           // DKR: gObjectHeaderReferences
extern ObjectHeader * N64P * N64P D_800F2C98; // DKR: gLoadedObjectHeaders
void tex_free(void *tex);
void sprite_free(void *sprite);
void free_3d_model(void *model);
void asset_cache2_release(void *arg0);

/**
 * Remove this object from the loaded header's references.
 * If the reference number is zero, free the header.
 * JFG: also frees the header's models, textures and sprites.
 * DKR: try_free_object_header
 */
void try_free_object_header(s32 index) {
    ObjectHeader *header;
    s32 i;

    if (D_800F2C9C[index] != 0) {
        D_800F2C9C[index]--;
        if (D_800F2C9C[index] == 0) {
            header = D_800F2C98[index];
            for (i = 0; i < header->numberOfModelIds; i++) {
                if ((header->modelIds[i] & 0xC000) == 0xC000) {
                    tex_free(header->assets[i]);
                } else if (header->modelIds[i] & 0x8000) {
                    sprite_free(header->assets[i]);
                } else {
                    free_3d_model(header->assets[i]);
                }
            }
            if (header->unkD4 != NULL) {
                asset_cache2_release(header->unkD4);
            }
            mempool_free(header);
        }
    }
}

/**
 * Converts the passed value into an accurate countdown value based on the systems region.
 * Since PAL runs at 50Hz, it therefore will reduce the timer to 5/6 to match, keeping
 * it consistent with non PAL timers, running 60Hz.
 * Official Name: objTvTimes
 */
s32 normalise_time(s32 timer) {
    if (osTvType != OS_TV_PAL || timer < 0) {
        return timer;
    } else {
        return (timer * 5) / 6;
    }
}

/* returns int, not s32 (long): with int IDO computes each compare straight into v0, as the ROM does */
/* JFG: whether an object type is spawned by troop_buffer_push rather than spawn_object. */
int obj_id_is_troop_spawned(s32 objectID) {
    return objectID == 0x29 || objectID == 0x2A || objectID == 0x2B || objectID == 0x2D || objectID == 0x54 ||
           objectID == 0x149 || objectID == 0x150 || objectID == 0x151 || objectID == 0x152 || objectID == 0x153 ||
           objectID == 0x166 || objectID == 0x5F || objectID == 0x67 || objectID == 0xDF || objectID == 0xE0 ||
           objectID == 0xE1 || objectID == 0x78 || objectID == 0x8C || objectID == 0x83 || objectID == 0x66 ||
           objectID == 0x11C || objectID == 0x11D || objectID == 0x11E || objectID == 0x11F || objectID == 0x120 ||
           objectID == 0x70 || objectID == 0x90 || objectID == 0xA5 || objectID == 0x97 || objectID == 0x157 ||
           objectID == 0x68 || objectID == 0x6D || objectID == 0xBE || objectID == 0xBD || objectID == 0x269 ||
           objectID == 0xEE || objectID == 0xEF || objectID == 0x8D || objectID == 0x99 || objectID == 0x9C ||
           objectID == 0x12F || objectID == 0xE6 || objectID == 0xF2 || objectID == 0xF3 || objectID == 0x121 ||
           objectID == 0xF1 || objectID == 0xF5 || objectID == 0xF6 || objectID == 0x122 || objectID == 0x143 ||
           objectID == 0x144 || objectID == 0x112 || objectID == 0x1E5;
}

/* JFG: a level object entry, reduced */
typedef struct LevelObjectEntry53 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 pad3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[0x11 - 0xA];
    /* 0x11 */ u8 unk11;
} LevelObjectEntry53;

extern s32 D_800F2CD8[]; // JFG: two lists of level object entries
extern s32 D_800F2CE0[]; // JFG: their sizes in bytes
extern s32 D_800F2CE8[]; // JFG: their map IDs
extern s32 D_800F2D00;   // DKR: gObjectMapIndex
extern s32 D_800F2C8C;
void level_entry_remove(LevelObjectEntry53 *entry);
s32 *asset_table_load(u32 assetIndex);
int obj_id_is_troop_spawned(s32 objectID);
void troop_buffer_push(s32 entry); // the entry's address: the troop buffer is an s32 array
void spawn_level_replacement(LevelObjectEntry53 *entry);
void level_records_scan(u8 *data, s32 size);
Object *spawn_object(LevelObjectEntry53 *entry, s32 arg1);
void *mempool_alloc_safe(s32 size, u32 colourTag);
s32 asset_load(u32 assetIndex, u32 address, s32 assetOffset, s32 size);

/**
 * Load the object map into RAM, then start spawning objects into the world.
 * JFG: uncompressed maps, two lists, some objects spawned by other functions; no silver coins.
 * DKR: track_spawn_objects
 */
void track_spawn_objects(s32 mapID, s32 index) {
    s32 assetSize;
    s32 i;
    s32 var_s0;
    s32 *mem;
    u32 assetOffset;
    s32 *objMapTable;
    s32 temp_t3;

    D_800F2CF0[index] = mempool_alloc_safe(0x3000, 0xFFFF);
    // clang-format off
    mem = D_800F2CF0[index]; D_800F2CD8[index] = (s32) mem + 0x10; // Required to be one line to match
    // clang-format on
    D_800F2CE0[index] = 0;
    D_800F2CE8[index] = mapID;
    objMapTable = asset_table_load(0x1C);
    for (i = 0; objMapTable[i] != -1; i++) {}
    i--;
    if (mapID >= i) {
        mapID = 0;
    }
    assetOffset = objMapTable[mapID];
    assetSize = objMapTable[mapID + 1] - assetOffset;
    mempool_free(objMapTable);
    if (assetSize != 0) {
        asset_load(0x1D, (u32) mem, assetOffset, assetSize);
        D_800F2CD8[index] = (s32) D_800F2CF0[index] + 0x10;
        D_800F2CE0[index] = *mem;
        D_800F2D00 = index;
        if (index == 1) {
            level_records_scan((u8 *) D_800F2CD8[index], D_800F2CE0[index]);
        }
        for (var_s0 = 0; var_s0 < D_800F2CE0[index]; var_s0 += temp_t3) {
            if (obj_id_is_troop_spawned(((LevelObjectEntry53 *) D_800F2CD8[index])->objectID)) {
                troop_buffer_push(D_800F2CD8[index]);
            } else if (((LevelObjectEntry53 *) D_800F2CD8[index])->objectID == 0x12E) {
                spawn_level_replacement((LevelObjectEntry53 *) D_800F2CD8[index]);
            } else {
                spawn_object((LevelObjectEntry53 *) D_800F2CD8[index], 1);
            }
            D_800F2CD8[index] = (s32) &((u8 *) D_800F2CD8[index])[temp_t3 = ((u8 *) D_800F2CD8[index])[2]];
        }
        D_800F2CD8[index] = (s32) D_800F2CF0[index] + 0x10;
        if (D_800F2C8C == 0) {
            gParticlePtrList_flush();
        }
        D_800F2C8C = 1;
    }
}

/* JFG: a player's spawn entry (as a level object entry). Size: 0x12 bytes */
typedef struct PlayerSpawnEntry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 pad3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 angleY;
    /* 0x10 */ s8 player;
    /* 0x11 */ u8 character;
} PlayerSpawnEntry;

/* JFG: an attachment's spawn entry (its parent at 0xC). Size: 0x10 bytes */
typedef struct AttachSpawnEntry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0C */ Object * N64P parent;
} AttachSpawnEntry;

/* JFG: a setup point's level entry, reduced */
typedef struct SetupPointEntry {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ s16 angleY;
} SetupPointEntry;

typedef struct LevelHeader53 {
    /* 0x00 */ u8 pad0[0x6C];
    /* 0x6C */ s8 raceType;
} LevelHeader53;

typedef struct PlayerChar53 {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ u16 flags; // JFG: the low 5 bits select the spawn object table
} PlayerChar53;

LevelHeader53 *level_header(void);
s8 *get_settings(void);
s32 player_count_get(void); // the number of players (defined u8 in 45750.c; the match needs s32 here)
s32 char_id_of_player(s32 player);
PlayerChar53 *char_record_lookup(s32 player, s32 character);
s32 game_flag_get(s32 flag);
s32 player_start_override_take(s16 *x, s16 *y, s16 *z, s16 *angle);
s32 func_80054530(); // a module function (patched in by the runtime linker)
extern s32 D_800F2C90; // DKR: gEventCountdown
extern s32 D_800F2D10;
extern u8 D_800A4FC4;  // JFG: a multiplayer game
extern u8 D_800A4FD8;  // JFG: the multiplayer game type
extern u8 D_800A4FB4;
extern u8 D_800A4FC0;
extern s8 D_800A503C;
extern s16 * N64P D_800A0930[9]; // JFG: the player object IDs by character, per spawn table
extern s16 D_800A0954[8];
extern s16 D_800A0964[8];
extern Object * N64P D_800F2C64; // JFG: the buffer an attachment object is built in
extern s32 D_800F2C68;     // JFG: its size in bytes

/**
 * JFG: spawn the players at the setup points of the entrance (one per player, the character's object from its
 * table), with the level's 0x61 object as their target and a single player's companion when flag 3 is set, then
 * run the module set-up of the 0x6A objects.
 */
void players_spawn(s32 entranceID) {
    UNUSED s32 pad;
    LevelHeader53 *level;
    s32 numPlayers;
    AttachSpawnEntry attach;
    PlayerSpawnEntry entries[4];
    s32 i;
    s32 character;
    PlayerChar53 *chr;
    s8 *settings;
    Object *obj;
    Object *target;
    UNUSED s32 pad2;
    SetupPointEntry *point;
    Object_Racer *racer;
    s16 *table;
    Object *savedBuf;

    level = level_header();
    D_800F2C90 = 0;
    D_800F2D10 = 0;
    settings = get_settings();
    numPlayers = player_count_get();
    target = NULL;
    D_800F2D14 = 0;
    if (D_800A4FC4 && D_800A4FD8 == 6) {
        func_80054530(numPlayers);
        return;
    }
    if (level->raceType == 1) {
        return;
    }
    if (level->raceType == 2 || numPlayers <= 0) {
        return;
    }
    for (i = 0; i < numPlayers; i++) {
        character = char_id_of_player(i);
        chr = char_record_lookup(i, character);
        if (D_800A4FC4 == 0 && game_flag_get(0x5F)) {
            character |= 4;
        }
        if ((chr->flags & 0x1F) < 9) {
            table = D_800A0930[chr->flags & 0x1F];
        } else {
            table = D_800A0930[0];
        }
        entries[i].objectID = table[character & 7];
        if (D_800A4FC4 && D_800A4FD8 == 4) {
            if (D_800A503C == 0) {
                entries[i].objectID = D_800A0954[i];
            } else {
                entries[i].objectID = D_800A0954[i + 4];
            }
        } else if (D_800A4FB4) {
            if (D_800A503C == 0) {
                entries[i].objectID = D_800A0954[(D_800A4FC0 + i) & 3];
            } else if (i == 0) {
                entries[i].objectID = D_800A0954[(D_800A4FC0 & 1) + 4];
            } else {
                entries[i].objectID = D_800A0954[6];
            }
        } else if (D_800A4FC4 && numPlayers >= 3 && !(chr->flags & 0x1F)) {
            entries[i].objectID = D_800A0964[character & 7];
        }
        entries[i].player = i;
        entries[i].size = sizeof(PlayerSpawnEntry);
        entries[i].x = 0;
        entries[i].y = 0;
        entries[i].z = 0;
        entries[i].unkA = 0;
        entries[i].unkC = 0;
        entries[i].angleY = 0;
        entries[i].character = character;
    }
    for (i = 0; i < D_800F2CA8; i++) {
        obj = gObjPtrList[i];
        if (obj->behaviorId == 6 && entranceID == obj->setupEntrance && obj->setupIndex < numPlayers) {
            point = (SetupPointEntry *) obj->levelEntry;
            entries[obj->setupIndex].x = point->x;
            entries[obj->setupIndex].y = point->y;
            entries[obj->setupIndex].z = point->z;
            entries[obj->setupIndex].angleY = obj->trans.y_rotation;
        }
    }
    for (i = 0; i < D_800F2CA8; i++) {
        obj = gObjPtrList[i];
        if (obj->behaviorId == 0x61) {
            target = obj;
            point = (SetupPointEntry *) obj->levelEntry;
            entries[0].x = point->x;
            entries[0].y = point->y;
            entries[0].z = point->z;
            entries[0].angleY = point->angleY;
        }
    }
    player_start_override_take(&entries[0].x, &entries[0].y, &entries[0].z, &entries[0].angleY);
    for (i = 0; i < numPlayers; i++) {
        obj = spawn_object((LevelObjectEntry53 *) &entries[i], 1);
        (*gRacers)[i] = obj;
        if (obj != NULL) {
            racer = obj->racer;
            obj->levelEntry = 0;
            if (numPlayers == 1 && (entries[0].character & 3) != 3) {
                *settings = racer->unk1;
                if (game_flag_get(3)) {
                    attach.objectID = 0x81;
                    attach.size = 10;
                    attach.unk3 = 0;
                    attach.x = 0;
                    attach.y = 0;
                    attach.z = 0;
                    attach.parent = obj;
                    racer->companion = spawn_object((LevelObjectEntry53 *) &attach, 1);
                    if (racer->companion != NULL) {
                        racer->companion->levelEntry = 0;
                    }
                    D_800F2D14 = (s32) racer->companion;
                }
            }
            racer->target = target;
        }
    }
    D_800F2D10 = numPlayers;
    for (i = 0; i < D_800F2CA8; i++) {
        obj = gObjPtrList[i];
        if (obj->behaviorId == 0x6A) {
            savedBuf = D_800F2C64;
            D_800F2C68 = 0x4000;
            D_800F2C64 = mempool_alloc_safe(D_800F2C68, 0xFFFF);
            func_80054530(obj);
            mempool_free(D_800F2C64);
            D_800F2C68 = 0x2000;
            D_800F2C64 = savedBuf;
        }
    }
    if ((D_800A4FC4 && D_800A4FD8 == 4) || D_800A4FB4) {
        func_80054530();
    }
}

/**
 * JFG: take every entry of the object and kind out of both lists (the second first).
 */
void level_entries_remove_object(s32 objectID, s32 kind) {
    s32 *list;
    s32 *size;
    s32 i;
    u8 *entry;
    u8 *end;

    list = &D_800F2CD8[1], size = &D_800F2CE0[1]; // one statement: size's address is set up first
    i = 2;
    while (i--) {
        entry = (u8 *) *list;
        end = *size + entry;
        while (entry < end) {
            if (objectID == ((LevelObjectEntry53 *) entry)->objectID &&
                kind == ((LevelObjectEntry53 *) entry)->unk11) {
                level_entry_remove((LevelObjectEntry53 *) entry);
                end = (u8 *) *list + *size;
            } else {
                entry += ((LevelObjectEntry53 *) entry)->size;
            }
        }
        list--;
        size--;
    }
}

/* JFG: take an entry out of the level object entry list it is in, moving the later entries down
   and fixing the objects' pointers to them. */
void level_entry_remove(LevelObjectEntry53 *entry) {
    s32 i;
    Object *obj;
    s32 size;
    s32 ends[2];
    u8 *src;
    u8 *dst;
    u8 *end;
    s32 listIndex;
    s32 levelEntry;
    UNUSED s32 pad;

    size = entry->size;
    ends[0] = D_800F2CD8[0] + D_800F2CE0[0];
    ends[1] = D_800F2CD8[1] + D_800F2CE0[1];
    if ((s32) entry >= D_800F2CD8[0] && (s32) entry < ends[0]) {
        listIndex = 0;
    } else if ((s32) entry >= D_800F2CD8[1] && (s32) entry < ends[1]) {
        listIndex = 1;
    }
    dst = (u8 *) entry;
    src = dst + size;
    end = (u8 *) ends[listIndex];
    while (src < end) {
        *dst++ = *src++;
    }
    D_800F2CE0[listIndex] -= size;
    for (i = 0; i < gObjectCount; i++) {
        obj = gObjPtrList[i];
        if (obj != NULL && obj->levelEntry != 0) {
            levelEntry = obj->levelEntry;
            if ((s32) entry < obj->levelEntry && obj->levelEntry < (s32) end) {
                obj->levelEntry -= size;
            } else if ((s32) entry == levelEntry) {
                obj->levelEntry = 0;
            }
        }
    }
}

/**
 * Returns the object at the current offset by ID.
 * Official name: objGetObject
 */
Object *get_object(s32 index) {
    if (index < 0 || index >= gObjectCount) {
        // DKR: stubbed_printf("ObjList (Part) Overflow %d!!!\n"); (not in this ROM)
        return 0;
    }
    return gObjPtrList[index];
}

/**
 * Return the standard object list index and how many objects are in that list.
 */
Object **objGetObjList(s32 *arg0, s32 *cnt) {
    *arg0 = gObjectListStart;
    *cnt = gObjectCount;
    return gObjPtrList;
}

/* JFG: the object header asset (only its size and one field are known) */
typedef struct ObjectHeaderAsset {
    /* 0x00 */ u8 pad0[0x1C];
    /* 0x1C */ s16 unk1C;
    /* 0x1E */ u8 pad1E[0xC0 - 0x1E];
} ObjectHeaderAsset;

extern s16 * N64P D_800F2CF8; // JFG: object type -> header index
extern s32 * N64P D_800F2C74; // JFG: header offsets
s32 asset_load(u32 assetIndex, u32 address, s32 assetOffset, s32 size);

/* JFG: load an object type's header and return one of its fields. */
s16 obj_header_field_get(s32 type) {
    UNUSED s32 pad;
    s32 offset;
    ObjectHeaderAsset header;

    offset = D_800F2C74[D_800F2CF8[type]];
    asset_load(0x2F, (u32) &header, offset, sizeof(ObjectHeaderAsset));
    return header.unk1C;
}

/* JFG: an object's child objects (obj->unk60) */
typedef struct ObjectUnk60 {
    /* 0x00 */ s32 count;
    /* 0x04 */ Object * N64P children[10]; // JFG: [0] is the object carried at the model's joints
    /* 0x2C */ s32 unk2C;
    /* 0x30 */ u8 * N64P unk30; // JFG: header numChildren blocks of 0x40 bytes
} ObjectUnk60;

/* JFG: an object's sprite slot (0x14 bytes) */
typedef struct ObjectSpriteSlot {
    /* 0x00 */ u8 * N64P sprite; // the first byte is the frame count
    /* 0x04 */ s8 unk4;
    /* 0x05 */ u8 unk5;
    /* 0x06 */ u8 pad6[2];
    /* 0x08 */ f32 scale;
    /* 0x0C */ u32 flags;
    /* 0x10 */ f32 frame;
} ObjectSpriteSlot;

/* JFG: an object's sprite block (obj_sprite_init) */
typedef struct ObjectSprite {
    /* 0x00 */ f32 unk0;
    /* 0x04 */ void * N64P texture;
    /* 0x08 */ s16 unk8;
    /* 0x0A */ u16 unkA;
    /* 0x0C */ u8 unkC;
    /* 0x0D */ u8 unkD;
    /* 0x0E */ u8 unkE;
    /* 0x0F */ u8 unkF;
    /* 0x10 */ u8 pad10[0x1C - 0x10];
    /* 0x1C */ s32 unk1C;
} ObjectSprite;

/* JFG: an object's point state (0x34 bytes) */
typedef struct ObjectPoint {
    /* 0x00 */ s16 unk0;
    /* 0x02 */ s16 unk2;
    /* 0x04 */ s16 unk4;
    /* 0x06 */ u16 unk6;
    /* 0x08 */ s8 unk8;
    /* 0x09 */ u8 unk9;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ f32 pos[3]; // JFG: where func_8000CC64 puts its screen marker
    /* 0x18 */ u8 pad18[0x24 - 0x18];
    /* 0x24 */ f32 unk24;
    /* 0x28 */ f32 unk28;
    /* 0x2C */ s16 unk2C;
    /* 0x2E */ u8 unk2E;
    /* 0x2F */ u8 unk2F;
    /* 0x30 */ u8 unk30_7 : 1;
    /* 0x30 */ u8 unk30_6 : 1;
} ObjectPoint;

/* JFG: an object's block of point states (obj->unk4C) */
typedef struct ObjectPoints {
    /* 0x00 */ u8 pad0[0x9];
    /* 0x09 */ u8 flags9; // JFG: 8 = the object is updated elsewhere
    /* 0x0A */ u8 padA[0xC - 0xA];
    /* 0x0C */ f32 pos[3]; // JFG: the screen marker's centre (func_8000CC64)
    /* 0x18 */ u8 pad18[0x32 - 0x18];
    /* 0x32 */ s16 count;
    /* 0x34 */ u8 pad34[0x40 - 0x34];
    /* 0x40 */ ObjectPoint * N64P points;
} ObjectPoints;

/* JFG: the object's lighting block as spawn_object sets it up */
typedef struct ObjectShade53 {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ u8 unkC;
    /* 0x0D */ u8 unkD;
    /* 0x0E */ u8 padE[0x25 - 0xE];
    /* 0x25 */ u8 unk25;
    /* 0x26 */ u8 pad26;
    /* 0x27 */ u8 unk27;
} ObjectShade53;

extern s32 D_800A333C; // JFG: what the game is updating (the crash screen reports it)
extern Object * N64P D_800A3340;
extern char * N64P D_800A3344;
extern s32 D_800A3348;
extern s32 D_800F2C78;     // JFG: the number of object types
extern Object * N64P D_800F2C64; // JFG: the buffer an object is built in
extern s32 D_800F2C68;     // JFG: its size in bytes
extern void * N64P D_800F2CA0;   // JFG: the sprite texture loaded for the object being spawned
extern u8 D_800A0974;
extern s32 D_800F2EA0[16]; // JFG: the last 16 objects spawned (behaviour << 16 | type), -1 a frame
s32 obj_type_model_flags(s32 id);
void extra_batch_bits_store(s32 arg0);
void obj_free_assets(Object *obj, s32 count, s32 kind);
s32 get_object_property_size(Object *obj, void *entry);
s32 init_object_shading(Object *obj, void *shadeData);
s32 obj_sprite_init(Object *obj, ObjectSprite *sprite);
s32 ripple_data_init(void *obj, void *r);
s32 func_80007528(Object *obj, ObjectPoints *block, s32 type);
s32 func_80007730(Object *obj, ObjectUnk5C *arg1);
s32 func_8000773C(Object *obj, s32 arg1);
u8 *align4(u8 *address);
s32 obj_init_emitter(void *obj, void *emitters, void *header);
s32 func_800072B4(Object *obj, struct ParticleEmitter *emitter);
s32 func_8000740C(Object *obj, u8 *arg1);
void *mempool_alloc_safe(s32 size, u32 colourTag);
void obj_collision_spheres_init(Object *obj, s32 arg1, s32 arg2, s32 arg3, s16 rx, s16 ry, s16 rz, f32 radius,
                                f32 radius2, f32 arg9, f32 arg10, u16 argB);
void func_80022624(Object *obj);
void light_setup_coronas(Object *obj);
void run_object_init_func(Object *obj, void *entry, s32 param);
s32 func_80006F2C(Object *obj);
s32 get_level_segment_index_from_position(f32 xPos, f32 yPos, f32 zPos);

/* Relocates a pointer into the build buffer to the same place in the object. */
#define OBJ_RELOC(T, p) ((T) ((u32) curObj + (u32) (p) - (u32) D_800F2C64))

/**
 * Spawns an object from a level entry: builds it in the scratch buffer (its header, the models, textures or
 * sprites, then each property block its behaviour flags ask for), copies it into an allocation of its size
 * rounded up to 16, moves its block pointers along, adds it to one of the two lists and runs its init.
 * JFG: some types are never spawned; an error code for the crash screen instead of DKR's prints.
 * The asset loops step the index inside the null test (`attachments[i++] == NULL`); the two empty ifs after
 * the list adds are DKR's overflow messages, compiled out (they still shape the register choice).
 * DKR: spawn_object
 */
Object *spawn_object(LevelObjectEntry53 *entry, s32 spawnFlags) {
    s32 objType;
    ObjectHeader *header;
    s32 i;
    s32 assetCount;
    s32 sizeOfobj;
    s32 behaviourFlags;
    s32 modelFlags;
    s16 headerType;
    u8 *address;
    Object *curObj;
    Object *prevObj;
    UNUSED s32 pad2;
    UNUSED s32 pad3;
    s8 failed;

    if (entry->objectID == 5 || entry->objectID == 0x69) {
        return NULL;
    }
    if (entry->objectID == 0x60 || entry->objectID == 0x61) {
        return NULL;
    }
    D_800A333C = 1;
    D_800A3340 = NULL;
    D_800A3344 = NULL;
    D_800A3348 = 1;
    objType = entry->objectID;
    if (spawnFlags & 2) {
        headerType = objType;
    } else {
        headerType = D_800F2CF8[objType];
    }
    if (headerType < 0 || headerType >= D_800F2C78) {
        D_800A3348 = 3;
        return NULL;
    }
    for (i = 0; i < D_800F2C68 >> 2; i++) {
        ((u32 *) D_800F2C64)[i] = 0;
    }
    curObj = D_800F2C64;
    D_800A3340 = curObj;
    curObj->trans.flags = 2;
    curObj->header = load_object_header(headerType);
    if (curObj->header == NULL) {
        D_800A3348 = 2;
        return NULL;
    }
    D_800A3344 = curObj->header->name;
    curObj->trans.flags |= curObj->header->flags & 0x20C;
    curObj->trans.x_position = entry->x;
    curObj->trans.y_position = entry->y;
    curObj->trans.z_position = entry->z;
    curObj->segmentID = get_level_segment_index_from_position(curObj->trans.x_position, curObj->trans.y_position,
                                                              curObj->trans.z_position);
    curObj->headerIndex = headerType;
    curObj->levelEntry = (s32) entry;
    curObj->unk4A = objType;
    curObj->trans.scale = curObj->header->scale;
    curObj->unk34 = curObj->header->unk18 * curObj->trans.scale;
    curObj->opacity = 255;
    curObj->unk91 = curObj->header->unkA7;
    curObj->unk97[0] = 255;
    curObj->unk97[1] = 255;
    curObj->unk97[2] = 255;
    curObj->unk97[3] = 255;
    curObj->prev = NULL;
    curObj->next = NULL;
    curObj->freed = FALSE;
    behaviourFlags = obj_type_model_flags(curObj->header->unk1C);
    modelFlags = behaviourFlags & 7;
    curObj->header->numSpawned++;
    assetCount = curObj->header->numAttachments;
    objType = curObj->header->unk1E;
    curObj->attachments = (ObjectAttachment **) &curObj[1];
    i = 0;
    failed = FALSE;
    switch (objType) {
        default:
            curObj->attachments = NULL;
            break;
        case 4:
            while (i < assetCount) {
                curObj->attachments[i] = load_texture(((s32 *) curObj->header->unk30)[i]);
                if (curObj->attachments[i++] == NULL) {
                    failed = TRUE;
                }
            }
            break;
        case 0:
            if (curObj->header->unk2E) {
                extra_batch_bits_store(0);
            }
            while (i < assetCount) {
                if (i == curObj->header->unk60) {
                    curObj->attachments[i] = object_model_init(((s32 *) curObj->header->unk30)[i], modelFlags & ~3);
                } else {
                    curObj->attachments[i] = object_model_init(((s32 *) curObj->header->unk30)[i], modelFlags);
                }
                if (curObj->attachments[i++] == NULL) {
                    failed = TRUE;
                }
            }
            extra_batch_bits_store(8);
            break;
        case 1:
            while (i < assetCount) {
                curObj->attachments[i] = tex_load_sprite(((s32 *) curObj->header->unk30)[i], 10);
                if (curObj->attachments[i++] == NULL) {
                    failed = TRUE;
                }
            }
            break;
    }
    if (failed) {
        obj_free_assets(curObj, assetCount, objType);
        try_free_object_header(headerType);
        D_800A3348 = 2;
        return NULL;
    }
    address = (u8 *) &curObj->attachments[curObj->header->numAttachments];
    address += get_object_property_size(curObj, address);
    D_800F2CA0 = NULL;
    if (behaviourFlags & 0x100) {
        address += init_object_shading(curObj, address);
        ((ObjectShade53 *) curObj->shade)->unkC = ((ObjectShade53 *) curObj->shade)->unk25;
        ((ObjectShade53 *) curObj->shade)->unkD = ((ObjectShade53 *) curObj->shade)->unk27;
    }
    if ((behaviourFlags & 0x200) && curObj->header->unk61) {
        sizeOfobj = obj_sprite_init(curObj, (ObjectSprite *) address);
        address += sizeOfobj;
        if (sizeOfobj == 0) {
            obj_free_assets(curObj, assetCount, objType);
            try_free_object_header(headerType);
            D_800A3348 = 2;
            return NULL;
        }
    }
    if ((behaviourFlags & 0x400) && curObj->header->unk72 != -1) {
        sizeOfobj = ripple_data_init(curObj, address);
        address += sizeOfobj;
        if (sizeOfobj == 0) {
            if (D_800F2CA0 != NULL) {
                tex_free((void *) (s32) D_800F2CA0);
            }
            obj_free_assets(curObj, assetCount, objType);
            try_free_object_header(headerType);
            D_800A3348 = 2;
            return NULL;
        }
    }
    if (behaviourFlags & 0x800) {
        address += func_80007528(curObj, (ObjectPoints *) address, entry->objectID);
    }
    if (behaviourFlags & 0x1000) {
        address += func_80007730(curObj, (ObjectUnk5C *) address);
    }
    if (behaviourFlags & 0x2000) {
        address += func_8000773C(curObj, (s32) address);
    }
    if (curObj->header->numChildren > 0 && curObj->header->numChildren < 10) {
        curObj->unk60 = (ObjectUnk60 *) address;
        address = align4(address + 0x34);
        curObj->unk60->unk30 = address;
        address += curObj->header->numChildren * 0x40;
    }
    if (curObj->header->numSpriteSlots > 0 && curObj->header->numSpriteSlots < 10) {
        curObj->spriteSlots = (ObjectSpriteSlot *) align4(address);
        address = (u8 *) curObj->spriteSlots + curObj->header->numSpriteSlots * sizeof(ObjectSpriteSlot);
    }
    if (curObj->header->unk1C == 0x27) {
        address += obj_init_emitter(curObj, address, entry);
    } else if (curObj->header->particleCount > 0) {
        address += func_800072B4(curObj, (struct ParticleEmitter *) address);
    }
    if (curObj->header->unk25 > 0) {
        curObj->unk74 = address;
        address += curObj->header->unk25 * 4;
    }
    if (curObj->header->unk26 > 0) {
        curObj->unk78 = address;
        address += curObj->header->unk26 * 4;
    }
    if (curObj->header->unkD0 != 0) {
        address += func_8000740C(curObj, address);
    }
    if (curObj->unk91) {
        curObj->unk80 = align4(address);
        address = (u8 *) curObj->unk80 + curObj->header->unkA7 * 0x24;
    }
    sizeOfobj = address - (u8 *) curObj;
    if (sizeOfobj & 0xF) {
        sizeOfobj = (sizeOfobj & ~0xF) + 0x10;
    }
    prevObj = curObj;
    curObj = mempool_alloc_pool(D_800F2CB0, sizeOfobj);
    if (curObj == NULL && D_800A0898) {
        curObj = mempool_alloc_safe(sizeOfobj, 0xFFFF);
    }
    if (curObj == NULL) {
        if (D_800F2CA0 != NULL) {
            tex_free((void *) (s32) D_800F2CA0);
        }
        obj_free_assets(prevObj, assetCount, objType);
        try_free_object_header(headerType);
        D_800A3348 = 2;
        return NULL;
    }
    i = 0;
    sizeOfobj >>= 2;
    while (i < sizeOfobj) {
        ((u32 *) curObj)[i] = ((u32 *) D_800F2C64)[i];
        i++;
    }
    if (curObj->unk58 != NULL) {
        curObj->unk58 = OBJ_RELOC(void *, curObj->unk58);
    }
    if (curObj->sprite != NULL) {
        curObj->sprite = OBJ_RELOC(ObjectSprite *, curObj->sprite);
        if (curObj->sprite->unk1C != 0) {
            curObj->sprite->unk1C = OBJ_RELOC(s32, curObj->sprite->unk1C);
        }
    }
    if (curObj->shade != NULL) {
        curObj->shade = OBJ_RELOC(void *, curObj->shade);
    }
    if (curObj->racer != NULL) {
        curObj->racer = OBJ_RELOC(Object_Racer *, curObj->racer);
    }
    if (curObj->unk4C != NULL) {
        curObj->unk4C = OBJ_RELOC(ObjectPoints *, curObj->unk4C);
        if (curObj->unk4C->points != NULL) {
            curObj->unk4C->points = OBJ_RELOC(ObjectPoint *, curObj->unk4C->points);
        }
    }
    if (curObj->unk5C != NULL) {
        curObj->unk5C = OBJ_RELOC(ObjectUnk5C *, curObj->unk5C);
        if (curObj->unk5C->unk134 != 0) {
            curObj->unk5C->unk134 = OBJ_RELOC(s32, curObj->unk5C->unk134);
        }
    }
    if (curObj->unk60 != NULL) {
        curObj->unk60 = OBJ_RELOC(ObjectUnk60 *, curObj->unk60);
    }
    if (curObj->spriteSlots != NULL) {
        curObj->spriteSlots = OBJ_RELOC(ObjectSpriteSlot *, curObj->spriteSlots);
    }
    if (curObj->unk80 != NULL) {
        curObj->unk80 = OBJ_RELOC(void *, curObj->unk80);
    }
    if (curObj->particleEmitter != NULL) {
        curObj->particleEmitter = OBJ_RELOC(struct ParticleEmitter *, curObj->particleEmitter);
    }
    if (curObj->header->unk25 > 0) {
        curObj->unk74 = OBJ_RELOC(void *, curObj->unk74);
    }
    if (curObj->header->unk26 > 0) {
        curObj->unk78 = OBJ_RELOC(void *, curObj->unk78);
    }
    if (curObj->header->unkD0 != 0) {
        curObj->unk7C = OBJ_RELOC(u8 *, curObj->unk7C);
    }
    curObj->attachments = (ObjectAttachment **) &curObj[1];
    if (spawnFlags & 1) {
        gObjPtrList[gObjectCount] = curObj;
        gObjectCount++;
        if (gObjectCount > 512) {} // a compiled-out overflow message (DKR's stubbed_printf; the bound isn't in the ROM)
    } else {
        D_800F2CB4[D_800F2CB8] = curObj;
        D_800F2CB8++;
        if (D_800F2CB8 > 512) {} // the same for the second list
    }
    if (curObj->unk4C != NULL) {
        header = curObj->header;
        obj_collision_spheres_init(curObj, 100, header->collArg2, header->collArg3, (f32) header->collRot[0],
                                   (f32) header->collRot[1], (f32) header->collRot[2], header->collRadius,
                                   header->collRadius2, header->collArg9, header->collArg10, 1);
    }
    if (curObj->header->unk25 > 0) {
        func_80022624(curObj);
    }
    if (curObj->header->unk26 > 0) {
        light_setup_coronas(curObj);
    }
    run_object_init_func(curObj, entry, 0);
    if (curObj->unk5C != NULL) {
        func_80054530(curObj, modelFlags);
    }
    if (func_80006F2C(curObj)) {
        if (D_800F2CA0 != NULL) {
            tex_free((void *) (s32) D_800F2CA0);
        }
        obj_free_assets(curObj, assetCount, objType);
        try_free_object_header(headerType);
        mempool_free(curObj);
        if (spawnFlags & 1) {
            gObjectCount--;
        } else {
            D_800F2CB8--;
        }
        D_800A3348 = 2;
        return NULL;
    }
    if ((behaviourFlags & 0x200) && curObj->header->unk61 && curObj->sprite->unk1C != 0) {
        if (curObj->sprite->unkC & 8) {
            if (!func_80054530(curObj)) {}
        } else if (curObj->sprite->unkC & 0x10) {
            func_80054530(curObj);
        }
    }
    D_800F2EA0[D_800A0974] = (curObj->behaviorId << 16) | curObj->unk4A;
    D_800A0974++;
    D_800A0974 &= 0xF;
    D_800A3348 = 4;
    return curObj;
}

void free_3d_model(void *model);
void tex_free(void *tex);
void sprite_free(void *sprite);

/* JFG: free the object's count attachments: models (kind 0), textures (kind 4) or sprites.
   The list is read as words (a pointer-typed read loads into another register). */
void obj_free_assets(Object *obj, s32 count, s32 kind) {
    s32 i;

    if (kind == 0) {
        for (i = 0; i < count; i++) {
            if (((s32 *) obj->attachments)[i] != 0) {
                free_3d_model((void *) ((s32 *) obj->attachments)[i]);
            }
        }
    } else if (kind == 4) {
        for (i = 0; i < count; i++) {
            if (((s32 *) obj->attachments)[i] != 0) {
                tex_free((void *) ((s32 *) obj->attachments)[i]);
            }
        }
    } else {
        for (i = 0; i < count; i++) {
            if (((s32 *) obj->attachments)[i] != 0) {
                sprite_free((void *) ((s32 *) obj->attachments)[i]);
            }
        }
    }
}

/* JFG: how a sprite slot's first frame is picked: a random frame, or slot index's frame (bits
   22-27) plus or minus amount (bits 16-21) */
#define SPRITE_SLOT_RANDOM 0x80000000
#define SPRITE_SLOT_AFTER 0x40000000
#define SPRITE_SLOT_BEFORE 0x20000000

/* JFG: a sprite slot definition of an object header (12 bytes) */
typedef struct SpriteSlotDef {
    /* 0x00 */ u16 spriteID;
    /* 0x02 */ s8 unk2;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 size; // the scale times 500
    /* 0x06 */ u8 pad6[2];
    /* 0x08 */ u32 flags;
} SpriteSlotDef;

Object *obj_spawn_attachment(s32 type);
void try_free_object_header(s32 index);
s32 rand_range(s32 min, s32 max);

/* JFG: create the object's child objects and load its sprite slots (picking each slot's first
   frame); if anything failed, free what was made and return 1. The slot's flags are read back
   from the slot after its other fields are stored (that's what puts index and amount in
   registers before the tests). */
s32 func_80006F2C(Object *obj) {
    ObjectHeader *header;
    ObjectUnk60 *children;
    ObjectSpriteSlot *slot;
    s32 failed;
    s32 i;
    Object *child;
    SpriteSlotDef *def;
    s32 index;
    s32 amount;
    s32 numFrames;

    header = obj->header;
    children = NULL;
    slot = NULL;
    failed = FALSE;
    if (header->numChildren > 0 && header->numChildren < 10) {
        i = 0;
        children = obj->unk60;
        children->count = header->numChildren;
        for (; i < children->count; i++) {
            child = obj_spawn_attachment(((s32 *) obj->header->unk34)[i]);
            if (child != NULL) {
                child->trans.scale *= obj->trans.scale;
            }
            children->children[i] = child;
            if (child == NULL) {
                failed = TRUE;
            }
        }
        children->unk2C = obj->header->unk38;
        header = obj->header;
    }
    obj->numSpriteSlots = header->numSpriteSlots;
    if (obj->numSpriteSlots > 0 && header->numSpriteSlots < 10) {
        slot = obj->spriteSlots;
        def = (SpriteSlotDef *) header->unk3C;
        for (i = 0; i < obj->numSpriteSlots; i++) {
            slot->sprite = tex_load_sprite(def->spriteID, 1);
            slot->unk4 = def->unk2;
            slot->flags = def->flags;
            slot->scale = (def->size / 500.0f) * obj->trans.scale;
            slot->unk5 = def->unk3;
            index = (slot->flags >> 22) & 0x3F;
            amount = (slot->flags >> 16) & 0x3F;
            numFrames = slot->sprite[0];
            if (slot->flags & SPRITE_SLOT_RANDOM) {
                slot->frame = rand_range(0, numFrames);
            } else if (slot->flags & SPRITE_SLOT_AFTER) {
                slot->frame = obj->spriteSlots[index].frame + amount;
            } else if (slot->flags & SPRITE_SLOT_BEFORE) {
                slot->frame = obj->spriteSlots[index].frame - amount;
            }
            def++;
            if (numFrames < slot->frame) {
                slot->frame -= numFrames;
            } else if (slot->frame < 0.0f) {
                slot->frame += numFrames;
            }
            if (slot->sprite == NULL) {
                failed = TRUE;
            }
            slot++;
        }
    }
    if (failed) {
        if (children != NULL) {
            for (i = 0; i < children->count; i++) {
                child = children->children[i];
                if (child != NULL) {
                    obj_free_assets(child, child->header->numAttachments, child->header->unk1E);
                    try_free_object_header(child->headerIndex);
                    mempool_free(child);
                }
            }
            children->unk2C = 0;
        }
        if (slot != NULL) {
            slot = obj->spriteSlots;
            for (i = 0; i < obj->numSpriteSlots; i++) {
                // JFG: every pass frees slot 0 (the slot pointer never advances)
                if (slot->sprite != NULL) {
                    sprite_free(slot->sprite);
                    slot->sprite = NULL;
                }
            }
        }
    }
    return failed;
}

/* DKR include/structs.h, reduced (Size: 0x24 bytes) */
typedef struct ParticleEmitter {
    /* 0x00 */ u8 pad0[0x24];
} ParticleEmitter;

void emitter_init(ParticleEmitter *emitter, s32 behaviourID, s32 particleID);
void emitter_init_with_pos(ParticleEmitter *emitter, s32 behaviourID, s32 particleID, s16 posX, s16 posY, s16 posZ);
void emitter_init_at_origin(ParticleEmitter *emitter, s32 behaviourID, s32 particleID, s32 arg3);

/**
 * JFG: a third kind of entry (0xFFFE....) goes to emitter_init_at_origin.
 * DKR: obj_init_emitter (JFG walks the entries with a copy of the pointer, in a guarded do-while)
 */
s32 func_800072B4(Object *obj, ParticleEmitter *emitter) {
    ObjHeaderParticleEntry *particleDataEntry;
    s32 i;
    ObjHeaderParticleEntry *entry;

    obj->particleEmitter = emitter;
    particleDataEntry = obj->header->objectParticles;
    i = 0;
    if (obj->header->particleCount > 0) {
        entry = particleDataEntry;
        do {
            if ((entry->upper & 0xFFFF0000) == 0xFFFF0000) {
                emitter_init(&obj->particleEmitter[i], (entry->upper >> 8) & 0xFF, entry->upper & 0xFF);
            } else if ((entry->upper & 0xFFFF0000) == 0xFFFE0000) {
                emitter_init_at_origin(&obj->particleEmitter[i], (entry->upper >> 8) & 0xFF, entry->upper & 0xFF,
                                       entry->lower & 0xFF);
            } else {
                emitter_init_with_pos(&obj->particleEmitter[i], (entry->upper >> 0x18) & 0xFF,
                                      (entry->upper >> 0x10) & 0xFF, entry->upper & 0xFFFF,
                                      (entry->lower >> 0x10) & 0xFFFF, entry->lower & 0xFFFF);
            }
            i++;
            entry++;
        } while (i < obj->header->particleCount);
    }
    return ((obj->header->particleCount * sizeof(ParticleEmitter)) + 3) & ~3;
}

/* JFG: attach a block to the object, mark it, and return a size. */
s32 func_8000740C(Object *obj, u8 *arg1) {
    obj->unk7C = arg1;
    *arg1 = 2;
    return 0x28;
}

extern u8 D_800A4FC4;
extern void * N64P D_800F2CA0;
void *load_texture(s32 id);

/* JFG: set up the object's sprite block from its header and load its texture; returns the block's size (0 on failure). */
s32 obj_sprite_init(Object *obj, ObjectSprite *sprite) {
    ObjectHeader *header;
    UNUSED s32 pad;
    s32 size;

    header = obj->header;
    obj->sprite = sprite;
    sprite->unk0 = header->unk54;
    sprite->unkC = header->unk61;
    sprite->unkD = header->unk62;
    sprite->unkE = header->unk63;
    sprite->unkF = 0;
    sprite->unk8 = 0;
    sprite->unkA = header->unk66;
    sprite->unk1C = 0;
    size = 0x20;
    if (D_800A4FC4 == 0) {
        if (sprite->unkC & 8) {
            sprite->unk1C = (((s32) sprite + 0x20) & ~3) + 4;
            size = sprite->unk1C - (s32) sprite + 0xBC;
        } else if (sprite->unkC & 0x10) {
            sprite->unk1C = (((s32) sprite + 0x20) & ~3) + 4;
            size = sprite->unk1C - (s32) sprite + 0x38;
        }
    } else {
        sprite->unkC = 5;
        sprite->unkD = 1;
    }
    sprite->texture = load_texture(header->unk64);
    if (sprite->texture == NULL) {
        return 0;
    }
    D_800F2CA0 = sprite->texture;
    return (size & ~3) + 4;
}

/* JFG: a texture of an object model, reduced */
typedef struct ModelTexture {
    /* 0x00 */ u8 width;
    /* 0x01 */ u8 height;
    /* 0x02 */ u8 pad2[0x12 - 2];
    /* 0x12 */ u16 numOfTextures;
    /* 0x14 */ u8 pad14[2];
    /* 0x16 */ s16 frameSize;
    /* 0x18 */ u8 loops;
} ModelTexture;

typedef struct ModelTextureEntry {
    /* 0x00 */ ModelTexture * N64P texture;
    /* 0x04 */ u8 pad4[4];
} ModelTextureEntry;

/* DKR include/structs.h TriangleBatchInfo, reduced (Size 0x10) */
typedef struct ModelBatch {
    /* 0x00 */ u8 textureIndex;
    /* 0x01 */ u8 pad1[7];
    /* 0x08 */ s16 facesOffset;
    /* 0x0A */ u8 padA[6];
} ModelBatch;

/* JFG: a point of an object model (12 bytes) */
typedef struct ModelPoint {
    /* 0x00 */ u16 unk0;
    /* 0x02 */ s8 unk2;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ u16 unk4;
    /* 0x06 */ u16 unk6;
    /* 0x08 */ f32 size;
} ModelPoint;

typedef struct ObjectModel53 {
    /* 0x00 */ u8 pad0[0x10];
    /* 0x10 */ u8 numberOfTextures;
    /* 0x11 */ u8 hasTexAnims;
    /* 0x12 */ u8 pad12[0x16 - 0x12];
    /* 0x16 */ s16 numberOfBatches;
    /* 0x18 */ ModelTextureEntry * N64P textures;
    /* 0x1C */ u8 pad1C[0x20 - 0x1C];
    /* 0x20 */ Triangle * N64P triangles;
    /* 0x24 */ ModelBatch * N64P batches;
    /* 0x28 */ u8 pad28[0x2C - 0x28];
    /* 0x2C */ u8 numTexAnims;
    /* 0x2D */ u8 unk2D; // JFG: sizes an object's property data (0x28 bytes each)
    /* 0x2E */ u8 pad2E;
    /* 0x2F */ u8 numPoints;
    /* 0x30 */ u16 (* N64P unk30)[2]; // JFG: per point, [1] is its joint index
    /* 0x34 */ u8 pad34[0x38 - 0x34];
    /* 0x38 */ ModelPoint * N64P points;
    /* 0x3C */ u8 pad3C[0x4E - 0x3C];
    /* 0x4E */ s8 numAnims;
    /* 0x4F */ u8 pad4F;
    /* 0x50 */ s8 * N64P * N64P anims;
    /* 0x54 */ u8 pad54[0x5C - 0x54];
    /* 0x5C */ s16 * N64P animIds;
    /* 0x60 */ u8 pad60[0x64 - 0x60];
    /* 0x64 */ u8 unk64; // nonzero: animated another way
    /* 0x65 */ u8 pad65[0x74 - 0x65];
    /* 0x74 */ Gfx * N64P dl;
    /* 0x78 */ Gfx * N64P dlTransparent;
    /* 0x7C */ s32 lastPart; // JFG: nonzero: the model is drawn as parts 0 to lastPart (func_8000CC64)
    /* 0x80 */ u8 pad80[0x84 - 0x80];
    /* 0x84 */ Gfx * N64P * N64P parts;
} ObjectModel53;

/* JFG: set up the object's point states (one per model point, 40 more for type 0xE6) after the
   block's 0x44-byte head; returns the size used.
   b first holds the attachment the model is read from, then the block: the ROM keeps both in one register. n is the
   block's count, read back after the store; each loop is a do-while behind a test of n and reads the count again at
   its end. The points pointer is read back from the block too. */
s32 func_80007528(Object *obj, ObjectPoints *block, s32 type) {
    s32 size;
    ObjectModel53 *model;
    ObjectPoint *points;
    s32 i;
    ObjectPoints *b;
    s32 n;

    obj->unk4C = block;
    size = 0x44;
    if (obj->header->unk1E == 0) {
        b = (ObjectPoints *) obj->attachments[0];
        model = ((ObjectAttachment *) b)->model;
        b = block;
        if (model->numPoints > 0) {
            b->count = model->numPoints;
            b->points = (ObjectPoint *) ((u8 *) block + size);
            n = b->count;
            size = n * 0x34 + 0x44;
            points = b->points;
            i = 0;
            if (n > 0) {
                do {
                    points[i].unk0 = 0;
                    points[i].unk2 = 0;
                    points[i].unk4 = 0;
                    points[i].unk6 = model->points[i].unk0;
                    points[i].unk8 = model->points[i].unk2;
                    points[i].unk9 = model->points[i].unk3;
                    points[i].unkA = 0;
                    points[i].unk24 = model->points[i].size * obj->trans.scale;
                    points[i].unk28 = model->points[i].size * obj->trans.scale;
                    points[i].unk2E = model->points[i].unk4;
                    points[i].unk2F = model->points[i].unk6;
                    points[i].unk30_7 = 1;
                    points[i].unk2C = 0;
                    points[i].unk30_6 = 0;
                } while (++i < b->count);
            }
        }
    }
    if (type == 0xE6) {
        b = obj->unk4C;
        b->count = 40;
        b->points = (ObjectPoint *) ((u8 *) block + size);
        n = b->count;
        size += n * 0x34;
        points = b->points;
        i = 0;
        if (n > 0) {
            do {
                points[i].unk0 = 0;
                points[i].unk2 = 0;
                points[i].unk4 = 0;
                points[i].unk6 = 0;
                points[i].unk30_7 = 1;
                points[i].unk8 = -1;
                points[i].unk9 = i;
                points[i].unkA = 0;
                points[i].unk24 = 40.0f;
                points[i].unk28 = 40.0f;
                points[i].unk2E = 100;
                points[i].unk2F = 0;
                points[i].unk2C = 0;
                points[i].unk30_6 = 0;
            } while (++i < b->count);
        }
    }
    return size;
}

/* JFG: attach a block to the object and return a size. */
s32 func_80007730(Object *obj, ObjectUnk5C *arg1) {
    obj->unk5C = arg1;
    return 0x13C;
}

/* JFG: set a word of the object's block and return a size. */
s32 func_8000773C(Object *obj, s32 arg1) {
    ObjectUnk5C *block = obj->unk5C;
    block->unk134 = arg1;
    return 0x11C;
}

extern s32 D_800F2C78;     // JFG: the number of object types
extern Object * N64P D_800F2C64; // JFG: the buffer an attachment object is built in
extern s32 D_800F2C68;     // JFG: its size in bytes
s32 obj_type_model_flags(s32 id);
void *mempool_alloc(s32 size, u32 colourTag);

/**
 * Attempts to spawn an attachment object.
 * JFG: built in a scratch buffer (cleared first), then copied into an allocation of its size
 * rounded up to 16; the models get flags from obj_type_model_flags.
 * DKR: obj_spawn_attachment
 */
Object *obj_spawn_attachment(s32 objID) {
    ObjectHeader *header;
    Object *obj;
    s32 modelFlags;
    s32 i;
    u8 *end;
    s32 failed;
    s32 size;
    s8 numModels;
    s8 modelType;
    s32 *p;
    Object *result;
    s32 *src;

    if (objID >= D_800F2C78) {
        objID = 0;
    }
    header = load_object_header(objID);
    if (header == NULL) {
        return NULL;
    }
    size = header->numAttachments * 4 + 0xB4;
    end = (u8 *) D_800F2C64 + size;
    i = D_800F2C68 >> 2;
    obj = D_800F2C64;
    p = (s32 *) obj;
    while (i--) {
        *p++ = 0;
    }
    obj->header = header;
    obj->trans.flags = 2;
    obj->headerIndex = objID;
    obj->unk4A = objID;
    obj->trans.scale = header->scale;
    obj->trans.flags |= header->flags & 0x20C;
    modelFlags = obj_type_model_flags(header->unk1C) & 7;
    numModels = obj->header->numAttachments;
    modelType = obj->header->unk1E;
    obj->attachments = (ObjectAttachment **) ((u8 *) obj + 0xB4);
    i = 0;
    failed = FALSE;
    for (; i < numModels; i++) {
        if (modelType == 0) {
            obj->attachments[i] = object_model_init(((s32 *) obj->header->unk30)[i], modelFlags);
        } else {
            obj->attachments[i] = tex_load_sprite(((s32 *) obj->header->unk30)[i], 10);
        }
        if (obj->attachments[i] == NULL) {
            failed = TRUE;
        }
    }
    if (!failed) {
        size = end - (u8 *) obj;
        if (size & 0xF) {
            size = (size + 0xF) & ~0xF;
        }
        result = mempool_alloc(size, 0xFFFF);
        if (result != NULL) {
            src = (s32 *) D_800F2C64;
            p = (s32 *) result;
            i = size >> 2;
            while (i--) {
                *p++ = *src++;
            }
            result->attachments = (ObjectAttachment **) ((u8 *) result + 0xB4);
        } else {
            failed = TRUE;
        }
    }
    if (failed) {
        obj_free_assets(obj, numModels, modelType);
        try_free_object_header(objID);
        result = NULL;
    }
    return result;
}

extern Object * N64P * N64P gParticlePtrList;
extern s32 gFreeListCount;
extern s32 gFreedObjectIds[16];
extern u8 gFreedObjectIdIndex;
void chain_object_unlink_from_players(Object *obj);

/**
 * Adds the object to the free list.
 * This object will be deallocated on the next update cycle.
 * JFG: only once per object; keeps a ring of the last 16 freed objects' IDs.
 * Official Name: objFreeObject
 */
void free_object(Object *object) {
    if (object->freed == FALSE) {
        gParticlePtrList[gFreeListCount] = object;
        gFreeListCount++;
        object->freed = TRUE;
        chain_object_unlink_from_players(object);
        gFreedObjectIds[gFreedObjectIdIndex] = (object->behaviorId << 16) | object->unk4A;
        gFreedObjectIdIndex++;
        gFreedObjectIdIndex &= 0xF;
    }
}

/**
 * Take every object on the free list out of the object list (or else the second list) and destroy it.
 * JFG: the second list, and the search stops at the object found.
 * DKR: gParticlePtrList_flush
 */
void gParticlePtrList_flush(void) {
    s32 j, i, k, search_indx;
    Object *searchObj;

    D_800F2CC4 = 0;
    for (i = 0; i < gFreeListCount; i++) {
        search_indx = -1;
        searchObj = gParticlePtrList[i];
        for (j = 0; j < gObjectCount; j++) {
            if (searchObj == gObjPtrList[j]) {
                search_indx = j;
                if (j < D_800F2CC2) {
                    D_800F2CC2--;
                }
                gObjectCount--;
                for (k = j; k < gObjectCount; k++) {
                    gObjPtrList[k] = gObjPtrList[k + 1];
                }
                func_80007C68(searchObj, 0);
                j = gObjectCount;
            }
        }
        if (search_indx == -1) {
            for (j = 0; j < D_800F2CB8; j++) {
                if (searchObj == D_800F2CB4[j]) {
                    D_800F2CB8--;
                    for (k = j; k < D_800F2CB8; k++) {
                        D_800F2CB4[k] = D_800F2CB4[k + 1];
                    }
                    func_80007C68(searchObj, 0);
                    j = D_800F2CB8;
                }
            }
        }
    }
    gFreeListCount = 0;
}

/* JFG: what obj_destroy frees in the objects' state blocks (obj->racer), by kind; offsets only */
typedef struct ObjState53 {
    /* 0x000 */ void * N64P unk0;
    /* 0x004 */ void * N64P unk4;
    /* 0x008 */ void * N64P unk8;
    /* 0x00C */ void * N64P unkC;
    /* 0x010 */ void * N64P unk10;
    /* 0x014 */ void * N64P unk14;
    /* 0x018 */ u8 pad18[0x1C - 0x18];
    /* 0x01C */ void * N64P unk1C;
    /* 0x020 */ void * N64P unk20;
    /* 0x024 */ struct Object * N64P unk24;
    /* 0x028 */ struct Object * N64P unk28;
    /* 0x02C */ void * N64P unk2C;
    /* 0x030 */ u8 pad30[0x50 - 0x30];
    /* 0x050 */ struct Object * N64P unk50;
    /* 0x054 */ u8 pad54[0x58 - 0x54];
    /* 0x058 */ struct Object * N64P unk58;
    /* 0x05C */ u8 pad5C[0x74 - 0x5C];
    /* 0x074 */ void * N64P unk74;
    /* 0x078 */ void * N64P unk78;
    /* 0x07C */ void * N64P unk7C;
    /* 0x080 */ void * N64P unk80;
    /* 0x084 */ void * N64P unk84;
    /* 0x088 */ u8 pad88[0x90 - 0x88];
    /* 0x090 */ void * N64P unk90;
    /* 0x094 */ u8 pad94[0xA8 - 0x94];
    /* 0x0A8 */ struct Object * N64P unkA8;
    /* 0x0AC */ u8 padAC[0xB0 - 0xAC];
    /* 0x0B0 */ void * N64P unkB0;
    /* 0x0B4 */ struct Object * N64P unkB4;
    /* 0x0B8 */ void * N64P unkB8;
    /* 0x0BC */ void * N64P unkBC;
    /* 0x0C0 */ void * N64P unkC0;
    /* 0x0C4 */ void * N64P unkC4;
    /* 0x0C8 */ void * N64P unkC8;
    /* 0x0CC */ void * N64P unkCC;
    /* 0x0D0 */ void * N64P unkD0;
    /* 0x0D4 */ void * N64P unkD4;
    /* 0x0D8 */ void * N64P unkD8;
    /* 0x0DC */ u8 padDC[0xE8 - 0xDC];
    /* 0x0E8 */ void * N64P unkE8;
    /* 0x0EC */ void * N64P unkEC;
    /* 0x0F0 */ void * N64P unkF0;
    /* 0x0F4 */ u8 padF4[0xFD - 0xF4];
    /* 0x0FD */ u8 unkFD;
    /* 0x0FE */ u8 padFE[0x100 - 0xFE];
    /* 0x100 */ struct Object * N64P unk100;
    /* 0x104 */ u8 pad104[0x190 - 0x104];
    /* 0x190 */ void * N64P unk190;
    /* 0x194 */ u8 pad194[0x4F8 - 0x194];
    /* 0x4F8 */ void * N64P unk4F8[3];
    /* 0x504 */ void * N64P unk504;
    /* 0x508 */ u8 pad508[0x550 - 0x508];
    /* 0x550 */ void * N64P unk550;
    /* 0x554 */ void * N64P unk554;
    /* 0x558 */ void * N64P unk558;
    /* 0x55C */ struct Object * N64P unk55C;
    /* 0x560 */ struct Object * N64P unk560;
    /* 0x564 */ u8 pad564[0x598 - 0x564];
    /* 0x598 */ void * N64P effects[4];
    /* 0x5A8 */ u8 pad5A8[0x5BC - 0x5A8];
    /* 0x5BC */ struct Object * N64P unk5BC;
    /* 0x5C0 */ u8 pad5C0[0x5D0 - 0x5C0];
    /* 0x5D0 */ void * N64P unk5D0;
    /* 0x5D4 */ void * N64P unk5D4;
    /* 0x5D8 */ void * N64P unk5D8;
    /* 0x5DC */ void * N64P unk5DC;
    /* 0x5E0 */ void * N64P unk5E0;
    /* 0x5E4 */ void * N64P unk5E4;
    /* 0x5E8 */ void * N64P unk5E8;
    /* 0x5EC */ u8 pad5EC[0x6E8 - 0x5EC];
    /* 0x6E8 */ void * N64P unk6E8;
    /* 0x6EC */ u8 pad6EC[0xF30 - 0x6EC];
    /* 0xF30 */ void * N64P unkF30[4];
    /* 0xF40 */ u8 padF40[0xFC4 - 0xF40];
    /* 0xFC4 */ void * N64P unkFC4;
} ObjState53;

/* JFG: a state block that starts with a count (kind 23) or an argument byte (kind 18) */
typedef struct ObjStateCount53 {
    /* 0x00 */ u8 count;
} ObjStateCount53;

/* JFG: a state block's kind (kind 24's linked object) */
typedef struct ObjStateKind53 {
    /* 0x00 */ u8 pad0[0x2C];
    /* 0x2C */ u16 kind;
} ObjStateKind53;

#define OBJ_STATE53(obj) ((ObjState53 *) (obj)->racer)

extern s16 D_80104702;
extern s16 D_80104704;
extern s16 D_801046FC;
extern u8 D_800FD7A8[]; /* the CIC answer copy (module 45); +4/+5 = DB 4F */
extern u8 D_800A0978;
extern s32 D_800F2EE0[16];
void obj_unlink_dependants(Object *obj);
s32 runlink_module_loaded(s32 module);
void free_3d_model(void *model);
void sprite_free(void *sprite);
void tex_free(void *tex);
void try_free_object_header(s32 index);
void obj_disable_all_emitters(Object *obj);
void light_remove(void *light);
void corona_free(void *corona);
void players_forget_object(s32 obj);
void input_player_enable(s32 player);
void track_light_off(f32 *light);
void zone_list_remove(s32 obj);
void view_override_remove(ObjectTransform *trans);
void entry_list_remove(s32 entry);
void audspat_point_stop(void *handle);
void sound_stop(void *soundHandle);
s32 func_800229B8(void *light);
void obj_state_buffers_free(Object *obj);
void anim_obj_list_remove(void *obj);
void effect_texture_pair_free(void **cone);
void ripple_quad_free(u8 *ripple);
void particles_offset_by_position(Object *obj);

#ifdef NON_MATCHING
/**
 * Destroy an object: the crash-screen trace and the freed-object ring, the companion's and the players' links
 * to it, its child objects, sprite slots, emitters, lights and coronas, then what its behaviour holds (two
 * switches, as in DKR; most cases free a light, corona, sound, texture or child object, some go to a module
 * through the trap), the racer's sounds, lights, objects and effects, the sprite and its texture, the ripple,
 * the sound source, the particles, the models, the header and the object itself.
 * NON_MATCHING: 1216 of 1218 words, the ROM's frame and code shape everywhere; the saved registers differ: the
 * ROM keeps the state pointer of most cases (and the companion's) in s0 and that of kinds 23, 82, 88 and the
 * racer in s2 with seven saved registers, ours needs an eighth (s7); a separate variable for those four
 * spills, one state variable per case gives the ROM's registers in places but not all; the ROM also sets
 * j = 0 once before the second switch (the final model loops start from it).
 * Kind 24 compares obj->setupEntrance with obj itself (as the ROM does); 0x88 holds a pointer for some kinds.
 * DKR: obj_destroy
 */
void func_80007C68(Object *obj, UNUSED s32 arg1) {
    Object *tempObj;
    ObjState53 *state;
    Object *next;
    Object **list;
    s32 numberOfModelIds;
    s32 i;
    s32 j;
    s32 modelType;
    s32 n;

    D_800A333C = 2;
    D_800A3348 = 1;
    D_800A3340 = obj;
    D_800A3344 = obj->header->name;
    D_800F2EE0[D_800A0978] = (obj->behaviorId << 16) | obj->unk4A;
    D_800A0978++;
    D_800A0978 &= 0xF;
    if (D_800F2D14 != 0) {
        state = OBJ_STATE53((Object *) D_800F2D14);
        if (state != NULL && obj == state->unk50) {
            state->unk50 = NULL;
        }
    }
    chain_object_unlink_from_players(obj);
    if (*(u8 *) ((u32) D_800FD7A8 + 5) == 0x4F) {
        obj_unlink_dependants(obj);
    }
    if (runlink_module_loaded(3)) {
        func_80054530(obj);
    }
    if (obj->unk60 != NULL) {
        for (i = 0; i < obj->unk60->count; i++) {
            tempObj = obj->unk60->children[i];
            numberOfModelIds = tempObj->header->numAttachments;
            modelType = tempObj->header->unk1E;
            if (modelType == 0) {
                for (j = 0; j < numberOfModelIds; j++) {
                    free_3d_model(tempObj->attachments[j]);
                }
            } else {
                for (j = 0; j < numberOfModelIds; j++) {
                    sprite_free(tempObj->attachments[j]);
                }
            }
            try_free_object_header(tempObj->headerIndex);
            mempool_free(tempObj);
        }
    }
    if (obj->spriteSlots != NULL) {
        for (i = 0; i < obj->numSpriteSlots; i++) {
            sprite_free(obj->spriteSlots[i].sprite);
        }
    }
    obj_disable_all_emitters(obj);
    if (obj->unk74 != NULL) {
        for (i = 0; i < obj->header->unk25; i++) {
            light_remove(((void **) obj->unk74)[i]);
        }
    }
    if (obj->unk78 != NULL) {
        for (i = 0; i < obj->header->unk26; i++) {
            corona_free(((void **) obj->unk78)[i]);
        }
    }
    if (obj->header->flags & 0x40) {
        players_forget_object((s32) obj);
    }
    switch (obj->behaviorId) {
        case 128:
            D_80104702 = 0xFF;
            D_80104704 = D_80104702;
            D_801046FC = 0;
            break;
        case 100:
            input_player_enable(0);
            break;
        case 136:
            if (OBJ_STATE53(obj)->unk10 != NULL) {
                free_object(OBJ_STATE53(obj)->unk10);
            }
            break;
        case 133:
            func_80054530(obj);
            break;
        case 132:
            state = OBJ_STATE53(obj);
            if (state->unk20 != NULL) {
                light_remove(state->unk20);
            }
            if (state->unk2C != NULL) {
                track_light_off(state->unk2C);
            }
            break;
        case 19:
            zone_list_remove((s32) obj);
            break;
        case 56:
            if (OBJ_STATE53(obj)->unk0 != NULL) {
                light_remove(OBJ_STATE53(obj)->unk0);
            }
            if (OBJ_STATE53(obj)->unk4 != NULL) {
                corona_free(OBJ_STATE53(obj)->unk4);
            }
            break;
        case 83:
            if (OBJ_STATE53(obj)->unk8 != NULL) {
                light_remove(OBJ_STATE53(obj)->unk8);
            }
            break;
        case 69:
            if (OBJ_STATE53(obj)->unk0 != NULL) {
                free_object(OBJ_STATE53(obj)->unk0);
            }
            break;
        case 17:
            view_override_remove(&obj->trans);
            break;
        case 18:
            func_80054530(((ObjStateCount53 *) obj->racer)->count);
            break;
        case 1:
        case 50:
            i = gObjectCount;
            list = gObjPtrList;
            while (i--) {
                tempObj = *list++;
                if (tempObj->behaviorId == 0x16) {
                    if (obj == OBJ_STATE53(tempObj)->unk100) {
                        OBJ_STATE53(tempObj)->unk100 = NULL;
                        OBJ_STATE53(tempObj)->unkFD = 1;
                    }
                } else if (tempObj->behaviorId == 0x14) {
                    if (obj == OBJ_STATE53(tempObj)->unk8) {
                        OBJ_STATE53(tempObj)->unk8 = NULL;
                    }
                }
            }
            break;
        case 77:
            i = gObjectCount;
            list = gObjPtrList;
            while (i--) {
                tempObj = *list++;
                if (tempObj->behaviorId == 0x14) {
                    if (obj == OBJ_STATE53(tempObj)->unkC) {
                        OBJ_STATE53(tempObj)->unkC = NULL;
                    }
                }
            }
            break;
        case 166:
        case 167:
            entry_list_remove((s32) obj);
        case 155:
            i = gObjectCount;
            list = gObjPtrList;
            while (i--) {
                tempObj = *list++;
                if (tempObj->behaviorId == 0x14) {
                    if (obj == OBJ_STATE53(tempObj)->unk10) {
                        OBJ_STATE53(tempObj)->unk10 = NULL;
                    }
                }
            }
            break;
        case 30:
            light_remove(obj->racer);
            break;
        case 16:
            if (obj->racer != NULL) {
                mempool_free(obj->racer);
            }
            break;
        case 12:
            if (obj->setupIndex != 0) {
                corona_free((void *) obj->setupIndex);
            }
            break;
        case 23:
            state = OBJ_STATE53(obj);
            tempObj = state->unk58;
            n = ((ObjStateCount53 *) state)->count;
            if (tempObj != NULL && n > 0) {
                while (n--) {
                    if (tempObj == NULL) {
                        break;
                    }
                    next = OBJ_STATE53(tempObj)->unk28;
                    free_object(tempObj);
                    tempObj = next;
                }
            }
            if (state->unk84 != NULL) {
                audspat_point_stop(state->unk84);
            }
            break;
        case 24:
            state = OBJ_STATE53(obj);
            if (state->unkB4 != NULL) {
                free_object(state->unkB4);
            }
            func_80054530(obj);
            if (state->unkB8 != NULL) {
                audspat_point_stop(state->unkB8);
            }
            if (state->unkBC != NULL) {
                audspat_point_stop(state->unkBC);
            }
            if (state->unkC0 != NULL) {
                track_light_off(state->unkC0);
                state->unkC0 = NULL;
            }
            if (state->unkC4 != NULL) {
                light_remove(state->unkC4);
                state->unkC4 = NULL;
            }
            if (state->unkB0 != NULL) {
                mempool_free(state->unkB0);
            }
            if (state->unk24 != NULL && ((ObjStateKind53 *) state->unk24->racer)->kind == 0x70) {
                if (state->unkA8 != NULL) {
                    free_object(state->unkA8);
                }
            }
            i = gObjectCount;
            list = gObjPtrList;
            while (i--) {
                tempObj = *list++;
                if (tempObj->unk4A == 0x1B2) {
                    if ((s32) obj == obj->setupEntrance) {
                        obj->setupEntrance = 0;
                    }
                }
            }
            break;
        case 65:
            func_800229B8(obj->racer);
            break;
        case 36:
            func_80054530(obj);
            break;
        case 64:
            obj_state_buffers_free(obj);
            break;
        case 76:
            if (OBJ_STATE53(obj)->unk14 != NULL) {
                free_object(OBJ_STATE53(obj)->unk14);
            }
            break;
        case 78:
            if (OBJ_STATE53(obj)->unk14 != NULL) {
                mempool_free(OBJ_STATE53(obj)->unk14);
            }
            break;
        case 82:
            state = OBJ_STATE53(obj);
            for (i = 0; i < 3; i++) {
                light_remove(state->unk4F8[i]);
            }
            if (state->unk504 != NULL) {
                audspat_point_stop(state->unk504);
            }
            break;
        case 89:
            state = OBJ_STATE53(obj);
            if (state->unk8 != NULL) {
                light_remove(state->unk8);
            }
            if (state->unk4 != NULL) {
                track_light_off(state->unk4);
            }
            break;
        case 88:
            state = OBJ_STATE53(obj);
            for (i = 0; i < 4; i++) {
                light_remove(state->unkF30[i]);
            }
            if (state->unkFC4 != NULL) {
                sound_stop(state->unkFC4);
            }
            break;
        case 157:
            if (OBJ_STATE53(obj)->unk90 != NULL) {
                audspat_point_stop(OBJ_STATE53(obj)->unk90);
            }
            break;
        case 40:
            if (OBJ_STATE53(obj)->unk190 != NULL) {
                tex_free(OBJ_STATE53(obj)->unk190);
            }
            break;
        case 41:
            if (OBJ_STATE53(obj)->unk6E8 != NULL) {
                tex_free(OBJ_STATE53(obj)->unk6E8);
            }
            break;
        case 98:
            if (obj->setupIndex != 0) {
                free_object((Object *) obj->setupIndex);
            }
            break;
        case 95:
        case 150:
            func_80054530(obj);
            break;
        case 114:
            state = OBJ_STATE53(obj);
            if (state->unk0 != NULL) {
                mempool_free(state->unk0);
            }
            if (state->unk4 != NULL) {
                mempool_free(state->unk4);
            }
            break;
        case 127:
            if (OBJ_STATE53(obj)->unk4 != NULL) {
                mempool_free(OBJ_STATE53(obj)->unk4);
            }
            break;
        case 108:
            func_80054530(obj);
            break;
        case 169:
            func_80054530(obj);
            break;
        case 99:
            if (OBJ_STATE53(obj)->unk0 != NULL) {
                audspat_point_stop(OBJ_STATE53(obj)->unk0);
            }
            break;
        case 51:
            anim_obj_list_remove(obj);
            break;
    }
    switch (obj->behaviorId) {
        case 46:
        case 47:
        case 48:
        case 49:
        case 50:
        case 51:
        case 147:
            if (obj->setupIndex != 0) {
                audspat_point_stop((void *) obj->setupIndex);
            }
            break;
        case 55:
            if (OBJ_STATE53(obj)->unk4 != NULL) {
                audspat_point_stop(OBJ_STATE53(obj)->unk4);
            }
            break;
        case 72:
            func_80054530(obj);
            break;
        case 70:
            func_80054530(obj);
            break;
        case 92:
            func_80054530(obj);
            break;
        case 105:
            if (OBJ_STATE53(obj)->unkC != NULL) {
                audspat_point_stop(OBJ_STATE53(obj)->unkC);
            }
            break;
        case 139:
            if (OBJ_STATE53(obj)->unk0 != NULL) {
                audspat_point_stop(OBJ_STATE53(obj)->unk0);
            }
            break;
        case 93:
            func_80054530(obj);
            break;
        case 2:
            state = OBJ_STATE53(obj);
            if (state->unk78 != NULL) {
                sound_stop(state->unk78);
            }
            if (state->unk74 != NULL) {
                sound_stop(state->unk74);
            }
            if (state->unk7C != NULL) {
                sound_stop(state->unk7C);
            }
            if (state->unk80 != NULL) {
                sound_stop(state->unk80);
            }
            break;
        case 90:
            if (OBJ_STATE53(obj)->unk2C != NULL) {
                audspat_point_stop(OBJ_STATE53(obj)->unk2C);
            }
            break;
        case 124:
            if (OBJ_STATE53(obj)->unk10 != NULL) {
                audspat_point_stop(OBJ_STATE53(obj)->unk10);
            }
            break;
        case 7:
            state = OBJ_STATE53(obj);
            if (state->unk8 != NULL) {
                audspat_point_stop(state->unk8);
            }
            if (state->unkC != NULL) {
                audspat_point_stop(state->unkC);
            }
            break;
        case 125:
            if (OBJ_STATE53(obj)->unk1C != NULL) {
                sound_stop(OBJ_STATE53(obj)->unk1C);
            }
            break;
    }
    if (obj->behaviorId == BHV_RACER) {
        state = OBJ_STATE53(obj);
        if (state->unkC4 != NULL) {
            sound_stop(state->unkC4);
        }
        if (state->unkD0 != NULL) {
            sound_stop(state->unkD0);
        }
        if (state->unkC8 != NULL) {
            sound_stop(state->unkC8);
        }
        if (state->unkCC != NULL) {
            sound_stop(state->unkCC);
        }
        if (state->unkD4 != NULL) {
            sound_stop(state->unkD4);
        }
        if (state->unkD8 != NULL) {
            sound_stop(state->unkD8);
        }
        if (state->unkBC != NULL) {
            audspat_point_stop(state->unkBC);
        }
        if (state->unkF0 != NULL) {
            audspat_point_stop(state->unkF0);
        }
        if (state->unkE8 != NULL) {
            audspat_point_stop(state->unkE8);
        }
        if (state->unkEC != NULL) {
            audspat_point_stop(state->unkEC);
        }
        if (state->unkC0 != NULL) {
            sound_stop(state->unkC0);
        }
        if (state->unk5D4 != NULL) {
            sound_stop(state->unk5D4);
        }
        if (state->unk5D0 != NULL) {
            sound_stop(state->unk5D0);
        }
        if (state->unk5D8 != NULL) {
            sound_stop(state->unk5D8);
        }
        if (state->unk5DC != NULL) {
            sound_stop(state->unk5DC);
        }
        if (state->unk5E0 != NULL) {
            audspat_point_stop(state->unk5E0);
        }
        if (state->unk5E4 != NULL) {
            audspat_point_stop(state->unk5E4);
        }
        if (state->unk5E8 != NULL) {
            audspat_point_stop(state->unk5E8);
        }
        if (state->unk550 != NULL) {
            func_80054530(state->unk550);
        }
        if (state->unk554 != NULL) {
            corona_free(state->unk554);
        }
        if (state->unk558 != NULL) {
            light_remove(state->unk558);
        }
        if (state->unk55C != NULL) {
            free_object(state->unk55C);
        }
        if (state->unk560 != NULL) {
            free_object(state->unk560);
        }
        if (state->unk5BC != NULL) {
            free_object(state->unk5BC);
        }
        for (i = 0; i < 4; i++) {
            if (state->effects[i] != NULL) {
                effect_texture_pair_free(state->effects[i]);
            }
        }
        for (j = 0; j < gObjectCount; j++) {
            if (gObjPtrList[j]->behaviorId == 2 && OBJ_STATE53(gObjPtrList[j])->unk24 == obj) {
                OBJ_STATE53(gObjPtrList[j])->unk24 = NULL;
            }
        }
    }
    if (obj->sprite != NULL) {
        if (obj->sprite->unk1C != 0) {
            if (obj->header->unk61 & 8) {
                func_80054530(obj->sprite->unk1C);
            } else if (obj->header->unk61 & 0x10) {
                func_80054530(obj->sprite->unk1C);
            }
        }
        if (obj->sprite->texture != NULL) {
            tex_free(obj->sprite->texture);
        }
    }
    if (obj->unk58 != NULL) {
        ripple_quad_free(obj->unk58);
    }
    if (obj->unk7C != NULL && *(void **) (obj->unk7C + 0x18) != NULL) {
        audspat_point_stop(*(void **) (obj->unk7C + 0x18));
    }
    if (obj->unkA2) {
        particles_offset_by_position(obj);
    }
    numberOfModelIds = obj->header->numAttachments;
    modelType = obj->header->unk1E;
    if (modelType == 0) {
        for (j = 0; j < numberOfModelIds; j++) {
            if (obj->attachments[j] != NULL) {
                free_3d_model(obj->attachments[j]);
            }
        }
    } else if (modelType == 4) {
        for (j = 0; j < numberOfModelIds; j++) {
            tex_free(obj->attachments[j]);
        }
    } else {
        for (j = 0; j < numberOfModelIds; j++) {
            sprite_free(obj->attachments[j]);
        }
    }
    try_free_object_header(obj->headerIndex);
    mempool_free(obj);
    D_800A3348 = 4;
}
#else
INCLUDE_ASM("asm/nonmatchings/53C0", func_80007C68);
#endif

extern void * N64P * N64P D_800F2D18; // JFG: the animated objects

/* JFG: take an object off the animated list (the last one takes its place). */
void anim_obj_list_remove(void *obj) {
    s32 i;

    if (D_800F2D1C > 0) {
        for (i = 0; i < D_800F2D1C; i++) {
            if (obj == D_800F2D18[i]) {
                D_800F2D18[i] = D_800F2D18[D_800F2D1C - 1];
            }
        }
        D_800F2D1C--;
    }
}

void func_80008FE8(void) {
}

/* JFG: an object's sprite as the object update animates it */
typedef struct ObjSpriteAnim {
    /* 0x00 */ f32 unk0;
    /* 0x04 */ struct {
        u8 pad0[0x12];
        u16 numFrames; // in 1/256 frames
    } * N64P texture;
    /* 0x08 */ u16 frame;
    /* 0x0A */ u16 speed;
} ObjSpriteAnim;

extern s32 D_800F2C90; // DKR: gEventCountdown
extern s32 D_800F2C94; // DKR: gEventStartTimer
extern u8 D_800A4FD0;  // JFG: the number of players
extern u8 D_800A4FD8;  // JFG: the multiplayer game type
extern u8 D_800A4FB4;
extern s32 D_800F2C8C;
extern f32 D_800F2C88; // DKR: gObjectUpdateRateF
extern u8 D_800A0974;
extern u8 D_800A0978;
extern s32 D_800F2EA0[16];
extern s32 D_800F2EE0[16];
void func_8007A534(void);
void func_80029CFC(s32 updateRate);
Object **collision_objects_get(s32 *count);
void run_object_loop_func(Object *obj, s32 updateRate);
void func_8007E504(void);
void object_uv_offsets_update(Object *obj, s32 updateRate);
void ripple_step_frame(Object *obj, s32 updateRate);
void func_80032A48(u8 *obj, s32 updateRate); // as 2BAA0.c defines it
void light_update_all(s32 updateRate);
void objects_shade_all(void);
s32 runlink_module_loaded(s32 module);
void sound_nearest_emitter_update(void);
void audspat_update_all(Object **racers, s32 numRacers, s32 updateRate);
s32 sprite_anim_advance(void *sprite, s32 *flags, u32 updateRate, f32 *frame, u32 speed);
s32 func_80054530(); // a module function (patched in by the runtime linker)

/**
 * Updates all objects in the game.
 * JFG: the racers' previous positions and angles, the collision objects, then the other objects (but types 9,
 * 0x1E and 0x25: their sprite and sprite-slot animations too), the players, types 9 and 0x25, the lights and
 * the sounds; then three ring buffers get their next slot cleared.
 * DKR: obj_update
 */
void obj_update(s32 updateRate) {
    s32 j;
    s32 i;
    s32 k;
    Object **objs;
    Object *obj;
    Object_Racer *racer;
    ObjSpriteAnim *sprite;
    ObjectSpriteSlot *slot;

    D_800F2C94 = D_800F2C90;
    if (D_800F2C90 > 0) {
        D_800F2C90 -= updateRate;
    }
    if (D_800F2C90 < 0) {
        D_800F2C90 = 0;
    }
    for (i = 0; i < gNumRacers; i++) {
        racer = (*gRacers)[i]->racer;
        racer->prevX = (*gRacers)[i]->trans.x_position;
        racer->prevY = (*gRacers)[i]->trans.y_position;
        racer->prevZ = (*gRacers)[i]->trans.z_position;
        racer->prevRotation[0] = (*gRacers)[i]->trans.y_rotation;
        racer->prevRotation[1] = (*gRacers)[i]->trans.x_rotation;
        racer->prevRotation[2] = (*gRacers)[i]->trans.z_rotation;
    }
    func_8007A534();
    func_80029CFC(updateRate);
    objs = collision_objects_get(&j);
    for (i = 0; i < j; i++) {
        run_object_loop_func(objs[i], updateRate);
    }
    func_8007E504();
    i = gObjectCount;
    for (j = gObjectListStart; j < i; j++) {
        obj = gObjPtrList[j];
        if (obj->behaviorId != 0x1E && obj->behaviorId != 9 && obj->behaviorId != 0x25) {
                if (obj->unk4C == NULL || (obj->unk4C != NULL && !(obj->unk4C->flags9 & 8))) {
                    run_object_loop_func(obj, updateRate);
                }
                if (obj->header->unk1E == 0 && obj->header->scrollTexture != 0xFF) {
                    object_uv_offsets_update(obj, updateRate);
                }
                if (obj->behaviorId != 1 && obj->unk58 != NULL) {
                    ripple_step_frame(obj, updateRate);
                }
                sprite = (ObjSpriteAnim *) obj->sprite;
                if (sprite != NULL && sprite->speed != 0 && sprite->texture != NULL) {
                    sprite->frame += sprite->speed * updateRate;
                    while (sprite->frame >= sprite->texture->numFrames) {
                        sprite->frame -= sprite->texture->numFrames;
                    }
                }
                if (obj->spriteSlots != NULL) {
                    slot = obj->spriteSlots;
                    for (k = 0; k < obj->numSpriteSlots; k++) {
                        sprite_anim_advance(slot->sprite, (s32 *) &slot->flags, slot->unk5, &slot->frame, updateRate);
                        slot++;
                    }
                }
        }
    }
    if (D_800A4FC4 && D_800A4FD8 == 6) {
        func_80054530(D_800A4FD0, updateRate);
    } else {
        for (j = 0; j < gNumRacers; j++) {
            func_80032A48((u8 *) (*gRacers)[j], updateRate);
        }
        if ((D_800A4FC4 && D_800A4FD8 == 4) || D_800A4FB4) {
            func_80054530(updateRate);
        }
    }
    for (j = gObjectListStart; j < i; j++) {
        obj = gObjPtrList[j];
        if (obj->behaviorId == 9 || obj->behaviorId == 0x25) {
            run_object_loop_func(obj, updateRate);
        }
    }
    light_update_all(updateRate);
    objects_shade_all();
    if (runlink_module_loaded(0x1C)) {
        func_80054530();
    }
    sound_nearest_emitter_update();
    audspat_update_all(*gRacers, gNumRacers, updateRate);
    if (D_800F2C8C == 0) {
        gParticlePtrList_flush();
    }
    D_800F2C8C = 1;
    D_800F2C88 = updateRate;
    D_800F2EA0[D_800A0974] = -1;
    D_800A0974++;
    D_800A0974 &= 0xF;
    gFreedObjectIds[gFreedObjectIdIndex] = -1;
    gFreedObjectIdIndex++;
    gFreedObjectIdIndex &= 0xF;
    D_800F2EE0[D_800A0978] = -1;
    D_800A0978++;
    D_800A0978 &= 0xF;
}

extern s32 D_800F2C8C;
extern f32 D_800F2C88;
extern s32 D_800F6F54;
void group_light_update(Object *obj, s32 updateRate);
void audspat_update_all(Object **racers, s32 numRacers, s32 updateRate);
s32 func_80054530(); // a module function (patched in by the runtime linker)

/* JFG: update the objects some types need first (one of type 0x80 last), then the racers. */
void objects_update_special(s32 updateRate) {
    s32 i;
    s32 count;
    Object *obj;
    Object *deferred;

    deferred = NULL;
    count = gObjectCount;
    for (i = gObjectListStart; i < count; i++) {
        obj = gObjPtrList[i];
        switch (obj->behaviorId) {
            case 0x64:
                func_80054530(obj, updateRate);
                break;
            case 0x43:
                group_light_update(obj, updateRate);
                break;
            case 0x80:
                deferred = obj;
                break;
            case 0x81:
                func_80054530(obj, updateRate);
                break;
        }
    }
    if (deferred != NULL) {
        func_80054530(deferred, updateRate);
    }
    audspat_update_all(*gRacers, gNumRacers, updateRate);
    if (D_800F2C8C == 0) {
        gParticlePtrList_flush();
    }
    D_800F2C8C = 1;
    D_800F2C88 = updateRate;
    D_800F6F54 = 0;
}

/* JFG: an animated texture of an object model (8 bytes) */
typedef struct ModelTexAnim {
    /* 0x00 */ s16 offset;
    /* 0x02 */ s16 nextOffset; // < 0: none
    /* 0x04 */ u32 flags; // the texture index in the low byte
} ModelTexAnim;

typedef struct ModelInstance53 {
    /* 0x00 */ u8 pad0[0xB];
    /* 0x0B */ s8 outIndex;
    /* 0x0C */ u8 padC[0x74 - 0xC];
    /* 0x74 */ ModelTexAnim * N64P texAnims;
    /* 0x78 */ s16 * N64P texOffsets[2];
} ModelInstance53;

typedef struct ObjectTexAnimState {
    /* 0x00 */ u8 pad0[0x9F];
    /* 0x9F */ u8 unk9F;
} ObjectTexAnimState;

extern u8 D_800A4E78;
s8 is_game_paused(void);
void tex_animate_texture(ModelTexture *texture, u32 *triangleBatchInfoFlags, s32 *arg2, s32 updateRate);

/* JFG: animate an object model's textures and write out the offsets (and next offsets) for drawing. */
void obj_tex_animate(ObjectTexAnimState *obj, ObjectModel53 *model, ModelInstance53 *inst, s32 updateRate) {
    s32 texIndex;
    s32 offset;
    ModelTexAnim *anim;
    s16 *out;
    s32 i;
    ModelTexture *tex;

    if (is_game_paused()) {
        updateRate = 0;
    }
    anim = inst->texAnims;
    if (anim != NULL) {
        out = inst->texOffsets[inst->outIndex];
        for (i = 0; i < model->numTexAnims; i++) {
            texIndex = anim->flags & 0xFF;
            tex = model->textures[texIndex].texture;
            if (anim->flags & 0x10000) {
                offset = anim->offset;
                if (anim->flags & 0x20000) {
                    D_800A4E78 = obj->unk9F;
                }
                tex_animate_texture(tex, &anim->flags, &offset, updateRate);
                anim->offset = offset;
                if (anim->nextOffset >= 0) {
                    offset += 0x100;
                    if (offset >= tex->numOfTextures) {
                        if (tex->loops) {
                            offset = 0;
                        } else {
                            offset -= 0x100;
                        }
                    }
                    anim->nextOffset = offset;
                }
            }
            if (anim->nextOffset >= 0) {
                *out++ = (anim->nextOffset >> 8) * tex->frameSize;
            }
            *out++ = (anim->offset >> 8) * tex->frameSize;
            anim++;
        }
        if (obj->unk9F == 1) {
            obj->unk9F = 2;
        }
    }
}

/**
 * JFG: set a byte of every attachment of the objects whose header has unk1E clear.
 */
void objects_set_attachment_byte(s32 value) {
    s32 i;
    s32 j;
    Object *obj;
    ObjectAttachment *attachment;

    i = gObjectListStart; // assigned before the loop so it is loaded before gObjectCount
    for (; i < gObjectCount; i++) {
        obj = gObjPtrList[i];
        if (obj->header->unk1E == 0) {
            for (j = 0; j < obj->header->numAttachments; j++) {
                attachment = obj->attachments[j];
                if (attachment != NULL) {
                    attachment->unkA = value;
                }
            }
        }
    }
}

/**
 * Make the next call of move_object never mark the object as out of bounds.
 * Official Name: objMoveXYZnocheck
 */
void ignore_bounds_check(void) {
    gNoBoundsCheck = TRUE;
}

/* DKR include/structs.h (JFG: the bounds at 0x20) */
typedef struct LevelModelSegmentBoundingBox {
    /* 0x00 */ s16 x1;
    /* 0x02 */ s16 y1;
    /* 0x04 */ s16 z1;
    /* 0x06 */ s16 x2;
    /* 0x08 */ s16 y2;
    /* 0x0A */ s16 z2;
} LevelModelSegmentBoundingBox;

typedef struct LevelModel {
    /* 0x00 */ u8 pad0[0x20];
    /* 0x20 */ s16 lowerXBounds;
    /* 0x22 */ s16 upperXBounds;
    /* 0x24 */ s16 lowerYBounds;
    /* 0x26 */ s16 upperYBounds;
    /* 0x28 */ s16 lowerZBounds;
    /* 0x2A */ s16 upperZBounds;
} LevelModel;

LevelModel *get_current_level_model(void);
LevelModelSegmentBoundingBox *block_boundbox(s32 segmentID);
s32 get_level_segment_index_from_position(f32 xPos, f32 yPos, f32 zPos);
void player_restart(s32 owner, s8 *player); // JFG: restart a player (the object passed as an s32)

/**
 * Sets the new position of the object using the differences given.
 * Compares against the outer edges of the level geometry to decide wether or not to apply a segment ID.
 * JFG: single-precision bounds (all 1000 but the top, 3000); some objects out of bounds
 * are freed, and a racer is restarted; the segment lookup takes floats.
 * Official Name: objMoveXYZ
 */
s32 move_object(Object *obj, f32 xPos, f32 yPos, f32 zPos) {
    s32 segmentID;
    f32 x1, x2, y1, y2, z1, z2;
    f32 newXPos;
    f32 newYPos;
    f32 newZPos;
    LevelModel *levelModel;
    LevelModelSegmentBoundingBox *box;
    s32 outsideBBox;
    s32 outOfBounds;
    s32 intXPos, intYPos, intZPos;

    levelModel = get_current_level_model();
    newXPos = obj->trans.x_position + xPos;
    newYPos = obj->trans.y_position + yPos;
    newZPos = obj->trans.z_position + zPos;
    if (levelModel == NULL) {
        gNoBoundsCheck = FALSE;
        return FALSE;
    }
    outOfBounds = FALSE;
    x2 = levelModel->upperXBounds + 1000.0f;
    //!@bug should've compared against "obj->trans.x_position"
    if (newXPos > x2) {
        outOfBounds = TRUE;
    }
    x1 = levelModel->lowerXBounds - 1000.0f;
    if (obj->trans.x_position < x1) {
        outOfBounds = TRUE;
    }
    y2 = levelModel->upperYBounds + 3000.0f;
    if (obj->trans.y_position > y2) {
        outOfBounds = TRUE;
    }
    y1 = levelModel->lowerYBounds - 1000.0f;
    if (obj->trans.y_position < y1) {
        outOfBounds = TRUE;
    }
    z2 = levelModel->upperZBounds + 1000.0f;
    if (obj->trans.z_position > z2) {
        outOfBounds = TRUE;
    }
    z1 = levelModel->lowerZBounds - 1000.0f;
    if (obj->trans.z_position < z1) {
        outOfBounds = TRUE;
    }
    if (1) {}
    if (1) {}
    if (1) {} // Fakematch (as in DKR)
    if (gNoBoundsCheck) {
        outOfBounds = FALSE;
    }

    gNoBoundsCheck = FALSE;
    if (outOfBounds) {
        if (obj->behaviorId == 0x99 || obj->behaviorId == 0x9B || obj->behaviorId == 0x3D ||
            obj->behaviorId == 0x18 || obj->behaviorId == 0xAB || obj->behaviorId == 0xAD ||
            obj->behaviorId == 0x97 || obj->behaviorId == 0x86 || obj->behaviorId == 0x59 ||
            obj->behaviorId == 0xA6 || obj->behaviorId == 0xA7) {
            free_object(obj);
            return TRUE;
        }
        if (obj->behaviorId == BHV_RACER) {
            player_restart((s32) obj, (s8 *) obj->racer);
        }
        obj->segmentID = -1;
        return TRUE;
    }

    obj->trans.x_position = newXPos;
    obj->trans.y_position = newYPos;
    obj->trans.z_position = newZPos;
    box = block_boundbox(obj->segmentID);

    // For some reason the XYZ positions are converted into integers for the next section
    intXPos = newXPos, intYPos = newYPos, intZPos = newZPos;

    if (box == NULL) {
        obj->segmentID = get_level_segment_index_from_position(intXPos, intYPos, intZPos);
        return FALSE;
    } else {
        outsideBBox = FALSE;
        if (box->x2 < intXPos || intXPos < box->x1) {
            outsideBBox = TRUE;
        }
        if (box->y2 < intYPos || intYPos < box->y1) {
            outsideBBox = TRUE;
        }
        if (box->z2 < intZPos || intZPos < box->z1) {
            outsideBBox = TRUE;
        }
        if (outsideBBox) {
            segmentID = get_level_segment_index_from_position(intXPos, intYPos, intZPos);
            if (segmentID != -1) {
                obj->segmentID = segmentID;
            }
        }
    }
    return FALSE;
}

/* DKR include/f3ddkr.h: a raw two-word command */
#define fast3d_cmd(pkt, word0, word1) \
    {                                 \
        Gfx *_g = (Gfx *) (pkt);      \
        _g->words.w0 = word0;         \
        _g->words.w1 = word1;         \
    }

/* JFG: the game's own vertex load (include/modules/gfx.h gSPVertexJFG), here given the index of
   the last vertex */
#define gSPVertexLast(pkt, v, last, v0) \
    gDma1p(pkt, G_VTX, v, ((last) << 3) + ((last) << 1) + 8, ((last) << 3) | ((u32) (v) & 6) | (v0))

/* DKR include/f3ddkr.h */
#define gSPPolygon(dl, ptr, numTris, texEnabled)                                                                   \
    {                                                                                                              \
        Gfx *_g = (Gfx *) (dl);                                                                                    \
        _g->words.w0 =                                                                                             \
            _SHIFTL((((numTris) - 1) << 4) | (texEnabled), 16, 8) | _SHIFTL(5, 24, 8) | _SHIFTL(((numTris) * 16), 0, 16); \
        _g->words.w1 = (unsigned int) (ptr);                                                                       \
    }

/* JFG: an object drawn from its own display lists */
typedef struct ObjectDisplayLists {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ Gfx * N64P dl;
    /* 0x10 */ Gfx * N64P dlTransparent;
    /* 0x14 */ u8 pad14[0x1C - 0x14];
    /* 0x1C */ u8 unk1C;
} ObjectDisplayLists;

void mtx_cam_push(Gfx **dList, Mtx **mtx, void *trans, f32 scaleY, f32 offsetY);
void rendermode_reset(Gfx **dList);
void mtx_pop(Gfx **dList);
void func_80041DC0(Gfx **dList); // the same as mtx_pop
void func_80055C00(Gfx **dList, void *tex, s32 flags, s32 texOffset); // DKR: material_set
extern u8 D_A0838[];

/* JFG: draw the object's display list at the origin, after D_A0838 when unk1C is set. */
void obj_draw_displaylist_origin(Object *obj) {
    ObjectDisplayLists *lists;

    lists = (ObjectDisplayLists *) obj->racer;
    obj->trans.x_position = 0.0f;
    obj->trans.y_position = 0.0f;
    obj->trans.z_position = 0.0f;
    mtx_cam_push(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj, 1.0f, (f32) 0);
    rendermode_reset(&gObjectCurrDisplayList);
    gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, obj->opacity);
    gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 0);
    fast3d_cmd(gObjectCurrDisplayList++, 0xBF000000, 0);
    if (lists->unk1C) {
        fast3d_cmd(gObjectCurrDisplayList++, 0x02000050, (u32) D_A0838);
    }
    gSPDisplayList(gObjectCurrDisplayList++, OS_K0_TO_PHYSICAL(lists->dl));
    mtx_pop(&gObjectCurrDisplayList);
    rendermode_reset(&gObjectCurrDisplayList);
    gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 0);
}

/* JFG: draw the object's display list (its second one while it is see-through). */
void obj_draw_displaylist(Object *obj) {
    ObjectDisplayLists *lists;

    lists = (ObjectDisplayLists *) obj->racer;
    rendermode_reset(&gObjectCurrDisplayList);
    gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, obj->opacity);
    gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 0);
    mtx_cam_push(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj, 1.0f, 0.0f);
    fast3d_cmd(gObjectCurrDisplayList++, 0xBF000000, 0);
    fast3d_cmd(gObjectCurrDisplayList++, 0x02000050, (u32) D_A0838);
    if (obj->opacity == 255) {
        gSPDisplayList(gObjectCurrDisplayList++, OS_K0_TO_PHYSICAL(lists->dl));
    } else {
        gSPDisplayList(gObjectCurrDisplayList++, OS_K0_TO_PHYSICAL(lists->dlTransparent));
    }
    fast3d_cmd(gObjectCurrDisplayList++, 0xBF000000, 0);
    mtx_pop(&gObjectCurrDisplayList);
    gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 0);
    rendermode_reset(&gObjectCurrDisplayList);
}

/**
 * Set up the basic model view matrix, load a texture, then render the mesh.
 * A much simpler, faster way to render an object model as opposed to render_3d_model
 * JFG: a grey level and alpha for the colour (unless flags 0x240), and numVertices
 * is the index of the last vertex.
 * DKR: render_misc_model
 */
void render_misc_model(Object *obj, Vertex *verts, u32 numVertices, Triangle *triangles, u32 numTriangles,
                   void *tex, u32 flags, u32 texOffset, f32 scaleY, s32 grey, s32 alpha) {
    s32 hasTexture = FALSE;
    mtx_cam_push(&gObjectCurrDisplayList, &gObjectCurrMatrix, &obj->trans, scaleY, 0.0f);
    if (!(flags & 0x240)) {
        gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, grey, grey, grey, alpha);
        gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 0);
    }
    if (tex != NULL) {
        hasTexture = TRUE;
    }
    if (alpha < 255) {
        flags |= 4;
    }
    func_80055C00(&gObjectCurrDisplayList, tex, flags, texOffset);
    gSPVertexLast(gObjectCurrDisplayList++, OS_K0_TO_PHYSICAL(verts), numVertices, 0);
    gSPPolygon(gObjectCurrDisplayList++, OS_K0_TO_PHYSICAL(triangles), numTriangles, hasTexture);
    func_80041DC0(&gObjectCurrDisplayList);
}

/* DKR include/structs.h */
typedef struct Vec3f {
    f32 x, y, z;
} Vec3f;

f32 *func_80041E4C(void); // JFG: the camera's view matrix
Mtx *func_80041E24(void);  // JFG: the camera's projection matrix
void func_80048B60(f32 *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz); // DKR: mtxf_transform_point
s32 func_80041E58(f32 x, f32 y, f32 z, f32 *outX, f32 *outY, u8 toView);
void func_80055C00(Gfx **dList, void *tex, s32 flags, s32 texOffset); // DKR: material_set
void func_8000A300(Gfx **dList, Vertex **vtxList, void *tex, Triangle *tris, Vec3f *p1, Vec3f *p2, f32 width,
                   s32 primColour, s32 envColour, s32 flags);

/**
 * JFG: draw a textured band (two triangles) from p2 to p1 in view space, its width on screen given:
 * the end behind the near plane (z > -10) is clipped to it, nothing is drawn when both are.
 * Each vertex is written x, y, z, then its colour; the material flags get 2 and 4 as two terms (DKR's
 * RENDER_Z_COMPARE | RENDER_SEMI_TRANSPARENT), which gives the ROM's registers.
 */
void func_8000A300(Gfx **dList, Vertex **vtxList, void *tex, Triangle *tris, Vec3f *p1, Vec3f *p2, f32 width,
                   s32 primColour, s32 envColour, s32 flags) {
    f32 x1, y1, z1;
    f32 x2, y2, z2;
    f32 sx1, sy1;
    f32 sx2, sy2;
    f32 lenSq;
    f32 dx;
    f32 dy;
    f32 *mtx;
    Gfx *dl;
    Vertex *v;

    if (p2->x == p1->x && p2->y == p1->y && p2->z == p1->z) {
        return;
    }
    mtx = func_80041E4C();
    func_80048B60(mtx, p2->x, p2->y, p2->z, &x1, &y1, &z1);
    func_80048B60(mtx, p1->x, p1->y, p1->z, &x2, &y2, &z2);
    if (z1 > -10.0f && z2 > -10.0f) {
        return;
    }
    if (z1 > -10.0f) {
        x1 += (x2 - x1) * ((-10.0f - z1) / (z2 - z1));
        y1 += (y2 - y1) * ((-10.0f - z1) / (z2 - z1));
        z1 = -10.0f;
    } else if (z2 > -10.0f) {
        x2 += (x1 - x2) * ((-10.0f - z2) / (z1 - z2));
        y2 += (y1 - y2) * ((-10.0f - z2) / (z1 - z2));
        z2 = -10.0f;
    }
    dl = *dList;
    v = *vtxList;
    if (func_80041E58(x1, y1, z1, &sx1, &sy1, 0) && func_80041E58(x2, y2, z2, &sx2, &sy2, 0)) {
        dx = sx2 - sx1;
        dy = sy2 - sy1;
        lenSq = dx * dx + dy * dy;
        if (lenSq > 0.0f) {
            lenSq = width / sqrtf(lenSq);
            dx *= lenSq;
            dy *= lenSq;
        }
        gSPMatrix(dl++, (u8 *) func_80041E24() + 0x80000000, G_MTX_PROJECTION);
        func_80055C00(&dl, tex, flags | 2 | 4, 0);
        fast3d_cmd(dl++, 0xFA000000, primColour);
        fast3d_cmd(dl++, 0xFB000000, envColour);
        gSPVertexLast(dl++, (u32) v + 0x80000000, 4, 0);
        gSPPolygon(dl++, (u32) tris + 0x80000000, 2, 1);
        gDPPipeSync(dl++);
        gDPSetPrimColor(dl++, 0, 0, 255, 255, 255, 255);
        gDPSetEnvColor(dl++, 255, 255, 255, 255);
        fast3d_cmd(dl++, 0xBC00000A, 0);
        func_80048B60(mtx, p2->x, p2->y, p2->z, &x1, &y1, &z1);
        func_80048B60(mtx, p1->x, p1->y, p1->z, &x2, &y2, &z2);
        v += 4;
        v[-4].x = x1 + dy;
        v[-4].y = y1 + dx;
        v[-4].z = z1;
        v[-4].r = 255;
        v[-4].g = 255;
        v[-4].b = 255;
        v[-4].a = 255;
        v[-3].x = x1 - dy;
        v[-3].y = y1 - dx;
        v[-3].z = z1;
        v[-3].r = 255;
        v[-3].g = 255;
        v[-3].b = 255;
        v[-3].a = 255;
        v[-2].x = x2 + dy;
        v[-2].y = y2 + dx;
        v[-2].z = z2;
        v[-2].r = 255;
        v[-2].g = 255;
        v[-2].b = 255;
        v[-2].a = 255;
        v[-1].x = x2 - dy;
        v[-1].y = y2 - dx;
        v[-1].z = z2;
        v[-1].r = 255;
        v[-1].g = 255;
        v[-1].b = 255;
        v[-1].a = 255;
    }
    *dList = dl;
    *vtxList = v;
}

void screen_line_add_3d(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2, u8 colour); // JFG: draw a 3D line

/* JFG: draw a line from the point in the object's block at 0x68 to the object. */
void obj_debug_line_draw(Object *obj) {
    f32 *from = (f32 *) obj->racer;

    screen_line_add_3d(from[1], from[2], from[3], obj->trans.x_position, obj->trans.y_position,
                  obj->trans.z_position, 0x13);
}

/* JFG: the data of a type 162 object: a band drawn between two points */
typedef struct BandData {
    /* 0x00 */ Triangle tris[2];
    /* 0x20 */ u8 pad20[0x63 - 0x20];
    /* 0x63 */ u8 nearEnd; // nonzero: the band ends at the object's first point, else its second
    /* 0x64 */ u8 pad64[0x6C - 0x64];
    /* 0x6C */ f32 width;
} BandData;

/* JFG: the data of a type 152 object: three strips of 32 triangles, and a sprite */
typedef struct StripData {
    /* 0x000 */ u8 tris[0x600];
    /* 0x600 */ u8 verts[0xA54 - 0x600];
    /* 0xA54 */ f32 spriteScale;
    /* 0xA58 */ u8 padA58[0xA76 - 0xA58];
    /* 0xA76 */ s16 spriteRoll;
    /* 0xA78 */ s16 visible;
    /* 0xA7A */ u8 padA7A[0xA7F - 0xA7A];
    /* 0xA7F */ u8 showSprite;
    /* 0xA80 */ u8 padA80[0xA83 - 0xA80];
    /* 0xA83 */ u8 colourIndex; // into D_800A0A10 (two environment colours each)
} StripData;

/* JFG: the data of a type 37 object: a chain of beams between five joint pairs of another object */
typedef struct ChainData {
    /* 0x00 */ Object * N64P target;
    /* 0x04 */ u8 pad4[0x10 - 0x4];
    /* 0x10 */ s16 joints[6];
    /* 0x1C */ u8 pad1C[0x23 - 0x1C];
    /* 0x23 */ u8 hidden;
} ChainData;

/* JFG: the data of a type 22 object (DKR's butterfly and fish) */
typedef struct FlapData {
    /* 0x000 */ Triangle tris[8];
    /* 0x080 */ Vertex vertices[12];
    /* 0x0F8 */ void * N64P texture;
    /* 0x0FC */ u8 frame;
    /* 0x0FD */ u8 kind;
    /* 0x0FE */ u8 padFE[0x10C - 0xFE];
    /* 0x10C */ f32 scale;
    /* 0x110 */ u32 grey;
    /* 0x114 */ u32 alpha;
} FlapData;

extern u32 D_800A0A10[][2];     // JFG: pairs of environment colours (StripData)
extern Triangle D_800A09A8[];   // JFG: the two triangles of a beam
extern Vertex D_800A09C8[];     // JFG: a quad's four vertices
extern Triangle D_800A09F0[];   // JFG: a quad's two triangles

void func_800079B8(Object *obj);
void func_80029688(Gfx **dList, Mtx **mtx, Object *obj);
void func_8000C0B8(Gfx **dList, Mtx **mtx, Object *obj);
void func_80055B80(Gfx **dList);
void render_sprite_billboard_at(Gfx **dList, Mtx **mtx, Vertex **verts, void *sprite, s16 x, s16 y, s16 z,
                                s16 roll, f32 scale, f32 frame, s32 flags, u8 alpha);

#ifdef NON_MATCHING
/**
 * A few objects use unconventional means to render. They are handled here (DKR render_3d_misc; JFG's types).
 * NON_MATCHING (21 aligned rows, ROM length and frame): only the strip loop's constants differ in register
 * (the target keeps 3 in s1 and D_800A0A10 in ra, every other loop constant one t-register higher). The
 * empty ifs test strip and tex, which are set on every path that reaches them; each line join is one line
 * of the target's schedule.
 */
void func_8000AA34(Object *obj) {
    StripData *strip;
    ChainData *chain;
    FlapData *flap;
    BandData *band;
    u8 *verts;
    u8 *tris;
    s32 i;
    s32 j;
    UNUSED s32 pad[14];
    void *tex;
    Vec3f a;
    Vec3f b;
    Gfx *gfx;

    switch (obj->behaviorId) {
        case 68:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
            break;
        case 162:
            band = (BandData *) obj->racer;
            func_8000A300(&gObjectCurrDisplayList, &gObjectCurrVertexList, obj->attachments[obj->attachmentIndex],
                          band->tris, (Vec3f *) &obj->trans.x_position,
                          band->nearEnd ? (Vec3f *) ((u8 *) obj->unk4C + 0xC) : (Vec3f *) ((u8 *) obj->unk4C + 0x18),
                          band->width, -1, obj->setupEntrance | 0xFF, 0x200);
            break;
        case 157:
            obj_debug_line_draw(obj);
            break;
        case 63:
            func_8000C0B8(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
            break;
        case 152:
            strip = (StripData *) obj->racer;
            if (strip) {}
            if (strip->visible) {
                verts = strip->verts;
                tex = obj->header->assets[0];
                tris = strip->tris;
                mtx_cam_push(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj, 1.0f, 0.0f);
                func_80055C00(&gObjectCurrDisplayList, tex, 0x206, 0);
                gfx = gObjectCurrDisplayList++;
                gfx->words.w0 = 0xFA000000; gfx->words.w1 = 0xFFFFFFC0;
                gfx = gObjectCurrDisplayList++;
                gfx->words.w0 = 0xFB000000;
                gfx->words.w1 = D_800A0A10[strip->colourIndex][0];
                for (j = 0; j != 3; j++) {
                    gfx = gObjectCurrDisplayList++;
                    if (tex) {}
                    gfx->words.w0 = (4 << 24) | (((((u32) verts + 0x80000000) & 6) | 0x90) & 0xFF) << 16 | 0xBC; gfx->words.w1 = (u32) verts + 0x80000000;
                    gfx = gObjectCurrDisplayList++;
                    gfx->words.w0 = 0x05F10100; gfx->words.w1 = (u32) tris + 0x80000000;
                    verts += 0xB4;
                    tris += 0x100;
                    gfx = gObjectCurrDisplayList++;
                    gfx->words.w0 = (4 << 24) | (((((u32) verts + 0x80000000) & 6) | 0x90) & 0xFF) << 16 | 0xBC; gfx->words.w1 = (u32) verts + 0x80000000;
                    gfx = gObjectCurrDisplayList++;
                    gfx->words.w0 = 0x05F10100; gfx->words.w1 = (u32) tris + 0x80000000;
                    verts += 0xB4;
                    tris += 0x100;
                    if (j == 0) {
                        gfx = gObjectCurrDisplayList++;
                        gfx->words.w1 = 0;
                        gfx->words.w0 = 0xE7000000;
                        gfx = gObjectCurrDisplayList++;
                        gfx->words.w0 = 0xFB000000;
                        gfx->words.w1 = D_800A0A10[strip->colourIndex][1];
                    }
                }
                func_80041DC0(&gObjectCurrDisplayList);
                if (strip->showSprite) {
                    gfx = gObjectCurrDisplayList++;
                    gfx->words.w1 = 0;
                    gfx->words.w0 = 0xE7000000;
                    gfx = gObjectCurrDisplayList++;
                    gfx->words.w0 = 0xFA000000;
                    gfx->words.w1 = 0xFFFFFFC0;
                    render_sprite_billboard_at(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList,
                                               obj->header->assets[1], obj->trans.x_position, obj->trans.y_position,
                                               obj->trans.z_position, strip->spriteRoll, strip->spriteScale, 0.0f, 6,
                                               192);
                }
                func_80055B80(&gObjectCurrDisplayList);
            }
            break;
        case 37:
            chain = (ChainData *) obj->racer;
            if (chain->hidden) {
                break;
            }
            if (chain->target->freed) {
                func_800079B8(obj);
                break;
            }
            i = 5;
            if (chain->target->behaviorId == 0x18) {
                func_80054530(chain->target);
            }
            while (i--) {
                if (func_80054530(chain->target, chain->joints[i], &a.x, &a.y, &a.z) &&
                    func_80054530(chain->target, chain->joints[i + 1], &b.x, &b.y, &b.z)) {
                    func_8000A300(&gObjectCurrDisplayList, &gObjectCurrVertexList, obj->header->assets[0], D_800A09A8,
                                  &a, &b, 8.0f, -1, obj->setupEntrance | 0xFF, 0x200);
                }
            }
            break;
        case 36:
            obj_draw_displaylist_origin(obj);
            break;
        case 64:
            obj_draw_displaylist(obj);
            break;
        case 22:
            flap = (FlapData *) obj->racer;
            if (flap->kind == 5) {
                obj->trans.scale = obj->header->scale * flap->scale;
                render_misc_model(obj, &flap->vertices[flap->frame * 6], 6, flap->tris, 8, flap->texture, 10, 0, 1.0f,
                                  (s32) (flap->grey * 255) >> 8, (s32) (flap->alpha * 255) >> 8);
            } else {
                render_misc_model(obj, &flap->vertices[flap->frame * 6], 6, flap->tris, 8, flap->texture, 10, 0, 1.0f,
                                  255, 255);
            }
            break;
        case 40:
            func_80029688(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
            break;
        case 41:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
            break;
        case 82:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 88:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 127:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 170:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
            break;
        case 173:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 174:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 139:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 151:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 171:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 146:
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
            break;
        case 123:
            if (obj->unk4A == 0x1FB) {
                render_misc_model(obj, D_800A09C8, 4, D_800A09F0, 2, obj->attachments[0], 4, 0, 1.0f, 0, obj->opacity);
            }
            break;
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/53C0", func_8000AA34);
#endif

/* JFG: the block of a type 7 object (drawn twice, or scaled) */
typedef struct ObjectTwinDraw {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ f32 scale;
    /* 0x08 */ u8 pad8[0x28 - 0x8];
    /* 0x28 */ s32 grey; // JFG: the low byte is the grey level it is drawn with (func_8000CC64)
    /* 0x2C */ u8 pad2C[0x34 - 0x2C];
    /* 0x34 */ s16 offset;
    /* 0x36 */ u8 pad36[0x42 - 0x36];
    /* 0x42 */ u8 kind;
} ObjectTwinDraw;

f32 func_80049C30(s32 angle); // cosine of a 16-bit angle
f32 func_80049C34(s32 angle); // sine of a 16-bit angle
void func_8000CC64(Object *obj);
extern f32 D_800F2E98;

/* JFG: draw a type 7 object: kind 3 draws attachments 1 and 2 either side of it along its facing,
   kind 5 draws it at its block's scale. */
void obj_draw_twin(Object *obj) {
    ObjectTwinDraw *block;
    f32 dx;
    f32 dz;

    block = (ObjectTwinDraw *) obj->racer;
    if (block->kind == 3) {
        if (block->offset == 0) {
            obj->attachmentIndex = 0;
            func_8000CC64(obj);
            return;
        }
        dx = func_80049C30(-obj->trans.y_rotation) * block->offset;
        dz = func_80049C34(-obj->trans.y_rotation) * block->offset;
        obj->attachmentIndex = 1;
        obj->trans.x_position -= dx;
        obj->trans.z_position -= dz;
        func_8000CC64(obj);
        obj->attachmentIndex = 2;
        obj->trans.x_position += dx + dx;
        obj->trans.z_position += dz + dz;
        func_8000CC64(obj);
        obj->attachmentIndex = 0;
        obj->trans.x_position -= dx;
        obj->trans.z_position -= dz;
    } else if (block->kind == 5) {
        D_800F2E98 = block->scale;
        func_8000CC64(obj);
        D_800F2E98 = 1.0f;
    } else {
        func_8000CC64(obj);
    }
}

/* JFG: one of the level's colour cycles (level_colour_cycles_get), 16 bytes */
typedef struct LevelColourCycle {
    /* 0x00 */ u8 pad0[8];
    /* 0x08 */ u8 r;
    /* 0x09 */ u8 g;
    /* 0x0A */ u8 b;
    /* 0x0B */ u8 padB[0x10 - 0xB];
} LevelColourCycle;

extern s32 D_800A3334;
void render_sprite_billboard(Gfx **dList, Mtx **mtx, Vertex **verts, Object *obj, void *sprite, s32 flags, u8 alpha);
void draw_tint_pair_set(u8 a, u8 b, u8 c, u8 d, u8 e, u8 f);
void draw_tint_pair_off(void);
void *level_colour_cycles_get(void);
void get_fog_settings(s32 playerID, s16 *near, s16 *far, s16 *unk, u8 *r, u8 *g, u8 *b, u8 *unk2);

/**
 * JFG: DKR's render_3d_billboard, extended: object 0xA3 goes to a module; a negative scale flips the sprite (flag
 * 0x20000000); object 0x18 is drawn by a module with a flash fog while module 2 is loaded and the object's fog bits
 * are set; objects 0x91, 0x86, 0x3D (by setup player), 0x26 (sprite flag 0x200), 0x39 (its level entry's colour
 * cycles) and 0x3A get a tint pair instead of the prim/env colours; a second module pass for object 0x18.
 * The level entry (an s32 field) is read as a pointer: for a 32-bit host only.
 */
void func_8000B46C(Object *obj) {
    s32 flags;
    s32 intensity;
    s32 alpha;
    s32 hasPrimCol;
    s32 hasEnvCol;
    s32 tinted;
    LevelColourCycle *cycles;
    void *sprite;
    u8 *shade;
    Object_Racer *racer;
    s16 near;
    s16 far;
    s16 unk;
    u8 r;
    u8 g;
    u8 b;
    u8 unk2;
    LevelColourCycle *col1;
    LevelColourCycle *col2;
    u8 *data;
    u8 *data2;
    UNUSED u8 pad[0xC];

    tinted = FALSE;
    if (obj->behaviorId == 0xA3) {
        func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
        return;
    }
    flags = obj->trans.flags | 8;
    intensity = 255;
    hasPrimCol = FALSE;
    hasEnvCol = FALSE;
    if (obj->trans.scale < 0.0f) {
        flags |= 0x20000000;
        obj->trans.scale = -obj->trans.scale;
    }
    if (obj->shade != NULL) {
        shade = obj->shade;
        intensity = *(f32 *) shade * 255.0f;
        hasPrimCol = TRUE;
        hasEnvCol = TRUE;
    }
    alpha = obj->opacity;
    if (alpha > 255) {
        alpha = 255;
    }
    if (alpha < 255) {
        flags |= 4;
        hasPrimCol = TRUE;
    }
    sprite = obj->attachments[obj->attachmentIndex];
    if (obj->behaviorId == 0x18) {
        /* a multi-statement block (a macro in the original?): the do/while (0) gives the ROM's length */
        do {
            racer = obj->racer;
            if (!runlink_module_loaded(2)) {
                return;
            }
            if (D_800A3334 == 0) {
                if (racer->fogFlags == 0) {
                    return;
                }
                get_fog_settings(0, &near, &far, &unk, &r, &g, &b, &unk2);
                gDPSetFogColor(gObjectCurrDisplayList++, 255, 50, 50, 255);
                gMoveWd(gObjectCurrDisplayList++, G_MW_FOG, G_MWO_FOG, (0x500 << 16) | 0x500);
                func_80054530(obj, &gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, sprite, flags,
                              alpha, 1);
                if (flags) {} // always set (|= 8 above); it ends the block here, as the ROM's registers need
                gDPSetFogColor(gObjectCurrDisplayList++, r, g, b, 255);
                gSPFogPosition(gObjectCurrDisplayList++, near, far);
                racer->fogFlags = 0;
                return;
            }
        } while (0);
    }
    if (obj->behaviorId == 0x91) {
        draw_tint_pair_set(255, 255, 255, ((u8 *) obj->racer)[1], ((u8 *) obj->racer)[2], ((u8 *) obj->racer)[3]);
        tinted = TRUE;
    } else if (obj->behaviorId == 0x86) {
        draw_tint_pair_set(0xE0, 255, 255, 0x10, 0xA0, 0x40);
        tinted = TRUE;
    } else if (obj->behaviorId == 0x3D) {
        switch (obj->setupIndex) {
            case 1:
                draw_tint_pair_set(255, 255, 255, 0x80, 0, 0xCC);
                break;
            case 2:
                draw_tint_pair_set(255, 255, 255, 0xD0, 0, 0);
                break;
            default:
                draw_tint_pair_set(255, 255, 255, 0, 0x28, 255);
                break;
        }
        tinted = TRUE;
    } else if (obj->behaviorId == 0x26 && (((s16 *) sprite)[3] & 0x200)) {
        draw_tint_pair_set(((u8 *) obj->racer)[0x28], ((u8 *) obj->racer)[0x29], ((u8 *) obj->racer)[0x2A],
                           ((u8 *) obj->racer)[0x18], ((u8 *) obj->racer)[0x19], ((u8 *) obj->racer)[0x1A]);
        tinted = TRUE;
    } else if (obj->behaviorId == 0x39 && obj->levelEntry != 0 && (((u8 *) obj->levelEntry)[0xD] & 0x80)) {
        cycles = level_colour_cycles_get();
        if (obj->levelEntry != 0) {
            col1 = &cycles[((u8 *) obj->levelEntry)[0xD] & 7];
            col2 = &cycles[(((u8 *) obj->levelEntry)[0xD] >> 3) & 7];
        } else {
            col1 = cycles;
            col2 = cycles;
        }
        draw_tint_pair_set(col1->r, col1->g, col1->b, col2->r, col2->g, col2->b);
        tinted = TRUE;
    } else if (obj->behaviorId == 0x3A) {
        if (obj->unk4A == 0x32B) {
            draw_tint_pair_set(255, 255, 0, 0xE5, 0, 0);
        } else {
            draw_tint_pair_set(0x28, 255, 0x3C, 5, 0x46, 0xB);
        }
        tinted = TRUE;
    } else {
        if (hasPrimCol || alpha < 255) {
            gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, intensity, intensity, intensity, alpha);
        } else {
            gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, 255);
        }
        if (hasEnvCol) {
            // gDPSetEnvColor of shade[4..7], the bytes in another order
            gDPSetColor(gObjectCurrDisplayList++, G_SETENVCOLOR,
                        _SHIFTL(shade[5], 16, 8) | _SHIFTL(shade[6], 8, 8) | _SHIFTL(shade[7], 0, 8) |
                            _SHIFTL(shade[4], 24, 8));
        } else {
            gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 0);
        }
    }
    render_sprite_billboard(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj, sprite, flags, alpha);
    if (obj->behaviorId == 0x18) {
        data = (u8 *) obj->racer;
        data2 = (u8 *) (*(Object **) (data + 0x24))->racer;
        if (*(u16 *) (data2 + 0x2C) == 0xE6) {
            func_80054530(obj, &gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, sprite, flags,
                          (u8) alpha, 0);
        }
    }
    if (tinted) {
        draw_tint_pair_off();
    }
    if (hasPrimCol) {
        gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, 255);
    }
    if (hasEnvCol) {
        gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 0);
    }
}

extern s16 D_800A0BD8[]; // JFG: the type 0x33 object IDs that take the point's position, -1 ends
s32 func_8003B740(Object *obj, Object_Racer *racer);
void func_80048B60(f32 *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz);

/* JFG: build the matrix of the object's held item (index slot, 8 past the first nine or while the
   player's unk53C is set, 0 while unk1FA's check is under 2) from the model's joint matrix, and
   transform the item's point by it; returns whether it did. The copy loop written with `continue`
   keeps IDO's slti test, the joint matrix as an f32 pointer plus `joint * 16` gives the ROM's hidden
   temporary, and the id search is indexed, stepping the index inside the compare. */
s32 func_8000BC28(Object *obj, ObjectAttachment *inst, ObjectModel53 *model, s32 slot, f32 *mtx, f32 *x, f32 *y,
                  f32 *z) {
    Object_Racer *racer;
    s32 result;
    Object *held;
    f32 *dst;
    f32 *src;
    s32 i;
    s32 j;
    ObjectAttachment *item;

    racer = obj->racer;
    result = 0;
    if (obj->behaviorId == 1) {
        if (racer->unk1FA != 0 && func_8003B740(obj, racer) < 2) {
            slot = 0;
        } else if (slot >= 9 || racer->unk53C > 0) {
            slot = 8;
        }
    }
    if (obj->unk60 != NULL) {
        held = obj->unk60->children[0];
        if (held != NULL) {
            i = 0;
            dst = mtx;
            src = (f32 *) inst->matrices[inst->matrixIndex] + model->unk30[0][1] * 16;
            while (TRUE) {
                *dst++ = *src++;
                i++;
                if (i < 15) continue;
                break;
            }
            mtx[3] = 0.0f;
            mtx[7] = 0.0f;
            mtx[11] = 0.0f;
            mtx[15] = 1.0f;
            if (obj->behaviorId == 0x33 && model->unk30 != NULL) {
                for (j = 0; D_800A0BD8[j] != -1;) {
                    if (obj->unk4A == D_800A0BD8[j++]) {
                        mtx[12] = inst->point[0];
                        mtx[13] = inst->point[1];
                        mtx[14] = inst->point[2];
                        break;
                    }
                }
            }
            item = held->attachments[slot];
            if (item != NULL && item->point != NULL) {
                func_80048B60(mtx, item->point[0], item->point[1], item->point[2], x, y, z);
                result = 1;
            }
        }
    }
    return result;
}

extern u8 D_800A0A20;
extern s16 D_800A0838[]; // JFG: the frame list used for a model without animated textures
void func_800221F0(Object *obj, ObjectAttachment *inst, void *shade, f32 *mtx);
void obj_tex_animate(struct ObjectTexAnimState *obj, ObjectModel53 *model, struct ModelInstance53 *inst,
                     s32 updateRate);
void mtx_model_push(Gfx **dList, Mtx **mtx, f32 *in);
void mtx_pop(Gfx **dList);
void rendermode_reset(Gfx **dList);

/* JFG: draw the object's held item (slot as in func_8000BC28) with the matrix, lighting it and
   animating its textures first when it asks. */
void func_8000BE5C(Object *obj, ObjectAttachment *inst, ObjectModel53 *model, s32 slot, f32 *mtx) {
    Object *held;
    ObjectAttachment *item;
    Gfx *dl;
    s16 *texOffsets;
    Object_Racer *racer;
    u32 seg; // the KSEG0 offset, added to each address (one register for all four words, as in the ROM)

    if (D_800A0A20 == 0) {
        racer = obj->racer; // read before the behaviour test (the ROM loads it there too)
        if (obj->behaviorId == 1) {
            if (racer->unk1FA != 0 && func_8003B740(obj, racer) < 2) {
                slot = 0;
            } else if (slot >= 9 || racer->unk53C > 0) {
                slot = 8;
            }
        }
        if (obj->unk60 != NULL) {
            held = obj->unk60->children[0];
            if (held != NULL) {
                item = held->attachments[slot];
                if (item != NULL) {
                    if (item->unkA != 0) {
                        func_800221F0(held, item, obj->shade, mtx);
                        if (item->model->hasTexAnims) {
                            obj_tex_animate((struct ObjectTexAnimState *) held, item->model,
                                            (struct ModelInstance53 *) item, item->unkA);
                        }
                        item->unkA = 0;
                    }
                    if (obj->opacity < 255) {
                        dl = item->model->dlTransparent;
                    } else {
                        dl = item->model->dl;
                    }
                    if (item->model->hasTexAnims) {
                        texOffsets = item->texOffsets[item->matrixIndex];
                    } else {
                        texOffsets = D_800A0838;
                    }
                    seg = 0x80000000;
                    mtx_model_push(&gObjectCurrDisplayList, &gObjectCurrMatrix, mtx);
                    fast3d_cmd(gObjectCurrDisplayList++,
                               (((u32) item->matrices[item->matrixIndex] + seg) & 0xFFFFFF) | 0xBF000000,
                               (u32) item->vertices + seg);
                    fast3d_cmd(gObjectCurrDisplayList++, 0x02000050, (u32) texOffsets + seg);
                    fast3d_cmd(gObjectCurrDisplayList++, 0x06000000, (u32) dl + seg);
                    fast3d_cmd(gObjectCurrDisplayList++, 0xBF000000, 0);
                    mtx_pop(&gObjectCurrDisplayList);
                    rendermode_reset(&gObjectCurrDisplayList);
                }
            }
        }
    }
}

/* JFG: one piece of a muzzle flash (16 bytes) */
typedef struct MuzzlePart {
    /* 0x00 */ Vertex * N64P vertices;
    /* 0x04 */ Triangle * N64P triangles;
    /* 0x08 */ f32 scale;
    /* 0x0C */ u8 lastVertex;
    /* 0x0D */ u8 numTriangles;
    /* 0x0E */ u8 texture; // JFG: the object's attachment slot holding the texture
    /* 0x0F */ u8 padF;
} MuzzlePart;

/* JFG: the player's racer data as func_8000C0B8 reads it */
typedef struct MuzzleRacer {
    /* 0x000 */ s8 player;
    /* 0x001 */ s8 character;
    /* 0x002 */ u8 pad2[0x24 - 0x2];
    /* 0x024 */ Object * N64P unk24;
    /* 0x028 */ u8 pad28[0x78 - 0x28];
    /* 0x078 */ f32 unk78[16];
    /* 0x0B8 */ u8 padB8[0x1FA - 0xB8];
    /* 0x1FA */ u8 unk1FA;
    /* 0x1FB */ u8 pad1FB[0x540 - 0x1FB];
    /* 0x540 */ u32 unk540_hi : 6;
    /* 0x540 */ u32 unk540_25 : 1;
    /* 0x540 */ u32 unk540_lo : 25;
    /* 0x544 */ f32 unk544[3];
    /* 0x550 */ u8 pad550[0x560 - 0x550];
    /* 0x560 */ Object * N64P unk560;
} MuzzleRacer;

typedef struct MuzzleGun {
    /* 0x000 */ u8 pad0[2];
    /* 0x002 */ u8 unk2;
    /* 0x003 */ u8 pad3[0xA58 - 0x3];
    /* 0xA58 */ f32 unkA58;
    /* 0xA5C */ f32 unkA5C;
    /* 0xA60 */ u8 padA60[0xA81 - 0xA60];
    /* 0xA81 */ u8 unkA81;
} MuzzleGun;

typedef struct MuzzleState {
    /* 0x00 */ u8 point;
    /* 0x01 */ u8 kind;
} MuzzleState;

typedef struct MuzzleChar {
    /* 0x00 */ u8 pad0[0x70];
    /* 0x70 */ u8 unk70;
} MuzzleChar;

extern MuzzlePart D_800A0BEC[];
extern MuzzlePart D_800A0C0C[];
extern MuzzlePart D_800A0C1C[];
extern u8 D_800A0C2C[];
void func_80048F90(f32 *mtx, ObjectTransform *trans); // DKR: object_transform_to_matrix
void func_800495D8(f32 *out, f32 x, f32 y, f32 z);    // DKR: mtxf_from_scale
void func_80048C7C(f32 *a, f32 *b, f32 *out);
void mtx_model_rotate_translate_push(Gfx **dList, Mtx **mtx, f32 *pos, f32 *rot);
void mtx_scale_push(Gfx **dList, Mtx **mtx, f32 scale);

/* JFG's vertex and triangle commands (as 12D50's): length, command and parameter or'ed in that order */
#define gSPVertexSeg(pkt, v, last)                                                                        \
    {                                                                                                     \
        Gfx *_g = (Gfx *) (pkt);                                                                          \
        _g->words.w0 = _SHIFTL(((last) << 1) + ((last) << 3) + 8, 0, 16) | _SHIFTL(G_VTX, 24, 8) |          \
                       _SHIFTL(((last) << 3) | ((u32) (v) & 6), 16, 8);                                   \
        _g->words.w1 = (u32) (v);                                                                         \
    }

/**
 * JFG: draw a muzzle flash for the object's owner (obj->setupIndex): for a player, at its gun (when the gun shows
 * and the character's weapon kind is 0, 2, 4 or 7); for an 0x33 owner a module draws it; for 0x18 (scaled by its
 * owner's 0x24 object) or a flagged one, at the owner's model joint, freeing obj after if it is flagged
 * (setupEntrance). Then the kind's pieces (D_800A0BEC/0C0C/0C1C), each scaled and textured.
 * As in the ROM, draw and kind are only set on the paths that draw, and kind 4 reads the player's racer data
 * whichever path set it.
 * The joint address as an f32 pointer plus the pre-shifted index and the point as a row of f32[3] (one multiply
 * by 12) give the ROM's temporaries; the guarded do-while puts the table copy after the count test, as the ROM.
 * The triangle command is written out with an empty if between its two stores: that gives the ROM's count/pointer
 * registers (a1/a2).
 */
void func_8000C0B8(Gfx **dList, Mtx **mtx, Object *obj) {
    Object *parent;
    MuzzleState *state;
    MuzzleRacer *racer;
    Gfx *dl;
    Mtx *m;
    f32 scales[3];
    u8 colors[3];
    struct ObjectModel53 *model;
    s32 kind;
    s32 count;
    s32 draw;
    MuzzlePart *table;
    MuzzlePart *part;
    UNUSED s32 pad;
    ObjectTransform trans;
    f32 mf[4][4];
    ObjectAttachment *item;
    f32 *joint;
    s32 i;
    u32 seg;
    f32 scale;
    f32 mf2[4][4];
    MuzzleGun *gun;
    Object *held;

    parent = (Object *) obj->setupIndex;
    dl = *dList;
    m = *mtx;
    state = (MuzzleState *) obj->racer;
    if (parent->behaviorId == 1) {
        if (parent->unk60 == NULL) {
            return;
        }
        racer = (MuzzleRacer *) parent->racer;
        if ((racer->character & 3) == 3) {
            return;
        }
        kind = ((MuzzleChar *) char_record_lookup(racer->player, racer->character))->unk70;
        if (racer->unk1FA) {
            kind = 0;
        }
        held = parent->unk60->children[0];
        draw = racer->unk540_25 && held != NULL && (kind == 2 || kind == 0 || kind == 4 || kind == 7);
        if (draw) {
            mtx_model_push(&dl, &m, racer->unk78);
            trans.y_rotation = ((s16 *) &D_800A0C2C[racer->character * 6])[0];
            trans.x_rotation = ((s16 *) &D_800A0C2C[racer->character * 6])[1];
            trans.z_rotation = ((s16 *) &D_800A0C2C[racer->character * 6])[2];
            trans.x_position = 0.0f;
            trans.y_position = 0.0f;
            trans.z_position = 0.0f;
            trans.scale = 1.0f;
            func_80048F90((f32 *) mf, &trans);
            mtx_model_rotate_translate_push(&dl, &m, racer->unk544, (f32 *) mf);
        }
    } else if (parent->behaviorId == 0x33) {
        if (obj->setupEntrance != 0) {
            func_80054530(&dl, &m, parent);
            kind = state->kind;
            draw = TRUE;
            free_object(obj);
        }
    } else if (parent->behaviorId == 0x18 || obj->setupEntrance != 0) {
        if (parent->behaviorId == 0x18) {
            scale = 100.0f / ((MuzzleGun *) ((MuzzleRacer *) parent->racer)->unk24->racer)->unk2;
        } else {
            scale = 1.0f;
        }
        item = parent->attachments[obj->attachmentIndex];
        model = item->model;
        draw = FALSE;
        if (state->point < model->unk2D && item->unkA == 0) {
            joint = (f32 *) item->matrices[item->matrixIndex] + (model->unk30[state->point][1] << 4);
            joint[3] = 0.0f;
            joint[7] = 0.0f;
            joint[11] = 0.0f;
            joint[15] = 1.0f;
            mtx_model_push(&dl, &m, joint);
            trans.y_rotation = 0;
            trans.x_rotation = 0x4000;
            trans.z_rotation = 0;
            trans.x_position = 0.0f;
            trans.y_position = 0.0f;
            trans.z_position = 0.0f;
            func_80048F90((f32 *) mf, &trans);
            func_800495D8((f32 *) mf2, scale, scale, scale);
            func_80048C7C((f32 *) mf, (f32 *) mf2, (f32 *) mf);
            mtx_model_rotate_translate_push(&dl, &m, ((f32 (*)[3]) item->point)[state->point], (f32 *) mf);
            kind = state->kind;
            draw = TRUE;
        }
        if (obj->setupEntrance != 0) {
            free_object(obj);
        }
    }
    if (draw) {
        for (i = 0; i < 3; i++) {
            colors[i] = 0xFF;
            scales[i] = 1.0f;
        }
        count = 0;
        switch (kind) {
            case 2:
                count = 2;
                table = D_800A0BEC;
                break;
            case 0:
                count = 1;
                table = D_800A0C0C;
                break;
            case 4:
                table = D_800A0C1C;
                count = 1;
                gun = (MuzzleGun *) racer->unk560->racer;
                scales[0] = gun->unkA58 + gun->unkA5C;
                colors[0] = gun->unkA81;
                break;
            case 7:
                count = 2;
                table = D_800A0BEC;
                break;
        }
        seg = 0x80000000;
        i = 0;
        if (count > 0) {
            part = table;
            do {
                mtx_scale_push(&dl, &m, scales[i] * part->scale);
                gDPPipeSync(dl++);
                gDPSetPrimColor(dl++, 0, 0, 255, 255, 255, colors[i]);
                func_80055C00(&dl, obj->attachments[part->texture], 0x16, 0);
                gSPVertexSeg(dl++, (u32) part->vertices + seg, part->lastVertex);
                {
                    Gfx *_g = dl++;
                    _g->words.w0 = _SHIFTL(part->numTriangles * 16, 0, 16) | _SHIFTL(5, 24, 8) |
                                   _SHIFTL(((part->numTriangles - 1) << 4) | 1, 16, 8);
                    if (part) {} // part is always set (the table entry); splits the block as the ROM's code does
                    _g->words.w1 = (u32) part->triangles + seg;
                }
                i++;
                part++;
            } while (i < count);
        }
        mtx_pop(&dl);
        *dList = dl;
        *mtx = m;
    }
}

f32 get_distance_to_camera(f32 x, f32 y, f32 z);
void func_80069BE8(Gfx **dList, void *mesh, s32 flags, u8 alpha);
extern u8 D_800A0C2C[];

/* The joint matrix address is written as a pre-shifted f32 index (16 floats a matrix). */
/* JFG: draw a player's (up to four) effect meshes at their model points, farthest first, each with its joint
   matrix; then the module's extra effect (racer 0x550) if there is one. */
void func_8000C6E0(Gfx **dList, s32 arg1, Object *obj) {
    s16 i;
    s16 j;
    s16 count;
    s16 order[8];
    s16 alpha[8];
    u32 mtx[8];
    f32 depth[8];
    s32 eff;
    s32 effects[8];
    ObjectAttachment *model;
    Object_Racer *racer;
    f32 *point;

    racer = obj->racer;
    model = obj->attachments[0];
    for (i = 0, count = 0; i < 4; i++) {
        if (racer->effectAlpha[i] != 0 && (eff = racer->effects[i]) != 0) {
            point = (f32 *) ((racer->effectPoint[i] * 12) + (u32) model->point);
            order[count] = count;
            depth[count] = get_distance_to_camera(point[0], point[1], point[2]);
            effects[count] = eff;
            mtx[count] = (u32) ((f32 *) model->matrices[model->matrixIndex] + (racer->effectMtx[i] << 4));
            alpha[count] = racer->effectAlpha[i];
            count++;
        }
    }
    if (count > 0) {
        for (i = count - 1; i > 0; i--) {
            for (j = 0; j < i; j++) {
                if (depth[order[j + 1]] < depth[order[j]]) {
                    s16 tmp = order[j];
                    order[j] = order[j + 1];
                    order[j + 1] = tmp;
                }
            }
        }
        for (i = 0; i < count; i++) {
            fast3d_cmd((*dList)++, 0x01810040, mtx[order[i]] + 0x80000000);
            func_80069BE8(dList, (void *) effects[order[i]], 6, alpha[order[i]]);
        }
        fast3d_cmd((*dList)++, 0xBC00000A, 0);
    }
    if (racer->unk550 != 0) {
        func_80054530(dList, arg1, racer->unk550, &D_800A0C2C[racer->unk1 * 6], racer->unk544, (u8 *) racer + 0x78);
    }
}

extern u8 D_800A0C5C;
extern u8 D_800A0C60;
extern u8 D_800A0C64;
extern u8 D_800A0C68;

void func_8000C9B4(u8 red, u8 green, u8 blue, u8 alpha) {
    D_800A0C5C = red;
    D_800A0C60 = green;
    D_800A0C64 = blue;
    D_800A0C68 = alpha;
}

extern u8 D_800A0C6C;

void func_8000C9E8(s32 arg0) {
    D_800A0C6C = arg0;
}

void get_fog_settings(s32 playerID, s16 *near, s16 *far, s16 *unk, u8 *r, u8 *g, u8 *b, u8 *unk2);
s32 func_80054530(); // a module function (patched in by the runtime linker)

/* JFG: set the fog for drawing a type 0x18 object (its flash colour while its player's bit is set,
   counting the flash down), or let a module do it for type 0x82. The fog factor word (0x500, 0x500)
   goes through the playerID parameter, which this branch no longer needs. */
void obj_flash_fog_set(Object *obj, s32 playerID) {
    s16 near;
    s16 far;
    s16 unk;
    u8 r;
    u8 g;
    u8 b;
    u8 unk2;

    get_fog_settings(0, &near, &far, &unk, &r, &g, &b, &unk2);
    if (obj->behaviorId == 0x18) {
        Object_Racer *racer = obj->racer;
        s32 bit = 1 << playerID;
        playerID = (0x500 << 16) | 0x500;
        if (racer->fogFlags & bit) {
            gDPSetFogColor(gObjectCurrDisplayList++, D_800A0C5C, D_800A0C60, D_800A0C64, 255);
            gMoveWd(gObjectCurrDisplayList++, G_MW_FOG, G_MWO_FOG, playerID);
            if (D_800A0C6C) {
                racer->fogFlags &= ~bit;
                if (D_800A0C68 != 0) {
                    D_800A0C68--;
                    if (D_800A0C68 == 0) {
                        D_800A0C5C = 255;
                        D_800A0C60 = 50;
                        D_800A0C64 = 50;
                    }
                }
            }
        } else {
            gDPSetFogColor(gObjectCurrDisplayList++, r, g, b, 255);
            gSPFogPosition(gObjectCurrDisplayList++, near, far);
        }
    } else if (obj->behaviorId == 0x82) {
        func_80054530(&gObjectCurrDisplayList, obj, playerID);
    }
}

#ifdef NON_MATCHING
/* JFG: a player's data (behaviour 1), the fields func_8000CC64 reads */
typedef struct DrawPlayer53 {
    /* 0x000 */ s8 player;
    /* 0x001 */ s8 character;
    /* 0x002 */ u8 pad2[0x78 - 0x2];
    /* 0x078 */ f32 heldMtx[16]; // the held item's matrix (func_8000BE5C)
    /* 0x0B8 */ u8 padB8[0x10E - 0xB8];
    /* 0x10E */ s16 ownViewTimer; // > 0: drawn only in its own player's view
} DrawPlayer53;

/* JFG: a behaviour 0x18 object's data, the fields func_8000CC64 reads */
typedef struct DrawMarkTarget53 {
    /* 0x00 */ u8 pad0[0x24];
    /* 0x24 */ struct Object * N64P owner;
    /* 0x28 */ u8 pad28[0xA6 - 0x28];
    /* 0xA6 */ s16 unkA6; // <= 0: no marker lines
} DrawMarkTarget53;

/* JFG: the owner's data: the object ID obj_id_is_special tests */
typedef struct DrawMarkOwner53 {
    /* 0x00 */ u8 pad0[0x2C];
    /* 0x2C */ u16 objectID;
} DrawMarkOwner53;

/* Display-list addresses are 32-bit words; a host build converts through an integer of pointer size. */
#ifdef PORT_HOST
#define DRAW53_ADDR(p) ((u32) (__UINTPTR_TYPE__) (p))
#else
#define DRAW53_ADDR(p) ((u32) (p))
#endif

#ifdef PORT_HOST
/* MIPS cvt.w.s (as the ROM's float -> int conversions run): 0x7FFFFFFF for NaN and out of range */
static s32 draw53_f2i(f32 x) {
    if (x >= -2147483648.0f && x < 2147483648.0f) {
        return (s32) x;
    }
    return 0x7FFFFFFF;
}
#define DRAW53_F2I(x) draw53_f2i(x)
#else
#define DRAW53_F2I(x) ((s32) (x))
#endif

s32 cam_get_active_camera_id(void);
s32 obj_id_is_special(s32 objectID);
void fb_size(u32 *width, u32 *height);
void screen_line_add(s16 x1, s16 y1, s16 x2, s16 y2, u8 colour);
void func_8003D21C(ObjectAttachment *inst, ObjectModel53 *model, Object *obj, f32 scaleY, f32 offsetY);
void object_do_player_tumble(Object *this);
void object_undo_player_tumble(Object *obj);

/**
 * JFG: draw an object's model (the object types whose header unk1E is 0).
 * - A player (behaviour 1) whose ownViewTimer is set is drawn only in its own player's view.
 * - The camera's screen marker (obj->markMode): 6 sets the fog from the behaviour data's colour; 2, 3 and 4
 *   draw a square, a cross-hair with a square, or an octagon round the marked point (screen_line_add),
 *   red for a type 0x18 object whose owner is special, green otherwise; the marker's fog flashes on odd sizes.
 * - Past the header's farDistance the next attachment's model and vertices are drawn (unless that is past
 *   the last attachment).
 * - The attachment is posed (func_8003D21C, when the model has animations) and lit (func_800221F0); its
 *   textures are animated. Types 0x99, 0x8A and 0xA6 push their matrix in a module.
 * - The model is one display list (the transparent one below full opacity) or parts 0 to lastPart, each with
 *   its fog set (obj_flash_fog_set). Then the held item (types 1 and 0x33) and the fog are restored.
 * NON_MATCHING: a first body written from the ROM; R110: 641 rows (981/972 words), ROM frame with four pads.
 */
void func_8000CC64(Object *obj) {
    UNUSED s32 padT0;
    UNUSED s32 padT1;
    DrawPlayer53 *racer;
    ObjectAttachment *inst;
    ObjectAttachment *inst2;
    ObjectModel53 *model;
    ObjectModel53 *model2;
    Gfx *dl;
    UNUSED s32 padM;
    s32 i;
    s32 cam;
    UNUSED s32 padC;
    s32 far;
    s32 texFlag;
    s32 mode;
    s32 red;
    s32 green;
    s32 flags;
    s32 grey;
    f32 screenX;
    f32 screenY;
    f32 *pos;
    s16 sx;
    s16 sy;
    s16 size;
    s16 half;
    s16 d;
    u32 width;
    u32 height;
    u8 *colour;
    DrawMarkTarget53 *target;
    s16 near;
    s16 farFog;
    s16 unk;
    u8 r;
    u8 g;
    u8 b;
    u8 unk2;

    cam = cam_get_active_camera_id() & 3;
    if (obj->behaviorId == BHV_RACER && ((DrawPlayer53 *) obj->racer)->player != cam &&
        ((DrawPlayer53 *) obj->racer)->ownViewTimer > 0) {
        return;
    }
    inst = obj->attachments[obj->attachmentIndex];
    if (inst == NULL) {
        return;
    }
    model = inst->model;
    texFlag = FALSE;
    mode = obj->markMode[cam];
    if (mode == 6) {
        colour = (u8 *) obj->racer;
        gDPSetFogColor(gObjectCurrDisplayList++, colour[0], colour[1], colour[2], 255);
        gMoveWd(gObjectCurrDisplayList++, G_MW_FOG, G_MWO_FOG, (0x500 << 16) | 0x500);
    } else if (mode != 0) {
        size = obj->markSize[cam] * 2;
        if (obj->behaviorId == 0x18) {
            target = (DrawMarkTarget53 *) obj->racer;
        } else {
            target = NULL;
        }
        if (obj->unk97[cam] != 0xFF && obj->unk97[cam] >= obj->unk4C->count) {
            obj->unk97[cam] = 0xFF;
        }
        if (D_800A0C6C != 0 && obj->markSize[cam] < 8) {
            obj->markSize[cam]++;
        }
        if (obj->markMode[cam] != 5) {
            red = 0x32;
            green = 0xFF;
            if (target != NULL &&
                obj_id_is_special(((DrawMarkOwner53 *) target->owner->racer)->objectID)) {
                red = 0xFF;
                green = 0x32;
            }
            if ((obj->markSize[cam] & 1) && obj->behaviorId != 0x6C && obj->behaviorId != 0x82) {
                gDPSetFogColor(gObjectCurrDisplayList++, red, green, 0x32, 255);
                gMoveWd(gObjectCurrDisplayList++, G_MW_FOG, G_MWO_FOG, (0x500 << 16) | 0x500);
            }
            if (obj->markMode[cam] != 1 && (target == NULL || target->unkA6 > 0)) {
                if (obj->unk97[cam] == 0xFF) {
                    pos = obj->unk4C->pos;
                } else {
                    pos = obj->unk4C->points[obj->unk97[cam]].pos;
                }
                if (func_80041E58(pos[0], pos[1], pos[2], &screenX, &screenY, 1)) {
                    flags = 0;
                    if (red == 0xFF) {
                        flags = 0x10;
                    }
                    fb_size(&width, &height);
                    sx = DRAW53_F2I(screenX);
                    sy = DRAW53_F2I(screenY);
                    switch (obj->markMode[cam]) {
                        case 3: // a cross-hair to the screen's edges, then the square
                            screen_line_add(0, sy, sx - size, sy, flags);
                            screen_line_add(sx + size, sy, width - 1, sy, flags);
                            screen_line_add(sx, 0, sx, sy - size, flags);
                            screen_line_add(sx, sy + size, sx, height - 1, flags);
                            /* fallthrough */
                        case 2:
                            screen_line_add(sx - size, sy - size, sx + size, sy - size, flags);
                            screen_line_add(sx - size, sy + size, sx + size, sy + size, flags);
                            screen_line_add(sx - size, sy - size, sx - size, sy + size, flags);
                            screen_line_add(sx + size, sy - size, sx + size, sy + size, flags);
                            break;
                        case 4: // an octagon, at the size after this frame's growth
                            half = obj->markSize[cam] * 2;
                            d = DRAW53_F2I(half * 0.41421357f);
                            screen_line_add(sx - d, sy - half, sx + d, sy - half, flags);
                            screen_line_add(sx - d, sy + half, sx + d, sy + half, flags);
                            screen_line_add(sx - half, sy - d, sx - half, sy + d, flags);
                            screen_line_add(sx + half, sy - d, sx + half, sy + d, flags);
                            flags = (flags & 0xFFF0) | 2;
                            screen_line_add(sx - half, sy + d, sx - d, sy + half, flags);
                            screen_line_add(sx - half, sy - d, sx - d, sy - half, flags);
                            screen_line_add(sx + half, sy + d, sx + d, sy + half, flags);
                            screen_line_add(sx + half, sy - d, sx + d, sy - half, flags);
                            break;
                    }
                }
            }
        }
    }

    far = D_800A0A20;
    if (far == 0 && obj->header->farDistance > 0.0f) {
        if (obj->header->farDistance <
            -get_distance_to_camera(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position)) {
            far++;
        }
    }
    if (obj->attachmentIndex + far >= obj->header->numAttachments) {
        far = 0;
    }
    inst2 = obj->attachments[obj->attachmentIndex + far];
    model2 = inst2->model;
    if (obj->behaviorId == BHV_RACER) {
        racer = (DrawPlayer53 *) obj->racer;
        object_do_player_tumble(obj);
    } else {
        racer = NULL;
    }
    obj->vertices = inst->vertices;
    if (model->numAnims != 0) {
        if (inst->unkA != 0) {
            func_8003D21C(inst, model, obj, D_800F2E98, 0.0f);
            func_800221F0(obj, inst, obj->shade, (f32 *) inst->matrices[inst->matrixIndex]);
        }
    } else if (inst->unkA != 0) {
        if (model->hasTexAnims) {
            inst->matrixIndex ^= 1;
        }
        func_800221F0(obj, inst, obj->shade, (f32 *) inst->matrices[inst->matrixIndex]);
    }
    if (inst2 != inst && inst2->unkA != 0) {
        func_800221F0(obj, inst2, obj->shade, (f32 *) inst->matrices[inst->matrixIndex]);
        inst2->unkA = 0;
    }
    if (model->hasTexAnims) {
        if (inst->unkA != 0) {
            obj_tex_animate((struct ObjectTexAnimState *) obj, model, (struct ModelInstance53 *) inst, inst->unkA);
        }
        texFlag = TRUE;
    }
    inst->unkA = 0;
    if (racer != NULL) {
        object_undo_player_tumble(obj);
    }
    if (obj->opacity == 255) {
        dl = model2->dl;
    } else {
        dl = model2->dlTransparent;
    }
    if (obj->behaviorId == 7) {
        grey = (u8) ((ObjectTwinDraw *) obj->racer)->grey;
        gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, grey, grey, grey, obj->opacity);
    } else {
        gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, obj->opacity);
    }
    if (model->numAnims == 0) {
        if (obj->behaviorId == 0x99) {
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
        } else if (obj->behaviorId == 0x8A) {
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
        } else if (obj->behaviorId == 0xA6) {
            func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
        } else {
            mtx_cam_push(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj, D_800F2E98, 0.0f);
        }
    }
    fast3d_cmd(gObjectCurrDisplayList++,
               ((DRAW53_ADDR(inst->matrices[inst->matrixIndex]) + 0x80000000) & 0xFFFFFF) | 0xBF000000,
               DRAW53_ADDR(inst2->vertices) + 0x80000000);
    if (texFlag) {
        if (far != 0) {
            fast3d_cmd(gObjectCurrDisplayList++, 0x02000050, DRAW53_ADDR(D_A0838));
        } else {
            fast3d_cmd(gObjectCurrDisplayList++, 0x02000050,
                       DRAW53_ADDR(inst->texOffsets[inst->matrixIndex]) + 0x80000000);
        }
    }
    if (model->lastPart != 0) {
        for (i = 0; i <= model->lastPart; i++) {
            obj_flash_fog_set(obj, i);
            if (texFlag) {
                fast3d_cmd(gObjectCurrDisplayList++, 0x02000050, DRAW53_ADDR(D_A0838));
            }
            fast3d_cmd(gObjectCurrDisplayList++, 0x06000000, DRAW53_ADDR(model->parts[i]) + 0x80000000);
        }
    } else {
        fast3d_cmd(gObjectCurrDisplayList++, 0x06000000, DRAW53_ADDR(dl) + 0x80000000);
    }
    fast3d_cmd(gObjectCurrDisplayList++, 0xBF000000, 0);
    mtx_pop(&gObjectCurrDisplayList);
    rendermode_reset(&gObjectCurrDisplayList);
    if (obj->behaviorId == BHV_RACER) {
        func_8000BE5C(obj, inst, model,
                      ((MuzzleChar *) char_record_lookup(racer->player, racer->character))->unk70, racer->heldMtx);
    } else if (obj->behaviorId == 0x33) {
        if (obj->unk60 != NULL) {
            func_8000BE5C(obj, inst, model, obj->setupEntrance, (f32 *) obj->racer);
        }
    }
    if (obj->markMode[cam] != 0 || model->lastPart != 0) {
        get_fog_settings(cam_get_active_camera_id(), &near, &farFog, &unk, &r, &g, &b, &unk2);
        gDPSetFogColor(gObjectCurrDisplayList++, r, g, b, 255);
        if (farFog != near) {
            gSPFogPosition(gObjectCurrDisplayList++, near, farFog);
        } else {
            /* the ROM divides by zero here (break 7) */
            gMoveWd(gObjectCurrDisplayList++, G_MW_FOG, G_MWO_FOG, 0);
        }
    }
    gDPSetPrimColor(gObjectCurrDisplayList++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor(gObjectCurrDisplayList++, 255, 255, 255, 255);
    D_800A0A20 = 0;
}
#else
INCLUDE_ASM("asm/nonmatchings/53C0", func_8000CC64);
#endif

void render_object_parts(Object *obj);

/**
 * Set the draw pointers, then begin rendering the object.
 * JFG: no stack trace, and the scale is not saved.
 * Official Name: objPrintObject
 */
void render_object(Gfx **dList, Mtx **mtx, Vertex **verts, Object *obj) {
    if (obj->trans.flags & 0xC00) { // JFG's flag bits (DKR: OBJ_FLAGS_INVISIBLE | OBJ_FLAGS_SHADOW_ONLY)
        return;
    }
    gObjectCurrDisplayList = *dList;
    gObjectCurrMatrix = *mtx;
    gObjectCurrVertexList = *verts;
    render_object_parts(obj);
    *dList = gObjectCurrDisplayList;
    *mtx = gObjectCurrMatrix;
    *verts = gObjectCurrVertexList;
}

f32 func_80049C30(s32 angle); // cosine of a 16-bit angle

/**
 * JFG: no vehicle check (DKR's statement order; the clamp compares with an int 0 and goes through temp).
 * Official Name: objDoPlayerTumble
 */
void object_do_player_tumble(Object *this) {
    UNUSED s32 unused1;
    Object_Racer *sp_20;
    f32 tmp_f2;
    f32 offsetY;
    f32 tmp_f0;
    f32 temp;

    if (this->behaviorId == BHV_RACER) {
        sp_20 = this->racer;
        this->trans.y_rotation += sp_20->y_rotation_offset;
        this->trans.x_rotation += sp_20->x_rotation_offset;
        this->trans.z_rotation += sp_20->z_rotation_offset;
        offsetY = func_80049C30(sp_20->z_rotation_offset);
        tmp_f2 = offsetY;
        tmp_f0 = func_80049C30(sp_20->x_rotation_offset - sp_20->unk146) * tmp_f2;
        temp = (tmp_f0 < 0) ? 0.0f : tmp_f0 * tmp_f0;
        temp = (1.0f - temp) * 24.0f + sp_20->unk64;
        offsetY = temp;
        this->trans.y_position = this->trans.y_position + offsetY;
        gObjectOffsetY = offsetY;
    }
}

/**
 * Official Name: objUndoPlayerTumble
 */
void object_undo_player_tumble(Object *obj) {
    if (obj->behaviorId == BHV_RACER) {
        Object_Racer *racer = obj->racer;
        obj->trans.y_rotation -= racer->y_rotation_offset;
        obj->trans.x_rotation -= racer->x_rotation_offset;
        obj->trans.z_rotation -= racer->z_rotation_offset;
        obj->trans.y_position -= gObjectOffsetY;
    }
}

extern f32 D_800F2E98;

void obj_render_scale_set(Object *obj) {
    f32 scale = 1.0f;
    if (obj->behaviorId == BHV_RACER) {
        Object_Racer *racer = obj->racer;
        scale = racer->unk48;
        racer->unk197 = 30;
    }
    D_800F2E98 = scale;
}

void obj_draw_twin(Object *obj);
void func_8000B46C(Object *obj);
void func_8000CC64(Object *obj);
void func_8000AA34(Object *obj);
s32 func_80054530(); // a module function (patched in by the runtime linker)

/**
 * Determine which model type the object is using, then call the related function to render it.
 * JFG: some object types are drawn by modules or their own functions; no undo afterwards.
 * DKR: render_object_parts
 */
void render_object_parts(Object *obj) {
    f32 y;

    obj_render_scale_set(obj);
    if (obj->behaviorId == 0x72) {
        func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
    } else if (obj->behaviorId == 0x4E) {
        func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, obj);
    } else if (obj->behaviorId == 0x81) {
        func_80054530(&gObjectCurrDisplayList, &gObjectCurrMatrix, &gObjectCurrVertexList, obj);
    } else if (obj->behaviorId == 7) {
        obj_draw_twin(obj);
    } else if (obj->behaviorId == 0x7A) {
        y = obj->trans.y_position;
        obj->trans.y_position += 40.0f;
        func_8000CC64(obj);
        obj->trans.y_position = y;
    } else {
        switch (obj->header->unk1E) {
            case 0:
                func_8000CC64(obj);
                break;
            case 1:
                func_8000B46C(obj);
                break;
            case 4:
                func_8000AA34(obj);
                break;
        }
    }
}

/* JFG: scroll the texture coordinates of the triangles using the header's scroll texture, in one
   attachment's model or all of them (each axis only when it moves).
   DKR: func_80014090 */
void object_uv_offsets_update(Object *obj, s32 updateRate) {
    ObjectHeader *objHeader;
    s16 width;
    s16 height;
    s32 i;
    s32 j;
    s32 k;
    s32 end;
    s16 texIndex;
    s16 first;
    ObjectModel53 *objMdl;
    ObjectAttachment *modInst;
    Triangle *tri;
    s16 du;
    s16 dv;
    s16 newU1;
    s16 newU2;
    s16 newV1;
    s16 newV2;

    objHeader = obj->header;
    du = objHeader->scrollU * updateRate;
    dv = objHeader->scrollV * updateRate;
    first = objHeader->scrollModel;
    texIndex = objHeader->scrollTexture;
    if ((first == 0xFF) || (first < objHeader->numAttachments)) {
        if (first == 0xFF) {
            end = objHeader->numAttachments;
            first = 0;
        } else {
            end = first + 1;
        }
        for (i = first; i < end; i++) {
            modInst = obj->attachments[i];
            objMdl = modInst->model;
            if (texIndex < objMdl->numberOfTextures) {
                width = objMdl->textures[texIndex].texture->width << 5;
                height = objMdl->textures[texIndex].texture->height << 5;
                for (j = 0; j < objMdl->numberOfBatches; j++) {
                    if (texIndex == objMdl->batches[j].textureIndex) {
                        for (k = objMdl->batches[j].facesOffset; k < objMdl->batches[j + 1].facesOffset; k++) {
                            tri = &objMdl->triangles[k];
                            if (du != 0) {
                                newU1 = tri->uv[1][0] - tri->uv[0][0];
                                newU2 = tri->uv[2][0] - tri->uv[0][0];
                                tri->uv[0][0] = (tri->uv[0][0] + du) & (s16) (width - 1);
                                tri->uv[1][0] = tri->uv[0][0] + newU1;
                                tri->uv[2][0] = tri->uv[0][0] + newU2;
                            }
                            if (dv != 0) {
                                newV1 = tri->uv[1][1] - tri->uv[0][1];
                                newV2 = tri->uv[2][1] - tri->uv[0][1];
                                tri->uv[0][1] = (tri->uv[0][1] + dv) & (s16) (height - 1);
                                tri->uv[1][1] = tri->uv[0][1] + newV1;
                                tri->uv[2][1] = tri->uv[0][1] + newV2;
                            }
                        }
                    }
                }
            }
        }
    }
}

/**
 * Sort the object list so the objects whose header has flag 1 come first; returns where the
 * others start (cached in D_800F2CC2).
 * JFG: no particle checks.
 * DKR: get_first_active_object
 */
s32 get_first_active_object(s32 *retObjCount) {
    s32 i, j;
    s32 minIndex, maxIndex;
    s32 breakLoop;

    *retObjCount = gObjectCount;
    if (D_800F2CC2 != 0) {
        // Already sorted
        return D_800F2CC2;
    }

    i = gObjectListStart;
    j = gObjectCount - 1;
    minIndex = i;
    maxIndex = j;

    while (i <= j) {
        breakLoop = 0;
        while (i <= maxIndex && breakLoop == 0) {
            if (gObjPtrList[i]->header->flags & 1) {
                i++;
            } else {
                breakLoop = -1;
            }
        }

        breakLoop = 0;
        while (j >= minIndex && breakLoop == 0) {
            if (!(gObjPtrList[j]->header->flags & 1)) {
                j--;
            } else {
                breakLoop = -1;
            }
        }

        if (i < j) {
            // Swap active and inactive objects
            Object *tempObject = gObjPtrList[i];
            gObjPtrList[i] = gObjPtrList[j];
            gObjPtrList[j] = tempObject;
            i++;
            j--;
        }
    }

    D_800F2CC2 = i;
    return i;
}

f32 get_distance_to_camera(f32 x, f32 y, f32 z);

/**
 * Sort the objects from first to last by their distance to the camera (nearest last).
 * JFG: every object's distance is the view depth, walked by pointer; each pass is one shorter.
 * DKR: sort_objects_by_dist
 */
void sort_objects_by_dist(s32 startIndex, s32 lastIndex) {
    s32 n;
    s32 i;
    s32 sorted;
    Object *obj;
    Object *next;
    Object **list;

    n = lastIndex - startIndex;
    if (n <= 0) {
        return;
    }
    list = &gObjPtrList[startIndex];
    i = lastIndex - startIndex + 1;
    while (i != 0) {
        obj = *list++;
        if (obj != NULL) {
            obj->distanceToCamera =
                -get_distance_to_camera(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position);
        }
        i--;
    }
    do {
        i = n;
        list = &gObjPtrList[startIndex];
        obj = *list;
        n--;
        sorted = TRUE;
        do {
            next = list[1];
            if (next->distanceToCamera < obj->distanceToCamera) {
                list[0] = next;
                list[1] = obj;
                sorted = FALSE;
            } else {
                obj = next;
            }
            list++;
        } while (--i != 0);
    } while (!sorted && n != 0);
}

/**
 * Returns the group of racer objects.
 * Official Name: objGetPlayerlist
 */
Object **get_racer_objects(s32 *numRacers) {
    *numRacers = gNumRacers;
    return *gRacers;
}

extern s32 D_800F2D1C;
extern void * N64P * N64P D_800F2D18;

void obj_queue_add(void *obj) {
    D_800F2D18[D_800F2D1C] = obj;
    D_800F2D1C++;
}

extern s32 D_800F2D1C;
extern void * N64P * N64P D_800F2D18;

void **obj_queue_get(s32 *count) {
    *count = D_800F2D1C;
    return D_800F2D18;
}

/**
 * Returns the racer object specified by the player ID.
 * Official name: objGetPlayerNo
 */
Object *get_racer_object_by_port(s32 index) {
    if (gNumRacers == 0) {
        return NULL;
    }
    if (index < 0 || index >= gNumRacers) {
        return NULL;
    }
    return gRacersByPort[index];
}

/**
 * Take the normalised length of the position set by the perspective and set the world angle for the envmap.
 * Official name: setObjectViewNormal
 */
void update_envmap_position(f32 x, f32 y, f32 z) {
    f32 vecLength = sqrtf((x * x) + (y * y) + (z * z));
    f32 normalizedLength;
    if (vecLength != 0.0f) {
        normalizedLength = -8192.0f / vecLength;
        x *= normalizedLength;
        y *= normalizedLength;
        z *= normalizedLength;
    }
    gEnvmapPos[0].x = x;
    gEnvmapPos[0].y = y;
    gEnvmapPos[0].z = z;
}

/**
 * Returns a pointer to the asset in the misc. section. If index is out of range, then this
 * function just returns the pointer to gAssetsMiscSection.
 * Official name: objGetTable
 */
s32 *get_misc_asset(s32 index) {
    if (index < 0 || index >= gAssetsMiscTableLength) {
        return gAssetsMiscSection;
    }
    return (s32 *) &gAssetsMiscSection[gAssetsMiscTable[index]];
}

extern s16 D_800F2CC0;

void func_8000E674(s32 arg0) {
    D_800F2CC0 = arg0;
}

/**
 * Return the size of the object's property data, and point the object at it (DKR get_object_property_size,
 * JFG's types and sizes). Some types align it to 16 or 8 bytes.
 */
s32 get_object_property_size(Object *obj, void *entry) {
    s32 pad;
    ObjectAttachment *attach;
    ObjectModel53 *model;
    s32 size = 0;

    obj->racer = (Object_Racer *) entry;

    switch (obj->header->unk1C) {
        case 2:
            size = 0xB4;
            break;
        case 1:
            size = 0x5F0;
            break;
        case 7:
            size = 0x4C;
            break;
        case 67:
            size = 0x10;
            break;
        case 60:
            size = 0x1;
            break;
        case 8:
            size = 0x18;
            break;
        case 34:
            size = 0xC;
            break;
        case 45:
            size = 0x10;
            break;
        case 148:
            size = 0x14;
            break;
        case 35:
            size = 0xC;
            break;
        case 55:
            attach = obj->attachments[obj->attachmentIndex];
            model = attach->model;
            size = model->unk2D * 0x28 + 0x30;
            break;
        case 22:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0x118);
            break;
        case 20:
            size = 0x4C;
            break;
        case 77:
            size = 0x10;
            break;
        case 18:
            size = 0x50;
            break;
        case 162:
            pad = (s32) entry & 7;
            if (pad) {
                size = 8 - pad;
            }
            obj->racer = (Object_Racer *) ((s32) entry + size);
            size += 0x88;
            break;
        case 152:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0xA88);
            break;
        case 63:
            size = 0x2;
            break;
        case 69:
            size = 0x4;
            break;
        case 158:
            size = 0x3C;
            break;
        case 159:
            size = 0x18;
            break;
        case 160:
            size = 0x18;
            break;
        case 155:
            size = 0x10;
            break;
        case 161:
            size = 0x10;
            break;
        case 153:
            size = 0x88;
            break;
        case 135:
            size = 0x4;
            break;
        case 154:
            size = 0x34;
            break;
        case 157:
            size = 0x98;
            break;
        case 156:
            size = 0x8;
            break;
        case 23:
            size = 0x94;
            break;
        case 24:
            size = 0xCC;
            break;
        case 44:
            size = 0x4;
            break;
        case 149:
            size = 0xC;
            break;
        case 27:
            size = 0x12;
            break;
        case 56:
            size = 0x10;
            break;
        case 40:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0x1DC);
            break;
        case 41:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0x700);
            break;
        case 39:
            size = ((u8 *) obj->levelEntry)[0x32] * 2 + ((u8 *) obj->levelEntry)[0x31] + 0x30;
            break;
        case 38:
            size = 0x34;
            break;
        case 19:
            size = 0x30;
            break;
        case 147:
            size = 0x10;
            break;
        case 51:
            size = 0x60;
            break;
        case 68:
            size = 0xD0;
            break;
        case 36:
            size = 0x2C;
            break;
        case 37:
            size = 0x24;
            break;
        case 64:
            size = 0x20;
            break;
        case 70:
            size = 0x58;
            break;
        case 71:
            size = 0x8;
            break;
        case 72:
            size = 0x14;
            break;
        case 73:
            size = 0x10;
            break;
        case 75:
            size = 0x10;
            break;
        case 76:
            size = 0x20;
            break;
        case 78:
            pad = (s32) entry & 7;
            if (pad) {
                size = 8 - pad;
            }
            obj->racer = (Object_Racer *) ((s32) entry + size);
            size += 0x60;
            break;
        case 66:
            size = 0xA;
            break;
        case 141:
            size = 0x10;
            break;
        case 82:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0x508);
            break;
        case 88:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0xFCC);
            break;
        case 163:
            size = 0x1C;
            break;
        case 166: case 167:
            size = 0xB0;
            break;
        case 89:
            size = 0x20;
            break;
        case 90:
            size = 0x38;
            break;
        case 61:
            size = 0x18;
            break;
        case 92:
            size = 0x1C;
            break;
        case 91:
            size = 0x20;
            break;
        case 93:
            size = 0x20;
            break;
        case 94:
            size = 0xC;
            break;
        case 95: case 150:
            size = 0xC0;
            break;
        case 98:
            size = 0x24;
            break;
        case 104:
            size = 0x18;
            break;
        case 100:
            size = 0x18;
            break;
        case 105:
            size = 0x10;
            break;
        case 84: case 168:
            size = 0x10;
            break;
        case 108:
            size = 0xCC;
            break;
        case 111:
            size = 0xE;
            break;
        case 151:
            size = 0x78;
            break;
        case 113:
            size = 0x4;
            break;
        case 114:
            size = 0xC;
            break;
        case 118:
            size = 0x20;
            break;
        case 119: case 120:
            size = 0x8;
            break;
        case 121:
            size = 0x40;
            break;
        case 123:
            size = 0x8;
            break;
        case 124:
            size = 0x20;
            break;
        case 125:
            size = 0x20;
            break;
        case 83:
            size = 0x14;
            break;
        case 127:
            size = 0x8;
            break;
        case 128:
            size = 0x10;
            break;
        case 129:
            size = 0x18;
            break;
        case 99:
            size = 0x4;
            break;
        case 130:
            size = 0xB0;
            break;
        case 169:
            size = 0x24;
            break;
        case 170:
            size = 0x8;
            break;
        case 172:
            size = 0x8;
            break;
        case 171:
            size = 0x18;
            break;
        case 137:
            size = 0x10;
            break;
        case 138:
            size = 0x14;
            break;
        case 173:
            size = 0x8;
            break;
        case 139:
            size = 0x1C;
            break;
        case 174:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0x6E8);
            break;
        case 142:
            size = 0x4;
            break;
        case 132:
            size = 0x30;
            break;
        case 133:
            size = 0x50;
            break;
        case 136:
            size = 0x158;
            break;
        case 143:
            size = 0x30;
            break;
        case 145:
            size = 0x20;
            break;
        case 146:
            pad = 0x10 - ((s32) entry & 0xF);
            obj->racer = (Object_Racer *) ((s32) entry + pad);
            size = (pad + 0x6C0);
            break;
        case 58:
            size = 0x6;
            break;

        default:
            obj->racer = NULL;
            break;
    }

    return (size & ~3) + 4;
}

void func_8002F5F0(Object *obj, void *entry);
void func_80032130(Object *obj, void *entry);
void func_800252EC(Object *obj, void *entry, s32 param); // DKR: obj_init_animator
void obj_init_torch_mist(Object *obj, void *entry);
void obj_init_scaled_by_radius(Object *obj, void *entry);
void func_800274FC(Object *obj, void *entry);
void obj_init_light_object(Object *obj, void *entry);
void func_800275CC(Object *obj, void *entry);
void obj_init_col_vertices(Object *obj, void *entry);
void chroma_sprite_reset(Object *obj, void *entry);
void corona_from_level_entry(Object *obj);
void func_800275E8(Object *obj, void *entry);
void obj_init_mover(Object *obj, void *entry);
void obj_init_spray(Object *obj, void *entry);
void drift_object_init(Object *obj, void *entry);
void obj_init_timer(Object *obj, void *entry);
void obj_init_model_swap(Object *obj, void *entry);
void func_800270D4(Object *obj, void *entry);
void func_8007E4A0(Object *obj);

/**
 * Run when an object is created: its type's init function (DKR run_object_init_func; JFG's types, most of
 * them in runlink modules), then set up its collision if it has any. `param` goes to the animator's init, as in
 * DKR (spawn_object passes 0).
 */
#ifdef PORT_HOST
/* The host's twin: the ROM's function never writes a2, so every module init it calls through the trap gets
   `param` as a third argument (spawn_object passes 0), and some read it (m066, m076, m080, m087, m104, m136's
   00E30 and 014C0). A host call passes only obj and entry, and those inits read whatever the stack held.
   Here `param` is passed on to each module init. */
void run_object_init_func(Object *obj, void *entry, s32 param) {
    obj->behaviorId = obj->header->unk1C;
    switch (obj->behaviorId) {
        case 2:
            func_8002F5F0(obj, entry);
            break;
        case 1:
            func_80032130(obj, entry);
            break;
        case 3: case 4: case 5:
            func_80054530(obj, entry, param);
            break;
        case 20:
            func_80054530(obj, entry, param);
            break;
        case 77:
            func_80054530(obj, entry, param);
            break;
        case 34:
            func_800252EC(obj, entry, param);
            break;
        case 8:
            func_80054530(obj, entry, param);
            break;
        case 45:
            func_80054530(obj, entry, param);
            break;
        case 148:
            func_80054530(obj, entry, param);
            break;
        case 17:
            func_80054530(obj, entry, param);
            break;
        case 6:
            func_80054530(obj, entry, param);
            break;
        case 7:
            func_80054530(obj, entry, param);
            break;
        case 67:
            func_80054530(obj, entry, param);
            break;
        case 60:
            func_80054530(obj, entry, param);
            break;
        case 9:
            func_80054530(obj, entry, param);
            break;
        case 10:
            func_80054530(obj, entry, param);
            break;
        case 57: case 62:
            obj_init_torch_mist(obj, entry);
            break;
        case 58:
            obj_init_scaled_by_radius(obj, entry);
            break;
        case 35:
            func_80054530(obj, entry, param);
            break;
        case 30:
            func_80054530(obj, entry, param);
            break;
        case 16:
            func_80054530(obj, entry, param);
            break;
        case 11:
            func_80054530(obj, entry, param);
            break;
        case 12:
            func_80054530(obj, entry, param);
            break;
        case 13:
            func_80054530(obj, entry, param);
            break;
        case 14:
            func_80054530(obj, entry, param);
            break;
        case 22:
            func_80054530(obj, entry, param);
            break;
        case 48: case 49:
            func_800274FC(obj, entry);
            break;
        case 54:
            func_80054530(obj, entry, param);
            break;
        case 55:
            func_80054530(obj, entry, param);
            break;
        case 32:
            func_80054530(obj, entry, param);
            break;
        case 21:
            func_80054530(obj, entry, param);
            break;
        case 18:
            func_80054530(obj, entry, param);
            break;
        case 39:
            obj_init_light_object(obj, entry);
            break;
        case 162:
            func_80054530(obj, entry, param);
            break;
        case 63:
            func_800275CC(obj, entry);
            break;
        case 152:
            func_80054530(obj, entry, param);
            break;
        case 69:
            func_80054530(obj, entry, param);
            break;
        case 158:
            func_80054530(obj, entry, param);
            break;
        case 159:
            func_80054530(obj, entry, param);
            break;
        case 160:
            func_80054530(obj, entry, param);
            break;
        case 155:
            func_80054530(obj, entry, param);
            break;
        case 161:
            func_80054530(obj, entry, param);
            break;
        case 153:
            func_80054530(obj, entry, param);
            break;
        case 135:
            func_80054530(obj, entry, param);
            break;
        case 154:
            func_80054530(obj, entry, param);
            break;
        case 157:
            func_80054530(obj, entry, param);
            break;
        case 156:
            func_80054530(obj, entry, param);
            break;
        case 23:
            func_80054530(obj, entry, param);
            break;
        case 24:
            func_80054530(obj, entry, param);
            break;
        case 149:
            func_80054530(obj, entry, param);
            break;
        case 27:
            func_80054530(obj, entry, param);
            break;
        case 56:
            func_80054530(obj, entry, param);
            break;
        case 40:
            obj_init_col_vertices(obj, entry);
            break;
        case 41:
            func_80054530(obj, entry, param);
            break;
        case 38:
            chroma_sprite_reset(obj, entry);
            break;
        case 19:
            func_80054530(obj, entry, param);
            break;
        case 43:
            func_80054530(obj, entry, param);
            break;
        case 61:
            func_80054530(obj, entry, param);
            break;
        case 66:
            func_80054530(obj, entry, param);
            break;
        case 65:
            corona_from_level_entry(obj);
            break;
        case 68:
            func_80054530(obj, entry, param);
            break;
        case 36:
            func_80054530(obj, entry, param);
            break;
        case 37:
            func_80054530(obj, entry, param);
            break;
        case 64:
            func_800275E8(obj, entry);
            break;
        case 70:
            func_80054530(obj, entry, param);
            break;
        case 71:
            func_80054530(obj, entry, param);
            break;
        case 73:
            obj_init_mover(obj, entry);
            break;
        case 74:
            obj_init_spray(obj, entry);
            break;
        case 75:
            drift_object_init(obj, entry);
            break;
        case 76:
            func_80054530(obj, entry, param);
            break;
        case 78:
            func_80054530(obj, entry, param);
            break;
        case 80:
            obj_init_timer(obj, entry);
            break;
        case 81:
            func_80054530(obj, entry, param);
            break;
        case 82:
            func_80054530(obj, entry, param);
            break;
        case 88:
            func_80054530(obj, entry, param);
            break;
        case 83:
            func_80054530(obj, entry, param);
            break;
        case 85:
            func_80054530(obj, entry, param);
            break;
        case 86:
            func_80054530(obj, entry, param);
            break;
        case 163:
            func_80054530(obj, entry, param);
            break;
        case 87:
            func_80054530(obj, entry, param);
            break;
        case 166: case 167:
            func_80054530(obj, entry, param);
            break;
        case 84: case 168:
            func_80054530(obj, entry, param);
            break;
        case 89:
            func_80054530(obj, entry, param);
            break;
        case 51:
            obj_init_model_swap(obj, entry);
            break;
        case 147:
            func_800270D4(obj, entry);
            break;
        case 90:
            func_80054530(obj, entry, param);
            break;
        case 92:
            func_80054530(obj, entry, param);
            break;
        case 91:
            func_80054530(obj, entry, param);
            break;
        case 93:
            func_80054530(obj, entry, param);
            break;
        case 141:
            func_80054530(obj, entry, param);
            break;
        case 94:
            func_80054530(obj, entry, param);
            break;
        case 59:
            func_80054530(obj, entry, param);
            break;
        case 95: case 150:
            func_80054530(obj, entry, param);
            break;
        case 164:
            func_80054530(obj, entry, param);
            break;
        case 165:
            func_80054530(obj, entry, param);
            break;
        case 96:
            func_80054530(obj, entry, param);
            break;
        case 98:
            func_80054530(obj, entry, param);
            break;
        case 100:
            func_80054530(obj, entry, param);
            break;
        case 99:
            func_80054530(obj, entry, param);
            break;
        case 102:
            func_80054530(obj, entry, param);
            break;
        case 103:
            func_80054530(obj, entry, param);
            break;
        case 104:
            func_80054530(obj, entry, param);
            break;
        case 105:
            func_80054530(obj, entry, param);
            break;
        case 107:
            func_80054530(obj, entry, param);
            break;
        case 106:
            func_80054530(obj, entry, param);
            break;
        case 151:
            func_80054530(obj, entry, param);
            break;
        case 110:
            func_80054530(obj, entry, param);
            break;
        case 111:
            func_80054530(obj, entry, param);
            break;
        case 112:
            func_80054530(obj, entry, param);
            break;
        case 113:
            func_80054530(obj, entry, param);
            break;
        case 114:
            func_80054530(obj, entry, param);
            break;
        case 116:
            func_80054530(obj, entry, param);
            break;
        case 117:
            func_80054530(obj, entry, param);
            break;
        case 118:
            func_80054530(obj, entry, param);
            break;
        case 119:
            func_80054530(obj, entry, param);
            break;
        case 120:
            func_80054530(obj, entry, param);
            break;
        case 121:
            func_80054530(obj, entry, param);
            break;
        case 122:
            func_80054530(obj, entry, param);
            break;
        case 123:
            func_80054530(obj, entry, param);
            break;
        case 124:
            func_80054530(obj, entry, param);
            break;
        case 125:
            func_80054530(obj, entry, param);
            break;
        case 127:
            func_80054530(obj, entry, param);
            break;
        case 128:
            func_80054530(obj, entry, param);
            break;
        case 129:
            func_80054530(obj, entry, param);
            break;
        case 130:
            func_80054530(obj, entry, param);
            break;
        case 169:
            func_80054530(obj, entry, param);
            break;
        case 170:
            func_80054530(obj, entry, param);
            break;
        case 172:
            func_80054530(obj, entry, param);
            break;
        case 171:
            func_80054530(obj, entry, param);
            break;
        case 137:
            func_80054530(obj, entry, param);
            break;
        case 138:
            func_80054530(obj, entry, param);
            break;
        case 173:
            func_80054530(obj, entry, param);
            break;
        case 139:
            func_80054530(obj, entry, param);
            break;
        case 174:
            func_80054530(obj, entry, param);
            break;
        case 142:
            func_80054530(obj, entry, param);
            break;
        case 132:
            func_80054530(obj, entry, param);
            break;
        case 133:
            func_80054530(obj, entry, param);
            break;
        case 134:
            func_80054530(obj, entry, param);
            break;
        case 136:
            func_80054530(obj, entry, param);
            break;
        case 143:
            func_80054530(obj, entry, param);
            break;
        case 145:
            func_80054530(obj, entry, param);
            break;
        case 146:
            func_80054530(obj, entry, param);
            break;
    }
    if (obj->unk5C != NULL) {
        func_8007E4A0(obj);
    }
}
#else
void run_object_init_func(Object *obj, void *entry, s32 param) {
    obj->behaviorId = obj->header->unk1C;
    switch (obj->behaviorId) {
        case 2:
            func_8002F5F0(obj, entry);
            break;
        case 1:
            func_80032130(obj, entry);
            break;
        case 3: case 4: case 5:
            func_80054530(obj, entry);
            break;
        case 20:
            func_80054530(obj, entry);
            break;
        case 77:
            func_80054530(obj, entry);
            break;
        case 34:
            func_800252EC(obj, entry, param);
            break;
        case 8:
            func_80054530(obj, entry);
            break;
        case 45:
            func_80054530(obj, entry);
            break;
        case 148:
            func_80054530(obj, entry);
            break;
        case 17:
            func_80054530(obj, entry);
            break;
        case 6:
            func_80054530(obj, entry);
            break;
        case 7:
            func_80054530(obj, entry);
            break;
        case 67:
            func_80054530(obj, entry);
            break;
        case 60:
            func_80054530(obj, entry);
            break;
        case 9:
            func_80054530(obj, entry);
            break;
        case 10:
            func_80054530(obj, entry);
            break;
        case 57: case 62:
            obj_init_torch_mist(obj, entry);
            break;
        case 58:
            obj_init_scaled_by_radius(obj, entry);
            break;
        case 35:
            func_80054530(obj, entry);
            break;
        case 30:
            func_80054530(obj, entry);
            break;
        case 16:
            func_80054530(obj, entry);
            break;
        case 11:
            func_80054530(obj, entry);
            break;
        case 12:
            func_80054530(obj, entry);
            break;
        case 13:
            func_80054530(obj, entry);
            break;
        case 14:
            func_80054530(obj, entry);
            break;
        case 22:
            func_80054530(obj, entry);
            break;
        case 48: case 49:
            func_800274FC(obj, entry);
            break;
        case 54:
            func_80054530(obj, entry);
            break;
        case 55:
            func_80054530(obj, entry);
            break;
        case 32:
            func_80054530(obj, entry);
            break;
        case 21:
            func_80054530(obj, entry);
            break;
        case 18:
            func_80054530(obj, entry);
            break;
        case 39:
            obj_init_light_object(obj, entry);
            break;
        case 162:
            func_80054530(obj, entry);
            break;
        case 63:
            func_800275CC(obj, entry);
            break;
        case 152:
            func_80054530(obj, entry);
            break;
        case 69:
            func_80054530(obj, entry);
            break;
        case 158:
            func_80054530(obj, entry);
            break;
        case 159:
            func_80054530(obj, entry);
            break;
        case 160:
            func_80054530(obj, entry);
            break;
        case 155:
            func_80054530(obj, entry);
            break;
        case 161:
            func_80054530(obj, entry);
            break;
        case 153:
            func_80054530(obj, entry);
            break;
        case 135:
            func_80054530(obj, entry);
            break;
        case 154:
            func_80054530(obj, entry);
            break;
        case 157:
            func_80054530(obj, entry);
            break;
        case 156:
            func_80054530(obj, entry);
            break;
        case 23:
            func_80054530(obj, entry);
            break;
        case 24:
            func_80054530(obj, entry);
            break;
        case 149:
            func_80054530(obj, entry);
            break;
        case 27:
            func_80054530(obj, entry);
            break;
        case 56:
            func_80054530(obj, entry);
            break;
        case 40:
            obj_init_col_vertices(obj, entry);
            break;
        case 41:
            func_80054530(obj, entry);
            break;
        case 38:
            chroma_sprite_reset(obj, entry);
            break;
        case 19:
            func_80054530(obj, entry);
            break;
        case 43:
            func_80054530(obj, entry);
            break;
        case 61:
            func_80054530(obj, entry);
            break;
        case 66:
            func_80054530(obj, entry);
            break;
        case 65:
            corona_from_level_entry(obj);
            break;
        case 68:
            func_80054530(obj, entry);
            break;
        case 36:
            func_80054530(obj, entry);
            break;
        case 37:
            func_80054530(obj, entry);
            break;
        case 64:
            func_800275E8(obj, entry);
            break;
        case 70:
            func_80054530(obj, entry);
            break;
        case 71:
            func_80054530(obj, entry);
            break;
        case 73:
            obj_init_mover(obj, entry);
            break;
        case 74:
            obj_init_spray(obj, entry);
            break;
        case 75:
            drift_object_init(obj, entry);
            break;
        case 76:
            func_80054530(obj, entry);
            break;
        case 78:
            func_80054530(obj, entry);
            break;
        case 80:
            obj_init_timer(obj, entry);
            break;
        case 81:
            func_80054530(obj, entry);
            break;
        case 82:
            func_80054530(obj, entry);
            break;
        case 88:
            func_80054530(obj, entry);
            break;
        case 83:
            func_80054530(obj, entry);
            break;
        case 85:
            func_80054530(obj, entry);
            break;
        case 86:
            func_80054530(obj, entry);
            break;
        case 163:
            func_80054530(obj, entry);
            break;
        case 87:
            func_80054530(obj, entry);
            break;
        case 166: case 167:
            func_80054530(obj, entry);
            break;
        case 84: case 168:
            func_80054530(obj, entry);
            break;
        case 89:
            func_80054530(obj, entry);
            break;
        case 51:
            obj_init_model_swap(obj, entry);
            break;
        case 147:
            func_800270D4(obj, entry);
            break;
        case 90:
            func_80054530(obj, entry);
            break;
        case 92:
            func_80054530(obj, entry);
            break;
        case 91:
            func_80054530(obj, entry);
            break;
        case 93:
            func_80054530(obj, entry);
            break;
        case 141:
            func_80054530(obj, entry);
            break;
        case 94:
            func_80054530(obj, entry);
            break;
        case 59:
            func_80054530(obj, entry);
            break;
        case 95: case 150:
            func_80054530(obj, entry);
            break;
        case 164:
            func_80054530(obj, entry);
            break;
        case 165:
            func_80054530(obj, entry);
            break;
        case 96:
            func_80054530(obj, entry);
            break;
        case 98:
            func_80054530(obj, entry);
            break;
        case 100:
            func_80054530(obj, entry);
            break;
        case 99:
            func_80054530(obj, entry);
            break;
        case 102:
            func_80054530(obj, entry);
            break;
        case 103:
            func_80054530(obj, entry);
            break;
        case 104:
            func_80054530(obj, entry);
            break;
        case 105:
            func_80054530(obj, entry);
            break;
        case 107:
            func_80054530(obj, entry);
            break;
        case 106:
            func_80054530(obj, entry);
            break;
        case 151:
            func_80054530(obj, entry);
            break;
        case 110:
            func_80054530(obj, entry);
            break;
        case 111:
            func_80054530(obj, entry);
            break;
        case 112:
            func_80054530(obj, entry);
            break;
        case 113:
            func_80054530(obj, entry);
            break;
        case 114:
            func_80054530(obj, entry);
            break;
        case 116:
            func_80054530(obj, entry);
            break;
        case 117:
            func_80054530(obj, entry);
            break;
        case 118:
            func_80054530(obj, entry);
            break;
        case 119:
            func_80054530(obj, entry);
            break;
        case 120:
            func_80054530(obj, entry);
            break;
        case 121:
            func_80054530(obj, entry);
            break;
        case 122:
            func_80054530(obj, entry);
            break;
        case 123:
            func_80054530(obj, entry);
            break;
        case 124:
            func_80054530(obj, entry);
            break;
        case 125:
            func_80054530(obj, entry);
            break;
        case 127:
            func_80054530(obj, entry);
            break;
        case 128:
            func_80054530(obj, entry);
            break;
        case 129:
            func_80054530(obj, entry);
            break;
        case 130:
            func_80054530(obj, entry);
            break;
        case 169:
            func_80054530(obj, entry);
            break;
        case 170:
            func_80054530(obj, entry);
            break;
        case 172:
            func_80054530(obj, entry);
            break;
        case 171:
            func_80054530(obj, entry);
            break;
        case 137:
            func_80054530(obj, entry);
            break;
        case 138:
            func_80054530(obj, entry);
            break;
        case 173:
            func_80054530(obj, entry);
            break;
        case 139:
            func_80054530(obj, entry);
            break;
        case 174:
            func_80054530(obj, entry);
            break;
        case 142:
            func_80054530(obj, entry);
            break;
        case 132:
            func_80054530(obj, entry);
            break;
        case 133:
            func_80054530(obj, entry);
            break;
        case 134:
            func_80054530(obj, entry);
            break;
        case 136:
            func_80054530(obj, entry);
            break;
        case 143:
            func_80054530(obj, entry);
            break;
        case 145:
            func_80054530(obj, entry);
            break;
        case 146:
            func_80054530(obj, entry);
            break;
    }
    if (obj->unk5C != NULL) {
        func_8007E4A0(obj);
    }
}
#endif

/* JFG: the model flags of an object type (its header's id): obj_spawn_attachment keeps the low 3 bits. */
s32 obj_type_model_flags(s32 id) {
    s32 flags = 0;

    switch (id) {
        case 1: case 2:
            flags = 0xF01;
            break;
        case 5:
            flags = 0x301;
            break;
        case 4:
            flags = 0xB01;
            break;
        case 111:
            flags = 0x1800;
            break;
        case 67:
            flags = 0x1800;
            break;
        case 7:
            flags = 0x1805;
            break;
        case 48:
            flags = 0x1B01;
            break;
        case 49:
            flags = 0x1A00;
            break;
        case 54:
            flags = 0x1901;
            break;
        case 55:
            flags = 0x3806;
            break;
        case 46: case 51: case 95: case 147:
            flags = 0x301;
            break;
        case 150:
            flags = 0x1B01;
            break;
        case 47:
            flags = 0x200;
            break;
        case 16:
            flags = 0x800;
            break;
        case 17: case 18: case 22: case 60:
            flags = 0x200;
            break;
        case 21:
            flags = 0x301;
            break;
        case 44: case 152: case 157: case 158: case 159: case 160: case 162: case 163:
            flags = 0x800;
            break;
        case 161:
            flags = 0xB01;
            break;
        case 135: case 153: case 154: case 155: case 156:
            flags = 0xA00;
            break;
        case 24:
            flags = 0xB01;
            break;
        case 27:
            flags = 0x200;
            break;
        case 149:
            flags = 0x200;
            break;
        case 56:
            flags = 0x800;
            break;
        case 61:
            flags = 0xA00;
            break;
        case 43: case 64: case 66: case 80: case 81:
            flags = 0x200;
            break;
        case 78:
            flags = 0x1800;
            break;
        case 87:
            flags = 0x901;
            break;
        case 89:
            flags = 0x101;
            break;
        case 166:
            flags = 0x901;
            break;
        case 167:
            flags = 0x901;
            break;
        case 84:
            flags = 0x101;
            break;
        case 168:
            flags = 0x901;
            break;
        case 90:
            flags = 0xB01;
            break;
        case 91:
            flags = 0x1B01;
            break;
        case 93:
            flags = 0x1800;
            break;
        case 94:
            flags = 0x301;
            break;
        case 59:
            flags = 0x301;
            break;
        case 164:
            flags = 0xB01;
            break;
        case 165:
            flags = 0xB01;
            break;
        case 96:
            flags = 0x901;
            break;
        case 98:
            flags = 0x1800;
            break;
        case 102:
            flags = 0x1A00;
            break;
        case 103:
            flags = 0x301;
            break;
        case 108:
            flags = 0xB01;
            break;
        case 151:
            flags = 0x800;
            break;
        case 109:
            flags = 0x301;
            break;
        case 110:
            flags = 0x301;
            break;
        case 113:
            flags = 0x200;
            break;
        case 115:
            flags = 0x101;
            break;
        case 116:
            flags = 0x1A00;
            break;
        case 119:
            flags = 0x901;
            break;
        case 120: case 141:
            flags = 0x1901;
            break;
        case 122:
            flags = 0x101;
            break;
        case 123:
            flags = 0x301;
            break;
        case 125:
            flags = 0x1901;
            break;
        case 126:
            flags = 0x101;
            break;
        case 76:
            flags = 0x1901;
            break;
        case 124:
            flags = 0x1901;
            break;
        case 128:
            flags = 0x1901;
            break;
        case 129:
            flags = 0x1800;
            break;
        case 130:
            flags = 0xB01;
            break;
        case 169:
            flags = 0x101;
            break;
        case 170: case 172:
            flags = 0x901;
            break;
        case 171:
            flags = 0x800;
            break;
        case 137:
            flags = 0x101;
            break;
        case 138:
            flags = 0x101;
            break;
        case 173:
            flags = 0x800;
            break;
        case 174:
            flags = 0x800;
            break;
        case 142:
            flags = 0x1901;
            break;
        case 132:
            flags = 0x1901;
            break;
        case 133:
            flags = 0x1901;
            break;
        case 134:
            flags = 0xA00;
            break;
        case 136:
            flags = 0x1800;
            break;
        default:
            break;
    }
    return flags;
}

void func_8002F728(Object *obj, s32 updateRate);
void obj_loop_animator(Object *obj, s32 updateRate);
void obj_loop_exit(Object *obj, s32 updateRate);
void func_80025A08(Object *obj, s32 updateRate);
void func_8001C0D8(Object *obj);
void obj_loop_skycontrol(Object *obj, s32 updateRate);
void obj_sprite_animate(Object *obj, s32 updateRate);
void sprite_anim_once_update(Object *obj, s32 updateRate);
void obj_loop_texture_animator(Object *obj, s32 updateRate);
void func_800270C8(Object *obj, s32 updateRate);
void obj_loop_zone_trigger(Object *obj, s32 updateRate);
void func_80026FD4(Object *obj, s32 updateRate);
void func_800270EC(Object *obj, s32 updateRate);
void zone_box_apply(Object *obj, s32 updateRate);
void func_80026D88(Object *obj, s32 updateRate);
void obj_explosion_update(Object *obj, s32 updateRate);
void func_800291BC(Object *obj, s32 updateRate);
void obj_loop_chroma_sprite(Object *obj, s32 updateRate);
void model_piece_update(Object *obj, s32 updateRate);
void obj_loop_falling_spark(Object *obj, s32 updateRate);
void sparks_emitter_update(Object *obj, s32 updateRate);
void obj_loop_drift(Object *obj, s32 updateRate);
void obj_loop_pickup_trigger(Object *obj, s32 updateRate);
void func_800104C0(Object *obj, s32 updateRate);
void obj_anim_triggers_fire(Object *obj);
extern s32 D_800A333C; // JFG: what the game is updating (the crash screen reports it)
extern Object * N64P D_800A3340;
extern char * N64P D_800A3344;
extern s32 D_800A3348;

/**
 * Run every frame for objects with a behaviour: one big switch over the type (DKR run_object_loop_func; JFG's
 * types, most of them in runlink modules). The crash screen is told which object is being updated.
 */
void run_object_loop_func(Object *obj, s32 updateRate) {
    D_800A333C = 3;
    D_800A3348 = 1;
    D_800A3340 = obj;
    D_800A3344 = obj->header->name;
    if (obj->unk7C != NULL) {
        func_800104C0(obj, updateRate);
    }
    if (obj->header->unkD4 != NULL) {
        obj_anim_triggers_fire(obj);
    }
    switch (obj->behaviorId) {
        case 2:
            func_8002F728(obj, updateRate);
            break;
        case 4:
            func_80054530(obj, updateRate);
            break;
        case 20:
            func_80054530(obj, updateRate);
            break;
        case 77:
            func_80054530(obj, updateRate);
            break;
        case 34:
            obj_loop_animator(obj, updateRate);
            break;
        case 8:
            obj_loop_exit(obj, updateRate);
            break;
        case 7:
            func_80025A08(obj, updateRate);
            break;
        case 67:
            group_light_update(obj, updateRate);
            break;
        case 60:
            func_80054530(obj, updateRate);
            break;
        case 9:
            func_8001C0D8(obj);
            break;
        case 10:
            obj_loop_skycontrol(obj, updateRate);
            break;
        case 57:
            obj_sprite_animate(obj, updateRate);
            break;
        case 62:
            sprite_anim_once_update(obj, updateRate);
            break;
        case 35:
            obj_loop_texture_animator(obj, updateRate);
            break;
        case 16:
            func_80054530(obj, updateRate);
            break;
        case 11:
            func_80054530(obj, updateRate);
            break;
        case 51:
            func_800270C8(obj, updateRate);
            break;
        case 52:
            obj_loop_zone_trigger(obj, updateRate);
            break;
        case 46: case 47: case 50:
            func_80026FD4(obj, updateRate);
            break;
        case 95: case 150:
            func_80054530(obj, updateRate);
            break;
        case 147:
            func_800270EC(obj, updateRate);
            break;
        case 22:
            func_80054530(obj, updateRate);
            break;
        case 55:
            func_80054530(obj, updateRate);
            break;
        case 31:
            zone_box_apply(obj, updateRate);
            break;
        case 32:
            func_80054530(obj, updateRate);
            break;
        case 33:
            func_80026D88(obj, updateRate);
            break;
        case 21:
            func_80054530(obj, updateRate);
            break;
        case 39:
            obj_explosion_update(obj, updateRate);
            break;
        case 162:
            func_80054530(obj, updateRate);
            break;
        case 152:
            func_80054530(obj, updateRate);
            break;
        case 69:
            func_80054530(obj, updateRate);
            break;
        case 158:
            func_80054530(obj, updateRate);
            break;
        case 159:
            func_80054530(obj, updateRate);
            break;
        case 160:
            func_80054530(obj, updateRate);
            break;
        case 155:
            func_80054530(obj, updateRate);
            break;
        case 161:
            func_80054530(obj, updateRate);
            break;
        case 153:
            func_80054530(obj, updateRate);
            break;
        case 135:
            func_80054530(obj, updateRate);
            break;
        case 154:
            func_80054530(obj, updateRate);
            break;
        case 157:
            func_80054530(obj, updateRate);
            break;
        case 156:
            func_80054530(obj, updateRate);
            break;
        case 23:
            func_80054530(obj, updateRate);
            break;
        case 24:
            func_80054530(obj, updateRate);
            break;
        case 27:
            func_80054530(obj, updateRate);
            break;
        case 149:
            func_80054530(obj, updateRate);
            break;
        case 56:
            func_80054530(obj, updateRate);
            break;
        case 40:
            func_800291BC(obj, updateRate);
            break;
        case 41:
            func_80054530(obj, updateRate);
            break;
        case 38:
            obj_loop_chroma_sprite(obj, updateRate);
            break;
        case 43:
            func_80054530(obj, updateRate);
            break;
        case 61:
            func_80054530(obj, updateRate);
            break;
        case 66:
            func_80054530(obj, updateRate);
            break;
        case 68:
            func_80054530(obj, updateRate);
            break;
        case 36:
            func_80054530(obj, updateRate);
            break;
        case 37:
            func_80054530(obj, updateRate);
            break;
        case 64:
            model_piece_update(obj, updateRate);
            break;
        case 70:
            func_80054530(obj, updateRate);
            break;
        case 71:
            func_80054530(obj, updateRate);
            break;
        case 72:
            func_80054530(obj, updateRate);
            break;
        case 73:
            obj_loop_falling_spark(obj, updateRate);
            break;
        case 74:
            sparks_emitter_update(obj, updateRate);
            break;
        case 75:
            obj_loop_drift(obj, updateRate);
            break;
        case 76:
            func_80054530(obj, updateRate);
            break;
        case 78:
            func_80054530(obj, updateRate);
            break;
        case 80:
            obj_loop_pickup_trigger(obj, updateRate);
            break;
        case 81:
            func_80054530(obj, updateRate);
            break;
        case 82:
            func_80054530(obj, updateRate);
            break;
        case 88:
            func_80054530(obj, updateRate);
            break;
        case 83:
            func_80054530(obj, updateRate);
            break;
        case 85:
            func_80054530(obj, updateRate);
            break;
        case 86:
            func_80054530(obj, updateRate);
            break;
        case 163:
            func_80054530(obj, updateRate);
            break;
        case 87:
            func_80054530(obj, updateRate);
            break;
        case 166: case 167:
            func_80054530(obj, updateRate);
            break;
        case 84: case 168:
            func_80054530(obj, updateRate);
            break;
        case 89:
            func_80054530(obj, updateRate);
            break;
        case 90:
            func_80054530(obj, updateRate);
            break;
        case 92:
            func_80054530(obj, updateRate);
            break;
        case 91:
            func_80054530(obj, updateRate);
            break;
        case 93:
            func_80054530(obj, updateRate);
            break;
        case 141:
            func_80054530(obj, updateRate);
            break;
        case 94:
            func_80054530(obj, updateRate);
            break;
        case 59:
            func_80054530(obj, updateRate);
            break;
        case 164:
            func_80054530(obj, updateRate);
            break;
        case 165:
            func_80054530(obj, updateRate);
            break;
        case 96:
            func_80054530(obj, updateRate);
            break;
        case 98:
            func_80054530(obj, updateRate);
            break;
        case 100:
            func_80054530(obj, updateRate);
            break;
        case 99:
            func_80054530(obj, updateRate);
            break;
        case 102:
            func_80054530(obj, updateRate);
            break;
        case 103:
            func_80054530(obj, updateRate);
            break;
        case 104:
            func_80054530(obj, updateRate);
            break;
        case 105:
            func_80054530(obj, updateRate);
            break;
        case 108:
            func_80054530(obj, updateRate);
            break;
        case 151:
            func_80054530(obj, updateRate);
            break;
        case 109:
            func_80054530(obj, updateRate);
            break;
        case 110:
            func_80054530(obj, updateRate);
            break;
        case 111:
            func_80054530(obj, updateRate);
            break;
        case 113:
            func_80054530(obj, updateRate);
            break;
        case 114:
            func_80054530(obj, updateRate);
            break;
        case 116:
            func_80054530(obj, updateRate);
            break;
        case 117:
            func_80054530(obj, updateRate);
            break;
        case 119:
            func_80054530(obj, updateRate);
            break;
        case 120:
            func_80054530(obj, updateRate);
            break;
        case 122:
            func_80054530(obj, updateRate);
            break;
        case 123:
            func_80054530(obj, updateRate);
            break;
        case 124:
            func_80054530(obj, updateRate);
            break;
        case 125:
            func_80054530(obj, updateRate);
            break;
        case 127:
            func_80054530(obj, updateRate);
            break;
        case 128:
            func_80054530(obj, updateRate);
            break;
        case 129:
            func_80054530(obj, updateRate);
            break;
        case 130:
            func_80054530(obj, updateRate);
            break;
        case 169:
            func_80054530(obj, updateRate);
            break;
        case 170:
            func_80054530(obj, updateRate);
            break;
        case 172:
            func_80054530(obj, updateRate);
            break;
        case 171:
            func_80054530(obj, updateRate);
            break;
        case 137: case 138:
            func_80054530(obj, updateRate);
            break;
        case 173:
            func_80054530(obj, updateRate);
            break;
        case 139:
            func_80054530(obj, updateRate);
            break;
        case 174:
            func_80054530(obj, updateRate);
            break;
        case 142:
            func_80054530(obj, updateRate);
            break;
        case 132:
            func_80054530(obj, updateRate);
            break;
        case 133:
            func_80054530(obj, updateRate);
            break;
        case 134:
            func_80054530(obj, updateRate);
            break;
        case 136:
            func_80054530(obj, updateRate);
            break;
        case 143:
            func_80054530(obj, updateRate);
            break;
        case 145:
            func_80054530(obj, updateRate);
            break;
        case 146:
            func_80054530(obj, updateRate);
            break;
    }
    D_800A3348 = 4;
}

#ifdef NON_MATCHING
/* JFG: the object as func_800104C0 reads it */
typedef struct BounceObject53 {
    /* 0x00 */ s16 yaw;
    /* 0x02 */ s16 pitch;
    /* 0x04 */ s16 roll;
    /* 0x06 */ s16 flags;
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x1C - 0x18];
    /* 0x1C */ f32 vx;
    /* 0x20 */ f32 vy;
    /* 0x24 */ f32 vz;
    /* 0x28 */ u8 pad28[0x40 - 0x28];
    /* 0x40 */ struct BounceHeader53 * N64P header;
    /* 0x44 */ u8 pad44[0x5C - 0x44];
    /* 0x5C */ struct BounceObjData53 * N64P data;
    /* 0x60 */ u8 pad60[0x7C - 0x60];
    /* 0x7C */ struct Bounce53 * N64P bounce;
    /* 0x80 */ u8 pad80[0x84 - 0x80];
    /* 0x84 */ s32 unk84; // JFG: the particle func_8005F5AC emits
} BounceObject53;

/* JFG: an object that another can rest on: its last and current transforms (as 7A7D0.c's Obj7EData) */
typedef struct BounceObjData53 {
    /* 0x000 */ f32 mtx[2][16];  // JFG: per mtxIndex: the inverse of a transform
    /* 0x080 */ f32 mtx2[2][16]; // JFG: per mtxIndex: the transform
    /* 0x100 */ u8 pad100[0x128 - 0x100];
    /* 0x128 */ s16 unk128; // JFG: the yaw the transform was made with
    /* 0x12A */ u8 pad12A;
    /* 0x12B */ u8 mtxIndex;
    /* 0x12C */ s16 unk12C; // JFG: nonzero: it moves
} BounceObjData53;

/* JFG: the header's collision shape (header unk50) */
typedef struct BounceShape53 {
    /* 0x00 */ f32 offset[3];
    /* 0x0C */ f32 radius;
    /* 0x10 */ u8 flags; // JFG: func_80016208's flags; 0x10: never comes to rest
} BounceShape53;

/* JFG: the header's bounce settings (header unkD0) */
typedef struct BounceParams53 {
    /* 0x00 */ f32 gravity;
    /* 0x04 */ f32 speedLimit;      // JFG: faster than this, it slows down; also full volume
    /* 0x08 */ f32 gravityUnder;    // JFG: below the surface (state flag 1)
    /* 0x0C */ f32 speedLimitUnder;
    /* 0x10 */ s32 particle;        // JFG: emitted where it enters the surface (0: none)
    /* 0x14 */ u8 pad14[0x18 - 0x14];
    /* 0x18 */ f32 elasticity;      // JFG: the speed kept by a bounce (0: it stops)
    /* 0x1C */ u16 surfaceSound;    // JFG: played when it enters the surface
    /* 0x1E */ u16 bounceSound;     // JFG: played when it bounces or stops
} BounceParams53;

typedef struct BounceHeader53 {
    /* 0x00 */ u8 pad0[0x50];
    /* 0x50 */ BounceShape53 * N64P shape;
    /* 0x54 */ u8 pad54[0xD0 - 0x54];
    /* 0xD0 */ BounceParams53 * N64P params;
} BounceHeader53;

/* JFG: an object's bounce state (obj->unk7C) */
typedef struct Bounce53 {
    /* 0x00 */ u8 flags; // JFG: 1 below the surface, 2 at rest, 4 at rest on `other`, 8 sliding down a slope
    /* 0x01 */ u8 pad1;
    /* 0x02 */ s16 hit; // JFG: 1: this frame's move hit something
    /* 0x04 */ f32 normal[3]; // JFG: the last hit's normal
    /* 0x10 */ f32 surfaceY; // JFG: from track_height_at (0x2000)
    /* 0x14 */ f32 speed;
    /* 0x18 */ void * N64P sound; // JFG: the sound it is playing
    /* 0x1C */ BounceObject53 * N64P other;
    /* 0x20 */ s32 exclude; // JFG: func_8001CE10's last argument
} Bounce53;

/* JFG: what func_80016208 fills in (12D50.c's SweepHit, 0x28 bytes) */
typedef struct BounceHit53 {
    /* 0x00 */ BounceObject53 * N64P obj;
    /* 0x04 */ f32 pos[3]; // JFG: here the contact normal
    /* 0x10 */ f32 normal[3];
    /* 0x1C */ u8 pad1C[0x24 - 0x1C];
    /* 0x24 */ u8 kind; // JFG: 3: a slope to slide down
    /* 0x25 */ u8 flags; // JFG: 0x80: it stops dead
    /* 0x26 */ u8 pad26[0x28 - 0x26];
} BounceHit53;

void func_80048B60(f32 *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz);
s32 func_80009A04(Object *obj, f32 dx, f32 dy, f32 dz);
s32 func_8001CE10(s32 count, f32 *from, f32 *to, f32 *radius, s32 skipFlags, s32 keepFlags, s32 exclude);
s32 func_80016208(void *obj, f32 *from, f32 *to, f32 radius, u16 flags, void *hit);
f32 sqrtf(f32 x);
s32 track_height_at(f32 x, f32 z, f32 *y, s32 flags);
void func_80003410(u16 soundId, f32 x, f32 y, f32 z, u8 arg4, void **handle); // DKR play_sound_at_position
void audspat_point_set_volume(void *point, u8 volume);
void func_8005F5AC(Object *obj, s32 updateRate);
void enemy_module_notify(Object *obj, s16 x, s16 y, s16 z, u8 arg4, u8 arg5, u8 arg6); // defined with the object as s32
f32 func_80049BEC(f32 rate, s32 updateRate);

/* JFG: a volume from 0 to 127. The ROM converts the float to unsigned (truncating) and keeps the low byte; it
   gives 0xFF for NaN, for -1 and below, and for 2^32 and above. A host build (PORT_HOST) spells that out, since
   the plain conversion is undefined there out of range. */
#ifdef PORT_HOST
static u8 bounce_volume(f32 v) {
    if (v != v || v <= -1.0f || v >= 4294967296.0f) {
        return 0xFF;
    }
    if (v < 0.0f) {
        return 0;
    }
    return (u8) (u32) v;
}
#define BOUNCE_VOLUME(v) bounce_volume(v)
#else
#define BOUNCE_VOLUME(v) ((u8) (v))
#endif

/**
 * NON_MATCHING: a first body written from the ROM (hand-written for the port; simulated against the ROM).
 * 767/777 words, frame 0x100/0xF0, 489 aligned rows differ. notify is set in both arms of the sound test (the ROM sets it again after the
 * volume call) and the clamps store an int 1 (the ROM loads 1.0f again for the store).
 * JFG: an object that falls and bounces (obj->unk7C). At rest on another object it moves with that object. Else it
 * falls under its gravity (another below the surface, none while sliding), sweeps its collision sphere along the
 * move (func_8001CE10, func_80016208) and moves. Entering the surface plays a sound at a volume by its speed, emits
 * a particle at the surface and tells the enemy modules. Faster than its limit it slows down. On a hit it bounces
 * off the hit's normal, keeping `elasticity` of its speed; when the bounce is slower than 1 it slides down a slope
 * (kind 3), leaves a wall (normal y < 0.707) or comes to rest (on the object hit, if any); a bounce or a stop plays
 * the bounce sound.
 */
void func_800104C0(Object *objArg, s32 updateRate) {
    BounceParams53 *params;
    BounceShape53 *shape;
    BounceObject53 *other;
    BounceObjData53 *data;
    BounceHit53 hit;
    f32 from[3];
    f32 to[3];
    f32 g;
    f32 limit;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 px;
    f32 py;
    f32 pz;
    f32 radius;
    f32 t;
    f32 bottom;
    f32 ratio;
    f32 k;
    f32 speed;
    f32 d;
    f32 len;
    f32 nx;
    f32 ny;
    f32 nz;
    f32 y;
    s32 hitFound;
    s32 notify;
    s32 bounced;
    s32 saved84;
    s16 pitch;
    s16 roll;
    u16 collFlags;
    u8 flags;
    BounceObject53 *obj;
    Bounce53 *state;

    obj = (BounceObject53 *) objArg;
    state = obj->bounce;
    flags = state->flags;
    state->hit = 0;
    if (flags & 2) {
        if (flags & 4) {
            other = state->other;
            data = other->data;
            if (data->unk12C != 0) {
                func_80048B60(data->mtx[data->mtxIndex ^ 1], obj->x, obj->y, obj->z, &dx, &dy, &dz);
                func_80048B60(data->mtx2[data->mtxIndex], dx, dy, dz, &px, &py, &pz);
                dx = px - obj->x;
                dy = py - obj->y;
                dz = pz - obj->z;
                obj->yaw = obj->yaw + other->yaw - data->unk128;
                func_80009A04(objArg, dx, dy, dz);
            }
        }
        return;
    }
    t = updateRate;
    params = obj->header->params;
    state->flags = flags & ~4;
    state->other = NULL;
    if (state->flags & 8) {
        g = 0.0f;
        limit = params->speedLimit;
    } else if (state->flags & 1) {
        g = -params->gravityUnder;
        limit = params->speedLimitUnder;
    } else {
        g = -params->gravity;
        limit = params->speedLimit;
    }
    from[0] = obj->header->shape->offset[0] + obj->x;
    from[1] = obj->header->shape->offset[1] + obj->y;
    from[2] = obj->header->shape->offset[2] + obj->z;
    to[0] = from[0] + obj->vx * t;
    to[1] = from[1] + (obj->vy * t + 0.5f * g * t * t);
    to[2] = from[2] + obj->vz * t;
    shape = obj->header->shape;
    collFlags = shape->flags;
    radius = shape->radius;
    func_8001CE10(1, from, to, &radius, 0xCE002000, 0, state->exclude);
    hitFound = func_80016208(objArg, from, to, radius, collFlags, &hit);
    dx = to[0] - from[0];
    dy = to[1] - from[1];
    dz = to[2] - from[2];
    func_80009A04(objArg, dx, dy, dz);
    if (!(state->flags & 8)) {
        obj->vy = obj->vy + g * t;
    }
    state->speed = sqrtf(obj->vx * obj->vx + obj->vy * obj->vy + obj->vz * obj->vz);
    bottom = to[1] - radius;
    if ((track_height_at(obj->x, obj->z, &state->surfaceY, 0x2000) & 0x2000) && bottom < state->surfaceY) {
        limit = params->speedLimitUnder;
        if (!(state->flags & 1)) {
            state->flags |= 1;
            notify = 0;
            if (params->surfaceSound != 0 && state->sound == NULL) {
                func_80003410(params->surfaceSound, obj->x, obj->y, obj->z, 4, &state->sound);
                if (state->sound != NULL) {
                    ratio = state->speed / params->speedLimit;
                    if (ratio > 1.0f) {
                        ratio = 1;
                    }
                    audspat_point_set_volume(state->sound, BOUNCE_VOLUME(127.0f * ratio));
                    notify = 1;
                } else {
                    notify = 1;
                }
            }
            if (params->particle != 0) {
                pitch = obj->pitch;
                roll = obj->roll;
                obj->pitch = 0;
                obj->roll = 0;
                saved84 = obj->unk84;
                obj->unk84 = params->particle;
                y = obj->y;
                obj->y = state->surfaceY;
                func_8005F5AC(objArg, updateRate);
                obj->y = y;
                obj->pitch = pitch;
                obj->roll = roll;
                obj->unk84 = saved84;
                notify |= 4;
            }
            enemy_module_notify(objArg, (s16) (s32) obj->x, (s16) (s32) obj->y, (s16) (s32) obj->z, notify, 1, 0x47);
        }
    } else {
        state->flags &= ~1;
    }
    if (limit < state->speed) {
        k = func_80049BEC(0.92f, updateRate);
        obj->vx *= k;
        obj->vy *= k;
        obj->vz *= k;
        state->speed = sqrtf(obj->vx * obj->vx + obj->vy * obj->vy + obj->vz * obj->vz);
    }
    if (!hitFound) {
        return;
    }
    state->normal[0] = hit.pos[0];
    state->normal[1] = hit.pos[1];
    state->hit = 1;
    state->normal[2] = hit.pos[2];
    if (params->elasticity == 0.0f || (hit.flags & 0x80) || (speed = state->speed) == 0.0f) {
        obj->vx = 0.0f;
        obj->vy = 0.0f;
        obj->vz = 0.0f;
        bounced = TRUE;
        state->flags |= 2;
    } else {
        obj->vx /= speed;
        obj->vy /= state->speed;
        obj->vz /= state->speed;
        state->speed *= params->elasticity;
        d = -(hit.pos[0] * obj->vx + hit.pos[1] * obj->vy + hit.pos[2] * obj->vz);
        d += d;
        obj->vx = (hit.pos[0] * d + obj->vx) * state->speed;
        obj->vy = (hit.pos[1] * d + obj->vy) * state->speed;
        obj->vz = (hit.pos[2] * d + obj->vz) * state->speed;
        bounced = FALSE;
        if (sqrtf(obj->vx * obj->vx + obj->vy * obj->vy + obj->vz * obj->vz) < 1.0f) {
            if (hit.kind == 3) {
                /* down the slope: (n x (nx, 0, nz)) x n */
                nx = hit.pos[0];
                ny = hit.pos[1];
                nz = hit.pos[2];
                to[0] = ny * nz - 0.0f * nz;
                to[1] = nz * nx - nz * nx;
                to[2] = nx * 0.0f - nx * ny;
                if (objArg) {} // no code; changes register allocation (objArg is the argument, always set)
                from[0] = to[1] * nz - ny * to[2];
                from[1] = to[2] * nx - nz * to[0];
                from[2] = to[0] * ny - nx * to[1];
                len = sqrtf(from[0] * from[0] + from[1] * from[1] + from[2] * from[2]);
                from[0] /= len;
                from[1] /= len;
                from[2] /= len;
                obj->vx = from[0] * 8.0f;
                obj->vy = from[1] * 8.0f;
                obj->vz = from[2] * 8.0f;
                state->flags |= 8;
            } else if (hit.pos[1] < 0.707f) {
                obj->vx = hit.pos[0];
                obj->vy = hit.pos[1];
                obj->vz = hit.pos[2];
            } else {
                obj->vx = 0.0f;
                obj->vy = 0.0f;
                obj->vz = 0.0f;
                state->speed = 0.0f;
                state->flags &= ~8;
                if (!(collFlags & 0x10)) {
                    state->flags |= 2;
                    if (hit.obj != NULL) {
                        state->flags |= 4;
                        state->other = hit.obj;
                    }
                }
            }
        } else {
            bounced = TRUE;
            state->flags &= ~8;
        }
    }
    if (!bounced) {
        return;
    }
    notify = 0;
    if (params->bounceSound != 0 && !(state->flags & 1) && state->sound == NULL) {
        func_80003410(params->bounceSound, obj->x, obj->y, obj->z, 4, &state->sound);
        if (state->sound != NULL) {
            ratio = state->speed / params->speedLimit;
            if (ratio > 1.0f) {
                ratio = 1;
            }
            audspat_point_set_volume(state->sound, BOUNCE_VOLUME(127.0f * ratio));
            notify = 1;
        } else {
            notify = 1;
        }
    }
    enemy_module_notify(objArg, (s16) (s32) obj->x, (s16) (s32) obj->y, (s16) (s32) obj->z, notify, 1, 0x47);
}
#else
INCLUDE_ASM("asm/nonmatchings/53C0", func_800104C0);
#endif

/* JFG: an animation event (6 bytes) */
typedef struct AnimTrigger {
    /* 0x00 */ u16 animId;
    /* 0x02 */ u16 frame; // divided by 65535: 0..1
    /* 0x04 */ u16 event;
} AnimTrigger;

/* JFG: the header's animation events (header->unkD4) */
typedef struct AnimTriggerList {
    /* 0x00 */ s16 pad0;
    /* 0x02 */ s16 count;
    /* 0x04 */ AnimTrigger events[1];
} AnimTriggerList;

/* JFG: what a type 0x33 object's block holds at 0x4C */
typedef struct ObjectKind53 {
    /* 0x00 */ u8 pad0[0x4C];
    /* 0x4C */ s16 kind;
} ObjectKind53;

void func_80027120(Object *obj, s32 event);
void func_800271A0(Object *obj, s32 event);
void func_80027220(Object *obj, s32 event);

/* JFG: send the object the events of its current animation whose frames it passed since the last
   frame (in either direction, wrapping), to a module (types 0x5A, 0x18) or one of three handlers
   picked by a type 0x33 object's kind. */
void obj_anim_triggers_fire(Object *obj) {
    AnimTriggerList *list;
    f32 frame;
    f32 prevFrame;
    f32 t;
    s32 i;
    s32 animId;
    s32 wrapped;
    AnimTrigger *event;
    ObjectAttachment *att;
    ObjectModel53 *model;
    ObjectKind53 *kindBlock;

    list = obj->header->unkD4;
    att = obj->attachments[obj->attachmentIndex];
    model = att->model;
    animId = model->animIds[obj->animIndex];
    frame = obj->animFrame;
    prevFrame = obj->prevAnimFrame;
    event = list->events;
    if (obj->animSpeed < 0.0f) {
        frame = 1.0f - frame;
        prevFrame = 1.0f - prevFrame;
    }
    if (frame < prevFrame) {
        frame += 1.0f;
        wrapped = TRUE;
    } else {
        wrapped = FALSE;
    }
    for (i = 0; i < list->count; i++, event++) {
        if (animId == event->animId) {
            t = event->frame * 1.5259022e-05f; // 1 / 65535
            if (wrapped && t <= prevFrame) {
                t += 1.0f;
            }
            if (prevFrame <= t && t <= frame && prevFrame != frame) {
                switch (obj->behaviorId) {
                    case 0x5A:
                        func_80054530(obj, event->event);
                        break;
                    case 0x18:
                        func_80054530(obj, event->event);
                        break;
                    case 0x33:
                        kindBlock = (ObjectKind53 *) obj->racer;
                        switch (kindBlock->kind) {
                            case 0xC5:
                            case 0x118:
                                func_80027120(obj, event->event);
                                break;
                            case 0xC6:
                            case 0x119:
                                func_800271A0(obj, event->event);
                                break;
                            case 0xC4:
                            case 0x11A:
                            case 0x1F6:
                            case 0x2AE:
                            case 0x2BA:
                                func_80027220(obj, event->event);
                                break;
                        }
                        break;
                }
            }
        }
    }
}

/* JFG: advance the animation frame by speed * rate; past either end it wraps (looping attachment) or stops there.
   Returns whether it passed an end. */
s32 obj_anim_frame_advance(Object *obj, f32 speed, f32 rate) {
    ObjectAttachment *attachment;
    s32 result;

    attachment = obj->attachments[obj->attachmentIndex];
    obj->prevAnimFrame = obj->animFrame;
    obj->animFrame += speed * rate;
    result = 0;
    obj->animSpeed = speed;
    if (obj->animFrame >= 1.0f) {
        if (attachment->unk8) {
            while (obj->animFrame >= 1.0f) {
                obj->animFrame -= 1.0f;
            }
        } else {
            obj->animFrame = 1.0f;
        }
        result = 1;
    } else if (obj->animFrame < 0.0f) {
        if (attachment->unk8) {
            while (obj->animFrame < 0.0f) {
                obj->animFrame += 1.0f;
            }
        } else {
            obj->animFrame = 0.0f;
        }
        result = 1;
    }
    return result;
}

void asset_cache_release(void *arg0);

/* JFG: start animation anim (clamped to the model's) of the object's current attachment at frame
   0..1, keeping the previous animation's state. */
s32 obj_anim_set(Object *obj, s32 anim, f32 frame) {
    ObjectAttachment *att;
    ObjectModel53 *model;
    s8 *data;

    if (frame > 1.0f) {
        frame = 1.0f;
    } else if (frame < 0.0f) {
        frame = 0.0f;
    }
    obj->animFrame = frame;
    att = obj->attachments[obj->attachmentIndex];
    model = att->model;
    if (model->numAnims == 0) {
        return 0;
    }
    att->prevAnimIndex = att->animIndex;
    att->prevUnk28 = att->unk28;
    att->prevAnimLength = att->animLength;
    att->prevUnk30 = att->unk30;
    att->prevUnk40 = att->unk40;
    att->prevAnimData = att->animData;
    att->prevUnk8 = att->unk8;
    if (anim >= model->numAnims) {
        anim = model->numAnims - 1;
    }
    if (anim < 0) {
        anim = 0;
    }
    obj->animIndex = anim;
    att->animIndex = anim;
    if (model->unk64 == 0) {
        data = model->anims[att->animIndex];
        att->animData = (u8 *) (data + 8);
        att->unk8 = data[1] & 0xF0;
        att->animLength = att->animData[3];
        if (att->unk8 == 0) {
            att->animLength -= 1.0f;
        }
        if (data[1] & 0xF) {
            att->unk5C = 0x3FF / (data[1] & 0xF);
            att->unk5E = 0x3FF;
        }
        att->unk28 = att->animLength * frame;
    } else {
        if (att->unk84 != NULL) {
            asset_cache_release(att->unk84);
        }
        att->unk8A = att->unk88;
        att->unk84 = att->unk80;
        att->unk80 = NULL;
    }
    att->unk30 = 0.0f;
    att->unk40 = 0.0f;
    return 0;
}

/* JFG: an object's animation phase at 0x28 (the modules pass an Object) */
typedef struct AnimPhaseObj {
    /* 0x00 */ u8 pad0[0x28];
    /* 0x28 */ f32 phase;
} AnimPhaseObj;

/* JFG: set the object's animation phase, clamped to 0..0.999. */
s32 anim_phase_clamp(AnimPhaseObj *obj, f32 phase) {
    if (phase > 0.999f) {
        phase = 0.999f;
    } else if (phase < 0.0f) {
        phase = 0.0f;
    }
    obj->phase = phase;
    return 0;
}

/* JFG: the level object entry of a bonus item */
typedef struct LevelObjectEntryBonus {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 unkA;
    /* 0x0B */ u8 unkB;
} LevelObjectEntryBonus;

extern s16 D_800A0CB0[16]; // JFG: the object type of each pickup kind 1..16

/* JFG: spawn a bonus item at the point: kinds 1..16 are pickups (D_800A0CB0), 20..39 are type 0xA9
   with a sub-kind (23 is type 0xE9), 40 and above nothing. */
void obj_spawn_bonus(f32 x, f32 y, f32 z, u8 kind) {
    LevelObjectEntryBonus entry;

    if (kind >= 40) {
        if (kind == 40) {
        }
    } else if (kind >= 20) {
        Object *obj;

        if (kind == 23) {
            entry.objectID = 0xE9;
            entry.unkA = 0;
        } else {
            entry.objectID = 0xA9;
            entry.unkA = kind - 20;
        }
        entry.unk3 = 1;
        entry.size = 12;
        entry.unkB = 0;
        entry.x = x;
        entry.y = y;
        entry.z = z;
        obj = spawn_object((LevelObjectEntry53 *) &entry, 1);
        if (obj != NULL) {
            obj->levelEntry = 0;
            if (obj->unk7C != NULL) {
                obj->unk20 = 1.0f;
                *obj->unk7C &= ~2;
            }
        }
    } else if (kind > 0) {
        Object *obj;

        kind = kind - 1; // not kind--: that narrows kind into a3 at the entry
        if (kind >= 16) {
            kind = 15;
        }
        entry.objectID = D_800A0CB0[kind];
        entry.size = 12;
        entry.unkA = 0;
        entry.unkB = 0;
        entry.x = x;
        entry.y = y;
        entry.z = z;
        obj = spawn_object((LevelObjectEntry53 *) &entry, 1);
        if (obj != NULL) {
            obj->levelEntry = 0;
        }
    }
}

extern s32 D_800F2CD8[];
extern s32 D_800F2CE0[];

void func_800118F4(s32 *a, s32 *b, s32 index) {
    *a = D_800F2CD8[index];
    *b = D_800F2CE0[index];
}

/* JFG: link obj into the list after its head, unless it is already in it (0x8001191C). */
void obj_list_insert_after(Object *obj, Object *list) {
    Object *it = list;

    if (list != NULL) {
        while (it != NULL) {
            if (it == obj) {
                return;
            }
            it = it->next;
        }
        obj->prev = list;
        obj->next = list->next;
        if (list->next != NULL) {
            list->next->prev = obj;
        }
        list->next = obj;
    }
}

/* Unlinks an object from its list (0x80011974). */
void obj_list_unlink(Object *obj) {
    if (obj->next != NULL) {
        obj->next->prev = obj->prev;
    }
    if (obj->prev != NULL) {
        obj->prev->next = obj->next;
    }
    obj->next = NULL;
    obj->prev = NULL;
}

/* JFG: the blocks of the object types that keep a pointer to another object, reduced */
typedef struct ObjectLinks53 {
    /* 0x00 */ u8 pad0[4];
    /* 0x04 */ Object * N64P target; // type 0x99
    /* 0x08 */ s16 unk8;       // types 0x9B, 0xA1
    /* 0x0A */ u8 padA[0xD - 0xA];
    /* 0x0D */ u8 unkD;
    /* 0x0E */ u8 padE[0x1A - 0xE];
    /* 0x1A */ u8 unk1A; // type 0x18
    /* 0x1B */ u8 unk1B;
    /* 0x1C */ u8 pad1C[0x23 - 0x1C];
    /* 0x23 */ u8 unk23; // type 0x25
    /* 0x24 */ Object * N64P unk24; // types 0x9E, 0x18
    /* 0x28 */ u8 pad28[0x2C - 0x28];
    /* 0x2C */ u16 kind;
} ObjectLinks53;

void troop_members_clear_tag(s32 id); // the troop states keep object addresses as s32 words
void troop_member_clear_link(s32 id);

/* JFG: take the object out of its list, and out of the list following it every object that points
   at it (each type dropping its pointer; a type 0x99 then joins the list of the nearest type 0x18). */
void obj_unlink_dependants(Object *obj) {
    ObjectLinks53 *links;
    s32 wasFirst;
    Object *prev;
    Object *next;
    Object *cur;
    s32 found;
    ObjectLinks53 *block;
    ObjectLinks53 *other;

    if (obj->behaviorId == 1 || obj->behaviorId == 0x18 || obj->behaviorId == 0x4D || obj->behaviorId == 0x40) {
        troop_members_clear_tag((s32) obj);
    }
    if (obj->behaviorId == 0x9B || obj->behaviorId == 0xA1) {
        troop_member_clear_link((s32) obj);
    }
    prev = obj->prev;
    next = obj->next;
    wasFirst = prev == NULL;
    if (prev != NULL) {
        prev->next = next;
    }
    if (next != NULL) {
        next->prev = prev;
    }
    obj->prev = NULL;
    obj->next = NULL;
    while (next != NULL) {
        cur = next;
        found = FALSE;
        switch (cur->behaviorId) {
            case 0x99:
                links = (ObjectLinks53 *) cur->racer;
                if (obj == links->target) {
                    links->target = NULL;
                    found = TRUE;
                }
                break;
            case 0x9E:
                block = (ObjectLinks53 *) cur->racer;
                if (obj == block->unk24) {
                    block->unk24 = NULL;
                    found = TRUE;
                }
                break;
            case 0x9B:
            case 0xA1:
                if (wasFirst) {
                    block = (ObjectLinks53 *) cur->racer;
                    found = TRUE;
                    block->unk8 = 0;
                    block->unkD = 0;
                }
                break;
            case 0x25:
                block = (ObjectLinks53 *) cur->racer;
                found = TRUE;
                block->unk23 = 1;
                break;
            case 0x18:
                block = (ObjectLinks53 *) cur->racer;
                other = (ObjectLinks53 *) block->unk24->racer;
                if (other->kind == 0x112) {
                    func_80054530(cur); // one argument: a1 still holds found (0) in the ROM
                    found = TRUE;
                } else if (other->kind == 0xE1) {
                    found = TRUE;
                    if (block->unk1A == 0x14) {
                        block->unk1B = 5;
                    }
                }
                break;
        }
        prev = cur->prev;
        next = cur->next;
        if (found) {
            cur->prev = NULL;
            cur->next = NULL;
            if (prev != NULL) {
                prev->next = next;
            }
            if (next != NULL) {
                next->prev = prev;
            }
            if (cur->behaviorId == 0x99) {
                links = (ObjectLinks53 *) cur->racer;
                D_800A0834 = obj;
                links->target = obj_find_nearest_of_type(cur->trans.x_position, cur->trans.y_position, cur->trans.z_position, 0x18);
                D_800A0834 = NULL;
                if (links->target != NULL) {
                    obj_list_insert_after(cur, links->target);
                }
            }
        }
    }
}

/* JFG: whether any racer has its unk5C0 set. */
s32 func_80011C2C(void) {
    s32 i;
    Object_Racer *racer;

    for (i = 0; i < gNumRacers; i++) {
        racer = (*gRacers)[i]->racer;
        if (racer->unk5C0 != 0) {
            return 1;
        }
    }
    return 0;
}

/* JFG: the distance between two points (0x80011C84). */
f32 point_distance(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2) {
    f32 dx = x1 - x2;
    f32 dy = y1 - y2;
    f32 dz = z1 - z2;
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

/* JFG: the squared distance between two points (0x80011CE0). */
f32 point_distance_squared(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2) {
    f32 dx = x1 - x2;
    f32 dy = y1 - y2;
    f32 dz = z1 - z2;
    return dx * dx + dy * dy + dz * dz;
}

/* JFG: a list of up to 8 entries (count D_800F2D40). This file's .bss (the yaml's 53C0 .bss piece). */
s32 D_800F2D20[8];
s32 func_80054530(); // a module function (patched in by the runtime linker)

/* JFG: add an entry to the D_800F2D20 list; when full, the oldest goes (to a module function first). */
void func_80011D1C(s32 entry) {
    s32 i;

    if (D_800F2D40 >= 8) {
        func_80054530(D_800F2D20[0]);
        i = 0;
        while (i < 7) {
            D_800F2D20[i] = D_800F2D20[i + 1];
            i++;
        }
        D_800F2D40 = 7;
    }
    D_800F2D20[D_800F2D40] = entry;
    D_800F2D40++;
}

/* JFG: remove an entry from the D_800F2D20 list (the later ones move down). */
void entry_list_remove(s32 entry) {
    s32 i;

    for (i = 0; i < D_800F2D40; i++) {
        if (entry == D_800F2D20[i]) {
            break;
        }
    }
    if (i < D_800F2D40) {
        for (; i < D_800F2D40 - 1; i++) {
            D_800F2D20[i] = D_800F2D20[i + 1];
        }
        D_800F2D40--;
    }
}

/* JFG: a camera, reduced (0x4C bytes) */
typedef struct ObjectCamera53 {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x_position;
    /* 0x10 */ f32 y_position;
    /* 0x14 */ f32 z_position;
    /* 0x18 */ u8 pad18[0x4C - 0x18];
} ObjectCamera53;

/* JFG: the block of a type 0xA7 object, reduced */
typedef struct ObjectSoundSource53 {
    /* 0x00 */ u8 pad0[0xAC];
    /* 0xAC */ u8 active;
} ObjectSoundSource53;

extern void * N64P D_800A089C; // JFG: the sound of the nearest type 0xA7 object
ObjectCamera53 *cam_get_cameras(void);
u8 camera_count_get(void);
void audspat_play_sound_at_position(u16 soundId, f32 x, f32 y, f32 z, u8 flags, void **handlePtr);
void audspat_point_set_position(void *audioPoint, f32 x, f32 y, f32 z);
void audspat_point_stop(void *handle);

/* JFG: keep sound 0xFB playing at the active type 0xA7 object nearest to any camera (stop it when
   there is none). */
void sound_nearest_emitter_update(void) {
    ObjectCamera53 *cams;
    s32 numCams;
    Object **list;
    s32 i;
    s32 start;
    s32 end;
    s32 j;
    Object *obj;
    Object *nearest;
    f32 best;
    f32 dx;
    f32 dy;
    f32 dz;
    ObjectSoundSource53 *src;

    best = 1e10f;
    nearest = NULL;
    cams = cam_get_cameras();
    numCams = camera_count_get();
    list = objGetObjList(&start, &end);
    for (i = start; i < end; i++) {
        obj = list[i];
        if (obj->behaviorId == 0xA7 && (src = (ObjectSoundSource53 *) obj->racer)->active) {
            for (j = 0; j < numCams; j++) {
                dx = obj->trans.x_position - cams[j].x_position;
                dy = obj->trans.y_position - cams[j].y_position;
                dz = obj->trans.z_position - cams[j].z_position;
                if (dx * dx + dy * dy + dz * dz < best || nearest == NULL) {
                    best = dx * dx + dy * dy + dz * dz;
                    nearest = obj;
                }
            }
        }
    }
    if (nearest != NULL) {
        if (D_800A089C == NULL) {
            audspat_play_sound_at_position(0xFB, nearest->trans.x_position, nearest->trans.y_position,
                                           nearest->trans.z_position, 1, &D_800A089C);
        } else {
            audspat_point_set_position(D_800A089C, nearest->trans.x_position, nearest->trans.y_position,
                                       nearest->trans.z_position);
        }
    } else if (D_800A089C != NULL) {
        audspat_point_stop(D_800A089C);
    }
}
