/* C for the main segment's hand-written assembly (49700/49800, 737F0, 74A80:
 * docs/port.md), for the port only: the matching build keeps the assembly.
 * Written from the ROM's assembly as the boot reaches each function; each one
 * says what it was checked against.  Compiled with the game's headers and
 * flags (port/tools/stage2.py). */
#include "ultra64.h"

/* cvt.w.s in the default rounding mode (to nearest, ties to even); out of range
 * (or NaN) gives 0x7FFFFFFF, the R4300's result with the invalid-operation
 * trap disabled */
static s32 cvt_w_s(f32 f) {
    s32 i;
    if (!(f > -2147483648.0f && f < 2147483648.0f)) return 0x7FFFFFFF;
    i = (s32) f;
    f32 frac = f - (f32) i;
    if (frac > 0.5f || (frac == 0.5f && (i & 1))) i++;
    else if (frac < -0.5f || (frac == -0.5f && (i & 1))) i--;
    return i;
}

/* ---- 16-bit angles ---------------------------------------------------------- */

extern f32 D_800A7D94[]; /* sine of 0..0x4000 in 0x401 steps of 16 */
extern s16 D_800A8D98[]; /* arctangent of 0..1 in 0x800 steps, as 16-bit angles */

/* 0x80049C34: the sine of a 16-bit angle, from the quarter-wave table (the
 * second quadrant reads it backwards, rounding the index up). */
f32 func_80049C34(s32 angle) {
    u32 i = ((u32) angle >> 4) & 0x3FF;
    f32 f;
    if (angle & 0x4000) {
        if (angle & 0xF) i++;
        i = 0x400 - i;
    }
    f = D_800A7D94[i];
    if (angle & 0x8000) f = -f;
    return f;
}

/* 0x80049C30: the cosine (falls into the sine with the angle + 0x4000). */
f32 func_80049C30(s32 angle) {
    return func_80049C34(angle + 0x4000);
}

/* 0x80049C84: the 16-bit angle of (x, z) (an arctangent by octant, from the table). */
s32 func_80049C84(f32 x, f32 z) {
    u32 v = 0;
    f32 t;
    if (x == 0.0f && z == 0.0f) return 0;
    if (x < 0.0f) {
        x = -x;
        if (z < 0.0f) {
            z = -z;
            v = 0x8000;
        } else {
            v = 0xC000;
            t = x, x = z, z = t;
        }
    } else if (z < 0.0f) {
        z = -z;
        v = 0x4000;
        t = x, x = z, z = t;
    }
    if (x < z) {
        t = x / z;
        return (s32) ((v + (s32) D_800A8D98[(cvt_w_s(t * 4096.0f) & 0xFFE) / 2]) & 0xFFFF);
    }
    t = z / x;
    return (s32) ((v + 0x4000 - (s32) D_800A8D98[(cvt_w_s(t * 4096.0f) & 0xFFE) / 2]) & 0xFFFF);
}

/* 0x800492DC: rotate a vector by three angles (z, then x, then y). */
void func_800492DC(s16 *rot, f32 *vec) {
    f32 x = vec[0], y = vec[1], z = vec[2], s, c, a, b;
    s = func_80049C34(rot[2]);
    a = x * s, b = y * s;
    c = func_80049C30(rot[2]);
    x = x * c - b, y = y * c + a;
    s = func_80049C34(rot[1]);
    a = y * s, b = z * s;
    c = func_80049C30(rot[1]);
    y = y * c - b, z = z * c + a;
    s = func_80049C34(rot[0]);
    a = x * s, b = z * s;
    c = func_80049C30(rot[0]);
    x = x * c + b, z = z * c - a;
    vec[1] = y;
    vec[0] = x;
    vec[2] = z;
}

/* 0x80049394: the inverse order (y, then x, then z). */
void func_80049394(s16 *rot, f32 *vec) {
    f32 x = vec[0], y = vec[1], z = vec[2], s, c, a, b;
    s = func_80049C34(rot[0]);
    a = x * s, b = z * s;
    c = func_80049C30(rot[0]);
    x = x * c + b, z = z * c - a;
    s = func_80049C34(rot[1]);
    a = y * s, b = z * s;
    c = func_80049C30(rot[1]);
    y = y * c - b, z = z * c + a;
    s = func_80049C34(rot[2]);
    a = x * s, b = y * s;
    c = func_80049C30(rot[2]);
    x = x * c - b, y = y * c + a;
    vec[2] = z;
    vec[0] = x;
    vec[1] = y;
}

