/* jfg_live.dll: the window, the RT64 renderer and the input of the windowed
 * build (stage 3a, docs/port.md).  The game and the platform layer are the
 * headless exe's (port/platform/); this DLL adds what a player sees and does,
 * through the C interface in jfg_live.h:
 *  - a window (SDL2) and RT64 with RT64_NATIVE_HOST_LAYOUT: RDRAM is the
 *    process's own N64 memory at 0x80000000;
 *  - every graphics task goes to RT64 with the game's microcode (F3DDKR, the
 *    handler in port/rt64/patches/0004-f3ddkr.patch), chosen by name: the
 *    microcode's own bytes are never in this process (main's text is not
 *    loaded), so RT64's hash lookup can't be used;
 *  - every retrace: the VI registers of the picture on screen, RT64's
 *    updateScreen, real-time pacing (60 retraces a second; the game itself
 *    steps in the platform's virtual time either way) and the window's events;
 *  - controller 1 from the keyboard or an SDL game controller;
 *  - --dump-frames: PNGs of chosen retraces, of the picture the VI shows (read
 *    back from RDRAM) and of the window as presented;
 *  - from the environment (the test runner sets these; port/runner, docs/runner.md):
 *    JFG_WINDOW=hidden keeps the window off the screen, JFG_RECORD=FILE records
 *    controller 1, JFG_PLAYBACK=FILE / JFG_PLAYBACK_UNTIL=N play a file first
 *    (see "recording and play-back" below).
 *
 * Adapted from the Blast Corps port's src/live/live_rt64.cpp
 * (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same
 * author): window and RT64 set-up, VI registers, pacing, input defaults and
 * the PNG writer. */
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include <SDL.h>
#include <SDL_syswm.h>

#include "hle/rt64_application.h"
#include "hle/rt64_state.h"
#include "hle/rt64_workload_queue.h"
#include "render/rt64_framebuffer_renderer.h"
#include "gbi/rt64_gbi_f3ddkr.h"

#include "jfg_live.h"

#define JFG_EXPORT extern "C" __declspec(dllexport)

