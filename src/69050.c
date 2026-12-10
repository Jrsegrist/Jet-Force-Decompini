/*
 * Level effects and the screen transitions (fades). Functions in C here are
 * from the Diddy Kong Racing decompilation (CC0 1.0), src/fade_transition.c;
 * see CREDITS.md.
 */
#include "common.h"
#include "modules/gfx.h"

/* DKR src/fade_transition.h and include/structs.h */
#define FADE_FLAG_OUT (1 << 7) // Transition fading out
#define TRIN_DISABLE_TEXTURE 0

enum TransitionStatus {
    TRANSITION_NONE,
    TRANSITION_ACTIVE
};

typedef struct FadeTransition {
    /* 0x00 */ u8 type; // top 2 bits also act as flags
    /* 0x01 */ u8 red;
    /* 0x02 */ u8 green;
    /* 0x03 */ u8 blue;
    /* 0x04 */ u16 duration;
    /* 0x06 */ u16 endTimer;
} FadeTransition;

/* .data: this file's from 0x800A67A0 to 0x800A6810 (the yaml's 69050 .data piece; the rest of it is still asm).
   DKR fade_transition.c's .data (CC0). */
s8 gTransitionFadeIn = 0;
Vertex *sTransitionVtx[2] = { NULL, NULL };
Triangle *sTransitionTris[2] = { NULL, NULL };
s32 sTransitionTaskNum = 0;

Gfx dTransitionFadeSettings[] = {
    gsDPPipeSync(),
    gsDPSetCycleType(G_CYC_1CYCLE),
    gsDPSetTextureLOD(G_TL_TILE),
    gsDPSetTextureLUT(G_TT_NONE),
    gsDPSetTextureDetail(G_TD_CLAMP),
    gsDPSetTexturePersp(G_TP_NONE),
    gsDPSetTextureFilter(G_TF_BILERP),
    gsDPSetTextureConvert(G_TC_FILT),
    gsDPSetAlphaCompare(G_AC_NONE),
    gsDPSetRenderMode(G_RM_CLD_SURF, G_RM_CLD_SURF2),
    gsSPEndDisplayList(),
};

extern Gfx dTransitionShapeSettings[];
void rendermode_reset(Gfx **dList);
extern f32 *gTransitionNextVtx;
extern f32 *gTransitionVertexTarget;
extern f32 *gTransitionVtxStep;
extern f32 gTransitionOpacityVel;
extern f32 sTransitionOpacity;
extern s32 gLastFadeBlue;
extern s32 gLastFadeBlueStep;
extern s32 gLastFadeGreen;
extern s32 gLastFadeGreenStep;
extern s32 gLastFadeRed;
extern s32 gLastFadeRedStep;
extern s32 gTransitionInvert;
extern s32 gTransitionVertexCount;
extern s32 sTransitionStatus;
extern u16 gTransitionEndTimer;
extern u16 sTransitionFadeDuration;
extern u16 sTransitionFadeTimer;
extern u8 gCurFadeAlpha;
extern u8 gCurFadeBlue;
extern u8 gCurFadeGreen;
extern u8 gCurFadeRed;

/* Size: 0x2C bytes */
typedef struct LevelEffect {
    /* 0x00 */ s16 rotation[3];
    /* 0x06 */ u8 type;
    /* 0x07 */ u8 loaded;
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ s16 timer;
    /* 0x1A */ s16 age;
    /* 0x1C */ s16 id;
    /* 0x1E */ u8 pad1E[0x24 - 0x1E];
    /* 0x24 */ void *sprite;
    /* 0x28 */ f32 unk28; // JFG: the sprite's animation frame
} LevelEffect;
extern LevelEffect D_80102760[32];
void tex_free(void *tex);
void mempool_free(void *data);

/* JFG: clear the level effects. */
void level_effects_clear(void) {
    s32 i;
    LevelEffect *effect;

    for (i = 0, effect = D_80102760; i < 32; i++, effect++) {
        effect->type = 0;
        effect->loaded = 0;
    }
}

void level_effect_unload(LevelEffect *effect);
void level_effect_load(LevelEffect *effect);
void func_800689B4(LevelEffect *effect);
s32 level_id(void);

/* JFG: start a level effect in a free slot, else in place of the oldest unloaded one (the oldest of all if every
   one is loaded). */
void level_effect_add(s32 type, f32 x, f32 y, f32 z, s16 rx, s16 ry, s16 rz, f32 scale, s32 timer) {
    UNUSED s32 pad[2];
    LevelEffect *best;
    LevelEffect *effect;
    s32 i;
    u8 loaded;

    effect = D_80102760;
    best = NULL;
    i = 0;
    do {
        i++;
        if (effect->type == 0) {
            best = effect;
        }
        effect++;
    } while (i < 32 && best == NULL);
    if (best == NULL) {
        best = D_80102760;
        loaded = best->loaded;
        for (i = 1, effect = &D_80102760[1]; i < 32; i++, effect++) {
            if (!effect->loaded) {
                if (loaded || best->age < effect->age) {
                    loaded = FALSE;
                    best = effect;
                }
            } else if (loaded && best->age < effect->age) {
                best = effect;
            }
        }
    }
    if (best->loaded) {
        level_effect_unload(best);
    }
    best->rotation[0] = rx;
    best->rotation[1] = ry;
    best->rotation[2] = rz;
    best->type = type;
    best->scale = scale;
    best->x = x;
    best->y = y;
    best->z = z;
    best->timer = timer;
    best->age = 0;
    best->id = level_id();
    best->unk28 = 0.0f;
    func_800689B4(best);
    level_effect_load(best);
}

/* JFG: free the loaded level effects and clear their types. */
void level_effects_reset(void) {
    s32 i;
    LevelEffect *effect;

    for (i = 0, effect = D_80102760; i < 32; i++, effect++) {
        if (effect->loaded) {
            level_effect_unload(effect);
        }
        effect->type = 0;
    }
}

void level_effect_unload(LevelEffect *effect);

/* JFG: free the loaded level effects. */
void level_effects_unload_all(void) {
    s32 i;
    LevelEffect *effect = D_80102760;

    for (i = 0; i < 32; i++, effect++) {
        if (effect->loaded) {
            level_effect_unload(effect);
        }
    }
}

void level_effect_load(LevelEffect *effect);

/* JFG: release every active level effect whose id (s16 at 0x1C) matches. */
void level_effects_release_id(s32 id) {
    s32 i;
    LevelEffect *effect;

    for (i = 0, effect = D_80102760; i < 32; i++, effect++) {
        if (effect->type && id == *(s16 *) ((u8 *) effect + 0x1C)) {
            level_effect_load(effect);
        }
    }
}

void func_800689B4(LevelEffect *effect) {
}

void *func_80056798(s32 assetID, s32 flags);

void level_effect_load(LevelEffect *effect) {
    if (!effect->loaded) {
        if (effect->type == 4) {
            effect->sprite = func_80056798(0x57, 0);
        }
        effect->loaded = TRUE;
    }
}

void sprite_free(void *sprite);

void level_effect_unload(LevelEffect *effect) {
    if (effect->loaded) {
        if (effect->type == 4) {
            sprite_free(effect->sprite);
        }
        effect->loaded = FALSE;
    }
}

s32 sprite_anim_advance(void *sprite, s32 *flags, u32 updateRate, f32 *frame, u32 speed);

/* JFG: count down the level effects, releasing the expired ones and animating the sprites. */
void level_effects_update(s32 updateRate) {
    s32 i;
    s32 arg;
    LevelEffect *effect;

    for (i = 0, effect = D_80102760; i < 32; i++, effect++) {
        if (effect->type) {
            effect->timer -= updateRate;
            effect->age += updateRate;
            if (effect->timer <= 0) {
                effect->timer = 0;
                if (effect->loaded) {
                    level_effect_unload(effect);
                }
                effect->type = 0;
            } else if (effect->type == 4) {
                arg = 1;
                if (sprite_anim_advance(effect->sprite, &arg, 0xF, (f32 *) &effect->unk28, updateRate)) {
                    effect->timer = 0;
                }
            }
        }
    }
}

/* JFG: the camera's position (the transform's, as in DKR) */
typedef struct EffectCamera {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
} EffectCamera;
EffectCamera *cam_get_active_camera(void);
void render_sprite_billboard(Gfx **dList, Mtx **mtx, Vertex **verts, LevelEffect *trans, void *sprite, s32 flags,
                             u8 alpha);

/* JFG: draw the loaded sprite level effects (type 4), farthest from the camera first.
   (dx doubles as the swap temporary.) The fourth parameter, which the function never needs (its incoming value
   is homed and ignored), is reused as the effect pointer: the empty `if (effect) {}` on its incoming value gives
   the target's registers, and the pad keeps the frame word the local had. */
void func_80068B54(Gfx **dList, Mtx **mtx, Vertex **vtx, LevelEffect *effect) {
    s32 i;
    s32 count;
    EffectCamera *cam;
    UNUSED s32 pad0;
    s32 sorted;
    UNUSED f32 pad;
    f32 dx;
    f32 dist[32];
    f32 dy;
    LevelEffect *effects[32];
    f32 dz;

    cam = cam_get_active_camera();
    if (effect) {}
    effect = D_80102760;
    i = 0;
    count = 0;
    for (; i < 32; i++, effect++) {
        if (effect->type && effect->loaded) {
            dx = cam->x - effect->x;
            dy = cam->y - effect->y;
            dz = cam->z - effect->z;
            effects[count] = effect;
            dist[count] = dx * dx + dy * dy + dz * dz;
            count++;
        }
    }
    if (count > 0) {
        do {
            sorted = TRUE;
            for (i = 0; i < count - 1; i++) {
                if (dist[i] < dist[i + 1]) {
                    effect = effects[i];
                    effects[i] = effects[i + 1];
                    effects[i + 1] = effect;
                    dx = dist[i];
                    dist[i] = dist[i + 1];
                    dist[i + 1] = dx;
                    sorted = FALSE;
                }
            }
        } while (!sorted);
        for (i = 0; i < count; i++) {
            if (effects[i]->type == 4) {
                render_sprite_billboard(dList, mtx, vtx, effects[i], effects[i]->sprite, 2, 0xFF);
            }
        }
    }
}

void effect_texture_pair_free(void **cone) {
    if (cone[0] != NULL) {
        tex_free(cone[0]);
    }
    if (cone[1] != NULL) {
        tex_free(cone[1]);
    }
    mempool_free(cone);
}

typedef struct EffectMesh {
    /* 0x00 */ void *tex1;
    /* 0x04 */ void *tex2;
    /* 0x08 */ u8 *verts[2]; // double-buffered vertices
    /* 0x10 */ u8 *tris;
    /* 0x14 */ u8 numPoints;
    /* 0x15 */ u8 segments;
    /* 0x16 */ u8 vertFrame; // the current vertex buffer
    /* 0x17 */ u8 pad17;
    /* 0x18 */ f32 radius;
    /* 0x1C */ s16 unk1C;
    /* 0x1E */ s16 unk1E;
    /* 0x20 */ s16 height;
    /* 0x22 */ s16 x;
    /* 0x24 */ s16 y;
    /* 0x26 */ s16 z;
} EffectMesh;
void *mempool_alloc_safe(s32 size, u32 colourTag);
void *load_texture(s32 assetIndex);
void effect_mesh_build_fan(EffectMesh *mesh, s16 x, s16 y, s16 z, s16 rotX, s16 rotY, f32 radius, f32 depth);
void effect_mesh_build_cone(EffectMesh *mesh, s16 x, s16 y, s16 z, s16 rotX, s16 rotY, f32 radius, f32 depth);
void effect_mesh_set_uvs(EffectMesh *mesh, s16 angle);

/* JFG: allocate an effect mesh with its three vertex buffers (segments + 1 points), load its two textures
   and build it (a single point when segments is 0). */
EffectMesh *effect_mesh_create(s16 x, s16 y, s16 z, s16 arg3, s16 arg4, f32 arg5, f32 arg6, s32 segments, s32 tex1,
                          s32 tex2) {
    s32 sizeA;
    s32 sizeB;
    EffectMesh *mesh;

    if (segments == 0) {
        sizeA = 0x280;
        sizeB = 0x154;
    } else {
        sizeA = segments * 16;
        sizeB = segments * 10 + 10;
    }
    mesh = mempool_alloc_safe(sizeof(EffectMesh) + sizeA + (sizeB * 2), -1);
    if (mesh != NULL) {
        if (tex1 >= 0) {
            mesh->tex1 = load_texture(tex1);
        } else {
            mesh->tex1 = NULL;
        }
        if (tex2 >= 0) {
            mesh->tex2 = load_texture(tex2);
        } else {
            mesh->tex2 = NULL;
        }
        mesh->tris = (u8 *) mesh + 0x28;
        mesh->verts[0] = mesh->tris + sizeA;
        mesh->verts[1] = mesh->verts[0] + sizeB;
        mesh->numPoints = segments + 1;
        mesh->vertFrame = 0;
        mesh->segments = segments;
        mesh->unk1E = arg4;
        mesh->unk1C = arg3;
        mesh->height = arg6;
        mesh->radius = arg5;
        mesh->x = x;
        mesh->y = y;
        mesh->z = z;
        if (segments + 1 == 1) {
            effect_mesh_build_fan(mesh, x, y, z, arg3, arg4, arg5, arg6);
        } else {
            effect_mesh_build_cone(mesh, x, y, z, arg3, arg4, arg5, arg6);
        }
        effect_mesh_set_uvs(mesh, 0);
    }
    return mesh;
}

