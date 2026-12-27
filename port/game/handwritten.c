/* C for the main segment's hand-written assembly (49700/49800, 737F0, 74A80:
 * docs/port.md), for the port only: the matching build keeps the assembly.
 * Written from the ROM's assembly as the boot reaches each function; each one
 * says what it was checked against.  Compiled with the game's headers and
 * flags (port/tools/stage2.py). */
#include "ultra64.h"

/* cvt.w.s in the default rounding mode (to nearest, ties to even); out of range
 * (or NaN) gives 0x7FFFFFFF, the R4300's result with the invalid-operation
 * trap disabled (the game enables it, so there the N64 stops) */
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
extern s16 D_800A8D98[]; /* arctangent of 0..1 in 0x400 steps, as 16-bit angles (0x404 entries) */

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

/* 0x80049C84: the 16-bit angle of (x, z) (an arctangent by octant, from the table).
 * The ratio is scaled by 2048 (0x45000000) and masked to an even byte offset, so
 * the entry read is round(t * 2048) / 2.  Until round 99 this C scaled by 4096 and
 * read twice as far into the table (past its end for t > 0.5): the float32 proof
 * (docs/port.md stage 3p) found it. */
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
        return (s32) ((v + (s32) D_800A8D98[(cvt_w_s(t * 2048.0f) & 0xFFE) / 2]) & 0xFFFF);
    }
    t = z / x;
    return (s32) ((v + 0x4000 - (s32) D_800A8D98[(cvt_w_s(t * 2048.0f) & 0xFFE) / 2]) & 0xFFFF);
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

/* ---- 49800: matrix edits (4x4 float matrices, row-major, rows 0-2 the axes and row 3 the translation) ----
 * BEGIN MTX49 (port/game: the simulation harness extracts this section) */

/* 0x80048F20: scale row 1 (the y axis) by s */
void func_80048F20(f32 *m, f32 s) {
    m[4] = m[4] * s;
    m[5] = m[5] * s;
    m[6] = m[6] * s;
}

/* 0x80048F4C: move the translation along row 1 (the y axis) by t */
void func_80048F4C(f32 *m, f32 t) {
    f32 x = m[4] * t, y = m[5] * t, z = m[6] * t;
    m[12] = x + m[12];
    m[13] = y + m[13];
    m[14] = z + m[14];
}

/* 0x8004959C: a translation matrix (the three words copied as they are) */
void func_8004959C(f32 *m, f32 x, f32 y, f32 z) {
    s32 i;
    for (i = 0; i < 16; i++) m[i] = 0.0f;
    m[12] = x;
    m[13] = y;
    m[14] = z;
    m[0] = 1.0f;
    m[5] = 1.0f;
    m[10] = 1.0f;
    m[15] = 1.0f;
}

/* 0x80049874: scale rows 0, 1 and 2 by x, y and z */
void func_80049874(f32 x, f32 y, f32 z, f32 *m) {
    s32 i;
    for (i = 0; i < 3; i++) {
        m[i] = m[i] * x;
        m[4 + i] = m[4 + i] * y;
        m[8 + i] = m[8 + i] * z;
    }
}

/* 0x800498E8: add to each translation component the sum of its column's first three elements times x, y or z
 * (column 0 by x, 1 by y, 2 by z), as the assembly does */
void func_800498E8(f32 x, f32 y, f32 z, f32 *m) {
    m[12] = ((m[0] * x + m[4] * x) + m[8] * x) + m[12];
    m[13] = ((m[1] * y + m[5] * y) + m[9] * y) + m[13];
    m[14] = ((m[2] * z + m[6] * z) + m[10] * z) + m[14];
}

/* rows r and q turned by a 16-bit angle: r' = r cos + q sin * sign, q' = q cos - r sin * sign */
static void mtx49_turn(f32 *m, s32 r, s32 q, s32 angle, s32 plus) {
    f32 s = func_80049C34(angle), c = func_80049C30(angle), a[3], b[3];
    s32 i;
    for (i = 0; i < 3; i++) {
        f32 rc = m[r + i] * c, qs = m[q + i] * s, qc = m[q + i] * c, rs = m[r + i] * s;
        a[i] = plus ? rc + qs : rc - qs;
        b[i] = plus ? qc - rs : qc + rs;
    }
    for (i = 0; i < 3; i++) {
        m[r + i] = a[i];
        m[q + i] = b[i];
    }
}

/* 0x80049978: turn rows 0 and 1 (about z) */
void func_80049978(s16 angle, f32 *m) {
    mtx49_turn(m, 0, 4, angle, 1);
}

