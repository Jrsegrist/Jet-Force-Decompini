*For players: how to set up and play the native Windows port of Jet Force Gemini with your own ROM.*

# Playing the port

The port runs the game's own code, compiled for Windows, and reads everything else (graphics, levels, sound
data) from **your own copy of the game's ROM**. Nothing from the ROM is in the port's files.

The port is a work in progress: parts of the game further in may still go wrong, and what it does with sound
depends on the version (docs/port.md, stage 4). Scenarios the test runner plays (docs/runner.md) are the parts
known to work.

## What you need

- Windows 10 or 11 (64-bit), with a graphics card that runs Direct3D 12 (or Vulkan).
- Your Jet Force Gemini (USA) ROM: a `.z64`, `.v64` or `.n64` file (SHA-1 of the `.z64`:
  `493ced9008dbe932d6e91179b68e8630cf23a023`).
- Optional: a game controller (Xbox or any other controller Windows and SDL know). The keyboard works too.

## The play folder

    play\
      play.bat            double-click this to play
      jfg_stage2.exe      the game
      jfg_live.dll        the window, the renderer (RT64) and the controls
      SDL2.dll, dxcompiler.dll, dxil.dll
      jfg.ini             the settings (open it with Notepad)
      jfg.z64             your ROM (put it here, or write its path in jfg.ini)
      saves\jfg.fla       the save (made the first time the game saves)

To make the folder from the repository (WSL): build the exe and the DLL as port/README.md describes, then copy
`jfg_stage2.exe`, the four DLLs and the two files in `port/play/` into one folder.

## Play

1. Put your ROM in the folder as `jfg.z64`, or open `jfg.ini` and set `rom =` to its full path
   (for example `rom = C:\Games\N64\Jet Force Gemini (USA).z64`).
2. Double-click `play.bat`. The game's window opens and the game starts from the power-on logos.
3. To quit, press **Esc** or close the window. The save is written when the game saves and again when you quit.
   Closing the black console window (or Ctrl+C in it) quits the same way.

If something goes wrong the black window stays open with the reason (for example "can't open the ROM").

## Controls

The defaults (they are Blast Corps port's defaults; change them in `jfg.ini`, sections `[keyboard]` and
`[controller]`):

| N64 | keyboard | game controller |
| --- | --- | --- |
| analog stick | arrow keys | left stick |
| A | X | A |
| B | C | B or X |
| Z | Z or Space | either trigger |
| Start | Enter | Start |
| L, R | A, S | left and right shoulder buttons |
| C buttons | I J K L (up, left, down, right) | right stick |
| D-pad | T F G H (up, left, down, right) | D-pad |
| (quit the port) | Esc | |
| (the settings overlay, see Settings) | F1 | Back+Start |
| (fullscreen on or off) | F11 or Alt+Enter | |

In the game, Start pauses and opens the pause menu; Z there saves the game (the line at the bottom of the menu
says so). The keyboard works on its own, with no controller connected.

The stick: the controller's dead zone (`deadzone = 7000` of 32767) and `sensitivity = 100` (the N64 stick's
full range at full tilt) can be changed in `[controller]`; `stick = right` plays the N64 stick from the right
stick, `pad = any` lets every connected controller play together.

