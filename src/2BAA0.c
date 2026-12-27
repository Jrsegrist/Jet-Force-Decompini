/*
 * The player characters: the player camera, zone tracking, weapons and firing, aiming and restarting.
 */
#include "common.h"

// The unreferenced debug strings at the start of this file's .rodata.
INCLUDE_RODATA("asm/nonmatchings/2BAA0", D_800ABD10);

extern s32 D_800A2D38;

typedef struct ViewPoint {
    /* 0x00 */ s16 rotation[3];
    /* 0x06 */ s16 unk6;
    /* 0x08 */ f32 position[3];
    /* 0x14 */ f32 unk14;
    /* 0x18 */ f32 unk18;
    /* 0x1C */ f32 unk1C;
} ViewPoint;

/* JFG: the zone of a zone object (its 0x68 block): an entry circle and a larger exit one, each with a height
 * range that applies when the flag is set */
typedef struct TrackZone {
    /* 0x00 */ f32 enterRadius;
    /* 0x04 */ f32 enterTop;
    /* 0x08 */ f32 enterBottom;
    /* 0x0C */ f32 exitRadius;
    /* 0x10 */ f32 exitTop;
    /* 0x14 */ f32 exitBottom;
    /* 0x18 */ s32 flags; // 0x4000: enter height range, 0x8000: exit height range
    /* 0x1C */ f32 offsetX;
    /* 0x20 */ f32 offsetZ;
    /* 0x24 */ f32 pos[3];
} TrackZone;

/* Size: 0x2C bytes */
typedef struct ZoneTrack {
    /* 0x00 */ u8 * N64P obj;
    /* 0x04 */ TrackZone * N64P zone;
    /* 0x08 */ f32 offsetX;
    /* 0x0C */ f32 offsetZ;
    /* 0x10 */ f32 unk10[7]; /* [2]: the camera blend (func_8002B3F0) */
} ZoneTrack;

/* This file's .bss (the yaml's 2BAA0 .bss piece, 0x800F6DA0-0x800F6F10), in the ROM's order. The modules and
 * this file's asm functions use these too, so they are all global. */
s32 gPlayerButtonsHeld;      /* 0x800F6DA0 */
s32 gPlayerButtonsPressed;   /* 0x800F6DA4 */
s32 gPlayerButtonsReleased;  /* 0x800F6DA8 */
s32 gPlayerStickX;           /* 0x800F6DAC */
s32 gPlayerStickY;           /* 0x800F6DB0 */
s32 D_800F6DB4;              /* the raw stick x */
s32 D_800F6DB8;              /* the raw stick y */
s32 gPlayerInputLocked;      /* 0x800F6DBC */
void *D_800F6DC0;            /* the player camera */
f32 D_800F6DC4;              /* gravity */
ViewPoint D_800F6DC8;
s16 *D_800F6DE8;             /* where the player camera's next command word goes (func_8002F728) */
s16 D_800F6DEC;              /* the start override (player_start_override_set) */
s16 D_800F6DEE;
s16 D_800F6DF0;
s16 D_800F6DF2;
s32 D_800F6DF8[24];
ZoneTrack D_800F6E58[4];     /* one per player */

/* JFG: flag word at 0x540 of a player's state block. */
#ifdef PORT_HOST
/* Port: the two nibbles of byte 0x541 are the other way round, so the aim lock is that byte's low four bits on
   the host as it is in the ROM (modules 15-17 clear it there). */
typedef struct RacerFlags {
    u32 unk31 : 1;
    u32 unk30 : 1;
    u32 weaponDir : 2; /* 1: last weapon change went backwards, 2: forwards (see weapon_switch_direction) */
    u32 unk27 : 1;
    u32 useOverride : 1; /* use overridePos as the position (player_aim_origin_get) */
    u32 unk25 : 1;
    u32 unk24 : 1;
    u32 aimLock : 4; /* frames left of the aim lock (func_80039FCC) */
    u32 unk20 : 4;
    u32 unk8 : 8;
    u32 unk7 : 1;
    u32 unk0 : 7;
} RacerFlags;
#else
typedef struct RacerFlags {
    u32 unk31 : 1;
    u32 unk30 : 1;
    u32 weaponDir : 2; /* 1: last weapon change went backwards, 2: forwards (see weapon_switch_direction) */
    u32 unk27 : 1;
    u32 useOverride : 1; /* use overridePos as the position (player_aim_origin_get) */
    u32 unk25 : 1;
    u32 unk24 : 1;
    u32 unk20 : 4;
    u32 aimLock : 4; /* frames left of the aim lock (func_80039FCC) */
    u32 unk8 : 8;
    u32 unk7 : 1;
    u32 unk0 : 7;
} RacerFlags;
#endif

struct ALSoundState; // audio.h's SoundHandle

/* JFG: a player's state block (the object's 0x68 block); only the fields used here. */
typedef struct Racer {
    /* 0x000 */ s8 player;
    /* 0x001 */ s8 character;
    /* 0x002 */ u8 unk2;
    /* 0x003 */ u8 unk3; // a copy of unk2 (func_80032A48)
    /* 0x004 */ f32 velX;
    /* 0x008 */ u8 pad8[0x10 - 0x8];
    /* 0x010 */ f32 velZ;
    /* 0x014 */ u8 pad14[0x3C - 0x14];
    /* 0x03C */ f32 pos[3];
    /* 0x048 */ f32 unk48; // the target of unk4C (racer_ease_to_target)
    /* 0x04C */ f32 unk4C;
    /* 0x050 */ u8 pad50[0x5C - 0x50];
    /* 0x05C */ f32 unk5C;
    /* 0x060 */ f32 unk60;
    /* 0x064 */ u8 pad64[0x6C - 0x64];
    /* 0x06C */ f32 pushX;
    /* 0x070 */ f32 pushZ;
    /* 0x074 */ u8 pad74[0xB8 - 0x74];
    /* 0x0B8 */ u16 lastVoice;
    /* 0x0BA */ u8 padBA[2];
    /* 0x0BC */ void * N64P voice;
    /* 0x0C0 */ struct ALSoundState * N64P sound; // audio.h's SoundHandle
/* 0x0C4 */ u8 padC4[0xF0 - 0xC4];
    /* 0x0F0 */ void * N64P unkF0; // a positional sound's handle
    /* 0x0F4 */ u8 * N64P unkF4; // an object whose spawn entry names a level to go to (func_80032A48)
    /* 0x0F8 */ u8 padF8[0xFC - 0xF8];
    /* 0x0FC */ s32 unkFC;
    /* 0x100 */ u8 pad100[0x104 - 0x100];
    /* 0x104 */ s16 unk104; // the chase camera's yaw
    /* 0x106 */ s16 unk106; // last frame's unk11C (func_8002CF6C)
    /* 0x108 */ u8 unk108;  // set while the player keeps turning: the camera's side offset eases out
    /* 0x109 */ u8 unk109;  // frames until unk108 changes
    /* 0x10A */ s16 unk10A; // the camera's turn around the player (+-0x2000, buttons 1 and 2)
    /* 0x10C */ u8 unk10C;  // the turn eases back to 0
    /* 0x10D */ u8 unk10D;
    /* 0x10E */ s16 unk10E; // a countdown; while 0 the enemy modules are told where the player is
    /* 0x110 */ f32 unk110; // 0..1 by the camera's distance (func_8002CF6C)
    /* 0x114 */ f32 unk114;
    /* 0x118 */ f32 unk118; // the camera target's side offset (+-50)
    /* 0x11C */ s16 unk11C;
    /* 0x11E */ u8 pad11E[0x122 - 0x11E];
    /* 0x122 */ s16 unk122;
    /* 0x124 */ u8 pad124[2];
    /* 0x126 */ s16 unk126;
    /* 0x128 */ s16 unk128;
    /* 0x12A */ u8 pad12A[0x12E - 0x12A];
    /* 0x12E */ s8 breathTimer;
    /* 0x12F */ u8 breathNow;
    /* 0x130 */ f32 breathPhase;
    /* 0x134 */ f32 breathLevel;
    /* 0x138 */ u8 pad138[0x13C - 0x138];
    /* 0x13C */ s16 unk13C;
    /* 0x13E */ u8 unk13E;
    /* 0x13F */ u8 unk13F;
    /* 0x140 */ u8 pad140[0x149 - 0x140];
    /* 0x149 */ s8 unk149; // frames of push
    /* 0x14A */ s8 unk14A;
    /* 0x14B */ u8 pad14B;
    /* 0x14C */ f32 segStart[3]; // a segment in the platform's local space, and the position along it
    /* 0x158 */ f32 segEnd[3];
    /* 0x164 */ f32 segT;
    /* 0x168 */ f32 * N64P segNormal;
    /* 0x16C */ void * N64P unk16C; // the platform object of the ledge held or leapt to (func_80035E14, func_800364D4)
    /* 0x170 */ f32 unk170;
    /* 0x174 */ f32 unk174;
    /* 0x178 */ f32 unk178;
    /* 0x17C */ s16 unk17C;
    /* 0x17E */ s16 unk17E;
    /* 0x180 */ s16 unk180;
    /* 0x182 */ s16 unk182;
    /* 0x184 */ s8 unk184;
    /* 0x185 */ u8 pad185;
    /* 0x186 */ s8 squashTimer;
    /* 0x187 */ u8 squashEvent;
    /* 0x188 */ u8 squashCheck;
    /* 0x189 */ u8 pad189[0x18E - 0x189];
    /* 0x18E */ u8 unk18E;
    /* 0x18F */ u8 pad18F[0x196 - 0x18F];
    /* 0x196 */ u8 unk196;
    /* 0x197 */ u8 pad197;
    /* 0x198 */ u8 unk198;
    /* 0x199 */ u8 pad199[0x19C - 0x199];
    /* 0x19C */ s8 unk19C;
    /* 0x19D */ u8 unk19D;
    /* 0x19E */ u8 unk19E;
    /* 0x19F */ u8 unk19F;
    /* 0x1A0 */ u8 * N64P unk1A0; // an object (weapon 12's)
    /* 0x1A4 */ s32 unk1A4;
    /* 0x1A8 */ u8 * N64P items[6];
/* 0x1C0 */ u8 pad1C0[0x1C6 - 0x1C0];
    /* 0x1C6 */ s16 unk1C6; // JFG: yaw and pitch towards the aim target (func_80039FCC)
    /* 0x1C8 */ s16 unk1C8;
    /* 0x1CA */ s16 unk1CA;
    /* 0x1CC */ s16 unk1CC;
    /* 0x1CE */ s16 unk1CE;
    /* 0x1D0 */ u8 pad1D0[0x1D4 - 0x1D0];
    /* 0x1D4 */ s32 unk1D4;
    /* 0x1D8 */ s16 unk1D8;
    /* 0x1DA */ s16 unk1DA;
    /* 0x1DC */ u8 pad1DC[0x1E0 - 0x1DC];
    /* 0x1E0 */ s16 unk1E0;
    /* 0x1E2 */ s16 unk1E2;
    /* 0x1E4 */ f32 unk1E4;
    /* 0x1E8 */ f32 unk1E8;
    /* 0x1EC */ f32 unk1EC; // JFG: aiming zoom (1..5)
    /* 0x1F0 */ f32 unk1F0; // JFG: and its rate
    /* 0x1F4 */ s8 unk1F4;
    /* 0x1F5 */ u8 unk1F5;
    /* 0x1F6 */ s8 unk1F6;
    /* 0x1F7 */ u8 unk1F7;
    /* 0x1F8 */ s8 unk1F8;
    /* 0x1F9 */ u8 unk1F9;
    /* 0x1FA */ u8 unk1FA;
    /* 0x1FB */ u8 unk1FB;
    /* 0x1FC */ s16 unk1FC;
    /* 0x1FE */ s16 unk1FE; // what module 0xB's call returned (func_80032A48)
    /* 0x200 */ s32 unk200;
    /* 0x204 */ f32 unk204;
    /* 0x208 */ u8 pad208[0x354 - 0x208];
    /* 0x354 */ f32 unk354; // decay while the character is 3 or 7
    /* 0x358 */ f32 unk358;
    /* 0x35C */ f32 unk35C;
    /* 0x360 */ u8 * N64P pose;
    /* 0x364 */ f32 points[8][3]; // the pose points (relative to the object)
    /* 0x3C4 */ u8 pad3C4[0x484 - 0x3C4];
    /* 0x484 */ f32 posePoints[8][3];
    /* 0x4E4 */ u8 pad4E4[0x50C - 0x4E4];
    /* 0x50C */ s32 unk50C;
    /* 0x510 */ s16 * N64P platform; // the platform object stood on
    /* 0x514 */ void * N64P squashObj;
    /* 0x518 */ u8 pad518[0x524 - 0x518];
    /* 0x524 */ f32 prevPos[3];
    /* 0x530 */ s8 numPoints;
    /* 0x531 */ u8 pointMask;
    /* 0x532 */ u8 unk532; // a mask of the pose's byte 5
    /* 0x533 */ u8 pad533[0x536 - 0x533];
    /* 0x536 */ s16 unk536;
    /* 0x538 */ s8 unk538;
    /* 0x539 */ u8 pad539;
    /* 0x53A */ u16 soundId;
    /* 0x53C */ u8 pad53C;
    /* 0x53D */ s8 unk53D;
    /* 0x53E */ s16 unk53E;
    /* 0x540 */ RacerFlags flags;
    /* 0x544 */ f32 overridePos[3];
    /* 0x550 */ void * N64P unk550; // made at spawn by a module call (func_80054530_iiiffr)
    /* 0x554 */ u8 * N64P unk554;  // a corona (corona_add at spawn)
    /* 0x558 */ void * N64P light;
    /* 0x55C */ u8 * N64P unk55C;  // an object kept at the player's position (type 0xAC, made at spawn)
    /* 0x560 */ u8 * N64P attachment;
/* 0x564 */ void * N64P unk564;
    /* 0x568 */ u8 unk568;
    /* 0x569 */ u8 unk569;
    /* 0x56A */ u8 pad56A[0x56F - 0x56A];
    /* 0x56F */ s8 unk56F;   // damage still to take, 16 health a frame
    /* 0x570 */ u8 * N64P unk570;  // the object that dealt it (scored as the killer)
    /* 0x574 */ u8 unk574;
    /* 0x575 */ u8 pad575;
    /* 0x576 */ u8 unk576;
    /* 0x577 */ u8 pad577;
    /* 0x578 */ s8 unk578;
    /* 0x579 */ s8 unk579;
    /* 0x57A */ u8 unk57A;
    /* 0x57B */ u8 pad57B;
    /* 0x57C */ f32 unk57C; // a height (the camera looks down to it while the player is above)
    /* 0x580 */ u8 pad580[0x585 - 0x580];
    /* 0x585 */ u8 unk585;
    /* 0x586 */ s16 unk586; // three values that decay to 0 (copied to the character record's unkC)
    /* 0x588 */ s16 unk588;
    /* 0x58A */ s16 unk58A;
    /* 0x58C */ u8 pad58C[0x5C0 - 0x58C];
    /* 0x5C0 */ s32 unk5C0; // JFG: a module camera (run with the camera and this)
    /* 0x5C4 */ u8 pad5C4[0x5C8 - 0x5C4];
    /* 0x5C8 */ s16 unk5C8; // frames the player's hit spheres stay flagged (func_80032A48)
    /* 0x5CA */ u8 pad5CA[2];
    /* 0x5CC */ u8 * N64P held;
    /* 0x5D0 */ struct ALSoundState * N64P lockSound; // the aim lock's sound (func_80039FCC)
    /* 0x5D4 */ struct ALSoundState * N64P unk5D4;
} Racer;

s32 s16_apply_delta_or_decay(s32 value, s32 delta);
void player_voice_play(s32 owner, u8 index);
u8 *char_record_lookup(s32 player, s32 character);
void player_drop_held_object(u8 *obj);
void *spawn_object(void *entry, s32 arg1);
void stats_shot_add(s32 weapon);
void sound_stop(struct ALSoundState *soundHandle);
void sound_play(u16 soundID, struct ALSoundState **handlePtr);

typedef struct SoundSet {
    /* 0x00 */ u8 count;
    /* 0x01 */ u8 flags; // 1: may cut off the sound still playing
    /* 0x04 */ s16 * N64P sounds;
} SoundSet;

extern SoundSet D_800A26C4[];
s32 rand_range(s32 min, s32 max);
f32 sqrtf(f32 x);
void audspat_play_sound_at_position(u16 soundId, f32 x, f32 y, f32 z, u8 flags, void **handlePtr);
void enemy_module_notify(s32 a0, s16 x, s16 y, s16 z, u8 arg4, u8 arg5, u8 arg6); // a0: an object address
void audspat_point_stop(void *handle);

/* JFG: play a random sound of set `index` (per character, never the last one again) at obj, keeping its handle
 * in the player's 0xBC; a sound still playing is stopped first if the set allows it, otherwise nothing plays. */
void player_voice_play(s32 owner, u8 index) {
    u8 *obj = (u8 *) owner;
    Racer *racer = *(Racer **) (obj + 0x68);
    SoundSet *set;
    s16 *sounds;
    s16 sound;

    if (racer->voice != NULL) {
        if (!(D_800A26C4[index].flags & 1)) {
            return;
        }
        audspat_point_stop(racer->voice);
    }
    set = &D_800A26C4[index];
    sounds = set->count * (racer->character & 3) + set->sounds;
    if (set->count == 1) {
        racer->lastVoice = 0x7FFF;
    }
    sound = racer->lastVoice;
    while (sound == racer->lastVoice) {
        sound = sounds[rand_range(0, set->count - 1)];
    }
    audspat_play_sound_at_position(sound, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14), 4,
                                   &racer->voice);
    enemy_module_notify((s32) (obj + 1),*(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14), 1, 1, sound);
    racer->lastVoice = sound;
}

/* JFG: play a random sound of set `index` (per character) at obj if it is moving fast enough. */
void obj_play_move_sound(u8 *obj, u8 index) {
    Racer *racer;
    s16 *sounds;
    s16 sound;
    SoundSet *set;

    racer = *(Racer **) (obj + 0x68);
    set = &D_800A26C4[index];
    sounds = set->count * (racer->character & 3) + set->sounds;
    sound = sounds[rand_range(0, set->count - 1)];
    if (0.7f < sqrtf(*(f32 *) (obj + 0x24) * *(f32 *) (obj + 0x24) + *(f32 *) (obj + 0x1C) * *(f32 *) (obj + 0x1C))) {
        audspat_play_sound_at_position(sound, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14), 4, NULL);
        enemy_module_notify((s32) (obj + 1),*(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14), 1, 1, sound);
    }
}

/* JFG: a sound event of an animation: at `frame` (0..1) play voice set `id` (kind 0) or move sound set `id`
 * (kind 1) */
typedef struct AnimSoundEvent {
    /* 0x00 */ f32 frame;
    /* 0x04 */ u8 kind;
    /* 0x05 */ u8 id;
} AnimSoundEvent;

/* JFG: the sound events of one animation of a character; lists end with anim -1 */
typedef struct AnimSoundList {
    /* 0x00 */ s8 anim;
    /* 0x04 */ AnimSoundEvent * N64P events;
    /* 0x08 */ u8 count;
} AnimSoundList;

extern AnimSoundList * N64P D_800A2BC0[];
extern s16 D_800A265C[];
extern s16 D_800A2664[];
extern s16 D_800A266C[];
extern s16 D_800A2674[];

/* JFG: plays the sound events of the object's current animation (0x3B) whose frames lie between `from` and the
 * object's frame (0x28), both mirrored when playing backwards, wrapping past 1. Sets 4/5 (footsteps) follow 0x60. */
void anim_sound_events_play(u8 *obj, f32 from, f32 speed) {
    Racer *racer = *(Racer **) (obj + 0x68);
    AnimSoundList *list;
    AnimSoundEvent *event;
    s32 i;
    s32 wrap;
    f32 to;
    f32 frame;

    if (racer->unk60 > 0.0f) {
        D_800A26C4[4].sounds = D_800A266C;
        D_800A26C4[5].sounds = D_800A2674;
    } else {
        D_800A26C4[4].sounds = D_800A265C;
        D_800A26C4[5].sounds = D_800A2664;
    }
    list = D_800A2BC0[racer->character];
    if (list != NULL) {
        to = *(f32 *) (obj + 0x28);
        if (speed < 0.0f) {
            to = 1.0f - to;
            from = 1.0f - from;
        }
        if (to < from) {
            to += 1.0f;
            wrap = TRUE;
        } else {
            wrap = FALSE;
        }
        while (list->anim != -1) {
            if (list->anim == *(s8 *) (obj + 0x3B)) {
                event = list->events;
                for (i = 0; i < list->count; i++, event++) {
                    frame = event->frame;
                    if (wrap && frame <= from) {
                        frame += 1.0f;
                    }
                    if (from <= frame && frame <= to) {
                        switch (event->kind) {
                            case 0:
                                player_voice_play((s32) obj, event->id);
                                break;
                            case 1:
                                obj_play_move_sound(obj, event->id);
                                break;
                        }
                    }
                }
            }
            list++;
        }
    }
}

/* JFG: a player's camera blend (D_800F6E70 in the asm: 0x18 into the zone track). */
f32 func_8002B3F0(s32 index) {
    return D_800F6E58[index].unk10[2];
}

typedef struct Transform2BAA0 {
    /* 0x00 */ s16 rotation[3];
    /* 0x06 */ s16 flags;
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 position[3];
    /* 0x18 */ f32 prevPosition[3];
    /* 0x24 */ f32 unk24;
    /* 0x28 */ f32 unk28;
    /* 0x2C */ u8 pad2C[0x3D - 0x2C];
    /* 0x3D */ u8 unk3D;
    /* 0x3E */ s16 segment; // JFG: the level segment the camera is in
    /* 0x40 */ f32 unk40;
    /* 0x44 */ u8 colour[4];
    /* 0x48 */ u8 pad48;
    /* 0x49 */ u8 unk49;
} Transform2BAA0;

/* JFG: the parts of the level header and level model the player camera reads */
typedef struct LevelHeader2B {
    /* 0x000 */ u8 pad0[0xDF];
    /* 0x0DF */ u8 unkDF;
    /* 0x0E0 */ u8 padE0[0x10E - 0xE0];
    /* 0x10E */ s16 unk10E;
    /* 0x110 */ s16 unk110;
} LevelHeader2B;
typedef struct LevelModel2B {
    /* 0x00 */ u8 pad0[0x24];
    /* 0x24 */ s16 floorY; // JFG: the camera stays at least 100 above this
} LevelModel2B;

u8 camera_count_get(void); // the number of cameras
void player_zone_track_update(s32 player, f32 x, f32 y, f32 z);
void *cam_point_copy_to_camera(s32 index, void *camera);
void *view_override_get(void);
void view_override_copy_reversed(void *trans);
s32 camera_follow_get(void);
LevelModel2B *get_current_level_model(void);
LevelHeader2B *level_header(void);
s32 get_level_segment_index_from_position(f32 xPos, f32 yPos, f32 zPos);
void player_camera_eye_place(s16 *obj, Racer *racer, f32 updateRate);
void chase_camera_update(s16 *obj, Racer *racer, f32 updateRate);
void player_camera_follow_target(u8 *obj, u8 *racer, f32 updateRate);
void func_8002C118(u8 *obj, Racer *racer, f32 updateRate);
void func_8002C908(u8 *obj, u8 *racer, f32 updateRate);
void func_8002C9A0(u8 *obj, u8 *racer, f32 updateRate);
void func_8002CF6C(u8 *obj, Racer *racer, f32 updateRate);
void func_80054530();
/* The module trap with a float third argument; needs `func_80054530_ppf = 0x80054530;` in undefined_syms.us.txt. */
void func_80054530_ppf(void *arg0, void *arg1, f32 arg2);

#define PLAYERCAM ((Transform2BAA0 *) D_800F6DC0)

/**
 * JFG: update the player's camera: pick the camera behaviour for the player's state (module ones through the
 * runtime linker), keep it at least 100 above the level's floor, record its level segment and the player's view
 * offset.
 */
void player_camera_update(u8 *obj, Racer *racer, f32 updateRate) {
    LevelModel2B *model;
    f32 floorY;
    s32 segment;
    LevelHeader2B *level;

    if (racer->player < camera_count_get()) {
        player_zone_track_update(racer->player, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14));
        if (cam_point_copy_to_camera(0, D_800F6DC0) == NULL) {
            if (racer->unk5C0 != 0) {
                func_80054530(D_800F6DC0, racer->unk5C0, (s32) updateRate);
            } else if (racer->unk1FA) {
                func_80054530(D_800F6DC0, (s32) updateRate);
            } else if (racer->unk198) {
                func_80054530(D_800F6DC0, (s32) updateRate);
            } else if (racer->unk1F9 == 2) {
                func_80054530(D_800F6DC0, (s32) updateRate);
            } else if (racer->unk1F9 != 0) {
                chase_camera_update((s16 *) obj, racer, updateRate);
            } else if (racer->unk19D >= 2) {
                func_80054530(D_800F6DC0, racer, (s32) updateRate);
            } else if (view_override_get()) {
                view_override_copy_reversed(D_800F6DC0);
            } else if (racer->unk568 & 0x20) {
                if (racer->unk18E) {
                    func_80054530(obj, D_800F6DC0, (s32) updateRate);
                } else {
                    player_camera_eye_place((s16 *) obj, racer, updateRate);
                }
            } else if (racer->unk10D & 1) {
                player_camera_follow_target(obj, (u8 *) racer, updateRate);
            } else if (racer->unk10D & 2) {
                func_80054530(D_800F6DC0, (s32) updateRate);
            } else if (racer->unk19F) {
                func_80054530(D_800F6DC0, (s32) updateRate);
            } else if (racer->unk568 == 11) {
                func_8002C118(obj, racer, updateRate);
            } else if ((racer->character & 3) == 3) {
                func_80054530_ppf(D_800F6DC0, obj, updateRate);
            } else if (racer->unk568 == 5) {
                func_8002C118(obj, racer, updateRate);
            } else if (camera_follow_get()) {
                func_8002C908(obj, (u8 *) racer, updateRate);
            } else if (racer->unk1FC >= 0) {
                func_8002C9A0(obj, (u8 *) racer, updateRate);
            } else {
                func_8002CF6C(obj, racer, updateRate);
            }
        }
        model = get_current_level_model();
        if (model != NULL) {
            floorY = model->floorY - 100.0f;
            if (PLAYERCAM->position[1] < floorY) {
                PLAYERCAM->position[1] += (floorY - PLAYERCAM->position[1]) * 0.175f;
            }
        }
        level = level_header();
        segment = get_level_segment_index_from_position(PLAYERCAM->position[0], PLAYERCAM->position[1],
                                                        PLAYERCAM->position[2]);
        if (segment != -1 && segment != level->unk10E && segment != level->unk110) {
            PLAYERCAM->segment = segment;
        }
        if (*(f32 **) (obj + 0x54) != NULL) {
            if (level_header()->unkDF == 0) {
                (*(f32 **) (obj + 0x54))[4] = PLAYERCAM->position[0] - *(f32 *) (obj + 0xC);
                (*(f32 **) (obj + 0x54))[5] = PLAYERCAM->position[1] - *(f32 *) (obj + 0x10);
                (*(f32 **) (obj + 0x54))[6] = PLAYERCAM->position[2] - *(f32 *) (obj + 0x14);
            }
        }
    }
}

void *cam_get_active_camera(void);
s16 angle_lerp(s16 from, s16 to, f32 t);
f32 func_80049BEC(f32 rate, s32 updateRate);
void func_800496B0(s32, s16 *, void *, u8 *);

/* JFG: the over-the-shoulder camera: pitched with the player's aim (0x1E2, less for weapon 7), pulled in as the aim
 * leaves +-0x38E, 60 units up; the camera eases to it */
void player_camera_eye_place(s16 *obj, Racer *racer, f32 updateRate) {
    UNUSED s32 pad;
    s16 angles[3];
    f32 x;
    f32 y;
    f32 z;
    UNUSED s32 pad2[2];
    f32 off[3];
    f32 eye[3];
    u8 *chr;
    f32 tilt;

    chr = char_record_lookup(racer->player, racer->character);
    racer->unk10A = 0;
    *(f32 *) ((u8 *) cam_get_active_camera() + 0x2C) = 60.0f;
    angles[0] = obj[0];
    angles[1] = -obj[1];
    angles[2] = 0;
    if (chr[0x70] != 7) {
        if (racer->unk1E2 > 0) {
            angles[1] -= (racer->unk1E2 * 0xDC) >> 8;
        } else {
            angles[1] -= (racer->unk1E2 * 0xA0) >> 8;
        }
    } else {
        angles[1] -= racer->unk1E2;
    }
    tilt = 0.0f;
    if (racer->unk1E2 > 0x38E) {
        tilt = (racer->unk1E2 - 0x38E) / 4551.11f;
    }
    if (racer->unk1E2 < -0x38E) {
        tilt = (-0x38E - racer->unk1E2) / 4551.11f;
    }
    if (tilt > 1.0f) {
        tilt = 1.0f;
    }
    off[0] = 0.0f;
    off[1] = 0.0f;
    off[2] = -105.0f * tilt + 150.0f;
    angles[1] = -angles[1];
    tilt = 1.0f;
    func_800496B0(1, angles, off, (u8 *) off);
    eye[0] = 0.0f;
    eye[2] = 0.0f;
    eye[1] = 60.0f;
    func_800496B0(1, obj, eye, (u8 *) eye);
    x = (*(f32 *) (obj + 6) + off[0]) + eye[0];
    y = (*(f32 *) (obj + 8) + off[1]) + eye[1];
    z = (*(f32 *) (obj + 10) + off[2]) + eye[2];
    if (racer->unk574) {
        tilt = 1.0f - func_80049BEC(0.875f, updateRate);
    }
    ((Transform2BAA0 *) D_800F6DC0)->rotation[0] =
        angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[0], 0x8000 - angles[0], tilt);
    ((Transform2BAA0 *) D_800F6DC0)->rotation[1] =
        angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[1], -angles[1], tilt);
    ((Transform2BAA0 *) D_800F6DC0)->rotation[2] = angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[2], angles[2], tilt);
    tilt = 1.0f;
    if (racer->unk574) {
        tilt = 1.0f - func_80049BEC(0.875f, updateRate);
    }
    ((Transform2BAA0 *) D_800F6DC0)->position[0] += (x - ((Transform2BAA0 *) D_800F6DC0)->position[0]) * tilt;
    ((Transform2BAA0 *) D_800F6DC0)->position[1] += (y - ((Transform2BAA0 *) D_800F6DC0)->position[1]) * tilt;
    ((Transform2BAA0 *) D_800F6DC0)->position[2] += (z - ((Transform2BAA0 *) D_800F6DC0)->position[2]) * tilt;
}

f32 sqrtf(f32 x);
f32 func_80049C34(s32 angle);
f32 func_80049C30(s32 angle);
s32 func_80049C84(f32 x, f32 z);

#define CHASECAM ((Transform2BAA0 *) D_800F6DC0)

/* JFG: the chase camera: its yaw (racer 0x104) eases to behind the player, its distance to 120 and height to 50;
 * the camera eases to that point, then turns to look at a point 45 up and 80 ahead of the player */
void chase_camera_update(s16 *obj, Racer *racer, f32 updateRate) {
    f32 dist;
    s16 angle;
    f32 dx;
    f32 dz;
    f32 y;
    f32 dy;
    s32 rate;
    f32 t;
    s16 pitch;
    f32 look[3];

    dx = CHASECAM->position[0] - *(f32 *) (obj + 6);
    dz = CHASECAM->position[2] - *(f32 *) (obj + 10);
    dy = CHASECAM->position[1] - *(f32 *) (obj + 8);
    dist = sqrtf(dx * dx + dz * dz);
    rate = updateRate;
    angle = 0x6000 - obj[0];
    angle = angle_lerp(racer->unk104, angle, 1.0f - func_80049BEC(0.9f, rate));
    dz = 0.925f;
    racer->unk104 = angle;
    dist = (1.0f - func_80049BEC(dz, rate)) * (120.0f - dist) + dist;
    dy = (1.0f - func_80049BEC(dz, rate)) * (50.0f - dy) + dy;
    dx = *(f32 *) (obj + 6) + func_80049C34(racer->unk104) * dist;
    y = *(f32 *) (obj + 8) + dy;
    dz = *(f32 *) (obj + 10) - func_80049C30(racer->unk104) * dist;
    t = 1.0f - func_80049BEC(0.9334f, rate);
    CHASECAM->position[0] += (dx - CHASECAM->position[0]) * t;
    CHASECAM->position[1] += (y - CHASECAM->position[1]) * t;
    CHASECAM->position[2] += (dz - CHASECAM->position[2]) * t;
    look[0] = 0.0f;
    look[1] = 45.0f;
    look[2] = -80.0f;
    func_800496B0(1, obj, look, (u8 *) look);
    dx = CHASECAM->position[0] - (*(f32 *) (obj + 6) + look[0]);
    y = CHASECAM->position[1] - (*(f32 *) (obj + 8) + look[1]);
    dz = CHASECAM->position[2] - (*(f32 *) (obj + 10) + look[2]);
    angle = 0x8000 - func_80049C84(dx, dz);
    pitch = func_80049C84(y, sqrtf(dx * dx + dz * dz));
    t = 1.0f - func_80049BEC(0.9f, rate);
    CHASECAM->rotation[0] = angle_lerp(CHASECAM->rotation[0], angle, t);
    CHASECAM->rotation[1] = angle_lerp(CHASECAM->rotation[1], pitch, t);
    CHASECAM->rotation[2] = angle_lerp(CHASECAM->rotation[2], 0, t);
}


s32 cam_get_active_camera_id(void);
void func_8003FC60(s32 index, s32 value);

/* Puts the player camera at its target object's position and angles (0x8002C070). */
void player_camera_follow_target(UNUSED u8 *obj, u8 *racer, UNUSED f32 updateRate) {
    u8 *target = *(u8 **) (racer + 0x50C);
    u8 *state;

    if (target != NULL) {
        state = *(u8 **) (target + 0x68);
        ((Transform2BAA0 *) D_800F6DC0)->position[0] = *(f32 *) (target + 0xC);
        ((Transform2BAA0 *) D_800F6DC0)->position[1] = *(f32 *) (target + 0x10);
        ((Transform2BAA0 *) D_800F6DC0)->position[2] = *(f32 *) (target + 0x14);
        ((Transform2BAA0 *) D_800F6DC0)->rotation[2] = *(s16 *) (state + 0x64);
        ((Transform2BAA0 *) D_800F6DC0)->rotation[1] = *(s16 *) (state + 0x62);
        ((Transform2BAA0 *) D_800F6DC0)->rotation[0] = -*(s16 *) (state + 0x60);
        func_8003FC60(cam_get_active_camera_id(), 0);
    }
}

/* An empty function right after player_camera_follow_target (no symbol of its own in the ROM's split). */
void func_8002C110(void) {
}

/* JFG: what func_80018808 writes back here (the object hit, then the point). It writes 0x2C bytes (12D50.c
   TrackLineHit, the surface type at 0x28); the ROM's frames have room after this record, so a host build (PORT_HOST)
   gives it the whole 0x2C, or the last word lands on the next stack slot (in func_8002CC70: its caller's saved
   register, func_8002CF6C's zone-track pointer, and the camera blend went to 0x800FF3F8's menu images). */
#ifdef PORT_HOST
typedef struct TrackHit2BAA0 {
    /* 0x00 */ struct {
        u8 pad0[0x48];
        s16 behaviorId;
    } * N64P obj;
    /* 0x04 */ f32 pos[3];
    /* 0x10 */ u8 pad10[0x20 - 0x10];
    /* 0x20 */ f32 dist; /* how far along the line (func_80031090 reads it) */
    /* 0x24 */ u8 pad24[0x2C - 0x24];
} TrackHit2BAA0;
#else
typedef struct TrackHit2BAA0 {
    /* 0x00 */ struct {
        u8 pad0[0x48];
        s16 behaviorId;
    } * N64P obj;
    /* 0x04 */ f32 pos[3];
    /* 0x10 */ u8 pad10[0x20 - 0x10];
    /* 0x20 */ f32 dist; /* how far along the line (func_80031090 reads it) */
    /* 0x24 */ u8 pad24[0x28 - 0x24];
} TrackHit2BAA0;
#endif

s32 func_80018808(s32 arg0, f32 *from, f32 *to, TrackHit2BAA0 *result, s32 flags, s32 arg5);
void func_8002F450(s32 index, f32 scale);
extern f32 D_800A2C60[]; /* four 9-float camera records: 0x800A2C60, 0x800A2C84, 0x800A2CA8, 0x800A2CCC */
extern f32 D_800A2C84[];
extern f32 D_800A2CA8[];

/**
 * JFG: the aiming camera (racer 0x568 states 5 and 11): the zone track's blend (unk10[2]) eases to 1 and picks a
 * camera record between record 0 and record 2 (state 5) or record 1; the eye is the record's offset turned by the
 * player's angles, pitched with the aim (0x1E2, less for weapon 7), or the override position for character 2 with
 * weapon 7; a hit between the eye and the target pulls the target in; the camera then eases to it.
 * The tilt worked out from the aim (as player_camera_eye_place does) is never used: IDO keeps only its two compare
 * branches, and its two 3640.8882f literals (0x45638E36; IDO turns 3640.8884f into the next float up) stay in the
 * .rodata.
 */
