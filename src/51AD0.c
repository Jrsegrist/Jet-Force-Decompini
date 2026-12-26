/*
 * Troops (groups of enemies and their members) and the runlink module loader: slots, loading,
 * relocation and entry points.
 */
#include "common.h"

/* The stubbed debug messages of the troop code (unreferenced), in ROM order. */
const char D_800ACCD0[] = "CRITICAL ERROR: objSetupObject() returned NULL\n";
const char D_800ACD00[] = "GFDS:%d ???\n";
const char D_800ACD10[] = "**** WARNING: Duplicate squadron ID:%d ****\n";
const char D_800ACD40[] = "WARNING:Can't lock to node, no nodes\n";

/* returns int, not s32 (long): with int IDO computes each compare straight into v0, as the ROM does */
/* JFG: whether an object id is one of a fixed set (0x11C..0x120 and six others). */
int obj_id_is_special(s32 id) {
    return (id >= 0x11C && id < 0x121) || id == 0x66 || id == 0x70 || id == 0x90 || id == 0x97 || id == 0x157 ||
           id == 0xA5;
}

typedef struct TroopObject TroopObject;

/* The state of an object that heads a linked list of followers */
typedef struct LeaderState {
    /* 0x00 */ u8 pad0[0x58];
    /* 0x58 */ TroopObject * N64P firstMember;
    /* 0x5C */ u8 pad5C[0x64 - 0x5C];
    /* 0x64 */ u8 unk64;
} LeaderState;

/* The state of a follower, linked into its leader's list */
typedef struct MemberState {
    /* 0x00 */ u8 pad0[0x15];
    /* 0x15 */ u8 unk15;
    /* 0x16 */ u8 pad16[0x28 - 0x16];
    /* 0x28 */ TroopObject * N64P next;
    /* 0x2C */ u8 pad2C[0x64 - 0x2C];
    /* 0x64 */ s32 unk64;
    /* 0x68 */ u8 pad68[0xA8 - 0x68];
    /* 0xA8 */ s32 unkA8;
} MemberState;

struct TroopObject {
    /* 0x00 */ u8 pad0[0x11];
    /* 0x11 */ u8 unk11;
    /* 0x12 */ u8 pad12[0x68 - 0x12];
    /* 0x68 */ LeaderState * N64P state;
    /* 0x6C */ u8 pad6C[0xA0 - 0x6C];
    /* 0xA0 */ u8 unkA0;
};

extern s32 D_800FE9F0;
extern TroopObject * N64P * N64P D_800A38E4;

/* The troop object list and its count (0x80050F44). */
TroopObject **troop_list_get(s32 *count) {
    *count = D_800FE9F0;
    return D_800A38E4;
}

/* JFG: the slot (0..53) of a troop leader object id, -1 if it has none. The case order follows the ROM. */
s32 troop_slot_get(s32 id) {
    switch (id) {
        case 0x29: return 0;
        case 0x5F: return 1;
        case 0xBE: return 2;
        case 0xBD: return 3;
        case 0x67: return 4;
        case 0x78: return 5;
        case 0x8C: return 6;
        case 0x83: return 7;
        case 0x2A: return 9;
        case 0x2B: return 8;
        case 0x2D: return 10;
        case 0x54: return 11;
        case 0x68: return 12;
        case 0x8D: return 13;
        case 0x99: return 14;
        case 0x9C: return 15;
        case 0xDF: return 16;
        case 0xE0: return 17;
        case 0xE1: return 18;
        case 0xE6: return 19;
        case 0xEE: return 20;
        case 0xEF: return 21;
        case 0x12F: return 22;
        case 0xF2: return 23;
        case 0xF3: return 24;
        case 0x66: return 25;
        case 0x11C: return 26;
        case 0x11D: return 27;
        case 0x11E: return 28;
        case 0x11F: return 29;
        case 0x120: return 30;
        case 0x121: return 31;
        case 0xF1: return 32;
        case 0xF5: return 33;
        case 0xF6: return 34;
        case 0x122: return 35;
        case 0x143: return 36;
        case 0x144: return 37;
        case 0x149: return 38;
        case 0x150: return 39;
        case 0x151: return 40;
        case 0x152: return 41;
        case 0x153: return 42;
        case 0x166: return 43;
        case 0x70: return 44;
        case 0x90: return 45;
        case 0xA5: return 46;
        case 0x97: return 47;
        case 0x157: return 48;
        case 0x112: return 49;
        case 0x6D: return 50;
        case 0x1E5: return 51;
        case 0x269: return 52;
        case 0x2CE: return 53;
    }
    return -1;
}

/* JFG: the spawn entry of a troop leader (0x12 bytes) */
typedef struct LeaderSpawn {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x04 */ s16 x, y, z;
    /* 0x0A */ s16 unkA;
    /* 0x0C */ s16 unkC;
    /* 0x0E */ s16 unkE;
    /* 0x10 */ u8 unk10;
} LeaderSpawn;

typedef struct SpawnedState {
    /* 0x00 */ union {
        s32 word;
        struct {
            u32 unk0 : 4;
            u32 unk4 : 1;
            u32 unk5 : 4;
            u32 unk9 : 1;
        } bits;
    } unk0;
    /* 0x04 */ u8 pad4[0x24 - 0x4];
    /* 0x24 */ s32 unk24;
    /* 0x28 */ u8 pad28[0xA6 - 0x28];
    /* 0xA6 */ s16 unkA6;
} SpawnedState;

typedef struct SpawnedObject {
    /* 0x00 */ u8 pad0[0x6];
    /* 0x06 */ s16 flags;
    /* 0x08 */ u8 pad8[0x3C - 0x8];
    /* 0x3C */ void * N64P levelEntry;
    /* 0x40 */ u8 pad40[0x68 - 0x40];
    /* 0x68 */ SpawnedState * N64P state;
} SpawnedObject;

void *spawn_object(void *entry, s32 arg1);
extern u8 D_800FE9B8[];
extern SpawnedObject * N64P D_800FEA08;
extern SpawnedState * N64P D_800FEA0C;
extern s16 * N64P D_800FEA10;
extern s32 D_800FEA14;

/* JFG: spawn object id once per slot (troop_slot_get) and keep it and its state in D_800FEA08/D_800FEA0C. */
void troop_leader_spawn(s32 id) {
    u8 *done = &D_800FE9B8[troop_slot_get(id)];
    LeaderSpawn spawn;

    if (*done == 0) {
        *done = 1;
        D_800FEA14 = 0;
        spawn.objectID = id;
        spawn.size = 0x12;
        spawn.x = 0;
        spawn.y = 0;
        spawn.z = 0;
        spawn.unkA = 0;
        spawn.unkC = 0;
        spawn.unkE = *D_800FEA10;
        spawn.unk10 = 0;
        if ((D_800FEA08 = spawn_object(&spawn, 4)) != NULL) {
            D_800FEA08->levelEntry = NULL;
            D_800FEA0C = D_800FEA08->state;
            D_800FEA08->flags |= 0x400;
            D_800FEA0C->unk0.word = 0;
            D_800FEA0C->unk0.bits.unk4 = 1;
            D_800FEA0C->unk24 = 0;
        }
    }
}

extern s32 D_800FE9A0;
extern s32 * N64P D_800FE9AC;

void troop_buffer_push(s32 arg0) {
    D_800FE9AC[D_800FE9A0] = arg0;
    D_800FE9A0++;
}

extern TroopObject * N64P * N64P D_800FE9A4;
extern s32 D_800FE9A8;

void troop_ring_add(TroopObject *obj) {
    D_800FE9A4[D_800FE9A8] = obj;
    if (++D_800FE9A8 >= D_800FE9A0) {
        D_800FE9A8 = 0;
    }
}

/* JFG: take the object with byte 0x11 == id out of the ring list. */
TroopObject *troop_ring_take(s32 id) {
    s32 count = D_800FE9A0;
    TroopObject **list = D_800FE9A4;
    TroopObject *obj;

    if (count > 0x100) {
        return NULL;
    }
    if (D_800FE9A4 != NULL) {
        while (count--) {
            obj = *list;
            if (obj != NULL && id == obj->unk11) {
                *list = NULL;
                return obj;
            }
            list++;
        }
    }
    return NULL;
}

void *mempool_alloc_safe(s32 size, u32 colourTag);
s32 rand_range(s32 min, s32 max);
extern s32 D_800FE9B0; // JFG: set to 1 by troop_lists_init
extern s32 D_800FE9F4; // JFG: a random frame count, 240 to 360

