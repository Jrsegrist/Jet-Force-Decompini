/* An interpreter for Jet Force Gemini's audio microcode command lists (the
 * game's aspMain build: n_audio's command set, docs/port.md "Stage 4:
 * audio").  It runs an audio task's command list against RDRAM the way the
 * RSP does, with a model of the RSP's data memory (DMEM) and of the vector
 * unit operations each command uses, so its output buffers match the real
 * microcode's bit for bit.
 *
 * Adapted from the Blast Corps port's src/audio/aspmain.h
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author): the same vector-unit model and bus; JFG's microcode has other
 * commands, another DMEM map and no segment table.
 *
 * Plain C with builtin types only (no libultra, no C library): the file is
 * compiled with the game's headers in the exe and on its own in test tools. */
#ifndef AUDIO_ASP_H
#define AUDIO_ASP_H

typedef unsigned char asp_u8;
typedef unsigned short asp_u16;
typedef short asp_s16;
typedef unsigned int asp_u32;
typedef int asp_s32;
typedef long long asp_s64;

/* What a DMA moves, so a bus can convert memory the CPU wrote in its own byte
 * order.  In N64 memory everything is big-endian; the port keeps the command
 * list and the 16-bit tables and loop states in host order. */
enum {
    ASP_DMA_UCODE_DATA, /* the microcode's data segment (task ucode_data) */
    ASP_DMA_CMDLIST,    /* the command list: 32-bit words */
    ASP_DMA_TABLE,      /* LOADADPCM: an ADPCM codebook or filter coefficients, s16[] */
    ASP_DMA_LOOP_STATE, /* ADPCM with its loop flag: the loop's start state (SETLOOP), s16[16] */
    ASP_DMA_DATA        /* everything else: sample data and the microcode's own state blocks */
};

typedef struct AspBus {
    void *ctx;
    /* RDRAM -> DMEM: len bytes (a multiple of 8) at physical addr (8-aligned), in N64 (big-endian) order */
    void (*read)(void *ctx, asp_u32 addr, asp_u8 *dst, asp_u32 len, int kind);
    /* DMEM -> RDRAM: len bytes in N64 order (always ASP_DMA_DATA) */
    void (*write)(void *ctx, asp_u32 addr, const asp_u8 *src, asp_u32 len, int kind);
} AspBus;

/* The OSTask as osSpTaskLoad hands it to the RSP (the 16 words it copies to
 * DMEM 0xFC0, addresses physical): type, flags, ucode_boot, ucode_boot_size,
 * ucode, ucode_size, ucode_data, ucode_data_size, dram_stack, dram_stack_size,
 * output_buff, output_buff_size, data_ptr, data_size, yield_data_ptr,
 * yield_data_size. */
typedef struct AspTask {
    asp_u32 w[16];
} AspTask;
enum { ASP_T_UCODE = 4, ASP_T_UCODE_DATA = 6, ASP_T_UCODE_DATA_SIZE = 7, ASP_T_DATA_PTR = 12, ASP_T_DATA_SIZE = 13 };

typedef struct AspVU {
    asp_s16 v[32][8];
    asp_s64 acc[8]; /* 48-bit accumulator per lane, sign-extended */
    asp_u16 vcol, vcoh, vccl, vcch;
    asp_u8 vce;
} AspVU;

typedef struct AspState {
    asp_u8 dmem[4096]; /* persists between tasks, as on the RSP */
    AspVU vu;          /* so do the vector registers */
    /* statistics */
    asp_u32 tasks, cmds, cmd_count[16], bad_cmds, empty_tasks, odd_dma;
    void (*log)(const char *what, asp_u32 a, asp_u32 b); /* optional diagnostics (the first of each kind) */
} AspState;

void asp_init(AspState *s);
/* run one audio task: the OSTask into DMEM 0xFC0 and the microcode's data into
 * DMEM 0 (what osSpTaskLoad and rspboot do), then the command list */
void asp_run_task(AspState *s, const AspBus *bus, const AspTask *t);

#endif
