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

#endif