/* JFG: allocate the 0x400-byte buffer troop_buffer_push fills (D_800FE9AC) and empty the leader and ring lists. */
void troop_lists_init(void) {
    D_800FE9AC = (s32 *) mempool_alloc_safe(0x400, 0xFFFF00FF);
    D_800FE9B0 = 1;
    D_800FE9A4 = NULL;
    D_800FE9A0 = 0;
    D_800FE9F0 = 0;
    D_800FE9F4 = rand_range(0xF0, 0x168);
}

/* JFG: the last active object whose state byte 0x64 is id. */
TroopObject *troop_find_by_tag(s16 id) {
    s32 i = D_800FE9F0;
    TroopObject *obj;

    while (i--) {
        obj = D_800A38E4[i];
        if (obj->unkA0 == 0 && id == obj->state->unk64) {
            return obj;
        }
    }
    return NULL;
}


/* JFG: the leader with id troopId, then the active follower on its list whose byte 0x15 is memberId. */
TroopObject *troop_find_member(s16 troopId, s16 memberId) {
    s32 i = D_800FE9F0;
    TroopObject *obj;
    LeaderState *leader;
    TroopObject *member;
    MemberState *state;

    while (i--) {
        obj = D_800A38E4[i];
        leader = obj->state;
        if (troopId == leader->unk64) {
            for (member = leader->firstMember; member != NULL; member = state->next) {
                state = (MemberState *) member->state;
                if (member->unkA0 == 0 && memberId == state->unk15) {
                    return member;
                }
            }
            return NULL;
        }
    }
    return NULL;
}

/* JFG: in every leader's followers, zero state word 0x64 where it equals id. */
void troop_members_clear_tag(s32 id) {
    s32 i = D_800FE9F0;
    TroopObject *obj;
    LeaderState *leader;
    TroopObject *member;
    MemberState *state;

    while (i--) {
        obj = D_800A38E4[i];
        leader = obj->state;
        for (member = leader->firstMember; member != NULL; member = state->next) {
            state = (MemberState *) member->state;
            if (id == state->unk64) {
                state->unk64 = 0;
            }
        }
    }
}

/* JFG: zero state word 0xA8 of the first follower (of any leader) where it equals id. */
void troop_member_clear_link(s32 id) {
    s32 i = D_800FE9F0;
    TroopObject *obj;
    LeaderState *leader;
    TroopObject *member;
    MemberState *state;

    while (i--) {
        obj = D_800A38E4[i];
        leader = obj->state;
        for (member = leader->firstMember; member != NULL; member = state->next) {
            state = (MemberState *) member->state;
            if (id == state->unkA8) {
                state->unkA8 = 0;
                return;
            }
        }
    }
}

/* JFG: a follower's colour choices */
typedef struct ColourState {
    /* 0x00 */ u8 pad0[3];
    /* 0x03 */ u8 unk3; // JFG: the normal values (r = 3, b = 4, g = 5)
    /* 0x04 */ u8 unk4;
    /* 0x05 */ u8 unk5;
    /* 0x06 */ u8 unk6; // JFG: the mode 3 colours
    /* 0x07 */ u8 unk7;
    /* 0x08 */ u8 unk8;
    /* 0x09 */ u8 unk9; // JFG: the alternative colours
    /* 0x0A */ u8 unkA;
    /* 0x0B */ u8 unkB;
    /* 0x0C */ u8 padC;
    /* 0x0D */ u8 unkD; // JFG: a threshold in percent (from 100)
    /* 0x0E */ u8 padE[0x2A - 0xE];
    /* 0x2A */ s16 unk2A;
    /* 0x2C */ u8 pad2C[2];
    /* 0x2E */ s16 unk2E;
    /* 0x30 */ u8 unk30;
    /* 0x31 */ u8 unk31;
    /* 0x32 */ u8 unk32;
    /* 0x33 */ u8 unk33;
} ColourState;

typedef struct ColourObject {
    /* 0x00 */ u8 pad0[0x68];
    /* 0x68 */ ColourState * N64P state;
} ColourObject;

/* JFG: pick a follower's three colour values by its mode and the leader's ratio (D_800FEA0C's 0xA6 / its 0x2A). */
void troop_member_colours_get(ColourObject *obj, u8 *r, u8 *g, u8 *b) {
    ColourState *s = obj->state;
    f32 ratio;

    if (D_800FEA0C != NULL && s != NULL && s->unk2A != 0) {
        ratio = (f32) D_800FEA0C->unkA6 / (f32) s->unk2A;
    } else {
        ratio = 1.0f;
    }
    if (s->unk30 == 3) {
        *r = s->unk6;
        *g = s->unk8;
        *b = s->unk7;
    } else if (s->unk30 == 4 || ratio * 100.0f < (f32) (100 - s->unkD)) {
        *r = s->unk9;
        *g = s->unkB;
        *b = s->unkA;
    } else {
        *r = s->unk3;
        *g = s->unk5;
        *b = s->unk4;
    }
    s->unk32 = *b;
    s->unk31 = *r;
    if (*b == 8 && D_800FEA0C != NULL && D_800FEA0C->unk0.bits.unk9) {
        *b = 9;
        s->unk2E = 0;
    }
    switch (s->unk33) {
        case 0:
            break;
        case 0x1A:
            *r = 10;
            *b = s->unk33;
            break;
        default:
            *b = s->unk33;
            break;
    }
}

/* JFG: a way-point of the troop paths (0x34 bytes) */
/* The flags are the low six bits of the word at 0x14, a bit-field as module 154 writes them (M154Node.flags); on the
   host the same bit-field is the word's top six bits, where the host build of module 154 writes them. */
typedef struct TroopWaypoint {
    /* 0x00 */ f32 x;
    /* 0x04 */ f32 y;
    /* 0x08 */ f32 z;
    /* 0x0C */ u8 padC[0x14 - 0xC];
    /* 0x14 */ u32 pad14 : 26;
    /* 0x17 */ u32 flags : 6; // JFG: module 154's M154Node.flags
    /* 0x18 */ u8 type;
    /* 0x19 */ u8 chance; // JFG: percent
    /* 0x1A */ u8 pad1A[0x34 - 0x1A];
} TroopWaypoint;

/* JFG: the position of the object a troop member follows */
typedef struct TroopTarget {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
} TroopTarget;

/* JFG: the state of the troop member being processed (D_800FEA14) */
typedef struct TroopMemberState {
    /* 0x00 */ u8 unk0;
    /* 0x01 */ u8 pad1[0x24 - 0x1];
    /* 0x24 */ s8 speed;
    /* 0x25 */ u8 pad25[0x28 - 0x25];
    /* 0x28 */ u16 flags;
    /* 0x2A */ u8 pad2A[0x2E - 0x2A];
    /* 0x2E */ s16 unk2E;
    /* 0x30 */ u8 pad30[0x33 - 0x30];
    /* 0x33 */ u8 mode;
    /* 0x34 */ u8 unk34;
    /* 0x35 */ u8 pad35[0x3C - 0x35];
    /* 0x3C */ s16 points; // JFG: the previous point << 8 | the current one
    /* 0x3E */ s16 angle;
    /* 0x40 */ s16 pointX;
    /* 0x42 */ s16 pointY;
    /* 0x44 */ s16 pointZ;
    /* 0x46 */ u8 pad46[0x58 - 0x46];
    /* 0x58 */ TroopTarget * N64P target;
    /* 0x5C */ u8 pad5C[0x66 - 0x5C];
    /* 0x66 */ s16 fromX;
    /* 0x68 */ s16 fromY;
    /* 0x6A */ s16 fromZ;
    /* 0x6C */ f32 progress;
    /* 0x70 */ f32 step;
} TroopMemberState;

#define MEMBER ((TroopMemberState *) D_800FEA14)

extern TroopWaypoint * N64P D_800FEA9C;
extern u8 D_800FE9EE;
f32 point_distance(f32 x1, f32 y1, f32 z1, f32 x2, f32 y2, f32 z2);
s32 rand_range(s32 min, s32 max);
s32 func_80049C84(f32 x, f32 z);
s32 func_80049D80(s16 a, s16 b);

/* JFG: move the current troop member on to way-point `point`: keep the previous one, its start and end points, the
   step for its speed, and face it (mode 0x15) unless it is waiting. Returns 0 if it was already there. */
/* The four empty tests read cur and prev, both set on every path before them; they give IDO's register order (the
   reloaded points in a3, its half-word in a0). */
