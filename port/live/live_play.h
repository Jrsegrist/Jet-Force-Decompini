/* jfg_live.dll's --play settings and settings overlay (live_play.cpp; stage 6, docs/port.md).
 *
 * Only a --play run has them: the exe names its settings file in JFG_PLAY=FILE (port/play/jfg.ini), and only then
 * does live_rt64.cpp call load() and the rest.  The runner and the tools never pass --play (and the exe clears
 * JFG_PLAY without it), so their runs read no settings and never open the overlay: their pictures are unchanged.
 *
 * Adapted from the Blast Corps port (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same author):
 * src/live/live_menu.cpp (the overlay drawn with RT64's Inspector and Dear ImGui over the picture, its loop with the
 * game paused, the controller fed to ImGui as gamepad keys), src/live/live_rt64.cpp (the video settings as RT64's
 * user configuration, applying a changed setting at once, fullscreen) and src/live/live_setup.cpp (writing the
 * changed keys into the settings file and keeping the rest of it). */
#ifndef LIVE_PLAY_H
#define LIVE_PLAY_H

#include <cstdint>
#include <functional>
#include <string>

#include <SDL.h>

namespace RT64 {
struct Application;
}

namespace liveplay {

/* jfg.ini's [video] keys (the exe reads api and scale for the window it asks for; the DLL reads them all) */
struct Video {
    bool fullscreen = false;   /* fullscreen = 1: the desktop's size, no border (F11 or Alt+Enter switch it too) */
    int windowW = 0;           /* window = WIDTHxHEIGHT (0: 320x240 times scale) */
    int windowH = 0;
    unsigned scale = 3;        /* scale: the window is 320x240 times this */
    int resolution = 0;        /* resolution: 0 window (RT64's default: the whole multiple of 240 lines that covers
                                * the window), 1 n64 (320x240), 2..9 that multiple (9: 2160 lines, 4K) */
    double aspect = 0;         /* aspect: 0 4:3 (the N64's), > 0 a wider ratio (16:9 ...), < 0 the window's */
    int msaa = 0;              /* msaa: 0 off, 2, 4, 8 */
    int filtering = 0;         /* filtering (the picture's scaling to the window): 0 aa (RT64's default), 1 linear,
                                * 2 nearest */
    int textures = 0;          /* textures (texture filtering): 0 n64 (RT64's default: the N64's three-point
                                * filter), 1 bilinear */
    bool vulkan = false;       /* api: d3d12 or vulkan (the overlay changes it for the next start) */
    int framerate = 0;         /* framerate (stage 7): 0 original (the game's own frames only), -1 display (the
                                * display's refresh rate), N 30..1000 frames a second (at most the display's): RT64
                                * draws in-between pictures; the game itself still runs at its own rate */
};

struct Env {
    RT64::Application *app = nullptr;
    SDL_Window *window = nullptr;
    bool hidden = false;                                    /* JFG_WINDOW=hidden: never fullscreen */
    std::function<void(uint32_t &, int16_t *)> padState;    /* the playing controllers: buttons (a bit per
                                                               SDL_GameControllerButton) and axes, merged */
    std::function<void(const char *name)> shot;             /* save the window's picture (testing) */
    std::function<bool()> quitRequested;                    /* the run is to stop (Esc earlier, the console closed) */
    std::function<void()> quit;                             /* the overlay's "Quit the game" */
};

/* the settings file's [video] keys (a missing file: the defaults); `scale` and `vulkan` are what the exe used */
void load(const std::string &file, unsigned scale, bool vulkan, void (*log)(const char *line));
bool active();                         /* load() was called: a --play run */
const Video &video();
/* the window's size before it is made: window = WxH, or 320x240 times scale */
void windowSize(int &w, int &h);
/* before RT64's setup: the settings as its user configuration (RT64's defaults kept for every default setting) */
void beforeSetup(RT64::Application *app);
/* after it: the overlay's draw hook, the log of what is in effect */
void start(const Env &env);
/* every SDL event while the overlay is closed: true when it was one of the overlay's (F1, F11, Alt+Enter, the
 * controller's Back+Start) */
bool event(const SDL_Event &e);
bool menuWanted();                     /* F1 or Back+Start: the caller runs the overlay next */
/* the overlay, until it is closed (called from the retrace, so the game waits).  `test` (JFG_MENU_TEST): changes
 * "key=value;..." made as a player would, a picture of the overlay saved, then it closes by itself */
void runMenu(const std::string &test, unsigned vi);
/* "API, window WxH, drawn at WxH, MSAA Nx" (the drawn size is RT64's once it has drawn frames) */
std::string status();
/* pictures RT64 has presented so far (counted in the draw hook; the frame-rate report, stage 7) */
unsigned presents();
void end();

}  // namespace liveplay

#endif
