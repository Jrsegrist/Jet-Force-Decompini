/* Jet Force Gemini's audio microcode (the game's aspMain build, n_audio's
 * command set): a command-list interpreter.  Every command is written as the
 * operations the microcode performs, in its order, with a model of the RSP's
 * vector unit (the results depend on the accumulator's width, where it
 * saturates and on the vector flags), so the output buffers match the
 * microcode bit for bit; its behaviour was read from the microcode's
 * instruction stream and checked against an LLE RSP as a test oracle
 * (docs/port.md, "Stage 4: audio").  Nothing from the ROM is embedded: the
 * constant tables (masks, ramps, the resampler's filter) are read from the
 * task's ucode_data into DMEM at run time, as the RSP's boot code does.
 *
 * Adapted from the Blast Corps port's src/audio/aspmain.c
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author): its vector-unit model, DMA and dispatch loop; the commands are
 * JFG's.
 *
 * DMEM map of this microcode:
 *   0x000-0x7FF  ucode data (the boot code loads 0x800 bytes; constants at
 *                0x030-0x0BF, jump table at 0x010, resampler filter at 0x0C0)
 *   0x2C0        command buffer (0x140 bytes per DMA)
 *   0x400        the LOADADPCM table (ADPCM codebook or filter coefficients)
 *   0x500        sample buffers: every DMEM offset in a command is relative to this
 *   0xFA0        command state scratch (ADPCM-free commands' state blocks)
 *   0xFE0-0xFF1  SETVOL's parameters (the envelope mixer's state at 0xFA0+0x40)
 *   0xFC0        the OSTask (osSpTaskLoad), partly overlaid by the above
 *   0xFFC        SETLOOP's address
 * There is no segment table: DMA addresses are a command word's low 24 bits.
 * Most commands work on a fixed frame of 0x170 bytes (184 samples). */
#include "audio_asp.h"

typedef asp_u8 u8_;
typedef asp_u16 u16_;
typedef asp_s16 s16_;
typedef asp_u32 u32_;
typedef asp_s32 s32_;
typedef asp_s64 s64_;

#define BUFBASE 0x500
#define CMDBUF 0x2C0
#define TABLE 0x400
#define SCRATCH 0xFA0
#define FRAME 0x170

/* The vector unit's primitives are always inlined (the platform layer is compiled with -fno-inline-functions): at
 * each call the operation and the element selector are constants, so the per-lane switches and the selector fold
 * away, and the loads and stores move whole lanes when the element and the address are even.  The results are the
 * same as one byte at a time (round 145: checked against main's interpreter on recorded tasks; the interpreter had
 * taken about a third of a hidden run's time). */
#if defined(__GNUC__) || defined(__clang__)
#define ASP_INLINE static inline __attribute__((always_inline))
#else
#define ASP_INLINE static inline
#endif

static void zero_bytes(void *d, u32_ n) {
    u8_ *p = d;
    while (n--) *p++ = 0;
}

/* ------------------------------------------------------------ DMEM access */

ASP_INLINE u32_ lbu(const AspState *s, u32_ a) {
    return s->dmem[a & 0xFFF];
}
ASP_INLINE u32_ lhu(const AspState *s, u32_ a) {
    return (lbu(s, a) << 8) | lbu(s, a + 1);
}
ASP_INLINE s32_ lh(const AspState *s, u32_ a) {
    return (s16_) lhu(s, a);
}
ASP_INLINE u32_ lw(const AspState *s, u32_ a) {
    return (lhu(s, a) << 16) | lhu(s, a + 2);
}
ASP_INLINE void sb(AspState *s, u32_ a, u32_ v) {
    s->dmem[a & 0xFFF] = (u8_) v;
}
ASP_INLINE void sh(AspState *s, u32_ a, u32_ v) {
    sb(s, a, v >> 8);
    sb(s, a + 1, v);
}
ASP_INLINE void sw(AspState *s, u32_ a, u32_ v) {
    sh(s, a, v >> 16);
    sh(s, a + 2, v);
}

/* ------------------------------------------------------------------- DMA */
/* SP DMA as the RSP performs it: DMEM and RDRAM addresses 8-aligned, the
 * length (len-1 in the register) rounded up to 8, optional rows and skip. */

static void dma_check(AspState *s, u32_ lenm1) {
    if ((lenm1 >> 12) != 0 && s->odd_dma++ == 0 && s->log) s->log("DMA with rows (len-1)", lenm1, 0);
}

static void dma_read(AspState *s, const AspBus *b, u32_ mem, u32_ dram, u32_ lenm1, int kind) {
    u32_ len = ((lenm1 & 0xFFF) | 7) + 1, rows = ((lenm1 >> 12) & 0xFF) + 1, skip = lenm1 >> 20;
    u8_ buf[0x1000];
    u32_ r, i;
    dma_check(s, lenm1);
    mem &= 0x1FF8;
    dram &= 0xFFFFF8;
    for (r = 0; r < rows; r++) {
        if (!(mem & 0x1000) && mem + len <= 0x1000) {
            b->read(b->ctx, dram, s->dmem + mem, len, kind); /* (no wrap: straight into DMEM) */
        } else {
            b->read(b->ctx, dram, buf, len, kind);
            if (!(mem & 0x1000)) /* (IMEM: not modelled; this microcode never loads it) */
                for (i = 0; i < len; i++) s->dmem[(mem + i) & 0xFFF] = buf[i];
        }
        mem = (mem & 0x1000) | ((mem + len) & 0xFFF);
        dram = (dram + len + skip) & 0xFFFFF8;
    }
}

static void dma_write(AspState *s, const AspBus *b, u32_ mem, u32_ dram, u32_ lenm1) {
    u32_ len = ((lenm1 & 0xFFF) | 7) + 1, rows = ((lenm1 >> 12) & 0xFF) + 1, skip = lenm1 >> 20;
    u8_ buf[0x1000];
    u32_ r, i;
    dma_check(s, lenm1);
    mem &= 0x1FF8;
    dram &= 0xFFFFF8;
    for (r = 0; r < rows; r++) {
        if (!(mem & 0x1000) && mem + len <= 0x1000) {
            b->write(b->ctx, dram, s->dmem + mem, len, ASP_DMA_DATA); /* (no wrap: straight from DMEM) */
        } else {
            if (mem & 0x1000) zero_bytes(buf, len);
            else
                for (i = 0; i < len; i++) buf[i] = s->dmem[(mem + i) & 0xFFF];
            b->write(b->ctx, dram, buf, len, ASP_DMA_DATA);
        }
        mem = (mem & 0x1000) | ((mem + len) & 0xFFF);
        dram = (dram + len + skip) & 0xFFFFF8;
    }
}

/* --------------------------------------------------------- vector unit */
/* Registers hold 8 lanes of 16 bits; register byte b is lane b/2, high byte
 * first (big-endian, as the loads and stores see them). */

typedef s16_ Vec[8];

ASP_INLINE void vcopy(s16_ *d, const s16_ *src) {
    int i;
    for (i = 0; i < 8; i++) d[i] = src[i];
}

