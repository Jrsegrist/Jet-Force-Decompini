/* jfg_live.dll: --play's dual-stick controls and orbital camera (see live_controls.h; stage 8, docs/port_controls.md).
 *
 * The dual stick (padRead) changes only what controller 1 reports: N64 buttons and stick values a player could press.
 * The orbital camera (beforeTask / afterTask) changes only what RT64 draws: the game's matrices in N64 memory are
 * rewritten just for RT64's read of a task and put back before the game runs again (the game's threads are switched
 * out while a task is handed over), so the game never sees them; its camera, culling, aim and logic are its own.
 *
 * Adapted from the Blast Corps port (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same author):
 * src/live/live_orbit.cpp (orbitVi's input step: rates from the stick, the mouse drag, the recentre ease; the camera's
 * inputs taken out of the N64 bindings, buildPadConfig), src/live/orbit_math.cpp (the pitch limits) and src/live/live_input.cpp (an axis as an N64 stick value inside the dead zone). */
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

#include "imgui/imgui.h"

#include "live_controls.h"

namespace livecontrols {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;

/* N64 button bits (live_rt64.cpp's) */
enum : unsigned { N_R = 0x0010, N_CU = 0x0008, N_CD = 0x0004, N_CL = 0x0002, N_CR = 0x0001 };

/* ---- [controls] ------------------------------------------------------------------------------------------------ */
struct Settings {
    bool dualstick = false;    /* dualstick = off | on */
    int camera = 0;            /* camera = original (0) | orbital (1) */
    double recentre = 1.5;     /* camera_recentre: seconds without camera input before it eases back (0: never) */
    int speed = 100;           /* camera_speed: percent of 150 degrees a second across, 90 up and down */
    bool invert = false;       /* camera_invert: the camera's up and down the other way */
    double pivot = 150.0;      /* camera_pivot: how far ahead of the game's eye the orbit's centre is (world units) */
    int hold = SDL_CONTROLLER_BUTTON_LEFTSHOULDER;   /* orbit_hold: held, the right stick turns the camera (none: always) */
    bool mouse = true;         /* mouse: right-button drag looks (dual stick) or turns the camera */
};

bool g_active;
Settings g_set;
std::string g_file;
void (*g_log)(const char *line);
std::vector<std::string> g_changed;   /* keys changed in the overlay since it opened */

void logf(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (g_log != nullptr) g_log(buf);
    else fputs(buf, stdout);
}

std::string trimStr(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

std::string lowerStr(std::string s) {
    for (char &ch : s) ch = char(tolower((unsigned char) ch));
    return s;
}

bool parseBool(const std::string &v, bool &out) {
    const std::string l = lowerStr(v);
    if (l == "1" || l == "on" || l == "yes" || l == "true") out = true;
    else if (l == "0" || l == "off" || l == "no" || l == "false" || l.empty()) out = false;
    else return false;
    return true;
}

bool parseNum(const std::string &v, double lo, double hi, double &out) {
    char *end;
    const double d = strtod(v.c_str(), &end);
    if (v.empty() || *end != 0 || !(d >= lo && d <= hi)) return false;
    out = d;
    return true;
}

bool setKey(Settings &s, const std::string &key, const std::string &val) {
    const std::string l = lowerStr(val);
    double d;
    if (key == "dualstick") return parseBool(val, s.dualstick);
    if (key == "camera") {
        if (l.empty() || l == "original" || l == "game" || l == "off") s.camera = 0;
        else if (l == "orbital" || l == "orbit" || l == "free") s.camera = 1;
        else return false;
        return true;
    }
    if (key == "camera_recentre") {
        if (l == "never" || l == "off") {
            s.recentre = 0;
            return true;
        }
        if (!parseNum(l, 0, 60, d)) return false;
        s.recentre = d;
        return true;
    }
    if (key == "camera_speed") {
        if (!parseNum(l, 10, 400, d)) return false;
        s.speed = int(d);
        return true;
    }
    if (key == "camera_invert") return parseBool(val, s.invert);
    if (key == "camera_pivot") {
        if (!parseNum(l, 30, 600, d)) return false;
        s.pivot = d;
        return true;
    }
    if (key == "orbit_hold") {
        if (l.empty() || l == "none") {
            s.hold = -1;
            return true;
        }
        const SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(l.c_str());
        if (b == SDL_CONTROLLER_BUTTON_INVALID) return false;
        s.hold = b;
        return true;
    }
    if (key == "mouse") return parseBool(val, s.mouse);
    return false;
}

std::string valueOf(const Settings &s, const std::string &key) {
    char buf[64];
    if (key == "dualstick") return s.dualstick ? "on" : "off";
    if (key == "camera") return s.camera == 1 ? "orbital" : "original";
    if (key == "camera_recentre") {
        if (s.recentre <= 0) return "never";
        snprintf(buf, sizeof buf, "%.3g", s.recentre);
        return buf;
    }
    if (key == "camera_speed") return std::to_string(s.speed);
    if (key == "camera_invert") return s.invert ? "1" : "0";
    if (key == "camera_pivot") {
        snprintf(buf, sizeof buf, "%.4g", s.pivot);
        return buf;
    }
    if (key == "orbit_hold") {
        const char *n = s.hold >= 0 ? SDL_GameControllerGetStringForButton(SDL_GameControllerButton(s.hold)) : nullptr;
        return n != nullptr ? n : "none";
    }
    if (key == "mouse") return s.mouse ? "on" : "off";
    return "";
}

bool orbital() {
    return g_active && g_set.camera == 1;
}

bool dualstick() {
    return g_active && g_set.dualstick;
}

/* ---- JFG_PAD_SCRIPT (testing): a virtual game controller played from a file --------------------------------------
 * Lines `@RETRACE LX LY RX RY LT RT [BUTTON,...]`: the controller's axes (SDL's values: sticks -32768..32767, y down;
 * triggers 0..32767) and the buttons held (SDL names) from that retrace on.  The controller is SDL's virtual game
 * controller, so the port reads it as it reads a real one (the bindings, the dead zone, the dual-stick mapping). */
struct ScriptLine {
    unsigned vi;
    int16_t axes[SDL_CONTROLLER_AXIS_MAX];
    uint32_t buttons;
};
std::vector<ScriptLine> g_script;
SDL_Joystick *g_vjoy;
int g_scriptAt = -1;

bool scriptLoad(const std::string &path) {
    FILE *f = fopen(path.c_str(), "r");
    if (f == nullptr) return false;
    char line[512];
    while (fgets(line, sizeof line, f) != nullptr) {
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '@') continue;
        ScriptLine s = {};
        char names[256] = "";
        int v[6] = {};
        const int n = sscanf(p + 1, "%u %d %d %d %d %d %d %255s", &s.vi, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], names);
        if (n < 7) continue;
        for (int a = 0; a < 6; a++) s.axes[a] = int16_t(std::max(-32768, std::min(32767, v[a])));
        for (char *t = strtok(names, ","); n >= 8 && t != nullptr; t = strtok(nullptr, ",")) {
            const SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(t);
            if (b != SDL_CONTROLLER_BUTTON_INVALID) s.buttons |= 1u << b;
        }
        g_script.push_back(s);
    }
    fclose(f);
    return true;
}