void func_8002C118(u8 *obj, Racer *racer, f32 updateRate) {
    UNUSED s32 pad;
    f32 target[3];
    f32 off[3];
    f32 pos[3];
    f32 cam[9];
    f32 tilt;
    f32 dx;
    f32 dy;
    f32 dz;
    s32 i;
    s16 angles[3];
    UNUSED s32 pad2;
    TrackHit2BAA0 hit;
    ZoneTrack *track;
    u8 *chr;

    chr = char_record_lookup(racer->player, racer->character);
    track = &D_800F6E58[racer->player & 3];
    racer->unk10A = 0;
    func_8002F450(racer->character, 1.0f);
    track->unk10[2] += (1.0f - track->unk10[2]) * (1.0f - func_80049BEC(0.98f, updateRate));
    track->unk10[3] = 0.0f;
    if (racer->unk568 == 5) {
        for (i = 0; i < 9; i++) {
            cam[i] = D_800A2C60[i] + track->unk10[2] * (D_800A2CA8[i] - D_800A2C60[i]);
        }
    } else {
        for (i = 0; i < 9; i++) {
            cam[i] = D_800A2C60[i] + track->unk10[2] * (D_800A2C84[i] - D_800A2C60[i]);
        }
    }
    *(f32 *) ((u8 *) cam_get_active_camera() + 0x2C) = track->unk10[2] * 8.0f + 52.0f;
    if ((racer->character & 3) == 2 && chr[0x70] == 7) {
        angles[0] = ((s16 *) obj)[0];
        angles[1] = -((s16 *) obj)[1] - racer->unk1E2;
        angles[2] = 0;
        angles[1] = -angles[1];
        off[0] = 0.0f;
        off[1] = 6.0f;
        off[2] = 16.0f;
        func_800496B0(1, angles, off, (u8 *) off);
        pos[0] = racer->overridePos[0];
        pos[1] = racer->overridePos[1];
        pos[2] = racer->overridePos[2];
    } else {
        angles[0] = ((s16 *) obj)[0];
        angles[1] = -((s16 *) obj)[1];
        angles[2] = 0;
        if (chr[0x70] != 7) {
            if (racer->unk1E2 > 0) {
                angles[1] -= (racer->unk1E2 * 0x120) >> 8;
            } else {
                angles[1] -= (racer->unk1E2 * 0x120) >> 8;
            }
        } else {
            angles[1] -= racer->unk1E2;
        }
        tilt = 0.0f;
        if (racer->unk1E2 > 0x38E) {
            tilt = (racer->unk1E2 - 0x38E) / 3640.8882f;
        }
        if (racer->unk1E2 < -0x38E) {
            tilt = (-0x38E - racer->unk1E2) / 3640.8882f;
        }
        if (tilt > 1.0f) {
            tilt = 1.0f;
        }
        off[0] = 0.0f;
        off[1] = 0.0f;
        off[2] = cam[3];
        angles[1] = -angles[1];
        func_800496B0(1, angles, off, (u8 *) off);
        func_800496B0(1, (s16 *) obj, cam, (u8 *) pos);
        pos[0] += *(f32 *) (obj + 0xC);
        pos[1] += *(f32 *) (obj + 0x10);
        pos[2] += *(f32 *) (obj + 0x14);
    }
    target[0] = off[0] + pos[0];
    target[1] = off[1] + pos[1];
    target[2] = off[2] + pos[2];
    if (func_80018808((s32) obj, pos, target, &hit, 0x2000, 0)) {
        dx = pos[0] - hit.pos[0];
        dy = pos[1] - hit.pos[1];
        dz = pos[2] - hit.pos[2];
        if (dx * dx + dy * dy + dz * dz > 1024.0f) {
            target[0] = hit.pos[0];
            target[1] = hit.pos[1];
            target[2] = hit.pos[2];
        } else {
            target[0] = 0.0f;
            target[1] = 0.0f;
            target[2] = 32.0f;
            func_800496B0(1, angles, target, (u8 *) target);
            target[0] += pos[0];
            target[1] += pos[1];
            target[2] += pos[2];
        }
    }
    tilt = 1.0f;
    if (racer->unk574) {
        tilt = 1.0f - func_80049BEC(0.875f, updateRate);
    }
    ((Transform2BAA0 *) D_800F6DC0)->rotation[0] =
        angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[0], 0x8000 - angles[0], tilt);
    ((Transform2BAA0 *) D_800F6DC0)->rotation[1] =
        angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[1], -angles[1], tilt);
    ((Transform2BAA0 *) D_800F6DC0)->rotation[2] = angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[2], angles[2], tilt);
    tilt = 1.0f;
    if (racer->unk574) {
        tilt = 1.0f - func_80049BEC(0.875f, updateRate);
    }
    ((Transform2BAA0 *) D_800F6DC0)->position[0] =
        ((Transform2BAA0 *) D_800F6DC0)->position[0] + (target[0] - ((Transform2BAA0 *) D_800F6DC0)->position[0]) * tilt;
    ((Transform2BAA0 *) D_800F6DC0)->position[1] =
        ((Transform2BAA0 *) D_800F6DC0)->position[1] + (target[1] - ((Transform2BAA0 *) D_800F6DC0)->position[1]) * tilt;
    ((Transform2BAA0 *) D_800F6DC0)->position[2] =
        ((Transform2BAA0 *) D_800F6DC0)->position[2] + (target[2] - ((Transform2BAA0 *) D_800F6DC0)->position[2]) * tilt;
}

void func_80042A74(ViewPoint *view, void *transform, s32 updateRate, s32 smooth);

void func_8002C908(u8 *obj, u8 *racer, f32 arg2) {
    D_800F6DC8.position[0] = *(f32 *) (obj + 0xC);
    D_800F6DC8.position[1] = *(f32 *) (obj + 0x10);
    D_800F6DC8.position[2] = *(f32 *) (obj + 0x14);
    D_800F6DC8.rotation[0] = *(s16 *) (obj + 0);
    D_800F6DC8.rotation[1] = *(s16 *) (obj + 2);
    D_800F6DC8.rotation[2] = *(s16 *) (obj + 4);
    D_800F6DC8.unk6 = 0;
    func_80042A74(&D_800F6DC8, D_800F6DC0, arg2, racer[0x574]);
}

s16 angle_lerp(s16 from, s16 to, f32 t);
f32 func_80049BEC(f32 rate, s32 updateRate);
/* The module trap called with floats in a2/a3; needs `func_80054530_ppfff = 0x80054530;` in undefined_syms.us.txt. */
void func_80054530_ppfff(u8 *arg0, u8 *arg1, f32 x, f32 y, f32 z);
void func_80054530();

/* The float stores through `D_800F6DC8.` and the angles through `view->` give the ROM's address-register use (IDO
   folds `view` back to %lo and keeps the address for the others); the angles share one `lui at` because
   D_800F6DC8 is defined in this file. */
/* JFG: player camera update: C buttons toggle the free view (0x3D); the camera module (racer 0x1FC/0x21C) is
 * given the object's position (and angles in the free view), and the camera eases to the result */
void func_8002C9A0(u8 *obj, u8 *racer, f32 updateRate) {
    f32 x;
    f32 y;
    f32 z;
    f32 t;
    s16 rx;
    s16 ry;
    s16 rz;
    ViewPoint *view;
    UNUSED s32 pad;

    if (gPlayerButtonsPressed & 0xF00) {
        ((Transform2BAA0 *) D_800F6DC0)->unk3D = (((Transform2BAA0 *) D_800F6DC0)->unk3D + 1) & 1;
    }
    view = &D_800F6DC8;
    view->position[0] = *(f32 *) (obj + 0xC);
    view->position[1] = *(f32 *) (obj + 0x10);
    D_800F6DC8.position[2] = *(f32 *) (obj + 0x14);
    D_800F6DC8.unk14 = 0.0f;
    D_800F6DC8.unk18 = 0.0f;
    D_800F6DC8.unk1C = -48.0f;
    if (((Transform2BAA0 *) D_800F6DC0)->unk3D) {
        view->rotation[0] = *(s16 *) (obj + 0);
        view->rotation[1] = *(s16 *) (obj + 2);
        view->rotation[2] = *(s16 *) (obj + 4);
        view->unk6 = 0;
    } else {
        view->unk6 = 2;
    }
    func_80054530_ppfff(racer + 0x1FC, racer + 0x21C, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10),
                        *(f32 *) (obj + 0x14));
    func_80054530(racer + 0x1FC, racer + 0x21C, view, &x, &y, &z, &rx, &ry, &rz);
    t = 1.0f;
    if (racer[0x574]) {
        t = 1.0f - func_80049BEC(0.875f, updateRate);
    }
    ((Transform2BAA0 *) D_800F6DC0)->rotation[0] = angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[0], rx, t);
    ((Transform2BAA0 *) D_800F6DC0)->rotation[1] = angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[1], ry, t);
    ((Transform2BAA0 *) D_800F6DC0)->rotation[2] = angle_lerp(((Transform2BAA0 *) D_800F6DC0)->rotation[2], rz, t);
    t = 1.0f;
    if (racer[0x574]) {
        t = 1.0f - func_80049BEC(0.875f, updateRate);
    }
    ((Transform2BAA0 *) D_800F6DC0)->position[0] += (x - ((Transform2BAA0 *) D_800F6DC0)->position[0]) * t;
    ((Transform2BAA0 *) D_800F6DC0)->position[1] += (y - ((Transform2BAA0 *) D_800F6DC0)->position[1]) * t;
    ((Transform2BAA0 *) D_800F6DC0)->position[2] += (z - ((Transform2BAA0 *) D_800F6DC0)->position[2]) * t;
}

s32 func_8001A218(f32 x, f32 z, f32 bottom, f32 top, f32 radius, s32 arg5, s32 arg6, f32 ***heights);

/* JFG: move pos to where the track stops the way from `from` (passing through objects 0x30/0x31 once), then out
   of the floors and ceilings around it; on a clear way also not below its starting height. The int copies of x
   and z are unused (the target keeps only their rounding-mode switches). The last loop compares each floor with
   the start height and does nothing with the result, as m053's sibling of this function (func_m053_028DC) does;
   that test is what gives the ROM's strength-reduced loop. */
void func_8002CC70(f32 *from, f32 *pos, UNUSED f32 arg2) {
    f32 **p;
    TrackHit2BAA0 hit;
    s32 i;
    s32 done;
    s32 mode;
    s32 x;
    s32 z;
    s32 n;
    f32 yOrig;
    f32 start[3];
    f32 lo;
    f32 hi;
    f32 **heights;

    start[0] = from[0];
    mode = 1;
    start[1] = from[1];
    done = FALSE;
    start[2] = from[2];
    yOrig = pos[1];
    do {
        if (func_80018808(0, start, pos, &hit, 0, 0) == 0) {
            done = TRUE;
        } else if (mode != 2 && hit.obj != NULL && (hit.obj->behaviorId == 0x30 || hit.obj->behaviorId == 0x31)) {
            mode = 2;
            start[0] = hit.pos[0];
            start[1] = hit.pos[1];
            start[2] = hit.pos[2];
            pos[1] = hit.pos[1];
        } else {
            mode = 3;
            pos[0] = hit.pos[0];
            done = TRUE;
            pos[1] = hit.pos[1];
            pos[2] = hit.pos[2];
        }
    } while (!done);
    x = (f64) pos[0];
    z = (f64) pos[2];
    if (x) {}
    if (z) {}
    n = func_8001A218(pos[0], pos[2], -32000.0f, 32000.0f, 16.0f, 0xC00, 1, &heights);
    while (n--) {
        hi = *heights[n] + 1.0f;
        lo = *heights[n] - 16.0f;
        if (lo < pos[1] && pos[1] < hi) {
            pos[1] = lo;
        }
    }
    n = func_8001A218(pos[0], pos[2], -32000.0f, 32000.0f, 16.0f, 0xC00, 0, &heights);
    while (n--) {
        hi = *heights[n] + 16.0f;
        lo = *heights[n] - 1.0f;
        if (lo < pos[1] && pos[1] < hi) {
            pos[1] = hi;
        }
    }
    if (mode == 1) {
        n = func_8001A218(pos[0], pos[2], -32000.0f, 32000.0f, 16.0f, 0xC00, 0, &heights);
        if (n != 0) {
            done = FALSE;
            for (i = 0; i < n && !done; i++) {
                if (*heights[i] < from[1]) {}
            }
        }
        if (pos[1] < yOrig) {
            pos[1] = yOrig;
        }
    }
}

u8 options_player_toggle_get(s32 player);
u8 func_800446E4(void);
void func_8002CC70(f32 *from, f32 *pos, f32 arg2);
void player_zone_offset_update(s32 player, f32 *z, f32 *x, s32 *hasPos, f32 *pos, s32 *keep, s32 ease, s32 updateRate);
s32 move_object(u8 *obj, f32 xPos, f32 yPos, f32 zPos);
extern f32 D_800A2CCC[];
extern f32 D_800A2CF0[]; /* the fifth and sixth camera records */
extern f32 D_800A2D14[];

/**
 * JFG: the player's normal camera (the last case of player_camera_update).
 * - Buttons 1 and 2 turn it around the player (racer 0x10A, +-0x2000); the turn eases back while the player moves,
 *   while button 0x10 is held or during the aim lock.
 * - The zone track's blends ease by the player's state: [1] a scale by state 0x568, [2] the aim lock, [3] racer 0x14A,
 *   [4] racer 0x19E, [6] racer 0x1FB; they mix the six 9-float camera records (0x800A2C60...) into `cam`: a target
 *   offset (0..2), the distance behind (3), the height (4) and four ease rates (5..8).
 * - The camera's yaw (racer 0x104) eases to behind the player (plus the turn), or stays on the line from the player
 *   to the camera while nothing drives it; the eye is put `back` behind and `up` above the player (with the zone's
 *   offsets, or at the zone's fixed position), then kept clear of the level (one camera) or on the nearer of the
 *   floors around it (two cameras), and the camera eases to it.
 * - The camera then turns to look at the target offset, shifted sideways (racer 0x118) while the player is not
 *   turning and lowered towards racer 0x57C by blend [5]; closer than 32 units it is moved away from the player.
 */
void func_8002CF6C(u8 *obj, Racer *racer, f32 updateRate) {
    s32 rate;
    s32 i;
    s32 apart;
    s32 hasPos;
    s32 held;
    s32 lock;
    s32 keep;
    s32 n;
    s16 angle;
    s16 turned;
    f32 edge;
    f32 wide;
    f32 dist;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 back;
    f32 up;
    f32 t;
    f32 t2;
    f32 off[3];
    f32 pos[3];
    f32 cam[9];
    f32 ease; /* an ease rate; a floor's height in the two-camera part */
    f32 above;
    f32 below;
    s16 yaw;
    s16 pitch;
    UNUSED s32 pad;
    f32 **heights;
    ZoneTrack *track;

    /* First in the source: the compiler lays out its temporary words in the order the expressions first appear, and
       this conversion's word comes before the one the state read below takes. (The code for it is still emitted
       after the button block.) */
    rate = updateRate;
    if (racer->unk568 == 2 && (racer->velX < -0.5f || 0.5f < racer->velX)) {
        racer->unk10C = 1;
    } else if (racer->velX < -0.75f || 0.75f < racer->velX) {
        racer->unk10C = 1;
    }
    turned = 0;
    held = gPlayerButtonsHeld & 0x10;
    lock = racer->flags.aimLock;
    if (options_player_toggle_get(racer->player)) {
        lock = 0;
    }
    if (lock != 0 || held != 0) {
        racer->unk10C = 1;
    } else if (gPlayerButtonsHeld & 1) {
        racer->unk10A -= rate << 8;
        turned = 1;
        racer->unk10C = 0;
    } else if (gPlayerButtonsHeld & 2) {
        racer->unk10A += rate << 8;
        turned = 1;
        racer->unk10C = 0;
    }
    if (racer->unk10A > 0x2000) {
        racer->unk10A = 0x2000;
    }
    if (racer->unk10A < -0x2000) {
        racer->unk10A = -0x2000;
    }
    if (racer->unk10C) {
        if (held != 0) {
            racer->unk10A *= 0.8f;
        } else {
            racer->unk10A *= 0.95f;
        }
        if (racer->unk10A > -0x200 && racer->unk10A < 0x200) {
            racer->unk10A = 0;
        }
    }
    track = &D_800F6E58[racer->player & 3];
    if (racer->pose[5] & racer->unk532) {
        track->unk10[5] = 1.0f;
    }
    t = 1.0f;
    t2 = 1.0f;
    if (racer->unk568 == 2 || racer->unk568 == 10) {
        track->unk10[1] = track->unk10[1] + (0.35f - track->unk10[1]) * (1.0f - func_80049BEC(0.95f, rate));
    } else if (racer->unk568 == 1 || (racer->unk568 == 2 && racer->character != 2)) {
        track->unk10[1] = track->unk10[1] + (0.6f - track->unk10[1]) * (1.0f - func_80049BEC(0.95f, rate));
    } else {
        track->unk10[1] = track->unk10[1] + (1.0f - track->unk10[1]) * (1.0f - func_80049BEC(0.875f, rate));
    }
    if (racer->unk574) {
        t = 1.0f - func_80049BEC(0.98f, rate);
    }
    if (lock == 0 || racer->unk568 == 6 || racer->unk568 == 7 || racer->unk568 == 8) {
        track->unk10[2] += (0.0f - track->unk10[2]) * t;
        if (track->unk10[2] < 0.05f) {
            track->unk10[2] = 0.0f;
        }
    } else {
        track->unk10[2] += (1.0f - track->unk10[2]) * t;
    }
    if (racer->unk14A == 0) {
        track->unk10[3] = track->unk10[3] + (0.0f - track->unk10[3]) * (1.0f - func_80049BEC(0.875f, rate));
        if (track->unk10[3] < 0.01f) {
            track->unk10[3] = 0.0f;
        }
    } else {
        track->unk10[3] = track->unk10[3] + (1.0f - track->unk10[3]) * (1.0f - func_80049BEC(0.95f, rate));
    }
    if (racer->unk19E == 0) {
        track->unk10[4] = track->unk10[4] + (0.0f - track->unk10[4]) * (1.0f - func_80049BEC(0.97f, rate));
        if (track->unk10[4] < 0.01f) {
            track->unk10[4] = 0.0f;
        }
    } else {
        track->unk10[4] = track->unk10[4] + (1.0f - track->unk10[4]) * (1.0f - func_80049BEC(0.98f, rate));
    }
    if (racer->unk1FB == 0) {
        track->unk10[6] = track->unk10[6] + (0.0f - track->unk10[6]) * (1.0f - func_80049BEC(0.97f, rate));
        if (track->unk10[6] < 0.01f) {
            track->unk10[6] = 0.0f;
        }
    } else {
        track->unk10[6] = track->unk10[6] + (1.0f - track->unk10[6]) * (1.0f - func_80049BEC(0.98f, rate));
    }
    func_8002F450(racer->character, track->unk10[1]);
    *(f32 *) ((u8 *) cam_get_active_camera() + 0x2C) = (1.0f - track->unk10[3]) * track->unk10[2] * 8.0f + 52.0f;
    for (i = 0; i < 9; i++) {
        cam[i] = D_800A2C60[i];
    }
    if (0.0f != track->unk10[2]) {
        for (i = 0; i < 9; i++) {
            cam[i] += (D_800A2C84[i] - cam[i]) * track->unk10[2];
        }
    }
    if (0.0f != track->unk10[3]) {
        for (i = 0; i < 9; i++) {
            cam[i] += (D_800A2CCC[i] - cam[i]) * track->unk10[3];
        }
    }
    if (0.0f != track->unk10[4]) {
        for (i = 0; i < 9; i++) {
            cam[i] += (D_800A2CF0[i] - cam[i]) * track->unk10[4];
        }
    }
    if (0.0f != track->unk10[6]) {
        for (i = 0; i < 9; i++) {
            cam[i] += (D_800A2D14[i] - cam[i]) * track->unk10[6];
        }
    }
    dx = PLAYERCAM->position[0] - *(f32 *) (obj + 0xC);
    dz = PLAYERCAM->position[2] - *(f32 *) (obj + 0x14);
    dist = sqrtf(dx * dx + dz * dz);
    if (240.0f < dist) {
        edge = 1.0f;
        wide = 1.0f;
    } else if (220.0f < dist) {
        edge = 1.0f;
        wide = (dist - 220.0f) / 20.0f;
    } else if (200.0f < dist) {
        edge = (dist - 200.0f) / 20.0f;
        wide = 0.0f;
    } else if (115.0f < dist) {
        edge = 0.0f;
        wide = 0.0f;
    } else if (85.0f < dist) {
        edge = (dist - 115.0f) / -30.0f;
        wide = 0.0f;
    } else {
        edge = 1.0f;
        wide = 0.0f;
    }
    racer->unk110 += (edge - racer->unk110) * (1.0f - func_80049BEC(0.75f, rate));
    racer->unk114 += (wide - racer->unk114) * (1.0f - func_80049BEC(0.75f, rate));
    up = cam[4];
    back = cam[3];
    player_zone_offset_update(racer->player, &back, &up, &hasPos, pos, &keep, racer->unk574, rate);
    if (racer->squashTimer) {
        pos[0] = PLAYERCAM->position[0];
        pos[1] = PLAYERCAM->position[1];
        pos[2] = PLAYERCAM->position[2];
        hasPos = 1;
    }
    if (held != 0 || lock != 0 || !racer->unk574 || 0.05f < racer->unk114 || 0.0f != track->unk10[3] ||
        racer->unk568 == 6 || racer->unk568 == 7 || racer->unk568 == 8 || racer->unk568 == 12 ||
        ((racer->unk10A != 0 || turned != 0) && keep != 0 && !racer->unk10C)) {
        if (held != 0 && lock == 0) {
            ease = 0.125f;
        } else {
            ease = cam[5];
        }
        if (racer->unk574) {
            t = 1.0f - func_80049BEC(1.0f - ease, rate);
        }
        if ((racer->character & 3) == 3) {
            angle = 0x8000 - racer->unk128;
        } else {
            angle = 0x8000 - *(s16 *) obj;
        }
        if (keep != 0) {
            angle += racer->unk10A;
        }
        racer->unk104 = angle_lerp(racer->unk104, angle, t);
    } else {
        racer->unk104 = 0x8000 - func_80049C84(dx, dz);
    }
    if (hasPos == 0) {
        if (0.0f != track->unk10[2] || (turned != 0 && keep != 0)) {
            up += (cam[4] - up) * track->unk10[2];
            back = cam[3];
        } else {
            ease = func_80049BEC(1.0f - racer->unk110, rate);
            dist += (cam[3] - dist) * (1.0f - ease);
            back = track->unk10[0] * dist;
        }
        pos[0] = *(f32 *) (obj + 0xC) + func_80049C34(racer->unk104) * back;
        pos[1] = *(f32 *) (obj + 0x10) + up;
        pos[2] = *(f32 *) (obj + 0x14) - func_80049C30(racer->unk104) * back;
    }
    if (racer->unk568 == 8 || (racer->unk568 == 3 && 0.0f == track->unk10[2])) {
        if (racer->unk57C < *(f32 *) (obj + 0x10)) {
            pos[1] += racer->unk57C - *(f32 *) (obj + 0x10);
        }
    }
    PLAYERCAM->unk49 = func_800446E4() + 1;
    if (PLAYERCAM->unk49 == 1 && hasPos == 0) {
        off[0] = 0.0f;
        off[2] = 0.0f;
        off[1] = 40.0f;
        func_800496B0(1, (s16 *) obj, off, (u8 *) off);
        off[0] += *(f32 *) (obj + 0xC);
        off[1] += *(f32 *) (obj + 0x10);
        off[2] += *(f32 *) (obj + 0x14);
        if (racer->unk568 == 8 || racer->unk568 == 6 || racer->unk568 == 7) {
            off[1] += 60.0f;
        } else if (racer->unk1FB) {
            off[1] = *(f32 *) (obj + 0x10);
        }
        func_8002CC70(off, pos, up);
    } else if (PLAYERCAM->unk49 == 2 && hasPos == 0) {
        apart = 0;
        n = func_8001A218(pos[0], pos[2], -32000.0f, 32000.0f, 16.0f, 0xC00, 0, &heights);
        if (n > 0) {
            above = 32767.0f;
            for (i = 0; i < n - 1 && pos[1] < *heights[i]; i++) {}
            if (i > 0) {
                above = pos[1] - *heights[i];
                if (above < 0.0f) {
                    above = -above;
                }
                i--;
            }
            below = pos[1] - *heights[i];
            if (below < 0.0f) {
                below = -below;
            }
            if (below < above) {
                if (128.0f < below) {
                    apart = 1;
                }
                pos[1] = *heights[i] + up;
            } else {
                if (128.0f < above) {
                    apart = 1;
                }
                pos[1] = *heights[i + 1] + up; /* the floor above (the ROM reads it even when there is none) */
            }
        }
        if (racer->unk574) {
            t = 1.0f - func_80049BEC(0.95f, rate);
        }
        if (apart != 0) {
            track->unk10[0] += (0.15f - track->unk10[0]) * t;
        } else {
            track->unk10[0] += (1.0f - track->unk10[0]) * t;
        }
    }
    ease = cam[8];
    if (racer->unk574) {
        t = 1.0f - func_80049BEC(1.0f - ease, rate);
    }
    PLAYERCAM->position[0] = PLAYERCAM->position[0] + (pos[0] - PLAYERCAM->position[0]) * t;
    PLAYERCAM->position[1] = PLAYERCAM->position[1] + (pos[1] - PLAYERCAM->position[1]) * t;
    PLAYERCAM->position[2] = PLAYERCAM->position[2] + (pos[2] - PLAYERCAM->position[2]) * t;
    PLAYERCAM->prevPosition[0] = PLAYERCAM->position[0];
    PLAYERCAM->prevPosition[1] = PLAYERCAM->position[1];
    PLAYERCAM->prevPosition[2] = PLAYERCAM->position[2];
    yaw = racer->unk11C;
    angle = yaw - racer->unk106;
    if (angle < 0) {
        angle = -angle;
    }
    if (racer->unk108) {
        if (angle < 0x500) {
            racer->unk109--;
        } else {
            racer->unk109 = 5;
        }
        if (racer->unk109 == 0) {
            racer->unk108 = 0;
        }
    } else {
        if (angle > 0x680) {
            racer->unk109--;
        } else {
            racer->unk109 = 5;
        }
        if (racer->unk109 == 0) {
            racer->unk108 = 1;
        }
    }
    racer->unk106 = yaw;
    if (racer->unk108 || lock != 0 || racer->unk568 == 10) {
        if (racer->unk574) {
            t = 1.0f - func_80049BEC(0.75f, rate);
        }
        racer->unk118 *= t;
    } else {
        if (racer->unk574) {
            t = 1.0f - func_80049BEC(0.995f, rate);
        }
        if (racer->unk569) {
            racer->unk118 += (50.0f - racer->unk118) * t;
        } else {
            racer->unk118 += (-50.0f - racer->unk118) * t;
        }
    }
    dx = PLAYERCAM->position[0] - *(f32 *) (obj + 0xC);
    dz = PLAYERCAM->position[2] - *(f32 *) (obj + 0x14);
    dist = sqrtf(dx * dx + dz * dz);
    if (dist < 90.0f) {
        edge = 0.0f;
    } else if (dist < 140.0f) {
        edge = (dist - 90.0f) / 50.0f;
    } else {
        edge = 1.0f;
    }
    off[0] = cam[0];
    off[1] = cam[1];
    off[2] = cam[2] + racer->unk118 * edge;
    func_800496B0(1, (s16 *) obj, off, (u8 *) off);
    dx = PLAYERCAM->position[0] - (*(f32 *) (obj + 0xC) + off[0]);
    dy = PLAYERCAM->position[1] - (*(f32 *) (obj + 0x10) + off[1]);
    dz = PLAYERCAM->position[2] - (*(f32 *) (obj + 0x14) + off[2]);
    if (!(racer->pose[5] & racer->unk532) && 0.0f == track->unk10[3] && 0.0f == track->unk10[2] &&
        racer->unk568 != 4 && racer->unk57C < *(f32 *) (obj + 0x10) &&
        *(f32 *) (obj + 0x10) - racer->unk57C < 108.0f) {
        track->unk10[5] += (1.0f - track->unk10[5]) * (1.0f - func_80049BEC(0.95f, rate));
    } else {
        track->unk10[5] *= func_80049BEC(0.95f, rate);
    }
    dy += (*(f32 *) (obj + 0x10) - racer->unk57C) * track->unk10[5];
    yaw = 0x8000 - func_80049C84(dx, dz);
    pitch = func_80049C84(dy, sqrtf(dx * dx + dz * dz));
    ease = cam[6];
    if (racer->unk574) {
        t = 1.0f - func_80049BEC(1.0f - ease, rate);
        ease = cam[7];
        t2 = 1.0f - func_80049BEC(1.0f - ease, rate);
    }
    PLAYERCAM->rotation[0] = angle_lerp(PLAYERCAM->rotation[0], yaw, t);
    PLAYERCAM->rotation[1] = angle_lerp(PLAYERCAM->rotation[1], pitch, t2);
    PLAYERCAM->rotation[2] = angle_lerp(PLAYERCAM->rotation[2], 0, t);
    dx = *(f32 *) (obj + 0xC) - PLAYERCAM->position[0];
    dz = *(f32 *) (obj + 0x14) - PLAYERCAM->position[2];
    back = dx * dx + dz * dz;
    sqrtf(back);
    if (back < 1024.0f) {
        if (back != 0.0f) {
            back = 32.0f / sqrtf(back) - 1.0f;
            dx *= back;
            dz *= back;
        }
        move_object(obj, dx, 0.0f, dz);
    }
}

/* JFG: an overhead player camera: buttons 8/4 lower/raise the height level at 0x3D (0..80), the camera follows the
   object's x and z and eases its y towards 512 * (level + 40) / 40 above the object, looking straight down. */
void player_camera_overhead_update(u8 *obj, UNUSED s32 arg1, f32 updateRate) {
    f32 target;
    s32 i;
    s32 n;

    if (gPlayerButtonsHeld & 8) {
        PLAYERCAM->unk3D -= (s32) updateRate;
        if (PLAYERCAM->unk3D > 80) {
            PLAYERCAM->unk3D = 0;
        }
    }
    n = updateRate;
    if (gPlayerButtonsHeld & 4) {
        PLAYERCAM->unk3D += n;
        if (PLAYERCAM->unk3D > 80) {
            PLAYERCAM->unk3D = 80;
        }
    }
    target = *(f32 *) (obj + 0x10) + 512.0f * (PLAYERCAM->unk3D + 40) * 0.025f;
    PLAYERCAM->position[0] = *(f32 *) (obj + 0xC);
    for (i = n; i > 0; i--) {
        PLAYERCAM->position[1] += (target - PLAYERCAM->position[1]) * 0.1f;
    }
    PLAYERCAM->position[2] = *(f32 *) (obj + 0x14);
    PLAYERCAM->rotation[0] = 0;
    PLAYERCAM->rotation[1] = 0x4000;
    PLAYERCAM->rotation[2] = 0;
}

void *cam_get_active_camera(void);
void player_camera_update(u8 *obj, Racer *racer, f32 rate);

/* JFG: set up the player camera behind obj: angles 0, distances 48/150/40, height obj + 80, white, then clear the
 * player's zone track and run the camera update eight times to settle it */
void player_camera_setup(u8 *obj, Racer *racer) {
    s32 i;

    D_800F6DC0 = cam_get_active_camera();
    ((Transform2BAA0 *) D_800F6DC0)->rotation[2] = 0;
    ((Transform2BAA0 *) D_800F6DC0)->rotation[1] = 0;
    ((Transform2BAA0 *) D_800F6DC0)->rotation[0] = 0;
    ((Transform2BAA0 *) D_800F6DC0)->unk28 = 48.0f;
    ((Transform2BAA0 *) D_800F6DC0)->unk3D = 0;
    ((Transform2BAA0 *) D_800F6DC0)->colour[0] = 0xFF;
    ((Transform2BAA0 *) D_800F6DC0)->colour[1] = 0xFF;
    ((Transform2BAA0 *) D_800F6DC0)->colour[2] = 0xFF;
    ((Transform2BAA0 *) D_800F6DC0)->colour[3] = 0xFF;
    ((Transform2BAA0 *) D_800F6DC0)->unk40 = 0.0f;
    ((Transform2BAA0 *) D_800F6DC0)->unk24 = 150.0f;
    ((Transform2BAA0 *) D_800F6DC0)->unk28 = 40.0f;
    ((Transform2BAA0 *) D_800F6DC0)->position[1] = *(f32 *) (obj + 0x10) + 80.0f;
    ((Transform2BAA0 *) D_800F6DC0)->prevPosition[0] = ((Transform2BAA0 *) D_800F6DC0)->position[0];
    ((Transform2BAA0 *) D_800F6DC0)->prevPosition[1] = ((Transform2BAA0 *) D_800F6DC0)->position[1];
    ((Transform2BAA0 *) D_800F6DC0)->prevPosition[2] = ((Transform2BAA0 *) D_800F6DC0)->position[2];
    ((Transform2BAA0 *) D_800F6DC0)->unk49 = 1;
    if (racer->player >= 0 && racer->player < 4) {
        D_800F6E58[racer->player].obj = NULL;
        D_800F6E58[racer->player].offsetX = 0.0f;
        D_800F6E58[racer->player].offsetZ = 0.0f;
        D_800F6E58[racer->player].unk10[0] = 1.0f;
        D_800F6E58[racer->player].unk10[1] = 1.0f;
        D_800F6E58[racer->player].unk10[2] = 0.0f;
        D_800F6E58[racer->player].unk10[3] = 0.0f;
        D_800F6E58[racer->player].unk10[4] = 0.0f;
        D_800F6E58[racer->player].unk10[5] = 1.0f;
        D_800F6E58[racer->player].unk10[6] = 0.0f;
    }
    racer->unk574 = 0;
    for (i = 0; i < 8; i++) {
        player_camera_update(obj, racer, 1.0f);
    }
    racer->unk574 = 1;
}

/* Adds a zone object to the list of up to 24 (0x8002F014). */
void zone_list_add(s32 obj) {
    if (D_800A2D38 < 24) {
        D_800F6DF8[D_800A2D38] = obj;
        D_800A2D38++;
    }
}

/* Removes a zone object from the list (0x8002F04C). */
void zone_list_remove(s32 obj) {
    s32 i;
    s32 found;

    i = 0;
    found = -1;
    for (; i < D_800A2D38; i++) {
        if (obj == D_800F6DF8[i]) {
            found = i;
        }
    }
    if (found != -1) {
        for (i = found; i < D_800A2D38 - 1; i++) {
            D_800F6DF8[i] = D_800F6DF8[i + 1];
        }
        D_800A2D38--;
    }
}

/* JFG: for a player at (x, y, z): leaves its current zone object when outside its exit circle (or height range),
 * then if it has none, takes the last listed zone object whose entry circle (and height range) contains it. */
void player_zone_track_update(s32 player, f32 x, f32 y, f32 z) {
    ZoneTrack *track;
    u8 *obj;
    TrackZone *zone;
    s32 i;
    f32 dx;
    f32 dz;
    f32 r;
    u8 *o;
    s32 *entry;

    if (player < 0 || player >= 4) {
        return;
    }
    track = &D_800F6E58[player];
    obj = track->obj;
    if (obj != NULL && (zone = track->zone) != NULL) {
        r = zone->exitRadius;
        r *= r;
        dx = *(f32 *) (obj + 0xC) - x;
        dz = *(f32 *) (obj + 0x14) - z;
        if (r < dx * dx + dz * dz) {
            track->obj = NULL;
            obj = NULL;
        } else if (zone->flags & 0x8000) {
            if (y < zone->exitBottom || zone->exitTop < y) {
                track->obj = NULL;
                obj = NULL;
            }
        }
    }
    if (obj == NULL) {
        for (i = 0; i < D_800A2D38; i++) {
            entry = &D_800F6DF8[i];
            o = (u8 *) *entry;
            zone = *(TrackZone **) (o + 0x68);
            r = zone->enterRadius;
            r *= r;
            dx = *(f32 *) (o + 0xC) - x;
            dz = *(f32 *) (o + 0x14) - z;
            if (dx * dx + dz * dz < r) {
                track->obj = o;
                track->zone = zone;
                if (zone->flags & 0x4000) {
                    if (y < zone->enterBottom || zone->enterTop < y) {
                        track->obj = NULL;
                    }
                }
            }
        }
    }
}

f32 func_80049BEC(f32 rate, s32 updateRate);

/* JFG: eases the player's zone offset towards its current zone's (x/z offsets by flags 1/2), adds it to *x and
 * *z; flag 4 gives a fixed position, flag 8 clear clears *keep */
void player_zone_offset_update(s32 player, f32 *z, f32 *x, s32 *hasPos, f32 *pos, s32 *keep, s32 ease, s32 updateRate) {
    UNUSED s32 pad;
    f32 offsetX;
    f32 offsetZ;
    ZoneTrack *track;
    TrackZone *zone;
    f32 t;

    *hasPos = 0;
    *keep = 1;
    if (player >= 0 && player < 4) {
        track = &D_800F6E58[player];
        offsetX = 0.0f;
        offsetZ = 0.0f;
        if (track->obj != NULL && (zone = track->zone) != NULL) {
            if (zone->flags & 1) {
                offsetX += zone->offsetX;
            }
            if (zone->flags & 2) {
                offsetZ += zone->offsetZ;
            }
            if (zone->flags & 4) {
                *hasPos = 1;
                pos[0] = zone->pos[0];
                pos[1] = zone->pos[1];
                pos[2] = zone->pos[2];
            }
            if (!(zone->flags & 8)) {
                *keep = 0;
            }
        }
        t = 1.0f;
        if (ease) {
            t = 1.0f - func_80049BEC(0.9f, updateRate);
        }
        track->offsetX += (offsetX - track->offsetX) * t;
        track->offsetZ += (offsetZ - track->offsetZ) * t;
        *x += track->offsetX;
        *z += track->offsetZ;
    }
}

extern f32 D_800A2BE0[4];
extern f32 D_800A2BF0[4];
extern f32 D_800A2C00[4];
extern f32 D_800A2C10[4];
extern f32 D_800A2C20[4];
extern f32 D_800A2C30[4];
extern f32 D_800A2C50[4];
extern f32 D_800A2C60[];
extern f32 D_800A2C84[];
extern f32 D_800A2CAC;
extern f32 D_800A2CCC[];

void func_8002F450(s32 index, f32 scale) {
    index &= 3;
    D_800A2C60[1] = D_800A2C20[index] * scale;
    D_800A2C84[1] = D_800A2C30[index] * scale;
    D_800A2CCC[1] = D_800A2C50[index] * scale;
    D_800A2C60[4] = D_800A2BE0[index] * scale;
    D_800A2C84[4] = D_800A2BF0[index] * scale;
    D_800A2CAC = D_800A2C00[index] * scale;
    D_800A2CCC[4] = D_800A2C10[index] * scale;
}

extern f32 D_800A2D40;
f32 func_80049BEC(f32 rate, s32 updateRate);

void func_8002F50C(UNUSED u8 *obj, u8 *arg1, s32 updateRate) {
    f32 target;
    f32 rate;
    u8 *racer;

    if (*(u8 **) (arg1 + 0x24) != NULL) {
        racer = *(u8 **) (*(u8 **) (arg1 + 0x24) + 0x68);
        if (racer[0x568] == 2 || racer[0x568] == 10) {
            target = 0.5f;
            rate = 0.95f;
        } else if (racer[0x568] == 1 || (racer[0x568] == 2 && (s8) racer[1] != 2)) {
            target = 0.75f;
            rate = 0.95f;
        } else {
            target = 1.0f;
            rate = 0.875f;
        }
        D_800A2D40 += (target - D_800A2D40) * (1.0f - func_80049BEC(rate, updateRate));
    }
}

