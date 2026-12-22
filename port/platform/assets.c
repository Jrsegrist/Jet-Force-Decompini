/* The load layer: the game's assets into host byte order, by record type.
 *
 * The ROM's assets (asset_loading.c: a count, then count + 1 offsets from the
 * table's end) are big-endian records.  The game reads them straight from a
 * PI DMA (asset_table_load, asset_load) or after inflating them (gzip_inflate),
 * and its C reads each field at its declared width.  So every asset has a
 * schema here, written from the C that reads it (the struct each comment
 * names): a walker that lays the asset's fields out over a per-byte map (the
 * width of the field starting at each byte; 1 for bytes), reading the
 * big-endian original to follow counts and offsets.  A DMA then swaps every
 * field that lies wholly inside the bytes it copied, wherever they land, so
 * partial loads (asset_load of one record) come out the same as whole ones.
 * Compressed assets are left as bytes on the DMA; when the game inflates them
 * the output is swapped by the asset's inflated schema (the asset is found from
 * the DMA that brought the compressed bytes).
 *
 * The maps are built from the user's ROM at run time; nothing ROM-derived is
 * in the program.  Assets with no schema are left as they are and listed once
 * (the run's "asset" lines), with the fields a schema leaves untyped.
 *
 * The approach is the Blast Corps port's load layer (src/load/schemas.h,
 * swap.c; github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the
 * same author): per-block byte maps and leaf lists from the reading code. */
#include "plat.h"

extern const u32 port_assets_lut, port_assets_base; /* __ASSETS_LUT_START, __ASSETS_LUT_END (ROM) */

/* ---- ROM access --------------------------------------------------------- */

static u32 rom_be32(u32 off) {
    const u8 *p = host_opts.rom + off;
    return off + 4 <= host_opts.rom_size ? ((u32) p[0] << 24) | ((u32) p[1] << 16) | ((u32) p[2] << 8) | p[3] : 0;
}

static u32 asset_count(void) {
    return port_assets_base ? rom_be32(port_assets_lut) : 0;
}

/* ROM offset of asset k (k <= count + 1 gives the end) */
static u32 asset_start(u32 k) {
    return port_assets_base + rom_be32(port_assets_lut + 4 * (k + 1));
}

static u32 asset_len(u32 k) {
    u32 a = asset_start(k), b = asset_start(k + 1);
    return b > a ? b - a : 0;
}

/* word i of asset k, big-endian, from the ROM */
static u32 asset_be32(u32 k, u32 off) {
    return off + 4 <= asset_len(k) ? rom_be32(asset_start(k) + off) : 0;
}

/* the asset holding ROM offset off (-1: none) */
static s32 asset_of(u32 off) {
    u32 n = asset_count(), lo = 0, hi, mid;
    if (n == 0 || off < asset_start(0) || off >= asset_start(n)) return -1;
    hi = n;
    /* the last asset starting at or before off (an empty asset shares the next one's start) */
    while (hi - lo > 1) {
        mid = (lo + hi) / 2;
        if (asset_start(mid) <= off) lo = mid;
        else hi = mid;
    }
    return (s32) lo;
}

static void swap_bytes(u8 *p, u32 w) {
    u32 i;
    for (i = 0; i < w / 2; i++) {
        u8 t = p[i];
        p[i] = p[w - 1 - i];
        p[w - 1 - i] = t;
    }
}

/* ---- the field map --------------------------------------------------------
 * map[i]: 1, 2, 4 or 8 for a field starting at i; 0x80 inside one; 0 untyped */

#define F_IN 0x80

typedef struct {
    const u8 *be; /* the big-endian bytes the walker reads */
    u32 len;
    u8 *map;
    u32 index;    /* the asset */
    u32 item;     /* inflated: the compressed item's offset in its asset */
    u32 conflicts;
    u32 first_conflict;
} Walk;

static u32 w_be32(Walk *w, u32 off) {
    const u8 *p = w->be + off;
    return off + 4 <= w->len ? ((u32) p[0] << 24) | ((u32) p[1] << 16) | ((u32) p[2] << 8) | p[3] : 0;
}

static u32 w_be16(Walk *w, u32 off) {
    const u8 *p = w->be + off;
    return off + 2 <= w->len ? ((u32) p[0] << 8) | p[1] : 0;
}

/* one field of width n at off (laid out once; a different width there is a conflict) */
static void f(Walk *w, u32 off, u32 n) {
    u32 k;
    if (off + n > w->len || off + n < off) return;
    if (w->map[off] == n) return;
    for (k = 0; k < n; k++)
        if (w->map[off + k] != 0) {
            if (w->conflicts++ == 0) w->first_conflict = off;
            return;
        }
    w->map[off] = (u8) n;
    for (k = 1; k < n; k++) w->map[off + k] = F_IN;
}

/* fields in a row from off: one digit per field (1, 2, 4, 8), spaces ignored, 'x' an untyped byte */
static u32 leaves(Walk *w, u32 off, const char *s) {
    for (; *s; s++) {
        if (*s == ' ') continue;
        if (*s != 'x') f(w, off, (u32) (*s - '0'));
        off += *s == 'x' ? 1 : (u32) (*s - '0');
    }
    return off;
}

static void arr(Walk *w, u32 lo, u32 hi, u32 n) {
    for (; lo + n <= hi && lo + n <= w->len; lo += n) f(w, lo, n);
}

static void recs(Walk *w, u32 lo, u32 hi, u32 stride, const char *s) {
    for (; lo + stride <= hi && lo + stride <= w->len; lo += stride) leaves(w, lo, s);
}

static void fill_bytes(Walk *w, u32 lo, u32 hi);

/* ---- schemas ------------------------------------------------------------- */

/* whole asset of words (offset tables: `s32 *table = asset_table_load(k)`) */
static void s_words(Walk *w) {
    arr(w, 0, w->len, 4);
}
/* whole asset of halfwords */
static void s_halves(Walk *w) {
    arr(w, 0, w->len, 2);
}
/* bytes the code reads bytewise (text, byte tables) */
static void s_bytes(Walk *w) {
    arr(w, 0, w->len, 1);
}

/* records of asset `rec` at the offsets in word table `tab` (-1 ended, each running to the next) */
static void table_records(Walk *w, u32 tab, void (*one)(Walk *w, u32 lo, u32 hi)) {
    u32 i, n = asset_len(tab) / 4;
    for (i = 0; i + 1 < n; i++) {
        u32 a = asset_be32(tab, 4 * i), b = asset_be32(tab, 4 * (i + 1));
        if (a == 0xFFFFFFFFu) break;
        if (b == 0xFFFFFFFFu || b < a) b = w->len;
        one(w, a, b);
    }
}

/* 0x36: particle descriptors (5DA60.c GenDesc, LineSegDesc; m026 M026Descriptor): s32 flags; the kind and
 * movement nibbles and a byte (IDO bit-fields in the word at 4: bytes here, see docs/port.md); s16 texture;
 * s16 x3; u8 x2; s16 x2; f32 scale; u8 x8 (colours); u32 colour list (set at load); u16 colour cycle; u8 x2 */
static void desc_one(Walk *w, u32 lo, u32 hi) {
    u32 end = leaves(w, lo, "4 11 2 222 11 22 4 11111111 4 2 11");
    if (hi > end) arr(w, end, hi, 4); /* past 0x28: none so far (listed as untyped if not words) */
}
static void s_particle_descs(Walk *w) {
    table_records(w, 0x35, desc_one);
}

/* 0x38: particle behaviours, 0xA0 each (5DA60.c ParticleBehaviour, GenBehaviour; m026 M026Behaviour) */
static void behav_one(Walk *w, u32 lo, u32 hi) {
    (void) hi;
    /* flags; emitter position; source distance; source rotation and its velocities/period (s16 x7, the one
     * at 0x20 not read by any C yet: assumed s16); emission direction; its period and velocities; velocity
     * modifier; speed; spawn interval, burst count; rotation, rotation velocity; scale, scale velocity,
     * movement parameter, randomisation flags, source distance range; direction ranges (s16 x6); speed and
     * velocity ranges; rotation ranges (s16 x6); scale ranges, movement range; colour range (u8 x3);
     * the colour loop (a misc asset index, a pointer after loading) */
    leaves(w, lo, "4 444 4 2222222 222 2222 444 4 22 222222 44444 222222 4444 222222 444 111x 4");
}
static void s_particle_behavs(Walk *w) {
    table_records(w, 0x37, behav_one);
}

