/*
 * Runlink module 17: a player character's behaviour (the control function
 * called every frame, the firing check, and the movement states it runs).
 * A sibling of modules 15 and 16.
 * Family: weapons, i.e. character control (docs/runlink.md, "Module families").
 */
#include "module.h"

/* What racer->pose points at */
typedef struct RacerPose {
    /* 0x00 */ u8 pad0[5];
    /* 0x05 */ u8 unk5;
    /* 0x06 */ u8 unk6;
    /* 0x07 */ u8 unk7;
} RacerPose;

/* The flag word at 0x540 (as in 2BAA0.c) */
typedef struct RacerFlags {
    u32 unk31 : 1;
    u32 unk30 : 1;
    u32 weaponDir : 2;
    u32 unk27 : 1;
    u32 useOverride : 1;
    u32 unk25 : 1;
    u32 unk24 : 1;
    u32 unk8 : 16;
    u32 unk7 : 1;
    u32 unk6 : 1;
    u32 unk0 : 6;
} RacerFlags;

/* The flag word, also read and written as halves and bytes */
#ifdef PORT_HOST
/* Port: the aim lock is the low four bits of byte 0x541 on the host too (2BAA0.c's host RacerFlags); the halfword
   whose low bits the ROM tests starts there. */
typedef union RacerFlagWord {
    RacerFlags bits;
    struct {
        u8 pad0;
        u16 half[1]; /* bytes 0x541-0x542: & 0xF is the aim lock, as in the ROM's bytes 0x540-0x541 */
        u8 pad3;
    } __attribute__((packed));
    u8 byte[4];
} RacerFlagWord;
#else
typedef union RacerFlagWord {
    RacerFlags bits;
    u16 half[2];
    u8 byte[4];
} RacerFlagWord;
#endif

/* A player's state block (the object's unk68); see 2BAA0.c */
typedef struct Racer {
    /* 0x000 */ s8 player;
    /* 0x001 */ s8 character;
    /* 0x002 */ u8 unk2;
    /* 0x003 */ u8 unk3;
    /* 0x004 */ f32 unk4;
    /* 0x008 */ f32 unk8;
    /* 0x00C */ u8 padC[0x10 - 0xC];
    /* 0x010 */ f32 unk10;
    /* 0x014 */ f32 unk14;
    /* 0x018 */ u8 pad18[0x3C - 0x18];
    /* 0x03C */ f32 unk3C;
    /* 0x040 */ f32 unk40;
    /* 0x044 */ f32 unk44;
    /* 0x048 */ f32 unk48;
    /* 0x04C */ u8 pad4C[0x50 - 0x4C];
    /* 0x050 */ f32 unk50;
    /* 0x054 */ f32 unk54;
    /* 0x058 */ f32 unk58;
    /* 0x05C */ f32 unk5C;
    /* 0x060 */ f32 unk60;
    /* 0x064 */ u8 pad64[0x6C - 0x64];
    /* 0x06C */ f32 unk6C;
    /* 0x070 */ f32 unk70;
    /* 0x074 */ f32 unk74;
    /* 0x078 */ s32 unk78;
    /* 0x07C */ u8 pad7C[0xB8 - 0x7C];
    /* 0x0B8 */ u16 unkB8; /* the sound playing in unkBC */
    /* 0x0BA */ u8 padBA[0xBC - 0xBA];
    /* 0x0BC */ s32 unkBC; /* sound handle */
    /* 0x0C0 */ u8 padC0[0xC8 - 0xC0];
    /* 0x0C8 */ s32 unkC8; /* sound handle */
    /* 0x0CC */ s32 unkCC; /* sound handle */
    /* 0x0D0 */ u8 padD0[0xD4 - 0xD0];
    /* 0x0D4 */ s32 unkD4;
    /* 0x0D8 */ u8 padD8[0x104 - 0xD8];
    /* 0x104 */ s16 unk104;
    /* 0x106 */ u8 pad106[0x10A - 0x106];
    /* 0x10A */ s16 unk10A;
    /* 0x10C */ u8 pad10C;
    /* 0x10D */ u8 unk10D;
    /* 0x10E */ u8 pad10E[0x11C - 0x10E];
    /* 0x11C */ s16 unk11C;
    /* 0x11E */ s16 unk11E;
    /* 0x120 */ s16 unk120;
    /* 0x122 */ u8 pad122[0x128 - 0x122];
    /* 0x128 */ s16 unk128;
    /* 0x12A */ s16 unk12A;
    /* 0x12C */ s16 unk12C;
    /* 0x12E */ u8 pad12E[0x13C - 0x12E];
    /* 0x13C */ s16 unk13C;
    /* 0x13E */ u8 unk13E;
    /* 0x13F */ u8 pad13F[0x148 - 0x13F];
    /* 0x148 */ s8 flash;
    /* 0x149 */ s8 unk149;
    /* 0x14A */ s8 unk14A;
    /* 0x14B */ s8 unk14B;
    /* 0x14C */ u8 pad14C[0x185 - 0x14C];
    /* 0x185 */ s8 unk185;
    /* 0x186 */ s8 unk186;
    /* 0x187 */ u8 pad187[0x188 - 0x187];
    /* 0x188 */ u8 unk188;
    /* 0x189 */ u8 pad189;
    /* 0x18A */ u8 unk18A;
    /* 0x18B */ s8 unk18B;
    /* 0x18C */ u8 pad18C[0x190 - 0x18C];
    /* 0x190 */ u8 unk190;
    /* 0x191 */ u8 pad191[0x198 - 0x191];
    /* 0x198 */ u8 unk198;
    /* 0x199 */ s8 unk199;
    /* 0x19A */ u8 pad19A[0x19C - 0x19A];
    /* 0x19C */ u8 unk19C;
    /* 0x19D */ u8 pad19D;
    /* 0x19E */ u8 unk19E;
    /* 0x19F */ u8 unk19F;
    /* 0x1A0 */ u8 pad1A0[0x1C6 - 0x1A0];
    /* 0x1C6 */ s16 unk1C6;
    /* 0x1C8 */ s16 unk1C8;
    /* 0x1CA */ s16 unk1CA;
    /* 0x1CC */ s16 unk1CC;
    /* 0x1CE */ s16 unk1CE;
    /* 0x1D0 */ s16 unk1D0;
    /* 0x1D2 */ u8 pad1D2[0x1D8 - 0x1D2];
    /* 0x1D8 */ s16 unk1D8;
    /* 0x1DA */ s16 unk1DA;
    /* 0x1DC */ s16 unk1DC;
    /* 0x1DE */ s16 unk1DE;
    /* 0x1E0 */ s16 unk1E0;
    /* 0x1E2 */ s16 unk1E2;
    /* 0x1E4 */ f32 unk1E4;
    /* 0x1E8 */ f32 unk1E8;
    /* 0x1EC */ s32 unk1EC;
    /* 0x1F0 */ u8 pad1F0[0x1F4 - 0x1F0];
    /* 0x1F4 */ s8 unk1F4;
    /* 0x1F5 */ s8 unk1F5;
    /* 0x1F6 */ s8 unk1F6;
    /* 0x1F7 */ s8 unk1F7;
    /* 0x1F8 */ u8 pad1F8[0x1F9 - 0x1F8];
    /* 0x1F9 */ u8 unk1F9;
    /* 0x1FA */ u8 unk1FA;
    /* 0x1FB */ u8 pad1FB[0x240 - 0x1FB];
    /* 0x240 */ s16 cmds[0x80]; /* the command list func_m017_00000 builds */
    /* 0x340 */ s8 roll;
    /* 0x341 */ u8 rollShift;
    /* 0x342 */ s8 shake;
    /* 0x343 */ u8 shakeShift;
    /* 0x344 */ u8 pad344[0x34A - 0x344];
    /* 0x34A */ s16 unk34A;
    /* 0x34C */ u8 pad34C[0x354 - 0x34C];
    /* 0x354 */ f32 unk354;
    /* 0x358 */ f32 unk358;
    /* 0x35C */ f32 unk35C;
    /* 0x360 */ RacerPose * N64P pose;
    /* 0x364 */ u8 pad364[0x510 - 0x364];
    /* 0x510 */ Object * N64P unk510;
    /* 0x514 */ u8 pad514[0x520 - 0x514];
    /* 0x520 */ u32 unk520;
    /* 0x524 */ u8 pad524[0x532 - 0x524];
    /* 0x532 */ u8 unk532;
    /* 0x533 */ u8 pad533;
    /* 0x534 */ u8 unk534;
    /* 0x535 */ u8 pad535;
    /* 0x536 */ s16 unk536;
    /* 0x538 */ u8 unk538;
    /* 0x539 */ u8 pad539[0x53D - 0x539];
    /* 0x53D */ s8 unk53D;
    /* 0x53E */ u8 pad53E[0x540 - 0x53E];
    /* 0x540 */ RacerFlagWord flags;
    /* 0x544 */ Vec3f overridePos;
    /* 0x550 */ u8 pad550[0x568 - 0x550];
    /* 0x568 */ u8 state;
    /* 0x569 */ u8 unk569;
    /* 0x56A */ u8 unk56A;
    /* 0x56B */ s8 unk56B;
    /* 0x56C */ u8 unk56C;
    /* 0x56D */ u8 pad56D[0x56F - 0x56D];
    /* 0x56F */ s8 unk56F;
    /* 0x570 */ u8 pad570[0x576 - 0x570];
    /* 0x576 */ s8 unk576;
    /* 0x577 */ s8 unk577;
    /* 0x578 */ u8 pad578[0x57A - 0x578];
    /* 0x57A */ s8 unk57A;
    /* 0x57B */ u8 unk57B;
    /* 0x57C */ f32 unk57C;
    /* 0x580 */ u8 pad580[0x585 - 0x580];
    /* 0x585 */ s8 unk585;
    /* 0x586 */ u8 pad586[0x58C - 0x586];
    /* 0x58C */ s16 unk58C;
    /* 0x58E */ s8 unk58E;
    /* 0x58F */ s8 unk58F;
    /* 0x590 */ s8 unk590;
    /* 0x591 */ s8 unk591;
    /* 0x592 */ s16 unk592;
    /* 0x594 */ f32 unk594;
    /* 0x598 */ u8 pad598[0x5BC - 0x598];
    /* 0x5BC */ void * N64P unk5BC;
    /* 0x5C0 */ s32 unk5C0;
    /* 0x5C4 */ u8 pad5C4[0x5C8 - 0x5C4];
    /* 0x5C8 */ s16 unk5C8;
    /* 0x5CA */ u8 pad5CA[0x5D8 - 0x5CA];
    /* 0x5D8 */ s32 unk5D8; /* sound handle */
    /* 0x5DC */ s32 unk5DC; /* sound handle */
    /* 0x5E0 */ u8 pad5E0[0x5EC - 0x5E0];
    /* 0x5EC */ u8 unk5EC;
    /* 0x5ED */ u8 unk5ED; /* that sound's volume */
    /* 0x5EE */ u8 unk5EE;
    /* 0x5EF */ u8 pad5EF[0x5F0 - 0x5EF];
} Racer;

/* A texture (only the fields used here) */
typedef struct M017Texture {
    /* 0x00 */ u8 pad0[0x12];
    /* 0x12 */ u16 unk12;
    /* 0x14 */ u16 unk14;
    /* 0x16 */ s16 unk16;
} M017Texture;

/* A model's animated texture entry */
typedef struct M017TexAnim {
    /* 0x00 */ s16 frame;
    /* 0x02 */ s16 frame2;
    /* 0x04 */ u32 flags; /* low byte: the texture index */
} M017TexAnim;

typedef struct M017ModelTexture {
    M017Texture * N64P texture;
    u32 unk4;
} M017ModelTexture;

typedef struct M017Model {
    /* 0x00 */ u8 pad0[0x18];
    /* 0x18 */ M017ModelTexture * N64P textures;
    /* 0x1C */ u8 pad1C[0x2C - 0x1C];
    /* 0x2C */ u8 numTexAnims;
    /* 0x2D */ u8 pad2D[0x2F - 0x2D];
    /* 0x2F */ u8 unk2F;
} M017Model;

typedef struct M017ModelInst {
    /* 0x000 */ M017Model * N64P model;
    /* 0x004 */ u8 pad4[0xA - 0x4];
    /* 0x00A */ s8 unkA;
    /* 0x00B */ s8 unkB;
    /* 0x00C */ u8 padC[0x10 - 0xC];
    /* 0x010 */ void * N64P unk10[2];
    /* 0x018 */ u8 pad18[0x70 - 0x18];
    /* 0x070 */ Vec3f * N64P vertices;
    /* 0x074 */ M017TexAnim * N64P texAnims;
    /* 0x078 */ s16 * N64P texFrames[2];
} M017ModelInst;

#define MODEL_INST(obj, i) ((M017ModelInst *) (obj)->modelInstances[i])

/* An entry of the interaction's hit list */
typedef struct M017Hit {
    /* 0x00 */ u8 pad0[0xA];
    /* 0x0A */ u16 flags;
    /* 0x0C */ u8 padC[0x34 - 0xC];
} M017Hit;