typedef struct Flags94 {
    u8 unk7 : 1;
    u8 unk0 : 7;
} Flags94;

extern u8 D_800A4FC8;
void camera_point_around_player(u8 *obj, f32 *x, f32 *y, f32 *z, s32 arg4);
void ignore_bounds_check(void);
s32 move_object(u8 *obj, f32 xPos, f32 yPos, f32 zPos);
void obj_collision_spheres_init(u8 *obj, s32 arg1, s32 arg2, s32 arg3, s16 rx, s16 ry, s16 rz, f32 radius, f32 radius2,
                   f32 arg9, f32 arg10, u16 argB);

void func_8002F5F0(u8 *obj, u8 *arg1) {
    f32 *state = *(f32 **) (obj + 0x68);

    *(s32 *) (state + 9) = *(s32 *) (arg1 + 0xC);
    D_800A2D40 = 1.0f;
    camera_point_around_player(obj, &state[0], &state[1], &state[2], 0);
    ignore_bounds_check();
    move_object(obj, state[0] - *(f32 *) (obj + 0xC), state[1] - *(f32 *) (obj + 0x10),
                state[2] - *(f32 *) (obj + 0x14));
    *(s16 *) (state + 6) = 0;
    *(s16 *) ((u8 *) state + 0x1A) = 0;
    obj_collision_spheres_init(obj, -1, 1, 2, 0, 0, 0, 125.0f, 125.0f, 1.0f, 1.0f, 0x11);
    state[3] = *(f32 *) (obj + 0xC);
    state[4] = *(f32 *) (obj + 0x10);
    state[5] = *(f32 *) (obj + 0x14);
    state[0x48 / 4] = 0.0f;
    state[0x4C / 4] = 0.0f;
    ((Flags94 *) (state + 0x94 / 4))->unk7 = D_800A4FC8;
    *(s32 *) (obj + 0x88) = 1;
}

/* JFG: what func_800163FC reports for one collision point (0x28 bytes) */
typedef struct PointHit {
    /* 0x00 */ u8 * N64P obj; /* the object touched, if any */
    /* 0x04 */ f32 normal[3];
    /* 0x10 */ u8 pad10[0x20 - 0x10];
    /* 0x20 */ u32 surfaceFlags;
    /* 0x24 */ u8 surface;
    /* 0x25 */ u8 kind;
    /* 0x26 */ u8 unk26;
    /* 0x27 */ s8 unk27;
} PointHit;

/* JFG: the state block (0x68) of the object that hovers by a player and can be flown (func_8002F5F0 sets it up;
 * func_80031090's PlayerAim and line_aim_lock_test's AimLock are views of the same block) */
typedef struct PlayerCam2B {
    /* 0x00 */ f32 pos[3];  /* where it is, without the bobbing */
    /* 0x0C */ f32 prev[3]; /* and where it was */
    /* 0x18 */ s16 unk18;   /* the bobbing's phase */
    /* 0x1A */ s16 unk1A;
    /* 0x1C */ s16 unk1C;   /* the flight's time left (a beep at each ten, the flight ends at 0) */
    /* 0x1E */ s16 unk1E;   /* frames to the next step of unk1C (6 a step) */
    /* 0x20 */ s16 unk20;   /* frames spent sliding along a surface */
    /* 0x22 */ s16 unk22;   /* set on the frame it bounces off one */
    /* 0x24 */ u8 * N64P target;  /* the player object */
    /* 0x28 */ f32 dir[3];  /* the flight direction (unit) */
    /* 0x34 */ f32 speed;   /* and speed (up to 8) */
    /* 0x38 */ f32 unk38;   /* forward thrust (0..1) */
    /* 0x3C */ f32 unk3C;   /* backward thrust (0..1) */
    /* 0x40 */ f32 unk40;
    /* 0x44 */ f32 unk44;   /* the corona's brightness */
    /* 0x48 */ f32 cursorX;
    /* 0x4C */ f32 cursorY;
    /* 0x50 */ s32 unk50;
    /* 0x54 */ u8 * N64P unk54;
    /* 0x58 */ u8 * N64P unk58;
    /* 0x5C */ u8 pad5C[4];
    /* 0x60 */ s16 rot[3]; /* yaw, pitch, roll while flown */
    /* 0x66 */ s16 unk66;  /* yaw speed */
    /* 0x68 */ s16 unk68;  /* pitch speed */
    /* 0x6C */ f32 unk6C;  /* the bobbing's size, sideways and up */
    /* 0x70 */ f32 unk70;
    /* 0x74 */ struct ALSoundState * N64P unk74; /* the flight sounds' handles */
    /* 0x78 */ struct ALSoundState * N64P unk78;
    /* 0x7C */ struct ALSoundState * N64P unk7C;
    /* 0x80 */ struct ALSoundState * N64P unk80;
    /* 0x84 */ f32 unk84; /* their pitches and the scrape's volume */
    /* 0x88 */ f32 unk88;
    /* 0x8C */ f32 unk8C;
    /* 0x90 */ s16 unk90; /* 0 on the first frame, then counts up to 255 */
    /* 0x92 */ s16 unk92;
    /* 0x94 */ Flags94 flags; /* unk7: flown by the second controller (single player) */
    /* 0x96 */ s16 cmd[3];    /* three command words written each frame */
} PlayerCam2B;

struct PlayerAim;
extern u8 D_800A4FC4;
extern s32 D_800A3204;
u16 input_pressed(s32 player);
void player_input_latch(s32 player);
void player_input_lock_set(s32 arg0);
void *cam_get_active_camera(void);
void cam_shake_off(void);
void func_8004944C(s16 *rotation, f32 *vec); /* DKR: vec3f_rotate_py */
f32 func_80049C34(s32 angle);
s32 func_80049C84(f32 x, f32 z);
void func_8001CE10(s32 arg0, f32 *from, f32 *to, f32 *radius, s32 arg4, s32 arg5, s32 arg6);
s32 func_800163FC(u8 *obj, f32 *pos, f32 *prev, f32 *points, f32 *radii, f32 *offsets, u16 *flags, PointHit *hits,
                  s32 count, s32 *nearest, f32 *push);
void obj_spawn_particle(u8 *obj, s32 updateRate);
void func_80031090(u8 *obj, struct PlayerAim *aim, u8 keepFacing, s32 updateRate);
s16 *block_boundbox(s32 segmentID); /* x1, y1, z1, x2, y2, z2 */
void func_800319C0(u8 *obj, u8 *arg1, u8 *racer, s32 updateRate);
/* NOT PORTABLE: audio.c defines the pitch as a u32 that holds a float's bits; the ROM's callers pass an f32 in a1 */
void sound_pitch_set(struct ALSoundState *soundHandle, f32 pitch);
void sound_volume_set_relative(u16 soundID, struct ALSoundState *soundHandle, u8 volume);

#ifdef NON_MATCHING
/*
 * JFG: the per-frame update of the object that hovers by a player (state: PlayerCam2B).
 * - In a single-player game with the player's unk10D clear, the second controller's START switches flags.unk7;
 *   then (or while unk10D is odd) the input is latched for it.
 * - unk10D even: it eases to camera_point_around_player's point. unk10D odd: it is flown: the stick turns it
 *   (eased yaw/pitch speeds, roll into the turn), buttons 0x8000/0x4000 thrust forwards/backwards, the speed
 *   decays, and (unk10D == 1) the time left counts down with a beep at each ten; at 0 unk10D becomes 3.
 * - Flown, it is swept against the level (func_8001CE10/func_800163FC): against a point's surface (nearest >= 0)
 *   it leaves along the surface at full speed, fast and steep enough it bounces (and shakes the camera), otherwise
 *   it slides along the surface and throws particles. The corona goes ahead of it, brighter the longer it slides.
 * - Then the bobbing, the facing (func_80031090 when aimed, else the player's angles), the level segment, the
 *   three command words, func_800319C0, and the four flight sounds.
 * corona and cam are only set in the flown branch and only read in the later flown branch, as in the ROM.
 * The three float-to-u8 conversions (the corona's brightness and two volumes) stay in 0..255 in play.
 * NON_MATCHING: first body (written from the ROM; checked equal to it by simulation). The ROM's length (1626
 * words) and frame 0x120 (`box` holds the ROM's register-only word at 0x90; `dir` is block-scoped, as the ROM
 * spills &state->dir below the declared words; the countdown's old-value copy is written out in `last`, since
 * `i--` as a value costs a compiler temporary word; the stick values share `i`). The surface angle goes through
 * the s16 `tilt` (one code-generator temporary the ROM has) and the slide's cross products are written normal
 * first (the ROM spills both normals). Registers left: the float temporaries, `roll` (v1 in the ROM).
 */