f32 func_80049C30(s32 angle);
f32 func_80049C34(s32 angle);
void vertices_rotate_translate(s32 count, s16 x, s16 y, s16 z, s16 rotX, s16 rotY, f32 *src, Vertex *dst);

/* JFG: build a cone mesh: the tip at depth below the centre, a ring of segments points of the given radius,
   both vertex buffers placed at (x, y, z) with the rotation, and one triangle from the tip per segment. */
void effect_mesh_build_cone(EffectMesh *mesh, s16 x, s16 y, s16 z, s16 rotX, s16 rotY, f32 radius, f32 depth) {
    f32 *p;
    s32 angle;
    s32 step;
    s32 i;
    Triangle *tri;
    s32 n;
    /* The tip and segments points are written: 17 for m073's 16-segment cone. Under IDO the 17th point runs into
       pad and n's word above the array; a host build (PORT_HOST) gives the array that row instead. */
#ifdef PORT_HOST
    f32 pts[17][3];
#else
    UNUSED s32 pad[2];
    f32 pts[16][3];
#endif

    pts[0][2] = -depth;
    pts[0][0] = 0.0f;
    pts[0][1] = 0.0f;
    n = mesh->segments;
    p = pts[1];
    angle = 0;
    step = 0x10000 / n;
    while (n--) {
        p[0] = func_80049C34(angle) * radius;
        p[1] = func_80049C30(angle) * radius;
        p[2] = 0.0f;
        p += 3;
        angle += step;
    }
    for (i = 0; i < 2; i++) {
        vertices_rotate_translate(mesh->numPoints, x, y, z, rotX, rotY, pts[0], (Vertex *) mesh->verts[i]);
    }
    tri = (Triangle *) mesh->tris;
    for (i = 1; i <= mesh->segments; i++) {
        tri->flags = 0;
        tri->vi0 = i;
        tri->vi1 = i + 1;
        tri->vi2 = 0;
        tri++;
    }
    tri[-1].vi1 = 1;
}

/* JFG: build a fan mesh: the tip at depth below the centre, an inner ring of 8 points of the given radius and an
   outer ring four times as wide a third of the way down, both vertex buffers placed at (x, y, z) with the
   rotation, then the triangles: two between the rings and one from the tip per segment. */
void effect_mesh_build_fan(EffectMesh *mesh, s16 x, s16 y, s16 z, s16 rotX, s16 rotY, f32 radius, f32 depth) {
    f32 *p;
    s32 i;
    UNUSED s32 pad;
    f32 outerRadius;
    f32 outerDepth;
    Triangle *tri;
    f32 pts[17][3];

    outerRadius = radius * 4.0f;
    outerDepth = depth * 0.33f;
    pts[0][2] = -depth;
    p = pts[1];
    outerDepth = -outerDepth;
    pts[0][0] = 0.0f;
    pts[0][1] = 0.0f;
    for (i = 0; i < 8; i++) {
        f32 s;
        f32 c;

        s = func_80049C34(i << 13);
        c = func_80049C30(i << 13);
        p[0] = radius * s;
        p[1] = radius * c;
        p[2] = 0.0f;
        p[24] = outerRadius * s;
        p[25] = outerRadius * c;
        p[26] = outerDepth;
        p += 3;
    }
    for (i = 0; i < 2; i++) {
        vertices_rotate_translate(17, x, y, z, rotX, rotY, pts[0], (Vertex *) mesh->verts[i]);
    }
    tri = (Triangle *) mesh->tris;
    for (i = 1; i < 9; i++) {
        tri[0].flags = 0;
        tri[0].vi0 = i;
        tri[0].vi1 = i + 8;
        tri[0].vi2 = (i & 7) + 9;
        tri[1].flags = 0;
        tri[1].vi0 = i;
        tri[1].vi1 = (i & 7) + 9;
        tri[1].vi2 = (i & 7) + 1;
        tri += 2;
    }
    for (i = 1; i < 9; i++) {
        tri[0].flags = 0;
        tri[0].vi0 = i;
        tri[0].vi1 = (i & 7) + 9;
        tri[0].vi2 = i + 8;
        tri[1].flags = 0;
        tri[1].vi0 = i;
        tri[1].vi1 = (i & 7) + 1;
        tri[1].vi2 = (i & 7) + 9;
        tri += 2;
    }
    for (i = 1; i < 9; i++) {
        tri->flags = 0;
        tri->vi0 = i;
        tri->vi1 = (i & 7) + 1;
        tri->vi2 = 0;
        tri++;
    }
}

/* JFG: set an effect mesh's texture coordinates for the texture rotated by angle: a fan (no segments) gets its 32
 * triangles mapped through the inner and outer rings, a cone gets a ring of segments + 1 points around the
 * texture centre. */
void effect_mesh_set_uvs(EffectMesh *mesh, s16 angle) {
    s32 w;
    s32 h;
    s32 n;
    s32 step;
    s32 i;
    UNUSED s32 pad;
    s16 u[20];
    s16 v[20];
    f32 s;
    Triangle *tri;
    f32 c;
    f32 fw;
    f32 fh;

    if (mesh == NULL) {
        return;
    }
    n = angle;
    if (mesh->tex1 == NULL) {
        return;
    }
    w = ((u8 *) mesh->tex1)[0] << 4;
    h = ((u8 *) mesh->tex1)[1] << 4;
    tri = (Triangle *) mesh->tris;
    if (mesh->segments == 0) {
        fw = w - 1;
        fh = h - 1;
        for (i = 0; i < 8; i++) {
            s = func_80049C34(n);
            c = func_80049C30(n);
            u[i + 1] = (s32) (102.4f * s) + w;
            v[i + 1] = (s32) (102.4f * c) + h;
            u[i + 9] = (s32) (fw * s) + w;
            v[i + 9] = (s32) (fh * c) + h;
            n += 0x2000;
        }
        n = 32;
        while (n--) {
            tri->uv[0][0] = u[tri->vi0];
            tri->uv[0][1] = v[tri->vi0];
            tri->uv[1][0] = u[tri->vi1];
            tri->uv[1][1] = v[tri->vi1];
            tri->uv[2][0] = u[tri->vi2];
            tri->uv[2][1] = v[tri->vi2];
            tri++;
        }
        n = 8;
        step = 0x2000;
    } else {
        n = mesh->segments;
        step = 0x10000 / n;
    }
    fw = w - 1;
    fh = h - 1;
    for (i = 0; i <= n; i++, angle += step) {
        u[i] = (s32) (func_80049C34(angle) * fw) + w;
        v[i] = (s32) (func_80049C30(angle) * fh) + h;
    }
    for (i = 0; i < n; i++) {
        tri->uv[0][0] = u[i];
        tri->uv[0][1] = v[i];
        tri->uv[1][0] = u[i + 1];
        tri->uv[1][1] = v[i + 1];
        tri->uv[2][0] = w;
        tri->uv[2][1] = h;
        tri++;
    }
}

void func_8004944C(void *angles, f32 *vec);
f32 func_80049C30(s32 angle);
f32 func_80049C34(s32 angle);
void vertices_rotate_translate(s32 count, s16 x, s16 y, s16 z, s16 rotX, s16 rotY, f32 *src, Vertex *dst);

/* JFG: flip an effect mesh's vertex buffer and move its tip; a fan mesh (segments 0) also gets its ring of 8
   points, wider and deeper the higher brightness is above 0x80. */
void effect_mesh_update(EffectMesh *mesh, s16 depth, s32 brightness) {
    f32 *p;
    f32 pts[8][3];
    Vertex *verts;
    f32 f;
    f32 radius;
    f32 height;
    s32 i;

    if (mesh != NULL) {
        mesh->vertFrame ^= 1;
        verts = (Vertex *) mesh->verts[mesh->vertFrame];
        p = pts[0];
        pts[0][2] = -depth;
        func_8004944C(&mesh->unk1C, p);
        verts->x = (s32) pts[0][0] + mesh->x;
        verts->y = (s32) pts[0][1] + mesh->y;
        verts->z = (s32) pts[0][2] + mesh->z;
        if (mesh->segments == 0) {
            radius = mesh->radius;
            height = mesh->height;
            if (brightness < 0x80) {
                f = 0.0f;
            } else if (brightness >= 0x100) {
                f = 1.0f;
            } else {
                f = (brightness - 0x7F) * 0.0078125f;
            }
            radius *= 1.0f + 2.0f * f;
            height *= 0.25f * f;
            for (i = 0; i < 8; i++) {
                p[0] = func_80049C34(i << 13) * radius;
                p[1] = func_80049C30(i << 13) * radius;
                p[2] = -height;
                p += 3;
            }
            vertices_rotate_translate(8, mesh->x, mesh->y, mesh->z, mesh->unk1C, mesh->unk1E, pts[0], verts + 9);
        }
    }
}

#ifdef NON_MATCHING
void func_80055C00();

/* NON_MATCHING: 3 words: segments in v0 (target a2); `if (hasTex) {}` before the strip's gSPPolygon (hasTex is
   always set) put numPoints and its * 8 in the target's v1/a0 */