/* What obj->interactObj points at, as this module uses it */
typedef struct M017Interact {
    /* 0x00 */ u8 pad0[6];
    /* 0x06 */ s16 hitPoints;
    /* 0x08 */ u8 pad8[0x32 - 0x8];
    /* 0x32 */ s16 numHits;
    /* 0x34 */ u8 pad34[0x40 - 0x34];
    /* 0x40 */ M017Hit * N64P hits;
} M017Interact;

#define INTERACT(obj) ((M017Interact *) (obj)->interactObj)

/* The two angles func_8004944C reads */
typedef struct M017Angles {
    s16 y_rotation;
    s16 x_rotation;
} M017Angles;

/* A player's character record (char_record_lookup) */
typedef struct M017Char {
    /* 0x00 */ u8 pad0[0xA];
    /* 0x0A */ u16 unkA;
    /* 0x0C */ u8 padC[0x6F - 0xC];
    /* 0x6F */ u8 unk6F;
    /* 0x70 */ u8 weapon;
} M017Char;

/* A weapon's entry in gWeaponInfo */
typedef struct M017WeaponInfo {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 unkC;  /* func_80039FCC's range */
    /* 0x10 */ u8 pad10[4];
    /* 0x14 */ f32 unk14; /* func_80039FCC's yaw range */
    /* 0x18 */ f32 unk18;
    /* 0x1C */ f32 unk1C;
    /* 0x20 */ f32 unk20;
    /* 0x24 */ u8 pad24[0x30 - 0x24];
} M017WeaponInfo;

/* What obj+0x58 points at, as used here */
typedef struct M017Obj58 {
    /* 0x00 */ u8 pad0[0x75];
    /* 0x75 */ u8 unk75;
    /* 0x76 */ u8 pad76[0x80 - 0x76];
    /* 0x80 */ f32 unk80;
    /* 0x84 */ u8 * N64P unk84;
} M017Obj58;
#define OBJ58(obj) (*(M017Obj58 **) ((u8 *) (obj) + 0x58))

/* The controller's button masks for the actions */
typedef struct M017Buttons {
    /* 0x00 */ u32 unk0;
    /* 0x04 */ u32 unk4;
    /* 0x08 */ u32 unk8;
    /* 0x0C */ u32 unkC;
    /* 0x10 */ u32 unk10;
    /* 0x14 */ u32 unk14;
    /* 0x18 */ u32 unk18;
    /* 0x1C */ u32 unk1C;
    /* 0x20 */ u32 unk20;
} M017Buttons;

/* The level header (DKR's level_header) as used here */
typedef struct M017LevelHeader {
    /* 0x00 */ u8 pad0[0xE2];
    /* 0xE2 */ u8 unkE2;
} M017LevelHeader;

/* A level object entry built on the stack */
typedef struct M017SpawnEntry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ s16 angle;
    /* 0x0C */ f32 unkC;
    /* 0x10 */ f32 unk10;
} M017SpawnEntry;

extern Object *func_80005F14(void *entry, s32 arg1); /* spawn_object */
extern u8 D_800A4FD0;
extern s32 weapon_usable_by_character(Racer *racer);

/* The animation table: per animation, its variants and a pose index */
typedef struct M017Anim {
    u8 normal;
    u8 alt1;
    u8 alt2;
    u8 pose;
    u8 alt1Pose;
} M017Anim;

/*
 * Four bytes the game reads one by one (2BAA0.c's PosePointInfo flags/rotate and PoseTarget unk4), written here
 * as the ROM's big-endian word. A little-endian host (PORT_HOST) would store that word's bytes reversed, so there
 * the field is a u8[4] and the same bytes are spelled out in order; IDO builds keep the word (ROM unchanged).
 */
#ifdef PORT_HOST
#define PART_BYTES4(w) { (u8) ((u32) (w) >> 24), (u8) ((u32) (w) >> 16), (u8) ((u32) (w) >> 8), (u8) (w) }
#else
#define PART_BYTES4(w) (w)
#endif

/* A body part entry */
typedef struct M017Part {
    /* 0x00 */ f32 unk0;
    /* 0x04 */ f32 unk4;
    /* 0x08 */ f32 unk8;
    /* 0x0C */ f32 unkC;
#ifdef PORT_HOST
    /* 0x10 */ u8 flags[4];
#else
    /* 0x10 */ u32 flags;
#endif
} M017Part;

/* A list of body parts with its settings */
typedef struct M017PartSet {
    /* 0x00 */ M017Part * N64P * N64P parts;
#ifdef PORT_HOST
    /* 0x04 */ u8 unk4[4];
#else
    /* 0x04 */ u32 unk4;
#endif
    /* 0x08 */ s32 count;
    /* 0x0C */ f32 unkC;
    /* 0x10 */ f32 unk10;
} M017PartSet;

/* A damage/score event with its debug name */
typedef struct M017Event {
    /* 0x00 */ s16 unk0;
    /* 0x02 */ s16 unk2;
    /* 0x04 */ s16 unk4;
    /* 0x06 */ char name[26];
} M017Event;

typedef struct M017Rate {
    /* 0x00 */ f32 unk0;
    /* 0x04 */ f32 unk4;
    /* 0x08 */ s32 unk8;
    /* 0x0C */ s32 unkC;
} M017Rate;

/* Body part entries (0x14 each) */
static M017Part D_m017_06240[4] = {
    { 0.0f, 18.0f, -9.0f, 18.0f, PART_BYTES4(0x2010000) },
    { 0.0f, 18.0f, 9.0f, 18.0f, PART_BYTES4(0x2010000) },
    { -8.0f, 22.0f, -2.0f, 22.0f, PART_BYTES4(0x2010000) },
    { 8.0f, 22.0f, -2.0f, 22.0f, PART_BYTES4(0x2010000) },
};

static M017Part *D_m017_06290[4] = {
    &D_m017_06240[0], &D_m017_06240[1], &D_m017_06240[2], &D_m017_06240[3],
};

static M017PartSet D_m017_062A0[2] = {
    { &D_m017_06290[0], PART_BYTES4(0x30000), 5, 36.0f, 54.0f },
    { &D_m017_06290[2], PART_BYTES4(0x30000), 5, 44.0f, 60.0f },
};

/* The animation table: per animation, its variants and a pose index */
static M017Anim D_m017_062C8[29] = {
    { 0, 0, 0, 0, 0 },
    { 1, 1, 1, 0, 0 },
    { 2, 2, 2, 0, 0 },
    { 3, 3, 3, 0, 0 },
    { 4, 4, 4, 0, 0 },
    { 5, 5, 5, 0, 0 },
    { 6, 6, 6, 0, 0 },
    { 7, 7, 7, 0, 0 },
    { 8, 8, 8, 0, 0 },
    { 9, 18, 9, 0, 0 },
    { 10, 18, 10, 0, 0 },
    { 11, 18, 11, 0, 0 },
    { 12, 18, 12, 0, 0 },
    { 13, 18, 13, 0, 0 },
    { 14, 14, 14, 0, 0 },
    { 15, 15, 15, 0, 0 },
    { 16, 16, 16, 0, 0 },
    { 17, 17, 17, 0, 0 },
    { 9, 18, 9, 0, 0 },
    { 19, 19, 19, 0, 0 },
    { 20, 20, 20, 0, 0 },
    { 21, 21, 21, 0, 0 },
    { 22, 22, 22, 0, 0 },
    { 23, 23, 23, 0, 0 },
    { 24, 24, 24, 0, 0 },
    { 25, 25, 25, 0, 0 },
    { 26, 26, 26, 0, 0 },
    { 27, 27, 27, 0, 0 },
    { 28, 28, 28, 0, 0 },
};

/* animation speeds */
static f32 D_m017_0635C[24] = {
    0.014f, 0.011f, 0.007f, 0.014f, 0.012f, 0.02f,
    0.0167f, 0.01f, 0.025f, 0.005f, 0.0075f, 0.005f,
    0.005f, 0.02f, 0.02f, 0.005f, 0.01f, 0.0334f,
    0.005f, 0.01f, 0.01f, 0.02f, 0.01f, 0.0067f,
};

/* animation speeds (character 6) */
static f32 D_m017_063BC[29] = {
    0.015f, 0.0175f, 0.02f, 0.015f, 0.012f, 0.02f,
    0.021f, 0.012f, 0.025f, 0.015f, 0.015f, 0.015f,
    0.015f, 0.015f, 0.02f, 0.005f, 0.02f, 0.025f,
    0.015f, 0.022f, 0.012f, 0.017f, 0.01f, 0.0067f,
    0.02f, 0.05f, 0.05f, 0.02f, 0.0067f,
};

static s16 D_m017_06430[16] = {
    6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
};

/* The particle emitters for each level kind */
static u32 D_m017_06450[3] = { 0x2, 0x4, 0x2 };
static s32 D_m017_0645C[3] = { 0x8, 0x10, 0x40 };

/* Damage/score events with their debug names */
static M017Event D_m017_06468[13] = {
    { 500, -250, -250, "Player hit (soft)" },
    { 1000, -500, -500, "Player hit (normal)" },
    { 2000, -1000, -1000, "Player hit (hard)" },
    { 400, 0, -32718, "Player Fired" },
    { 800, 0, -32668, "Player Threw Grenade" },
    { 0, 250, -32718, "Enemy hit (soft)" },
    { 0, 500, -32668, "Enemy hit (normal)" },
    { 0, 1000, -32568, "Enemy hit (hard)" },
    { 0, 1500, -32368, "Killed Enemy" },
    { -4000, 0, 2000, "Player Saved a Bear" },
    { 2000, -1000, -1000, "Player hit a Bear" },
    { 4000, -2000, -2000, "Player Killed a Bear" },
    { 1000, 0, -500, "Enemy killed a Bear" },
};

static M017Rate D_m017_06608[19] = {
    { 0.004f, 0.8f, 0, 0 },
    { 0.007f, 0.85f, 0, 0 },
    { 0.01f, 0.85f, 0, 0 },
    { 0.004f, 0.5f, 0, 0 },
    { 0.01f, 0.5f, 0, 0 },
    { 0.01f, 0.5f, 0, 0 },
    { 0.01f, 0.5f, 0, 0 },
    { 0.01f, 0.5f, 0, 0 },
    { 0.01f, 0.5f, 0, 0 },
    { 0.01f, 0.5f, 0, 0 },
    { 0.004f, 0.5f, 0, 0 },
    { 0.004f, 0.8f, 0, 0 },
    { 0.004f, 0.8f, 0, 0 },
    { 0.004f, 0.84f, 0, 0 },
    { 0.004f, 0.8f, 0, 0 },
    { 0.004f, 0.8f, 0, 0 },
    { 0.004f, 0.8f, 0, 0 },
    { 0.004f, 0.8f, 0, 0 },
    { 0.004f, 0.8f, 0, 0 },
};

/* Per-speed turn and speed rates while swimming (character 6 has its own) */
static f32 D_m017_06738[8] = { 0.005f, 0.025f, 0.03f, 0.035f, 0.04f, 0.045f, 0.05f, 0.05f };
static f32 D_m017_06758[8] = { 0.01f, 0.015f, 0.02f, 0.025f, 0.035f, 0.045f, 0.045f, 0.045f };
static f32 D_m017_06778[8] = { 0.01f, 0.03f, 0.0375f, 0.0475f, 0.06f, 0.0725f, 0.0725f, 0.0725f };
static f32 D_m017_06798[8] = { 0.015f, 0.02f, 0.0275f, 0.0375f, 0.05f, 0.0625f, 0.0625f, 0.0625f };
extern void func_80048518(s32 arg0);
extern void player_restart_on_press(Object *obj, Racer *racer);

extern M017WeaponInfo gWeaponInfo[];
extern M017Buttons * N64P D_800A18B0;
extern u32 D_800A197C[4]; /* the button for each weapon slot */
extern u8 D_800A4FC4;
extern u8 D_800A5070;
extern u8 D_800A5078;
extern s32 gPlayerButtonsHeld;
extern s32 gPlayerButtonsPressed;
extern s32 gPlayerStickX;
extern s32 gPlayerStickY;
extern s32 gPlayerInputLocked;
extern s16 *D_800F6DC0;

extern void func_80000510(u8 arg0);
extern void sound_stop(s32 handle);
extern void func_800013FC(u16 sound, s32 handle, u8 volume);
extern void func_800035E8(s32 handle, f32 x, f32 y, f32 z);
extern void func_80003614(s32 handle);
extern void obj_tex_animate(Object *obj, M017Model *model, M017ModelInst *inst, s32 updateRate);
extern s32 func_8000BC28(Object *obj, M017ModelInst *inst, M017Model *model, s32 weapon, s32 *arg4, f32 *x, f32 *y,
                         f32 *z);