/* ---- the orbit ------------------------------------------------------------------------------------------------ */
struct Orbit {
    double yaw = 0;            /* degrees about the world's up axis through the pivot (positive: the view turns left) */
    double tilt = 0;           /* degrees about the view's horizontal right axis (positive: the view tilts up) */
    double idle = 1e9;         /* seconds since the last camera input */
    double mouseX = 0, mouseY = 0;   /* the orbit's mouse drag since the last step (pixels) */
} g_orbit;

struct Stats {
    unsigned reads = 0, mapped = 0, aimed = 0, strafes = 0;    /* dual stick: reads, with a stick moved, aiming, strafing */
    unsigned steps = 0, engagedSteps = 0, aimRecentre = 0;      /* the orbit's steps, with its own view, eased for aiming */
    unsigned tasks = 0, narrow = 0, noCamera = 0, rewritten = 0, matrices = 0, kept = 0, bones = 0;
    double maxYaw = 0, maxTilt = 0;
} g_stats;
bool g_debug;                  /* JFG_CONTROLS_LOG=1 (testing): a line every 60 retraces */
unsigned g_vi;

/* the mouse: right-button drag (look), middle-button drag (the orbit) */
int g_drag;                    /* 0 none, 1 look (right button), 2 orbit (middle button) */
bool g_holdHeld;               /* orbit_hold was held at the last read (the right stick turns the camera) */
double g_lookX, g_lookY;       /* the look drag since the last read (pixels) */