static void entry_one(Walk *w, u32 p, u32 size, u32 type);

/* 0x40: explosions (m033 M033Explosion; 291B0.c LevelObjectEntry_LightObj, read by obj_init_light_object and
 * obj_explosion_update): each record is a level object entry that m033 makes type 0x4B, 0x58 bytes, so its
 * fields are that type's behaviour's view (the zone's size, value and time, the light, corona and camera shake
 * values, the end time, the counts at 0x30-0x32), with the eight offsets at 0x0C-0x2B (m033 relocates them).
 * Five of them lead to arrays: the particle triggers' start and end times (s16 each, 0x30 of them), the
 * repeated spawns' end times (s16) and start times and intervals (u8; 0x31 of them); two to entries spawned
 * from the record: 0x31 entries of type 0x73 (0x22 bytes, ExplosionSpawn) and 0x32 of type 0x80 (0x1C bytes,
 * ExplosionEvent, with its s16 time at 0x0A).  m033 writes those types and sizes into the headers.  An array
 * or a group of entries that would run past its record (the next record's start) is skipped, not clipped, and
 * counted in the report line. */
static u32 g_explSkipped;

/* the start of the array at the record's offset word `at` if `len` bytes from there fit in lo..hi, else 0
 * (counted as skipped) */
static u32 expl_span(Walk *w, u32 lo, u32 hi, u32 at, u32 len) {
    u32 off = w_be32(w, lo + at);
    if (len == 0) return 0; /* (an empty array: nothing to type) */
    if (off >= hi - lo || len > hi - lo - off) {
        g_explSkipped++;
        return 0;
    }
    return lo + off;
}

static void expl_one(Walk *w, u32 lo, u32 hi) {
    u32 nt, ns, ne, i, p;
    if (lo + 0x58 > hi) {
        f(w, lo, 2);
        arr(w, lo + 0x0C, lo + 0x2C, 4);
        return;
    }
    entry_one(w, lo, 0x58, 0x4B);
    arr(w, lo + 0x0C, lo + 0x2C, 4);
    nt = w->be[lo + 0x30];
    ns = w->be[lo + 0x31];
    ne = w->be[lo + 0x32];
    if ((p = expl_span(w, lo, hi, 0x10, 2 * nt)) != 0) arr(w, p, p + 2 * nt, 2);
    if ((p = expl_span(w, lo, hi, 0x14, 2 * nt)) != 0) arr(w, p, p + 2 * nt, 2);
    if ((p = expl_span(w, lo, hi, 0x1C, 2 * ns)) != 0) arr(w, p, p + 2 * ns, 2);
    if ((p = expl_span(w, lo, hi, 0x20, ns)) != 0) arr(w, p, p + ns, 1);
    if ((p = expl_span(w, lo, hi, 0x24, ns)) != 0) arr(w, p, p + ns, 1);
    if ((p = expl_span(w, lo, hi, 0x18, 0x22 * ns)) != 0)
        for (i = 0; i < ns; i++) entry_one(w, p + 0x22 * i, 0x22, 0x73);
    if ((p = expl_span(w, lo, hi, 0x28, 0x1C * ne)) != 0)
        for (i = 0; i < ne; i++) {
            entry_one(w, p + 0x1C * i, 0x1C, 0x80);
            /* (f only marks the map: a field already laid out at this width is left as it is, and each field is
             * swapped once, when its bytes are copied) */
            f(w, p + 0x1C * i + 0x0A, 2);
        }
}
static void s_explosions(Walk *w) {
    g_explSkipped = 0;
    table_records(w, 0x3F, expl_one);
    host_log("asset: 0x40 explosions: %u arrays or entry groups past their record skipped\n", g_explSkipped);
}

/* ---- 0x34: the audio banks (m025 func_m025_00308, from the word table 0x33) ----
 * libultra's bank file (ALBankFile, libaudio.h; m025's M025* views): offsets from the file's start until
 * M025BnkfNew turns them into pointers; sample data (the .tbl part) stays bytes. */
static void bank_wave(Walk *w, u32 base, u32 o) {
    u32 type, loop, book;
    if (o == 0 || base + o + 0x14 > w->len) return;
    o += base;
    leaves(w, o, "4 4 1 1 11 4 4"); /* base (tbl offset), len, type, flags, pad, loop, book */
    type = w->be[o + 8];
    loop = w_be32(w, o + 0xC);
    book = w_be32(w, o + 0x10);
    if (loop != 0) {
        if (type == 0) recs(w, base + loop, base + loop + 0x2C, 0x2C, "444 2222222222222222"); /* ALADPCMloop */
        else leaves(w, base + loop, "444");                                                    /* ALRawLoop */
    }
    if (type == 0 && book != 0) {
        u32 order = w_be32(w, base + book), npred = w_be32(w, base + book + 4); /* ALADPCMBook */
        leaves(w, base + book, "44");
        if (order < 16 && npred < 16) arr(w, base + book + 8, base + book + 8 + order * npred * 16, 2);
    }
}

static void bank_sound(Walk *w, u32 base, u32 o) {
    u32 env, keymap;
    if (o == 0) return;
    o += base;
    leaves(w, o, "4 4 4 1111"); /* envelope, keyMap, wavetable, samplePan, sampleVolume, flags, pad */
    env = w_be32(w, o);
    keymap = w_be32(w, o + 4);
    if (env) leaves(w, base + env, "444 1111");      /* ALEnvelope (and its pad) */
    if (keymap) leaves(w, base + keymap, "111111"); /* ALKeyMap */
    bank_wave(w, base, w_be32(w, o + 8));
}

static void bank_inst(Walk *w, u32 base, u32 o) {
    u32 i, n;
    if (o == 0) return;
    o += base;
    leaves(w, o, "1111 1111 1111 2 2"); /* volume .. vibDelay, bendRange, soundCount */
    n = w_be16(w, o + 0xE);
    for (i = 0; i < n; i++) {
        f(w, o + 0x10 + 4 * i, 4);
        bank_sound(w, base, w_be32(w, o + 0x10 + 4 * i));
    }
}

static void bank_file(Walk *w, u32 base, u32 end) {
    u32 i, j, nb;
    if (base + 4 > end || w_be16(w, base) != 0x4231) return; /* 'B1' */
    leaves(w, base, "22");
    nb = w_be16(w, base + 2);
    for (i = 0; i < nb; i++) {
        u32 b = w_be32(w, base + 4 + 4 * i), ni;
        f(w, base + 4 + 4 * i, 4);
        if (b == 0) continue;
        b += base;
        leaves(w, b, "2 11 4 4"); /* instCount, flags, pad, sampleRate, percussion */
        ni = w_be16(w, b);
        bank_inst(w, base, w_be32(w, b + 8));
        for (j = 0; j < ni; j++) {
            f(w, b + 0xC + 4 * j, 4);
            bank_inst(w, base, w_be32(w, b + 0xC + 4 * j));
        }
    }
}