extern s32 track_height_at(f32 x, f32 z, f32 *height, s32 mask);
extern void func_800221F0(Object *obj, M017ModelInst *inst, void *shading, void *arg3);
extern void chain_object_unlink_from_players(Object *obj);
extern void player_voice_play(Object *obj, u8 arg1);
extern void player_items_unlink(Racer *racer);
extern void player_charge_meter_update(Racer *racer, M017Char *character, s32 updateRate);
extern s32 func_80033F4C(s32 arg0);
extern s16 angle_lerp(s16 from, s16 to, f32 amount);
extern void func_80034018(Racer *racer);
extern void func_80034164(Object *obj, Racer *racer);
extern void player_loop_sounds_update(Object *obj, Racer *racer, s32 a, s32 b, s32 updateRate);
extern void player_platform_ride(Object *obj, Racer *racer, f32 updateRate);
extern void player_squash_precheck(Object *obj, Racer *racer, s32 updateRate);
extern void player_squash_update(Object *obj, Racer *racer, s32 updateRate);
extern void player_input_lock_set(s32 arg0);
extern void player_input_latch(s32 player);
extern void func_8003733C(s32 player, s32 a, s32 b, s32 c, s32 d);
extern s32 func_80037550(Object *obj, Racer *racer, f32 updateRate);
extern void weapon_advance_owned(Object *obj, Racer *racer, s32 weapon);
extern s32 weapon_select(Object *obj, Racer *racer, s32 weapon);
extern void weapon_select_prev(Object *obj, Racer *racer, s32 weapon);
extern void func_80039FCC(Object *obj, Racer *racer, f32 a, f32 b, f32 c, f32 d, f32 e, s32 updateRate);
extern void player_drop_held_object(Object *obj);
extern void func_8003D21C(M017ModelInst *inst, M017Model *model, Object *obj, f32 a, f32 b);
extern M017LevelHeader *func_8004470C(void);
extern u8 *get_settings(void);
extern M017Char *char_record_lookup(s32 player, s32 character);
extern void character_item_give(s32 player, s32 character, s32 arg2);
extern s32 character_has_item(s32 player, s32 character, s32 arg2);
extern void func_80049394(Vec3s *rotation, Vec3f *vec);
extern f32 func_80049BEC(f32 rate, s32 updateRate);
extern s32 func_80049C84(f32 x, f32 z);
extern void func_8005F5AC(Object *obj, s32 updateRate);
extern void ripple_step_frame(Object *obj, s32 updateRate);
extern s32 multiplayer_score_kill(Object *obj, Object *obj2);
extern f32 func_80097140(f32 x); /* sqrtf */
extern s32 func_8004966C(s16 angle);
extern void *func_m001_00188(f32 size, f32 x, f32 y, f32 z, f32 level, f32 vx, f32 vy, f32 vz);
extern void anim_sound_events_play(Object *obj, f32 frame, f32 speed);
extern void glitch_effect_skip_redraw(void);
extern void menu_draw_layout_box(s32 arg0, s32 player, s32 colour);
extern f32 D_800F6DC4; /* gravity */
extern s32 func_80009A04(Object *obj, f32 dx, f32 dy, f32 dz);
extern s32 func_80034BB0(Object *obj, Racer *racer, f32 updateRate);
extern void func_m022_02F38(Object *obj, Racer *racer, s32 updateRate);
extern void func_m129_00CF8(Object *obj, Racer *racer, s32 updateRate);
extern s32 player_stick_aim_update(Object *obj, Racer *racer, s16 arg2, s16 arg3, s32 arg4, s32 arg5, s16 *yaw,
                                   s16 *pitch, f32 updateRate);
/* 40240.c takes (s32, f32 zoom): the ROM passes the zoom field's bits in a1 as an int (lw, no FPR), so this
 * declaration keeps s32 (not portable: a float is passed as an int) */
extern void cam_fov_zoom_set(s32 player, s32 arg1);
extern s32 camera_follow_get(void);
extern void *view_override_get(void);
extern u8 options_player_toggle_get(s32 player);
extern void player_turn_limit_update(Object *obj, Racer *racer, f32 *speed, s16 angle, s16 arg4, s16 arg5, f32 arg6,
                                     f32 arg7);
extern void player_quick_turn(Object *obj, Racer *racer, f32 *speed, s16 *angle, s32 arg4, s32 arg5, void *arg6,
                              f32 arg7, f32 updateRate);
extern void func_m107_00D08(void *arg0, f32 a, f32 b, s32 c);

/* The static functions in C */
static void m017_hit_react(Object *obj, Racer *racer, s32 updateRate);
static void m017_state_on_foot(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);
static void m017_state_aiming(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);
static void m017_state_strafe_aiming(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);
static void m017_move(Object *obj, Racer *racer, f32 updateRate);
static void m017_head_turn(Object *obj, Racer *racer, s32 updateRate);
static void m017_wade_splashes(Object *obj, Racer *racer, f32 frame, f32 speed);

/* The static functions, still assembly */
static void m017_water_enter(Object *obj, Racer *racer, s32 updateRate);
static void m017_state_dead(Object *obj, Racer *racer, f32 speed, f32 angle, f32 updateRate);
extern void func_80057A54(M017Texture *tex, u32 *flags, s32 *frame, s32 updateRate); /* tex_animate_texture */
extern u8 D_800A4E78;
static void m017_tex_anims_update(M017Model *model, M017ModelInst *inst, Racer *racer, s32 updateRate);
static void m017_state_2(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);
static void m017_state_1(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);
#ifdef NON_MATCHING
static void func_m017_03258(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);
#define rl_m017_03258 func_m017_03258
#else
extern void rl_m017_03258(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);
#endif
static void m017_side_move(Object *obj, Racer *racer, f32 updateRate);
static s32 m017_move_anim_pick(Racer *racer, f32 *frame);
static void m017_body_turn_commands(Racer *racer, s16 roll, s16 pitch, s16 yaw);
static void m017_head_turn_commands(s16 pitch, s16 yaw);
static void m017_anim_start(Object *obj, Racer *racer, s32 anim, f32 frame);
static void m017_anim_state_machine(Object *obj, Racer *racer, f32 speed, f32 updateRate);
static void m017_state_swimming(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate);


/* The module's .bss */
static s32 D_m017_069B0;
static s32 D_m017_069B4;
static s32 D_m017_069B8;
static s32 D_m017_069BC;
static s32 D_m017_069C0;
static s16 *D_m017_069C4;