bool engaged() {
    return std::fabs(g_orbit.yaw) > 0.05 || std::fabs(g_orbit.tilt) > 0.05;
}

double wrap180(double d) {
    d = std::fmod(d, 360.0);
    if (d <= -180.0) d += 360.0;
    if (d > 180.0) d -= 360.0;
    return d;
}

/* one step a retrace (the game's virtual time: 1/60 s); camX / camY -1..1 (right / up), aim: the game's aim button */
void orbitStep(double camX, double camY, bool aim) {
    const double dt = 1.0 / 60.0;
    const double k = g_set.speed / 100.0;
    double dyaw = -camX * 150.0 * k * dt - g_orbit.mouseX * 0.25 * k;
    double dtilt = (g_set.invert ? -1.0 : 1.0) * (camY * 90.0 * k * dt - g_orbit.mouseY * 0.2 * k);
    g_orbit.mouseX = g_orbit.mouseY = 0;
    const bool input = dyaw != 0.0 || dtilt != 0.0;
    g_orbit.yaw = wrap180(g_orbit.yaw + dyaw);
    g_orbit.tilt += dtilt;
    g_orbit.idle = input ? 0.0 : g_orbit.idle + dt;
    /* back behind the player: at once while aiming (the game aims along its own view, so that is the view drawn),
     * else after the recentre time without input */
    double tc = 0;
    if (aim && !input) tc = 0.08;
    else if (g_set.recentre > 0 && g_orbit.idle >= g_set.recentre) tc = 0.35;
    if (tc > 0 && engaged()) {
        const double e = 1.0 - std::exp(-dt / tc);
        g_orbit.yaw -= g_orbit.yaw * e;
        g_orbit.tilt -= g_orbit.tilt * e;
        if (std::fabs(g_orbit.yaw) < 0.05 && std::fabs(g_orbit.tilt) < 0.05) g_orbit.yaw = g_orbit.tilt = 0;
        if (aim) g_stats.aimRecentre++;
    }
    g_stats.steps++;
    if (engaged()) g_stats.engagedSteps++;
    g_stats.maxYaw = std::max(g_stats.maxYaw, std::fabs(g_orbit.yaw));
    g_stats.maxTilt = std::max(g_stats.maxTilt, std::fabs(g_orbit.tilt));
}

/* ---- matrices (row vectors, as the N64's and RT64's: clip = p * M) ----------------------------------------------- */
struct M4 {
    double m[4][4];
};

M4 mul(const M4 &a, const M4 &b) {
    M4 r;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            double s = 0;
            for (int k = 0; k < 4; k++) s += a.m[i][k] * b.m[k][j];
            r.m[i][j] = s;
        }
    return r;
}

M4 identity() {
    M4 r = {};
    for (int i = 0; i < 4; i++) r.m[i][i] = 1.0;
    return r;
}

bool invert(const M4 &in, M4 &out) {
    double a[4][8];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 8; j++) a[i][j] = j < 4 ? in.m[i][j] : (j - 4 == i ? 1.0 : 0.0);
    for (int c = 0; c < 4; c++) {
        int p = c;
        for (int r = c + 1; r < 4; r++)
            if (std::fabs(a[r][c]) > std::fabs(a[p][c])) p = r;
        if (std::fabs(a[p][c]) < 1e-12) return false;
        if (p != c)
            for (int j = 0; j < 8; j++) std::swap(a[p][j], a[c][j]);
        const double d = a[c][c];
        for (int j = 0; j < 8; j++) a[c][j] /= d;
        for (int r = 0; r < 4; r++) {
            if (r == c) continue;
            const double f = a[r][c];
            if (f != 0.0)
                for (int j = 0; j < 8; j++) a[r][j] -= f * a[c][j];
        }
    }
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) out.m[i][j] = a[i][j + 4];
    return true;
}

M4 translate(double x, double y, double z) {
    M4 r = identity();
    r.m[3][0] = x, r.m[3][1] = y, r.m[3][2] = z;
    return r;
}

/* a turn by `deg` about the unit axis (x, y, z), for row vectors (the column form's transpose) */
M4 rotate(double x, double y, double z, double deg) {
    const double c = std::cos(deg * kDeg), s = std::sin(deg * kDeg), t = 1.0 - c;
    M4 r = identity();
    const double col[3][3] = {{c + x * x * t, x * y * t - z * s, x * z * t + y * s},
                              {y * x * t + z * s, c + y * y * t, y * z * t - x * s},
                              {z * x * t - y * s, z * y * t + x * s, c + z * z * t}};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) r.m[i][j] = col[j][i];
    return r;
}