namespace {

JfgLiveConfig g_cfg;
std::vector<unsigned> g_dumpAt;

void logf(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (g_cfg.log != nullptr) g_cfg.log(buf);
    else fputs(buf, stdout);
}

/* ---- RT64 state ------------------------------------------------------------ */
SDL_Window *g_window;
HWND g_hwnd;
RT64::Application *g_app;
uint8_t g_dmem[0x1000], g_imem[0x1000], g_header[0x40];
uint32_t MI_INTR_REG, DPC_START_REG, DPC_END_REG, DPC_CURRENT_REG, DPC_STATUS_REG, DPC_CLOCK_REG, DPC_BUFBUSY_REG,
    DPC_PIPEBUSY_REG, DPC_TMEM_REG;
uint32_t VI_STATUS_REG, VI_ORIGIN_REG, VI_WIDTH_REG, VI_INTR_REG, VI_V_CURRENT_LINE_REG, VI_TIMING_REG, VI_V_SYNC_REG,
    VI_H_SYNC_REG, VI_LEAP_REG, VI_H_START_REG, VI_V_START_REG, VI_V_BURST_REG, VI_X_SCALE_REG, VI_Y_SCALE_REG;
unsigned g_tasks, g_spIntr, g_dpIntr, g_dumps;
bool g_quit;

/* RT64 raises the RSP/RDP interrupts as it finishes a task; the game hears
 * about task completion from the platform's virtual-time model instead
 * (os_hw.c), so that it steps as in the headless run: these only count. */
void checkInterrupts() {
    if (MI_INTR_REG & 0x01) g_spIntr++;
    if (MI_INTR_REG & 0x20) g_dpIntr++;
    MI_INTR_REG = 0;
}

/* ---- PNG (RGB, stored deflate blocks; the Blast Corps port's writer) -------- */
uint32_t crc32(uint32_t crc, const uint8_t *p, size_t n) {
    static uint32_t table[256];
    if (table[1] == 0)
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    crc = ~crc;
    while (n--) crc = table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

void be32(std::vector<uint8_t> &v, uint32_t x) {
    v.push_back(uint8_t(x >> 24));
    v.push_back(uint8_t(x >> 16));
    v.push_back(uint8_t(x >> 8));
    v.push_back(uint8_t(x));
}

void pngChunk(std::vector<uint8_t> &out, const char *type, const std::vector<uint8_t> &data) {
    be32(out, uint32_t(data.size()));
    size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    be32(out, crc32(0, &out[start], out.size() - start));
}

bool writePng(const std::string &path, unsigned w, unsigned h, const std::vector<uint8_t> &rgb) {
    std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<uint8_t> ihdr;
    be32(ihdr, w);
    be32(ihdr, h);
    ihdr.insert(ihdr.end(), {8, 2, 0, 0, 0});
    pngChunk(out, "IHDR", ihdr);
    std::vector<uint8_t> raw;
    for (unsigned y = 0; y < h; y++) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb.begin() + size_t(y) * w * 3, rgb.begin() + size_t(y + 1) * w * 3);
    }
    std::vector<uint8_t> z = {0x78, 0x01};
    uint32_t a = 1, b = 0;
    for (uint8_t c : raw) a = (a + c) % 65521, b = (b + a) % 65521;
    for (size_t off = 0;;) {
        size_t n = std::min<size_t>(65535, raw.size() - off);
        bool last = off + n >= raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(uint8_t(n));
        z.push_back(uint8_t(n >> 8));
        z.push_back(uint8_t(~n));
        z.push_back(uint8_t(~n >> 8));
        z.insert(z.end(), raw.begin() + off, raw.begin() + off + n);
        off += n;
        if (last) break;
    }
    be32(z, (b << 16) | a);
    pngChunk(out, "IDAT", z);
    pngChunk(out, "IEND", {});
    FILE *f = fopen(path.c_str(), "wb");
    if (f == nullptr) return false;
    bool ok = fwrite(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return ok;
}

/* the picture the VI shows, from RDRAM: origin, width, and the line count from
 * vStart and yScale (16-bit RGBA5551 or 32-bit RGBA, big-endian as the RDP
 * writes it) */
bool dumpRdram(const JfgViRegs &r, const std::string &path) {
    unsigned w = r.width & 0xFFF, vs = (r.v_start >> 16) & 0x3FF, ve = r.v_start & 0x3FF;
    unsigned h = ve > vs ? (ve - vs) / 2 * (r.y_scale & 0xFFF) / 0x400 : 0;
    unsigned type = r.status & 3;
    if (w == 0 || h == 0 || w > 1024 || h > 1024 || type < 2) {
        logf("live: retrace picture not dumped (VI status %X width %u lines %u)\n", r.status, w, h);
        return false;
    }
    std::vector<uint8_t> rgb(size_t(w) * h * 3);
    const uint8_t *fb = g_cfg.rdram + (r.origin & 0x7FFFFF);
    for (unsigned i = 0; i < w * h; i++) {
        if (type == 2) {
            unsigned p = (fb[i * 2] << 8) | fb[i * 2 + 1];
            rgb[i * 3 + 0] = uint8_t(((p >> 11) & 31) * 255 / 31);
            rgb[i * 3 + 1] = uint8_t(((p >> 6) & 31) * 255 / 31);
            rgb[i * 3 + 2] = uint8_t(((p >> 1) & 31) * 255 / 31);
        } else {
            rgb[i * 3 + 0] = fb[i * 4 + 0];
            rgb[i * 3 + 1] = fb[i * 4 + 1];
            rgb[i * 3 + 2] = fb[i * 4 + 2];
        }
    }
    return writePng(path, w, h, rgb);
}

/* the window as presented (PrintWindow with PW_RENDERFULLCONTENT: the
 * composited picture, which a plain BitBlt of a flip-model swap chain lacks) */
bool dumpWindow(const std::string &path) {
    RECT rc;
    if (!GetClientRect(g_hwnd, &rc)) return false;
    int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return false;
    HDC wdc = GetDC(g_hwnd);
    HDC mdc = CreateCompatibleDC(wdc);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof bi.bmiHeader;
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP bmp = CreateDIBSection(wdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mdc, bmp);
    const UINT PW_RENDERFULLCONTENT_ = 2;
    BOOL ok = PrintWindow(g_hwnd, mdc, PW_CLIENTONLY | PW_RENDERFULLCONTENT_);
    std::vector<uint8_t> rgb(size_t(w) * h * 3);
    if (ok && bits != nullptr) {
        const uint8_t *p = static_cast<const uint8_t *>(bits);
        for (int i = 0; i < w * h; i++) {
            rgb[i * 3 + 0] = p[i * 4 + 2];
            rgb[i * 3 + 1] = p[i * 4 + 1];
            rgb[i * 3 + 2] = p[i * 4 + 0];
        }
    }
    SelectObject(mdc, old);
    DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(g_hwnd, wdc);
    return ok && writePng(path, unsigned(w), unsigned(h), rgb);
}

void dumpFrame(const JfgViRegs &r, unsigned vi) {
    char name[64];
    snprintf(name, sizeof name, "jfg_%06u", vi);
    std::string base = std::string(g_cfg.dump_dir) + "/" + name;
    bool a = dumpRdram(r, base + "_n64.png");
    bool b = dumpWindow(base + "_window.png");
    g_dumps++;
    const RT64::GBI_F3DDKR::Stats &st = RT64::GBI_F3DDKR::stats();
    logf("live: retrace %u dumped: %s%s (%u tasks drawn so far; F3DDKR: %llu triangles, %llu texture offset tables, "
         "%llu offsets applied)\n",
         vi, a ? base.c_str() : "(no RDRAM picture)", b ? " and the window" : "", g_tasks,
         (unsigned long long) st.tris, (unsigned long long) st.texDma, (unsigned long long) st.texOffsetsUsed);
}

/* ---- display-list walk: a check before RT64 runs a task, and a dump (JFG_DL_DUMP) ----
 * Follows the task's lists as the F3DDKR handler will (segments, G_DL calls and
 * branches, G_DMADL runs, the 0xBF bases) and checks that every address a command
 * reads is inside RDRAM.  A task that fails is not drawn (the run goes on), and
 * the command is logged.  JFG_DL_DUMP=FIRST:COUNT in the environment prints the
 * commands of COUNT tasks from task FIRST. */
unsigned g_dumpFirst = ~0u, g_dumpCount;
unsigned g_badTasks;

uint32_t rd32(uint32_t a) {
    uint32_t v;
    memcpy(&v, g_cfg.rdram + a, 4);
    return v;
}

/* ---- the exe's own data, seen by the RSP --------------------------------------------
 * The game's C defines some of what its display lists point at (display lists,
 * vertices, matrices, viewports compiled into the exe), so those commands hold
 * host addresses (the exe sits at 0x40000000), which RT64, reading RDRAM by
 * physical address, can't reach.  The exe's data sections are copied into the
 * upper 4 MB of RDRAM before each task (the game uses only the lower 4 MB: its
 * heap ends at 0x80400000, memory.c), and the walk below rewrites each such
 * address to the copy's.  The rewritten words stay valid: the copy is at a fixed
 * place and refreshed for every task. */
struct HostSection {
    uint32_t va, size, mirror; /* host address, bytes, physical address of the copy */
};
std::vector<HostSection> g_hostSecs;
constexpr uint32_t MirrorBase = 0x400000, MirrorEnd = 0x800000;
unsigned g_rewrites;

void hostSectionsInit() {
    const uint8_t *base = reinterpret_cast<const uint8_t *>(GetModuleHandleW(nullptr));
    const IMAGE_DOS_HEADER *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const IMAGE_NT_HEADERS32 *nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    uint32_t at = MirrorBase;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        const DWORD c = s->Characteristics;
        if ((c & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_DISCARDABLE)) || !(c & IMAGE_SCN_MEM_READ)) continue;
        const uint32_t size = (s->Misc.VirtualSize + 15) & ~15u;
        if (at + size > MirrorEnd) {
            logf("live: the exe's section %.8s (+%X) doesn't fit in the RDRAM copy: left out\n", s->Name, size);
            continue;
        }
        g_hostSecs.push_back({uint32_t(uintptr_t(base)) + s->VirtualAddress, size, at});
        logf("live: exe section %.8s %08X+%X copied to RDRAM %06X for the RSP\n", s->Name,
             uint32_t(uintptr_t(base)) + s->VirtualAddress, size, at);
        at += size;
    }
}