/* The control function: called every frame */
void func_m017_00000(Object *obj, s32 updateRate) {
    s32 deep;
    s32 result;
    f32 speed;
    M017WeaponInfo *info;
    ObjectInteraction *interact;
    Vec3f dir;
    s16 angle;
    Vec3s rot;
    u32 hit;
    f32 x;
    M017Model *model;
    M017ModelInst *inst;
    M017Char *character;
    u8 *flags;
    s32 cur;
    s32 oldWeapon;
    s32 i;
    u8 *weapons;
    Racer *racer;

    D_m017_069B8 = 0;
    D_m017_069BC = 0;
    racer = obj->unk68;
    obj->particleEmittersEnabled = 0;
    D_m017_069C4 = racer->cmds;
    character = char_record_lookup(racer->player, racer->character);
    if (racer->state != 3) {
        racer->unk56A = 0;
    }
    racer->unk14A = 0;
    racer->unk19E = 0;
    racer->unk11E = 0;
    racer->unk120 = 0;
    D_m017_069B0 = 0;
    D_m017_069B4 = 0;
    player_platform_ride(obj, racer, updateRate);
    player_squash_precheck(obj, racer, updateRate);
    D_m017_069C0 = racer->unk577;
    if (racer->unk56B != 0) {
        player_input_lock_set(1);
        racer->unk56B -= updateRate;
        if (racer->unk56B < 0) {
            racer->unk56B = 0;
        }
    }
    if (racer->unk577 != 0) {
        player_input_lock_set(1);
        racer->unk577 -= updateRate;
        if (racer->unk577 < 0) {
            racer->unk577 = 0;
        }
    }
    if (racer->unk1F9 != 0 || racer->unk1FA != 0 || racer->unk186 != 0 || racer->unk198 != 0 || racer->unk5EE != 0 ||
        racer->state == 10 || racer->unk5C0 != 0) {
        player_input_lock_set(1);
    }
    if (racer->unk19F != 0 || racer->unk10D != 0) {
        player_input_lock_set(1);
        if (obj->animationID != 0x16) {
            m017_anim_start(obj, racer, 0x16, 0);
        }
    }
    if (racer->unk1FA >= 2) {
        racer->unk1FA = 0;
        D_m017_069BC = 1;
    }
    if (racer->unk198 >= 2) {
        racer->unk198 = 0;
    }
    if (racer->unk10D == 4) {
        racer->unk10D = 0;
        racer->unk594 = 0.0f;
    }
    player_input_latch(racer->player);
    func_80034018(racer);
    if (obj->velocity.x < -20.0f) {
        obj->velocity.x = -20.0f;
    }
    if (obj->velocity.x > 20.0f) {
        obj->velocity.x = 20.0f;
    }
    if (obj->velocity.y < -20.0f) {
        obj->velocity.y = -20.0f;
    }
    if (obj->velocity.y > 15.0f) {
        obj->velocity.y = 15.0f;
    }
    if (obj->velocity.z < -20.0f) {
        obj->velocity.z = -20.0f;
    }
    if (obj->velocity.z > 20.0f) {
        obj->velocity.z = 20.0f;
    }
    if (racer->unk4 < -20.0f) {
        racer->unk4 = -20.0f;
    }
    if (racer->unk4 > 20.0f) {
        racer->unk4 = 20.0f;
    }
    if (racer->unk8 < -20.0f) {
        racer->unk8 = -20.0f;
    }
    if (racer->unk8 > 20.0f) {
        racer->unk8 = 20.0f;
    }
    func_80034164(obj, racer);
    rot.y_rotation = -racer->unk11C;
    rot.x_rotation = -obj->trans.rotation.x_rotation;
    rot.z_rotation = -obj->trans.rotation.z_rotation;
    dir.z = 0.0f;
    dir.x = 0.0f;
    dir.y = -1.0f;
    func_80049394(&rot, &dir);
    racer->unk54 = dir.x;
    racer->unk58 = dir.y;
    racer->unk50 = dir.z;
    speed = func_80097140(gPlayerStickX * gPlayerStickX + gPlayerStickY * gPlayerStickY);
    if (speed > 65.0f) {
        speed = 65.0f;
    }
    speed *= 0.0625f;
    if (speed != 0.0f) {
        angle = func_80049C84(gPlayerStickX, -gPlayerStickY) - *D_800F6DC0;
    } else {
        angle = racer->unk11C;
    }
    if ((racer->state == 0 || racer->state == 5 || racer->state == 11) && !(racer->pose->unk5 & racer->unk532) &&
        racer->unk10D == 0 && racer->unk19F == 0) {
        racer->unk185 += updateRate;
        if (racer->unk185 >= 16) {
            racer->unk57C = obj->trans.y_position;
            m017_anim_start(obj, racer, 0x10, 0);
            racer->unk56A = racer->state;
            racer->state = 3;
            racer->unk58E = 0;
        }
    } else if ((racer->state == 2 || racer->state == 1) && !(racer->pose->unk5 & racer->unk532)) {
        racer->unk185 += updateRate;
        if (racer->unk185 >= 16) {
            racer->unk57C = obj->trans.y_position;
            m017_anim_start(obj, racer, 0x10, 0);
            racer->unk56A = 0;
            racer->state = 3;
            racer->unk58E = 0;
        }
    } else {
        racer->unk185 = 0;
    }
    if (((racer->pose->unk5 & racer->unk532) && racer->state != 3) || racer->state == 4) {
        racer->unk57C = obj->trans.y_position;
    }
    info = &gWeaponInfo[character->weapon];
    if (racer->state != 5 && racer->state != 11 && racer->state != 10) {
        func_80039FCC(obj, racer, info->unkC, info->unk14, info->unk18, info->unk1C, info->unk20, updateRate);
    } else {
        racer->unk1F4 = 1;
    }
    if (racer->state != 10) {
        player_charge_meter_update(racer, character, updateRate);
    }
    deep = 0;
    hit = track_height_at(obj->trans.x_position, obj->trans.z_position, &racer->unk5C, 0x80002000);
    if ((hit & 0x80000000) && obj->trans.y_position < racer->unk5C) {
        racer->unk5EE = 1;
    }
    if ((hit & 0x2000) && obj->trans.y_position < racer->unk5C) {
        racer->unk2 = 1;
        racer->unk60 = racer->unk5C - obj->trans.y_position;
        if (racer->unk3 != 1 && racer->unk74 < 0.0f) {
            m017_water_enter(obj, racer, updateRate);
        }
        if ((racer->character == 6 && racer->unk60 > 12.5f) || (racer->character == 2 && racer->unk60 > 28.0f)) {
            deep = 1;
        }
    } else {
        racer->unk2 = 0;
        racer->unk60 = 0.0f;
    }
    if ((racer->state < 4 || racer->state == 11 || racer->state == 5) && deep != 0) {
        racer->state = 4;
        racer->unk12A = 0;
        racer->unk12C = 0;
        racer->unk128 = racer->unk11C;
        if (racer->character == 6) {
            m017_anim_start(obj, racer, 6, obj->unk28);
        } else {
            racer->unk53D = 0;
            racer->flags.bits.unk31 = 0;
            racer->unk538 = 0;
            if (racer->unk4 < -0.85f || racer->unk4 > 0.85f || obj->velocity.y > 0.85f) {
                m017_anim_start(obj, racer, 0x14, obj->unk28);
            } else {
                m017_anim_start(obj, racer, 0x15, obj->unk28);
            }
        }
    }
    interact = obj->interactObj;
    if (interact->hitPoints < 0x100 && racer->state != 10) {
        if (D_800A5070 != 0) {
            interact->hitPoints = 0x2200;
        } else {
            if (racer->character == 6 && racer->state == 4) {
                m017_anim_start(obj, racer, 0x1C, 0);
            } else {
                m017_anim_start(obj, racer, 0x17, 0);
            }
            obj->interactObj->hitPoints = 0;
            if (D_800A4FC4 == 0) {
                func_80000510(0x38);
            } else {
                chain_object_unlink_from_players(obj);
            }
            racer->state = 10;
            gPlayerButtonsHeld = 0;
            gPlayerButtonsPressed = 0;
            racer->unk53D = 0;
            player_drop_held_object(obj);
            player_items_unlink(racer);
        }
    }
    if (racer->state != 0) {
        racer->unk13E = 0;
        if (racer->state != 1) {
            racer->unk576 = 0;
        }
    }
    switch (racer->state) {
        case 0:
            m017_state_on_foot(obj, racer, speed, angle, updateRate);
            break;
        case 1:
            m017_state_1(obj, racer, speed, angle, updateRate);
            break;
        case 2:
            m017_state_2(obj, racer, speed, angle, updateRate);
            break;
        case 3:
            rl_m017_03258(obj, racer, speed, angle, updateRate);
            break;
        case 5:
            m017_state_aiming(obj, racer, speed, angle, updateRate);
            break;
        case 4:
            m017_state_swimming(obj, racer, speed, angle, updateRate);
            break;
        case 10:
            m017_state_dead(obj, racer, speed, angle, updateRate);
            break;
        case 11:
            m017_state_strafe_aiming(obj, racer, speed, angle, updateRate);
            break;
    }
    if (racer->unk1F6 != 0) {
        racer->unk1F6 -= updateRate;
        if (racer->unk1F6 < 0) {
            racer->unk1F6 = 0;
        }
    }
    if (D_800A5078 != 0) {
        character->unk6F = 15;
        character->unkA = 0x7FFF;
    }
    if ((character->unkA & 0x20) && character_has_item(racer->player, racer->character, 10) == 0) {
        character_item_give(racer->player, racer->character, 10);
    }
    racer->flags.bits.weaponDir = 0;
    if (character->unk6F >= 2) {
        oldWeapon = character->weapon;
        cur = racer->unk585;
        if (racer->unk585 != character->weapon && gPlayerInputLocked == 0) {
            weapon_select(obj, racer, cur);
        } else if (D_800A18B0->unk4 & gPlayerButtonsPressed) {
            weapon_advance_owned(obj, racer, cur);
        } else if (D_800A18B0->unk8 & gPlayerButtonsPressed) {
            weapon_select_prev(obj, racer, cur);
        } else {
            i = 0;
            weapons = get_settings();
            for (; i < 4; i++) {
                if ((D_800A197C[i] & gPlayerButtonsPressed) && weapon_select(obj, racer, (weapons + 0x534)[i]) != 0) {
                    break;
                }
            }
        }
        if (oldWeapon != character->weapon) {
            racer->unk538 = 0;
            racer->unk53D = 0;
            racer->unk585 = character->weapon;
        }
    }
    m017_anim_state_machine(obj, racer, speed, updateRate);
    m017_move(obj, racer, updateRate);
    player_squash_update(obj, racer, updateRate);
    if ((racer->unk520 & 0x8000) && racer->state != 10 && racer->unk5C8 == 0) {
        func_80001248(0x214, &racer->unkD4);
        player_voice_play(obj, 3);
        interact = obj->interactObj;
        interact->hitPoints -= 0x900;
        interact = obj->interactObj;
        if (interact->hitPoints >= 0x100) {
            racer->state = 3;
            obj->velocity.y = 6.0f;
            racer->unk594 = 0.7f;
            racer->unk14B = 60;
            racer->unk57A = 0;
            racer->unk57C = obj->trans.y_position;
            racer->unk58E = 0;
            D_m017_069B0 |= 1;
            D_m017_069B4 |= 1;
            obj_anim_set(obj, 5, 0);
        } else {
            interact->hitPoints = 0;
            if (D_800A4FC4 != 0) {
                multiplayer_score_kill(obj, obj);
            }
        }
    } else if (racer->unk14B > 0) {
        racer->unk14B -= updateRate;
        obj->particleEmittersEnabled |= 0x80;
    }
    if (racer->state != 5 && racer->state != 11 && racer->state != 3 && racer->state != 8) {
        m017_head_turn(obj, racer, updateRate);
    }
    if (racer->unk5BC != NULL) {
        switch (racer->state) {
            case 2:
                func_m107_00D08(racer->unk5BC, 1.5f, 0.5f, 40);
                break;
            case 4:
                func_m107_00D08(racer->unk5BC, 1.5f, 0.5f, 120);
                break;
            case 1:
                func_m107_00D08(racer->unk5BC, 1.0f, 0.75f, 120);
                break;
            default:
                func_m107_00D08(racer->unk5BC, 1.0f, 1.0f, 120);
                break;
        }
    }
    if (racer->character == 6) {
        if (racer->state == 0) {
            racer->unk34A = angle_lerp(racer->unk34A, racer->unk120, 1.0f - func_80049BEC(0.96f, updateRate));
        } else {
            racer->unk34A = angle_lerp(racer->unk34A, 0, 1.0f - func_80049BEC(0.96f, updateRate));
        }
        if (racer->unk34A < 0) {
            *D_m017_069C4 = 0x5E;
            D_m017_069C4++;
            *D_m017_069C4 = -racer->unk34A;
            D_m017_069C4++;
        } else if (racer->unk34A > 0) {
            *D_m017_069C4 = 0x52;
            D_m017_069C4++;
            *D_m017_069C4 = -racer->unk34A;
            D_m017_069C4++;
        }
    }
    m017_hit_react(obj, racer, updateRate);
    if (racer->character == 6) {
        *D_m017_069C4 = 0x3A;
        D_m017_069C4++;
        *D_m017_069C4 = -obj->trans.rotation.z_rotation;
        D_m017_069C4++;
    } else {
        *D_m017_069C4 = 0x5E;
        D_m017_069C4++;
        *D_m017_069C4 = -obj->trans.rotation.z_rotation;
        D_m017_069C4++;
    }
    if (racer->flags.bits.unk6) {
        *D_m017_069C4 = 0x4030;
        D_m017_069C4++;
        *D_m017_069C4 = 0x20;
        D_m017_069C4++;
        *D_m017_069C4 = 0x4032;
        D_m017_069C4++;
        *D_m017_069C4 = 0x20;
        D_m017_069C4++;
        *D_m017_069C4 = 0x4034;
        D_m017_069C4++;
        *D_m017_069C4 = 0x20;
        D_m017_069C4++;
    }
    *D_m017_069C4 = 0x1000;
    D_m017_069C4++;
    if (racer->unk576 != 0 ||
        (racer->unk188 != 0 && (racer->unk532 & racer->pose->unk5) &&
         (obj->velocity.x < -1.0f || obj->velocity.x > 1.0f || obj->velocity.z < -1.0f || obj->velocity.z > 1.0f))) {
        obj->particleEmittersEnabled |= D_m017_06450[func_8004470C()->unkE2];
        if (racer->unkC8 == 0) {
            func_80001248(0x1C, &racer->unkC8);
        }
    } else {
        obj->particleEmittersEnabled &= ~6;
        if (racer->unkC8 != 0) {
            sound_stop(racer->unkC8);
        }
    }
    if (racer->state == 10 || racer->unk10D != 0 || racer->unk19F != 0) {
        obj->state[0x9F - 0x88] = 3;
    } else {
        obj->state[0x9F - 0x88] = 0;
    }
    inst = MODEL_INST(obj, obj->modelIndex);
    if (inst != NULL && inst->unkA != 0) {
        model = inst->model;
        x = racer->unk48;
        func_8003D21C(inst, model, obj, x, 0.0f);
        racer->flags.bits.useOverride =func_8000BC28(obj, inst, model, character->weapon, &racer->unk78,
                                                 &racer->overridePos.x, &racer->overridePos.y, &racer->overridePos.z);
        func_800221F0(obj, inst, obj->shading, inst->unk10[inst->unkB]);
        if (racer->character == 2) {
            obj_tex_animate(obj, model, inst, inst->unkA);
        } else {
            m017_tex_anims_update(model, inst, racer, inst->unkA);
        }
        inst->unkA = 0;
        if (model->unk2F >= 3) {
            x = inst->vertices[2].y + 4.0f - obj->trans.y_position;
            if (x >= 64.0f) {
                x = 63.9f;
            }
            ((s8 *) obj->shadow)[0xE] = x * 4.0f;
        }
    }
    result = func_80037550(obj, racer, updateRate);
    if (func_80033F4C(result) != 0) {
        if (racer->character == 6 && racer->state == 4) {
            if (obj->animationID == 0x1B) {
                obj_anim_set(obj, 0x1B, 0);
            } else {
                m017_anim_start(obj, racer, 0x1B, 0);
            }
        } else if (obj->animationID == 0xE) {
            obj_anim_set(obj, 0xE, 0);
        } else {
            m017_anim_start(obj, racer, 0xE, 0);
        }
        racer->unk577 = 40;
    }
    player_loop_sounds_update(obj, racer, 0xF000, 0xF00, updateRate);
    OBJ58(obj)->unk75 = 0;
    flags = OBJ58(obj)->unk84;
    if (flags != NULL) {
        *flags &= ~2;
    }
    if (racer->unk2 == 1 && racer->unk60 < 50.0f) {
        OBJ58(obj)->unk80 = racer->unk5C;
        OBJ58(obj)->unk75 = 1;
        if (flags != NULL &&
            (racer->unk4 < -1.0f || racer->unk4 > 1.0f || racer->unk10 < -1.0f || racer->unk10 > 1.0f)) {
            *flags |= 2;
        }
    }
    ripple_step_frame(obj, updateRate);
    func_8005F5AC(obj, updateRate);
    if (obj->animationID == 9 || obj->animationID == 0xC) {
        if (racer->unkBC == 0) {
            func_80003410(0x135, obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, 1,
                          &racer->unkBC);
            racer->unkB8 = 0x135;
        } else if (racer->unkB8 == 0x135) {
            func_800035E8(racer->unkBC, obj->trans.x_position, obj->trans.y_position, obj->trans.z_position);
        }
    } else if (racer->unkBC != 0 && racer->unkB8 == 0x135) {
        func_80003614(racer->unkBC);
    }
    if (racer->character == 6) {
        if ((racer->unk4 < -0.1f || racer->unk4 > 0.1f || racer->unk8 < -0.5f || racer->unk8 > 0.5f) &&
            racer->state != 3 &&
            (gPlayerStickX != 0 || gPlayerStickY != 0 ||
             ((D_800A18B0->unk20 | D_800A18B0->unk14 | D_800A18B0->unk18 | D_800A18B0->unk1C) & gPlayerButtonsHeld))) {
            if (racer->unk5D8 != 0 && racer->unk5EC == 1) {
                sound_stop(racer->unk5D8);
            }
            if (racer->unk5D8 == 0) {
                racer->unk5EC = 0;
                racer->unk5ED = 0x7F;
                func_80001248(0x1F8, &racer->unk5D8);
            }
            racer->unk5ED -= updateRate;
            if (racer->unk5ED < 0x30) {
                racer->unk5ED = 0x30;
            }
            func_800013FC(0x1F8, racer->unk5D8, racer->unk5ED);
        } else if (racer->unk5D8 != 0 && racer->unk5EC == 0) {
            sound_stop(racer->unk5D8);
            racer->unk5EC = 1;
            func_80001248(0x1F9, &racer->unk5D8);
        }
    }
    if (racer->unk14A != 0) {
        if (racer->unkCC == 0) {
            func_80001248(0x9C, &racer->unkCC);
        }
    } else if (racer->unkCC != 0) {
        sound_stop(racer->unkCC);
    }
    func_8003733C(racer->player, D_m017_069B0, D_m017_069B4, result, racer->unk536 / updateRate);
    racer->unk536 = 0;
}

/* Whether the character may fire now */
s32 func_m017_01990(Object *obj, Racer *racer) {
    s32 state;

    if (racer->unk576 == 0 && racer->unk13E == 0) {
        state = racer->state & ~0x20;
        if (state == 0 || state == 5 || state == 0xB || state == 0xA || (state == 3 && racer->unk14A != 0)) {
            return TRUE;
        }
        if (racer->character == 6 && state == 4) {
            return TRUE;
        }
    }
    return FALSE;
}