static void s_audio(Walk *w) {
    u32 t[7], i, n;
    for (i = 0; i < 7; i++) t[i] = asset_be32(0x33, 4 * i);
    bank_file(w, 0, t[0]);    /* the sequences' bank */
    bank_file(w, t[1], t[2]); /* the sound effects' bank */
    /* the sequence file (ALSeqFile): s16 revision, s16 count, {offset, len} x count; the sequences: bytes */
    arr(w, t[0], t[1], 1); /* the sequences' bank's samples (.tbl: read by the synthesizer's DMAs) */
    arr(w, t[2], t[3], 1); /* the sound effects' samples */
    leaves(w, t[3], "22");
    n = w_be16(w, t[3] + 2);
    recs(w, t[3] + 4, t[3] + 4 + 8 * n, 8, "44");
    /* the sequences: each starts with the compact MIDI header (s32 track offsets x16, s32 division:
     * naudio_8A5F0.c func_800899F0, libultra's ALCMidiHdr), then MIDI bytes */
    for (i = 0; i < n; i++) {
        u32 o = t[3] + w_be32(w, t[3] + 4 + 8 * i), len = w_be32(w, t[3] + 8 + 8 * i);
        if (len >= 0x44 && o + 0x44 <= t[4]) arr(w, o, o + 0x44, 4);
    }
    fill_bytes(w, t[3] + 4 + 8 * n, t[4]);
    arr(w, t[4], t[5], 1);                 /* MusicData x 3 bytes (audio.c) */
    recs(w, t[5], t[6], 10, "2 1111 2 11"); /* SoundData (audio.h) */
}

/* ---- textures and sprites (560B0.c) ------------------------------------------- */

/* a texture as load_texture leaves it (TextureHeader, 560B0.c): frames textureSize apart (numOfTextures >> 8
 * of them, set_animated_texture_header), each a 0x20-byte header then texels (bytes: the RDP's) */
static void texture_frames(Walk *w, u32 lo, u32 hi) {
    u32 size, n, k;
    if (lo + 0x20 > hi) return;
    size = w_be16(w, lo + 0x16);
    n = w_be16(w, lo + 0x12) >> 8;
    if (n == 0 || size < 0x20) n = 1;
    for (k = 0; k < n && lo + k * size + 0x20 <= hi; k++) {
        u32 f0 = lo + k * size, e = k + 1 < n ? f0 + size : hi;
        /* width, height, format, posX, posY, unk5; flags; instances; commands; cmd; pad; numOfTextures;
         * frameAdvanceDelay; textureSize; unk18, isCompressed, 1A, mip levels, cms, masks, cmt, maskt */
        leaves(w, f0, "111111 2 2 2 4 11 2 2 2 11111111");
        arr(w, f0 + 0x20, e > hi ? hi : e, 1);
    }
}

/* 0x00 and 0x02 (offsets in 0x01 and 0x03): uncompressed textures as they are; a compressed one has a
 * 0x20-byte header the game reads bytewise (TempTexHeader: isCompressed at 0x19, then the rzip header) */
static void tex_item(Walk *w, u32 lo, u32 hi) {
    if (lo + 0x20 > hi || lo + 0x20 > w->len) return;
    if (w->be[lo + 0x19] == 0) texture_frames(w, lo, hi);
    else arr(w, lo, hi, 1); /* (the compressed stream: bytes too) */
}
static void s_textures0(Walk *w) {
    table_records(w, 0x01, tex_item);
}
static void s_textures2(Walk *w) {
    table_records(w, 0x03, tex_item);
}
static void s_texture_inflated(Walk *w) {
    texture_frames(w, 0, w->len);
}

/* 0x15 (offsets in 0x16): sprites (SpriteAssetData, 560B0.c): s16 base texture, frame count, anchor x, y;
 * u8 x6 colours; s16 flags; 4 bytes not read; then numberOfFrames + 1 u8 tile offsets */
static void sprite_one(Walk *w, u32 lo, u32 hi) {
    u32 end = leaves(w, lo, "2222 111111 2 xxxx");
    arr(w, end, hi, 1);
}
static void s_sprites(Walk *w) {
    table_records(w, 0x16, sprite_one);
}

/* 0x18: the misc assets (offsets in 0x19, in words): word arrays (DKR's misc assets: s32 and f32 tables),
 * except item 5, the magic codes, which m034's decrypt_magic_codes decodes bytewise in place, and the colour
 * cycles (560B0.c ColourCycleData, read by colour_cycle_reset and update_colour_cycle: s32 count, s32 total
 * time, then count entries {u8 colour[4]; s32 time}).  Their ids come from level headers, object-header lights,
 * entries and fixed ids in several modules, so a cycle is known by its shape: 8 + 8 * count bytes exactly, a
 * count of 1-63 and a total that is the sum of the entries' times (typed as words before round 103, the colour
 * bytes were read reversed: 80 80 80 FF as FF 80 80 80) */
static int misc_colour_cycle(Walk *w, u32 lo, u32 hi) {
    u32 n = w_be32(w, lo), total = w_be32(w, lo + 4), sum = 0, k;
    if (hi < lo || n == 0 || n >= 64 || hi - lo != 8 + 8 * n) return 0;
    for (k = 0; k < n; k++) sum += w_be32(w, lo + 12 + 8 * k);
    return sum == total;
}
static void misc_one(Walk *w, u32 lo, u32 hi) {
    if (lo == 4 * asset_be32(0x19, 5 * 4)) arr(w, lo, hi, 1);
    else if (misc_colour_cycle(w, lo, hi)) {
        u32 p;
        leaves(w, lo, "4 4");
        for (p = lo + 8; p + 8 <= hi; p += 8) leaves(w, p, "1111 4");
    } else arr(w, lo, hi, 4);
}
static void s_misc(Walk *w) {
    u32 i, n = asset_len(0x19) / 4;
    for (i = 0; i + 1 < n; i++) {
        u32 a = asset_be32(0x19, 4 * i), b = asset_be32(0x19, 4 * (i + 1));
        if (a == 0xFFFFFFFFu) break;
        if (b == 0xFFFFFFFFu || b < a) b = w->len / 4;
        misc_one(w, 4 * a, 4 * b);
    }
}

/* 0x06: the menu text (59060.c load_menu_text): per language (offsets in 0x07, entries 1-5), 0x07[0] word
 * offsets (made pointers), then the strings */
static void s_menu_text(Walk *w) {
    u32 n = asset_be32(0x07, 0), k;
    for (k = 1; k <= 5; k++) {
        u32 a = asset_be32(0x07, 4 * k), b = asset_be32(0x07, 4 * (k + 1));
        if (b < a || b > w->len) b = w->len;
        arr(w, a, a + 4 * n < b ? a + 4 * n : b, 4);
        arr(w, a + 4 * n, b, 1);
    }
}

/* 0x1F (offsets in 0x1E): level headers, 0x114 bytes, from every view of them: 44350.c LevelHeader and
 * LevelHeaderListFields, 45750.c, 5B700.c, 76C20.c, 7A7D0.c, 1DA10.c's CollisionLevelHeader and
 * ShadowLevelHeader, m015-m017, m022, m024.  The name (0x00-0x1F, read by asset_load as text) and the
 * other bytes; what no view reads yet is left untyped (listed) */
static const struct {
    u16 off;
    u8 w, n;
} kLevelHeader[] = {
    {0x00, 1, 0x20}, {0x20, 1, 1}, {0x23, 1, 1}, {0x28, 4, 1}, {0x54, 2, 6}, {0x60, 1, 4}, {0x68, 1, 2}, {0x6C, 1, 1},
    {0x72, 1, 1}, {0x74, 2, 1}, {0x88, 2, 1}, {0x92, 2, 7}, {0xA0, 2, 1}, {0xA2, 1, 4}, {0xA6, 2, 3},
    {0xAC, 1, 4}, {0xB4, 4, 1}, {0xB8, 2, 2}, {0xBC, 4, 1}, {0xC2, 1, 2}, {0xC8, 1, 2}, {0xCA, 2, 1},
    {0xD4, 2, 2}, {0xDE, 1, 1}, {0xE0, 1, 1}, {0xE2, 1, 2}, {0xE4, 4, 1}, {0xE8, 2, 5}, {0xF2, 1, 1},
    {0xF7, 1, 1}, {0x101, 1, 7}, {0x108, 2, 5},
};
static void level_header_one(Walk *w, u32 lo, u32 hi) {
    u32 i, k;
    for (i = 0; i < sizeof kLevelHeader / sizeof kLevelHeader[0]; i++)
        for (k = 0; k < kLevelHeader[i].n; k++) {
            u32 a = lo + kLevelHeader[i].off + k * kLevelHeader[i].w;
            if (a + kLevelHeader[i].w <= hi) f(w, a, kLevelHeader[i].w);
        }
}
static void s_level_headers(Walk *w) {
    table_records(w, 0x1E, level_header_one);
}