void hostSectionsCopy() {
    for (const HostSection &h : g_hostSecs)
        memcpy(g_cfg.rdram + h.mirror, reinterpret_cast<const void *>(uintptr_t(h.va)), h.size);
}

/* a host address in the exe's data -> the K0 address of its copy (0 if it is none).  The game also
 * writes such addresses plus 0x80000000 (its "+ 0x80000000" spelling of a K0 address). */
uint32_t hostToRdram(uint32_t a) {
    for (int pass = 0; pass < 2; pass++, a ^= 0x80000000u)
        for (const HostSection &h : g_hostSecs)
            if (a - h.va < h.size) return 0x80000000u | (h.mirror + (a - h.va));
    return 0;
}

/* ---- the unloaded-vertex check ----
 * A triangle naming a vertex slot that no G_VTX of the task has loaded draws whatever the slot holds (in RT64,
 * a zero vertex with w 0: a spike across the screen).  Seen when data the RSP reads (in module data still in
 * assembly) was loaded at the wrong width, so its index bytes came out reversed (m014's HUD, round 91).  The walk
 * marks the slots each G_VTX loads (F3DDKR's destination and append rules) and checks every triangle's indices;
 * each triangle list found naming an unloaded (or out-of-range) slot is logged once (up to 40), and all are
 * counted in the end line. */
constexpr uint32_t DkrMaxVertices = 128;
std::set<uint32_t> g_unloadedSeen;
unsigned g_unloadedTris, g_unloadedLogged;

void checkTriangles(uint32_t at, uint32_t w0, uint32_t tris, const uint8_t *loaded) {
    const uint32_t count = ((w0 >> 20) & 15) + 1;
    for (uint32_t t = 0; t < count; t++) {
        const uint8_t *tri = g_cfg.rdram + tris + t * 16;
        uint32_t bad = DkrMaxVertices;
        for (uint32_t c = 1; c <= 3 && bad == DkrMaxVertices; c++)
            if (tri[c] >= DkrMaxVertices || !loaded[tri[c]]) bad = tri[c];
        if (bad == DkrMaxVertices) continue;
        g_unloadedTris++;
        if (g_unloadedLogged < 40 && g_unloadedSeen.insert(tris).second) {
            g_unloadedLogged++;
            logf("live: task %u: triangle %u of the list at %06X (command at %06X) names vertex %u, which no G_VTX "
                 "of the task loaded (flags %02X, vertices %u %u %u): a data width?\n", g_tasks, t, tris, at, bad,
                 tri[0], tri[1], tri[2], tri[3]);
        }
    }
}