/* Entering water: the splash sound, and a splash object (or particles) (module m017, 0x01A30). */
static void m017_water_enter(Object *obj, Racer *racer, s32 updateRate) {
    s32 volume;
    u32 savedEmitters;
    M017SpawnEntry entry;
    f32 size;
    s16 rotX;
    s16 rotZ;
    Object *spawned;

    volume = -racer->unk74 * 15.0f;
    if (volume > 0x7F) {
        volume = 0x7F;
    }
    func_80001248(0xD, &racer->unkD4);
    func_800013FC(0xD, racer->unkD4, volume);
    if (racer->unk74 < -5.0f) {
        entry.objectID = 0xC0;
        entry.size = 0x10;
        entry.x = obj->trans.x_position;
        entry.y = racer->unk5C;
        entry.z = obj->trans.z_position;
        entry.angle = 0x100;
        size = -(racer->unk74 + 5.0f);
        if (size > 10.0f) {
            size = 10.0f;
        }
        entry.unkC = size;
        spawned = func_80005F14(&entry, 1);
        if (spawned != NULL) {
            spawned->level_entry = NULL;
        }
    } else {
        savedEmitters = obj->particleEmittersEnabled;
        rotZ = obj->trans.rotation.z_rotation;
        rotX = obj->trans.rotation.x_rotation;
        obj->trans.y_position += racer->unk60;
        obj->trans.rotation.z_rotation = 0;
        obj->trans.rotation.x_rotation = 0;
        obj->particleEmittersEnabled = 0x40;
        func_8005F5AC(obj, updateRate);
        obj->trans.y_position -= racer->unk60;
        obj->trans.rotation.x_rotation = rotX;
        obj->trans.rotation.z_rotation = rotZ;
        obj->particleEmittersEnabled = savedEmitters;
    }
}

/* Footstep splashes: kicks up particles at two points of the walk cycle when wading (module m017, 0x01C44). */
static void m017_wade_splashes(Object *obj, Racer *racer, f32 frame, f32 speed) {
    f32 from;
    f32 to;
    f32 sine;
    f32 cosine;
    f32 x;
    f32 z;
    s32 i;
    f32 size;
    f32 side;
    f32 fwd;
    s32 hit;
    Vec3f vel;
    M017Angles rot;

    if (racer->state == 0 && racer->unk60 > 0.0f && racer->unk4 < -1.0f) {
        hit = FALSE;
        if (speed < 0.0f) {
            from = obj->unk28;
            to = frame;
            if (frame < from) {
                from -= 1.0f;
            }
        } else {
            from = frame;
            to = obj->unk28;
            if (to < frame) {
                to += 1.0f;
            }
        }
        if (from < 0.4f && 0.4f <= to) {
            hit = TRUE;
            side = 4.0f;
            fwd = 16.0f;
        } else if (from < 0.9f && 0.9f < to) {
            hit = TRUE;
            side = -4.0f;
            fwd = 16.0f;
        }
        if (hit) {
            i = 2 - (s32) (racer->unk4 + 1.0f);
            sine = func_80049C34(obj->trans.rotation.y_rotation);
            cosine = func_80049C30(obj->trans.rotation.y_rotation);
            x = obj->trans.x_position + (side * cosine + fwd * sine);
            z = obj->trans.z_position + (fwd * cosine - side * sine);
            while (i--) {
                size = func_80048E2C(50, 100) * 0.01f;
                rot.y_rotation = func_80048E2C(-0x2555, 0x2555) + obj->trans.rotation.y_rotation;
                rot.x_rotation = func_80048E2C(0x2400, 0x3C00);
                vel.z = func_80048E2C(12, 22) * -0.1f + racer->unk4 * 0.25f;
                func_8004944C((Vec3s *) &rot, &vel);
                func_m001_00188(size, x, racer->unk5C, z, racer->unk5C, vel.x, vel.y, vel.z);
            }
        }
    }
}

/* Reacts to hits: the shake and roll of the body, damage, the voice and the red flash (module m017, 0x01F7C). */
static void m017_hit_react(Object *obj, Racer *racer, s32 updateRate) {
    s32 i;
    s32 hit;
    s32 shake;
    s32 shakeShift;
    s32 roll;
    s32 rollShift;
    M017Hit *hits;
    s32 v;

    hits = INTERACT(obj)->hits;
    i = 0;
    hit = FALSE;
    shake = 0;
    roll = 0;
    for (; i < INTERACT(obj)->numHits; i++, hits++) {
        if (hits->flags & 0x40) {
            hit = TRUE;
            if (racer->character == 2) {
                switch (i) {
                    case 0:
                    case 1:
                        roll = 15;
                        rollShift = 4;
                        D_m017_069B0 |= 2;
                        D_m017_069B4 |= 1;
                        break;
                    case 2:
                        roll = 15;
                        rollShift = 3;
                        D_m017_069B0 |= 4;
                        D_m017_069B4 |= 1;
                        break;
                    default:
                        D_m017_069B0 |= 1;
                        D_m017_069B4 |= 1;
                        shake = 15;
                        shakeShift = 5;
                        break;
                }
            } else {
                switch (i) {
                    case 0:
                        D_m017_069B0 |= 4;
                        D_m017_069B4 |= 1;
                        roll = 15;
                        rollShift = 3;
                        break;
                    case 1:
                        D_m017_069B0 |= 2;
                        D_m017_069B4 |= 1;
                        roll = 15;
                        rollShift = 4;
                        break;
                    default:
                        D_m017_069B0 |= 1;
                        D_m017_069B4 |= 1;
                        shake = 15;
                        shakeShift = 5;
                        break;
                }
            }
        }
    }
    if (hit) {
        if (shake != 0 && racer->shake == 0) {
            racer->shake = shake;
            racer->shakeShift = shakeShift;
        }
        if (roll != 0 && racer->roll == 0) {
            racer->roll = roll;
            racer->rollShift = rollShift;
        }
    }
    if (racer->shake != 0) {
        v = func_8004966C(racer->shake << 11) >> racer->shakeShift;
        if (racer->character == 2) {
            *D_m017_069C4 = 0x32;
            D_m017_069C4++;
            *D_m017_069C4 = v;
            D_m017_069C4++;
        } else {
            *D_m017_069C4 = 0x20;
            D_m017_069C4++;
            *D_m017_069C4 = v;
            D_m017_069C4++;
        }
        if (updateRate < racer->shake) {
            racer->shake -= updateRate;
        } else {
            racer->shake = 0;
        }
    }
    if (racer->roll != 0) {
        v = func_8004966C(racer->roll << 11) >> racer->rollShift;
        if (racer->character == 2) {
            *D_m017_069C4 = 0x30;
            D_m017_069C4++;
            *D_m017_069C4 = v;
            D_m017_069C4++;
        } else {
            *D_m017_069C4 = 0x1E;
            D_m017_069C4++;
            *D_m017_069C4 = v;
            D_m017_069C4++;
        }
        if (updateRate < racer->roll) {
            racer->roll -= updateRate;
        } else {
            racer->roll = 0;
        }
    }
    if (INTERACT(obj)->hitPoints >= 0x100) {
        if (racer->unk190 == 0x80) {
            if (racer->unk5C8 == 0) {
                racer->unk190 = 0x3C;
                hit = TRUE;
                INTERACT(obj)->hitPoints -= 0x100;
                D_m017_069B0 |= 2;
                D_m017_069B4 |= 2;
            }
        } else if (racer->unk190 == 0xC0) {
            if (racer->unk5C8 == 0) {
                racer->unk190 = 0x3C;
                hit = TRUE;
                INTERACT(obj)->hitPoints -= 0x200;
                D_m017_069B0 |= 4;
                D_m017_069B4 |= 2;
            }
        } else if (racer->unk56F != 0) {
            if (!racer->unk190) {
                racer->unk190 = 0x3C;
                D_m017_069B0 |= 1;
                D_m017_069B4 |= 1;
                hit = TRUE;
            }
        }
        if (INTERACT(obj)->hitPoints < 0x100) {
            INTERACT(obj)->hitPoints = 0;
            if (D_800A4FC4 != 0) {
                multiplayer_score_kill(obj, obj);
            }
        }
    }
    racer->unk190 &= 0x3F;
    if (updateRate < racer->unk190) {
        racer->unk190 -= updateRate;
    } else {
        racer->unk190 = 0;
    }
    if (hit && racer->state != 10) {
        player_voice_play(obj, 3);
        racer->flash = 8;
    } else if (updateRate < racer->flash) {
        racer->flash -= updateRate;
    } else {
        racer->flash = 0;
    }
    if (racer->flash != 0) {
        glitch_effect_skip_redraw();
        menu_draw_layout_box(0, racer->player, 0xFF0000FF);
    }
}

/* Animates the model's textures (two of them turn with the movement) and writes the frames (module m017, 0x02564). */
static void m017_tex_anims_update(M017Model *model, M017ModelInst *inst, Racer *racer, s32 updateRate) {
    M017TexAnim *anim;
    s16 *out;
    s32 frame;
    s32 i;
    s32 idx;
    M017Texture *tex;
    f32 ax;
    f32 az;

    anim = inst->texAnims;
    out = inst->texFrames[inst->unkB];
    for (i = 0; i < model->numTexAnims; i++) {
        idx = anim->flags & 0xFF;
        tex = model->textures[idx].texture;
        switch (idx) {
            case 2:
                frame = anim->frame;
                if ((anim->flags & 0x20000) && racer->state == 10) {
                    D_800A4E78 = 3;
                }
                func_80057A54(tex, &anim->flags, &frame, updateRate);
                anim->frame = frame;
                break;
            case 9:
            case 11:
                frame = anim->frame;
                if (racer->unk576 == 0) {
                    ax = racer->unk10;
                    if (ax < 0.0f) {
                        ax = -ax;
                    }
                    az = racer->unk4;
                    if (az < 0.0f) {
                        az = -az;
                    }
                    if (az < ax) {
                        frame += (s32) (-racer->unk10 * 128.0f);
                    } else {
                        frame += (s32) (-racer->unk4 * 128.0f);
                    }
                }
                while (frame >= tex->unk12) {
                    frame -= tex->unk12;
                }
                while (frame < 0) {
                    frame += tex->unk12;
                }
                anim->frame = frame;
                break;
        }
        *out++ = (anim->frame >> 8) * tex->unk16;
        if (anim->frame2 >= 0) {
            *out++ = (anim->frame2 >> 8) * tex->unk16;
        }
        anim++;
    }
}

/* Sideways movement on two of the buttons in the standing states; slows it down otherwise (module m017, 0x02848). */
static void m017_side_move(Object *obj, Racer *racer, f32 updateRate) {
    racer->unk56C = 0;
    if (racer->state == 0 || racer->state == 5 || racer->state == 11) {
        if (D_800A18B0->unk14 & gPlayerButtonsHeld) {
            racer->unk10 -= 0.175f * updateRate;
            if (racer->unk10 < -2.25f) {
                racer->unk10 = -2.25f;
            }
            if (racer->character == 6 && obj->animationID != 0x19) {
                m017_anim_start(obj, racer, 0x19, 0);
            }
            racer->unk56C = 1;
        } else if (D_800A18B0->unk18 & gPlayerButtonsHeld) {
            racer->unk10 += 0.175f * updateRate;
            if (racer->unk10 > 2.25f) {
                racer->unk10 = 2.25f;
            }
            if (racer->character == 6 && obj->animationID != 0x1A) {
                m017_anim_start(obj, racer, 0x1A, 0);
            }
            racer->unk56C = 1;
        }
    }
    if (racer->unk56C == 0) {
        racer->unk10 *= func_80049BEC(0.85f, updateRate);
        if (racer->unk10 > -0.1f && racer->unk10 < 0.1f) {
            racer->unk10 = 0.0f;
        }
    }
}

/* State 2: nothing to do (module m017, 0x02A40). */
static void m017_state_2(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate) {
}

