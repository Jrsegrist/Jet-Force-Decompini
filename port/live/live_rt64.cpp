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
 *  - controller 1 from the keyboard or the SDL game controllers, by the Blast Corps port's bindings (with --play, those
 *    of the settings file the exe names in JFG_PLAY=FILE); --play's Rumble Pak motor to the game controller;
 *    the pacing's record at the end;
 *  - with --play only (JFG_PLAY=FILE): the file's [video] settings and the settings overlay (live_play.cpp, stage 6);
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
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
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
#include "live_play.h"   /* --play's video settings and the settings overlay (stage 6) */
#include "live_controls.h"   /* (stage 8, cam148) --play's dual stick and orbital camera */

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
std::atomic<bool> g_quit{false};   /* (set from the exe's console handler thread too: jfg_live_quit) */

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

/* ---- frame rate (stage 7, --play's video.framerate): the state the walk and the retrace keep ----
 * RT64 draws the in-between pictures itself (its frame interpolation: it matches each game frame's camera and draw
 * calls with the previous frame's and blends them); this file gives it, for every task, the game's own rate (from
 * the VI's frame-buffer swaps) or 0 for a cut (a frame not to be blended into: a load, a camera jump).  Read-only on
 * the game: the display lists and N64 memory are as with framerate = original.  Adapted from the Blast Corps port's
 * src/live/live_rt64.cpp (interpVi, interpTask; github.com/Jrsegrist/Blast-Decorps, MIT, by the same author).
 * (fps148) The game's extra tasks (small textures it draws for itself besides the frame) are marked auxiliary for
 * RT64 patch 0005 (interpAux; docs/port_fps.md). */
struct Interp {
    bool on;                          /* --play with framerate != original */
    uint32_t lastOrigin;              /* the VI's last frame buffer, the retrace it came, the last 3 intervals */
    unsigned lastSwapVi, intervals[3] = {2, 2, 2};
    unsigned swaps, frames, cuts, rate;
    unsigned lastTaskVi = ~0u;
    bool camFound, haveCam;           /* the task's camera (walkTask), the previous frame's */
    double cam[16], eye[3], fwd[3], lastMove;
    unsigned displayHz;               /* JFG_DISPLAY_HZ (testing): the display's rate as RT64 sees it, vsync off */
    bool log;                         /* JFG_INTERP_LOG=1 (testing): every frame's camera motion */
    unsigned repVi, repSwaps, repTasks, repPresents, repCuts;   /* at the last report */
    /* (fps148) the extra tasks: a task drawing only into images narrower than the VI's (a texture the game makes for
     * itself, such as the 64-wide one in much of the game) is marked to RT64 as an auxiliary workload (RT64 patch
     * 0005), drawn once as it is, so the frame's main task is matched with the last main task */
    bool auxOn = true;                /* JFG_INTERP_AUX=0 (testing): no task marked, RT64 as before patch 0005 */
    unsigned cimgs, cimgWidest;       /* the task's colour images (walkTask): how many, the widest */
    uint32_t cimgNarrow;              /* the address of its last one */
    unsigned aux, repAux;             /* tasks marked */
    unsigned auxInFrame, auxLastFrame;   /* extra tasks since the last main task, in the frame before */
    uint32_t auxImg, auxWidth;        /* the last extra task's image */
    unsigned auxLogs;                 /* stretch lines logged */
} g_interp;

/* an N64 Mtx (s15.16: 16 integer halfwords, then 16 fraction halfwords) at physical `a`, row-major */
void readMtx(uint32_t a, double f[16]) {
    for (int k = 0; k < 16; k++) {
        const uint32_t wi = rd32(a + (k & ~1) * 2), wf = rd32(a + 0x20 + (k & ~1) * 2);
        const uint32_t hi = (k & 1) ? (wi & 0xFFFF) : (wi >> 16), lo = (k & 1) ? (wf & 0xFFFF) : (wf >> 16);
        f[k] = double(int32_t((hi << 16) | lo)) / 65536.0;
    }
}

/* the camera of a view-times-projection matrix (row vectors; a perspective projection: column 3 is the view's z
 * axis): its eye and the direction it looks.  False for an orthographic matrix or one whose axes are not square. */
