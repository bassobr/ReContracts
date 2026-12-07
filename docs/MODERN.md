# The mod's features and settings

The modern features of Hitman: Contracts (GOG build of 29 April 2004) as one mod DLL (`dinput8.dll`) that the unchanged
game loads; how each is hooked into the game: `docs/HOOK_INVENTORY.md`. The user always brings an original copy of the
game; nothing of it goes into the repository.

Rules
- Everything is opt-in through `ReContracts.ini` beside `HitmanContracts.exe` (`[ReContracts]`, read with
  `ModernSetting` in `src/modern/modern.h`). Without it the mod changes nothing; a feature whose key is missing keeps
  the original's code path.
- SDL3 3.4.18 is built from source and linked statically (CMakeLists.txt). Bring it up only through `ModernSdlInit`:
  it keeps SDL out of the game's Win32 message loop (SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP 0).
- The features' code lives under `src/modern/`; its entry points into the game under `src/mod/` (MinHook detours and
  checked byte patches on the original functions).
- Shaders: GLSL compiled to SPIR-V at build time with glslc (Homebrew `shaderc`, /opt/homebrew/bin/glslc).
- Steam Deck / Proton: launch option `WINEDLLOVERRIDES="dinput8=n,b" %command%`.

Settings (keys under [ReContracts])
- Gamepad (src/modern/gamepad.cpp). `Gamepad=1` turns it on (default 0 = the
  original). The first SDL3 gamepad found is used (XInput, PlayStation, Switch, Steam Deck through Steam Input...;
  plugged in or out at any time). The pad acts through the game's own keys: each control holds the game keys it is
  bound to, so the game's menus and its bindings apply, and keyboard and mouse keep working beside it.
  - `Pad_<control>=<keys>` binds a control in play, `Menu_<control>=<keys>` in menus (no menu binding: as in play),
    `Ring_<control>=<keys>` in the open inventory ring (no ring binding: as in menus). A control's layer is chosen
    when it is pressed and kept until it is let go: "menu" while the scene is paused (the in-game menu, ...) or
    neither the Hitman's controls (action set HitmanControl) nor the scope's (ScopeControl) are on (main menus,
    loading); "ring" while the inventory ring is open (it pauses the scene too; the interface's update says when).
    The ring's defaults are the game's own ring keys: b and dpup K_T (IS_CloseSelection2: closes it, nothing chosen),
    dpdown K_G (IS_DropItem), righttrigger M_LBUTTON as in play (equips); the game turns it to the next item for the
    left arrow, so dpleft / dpright and the left stick's left / right send each other's keys there. dpup's menu
    binding K_UP+K_T keeps K_T (nothing in the menus). Every other control in the ring: its menu binding, else play's.
  - `Hold_<control>=<keys>`: a held binding in play - the control's play keys then wait: let go within
    `GamepadHoldTime=500` (ms) they are tapped (two frames), held that long its held keys go down while it stays held.
    Default `Hold_back=K_B`: back is the map, held the briefing (for pads without misc1 / Share, e.g. the Steam Deck
    through Steam Input). In menus the control acts at once.
    With Gamepad=1 the game does not open DirectInput joysticks (it would take them exclusively and never read them).
    Controls (SDL's names): a b x y back start leftstick rightstick leftshoulder rightshoulder dpup dpdown dpleft
    dpright misc1 paddle1..paddle4 touchpad lefttrigger righttrigger, and the left stick: up down left right run
    (run = tilted at least GamepadRunThreshold). Keys: the game's names, joined by `+` (all held): `K_...` keyboard
    (K_W, K_ESCAPE, K_LSHIFT, K_F1, K_UP ...), `M_...` mouse (M_LBUTTON, M_RBUTTON, M_MBUTTON, M_WHEEL_UP,
    M_WHEEL_DOWN), `GC_...` the game's own pad keys; `AIM` = precise aiming (the look slowed to GamepadAimSlow).
    A missing or empty value keeps the default, `-` unbinds (`Pad_y=-`). No comments on a value's line.
  - Defaults (Xbox positions; the game's PC keys):

    | control | in play | in menus |
    |---|---|---|
    | left stick | K_W / K_S / K_A / K_D move (8 directions), fully tilted also K_LSHIFT run | K_UP / K_DOWN / K_LEFT / K_RIGHT, each with its W / S / A / D (the map) |
    | right stick | look / aim (the mouse; also the sniper scope, which reads the mouse's sum) | (the move only: the menus' cursor stays) |
    | a | K_E+K_RETURN action / use (held: the action list) | K_RETURN select |
    | b | K_SPACE sneak (toggle) | K_ESCAPE back |
    | x | K_R reload | |
    | y | K_Q holster / unholster | |
    | lefttrigger | AIM precise aiming | |
    | righttrigger | M_LBUTTON fire (equip in the inventory) | |
    | leftshoulder / rightshoulder | M_WHEEL_UP / M_WHEEL_DOWN previous / next item, zoom | |
    | leftstick / rightstick (click) | K_LCONTROL crouch (held) / K_F1 first or third person | |
    | dpup / dpdown | M_RBUTTON inventory / K_G drop | K_UP+K_T (K_T closes the inventory ring) / K_DOWN |
    | dpleft / dpright | K_Z / K_C lean left / right (held) | K_LEFT / K_RIGHT |
    | back / start | K_M map (held: K_B briefing) / K_ESCAPE menu | |
    | misc1 (Share, ...) | K_B briefing | |
  - Numbers: `GamepadLookSpeedX=220` / `GamepadLookSpeedY=130` (degrees per second at full tilt, whatever the game's
    mouse sensitivity: the pad makes mouse counts and divides by what the game turns per count - its sensitivity
    (options +0x138 / +0x13c, read every frame) x 0.05 degrees sideways (the Hitman's turn in third person) and x 0.04
    up and down (the cameras); in first person / look-around sideways is 0.04, so 80 % of the value; InvertMouse
    applies; fractions of a count carry over, the game's mouse move is a float). Until 2026-10-25 these two were
    mouse counts per second (240 / 150 = 12 / 6 degrees per second) - old values in an ini are now far too fast.
    `GamepadLookDeadzone=12` (percent), `GamepadLookCurve=20` (the response exponent x 10: 20 = squared, 10 = linear),
    `GamepadMoveDeadzone=25` (percent), `GamepadRunThreshold=90` (percent tilt), `GamepadAimSlow=40` (percent of the
    look speed while AIM is held). Triggers count as pressed past 30 %.
  - Vibration: the game's own, which the PC version computes but never sends anywhere - its
    queue and waveforms (bumps of 0.2 s on shots and hits, longer rumbles from mission scripts, 5 s ...) played on
    the pad's low-frequency motor (the DualShock's large one it was written for; the game never sets a second level).
    On while the game's option VibrationMode is on, the game is active and not paused (a pause menu that lets the
    game's test bump through excepted); every SDL pad with motors (XInput, PlayStation, Switch, Steam Deck through
    Steam Input). `GamepadRumble=100` (percent of the game's strength, 0 off .. 200) also sets that option: the PC
    game's menus have no switch for it (Control setup: mouse speed, invert, buttons) and it sets it off at every
    start whatever its ini says (and writes that back) - with Gamepad=1 it is on unless GamepadRumble=0. What the
    game does in normal play: a bump of 0.75 for 0.2 s on the player's own shot, 0.5 / 0.75 on a hit taken, 0.5 on a
    melee strike, longer ones from some Hitman states and mission scripts - short and rare, the low motor only.
    Changes during a rumble go out at most every 50 ms (a pad over Bluetooth does not take one per frame).
    The log: on opening the pad's path (XInput#n, HID path), VID:PID, ", rumble", "Steam Input", the other pads
    ("gamepad: also ...") and for XInput what the system says of its motors; a line per rumble when it ends ("gamepad:
    rumble <low> / <high> for <ms> ms (<n> sends, <k> failed: <error>; effects 0x<kinds>, <r> refused)").
    Test aids (self-tests `+Gamepad_probe_rumble`, `+Gamepad_probe_raw`): `GamepadRumbleProbe=2,3,9,6` - the
    option on, those effects 4 s apart (1-3 bumps of 0.5 / 0.75 / 1, 4-7 rumbles of 2-3 s, 9 one of 5 s), the wall
    time logged; `GamepadRumbleRaw=1` - SDL's rumble straight (one call, both motors, every 16 ms, every 100 ms).
  - Example: `[ReContracts]` / `Gamepad=1` / `GamepadLookSpeedX=260` / `Pad_y=K_H` / `Menu_back=K_ESCAPE`.
- `Renderer=Vulkan`: Direct3D 8 on SDL3 GPU / Vulkan (src/modern/vulkan) under the game's
  unchanged D3D renderer (needs `DrawDll RenderD3D.dll`, the default). Full screen without a display mode change:
  the window covers the monitor, the picture keeps its aspect. Any `Resolution` in HitmanContracts.ini works.
- `MSAA=2|4|8` (Vulkan): multisampling of every render target and depth buffer (the most the GPU takes).
- `Anisotropy=2..16` (Vulkan): anisotropic filtering for every linearly filtered texture.
- `VSync=0|1` (Vulkan): presentation without / with waiting for the display (default: as the game asks - its
  VSync option); `FpsLimit=N`: at most N frames a second, with every renderer (the original D3D8 path paced after
  ZRenderD3D::Present, logged as "frame pacing (D3D8)" every 600 frames; e.g. 30 / 45 / 60 for the Deck). The
  package sets 60: the game's logic runs per frame - at 120 fps (a 120 Hz monitor with VSync) the enemies shot wildly
  past the player, at 60 they aim again (2026-10-29). (Known of the original at very high frame rates: the game
  runs too fast or into slow motion.)
- Brightness (the game's gamma option) is applied in full screen, as D3D8 does.
- `Audio=OpenAL` (src/modern/audio.cpp): the game's EAX 3.0 reverb, occlusion and
  DirectSound3D without EAX hardware (any Windows since Vista, Proton). The exe's import of eax.dll's
  EAXDirectSoundCreate8 goes to DSOAL (`dsoal.dll`), which offers the game hardware 3D voices with EAX and hands
  EAX to OpenAL Soft (`dsoal-aldrv.dll`, EAX emulated on EFX); the game then runs its own, unchanged EAX path.
  Both DLLs (LGPL, built from pinned sources by CMakeLists.txt, licence texts beside them in build/) lie beside the
  exe; missing ones leave the original's eax.dll (logged). Needs `UseEAX 1` in HitmanContracts.ini (the default).
  No WINEDLLOVERRIDES under Proton (own file names, loaded by path). `AudioLog=1`: DSOAL's warnings into
  ReContracts-dsoal.log, OpenAL Soft's trace with each EAX reverb commit (the EFX values) into ReContracts-openal.log.
  `AudioHRTF=1`: OpenAL Soft's HRTF for headphones (its built-in data set; a config named by ALSOFT_CONF in %TEMP%,
  read after alsoft.ini - an ALSOFT_CONF of the user's is left alone). Deck: "Full HRTF rendering enabled".
  OpenAL Soft's own settings (alsoft.ini beside the exe or in %AppData%: HRTF, channels ...) apply - but not its
  wave writer (`drivers=wave`): DSOAL opens the Windows endpoint by its id, which then is not found, and the game is
  left without sound. Steam Deck (Proton 10, PipeWire): tested.
- Graphics menu (Vulkan): its five resolutions are the game's fixed list, found by width; the entry of the display's
  width offers the display's mode instead (Steam Deck: 1280x800 in place of 1280x1024), `MenuResolution=WxH` names
  another. Leaving the graphics options rebuilds the renderer (as in the original); that works. The menu entry is the
  game's internal resolution, not the display mode: full screen draws that picture into the monitor (Deck: 1024x768
  in a 1280x800 window, with bars); select/set 1280x800 for native. A display width outside the five entries (3440)
  keeps the game's list; the renderer still uses `Resolution` from HitmanContracts.ini.
- Graphics beyond the menu (any renderer; src/modern/graphics.cpp; without the key the
  original): `DrawDistanceScale=F` (0.1..10) multiplies the main camera's far plane and with it the fog (a fraction
  of the far plane) - the menu's draw distance stays as it is, cut scenes scale too; `LodDistanceScale=F` (0.1..10)
  moves the switches to coarser levels of detail F times further away (on top of LevelOfDetail 0..2);
  `ShadowMapSize=N` (128 = the original .. 2048, a power of two) the two shadow maps the casters are drawn into;
  `MaxShadows=N` (1..15, the original 8) shadow casters per frame; `ShadowDistanceScale=F` (0.1..10) shadows up to
  1000 x F units from the camera (the original 1000, faded over 300 x F). Already reachable in HitmanContracts.ini / the
  menu, nothing above them: `TextureResolution 0` (full-size textures; the shipped ini has 1 = half),
  `ShadowDetail 2`, `LevelOfDetail 2`, `PostFilterLOD 2`; `DisablePolyLimit` has no effect at all (read, never used);
  more weather particles than a system holds do not exist (WeatherMultiplier is capped at 1 for them). AI sight and
  triggers do not depend on the draw distance. The menu keeps showing the game's own values; the keys above
  are ini-only and appear nowhere in it (the game options in HitmanContracts.ini still have to be at their maximum for
  the menu to show them).
- `ShadowFilter=1` (Vulkan, together with a ShadowMapSize above 128): the shadow maps sampled smoothed (12 bilinear
  taps on a disc of one map texel) - the stair steps of the magnified map softened; the size gives the detail.
- `WeaponDepthFix=1` (any renderer; a fix of the original, src/mod/graphics_hooks.cpp #43): with the post filter's
  shaders (`PostFilterLOD 2`) the depth of field (ZPostFilterD3D::ZPass 0x5df3f0, mode 1) lays the blurred frame over
  the sharp one by a depth texture the scene is drawn into at the frame's start - without the first-person objects
  (the overlay list: weapon, arms), which come later. Where the sky is behind the weapon that texture says "far", so
  the weapon there was replaced by its blurred, bluish copy: looking up, the sky seemed to shine through the gun
  (C01-2, rain at night; the Vulkan renderer and the original D3D8 path alike). The fix: before the overlay
  Render 0x5dcb20 pushes the depth back with a screen quad (ZFUNC GREATER) to 0.9999 instead of 0.95 (both such quads,
  `push 0x3f733333` at 0x5dcfc1 - the shader path - and 0x5ddbc5), so it is that or more everywhere but on the overlay;
  the depth of field's quad (DrawScreenQuad2 0x5dbb30, called only there) is then drawn at 0.9998 with ZFUNC
  LESSEQUAL and leaves the overlay sharp - only in a frame that drew an overlay after the scene (otherwise, e.g. in
  third person, the original). Not 1.0: on the far plane the D3D8 path through DXVK left the sky dome unblurred.
  Self-test `Graphics_weapon_depth_fix`; checked on the Deck in C01-2 with both renderers (test-output/deck/sky-*.png).
- Widescreen (any renderer; src/modern/widescreen.*). The original shows a 4:3 view on
  every screen: its cameras' field of view is the horizontal one and the projection fixes the vertical one at 3/4 of
  it (the renderer's vf57), so 16:9 / 16:10 / 21:9 are stretched (windowed, vf57 follows the desktop's aspect).
  - `FovMode=auto` (default `original`): Hor+ - the vertical view of 4:3, the horizontal one grows with the aspect
    (narrower than 4:3, e.g. 5:4: the horizontal kept); square pixels in full screen and windowed. Culling, projection,
    the HUD's placement and the 2D layout follow; the level of detail keeps 4:3's (objects as large as at 4:3). 4:3
    sizes (640x480 ... 1600x1200) give the original's field of view bit for bit. Letterboxed cutscene cameras keep the
    height of their 4:3 band and get thinner bars (the usual 16:9 band: none from 16:9 on; 16:10: 5 %), wider screens
    see more at the sides. The game's own three-screen mode (renderer +0x83, from 3:1) is off then.
  - `FovScale=<percent>` (with auto, default 100): the view's tangent scaled on every side (e.g. 110 a little wider).
  - `HudScale=<percent>|auto` (default 100; auto = screen height / 768 from 1.05 on, e.g. 1080p 141, 1440p 188,
    2160p 281): menus and HUD larger. The flat 2D cameras (flag 0x200000 and 45 degrees: menus, cursor, inventory
    texts) are zoomed about the middle of the screen - one drawing into part of it (a menu's list, e.g. the load
    menu's) by its viewport, s times as large about the middle, which also keeps its rows inside (before 2026-10-29
    only its middle showed at 3440x1440); their objects outside the centred 640x480 block keep their
    edge, frames laid out across the screen keep their margin, the cursor stays on the screen (and where the menus'
    hit test has it). The HUD is laid out on a screen that much smaller and keeps its corners; its texts (ammunition,
    action list, info bar - drawn with the HUD by the game camera) keep their pixel size and go to their place. The
    action list's text is nudged down by (HudScale - 1) x 5 so it stays centred in the ACTION bar (the bar scales,
    the glyphs do not; 1024x768 reference). The inventory's item ring (a 3D camera) is framed as on a screen of
    height / s - with auto as at 1024x768. Text is magnified with the game's (linear) filtering.
  - Windowed 4:3 on a wider desktop: the original squeezes the picture by the desktop's aspect; auto shows square
    pixels there (full screen 4:3 is the original bit for bit).
  - `WidescreenTrace=1` logs every camera a view draws (fov, flags, area, rectangle, vf57) once per change.
- Test aid (any renderer): `DebugRenderSwitch=N` [+ `DebugRenderSwitchMode=WxH`] requests N render switches as the
  graphics menu does (taken at the next scene load); `VulkanMenuDemo=start@0.5,down@24,a@26,...` presses buttons of a
  virtual pad after the late self-tests (needs the self-test `+Vulkan_menu_demo`).
- Steam Deck (tested: 1280x800, MSAA 4x, AF 16x, C03-1 in rain at the 90 Hz limit): ReContracts.ini
  `[ReContracts]` / `Renderer=Vulkan` / `MSAA=4` / `Anisotropy=16` (+ `Gamepad=1`), and in HitmanContracts.ini
  `Resolution 1280x800` (the game draws 16:10 itself; other sizes keep their aspect with bars).
- Debugging (Vulkan): `VulkanTrace=<frame>` logs that frame's draws, `VulkanShaders=0` offers the game no shaders
  (its fixed-function paths, no post filter), `VulkanDebug=1` SDL GPU's validation.
- Tests: `tools/wintest.sh --ini FILE [--window]`, `tools/deck.sh --ini FILE`; `tools/imgdiff.py` compares shots.

Devices
- Windows: `RECONTRACTS_WIN_HOST` and `RECONTRACTS_WIN_USER` (key login; tools/ondevice.sh, wintest.sh, win.sh,
  selftests.sh). The game in `C:\ReContracts\Hitman-Contracts` with `HitmanContracts.ini.orig` beside it, crash dumps
  (WER LocalDumps for HitmanContracts.exe) in `C:\ReContracts\dumps`, a user logged on to the desktop. On a device
  whose driver offers no 1024x768 (the ROG Ally X) the original game ends at once in its own fullscreen mode: runs
  without ReContracts.ini need `--set 'Resolution 1920x1080'` (wintest.sh, selftests.sh).
- Steam Deck: `RECONTRACTS_DECK_HOST` as user@host (key login; SteamOS, Game Mode / gamescope 1280x800, Proton 10).
  Game in `~/Games/HitmanContracts` (the user's copy, rsync'ed; `HitmanContracts.ini.orig` beside it), Wine prefix
  `~/Games/HitmanContracts-pfx`, Proton 10.0 (proton-10.0-4b) with DXVK's d3d8 (`PROTON_DXVK_D3D8=1`).
  `tools/deck.sh [seconds] [--steam] [--no-dll] [--selftest] [--skip FILE] [--ini FILE] [--quit] [--probe]
  [--scene S] [--keep]` deploys build/dinput8.dll, runs the game (default C01-1, 25 s), fetches ReContracts.log, the
  gamescope screenshot (`shot.png`; `python3 tools/shotcheck.py test-output/deck/shot.png`), error.log and the
  Proton output into `test-output/deck/` (RECONTRACTS_OUT), and stops the game. One run at a time
  (`~/.recontracts-deck.lock`, waits). Self-tests: `tools/deck.sh 1200 --selftest --quit`; a skip / only list with
  `--skip FILE`. The ReContracts.* files are removed unless their option is given.
  - direct (default): the SteamLinuxRuntime_sniper entry point + Proton as a systemd user unit (`recontracts-game`)
    with the gamescope session's environment; the script tags the game's windows (STEAM_GAME) so gamescope shows
    them. Steam Input stays with the Steam UI: no controller in the game - for tests.
  - `--steam`: through the Steam shortcut "Hitman: Contracts (ReContracts)" (steam://rungameid, its launch options
    set the same prefix / DXVK d3d8 / `WINEDLLOVERRIDES=dinput8=n,b`): focused like any game, Steam Input gives the
    controller to the game (Xbox controller). For controller and play tests; the user starts it from the library.
  - Never start the game on the Deck another way while a run may be going (the script stops what it finds of it); it
    refuses to run while another Steam game is running. Own SSH experiments on the Deck only under the lock:
    `/usr/bin/lockf -k ~/.recontracts-deck.lock sh -c '... RECONTRACTS_DECK_LOCK=1 tools/deck.sh ...'`.
  - Steam's screensaver comes up after minutes without physical input, also over a running game: deck.sh bumps
    gamescope's input counter (Steam takes it as input) and prints "game: NOT in front" when gamescope shows
    something else. `--keep` leaves the game running until the next run (the screensaver comes back later).
  - `RECONTRACTS_DECK_ENV="WINEDEBUG=+dsound DXVK_HUD=fps"`: more environment for the direct start (proton.log).
  - Self-tests: `tools/selftests.sh --deck` (all of them, without ReContracts.ini and with the package's).

## Modernization phase 0-2 (branch `modern-phase0-2`)

The detailed plan, acceptance criteria and deferred items are in `docs/MODERN_PHASE_PLAN.md`. The settings below are
the new user-facing layer; all are opt-in, and `ConfigVersion=2` marks the current schema. `ReContractsConfig.exe
--list` prints every key with its effective value and default; `--preset original|remaster|deck|ultrawide` writes a
consistent set.

### Display and window
- `Resolution=auto` (or `WxH`): the game's internal resolution. `auto` uses the current monitor mode, or
  `WindowSize` in windowed mode. The game's own `Resolution` in `HitmanContracts.ini` stays the default.
- `WindowMode=original|fullscreen|borderless|windowed` (default `original`). `borderless` is a frameless window over
  the monitor without a display-mode change; `WindowTopmost` defaults to the original behaviour (on for fullscreen,
  off for borderless). `WindowSize=WxH` is used by `Resolution=auto` in windowed mode.
- `Monitor=N` (default 0, the primary): Windows' display N (device `\\.\DISPLAYN`, the number in Windows' display
  settings) for the borderless window (covering it), the windowed one (centred on its work area), the Vulkan
  renderer's full screen, `Resolution=auto` and the graphics menu's modes; no such display: the primary, logged
  ("display: Monitor=N ..."). The original D3D8 renderer's exclusive full screen stays on the primary (its adapter).
- `DynamicResolutionMenu=1` (default): the graphics menu's five entries keep the game's 640x480/800x600/1024x768/
  1600x1200 entries and entry 3 becomes the display's mode (or `MenuResolution=WxH`). The menu now selects by width
  and height, so 1280x800, 2560x1440 and 3440x1440 are found. `0` restores the old single-height patch.
- `RenderScale=50..200` (default 100, borderless only): the internal picture is a percentage of the monitor. Below
  100 the present pass upscales; above 100 it supersamples and downsamples. The game's HUD and projection follow the
  internal size. Use `Upscaler=cas`/`bicubic` for a sharper result than the plain blit.
- `WindowTopmost=0|1`: fullscreen/borderless window above other windows; without the key fullscreen keeps the
  original topmost window and borderless stays below normal windows.

### Present pass
- `Upscaler=linear|bicubic|cas` (default linear): the back buffer to the swapchain. Bicubic is Catmull-Rom (16 taps);
  CAS is the adaptive 9-tap sharpener and also handles the upscale. The pass is used only when the gamma ramp, a
  non-linear upscaler or `Sharpness` asks for it; otherwise the fast SDL blit stays.
- `Sharpness=0..100` (default 0): CAS strength; with `Upscaler=linear` it switches to CAS at native resolution.
- `PostAA=off|fxaa` (default off): FXAA 3.11-style luma AA for alpha-tested geometry (MSAA does not cover it).
- The game's gamma ramp is now applied in windowed and borderless presentations too (previously fullscreen only).
- `Renderer=Auto` probes `vulkan-1.dll` before redirecting the game's `Direct3DCreate8`; if the Vulkan device itself
  fails later, the layer creates a real device from the system `d3d8.dll` and logs the fallback. `Renderer=Vulkan|D3D`
  keep working as before.

### Start, configuration, hotkeys
- `--safe-mode`: force the original D3D8 path and make every modern key use its fallback. `--windowed`,
  `--resolution WxH` and `--config FILE` are one-shot overrides (also for shortcuts and test runs).
- The effective configuration is logged at start; unknown keys are logged once and otherwise left alone.
  `ConfigVersion=2`; old `GamepadLookSpeedX/Y` values (mouse counts/s) are flagged because they are degrees/s since
  2026-10-25.
- F12: a screenshot into `Screenshots\recontracts_NNNN.bmp` (the renderer's own back-buffer path, works with the
  Vulkan device). F10: the HUD/menu overlays through the game's `disableCUI`/`enableCUI` path.
- `SaveMenuKeys=1`: F5 opens the game's own Save window, F9 its Load window, from play (the in-game menu shown and its
  Save / Load button pressed, src/modern/savemenus.cpp); saving and loading are the game's, with its limits (saves per
  difficulty). Without the key F5 / F9 stay the game's keys.
- `ReContractsConfig.exe --list`, `--set KEY VALUE`, `--preset ...`, `--path`: the same key table as the game.

### Gamepad gyro
- `GamepadGyro=1` (default 0) enables the pad's gyro sensor; `GamepadGyroSensitivity=0..500` (default 100) scales
  it, `GamepadGyroInvertY=1` flips pitch and `GamepadGyroAimOnly=1` only applies it while AIM is held. The sensor's
  rad/s are converted with the same degrees-to-mouse-counts path as the right stick, so the game's mouse sensitivity
  stays in charge. Pads without a gyro log "no gyro" and keep working.

### Crash dumps
- `CrashDump=1` (default) installs an unhandled-exception filter that writes
  `ReContracts-YYYYMMDD-HHMMSS.dmp` next to the program via the system `dbghelp.dll`; `CrashDialog=1` (default 0)
  also shows a message box. Self-test faults are left to the test harness. The dump is local only, no upload.
  A `ReContracts.crashed` marker makes the next start use one-shot safe mode (`SafeModeOnCrash=0` disables).

### In-game settings overlay (F8, gamepad back+start)
- F8 opens an overlay over the Vulkan picture: Up/Down select a key, Left/Right change it, PageUp/PageDown scroll,
  Esc/F8 closes. With Gamepad=1 back+start (back held, then start - in any context) opens and closes it too; while
  it is open the pad drives it (dpad / left stick up and down select, left and right or a change, LB / RB page, b
  closes; held, they repeat after 0.4 s every 0.1 s) and the game gets nothing from the pad - the chord and anything
  held then count for the game only once let go. The central 60-key table supplies defaults and clamps; values are read from
  `ReContracts.ini` and written back immediately. `*` marks restart-required keys; the footer shows the last change.
- The overlay is a small SDL_GPU 2D layer with a GDI-built font atlas (no font files, no ImGui) and is drawn after
  the game picture. It is available with the Vulkan renderer only; D3D8 logs that and leaves the game untouched.
- Input is consumed while open; the game does not move. `OverlayStart=1` is a test aid (open at the first present);
  `tools/win/hotkey.ps1` posts keys in the interactive desktop session for device tests.

### Saves
- `SaveDir=` (default empty = the game's `Save` folder): absolute, relative to the game folder, or `%ENV%` paths. The
  PC game keeps a slot as `<slot>.blap` with its sections `<slot>.1` .. `.3` in that folder (the system's vf70, used by
  the profile and the section store); the folder is created on demand; if it is not writable,
  `%LOCALAPPDATA%\ReContracts\Savegame` is used and logged. (Earlier builds hooked ZSysFile's `Savegame\<name>\savedata.bin`
  functions, which the PC game does not use - SaveDir and SaveBackups had no effect there.)
- `SaveBackups=1` (default 0): before the game saves over a slot, its four files rotate to `.bak1`..`.bak3`.

### HD texture packs
- `TextureOverride=1` (default 0): in front of the game's texture registration, `Textures\<name>.png|tga|bmp`
  beside the game replaces a colour texture. Bump maps (flag 0x10) and animated textures (0x80) stay
  original. Mip chains are generated, `TextureOverrideMaxSize` (default 4096) and `TextureOverrideBudgetMB` (default
  512) bound the cost, and any error falls back to the original texture.
- `TextureOverrideLog=1` lists every lookup and load; use it to build a pack. The package ships no textures; a pack
  must be made from the user's own copy.
- Texture names are logged with `TextureOverrideLog=1`; the first lookup line names both candidate folders.

### Build/runtime
- `RECONTRACTS_LARGE_ADDRESS_AWARE=ON` (default) links both targets with `/LARGEADDRESSAWARE`, giving the 32-bit
  process the 3-4 GB user range on 64-bit Windows. Set it to `OFF` if a 2004-era pointer assumption shows up.
- `ReContractsConfig.exe` is built beside `dinput8.dll`; `packaging/install-windows.ps1` and
  `packaging/install-deck.sh` copy the mod next to `HitmanContracts.exe` and write the first settings.

### Deliberately deferred (phase 2B)
SSAA/internal resolution scaling of every render target (the game-level `RenderScale` above is the safe subset),
SSAO/GTAO (needs a separate HUD pass), HDR (HDR hardware/colour-management tests), D3D12 (DXIL shader cross-build) and
the FMV override. The plan document records the reasons and the entry points.