void func_8002F728(u8 *obj, s32 updateRate) {
    PointHit hit;
    s32 nearest;
    PlayerCam2B *state;
    u8 *target;
    Racer *racer;
    u8 *corona;
    u8 *cam;
    f32 p[3];
    f32 vec[3];
    f32 push[3];
    f32 len;
    f32 t;
    f32 radius;
    f32 rate = updateRate;
    f32 accel;
    f32 x;
    f32 y;
    f32 z;
    f32 dot;
    f32 pitch;
    s16 *box;
    f32 hum;
    s32 ix;
    s32 iy;
    s32 iz;
    s32 segment;
    s32 roll;
    s32 last;
    s32 i;
    s32 old;
    s16 yaw;
    s16 tilt;
    u16 flags;
    u8 volume;
    f32 sine;

    state = *(PlayerCam2B **) (obj + 0x68);
    target = state->target;
    if (target == NULL) {
        return;
    }
    racer = *(Racer **) (target + 0x68);
    D_800F6DE8 = state->cmd;
    if (racer->unk10D == 0 && D_800A4FC4 == 0) {
        if (D_800A4FC8 == 0) {
            if (input_pressed(1) & 0x1000) {
                D_800A4FC8 = 1;
                state->flags.unk7 = 1;
            }
        } else if (input_pressed(1) & 0x1000) {
            D_800A4FC8 = 0;
            state->flags.unk7 = 0;
        }
    }
    if (state->flags.unk7) {
        player_input_latch(1);
    } else if (racer->unk10D & 1) {
        if (racer->unk10D != 1) {
            player_input_lock_set(1);
        }
        player_input_latch((*(Racer **) (state->target + 0x68))->player);
    }
    player_input_lock_set(0);
    state->unk18 += updateRate << 8;
    state->unk1A += updateRate * 0x4800;
    state->prev[0] = state->pos[0];
    state->prev[1] = state->pos[1];
    state->prev[2] = state->pos[2];
    if (!(racer->unk10D & 1)) {
        func_8002F50C(obj, (u8 *) state, updateRate);
        camera_point_around_player(obj, &p[0], &p[1], &p[2], updateRate);
        if (state->unk90 == 0) {
            t = 1.0f;
        } else {
            t = 1.0f - func_80049BEC(0.925f, updateRate);
        }
        state->pos[0] += (p[0] - state->pos[0]) * t;
        state->pos[1] += (p[1] - state->pos[1]) * t;
        state->pos[2] += (p[2] - state->pos[2]) * t;
        state->unk6C = 1.5f;
        state->unk70 = 3.0f;
        if (state->unk90 != 0) {
            *(s16 *) (obj + 6) &= ~0x400;
        }
    } else {
        *(s16 *) (obj + 6) |= 0x400;
        t = 1.0f - func_80049BEC(0.9f, updateRate);
        i = D_800F6DB4;
        if (i > 12) {
            if (i > 65) {
                i = 65;
            }
            i = 12 - i;
            i <<= 3;
        } else if (i < -12) {
            if (i < -65) {
                i = -65;
            }
            i += 12;
            i = -(i << 3);
        } else {
            i = 0;
        }
        state->unk66 += (s32) ((i - state->unk66) * t);
        if (i == 0 && state->unk66 > -18 && state->unk66 < 18) {
            state->unk66 = 0;
        }
        state->rot[0] += state->unk66 * updateRate;
        i = D_800F6DB8;
        if (i > 12) {
            if (i > 65) {
                i = 65;
            }
            i = (i - 12) * 6;
        } else if (i < -12) {
            if (i < -65) {
                i = -65;
            }
            i = (i + 12) * 6;
        } else {
            i = 0;
        }
        state->unk68 += (s32) ((i - state->unk68) * t);
        if (i == 0 && state->unk68 > -18 && state->unk68 < 18) {
            state->unk68 = 0;
        }
        state->rot[1] += state->unk68 * updateRate;
        if (state->rot[1] > 0x4000) {
            state->rot[1] = 0x4000;
        }
        if (state->rot[1] < -0x4000) {
            state->rot[1] = -0x4000;
        }
        if (racer->unk10D == 3) {
            state->rot[1] -= (state->rot[1] * updateRate) >> 3;
        }
        t = 1.0f - func_80049BEC(0.95f, updateRate);
        state->rot[2] = angle_lerp(state->rot[2], -state->unk66 * 20, t);
        *(s16 *) (obj + 4) = state->rot[2];
        *(s16 *) (obj + 2) = state->rot[1];
        *(s16 *) obj = state->rot[0];
        corona = racer->unk554;
        cam = cam_get_active_camera();
        cam_shake_off();
        /* the clamps are written with an int 1: IDO then keeps the 1.0f in one register for both, as the ROM */
        if (gPlayerButtonsHeld & 0x8000) {
            state->unk38 += updateRate * 0.02f;
            if (state->unk38 > 1) {
                state->unk38 = 1;
            }
        } else {
            state->unk38 = 0.0f;
        }
        if (gPlayerButtonsHeld & 0x4000) {
            state->unk3C += updateRate * 0.02f;
            if (state->unk3C > 1) {
                state->unk3C = 1;
            }
        } else {
            state->unk3C = 0.0f;
        }
        accel = (state->unk38 - state->unk3C) * rate;
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = accel;
        func_8004944C(state->rot, vec);
        if (accel != 0.0f) {
            f32 *dir = state->dir;

            state->dir[0] *= state->speed;
            state->dir[1] *= state->speed;
            state->dir[2] *= state->speed;
            p[0] = state->dir[0] + vec[0];
            p[1] = state->dir[1] + vec[1];
            p[2] = state->dir[2] + vec[2];
            t = 1.0f - func_80049BEC(0.8f, updateRate);
            dir[0] += (p[0] - dir[0]) * t;
            dir[1] += (p[1] - dir[1]) * t;
            dir[2] += (p[2] - dir[2]) * t;
            state->speed = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
            if (state->speed > 0.0f) {
                dir[0] /= state->speed;
                dir[1] /= state->speed;
                dir[2] /= state->speed;
                if (state->speed > 8.0f) {
                    state->speed = 8.0f;
                }
            }
        } else {
            t = func_80049BEC(0.98f, updateRate);
            state->speed *= t;
            if (state->speed < 0.1f) {
                state->speed = 0.0f;
            }
        }
        if (state->unk20 != 0) {
            if (state->speed > 2.0f) {
                state->speed -= 0.5f * updateRate;
                if (state->speed < 2.0f) {
                    state->speed = 2.0f;
                }
            }
        } else if (state->unk22 != 0) {
            state->speed *= 0.5f;
        }
        *(f32 *) (obj + 0x1C) = state->dir[0] * state->speed;
        *(f32 *) (obj + 0x20) = state->dir[1] * state->speed;
        *(f32 *) (obj + 0x24) = state->dir[2] * state->speed;
        state->pos[0] += *(f32 *) (obj + 0x1C) * rate;
        state->pos[1] += *(f32 *) (obj + 0x20) * rate;
        state->pos[2] += *(f32 *) (obj + 0x24) * rate;
        t = func_80049BEC(0.95f, updateRate);
        state->unk6C *= t;
        if (state->speed > 0.0f) {
            state->unk70 *= t;
        } else {
            state->unk70 += (3.0f - state->unk70) * (1.0f - t);
        }
        if (racer->unk10D == 1) {
            old = state->unk1C;
            i = updateRate;
            while (state->unk1C > 0 && (last = i, i--, last)) {
                D_800A3204++;
                state->unk1E--;
                if (state->unk1E <= 0) {
                    state->unk1E = 6;
                    state->unk1C--;
                }
            }
            if (state->unk1C < 0) {
                state->unk1C = 0;
            }
            if (state->unk1C <= 100) {
                for (i = 1; i < 11; i++) {
                    if (state->unk1C <= i * 10 && i * 10 < old) {
                        sound_play(i + 0x15F, NULL);
                        break;
                    }
                }
            }
        }
        if (racer->unk10D == 1 && state->unk1C == 0) {
            sound_play(0x15F, NULL);
            racer->unk10D = 3;
        }
    }
    if (state->unk90 == 0) {
        state->unk20 = 0;
        state->unk22 = 0;
        state->unk66 = 0;
        state->unk68 = 0;
        state->speed = 0.0f;
        state->unk38 = 0.0f;
        state->unk3C = 0.0f;
        state->dir[0] = 0.0f;
        state->dir[1] = 0.0f;
        state->dir[2] = 0.0f;
        state->prev[0] = state->pos[0];
        state->prev[1] = state->pos[1];
        state->prev[2] = state->pos[2];
        if (!(racer->unk10D & 1)) {
            *(s16 *) (obj + 6) &= ~0x400;
        }
    } else if (racer->unk10D & 1) {
        radius = *(f32 *) (*(u8 **) (*(u8 **) (obj + 0x40) + 0x50) + 0xC);
        flags = *(u8 *) (*(u8 **) (*(u8 **) (obj + 0x40) + 0x50) + 0x10);
        state->unk22 = 0;
        func_8001CE10(1, state->prev, state->pos, &radius, (s32) 0x8E002000, 0, 0);
        if (func_800163FC(obj, NULL, state->prev, state->pos, &radius, NULL, &flags, &hit, 1, &nearest, push)) {
            x = -state->dir[0];
            y = -state->dir[1];
            z = -state->dir[2];
            dot = x * hit.normal[0] + y * hit.normal[1] + z * hit.normal[2];
            if (nearest >= 0) {
                len = sqrtf(hit.normal[2] * hit.normal[2] + hit.normal[0] * hit.normal[0]);
                tilt = func_80049C84(hit.normal[1], len);
                x = hit.normal[0];
                y = func_80049C34((s16) (tilt - 0x4000));
                z = hit.normal[2];
                len = sqrtf(x * x + y * y + z * z);
                state->speed = 8.0f;
                state->dir[0] = x / len;
                state->dir[2] = z / len;
                state->dir[1] = y / len;
            } else if (state->unk20 == 0 && state->speed >= 2.0f && (dot < -0.2f || dot > 0.2f)) {
                state->dir[0] = hit.normal[0] * (dot + dot) - x;
                state->dir[1] = hit.normal[1] * (dot + dot) - y;
                state->dir[2] = hit.normal[2] * (dot + dot) - z;
                state->unk40 = state->speed * 2.5f;
                *(f32 *) (cam + 0x30) = hit.normal[0] * state->unk40;
                *(f32 *) (cam + 0x34) = hit.normal[1] * state->unk40;
                *(f32 *) (cam + 0x38) = hit.normal[2] * state->unk40;
                state->unk22 = 1;
            } else {
                p[0] = hit.normal[1] * state->dir[2] - hit.normal[2] * state->dir[1];
                p[1] = hit.normal[2] * state->dir[0] - hit.normal[0] * state->dir[2];
                p[2] = hit.normal[0] * state->dir[1] - hit.normal[1] * state->dir[0];
                state->dir[0] = p[1] * hit.normal[2] - hit.normal[1] * p[2];
                state->dir[1] = p[2] * hit.normal[0] - p[0] * hit.normal[2];
                state->dir[2] = p[0] * hit.normal[1] - p[1] * hit.normal[0];
                tilt = *(s16 *) (obj + 2);
                yaw = *(s16 *) obj;
                *(f32 *) (obj + 0xC) = state->pos[0] - hit.normal[0] * radius;
                *(f32 *) (obj + 0x10) = state->pos[1] - hit.normal[1] * radius;
                *(f32 *) (obj + 0x14) = state->pos[2] - hit.normal[2] * radius;
                *(s16 *) obj = func_80049C84(hit.normal[0], hit.normal[2]);
                len = sqrtf(hit.normal[2] * hit.normal[2] + hit.normal[0] * hit.normal[0]);
                *(s16 *) (obj + 2) = func_80049C84(len, hit.normal[1]);
                *(s32 *) (obj + 0x84) = 1;
                obj_spawn_particle(obj, updateRate);
                *(s16 *) (obj + 2) = tilt;
                *(s16 *) obj = yaw;
                state->unk20 += updateRate;
            }
        } else {
            state->unk20 = 0;
            state->unk22 = 0;
        }
        vec[0] = 0.0f;
        vec[1] = 0.0f;
        vec[2] = 1.0f;
        func_8004944C(state->rot, vec);
        *(f32 *) (corona + 0xC) = vec[0] + state->pos[0];
        *(f32 *) (corona + 0x10) = vec[1] + state->pos[1];
        *(f32 *) (corona + 0x14) = vec[2] + state->pos[2];
        x = state->unk20 * 4.0f;
        if (x > 200.0f) {
            x = 200.0f;
        }
        t = 1.0f - func_80049BEC(0.95f, updateRate);
        state->unk44 += (x - state->unk44) * t;
        corona[0x3B] = state->unk44;
    }
    state->unk90 += updateRate << 2;
    if (state->unk90 > 0xFF) {
        state->unk90 = 0xFF;
    }
    sine = func_80049C34(state->unk18 << 1);
    *(f32 *) (obj + 0xC) = sine * state->unk6C + state->pos[0];
    sine = func_80049C34(state->unk18);
    *(f32 *) (obj + 0x10) = sine * state->unk70 + state->pos[1];
    *(f32 *) (obj + 0x14) = state->pos[2];
    if (state->flags.unk7 || (racer->unk10D & 1)) {
        func_80031090(obj, (struct PlayerAim *) state, racer->unk10D, updateRate);
    } else {
        if (state->target != NULL) {
            if ((racer->character & 3) == 2 || racer->unk568 == 2) {
                roll = 0;
            } else {
                roll = *(s16 *) (state->target + 4);
            }
            t = 1.0f - func_80049BEC(0.9f, updateRate);
            *(s16 *) obj = angle_lerp(*(s16 *) obj, *(s16 *) state->target + 0x8000, t);
            *(s16 *) (obj + 2) = angle_lerp(*(s16 *) (obj + 2), -*(s16 *) (state->target + 2), t);
            *(s16 *) (obj + 4) = angle_lerp(*(s16 *) (obj + 4), roll, t);
        }
        state->rot[0] = *(s16 *) obj;
        state->rot[2] = 0;
        state->rot[1] = *(s16 *) (obj + 2);
    }
    ix = *(f32 *) (obj + 0xC);
    iy = *(f32 *) (obj + 0x10);
    iz = *(f32 *) (obj + 0x14);
    segment = *(s16 *) (obj + 0x2E);
    box = block_boundbox(segment);
    if (box == NULL || ix < box[0] || box[3] < ix || iy < box[1] || box[4] < iy || iz < box[2] || box[5] < iz) {
        segment = get_level_segment_index_from_position(ix, iy, iz);
    }
    if (segment != -1) {
        *(s16 *) (obj + 0x2E) = segment;
    }
    *D_800F6DE8 = 0x2008;
    D_800F6DE8++;
    *D_800F6DE8 = state->unk1A;
    D_800F6DE8++;
    *D_800F6DE8 = 0x1000;
    D_800F6DE8++;
    func_800319C0(obj, (u8 *) state, (u8 *) racer, updateRate);
    if (state->flags.unk7 || (racer->unk10D & 1)) {
        if (state->unk74 == NULL) {
            sound_play(0xF6, &state->unk74);
        }
        if (state->unk78 == NULL) {
            sound_play(0xF5, &state->unk78);
        }
        yaw = state->unk66;
        if (yaw < 0) {
            yaw = -yaw;
        }
        tilt = state->unk68;
        if (tilt < 0) {
            tilt = -tilt;
        }
        hum = state->speed * 0.125f * 0.2f;
        sine = func_80049C34(yaw * 45);
        y = func_80049C34(tilt * 45);
        pitch = 0.6f + sine * 0.1f + y * 0.1f + hum;
        t = 1.0f - func_80049BEC(0.8f, updateRate);
        state->unk84 += (0.6f + hum - state->unk84) * t;
        sound_pitch_set(state->unk74, state->unk84);
        t = 1.0f - func_80049BEC(0.8f, updateRate);
        state->unk88 += (pitch - state->unk88) * t;
        sound_pitch_set(state->unk78, state->unk88);
        if (state->unk22 != 0) {
            if (state->unk7C != NULL) {
                sound_stop(state->unk7C);
            }
            volume = state->speed * 15.875f;
            sound_play(0x137, &state->unk7C);
            sound_volume_set_relative(0x137, state->unk7C, volume);
        }
        x = state->unk20 * 4.233333f;
        if (x > 127.0f) {
            x = 127.0f;
        }
        t = 1.0f - func_80049BEC(0.9f, updateRate);
        state->unk8C += (x - state->unk8C) * t;
        volume = state->unk8C;
        if (volume != 0) {
            if (state->unk80 == NULL) {
                sound_play(0x138, &state->unk80);
            }
            sound_pitch_set(state->unk80, state->speed * 0.125f + 0.75f);
            sound_volume_set_relative(0x138, state->unk80, volume);
        } else if (state->unk80 != NULL) {
            sound_stop(state->unk80);
        }
    } else {
        if (state->unk74 != NULL) {
            sound_stop(state->unk74);
        }
        if (state->unk78 != NULL) {
            sound_stop(state->unk78);
        }
        if (state->unk7C != NULL) {
            sound_stop(state->unk7C);
        }
        if (state->unk80 != NULL) {
            sound_stop(state->unk80);
        }
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/2BAA0", func_8002F728);
#endif

typedef struct Spawn50 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ u8 unkA;
    /* 0x0B */ u8 unkB;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ u8 unk10;
    /* 0x11 */ u8 unk11;
    /* 0x12 */ u8 weapon;
    /* 0x13 */ s8 unk13;
    /* 0x14 */ f32 unk14;
    /* 0x18 */ s32 owner;
    /* 0x1C */ u8 * N64P unk1C;
    /* 0x20 */ u8 * N64P unk20;
} Spawn50;

extern u8 D_800A1790[][12];
extern u8 D_800A1850[][6];

/* JFG: flag word at 0x94 of the aiming block */
typedef struct AimFlags {
    u32 unk31 : 1; /* fire from the second muzzle pair (D_800A2D5C) */
    u32 unk30 : 1; /* set while the aim line hits a lockable object, or a lock is kept */
    u32 unk0 : 30;
} AimFlags;

/* JFG: the aiming block of a player state (the object's 0x68; line_aim_lock_test's AimLock is the same block) */
typedef struct PlayerAim {
    /* 0x00 */ u8 pad0[0x24];
    /* 0x24 */ u8 * N64P target; /* the player object followed */
    /* 0x28 */ u8 pad28[0x48 - 0x28];
    /* 0x48 */ f32 cursorX; /* the cursor, off the screen centre */
    /* 0x4C */ f32 cursorY;
    /* 0x50 */ s32 unk50; /* the lock (line_aim_lock_test's target[0..2]) */
    /* 0x54 */ u8 * N64P unk54;
    /* 0x58 */ u8 * N64P unk58;
    /* 0x5C */ u8 pad5C[0x94 - 0x5C];
    /* 0x94 */ AimFlags flags;
} PlayerAim;

u8 *func_80041DE0(void);                     /* the camera (angles at 0, position at 0xC) */
void func_80054EA0(u32 *width, u32 *height); /* the frame buffer size */
s32 func_80041E58(f32 x, f32 y, f32 z, f32 *outX, f32 *outY, u8 toView);
void screen_to_view(f32 x, f32 y, f32 *outX, f32 *outY, f32 *outZ, u8 toWorld);
s32 line_aim_lock_test(u8 *obj, f32 *start, f32 *end, f32 *dist, s32 updateRate);
s16 angle_lerp(s16 from, s16 to, f32 t);
extern f32 D_800A2D44[2][3]; /* the two muzzle offsets */
extern f32 D_800A2D5C[2][3]; /* and the other pair */

#ifdef NON_MATCHING
/*
 * JFG: aiming with a cursor (as m069's crosshair): the cursor follows the stick (up to 80 from the centre at
 * +-65, eased), the line through it from the camera (from the near plane to 2048 deep) is tested against the
 * level and the lockable objects, and the point aimed at is where it hits (or the object a lock is kept on). The
 * object turns towards it unless `keepFacing`, and the fire button (ignored in the followed player's state 10)
 * fires one 0x50 shot from each muzzle towards it.
 * NOT PORTABLE: the shot's owner is the object's address as an s32.
 * First body: 591/588 words, the ROM's frame (the pad fills it); `aim` gets s3 where the ROM reloads it from its
 * home slot each time. Equal to the ROM by simulation.
 */
void func_80031090(u8 *obj, PlayerAim *aim, u8 keepFacing, s32 updateRate) {
    UNUSED s32 pad[5];
    TrackHit2BAA0 hit;
    s32 y;
    s32 x;
    s32 hitLevel;
    s32 hitObj;
    s32 i;
    u32 width;
    u32 height;
    s16 angles[3];
    s16 yaw;
    s16 pitch;
    s16 target;
    f32 k;
    f32 hw;
    f32 hh;
    f32 sx1;
    f32 sy1;
    f32 sx2;
    f32 sy2;
    f32 kx;
    f32 ky;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist;
    f32 pts[4][3];
    f32 near[3];
    f32 far[3];
    f32 at[3];
    u8 *cam;
    u8 *o;
    Spawn50 shot;
    f32 *p;
    UNUSED s32 pad2;
    f32 muzzles[2][3];

    cam = func_80041DE0();
    func_80054EA0(&width, &height);
    hw = width >> 1;
    hh = height >> 1;
    x = D_800F6DB4;
    if (x > 65) {
        x = 65;
    }
    if (x < -65) {
        x = -65;
    }
    y = -D_800F6DB8;
    if (y > 65) {
        y = 65;
    }
    if (y < -65) {
        y = -65;
    }
    k = 1.0f - func_80049BEC(0.7f, updateRate);
    aim->cursorX += ((f32) (x * 80) / 65.0f - aim->cursorX) * k;
    aim->cursorY += ((f32) (y * 80) / 65.0f - aim->cursorY) * k;
    pts[0][0] = -16.0f;
    pts[0][1] = 16.0f;
    pts[0][2] = -16.0f;
    pts[1][0] = 16.0f;
    pts[1][1] = -16.0f;
    pts[1][2] = -16.0f;
    pts[2][2] = -2048.0f;
    pts[3][2] = -2048.0f;
    aim->flags.unk30 = 0;
    if (!func_80041E58(pts[0][0], pts[0][1], pts[0][2], &sx1, &sy1, 0)) {
        return;
    }
    if (!func_80041E58(pts[1][0], pts[1][1], pts[1][2], &sx2, &sy2, 0)) {
        return;
    }
    screen_to_view(sx1, sy1, &pts[2][0], &pts[2][1], &pts[2][2], 0);
    screen_to_view(sx2, sy2, &pts[3][0], &pts[3][1], &pts[3][2], 0);
    kx = (pts[1][0] - pts[0][0]) / (sx2 - sx1);
    ky = (pts[0][1] - pts[1][1]) / (sy1 - sy2);
    near[0] = pts[0][0] + (hw + aim->cursorX - sx1) * kx;
    near[1] = pts[0][1] + (hh - aim->cursorY - sy1) * ky;
    near[2] = pts[0][2];
    kx = (pts[3][0] - pts[2][0]) / (sx2 - sx1);
    ky = (pts[2][1] - pts[3][1]) / (sy1 - sy2);
    far[0] = pts[2][0] + (hw + aim->cursorX - sx1) * kx;
    far[1] = pts[2][1] + (hh - aim->cursorY - sy1) * ky;
    far[2] = pts[2][2];
    angles[0] = -0x8000 - *(s16 *) cam;
    angles[1] = -*(s16 *) (cam + 2);
    angles[2] = -*(s16 *) (cam + 4);
    func_800496B0(1, angles, near, (u8 *) near);
    near[0] += *(f32 *) (cam + 0xC);
    near[1] += *(f32 *) (cam + 0x10);
    near[2] += *(f32 *) (cam + 0x14);
    func_800496B0(1, angles, far, (u8 *) far);
    far[0] += *(f32 *) (cam + 0xC);
    far[1] += *(f32 *) (cam + 0x10);
    far[2] += *(f32 *) (cam + 0x14);
    hitLevel = func_80018808(0, near, far, &hit, 0, 0);
    hitObj = line_aim_lock_test(obj, near, far, &dist, updateRate);
    if (hitObj || aim->unk50) {
        aim->flags.unk30 = 1;
    }
    if (hitObj || !aim->unk50) {
        at[0] = far[0];
        at[1] = far[1];
        at[2] = far[2];
        if (hitLevel | hitObj) {
            dx = near[0] - far[0];
            dy = near[1] - far[1];
            dz = near[2] - far[2];
            dist = 1.0f - hit.dist / sqrtf(dx * dx + dy * dy + dz * dz);
            at[0] += dx * dist;
            at[1] += dy * dist;
            at[2] += dz * dist;
        }
    } else if (aim->unk58 != NULL) {
        at[0] = *(f32 *) (aim->unk58 + 0xC);
        at[1] = *(f32 *) (aim->unk58 + 0x10);
        at[2] = *(f32 *) (aim->unk58 + 0x14);
    } else {
        at[0] = *(f32 *) (aim->unk54 + 0xC);
        at[1] = *(f32 *) (aim->unk54 + 0x10);
        at[2] = *(f32 *) (aim->unk54 + 0x14);
    }
    dx = *(f32 *) (obj + 0xC) - at[0];
    dz = *(f32 *) (obj + 0x14) - at[2];
    dy = at[1] - *(f32 *) (obj + 0x10);
    yaw = func_80049C84(dx, dz);
    pitch = func_80049C84(dy, sqrtf(dx * dx + dz * dz));
    if (!keepFacing) {
        k = 1.0f - func_80049BEC(0.9f, updateRate);
        *(s16 *) obj = angle_lerp(*(s16 *) obj, yaw + 0x8000, k);
        if (pitch < -0x2000) {
            target = 0x2000;
        } else if (pitch > 0x2000) {
            target = -0x2000;
        } else {
            target = -pitch;
        }
        *(s16 *) (obj + 2) = angle_lerp(*(s16 *) (obj + 2), target, k);
        *(s16 *) (obj + 4) = angle_lerp(*(s16 *) (obj + 4), 0, k);
    }
    if (aim->target != NULL && *(u8 **) (aim->target + 0x68) != NULL &&
        ((*(u8 **) (aim->target + 0x68))[0x568] & 0xF) == 10) {
        gPlayerButtonsPressed &= ~0x2000;
    }
    if (gPlayerButtonsPressed & 0x2000) {
        shot.objectID = 0x50;
        shot.unkA = 1;
        shot.unkB = 30;
        shot.unk10 = 0;
        shot.unk11 = 0;
        shot.owner = (s32) obj;
        shot.unk1C = D_800A1790[0];
        shot.unk20 = D_800A1850[0];
        shot.unk13 = -1;
        shot.unk14 = 35.0f;
        if (aim->flags.unk31) {
            func_800496B0(2, (s16 *) obj, D_800A2D5C, (u8 *) muzzles);
        } else {
            func_800496B0(2, (s16 *) obj, D_800A2D44, (u8 *) muzzles);
        }
        muzzles[0][0] += *(f32 *) (obj + 0xC);
        muzzles[0][1] += *(f32 *) (obj + 0x10);
        muzzles[0][2] += *(f32 *) (obj + 0x14);
        muzzles[1][0] += *(f32 *) (obj + 0xC);
        muzzles[1][1] += *(f32 *) (obj + 0x10);
        muzzles[1][2] += *(f32 *) (obj + 0x14);
        for (i = 0, p = muzzles[0]; i < 2; i++, p += 3) {
            dx = p[0] - at[0];
            dy = at[1] - p[1];
            dz = p[2] - at[2];
            shot.x = p[0];
            shot.y = p[1];
            shot.z = p[2];
            shot.unkC = func_80049C84(dx, dz);
            shot.unkE = func_80049C84(dy, sqrtf(dx * dx + dz * dz));
            o = spawn_object(&shot, 1);
            if (o != NULL) {
                *(s32 *) (o + 0x3C) = 0;
            }
        }
        sound_play(0xDA, NULL);
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/2BAA0", func_80031090);
#endif

typedef struct ModelEntry {
    /* 0x0 */ s16 unk0;
    /* 0x2 */ s16 pad2;
    /* 0x4 */ s32 unk4;
} ModelEntry;


#ifdef PORT_HOST
/* Port: twin of the function below. The ROM reads the player's aim lock as the low four bits of the first
 * halfword of the flag word at 0x540 (bits 19-16 of the big-endian word, where IDO puts RacerFlags.aimLock);
 * on the little-endian host those bits are other flags, so the host build reads the bit-field. */
void func_800319C0(u8 *obj, u8 *arg1, u8 *racer, s32 updateRate) {
    s16 value = 0x300;
    s32 i;
    u8 **model;
    u8 *header;
    ModelEntry *entry;

    *(s16 *) (arg1 + 0x92) += updateRate;
    if (((RacerFlags *) (racer + 0x540))->aimLock && (*(s16 *) (arg1 + 0x92) & 0x20)) {
        value = 0;
    } else if (**(f32 **) (obj + 0x54) < 0.6f) {
        value = 0x100;
    }
    model = **(u8 ****) (obj + 0x6C);
    header = model[0];
    entry = (ModelEntry *) model[0x74 / 4];
    for (i = 0; i < header[0x2C]; i++, entry++) {
        if ((entry->unk4 & 0xFF) == 3) {
            entry->unk0 = value;
        }
    }
}
#else
void func_800319C0(u8 *obj, u8 *arg1, u8 *racer, s32 updateRate) {
    s16 value = 0x300;
    s32 i;
    u8 **model;
    u8 *header;
    ModelEntry *entry;

    *(s16 *) (arg1 + 0x92) += updateRate;
    if ((*(u16 *) (racer + 0x540) & 0xF) && (*(s16 *) (arg1 + 0x92) & 0x20)) {
        value = 0;
    } else if (**(f32 **) (obj + 0x54) < 0.6f) {
        value = 0x100;
    }
    model = **(u8 ****) (obj + 0x6C);
    header = model[0];
    entry = (ModelEntry *) model[0x74 / 4];
    for (i = 0; i < header[0x2C]; i++, entry++) {
        if ((entry->unk4 & 0xFF) == 3) {
            entry->unk0 = value;
        }
    }
}
#endif

/* JFG: object line query (as 7A7D0's CollQuery, 0x54 bytes) */
typedef struct LineQuery {
    /* 0x00 */ f32 unk0[3];
    /* 0x0C */ f32 end[3];
    /* 0x18 */ f32 start[3];
    /* 0x24 */ f32 unk24;
    /* 0x28 */ f32 unk28;
    /* 0x2C */ u8 pad2C[0x54 - 0x2C];
} LineQuery;

/* JFG: the aim lock of an object's state block (0x68) */
typedef struct AimLock {
    /* 0x00 */ u8 pad0[0x50];
    /* 0x50 */ s32 target[3];
    /* 0x5C */ u8 charge;
    /* 0x5D */ s8 lockTimer;
    /* 0x5E */ s16 holdTimer;
} AimLock;

u8 **objGetObjList(s32 *start, s32 *end);
s32 func_8007C2E8(void *owner, void *query, s32 count, u8 **objs, u8 **hitObj, u8 *self);
f32 sqrtf(f32 x);

/* JFG: how many solid objects (interaction kind 1 or 2, not types 1 or 0x98) the line from start to end hits;
 * keeps the aim lock on the hit object (locks after 20 frames on the same one, holds 90 after losing it), *dist
 * gets a distance to it */
s32 line_aim_lock_test(u8 *obj, f32 *start, f32 *end, f32 *dist, s32 updateRate) {
    s32 count;
    s32 first;
    s32 last;
    LineQuery query;
    u8 **objs;
    u8 *hitObj;
    AimLock *state;
    s32 n;
    u8 *o;
    u8 *list[256];

    state = *(AimLock **) (obj + 0x68);
    query.start[0] = start[0];
    query.start[1] = start[1];
    query.start[2] = start[2];
    count = 0;
    query.end[0] = end[0];
    query.end[1] = end[1];
    query.end[2] = end[2];
    query.unk24 = 1.0f;
    query.unk28 = 1.0f;
    objs = objGetObjList(&first, &last);
    n = last - first;
    objs = first + objs;
    while (n--) {
        o = *objs++;
        if (*(u8 **) (o + 0x4C) != NULL && (*(u16 *) (*(u8 **) (o + 0x40) + 0x14) & 0x40) &&
            ((*(u8 **) (o + 0x4C))[0x30] == 1 || (*(u8 **) (o + 0x4C))[0x30] == 2) && *(s16 *) (o + 0x48) != 1 &&
            *(s16 *) (o + 0x48) != 0x98) {
            list[count++] = o;
        }
    }
    if (count > 0) {
        count = func_8007C2E8(0, &query, count, list, &hitObj, obj);
    }
    state->charge += updateRate;
    if (state->charge > 32) {
        state->charge = 32;
    }
    if (count > 0) {
        if (state->target[0] == ((s32 *) hitObj)[0]) {
            state->lockTimer -= updateRate;
            if (state->lockTimer <= 0) {
                state->lockTimer = 0;
                state->holdTimer = 90;
            }
        } else {
            state->lockTimer = 20;
            state->holdTimer = 0;
            state->charge = 0;
        }
        state->target[0] = ((s32 *) hitObj)[0];
        state->target[1] = ((s32 *) hitObj)[1];
        state->target[2] = ((s32 *) hitObj)[2];
        /* (sic: the same term three times) */
        *dist = sqrtf((query.start[0] - *(f32 *) (hitObj + 0x10)) * (query.start[0] - *(f32 *) (hitObj + 0x10)) +
                      ((query.start[0] - *(f32 *) (hitObj + 0x10)) * (query.start[0] - *(f32 *) (hitObj + 0x10)) +
                       (query.start[0] - *(f32 *) (hitObj + 0x10)) * (query.start[0] - *(f32 *) (hitObj + 0x10))));
    } else {
        state->holdTimer -= updateRate;
        if (state->holdTimer <= 0) {
            state->target[0] = 0;
            state->lockTimer = 20;
        }
    }
    return count;
}

extern f32 D_800A2D74[5][3];
void func_800496B0(s32, s16 *, void *, u8 *);
void func_8001CE10(s32 arg0, f32 *from, f32 *to, f32 *radius, s32 arg4, s32 arg5, s32 arg6);
/* Defined (12D50.c) with u16 flags; the ROM passes the flags below without the u16 conversion, so this
   function's match needs the s32 declaration. */
s32 func_80016208(void *obj, f32 *from, f32 *to, f32 radius, s32 flags, void *hit);

/* JFG: the camera position around the player: five points around the target object (state 0x24) at heights
 * scaled by D_800A2D40; keeps the last one (0x88, from 1) that the level doesn't block from the first, skipping 1 */
/* (the unused fifth parameter is reused for the collision flags: it gives the target's frame) */
void camera_point_around_player(u8 *obj, f32 *x, f32 *y, f32 *z, s32 flags) {
    u8 *state;
    u8 hit[0x30];
    f32 radius[3];
    f32 out[5][3];
    s32 i;
    u8 *target;

    flags = *(u8 *) (*(u8 **) (*(u8 **) (obj + 0x40) + 0x50) + 0x10);
    state = *(u8 **) (obj + 0x68);
    target = *(u8 **) (state + 0x24);
    i = 5;
    while (i--) {
        D_800A2D74[i][1] = 48.0f * D_800A2D40;
    }
    func_800496B0(5, (s16 *) target, D_800A2D74, (u8 *) out);
    i = 4;
    do {
        out[i][0] += *(f32 *) (target + 0xC);
        out[i][1] += *(f32 *) (target + 0x10);
        out[i][2] += *(f32 *) (target + 0x14);
    } while (i--);
    radius[0] = 10.0f;
    radius[1] = 10.0f;
    radius[2] = 10.0f;
    func_8001CE10(3, out[0], out[2], radius, 0x2000, 0, 0);
    if (func_80016208(obj, out[0], out[1], 10.0f, flags, hit)) {
        i = *(s32 *) (obj + 0x88);
        do {
            if (i == 1) {
                i++;
            }
            if (!func_80016208(obj, out[0], out[i], 10.0f, flags, hit)) {
                *(s32 *) (obj + 0x88) = i;
            } else {
                i = (i & 3) + 1;
            }
        } while (i != *(s32 *) (obj + 0x88));
    } else {
        *(s32 *) (obj + 0x88) = 1;
    }
    *x = out[*(s32 *) (obj + 0x88)][0];
    *y = out[*(s32 *) (obj + 0x88)][1];
    *z = out[*(s32 *) (obj + 0x88)][2];
}

/* JFG: clear the six item links of a player (each item's flag for this player at 0x93) (0x80031F44). */
void player_items_unlink(Racer *racer) {
    s32 i = 6;
    u8 *item;

    if (racer->items[5] != NULL) {
        while (i--) {
            item = racer->items[i];
            if (item != NULL) {
                item[racer->player + 0x93] = 0;
                racer->items[i] = NULL;
            }
        }
    }
}

/* JFG: zero the bytes from start up to end (0x80031F9C). */
void mem_zero_range(u8 *start, u8 *end) {
    u8 *p = start;
    while (p < end) {
        *p++ = 0;
    }
}

typedef struct RespawnInfo {
    /* 0x00 */ u8 pad0[0xA];
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ u8 player;
    /* 0x11 */ u8 character;
    /* 0x12 */ u8 pad12[2];
} RespawnInfo;

s32 get_level_segment_index_from_position(f32 xPos, f32 yPos, f32 zPos);
void free_object(void *object);
void func_80032130(u8 *obj, RespawnInfo *info);

/* JFG: put a player back at (x, y, z) and reset its state block (0x80031FE8). */
void player_respawn_at(u8 *obj, f32 x, f32 y, f32 z, s16 arg4, s16 arg5, s16 arg6) {
    RespawnInfo info;
    u8 *racer = *(u8 **) (obj + 0x68);

    info.player = ((Racer *) racer)->player;
    info.character = ((Racer *) racer)->character;
    info.unkE = arg4;
    info.unkC = arg5;
    info.unkA = arg6;
    *(s16 *) (obj + 6) &= ~0x400;
    *(f32 *) (obj + 0xC) = x;
    *(f32 *) (obj + 0x10) = y;
    *(f32 *) (obj + 0x14) = z;
    *(s16 *) (obj + 0x2E) = get_level_segment_index_from_position(x, y, z);
    obj[0x39] = 0xFF;
    if (*(u8 **) (racer + 0x1A0) != NULL) {
        *(s32 *) (*(u8 **) (*(u8 **) (racer + 0x1A0) + 0x68) + 0xA0) = 0;
    }
    if (*(void **) (racer + 0x5BC) != NULL) {
        free_object(*(void **) (racer + 0x5BC));
        *(void **) (racer + 0x5BC) = NULL;
    }
    mem_zero_range(racer, racer + 0xBC);
    mem_zero_range(racer + 0xF4, racer + 0x100);
    mem_zero_range(racer + 0x104, racer + 0x23C);
    mem_zero_range(racer + 0x340, racer + 0x364);
    mem_zero_range(racer + 0x510, racer + 0x550);
    mem_zero_range(racer + 0x568, racer + 0x598);
    mem_zero_range(racer + 0x5BC, racer + 0x5CA);
    *(s16 *) (racer + 0x5CA) = 0;
    player_drop_held_object(obj);
    player_items_unlink((Racer *) racer);
    func_80032130(obj, &info);
}

/* Empty in the ROM; its one caller (7A7D0.c func_8007D168) passes an object pointer */
void func_80032128(void *obj) {
}

/* JFG: a player character's effect meshes (one entry per character, 0x10 bytes) */
typedef struct PlayerMeshSet {
    /* 0x00 */ u8 count;
    /* 0x01 */ u8 first; // the first model point (in the model header's 0x30 table)
    /* 0x02 */ s16 arg3;
    /* 0x04 */ s16 arg4;
    /* 0x06 */ s16 arg5;
    /* 0x08 */ s16 arg6;
    /* 0x0A */ s16 segments;
    /* 0x0C */ s16 tex1;
    /* 0x0E */ s16 tex2;
} PlayerMeshSet;

/* JFG: an object header's light (291B0.c LightHeader29). Size: 0x18 bytes */
typedef struct PlayerLightHeader {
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
} PlayerLightHeader;

/* JFG: an object header's corona (245D0.c CoronaHeader). Size: 0x20 bytes */
typedef struct PlayerCoronaHeader {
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
} PlayerCoronaHeader;

/* JFG: the level object entry spawned for the player (object 0xAC) */
typedef struct PlayerSpawnEntry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 pad3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[2];
} PlayerSpawnEntry;

/* JFG: a model point reference (the model header's 0x30 table) */
typedef struct PlayerPointRef {
    /* 0x00 */ u16 vertex;
    /* 0x02 */ u16 unk2;
} PlayerPointRef;

extern PlayerMeshSet D_800A18FC[8];
extern u8 D_800A1BF8[];
extern u8 D_800A20B4[];
extern u8 D_800A23A8[];
extern u8 D_800A23BC[];
extern u8 D_800A25A0[];
extern u8 D_800A4FC4;
s32 obj_anim_set(void *obj, s32 anim, f32 frame);
struct PoseRacer;
void pose_points_update(u8 *obj, struct PoseRacer *racer, f32 updateRate);
void *effect_mesh_create(s16 x, s16 y, s16 z, s16 arg3, s16 arg4, f32 arg5, f32 arg6, s32 segments, s32 tex1,
                         s32 tex2);
s32 func_80048E2C(s32 min, s32 max);
void set_active_camera(s32 index);
/* The module trap called with three ints and two floats for a result (alias in undefined_syms.us.txt). */
void *func_80054530_iiiffr(s32 a, s32 b, s32 c, f32 d, f32 e);
void *corona_add(void *owner, PlayerCoronaHeader *header);
void *light_add_from_object_header(void *obj, PlayerLightHeader *header);
u8 *func_80005F14(void *entry, s32 arg1);

/* JFG: set up a player's state block from its entry (player and character, angles): the character's record, pose
   and animation, its effect meshes, light, corona and attached object, the camera, and the rest of its fields.
   The float zeros are spelled four ways (0.0f, 0, 0.f, .0f): IDO compares float literals by their text, and the
   ROM keeps each spelling's zero apart (separate mtc1s where one spelling would share a register).
   As in the ROM, a character above 7 leaves pose unset (it is stored all the same). */
#if defined(PORT_HOST) && defined(PORT_FIX_UB)
/* PORT_FIX_UB (docs/port_x64.md, round 147): `entry` is 12 bytes (size 0xC) and the ROM sets all but its bytes
   0xA-0xB, which object 0xAC's init (func_800275CC) copies into its state: stale stack bytes that depend on the
   compiler's frame.  The host sets them to 0.  Round 148: the ROM never sets the player light's colour either
   (lightHeader.colourR/G/B, which light_add_from_object_header copies): the host sets it to 0. */
void func_80032130(u8 *obj, RespawnInfo *info) {
    u8 *racer;
    s32 i;
    s32 anim;
    u8 *header;
    PlayerMeshSet *set;
    s32 point;
    f32 (*dst)[3];
    u8 *pose;
    f32 (*src)[3];
    u8 *model;
    u8 *chr;
    UNUSED s32 pad1;
    PlayerSpawnEntry entry;
    PlayerLightHeader lightHeader;
    UNUSED s32 pad2;
    PlayerCoronaHeader coronaHeader;

    racer = *(u8 **) (obj + 0x68);
    *(s16 *) (racer + 0x240) = 0x1000;
    ((Racer *) racer)->player = info->player;
    ((Racer *) racer)->character = info->character;
    chr = char_record_lookup(((Racer *) racer)->player, ((Racer *) racer)->character);
    racer[0x189] = *(u16 *) (chr + 4) & 0x1F;
    switch (((Racer *) racer)->character & 3) {
        case 0:
            *(f32 *) (racer + 0x14) = 0.075f;
            break;
        case 1:
            *(f32 *) (racer + 0x14) = 0.075f;
            break;
        case 2:
            *(f32 *) (racer + 0x14) = 0.075f;
            break;
        default:
            *(f32 *) (racer + 0x14) = 0;
            break;
    }
    *(s16 *) (obj + 0) = info->unkE;
    *(s16 *) (obj + 2) = info->unkC;
    *(s16 *) (obj + 4) = info->unkA;
    *(f32 *) (racer + 0x48) = 1.0f;
    *(f32 *) (racer + 0x4C) = 1.0f;
    *(s16 *) (racer + 0x11C) = *(s16 *) (obj + 0);
    *(s16 *) (racer + 0x128) = *(s16 *) (obj + 0);
    *(s16 *) (racer + 0x120) = *(s16 *) (obj + 4);
    *(s16 *) (racer + 0x104) = 0x8000 - *(s16 *) (obj + 0);
    *(f32 *) (racer + 0x57C) = *(f32 *) (obj + 0x10);
    i = 6;
    while (i--) {
        ((Racer *) racer)->items[i] = NULL;
    }
    if ((((Racer *) racer)->character & 3) != 2) {
        racer[0x1F8] = 8;
    }
    switch (((Racer *) racer)->character) {
        case 0:
        case 4:
            ((Racer *) racer)->numPoints = 5;
            *(u32 *) (racer + 0x518) = 0xCE002000;
            *(u32 *) (racer + 0x51C) = 0x2000000;
            pose = D_800A1BF8;
            break;
        case 1:
        case 5:
            ((Racer *) racer)->numPoints = 5;
            *(u32 *) (racer + 0x518) = 0xCE00A000;
            *(u32 *) (racer + 0x51C) = 0x4000000;
            pose = D_800A20B4;
            break;
        case 2:
            ((Racer *) racer)->numPoints = 2;
            *(u32 *) (racer + 0x518) = 0xCE002000;
            *(u32 *) (racer + 0x51C) = 0x8000000;
            pose = D_800A23A8;
            break;
        case 6:
            ((Racer *) racer)->numPoints = 2;
            *(u32 *) (racer + 0x518) = 0xCE002000;
            *(u32 *) (racer + 0x51C) = 0x8000000;
            pose = D_800A23BC;
            break;
        case 3:
        case 7:
            ((Racer *) racer)->numPoints = 2;
            *(u32 *) (racer + 0x518) = 0;
            *(u32 *) (racer + 0x51C) = 0;
            pose = D_800A25A0;
            break;
    }
    ((Racer *) racer)->pose = pose;
    anim = 0;
    switch (((Racer *) racer)->character & 3) {
        case 0:
            anim = 0x10;
            break;
        case 1:
            anim = 0x10;
            break;
        case 2:
            anim = 9;
            break;
    }
    obj_anim_set(obj, anim, 0.0f);
    obj_anim_set(obj, anim, 0.0f);
    dst = ((Racer *) racer)->points;
    for (i = 0; i < ((Racer *) racer)->numPoints; i++, dst++) {
        (*dst)[0] = (*(f32 ***) ((Racer *) racer)->pose)[i][0];
        (*dst)[1] = (*(f32 ***) ((Racer *) racer)->pose)[i][1];
        (*dst)[2] = (*(f32 ***) ((Racer *) racer)->pose)[i][2];
    }
    racer[0x535] = 0;
    pose_points_update(obj, (struct PoseRacer *) racer, 0.0f);
    dst = ((Racer *) racer)->posePoints;
    src = (f32 (*)[3]) (racer + 0x3C4);
    for (i = 0; i < ((Racer *) racer)->numPoints; i++) {
        dst[i][0] = src[i][0];
        dst[i][1] = src[i][1];
        dst[i][2] = src[i][2];
    }
    model = (*(u8 ***) (obj + 0x6C))[(s8) obj[0x3A]];
    header = *(u8 **) model;
    set = &D_800A18FC[((Racer *) racer)->character & 7];
    if (set->count) {
        point = set->first;
        for (i = 0; i < set->count; i++, point++) {
            if (((void **) (racer + 0x598))[i] == NULL) {
                s16 *v = (s16 *) (*(u8 **) (header + 0x1C) + (*(PlayerPointRef **) (header + 0x30))[point].vertex * 10);
                ((void **) (racer + 0x598))[i] = effect_mesh_create(v[0], v[1], v[2], set->arg3, set->arg4, set->arg5,
                                                                    set->arg6, set->segments, set->tex1, set->tex2);
                racer[i + 0x5A8] = func_80048E2C(-0x80, 0x7F);
                racer[i + 0x5AC] = 0;
                racer[i + 0x5B0] = point;
                racer[i + 0x5B4] = (*(PlayerPointRef **) (header + 0x30))[point].unk2;
                racer[i + 0x5B8] = 0;
            }
        }
    } else {
        *(void **) (racer + 0x59C) = NULL;
        *(void **) (racer + 0x5A0) = NULL;
        *(void **) (racer + 0x5A4) = NULL;
        *(void **) (racer + 0x598) = NULL;
    }
    ((Racer *) racer)->pos[0] = *(f32 *) (obj + 0xC);
    ((Racer *) racer)->pos[1] = *(f32 *) (obj + 0x10);
    ((Racer *) racer)->pos[2] = *(f32 *) (obj + 0x14);
    *(f32 *) (*(u8 **) (obj + 0x4C) + 0x34) = -1.0f;
    (*(u8 **) (obj + 0x4C))[9] = 2;
    *(u16 *) (*(u8 **) (obj + 0x4C) + 0xA) |= 0x11;
    racer[0x192] = 0xFF;
    ((Racer *) racer)->squashTimer = 0;
    ((Racer *) racer)->squashObj = NULL;
    ((Racer *) racer)->pointMask = ((Racer *) racer)->pose[4];
    ((Racer *) racer)->unk1FC = -2;
    *(s16 *) (racer + 0x1FE) = 0;
    *(s32 *) (racer + 0x200) = 0;
    ((Racer *) racer)->unk1EC = 1.0f;
    *(f32 *) (racer + 0x204) = 0;
    *(f32 *) (racer + 0x208) = *(f32 *) (obj + 0xC);
    *(f32 *) (racer + 0x20C) = *(f32 *) (obj + 0x10);
    *(f32 *) (racer + 0x210) = *(f32 *) (obj + 0x14);
    *(s16 *) (racer + 0x21C) = 0;
    *(s16 *) (racer + 0x21E) = 0xFF;
    *(s32 *) (racer + 0x220) = 0;
    racer[0x19A] = 0;
    *(f32 *) (racer + 0x224) = 0.f;
    if (((Racer *) racer)->player != -1) {
        set_active_camera(((Racer *) racer)->player);
        player_camera_setup(obj, (Racer *) racer);
    }
    racer[0x344] = 0;
    racer[0x345] = 0;
    *(s16 *) (racer + 0x346) = 0;
    *(s16 *) (racer + 0x348) = 0;
    *(s16 *) (racer + 0x34A) = 0;
    *(f32 *) (racer + 0x34C) = 0;
    *(f32 *) (racer + 0x350) = 1.0f;
    D_800F6DC8.unk6 = 0;
    D_800F6DC8.unk14 = 0.f;
    D_800F6DC8.unk18 = .0f;
    D_800F6DC8.unk1C = -48.0f;
    *(ViewPoint **) (racer + 0x23C) = &D_800F6DC8;
    ((Racer *) racer)->unk568 = 0;
    if (*(s16 *) (chr + 0) < 0x100) {
        *(s16 *) (chr + 0) = (*(s16 *) (chr + 2) * 5 + 4) << 8;
    }
    *(s16 *) (*(u8 **) (obj + 0x4C) + 6) = *(s16 *) (chr + 0);
    *(s16 *) (racer + 0x586) = *(s16 *) (chr + 0xC);
    *(s16 *) (racer + 0x588) = *(s16 *) (chr + 0xE);
    *(s16 *) (racer + 0x58A) = *(s16 *) (chr + 0x10);
    ((Racer *) racer)->flags.unk25 = 0;
    ((Racer *) racer)->sound = 0;
    ((Racer *) racer)->soundId = 0;
    ((Racer *) racer)->unk564 = NULL;
    if (*(void **) (racer + 0x550) == NULL && D_800A4FC4 == 0) {
        *(void **) (racer + 0x550) = func_80054530_iiiffr(0x18, 3, 5, 75.0f, 175.0f);
    }
    if (*(void **) (racer + 0x554) == NULL) {
        coronaHeader.active = 1;
        coronaHeader.spriteID = -1;
        coronaHeader.size = 0;
        coronaHeader.rotation[0] = 0;
        coronaHeader.rotation[1] = 0;
        coronaHeader.rotation[2] = 0;
        coronaHeader.colour[0] = 0xC0;
        coronaHeader.colour[1] = 0xC0;
        coronaHeader.colour[2] = 0xFF;
        coronaHeader.colour[3] = 0;
        coronaHeader.unk1A = 0xFA;
        coronaHeader.unk1C = 0xFA;
        coronaHeader.attachPoint = -1;
        coronaHeader.visible = 1;
        coronaHeader.offset[0] = 0.0f;
        coronaHeader.offset[1] = 0.0f;
        coronaHeader.offset[2] = 0.0f;
        *(void **) (racer + 0x554) = corona_add(NULL, &coronaHeader);
    }
    if (((Racer *) racer)->light == NULL) {
        lightHeader.unk0 = 1;
        lightHeader.unk1 = 3;
        lightHeader.unk2 = 0x40;
        lightHeader.unk4 = 0;
        lightHeader.unk3 = -1;
        lightHeader.homeX = 0;
        lightHeader.homeY = 0;
        lightHeader.homeZ = 0;
        lightHeader.intensity = 255;
        lightHeader.radius = 0x96;
        lightHeader.unkE = 0x96;
        lightHeader.colourCycleID = -1;
        lightHeader.unk16 = 0;
        lightHeader.unk17 = 0;
        lightHeader.colourR = 0;
        lightHeader.colourG = 0;
        lightHeader.colourB = 0;
        ((Racer *) racer)->light = light_add_from_object_header(NULL, &lightHeader);
    }
    if (*(u8 **) (racer + 0x55C) == NULL) {
        entry.objectID = 0xAC;
        entry.x = 0;
        entry.y = 0;
        entry.z = 0;
        entry.size = 0xC;
        entry.padA[0] = 0;
        entry.padA[1] = 0;
        *(u8 **) (racer + 0x55C) = func_80005F14(&entry, 1);
        *(u8 **) (*(u8 **) (racer + 0x55C) + 0x88) = obj;
        *(void **) (*(u8 **) (racer + 0x55C) + 0x3C) = NULL;
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0xC) = *(f32 *) (obj + 0xC);
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0x10) = *(f32 *) (obj + 0x10);
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0x14) = *(f32 *) (obj + 0x14);
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0x14) = *(f32 *) (obj + 0x14); // (z twice, as in the ROM)
        *(s16 *) (*(u8 **) (racer + 0x55C) + 0x2E) = *(s16 *) (obj + 0x2E);
    }
    racer[2] = 0;
    racer[3] = 0;
    ((Racer *) racer)->breathTimer = 0;
    ((Racer *) racer)->breathNow = 0;
    ((Racer *) racer)->held = NULL;
    *(s16 *) (racer + 0x58C) = 0;
    *(s16 *) (racer + 0x592) = 0;
    ((Racer *) racer)->breathPhase = 0;
    ((Racer *) racer)->breathLevel = 0.f;
    racer[0x585] = chr[0x70];
    racer[0x5EE] = 0;
}
#else /* the ROM's body */
void func_80032130(u8 *obj, RespawnInfo *info) {
    u8 *racer;
    s32 i;
    s32 anim;
    u8 *header;
    PlayerMeshSet *set;
    s32 point;
    f32 (*dst)[3];
    u8 *pose;
    f32 (*src)[3];
    u8 *model;
    u8 *chr;
    UNUSED s32 pad1;
    PlayerSpawnEntry entry;
    PlayerLightHeader lightHeader;
    UNUSED s32 pad2;
    PlayerCoronaHeader coronaHeader;

    racer = *(u8 **) (obj + 0x68);
    *(s16 *) (racer + 0x240) = 0x1000;
    ((Racer *) racer)->player = info->player;
    ((Racer *) racer)->character = info->character;
    chr = char_record_lookup(((Racer *) racer)->player, ((Racer *) racer)->character);
    racer[0x189] = *(u16 *) (chr + 4) & 0x1F;
    switch (((Racer *) racer)->character & 3) {
        case 0:
            *(f32 *) (racer + 0x14) = 0.075f;
            break;
        case 1:
            *(f32 *) (racer + 0x14) = 0.075f;
            break;
        case 2:
            *(f32 *) (racer + 0x14) = 0.075f;
            break;
        default:
            *(f32 *) (racer + 0x14) = 0;
            break;
    }
    *(s16 *) (obj + 0) = info->unkE;
    *(s16 *) (obj + 2) = info->unkC;
    *(s16 *) (obj + 4) = info->unkA;
    *(f32 *) (racer + 0x48) = 1.0f;
    *(f32 *) (racer + 0x4C) = 1.0f;
    *(s16 *) (racer + 0x11C) = *(s16 *) (obj + 0);
    *(s16 *) (racer + 0x128) = *(s16 *) (obj + 0);
    *(s16 *) (racer + 0x120) = *(s16 *) (obj + 4);
    *(s16 *) (racer + 0x104) = 0x8000 - *(s16 *) (obj + 0);
    *(f32 *) (racer + 0x57C) = *(f32 *) (obj + 0x10);
    i = 6;
    while (i--) {
        ((Racer *) racer)->items[i] = NULL;
    }
    if ((((Racer *) racer)->character & 3) != 2) {
        racer[0x1F8] = 8;
    }
    switch (((Racer *) racer)->character) {
        case 0:
        case 4:
            ((Racer *) racer)->numPoints = 5;
            *(u32 *) (racer + 0x518) = 0xCE002000;
            *(u32 *) (racer + 0x51C) = 0x2000000;
            pose = D_800A1BF8;
            break;
        case 1:
        case 5:
            ((Racer *) racer)->numPoints = 5;
            *(u32 *) (racer + 0x518) = 0xCE00A000;
            *(u32 *) (racer + 0x51C) = 0x4000000;
            pose = D_800A20B4;
            break;
        case 2:
            ((Racer *) racer)->numPoints = 2;
            *(u32 *) (racer + 0x518) = 0xCE002000;
            *(u32 *) (racer + 0x51C) = 0x8000000;
            pose = D_800A23A8;
            break;
        case 6:
            ((Racer *) racer)->numPoints = 2;
            *(u32 *) (racer + 0x518) = 0xCE002000;
            *(u32 *) (racer + 0x51C) = 0x8000000;
            pose = D_800A23BC;
            break;
        case 3:
        case 7:
            ((Racer *) racer)->numPoints = 2;
            *(u32 *) (racer + 0x518) = 0;
            *(u32 *) (racer + 0x51C) = 0;
            pose = D_800A25A0;
            break;
    }
    ((Racer *) racer)->pose = pose;
    anim = 0;
    switch (((Racer *) racer)->character & 3) {
        case 0:
            anim = 0x10;
            break;
        case 1:
            anim = 0x10;
            break;
        case 2:
            anim = 9;
            break;
    }
    obj_anim_set(obj, anim, 0.0f);
    obj_anim_set(obj, anim, 0.0f);
    dst = ((Racer *) racer)->points;
    for (i = 0; i < ((Racer *) racer)->numPoints; i++, dst++) {
        (*dst)[0] = (*(f32 ***) ((Racer *) racer)->pose)[i][0];
        (*dst)[1] = (*(f32 ***) ((Racer *) racer)->pose)[i][1];
        (*dst)[2] = (*(f32 ***) ((Racer *) racer)->pose)[i][2];
    }
    racer[0x535] = 0;
    pose_points_update(obj, (struct PoseRacer *) racer, 0.0f);
    dst = ((Racer *) racer)->posePoints;
    src = (f32 (*)[3]) (racer + 0x3C4);
    for (i = 0; i < ((Racer *) racer)->numPoints; i++) {
        dst[i][0] = src[i][0];
        dst[i][1] = src[i][1];
        dst[i][2] = src[i][2];
    }
    model = (*(u8 ***) (obj + 0x6C))[(s8) obj[0x3A]];
    header = *(u8 **) model;
    set = &D_800A18FC[((Racer *) racer)->character & 7];
    if (set->count) {
        point = set->first;
        for (i = 0; i < set->count; i++, point++) {
            if (((void **) (racer + 0x598))[i] == NULL) {
                s16 *v = (s16 *) (*(u8 **) (header + 0x1C) + (*(PlayerPointRef **) (header + 0x30))[point].vertex * 10);
                ((void **) (racer + 0x598))[i] = effect_mesh_create(v[0], v[1], v[2], set->arg3, set->arg4, set->arg5,
                                                                    set->arg6, set->segments, set->tex1, set->tex2);
                racer[i + 0x5A8] = func_80048E2C(-0x80, 0x7F);
                racer[i + 0x5AC] = 0;
                racer[i + 0x5B0] = point;
                racer[i + 0x5B4] = (*(PlayerPointRef **) (header + 0x30))[point].unk2;
                racer[i + 0x5B8] = 0;
            }
        }
    } else {
        *(void **) (racer + 0x59C) = NULL;
        *(void **) (racer + 0x5A0) = NULL;
        *(void **) (racer + 0x5A4) = NULL;
        *(void **) (racer + 0x598) = NULL;
    }
    ((Racer *) racer)->pos[0] = *(f32 *) (obj + 0xC);
    ((Racer *) racer)->pos[1] = *(f32 *) (obj + 0x10);
    ((Racer *) racer)->pos[2] = *(f32 *) (obj + 0x14);
    *(f32 *) (*(u8 **) (obj + 0x4C) + 0x34) = -1.0f;
    (*(u8 **) (obj + 0x4C))[9] = 2;
    *(u16 *) (*(u8 **) (obj + 0x4C) + 0xA) |= 0x11;
    racer[0x192] = 0xFF;
    ((Racer *) racer)->squashTimer = 0;
    ((Racer *) racer)->squashObj = NULL;
    ((Racer *) racer)->pointMask = ((Racer *) racer)->pose[4];
    ((Racer *) racer)->unk1FC = -2;
    *(s16 *) (racer + 0x1FE) = 0;
    *(s32 *) (racer + 0x200) = 0;
    ((Racer *) racer)->unk1EC = 1.0f;
    *(f32 *) (racer + 0x204) = 0;
    *(f32 *) (racer + 0x208) = *(f32 *) (obj + 0xC);
    *(f32 *) (racer + 0x20C) = *(f32 *) (obj + 0x10);
    *(f32 *) (racer + 0x210) = *(f32 *) (obj + 0x14);
    *(s16 *) (racer + 0x21C) = 0;
    *(s16 *) (racer + 0x21E) = 0xFF;
    *(s32 *) (racer + 0x220) = 0;
    racer[0x19A] = 0;
    *(f32 *) (racer + 0x224) = 0.f;
    if (((Racer *) racer)->player != -1) {
        set_active_camera(((Racer *) racer)->player);
        player_camera_setup(obj, (Racer *) racer);
    }
    racer[0x344] = 0;
    racer[0x345] = 0;
    *(s16 *) (racer + 0x346) = 0;
    *(s16 *) (racer + 0x348) = 0;
    *(s16 *) (racer + 0x34A) = 0;
    *(f32 *) (racer + 0x34C) = 0;
    *(f32 *) (racer + 0x350) = 1.0f;
    D_800F6DC8.unk6 = 0;
    D_800F6DC8.unk14 = 0.f;
    D_800F6DC8.unk18 = .0f;
    D_800F6DC8.unk1C = -48.0f;
    *(ViewPoint **) (racer + 0x23C) = &D_800F6DC8;
    ((Racer *) racer)->unk568 = 0;
    if (*(s16 *) (chr + 0) < 0x100) {
        *(s16 *) (chr + 0) = (*(s16 *) (chr + 2) * 5 + 4) << 8;
    }
    *(s16 *) (*(u8 **) (obj + 0x4C) + 6) = *(s16 *) (chr + 0);
    *(s16 *) (racer + 0x586) = *(s16 *) (chr + 0xC);
    *(s16 *) (racer + 0x588) = *(s16 *) (chr + 0xE);
    *(s16 *) (racer + 0x58A) = *(s16 *) (chr + 0x10);
    ((Racer *) racer)->flags.unk25 = 0;
    ((Racer *) racer)->sound = 0;
    ((Racer *) racer)->soundId = 0;
    ((Racer *) racer)->unk564 = NULL;
    if (*(void **) (racer + 0x550) == NULL && D_800A4FC4 == 0) {
        *(void **) (racer + 0x550) = func_80054530_iiiffr(0x18, 3, 5, 75.0f, 175.0f);
    }
    if (*(void **) (racer + 0x554) == NULL) {
        coronaHeader.active = 1;
        coronaHeader.spriteID = -1;
        coronaHeader.size = 0;
        coronaHeader.rotation[0] = 0;
        coronaHeader.rotation[1] = 0;
        coronaHeader.rotation[2] = 0;
        coronaHeader.colour[0] = 0xC0;
        coronaHeader.colour[1] = 0xC0;
        coronaHeader.colour[2] = 0xFF;
        coronaHeader.colour[3] = 0;
        coronaHeader.unk1A = 0xFA;
        coronaHeader.unk1C = 0xFA;
        coronaHeader.attachPoint = -1;
        coronaHeader.visible = 1;
        coronaHeader.offset[0] = 0.0f;
        coronaHeader.offset[1] = 0.0f;
        coronaHeader.offset[2] = 0.0f;
        *(void **) (racer + 0x554) = corona_add(NULL, &coronaHeader);
    }
    if (((Racer *) racer)->light == NULL) {
        lightHeader.unk0 = 1;
        lightHeader.unk1 = 3;
        lightHeader.unk2 = 0x40;
        lightHeader.unk4 = 0;
        lightHeader.unk3 = -1;
        lightHeader.homeX = 0;
        lightHeader.homeY = 0;
        lightHeader.homeZ = 0;
        lightHeader.intensity = 255;
        lightHeader.radius = 0x96;
        lightHeader.unkE = 0x96;
        lightHeader.colourCycleID = -1;
        lightHeader.unk16 = 0;
        lightHeader.unk17 = 0;
        ((Racer *) racer)->light = light_add_from_object_header(NULL, &lightHeader);
    }
    if (*(u8 **) (racer + 0x55C) == NULL) {
        entry.objectID = 0xAC;
        entry.x = 0;
        entry.y = 0;
        entry.z = 0;
        entry.size = 0xC;
        *(u8 **) (racer + 0x55C) = func_80005F14(&entry, 1);
        *(u8 **) (*(u8 **) (racer + 0x55C) + 0x88) = obj;
        *(void **) (*(u8 **) (racer + 0x55C) + 0x3C) = NULL;
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0xC) = *(f32 *) (obj + 0xC);
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0x10) = *(f32 *) (obj + 0x10);
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0x14) = *(f32 *) (obj + 0x14);
        *(f32 *) (*(u8 **) (racer + 0x55C) + 0x14) = *(f32 *) (obj + 0x14); // (z twice, as in the ROM)
        *(s16 *) (*(u8 **) (racer + 0x55C) + 0x2E) = *(s16 *) (obj + 0x2E);
    }
    racer[2] = 0;
    racer[3] = 0;
    ((Racer *) racer)->breathTimer = 0;
    ((Racer *) racer)->breathNow = 0;
    ((Racer *) racer)->held = NULL;
    *(s16 *) (racer + 0x58C) = 0;
    *(s16 *) (racer + 0x592) = 0;
    ((Racer *) racer)->breathPhase = 0;
    ((Racer *) racer)->breathLevel = 0.f;
    racer[0x585] = chr[0x70];
    racer[0x5EE] = 0;
}
#endif

/* JFG: a character's record in the game state (0x76 bytes; 45750.c's CharacterData, char_record_lookup) */
typedef struct CharSave2B {
    /* 0x00 */ s16 health;
    /* 0x02 */ u8 pad2[2];
/* Port: IDO lays bit-fields out from the top bit, host compilers from the low bit; a host build (PORT_HOST)
   declares the pair the other way round, so level is still the halfword's top 11 bits. */
#ifdef PORT_HOST
    /* 0x04 */ u16 unk4_lo : 5;
    /* 0x04 */ u16 level : 11;
#else
    /* 0x04 */ u16 level : 11;
    /* 0x04 */ u16 unk4_lo : 5;
#endif
    /* 0x06 */ u8 pad6[0xC - 0x6];
    /* 0x0C */ s16 unkC[4];
    /* 0x14 */ s16 ammo[16]; // per weapon
    /* 0x34 */ s16 unk34[16];
    /* 0x54 */ u8 unk54[16]; // per weapon
    /* 0x64 */ u16 worlds;   // one bit per world
    /* 0x66 */ u8 items[8];
    /* 0x6E */ u8 pad6E[2];
    /* 0x70 */ u8 weapon;
    /* 0x71 */ u8 pad71[5];
} CharSave2B;