bool walkTask(uint32_t dl, bool print) {
    const uint32_t size = g_cfg.rdram_size;
    uint32_t seg[16] = {0}, stack[18], matrixDmaBase = 0, vertexDmaBase = 0;
    uint8_t loaded[DkrMaxVertices] = {0};
    uint32_t lastLoadCount = 0;
    int sp = 0;
    unsigned n = 0;
    auto res = [&](uint32_t a) { return (seg[(a >> 24) & 15] + (a & 0xFFFFFF)) & 0xFFFFFF; };
    auto bad = [&](uint32_t at, uint32_t w0, uint32_t w1, uint32_t a, uint32_t len) {
        if (a + len <= size) return false;
        logf("live: task %u: command %08X %08X at %06X reads %06X+%X, outside RDRAM: the task is not drawn\n", g_tasks,
             w0, w1, at, a, len);
        return true;
    };
    uint32_t a = dl & 0xFFFFFF;
    struct Run { uint32_t at, end; } run = {0, 0}; /* a G_DMADL's commands */
    while (n++ < 100000) {
        uint32_t at = run.end != 0 ? run.at : a;
        if (at + 8 > size) {
            logf("live: task %u: display list runs to %06X, outside RDRAM: the task is not drawn\n", g_tasks, at);
            return false;
        }
        uint32_t w0 = rd32(at), w1 = rd32(at + 4), op = w0 >> 24;
        const bool addrCmd = (op >= 0x01 && op <= 0x07) || op == 0xBF || op == 0xFD || op == 0xFE || op == 0xFF ||
                             (op == 0xBC && (w0 & 0xFF) == 6);
        if (addrCmd) {
            const uint32_t m = hostToRdram(w1);
            if (m != 0) {
                if (print) logf("  %06X %08X %08X -> %08X (the exe's data)\n", at, w0, w1, m);
                w1 = m;
                memcpy(g_cfg.rdram + at + 4, &w1, 4);
                g_rewrites++;
            }
        }
        if (print) logf("  %06X %08X %08X\n", at, w0, w1);
        if (run.end != 0) {
            run.at += 8;
            if (run.at >= run.end) run.end = 0;
        } else {
            a += 8;
        }
        switch (op) {
        case 0x01: if (bad(at, w0, w1, (matrixDmaBase + res(w1)) & 0xFFFFFF, 0x40)) return false; break;
        case 0x04:
            if (bad(at, w0, w1, (vertexDmaBase + res(w1)) & 0xFFFFFF, (((w0 >> 19) & 31) + 1) * 10)) return false;
            {
                const uint32_t count = ((w0 >> 19) & 31) + 1;
                uint32_t dst = (w0 >> 9) & 0x7F;
                if ((w0 >> 16) & 1) dst += lastLoadCount;
                else lastLoadCount = count;
                for (uint32_t i = 0; i < count && dst + i < DkrMaxVertices; i++) loaded[dst + i] = 1;
            }
            break;
        case 0x05:
            if (bad(at, w0, w1, res(w1), (((w0 >> 20) & 15) + 1) * 16)) return false;
            checkTriangles(at, w0, res(w1), loaded);
            break;
        case 0xBF: matrixDmaBase = w0 & 0xFFFFFF, vertexDmaBase = w1 & 0xFFFFFF; break;
        case 0x07:
            if (bad(at, w0, w1, res(w1) & ~7u, ((w0 >> 16) & 0xFF) * 8)) return false;
            if (run.end == 0 && ((w0 >> 16) & 0xFF) != 0) run = {res(w1) & ~7u, (res(w1) & ~7u) + ((w0 >> 16) & 0xFF) * 8};
            break;
        case 0x06:
            if (bad(at, w0, w1, res(w1), 8)) return false;
            if (run.end != 0) break;   /* (not followed inside a G_DMADL run) */
            if (!((w0 >> 16) & 1)) {
                if (sp >= 18) {
                    logf("live: task %u: display lists nested too deep at %06X\n", g_tasks, at);
                    return false;
                }
                stack[sp++] = a;
            }
            a = res(w1);
            break;
        case 0xB8:
            if (run.end != 0) break;
            if (sp == 0) return true;
            a = stack[--sp];
            break;
        case 0xBC:
            if ((w0 & 0xFF) == 6) seg[((w0 >> 8) & 0xFFFF) / 4 & 15] = w1 & 0xFFFFFF;
            break;
        case 0xE4: case 0xE5: /* texture rectangles take the next two commands */
            if (run.end != 0) {
                run.at += 16;
                if (run.at >= run.end) run.end = 0;
            } else {
                a += 16;
            }
            break;
        default: break;
        }
    }
    logf("live: task %u: display list longer than 100000 commands: the task is not drawn\n", g_tasks);
    return false;
}

/* ---- input ------------------------------------------------------------------- */
SDL_GameController *g_pad;
unsigned short g_button;
signed char g_stickX, g_stickY;
unsigned g_vi; /* the last retrace seen (jfg_live_vi) */

/* ---- recording and play-back (environment, so the exe's options stay as they are) ----
 * JFG_RECORD=FILE      write controller 1, as the game reads it, to FILE: a line `@READ BUTTONS X Y` at every
 *                      change (the exe's --input format, which port/runner reads), with the retrace as a comment;
 *                      F12 writes a `# checkpoint retrace N` line (and saves that retrace's pictures when the exe
 *                      was given --dump-dir).
 * JFG_PLAYBACK=FILE    an --input-format file played first, until retrace JFG_PLAYBACK_UNTIL (as fast as it goes),
 *                      then the keyboard and the game controller take over: to record from a later point.
 * Each call of jfg_live_input is one controller read (os_hw.c calls it once per read when there is no --input). */
struct PlayLine {
    unsigned index;
    unsigned short buttons;
    signed char x, y;
};
std::vector<PlayLine> g_play;
unsigned g_playUntil;
bool g_playing;
FILE *g_rec;
unsigned g_reads, g_recLines, g_marks;
unsigned g_recLast = ~0u;

