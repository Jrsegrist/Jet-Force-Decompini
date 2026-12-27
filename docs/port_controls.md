# The port's controls: dual-stick play and the orbital camera (stage 8)

Round 148 (cam148). `--play` only (play.bat), like stages 6 and 7: the test runner and the tools never pass
`--play`, so none of this runs there and their pictures are unchanged. Both are off by default; with
`[controls]` missing or at its defaults the port plays exactly as before. Players' side: docs/play.md, "Controls".
Code: `port/live/live_controls.cpp` / `.h` (new), a few marked lines in `live_rt64.cpp` and `live_play.cpp`.
Adapted in part from the Blast Decorps port (MIT, same author; see CREDITS.md, round 148).

## Settings

`jfg.ini`, section `[controls]` (read at the start by `livecontrols::load`; the overlay saves its entries back
there, the rest of the file kept, through `live_play.cpp`'s `rewriteText`, now with the section as a parameter):

| key | default | values |
| --- | --- | --- |
| `dualstick` | `off` | `on` / `off` (also 1/0, yes/no) |
| `camera` | `original` | `original` or `orbital` |
| `camera_recentre` | `1.5` | seconds without camera input before the orbit swings back behind the player (0-60), or `never` |
| `camera_speed` | `100` | percent (10-400) of 150 degrees a second across and 90 up and down at full tilt |
| `camera_invert` | `0` | `1`: up and down the other way |
| `camera_pivot` | `150` | how far in front of the game's eye the orbit turns round (30-600 world units; the game's player camera sits about 150 behind the player) |
| `orbit_hold` | `leftshoulder` | the controller button held to orbit with the right stick (SDL name, as in `[controller]`), or `none` (the right stick always orbits) |
| `mouse` | `1` | right-button drag turns and aims (dual-stick) or orbits (orbital without dual-stick); middle-button drag orbits |

The settings overlay (F1) has a "Controls" part: "Dual-stick controls" (checkbox), "Camera" (Original /
Orbital) and "Camera returns behind the player after" (0-5 s, 0 = never; only with Orbital). They apply at once.
`JFG_MENU_TEST` (testing) takes these keys too.

## Dual stick

The game is fed only through controller 1, as a player with an N64 controller could press it: after the port
reads the controller bindings (`pollInput`), `livecontrols::padRead` changes the N64 buttons and stick it
reports. The game's own rules decide what they do; no game state is read or written.

- Not aiming: N64 stick y = the left stick's forward/back, N64 stick x = the right stick's left/right, the left
  stick's sideways = C-left / C-right (the game's sidestep). The game has no turn on the spot: with the stick's x
  it steers the player round, walking that way, and its camera swings behind; so the right stick steers.
- Aiming (the game's aim button R held, the right shoulder by default): the N64 stick = the right stick (the game
  aims with the stick while R is held; up aims down, as the game has it), the left stick's forward/back = C-up /
  C-down and its sideways C-left / C-right (the buttons that move the player while aiming).
- A stick inside the dead zone changes nothing, so the keyboard's stick keys still work.
- The right stick is taken out of the N64 bindings (it is the C buttons by default) while dual stick is on; with
  the ROM's default controller option C-up still jumps and C-down crouches from the keyboard (I, K) or by binding
  them to buttons in `[controller]`.
- Mouse: a right-button drag adds to the right stick (turn, and aim while R is held).

## Orbital camera

Render-only. The game computes its camera, culls, aims and draws with it as always; the orbit changes only the
picture RT64 makes:

1. `livecontrols::beforeTask` runs in `jfg_live_gfx_task` just before RT64 reads the task (RT64 reads the display
   lists synchronously, in `processDisplayLists`, while the game's threads wait).
2. It walks the task (the port's walk: segments, DL calls, DMA'd runs, F3DDKR's 0xBF matrix base) and finds the
   frame's camera: the first matrix loaded into slot 0 without F3DDKR's multiply flag (0x80) whose rows give an
   orthonormal camera (`cameraOf`, as stage 7's cut test). With F3DDKR every G_MTX matrix is the whole
   world-view-projection product computed by the game on the CPU, so that matrix is the camera's VP.
3. The orbit G is a rigid move of the camera about a pivot `camera_pivot` units ahead of the game's eye (about the
   player): a tilt about the level right axis (kept from 15 degrees below to 75 above the pivot), then a turn about
   the world's up axis. The drawn view is V' = inv(G) V, so each matrix X = W V P of the frame becomes
   X' = X inv(VP) inv(G) VP.
4. Every matrix of the task loaded without 0x80 whose X inv(VP) is affine (a world placement times the frame's
   camera) is rewritten in RDRAM with X' (its 64 bytes saved first); others (2D, orthographic HUD, other views)
   are left alone. Matrices loaded with 0x80 (bones, which RT64 multiplies by slot 0's matrix) follow slot 0.
   Tasks whose widest colour image is under 300 pixels (the 64-wide texture the game draws in some places) are
   left alone.
5. `livecontrols::afterTask` puts every saved matrix back as soon as `processDisplayLists` returns, before the
   game runs again, so the game never sees the changed matrices.

Input: hold `orbit_hold` (the left shoulder) and move the right stick (left and right: round the player; up:
the view looks up from lower down; `camera_invert` swaps up and down), or drag with the mouse's middle button.
With `camera = orbital` the hold button is taken out of the N64 bindings (by default it is L).
After `camera_recentre` seconds without input the view eases back behind the player (time constant 0.35 s).

**Aim follows the drawn view** in this sense: the game aims along its own camera (the player's facing), which is
what the orbit shows when it is behind the player. So as soon as the aim button is held (and the camera is not
being turned) the orbit eases back to the game's view (time constant 0.08 s: within about 15 retraces); you aim
in the view you see. Aiming in the orbit's own direction would need the game to aim with a different camera,
i.e. writing game state (or a src change), which this stage must not do. To look one way and walk another,
orbit, let go, and turn the player (dual stick's right stick).

## Testing

- `JFG_PAD_SCRIPT=FILE`: an SDL virtual game controller played from a file, lines
  `@RETRACE LX LY RX RY LT RT [BUTTON,...]` (SDL axis values, y down; triggers 0..32767; SDL button names), each
  held from that retrace on. The port reads it as a real controller (the bindings, the dead zone, the dual-stick
  mapping); background joystick events are allowed so a hidden window gets it. Use `[controller] pad = any`.
- `JFG_CONTROLS_LOG=1`: a line every 60 retraces (the N64 buttons and stick sent, the sticks, the orbit's angles).
- The end of a run logs counts: controller reads with a stick moved (aiming, sidestepping), orbit steps, tasks
  drawn with the orbit, matrices given its view or left alone.
- With `JFG_PLAYBACK` / `JFG_PLAYBACK_UNTIL` (stage 4's play-back, no `--input`) a scenario's input brings the game
  to a place, after which the pad script takes over.

## Checks (round 148)

Scenario 06's input played by the DLL to retrace 15150 (Juno on the first level's bridge), then a pad script;
hidden, `--no-pace`, `--mute`, `[controller] pad = any`:

- `dualstick = on`: right stick right 60 retraces (N64 stick 80 0: Juno steers right off the bridge, the camera
  behind), left stick forward (stick 0 80: walks), left stick left (C-left: sidesteps), R held (aiming: the
  crosshair appears), R + right stick (the crosshair moves and the view turns), R + left stick forward (buttons
  0018: R and C-up, Juno moves while aiming). The end count: 230 reads with a stick moved, 70 aiming, 40 sidestep.
  The same script with `dualstick = off` (the right stick is the C buttons) plays differently from 15255 on.
- `camera = orbital`, `camera_recentre = never`: left shoulder + right stick right for 36 retraces gives yaw -90
  (the view from the bridge's side, the player at the edge), 36 more 180 (the view back along the bridge towards
  the player), right stick up tilt 37.5 (the view from below, looking up); the HUD stays as it was. R held: the
  view is back behind the player within 20 retraces (yaw 2.3 at +20) with the game's aim crosshair. 576
  matrices given the orbit's view, 1080 left alone (HUD, 2D), the 64-wide offscreen tasks left alone.
- The overlay: `JFG_MENU_TEST=15160:dualstick=on;camera=orbital;camera_recentre=2` on a jfg.ini without
  `[controls]` shows the entries set, writes a new `[controls]` section with the three keys (the rest kept), and
  both apply at once (the pad script's orbit afterwards turns the view 92.5 degrees).
- First run's find: the hold button pressed in the same read as the right stick let one C-up (a jump) through;
  the hold is now read before the bindings (`padButtons`).
- Runs without `--play` (the runner, 60 scenarios) never call any of this.

## Known problems

- The game culls and picks its level geometry with its own camera: turned far from it, parts of the level or
  objects outside the game's view are missing, and things the game draws facing its camera (sprites, effects)
  face the old view.
- The orbit does not collide with the level: it can look through walls and floors.
- Dual stick's sidestep and aiming moves use the C buttons as the ROM's default controller option has them; with
  another controller option in the game's menu the mapping may not fit.
- The right stick is no longer the C buttons under dual stick (bind C-up/C-down to buttons to jump/crouch from the
  controller).
- At a higher `framerate` the in-between pictures use the orbited matrices; a quick orbit can look like a turn of
  the camera (RT64 may cut).