s32 troop_member_waypoint_set(u8 point) {
    TroopTarget *target;
    TroopWaypoint *cur;
    s16 diff;
    f32 x;
    f32 y;
    f32 z;
    f32 dist;
    TroopWaypoint *wp;
    s16 points;
    s32 idx;
    s32 prev;
    s32 from;
    u32 hi;

    target = MEMBER->target;
    cur = &D_800FEA9C[idx = point];
    points = MEMBER->points;
    if (point == (points & 0xFF)) {
        return 0;
    }
    MEMBER->points = points << 8;
    if (cur) {} // fakematch
    MEMBER->points |= idx;
    from = MEMBER->points;
    prev = (u8) ((u16) from >> 8);
    if (prev) {} // fakematch
    hi = (u16) from >> 8;
    from &= 0xFF;
    if (cur->type == 5) {
        wp = &D_800FEA9C[hi];
        if (wp->type == 5) {
            MEMBER->mode = 0x20;
        } else {
            MEMBER->mode = 0x1D;
        }
    }
    if (prev) {
        if (prev) {} // fakematch
        x = D_800FEA9C[from].x;
        y = D_800FEA9C[from].y;
        z = D_800FEA9C[from].z;
    } else {
        if (prev) {} // fakematch
        x = MEMBER->target->x;
        y = MEMBER->target->y;
        z = MEMBER->target->z;
    }
    MEMBER->fromX = x;
    MEMBER->fromY = y;
    MEMBER->fromZ = z;
    MEMBER->pointX = cur->x;
    MEMBER->pointY = cur->y;
    MEMBER->pointZ = cur->z;
    dist = point_distance(x, y, z, cur->x, cur->y, cur->z);
    if (dist != 0.0f) {
        MEMBER->progress = 0.0f;
        MEMBER->step = MEMBER->speed / dist;
    } else {
        MEMBER->progress = 1.0f;
        MEMBER->step = 0.0f;
    }
    if (cur->flags & 4) {
        MEMBER->flags |= 0x1000;
        if (cur->type == 8 && rand_range(1, 100) < cur->chance) {
            MEMBER->flags &= ~0x1000;
        }
    } else {
        MEMBER->flags &= ~0x1000;
    }
    if (MEMBER->mode != 0x1D && MEMBER->unk0 >= 2) {
        MEMBER->angle = func_80049C84(target->x - cur->x, target->z - cur->z);
        diff = func_80049D80(*D_800FEA10, MEMBER->angle);
        diff >>= 9;
        if (diff < 0) {
            diff = -diff;
        }
        if (diff <= 0) {
            diff = 1;
        }
        MEMBER->unk2E = diff;
        MEMBER->mode = 0x15;
        MEMBER->unk34 &= 0xFF03;
        D_800FE9EE = 0x15;
    }
    return 1;
}

/* JFG: a troop leader's state (behaviour 0x17) */
typedef struct LeaderState2 {
    /* 0x00 */ u8 pad0;
    /* 0x01 */ u8 unk1; // JFG: the troop size
    /* 0x02 */ u8 pad2[0x2C - 0x2];
    /* 0x2C */ u16 unk2C;
    /* 0x2E */ u8 pad2E[0x30 - 0x2E];
    /* 0x30 */ u8 unk30;
    /* 0x31 */ u8 pad31[0x63 - 0x31];
    /* 0x63 */ u8 unk63;
    /* 0x64 */ u8 unk64; // JFG: the troop id
    /* 0x65 */ u8 pad65[0x75 - 0x65];
    /* 0x75 */ u8 unk75;
    /* 0x76 */ u8 pad76[0x88 - 0x76];
    /* 0x88 */ s32 unk88;
    /* 0x8C */ s32 unk8C;
} LeaderState2;

typedef struct LeaderObject {
    /* 0x00 */ u8 pad0[0x48];
    /* 0x48 */ s16 behaviorId;
    /* 0x4A */ u8 pad4A[0x68 - 0x4A];
    /* 0x68 */ LeaderState2 * N64P state;
    /* 0x6C */ u8 pad6C[0xA0 - 0x6C];
    /* 0xA0 */ u8 freed;
} LeaderObject;

/* JFG: a level object entry as troop_members_number sees it */
typedef struct TroopEntry {
    /* 0x00 */ s16 objectID;
    /* 0x02 */ u8 size;
    /* 0x03 */ u8 pad3[0x11 - 0x3];
    /* 0x11 */ u8 troopId;
    /* 0x12 */ u8 pad12[0x18 - 0x12];
    /* 0x18 */ s8 memberIndex;
} TroopEntry;

void func_800118F4(s32 *a, s32 *b, s32 index);
LeaderObject **objGetObjList(s32 *arg0, s32 *cnt);
s32 objflags_reserve_ids(s32 count);
s32 obj_group_flag_first(s32 id, u16 flag);
s16 obj_header_field_get(s32 type);

/* JFG: for every live troop leader, number the members in both object entry lists (by troop id), and start it. */
void troop_members_number(void) {
    UNUSED s32 pad[2];
    s32 first;
    s32 last;
    LeaderObject **objs;
    LeaderObject *obj;
    LeaderState2 *state;
    s32 i;
    TroopEntry *lists[2];
    s32 j;
    s32 offset;
    s32 sizes[2];
    TroopEntry *entry;

    func_800118F4((s32 *) &lists[1], &sizes[1], 1);
    func_800118F4((s32 *) &lists[0], &sizes[0], 0);
    objs = objGetObjList(&first, &last);
    for (i = first; i < last; i++) {
        obj = objs[i];
        if (obj->freed != 0) {
            continue;
        }
        if (obj->behaviorId == 0x17) {
            state = obj->state;
            if (state->unk2C == 0x2CE) {
                continue;
            }
            state->unk8C = state->unk88 = objflags_reserve_ids(state->unk1);
            if (state->unk75) {
                obj_group_flag_first(state->unk75, 0x20);
            }
            for (j = 0; j < 2; j++) {
                entry = lists[j];
                for (offset = 0; offset < sizes[j]; offset += entry->size, entry = (TroopEntry *) ((u8 *) entry + entry->size)) {
                    if (obj_header_field_get(entry->objectID) == 0x18 && entry->troopId == state->unk64) {
                        entry->memberIndex = state->unk8C;
                        state->unk8C++;
                    }
                }
            }
            if (state->unk63 >= state->unk1) {
                state->unk30 = 7;
            }
        }
    }
}

/* JFG: a node of a chain (linked at 0x28) */
typedef struct ChainNode {
    /* 0x00 */ u8 pad0[0x1E];
    /* 0x1E */ u8 unk1E;
    /* 0x1F */ u8 pad1F[0x28 - 0x1F];
    /* 0x28 */ struct ChainNode * N64P next;
} ChainNode;

/* JFG: an entry of the chain table D_801045B0 */
typedef struct ChainHead {
    /* 0x00 */ u8 pad0[0x20];
    /* 0x20 */ ChainNode * N64P first;
} ChainHead;

/* JFG: the state of an object of behaviour 0x1B: up to four chains (-1: none) and a node index in each */
typedef struct ChainUserState {
    /* 0x00 */ s16 chains[4];
    /* 0x08 */ u8 pad8[0xC - 0x8];
    /* 0x0C */ u8 nodes[4];
    /* 0x10 */ u8 pad10;
    /* 0x11 */ u8 unk11;
} ChainUserState;

/* JFG: a troop leader's state as the troop set-up sees it */
typedef struct TroopSetupState {
    /* 0x00 */ u8 pad0[0x1A];
    /* 0x1A */ u16 kind : 4;
    /* 0x1A */ u16 mode : 4;
    /* 0x1A */ u16 pad1A : 8;
    /* 0x1C */ u8 pad1C[0x30 - 0x1C];
    /* 0x30 */ u8 unk30;
    /* 0x31 */ u8 pad31[0x3C - 0x31];
    /* 0x3C */ s16 points;
} TroopSetupState;

/* JFG: a way-point (0x34 bytes, as TroopWaypoint) as the troop set-up sees it */
typedef struct TroopSetupPoint {
    /* 0x00 */ u8 pad0[0x16];
    /* 0x16 */ u8 next;
    /* 0x17 */ u8 kind : 2;
    /* 0x17 */ u8 pad17 : 6;
    /* 0x18 */ u8 pad18[0x2F - 0x18];
    /* 0x2F */ u8 used;
    /* 0x30 */ u8 pad30[0x34 - 0x30];
} TroopSetupPoint;

/* JFG: an object as the troop set-up sees it */
typedef struct TroopSetupObject {
    /* 0x00 */ u8 pad0[0xC];
    /* 0x0C */ f32 x;
    /* 0x10 */ f32 y;
    /* 0x14 */ f32 z;
    /* 0x18 */ u8 pad18[0x3C - 0x18];
    /* 0x3C */ void * N64P levelEntry;
    /* 0x40 */ u8 pad40[0x48 - 0x40];
    /* 0x48 */ s16 behaviorId;
    /* 0x4A */ u8 pad4A[0x68 - 0x4A];
    /* 0x68 */ void * N64P state;
    /* 0x6C */ u8 pad6C[0xA0 - 0x6C];
    /* 0xA0 */ u8 freed;
} TroopSetupObject;