std::string envVar(const char *name) {
    char buf[1024];
    DWORD n = GetEnvironmentVariableA(name, buf, sizeof buf);
    return n > 0 && n < sizeof buf ? std::string(buf, n) : std::string();
}

bool playbackLoad(const std::string &path) {
    FILE *f = fopen(path.c_str(), "r");
    if (f == nullptr) return false;
    char line[256];
    unsigned idx = 0;
    while (fgets(line, sizeof line, f) != nullptr) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '@') idx = unsigned(strtoul(p + 1, &p, 0));
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == 0) continue;
        char *q;
        long b = strtol(p, &q, 0);
        if (q == p) continue;
        long x = strtol(q, &p, 0);
        long y = strtol(p, &q, 0);
        g_play.push_back({idx++, (unsigned short) b, (signed char) x, (signed char) y});
    }
    fclose(f);
    return true;
}

/* the play-back file's state at read n (the last line at or before it) */
void playbackState(unsigned n, unsigned short *b, signed char *x, signed char *y) {
    *b = 0, *x = *y = 0;
    for (const PlayLine &l : g_play) {
        if (l.index > n) break;
        *b = l.buttons, *x = l.x, *y = l.y;
    }
}

void recordRead(unsigned short b, signed char x, signed char y) {
    const unsigned s = (unsigned(b) << 16) | (unsigned(uint8_t(x)) << 8) | uint8_t(y);
    if (g_rec == nullptr || s == g_recLast) return;
    fprintf(g_rec, "@%u 0x%04X %d %d    # retrace %u%s\n", g_reads, b, x, y, g_vi, g_playing ? " (played back)" : "");
    fflush(g_rec);
    g_recLast = s;
    g_recLines++;
}

enum : unsigned short {
    N_A = 0x8000, N_B = 0x4000, N_Z = 0x2000, N_START = 0x1000, N_DU = 0x0800, N_DD = 0x0400, N_DL = 0x0200,
    N_DR = 0x0100, N_L = 0x0020, N_R = 0x0010, N_CU = 0x0008, N_CD = 0x0004, N_CL = 0x0002, N_CR = 0x0001
};

void openPad() {
    if (g_pad != nullptr) return;
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (SDL_IsGameController(i) && (g_pad = SDL_GameControllerOpen(i)) != nullptr) {
            logf("live: controller: %s\n", SDL_GameControllerName(g_pad));
            return;
        }
}

int axis(SDL_GameControllerAxis a) {
    int v = SDL_GameControllerGetAxis(g_pad, a);
    if (v > -8000 && v < 8000) return 0;
    return v * 80 / 32767;
}

/* controller 1 from the keyboard and the first game controller, with the
 * Blast Corps port's default bindings:
 *   stick: arrows / left stick          A: X / pad A          B: C / pad B or X
 *   Z: Z or Space / either trigger       START: Enter / Start  L, R: A, S / shoulders
 *   C buttons: I J K L / right stick     D-pad: T F G H / D-pad */
void pollInput() {
    const Uint8 *k = SDL_GetKeyboardState(nullptr);
    unsigned b = 0;
    int x = 0, y = 0;
    if (k[SDL_SCANCODE_X]) b |= N_A;
    if (k[SDL_SCANCODE_C]) b |= N_B;
    if (k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_SPACE]) b |= N_Z;
    if (k[SDL_SCANCODE_RETURN] && !(SDL_GetModState() & KMOD_ALT)) b |= N_START;
    if (k[SDL_SCANCODE_A]) b |= N_L;
    if (k[SDL_SCANCODE_S]) b |= N_R;
    if (k[SDL_SCANCODE_I]) b |= N_CU;
    if (k[SDL_SCANCODE_K]) b |= N_CD;
    if (k[SDL_SCANCODE_J]) b |= N_CL;
    if (k[SDL_SCANCODE_L]) b |= N_CR;
    if (k[SDL_SCANCODE_T]) b |= N_DU;
    if (k[SDL_SCANCODE_G]) b |= N_DD;
    if (k[SDL_SCANCODE_F]) b |= N_DL;
    if (k[SDL_SCANCODE_H]) b |= N_DR;
    if (k[SDL_SCANCODE_LEFT]) x -= 80;
    if (k[SDL_SCANCODE_RIGHT]) x += 80;
    if (k[SDL_SCANCODE_UP]) y += 80;
    if (k[SDL_SCANCODE_DOWN]) y -= 80;
    if (g_pad != nullptr) {
        auto btn = [](SDL_GameControllerButton c) { return SDL_GameControllerGetButton(g_pad, c) != 0; };
        if (btn(SDL_CONTROLLER_BUTTON_A)) b |= N_A;
        if (btn(SDL_CONTROLLER_BUTTON_B) || btn(SDL_CONTROLLER_BUTTON_X)) b |= N_B;
        if (btn(SDL_CONTROLLER_BUTTON_START)) b |= N_START;
        if (btn(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) b |= N_L;
        if (btn(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) b |= N_R;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_UP)) b |= N_DU;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) b |= N_DD;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) b |= N_DL;
        if (btn(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) b |= N_DR;
        if (SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 12000 ||
            SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 12000)
            b |= N_Z;
        int rx = axis(SDL_CONTROLLER_AXIS_RIGHTX), ry = axis(SDL_CONTROLLER_AXIS_RIGHTY);
        if (rx < -40) b |= N_CL;
        if (rx > 40) b |= N_CR;
        if (ry < -40) b |= N_CU;
        if (ry > 40) b |= N_CD;
        int lx = axis(SDL_CONTROLLER_AXIS_LEFTX), ly = -axis(SDL_CONTROLLER_AXIS_LEFTY);
        if (lx != 0 || ly != 0) x = lx, y = ly;
    }
    g_button = (unsigned short) b;
    g_stickX = (signed char) std::max(-80, std::min(80, x));
    g_stickY = (signed char) std::max(-80, std::min(80, y));
}