ASP_INLINE u8_ vbyte(const s16_ *v, int b) {
    u16_ x = (u16_) v[(b >> 1) & 7];
    return (b & 1) ? (u8_) x : (u8_) (x >> 8);
}
ASP_INLINE void vsetbyte(s16_ *v, int b, u8_ x) {
    u16_ o = (u16_) v[(b >> 1) & 7];
    o = (b & 1) ? (u16_) ((o & 0xFF00) | x) : (u16_) ((o & 0x00FF) | (x << 8));
    v[(b >> 1) & 7] = (s16_) o;
}

/* element selector e (0..15) applied to lane i */
ASP_INLINE int esel(int e, int i) {
    if (e < 2) return i;
    if (e < 4) return (i & ~1) | (e & 1);
    if (e < 8) return (i & ~3) | (e & 3);
    return e & 7;
}

ASP_INLINE s64_ acc48(s64_ a) {
    return (s64_) ((unsigned long long) a << 16) >> 16;
}
ASP_INLINE u16_ acc_h(s64_ a) {
    return (u16_) (a >> 32);
}
ASP_INLINE u16_ acc_m(s64_ a) {
    return (u16_) (a >> 16);
}
ASP_INLINE u16_ acc_l(s64_ a) {
    return (u16_) a;
}

/* the accumulator read-out of the multiply instructions: the middle (slice 1)
 * or low (slice 0) 16 bits, clamped when the accumulator doesn't fit */
ASP_INLINE u16_ acc_sat(s64_ a, int slice, u16_ neg, u16_ pos) {
    s16_ h = (s16_) acc_h(a);
    s16_ m = (s16_) acc_m(a);
    if (h < 0) {
        if ((u16_) h != 0xFFFF || m >= 0) return neg;
    } else {
        if (h != 0 || m < 0) return pos;
    }
    return slice ? acc_m(a) : acc_l(a);
}

ASP_INLINE s16_ clamp16(s32_ x) {
    return x > 32767 ? 32767 : x < -32768 ? -32768 : (s16_) x;
}

enum { MULF, MACF, MUDL, MADL, MUDM, MADM, MUDN, MADN, MUDH, MADH };

ASP_INLINE void vmul(AspVU *u, int op, int vd, int vs, int vt, int e) {
    Vec t, r;
    int i;
    for (i = 0; i < 8; i++) t[i] = u->v[vt][esel(e, i)];
    for (i = 0; i < 8; i++) {
        s32_ sv = u->v[vs][i], x = t[i];
        s64_ a = u->acc[i];
        u16_ res;
        switch (op) {
            case MULF: a = (s64_) sv * x * 2 + 0x8000; break;
            case MACF: a += (s64_) sv * x * 2; break;
            case MUDL: a = (s64_) (((u32_) (u16_) sv * (u32_) (u16_) x) >> 16); break;
            case MADL: a += (s64_) (((u32_) (u16_) sv * (u32_) (u16_) x) >> 16); break;
            case MUDM: a = (s64_) sv * (u16_) x; break;
            case MADM: a += (s64_) sv * (u16_) x; break;
            case MUDN: a = (s64_) (u16_) sv * x; break;
            case MADN: a += (s64_) (u16_) sv * x; break;
            case MUDH: a = (s64_) (sv * x) * 65536; break;
            default: /* MADH */ a += (s64_) (sv * x) * 65536; break;
        }
        a = acc48(a);
        u->acc[i] = a;
        switch (op) {
            case MUDL:
            case MADL:
            case MUDN:
            case MADN: res = acc_sat(a, 0, 0x0000, 0xFFFF); break;
            default: res = acc_sat(a, 1, 0x8000, 0x7FFF); break;
        }
        r[i] = (s16_) res;
    }
    vcopy(u->v[vd], r);
}

#define VMULF(d, s_, t, e) vmul(u, MULF, d, s_, t, e)
#define VMACF(d, s_, t, e) vmul(u, MACF, d, s_, t, e)
#define VMUDL(d, s_, t, e) vmul(u, MUDL, d, s_, t, e)
#define VMUDM(d, s_, t, e) vmul(u, MUDM, d, s_, t, e)
#define VMADM(d, s_, t, e) vmul(u, MADM, d, s_, t, e)
#define VMUDN(d, s_, t, e) vmul(u, MUDN, d, s_, t, e)
#define VMADN(d, s_, t, e) vmul(u, MADN, d, s_, t, e)
#define VMUDH(d, s_, t, e) vmul(u, MUDH, d, s_, t, e)
#define VMADH(d, s_, t, e) vmul(u, MADH, d, s_, t, e)

/* VSAR: read out one slice of the accumulator (e 8 high, 9 middle, 10 low) */
ASP_INLINE void vsar(AspVU *u, int vd, int e) {
    int i;
    for (i = 0; i < 8; i++)
        u->v[vd][i] = (s16_) (e == 8 ? acc_h(u->acc[i]) : e == 9 ? acc_m(u->acc[i]) : e == 10 ? acc_l(u->acc[i]) : 0);
}
#define VSAR(d, e) vsar(u, d, e)

ASP_INLINE void set_accl(AspVU *u, int i, u16_ x) {
    u->acc[i] = (u->acc[i] & ~(s64_) 0xFFFF) | x;
}

/* VADD / VSUB: saturating, with the carry/borrow from VCO, which they clear */
ASP_INLINE void vaddsub(AspVU *u, int sub, int vd, int vs, int vt, int e) {
    Vec t, r;
    int i;
    for (i = 0; i < 8; i++) t[i] = u->v[vt][esel(e, i)];
    for (i = 0; i < 8; i++) {
        s32_ c = (u->vcol >> i) & 1;
        s32_ x = sub ? u->v[vs][i] - t[i] - c : u->v[vs][i] + t[i] + c;
        set_accl(u, i, (u16_) x);
        r[i] = clamp16(x);
    }
    u->vcol = u->vcoh = 0;
    vcopy(u->v[vd], r);
}
#define VADD(d, s_, t, e) vaddsub(u, 0, d, s_, t, e)
#define VSUB(d, s_, t, e) vaddsub(u, 1, d, s_, t, e)

/* VADDC: unsigned add, carry out to VCO */
ASP_INLINE void vaddc(AspVU *u, int vd, int vs, int vt, int e) {
    Vec t, r;
    int i;
    u16_ co = 0;
    for (i = 0; i < 8; i++) t[i] = u->v[vt][esel(e, i)];
    for (i = 0; i < 8; i++) {
        u32_ x = (u32_) (u16_) u->v[vs][i] + (u16_) t[i];
        set_accl(u, i, (u16_) x);
        r[i] = (s16_) (u16_) x;
        if (x >> 16) co |= 1 << i;
    }
    u->vcol = co;
    u->vcoh = 0;
    vcopy(u->v[vd], r);
}
#define VADDC(d, s_, t, e) vaddc(u, d, s_, t, e)