/* JFG: the parts of the game state (get_settings; 45750.c's GameStats) func_80032A48 uses */
typedef struct GameSave2B {
    /* 0x000 */ u8 slot; // the character record in use (& 3)
    /* 0x001 */ u8 pad1[0x15C - 0x1];
    /* 0x15C */ CharSave2B chars[4];
    /* 0x334 */ u8 pad334[0x514 - 0x334];
    /* 0x514 */ u32 unk514; // two frame counters, stopped at 0xF0000000
    /* 0x518 */ u32 unk518;
} GameSave2B;

/* JFG: one of the player's hit spheres (0x34 bytes; 7A7D0.c's) */
typedef struct PlayerHitSet2B {
    /* 0x00 */ u8 pad0[0x30];
    /* 0x30 */ u32 unk31 : 1;
    /* 0x30 */ u32 flagged : 1; // set on every sphere while the racer's unk5C8 runs
    /* 0x30 */ u32 unk0 : 30;
} PlayerHitSet2B;

/* JFG: the player object's interaction block (its 0x4C) */
typedef struct PlayerInteract2B {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 health;
    /* 0x08 */ u8 pad8[0x32 - 0x8];
    /* 0x32 */ s16 numSets;
    /* 0x34 */ u8 pad34[0x40 - 0x34];
    /* 0x40 */ PlayerHitSet2B * N64P sets;
} PlayerInteract2B;

/* JFG: a flag byte of the racer's unk564 object (0x622) */
typedef struct PlayerFlags622 {
    u8 unk7 : 1;
    u8 unk6 : 1;
    u8 fireUp : 1; // the fire button is up
    u8 unk0 : 5;
} PlayerFlags622;

extern u8 * N64P D_800A18B0;  // the button map in use: +0 the fire button
extern u8 D_800A18B4[]; // the two button maps
extern u8 D_800A18D8[];
extern u8 D_800A4FD8;   // the multiplayer game type
extern u8 D_800A4FB4;
void *get_settings(void);
void *cam_get_cameras(void);
u8 options_player_toggle_get(s32 player);
s32 leveltable_world(s32 level);
void level_goto(s32 level, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5);
s16 pending_level_character(void);
u8 menu_mode_get(void);
void func_800468A4(s32 arg0);
s32 runlink_module_loaded(s32 index);
s32 multiplayer_score_kill(void *killer, void *victim);
void player_input_lock_set(s32 arg0);
void player_aim_origin_get(u8 *obj, Racer *racer, f32 *x, f32 *y, f32 *z);
void racer_ease_to_target(u8 *obj, f32 rate);
void light_intensity_set(void *light, u8 intensity);
void light_enable(void *light);
void light_disable(void *light);
s32 func_80054530_ret();
/* The module trap with floats in a1-a3 (aliases in undefined_syms.us.txt). */
s32 func_80054530_ifffppr(s32 arg0, f32 x, f32 y, f32 z, s32 *arg4, f32 *arg5);
void func_80054530_pfffi(void *arg0, f32 x, f32 y, f32 z, s32 arg4);
void func_80054530_pf(void *arg0, f32 arg1);

#ifdef NON_MATCHING
/* JFG: the per-frame player update: game timers, the player's camera and button map, a pending level exit (its
 * world marked visited), the hit-sphere flag timer, damage taken over time, the character's module update, the
 * held object, the module objects and light that follow the player, and the record's health and counters.
 * NON_MATCHING: first body (written from the ROM; checked equal to it by simulation). */
void func_80032A48(u8 *obj, s32 updateRate) {
    /* (declared in the order of the ROM's stack words: entry 0x80, chr 0x78, held 0x70, light 0x60, settings 0x58,
     * level 0x54, ratio 0x44; the others stay in registers) */
    Racer *racer;
    s32 n;
    UNUSED s32 pad1;
    u8 *entry;
    UNUSED s32 pad2;
    CharSave2B *chr;
    UNUSED s32 pad3;
    u8 *held;
    s32 weapon;
    u8 *model;
    PlayerInteract2B *interact;
    u8 *light;
    f32 rate;
    GameSave2B *settings;
    s32 level;
    f32 decay;
    PlayerHitSet2B *set;
    s16 health;
    f32 ratio;

    settings = get_settings();
    racer = *(Racer **) (obj + 0x68);
    if (racer->player == 0) {
        if (settings->unk514 < 0xF0000000) {
            settings->unk514 += updateRate;
        }
        if (settings->unk518 < 0xF0000000) {
            settings->unk518 += updateRate;
        }
    }
    D_800F6DC0 = cam_get_cameras();
    n = camera_count_get() - 1;
    if (racer->player < n) {
        n = racer->player;
    }
    D_800F6DC0 = (Transform2BAA0 *) D_800F6DC0 + n;
    if (options_player_toggle_get(racer->player)) {
        D_800A18B0 = D_800A18D8;
    } else {
        D_800A18B0 = D_800A18B4;
    }
    racer->flags.useOverride = 0;
    racer->unk3 = racer->unk2;
    if (!func_80054530_ret() && func_80048E2C(0, 1000) >= 0x3DF) {
        (*(PlayerInteract2B **) (obj + 0x4C))->health -= 0x40;
    }
    if (racer->unkF4 != NULL) {
        if ((*(PlayerInteract2B **) (obj + 0x4C))->health >= 0x100) {
            entry = *(u8 **) (racer->unkF4 + 0x3C);
            level = entry[0xA];
            if (entry[0xB] != 0xFF) {
                level |= entry[0xB] << 8;
            }
            if ((s8) entry[0x14] != -1) {
                CharSave2B *save = &settings->chars[settings->slot & 3]; // block-scoped: the ROM spills it below

                if (save->worlds & (1 << (s8) entry[0x14])) {
                    save->worlds |= 1 << leveltable_world(save->level);
                    level_goto(0, 0, 0, 0x11, 1, 1);
                } else {
                    save->worlds |= 1 << leveltable_world(save->level);
                    save->worlds |= 1 << (s8) entry[0x14];
                    n = pending_level_character();
                    level_goto(level, n, (s8) entry[0xC], menu_mode_get(), (s8) entry[0x1A], 1);
                    if ((s8) entry[0x16] != -1) {
                        func_800468A4((s8) entry[0x16]);
                    }
                }
            } else {
                n = pending_level_character();
                level_goto(level, n, (s8) entry[0xC], menu_mode_get(), (s8) entry[0x1A], 1);
            }
            racer->unk5C8 = 60;
            if ((s8) entry[0x16] != -1) {
                func_800468A4((s8) entry[0x16]);
            }
            racer->unk196 = 0;
            free_object(racer->unkF4);
        }
        racer->unkF4 = NULL;
    }
    if (racer->unk1F9 && racer->unk5C8 < 10) {
        racer->unk5C8 = 10;
    }
    if (racer->unk1FC == -2) {
        racer->unk1FC = -1;
        if (runlink_module_loaded(0xB) && func_80054530_ret(0, 0)) {
            racer->unk1FE = func_80054530_ifffppr(0, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10),
                                                  *(f32 *) (obj + 0x14), &racer->unk200, &racer->unk204);
            racer->unk1FC = 0;
        }
    }
    if (racer->unk564 != NULL) {
        ((PlayerFlags622 *) ((u8 *) racer->unk564 + 0x622))->fireUp = !(*(s32 *) D_800A18B0 & gPlayerButtonsHeld);
        func_80054530_pfffi(racer->unk564, racer->overridePos[0], racer->overridePos[1], racer->overridePos[2],
                            updateRate);
    }
    if (racer->unk56F > 0) {
        if (racer->unk5C8 <= 0 && racer->character != 1 && racer->character != 5) {
            n = (updateRate < racer->unk56F) ? updateRate : racer->unk56F;
            interact = *(PlayerInteract2B **) (obj + 0x4C);
            health = interact->health;
            interact->health = health - n * 16;
            racer->unk56F -= n;
            if (D_800A4FC4 && (*(PlayerInteract2B **) (obj + 0x4C))->health < 0x100 && health >= 0x100) {
                if (racer->unk570 != NULL) {
                    multiplayer_score_kill(racer->unk570, obj);
                } else {
                    multiplayer_score_kill(obj, obj);
                }
            }
        } else {
            racer->unk56F = 0;
        }
    }
    if (racer->unk56F <= 0) {
        racer->unk570 = NULL;
    }
    if ((D_800A4FC4 && D_800A4FD8 == 4) || D_800A4FB4) {
        if (func_80054530_ret()) {
            player_input_lock_set(1);
        }
    }
    if (racer->unkFC != 0) {
        switch (*(u8 *) &racer->character) {
            case 0:
            case 4:
                func_80054530(obj, updateRate);
                break;
            case 1:
            case 5:
                func_80054530(obj, updateRate);
                break;
            case 2:
            case 6:
                func_80054530(obj, updateRate);
                break;
        }
    } else {
        switch (*(u8 *) &racer->character) {
            case 0:
            case 4:
                func_80054530(obj, updateRate);
                break;
            case 1:
            case 5:
                func_80054530(obj, updateRate);
                break;
            case 2:
            case 6:
                func_80054530(obj, updateRate);
                break;
            case 3:
            case 7:
                func_80054530(obj, updateRate);
                break;
        }
    }
    held = racer->held;
    if (held != NULL) {
        player_aim_origin_get(obj, racer, (f32 *) (held + 0xC), (f32 *) (held + 0x10), (f32 *) (held + 0x14));
        *(s16 *) (held + 0x2E) = *(s16 *) (obj + 0x2E);
    }
    if (racer->unk149) {
        decay = func_80049BEC(0.9f, updateRate);
        racer->pushX *= decay;
        racer->pushZ *= decay;
    }
    if (racer->unk564 != NULL) {
        func_80054530(racer->unk564);
        func_80054530(racer->unk564);
    }
    if (racer->unk10E != 0) {
        racer->unk10E -= updateRate;
        if (racer->unk10E < 0) {
            racer->unk10E = 0;
        }
    } else {
        /* NOT PORTABLE: enemy_module_notify takes the object's address as an s32 */
        enemy_module_notify((s32) obj, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14), 4, 1, 0);
    }
    if (racer->unk4C != racer->unk48) {
        racer_ease_to_target((u8 *) racer, updateRate);
    }
    rate = updateRate;
    if (racer->unk5C8 != 0) {
        interact = *(PlayerInteract2B **) (obj + 0x4C);
        set = interact->sets;
        if (!set->flagged) {
            n = interact->numSets;
            do {
                set->flagged = 1;
                set++;
            } while (--n > 0);
        }
        racer->unk5C8 -= updateRate;
        if (racer->unk5C8 <= 0) {
            racer->unk5C8 = 0;
            /* (as in the ROM: when the spheres were flagged above in this same frame, this walks on from the end of
             * the list instead of its start) */
            n = interact->numSets;
            do {
                set->flagged = 0;
                set++;
            } while (--n > 0);
        }
    }
    set_active_camera(racer->player);
    player_camera_update(obj, racer, rate);
    player_input_lock_set(0);
    chr = (CharSave2B *) char_record_lookup(racer->player, racer->character & 3);
    if (racer->unk586 < 0) {
        racer->unk586 += updateRate * 8;
    }
    if (racer->unk586 > 0) {
        racer->unk586 -= updateRate * 8;
    }
    if (racer->unk588 < 0) {
        racer->unk588 += updateRate * 4;
    }
    if (racer->unk588 > 0) {
        racer->unk588 -= updateRate * 4;
    }
    if (racer->unk58A < 0) {
        racer->unk58A += updateRate * 2;
    }
    if (racer->unk58A > 0) {
        racer->unk58A -= updateRate * 2;
    }
    if (osCicId != 6105 && func_80048E2C(0, 10000) >= 0x270C) {
        chr->ammo[chr->weapon] = 0;
    }
    chr->unkC[0] = racer->unk586;
    chr->unkC[1] = racer->unk588;
    chr->unkC[2] = racer->unk58A;
    chr->health = (*(PlayerInteract2B **) (obj + 0x4C))->health;
    if (racer->unk550 != NULL && racer->unk10D == 0) {
        if (racer->flags.unk31 && chr->weapon == 3) {
            ratio = (f32) racer->unk53E / (f32) (chr->unk54[3] << 5);
        } else {
            ratio = 0.0f;
            if (racer->unkF0 != NULL) {
                audspat_point_stop(racer->unkF0);
            }
        }
        func_80054530_pf(racer->unk550, ratio);
        func_80054530(racer->unk550, updateRate);
        if (racer->unk554 != NULL) {
            *(f32 *) (racer->unk554 + 0xC) = racer->overridePos[0];
            *(f32 *) (racer->unk554 + 0x10) = racer->overridePos[1];
            *(f32 *) (racer->unk554 + 0x14) = racer->overridePos[2];
            racer->unk554[0x3B] = (s32) (64.0f * ratio);
        }
    }
    light = racer->light;
    if (light != NULL) {
        if (racer->flags.unk25) {
            *(f32 *) (light + 0x18) = racer->overridePos[0];
            *(f32 *) (light + 0x1C) = racer->overridePos[1];
            *(f32 *) (light + 0x20) = racer->overridePos[2];
            light_intensity_set(light, 0xFF);
            light_enable(light);
        } else {
            light_intensity_set(light, 0);
            light_disable(light);
        }
    }
    if (racer->unk55C != NULL) {
        *(f32 *) (racer->unk55C + 0xC) = *(f32 *) (obj + 0xC);
        *(f32 *) (racer->unk55C + 0x10) = *(f32 *) (obj + 0x10);
        *(f32 *) (racer->unk55C + 0x14) = *(f32 *) (obj + 0x14);
        *(s16 *) (racer->unk55C + 0x2E) = *(s16 *) (obj + 0x2E);
    }
    if (racer->attachment != NULL) {
        *(f32 *) (racer->attachment + 0xC) = racer->overridePos[0];
        *(f32 *) (racer->attachment + 0x10) = racer->overridePos[1];
        *(f32 *) (racer->attachment + 0x14) = racer->overridePos[2];
        *(s16 *) (racer->attachment + 0x0) = racer->unk1CA;
        *(s16 *) (racer->attachment + 0x2) = racer->unk1CC;
        *(s16 *) (racer->attachment + 0x2E) = *(s16 *) (obj + 0x2E);
    }
    if (*(u8 **) (obj + 0x60) != NULL && (model = *(u8 **) (*(u8 **) (obj + 0x60) + 4)) != NULL) {
        weapon = chr->weapon;
        if (weapon >= 9 ||
            ((racer->unk1FA || racer->unk568 == 4) && racer->character != 2 && racer->character != 6)) {
            weapon = 8;
        }
        if (weapon < *(s8 *) (*(u8 **) (model + 0x40) + 0x1F)) {
            held = (*(u8 ***) (model + 0x6C))[weapon];
            if (held != NULL) {
                held[0xA] = updateRate;
            }
            *(f32 *) (model + 0xC) = racer->overridePos[0];
            *(f32 *) (model + 0x10) = racer->overridePos[1];
            *(f32 *) (model + 0x14) = racer->overridePos[2];
            *(s16 *) (model + 0x0) = racer->unk1CA;
            *(s16 *) (model + 0x4) = 0;
            *(s16 *) (model + 0x2) = racer->unk1CC;
        }
    }
    if (racer->character == 3 || racer->character == 7) {
        decay = func_80049BEC(0.9f, updateRate);
        racer->unk354 *= decay;
        if (-0.1f < racer->unk354 && racer->unk354 < 0.1f) {
            racer->unk354 = 0.0f;
        }
        racer->unk35C *= decay;
        if (-0.1f < racer->unk35C && racer->unk35C < 0.1f) {
            racer->unk35C = 0.0f;
        }
    } else {
        racer->unk354 = 0.0f;
        racer->unk35C = 0.0f;
    }
    racer->unk536 = 0;
    racer->unk358 = 0.0f;
}
#else
INCLUDE_ASM("asm/nonmatchings/2BAA0", func_80032A48);
#endif

extern u8 D_800A4FC4;
extern u8 D_800A4FEC;
extern s8 D_800FED63[][0xA0];
u8 player_count_get(void);
void func_80048518(s32 arg0);
u16 input_pressed(s32 player);
void player_restart(s32 arg0, s8 *player);

/* Restarts the player when one of its restart buttons is pressed (0x80033920). */
void player_restart_on_press(s32 arg0, s8 *player) {
    u32 buttons;

    if (player_count_get() == 1) {
        func_80048518(10);
    }
    buttons = input_pressed(*player);
    if (D_800A4FC4 != 0 && (D_800FED63[*player][0] == 0 || D_800A4FEC != 0)) {
        buttons = 0;
    }
    if (buttons & 0xF00F) {
        player_restart(arg0, player);
    }
}

u8 **objGetObjList(s32 *start, s32 *end);
s32 obj_dist_racer(f32 x, f32 y, f32 z, f32 radius, s32 is2dCheck, u8 **sortObj);
void level_next_select(void);

/* JFG: restart a player: refill the current weapon and clear its 0x0 and its object's 0x4C->0x6; in multiplayer
 * respawn it at a random respawn point (object 6) with no other player near, else at its own position.
 * The candidate list really is 4 entries in the original frame (more respawn points overrun it into the
 * locals around it, as in the ROM). */
void player_restart(s32 owner, s8 *player) {
    s32 start;
    s32 end;
    u8 *near[8];
    u8 **list;
    u8 *obj;
    s32 n;
    s32 count;
    u8 *candidates[4];
    u8 *chr;

    chr = char_record_lookup(player[0], player[1]);
    *(u16 *) (chr + 0x14) = *(u16 *) (chr + 0x34);
    *(s16 *) (*(u8 **) ((u8 *) owner + 0x4C) + 6) = 0;
    *(s16 *) chr = 0;
    if (player_count_get() >= 2) {
        list = objGetObjList(&start, &end);
        n = 0;
        while (start < end) {
            obj = list[start++];
            if (*(s16 *) (obj + 0x48) == 6) {
                count = obj_dist_racer(*(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14), 32.0f, 0,
                                       near);
                if (count == 0 || (count == 1 && near[0] == (u8 *) owner)) {
                    candidates[n++] = obj;
                }
            }
        }
        if (n == 0) {
            obj = (u8 *) owner;
        } else if (n == 1) {
            obj = candidates[0];
        } else {
            obj = candidates[rand_range(0, n - 1)];
        }
        player_respawn_at((u8 *) owner, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10), *(f32 *) (obj + 0x14),
                          *(s16 *) (obj + 0), *(s16 *) (obj + 2), *(s16 *) (obj + 4));
    } else {
        level_next_select();
    }
}

u8 options_player_toggle_get(s32 player);
s32 camera_follow_get(void);
void *view_override_get(void);

/* JFG: counts unk19C up by rate (to 40, or 64 when arg1's 0x70 is 7 in states 11/5) while the 0x540 low bits
 * are set and nothing blocks it, otherwise down by 16*rate to 0. */
#ifdef PORT_HOST
/* Port: the ROM reads the flag word's aim lock as the low four bits of its first halfword (IDO puts bit-fields
 * from the top bit, so aimLock is bits 19-16 of the big-endian word). On the little-endian host that halfword's
 * low bits are unk31, unk30 and weaponDir, so the host build reads the bit-field. */
void player_charge_meter_update(Racer *racer, u8 *arg1, s32 rate) {
    s32 enabled = racer->flags.aimLock;
    s32 limit;

    if (options_player_toggle_get(racer->player) != 0) {
        enabled = 0;
    }
    limit = 40;
    if ((racer->character & 3) == 3) {
        enabled = 0;
    }
    if (racer->unk568 == 11 || racer->unk568 == 5) {
        enabled = 1;
        if (arg1 != NULL && arg1[0x70] == 7) {
            limit = 64;
        }
    } else if (racer->unk568 == 8 || racer->unk568 == 6 || racer->unk568 == 7 || racer->unk568 == 4) {
        enabled = 0;
    } else if (camera_follow_get() != 0) {
        enabled = 0;
    }
    if (racer->unk19D != 0 || racer->unk1F9 != 0 || racer->unk1FA != 0 || racer->unk198 != 0) {
        enabled = 0;
    }
    if (enabled && view_override_get() == 0) {
        racer->unk19C += rate;
        if (limit < racer->unk19C) {
            racer->unk19C = limit;
        }
    } else if (racer->unk19C != 0) {
        racer->unk19C -= rate * 16;
        if (racer->unk19C < 0) {
            racer->unk19C = 0;
        }
    }
}
#else
void player_charge_meter_update(Racer *racer, u8 *arg1, s32 rate) {
    s32 enabled = *(u16 *) &racer->flags & 0xF;
    s32 limit;

    if (options_player_toggle_get(racer->player) != 0) {
        enabled = 0;
    }
    limit = 40;
    if ((racer->character & 3) == 3) {
        enabled = 0;
    }
    if (racer->unk568 == 11 || racer->unk568 == 5) {
        enabled = 1;
        if (arg1 != NULL && arg1[0x70] == 7) {
            limit = 64;
        }
    } else if (racer->unk568 == 8 || racer->unk568 == 6 || racer->unk568 == 7 || racer->unk568 == 4) {
        enabled = 0;
    } else if (camera_follow_get() != 0) {
        enabled = 0;
    }
    if (racer->unk19D != 0 || racer->unk1F9 != 0 || racer->unk1FA != 0 || racer->unk198 != 0) {
        enabled = 0;
    }
    if (enabled && view_override_get() == 0) {
        racer->unk19C += rate;
        if (limit < racer->unk19C) {
            racer->unk19C = limit;
        }
    } else if (racer->unk19C != 0) {
        racer->unk19C -= rate * 16;
        if (racer->unk19C < 0) {
            racer->unk19C = 0;
        }
    }
}
#endif

extern s16 D_800A2DB0;

/* JFG: hysteresis on the angle between angle and the player's 0x11C: unk569 is set when it leaves +-wide (and
 * options_player_toggle_get is 0) and cleared inside +-narrow or after 30 frames; *out = min(*out, near or far limit). */
#ifdef PORT_HOST
/* Port: twin of the function below. The ROM tests the aim lock as the low four bits of the flag word's first
   halfword; on the little-endian host those are unk31, unk30 and weaponDir, so the host build reads the
   bit-field. */
void player_turn_limit_update(UNUSED s32 arg0, Racer *racer, f32 *out, s16 angle, s16 narrow, s16 wide, f32 limit,
                   f32 turnLimit) {
    s16 diff = angle - racer->unk11C;

    if (racer->unk569) {
        if (-narrow < diff && diff < narrow) {
            racer->unk569 = 0;
        }
        if (!(racer->flags.aimLock)) {
            D_800A2DB0++;
            if (D_800A2DB0 >= 30) {
                racer->unk569 = 0;
            }
        } else {
            D_800A2DB0 = 0;
        }
    } else if (racer->flags.aimLock) {
        if (options_player_toggle_get(racer->player) == 0 && (diff < -wide || wide < diff)) {
            racer->unk569 = 1;
        }
    }
    if (racer->unk569) {
        if (turnLimit < *out) {
            *out = turnLimit;
        }
    } else if (limit < *out) {
        *out = limit;
    }
}
#else
void player_turn_limit_update(UNUSED s32 arg0, Racer *racer, f32 *out, s16 angle, s16 narrow, s16 wide, f32 limit,
                   f32 turnLimit) {
    s16 diff = angle - racer->unk11C;

    if (racer->unk569) {
        if (-narrow < diff && diff < narrow) {
            racer->unk569 = 0;
        }
        if (!(*(u16 *) &racer->flags & 0xF)) {
            D_800A2DB0++;
            if (D_800A2DB0 >= 30) {
                racer->unk569 = 0;
            }
        } else {
            D_800A2DB0 = 0;
        }
    } else if (*(u16 *) &racer->flags & 0xF) {
        if (options_player_toggle_get(racer->player) == 0 && (diff < -wide || wide < diff)) {
            racer->unk569 = 1;
        }
    }
    if (racer->unk569) {
        if (turnLimit < *out) {
            *out = turnLimit;
        }
    } else if (limit < *out) {
        *out = limit;
    }
}
#endif

/* The module trap called for a result (`func_80054530_ret` in undefined_syms.us.txt). */
s32 func_80054530_ret();

/* JFG: calls the character's module handler (0/4, 1/5 and 2/6 each their own) and returns its result; 1 for
   any other character (0x80033ED4). */
s32 character_module_handler_call(u8 *obj, u8 *racer) {
    switch (racer[1]) {
        case 0:
        case 4:
            return func_80054530_ret(obj, racer);
        case 1:
        case 5:
            return func_80054530_ret(obj, racer);
        case 2:
        case 6:
            return func_80054530_ret(obj, racer);
    }
    return 1;
}

s32 func_80033F4C(s32 weapon) {
    if (weapon == 8 || weapon == 10 || weapon == 11 || weapon == 12 || weapon == 13 || weapon == 14) {
        return 1;
    }
    if (weapon == 9) {
        return 2;
    }
    return 0;
}

/* JFG: step an angle from `from` towards `to` by the fraction t, the short way round (0x80033FA4). */
s16 angle_lerp(s16 from, s16 to, f32 t) {
    s32 diff = (to - from) & 0xFFFF;
    s32 back = (from - to) & 0xFFFF;

    if (back < diff) {
        diff = -back;
    }
    return from + (s32) (diff * t);
}

s32 *get_misc_asset(s32 index);

void func_80034018(s8 *racer) {
    f32 *speeds;
    f32 *scales;

    scales = (f32 *) get_misc_asset(1);
    speeds = (f32 *) get_misc_asset(2);
    D_800F6DC4 = scales[racer[1] & 3] * speeds[racer[0x575]];
    if ((u8) racer[0x194] == 1) {
        D_800F6DC4 = 0.0f;
    }
}

/* JFG: (table(b) - table(a)) / div, the table sampled in steps of 0.1 with linear interpolation. */
f32 table_lerp_diff(f32 a, f32 b, f32 *table, f32 div) {
    s32 i;
    f32 hi;

    b *= 10.0f;
    i = b;
    b -= i;
    hi = table[i] + (table[i + 1] - table[i]) * b;
    a *= 10.0f;
    i = a;
    a -= i;
    hi -= table[i] + (table[i + 1] - table[i]) * a;
    return hi / div;
}

extern u8 D_800A2DB4;
void func_800496B0(s32, s16 *, void *, u8 *);

void func_80034164(s16 *pos, u8 *obj) {
    s16 v[3];

    v[0] = pos[0];
    v[1] = pos[1];
    v[2] = 0;
    func_800496B0(3, v, &D_800A2DB4, obj + 0x18);
}

void obj_spawn_particle(u8 *obj, s32 updateRate);
s32 func_8004966C(s16 angle); /* sine of a 16-bit angle (fixed point) */
void effect_mesh_set_uvs(void *handle, s16 pitch);
void effect_mesh_update(void *handle, s16 value, s32 volume);

/* JFG: the player's four engine-like loops (0x598, state at 0x5B8, volume 0x5AC, phase 0x5A8): 0 waits for its
 * bit in 0x14A (spawning particles), 1 fades in, 2 plays (wobbling with the phase), 3 fades out. */
void player_loop_sounds_update(u8 *obj, u8 *racer, s32 emitOn, s32 emitStart, s32 updateRate) {
    s32 i;
    s32 bit;
    void *handle;
    u8 *p;
    s32 volume;
    s32 phase;
    s32 value;
    u8 *thing;
    s32 saved;
    u8 *q;

    thing = NULL;
    if (*(u8 ***) (obj + 0x78) != NULL && (thing = **(u8 ***) (obj + 0x78)) != NULL) {
        if (updateRate * 8 < thing[0x3B]) {
            thing[0x3B] -= updateRate * 8;
        } else {
            thing[0x3B] = 0;
        }
    }
    for (i = 0, bit = 1, q = racer; i < 4; i++, q += 4, bit <<= 1) {
        handle = *(void **) (q + 0x598);
        p = racer + i;
        if (handle == NULL) {
            continue;
        }
        value = *(s16 *) ((u8 *) handle + 0x20);
        volume = p[0x5AC];
        phase = (s8) p[0x5A8];
        switch (p[0x5B8]) {
            case 0:
                volume = 0;
                if (((s8 *) racer)[0x14A] & bit) {
                    saved = *(s32 *) (obj + 0x84);
                    *(s32 *) (obj + 0x84) = emitStart;
                    obj_spawn_particle(obj, 2);
                    *(s32 *) (obj + 0x84) = saved;
                    p[0x5B8] = 1;
                }
                break;
            case 1:
                volume += updateRate * 32;
                value = (*(s16 *) ((u8 *) handle + 0x20) * volume) >> 7;
                if (volume >= 256) {
                    volume = 255;
                    if (thing != NULL) {
                        thing[0x3B] = 0x80;
                    }
                    if (((s8 *) racer)[0x14A] & bit) {
                        p[0x5B8] = 2;
                    } else {
                        p[0x5B8] = 3;
                    }
                }
                break;
            case 2:
                volume += updateRate * 16;
                if (volume >= 256) {
                    volume = 255;
                }
                phase += updateRate * 16;
                value = ((func_8004966C(phase << 8) + 0x18000) * ((value * volume) >> 8)) >> 16;
                *(s32 *) (obj + 0x84) = emitOn;
                if (!(((s8 *) racer)[0x14A] & bit)) {
                    p[0x5B8] = 3;
                }
                break;
            case 3:
                volume -= updateRate * 8;
                if (volume <= 0) {
                    volume = 0;
                    p[0x5B8] = 0;
                    break;
                }
                phase += updateRate * 16;
                value = ((func_8004966C(phase << 8) + 0x18000) * ((value * volume) >> 8)) >> 16;
                if (((s8 *) racer)[0x14A] & bit) {
                    p[0x5B8] = 2;
                }
                break;
        }
        p[0x5AC] = volume;
        p[0x5A8] = phase;
        if (volume != 0) {
            effect_mesh_set_uvs(handle, (s8) p[0x5A8] << 8);
            effect_mesh_update(handle, value, p[0x5AC]);
        }
    }
}

/* JFG: turns the angles at obj[2] and obj[1] towards pos (rotated by -obj[0]) when the character is in an aiming
   state (characters 0/1: state 0x568 is 2 or 10; 2/3: a pose flag bit), plus the offsets at 0x120/0x11E, eased
   with 0.96 per frame. */
void player_aim_angles_ease(s16 *obj, u8 *racer, f32 *pos, s32 updateRate) {
    UNUSED s32 pad[2];
    f32 sinA;
    f32 cosA;
    f32 x;
    f32 y;
    f32 z;
    s16 yaw;
    s16 pitch;
    s32 aim;

    aim = 0;
    switch (racer[1]) {
        case 0:
        case 4:
            if (racer[0x568] == 2 || racer[0x568] == 10) {
                aim = 1;
            }
            break;
        case 1:
        case 5:
            if (racer[0x568] == 2 || racer[0x568] == 10) {
                aim = 1;
            }
            break;
        case 2:
        case 6:
            if (racer[0x532] & (*(u8 **) (racer + 0x360))[5]) {
                aim = 1;
            }
            break;
        case 3:
        case 7:
            if (racer[0x532] & (*(u8 **) (racer + 0x360))[5]) {
                aim = 1;
            }
            break;
    }
    yaw = 0;
    pitch = 0;
    if (aim) {
        sinA = func_80049C34(-obj[0]);
        cosA = func_80049C30(-obj[0]);
        y = pos[1];
        x = pos[0] * cosA + pos[2] * sinA;
        z = pos[2] * cosA - pos[0] * sinA;
        yaw = func_80049C84(-x, y);
        pitch = func_80049C84(z, y);
    }
    yaw += *(s16 *) (racer + 0x120);
    pitch += *(s16 *) (racer + 0x11E);
    obj[2] = angle_lerp(obj[2], yaw, 1.0f - func_80049BEC(0.96f, updateRate));
    obj[1] = angle_lerp(obj[1], pitch, 1.0f - func_80049BEC(0.96f, updateRate));
}

extern u8 * N64P D_800A18B0;
f32 func_80049C34(s32 angle);
f32 func_80049C30(s32 angle);

/* JFG: the quick turn: when the stick points more than `wide` away from the player's facing (*angle), start a turn
 * towards the object's angle (moving backwards fast: a reverse turn, *out = 1); while turning, *speed follows the
 * stick in the turn's frame, and the turn ends within `wide` of the start or `narrow` of the object's angle */
void player_quick_turn(s16 *obj, Racer *racer, f32 *speed, s16 *angle, s16 wide, s16 narrow, s32 *out, f32 scale) {
    f32 sinA;
    f32 cosA;
    f32 s;
    f32 c;
    f32 x;
    f32 y;
    s16 diff;
    s32 two = 2; // kept in one register for the state test and both unk576 stores

    *out = 0;
    if ((*(s32 *) (D_800A18B0 + 0xC) & gPlayerButtonsPressed) || racer->unk569 != 0 ||
        (racer->unk1F4 != 0 && options_player_toggle_get(racer->player) == 0) || (racer->unk568 != 0 && racer->unk568 != two)) {
        racer->unk13E = 0;
        return;
    }
    if (racer->unk13E == 0) {
        diff = *obj - *angle;
        if (diff < -wide || wide < diff) {
            racer->unk13C = *obj;
            racer->unk13E = 1;
            racer->unk13F = 0;
            if (racer->velX < -2.5f) {
                racer->unk576 = two;
                racer->unk13F = 1;
                *out = 1;
            }
        }
        return;
    }
    if (racer->unk13F) {
        racer->unk576 = two;
        *speed = 0.0f;
    } else {
        s = -func_80049C34(racer->unk13C);
        c = -func_80049C30(racer->unk13C);
        sinA = func_80049C34(*obj);
        cosA = func_80049C30(*obj);
        x = gPlayerStickX;
        y = -gPlayerStickY;
        s *= x * cosA + y * sinA;
        c *= y * cosA - x * sinA;
        *speed = sqrtf(s * s + c * c) * scale;
    }
    diff = racer->unk13C - *angle;
    if (-wide < diff && diff < wide) {
        racer->unk13E = 0;
    }
    diff = *angle - *obj;
    if (-narrow < diff && diff < narrow) {
        racer->unk13E = 0;
    }
    if (racer->unk13E == 0) {
        if (*speed > 0.0f) {
            *speed = -*speed;
        }
        if (racer->velX > 0.0f) {
            racer->velX = -racer->velX;
        }
        racer->unk576 = 0;
    }
}

// JFG: 0.0013f/0.0025f are how fast the breathing level rises and falls; 0.2f is the breath length per breath period.

/* JFG: the player's breathing: the level eases towards the speed (the larger of |velX| and |velZ|, 1 from 4 up), the
   phase advances by one breath every 180 - 130 * level frames, and a breath starts (breathNow, breathTimer) each
   time it wraps. */
void player_breath_update(Racer *racer, f32 updateRate) {
    f32 vz;
    f32 speed;

    if (racer->unk568 == 10) {
        racer->breathTimer = 0;
        racer->breathNow = 0;
    }
    speed = racer->velX;
    if (speed < 0.0f) {
        speed = -speed;
    }
    vz = racer->velZ;
    if (vz < 0.0f) {
        vz = -vz;
    }
    if (speed < vz) {
        speed = vz;
    }
    if (speed >= 4.0f) {
        speed = 1.0f;
    } else {
        speed *= 0.25f;
    }
    if (racer->breathLevel < speed) {
        vz = 0.0013f;
    } else {
        vz = 0.0025f;
    }
    racer->breathLevel += (speed - racer->breathLevel) * (1.0f - func_80049BEC(1.0f - vz, (s32) updateRate));
    racer->breathPhase += updateRate / (180.0f + -130.0f * racer->breathLevel);
    if (racer->breathPhase >= 1.0f) {
        racer->breathTimer = (180.0f + -130.0f * racer->breathLevel) * 0.2f;
        racer->breathNow = 1;
        racer->breathPhase -= 1.0f;
    } else {
        racer->breathTimer -= (s32) updateRate;
        if (racer->breathTimer < 0) {
            racer->breathTimer = 0;
        }
        racer->breathNow = 0;
    }
}

/* JFG: a pose point's record (the pose's points[i]) */
typedef struct PosePointInfo {
    /* 0x00 */ f32 pos[3];
    /* 0x0C */ f32 radius; /* its collision radius */
    /* 0x10 */ u8 flags;   /* its collision flags */
    /* 0x11 */ u8 rotate;  /* turned with the object (pose_points_update) */
} PosePointInfo;

/* (PointHit, what func_800163FC reports for one collision point, is declared above func_8002F728.) */

/* JFG: the collision fields of the racer data (the object's 0x68 block) */
typedef struct PointRacer {
    /* 0x000 */ u8 pad0[0x6C];
    /* 0x06C */ f32 pushX;
    /* 0x070 */ f32 pushZ;
    /* 0x074 */ u8 pad74[0x149 - 0x74];
    /* 0x149 */ u8 unk149; /* frames of push */
    /* 0x14A */ u8 pad14A[0x16C - 0x14A];
    /* 0x16C */ s32 unk16C;
    /* 0x170 */ u8 pad170[0x184 - 0x170];
    /* 0x184 */ s8 unk184;
    /* 0x185 */ u8 pad185[0x187 - 0x185];
    /* 0x187 */ u8 squashEvent;
    /* 0x188 */ u8 pad188[0x360 - 0x188];
    /* 0x360 */ struct {
        PosePointInfo * N64P * N64P points;
    } * N64P pose;
    /* 0x364 */ f32 points[8][3];
    /* 0x3C4 */ f32 world[8][3]; /* the pose points in the world (pose_points_update) */
    /* 0x424 */ u8 pad424[0x484 - 0x424];
    /* 0x484 */ f32 prevWorld[8][3]; /* and where they were */
    /* 0x4E4 */ u8 surface[8];
    /* 0x4EC */ u32 surfaceFlags[8];
    /* 0x50C */ u8 pad50C[0x510 - 0x50C];
    /* 0x510 */ u8 * N64P platform; /* the platform object stood on */
    /* 0x514 */ u8 * N64P squashObj;
    /* 0x518 */ s32 skipFlags;
    /* 0x51C */ s32 keepFlags;
    /* 0x520 */ u32 touchFlags; /* every point's surface flags or-ed */
    /* 0x524 */ f32 prevPos[3];
    /* 0x530 */ s8 numPoints;
    /* 0x531 */ u8 pointMask;
    /* 0x532 */ u8 groundMask;
    /* 0x533 */ u8 unk533;
    /* 0x534 */ u8 unk534;
    /* 0x535 */ u8 pad535[0x568 - 0x535];
    /* 0x568 */ u8 unk568;
} PointRacer;