JfgViRegs g_lastRegs;

/* F12 while recording: a checkpoint at this retrace */
void markCheckpoint() {
    if (g_rec == nullptr) return;
    fprintf(g_rec, "# checkpoint retrace %u\n", g_vi);
    fflush(g_rec);
    g_marks++;
    logf("live: checkpoint marked at retrace %u\n", g_vi);
    if (g_cfg.dump_dir != nullptr) dumpFrame(g_lastRegs, g_vi);
}

void pumpEvents() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE)) g_quit = true;
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_F12 && !e.key.repeat) markCheckpoint();
        if (e.type == SDL_CONTROLLERDEVICEADDED) openPad();
        if (e.type == SDL_CONTROLLERDEVICEREMOVED && g_pad != nullptr && !SDL_GameControllerGetAttached(g_pad)) {
            SDL_GameControllerClose(g_pad);
            g_pad = nullptr;
        }
    }
    pollInput();
}

/* ---- pacing ------------------------------------------------------------------- */
LARGE_INTEGER g_freq, g_t0;
unsigned g_vi0;

void pace(unsigned vi) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_t0.QuadPart == 0) {
        g_t0 = now;
        g_vi0 = vi;
        return;
    }
    const double due = double(vi - g_vi0) / 60.0;
    double t = double(now.QuadPart - g_t0.QuadPart) / double(g_freq.QuadPart);
    if (t > due + 0.25) { /* far behind (a level load, a stall): start over */
        g_t0 = now;
        g_vi0 = vi;
        return;
    }
    while (t < due) {
        const double left = due - t;
        if (left > 0.002) Sleep(DWORD((left - 0.0015) * 1000.0));
        QueryPerformanceCounter(&now);
        t = double(now.QuadPart - g_t0.QuadPart) / double(g_freq.QuadPart);
    }
}

} // namespace

/* ---- the interface (jfg_live.h) ---------------------------------------------------- */

