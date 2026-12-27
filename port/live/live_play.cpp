/* jfg_live.dll: --play's video settings and the settings overlay (see live_play.h; stage 6, docs/port.md).
 *
 * The overlay: RT64's Inspector sets Dear ImGui (bundled with RT64, MIT) up for the device and swap chain RT64 made;
 * the overlay builds an ImGui frame on the game's thread (menuFrame) and RT64's present thread draws it over the
 * picture from the draw hook (drawHook).  None of it exists until it is first opened, and nothing is drawn while it
 * is closed.  While it is open the game waits inside the retrace (runMenu), and RT64's own pause shows the last
 * frame again at every present, so a changed video setting shows at once. */
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <SDL.h>

#include "gui/rt64_inspector.h"
#include "hle/rt64_application.h"
#include "hle/rt64_state.h"
#include "render/rt64_render_target.h"
#include "render/rt64_shader_library.h"
#include "rhi/rt64_render_hooks.h"
#include "imgui/imgui.h"

#include "live_play.h"
#include "live_controls.h"   /* (stage 8, cam148) the overlay's "Controls" entries */

/* the ImGui back ends' per-frame calls (in RT64's library; their headers need the Vulkan loader's) */
IMGUI_IMPL_API void ImGui_ImplSDL2_NewFrame();
IMGUI_IMPL_API void ImGui_ImplDX12_NewFrame();
IMGUI_IMPL_API void ImGui_ImplVulkan_NewFrame();