bool cameraOf(const double m[16], double eye[3], double fwd[3]) {
    double r[3], u[3], f[3];
    for (int i = 0; i < 3; i++) r[i] = m[i * 4 + 0], u[i] = m[i * 4 + 1], f[i] = -m[i * 4 + 3];
    const double a = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    const double b = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    const double n = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (a < 1e-6 || b < 1e-6 || n < 1e-6) return false;
    for (int i = 0; i < 3; i++) r[i] /= a, u[i] /= b, f[i] /= n;
    if (std::fabs(r[0] * u[0] + r[1] * u[1] + r[2] * u[2]) > 0.2 || std::fabs(r[0] * f[0] + r[1] * f[1] + r[2] * f[2]) > 0.2)
        return false;
    const double t0 = m[12] / a, t1 = m[13] / b, t2 = -m[15] / n;
    for (int i = 0; i < 3; i++) eye[i] = -(t0 * r[i] + t1 * u[i] + t2 * f[i]), fwd[i] = -f[i];
    return true;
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
        case 0x01:
            if (bad(at, w0, w1, (matrixDmaBase + res(w1)) & 0xFFFFFF, 0x40)) return false;
            /* (stage 7) the frame's camera: the first perspective matrix loaded into slot 0 as it is (F3DDKR) */
            if (g_interp.on && !g_interp.camFound && (((w0 >> 16) & 0x83) == 0)) {
                readMtx((matrixDmaBase + res(w1)) & 0xFFFFFF, g_interp.cam);
                double e[3], f[3];
                g_interp.camFound = cameraOf(g_interp.cam, e, f);
            }
            break;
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
        case 0xFF: /* (fps148, stage 7) the colour images the task draws into: an extra task's are all narrow */
            if (g_interp.on) {
                g_interp.cimgs++;
                g_interp.cimgWidest = std::max(g_interp.cimgWidest, (w0 & 0xFFF) + 1);
                g_interp.cimgNarrow = res(w1);
            }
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
std::vector<SDL_GameController *> g_pads; /* every game controller SDL reports, in the order they came */
unsigned short g_button;
signed char g_stickX, g_stickY;
bool g_gate; /* (--play) the settings overlay just closed: no input until everything is let go */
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

/* ---- the bindings --------------------------------------------------------------------
 * Controller 1 from the keyboard and the game controllers, bound as the Blast Corps port binds them: the same
 * [keyboard] and [controller] sections, names and defaults as its bc.ini (github.com/Jrsegrist/Blast-Decorps,
 * blastcorps/port, src/live/live_setup.cpp and live_input.cpp; MIT, by the same author), cut down to the N64 pad.
 * The defaults are the text below; with --play the exe names its settings file (JFG_PLAY=FILE, port/play/jfg.ini),
 * whose sections are read over them.  Without --play (the runner, the tools) only the defaults apply. */
enum { A_STICK_UP = 14, A_STICK_DOWN, A_STICK_LEFT, A_STICK_RIGHT, A_COUNT };
const unsigned short kButtonBits[14] = {N_A,  N_B,  N_Z, N_START, N_DU, N_DD, N_DL,
                                        N_DR, N_L, N_R, N_CU,    N_CD, N_CL, N_CR};
const char *const kActionNames[A_COUNT] = {"a",    "b",      "z",      "start",   "d_up",     "d_down",
                                           "d_left", "d_right", "l",      "r",       "c_up",     "c_down",
                                           "c_left", "c_right", "stick_up", "stick_down", "stick_left", "stick_right"};
struct PadInput {
    int button = -1; /* SDL_GameControllerButton, or */
    int axis = -1;   /* SDL_GameControllerAxis pushed one way (dir), or a trigger (dir 1) */
    int dir = 0;
};
struct Bindings {
    std::vector<SDL_Scancode> keys[A_COUNT];
    std::vector<PadInput> pad[14];
    int stick = 0;          /* the N64 stick from: 0 the left stick, 1 the right, -1 none */
    int deadzone = 7000;    /* of that stick, 0-32767 */
    int sensitivity = 100;  /* percent: 100 = the N64 stick's full range (80) at full tilt */
    int padIndex = 0;       /* which game controller plays (-1: all) */
} g_bind;

const char kDefaultBindings[] =
    "[keyboard]\n"
    "a = X\nb = C\nz = Z, Space\nstart = Return\nl = A\nr = S\n"
    "c_up = I\nc_down = K\nc_left = J\nc_right = L\nd_up = T\nd_down = G\nd_left = F\nd_right = H\n"
    "stick_up = Up\nstick_down = Down\nstick_left = Left\nstick_right = Right\n"
    "[controller]\n"
    "a = a\nb = b, x\nz = lefttrigger, righttrigger\nstart = start\nl = leftshoulder\nr = rightshoulder\n"
    "c_up = righty-\nc_down = righty+\nc_left = rightx-\nc_right = rightx+\n"
    "d_up = dpup\nd_down = dpdown\nd_left = dpleft\nd_right = dpright\n"
    "stick = left\ndeadzone = 7000\nsensitivity = 100\npad = 1\n";

std::string trimStr(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string lowerStr(std::string s) {
    for (char &ch : s) ch = char(tolower((unsigned char) ch));
    return s;
}

std::vector<std::string> splitList(const std::string &v) {
    std::vector<std::string> out;
    size_t p = 0;
    while (p <= v.size()) {
        size_t q = v.find(',', p);
        if (q == std::string::npos) q = v.size();
        std::string item = trimStr(v.substr(p, q - p));
        if (!item.empty()) out.push_back(item);
        p = q + 1;
    }
    return out;
}

bool parsePad(const std::string &item, PadInput &in) {
    std::string s = lowerStr(item);
    int dir = 0;
    if (!s.empty() && (s.back() == '+' || s.back() == '-')) {
        dir = s.back() == '+' ? 1 : -1;
        s.pop_back();
    }
    SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(s.c_str());
    if (b != SDL_CONTROLLER_BUTTON_INVALID && dir == 0) {
        in.button = b;
        return true;
    }
    SDL_GameControllerAxis a = SDL_GameControllerGetAxisFromString(s.c_str());
    if (a == SDL_CONTROLLER_AXIS_INVALID) return false;
    const bool trigger = a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
    if (trigger ? dir == -1 : dir == 0) return false;
    in.axis = a;
    in.dir = trigger ? 1 : dir;
    return true;
}

bool parseIntIn(const std::string &v, int lo, int hi, int &out) {
    char *end;
    long n = strtol(v.c_str(), &end, 10);
    if (v.empty() || *end != 0 || n < lo || n > hi) return false;
    out = int(n);
    return true;
}

/* the [keyboard] and [controller] sections of `text` over g_bind; other sections are the exe's */
void parseBindings(const std::string &text, const std::string &name) {
    std::string section;
    size_t pos = 0;
    int lineNo = 0;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string line = trimStr(text.substr(pos, eol - pos));
        pos = eol + 1;
        lineNo++;
        if (lineNo == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line = trimStr(line.substr(3)); /* Notepad's BOM */
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') {
            size_t close = line.find(']');
            section = lowerStr(trimStr(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
            continue;
        }
        if (section != "keyboard" && section != "controller") continue;
        size_t eq = line.find('=');
        auto warn = [&](const std::string &msg) {
            logf("live: %s line %d: %s\n", name.c_str(), lineNo, msg.c_str());
        };
        if (eq == std::string::npos) {
            warn("\"" + line + "\" is not \"key = value\"");
            continue;
        }
        const std::string key = lowerStr(trimStr(line.substr(0, eq))), v = trimStr(line.substr(eq + 1));
        int act = -1;
        for (int i = 0; i < A_COUNT; i++)
            if (key == kActionNames[i]) act = i;
        bool ok = true;
        if (section == "controller" && key == "stick") {
            const std::string l = lowerStr(v);
            if (l == "left") g_bind.stick = 0;
            else if (l == "right") g_bind.stick = 1;
            else if (l == "none" || l.empty()) g_bind.stick = -1;
            else ok = false;
        } else if (section == "controller" && key == "deadzone") {
            ok = parseIntIn(v, 0, 32767, g_bind.deadzone);
        } else if (section == "controller" && key == "sensitivity") {
            ok = parseIntIn(v, 10, 400, g_bind.sensitivity);
        } else if (section == "controller" && key == "pad") {
            const std::string l = lowerStr(v);
            int n;
            if (l == "any" || l == "all") g_bind.padIndex = -1;
            else ok = parseIntIn(l, 1, 16, n) && (g_bind.padIndex = n - 1, true);
        } else if (act < 0) {
            ok = false;
        } else if (section == "keyboard") {
            g_bind.keys[act].clear();
            for (const std::string &item : splitList(v)) {
                SDL_Scancode sc = SDL_GetScancodeFromName(item.c_str());
                if (sc == SDL_SCANCODE_UNKNOWN) warn("unknown key name \"" + item + "\" for " + key);
                else g_bind.keys[act].push_back(sc);
            }
        } else if (act >= A_STICK_UP) {
            ok = false; /* (the controller's stick is `stick`) */
        } else {
            g_bind.pad[act].clear();
            for (const std::string &item : splitList(v)) {
                PadInput in;
                if (parsePad(item, in)) g_bind.pad[act].push_back(in);
                else warn("unknown controller input \"" + item + "\" for " + key);
            }
        }
        if (!ok) warn("\"" + line + "\" is not understood (unknown key or bad value; the default is used)");
    }
}

void bindingsLoad() {
    parseBindings(kDefaultBindings, "defaults");
    const std::string file = envVar("JFG_PLAY");
    if (file.empty()) return;
    FILE *f = fopen(file.c_str(), "rb");
    if (f == nullptr) {
        logf("live: no settings file %s: the default controls\n", file.c_str());
        return;
    }
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    fclose(f);
    parseBindings(text, file);
    logf("live: controls from %s (controller: stick %s, dead zone %d, sensitivity %d%%, pad %s)\n", file.c_str(),
         g_bind.stick == 0 ? "left" : g_bind.stick == 1 ? "right" : "none", g_bind.deadzone, g_bind.sensitivity,
         g_bind.padIndex < 0 ? "any" : std::to_string(g_bind.padIndex + 1).c_str());
}

/* every game controller SDL knows: detached ones closed, new ones opened (logged) */
void scanPads() {
    for (size_t i = 0; i < g_pads.size();)
        if (!SDL_GameControllerGetAttached(g_pads[i])) {
            logf("live: controller %u removed\n", unsigned(i + 1));
            SDL_GameControllerClose(g_pads[i]);
            g_pads.erase(g_pads.begin() + std::ptrdiff_t(i));
        } else {
            i++;
        }
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i)) continue;
        const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(i);
        bool have = false;
        for (SDL_GameController *p : g_pads) have |= SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(p)) == id;
        if (have) continue;
        SDL_GameController *p = SDL_GameControllerOpen(i);
        if (p == nullptr) continue;
        g_pads.push_back(p);
        logf("live: controller %u: %s%s\n", unsigned(g_pads.size()), SDL_GameControllerName(p) ? SDL_GameControllerName(p) : "?",
             SDL_GameControllerHasRumble(p) ? " (can rumble)" : "");
    }
}