**Dual-stick controls and the orbital camera** (both off by default; `jfg.ini` section `[controls]`, or the
settings overlay's "Controls" part):

| key | default | what it does |
| --- | --- | --- |
| `dualstick` | `off` | `on`: the left stick moves forward and back and steps sideways (C-left / C-right), the right stick steers. Hold R (right shoulder) to aim: the right stick aims, the left stick moves (C buttons). The right stick is then no longer the C buttons (C-up jumps, C-down crouches: keys I and K, or bind them in `[controller]`) |
| `camera` | `original` | `orbital`: hold the left shoulder and move the right stick (or drag with the mouse's middle button) to look around the player. Only the picture moves; the game still plays with its own camera, so holding R (aiming) brings the view back behind the player |
| `camera_recentre` | `1.5` | seconds without camera input before the view swings back behind the player; `never` keeps it |
| `camera_speed`, `camera_invert`, `camera_pivot` | `100`, `0`, `150` | orbit speed in percent, up and down swapped, how far ahead of the camera it turns round |
| `orbit_hold` | `leftshoulder` | the button held to orbit (it is not L while `camera = orbital`); `none`: the right stick always orbits |
| `mouse` | `1` | right-button drag turns and aims (dual-stick), middle-button drag orbits; `0` turns the mouse off |

More: docs/port_controls.md.

## Saves

The game saves to the cartridge's FlashRAM. The port keeps it in `saves\jfg.fla`: 128 KB in the N64's own
byte order, the format N64 emulators use for FlashRAM saves (often called `.fla`), so you can copy a save from
an emulator to the port and back. Rename the emulator's file to `jfg.fla` (back it up first). Set
`saves =` in `jfg.ini` to keep the file elsewhere, or leave it empty to play without saving.

## Rumble

The game supports the Rumble Pak. With `rumble_pak = auto` (the default) the port plugs a Rumble Pak into
controller 1 whenever the connected game controller can rumble, and the controller rumbles when the game runs
the Rumble Pak's motor. `rumble_pak = 0` takes it out; `1` keeps it in even without a controller that rumbles
(the game then finds a Rumble Pak, and nothing is felt). With `auto` the Rumble Pak is in or out at each
moment the game asks for it; the game asks when it starts, so connect the controller before you start it.

## Settings

`jfg.ini` is read at the start. Besides the controls and the paths above, its `[video]` section:

| key | default | what it does |
| --- | --- | --- |
| `api` | `d3d12` | the graphics API: `d3d12` or `vulkan` |
| `scale` | `3` | the window is 320x240 times this (it can be resized) |
| `fullscreen` | `0` | `1`: start in fullscreen (the desktop's resolution) |
| `window` | (empty) | the window's size in pixels instead of `scale`, for example `1920x1080` |
| `resolution` | `window` | the internal resolution, the size the game's picture is drawn at: `window` (a whole multiple of 320x240 that fills the window), `n64` (320x240, as on the console), or `2` to `9` times 320x240; `9` (or `4k`) is 2880x2160, 4K's height |
| `aspect` | `4:3` | the picture's shape: `4:3` (as on the console), `16:9`, `16:10`, `21:9`, any `w:h` up to 4:1, or `window` (the window's shape). Wider shows more of the world at the sides; the HUD keeps its place |
| `msaa` | `0` | anti-aliasing: `2`, `4` or `8` samples (as far as the graphics card can) |
| `filtering` | `aa` | how the drawn picture is scaled to the window: `aa` (sharp, edges smoothed), `linear` (soft) or `nearest` (blocky pixels) |
| `textures` | `n64` | texture filtering: `n64` (the console's three-point filter) or `bilinear` |
| `framerate` | `original` | the frame rate: `original` (the game's own frames), `60`, `120`, any number from `30` to `1000`, or `display` (the display's refresh rate). Above the game's own rate the renderer draws in-between pictures, for smoother motion; never more than the display's refresh rate |

With every key at its default the picture is the one the port always drew.

**Frame rate.** The game draws its own frames at most 30 a second (20 or fewer where much is on screen). With
`framerate = 60` or `120` (or `display`) the renderer adds pictures between two game frames: it finds the camera
and each object again in the next frame and draws them part of the way there. The game itself still runs at its
own rate, so it plays exactly as before (the same game, the same saves); only the pictures in between are new.
The rate is capped at the display's refresh rate: on a 60 Hz display `120` gives 60. Where the camera jumps (a
cut to another view, a long load) the frame is shown as it is, without pictures leading into it. The overlay's
"Frame rate" entry changes it at once. In much of the game it also draws small extra pictures every frame
(a character's outline in a texture of its own, which looks like a shadow): those are drawn once per game frame,
as they are, so what they show moves at the game's own rate while everything else is smooth (see Known problems). A wide `aspect` wants a wide window
(`window = 1920x1080`, or fullscreen on a wide screen); in a 4:3 window the picture gets black bars above and below.

**The settings overlay.** Press **F1** (or **Back+Start** together on the game controller) to open the settings
in the game's window. The game pauses while it is open. Mouse, keyboard (arrows, Enter, Space) or the
controller (D-pad, A to change, B to go back) work in it. Every setting above changes at once, except
the graphics API, which changes the next time the game starts. Closing it (F1, Esc, B, or "Back to the game")
writes the changed settings into `jfg.ini`; the rest of the file is kept as it was. "Quit the game" quits.
**F11** or **Alt+Enter** switches fullscreen at any time.

The settings and the overlay belong to `play.bat` (`--play`) only: runs without `--play` (the test runner, the
tools) never read them and have no overlay.

## Known problems

- Quitting does not save your progress: only the game saves (Z in the pause menu, and when a new game starts). The port writes what the game saved.
- In the room after the opening space flight only a rotating card is drawn (the game reads that picture back
  from memory, which the renderer does not do yet).
- Places further into the game than the test runner's scenarios (docs/runner.md) may still go wrong.
- The sound can break up for a moment when the game or the window stalls (a load, a slow frame); it does not
  fall behind over a long game.
- The Rumble Pak is looked for when the game starts: connect the controller first (see Rumble).
- After the internal resolution or the aspect ratio is changed in the settings overlay, the picture behind it keeps
  the old resolution or shape until the overlay closes (it used to go black).
- With a higher `framerate` the small textures the game draws itself each frame (characters' outlines, which look
  like shadows) still change at the game's own rate. Something that jumps within one game frame without a camera cut (a teleport,
  an object put back at its start) can smear for that frame.
- The orbital camera shows the level from where the game's own camera is not: parts of the level or objects the
  game did not draw for its view can be missing, sprites face the old view, and the view can pass through walls.
  The game aims along its own view, so aiming brings the camera back behind the player.