s32 func_800163FC(u8 *obj, f32 *pos, f32 *prev, f32 *points, f32 *radii, f32 *offsets, u16 *flags, PointHit *hits,
                  s32 count, s32 *nearest, f32 *push);
s32 level_id(void);

#ifdef NON_MATCHING
/*
 * JFG: the player's collision. The pose points (placed by pose_points_update) are swept from where they were
 * (0x484) against the level and the objects (func_8001CE10, func_800163FC). Then it keeps per point the touch masks
 * (0x532-0x534), the surface records (0x4E4, 0x4EC, 0x520) and the platform stood on (0x510), turns the aim
 * towards the ground normal (player_aim_angles_ease), and sets a push away from a wall or an edge (0x149 frames
 * of 0x6C/0x70). Fully blocked, the object goes back to 0x524. Returns bit 0: a wall point touched, bit 1:
 * blocked, bit 2: squashed by a moving platform.
 * NOT PORTABLE: the excluded object is passed to func_8001CE10 as an s32.
 * (The fully-blocked test covers every 0xFFFF0000 case too, so the second branch never runs; as in the ROM.)
 * First body: 624/601 words, the ROM's frame (the pad fills it); count/result/side get s2/ra/t5 where the ROM
 * has s3/s2/ra, and the last copy loop computes its start from i. Equal to the ROM by simulation. 341 aligned
 * rows differ.
 */
s32 func_80034BB0(u8 *obj, PointRacer *racer, f32 updateRate) {
    u8 *stoodObj;
    s32 nearest[4];
    UNUSED s32 pad[5];
    PointHit hits[8];
    f32 points[8][3];
    f32 offsets[8][3];
    f32 radii[8];
    f32 dir[3];
    f32 push[3];
    f32 x;
    f32 y;
    f32 z;
    f32 len;
    f32 scale;
    s32 i;
    u32 bits;
    s32 side;
    s32 blocked;
    u32 touched;
    s32 edge;
    s32 count;
    u32 mask;
    s32 result;
    u8 bit;
    u16 flags[8];

    mask = racer->pointMask;
    count = racer->numPoints;
    pose_points_update(obj, (struct PoseRacer *) racer, updateRate);
    for (i = 0; i < racer->numPoints; i++) {
        points[i][0] = racer->world[i][0];
        points[i][1] = racer->world[i][1];
        points[i][2] = racer->world[i][2];
        radii[i] = racer->pose->points[i]->radius;
        flags[i] = racer->pose->points[i]->flags;
        if (mask & 1) {
            flags[i] |= 0x40;
        }
        offsets[i][0] = points[i][0] - *(f32 *) (obj + 0xC);
        offsets[i][1] = points[i][1] - *(f32 *) (obj + 0x10);
        offsets[i][2] = points[i][2] - *(f32 *) (obj + 0x14);
        mask >>= 1;
    }
    func_8001CE10(count, racer->prevWorld[0], points[0], radii, racer->skipFlags, racer->keepFlags,
                  (s32) racer->squashObj);
    touched = func_800163FC(obj, (f32 *) (obj + 0xC), racer->prevWorld[0], points[0], radii, offsets[0], flags, hits,
                            count, nearest, push);
    result = 0;
    side = 0;
    blocked = 0;
    if ((touched & 0x11110000) == 0x11110000) {
        *(f32 *) (obj + 0xC) = racer->prevPos[0];
        *(f32 *) (obj + 0x10) = racer->prevPos[1];
        *(f32 *) (obj + 0x14) = racer->prevPos[2];
        result = 2;
        blocked = 1;
    } else if ((touched & 0xFFFF0000) == 0xFFFF0000) {
        *(f32 *) (obj + 0xC) = racer->prevPos[0];
        *(f32 *) (obj + 0x10) = racer->prevPos[1];
        *(f32 *) (obj + 0x14) = racer->prevPos[2];
        result = 2;
        side = 1;
    }
    edge = -1;
    racer->groundMask = 0;
    racer->unk533 = 0;
    racer->unk534 = 0;
    racer->unk184 = 1;
    stoodObj = NULL;
    racer->squashEvent = 0;
    racer->platform = NULL;
    racer->touchFlags = 0;
    x = y = z = 0.0f;
    bits = touched;
    bit = 1;
    for (i = 0; i < count; i++) {
        if ((bits & 1) && (hits[i].kind & 1)) {
            if (hits[i].kind & 0x12) {
                if (hits[i].unk26 != 0 && (hits[i].surfaceFlags & 0xCE000000)) {
                    edge = i;
                } else {
                    racer->groundMask |= bit;
                    if ((hits[i].kind & 0x10) && (flags[i] & 0x22) && hits[i].obj != NULL) {
                        racer->platform = hits[i].obj;
                    }
                    if (((hits[i].kind & 2) && (hits[i].kind & 0x10)) || hits[i].unk27 >= 2) {
                        if (obj) {} // no code; changes register allocation (obj is the argument, always set)
                        if (flags[i] & 0x22) {
                            racer->unk184 = 0;
                            if (obj) {} // no code; changes register allocation (obj is the argument, always set)
                        }
                    }
                }
            }
            if (hits[i].kind & 0x48) {
                racer->unk534 |= bit;
                if (hits[i].kind & 0x40) {
                    stoodObj = hits[i].obj;
                }
            }
            if (hits[i].kind & 0x24) {
                racer->unk533 |= bit;
                result |= 1;
                if (racer->unk16C == 0 && (hits[i].kind & 0x20)) {
                    racer->unk184 = 0;
                }
            }
            if (hits[i].kind & 0x80) {
                if (flags[i] & 0x22) {
                    racer->groundMask |= bit;
                }
                side |= 2;
            }
        }
        if ((bits & 1) && (hits[i].kind & 0x12)) {
            x += hits[i].normal[0];
            y += hits[i].normal[1];
            z += hits[i].normal[2];
        }
        racer->surface[i] = hits[i].surface;
        racer->surfaceFlags[i] = hits[i].surfaceFlags;
        racer->touchFlags |= hits[i].surfaceFlags;
        bit <<= 1;
        bits >>= 1;
    }
    dir[0] = 0.0f;
    dir[1] = 0.0f;
    dir[2] = 0.0f;
    if (touched != 0) {
        len = sqrtf(x * x + y * y + z * z);
        if (len > 0.0f) {
            dir[0] = x / len;
            dir[1] = y / len;
            dir[2] = z / len;
        }
    }
    player_aim_angles_ease((s16 *) obj, (u8 *) racer, dir, (s32) updateRate);
    if (blocked) {
        if (stoodObj != NULL && *(s16 *) (*(u8 **) (stoodObj + 0x5C) + 0x12C) != 0) {
            racer->squashEvent = 1;
            result |= 4;
        } else if (racer->platform != NULL && *(s16 *) (*(u8 **) (racer->platform + 0x5C) + 0x12C) != 0) {
            racer->squashEvent = 2;
        }
    } else if (side) {
        x = push[0];
        z = push[2];
        if (x * x + z * z > 0.0f) {
            len = sqrtf(x * x + z * z);
            x /= len;
            z /= len;
            racer->unk149 = 10;
            racer->pushX = x * 5.0f;
            racer->pushZ = z * 5.0f;
        }
    } else if ((racer->touchFlags & 0x8000) && racer->unk568 != 10) {
        x = push[0];
        z = push[2];
        y = push[1];
        if (x * x + z * z > 0.0f) {
            len = sqrtf(x * x + z * z);
            if (y < len) {
                x /= len;
                z /= len;
                racer->unk149 = 20;
                racer->pushX = x * 5.0f;
                racer->pushZ = z * 5.0f;
            }
        }
    } else if (nearest[0] >= 0) {
        x = hits[nearest[0]].normal[0];
        z = hits[nearest[0]].normal[2];
        if (x * x + z * z > 0.0f) {
            if (level_id() == 0x81) {
                scale = 8.0f;
            } else {
                scale = 20.0f;
            }
            len = sqrtf(x * x + z * z);
            x /= len;
            z /= len;
            racer->unk149 = 10;
            racer->pushX = x * scale;
            racer->pushZ = z * scale;
        }
    } else if (edge != -1 && *(f32 *) (obj + 0x20) < 0.0f) {
        x = hits[edge].normal[0];
        z = hits[edge].normal[2];
        if (x * x + z * z > 0.0f) {
            len = sqrtf(x * x + z * z);
            x /= len;
            z /= len;
            racer->unk149 = 5;
            racer->pushX = x * 5.0f;
            racer->pushZ = z * 5.0f;
        }
    }
    for (i = 0; i < count; i++) {
        racer->prevWorld[i][0] = points[i][0];
        racer->prevWorld[i][1] = points[i][1];
        racer->prevWorld[i][2] = points[i][2];
    }
    return result;
}
#else
INCLUDE_ASM("asm/nonmatchings/2BAA0", func_80034BB0);
#endif

typedef struct PoseTarget {
    /* 0x00 */ f32 * N64P * N64P points;
    /* 0x04 */ u8 unk4;
    /* 0x05 */ u8 pad5[3];
    /* 0x08 */ s32 steps;
    /* 0x0C */ u8 padC[8];
} PoseTarget;

/* JFG: the pose fields of the racer data (the struct fields let IDO load numPoints before the stores) */
typedef struct PoseRacer {
    /* 0x000 */ s8 player;
    /* 0x001 */ s8 character;
    /* 0x002 */ u8 pad2[0x12A - 0x2];
    /* 0x12A */ s16 unk12A;
    /* 0x12C */ s16 unk12C;
    /* 0x12E */ u8 pad12E[0x360 - 0x12E];
    /* 0x360 */ PoseTarget * N64P pose;
    /* 0x364 */ f32 points[8][3];
    /* 0x3C4 */ f32 world[8][3];
    /* 0x424 */ f32 steps[16][3];
    /* 0x4E4 */ u8 pad4E4[0x4C];
    /* 0x530 */ s8 numPoints;
    /* 0x531 */ u8 unk531;
    /* 0x532 */ u8 pad532[3];
    /* 0x535 */ s8 numSteps;
    /* 0x536 */ u8 pad536[0x568 - 0x536];
    /* 0x568 */ u8 unk568;
} PoseRacer;

/* JFG: start moving towards the points of a new pose: per-step deltas (0x424) from the current points (0x364). */
void racer_pose_begin(UNUSED s32 arg0, PoseRacer *racer, PoseTarget *poses, u8 index) {
    PoseTarget *pose = &poses[index];
    f32 *from = racer->points[0];
    f32 *step;
    s32 i;
    f32 steps;

    if (pose != racer->pose) {
        racer->unk531 = pose->unk4;
        racer->numSteps = pose->steps;
        racer->pose = pose;
        step = racer->steps[0];
        steps = racer->numSteps;
        for (i = 0; i < racer->numPoints; i++) {
            step[0] = (racer->pose->points[i][0] - from[0]) / steps;
            step[1] = (racer->pose->points[i][1] - from[1]) / steps;
            step[2] = (racer->pose->points[i][2] - from[2]) / steps;
            from += 3;
            step += 3;
        }
    }
}

void func_800492DC(s16 *rotation, f32 *vec);

/* JFG: step the pose points towards their target by `updateRate` steps (fewer when the pose ends), then place
 * them in the world: rotated by the object's angles (the racer's own pitch/roll in state 4) where the target
 * point asks for it (byte 0x11), plus the object's position */
void pose_points_update(u8 *obj, PoseRacer *racer, f32 updateRate) {
    f32 *from;
    f32 *to;
    f32 *step;
    f32 t;
    s32 i;
    s32 n;
    UNUSED s32 pad;
    s16 angles[3];

    angles[0] = *(s16 *) obj;
    if (racer->unk568 == 4 && (racer->character & 3) != 2) {
        angles[1] = racer->unk12A;
        angles[2] = racer->unk12C;
    } else {
        angles[1] = *(s16 *) (obj + 2);
        angles[2] = *(s16 *) (obj + 4);
    }
    from = racer->points[0];
    to = racer->world[0];
    if (racer->numSteps > 0) {
        n = racer->numSteps - (s32) updateRate;
        if (n >= 0) {
            racer->numSteps -= (s32) updateRate;
            t = updateRate;
        } else if (n < 0) {
            t = racer->numSteps;
            racer->numSteps = 0;
        }
    } else {
        t = 0.0f;
    }
    step = racer->steps[0];
    for (i = 0; i < racer->numPoints; i++) {
        if (t > 0.0f) {
            from[0] += step[0] * t;
            from[1] += step[1] * t;
            from[2] += step[2] * t;
        }
        to[0] = from[0];
        to[1] = from[1];
        to[2] = from[2];
        if (((u8 *) racer->pose->points[i])[0x11]) {
            func_800492DC(angles, to);
        }
        to[0] += *(f32 *) (obj + 0xC);
        to[1] += *(f32 *) (obj + 0x10);
        to[2] += *(f32 *) (obj + 0x14);
        from += 3;
        to += 3;
        step += 3;
    }
}

void player_platform_segment_point(u8 *obj, Racer *racer, f32 *x, f32 *y, f32 *z);
void func_80048B60(MtxF *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz);

/* JFG: a platform object's motion block (its 0x5C): world-to-local and local-to-world matrices, double buffered */
typedef struct PlatformData {
    /* 0x000 */ MtxF toLocal[2];
    /* 0x080 */ MtxF toWorld[2];
    /* 0x100 */ u8 pad100[0x28];
    /* 0x128 */ s16 prevYaw;
    /* 0x12A */ u8 pad12A;
    /* 0x12B */ u8 cur;
    /* 0x12C */ s16 active;
} PlatformData;

/* JFG: ride the platform object the player stands on: turn with it and move by the platform's motion since the
 * last frame (its previous and current matrices, or player_platform_segment_point in states 6, 7, 8 and 12) */
void player_platform_ride(u8 *obj, Racer *racer, UNUSED f32 updateRate) {
    s16 *platform;
    PlatformData *data;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 x;
    f32 y;
    f32 z;
    s16 turn;
    u8 cur;

    racer->prevPos[0] = racer->pos[0];
    racer->prevPos[1] = racer->pos[1];
    racer->prevPos[2] = racer->pos[2];
    platform = racer->platform;
    if (platform != NULL) {
        data = *(PlatformData **) ((u8 *) platform + 0x5C);
    } else {
        data = NULL;
    }
    if (data != NULL && data->active != 0) {
        turn = platform[0] - data->prevYaw;
        if (racer->unk13E) {
            racer->unk13C += turn;
        }
        if (racer->unk568 == 8 || racer->unk568 == 6 || racer->unk568 == 7 || racer->unk568 == 12) {
            player_platform_segment_point(obj, racer, &x, &y, &z);
            dx = x - *(f32 *) (obj + 0xC);
            dy = y - *(f32 *) (obj + 0x10);
            dz = z - *(f32 *) (obj + 0x14);
        } else {
            cur = data->cur;
            func_80048B60(&data->toLocal[cur ^ 1], *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10),
                          *(f32 *) (obj + 0x14), &dx, &dy, &dz);
            func_80048B60(&data->toWorld[cur], dx, dy, dz, &x, &y, &z);
            dx = x - *(f32 *) (obj + 0xC);
            dy = y - *(f32 *) (obj + 0x10);
            dz = z - *(f32 *) (obj + 0x14);
        }
        if (racer->unk568 == 8 || racer->unk568 == 7) {
            racer->unk11C = racer->unk182;
        } else {
            racer->unk11C += turn;
        }
        move_object(obj, dx, dy, dz);
        racer->pos[0] += dx;
        racer->pos[1] += dy;
        racer->pos[2] += dz;
    }
}

/* JFG: in some racer states (6, 7, 8 and 12), copy the racer's angle at 0x17E to 0x120 and to the object. */
void racer_angle_sync(u8 *obj, u8 *racer, UNUSED s32 arg2) {
    u8 state = racer[0x568];

    if (state == 8 || state == 6 || state == 7 || state == 0xC) {
        s16 angle = *(s16 *) (racer + 0x17E);
        *(s16 *) (racer + 0x120) = angle;
        *(s16 *) (obj + 4) = angle;
    }
}

s32 func_80049C84(f32 x, f32 z);
void func_80049394(s16 *rotation, f32 *vec);
f32 sqrtf(f32 x);

s32 func_80049C84(f32 x, f32 z);
void func_80049394(s16 *rotation, f32 *vec);
f32 sqrtf(f32 x);

/* JFG: where the racer stands on its platform segment (states 6, 7, 8 and 12): the point at segT along the segment
 * through the platform's last matrix; also aims the racer along the segment (0x182 yaw, 0x17E pitch). */
void player_platform_segment_point(u8 *obj, Racer *racer, f32 *x, f32 *y, f32 *z) {
    PlatformData *data;
    f32 *seg = racer->segStart;
    f32 local[3];
    f32 world[3];
    f32 ax;
    f32 ay;
    f32 az;
    f32 bx;
    f32 by;
    f32 bz;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist;
    s16 rot[3];
    u8 prev;
    u8 cur;

    data = *(PlatformData **) ((u8 *) racer->platform + 0x5C);
    cur = data->cur;
    prev = data->cur ^ 1;
    dx = racer->segEnd[0] - racer->segStart[0];
    dy = racer->segEnd[1] - racer->segStart[1];
    dz = racer->segEnd[2] - racer->segStart[2];
    world[0] = racer->segStart[0] + racer->segT * dx;
    world[1] = racer->segStart[1] + racer->segT * dy;
    world[2] = racer->segStart[2] + racer->segT * dz;
    func_80048B60(&data->toWorld[prev], world[0], world[1], world[2], &local[0], &local[1], &local[2]);
    local[0] -= *(f32 *) (obj + 0xC);
    local[1] -= *(f32 *) (obj + 0x10);
    local[2] -= *(f32 *) (obj + 0x14);
    func_80048B60(&data->toWorld[cur], seg[0], seg[1], seg[2], &ax, &ay, &az);
    func_80048B60(&data->toWorld[cur], seg[3], seg[4], seg[5], &bx, &by, &bz);
    dx = bx - ax;
    dy = by - ay;
    dz = bz - az;
    racer->unk182 = (func_80049C84(dx, dz) - 0x4000) & 0xFFF0;
    dist = sqrtf(dx * dx + dz * dz);
    racer->unk17E = func_80049C84(dy, dist) & 0xFFF0;
    world[0] = seg[6] * dx + ax;
    world[1] = seg[6] * dy + ay;
    world[2] = seg[6] * dz + az;
    racer->unk178 = world[1];
    rot[0] = -racer->unk122;
    rot[1] = 0;
    rot[2] = -racer->unk126;
    func_80049394(rot, local);
    rot[0] = racer->unk182;
    rot[1] = 0;
    rot[2] = racer->unk17E;
    func_800492DC(rot, local);
    *x = world[0] - local[0];
    *y = world[1] - local[1];
    *z = world[2] - local[2];
}

/* JFG: how a ledge may be grabbed (the hang move's parameters) */
typedef struct HangParams {
    /* 0x00 */ f32 rangeX; // grab only below this speed (x and z), unless ...
    /* 0x04 */ f32 rangeZ;
    /* 0x08 */ f32 distance;
    /* 0x0C */ f32 edgeGap;
    /* 0x10 */ f32 height; // JFG: the ledge-leap test's height above the feet
    /* 0x14 */ s32 turnFrames;
    /* 0x18 */ s32 frames;
} HangParams;

s32 func_80081658(f32 *from, f32 *to, f32 *seg, u8 **hit); // the ledge crossed between two points (platforms)
s32 func_80019888(f32 *from, f32 *to, f32 *seg);           // the same on the track
s32 func_80081CB8(f32 *seg, f32 *next);                    // the ledge next to seg (platforms)
s32 track_edge_find_next(f32 *seg, f32 *next);
void func_8004A2FC(MtxF *mf, f32 *in, f32 *out);

/* JFG: grab the ledge the player has just crossed, if the move allows it: snap to the point along it, enter the hang
 * state (6) facing the wall, and slide towards the middle when the next ledge turns away. */
void func_80035E14(u8 *obj, Racer *racer, f32 arg2, f32 arg3, UNUSED s32 arg4, HangParams *params) {
    u8 *hit;
    f32 *seg;
    s32 result;
    s32 angle;
    f32 adj[6];
    PlatformData *data;
    f32 hang[3];
    s16 next;
    f32 normal[3];
    UNUSED s32 pad0;
    f32 dist;
    f32 ax;
    f32 ay;
    f32 az;
    f32 bx;
    f32 by;
    f32 bz;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 s;
    UNUSED s32 pad[3];
    f32 velX;
    f32 velZ;
    UNUSED s32 pad2;
    s32 ok;
    s16 side;
    s16 roll;
    s16 pitch;
    s16 yaw;
    u8 cur;
    f32 s2;
    f32 c2;
    f32 c1;

    if (racer->unk184 == 0) {
        return;
    }
    seg = racer->segStart;
    if (racer->platform != NULL) {
        result = func_80081658(racer->pos, (f32 *) (obj + 0xC), seg, &hit);
    } else {
        result = func_80019888(racer->pos, (f32 *) (obj + 0xC), seg);
    }
    if (result != -1) {
        return;
    }
    if (racer->platform != NULL) {
        data = *(PlatformData **) ((u8 *) racer->platform + 0x5C);
        cur = data->cur;
        func_80048B60(&data->toWorld[cur], seg[0], seg[1], seg[2], &ax, &ay, &az);
        func_80048B60(&data->toWorld[cur], seg[3], seg[4], seg[5], &bx, &by, &bz);
        func_8004A2FC(&data->toLocal[cur], *(f32 **) &seg[7], normal);
    } else {
        ax = seg[0];
        ay = seg[1];
        az = seg[2];
        bx = seg[3];
        by = seg[4];
        bz = seg[5];
        normal[0] = (*(f32 **) &seg[7])[0];
        normal[1] = (*(f32 **) &seg[7])[1];
        normal[2] = (*(f32 **) &seg[7])[2];
    }
    dx = bx - ax;
    dy = by - ay;
    dz = bz - az;
    hang[0] = seg[6] * dx + ax;
    hang[1] = seg[6] * dy + ay;
    hang[2] = seg[6] * dz + az;
    dist = sqrtf(dx * dx + dz * dz);
    yaw = func_80049C84(dx, dz);
    pitch = func_80049C84(dy, dist);
    angle = -yaw;
    s = func_80049C34(angle);
    c1 = func_80049C30(angle);
    roll = func_80049C84(normal[0] * c1 + normal[2] * s, normal[1]);
    ok = 0;
    velX = racer->velX;
    velZ = racer->velZ;
    angle = arg3;
    c1 = func_80049C30(angle);
    side = yaw - 0x4000;
    c2 = func_80049C30(side);
    s2 = func_80049C34(side);
    s = func_80049C34(angle);
    if (-params->rangeX < velX && velX < params->rangeX && -params->rangeZ < velZ && velZ < params->rangeZ) {
        ok = 1;
    } else if (arg2 == 0.0f && (velX != 0.0f || velZ != 0.0f)) {
        ok = 1;
    } else if (s * s2 + c2 * c1 > 0.0f) {
        ok = 1;
    }
    if (ok && *(f32 *) (obj + 0x10) - 10.0f < hang[1] && hang[1] < *(f32 *) (obj + 0x10) + 10.0f) {
        *(f32 *) (obj + 0xC) = hang[0];
        *(f32 *) (obj + 0x10) = hang[1];
        *(f32 *) (obj + 0x14) = hang[2];
        racer->unk568 = 6;
        racer->unk579 = params->turnFrames;
        racer->unk578 = params->frames;
        racer->unk17C = racer->unk11C - side;
        racer->unk17C /= params->turnFrames;
        racer->unk170 = params->distance / params->frames;
        racer->unk576 = 0;
        racer->unk13E = 0;
        racer->unk16C = racer->platform;
        racer->unk17E = pitch;
        racer->unk180 = roll;
        racer->unk182 = side;
        racer->unk178 = hang[1];
        racer->unk1F4 = 0;
        if (racer->platform != NULL) {
            result = func_80081CB8(seg, adj);
        } else {
            result = track_edge_find_next(seg, adj);
        }
        racer->unk174 = 0.0f;
        if (result) {
            if (racer->platform != NULL) {
                func_80048B60(&data->toWorld[cur], adj[0], adj[1], adj[2], &ax, &ay, &az);
                func_80048B60(&data->toWorld[cur], adj[3], adj[4], adj[5], &bx, &by, &bz);
                next = func_80049C84(bx - ax, bz - az);
            } else {
                next = func_80049C84(adj[3] - adj[0], adj[5] - adj[2]);
            }
            next -= yaw;
            if (next < -3000 || next > 3000) {
                dist = sqrtf(dx * dx + dy * dy + dz * dz);
                if (seg[6] < 0.5f) {
                    dist *= seg[6];
                    if (dist < params->edgeGap) {
                        racer->unk174 = (params->edgeGap - dist) / params->frames;
                    }
                } else {
                    dist *= 1.0f - seg[6];
                    if (dist < params->edgeGap) {
                        racer->unk174 = -(params->edgeGap - dist) / params->frames;
                    }
                }
            }
        }
    }
}

void func_8007EB6C(f32 *min, f32 *max, s32 arg2, s32 arg3, void *exclude); // JFG: collects the objects in a box

/* JFG: while falling, look for a ledge ahead (on the track or a platform) that the jump can still reach: if one is
 * crossed below the jump's height, enter the leap state (12) aimed at it, with the per-frame steps (0x170/0x174,
 * 0x17C) to land there. */
void func_800364D4(u8 *obj, Racer *racer, UNUSED f32 arg2, UNUSED f32 arg3, UNUSED s32 arg4, HangParams *params) {
    f32 *seg;
    u8 *hit; // the platform object, if the ledge is on one
    UNUSED s32 pad;
    f32 from[3];
    f32 to[3];
    f32 point[3];
    f32 min[3];
    f32 max[3];
    f32 g;
    f32 vy;
    f32 quad;
    f32 t;
    s32 result;
    f32 ax;
    f32 ay;
    f32 az;
    f32 bx;
    f32 by;
    f32 bz;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist;
    f32 range;
    UNUSED s32 pad4;
    s16 rot[3];
    s16 pitch;
    s16 yaw;
    PlatformData *pd;

    if (*(f32 *) (obj + 0x20) < 0.0f && racer->velX <= 0.0f) {
        range = (racer->velX / -5.0f) * 70.0f;
        if (range < 20.0f) {
            range = 20.0f;
        }
        from[0] = *(f32 *) (obj + 0xC);
        from[1] = *(f32 *) (obj + 0x10) + params->height;
        from[2] = *(f32 *) (obj + 0x14);
        to[0] = from[0] - func_80049C34(racer->unk11C) * range;
        to[1] = from[1];
        to[2] = from[2] - func_80049C30(racer->unk11C) * range;
        seg = racer->segStart;
        hit = NULL;
        result = func_80019888(from, to, seg);
        if (result == 0) {
            min[0] = *(f32 *) (obj + 0xC) - range;
            min[1] = *(f32 *) (obj + 0x10);
            min[2] = *(f32 *) (obj + 0x14) - range;
            max[0] = *(f32 *) (obj + 0xC) + range;
            max[1] = *(f32 *) (obj + 0x10) + 80.0f;
            max[2] = *(f32 *) (obj + 0x14) + range;
            func_8007EB6C(min, max, -1, 0, 0);
            result = func_80081658(from, to, seg, &hit);
        }
        if (result == 1) {
            if (hit != NULL) {
                pd = *(PlatformData **) (hit + 0x5C);
                result = pd->cur; // result is not read again: it carries the matrix index
                func_80048B60(&pd->toWorld[result], seg[0], seg[1], seg[2], &ax, &ay, &az);
                func_80048B60(&pd->toWorld[result], seg[3], seg[4], seg[5], &bx, &by, &bz);
            } else {
                ax = seg[0];
                ay = seg[1];
                az = seg[2];
                bx = seg[3];
                by = seg[4];
                bz = seg[5];
            }
            dx = bx - ax;
            dy = by - ay;
            dz = bz - az;
            point[0] = seg[6] * dx + ax;
            point[1] = seg[6] * dy + ay;
            point[2] = seg[6] * dz + az;
            if (*(f32 *) (obj + 0x10) <= point[1] && point[1] < from[1]) {
                dist = sqrtf(dx * dx + dz * dz);
                yaw = func_80049C84(dx, dz) - 0x4000;
                pitch = func_80049C84(dy, dist);
                point[0] += params->distance * func_80049C34(yaw);
                point[2] += params->distance * func_80049C30(yaw);
                rot[0] = yaw;
                rot[1] = 0;
                rot[2] = pitch;
                from[0] = 0.0f;
                from[1] = -params->height;
                from[2] = 0.0f;
                func_800492DC(rot, from);
                from[0] += point[0];
                from[1] += point[1];
                from[2] += point[2];
                dx = from[0] - *(f32 *) (obj + 0xC);
                dy = from[1] - *(f32 *) (obj + 0x10);
                dz = from[2] - *(f32 *) (obj + 0x14);
                vy = *(f32 *) (obj + 0x20);
                g = -D_800F6DC4;
                quad = vy * vy + (f32) 2 * g * dy;
                if (quad > 0.0f) {
                    t = (-sqrtf(quad) - vy) / g;
                    if (t >= 1.0f) {
                        racer->unk568 = 12;
                        racer->unk578 = t;
                        racer->unk170 = dx / racer->unk578;
                        racer->unk174 = dz / racer->unk578;
                        racer->unk17C = racer->unk11C - yaw;
                        racer->unk17C /= racer->unk578;
                        racer->unk17E = pitch;
                        racer->unk182 = yaw;
                        racer->unk178 = point[1];
                        if (hit != NULL) {
                            racer->unk16C = hit;
                        } else {
                            racer->unk16C = NULL;
                        }
                    }
                }
            }
        }
    }
}

void *func_800822D8(f32 *point, f32 radius, void *ignore, f32 *outY);
void falling_objects_hit_box(f32 *min, f32 *max, void *ignore);
s32 func_8001A218(f32 x, f32 z, f32 bottom, f32 top, f32 radius, s32 arg5, s32 arg6, f32 ***heights);

/* JFG: squash check before moving (in states 6, 7, 8 and 12): the pose points placed in the world; the lowest
 * object over a free point (down to the pose height) squashes the player, or the platform stood on does when
 * it is moving and the player's cylinder hits the track; a squash pushes the player off (or leaves the platform) */
void player_squash_precheck(u8 *obj, Racer *racer, UNUSED s32 updateRate) {
    s32 i;
    f32 *out;
    f32 *src;
    u32 mask;
    void *squash;
    f32 lowest;
    f32 points[8][3];
    f32 min[3];
    f32 max[3];
    void *hit;
    f32 y;
    u8 *motion;
    UNUSED s32 pad;
    s16 angles[3];

    min[0] = *(f32 *) (obj + 0xC) - *(f32 *) (racer->pose + 0x10);
    min[1] = *(f32 *) (obj + 0x10);
    min[2] = *(f32 *) (obj + 0x14) - *(f32 *) (racer->pose + 0x10);
    max[0] = *(f32 *) (racer->pose + 0x10) + *(f32 *) (obj + 0xC);
    max[1] = *(f32 *) (racer->pose + 0xC) + *(f32 *) (obj + 0x10);
    max[2] = *(f32 *) (racer->pose + 0x10) + *(f32 *) (obj + 0x14);
    falling_objects_hit_box(min, max, racer->platform);
    if (racer->unk568 == 6 || racer->unk568 == 8 || racer->unk568 == 7 || racer->unk568 == 12) {
        src = racer->points[0];
        angles[0] = ((s16 *) obj)[0];
        out = points[0];
        angles[1] = ((s16 *) obj)[1];
        angles[2] = ((s16 *) obj)[2];
        for (i = 0; i < racer->numPoints; i++) {
            out[0] = src[0];
            out[1] = src[1];
            out[2] = src[2];
            if ((*(u8 ***) racer->pose)[i][0x11]) {
                func_800492DC(angles, out);
            }
            out[0] += *(f32 *) (obj + 0xC);
            out[1] += *(f32 *) (obj + 0x10);
            out[2] += *(f32 *) (obj + 0x14);
            src += 3;
            out += 3;
        }
        mask = racer->pointMask;
        squash = NULL;
        src = points[0];
        lowest = *(f32 *) (racer->pose + 0xC) + *(f32 *) (obj + 0x10);
        for (i = 0; i < racer->numPoints; i++) {
            if (!(mask & 1)) {
                hit = func_800822D8(src, *(f32 *) ((*(u8 ***) racer->pose)[i] + 0xC), racer->platform, &y);
                if (hit != NULL && y <= lowest) {
                    lowest = y;
                    squash = hit;
                }
            }
            src += 3;
            mask >>= 1;
        }
        if (squash != NULL) {
            if (racer->platform != NULL) {
                racer->squashTimer = 30;
                racer->squashObj = racer->platform;
                racer->platform = NULL;
                racer->unk16C = 0;
            } else {
                racer->squashTimer = 30;
                racer->squashObj = squash;
                racer->unk149 = 10;
                racer->pushX = func_80049C34(racer->unk11C) * 5.0f;
                racer->pushZ = func_80049C30(racer->unk11C) * 5.0f;
            }
        } else if (racer->platform != NULL) {
            motion = *(u8 **) ((u8 *) racer->platform + 0x5C);
            if (*(s16 *) (motion + 0x12C) != 0 &&
                func_8001A218(*(f32 *) (obj + 0xC), *(f32 *) (obj + 0x14), *(f32 *) (obj + 0x10),
                              *(f32 *) (racer->pose + 0xC) + *(f32 *) (obj + 0x10) + 20.0f,
                              *(f32 *) (racer->pose + 0x10), 0, 0, 0)) {
                racer->squashTimer = 30;
                racer->squashObj = racer->platform;
                racer->platform = NULL;
                racer->unk16C = 0;
            }
        }
    }
}

/* JFG: squash checks: the timer (0x186) clears the squashing object; event 1 starts checking, event 2 pushes the
 * player off the platform; while checking, the lowest object over a free pose point (down to the pose height)
 * squashes the player: it pushes off (by the object's direction 0x8C, or away from it) unless on a platform */
void player_squash_update(u8 *obj, Racer *racer, s32 updateRate) {
    s32 i;
    f32 *point;
    u32 mask;
    void *squash;
    f32 y;
    f32 lowest;
    void *hit;
    f32 push;
    s16 angle;
    f32 pushZ;
    f32 dx;
    f32 dz;

    if (racer->squashTimer != 0) {
        racer->squashTimer -= updateRate;
        if (racer->squashTimer <= 0) {
            racer->squashObj = NULL;
            racer->squashTimer = 0;
        }
    }
    if (racer->squashEvent == 1) {
        racer->squashCheck = 1;
    } else if (racer->squashEvent == 2) {
        racer->squashTimer = 30;
        racer->squashObj = racer->platform;
        racer->platform = NULL;
        dx = *(f32 *) (obj + 0xC) - *(f32 *) ((u8 *) racer->squashObj + 0xC);
        dz = *(f32 *) (obj + 0x14) - *(f32 *) ((u8 *) racer->squashObj + 0x14);
        angle = func_80049C84(dx, dz);
        racer->unk149 = 10;
        racer->pushX = func_80049C34(angle) * 10.0f;
        racer->pushZ = func_80049C30(angle) * 10.0f;
    }
    squash = NULL;
    if (racer->squashCheck) {
        mask = racer->pointMask;
        point = racer->posePoints[0];
        lowest = *(f32 *) (racer->pose + 0xC) + *(f32 *) (obj + 0x10);
        for (i = 0; i < racer->numPoints; i++) {
            if (!(mask & 1)) {
                hit = func_800822D8(point, *(f32 *) ((*(u8 ***) racer->pose)[i] + 0xC), racer->platform, &y);
                if (hit != NULL && y <= lowest) {
                    lowest = y;
                    squash = hit;
                }
            }
            point += 3;
            mask >>= 1;
        }
        if (squash != NULL) {
            if (racer->platform != NULL) {
                racer->squashTimer = updateRate;
                racer->squashObj = squash;
                racer->unk4C = (lowest - *(f32 *) (obj + 0x10)) / *(f32 *) (racer->pose + 0xC);
                racer->unk57A = 0;
                if (*(f32 *) (obj + 0x20) > 0.0f) {
                    *(f32 *) (obj + 0x20) = 0.0f;
                }
            } else {
                racer->squashTimer = updateRate;
                racer->squashObj = squash;
                if (*(s32 *) ((u8 *) squash + 0x8C) == 0) {
                    angle = func_80049C84(*(f32 *) (obj + 0xC) - *(f32 *) ((u8 *) squash + 0xC),
                                          *(f32 *) (obj + 0x14) - *(f32 *) ((u8 *) squash + 0x14));
                } else {
                    angle = *(s32 *) ((u8 *) squash + 0x8C) * 0xB6 + 0x8000;
                }
                push = func_80049C34(angle) * 5.0f;
                pushZ = func_80049C30(angle) * 5.0f;
                racer->unk149 = 10;
                racer->pushX = push;
                racer->pushZ = pushZ;
                racer->unk4C = (lowest - *(f32 *) (obj + 0x10)) / *(f32 *) (racer->pose + 0xC);
                racer->unk57A = 0;
                if (*(f32 *) (obj + 0x20) > 0.0f) {
                    *(f32 *) (obj + 0x20) = 0.0f;
                }
            }
        } else {
            racer->squashCheck = 0;
        }
    }
}


/* JFG: ease the value at 0x48 towards the target at 0x4C; on arrival the target becomes 1.0.
   (The (f32) casts set the add.s operand order.) */
void racer_ease_to_target(u8 *obj, f32 rate) {
f32 *p = (f32 *) (obj + 0x48);
    f32 cur = *p;
    f32 target = *(f32 *) (obj + 0x4C);

    if (cur < target) {
        *(f32 *) (obj + 0x48) = (f32) cur + ((target - cur) * 0.125f + 0.02f) * rate;
        if (target <= *p) {
            *(f32 *) (obj + 0x48) = target;
            *(f32 *) (obj + 0x4C) = 1.0f;
        }
    } else {
        *(f32 *) (obj + 0x48) = (f32) cur + ((target - cur) * 0.125f - 0.02f) * rate;
        if (*p <= target) {
            *(f32 *) (obj + 0x48) = target;
            *(f32 *) (obj + 0x4C) = 1.0f;
        }
    }
}