/* the end of the section starting at off: the next header offset above it, or end */
static u32 next_section(const u32 *offs, u32 n, u32 off, u32 end) {
    u32 i, best = end;
    for (i = 0; i < n; i++)
        if (offs[i] > off && offs[i] < best) best = offs[i];
    return best;
}

/* 0x25, inflated (offsets in 0x24; m024 func_m024_001F8, LevelModel and its parts as m024 and 12D50.c
 * declare them; DKR's level model): the header (six section offsets, s16 texture and segment counts, 0x1C-0x1D
 * not read yet, s16 animated texture count, s16 bounds x6, s32 model size); textures {u32 id; u8 x3; s8
 * surface}; segments (0x48: nine offsets, s16 vertex, triangle and batch counts, 0x2A-0x2F not read yet, s16,
 * s8 colour flags, the colours pointer (set at
 * load), s16 x2, an s16 pointer, s16); per segment its vertices (Vertex: s16 x3, u8 rgba), triangles
 * (Triangle: u8 flags, three u8 indices, s16 uv x6), batches (TriangleBatchInfo, the count + 1: u8 texture,
 * five bytes, s16 vertex and face offsets, u16 texture offset, u32 flags) and facet planes (u16 x4 each);
 * bounding boxes (s16 x6); the BSP tree (BspTreeNode: s16 x2, u8 x2, s16); the visibility bytes */
/* bytes wherever nothing typed them yet */
static void fill_bytes(Walk *w, u32 lo, u32 hi) {
    for (; lo < hi && lo < w->len; lo++)
        if (w->map[lo] == 0) w->map[lo] = 1;
}

#define LM_MAXOFFS 512
static void s_level_model(Walk *w) {
    u32 offs[LM_MAXOFFS], n, i, nseg, ntex, size, end;
    if (w->len < 0x30) return;
    for (i = 0; i < 6; i++) offs[i] = w_be32(w, 4 * i);
    n = 6;
    /* every section start (the header's and the segments' arrays): each section runs to the next */
    for (i = 0; i < w_be16(w, 0x1A) && n + 4 <= LM_MAXOFFS; i++) {
        u32 s = offs[1] + i * 0x48;
        if (s + 0x48 > w->len) break;
        offs[n++] = w_be32(w, s);
        offs[n++] = w_be32(w, s + 4);
        offs[n++] = w_be32(w, s + 0xC);
        offs[n++] = w_be32(w, s + 0x18);
    }
    /* (0x1E: s16 animated texture count, 12D50.c; 0x20-0x2B: the s16 bounds, 53C0.c LevelModel) */
    leaves(w, 0, "444444 22 xx 2 222222 4");
    ntex = w_be16(w, 0x18);
    nseg = w_be16(w, 0x1A);
    size = w_be32(w, 0x2C);
    end = size && size <= w->len ? size : w->len;
    recs(w, offs[0], offs[0] + ntex * 8, 8, "4 111 1");
    for (i = 0; i < nseg; i++) {
        u32 s = offs[1] + i * 0x48, nv, nt, nb;
        if (s + 0x48 > end) break;
        /* (0x30: s16, 12D50.c LevelModelSegment unk30, read by initialise_player_viewport_vars) */
        leaves(w, s, "4 4 4 4 4 4 4 4 4 2 2 2 xxxxxx 2 1 1 4 xxxx 2 2 4 2 11");
        nv = w_be16(w, s + 0x24);
        nt = w_be16(w, s + 0x26);
        nb = w_be16(w, s + 0x28);
        recs(w, w_be32(w, s), w_be32(w, s) + nv * 10, 10, "222 1111");
        recs(w, w_be32(w, s + 4), w_be32(w, s + 4) + nt * 16, 16, "1111 222222");
        recs(w, w_be32(w, s + 0xC), w_be32(w, s + 0xC) + (nb + 1) * 16, 16, "1 11111 2 2 2 4");
        recs(w, w_be32(w, s + 0x18), w_be32(w, s + 0x18) + nt * 8, 8, "2222");
    }
    recs(w, offs[2], offs[2] + nseg * 12, 12, "222222");
    recs(w, offs[5], next_section(offs, n, offs[5], end), 8, "2 2 11 2");
    /* unkC and the segment bit-fields: bytes (unkC can share its start with the first facet planes) */
    fill_bytes(w, offs[3], next_section(offs, n, offs[3], end));
    fill_bytes(w, offs[4], next_section(offs, n, offs[4], end));
}

/* 0x42 (offsets in 0x41): sequence tables (76C20.c sequence_start, sequence_paths_create): per table, words
 * {id << 24 | offset} up to id 0xFF; each sequence: a word (path count in its top byte), the count's words
 * {slot << 24 | offset}; each path (AnimPathData): u8 nodes, u8, s16, s16, u8, u8, then its nodes as a
 * bitstream (bytes, read by bitstream_read_bits) up to the next path.  The sequence's commands: below. */
/* a sequence's commands (76C20.c command_list_length, func_80077ABC): u16 words {time; op << 8 | arg; args},
 * each command as long as the game's own length table says (D_800A74F0, s8 bytes per op, main data: already
 * loaded at its N64 address in this build), up to the end command 0x7F */
#define SEQ_CMD_LENGTHS ((const s8 *) 0x800A74F0u)
static void seq_commands(Walk *w, u32 p, u32 hi) {
    u32 count = 0, op, len;
    while (p + 4 <= hi && count++ <= 0x2000) {
        op = w->be[p + 2];
        len = (u32) (s32) SEQ_CMD_LENGTHS[op];
        if (len == 0 || len > 0x100) break;
        arr(w, p, p + len < hi ? p + len : hi, 2);
        if (op == 0x7F) break;
        p += len;
    }
}

static void seq_table_one(Walk *w, u32 lo, u32 hi) {
    u32 p = lo, e;
    do {
        if (p + 4 > hi) return;
        f(w, p, 4);
        e = w_be32(w, p);
        p += 4;
        if ((e >> 24) != 0xFF && (e & 0xFFFFFF) != 0xFFFFFF) {
            u32 s = lo + (e & 0xFFFFFF), n, i;
            if (s + 4 > hi || s < p) continue; /* (an entry pointing back into the table: no sequence) */
            f(w, s, 4);
            n = w_be32(w, s) >> 24;
            for (i = 0; i < n && s + 8 + 4 * i <= hi; i++) {
                u32 d = s + (w_be32(w, s + 4 + 4 * i) & 0xFFFFFF);
                f(w, s + 4 + 4 * i, 4);
                if (d + 8 <= hi) leaves(w, d, "1 1 2 2 1 1");
            }
            seq_commands(w, s + (w_be32(w, s) & 0xFFFFFF), hi);
        }
    } while ((e >> 24) != 0xFF);
    /* what is left are the paths' node bit streams (bitstream_read_bits reads them a byte at a time) */
    fill_bytes(w, lo, hi);
}
static void s_sequences(Walk *w) {
    table_records(w, 0x41, seq_table_one);
}

/* 0x2F (offsets in 0x2E): object headers (53C0.c load_object_header and every other view: ObjectHeader in
 * 53C0.c, 217C0.c, 25A70.c and include/modules/object.h, 12D50.c, 1DA10.c's shadow views, 291B0.c, 2BAA0.c,
 * 59060.c, 5DA60.c's particle, position and emitter views, 69050.c's ripple view, 76C20.c, 7A7D0.c's collision
 * views).  The 0xE0-byte header: f32 scale, the name (bytes), u16 flags, s16 draw distance, s16, two bytes,
 * s16 behaviour, the kind and counts (bytes), the section offsets (words, made pointers at load), shadow and
 * ripple fields, shading (f32 x2, s16 x3), texture scrolling bytes, the model-ID count, the emitter count, the
 * collision set-up (s16 x3, u8 x2, f32 x4), the f32 far distance at 0xCC (53C0.c ObjectHeader farDistance, m137
 * lodDistance: untyped until round 104, but no header the scenarios draw has one).  Bytes no view reads yet are
 * left untyped (listed). */