enum { L_AND, L_OR, L_XOR };
ASP_INLINE void vlogic(AspVU *u, int op, int vd, int vs, int vt, int e) {
    Vec t, r;
    int i;
    for (i = 0; i < 8; i++) t[i] = u->v[vt][esel(e, i)];
    for (i = 0; i < 8; i++) {
        r[i] = op == L_XOR ? (s16_) (u->v[vs][i] ^ t[i]) : op == L_OR ? (s16_) (u->v[vs][i] | t[i])
                                                                      : (s16_) (u->v[vs][i] & t[i]);
        set_accl(u, i, (u16_) r[i]);
    }
    vcopy(u->v[vd], r);
}
#define VAND(d, s_, t, e) vlogic(u, L_AND, d, s_, t, e)
#define VOR(d, s_, t, e) vlogic(u, L_OR, d, s_, t, e)
#define VXOR(d, s_, t, e) vlogic(u, L_XOR, d, s_, t, e)
#define VZERO(d) vlogic(u, L_XOR, d, d, d, 0)

/* VGE / VLT: signed max / min; on equal lanes VCO decides (both of its bits
 * set: "not equal"); the comparison goes to VCC, VCO is cleared */
ASP_INLINE void vselect(AspVU *u, int lt, int vd, int vs, int vt, int e) {
    Vec t, r;
    int i;
    u16_ cc = 0;
    for (i = 0; i < 8; i++) t[i] = u->v[vt][esel(e, i)];
    for (i = 0; i < 8; i++) {
        s16_ a = u->v[vs][i], b = t[i];
        int ne = ((u->vcol >> i) & 1) && ((u->vcoh >> i) & 1);
        int pass = lt ? (a < b || (a == b && ne)) : (a > b || (a == b && !ne));
        if (pass) cc |= 1 << i;
        r[i] = pass ? a : b;
        set_accl(u, i, (u16_) r[i]);
    }
    u->vccl = cc;
    u->vcch = 0;
    u->vcol = u->vcoh = 0;
    vcopy(u->v[vd], r);
}
#define VGE(d, s_, t, e) vselect(u, 0, d, s_, t, e)
#define VLT(d, s_, t, e) vselect(u, 1, d, s_, t, e)

/* VMOV vd[de], vt[e]: one lane of the selected vt; the accumulator's low
 * slice takes the whole selected vt */
ASP_INLINE void vmov(AspVU *u, int vd, int de, int vt, int e) {
    Vec t;
    int i;
    for (i = 0; i < 8; i++) t[i] = u->v[vt][esel(e, i)];
    for (i = 0; i < 8; i++) set_accl(u, i, (u16_) t[i]);
    u->v[vd][de & 7] = t[de & 7];
}
#define VMOV(d, de, t, e) vmov(u, d, de, t, e)

/* loads and stores (element = starting register byte).  With an even element and an even address every lane is
 * moved whole (its two bytes, high first, each address wrapped as before); otherwise byte by byte. */
ASP_INLINE void lqv(AspState *s, int vt, int e, u32_ a) {
    int end = 16 + e - (int) (a & 15), b;
    if (end > 16) end = 16;
    if (!((a | (u32_) e) & 1)) {
        for (b = e; b < end; b += 2, a += 2) s->vu.v[vt][b >> 1] = (s16_) lhu(s, a);
        return;
    }
    for (b = e; b < end; b++) vsetbyte(s->vu.v[vt], b, (u8_) lbu(s, a++));
}
ASP_INLINE void lrv(AspState *s, int vt, int e, u32_ a) {
    int b = 16 - ((int) (a & 15) - e);
    if (!((a | (u32_) e) & 1)) {
        a &= ~15u;
        for (; b < 16; b += 2, a += 2) s->vu.v[vt][(b >> 1) & 7] = (s16_) lhu(s, a);
        return;
    }
    a &= ~15u;
    for (; b < 16; b++) vsetbyte(s->vu.v[vt], b & 15, (u8_) lbu(s, a++));
}
ASP_INLINE void lnv(AspState *s, int vt, int e, u32_ a, int n) { /* lsv/llv/ldv */
    int b;
    if (!((a | (u32_) e) & 1)) {
        for (b = e; b < e + n; b += 2, a += 2) s->vu.v[vt][(b >> 1) & 7] = (s16_) lhu(s, a);
        return;
    }
    for (b = e; b < e + n; b++) vsetbyte(s->vu.v[vt], b & 15, (u8_) lbu(s, a++));
}
ASP_INLINE void snv(AspState *s, int vt, int e, u32_ a, int n) { /* ssv/slv/sdv */
    int b;
    if (!((a | (u32_) e) & 1)) {
        for (b = e; b < e + n; b += 2, a += 2) sh(s, a, (u16_) s->vu.v[vt][(b >> 1) & 7]);
        return;
    }
    for (b = e; b < e + n; b++) sb(s, a++, vbyte(s->vu.v[vt], b & 15));
}
ASP_INLINE void sqv(AspState *s, int vt, int e, u32_ a) {
    int end = e + (16 - (int) (a & 15)), b;
    if (!((a | (u32_) e) & 1)) {
        for (b = e; b < end; b += 2, a += 2) sh(s, a, (u16_) s->vu.v[vt][(b >> 1) & 7]);
        return;
    }
    for (b = e; b < end; b++) sb(s, a++, vbyte(s->vu.v[vt], b & 15));
}
#define LQV(vt, e, a) lqv(s, vt, e, a)
#define LRV(vt, e, a) lrv(s, vt, e, a)
#define LSV(vt, e, a) lnv(s, vt, e, a, 2)
#define LLV(vt, e, a) lnv(s, vt, e, a, 4)
#define LDV(vt, e, a) lnv(s, vt, e, a, 8)
#define SSV(vt, e, a) snv(s, vt, e, a, 2)
#define SLV(vt, e, a) snv(s, vt, e, a, 4)
#define SDV(vt, e, a) snv(s, vt, e, a, 8)
#define SQV(vt, e, a) sqv(s, vt, e, a)

static void mtc2(AspState *s, int vd, int e, u32_ x) {
    vsetbyte(s->vu.v[vd], e, (u8_) (x >> 8));
    if (e != 15) vsetbyte(s->vu.v[vd], e + 1, (u8_) x);
}
static s32_ mfc2(AspState *s, int vs, int e) {
    return (s16_) ((vbyte(s->vu.v[vs], e) << 8) | vbyte(s->vu.v[vs], (e + 1) & 15));
}
#define MTC2(vd, e, x) mtc2(s, vd, e, x)
#define MFC2(vs, e) mfc2(s, vs, e)

/* ------------------------------------------------------------- commands */
/* Each is the microcode's handler in its own order (IMEM address in the
 * comment); scalar registers keep the microcode's names. */

/* 0 (0xAE8), a gain: buf = sat16(sat16(buf * w1.lo) * w1.hi >> 16) over a
 * frame (the integer gain in the low half, the fraction in the high half) */
static void cmd_gain(AspState *s, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    s32_ v0 = FRAME;
    u32_ at = w0 + BUFBASE;
    MTC2(1, 0, w1);
    MTC2(1, 2, w1 >> 16);
    do {
        LQV(2, 0, at);
        v0 -= 16;
        at += 16;
        VMUDH(3, 2, 1, 8);
        VMUDM(3, 3, 1, 9);
        SQV(3, 0, at - 16);
    } while (v0 > 0);
}

