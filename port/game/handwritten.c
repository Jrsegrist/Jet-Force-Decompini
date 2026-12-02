/* C for the main segment's hand-written assembly (49700/49800, 737F0, 74A80:
 * docs/port.md), for the port only: the matching build keeps the assembly.
 * Written from the ROM's assembly as the boot reaches each function; each one
 * says what it was checked against.  Compiled with the game's headers and
 * flags (port/tools/stage2.py). */
#include "ultra64.h"

/* cvt.w.s in the default rounding mode (to nearest, ties to even) */
static s32 cvt_w_s(f32 f) {
    s32 i = (s32) f;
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