/* the controllers that play ([controller] pad) */
std::vector<SDL_GameController *> activePads() {
    std::vector<SDL_GameController *> out;
    if (g_bind.padIndex < 0) out = g_pads;
    else if (size_t(g_bind.padIndex) < g_pads.size()) out.push_back(g_pads[size_t(g_bind.padIndex)]);
    return out;
}

/* (--play) the settings overlay's view of the playing controllers: every button (a bit per SDL_GameControllerButton)
 * and the axis pushed furthest */
void padState(uint32_t &buttons, int16_t *axes) {
    buttons = 0;
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) axes[a] = 0;
    for (SDL_GameController *p : activePads()) {
        for (int i = 0; i < SDL_CONTROLLER_BUTTON_MAX && i < 32; i++)
            if (SDL_GameControllerGetButton(p, SDL_GameControllerButton(i))) buttons |= 1u << i;
        for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) {
            const int16_t v = SDL_GameControllerGetAxis(p, SDL_GameControllerAxis(a));
            if (std::abs(int(v)) > std::abs(int(axes[a]))) axes[a] = v;
        }
    }
}

/* an axis as an N64 stick value (-80..80 at full tilt), 0 inside the dead zone; the sensitivity scales the stick */
int padAxis(SDL_GameController *p, int a, bool stick) {
    const int v = SDL_GameControllerGetAxis(p, SDL_GameControllerAxis(a));
    if (v > -g_bind.deadzone && v < g_bind.deadzone) return 0;
    if (!stick || g_bind.sensitivity == 100) return v * 80 / 32767;
    return int(double(v) * 80.0 * g_bind.sensitivity / (100.0 * 32767.0));
}

