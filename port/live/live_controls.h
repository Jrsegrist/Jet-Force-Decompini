/* jfg_live.dll: --play's controls (stage 8, docs/port_controls.md): dual-stick play and the orbital camera.
 *
 * Only a --play run has them (jfg.ini's [controls]; the exe names the file in JFG_PLAY): the runner and the tools never
 * pass --play, so none of this runs there and their pictures are unchanged.  Both are off by default.
 *  - dualstick = on: the left stick moves (forward / back on the N64 stick, sideways as the game's strafe buttons, C-left
 *    and C-right), the right stick steers (the N64 stick's x) and, while the game's aim button (R) is held, aims (the
 *    N64 stick; the left stick then moves on the C buttons).  The game is fed only through controller 1's buttons and
 *    stick, as a player with an N64 controller could press them: its rules and logic stay its own.
 *  - camera = orbital: a free camera around the player, render-only.  The game computes its own camera and draws
 *    with it; just while RT64 reads a frame's display list, every matrix the game built with that camera is given the
 *    orbit's view instead (in RDRAM, put back as soon as RT64 has read it), so nothing the game reads changes.
 *
 * Adapted from the Blast Corps port (github.com/Jrsegrist/Blast-Decorps, blastcorps/port; MIT, by the same author):
 * src/live/live_orbit.cpp and orbit_math.cpp (the orbit's input step: rates from the stick, the mouse drag, the
 * recentre ease, the pitch limits), src/live/live_input.cpp (an axis as an N64 stick value
 * with the dead zone) and live_orbit.cpp's buildPadConfig (the camera's inputs taken out of the N64 bindings). */
#ifndef LIVE_CONTROLS_H
#define LIVE_CONTROLS_H

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <SDL.h>

namespace livecontrols {

/* [controls] of the settings file (a missing file or section: the defaults, everything off) */
void load(const std::string &file, void (*log)(const char *line));
bool active();                         /* load() was called (a --play run) */
/* after SDL and the window are up: JFG_PAD_SCRIPT (testing) attaches its virtual controller here */
void start(SDL_Window *window);
/* the N64 bindings must leave this controller input alone (the right stick under dualstick, or while it turns the
 * orbit; the orbit's hold button): button an SDL_GameControllerButton or -1, axis an SDL_GameControllerAxis or -1 */
bool padInputTaken(int button, int axis);
/* each controller read, before the bindings: the playing controllers' buttons (a bit per SDL_GameControllerButton),
 * so the orbit's hold button pressed in this read already takes the right stick */
void padButtons(uint32_t padButtons);
/* every SDL event while the overlay is closed (mouse look and the orbit's mouse drag): true when it used it */
bool event(const SDL_Event &e);
/* each retrace, before the window's events are read (JFG_PAD_SCRIPT's state for this retrace) */
void retrace(unsigned vi);
/* each retrace, once controller 1 is read from the bindings: the dual-stick mapping (buttons, stick -80..80) from the
 * playing controllers' merged state (buttons a bit per SDL_GameControllerButton, axes), and the orbit's step */
void padRead(unsigned &buttons, int &x, int &y, uint32_t padButtons, const int16_t *axes, int deadzone, int sensitivity);
/* around RT64's reading of a graphics task (after the port's display-list walk; rdram: N64 memory) */
void beforeTask(uint8_t *rdram, uint32_t rdramSize, uint32_t dl);
void afterTask();
/* the settings overlay: its "Controls" entries (inside the overlay's window), JFG_MENU_TEST's key=value, the keys
 * changed since it opened (saved into [controls] when it closes, then cleared) */
void overlayItems(const std::function<void(const char *)> &help);
bool testSet(const std::string &key, const std::string &value);
std::vector<std::pair<std::string, std::string>> takeChanged();
/* the end of the run: what was done */
void summary();

}  // namespace livecontrols

#endif