/* 1 (0x43C), ADPCM: 9-byte frames (scale << 4 | predictor, 16 residuals of 4
 * bits) into 16-sample blocks with the LOADADPCM codebook.  w1: flags << 28
 * (1: start from zeros, 2: from SETLOOP's state), byte count << 16, the input's
 * alignment << 12, output buffer; w0: the 32-byte state.  The output starts with
 * the 16-sample state, decoding follows; the last 16 samples are saved. */
static void cmd_adpcm(AspState *s, const AspBus *bus, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    u32_ s7, at, s5, s4, t5, s6, s2, s0, t2, t6, t4, t3, t7;
    s32_ s1;

    LQV(31, 0, 0x60);
    s7 = (w1 >> 12) & 0xF;
    VZERO(25);
    VZERO(24);
    s7 += BUFBASE;
    VZERO(13);
    at = (w1 & 0xFFF) + BUFBASE;
    VZERO(14);
    VZERO(15);
    s5 = (w1 >> 16) & 0xFFF;
    VZERO(16);
    VZERO(17);
    s4 = w0 & 0xFFFFFF;
    VZERO(18);
    VZERO(19);
    t5 = w1 >> 28;
    s6 = s7 + 1;
    s2 = TABLE;
    if (t5 & 1) {
        VZERO(27);
        LDV(25, 0, 0x30);
        LDV(24, 8, 0x30);
        LDV(23, 0, 0x38);
        LDV(23, 8, 0x38);
        SQV(27, 0, at);
        SQV(27, 0, at + 16);
    } else {
        u32_ src = (t5 & 2) ? lw(s, 0xFFC) : s4;
        dma_read(s, bus, at, src, 31, (t5 & 2) ? ASP_DMA_LOOP_STATE : ASP_DMA_DATA);
        LDV(25, 0, 0x30);
        LDV(24, 8, 0x30);
        LDV(23, 0, 0x38);
        LDV(23, 8, 0x38);
        LQV(27, 0, at + 16);
    }
    at += 32;
    if (s5 != 0) {
        LDV(12, 0, s6);
        t2 = lbu(s, s7);
        t5 = 12;
        t4 = 1;
        t6 = (t2 & 0xF) << 5;
        VAND(10, 25, 12, 8);
        s0 = t6 + s2;
        VAND(9, 24, 12, 9);
        s1 = (s32_) (t2 >> 4);
        VAND(8, 25, 12, 10);
        s1 = (s32_) t5 - s1;
        VAND(7, 24, 12, 11);
        t5 = (u32_) (s1 - 1);
        t4 <<= 15;
        t3 = t4 >> (t5 & 31);
        MTC2(22, 0, t3);
        LQV(21, 0, s0);
        LQV(20, 0, s0 + 16);
        s0 -= 2;
        LRV(19, 0, s0 + 32);
        s0 -= 2;
        LRV(18, 0, s0 + 32);
        s0 -= 2;
        LRV(17, 0, s0 + 32);
        s0 -= 2;
        LRV(16, 0, s0 + 32);
        s0 -= 2;
        LRV(15, 0, s0 + 32);
        s0 -= 2;
        LRV(14, 0, s0 + 32);
        s0 -= 2;
        LRV(13, 0, s0 + 32);
        do {
            s6 += 9;
            VMUDN(30, 10, 23, 0);
            s7 += 9;
            VMADN(30, 9, 23, 0);
            t2 = lbu(s, s7);
            VMUDN(29, 8, 23, 0);
            LDV(12, 0, s6);
            VMADN(29, 7, 23, 0);
            t5 = 12;
            if (s1 > 0) {
                VMUDM(30, 30, 22, 8);
                VMUDM(29, 29, 22, 8);
            }
            t6 = (t2 & 0xF) << 5;
            VMUDH(11, 21, 27, 14);
            s0 = t6 + s2;
            VMADH(11, 20, 27, 15);
            VMADH(11, 19, 30, 8);
            VMADH(11, 18, 30, 9);
            s1 = (s32_) (t2 >> 4);
            VMADH(11, 17, 30, 10);
            VMADH(11, 16, 30, 11);
            s1 = (s32_) t5 - s1;
            VMADH(28, 15, 30, 12);
            t5 = (u32_) (s1 - 1);
            VMADH(11, 14, 30, 13);
            VMADH(11, 13, 30, 14);
            VMADH(11, 30, 31, 11);
            t3 = t4 >> (t5 & 31);
            VSAR(26, 9);
            MTC2(22, 0, t3);
            VSAR(28, 8);
            VAND(10, 25, 12, 8);
            VAND(9, 24, 12, 9);
            VAND(8, 25, 12, 10);
            VAND(7, 24, 12, 11);
            VMUDN(11, 26, 31, 9);
            VMADH(28, 28, 31, 9);
            VMUDH(11, 19, 29, 8);
            t7 = s0 - 2;
            VMADH(11, 18, 29, 9);
            LRV(19, 0, t7 + 32);
            VMADH(11, 17, 29, 10);
            t7 -= 2;
            VMADH(11, 16, 29, 11);
            LRV(18, 0, t7 + 32);
            VMADH(11, 15, 29, 12);
            t7 -= 2;
            VMADH(11, 14, 29, 13);
            LRV(17, 0, t7 + 32);
            VMADH(11, 13, 29, 14);
            t7 -= 2;
            VMADH(11, 29, 31, 11);
            LRV(16, 0, t7 + 32);
            VMADH(11, 21, 28, 14);
            t7 -= 2;
            VMADH(11, 20, 28, 15);
            LRV(15, 0, t7 + 32);
            VSAR(26, 9);
            t7 -= 2;
            VSAR(27, 8);
            LRV(14, 0, t7 + 32);
            t7 -= 2;
            LRV(13, 0, t7 + 32);
            LQV(21, 0, s0);
            VMUDN(11, 26, 31, 9);
            LQV(20, 0, s0 + 16);
            VMADH(27, 27, 31, 9);
            s5 -= 32;
            SQV(28, 0, at);
            at += 32;
            SQV(27, 0, at - 16);
        } while ((s32_) s5 > 0);
    }
    at -= 32;
    dma_write(s, bus, at, s4, 31);
}

/* 14 (0x6EC), a filter with the LOADADPCM table.  When the table's first word
 * is zero (n_audio's low-pass: row 0 zero), the two-pole filter at 0x96C:
 * row 1 scaled by gain * 4 / 65536 in DMEM, out = sat16(sum >> 14), state the
 * last 4 outputs; the buffer is 0x500, or 0x670 when w1's top byte is not
 * zero; w0: gain (low half), and the microcode reads its "no state" flag from
 * bit 14 of the gain (it tests bit 16 of w0 << 2).  Otherwise the second-order
 * filter at 0x700 on the buffer at w0's low half: y = x*c0 + x1*c1 + x2*c0
 * (doubled feedback taps from the table's second row), state 2 inputs and 2
 * outputs, flag (w0 >> 16) & 1 = no state; with c1 and c2 (the table's words 1
 * and 2) zero only the state is written. */
