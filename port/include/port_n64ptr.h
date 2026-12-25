/* N64 pointers in the port build.
 *
 * From the Blast Corps port (github.com/Jrsegrist/Blast-Decorps,
 * blastcorps/port/include/port_n64ptr.h, MIT, by the same author).  The
 * game's sources use N64P only (docs/port.md, "Stage 5: x86_64"): on the
 * records and the N64-memory externs of src/ and include/ (include/n64ptr.h
 * defines it as nothing for IDO), everything else through the build's
 * marked copies (port/tools/src64.py).  Stage 1 builds with host-width
 * pointers.
 *
 * N64 memory keeps its N64 layout: a pointer stored in it (a struct field, a
 * pinned global, a table element) is 4 bytes.  The game and SDK headers mark
 * such pointers; in the 64-bit build the marks give 4-byte pointers,
 * everywhere else they expand to nothing.
 *
 *   T * N64P x            an N64 pointer: `__ptr32 __uptr` (4 bytes, zero-
 *                         extended when loaded) on x86_64 (clang with
 *                         -fms-extensions, MSVC); N64PTR(T) is the same type
 *                         for casts: `*(N64PTR(u8) *) p`
 *   N64FN(T) x            a function pointer field of type T (a pointer-to-
 *                         function typedef): a u32 on x86_64 (clang can't use
 *                         __ptr32 function pointers), set with N64FN_SET(f, fn)
 *                         and read with N64FN_GET(T, f); code addresses are in
 *                         the exe image, below 4 GB
 *   N64_IPTR(x)           a signed 32-bit integer that holds an address, about
 *                         to be cast to a pointer: zero-extended on x86_64
 *   N64_DPTR(x)           a pointer in a static initialiser of N64 data: 0 on
 *                         x86_64, where a start-up pointer table writes the
 *                         N64's value there
 *   N64_A32               the type of a 32-bit int that holds an N64 address
 *                         added to a pointer: s32 elsewhere, u32 on x86_64
 */
#ifndef PORT_N64PTR_H
#define PORT_N64PTR_H
/* PORT_N64PTR_HOST: host-width pointers on x86_64 too (stage 1, which compiles
 * the sources as they are; the marked x86_64 build compiles src64.py's copies) */
#if (defined(__x86_64__) || defined(_M_X64)) && !defined(PORT_N64PTR_HOST)
#define PORT_N64PTR_64 1
#define N64P __ptr32 __uptr
#define N64FN(T) unsigned int
#define N64FN_SET(f, fn) ((f) = (unsigned int) (unsigned long long) (fn))
#define N64FN_GET(T, f) ((T) (unsigned long long) (f))
#define N64_IPTR(x) ((unsigned int) (x))
#define N64_DPTR(x) 0
#define N64_A32 unsigned int
#else
#define N64P
#define N64FN(T) T
#define N64FN_SET(f, fn) ((f) = (fn))
#define N64FN_GET(T, f) (f)
#define N64_IPTR(x) (x)
#define N64_DPTR(x) x
#define N64_A32 int
#endif
#define N64PTR(T) T * N64P
/*   N64_KEEP            on a pinned static the compiler could fold away: it
 *                       stays an object, so its initial value can be copied
 *                       into N64 memory */
#if defined(__GNUC__)
#define N64_KEEP __attribute__((used))
#else
#define N64_KEEP
#endif
/* Bit-fields that MSVC lays out by Microsoft's rules (a bit-field whose type
 * has another size, or a plain member after a bit-field, starts a new storage
 * unit): written with one storage type there, they get IDO's and gcc's
 * layout. */
#if defined(_MSC_VER) && !defined(__clang__)
#define PORT_BF_UINT unsigned int
#define PORT_BF_BYTE(f) unsigned int f : 8
#define PORT_BF_RDB unsigned char
#else
#define PORT_BF_UINT unsigned char
#define PORT_BF_BYTE(f) unsigned char f
#define PORT_BF_RDB unsigned
#endif
#endif