s32 runlink_module_loaded(s32 module);
void mempool_free(void *data);
void func_80054530();
s32 objflag_get(s32 flag);
void obj_group_countdown(s32 id, u16 flag);
s32 troop_member_waypoint_set(u8 point);
/* The module trap called with these arguments for a result (aliases in undefined_syms.us.txt). */
s32 func_80054530_fffr(f32 x, f32 y, f32 z, s32 arg3);
s32 func_80054530_bbr(u8 a, u8 b, s32 c);
extern ChainHead * N64P * N64P D_801045B0;
extern s32 D_800FEA98; // JFG: the number of way-points (D_800FEA9C)
extern s32 D_800FEA18[16];

/* JFG: set up the troops after a level's objects are spawned (only with module 3, the enemy code, loaded): give
   the chain users (behaviour 0x1B) their chain nodes, clear the way-points' marks, list the troop leaders
   (behaviour 0x17, with a compiled-out check for duplicate troop ids) and spawn each leader kind once, start
   each leader of mode 6 on the way-point module 3 picks for its position, fill the ring list from the buffer troop_buffer_push filled
   (then free it), and start the countdown of each leader whose flags are all set.
   Not portable as is: D_800FEA10 and D_800FEA14 (s16 * and s32) carry object and state pointers, as elsewhere
   in this file. */
void func_80051EA4(void) {
    s32 i;
    s32 j;
    s32 k;
    s32 id;
    TroopSetupObject *obj;
    ChainNode *node;
    UNUSED s32 pad;
    s32 ok;
    s32 first;
    s32 last;
    TroopSetupObject **objs;
    TroopSetupPoint *point;
    ChainUserState *user;
    ChainHead *chain;
    TroopObject **list;

    if (!runlink_module_loaded(3)) {
        mempool_free(D_800FE9AC);
        return;
    }
    troop_members_number();
    objs = (TroopSetupObject **) objGetObjList(&first, &last);
    D_800FE9A8 = 0;
    D_800FE9B0 = 0x40;
    i = 16;
    while (i--) {
        D_800FEA18[i] = 0;
    }
    func_80054530();
    for (i = first; i < last; i++) {
        obj = objs[i];
        if (obj->freed) {
            continue;
        }
        if (obj->behaviorId == 0x1B) {
            user = obj->state;
            func_80054530(obj, obj->levelEntry);
            func_80054530(obj, 0);
            j = 4;
            while (j--) {
                if (user->chains[j] != -1) {
                    chain = D_801045B0[user->chains[j]];
                    node = chain->first;
                    k = user->nodes[j];
                    while (k--) {
                        node = node->next;
                    }
                    node->unk1E = user->unk11;
                }
            }
        }
    }
    i = D_800FEA98;
    point = (TroopSetupPoint *) D_800FEA9C;
    while (i--) {
        point->used = 0;
        point++;
    }
    D_800FE9F0 = 0;
    for (i = first; i < last; i++) {
        if (objs[i]->behaviorId == 0x17) {
            D_800FE9F0++;
        }
    }
    if (D_800FE9F0 != 0) {
        D_800A38E4 = mempool_alloc_safe(D_800FE9F0 * 4, 0xFFFF00FF);
        j = 0;
        for (i = first; i < last; i++) {
            if (objs[i]->behaviorId == 0x17) {
                D_800A38E4[j++] = (TroopObject *) objs[i];
                k = j - 1;
                while (k-- > 0) {
                    if (((LeaderState2 *) ((TroopSetupObject *) D_800A38E4[k])->state)->unk64 ==
                        ((LeaderState2 *) objs[i]->state)->unk64) {
                        stubbed_printf(D_800ACD10, ((LeaderState2 *) objs[i]->state)->unk64);
                    }
                }
            }
        }
    } else {
        D_800A38E4 = NULL;
    }
    D_800FE9B0 |= 8;
    j = 54;
    while (j--) {
        D_800FE9B8[j] = 0;
    }
    j = D_800FE9F0;
    while (j--) {
        D_800FEA10 = (s16 *) D_800A38E4[j];
        D_800FEA14 = (s32) ((TroopSetupObject *) D_800FEA10)->state;
        troop_leader_spawn(((LeaderState2 *) D_800FEA14)->unk2C);
    }
    D_800FE9B0 &= ~8;
    j = D_800FE9F0;
    while (j--) {
        D_800FEA10 = (s16 *) D_800A38E4[j];
        D_800FEA14 = (s32) ((TroopSetupObject *) D_800FEA10)->state;
        func_80054530(0, D_800FEA10);
        if (((TroopSetupState *) D_800FEA14)->mode == 6) {
            id = func_80054530_fffr(((TroopSetupObject *) D_800FEA10)->x, ((TroopSetupObject *) D_800FEA10)->y,
                                    ((TroopSetupObject *) D_800FEA10)->z, 0);
            if (id != 0) {
                point = (u8) id + (TroopSetupPoint *) D_800FEA9C;
                if (point->kind && point != NULL) {
                    ((TroopSetupState *) D_800FEA14)->points = point->next;
                    troop_member_waypoint_set(func_80054530_bbr(
                        ((TroopSetupState *) D_800FEA14)->unk30, ((TroopSetupState *) D_800FEA14)->points & 0xFF, 0));
                    MEMBER->mode = 0x1F;
                }
            } else {
                ((TroopSetupState *) D_800FEA14)->mode = 2;
            }
        }
    }
    if (D_800FE9A0 != 0) {
        D_800FE9A4 = mempool_alloc_safe(D_800FE9A0 * 4, 0xFFFF00FF);
        i = D_800FE9A0;
        list = D_800FE9A4;
        while (i--) {
            *list++ = NULL;
        }
        i = D_800FE9A0;
        while (i--) {
            obj = (TroopSetupObject *) D_800FE9AC[i];
            D_800FEA10 = (s16 *) troop_find_by_tag(((TroopObject *) obj)->unk11);
            D_800FEA14 = (s32) ((TroopSetupObject *) D_800FEA10)->state;
            if (((TroopSetupState *) D_800FEA14)->kind == 1) {
                troop_ring_add((TroopObject *) obj);
            } else {
                func_80054530(obj);
            }
        }
    }
    mempool_free(D_800FE9AC);
    objs = (TroopSetupObject **) objGetObjList(&first, &last);
    for (i = first; i < last; i++) {
        obj = objs[i];
        if (obj->behaviorId == 0x17) {
            D_800FEA14 = (s32) obj->state;
            if (((LeaderState2 *) D_800FEA14)->unk75) {
                ok = TRUE;
                for (k = 0; k < ((LeaderState2 *) D_800FEA14)->unk1; k++) {
                    if (!objflag_get(((LeaderState2 *) D_800FEA14)->unk88 + k)) {
                        ok = FALSE;
                        break;
                    }
                }
                if (ok) {
                    obj_group_countdown(((LeaderState2 *) D_800FEA14)->unk75, 0);
                    MEMBER->flags |= 8;
                }
            }
        }
    }
}

extern u32 * N64P D_800A38E0;
u32 *asset_table_load(u32 assetIndex);

void func_80052678(void) {
    D_800A38E0 = asset_table_load(0x3E);
}

extern s32 D_800FE9FC;
extern u8 * N64P D_800FEA00;
extern s32 D_800FEA04;
s32 runlink_module_install(); // JFG: load a runlink module (also applies relocations)

/* JFG: keep a list of records (s16 id, u8 length); start event 3 if one has id 0x61, 5 or 0x4F. */
void level_records_scan(u8 *data, s32 size) {
    s32 offset;
    u8 *rec;

    D_800FE9FC = 0;
    D_800FEA00 = data;
    D_800FEA04 = size;
    rec = data;
    for (offset = 0; offset < size; offset += rec[2], rec += rec[2]) {
        if (*(s16 *) rec == 0x61 || *(s16 *) rec == 5 || *(s16 *) rec == 0x4F) {
            runlink_module_install(3);
            return;
        }
    }
}

s32 runlink_module_loaded(s32 module); // JFG: whether a runlink module is loaded
void func_80054530();          // a module function (patched in by the runtime linker)