void func_8001CE10(s32 arg0, f32 *from, f32 *to, f32 *radius, s32 arg4, s32 arg5, s32 arg6);
s32 func_80016208(void *obj, f32 *from, f32 *to, f32 radius, s32 flags, void *hit); // see above

/* JFG: 1 unless a collision test from (x, y, z) up by `height` hits a surface with flags 0x48 (0x80037194). */
s32 collision_is_clear_above(f32 x, f32 y, f32 z, f32 height, f32 radius) {
    u8 hit[0x28];
    f32 from[3];
    f32 to[3];
    s32 clear;

    clear = 1;
    from[0] = x;
    from[1] = y;
    from[2] = z;
    to[0] = x;
    to[1] = y + height;
    to[2] = z;
    func_8001CE10(1, from, to, &radius, 0, 0, 0);
    if (func_80016208(NULL, from, to, radius, 1, hit) != 0 && (hit[0x25] & 0x48)) {
        clear = 0;
    }
    return clear;
}

/* Locks (non-zero) or unlocks a player's latched input (0x80037244). */
void player_input_lock_set(s32 arg0) {
    gPlayerInputLocked = arg0;
}

u16 input_held(s32 player);
u16 input_released(s32 player);
s32 input_clamp_stick_x(s32 player);
s32 input_clamp_stick_y(s32 player);
s8 input_stick_x_raw(s32 player);
s8 input_stick_y_raw(s32 player);

/* JFG: latch a player's input for this frame (all zero when input is off, see player_input_lock_set) (0x80037250). */
void player_input_latch(s32 player) {
    if (player >= 0 && player < 4 && gPlayerInputLocked == 0) {
        gPlayerStickX = input_clamp_stick_x(player);
        D_800F6DB4 = input_stick_x_raw(player);
        gPlayerStickY = input_clamp_stick_y(player);
        D_800F6DB8 = input_stick_y_raw(player);
        gPlayerButtonsHeld = input_held(player);
        gPlayerButtonsPressed = input_pressed(player);
        gPlayerButtonsReleased = input_released(player);
    } else {
        gPlayerStickX = 0;
        D_800F6DB4 = 0;
        gPlayerStickY = 0;
        D_800F6DB8 = 0;
        gPlayerButtonsHeld = 0;
        gPlayerButtonsPressed = 0;
        gPlayerButtonsReleased = 0;
    }
}

extern u8 D_800A2DD8[8];
extern u8 D_800A2DE8[8];
extern f32 D_800A2DF0[8]; /* the rumble times */
void rumble_raise(s32 pad, s32 strength, f32 time);

#ifdef NON_MATCHING
/* NON_MATCHING: 2 words: the table byte is loaded into t7 (target t6, with t7 unused after it). arg2 holds the
   incoming flags (IDO homes a parameter that gets no register, and the ROM doesn't home arg2); the no-op mask
   fixes the later temps (without it every later t-register is one early) */
void func_8003733C(s32 arg0, s32 flags, s32 arg2, s32 index, s32 level) {
    arg2 = flags;
    if (index >= 0 && index < 8) {
        flags = arg2 | (D_800A2DD8[index] & 0xFF);
    }
    if (level >= 0x20) {
        if (level >= 0x80) {
            flags |= 4;
        } else if (level >= 0x40) {
            flags |= 2;
        } else {
            flags |= 1;
        }
    }
    if (flags != 0) {
        rumble_raise(arg0, D_800A2DE8[flags & 7], D_800A2DF0[flags & 7]);
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/2BAA0", func_8003733C);
#endif

/* The ammo capacity of a character's weapon (0x800373E4). */
s32 weapon_ammo_capacity(u8 *chr, s32 weapon) {
    switch (weapon) {
        case 6:
            return 110;
        case 4:
            return 30;
    }
    return (chr + weapon)[0x54] * 32;
}

/* Returns which way round the weapon slots is shorter to a weapon (1 forwards, 2 backwards) (0x80037420). */
/* JFG: which way round the 16 weapon slots (owned bits at 0xA) is shorter from the current weapon to `weapon`:
   1 = forwards, 2 = backwards. */
s32 weapon_switch_direction(u8 *chr, s32 weapon) {
    s32 start;
    s32 bit;
    s32 forwards;
    s32 backwards;

    start = 1 << chr[0x70];
    weapon = 1 << weapon;
    forwards = 0;
    bit = start;
    while (bit != weapon) {
        if (*(u16 *) (chr + 0xA) & bit) {
            forwards++;
        }
        bit <<= 1;
        if (bit == 0x10000) {
            bit = 1;
        }
    }
    bit = start;
    backwards = 0;
    while (bit != weapon) {
        if (*(u16 *) (chr + 0xA) & bit) {
            backwards++;
        }
        if (bit == 1) {
            bit = 0x10000;
        }
        bit >>= 1;
    }
    if (backwards >= forwards) {
        return 2;
    }
    return 1;
}

extern u8 D_800A5074;

/* Returns whether the current weapon can fire (has ammo) (0x800374C8). */
s32 weapon_has_ammo(u8 *racer, u8 *chr) {
    u8 weapon;
    u8 *held;

    if (D_800A5074 != 0) {
        return 1;
    }
    weapon = chr[0x70];
    if (weapon == 0 || ((u16 *) (chr + 0x14))[weapon] != 0) {
        return 1;
    }
    if (weapon == 13) {
        held = *(u8 **) (racer + 0x5CC);
        if (held != NULL && *(s16 *) (held + 0x48) == 0x59) {
            return 1;
        }
    }
    return 0;
}

s32 character_module_handler_call(u8 *obj, u8 *racer);
s32 weapon_ammo_capacity(u8 *chr, s32 weapon);
s32 weapon_switch_direction(u8 *chr, s32 weapon);
s32 weapon_fire_current(u8 *obj, Racer *racer, u8 *info, f32 updateRate);
void player_aim_origin_get(u8 *obj, Racer *racer, f32 *x, f32 *y, f32 *z);
void light_colour_set(void *light, u8 red, u8 green, u8 blue);
extern u8 D_800A2E10[][3]; /* the gun light's colour per weapon */
extern s16 D_800A2E40[];   /* the weapon to switch to when one runs out (-1: none) */
extern u8 gWeaponInfo[][0x30];
extern u8 * N64P D_800A18B0;     /* the button map: +0 the fire button */
extern u8 D_800FD7A8[];

/* JFG: a player's weapon for this frame: the gun light, the out-of-ammo switch, the fire button (charging,
   bursts, the fire delay and repeat), weapon 12's object and the sounds of weapons 2, 4 and 6. Returns the
   weapon fired this frame (or 3/11 for a started charge or throw), -1 if none. `found` is dead after the ammo
   search and carries the current weapon in three later blocks (one variable, one register, as in the ROM). */
/* Portable twin (user ruling): the NON_MATCHING body is the same function with a portable read of
   D_800FD7A8's halfword at +0xC (byte by byte, big-endian, independent of the host's byte order); the matching
   body reads it as a u16 through a (u32) cast. */
#ifdef NON_MATCHING
s32 func_80037550(u8 *obj, Racer *racer, f32 updateRateF) {
    f32 x;
    f32 y;
    f32 z;
    s32 next;
    s32 found;
    s32 fire;
    s32 rate;
    s32 result;
    s32 ready;
    u8 *chr;
    s32 hasAmmo;
    UNUSED s32 pad;
    s32 capacity;
    s32 done;
    u8 *att;
    u8 *colour;
    u8 *old;
    u8 *info;
    u8 weapon;

    rate = updateRateF;
    fire = 0;
    result = -1;
    ready = character_module_handler_call(obj, (u8 *) racer);
    chr = char_record_lookup(racer->player, racer->character);
    hasAmmo = weapon_has_ammo((u8 *) racer, chr);
    weapon = chr[0x70];
    capacity = weapon_ammo_capacity(chr, weapon);
    att = NULL;
    done = 0;
    colour = D_800A2E10[chr[0x70]];
    if (racer->light != NULL) {
        light_colour_set(racer->light, colour[0], colour[1], colour[2]);
    }
    if (chr[0x70] != 2 && chr[0x70] != 4) {
        racer->flags.unk25 = 0;
    }
    if (racer->attachment != NULL) {
        att = *(u8 **) (racer->attachment + 0x68);
    }
    if (rate < racer->flags.unk8) {
        racer->flags.unk8 -= rate;
    } else {
        racer->flags.unk8 = 0;
    }
    if ((old = racer->unk1A0) != NULL) {
        if ((racer->unk568 & 0xF) == 10) {
            racer->unk1A0 = NULL;
        } else if (chr[0x70] == 12) {
            if (!(*(s32 *) D_800A18B0 & gPlayerButtonsPressed)) {
                gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
                gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
            } else {
                racer->unk1A0 = NULL;
            }
        }
        if (racer->unk1A0 == NULL) {
            *(s32 *) (*(u8 **) (old + 0x68) + 0x9C) = 0;
            racer->unk538 = 60;
            return -1;
        }
    }
    if ((*(s32 *) D_800A18B0 & gPlayerButtonsPressed) && !hasAmmo) {
        found = 0;
        next = D_800A2E40[chr[0x70]];
        player_items_unlink(racer);
        while (!found) {
            if (next == -1 || ((*(u16 *) (chr + 0xA) & (1 << next)) && ((u16 *) (chr + 0x14))[next] != 0)) {
                found = 1;
            } else {
                next = D_800A2E40[next];
            }
        }
        if (next != -1) {
            racer->flags.weaponDir = weapon_switch_direction(chr, next);
            racer->flags.unk7 = 1;
            racer->unk585 = next;
            chr[0x70] = next;
        }
    }
    /* The halfword at +0xC, read byte by byte in N64 (big-endian) order so the check means the same on any
       host. */
    if ((D_800FD7A8[0xC] << 8 | D_800FD7A8[0xD]) != 0xE773) {
        racer->flags.unk7 = 1;
    }
    if (racer->flags.unk7) {
        if (*(s32 *) D_800A18B0 & gPlayerButtonsHeld) {
            gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
            gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
        } else {
            racer->flags.unk7 = 0;
        }
    }
    if (!hasAmmo) {
        gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
        gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
    }
    if (racer->unk568 != 4 && racer->unk2 != 0 && !func_80033F4C(chr[0x70])) {
        player_aim_origin_get(obj, racer, &x, &y, &z);
        if (y <= racer->unk5C) {
            /* 3U: an unsigned 3 here is not shared with the other 3s, so uopt keeps none of them in a register */
            if (chr[0x70] == 3U) {
                racer->unk53E = 0;
                racer->flags.unk31 = 0;
                racer->flags.unk30 = 0;
                done = 1;
            }
            if ((*(s32 *) D_800A18B0 & gPlayerButtonsPressed) && racer->sound == NULL) {
                sound_play(0x1C8, &racer->sound);
                racer->soundId = 0x1C8;
            }
            gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
            gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
        }
    }
    if (racer->flags.unk31) {
        if (racer->unk53D != 0) {
            racer->unk53D -= rate;
            if (racer->unk53D <= 0) {
                racer->unk53D = 0;
                fire = 1;
            }
        } else if (!ready || (*(s32 *) D_800A18B0 & gPlayerButtonsHeld)) {
            done = 1;
            if (racer->unk1F4 == 0) {
                racer->unk1F4 = 15;
            }
            racer->unk53E += rate;
            if (chr[0x70] == 3) {
                racer->unk53E += rate;
            }
            if (capacity < racer->unk53E) {
                racer->unk53E = capacity;
            }
        } else if ((found = chr[0x70]) == 11) {
            if ((racer->unk568 & ~0x20) != 10) {
                result = found;
                racer->unk53D = 0x1A;
            } else {
                racer->unk53D = 0;
                racer->flags.unk31 = 0;
            }
        } else {
            fire = 1;
        }
        if (fire) {
            racer->flags.unk31 = 0;
            racer->unk53D = 0;
            racer->unk538 = 0;
            if (racer->unk1F6 == 0) {
                racer->unk1F6 = 7;
                racer->unk1F7 = ((gWeaponInfo[weapon][2] * racer->unk53E) >> 9) + gWeaponInfo[weapon][2];
            }
            if (chr[0x70] == 3) {
                result = 3;
            }
            done = weapon_fire_current(obj, racer, gWeaponInfo[weapon], updateRateF);
            racer->unk53E = 0x20;
        }
    } else if (ready) {
        if (racer->unk538 != 0) {
            racer->unk538 -= rate;
            if (racer->unk538 < 0) {
                racer->unk538 = 0;
            }
        }
        if (racer->unk53D != 0) {
            racer->unk53D -= rate;
            if (racer->unk53D <= 0) {
                done = weapon_fire_current(obj, racer, gWeaponInfo[weapon], updateRateF);
                racer->unk53D = 0;
            }
        } else if (*(s32 *) D_800A18B0 & gPlayerButtonsHeld) {
            if (chr[0x70] == 0) {
                if (racer->flags.unk8 < 0xD3 && racer->unk538 == 0) {
                    racer->flags.unk8 += 0x2A;
                    racer->flags.unk31 = 0;
                    racer->flags.unk30 = 0;
                    info = gWeaponInfo[weapon];
                    racer->unk53D = ((s8 *) info)[6];
                    if (racer->unk53D < racer->unk1F8 * rate) {
                        racer->unk53D = racer->unk1F8 * rate;
                    }
                    done = 0;
                    if (racer->unk1F6 == 0) {
                        racer->unk1F6 = 7;
                        racer->unk1F7 = info[2];
                    }
                    result = 0;
                    if (racer->unk53D == 0) {
                        done = weapon_fire_current(obj, racer, info, updateRateF);
                    }
                }
            } else {
                info = gWeaponInfo[weapon];
                if ((s8) info[6] == -1) {
                    racer->flags.unk31 = 1;
                    racer->flags.unk30 = 0;
                    done = 1;
                    if (chr[0x70] == 3 && (*(s32 *) D_800A18B0 & gPlayerButtonsPressed)) {
                        if (racer->unkF0 != NULL) {
                            audspat_point_stop(racer->unkF0);
                        }
                        audspat_play_sound_at_position(0xFA, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10),
                                                       *(f32 *) (obj + 0x14), 4, &racer->unkF0);
                    }
                } else if (racer->unk538 == 0) {
                    done = 0;
                    racer->flags.unk31 = 0;
                    if (!racer->flags.unk30) {
                        if ((s8) info[6] == -2) {
                            racer->flags.unk30 = 1;
                            racer->unk53D = 0;
                        } else {
                            racer->flags.unk30 = 0;
                            racer->unk53D = ((s8 *) info)[6];
                        }
                    }
                    if (racer->flags.unk30) {
                        racer->unk53E -= rate;
                        if (racer->unk53E <= 0) {
                            racer->unk53E = 0;
                            done = 1;
                        }
                    }
                    if (racer->unk53D < racer->unk1F8 * rate) {
                        racer->unk53D = racer->unk1F8 * rate;
                    }
                    if (racer->unk1F6 == 0) {
                        racer->unk1F6 = 7;
                        racer->unk1F7 = info[2];
                    }
                    found = chr[0x70];
                    result = found;
                    if (found == 13 && racer->character != 2 && racer->character != 6) {
                        if (racer->held == NULL) {
                            racer->unk53D = 0;
                            result = -1;
                        } else if (*(s16 *) (racer->held + 0x48) == 0x59) {
                            if (*(s16 *) (*(u8 **) (racer->held + 0x68) + 0x1E) < 60) {
                                *(s16 *) (*(u8 **) (racer->held + 0x68) + 0x1E) = 60;
                            }
                        }
                    }
                    if (racer->unk53D == 0 && !done) {
                        done = weapon_fire_current(obj, racer, info, updateRateF);
                    }
                }
            }
            if (chr[0x70] == 2 && racer->unk53D == 0) {
                racer->flags.unk25 ^= 1;
            }
        } else {
            racer->unk53D = 0;
            racer->flags.unk30 = 0;
            racer->flags.unk25 = 0;
            done = 1;
            found = chr[0x70];
            if (found != 1 && found != 5 && found != 7) {
                racer->unk538 = 0;
            }
            if ((s8) gWeaponInfo[weapon][6] == -2) {
                racer->unk53E += rate;
                if (capacity < racer->unk53E) {
                    racer->unk53E = capacity;
                }
            } else {
                racer->unk53E = 0x20;
            }
        }
    } else {
        done = 1;
    }
    if (done) {
        switch (chr[0x70]) {
            case 2:
                if (racer->soundId == 8) {
                    if (racer->sound != NULL) {
                        sound_stop(racer->sound);
                    }
                    sound_play(0xE, &racer->sound);
                    racer->soundId = 0xE;
                    if (racer->unk5D4 != NULL) {
                        sound_stop(racer->unk5D4);
                    }
                    sound_play(0x1E1, &racer->unk5D4);
                }
                break;
            case 6:
                if (racer->sound != NULL && racer->soundId == 1) {
                    sound_stop(racer->sound);
                    racer->soundId = 0;
                }
                break;
            case 4:
                if (att != NULL) {
                    att[0xA7D] = 0;
                    if (racer->sound != NULL && racer->soundId == 0x97) {
                        racer->soundId = 0;
                    }
                }
                break;
        }
        racer->flags.unk25 = 0;
    }
    if (att != NULL && chr[0x70] != 4) {
        att[0xA7D] = 0;
    }
    if (att != NULL && chr[0x70] == 4 && 0.1f < *(f32 *) (att + 0xA58)) {
        racer->flags.unk25 = 1;
    }
    return result;
}
#else
s32 func_80037550(u8 *obj, Racer *racer, f32 updateRateF) {
    f32 x;
    f32 y;
    f32 z;
    s32 next;
    s32 found;
    s32 fire;
    s32 rate;
    s32 result;
    s32 ready;
    u8 *chr;
    s32 hasAmmo;
    UNUSED s32 pad;
    s32 capacity;
    s32 done;
    u8 *att;
    u8 *colour;
    u8 *old;
    u8 *info;
    u8 weapon;

    rate = updateRateF;
    fire = 0;
    result = -1;
    ready = character_module_handler_call(obj, (u8 *) racer);
    chr = char_record_lookup(racer->player, racer->character);
    hasAmmo = weapon_has_ammo((u8 *) racer, chr);
    weapon = chr[0x70];
    capacity = weapon_ammo_capacity(chr, weapon);
    att = NULL;
    done = 0;
    colour = D_800A2E10[chr[0x70]];
    if (racer->light != NULL) {
        light_colour_set(racer->light, colour[0], colour[1], colour[2]);
    }
    if (chr[0x70] != 2 && chr[0x70] != 4) {
        racer->flags.unk25 = 0;
    }
    if (racer->attachment != NULL) {
        att = *(u8 **) (racer->attachment + 0x68);
    }
    if (rate < racer->flags.unk8) {
        racer->flags.unk8 -= rate;
    } else {
        racer->flags.unk8 = 0;
    }
    if ((old = racer->unk1A0) != NULL) {
        if ((racer->unk568 & 0xF) == 10) {
            racer->unk1A0 = NULL;
        } else if (chr[0x70] == 12) {
            if (!(*(s32 *) D_800A18B0 & gPlayerButtonsPressed)) {
                gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
                gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
            } else {
                racer->unk1A0 = NULL;
            }
        }
        if (racer->unk1A0 == NULL) {
            *(s32 *) (*(u8 **) (old + 0x68) + 0x9C) = 0;
            racer->unk538 = 60;
            return -1;
        }
    }
    if ((*(s32 *) D_800A18B0 & gPlayerButtonsPressed) && !hasAmmo) {
        found = 0;
        next = D_800A2E40[chr[0x70]];
        player_items_unlink(racer);
        while (!found) {
            if (next == -1 || ((*(u16 *) (chr + 0xA) & (1 << next)) && ((u16 *) (chr + 0x14))[next] != 0)) {
                found = 1;
            } else {
                next = D_800A2E40[next];
            }
        }
        if (next != -1) {
            racer->flags.weaponDir = weapon_switch_direction(chr, next);
            racer->flags.unk7 = 1;
            racer->unk585 = next;
            chr[0x70] = next;
        }
    }
    /* NOT PORTABLE: the (u32) cast (32-bit pointers) keeps the ROM's materialised base */
    if (*(u16 *) ((u32) D_800FD7A8 + 0xC) != 0xE773) {
        racer->flags.unk7 = 1;
    }
    if (racer->flags.unk7) {
        if (*(s32 *) D_800A18B0 & gPlayerButtonsHeld) {
            gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
            gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
        } else {
            racer->flags.unk7 = 0;
        }
    }
    if (!hasAmmo) {
        gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
        gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
    }
    if (racer->unk568 != 4 && racer->unk2 != 0 && !func_80033F4C(chr[0x70])) {
        player_aim_origin_get(obj, racer, &x, &y, &z);
        if (y <= racer->unk5C) {
            /* 3U: an unsigned 3 here is not shared with the other 3s, so uopt keeps none of them in a register */
            if (chr[0x70] == 3U) {
                racer->unk53E = 0;
                racer->flags.unk31 = 0;
                racer->flags.unk30 = 0;
                done = 1;
            }
            if ((*(s32 *) D_800A18B0 & gPlayerButtonsPressed) && racer->sound == NULL) {
                sound_play(0x1C8, &racer->sound);
                racer->soundId = 0x1C8;
            }
            gPlayerButtonsHeld &= ~*(s32 *) D_800A18B0;
            gPlayerButtonsPressed &= ~*(s32 *) D_800A18B0;
        }
    }
    if (racer->flags.unk31) {
        if (racer->unk53D != 0) {
            racer->unk53D -= rate;
            if (racer->unk53D <= 0) {
                racer->unk53D = 0;
                fire = 1;
            }
        } else if (!ready || (*(s32 *) D_800A18B0 & gPlayerButtonsHeld)) {
            done = 1;
            if (racer->unk1F4 == 0) {
                racer->unk1F4 = 15;
            }
            racer->unk53E += rate;
            if (chr[0x70] == 3) {
                racer->unk53E += rate;
            }
            if (capacity < racer->unk53E) {
                racer->unk53E = capacity;
            }
        } else if ((found = chr[0x70]) == 11) {
            if ((racer->unk568 & ~0x20) != 10) {
                result = found;
                racer->unk53D = 0x1A;
            } else {
                racer->unk53D = 0;
                racer->flags.unk31 = 0;
            }
        } else {
            fire = 1;
        }
        if (fire) {
            racer->flags.unk31 = 0;
            racer->unk53D = 0;
            racer->unk538 = 0;
            if (racer->unk1F6 == 0) {
                racer->unk1F6 = 7;
                racer->unk1F7 = ((gWeaponInfo[weapon][2] * racer->unk53E) >> 9) + gWeaponInfo[weapon][2];
            }
            if (chr[0x70] == 3) {
                result = 3;
            }
            done = weapon_fire_current(obj, racer, gWeaponInfo[weapon], updateRateF);
            racer->unk53E = 0x20;
        }
    } else if (ready) {
        if (racer->unk538 != 0) {
            racer->unk538 -= rate;
            if (racer->unk538 < 0) {
                racer->unk538 = 0;
            }
        }
        if (racer->unk53D != 0) {
            racer->unk53D -= rate;
            if (racer->unk53D <= 0) {
                done = weapon_fire_current(obj, racer, gWeaponInfo[weapon], updateRateF);
                racer->unk53D = 0;
            }
        } else if (*(s32 *) D_800A18B0 & gPlayerButtonsHeld) {
            if (chr[0x70] == 0) {
                if (racer->flags.unk8 < 0xD3 && racer->unk538 == 0) {
                    racer->flags.unk8 += 0x2A;
                    racer->flags.unk31 = 0;
                    racer->flags.unk30 = 0;
                    info = gWeaponInfo[weapon];
                    racer->unk53D = ((s8 *) info)[6];
                    if (racer->unk53D < racer->unk1F8 * rate) {
                        racer->unk53D = racer->unk1F8 * rate;
                    }
                    done = 0;
                    if (racer->unk1F6 == 0) {
                        racer->unk1F6 = 7;
                        racer->unk1F7 = info[2];
                    }
                    result = 0;
                    if (racer->unk53D == 0) {
                        done = weapon_fire_current(obj, racer, info, updateRateF);
                    }
                }
            } else {
                info = gWeaponInfo[weapon];
                if ((s8) info[6] == -1) {
                    racer->flags.unk31 = 1;
                    racer->flags.unk30 = 0;
                    done = 1;
                    if (chr[0x70] == 3 && (*(s32 *) D_800A18B0 & gPlayerButtonsPressed)) {
                        if (racer->unkF0 != NULL) {
                            audspat_point_stop(racer->unkF0);
                        }
                        audspat_play_sound_at_position(0xFA, *(f32 *) (obj + 0xC), *(f32 *) (obj + 0x10),
                                                       *(f32 *) (obj + 0x14), 4, &racer->unkF0);
                    }
                } else if (racer->unk538 == 0) {
                    done = 0;
                    racer->flags.unk31 = 0;
                    if (!racer->flags.unk30) {
                        if ((s8) info[6] == -2) {
                            racer->flags.unk30 = 1;
                            racer->unk53D = 0;
                        } else {
                            racer->flags.unk30 = 0;
                            racer->unk53D = ((s8 *) info)[6];
                        }
                    }
                    if (racer->flags.unk30) {
                        racer->unk53E -= rate;
                        if (racer->unk53E <= 0) {
                            racer->unk53E = 0;
                            done = 1;
                        }
                    }
                    if (racer->unk53D < racer->unk1F8 * rate) {
                        racer->unk53D = racer->unk1F8 * rate;
                    }
                    if (racer->unk1F6 == 0) {
                        racer->unk1F6 = 7;
                        racer->unk1F7 = info[2];
                    }
                    found = chr[0x70];
                    result = found;
                    if (found == 13 && racer->character != 2 && racer->character != 6) {
                        if (racer->held == NULL) {
                            racer->unk53D = 0;
                            result = -1;
                        } else if (*(s16 *) (racer->held + 0x48) == 0x59) {
                            if (*(s16 *) (*(u8 **) (racer->held + 0x68) + 0x1E) < 60) {
                                *(s16 *) (*(u8 **) (racer->held + 0x68) + 0x1E) = 60;
                            }
                        }
                    }
                    if (racer->unk53D == 0 && !done) {
                        done = weapon_fire_current(obj, racer, info, updateRateF);
                    }
                }
            }
            if (chr[0x70] == 2 && racer->unk53D == 0) {
                racer->flags.unk25 ^= 1;
            }
        } else {
            racer->unk53D = 0;
            racer->flags.unk30 = 0;
            racer->flags.unk25 = 0;
            done = 1;
            found = chr[0x70];
            if (found != 1 && found != 5 && found != 7) {
                racer->unk538 = 0;
            }
            if ((s8) gWeaponInfo[weapon][6] == -2) {
                racer->unk53E += rate;
                if (capacity < racer->unk53E) {
                    racer->unk53E = capacity;
                }
            } else {
                racer->unk53E = 0x20;
            }
        }
    } else {
        done = 1;
    }
    if (done) {
        switch (chr[0x70]) {
            case 2:
                if (racer->soundId == 8) {
                    if (racer->sound != NULL) {
                        sound_stop(racer->sound);
                    }
                    sound_play(0xE, &racer->sound);
                    racer->soundId = 0xE;
                    if (racer->unk5D4 != NULL) {
                        sound_stop(racer->unk5D4);
                    }
                    sound_play(0x1E1, &racer->unk5D4);
                }
                break;
            case 6:
                if (racer->sound != NULL && racer->soundId == 1) {
                    sound_stop(racer->sound);
                    racer->soundId = 0;
                }
                break;
            case 4:
                if (att != NULL) {
                    att[0xA7D] = 0;
                    if (racer->sound != NULL && racer->soundId == 0x97) {
                        racer->soundId = 0;
                    }
                }
                break;
        }
        racer->flags.unk25 = 0;
    }
    if (att != NULL && chr[0x70] != 4) {
        att[0xA7D] = 0;
    }
    if (att != NULL && chr[0x70] == 4 && 0.1f < *(f32 *) (att + 0xA58)) {
        racer->flags.unk25 = 1;
    }
    return result;
}
#endif

/* JFG: switch to the next owned weapon (slots 0..15, wrapping) (0x80038324). */
void weapon_advance_owned(u8 *obj, Racer *racer) {
    s32 weapon;
    s32 cur;
    u8 *chr;
    u16 bit;
    u16 owned;

    chr = char_record_lookup(racer->player, racer->character);
    cur = chr[0x70];
    bit = 1 << cur;
    owned = *(u16 *) (chr + 0xA);
    weapon = cur;
    do {
        if (weapon == 15) {
            weapon = 0;
            bit = 1;
        } else {
            weapon++;
            bit <<= 1;
            if (!chr) {}
        }
    } while (!(owned & bit));
    if (weapon != cur) {
        if (cur == 2 && racer->sound != 0) {
            sound_stop(racer->sound);
            racer->soundId = 0;
        }
        chr[0x70] = weapon;
        racer->flags.unk7 = 0;
        racer->flags.weaponDir |= 2;
        racer->flags.unk30 = 0;
        player_drop_held_object(obj);
        player_items_unlink(racer);
    }
}

/* JFG: switch to `weapon` if owned and not already selected; returns 1 if switched (0x80038430). */
s32 weapon_select(u8 *obj, Racer *racer, s32 weapon) {
    u8 *chr = char_record_lookup(racer->player, racer->character);
    u8 cur = chr[0x70];

    if (weapon != cur && (*(u16 *) (chr + 0xA) & (1 << weapon))) {
        if (cur == 2 && racer->sound != 0) {
            sound_stop(racer->sound);
            racer->soundId = 0;
        }
        racer->flags.weaponDir = weapon_switch_direction(chr, weapon);
        racer->flags.unk30 = 0;
        racer->flags.unk7 = 0;
        chr[0x70] = weapon;
        player_drop_held_object(obj);
        player_items_unlink(racer);
        return 1;
    }
    return 0;
}

/* JFG: switch to the previous owned weapon (slots 15..0, wrapping) (0x80038528). */
void weapon_select_prev(u8 *obj, Racer *racer) {
    s32 weapon;
    s32 cur;
    u8 *chr;
    u16 bit;

    chr = char_record_lookup(racer->player, racer->character);
    cur = chr[0x70];
    bit = 1 << cur;
    weapon = cur;
    do {
        if (weapon == 0) {
            weapon = 15;
            bit = 0x8000;
        } else {
            weapon--;
            bit >>= 1;
        }
    } while (!(*(u16 *) (chr + 0xA) & bit));
    if (weapon != cur) {
        if (cur == 2 && racer->sound != 0) {
            sound_stop(racer->sound);
            racer->soundId = 0;
        }
        chr[0x70] = weapon;
        racer->flags.unk7 = 0;
        racer->flags.weaponDir |= 1;
        racer->flags.unk30 = 0;
        player_drop_held_object(obj);
        player_items_unlink(racer);
    }
}

void func_80038630(UNUSED s32 arg0, Racer *racer) {
    if (racer->light != NULL) {
        light_colour_set(racer->light, D_800A2E10[0][0], D_800A2E10[0][1], D_800A2E10[0][2]);
    }
    if (racer->sound != 0) {
        sound_stop(racer->sound);
    }
    sound_play(3, &racer->sound);
    racer->soundId = 3;
    racer->flags.unk25 = 1;
}

void func_80038F7C(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9);
void weapon_fire_standard(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9,
                   s32 arg10);
void weapon_fire_triple_shot(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9);
void weapon_fire_chain_shot(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8,
                   u32 arg9);
void player_attachment_spawn(s32 owner, Racer *racer, UNUSED s32 arg2);
void weapon_fire_spread_pair(UNUSED s32 arg0, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, UNUSED s32 arg8,
                  UNUSED s32 arg9);
void func_80039918(s32 owner, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9);
void weapon_fire_velocity_shot(s32 owner, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 yaw, s16 pitch, f32 speed, UNUSED s32 arg8,
                  UNUSED s32 arg9);
void weapon_fire_grenade(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9,
                   u8 type, u8 argB);
s32 weapon_throw_or_hold(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9);
void func_80039ECC(s32 owner, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8);
void player_aim_origin_get(u8 *obj, Racer *racer, f32 *x, f32 *y, f32 *z);
void func_8003B590(u8 *obj, s32 index);
void *mempool_alloc_safe(s32 size, u32 colour);
/* The module trap with a pointer and three floats (`func_80054530_pfff` in undefined_syms.us.txt). */
void func_80054530_pfff(void *arg0, f32 x, f32 y, f32 z, s32 arg4, s32 arg5, s32 arg6);

/* JFG: fires the character's current weapon (chr[0x70]) with the weapon info: returns 1 when it has no ammo;
   spreads the aim (0x1CA/0x1CC) randomly, dispatches by weapon type and uses one round of ammo. Returns 1 when
   weapon 13's weapon_throw_or_hold returned 0, else 0. */
s32 weapon_fire_current(u8 *obj, Racer *racer, u8 *info, f32 updateRate) {
    s16 pitch;
    UNUSED s32 pad;
    s32 type;
    s32 arg;
    s32 grenade;
    s32 fired;
    f32 x;
    f32 y;
    f32 z;
    s32 count;
    u8 *chr;
    s32 saved;
    u8 *target;

    chr = char_record_lookup(racer->player, racer->character);
    if (D_800A5074 != 0) {
        if (((u16 *) (chr + 0x14))[chr[0x70]] == 0) {
            ((u16 *) (chr + 0x14))[chr[0x70]] = 100;
        }
    }
    if (!weapon_has_ammo((u8 *) racer, chr)) {
        return 1;
    }
    racer->unk1CA += rand_range(-*(s16 *) (info + 8), *(s16 *) (info + 8));
    racer->unk1CC += rand_range(-*(s16 *) (info + 0xA), *(s16 *) (info + 0xA));
    target = **(u8 ***) (obj + 0x6C);
    if (target != NULL && *(f32 **) (target + 0x68) != NULL && chr[0x70] == 2 &&
        !(((u16 *) (chr + 0x14))[chr[0x70]] & 3)) {
        x = *(f32 *) (obj + 0xC);
        y = *(f32 *) (obj + 0x10);
        z = *(f32 *) (obj + 0x14);
        saved = *(s32 *) (obj + 0x84);
        *(s32 *) (obj + 0x84) = 1;
        *(f32 *) (obj + 0xC) = (*(f32 **) (target + 0x68))[0];
        *(f32 *) (obj + 0x10) = (*(f32 **) (target + 0x68))[1] + 3.0f;
        *(f32 *) (obj + 0x14) = (*(f32 **) (target + 0x68))[2];
        obj_spawn_particle(obj, 2);
        *(s32 *) (obj + 0x84) = saved;
        *(f32 *) (obj + 0xC) = x;
        *(f32 *) (obj + 0x10) = y;
        *(f32 *) (obj + 0x14) = z;
    }
    player_aim_origin_get(obj, racer, &x, &y, &z);
    grenade = 0;
    fired = 0;
    racer->unk538 = info[5];
    switch (chr[0x70]) {
        case 13:
            if (racer->unk568 == 5 || racer->unk568 == 11 || racer->unkFC != 0) {
                pitch = racer->unk1CC;
            } else {
                pitch = 0x2000;
            }
            if (weapon_throw_or_hold((s32) obj, racer, x, y, z, racer->unk1CA, pitch, *(f32 *) (info + 0x10), info[3],
                                     info[7])) {
                if (racer->character != 2 && racer->character != 6) {
                    return 0;
                }
            } else {
                fired = 1;
            }
            break;
        case 11:
            type = 1;
            arg = (racer->unk53E - 0x20) >> 4;
            if (arg == 0) {
                type = 0;
            }
            grenade = 1;
            break;
        case 12:
            type = 2;
            arg = 0;
            grenade = 1;
            break;
        case 10:
            if (racer->unk568 == 5 || racer->unk568 == 11 || racer->unkFC != 0) {
                pitch = racer->unk1CC;
            } else {
                pitch = 0x1800;
            }
            weapon_fire_spread_pair((s32) obj, (s32) racer, x, y, z, racer->unk1CA, pitch, *(f32 *) (info + 0x10), info[3], info[7]);
            break;
        case 9:
            weapon_fire_velocity_shot((s32) obj, (s32) racer, x, y, z, racer->unk1CA, racer->unk1CC, *(f32 *) (info + 0x10), info[3],
                          info[7]);
            break;
        case 8:
            func_8003B590(obj, 4);
            if (racer->unk568 == 5 || racer->unk568 == 11 || racer->unkFC != 0) {
                pitch = racer->unk1CC;
            } else {
                pitch = 0x1800;
            }
            func_80039918((s32) obj, (s32) racer, x, y, z, racer->unk1CA, pitch, *(f32 *) (info + 0x10), info[3], info[7]);
            break;
        case 6:
            if (racer->unk564 == NULL) {
                racer->unk564 = mempool_alloc_safe(0x624, 0xFFFF);
                func_80054530(obj, racer->unk564);
            }
            func_80054530_pfff(racer->unk564, x, y, z, racer->unk1CA, racer->unk1CC, updateRate);
            break;
        case 5:
            weapon_fire_triple_shot((s32) obj, racer, x, y, z, racer->unk1CA, racer->unk1CC, *(f32 *) (info + 0x10),
                                    info[3], info[7]);
            break;
        case 1:
            weapon_fire_chain_shot((s32) obj, racer, x, y, z, racer->unk1CA, racer->unk1CC, *(f32 *) (info + 0x10),
                                   info[3], info[7]);
            break;
        case 4:
            player_attachment_spawn((s32) obj, racer, updateRate);
            break;
        case 3:
            func_80038F7C((s32) obj, racer, x, y, z, racer->unk1CA, racer->unk1CC, *(f32 *) (info + 0x10),
                          racer->unk53E >> 5, info[7]);
            break;
        case 14:
            if (racer->unk568 == 5 || racer->unk568 == 11 || racer->unkFC != 0) {
                pitch = racer->unk1CC;
            } else {
                pitch = 0x1800;
            }
            func_80039ECC((s32) obj, (s32) racer, x, y, z, racer->unk1CA, pitch, *(f32 *) (info + 0x10), info[7]);
            break;
        default:
            func_8003B590(obj, 3);
            if ((s8) info[6] < 0) {
                count = racer->unk53E >> 5;
            } else if (chr[0x70] == 0 && ((u16 *) (chr + 0x14))[chr[0x70]] == 0) {
                count = 0;
            } else {
                count = info[3];
            }
            weapon_fire_standard((s32) obj, racer, x, y, z, racer->unk1CA, racer->unk1CC, *(f32 *) (info + 0x10), count,
                                 info[7], info[1]);
            break;
    }
    if (grenade) {
        if (racer->unk568 == 5 || racer->unk568 == 11 || racer->unkFC != 0) {
            pitch = racer->unk1CC;
        } else {
            pitch = 0x1000;
        }
        weapon_fire_grenade((s32) obj, racer, x, y, z, racer->unk1CA, pitch, *(f32 *) (info + 0x10), info[3], info[7], type, arg);
    }
    if (((u16 *) (chr + 0x14))[chr[0x70]] > 0) {
        ((u16 *) (chr + 0x14))[chr[0x70]]--;
    }
    if (fired) {
        return 1;
    }
    return 0;
}

u8 **get_racer_objects(s32 *numRacers);
void mempool_free(void *data);

/* Frees each player's weapon 6 buffer (0x80038F04). */
void weapon_buffers_release_all(void) {
    s32 numRacers;
    u8 **racers = get_racer_objects(&numRacers);

    while (numRacers--) {
        u8 *racer = *(u8 **) (*racers++ + 0x68);
        if (*(void **) (racer + 0x564) != NULL) {
            mempool_free(*(void **) (racer + 0x564));
        }
    }
}

typedef struct Spawn13E {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ s8 unkA;
    /* 0x0B */ s8 unkB;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ s32 owner;
} Spawn13E;

void func_80038F7C(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9) {
    Spawn13E setup;
    u8 *obj;

    setup.objectID = 0x13E;
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.unkC = arg5;
    setup.unkE = arg6;
    setup.unk10 = arg7;
    setup.unkA = arg8;
    setup.unkB = arg9;
    setup.owner = owner;
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
    }
    stats_shot_add(3);
    if (racer->sound != 0) {
        sound_stop(racer->sound);
    }
    sound_play(0xE1, &racer->sound);
    racer->soundId = 0xE1;
}