/* 0x80049A30: turn rows 1 and 2 (about x) */
void func_80049A30(s16 angle, f32 *m) {
    mtx49_turn(m, 4, 8, angle, 1);
}

/* 0x80049AE8: turn rows 0 and 2 (about y, the other way) */
void func_80049AE8(s32 angle, f32 *m) {
    mtx49_turn(m, 0, 8, angle, 0);
}

/* 0x80049BA0: the identity matrix */
void func_80049BA0(f32 *m) {
    s32 i;
    for (i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

extern u16 D_800A7590[]; /* the sine of 0..0x4000 in 0x400 steps of 16, times 0x8000 (halved) */

/* 0x8004966C: the sine of a 16-bit angle as an integer (times 0x10000), from the quarter-wave table (the second
 * quadrant reads it backwards) */
s32 func_8004966C(s32 angle) {
    u32 a = (u32) angle;
    s32 v;
    if (a & 0x4000) a ^= 0x7FFF;
    v = D_800A7590[((a >> 3) & 0x7FE) / 2] << 1;
    return (a & 0x8000) ? -v : v;
}

/* 0x80049668: the cosine (falls into the sine with the angle + 0x4000) */
s32 func_80049668(s32 angle) {
    return func_8004966C(angle + 0x4000);
}

/* 0x8004924C: a matrix of a turn about z by angle, scaled by x (column 1 also by y; x is also the z scale), the
 * rest zero, as the assembly computes it: [0] = c x, [1] = s x y, [4] = -(s x), [5] = c x y, [10] = x, [15] = 1 */
void func_8004924C(s32 angle, f32 x, f32 y, f32 *m) {
    f32 s = func_80049C34(angle), c = func_80049C30(angle), sx, cx;
    s32 i;
    sx = s * x;
    cx = c * x;
    for (i = 0; i < 16; i++) m[i] = 0.0f;
    m[4] = -sx;
    m[0] = cx;
    m[1] = sx * y;
    m[10] = x;
    m[5] = cx * y;
    m[15] = 1.0f;
}

/* 0x800494AC: whether (x, z) is inside the triangle p0 p1 p2 (s16 x at 0, z at 4 of each): the three edge
 * cross products all >= 0 or all < 0.  (The ROM's `sub` traps on overflow; s16 coordinates never get there.) */
s32 func_800494AC(s32 x, s32 z, s16 *p0, s16 *p1, s16 *p2) {
    s32 x0 = p0[0], z0 = p0[2], x1 = p1[0], z1 = p1[2], x2 = p2[0], z2 = p2[2], a, b, c;
    a = (s32) ((u32) (z1 - z0) * (u32) (x - x0) - (u32) (x1 - x0) * (u32) (z - z0)) >= 0;
    b = (s32) ((u32) (z2 - z1) * (u32) (x - x1) - (u32) (x2 - x1) * (u32) (z - z1)) >= 0;
    if (a != b) return 0;
    c = (s32) ((u32) (z0 - z2) * (u32) (x - x2) - (u32) (x0 - x2) * (u32) (z - z2)) >= 0;
    return b == c;
}

extern f32 D_800AC630[]; /* the spline's basis: ten coefficients (main .rodata) */

/* 0x80049798: a cubic spline segment through p0..p3 at t, with the basis D_800AC630, in the assembly's order:
 * p1 + (B8 p0 + B9 p2) t + (t t t (B0..B3 . p) + t t (B4..B7 . p)) */
f32 func_80049798(f32 p0, f32 p1, f32 p2, f32 p3, f32 t) {
    f32 *b = D_800AC630, t2 = t * t, t3, a, q, l;
    a = (b[0] * p0 + b[1] * p1) + (b[2] * p2 + b[3] * p3);
    q = (b[4] * p0 + b[5] * p1) + (b[6] * p2 + b[7] * p3);
    t3 = t * t2;
    l = (b[8] * p0 + b[9] * p2) * t;
    return (p1 + l) + (t3 * a + t2 * q);
}

/* 0x80049D80: b - a as a 16-bit angle difference, wrapped into -0x7FFF..0x7FFF (0x8000 and up lose 0x10000,
 * below -0x7FFF gain it).  (The ROM's `sub` traps on overflow.) */
s32 func_80049D80(s32 a, s32 b) {
    s32 d = (s32) ((u32) b - (u32) a);
    if (d >= 0x8000) return (s32) ((u32) d - 0x10000);
    if (d < -0x7FFF) return (s32) ((u32) d + 0x10000);
    return d;
}

/* END MTX49 */

/* ---- 49800: an object's transform matrix (0x80048F90, with the interpolated integer sine 0x8004960C) ----------
 * BEGIN TRS49 (port/game: the simulation harness extracts this section) */

/* 0x8004960C: the sine of a 16-bit angle as an integer (times 0x10000), interpolated between the quarter-wave
 * table's entries by the angle's low 4 bits (the second quadrant reads it backwards); the arithmetic is the
 * assembly's, in u32 */
s32 func_8004960C(s32 angle) {
    u32 a = (u32) angle;
    u32 i, d, v;
    if (a & 0x4000) a ^= 0x7FFF;
    i = ((a >> 3) & 0x7FE) / 2;
    d = (u32) D_800A7590[i + 1] - (u32) D_800A7590[i];
    v = ((u32) D_800A7590[i] << 1) + ((d * (a & 0xF)) >> 3);
    return (s32) ((a & 0x8000) ? 0u - v : v);
}

/* 0x80049608: the cosine (falls into the sine with the angle + 0x4000) */
s32 func_80049608(s32 angle) {
    return func_8004960C(angle + 0x4000);
}

/* what func_80048F90 reads of an object's transform (DKR's ObjectTransform) */
typedef struct TrsTransform {
    s16 rot[3]; /* y, x and z rotation */
    s16 flags;
    f32 scale; /* not used here */
    f32 pos[3];
} TrsTransform;

/* 0x80048F90: an object's matrix (DKR object_transform_to_matrix, without the scale): the rotations' sines and
 * cosines from func_8004960C over 0x10000, rows 0-2 the turned axes, row 3 the position moved by them (each
 * element as the assembly computes it, in its order) */
void func_80048F90(f32 *m, TrsTransform *t) {
    const f32 k = 1.0f / 65536.0f;
    f32 sa = (f32) func_8004960C(t->rot[0]) * k;
    f32 ca = (f32) func_80049608(t->rot[0]) * k;
    f32 sb = (f32) func_8004960C(t->rot[1]) * k;
    f32 cb = (f32) func_80049608(t->rot[1]) * k;
    f32 sc = (f32) func_8004960C(t->rot[2]) * k;
    f32 cc = (f32) func_80049608(t->rot[2]) * k;
    f32 x, y, z;
    m[3] = 0.0f;
    m[6] = sb;
    m[7] = 0.0f;
    m[11] = 0.0f;
    m[0] = ca * cc - (sb * sc) * sa;
    m[1] = (sb * cc) * sa + ca * sc;
    m[2] = -(sa * cb);
    m[4] = -(cb * sc);
    m[5] = cb * cc;
    m[8] = (sb * sc) * ca + sa * cc;
    m[9] = sa * sc - (sb * cc) * ca;
    m[10] = ca * cb;
    x = t->pos[0];
    y = t->pos[1];
    z = t->pos[2];
    m[12] = (m[4] * y + m[0] * x) + m[8] * z;
    m[13] = (m[5] * y + m[1] * x) + m[9] * z;
    m[14] = (m[6] * y + m[2] * x) + m[10] * z;
    m[15] = 1.0f;
}

/* END TRS49 */

/* ---- 74A80: the bone poser (0x80073E80, with its helpers 0x800742E8, 0x800743D0, 0x80074BAC) ----------
 * BEGIN BONES (port/game: the simulation harness extracts this section) */

/* floor.w.s: out of range (or NaN) gives 0x7FFFFFFF, as cvt_w_s */
static s32 floor_w_s(f32 f) {
    s32 i;
    if (!(f > -2147483648.0f && f < 2147483648.0f)) return 0x7FFFFFFF;
    i = (s32) f;
    if ((f32) i > f) i--;
    return i;
}

/* big-endian reads of animation data (kept in N64 byte order by the port) */
static u32 bones_be16(const u8 *p) {
    return (u32) p[0] << 8 | p[1];
}
static u64 bones_be64(const u8 *p) {
    u64 v = 0;
    s32 k;
    for (k = 0; k < 8; k++) v = v << 8 | p[k];
    return v;
}

/* the animation state the poser reads (3C470.c PoseInst3D from its field at 0x20): the frame positions, the
 * frames' data, their strides, the blend weight (0..1024) and the animations' headers.
 * NOT PORTABLE: N64-layout pointers (the i686 build) */
typedef struct BonesAnim {
    /* 0x00 */ u8 pad0[8];
    /* 0x08 */ f32 frame[2];
    /* 0x10 */ u8 pad10[0x30 - 0x10];
    /* 0x30 */ u8 * N64P data[2];
    /* 0x38 */ s16 step[2];
    /* 0x3C */ u8 pad3C[2];
    /* 0x3E */ s16 blend;
    /* 0x40 */ u8 * N64P header[2];
} BonesAnim;

/* a model's bone (3C470.c PoseBone3D): its parent's matrix, its own, its frame channel in each animation, its
 * offset from the parent (copied as words) */
typedef struct BonesBone {
    /* 0x00 */ u8 parent;
    /* 0x01 */ u8 index;
    /* 0x02 */ u8 frame[2];
    /* 0x04 */ u32 offset[3];
} BonesBone;

extern void * N64P D_800A6FC4;  /* where the poser stores the end of its matrices (its first argument) */
extern void * N64P D_800A6FC0;  /* the matrices (0x40 bytes each) */
extern void * N64P D_800A6FC8;  /* the bones */
extern u16 D_800A6FCC[];  /* the decoded channels (angles), both animations */
extern u16 D_800A720C[];  /* the decoded scales */
extern u8 D_800A744C[];   /* per matrix: 1 = raise it by 30 after posing (the first bone uses entry 0) */

/* 0x800743D0: decode one animation frame.  The header: s8 root x, y, z at 0, 2, 4 (in 2048ths), the channel count
 * + 1 at 1, the root's bit widths at 6 (x: high nibble, y: low) and 7 (z: low nibble), then a u16 per channel
 * {base & 0xFFF0, 0x10: a scale follows, bit width & 0xF} (a scale channel takes 4 bytes: its base at 2, width at
 * 3).  Two bit streams (this frame and the next, `step` bytes on) are read in step and blended by the frame
 * position's fraction (in 1024ths).  Angles go to *ang, scales to *scl (0 for none), both advanced; then the
 * command list (u16 pairs {kind << 12 | byte offset, value}, read from the stack argument) edits the angles just
 * written.  The root position is returned in xyz (scaled by 2048 x 1024). */
static void bones_decode(u8 *hdr, u8 *pa, s32 step, f32 pos, u16 **ang, u16 **scl, u16 *cmds, f32 *xyz) {
    u8 *pb;
    u16 *base = *ang;
    u64 wa, wb;
    s32 used = 0, t9, n, k, count;
    u32 a, b, v;
    s32 d;

    if (pa == NULL) pa = (u8 *) D_800A6FCC; /* as the ROM (never happens) */
    pb = pa + step;
    {
        f32 fl = (f32) floor_w_s(pos);
        t9 = cvt_w_s((pos - fl) * 1024.0f);
    }
    count = (hdr[1] - 1) * 3;
    wa = bones_be64(pa);
    wb = bones_be64(pb);
    for (k = 0; k < 3; k++) {
        s32 r = (s32) ((u32) (s32) (s8) hdr[2 * k] << 11);
        n = k == 0 ? hdr[6] >> 4 : k == 1 ? hdr[6] & 0xF : hdr[7] & 0xF;
        if (n != 0) {
            a = (u32) (wa >> (64 - n));
            b = (u32) (wb >> (64 - n));
            d = (s32) (b - a);
            r = (s32) ((u32) r + ((a << 10) + (u32) d * (u32) t9));
            used += n;
            wa <<= n;
            wb <<= n;
        }
        xyz[k] = (f32) r;
    }
    hdr += 8;
    /* (the ROM runs away if the channel count is 0) */
    for (; count > 0; count--) {
        v = bones_be16(hdr);
        n = v & 0xF;
        v &= 0xFFF0;
        if (n != 0) {
            used += n;
            if (used >= 65) {
                used -= n;
                pb += used >> 3;
                pa += used >> 3;
                wa = bones_be64(pa);
                wb = bones_be64(pb);
                used &= 7;
                wa <<= used;
                wb <<= used;
                used += n;
            }
            a = (u32) (wa >> (64 - n));
            b = (u32) (wb >> (64 - n));
            d = (s32) ((b - a) << 21) >> 21;
            d = (s32) ((u32) d * (u32) t9) >> 10;
            v += (a + (u32) d) << 5;
            wb <<= n;
            wa <<= n;
        }
        **ang = (u16) v;
        if (v & 0x10) {
            n = hdr[3] & 0xF;
            v = (u32) hdr[2] << 8;
            hdr += 4;
            (*ang)++;
            if (n != 0) {
                used += n;
                if (used >= 65) {
                    used -= n;
                    pb += used >> 3;
                    pa += used >> 3;
                    wa = bones_be64(pa);
                    wb = bones_be64(pb);
                    used &= 7;
                    wa <<= used;
                    wb <<= used;
                    used += n;
                }
                a = (u32) (wa >> (64 - n));
                b = (u32) (wb >> (64 - n));
                v += (a << 8) + (((b - a) * (u32) t9) >> 2);
                wb <<= n;
                wa <<= n;
            }
            **scl = (u16) v;
        } else {
            **scl = 0;
            (*ang)++;
            hdr += 2;
        }
        (*scl)++;
    }
    if (cmds == NULL) return;
    for (;;) {
        u32 c = cmds[0], val = cmds[1], kind = c & 0xF000, off = c ^ kind;
        s16 *p = (s16 *) ((u8 *) base + off);
        cmds += 2;
        if (kind == 0x1000) return;
        if (kind == 0) {
            *p = (s16) (val + *p);
        } else if (kind == 0x2000) {
            *p = (s16) val;
        } else if (kind == 0x3000) {
            s32 src = *p;
            p = (s16 *) ((u8 *) base + *(s16 *) cmds);
            cmds++;
            *p = (s16) (((s32) ((u32) src * val) >> 10) + *p);
        } else if (kind == 0x4000) {
            *scl = D_800A720C; /* (the ROM resets its scale pointer here) */
            *(u16 *) ((u8 *) D_800A720C + off) = (u16) val;
        } else if (kind == 0x5000) {
            cmds[-1] = (u16) *p;
        } else {
            return;
        }
    }
}

/* sine and cosine of a 16-bit angle from the quarter-wave table, by quadrant */
static void bones_sincos(u32 h, f32 *s, f32 *c) {
    u32 i = (h >> 4) & 0x3FF, q = (h >> 4) & 0xC00;
    if (q == 0xC00) {
        *c = D_800A7D94[i];
        *s = 0.0f - D_800A7D94[0x400 - i];
    } else if (q == 0x800) {
        *s = 0.0f - D_800A7D94[i];
        *c = 0.0f - D_800A7D94[0x400 - i];
    } else if (q == 0x400) {
        *c = 0.0f - D_800A7D94[i];
        *s = D_800A7D94[0x400 - i];
    } else {
        *s = D_800A7D94[i];
        *c = D_800A7D94[0x400 - i];
    }
}

/* 0x800742E8's half angle: cos and sin of h / 2 (h an s16) */
static void bones_half(s32 h, f32 *c, f32 *s) {
    u32 i = ((u32) h >> 5) & 0x3FF;
    if (h >= 0) {
        *s = D_800A7D94[i];
        *c = D_800A7D94[0x400 - i];
    } else {
        *c = 0.0f - D_800A7D94[i];
        *s = D_800A7D94[0x400 - i];
    }
}

/* 0x800742E8: the quaternion of three angles (s16 x3 at a), as q[0..3] */
static void bones_quat(u16 *a, f32 *q) {
    f32 f0, f1, f2, f3, f6, f7, f8, f9, f18, f19;
    bones_half((s16) a[0], &f0, &f1);
    bones_half((s16) a[1], &f2, &f3);
    f6 = f0 * f2;
    f7 = f0 * f3;
    f8 = f1 * f2;
    f9 = f1 * f3;
    bones_half((s16) a[2], &f18, &f19);
    q[0] = f6 * f18 + f9 * f19;
    q[1] = f8 * f18 - f7 * f19;
    q[2] = f7 * f18 + f8 * f19;
    q[3] = f6 * f19 - f9 * f18;
}

static void bones_store_row(f32 *m, u16 scale, f32 x, f32 y, f32 z) {
    if (scale != 0) {
        f32 k = (f32) (s32) scale * (1.0f / 32768.0f);
        x = x * k;
        y = y * k;
        z = z * k;
    }
    m[0] = x;
    m[1] = y;
    m[2] = z;
}

/* 0x80073E80: pose a model's bones.  Decodes the frame of the first animation (and of the second, blended in by
 * anim->blend / 1024: positions linearly, scales by a fixed-point step, rotations as quaternions), builds each
 * bone's matrix (0x40 bytes, rows 0-2 and the bone's offset as row 3; the fourth column is not written) at
 * matrices + bone->index * 0x40, then multiplies each by its parent's (the first bone by base, its translation
 * moved by the root position), stores matrices + numBones * 0x40 in *out and returns D_800A744C.  The assembly's
 * float operations are kept in its order.  NOT PORTABLE: N64-layout pointers in BonesAnim (the i686 build). */
u8 *func_80073E80(f32 **out, f32 *base, BonesAnim *anim, BonesBone *bones, s32 numBones, u16 *cmds) {
    f32 *mats = *out;
    u16 *ang = D_800A6FCC, *scl = D_800A720C, *ang2, *scl2;
    f32 root[3], p[12], prev[12];
    BonesBone *bone;
    s32 k, j, previdx;
    u8 flag;

    D_800A6FC4 = out;
    D_800A6FC0 = mats;
    D_800A6FC8 = bones;
    bones_decode(anim->header[0], anim->data[0], anim->step[0], anim->frame[0], &ang, &scl, cmds, root);
    if (anim->blend > 0) {
        f32 root1[3], w, iw, dx, dy, dz;
        s32 blend = anim->blend;
        ang2 = ang;
        scl2 = scl;
        root1[0] = root[0], root1[1] = root[1], root1[2] = root[2];
        bones_decode(anim->header[1], anim->data[1], anim->step[1], anim->frame[1], &ang2, &scl2, cmds, root);
        w = (f32) blend / 1024.0f;
        iw = 1.0f - w;
        dx = (root1[0] - root[0]) * iw;
        dy = (root1[1] - root[1]) * iw;
        dz = (root1[2] - root[2]) * iw;
        /* the scales: each of the bone's three blended toward the second animation's first (+2: as the ROM) */
        for (k = 0; k < numBones; k++) {
            u16 *s1 = scl + bones[k].frame[1] * 3, *s0 = D_800A720C + bones[k].frame[0] * 3;
            for (j = 0; j < 3; j++) {
                u32 t2 = s1[0] + 2, t7 = s0[j];
                if (s1[0] == 0) t2 |= 0x8000;
                if (t7 == 0) t7 = 0x8000;
                s0[j] = (u16) (((s32) ((t2 - t7) * (u32) blend) >> 10) + t7);
            }
        }
        root[0] = dx + root[0];
        root[1] = dy + root[1];
        root[2] = dz + root[2];
        for (k = 0; k < numBones; k++) {
            f32 a[4], b[4], q[4], dot, f0, f1, f2, f3, f4, f5, f6, f7, f8, f15, f16, f17;
            f32 *m;
            u16 *sc = D_800A720C + bones[k].frame[0] * 3;
            bone = &bones[k];
            bones_quat(D_800A6FCC + bone->frame[0] * 3, a);
            bones_quat(ang + bone->frame[1] * 3, b);
            dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
            for (j = 0; j < 4; j++) a[j] = a[j] * iw;
            if (dot < 0.0f) {
                for (j = 0; j < 4; j++) b[j] = 0.0f - b[j];
            }
            for (j = 0; j < 4; j++) q[j] = a[j] + b[j] * w;
            m = mats + bone->index * 16;
            f0 = q[1] * 2.0f;
            f1 = q[2] * 2.0f;
            f2 = q[3] * 2.0f;
            f3 = q[0] * f0;
            f4 = q[0] * f1;
            f5 = q[0] * f2;
            f6 = q[1] * f0;
            f7 = q[1] * f1;
            f8 = q[1] * f2;
            f17 = q[3] * f2;
            f15 = q[2] * f1;
            f16 = q[2] * f2;
            bones_store_row(m, sc[0], 1.0f - (f15 + f17), f7 + f5, f8 - f4);
            bones_store_row(m + 4, sc[1], f7 - f5, 1.0f - (f6 + f17), f16 + f3);
            bones_store_row(m + 8, sc[2], f8 + f4, f16 - f3, 1.0f - (f6 + f15));
            ((u32 *) m)[12] = bone->offset[0];
            ((u32 *) m)[13] = bone->offset[1];
            ((u32 *) m)[14] = bone->offset[2];
        }
    } else {
        for (k = 0; k < numBones; k++) {
            f32 s0, c0, s1, c1, s2, c2, f6, f7, f8, f9;
            f32 *m;
            u16 *a, *sc;
            bone = &bones[k];
            m = mats + bone->index * 16;
            a = D_800A6FCC + bone->frame[0] * 3;
            sc = D_800A720C + bone->frame[0] * 3;
            bones_sincos(a[0], &s0, &c0);
            bones_sincos(a[2], &s2, &c2);
            f6 = s0 * s2;
            f7 = c0 * s2;
            f8 = s0 * c2;
            f9 = c0 * c2;
            ((u32 *) m)[12] = bone->offset[0];
            bones_sincos(a[1], &s1, &c1);
            ((u32 *) m)[14] = bone->offset[2];
            ((u32 *) m)[13] = bone->offset[1];
            bones_store_row(m, sc[0], c1 * c2, c1 * s2, 0.0f - s1);
            bones_store_row(m + 4, sc[1], f8 * s1 - f7, f6 * s1 + f9, s0 * c1);
            bones_store_row(m + 8, sc[2], f9 * s1 + f6, f7 * s1 - f8, c0 * c1);
        }
    }
    /* 0x80074ACC: the root: base's rotation, its translation moved by the root position (in 1024ths) */
    for (j = 0; j < 3; j++) {
        p[j] = base[j];
        p[3 + j] = base[4 + j];
        p[6 + j] = base[8 + j];
        p[9 + j] = base[12 + j];
    }
    root[0] = root[0] * (1.0f / 1024.0f);
    root[1] = root[1] * (1.0f / 1024.0f);
    root[2] = root[2] * (1.0f / 1024.0f);
    for (j = 0; j < 3; j++) {
        p[9 + j] = p[9 + j] + ((root[0] * p[j] + root[1] * p[3 + j]) + root[2] * p[6 + j]);
    }
    *out = mats + numBones * 16;
    previdx = bones[0].index;
    flag = D_800A744C[0];
    bone = bones;
    /* (the ROM runs away if numBones is 0) */
    for (k = 0; k < numBones; k++, bone++) {
        f32 *m = mats + bone->index * 16, r[12];
        if (k != 0) {
            flag = D_800A744C[bone->index];
            if (bone->parent == previdx) {
                for (j = 0; j < 12; j++) p[j] = prev[j];
            } else {
                f32 *pm = mats + bone->parent * 16;
                for (j = 0; j < 3; j++) {
                    p[j] = pm[j];
                    p[3 + j] = pm[4 + j];
                    p[6 + j] = pm[8 + j];
                    p[9 + j] = pm[12 + j];
                }
            }
            previdx = bone->index;
        }
        /* 0x80074C3C: m = m x p (rows 0-2: rotation; row 3: translation), in the assembly's order */
        for (j = 0; j < 3; j++) {
            f32 m0 = m[4 * j], m1 = m[4 * j + 1], m2 = m[4 * j + 2];
            r[3 * j] = (m0 * p[0] + m1 * p[3]) + m2 * p[6];
            r[3 * j + 1] = (m2 * p[7] + m0 * p[1]) + m1 * p[4];
            r[3 * j + 2] = (m0 * p[2] + m1 * p[5]) + m2 * p[8];
        }
        {
            f32 m0 = m[12], m1 = m[13], m2 = m[14];
            r[9] = ((m0 * p[0] + p[9]) + m1 * p[3]) + m2 * p[6];
            r[10] = ((m0 * p[1] + p[10]) + m1 * p[4]) + m2 * p[7];
            r[11] = ((m0 * p[2] + p[11]) + m1 * p[5]) + m2 * p[8];
        }
        /* (the ROM jumps through a two-entry table: only 0 and 1 occur) */
        if (flag == 1) r[10] = r[10] + 30.0f;
        for (j = 0; j < 3; j++) {
            m[4 * j] = r[3 * j];
            m[4 * j + 1] = r[3 * j + 1];
            m[4 * j + 2] = r[3 * j + 2];
        }
        m[12] = r[9];
        m[13] = r[10];
        m[14] = r[11];
        for (j = 0; j < 12; j++) prev[j] = r[j];
    }
    return D_800A744C;
}

/* END BONES */

/* 0x80049BEC: x to the integer power n, by repeated multiplication (n > 0) or
 * division (n < 0) of 1.0, one operation at a time as the assembly does.
 * Simulated against the ROM's assembly on random inputs (round 87). */
f32 func_80049BEC(f32 x, s32 n) {
    f32 r = 1.0f;
    if (n > 0) {
        while (n-- > 0) r *= x;
    } else {
        while (n++ < 0) r /= x;
    }
    return r;
}

/* 0x80097140 (ultralib's assembly sqrtf: sqrt.s): the IEEE square root, one
 * correctly rounded single-precision operation, as sqrt.s: SSE's sqrtss (game
 * code is built for SSE scalar floats, docs/port.md stage 3p).  No libm call,
 * which the game's link would trap.  (A negative x gives the default NaN; the
 * N64 traps there, invalid operations being enabled.) */
f32 func_80097140(f32 x) {
#if defined(__x86_64__)
    /* x64147: the x86_64 builds (MSVC's among them) without GCC inline assembly: the same sqrtss, as clang's
     * builtin */
    typedef float PortV4sf __attribute__((vector_size(16)));
    PortV4sf v = {x, 0.0f, 0.0f, 0.0f};
    return __builtin_ia32_sqrtss(v)[0];
#else
    f32 r;
    __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x));
    return r;
#endif
}