static void obj_header_one(Walk *w, u32 lo, u32 hi) {
    static const u16 kSec[] = {0x30, 0x34, 0x38, 0x3C, 0x40, 0x48, 0x4C, 0x50, 0xA8, 0xAC, 0xB0, 0xD0};
    u32 offs[12], i, n = 0, end, natt, nchild, nslot, npart, nlight, ncor, nmid, nemit, o;
    if (lo + 0xE0 > hi) return;
    leaves(w, lo,
           "4 1111111111111111 2 2 2 1 1 2 1 1 1 1 1 xx 1 1 xxxxxxx 1 1 4 4 4 4 4 xxxx 4 4 4 4 4 4 1111 2 2 2 2 2 2 x"
           "1 1 1 xxxx 4 2 2 4 4 4 2 2 4 4 xxxx 2 2 2 1111 11 4 4 4 2 2 2 1 1 4 4 4 4 4 4 4 2");
    for (i = 0; i < 12; i++) {
        o = w_be32(w, lo + kSec[i]);
        if (o != 0 && lo + o < hi) offs[n++] = lo + o;
    }
    natt = w->be[lo + 0x1F];
    nchild = w->be[lo + 0x20];
    nslot = w->be[lo + 0x21];
    npart = w->be[lo + 0x22];
    nlight = w->be[lo + 0x25];
    ncor = w->be[lo + 0x26];
    nmid = w->be[lo + 0xA6];
    nemit = w->be[lo + 0xA7];
#define SEC(off) (w_be32(w, lo + (off)) ? lo + w_be32(w, lo + (off)) : hi)
    /* the attachments' model, texture or sprite IDs (s32, spawn_object) */
    arr(w, SEC(0x30), SEC(0x30) + 4 * natt < hi ? SEC(0x30) + 4 * natt : hi, 4);
    /* the child objects' types (s32, func_80006F2C) */
    arr(w, SEC(0x34), SEC(0x34) + 4 * nchild < hi ? SEC(0x34) + 4 * nchild : hi, 4);
    /* the sprite slots (53C0.c SpriteSlotDef: u16 sprite, s8, u8, s16 size, 2 bytes not read, u32 flags) */
    recs(w, SEC(0x3C), SEC(0x3C) + 12 * nslot < hi ? SEC(0x3C) + 12 * nslot : hi, 12, "2 1 1 2 xx 4");
    /* the particle emitters (ObjHeaderParticleEntry: two words, func_800072B4) */
    recs(w, SEC(0x40), SEC(0x40) + 8 * npart < hi ? SEC(0x40) + 8 * npart : hi, 8, "4 4");
    /* the lights (217C0.c ObjectHeaderLight, 0x18 each) */
    recs(w, SEC(0x48), SEC(0x48) + 0x18 * nlight < hi ? SEC(0x48) + 0x18 * nlight : hi, 0x18,
         "1 1 1 1 2 2 2 2 2 2 1 1 1 1 2 1 1");
    /* the coronas (217C0.c ObjectHeaderCorona, 0x20 each) */
    recs(w, SEC(0x4C), SEC(0x4C) + 0x20 * ncor < hi ? SEC(0x4C) + 0x20 * ncor : hi, 0x20,
         "1 1 xxxxxx 4 4 4 1 1 1 1 2 2 2 1 1");
    /* the hit description (object.h ObjectHeaderUnk50, m104 M104HeaderUnk50; 53C0.c BounceShape53): f32 x, height,
     * z and radius at 0-0xC, a byte at 0x10; only what lies inside the section */
    /* (only where it is its own section: most headers point it at the end, or at a corona or light) */
    o = SEC(0x50);
    if (w_be32(w, lo + 0x50) && !(o == SEC(0x4C) && ncor) && !(o == SEC(0x48) && nlight) &&
        !(o == SEC(0xB0) && nemit) && !(o == SEC(0x40) && npart) && !(o == SEC(0x3C) && nslot)) {
        end = next_section(offs, n, o, hi);
        if (o + 4 <= end) f(w, o, 4);
        if (o + 8 <= end) f(w, o + 4, 4);
        if (o + 0xC <= end) f(w, o + 8, 4);
        if (o + 0x10 <= end) f(w, o + 0xC, 4);
        if (o + 0x11 <= end) f(w, o + 0x10, 1);
    }
    /* the bounce settings (53C0.c BounceParams53, func_800104C0): f32 x4, s32 particle, 4 bytes not read, f32
     * elasticity, u16 surface and bounce sounds (left in N64 order before round 95, the sounds read byte-swapped:
     * a sound id 0x4700 for 0x47 took a table entry past the end, whose group sent func_8000380C off the RAM) */
    o = SEC(0xD0);
    if (w_be32(w, lo + 0xD0)) {
        end = next_section(offs, n, o, hi);
        recs(w, o, o + 0x20 <= end ? o + 0x20 : o, 0x20, "4 4 4 4 4 xxxx 4 2 2");
    }
    /* the model IDs (u16) and the loaded assets (words, set at load) */
    arr(w, SEC(0xA8), SEC(0xA8) + 2 * nmid < hi ? SEC(0xA8) + 2 * nmid : hi, 2);
    arr(w, SEC(0xAC), SEC(0xAC) + 4 * nmid < hi ? SEC(0xAC) + 4 * nmid : hi, 4);
    /* the emitter table (5DA60.c EmitterSpec: s16 behaviour, descriptor, trigger; unkA7 of them) */
    recs(w, SEC(0xB0), SEC(0xB0) + 6 * nemit < hi ? SEC(0xB0) + 6 * nemit : hi, 6, "2 2 2");
#undef SEC
}
static void s_obj_headers(Walk *w) {
    table_records(w, 0x2E, obj_header_one);
}

/* 0x27 (offsets in 0x26), inflated: object models (3C470.c object_model_init and every other view: ModelB9,
 * ModelC1, Asset3C, Model3C7, DrawModel3C, PoseModel3D in 3C470.c, ObjectModel53 in 53C0.c, ModelHeader7E and
 * ModelHeader2D8 in 7A7D0.c, 25A70.c, 217C0.c; DKR's object model).  The 0x88-byte header: 16 bytes (a name:
 * bytes), the texture count, a flag, s16 vertex, triangle and batch counts, the section offsets (words, made
 * pointers at load), the point counts (bytes), u16 x6, s16 references, two bytes, more offsets, a byte, the
 * buffer count.  Sections: textures {u32 texture (set at load); s16; s16 id}, vertices (Vertex: s16 x3, u8 x4),
 * triangles (Triangle: u8 flags, three u8 indices, s16 uv x6), batches (3C470.c DrawBatch3C, the count + 1:
 * u8 texture, five bytes, s16 vertex and face offsets, then two bytes: the texture offset is the u8 at 0x0B,
 * read by the three batch builders and m121; typed as a u16 before, every textured batch read 255 for 0),
 * the points (PosePoint3D: u16 vertex, u16 bone), the second points (PosePoint3D12: u16 vertex, s8 bone), the
 * third (53C0.c ModelPoint: u16, s8, u8, u16, u16, f32), the bones (PoseBone3D: two s8 frames at 2, three f32
 * at 4, func_80073E80) and the buffer ends (bytes).  Sections no C reads yet (the ones at 0x68 and 0x6C, and
 * bytes 0-1 of a bone) stay untyped (listed). */