static void polef_two_pole(AspState *s, const AspBus *bus, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    u32_ s3, s4, s7, k0, v0, s6, at;
    s3 = w1 >> 24;
    s4 = TABLE;
    VZERO(21);
    s7 = s3 ? BUFBASE + FRAME : BUFBASE;
    LQV(28, 0, s4 + 16);
    VZERO(22);
    MTC2(18, 10, w0);
    VZERO(23);
    k0 = w0 << 2;
    VZERO(24);
    MTC2(20, 0, k0);
    VZERO(25);
    v0 = w1 & 0xFFFFFF;
    VZERO(26);
    VZERO(27);
    MTC2(18, 0, 4);
    s6 = FRAME;
    VMUDM(20, 28, 20, 8);
    s3 = (k0 >> 16) & 1;
    SQV(20, 0, s4 + 16);
    at = SCRATCH;
    if (!s3) {
        dma_read(s, bus, at, v0, 7, ASP_DMA_DATA);
        s4 -= 2;
        LRV(27, 0, s4 + 32);
        s4 -= 2;
        LRV(26, 0, s4 + 32);
        s4 -= 2;
        LRV(25, 0, s4 + 32);
        s4 -= 2;
        LRV(24, 0, s4 + 32);
        s4 -= 2;
        LRV(23, 0, s4 + 32);
        s4 -= 2;
        LRV(22, 0, s4 + 32);
        s4 -= 2;
        LRV(21, 0, s4 + 32);
        LDV(30, 8, at);
    } else {
        s4 -= 2;
        VZERO(30);
        LRV(27, 0, s4 + 32);
        s4 -= 2;
        LRV(26, 0, s4 + 32);
        s4 -= 2;
        LRV(25, 0, s4 + 32);
        s4 -= 2;
        LRV(24, 0, s4 + 32);
        s4 -= 2;
        LRV(23, 0, s4 + 32);
        s4 -= 2;
        LRV(22, 0, s4 + 32);
        s4 -= 2;
        LRV(21, 0, s4 + 32);
    }
    LQV(31, 0, s7);
    for (;;) {
        VMUDH(20, 28, 30, 15);
        VMADH(20, 27, 31, 8);
        s6 -= 16;
        VMADH(20, 26, 31, 9);
        VMADH(20, 25, 31, 10);
        SQV(30, 0, s7 - 16); /* the previous block's output (first time: what v30 held) */
        VMADH(20, 24, 31, 11);
        VMADH(30, 23, 31, 12);
        VMADH(20, 22, 31, 13);
        VMADH(20, 21, 31, 14);
        VMADH(20, 31, 18, 13);
        LQV(31, 0, s7 + 16);
        VSAR(29, 9);
        VSAR(30, 8);
        VMUDN(20, 29, 18, 8);
        VMADH(30, 30, 18, 8);
        s7 += 16;
        if ((s32_) s6 <= 0) break;
    }
    at = s7 - 8;
    SQV(30, 0, s7 - 16);
    dma_write(s, bus, at, v0, 7);
}

static void cmd_polef(AspState *s, const AspBus *bus, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    u32_ s4 = TABLE, s7, v0, s5, s3, s6, s0, s2, at;
    VZERO(26);
    if (lw(s, s4) == 0) {
        polef_two_pole(s, bus, w0, w1);
        return;
    }
    s7 = w0 + BUFBASE;
    LDV(18, 0, s4);
    VZERO(25);
    v0 = w1;
    s5 = s7 - 4;
    s3 = s7 - 2;
    VZERO(24);
    VZERO(23);
    VZERO(22);
    s6 = FRAME;
    VZERO(21);
    s0 = (w0 >> 16) & 1;
    VZERO(20);
    VZERO(19);
    s2 = lw(s, s4 + 2);
    at = SCRATCH;
    if (!s0) {
        dma_read(s, bus, at, v0, 7, ASP_DMA_DATA);
        LLV(26, 0, s4 + 16);
        LDV(25, 0, s4 + 14);
        LLV(24, 4, s4 + 16);
        LDV(23, 4, s4 + 14);
        LLV(22, 8, s4 + 16);
        LDV(21, 8, s4 + 14);
        LLV(20, 12, s4 + 16);
        LSV(19, 14, s4 + 16);
        LSV(19, 0, s4 + 18);
        LLV(15, 0, at);
        LLV(28, 12, at + 4);
        if (s2 == 0) goto bypass;
        LSV(11, 0, at + 2);
    } else {
        LLV(26, 0, s4 + 16);
        VZERO(15);
        LDV(25, 0, s4 + 14);
        VZERO(11);
        LLV(24, 4, s4 + 16);
        VZERO(28);
        LDV(23, 4, s4 + 14);
        LLV(22, 8, s4 + 16);
        LDV(21, 8, s4 + 14);
        LLV(20, 12, s4 + 16);
        LSV(19, 14, s4 + 16);
        LSV(19, 0, s4 + 18);
        if (s2 == 0) goto bypass;
    }
    /* 0x82C */
    LQV(30, 0, s7);
    LRV(11, 0, s3 + 16);
    LRV(15, 0, s5 + 16);
    VMULF(30, 30, 18, 8);
    VMULF(11, 11, 18, 9);
    VMULF(15, 15, 18, 8);
    VMULF(16, 19, 28, 14);
    VADD(31, 30, 11, 0);
    VADD(16, 16, 16, 0);
    VADD(31, 31, 15, 0);
    for (;;) {
        VMULF(17, 26, 28, 15);
        VADD(27, 16, 31, 8);
        VMOV(29, 15, 28, 15);
        s6 -= 16;
        VADD(17, 17, 17, 0);
        VADD(28, 27, 17, 0);
        VADD(27, 17, 31, 9);
        VMULF(16, 25, 28, 8);
        VOR(14, 29, 29, 0);
        LQV(11, 0, s3 + 16);
        VMOV(29, 8, 28, 8);
        VADD(16, 16, 16, 0);
        VADD(28, 27, 16, 0);
        VADD(27, 16, 31, 10);
        VMULF(17, 24, 28, 9);
        LRV(11, 0, s3 + 32);
        VMOV(29, 9, 28, 9);
        if (s2 == 0) SQV(14, 0, s7 - 16); /* the previous block's output */
        VADD(17, 17, 17, 0);
        VADD(28, 27, 17, 0);
        s2 = 0;
        VADD(27, 17, 31, 11);
        VMULF(16, 23, 28, 10);
        VMOV(29, 10, 28, 10);
        VMULF(11, 11, 18, 9);
        LQV(30, 0, s7 + 16);
        VADD(16, 16, 16, 0);
        VADD(28, 27, 16, 0);
        VADD(27, 16, 31, 12);
        VMULF(17, 22, 28, 11);
        VMOV(29, 11, 28, 11);
        VADD(17, 17, 17, 0);
        LQV(15, 0, s5 + 16);
        VMULF(30, 30, 18, 8);
        VADD(28, 27, 17, 0);
        VADD(27, 17, 31, 13);
        VMULF(16, 21, 28, 12);
        VMOV(29, 12, 28, 12);
        VADD(16, 16, 16, 0);
        LRV(15, 0, s5 + 32);
        VADD(11, 11, 30, 0);
        VADD(28, 27, 16, 0);
        VADD(27, 16, 31, 14);
        VMULF(17, 20, 28, 13);
        VMOV(29, 13, 28, 13);
        VMULF(13, 15, 18, 8);
        VADD(17, 17, 17, 0);
        VADD(28, 27, 17, 0);
        VADD(27, 17, 31, 15);
        VMULF(16, 19, 28, 14);
        s5 += 16;
        VMOV(29, 14, 28, 14);
        s3 += 16;
        VADD(31, 11, 13, 0);
        VADD(16, 16, 16, 0);
        VADD(28, 27, 16, 0);
        s7 += 16;
        if ((s32_) s6 <= 0) break;
    }
    VMOV(29, 15, 28, 15);
    goto done;
bypass: /* 0x80C */
    LQV(30, 0, s7);
    LRV(15, 0, s5 + 16);
    VSUB(31, 30, 15, 0);
    VMULF(16, 19, 28, 14);
    VMULF(31, 31, 18, 8);
    VADD(16, 16, 16, 0);
    VMOV(29, 15, 28, 15);
done: /* 0x944 */
    VOR(14, 29, 29, 0);
    SLV(15, 0, at);
    SLV(29, 12, at + 4);
    SQV(14, 0, s7 - 16);
    dma_write(s, bus, at, v0, 7);
}

