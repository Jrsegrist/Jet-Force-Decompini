/* The N64-pointer mark N64P as nothing, for the matching build (IDO) and the port's 32-bit build: a pointer marked
 * `T * N64P` lives in N64 memory and keeps its 4 bytes in the port's x86_64 build, where port/include/port_n64ptr.h
 * (forced in first) defines it as `__ptr32 __uptr` (docs/port.md, stage 5).  Changes nothing in the ROM. */
#ifndef N64PTR_H
#define N64PTR_H
#ifndef N64P
#define N64P
#endif
#endif