/* JFG: forward a position and three bytes to module 3 (the enemy code), if it is loaded. */
void enemy_module_notify(s32 a0, s16 a1, s16 a2, s16 a3, u8 a4, u8 a5, u8 a6) {
    if (runlink_module_loaded(3)) {
        func_80054530(a0, a1, a2, a3, a4, a5, a6);
    }
}

/* JFG: keep two objects and their word at 0x68 (zero for none). */
void troop_spawn_context_set(SpawnedObject *a, u8 *b) {
    if ((D_800FEA08 = a) != NULL) {
        D_800FEA0C = a->state;
    } else {
        D_800FEA0C = NULL;
    }
    if ((D_800FEA10 = (s16 *) b) != NULL) {
        D_800FEA14 = *(s32 *) (b + 0x68);
    } else {
        D_800FEA14 = 0;
    }
}

extern u8 runlink_nameoffs_ROM_START[];
extern u8 runlink_names_ROM_START[];
void dmacopy(u32 romOffset, u32 ramAddress, s32 numBytes);

/* JFG: the name of runlink symbol `index`: read its offset from the name offset table, then up to 0x60 bytes of
 * the name (ROM reads are 8-byte aligned). Note: returns a pointer into this function's own stack buffer.
 * `offset` first carries the buffer's address for the first read (its only use), then the name's offset. */
char *func_800527F0(s32 index) {
    s32 offset;
    s32 skew;
    u8 buf[0x60];

    offset = (s32) buf;
    dmacopy((u32) (runlink_nameoffs_ROM_START + index * 4) & ~7, offset, 8);
    offset = *(s32 *) &buf[(u32) (runlink_nameoffs_ROM_START + index * 4) & 7];
    offset += (s32) runlink_names_ROM_START;
    skew = offset & 7;
    offset &= ~7;
    dmacopy(offset, (u32) buf, 0x60);
    return (char *) buf + skew;
}

/* Size: 0x20 bytes */
typedef struct ModuleEntry {
    /* 0x00 */ s32 unk0; // the module's code address (0 when not loaded)
    /* 0x04 */ s32 unk4;
    /* 0x08 */ s32 unk8;
    /* 0x0C */ s32 unkC;
    /* 0x10 */ s32 unk10;
    /* 0x14 */ u16 relocSize;
    /* 0x16 */ u16 unk16;
    /* 0x18 */ s32 initOffset; // an init entry point offset, run once on load (-1 for none)
    /* 0x1C */ s32 runOffset; // an entry point offset (-1 for none)
} ModuleEntry;
extern ModuleEntry * N64P gRunlinkModules;

/* JFG: a module relocation (8 bytes) */
typedef struct ModuleReloc {
    /* 0x00 */ s32 symbol;
    /* 0x04 */ u32 offset : 24;
    /* 0x07 */ u32 kind : 4;
    /* 0x07 */ u32 type : 4; // JFG: 3 = in the data section
} ModuleReloc;

extern u32 * N64P D_800FEAA8; // JFG: the symbol table (module << 20 | offset)

extern u8 gMusicPlayer[];
extern u8 D_800B0B50[];
extern u8 D_800FEAD4[];
void sound_volume_change(s32 behaviour);
void func_80054530();

/* JFG: the address a relocation refers to: a symbol (modules 0xFFD..0xFFF are the main segment's sections),
   an address in the module, or a jump target. Unloaded modules resolve to the trap (calls) or a dummy word. */
u32 runlink_reloc_target(s32 symbol, s32 module, ModuleReloc *reloc, u32 *insn) {
    u32 *entry;
    s32 delta;
    u32 v;
    u32 ret;

    entry = &D_800FEAA8[symbol];
    v = *entry >> 20;
    delta = 0;
    switch (reloc->type) {
        case 0:
            switch (v) {
                case 0xFFD:
                    v = 0;
                    delta = (u32) gMusicPlayer - (u32) sound_volume_change;
                    break;
                case 0xFFE:
                    v = 0;
                    delta = (u32) gMusicPlayer - (u32) sound_volume_change;
                    break;
                case 0xFFF:
                    v = 0;
                    delta = (u32) D_800B0B50 - (u32) sound_volume_change;
                    break;
            }
            if (gRunlinkModules[v].unk0 == 0) {
                if (reloc->kind == 4 || reloc->kind == 2) {
                    return (u32) func_80054530;
                }
                return (u32) D_800FEAD4;
            }
            return (*entry & 0xFFFFF) + gRunlinkModules[v].unk0 + delta;
        case 1:
            ret = gRunlinkModules[module].unk0 + reloc->symbol;
            if (reloc->kind == 2) {
                ret += *insn;
            }
            return ret;
        case 2:
            return ((*insn & 0x3FFFFFF) << 2) + gRunlinkModules[module].unk0;
        default:
            return 0;
    }
}

typedef union PatchWord {
    u32 word;
    struct {
        u32 op : 6;
        u32 target : 26;
    } j;
    struct {
        u16 hi;
        u16 lo;
    } half;
} PatchWord;

/* Applies one relocation to an instruction or word and flushes the caches (0x80052A00). */
void runlink_reloc_apply(PatchWord *insn, u32 value, u8 type) {
    u32 hi;

    switch (type) {
        case 2:
            insn->word = value;
            break;
        case 4:
            insn->j.target = value >> 2;
            break;
        case 5:
            hi = value >> 16;
            if (value & 0x8000) {
                hi++;
            }
            insn->half.lo = hi;
            break;
        case 6:
            insn->half.lo = value;
            break;
    }
    osWritebackDCache(insn, 4);
    osInvalICache(insn, 4);
}

/* JFG: apply one relocation of a module whose sections are in D_800FEAB8 (type 3 = the data section); a HI16
 * (kind 5) also applies the LO16 after it with the combined addend. Returns how many relocations it used. */
extern u32 D_800FEAB8[5]; // JFG: the section addresses of the module being relocated
#ifdef NON_MATCHING
/* NON_MATCHING (86 words, from 118, after the empty ifs on always-set values below): insn gets s1 (target: a3, spilled around the first call), so target lands in a3 and the temps shift */
s32 func_80052AB8(ModuleReloc *reloc, s32 module) {
    PatchWord *insn;
    u32 kind;
    u32 target;
    PatchWord *lo;
    s32 symModule;
    s32 addend;
    s32 type;
    s32 loHalf;

    type = reloc->type;
    kind = reloc->kind;
    if (reloc->type == 3) {
        insn = (PatchWord *) (D_800FEAB8[2] + reloc->offset);
        reloc->type = 0;
    } else {
        insn = (PatchWord *) (D_800FEAB8[1] + reloc->offset);
    }
    target = runlink_reloc_target(reloc->symbol, module, reloc, (u32 *) insn);
    if (kind == 5) {
        symModule = D_800FEAA8[reloc->symbol] >> 20;
        if (symModule >= 0xFFC) {
            symModule = 0;
            if (insn) {}
        }
        if (reloc->type == 0 && gRunlinkModules[symModule].unk0 == 0) {
            target = (u32) D_800FEAD4;
            if (target) {}
        }
        lo = (PatchWord *) (reloc[1].offset + D_800FEAB8[1]);
        loHalf = lo->half.lo;
        addend = insn->half.lo;
        if (loHalf & 0x8000) {
            loHalf |= 0xFFFF0000;
            if (addend) {}
        }
        addend = (addend << 16) + loHalf;
        if (addend != (s32) D_800FEAD4) {
            target += addend;
        }
        runlink_reloc_apply(insn, target, 5);
        runlink_reloc_apply(lo, target, 6);
        if (type) {}
        reloc->type = type;
        return 2;
    }
    if (kind == 6) {
        symModule = D_800FEAA8[reloc->symbol] >> 20;
        if (symModule >= 0xFFC) {
            symModule = 0;
        }
        if (reloc->type == 0 && gRunlinkModules[symModule].unk0 == 0) {
            target = (u32) D_800FEAD4;
        }
        runlink_reloc_apply(insn, target + insn->half.lo, 6);
        reloc->type = type;
        return 1;
    }
    runlink_reloc_apply(insn, target, kind);
    reloc->type = type;
    return 1;
}
#else
INCLUDE_ASM("asm/nonmatchings/51AD0", func_80052AB8);
#endif

typedef struct ModuleSlot {
    /* 0x00 */ s32 unk0;
    /* 0x04 */ s32 module;
} ModuleSlot;
extern ModuleSlot D_800FEAD8[16];
extern s32 gNumRunlinkModules;  // JFG: the number of modules
extern ModuleReloc * N64P D_800FEAA4; // JFG: the main segment's relocations
extern u32 D_800FEAB0;          // JFG: their number
extern s32 gForcedColourTag2;   // JFG: the module being allocated (-1 for none)
void mempool_free(void *data);
s32 mempool_free_timer_get(void);
void mempool_free_timer(s32 state);
s32 func_80052AB8(ModuleReloc *reloc, s32 module);