bool padActive(SDL_GameController *p, const PadInput &in) {
    if (in.button >= 0) return SDL_GameControllerGetButton(p, SDL_GameControllerButton(in.button)) != 0;
    if (in.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || in.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
        return SDL_GameControllerGetAxis(p, SDL_GameControllerAxis(in.axis)) > 12000;
    return padAxis(p, in.axis, false) * in.dir > 40;
}

/* controller 1 from the keyboard and the playing game controllers, by the bindings (defaults: arrows / left stick
 * the stick, X / A the A button, C / B or X the B button, Z or Space / either trigger Z, Enter / Start, A and S /
 * shoulders L and R, I J K L / right stick the C buttons, T F G H / D-pad the D-pad) */
void pollInput() {
    const Uint8 *k = SDL_GetKeyboardState(nullptr);
    const bool altEnter = (SDL_GetModState() & KMOD_ALT) != 0;
    auto keyDown = [&](int act) {
        for (SDL_Scancode sc : g_bind.keys[act])
            if (k[sc] && !(altEnter && sc == SDL_SCANCODE_RETURN)) return true;
        return false;
    };
    unsigned b = 0;
    int x = 0, y = 0;
    for (int i = 0; i < 14; i++)
        if (keyDown(i)) b |= kButtonBits[i];
    if (keyDown(A_STICK_LEFT)) x -= 80;
    if (keyDown(A_STICK_RIGHT)) x += 80;
    if (keyDown(A_STICK_UP)) y += 80;
    if (keyDown(A_STICK_DOWN)) y -= 80;
    uint32_t pb = 0;   /* (stage 8, cam148) --play: the controllers' state, before the bindings (the orbit's hold) */
    int16_t ax[SDL_CONTROLLER_AXIS_MAX] = {};
    if (livecontrols::active()) {
        padState(pb, ax);
        livecontrols::padButtons(pb);
    }
    for (SDL_GameController *p : activePads()) {
        for (int i = 0; i < 14; i++)
            for (const PadInput &in : g_bind.pad[i])
                if (!livecontrols::padInputTaken(in.button, in.axis) && padActive(p, in)) b |= kButtonBits[i];   /* (cam148) */
        if (g_bind.stick >= 0) {
            const bool right = g_bind.stick == 1;
            int lx = padAxis(p, right ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_LEFTX, true);
            int ly = -padAxis(p, right ? SDL_CONTROLLER_AXIS_RIGHTY : SDL_CONTROLLER_AXIS_LEFTY, true);
            if (lx != 0 || ly != 0) x = lx, y = ly;
        }
    }
    if (livecontrols::active())   /* (stage 8, cam148) --play: the dual-stick mapping and the orbit's input */
        livecontrols::padRead(b, x, y, pb, ax, g_bind.deadzone, g_bind.sensitivity);
    /* after the settings overlay (--play): nothing reaches the game until the keys and buttons that closed it are let
     * go (g_gate, live_play.cpp) */
    if (g_gate) {
        if (b != 0 || x != 0 || y != 0) b = 0, x = y = 0;
        else g_gate = false;
    }
    g_button = (unsigned short) b;
    g_stickX = (signed char) std::max(-80, std::min(80, x));
    g_stickY = (signed char) std::max(-80, std::min(80, y));
}

/* ---- the Rumble Pak's motor (--play: os_hw.c's Rumble Pak, through the exe) ---------------
 * The game runs the motor in pulses (4BC70.c rumble_motors_run: on above a strength, off below another, and between
 * them on and off by turns), as the pak's motor would feel them.  The controller gets the share of the last 8
 * retraces the motor ran as its strength, renewed while it lasts, and is stopped once the motor has been off for
 * 8 retraces. */
bool g_motor;
unsigned g_motorBits, g_motorLevel, g_motorRenew, g_motorCalls;
bool g_noRumbleLogged;

bool canRumble() {
    for (SDL_GameController *p : activePads())
        if (SDL_GameControllerHasRumble(p)) return true;
    return false;
}

void rumbleRetrace() {
    g_motorBits = ((g_motorBits << 1) | (g_motor ? 1u : 0u)) & 0xFF;
    unsigned on = 0;
    for (unsigned b = g_motorBits; b; b &= b - 1) on++;
    const unsigned level = on * 0xFFFFu / 8;
    if (level == g_motorLevel && (level == 0 || ++g_motorRenew < 30)) return;
    g_motorLevel = level;
    g_motorRenew = 0;
    for (SDL_GameController *p : activePads()) {
        if (!SDL_GameControllerHasRumble(p)) continue;
        /* (the low-frequency motor at the level, the high-frequency one at half: one motor, as in the pak) */
        SDL_GameControllerRumble(p, Uint16(level), Uint16(level / 2), level ? 250 : 0);
        g_motorCalls++;
    }
}

JfgViRegs g_lastRegs;
unsigned g_menuTestVi, g_statusVi = 600;   /* (--play, JFG_MENU_TEST) */
std::string g_menuTest;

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
        if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED) scanPads();
        if (liveplay::active() && liveplay::event(e)) continue; /* (--play: the overlay's keys) */
        if (livecontrols::active() && livecontrols::event(e)) continue; /* (stage 8, cam148: the mouse) */
        if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_ESCAPE)) g_quit = true;
        if (e.type == SDL_KEYDOWN && e.key.keysym.scancode == SDL_SCANCODE_F12 && !e.key.repeat) markCheckpoint();
    }
    /* (--play: the settings overlay opens next, so this retrace's controller is left out: its Back+Start) */
    if (liveplay::active() && liveplay::menuWanted()) g_button = 0, g_stickX = g_stickY = 0;
    else pollInput();
    rumbleRetrace();
}