static void s_object_model(Walk *w) {
    u32 o, n;
    if (w->len < 0x88) return;
    arr(w, 0, 0x10, 1);
    leaves(w, 0x10, "1 1 2 2 2 4 4 4 4 4 1 1 1 1 4 4 4 2 2 2 2 2 2 xxxx 2 1 1 4 4 4 4 4 1 xxx 4 4 4 4 4 4 4 4");
#define SEC(off) (w_be32(w, off) < w->len ? w_be32(w, off) : w->len)
    recs(w, SEC(0x18), SEC(0x18) + 8 * w->be[0x10], 8, "4 2 2");
    recs(w, SEC(0x1C), SEC(0x1C) + 10 * w_be16(w, 0x12), 10, "222 1111");
    recs(w, SEC(0x20), SEC(0x20) + 16 * w_be16(w, 0x14), 16, "1111 222222");
    recs(w, SEC(0x24), SEC(0x24) + 16 * (w_be16(w, 0x16) + 1), 16, "1 11111 2 2 1 1 4");
    recs(w, SEC(0x30), SEC(0x30) + 4 * w->be[0x2D], 4, "2 2");
    recs(w, SEC(0x34), SEC(0x34) + 12 * w->be[0x2E], 12, "2 1");
    recs(w, SEC(0x38), SEC(0x38) + 12 * w->be[0x2F], 12, "2 1 1 2 2 4");
    o = w_be32(w, 0x54);
    /* (bytes 4-15: three floats, read by the bone poser func_80073E80, port/game/handwritten.c) */
    if (o != 0 && o < w->len) recs(w, o, o + 16 * w->be[0x4F], 16, "xx 1 1 4 4 4");
    n = w_be32(w, 0x7C);
    if (n < 0x100) arr(w, SEC(0x80), SEC(0x80) + n, 1);
    /* the environment-map stream at 0x70 (235E0.c func_8002333C reads it natively): groups of a count byte (0
     * ends it), a direction byte and a u16 of flags and shifts, then count entries of an s16 normal offset and
     * s16 triangle offsets, each with bit 0 set when another follows */
    o = w_be32(w, 0x70);
    if (o != 0 && o < w->len) {
        u32 count, more;
        while (o < w->len && w->be[o] != 0) {
            count = w->be[o];
            leaves(w, o, "1 1 2");
            o += 4;
            while (count-- > 0 && o + 2 <= w->len) {
                f(w, o, 2);
                o += 2;
                do {
                    more = w_be16(w, o) & 1;
                    f(w, o, 2);
                    o += 2;
                } while (more && o + 2 <= w->len);
            }
        }
        if (o < w->len) f(w, o, 1);
    }
    /* (0x68, the normals and base colours, and 0x6C, the lighting streams, are read bytewise: func_800229E0,
     * func_80022BC4 and func_80022E98 take the stream's words as big-endian bytes, so they stay as they are) */
#undef SEC
}

/* 0x1D (offsets in 0x1C): object maps (53C0.c track_spawn_objects): s32 byte count, 12 bytes not read, then
 * the level object entries, each starting {s16 object ID; u8 size; u8; s16 x, y, z} (LevelObjectEntry53,
 * object.h LevelObjectEntryCommon) and stepping by its size byte.  The rest of an entry is read by its object
 * type's behaviour (the header's s16 at 0x1C, through the type -> header table 0x30): its init function's view
 * of the entry (stage2.py's entry_tab.c, generated from the C: one character per byte, a digit where a field of
 * that width starts).  Entries of behaviours with no such view keep only the common start (listed). */
typedef struct {
    short behaviour;
    const char *layout;
} PortEntryLayout;
extern const PortEntryLayout port_entry_layouts[];

static u32 asset_byte(u32 k, u32 off) {
    return off < asset_len(k) ? host_opts.rom[asset_start(k) + off] : 0;
}

/* the behaviour of object type id (spawn_object's header, run_object_init_func's switch), -1 if none */
static s32 obj_type_behaviour(u32 id) {
    s32 h = (s16) (asset_byte(0x30, 2 * id) << 8 | asset_byte(0x30, 2 * id + 1));
    u32 off;
    if (2 * id + 2 > asset_len(0x30) || h < 0 || 4 * (u32) h + 4 > asset_len(0x2E)) return -1;
    off = asset_be32(0x2E, 4 * (u32) h);
    if (off + 0x1E > asset_len(0x2F)) return -1;
    return (s16) (asset_byte(0x2F, off + 0x1C) << 8 | asset_byte(0x2F, off + 0x1D));
}

/* a level object entry of object type `type` and `size` bytes at p: the common start, then its behaviour's
 * view past it */
static void entry_one(Walk *w, u32 p, u32 size, u32 type) {
    u32 i, b;
    s32 beh = obj_type_behaviour(type);
    leaves(w, p, "2 1 1 2 2 2");
    for (b = 0; beh >= 0 && port_entry_layouts[b].layout != NULL; b++) {
        const char *s = port_entry_layouts[b].layout;
        if (port_entry_layouts[b].behaviour != beh) continue;
        for (i = 0; s[i] != '\0' && i < size; i++) /* (the common start is typed above) */
            if (i >= 0xA && s[i] >= '1' && s[i] <= '8' && i + (u32) (s[i] - '0') <= size)
                f(w, p + i, (u32) (s[i] - '0'));
        break;
    }
}

static void obj_map_one(Walk *w, u32 lo, u32 hi) {
    u32 p, end, size;
    if (lo + 0x10 > hi) return;
    f(w, lo, 4);
    end = lo + 0x10 + w_be32(w, lo);
    if (end > hi) end = hi;
    for (p = lo + 0x10; p + 0xA <= end; p += size) {
        size = w->be[p + 2];
        if (size < 0xA) break;
        entry_one(w, p, size, w_be16(w, p));
    }
}
static void s_obj_maps(Walk *w) {
    table_records(w, 0x1C, obj_map_one);
}

/* 0x2B (offsets in 0x2A, read in pairs): the shared animations (3C470.c asset_cache_get, func_8003D21C,
 * model_instance_anim_reset): a user count byte, a flags byte, s16 offset to the frames, 4 bytes not read, then
 * bytes (the animation's header bytes at 8, the s8 frame data) */
static void anim_one(Walk *w, u32 lo, u32 hi) {
    if (lo + 8 > hi) return;
    leaves(w, lo, "1 1 2");
    arr(w, lo + 8, hi, 1);
}
static void s_anims(Walk *w) {
    table_records(w, 0x2A, anim_one);
}

/* 0x3A: the fonts (707F0.c FontData, 0x10 each, m035 load): u8 x4, s32 glyph data offset, s16 glyph size,
 * u16 format, the load commands pointer (set at load) */
static void s_fonts(Walk *w) {
    recs(w, 0, w->len, 0x10, "1111 4 2 2 4");
}

/* 0x3B: the glyph images of each font (707F0.c glyph_cache_get): from the font's data offset, glyphSize bytes
 * per character code: a GlyphHeader (u16 width, u16 height, five bytes, 7 not read) then texels (bytes) */
static void s_glyphs(Walk *w) {
    u32 nf = asset_len(0x3A) / 0x10, i, j, ch, start, size, end;
    for (i = 0; i < nf; i++) {
        start = asset_be32(0x3A, 0x10 * i + 4);
        size = asset_be32(0x3A, 0x10 * i + 8) >> 16;
        if (size < 0x10 || start >= w->len) continue;
        end = w->len;
        for (j = 0; j < nf; j++) {
            u32 s2 = asset_be32(0x3A, 0x10 * j + 4);
            if (s2 > start && s2 < end) end = s2;
        }
        for (ch = 0; ch < 256 && start + (ch + 1) * size <= end; ch++) {
            u32 g = start + ch * size;
            leaves(w, g, "2 2 11111");
            arr(w, g + 0x10, g + size, 1);
        }
    }
}

/* 0x3E: the troop body descriptions, 0x80 each (51AD0.c D_800A38E0; m003 M003Body and M003BodyPart, m154
 * M154Kind): 16 bytes not read, f32 x5, s16 height, the bit-field bytes at 0x26 and 0x27 (m154 reads the word
 * at 0x24 as an IDO bit-field: kept as s16 + bytes here, see the report), bytes, eight 8-byte body parts */
static void s_bodies(Walk *w) {
    u32 lo;
    for (lo = 0; lo + 0x80 <= w->len; lo += 0x80) {
        leaves(w, lo, "xxxxxxxxxxxxxxxx 4 4 4 4 4 2 1 1 111111 x 1 xxxx 111111111111");
        arr(w, lo + 0x40, lo + 0x80, 1);
    }
}

/* 0x45: the movie definitions, 0x10 each (m055 M055MovieDef: s16 width, height, frame count; u8 format, fps;
 * s32 ROM offset, s32 frame size) */