/* JFG: load a module (unless loaded or in a slot): allocate its code, data and bss, copy them from ROM (clearing
   the bss), apply its relocations (the extra ones from a temporary buffer first), the loaded modules' relocations
   into it, then run its init entry point. Returns FALSE when it is in a slot or out of memory. */
s32 runlink_module_install(s32 module) {
    ModuleEntry *entry = &gRunlinkModules[module];
    ModuleSlot *slot;
    ModuleReloc *reloc;
    ModuleReloc *extra;
    u32 *p;
    s32 i;
    s32 n;
    s32 timer;
    s32 symModule;

    slot = D_800FEAD8;
    extra = NULL;
    n = 16;
    if (entry->unk0 != 0) {
        return TRUE;
    }
    while (n--) {
        if (module == slot->module) {
            return FALSE;
        }
        slot++;
    }
    gForcedColourTag2 = module;
    entry->unk0 = (s32) mempool_alloc_safe(entry->unk8 + entry->unkC + entry->unk10 + entry->relocSize, 0x7F7F7FFF);
    gForcedColourTag2 = -1;
    if (entry->unk0 == 0) {
        return FALSE;
    }
    if (entry->unk16) {
        extra = mempool_alloc_safe(entry->unk16, 0x7F7F7FFF);
        if (extra == NULL) {
            mempool_free((void *) entry->unk0);
            return FALSE;
        }
        dmacopy(entry->unk4 + entry->unk8 + entry->unkC + entry->relocSize, (u32) extra, entry->unk16);
    }
    D_800FEAB8[1] = entry->unk0;
    D_800FEAB8[2] = D_800FEAB8[1] + entry->unk8;
    D_800FEAB8[3] = D_800FEAB8[2] + entry->unkC;
    D_800FEAB8[4] = D_800FEAB8[3] + entry->unk10;
    if (entry->unk10 == 0) {
        dmacopy(entry->unk4, entry->unk0, entry->unk8 + entry->unkC + entry->relocSize);
    } else {
        dmacopy(entry->unk4, entry->unk0, entry->unk8 + entry->unkC);
        p = (u32 *) D_800FEAB8[3];
        n = (u32) entry->unk10 >> 2;
        while (n--) {
            *p++ = 0;
        }
        dmacopy(entry->unk4 + entry->unk8 + entry->unkC, D_800FEAB8[4], entry->relocSize);
    }
    osInvalICache((void *) entry->unk0, entry->unk8);
    if (extra != NULL) {
        timer = mempool_free_timer_get();
        reloc = extra;
        n = (u32) entry->unk16 >> 3;
        while (n-- > 0) {
            if (func_80052AB8(reloc, module) == 2) {
                n--;
                reloc++;
            }
            reloc++;
        }
        mempool_free_timer(0);
        mempool_free(extra);
        mempool_free_timer(timer);
    }
    reloc = (ModuleReloc *) D_800FEAB8[4];
    n = (u32) entry->relocSize >> 3;
    while (n-- > 0) {
        if (func_80052AB8(reloc, module) == 2) {
            n--;
            reloc++;
        }
        reloc++;
    }
    entry = gRunlinkModules;
    for (i = 0; i < gNumRunlinkModules; i++, entry++) {
        if (entry->unk0 != 0 && i != module) {
            if (i == 0) {
                D_800FEAB8[1] = (u32) sound_volume_change;
                D_800FEAB8[2] = (u32) gMusicPlayer;
                D_800FEAB8[3] = (u32) D_800B0B50;
                D_800FEAB8[4] = (u32) D_800FEAA4;
                reloc = D_800FEAA4;
                n = D_800FEAB0;
            } else {
                D_800FEAB8[1] = entry->unk0;
                D_800FEAB8[2] = D_800FEAB8[1] + entry->unk8;
                D_800FEAB8[3] = D_800FEAB8[2] + entry->unkC;
                D_800FEAB8[4] = D_800FEAB8[3] + entry->unk10;
                reloc = (ModuleReloc *) D_800FEAB8[4];
                n = (u32) entry->relocSize >> 3;
            }
            while (n-- > 0) {
                symModule = D_800FEAA8[reloc->symbol] >> 20;
                if (symModule >= 0xFFC) {
                    symModule = 0;
                }
                if (symModule == module && (reloc->type == 0 || reloc->type == 3)) {
                    if (func_80052AB8(reloc, i) == 2) {
                        n--;
                        reloc++;
                    }
                }
                reloc++;
            }
        }
    }
    entry = &gRunlinkModules[module];
    if (entry->initOffset != -1) {
        ((void (*)(void))(entry->unk0 + entry->initOffset))();
    }
    return TRUE;
}

extern s32 gNumRunlinkModules; // JFG: the number of modules
extern ModuleReloc * N64P D_800FEAA4; // JFG: the main segment's relocations
extern u32 D_800FEAB0;          // JFG: their number
extern u32 D_800FEAB8[5];       // JFG: the section addresses of the module being searched
extern u8 gMusicPlayer[];
extern u8 gMusicSequenceData[];
void sound_volume_change(s32 behaviour);
void func_80054530();

/* JFG: if a word still points at the module trap, find the relocation that wrote it and apply it again (TRUE if found). */
s32 runlink_load_target_module(u32 *addr) {
    ModuleEntry *module;
    ModuleReloc *reloc;
    s32 i;
    u32 n;
    s32 section;
    s32 symModule;

    if ((u32) func_80054530 != *addr) {
        return FALSE;
    }
    module = gRunlinkModules;
    for (i = 0; i < gNumRunlinkModules; i++, module++) {
        if (module->unk0 != 0) {
            if (i == 0) {
                D_800FEAB8[1] = (u32) sound_volume_change;
                D_800FEAB8[2] = (u32) gMusicPlayer;
                D_800FEAB8[3] = (u32) gMusicSequenceData;
                D_800FEAB8[4] = (u32) D_800FEAA4;
                reloc = D_800FEAA4;
                n = D_800FEAB0;
            } else {
                D_800FEAB8[1] = module->unk0;
                D_800FEAB8[2] = D_800FEAB8[1] + module->unk8;
                D_800FEAB8[3] = D_800FEAB8[2] + module->unkC;
                D_800FEAB8[4] = D_800FEAB8[3] + module->unk10;
                reloc = (ModuleReloc *) D_800FEAB8[4];
                n = (u32) module->relocSize >> 3;
            }
            while (n--) {
                section = reloc->type == 3 ? 2 : 1;
                if ((u32) addr == D_800FEAB8[section] + reloc->offset) {
                    symModule = D_800FEAA8[reloc->symbol] >> 20;
                    if (symModule >= 0xFFC) {
                        symModule = 0;
                    }
                    runlink_module_install(symModule);
                    return TRUE;
                }
                reloc++;
            }
        }
    }
    return FALSE;
}

extern ModuleSlot D_800FEAD8[16];
extern s32 gNumRunlinkModules; // JFG: the number of modules
void runlink_module_load_from_slot(s32 module);
void runlink_module_unload(s32 module);
void mempool_free(void *data);

/* Returns a module's load address (0 when not loaded) (0x80053370). */
s32 runlink_module_loaded(s32 index) {
    return gRunlinkModules[index].unk0;
}

/* JFG: run a module's entry point, first loading it if it is in a slot. */
void runlink_module_run(s32 module) {
    ModuleEntry *entry = &gRunlinkModules[module];
    ModuleSlot *slot;
    s32 i;

    if (entry->runOffset != -1) {
        if (entry->unk0 == 0) {
            slot = D_800FEAD8;
            i = 15;
            do {
                if (module == slot->module) {
                    runlink_module_load_from_slot(module);
                    break;
                }
                slot++;
            } while (i--);
        }
        if (entry->unk0 != 0) {
            ((void (*)(void))(entry->unk0 + entry->runOffset))();
        }
    }
}

typedef struct UnloadTimer {
    u16 timer : 10;
    u16 unk : 6;
} UnloadTimer;
extern UnloadTimer * N64P D_800FEB58;
extern s32 D_800A38F0; // JFG: set while a module is unloaded into a slot

/* JFG: free a module (its code, or its slot's buffer) and point every loaded module's and the main segment's
   references to it back at the trap. */