/* sqrtf as game C calls it: the routine above (the matching build's alias for
 * 0x80097140).  Nothing defined sqrtf for the host, so until round 99
 * mingw-w64's libmingwex sqrtf (x87) answered the game's calls (stage 3p). */
f32 sqrtf(f32 x) {
    return func_80097140(x);
}

/* 0x80097150, sinf (written from the assembly): the game's own sine, a
 * polynomial in double precision on [-pi/2, pi/2] after reducing x by the
 * nearest multiple of pi.  The coefficients and the reduction constants are
 * the ROM's, read from main's data image (typed as doubles there).  Until round
 * 99 libmingwex's x87 sinf answered the game's calls, because the ultralib
 * object the port compiles has sinf only as a weak alias; that object's own
 * constants are not usable on the host anyway (two 32-bit words per double in
 * N64 order).  Every operation is one IEEE double operation, as on the N64. */
extern f64 D_800AF9A0[];  /* the polynomial's coefficients (+0x08 .. +0x20 are read) */
extern f64 D_800AF9C8;    /* 1 / pi */
extern f64 D_800AF9D0;    /* pi, high part */
extern f64 D_800AF9D8;    /* pi, low part */
extern f32 D_800AF9E0;    /* 0.0f: the answer for |x| >= 2^28 */
extern f32 D_800AFAA0;    /* the quiet NaN, for a NaN x */