/* 0x8004944C (DKR vec3f_rotate_py): the vector (0, 0, vec[2]) turned by pitch, then yaw. */
void func_8004944C(s16 *rot, f32 *vec) {
    f32 z = vec[2], s, c, x, y;
    s = func_80049C34(rot[1]);
    y = z * s;
    c = func_80049C30(rot[1]);
    z = z * c;
    y = -y;
    s = func_80049C34(rot[0]);
    x = z * s;
    c = func_80049C30(rot[0]);
    z = z * c;
    vec[0] = x;
    vec[1] = y;
    vec[2] = z;
}

/* 0x800496B0 (DKR vec3f_rotate): N vectors rotated by three angles (z, x, then y), in to out (may be the
 * same). */
void func_800496B0(s32 n, s16 *rot, f32 *in, f32 *out) {
    f32 s0, c0, s1, c1, s2, c2;
    if (n <= 0) return;
    s0 = func_80049C34(rot[0]);
    c0 = func_80049C30(rot[0]);
    s1 = func_80049C34(rot[1]);
    c1 = func_80049C30(rot[1]);
    s2 = func_80049C34(rot[2]);
    c2 = func_80049C30(rot[2]);
    do {
        f32 x = in[0], y = in[1], z = in[2], a, b, c, d;
        a = x * c2, b = y * s2, c = y * c2, d = x * s2;
        x = a - b, y = c + d;
        a = y * c1, b = z * s1, c = z * c1, d = y * s1;
        y = a - b, z = c + d;
        a = x * c0, b = z * s0, c = z * c0, d = x * s0;
        x = a + b, z = c - d;
        out[0] = x, out[1] = y, out[2] = z;
        in += 3, out += 3;
    } while (--n);
}

/* ---- matrices ------------------------------------------------------------------ */

/* 0x80048C7C: out = a x b for 4x4 float matrices (rows of a times columns of b), each
 * element summed as (a1*b1 + a2*b2) + (a0*b0 + a3*b3), as the assembly does.  A row
 * of a is read whole before that row of out is written (out may be a). */
void func_80048C7C(f32 *a, f32 *b, f32 *out) {
    s32 i, j;
    for (i = 0; i < 4; i++) {
        f32 a0 = a[0], a1 = a[1], a2 = a[2], a3 = a[3];
        for (j = 0; j < 4; j++) {
            f32 p = a1 * b[4 + j] + a2 * b[8 + j];
            f32 q = a0 * b[j] + a3 * b[12 + j];
            out[j] = p + q;
        }
        a += 4;
        out += 4;
    }
}

/* 0x80048D84: a float matrix to the RSP's fixed-point Mtx: each element times
 * 65536 (cvt.w.s, rounded to nearest); the integer halves (the top 16 bits) as
 * halfwords at 0x00-0x1F, the fractions (the low 16 bits) at 0x20-0x3F, row by
 * row.  Halfword stores at the assembly's offsets (sh), in host order. */
void func_80048D84(f32 *in, u16 *out) {
    s32 i, j;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            u32 v = (u32) cvt_w_s(in[j] * 65536.0f);
            out[16 + j] = (u16) v;
            out[j] = (u16) (v >> 16);
        }
        in += 4;
        out += 4;
    }
}

/* 0x80048C00: out = v x m for a 3-vector and the upper 3x3 of a 4x4 float
 * matrix (out[j] = (v0*m[0][j] + v1*m[1][j]) + v2*m[2][j]). */
void func_80048C00(f32 *m, f32 *v, f32 *out) {
    f32 x = v[0], y = v[1], z = v[2];
    out[0] = (x * m[0] + y * m[4]) + z * m[8];
    out[1] = (x * m[1] + y * m[5]) + z * m[9];
    out[2] = (x * m[2] + y * m[6]) + z * m[10];
}