static void s_movies(Walk *w) {
    recs(w, 0, w->len, 0x10, "2 2 2 1 1 4 4");
}

/* 0x08: the hint table (m007 M007Hint, walked one after another by func_m007_00148): s16 count, then count
 * M007Choice (u8 cond1, op, cond2, unk3; s16 text, unk6) */
static void s_hints(Walk *w) {
    u32 off = 0, n;
    while (off + 2 <= w->len) {
        n = w_be16(w, off);
        f(w, off, 2);
        off += 2;
        if (off + n * 8 > w->len) break;
        recs(w, off, off + n * 8, 8, "1111 22");
        off += n * 8;
    }
}

/* one hint text of 0x0A/0x0C/0x0E/0x10/0x12 (m007: func_m007_00988 loads text `id` from the word table one
 * before as pages, func_m007_00C90, or as plain text, func_m007_00B00; which one is the caller's choice, so the
 * text's first byte tells them apart: a page count is an s16 under 0x100, a plain text starts with its first
 * record's kind, 1 to 7).
 * Pages (M007Pages): s16 count, current; count M007PageRec (u32 text offset; s16 condition, cond2, action,
 * elseHint, thenHint, pad); then the strings (bytes).
 * Plain text: records of a kind byte and three bytes (1: a blank line; 2-5: a 24-bit text offset, which m007
 * reads together with the kind byte as one big-endian word, so they stay bytes here: see the note for the
 * lead in docs/port.md), 6/7: colours, 8 bytes read bytewise; then the strings. All bytes. */
static void hint_text_one(Walk *w, u32 lo, u32 hi) {
    u32 n, end;
    if (lo + 4 <= hi && w->be[lo] == 0) {
        n = w_be16(w, lo);
        end = lo + 4 + n * 0x10;
        if (end <= hi) {
            leaves(w, lo, "2 2");
            recs(w, lo + 4, end, 0x10, "4 222222");
            fill_bytes(w, end, hi);
            return;
        }
    }
    fill_bytes(w, lo, hi);
}
static void s_hint_texts(Walk *w) {
    table_records(w, w->index - 1, hint_text_one);
    fill_bytes(w, 0, w->len); /* outside the offsets: bytes */
}

/* ---- the schema table ---------------------------------------------------- */

typedef struct {
    u32 index;
    void (*raw)(Walk *w);      /* as the DMA brings it */
    void (*inflated)(Walk *w); /* after gzip_inflate (compressed assets) */
    const char *what;
} Schema;

static const Schema g_schemas[] = {
    {0x00, s_textures0, s_texture_inflated, "textures, section 0 (560B0.c load_texture, TextureHeader)"},
    {0x01, s_words, NULL, "texture offsets (560B0.c gTextureAssetTable[1])"},
    {0x02, s_textures2, s_texture_inflated, "textures, section 2 (560B0.c load_texture, TextureHeader)"},
    {0x03, s_words, NULL, "texture offsets (560B0.c gTextureAssetTable[0])"},
    {0x04, s_bytes, NULL, "subtitle texts (74270.c set_current_text, find_next_subtitle: bytewise)"},
    {0x05, s_words, NULL, "subtitle text offsets, the top byte a flag (74270.c set_current_text)"},
    {0x06, s_menu_text, NULL, "menu text per language (59060.c load_menu_text)"},
    {0x07, s_words, NULL, "menu text offsets per language (59060.c D_800A51AC)"},
    {0x08, s_hints, NULL, "the hint table (m007 M007Hint, M007Choice)"},
    {0x09, s_words, NULL, "hint text offsets into 0x0A (m007 func_m007_00148)"},
    {0x0A, s_hint_texts, NULL, "hint texts (m007 M007Pages, or plain text records: bytes)"},
    {0x0B, s_words, NULL, "hint text offsets into 0x0C (m007, language 1)"},
    {0x0C, s_hint_texts, NULL, "hint texts (m007, language 1)"},
    {0x0D, s_words, NULL, "hint text offsets into 0x0E (m007, language 2)"},
    {0x0E, s_hint_texts, NULL, "hint texts (m007, language 2)"},
    {0x0F, s_words, NULL, "hint text offsets (m007, language 3)"},
    {0x10, s_hint_texts, NULL, "hint texts (m007, language 3: m007 reads them from 0x0A)"},
    {0x11, s_words, NULL, "hint text offsets into 0x12 (m007, language 4)"},
    {0x12, s_hint_texts, NULL, "hint texts (m007, language 4)"},
    {0x13, s_bytes, s_bytes, "screen images (58CC0.c screenimage_load: the size read bytewise, then RGBA16 texels)"},
    {0x14, s_words, NULL, "screen image offsets, -1 ended (58CC0.c screenimage_load)"},
    {0x15, s_sprites, NULL, "sprites (560B0.c tex_load_sprite, SpriteAssetData)"},
    {0x16, s_words, NULL, "sprite offsets (560B0.c gSpriteOffsetTable)"},
    {0x18, s_misc, NULL, "misc assets (m034 gAssetsMiscSection: word arrays; item 5 bytes)"},
    {0x1A, s_halves, NULL, "menu item types, s16, -1 ended (59060.c menu_buffers_init)"},
    {0x1B, s_words, NULL, "weather offsets (5B700.c gWeatherAssetTable)"},
    {0x19, s_words, NULL, "misc offsets into 0x18, -1 ended (m034 func_m034_00000)"},
    {0x1C, s_words, NULL, "object map offsets (53C0.c objMapTable)"},
    {0x1D, s_obj_maps, NULL, "object maps (53C0.c track_spawn_objects; each entry by its behaviour's view)"},
    {0x1E, s_words, NULL, "level header offsets (44350.c gTempAssetTable)"},
    {0x1F, s_level_headers, NULL, "level headers (44350.c LevelHeader and the other views)"},
    {0x22, s_words, NULL, "level name offsets (44350.c gTempAssetTable)"},
    {0x23, s_bytes, NULL, "level names (44350.c: text)"},
    {0x24, s_words, NULL, "level model offsets (m024 sLevelModelTable)"},
    {0x25, NULL, s_level_model, "level models (m024 LevelModel, inflated)"},
    {0x26, s_words, NULL, "object model offsets (3C470.c D_800F6F10)"},
    {0x27, NULL, s_object_model, "object models (3C470.c object_model_init and the other views, inflated)"},
    {0x28, s_halves, NULL, "per model: u16 start of its animation IDs in 0x29, doubled (3C470.c func_8003CB04)"},
    {0x29, s_halves, NULL, "the models' animation IDs, s16 (3C470.c func_8003CB04)"},
    {0x2A, s_words, NULL, "animation offsets into 0x2B (3C470.c asset_cache_get)"},
    {0x2B, s_anims, NULL, "animations (3C470.c asset_cache_get, func_8003D21C)"},
    {0x2C, s_words, NULL, "model block offsets into 0x2D (3C470.c model_asset_block_load)"},
    /* 0x2D: per model, an s8 for each (animation, bone): the value func_8003D21C copies into each bone's frame[]
     * (3C470.c PoseModel3D.boneFrames, `src = boneFrames + animIndex * numBones`; the block is loaded raw by
     * model_asset_block_load and kept at the model's 0x58).  Bytes. */
    {0x2D, s_bytes, NULL, "per model, a bone frame byte per animation and bone (3C470.c PoseModel3D.boneFrames)"},
    {0x2E, s_words, NULL, "object header offsets, -1 ended (m034 D_800F2C74)"},
    {0x2F, s_obj_headers, NULL, "object headers (53C0.c load_object_header and the other views)"},
    {0x30, s_halves, NULL, "object type -> header index, s16 (m034 D_800F2CF8)"},
    {0x33, s_words, NULL, "the audio asset's section offsets (m025 func_m025_00308)"},
    {0x34, s_audio, NULL, "audio: the two bank files, the sequence file, the music and sound tables (m025)"},
    {0x35, s_words, NULL, "particle descriptor offsets into 0x36, -1 ended (m026 func_m026_002F8)"},
    {0x36, s_particle_descs, NULL, "particle descriptors (5DA60.c GenDesc, LineSegDesc; m026)"},
    {0x37, s_words, NULL, "particle behaviour offsets into 0x38, -1 ended (m026 func_m026_002F8)"},
    {0x38, s_particle_behavs, NULL, "particle behaviours (5DA60.c ParticleBehaviour, GenBehaviour; m026)"},
    {0x3A, s_fonts, NULL, "fonts (707F0.c FontData)"},
    {0x3B, s_glyphs, NULL, "glyph images per font (707F0.c glyph_cache_get, GlyphHeader)"},
    {0x3C, s_halves, NULL, "particle textures and models, s16 ids, -1 ended (m026 func_m026_006E8)"},
    {0x3F, s_words, NULL, "explosion offsets into 0x40, -1 ended (m033 func_m033_00000)"},
    {0x40, s_explosions, NULL, "explosions (m033 M033Explosion; partly)"},
    {0x41, s_words, NULL, "sequence table offsets into 0x42 (76C20.c D_801045B4)"},
    {0x3E, s_bodies, NULL, "troop body descriptions (51AD0.c D_800A38E0; m003 M003Body, m154 M154Kind)"},
    {0x42, s_sequences, NULL, "sequence tables, paths and commands (76C20.c)"},
    {0x43, s_words, NULL, "animation event list offsets into 0x44 (3C470.c asset_cache2_get)"},
    {0x44, s_halves, NULL, "animation event lists (53C0.c AnimTriggerList: s16 count, u16 animation, frame, event)"},
    {0x45, s_movies, NULL, "movie definitions (84690.c D_80104E50; m055 M055MovieDef)"},
    {0x46, s_bytes, NULL, "movie frames (m055: texels, loaded as textures)"},
};
#define NSCHEMAS (sizeof g_schemas / sizeof g_schemas[0])

