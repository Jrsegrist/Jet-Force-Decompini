/* The audio tasks and the AI's buffers (stage 4, docs/port.md "Stage 4:
 * audio"): os_hw.c hands each audio task here, and the interpreter
 * (audio_asp.c) runs its command list against RDRAM as the RSP would; the
 * buffers the game gives the AI go to the host side (audio_hostio.c: a WAV
 * file, the window's sound).
 *
 * RDRAM as the interpreter sees it (audio_asp.h's DMA kinds): the game's C
 * writes the command list as host-order u32 words, and the ADPCM codebooks,
 * the filters' coefficients and the ADPCM loop states as host-order s16 (the
 * banks' codebooks and loop states are swapped by the asset loader, assets.c;
 * n_audio computes the coefficients natively).  Everything else the microcode
 * moves stays in N64 byte order: sample data from the ROM, the microcode's own
 * state blocks, the effect's delay lines and the output buffers the AI plays,
 * which no C code reads.  The bus converts the first group to the big-endian
 * bytes the RSP would see.  The microcode's data segment (its constant tables)
 * is taken from the ROM: the image loader swaps main's data in RDRAM by type.
 *
 * From the Blast Corps port's src/audio/port_audio.c
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author), changed for JFG's platform layer. */
#include "plat.h"
#include "audio_asp.h"
#include "audio_hostio.h"

extern const unsigned port_img_vram, port_img_rom, port_img_size;

/* The RSP's data memory and vector registers carry on from task to task, so
 * they are platform data (a saved state holds them). */
static AspState g_asp;
/* host-only: this task's DMAs go to the capture file */
__attribute__((section(".data$zzhost"))) static int g_capturing;

static inline u8 *ram(u32 a) {
    return (u8 *) (0x80000000u + (a & 0x7FFFFF));
}

/* --audio-capture records (little-endian words): "TASK" index, the 16 task words, DMEM before the task; then
   "RD  " / "WR  " addr len kind and the bytes of every DMA in order (reads as the RSP saw them, big-endian); "END " */
static void cap_range(const char *tag, u32 addr, const u8 *data, u32 len, int kind) {
    u32 h[4];
    PORT_MEMCPY(h, tag, 4);
    h[1] = addr;
    h[2] = len;
    h[3] = (u32) kind;
    port_audio_cap_write(h, sizeof h);
    port_audio_cap_write(data, len);
}

static void bus_read(void *ctx, u32 addr, u8 *dst, u32 len, int kind) {
    u32 i;
    (void) ctx;
    addr &= 0x7FFFFF;
    switch (kind) {
        case ASP_DMA_UCODE_DATA: {
            u32 base = port_img_vram & 0x7FFFFF;
            if (addr >= base && addr + len <= base + port_img_size &&
                port_img_rom + (addr - base) + len <= host_opts.rom_size) {
                PORT_MEMCPY(dst, host_opts.rom + port_img_rom + (addr - base), len);
                break;
            }
            for (i = 0; i < len; i++) dst[i] = *ram(addr + i);
            break;
        }
        case ASP_DMA_CMDLIST: /* host u32 words */
            for (i = 0; i < len; i += 4) {
                u32 w = *(const u32 *) ram(addr + i);
                dst[i] = (u8) (w >> 24), dst[i + 1] = (u8) (w >> 16);
                dst[i + 2] = (u8) (w >> 8), dst[i + 3] = (u8) w;
            }
            break;
        case ASP_DMA_TABLE:
        case ASP_DMA_LOOP_STATE: /* host s16 */
            for (i = 0; i < len; i += 2) {
                u16 h = *(const u16 *) ram(addr + i);
                dst[i] = (u8) (h >> 8), dst[i + 1] = (u8) h;
            }
            break;
        default:
            if (addr + len <= 0x800000) PORT_MEMCPY(dst, ram(addr), len);
            else
                for (i = 0; i < len; i++) dst[i] = *ram(addr + i);
            break;
    }
    if (g_capturing) cap_range("RD  ", addr, dst, len, kind);
}

static void bus_write(void *ctx, u32 addr, const u8 *src, u32 len, int kind) {
    u32 i;
    (void) ctx;
    addr &= 0x7FFFFF;
    if (addr + len <= 0x800000) PORT_MEMCPY(ram(addr), src, len);
    else
        for (i = 0; i < len; i++) *ram(addr + i) = src[i];
    if (g_capturing) cap_range("WR  ", addr, src, len, kind);
}

static u32 phys(const void *p) {
    return p != NULL ? osVirtualToPhysical((void *) p) : 0;
}

/* os_hw.c osSpTaskStartGo: an audio task (the RSP's work, done now; the game hears it finished in virtual time) */
void port_audio_task(OSTask *t) {
    static const AspBus bus = {NULL, bus_read, bus_write};
    int flags = port_audio_host_flags();
    AspTask k;
    u32 n;
    if (flags & PORT_AUDIO_NO_ASP) return;
    /* the words osSpTaskLoad copies to DMEM (its _VirtualToPhysicalTask: pointers physical, the boot code's not) */
    k.w[0] = t->t.type;
    k.w[1] = t->t.flags;
    k.w[2] = (u32) t->t.ucode_boot;
    k.w[3] = t->t.ucode_boot_size;
    k.w[4] = phys(t->t.ucode);
    k.w[5] = t->t.ucode_size;
    k.w[6] = phys(t->t.ucode_data);
    k.w[7] = t->t.ucode_data_size;
    k.w[8] = phys(t->t.dram_stack);
    k.w[9] = t->t.dram_stack_size;
    k.w[10] = phys(t->t.output_buff);
    k.w[11] = phys(t->t.output_buff_size);
    k.w[12] = phys(t->t.data_ptr);
    k.w[13] = t->t.data_size;
    k.w[14] = phys(t->t.yield_data_ptr);
    k.w[15] = t->t.yield_data_size;
    g_asp.log = port_audio_host_log;
    g_capturing = (flags & PORT_AUDIO_CAPTURE) != 0;
    if (g_capturing) {
        u32 h[2];
        PORT_MEMCPY(h, "TASK", 4);
        h[1] = g_asp.tasks + 1;
        port_audio_cap_write(h, sizeof h);
        port_audio_cap_write(k.w, sizeof k.w);
        port_audio_cap_write(g_asp.dmem, sizeof g_asp.dmem);
    }
    asp_run_task(&g_asp, &bus, &k);
    if (g_capturing) {
        port_audio_cap_write("END ", 4);
        port_audio_cap_end();
        g_capturing = 0;
    }
    n = g_asp.tasks;
    if (n == 1 || n == 10 || n == 100 || n == 1000 || n == 10000 || n == 100000)
        host_log("audio: %u tasks run (%u commands, %u unknown, %u empty lists)\n", (unsigned) n,
                 (unsigned) g_asp.cmds, (unsigned) g_asp.bad_cmds, (unsigned) g_asp.empty_tasks);
}

/* os_hw.c osAiSetNextBuffer: a buffer the AI accepted, played at rate Hz */
void port_audio_ai_buffer(void *buf, u32 size, u32 rate) {
    u32 a;
    if (!(port_audio_host_flags() & PORT_AUDIO_STREAM) || size == 0) return;
    a = osVirtualToPhysical(buf) & 0x7FFFFF;
    if (a + size > 0x800000) return;
    port_audio_host_ai(ram(a), size, rate);
}