/* (Spawn50, D_800A1790 and D_800A1850 are declared above func_80031090.) */

/* JFG: fire object 0x50 for the character's current weapon (its two weapon table entries), with the weapon's
 * sound: 8 for weapon 2 (kept if already playing), 3 for weapon 7 in state 11 or when arg8 is set, else 0xE */
void weapon_fire_standard(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9,
                   s32 arg10) {
    Spawn50 setup;
    u8 *obj;
    u8 *chr;

    chr = char_record_lookup(racer->player, racer->character);
    setup.objectID = 0x50;
    setup.size = sizeof(Spawn50);
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.unkA = arg8;
    setup.unkB = arg9;
    setup.unkC = arg5;
    setup.unkE = arg6;
    setup.unk10 = arg10;
    setup.unk14 = arg7;
    setup.owner = owner;
    setup.unk3 = 0;
    setup.unk11 = 0;
    setup.unk1C = D_800A1790[chr[0x70]];
    setup.unk20 = D_800A1850[chr[0x70]];
    setup.weapon = chr[0x70];
    setup.unk13 = -1;
    stats_shot_add(chr[0x70]);
    if (chr[0x70] == 2) {
        if (racer->sound == 0 || racer->soundId != 8) {
            if (racer->sound != 0) {
                sound_stop(racer->sound);
            }
            sound_play(8, &racer->sound);
            racer->soundId = 8;
        }
    } else {
        if (racer->sound != 0) {
            sound_stop(racer->sound);
        }
        if (chr[0x70] == 7 && racer->unk568 == 11) {
            racer->soundId = 3;
            sound_play(3, &racer->sound);
        } else if (arg8) {
            racer->soundId = 3;
            sound_play(3, &racer->sound);
            racer->flags.unk25 = 1;
        } else {
            racer->soundId = 0xE;
            sound_play(0xE, &racer->sound);
        }
    }
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
    }
}

typedef struct SpawnA4 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ u8 unkA;
    /* 0x0B */ u8 unkB;
    /* 0x0C */ f32 unkC;
    /* 0x10 */ s32 owner;
    /* 0x14 */ void * N64P chain;
    /* 0x18 */ s16 unk18;
    /* 0x1A */ s16 unk1A;
    /* 0x1C */ s16 unk1C;
    /* 0x1E */ s16 unk1E;
    /* 0x20 */ s16 unk20;
    /* 0x22 */ s16 unk22;
    /* 0x24 */ u8 unk24;
    /* 0x25 */ u8 chainId;
    /* 0x26 */ u8 unk26;
} SpawnA4;

/* JFG: fire three 0xA4 shots without a chain: two at random spins (the second turned by 0x8000), then a straight
 * one, each one weaker (unkB - 1) */
void weapon_fire_triple_shot(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9) {
    SpawnA4 setup;
    u8 *obj;

    stats_shot_add(5);
    setup.objectID = 0xA4;
    setup.size = sizeof(SpawnA4);
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.unk1E = arg5;
    setup.unk20 = arg6;
    setup.unkC = arg7;
    setup.unkA = arg8;
    setup.unkB = arg9;
    setup.owner = owner;
    setup.unk3 = 0;
    setup.unk24 = 0;
    setup.unk26 = 5;
    if (racer->sound != 0) {
        sound_stop(racer->sound);
    }
    setup.unk18 = 0;
    setup.unk1A = rand_range(0x40, 0x300);
    if (rand_range(0, 1) == 1) {
        setup.unk1A = -setup.unk1A;
    }
    setup.unk1C = rand_range(0, 10);
    setup.unk22 = rand_range(1, 5);
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
    }
    setup.unkB--;
    setup.unk18 = -0x8000;
    setup.unk1A = rand_range(0x40, 0x300);
    setup.unk1C = rand_range(0, 10);
    setup.unk22 = rand_range(1, 5);
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
    }
    setup.unkB--;
    setup.unk18 = -0x8000;
    setup.unk1A = 0;
    setup.unk1C = 0;
    setup.unk22 = 0;
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
    }
    if (racer->sound != 0) {
        sound_stop(racer->sound);
    }
    sound_play(0x95, &racer->sound);
    racer->soundId = 0x95;
}

void *chain_slot_find_shortest(void *obj, u8 *id);

/* JFG: fire object 0xA4 at (x, y, z), attached to the owner's shortest chain; weaker without one. */
void weapon_fire_chain_shot(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8,
                   u32 arg9) {
    SpawnA4 setup;
    u8 *obj;
    u8 id;

    stats_shot_add(1);
    setup.objectID = 0xA4;
    setup.size = sizeof(SpawnA4);
    setup.unk3 = 0;
    setup.chain = chain_slot_find_shortest((void *) owner, &id); // the owner object's address is passed as an s32
    setup.chainId = id;
    setup.unk24 = 1;
    setup.unkB = arg9;
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.unk1E = arg5;
    setup.unk20 = arg6;
    setup.unkC = arg7;
    setup.unkA = arg8;
    if (setup.chain == NULL) {
        setup.unkB = (arg9 & 0xFF) >> 2;
    }
    setup.owner = owner;
    setup.unk26 = 1;
    if (racer->sound != 0) {
        sound_stop(racer->sound);
    }
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
    }
    if (racer->sound != 0) {
        sound_stop(racer->sound);
    }
    sound_play(0x95, &racer->sound);
    racer->soundId = 0x95;
}

typedef struct SpawnB6 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x04 */ s16 x, y, z;
    /* 0x0C */ u8 padC[4];
    /* 0x10 */ s32 owner;
    /* 0x14 */ s16 unk14[3];
    /* 0x1A */ s16 unk1A[3];
    /* 0x20 */ s16 unk20[3];
    /* 0x26 */ s16 unk26;
    /* 0x28 */ u8 unk28;
    /* 0x29 */ u8 unk29;
    /* 0x2A */ u8 unk2A;
} SpawnB6;

extern u8 D_800A1553;

/* JFG: give the player its attached object 0xB6 (spawned once), flag it, and set the player's sound to 0x97. */
void player_attachment_spawn(s32 owner, Racer *racer, UNUSED s32 arg2) {
    SpawnB6 setup;
    u8 *obj = racer->attachment;
    u8 *data;

    if (obj == NULL) {
        setup.objectID = 0xB6;
        setup.size = sizeof(SpawnB6);
        setup.owner = owner;
        setup.unk28 = D_800A1553;
        setup.x = 0;
        setup.y = 0;
        setup.z = 0;
        setup.unk26 = 400;
        setup.unk2A = 0;
        setup.unk14[0] = 0;
        setup.unk1A[0] = 0x800;
        setup.unk20[0] = 0x2000;
        setup.unk14[1] = 0x4000;
        setup.unk1A[1] = -0x1200;
        setup.unk20[1] = 0x2000;
        setup.unk14[2] = 0;
        setup.unk1A[2] = 0x800;
        setup.unk20[2] = -0x2000;
        setup.unk29 = 0;
        racer->attachment = spawn_object(&setup, 1);
        *(s32 *) (racer->attachment + 0x3C) = 0;
        obj = racer->attachment;
    }
    data = *(u8 **) (obj + 0x68);
    data[0xA7D] = 1;
    if (racer->soundId != 0x97) {
        if (racer->sound != 0) {
            sound_stop(racer->sound);
        }
        racer->soundId = 0x97;
    }
}

typedef struct SpawnF0 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ f32 unk10;
} SpawnF0;

s32 rand_range(s32 min, s32 max);

/* JFG: spawn two objects 0xF0 at (x, y, z) with randomised angles (0x800397E0). */
void weapon_fire_spread_pair(UNUSED s32 arg0, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, UNUSED s32 arg8,
                  UNUSED s32 arg9) {
    s32 i;
    u8 *obj;
    SpawnF0 setup;

    setup.objectID = 0xF0;
    setup.size = 0x14;
    setup.unk3 = 0;
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.unk10 = arg7;
    for (i = 0; i != 2;) {
        setup.unkA = rand_range(-0x800, 0x800) + arg5;
        setup.unkC = rand_range(-0x800, 0x800) + arg6;
        setup.unkE = rand_range(2, 4);
        obj = spawn_object(&setup, 1);
        i++;
        if (obj != NULL) {
            *(s32 *) (obj + 0x3C) = 0;
        }
    }
}

typedef struct Spawn72 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ s8 unkA;
    /* 0x0B */ s8 unkB;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ s32 owner;
    /* 0x18 */ u8 unk18;
} Spawn72;

void func_80039918(s32 owner, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9) {
    u8 *obj;
    Spawn72 setup;

    stats_shot_add(8);
    setup.objectID = 0x72;
    setup.size = 0x1C;
    setup.unk3 = 0;
    setup.unk18 = 0;
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.unkC = arg5;
    setup.unkE = arg6;
    setup.unk10 = arg7;
    setup.unkA = arg8;
    setup.unkB = arg9;
    setup.owner = owner;
    obj = spawn_object(&setup, 1);
    sound_play(0x2F, NULL);
    player_voice_play(owner, 2);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
    }
}

typedef struct Spawn39 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ s16 padA;
    /* 0x0C */ s32 owner;
} Spawn39;

f32 func_80049C30(s32 angle); /* cosine of a 16-bit angle */
f32 func_80049C34(s32 angle); /* sine of a 16-bit angle */

/* JFG: spawn object 0x39 at (x, y, z), moving at `speed` along (yaw, pitch) (0x80039A38). */
void weapon_fire_velocity_shot(s32 owner, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 yaw, s16 pitch, f32 speed, UNUSED s32 arg8,
                  UNUSED s32 arg9) {
    Spawn39 setup;
    u8 *obj;

    setup.objectID = 0x39;
    setup.size = 0xA;
    setup.owner = owner;
    setup.unk3 = 0;
    setup.x = x;
    setup.y = y;
    setup.z = z;
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(f32 *) (obj + 0x1C) = -func_80049C34(yaw) * func_80049C30(pitch) * speed;
        *(f32 *) (obj + 0x20) = func_80049C34(pitch) * speed;
        *(f32 *) (obj + 0x24) = -func_80049C30(yaw) * func_80049C30(pitch) * speed;
        sound_play(0x2F, NULL);
        player_voice_play(owner, 2);
        *(s32 *) (obj + 0x3C) = 0;
        stats_shot_add(9);
    }
}

typedef struct SpawnGrenade {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ u8 type;
    /* 0x0B */ u8 unkB;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ s32 owner;
    /* 0x18 */ s8 unk18;
    /* 0x19 */ s8 unk19;
} SpawnGrenade;

/* Spawns one of the three grenade objects (0x80039B98). */
void weapon_fire_grenade(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9,
                   u8 type, u8 argB) {
    SpawnGrenade setup;
    u8 *obj;
    s32 weapon;

    if (type == 0) {
        setup.objectID = 0x127;
        weapon = 11;
    } else if (type == 1) {
        setup.objectID = 0x147;
        weapon = 11;
    } else {
        setup.objectID = 0x148;
        weapon = 12;
    }
    setup.size = 0x1C;
    setup.unk3 = 1;
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.type = type;
    setup.unkB = argB;
    setup.unkC = arg5;
    setup.unkE = arg6;
    setup.unk10 = arg7;
    setup.owner = owner;
    setup.unk18 = arg8;
    setup.unk19 = arg9;
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        *(s32 *) (obj + 0x3C) = 0;
        if (type == 2) {
            *(u8 **) ((u8 *) racer + 0x1A0) = obj;
        }
        stats_shot_add(weapon);
    }
    sound_play(0x2F, NULL);
    player_voice_play(owner, 2);
}

typedef struct SpawnF7 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ u8 unkE;
    /* 0x0F */ u8 unkF;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ s32 owner;
} SpawnF7;

/* The module trap called with a float in a3; needs `func_80054530_pssf = 0x80054530;` in undefined_syms.us.txt. */
void func_80054530_pssf(u8 *obj, s16 arg1, s16 arg2, f32 arg3);

/* JFG: throws the held object 0x59 (along arg5/arg6 at arg7) if the player holds one (any other held object is
 * dropped), otherwise spawns object 0xF7, which characters 2 and 6 keep holding; returns whether it threw or got
 * something to hold (then with sound 0xF1). */
s32 weapon_throw_or_hold(s32 owner, Racer *racer, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8, s32 arg9) {
    s32 done;
    SpawnF7 setup;
    u8 *obj;
    u8 *held;

    done = FALSE;
    held = racer->held;
    if (held != NULL) {
        if (*(s16 *) (held + 0x48) == 0x59) {
            func_80054530_pssf(held, arg5, arg6, arg7);
            racer->held = NULL;
            done = TRUE;
        } else {
            player_drop_held_object((u8 *) owner);
        }
    }
    if (!done) {
        setup.objectID = 0xF7;
        setup.x = x;
        setup.y = y;
        setup.z = z;
        setup.unkA = arg5;
        setup.unkC = arg6;
        setup.unkE = arg8;
        setup.unkF = arg9;
        setup.unk10 = arg7;
        setup.owner = owner;
        if (racer->character == 2 || racer->character == 6) {
            setup.owner = 0;
            done = TRUE;
        }
        obj = spawn_object(&setup, 1);
        if (obj != NULL) {
            *(s32 *) (obj + 0x3C) = 0;
            if (setup.owner != 0) {
                racer->held = obj;
            }
        }
    }
    if (done) {
        if (racer->sound != 0) {
            sound_stop(racer->sound);
        }
        sound_play(0xF1, &racer->sound);
        racer->soundId = 0xF1;
        player_voice_play(owner, 2);
        return TRUE;
    }
    return FALSE;
}

typedef struct Spawn13A {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ s32 owner;
} Spawn13A;

void func_80039ECC(s32 owner, UNUSED s32 arg1, f32 x, f32 y, f32 z, s16 arg5, s16 arg6, f32 arg7, s32 arg8) {
    u8 *obj;
    Spawn13A setup;

    setup.objectID = 0x13A;
    setup.x = x;
    setup.y = y;
    setup.z = z;
    setup.unkA = arg8 * 6;
    setup.unkC = arg5;
    setup.unkE = arg6;
    setup.unk10 = arg7;
    setup.owner = owner;
    obj = spawn_object(&setup, 1);
    if (obj != NULL) {
        sound_play(0x2F, NULL);
        player_voice_play(owner, 2);
        *(s32 *) (obj + 0x3C) = 0;
        stats_shot_add(14);
    }
}

/* A hit part of an aim target (0x34 bytes) */
typedef struct AimPart {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x2E - 0x18];
    /* 0x2E */ u8 weight; // the chance of aiming at this part
    /* 0x2F */ u8 pad2F;
    /* 0x30 */ u32 unk31 : 1;
    /* 0x30 */ u32 disabled : 1;
    /* 0x30 */ u32 unk0 : 30;
} AimPart;

/* An aim target's hit data (the object's 0x4C) */
typedef struct AimHit {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 health;
    /* 0x08 */ u8 pad8[4];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x32 - 0x18];
    /* 0x32 */ s16 numParts;
    /* 0x34 */ u8 pad34[0x40 - 0x34];
    /* 0x40 */ AimPart * N64P parts;
} AimHit;

typedef struct AimHeader {
    /* 0x00 */ u8 pad0[0x14];
    /* 0x14 */ u16 flags; // 0x40: can be aimed at, 0x1000: not now
} AimHeader;

/* An object as func_80039FCC sees it (the player's and the targets) */
typedef struct AimObject {
    /* 0x00 */ s16 yaw;
    /* 0x02 */ s16 pitch;
    /* 0x04 */ u8 pad4[0x40 - 0x4];
    /* 0x40 */ AimHeader * N64P header;
    /* 0x44 */ u8 pad44[4];
    /* 0x48 */ s16 behaviourID;
    /* 0x4A */ u8 pad4A[2];
    /* 0x4C */ AimHit * N64P hit;
    /* 0x50 */ u8 pad50[0x68 - 0x50];
    /* 0x68 */ void * N64P unk68; // for behaviour 0x9B: its owner first; for 0x18: a state with 0x1A
} AimObject;

s32 character_has_item(s32 player, s32 character, s32 item);
s32 character_module_handler_call(u8 *obj, u8 *racer);
void player_items_unlink(Racer *racer);

/* JFG: the auto aim. The target kept from the last frame stays while it is alive, within range and within
 * lockYawRange/lockPitchRange (degrees) of the player's facing; otherwise (or if one is better: nearer, with
 * behaviour 0x9B first) the best object within range and yawRange/pitchRange becomes the target. The aim
 * angles (0x1C6/0x1C8) point at the target and 0x1CA/0x1CC at one of its hit parts picked at random by weight.
 * Nearing a target sets the aim lock (0x541), whose start plays a sound.
 * NOT PORTABLE: the target pointer is kept in the s32 field 0x1A4 (the port's game code is 32-bit). */
void func_80039FCC(AimObject *obj, Racer *racer, f32 range, f32 yawRange, f32 pitchRange, f32 lockYawRange,
                   f32 lockPitchRange, UNUSED s32 updateRate) {
    s32 a; // the object list's first index; a target's part count
    s32 b; // the object list's end; the part index
    u8 *chr;
    s32 flag;
    s32 lockLeft;
    s32 total;
    s16 yaw;
    s16 pitch;
    s16 bestYaw;
    s16 bestPitch;
    f32 d;
    f32 dy;
    f32 dist;
    f32 x;
    f32 y;
    f32 z;
    f32 dx;
    f32 dz;
    f32 bestScore;
    f32 curScore;
    f32 score;
    AimObject *o;
    AimObject **list;
    AimObject *best;
    AimPart *parts;
    AimHit *hit;
    s16 yawLimit;
    s16 pitchLimit;

    chr = char_record_lookup(racer->player, racer->character);
    if (racer->unk1F4 != 0) {
        racer->unk1F4--;
        racer->unk1F8--;
        if (racer->unk1F8 < 0) {
            racer->unk1F8 = 0;
        }
    } else if ((racer->character & 3) != 2) {
        racer->unk1F8 = 4;
    }
    if (racer->flags.aimLock != 0) {
        racer->flags.aimLock--;
    }
    lockLeft = racer->flags.aimLock;
    player_aim_origin_get((u8 *) obj, racer, &x, &y, &z);
    flag = 0;
    range *= range;
    if (chr[0x70] == 0 && character_has_item(racer->player, racer->character, 0x12)) {
        flag = 1;
    }
    if (racer->unk1A4 != 0) {
        o = (AimObject *) racer->unk1A4; // the target kept from the last frame
        yawLimit = lockYawRange * 182.0444f;
        pitchLimit = lockPitchRange * 182.0444f;
        hit = o->hit;
        racer->unk1A4 = 0;
        if (o->behaviourID == 0x9B && flag) {
            yawLimit = 0x2AAA;
            pitchLimit = 0x3800;
        }
        if (hit->health > 0 && (o->behaviourID != 0x18 || ((u8 *) o->unk68)[0x1A] != 12)) {
            dx = x - hit->x;
            dz = z - hit->z;
            dist = dx * dx + dz * dz;
            if (dist < 129600.0f) {
                racer->flags.aimLock = 10;
            }
            if (0.0f < dist && dist < range) {
                yaw = func_80049C84(dx, dz) - obj->yaw;
                if (-yawLimit < yaw && yaw < yawLimit) {
                    d = sqrtf(dist);
                    pitch = func_80049C84(hit->y - y, d) - obj->pitch;
                    if (-pitchLimit < pitch && pitch < pitchLimit) {
                        a = hit->numParts;
                        racer->unk1A4 = (s32) o; // NOT PORTABLE: the target is kept in an s32
                        racer->unk1C8 = pitch + obj->pitch;
                        racer->unk1C6 = yaw + obj->yaw;
                        curScore = -d;
                        if (o->behaviourID == 0x9B) {
                            curScore += 32768.0f;
                        }
                        /* total = 0 in both arms (one written before the if puts its move after a's reload) */
                        if (a == 0) {
                            total = 0;
                            racer->unk1CC = racer->unk1C8;
                            racer->unk1CA = racer->unk1C6;
                        } else {
                            total = 0;
                            parts = hit->parts;
                            for (b = 0; b < a; b++) {
                                if (!parts[b].disabled) {
                                    total += parts[b].weight;
                                }
                            }
                            if (total >= 2) {
                                total = func_80048E2C(1, total);
                            }
                            for (b = 0; total > 0 && b < a; b++) {
                                if (!parts[b].disabled) {
                                    total -= parts[b].weight;
                                }
                            }
                            if (b != 0) {
                                b--;
                            }
                            dx = x - parts[b].x;
                            dist = parts[b].y - y;
                            dz = z - parts[b].z;
                            d = sqrtf(dx * dx + dz * dz);
                            racer->unk1CC = func_80049C84(dist, d);
                            racer->unk1CA = func_80049C84(dx, dz);
                        }
                    }
                }
            }
        }
    }
    yawLimit = yawRange * 182.0444f;
    pitchLimit = pitchRange * 182.0444f;
    list = (AimObject **) objGetObjList(&a, &b);
    best = NULL;
    bestYaw = obj->yaw;
    bestPitch = obj->pitch;
    bestScore = -32768.0f;
    for (; a < b; a++) {
        o = list[a];
        hit = o->hit;
        if (o->behaviourID == 0x9B) {
            if (*(AimObject **) o->unk68 == obj) {
                o = obj;
            } else if (flag) {
                yawLimit = 0x2000;
                pitchLimit = 0x3000;
            }
        }
        if (o != obj && hit != NULL && hit->health > 0 && (o->header->flags & 0x40) &&
            !(o->header->flags & 0x1000) && (o->behaviourID != 0x18 || ((u8 *) o->unk68)[0x1A] != 12)) {
            dx = x - hit->x;
            dz = z - hit->z;
            dist = dx * dx + dz * dz;
            if (0.0f < dist && dist < range) {
                racer->flags.aimLock = 10;
                yaw = func_80049C84(dx, dz) - obj->yaw;
                if (-yawLimit < yaw && yaw < yawLimit) {
                    (&dy)[0] = hit->y - y; // kept in its stack word across sqrtf, as the ROM has it
                    d = sqrtf(dist);
                    pitch = func_80049C84(dy, d) - obj->pitch;
                    if (-pitchLimit < pitch && pitch < pitchLimit) {
                        score = -d;
                        if (o->behaviourID == 0x9B) {
                            score += 32768.0f;
                        }
                        if (bestScore < score) {
                            best = o;
                            bestYaw = yaw + obj->yaw;
                            bestPitch = pitch + obj->pitch;
                            bestScore = score;
                        }
                    }
                }
            }
        }
        if (o->behaviourID == 0x9B && flag) {
            yawLimit = yawRange * 182.0444f;
            pitchLimit = pitchRange * 182.0444f;
        }
    }
    /* best read once through o (the ROM keeps that load for both the hit read and the store) */
    if ((o = best) != NULL && (racer->unk1A4 == 0 || (racer->unk1A4 != 0 && curScore < bestScore))) {
        hit = o->hit;
        total = 0;
        a = hit->numParts;
        racer->unk1A4 = (s32) o; // NOT PORTABLE: the target is kept in an s32
        racer->unk1C8 = bestPitch;
        racer->unk1C6 = bestYaw;
        if (a == 0) {
            racer->unk1CC = racer->unk1C8;
            racer->unk1CA = racer->unk1C6;
        } else {
            parts = hit->parts;
            for (b = 0; b < a; b++) {
                if (!parts[b].disabled) {
                    total += parts[b].weight;
                }
            }
            if (total >= 2) {
                total = func_80048E2C(1, total);
            }
            for (b = 0; total > 0 && b < a; b++) {
                if (!parts[b].disabled) {
                    total -= parts[b].weight;
                }
            }
            if (b != 0) {
                b--;
            }
            dx = x - parts[b].x;
            dist = parts[b].y - y;
            dz = z - parts[b].z;
            d = sqrtf(dx * dx + dz * dz);
            racer->unk1CC = func_80049C84(dist, d);
            racer->unk1CA = func_80049C84(dx, dz);
        }
    }
    if (racer->unk1A4 != 0) {
        racer->unk1F4 = 15;
        if (racer->unk568 != 5 && racer->unk568 != 11) {
            racer->unk1F5 = 30;
            racer->unk1DA = racer->unk1C8 - obj->pitch;
            racer->unk1D8 = racer->unk1C6 - obj->yaw;
        }
    } else {
        racer->unk1C8 = obj->pitch;
        racer->unk1C6 = obj->yaw;
        racer->unk1CC = obj->pitch;
        racer->unk1CA = obj->yaw;
    }
    if (racer->unk50C != 0 && character_module_handler_call((u8 *) obj, (u8 *) racer) &&
        racer->flags.aimLock != 0 && lockLeft == 0 && racer->lockSound == NULL) {
        total = func_80048E2C(0, 1) + 0x1E4;
        sound_play(total, &racer->lockSound);
    }
    player_items_unlink(racer);
}

extern u8 * N64P D_800A18B0;
extern f32 D_800A2E60[20];

/* JFG: stick aiming for character type 7 (when 0x18E is clear): two buttons change the zoom (0x1EC, 1..5); the
   stick is clamped to +-40, and past +-45 it turns the view (0x1E4/0x1E8 eased towards a rate from D_800A2E60,
   limited by 0x1CE/0x1E0), which turns the yaw at 0x11C and the pitch at 0x1E2 (clamped to minPitch..maxPitch).
   Writes the aim offset scaled by rangeX/rangeY; returns whether it is aiming. */
s32 player_stick_aim_update(UNUSED s32 arg0, Racer *racer, s16 rangeX, s16 rangeY, s32 minPitch, s32 maxPitch, s16 *outX,
                  s16 *outY, f32 updateRate) {
    s32 x;
    s32 y;
    u8 *chr;
    s32 manual;
    f32 aimX;
    f32 aimY;
    f32 zoom;
    f32 recip;
    f32 speed;
    f32 scale;
    f32 t;
    s32 i;

    chr = char_record_lookup(racer->player, racer->character);
    manual = 0;
    aimY = 0.0f;
    aimX = 0.0f;

    if (chr != NULL && chr[0x70] == 7 && racer->unk18E == 0) {
        manual = 1;
    }
    x = -D_800F6DB4;
    y = -D_800F6DB8;
    if (manual) {
        if (*(s32 *) (D_800A18B0 + 0x1C) & gPlayerButtonsHeld) {
            speed = 0.05f;
        } else if (*(s32 *) (D_800A18B0 + 0x20) & gPlayerButtonsHeld) {
            speed = -0.05f;
        } else {
            speed = 0.0f;
        }
        speed = racer->unk1F0 + (1.0f - func_80049BEC(0.875f, updateRate)) * (speed - racer->unk1F0);
        zoom = racer->unk1EC + speed * updateRate;

        if (zoom < 1.0f) {
            zoom = 1.0f;
            if (speed < 0.0f) {
                speed = 0.0f;
            }
        }
        if (zoom > 5.0f) {
            zoom = 5.0f;
            if (speed > 0.0f) {
                speed = 0.0f;
            }
        }
        racer->unk1EC = zoom;
        racer->unk1F0 = speed;
    } else {
        racer->unk1F0 = 0.0f;
        zoom = 1.0f;
    }
    recip = 1.0f / zoom;
    scale = 1.0f / ((zoom - 1.0f) * (zoom * 0.5f) + 1.0f);
    rangeX = rangeX * scale;
    rangeY = rangeY * scale;
    if (x < -40) {
        if (x < -45 && racer->unk1CE < 0x2D8 - rangeX) {
            i = -45 - x;
            if (i >= 20) {
                i = 19;
            }
            aimX = -D_800A2E60[i] * recip;
        }
        x = -40;
    }
    if (x > 40) {
        if (x > 45 && rangeX - 0x2D8 < racer->unk1CE) {
            i = x - 45;
            if (i >= 20) {
                i = 19;
            }
            aimX = D_800A2E60[i] * recip;
        }
        x = 40;
    }
    if (y < -40) {
        if (y < -45 && racer->unk1E0 < 0x2D8 - rangeY) {
            i = -45 - y;
            if (i >= 20) {
                i = 19;
            }
            aimY = -D_800A2E60[i] * recip;
        }
        y = -40;
    }
    if (y > 40) {
        if (y > 45 && rangeY - 0x2D8 < racer->unk1E0) {
            i = y - 45;
            if (i >= 20) {
                i = 19;
            }
            aimY = D_800A2E60[i] * recip;
        }
        y = 40;
    }
    t = 1.0f - func_80049BEC(0.8334f, updateRate);
    racer->unk1E4 += (aimX - racer->unk1E4) * t;
    racer->unk1E8 += (aimY - racer->unk1E8) * t;
    if (aimX == 0.0f && racer->unk1E4 > -1.0f && racer->unk1E4 < 1.0f) {
        racer->unk1E4 = 0.0f;
    }
    if (aimY == 0.0f && racer->unk1E8 > -1.0f && racer->unk1E8 < 1.0f) {
        racer->unk1E8 = 0.0f;
    }
    *outX = (rangeX * x) / 40;
    *outY = (rangeY * y) / 40;
    racer->unk11C += (s32) (racer->unk1E4 * updateRate);
    racer->unk1E2 += (s32) (racer->unk1E8 * updateRate);
    if (racer->unk1E2 < minPitch) {
        racer->unk1E2 = minPitch;
    }
    if (racer->unk1E2 > maxPitch) {
        racer->unk1E2 = maxPitch;
    }
    return manual;
}

extern u8 gWeaponInfo[][0x30];

/* Returns whether the character can use its current weapon (0x8003B114). */
s32 weapon_usable_by_character(s8 *ids) {
    u8 *chr = char_record_lookup(ids[0], ids[1]);
    return (gWeaponInfo[chr[0x70]][0] >> ids[1]) & 1;
}

/* JFG: clear every player's link at 0x1A4 that points to obj. */
void players_unlink_object(s32 obj) {
    u8 **racers;
    s32 numRacers;
    s32 i;
    u8 *racer;

    racers = get_racer_objects(&numRacers);
    for (i = 0; i < numRacers; i++, racers++) {
        racer = *(u8 **) (*racers + 0x68);
        if (obj == *(s32 *) (racer + 0x1A4)) {
            *(s32 *) (racer + 0x1A4) = 0;
        }
    }
}

/* JFG: clear every player's references (0x1A4, 0x1D4) to an object. */
void players_forget_object(s32 obj) {
    s32 i;
    s32 numRacers;
    u8 **racers = get_racer_objects(&numRacers);
    Racer *racer;

    for (i = 0; i < numRacers; i++) {
        racer = *(Racer **) (*racers + 0x68);
        if (obj == racer->unk1A4) {
            racer->unk1A4 = 0;
        }
        if (obj == racer->unk1D4) {
            racer->unk1D4 = 0;
        }
        racers++;
    }
}

/* Where a player's shots start (0x8003B418). */
void player_aim_origin_get(u8 *obj, Racer *racer, f32 *x, f32 *y, f32 *z) {
    u8 *model;

    if (racer->flags.useOverride) {
        *x = racer->overridePos[0];
        *y = racer->overridePos[1];
        *z = racer->overridePos[2];
        return;
    }
    model = **(u8 ***) (obj + 0x6C);
    if (*(f32 **) (model + 0x68) != NULL) {
        *x = (*(f32 **) (model + 0x68))[0];
        *y = (*(f32 **) (model + 0x68))[1];
        *z = (*(f32 **) (model + 0x68))[2];
        return;
    }
    *x = *(f32 *) (obj + 0xC);
    *y = *(f32 *) (obj + 0x10);
    *z = *(f32 *) (obj + 0x14);
}

/* JFG: addresses of two tables inside an object's state block (at 0x68). */
u8 *func_8003B4D8(u8 **obj) {
    u8 *state = obj[0x68 / 4];
    return state + 0x240;
}

u8 *func_8003B4E4(u8 **obj) {
    u8 *state = obj[0x68 / 4];
    return state + 0x96;
}

f32 func_8003B4F0(void) {
    return D_800F6DC4;
}

/* JFG: an entry of a table of 0x30-byte records (0x8003B500). */
u8 *weapon_info_get(s32 index) {
    return gWeaponInfo[index];
}

/* Adds a delta to a value clamped to s16, or with flag 0x8000 moves it towards zero (0x8003B51C). */
s32 s16_apply_delta_or_decay(s32 value, s32 delta) {
    if (delta != 0) {
        if ((delta & 0xC000) == 0x8000) {
            if (value < 0) {
                value += delta & 0x3FFF;
                if (value > 0) {
                    value = 0;
                }
            } else {
                value -= delta & 0x3FFF;
                if (value < 0) {
                    value = 0;
                }
            }
        } else {
            value += delta;
            if (value < -0x8000) {
                value = -0x8000;
            }
            if (value >= 0x8000) {
                value = 0x7FFF;
            }
        }
    }
    return value;
}

extern s16 D_800A11C0[][16];

void func_8003B590(u8 *obj, s32 index) {
    u8 *racer;
    s16 *rates;

    if (*(s16 *) (obj + 0x48) == 1) {
        racer = *(u8 **) (obj + 0x68);
        if (index >= 13) {
            index = 0;
        }
        rates = D_800A11C0[index];
        *(s16 *) (racer + 0x586) = s16_apply_delta_or_decay(*(s16 *) (racer + 0x586), rates[0]);
        *(s16 *) (racer + 0x588) = s16_apply_delta_or_decay(*(s16 *) (racer + 0x588), rates[1]);
        *(s16 *) (racer + 0x58A) = s16_apply_delta_or_decay(*(s16 *) (racer + 0x58A), rates[2]);
    }
}

extern u8 D_800A2EB0;

/* Stores a start position and angle for the next level entry (0x8003B620). */
void player_start_override_set(s16 a, s16 b, s16 c, s16 d) {
    D_800F6DEC = a;
    D_800F6DEE = b;
    D_800F6DF0 = c;
    D_800F6DF2 = d;
    D_800A2EB0 = 1;
}

/* Takes the stored start position and angle, if any (0x8003B660). */
s32 player_start_override_take(s16 *a, s16 *b, s16 *c, s16 *d) {
    if (D_800A2EB0 != 0) {
        *a = D_800F6DEC;
        *b = D_800F6DEE;
        *c = D_800F6DF0;
        *d = D_800F6DF2;
        D_800A2EB0 = 0;
        return 1;
    }
    return 0;
}

extern u8 D_800A2EB0;

/* Drops the stored start position (0x8003B6BC). */
void player_start_override_clear(void) {
    D_800A2EB0 = 0;
}

s32 obj_anim_set(void *obj, s32 anim, f32 frame);

/* JFG: starts the character's animation 0x30, 0x2B or 7 (characters 0/4, 1/5, 2/6) at frame 0. */
void func_8003B6C8(u8 *obj, u8 *racer) {
    switch (racer[1]) {
        case 0:
        case 4:
            obj_anim_set(obj, 0x30, 0.0f);
            break;
        case 1:
        case 5:
            obj_anim_set(obj, 0x2B, 0.0f);
            break;
        case 2:
        case 6:
            obj_anim_set(obj, 7, 0.0f);
            break;
    }
}

/* JFG: while the character's animation (0x30 or 0x2B, as in func_8003B6C8) plays: 2 before frame 0.15, 1 before
   0.53, else 0; 0 for any other animation or character. */
s32 func_8003B740(u8 *obj, u8 *racer) {
    switch (racer[1]) {
        case 0:
        case 4:
            if (*(s8 *) (obj + 0x3B) == 0x30) {
                if (*(f32 *) (obj + 0x28) < 0.15f) {
                    return 2;
                }
                if (*(f32 *) (obj + 0x28) < 0.53f) {
                    return 1;
                }
            }
            break;
        case 1:
        case 5:
            if (*(s8 *) (obj + 0x3B) == 0x2B) {
                if (*(f32 *) (obj + 0x28) < 0.15f) {
                    return 2;
                }
                if (*(f32 *) (obj + 0x28) < 0.53f) {
                    return 1;
                }
            }
            break;
        case 2:
        case 3:
        case 6:
            break;
    }
    return 0;
}

/* JFG: empty a player's hand (the held object at 0x5CC); a held object 0x59 is also stopped and reset (0x8003B820). */
void player_drop_held_object(u8 *obj) {
    u8 *racer = *(u8 **) (obj + 0x68);
    u8 *held = *(u8 **) (racer + 0x5CC);

    if (held != NULL) {
        if (*(s16 *) (held + 0x48) == 0x59) {
            s32 *state = *(s32 **) (held + 0x68);
            *(f32 *) (held + 0x1C) = 0.0f;
            *(f32 *) (held + 0x20) = 0.0f;
            *(f32 *) (held + 0x24) = 0.0f;
            *state = 0;
        }
        *(u8 **) (racer + 0x5CC) = NULL;
    }
}