/* ---- pacing ------------------------------------------------------------------- */
LARGE_INTEGER g_freq, g_t0;
unsigned g_vi0;

/* the pacing's record, logged at the end (jfg_live_end): the real time between paced retraces, how often the
 * pacing had to start over (more than 0.25 s behind), and the game's own frames (graphics tasks) per second */
struct PaceStats {
    std::vector<float> ms;      /* the time between one paced retrace's release and the next's */
    LARGE_INTEGER last{}, first{};
    unsigned firstVi = 0, lastVi = 0, firstTasks = 0, restarts = 0;
} g_pst;

void paceRecord(LARGE_INTEGER now, unsigned vi) {
    if (g_pst.first.QuadPart == 0) {
        g_pst.first = now;
        g_pst.firstVi = vi;
        g_pst.firstTasks = g_tasks;
    } else {
        g_pst.ms.push_back(float(double(now.QuadPart - g_pst.last.QuadPart) * 1000.0 / double(g_freq.QuadPart)));
    }
    g_pst.last = now;
    g_pst.lastVi = vi;
}

void paceReport() {
    if (g_pst.ms.size() < 2) return;
    std::vector<float> s = g_pst.ms;
    std::sort(s.begin(), s.end());
    double sum = 0;
    unsigned late = 0;
    for (float m : s) sum += m, late += m > 20.0f;
    auto pct = [&](double p) { return s[std::min(s.size() - 1, size_t(p * double(s.size() - 1) + 0.5))]; };
    const double secs = double(g_pst.last.QuadPart - g_pst.first.QuadPart) / double(g_freq.QuadPart);
    logf("live: pacing: %u retraces in %.2f s (%.3f a second; the N64: 60); between retraces mean %.3f ms, median %.3f, "
         "95%% %.3f, 99%% %.3f, max %.3f; %u over 20 ms; %u restarts (over 0.25 s behind); game frames %.2f a second\n",
         g_pst.lastVi - g_pst.firstVi, secs, secs > 0 ? (g_pst.lastVi - g_pst.firstVi) / secs : 0.0, sum / double(s.size()),
         pct(0.5), pct(0.95), pct(0.99), s.back(), late, g_pst.restarts,
         secs > 0 ? (g_tasks - g_pst.firstTasks) / secs : 0.0);
}

void pace(unsigned vi) {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (g_t0.QuadPart == 0) {
        g_t0 = now;
        g_vi0 = vi;
        paceRecord(now, vi);
        return;
    }
    const double due = double(vi - g_vi0) / 60.0;
    double t = double(now.QuadPart - g_t0.QuadPart) / double(g_freq.QuadPart);
    if (t > due + 0.25) { /* far behind (a level load, a stall): start over */
        g_t0 = now;
        g_vi0 = vi;
        g_pst.restarts++;
        paceRecord(now, vi);
        return;
    }
    while (t < due) {
        const double left = due - t;
        if (left > 0.002) Sleep(DWORD((left - 0.0015) * 1000.0));
        QueryPerformanceCounter(&now);
        t = double(now.QuadPart - g_t0.QuadPart) / double(g_freq.QuadPart);
    }
    paceRecord(now, vi);
}

/* ---- frame rate (stage 7; the state is with the display-list walk above) ---- */
constexpr unsigned kCutGap = 8;          /* retraces without a task: a load or a stall, the next frame is a cut */
constexpr double kCutMove = 400.0;       /* world units the camera may move in a frame ... */
constexpr double kCutMoveFactor = 4.0;   /* ... or this many times as far as the frame before */
constexpr double kCutTurnDeg = 40.0;     /* degrees the camera may turn in a frame */

bool interpWanted() {
    return liveplay::active() && liveplay::video().framerate != 0;
}

/* every retrace: the game's cadence from the VI's frame-buffer swaps */
void interpVi(const JfgViRegs &r, unsigned vi) {
    if ((r.status & 3) == 0 || r.origin == g_interp.lastOrigin) return;
    if (g_interp.lastSwapVi != 0) {
        g_interp.intervals[0] = g_interp.intervals[1];
        g_interp.intervals[1] = g_interp.intervals[2];
        g_interp.intervals[2] = std::max(1u, std::min(6u, vi - g_interp.lastSwapVi));
    }
    g_interp.lastOrigin = r.origin;
    g_interp.lastSwapVi = vi;
    g_interp.swaps++;
}

/* every task, after the walk found its camera and before RT64 reads it: the rate RT64 interpolates from, or 0 for a
 * cut.  RT64 forgets it after every task (State::clearExtended), so it is given every time. */