/* 5 (0xB20), RESAMPLE: 4-tap polyphase resampler over a frame of output.
 * w1: first << 30 (1: zero state), pitch << 14 (UQ1.15), input offset << 2,
 * output select (0: 0x500, else 0x670); w0: the 16-byte state (4 samples and
 * the position's fraction), whose samples go just before the input.  Output n
 * uses the 4 samples at position frac + pitch*2*n (16.16) and filter phase
 * (position & 0xFFFF) >> 10 of the table at DMEM 0x0C0. */
static void cmd_resample(AspState *s, const AspBus *bus, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    u32_ v0, s5, at, s4, s6, a0, s7;
    u32_ r_s5, r_t5, r_s1, r_t1, r_s4, r_t4, r_s0, r_t0, r_s3, r_t3, r_t7, r_a3, r_s2, r_t2, r_t6, r_a2;

    v0 = w0 & 0xFFFFFF;
    VZERO(23);
    s5 = w1 >> 30;
    at = SCRATCH;
    s4 = ((w1 >> 2) & 0xFFF) + BUFBASE - 8;
    if (s5 == 0) {
        dma_read(s, bus, at, v0, 15, ASP_DMA_DATA);
        LQV(31, 0, 0x50);
        LQV(25, 0, 0x40);
        LDV(19, 0, at);
        LSV(24, 14, at + 8);
    } else {
        LQV(31, 0, 0x50);
        VZERO(19);
        LQV(25, 0, 0x40);
        VZERO(24);
    }
    MTC2(21, 4, s4);
    MTC2(21, 6, 0xC0);
    VSUB(25, 25, 31, 0);
    MTC2(21, 8, w1 >> 14);
    MTC2(21, 10, 0x40);
    VSUB(25, 25, 31, 0);
    LQV(30, 0, 0x60);
    LQV(29, 0, 0x70);
    LQV(28, 0, 0x80);
    VMUDM(24, 31, 24, 15);
    LQV(27, 0, 0x90);
    VMADM(23, 25, 21, 12);
    LQV(26, 0, 0xA0);
    VMADN(24, 31, 30, 8);
    SDV(19, 0, s4);
    LQV(25, 0, 0x40);
    VMUDN(22, 31, 21, 10);
    s6 = FRAME;
    VMADN(22, 23, 30, 10);
    a0 = w1 & 3;
    VMUDL(20, 24, 21, 13);
    s7 = a0 ? BUFBASE + FRAME : BUFBASE;
    SSV(24, 7, at + 8);
    VMUDN(20, 20, 30, 12);
    SQV(22, 0, 0xFB0);
    VMADN(20, 31, 21, 11);
    SQV(20, 0, 0xFC0);
#define LOADADDRS()                                                                                                     \
    r_s5 = (u32_) lh(s, 0xFB0), r_t5 = (u32_) lh(s, 0xFC0), r_s1 = (u32_) lh(s, 0xFB8), r_t1 = (u32_) lh(s, 0xFC8),    \
    r_s4 = (u32_) lh(s, 0xFB2), r_t4 = (u32_) lh(s, 0xFC2), r_s0 = (u32_) lh(s, 0xFBA), r_t0 = (u32_) lh(s, 0xFCA),    \
    r_s3 = (u32_) lh(s, 0xFB4), r_t3 = (u32_) lh(s, 0xFC4), r_t7 = (u32_) lh(s, 0xFBC), r_a3 = (u32_) lh(s, 0xFCC),    \
    r_s2 = (u32_) lh(s, 0xFB6), r_t2 = (u32_) lh(s, 0xFC6), r_t6 = (u32_) lh(s, 0xFBE), r_a2 = (u32_) lh(s, 0xFCE)
    LOADADDRS();
    for (;;) {
        LDV(19, 0, r_s5);
        VMUDM(24, 31, 24, 15);
        LDV(18, 0, r_t5);
        VMADH(24, 31, 23, 15);
        LDV(19, 8, r_s1);
        VMADM(23, 25, 21, 12);
        LDV(18, 8, r_t1);
        VMADN(24, 31, 30, 8);
        LDV(17, 0, r_s4);
        VMUDN(22, 31, 21, 10);
        LDV(16, 0, r_t4);
        LDV(17, 8, r_s0);
        VMADN(22, 23, 30, 10);
        LDV(16, 8, r_t0);
        VMUDL(20, 24, 21, 13);
        LDV(15, 0, r_s3);
        LDV(14, 0, r_t3);
        LDV(15, 8, r_t7);
        LDV(14, 8, r_a3);
        VMUDN(20, 20, 30, 12);
        LDV(13, 0, r_s2);
        VMADN(20, 31, 21, 11);
        LDV(12, 0, r_t2);
        LDV(13, 8, r_t6);
        VMULF(11, 19, 18, 0);
        LDV(12, 8, r_a2);
        VMULF(10, 17, 16, 0);
        SQV(22, 0, 0xFB0);
        VMULF(9, 15, 14, 0);
        SQV(20, 0, 0xFC0);
        LOADADDRS();
        VMULF(8, 13, 12, 0);
        VADD(11, 11, 11, 3);
        VADD(10, 10, 10, 3);
        VADD(9, 9, 9, 3);
        VADD(8, 8, 8, 3);
        VADD(11, 11, 11, 6);
        VADD(10, 10, 10, 6);
        VADD(9, 9, 9, 6);
        VADD(8, 8, 8, 6);
        VMUDN(7, 29, 11, 4);
        VMADN(7, 28, 10, 4);
        VMADN(7, 27, 9, 4);
        VMADN(7, 26, 8, 4);
        s6 -= 16;
        SQV(7, 0, s7);
        if ((s32_) s6 <= 0) break;
        s7 += 16;
    }
#undef LOADADDRS
    LDV(19, 0, r_s5);
    SSV(24, 0, at + 8);
    SDV(19, 0, at);
    dma_write(s, bus, at, v0, 15);
}

