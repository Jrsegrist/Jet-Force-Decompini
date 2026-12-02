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
            w->conflicts++;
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

/* 0x40: explosions (m033 M033Explosion): the header's s16 and the eight offsets at 0x0C-0x2B (the rest of
 * a record: not known yet) */
static void expl_one(Walk *w, u32 lo, u32 hi) {
    (void) hi;
    f(w, lo, 2);
    arr(w, lo + 0x0C, lo + 0x2C, 4);
}
static void s_explosions(Walk *w) {
    table_records(w, 0x3F, expl_one);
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
    arr(w, t[3] + 4 + 8 * n, t[4], 1); /* the sequences (MIDI bytes) */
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
 * except item 5, the magic codes, which m034's decrypt_magic_codes decodes bytewise in place */
static void misc_one(Walk *w, u32 lo, u32 hi) {
    if (lo == 4 * asset_be32(0x19, 5 * 4)) arr(w, lo, hi, 1);
    else arr(w, lo, hi, 4);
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
    {0x00, 1, 0x20}, {0x20, 1, 1}, {0x23, 1, 1}, {0x54, 2, 6}, {0x60, 1, 4}, {0x68, 1, 2}, {0x6C, 1, 1},
    {0x72, 1, 1}, {0x74, 2, 1}, {0x88, 2, 1}, {0x92, 2, 7}, {0xA0, 2, 1}, {0xA2, 1, 4}, {0xA6, 2, 3},
    {0xAC, 1, 4}, {0xB4, 4, 1}, {0xB8, 2, 2}, {0xBC, 4, 1}, {0xC2, 1, 2}, {0xC8, 1, 2}, {0xCA, 2, 1},
    {0xD4, 2, 2}, {0xDE, 1, 1}, {0xE0, 1, 1}, {0xE2, 1, 2}, {0xE4, 4, 1}, {0xE8, 2, 5}, {0xF2, 1, 1},
    {0xF7, 1, 1}, {0x101, 1, 7}, {0x108, 2, 3},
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
 * declare them; DKR's level model): the header (six section offsets, s16 texture and segment counts, 0x1C-0x2B
 * not read yet, s32 model size); textures {u32 id; u8 x3; s8 surface}; segments (0x48: nine offsets, s16
 * vertex, triangle and batch counts, 0x2A-0x31 not read yet, s8 colour flags, the colours pointer (set at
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
    leaves(w, 0, "444444 22 xxxxxxxxxxxxxxxx 4");
    ntex = w_be16(w, 0x18);
    nseg = w_be16(w, 0x1A);
    size = w_be32(w, 0x2C);
    end = size && size <= w->len ? size : w->len;
    recs(w, offs[0], offs[0] + ntex * 8, 8, "4 111 1");
    for (i = 0; i < nseg; i++) {
        u32 s = offs[1] + i * 0x48, nv, nt, nb;
        if (s + 0x48 > end) break;
        leaves(w, s, "4 4 4 4 4 4 4 4 4 2 2 2 xxxxxxxx 1 1 4 xxxx 2 2 4 2 11");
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
 * bitstream (bytes, read by bitstream_read_bits) up to the next path.  The sequence's commands (read by
 * func_80077ABC) are not typed yet. */
static void seq_table_one(Walk *w, u32 lo, u32 hi) {
    u32 p = lo, e;
    do {
        if (p + 4 > hi) return;
        f(w, p, 4);
        e = w_be32(w, p);
        p += 4;
        if ((e >> 24) != 0xFF && (e & 0xFFFFFF) != 0xFFFFFF) {
            u32 s = lo + (e & 0xFFFFFF), n, i;
            if (s + 4 > hi) continue;
            f(w, s, 4);
            n = w_be32(w, s) >> 24;
            for (i = 0; i < n && s + 8 + 4 * i <= hi; i++) {
                u32 d = s + (w_be32(w, s + 4 + 4 * i) & 0xFFFFFF);
                f(w, s + 4 + 4 * i, 4);
                if (d + 8 <= hi) leaves(w, d, "1 1 2 2 1 1");
            }
        }
    } while ((e >> 24) != 0xFF);
}
static void s_sequences(Walk *w) {
    table_records(w, 0x41, seq_table_one);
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
    {0x06, s_menu_text, NULL, "menu text per language (59060.c load_menu_text)"},
    {0x07, s_words, NULL, "menu text offsets per language (59060.c D_800A51AC)"},
    {0x15, s_sprites, NULL, "sprites (560B0.c tex_load_sprite, SpriteAssetData)"},
    {0x16, s_words, NULL, "sprite offsets (560B0.c gSpriteOffsetTable)"},
    {0x18, s_misc, NULL, "misc assets (m034 gAssetsMiscSection: word arrays; item 5 bytes)"},
    {0x1A, s_halves, NULL, "menu item types, s16, -1 ended (59060.c menu_buffers_init)"},
    {0x1B, s_words, NULL, "weather offsets (5B700.c gWeatherAssetTable)"},
    {0x19, s_words, NULL, "misc offsets into 0x18, -1 ended (m034 func_m034_00000)"},
    {0x1C, s_words, NULL, "object map offsets (53C0.c objMapTable)"},
    {0x1E, s_words, NULL, "level header offsets (44350.c gTempAssetTable)"},
    {0x1F, s_level_headers, NULL, "level headers (44350.c LevelHeader and the other views)"},
    {0x22, s_words, NULL, "level name offsets (44350.c gTempAssetTable)"},
    {0x24, s_words, NULL, "level model offsets (m024 sLevelModelTable)"},
    {0x25, NULL, s_level_model, "level models (m024 LevelModel, inflated)"},
    {0x26, s_words, NULL, "object model offsets (3C470.c D_800F6F10)"},
    {0x2E, s_words, NULL, "object header offsets, -1 ended (m034 D_800F2C74)"},
    {0x30, s_halves, NULL, "object type -> header index, s16 (m034 D_800F2CF8)"},
    {0x33, s_words, NULL, "the audio asset's section offsets (m025 func_m025_00308)"},
    {0x34, s_audio, NULL, "audio: the two bank files, the sequence file, the music and sound tables (m025)"},
    {0x35, s_words, NULL, "particle descriptor offsets into 0x36, -1 ended (m026 func_m026_002F8)"},
    {0x36, s_particle_descs, NULL, "particle descriptors (5DA60.c GenDesc, LineSegDesc; m026)"},
    {0x37, s_words, NULL, "particle behaviour offsets into 0x38, -1 ended (m026 func_m026_002F8)"},
    {0x38, s_particle_behavs, NULL, "particle behaviours (5DA60.c ParticleBehaviour, GenBehaviour; m026)"},
    {0x3C, s_halves, NULL, "particle textures and models, s16 ids, -1 ended (m026 func_m026_006E8)"},
    {0x3F, s_words, NULL, "explosion offsets into 0x40, -1 ended (m033 func_m033_00000)"},
    {0x40, s_explosions, NULL, "explosions (m033 M033Explosion; partly)"},
    {0x41, s_words, NULL, "sequence table offsets into 0x42 (76C20.c D_801045B4)"},
    {0x42, s_sequences, NULL, "sequence tables (76C20.c; partly: the commands are not typed yet)"},
};
#define NSCHEMAS (sizeof g_schemas / sizeof g_schemas[0])

static const Schema *schema_of(u32 k) {
    u32 i;
    for (i = 0; i < NSCHEMAS; i++)
        if (g_schemas[i].index == k) return &g_schemas[i];
    return NULL;
}

#define MAX_ASSETS 0x100
static u8 *g_maps[MAX_ASSETS];
static u8 g_seen[MAX_ASSETS];

static void report_map(u32 k, const u8 *map, u32 len, u32 conflicts, const char *when) {
    u32 i, untyped = 0, first = 0xFFFFFFFFu;
    for (i = 0; i < len; i++)
        if (map[i] == 0) {
            if (first == 0xFFFFFFFFu) first = i;
            untyped++;
        }
    if (untyped || conflicts)
        host_log("asset: 0x%02X %s: %u of %u bytes untyped (first at +0x%X), %u conflicts\n", (unsigned) k, when,
                 (unsigned) untyped, (unsigned) len, (unsigned) first, (unsigned) conflicts);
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
    s->raw(&w);
    report_map(k, w.map, w.len, w.conflicts, "raw");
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
        s->inflated(&w);
        for (i = 0; i < len; i++) {
            u32 wd = w.map[i];
            if (wd >= 2 && wd <= 8 && i + wd <= len) swap_bytes(decompressedOutput + i, wd);
        }
        if (first) report_map((u32) k, w.map, len, w.conflicts, "inflated");
        host_free(w.map);
        host_free(copy);
    }
    return r;
}