void runlink_module_release(s32 module) {
    ModuleEntry *entry = &gRunlinkModules[module];
    ModuleSlot *slot;
    ModuleReloc *reloc;
    u32 n;
    s32 i;
    s32 found;
    s32 code;
    s32 symModule;
    u32 addr;
    s32 type;
    u32 target;

    if (D_800A38F0 == 0) {
        runlink_module_run(module);
    }
    found = FALSE;
    code = entry->unk0;
    n = 15;
    if (entry->unk0 == 0) {
        slot = D_800FEAD8;
        do {
            if (module == slot->module) {
                found = TRUE;
                break;
            }
            slot++;
        } while (n--);
        if (found) {
            mempool_free((void *) (slot->unk0 + entry->unk8));
            slot->module = 0xFFB;
        }
    } else {
        mempool_free((void *) code);
        entry->unk0 = 0;
        D_800FEB58[module].timer = 0;
        D_800FEB58[module].unk = 0;
        entry = gRunlinkModules;
        for (i = 0; i < gNumRunlinkModules; i++, entry++) {
            code = entry->unk0;
            if (code != 0 && i != module) {
                if (i == 0) {
                    D_800FEAB8[1] = (u32) sound_volume_change;
                    D_800FEAB8[2] = (u32) gMusicPlayer;
                    D_800FEAB8[3] = (u32) D_800B0B50;
                    D_800FEAB8[4] = (u32) D_800FEAA4;
                    reloc = D_800FEAA4;
                    n = D_800FEAB0;
                } else {
                    D_800FEAB8[1] = code;
                    D_800FEAB8[2] = D_800FEAB8[1] + entry->unk8;
                    D_800FEAB8[3] = D_800FEAB8[2] + entry->unkC;
                    D_800FEAB8[4] = D_800FEAB8[3] + entry->unk10;
                    reloc = (ModuleReloc *) D_800FEAB8[4];
                    n = (u32) entry->relocSize >> 3;
                }
                while (n--) {
                    type = reloc->type;
                    symModule = D_800FEAA8[reloc->symbol] >> 20;
                    if (symModule >= 0xFFC) {
                        symModule = 0;
                    }
                    if (symModule == module) {
                        if (reloc->type == 3) {
                            addr = D_800FEAB8[2] + reloc->offset;
                            reloc->type = 0;
                        } else {
                            addr = D_800FEAB8[1] + reloc->offset;
                        }
                        target = reloc->kind == 4 ? (u32) func_80054530 : 0;
                        runlink_reloc_apply((PatchWord *) addr, target, reloc->kind);
                    }
                    reloc->type = type;
                    reloc++;
                }
            }
        }
    }
}

/* JFG: unload a module: free its code (or its slot's buffer) and point the main segment's references to it back at the trap. */
void runlink_module_unload(s32 module) {
    ModuleEntry *entry = &gRunlinkModules[module];
    ModuleSlot *slot;
    ModuleReloc *reloc;
    u32 target;
    u32 i;
    s32 found;
    s32 code;
    s32 symModule;
    u32 addr;
    s32 type;

    runlink_module_run(module);
    found = FALSE;
    code = entry->unk0;
    if (entry->unk0 == 0) {
        slot = D_800FEAD8;
        i = 15;
        do {
            if (module == slot->module) {
                found = TRUE;
                break;
            }
            slot++;
        } while (i--);
        if (found) {
            mempool_free((void *) (slot->unk0 + entry->unk8));
            slot->module = 0xFFB;
        }
    } else {
        mempool_free((void *) code);
        entry->unk0 = 0;
        D_800FEB58[module].timer = 0;
        D_800FEB58[module].unk = 0;
        reloc = D_800FEAA4;
        i = D_800FEAB0;
        while (i--) {
            type = reloc->type;
            symModule = D_800FEAA8[reloc->symbol] >> 20;
            if (symModule >= 0xFFC) {
                symModule = 0;
            }
            if (symModule == module) {
                if (reloc->type == 3) {
                    addr = (u32) gMusicPlayer + reloc->offset;
                    reloc->type = 0;
                } else {
                    addr = reloc->offset + (u32) sound_volume_change;
                }
                target = reloc->kind == 4 ? (u32) func_80054530 : 0;
                runlink_reloc_apply((PatchWord *) addr, target, reloc->kind);
            }
            reloc->type = type;
            reloc++;
        }
    }
}

/* JFG: unload every module (but 0), then free every used slot's buffer.
   (`i = 15; do {` on one line: IDO schedules by source line.) */
void runlink_unload_all(void) {
    s32 i;
    ModuleSlot *slot = D_800FEAD8;

    for (i = gNumRunlinkModules - 1; i > 0; i--) {
        runlink_module_unload(i);
    }
    i = 15; do {
        if (slot->module != 0xFFB) {
            mempool_free((void *) (gRunlinkModules[slot->module].unk8 + slot->unk0));
            slot->module = 0xFFB;
        }
        slot++;
    } while (i--);
}

extern u8 runlink_main_imports_ROM_START[], runlink_main_imports_ROM_END[];
extern u8 runlink_symtab_ROM_START[], runlink_symtab_ROM_END[];
extern u8 runlink_modtab_ROM_START[], runlink_modtab_ROM_END[];
extern u8 runlink_modules_ROM_START[];
extern u8 runlink_nameoffs_ROM_START[], runlink_nameoffs_ROM_END[];
extern s32 D_800A38F4;
extern s32 D_800A38F8;
extern u8 main_TEXT_END[], main_DATA_START[], main_RODATA_END[], main_BSS_START[], main_BSS_END[];
void *mempool_alloc_safe(s32 size, u32 colourTag);
void dmacopy(u32 romOffset, u32 ramAddress, s32 numBytes);

#define MODTAB_SIZE ((u32) (runlink_modtab_ROM_END - runlink_modtab_ROM_START))
#define SYMTAB_SIZE ((u32) (runlink_symtab_ROM_END - runlink_symtab_ROM_START))
#define IMPORTS_SIZE ((u32) (runlink_main_imports_ROM_END - runlink_main_imports_ROM_START))

/* JFG: set up the runlink: load the module table (entry 0 is the main segment), the symbol table and the main
   segment's relocations from ROM, empty the slots and the unload timers, and make the module ROM offsets
   absolute. */
void module_system_init(void) {
    ModuleEntry *entry;
    s32 i;

    D_800A38F8 = runlink_nameoffs_ROM_END - runlink_nameoffs_ROM_START;
    gRunlinkModules = mempool_alloc_safe(MODTAB_SIZE + sizeof(ModuleEntry), -1);
    dmacopy((u32) runlink_modtab_ROM_START, (u32) &gRunlinkModules[1], MODTAB_SIZE);
    D_800FEAA8 = mempool_alloc_safe(SYMTAB_SIZE, -1);
    dmacopy((u32) runlink_symtab_ROM_START, (u32) D_800FEAA8, SYMTAB_SIZE);
    D_800FEAA4 = mempool_alloc_safe(IMPORTS_SIZE, -1);
    dmacopy((u32) runlink_main_imports_ROM_START, (u32) D_800FEAA4, IMPORTS_SIZE);
    D_800FEAB0 = *(u32 *) D_800FEAA4;
    D_800FEAA4 = (ModuleReloc *) ((u32 *) D_800FEAA4 + 1);
    gNumRunlinkModules = (MODTAB_SIZE >> 5) + 1;
    i = 16;
    while (i--) {
        D_800FEAD8[i].module = 0xFFB;
    }
    D_800FEB58 = mempool_alloc_safe(gNumRunlinkModules * 2, -1);
    bzero(D_800FEB58, gNumRunlinkModules * 2);
    gRunlinkModules->unk0 = (s32) sound_volume_change;
    gRunlinkModules->unk4 = 0;
    gRunlinkModules->unk8 = (u32) main_TEXT_END - (u32) sound_volume_change;
    gRunlinkModules->unkC = main_RODATA_END - main_DATA_START;
    gRunlinkModules->unk10 = main_BSS_END - main_BSS_START;
    gRunlinkModules->relocSize = D_800FEAB0 * 8;
    gRunlinkModules->unk16 = 0;
    i = gNumRunlinkModules - 1;
    entry = &gRunlinkModules[1];
    while (i--) {
        entry->unk4 = (u32) runlink_modules_ROM_START + entry->unk4;
        entry++;
    }
    D_800A38F4 = 0;
}

s32 mempool_free_timer_get(void);
void runlink_module_release(s32 module);
void mempool_free_timer(s32 state);
void *mempool_alloc_fixed(s32 size, u8 *address, u32 colourTag);
extern s32 D_800A38F0; // JFG: set while a module is unloaded into a slot

