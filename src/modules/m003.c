/*
 * Runlink module 3: the enemy troops' shared behaviour. It keeps the troop
 * member being processed (and its troop's home object) in module state, moves
 * members between way points (module 154's graph), keeps the level's regions,
 * and handles hits, deaths and missions. Most of it is still in assembly.
 * Family: enemy behaviours (docs/runlink.md, "Module families").
 */
#include "module.h"

/* What a troop member keeps in obj->unk68 */
typedef struct M003Member {
    /* 0x00 */ u32 pad0_0 : 1;
    /* 0x00 */ u32 onFire : 1;
    /* 0x00 */ u32 unk0_29 : 1;
    /* 0x00 */ u32 unk0_28 : 1; /* (0D360) */
    /* 0x00 */ u32 pad0_27 : 1;
    /* 0x00 */ u32 unk0_26 : 1; /* (0B70C) */
    /* 0x00 */ u32 unk0_25 : 1; /* (0E3CC: not moved) */
    /* 0x00 */ u32 unk0_24 : 1; /* it has joined its troop (0D360) */
    /* 0x00 */ u32 unk0_23 : 1; /* (06D28: set with unk0_18 when it is placed mirrored) */
    /* 0x00 */ u32 unk0_22 : 1; /* (0B040: it heads for its shooter) */
    /* 0x00 */ u32 unk0_21 : 1;
    /* 0x00 */ u32 unk0_20 : 1;
    /* 0x00 */ u32 placed : 1; /* its level entry gave a place (0DF84) */
    /* 0x00 */ u32 unk0_18 : 1; /* (0E9F0: moved by 0E3CC) */
    /* 0x00 */ u32 unk0_17 : 1; /* (0A850: the member moves five times as fast) */
    /* 0x00 */ u32 unk0_16 : 1; /* (10600: kept up while the member's segment flag is set) */
    /* 0x00 */ u32 unk0_15 : 1; /* (14D4C: the troop counts as gone when every member has it) */
    /* 0x00 */ u32 unlinked : 1; /* not in its troop's list */
    /* 0x00 */ u32 wandering : 1; /* it has a wander point (069B0) */
    /* 0x00 */ u32 busy : 1; /* not ready to move on */
    /* 0x00 */ u32 unk0_11 : 1; /* (0B70C) */
    /* 0x00 */ u32 partsSet : 1; /* set when 10160 or 10354 picked a part (bit 10) */
    /* 0x00 */ u32 unk0_9 : 1; /* cleared when its troop's leader goes */
    /* 0x00 */ u32 unk0_8 : 1;
    /* 0x00 */ u32 unk0_7 : 1; /* (00384) */
    /* 0x00 */ u32 pad0_6 : 1;
    /* 0x00 */ u32 unk0_5 : 1; /* (10600: its z rotation is kept) */
    /* 0x00 */ u32 unk0_4 : 1;
    /* 0x00 */ u32 headless : 1;
    /* 0x00 */ u32 unk0_2 : 1; /* (0B040) */
    /* 0x00 */ u32 unk0_1 : 1;
    /* 0x00 */ u32 unk0_0 : 1;
    /* 0x04 */ u16 unk4;
    /* 0x06 */ u8 unk6_7 : 1;
    /* 0x06 */ u8 turning : 1; /* unk10 holds a turn */
    /* 0x06 */ u8 unk6_5 : 1;
    /* 0x06 */ u8 unk6_4 : 1;
    /* 0x06 */ u8 partLost : 1; /* it has lost a body part */
    /* 0x06 */ u8 unk6_2 : 1; /* set while it burns or is shocked (058A4) */
    /* 0x06 */ u8 unk6_0 : 2;
    /* 0x07 */ s8 group; /* < 0: not active */
    /* 0x08 */ u8 flags8; /* bit flags, read as the word M003Flags8 */
    /* 0x09 */ u8 unk9;
    /* 0x0A */ u8 unkA;
    /* 0x0B */ u8 mission;
    /* 0x0C */ s16 unkC; /* turned by the way it faces (0BBC4), kept within 0x6978 */
    /* 0x0E */ s16 unkE; /* how fast unkC turns (10600) */
    /* 0x10 */ s16 unk10;
    /* 0x12 */ u8 pad12;
    /* 0x13 */ u8 unk13_4 : 4; /* a countdown (10600) */
    /* 0x13 */ u8 unk13_0 : 4; /* (10600: counted up to 10; read through M003Word10) */
    /* 0x14 */ u8 troop; /* its troop's tag (0DF84) */
    /* 0x15 */ u8 unk15;
    /* 0x16 */ u8 pad16;
    /* 0x17 */ u8 unk17;
    /* 0x18 */ u8 unk18; /* what it last hit (0E3CC) */
    /* 0x19 */ u8 animSet;
    /* 0x1A */ u8 unk1A;
    /* 0x1B */ u8 unk1B; /* < 5: heading for a way point */
    /* 0x1C */ s16 unk1C; /* the way it moves (03CAC) */
    /* 0x1E */ s16 unk1E; /* and how steeply */
    /* 0x20 */ f32 unk20; /* and how fast */
    /* 0x24 */ Object * N64P home;
    /* 0x28 */ Object * N64P next; /* the next member of the troop */
    /* 0x2C */ f32 lastX; /* where it was before its last move (0E9F0) */
    /* 0x30 */ f32 lastY;
    /* 0x34 */ f32 lastZ;
    /* 0x38 */ f32 unk38;
    /* 0x3C */ f32 unk3C;
    /* 0x40 */ f32 unk40;
    /* 0x44 */ s16 unk44; /* how fast a falling body turns (10600) */
    /* 0x46 */ s16 unk46;
    /* 0x48 */ s16 unk48;
    /* 0x4A */ u8 unk4A;
    /* 0x4B */ u8 unk4B;
    /* 0x4C */ s16 unk4C; /* how fast it turns (0A5EC) */
    /* 0x4E */ u16 unk4E;
    /* 0x50 */ u8 node;
    /* 0x51 */ u8 unk51;
    /* 0x52 */ u8 unk52;
    /* 0x53 */ s8 unk53; /* a countdown (00FD0) */
    /* 0x54 */ s8 event; /* the event it heard (sEvents), -1: none */
    /* 0x55 */ u8 unk55;
    /* 0x56 */ s8 unk56;
    /* 0x57 */ u8 unk57; /* from its entry, or its home's unk8C counted up (0DF84) */
    /* 0x58 */ u16 unk58; /* a countdown (10600) */
    /* 0x5A */ u16 lostParts; /* bit per body part */
    /* 0x5C */ u8 pad5C[0x60 - 0x5C];
    /* 0x60 */ f32 unk60; /* the body's animation frame */
    /* 0x64 */ s32 shotBy;
    /* 0x68 */ f32 earPos[3]; /* where it hears events from */
    /* 0x74 */ f32 aim0Pos[3]; /* where its first aiming joint is (0EB40 turns it towards its shooter) */
    /* 0x80 */ f32 aim1Pos[3]; /* and its second */
    /* 0x8C */ s16 aim0Yaw;
    /* 0x8E */ s16 aim0YawSpeed;
    /* 0x90 */ s16 aim0Pitch;
    /* 0x92 */ s16 aim0PitchSpeed;
    /* 0x94 */ s16 aim1Yaw;
    /* 0x96 */ s16 aim1YawSpeed;
    /* 0x98 */ s16 aim1Pitch;
    /* 0x9A */ s16 aim1PitchSpeed;
    /* 0x9C */ s16 unk9C;
    /* 0x9E */ u8 pad9E[0xA0 - 0x9E];
    /* 0xA0 */ u16 unkA0; /* body parts hit (kind 15) */
    /* 0xA2 */ u16 unkA2; /* body parts hit (other kinds) */
    /* 0xA4 */ u16 unkA4; /* body parts hit (10600) */
    /* 0xA6 */ s16 unkA6;
    /* 0xA8 */ Object * N64P unkA8;
    /* 0xAC */ Object * N64P unkAC; /* freed when body 0x20 starts an animation (04968) */
    /* 0xB0 */ struct M003Flags4 * N64P unkB0;
    /* 0xB4 */ Object * N64P follower; /* an object kept at the member's place (0E9F0) */
    /* 0xB8 */ s32 thud; /* the landing sound's handle (0E3CC) */
    /* 0xBC */ s32 sound; /* the burning sound's handle */
    /* 0xC0 */ s32 light; /* the fire's light */
    /* 0xC4 */ s32 unkC4; /* (01764) */
    /* 0xC8 */ Object * N64P spark; /* the electric spark on the member */
} M003Member;

/* The member's word at 0x8 as bit fields.
   Port: IDO lays bit-fields out from the top bit, host compilers from the low bit, and 01764 and 10600 also test
   the byte `flags8` with masks (`&= ~4` clears shocked, `& 3` reads unk24). So a host build (PORT_HOST) declares
   the fields of byte 8 in reverse, which puts each at IDO's bit; under IDO it is the original declaration (the
   ROM is unchanged). */
#ifdef PORT_HOST
typedef struct M003Flags8 {
    u8 unk24 : 2;
    u32 shocked : 1;
    u32 unk27 : 1;
    u8 unk28 : 4;
    u32 rest : 24;
} M003Flags8;
#else
typedef struct M003Flags8 {
    u8 unk28 : 4; /* (0C324; a u8 field: `++unk28 >= 6` in 10600 compares signed, as the ROM does) */
    u32 unk27 : 1;
    u32 shocked : 1;
    u8 unk24 : 2; /* (a u8 field: 10600 reads it with lbu and masks its new value once, as the ROM does) */
    u32 rest : 24;
} M003Flags8;
#endif
#define FLAGS8(m) ((M003Flags8 *) &(m)->flags8)

/* The member's word at 0x4 as bit fields (also the word at its unkB0).
   Port: its last byte is the member's group byte, which a host build declares in IDO's bit order (M003Group,
   below); so a host build (PORT_HOST) declares that byte's fields here in reverse too, and the rest as before
   (host compilers fill each unit from the low bit, which keeps every other field in its byte, mirrored within it,
   as the other bit-field views of these bytes see it). Under IDO it is the original declaration (the ROM is
   unchanged). */
#ifdef PORT_HOST
typedef struct M003Flags4 {
    u32 pad20 : 12;
    u32 landed : 3;
    u32 unk16 : 1;
    u32 pad15 : 1;
    u32 unk14 : 1;
    u32 pad13 : 1;
    u32 unk12 : 1;
    u32 pad7 : 4;
    u32 unk0 : 1; /* the group byte from here, in IDO's bit order (M003Group's fireproof) */
    u32 pad1 : 1;
    u32 unk2 : 1; /* (M003Group's aiming) */
    u32 unk3 : 1;
    u32 unk4 : 1;
    u32 unk5 : 1;
    u32 unk6 : 1;
    u32 pad7b : 1;
} M003Flags4;
#else
typedef struct M003Flags4 {
    u32 pad20 : 12;
    u32 landed : 3; /* 7 once it has hit the ground (0E3CC: the thud plays while 0) */
    u32 unk16 : 1;  /* bit 0 of unk4: set on every member of the troop once one sees its target (0C324) */
    u32 pad15 : 1;
    u32 unk14 : 1; /* (10600: the member keeps its turn) */
    u32 pad13 : 1;
    u32 unk12 : 1; /* (00384: it picks places near its last one) */
    u32 pad7 : 5;
    u32 unk6 : 1;
    u32 unk5 : 1;
    u32 unk4 : 1;
    u32 unk3 : 1;
    u32 unk2 : 1;
    u32 pad1 : 1;
    u32 unk0 : 1; /* (10600) */
} M003Flags4;
#endif
#define FLAGS4(m) ((M003Flags4 *) &(m)->unk4)

/* Bit 0 of the member's halfword at 0x4 (FLAGS4's unk16, module 140's `seen`): its troop has seen the target.
   Port: the bit-field views of these bytes give the same bits on the host too (host compilers fill each unit from
   the low bit, so a field stays in its byte, mirrored within it), but a mask on the halfword does not. So a host
   build (PORT_HOST) reads the bit-field; under IDO it is the original spelling (the ROM is unchanged). */
#ifdef PORT_HOST
#define MEMBER_SEEN(m) (FLAGS4(m)->unk16)
#else
#define MEMBER_SEEN(m) ((m)->unk4 & 1)
#endif

/* The member's group byte as bit fields.
   Port: IDO lays bit-fields out from the top bit, host compilers from the low bit, and `inactive` must be the sign
   bit that 05450 tests (`group < 0`). Declared in the IDO order on a host build, `fireproof` landed on the sign bit:
   members of a body that does not burn were never updated (they hung where they were spawned). So a host build
   (PORT_HOST) declares the fields in reverse, which puts each at IDO's bit; under IDO it is the original
   declaration (the ROM is unchanged). */
#ifdef PORT_HOST
typedef struct M003Group {
    u8 fireproof : 1;
    u8 rest : 1;
    u8 aiming : 1;
    u8 aim1InRange : 1;
    u8 aim0InRange : 1;
    u8 aim1On : 1;
    u8 aim0On : 1;
    u8 inactive : 1;
} M003Group;
#else
typedef struct M003Group {
    u8 inactive : 1; /* the sign bit of `group` */
    u8 aim0On : 1;     /* its first aiming joint points at its shooter (0EB40) */
    u8 aim1On : 1;     /* and its second */
    u8 aim0InRange : 1; /* its shooter is within the first joint's yaw limits */
    u8 aim1InRange : 1;
    u8 aiming : 1;      /* its animation aims (M003Anim aim != 0) */
    u8 rest : 1;
    u8 fireproof : 1; /* its body does not burn (0D360) */
} M003Group;
#endif

/* The body's word at 0x24 as bit fields.
   Port: under IDO (bit-fields from the top bit) unk11, unk10 and unk9 are bits 3, 2 and 1 of byte 0x26, unk5 and
   fireproof bits 5 and 4 of byte 0x27. The port keeps those two bytes in N64 order and the s16 at 0x24 in host
   order (port/platform/assets.c, asset type 0x3E; module 154's KIND_CAN_OPEN reads unk9 the same way), so on a host
   build (PORT_HOST) the fields are declared where those bits land in the host's little-endian word: the s16, then
   byte 0x26 from its low bit, then byte 0x27. Under IDO it is the original declaration (the ROM is unchanged). */
#ifdef PORT_HOST
typedef struct M003BodyFlags {
    u32 pad0 : 16; /* the s16 at 0x24 */
    u32 pad16 : 1;
    u32 unk9 : 1;
    u32 unk10 : 1;
    u32 unk11 : 1;
    u32 pad20 : 4;
    u32 rest : 4;
    u32 fireproof : 1;
    u32 unk5 : 1;
    u32 pad30 : 2;
} M003BodyFlags;
#else
typedef struct M003BodyFlags {
    u32 pad20 : 20;
    u32 unk11 : 1;
    u32 unk10 : 1; /* (0B70C) */
    u32 unk9 : 1; /* (10600) */
    u32 pad6 : 3;
    u32 unk5 : 1; /* animations 0x16-0x1F may not replace each other */
    u32 fireproof : 1;
    u32 rest : 4;
} M003BodyFlags;
#endif

/* What a troop's home object keeps in obj->unk68 */
typedef struct M003Home {
    /* 0x00 */ u8 unk0;
    /* 0x01 */ u8 count; /* members */
    /* 0x02 */ u8 unk2; /* its members' size, in hundredths (0D360) */
    /* 0x03 */ u8 unk3;
    /* 0x04 */ u8 pad4[0xC - 0x4];
    /* 0x0C */ u8 unkC; /* (0C324: against the sum of two random 0-50s) */
    /* 0x0D */ u8 unkD;
    /* 0x0E */ u8 padE;
    /* 0x0F */ u8 unkF; /* how widely its members' shots spread, in 16s (07E88) */
    /* 0x10 */ s8 offset[3];
    /* 0x13 */ u8 unk13; /* how far it looks round (028D4), in 16s */
    /* 0x14 */ u8 unk14; /* and up and down, in 8s */
    /* 0x15 */ s8 zone[3];    /* the centre of the box a target must be in (148C0), in 16s from the home */
    /* 0x18 */ u8 zoneRadius; /* its radius */
    /* 0x19 */ u8 zoneHeight; /* and half its height */
    /* 0x1A */ u16 kind2 : 4;
    /* 0x1A */ u16 moveKind : 4; /* 4, 5: members start facing their way (0D360) */
    /* 0x1B */ s16 unk1B : 8; /* the way its members are thrown, in 256ths of a turn (0D810) */
    /* 0x1C */ s8 unk1C;     /* and how steeply */
    /* 0x1D */ s8 unk1D;     /* and how fast (0: they are not thrown) */
    /* 0x1E */ u8 spacing; /* how many trail steps apart its members follow the leader (0237C) */
    /* 0x1F */ u8 unk1F; /* how far its members see, in 64s (0C324) */
    /* 0x20 */ u8 unk20; /* and how far they see round, in half degrees */
    /* 0x21 */ u8 unk21; /* how loud an event its members notice must be */
    /* 0x22 */ u8 unk22; /* how far its members see an event of kind bit 1, in 16s (062A0) */
    /* 0x23 */ u8 unk23; /* and how far round, in half degrees */
    /* 0x24 */ s8 maxSpeed; /* its members' (0AD38) */
    /* 0x25 */ s8 minSpeed;
    /* 0x26 */ u8 speed; /* its members' walking speed (0BA20, 0BAD4) */
    /* 0x27 */ u8 unk27; /* given to its members' shots, plus 1 or 10 (07E88) */
    /* 0x28 */ u16 flags; /* 0x2000: its members may touch */
    /* 0x2A */ s16 unk2A; /* how fast the troop's members burn (01764) */
    /* 0x2C */ u16 kind;
    /* 0x2E */ s16 unk2E; /* a countdown */
    /* 0x30 */ u8 unk30;
    /* 0x31 */ u8 unk31; /* 1: its members follow the leader's trail (0237C) */
    /* 0x32 */ u8 unk32; /* its state (0B50C) */
    /* 0x33 */ u8 unk33;
    /* 0x34 */ u8 unk34; /* the low two bits pick module 6's members' animations (04968) */
    /* 0x35 */ u8 unk35; /* set while a way-point command runs (01C58) */
    /* 0x36 */ u8 trailPos; /* the trail entry the leader writes next (0237C) */
    /* 0x37 */ u8 pad37[0x3C - 0x37];
    /* 0x3C */ s16 unk3C;
    /* 0x3E */ s16 unk3E;
    /* 0x40 */ s16 unk40;
    /* 0x42 */ s16 unk42;
    /* 0x44 */ s16 unk44;
    /* 0x46 */ u8 pad46[0x48 - 0x46];
    /* 0x48 */ f32 x;
    /* 0x4C */ f32 y;
    /* 0x50 */ f32 z;
    /* 0x54 */ Object * N64P leader;
    /* 0x58 */ Object * N64P first; /* the troop's first member */
    /* 0x5C */ u8 pad5C[0x60 - 0x5C];
    /* 0x60 */ u8 unk60;
    /* 0x61 */ u8 unk61;
    /* 0x62 */ u8 unk62; /* its placed members' model (0D360) */
    /* 0x63 */ u8 arrived; /* members in place */
    /* 0x64 */ u8 unk64;
    /* 0x65 */ s8 event; /* the event its members face in state 0x21 (sEvents) */
    /* 0x66 */ s16 unk66; /* where the troop moves from towards unk40-44 (14D4C), 0, 0: it jumps there */
    /* 0x68 */ s16 unk68;
    /* 0x6A */ s16 unk6A;
    /* 0x6C */ f32 unk6C; /* how far it has got, 0 to 1 */
    /* 0x70 */ f32 unk70; /* and how far it gets each frame */
    /* 0x74 */ u8 unk74; /* the last way point with flag 2 it reached (03AA8) */
    /* 0x75 */ u8 unk75;
    /* 0x76 */ u8 unk76; /* how much the throw varies (0D810) */
    /* 0x77 */ u8 unk77; /* its D_800FEA18 slot, 0xFF: none */
    /* 0x78 */ s8 group; /* its path group, 0 to 31 (061FC) */
    /* 0x79 */ u8 unk79; /* the node count of its group's path last seen (021C8), 0-3 */
    /* 0x7A */ s8 unk7A; /* the zone module 139 tests (148C0) */
    /* 0x7B */ u8 unk7B;
    /* 0x7C */ f32 unk7C; /* the nearest sounding member's distance last frame (1398C) */
    /* 0x80 */ f32 unk80; /* the sound's pitch ratio */
    /* 0x84 */ s32 sound; /* the troop's positioned sound, 0: none */
    /* 0x88 */ u8 pad88[0x8C - 0x88];
    /* 0x8C */ s32 unk8C; /* a game flag, counted up (14694) */
    /* 0x90 */ u8 unk90;
    /* 0x91 */ u8 unk91; /* bit 0: members blame the closest player */
    /* 0x92 */ u16 unk92; /* 0 or how far from the closest player its members give up (10600) */
} M003Home;

/* A way point (module 154's graph) */
typedef struct M003Node {
    /* 0x00 */ f32 x;
    /* 0x04 */ f32 y;
    /* 0x08 */ f32 z;
    /* 0x0C */ u8 padC[0x10 - 0xC];
    /* 0x10 */ Object * N64P obj; /* the object spawned there for it */
    /* 0x14 */ u8 pad14[0x16 - 0x14];
    /* 0x16 */ u8 unk16;
    /* 0x17 */ u8 kind : 2; /* the kind of object spawned for it */
    /* 0x17 */ u8 unk17 : 6;
    /* 0x18 */ u8 cmd; /* what a member does there (module 154) */
    /* 0x19 */ u8 unk19; /* how near the troop's first member counts as there (0322C) */
    /* 0x1A */ u8 unk1A;
    /* 0x1B */ u8 unk1B;
    /* 0x1C */ u8 unk1C;
    /* 0x1D */ u8 pad1D[0x31 - 0x1D];
    /* 0x31 */ u8 radius; /* how near counts as there (02760) */
    /* 0x32 */ u8 unk32;
    /* 0x33 */ u8 unk33;
} M003Node;

/* A corner of a region */
typedef struct M003Point {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 z;
} M003Point;

/* A region of the level (size 0x2C) */
typedef struct M003Region {
    /* 0x00 */ M003Point * N64P points;
    /* 0x04 */ u32 numEdges;
    /* 0x08 */ s16 minY; /* the lowest and highest corner heights (15ED8) */
    /* 0x0A */ s16 maxY;
    /* 0x0C */ struct M003Region * N64P prev; /* the chain of regions an entry links it into (15ED8) */
    /* 0x10 */ struct M003Region * N64P next;
    /* 0x14 */ u32 flags;
    /* 0x18 */ void * N64P data; /* a tree of lines down to the edge lists */
    /* 0x1C */ void * N64P edges;
    /* 0x20 */ union {
        s16 pos[3]; /* a point in it */
        s32 node;   /* replaced by what func_m003_15BE8 finds there */
    } at;
    /* 0x28 */ u8 unk28;
    /* 0x29 */ u8 unk29;
    /* 0x2A */ u8 unk2A;
    /* 0x2B */ u8 pad2B;
} M003Region;

/* An event the troops react to (size 0x10) */
typedef struct M003Event {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 y;
    /* 0x04 */ s16 z;
    /* 0x06 */ u8 unk6;
    /* 0x07 */ u8 unk7;
    /* 0x08 */ u8 active; /* frames left */
    /* 0x09 */ u8 unk9;
    /* 0x0A */ u8 padA[0xC - 0xA];
    /* 0x0C */ u32 id; /* the low two bits are the kind */
} M003Event;

/* A body part (8 bytes) */
typedef struct M003BodyPart {
    /* 0x00 */ u8 bit;
    /* 0x01 */ u8 part; /* the hit part it stands for */
    /* 0x02 */ u8 kind; /* 2: hitting it kills */
    /* 0x03 */ u8 joint; /* the joint it hangs on (0EB40 hides a lost part's joint) */
    /* 0x04 */ u8 unk4;
    /* 0x05 */ u8 unk5;
    /* 0x06 */ u8 unk6;
    /* 0x07 */ u8 unk7; /* the bit of unkA4 a hit on it sets (10600) */
} M003BodyPart;

/* A member's body description (D_800A38E0, 0x80 bytes each) */
typedef struct M003Body {
    /* 0x00 */ u8 pad0[0x10];
    /* 0x10 */ f32 unk10; /* a distance (0AF34, 0AFC4) */
    /* 0x14 */ f32 unk14; /* within it the troop's state picks the heading (0B040) */
    /* 0x18 */ f32 unk18; /* how much a change of speed tilts its members (10600) */
    /* 0x1C */ f32 unk1C; /* and the most it counts */
    /* 0x20 */ f32 unk20; /* the tilt's scale */
    /* 0x24 */ s16 unk24; /* a height */
    /* 0x26 */ u8 pad26;
    /* 0x27 */ u8 bounce : 1; /* its members bounce off the level (0E3CC) */
    /* 0x27 */ u8 pad27 : 7;
    /* 0x28 */ u8 turnStep; /* how much faster or slower its members turn each step (0A5EC) */
    /* 0x29 */ u8 numParts;
    /* 0x2A */ u8 unk2A; /* how its dead members fall (10600) */
    /* 0x2B */ u8 unk2B; /* 5: does not burn */
    /* 0x2C */ u8 unk2C; /* 1: its thrown members start level (0D810) */
    /* 0x2D */ u8 headPart; /* 0x1F: none */
    /* 0x2E */ u8 pad2E;
    /* 0x2F */ u8 hitPart; /* the body part the last hit took off, 7: none */
    /* 0x30 */ u8 pad30[0x34 - 0x30];
    /* 0x34 */ u8 turns[3]; /* 0, 0, 0: it turns straight to face an event (00D44) */
    /* 0x37 */ u8 turnWeights[3]; /* how much of the member's turn each of turns' joints takes (0EB40) */
    /* 0x3A */ u8 aim0Joint; /* the first joint that aims at the member's shooter, 0: none (0EB40) */
    /* 0x3B */ u8 aim0YawMax; /* its yaw limits, in 128ths */
    /* 0x3C */ u8 aim0YawMin;
    /* 0x3D */ u8 aim1Joint; /* the second */
    /* 0x3E */ u8 aim1YawMax;
    /* 0x3F */ u8 aim1YawMin;
    /* 0x40 */ M003BodyPart parts[8];
} M003Body;

/* Port: bounce is the top bit of byte 0x27 under IDO (bit-fields from the top bit); host compilers take the low
   bit. The port keeps bytes 0x26 and 0x27 of these descriptions in N64 order (port/platform/assets.c, asset
   type 0x3E), so on a host build (PORT_HOST) the macro reads bit 7 of the byte; under IDO it is the original
   spelling (the ROM is unchanged). */
#ifdef PORT_HOST
#define BODY_BOUNCE(b) ((((u8 *) (b))[0x27] >> 7) & 1)
#else
#define BODY_BOUNCE(b) ((b)->bounce)
#endif

/* What a member's interactObj points at */
typedef struct M003Interact {
    /* 0x00 */ u8 pad0[0x6];
    /* 0x06 */ s16 hitPoints;
    /* 0x08 */ u32 pad8_0 : 2;
    /* 0x08 */ u32 unk8_29 : 1; /* (04968: picks other animations) */
    /* 0x08 */ u32 unk8_3 : 1;
    /* 0x08 */ u32 sound : 4;
    /* 0x08 */ u32 pad8_1 : 24;
    /* 0x0C */ f32 centre[3];
    /* 0x18 */ f32 pos[3]; /* where it was hit */
    /* 0x24 */ f32 radius;
    /* 0x28 */ f32 height;
    /* 0x2C */ u8 pad2C[0x31 - 0x2C];
    /* 0x31 */ u8 part;
    /* 0x32 */ u8 pad32[0x3C - 0x32];
    /* 0x3C */ Object * N64P hitBy;
} M003Interact;

extern M003Node * N64P D_800FEA9C; /* the way points */
extern u8 * N64P D_800A38E0;       /* the body descriptions */
extern s32 D_800FE9FC;
extern s32 D_800FE9B0;
extern f32 func_80097140(f32 x); /* sqrtf */
extern s32 troop_slot_get(s32 kind);
extern s32 obj_find_nearest_in_category(f32 x, f32 y, f32 z, u8 arg3);
extern void func_800492DC(Object *obj, Vec3f *v); /* turns v by the object's rotation */
extern s32 troop_find_member(s16 arg0, s16 arg1);
extern void stats_kill_add(s32 sound);
extern void troop_spawn_context_set(Object *obj, Object *home);
extern void func_m154_017E8(Object *home);
static s32 troop_player_nearest(f32 x, f32 y, f32 z);
extern f32 point_distance_squared(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2);
extern void func_m003_0DF84(); /* (Object *obj, void *entry); one C caller passes nothing */
extern void func_m003_15ED8(s32 arg0, s32 arg1);
extern void func_m003_16530(void);
extern void *troop_list_get(s32 *count);
extern void func_8004AA80(void *data); /* DKR mempool_free */
extern s32 func_m003_16F44(f32 x, f32 z, M003Region *region);
/* Where a segment leaves a region */
typedef struct M003Crossing {
    /* 0x00 */ s16 x;
    /* 0x02 */ s16 z;
    /* 0x04 */ u8 point;  /* 0xFF: none */
    /* 0x05 */ u8 unk5;
    /* 0x06 */ u8 unk6;
    /* 0x07 */ u8 region;
    /* 0x08 */ u8 atPoint; /* it crosses at the point itself */
} M003Crossing;

extern s32 func_m003_175E8(f32 x1, f32 z1, f32 x2, f32 z2, M003Region *region, M003Crossing *out, s32 point,
                           u8 regionIndex);
extern s32 func_m003_04260(s32 mission, s32 kind, u8 arg2, u8 arg3, u8 arg4);
extern Object **func_80005E98(s32 *first, s32 *count);
extern void * N64P D_800FE9A4;
extern void * N64P D_800FEA18[16];
extern s32 D_800FEA00;
extern s32 D_800FEA04;
extern s32 func_80049C84(f32 x, f32 z); /* the angle of a direction */
extern s32 func_80049D80(s32 a, s32 b); /* the difference of two angles */
extern s32 troop_member_waypoint_set(u8 arg0);
extern u8 func_m154_00DFC(u8 arg0, u8 arg1, u8 arg2);
extern void func_m155_02BB0(Object *home);
s32 func_m003_04D08(s32 kind, s32 anim1, s32 anim2, s32 anim3);
extern s32 func_m003_04F88(s32 arg0, f32 arg1);
void func_m003_06D28(Object *home, s32 index, f32 *x, f32 *y, f32 *z);
extern s32 func_m003_0C324(); /* (Object *obj); 0CF40 calls it with no argument */
extern s32 func_m003_15BE8(f32 x, f32 y, f32 z);
extern u8 func_m154_00130(f32 x, f32 y, f32 z, s32 arg3); /* the way point nearest a point */
extern void anim_paths_find_near(f32 x, f32 y, f32 z, s16 *a, s16 *b);
extern s32 func_8004966C(s16 angle); /* sine */
extern s32 func_80049668(s16 angle); /* cosine */
extern s32 troop_find_by_tag(s16 arg0);
extern s32 objflag_get(s32 arg0);
extern Object *func_80005F14(void *entry, s32 arg1);
extern void region_mark_set(s32 arg0, s32 arg1);
extern void obj_spawn_bonus(f32 x, f32 y, f32 z, u8 arg3);
extern void spawn_object_from_list(s16 arg0, s16 x, s16 y, s16 z, s32 arg4, s32 arg5);
extern s32 D_800FE9F8;
extern void func_m014_019E4(void);
extern void func_m003_07E88(s32 arg0, s32 arg1, s16 arg2);
extern void func_m003_09A14(Object *obj);
static s32 troop_anim_start(s32 index, s32 anim, s32 adjust);
static s32 troop_anim_pick(s32 anim, s32 arg1);

/* An animation entry (8 bytes).
   Port: the entries are the module's .data (still assembly), which the port loads with the word at 4 as a u32
   (port/tools/stage2.py MODULE_REGION_WIDTHS). IDO lays its bit-fields out from the top bit, host compilers from
   the low bit, so a host build (PORT_HOST) declares them in reverse, which puts each at IDO's bit of that word;
   under IDO it is the original declaration (the ROM is unchanged). */
#ifdef PORT_HOST
typedef struct M003Anim {
    /* 0x00 */ s16 unk0;
    /* 0x02 */ u8 anim;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ u32 pad4_0 : 9;
    /* 0x04 */ u32 aim : 2;
    /* 0x04 */ u32 unk4_11 : 4;
    /* 0x04 */ u32 parts : 7;
    /* 0x04 */ u32 unk4_22 : 3;
    /* 0x04 */ u32 unk4_25 : 1;
    /* 0x04 */ u32 pad4_5 : 1;
    /* 0x04 */ u32 weight : 5;
} M003Anim;
#else
typedef struct M003Anim {
    /* 0x00 */ s16 unk0; /* the first entry's: the animation speed, in some unit (044B4) */
    /* 0x02 */ u8 anim;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ u32 weight : 5; /* how likely 04614 picks it */
    /* 0x04 */ u32 pad4_5 : 1;
    /* 0x04 */ u32 unk4_25 : 1; /* turn on the spot when it need not get anywhere (0A5EC) */
    /* 0x04 */ u32 unk4_22 : 3; /* 3: the member loses a body part as it starts (04968), 4: one time in three */
    /* 0x04 */ u32 parts : 7; /* its row of rl_m003_17A10, 0x7F: none (09680) */
    /* 0x04 */ u32 unk4_11 : 4;
    /* 0x04 */ u32 aim : 2; /* bit 0: the body's first aiming joint aims, bit 1: its second (0EB40) */
    /* 0x04 */ u32 pad4_0 : 9;
} M003Anim;
#endif

/* Parts of the module's .data (still assembly), by module offset */
extern M003Anim rl_m003_17DB8[]; /* the animation entries */
extern u16 rl_m003_19278[];      /* per body: its first animation entry (and a second u16) */
extern s32 rl_m003_197F8;        /* the next event slot to reuse */
extern u16 rl_m003_197D4[];      /* per animation kind: a bit per kind it may follow */

/* The module's .data (still assembly) */
extern u8 rl_m003_17A10[];
extern void * N64P rl_m003_19428;
#define sRegionData rl_m003_19428
extern M003Region * N64P rl_m003_1942C;
#define sRegions rl_m003_1942C

/* A node of an animation path (0x2C bytes; 76C20.c's AnimNode) */
typedef struct M003PathNode {
    /* 0x00 */ s16 rot[3];
    /* 0x06 */ u8 unk6;
    /* 0x07 */ u8 unk7;
    /* 0x08 */ f32 scale;
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ s16 unk18[3];
    /* 0x1E */ u8 junction; /* 0: none; else the id of the junction object that picks the way on */
    /* 0x1F */ u8 pad1F;
    /* 0x20 */ f32 unk20;
    /* 0x24 */ struct M003PathNode * N64P prev;
    /* 0x28 */ struct M003PathNode * N64P next;
} M003PathNode;

/* The module's .bss (the assembly functions reach it by offset) */
static s32 sPointCount; /* all the regions' corners (15ED8) */
static s32 sRegionCount;
static u8 sBss8[0x2];
static u8 sBssA; /* 10 or more: memory is low */
static u8 sAlertKind;
static u8 sAlert;
static f32 sBss10;              /* the speed for the member's next step (0BA20, 0BAD4) */
static f32 sBss14; /* a point the kind 0x112 troops head for (0B040) */
static f32 sBss18;              /* the height the member steps towards (0A9E8, 0B468) */
static f32 sBss1C;
static s32 sHitPart;            /* the body part a hit took off (10600; read by 142F0) */
static s32 sHitCount;           /* and how many pieces it throws */
static u8 sBss28[0xA8 - 0x28]; /* (IDO aligns arrays to 8) */
static f32 sUpdateRate;        /* this frame's, as a float */
static Object *sObj;            /* the member being processed */
static M003Member *sMember;     /* its data */
static Object *sHome;           /* its troop's home object */
static M003Home *sHomeData;     /* and that one's data */
static s16 sBodyIndex;
static M003Body *sBody;
static s32 sShotBy;
static s32 sClosestPlayer;
static f32 sBssCC; /* how near the member must get (0AF34, 0AFC4) */
static f32 sBssD0; /* how near a member must be to fire */
static s16 sBssD4; /* the way it should face when there (0AFC4) */
static s16 sBssD6; /* the way it turns towards (0A564) */
static M003Event sEvents[16];
static s32 sChangeArg1;
static s32 sChangeArg0;
static s32 sChangePending;
static s32 sBss1E4;
static Object *sTargets[32];
static s32 sTargetCount;
static M003PathNode sGroupPaths[16 * 4]; /* each path group's path, 4 nodes (01EB8; from 0x26C, IDO aligning it to 8) */
static M003PathNode *sGroupNodes[16]; /* each path group's node (021C8) */
/* The segment-against-region test's state (func_m003_175E8 and the asm 17174) */
static void *sCrossData;   /* the region's tree */
static void *sCrossEdges;  /* and its edges */
static s32 sCrossX1;       /* the segment, in whole units */
static s32 sCrossZ1;
static s32 sCrossX2;
static s32 sCrossZ2;
static s32 sCrossSideA;    /* which side of a node's line each end is on (17174) */
static s32 sCrossSideB;
static f32 sCrossHitX;     /* where the segment crosses that line */
static f32 sCrossHitZ;
static f32 sCrossSlope;    /* the line 170D0 meets: z = slope * x + offset */
static f32 sCrossOffset;
static struct M003Crossing *sCrossOut;
static s32 sCrossX;        /* where it leaves the region */
static s32 sCrossZ;
static s32 sCrossDist;     /* the squared distance to the nearest crossing, -1 (unsigned: the most): none */
static u8 sCrossPoint;     /* the region point it crosses near */
static u8 sCrossRegion;    /* the region on the other side */
static s16 sBssDF2;
static s32 sBssDF4;
static s32 sBssDF8;
static s32 sBssDFC;

s32 func_m003_0D2C0(Object *obj);
void func_m003_10548(Object *obj, s32 shotBy);
void func_m003_0C0A0();
void func_m003_04398(s32 mission, s32 arg1);
s32 func_m003_05450(Object *obj);
void func_m003_09FF0(Object *obj);
f32 func_m003_03E68(f32 x1, f32 z1, f32 x2, f32 z2);
void func_m003_0C038(Object *obj);

/* Where the current member is heading: its way point, or its troop's home */
void func_m003_00000(Object *obj, f32 *x, f32 *y, f32 *z) {
    M003Node *node = &D_800FEA9C[sMember->node];

    if (sMember->unk1B < 5) {
        *x = node->x;
        *y = node->y;
        *z = node->z;
        return;
    }
    *x = ((M003Home *) sMember->home->unk68)->x;
    *y = ((M003Home *) sMember->home->unk68)->y;
    *z = ((M003Home *) sMember->home->unk68)->z;
}

/* Circles the troop's home for a while (once near a point), then heads off */
s32 func_m003_000D0(Object *obj, s16 *angle, f32 x, f32 z) {
    M003Home *home;
    f32 dist;
    s32 turn;

    if (sMember->unk1B == 4) {
        sMember->unk51--;
        if (sMember->unk51 == 0) {
            sMember->unk1B = 7;
        }
        home = sHome->unk68;
        *angle = func_80049C84(home->x - obj->trans.x_position, home->z - obj->trans.z_position);
        if ((sMember->unk51 / 50) & 1) {
            turn = 0x3E80;
        } else {
            turn = -0x3E80;
        }
        *angle += turn;
        return TRUE;
    }
    dist = func_m003_03E68(obj->trans.x_position, obj->trans.z_position, x, z);
    if (sMember->unk1B == 3 && dist < 500.0f) {
        sMember->unk1B = 4;
        sMember->unk51 = 150;
    } else if (sMember->unk1B == 7 && dist < 2000.0f) {
        func_m003_04398(1, 0);
        ((M003Home *) sHome->unk68)->unk33 = 0;
    }
    return FALSE;
}

/* An object's position */
void func_m003_00258(Object *obj, f32 *x, f32 *y, f32 *z) {
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
}

/* Turns to the next way point or, when that is done, ends the mission; keeps the facing */
s32 func_m003_0027C(Object *obj, s32 arg1, s32 arg2, s32 arg3) {
    if (sMember->unk1B == 1) {
        sMember->unk1B = 4;
        sMember->unk4B = 2;
        func_m003_04D08(2, sMember->node, sMember->unk51, sMember->unk52);
    } else if (func_m003_04F88(2, 1.0f)) {
        func_m003_04398(1, 0);
        sMember->unk4B = 0;
    }
    return obj->trans.rotation.y_rotation;
}

/* An object's position; ends the current mission unless it is mission 5 */
void func_m003_00328(Object *obj, f32 *x, f32 *y, f32 *z) {
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    if (sMember->unkA != 5) {
        func_m003_04398(1, 0);
    }
}

extern s32 track_height_at(f32 x, f32 z, f32 *y, s32 flags);
extern void *track_nearest_triangle(f32 x, f32 y, f32 z, f32 *outY, void **outPlane, s32 flags);
extern void track_light_off(s32 light);
extern void func_8002179C(s32 handle);
s32 func_m003_04EC4(s32 arg0, s32 index);

/*
 * The member's flight (a mission handler): it lands when it is over the ground, ending the mission, else it
 * picks a place in the air to head for (the way it heads in *x, *y, *z)
 */
void func_m003_00384(Object *obj, f32 *x, f32 *y, f32 *z) {
    s16 angle;
    f32 groundY;
    f32 nearY;
    f32 px;
    f32 pz;

    groundY = 0.0f;
    nearY = 0.0f;
    sMember->unk0_7 = FALSE;
    sMember->unk0_25 = FALSE;
    sMember->unk0_18 = TRUE;
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    if (sMember->unk1B == 4) {
        sMember->node--;
        if (sMember->node == 0) {
            sMember->unk4B = 0;
            obj->particleEmittersEnabled = 0;
            obj->state[0x17] = 0;
            func_m003_04398(1, 10);
        }
    } else {
        track_height_at(((M003Interact *) obj->interactObj)->centre[0], ((M003Interact *) obj->interactObj)->centre[2],
                        &groundY, 0x2000);
        if (((M003Interact *) obj->interactObj)->centre[1] < groundY ||
            (sMember->unk4B == 9 && func_m003_04F88(9, 1.0f))) {
            sMember->onFire = FALSE;
            obj->particleEmittersEnabled = 0;
            if (sMember->light != 0) {
                track_light_off(sMember->light);
                sMember->light = 0;
            }
            if (sMember->unkC4 != 0) {
                func_8002179C(sMember->unkC4);
                sMember->unkC4 = 0;
            }
            if (sMember->unk4B == 9) {
                sMember->unk1B = 4;
                sMember->node = 25;
                obj->particleEmittersEnabled = 2;
            } else {
                sMember->unk4B = 0;
                func_m003_04398(1, 10);
            }
        } else {
            if (sMember->unkA != 0x33 &&
                ((M003Interact *) obj->interactObj)->centre[1] -
                        ((M003Interact *) obj->interactObj)->height * 0.8f <
                    groundY &&
                sMember->unk3C < ((M003Interact *) obj->interactObj)->height) {
                u16 first = rl_m003_19278[sBodyIndex * 2];
                s32 count = rl_m003_19278[sBodyIndex * 2 + 1];
                M003Anim *a = &rl_m003_17DB8[first];
                s32 i;

                for (i = 0; i < count; i++, a++) {
                    if (a->pad4_5) {
                        if (func_m003_04EC4(9, i)) {
                            sMember->unkA = 0x33;
                        }
                        break;
                    }
                }
            }
            if (FLAGS4(sMember)->unk12) {
                px = func_80048E2C(-80, 80) + sMember->unk38;
                pz = func_80048E2C(-80, 80) + sMember->unk40;
                track_height_at(px, pz, &groundY, 0x2000);
                track_nearest_triangle(px, ((M003Interact *) obj->interactObj)->centre[1], pz, &nearY, NULL, 0x2000);
                if (sMember->unk3C < groundY - nearY) {
                    sMember->unk38 = px;
                    sMember->unk3C = groundY - nearY;
                    sMember->unk40 = pz;
                }
                *x = sMember->unk38;
                *y = nearY;
                *z = sMember->unk40;
            } else {
                px = func_80048E2C(-400, 400) + obj->trans.x_position;
                pz = func_80048E2C(-400, 400) + obj->trans.z_position;
                track_height_at(px, pz, &groundY, 0x2000);
                track_nearest_triangle(px, ((M003Interact *) obj->interactObj)->centre[1], pz, &nearY, NULL, 0x2000);
                if (nearY < groundY) {
                    sMember->unk38 = px;
                    sMember->unk3C = groundY - nearY;
                    sMember->unk40 = pz;
                    sMember->unk6_4 = TRUE;
                } else {
                    if (sMember->node != 0) {
                        sMember->node--;
                    } else {
                        sMember->node = func_80048E2C(10, 50);
                        sMember->unk52 = func_80048E2C(100, 200);
                        sMember->unk53 = func_80048E2C(-128, 127);
                    }
                    angle = obj->trans.rotation.y_rotation + (sMember->unk53 << 5) - 0x8000;
                    sMember->unk38 = func_80049C34(angle) * sMember->unk52 + obj->trans.x_position;
                    sMember->unk3C = nearY;
                    sMember->unk40 = func_80049C30(angle) * sMember->unk52 + obj->trans.z_position;
                }
                *x = sMember->unk38;
                *y = sMember->unk3C;
                *z = sMember->unk40;
            }
        }
    }
}


/* An object's position; slows it and counts down its way point, moving on at 0 */
void func_m003_009C8(Object *obj, f32 *x, f32 *y, f32 *z) {
    f32 k = 0.96f;

    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    obj->velocity.x *= k;
    obj->velocity.z *= k;
    sMember->node--;
    if (sMember->node == 0) {
        func_m003_0C038(obj);
    }
}

/* The current member's target point */
void func_m003_00A5C(Object *obj, f32 *x, f32 *y, f32 *z) {
    *x = sMember->unk38;
    *y = sMember->unk3C;
    *z = sMember->unk40;
}

/* The facing towards the current member's target point */
s32 func_m003_00AA0(Object *obj, s16 *angle, s32 arg2, s32 arg3) {
    *angle = func_80049C84(obj->trans.x_position - sMember->unk38, obj->trans.z_position - sMember->unk40);
    return TRUE;
}

/* An object's position; heads for way point 0x24 and makes a sound once; may end the troop */
void func_m003_00AF4(Object *obj, f32 *x, f32 *y, f32 *z) {
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    obj->particleEmittersEnabled = 8;
    func_m003_04D08(3, 0x24, 0, 0);
    if (!sMember->unk0_20) {
        func_80003410(0xDB, obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, 4, NULL);
        func_m014_019E4();
        sMember->unk0_20 = 1;
    }
    func_m003_04F88(3, 1.0f);
    if (0xFF - D_800FE9F8 * 4 < sMember->unk55) {
        region_mark_set(sHomeData->unk64, 1);
        func_m003_09FF0(obj);
    } else {
        sMember->unk55 += D_800FE9F8 * 4;
    }
}

void func_m003_00C20(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    func_m003_06D28(sHome, sMember->unk15, (f32 *) arg1, (f32 *) arg2, (f32 *) arg3);
}

/* An object's position; heads for way point 0x20 */
void func_m003_00C70(Object *obj, f32 *x, f32 *y, f32 *z) {
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    switch (sMember->unk1B) {
        case 1:
            func_m003_04D08(3, 0x20, 0, 0);
            sMember->unk1B = 4;
            sMember->unk0_29 = 0;
            break;
        case 4:
            if (sMember->unk4B == 0) {
                func_m003_04D08(3, 0x20, 0, 0);
            } else {
                func_m003_04F88(3, 1.0f);
            }
            break;
    }
}

s32 func_m003_0512C(s32 kind, f32 speed, s32 anim);

/*
 * Faces the event the member heard (at once, or turning, by its body); after a random while, or when
 * the event is gone, it goes back to its mission
 */
s32 func_m003_00D44(Object *obj, s16 *angle, f32 x, f32 z) {
    M003Event *e = &sEvents[sMember->event];

    if (sHomeData->unk32 != 10) {
        func_m003_0512C(3, 1.0f, 0x3B);
    }
    if (sMember->unk4B != 3) {
        func_m003_04F88(sMember->unk4B, 1.0f);
    }
    if (sMember->unk1B == 1) {
        sMember->unk53 = func_80005064(func_80048E2C(50, 65));
        sMember->unk1B = 4;
    } else {
        sMember->unk53 -= D_800FE9F8;
    }
    if (sMember->event == -1 || !e->active || sMember->unk53 < 0 ||
        (sHomeData->unk32 == 17 && (sHomeData->unk30 == 3 || sHomeData->unk30 == 4))) {
        func_m003_04398(1, 0);
        sMember->unk10 = 0;
        sMember->unk4B = 0;
        return FALSE;
    }
    if (sBody->turns[0] == 0 && sBody->turns[1] == 0 && sBody->turns[2] == 0) {
        *angle = func_80049C84(obj->trans.x_position - e->x, obj->trans.z_position - e->z);
        return TRUE;
    }
    *angle = obj->trans.rotation.y_rotation;
    sMember->unk10 = func_80049C84(obj->trans.x_position - e->x, obj->trans.z_position - e->z) -
                     obj->trans.rotation.y_rotation;
    sMember->turning = TRUE;
    return TRUE;
}

/* Turns towards the event the member heard; after a random while it goes back to its mission */
s32 func_m003_00FD0(Object *obj, s16 *angle, f32 x, f32 z) {
    M003Event *e = &sEvents[sMember->event];

    func_m003_04F88(sMember->unk4B, 1.0f);
    if (sMember->event == -1) {
        func_m003_04398(1, 0);
        sMember->unk4B = 0;
        sMember->unk10 = 0;
        return FALSE;
    }
    switch (sMember->unk1B) {
        case 1:
            sMember->unk53 = func_80005064(func_80048E2C(30, 40));
            sMember->unk1B = 4;
            break;
        case 4:
            sMember->unk53 -= D_800FE9F8;
            if (sMember->unk53 < 0) {
                func_m003_04398(1, 0);
                sMember->unk4B = 0;
                if (sHomeData->unk30 == 2 || sHomeData->unk30 == 3) {
                    sHomeData->unk30 = 4;
                }
            }
            break;
    }
    *angle = obj->trans.rotation.y_rotation;
    sMember->unk10 = func_80049C84(obj->trans.x_position - e->x, obj->trans.z_position - e->z) -
                     obj->trans.rotation.y_rotation;
    sMember->turning = TRUE;
    return TRUE;
}

/* An object's position; the mission that waits at a way point */
void func_m003_01188(Object *obj, f32 *x, f32 *y, f32 *z) {
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    switch (sMember->unk1B) {
        case 1:
            if (sHomeData->unk30 == 2 && !(((u16 *) obj->header)[0x14 / 2] & 0x80)) {
                sHomeData->unk30 = 3;
            }
            if (sHomeData->unk0 < 2) {
                sMember->unk0_29 = 0;
                sMember->unk4B = 0;
                func_m003_04398(1, 0);
            } else {
                sMember->unk1B = 4;
                func_m003_04D08(3, 2, 0, 0);
            }
            break;
        case 4:
            if (sMember->unk4B != 3 || func_m003_04F88(3, 1.0f)) {
                sMember->unk0_29 = 0;
                sMember->unk4B = 0;
                func_m003_04398(1, 0);
                func_m003_04D08(0, 5, 6, 1);
            }
            break;
    }
}

/* Keeps the facing; records the turn towards the closest player */
s32 func_m003_012E8(Object *obj, s16 *angle, s32 arg2, s32 arg3) {
    *angle = obj->trans.rotation.y_rotation;
    sMember->unk10 = func_80049C84(obj->trans.x_position - ((Object *) sClosestPlayer)->trans.x_position,
                                   obj->trans.z_position - ((Object *) sClosestPlayer)->trans.z_position) -
                     obj->trans.rotation.y_rotation;
    sMember->turning = 1;
    return TRUE;
}

extern void rl_m003_03CAC(Object *obj);

/*
 * An object's position; the member jumps off along the way its node, unk51 and unk52 give (yaw, pitch
 * and speed), first lifted by 1
 */
void func_m003_0136C(Object *obj, f32 *x, f32 *y, f32 *z) {
    f32 c;

    obj->trans.rotation.y_rotation = 0xC000 - (sMember->node << 8);
    c = func_80049C30(sMember->unk51 << 8);
    obj->velocity.x = func_80049C30(sMember->node << 8) * c * (u32) sMember->unk52;
    c = func_80049C30(sMember->unk51 << 8);
    obj->velocity.z = func_80049C34(sMember->node << 8) * c * (u32) sMember->unk52;
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    switch (sMember->unk1B) {
        case 1:
            obj->velocity.y = func_80049C34(sMember->unk51 << 8) * (u32) sMember->unk52;
            sMember->unk0_11 = FALSE;
            sMember->unk1B = 4;
            sMember->lastY += 1.0f;
            obj->trans.y_position += 1.0f;
            ((M003Interact *) obj->interactObj)->pos[1] += 1.0f;
            ((M003Interact *) obj->interactObj)->centre[1] += 1.0f;
            func_m003_04D08(3, 20, 0, 0);
            break;
        case 4:
            sHomeData->unk35 = 0;
            if (obj->unk28 < 0.5f) {
                func_m003_04F88(3, 1.0f);
            }
            break;
    }
    rl_m003_03CAC(obj);
}

extern s32 func_m003_0512C(s32 kind, f32 speed, s32 anim);

/* An object's position; counts the current member through its mission's three stages */
void func_m003_01608(Object *obj, f32 *x, f32 *y, f32 *z) {
    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    switch (sMember->unk1B) {
        case 1:
            sMember->unk9 = 0;
            if (sMember->node <= D_800FE9F8) {
                sMember->unk1B = 4;
                sMember->node = 45;
            } else {
                sMember->node -= D_800FE9F8;
            }
            func_m003_0512C(3, 1.0f, 0x3B);
            break;
        case 4:
            if (sMember->node <= D_800FE9F8) {
                sMember->unk1B = 5;
                sMember->node = 30;
            } else {
                sMember->node -= D_800FE9F8;
            }
            func_m003_04F88(3, 1.0f);
            break;
        case 5:
            sMember->unk9 = 3;
            if (sMember->node <= D_800FE9F8) {
                sMember->unk1A = 16;
                sMember->unk1B = 1;
                sMember->unk9 = 1;
            } else {
                sMember->node -= D_800FE9F8;
            }
            func_m003_04F88(3, 1.0f);
            break;
    }
}

extern s32 func_m146_00000(Object *obj, s32 arg1);
extern void func_8002179C(s32 handle);
extern void track_light_off(s32 light);

/*
 * An object's position; while the member burns its hit points go down, and when its time is up it
 * goes back to its mission and the fire's spark, unkC4 and light go
 */
void func_m003_01764(Object *obj, f32 *x, f32 *y, f32 *z) {
    f32 min = 0.2f;
    f32 rate;
    s32 alive;

    *x = obj->trans.x_position;
    *y = obj->trans.y_position;
    *z = obj->trans.z_position;
    rate = sHomeData->unk2A * 0.002f;
    if (rate < min) {
        rate = min;
    }
    alive = ((M003Interact *) obj->interactObj)->hitPoints > 0;
    ((M003Interact *) obj->interactObj)->hitPoints -= rate * sUpdateRate;
    if (((M003Interact *) obj->interactObj)->hitPoints <= 0 && alive) {
        ((M003Interact *) obj->interactObj)->sound = 4;
        func_m003_0C038(obj);
    }
    if (sMember->node < D_800FE9F8) {
        func_m003_04398(1, 0);
        if (sHomeData->kind == 0x112) {
            sMember->unk4B = 3;
            func_m146_00000(obj, 1);
        } else {
            sMember->unk4B = 0;
        }
        sMember->flags8 &= ~4;
        if (sMember->spark != NULL) {
            func_800079B8(sMember->spark);
            sMember->spark = NULL;
            if (sMember->unkC4 != 0) {
                func_8002179C(sMember->unkC4);
                sMember->unkC4 = 0;
            }
            if (sMember->light != 0) {
                track_light_off(sMember->light);
                sMember->light = 0;
            }
        }
    } else {
        sMember->node -= D_800FE9F8;
    }
}

/* Keeps the facing; records the turn towards whoever shot the member (no one: the mission ends) */
s32 func_m003_01974(Object *obj, s16 *angle, s32 arg2, s32 arg3) {
    Object *by = (Object *) sShotBy;
    s16 target;

    if (by == NULL) {
        func_m003_04398(1, 0);
        return FALSE;
    }
    target = func_80049C84(obj->trans.x_position - by->trans.x_position, obj->trans.z_position - by->trans.z_position);
    *angle = obj->trans.rotation.y_rotation;
    if (sMember->unk1B != 4) {
        sMember->unk10 = func_80049D80(obj->trans.rotation.y_rotation, target);
    } else {
        sMember->unk10 = 0;
    }
    sMember->turning = 1;
    return TRUE;
}

s32 func_m003_01A50(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    return FALSE;
}

/* The facing towards whoever shot the member, or the current facing */
s32 func_m003_01A68(Object *obj, s16 *angle, s32 arg2, s32 arg3) {
    Object *by = (Object *) sShotBy;

    if (by != NULL) {
        *angle = func_80049C84(obj->trans.x_position - by->trans.x_position,
                               obj->trans.z_position - by->trans.z_position);
    } else {
        *angle = obj->trans.rotation.y_rotation;
    }
    return TRUE;
}

s32 func_m003_01ACC(Object *obj, s16 *angle, s32 arg2, s32 arg3) {
    *angle = sMember->unk1C;
    return TRUE;
}

/* The facing towards the closest player */
s32 func_m003_01AF0(Object *obj, s16 *angle, s32 arg2, s32 arg3) {
    *angle = func_80049C84(obj->trans.x_position - ((Object *) sClosestPlayer)->trans.x_position,
                           obj->trans.z_position - ((Object *) sClosestPlayer)->trans.z_position);
    return TRUE;
}

/* Turns towards whoever shot the member; once facing them (or with no one), the mission ends */
s32 func_m003_01B44(Object *obj, s16 *angle, s32 arg2, s32 arg3) {
    Object *by = (Object *) sShotBy;
    s16 diff;

    if (by == NULL) {
        func_m003_04398(1, func_80048E2C(sHomeData->unk60, sHomeData->unk61));
        return FALSE;
    }
    *angle = func_80049C84(obj->trans.x_position - by->trans.x_position, obj->trans.z_position - by->trans.z_position);
    diff = func_80049D80(*angle, obj->trans.rotation.y_rotation);
    if (diff < 0) {
        diff = -diff;
    }
    if (diff < 11) {
        func_m003_07E88(0, 0, 0);
        func_m003_04398(1, func_80048E2C(sHomeData->unk60, sHomeData->unk61));
    }
    return TRUE;
}

extern void func_m154_01110(Object *home, M003Node *node); /* starts the way point's command */

/* Whether the member goes on past way point `node`: its command (not kinds 3/9 and 1) is started on
   reaching it; `arrive` tells which of the two calls this is (an int return: s32 is long, which costs a move) */
int func_m003_01C58(M003Node *node, s32 arrive) {
    u8 cmd = node->cmd;

    if ((1 << cmd) & 0x208) {
        if (arrive) {
            return FALSE;
        }
    } else if (!arrive) {
        return FALSE;
    }
    if (cmd != 1 && sHomeData->unk35 == 0) {
        sHomeData->unk33 = 0x17;
        sHomeData->unk35 = 1;
        sHomeData->unk2E = node->unk1C;
        func_m154_01110(sHome, node);
        return node->cmd != 3 && node->cmd != 9;
    }
    sHomeData->unk35 = 0;
    return FALSE;
}

/* An animation path (D_801045B0; 76C20.c's AnimPath, 0x34 bytes) */
typedef struct M003AnimPath {
    /* 0x00 */ u8 unk0;
    /* 0x01 */ u8 unk1;
    /* 0x02 */ s16 unk2;
    /* 0x04 */ s16 unk4;
    /* 0x06 */ u8 unk6;
    /* 0x07 */ u8 unk7;
    /* 0x08 */ Object * N64P obj;
    /* 0x0C */ f32 unkC;
    /* 0x10 */ f32 unk10;
    /* 0x14 */ u8 unk14;
    /* 0x15 */ u8 unk15;
    /* 0x16 */ u8 flags; /* 0x80: the path loops */
    /* 0x17 */ u8 numNodes;
    /* 0x18 */ M003PathNode * N64P curNode;
    /* 0x1C */ f32 unk1C;
    /* 0x20 */ M003PathNode * N64P nodes;
    /* 0x24 */ u8 pad24[0x34 - 0x24];
} M003AnimPath;

/* What a junction object (behaviour 0x1B) keeps in obj->unk68 */
typedef struct M003Junction {
    /* 0x00 */ s16 path[4];   /* its four exits: D_801045B0 indices */
    /* 0x08 */ u8 weight[4];  /* how likely each exit is */
    /* 0x0C */ u8 node[4];    /* the node of that path to go on from */
    /* 0x10 */ u8 flags;      /* 1: set up */
    /* 0x11 */ u8 id;
} M003Junction;

extern M003AnimPath * N64P * N64P D_801045B0;

/*
 * The node after `node`: at a junction, the start of one of the junction's exits, picked at random by
 * weight. (If no junction object has the id, `j` is used unset, as in the original.) (module m003, 0x01D3C).
 */
static M003PathNode *troop_path_node_next(M003PathNode *node) {
    s32 first;
    s32 count;
    s32 i;
    s32 total;
    s32 r;
    M003Junction *j;
    M003PathNode *next;
    Object **objs;
    Object *o;
    u8 id;
    M003AnimPath *path;

    next = node->next;
    objs = func_80005E98(&first, &count);
    id = next->junction;
    total = 0;
    if (id == 0) {
        return next;
    }
    for (r = first; r < count; r++) {
        o = objs[r];
        if (o->freed == 0 && o->behaviorId == 0x1B) {
            j = o->unk68;
            if (j->id == id) {
                break;
            }
        }
    }
    r = 3;
    do {
        total += j->weight[r];
    } while (r--);
    if (total <= 0) {
        i = 0;
    } else {
        r = func_80048E2C(1, total);
        i = 0;
        while (TRUE) {
            r -= j->weight[i];
            if (r <= 0) {
                break;
            }
            i++;
        }
    }
    total = j->path[i];
    path = D_801045B0[total];
    next = path->nodes;
    r = j->node[i];
    while (r--) {
        next = next->next;
    }
    return next;
}

extern s32 D_800FEA58[]; /* each path group's D_801045B0 path */
extern void *func_8004A57C(s32 size, u32 colour); /* DKR mempool_alloc_safe */
extern s32 anim_path_free_slot(void);                   /* a free D_801045B0 slot, or -1 */
extern M003AnimPath *anim_path_for_obj(Object *obj);  /* the path an object is on */
extern void anim_path_spawn_object(u8 index);
static s32 func_m003_061FC(void);

/*
 * A troop with no path group takes a free one: a new path of its own, four nodes long (in sGroupPaths), copied
 * from the leader's path and looping, whose object becomes the leader.
 * (Matched in round 76. There is no variable for the group's first node: the frame has seven named locals, the
 * `i--` copy's word and the (u8) index. The first node's address is written out where it is needed, the walking
 * node is set from it before the path's fields are copied, and g is the group's first node index from the start.)
 */
static void func_m003_01EB8(void) {
    s32 index;
    M003AnimPath *src;
    M003AnimPath *path;
    s32 g;
    M003PathNode *node;
    M003PathNode *from;
    s32 i;

    index = anim_path_free_slot();
    sHomeData->group = func_m003_061FC();
    if (sHomeData->group != -1 && index != -1) {
        D_801045B0[index] = func_8004A57C(sizeof(M003AnimPath), 0xFFFF00FF);
        D_800FEA58[sHomeData->group] = index;
        src = anim_path_for_obj(sHomeData->leader);
        if (src != NULL) {
            path = D_801045B0[index];
            g = sHomeData->group * 4;
            node = &sGroupPaths[g];
            path->unk0 = src->unk0;
            path->unk1 = src->unk1;
            path->unk2 = 0x53;
            path->unk4 = src->unk4;
            path->unk6 = src->unk6;
            path->unk7 = src->unk7;
            path->obj = NULL;
            path->unkC = src->unkC;
            path->unk10 = src->unk10;
            path->unk14 = src->unk14;
            path->unk15 = src->unk15;
            path->flags = 0x80;
            path->numNodes = 4;
            path->curNode = node;
            path->nodes = node;
            path->unk1C = 0.0f;
            anim_path_spawn_object(index);
            from = src->curNode;
            i = 3;
            do {
                node->rot[0] = from->rot[0];
                node->rot[1] = from->rot[1];
                node->rot[2] = from->rot[2];
                node->unk6 = index;
                node->unk7 = from->unk7;
                node->scale = from->scale;
                node->x = from->x;
                node->y = from->y;
                node->z = from->z;
                node->unk18[0] = from->unk18[0];
                node->unk18[1] = from->unk18[1];
                node->unk18[2] = from->unk18[2];
                node->junction = from->junction;
                node->unk20 = from->unk20;
                node->prev = (i == 3) ? &sGroupPaths[g + 3] : node - 1;
                if (i == 0) {
                    node->next = &sGroupPaths[g];
                } else {
                    node->next = node + 1;
                }
                from = troop_path_node_next(from);
                node++;
            } while (i--);
            path->obj->trans.flags |= 0x400;
            sGroupNodes[sHomeData->group] = from;
            anim_path_enable_run(index);
            sHomeData->leader = path->obj;
            sHomeData->unk79 = 1;
            path->curNode = path->nodes->next;
        }
    }
}

/*
 * A troop on a path group follows the group's path: when the path's current node has moved on from the one
 * the troop last saw, the group's node goes on one (copied into the node two before the current one), and
 * the count goes round 0-3. The path's object is flagged 0x400 (module m003, 0x021C8).
 */
static void troop_group_path_follow(void) {
    s32 index;
    M003AnimPath *path;
    M003PathNode *src;
    M003PathNode *dst;
    M003PathNode *cur;
    s32 n;

    index = D_800FEA58[sHomeData->group];
    path = D_801045B0[index];
    src = path->nodes;
    cur = path->curNode;
    n = 0;
    while (src != cur) {
        src = src->next;
        n++;
    }
    if (n != sHomeData->unk79) {
        src = sGroupNodes[sHomeData->group];
        dst = cur->prev->prev;
        sGroupNodes[sHomeData->group] = troop_path_node_next(src);
        dst->rot[0] = src->rot[0];
        dst->rot[1] = src->rot[1];
        dst->rot[2] = src->rot[2];
        dst->unk7 = src->unk7;
        dst->scale = src->scale;
        dst->x = src->x;
        dst->y = src->y;
        dst->z = src->z;
        dst->unk18[0] = src->unk18[0];
        dst->unk18[1] = src->unk18[1];
        dst->unk18[2] = src->unk18[2];
        dst->junction = src->junction;
        dst->unk20 = src->unk20;
        sHomeData->unk79++;
        if (sHomeData->unk79 >= 4) {
            sHomeData->unk79 = 0;
        }
    }
    path->obj->trans.flags |= 0x400;
}

/* A step of the leader's trail (D_800FEA18[home->unk77] holds the troop's ring of them) */
typedef struct M003Trail {
    /* 0x00 */ f32 x;
    /* 0x04 */ f32 y;
    /* 0x08 */ f32 z;
    /* 0x0C */ s16 rotY;
    /* 0x0E */ s16 rotX;
    /* 0x10 */ s16 rotZ;
} M003Trail;


/*
 * The troop follows its leader: it keeps the leader's place in unk40-44, or (unk31 1) records the leader in
 * a ring of steps and puts each member that many steps behind it
 */
void func_m003_0237C(void) {
    s32 total;
    s32 i;
    s32 j;
    M003Trail *t;

    if (sHomeData->leader != NULL) {
        if (sHomeData->unk31 != 1) {
            sHomeData->unk40 = sHomeData->leader->trans.x_position;
            sHomeData->unk42 = sHomeData->leader->trans.y_position;
            sHomeData->unk44 = sHomeData->leader->trans.z_position;
        } else {
            total = sHomeData->spacing * 2 * sHomeData->count;
            if (sHomeData->group == -1) {
                func_m003_01EB8();
            } else {
                troop_group_path_follow();
            }
            if (sHomeData->unk77 == 0xFF) {
                i = 15;
                do {
                    if (D_800FEA18[i] == NULL) {
                        break;
                    }
                } while (i--);
                sHomeData->unk77 = i;
                sHomeData->trailPos = 0;
                D_800FEA18[i] = func_8004A57C(total * sizeof(M003Trail), 0xFFFF00FF);
            }
            t = &((M003Trail *) D_800FEA18[sHomeData->unk77])[sHomeData->trailPos];
            t->x = sHomeData->leader->trans.x_position;
            t->y = sHomeData->leader->trans.y_position;
            t->z = sHomeData->leader->trans.z_position;
            t->rotY = sHomeData->leader->trans.rotation.y_rotation;
            t->rotX = sHomeData->leader->trans.rotation.x_rotation;
            t->rotZ = sHomeData->leader->trans.rotation.z_rotation;
            for (sObj = sHomeData->first; sObj != NULL; sObj = sMember->next) {
                sMember = sObj->unk68;
                if (sMember->unkA6 > 0) {
                    j = sHomeData->trailPos - sMember->unk15 * (sHomeData->spacing << 1);
                    if (j < 0) {
                        j += total;
                    }
                    t = &((M003Trail *) D_800FEA18[sHomeData->unk77])[j];
                    sObj->velocity.x = 0.0f;
                    sObj->velocity.y = 0.0f;
                    sObj->velocity.z = 0.0f;
                    rl_m003_03CAC(sObj);
                    sObj->trans.x_position = t->x;
                    sObj->trans.y_position = t->y;
                    sObj->trans.z_position = t->z;
                    sObj->trans.rotation.y_rotation = t->rotY;
                    sObj->trans.rotation.x_rotation = t->rotX;
                    sObj->trans.rotation.z_rotation = t->rotZ;
                }
            }
            sHomeData->trailPos++;
            if (sHomeData->trailPos >= total) {
                sHomeData->trailPos = 0;
            }
        }
    }
}

/* How near the member must get to way point `node`: farther when its troop's unk6C is 1 */
s32 func_m003_02760(M003Node *node) {
    if (sHomeData->unk6C == 1.0f) {
        return node->radius + 40;
    }
    return node->radius;
}

extern s32 func_m154_01278(void);
extern f32 point_distance(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2); /* the distance between two points */
extern s32 rl_m003_02760(M003Node *node);
extern s32 rl_m003_01C58(M003Node *node, s32 arrive);

/* Once the troop's first member is near enough its way point, starts the point's command and moves on */
void func_m003_027A4(void) {
    UNUSED s32 pad[3];
    f32 dist;
    Object *first;
    M003Node *node;
    s32 lo;
    s32 hi;

    if (func_m154_01278()) {
        first = sHomeData->first;
        node = &D_800FEA9C[sHomeData->unk3C & 0xFF];
        if (!sMember->unk0_11 && sHomeData->unk6C == 1.0f) {
            dist = point_distance(first->trans.x_position, first->trans.y_position, first->trans.z_position,
                                 node->x, node->y, node->z);
            if (dist < rl_m003_02760(node) && !rl_m003_01C58(node, 1)) {
                lo = sHomeData->unk3C;
                hi = sHomeData->unk3C;
                if (troop_member_waypoint_set(func_m154_00DFC(sHomeData->unk30, lo & 0xFF, (u16) hi >> 8))) {
                    rl_m003_01C58(node, 0);
                }
            }
        }
    }
}

extern u8 D_800FE9EE;

/* Counts down the troop's wait; at 0 it turns its look-out point round and goes to state 20 */
void func_m003_028D4(void) {
    s32 x;
    s32 y;
    s32 z;

    sHomeData->unk2E--;
    if (sHomeData->unk2E == 0) {
        sHomeData->unk3C += 0x8C40;
        x = func_80049C34(sHomeData->unk3C) * (f32) (sHomeData->unk13 * 16);
        z = func_80049C30(sHomeData->unk3C) * (f32) (sHomeData->unk13 * 16);
        y = func_80048E2C(-(sHomeData->unk14 * 8), sHomeData->unk14 * 8);
        sHomeData->unk40 = sHomeData->offset[0] * 16 + x;
        sHomeData->unk42 = sHomeData->offset[1] * 16 + y;
        sHomeData->unk44 = sHomeData->offset[2] * 16 + z;
        sHome->velocity.x = 0.0f;
        sHome->velocity.y = 0.0f;
        sHome->velocity.z = 0.0f;
        sHomeData->unk33 = 20;
        D_800FE9EE = 20;
    }
}

/* The troop's home takes a point in front of the closest player (at the body's height) */
void func_m003_02A94(void) {
    sHomeData->unk40 = ((Object *) sClosestPlayer)->trans.x_position -
                       (func_8004966C(((Object *) sClosestPlayer)->trans.rotation.y_rotation) >> 7);
    sHomeData->unk42 = ((Object *) sClosestPlayer)->trans.y_position + sBody->unk24;
    sHomeData->unk44 = ((Object *) sClosestPlayer)->trans.z_position -
                       (func_80049668(((Object *) sClosestPlayer)->trans.rotation.y_rotation) >> 7);
}

/* The troop's home takes its own position plus its offset (in 16s) */
void func_m003_02BBC(void) {
    M003Home **data = &sHomeData; /* (the ROM keeps both addresses in registers) */
    Object **home = &sHome;

    (*data)->unk40 = (*data)->offset[0] * 16 + (*home)->trans.x_position;
    (*data)->unk42 = (*data)->offset[1] * 16 + (*home)->trans.y_position;
    (*data)->unk44 = (*data)->offset[2] * 16 + (*home)->trans.z_position;
}

/* The troop's home takes the closest player's position (at the body's height above it) */
void func_m003_02CA8(void) {
    sHomeData->unk40 = ((Object *) sClosestPlayer)->trans.x_position;
    sHomeData->unk42 = ((Object *) sClosestPlayer)->trans.y_position + sBody->unk24;
    sHomeData->unk44 = ((Object *) sClosestPlayer)->trans.z_position;
}

void func_m003_02D58(void) {
    if (sHomeData->unk2E != 0) {
        sHomeData->unk2E--;
        if (sHomeData->unk2E == 0) {
            sHomeData->unk33 = 0;
        }
    }
}

/*
 * Turns the troop's home (by up to 400 a frame) towards its look-out point; once facing it, sets it
 * moving there at half its top speed
 */
void func_m003_02DA0(void) {
    s16 target;
    s16 d;
    f32 t;

    target = func_80049C84(sHomeData->unk40 - sHomeData->x, sHomeData->unk44 - sHomeData->z);
    d = func_80049D80(sHome->trans.rotation.y_rotation, target);
    if (d > 400) {
        d = 400;
    } else if (d < -400) {
        d = -400;
    }
    sHome->trans.rotation.y_rotation += d;
    if (target == sHome->trans.rotation.y_rotation) {
        t = point_distance(sHomeData->unk40, sHomeData->unk42, sHomeData->unk44, sHomeData->x, sHomeData->y,
                           sHomeData->z) /
            (sHomeData->maxSpeed >> 1);
        sHomeData->unk2E = t;
        t = 1.0f / t;
        if (sHomeData->unk40 != sHomeData->x) {
            sHome->velocity.x = (sHomeData->unk40 - sHomeData->x) * t;
        } else {
            sHome->velocity.x = 0.0f;
        }
        if (sHomeData->unk42 != sHomeData->y) {
            sHome->velocity.y = (sHomeData->unk42 - sHomeData->y) * t;
        } else {
            sHome->velocity.y = 0.0f;
        }
        if (sHomeData->unk44 != sHomeData->z) {
            sHome->velocity.z = (sHomeData->unk44 - sHomeData->z) * t;
        } else {
            sHome->velocity.z = 0.0f;
        }
        sHomeData->unk33 = 0;
    }
}

/* Turns the troop's home towards its target facing, 400 at most */
void func_m003_0301C(void) {
    s16 turn = func_80049D80(sHome->trans.rotation.y_rotation, sHomeData->unk3E);

    if (turn > 400) {
        turn = 400;
    } else if (turn < -400) {
        turn = -400;
    }
    sHome->trans.rotation.y_rotation += turn;
    if (sHome->trans.rotation.y_rotation == sHomeData->unk3E) {
        sHomeData->unk33 = 0x16;
    }
}

void func_m003_030CC(void) {
    if (sHomeData->unk0 == 1) {
        sHomeData->unk33 = 0;
    }
    sHomeData->unk2E--;
    if (sHomeData->unk2E == 0) {
        sHomeData->unk33 = 0;
    }
}

void func_m003_0312C(void) {
    sHomeData->unk2E--;
    if (sHomeData->unk2E == 0) {
        sHomeData->unk33 = 0;
    }
}

/* When no member is busy, the troop moves on to its next way point */
void func_m003_03170(void) {
    Object *obj = sHomeData->first;
    M003Member *m;
    s32 ready = TRUE;

    sHomeData->flags &= ~0x1000;
    do {
        m = obj->unk68;
        if (m->busy || m->unk1A == 10) {
            ready = FALSE;
            break;
        }
        obj = m->next;
    } while (obj != NULL);
    if (ready) {
        sHomeData->unk33 = 9;
        sHomeData->unk2E = D_800FEA9C[sHomeData->unk3C & 0xFF].unk1C;
    }
}

f32 func_m003_03E20(f32 x1, f32 z1, f32 x2, f32 z2);
extern void rl_m003_03CAC(Object *obj);

/* When the troop's first member is near its way point, sends it there (state 30) */
void func_m003_0322C(void) {
    M003Node *node;
    Object *first;
    f32 k;
    f32 dx;
    f32 dy;
    f32 dz;

    first = sHomeData->first;
    node = &D_800FEA9C[sHomeData->unk3C & 0xFF];
    if (func_m003_03E20(first->trans.x_position, first->trans.z_position, node->x, node->z) < node->unk19) {
        k = 0.1f;
        sHomeData->unk33 = 30;
        sHomeData->unk3E = 10;
        dx = node->x - first->trans.x_position;
        dy = node->y - first->trans.y_position;
        dz = node->z - first->trans.z_position;
        first->velocity.x = dx * k;
        first->velocity.y = dy * k;
        first->velocity.z = dz * k;
        rl_m003_03CAC(first);
    }
}

/* Counts down the troop's wait, then sends it on from its way point (low byte) towards the next (high byte) */
void func_m003_0332C(void) {
    u32 lo;
    u16 hi;

    sHomeData->unk3E--;
    if (sHomeData->unk3E <= 0) {
        sHomeData->unk33 = 0x1F;
        lo = sHomeData->unk3C;
        hi = sHomeData->unk3C;
        troop_member_waypoint_set(func_m154_00DFC(sHomeData->unk30, lo & 0xFF, hi >> 8));
    }
}

/* Sets up obj's troop at the way point nearest its home */
void func_m003_033B0(Object *obj) {
    M003Node *node;
    Object *saved = sObj;

    if (func_m003_05450(obj)) {
        node = &D_800FEA9C[func_m154_00130(sHome->trans.x_position, sHome->trans.y_position, sHome->trans.z_position, 0)];
        sHomeData->unk3C = node->unk16;
        troop_member_waypoint_set(func_m154_00DFC(sHomeData->unk30, sHomeData->unk3C & 0xFF, 0));
        sHomeData->unk33 = 0x1F;
    }
    func_m003_05450(saved);
}

s32 func_m003_07BAC(f32 x, f32 y, f32 z, s32 kind, u8 arg4, u8 arg5);

/* Puts a member at its place in the troop: by its way point's object, or beside its home */
void func_m003_03470(Object *obj) {
    M003Node *node;
    Object *anim;
    f32 pos[3];
    M003Member *m = obj->unk68;
    Object *home;
    M003Home *h;
    s32 index;

    home = m->home;
    if (home == NULL) {
        return;
    }
    h = home->unk68;
    if (!(h->unk3C & 0xFF)) {
        func_m003_033B0(obj);
    }
    index = (u16) h->unk3C >> 8;
    if (index == 0) {
        obj->trans.x_position = home->trans.x_position + m->unk15 * 100;
        obj->trans.y_position = home->trans.y_position;
        obj->trans.z_position = home->trans.z_position;
        return;
    }
    node = &D_800FEA9C[index];
    anim = node->obj;
    if (anim == NULL) {
        anim = (Object *) func_m003_07BAC(node->x, node->y, node->z, node->kind, node->unk32, node->unk33);
        if (anim == NULL) {
            return;
        }
        node->obj = anim;
    }
    pos[0] = m->unk38;
    pos[1] = m->unk3C;
    pos[2] = m->unk40;
    func_800492DC(anim, (Vec3f *) pos);
    obj->trans.x_position = pos[0] + anim->trans.x_position;
    obj->trans.y_position = pos[1] + anim->trans.y_position;
    obj->trans.z_position = pos[2] + anim->trans.z_position;
    obj->trans.rotation.y_rotation = anim->trans.rotation.y_rotation;
}

/*
 * The troop rides its way point's object: each member not unk0_4 takes its place on it and moves with
 * it; once the first member is near the troop's way point, they get off
 */
void func_m003_03628(void) {
    s32 n = sHomeData->unk0;
    Object *obj = sHomeData->first;
    s32 index = (u16) sHomeData->unk3C >> 8;
    M003Node *node;
    Object *ride;
    M003Member *m;

    if (index == 0) {
        func_m003_033B0(sObj);
        index = (u16) sHomeData->unk3C >> 8;
    }
    node = &D_800FEA9C[index];
    if (index == 0) {
        return;
    }
    if (node->obj == NULL) {
        ride = (Object *) func_m003_07BAC(node->x, node->y, node->z, node->kind, node->unk32, node->unk33);
        if (ride != NULL) {
            node->obj = ride;
        }
    }
    if (node->obj == NULL) {
        return;
    }
    ride = node->obj;
    sHomeData->leader = node->obj;
    while (n--) {
        m = obj->unk68;
        if (!m->unk0_4) {
            m->unk0_9 = TRUE;
            if (node->cmd == 4 && func_m003_04260(2, 2, node->unk19, node->unk1A, node->unk1B)) {
                m->unk4A = node->unk1C;
            }
            func_m003_03470(obj);
            obj->velocity.x = ride->velocity.x;
            obj->velocity.y = ride->velocity.y;
            obj->velocity.z = ride->velocity.z;
            rl_m003_03CAC(obj);
        }
        obj = ((M003Member *) obj->unk68)->next;
    }
    node = &D_800FEA9C[sHomeData->unk3C & 0xFF];
    if (func_m003_03E20(sHomeData->first->trans.x_position, sHomeData->first->trans.z_position, node->x, node->z) <=
        node->unk19) {
        sHomeData->unk33 = 0;
        n = sHomeData->unk0;
        obj = sHomeData->first;
        while (n--) {
            m = obj->unk68;
            m->unk0_9 = FALSE;
            if (m->mission == 2) {
                func_m003_04398(2, 0);
                m->unk4B = 0;
            }
            obj = ((M003Member *) obj->unk68)->next;
        }
    }
}


/*
 * Puts the troop's first member back on the way point it came from (the high byte of unk3C), then heads it
 * for the next one (the low byte) if that is still out of reach
 */
void func_m003_038D4(void) {
    s32 prev;
    M003Home *h;
    Object *first;
    M003Node *node;
    f32 k;
    f32 dx;
    f32 dy;
    f32 dz;

    h = sHomeData;
    prev = (u16) h->unk3C >> 8;
    if (prev != 0) {
        first = h->first;
        node = &D_800FEA9C[prev];
        func_m003_03E20(first->trans.x_position, first->trans.z_position, node->x, node->z);
        first->trans.x_position = node->x;
        first->trans.y_position = node->y;
        first->trans.z_position = node->z;
        first->velocity.x = 0.0f;
        first->velocity.y = 0.0f;
        first->velocity.z = 0.0f;
        rl_m003_03CAC(first);
        node = &D_800FEA9C[sHomeData->unk3C & 0xFF];
        if (func_m003_03E20(first->trans.x_position, first->trans.z_position, node->x, node->z) <= node->unk19) {
            sHomeData->unk33 = 0;
        }
        if (func_m003_03E20(first->trans.x_position, first->trans.z_position, node->x, node->z) < node->unk19) {
            k = 0.1f;
            sHomeData->unk33 = 30;
            sHomeData->unk3E = 10;
            dx = node->x - first->trans.x_position;
            dy = node->y - first->trans.y_position;
            dz = node->z - first->trans.z_position;
            first->velocity.x = dx * k;
            first->velocity.y = dy * k;
            first->velocity.z = dz * k;
            rl_m003_03CAC(first);
        }
    }
}

extern u8 func_m154_00A10(u8 node); /* the way point after `node` */
#define NODEWORD14(n) (*(u32 *) (n)->pad14) /* the way point's word at 0x14 (bit 1: wait for the player) */

/*
 * Once the troop's first member is near enough its way point: on, unless the point says to wait for
 * a player who is not within 700 (the first test reads the word's low byte; unk74 is a u8, n is 0..255)
 */
#ifdef PORT_HOST
/* Port: twin of the function below. The ROM reads the way point's flags as the low bits of its word at 0x14; on the
   little-endian host those bits are the path search's cost, so the host build reads the bit-field (M003Node.unk17,
   module 154's M154Node.flags). */
void func_m003_03AA8(void) {
    Object *first;
    UNUSED s32 pad[3];
    f32 dist;
    s32 n;
    M003Node *node;
    s32 next;

    if (func_m154_01278()) {
        n = sHomeData->unk3C & 0xFF;
        node = &D_800FEA9C[n];
        first = sHomeData->first;
        if (node->unk17 & 2) {
            sHomeData->unk74 = n & 0xFF;
        }
        if (sHomeData->unk6C == 1.0f) {
            dist = point_distance(first->trans.x_position, first->trans.y_position, first->trans.z_position,
                                 node->x, node->y, node->z);
            if (dist < rl_m003_02760(node) && !rl_m003_01C58(node, 1)) {
                if (point_distance(first->trans.x_position, first->trans.y_position, first->trans.z_position,
                                  ((Object *) sClosestPlayer)->trans.x_position,
                                  ((Object *) sClosestPlayer)->trans.y_position,
                                  ((Object *) sClosestPlayer)->trans.z_position) < 700.0f ||
                    !(node->unk17 & 2)) {
                    next = func_m154_00A10(sHomeData->unk3C & 0xFF);
                    if (next != (sHomeData->unk3C & 0xFF)) {
                        troop_member_waypoint_set(next);
                        sMember->unk0_21 = TRUE;
                        return;
                    }
                } else {
                    sMember->unk0_21 = FALSE;
                }
                rl_m003_01C58(node, 0);
            }
        }
    }
}
#else
void func_m003_03AA8(void) {
    Object *first;
    UNUSED s32 pad[3];
    f32 dist;
    s32 n;
    M003Node *node;
    s32 next;

    if (func_m154_01278()) {
        n = sHomeData->unk3C & 0xFF;
        node = &D_800FEA9C[n];
        first = sHomeData->first;
        if ((NODEWORD14(node) & 0xFF) & 2) {
            sHomeData->unk74 = n & 0xFF;
        }
        if (sHomeData->unk6C == 1.0f) {
            dist = point_distance(first->trans.x_position, first->trans.y_position, first->trans.z_position,
                                 node->x, node->y, node->z);
            if (dist < rl_m003_02760(node) && !rl_m003_01C58(node, 1)) {
                if (point_distance(first->trans.x_position, first->trans.y_position, first->trans.z_position,
                                  ((Object *) sClosestPlayer)->trans.x_position,
                                  ((Object *) sClosestPlayer)->trans.y_position,
                                  ((Object *) sClosestPlayer)->trans.z_position) < 700.0f ||
                    !(NODEWORD14(node) & 2)) {
                    next = func_m154_00A10(sHomeData->unk3C & 0xFF);
                    if (next != (sHomeData->unk3C & 0xFF)) {
                        troop_member_waypoint_set(next);
                        sMember->unk0_21 = TRUE;
                        return;
                    }
                } else {
                    sMember->unk0_21 = FALSE;
                }
                rl_m003_01C58(node, 0);
            }
        }
    }
}
#endif

void func_m003_03C84(void) {
    func_m155_02BB0(sHome);
}

/* Keeps the member's heading, climb and speed from its velocity */
void func_m003_03CAC(Object *obj) {
    M003Member *m = obj->unk68;
    f32 flat;

    flat = obj->velocity.x * obj->velocity.x + obj->velocity.z * obj->velocity.z;
    m->unk1C = func_80049C84(obj->velocity.x, obj->velocity.z);
    m->unk1E = func_80049C84(obj->velocity.y, func_80097140(flat));
    m->unk20 = func_80097140(obj->velocity.y * obj->velocity.y + flat);
}

/* Pushes the member `speed` the way `angle` faces and keeps its heading and speed */
void func_m003_03D44(s16 angle, f32 speed) {
    sObj->velocity.x -= func_80049C34(angle) * speed;
    sObj->velocity.z -= func_80049C30(angle) * speed;
    sMember->unk1C = func_80049C84(sObj->velocity.x, sObj->velocity.z);
    sMember->unk20 = func_80097140(sObj->velocity.x * sObj->velocity.x + sObj->velocity.z * sObj->velocity.z);
}

/* The distance between two points on the ground plane */
f32 func_m003_03E20(f32 x1, f32 z1, f32 x2, f32 z2) {
    f32 dx = x1 - x2;
    f32 dz = z1 - z2;

    return func_80097140(dx * dx + dz * dz);
}

/* Its square */
f32 func_m003_03E68(f32 x1, f32 z1, f32 x2, f32 z2) {
    f32 dx = x1 - x2;
    f32 dz = z1 - z2;

    return dx * dx + dz * dz;
}

/*
 * Whether the segments (x1, y1)-(x2, y2) and (x3, y3)-(x4, y4) cross: 0 no, 2 collinear, 1 yes (the
 * crossing point, rounded, in *x and *y if x is not NULL). The usual integer test: each segment's line
 * equation must give the other segment's ends opposite signs.
 */
s32 func_m003_03E90(s32 x1, s32 y1, s32 x2, s32 y2, s32 x3, s32 y3, s32 x4, s32 y4, s16 *x, s16 *y) {
    s32 a1, a2, b1, b2, c1, c2;
    s32 r1, r2, r3, r4;
    s32 denom, offset, num;

    a1 = y2 - y1;
    b1 = x1 - x2;
    c1 = x2 * y1 - x1 * y2;
    r3 = a1 * x3 + b1 * y3 + c1;
    r4 = a1 * x4 + b1 * y4 + c1;
    if (r3 != 0 && r4 != 0 && (r3 ^ r4) >= 0) {
        return 0;
    }
    a2 = y4 - y3;
    b2 = x3 - x4;
    c2 = x4 * y3 - x3 * y4;
    r1 = a2 * x1 + b2 * y1 + c2;
    r2 = a2 * x2 + b2 * y2 + c2;
    if (r1 != 0 && r2 != 0 && (r1 ^ r2) >= 0) {
        return 0;
    }
    denom = a1 * b2 - a2 * b1;
    if (denom == 0) {
        return 2;
    }
    if (x != NULL) {
        offset = denom < 0 ? -denom / 2 : denom / 2;
        num = b1 * c2 - b2 * c1;
        *x = (num < 0 ? num - offset : num + offset) / denom;
        num = a2 * c1 - a1 * c2;
        *y = (num < 0 ? num - offset : num + offset) / denom;
    }
    return 1;
}

/* Stretches the vector (x, y, z) to length `len` if it is shorter (and not zero) (called from 07E88) */
static void func_m003_040FC(s16 *x, s16 *y, s16 *z, f32 len) {
    f32 cur = func_80097140(*x * *x + *y * *y + *z * *z);
    f32 nx;
    f32 ny;
    f32 nz;

    if (cur != 0.0f && cur < len) {
        nx = *x / cur * len;
        ny = *y / cur * len;
        nz = *z / cur * len;
        *x = nx;
        *y = ny;
        *z = nz;
    }
}

extern s32 rl_m003_1976C[]; /* per mission kind: a bit per kind it may replace */
extern s32 func_m146_00CD8(s32 kind);

/* Gives the current member a new mission, if its present one may be replaced by it */
s32 func_m003_04260(s32 mission, s32 kind, u8 arg2, u8 arg3, u8 arg4) {
    s32 mask = rl_m003_1976C[kind];

    if (((1 << kind) & 0x18000) && sBody->unk2B >= 5) {
        return FALSE;
    }
    if (sBodyIndex == 0x31 && !func_m146_00CD8(kind)) {
        return FALSE;
    }
    if (kind != sMember->unk1A) {
        if ((1 << sMember->unk1A) & mask) {
            sMember->mission = mission;
            sMember->unk1A = kind;
            sMember->unk1B = 1;
            sMember->node = arg2;
            sMember->unk51 = arg3;
            sMember->unk52 = arg4;
            return TRUE;
        }
        return FALSE;
    }
    return FALSE;
}

/* Ends the current member's mission (1: whatever it is) */
void func_m003_04398(s32 mission, s32 arg1) {
    if (mission == 1 || mission == sMember->mission) {
        sMember->unk1A = 0;
        sMember->unk1B = 0;
        sMember->mission = 0;
        sMember->unk4A = arg1;
    }
}

/* Whether the member may go from its current animation kind to `kind` (module m003, 0x043FC). */
static s32 troop_anim_kind_allowed(s32 kind) {
    s32 mask = rl_m003_197D4[kind];

    return mask & (1 << sMember->unk4B);
}

/* A member's animation entries (by its troop's body), or the first ones */
M003Anim *func_m003_04428(Object *obj) {
    M003Member *m = obj->unk68;
    Object *home;
    M003Home *h;

    if (m == NULL) {
        return NULL;
    }
    home = m->home;
    if (home != NULL) {
        h = home->unk68;
        return &rl_m003_17DB8[rl_m003_19278[troop_slot_get(h->kind) * 2]] + m->animSet;
    }
    return rl_m003_17DB8;
}


/* The current member's animation speed: its first animation entry's unk0, scaled (module m003, 0x044B4). */
static f32 troop_anim_speed(void) {
    return func_m003_04428(sObj)->unk0 * 0.0001f;
}

/* The level entry of a lost body part (size 0x14) */
typedef struct M003PartEntry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[0xC - 0xA];
    /* 0x0C */ Object * N64P owner;
    /* 0x10 */ u8 unk10;
    /* 0x11 */ u8 unk11;
    /* 0x12 */ u8 kind;
} M003PartEntry;

extern s32 gMainPoolFreeBytes;
extern void func_m003_058A4(Object *obj);

/*
 * The member loses the body part the last hit took off: a flying piece of it is spawned if there's memory.
 * (The declaration order puts part's spill at the ROM's 0x48; the zero local keeps the ROM's `+ 0.0f` adds;
 * the hit part is read again for the index test, as the ROM does.)
 */
static void func_m003_044F4(Object *obj) {
    Object *piece;
    M003BodyPart *part;
    u16 bit;
    M003PartEntry entry;
    f32 zero;
    u8 index;
    M003Member *m;

    m = obj->unk68;
    part = &sBody->parts[sBody->hitPart];
    bit = 1 << part->bit;
    if ((index = sBody->hitPart) == 7) {
        return;
    }
    if ((m->lostParts & bit) || m->unk55 != 0) {
        return;
    }
    m->lostParts |= bit;
    m->partLost = TRUE;
    func_m003_058A4(obj);
    if (gMainPoolFreeBytes > 0xC000) {
        entry.objectID = 0x89;
        entry.size = 0x14;
        entry.unk3 = 0;
        entry.x = 0;
        entry.y = 0;
        entry.z = 0;
        entry.unk10 = part->unk4;
        entry.unk11 = part->unk5;
        entry.owner = sObj;
        entry.kind = part->kind;
        piece = func_80005F14(&entry, 1);
        if (piece != NULL) {
            zero = 0.0f;
            if (piece) {
            }
            piece->velocity.x += zero;
            piece->velocity.y += zero;
            piece->velocity.z += zero;
        }
    }
}

/* Bits of the member's word at 0x4 (04614).
   Port: bit6 and bit5 are bits of the member's group byte, which a host build declares in IDO's bit order
   (M003Group); so a host build (PORT_HOST) declares that byte's fields here in reverse too (see M003Flags4).
   Under IDO it is the original declaration (the ROM is unchanged). */
#ifdef PORT_HOST
typedef struct M003Word4 {
    u32 pad31 : 20;
    u32 bit11 : 1;
    u32 bit10 : 1;
    u32 pad9 : 2;
    u32 rest : 5; /* the group byte from here, in IDO's bit order */
    u32 bit5 : 1; /* (M003Group's aim1On) */
    u32 bit6 : 1; /* (M003Group's aim0On) */
    u32 pad7 : 1;
} M003Word4;
#else
typedef struct M003Word4 {
    u32 pad31 : 20;
    u32 bit11 : 1;
    u32 bit10 : 1;
    u32 pad9 : 3;
    u32 bit6 : 1;
    u32 bit5 : 1;
    u32 rest : 5;
} M003Word4;
#endif

/*
 * Picks one of the current body's animation entries of kind `anim` at random, by weight; -1 if there is
 * none. Kinds 5 and 6 follow the home's flags (0x2 / 0x8000), and kind 5 becomes 0xC or 0x34 by two of the
 * member's bits. Unless `arg1`, the member's unkA records the kind (module m003, 0x04614).
 * NOT PORTABLE: a body with more than 8 entries of the kind writes `list` past its end. In IDO's frame that runs
 * over the declared words above it (forced, first, count, a), which the pick does not read back from memory if
 * those locals are in registers, as at -O2 they are expected to be: so the ROM picks as with a longer list. A host
 * frame puts other things there (in the i686 build the saved registers: its callers' registers change). With
 * PORT_FIX_UB (stage2.py --fix-ub) the host's twin below has room for every entry (the same code otherwise).
 */
#if defined(PORT_HOST) && defined(PORT_FIX_UB)
static s32 troop_anim_pick(s32 anim, s32 arg1) {
    M003Anim *a;
    s32 count;
    s32 first;
    s32 forced;
    u8 list[256];
    s32 n;
    s32 i;
    s32 weights;

    first = rl_m003_19278[sBodyIndex * 2];
    count = rl_m003_19278[sBodyIndex * 2 + 1];
    a = &rl_m003_17DB8[first];
    i = 0;
    n = 0;
    weights = 0;
    forced = 0;
    if (sHomeData == NULL) {
        return -1;
    }
    if (anim == 5 || anim == 6) {
        if ((sHomeData->flags & 2) && (sHomeData->flags & 0x8000)) {
            return -1;
        }
        if (sHomeData->flags & 2) {
            anim = 6;
            forced = 1;
        }
        if (sHomeData->flags & 0x8000) {
            anim = 5;
            forced = 1;
        }
    }
    if (anim == 5 && arg1 == 0) {
        if (((M003Word4 *) &sMember->unk4)->bit6 == 1 && !((M003Word4 *) &sMember->unk4)->bit5) {
            anim = 0xC;
        } else if (((M003Word4 *) &sMember->unk4)->bit6 == 0 && ((M003Word4 *) &sMember->unk4)->bit5 == 1) {
            anim = 0x34;
        }
    }
    for (; i < count; i++, a++) {
        if (anim == a->anim || (!forced && anim == a->unk3)) {
            if ((((M003Word4 *) &sMember->unk4)->bit11 == 0 && a->unk4_22 != 2) ||
                (((M003Word4 *) &sMember->unk4)->bit11 != 0 && a->unk4_22 != 1)) {
                if (a->unk3 != 0x3C || !((M003Interact *) sObj->interactObj)->unk8_29) {
                    if (a->unk3 != 0x3D || ((M003Interact *) sObj->interactObj)->unk8_29) {
                        list[n++] = i;
                        weights += a->weight;
                    }
                }
            }
        }
    }
    switch (n) {
        case 0:
            return -1;
        case 1:
            if (arg1 == 0) {
                sMember->unkA = anim;
            }
            return list[0];
        default:
            if (arg1 == 0) {
                sMember->unkA = anim;
            }
            weights = func_80048E2C(1, weights);
            i = n;
            while (i--) {
                weights -= rl_m003_17DB8[list[i] + first].weight;
                if (weights <= 0) {
                    return list[i];
                }
            }
            return list[func_80048E2C(0, n - 1)];
    }
}
#else
static s32 troop_anim_pick(s32 anim, s32 arg1) {
    M003Anim *a;
    s32 count;
    s32 first;
    s32 forced;
    u8 list[8]; /* (the frame fits 8 entries) */
    s32 n;
    s32 i;
    s32 weights;

    first = rl_m003_19278[sBodyIndex * 2];
    count = rl_m003_19278[sBodyIndex * 2 + 1];
    a = &rl_m003_17DB8[first];
    i = 0;
    n = 0;
    weights = 0;
    forced = 0;
    if (sHomeData == NULL) {
        return -1;
    }
    if (anim == 5 || anim == 6) {
        if ((sHomeData->flags & 2) && (sHomeData->flags & 0x8000)) {
            return -1;
        }
        if (sHomeData->flags & 2) {
            anim = 6;
            forced = 1;
        }
        if (sHomeData->flags & 0x8000) {
            anim = 5;
            forced = 1;
        }
    }
    if (anim == 5 && arg1 == 0) {
        if (((M003Word4 *) &sMember->unk4)->bit6 == 1 && !((M003Word4 *) &sMember->unk4)->bit5) {
            anim = 0xC;
        } else if (((M003Word4 *) &sMember->unk4)->bit6 == 0 && ((M003Word4 *) &sMember->unk4)->bit5 == 1) {
            anim = 0x34;
        }
    }
    for (; i < count; i++, a++) {
        if (anim == a->anim || (!forced && anim == a->unk3)) {
            if ((((M003Word4 *) &sMember->unk4)->bit11 == 0 && a->unk4_22 != 2) ||
                (((M003Word4 *) &sMember->unk4)->bit11 != 0 && a->unk4_22 != 1)) {
                if (a->unk3 != 0x3C || !((M003Interact *) sObj->interactObj)->unk8_29) {
                    if (a->unk3 != 0x3D || ((M003Interact *) sObj->interactObj)->unk8_29) {
                        list[n++] = i;
                        weights += a->weight;
                    }
                }
            }
        }
    }
    switch (n) {
        case 0:
            return -1;
        case 1:
            if (arg1 == 0) {
                sMember->unkA = anim;
            }
            return list[0];
        default:
            if (arg1 == 0) {
                sMember->unkA = anim;
            }
            weights = func_80048E2C(1, weights);
            i = n;
            do { /* FAKE (permuter): a no-op loop around the pick; without it the dead counter copy takes v0 */
                while (i--) {
                    weights -= rl_m003_17DB8[list[i] + first].weight;
                    if (weights <= 0) {
                        return list[i];
                    }
                }
                return list[func_80048E2C(0, n - 1)];
            } while (0);
    }
}
#endif

/*
 * Starts animation `index` of the member's body (asked for as kind `anim`); with `adjust`, some bodies
 * swap in other entries for kinds 0x21, 0x25, 0x16 and 0x19. Returns the index started, or -1 (module m003, 0x04968).
 */
static s32 troop_anim_start(s32 index, s32 anim, s32 adjust) {
    M003Anim *a;
    s32 r;

    if (sBodyIndex == 0x13) {
        return index;
    }
    if (adjust) {
        if ((anim == 0x21 || anim == 0x25) &&
            (sBodyIndex == 1 || sBodyIndex == 5 || sBodyIndex == 0xD || sBodyIndex == 0xE || sBodyIndex == 0xF ||
             sBodyIndex == 0x16)) {
            if (((M003Interact *) sObj->interactObj)->unk8_29 || ((M003Interact *) sObj->interactObj)->part == 0) {
                index = 8;
            } else {
                index = (((M003Interact *) sObj->interactObj)->part - 1) << 1;
            }
        } else if ((anim == 0x16 || anim == 0x19) &&
                   (sBodyIndex == 1 || sBodyIndex == 5 || sBodyIndex == 0xD || sBodyIndex == 0x16)) {
            if (((M003Interact *) sObj->interactObj)->unk8_29) {
                index = 0x17;
            } else {
                index = 0x1A;
            }
        } else if (sBodyIndex == 6) {
            if (anim == 0x21) {
                index = 2;
                if ((sHomeData->unk34 & 3) == 2 ||
                    ((sHomeData->unk34 & 3) == 3 && !((M003Interact *) sObj->interactObj)->unk8_29)) {
                    index = 0;
                }
            } else if (anim == 0x16 || anim == 0x19) {
                if (((M003Interact *) sObj->interactObj)->unk8_29) {
                    index = 0xF;
                } else {
                    index = 0x12;
                }
            }
        }
    }
    if (anim == 1 && sHomeData->unk30 == 3) {
        r = troop_anim_pick(0x3B, 1);
        if (r != -1) {
            index = r;
        }
    }
    a = &rl_m003_17DB8[rl_m003_19278[sBodyIndex * 2] + index];
    sMember->unk56 = a->unk4_11;
    if (sBodyIndex == 0x20 && sMember->unkAC != NULL) {
        func_800079B8(sMember->unkAC);
        sMember->unkAC = NULL;
    }
    sObj->particleEmittersEnabled = 0;
    if (a->unk4_22 == 3) {
        func_m003_044F4(sObj);
    }
    if (!(sHomeData->flags & 0x8000) && a->unk4_22 == 4 && func_80048E2C(1, 3) == 1) {
        func_m003_044F4(sObj);
    }
    if (index == -1) {
        return -1;
    }
    obj_anim_set(sObj, index, 0.0f);
    sMember->unk60 = 0.0f;
    sMember->animSet = index;
    return index;
}

/* The body's word at 0x24 as bit fields.
   Port: under IDO unk5 is bit 5 of byte 0x27, which the port keeps in N64 order (see M003BodyFlags); so a host
   build (PORT_HOST) declares it where that bit lands in the host's little-endian word, as M003BodyFlags does.
   Under IDO it is the original declaration (the ROM is unchanged). */
#ifdef PORT_HOST
typedef struct M003Body24 {
    u32 pad0 : 29;
    u32 unk5 : 1;
    u32 pad30 : 2;
} M003Body24;
#else
typedef struct M003Body24 {
    u32 pad6 : 26;
    u32 unk5 : 1; /* animations 0x16 to 0x1F do not follow each other (04D08) */
    u32 pad0 : 5;
} M003Body24;
#endif
#define BODY24(b) ((M003Body24 *) &(b)->unk24)

/*
 * Starts the first of the member's animations anim1, anim2, anim3 (up to a 0) that its body has, for
 * animation kind `kind`; -1 if none can start now
 */
#ifdef NON_MATCHING
/*
 * Portable twin of the matching body below: the same code, but `last` starts at 0. When anim1 is 0 the loop
 * never runs and the ROM passes troop_anim_start whatever its stack word for `last` held (an unset read).
 */
s32 func_m003_04D08(s32 kind, s32 anim1, s32 anim2, s32 anim3) {
    s32 anims[3];
    s32 i;
    s32 index; /* also the result: index is dead once passed */
    s32 last = 0;

    if (!troop_anim_kind_allowed(kind)) {
        return -1;
    }
    anims[0] = anim3;
    anims[1] = anim2;
    anims[2] = anim1;
    index = -1;
    i = 2;
    if (anims[2] != 0) {
        do {
            last = anims[i];
            if (BODY24(sBody)->unk5 && last >= 0x16 && last < 0x20 && sMember->unkA >= 0x16 &&
                sMember->unkA < 0x20) {
                return -1;
            }
            if (last == sMember->unkA) {
                return -1;
            }
            if (sMember->unkA == 0x21 || sMember->unkA == 0x25) {
                return -1;
            }
            index = troop_anim_pick(anims[i], 0);
        } while (i-- && index == -1 && anims[i]);
    }
    index = troop_anim_start(index, last, 1);
    if (index != -1) {
        sMember->unk4B = kind;
    }
    return index;
}
#else
/* NOT PORTABLE: reads `last` unset when anim1 is 0 (as the ROM does); the port builds the twin above */
s32 func_m003_04D08(s32 kind, s32 anim1, s32 anim2, s32 anim3) {
    s32 anims[3];
    s32 i;
    s32 index; /* also the result: index is dead once passed */
    s32 last;

    if (!troop_anim_kind_allowed(kind)) {
        return -1;
    }
    anims[0] = anim3;
    anims[1] = anim2;
    anims[2] = anim1;
    if (kind && anim2 && anim3) {} /* no code: splits blocks as the ROM's registers need */
    index = -1;
    i = 2;
    if (anims[2] != 0) {
        if (anim2) {} /* no code */
        do {
            last = anims[i];
            if (BODY24(sBody)->unk5 && last >= 0x16 && last < 0x20 && sMember->unkA >= 0x16 &&
                sMember->unkA < 0x20) {
                return -1;
            }
            if (last == sMember->unkA) {
                return -1;
            }
            if (sMember->unkA == 0x21 || sMember->unkA == 0x25) {
                return -1;
            }
            index = troop_anim_pick(anims[i], 0);
        } while (i-- && index == -1 && anims[i]);
    }
    index = troop_anim_start(index, last, 1);
    if (index != -1) {
        sMember->unk4B = kind;
    }
    return index;
}
#endif

/* Starts animation `index` of the member's body, unless it may not move now; returns what 04968 does */
s32 func_m003_04EC4(s32 arg0, s32 index) {
    s32 anim = rl_m003_17DB8[rl_m003_19278[sBodyIndex * 2] + index].anim;
    s32 result;

    if (!troop_anim_kind_allowed(arg0)) {
        return -1;
    }
    if (sMember->unkA == 0x21 || sMember->unkA == 0x25) {
        return -1;
    }
    result = troop_anim_start(index, anim, 0);
    if (result != -1) {
        sMember->unk4B = arg0;
    }
    return result;
}

/* Moves the member's animation of kind `kind` on; returns what the animation step returns, or 0 */
s32 func_m003_04F88(s32 kind, f32 speed) {
    s32 result = 0;
    M003Anim *anims;
    Object **flash;

    if (kind == sMember->unk4B) {
        anims = func_m003_04428(sObj);
        sMember->unk60 = sObj->unk28;
        result = obj_anim_frame_advance(sObj, troop_anim_speed() * speed, sUpdateRate);
        if (result) {
            if (sHomeData->kind == 0xBD) {
                flash = &sMember->unkA8;
                sObj->particleEmittersEnabled = 0;
                if (*flash != NULL) {
                    func_800079B8(*flash);
                    *flash = NULL;
                }
            }
            if (sMember->unkA6 > 0) {
                if (anims->unk4_11 && sMember->unk56 != 0) {
                    if (sMember->unk56 != 15) {
                        sMember->unk56--;
                    }
                    return 0;
                }
                if (anims[1].anim == 0x35 && sMember->unk4B != 9) {
                    sMember->animSet++;
                    troop_anim_start(sMember->animSet, 0x35, 1);
                    return 0;
                }
            } else if (sMember->unk55 == 0) {
                sMember->unk55 = 1;
            }
        }
    }
    return result;
}

extern s32 rl_m003_19434; /* an animation entry forced on every member, or -1 */

/* Starts animation `anim` of kind `kind` on the current member, or keeps the one running */
s32 func_m003_0512C(s32 kind, f32 speed, s32 anim) {
    s32 index;
    M003Anim *e;

    if (!troop_anim_kind_allowed(kind)) {
        return 0;
    }
    if (kind == sMember->unk4B && anim == sMember->unkA) {
        if ((index = func_m003_04F88(sMember->unk4B, speed)) == 0) {
            return index;
        }
    }
    if (rl_m003_19434 != -1) {
        sMember->unkA = anim;
        index = rl_m003_19434;
    } else {
        index = troop_anim_pick(anim, 0);
    }
    if (index == -1) {
        return 0;
    }
    e = &rl_m003_17DB8[index];
    if (e->unk4_11) {
        sMember->unk56 = e->unk3 & 0x7F;
    }
    if (index != sMember->animSet) {
        troop_anim_start(index, anim, 1);
    }
    sMember->unk4B = kind;
    return 0;
}

/* What a player keeps in obj->unk68 (only what is used here) */
typedef struct M003Player {
    /* 0x000 */ u8 pad0[0x10D];
    /* 0x10D */ u8 riding;
    /* 0x10E */ u8 pad10E[0x50C - 0x10E];
    /* 0x50C */ Object * N64P vehicle;
} M003Player;

extern Object **func_8000E464(s32 *count); /* the players */

/* The player (or the player's vehicle) nearest (x, y, z) (module m003, 0x0527C). */
static s32 troop_player_nearest(f32 x, f32 y, f32 z) {
    f32 best = 5.0e9f;
    Object *nearest = NULL;
    Object **players;
    s32 count;
    Object *obj;
    M003Player *data;
    f32 d;

    players = func_8000E464(&count);
    while (count--) {
        obj = *players++;
        data = obj->unk68;
        d = point_distance_squared(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, x, y, z);
        if (d < best) {
            best = d;
            nearest = obj;
        }
        if (data->riding) {
            obj = data->vehicle;
            d = point_distance_squared(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, x, y,
                                       z);
            if (d < best) {
                best = d;
                nearest = obj;
            }
        }
    }
    return (s32) nearest;
}

s32 func_m003_053C4(void) {
    return sClosestPlayer;
}

extern void func_m140_00000(Object *obj);

/* Sets who the member blames for its hits, unless it already has someone (module m003, 0x053D4). */
static void troop_blame_set(Object *obj) {
    M003Member *m = obj->unk68;

    if (m->shotBy == 0) {
        if (obj->objectID == 0x8D) {
            func_m140_00000(obj);
        } else if (sHomeData->unk91 & 1) {
            m->shotBy = sClosestPlayer;
        } else {
            m->shotBy = 0;
        }
    }
}

/* Makes obj the member being processed; returns whether it is an active member with a body */
s32 func_m003_05450(Object *obj) {
    sMember = NULL;
    sHome = (Object *) sMember;
    sHomeData = NULL;
    sObj = obj;
    if (sObj == NULL) {
        return FALSE;
    }
    sMember = sObj->unk68;
    if (sMember->group < 0) {
        return FALSE;
    }
    sHome = sMember->home;
    if (sHome == NULL) {
        return FALSE;
    }
    sHomeData = sHome->unk68;
    sClosestPlayer = troop_player_nearest(sObj->trans.x_position, sObj->trans.y_position, sObj->trans.z_position);
    troop_blame_set(sObj);
    sShotBy = sMember->shotBy;
    troop_spawn_context_set(sObj, sHome);
    func_m154_017E8(sHome);
    return func_m003_0D2C0(sObj) != 0;
}

/* Makes a troop's home (and its first member, if any) the one being processed (module m003, 0x0556C). */
static void troop_select(Object *home) {
    sHome = home;
    sHomeData = home->unk68;
    if ((sObj = sHomeData->first) != NULL) {
        sMember = sObj->unk68;
        sShotBy = sMember->shotBy;
        sClosestPlayer = troop_player_nearest(sObj->trans.x_position, sObj->trans.y_position, sObj->trans.z_position);
    } else {
        sMember = NULL;
        sShotBy = 0;
        sClosestPlayer = troop_player_nearest(sHome->trans.x_position, sHome->trans.y_position, sHome->trans.z_position);
    }
    troop_spawn_context_set(sObj, sHome);
    func_m154_017E8(sHome);
}

/* The points before and after `point` round the region's edge */
static void func_m003_05650(M003Region *region, u8 point, u8 *prev, u8 *next) {
    *prev = point - 1;
    *next = point + 1;
    if (point == 0) {
        *prev = region->numEdges - 1;
        return;
    }
    if (point == region->numEdges - 1) {
        *next = 0;
    }
}

/* Region `index`, or NULL before the regions are loaded */
M003Region *func_m003_0569C(s32 index) {
    return sRegions ? &sRegions[index] : NULL;
}

s32 func_m003_056D4(M003Region *region) {
    return region - sRegions;
}

/* The region (after the first) that a point is in, or 0 */
s32 func_m003_056F4(s16 x, s16 z) {
    s32 i = sRegionCount - 1;
    M003Region *region = &sRegions[1];

    while (i-- > 0) {
        if (region->data != NULL && func_m003_16F44(x, z, region)) {
            return region - sRegions;
        }
        region++;
    }
    return 0;
}

/* Whether another member of the troop is within the current member's radius of a point */
s32 func_m003_057CC(f32 x, f32 z) {
    Object *obj = sHomeData->first;
    f32 radius = ((M003Interact *) sObj->interactObj)->radius * ((M003Interact *) sObj->interactObj)->radius;
    M003Member *m;

    while (obj != NULL) {
        m = obj->unk68;
        if (obj != sObj && func_m003_03E68(obj->trans.x_position, obj->trans.z_position, x, z) <= radius) {
            return TRUE;
        }
        obj = m->next;
    }
    return FALSE;
}

/* An object header, as 058A4, 0C1A0 and 0C324 use it */
typedef struct M003TargetHeader {
    /* 0x00 */ u8 pad0[0x14];
    /* 0x14 */ u16 flags; /* 0x80: (0C324) */
    /* 0x16 */ u8 pad16[0x1E - 0x16];
    /* 0x1E */ s8 useOrigin; /* aim at the object itself, not its interaction centre; 4: not drawn here (058A4) */
} M003TargetHeader;

/* A model instance, as 058A4 draws it */
typedef struct M003DrawModel {
    /* 0x00 */ u8 pad0[0x11];
    /* 0x11 */ u8 numTexAnims;
    /* 0x12 */ u8 pad12[0x4E - 0x12];
    /* 0x4E */ s8 animated;
} M003DrawModel;

typedef struct M003DrawInst {
    /* 0x00 */ M003DrawModel * N64P model;
    /* 0x04 */ u8 pad4[0xA - 0x4];
    /* 0x0A */ s8 unkA; /* frames since it was last drawn */
    /* 0x0B */ s8 unkB; /* the matrix buffer in use */
    /* 0x0C */ u8 padC[0x10 - 0xC];
    /* 0x10 */ void * N64P unk10[2];
    /* 0x18 */ u8 pad18[0x68 - 0x18];
    /* 0x68 */ f32 * N64P unk68;
} M003DrawInst;

/* A level object entry built on the stack (the member's fire object) */
typedef struct M003FireEntry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 unkA;
    /* 0x0B */ u8 unkB;
    /* 0x0C */ u8 unkC;
    /* 0x0D */ u8 padD[0x10 - 0xD];
} M003FireEntry;

extern void func_8003D21C(M003DrawInst *inst, M003DrawModel *model, Object *obj, f32 a, f32 b);
extern void func_800221F0(Object *obj, M003DrawInst *inst, void *shading, void *arg3);
extern void obj_tex_animate(Object *obj, M003DrawModel *model, M003DrawInst *inst, s32 frames);
extern s32 track_light_create(f32 x, f32 y, f32 z, f32 arg3, f32 arg4, s32 r, s32 g, s32 b);
extern void track_light_set_position(s32 light, f32 x, f32 y, f32 z);
extern void track_light_off(s32 light);
extern void func_8002179C(s32 handle);
extern s32 func_800210A4(Object *obj, LightParams *params);
extern void func_800212E4(s32 handle);
extern void func_800212D0(s32 handle);
/* .data (still assembly) */
#define sData1A3C (*(s32 *) (rl_m003_17A10 + 0x1A3C))

/*
 * Draws the member's model, and keeps its lights (and its fire object) in step with it. (While it burns or is
 * shocked, all three light coordinates are read from centre[0], as in the ROM.)
 */
void func_m003_058A4(Object *obj) {
    M003Member *m;
    M003DrawInst *inst;
    M003DrawModel *model;
    f32 x;
    f32 y;
    f32 z;
    Object *fire;
    M003Home *h;

    m = obj->unk68;
    if (((M003TargetHeader *) obj->header)->useOrigin == 4) {
        return;
    }
    inst = obj->modelInstances[obj->modelIndex];
    if (inst->unkA) {
        model = inst->model;
        if (model->animated) {
            func_8003D21C(inst, model, obj, 1.0f, 0.0f);
            func_800221F0(obj, inst, obj->shading, inst->unk10[inst->unkB]);
        } else {
            if (model->numTexAnims) {
                inst->unkB = 1 - inst->unkB;
            }
            func_800221F0(obj, inst, obj->shading, inst->unk10[inst->unkB]);
        }
        if (model->numTexAnims > 0) {
            obj_tex_animate(obj, model, inst, inst->unkA);
        }
        inst->unkA = 0;
    }
    if (m->home != NULL && (h = m->home->unk68)->kind == 0x70) {
        fire = m->unkA8;
        x = inst->unk68[0];
        y = inst->unk68[1];
        z = inst->unk68[2];
        if (((M003Word4 *) &m->unk4)->bit11) {
            if (fire != NULL) {
                func_800079B8(fire);
                m->unkA8 = NULL;
            }
            if (m->light != 0 && !((M003Word4 *) &m->unk4)->bit10) {
                track_light_off(m->light);
                m->light = 0;
            }
            if (m->unkC4 != 0 && !((M003Word4 *) &m->unk4)->bit10) {
                func_8002179C(m->unkC4);
                m->unkC4 = 0;
            }
        } else {
            if (fire != NULL) {
                fire->trans.x_position = x;
                fire->trans.y_position = y;
                fire->trans.z_position = z;
            } else {
                M003FireEntry entry;

                entry.objectID = 0x76;
                entry.size = 0xE;
                entry.unk3 = 0;
                entry.x = x;
                entry.y = y;
                entry.z = z;
                entry.unkC = 0;
                entry.unkA = 0x28;
                entry.unkB = 8;
                if ((fire = func_80005F14(&entry, 1)) != NULL) {
                    fire->level_entry = NULL;
                    m->unkA8 = fire;
                }
            }
            if (m->light != 0) {
                track_light_set_position(m->light, x, y, z);
            } else if ((m->light = track_light_create(x, y, z, 150.0f, 100.0f, 0xFF, 0xE0, 0)) != 0) {
                track_light_set_position(m->light, x, y, z);
            }
            if (m->unkC4 == 0) {
                LightParams p;

                p.type = 1;
                p.unk1 = 3;
                p.flags = 0x71;
                p.unk3 = 0;
                p.unk4 = 0;
                p.unk6 = x;
                p.unk8 = y;
                p.unkA = z;
                p.radius = 0xA0;
                p.radius2 = 0xA0;
                p.r = 0xFF;
                p.g = 0xFF;
                p.b = 0;
                p.a = 0xFF;
                p.unk14 = -1;
                p.unk16 = 0;
                p.unk17 = 0;
                m->unkC4 = func_800210A4(obj, &p);
            }
        }
    }
    if (m->onFire) {
        x = ((M003Interact *) obj->interactObj)->centre[0];
        y = ((M003Interact *) obj->interactObj)->centre[0];
        z = ((M003Interact *) obj->interactObj)->centre[0];
        if (m->light != 0) {
            track_light_set_position(m->light, x, y, z);
        } else if ((m->light = track_light_create(x, y, z, 250.0f, 125.0f, 0xFF, 0xC0, 0)) != 0) {
            track_light_set_position(m->light, x, y, z);
        }
        if (m->unkC4 == 0) {
            LightParams p;

            p.type = 1;
            p.unk1 = 3;
            p.flags = 0x71;
            p.unk3 = 0;
            p.unk4 = 0;
            p.unk6 = x;
            p.unk8 = y;
            p.unkA = z;
            p.radius = 0xA0;
            p.radius2 = 0xA0;
            p.r = 0xFF;
            p.g = 0xD2;
            p.b = 0x96;
            p.a = 0xFF;
            p.unk14 = -1;
            p.unk16 = 0;
            p.unk17 = 0;
            m->unkC4 = func_800210A4(obj, &p);
        }
        m->unk6_2 = 1;
    } else if (FLAGS8(m)->shocked) {
        x = ((M003Interact *) obj->interactObj)->centre[0];
        y = ((M003Interact *) obj->interactObj)->centre[0];
        z = ((M003Interact *) obj->interactObj)->centre[0];
        FLAGS8(m)->unk24 = 3;
        if (sData1A3C) {
            if (m->light != 0) {
                track_light_set_position(m->light, x, y, z);
            } else if ((m->light = track_light_create(x, y, z, 250.0f, 125.0f, 0, 0xD4, 0xFF)) != 0) {
                track_light_set_position(m->light, x, y, z);
            }
        } else {
            if (m->light != 0) {
                track_light_off(m->light);
            }
            m->light = 0;
        }
        if (m->unkC4 == 0) {
            LightParams p;

            p.type = 1;
            p.unk1 = 3;
            p.flags = 0x71;
            p.unk3 = 0;
            p.unk4 = 0;
            p.unk6 = x;
            p.unk8 = y;
            p.unkA = z;
            p.radius = 0xA0;
            p.radius2 = 0xA0;
            p.r = 0;
            p.g = 0xD4;
            p.b = 0xFF;
            p.a = 0xFF;
            p.unk14 = -1;
            p.unk16 = 0;
            p.unk17 = 0;
            m->unkC4 = func_800210A4(obj, &p);
        }
        if (sData1A3C) {
            if (m->unkC4 != 0) {
                func_800212E4(m->unkC4);
            }
        } else if (m->unkC4 != 0) {
            func_800212D0(m->unkC4);
        }
        m->unk6_2 = 1;
    }
}

/* A model instance as used here */
typedef struct M003Model {
    /* 0x00 */ u8 pad0[0x2D];
    /* 0x2D */ u8 numJoints;
    /* 0x2E */ u8 pad2E;
    /* 0x2F */ u8 unk2F; /* 0: its members' lost parts are not thrown off (10600) */
} M003Model;

typedef struct M003ModelInst {
    /* 0x00 */ M003Model * N64P model;
    /* 0x04 */ u8 pad4[0xA - 0x4];
    /* 0x0A */ s8 unkA; /* the joints need updating */
    /* 0x0B */ u8 padB[0x68 - 0xB];
    /* 0x68 */ Vec3f * N64P joints;
} M003ModelInst;

extern void func_m003_058A4(Object *obj);

/* Where joint `joint` of the current member's model is (or its hit centre) */
void func_m003_0609C(s32 joint, f32 *x, f32 *y, f32 *z) {
    M003ModelInst *inst;
    M003Model *model;

    inst = sObj->modelInstances[sObj->modelIndex];
    if (inst == NULL) {
        goto centre;
    }
    if (inst->unkA != 0) {
        func_m003_058A4(sObj);
    }
    model = inst->model;
    if (joint >= model->numJoints) {
        goto centre;
    }
    if (inst->joints != NULL) {
        *x = inst->joints[joint].x;
        *y = inst->joints[joint].y;
        *z = inst->joints[joint].z;
    }
    return;
centre:
    *x = ((M003Interact *) sObj->interactObj)->centre[0];
    *y = ((M003Interact *) sObj->interactObj)->centre[1];
    *z = ((M003Interact *) sObj->interactObj)->centre[2];
}

/*
 * The first path group no troop home uses, or -1. (The search starts from the count left by the loop,
 * -1, as the original does.) Called from 01EB8.
 */
static s32 func_m003_061FC(void) {
    s32 count;
    Object **homes;
    s32 used;

    homes = troop_list_get(&count);
    used = 0;
    while (count--) {
        used |= 1 << ((M003Home *) homes[count]->unk68)->group;
    }
    for (; count < 32; count++) {
        if (!((1 << count) & used)) {
            return count;
        }
    }
    return -1;
}

extern s32 audspat_volume_at_distance(u16 kind, f32 *from, f32 *to); /* how loud a sound of a kind is from `from` at `to` */

/*
 * The event the current member notices: heard loudly enough (unk6 bit 0), or seen (bits 2 and 1: near enough
 * and within the troop's view angles); the nearest (kinds 2, 8 and 9 count as a quarter as far), on one
 * object the highest kind. NULL if none.
 */
M003Event *func_m003_062A0(void) {
    s32 i;
    M003Event *e;
    u32 best;
    s32 bestKind;
    Object *obj;
    M003Event *found;
    s16 turn;
    u32 dist;
    s32 heard;
    Object *foundObj;
    s32 loud;
    f32 from[3];
    f32 to[3];

    e = sEvents;
    best = -1;
    found = NULL;
    bestKind = -1;
    foundObj = NULL;
    i = 16;
    while (i--) {
        if (e->active != 0) {
            if ((obj = (Object *) (e->id & ~3)) != NULL && obj->freed) {
                e->active = 0;
                e++;
                continue;
            }
            if ((sHomeData->unk30 == 4 && e->unk7 == 9) || ((e->unk7 == 9 || e->unk7 == 8) && !sMember->headless) ||
                (sHomeData->unk32 == 0x11 && e->unk7 == 1)) {
                e++;
                continue;
            }
            heard = FALSE;
            dist = func_m003_03E68(sMember->earPos[0], sMember->earPos[2], e->x, e->z);
            turn = func_80049D80((s16) func_80049C84(sMember->earPos[0] - e->x, sMember->earPos[2] - e->z),
                                 sMember->unk9C);
            if (turn < 0) {
                turn = -turn;
            }
            if (e->unk6 & 1) {
                from[0] = e->x;
                from[1] = e->y;
                from[2] = e->z;
                to[0] = sMember->earPos[0];
                to[1] = sMember->earPos[1];
                to[2] = sMember->earPos[2];
                if (e->unk9 != 0) {
                    loud = audspat_volume_at_distance(e->unk9, from, to);
                } else {
                    loud = 0x40;
                }
                heard = loud >= sHomeData->unk21;
            }
            if (!heard && (e->unk6 & 4)) {
                u32 range = sHomeData->unk1F << 6;

                heard = dist < range * range && turn < sHomeData->unk20 * 91;
            }
            if (!heard && (e->unk6 & 2)) {
                u32 range = sHomeData->unk22 << 4;

                heard = dist < range * range && turn < sHomeData->unk23 * 91;
            }
            if (e->unk7 == 8 || e->unk7 == 2 || e->unk7 == 9) {
                dist >>= 2;
            }
            if (heard && dist <= best) {
                if (obj != NULL) {
                    if (obj == foundObj) {
                        if (bestKind < e->unk7) {
                            best = dist;
                            found = e;
                            bestKind = e->unk7;
                        }
                    } else {
                        best = dist;
                        found = e;
                        bestKind = e->unk7;
                        foundObj = obj;
                    }
                } else {
                    best = dist;
                    found = e;
                    bestKind = e->unk7;
                    foundObj = NULL;
                }
            }
        }
        e++;
    }
    return found;
}

/* The nearest event the member hears loudly enough (its loudness in *loudness), or NULL */
M003Event *func_m003_06754(Object *obj, f32 *loudness) {
    M003Member *m = obj->unk68;
    M003Event *e = sEvents;
    u32 best = -1;
    s32 i = 16;
    s32 loud;
    u32 dist;
    M003Event *found = NULL;
    f32 from[3];
    f32 to[3];

    *loudness = 0.0f;
    while (i--) {
        if (e->active != 0) {
            if ((e->id & ~3) != 0 && ((Object *) (e->id & ~3))->freed) {
                e->active = 0;
                e++;
                continue;
            }
            if (e->unk6 & 1) {
                from[0] = e->x;
                from[1] = e->y;
                from[2] = e->z;
                to[0] = m->earPos[0];
                to[1] = m->earPos[1];
                to[2] = m->earPos[2];
                loud = audspat_volume_at_distance(e->unk9, from, to);
                if (loud >= sHomeData->unk21) {
                    dist = func_m003_03E68(m->earPos[0], m->earPos[2], e->x, e->z);
                    if (dist <= best) {
                        found = e;
                        best = dist;
                        *loudness = loud;
                    }
                }
            }
        }
        e++;
    }
    return found;
}

/* Picks a new wander point for obj's member when the way ahead is blocked or the point is reached */
static void func_m003_069B0(Object *obj) {
    Object *saved = sObj;
    s32 blocked;
    M003Region *region;
    s32 i;
    s32 k;
    s32 d;
    s32 angle;
    f32 r;
    f32 x;
    f32 z;

    blocked = FALSE;
    if (func_m003_05450(obj)) {
        region = func_m003_0569C(sHomeData->unk7A);
        i = 6;
        do {
            k = i - 3;
            angle = (s16) (sObj->trans.rotation.y_rotation + (k << 12));
            if (k > 0) {
                d = k;
            } else {
                d = -k;
            }
            r = (5.0f - d) * ((M003Interact *) sObj->interactObj)->radius;
            x = sObj->trans.x_position - func_80049C34(angle) * r;
            z = sObj->trans.z_position - func_80049C30(angle) * r;
            if (func_m003_16F44(x, z, region) != 0 && func_m003_057CC(x, z) == 0) {
                blocked = TRUE;
                break;
            }
        } while (d = i, i--, d);
        if (func_m003_03E68(sObj->trans.x_position, sObj->trans.z_position, sMember->unk38, sMember->unk40) < 600.0f) {
            blocked = TRUE;
            sMember->wandering = FALSE;
        }
        if (blocked) {
            if (!sMember->wandering) {
                i = 4; do {
                    if (i == 4 && func_m003_16F44(((Object *) sClosestPlayer)->trans.x_position,
                                                  ((Object *) sClosestPlayer)->trans.z_position, region) != 0) {
                        d = func_80049C84(sObj->trans.x_position - ((Object *) sClosestPlayer)->trans.x_position,
                                          sObj->trans.z_position - ((Object *) sClosestPlayer)->trans.z_position);
                        angle = func_80048E2C(-6000, 6000) + d;
                    } else {
                        angle = func_80048E2C(-0x8000, 0x7FFF);
                    }
                    r = func_80048E2C(200, 1000);
                    x = sObj->trans.x_position - func_80049C34(angle) * r;
                    z = sObj->trans.z_position - func_80049C30(angle) * r;
                    if (func_m003_175E8(sObj->trans.x_position, sObj->trans.z_position, x, z, region, NULL, -1, 0xFF) == 0) {
                        sMember->unk38 = x;
                        sMember->unk40 = z;
                        sMember->wandering = TRUE;
                        func_m003_05450(saved);
                        return;
                    }
                } while (d = i, i--, d);
                sMember->unk38 = sObj->trans.x_position;
                sMember->unk40 = sObj->trans.z_position;
            }
        } else {
            sMember->wandering = FALSE;
        }
        func_m003_05450(saved);
    }
}

extern void troop_member_colours_get(Object *obj, u8 *r, u8 *g, u8 *b);
extern void func_m138_00000(Object *obj);
extern void func_m141_00084(Object *obj);
extern void func_m143_02394(Object *obj);
extern void func_m145_000D0(Object *obj);
extern void func_m146_00350(Object *obj);
extern void func_m151_00154(Object *obj);
extern void func_m155_02FD0(Object *obj, s32 order);

/*
 * Where member `index` of home's troop should stand (*x, *y, *z). The member's kind (the third colour byte)
 * may place it itself: at its object, at the one that shot it, mirrored round its object, or at a point its
 * behaviour picks. Otherwise the first colour byte picks a pattern round the home and the second its spacing.
 * row also carries case 5's angle; n the member count, then the angle of cases 6, 7 and 10; col the column
 * count, then the column (their lives do not overlap).
 */
void func_m003_06D28(Object *home, s32 index, f32 *x, f32 *y, f32 *z) {
    M003Home *hd;
    Object *obj;
    M003Member *m;
    s32 sine;
    s32 cosine;
    u8 shape;
    u8 spacing;
    u8 kind;
    s32 row;
    s32 n;
    f32 radius;
    s32 col;

    hd = home->unk68;
    obj = hd->first;
    sine = func_8004966C(home->trans.rotation.y_rotation) >> 8;
    cosine = func_80049668(home->trans.rotation.y_rotation) >> 8;
    troop_member_colours_get(home, &shape, &spacing, &kind);
    if (obj != NULL && !(m = obj->unk68)->unk0_28) {
        n = hd->unk0 - 1;
        while (n--) {
            if (index == m->unk15) {
                break;
            }
            obj = m->next;
            if (obj == NULL) {
                return;
            }
            m = obj->unk68;
        }
        m->unk0_7 = FALSE;
        if (m->unk4B >= 9) {
            *x = obj->trans.x_position;
            *y = obj->trans.y_position;
            *z = obj->trans.z_position;
            m->unk0_7 = TRUE;
            sObj->velocity.x = 0.0f;
            sObj->velocity.z = 0.0f;
            return;
        }
        switch (kind) {
            case 9:
            case 10:
            case 11:
            case 14:
            case 15:
            case 33:
                *x = obj->trans.x_position;
                *y = obj->trans.y_position;
                *z = obj->trans.z_position;
                m->unk0_7 = TRUE;
                return;
            case 6:
            case 7:
                *x = ((Object *) sShotBy)->trans.x_position;
                *y = ((Object *) sShotBy)->trans.y_position;
                *z = ((Object *) sShotBy)->trans.z_position;
                return;
            case 8:
                *x = obj->trans.x_position - (((Object *) sShotBy)->trans.x_position - obj->trans.x_position);
                *y = obj->trans.y_position - (((Object *) sShotBy)->trans.y_position - obj->trans.y_position);
                *z = obj->trans.z_position - (((Object *) sShotBy)->trans.z_position - obj->trans.z_position);
                if (!m->unk0_23) {
                    m->unk0_18 = TRUE;
                    m->unk0_23 = TRUE;
                    m->unk17 = 0;
                }
                return;
            case 13:
                func_m003_069B0(obj);
                *x = m->unk38;
                *y = m->unk3C;
                *z = m->unk40;
                return;
            case 16:
                switch (hd->kind) {
                    case 0xE1:
                        func_m151_00154(obj);
                        break;
                    case 0xF2:
                        func_m141_00084(obj);
                        break;
                    case 0x112:
                        func_m146_00350(obj);
                        break;
                    case 0x6D:
                        func_m138_00000(obj);
                        break;
                    case 0x2CE:
                        func_m143_02394(obj);
                        break;
                }
                *x = m->unk38;
                *y = m->unk3C;
                *z = m->unk40;
                return;
            case 18:
                func_m145_000D0(obj);
                *x = m->unk38;
                *y = m->unk3C;
                *z = m->unk40;
                return;
            case 17:
                func_m155_02FD0(obj, 0);
                *x = m->unk38;
                *y = m->unk3C;
                *z = m->unk40;
                return;
        }
    }
    *x = 0.0f;
    *y = 0.0f;
    *z = 0.0f;
    switch (shape) {
        case 0:
            break;
        case 1: /* a line ahead */
            *x = (spacing * sine * index) >> 8;
            *z = (spacing * cosine * index) >> 8;
            break;
        case 2: /* a square block */
            col = func_80097140(hd->count);
            if (col == 0) {
                break;
            }
            row = index / col;
            row = ((row & 1) ? 1 : -1) * ((row + 1) >> 1);
            col = index % col;
            *x = ((spacing * cosine * row) >> 8) + ((sine * spacing * col) >> 7);
            *z = ((-sine * spacing * row) >> 8) + ((cosine * spacing * col) >> 7);
            break;
        case 3: /* a line across, alternating sides */
            row = ((index & 1) ? 1 : -1) * ((index + 1) >> 1);
            *x = (spacing * cosine * row) >> 8;
            *z = (-sine * spacing * row) >> 8;
            break;
        case 4: /* a wedge */
            row = ((index & 1) ? 1 : -1) * ((index + 1) >> 1);
            *x = ((spacing * cosine * row) >> 8) + ((sine * spacing * index) >> 10);
            *z = ((-sine * spacing * row) >> 8) + ((cosine * spacing * index) >> 10);
            break;
        case 5: /* a circle */
            row = (0xFFFF / hd->count) * index;
            *x = func_80049C34(row) * (f32) (spacing * 4);
            *z = func_80049C30(row) * (f32) (spacing * 4);
            break;
        case 6:
        case 7: /* a ring as big as the troop needs */
            radius = (f32) (hd->unk0 * spacing) / 6.2831855f;
            if (radius < 80.0f) {
                radius = 80.0f;
            }
            n = (0x10000 / hd->unk0) * index;
            *x = func_80049C34(n) * radius;
            *z = func_80049C30(n) * radius;
            break;
        case 10: /* the same, one member fewer */
            radius = (f32) ((hd->unk0 - 1) * spacing) / 6.2831855f;
            if (radius < 80.0f) {
                radius = 80.0f;
            }
            n = (0x10000 / (hd->unk0 - 1)) * index;
            *x = func_80049C34(n) * radius;
            *z = func_80049C30(n) * radius;
            break;
        case 8: /* a square block stacked upwards */
            col = func_80097140(hd->count);
            if (col == 0) {
                break;
            }
            row = index / col;
            row = ((row & 1) ? 1 : -1) * ((row + 1) >> 1);
            col = index % col;
            *x = (spacing * cosine * row) >> 8;
            *y = spacing * col;
            *z = (-sine * spacing * row) >> 8;
            break;
        case 9: /* a column upwards */
            *y = spacing * index;
            break;
    }
    *x += hd->x;
    *y += hd->y;
    *z += hd->z;
}


/* The change from `speed` towards a speed for going from `from` to `to`, at most `max` either way */
f32 func_m003_07980(f32 from, f32 to, f32 speed, f32 max) {
    f32 d = (to - from) * 0.2f - speed;

    if (max < d) {
        d = max;
    }
    if (d < -max) {
        d = -max;
    }
    return d;
}

/*
 * The speed change that brings a mover to a stop `dist` away, accelerating by `accel`.
 * result's initial value is never read (every path sets it first); the initialised declaration keeps
 * result live from the start, which is what gives it f12 and speed f14 as in the ROM.
 */
f32 func_m003_079D8(s32 dist, f32 speed, f32 accel) {
    f32 zero = 0.0f;
    f32 pos = zero;
    f32 step = zero;
    s32 neg = dist < 0;
    f32 result = zero; /* never read: every path sets result first; kept for the ROM's registers */

    if (neg) {
        dist = -dist;
        speed = -speed;
    }
    if (speed < zero) {
        result = accel;
        return neg ? -result : result;
    }
    do {
        step += accel;
        pos += step;
    } while (pos + step < dist);
    if (dist <= accel && speed <= accel && ((dist >= 0 && zero <= speed) || (dist <= 0 && speed <= zero))) {
        result = zero;
    } else if (speed + accel <= step - accel) {
        result = speed + accel;
    } else if (speed - accel < step) {
        result = step - accel;
        if (step == accel) {
            result = accel;
        }
    } else {
        result = speed - accel;
        if (result) {} /* no code: the block boundary that gives the ROM's operand order in the compare below */
        if (result == zero) {
            result = accel;
        }
    }
    if (neg) {
        result = -result;
        speed = -speed;
    }
    return result - speed;
}

/* The troop's member whose number is the troop's count (or the last one looked at) (module m003, 0x07B38). */
static Object *troop_member_counted(Object *home) {
    M003Home *h = home->unk68;
    s32 i = h->unk0;
    Object *obj = h->first;
    M003Member *m;

    if (obj == NULL) {
        return NULL;
    }
    while (i--) {
        m = obj->unk68;
        if (m->unk15 == h->unk0) {
            return obj;
        }
        if ((home = m->next) == NULL) {
            break;
        }
        obj = home;
    }
    return obj;
}

/* Spawns the object of a way point of kind `kind` at (x, y, z) */
s32 func_m003_07BAC(f32 x, f32 y, f32 z, s32 kind, u8 arg4, u8 arg5) {
    if (&z) {} /* keeps z in its home slot (reloaded into a2) */
    switch (kind) {
        case 1:
            return obj_find_nearest_in_category(x, y, z, 8);
        case 2:
            return troop_find_member(arg4 + 1, arg5);
    }
    return 0;
}

/*
 * The elevation to throw at `speed` under gravity `g` from (x, y, z) to 50 below (tx, ty, tz): of the two
 * solutions the higher if `high`, else the lower; 0x2000 if the target is out of reach
 */
s16 func_m003_07C18(f32 x, f32 y, f32 z, f32 tx, f32 ty, f32 tz, f32 speed, f32 g, s32 high) {
    f32 dist;
    f32 dy;
    f32 b;
    f32 dy2;
    f32 root;
    f32 disc;
    f32 denom;
    f32 s;
    s32 i;
    s32 n;
    s16 angles[2];

    n = 0;
    i = 2;
    dist = func_80097140((x - tx) * (x - tx) + (z - tz) * (z - tz));
    dy = ty - y - 50.0f;
    b = dy * g + speed * speed;
    dy2 = dy * dy;
    disc = b * b - g * g * (dist * dist + dy2);
    if (g * g * (dist * dist + dy2) <= b * b) {
        root = func_80097140(disc);
        denom = dy2 / (dist * dist) + 1.0f;
        denom += denom;
        while (i--) {
            /* x: the square of the horizontal speed */
            if ((x = ((i ? root : -root) + b) / denom) >= 0.0f) {
                s = func_80097140(x);
                if (dist < 0.0f) {
                    s = -s;
                }
                angles[n++] = func_80049C84(dy / dist * s - g * dist / (s + s), s);
            }
        }
    }
    switch (n) {
        case 2:
            if (angles[0] < angles[1]) {
                return high ? angles[1] : angles[0];
            }
            return high ? angles[0] : angles[1];
        case 1:
            return angles[0];
    }
    return 0x2000;
}

/* The level entries 07E88 spawns a member's shots from, by size; each starts with this (0xA bytes) */
#define M003_SHOT_HEAD s16 objectID; u8 size; u8 unk3; s16 x; s16 y; s16 z
typedef struct M003Shot0A { M003_SHOT_HEAD; } M003Shot0A;
typedef struct M003Shot0C { M003_SHOT_HEAD; s8 joint; u8 unkB; } M003Shot0C;
typedef struct M003Shot10 { M003_SHOT_HEAD; u8 padA[2]; Object * N64P owner; } M003Shot10;
/* 0x18 bytes, aimed: the way it flies and how fast */
typedef struct M003Shot18 { M003_SHOT_HEAD; u8 unkA, unkB; s16 yaw, pitch; f32 speed; Object * N64P owner; } M003Shot18;
/* 0x18 bytes, with a step towards the target, in tenths of the way */
typedef struct M003Shot18Step { M003_SHOT_HEAD; u8 unkA, unkB; s16 dx, dy, dz; Object * N64P owner; } M003Shot18Step;
typedef struct M003Shot1C {
    M003_SHOT_HEAD; u8 unkA, unkB; s16 yaw, pitch; f32 speed; Object * N64P owner; u8 unk18; s8 joint;
} M003Shot1C;
typedef struct M003Shot24 {
    M003_SHOT_HEAD; u8 unkA, unkB; s16 yaw, pitch; u8 unk10, unk11, unk12; s8 unk13; f32 speed; Object * N64P owner;
    s32 unk1C, unk20;
} M003Shot24;
/* 0x28 bytes, aimed at a point */
typedef struct M003Shot28 {
    M003_SHOT_HEAD; u8 padA[2]; f32 tx, ty, tz; u8 unk18; Object * N64P owner; s32 unk20, unk24;
} M003Shot28;
/* 0x28 bytes, homing on a target */
typedef struct M003Shot28Homing {
    M003_SHOT_HEAD; u8 unkA, unkB; f32 speed; Object * N64P owner, * N64P target; u8 pad18[6]; s16 yaw, unk20; u8 pad22[2];
    u8 unk24, unk25, unk26;
} M003Shot28Homing;

extern void func_80003614(s32 handle);
extern void obj_list_insert_after(Object *obj, Object *target);
extern s32 rl_m003_19438[];
extern u8 rl_m003_19448[4];
#define sShotSounds rl_m003_19438            /* the four fire sounds' handles (.data 0x1A28) */
#define sShotSoundOn ((s8 *) rl_m003_19448)  /* and whether each has started (.data 0x1A38) */
#define sShotPartJoints (rl_m003_17A10 + 0x1DE0)        /* kind 0x67's joints' body parts */

/* 07E88's speed: the distance over `div`, kept within lo..hi */
#define SHOT_SPEED(div, lo, hi) \
    do { \
        speed = dist / div; \
        if (speed < lo) { \
            speed = lo; \
        } \
        if (speed > hi) { \
            speed = hi; \
        } \
    } while (0)

/*
 * Fires a shot of kind `kind` from joint `joint` of the member at its shooter, aimed where the shooter will
 * be when it gets there (for the kinds with a speed), `lift` higher, spread by the home's unkF: spawns the
 * kind's object (or aims the one the member holds) and plays its sound.
 * Kinds 7-9, 11 and 20 up spawn from `entry` unset, as the ROM does (NOT PORTABLE: an unset read, kept
 * faithful).
 */
/* A host build (PORT_HOST) takes this whole-body twin: the original keeps each kind's entry (`shot`) in its
   case block and spawns from `entry` after the switch, past the block's end, which IDO's frame allows but
   which is a use after the object's lifetime in C (clang dropped kind 18's stores and spawned a garbage
   entry). Here each kind's entry is declared at function scope; the code is otherwise the original's. */
#ifdef PORT_HOST
void func_m003_07E88(s32 joint, s32 kind, s16 lift) {
    void *entry;
    Object *obj;
    s16 spread;
    s16 yaw;
    s16 pitch;
    f32 x;
    f32 y;
    f32 z;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist;
    u16 sound;
    f32 tx;
    f32 ty;
    f32 tz;
    f32 speed;
    f32 t;
    u8 *parts;
    s32 i;
    M003Shot24 shot13; /* kind 13's entry (block-scoped in the original) */
    M003Shot1C shot18; /* kind 18's entry (block-scoped in the original) */
    M003Shot0A shot2; /* kind 2's entry (block-scoped in the original) */
    M003Shot10 shot4; /* kind 4's entry (block-scoped in the original) */
    M003Shot18 shot6; /* kind 6's entry (block-scoped in the original) */
    M003Shot28 shot10; /* kind 10's entry (block-scoped in the original) */
    M003Shot28Homing shot12; /* kind 12's entry (block-scoped in the original) */
    M003Shot18Step shot14; /* kind 14's entry (block-scoped in the original) */
    M003Shot18Step shot15; /* kind 15's entry (block-scoped in the original) */
    M003Shot1C shot19; /* kind 19's entry (block-scoped in the original) */
    M003Shot1C shot17; /* kind 17's entry (block-scoped in the original) */

    /* The original leaves `entry` unset for kinds 7-9, 11 and 20 up and spawns from it all the same. No level can
       give a member one of those kinds: they come from the part rows (rl_m003_17A10[anim->parts].b), every
       animation entry's parts is 0-38 or 0x7F (none), and rows 0-38 hold only kinds 0-6, 10 and 12-19. So the host
       starts it at NULL and spawns nothing then, rather than read an unset pointer. */
    entry = NULL;
    spread = sHomeData->unkF << 4;
    parts = NULL;
    obj = (Object *) sShotBy;
    if (obj == NULL) {
        return;
    }
    if (sHomeData->kind == 0x8D && obj->behaviorId == 0x18) {
        tx = ((f32 *) obj->unk68)[0x68 / 4];
        ty = ((f32 *) obj->unk68)[0x6C / 4];
        tz = ((f32 *) obj->unk68)[0x70 / 4];
    } else {
        tx = ((f32 *) obj->interactObj)[0x18 / 4];
        ty = ((f32 *) obj->interactObj)[0x1C / 4];
        tz = ((f32 *) obj->interactObj)[0x20 / 4];
    }
    if (sHomeData->kind == 0x67) {
        parts = sShotPartJoints;
    }
    if (parts != NULL && ((1 << parts[joint]) & sMember->lostParts)) {
        return;
    }
    func_m003_0609C(joint, &x, &y, &z);
    dist = point_distance(x, y, z, tx, ty, tz);
    switch (kind) {
        case 0:
            speed = 35.0f;
            break;
        case 13:
            speed = 70.0f;
            break;
        case 1:
            SHOT_SPEED(60.0f, 4.0f, 12.0f);
            break;
        case 6:
            SHOT_SPEED(90.0f, 3.0f, 5.0f);
            break;
        case 12:
            speed = 10;
            break;
        case 14:
            speed = 60.0f;
            break;
        case 15:
            speed = 40.0f;
            break;
        case 16:
            SHOT_SPEED(60.0f, 9.0f, 12.0f);
            break;
        case 17:
            SHOT_SPEED(60.0f, 9.0f, 12.0f);
            break;
        default:
            speed = 0.0f;
            break;
    }
    if (speed != 0.0f) {
        /* lead the shooter by the time the shot takes */
        t = dist / (speed * sUpdateRate);
        tx += t * (obj = (Object *) sShotBy)->velocity.x;
        ty += t * obj->velocity.y;
        tz += t * obj->velocity.z;
    }
    dx = tx - x;
    dy = (ty - y) + lift;
    dz = tz - z;
    yaw = func_80049C84(dx, dz) + 0x8000;
    yaw += func_80048E2C(-spread, spread);
    pitch = func_80048E2C(-spread >> 1, spread >> 1);
    switch (kind) {
        case 0:
        case 13: {
            M003Shot0C fol;

            entry = &shot13;
            shot13.objectID = 0x50;
            shot13.size = sizeof(M003Shot24);
            shot13.unk3 = 0;
            shot13.yaw = yaw;
            shot13.x = x;
            shot13.y = y;
            shot13.z = z;
            shot13.pitch = func_80049C84(dy, func_80097140(dx * dx + dz * dz)) + pitch;
            shot13.speed = speed;
            shot13.unkA = sHomeData->unk27 + 1;
            shot13.unkB = 60;
            shot13.owner = sObj;
            shot13.unk10 = 0;
            shot13.unk11 = 0;
            shot13.unk1C = 0;
            shot13.unk20 = 0;
            shot13.unk12 = 100;
            shot13.unk13 = -1;
            switch (sHomeData->kind) {
                case 0x29:
                case 0x2A:
                case 0x83:
                case 0x8D:
                case 0xBE:
                case 0xDF:
                case 0xF2:
                case 0x153:
                case 0x166:
                case 0x2CE:
                    sound = 0xC4;
                    i = 0;
                    break;
                case 0x2D:
                case 0x12F:
                case 0x150:
                case 0x151:
                case 0x152:
                case 0x1E5:
                    sound = 0xC5;
                    i = 1;
                    break;
                case 0x99:
                case 0x9C:
                case 0xBD:
                case 0xEE:
                case 0xEF:
                case 0xF5:
                case 0xF6:
                case 0x122:
                case 0x269:
                    sound = 0x115;
                    i = 2;
                    break;
                case 0x54:
                case 0x5F:
                case 0x6D:
                case 0x8C:
                    sound = 0x1D7;
                    i = 2;
                    break;
                default:
                    sound = 0xC;
                    i = 3;
                    break;
            }
            if (!sShotSoundOn[i]) {
                if (sShotSounds[i] != 0) {
                    func_80003614(sShotSounds[i]);
                }
                func_80003410(sound, shot13.x, shot13.y, shot13.z, 4, &sShotSounds[i]);
                sShotSoundOn[i] = 1;
            }
            if (sMember->follower == NULL) {
                fol.objectID = 0xAC;
                fol.x = 0;
                fol.y = 0;
                fol.z = 0;
                fol.size = sizeof(M003Shot0C);
                fol.unkB = 0;
                fol.joint = joint;
                sMember->follower = func_80005F14(&fol, 1);
                *(Object **) sMember->follower->state = sObj;
                sMember->follower->level_entry = NULL;
                sMember->follower->trans.x_position = sObj->trans.x_position;
                sMember->follower->trans.y_position = sObj->trans.y_position;
                sMember->follower->trans.z_position = sObj->trans.z_position;
                sMember->follower->segmentID = sObj->segmentID;
            }
            break;
        }
        case 18: {

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot18;
            shot18.objectID = 0x72;
            shot18.size = sizeof(M003Shot1C);
            shot18.unk3 = 0;
            shot18.yaw = 0;
            shot18.pitch = 0;
            shot18.speed = 0.0f;
            shot18.x = x;
            shot18.y = y;
            shot18.z = z;
            shot18.unkA = sHomeData->unk27 + 10;
            shot18.unkB = 30;
            shot18.owner = sObj;
            shot18.unk18 = 1;
            shot18.joint = joint;
            break;
        }
        case 1: {
            Object *held = sMember->unkA8;
            u8 *data;

            if (held == NULL) {
                return;
            }
            data = held->unk68;
            data[0xD] = 0;
            held->velocity.x = 0.0f;
            held->velocity.y = 0.0f;
            held->velocity.z = -speed;
            held->trans.rotation.y_rotation = yaw;
            held->trans.rotation.x_rotation = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.12f, 0);
            held->trans.rotation.z_rotation = func_80048E2C(0, 0xFFFF);
            func_8004944C(&held->trans.rotation, &held->velocity);
            func_80003410(0x2F, held->trans.x_position, held->trans.y_position, held->trans.z_position, 4, NULL);
            return;
        }
        case 2: {
            Object **slot;

            slot = &sMember->unkA8;
            sObj->particleEmittersEnabled |= joint + 4;
            shot2.objectID = 0x15;
            shot2.size = sizeof(M003Shot0A);
            shot2.unk3 = 0;
            shot2.x = x;
            shot2.y = y;
            shot2.z = z;
            obj = func_80005F14(&shot2, 1);
            if (obj == NULL) {
                return;
            }
            obj->level_entry = NULL;
            obj->trans.flags |= 0x400;
            *(Object **) obj->unk68 = sObj;
            if (*slot != NULL) {
                func_800079B8(*slot);
            }
            *slot = obj;
            obj_collision_spheres_init(obj, 4, 1, 4, 0, 0, 0, 32.0f, 32.0f, -1.0f, 1.0f, 0x11);
            return;
        }
        case 3: {
            Object **slot = &sMember->unkA8;

            if (*slot != NULL) {
                func_800079B8(*slot);
                *slot = NULL;
            }
            sObj->particleEmittersEnabled &= ~(joint + 4);
            return;
        }
        case 5: {
            Object *held = sMember->unkA8;

            if (*(u8 *) held == 0) {
                return;
            }
        }
            /* fallthrough */
        case 4: {

            entry = &shot4;
            shot4.objectID = 0x38;
            shot4.size = sizeof(M003Shot10);
            shot4.unk3 = 0;
            shot4.x = x;
            shot4.y = y;
            shot4.z = z;
            shot4.owner = sObj;
            func_80003410(0x20F, shot4.x, shot4.y, shot4.z, 4, NULL);
            break;
        }
        case 6: {

            entry = &shot6;
            shot6.objectID = 0xE2;
            shot6.size = sizeof(M003Shot18);
            shot6.unk3 = 0;
            shot6.yaw = yaw;
            shot6.x = x;
            shot6.y = y;
            shot6.z = z;
            shot6.pitch = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.06f, 0);
            shot6.speed = speed;
            shot6.unkA = sHomeData->unk27 + 1;
            shot6.unkB = 30;
            shot6.owner = sObj;
            func_80003410(0x2F, shot6.x, shot6.y, shot6.z, 4, NULL);
            break;
        }
        case 10: {

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            if (sMember->unkAC != NULL) {
                return;
            }
            shot10.objectID = 0xF4;
            shot10.size = sizeof(M003Shot28);
            shot10.x = x;
            shot10.y = y;
            shot10.z = z;
            shot10.tx = tx;
            shot10.ty = ty;
            shot10.tz = tz;
            shot10.unk18 = sHomeData->unk27 + 1;
            shot10.unk20 = 0;
            shot10.unk24 = 0;
            shot10.owner = sObj;
            obj = func_80005F14(&shot10, 1);
            if (obj != NULL) {
                obj->level_entry = NULL;
                sMember->unkAC = obj;
            }
            return;
        }
        case 12: {

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot12;
            shot12.objectID = 0xA4;
            shot12.size = sizeof(M003Shot28Homing);
            shot12.unk3 = 0;
            shot12.x = x;
            shot12.y = y;
            shot12.z = z;
            shot12.unkA = sHomeData->unk27 + 1;
            shot12.unkB = 100;
            shot12.speed = speed;
            shot12.owner = sObj;
            shot12.target = (Object *) sShotBy;
            shot12.yaw = sObj->trans.rotation.y_rotation;
            shot12.unk20 = 0;
            shot12.unk24 = 1;
            shot12.unk25 = 0xFF;
            shot12.unk26 = 1;
            shot12.yaw = sObj->trans.rotation.y_rotation; /* stored twice, as in the ROM */
            func_80003410(0x95, shot12.x, shot12.y, shot12.z, 4, NULL);
            break;
        }
        case 14: {

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot14;
            shot14.objectID = 0x233;
            shot14.size = sizeof(M003Shot18Step);
            shot14.unk3 = 0;
            shot14.x = x;
            shot14.y = y;
            shot14.z = z;
            shot14.dx = (tx - x) / 10.0f;
            shot14.dy = (ty - y) / 10.0f;
            shot14.dz = (tz - z) / 10.0f;
            shot14.unkA = sHomeData->unk27 + 1;
            shot14.unkB = 100;
            shot14.owner = sObj;
            func_80003410(0x95, shot14.x, shot14.y, shot14.z, 4, NULL);
            func_m003_040FC(&shot14.dx, &shot14.dy, &shot14.dz, 60.0f);
            break;
        }
        case 15: {

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot15;
            shot15.objectID = 0x234;
            shot15.size = sizeof(M003Shot18Step);
            shot15.unk3 = 0;
            shot15.x = x;
            shot15.y = y;
            shot15.z = z;
            shot15.dx = (tx - x) / 10.0f;
            shot15.dy = (ty - y) / 10.0f;
            shot15.dz = (tz - z) / 10.0f;
            shot15.unkA = sHomeData->unk27 + 1;
            shot15.unkB = 100;
            shot15.owner = sObj;
            func_80003410(0x95, shot15.x, shot15.y, shot15.z, 4, NULL);
            func_m003_040FC(&shot15.dx, &shot15.dy, &shot15.dz, 40.0f);
            break;
        }
        case 19: {

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot19;
            shot19.objectID = 0x235;
            shot19.size = sizeof(M003Shot1C);
            shot19.unk3 = 0;
            shot19.yaw = 0;
            shot19.pitch = 0;
            shot19.speed = 0.0f;
            shot19.x = x;
            shot19.y = y;
            shot19.z = z;
            shot19.unkA = sHomeData->unk27 + 10;
            shot19.unkB = 30;
            shot19.owner = sObj;
            shot19.unk18 = joint;
            break;
        }
        case 16: {
            Object *held = sMember->unkA8;
            u8 *data;

            if (held == NULL) {
                return;
            }
            data = held->unk68;
            data[0xC] = 0;
            held->velocity.x = 0.0f;
            held->velocity.y = 0.0f;
            held->velocity.z = -speed;
            held->trans.rotation.y_rotation = yaw;
            held->trans.rotation.x_rotation = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.12f, 0);
            held->trans.rotation.z_rotation = func_80048E2C(0, 0xFFFF);
            func_8004944C(&held->trans.rotation, &held->velocity);
            func_80003410(0x2F, held->trans.x_position, held->trans.y_position, held->trans.z_position, 4, NULL);
            return;
        }
        case 17: {
            u8 *data;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            if (kind == 16) {
                shot17.objectID = 0x235;
            } else {
                shot17.objectID = 0x236;
            }
            shot17.size = sizeof(M003Shot1C);
            shot17.unk3 = 0;
            shot17.x = x;
            shot17.y = y;
            shot17.z = z;
            shot17.unkA = sHomeData->unk27 + 1;
            shot17.unkB = 30;
            shot17.yaw = yaw;
            shot17.pitch = func_m003_07C18(x, y, z, tx, ty + 20.0f, tz, speed, -0.12f, 0);
            shot17.speed = speed;
            shot17.owner = sObj;
            shot17.unk18 = joint;
            func_80003410(0x2F, shot17.x, shot17.y, shot17.z, 4, NULL);
            obj = func_80005F14(&shot17, 1);
            if (obj == NULL) {
                return;
            }
            obj->level_entry = NULL;
            data = obj->unk68;
            data[0xC] = 0;
            obj->velocity.x = 0.0f;
            obj->velocity.y = 0.0f;
            obj->velocity.z = -speed;
            obj->trans.rotation.y_rotation = yaw;
            obj->trans.rotation.x_rotation = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.12f, 0);
            obj->trans.rotation.z_rotation = func_80048E2C(0, 0xFFFF);
            func_8004944C(&obj->trans.rotation, &obj->velocity);
            return;
        }
    }
    if (entry == NULL) {
        return;
    }
    obj = func_80005F14(entry, 1);
    if (obj != NULL) {
        obj->level_entry = NULL;
        if (obj->behaviorId == 0x9B || obj->behaviorId == 0xA1) {
            sMember->unkA8 = obj;
            obj_list_insert_after(obj, sObj);
        }
    }
}
#else
void func_m003_07E88(s32 joint, s32 kind, s16 lift) {
    void *entry;
    Object *obj;
    s16 spread;
    s16 yaw;
    s16 pitch;
    f32 x;
    f32 y;
    f32 z;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist;
    u16 sound;
    f32 tx;
    f32 ty;
    f32 tz;
    f32 speed;
    f32 t;
    u8 *parts;
    s32 i;

    spread = sHomeData->unkF << 4;
    parts = NULL;
    obj = (Object *) sShotBy;
    if (obj == NULL) {
        return;
    }
    if (sHomeData->kind == 0x8D && obj->behaviorId == 0x18) {
        tx = ((f32 *) obj->unk68)[0x68 / 4];
        ty = ((f32 *) obj->unk68)[0x6C / 4];
        tz = ((f32 *) obj->unk68)[0x70 / 4];
    } else {
        tx = ((f32 *) obj->interactObj)[0x18 / 4];
        ty = ((f32 *) obj->interactObj)[0x1C / 4];
        tz = ((f32 *) obj->interactObj)[0x20 / 4];
    }
    if (sHomeData->kind == 0x67) {
        parts = sShotPartJoints;
    }
    if (parts != NULL && ((1 << parts[joint]) & sMember->lostParts)) {
        return;
    }
    func_m003_0609C(joint, &x, &y, &z);
    dist = point_distance(x, y, z, tx, ty, tz);
    switch (kind) {
        case 0:
            speed = 35.0f;
            break;
        case 13:
            speed = 70.0f;
            break;
        case 1:
            SHOT_SPEED(60.0f, 4.0f, 12.0f);
            break;
        case 6:
            SHOT_SPEED(90.0f, 3.0f, 5.0f);
            break;
        case 12:
            speed = 10;
            break;
        case 14:
            speed = 60.0f;
            break;
        case 15:
            speed = 40.0f;
            break;
        case 16:
            SHOT_SPEED(60.0f, 9.0f, 12.0f);
            break;
        case 17:
            SHOT_SPEED(60.0f, 9.0f, 12.0f);
            break;
        default:
            speed = 0.0f;
            break;
    }
    if (speed != 0.0f) {
        /* lead the shooter by the time the shot takes */
        t = dist / (speed * sUpdateRate);
        tx += t * (obj = (Object *) sShotBy)->velocity.x;
        ty += t * obj->velocity.y;
        tz += t * obj->velocity.z;
    }
    dx = tx - x;
    dy = (ty - y) + lift;
    dz = tz - z;
    yaw = func_80049C84(dx, dz) + 0x8000;
    yaw += func_80048E2C(-spread, spread);
    pitch = func_80048E2C(-spread >> 1, spread >> 1);
    switch (kind) {
        case 0:
        case 13: {
            M003Shot24 shot;
            M003Shot0C fol;

            entry = &shot;
            shot.objectID = 0x50;
            shot.size = sizeof(M003Shot24);
            shot.unk3 = 0;
            shot.yaw = yaw;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.pitch = func_80049C84(dy, func_80097140(dx * dx + dz * dz)) + pitch;
            shot.speed = speed;
            shot.unkA = sHomeData->unk27 + 1;
            shot.unkB = 60;
            shot.owner = sObj;
            shot.unk10 = 0;
            shot.unk11 = 0;
            shot.unk1C = 0;
            shot.unk20 = 0;
            shot.unk12 = 100;
            shot.unk13 = -1;
            switch (sHomeData->kind) {
                case 0x29:
                case 0x2A:
                case 0x83:
                case 0x8D:
                case 0xBE:
                case 0xDF:
                case 0xF2:
                case 0x153:
                case 0x166:
                case 0x2CE:
                    sound = 0xC4;
                    i = 0;
                    break;
                case 0x2D:
                case 0x12F:
                case 0x150:
                case 0x151:
                case 0x152:
                case 0x1E5:
                    sound = 0xC5;
                    i = 1;
                    break;
                case 0x99:
                case 0x9C:
                case 0xBD:
                case 0xEE:
                case 0xEF:
                case 0xF5:
                case 0xF6:
                case 0x122:
                case 0x269:
                    sound = 0x115;
                    i = 2;
                    break;
                case 0x54:
                case 0x5F:
                case 0x6D:
                case 0x8C:
                    sound = 0x1D7;
                    i = 2;
                    break;
                default:
                    sound = 0xC;
                    i = 3;
                    break;
            }
            if (!sShotSoundOn[i]) {
                if (sShotSounds[i] != 0) {
                    func_80003614(sShotSounds[i]);
                }
                func_80003410(sound, shot.x, shot.y, shot.z, 4, &sShotSounds[i]);
                sShotSoundOn[i] = 1;
            }
            if (sMember->follower == NULL) {
                fol.objectID = 0xAC;
                fol.x = 0;
                fol.y = 0;
                fol.z = 0;
                fol.size = sizeof(M003Shot0C);
                fol.unkB = 0;
                fol.joint = joint;
                sMember->follower = func_80005F14(&fol, 1);
                *(Object **) sMember->follower->state = sObj;
                sMember->follower->level_entry = NULL;
                sMember->follower->trans.x_position = sObj->trans.x_position;
                sMember->follower->trans.y_position = sObj->trans.y_position;
                sMember->follower->trans.z_position = sObj->trans.z_position;
                sMember->follower->segmentID = sObj->segmentID;
            }
            break;
        }
        case 18: {
            M003Shot1C shot;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot;
            shot.objectID = 0x72;
            shot.size = sizeof(M003Shot1C);
            shot.unk3 = 0;
            shot.yaw = 0;
            shot.pitch = 0;
            shot.speed = 0.0f;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.unkA = sHomeData->unk27 + 10;
            shot.unkB = 30;
            shot.owner = sObj;
            shot.unk18 = 1;
            shot.joint = joint;
            break;
        }
        case 1: {
            Object *held = sMember->unkA8;
            u8 *data;

            if (held == NULL) {
                return;
            }
            data = held->unk68;
            data[0xD] = 0;
            held->velocity.x = 0.0f;
            held->velocity.y = 0.0f;
            held->velocity.z = -speed;
            held->trans.rotation.y_rotation = yaw;
            held->trans.rotation.x_rotation = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.12f, 0);
            held->trans.rotation.z_rotation = func_80048E2C(0, 0xFFFF);
            func_8004944C(&held->trans.rotation, &held->velocity);
            func_80003410(0x2F, held->trans.x_position, held->trans.y_position, held->trans.z_position, 4, NULL);
            return;
        }
        case 2: {
            M003Shot0A shot;
            Object **slot;

            slot = &sMember->unkA8;
            sObj->particleEmittersEnabled |= joint + 4;
            shot.objectID = 0x15;
            shot.size = sizeof(M003Shot0A);
            shot.unk3 = 0;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            obj = func_80005F14(&shot, 1);
            if (obj == NULL) {
                return;
            }
            obj->level_entry = NULL;
            obj->trans.flags |= 0x400;
            *(Object **) obj->unk68 = sObj;
            if (*slot != NULL) {
                func_800079B8(*slot);
            }
            *slot = obj;
            obj_collision_spheres_init(obj, 4, 1, 4, 0, 0, 0, 32.0f, 32.0f, -1.0f, 1.0f, 0x11);
            return;
        }
        case 3: {
            Object **slot = &sMember->unkA8;

            if (*slot != NULL) {
                func_800079B8(*slot);
                *slot = NULL;
            }
            sObj->particleEmittersEnabled &= ~(joint + 4);
            return;
        }
        case 5: {
            Object *held = sMember->unkA8;

            if (*(u8 *) held == 0) {
                return;
            }
        }
            /* fallthrough */
        case 4: {
            M003Shot10 shot;

            entry = &shot;
            shot.objectID = 0x38;
            shot.size = sizeof(M003Shot10);
            shot.unk3 = 0;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.owner = sObj;
            func_80003410(0x20F, shot.x, shot.y, shot.z, 4, NULL);
            break;
        }
        case 6: {
            M003Shot18 shot;

            entry = &shot;
            shot.objectID = 0xE2;
            shot.size = sizeof(M003Shot18);
            shot.unk3 = 0;
            shot.yaw = yaw;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.pitch = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.06f, 0);
            shot.speed = speed;
            shot.unkA = sHomeData->unk27 + 1;
            shot.unkB = 30;
            shot.owner = sObj;
            func_80003410(0x2F, shot.x, shot.y, shot.z, 4, NULL);
            break;
        }
        case 10: {
            M003Shot28 shot;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            if (sMember->unkAC != NULL) {
                return;
            }
            shot.objectID = 0xF4;
            shot.size = sizeof(M003Shot28);
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.tx = tx;
            shot.ty = ty;
            shot.tz = tz;
            shot.unk18 = sHomeData->unk27 + 1;
            shot.unk20 = 0;
            shot.unk24 = 0;
            shot.owner = sObj;
            obj = func_80005F14(&shot, 1);
            if (obj != NULL) {
                obj->level_entry = NULL;
                sMember->unkAC = obj;
            }
            return;
        }
        case 12: {
            M003Shot28Homing shot;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot;
            shot.objectID = 0xA4;
            shot.size = sizeof(M003Shot28Homing);
            shot.unk3 = 0;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.unkA = sHomeData->unk27 + 1;
            shot.unkB = 100;
            shot.speed = speed;
            shot.owner = sObj;
            shot.target = (Object *) sShotBy;
            shot.yaw = sObj->trans.rotation.y_rotation;
            shot.unk20 = 0;
            shot.unk24 = 1;
            shot.unk25 = 0xFF;
            shot.unk26 = 1;
            shot.yaw = sObj->trans.rotation.y_rotation; /* stored twice, as in the ROM */
            func_80003410(0x95, shot.x, shot.y, shot.z, 4, NULL);
            break;
        }
        case 14: {
            M003Shot18Step shot;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot;
            shot.objectID = 0x233;
            shot.size = sizeof(M003Shot18Step);
            shot.unk3 = 0;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.dx = (tx - x) / 10.0f;
            shot.dy = (ty - y) / 10.0f;
            shot.dz = (tz - z) / 10.0f;
            shot.unkA = sHomeData->unk27 + 1;
            shot.unkB = 100;
            shot.owner = sObj;
            func_80003410(0x95, shot.x, shot.y, shot.z, 4, NULL);
            func_m003_040FC(&shot.dx, &shot.dy, &shot.dz, 60.0f);
            break;
        }
        case 15: {
            M003Shot18Step shot;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot;
            shot.objectID = 0x234;
            shot.size = sizeof(M003Shot18Step);
            shot.unk3 = 0;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.dx = (tx - x) / 10.0f;
            shot.dy = (ty - y) / 10.0f;
            shot.dz = (tz - z) / 10.0f;
            shot.unkA = sHomeData->unk27 + 1;
            shot.unkB = 100;
            shot.owner = sObj;
            func_80003410(0x95, shot.x, shot.y, shot.z, 4, NULL);
            func_m003_040FC(&shot.dx, &shot.dy, &shot.dz, 40.0f);
            break;
        }
        case 19: {
            M003Shot1C shot;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            entry = &shot;
            shot.objectID = 0x235;
            shot.size = sizeof(M003Shot1C);
            shot.unk3 = 0;
            shot.yaw = 0;
            shot.pitch = 0;
            shot.speed = 0.0f;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.unkA = sHomeData->unk27 + 10;
            shot.unkB = 30;
            shot.owner = sObj;
            shot.unk18 = joint;
            break;
        }
        case 16: {
            Object *held = sMember->unkA8;
            u8 *data;

            if (held == NULL) {
                return;
            }
            data = held->unk68;
            data[0xC] = 0;
            held->velocity.x = 0.0f;
            held->velocity.y = 0.0f;
            held->velocity.z = -speed;
            held->trans.rotation.y_rotation = yaw;
            held->trans.rotation.x_rotation = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.12f, 0);
            held->trans.rotation.z_rotation = func_80048E2C(0, 0xFFFF);
            func_8004944C(&held->trans.rotation, &held->velocity);
            func_80003410(0x2F, held->trans.x_position, held->trans.y_position, held->trans.z_position, 4, NULL);
            return;
        }
        case 17: {
            M003Shot1C shot;
            u8 *data;

            if (gMainPoolFreeBytes < 0xC000) {
                return;
            }
            if (kind == 16) {
                shot.objectID = 0x235;
            } else {
                shot.objectID = 0x236;
            }
            shot.size = sizeof(M003Shot1C);
            shot.unk3 = 0;
            shot.x = x;
            shot.y = y;
            shot.z = z;
            shot.unkA = sHomeData->unk27 + 1;
            shot.unkB = 30;
            shot.yaw = yaw;
            shot.pitch = func_m003_07C18(x, y, z, tx, ty + 20.0f, tz, speed, -0.12f, 0);
            shot.speed = speed;
            shot.owner = sObj;
            shot.unk18 = joint;
            func_80003410(0x2F, shot.x, shot.y, shot.z, 4, NULL);
            obj = func_80005F14(&shot, 1);
            if (obj == NULL) {
                return;
            }
            obj->level_entry = NULL;
            data = obj->unk68;
            data[0xC] = 0;
            obj->velocity.x = 0.0f;
            obj->velocity.y = 0.0f;
            obj->velocity.z = -speed;
            obj->trans.rotation.y_rotation = yaw;
            obj->trans.rotation.x_rotation = func_m003_07C18(x, y, z, tx, ty, tz, speed, -0.12f, 0);
            obj->trans.rotation.z_rotation = func_80048E2C(0, 0xFFFF);
            func_8004944C(&obj->trans.rotation, &obj->velocity);
            return;
        }
    }
    obj = func_80005F14(entry, 1);
    if (obj != NULL) {
        obj->level_entry = NULL;
        if (obj->behaviorId == 0x9B || obj->behaviorId == 0xA1) {
            sMember->unkA8 = obj;
            obj_list_insert_after(obj, sObj);
        }
    }
}
#endif

/* The member's word at 0x4 as four 3-bit part numbers (7: none) */
typedef struct M003Parts {
    u32 part0 : 3;
    u32 part1 : 3;
    u32 part2 : 3;
    u32 part3 : 3;
    u32 rest : 20;
} M003Parts;

/* A row of rl_m003_17A10 (0x18 bytes) */
typedef struct M003PartRow {
    /* 0x00 */ u8 pad0[0x10];
    /* 0x10 */ u8 a[4];
    /* 0x14 */ u8 b[4];
} M003PartRow;

/*
 * Runs 07E88 for each of the member's four parts, from its animation's row of rl_m003_17A10; the
 * first time the troop has flag 0x80, with 40 and the member marked (called from 10600)
 */
void func_m003_09680(void) {
    M003Anim *anim;
    s32 i;
    s32 arg;
    s32 part;

    anim = func_m003_04428(sObj);
    arg = 0;
    i = 4;
    if (!sMember->unk0_20 && (sHomeData->flags & 0x80)) {
        arg = 40;
        sMember->unk0_20 = 1;
    }
    if (anim->parts != 0x7F) {
        M003PartRow *row = &((M003PartRow *) rl_m003_17A10)[anim->parts];

        while (i--) {
            switch (i) {
                case 0:
                    part = ((M003Parts *) &sMember->unk4)->part0;
                    break;
                case 1:
                    part = ((M003Parts *) &sMember->unk4)->part1;
                    break;
                case 2:
                    part = ((M003Parts *) &sMember->unk4)->part2;
                    break;
                case 3:
                    part = ((M003Parts *) &sMember->unk4)->part3;
                    break;
            }
            if (part != 7) {
                func_m003_07E88(row->a[part], row->b[part], arg);
            }
        }
    }
}

extern void obj_group_countdown(s32 id, u16 flag);

/* Puts the troop in state 7 and, once, counts it down in its object group */
void func_m003_09840(M003Home *home, s32 flag) {
    u8 group = home->unk75;

    home->unk30 = 7;
    if (group && !(home->flags & 8)) {
        obj_group_countdown(group, flag);
        home->flags |= 8;
    }
}

extern void rl_m003_09840(M003Home *home, s32 arg1);

/* Takes a member out of its troop's list */
void func_m003_098A0(Object *obj) {
    M003Member *m = obj->unk68;
    M003Member *om;
    Object *o;
    Object *home;
    s32 pad1;
    s32 pad2;
    M003Home *h;
    s32 i;

    if (m->unlinked) {
        return;
    }
    home = m->home;
    if (home == NULL) {
        return;
    }
    h = home->unk68;
    if (--h->unk0 == 0 && h->arrived == h->count) {
        if ((h->flags & 4) || h->unk30 == 9) {
            h->unk30 = 5;
            h->unk2E = 60;
            h->arrived = 0;
        } else {
            rl_m003_09840(h, 0x10);
        }
    }
    if (h->flags & 1) {
        ((M003Member *) troop_member_counted(home)->unk68)->unk15 = ((M003Member *) obj->unk68)->unk15;
    }
    o = h->first;
    if (o == obj) {
        h->first = ((M003Member *) o->unk68)->next;
    } else {
        i = h->unk0;
        while (i--) {
            om = o->unk68;
            o = om->next;
            if (o == obj) {
                m = o->unk68;
                om->next = m->next;
                break;
            }
        }
    }
}

extern void audspat_point_handle_clear(s32 sound);

/* Removes a member from the game: its troop's slot, its sound, every reference to it, then the object */
void func_m003_09A14(Object *obj) {
    s32 first;
    s32 count;
    s32 i;
    Object **objs;
    s32 numHomes;
    Object **homes;
    M003Member *m;
    Object *home;
    M003Home *h;
    Object *o;
    UNUSED s32 pad0;
    UNUSED s32 pad1;

    objs = func_80005E98(&first, &count);
    homes = troop_list_get(&numHomes);
    m = obj->unk68;
    ((M003Group *) &m->group)->inactive = TRUE;
    home = m->home;
    if (home != NULL) {
        h = home->unk68;
        if (h->unk0 == 1 && h->arrived == h->count) {
            if (h->unk77 != 0xFF) {
                func_8004AA80(D_800FEA18[h->unk77]);
                D_800FEA18[h->unk77] = NULL;
            }
            h->unk77 = 0xFF;
        }
    }
    if (m->sound != 0) {
        audspat_point_handle_clear(m->sound);
    }
    for (i = first; i < count; i++) {
        o = objs[i];
        if (o->behaviorId == 0x18) {
            m = o->unk68;
            if (m->shotBy == (s32) obj) {
                m->shotBy = 0;
            }
        }
    }
    i = numHomes;
    while (i--) {
        home = homes[i];
        h = home->unk68;
        if (h->leader == obj) {
            h->leader = NULL;
            h->unk33 = 0;
            for (o = h->first; o != NULL; o = m->next) {
                m = o->unk68;
                m->unk0_9 = FALSE;
            }
        }
    }
    func_800079B8(obj);
}

/* The level entry of a lost body part (object 0x89) */
typedef struct M003PartEntry2 {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ s8 unk2;
    /* 0x03 */ s8 unk3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[2];
    /* 0x0C */ Object * N64P owner;
    /* 0x10 */ u8 unk10;
    /* 0x11 */ u8 unk11;
    /* 0x12 */ u8 kind;
} M003PartEntry2;

extern void velocity_mass_weighted(Object *a, Object *b, f32 *x, f32 *y, f32 *z);
extern void func_m008_001CC(f32 x, f32 y, f32 z, f32 vx, f32 vy, f32 vz, s32 alpha, s32 arg7, f32 scale);

/*
 * The member coming apart: 32 drops around it, then every body part it has not lost yet flies off (while
 * the main pool has over 48 KiB free) with the hit's velocity (called from 10600)
 */
void func_m003_09CE4(Object *obj) {
    M003Member *m;
    s32 alpha;
    s32 i;
    s32 dx;
    s32 dy;
    M003PartEntry2 entry;
    UNUSED s32 pad;
    f32 x;
    f32 y;
    f32 z;
    s32 dz;
    s32 vx;
    s32 vy;
    f32 k;
    Object *o;
    M003BodyPart *p;
    u16 bit;

    m = obj->unk68;
    velocity_mass_weighted(obj, ((M003Interact *) obj->interactObj)->hitBy, &x, &y, &z);
    if (m->unk55 == 0) {
        if (obj->shading != NULL) {
            alpha = obj->shading->unk0 * 255.0f;
        } else {
            alpha = 0xFF;
        }
        k = 0.01f;
        i = 31;
        do {
            dx = func_80048E2C(-20, 20);
            dy = func_80048E2C(-20, 20);
            dz = func_80048E2C(-20, 20);
            vx = func_80048E2C(-500, 500);
            vy = func_80048E2C(0, 500);
            func_m008_001CC(dx + obj->trans.x_position, dy + obj->trans.y_position, dz + obj->trans.z_position,
                            vx * k, vy * k, func_80048E2C(-500, 500) * k, alpha, ((u8 *) obj->header)[0x2F],
                            1.0f);
        } while (i--);
        for (i = 0; i < sBody->numParts; i++) {
            p = &sBody->parts[i];
            bit = 1 << p->bit;
            if (!(m->lostParts & bit)) {
                m->lostParts |= bit;
                if (gMainPoolFreeBytes > 0xC000) {
                    entry.objectID = 0x89;
                    entry.unk2 = 20;
                    entry.unk3 = 0;
                    entry.x = 0;
                    entry.y = 0;
                    entry.z = 0;
                    entry.unk10 = p->unk4;
                    entry.unk11 = p->unk5;
                    entry.owner = sObj;
                    entry.kind = p->kind;
                    o = func_80005F14(&entry, 1);
                    if (o != NULL) {
                        o->velocity.x += x;
                        o->velocity.y += y;
                        o->velocity.z += z;
                    }
                }
            }
        }
    }
}

/* A member is killed */
void func_m003_09FF0(Object *obj) {
    M003Interact *interact;

    if (sHomeData->unk0 == 1 && sHomeData->arrived == sHomeData->count) {
        obj_spawn_bonus(obj->trans.x_position, obj->trans.y_position + 10.0f, obj->trans.z_position, sHomeData->unk7B);
    }
    if (sHomeData->kind == 0x2CE) {
        interact = (M003Interact *) sObj->interactObj;
        spawn_object_from_list(0x10, interact->pos[0], interact->pos[1], interact->pos[2], 100, 0);
    }
    func_m003_09A14(obj);
}

/* The data of the object that calls 0A110 */
typedef struct M003Alarm {
    /* 0x00 */ u8 kind;   /* 2: kill the members; 3, 4: send them on missions 11 and 2 */
    /* 0x01 */ u8 troop;  /* the home's unk64 it acts on; 0xFF: every troop */
    /* 0x02 */ u8 pad2;
    /* 0x03 */ u8 range;  /* in 8s */
    /* 0x04 */ u8 height; /* in 4s */
    /* 0x05 */ u8 pad5[3];
    /* 0x08 */ u8 unk8;
    /* 0x09 */ u8 unk9;
    /* 0x0A */ u8 unkA;
} M003Alarm;

/* Acts on the members of every troop within the object's range */
void func_m003_0A110(Object *obj, UNUSED s32 arg1) {
    M003Alarm *alarm;
    s32 count;
    Object **homes;
    M003Home *h;
    Object *home;
    Object *o;
    M003Member *m;
    f32 dist;
    f32 dy;

    alarm = obj->unk68;
    homes = troop_list_get(&count);
    while (count--) {
        home = homes[count];
        h = home->unk68;
        if (alarm->troop == 0xFF || alarm->troop == h->unk64) {
            switch (alarm->kind) {
                case 3:
                    for (o = h->first; o != NULL; o = m->next) {
                        m = o->unk68;
                        dist = func_m003_03E20(obj->trans.x_position, obj->trans.z_position, o->trans.x_position,
                                               o->trans.z_position);
                        dy = obj->trans.y_position - o->trans.y_position;
                        if (dy < 0.0f) {
                            dy = -dy;
                        }
                        if (dist < alarm->range * 8 && dy < alarm->height * 4 && func_m003_05450(o) &&
                            !sMember->unk0_26) {
                            if (sMember->unk1A != 13 || sMember->unk38 != obj->trans.x_position ||
                                sMember->unk3C != obj->trans.y_position || sMember->unk40 != obj->trans.z_position) {
                                if (func_m003_04260(11, 13, 0, 0, 0)) {
                                    sMember->unk38 = obj->trans.x_position;
                                    sMember->unk3C = obj->trans.y_position;
                                    sMember->unk40 = obj->trans.z_position;
                                }
                            }
                        }
                    }
                    break;
                case 4:
                    for (o = h->first; o != NULL; o = m->next) {
                        m = o->unk68;
                        dist = func_m003_03E20(obj->trans.x_position, obj->trans.z_position, o->trans.x_position,
                                               o->trans.z_position);
                        dy = obj->trans.y_position - o->trans.y_position;
                        if (dy < 0.0f) {
                            dy = -dy;
                        }
                        if (dist < alarm->range * 8 && dy < alarm->height * 4 && func_m003_05450(o) &&
                            sMember->unk1A != 19) {
                            func_m003_04260(2, 19, alarm->unk8, alarm->unk9, alarm->unkA);
                        }
                    }
                    break;
                case 2:
                    for (o = h->first; o != NULL; o = m->next) {
                        m = o->unk68;
                        dist = func_m003_03E20(obj->trans.x_position, obj->trans.z_position, o->trans.x_position,
                                               o->trans.z_position);
                        dy = obj->trans.y_position - o->trans.y_position;
                        if (dy < 0.0f) {
                            dy = -dy;
                        }
                        if (dist < alarm->range * 8 && dy < alarm->height * 4 && func_m003_05450(o)) {
                            func_m003_09A14(o);
                        }
                    }
                    break;
            }
        }
    }
}

/* Turns the member towards sBssD6, at most 1000 a step */
void func_m003_0A564(void) {
    s16 turn = func_80049D80(sObj->trans.rotation.y_rotation, sBssD6);

    if (turn < -1000) {
        turn = -1000;
    } else if (turn > 1000) {
        turn = 1000;
    }
    sObj->trans.rotation.y_rotation += turn;
}

/*
 * Turns the member towards sBssD6, speeding its turn up or down by the body's turnStep so that it stops
 * facing that way
 */
void func_m003_0A5EC(void) {
    s16 diff;
    UNUSED s32 pad;
    s16 b;
    s16 a;
    s16 step;

    diff = func_80049D80(sObj->trans.rotation.y_rotation, sBssD6);
    a = 0;
    b = 0;
    step = sBody->turnStep;
    if (func_m003_04428(sObj)->unk4_25 && sBssCC == 0.0f) {
        sMember->unk4C = 0;
        sBssD6 = sObj->trans.rotation.y_rotation;
        return;
    }
    if (diff >= 0) {
        do {
            a += step;
            b += a;
        } while (b + a < diff);
    } else {
        do {
            a -= step;
            b += a;
        } while (diff < b + a);
    }
    if (step >= diff && diff >= -step && step >= sMember->unk4C && sMember->unk4C >= -step &&
        ((diff >= 0 && sMember->unk4C >= 0) || (diff <= 0 && sMember->unk4C <= 0))) {
        sMember->unk4C = sBssD6 - sObj->trans.rotation.y_rotation;
    } else if (a - step >= sMember->unk4C + step) {
        sMember->unk4C += step;
    } else if (sMember->unk4C - step < a) {
        sMember->unk4C = a - step;
    } else {
        sMember->unk4C -= step;
    }
    if (sMember->unk4C == 0) {
        if (step < diff) {
            sMember->unk4C = step;
        } else if (diff < -step) {
            sMember->unk4C = -step;
        }
    }
    sObj->trans.rotation.y_rotation += sMember->unk4C;
}


/* The member's step speed: the smaller of sBssCC squared and the troop's speed, each scaled; doubled
   while it is busy, five times while unk0_17 or on fire; 0 in state 20 */
void func_m003_0A850(void) {
    f32 near;
    f32 speed;

    if (sMember->unkA == 20) {
        sBss10 = 0.0f;
        return;
    }
    near = sBssCC * sBssCC * 0.0001f;
    speed = sHomeData->speed * 0.1f;
    if (speed < near) {
        sBss10 = speed;
    } else {
        sBss10 = near;
    }
    if (sMember->busy) {
        sBss10 *= 2.0f;
        return;
    }
    if (sMember->unk0_17 || sMember->onFire) {
        sBss10 *= 5.0f;
    }
}

f32 func_m003_079D8(s32 dist, f32 speed, f32 accel);

/* The member's next speed: 079D8's change for stopping sBssCC away, accelerating by the troop's speed */
void func_m003_0A948(void) {
    sBss10 = func_m003_079D8(sBssCC * 10.0f, sMember->unk20 * 10.0f, sHomeData->speed) * 0.1f;
}


/* Changes the member's climb towards `height` above sBss18 */
void func_m003_0A9E8(s32 height) {
    sObj->velocity.y +=
        func_m003_079D8((height + sBss18 - sObj->trans.y_position) * 10.0f, sObj->velocity.y * 10.0f,
                        sHomeData->speed) *
        0.1f;
}

/* Scales the member's movement by `x` sideways and `z` forwards (in its own frame) */
void func_m003_0AABC(f32 x, f32 z) {
    s16 rel = sMember->unk1C - sObj->trans.rotation.y_rotation;
    f32 dx = func_80049C34(rel) * sMember->unk20 * x;
    f32 dz = func_80049C30(rel) * sMember->unk20 * z;
    s16 angle = func_80049C84(dx, dz);
    f32 d = dx * dx + dz * dz;

    sMember->unk1C = angle + sObj->trans.rotation.y_rotation;
    sMember->unk20 = func_80097140(d);
    sObj->velocity.x = func_80049C34(sMember->unk1C) * sMember->unk20;
    sObj->velocity.z = func_80049C30(sMember->unk1C) * sMember->unk20;
}

/* Slows the member the more it faces away from sBssD4 (full speed within 0x1000, none past 0x3000) and
   sets its velocity from its heading */
void func_m003_0ABF4(void) {
    s16 turn = func_80049D80(sObj->trans.rotation.y_rotation, sBssD4);
    s32 away;
    s16 over;
    f32 f;

    if (turn < 0) {
        away = -turn;
    } else {
        away = turn;
    }
    over = away - 0x1000;
    if (over < 0) {
        over = 0;
    }
    f = (0x2000 - over) * (1.0f / 8192);
    if (f > 1.0f) {
        f = 1.0f;
    }
    if (f < 0.0f) {
        f = 0.0f;
    }
    sMember->unk20 *= f;
    sObj->velocity.x = func_80049C34(sMember->unk1C) * sMember->unk20;
    sObj->velocity.z = func_80049C30(sMember->unk1C) * sMember->unk20;
}


/* Keeps the member's speed within its troop's limits (scaling it first while the body's distance is
   above 0 or sBssCC above 20) and sets its velocity from its heading */
void func_m003_0AD38(void) {
    f32 max = sHomeData->maxSpeed;
    f32 min = sHomeData->minSpeed;

    if (sBody->unk10 > 0.0f || sBssCC > 20.0f) {
        sMember->unk20 *= 0.98f;
    }
    if (max < sMember->unk20) {
        sMember->unk20 = max;
    }
    if (sMember->unk20 < min) {
        sMember->unk20 = min;
    }
    sObj->velocity.x = func_80049C34(sMember->unk1C) * sMember->unk20;
    sObj->velocity.z = func_80049C30(sMember->unk1C) * sMember->unk20;
}

/* Scales the member's flat velocity by `rate` and keeps its heading and speed */
void func_m003_0AE80(f32 rate) {
    sObj->velocity.x *= rate;
    sObj->velocity.z *= rate;
    sMember->unk1C = func_80049C84(sObj->velocity.x, sObj->velocity.z);
    sMember->unk20 = func_80097140(sObj->velocity.x * sObj->velocity.x + sObj->velocity.z * sObj->velocity.z);
}

extern void rl_m003_03D44(s16 angle, f32 speed); /* still assembly */
extern void rl_m003_0AE80(f32 rate);             /* still assembly */

/* A member step: 0AE80 while the body's distance (0 for the troop's first member) is over sBssCC, else 03D44
   the way the member faces at sBss10 */
void func_m003_0AF34(void) {
    if (sBssCC < ((sObj == sHomeData->first) ? 0.0f : sBody->unk10)) {
        rl_m003_0AE80(0.8f);
    } else {
        rl_m003_03D44(sObj->trans.rotation.y_rotation, sBss10);
    }
}

/* A member step: 03D44 the way sBssD4 at sBss10 while the body's distance is under sBssCC */
void func_m003_0AFC4(void) {
    if (((sObj == sHomeData->first) ? 0.0f : sBody->unk10) < sBssCC) {
        rl_m003_03D44(sBssD4, sBss10);
    }
}

/* The way-state handlers (by the member's unk1A): 0: go on below; 1: *angle is the heading; else head for the
   shooter */
extern s32 (* N64P rl_m003_19678[])(Object *obj, s16 *angle, f32 arg1, f32 arg2);
extern s16 func_m155_03B94(Object *obj, s16 yaw);
extern s16 func_m146_00B34(Object *obj, f32 x, f32 z);

/*
 * The way the member should head. `r` holds the handler's result and then (its old value dead) the troop's
 * state; the pad words are the ROM's two extra stack words.
 */
s16 func_m003_0B040(f32 dist, f32 arg1, f32 arg2) {
    s16 angle;
    s32 r;
    M003Event *e;
    Object *by;
    UNUSED s32 pad[2];

    if (sMember->unk4B >= 9) {
        return sObj->trans.rotation.y_rotation;
    }
    if (sMember->unk1A != 0 && (r = rl_m003_19678[sMember->unk1A](sObj, &angle, arg1, arg2)) != 0) {
        if (r) {} /* (r is set here: it only steers the register allocation) */
        if (r == 1) {
            return angle;
        }
    } else if (sHomeData->unk33 != 0x19 && !sMember->unk0_22 && (r = sHomeData->unk32) != 0xB && r != 0x12 &&
               (r != 0xC || sMember->unk0_21 || (sHomeData->flags & 0x1000))) {
        if (sHomeData->unk33 == 0x21) {
            e = &sEvents[sHomeData->event];
            return func_80049C84(sObj->trans.x_position - e->x, sObj->trans.z_position - e->z);
        }
        if (sMember->unk0_28 && sMember->unk17 != 0) {
            if (!sMember->placed) {
                sObj->trans.rotation.y_rotation = sMember->unk1C = 0xC000 - (sHomeData->unk1B << 8);
            }
            return sObj->trans.rotation.y_rotation;
        }
        if (!(sHomeData->flags & 0x400) && (sHomeData->unk30 != 3 || !sMember->unk0_7)) {
            if (r == 0x11) {
                return func_m155_03B94(sObj, sBssD6);
            }
            if (!sMember->unk0_2) {
                if (sHomeData->kind == 0x112) {
                    return func_m146_00B34(sObj, sBss14, sBss1C);
                }
                if (dist < sBody->unk14 && !(sHomeData->flags & 0x1000)) {
                    if (r == 9 && sHomeData->unk30 != 3 && sHomeData->unk30 != 4) {
                        if (sMember->placed && sObj->level_entry != NULL) {
                            return ((u8 *) sObj->level_entry)[0xD] << 8;
                        }
                        return 0xC000 - (sHomeData->unk1B << 8);
                    }
                    if (sHomeData->unk31 != 5) {
                        if (sHomeData->unk31 == 7 || sHomeData->unk31 == 10) {
                            return func_80049C84(sObj->trans.x_position - sHomeData->x,
                                                 sObj->trans.z_position - sHomeData->z) -
                                   0x8000;
                        }
                        return sHome->trans.rotation.y_rotation;
                    }
                } else {
                    if (sHomeData->unk33 == 0x1D) {
                        if (sHomeData->unk3C & 0xFF) {
                            return func_80049C84(sObj->trans.x_position - ((sHomeData->unk3C & 0xFF) + D_800FEA9C)->x,
                                                 sObj->trans.z_position - ((sHomeData->unk3C & 0xFF) + D_800FEA9C)->z);
                        }
                        return 0;
                    }
                    return sBssD4;
                }
            }
        }
    }
    by = (Object *) sMember->shotBy;
    if (by != NULL) {
        return func_80049C84(sObj->trans.x_position - by->trans.x_position, sObj->trans.z_position - by->trans.z_position);
    }
    return sObj->trans.rotation.y_rotation;
}

extern f32 rl_m003_07980(f32 from, f32 to, f32 speed, f32 max);

/* Changes the member's climb towards sBss18 (twice as fast while it is busy) */
void func_m003_0B468(void) {
    f32 max = sHomeData->speed * 0.2f;

    if (sMember->busy) {
        max *= 2.0f;
    }
    sObj->velocity.y += rl_m003_07980(sObj->trans.y_position, sBss18, sObj->velocity.y, max);
}

/*
 * The height the member walks at: in states 2, 0x13 and 0xC, between the troop's way point and the one
 * before, by how far along the member is; else the troop's height (called from 0B70C) (module m003, 0x0B50C).
 */
static f32 troop_walk_height(void) {
    M003Node *b;
    M003Node *a;
    s32 i;
    f32 dx;
    f32 dz;
    f32 ox;
    f32 oz;
    f32 dist;
    f32 c;
    f32 t;
    s32 angle;
    s16 n;

    if (sHomeData->unk32 == 2 || sHomeData->unk32 == 0x13 || sHomeData->unk32 == 0xC) {
        n = sHomeData->unk3C;
        if (n & 0xFF) {
            i = n & 0xFF;
            if (D_800FEA9C[i].cmd == 8 || (sMember->unk1A == 0x13 && sMember->unk1B == 4)) {
                return D_800FEA9C[i].y;
            }
            if ((n & 0xFFFF) >> 8) {
                b = &D_800FEA9C[(n & 0xFFFF) >> 8];
            } else {
                b = NULL;
            }
            a = &D_800FEA9C[i];
            if (b == NULL) {
                return a->y;
            }
            if (b->y == a->y) {
                return a->y;
            }
            dx = b->x - a->x;
            dz = b->z - a->z;
            ox = sObj->trans.x_position - b->x;
            oz = sObj->trans.z_position - b->z;
            dist = func_80097140(dx * dx + dz * dz);
            angle = func_80049C84(ox, oz);
            c = func_80049C30(angle - func_80049C84(dx, dz));
            t = func_80097140(ox * ox + oz * oz) * c;
            return -(t / ((t + dist) - t)) * (a->y - b->y) + b->y;
        }
        return sHomeData->y;
    }
    return sHomeData->y;
}


/*
 * The member's fall: towards the walking height 0B50C gives (while it rises, only slowing), landing on it
 * (called from 0BBC4 and 10600)
 */
void func_m003_0B70C(void) {
    f32 h;

    if (!(sHomeData->flags & 0x30) && !sMember->unk0_18 && ((M003BodyFlags *) &sBody->unk24)->unk10) {
        h = troop_walk_height();
        if (sMember->unk0_11 && sObj->velocity.y > 0.0f) {
            sObj->velocity.y -= 1.0f;
            return;
        }
        if (h < sObj->trans.y_position) {
            sObj->velocity.y -= 1.0f;
            sMember->unk0_26 = 1;
        } else {
            sObj->velocity.y = 0.0f;
            sMember->unk1E = 0;
            sMember->unk0_26 = 0;
            sMember->unk0_11 = 0;
            if (sMember->unk1A == 0x13 && sMember->unk1B == 4) {
                sMember->unk4B = 0;
                func_m003_04398(2, 0);
            }
        }
        if (sObj->trans.y_position + sObj->velocity.y < h) {
            if (h - 12.0f < sObj->trans.y_position + sObj->velocity.y) {
                sObj->velocity.y = 0.0f;
                sMember->unk1E = 0;
            } else {
                sObj->velocity.y *= -0.3f;
            }
            sObj->trans.y_position = h;
            sMember->unk0_26 = 0;
            sMember->unk0_11 = 0;
            if (sMember->unk1A == 0x13 && sMember->unk1B == 4) {
                sMember->unk4B = 0;
                func_m003_04398(2, 0);
            }
        }
    }
}

/* The member steps of 0B9A0 and its kin (still assembly) */
extern void rl_m003_0A564(void);
extern void rl_m003_0A5EC(void);
extern void rl_m003_0A850(void);
extern void rl_m003_0A948(void);
extern void rl_m003_0A9E8(s32 arg0);
extern void rl_m003_0AD38(void);
extern void rl_m003_0AFC4(void);
extern void rl_m003_0B468(void);

/* One of the member updates that 10600 picks from */
void func_m003_0B9A0(void) {
    rl_m003_0A564();
    rl_m003_0A850();
    rl_m003_0AFC4();
    rl_m003_0B468();
    rl_m003_0AD38();
}

/* As 0B9A0, but starting with 0A5EC */
void func_m003_0B9E0(void) {
    rl_m003_0A5EC();
    rl_m003_0A850();
    rl_m003_0AFC4();
    rl_m003_0B468();
    rl_m003_0AD38();
}

extern void rl_m003_0AABC(f32 a, f32 b); /* still assembly */
extern void rl_m003_0AF34(void);

/* Another member update: walking at five times the troop's speed */
void func_m003_0BA20(void) {
    rl_m003_0A564();
    sBss10 = sHomeData->speed * 5;
    rl_m003_0AF34();
    rl_m003_0B468();
    rl_m003_0AABC(0.0f, 1.0f);
    rl_m003_0AD38();
}

/* Another of the member updates that 10600 picks from */
void func_m003_0BA94(void) {
    rl_m003_0A564();
    rl_m003_0A948();
    rl_m003_0AFC4();
    rl_m003_0A9E8(0);
    rl_m003_0AD38();
}

/* Another member update: walking at the troop's speed */
void func_m003_0BAD4(void) {
    rl_m003_0A5EC();
    sBss10 = sHomeData->speed;
    rl_m003_0AF34();
    rl_m003_0A9E8(0);
    rl_m003_0AABC(0.0f, 1.0f);
    rl_m003_0AD38();
}

/* Another member update; a falling member's fall is scaled */
void func_m003_0BB50(void) {
    rl_m003_0A5EC();
    rl_m003_0A948();
    rl_m003_0AFC4();
    rl_m003_0A9E8(0);
    if (sObj->velocity.y < 0.0f) {
        sObj->velocity.y *= 0.73f;
    }
    rl_m003_0AD38();
}

extern void rl_m003_0ABF4(void);
extern void rl_m003_0B70C(void);

/*
 * Another member update. In troop state 0x11, for a member in way state 0, 0xD or 5: stopped (as below) or,
 * for a body with the fireproof bit, the usual steps; else it faces sBssD6, its unkC taking the turn, and backs
 * off at sBssCC (at most the troop's top speed). Otherwise it stops when it need not get anywhere or is in
 * state 5-7, and takes the usual steps if not.
 */
void func_m003_0BBC4(void) {
    f32 speed;
    M003Anim *anim;

    anim = func_m003_04428(sObj);
    if (sHomeData->unk32 == 0x11 && (sMember->unk1A == 0 || sMember->unk1A == 0xD || sMember->unk1A == 5)) {
        if ((anim->unk4_25 && sBssCC == 0.0f) || sMember->unkA == 5 || sMember->unkA == 6 || sMember->unkA == 7 ||
            sMember->unk0_7) {
            sBssD6 = sObj->trans.rotation.y_rotation;
            sObj->velocity.x = 0.0f;
            sObj->velocity.z = 0.0f;
            rl_m003_03CAC(sObj);
        } else if (((M003BodyFlags *) &sBody->unk24)->fireproof) {
            rl_m003_0A5EC();
            rl_m003_0A850();
            rl_m003_0AF34();
            rl_m003_0ABF4();
            rl_m003_0AABC(0.5f, 1.0f);
            rl_m003_0B70C();
            rl_m003_0AD38();
        } else {
            sMember->unkC -= func_80049D80(sObj->trans.rotation.y_rotation, sBssD6);
            if (sMember->unkC > 0x6978) {
                sMember->unkC = 0x6978;
            } else if (sMember->unkC < -0x6978) {
                sMember->unkC = -0x6978;
            }
            sObj->trans.rotation.y_rotation = sBssD6;
            if (sBssCC < sHomeData->maxSpeed) {
                speed = -sBssCC;
            } else {
                speed = -sHomeData->maxSpeed;
            }
            sObj->velocity.x = func_80049C34(sObj->trans.rotation.y_rotation) * speed;
            sObj->velocity.z = func_80049C30(sObj->trans.rotation.y_rotation) * speed;
            sMember->unk1C = func_80049C84(sObj->velocity.x, sObj->velocity.z);
            sMember->unk20 = func_80097140(sObj->velocity.x * sObj->velocity.x + sObj->velocity.z * sObj->velocity.z);
            sMember->unk4C = 0;
            rl_m003_0ABF4();
            rl_m003_0AABC(0.7f, 1.0f);
            rl_m003_0B70C();
        }
    } else if ((anim->unk4_25 && sBssCC == 0.0f) || sMember->unkA == 5 || sMember->unkA == 6 ||
               sMember->unkA == 7) {
        sBssD6 = sObj->trans.rotation.y_rotation;
        sObj->velocity.x = 0.0f;
        sObj->velocity.z = 0.0f;
        rl_m003_03CAC(sObj);
    } else {
        rl_m003_0A5EC();
        rl_m003_0A850();
        rl_m003_0AF34();
        rl_m003_0ABF4();
        rl_m003_0AABC(0.5f, 1.0f);
        rl_m003_0B70C();
        rl_m003_0AD38();
    }
}

/* As 0BB50, with another factor */
void func_m003_0BFC4(void) {
    rl_m003_0A5EC();
    rl_m003_0A948();
    rl_m003_0AFC4();
    rl_m003_0A9E8(0);
    if (sObj->velocity.y < 0.0f) {
        sObj->velocity.y *= 0.73f;
    }
    rl_m003_0AD38();
}

/* A member dies */
void func_m003_0C038(Object *obj) {
    if (obj->interactObj->hitPoints > 0) {
        obj->interactObj->hitPoints = 0;
    }
    if (((M003Interact *) obj->interactObj)->unk8_3 != 15) {
        stats_kill_add(((M003Interact *) obj->interactObj)->sound);
    }
}

/* A member's body part is hit */
void func_m003_0C0A0(Object *obj) {
    M003Member *m = obj->unk68;
    M003BodyPart *part = NULL;
    M003Interact *interact = (M003Interact *) obj->interactObj;
    s32 i;
    u16 bit;

    if (interact != NULL) {
        for (i = 0; i < sBody->numParts; i++) {
            if (interact->part == sBody->parts[i].part) {
                part = &sBody->parts[i];
                break;
            }
        }
        if (part != NULL) {
            bit = 1 << part->bit;
            if (!(m->lostParts & bit)) {
                if (part->unk6 == 15) {
                    m->unkA0 |= bit;
                } else {
                    m->unkA2 |= bit;
                }
            }
            if (part->kind == 2 && obj->interactObj->hitPoints > 0) {
                func_m003_0C038(obj);
            }
        }
    }
}

extern f32 point_distance(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2);

/* Where the member hears/aims at `target` from: the way to it, its distance and its point (each output
   is optional); FALSE with no target */
static s32 func_m003_0C1A0(Object *obj, Object *target, s16 *yaw, s16 *pitch, f32 *dist, f32 *tx, f32 *ty,
                           f32 *tz) {
    M003Member *m = obj->unk68;
    f32 ex = m->earPos[0];
    f32 ey = m->earPos[1];
    f32 ez = m->earPos[2];
    f32 x;
    f32 y;
    f32 z;

    if (yaw != NULL) {
        *yaw = obj->trans.rotation.y_rotation;
    }
    if (pitch != NULL) {
        *pitch = 0;
    }
    if (dist != NULL) {
        *dist = 0.0f;
    }
    if (target == NULL) {
        return FALSE;
    }
    if (((M003TargetHeader *) target->header)->useOrigin) {
        x = target->trans.x_position;
        y = target->trans.y_position;
        z = target->trans.z_position;
    } else {
        x = ((M003Interact *) target->interactObj)->centre[0];
        y = ((M003Interact *) target->interactObj)->centre[1];
        z = ((M003Interact *) target->interactObj)->centre[2];
    }
    if (yaw != NULL) {
        *yaw = func_80049C84(ex - x, ez - z);
    }
    if (dist != NULL) {
        *dist = point_distance(ex, ey, ez, x, y, z);
    }
    if (tx != NULL) {
        *tx = x;
        *ty = y;
        *tz = z;
    }
    return TRUE;
}

extern u8 D_800F31E0[];
extern s32 collision_line_test_objects(Object *obj, Object *other, f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2);
extern void func_m155_03C4C(s16 x, s16 z);
extern void func_m146_00C34(Object *obj);
/* .data (still assembly): while set, no member sees anything */
#define sData1A20 (*(u8 *) (rl_m003_17A10 + 0x1A20))

/*
 * Whether the member sees its target (whoever shot it, else the nearest player): within its home's range and
 * view angle, with nothing in the way. Then it may raise the troop's alert and react.
 * A K&R definition because 0CF40 calls it with no argument (then `obj` is whatever is in a0: not portable C).
 */
s32 func_m003_0C324(obj)
    Object *obj;
{
    M003Member *m;
    Object *homeObj;
    M003Home *h;
    Object *target;
    Object *o;
    f32 ex;
    f32 ey;
    f32 ez;
    f32 tx;
    f32 ty;
    f32 tz;
    f32 dist;
    s16 yaw;

    m = obj->unk68;
    homeObj = m->home;
    target = (Object *) m->shotBy;
    h = homeObj->unk68;
    ex = m->earPos[0];
    ey = m->earPos[1];
    ez = m->earPos[2];
    if (sData1A20) {
        return FALSE;
    }
    if (m->unk0_1) {
        return m->unk0_0;
    }
    m->unk0_0 = 0;
    m->unk0_1 = 1;
    if (!D_800F31E0[obj->segmentID + 1]) {
        return FALSE;
    }
    if (target == NULL) {
        target = (Object *) troop_player_nearest(obj->trans.x_position, obj->trans.y_position,
                                                 obj->trans.z_position);
    }
    if (target == NULL) {
        return FALSE;
    }
    if (!func_m003_0C1A0(obj, target, &yaw, NULL, &dist, &tx, &ty, &tz)) {
        return FALSE;
    }
    yaw -= m->unk9C;
    if (yaw < 0) {
        yaw = -yaw;
    }
    if (dist > (h->unk1F << 6) || yaw > h->unk20 * 91) {
        return FALSE;
    }
    if (collision_line_test_objects(obj, target, tx, ty, tz, ex, ey, ez)) {
        return FALSE;
    }
    if (D_800FE9FC == 0) {
        h->unk90 = 1;
        if (!(h->unk91 & 1)) {
            h->unk91 = m->headless ? 2 : 3;
        }
    } else if (h->unk90 == 0) {
        if (D_800FE9FC == 1) {
            h->unk90 = 2;
            h->unk91 = m->headless ? 1 : 2;
        } else {
            h->unk90 = 3;
            h->unk91 = 2;
        }
    }
    if (sAlertKind && h->unk91 != 3) {
        if (m->headless) {
            if (sAlert == 1) {
                m->shotBy = (s32) target;
                h->unk91 = 3;
            } else if (sAlert == 2) {
                m->shotBy = (s32) target;
                h->unk91 = 2;
            }
        } else if (sAlert == 2 || sAlert == 3) {
            m->shotBy = (s32) target;
            h->unk91 = 3;
        }
    }
    if (m->shotBy == 0) {
        return FALSE;
    }
    m->unk0_0 = 1;
    if (sBody->unk2B == 5 && h->unk30 == 2) {
        h->unk30 = 3;
    }
    if (((Object *) m->shotBy)->behaviorId == 1 || ((Object *) m->shotBy)->behaviorId == 2) {
        if (h->unk30 == 1 && !(h->flags & 0x40)) {
            h->flags |= 0x40;
        }
        func_m155_03C4C(((Object *) m->shotBy)->trans.x_position, ((Object *) m->shotBy)->trans.z_position);
        if (!MEMBER_SEEN(m) && sBody->unk2B != 5) {
            if (m->headless && h->unk30 == 2) {
                h->unk30 = 3;
            }
            if (h->kind == 0x112) {
                func_m146_00C34(obj);
            } else if (sBssD0 < 300.0f && h->unkD - 10 < func_80048E2C(0, 50) + func_80048E2C(0, 50) &&
                       (h->unk91 & 1) && troop_anim_pick(0x20, 1) != -1) {
                func_m003_04260(0x11, 0x17, 0, 0, 0);
                m->unk0_29 = 1;
            } else if (650.0f < sBssD0 && FLAGS8(m)->unk28 == 0 &&
                       h->unkC < func_80048E2C(0, 50) + func_80048E2C(0, 50) && 0.0f == obj->velocity.x &&
                       0.0f == obj->velocity.z) {
                func_m003_04260(0x11, 0x15, 0x2D, 0, 0);
                m->unk0_29 = 1;
            } else if (1200.0f < sBssD0) {
                func_m003_04260(0x11, 0x10, 0, 0, 0);
                m->unk0_29 = 1;
            }
            if (h->unk30 == 2) {
                h->unk30 = 3;
            }
            FLAGS4(m)->unk16 = 1;
            for (o = h->first; o != NULL; o = ((M003Member *) o->unk68)->next) {
                if (o != obj) {
                    FLAGS4((M003Member *) o->unk68)->unk16 = 1;
                }
            }
            if ((((M003TargetHeader *) obj->header)->flags & 0x80) && h->unk30 == 4) {
                h->unk30 = 3;
            }
        }
    } else {
        h->unk30 = 3;
    }
    return TRUE;
}

extern u8 D_800FE9EE;
extern int obj_id_is_special(s32 id);

/* Whether the current member wants to fire at its target, `dist` away (and turned at most `maxAngle` off) */
int func_m003_0CAA4(f32 dist, f32 arg1, s16 maxAngle) {
    Object *target = (Object *) sMember->shotBy;
    s16 angle;

    if (target == NULL) {
        return FALSE;
    }
    angle = func_80049D80(sObj->trans.rotation.y_rotation,
                          func_80049C84(sObj->trans.x_position - target->trans.x_position,
                                        sObj->trans.z_position - target->trans.z_position));
    if (angle < 0) {
        angle = -angle;
    }
    if (((M003BodyFlags *) &sBody->unk24)->unk11 && FLAGS4(sMember)->unk2 && !FLAGS8(sMember)->unk27) {
        if (!FLAGS4(sMember)->unk6 && !FLAGS4(sMember)->unk5) {
            return FALSE;
        }
    } else if (maxAngle < angle) {
        return FALSE;
    }
    if (!func_m003_0C324(sObj) || sHomeData->unk30 == 2 || sBssD0 <= dist ||
        (arg1 > 0.0f && arg1 < sBssD0) || sMember->unk4A || (sHomeData->flags & 0x1000) || sMember->onFire ||
        sMember->unk0_21 ||
        (sMember->unkB0 != NULL && !sMember->unkB0->unk2 &&
         !obj_id_is_special(((Object *) sMember->shotBy)->objectID)) ||
        sMember->unk0_29) {
        return FALSE;
    }
    return sHomeData->unk30 == 3 || D_800FE9EE == 7 || D_800FE9EE == 12 || D_800FE9EE == 9;
}

/* .data (still assembly; relocated against the .data start): the animation 0512C fires with, -1: none */
#define sFireAnim (*(s32 *) (rl_m003_17A10 + 0x1A24))

/*
 * A member's standard attack: aims at whoever shot it (or the closest player), and fires animation 5's
 * shot when 0CAA4 allows it (from farther away when one of the animation's parts fires)
 */
void func_m003_0CD34(Object *obj) {
    s32 anim;
    s32 i;
    f32 dist;
    f32 arg1;
    s32 found;
    UNUSED s32 pad[2];
    s32 shotBy;

    anim = troop_anim_pick(5, 1);
    found = FALSE;
    i = 4;
    if (!MEMBER_SEEN(sMember)) {
        shotBy = sMember->shotBy;
        sMember->shotBy = sClosestPlayer;
        func_m003_0C324(obj);
        if (sMember->shotBy == 0 ||
            (((Object *) sMember->shotBy)->behaviorId == 1 && !(sHomeData->unk91 & 1))) {
            sMember->shotBy = shotBy;
        }
    }
    if (anim != -1) {
        M003Anim *a = &rl_m003_17DB8[rl_m003_19278[sBodyIndex * 2] + anim];
        M003PartRow *row = &((M003PartRow *) rl_m003_17A10)[a->parts];

        while (i--) {
            if (row->b[i] == 1) {
                found = TRUE;
                break;
            }
        }
    }
    if (found) {
        dist = 275.0f;
        arg1 = 1200.0f;
    } else {
        dist = 0.0f;
        arg1 = dist;
    }
    if (func_m003_0CAA4(dist, arg1, 0x2000)) {
        if (anim == -1) {
            func_m003_04260(4, 0x11, 0, 0, 0);
            return;
        }
        if (sMember->unk1A != 5 && func_m003_04260(4, 5, 0, 0, 0)) {
            sFireAnim = anim;
            func_m003_0512C(6, 1.0f, 5);
            sFireAnim = -1;
        }
    }
}

#ifdef PORT_HOST
/* The host's twin: the ROM's 0CF40 takes nothing and calls 0C324 with nothing, so 0C324 gets the member in a0 as
   the body-update dispatch (sBodyUpdates[sBodyIndex](sObj)) left it. A host call passes nothing, and 0C324 read
   garbage. Here the member is passed on. */
void func_m003_0CF40(Object *obj) {
    s32 shotBy = sMember->shotBy;

    if (!MEMBER_SEEN(sMember)) {
        sMember->shotBy = sClosestPlayer;
        func_m003_0C324(obj);
        if (sMember->shotBy == 0) {
            sMember->shotBy = shotBy;
        }
    }
}
#else
void func_m003_0CF40(void) {
    s32 shotBy = sMember->shotBy;

    if (!MEMBER_SEEN(sMember)) {
        sMember->shotBy = sClosestPlayer;
        func_m003_0C324();
        if (sMember->shotBy == 0) {
            sMember->shotBy = shotBy;
        }
    }
}
#endif

extern void func_80003614(s32 handle);

/* A member is set on fire (or dies at once if its body cannot burn) */
void func_m003_0CFA8(Object *obj) {
    if (func_m003_05450(obj)) {
        if (sHomeData->kind != 0x112) {
            if (sBody->unk2B == 5 || ((M003BodyFlags *) &sBody->unk24)->fireproof) {
                ((M003Interact *) obj->interactObj)->sound = 6;
                func_m003_0C038(obj);
            } else {
                if (!sMember->headless && !sMember->onFire) {
                    if (sMember->sound != 0) {
                        func_80003614(sMember->sound);
                    }
                    func_80003410(func_80048E2C(0, 1) + 0x191, obj->trans.x_position, obj->trans.y_position,
                                  obj->trans.z_position, 4, &sMember->sound);
                }
                func_m003_044F4(obj);
                func_m003_04D08(8, 15, 13, 0);
                func_m003_04260(9, 11, 0, 0, 0);
            }
            sMember->onFire = 1;
            sMember->unk6_4 = 0;
            sMember->unk3C = 0.0f;
        }
    }
}

/* A level object entry built on the stack (a spark on a member) */
typedef struct M003Entry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 unk3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 padA[2];
    /* 0x0C */ Object * N64P owner;
} M003Entry;

extern s32 func_80005064(s32 arg0);

/* A member is electrocuted */
void func_m003_0D134(Object *obj) {
    M003Entry entry;

    if (func_m003_05450(obj)) {
        if (!FLAGS8(sMember)->shocked && sHomeData->kind != 0xE6) {
            if (func_m003_04260(0x12, 0x19, (u8) func_80005064(func_80048E2C(120, 140)), 0, 0)) {
                func_m003_04D08(0xB, 0x15, 0, 0);
            }
            FLAGS8(sMember)->shocked = 1;
            FLAGS8(sMember)->unk24 = 3;
            entry.objectID = 0x29A;
            entry.size = 0x10;
            entry.unk3 = 0;
            entry.x = obj->trans.x_position;
            entry.y = obj->trans.y_position;
            entry.z = obj->trans.z_position;
            entry.owner = obj;
            if ((sMember->spark = func_80005F14(&entry, 1)) != NULL) {
                sMember->spark->level_entry = NULL;
            }
        }
    }
}

/* Looks up the body description of a member (behaviour 0x18) */
s32 func_m003_0D2C0(Object *obj) {
    Object *home = ((M003Member *) obj->unk68)->home;

    if (obj->behaviorId != 0x18 || home == NULL) {
        return 0;
    }
    sBodyIndex = troop_slot_get(((M003Home *) home->unk68)->kind);
    if (sBodyIndex != -1) {
        sBody = (M003Body *) (D_800A38E0 + (sBodyIndex << 7));
    } else {
        sBody = NULL;
    }
    return (s32) sBody;
}

/* What a member's header (obj->header) gives its hit box */
typedef struct M003Header {
    /* 0x00 */ u8 pad0[0xB4];
    /* 0xB4 */ s16 hitX;
    /* 0xB6 */ s16 hitY;
    /* 0xB8 */ s16 hitZ;
    /* 0xBA */ u8 hitKind;
    /* 0xBB */ u8 padBB;
    /* 0xBC */ f32 hitRadius;
    /* 0xC0 */ f32 hitHeight;
} M003Header;

extern void func_m002_00000(void);

/* The member being set up joins the troop of `home` (once): its place in the troop's list, hit box and size (module m003, 0x0D360). */
static void troop_member_join(Object *home) {
    Object *first;
    M003Member *m;
    s32 n;
    M003Header *header;
    Object *next; /* only assigned: the original's register choice needs it */

    if (!sMember->unk0_24) {
        sMember->event = -1;
        sMember->earPos[0] = sObj->trans.x_position;
        sMember->earPos[1] = sObj->trans.y_position;
        sMember->earPos[2] = sObj->trans.z_position;
        sMember->unk9C = sObj->trans.rotation.y_rotation;
        sMember->lastX = sObj->trans.x_position;
        sMember->lastY = sObj->trans.y_position;
        sMember->lastZ = sObj->trans.z_position;
        n = 0;
        sMember->headless = obj_id_is_special(sHomeData->kind);
        if (home != NULL) {
            sMember->unkA8 = NULL;
            if (sHomeData->kind == 0xE6) {
                func_m002_00000();
            }
            first = sHomeData->first;
            if (first != NULL) {
                m = first->unk68;
                n = 1;
                while ((next = m->next) != NULL) {
                    if (m->unk15 >= n) {
                        n = m->unk15 + 1;
                    }
                    m = m->next->unk68;
                }
                if (m->unk15 >= n) {
                    n = m->unk15 + 1;
                }
                m->next = sObj;
                sMember->next = NULL;
            } else {
                sHomeData->first = sObj;
            }
            sMember->unk15 = n;
            sHomeData->unk0++;
            sHomeData->arrived++;
            sMember->unkA6 = sHomeData->unk2A;
            sMember->home = home;
            sMember->troop = sHomeData->unk64;
            if (sHomeData->moveKind == 4 || sHomeData->moveKind == 5) {
                sObj->trans.rotation.y_rotation = sMember->unk1C;
                sMember->unk46 = func_80048E2C(-3000, 3000);
            }
            if (sHomeData->unk1D) {
                sMember->unk17 = 10;
                sMember->unk0_28 = TRUE;
            }
            sMember->unk4E = func_80048E2C(0, 0x7FFF);
            if (sMember->placed) {
                sObj->modelIndex = sHomeData->unk62;
            }
            func_m003_0D2C0(sObj);
            if (sBody != NULL) {
                func_m003_04D08(0, 0x3B, 1, 3);
            }
            if (sBody->unk2B == 5) {
                ((M003Group *) &sMember->group)->fireproof = TRUE;
            }
            if (sHomeData->unk2 != 0) {
                sObj->trans.scale = sHomeData->unk2 * 0.01f;
            } else {
                sObj->trans.scale = 1.0f;
            }
            header = (M003Header *) sObj->header;
            obj_collision_spheres_init(sObj, sHomeData->unk2A, header->hitKind, 0x10, header->hitX, header->hitY, header->hitZ,
                          header->hitRadius, header->hitHeight, -1.0f, 1.0f, 0x11);
            /* the object's word at 0x34: its hit radius at its size */
            *(f32 *) ((u8 *) sObj + 0x34) = ((M003Header *) sObj->header)->hitRadius * sObj->trans.scale;
            sMember->unk0_24 = TRUE;
        }
    }
}

/* The level entry 0D810 spawns a member from (0x12 bytes) */
typedef struct M003SpawnEntry {
    /* 0x00 */ u16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 pad3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 yaw;
    /* 0x10 */ u8 unk10;
} M003SpawnEntry;

extern void troop_member_colours_get(Object *obj, u8 *r, u8 *g, u8 *b);

/* Spawns a member at the troop's home, thrown the home's way (when its ring gives none) */
static Object *func_m003_0D810(void) {
    M003SpawnEntry entry;
    f32 x;
    f32 y;
    f32 z;
    f32 ox;
    f32 oy;
    f32 oz;
    s16 yaw;
    u8 n;
    M003Node *node;
    u8 rg;
    u8 blue; /* the home's blue, a code here */
    f32 tmp;

    troop_member_colours_get(sHome, &rg, &rg, &blue);
    if (sHomeData->moveKind == 1 && (blue == 9 || blue == 8)) {
        sHomeData->moveKind = 2;
        ((u8 *) sHome->level_entry)[0x24] = 2;
        troop_member_colours_get(sHome, &rg, &rg, &blue);
    }
    sHomeData = sHome->unk68;
    entry.objectID = sHomeData->kind;
    entry.size = 0x12;
    entry.x = 0;
    entry.y = 0;
    entry.z = 0;
    entry.unkA = 0;
    entry.unkC = 0;
    entry.yaw = sHome->trans.rotation.y_rotation;
    entry.unk10 = 0;
    sObj = func_80005F14(&entry, 1);
    if (sObj != NULL) {
        sObj->level_entry = NULL;
        sMember = sObj->unk68;
    } else {
        return NULL;
    }
    if (sHomeData->unk1D != 0) {
        tmp = func_80049C30(sHomeData->unk1C << 8);
        sObj->velocity.x = func_80049C30(sHomeData->unk1B << 8) * tmp * sHomeData->unk1D;
        sObj->velocity.y = func_80049C34(sHomeData->unk1C << 8) * sHomeData->unk1D;
        tmp = func_80049C30(sHomeData->unk1C << 8);
        sObj->velocity.z = func_80049C34(sHomeData->unk1B << 8) * tmp * sHomeData->unk1D;
        if ((n = sHomeData->unk76) != 0) {
            sObj->velocity.x += func_80048E2C(-n, n);
            sObj->velocity.y += func_80048E2C(-sHomeData->unk76, sHomeData->unk76);
            sObj->velocity.z += func_80048E2C(-sHomeData->unk76, sHomeData->unk76);
        }
        sMember->unk1C = func_80049C84(sObj->velocity.x, sObj->velocity.z) - 0x8000;
    } else {
        sObj->velocity.x = 0.0f;
        sObj->velocity.y = 0.0f;
        sObj->velocity.z = 0.0f;
        sMember->unk1C = 0xC000 - (sHomeData->unk1B << 8);
    }
    x = sObj->velocity.x * sObj->velocity.x;
    if (sHomeData->kind2 == 2 || sBody->unk2C == 1) {
        sMember->unk1E = 0;
    } else {
        sMember->unk1E = func_80049C84(func_80097140(x), sObj->velocity.y) - 0x8000;
    }
    sMember->unk20 = func_80097140(sObj->velocity.y * sObj->velocity.y + x);
    sObj->trans.rotation.y_rotation = sMember->unk1C;
    sObj->trans.rotation.x_rotation = sMember->unk1E;
    sObj->trans.rotation.z_rotation = 0;
    switch (sHomeData->moveKind) {
        case 1:
            x = sHomeData->x;
            y = sHomeData->y;
            z = sHomeData->z;
            yaw = sHome->trans.rotation.y_rotation;
            troop_member_colours_get(sHome, &rg, &rg, &blue);
            if (blue == 5) {
                /* (*sHome). with the offset first: IDO then loads the position before converting the offset */
                sHomeData->x = (sHomeData->offset[0] << 4) + (*sHome).trans.x_position;
                sHomeData->y = (sHomeData->offset[1] << 4) + (*sHome).trans.y_position;
                sHomeData->z = (sHomeData->offset[2] << 4) + (*sHome).trans.z_position;
                sHome->trans.rotation.y_rotation =
                    func_80049C84(sHomeData->x - ((Object *) sClosestPlayer)->trans.x_position,
                                  sHomeData->z - ((Object *) sClosestPlayer)->trans.z_position);
                sObj->velocity.x = 0.0f;
                sObj->velocity.y = 0.0f;
                sObj->velocity.z = 0.0f;
                sObj->trans.rotation.y_rotation = sHome->trans.rotation.y_rotation;
            } else {
                sHomeData->x = sHome->trans.x_position;
                sHomeData->y = sHome->trans.y_position;
                sHomeData->z = sHome->trans.z_position;
            }
            func_m003_06D28(sHome, sMember->unk15, &ox, &oy, &oz);
            sHomeData->x = x;
            sHomeData->y = y;
            sHomeData->z = z;
            sHome->trans.rotation.y_rotation = yaw;
            sObj->trans.x_position = ox;
            sObj->trans.y_position = oy;
            sObj->trans.z_position = oz;
            break;
        case 6:
            node = &D_800FEA9C[func_m154_00130(sHome->trans.x_position, sHome->trans.y_position,
                                               sHome->trans.z_position, 0)];
            if (node != NULL) {
                sObj->trans.x_position = node->x;
                sObj->trans.y_position = node->y;
                sObj->trans.z_position = node->z;
            } else {
                sObj->trans.x_position = sHome->trans.x_position;
                sObj->trans.y_position = sHome->trans.y_position;
                sObj->trans.z_position = sHome->trans.z_position;
            }
            break;
        default:
            sObj->trans.x_position = sHome->trans.x_position;
            sObj->trans.y_position = sHome->trans.y_position;
            sObj->trans.z_position = sHome->trans.z_position;
    }
    sMember->lastX = sObj->trans.x_position;
    sMember->lastY = sObj->trans.y_position;
    sMember->lastZ = sObj->trans.z_position;
    return sObj;
}

/* A member's level entry */
typedef struct M003MemberEntry {
    /* 0x00 */ u8 pad0[0x4];
    /* 0x04 */ s16 x; /* all three 0: no place given */
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 yaw;   /* the way it is thrown, in 256ths of a turn */
    /* 0x0B */ u8 pitch; /* and how steeply */
    /* 0x0C */ u8 speed; /* and how fast */
    /* 0x0D */ u8 rotY;  /* its rotation, in 256ths of a turn */
    /* 0x0E */ u8 rotX;
    /* 0x0F */ u8 rotZ;
    /* 0x10 */ u8 model;
    /* 0x11 */ u8 troop; /* its troop's tag, 0: the nearest troop's */
    /* 0x12 */ s16 unk12; /* (member unk38-40) */
    /* 0x14 */ s16 unk14;
    /* 0x16 */ s16 unk16;
    /* 0x18 */ u8 unk18;
} M003MemberEntry;

extern Object *obj_find_nearest_of_type(f32 x, f32 y, f32 z, u8 type);

/*
 * A member is set up from its level entry: its troop, place, throw and rotation (an old-style definition:
 * 1477C calls it with nothing)
 */
void func_m003_0DF84(obj, entry)
    Object *obj;
    M003MemberEntry *entry;
{
    f32 c;

    sMember = (sObj = obj)->unk68;
    if (entry->x != 0 || entry->y != 0 || entry->z != 0) {
        sMember->placed = TRUE;
        if (entry->troop != 0) {
            sHome = (Object *) troop_find_by_tag((s16) entry->troop);
            sMember->unk38 = entry->unk12;
            sMember->unk3C = entry->unk14;
            sMember->unk40 = entry->unk16;
        } else {
            sHome = obj_find_nearest_of_type(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position,
                                             0x17);
            if (sHome != NULL) {
                sHomeData = sHome->unk68;
                sMember->troop = sHomeData->unk64;
                entry->troop = sHomeData->unk64;
            }
        }
        if (sHome != NULL) {
            sMember->home = sHome;
            sHomeData = sHome->unk68;
            sObj->modelIndex = entry->model;
        }
    } else {
        sMember->placed = FALSE;
    }
    if (sHome != NULL && sHomeData->unk33 == 0x1F && !sMember->unk0_4) {
        sObj->velocity.x = 0.0f;
        sObj->velocity.y = 0.0f;
        sObj->velocity.z = 0.0f;
        func_m003_03470(sObj);
    } else {
        sObj->trans.x_position = entry->x;
        sObj->trans.y_position = entry->y;
        sObj->trans.z_position = entry->z;
        c = func_80049C30(entry->pitch << 8);
        sObj->velocity.x = func_80049C30(entry->yaw << 8) * c * (u32) entry->speed;
        sObj->velocity.y = func_80049C34(entry->pitch << 8) * (u32) entry->speed;
        c = func_80049C30(entry->pitch << 8);
        sObj->velocity.z = func_80049C34(entry->yaw << 8) * c * (u32) entry->speed;
        rl_m003_03CAC(sObj);
        sObj->trans.rotation.y_rotation = entry->rotY << 8;
        sObj->trans.rotation.x_rotation = entry->rotX << 8;
        sObj->trans.rotation.z_rotation = entry->rotZ << 8;
    }
    if (sMember->placed) {
        sMember->unk57 = entry->unk18;
    } else {
        sMember->unk57 = sHomeData->unk8C;
        sHomeData->unk8C++;
    }
    troop_member_join(sHome);
}

extern void audspat_point_set_volume(s32 handle, u8 volume);
extern s32 func_80009A04(Object *obj, f32 dx, f32 dy, f32 dz); /* DKR objMoveXYZ */

/* Moves the member through the level: it lands, slides or bounces off what it hits (with a thud) (module m003, 0x0E3CC). */
static void troop_member_level_move(void) {
    HitResult hit;
    s32 r;
    f32 d;
    f32 dot;
    Vec3f *n;

    if (!sMember->unk0_25) {
        sMember->lastY += sObj->header->unk50->radius;
        sObj->trans.y_position += sObj->header->unk50->radius;
        func_8001CE10(1, (Vec3f *) &sMember->lastX, (Vec3f *) &sObj->trans.x_position,
                      &sObj->header->unk50->radius, 0xCE002000, 0, 0);
        r = func_80016208(sObj, &sMember->lastX, &sObj->trans.x_position, sObj->header->unk50->radius,
                          sObj->header->unk50->unk10, &hit);
        sMember->lastY -= sObj->header->unk50->radius;
        sObj->trans.y_position -= sObj->header->unk50->radius;
        sMember->unk18 = ((u8 *) &hit)[0x25];
        if (r != 0) {
            if (sMember->unk1A == 0x13) {
                if (sMember->unk0_11) {
                    sMember->unk4B = 0;
                    func_m003_04398(2, 0);
                    sMember->unk0_26 = FALSE;
                    sMember->unk0_11 = FALSE;
                }
            } else {
                sMember->unk0_26 = FALSE;
            }
        } else {
            sMember->unk0_26 = TRUE;
            if (sMember->unk1A == 0x13) {
                sMember->unk0_11 = TRUE;
            }
        }
        sMember->lastX = sObj->trans.x_position;
        sMember->lastY = sObj->trans.y_position;
        sMember->lastZ = sObj->trans.z_position;
        if (r != 0) {
            d = func_80097140(sObj->velocity.x * sObj->velocity.x + sObj->velocity.y * sObj->velocity.y +
                              sObj->velocity.z * sObj->velocity.z);
            if (BODY_BOUNCE(sBody)) {
                if (d != 0.0f) {
                    sObj->velocity.x /= -d;
                    sObj->velocity.y /= -d;
                    sObj->velocity.z /= -d;
                }
                n = &hit.pos;
                dot = 2.0f * (n->z * sObj->velocity.z + (n->x * sObj->velocity.x + n->y * sObj->velocity.y));
                d *= 0.7f;
                sObj->velocity.x = (n->x * dot - sObj->velocity.x) * d;
                sObj->velocity.y = (n->y * dot - sObj->velocity.y) * d;
                sObj->velocity.z = (n->z * dot - sObj->velocity.z) * d;
            } else {
                if (sMember->unk18 & 0x12) {
                    sObj->velocity.y = 0.0f;
                } else {
                    sObj->velocity.y = -sObj->velocity.y * 0.5f;
                }
                sMember->unk0_26 = FALSE;
            }
            if (FLAGS4(sMember)->landed == 0) {
                func_80003410(0x47, sObj->trans.x_position, sObj->trans.y_position, sObj->trans.z_position, 4,
                              &sMember->thud);
                if (sMember->thud != 0) {
                    dot = d * 0.14285715f;
                    if (dot > 1.0f) {
                        dot = 1.0f;
                    }
                    audspat_point_set_volume(sMember->thud, 127.0f * dot);
                }
            }
            FLAGS4(sMember)->landed = 7;
        }
        if (((M003BodyFlags *) &sBody->unk24)->unk10 && !sMember->busy) {
            sObj->velocity.y -= 1.0f;
        }
        sObj->velocity.x *= 0.97f;
        sObj->velocity.y *= 0.97f;
        sObj->velocity.z *= 0.97f;
        func_80009A04(sObj, sObj->velocity.x, sObj->velocity.y, sObj->velocity.z);
    }
}

extern void func_m149_01D20(Object *obj, f32 updateRate);
extern void rl_m003_03CAC(Object *obj);

/* Moves the member by its velocity (module 149 moves troop 0x67's; 0E3CC those that walk on the level),
   and the object that follows it with it */
void func_m003_0E9F0(Object *obj) {
    M003Member *m = sMember;

    if (m->unk0_9 && !m->unk0_4) {
        return;
    }
    if (sHomeData->kind == 0x67) {
        func_m149_01D20(obj, sUpdateRate);
        return;
    }
    if ((sHomeData->flags & 0x30) || m->unk0_18) {
        troop_member_level_move();
        rl_m003_03CAC(obj);
    } else {
        m->lastX = obj->trans.x_position;
        sMember->lastY = obj->trans.y_position;
        sMember->lastZ = obj->trans.z_position;
        func_80009A04(obj, obj->velocity.x, obj->velocity.y, obj->velocity.z);
    }
    if (sMember->follower != NULL) {
        sMember->follower->trans.x_position = obj->trans.x_position;
        sMember->follower->trans.y_position = obj->trans.y_position;
        sMember->follower->trans.z_position = obj->trans.z_position;
        sMember->follower->segmentID = obj->segmentID;
    }
}

extern void func_m141_00280(Object *obj, s16 **cmd);
#define sCmdList ((s16 *) sBss28) /* 0EB40's joint command list (s16 pairs, 0x1000 ends it) */
#define GROUP(m) ((M003Group *) &(m)->group)
#define SHOOTER_AT(i) (((M003Interact *) ((Object *) sMember->shotBy)->interactObj)->centre[i])

#ifdef NON_MATCHING
/*
 * The member's joint commands for this frame: its turn shared out over the body's turn joints, its aiming
 * joints turned towards its shooter (or back to rest), and its lost parts' joints. Returns the list.
 * NON_MATCHING: ROM length and frame (1384 words, 152), 239 aligned rows (round 78; 970 in
 * round 76, the first body of round 54 was 1379 words at frame 160). Round 76's frame: each
 * `speed += func_m003_079D8(...)` held a temp word (the step is now carried in dy), and the lost part's joint
 * index was a ninth register local (now `part *= 6`). Round 78: uopt now holds the ROM's t0-t3 (sBody, -1, 15,
 * 6) and the turn block computes w1/w2 before `if (flag)`, from reading the turn weights at each use (the
 * stores after them may alias the fields, so IDO can't sink them; the frame word that costs is the a/b/c
 * locals' old word, now held), the lost parts' early return (the ROM duplicates the tail) and `while (j--)`.
 * `part` is u32 so its `* 6` shares the turn joints' register 6 (t3) as in the ROM (the aim joints' signed
 * `* 6` then uses shifts). Case 0x21 reads the joint through `held`, set before the first store, so sMember
 * stays in v0 from the rate as in the ROM; that alone made uopt hoist &sBody out of the lost-parts loop (t4),
 * which the empty `if (i)` there undoes. Left: uopt now keeps &sBody in t1 over the head (the rate, the turn
 * joints, the body-flag tests: the ROM loads sBody with lui/lw each time) and reads the turn weights
 * 2, 0, 1; the ROM reloads cmd after aim1's last store; the aim blocks' turn * w0 temp is one word higher.
 */
s16 *func_m003_0EB40(Object *obj) {
    s16 *held;
    s32 d;
    u32 part;
    s16 *cmd;
    s32 total;
    f32 turn;
    f32 scale;
    f32 w0;
    f32 w1;
    f32 w2;
    f32 w3;
    s32 flag;
    M003Anim *anim;
    f32 rate;
    s32 i;
    s32 j;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 dist;
    UNUSED s16 pad;
    s16 pitch;
    s16 yaw;
    s16 base;
    s16 hi;
    s16 lo;

    cmd = sCmdList;
    sObj = obj;
    turn = 0.0f;
    w0 = 0.0f;
    w3 = 0.0f;
    sMember = obj->unk68;
    if (sMember->unk6_0 < 2U || !func_m003_0D2C0(obj) || (anim = func_m003_04428(obj)) == NULL) {
        *cmd = 0x1000;
        return sCmdList;
    }
    rate = sBody->turnStep << sMember->unk9;
    switch (sBodyIndex) {
        case 0x21:
            held = (s16 *) &sMember->unkA8;
            *cmd++ = 0x22;
            *cmd++ = *held;
        case 0x22:
            *cmd++ = 2;
            *cmd++ = -obj->trans.rotation.y_rotation;
            *cmd++ = 8;
            *cmd++ = obj->trans.rotation.y_rotation;
            break;
        case 0x17:
            func_m141_00280(obj, &cmd);
            break;
    }
    flag = anim->unk3 == 0x3E || sMember->animSet == 5;
    if (anim->unk3 == 0x3F) {
        sMember->unk10 = 0;
    }
    total = (sBody->turnWeights[0] + sBody->turnWeights[1] + sBody->turnWeights[2]) << 7;
    if (total != 0 && sMember->unkC != 0) {
        turn = sMember->unkC;
        if (flag) {
            total += 0x2F80;
        }
        if (total < turn) {
            turn = total;
        } else if (turn < -total) {
            turn = -total;
        }
        scale = 1.0f / (total >> 7);
        w0 = sBody->turnWeights[0] * scale;
        w1 = sBody->turnWeights[1] * scale;
        w2 = sBody->turnWeights[2] * scale;
        if (flag) {
            w3 = 95.0f * scale;
        }
        *cmd++ = sBody->turns[0] * 6U + 2;
        *cmd++ = turn * w0;
        *cmd++ = sBody->turns[1] * 6U + 2;
        *cmd++ = turn * w1;
        *cmd++ = sBody->turns[2] * 6U + 2;
        *cmd++ = turn * w2;
        if (flag) {
            *cmd++ = 0x2074;
            *cmd++ = turn * w3;
        }
    }
    if (((M003BodyFlags *) &sBody->unk24)->unk11) {
        GROUP(sMember)->aim0On = FALSE;
        GROUP(sMember)->aim1On = FALSE;
        GROUP(sMember)->aim0InRange = FALSE;
        GROUP(sMember)->aim1InRange = FALSE;
        if (anim->aim == 0) {
            GROUP(sMember)->aiming = FALSE;
        } else {
            GROUP(sMember)->aiming = TRUE;
        }
    }
    if (((M003BodyFlags *) &sBody->unk24)->unk11 && sMember->shotBy != 0 && MEMBER_SEEN(sMember) &&
        anim->aim != 0) {
        if ((anim->aim & 1) && sBody->aim0Joint != 0) {
            dx = sMember->aim0Pos[0] - SHOOTER_AT(0);
            dz = sMember->aim0Pos[2] - SHOOTER_AT(2);
            dist = func_80097140(dx * dx + dz * dz);
            base = turn * w0 + sObj->trans.rotation.y_rotation - 16384.0f;
            yaw = func_80049D80(base, (s16) -func_80049C84(dz, dx));
            hi = sBody->aim0YawMax << 7;
            lo = -sBody->aim0YawMin << 7;
            if (yaw < hi && lo < yaw) {
                GROUP(sMember)->aim0InRange = TRUE;
            }
            d = (s16) func_80049D80(sMember->aim0Yaw, yaw);
            if (d < 0x200 && d > -0x200) {
                GROUP(sMember)->aim0On = TRUE;
            }
            if (hi < yaw) {
                yaw = hi;
            }
            if (yaw < lo) {
                yaw = lo;
            }
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim0Yaw, yaw), sMember->aim0YawSpeed, rate);
            sMember->aim0YawSpeed += dy;
            sMember->aim0Yaw += sMember->aim0YawSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim0Joint * 6 + 2;
            *cmd++ = sMember->aim0Yaw;
            pitch = -func_80049C84(sMember->aim0Pos[1] - SHOOTER_AT(1), dist);
            d = (s16) func_80049D80(sMember->aim0Pitch, pitch);
            if (d >= 0x200 || d <= -0x200) {
                GROUP(sMember)->aim0On = FALSE;
            }
            if (pitch > 0x2000) {
                pitch = 0x2000;
            }
            if (pitch < -0x1000) {
                pitch = -0x1000;
            }
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim0Pitch, pitch), sMember->aim0PitchSpeed, rate);
            sMember->aim0PitchSpeed += dy;
            sMember->aim0Pitch += sMember->aim0PitchSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim0Joint * 6;
            *cmd++ = sMember->aim0Pitch;
        }
        if ((anim->aim & 2) && sBody->aim1Joint != 0) {
            dx = sMember->aim1Pos[0] - SHOOTER_AT(0);
            dz = sMember->aim1Pos[2] - SHOOTER_AT(2);
            dist = func_80097140(dx * dx + dz * dz);
            base = turn * w0 + sObj->trans.rotation.y_rotation - 16384.0f;
            yaw = func_80049D80(base, (s16) -func_80049C84(dz, dx));
            hi = sBody->aim1YawMax << 7;
            lo = -sBody->aim1YawMin << 7;
            if (yaw < hi && lo < yaw) {
                GROUP(sMember)->aim1InRange = TRUE;
            }
            d = (s16) func_80049D80(sMember->aim1Yaw, yaw);
            if (d < 0x200 && d > -0x200) {
                GROUP(sMember)->aim1On = TRUE;
            }
            if (hi < yaw) {
                yaw = hi;
            }
            if (yaw < lo) {
                yaw = lo;
            }
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim1Yaw, yaw), sMember->aim1YawSpeed, rate);
            sMember->aim1YawSpeed += dy;
            sMember->aim1Yaw += sMember->aim1YawSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim1Joint * 6 + 2;
            *cmd++ = sMember->aim1Yaw;
            pitch = -func_80049C84(sMember->aim1Pos[1] - SHOOTER_AT(1), dist);
            d = (s16) func_80049D80(sMember->aim1Pitch, pitch);
            if (d >= 0x200 || d <= -0x200) {
                GROUP(sMember)->aim1On = FALSE;
            }
            if (pitch > 0x2000) {
                pitch = 0x2000;
            }
            if (pitch < -0x1000) {
                pitch = -0x1000;
            }
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim1Pitch, pitch), sMember->aim1PitchSpeed, rate);
            sMember->aim1PitchSpeed += dy;
            sMember->aim1Pitch += sMember->aim1PitchSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim1Joint * 6;
            *cmd++ = sMember->aim1Pitch;
        }
    } else {
        /* back to rest (the second pair writes the yaw twice, as the original does) */
        if (sBody->aim0Joint != 0) {
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim0Yaw, 0), sMember->aim0YawSpeed, rate);
            sMember->aim0YawSpeed += dy;
            sMember->aim0Yaw += sMember->aim0YawSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim0Joint * 6 + 2;
            *cmd++ = sMember->aim0Yaw;
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim0Pitch, 0), sMember->aim0PitchSpeed, rate);
            sMember->aim0PitchSpeed += dy;
            sMember->aim0Pitch += sMember->aim0PitchSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim0Joint * 6 + 2;
            *cmd++ = sMember->aim0Yaw;
        }
        if (sBody->aim1Joint != 0) {
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim1Yaw, 0), sMember->aim1YawSpeed, rate);
            sMember->aim1YawSpeed += dy;
            sMember->aim1Yaw += sMember->aim1YawSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim1Joint * 6 + 2;
            *cmd++ = sMember->aim1Yaw;
            dy = func_m003_079D8((s16) func_80049D80(sMember->aim1Pitch, 0), sMember->aim1PitchSpeed, rate);
            sMember->aim1PitchSpeed += dy;
            sMember->aim1Pitch += sMember->aim1PitchSpeed * D_800FE9F8 * 0.5f;
            *cmd++ = sBody->aim1Joint * 6 + 2;
            *cmd++ = sMember->aim1Yaw;
        }
    }
    i = 0;
    if (sMember->lostParts == 0) {
        *cmd = 0x1000;
        return sCmdList;
    }
    do {
        if (sMember->lostParts & (1 << i)) {
            part = -1;
            if (i) {} /* (no code: splits the block before the sBody reload, for uopt's colouring) */
            j = sBody->numParts;
            while (j--) {
                if (sBody->parts[j].bit == i) {
                    part = sBody->parts[j].joint;
                }
            }
            if (part != -1) {
                part *= 6;
                *cmd++ = part | 0x4000;
                *cmd++ = 0x20;
                *cmd++ = (part + 2) | 0x4000;
                *cmd++ = 0x20;
                *cmd++ = (part + 4) | 0x4000;
                *cmd++ = 0x20;
            }
        }
        i++;
    } while (i != 15);
    *cmd = 0x1000;
    return sCmdList;
}
#else
INCLUDE_ASM("asm/nonmatchings/modules/m003", func_m003_0EB40);
#endif

/* A member loses its head to `by` */
void func_m003_100E0(Object *obj, Object *by) {
    s32 *byData = by->unk68;

    obj->interactObj->hitPoints = 0;
    ((M003Interact *) obj->interactObj)->hitBy = by;
    func_m003_0D2C0(obj);
    func_m003_10548(obj, *byData);
    if (sBody->headPart != 0x1F) {
        ((M003Interact *) obj->interactObj)->part = sBody->headPart;
        func_m003_0C0A0(obj);
    }
}

/*
 * Picks the member's parts for its animation: those of its animation's row whose frame lies between the
 * object's frame and the same distance past it (or 0 at frame 0), in order, the rest 7 (none). Called
 * from 10600.
 */
void func_m003_10160(void) {
    M003Anim *anim;
    f32 frame;
    f32 end;
    s32 n;
    s32 i;
    f32 *row;

    anim = func_m003_04428(sObj);
    frame = sObj->unk28;
    end = sObj->unk28 + (frame - sMember->unk60);
    ((M003Parts *) &sMember->unk4)->part0 = 7;
    ((M003Parts *) &sMember->unk4)->part1 = 7;
    n = 0;
    ((M003Parts *) &sMember->unk4)->part2 = 7;
    ((M003Parts *) &sMember->unk4)->part3 = 7;
    if (anim->parts != 0x7F) {
        row = (f32 *) &((M003PartRow *) rl_m003_17A10)[anim->parts];
        i = 3;
        do {
            if ((sObj->unk28 <= row[i] && row[i] <= end) || (sMember->unk60 == 0.0f && row[i] == 0.0f)) {
                sMember->partsSet = TRUE;
                switch (n++) {
                    case 0:
                        ((M003Parts *) &sMember->unk4)->part0 = i;
                        break;
                    case 1:
                        ((M003Parts *) &sMember->unk4)->part1 = i;
                        break;
                    case 2:
                        ((M003Parts *) &sMember->unk4)->part2 = i;
                        break;
                    case 3:
                        ((M003Parts *) &sMember->unk4)->part3 = i;
                        break;
                }
            }
        } while (i--);
    }
}

extern void obj_spawn_particle(Object *obj, s32 updateRate);

/*
 * The member's particles: while it burns (or in state 0x33) from a random point of its hit shape
 * instead of its position (called from 10600)
 */
void func_m003_10354(void) {
    f32 x;
    f32 y;
    f32 z;
    f32 r;
    s16 angle;
    f32 dy;

    if (sMember->onFire || sMember->unkA == 0x33) {
        x = sObj->trans.x_position;
        y = sObj->trans.y_position;
        z = sObj->trans.z_position;
        r = func_80048E2C(0, ((M003Interact *) sObj->interactObj)->radius);
        angle = func_80048E2C(-0x8000, 0x7FFF);
        sObj->trans.x_position += func_80049C34(angle) * r;
        if (sMember->unkA == 0x33) {
            dy = 0.0f;
        } else {
            dy = func_80048E2C(0, 2.0f * ((M003Interact *) sObj->interactObj)->height);
        }
        sObj->trans.y_position += dy;
        sObj->trans.z_position += func_80049C30(angle) * r;
        obj_spawn_particle(sObj, D_800FE9F8);
        sObj->trans.x_position = x;
        sObj->trans.y_position = y;
        sObj->trans.z_position = z;
    } else {
        obj_spawn_particle(sObj, D_800FE9F8);
    }
}

/* A player shoots a member */
void func_m003_10548(Object *obj, s32 shotBy) {
    M003Member *m = obj->unk68;

    if (obj->objectID != 0x112) {
        if (m->headless) {
            sAlert = 1;
            sAlertKind = 10;
        } else if (D_800FE9FC == 1) {
            sAlert = 2;
            sAlertKind = 10;
        }
        m->shotBy = shotBy;
    }
}

/* Makes every member of the current troop blame `shotBy` (module m003, 0x105B8). */
static void troop_blame_all(Object *shotBy) {
    Object *obj = sHomeData->first;
    M003Member *m;

    while (obj != NULL) {
        m = obj->unk68;
        obj = m->next;
        m->shotBy = (s32) shotBy;
    }
    sHomeData->unk30 = 3;
}

/*
 * Per troop slot (troop_slot_get, also sBodyIndex): its members' hurt and death sounds, each a base and a
 * random range (10600), and the sound its kind's members make, 0: none (1398C)
 */
typedef struct M003SlotSound {
    /* 0x0 */ u16 hurt;
    /* 0x2 */ u16 death;
    /* 0x4 */ u8 hurtRange;
    /* 0x5 */ u8 deathRange;
    /* 0x6 */ u16 sound;
} M003SlotSound;
extern M003SlotSound rl_m003_19460[];

/* The word at the member's 0x10 as bit fields (10600 reads unk13_0 through it; NOT PORTABLE: IDO's big-endian bit fields) */
typedef struct M003Word10 {
    u32 pad4 : 28;
    u8 unk13_0 : 4; /* (a u8 field: the ROM compares it signed) */
} M003Word10;
#define WORD10(m) ((M003Word10 *) &(m)->unk10)

/* Per body (sBodyIndex): an update run each frame, NULL: none (.data, still assembly) */
extern void (* N64P rl_m003_19350[])(Object *obj);
#define sBodyUpdates rl_m003_19350
/* Per way state (unk1A): where the member heads for, NULL: its place in the troop (.data) */
extern void (* N64P rl_m003_19610[])(Object *obj, f32 *x, f32 *y, f32 *z);
#define sWayTargets rl_m003_19610

/* A piece thrown off a hit body part (0x14 bytes) */
typedef struct M003Piece {
    M003_SHOT_HEAD; u8 unkA, unkB; f32 height; Object * N64P owner;
} M003Piece;
/* A piece of a lost body part that flies off (0x14 bytes) */
typedef struct M003Chunk {
    M003_SHOT_HEAD; u8 padA[2]; Object * N64P owner; u8 unk10, unk11, unk12;
} M003Chunk;
/* The splash or dust a falling body makes (0x10 bytes) */
typedef struct M003Splash {
    M003_SHOT_HEAD; u8 unkA, unkB, unkC;
} M003Splash;

extern void obj_fire_emitter(Object *obj, f32 x, f32 y, f32 z, s32 kind);
extern void zone_add(f32 x, f32 y, f32 z, f32 a, f32 b, f32 c, s32 d, s32 e);
extern void objflag_set(u8 flag);
extern s32 runlink_load_target_module(void *addr); /* loads the module a function pointer points into */
extern void func_m003_167A0(u32 id, s16 x, s16 y, s16 z, u8 arg4, u8 arg5, u8 arg6);
extern void func_m003_179B0(s32 arg0, s32 arg1);
extern s32 func_m003_17910(f32 x, f32 z, s32 index);
extern M003Event *rl_m003_062A0(void);
extern void rl_m003_09CE4(Object *obj);
extern void rl_m003_0E9F0(Object *obj);
extern void rl_m003_0B9A0(void);
extern void rl_m003_0BBC4(void);
extern void rl_m003_0B9E0(void);
extern void rl_m003_0BA94(void);
extern void rl_m003_0BA20(void);
extern void rl_m003_0BFC4(void);
extern void rl_m003_0BB50(void);
extern void rl_m003_0BAD4(void);
extern s16 rl_m003_0B040(f32 dist, f32 arg1, f32 arg2);
extern void rl_m003_10160(void);
extern void rl_m003_10354(void);
extern void rl_m003_142F0(s32 arg0, s32 count);
extern void rl_m003_09680(void);

/*
 * The troop member's update: counters, the shooter it blames, the event it noticed, the body parts hit this
 * frame (thrown off as pieces), its hit points (hurt and death sounds, the death fall), then, alive, where it
 * heads, its turn, its animation and move, and its tilt from the change of speed.
 * Which variable carries which value is the ROM's (uopt colours each variable as one): the last part loop has
 * its own index `j`, the flash's object goes through `by`, the fall's step through the dead parameter, and the
 * troop's state through `angle` where that is unset.
 * NOT PORTABLE: the bit-field views (IDO's big-endian layout). Faithful to the ROM: a body part's thrown-off
 * pieces read the hit's shooter even when there is none (guarded under NON_MATCHING, the portable build).
 */
void func_m003_10600(Object *obj, s32 updateRate) {
    s16 hi;
    s16 lo;
    s16 angle;
    s16 turn;
    s16 yaw;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 c;
    f32 s;
    f32 velX;
    f32 velZ;
    Object *by;
    M003Event *e;
    s32 anim;
    s32 go;
    f32 speed;
    f32 radius;
    s32 i;
    HitResult hit;
    M003BodyPart *part;
    M003Splash splash;
    M003SlotSound *snd;
    s32 sound;

    velX = obj->velocity.x;
    velZ = obj->velocity.z;
    if (!func_m003_05450(obj)) {
        return;
    }
    D_800FE9F8 = updateRate;
    sUpdateRate = updateRate;
    sHitPart = -1;
    sMember->unk0_0 = FALSE;
    sMember->unk0_1 = FALSE;
    if (sHomeData->unk30 == 9) {
        if (!sMember->placed) {
            sHomeData->unk8C--;
        }
        func_m003_09A14(sObj);
        return;
    }
    yaw = sObj->trans.rotation.y_rotation;
    by = (Object *) sShotBy;
    if (by != NULL) {
        if (by->behaviorId == 2) {
            UNUSED u8 *data; /* (the ROM's frame word) */
            Object *o = *(Object **) ((u8 *) ((Object *) sShotBy)->unk68 + 0x24);

            if (((u8 *) o->unk68)[0x10D] == 0) {
                sShotBy = (s32) o;
                sMember->shotBy = sShotBy;
            }
        } else if (by->behaviorId == 1) {
            u8 *data = ((Object *) sShotBy)->unk68;
            Object *o = *(Object **) (data + 0x50C);

            if (data[0x10D] != 0 && o != NULL) {
                sShotBy = (s32) o;
                sMember->shotBy = sShotBy;
            }
        }
    }
    sMember->unk4E++;
    if (sMember->unk4A != 0) {
        sMember->unk4A--;
    }
    if (FLAGS4(sMember)->landed) {
        FLAGS4(sMember)->landed--;
    }
    if (sMember->unk13_4) {
        sMember->unk13_4--;
    }
    if (sMember->onFire) {
        sObj->particleEmittersEnabled = 1;
        if (sObj->interactObj->hitPoints > 0) {
            f32 rate = sHomeData->unk2A * 0.0025f;

            if (rate < 1.0f) {
                rate = 1.0f;
            }
            sObj->interactObj->hitPoints = sObj->interactObj->hitPoints - rate * sUpdateRate;
            if (sObj->interactObj->hitPoints <= 0 && !sMember->headless) {
                ((M003Interact *) sObj->interactObj)->sound = 6;
                func_m003_0C038(sObj);
            }
        }
    }
    if (sMember->follower != NULL) {
        func_800079B8(sMember->follower);
        sMember->follower = NULL;
    }
    /* (the header's u16 at 0x14) */
    if (sHomeData->unk30 == 3 && (*(u16 *) &sObj->header->pad4[0x14 - 0x4] & 0x80)) {
        Object *o = (Object *) sMember->shotBy;

        if (o != NULL && (o->behaviorId == 1 || o->behaviorId == 2)) {
            func_m003_0C324(sObj);
        }
    }
    if (sHomeData->kind == 0x8D) {
        func_m003_167A0((u32) sObj + 1, sObj->trans.x_position, sObj->trans.y_position, sObj->trans.z_position, 1,
                        8, 0);
        func_m003_167A0((u32) sObj, sObj->trans.x_position, sObj->trans.y_position, sObj->trans.z_position, 4, 9,
                        0);
    }
    if ((sHomeData->flags & 0x800) && !sHomeData->unk75 && !sMember->headless) {
        if (D_800F31E0[sObj->segmentID + 1]) {
            sMember->unk0_16 = TRUE;
            sMember->unk0_15 = FALSE;
            sMember->unk58 = 150;
        } else if (sMember->unk0_16) {
            sMember->unk58--;
            if (sMember->unk58 == 0) {
                sMember->unk0_15 = TRUE;
            }
        }
    }
    if (sMember->unk1A != 7) {
        e = rl_m003_062A0();
        if (e != NULL) {
            by = (Object *) (e->id & ~3);
        again:
            switch (e->unk7) {
                case 1:
                    if (by != NULL && by->behaviorId == 1 && sHomeData->unk30 == 2 && (sHomeData->unk91 & 1)) {
                        troop_blame_all(by);
                        break;
                    }
                    if (sHomeData->unk30 != 2 || sHomeData->unk32 == 0x21 || sMember->unk1A == 0xF) {
                        break;
                    }
                    if (by != NULL && by->behaviorId == 1 && sMember->headless && FLAGS4(sMember)->unk16) {
                        break;
                    }
                    if (sMember->event != (s16) (e - sEvents)) {
                        if (++FLAGS8(sMember)->unk28 >= 6) {
                            e->unk7 = 4;
                            goto again;
                        }
                    }
                    func_m003_04260(0xE, 0xF, 0, 0, 0);
                    break;
                case 2:
                case 8:
                    /* (the state goes through `angle`, unset until the throw: the ROM's register for it. The
                     * `| 0` changes no value and makes no code: with it IDO compares as it does an expression,
                     * the constant's register first, `bne t3, a0`; the plain variable gives `bne a0, t3`) */
                    if (((angle = sHomeData->unk30) == 2 || (angle | 0) == 3) &&
                        (sHomeData->unk32 == 0xE || sHomeData->unk32 == 0xF || sHomeData->unk32 == 9 ||
                         sHomeData->unk32 == 0xA || sHomeData->unk32 == 0xB)) {
                        if (sMember->event != (s16) (e - sEvents)) {
                            if (++FLAGS8(sMember)->unk28 >= 6) {
                                e->unk7 = 4;
                                goto again;
                            }
                        }
                        sMember->unk4A = 0;
                        func_m003_04260(0xE, 0xF, 0, 0, 0);
                    }
                    break;
                case 4:
                    if (sHomeData->unk30 == 2 && !FLAGS4(sMember)->unk16) {
                        sHomeData->unk30 = 3;
                    }
                    break;
                case 5:
                    if (sHomeData->unk30) {} /* (the ROM keeps sHomeData in a register here: no temporary) */
                    sHomeData->unk30 = 4;
                    break;
                case 7:
                    sHomeData->unk33 = 0x21;
                    sHomeData->unk2E = 50;
                    break;
                case 9:
                    func_m003_044F4(sObj);
                    sMember->shotBy = (s32) by;
                    func_m003_04260(0xE, 0x18, 0, 0, 0);
                    break;
            }
            sMember->event = (s16) (e - sEvents);
        } else {
            sMember->event = -1;
        }
    }
    func_m003_058A4(sObj);
    if (sMember->unkA0 != 0) {
        M003Piece piece;

        i = sBody->numParts;
        while (i--) {
            if (((1 << sBody->parts[i].bit) & sMember->unkA0) && (part = &sBody->parts[i]) != NULL) {
                piece.objectID = 0x36;
                piece.size = sizeof(M003Piece);
                piece.unk3 = 0;
                piece.x = 0;
                piece.y = 0;
                piece.z = 0;
                piece.unkA = part->unk4;
                piece.unkB = part->unk5;
                piece.owner = obj;
                piece.height = obj->trans.y_position;
                {
                    Object *o = func_80005F14(&piece, 1);

                    if (o != NULL) {
                        o->level_entry = NULL;
                    }
                }
            }
        }
        sMember->lostParts |= sMember->unkA0;
        sMember->unkA0 = 0;
    }
    if (sMember->unkA2 != 0) {
        i = sBody->numParts;
        while (gMainPoolFreeBytes > 0xC000 && i--) {
            M003Chunk chunk;
            Object *o;
            Object *hitBy;
            f32 scale;

            if (!((1 << sBody->parts[i].bit) & sMember->unkA2)) {
                continue;
            }
            /* (the instance goes through `o`: the ROM holds it in a register of its own) */
            if (((M003ModelInst *) (o = (Object *) sObj->modelInstances[0]))->model->unk2F == 0) {
                return;
            }
            hitBy = ((M003Interact *) sObj->interactObj)->hitBy;
            if (hitBy != NULL) {
                scale = 3.0f / func_80097140(hitBy->velocity.x * hitBy->velocity.x +
                                             hitBy->velocity.y * hitBy->velocity.y +
                                             hitBy->velocity.z * hitBy->velocity.z);
                if (scale > 1000.0f) {
                    scale = 1000.0f;
                }
            } else {
                scale = 3.0f;
            }
            part = &sBody->parts[i];
            if (part != NULL) {
                if (part->unk6 == 0xE) {
                    chunk.objectID = 0x89;
                    chunk.size = sizeof(M003Chunk);
                    chunk.unk3 = 0;
                    chunk.x = 0;
                    chunk.y = 0;
                    chunk.z = 0;
                    chunk.unk10 = part->unk4;
                    chunk.unk11 = part->unk5;
                    chunk.owner = sObj;
                    chunk.unk12 = part->kind;
                    o = func_80005F14(&chunk, 1);
                    if (o != NULL && hitBy != NULL) {
                        o->velocity.x = hitBy->velocity.x * scale;
                        o->velocity.y = hitBy->velocity.y * scale;
                        o->velocity.z = hitBy->velocity.z * scale;
                    }
                } else {
                    /* NOT PORTABLE: hitBy may be NULL here; the ROM reads through it all the same (a trap on
                     * the console). The portable build skips the emitter then. */
#ifdef NON_MATCHING
                    if (hitBy != NULL)
#endif
                    obj_fire_emitter(obj, hitBy->velocity.x * scale, hitBy->velocity.y * scale,
                                  hitBy->velocity.z * scale, part->unk6);
                }
            }
            sHitPart = i;
            sHitCount = func_80048E2C(2, 4);
        }
        sMember->lostParts |= sMember->unkA2;
        sMember->unkA2 = 0;
    }
    if (sMember->unkA6 < sObj->interactObj->hitPoints) {
        sObj->interactObj->hitPoints = sMember->unkA6;
    }
    if (sMember->unkA6 != sObj->interactObj->hitPoints) {
        FLAGS8(sMember)->unk28 = 5;
        if (sHomeData->kind == 0xE6) {
            sMember->unkA4 |= 1 << ((M003Interact *) obj->interactObj)->part;
        } else {
            i = sBody->numParts;
            while (i--) {
                if (((M003Interact *) obj->interactObj)->part == sBody->parts[i].part) {
                    sMember->unkA4 |= 1 << sBody->parts[i].unk7;
                    break;
                }
            }
        }
        if (sHomeData->unk30 == 2) {
            sHomeData->unk30 = 3;
            sMember->unk10 = 0;
        }
        sMember->unkA6 = sObj->interactObj->hitPoints;
        if (sMember->unkA6 <= 0) {
            snd = &rl_m003_19460[sBodyIndex];
            sound = snd->death;
            if (sound != 0) {
                s32 range;

                range = snd->deathRange;

                if (sMember->sound != 0) {
                    func_80003614(sMember->sound);
                }
                func_80003410((u16) (func_80048E2C(0, range - 1) + sound), sObj->trans.x_position,
                              sObj->trans.y_position, sObj->trans.z_position, 4, &sMember->sound);
            }
            if (sMember->headless) {
                region_mark_set(sHomeData->unk64, 2);
                func_m014_019E4();
            }
            if (!(sHomeData->flags & 4) && sHomeData->kind != 0x2CE) {
                objflag_set(sMember->unk57);
            }
        } else if (!sMember->onFire) {
            snd = &rl_m003_19460[sBodyIndex];
            sound = snd->hurt;
            if (sound != 0) {
                s32 range;

                range = snd->hurtRange;

                if (sMember->sound != 0) {
                    func_80003614(sMember->sound);
                }
                func_80003410((u16) (func_80048E2C(0, range - 1) + sound), sObj->trans.x_position,
                              sObj->trans.y_position, sObj->trans.z_position, 4, &sMember->sound);
            }
        }
        hi = sHomeData->unk2A >> 3;
        if (hi > 0xA00) {
            hi = 0xA00;
        }
        if (hi < 0x100) {
            if (sHomeData->unk2A == 0x100) {
                hi = -0x8000;
            } else {
                hi = 0x100;
            }
        }
        lo = -(sHomeData->unk2A >> 3);
        if (lo < -0xA00) {
            lo = -0xA00;
        }
        if (lo > -0x200) {
            lo = -0x200;
        }
        if (lo < sMember->unkA6 && sMember->unkA6 <= hi &&
            (((M003BodyFlags *) &sBody->unk24)->fireproof || sHomeData->kind == 0x112) && !sMember->onFire) {
            sMember->unkA6 = hi + 1;
            sObj->interactObj->hitPoints = sMember->unkA6;
        }
        if (sMember->unkA6 <= 0) {
            s32 sound = 0;

            switch (sHomeData->kind) {
                case 0x144:
                    sound = 0x178;
                    break;
                case 0x67:
                    sound = 0x172;
                    break;
            }
            if (sound != 0) {
                func_m003_179B0(sound, func_80005064(30));
            }
        }
        if (sMember->unkA6 <= lo && sHomeData->kind != 0x144) {
            rl_m003_09CE4(sObj);
            func_m003_09FF0(sObj);
            return;
        }
        if (sMember->unkA6 <= 0) {
            sObj->state[0x9F - 0x88] = 3;
            if (!sMember->onFire && !FLAGS8(sMember)->shocked) {
                func_m003_0C0A0(sObj);
            }
            if (sMember->busy) {
                sMember->busy = FALSE;
                sMember->unk0_18 = TRUE;
                sMember->unk0_26 = TRUE;
            }
            if (sHomeData->unk34 & 3) {
                angle = sObj->trans.rotation.y_rotation;
                if ((sHomeData->unk34 & 3) == 2 ||
                    ((sHomeData->unk34 & 3) == 3 && !((M003Interact *) sObj->interactObj)->unk8_29)) {
                    angle -= 0x8000; /* (half a turn; the ROM adds -0x8000) */
                }
                rl_m003_03D44(angle, 10.0f);
                sObj->velocity.y += 5.0f;
                rl_m003_03CAC(sObj);
                sMember->unk0_18 = TRUE;
                sMember->unk0_26 = TRUE;
            }
            sMember->unk1B = 0;
            func_m003_04D08(0xC, 0x21, 0, 0);
            if (sMember->unk4B == 0xD) {
                sMember->unk4B = 0xC;
            }
            switch (sBody->unk2A) {
                case 1:
                    sObj->velocity.y += 14.0f;
                    if (sHomeData->kind == 0x150) {
                        sMember->unk44 = func_80048E2C(-3000, 3000);
                        sMember->unk46 = func_80048E2C(-350, 350);
                        sMember->unk48 = 0;
                    } else {
                        sMember->unk44 = func_80048E2C(-3000, 3000);
                        sMember->unk46 = func_80048E2C(-3000, 3000);
                        sMember->unk48 = func_80048E2C(-3000, 3000);
                    }
                    sObj->particleEmittersEnabled |= 2;
                    break;
                case 5:
                    func_m003_0D134(sObj);
                    sMember->unk52 = func_80005064(func_80048E2C(60, 90));
                    break;
            }
        } else if (sMember->unkA6 <= hi && troop_anim_pick(0x25, 1) != -1) {
            sObj->state[0x9F - 0x88] = 3;
            if (!sMember->onFire && !FLAGS8(sMember)->shocked) {
                func_m003_0C0A0(sObj);
            }
            if (func_m003_04260(0xA, 0xC, 0, 0, 0)) {
                if (updateRate < 4) {
                    M003Shot0C flash;

                    flash.objectID = 0x1B2;
                    flash.x = sObj->trans.x_position;
                    flash.y = sObj->trans.y_position + 50.0f;
                    flash.z = sObj->trans.z_position;
                    flash.unkB = 0x40;
                    by = func_80005F14(&flash, 1); /* (through `by`, as the splash below: no word of its own) */
                    if (by != NULL) {
                        by->level_entry = NULL;
                        ((Object **) by)[0x8C / 4] = sObj;
                    }
                }
                func_m003_04D08(0xD, 0x25, 0, 0);
                sMember->unk0_8 = TRUE;
            }
        } else {
            s32 j; /* (its own index: the ROM colours it apart from `i`, and the frame has its word here) */

            for (j = 0; j < sBody->numParts; j++) {
                if (((M003Interact *) obj->interactObj)->part == sBody->parts[j].part) {
                    sHitPart = j;
                    sHitCount = 1;
                    break;
                }
            }
            if (((M003Interact *) sObj->interactObj)->unk8_3 || !sMember->headless) {
                if (((M003Interact *) sObj->interactObj)->part < 10) {
                    func_m003_04D08(0xA, ((M003Interact *) sObj->interactObj)->part + 0x16, 0x16, 0);
                }
            }
        }
    }
    if (FLAGS8(sMember)->shocked) {
        sObj->state[0x9F - 0x88] = 2;
    }
    if (sMember->unkA6 <= 0) {
        func_m003_04F88(0xC, 1.0f);
        switch (sBody->unk2A) {
            case 0:
                func_m003_09FF0(sObj);
                break;
            case 1:
                sObj->velocity.x *= 0.99f;
                sObj->velocity.y -= 1.0f;
                sObj->velocity.z *= 0.99f;
                sObj->trans.rotation.y_rotation += sMember->unk44;
                sObj->trans.rotation.x_rotation += sMember->unk46;
                sObj->trans.rotation.z_rotation += sMember->unk48;
                sObj->particleEmittersEnabled |= 2;
                rl_m003_0E9F0(sObj);
                radius = obj->header->unk50->radius;
                func_8001CE10(1, (Vec3f *) &sMember->lastX, (Vec3f *) &sObj->trans.x_position, &radius, 0xCE000000,
                              0, 0);
                if (func_80016208(obj, (Vec3f *) &sMember->lastX, (Vec3f *) &sObj->trans.x_position, radius,
                                  obj->header->unk50->unk10, &hit)) {
                    splash.size = 0xE;
                    splash.unk3 = 0;
                    splash.x = sObj->trans.x_position;
                    splash.y = sObj->trans.y_position;
                    splash.z = sObj->trans.z_position;
                    splash.unkC = 0;
                    if (hit.pos.y > 0.9f) {
                        splash.objectID = 0x10B;
                    } else {
                        splash.objectID = 0x17F;
                    }
                    splash.unkA = 0xF;
                    splash.unkB = 0x80;
                    by = func_80005F14(&splash, 1);
                    if (by != NULL) {
                        by->level_entry = NULL;
                    }
                    zone_add(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, 60.0f, 80.0f,
                                  0.5f, 100, 0);
                    func_m003_09FF0(sObj);
                    func_80003410(0x22, sObj->trans.x_position, sObj->trans.y_position, sObj->trans.z_position, 4,
                                  NULL);
                }
                break;
            case 4:
                if (sMember->unkA6 <= 0 && sMember->unk55 == 0 && func_m003_04428(sObj)->anim == 0x35) {
                    sMember->unk55 = 1;
                }
                if (sMember->unk55 != 0) {
                    /* (the step in a variable, as the ROM's operand order shows; the parameter is dead by now) */
                    updateRate = D_800FE9F8 * 2;
                    if (0xFF - updateRate < (sound = sMember->unk55)) {
                        func_m003_09FF0(sObj);
                    } else {
                        sMember->unk55 = sound + updateRate;
                    }
                }
                if (((sHomeData->unk34 & 3) || sMember->unk0_26) && !sMember->unk0_25) {
                    rl_m003_0E9F0(sObj);
                }
                break;
            case 5:
                if (sMember->unk52 < D_800FE9F8) {
                    sObj->interactObj->hitPoints = -1000;
                    spawn_object_from_list(2, sObj->trans.x_position, sObj->trans.y_position, sObj->trans.z_position, 100, 0);
                } else {
                    sMember->unk52 -= D_800FE9F8;
                }
                break;
        }
        rl_m003_10354();
        return;
    }
    if (sHomeData->unk30 == 8 ||
        (sHomeData->unk92 != 0 &&
         sHomeData->unk92 < func_m003_03E20(((Object *) sClosestPlayer)->trans.x_position,
                                            ((Object *) sClosestPlayer)->trans.z_position, sObj->trans.x_position,
                                            sObj->trans.z_position))) {
        func_m003_0512C(0, 1.0f, 1);
        return;
    }
    if (sHomeData->unk33 == 0x19) {
        sBss14 = sObj->trans.x_position;
        sBss18 = sObj->trans.y_position;
        sBss1C = sObj->trans.z_position;
    } else if (sMember->unk1A != 0 && sWayTargets[sMember->unk1A] != NULL) {
        sWayTargets[sMember->unk1A](sObj, &sBss14, &sBss18, &sBss1C);
        troop_member_colours_get(sHome, &sBss8[0], &sBss8[1], &D_800FE9EE);
    } else {
        func_m003_06D28(sHome, sMember->unk15, &sBss14, &sBss18, &sBss1C);
    }
    sMember->unk0_2 = FALSE;
    if (sHomeData->unk32 == 6 &&
        !func_m003_17910(((Object *) sShotBy)->trans.x_position, ((Object *) sShotBy)->trans.z_position,
                         sHomeData->unk7A)) {
        sBss14 = sObj->trans.x_position;
        sBss18 = sObj->trans.y_position;
        sBss1C = sObj->trans.z_position;
        sMember->unk0_2 = TRUE;
    }
    sBssCC = func_m003_03E68(sBss14, sBss1C, sObj->trans.x_position, sObj->trans.z_position);
    if (sBssCC >= 50.0f || FLAGS4(sMember)->unk0) {
        sBssD4 = func_80049C84(sBss14 - sObj->trans.x_position, sBss1C - sObj->trans.z_position) - 0x8000;
    } else {
        sBssD4 = sObj->trans.rotation.y_rotation;
    }
    sBssD6 = sBssD4;
    by = (Object *) sShotBy;
    if (by != NULL) {
        sBssD0 = func_m003_03E20(((Object *) sShotBy)->trans.x_position, ((Object *) sShotBy)->trans.z_position,
                                 sObj->trans.x_position, sObj->trans.z_position);
    } else {
        sBssD0 = 0.0f;
    }
    if (sMember->unk1A == 0x13) {
        sBssD6 = sMember->unk1C - 0x8000;
        sObj->trans.rotation.y_rotation = sBssD6;
    } else {
        s16 target;

        sMember->turning = FALSE;
        sBssD6 = rl_m003_0B040(sBssCC * 0.0001f, sBss14, sBss1C);
        if (!FLAGS4(sMember)->unk14) {
            if ((sHomeData->unk30 == 3 && func_m003_0C324(sObj)) || (sHomeData->unk32 == 0x11 && !sMember->headless) ||
                (sMember->unkA >= 5 && sMember->unkA < 8)) {
                func_m003_0C1A0(sObj, (Object *) sMember->shotBy, &target, NULL, NULL, NULL, NULL, NULL);
            } else {
                target = sBssD6;
            }
            sMember->unk10 = func_80049D80(sObj->trans.rotation.y_rotation, target);
        }
    }
    sBssCC = func_80097140(sBssCC);
    runlink_load_target_module(&sBodyUpdates[sBodyIndex]);
    if (sHomeData->unk32 != 0xB && sBodyUpdates[sBodyIndex] != NULL) {
        sBodyUpdates[sBodyIndex](sObj);
    }
    if (sMember->unk0_11) {
        rl_m003_0A5EC();
        rl_m003_0B70C();
    } else if ((sMember->unk0_26 && (!((M003BodyFlags *) &sBody->unk24)->unk9 || sMember->unkA6 <= 0)) ||
               sMember->unk0_28) {
        rl_m003_0B70C();
    } else {
        switch (sBody->unk2B) {
            case 0:
                rl_m003_0B9A0();
                break;
            case 1:
                rl_m003_0BBC4();
                break;
            case 4:
                rl_m003_0B9E0();
                break;
            case 5:
                rl_m003_0BA94();
                break;
            case 6:
                switch (sBodyIndex) {
                    case 0x32:
                        rl_m003_0BA20();
                        break;
                    case 0x17:
                        rl_m003_0BFC4();
                        break;
                    case 0x26:
                        rl_m003_0BB50();
                        break;
                    case 0x35:
                        rl_m003_0BAD4();
                        break;
                }
                break;
        }
    }
    if (sMember->unkA6 <= 0 || sMember->unk1A == 0xC) {
        sMember->unk10 = 0;
    }
    if (sMember->unk10 > 0x6978) {
        sMember->unk10 = 0x6978;
    } else if (sMember->unk10 < -0x6978) {
        sMember->unk10 = -0x6978;
    }
    if (sMember->unkC != sMember->unk10) {
        c = sBody->turnStep << sMember->unk9; /* (computed first, into a float variable, as the ROM does) */
        sMember->unkE += func_m003_079D8(sMember->unk10 - sMember->unkC, 2.0f * sMember->unkE + sMember->unk4C, c);
        sMember->unkC += sMember->unkE * sUpdateRate * 0.5f;
    }
    {
        Object *o = (Object *) sMember->shotBy;

        if (o != NULL) {
            turn = func_80049D80(sObj->trans.rotation.y_rotation,
                                 (s16) func_80049C84(sObj->trans.x_position - o->trans.x_position,
                                                     sObj->trans.z_position - o->trans.z_position));
        } else {
            turn = 0;
        }
    }
    switch (sMember->unk4B) {
        case 1: {
            f32 f = func_80049D80(sObj->trans.rotation.y_rotation, yaw) * -0.005f;

            if (f < 7.0f) {
                f = 7.0f;
            }
            if (func_m003_04F88(1, f) && turn > -0x1900 && turn < 0x1900) {
                sMember->unk4B = 0;
                FLAGS8(sMember)->unk27 = FALSE;
            }
            break;
        }
        case 8:
            func_m003_04F88(8, sMember->unk20 > 1.0f ? sMember->unk20 : 1.0f);
            break;
        case 11:
            func_m003_04F88(0xB, func_80048E2C(0, 200) * 0.01f);
            break;
        case 10:
            if (func_m003_04F88(0xA, 1.0f)) {
                sMember->unk4B = 0;
                if (!sMember->onFire && ((M003BodyFlags *) &sBody->unk24)->unk5) {
                    func_m003_04398(1, 0);
                    sMember->unk0_29 = FALSE;
                    FLAGS4(sMember)->unk16 = TRUE;
                }
            }
            break;
        case 13:
            func_m003_04F88(0xD, 1.0f);
            break;
        case 5:
            if (func_m003_04F88(5, 1.0f)) {
                sMember->unk4B = 0;
            }
            break;
        case 6:
            if (func_m003_04F88(6, 1.0f)) {
                sMember->unk4B = 0;
                if (sMember->unk1A == 5) {
                    func_m003_04398(1, func_80048E2C(sHomeData->unk60, sHomeData->unk61));
                    if (!(sHomeData->flags & 0x4000) && func_80048E2C(1, 3) == 1 && (turn < -0x1900 || turn > 0x1900)) {
                        FLAGS8(sMember)->unk27 = TRUE;
                    }
                }
            }
            break;
        case 0:
            speed = 1.0f;
            if (sMember->unk0_26 && !((M003BodyFlags *) &sBody->unk24)->unk9) {
                if (WORD10(sMember)->unk13_0 < 10) {
                    WORD10(sMember)->unk13_0++;
                }
            } else {
                WORD10(sMember)->unk13_0 = 0;
            }
            if (sMember->busy) {
                anim = 0x11;
            } else if (sMember->unk0_26 && WORD10(sMember)->unk13_0 == 10 &&
                       !((M003BodyFlags *) &sBody->unk24)->unk9) {
                anim = 0x14;
            } else if (sMember->unk0_9 && !sMember->unk0_4) {
                anim = 1;
            } else if (sMember->unk0_2) {
                anim = 0x26;
            } else if (sHomeData->unk32 == 0xA) {
                anim = 0x22;
            } else if (sHomeData->unk32 == 0xE) {
                anim = 0x28;
            } else if (sHomeData->unk32 == 0xF) {
                anim = 0x27;
            } else if (sMember->unk1A == 0xF) {
                anim = 3;
            } else if (sHomeData->unk32 == 0xB) {
                anim = 0x20;
            } else if (sMember->unk20 < 1.0f) {
                if (sHomeData->kind == 0x97) {
                    anim = 0xB;
                } else if (sMember->headless && sHomeData->unk91 == 2 && func_m003_0C324(sObj)) {
                    if (sHomeData->kind != 0x70) {
                        func_m003_044F4(sObj);
                    }
                    anim = 8;
                } else {
                    anim = 1;
                }
                if (sHomeData->unk30 == 3 && troop_anim_pick(0x2A, 1) != -1 && sHomeData->unk32 == 0x11 &&
                    sMember->unk1A != 0xD) {
                    anim = 0x2A;
                    sObj->velocity.x = 0.0f;
                    sObj->velocity.z = 0.0f;
                    rl_m003_03CAC(sObj);
                }
                if (!(sHomeData->flags & 0x4000) && sMember->shotBy != 0 && FLAGS4(sMember)->unk16) {
                    go = FALSE;
                    if (sHomeData->unk32 != 0x11) {
                        if (((M003BodyFlags *) &sBody->unk24)->unk11) {
                            if ((FLAGS4(sMember)->unk2 && !FLAGS4(sMember)->unk4 && !FLAGS4(sMember)->unk3) ||
                                FLAGS8(sMember)->unk27) {
                                go = TRUE;
                            }
                        } else if (turn < -0x1900 || turn > 0x1900) {
                            go = TRUE;
                        }
                    }
                    if (go && func_m003_04428(sObj)->unk4_25) {
                        func_m003_04D08(1, turn > 0 ? 9 : 10, 0xB, 0xD);
                        FLAGS8(sMember)->unk27 = FALSE;
                    }
                }
            } else {
                if ((angle = sHomeData->unk30) == 3 || angle == 4 || (angle == 1 && (sHomeData->flags & 0x40))) {
                    if (sHomeData->kind == 0x121) {
                        anim = 0xB;
                    } else if (troop_anim_pick(0xE, 1) == -1) {
                        anim = 0xD;
                    } else {
                        anim = 0xE;
                    }
                    speed = sMember->unk20;
                } else if (sMember->onFire || sHomeData->unk32 == 8) {
                    anim = 0xF;
                    speed = sMember->unk20;
                } else {
                    anim = 0xB;
                    speed = sMember->unk20;
                }
            }
            func_m003_0512C(0, speed, anim);
            break;
    }
    rl_m003_10160();
    dx = sObj->trans.x_position;
    dy = sObj->trans.y_position;
    dz = sObj->trans.z_position;
    rl_m003_0E9F0(sObj);
    dx -= sObj->trans.x_position;
    dy -= sObj->trans.y_position;
    dz -= sObj->trans.z_position;
    if (D_800FE9EE == 8) {
        if (dx < 0.0001f && dx > -0.0001f && dy < 1.0f && dy > -1.0f && dz < 0.0001f && dz > -0.0001f) {
            sMember->unk17++;
            if (sMember->unk17 == 50) {
                sMember->unk0_22 = TRUE;
            }
        } else {
            sMember->unk17 = 0;
        }
    }
    turn = sObj->trans.rotation.z_rotation;
    if (!sMember->unk0_9 || sMember->unk0_4) {
        switch (sBody->unk2C) {
            case 0:
                dx = (velX - sObj->velocity.x) * (velX - sObj->velocity.x) * sBody->unk18;
                dz = (velZ - sObj->velocity.z) * (velZ - sObj->velocity.z) * sBody->unk18;
                if (velX < sObj->velocity.x) {
                    dx = -dx;
                }
                if (velZ < sObj->velocity.z) {
                    dz = -dz;
                }
                if (sBody->unk1C < dx) {
                    dx = sBody->unk1C;
                } else if (dx < -sBody->unk1C) {
                    dx = -sBody->unk1C;
                }
                if (sBody->unk1C < dz) {
                    dz = sBody->unk1C;
                } else if (dz < -sBody->unk1C) {
                    dz = -sBody->unk1C;
                }
                s = func_80049C34(sObj->trans.rotation.y_rotation);
                c = func_80049C30(sObj->trans.rotation.y_rotation);
                sObj->trans.rotation.x_rotation +=
                    ((s16) ((-s * dx - c * dz) * sBody->unk20) - sObj->trans.rotation.x_rotation) >> 3;
                sObj->trans.rotation.z_rotation +=
                    ((s16) ((c * dx - s * dz) * sBody->unk20) - sObj->trans.rotation.z_rotation) >> 3;
                break;
            case 1:
                if (sMember->unkA6 != 0) {
                    sObj->trans.rotation.x_rotation = sMember->unk20 * sBody->unk20;
                    sObj->trans.rotation.z_rotation = 0;
                }
                break;
        }
    }
    if (sMember->unk0_5) {
        sObj->trans.rotation.z_rotation = turn;
    }
    {
        s32 slow = sMember->unk0_28;

        if ((slow && sMember->unk17 != 0) || sMember->unk0_11) {
        if (slow) {
            sMember->unk17--;
            if (sMember->unk17 == 0) {
                sMember->unk0_28 = FALSE;
            }
        }
        if (sBody->unk2C != 1) {
            sObj->trans.rotation.x_rotation =
                func_80049C84(sObj->velocity.y, func_80097140(sObj->velocity.x * sObj->velocity.x +
                                                              sObj->velocity.z * sObj->velocity.z));
        }
        }
    }
    if (sHitPart != -1 && !sMember->onFire && !(sMember->flags8 & 3)) {
        rl_m003_142F0(sHitPart, sHitCount);
    }
    if (!FLAGS8(sMember)->shocked) {
        UNUSED s32 n; /* (the ROM's frame word) */

        if (FLAGS8(sMember)->unk24 != 0) {
            FLAGS8(sMember)->unk24--;
        }
    }
    rl_m003_10354();
    if (sHomeData->kind == 0xBD) {
        Object **held = &sMember->unkA8;

        if (*held != NULL) {
            func_m003_0609C(0, &dx, &dy, &dz);
            (*held)->trans.x_position = dx;
            (*held)->trans.y_position = dy;
            (*held)->trans.z_position = dz;
        }
    }
    if (sMember->partsSet) {
        rl_m003_09680();
        sMember->partsSet = FALSE;
    }
}

extern void func_800035E8(s32 handle, f32 x, f32 y, f32 z); /* moves a positioned sound */
extern void audspat_point_set_pitch(s32 handle, u8 pitch);
extern f32 func_8008B200(s32 cents); /* alCents2Ratio */

/*
 * The troop's sound, for the kinds that have one: played at (or moved to) its nearest member with unkA6 above
 * 0, its pitch following how fast that member closes in on the closest player; stopped when none is left
 */
void func_m003_1398C(void) {
    Object *obj;
    f32 bestDist;
    s32 kind;
    s32 foundKind;
    Object *best;
    s32 sound;
    M003Member *m;
    f32 d;
    f32 v;
    s32 cents;
    f32 ratio;
    f32 pitch;
    f32 dist;

    best = NULL;
    bestDist = 5000000000.0f;
    kind = sHomeData->kind;
    if (kind == 0x2B || kind == 0x2D || kind == 0x54 || kind == 0x6D || kind == 0x83 || kind == 0x150 ||
        kind == 0x152) {
        for (obj = sHomeData->first; obj != NULL; obj = m->next) {
            m = obj->unk68;
            if (m->unkA6 > 0) {
                d = point_distance_squared(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position,
                                           ((Object *) sClosestPlayer)->trans.x_position,
                                           ((Object *) sClosestPlayer)->trans.y_position,
                                           ((Object *) sClosestPlayer)->trans.z_position);
                if (d < bestDist) {
                    bestDist = d;
                    best = obj;
                    foundKind = kind;
                }
            }
        }
        if (best != NULL) {
            sound = rl_m003_19460[troop_slot_get(foundKind)].sound;
            if (sound == 0) {
                return;
            }
            if (sHomeData->sound == 0) {
                func_80003410(sound, best->trans.x_position, best->trans.y_position, best->trans.z_position, 1,
                              &sHomeData->sound);
            } else {
                func_800035E8(sHomeData->sound, best->trans.x_position, best->trans.y_position,
                              best->trans.z_position);
            }
            if (sHomeData->sound == 0) {
                return;
            }
            dist = func_80097140((best->trans.x_position - ((Object *) sClosestPlayer)->trans.x_position) *
                                     (best->trans.x_position - ((Object *) sClosestPlayer)->trans.x_position) +
                                 (best->trans.y_position - ((Object *) sClosestPlayer)->trans.y_position) *
                                     (best->trans.y_position - ((Object *) sClosestPlayer)->trans.y_position) +
                                 (best->trans.z_position - ((Object *) sClosestPlayer)->trans.z_position) *
                                     (best->trans.z_position - ((Object *) sClosestPlayer)->trans.z_position));
            v = (sHomeData->unk7C - dist) / sUpdateRate;
            if (v > 15.0f) {
                v = 15.0f;
            } else if (v < -15.0f) {
                v = -15.0f;
            }
            cents = (10.0f + v) / (10.0f - v) * 165.0f;
            func_8008B200(cents);
            ratio = func_8008B200(cents);
            sHomeData->unk80 += (ratio - sHomeData->unk80) * 0.5f;
            if (sHomeData->unk80 > 2.0f) {
                sHomeData->unk80 = 2.0f;
            } else if (sHomeData->unk80 < 0.2f) {
                sHomeData->unk80 = 0.2f;
            }
            sHomeData->unk7C = dist;
            pitch = sHomeData->unk80 * 100.0f;
            audspat_point_set_pitch(sHomeData->sound, pitch);
        } else if (sHomeData->sound != 0) {
            func_80003614(sHomeData->sound);
        }
    }
}

extern void func_m143_01940(void *obj, s32 event);
extern void func_m149_009A4(void *obj, s32 event);

/* A member's animation event: sounds, particles and the kinds' own effects */
void func_m003_13D94(Object *obj, u16 event) {
    s32 sound;
    s32 count;
    f32 x;
    f32 y;
    f32 z;

    sound = -1;
    count = 0;
    if (!func_m003_05450(obj)) {
        return;
    }
    if (event == 4 && sMember->headless) {
        obj->particleEmittersEnabled = 4;
    } else {
        switch (sHomeData->kind) {
            case 0x66:
                switch (event) {
                    case 1:
                        obj->particleEmittersEnabled = 0x10;
                        break;
                    case 2:
                        obj->particleEmittersEnabled = 0x20;
                        sound = 0xF;
                        count = 2;
                        break;
                    case 3:
                        obj->particleEmittersEnabled = 0;
                        break;
                }
                break;
            case 0x97:
                func_m003_0609C(0, &x, &y, &z);
                obj_spawn_bonus(x, y, z, 0x14);
                return;
            case 0x11C:
                sound = 0xD2;
                break;
            case 0x90:
                sound = 0xF;
                if (event == 1) {
                    sound = 0xD2;
                } else {
                    count = 2;
                }
                break;
            case 0xA5:
                if (event == 1) {
                }
                break;
            case 0xE1:
                sound = event + 0xFE;
                break;
            case 0x5F:
            case 0x78:
            case 0x8C:
            case 0x8D:
            case 0x99:
            case 0x9C:
            case 0x121:
            case 0x12F:
                sound = 0x155;
                count = 9;
                break;
            case 0x144:
                func_m143_01940(obj, event);
                return;
            case 0x67:
                func_m149_009A4(obj, event);
                return;
        }
        if (sound != -1) {
            if (count != 0) {
                sound += func_80048E2C(0, count);
            }
            func_80003410(sound, obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, 4, NULL);
        }
    }
}

extern s32 D_800FE9F4; /* frames until a troop member next makes a sound */

/* Now and then, a random troop member near the player makes one of its kind's sounds (module m003, 0x13FE4). */
static void troop_ambient_sound(s32 updateRate) {
    Object *homeObj;
    s32 sound;
    Object *obj;
    Object *found;
    Object *player;
    M003Member *m;
    M003Home *home;
    M003Home *rec;
    s32 pick;
    s32 done;
    M003Member *mem;
    s32 n;
    s32 count;
    Object **homes;

    homes = troop_list_get(&count);
    if (D_800FE9F4 < updateRate) {
        D_800FE9F4 = func_80048E2C(0xF0, 0x168);
        pick = func_80048E2C(0, 5);
        found = NULL;
        player = func_8000E4D0(0);
        done = FALSE;
        while (count--) {
            homeObj = homes[count];
            rec = homeObj->unk68;
            obj = rec->first;
            while (obj != NULL && !done) {
                m = obj->unk68;
                if (!obj->freed) {
                    if (point_distance_squared(player->trans.x_position, player->trans.y_position,
                                               player->trans.z_position, obj->trans.x_position,
                                               obj->trans.y_position, obj->trans.z_position) < 500000.0f) {
                        found = obj;
                        home = rec;
                        if (pick == 0) {
                            count = 0;
                            done = TRUE;
                        } else {
                            pick--;
                        }
                    }
                }
                obj = m->next;
            }
        }
        if (found != NULL) {
            mem = found->unk68;
            if (mem->sound == 0 && mem->unkA6 > 0) {
                switch (home->kind) {
                    case 0x5F:
                    case 0x78:
                    case 0x83:
                    case 0x8C:
                    case 0x99:
                    case 0x9C:
                    case 0xBD:
                    case 0xBE:
                    case 0xEE:
                    case 0xEF:
                    case 0xF3:
                    case 0x121:
                    case 0x122:
                    case 0x12F:
                    case 0x143:
                    case 0x269:
                        sound = 0x186;
                        n = 8;
                        break;
                    default:
                        n = 0;
                        break;
                }
                if (n != 0) {
                    func_80003410(func_80048E2C(0, n - 1) + sound, found->trans.x_position,
                                  found->trans.y_position, found->trans.z_position, 4, &mem->sound);
                }
            }
        }
    } else {
        D_800FE9F4 -= updateRate;
    }
}

/* The model 142F0 reads */
typedef struct M003FxHeader {
    /* 0x00 */ u8 pad0[0x2D];
    /* 0x2D */ u8 numJoints;
    /* 0x2E */ u8 pad2E[2];
    /* 0x30 */ u16 * N64P joints; /* [1]: the joint the drops come from */
    /* 0x34 */ u8 pad34[0x4E - 0x34];
    /* 0x4E */ s8 unk4E;
} M003FxHeader;

typedef struct M003FxModel {
    /* 0x00 */ M003FxHeader * N64P header;
    /* 0x04 */ u8 pad4[0xA - 0x4];
    /* 0x0A */ s8 unkA;
    /* 0x0B */ s8 matrixIndex;
    /* 0x0C */ u8 padC[0x10 - 0xC];
    /* 0x10 */ MtxF * N64P matrices[2];
    /* 0x18 */ u8 pad18[0x68 - 0x18];
    /* 0x68 */ f32 * N64P offset;
} M003FxModel;

extern void func_80048B60(MtxF *mf, f32 x, f32 y, f32 z, f32 *ox, f32 *oy, f32 *oz); /* a point by the matrix */
extern void func_800496B0(s32 arg0, Vec3s *angles, f32 *in, f32 *out);

/*
 * `count` drops thrown from one joint of the member's model in random directions (as 09CE4's, through
 * m008's emitter), from the model's offset point when it has one (called from 10600)
 */
void func_m003_142F0(s32 arg0, s32 count) {
    s16 rot[2]; /* the rotation's y and x: all func_8004944C reads */
    Vec3f v;
    s32 alpha;
    s32 i;
    Vec3f pos;
    M003FxModel *model;
    M003FxHeader *hdr;
    MtxF *m;
    f32 dx;
    f32 dy;
    f32 dz;
    f32 d;
    f32 x;
    f32 y;
    f32 z;

    model = ((M003FxModel **) sObj->modelInstances)[sObj->modelIndex];
    hdr = model->header;
    if (sObj->shading != NULL) {
        alpha = sObj->shading->unk0 * 255.0f;
    } else {
        alpha = 0xFF;
    }
    for (i = 0; i < count; i++) {
        rot[0] = func_80048E2C(0, 0xA000) - 0x5000;
        rot[1] = 0;
        v.x = 0.0f;
        v.y = 0.0f;
        v.z = -2.0f;
        func_8004944C((Vec3s *) rot, &v);
        if (model->unkA != 0) {
            continue;
        }
        if (hdr->numJoints <= 0) {
            return;
        }
        m = (MtxF *) ((f32 *) model->matrices[model->matrixIndex] + (hdr->joints[1] << 4));
        func_80048B60(m, v.x, v.y, v.z, &v.x, &v.y, &v.z);
        dx = v.x - (*m)[3][0];
        dy = v.y - (*m)[3][1];
        dz = v.z - (*m)[3][2];
        d = func_80097140(dx * dx + dy * dy + dz * dz);
        if (d == 0.0f) {
            d = 2.0f;
        } else {
            d = 2.0f / d;
        }
        dx *= d;
        dy *= d;
        dz *= d;
        if (model->offset != NULL) {
            pos.x = model->offset[0];
            pos.y = model->offset[1];
            pos.z = model->offset[2];
            if (model->header->unk4E == 0) {
                pos.x *= sObj->trans.scale;
                pos.y *= sObj->trans.scale;
                pos.z *= sObj->trans.scale;
                func_800496B0(1, &sObj->trans.rotation, &pos.x, &pos.x);
                pos.x += sObj->trans.x_position;
                pos.y += sObj->trans.y_position;
                pos.z += sObj->trans.z_position;
            }
            x = pos.x;
            y = pos.y;
            z = pos.z;
        } else {
            x = sObj->trans.x_position;
            y = sObj->trans.y_position;
            z = sObj->trans.z_position;
        }
        func_m008_001CC(x, y, z, dx, dy, dz, alpha, ((u8 *) sObj->header)[0x2F], 1.0f);
    }
}

/* What troop_ring_take gives, as far as 14694 uses it */
typedef struct M003RingEntry {
    /* 0x00 */ u8 pad0[0x18];
    /* 0x18 */ u8 flag; /* a game flag: set means the member is not spawned */
} M003RingEntry;

extern M003RingEntry *troop_ring_take(s32 id);

/* Spawns the troop's next member from the ring (or 0D810's way); counts the ones whose flag is set */
static Object *func_m003_14694(void) {
    M003RingEntry *entry = troop_ring_take(sHomeData->unk64);
    Object *obj;

    if (entry != NULL) {
        if (objflag_get(entry->flag)) {
            sHomeData->arrived++;
            return NULL;
        }
        obj = func_80005F14(entry, 1);
        func_m003_0DF84(obj, entry);
        return obj;
    }
    if (objflag_get(sHomeData->unk8C)) {
        sHomeData->arrived++;
        sHomeData->unk8C++;
        return NULL;
    }
    return func_m003_0D810();
}

#ifdef PORT_HOST
/* The host's twin: the ROM's 1477C takes nothing and calls 0DF84 with nothing, so 0DF84 gets the object and its
   entry in a0/a1 as run_object_init_func left them (it calls the init with both). A host call passes nothing, and
   0DF84 read garbage (a crash when the first member was set up). Here both are passed on. */
void func_m003_1477C(Object *obj, M003MemberEntry *entry) {
    if (!(D_800FE9B0 & 1) && !(D_800FE9B0 & 8)) {
        func_m003_0DF84(obj, entry);
    }
}
#else
void func_m003_1477C(void) {
    if (!(D_800FE9B0 & 1) && !(D_800FE9B0 & 8)) {
        func_m003_0DF84();
    }
}
#endif

/* A member of the current troop is set up from its level entry (or spawned when that fails) */
void func_m003_147B8(LevelObjectEntryCommon *entry) {
    troop_select((Object *) troop_find_by_tag(((u8 *) entry)[0x11]));
    if (objflag_get(((u8 *) entry)[0x18])) {
        sHomeData->arrived++;
        if (sHomeData->arrived >= sHomeData->count) {
            if (sHomeData->unk0 == 0) {
                rl_m003_09840(sHomeData, 0);
            } else if (sHomeData->flags & 0x40) {
                troop_blame_all(func_8000E4D0(0));
            } else if (sHomeData->kind2 == 2) {
                sHomeData->unk30 = 8;
            } else {
                sHomeData->unk30 = 2;
            }
        }
    } else {
        func_80005F14(entry, 1);
    }
}

extern s32 region_mark_get(s32 bit);
extern s32 func_m139_002F8(s32 zone);

/*
 * Wakes the troop of home object `home`: returns 2 while it waits (its kind is marked, or no target is in
 * its box), else sets it going (when `start`) and returns 1 or 2. The target is the closest player (kind 1)
 * or the nearest object of category 8 (kind 5); kind 6 asks module 139 about its zone instead.
 */
/*
 * The radius squared in place (`inRange *= inRange`) gives the ROM's registers for target/inRange; the position
 * sums are written offset first with (*home). as in 0D810. `start` is dead once tested, and carries the spacing
 * (read into it, then tested through the field) for the 0x3E store.
 */
static s32 func_m003_148C0(Object *home, s32 start) {
    M003Home *h;
    Object *target;
    s32 inRange;
    f32 dist;
    f32 y;
    s32 height;

    h = home->unk68;
    if (obj_id_is_special(h->kind) && region_mark_get(h->unk64)) {
        return 2;
    }
    switch (h->kind2) {
        case 1:
            target = (Object *) sClosestPlayer;
            break;
        case 5:
            target = (Object *) obj_find_nearest_in_category(home->trans.x_position, home->trans.y_position,
                                                             home->trans.z_position, 8);
            break;
        case 6:
            /* inRange is set only here (and below with a target); the ROM reads it unset otherwise too */
            inRange = func_m139_002F8(h->unk7A);
        default:
            target = NULL;
            break;
    }
    if (target != NULL) {
        dist = func_m003_03E68(target->trans.x_position, target->trans.z_position,
                               (h->zone[0] << 4) + (*home).trans.x_position, (h->zone[2] << 4) + (*home).trans.z_position);
        inRange = h->zoneRadius << 4; /* the radius squared, for a moment */
        inRange *= inRange;
        y = (h->zone[1] << 4) + (*home).trans.y_position;
        height = h->zoneHeight << 4;
        inRange = target != NULL && (s32) dist < inRange && y - height < target->trans.y_position &&
                  target->trans.y_position < y + height;
    }
    if (h->unk30 == 8) {
        if (inRange) {
            if (start) {
                if (h->flags & 0x40) {
                    troop_blame_all(func_8000E4D0(0));
                    return 1;
                }
                h->unk30 = 2;
            }
            return 1;
        }
        return 2;
    }
    if (h->kind2 == 3 || inRange) {
        if (!start) {
            return 1;
        }
        if (h->kind2 == 5) {
            h->leader = target;
        }
        h->x = (h->offset[0] << 4) + (*home).trans.x_position;
        h->y = (h->offset[1] << 4) + (*home).trans.y_position;
        h->z = (h->offset[2] << 4) + (*home).trans.z_position;
        h->unk31 = h->unk3;
        h->unk32 = 0x18;
        home->trans.rotation.y_rotation = 0xC000 - (h->unk1B << 8);
        if (h->first == NULL) {
            h->first = func_m003_14694();
        }
        start = h->spacing; /* start is dead here: it carries the spacing */
        if (h->spacing != 0) {
            if (h->arrived < h->count) {
                h->unk3C = h->count - h->arrived;
                h->unk3E = (s16) start << 1;
                h->unk30 = 1;
                return 2;
            }
            if (h->unk0 == 0) {
                rl_m003_09840(h, 0);
                return 2;
            }
            if (h->flags & 0x40) {
                troop_blame_all(func_8000E4D0(0));
                return 2;
            }
            h->unk30 = 2;
            return 2;
        }
        while (h->arrived < h->count) {
            func_m003_14694();
        }
        if (h->unk0 == 0) {
            rl_m003_09840(h, 0);
            return 2;
        }
        if (h->flags & 0x40) {
            troop_blame_all(func_8000E4D0(0));
            return 2;
        }
        if (h->kind2 == 2) {
            h->unk30 = 8;
            return 2;
        }
        h->unk30 = 2;
        return 2;
    }
    return 2;
}

extern void rl_m003_1398C(void);
extern void func_m143_02450(M003Home *home);
extern void (* N64P rl_m003_196E0[])(void); /* per D_800FE9EE (.data, still assembly) */

/* Port: the home's byte at 0x34. IDO lays bit-fields out from the top bit, host compilers from the low bit, and
   this module also reads the byte as `unk34 & 3` (unk0, which module 136 sets). So a host build (PORT_HOST) declares
   the fields in reverse, which puts each at IDO's bit; under IDO it is the original declaration (the ROM is
   unchanged). */
#ifdef PORT_HOST
typedef struct M003Home34 {
    u8 unk0 : 2;
    u8 unk2 : 6;
} M003Home34;
#else
/* The home's byte at 0x34 as bit fields */
typedef struct M003Home34 {
    u8 unk2 : 6; /* a copy of unk33 */
    u8 unk0 : 2;
} M003Home34;
#endif
#define HOME34(h) ((M003Home34 *) &(h)->unk34)

/* The troop home's frame: its state, its members' blame and checks, and where the home moves */
void func_m003_14D4C(Object *home, s32 rate) {
    f32 a;
    Object *o;
    M003Member *m;
    M003Node *node;
    f32 dist;
    f32 r;
    f32 y;
    f32 h;
    f32 total;
    f32 d;
    f32 t;
    f32 c;
    f32 b;
    f32 s;

    troop_select(home);
    sUpdateRate = rate;
    D_800FE9F8 = rate;
    if (sHomeData->kind == 0x2CE) {
        func_m143_02450(sHomeData);
    } else {
        rl_m003_1398C();
    }
    if (sHomeData->kind2 == 4) {
        return;
    }
    if (sHomeData->unk30 == 7) {
        return;
    }
    if (sHomeData->unk30 == 9) {
        sHomeData->unk2E--;
        if (sHomeData->unk2E == 0) {
            sHomeData->unk30 = 0;
            sHomeData->arrived = 0;
        }
    }
    if (sHomeData->unk33 != 0) {
        HOME34(sHomeData)->unk2 = sHomeData->unk33;
    }
    if (sHomeData->unk30 == 5) {
        if (sHomeData->kind2 == 1) {
            dist = func_m003_03E68(((Object *) sClosestPlayer)->trans.x_position,
                                   ((Object *) sClosestPlayer)->trans.z_position,
                                   (sHomeData->zone[0] << 4) + (*home).trans.x_position,
                                   (sHomeData->zone[2] << 4) + (*home).trans.z_position);
            r = sHomeData->zoneRadius << 4;
            r *= r;
            y = (sHomeData->zone[1] << 4) + (*home).trans.y_position;
            h = sHomeData->zoneHeight << 4;
            if (r < dist || ((Object *) sClosestPlayer)->trans.y_position < y - h ||
                y + h < ((Object *) sClosestPlayer)->trans.y_position) {
                sHomeData->unk30 = 6;
            }
        } else {
            sHomeData->unk30 = 6;
        }
    }
    if (sHomeData->unk30 == 6) {
        sHomeData->unk2E--;
        if (sHomeData->unk2E <= 0) {
            sHomeData->unk30 = 0;
            sHomeData->arrived = 0;
        }
        return;
    }
    if ((sHomeData->unk30 == 0 || sHomeData->unk30 == 8) && (func_m003_148C0(sHome, 1) & 2)) {
        return;
    }
    if (sHomeData->unk30 == 1) {
        sHomeData->unk3E--;
        if (sHomeData->unk3E < 0) {
            if (sHomeData->arrived < sHomeData->count) {
                func_m003_14694();
                sHomeData->unk3E = sHomeData->spacing << 1;
                if (sHomeData->kind2 != 5) {
                    return;
                }
            } else if (sHomeData->unk0 == 0) {
                rl_m003_09840(sHomeData, 0);
            } else if (sHomeData->flags & 0x40) {
                o = func_8000E4D0(0);
                troop_blame_all(o);
            } else if (sHomeData->kind2 == 2) {
                sHomeData->unk30 = 8;
            } else {
                sHomeData->unk30 = 2;
            }
        } else if (sHomeData->kind2 != 5) {
            return;
        }
    }
    if (sHomeData->unk33 == 0x19) {
        sHomeData->unk2E--;
        if (sHomeData->unk2E == 0) {
            sHomeData->unk33 = 0;
        }
    }
    if (sHomeData->first == NULL) {
        return;
    }
    o = sHomeData->first;
    do {
        m = o->unk68;
        if (!m->unk0_15) {
            goto live;
        }
    } while ((o = m->next) != NULL);
    sHomeData->unk30 = 9;
    sHomeData->unk2E = 10;
    return;
live:
    func_m003_0D2C0(sHomeData->first);
    troop_member_colours_get(home, &sBss8[0], &sBss8[1], &D_800FE9EE);
    if (rl_m003_196E0[D_800FE9EE] != NULL) {
        rl_m003_196E0[D_800FE9EE]();
    }
    if (sBss8[0] == 5) {
        sHomeData->unk40 = ((Object *) sClosestPlayer)->trans.x_position;
        sHomeData->unk42 = ((Object *) sClosestPlayer)->trans.y_position + sBody->unk24;
        sHomeData->unk44 = ((Object *) sClosestPlayer)->trans.z_position;
    }
    switch (D_800FE9EE) {
        case 2:
        case 12:
        case 19:
            home->trans.rotation.y_rotation =
                func_80049C84(sHomeData->x - sHomeData->unk40, sHomeData->z - sHomeData->unk44);
            break;
        case 1:
            if (sHomeData->leader != NULL) {
                home->trans.rotation.y_rotation = sHomeData->leader->trans.rotation.y_rotation;
            }
            break;
        case 3:
        case 8:
            home->trans.rotation.y_rotation = func_80049C84(-home->velocity.x, -home->velocity.z);
            break;
        case 5:
            if (!(sHomeData->flags & 0x4000)) {
                home->trans.rotation.y_rotation =
                    func_80049C84(sHomeData->x - ((Object *) sClosestPlayer)->trans.x_position,
                                  sHomeData->z - ((Object *) sClosestPlayer)->trans.z_position);
            }
            break;
        case 4:
        case 7:
        case 9:
        case 24:
        case 28:
            home->trans.rotation.y_rotation =
                func_80049C84(sHomeData->x - ((Object *) sClosestPlayer)->trans.x_position,
                              sHomeData->z - ((Object *) sClosestPlayer)->trans.z_position);
            break;
    }
    switch (D_800FE9EE) {
        case 3:
            sHomeData->x += home->velocity.x;
            sHomeData->y += home->velocity.y;
            sHomeData->z += home->velocity.z;
            break;
        case 2:
        case 12:
        case 19:
            if (((M003Member *) sHomeData->first->unk68)->unk0_11) {
                sHomeData->unk6C = 1.0f;
            }
            if (sHomeData->unk66 == 0 && sHomeData->unk6A == 0) {
                sHomeData->x = sHomeData->unk40;
                sHomeData->y = sHomeData->unk42;
                sHomeData->z = sHomeData->unk44;
            } else {
                sHomeData->x = sHomeData->unk66 + (sHomeData->unk40 - sHomeData->unk66) * sHomeData->unk6C;
                sHomeData->y = sHomeData->unk68 + (sHomeData->unk42 - sHomeData->unk68) * sHomeData->unk6C;
                sHomeData->z = sHomeData->unk6A + (sHomeData->unk44 - sHomeData->unk6A) * sHomeData->unk6C;
            }
            sHomeData->unk6C += sHomeData->unk70;
            if (sHomeData->unk6C >= 1.0f) {
                sHomeData->unk6C = 1.0f;
                sHomeData->unk70 = 0.0f;
            }
            break;
        case 1:
        case 4:
        case 5:
        case 6:
        case 7:
            sHomeData->x = sHomeData->unk40;
            sHomeData->y = sHomeData->unk42;
            sHomeData->z = sHomeData->unk44;
            break;
        case 28:
            node = &D_800FEA9C[sHomeData->unk3C & 0xFF];
            sHomeData->x = node->x;
            sHomeData->y = node->y;
            sHomeData->z = node->z;
            break;
    }
    if (sHomeData->flags & 0x1000) {
        total = func_m003_03E20(sHomeData->unk66, sHomeData->unk6A, sHomeData->unk40, sHomeData->unk44);
        d = func_m003_03E20(sHomeData->unk66, sHomeData->unk6A, sHomeData->x, sHomeData->z);
        if (!(total < 1.0f || total < d)) {
            t = d / total;
            /* one statement: as1 does not schedule the reload of t past the 98304.0f across a statement boundary */
            s = func_80049C34(t * 32768.0f),
            c = func_80049C34(t * 98304.0f);
            sHomeData->y += (c + s * 0.5) * 16.0;
        }
    }
    if (sHomeData->first == NULL) {
        return;
    }
    if (sHomeData->unk30 == 3 || sHomeData->unk30 == 4) {
        for (sObj = sHomeData->first; sObj != NULL; sObj = sMember->next) {
            sMember = sObj->unk68;
            troop_blame_set(sObj);
            if (sMember->shotBy != 0) {
                goto shot;
            }
        }
        sHomeData->unk30 = 2;
        if (sHomeData->unk91 != 3) {
            FLAGS4(sMember)->unk16 = 0;
        }
        return;
    }
shot:
    if (sHomeData->unk30 == 2) {
        for (sObj = sHomeData->first; sObj != NULL; sObj = sMember->next) {
            sMember = sObj->unk68;
            func_m003_0C324(sObj);
        }
    }
    if (sHomeData->unk30 == 4) {
        return;
    }
    if (sHomeData->kind == 0xE1 && !func_m139_002F8(sHomeData->unk7A)) {
        sHomeData->unk30 = 4;
    }
    a = (u32) sHomeData->unk0;
    b = (u32) sHomeData->count;
    if (a / b * 100.0f < 100 - sHomeData->unkD) {
        sHomeData->unk30 = 4;
        sHomeData->flags |= 0x10;
    }
    if (obj_id_is_special(sHomeData->kind)) {
        for (o = sHomeData->first; o != NULL; o = m->next) {
            m = o->unk68;
            if (m->unkA6 < sHomeData->unk2A) {
                sHomeData->unk30 = 4;
                return;
            }
            if (m->shotBy != 0 && (((Object *) m->shotBy)->behaviorId != 1 || sHomeData->unk91 == 1 ||
                                   sHomeData->unk91 == 3)) {
                sHomeData->unk30 = 4;
                return;
            }
        }
    }
}


/* The object of one of the kinds troops can stand on that is nearest (x, y, z), or NULL */
s32 func_m003_15BE8(f32 x, f32 y, f32 z) {
    Object *obj;
    s32 first;
    s32 count;
    Object **objs;
    Object *nearest;
    u32 best;
    u32 dist;
    s32 i;

    best = -1;
    objs = func_80005E98(&first, &count);
    nearest = NULL;
    for (i = first; i < count; i++) {
        obj = objs[i];
        if (obj->freed) {
            continue;
        }
        if (obj->objectID == 0xA8 || obj->objectID == 0x87 || obj->objectID == 0x4A || obj->objectID == 0xAE ||
            obj->objectID == 0x2C3 || obj->objectID == 0x168 || obj->objectID == 0x135 ||
            obj->objectID == 0x171 || obj->objectID == 0x23A || obj->objectID == 0x1E3 ||
            obj->objectID == 0x1E4 || obj->objectID == 0x85 || obj->objectID == 0x86 ||
            obj->objectID == 0x1A8 || obj->objectID == 0x16F) {
            dist = point_distance_squared(x, y, z, obj->trans.x_position, obj->trans.y_position, obj->trans.z_position);
            if (dist < best) {
                best = dist;
                nearest = obj;
            }
        }
    }
    return (s32) nearest;
}

/* Finds what each region's point lies in */
void func_m003_15E34(void) {
    s32 i = sRegionCount - 1;
    M003Region *region = &sRegions[1];

    while (i-- > 0) {
        if (region->flags & 0x20) {
            region->at.node = func_m003_15BE8(region->at.pos[0], region->at.pos[1], region->at.pos[2]);
        } else {
            region->at.node = 0;
        }
        region++;
    }
}

/* A level entry (the stream m154's way points are built from too) */
typedef struct M003Setup {
    /* 0x00 */ s16 type; /* 5: a region's corner; 0x61: a way point; 0x69: a region */
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 pad3;
    /* 0x04 */ s16 x;
    /* 0x06 */ s16 y;
    /* 0x08 */ s16 z;
    /* 0x0A */ u8 region; /* the region it is, or belongs to */
    /* 0x0B */ u8 unkB;   /* corner: its number; region: its flags */
    /* 0x0C */ u8 link;   /* region: the region whose chain it joins, 0: none */
    /* 0x0D */ u8 hasPos; /* region: x, y, z are a point in it */
    /* 0x0E */ u8 unkE;
    /* 0x0F */ u8 unkF;
    /* 0x10 */ u8 unk10;
} M003Setup;

extern s32 D_800FEA98; /* the number of way points */
extern void func_m154_013A8(M003Setup *setup, s32 size); /* builds the way points */
extern void func_m142_01428(M003Region *region);

/*
 * Builds the regions from the level entries: the corners (kind 5) and their heights, each region's flags and
 * point (kind 0x69), and the chains of regions; then nudges any corner level in x with the one before it, and
 * builds what each region needs (m142). The way points too, if the level has any (kind 0x61).
 */
void func_m003_15ED8(s32 data, s32 size) {
    s32 changed;
    s32 i;
    s32 j;
    s32 off;
    M003Region *region;
    M003Region *last;
    M003Point *p;
    M003Point *next;
    M003Setup *s;
    M003Setup *t;
    M003Setup *u;

    D_800FEA98 = 0;
    sPointCount = 0;
    sRegionCount = 0;
    sAlertKind = 0;
    off = 0;
    for (s = (M003Setup *) data; off < size; off += s->size, s = (M003Setup *) ((u8 *) s + s->size)) {
        if (s->type == 0x61) {
            func_m154_013A8((M003Setup *) data, size);
            break;
        }
    }
    for (off = 0, s = (M003Setup *) data; off < size; off += s->size, s = (M003Setup *) ((u8 *) s + s->size)) {
        if (s->type == 5) {
            M003Setup *corner = s;

            sPointCount++;
            if (sRegionCount < corner->region + 1) {
                sRegionCount = corner->region + 1;
            }
        }
    }
    if (sRegionCount != 0) {
        if (sRegions != NULL) {
            func_8004AA80(sRegions);
        }
        if (sRegionData != NULL) {
            func_8004AA80(sRegionData);
        }
        sRegions = func_8004A57C(sRegionCount * sizeof(M003Region), 0xFFFF00FF);
        sRegionData = func_8004A57C(sPointCount * sizeof(M003Point), 0xFFFF00FF);
    }
    if (sRegionCount == 0) {
        return;
    }
    j = sRegionCount;
    while (j--) {
        sRegions[j].points = NULL;
        sRegions[j].numEdges = 0;
        sRegions[j].minY = 0;
        sRegions[j].maxY = 0;
        sRegions[j].prev = NULL;
        sRegions[j].next = NULL;
        sRegions[j].flags = 0;
        sRegions[j].data = NULL;
        sRegions[j].edges = NULL;
    }
    for (off = 0, t = (M003Setup *) data; off < size; off += t->size, t = (M003Setup *) ((u8 *) t + t->size)) {
        if (t->type == 5) {
            sRegions[t->region].numEdges++;
        }
    }
    i = 0;
    for (j = 0; j < sRegionCount; j++) {
        sRegions[j].points = i + (M003Point *) sRegionData;
        i += sRegions[j].numEdges;
    }
    for (off = 0, t = (M003Setup *) data; off < size; off += t->size, t = (M003Setup *) ((u8 *) t + t->size)) {
        if (t->type == 5) {
            region = &sRegions[t->region];
            p = &region->points[t->unkB];
            p->x = t->x;
            p->z = t->z;
            if (t->y < region->minY) {
                region->minY = t->y;
            }
            if (region->maxY < t->y) {
                region->maxY = t->y;
            }
        }
    }
    i = sRegionCount - 1;
    region = &sRegions[1];
    while (i-- > 0) {
        do {
            j = region->numEdges;
            p = region->points;
            changed = FALSE;
            while (j-- > 1) {
                if (j) { /* (no code: gives the counters the ROM's registers) */
                }
                if (j != 0) {
                    next = p + 1;
                } else {
                    next = region->points;
                }
                if (p->x == next->x) {
                    next->x++;
                    changed = TRUE;
                }
                p++;
            }
        } while (changed);
        region++;
    }
    for (off = 0, u = (M003Setup *) data; off < size; off += u->size, u = (M003Setup *) ((u8 *) u + u->size)) {
        if (u->type == 0x69) {
            region = &sRegions[u->region];
            region->flags = u->unkB;
            region->unk28 = u->unkE;
            region->unk29 = u->unkF;
            region->unk2A = u->unk10;
            if (u->link != 0) {
                last = &sRegions[u->link];
                while (last->next != NULL) {
                    last = last->next;
                }
                if (last == region) {
                    func_m003_056D4(last);
                } else {
                    last->next = region;
                    region->prev = last;
                }
            }
            if (u->hasPos) {
                region->flags |= 0x20;
                region->at.pos[0] = u->x;
                region->at.pos[1] = u->y;
                region->at.pos[2] = u->z;
            } else {
                region->flags &= ~0x20;
                region->at.node = 0;
            }
        }
    }
    i = sRegionCount - 1;
    region = &sRegions[1];
    while (i-- > 0) {
        if (region->prev == NULL || (region->flags & 0x12)) {
            func_m142_01428(region);
        }
        region++;
    }
}

/* Frees the regions */
void func_m003_16530(void) {
    s32 i;
    M003Region *region;

    if (sRegionCount != 0) {
        i = sRegionCount - 1;
        region = &sRegions[1];
        while (i-- > 0) {
            if (region->data != NULL) {
                func_8004AA80(region->data);
            }
            region++;
        }
        func_8004AA80(sRegions);
        func_8004AA80(sRegionData);
        sRegions = NULL;
        sRegionData = NULL;
    }
}

/* Fini: frees the way points, the region data and the per-level tables */
void func_m003_165D8(void) {
    s32 i;
    void *data;

    data = troop_list_get(&i);
    if (D_800FEA9C != NULL) {
        func_8004AA80(D_800FEA9C);
        D_800FEA9C = NULL;
    }
    if (D_800FE9A4 != NULL) {
        func_8004AA80(D_800FE9A4);
        D_800FE9A4 = NULL;
    }
    if (data != NULL) {
        func_8004AA80(data);
    }
    i = 16;
    while (i--) {
        if (D_800FEA18[i] != NULL) {
            func_8004AA80(D_800FEA18[i]);
        }
        D_800FEA18[i] = NULL;
    }
    func_m003_16530();
}
#pragma weak __rl_fini = func_m003_165D8

/* Whether two members may collide */
s32 func_m003_166AC(Object *a, Object *b) {
    M003Home *dataA = a->unk68;
    M003Home *dataB = b->unk68;
    Object *homeA = ((M003Member *) dataA)->home;
    Object *homeB = ((M003Member *) dataB)->home;

    if (homeA != NULL) {
        dataA = homeA->unk68;
    } else {
        dataA = NULL;
    }
    if (homeB != NULL) {
        dataB = homeB->unk68;
    } else {
        dataB = NULL;
    }

    if (homeA == homeB && dataA != NULL && !(dataA->flags & 0x2000)) {
        return FALSE;
    }
    if ((dataA != NULL && b == dataA->leader) || (dataB != NULL && a == dataB->leader)) {
        return FALSE;
    }
    return TRUE;
}

/* Clears the events with this id */
void func_m003_16750(u32 id) {
    M003Event *event = sEvents;
    s32 eventId;
    s32 i = 16;

    while (i--) {
        if (event->active && (eventId = event->id & ~3) == id) {
            event->active = FALSE;
        }
        event++;
    }
}

/* Adds an event the troops react to (or renews the one with this id) */
void func_m003_167A0(u32 id, s16 x, s16 y, s16 z, u8 arg4, u8 arg5, u8 arg6) {
    M003Event *event;
    s32 found = FALSE;
    s32 i;
    s32 *slot = &rl_m003_197F8; /* (a pointer to the counter: the ROM addresses the .data word at each use) */

    if (id != 0) {
        event = sEvents;
        i = 15;
        do {
            if (event->active && id == event->id) {
                found = TRUE;
                break;
            }
            event++;
        } while (i--);
    }
    if (found) {
        event->active = 10;
    } else {
        event = &sEvents[(*slot)++];
        if (*slot >= 16) {
            *slot = 0;
        }
        event->active = func_80048E2C(30, 40) * (u32) D_800FE9F8;
    }
    event->x = x;
    event->y = y;
    event->z = z;
    event->unk6 = arg4;
    event->unk7 = arg5;
    event->id = id;
    event->unk9 = arg6;
}

/* Lists the objects with behaviour 0x9B (up to 32) */
void func_m003_168D8(void) {
    s32 first;
    s32 end;
    Object **objs;
    Object **target;
    Object *obj;
    s32 isTarget;
    s32 i;

    objs = func_80005E98(&first, &end);
    target = sTargets;
    sTargetCount = 0;
    for (i = first; i < end; i++) {
        obj = objs[i];
        if (!obj->freed) {
            isTarget = FALSE;
            switch (obj->behaviorId) {
                case 0x9B:
                    isTarget = TRUE;
                    break;
            }
            if (isTarget) {
                *target++ = obj;
                if (++sTargetCount >= 32) {
                    break;
                }
            }
        }
    }
}

extern u8 rl_m003_19448[4];  /* cleared every frame */
extern s32 rl_m003_1944C;    /* flips every frame */
extern u8 rl_m003_19430;     /* a countdown */
extern s32 D_800FEA98;       /* the number of way points */
extern void level_goto(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4, s32 arg5);
extern void func_m154_00000(void);
extern void func_m139_00030(void);

/* The troops' per-frame update */
void func_m003_16990(s32 updateRate) {
    M003Event *e = sEvents;
    s32 i;
    M003Node *node;
    Object *player;
    u8 *p;

    player = func_8000E4D0(0);
    for (p = rl_m003_19448; p < rl_m003_19448 + 4; p++) {
        *p = 0;
    }
    if (sChangePending) {
        if (D_800FE9F8 >= sChangeArg1) {
            level_goto(sChangeArg0, ((s8 *) ((Object *) sClosestPlayer)->unk68)[1], 0, 0x10, 1, 0);
            sChangePending = 0;
        } else {
            sChangeArg1 -= D_800FE9F8;
        }
    }
    rl_m003_1944C ^= 1;
    if (sAlertKind != 0) {
        if (--sAlertKind == 0) {
            sAlert = 0;
        }
    }
    if (player != NULL) {
        s8 *data = player->unk68;

        if (D_800FE9FC != data[0x189]) {
            D_800FE9FC = data[0x189];
        }
    }
    i = 15;
    do {
        if (e->active != 0) {
            e->active--;
        }
        e++;
    } while (i--);
    if (sBssA < 10) {
        sBssA++;
    }
    if (rl_m003_19430 != 0) {
        rl_m003_19430--;
    }
    if (D_800FEA98 != 0) {
        func_m154_00000();
    }
    if (D_800FEA98 != 0) {
        i = D_800FEA98 - 1;
        node = &D_800FEA9C[1];
        while (i--) {
            if (node != NULL && node->obj != NULL) {
                node->x = node->obj->trans.x_position;
                node->y = node->obj->trans.y_position;
                node->z = node->obj->trans.z_position;
            }
            node++;
        }
    }
    if (D_800FE9B0 & 4) {
        func_m139_00030();
    }
    if (D_800FE9B0 & 0x10) {
        func_m003_168D8();
    }
    troop_ambient_sound(updateRate);
}

void func_m003_16C10(Object *obj) {
    Object *saved = sObj;

    if (func_m003_05450(obj) && sMember->unk1A != 14) {
        func_m003_04260(12, 14, 0, 0, 0);
        sMember->unk0_20 = 0;
    }
    if (D_800FE9FC != 0) {
        sAlert = 3;
        sAlertKind = 10;
    }
    func_m003_05450(saved);
}

/* A junction's set-up (once): its four exits */
void func_m003_16CB4(Object *obj, s32 updateRate) {
    M003Junction *data = obj->unk68;
    s32 i = 4;
    s16 a[4];
    s16 b[4];
    u8 *entry = (u8 *) obj->level_entry;

    if (!(data->flags & 1)) {
        anim_paths_find_near(obj->trans.x_position, obj->trans.y_position, obj->trans.z_position, a, b);
        while (i--) {
            data->weight[i] = entry[0xC + i];
            data->path[i] = a[i];
            data->node[i] = b[i];
        }
        data->flags |= 1;
    }
}

extern u8 D_800F31E0[];

/* When memory is low, sends the waiting troops none of whose members can be seen or is busy away */
void func_m003_16D78(void) {
    Object **homes;
    Object *home;
    M003Home *h;
    Object *obj;
    M003Member *m;
    s32 count;
    s32 ok;

    homes = troop_list_get(&count);
    if (sBssA < 10) {
        return;
    }
    while (count--) {
        home = homes[count];
        h = home->unk68;
        if (h->unk30 >= 2 && h->unk30 < 5) {
            ok = TRUE;
            for (obj = h->first; obj != NULL; obj = m->next) {
                m = obj->unk68;
                if (!obj->freed &&
                    (h->unk75 || D_800F31E0[obj->segmentID + 1] || (m->unk0_1 && m->unk0_0) || m->headless)) {
                    ok = FALSE;
                    break;
                }
            }
            if (ok && !(func_m003_148C0(home, 0) & 1)) {
                h->unk30 = 9;
                h->unk2E = 10;
            }
        }
    }
}

/* Sets the current member and home directly */
void func_m003_16EEC(Object *obj, Object *home) {
    sObj = obj;
    if (sObj != NULL) {
        sMember = sObj->unk68;
    } else {
        sMember = NULL;
    }
    sHome = home;
    if (sHome != NULL) {
        sHomeData = sHome->unk68;
    } else {
        sHomeData = NULL;
    }
}

/* A node of a region's tree: a line z = slope * x + offset, or (leaf) a run of edges */
typedef struct M003RegionNode {
    /* 0x00 */ struct M003RegionNode * N64P below; /* leaf: u16 first edge, u16 edge count */
    /* 0x04 */ struct M003RegionNode * N64P above;
    /* 0x08 */ f32 slope;
    /* 0x0C */ f32 offset;
    /* 0x10 */ u8 leaf;
} M003RegionNode;

/* A leaf of that tree: its run of edges */
typedef struct M003RegionLeaf {
    /* 0x00 */ u16 first;
    /* 0x02 */ u16 count;
} M003RegionLeaf;

/* An edge of a region (0x14 bytes) */
typedef struct M003Edge {
    /* 0x00 */ f32 x0;
    /* 0x04 */ f32 z0;
    /* 0x08 */ f32 x1;
    /* 0x0C */ f32 z1;
    /* 0x10 */ u8 point;  /* the region point it ends at (17174) */
    /* 0x11 */ u8 region; /* the region on its other side */
    /* 0x12 */ u8 pad12[2];
} M003Edge;

/* Whether a point is in a region (inside all the edges of its tree's leaf) */
s32 func_m003_16F44(f32 x, f32 z, M003Region *region) {
    M003RegionNode *node = region->data;
    M003Edge *edge;
    s32 i;
    s16 a;
    s16 b;

    if (region < sRegions || sRegionCount < region - sRegions || region->numEdges < 3) {
        return FALSE;
    }
    while (!node->leaf) {
        if (z < node->slope * x + node->offset) {
            node = node->below;
        } else {
            node = node->above;
        }
    }
    edge = (M003Edge *) region->edges + ((M003RegionLeaf *) node)->first;
    i = ((M003RegionLeaf *) node)->count;
    while (i--) {
        a = func_80049C84(edge->z0 - z, edge->x0 - x);
        b = func_80049C84(edge->z1 - z, edge->x1 - x);
        if (func_80049D80(a, b) < 0) {
            return FALSE;
        }
        edge++;
    }
    return TRUE;
}

/* Where the line through (x1, z1) and (x2, z2) meets the line sCrossSlope/sCrossOffset (module m003, 0x170D0). */
static void troop_lines_cross_point(f32 x1, f32 z1, f32 x2, f32 z2, f32 *x, f32 *z) {
    f32 slope;
    f32 offset;

    if (x1 == x2) {
        *x = x1;
        *z = sCrossSlope * x1 + sCrossOffset;
        return;
    }
    slope = (z2 - z1) / (x2 - x1);
    offset = z1 - slope * x1;
    *x = (sCrossOffset - offset) / (slope - sCrossSlope);
    *z = *x * slope + offset;
}

/*
 * The segment test on a node of the region's tree: at a leaf, the segment sCrossX1..Z2 against each of its
 * edges, keeping the nearest crossing (TRUE at the first one if no sCrossOut wants it); else (x1, z1)-(x2, z2)
 * goes down the side(s) of the node's line it lies on, split where it crosses the line (module m003, 0x17174).
 */
static int troop_region_tree_test(f32 x1, f32 z1, f32 x2, f32 z2, M003RegionNode *node) {
    M003Edge *edge;
    s32 i;
    s16 hx;
    s16 hz;
    s32 found;
    u32 d;

    if (node->leaf == 1) {
        edge = ((M003RegionLeaf *) node)->first + (M003Edge *) sCrossEdges;
        i = ((M003RegionLeaf *) node)->count;
        found = FALSE;
        while (i--) {
            if (func_m003_03E90(sCrossX1, sCrossZ1, sCrossX2, sCrossZ2, edge->x0, edge->z0, edge->x1, edge->z1, &hx,
                                &hz)) {
                d = (u32) (sCrossX1 - hx) * (sCrossX1 - hx) + (u32) (sCrossZ1 - hz) * (sCrossZ1 - hz);
                if (d != 0 && d < (u32) sCrossDist) {
                    sCrossDist = d;
                    sCrossX = hx;
                    sCrossZ = hz;
                    sCrossPoint = edge->point;
                    sCrossRegion = edge->region;
                }
                if (sCrossOut != NULL) {
                    found = TRUE;
                } else {
                    return TRUE;
                }
            }
            edge++;
        }
        return sCrossOut != NULL ? found : FALSE;
    }
    sCrossSideA = z1 < node->slope * x1 + node->offset;
    sCrossSideB = z2 < node->slope * x2 + node->offset;
    if (sCrossSideA == sCrossSideB) {
        return troop_region_tree_test(x1, z1, x2, z2, sCrossSideA ? node->below : node->above);
    }
    sCrossOffset = node->offset;
    sCrossSlope = node->slope;
    troop_lines_cross_point(x1, z1, x2, z2, &sCrossHitX, &sCrossHitZ);
    if (sCrossSideA) {
        if (sCrossOut != NULL) {
            return troop_region_tree_test(x1, z1, sCrossHitX, sCrossHitZ, node->below) |
                   troop_region_tree_test(sCrossHitX, sCrossHitZ, x2, z2, node->above);
        }
        return troop_region_tree_test(x1, z1, sCrossHitX, sCrossHitZ, node->below) ||
               troop_region_tree_test(sCrossHitX, sCrossHitZ, x2, z2, node->above);
    }
    if (sCrossOut != NULL) {
        return troop_region_tree_test(x1, z1, sCrossHitX, sCrossHitZ, node->above) |
               troop_region_tree_test(sCrossHitX, sCrossHitZ, x2, z2, node->below);
    }
    return troop_region_tree_test(x1, z1, sCrossHitX, sCrossHitZ, node->above) ||
           troop_region_tree_test(sCrossHitX, sCrossHitZ, x2, z2, node->below);
}


/*
 * Where the segment (x1, z1)-(x2, z2) leaves a region (into *out if out is not NULL); 0 if it doesn't. `point`
 * (not -1) is a point of region `regionIndex` the segment starts at, used if the crossing is next to it.
 */
s32 func_m003_175E8(f32 x1, f32 z1, f32 x2, f32 z2, M003Region *region, M003Crossing *out, s32 point,
                    u8 regionIndex) {
    M003Region *to;
    M003Region *from = func_m003_0569C(regionIndex);
    M003Point *p;

    if (region < sRegions || sRegionCount < region - sRegions || region->numEdges < 3) {
        return FALSE;
    }
    sCrossData = region->data;
    sCrossEdges = region->edges;
    sCrossX1 = x1;
    sCrossZ1 = z1;
    sCrossX2 = x2;
    sCrossZ2 = z2;
    sCrossDist = -1;
    sCrossOut = out;
    troop_region_tree_test(x1, z1, x2, z2, sCrossData);
    if (sCrossDist == -1) {
        return FALSE;
    }
    if (out != NULL) {
        out->x = sCrossX;
        out->z = sCrossZ;
        out->point = sCrossPoint;
        out->region = sCrossRegion;
        to = func_m003_0569C(sCrossRegion);
        func_m003_05650(to, out->point, &out->unk5, &out->unk6);
        if (point != -1) {
            p = &from->points[point];
            if (sCrossX1 == p->x && sCrossZ1 == p->z &&
                !func_m003_16F44(((sCrossX - sCrossX1) >> 1) + sCrossX1, ((sCrossZ - sCrossZ1) >> 1) + sCrossZ1,
                                 region)) {
                out->x = p->x;
                out->z = p->z;
                out->point = point;
                out->region = regionIndex;
                func_m003_05650(from, point, &out->unk5, &out->unk6);
                out->atPoint = FALSE;
                return TRUE;
            }
        }
        p = &to->points[out->point];
        if (sCrossX == p->x && sCrossZ == p->z) {
            out->atPoint = TRUE;
        } else {
            out->unk5 = out->point;
            out->point = 0xFF;
            out->atPoint = FALSE;
        }
    }
    return TRUE;
}

s32 func_m003_17910(f32 x, f32 z, s32 index) {
    return func_m003_16F44(x, z, index + sRegions);
}

s32 func_m003_1794C(f32 x1, f32 z1, f32 x2, f32 z2, s32 index, s32 arg5, s32 arg6, u8 arg7) {
    return func_m003_175E8(x1, z1, x2, z2, index + sRegions, (M003Crossing *) arg5, arg6, arg7);
}

/* Asks for a level change (once) */
void func_m003_179B0(s32 arg0, s32 arg1) {
    if (sChangePending == 0) {
        sChangeArg1 = arg1;
        sChangeArg0 = arg0;
        sChangePending = 1;
    }
}

/* Init */
void func_m003_179E0(void) {
    func_m003_15ED8(D_800FEA00, D_800FEA04);
}
#pragma weak __rl_init = func_m003_179E0

INCLUDE_ASM("asm/nonmatchings/modules/m003", data);

INCLUDE_ASM("asm/nonmatchings/modules/m003/ro", rodata);