/* JFG: draw an effect mesh: one textured fan of 18 points (segments 0) or a strip of segments triangles. */
void func_80069BE8(Gfx **dList, EffectMesh *mesh, s32 flags, u8 alpha) {
    s32 hasTex;

    if (mesh != NULL) {
        gDPPipeSync((*dList)++);
        gDPSetPrimColor((*dList)++, 0, 0, 255, 255, 255, alpha);
        gDPSetEnvColor((*dList)++, 255, 255, 255, 0);
        if (mesh->tex1 != NULL) {
            hasTex = TRUE;
        } else {
            hasTex = FALSE;
        }
        if (mesh->segments == 0) {
            gSPVertexJFG((*dList)++, OS_K0_TO_PHYSICAL(mesh->verts[mesh->vertFrame]), 18, 0);
            func_80055C00(dList, mesh->tex2, flags, 0);
            gSPPolygon((*dList)++, OS_K0_TO_PHYSICAL(mesh->tris), 16, hasTex);
            func_80055C00(dList, mesh->tex1, flags, 0);
            gSPPolygon((*dList)++, OS_K0_TO_PHYSICAL(mesh->tris + 0x200), 8, hasTex);
            func_80055C00(dList, mesh->tex2, flags, 0);
            gSPPolygon((*dList)++, OS_K0_TO_PHYSICAL(mesh->tris + 0x100), 16, hasTex);
        } else {
            func_80055C00(dList, mesh->tex1, flags, 0);
            gDma1p((*dList)++, G_VTX, OS_K0_TO_PHYSICAL(mesh->verts[mesh->vertFrame]),
                   mesh->numPoints * 8 + 8 + mesh->numPoints * 2,
                   (mesh->numPoints * 8) | ((u32) OS_K0_TO_PHYSICAL(mesh->verts[mesh->vertFrame]) & 6));
            if (hasTex) {}
            gSPPolygon((*dList)++, OS_K0_TO_PHYSICAL(mesh->tris), mesh->segments, hasTex);
        }
        gDPPipeSync((*dList)++);
        gDPSetPrimColor((*dList)++, 0, 0, 255, 255, 255, 255);
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/69050", func_80069BE8);
#endif

f32 func_80049C30(s32 angle);
f32 func_80049C34(s32 angle);

/* JFG: rotate count points (rotY, then rotX), add (x, y, z) and write them as white vertices. */
void vertices_rotate_translate(s32 count, s16 x, s16 y, s16 z, s16 rotX, s16 rotY, f32 *src, Vertex *dst) {
    f32 sinY;
    f32 cosY;
    f32 sinX;
    f32 cosX;
    f32 px;
    f32 py;
    f32 pz;
    f32 t;

    sinY = func_80049C34(rotY);
    cosY = func_80049C30(rotY);
    sinX = func_80049C34(rotX);
    cosX = func_80049C30(rotX);
    while (count--) {
        px = src[0];
        py = src[1];
        pz = src[2];
        src += 3;
        t = pz * cosY + py * sinY;
        dst->x = (s32) (px * cosX + t * sinX) + x;
        dst->y = (s32) (py * cosY - pz * sinY) + y;
        dst->z = (s32) (t * cosX - px * sinX) + z;
        dst->r = 255;
        dst->g = 255;
        dst->b = 255;
        dst->a = 255;
        dst++;
    }
}

/* JFG: a textured two-triangle quad with two vertex frames (ripple_quad_draw) */
typedef struct RippleTexture {
    /* 0x00 */ u8 width;
    /* 0x01 */ u8 height;
    /* 0x02 */ u8 pad2[4];
    /* 0x06 */ s16 flags;
    /* 0x08 */ u8 pad8[0x12 - 0x8];
    /* 0x12 */ u16 numFrames; // JFG: in 1/256 frame units, as texFrame
} RippleTexture;

/* JFG: one triangle strip set of a ripple's child effect: vertices, an optional second vertex set drawn with the
   same triangles, and the triangles */
typedef struct RippleStrip {
    /* 0x00 */ u8 *vtx;
    /* 0x04 */ u8 *vtx2;
    /* 0x08 */ u8 *tris;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 numTris;
} RippleStrip;

/* JFG: a ripple's child effect (a trail of strips), 0x40 bytes followed by its buffers */
typedef struct RippleChild {
    /* 0x00 */ u8 unk0;
    /* 0x01 */ u8 numSegments;
    /* 0x02 */ u8 unk2;
    /* 0x03 */ u8 numFrames;
    /* 0x04 */ f32 unk4;
    /* 0x08 */ s16 unk8;
    /* 0x0A */ s16 texStep;
    /* 0x0C */ f32 unkC;
    /* 0x10 */ RippleStrip *strips;
    /* 0x14 */ struct RippleSeg *unk14; // the trail's segments, a ring of numSegments
    /* 0x18 */ Vertex *vtx[4];
    /* 0x28 */ Triangle *tris[2];
    /* 0x30 */ RippleTexture *tex;
    /* 0x34 */ s16 texFrame;
    /* 0x36 */ s16 texSpeed;
    /* 0x38 */ u8 numStrips;
    /* 0x39 */ u8 unk39;
    /* 0x3A */ u8 unk3A;
    /* 0x3B */ u8 unk3B;
} RippleChild;

void *mempool_alloc(s32 size, u32 colourTag);
void *load_texture(s32 assetIndex);
void mempool_free(void *data);
RippleChild *ripple_trail_create(s32 type, f32 length, f32 start, f32 end, s32 texID, f32 speed);

#ifdef NON_MATCHING
/* NON_MATCHING (186 words, from 352, after the empty ifs on always-set values below): one word short (the ROM copies half and numVerts to v0/v1 before the alloc call); the registers of
   frames/half at the top and the spill slots differ */
/* JFG: allocate and set up a ripple's child effect: segments from length (60 per unit, two per pair), two
   triangle buffers, the strips and four (type 0) or two vertex buffers, all white; frees it if the texture
   doesn't load. */
RippleChild *ripple_trail_create(s32 type, f32 length, f32 start, f32 end, s32 texID, f32 speed) {
    s32 frames;
    s32 half;
    s32 numVerts;
    s32 numTris;
    s32 count;
    s32 i;
    s32 j;
    s32 trisSize;
    s32 vtxSize;
    s32 stripsSize;
    s32 size14;
    u8 *p;
    RippleChild *child;
    s32 numBufs;

    frames = length * 60.0f;
    half = (frames + 5) >> 1;
    numVerts = numTris = half * 2;
    count = 2;
    numBufs = 2;
    if (type == 0) {
        count = 4;
    }
    vtxSize = numVerts * 10;
    size14 = half * 20;
    stripsSize = half * 16;
    trisSize = numTris * 16;
    child = mempool_alloc(stripsSize + size14 + count * vtxSize + trisSize * 2 + 0x40, 0xFFFF);
    if (child != NULL) {
        p = (u8 *) child + 0x40;
        for (i = 0; i < numBufs; i++) {
            child->tris[i] = (Triangle *) (p + i * trisSize);
        }
        p = (u8 *) child->tris[1] + trisSize;
        child->vtx[2] = NULL;
        child->strips = (RippleStrip *) p;
        p += stripsSize;
        child->vtx[3] = NULL;
        child->unk14 = (struct RippleSeg *) p;
        p += size14;
        for (i = 0; i < count; i++) {
            child->vtx[i] = (Vertex *) (p + i * vtxSize);
        }
        child->tex = load_texture(texID);
        if (child->tex != NULL) {
            if (type) {
                child->unk0 = 1;
            } else {
                child->unk0 = 0;
            }
            child->numSegments = half;
            child->unk8 = 0;
            child->unk2 = 0;
            child->unk4 = start;
            child->numFrames = frames;
            child->texStep = ((child->tex->height - 1) << 8) / child->numFrames;
            child->unkC = (end - start) / child->numFrames;
            for (i = 0; i < count; i++) {
                for (j = 0; j < numVerts; j++) {
                    child->vtx[i][j].r = 255;
                    child->vtx[i][j].g = 255;
                    child->vtx[i][j].b = 255;
                }
            }
            for (i = 0; i < numBufs; i++) {
                for (j = 0; j < numTris; j++) {
                    child->tris[i][j].flags = 0x40;
                }
            }
            if (size14) {}
            child->texFrame = 0;
            child->numStrips = 0;
            child->unk39 = 0;
            child->unk3A = 0;
            child->unk3B = 0;
            child->texSpeed = (speed * 256.0f) / 60.0f;
        } else {
            mempool_free(child);
            child = NULL;
            if (i) {}
            if (stripsSize) {}
        }
    }
    return child;
}
#else
INCLUDE_ASM("asm/nonmatchings/69050", func_8006A0C0);
#endif

/* JFG: a ripple effect's level object header (only the fields used here) */
typedef struct RippleHeader {
    /* 0x00 */ u8 pad0[0x73];
    /* 0x73 */ s8 childType;
    /* 0x74 */ u8 pad74[4];
    /* 0x78 */ f32 unk78;
    /* 0x7C */ s16 textureID;
    /* 0x7E */ s16 unk7E;
    /* 0x80 */ f32 unk80;
    /* 0x84 */ f32 unk84;
    /* 0x88 */ f32 unk88;
    /* 0x8C */ s16 unk8C;
    /* 0x8E */ s16 unk8E;
} RippleHeader;

typedef struct RippleObj {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x1C - 0x18];
    /* 0x1C */ f32 vx;
    /* 0x20 */ f32 vy;
    /* 0x24 */ f32 vz;
    /* 0x28 */ u8 pad28[0x40 - 0x28];
    /* 0x40 */ RippleHeader *header;
    /* 0x44 */ u8 pad44[0x58 - 0x44];
    /* 0x58 */ void *data;
} RippleObj;

typedef struct RippleTri {
    u8 flags;
    u8 vi0, vi1, vi2;
    s16 u0, v0;
    s16 u1, v1;
    s16 u2, v2;
} RippleTri;

typedef struct RippleVtx {
    s16 x, y, z;
    u8 r, g, b, a;
} RippleVtx;

/* JFG: a ripple's data block (two textured triangles over two sets of four vertices) */
typedef struct RippleInit {
    /* 0x00 */ RippleTri tris[2];
    /* 0x20 */ RippleVtx vtx[2][4];
    /* 0x70 */ struct RippleTexture *tex;
    /* 0x74 */ u8 frame;
    /* 0x75 */ u8 fadingIn;
    /* 0x76 */ s16 alpha;
    /* 0x78 */ s16 texFrame;
    /* 0x7A */ s16 texFrameRate;
    /* 0x7C */ f32 halfSize;
    /* 0x80 */ f32 unk80; // JFG: the level height under it
    /* 0x84 */ void *child;
} RippleInit;

u8 *align4(u8 *address); // also rounds sizes up (passed as addresses)
s32 track_height_at(f32 xIn, f32 zIn, f32 *outY, s32 flags);

/* JFG: set up a ripple's data block at r (aligned up to 8): its texture, two triangles, white vertices and its
   child effect. Returns the bytes used (alignment included), 0 if the texture didn't load.
   (The alignment remainder is not a variable; the unused words keep the frame.) */
s32 ripple_data_init(RippleObj *obj, RippleInit *r) {
    s32 pad;
    s32 unused[6];
    RippleHeader *hdr;
    RippleVtx *v;
    RippleTri *tri;
    s32 w;
    s32 h;
    s32 i;

    if ((((s32) r) & 7) != 0) {
        pad = 8 - (((s32) r) & 7);
        r = (RippleInit *) (((u8 *) r) + pad);
    } else {
        pad = 0;
    }
    pad += (s32) align4((u8 *) sizeof(RippleInit));
    hdr = obj->header;
    obj->data = r;
    r->tex = load_texture(hdr->textureID);
    if (r->tex == 0) {
        return 0;
    }
    tri = r->tris;
    w = (((u8 *) r->tex)[0] - 1) << 5;
    h = (((u8 *) r->tex)[1] - 1) << 5;
    tri[0].flags = 0x40;
    tri[0].vi0 = 0;
    tri[0].u0 = w;
    tri[0].v0 = 0;
    tri[0].vi1 = 1;
    tri[0].u1 = 0;
    tri[0].v1 = 0;
    tri[0].vi2 = 2;
    tri[0].u2 = w;
    tri[0].v2 = h;
    tri[1].flags = 0x40;
    tri[1].vi0 = 1;
    tri[1].u0 = 0;
    tri[1].v0 = 0;
    tri[1].vi1 = 2;
    tri[1].u1 = w;
    tri[1].v1 = h;
    tri[1].vi2 = 3;
    tri[1].u2 = 0;
    tri[1].v2 = h;
    for (i = 0; i < 2; i++) {
        ;
        r->vtx[i][1].r = 255;
        r->vtx[i][1].g = 255;
        r->vtx[i][1].b = 255;
        r->vtx[i][1].a = 255;
        r->vtx[i][2].r = 255;
        r->vtx[i][2].g = 255;
        r->vtx[i][2].b = 255;
        r->vtx[i][2].a = 255;
        r->vtx[i][3].r = 255;
        r->vtx[i][3].g = 255;
        r->vtx[i][3].b = 255;
        r->vtx[i][3].a = 255;
        r->vtx[i][0].r = 255;
        r->vtx[i][0].g = 255;
        r->vtx[i][0].b = 255;
        r->vtx[i][0].a = 255;
    }

    r->frame = 0;
    r->fadingIn = 0;
    r->alpha = 0;
    r->texFrame = 0;
    r->texFrameRate = hdr->unk7E;
    r->halfSize = hdr->unk78;
    track_height_at(obj->x, obj->z, &r->unk80, 0x2000);
    r->child = 0;
    if (hdr->childType != -1) {
        r->child = ripple_trail_create(hdr->childType, hdr->unk88, hdr->unk80, hdr->unk84, hdr->unk8C, hdr->unk8E);
    }
    return pad;
}

void tex_free(void *tex);
void mempool_free(void *data);

void ripple_child_free(u8 *obj) {
    void *tex = *(void **) (obj + 0x30);
    if (tex != NULL) {
        tex_free(tex);
    }
    mempool_free(obj);
}

void ripple_quad_free(u8 *ripple) {
    if (*(void **) (ripple + 0x70) != NULL) {
        tex_free(*(void **) (ripple + 0x70));
    }
    if (*(void **) (ripple + 0x84) != NULL) {
        ripple_child_free(*(void **) (ripple + 0x84));
    }
}

/* JFG: one segment of a ripple's trail (20 bytes) */
typedef struct RippleSeg {
    /* 0x00 */ u8 life;   // frames left
    /* 0x01 */ u8 flags;  // 0x80: starts a strip; 0x7F: alpha
    /* 0x02 */ s16 angle; // the heading it was laid at
    /* 0x04 */ s16 v;     // texture v, scrolled each frame
    /* 0x06 */ s16 y;
    /* 0x08 */ f32 x;
    /* 0x0C */ f32 z;
    /* 0x10 */ f32 width; // half-width, growing each frame
} RippleSeg;

extern s32 D_800A6950;

/* JFG: update a ripple's trail: drop the segments that ran out, fade the trail in or out, lay a new segment at
   x, y, z across the heading, then build the current vertex frame and triangles from the live segments (one
   strip per run, starting a new one at a flagged segment and every 16 triangles), and animate the texture. */
void func_8006A924(RippleChild *child, f32 x, f32 y, f32 z, s16 angle, s32 updateRate) {
    Vertex *vtx;
    Vertex *vtx2;
    Triangle *tri;
    s32 started;
    s32 k;
    s32 numTris;
    s32 numVerts;
    s32 i;
    s32 uMax;
    RippleSeg *seg;
    s32 n;
    s32 restart;
    s32 alpha;
    s32 v;
    f32 s;
    f32 c;

    n = child->unk3B;
    i = child->unk39;
    while (n--) {
        seg = &child->unk14[i];
        i++;
        if (i >= child->numSegments) {
            i = 0;
        }
        if (seg->life <= updateRate) {
            child->unk39 = i;
            child->unk3B--;
        } else {
            n = 0;
        }
    }
    restart = FALSE;
    child->unk14[child->unk39].flags |= 0x80;
    if (child->unk0 & 2) {
        if (child->unk8 == 0) {
            restart = TRUE;
        }
        child->unk8 += 0x40;
        if (child->unk8 >= 256) {
            child->unk8 = 255;
        }
        D_800A6950 += updateRate << 4;
        if (D_800A6950 >= 256) {
            D_800A6950 = 255;
        }
    } else {
        child->unk8 -= 0x40;
        if (child->unk8 < 0) {
            child->unk8 = 0;
        }
        D_800A6950 -= updateRate << 4;
        if (D_800A6950 < 0) {
            D_800A6950 = 0;
        }
    }
    if (child->unk8 != 0 && child->unk3B < child->numSegments) {
        seg = &child->unk14[child->unk3A];
        seg->life = child->numFrames;
        seg->flags = child->unk8 >> 1;
        if (restart) {
            seg->flags |= 0x80;
        }
        seg->angle = angle;
        seg->v = (child->tex->height - 1) << 8;
        seg->y = y;
        seg->x = x;
        seg->z = z;
        seg->width = child->unk4;
        child->unk3A++;
        if (child->unk3A >= child->numSegments) {
            child->unk3A = 0;
        }
        child->unk3B++;
    }
    child->unk2 = 1 - child->unk2;
    child->numStrips = 0;
    if (child->unk3B != 0) {
        i = child->unk39;
        vtx = child->vtx[child->unk2];
        vtx2 = child->vtx[child->unk2 + 2];
        tri = child->tris[child->unk2];
        k = 0;
        numTris = 0;
        numVerts = 0;
        started = FALSE;
        uMax = (child->tex->width - 1) << 5;
        if (i != child->unk3A) {
            do {
                seg = &child->unk14[i];
                i++;
                if (i >= child->numSegments) {
                    i = 0;
                }
                if (seg->flags & 0x80) {
                    k = 0;
                    if (started) {
                        child->strips[child->numStrips].unkC = numVerts;
                        child->strips[child->numStrips].numTris = numTris;
                        child->numStrips++;
                    }
                    started = TRUE;
                    child->strips[child->numStrips].vtx = (u8 *) vtx;
                    child->strips[child->numStrips].vtx2 = (u8 *) vtx2;
                    child->strips[child->numStrips].tris = (u8 *) tri;
                    numTris = 0;
                    numVerts = 0;
                }
                if (vtx2) {} // (no code; vtx2 is set before the loop) gives vtx2 its saved register over child
                seg->life -= updateRate;
                seg->width += child->unkC * updateRate;
                seg->v -= child->texStep * updateRate;
                s = func_80049C34(seg->angle) * seg->width;
                c = func_80049C30(seg->angle) * seg->width;
                alpha = ((seg->flags & 0x7F) * D_800A6950) >> 7;
                vtx->x = seg->x - c;
                vtx->y = seg->y;
                vtx->z = seg->z + s;
                vtx->a = alpha;
                vtx++;
                numVerts += 2;
                if (vtx2 == NULL) {
                    vtx->x = seg->x + c;
                    vtx->z = seg->z - s;
                } else {
                    vtx2 += 2;
                    vtx->x = seg->x;
                    vtx->z = seg->z;
                    vtx2[-2].x = seg->x + c;
                    vtx2[-2].y = seg->y;
                    vtx2[-2].z = seg->z - s;
                    vtx2[-2].a = alpha;
                    vtx2[-1].x = vtx->x;
                    vtx2[-1].y = seg->y;
                    vtx2[-1].z = vtx->z;
                    vtx2[-1].a = alpha;
                }
                vtx->y = seg->y;
                vtx->a = alpha;
                v = seg->v >> 3;
                vtx++;
                if (k != 0) {
                    tri[0].vi2 = k;
                    tri[0].uv[2][0] = 0;
                    tri[0].uv[2][1] = v;
                    tri[1].vi1 = k;
                    tri[1].uv[1][0] = 0;
                    tri[1].uv[1][1] = v;
                    tri[1].vi2 = k + 1;
                    tri[1].uv[2][0] = uMax;
                    tri[1].uv[2][1] = v;
                    tri += 2;
                    numTris += 2;
                    if (k + 2 >= 17) {
                        k = 0;
                    }
                }
                tri[0].vi0 = k;
                tri[0].uv[0][0] = 0;
                tri[0].uv[0][1] = v;
                tri[0].vi1 = k + 1;
                tri[0].uv[1][0] = uMax;
                tri[0].uv[1][1] = v;
                tri[1].vi0 = k + 1;
                tri[1].uv[0][0] = uMax;
                tri[1].uv[0][1] = v;
                k += 2;
            } while (i != child->unk3A);
        }
        child->strips[child->numStrips].unkC = numVerts;
        child->strips[child->numStrips].numTris = numTris;
        child->numStrips++;
        child->texFrame += child->texSpeed * updateRate;
        while (child->texFrame >= child->tex->numFrames) {
            child->texFrame -= child->tex->numFrames;
        }
    }
}

s16 func_80049C84(f32 x, f32 z);

/* JFG: update a ripple: fade it in or out, animate its texture, flip its vertex frame and lay the new one as a
   square of half-size unk7C around the object at the level height, then update its child along the heading. */
void ripple_step_frame(RippleObj *obj, s32 updateRate) {
    UNUSED s32 pad[2];
    RippleInit *r;
    RippleVtx *v;
    s32 y;
    s16 angle;

    r = obj->data;
    if (r == NULL) {
        return;
    }
    if (r->fadingIn) {
        r->alpha += 32;
        if (r->alpha >= 256) {
            r->alpha = 255;
        }
    } else {
        r->alpha -= 32;
        if (r->alpha < 0) {
            r->alpha = 0;
        }
    }
    if (r->texFrameRate != 0 && r->tex != NULL) {
        r->texFrame += r->texFrameRate * updateRate;
        while (r->texFrame >= r->tex->numFrames) {
            r->texFrame -= r->tex->numFrames;
        }
    }
    if (r->alpha != 0) {
        r->frame = 1 - r->frame;
        y = r->unk80;
        v = r->vtx[r->frame];
        v->x = obj->x + r->halfSize;
        v->y = y;
        v->z = obj->z - r->halfSize;
        v++;
        v->x = obj->x - r->halfSize;
        v->y = y;
        v->z = obj->z - r->halfSize;
        v++;
        v->x = obj->x + r->halfSize;
        v->y = y;
        v->z = obj->z + r->halfSize;
        v++;
        v->x = obj->x - r->halfSize;
        v->y = y;
        v->z = obj->z + r->halfSize;
    }
    angle = func_80049C84(obj->vx, obj->vz);
    if (r->child != NULL) {
        func_8006A924(r->child, obj->x, r->unk80, obj->z, angle, updateRate);
    }
}


void func_80055C00(Gfx **dList, RippleTexture *tex, s32 flags, s32 frame);

/* JFG: the game's own vertex load, given the index of the last vertex (as 53C0.c) */
#define gSPVertexLast(pkt, v, last, v0) \
    gDma1p(pkt, G_VTX, v, ((last) << 3) + ((last) << 1) + 8, ((last) << 3) | ((u32) (v) & 6) | (v0))

/* JFG: draw a ripple's child effect: its texture, then each strip in batches of up to 16 triangles (twice when
   the strip has a second vertex set), faded by the texture frame when the texture asks for it. */
void ripple_child_draw(RippleChild *child, Gfx **dList) {
    s32 i;
    s32 alpha;
    s32 n;
    s32 count;
    u8 *vtx;
    u8 *vtx2;
    u8 *tris;

    if (child->numStrips > 0) {
        func_80055C00(dList, child->tex, 0x1F, child->texFrame << 8);
        if (child->tex->flags & 0x40) {
            alpha = child->texFrame & 0xFF;
        } else {
            alpha = 0xFF;
        }
        gDPSetEnvColor((*dList)++, alpha, alpha, alpha, alpha);
        gDPSetPrimColor((*dList)++, 0, 0, 255, 255, 255, 255);
        for (i = 0; i < child->numStrips; i++) {
            n = child->strips[i].numTris;
            vtx = child->strips[i].vtx;
            vtx2 = child->strips[i].vtx2;
            tris = child->strips[i].tris;
            while (n != 0) {
                if (n > 16) {
                    n -= 16;
                    count = 16;
                } else {
                    count = n;
                    n = 0;
                }
                gSPVertexLast((*dList)++, vtx + 0x80000000, count + 2, 0);
                gSPPolygon((*dList)++, tris + 0x80000000, count, 1);
                vtx += count * 10;
                if (vtx2 != NULL) {
                    gSPVertexLast((*dList)++, vtx2 + 0x80000000, count + 2, 0);
                    gSPPolygon((*dList)++, tris + 0x80000000, count, 1);
                    vtx2 += count * 10;
                }
                tris += count * 16;
            }
        }
        if (alpha != 0xFF) {
            gDPPipeSync((*dList)++);
            gDPSetEnvColor((*dList)++, 255, 255, 255, 255);
        }
    }
}

typedef struct RippleQuad {
    /* 0x00 */ u8 tris[0x20];     // two Triangles
    /* 0x20 */ u8 vtx[2][0x28];   // two frames of vertices
    /* 0x70 */ RippleTexture *tex;
    /* 0x74 */ u8 frame;
    /* 0x75 */ u8 pad75;
    /* 0x76 */ s16 alpha;
    /* 0x78 */ s16 texFrame;
    /* 0x7A */ u8 pad7A[0x84 - 0x7A];
    /* 0x84 */ void *child;
} RippleQuad;

extern s32 D_800A6950;
extern Gfx D_800A6958[];
void ripple_child_draw(RippleChild *child, Gfx **dList);

/* DKR f3ddkr.h: runs a display list of numberOfCommands commands */
#define gDkrDmaDisplayList(pkt, address, numberOfCommands)                                           \
    {                                                                                                \
        Gfx *_g = (Gfx *) (pkt);                                                                     \
        _g->words.w0 = (_SHIFTL(7, 24, 8) | _SHIFTL((numberOfCommands), 16, 8) |                      \
                        _SHIFTL((numberOfCommands * 8), 0, 16));                                     \
        _g->words.w1 = (unsigned int) (address);                                                     \
    }

/* JFG: draw a textured quad (faded by its alpha and D_800A6950), then its child, then reset the colours. */
void ripple_quad_draw(RippleQuad *obj, Gfx **dList) {
    s32 alpha;

    if (obj != NULL && obj->tex != NULL) {
        if (obj->alpha != 0) {
            func_80055C00(dList, obj->tex, 0xF, obj->texFrame << 8);
            gDkrDmaDisplayList((*dList)++, (u8 *) D_800A6958 + 0x80000000, 2);
            if (obj->tex->flags & 0x40) {
                alpha = obj->texFrame & 0xFF;
            } else {
                alpha = 255;
            }
            gDPSetPrimColor((*dList)++, 0, 0, 255, 255, 255, ((255 - (D_800A6950 >> 1)) * obj->alpha) >> 8);
            gDPSetEnvColor((*dList)++, alpha, alpha, alpha, alpha);
            gSPVertexJFG((*dList)++, (u8 *) obj->vtx[obj->frame] + 0x80000000, 5, 0);
            gSPPolygon((*dList)++, (u32) obj + 0x80000000, 2, 1);
            rendermode_reset(dList);
        }
        if (obj->child != NULL) {
            ripple_child_draw(obj->child, dList);
        }
        gDPPipeSync((*dList)++);
        gDPSetPrimColor((*dList)++, 0, 0, 255, 255, 255, 255);
        gDPSetEnvColor((*dList)++, 255, 255, 255, 255);
    }
}

void *mempool_alloc_safe(s32 size, u32 colourTag);
void effect_slots_init(void);

/* JFG: allocate the shape transitions' buffers once (DKR allocates them per transition in transition_init_shape):
   two triangle and two vertex buffers of 16 each and the three 16-point float arrays; then set up the effect slots.
   (The sizes in variables: with constants IDO forwards the stored pointers instead of reloading them.) */
void transition_buffers_init(void) {
    s32 sizeTris;
    s32 sizeVerts;
    s32 sizeF;

    sizeTris = 16 * sizeof(Triangle);
    sizeVerts = 16 * sizeof(Vertex);
    sizeF = 16 * 3 * sizeof(f32);
    sTransitionTris[0] = mempool_alloc_safe(0x580, 0xFFFF00FF);
    sTransitionTris[1] = (Triangle *) ((u8 *) sTransitionTris[0] + sizeTris);
    sTransitionVtx[0] = (Vertex *) ((u8 *) sTransitionTris[1] + sizeTris);
    sTransitionVtx[1] = (Vertex *) ((u8 *) sTransitionVtx[0] + sizeVerts);
    gTransitionNextVtx = (f32 *) ((u8 *) sTransitionVtx[1] + sizeVerts);
    gTransitionVtxStep = (f32 *) ((u8 *) gTransitionNextVtx + sizeF);
    gTransitionVertexTarget = (f32 *) ((u8 *) gTransitionVtxStep + sizeF);
    effect_slots_init();
}

extern s32 gTransitionsDisabled;

/* Sets the flag that blocks new screen transitions (DKR's name) (0x8006B95C). */
void enable_new_screen_transitions(void) {
    gTransitionsDisabled = 0x1;
}

extern s32 gTransitionsDisabled;

/* Clears the flag that blocks new screen transitions (DKR's name) (0x8006B96C). */
void disable_new_screen_transitions(void) {
    gTransitionsDisabled = 0;
}

extern s32 D_800A6784;
extern s8 gTransitionFadeIn;

/* Returns whether a transition is still fading (0x8006B978). */
s32 check_fadeout_transition(void) {
    if (D_800A6784 != 0 && (sTransitionFadeTimer != 0 || (gTransitionEndTimer != 0 && gTransitionFadeIn != 0))) {
        return 1;
    }
    return 0;
}

extern s32 D_800A6788;  // DKR: sLevelTransitionDelayTimer
extern s32 D_80102D38;  // DKR: gCurFadeTransition
void transition_end(void);
extern s16 D_800A6810[]; // barn door (horizontal) coords
extern s16 D_800A6848[]; // barn door (vertical) coords
extern s16 D_800A68BC[]; // barn door (diagonal) coords
extern u8 D_800A6880[];
extern u8 D_800A688C[];
extern u8 D_800A6898[];
extern u8 D_800A68B0[];
extern u8 D_800A68EC[];
extern u8 D_800A68F8[];
extern u8 D_800A6904[];
extern u8 D_800A6918[];
void transition_fullscreen_start(FadeTransition *transition);
void transition_init_shape(FadeTransition *transition, s32 numVerts, s32 numTris, s16 *coords, u8 *nextPos, u8 *targetPos,
                   u8 *alpha1, u8 *alpha2, u8 *tris); // DKR: transition_init_shape
void transition_init_blank(FadeTransition *transition);

/**
 * DKR: transition_begin. Resets the state, then sets up the transition from its description.
 * JFG: also sets D_800A6784; the shape transitions share one init function.
 */
s32 transition_begin(FadeTransition *transition) {
    if (gTransitionsDisabled) {
        return 0;
    }
    transition_end();
    D_800A6784 = 1;
    if (transition == NULL) {
        return 0;
    }
    sTransitionFadeTimer = transition->duration;
    sTransitionFadeDuration = transition->duration;
    gTransitionEndTimer = transition->endTimer;
    gTransitionFadeIn = !(transition->type & FADE_FLAG_OUT);
    D_80102D38 = transition->type & 0x3F;
    gTransitionInvert = transition->type & 0x40;
    D_800A6788 = 0;
    if (!gTransitionFadeIn && D_800A6788 == 0) {
        D_800A6788 = 2;
    }
    if (sTransitionFadeTimer > 0) {
        gLastFadeRed = gCurFadeRed;
        gLastFadeGreen = gCurFadeGreen;
        gLastFadeBlue = gCurFadeBlue;
        gCurFadeRed = transition->red;
        gCurFadeGreen = transition->green;
        gCurFadeBlue = transition->blue;
        switch (D_80102D38) {
            case 0:
                transition_fullscreen_start(transition);
                break;
            case 1:
                transition_init_shape(transition, 12, 8, D_800A6810, D_800A6880, D_800A688C, D_800A68B0, D_800A68B0,
                              D_800A6898);
                break;
            case 2:
                transition_init_shape(transition, 12, 8, D_800A6848, D_800A6880, D_800A688C, D_800A68B0, D_800A68B0,
                              D_800A6898);
                break;
            case 3:
            case 4:
            case 5:
                transition_init_shape(transition, 10, 6, D_800A68BC, D_800A68EC, D_800A68F8, D_800A6918, D_800A6918,
                              D_800A6904);
                break;
            case 6:
                transition_init_blank(transition);
                break;
        }
    }
    return sTransitionStatus;
}

void func_8006BF50(s32 updateRate);
void func_8006C77C(s32 updateRate);
void func_8006CE78(s32 updateRate);

/* DKR: transition_update. Returns the transition status. */
s32 transition_update(s32 updateRate) {
    if (D_800A6788) {
        D_800A6788--;
        updateRate = 0;
    } else if (updateRate >= 6) {
        updateRate = 5;
    }

    if (sTransitionStatus != 0) {
        if (sTransitionFadeTimer == 0) {
            sTransitionStatus = -1;
        }
        if (sTransitionFadeTimer == 0 && gTransitionEndTimer == 0) {
            transition_end();
        } else {
            if (sTransitionFadeTimer > 0) {
                sTransitionTaskNum = 1 - sTransitionTaskNum;
            }
            switch (D_80102D38) {
                case 0:
                    func_8006BF50(updateRate);
                    break;
                case 1:
                case 2:
                case 3:
                case 4:
                case 5:
                    func_8006C77C(updateRate);
                    break;
                case 6:
                    func_8006CE78(updateRate);
                    break;
            }
        }
    }
    return sTransitionStatus;
}

void set_ortho_matrix_height(f32 height);
void mtx_ortho(Gfx **dList, Mtx **mtx);
void transition_render_fullscreen(Gfx **dList, Mtx **matrix, Vertex **vtx);
void transition_render_barndoor_hor(Gfx **dList, Mtx **matrix, Vertex **vtx);
void transition_render_barndoor_vert(Gfx **dList, Mtx **matrix, Vertex **vtx);
void transition_render_barndoor_diag(Gfx **dList, Mtx **matrix, Vertex **vtx);
void transition_render_blank(Gfx **dList, Mtx **matrix, Vertex **vtx);
void viewport_apply(Gfx **dList, Mtx **mtx);

/* DKR: transition_render. */
void transition_render(Gfx **dList, Mtx **mtx, Vertex **vtx) {
    if (sTransitionStatus) {
        if (osTvType == OS_TV_PAL) {
            set_ortho_matrix_height(1.4f);
        } else {
            set_ortho_matrix_height(1.2f);
        }
        mtx_ortho(dList, mtx);
        set_ortho_matrix_height(1.0f);
        switch (D_80102D38) {
            case 0:
                transition_render_fullscreen(dList, mtx, vtx);
                break;
            case 1:
                transition_render_barndoor_hor(dList, mtx, vtx);
                break;
            case 2:
                transition_render_barndoor_vert(dList, mtx, vtx);
                break;
            case 3:
            case 4:
            case 5:
                transition_render_barndoor_diag(dList, mtx, vtx);
                break;
            case 6:
                transition_render_blank(dList, mtx, vtx);
                break;
        }
        viewport_apply(dList, mtx);
    }
}

/* JFG: clear the transition state (0x8006BE88). */
void transition_end(void) {
    sTransitionStatus = 0;
    sTransitionTaskNum = 0;
}

/**
 * Sets the transition timer and opacity to positive or negative depending on whether to fade in or out.
 */
void transition_fullscreen_start(FadeTransition *transition) {
    if (transition->type & FADE_FLAG_OUT) {
        sTransitionOpacity = 255.0f;
        gTransitionOpacityVel = -255.0f / (f32) sTransitionFadeTimer;
    } else {
        sTransitionOpacity = 0.0f;
        gTransitionOpacityVel = 255.0f / (f32) sTransitionFadeTimer;
    }
    sTransitionStatus = TRANSITION_ACTIVE;
}

/**
 * Slowly dade in or out by increasing or decreasing opacity.
 */
void transition_update_fullscreen(s32 updateRate) {
    s32 var_v0;
    do {
        var_v0 = TRUE;
        if ((sTransitionFadeTimer) > 0) {
            if (updateRate < sTransitionFadeTimer) {
                sTransitionFadeTimer -= updateRate;
                sTransitionOpacity += gTransitionOpacityVel * updateRate;
            } else {
                updateRate -= sTransitionFadeTimer;
                var_v0 = FALSE;
                if (gTransitionOpacityVel < 0.0f) {
                    sTransitionOpacity = 0.0f;
                } else {
                    sTransitionOpacity = 255.0f;
                }
                sTransitionFadeTimer = 0 * updateRate; // Fakematch
            }
            if (sTransitionOpacity < 0.0f) {
                sTransitionOpacity = 0.0f;
            } else if (sTransitionOpacity > 255.0f) {
                sTransitionOpacity = 255.0f;
            }
            gCurFadeAlpha = sTransitionOpacity;
        } else if (gTransitionEndTimer != 0xFFFF) {
            if (updateRate < gTransitionEndTimer) {
                gTransitionEndTimer -= updateRate;
            } else {
                updateRate -= gTransitionEndTimer;
                gTransitionEndTimer = 0;
                if (gTransitionInvert != 0) {
                    gTransitionInvert = 0;
                    sTransitionFadeTimer = sTransitionFadeDuration;
                    gTransitionOpacityVel = -gTransitionOpacityVel;
                    var_v0 = FALSE;
                }
            }
        }
    } while (var_v0 == FALSE && updateRate > 0);
}

extern Gfx dTransitionFadeSettings[];
void fb_size(u32 *width, u32 *height);

/* Draws a fullscreen fill rectangle that fades in or out (0x8006C124). */
/**
 * Draws a simple fillrect covering the whole screen that fades in or out.
 * DKR: transition_render_fullscreen.
 */
void transition_render_fullscreen(Gfx **dList, UNUSED Mtx **matrix, UNUSED Vertex **vtx) {
    u32 width;
    u32 height;

    fb_size(&width, &height);
    gSPDisplayList((*dList)++, dTransitionFadeSettings);
    gDPSetPrimColor((*dList)++, 0, 0, gCurFadeRed, gCurFadeGreen, gCurFadeBlue, gCurFadeAlpha);
    gDPSetCombineMode((*dList)++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPFillRectangle((*dList)++, 0, 0, width, height);
    rendermode_reset(dList);
}

void fb_get_scale(f32 *x, f32 *y);

/**
 * Build the transition's geometry from the vertex and triangle shapes given.
 * JFG: the buffers are fixed (no allocation here), the coordinates are scaled to the screen, and the steps are
 * multiplied by the reciprocal of the fade time.
 * DKR: transition_init_shape
 */
void transition_init_shape(FadeTransition *transition, s32 numVerts, s32 numTris, s16 *coords, u8 *nextPos, u8 *targetPos,
                   u8 *nextAlpha, u8 *targetAlpha, u8 *vertIndices) {
    f32 invTime;
    u8 *swap;
    f32 scaleX;
    f32 scaleY;
    s32 i;
    s32 j;

    fb_get_scale(&scaleX, &scaleY);
    if (transition->type & FADE_FLAG_OUT) {
        swap = nextPos;
        nextPos = targetPos;
        targetPos = swap;
        swap = nextAlpha;
        nextAlpha = targetAlpha;
        targetAlpha = swap;
    }
    invTime = 1.0f / sTransitionFadeTimer;
    for (i = 0; i < numVerts; i++) {
        gTransitionNextVtx[(i * 3) + 0] = coords[nextPos[i]] * scaleX;
        gTransitionNextVtx[(i * 3) + 1] = coords[nextPos[i] + 1] * scaleY;
        gTransitionNextVtx[(i * 3) + 2] = nextAlpha[i];
        gTransitionVertexTarget[(i * 3) + 0] = coords[targetPos[i]] * scaleX;
        gTransitionVertexTarget[(i * 3) + 1] = coords[targetPos[i] + 1] * scaleY;
        gTransitionVertexTarget[(i * 3) + 2] = targetAlpha[i];
        gTransitionVtxStep[(i * 3) + 0] =
            (gTransitionVertexTarget[(i * 3) + 0] - gTransitionNextVtx[(i * 3) + 0]) * invTime;
        gTransitionVtxStep[(i * 3) + 1] =
            (gTransitionVertexTarget[(i * 3) + 1] - gTransitionNextVtx[(i * 3) + 1]) * invTime;
        gTransitionVtxStep[(i * 3) + 2] =
            (gTransitionVertexTarget[(i * 3) + 2] - gTransitionNextVtx[(i * 3) + 2]) * invTime;
    }
    for (i = 0; i < 2; i++) {
        for (j = 0; j < numVerts; j++) {
            sTransitionVtx[i][j].z = -16;
            sTransitionVtx[i][j].r = gCurFadeRed;
            sTransitionVtx[i][j].g = gCurFadeGreen;
            sTransitionVtx[i][j].b = gCurFadeBlue;
        }
    }
    for (i = 0; i < 2; i++) {
        for (j = 0; j < numTris; j++) {
            sTransitionTris[i][j].flags = 0x40;
            sTransitionTris[i][j].vi0 = vertIndices[(j * 3) + 0];
            sTransitionTris[i][j].uv[0][0] = 0;
            sTransitionTris[i][j].uv[0][1] = 0;
            sTransitionTris[i][j].vi1 = vertIndices[(j * 3) + 1];
            sTransitionTris[i][j].uv[1][0] = 0;
            sTransitionTris[i][j].uv[1][1] = 0;
            sTransitionTris[i][j].vi2 = vertIndices[(j * 3) + 2];
            sTransitionTris[i][j].uv[2][0] = 0;
            sTransitionTris[i][j].uv[2][1] = 0;
        }
    }
    sTransitionStatus = TRANSITION_ACTIVE;
    gTransitionVertexCount = numVerts;
}

/**
 * Slowly update the vertices of the transition based on what the next frames target is.
 * That target is set based on a velocity.
 */
void transition_update_shape(s32 updateRate) {
    s32 i;
    f32 updateRateF;

    updateRateF = updateRate;
    if (sTransitionFadeTimer > 0) {
        if (updateRate < sTransitionFadeTimer) {
            for (i = 0; i < gTransitionVertexCount; i++) {
                gTransitionNextVtx[i * 3] += updateRateF * gTransitionVtxStep[i * 3];
                gTransitionNextVtx[i * 3 + 1] += updateRateF * gTransitionVtxStep[i * 3 + 1];
                gTransitionNextVtx[i * 3 + 2] += updateRateF * gTransitionVtxStep[i * 3 + 2];
            }
            sTransitionFadeTimer -= updateRate;
        } else {
            for (i = 0; i < gTransitionVertexCount; i++) {
                gTransitionNextVtx[i * 3] = gTransitionVertexTarget[i * 3];
                gTransitionNextVtx[i * 3 + 1] = gTransitionVertexTarget[i * 3 + 1];
                gTransitionNextVtx[i * 3 + 2] = gTransitionVertexTarget[i * 3 + 2];
            }
            sTransitionFadeTimer = 0;
        }
        for (i = 0; i < gTransitionVertexCount; i++) {
            sTransitionVtx[sTransitionTaskNum][i].x = gTransitionNextVtx[i * 3];
            sTransitionVtx[sTransitionTaskNum][i].y = gTransitionNextVtx[i * 3 + 1];
            sTransitionVtx[sTransitionTaskNum][i].a = (s32) gTransitionNextVtx[i * 3 + 2];
        }
    } else if (gTransitionEndTimer != 0xFFFF) {
        if (updateRate < gTransitionEndTimer) {
            gTransitionEndTimer -= updateRate;
        } else {
            gTransitionEndTimer = 0;
        }
    }
}

/* Renders the horizontal barn door transition (0x8006CA30). */
/**
 * Renders a transition effect on screen that will close in from both sides horizonally.
 * DKR: transition_render_barndoor_hor (JFG: 13 vertices).
 */
void transition_render_barndoor_hor(Gfx **dList, UNUSED Mtx **matrix, UNUSED Vertex **vtx) {
    rendermode_reset(dList);
    gSPDisplayList((*dList)++, dTransitionShapeSettings);
    gSPVertexJFG((*dList)++, OS_K0_TO_PHYSICAL(sTransitionVtx[sTransitionTaskNum]), 13, 0);
    gSPPolygon((*dList)++, OS_K0_TO_PHYSICAL(sTransitionTris[sTransitionTaskNum]), 8, TRIN_DISABLE_TEXTURE);
    rendermode_reset(dList);
}

/* Renders the vertical barn door transition (0x8006CB28). */
/**
 * Renders a transition effect on screen that will close in from both sides vertically.
 * DKR: transition_render_barndoor_vert (JFG: 13 vertices).
 */
void transition_render_barndoor_vert(Gfx **dList, UNUSED Mtx **matrix, UNUSED Vertex **vtx) {
    rendermode_reset(dList);
    gSPDisplayList((*dList)++, dTransitionShapeSettings);
    gSPVertexJFG((*dList)++, OS_K0_TO_PHYSICAL(sTransitionVtx[sTransitionTaskNum]), 13, 0);
    gSPPolygon((*dList)++, OS_K0_TO_PHYSICAL(sTransitionTris[sTransitionTaskNum]), 8, TRIN_DISABLE_TEXTURE);
    rendermode_reset(dList);
}

/* Renders the diagonal barn door transition (0x8006CC20). */
/**
 * Renders a transition effect closing in from the corners.
 * DKR: transition_render_barndoor_diag (JFG: 11 vertices).
 */
void transition_render_barndoor_diag(Gfx **dList, UNUSED Mtx **matrix, UNUSED Vertex **vtx) {
    rendermode_reset(dList);
    gSPDisplayList((*dList)++, dTransitionShapeSettings);
    gSPVertexJFG((*dList)++, OS_K0_TO_PHYSICAL(sTransitionVtx[sTransitionTaskNum]), 11, 0);
    gSPPolygon((*dList)++, OS_K0_TO_PHYSICAL(sTransitionTris[sTransitionTaskNum]), 6, TRIN_DISABLE_TEXTURE);
    rendermode_reset(dList);
}

/**
 * Set the transition colour target, then set the velocity for the colour to fade to.
 */
void transition_init_blank(UNUSED FadeTransition *transition) {
    gLastFadeRed <<= 16;
    gLastFadeGreen <<= 16;
    gLastFadeBlue <<= 16;
    gCurFadeAlpha = 255;
    sTransitionOpacity = 255.0f;
    gTransitionOpacityVel = 0.0f;
    gLastFadeRedStep = ((gCurFadeRed << 16) - gLastFadeRed) / sTransitionFadeTimer;
    gLastFadeGreenStep = ((gCurFadeGreen << 16) - gLastFadeGreen) / sTransitionFadeTimer;
    gLastFadeBlueStep = ((gCurFadeBlue << 16) - gLastFadeBlue) / sTransitionFadeTimer;
    sTransitionStatus = TRANSITION_ACTIVE;
}

/**
 * Shifts the colours of the transition over time while the timer ticks down.
 */
void transition_update_blank(s32 updateRate) {
    s32 breakout = FALSE;
    while (!breakout) {
        breakout = TRUE;
        if (sTransitionFadeTimer > 0) {
            gLastFadeRed += gLastFadeRedStep * updateRate;
            gLastFadeGreen += gLastFadeGreenStep * updateRate;
            gLastFadeBlue += gLastFadeBlueStep * updateRate;
            if (updateRate >= sTransitionFadeTimer) {
                gLastFadeRed = gCurFadeRed << 16;
                gLastFadeGreen = gCurFadeGreen << 16;
                gLastFadeBlue = gCurFadeBlue << 16;
                updateRate -= sTransitionFadeTimer;
                sTransitionFadeTimer = 0;
            } else {
                sTransitionFadeTimer -= updateRate;
            }
        } else {
            if (gTransitionEndTimer != 0xFFFF) {
                gTransitionEndTimer -= updateRate;
                if (gTransitionEndTimer <= 0) {
                    gTransitionEndTimer = 0;
                }
            }
        }
    }
}

/* Fills the whole screen with the transition colour (0x8006CFC0). */
/**
 * Fill the whole screen with a solid colour.
 * DKR: transition_render_blank.
 */
void transition_render_blank(Gfx **dList, UNUSED Mtx **matrix, UNUSED Vertex **vtx) {
    u32 width;
    u32 height;

    fb_size(&width, &height);
    gSPDisplayList((*dList)++, dTransitionFadeSettings);
    gDPSetPrimColor((*dList)++, 0, 0, (gLastFadeRed >> 16), (gLastFadeGreen >> 16), (gLastFadeBlue >> 16), 255);
    gDPSetCombineMode((*dList)++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    gDPFillRectangle((*dList)++, 0, 0, width, height);
    rendermode_reset(dList);
}

extern s32 D_80103B80[2];
extern s32 D_80103B88[2];
extern s32 D_80103B90;
extern s32 D_80103B94;

void screen_lines_init(void) {
    D_80103B80[0] = 0;
    D_80103B80[1] = 0;
    D_80103B88[0] = 0;
    D_80103B88[1] = 0;
    D_80103B90 = 0;
    D_80103B94 = -1;
}

/* JFG: clip the line (x1, y1)-(x2, y2) to the rectangle; FALSE if nothing of it is left. */
s32 line_clip_rect(s16 *px1, s16 *py1, s16 *px2, s16 *py2, s32 left, s32 top, s32 right, s32 bottom) {
    s32 xa;
    s32 ya;
    s32 xb;
    s32 yb;
    s32 swapped;
    s32 dx;
    s32 dy;
    s32 tmp;
    s32 tmp2;

    if (*px2 >= *px1) {
        xa = *px1;
        ya = *py1;
        xb = *px2;
        yb = *py2;
        swapped = FALSE;
    } else {
        xa = *px2;
        ya = *py2;
        xb = *px1;
        yb = *py1;
        swapped = TRUE;
    }
    if (xb < left || right < xa) {
        return FALSE;
    }
    dx = xb - xa;
    if (xa != xb) {
        dy = yb - ya;
        if (right < xb) {
            yb = (right - xa) * dy / dx + ya;
            xb = right;
        }
        if (xa < left) {
            ya = (left - xa) * dy / dx + ya;
            xa = left;
        }
    }
    if (yb < ya) {
        tmp = xa;
        tmp2 = ya;
        xa = xb;
        ya = yb;
        xb = tmp;
        yb = tmp2;
        swapped ^= 1;
    }
    if (yb < top || bottom < ya) {
        return FALSE;
    }
    dx = xb - xa;
    if (ya != yb) {
        dy = yb - ya;
        if (bottom < yb) {
            xb = (bottom - ya) * dx / dy + xa;
            yb = bottom;
        }
        if (ya < top) {
            xa = (top - ya) * dx / dy + xa;
            ya = top;
        }
    }
    if (swapped) {
        *px1 = xb;
        *py1 = yb;
        *px2 = xa;
        *py2 = ya;
    } else {
        *px1 = xa;
        *py1 = ya;
        *px2 = xb;
        *py2 = yb;
    }
    return TRUE;
}

typedef struct ScreenLine {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 y;
    /* 0x04 */ s32 u : 12;
    /* 0x04 */ s32 v : 12;
    /* 0x07 */ s32 flags : 8;
} ScreenLine;
extern ScreenLine D_80102DC0[2][0x94];

void menu_layout_box_get(s32 box, s32 *left, s32 *top, s32 *right, s32 *bottom);
s32 line_clip_rect(s16 *x1, s16 *y1, s16 *x2, s16 *y2, s32 left, s32 top, s32 right, s32 bottom);

/* JFG: queue a line clipped to the current window (or the screen); sorted unless the type is 2, 12 or 13. */
void screen_line_add(s16 x1, s16 y1, s16 x2, s16 y2, u8 colour) {
    s32 left;
    s32 top;
    s32 right;
    s32 bottom;
    ScreenLine *entry;
    u32 width;
    u32 height;
    s32 tmp;

    if (D_80103B80[D_80103B90] < 0x94) {
        if (D_80103B94 != -1) {
            menu_layout_box_get(D_80103B94, &left, &top, &right, &bottom);
            left++;
            top++;
            right -= 2;
            bottom -= 2;
        } else {
            fb_size(&width, &height);
            left = 1;
            top = 1;
            right = width - 2;
            bottom = height - 2;
        }
        if (line_clip_rect(&x1, &y1, &x2, &y2, left, top, right, bottom)) {
            if (x1 != x2 || y1 != y2) {
                if ((colour & 0xF) != 12 && (colour & 0xF) != 13 && (colour & 0xF) != 2) {
                    if (x2 < x1) {
                        tmp = x1;
                        x1 = x2;
                        x2 = tmp;
                    }
                    if (y2 < y1) {
                        tmp = y1;
                        y1 = y2;
                        y2 = tmp;
                    }
                }
                entry = &D_80102DC0[D_80103B90][D_80103B80[D_80103B90]++];
                entry->x = x1;
                entry->u = y1;
                entry->y = x2;
                entry->v = y2;
                entry->flags = colour;
            }
        }
    }
}

/* JFG: draw a line with D_80103B94 temporarily set to `window`. */
void screen_line_add_in_window(s16 x1, s16 y1, s16 x2, s16 y2, u8 colour, s32 window) {
    s32 prevWindow = D_80103B94;

    D_80103B94 = window;
    screen_line_add(x1, y1, x2, y2, colour);
    D_80103B94 = prevWindow;
}

extern s32 D_80103B94;

void screen_lines_set_window(s32 arg0) {
    D_80103B94 = arg0;
}

typedef struct DebugText {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 y;
    /* 0x04 */ char text[32];
} DebugText;
extern DebugText D_80103700[2][16];
extern u8 D_800A4FC4;

/* JFG: queue a 32-character text line at (x, y) if it is on screen (up to 16 per frame). */
void debug_text_add(s16 x, s16 y, char *text) {
    DebugText *entry;
    char *dst;
    s32 i;
    u32 width;
    u32 height;

    if (!D_800A4FC4) {
        fb_size(&width, &height);
        if (x > 0 && x <= (s32) (width - 6) && y > 0 && y <= (s32) (height - 6)) {
            if (D_80103B88[D_80103B90] < 16) {
                entry = &D_80103700[D_80103B90][D_80103B88[D_80103B90]++];
                entry->x = x;
                entry->y = y;
                dst = entry->text;
                i = 32;
                while (i--) {
                    *dst++ = *text++;
                }
            }
        }
    }
}

/* JFG: write a number as decimal text; with `decimal` set, the last digit goes after a '.' (0x8006D70C). */
void s32_to_decimal_string(char *buf, s32 value, s32 decimal) {
    s32 divisor = 1000000;
    s32 started = FALSE;
    s32 digit;

    if (value < 0) {
        value = -value;
        *buf++ = '-';
    }
    do {
        digit = value / divisor;
        value %= divisor;
        if (digit != 0 || started || divisor == 100) {
            *buf++ = digit + '0';
            started = TRUE;
        }
        divisor /= 10;
        if (divisor == 10) {
            if (decimal) {
                *buf++ = '.';
            } else {
                divisor = 0;
            }
        }
    } while (divisor != 0);
    *buf = '\0';
}

s32 func_80041E58(f32 x, f32 y, f32 z, f32 *outX, f32 *outY, u8 toView);

/* JFG: queue the screen line between two projected world points (clipped to the screen, dropped when either
   point is behind the camera or the line has no length). */
void screen_line_add_3d(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2, u8 colour) {
    ScreenLine *entry;
    f32 screenX;
    f32 screenY;
    s16 sx1;
    s16 sy1;
    s16 sx2;
    s16 sy2;
    u32 width;
    u32 height;

    if (D_80103B80[D_80103B90] < 0x94) {
        if (func_80041E58(x1, y1, z1, &screenX, &screenY, 1)) {
            sx1 = screenX;
            sy1 = screenY;
            if (func_80041E58(x2, y2, z2, &screenX, &screenY, 1)) {
                sx2 = screenX;
                sy2 = screenY;
                fb_size(&width, &height);
                if (line_clip_rect(&sx1, &sy1, &sx2, &sy2, 1, 1, width - 2, height - 2)) {
                    if (sx1 != sx2 || sy1 != sy2) {
                        entry = &D_80102DC0[D_80103B90][D_80103B80[D_80103B90]++];
                        entry->x = sx1;
                        entry->u = sy1;
                        entry->y = sx2;
                        entry->v = sy2;
                        entry->flags = colour;
                    }
                }
            }
        }
    }
}

/* JFG: add (signed) amounts to the channels of an RGBA5551 colour, clamped to 0..31 (0x8006DA1C). */
void rgba5551_add_clamped(u16 *colour, s8 addRed, s8 addGreen, s8 addBlue) {
    s16 red = ((*colour >> 11) & 0x1F) + addRed;
    s16 green = ((*colour >> 6) & 0x1F) + addGreen;
    s16 blue = ((*colour >> 1) & 0x1F) + addBlue;

    if (red >= 32) {
        red = 31;
    }
    if (green >= 32) {
        green = 31;
    }
    if (blue >= 32) {
        blue = 31;
    }
    if (red < 0) {
        red = 0;
    }
    if (green < 0) {
        green = 0;
    }
    if (blue < 0) {
        blue = 0;
    }
    *colour = (red << 11) | (green << 6) | (blue << 1) | 1;
}

/* JFG: brighten the red and green channels of an RGBA5551 colour (saturating) (0x8006DAE8). */
void rgba5551_brighten_rg(u16 *colour, u8 addRed, u8 addGreen) {
    s16 red = ((*colour >> 11) & 0x1F) + addRed;
    s16 green = ((*colour >> 6) & 0x1F) + addGreen;
    s16 blue = (*colour >> 1) & 0x1F;

    if (red >= 32) {
        red = 31;
    }
    if (green >= 32) {
        green = 31;
    }
    *colour = (red << 11) | (green << 6) | (blue << 1) | 1;
}

/* JFG: brighten the green of a 2-pixel-wide line in the framebuffer (horizontal, or vertical when vertical is set). */
void func_8006DB6C(u16 *fb, s32 x1, s32 y1, s32 x2, s32 y2, s32 vertical) {
    u16 *center;
    u16 *after;
    u16 *before;
    u16 *after2;
    u32 width, height;
    s32 count;
    s32 step;
    s32 pixel;
    s32 green;

    fb_size(&width, &height);
    if ((!vertical && x2 < x1) || (vertical && y2 < y1)) {
        count = x1;
        x1 = x2;
        x2 = count;
        count = y1;
        y1 = y2;
        y2 = count;
    }
    count = y2 - y1 + 1;
    step = width;
    center = &fb[y1 * width + x1];
    if (!vertical) {
        after = center + width;
        before = center + -width;
        after2 = after + width;
        count = x2 - x1 + 1;
        step = 1;
        if (y1 < y2) {
            step = width + 1;
        }
        if (y2 < y1) {
            step -= width;
        }
    } else {
        after = center + 1;
        before = center - 1;
        after2 = center + 2;
        if (x1 < x2) {
            step = width + 1;
        }
        if (x2 < x1) {
            step -= 1;
        }
    }
    while (count--) {
        *before = *before;
        before += step;
        *after2 = *after2;
        after2 += step;
        pixel = *center;
        green = pixel & 0x7C0;
        pixel ^= green;
        green += 0x200;
        if (green & 0xF800) {
            green = 0x7C0;
        }
        *center = pixel | green;
        center += step;
        pixel = *after;
        green = pixel & 0x7C0;
        pixel ^= green;
        green += 0x200;
        if (green & 0xF800) {
            green = 0x7C0;
        }
        *after = pixel | green;
        after += step;
    }
}

extern s32 D_800A6B64[17]; // JFG: the digit font, one row of nine 3-bit pixels per word

/* JFG: brighten a 9x17 glyph into an RGBA5551 framebuffer at (x, y): each font pixel holds the bit of `glyph`
   that lights it (more when the bit is set), added to the green (or, with `red`, the red) channel, clamped. */
void func_8006DD20(u16 *framebuffer, u8 glyph, s32 x, s32 y, s32 red) {
    u16 *fb;
    s32 i;
    s32 j;
    s32 bits;
    s32 v;
    s32 amount;
    s32 mask;
    s32 shift;
    s32 px;
    s32 c;
    u32 width;
    u32 height;

    fb_size(&width, &height);
    fb = framebuffer + (y * width + x);
    if (red) {
        mask = 0xF800;
        shift = 11;
    } else {
        mask = 0x7C0;
        shift = 6;
    }
    for (i = 0; i < 17; i++) {
        bits = D_800A6B64[i];
        for (j = 0; j < 9; j++) {
            v = bits & 7;
            bits >>= 3;
            if (v) {
                amount = 4;
                if (glyph & (1 << v)) {
                    amount = 16;
                }
                px = *fb;
                c = px & mask;
                px ^= c;
                c += amount << shift;
                if (c & ~mask) {
                    c = mask;
                }
                *fb = px | c;
            }
            fb++;
        }
        fb += width - 9;
    }
}

int sprintf(char *s, const char *fmt, ...);
void func_8006DD20(u16 *framebuffer, u8 glyph, s32 x, s32 y, s32 arg4);
extern u8 D_800A6BA8[12]; // JFG: the digit glyphs, then '-' and blank
extern u16 *D_800FECB0;   // JFG: the previous frame's image

/* JFG: draw number into the previous frame, right-aligned in width digits (nothing if it is wider). */
void frame_number_draw(s32 x, s32 y, s32 number, s32 width, s32 arg4) {
    s32 len = 0;
    u8 glyph;
    s32 i = 0;
    char c;
    char buffer[28];

    sprintf(buffer, "%d", number);
    while (buffer[len] != '\0') {
        len++;
    }
    if (len <= width) {
        do {
            glyph = D_800A6BA8[11];
            if (len < width) {
                len++;
            } else {
                c = buffer[i++];
                if (c == '-') {
                    glyph = D_800A6BA8[10];
                } else if (c >= '0' && c <= '9') {
                    glyph = D_800A6BA8[c - '0'];
                }
                if (c && c && c) {} // fake (found by the permuter): keeps the '-' arm's branch delay slot empty
            }
            func_8006DD20(D_800FECB0, glyph, x, y, arg4);
            x += 10;
        } while (buffer[i] != '\0');
    }
}

/* JFG: queue an entry in the current buffer (up to 0x94). */
void screen_line_add_raw(s32 x, s32 u, s32 y, s32 v, s32 flag) {
    ScreenLine *entry;

    if (D_80103B80[D_80103B90] < 0x94) {
        entry = &D_80102DC0[D_80103B90][D_80103B80[D_80103B90]++];
        entry->x = x;
        entry->y = y;
        entry->u = u;
        entry->v = v;
        entry->flags = 0xE;
        if (flag) {
            entry->flags |= 0x10;
        }
    }
}

#ifdef NON_MATCHING
extern s8 D_800A6968[]; // JFG: marker shapes for line types 4-7: (dx, dy) pixel pairs
extern s8 D_800A698C[];
extern s8 D_800A69AC[];
extern s8 D_800A69CC[];
extern u8 D_800A69EC[];  // JFG: the debug font's pixels: per pixel, how far the colour is shifted down (0: none)
extern u8 D_800A6B2C[];  // JFG: the debug font's glyph widths
extern u16 D_800A6B40[]; // JFG: the debug font's glyphs, as offsets into D_800A69EC

/**
 * JFG: draw the frame's queued screen lines and debug texts into the previous frame's image (D_800FECB0) by
 * brightening its pixels, then empty both queues; the queues are double-buffered (D_80103B90 flips first).
 * By line type: 0 a horizontal or vertical line, 1 a horizontal line 3 pixels high, 2 a 45-degree line (stopping
 * at the image's start), 3 and 8-11/15 a stepped (fixed-point) line, drawn as a 3x3 block per step (3) or as a
 * shaded block (8-11, 15), 4-7 a marker shape from a table (mirrored by flag 0x40), 12/13 a thick line
 * (func_8006DB6C), 14 a number (frame_number_draw). Flag 0x10 draws in red, 0x20 doubles the green, 0x80 dims it.
 * The texts use the last line's colour doubled, in a 6-row font of digits and a few letters.
 * NON_MATCHING: written from the ROM (IDO -O2) and verified against it by simulation: 793 of 794 words, the ROM's
 * frame (0xE0) and every stack slot; about 226 aligned rows differ. The ROM's frame has 12 words for the
 * register-only locals, so some carry two values (a, i, prev and base below; which ones the original shared is a
 * guess that keeps the code the same). Left: the ROM reloads entry from its stack word in type 2 (ours keeps it
 * in t1 one block longer, which shifts the later temporaries by one); the ROM stores the text's first character
 * and reloads it at the loop top; statement order at the two loop ends. The marker offset is cast to s32 for the
 * port, where the ROM multiplies unsigned (the same 32-bit address).
 */
void func_8006E188(void) {
    s32 rows;
    s32 acc;
    s32 prev; // the stepped line's last whole minor coordinate; first, whether the entry is type 13
    s32 slope;
    s32 n;
    s32 dy;
    s32 minor;
    u32 stride;
    u32 width;
    u32 height;
    s32 count;
    s32 dx;
    s32 a; // the entry's flags, then |dx| (stepped line) or a marker point's x offset
    s32 b; // |dy| (stepped line) or a marker point's y offset
    s32 step;
    ScreenLine *entry;
    DebugText *text;
    u16 *pixel;
    s8 *pat;
    u8 *p;
    u8 ch;
    u8 gw;
    s8 red;
    s8 green;
    s32 i; // the line's type; in the texts, the columns left in a glyph row
    s32 x;
    s32 u;
    u8 *glyph;
    u16 *base; // the row above or below (type 3), or a glyph's first pixel
    u8 shift;

    fb_size(&width, &height);
    stride = width;
    D_80103B90 ^= 1;
    entry = D_80102DC0[D_80103B90];
    count = D_80103B80[D_80103B90];
    red = 0;
    green = 8;
    for (; count != 0; count--, entry++) {
        a = entry->flags;
        i = a & 0xF;
        if (i == 14) {
            frame_number_draw(entry->x, entry->u, entry->y, entry->v, a & 0x10);
        } else {
            prev = i == 13;
            if (prev || i == 12) {
                func_8006DB6C(D_800FECB0, entry->x, entry->u, entry->y, entry->v, prev);
            } else {
                u = entry->u;
                x = entry->x;
                pat = NULL;
                pixel = D_800FECB0 + u * stride + x;
                if (a & 0x10) {
                    red = 0x18;
                    green = 0;
                } else {
                    red = 0;
                    green = 8;
                }
                if (a & 0x20) {
                    green <<= 1;
                } else if (a & 0x80) {
                    green = 6;
                }
                switch (i) {
                    case 3:
                    case 8:
                    case 9:
                    case 10:
                    case 11:
                    case 15:
                        dx = x - entry->y;
                        dy = u - entry->v;
                        prev = -1;
                        if (dx < 0) {
                            a = -dx;
                        } else {
                            a = dx;
                        }
                        if (dy < 0) {
                            b = -dy;
                        } else {
                            b = dy;
                        }
                        if (b < a) {
                            n = a;
                            acc = u << 16;
                            slope = (dy << 16) / a;
                            if (dx < 0) {
                                step = 1;
                            } else {
                                step = -1;
                            }
                            if (dy < 0) {
                                minor = stride;
                            } else {
                                minor = -stride;
                            }
                        } else {
                            n = b;
                            acc = x << 16;
                            slope = (dx << 16) / b;
                            if (dy < 0) {
                                step = stride;
                            } else {
                                step = -stride;
                            }
                            if (dx < 0) {
                                minor = 1;
                            } else {
                                minor = -1;
                            }
                        }
                        while (n--) {
                            switch (entry->flags & 0xF) {
                                case 3:
                                    base = pixel - stride;
                                    rgba5551_brighten_rg(base - 1, red, green);
                                    rgba5551_brighten_rg(base, red * 2, green * 2);
                                    rgba5551_brighten_rg(base + 1, red, green);
                                    rgba5551_brighten_rg(pixel - 1, red * 2, green * 2);
                                    rgba5551_brighten_rg(pixel, red * 4, green * 4);
                                    rgba5551_brighten_rg(pixel + 1, red * 2, green * 2);
                                    base = pixel + stride;
                                    rgba5551_brighten_rg(base - 1, red, green);
                                    rgba5551_brighten_rg(base, red * 2, green * 2);
                                    rgba5551_brighten_rg(base + 1, red, green);
                                    break;
                                case 8:
                                    rgba5551_brighten_rg(pixel - stride, 0, 16);
                                    rgba5551_brighten_rg(pixel - 1, 0, 16);
                                    rgba5551_brighten_rg(pixel, 0, 16);
                                    rgba5551_brighten_rg(pixel + 1, 0, 16);
                                    rgba5551_add_clamped(pixel + stride, 16, 16, 16);
                                    break;
                                case 9:
                                    rgba5551_brighten_rg(pixel - stride, 0, 16);
                                    rgba5551_brighten_rg(pixel - 1, 0, 16);
                                    rgba5551_brighten_rg(pixel, 0, 16);
                                    rgba5551_brighten_rg(pixel + 1, 0, 16);
                                    rgba5551_add_clamped(pixel + stride, -16, -16, -16);
                                    break;
                                case 10:
                                    rgba5551_brighten_rg(pixel - stride, 16, 0);
                                    rgba5551_brighten_rg(pixel - 1, 16, 0);
                                    rgba5551_brighten_rg(pixel, 16, 0);
                                    rgba5551_brighten_rg(pixel + 1, 16, 0);
                                    rgba5551_add_clamped(pixel + stride, 16, 16, 16);
                                    break;
                                case 11:
                                    rgba5551_brighten_rg(pixel - stride, 16, 0);
                                    rgba5551_brighten_rg(pixel - 1, 16, 0);
                                    rgba5551_brighten_rg(pixel, 16, 0);
                                    rgba5551_brighten_rg(pixel + 1, 16, 0);
                                    rgba5551_add_clamped(pixel + stride, -16, -16, -16);
                                    break;
                                case 15:
                                    rgba5551_add_clamped(pixel - stride, 0, 0, 16);
                                    rgba5551_add_clamped(pixel - 1, 0, 0, 16);
                                    rgba5551_add_clamped(pixel, 0, 0, 16);
                                    rgba5551_add_clamped(pixel + 1, 0, 0, 16);
                                    rgba5551_add_clamped(pixel + stride, 16, 16, 16);
                                    break;
                            }
                            acc += slope;
                            pixel += step;
                            if (prev != acc >> 16) {
                                prev = acc >> 16;
                                pixel += minor;
                            }
                        }
                        break;
                    case 2:
                        if (x < entry->y) {
                            n = entry->y - x;
                            step = 1;
                        } else {
                            n = x - entry->y;
                            step = -1;
                        }
                        step += (u < entry->v) ? (s32) stride : -(s32) stride;
                        while (n--) {
                            if (pixel < D_800FECB0) {
                                break;
                            }
                            rgba5551_brighten_rg(pixel, red, green);
                            pixel += step;
                        }
                        break;
                    case 1:
                        n = entry->y - x + 1;
                        while (n--) {
                            rgba5551_brighten_rg(pixel - stride, red, green);
                            rgba5551_brighten_rg(pixel, red, green);
                            rgba5551_brighten_rg(pixel + stride, red, green);
                            pixel++;
                        }
                        break;
                    case 4:
                        n = 18;
                        pat = D_800A6968;
                        break;
                    case 5:
                        n = 16;
                        pat = D_800A698C;
                        break;
                    case 6:
                        n = 15;
                        pat = D_800A69AC;
                        break;
                    case 7:
                        n = 15;
                        pat = D_800A69CC;
                        break;
                    case 0:
                        if (entry->v == u) {
                            n = entry->y - x + 1;
                            while (n--) {
                                rgba5551_brighten_rg(pixel++, red, green);
                            }
                        } else if (entry->y == x) {
                            n = entry->v - u + 1;
                            while (n--) {
                                rgba5551_brighten_rg(pixel, red, green);
                                pixel += stride;
                            }
                        }
                        break;
                }
                if (pat != NULL) {
                    while (n--) {
                        a = *pat++;
                        b = *pat++;
                        if (entry->flags & 0x40) {
                            a = -a;
                        }
                        rgba5551_brighten_rg(pixel + (s32) (b * stride) + a, red, green);
                    }
                }
            }
        }
    }
    D_80103B80[D_80103B90] = 0;
    red <<= 1;
    green <<= 1;
    text = D_80103700[D_80103B90];
    count = D_80103B88[D_80103B90];
    for (; count != 0; count--, text++) {
        pixel = D_800FECB0 + text->x + text->y * stride;
        n = 31;
        p = (u8 *) text->text;
        if ((ch = *p++) != 0) {
            do {
                base = pixel;
                switch (ch) {
                    case '.':
                        ch = 10;
                        break;
                    case 'L':
                        ch = 11;
                        break;
                    case 'O':
                        ch = 12;
                        break;
                    case 'C':
                        ch = 13;
                        break;
                    case 'K':
                        ch = 14;
                        break;
                    case '-':
                        ch = 15;
                        break;
                    case '#':
                        ch = 16;
                        break;
                    default:
                        ch -= '0';
                        break;
                }
                gw = D_800A6B2C[ch];
                glyph = &D_800A69EC[D_800A6B40[ch]];
                rows = 6;
                while (rows--) {
                    i = gw;
                    while (i--) {
                        shift = *glyph++;
                        if (shift) {
                            rgba5551_brighten_rg(pixel, red >> shift, green >> shift);
                        }
                        pixel++;
                    }
                    pixel += stride - gw;
                }
                pixel = base + gw + 1;
                if (ch == 16) {
                    pixel--;
                }
            } while (n-- != 0 && (ch = *p++) != 0);
        }
    }
    D_80103B88[D_80103B90] = 0;
}
#else
INCLUDE_ASM("asm/nonmatchings/69050", func_8006E188);
#endif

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

#ifdef NON_MATCHING
extern s16 D_800A6D10;
extern s16 D_800A6D14;
extern s16 D_800A6D18;
/* JFG: a level header (only the field used here) */
typedef struct LevelHeader69 {
    /* 0x00 */ u8 pad0[0xF6];
    /* 0xF6 */ u8 unkF6; // JFG: the strength of the wave effect below
} LevelHeader69;
LevelHeader69 *level_header(void);
s32 func_8004966C(s16 angle); /* sine of a 16-bit angle (fixed point) */

/*
 * JFG: fill the rows top..bottom-1 between x1 and x2 with one-pixel rectangles whose colour is a wave made of
 * three sines (phases D_800A6D10/14/18, advanced by speed each call), when the level has a strength (unkF6).
 * NON_MATCHING: a first body written from the ROM, with the ROM's frame (234/232 words, 0xA8; the high-side
 * alpha is unkF6 * 88 >> 7 as in the ROM, it read 24 before round 93). IDO keeps the three phase globals' addresses in registers (lui/addiu, then lh/sh through them)
 * where the ROM addresses each load and store on its own, so the schedule and every temporary after it differ;
 * highA stays in fp where the ROM spills it and keeps the fill rectangle's left word there.
 */
void func_8006F084(Gfx **dList, s32 x1, s32 top, s32 x2, s32 bottom, s32 speed) {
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
    s16 n1;
    s16 n2;
    s16 n3;

    level = level_header();
    if (level == NULL || level->unkF6 == 0) {
        return;
    }
    func_80055C00(dList, NULL, 4, 0);
    gDPSetCombineMode((*dList)++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);
    n1 = D_800A6D10 + ((speed * 0x2000) >> 4);
    n2 = D_800A6D14 + ((speed * -0x3C00) >> 4);
    n3 = D_800A6D18 + ((speed * 0x1800) >> 4);
    D_800A6D10 = n1;
    D_800A6D14 = n2;
    D_800A6D18 = n3;
    p1 = n1 + top * 0x400;
    p2 = n2 + top * 0xBA2;
    p3 = n3 + top * 0x28F;
    highA = (level->unkF6 * 88) >> 7;
    baseA = (level->unkF6 * 80) >> 7;
    lowA = (level->unkF6 * 72) >> 7;
    for (y = top; y < bottom; y++) {
        sin1 = func_8004966C(p2);
        sin2 = func_8004966C(p1);
        sin3 = func_8004966C(p3);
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
#else
INCLUDE_ASM("asm/nonmatchings/69050", func_8006F084);
#endif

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

#ifdef NON_MATCHING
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
 * NON_MATCHING (30 words, from 52, after the empty ifs on always-set values below): same code and length; the shifted width stays in its saved register (target: a temporary
 * after a copy), so every saved register from s1 on is numbered differently.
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
    if (x2) {}
    img = image + width * y1 * 2;
    s = x1 << 5;
    x2 <<= 2;
    y1 <<= 2;
    x1 <<= 2;
    width <<= 3;
    y2 <<= 2;
    while (y1 < y2) {
        (*dList)->words.w0 = table->words.w0;
        (*dList)->words.w1 = img;
        (*dList)++;
        gDkrDmaDisplayList((*dList)++, (u8 *) (table + 1) + 0x80000000, 6);
        img += width;
        prevY = y1;
        y1 += 16;
        if (y2 < y1) {
            y1 = y2;
        }
        gSPTextureRectangleOld((*dList)++, x1, prevY, x2, y1, 0, s, 0, 0x400, 0x400);
        if (width) {}
    }
    rendermode_reset(dList);
    gDPSetPrimColor((*dList)++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor((*dList)++, 255, 255, 255, 255);
}
#else
INCLUDE_ASM("asm/nonmatchings/69050", func_8006F550);
#endif

typedef void (*ScreenEffectFunc)(s32 slot, s32 arg, s32 arg2);
extern s32 D_80102D40[4];
extern s32 D_80102D54;
extern void *D_80102D60[4];
extern void *D_80102D78[4];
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

void mempool_free(void *data);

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