f32 sinf(f32 x) {
    union {
        f32 f;
        s32 i;
    } bits;
    f64 dx;
    f64 xsq;
    f64 poly;
    f64 dn;
    f64 result;
    s32 n;
    s32 xpt;

    bits.f = x;
    xpt = (bits.i >> 22) & 0x1FF; /* the exponent and the mantissa's top bit */
    if (xpt < 0xFF) {
        /* |x| < 1.5 */
        if (xpt < 0xE6) {
            return x; /* |x| < 2^-12 */
        }
        dx = x;
        xsq = dx * dx;
        poly = ((D_800AF9A0[4] * xsq + D_800AF9A0[3]) * xsq + D_800AF9A0[2]) * xsq + D_800AF9A0[1];
        result = dx + (dx * xsq) * poly;
        return (f32) result;
    }
    if (xpt < 0x136) {
        /* |x| < 2^28 */
        dx = x;
        dn = dx * D_800AF9C8;
        n = (dn >= 0.0) ? (s32) (dn + 0.5) : (s32) (dn - 0.5);
        dn = n;
        dx = dx - dn * D_800AF9D0;
        dx = dx - dn * D_800AF9D8;
        xsq = dx * dx;
        poly = ((D_800AF9A0[4] * xsq + D_800AF9A0[3]) * xsq + D_800AF9A0[2]) * xsq + D_800AF9A0[1];
        result = dx + (dx * xsq) * poly;
        if ((n & 1) == 0) {
            return (f32) result;
        }
        return -(f32) result;
    }
    if (x != x) {
        return D_800AFAA0;
    }
    return D_800AF9E0;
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
 * it returns min.  Its sub/addi/add also trap on a signed overflow (a range or
 * a result past the s32 range); here they wrap (unsigned arithmetic, so no
 * undefined behaviour).  Simulated against the ROM's assembly on random
 * inputs (round 87: every case outside those traps). */
s32 rand_range(s32 min, s32 max) {
    u64 t0 = (u64) (s64) (s32) D_800A33E4;
    u64 t1 = ((t0 << 63) >> 31) | ((t0 << 31) >> 32);
    u64 t3 = (t0 << 44) >> 32;
    u32 range, state;
    t1 ^= t3;
    t3 = (t1 >> 20) & 0xFFF;
    state = (u32) (t3 ^ t1);
    D_800A33E4 = state;
    range = (u32) max - (u32) min + 1;
    if (range == 0) {
        return min;
    }
    return (s32) ((state - (u32) min) % range + (u32) min);
}

/* the platform's fatal error (port/platform/host.c) */
void host_fatal(const char *fmt, ...);

/* 0x800496AC: the whole routine is one `break 7` (no return).  Game code calls
 * it when it cannot go on: m024's level load calls it when there is no memory
 * for the level model.  On the N64 the breakpoint exception stops the game;
 * here it is the platform's fatal error.  (Nothing to simulate: the ROM's
 * routine has no other instruction.) */
void func_800496AC(void) {
    host_fatal("func_800496AC: the game stopped itself (the ROM's break 7)");
}
