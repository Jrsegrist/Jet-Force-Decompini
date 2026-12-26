/* gzip_inflate_block for the port: one block of raw DEFLATE data (RFC 1951),
 * the job of the ROM's hand-written block decoder (asm/737F0.s, with
 * gzip_inflate in src/gzip.c calling it until the last block).  Written from
 * the RFC, not from the assembly: it keeps the same interface (the input and
 * output pointers and the bit buffer in the game's globals, returning 0 after
 * the final block), not the same intermediate state.  Canonical Huffman codes
 * decoded a bit at a time; no tables in the game's heap (gHuftTable stays
 * unused here). */
#include "ultra64.h"

extern u8 * N64P gzip_inflate_input;
extern u8 * N64P gzip_inflate_output;
extern u32 gzip_bit_buffer;
extern u32 gzip_num_bits;

typedef struct {
    s16 count[16];  /* codes of each length */
    s16 symbol[288]; /* symbols in canonical order */
} Huff;

static u32 bits(u32 n) {
    u32 v;
    while (gzip_num_bits < n) {
        gzip_bit_buffer |= (u32) *gzip_inflate_input++ << gzip_num_bits;
        gzip_num_bits += 8;
    }
    v = gzip_bit_buffer & ((1u << n) - 1);
    gzip_bit_buffer >>= n;
    gzip_num_bits -= n;
    return v;
}

static void build(Huff *h, const u8 *len, s32 n) {
    s16 offs[16];
    s32 i;
    for (i = 0; i < 16; i++) h->count[i] = 0;
    for (i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    offs[1] = 0;
    for (i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->count[i];
    for (i = 0; i < n; i++)
        if (len[i] != 0) h->symbol[offs[len[i]]++] = (s16) i;
}

static s32 decode(const Huff *h) {
    s32 code = 0, first = 0, index = 0, len;
    for (len = 1; len < 16; len++) {
        s32 count = h->count[len];
        code |= (s32) bits(1);
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    return -1; /* a bad code: ends the block */
}

static const u16 kLenBase[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
                                 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const u8 kLenExtra[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const u16 kDistBase[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
                                  257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const u8 kDistExtra[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
                                  7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static void codes(const Huff *lit, const Huff *dist) {
    for (;;) {
        s32 sym = decode(lit);
        if (sym < 0 || sym == 256) return;
        if (sym < 256) {
            *gzip_inflate_output++ = (u8) sym;
        } else {
            s32 len, d;
            sym -= 257;
            if (sym >= 29) return;
            len = kLenBase[sym] + (s32) bits(kLenExtra[sym]);
            d = decode(dist);
            if (d < 0 || d >= 30) return;
            d = kDistBase[d] + (s32) bits(kDistExtra[d]);
            while (len--) {
                *gzip_inflate_output = gzip_inflate_output[-d];
                gzip_inflate_output++;
            }
        }
    }
}

static Huff sLit, sDist;

s32 gzip_inflate_block(void) {
    u32 last = bits(1), type = bits(2);
    u8 lengths[320];
    s32 i;
    if (type == 0) {
        u32 n;
        gzip_bit_buffer = 0;   /* to the byte boundary */
        gzip_num_bits = 0;
        n = gzip_inflate_input[0] | (u32) gzip_inflate_input[1] << 8;
        gzip_inflate_input += 4;
        while (n--) *gzip_inflate_output++ = *gzip_inflate_input++;
    } else if (type == 1) {
        for (i = 0; i < 144; i++) lengths[i] = 8;
        for (; i < 256; i++) lengths[i] = 9;
        for (; i < 280; i++) lengths[i] = 7;
        for (; i < 288; i++) lengths[i] = 8;
        build(&sLit, lengths, 288);
        for (i = 0; i < 30; i++) lengths[i] = 5;
        build(&sDist, lengths, 30);
        codes(&sLit, &sDist);
    } else if (type == 2) {
        static const u8 order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        u32 nlen = bits(5) + 257, ndist = bits(5) + 1, ncode = bits(4) + 4, idx = 0;
        for (i = 0; i < 19; i++) lengths[order[i]] = i < (s32) ncode ? (u8) bits(3) : 0;
        build(&sLit, lengths, 19);
        while (idx < nlen + ndist) {
            s32 sym = decode(&sLit), rep = 0;
            u8 v = 0;
            if (sym < 0) return 0;
            if (sym < 16) {
                lengths[idx++] = (u8) sym;
                continue;
            }
            if (sym == 16) {
                if (idx == 0) return 0;
                v = lengths[idx - 1];
                rep = 3 + (s32) bits(2);
            } else if (sym == 17) {
                rep = 3 + (s32) bits(3);
            } else {
                rep = 11 + (s32) bits(7);
            }
            while (rep-- && idx < nlen + ndist) lengths[idx++] = v;
        }
        build(&sLit, lengths, (s32) nlen);
        build(&sDist, lengths + nlen, (s32) ndist);
        codes(&sLit, &sDist);
    } else {
        return 0;
    }
    return !last;
}