/* 0x800495D8 (DKR mtxf_from_scale): a scale matrix: all 16 floats zeroed, then the diagonal x, y, z, 1. */
void func_800495D8(f32 *out, f32 x, f32 y, f32 z) {
    s32 i;
    for (i = 0; i < 16; i++) out[i] = 0.0f;
    out[0] = x;
    out[5] = y;
    out[10] = z;
    out[15] = 1.0f;
}

/* 0x80074E50 (74A80): converts lists of float matrices to the RSP's Mtx in place.
 * list: 8-byte entries {u32 address of the first matrix; s16 count at 4}, ended by a
 * count <= 0.  Each 0x40-byte matrix: its twelve affine floats (rows 0-3, columns
 * 0-2) times 65536 (cvt.w.s) as integer halves at 0x00 and fractions at 0x20, the
 * last column 0 except the integer of [3][3], which is 1.  All twelve are read
 * before the first store.  (a0 is not used.  The assembly's second entry,
 * 0x80074E5C, takes the [3][3] value in t1: not called from C.) */
void func_80074E50(s32 unused, u8 *list) {
    (void) unused;
    for (;; list += 8) {
        s32 n = *(s16 *) (list + 4), k;
        u8 *m = (u8 *) *(u32 *) list; /* NOT PORTABLE: a 32-bit N64 pointer (the i686 build) */
        if (n <= 0) return;
        for (k = 0; k < n; k++, m += 0x40) {
            f32 v[12];
            u16 *h = (u16 *) m;
            s32 r, c;
            for (r = 0; r < 4; r++)
                for (c = 0; c < 3; c++) v[r * 3 + c] = ((f32 *) m)[r * 4 + c];
            for (r = 0; r < 4; r++) {
                for (c = 0; c < 3; c++) {
                    u32 x = (u32) cvt_w_s(v[r * 3 + c] * 65536.0f);
                    h[r * 4 + c] = (u16) (x >> 16);
                    h[16 + r * 4 + c] = (u16) x;
                }
                h[r * 4 + 3] = r == 3 ? 1 : 0;
                h[16 + r * 4 + 3] = 0;
            }
        }
    }
}

/* 0x80049BEC: x to the integer power n, by repeated multiplication (n > 0) or
 * division (n < 0) of 1.0, one operation at a time as the assembly does. */
f32 func_80049BEC(f32 x, s32 n) {
    f32 r = 1.0f;
    if (n > 0) {
        while (n-- > 0) r *= x;
    } else {
        while (n++ < 0) r /= x;
    }
    return r;
}

/* 0x80097140 (ultralib's assembly sqrtf: sqrt.s): the IEEE square root.  On the
 * i686 build, x87 fsqrt (53 or 64 significand bits, by the precision control)
 * rounded to single: correctly rounded, since a square root's double rounding
 * from at least 2 x 24 + 2 bits is exact (no libm call, which the game's link
 * would trap). */
f32 func_80097140(f32 x) {
    long double d = x;
    __asm__("fsqrt" : "+t"(d));
    return (f32) d;
}

/* the random number generator's state (asm data) */
extern u32 D_800A33E4;

/* 0x80048E20: set the generator's state (DKR: set_rng_seed). */
void func_80048E20(s32 seed) {
    D_800A33E4 = seed;
}

/* 0x80048E2C (DKR: get_random_number): a 33-bit shift register stepped once
 * (64-bit shifts on the sign-extended state), then min + (state - min)
 * modulo (max - min + 1).  The ROM traps (break 7) on an empty range; here
 * it returns min.  Checked by hand against the assembly (not yet by
 * simulation). */
s32 rand_range(s32 min, s32 max) {
    u64 t0 = (u64) (s64) (s32) D_800A33E4;
    u64 t1 = ((t0 << 63) >> 31) | ((t0 << 31) >> 32);
    u64 t3 = (t0 << 44) >> 32;
    u32 range, state;
    t1 ^= t3;
    t3 = (t1 >> 20) & 0xFFF;
    state = (u32) (t3 ^ t1);
    D_800A33E4 = state;
    range = (u32) (max - min + 1);
    if (range == 0) {
        return min;
    }
    return (s32) ((state - (u32) min) % range) + min;
}