/* State 0: on foot (module m017, 0x02A54). */
static void m017_state_on_foot(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate) {
    s32 out;
    f32 x;
    f32 frame;
    s16 oldAngle;

    if (racer->unk576 != 0) {
        racer->unk576 -= (s32) updateRate;
        if (racer->unk576 < 0) {
            racer->unk576 = 0;
        }
    }
    if (obj->animationID == 0x11 && racer->unk56B == 0) {
        m017_anim_start(obj, racer, m017_move_anim_pick(racer, &frame), 0);
    }
    if (gPlayerButtonsHeld & 0x10) {
        racer->unk11C -= racer->unk10A;
        racer->unk10A = 0;
        angle = racer->unk11C;
        if (!camera_follow_get()) {
            view_override_get();
        }
        racer->unk1E2 = 0;
        racer->unk1E0 = 0;
        racer->state = 11;
        racer->unk1CE = 0;
        racer->unk1D0 = 0;
        racer->unk1E4 = 0.0f;
        racer->unk1E8 = 0.0f;
        racer->unk1C6 = obj->trans.rotation.y_rotation;
        racer->unk1C8 = obj->trans.rotation.x_rotation;
        racer->unk1CA = racer->unk1C6;
        racer->unk1CC = racer->unk1C8;
        racer->unk1DC = racer->unk1CE;
        racer->unk1DE = racer->unk1D0;
        return;
    }
    player_turn_limit_update(obj, racer, &speed, angle, 0x5000, 0x6800, 5.0f, 3.0f);
    m017_side_move(obj, racer, updateRate);
    if ((D_800A18B0->unkC & gPlayerButtonsPressed) && racer->unk534 == 0) {
        x = racer->unk4;
        if (x < 0.0f) {
            x = -x;
        }
        if (racer->unk569 != 0) {
            racer->unk57A = 20;
            racer->unk57B = 0;
            m017_anim_start(obj, racer, 5, 0);
        } else if ((x > 1.25f && speed != 0) || racer->unk56C != 0) {
            racer->unk57A = 0;
            obj->velocity.y += 10.0f;
            if (racer->unk510 != NULL) {
                obj->velocity.y -= racer->unk510->velocity.y;
            }
            m017_anim_start(obj, racer, 5, 0);
            player_voice_play(obj, 0);
        } else {
            racer->unk57A = 24;
            racer->unk57B = 0;
            /* spelled 0.f: IDO shares a float literal only with the same spelling (0.0f would reuse the
               register of the x < 0.0f compare above) */
            m017_anim_start(obj, racer, 4, 0.f);
        }
        racer->unk57C = obj->trans.y_position;
        racer->state = 3;
        racer->unk58E = 0;
    } else if (D_800A18B0->unk10 & gPlayerButtonsPressed) {
        x = racer->unk4;
        if (x < 0.0f) {
            x = -x;
        }
        if (x > 2.0f) {
            m017_anim_start(obj, racer, 8, 0);
            racer->unk576 = 40;
        } else {
            m017_anim_start(obj, racer, 7, 0);
        }
        racer->unk56C = 0;
        racer->state = 1;
    }
    if (D_800A18B0->unk0 & gPlayerButtonsHeld) {
        racer->unk1F4 = 15;
    }
    if (racer->unk569 == 0) {
        speed = -speed;
    } else {
        angle += 0x8000;
    }
    player_quick_turn(obj, racer, &speed, &angle, 0x6AAA, 0x38E, &out, 0.0625f, updateRate);
    if (out != 0) {
        m017_anim_start(obj, racer, 8, 0);
    }
    oldAngle = racer->unk11C;
    if (!camera_follow_get() && !view_override_get()) {
        if ((racer->flags.half[0] & 0xF) && !options_player_toggle_get(racer->player)) {
            racer->unk14 += (0.0333f - racer->unk14) * (1.0f - func_80049BEC(0.9f, updateRate));
        } else {
            racer->unk14 += (0.075f - racer->unk14) * (1.0f - func_80049BEC(0.975f, updateRate));
        }
    }
    x = racer->unk4;
    if (x < 0.0f) {
        x = -x;
    }
    x /= 1.0f;
    x *= x;
    if (x > 1.0f) {
        x = 1.0f;
    }
    x = 1.0f - ((racer->unk14 - 0.005f) * x + 0.005f);
    if (racer->unk13E != 0) {
        x = 0.925f;
    }
    racer->unk11C = angle_lerp(racer->unk11C, angle, 1.0f - func_80049BEC(x, updateRate));
    x = racer->unk4;
    racer->unk4 = (1.0f - func_80049BEC(0.95f, updateRate)) * (speed - racer->unk4) + racer->unk4;
    oldAngle = racer->unk11C - oldAngle;
    x -= racer->unk4;
    if (racer->state == 0 && x < -0.38f && obj->animationID != 0xE && obj->animationID != 0x1B &&
        obj->animationID != 0x11) {
        racer->unk576 = 4;
        m017_anim_start(obj, racer, 8, 0);
    }
    x = racer->unk4;
    if (racer->unk4 < 0.0f) {
        x = -racer->unk4;
    }
    if (x > 3.0f) {
        x = 3.0f;
    }
    racer->unk120 = oldAngle * x * 0.3333f;
}

/* State 1 (module m017, 0x0313C). */
static void m017_state_1(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate) {
    m017_side_move(obj, racer, updateRate);
    if (racer->unk576 != 0) {
        racer->unk576 -= (s32) updateRate;
        if (racer->unk576 <= 0) {
            racer->unk576 = 0;
            racer->unk4 = 0.0f;
            m017_anim_start(obj, racer, 7, 0.0f);
        }
    } else if (1.0f == obj->unk28) {
        m017_anim_start(obj, racer, 0, 0.0f);
        racer->state = 0;
        racer->unk576 = 0;
    }
    racer->unk4 *= func_80049BEC(0.95f, updateRate);
}

#ifdef NON_MATCHING
/* 15 instructions off, same length and frame: only the spill slot of the cached updateRate argument differs
   (sp+0x34, ROM sp+0x40). Both frames have four unexplained temp words; ours sit above that slot, the ROM's
   below it. The tail reuses oldAngle for the joint values, as the ROM's registers show. */
/* State 3: in the air (jumping, falling, hovering) */
static void func_m017_03258(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate) {
    s32 x;
    s32 j;
    s32 i;
    s32 oldAngle;
    s32 pad0;
    s32 oldTime;
    s32 vol;
    f32 q;
    f32 frame;
    s32 pad1;
    f32 fall;
    s32 pad2;

    if (racer->unk58E == 0 && !(D_800A18B0->unkC & gPlayerButtonsHeld)) {
        racer->unk58E = 1;
        racer->unk58F = 60;
        if (racer->unk14B == 0) {
            racer->unk594 = 0.0f;
        }
        racer->unk590 = 0;
        racer->unk591 = 0;
    }
    racer->unk576 = 0;
    if ((racer->pose->unk5 & racer->unk532) && racer->unk57A == 0) {
        if (!(racer->unk520 & 0x8000) || racer->unk5C8 != 0) {
            racer->unk14A = 0;
            racer->unk14B = 0;
            racer->state = racer->unk56A;
            racer->unk594 = 0.0f;
            fall = racer->unk57C - obj->trans.y_position;
            if (racer->character == 2) {
                if (fall > 240.0f) {
                    racer->unk190 = 0x80;
                } else if (fall > 400.0f) {
                    racer->unk190 = 0xC0;
                }
            }
            m017_anim_start(obj, racer, m017_move_anim_pick(racer, &frame), 0);
            racer->state = 0;
            player_voice_play(obj, 1);
            if (racer->character == 6 && fall > 0.0f) {
                if (fall >= 200.0f) {
                    vol = 100;
                } else {
                    vol = 40.0f * fall / 200 + 60.0f;
                }
                func_80001248(0xF3, &racer->unk5DC);
                func_800013FC(0xF3, racer->unk5DC, vol);
            }
            if (racer->unk60 < 1.0f) {
                obj->particleEmittersEnabled |= D_m017_0645C[func_8004470C()->unkE2];
            }
        }
    } else if (racer->unk57A > 0) {
        racer->unk57A -= (s32) updateRate;
        if (D_800A18B0->unkC & gPlayerButtonsHeld) {
            racer->unk57B += (s32) updateRate;
        } else {
            racer->unk57A = 0;
        }
        if (racer->unk57A <= 0) {
            if (obj->unk28 < 0.25f) {
                obj->unk28 = 0.4f;
            }
            racer->unk57A = 0;
            player_voice_play(obj, 0);
            if (racer->unk569 != 0) {
                obj->velocity.y += 10.0f;
            } else {
                if (racer->unk57B > 24) {
                    racer->unk57B = 24;
                }
                obj->velocity.y += 6 + 6.0f * racer->unk57B / 24.0f;
            }
        }
        speed = 0.0f;
    } else if (racer->character == 6 && racer->unk58E != 0 && racer->unk58C > 0) {
        racer->unk57C += (obj->trans.y_position - racer->unk57C) * (1.0f - func_80049BEC(0.9f, updateRate));
        oldTime = racer->unk58C;
        if ((D_800A18B0->unk10 & gPlayerButtonsHeld) && racer->unk58C > 0) {
            m017_anim_start(obj, racer, 0x13, 0);
            racer->unk14A = 15;
            if (racer->unk58C > 0) {
                racer->unk58C -= (s32) updateRate;
            }
            racer->unk591 += (s32) updateRate * 2;
            q = 1.0f - func_80049BEC(0.95f, updateRate);
            racer->unk594 += ((func_80049C34(racer->unk591 << 8) * 0.125f + 1.0f) - racer->unk594) * q;
            obj->velocity.y *= func_80049BEC(0.925f, updateRate);
            racer->unk14B = 0;
            D_m017_069B0 |= 1;
            D_m017_069B4 |= 1;
        } else if ((D_800A18B0->unkC & gPlayerButtonsHeld) && racer->unk58C > 0) {
            m017_anim_start(obj, racer, 0x13, 0);
            racer->unk14A = 15;
            if (racer->unk58C > 0) {
                racer->unk58C -= (s32) updateRate * 2;
            }
            racer->unk594 += (1.0f - racer->unk594) * (1.0f - func_80049BEC(0.95f, updateRate));
            obj->velocity.y += (5.0f - obj->velocity.y) * (1.0f - func_80049BEC(0.95f, updateRate));
            racer->unk14B = 0;
            D_m017_069B0 |= 2;
            D_m017_069B4 |= 1;
        } else if (racer->unk14B == 0) {
            racer->unk594 *= func_80049BEC(0.96f, updateRate);
            if (racer->unk594 < 0.2f) {
                m017_anim_start(obj, racer, 0x10, 0);
                racer->unk594 = 0.0f;
            }
        }
        if (oldTime != racer->unk58C) {
            racer->unk592 = 360;
        }
        j = 600;
        i = 361;
        do {
            if (j < oldTime && j >= racer->unk58C) {
                func_80001248((u16) i, 0);
                j = 0;
            } else {
                j -= 60;
                i--;
            }
        } while (j != 0);
        if (racer->unk58C <= 0) {
            racer->unk58E = 0;
        }
    } else if (racer->unk58E != 0) {
        if (D_800A18B0->unkC & gPlayerButtonsHeld) {
            racer->unk57C += (obj->trans.y_position - racer->unk57C) * (1.0f - func_80049BEC(0.9f, updateRate));
            if (racer->unk591 < 4) {
                racer->unk14A = 15;
            }
            m017_anim_start(obj, racer, 0x13, 0);
            racer->unk14B = 0;
            player_turn_limit_update(obj, racer, &speed, angle, 0x5000, 0x6800, 5.0f, 3.0f);
        }
        if (racer->unk590 != 0) {
            racer->unk594 *= func_80049BEC(0.89f, updateRate);
            racer->unk590 -= (s32) updateRate;
            if (racer->unk590 <= 0) {
                racer->unk590 = 0;
                racer->unk58F = 60;
            }
            racer->unk58E = 1;
        } else if ((D_800A18B0->unkC & gPlayerButtonsHeld) && racer->unk591 < 4) {
            racer->unk14A = 15;
            racer->unk58E = 2;
            racer->unk58F -= (s32) updateRate;
            obj->velocity.y *= func_80049BEC(0.9f, updateRate);
            racer->unk594 += (1.15f - racer->unk594) * (1.0f - func_80049BEC(0.89f, updateRate));
            if (racer->unk58F <= 0) {
                racer->unk590 = 12;
                racer->unk591++;
            }
            D_m017_069B0 |= 1;
            D_m017_069B4 |= 1;
        } else {
            if (racer->unk58E == 2) {
                racer->unk590 = 12;
                racer->unk591++;
            }
            racer->unk58E = 1;
            if (racer->unk14B == 0) {
                racer->unk594 *= func_80049BEC(0.89f, updateRate);
                if (racer->unk594 < 0.01f) {
                    racer->unk594 = 0.0f;
                }
                if (obj->trans.y_position < racer->unk57C - 120.0f && obj->animationID != 0x10) {
                    m017_anim_start(obj, racer, 0x10, 0);
                }
            }
        }
    } else if (racer->unk14B == 0) {
        if (racer->unk594 != 0.0f) {
            racer->unk594 *= func_80049BEC(0.96f, updateRate);
            if (racer->unk594 < 0.2f) {
                racer->unk594 = 0.0f;
            }
        }
        if (obj->trans.y_position < racer->unk57C - 120.0f && obj->animationID != 0x10) {
            m017_anim_start(obj, racer, 0x10, 0);
        }
    }
    player_turn_limit_update(obj, racer, &speed, angle, 0x5000, 0x6800, 5.0f, 3.0f);
    m017_side_move(obj, racer, updateRate);
    if (racer->unk569 == 0) {
        speed = -speed;
    } else {
        angle += 0x8000;
    }
    oldAngle = racer->unk11C;
    racer->unk4 = (1.0f - func_80049BEC(0.95f, updateRate)) * (speed - racer->unk4) + racer->unk4;
    racer->unk11C = angle_lerp(racer->unk11C, angle, 1.0f - func_80049BEC(0.975f, updateRate));
    oldAngle = racer->unk11C - oldAngle;
    x = racer->unk4;
    if (x < 0.0f) {
        x = -x;
    }
    if (x > 3.0f) {
        x = 3;
    }
    racer->unk120 = (f32) oldAngle * x * 0.3333f * 3.0f;
    if (racer->unk14A != 0) {
        oldAngle = obj->trans.rotation.z_rotation + (obj->trans.rotation.z_rotation >> 1);
        *D_m017_069C4 = 0x22;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
        *D_m017_069C4 = 0x10;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
        *D_m017_069C4 = 0x82;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
        *D_m017_069C4 = 0x94;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
        oldAngle = racer->unk4 * 1400.0f;
        *D_m017_069C4 = 0x1E;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
        *D_m017_069C4 = 0xC;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
        *D_m017_069C4 = 0x7E;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
        *D_m017_069C4 = 0x90;
        D_m017_069C4++;
        *D_m017_069C4 = oldAngle;
        D_m017_069C4++;
    }
}
#else
INCLUDE_ASM("asm/nonmatchings/modules/m017/ro", func_m017_03258);
#endif