/* 3 (0xD84), ENVMIXER: the frame at 0x500 mixed into the dry pair (0x9E0 left,
 * 0xB50 right) and the wet pair (0xCC0, 0xE30), each side's volume ramping by
 * its rate to its target (clamped: signed min while the rate is >= 0, else
 * max), times the dry and wet gains; bit 0 of the low word of the parameters
 * at 0xFEC/0xFEE inverts a side's input.  Flag (w0 >> 16) & 1: start (take the
 * volumes and the left volume's low word from SETVOL, the right one from w0's
 * low half); else the 80-byte state (w1) holds the volumes and the parameters. */
static void cmd_envmixer(AspState *s, const AspBus *bus, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    u32_ v0, t6, t7, at, s0, s5, s4, s3, s2, t8 = SCRATCH;
    s32_ s1, s6, s7;

    v0 = w1 & 0xFFFFFF;
    LQV(31, 0, 0x50);
    LQV(10, 0, 0x60);
    LQV(30, 0, 0xB0);
    VZERO(0);
    t6 = w0 >> 16;
    t7 = t6 & 1;
    at = t8;
    if (!t7) {
        dma_read(s, bus, at, v0, 79, ASP_DMA_DATA);
        LQV(20, 0, t8);
        LQV(21, 0, t8 + 16);
        LQV(18, 0, t8 + 32);
        LQV(19, 0, t8 + 48);
    }
    LQV(24, 0, t8 + 64);
    s0 = BUFBASE;
    s5 = 0x9E0;
    s4 = 0xB50;
    s3 = 0xCC0;
    s2 = 0xE30;
    s1 = FRAME;
    s6 = MFC2(24, 8);
    VAND(9, 31, 24, 14);
    VAND(8, 31, 24, 15);
    VSUB(9, 0, 9, 0);
    VSUB(8, 0, 8, 0);
    VXOR(8, 8, 9, 0);
    s7 = MFC2(24, 2);
    if (t7) {
        VZERO(20);
        LSV(20, 14, t8 + 80);
        VZERO(21);
        LQV(17, 0, s0);
        VZERO(18);
        MTC2(18, 14, w0);
        VMUDL(23, 30, 24, 10);
        LQV(29, 0, s5);
        VMADN(23, 30, 24, 9);
        LQV(27, 0, s3);
        VMADH(20, 31, 20, 15);
        LQV(28, 0, s4);
        VMADN(21, 31, 0, 8);
        VZERO(19);
        if (s7 < 0) VGE(20, 20, 24, 8);
        else VLT(20, 20, 24, 8);
        VXOR(17, 9, 17, 0);
        VMUDL(23, 30, 24, 13);
        LQV(26, 0, s2);
        VMADN(23, 30, 24, 12);
        s1 -= 16;
        VMADH(18, 31, 18, 15);
        s0 += 16;
        VMADN(19, 31, 0, 8);
        VMULF(16, 20, 24, 14);
        VMULF(15, 20, 24, 15);
        if (s6 < 0) VGE(18, 18, 24, 11);
        else VLT(18, 18, 24, 11);
        VMULF(29, 29, 10, 13);
        VMACF(29, 17, 16, 0);
        VMULF(27, 27, 10, 13);
        VMACF(27, 17, 15, 0);
        VXOR(17, 8, 17, 0);
        VMULF(16, 18, 24, 14);
        VMULF(15, 18, 24, 15);
        SQV(29, 0, s5);
        VMULF(28, 28, 10, 13);
        s5 += 16;
        VMACF(28, 17, 16, 0);
        SQV(27, 0, s3);
        VMULF(26, 26, 10, 13);
        s3 += 16;
        VMACF(26, 17, 15, 0);
        SQV(28, 0, s4);
        s4 += 16;
        SQV(26, 0, s2);
        s2 += 16;
    }
    /* 0xEDC */
    VADDC(21, 21, 24, 10);
    VADD(20, 20, 24, 9);
    for (;;) {
        LQV(29, 0, s5);
        VADDC(19, 19, 24, 13);
        LQV(17, 0, s0);
        VADD(18, 18, 24, 12);
        if (s7 < 0) VGE(20, 20, 24, 8);
        else VLT(20, 20, 24, 8);
        VXOR(17, 9, 17, 0);
        LQV(27, 0, s3);
        if (s6 < 0) VGE(18, 18, 24, 11);
        else VLT(18, 18, 24, 11);
        VMULF(16, 20, 24, 14);
        SQV(20, 0, t8);
        VMULF(15, 20, 24, 15);
        SQV(21, 0, t8 + 16);
        VMULF(29, 29, 10, 13);
        VMACF(29, 17, 16, 0);
        LQV(28, 0, s4);
        VMULF(27, 27, 10, 13);
        LQV(26, 0, s2);
        VMACF(27, 17, 15, 0);
        VXOR(17, 8, 17, 0);
        s1 -= 16;
        VADDC(21, 21, 24, 10);
        s0 += 16;
        VADD(20, 20, 24, 9);
        SQV(29, 0, s5);
        VMULF(16, 18, 24, 14);
        s5 += 16;
        VMULF(15, 18, 24, 15);
        SQV(27, 0, s3);
        VMULF(28, 28, 10, 13);
        s3 += 16;
        VMACF(28, 17, 16, 0);
        VMULF(26, 26, 10, 13);
        VMACF(26, 17, 15, 0);
        SQV(28, 0, s4);
        s4 += 16;
        SQV(26, 0, s2);
        if (s1 <= 0) break;
        s2 += 16;
    }
    SQV(18, 0, t8 + 32);
    SQV(19, 0, t8 + 48);
    SQV(24, 0, t8 + 64);
    dma_write(s, bus, at, v0, 79);
}

/* 12 (0xFB0), MIXER: out = sat16((out*0x7FFF*2 + 0x8000 + in*gain*2) >> 16)
 * over a frame; w0's low half is the gain, w1 is in << 16 | out */
static void cmd_mixer(AspState *s, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    u32_ s6, s7;
    s32_ s5;
    LQV(31, 0, 0x60);
    s6 = (w1 & 0xFFFF) + BUFBASE;
    LQV(28, 0, s6);
    s7 = (w1 >> 16) + BUFBASE;
    LQV(29, 0, s7);
    MTC2(30, 0, w0);
    s5 = FRAME;
    do {
        VMULF(27, 28, 31, 13);
        s5 -= 16;
        s7 += 16;
        s6 += 16;
        VMACF(27, 29, 30, 8);
        LQV(28, 0, s6);
        LQV(29, 0, s7);
        SQV(27, 0, s6 - 16);
    } while (s5 > 0);
}

/* 13 (0x358), INTERLEAVE: the dry pair (0x9E0 left, 0xB50 right) into L,R
 * pairs at 0x500, one frame per channel */