/* an N64 Mtx in the port's layout (F3DDKR_MTX_HALVES: the 16 integer halfwords at their N64 offsets, then the 16
 * fractions, host order), row by row */
void readMtx(const uint8_t *p, M4 &out) {
    for (int k = 0; k < 16; k++) {
        int16_t hi;
        uint16_t lo;
        memcpy(&hi, p + k * 2, 2);
        memcpy(&lo, p + 0x20 + k * 2, 2);
        out.m[k / 4][k % 4] = double(int32_t((uint32_t(uint16_t(hi)) << 16) | lo)) / 65536.0;
    }
}

void writeMtx(uint8_t *p, const M4 &in) {
    for (int k = 0; k < 16; k++) {
        const double v = std::max(-2147483648.0, std::min(2147483647.0, std::floor(in.m[k / 4][k % 4] * 65536.0 + 0.5)));
        const uint32_t w = uint32_t(int32_t(v));
        const int16_t hi = int16_t(uint16_t(w >> 16));
        const uint16_t lo = uint16_t(w & 0xFFFF);
        memcpy(p + k * 2, &hi, 2);
        memcpy(p + 0x20 + k * 2, &lo, 2);
    }
}

/* the camera of a view-times-perspective matrix (live_rt64.cpp's cameraOf): its eye and the direction it looks */
bool cameraOf(const M4 &vp, double eye[3], double fwd[3]) {
    double r[3], u[3], f[3];
    for (int i = 0; i < 3; i++) r[i] = vp.m[i][0], u[i] = vp.m[i][1], f[i] = -vp.m[i][3];
    const double a = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
    const double b = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
    const double n = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (a < 1e-6 || b < 1e-6 || n < 1e-6) return false;
    for (int i = 0; i < 3; i++) r[i] /= a, u[i] /= b, f[i] /= n;
    if (std::fabs(r[0] * u[0] + r[1] * u[1] + r[2] * u[2]) > 0.2 || std::fabs(r[0] * f[0] + r[1] * f[1] + r[2] * f[2]) > 0.2)
        return false;
    const double t0 = vp.m[3][0] / a, t1 = vp.m[3][1] / b, t2 = -vp.m[3][3] / n;
    for (int i = 0; i < 3; i++) eye[i] = -(t0 * r[i] + t1 * u[i] + t2 * f[i]), fwd[i] = -f[i];
    return true;
}

/* ---- a task's matrices (the port's display-list walk, live_rt64.cpp walkTask, reading only) --------------------- */
struct MtxRef {
    uint32_t addr;
    uint8_t params;
};