namespace liveplay {

namespace {

using U = RT64::UserConfiguration;

bool g_active;
Video g_video;
std::string g_file;
void (*g_log)(const char *line);
Env g_env;
U g_defaults;                          /* RT64's configuration before any setting (what runs without --play) */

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

bool readText(const std::string &path, std::string &text) {
    FILE *f = fopen(path.c_str(), "rb");
    if (f == nullptr) return false;
    char buf[4096];
    size_t n;
    text.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) text.append(buf, n);
    fclose(f);
    return true;
}

/* ---- the values ---------------------------------------------------------------------------------------------- */
bool parseBool(const std::string &v, bool &out) {
    const std::string l = lowerStr(v);
    if (l == "1" || l == "yes" || l == "on" || l == "true") out = true;
    else if (l == "0" || l == "no" || l == "off" || l == "false" || l.empty()) out = false;
    else return false;
    return true;
}

bool parseAspect(const std::string &v, double &out) {
    const std::string l = lowerStr(v);
    if (l.empty() || l == "4:3" || l == "original" || l == "n64") {
        out = 0;
        return true;
    }
    if (l == "window" || l == "expand") {
        out = -1;
        return true;
    }
    double a = 0, b = 1;
    char colon = 0;
    const int n = sscanf(l.c_str(), "%lf%c%lf", &a, &colon, &b);
    if (n == 3 && colon == ':' && b > 0) a /= b;
    else if (n != 1) return false;
    if (a < 4.0 / 3.0 - 1e-6 || a > 4.0) return false;
    out = std::fabs(a - 4.0 / 3.0) < 1e-6 ? 0 : a;
    return true;
}

std::string aspectName(double a) {
    if (a == 0) return "4:3";
    if (a < 0) return "window";
    static const struct { double r; const char *name; } kNamed[] = {
        {16.0 / 9.0, "16:9"}, {16.0 / 10.0, "16:10"}, {21.0 / 9.0, "21:9"}, {32.0 / 9.0, "32:9"}};
    for (const auto &k : kNamed)
        if (std::fabs(a - k.r) < 1e-6) return k.name;
    char buf[32];
    snprintf(buf, sizeof buf, "%.4g", a);
    return buf;
}

/* "key = value" of [video]: false when not understood (the value is left as it was) */
bool setKey(Video &v, const std::string &key, const std::string &val) {
    const std::string l = lowerStr(val);
    char *end;
    if (key == "fullscreen") return parseBool(val, v.fullscreen);
    if (key == "window") {
        if (l.empty()) {
            v.windowW = v.windowH = 0;
            return true;
        }
        int w = 0, h = 0;
        char x = 0;
        if (sscanf(l.c_str(), "%d%c%d", &w, &x, &h) != 3 || x != 'x' || w < 320 || h < 240 || w > 7680 || h > 4320)
            return false;
        v.windowW = w, v.windowH = h;
        return true;
    }
    if (key == "scale") {
        const long n = strtol(val.c_str(), &end, 10);
        if (val.empty() || *end != 0 || n < 1 || n > 12) return false;
        v.scale = unsigned(n);
        return true;
    }
    if (key == "resolution") {
        if (l.empty() || l == "window" || l == "auto" || l == "0") v.resolution = 0;
        else if (l == "n64" || l == "original" || l == "1") v.resolution = 1;
        else if (l == "4k") v.resolution = 9;
        else {
            const long n = strtol(l.c_str(), &end, 10);
            if (*end != 0 || n < 2 || n > 9) return false;
            v.resolution = int(n);
        }
        return true;
    }
    if (key == "aspect") return parseAspect(val, v.aspect);
    if (key == "msaa") {
        if (l.empty() || l == "off" || l == "0" || l == "1") v.msaa = 0;
        else if (l == "2" || l == "4" || l == "8") v.msaa = atoi(l.c_str());
        else return false;
        return true;
    }
    if (key == "filtering") {
        if (l.empty() || l == "aa" || l == "default") v.filtering = 0;
        else if (l == "linear" || l == "bilinear") v.filtering = 1;
        else if (l == "nearest") v.filtering = 2;
        else return false;
        return true;
    }
    if (key == "textures") {
        if (l.empty() || l == "n64" || l == "3point" || l == "three-point") v.textures = 0;
        else if (l == "bilinear" || l == "linear") v.textures = 1;
        else return false;
        return true;
    }
    if (key == "api") {
        if (l == "vulkan") v.vulkan = true;
        else if (l == "d3d12" || l.empty()) v.vulkan = false;
        else return false;
        return true;
    }
    if (key == "framerate") {
        if (l.empty() || l == "original" || l == "n64" || l == "off" || l == "0") v.framerate = 0;
        else if (l == "display" || l == "max" || l == "monitor") v.framerate = -1;
        else {
            const long n = strtol(l.c_str(), &end, 10);
            if (*end != 0 || n < 30 || n > 1000) return false;
            v.framerate = int(n);
        }
        return true;
    }
    return false;
}

std::string valueOf(const Video &v, const std::string &key) {
    char buf[64];
    if (key == "fullscreen") return v.fullscreen ? "1" : "0";
    if (key == "window") {
        if (v.windowW == 0) return "";
        snprintf(buf, sizeof buf, "%dx%d", v.windowW, v.windowH);
        return buf;
    }
    if (key == "scale") return std::to_string(v.scale);
    if (key == "resolution") return v.resolution == 0 ? "window" : v.resolution == 1 ? "n64" : std::to_string(v.resolution);
    if (key == "aspect") return aspectName(v.aspect);
    if (key == "msaa") return std::to_string(v.msaa);
    if (key == "filtering") return v.filtering == 1 ? "linear" : v.filtering == 2 ? "nearest" : "aa";
    if (key == "textures") return v.textures == 1 ? "bilinear" : "n64";
    if (key == "api") return v.vulkan ? "vulkan" : "d3d12";
    if (key == "framerate") return v.framerate == 0 ? "original" : v.framerate < 0 ? "display" : std::to_string(v.framerate);
    return "";
}

/* ---- the settings file: the changed keys rewritten, everything else kept (Blast Corps' live_setup.cpp) ---------- */
/* (stage 8, cam148: the section is a parameter, [controls] too) */
std::string rewriteText(const std::string &text, const std::vector<std::pair<std::string, std::string>> &values,
                        const std::string &sectionName = "video") {
    std::vector<bool> done(values.size(), false);
    std::string out, section;
    bool inVideo = false, sawVideo = false;
    auto flush = [&]() {
        for (size_t i = 0; i < values.size(); i++)
            if (!done[i]) {
                out += values[i].first + " = " + values[i].second + "\r\n";
                done[i] = true;
            }
    };
    size_t pos = 0;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        std::string raw = text.substr(pos, eol == std::string::npos ? std::string::npos : eol + 1 - pos);
        pos = eol == std::string::npos ? text.size() : eol + 1;
        std::string line = trimStr(raw);
        if (!line.empty() && line[0] == '[') {
            if (inVideo) {   /* the missing keys after the section's last line, before the blank lines that end it */
                const size_t last = out.find_last_not_of(" \t\r\n");
                size_t cut = last == std::string::npos ? 0 : out.find('\n', last);
                cut = cut == std::string::npos ? out.size() : cut + 1;
                const std::string blank = out.substr(cut);
                out.resize(cut);
                flush();
                out += blank;
            }
            const size_t close = line.find(']');
            section = lowerStr(trimStr(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
            inVideo = section == sectionName;
            sawVideo |= inVideo;
        } else if (inVideo && !line.empty() && line[0] != ';' && line[0] != '#') {
            const size_t eq = line.find('=');
            if (eq != std::string::npos) {
                const std::string key = trimStr(line.substr(0, eq)), lkey = lowerStr(key);
                bool replaced = false;
                for (size_t i = 0; i < values.size() && !replaced; i++)
                    if (!done[i] && values[i].first == lkey) {
                        out += key + " = " + values[i].second + "\r\n";
                        done[i] = replaced = true;
                    }
                if (replaced) continue;
            }
        }
        out += raw;
    }
    if (inVideo) {
        if (!out.empty() && out.back() != '\n') out += "\r\n";
        flush();
    }
    if (!sawVideo) {
        out += std::string(out.empty() || out.back() == '\n' ? "" : "\r\n") + "\r\n[" + sectionName + "]\r\n";
        flush();
    }
    return out;
}

bool saveSection(const std::string &section, const std::vector<std::pair<std::string, std::string>> &values) {
    std::string text;
    readText(g_file, text);
    const std::string out = rewriteText(text, values, section);
    if (out == text) return true;
    const std::string tmp = g_file + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (f == nullptr || fwrite(out.data(), 1, out.size(), f) != out.size() || fclose(f) != 0) return false;
    return MoveFileExA(tmp.c_str(), g_file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool saveKeys(const std::vector<std::string> &keys) {
    std::vector<std::pair<std::string, std::string>> values;
    for (const std::string &k : keys) values.push_back({k, valueOf(g_video, k)});
    return saveSection("video", values);
}

/* ---- the renderer -------------------------------------------------------------------------------------------- */
/* the video settings as RT64's user configuration; a setting at its default keeps RT64's own value (g_defaults: the
 * configuration every run without --play has), so with every setting at its default nothing changes */
void toRT64(U &u) {
    const U &d = g_defaults;
    u.resolution = d.resolution;
    u.resolutionMultiplier = d.resolutionMultiplier;
    if (g_video.resolution == 1) {
        u.resolution = U::Resolution::Original;
    } else if (g_video.resolution >= 2) {
        u.resolution = U::Resolution::Manual;
        u.resolutionMultiplier = double(g_video.resolution);
    }
    u.antialiasing = g_video.msaa == 8 ? U::Antialiasing::MSAA8X : g_video.msaa == 4 ? U::Antialiasing::MSAA4X
                     : g_video.msaa == 2 ? U::Antialiasing::MSAA2X : d.antialiasing;
    u.filtering = g_video.filtering == 1 ? U::Filtering::Linear : g_video.filtering == 2 ? U::Filtering::Nearest
                                                                                        : d.filtering;
    u.threePointFiltering = g_video.textures == 1 ? false : d.threePointFiltering;
    /* widescreen: RT64 widens the viewport of every projection that covers the whole width and narrows its x scale
     * to match (nothing is stretched); 2D rectangles (the HUD, the menus' text) keep their 4:3 shape, centred */
    u.aspectRatio = d.aspectRatio;
    u.aspectTarget = d.aspectTarget;
    if (g_video.aspect < 0) {
        u.aspectRatio = U::AspectRatio::Expand;
    } else if (g_video.aspect > 0) {
        u.aspectRatio = U::AspectRatio::Manual;
        u.aspectTarget = g_video.aspect;
    }
    /* frame rate (stage 7): RT64 draws in-between pictures when its target is above the game's own rate (which
     * live_rt64.cpp gives it for every task); Manual is capped at the display's refresh rate by RT64 */
    u.refreshRate = d.refreshRate;
    u.refreshRateTarget = d.refreshRateTarget;
    if (g_video.framerate < 0) {
        u.refreshRate = U::RefreshRate::Display;
    } else if (g_video.framerate > 0) {
        u.refreshRate = U::RefreshRate::Manual;
        u.refreshRateTarget = g_video.framerate;
    }
}

bool isDefault(const Video &v) {
    return v.resolution == 0 && v.aspect == 0 && v.msaa == 0 && v.filtering == 0 && v.textures == 0 &&
           v.framerate == 0;
}

void setFullscreen(bool on) {
    if (g_env.hidden) {
        logf("live: fullscreen %s not applied: the window is hidden (JFG_WINDOW=hidden)\n", on ? "on" : "off");
        return;
    }
    if (SDL_SetWindowFullscreen(g_env.window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
        logf("live: fullscreen switch failed: %s\n", SDL_GetError());
        return;
    }
    int pw, ph;
    SDL_GetWindowSizeInPixels(g_env.window, &pw, &ph);
    logf("live: %s (%dx%d pixels)\n", on ? "fullscreen" : "windowed", pw, ph);
}

bool isFullscreen() {
    return g_env.window != nullptr && (SDL_GetWindowFlags(g_env.window) & SDL_WINDOW_FULLSCREEN) != 0;
}

std::string rendererStatus() {
    char buf[256];
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(g_env.window, &pw, &ph);
    float sx = 1, sy = 1;
    if (g_env.app != nullptr && g_env.app->sharedQueueResources) {
        std::scoped_lock<std::mutex> lock(g_env.app->sharedQueueResources->configurationMutex);
        sx = g_env.app->sharedQueueResources->resolutionScale.x;
        sy = g_env.app->sharedQueueResources->resolutionScale.y;
    }
    snprintf(buf, sizeof buf, "%s, window %dx%d%s, drawn at %.0fx%.0f, MSAA %ux",
             g_env.app != nullptr && g_env.app->chosenGraphicsAPI == U::GraphicsAPI::Vulkan ? "Vulkan" : "Direct3D 12",
             pw, ph, isFullscreen() ? " (fullscreen)" : "", 320.0f * sx, 240.0f * sy,
             g_env.app != nullptr ? g_env.app->userConfig.msaaSampleCount() : 1u);
    return buf;
}

bool g_open;                           /* the overlay is open */
bool g_discardOnClose;                 /* RT64's render targets to be dropped when it closes (see apply) */

/* a setting changed in the overlay: applied now where RT64 and the window allow it */
void apply(const std::string &key) {
    RT64::Application *app = g_env.app;
    if (key == "fullscreen") {
        if (g_video.fullscreen != isFullscreen()) setFullscreen(g_video.fullscreen);
        SDL_ShowCursor(SDL_ENABLE);
    } else if (key == "scale") {
        if (!isFullscreen() && g_video.windowW == 0)
            SDL_SetWindowSize(g_env.window, int(320 * g_video.scale), int(240 * g_video.scale));
    } else if (key == "resolution" || key == "aspect" || key == "msaa" || key == "filtering" || key == "textures" ||
               key == "framerate") {
        const uint32_t before = app->userConfig.msaaSampleCount();
        toRT64(app->userConfig);
        app->userConfig.validate();
        /* a new sample count: RT64 rebuilds its targets and shaders (as its own inspector does) */
        if (app->userConfig.msaaSampleCount() != before) app->updateMultisampling();
        /* A new resolution or aspect ratio makes RT64 drop its render targets.  While the overlay is open RT64's pause
         * draws only the game's last task again, and in much of the game that is a small offscreen picture drawn after
         * the frame (a 64-pixel-wide texture), so the frame's own target stayed empty: the picture behind the overlay
         * was black until it closed.  The targets are dropped when it closes instead; until then the picture behind
         * it is the one already drawn. */
        const bool discard = key == "resolution" || key == "aspect";
        if (discard && g_open) g_discardOnClose = true;
        app->updateUserConfig(discard && !g_open);
        if (key == "msaa" && g_video.msaa > 1 && app->userConfig.msaaSampleCount() < 2)
            logf("live: %dx MSAA is not supported by this graphics card (RT64 needs programmable sample positions)\n",
                 g_video.msaa);
    }
    /* api: the next start */
    logf("live: setting video.%s = %s\n", key.c_str(), valueOf(g_video, key).c_str());
}

/* ---- the overlay --------------------------------------------------------------------------------------------- */
std::unique_ptr<RT64::Inspector> g_inspector;
std::atomic<bool> g_visible{false};    /* the present thread draws the overlay */
bool g_wanted, g_padUsed;
std::vector<std::string> g_dirty;      /* changed since it opened (saved when it closes) */
std::string g_saveNote;
float g_fontPx = 16.0f;
uint32_t g_padHeld;                    /* controller buttons not heard until let go (those that opened it) */
uint32_t g_padLast;

void markChanged(const std::string &key) {
    if (std::find(g_dirty.begin(), g_dirty.end(), key) == g_dirty.end()) g_dirty.push_back(key);
    apply(key);
}

std::atomic<unsigned> g_presents{0};  /* pictures presented (RT64 calls the draw hook once for each) */

void drawHook(plume::RenderCommandList *list, plume::RenderFramebuffer *) {
    g_presents++;
    if (g_visible && g_inspector) g_inspector->draw(list);
}

void deinitHook() {
    g_visible = false;
    g_inspector.reset();
}

bool ensureInspector() {
    if (g_inspector) return true;
    RT64::Application *app = g_env.app;
    if (app == nullptr || !app->device || !app->swapChain) return false;
    g_inspector = std::make_unique<RT64::Inspector>(app->device.get(), app->swapChain.get(), app->chosenGraphicsAPI,
                                                    g_env.window);
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(g_env.window, &pw, &ph);
    g_fontPx = std::max(15.0f, std::min(40.0f, float(ph) / 720.0f * 22.0f));
    ImFontConfig fc;
    fc.OversampleH = 2;
    bool font = false;
    char windir[MAX_PATH];
    if (GetWindowsDirectoryA(windir, MAX_PATH) != 0) {
        const std::string ttf = std::string(windir) + "\\Fonts\\segoeui.ttf";
        if (GetFileAttributesA(ttf.c_str()) != INVALID_FILE_ATTRIBUTES)
            font = io.Fonts->AddFontFromFileTTF(ttf.c_str(), g_fontPx, &fc) != nullptr;
    }
    if (!font) {
        fc.SizePixels = g_fontPx;
        io.Fonts->AddFontDefault(&fc);
    }
    ImGuiStyle &st = ImGui::GetStyle();
    st.WindowRounding = 6.0f;
    st.FrameRounding = 4.0f;
    st.ScaleAllSizes(g_fontPx / 15.0f);
    logf("live: settings overlay ready (font %.0f px)\n", g_fontPx);
    return true;
}

bool combo(const char *label, int *value, const std::vector<std::string> &items) {
    bool changed = false;
    const char *preview = (*value >= 0 && *value < int(items.size())) ? items[*value].c_str() : "?";
    if (ImGui::BeginCombo(label, preview)) {
        for (int i = 0; i < int(items.size()); i++) {
            const bool sel = i == *value;
            ImGui::PushID(i);
            if (ImGui::Selectable(items[i].c_str(), sel)) {
                changed = *value != i;
                *value = i;
            }
            ImGui::PopID();
            if (sel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    return changed;
}

void help(const char *text) {
    ImGui::SameLine();
    ImGui::TextDisabled("(?)");
    const bool show = ImGui::IsItemHovered() || (g_padUsed && ImGui::IsKeyDown(ImGuiKey_GamepadFaceUp));
    if (show && ImGui::BeginTooltip()) {
        ImGui::PushTextWrapPos(g_fontPx * 30.0f);
        ImGui::TextUnformatted(text);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

unsigned msaaSupported() {
    RT64::Application *app = g_env.app;
    if (app == nullptr || !app->device || !app->device->getCapabilities().sampleLocations) return 1;
    const bool hdr = app->shaderLibrary->usesHDR;
    return unsigned(app->device->getSampleCountsSupported(RT64::RenderTarget::colorBufferFormat(hdr)) &
                    app->device->getSampleCountsSupported(RT64::RenderTarget::depthBufferFormat()));
}

void build() {
    Video &v = g_video;
    ImGuiIO &io = ImGui::GetIO();
    const ImVec2 size(std::min(io.DisplaySize.x * 0.92f, g_fontPx * 40.0f), std::min(io.DisplaySize.y * 0.92f, g_fontPx * 34.0f));   /* (29 -> 34, cam148: controls) */
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.92f);
    if (ImGui::Begin("Jet Force Gemini settings", nullptr,
                     ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                         ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::SeparatorText("Window");
        bool b = isFullscreen();
        if (ImGui::Checkbox("Fullscreen (F11, Alt+Enter)", &b)) {
            v.fullscreen = b;
            markChanged("fullscreen");
        }
        ImGui::BeginDisabled(isFullscreen() || v.windowW != 0);
        int scale = int(v.scale);
        if (ImGui::SliderInt("Window size", &scale, 1, 8, "320x240 x %d")) {
            v.scale = unsigned(scale);
            markChanged("scale");
        }
        ImGui::EndDisabled();
        if (v.windowW != 0) help("jfg.ini sets the window's size (window = ...); empty it there to use this.");
        ImGui::SeparatorText("Picture (all off by default: the N64's picture)");
        {
            std::vector<std::string> items = {"From the window size (default)", "N64 (320x240)"};
            for (int i = 2; i <= 9; i++)
                items.push_back(std::to_string(i) + "x (" + std::to_string(320 * i) + "x" + std::to_string(240 * i) +
                                (i == 9 ? ", 4K" : "") + ")");
            int r = v.resolution;
            if (combo("Internal resolution", &r, items)) {
                v.resolution = r;
                markChanged("resolution");
            }
            help("How sharp the 3D world is drawn. \"From the window size\" draws at the whole multiple of 240 lines "
                 "that covers the window. 9x draws 2160 lines (4K); a picture larger than the window is scaled down to "
                 "it, which smooths its edges. Higher values need a faster graphics card.");
        }
        {
            static const double ratios[] = {0, 16.0 / 9.0, 16.0 / 10.0, 21.0 / 9.0, -1};
            std::vector<std::string> items = {"N64 4:3 (default)", "16:9", "16:10", "21:9", "As wide as the window"};
            int sel = -1;
            for (int i = 0; i < 5; i++)
                if (std::fabs(v.aspect - ratios[i]) < 1e-6) sel = i;
            if (sel < 0) {
                items.push_back("Custom (" + aspectName(v.aspect) + ")");
                sel = 5;
            }
            if (combo("Aspect ratio", &sel, items) && sel < 5) {
                v.aspect = ratios[sel];
                markChanged("aspect");
            }
            help("Widescreen: the 3D view gets wider (more of the level at the sides, nothing stretched); the HUD, "
                 "the menus and other 2D pictures keep their 4:3 shape in the middle. The game itself still decides "
                 "what to draw for a 4:3 view, so things at the far sides can appear late.");
        }
        {
            const unsigned ok = msaaSupported();
            static const int counts[] = {0, 2, 4, 8};
            std::vector<std::string> items;
            std::vector<int> map;
            for (int n : counts)
                if (n == 0 || (ok & unsigned(n)) != 0) {
                    items.push_back(n == 0 ? "Off (default)" : std::to_string(n) + "x MSAA");
                    map.push_back(n);
                }
            int sel = 0;
            for (int i = 0; i < int(map.size()); i++)
                if (map[i] == v.msaa) sel = i;
            ImGui::BeginDisabled(map.size() < 2);
            if (combo("Anti-aliasing", &sel, items)) {
                v.msaa = map[sel];
                markChanged("msaa");
            }
            ImGui::EndDisabled();
            help(map.size() < 2 ? "This graphics card (or its driver) has no programmable sample positions, which RT64 "
                                  "needs for MSAA."
                                : "Smooths the edges of 3D shapes (multisample anti-aliasing); each step costs "
                                  "graphics time.");
        }
        {
            int f = v.filtering;
            if (combo("Picture scaling", &f, {"Anti-aliased pixel scaling (default)", "Bilinear (smooth)", "Nearest (sharp pixels)"})) {
                v.filtering = f;
                markChanged("filtering");
            }
            help("How the finished picture is scaled to the window.");
            int t = v.textures;
            if (combo("Texture filtering", &t, {"N64 three-point (default)", "Bilinear"})) {
                v.textures = t;
                markChanged("textures");
            }
            help("The N64 smooths textures with a three-point filter; bilinear is the PC's usual four-point filter.");
        }
        {
            static const int rates[] = {0, 60, 120, -1};
            std::vector<std::string> items = {"Original: the game's own frames (default)", "60 frames a second",
                                              "120 frames a second", "The display's refresh rate"};
            int sel = -1;
            for (int i = 0; i < 4; i++)
                if (v.framerate == rates[i]) sel = i;
            if (sel < 0) {
                items.push_back("Custom (" + std::to_string(v.framerate) + " a second)");
                sel = 4;
            }
            if (combo("Frame rate", &sel, items) && sel < 4) {
                v.framerate = rates[sel];
                markChanged("framerate");
            }
            help("Smoother motion: the renderer draws in-between pictures that blend each game frame into the next "
                 "(the camera and the objects it can follow). The game itself still runs at its own speed, so it "
                 "plays exactly the same. Never more than the display's refresh rate. A camera cut or a teleport can "
                 "smear for one frame.");
        }
        livecontrols::overlayItems([](const char *t) { help(t); });   /* (stage 8, cam148) */
        ImGui::SeparatorText("Graphics card");
        int api = v.vulkan ? 1 : 0;
        if (combo("Graphics API", &api, {"Direct3D 12 (default)", "Vulkan"})) {
            v.vulkan = api == 1;
            markChanged("api");
        }
        const bool running = g_env.app != nullptr && (g_env.app->chosenGraphicsAPI == U::GraphicsAPI::Vulkan) != v.vulkan;
        if (running) ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "The graphics API changes after a restart.");
        ImGui::Separator();
        ImGui::TextDisabled("%s", rendererStatus().c_str());
        if (!g_saveNote.empty()) ImGui::TextDisabled("%s", g_saveNote.c_str());
        else ImGui::TextDisabled("Changes apply now and are saved to jfg.ini when this closes. The game is paused.");
        ImGui::TextDisabled("Keyboard: arrows, Space, Esc or F1 closes.  Controller: D-pad, A, B closes.");
        if (ImGui::Button("Back to the game")) g_open = false;
        ImGui::SameLine();
        if (ImGui::Button("Quit the game")) {
            g_open = false;
            if (g_env.quit) g_env.quit();
        }
    }
    ImGui::End();
}

/* the playing controllers as ImGui's gamepad keys (the overlay's own, so ImGui's back end never needs to have opened
 * them); false: B closed the overlay */
bool feedPad() {
    uint32_t b = 0;
    int16_t axes[SDL_CONTROLLER_AXIS_MAX] = {};
    if (g_env.padState) g_env.padState(b, axes);
    auto bit = [](int button) { return 1u << button; };
    if (axes[SDL_CONTROLLER_AXIS_LEFTX] < -16000) b |= bit(SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    if (axes[SDL_CONTROLLER_AXIS_LEFTX] > 16000) b |= bit(SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    if (axes[SDL_CONTROLLER_AXIS_LEFTY] < -16000) b |= bit(SDL_CONTROLLER_BUTTON_DPAD_UP);
    if (axes[SDL_CONTROLLER_AXIS_LEFTY] > 16000) b |= bit(SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    g_padHeld &= b;
    b &= ~g_padHeld;
    const uint32_t pressed = b & ~g_padLast;
    g_padLast = b;
    if (b != 0) g_padUsed = true;
    const bool inside = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId) || ImGui::IsAnyItemActive();
    if (!inside && (pressed & bit(SDL_CONTROLLER_BUTTON_B))) return false;
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
    io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    static const struct {
        ImGuiKey key;
        int button;
    } kPadKeys[] = {{ImGuiKey_GamepadFaceRight, SDL_CONTROLLER_BUTTON_B}, {ImGuiKey_GamepadFaceDown, SDL_CONTROLLER_BUTTON_A},
                    {ImGuiKey_GamepadFaceUp, SDL_CONTROLLER_BUTTON_Y},
                    {ImGuiKey_GamepadDpadLeft, SDL_CONTROLLER_BUTTON_DPAD_LEFT},
                    {ImGuiKey_GamepadDpadRight, SDL_CONTROLLER_BUTTON_DPAD_RIGHT},
                    {ImGuiKey_GamepadDpadUp, SDL_CONTROLLER_BUTTON_DPAD_UP},
                    {ImGuiKey_GamepadDpadDown, SDL_CONTROLLER_BUTTON_DPAD_DOWN}};
    for (const auto &k : kPadKeys) io.AddKeyEvent(k.key, (b >> k.button) & 1);
    return true;
}

/* one frame of the overlay, in the swap chain's pixels (the DLL is DPI aware and SDL's window sizes are desktop
 * points; the D3D12 back end draws in DisplaySize units) */
void menuFrame() {
    std::lock_guard<std::mutex> lock(g_inspector->frameMutex);
    ImGuiIO &io = ImGui::GetIO();
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
    ImGui_ImplSDL2_NewFrame();
    if (g_inspector->graphicsAPI == U::GraphicsAPI::Vulkan) ImGui_ImplVulkan_NewFrame();
    else ImGui_ImplDX12_NewFrame();
    int ww = 0, wh = 0, pw = 0, ph = 0;
    SDL_GetWindowSize(g_env.window, &ww, &wh);
    SDL_GetWindowSizeInPixels(g_env.window, &pw, &ph);
    if (pw > 0 && ph > 0 && ww > 0 && wh > 0) {
        io.DisplaySize = ImVec2(float(pw), float(ph));
        io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
        int mx, my;
        if (SDL_GetMouseFocus() == g_env.window) {
            SDL_GetMouseState(&mx, &my);
            io.AddMousePosEvent(float(mx) * pw / ww, float(my) * ph / wh);
        }
    }
    if (!feedPad()) g_open = false;
    ImGui::NewFrame();
    build();
    ImGui::Render();
    g_visible = true;
}

/* the overlay's events: true when it closes it */
bool menuEvent(SDL_Event &e) {
    if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        const SDL_Scancode sc = e.key.keysym.scancode;
        if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_F1) return true;
        if (sc == SDL_SCANCODE_F11 || (sc == SDL_SCANCODE_RETURN && (e.key.keysym.mod & KMOD_ALT) != 0)) {
            g_video.fullscreen = !isFullscreen();
            markChanged("fullscreen");
            return false;
        }
    }
    if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) {
        int ww = 0, wh = 0, pw = 0, ph = 0;
        SDL_GetWindowSize(g_env.window, &ww, &wh);
        SDL_GetWindowSizeInPixels(g_env.window, &pw, &ph);
        if (ww > 0 && wh > 0) ImGui::GetIO().AddMousePosEvent(float(e.button.x) * pw / ww, float(e.button.y) * ph / wh);
        g_padUsed = false;
    }
    if (e.type != SDL_MOUSEMOTION) g_inspector->handleSdlEvent(&e);
    return false;
}

/* the controller's Back+Start, held together */
uint32_t padButtons() {
    uint32_t b = 0;
    int16_t axes[SDL_CONTROLLER_AXIS_MAX] = {};
    if (g_env.padState) g_env.padState(b, axes);
    return b;
}

bool comboHeld() {
    const uint32_t want = (1u << SDL_CONTROLLER_BUTTON_BACK) | (1u << SDL_CONTROLLER_BUTTON_START);
    return (padButtons() & want) == want;
}

}  // namespace

void load(const std::string &file, unsigned scale, bool vulkan, void (*log)(const char *line)) {
    g_active = true;
    g_file = file;
    g_log = log;
    g_video = Video();
    g_video.scale = scale;
    g_video.vulkan = vulkan;
    std::string text;
    if (!readText(file, text)) {
        logf("live: no settings file %s: the default video settings\n", file.c_str());
        return;
    }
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
            const size_t close = line.find(']');
            section = lowerStr(trimStr(line.substr(1, close == std::string::npos ? std::string::npos : close - 1)));
            continue;
        }
        if (section != "video") continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = lowerStr(trimStr(line.substr(0, eq))), val = trimStr(line.substr(eq + 1));
        if (key == "api" || key == "scale") continue;   /* (the exe's: it reported them) */
        if (!setKey(g_video, key, val))
            logf("live: %s line %d: \"%s\" is not understood (unknown key or bad value; the default is used)\n",
                 file.c_str(), lineNo, line.c_str());
    }
    logf("live: video settings from %s: fullscreen %d, window %s, resolution %s, aspect %s, msaa %d, filtering %s, "
         "textures %s, framerate %s\n", file.c_str(), g_video.fullscreen ? 1 : 0,
         g_video.windowW ? valueOf(g_video, "window").c_str() : "320x240 x scale", valueOf(g_video, "resolution").c_str(),
         aspectName(g_video.aspect).c_str(), g_video.msaa, valueOf(g_video, "filtering").c_str(),
         valueOf(g_video, "textures").c_str(), valueOf(g_video, "framerate").c_str());
}

bool active() {
    return g_active;
}

const Video &video() {
    return g_video;
}

void windowSize(int &w, int &h) {
    if (g_video.windowW != 0) {
        w = g_video.windowW, h = g_video.windowH;
    } else {
        w = int(320 * g_video.scale), h = int(240 * g_video.scale);
    }
}

void beforeSetup(RT64::Application *app) {
    g_defaults = app->userConfig;
    if (!isDefault(g_video)) toRT64(app->userConfig);
}

void start(const Env &env) {
    g_env = env;
    RT64::SetRenderHooks(nullptr, drawHook, deinitHook);
    if (g_video.fullscreen) setFullscreen(true);
    if (g_video.msaa > 1 && env.app->userConfig.msaaSampleCount() < 2)
        logf("live: %dx MSAA is not supported by this graphics card: off\n", g_video.msaa);
    logf("live: settings overlay: F1 or the controller's Back+Start (the renderer's sizes follow at retrace 600)\n");
}

bool event(const SDL_Event &e) {
    if (e.type == SDL_KEYDOWN && !e.key.repeat) {
        const SDL_Scancode sc = e.key.keysym.scancode;
        if (sc == SDL_SCANCODE_F1) {
            g_wanted = true;
            return true;
        }
        if (sc == SDL_SCANCODE_F11 || (sc == SDL_SCANCODE_RETURN && (e.key.keysym.mod & KMOD_ALT) != 0)) {
            setFullscreen(!isFullscreen());
            return true;
        }
    }
    if (e.type == SDL_CONTROLLERBUTTONDOWN &&
        (e.cbutton.button == SDL_CONTROLLER_BUTTON_START || e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK) && comboHeld()) {
        g_wanted = true;
        return true;
    }
    return false;
}

bool menuWanted() {
    return g_wanted;
}

void runMenu(const std::string &test, unsigned vi) {
    g_wanted = false;
    if (!ensureInspector()) {
        logf("live: the settings overlay could not start\n");
        return;
    }
    g_open = true;
    g_dirty.clear();
    g_saveNote.clear();
    g_padHeld = ~0u;   /* (the buttons that opened it) */
    g_padLast = 0;
    g_video.fullscreen = isFullscreen();
    SDL_ShowCursor(SDL_ENABLE);
    logf("live: settings overlay opened at retrace %u (the game waits)\n", vi);
    RT64::Application *app = g_env.app;
    app->state->debuggerInspector.paused = true;
    g_discardOnClose = false;
    /* testing: the changes, then a picture of the overlay, then it closes */
    std::vector<std::string> specs;
    for (size_t p = 0; !test.empty() && p <= test.size();) {
        size_t q = test.find(';', p);
        if (q == std::string::npos) q = test.size();
        if (q > p) specs.push_back(test.substr(p, q - p));
        p = q + 1;
    }
    unsigned frames = 0;
    while (g_open) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) {
                g_open = false;
                if (g_env.quit) g_env.quit();
            } else if (menuEvent(e)) {
                g_open = false;
            }
        }
        if (g_env.quitRequested && g_env.quitRequested()) g_open = false;
        if (!g_open) break;
        if (!test.empty() && frames == 2)
            for (const std::string &s : specs) {
                const size_t eq = s.find('=');
                const std::string key = lowerStr(trimStr(s.substr(0, eq)));
                if (eq != std::string::npos && setKey(g_video, key, trimStr(s.substr(eq + 1)))) markChanged(key);
                else if (eq != std::string::npos && livecontrols::testSet(key, trimStr(s.substr(eq + 1)))) {}   /* (cam148) */
                else logf("live: JFG_MENU_TEST: \"%s\" not understood\n", s.c_str());
            }
        menuFrame();
        app->updateScreen();
        if (!test.empty() && frames == 40) {
            if (g_env.shot) g_env.shot("menu");
            g_open = false;
        }
        frames++;
        Sleep(15);
    }
    g_visible = false;
    app->state->debuggerInspector.paused = false;
    if (g_discardOnClose) app->updateUserConfig(true);   /* (see apply) */
    g_discardOnClose = false;
    {   /* (stage 8, cam148) the "Controls" entries go to [controls] */
        const std::vector<std::pair<std::string, std::string>> changed = livecontrols::takeChanged();
        if (!changed.empty()) {
            const bool ok = saveSection("controls", changed);
            std::string keys;
            for (const auto &kv : changed) keys += (keys.empty() ? "" : ", ") + kv.first + " = " + kv.second;
            logf("live: controls %s %s (%s)\n", ok ? "saved to" : "NOT saved to", g_file.c_str(), keys.c_str());
        }
    }
    if (!g_dirty.empty()) {
        const bool ok = saveKeys(g_dirty);
        std::string keys;
        for (const std::string &k : g_dirty) keys += (keys.empty() ? "" : ", ") + k;
        g_saveNote = ok ? "Saved to " + g_file : "Could not write " + g_file;
        logf("live: settings overlay closed after %u frames: %s %s (%s)\n", frames, ok ? "saved to" : "NOT saved to",
             g_file.c_str(), keys.c_str());
    } else {
        logf("live: settings overlay closed after %u frames (nothing changed)\n", frames);
    }
    g_dirty.clear();
    if (isFullscreen()) SDL_ShowCursor(SDL_DISABLE);
}

std::string status() {
    return rendererStatus();
}

unsigned presents() {
    return g_presents.load();
}

/* (RT64's end calls the deinit hook once its present thread has stopped: the overlay's objects go there) */
void end() {
    g_visible = false;
}

}  // namespace liveplay
