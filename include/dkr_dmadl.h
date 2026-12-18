#ifndef DKR_DMADL_H
#define DKR_DMADL_H

/*
 * DKR include/f3ddkr.h (CC0): gDkrDmaDisplayList, G_DMADL (7) runs numberOfCommands commands from address.
 * Every argument is bracketed (DKR's own copy multiplies `numberOfCommands * 8` unbracketed, which breaks
 * for an expression argument). m012 keeps its own `<< 3` form, which its ROM code needs; 560B0's
 * gDkrDmaDisplayListSpr has another word order.
 */
#define gDkrDmaDisplayList(pkt, address, numberOfCommands)                                           \
    {                                                                                                \
        Gfx *_g = (Gfx *) (pkt);                                                                     \
        _g->words.w0 = (_SHIFTL(7, 24, 8) | _SHIFTL((numberOfCommands), 16, 8) |                      \
                        _SHIFTL(((numberOfCommands) * 8), 0, 16));                                   \
        _g->words.w1 = (unsigned int) (address);                                                     \
    }

/*
 * The same command with the length written `<< 3`: IDO folds `(n - 1) * 8` into `n * 8 - 8` but keeps
 * `(n - 1) << 3` as a shift of the decremented count, which func_8004F02C's ROM code needs (as m012's copy).
 */
#define gDkrDmaDisplayListShl(pkt, address, numberOfCommands)                                        \
    {                                                                                                \
        Gfx *_g = (Gfx *) (pkt);                                                                     \
        _g->words.w0 = (_SHIFTL(7, 24, 8) | _SHIFTL((numberOfCommands), 16, 8) |                      \
                        _SHIFTL(((numberOfCommands) << 3), 0, 16));                                  \
        _g->words.w1 = (unsigned int) (address);                                                     \
    }

#endif