JFG_EXPORT int jfg_live_start(const JfgLiveConfig *config) {
    if (config == nullptr || config->version != JFG_LIVE_VERSION) return 0;
    g_cfg = *config;
    if (g_cfg.scale == 0) g_cfg.scale = 3;
    if (const char *d = getenv("JFG_DL_DUMP")) {
        g_dumpFirst = unsigned(strtoul(d, nullptr, 0));
        const char *c = strchr(d, ':');
        g_dumpCount = c != nullptr ? unsigned(strtoul(c + 1, nullptr, 0)) : 1;
    }
    for (unsigned i = 0; i < g_cfg.dump_count; i++) g_dumpAt.push_back(g_cfg.dump_at[i]);
    std::sort(g_dumpAt.begin(), g_dumpAt.end());
    QueryPerformanceFrequency(&g_freq);
    hostSectionsInit();
    timeBeginPeriod(1);
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
        logf("live: can't start SDL: %s\n", SDL_GetError());
        return 0;
    }
    SDL_Rect usable;
    unsigned scale = g_cfg.scale;
    if (SDL_GetDisplayUsableBounds(0, &usable) == 0)
        while (scale > 1 && (320 * scale > unsigned(usable.w) || 240 * scale + 40 > unsigned(usable.h))) scale--;
    /* JFG_WINDOW=hidden (the test runner's default): the window is put where no screen shows it (left of the
     * desktop), without a taskbar button and without taking the focus.  It is still a shown window, so the
     * renderer presents to it and the window's pictures (PrintWindow) come out as with a visible one (tried: a
     * hidden window, SDL_WINDOW_HIDDEN, gives black window pictures). */
    const std::string winMode = envVar("JFG_WINDOW");
    const bool offscreen = winMode == "hidden";
    int wx = SDL_WINDOWPOS_CENTERED, wy = SDL_WINDOWPOS_CENTERED;
    Uint32 wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
    if (offscreen) {
        SDL_SetHint(SDL_HINT_WINDOW_NO_ACTIVATION_WHEN_SHOWN, "1");
        wflags |= SDL_WINDOW_SKIP_TASKBAR;
        wx = GetSystemMetrics(SM_XVIRTUALSCREEN) - int(320 * scale) * 3 - 400;
        wy = GetSystemMetrics(SM_YVIRTUALSCREEN) + 40;
    }
    std::string title = "Jet Force Gemini (port)";
    const std::string rec = envVar("JFG_RECORD");
    if (!rec.empty()) title += " - recording: F12 marks a checkpoint, Esc ends";
    g_window = SDL_CreateWindow(title.c_str(), wx, wy, int(320 * scale), int(240 * scale), wflags);
    if (g_window == nullptr) {
        logf("live: can't create the window: %s\n", SDL_GetError());
        return 0;
    }
    SDL_SysWMinfo wm;
    SDL_VERSION(&wm.version);
    if (!SDL_GetWindowWMInfo(g_window, &wm)) {
        logf("live: SDL_GetWindowWMInfo: %s\n", SDL_GetError());
        return 0;
    }
    g_hwnd = wm.info.win.window;
    openPad();
    if (!winMode.empty()) logf("live: window mode %s\n", winMode.c_str());
    const std::string play = envVar("JFG_PLAYBACK");
    if (!play.empty()) {
        if (!playbackLoad(play)) {
            logf("live: JFG_PLAYBACK: can't read %s\n", play.c_str());
            return 0;
        }
        g_playUntil = unsigned(strtoul(envVar("JFG_PLAYBACK_UNTIL").c_str(), nullptr, 0));
        g_playing = true;
        logf("live: playing back %u input lines from %s until retrace %u, then the keyboard and controller\n",
             unsigned(g_play.size()), play.c_str(), g_playUntil);
    }
    if (!rec.empty()) {
        g_rec = fopen(rec.c_str(), "w");
        if (g_rec == nullptr) {
            logf("live: JFG_RECORD: can't write %s\n", rec.c_str());
            return 0;
        }
        fprintf(g_rec, "# controller 1 recorded by jfg_live.dll: `@READ BUTTONS STICK_X STICK_Y` at every change "
                       "(stage-2 --input format; port/runner reads it)\n");
        fflush(g_rec);
        logf("live: recording controller 1 to %s (F12 marks a checkpoint)\n", rec.c_str());
    }

    RT64::Application::Core core = {};
    core.window = g_hwnd;
    core.HEADER = g_header;
    core.RDRAM = g_cfg.rdram;
    core.DMEM = g_dmem;
    core.IMEM = g_imem;
    core.MI_INTR_REG = &MI_INTR_REG;
    core.DPC_START_REG = &DPC_START_REG;
    core.DPC_END_REG = &DPC_END_REG;
    core.DPC_CURRENT_REG = &DPC_CURRENT_REG;
    core.DPC_STATUS_REG = &DPC_STATUS_REG;
    core.DPC_CLOCK_REG = &DPC_CLOCK_REG;
    core.DPC_BUFBUSY_REG = &DPC_BUFBUSY_REG;
    core.DPC_PIPEBUSY_REG = &DPC_PIPEBUSY_REG;
    core.DPC_TMEM_REG = &DPC_TMEM_REG;
    core.VI_STATUS_REG = &VI_STATUS_REG;
    core.VI_ORIGIN_REG = &VI_ORIGIN_REG;
    core.VI_WIDTH_REG = &VI_WIDTH_REG;
    core.VI_INTR_REG = &VI_INTR_REG;
    core.VI_V_CURRENT_LINE_REG = &VI_V_CURRENT_LINE_REG;
    core.VI_TIMING_REG = &VI_TIMING_REG;
    core.VI_V_SYNC_REG = &VI_V_SYNC_REG;
    core.VI_H_SYNC_REG = &VI_H_SYNC_REG;
    core.VI_LEAP_REG = &VI_LEAP_REG;
    core.VI_H_START_REG = &VI_H_START_REG;
    core.VI_V_START_REG = &VI_V_START_REG;
    core.VI_V_BURST_REG = &VI_V_BURST_REG;
    core.VI_X_SCALE_REG = &VI_X_SCALE_REG;
    core.VI_Y_SCALE_REG = &VI_Y_SCALE_REG;
    core.checkInterrupts = checkInterrupts;

    RT64::ApplicationConfiguration appConfig;
    appConfig.useConfigurationFile = false;
    appConfig.detectDataPath = false;
    g_app = new RT64::Application(core, appConfig);
    g_app->userConfig.graphicsAPI =
        g_cfg.vulkan ? RT64::UserConfiguration::GraphicsAPI::Vulkan : RT64::UserConfiguration::GraphicsAPI::D3D12;
    /* Texture rectangles at the upscaled resolution too.  With RT64's default (ScaledOnly) a 1:1 rectangle samples
     * its texture at the native pixel grid, and at a window scale of 3 the glyphs' top sub-row came out one native
     * row above the rectangle's first texel row: the tile wraps there (mask 8) into TMEM the glyph does not use,
     * so every glyph of the menu font had a bar on top ('L' looked like 'C').  At scale 1 and 4, and with All,
     * the glyphs are the game's own (the framebuffer the game sees is right either way). */
    g_app->userConfig.upscale2D = RT64::UserConfiguration::Upscale2D::All;
    RT64::Application::SetupResult res = g_app->setup(GetCurrentThreadId());
    if (res != RT64::Application::SetupResult::Success || !g_app->device) {
        logf("live: RT64 could not start with %s (setup result %d)\n", g_cfg.vulkan ? "Vulkan" : "Direct3D 12", int(res));
        return 0;
    }
    /* the game's microcode, by name (see the top of this file) */
    g_app->interpreter->forceUCodeGBI(RT64::GBIUCode::F3DDKR);
    int pw, ph;
    SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
    logf("live: RT64 up (%s), window %dx%d pixels, microcode F3DDKR, pacing %s\n", g_cfg.vulkan ? "Vulkan" : "D3D12", pw,
         ph, g_cfg.pace ? "60 retraces/s" : "off");
    return 1;
}