void collect(const uint8_t *rd, uint32_t size, uint32_t dl, std::vector<MtxRef> &mtx, unsigned &widest) {
    uint32_t seg[16] = {0}, stack[18], matrixDmaBase = 0;
    int sp = 0;
    unsigned n = 0;
    auto rd32 = [&](uint32_t a) {
        uint32_t v;
        memcpy(&v, rd + a, 4);
        return v;
    };
    auto res = [&](uint32_t a) { return (seg[(a >> 24) & 15] + (a & 0xFFFFFF)) & 0xFFFFFF; };
    uint32_t a = dl & 0xFFFFFF;
    struct Run {
        uint32_t at, end;
    } run = {0, 0};
    while (n++ < 100000) {
        const uint32_t at = run.end != 0 ? run.at : a;
        if (at + 8 > size) return;
        const uint32_t w0 = rd32(at), w1 = rd32(at + 4), op = w0 >> 24;
        if (run.end != 0) {
            run.at += 8;
            if (run.at >= run.end) run.end = 0;
        } else {
            a += 8;
        }
        switch (op) {
        case 0x01: {
            const uint32_t m = (matrixDmaBase + res(w1)) & 0xFFFFFE;
            if (m + 0x40 <= size) mtx.push_back({m, uint8_t(w0 >> 16)});
            break;
        }
        case 0xBF: matrixDmaBase = w0 & 0xFFFFFF; break;
        case 0xFF: widest = std::max(widest, (w0 & 0xFFF) + 1); break;
        case 0x07:
            if (run.end == 0 && ((w0 >> 16) & 0xFF) != 0) run = {res(w1) & ~7u, (res(w1) & ~7u) + ((w0 >> 16) & 0xFF) * 8};
            break;
        case 0x06:
            if (run.end != 0) break;
            if (!((w0 >> 16) & 1)) {
                if (sp >= 18) return;
                stack[sp++] = a;
            }
            a = res(w1);
            break;
        case 0xB8:
            if (run.end != 0) break;
            if (sp == 0) return;
            a = stack[--sp];
            break;
        case 0xBC:
            if ((w0 & 0xFF) == 6) seg[((w0 >> 8) & 0xFFFF) / 4 & 15] = w1 & 0xFFFFFF;
            break;
        case 0xE4: case 0xE5:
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
}

struct Saved {
    uint32_t addr;
    uint8_t bytes[0x40];
};
std::vector<Saved> g_saved;
uint8_t *g_rdram;

}  // namespace

/* ---- the interface ------------------------------------------------------------------------------------------- */
void load(const std::string &file, void (*log)(const char *line)) {
    g_active = true;
    g_file = file;
    g_log = log;
    g_set = Settings();
    FILE *f = fopen(file.c_str(), "rb");
    if (f != nullptr) {
        std::string text;
        char buf[4096];
        size_t got;
        while ((got = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, got);
        fclose(f);
        std::string section;
        size_t pos = 0;
        int lineNo = 0;
        while (pos < text.size()) {
            size_t eol = text.find('\n', pos);
            if (eol == std::string::npos) eol = text.size();
            std::string line = trimStr(text.substr(pos, eol - pos));
            pos = eol + 1;
            lineNo++;
            if (lineNo == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line = trimStr(line.substr(3));
            if (line.empty() || line[0] == ';' || line[0] == '#') continue;
            if (line[0] == '[') {
                const size_t close = line.find(']');
                section = lowerStr(trimStr(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
                continue;
            }
            if (section != "controls") continue;
            const size_t eq = line.find('=');
            if (eq == std::string::npos ||
                !setKey(g_set, lowerStr(trimStr(line.substr(0, eq))), trimStr(line.substr(eq + 1))))
                logf("live: %s line %d: \"%s\" is not understood (unknown key or bad value; the default is used)\n",
                     file.c_str(), lineNo, line.c_str());
        }
    }
    g_debug = getenv("JFG_CONTROLS_LOG") != nullptr && strcmp(getenv("JFG_CONTROLS_LOG"), "1") == 0;
    logf("live: controls: dualstick %s, camera %s (recentre %s, speed %d%%, invert %d, pivot %.0f, orbit_hold %s, "
         "mouse %s)\n", valueOf(g_set, "dualstick").c_str(), valueOf(g_set, "camera").c_str(),
         valueOf(g_set, "camera_recentre").c_str(), g_set.speed, g_set.invert ? 1 : 0, g_set.pivot,
         valueOf(g_set, "orbit_hold").c_str(), valueOf(g_set, "mouse").c_str());
}

bool active() {
    return g_active;
}

void start(SDL_Window *window) {
    (void) window;
    if (!g_active) return;
    const char *script = getenv("JFG_PAD_SCRIPT");
    if (script == nullptr || *script == 0) return;
    if (!scriptLoad(script)) {
        logf("live: JFG_PAD_SCRIPT: can't read %s\n", script);
        return;
    }
    /* (a hidden test window never has the focus: SDL drops a controller's input without it unless told not to) */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                                SDL_CONTROLLER_BUTTON_MAX, 0);
    g_vjoy = index >= 0 ? SDL_JoystickOpen(index) : nullptr;
    if (g_vjoy == nullptr) {
        logf("live: JFG_PAD_SCRIPT: no virtual controller: %s\n", SDL_GetError());
        return;
    }
    SDL_JoystickSetVirtualAxis(g_vjoy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
    SDL_JoystickSetVirtualAxis(g_vjoy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
    logf("live: JFG_PAD_SCRIPT: %u lines from %s on a virtual controller (testing)\n", unsigned(g_script.size()), script);
}

bool padInputTaken(int button, int axis) {
    if (!g_active) return false;
    const bool rightStick = axis == SDL_CONTROLLER_AXIS_RIGHTX || axis == SDL_CONTROLLER_AXIS_RIGHTY;
    if (rightStick && (dualstick() || (orbital() && (g_set.hold < 0 || g_holdHeld)))) return true;
    return button >= 0 && button == g_set.hold && orbital();
}

void padButtons(uint32_t padButtons) {
    g_holdHeld = g_set.hold >= 0 && (padButtons >> g_set.hold & 1) != 0;
}

bool event(const SDL_Event &e) {
    if (!g_active || !g_set.mouse || (!dualstick() && !orbital())) return false;
    switch (e.type) {
    case SDL_MOUSEBUTTONDOWN:
        if (e.button.button == SDL_BUTTON_RIGHT || (e.button.button == SDL_BUTTON_MIDDLE && orbital())) {
            g_drag = e.button.button == SDL_BUTTON_RIGHT ? 1 : 2;
            SDL_SetRelativeMouseMode(SDL_TRUE);
            return true;
        }
        break;
    case SDL_MOUSEBUTTONUP:
        if (g_drag != 0 && (e.button.button == SDL_BUTTON_RIGHT || e.button.button == SDL_BUTTON_MIDDLE)) {
            g_drag = 0;
            SDL_SetRelativeMouseMode(SDL_FALSE);
            return true;
        }
        break;
    case SDL_MOUSEMOTION:
        if (g_drag == 1 && dualstick()) {
            g_lookX += e.motion.xrel;
            g_lookY += e.motion.yrel;
            return true;
        }
        if (g_drag != 0 && orbital()) {
            g_orbit.mouseX += e.motion.xrel;
            g_orbit.mouseY += e.motion.yrel;
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}

void retrace(unsigned vi) {
    g_vi = vi;
    if (g_vjoy == nullptr || g_script.empty()) return;
    int at = -1;
    for (size_t i = 0; i < g_script.size() && g_script[i].vi <= vi; i++) at = int(i);
    if (at == g_scriptAt) return;
    g_scriptAt = at;
    ScriptLine s = {};
    if (at >= 0) s = g_script[size_t(at)];
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) {
        int v = s.axes[a];
        if (a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT)
            v = std::max(-32768, std::min(32767, v * 2 - 32768));   /* (a trigger: 0..32767 on SDL's full axis) */
        SDL_JoystickSetVirtualAxis(g_vjoy, a, int16_t(v));
    }
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX; b++) SDL_JoystickSetVirtualButton(g_vjoy, b, (s.buttons >> b) & 1);
    logf("live: JFG_PAD_SCRIPT: retrace %u: axes %d %d %d %d %d %d, buttons %X\n", vi, s.axes[0], s.axes[1], s.axes[2],
         s.axes[3], s.axes[4], s.axes[5], s.buttons);
}

void padRead(unsigned &buttons, int &x, int &y, uint32_t padButtons, const int16_t *axes, int deadzone, int sensitivity) {
    if (!g_active || (!dualstick() && !orbital())) return;
    auto n64 = [&](int v) {   /* live_rt64.cpp's padAxis */
        if (v > -deadzone && v < deadzone) return 0;
        return std::max(-80, std::min(80, int(double(v) * 80.0 * sensitivity / (100.0 * 32767.0))));
    };
    auto unit = [&](int v) {  /* -1..1 past the dead zone */
        const int a = std::abs(v);
        if (a < deadzone) return 0.0;
        const double t = std::min(1.0, double(a - deadzone) / std::max(1.0, 32767.0 - deadzone));
        return v < 0 ? -t : t;
    };
    int lx = n64(axes[SDL_CONTROLLER_AXIS_LEFTX]), ly = -n64(axes[SDL_CONTROLLER_AXIS_LEFTY]);
    int rx = n64(axes[SDL_CONTROLLER_AXIS_RIGHTX]), ry = -n64(axes[SDL_CONTROLLER_AXIS_RIGHTY]);
    double camX = 0, camY = 0;
    g_holdHeld = g_set.hold >= 0 && (padButtons >> g_set.hold & 1) != 0;
    if (orbital() && (g_set.hold < 0 || g_holdHeld)) {   /* the right stick turns the camera */
        camX = unit(axes[SDL_CONTROLLER_AXIS_RIGHTX]);
        camY = -unit(axes[SDL_CONTROLLER_AXIS_RIGHTY]);
        rx = ry = 0;
    }
    if (dualstick() && (g_lookX != 0 || g_lookY != 0)) {   /* the mouse's look drag: the right stick's way */
        rx = std::max(-80, std::min(80, rx + int(std::lround(g_lookX * 2.0))));
        ry = std::max(-80, std::min(80, ry - int(std::lround(g_lookY * 2.0))));
    }
    g_lookX = g_lookY = 0;
    const bool aim = (buttons & N_R) != 0;
    if (dualstick()) {
        g_stats.reads++;
        if (lx != 0 || ly != 0 || rx != 0 || ry != 0) {
            g_stats.mapped++;
            unsigned c = 0;
            if (aim) {   /* aiming: the right stick aims, the left stick moves on the C buttons */
                x = rx, y = ry;
                if (ly > 40) c |= N_CU;
                if (ly < -40) c |= N_CD;
                g_stats.aimed++;
            } else {     /* the left stick forward and back, the right stick turns */
                x = rx, y = ly;
            }
            if (lx < -40) c |= N_CL;
            if (lx > 40) c |= N_CR;
            if (c & (N_CL | N_CR)) g_stats.strafes++;
            buttons |= c;
        }
    }
    if (orbital()) orbitStep(camX, camY, aim);
    if (g_debug && g_vi % 60 == 0)
        logf("live: controls retrace %u: N64 buttons %04X stick %d %d (sticks L %d %d R %d %d%s); orbit yaw %.1f tilt %.1f%s\n",
             g_vi, buttons, x, y, lx, ly, rx, ry, aim ? ", aiming" : "", g_orbit.yaw, g_orbit.tilt,
             engaged() ? "" : " (the game's view)");
}

void beforeTask(uint8_t *rdram, uint32_t rdramSize, uint32_t dl) {
    g_saved.clear();
    if (!orbital() || !engaged()) return;
    g_stats.tasks++;
    std::vector<MtxRef> refs;
    unsigned widest = 0;
    collect(rdram, rdramSize, dl, refs, widest);
    if (widest < 300) {   /* an offscreen picture (a texture the game makes), not the frame */
        g_stats.narrow++;
        return;
    }
    /* the frame's camera: the first perspective matrix loaded into slot 0 as it is (F3DDKR) */
    M4 vp;
    double eye[3], fwd[3];
    bool found = false;
    for (const MtxRef &r : refs)
        if ((r.params & 0x83) == 0) {
            readMtx(rdram + r.addr, vp);
            if (cameraOf(vp, eye, fwd)) {
                found = true;
                break;
            }
        }
    M4 inv;
    if (!found || !invert(vp, inv)) {
        g_stats.noCamera++;
        return;
    }
    /* the orbit: the game's camera moved about a pivot ahead of its eye, tilted about the view's level right axis
     * (kept between 15 degrees below and 75 above the pivot), then turned about the up axis */
    const double pivot[3] = {eye[0] + fwd[0] * g_set.pivot, eye[1] + fwd[1] * g_set.pivot, eye[2] + fwd[2] * g_set.pivot};
    const double elev = std::asin(std::max(-1.0, std::min(1.0, -fwd[1]))) / kDeg;   /* the eye above the pivot */
    g_orbit.tilt = std::max(elev - 75.0, std::min(elev + 15.0, g_orbit.tilt));
    double rx = -fwd[2], rz = fwd[0];   /* level right = fwd x up */
    const double rl = std::sqrt(rx * rx + rz * rz);
    M4 g = translate(-pivot[0], -pivot[1], -pivot[2]);
    if (rl > 1e-6) g = mul(g, rotate(rx / rl, 0, rz / rl, g_orbit.tilt));
    g = mul(g, rotate(0, 1, 0, g_orbit.yaw));
    g = mul(g, translate(pivot[0], pivot[1], pivot[2]));
    M4 ginv;
    if (!invert(g, ginv)) return;
    const M4 t = mul(mul(inv, ginv), vp);
    /* every matrix the game made with that camera (a world placement times it: an affine matrix once the camera is
     * taken off) gets the orbit's camera; matrices RT64 multiplies by slot 0 itself (0x80: bones) follow the camera
     * there; others (2D, other views) are left as they are */
    std::set<uint32_t> bones, done;
    for (const MtxRef &r : refs)
        if (r.params & 0x80) bones.insert(r.addr);
    g_rdram = rdram;
    for (const MtxRef &r : refs) {
        if (r.params & 0x80) {
            g_stats.bones++;
            continue;
        }
        if (bones.count(r.addr) || !done.insert(r.addr).second) continue;
        M4 x;
        readMtx(rdram + r.addr, x);
        const M4 w = mul(x, inv);
        bool affine = std::fabs(w.m[3][3] - 1.0) < 0.02;
        for (int i = 0; i < 3 && affine; i++) {
            const double s = std::fabs(w.m[i][0]) + std::fabs(w.m[i][1]) + std::fabs(w.m[i][2]);
            affine = std::fabs(w.m[i][3]) <= 0.01 * s + 1e-4;
        }
        if (!affine) {
            g_stats.kept++;
            continue;
        }
        Saved s;
        s.addr = r.addr;
        memcpy(s.bytes, rdram + r.addr, sizeof s.bytes);
        g_saved.push_back(s);
        writeMtx(rdram + r.addr, mul(x, t));
        g_stats.matrices++;
    }
    g_stats.rewritten++;
}

void afterTask() {
    for (auto it = g_saved.rbegin(); it != g_saved.rend(); ++it) memcpy(g_rdram + it->addr, it->bytes, sizeof it->bytes);
    g_saved.clear();
}

void overlayItems(const std::function<void(const char *)> &help) {
    if (!g_active) return;
    auto changed = [](const char *key) {
        if (std::find(g_changed.begin(), g_changed.end(), key) == g_changed.end()) g_changed.push_back(key);
        logf("live: setting controls.%s = %s\n", key, valueOf(g_set, key).c_str());
    };
    ImGui::SeparatorText("Controls (off by default: the N64 controller's)");
    bool d = g_set.dualstick;
    if (ImGui::Checkbox("Dual-stick controls", &d)) {
        g_set.dualstick = d;
        changed("dualstick");
    }
    help("The left stick moves forward and back and steps sideways (C-left / C-right), the right stick steers (the "
         "N64 stick's left and right). Hold the aim button (R: the right shoulder) and the right stick aims while the "
         "left stick moves (the C buttons). The game gets these as N64 buttons and stick, as a player could press "
         "them. With it on, the right stick is no longer the C buttons.");
    int cam = g_set.camera;
    const char *items[] = {"Original: the game's camera (default)", "Orbital: turn it around the player"};
    if (ImGui::Combo("Camera", &cam, items, 2)) {
        g_set.camera = cam;
        changed("camera");
    }
    help("Orbital: with the left shoulder held (jfg.ini's orbit_hold) the right stick turns the view around the "
         "player; so does the mouse with its middle button held (the right button too without dual-stick controls). "
         "Only the picture changes: the game still aims, moves and decides what to draw with its own camera, so "
         "aiming brings the view back behind the player, and things the game's camera cannot see may be missing.");
    ImGui::BeginDisabled(g_set.camera != 1);
    float rec = float(g_set.recentre);
    if (ImGui::SliderFloat("Camera recentres after",&rec, 0.0f, 5.0f, rec <= 0.0f ? "never" : "%.1f s")) {
        g_set.recentre = rec < 0.05f ? 0.0 : double(rec);
        changed("camera_recentre");
    }
    ImGui::EndDisabled();
}

bool testSet(const std::string &key, const std::string &value) {
    if (!g_active || !setKey(g_set, key, value)) return false;
    if (std::find(g_changed.begin(), g_changed.end(), key) == g_changed.end()) g_changed.push_back(key);
    logf("live: setting controls.%s = %s\n", key.c_str(), valueOf(g_set, key).c_str());
    return true;
}

std::vector<std::pair<std::string, std::string>> takeChanged() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const std::string &k : g_changed) out.push_back({k, valueOf(g_set, k)});
    g_changed.clear();
    return out;
}

void summary() {
    if (!g_active) return;
    if (g_vjoy != nullptr) {
        SDL_JoystickClose(g_vjoy);
        g_vjoy = nullptr;
    }
    if (g_stats.reads != 0)
        logf("live: dual stick: %u controller reads, %u with a stick moved (%u aiming, %u stepping sideways)\n",
             g_stats.reads, g_stats.mapped, g_stats.aimed, g_stats.strafes);
    if (g_stats.steps != 0)
        logf("live: orbital camera: %u steps, %u with its own view (largest turn %.1f, tilt %.1f degrees; %u eased back "
             "for aiming); %u tasks drawn with it (%u offscreen pictures and %u without a camera left alone), %u "
             "matrices given its view, %u left as they were, %u bone matrices that follow slot 0\n",
             g_stats.steps, g_stats.engagedSteps, g_stats.maxYaw, g_stats.maxTilt, g_stats.aimRecentre,
             g_stats.rewritten, g_stats.narrow, g_stats.noCamera, g_stats.matrices, g_stats.kept, g_stats.bones);
}

}  // namespace livecontrols