/* Adds the commands that turn the body (character 6 uses other joints) (module m017, 0x04178). */
static void m017_body_turn_commands(Racer *racer, s16 roll, s16 pitch, s16 yaw) {
    if (racer->character == 6) {
        *D_m017_069C4 = 0x36;
        D_m017_069C4++;
        *D_m017_069C4 = pitch;
        D_m017_069C4++;
        *D_m017_069C4 = 0x38;
        D_m017_069C4++;
        *D_m017_069C4 = yaw;
        D_m017_069C4++;
        return;
    }
    *D_m017_069C4 = 0x5A;
    D_m017_069C4++;
    *D_m017_069C4 = pitch;
    D_m017_069C4++;
    *D_m017_069C4 = 0x5C;
    D_m017_069C4++;
    *D_m017_069C4 = yaw;
    D_m017_069C4++;
}

/* Adds the head-turn commands, the first angle clamped to +-60 degrees (module m017, 0x04270). */
static void m017_head_turn_commands(s16 pitch, s16 yaw) {
    if (pitch > 0x2AAA) {
        pitch = 0x2AAA;
    } else if (pitch < -0x2AAA) {
        pitch = -0x2AAA;
    }
    *D_m017_069C4 = 0x30;
    D_m017_069C4++;
    *D_m017_069C4 = pitch;
    D_m017_069C4++;
    *D_m017_069C4 = 0x32;
    D_m017_069C4++;
    *D_m017_069C4 = yaw;
    D_m017_069C4++;
}

/* State 5: aiming (module m017, 0x0430C). */
static void m017_state_aiming(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate) {
    s16 yaw;
    s16 pitch;
    f32 amount;

    racer->unk576 = 0;
    racer->unk13E = 0;
    if (!(gPlayerButtonsHeld & 0x10) && D_m017_069C0 == 0) {
        racer->state = 0;
        racer->unk11C -= 0x18E3;
        obj->trans.rotation.y_rotation -= 0x18E3;
        racer->unk1CE += 0x18E3;
        racer->unk104 = 0x8000 - obj->trans.rotation.y_rotation;
        return;
    }
    m017_side_move(obj, racer, updateRate);
    racer->unk4 *= func_80049BEC(0.95f, updateRate);
    if (-0.1f < racer->unk4 && racer->unk4 < 0.1f) {
        racer->unk4 = 0.0f;
    }
    if (D_m017_069C0 == 0) {
        player_stick_aim_update(obj, racer, 0xE38, 0xE38, -0x2AAA, 0x2AAA, &yaw, &pitch, updateRate);
        yaw -= 0x18E3;
    } else {
        yaw = racer->unk1DC;
        pitch = racer->unk1DE - racer->unk1E2;
    }
    amount = 1.0f - func_80049BEC(0.8333f, updateRate);
    racer->unk1E0 = angle_lerp(racer->unk1E0, pitch, amount);
    pitch += racer->unk1E2;
    racer->unk1DC = angle_lerp(racer->unk1DC, yaw, amount);
    racer->unk1DE = angle_lerp(racer->unk1DE, pitch, amount);
    racer->unk1CE = angle_lerp(racer->unk1CE, yaw, amount);
    racer->unk1D0 = angle_lerp(racer->unk1D0, pitch, amount);
    racer->unk1C6 = racer->unk1CE + obj->trans.rotation.y_rotation;
    racer->unk1C8 = racer->unk1D0 + obj->trans.rotation.x_rotation;
    racer->unk1CA = racer->unk1C6;
    racer->unk1CC = racer->unk1C8;
    yaw = racer->unk1CE;
    pitch = racer->unk1D0;
    if (racer->unk1F6 != 0) {
        pitch += (racer->unk1F7 * func_8004966C(racer->unk1F6 << 12)) >> 8;
    }
    m017_head_turn_commands(racer->unk1DE, racer->unk1DC);
    m017_body_turn_commands(racer, -obj->trans.rotation.z_rotation, pitch, yaw);
}

/* State 11: aiming while strafing (module m017, 0x04614). */
static void m017_state_strafe_aiming(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate) {
    s16 yaw;
    s16 pitch;
    f32 step;
    f32 amount;
    M017Char *chr;

    chr = char_record_lookup(racer->player, racer->character);
    racer->unk576 = 0;
    racer->unk13E = 0;
    if (!(gPlayerButtonsHeld & 0x10) && D_m017_069C0 == 0) {
        racer->state = 0;
        racer->unk104 = 0x8000 - obj->trans.rotation.y_rotation;
        return;
    }
    m017_side_move(obj, racer, updateRate);
    if (options_player_toggle_get(racer->player) && chr->weapon != 7 &&
        ((s32) (D_800A18B0->unk20 | D_800A18B0->unk1C) & gPlayerButtonsHeld)) {
        if (racer->unk199 != 0) {
            step = 0.0825f * updateRate;
        } else {
            step = 0.2f * updateRate;
        }
        if (D_800A18B0->unk1C & gPlayerButtonsHeld) {
            racer->unk4 -= step;
            if (racer->unk4 < -4.0625f) {
                racer->unk4 = -4.0625f;
            }
        } else {
            racer->unk4 += step;
            if (racer->unk4 > 3.0f) {
                racer->unk4 = 3.0f;
            }
        }
    } else {
        racer->unk4 *= func_80049BEC(0.95f, updateRate);
        if (-0.1f < racer->unk4 && racer->unk4 < 0.1f) {
            racer->unk4 = 0.0f;
        }
    }
    if (D_m017_069C0 == 0) {
        if (player_stick_aim_update(obj, racer, 0xE38, 0xE38, -0x2AAA, 0x2AAA, &yaw, &pitch, updateRate)) {
            cam_fov_zoom_set(racer->player, racer->unk1EC);
        }
    } else {
        yaw = racer->unk1DC;
        pitch = racer->unk1DE - racer->unk1E2;
    }
    amount = 1.0f - func_80049BEC(0.8333f, updateRate);
    racer->unk1E0 = angle_lerp(racer->unk1E0, pitch, amount);
    pitch += racer->unk1E2;
    racer->unk1DC = angle_lerp(racer->unk1DC, yaw, amount);
    racer->unk1DE = angle_lerp(racer->unk1DE, pitch, amount);
    racer->unk1CE = angle_lerp(racer->unk1CE, yaw, amount);
    racer->unk1D0 = angle_lerp(racer->unk1D0, pitch, amount);
    racer->unk1C6 = racer->unk1CE + obj->trans.rotation.y_rotation;
    racer->unk1C8 = racer->unk1D0 + obj->trans.rotation.x_rotation;
    racer->unk1CA = racer->unk1C6;
    racer->unk1CC = racer->unk1C8;
    yaw = racer->unk1CE;
    pitch = racer->unk1D0;
    if (racer->unk1F6 != 0) {
        pitch += (racer->unk1F7 * func_8004966C(racer->unk1F6 << 12)) >> 8;
    }
    m017_head_turn_commands(racer->unk1DE, racer->unk1DC);
    m017_body_turn_commands(racer, -obj->trans.rotation.z_rotation, pitch, yaw);
}

/* Picks the standing/walking/running animation for the current speed (an idle one when stopped) (module m017, 0x04A44). */
static s32 m017_move_anim_pick(Racer *racer, f32 *frame) {
    f32 x;
    f32 z;
    f32 big;
    s32 anim;

    x = racer->unk4;
    if (x < 0.0f) {
        x = -x;
    }
    z = racer->unk10;
    if (z < 0.0f) {
        z = -z;
    }
    big = x;
    if (x < z) {
        big = z;
    }
    if (big < 0.1f) {
        if (racer->unk1FA != 0) {
            anim = 9;
        } else if (racer->unk1F9 != 0) {
            anim = 9;
        } else if (racer->unk198 != 0) {
            anim = 9;
        } else {
            anim = func_80048E2C(9, 0xD);
        }
        *frame = 0.0f;
    } else if (racer->unk569 != 0) {
        anim = 3;
    } else if (big > 3.5f) {
        anim = 2;
    } else if (big > 2.0f) {
        anim = 1;
    } else {
        anim = 0;
    }
    return anim;
}

/* Sets the animation: the armed or carrying variant of `anim` when that applies (module m017, 0x04B84). */
static void m017_anim_start(Object *obj, Racer *racer, s32 anim, f32 frame) {
    if (racer->unk1F4 != 0) {
        anim = D_m017_062C8[anim].alt1;
    } else if (weapon_usable_by_character(racer)) {
        anim = D_m017_062C8[anim].alt2;
    } else {
        anim = D_m017_062C8[anim].normal;
    }
    if (anim != obj->animationID) {
        obj_anim_set(obj, anim, frame);
        D_m017_069B8++;
    }
}

/* The animation state machine: moves on from the current animation, and advances it (module m017, 0x04C50). */
static void m017_anim_state_machine(Object *obj, Racer *racer, f32 speed, f32 updateRate) {
    f32 ax;
    f32 az;
    f32 big;
    f32 animSpeed;
    f32 newFrame;
    f32 frame;
    s32 anim;

    ax = racer->unk4;
    if (ax < 0) {
        ax = -ax;
    }
    az = racer->unk10;
    if (az < 0) {
        az = -az;
    }
    big = ax;
    if (ax < az) {
        big = az;
    }
    anim = obj->animationID;
    newFrame = obj->unk28;
    frame = obj->unk28;
    if (racer->character == 6) {
        animSpeed = D_m017_063BC[obj->animationID];
    } else {
        animSpeed = D_m017_0635C[obj->animationID];
    }
    switch (obj->animationID) {
        case 0:
        case 1:
        case 2:
        case 3:
            animSpeed *= big;
            anim = m017_move_anim_pick(racer, &newFrame);
            break;
        case 6:
            if (racer->character == 6 && obj->unk28 == 1.0f) {
                if (big > 0.85f || obj->velocity.y > 0.85f) {
                    anim = 0x14;
                } else {
                    anim = 0x15;
                }
            }
            break;
        case 7:
            if (D_m017_069BC != 0) {
                anim = m017_move_anim_pick(racer, &newFrame);
                newFrame = 0.0f;
            }
            break;
        case 8:
            if (racer->unk576 == 0) {
                anim = 0;
                newFrame = 0.0f;
            }
            break;
        case 9:
        case 10:
        case 11:
        case 12:
        case 13:
        case 18:
            if (big > 0.1f) {
                anim = m017_move_anim_pick(racer, &newFrame);
                newFrame = 0.25f;
            } else if (obj->unk28 + animSpeed * updateRate > 1.0f) {
                if (racer->unk1FA != 0) {
                    obj->animationID = -1;
                    anim = 9;
                } else if (racer->unk1F9 != 0) {
                    obj->animationID = -1;
                    anim = 9;
                } else if (racer->unk198 != 0) {
                    obj->animationID = -1;
                    anim = 9;
                } else {
                    anim = func_80048E2C(9, 0xD);
                }
                newFrame = 0.0f;
            }
            break;
        case 14:
            if (obj->unk28 > 0.98f) {
                anim = 0;
                newFrame = 0.25f;
            }
            break;
        case 21:
            if (big > 0.85f || obj->velocity.y > 0.85f) {
                anim = 0x14;
            }
            break;
        case 20:
            animSpeed *= big;
            if (big < 0.7f && obj->velocity.y < 0.7f) {
                anim = 0x15;
            }
            break;
        case 22:
            if (racer->unk19F == 0 && racer->unk10D == 0) {
                anim = m017_move_anim_pick(racer, &newFrame);
                newFrame = 0.0f;
            }
            break;
        case 25:
        case 26:
            if (-0.1f < az && az < 0.1f) {
                anim = m017_move_anim_pick(racer, &newFrame);
            }
            break;
        case 27:
            if (obj->unk28 > 0.98f) {
                anim = 0x15;
                newFrame = 0.25f;
            }
            break;
    }
    obj_anim_frame_advance(obj, animSpeed, updateRate);
    anim_sound_events_play(obj, frame, animSpeed);
    m017_wade_splashes(obj, racer, frame, animSpeed);
    m017_anim_start(obj, racer, anim, newFrame);
}