void interpTask() {
    g_interp.frames++;
    const char *why = nullptr;
    if (g_interp.lastTaskVi != ~0u && g_vi - g_interp.lastTaskVi > kCutGap) why = "a pause in the game's frames";
    g_interp.lastTaskVi = g_vi;
    double eye[3], fwd[3];
    if (g_interp.camFound && cameraOf(g_interp.cam, eye, fwd)) {
        if (g_interp.haveCam) {
            const double dx = eye[0] - g_interp.eye[0], dy = eye[1] - g_interp.eye[1], dz = eye[2] - g_interp.eye[2];
            const double move = std::sqrt(dx * dx + dy * dy + dz * dz);
            const double dot = fwd[0] * g_interp.fwd[0] + fwd[1] * g_interp.fwd[1] + fwd[2] * g_interp.fwd[2];
            const double turn = std::acos(std::max(-1.0, std::min(1.0, dot))) * 57.29577951308232;
            if (g_interp.log)
                logf("live: interp task %u (retrace %u): camera moved %.1f turned %.1f deg (eye %.0f %.0f %.0f)\n",
                     g_tasks, g_vi, move, turn, eye[0], eye[1], eye[2]);
            if (why == nullptr && move > kCutMove && move > kCutMoveFactor * g_interp.lastMove) why = "camera jump";
            if (why == nullptr && turn > kCutTurnDeg) why = "camera turn";
            g_interp.lastMove = move;
        }
        memcpy(g_interp.eye, eye, sizeof eye);
        memcpy(g_interp.fwd, fwd, sizeof fwd);
        g_interp.haveCam = true;
    } /* (a task with no camera, such as a small offscreen picture, leaves the last camera as it was) */
    unsigned iv[3] = {g_interp.intervals[0], g_interp.intervals[1], g_interp.intervals[2]};
    std::sort(iv, iv + 3);
    const unsigned rate = why != nullptr ? 0u : 60u / iv[1];
    if (why != nullptr) {
        g_interp.cuts++;
        if (g_interp.log || g_interp.cuts <= 200)
            logf("live: task %u (retrace %u) shown without in-between pictures (%s)\n", g_tasks, g_vi, why);
    }
    g_app->state->setRefreshRate(uint16_t(rate));
    g_interp.rate = rate;
}

/* (fps148) every task, after the walk: an extra task (it draws only into images narrower than the VI's picture: a
 * texture the game makes for itself) or the frame's main task.  An extra task is marked to RT64 as an auxiliary
 * workload (RT64 patch 0005: drawn once as it is; the main tasks are matched with each other).  Logs where the number
 * of extra tasks a frame changes (at most 300 lines), with the image the last one drew into. */
bool interpAux() {
    const unsigned viWidth = g_lastRegs.width & 0xFFF;
    const bool extra = g_interp.cimgs > 0 && viWidth >= 160 && g_interp.cimgWidest < viWidth;
    if (extra) {
        g_interp.auxInFrame++;
        g_interp.auxImg = g_interp.cimgNarrow;
        g_interp.auxWidth = g_interp.cimgWidest;
        if (g_interp.auxOn) g_interp.aux++;
        return g_interp.auxOn;   /* (JFG_INTERP_AUX=0: found and logged, not marked) */
    }
    if (g_interp.auxInFrame != g_interp.auxLastFrame && g_interp.auxLogs < 300) {
        g_interp.auxLogs++;
        if (g_interp.auxInFrame != 0)
            logf("live: frame rate: from retrace %u (task %u) %u extra task(s) a frame, the last into a %u-wide image "
                 "at %06X: drawn once each, as they are\n", g_vi, g_tasks, g_interp.auxInFrame, g_interp.auxWidth,
                 g_interp.auxImg);
        else
            logf("live: frame rate: from retrace %u (task %u) no extra task a frame\n", g_vi, g_tasks);
    }
    g_interp.auxLastFrame = g_interp.auxInFrame;
    g_interp.auxInFrame = 0;
    return false;
}