JFG_EXPORT void jfg_live_gfx_task(unsigned ucode, unsigned ucode_data, unsigned dl, unsigned dl_size) {
    (void) ucode, (void) ucode_data, (void) dl_size;
    if (g_app == nullptr) return;
    g_tasks++;
    const bool print = g_tasks >= g_dumpFirst && g_tasks < g_dumpFirst + g_dumpCount;
    if (print) logf("live: task %u: display list %06X\n", g_tasks, dl & 0xFFFFFF);
    hostSectionsCopy();
    if (!walkTask(dl, print)) {
        g_badTasks++;
        return;
    }
    g_app->interpreter->forceUCodeGBI(RT64::GBIUCode::F3DDKR);
    g_app->processDisplayLists(g_cfg.rdram, dl & 0xFFFFFF, 0, true);
}

JFG_EXPORT int jfg_live_vi(const JfgViRegs *r, unsigned vi) {
    if (g_app == nullptr) return 0;
    VI_STATUS_REG = r->status;
    VI_ORIGIN_REG = r->origin;
    VI_WIDTH_REG = r->width;
    VI_INTR_REG = r->intr;
    VI_V_CURRENT_LINE_REG = 0;
    VI_TIMING_REG = r->burst;
    VI_V_SYNC_REG = r->v_sync;
    VI_H_SYNC_REG = r->h_sync;
    VI_LEAP_REG = r->leap;
    VI_H_START_REG = r->h_start;
    VI_V_START_REG = r->v_start;
    VI_V_BURST_REG = r->v_burst;
    VI_X_SCALE_REG = r->x_scale;
    VI_Y_SCALE_REG = r->y_scale;
    g_vi = vi;
    g_lastRegs = *r;
    if (g_playing && vi >= g_playUntil) {
        g_playing = false;
        logf("live: play-back done at retrace %u (read %u): the keyboard and controller now play\n", vi, g_reads);
    }
    if (g_cfg.pace && !g_playing) pace(vi);
    g_app->updateScreen();
    pumpEvents();
    if (g_cfg.dump_dir != nullptr) {
        bool due = std::binary_search(g_dumpAt.begin(), g_dumpAt.end(), vi) ||
                   (g_cfg.dump_every != 0 && vi != 0 && vi % g_cfg.dump_every == 0);
        if (due) dumpFrame(*r, vi);
    }
    return g_quit ? 0 : 1;
}

JFG_EXPORT void jfg_live_input(unsigned short *buttons, signed char *x, signed char *y) {
    if (g_playing) {
        playbackState(g_reads, buttons, x, y);
    } else {
        *buttons = g_button;
        *x = g_stickX;
        *y = g_stickY;
    }
    recordRead(*buttons, *x, *y);
    g_reads++;
}

/* Saved states (port/platform/host.c): RT64 seeds the colour combiner's NOISE input and its random alpha dither
 * from a count of the frames each of its two framebuffer renderers has drawn (RasterPS.hlsl,
 * initRand(FrParams.frameCount, ...)): the one drawing into RDRAM (the game's own picture) and the one drawing the
 * window's.  A run resumed from a state starts the DLL afresh, so the exe keeps the two counts in the state and
 * gives them back before the first task: without them see-through panels and static textures came out with other
 * noise than in the run from the boot.  `get` waits until the window's renderer has drawn every task sent. */
JFG_EXPORT void jfg_live_counters(unsigned *get, const unsigned *set) {
    if (g_app == nullptr) return;
    RT64::FramebufferRenderer &rdram = *g_app->state->framebufferRenderer;
    RT64::WorkloadQueue &queue = *g_app->workloadQueue;
    if (get != nullptr) {
        for (int i = 0; i < 5000; i++) {
            bool idle;
            {
                std::unique_lock<std::mutex> lock(queue.cursorMutex);
                idle = queue.writeCursor == queue.threadCursor;
            }
            if (idle) break;
            Sleep(1);
        }
        queue.waitForIdle();
        get[0] = rdram.frameParams.frameCount;
        get[1] = queue.framebufferRenderer->frameParams.frameCount;
    }
    if (set != nullptr) {
        queue.waitForIdle();
        rdram.frameParams.frameCount = set[0];
        queue.framebufferRenderer->frameParams.frameCount = set[1];
        logf("live: renderer frame counts %u and %u (from a saved state)\n", set[0], set[1]);
    }
}

JFG_EXPORT void jfg_live_end(void) {
    logf("live: %u gfx tasks (%u not drawn: bad addresses), %u frames dumped, %u addresses of the exe's data "
         "rewritten; RT64 interrupts SP %u DP %u\n",
         g_tasks, g_badTasks, g_dumps, g_rewrites, g_spIntr, g_dpIntr);
    logf("live: %u triangles named a vertex no G_VTX of their task loaded (%u lists logged)\n", g_unloadedTris,
         g_unloadedLogged);
    if (g_rec != nullptr) {
        fprintf(g_rec, "# end: retrace %u, %u controller reads\n", g_vi, g_reads);
        fclose(g_rec);
        g_rec = nullptr;
        logf("live: recording ended at retrace %u: %u reads, %u changes, %u checkpoints\n", g_vi, g_reads, g_recLines,
             g_marks);
    }
    if (g_pad != nullptr) SDL_GameControllerClose(g_pad);
    if (g_app != nullptr) g_app->end();
    if (g_window != nullptr) SDL_DestroyWindow(g_window);
    SDL_Quit();
    g_app = nullptr;
}