static void cmd_interleave(AspState *s) {
    s32_ at = FRAME;
    u32_ a0 = BUFBASE, v0 = 0x9E0, v1 = 0xB50;
    int k;
    do {
        LQV(1, 0, v0);
        LQV(2, 0, v1);
        at -= 16;
        v0 += 16;
        v1 += 16;
        for (k = 0; k < 8; k++) {
            SSV(1, 2 * k, a0 + 4 * k);
            SSV(2, 2 * k, a0 + 4 * k + 2);
        }
        a0 += 32;
    } while (at > 0);
}

/* 2 (0x240), CLEARBUFF: w1's low half bytes at w0's low half (16 at least) */
static void cmd_clearbuff(AspState *s, u32_ w0, u32_ w1) {
    AspVU *u = &s->vu;
    s32_ v0 = (s32_) (w1 & 0xFFFF);
    u32_ at;
    VZERO(1);
    at = (w0 & 0xFFFF) + BUFBASE;
    do {
        SDV(1, 0, at);
        SDV(1, 0, at + 8);
        v0 -= 16;
        at += 16;
    } while (v0 > 0);
}

/* 10 (0x3CC), DMEMMOVE: w1's low half bytes from w0's low half to w1's high
 * half (16 at least) */
static void cmd_dmemmove(AspState *s, u32_ w0, u32_ w1) {
    s32_ at = (s32_) (w1 & 0xFFFF);
    u32_ v0 = (w0 & 0xFFFF) + BUFBASE, v1 = (w1 >> 16) + BUFBASE;
    do {
        LDV(1, 0, v0);
        LDV(2, 0, v0 + 8);
        at -= 16;
        v0 += 16;
        SDV(1, 0, v1);
        SDV(2, 0, v1 + 8);
        v1 += 16;
    } while (at > 0);
}

/* 9 (0x310), SETVOL: flag 4 with 2 also sets 0xFF0, 0xFEC, 0xFEE; flag 4 sets
 * 0xFE6-0xFEA; every call sets 0xFE0-0xFE4 (w0's low half, w1's halves) */
static void cmd_setvol(AspState *s, u32_ w0, u32_ w1) {
    u32_ f = w0 >> 16;
    if (f & 4) {
        if (f & 2) {
            sh(s, 0xFF0, w0);
            sh(s, 0xFEC, w1 >> 16);
            sh(s, 0xFEE, w1);
        }
        sh(s, 0xFE6, w0);
        sh(s, 0xFE8, w1 >> 16);
        sh(s, 0xFEA, w1);
    }
    sh(s, 0xFE0, w0);
    sh(s, 0xFE2, w1 >> 16);
    sh(s, 0xFE4, w1);
}

/* ------------------------------------------------------------ dispatch */

void asp_init(AspState *s) {
    zero_bytes(s, sizeof *s);
}

void asp_run_task(AspState *s, const AspBus *bus, const AspTask *t) {
    u32_ gp, sp, w0, w1, cmd, i;
    s32_ k1, s8, n;

    s->tasks++;
    /* osSpTaskLoad: the OSTask into DMEM 0xFC0; rspboot stores its a0 over the
     * boot address word (0: the previous task ended in a DMA wait) and loads
     * ucode_data into DMEM 0 */
    for (i = 0; i < 16; i++) sw(s, 0xFC0 + 4 * i, t->w[i]);
    sw(s, 0xFC8, 0);
    if (t->w[ASP_T_UCODE_DATA_SIZE] != 0)
        dma_read(s, bus, 0, t->w[ASP_T_UCODE_DATA], (t->w[ASP_T_UCODE_DATA_SIZE] - 1) & 0xFFF, ASP_DMA_UCODE_DATA);
    /* the microcode's start: two words of its data relocated by its address, ucode_data at 0xFF8 */
    sw(s, 0x0, lw(s, 0x0) + t->w[ASP_T_UCODE]);
    sw(s, 0x8, lw(s, 0x8) + t->w[ASP_T_UCODE]);
    sw(s, 0xFF8, t->w[ASP_T_UCODE_DATA]);
    gp = t->w[ASP_T_DATA_PTR];
    k1 = (s32_) t->w[ASP_T_DATA_SIZE];
    /* An empty list would make the microcode fetch with a length of -1 (a DMA
     * of 256 rows over all of DMEM) and run one arbitrary command: none run. */
    if (k1 <= 0) {
        if (s->empty_tasks++ == 0 && s->log) s->log("empty command list (task)", s->tasks, 0);
        return;
    }
    for (;;) {
        /* fetch up to 0x140 bytes of commands */
        n = k1 > 0x140 ? 0x140 : k1;
        s8 = n;
        dma_read(s, bus, CMDBUF, gp, (u32_) (n - 1), ASP_DMA_CMDLIST);
        sp = CMDBUF;
        do {
            w0 = lw(s, sp);
            w1 = lw(s, sp + 4);
            gp += 8;
            k1 -= 8;
            cmd = (w0 >> 24) & 0x7F;
            s->cmds++;
            if (cmd < 16) s->cmd_count[cmd]++;
            switch (cmd) {
                case 0: cmd_gain(s, w0, w1); break;
                case 1: cmd_adpcm(s, bus, w0, w1); break;
                case 2: cmd_clearbuff(s, w0, w1); break;
                case 3: cmd_envmixer(s, bus, w0, w1); break;
                case 4: /* LOADBUFF: count << 12 | buffer; w1 the address */
                    if ((w0 >> 12) & 0xFFF)
                        dma_read(s, bus, (w0 & 0xFFF) + BUFBASE, w1 & 0xFFFFFF, ((w0 >> 12) & 0xFFF) - 1, ASP_DMA_DATA);
                    break;
                case 5: cmd_resample(s, bus, w0, w1); break;
                case 6: /* SAVEBUFF */
                    if ((w0 >> 12) & 0xFFF)
                        dma_write(s, bus, (w0 & 0xFFF) + BUFBASE, w1 & 0xFFFFFF, ((w0 >> 12) & 0xFFF) - 1);
                    break;
                case 8: /* two words for the overlay (unused by the game) */
                    sw(s, 0xFF4, w1 & 0xFFFFFF);
                    sw(s, 0xFF0, w0 & 0xFFFFFF);
                    break;
                case 9: cmd_setvol(s, w0, w1); break;
                case 10: cmd_dmemmove(s, w0, w1); break;
                case 11: /* LOADADPCM: w0's low half bytes to DMEM 0x400 */
                    dma_read(s, bus, TABLE, w1 & 0xFFFFFF, (w0 & 0xFFFF) - 1, ASP_DMA_TABLE);
                    break;
                case 12: cmd_mixer(s, w0, w1); break;
                case 13: cmd_interleave(s); break;
                case 14: cmd_polef(s, bus, w0, w1); break;
                case 15: /* SETLOOP */
                    sw(s, 0xFFC, w1 & 0xFFFFFF);
                    break;
                default:
                    /* 7 loads an overlay into IMEM (unused by the game); others jump through data past the table */
                    if (s->bad_cmds++ == 0 && s->log) s->log("unknown command", w0, w1);
                    break;
            }
            s8 -= 8;
            sp += 8;
        } while (s8 > 0);
        if (k1 <= 0) break;
    }
}