/* the counts since the last report: game frames shown, tasks, pictures presented */
void interpReport(unsigned vi, const char *when) {
    uint32_t target = 0, original = 0, display = 0;
    {
        std::scoped_lock<std::mutex> lock(g_app->sharedQueueResources->configurationMutex);
        target = g_app->sharedQueueResources->targetRate;
        original = g_app->sharedQueueResources->viOriginalRate;
        display = g_app->sharedQueueResources->swapChainRate;
    }
    const unsigned presents = liveplay::presents(), retraces = vi - g_interp.repVi;
    logf("live: frame rate%s: retraces %u-%u: %u game frames shown (VI swaps), %u tasks (%u extra, marked), %u pictures "
         "presented (%.2f a retrace, %.2f a game frame); RT64: the game's rate %u, target %u, display %u; %u cuts\n",
         when, g_interp.repVi, vi, g_interp.swaps - g_interp.repSwaps, g_tasks - g_interp.repTasks,
         g_interp.aux - g_interp.repAux,
         presents - g_interp.repPresents, retraces ? double(presents - g_interp.repPresents) / retraces : 0.0,
         g_interp.swaps != g_interp.repSwaps ? double(presents - g_interp.repPresents) / (g_interp.swaps - g_interp.repSwaps)
                                             : 0.0,
         original, target, display, g_interp.cuts - g_interp.repCuts);
    g_interp.repVi = vi;
    g_interp.repSwaps = g_interp.swaps;
    g_interp.repTasks = g_tasks;
    g_interp.repPresents = presents;
    g_interp.repCuts = g_interp.cuts;
    g_interp.repAux = g_interp.aux;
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
    /* --play (the exe names its settings file in JFG_PLAY): the [video] settings (live_play.cpp).  Without it (the
     * runner, the tools) none of them is read, and nothing below changes. */
    const std::string playFile = envVar("JFG_PLAY");
    if (!playFile.empty()) liveplay::load(playFile, g_cfg.scale, g_cfg.vulkan != 0, g_cfg.log);
    SDL_Rect usable;
    const bool haveUsable = SDL_GetDisplayUsableBounds(0, &usable) == 0;
    unsigned scale = g_cfg.scale;
    if (haveUsable)
        while (scale > 1 && (320 * scale > unsigned(usable.w) || 240 * scale + 40 > unsigned(usable.h))) scale--;
    int winW = int(320 * scale), winH = int(240 * scale);
    if (liveplay::active() && liveplay::video().windowW != 0) {
        /* window = WxH: that size, made smaller (keeping its shape) where the screen is smaller */
        liveplay::windowSize(winW, winH);
        if (haveUsable && (winW > usable.w || winH + 40 > usable.h)) {
            const double k = std::min(double(usable.w) / winW, double(usable.h - 40) / winH);
            winW = std::max(320, int(winW * k)), winH = std::max(240, int(winH * k));
        }
    }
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
        wx = GetSystemMetrics(SM_XVIRTUALSCREEN) - winW * 3 - 400;
        wy = GetSystemMetrics(SM_YVIRTUALSCREEN) + 40;
    }
    std::string title = "Jet Force Gemini (port)";
    const std::string rec = envVar("JFG_RECORD");
    if (!rec.empty()) title += " - recording: F12 marks a checkpoint, Esc ends";
    if (liveplay::active()) title += "  (F1: settings)";
    g_window = SDL_CreateWindow(title.c_str(), wx, wy, winW, winH, wflags);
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
    bindingsLoad();
    if (liveplay::active()) {   /* (stage 8, cam148) --play: [controls] */
        livecontrols::load(playFile, g_cfg.log);
        livecontrols::start(g_window);
    }
    scanPads();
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
    if (liveplay::active()) liveplay::beforeSetup(g_app); /* (--play: resolution, aspect, msaa, filtering) */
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
    if (liveplay::active()) {
        liveplay::Env env;
        env.app = g_app;
        env.window = g_window;
        env.hidden = offscreen;
        env.padState = padState;
        env.shot = [](const char *name) {
            if (g_cfg.dump_dir == nullptr) return;
            char file[64];
            snprintf(file, sizeof file, "/jfg_%06u_%s.png", g_vi, name);
            const std::string path = std::string(g_cfg.dump_dir) + file;
            const bool ok = dumpWindow(path);
            logf("live: retrace %u: %s %s\n", g_vi, ok ? "window picture saved to" : "could not save", path.c_str());
        };
        env.quitRequested = [] { return g_quit.load(); };
        env.quit = [] { g_quit = true; };
        liveplay::start(env);
        /* (stage 7, testing) JFG_DISPLAY_HZ=N: RT64 takes the display's refresh rate to be N and vsync is off, so a
         * frame rate above a 60 Hz display's can be tried; JFG_INTERP_LOG=1: every frame's camera motion */
        g_interp.displayHz = unsigned(strtoul(envVar("JFG_DISPLAY_HZ").c_str(), nullptr, 0));
        g_interp.log = envVar("JFG_INTERP_LOG") == "1";
        /* (fps148, testing) JFG_INTERP_AUX=0: the extra tasks are found and logged but not marked to RT64 */
        g_interp.auxOn = envVar("JFG_INTERP_AUX") != "0";
        if (!g_interp.auxOn) logf("live: JFG_INTERP_AUX=0: extra tasks not marked (testing)\n");
        if (g_interp.displayHz != 0) {
            g_app->swapChain->setVsyncEnabled(false);
            logf("live: JFG_DISPLAY_HZ: the display taken as %u Hz, vsync off (testing)\n", g_interp.displayHz);
        }
        /* JFG_MENU_TEST=RETRACE:KEY=VALUE;... (testing): at that retrace the overlay opens, makes those changes as a
         * player would, saves its picture (with --dump-dir) and closes, writing the settings file */
        const std::string test = envVar("JFG_MENU_TEST");
        const size_t colon = test.find(':');
        if (colon != std::string::npos) {
            g_menuTestVi = unsigned(strtoul(test.c_str(), nullptr, 0));
            g_menuTest = test.substr(colon + 1);
            logf("live: JFG_MENU_TEST: the settings overlay opens at retrace %u with \"%s\"\n", g_menuTestVi,
                 g_menuTest.c_str());
        }
    }
    return 1;
}

