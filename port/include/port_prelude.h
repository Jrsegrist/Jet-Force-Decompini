/* Forced-included (-include) before every game, module and libultra file in
 * the port build.  The matching build never sees it.
 *
 * - The libultra scalar types at fixed host widths (port_ultratypes.h, which
 *   also brings the N64-pointer marks of port_n64ptr.h).
 * - The asm-processor directives as harmless declarations: with IDO,
 *   tools/asm-processor replaces INCLUDE_ASM / INCLUDE_RODATA lines before the
 *   compiler runs; a host compiler sees them as code.  An INCLUDE_ASM function
 *   has no C body, so the port's link resolves it elsewhere (stage 1: a
 *   generated trap that prints its name).
 */
#ifndef PORT_PRELUDE_H
#define PORT_PRELUDE_H
#include "port_ultratypes.h"

#ifndef PORT_HOST
#define PORT_HOST 1
#endif

#ifndef INCLUDE_ASM
#define INCLUDE_ASM(dir, name) extern int __include_asm_##name
#endif
#ifndef INCLUDE_RODATA
#define INCLUDE_RODATA(dir, name) extern int __include_rodata_##name
#endif
#endif