/* JFG: move a loaded module into the first free slot: unload it there with the free timer off, then re-reserve its memory. */
void runlink_module_move_to_slot(s32 module) {
    ModuleEntry *entry = &gRunlinkModules[module];
    ModuleSlot *slot = D_800FEAD8;
    s32 i;
    s32 timer;

    if (entry->unk0 != 0) {
        i = 15;
        do {
            if (slot->module == 0xFFB) {
                timer = mempool_free_timer_get();
                slot->unk0 = entry->unk0;
                slot->module = module;
                mempool_free_timer(0);
                D_800A38F0 = 1;
                runlink_module_release(module);
                D_800A38F0 = 0;
                mempool_free_timer(timer);
                mempool_alloc_fixed(entry->unkC + entry->unk10 + entry->relocSize, (u8 *) (slot->unk0 + entry->unk8),
                                    0x7F7F7FFF);
                return;
            }
            slot++;
        } while (i--);
    }
}

extern u32 D_800FEAB8[5];
s32 func_80052AB8(ModuleReloc *reloc, s32 module);

/* JFG: load a module back from its slot: free the slot's copy, reserve the code at the same address, copy the code
   from ROM, apply its own relocations (the extra ones only inside the code) and every loaded module's relocations
   into it, then free the slot. */
void runlink_module_load_from_slot(s32 module) {
    ModuleEntry *entry = &gRunlinkModules[module];
    UNUSED s32 pad;
    ModuleSlot *slot;
    ModuleReloc *reloc;
    ModuleReloc *extra;
    s32 found;
    s32 i;
    s32 n;
    s32 timer;
    s32 timer2;
    s32 symModule;

    slot = D_800FEAD8;
    found = FALSE;
    extra = NULL;
    n = 15;
    do {
        if (module == slot->module) {
            found = TRUE;
            break;
        }
        slot++;
    } while (n--);
    if (!found) {
        return;
    }
    timer = mempool_free_timer_get();
    mempool_free_timer(0);
    mempool_free((void *) (slot->unk0 + entry->unk8));
    mempool_free_timer(timer);
    entry->unk0 = (s32) mempool_alloc_fixed(entry->unk8 + entry->unkC + entry->unk10 + entry->relocSize,
                                            (u8 *) slot->unk0, 0x7F7F7FFF);
    if (entry->unk0 == 0) {
        return;
    }
    if (entry->unk16) {
        extra = mempool_alloc_safe(entry->unk16, 0x7F7F7FFF);
        if (extra == NULL) {
            mempool_free((void *) entry->unk0);
            return;
        }
        dmacopy(entry->unk4 + entry->unk8 + entry->unkC + entry->relocSize, (u32) extra, entry->unk16);
    }
    D_800FEAB8[1] = entry->unk0;
    D_800FEAB8[2] = D_800FEAB8[1] + entry->unk8;
    D_800FEAB8[3] = D_800FEAB8[2] + entry->unkC;
    D_800FEAB8[4] = D_800FEAB8[3] + entry->unk10;
    dmacopy(entry->unk4, entry->unk0, entry->unk8);
    if (extra != NULL) {
        timer2 = mempool_free_timer_get();
        reloc = extra;
        n = (u32) entry->unk16 >> 3;
        while (n-- > 0) {
            if (reloc->offset < (u32) entry->unk8) {
                if (func_80052AB8(reloc, module) == 2) {
                    n--;
                    reloc++;
                }
            }
            reloc++;
        }
        mempool_free_timer(0);
        mempool_free(extra);
        mempool_free_timer(timer2);
    }
    reloc = (ModuleReloc *) D_800FEAB8[4];
    n = (u32) entry->relocSize >> 3;
    while (n-- > 0) {
        if (reloc->offset < (u32) entry->unk8) {
            if (func_80052AB8(reloc, module) == 2) {
                n--;
                reloc++;
            }
        }
        reloc++;
    }
    entry = gRunlinkModules;
    for (i = 0; i < gNumRunlinkModules; i++, entry++) {
        if (entry->unk0 != 0 && i != module) {
            if (i == 0) {
                D_800FEAB8[1] = (u32) sound_volume_change;
                D_800FEAB8[2] = (u32) gMusicPlayer;
                D_800FEAB8[3] = (u32) D_800B0B50;
                D_800FEAB8[4] = (u32) D_800FEAA4;
                reloc = D_800FEAA4;
                n = D_800FEAB0;
            } else {
                D_800FEAB8[1] = entry->unk0;
                D_800FEAB8[2] = D_800FEAB8[1] + entry->unk8;
                D_800FEAB8[3] = D_800FEAB8[2] + entry->unkC;
                D_800FEAB8[4] = D_800FEAB8[3] + entry->unk10;
                reloc = (ModuleReloc *) D_800FEAB8[4];
                n = (u32) entry->relocSize >> 3;
            }
            while (n-- > 0) {
                symModule = D_800FEAA8[reloc->symbol] >> 20;
                if (symModule >= 0xFFC) {
                    symModule = 0;
                }
                if (symModule == module && (reloc->type == 0 || reloc->type == 3)) {
                    if (func_80052AB8(reloc, i) == 2) {
                        n--;
                        reloc++;
                    }
                }
                reloc++;
            }
        }
    }
    slot->module = 0xFFB;
}

/* JFG: unload the module of every used slot (0xFFB = free). */
void runlink_slots_unload_all(void) {
    ModuleSlot *slot = D_800FEAD8;
    s32 i = 15;

    do {
        if (slot->module != 0xFFB) {
            runlink_module_load_from_slot((u32) slot->module); // the cast loads it into v0
        }
        slot++;
    } while (i--);
}

/* JFG: set the frames before a module is unloaded (10 bits) and its other 6-bit count (0x800541B0). */
void runlink_unload_timer_set(s32 index, u16 timer, u8 value) {
    D_800FEB58[index].timer = timer;
    D_800FEB58[index].unk = value;
}

extern s32 D_800A38FC; // JFG: nonzero while the unload timers run
void runlink_module_release(s32 module);

/* JFG: decrement every module's unload timer and unload the module when it reaches zero (0x80054204). */
void runlink_unload_timers_update(void) {
    s32 i = gNumRunlinkModules;
    UnloadTimer *t;

    if (D_800A38FC != 0) {
        while (i--) {
            t = &D_800FEB58[i];
            if (t->unk != 0) {
                t->unk--;
            }
            if (t->timer != 0) {
                if (--t->timer == 0) {
                    runlink_module_release(i);
                }
            }
        }
    }
}

/* JFG: unload the modules with a running timer and no other count right now. */
void runlink_unload_idle(void) {
    s32 i = gNumRunlinkModules;
    UnloadTimer *t;

    while (i--) {
        t = &D_800FEB58[i];
        if (t->timer != 0 && t->unk == 0) {
            runlink_module_release(i);
            t->timer = 0;
            t->unk = 0;
        }
    }
}

extern s32 D_800A38F4; // JFG: set when the addresses are not to be resolved
extern s32 D_800A38F8; // JFG: the number of symbols
extern char D_800AD140[];
char *func_800527F0(s32 index);

/* JFG: a runlink symbol table entry: its module and its offset in the module */
typedef struct RunlinkSymbol {
    u32 module : 12;
    u32 offset : 20;
} RunlinkSymbol;

/* JFG: the module and offset of an address (TRUE if it is in a loaded module), and the name of the nearest symbol below it. */
s32 runlink_symbol_nearest(u32 address, s32 *module, s32 *offset, char **name) {
    RunlinkSymbol *sym = (RunlinkSymbol *) D_800FEAA8;
    u32 best = 0;
    s32 n;
    ModuleEntry *m;
    u32 off;
    s32 bestIndex;

    *module = 0;
    *offset = 0;
    if (name != NULL) {
        *name = D_800AD140;
    }
    if (D_800A38F4) {
        *offset = address - 0x80000450;
        return TRUE;
    }
    if (name != NULL) {
        n = D_800A38F8;
        while (n--) {
            m = &gRunlinkModules[sym->module];
            if ((u32) m->unk0 != 0) {
                off = sym->offset;
                if ((u32) m->unk8 >= off && address >= m->unk0 + off && best < m->unk0 + off) {
                    best = m->unk0 + off;
                    bestIndex = sym - (RunlinkSymbol *) D_800FEAA8;
                }
            }
            sym++;
        }
        if (best != 0) {
            *name = func_800527F0(bestIndex);
        }
    }
    n = gNumRunlinkModules;
    m = gRunlinkModules;
    while (n--) {
        if (address >= (u32) m->unk0 && (u32) (m->unk0 + m->unk8) >= address) {
            *module = m - gRunlinkModules;
            *offset = address - m->unk0;
            return TRUE;
        }
        m++;
    }
    return FALSE;
}