JFG_EXPORT void jfg_live_gfx_task(unsigned ucode, unsigned ucode_data, unsigned dl, unsigned dl_size) {
    (void) ucode, (void) ucode_data, (void) dl_size;
    if (g_app == nullptr) return;
    g_tasks++;
    const bool print = g_tasks >= g_dumpFirst && g_tasks < g_dumpFirst + g_dumpCount;
    if (print) logf("live: task %u: display list %06X\n", g_tasks, dl & 0xFFFFFF);
    hostSectionsCopy();
    /* (stage 7: --play's framerate) */
    const bool interp = interpWanted();
    if (interp != g_interp.on) {
        g_interp.on = interp;
        g_interp.haveCam = false;
        g_interp.lastTaskVi = ~0u;
        g_interp.repVi = g_vi, g_interp.repSwaps = g_interp.swaps, g_interp.repTasks = g_tasks - 1;
        g_interp.repPresents = liveplay::presents(), g_interp.repCuts = g_interp.cuts;
        logf("live: frame rate %s from retrace %u\n", interp ? "above the game's own (in-between pictures)" : "original",
             g_vi);
    }
    g_interp.camFound = false;
    g_interp.cimgs = g_interp.cimgWidest = 0;   /* (fps148) */
    if (!walkTask(dl, print)) {
        g_badTasks++;
        return;
    }
    /* (fps148) an extra task is drawn once, as it is (RT64 patch 0005); the main tasks get the rate */
    if (g_interp.on) {
        const bool aux = interpAux();
        g_app->state->setAuxiliaryWorkload(aux);
        if (!aux) interpTask();
    }
    g_app->interpreter->forceUCodeGBI(RT64::GBIUCode::F3DDKR);
    livecontrols::beforeTask(g_cfg.rdram, g_cfg.rdram_size, dl);   /* (stage 8, cam148: the orbit's matrices) */
    g_app->processDisplayLists(g_cfg.rdram, dl & 0xFFFFFF, 0, true);
    livecontrols::afterTask();   /* (cam148: put back) */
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
    /* (stage 7: --play's framerate) the game's cadence; a report every 600 retraces */
    if (liveplay::active()) {
        interpVi(*r, vi);
        if (g_interp.displayHz != 0) g_app->sharedQueueResources->setSwapChainRate(g_interp.displayHz);
        if (g_interp.on && vi >= g_interp.repVi + 600) interpReport(vi, "");
    }
    g_app->updateScreen();
    if (livecontrols::active()) livecontrols::retrace(vi);   /* (stage 8, cam148: JFG_PAD_SCRIPT) */
    pumpEvents();
    /* --play: the settings overlay (F1, Back+Start, JFG_MENU_TEST); the game waits in this retrace while it is open */
    if (liveplay::active() && !g_quit &&
        (liveplay::menuWanted() || (!g_menuTest.empty() && vi >= g_menuTestVi))) {
        const std::string test = liveplay::menuWanted() ? std::string() : g_menuTest;
        if (!test.empty()) g_menuTest.clear();
        liveplay::runMenu(test, vi);
        g_gate = true;
        g_t0.QuadPart = 0; /* the pacing starts over from the next retrace */
        g_statusVi = vi + 60;
    }
    /* (--play: the renderer's sizes once it has drawn for a while, and again after the overlay) */
    if (liveplay::active() && vi == g_statusVi) logf("live: retrace %u: renderer %s\n", vi, liveplay::status().c_str());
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

/* --play's Rumble Pak (jfg_live.h) */
JFG_EXPORT int jfg_live_can_rumble(void) {
    return g_app != nullptr && canRumble() ? 1 : 0;
}

JFG_EXPORT void jfg_live_rumble(int on) {
    g_motor = on != 0;
    if (g_motor && !g_noRumbleLogged && !canRumble()) {
        g_noRumbleLogged = true;
        logf("live: the Rumble Pak's motor runs, but no playing game controller can rumble\n");
    }
}

/* the exe's console handler (--play: the console window closed, Ctrl+C): the next retrace returns 0, as after Esc,
 * also with the settings overlay open; any thread may call it */
JFG_EXPORT void jfg_live_quit(void) {
    g_quit = true;
}

JFG_EXPORT void jfg_live_end(void) {
    logf("live: %u gfx tasks (%u not drawn: bad addresses), %u frames dumped, %u addresses of the exe's data "
         "rewritten; RT64 interrupts SP %u DP %u\n",
         g_tasks, g_badTasks, g_dumps, g_rewrites, g_spIntr, g_dpIntr);
    if (g_cfg.pace) paceReport();
    if (g_interp.on) {
        interpReport(g_vi, " (the last part)");
        logf("live: frame rate: %u game frames shown, %u tasks given a rate, %u of them cuts, %u pictures presented in "
             "all\n", g_interp.swaps, g_interp.frames, g_interp.cuts, liveplay::presents());
        logf("live: frame rate: %u extra tasks marked; RT64 drew %u auxiliary workloads, %u main ones had no frame "
             "before to match\n", g_interp.aux, unsigned(g_app->workloadQueue->auxiliaryDrawn.load()),
             unsigned(g_app->workloadQueue->mainUnmatched.load()));
    }
    if (g_motorCalls) logf("live: %u rumble changes sent to the game controller\n", g_motorCalls);
    logf("live: %u triangles named a vertex no G_VTX of their task loaded (%u lists logged)\n", g_unloadedTris,
         g_unloadedLogged);
    if (g_rec != nullptr) {
        fprintf(g_rec, "# end: retrace %u, %u controller reads\n", g_vi, g_reads);
        fclose(g_rec);
        g_rec = nullptr;
        logf("live: recording ended at retrace %u: %u reads, %u changes, %u checkpoints\n", g_vi, g_reads, g_recLines,
             g_marks);
    }
    for (SDL_GameController *p : g_pads) {
        if (g_motorLevel) SDL_GameControllerRumble(p, 0, 0, 0);
        SDL_GameControllerClose(p);
    }
    g_pads.clear();
    livecontrols::summary();   /* (stage 8, cam148) */
    if (liveplay::active()) liveplay::end();
    if (g_app != nullptr) g_app->end();
    if (g_window != nullptr) SDL_DestroyWindow(g_window);
    SDL_Quit();
    g_app = nullptr;
}