/* Moves the object by its velocity and works out the velocity it really got (module m017, 0x050BC). */
static void m017_move(Object *obj, Racer *racer, f32 updateRate) {
    f32 dx;
    f32 dz;
    s32 pad0;
    s32 pad1;
    Vec3f vec;
    f32 t; /* also 1 / updateRate */
    f32 sine;
    s32 pad2;
    s32 hit;
    s16 angle;
    Vec3s rot;

    if (racer->state == 5) {
        racer->unk11C -= 0x18E3;
    }
    obj->velocity.y -= (1.0f - racer->unk594) * (D_800F6DC4 * updateRate);
    racer->unk74 = obj->velocity.y;
    racer->unk8 = 0.0f;
    obj->trans.rotation.y_rotation = racer->unk11C;
    if (racer->state == 4) {
        angle = racer->unk128;
    } else if (racer->unk13E != 0) {
        angle = racer->unk13C;
    } else {
        angle = racer->unk11C;
    }
    sine = func_80049C34(angle);
    t = func_80049C30(angle);
    obj->velocity.x = racer->unk4 * sine;
    obj->velocity.z = racer->unk4 * t;
    angle = racer->unk11C;
    if (racer->unk13E != 0) {
        angle = racer->unk13C;
    }
    obj->velocity.x += racer->unk10 * func_80049C30(angle);
    obj->velocity.z -= racer->unk10 * func_80049C34(angle);
    dx = obj->velocity.x;
    dz = obj->velocity.z;
    if (racer->unk149 != 0) {
        dx += racer->unk6C;
        dz += racer->unk70;
    }
    if (gPlayerInputLocked == 1) {
        dx *= 0.65f;
        dz *= 0.65f;
        if (racer->unk4 < -0.5f || racer->unk4 > 0.5f) {
            racer->unk4 *= 0.65f;
        } else {
            racer->unk4 = 0.0f;
        }
        if (racer->unk8 < -0.5f || racer->unk8 > 0.5f) {
            racer->unk8 *= 0.65f;
        } else {
            racer->unk8 = 0.0f;
        }
    }
    if (racer->unk10D != 0) {
        func_m022_02F38(obj, racer, updateRate);
    }
    if (racer->unk19F != 0) {
        func_m129_00CF8(obj, racer, updateRate);
    }
    func_80009A04(obj, dx * updateRate + racer->unk354, obj->velocity.y * updateRate, dz * updateRate + racer->unk35C);
    t = 1.0f / updateRate;
    dx = (obj->trans.x_position - racer->unk3C) * t;
    dz = (obj->trans.z_position - racer->unk44) * t;
    hit = func_80034BB0(obj, racer, updateRate);
    obj->velocity.x = (obj->trans.x_position - racer->unk3C) * t;
    obj->velocity.y = (obj->trans.y_position - racer->unk40) * t;
    obj->velocity.z = (obj->trans.z_position - racer->unk44) * t;
    if (racer->unk534 != 0 && obj->velocity.y > 0.0f) {
        obj->velocity.y = 0.0f;
    } else if (racer->unk510 != NULL && racer->unk532 != 0) {
        obj->velocity.y = 0.0f;
    }
    if (racer->unk13E != 0) {
        angle = racer->unk13C;
    } else {
        angle = racer->unk11C;
    }
    rot.y_rotation = -angle;
    rot.x_rotation = -obj->trans.rotation.x_rotation;
    rot.z_rotation = -obj->trans.rotation.z_rotation;
    vec.x = dx; vec.y = 0.0f; vec.z = dz; func_80049394(&rot, &vec);
    dx = vec.x;
    if (racer->unk149 != 0) {
        racer->unk149 -= (s32) updateRate;
        if (racer->unk149 < 0) {
            racer->unk149 = 0;
        }
    } else {
        t = racer->unk4 - vec.z;
        if (t > 0.5f) {
            racer->unk4 -= t - 0.5f;
        }
        if (t < -0.5f) {
            racer->unk4 -= t + 0.5f;
        }
        t = racer->unk8 - dx;
        if (t > 0.5f) {
            racer->unk8 -= t - 0.5f;
        }
        if (t < -0.5f) {
            racer->unk8 -= t + 0.5f;
        }
    }
    if (hit) {
        if (racer->unk4 < -2.0f) {
            racer->unk4 = -2.0f;
        }
        if (racer->unk4 > 2.0f) {
            racer->unk4 = 2.0f;
        }
        if (racer->unk8 < -2.0f) {
            racer->unk8 = -2.0f;
        }
        if (racer->unk8 > 2.0f) {
            racer->unk8 = 2.0f;
        }
        racer->unk199 = 1;
    } else {
        racer->unk199 = 0;
    }
    if (racer->state == 5) {
        racer->unk11C += 0x18E3;
        obj->trans.rotation.y_rotation += 0x18E3;
    }
}

/* Turns the head towards the view direction (and the hit flinch), then sends the head angles (module m017, 0x056D4). */
static void m017_head_turn(Object *obj, Racer *racer, s32 updateRate) {
    s16 i;
    s16 pitch;
    s16 yaw;

    pitch = racer->unk1C8 - obj->trans.rotation.x_rotation;
    if (pitch < -0x1800) {
        pitch = -0x1800;
    }
    if (pitch > 0x3000) {
        pitch = 0x3000;
    }
    yaw = racer->unk1C6 - obj->trans.rotation.y_rotation;
    if (yaw < -0x1000) {
        yaw = -0x1000;
    }
    if (yaw > 0x1000) {
        yaw = 0x1000;
    }
    for (i = 0; i < updateRate; i++) {
        racer->unk1D0 += (pitch - racer->unk1D0) >> 2;
        racer->unk1CE += (yaw - racer->unk1CE) >> 2;
    }
    if (racer->unk1F5 > 0) {
        pitch = racer->unk1DA;
        yaw = racer->unk1D8;
        racer->unk1F5 -= updateRate;
    } else {
        pitch = 0;
        yaw = 0;
    }
    /* each clamp on one line (IDO schedules by source line) */
    if (pitch < -14563.553f) { pitch = -0x38E3; } if (pitch > 14563.553f) { pitch = 0x38E3; }
    if (yaw < -3640.8882f) { yaw = -0xE38; } if (yaw > 3640.8882f) { yaw = 0xE38; }
    for (i = 0; i < updateRate; i++) {
        racer->unk1DE += (pitch - racer->unk1DE) >> 4;
        racer->unk1DC += (yaw - racer->unk1DC) >> 4;
    }
    if (racer->unk1F4 != 0) {
        pitch = racer->unk1D0;
        if (racer->unk1F6 != 0) {
            pitch += (racer->unk1F7 * func_8004966C(racer->unk1F6 << 12)) >> 8;
        }
        m017_head_turn_commands(racer->unk1DE, racer->unk1DC);
        m017_body_turn_commands(racer, -obj->trans.rotation.z_rotation, pitch, racer->unk1CE);
    }
}

/* State 4: swimming (module m017, 0x05930). */
static void m017_state_swimming(Object *obj, Racer *racer, f32 speed, s16 angle, f32 updateRate) {
    s32 roll;
    f32 x;
    s32 i;
    s16 oldAngle;
    s32 pad;
    f32 v;
    f32 depth;
    f32 scale;
    f32 rate;
    f32 *turnTable;
    f32 *speedTable;

    if (racer->character == 6) {
        depth = 8.0f;
        scale = 0.1f;
        rate = 0.03f;
        turnTable = D_m017_06778;
        speedTable = D_m017_06798;
        speed *= 1.4f;
    } else {
        racer->flags.byte[1] &= ~0xF;
        depth = 24.0f;
        scale = 0.037037037f;
        rate = 0.0175f;
        turnTable = D_m017_06738;
        speedTable = D_m017_06758;
    }
    if (racer->unk2 == 0 ||
        (racer->unk60 < depth && ((racer->pose->unk5 & racer->unk532) || obj->velocity.y > 5.0f))) {
        racer->unk57A = 0;
        racer->unk57C = obj->trans.y_position;
        racer->state = 3;
        racer->unk58E = 0;
        racer->unk594 = 0.0f;
    }
    player_turn_limit_update(obj, racer, &speed, angle, 0x5000, 0x6800, 5.0f, 3.0f);
    m017_side_move(obj, racer, updateRate);
    if (D_800A18B0->unkC & gPlayerButtonsPressed) {
        racer->unk57A = 0;
        racer->unk57C = obj->trans.y_position;
        obj->velocity.y += 12.0f;
        if (obj->velocity.y > 12.0f) {
            obj->velocity.y = 12.0f;
        }
        if (racer->character == 6) {
            m017_anim_start(obj, racer, 0x18, 0);
        } else {
            m017_anim_start(obj, racer, 5, 0);
        }
        player_voice_play(obj, 0);
    } else {
        obj->velocity.y = func_80049BEC(0.915f, updateRate) * obj->velocity.y;
    }
    if (racer->unk569 == 0) {
        speed = -speed;
    } else {
        angle += 0x8000;
    }
    if (racer->state == 4) {
        racer->unk19E = 1;
        racer->unk594 = racer->unk60 * scale;
        if (racer->unk594 > 1.5f) {
            racer->unk594 = 1.5f;
        }
    }
    x = racer->unk4;
    if (x < 0.0f) {
        x = -x;
    }
    i = x;
    if (i > 6) {
        i = 6;
    }
    v = turnTable[i] + (x - i) * (turnTable[i + 1] - turnTable[i]);
    oldAngle = racer->unk11C;
    racer->unk11C = angle_lerp(racer->unk11C, angle, 1.0f - func_80049BEC(1.0f - v, updateRate));
    racer->unk4 = (1.0f - func_80049BEC(1.0f - rate, updateRate)) * (speed - racer->unk4) + racer->unk4;
    x = racer->unk4;
    if (x < 0.0f) {
        x = -x;
    }
    i = x;
    if (i > 6) {
        i = 6;
    }
    v = (x - i) * (speedTable[i + 1] - speedTable[i]) + speedTable[i];
    racer->unk128 = angle_lerp(racer->unk128, racer->unk11C, 1.0f - func_80049BEC(1.0f - v, updateRate));
    oldAngle = racer->unk11C - oldAngle;
    x = racer->unk4;
    if (x < 0.0f) {
        x = -x;
    }
    roll = oldAngle * 1.5f * x;
    if (roll < -0x1000) {
        roll = -0x1000;
    }
    if (roll > 0x1000) {
        roll = 0x1000;
    }
    racer->unk12C = angle_lerp(racer->unk12C, roll, 1.0f - func_80049BEC(0.925f, updateRate));
    *D_m017_069C4 = 4;
    D_m017_069C4++;
    *D_m017_069C4 = racer->unk12C;
    D_m017_069C4++;
}

/* State 10: dead (module m017, 0x05F08). */
static void m017_state_dead(Object *obj, Racer *racer, f32 speed, f32 angle, f32 updateRate) {
    f32 damp;
    Vec3f *p;
    Object *spawned;
    M017SpawnEntry entry;
    s32 pad;
    s32 idx;
    M017ModelInst *inst;
    M017Model *model;

    if (D_800A4FD0 == 1) {
        func_80048518(10);
    }
    INTERACT(obj)->hitPoints = 0;
    damp = func_80049BEC(0.85f, updateRate);
    racer->unk4 *= damp;
    if (-0.1f < racer->unk4 && racer->unk4 < 0.1f) {
        racer->unk4 = 0.0f;
    }
    racer->unk10 *= damp;
    if (-0.1f < racer->unk10 && racer->unk10 < 0.1f) {
        racer->unk10 = 0.0f;
    }
    racer->flags.byte[1] &= ~0xF;
    if (racer->unk2 == 0) {
        racer->unk594 *= damp;
    } else {
        racer->unk594 = 0.875f;
        obj->velocity.y *= func_80049BEC(0.8f, updateRate);
        if (racer->unk18A < 0xF0) {
            racer->unk18A++;
        }
        if (racer->unk18B <= (s32) updateRate) {
            inst = MODEL_INST(obj, obj->modelIndex);
            model = inst->model;
            idx = func_80048E2C(0, model->unk2F - 1);
            p = &inst->vertices[idx];
            if (p->y < racer->unk5C) {
                entry.objectID = 0xBA;
                entry.size = 0x14;
                entry.unk3 = 0;
                entry.x = p->x;
                entry.y = p->y;
                entry.z = p->z;
                entry.angle = func_80048E2C(-0x8000, 0x7FFF);
                entry.unkC = func_80048E2C(0, 0x23) * 0.01f;
                entry.unk10 = racer->unk5C;
                spawned = func_80005F14(&entry, 1);
                if (spawned != NULL) {
                    spawned->level_entry = NULL;
                }
            }
            racer->unk18B = racer->unk18A >> 2;
        } else {
            racer->unk18B -= (s32) updateRate;
        }
    }
    racer->unk19C = 0;
    if (obj->unk28 == 1.0f) {
        player_restart_on_press(obj, racer);
    }
}


/* (.rodata: C, and the assembly functions' own from ro/) */