static const Schema *schema_of(u32 k) {
    u32 i;
    for (i = 0; i < NSCHEMAS; i++)
        if (g_schemas[i].index == k) return &g_schemas[i];
    return NULL;
}

#define MAX_ASSETS 0x100
/* (host memory, built again on demand: kept out of a saved state, host.c) */
__attribute__((section(".data$zzhost"))) static u8 *g_maps[MAX_ASSETS];
static u8 g_seen[MAX_ASSETS];

static void report_map(const Walk *w, const char *when) {
    u32 i, untyped = 0, first = 0xFFFFFFFFu;
    for (i = 0; i < w->len; i++)
        if (w->map[i] == 0) {
            if (first == 0xFFFFFFFFu) first = i;
            untyped++;
        }
    if (untyped || w->conflicts)
        host_log("asset: 0x%02X %s: %u of %u bytes untyped (first at +0x%X), %u conflicts (first at +0x%X)\n",
                 (unsigned) w->index, when, (unsigned) untyped, (unsigned) w->len, (unsigned) first,
                 (unsigned) w->conflicts, (unsigned) (w->conflicts ? w->first_conflict : 0));
}

/* the raw map of asset k (built on first use) */
static const u8 *raw_map(u32 k) {
    const Schema *s;
    Walk w;
    if (k >= MAX_ASSETS) return NULL;
    if (g_maps[k]) return g_maps[k];
    s = schema_of(k);
    if (!g_seen[k]) {
        g_seen[k] = 1;
        host_log("asset: vi %u first read of 0x%02X (+%X bytes): %s\n", (unsigned) plat_vi_count, (unsigned) k,
                 (unsigned) asset_len(k),
                 s == NULL ? "NO SCHEMA (left as bytes)" : s->raw == NULL ? "compressed (swapped after inflating)"
                                                                          : s->what);
    }
    if (s == NULL || s->raw == NULL) return NULL;
    w.be = host_opts.rom + asset_start(k);
    w.len = asset_len(k);
    w.map = host_calloc(w.len + 1);
    w.index = k;
    w.item = 0;
    w.conflicts = 0;
    w.first_conflict = 0;
    s->raw(&w);
    report_map(&w, "raw");
    g_maps[k] = w.map;
    return w.map;
}

/* ---- the DMA hook ---------------------------------------------------------- */

/* recent DMAs from the ROM (dst, length, ROM offset): gzip_inflate finds its input's asset here */
#define NRECENT 64
static struct {
    u32 dst, n, rom;
} g_recent[NRECENT];
static u32 g_recent_next;

/* the bytes [off, off+n) of the ROM just copied to dst: every field wholly inside them into host order */
void port_assets_dma(u8 *dst, u32 off, u32 n) {
    u32 end = off + n;
    s32 k;
    g_recent[g_recent_next].dst = (u32) dst;
    g_recent[g_recent_next].n = n;
    g_recent[g_recent_next].rom = off;
    g_recent_next = (g_recent_next + 1) % NRECENT;
    for (k = asset_of(off); k >= 0 && (u32) k < asset_count() && asset_start((u32) k) < end; k++) {
        u32 a = asset_start((u32) k), b = a + asset_len((u32) k), lo, hi, i;
        const u8 *map;
        if (a == b) continue;
        lo = off > a ? off : a;
        hi = end < b ? end : b;
        if (lo >= hi) continue;
        map = raw_map((u32) k);
        if (map == NULL) continue;
        for (i = lo; i < hi; i++) {
            u32 wd = map[i - a];
            if (wd >= 2 && wd <= 8 && i + wd <= hi) swap_bytes(dst + (i - off), wd);
        }
    }
}

/* ---- inflated assets -------------------------------------------------------- */

u8 *port_orig_gzip_inflate(u8 *compressedInput, u8 *decompressedOutput);

u8 *gzip_inflate(u8 *compressedInput, u8 *decompressedOutput) {
    u32 in = (u32) compressedInput, i, rom = 0, len, found = 0, first;
    s32 k = -1;
    const Schema *s;
    u8 *r;
    /* the asset: from the latest DMA that brought these bytes */
    for (i = 0; i < NRECENT && !found; i++) {
        u32 j = (g_recent_next + NRECENT - 1 - i) % NRECENT;
        if (g_recent[j].n && in >= g_recent[j].dst && in < g_recent[j].dst + g_recent[j].n) {
            rom = g_recent[j].rom + (in - g_recent[j].dst);
            found = 1;
        }
    }
    len = (u32) compressedInput[0] | (u32) compressedInput[1] << 8 | (u32) compressedInput[2] << 16 |
          (u32) compressedInput[3] << 24;
    r = port_orig_gzip_inflate(compressedInput, decompressedOutput);
    if (found) k = asset_of(rom);
    s = k >= 0 ? schema_of((u32) k) : NULL;
    first = k >= 0 && (u32) k < MAX_ASSETS && g_seen[k] < 2;
    if (first) {
        g_seen[k] = 2;
        host_log("asset: vi %u first inflate from 0x%02X (+%X -> %X bytes): %s\n", (unsigned) plat_vi_count,
                 (unsigned) k, (unsigned) (rom - asset_start((u32) k)), (unsigned) len,
                 s && s->inflated ? s->what : "NO INFLATED SCHEMA (left as bytes)");
    } else if (k < 0) {
        host_log("asset: vi %u inflate from %08X: no asset found (left as bytes)\n", (unsigned) plat_vi_count,
                 (unsigned) in);
    }
    if (s && s->inflated) {
        Walk w;
        u8 *copy = host_calloc(len + 1);
        PORT_MEMCPY(copy, decompressedOutput, len);
        w.be = copy;
        w.len = len;
        w.map = host_calloc(len + 1);
        w.index = (u32) k;
        w.item = rom - asset_start((u32) k);
        w.conflicts = 0;
        w.first_conflict = 0;
        s->inflated(&w);
        for (i = 0; i < len; i++) {
            u32 wd = w.map[i];
            if (wd >= 2 && wd <= 8 && i + wd <= len) swap_bytes(decompressedOutput + i, wd);
        }
        if (first) report_map(&w, "inflated");
        host_free(w.map);
        host_free(copy);
    }
    return r;
}
