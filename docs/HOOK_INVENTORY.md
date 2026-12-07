# Hook inventory for the mod DLL

Every place where the features reach into the unchanged `HitmanContracts.exe` (GOG, `0x4091141b`), and how the mod
DLL does it. Function names and conventions follow the author's reimplementation of the game, against which each
hook was worked out.

## Hook forms

| Form | What the mod does | Needs |
|---|---|---|
| **Import** | redirects an import slot of the exe | nothing but a pointer write |
| **Data** | writes game data once at start | the address |
| **Patch** | changes a few bytes inside an original function (an immediate) | the instruction address |
| **Before** | detour at the entry: our code first; may answer and skip the original | trampoline |
| **After** | detour at the entry: the original via its trampoline, then our code | trampoline |
| **Gate** | detour at the entry: feature off → the original via its trampoline (bit for bit); feature on → our version: the decompilation's reimplementation of that function with the feature's change | trampoline + the decompiled function |
| **Call** | none: the feature only calls game functions or reads game data | - |

"Gate" keeps the original path exact when a setting is off, so the game behaves as the original without
`ReContracts.ini`. Trampolines need the first instructions of each function relocated: use MinHook (BSD-2-Clause, with
its HDE32 length disassembler) rather than a plain patcher, which writes jumps without a way back.

## Inventory

### Start-up, configuration, crash handling

| # | Original | Feature / setting | Change | Form |
|---|---|---|---|---|
| 1 | DINPUT8 `DirectInput8Create` (the exe's only DINPUT8 import) | all | the mod's entry: forward to the system's dinput8.dll; at `DLL_PROCESS_ATTACH` check the exe build, `ConfigInit`, crash handler, imports, hooks | proxy DLL |
| 2 | `SetUnhandledExceptionFilter` (process) | `CrashDump`, `SafeModeOnCrash` | dump writer and crash marker; note: the game installs its own crash reporter filter later (`0x402960` family) - check which filter wins and chain ours | Call |

### Renderer, overlay, graphics menu

| # | Original | Feature / setting | Change | Form |
|---|---|---|---|---|
| 3 | import slot `0x70d464` (`d3d8!Direct3DCreate8`) | `Renderer=Vulkan/Auto` | our IDirect3D8 on SDL3 GPU (incl. overlay F8, present pass, MSAA, AF, FXAA, CAS, render scale, shadow filter) | Import (exists: `vulkan/d3d8vk_device.cpp`) |
| 4 | resolution table `0x78c820` / texts `0x76b700` | `DynamicResolutionMenu`, `MenuResolution` | entry 3 becomes the display's mode | Data (exists: `OfferDisplayMode`) |
| 5 | `ZWINDOW_GraphicsMenu::ReadSettings` `0x571e40` | the same | resolution item (case 13) selected by width and height when the table follows the display | Patch (done): the case's first 15 bytes at `0x57221c` call a thunk for the entry, then `push 1; push eax; jmp` to the original's select call `0x57228a` (`jl` to `0x572294`: none) |

### Window and display

| # | Original | Feature / setting | Change | Form |
|---|---|---|---|---|
| 6 | `SysReadWintelOptions` `0x41d260` | `Resolution=auto`, `WindowMode`, `WindowSize` | `ModernApplyDisplayOptions(sys)` after the options are read | After (verify: its last call `0x41f690` only opens the record / play files) |
| 7 | `ZRenderWintel::ApplyWindowMode` `0x6d0f40` | `WindowMode`, `WindowTopmost` | borderless over the monitor, topmost flag | Gate (on: `WindowMode` set) |

### Widescreen and HUD (`FovMode`, `FovScale`, `HudScale`)

Implemented in `src/mod/widescreen_hooks.cpp` (2026-10-29) without function replacements: #8 Before; #9 the `jb` at
`0x5e3feb` made `jmp` (FovMode=auto); #10 the vf97 call at `0x6bfe42` redirected; #11 `fld [edx+0x104]` / `fmul 0.5` at
`0x6c01d1` replaced by a thunk that leaves the level-of-detail half angle on the x87 stack; #12 After; #13 the vf85 calls
of mode 1 (`0x436e71`) and mode 2 (`0x436f0b`) redirected; #15 / #16 their `_ftol` calls (`0x4bb677`, `0x4bbdba`)
retargeted to a thunk that adjusts the width; #17 After (Init reads +0xc50/+0xc54 only at its start); #18 the vf66 call
at `0x588bfa` redirected; #19 Before (the cursor clamped to the zoomed part first, inside the original's own clamp);
#20 After (both branches write the line heights and do not read them again); #21 the screen-height load at `0x56a986`
replaced by a thunk; #22 Before (a moved copy of the position handed to the original).


| # | Original | Change | Form |
|---|---|---|---|
| 8 | `ZRenderWintel::AspectRatio` `0x6ce7d0` | Hor+: 1.0 (square pixels) | Before (answer 1.0f, skip) |
| 9 | `ZRenderD3D::Init` `0x5e3740` | Hor+: not the game's own three-screen mode (aspect ≥ 3:1) | After (reset the wide flag `m_83` when Hor+; verify that the slot call with 0 undoes it) or Gate |
| 10 | `ZViewBase::CameraVisibility` `0x6bfde0` | the camera's vf97 (view set-up) with Hor+ width/height/aspect | Gate, or Before on the camera classes' vf97 implementation(s) - vf97 is called only from here in the hand-written code; check the generated code before choosing |
| 11 | `ZViewBase::TraverseRooms` `0x6c01c0` | LOD scale from 4:3's field of view under Hor+ | Gate |
| 12 | `Frustum::FromCamera` `0x623720` | `WidescreenFrustum` on the result | After |
| 42 | `ZRenderD3D::Present` `0x5e6da0` | `FpsLimit` on the original D3D8 path (a frame the Vulkan renderer paced is not paced again); the test build's late self-tests | After |
| 41 | `ZViewDraw::SetViewportFor` `0x6bb180` | `HudScale`: the viewport of a 2D camera drawing into part of the screen (a menu's list) s times as large about the middle (`WidescreenZoomArea`) | After (renderer vf73 again) |
| 13 | `ZCAMERA::Load` `0x436cd0` | letterbox bars for wide screens, field `+0x17c` | Gate |
| 14 | `ZCAMERA_MainCameraControl::Update` `0x4c18a0` | see #22 (same function) | - |
| 15 | `ZFRAME::Build` `0x4bb510` | frame width under `HudScale` | Gate |
| 16 | `ZCUSTOMFRAME::BuildCustom` `0x4bbc30` | the same | Gate |
| 17 | `ZOnScreenDisplay::Init` `0x5878c0` | HUD laid out on a smaller screen (`+0xc50/+0xc54/+0xc90`), HUD parts registered | Gate, or After if the rest of `Init` does not read those fields (verify) |
| 18 | `ZOnScreenDisplay::Layout` `0x5888c0` | action display placed in the real layout | Gate |
| 19 | `ZWINDOWS::SetCursor` `0x4b7970` | cursor range of the zoomed screen; the cursor object not anchored | Gate |
| 20 | `ZWINGROUP_ActionDisplay::Update` `0x54f060` | action text centred in the larger bar (nudge) | Gate |
| 21 | `ZWINGROUP_ItemCircle::Turn` `0x56a970` | inventory ring tilted for the zoomed height | Gate |
| 22 | `ZWINOBJ::Place` `0x4b4660` (2D objects' vf77) | edge anchoring of 2D objects | Gate (the hand-written version is in `game-touchpoints.patch`, `src/game/zwinobj.cpp`) |

### Graphics beyond the menu

Implemented in `src/mod/graphics_hooks.cpp` (2026-10-29) without function replacements: #23 the far-plane call at
`0x4c1a06` redirected to a function that scales and calls vf76; #24 the table at `0x73da50` (3 x 8 floats, read only by
`ZRender::Vf12`) scaled once at start; #26-#28 the float operands `[0x71290c]` (1000), `[0x73d5a8]` (0.21333) and
`[0x72b3fc]` (1/300) of the instructions at `0x6b81e5`, `0x6b8205`, `0x6b7f46`, `0x6b7f4c`, `0x5ea8f6`, `0x5ea8fc` pointed at
scaled copies; #29 only the first `push 0x80` pair (the second, `0x5e4896`, is the 8x8 font texture); #30 a Before hook
that fills the record's head as the original does first; #43 (2026-12-07) the two `push 0.95f` of the overlay's
depth quad set to 0.9999 and the depth of field's screen quad depth-tested (see the row).


| # | Original | Setting | Change | Form |
|---|---|---|---|---|
| 23 | `ZCAMERA_MainCameraControl::Update` `0x4c18a0` | `DrawDistanceScale` | main view's far plane (view vf76) × scale | After (set vf76 again; verify nothing in between reads it) or Gate |
| 24 | `ZRender::Vf12` `0x6ca710` | `LodDistanceScale` | LOD thresholds × scale | Gate (or Data, if the thresholds are a static table - verify) |
| 25 | `ZDrawBase::ShadowPass` `0x6b7d80` | `MaxShadows` | caster limit 8 → N | Patch: `mov dword ptr [esp+0x18], 8` at `0x6b7ea9` (imm32) |
| 26 | `ZDrawBase::ShadowPass` `0x6b7d80` | `ShadowDistanceScale` | priority distance 1000 × s, fade 300 × s | Gate (on: scale ≠ 1) |
| 27 | `ZDrawBase::WithinDetailRange` `0x6b81a0` | `ShadowDistanceScale` | 1000 × s | Gate |
| 28 | `ZRenderD3D::SetProjectedLight` `0x5ea350` | `ShadowDistanceScale` | fade range × s | Gate |
| 29 | `ZRenderD3D::CreateResources` `0x5e4400` | `ShadowMapSize` | shadow maps 128 → N | Patch: `push 0x80` (imm32) at `0x5e4774`, `0x5e4779` |
| 30 | `D3DTextures::Register` `0x5ef390`, `D3DTextures::Clear` `0x5ee8f0` | `TextureOverride` | a colour texture replaced from a PNG/TGA/BMP before the game's conversion; Clear (every record released, each scene load) takes the overrides out of `TextureOverrideBudgetMB` | Before (answer and skip when replaced); After |
| 43 | `ZPostFilterD3D::Render` `0x5dcb20`, `DrawScreenQuad2` `0x5dbb30` (called only by `ZPass` mode 1) | `WeaponDepthFix` | the overlay's depth quad 0.95 → 0.9999; the depth of field's quad at 0.9998 with ZFUNC LESSEQUAL, so the first-person objects stay sharp | Patch: `push 0x3f733333` (imm32) at `0x5dcfc1`, `0x5ddbc5` (not the target copy at `0x5dd6d0`); Gate on `DrawScreenQuad2` (on: an overlay was drawn after the scene) |

### Input, gamepad, rumble

Implemented in `src/mod/gamepad_hooks.cpp` (2026-10-29): #32 as Before on `0x408aa0` plus After on its pad read
`0x408850` (pad 3), #35 as Before on sys vf46 `0x41ee80` (the system interface's vtable `0x70eac8`).


| # | Original | Setting | Change | Form |
|---|---|---|---|---|
| 31 | `InputPadKeys` `0x411f90` | `Gamepad` | `GamepadFrame()` at the start (SDL pump, look movement added to the mouse) | Before |
| 32 | `ActionMapUpdate` `0x408aa0` | `Gamepad` | `GamepadKeys(..., false)` before the keyboard/mouse reads, `GamepadKeys(..., true)` after the four pad reads | Gate (or Before on `0x4083d0` / After on the 4th `0x408850` call - fragile) |
| 33 | `JoystickOpen` `0x412ac0` | `Gamepad` | no exclusive DirectInput joystick when the pad is SDL's | Before (answer 0, skip) |
| 34 | `ZSysInput::PadEffect` `0x410b50`, `PadEffectAt` `0x410b80`, `PadStop` `0x410bd0`, `PadWhilePaused` `0x410c00`, `PadsStop` `0x410c80` | `Gamepad`, `GamepadRumble` | the game's vibration to SDL rumble (the original drops it: its DI feedback object queues the kind's address) | Gate (on: `Gamepad=1`) ×5 |
| 35 | `SysInit` `0x41c820` | `GamepadRumble` | `GamepadVibrationOption()` after sys vf81/vf82, before vf46 (the game resets VibrationMode at every start) | After on sys vf82, or After `SysInit` if nothing in between reads the option (verify) |
| 40 | `ZWINGROUP_CUI::Update` `0x559ae0` | `Gamepad` | `GamepadInventoryRing()`: the inventory ring open (+0xcaa bit 2), left / right mirrored there | Before |

### Saves, keys

Correction (2026-10-29): the PC game's saves are `<game>\Save\<slot>.blap` (Profile's SaveFile `0x575670`) with the
sections `<slot>.1` .. `.3` (the section store), the folder from the system's vf70 `0x4142a0`. ZSysFile's
`Savegame\<name>\savedata.bin` functions (#37 below) are not used by the PC game - the combined build's SaveDir and
SaveBackups had no effect. The mod (`src/mod/save_hooks.cpp`): SaveDir replaces vf70 `0x4142a0`; SaveBackups is a Before
on `ZEngineDataBase::SaveGame` `0x4218b0` (a save's first write) rotating the slot's four files. #38 / #39 and the
display hooks: `src/mod/window_hooks.cpp`.


| # | Original | Setting | Change | Form |
|---|---|---|---|---|
| 36 | `ZSysFile::SaveSavegame` `0x40fba0` | `SaveBackups` | `.bak1..3` of the previous `savedata.bin` | Before |
| 37 | `ZSysFile::SaveSavegame` `0x40fba0`, `EnumerateSavegames` `0x40fce0`, `TouchSavegameSize` `0x40fde0`, `SavegameSize` `0x40ff00`, `DeleteSavegame` `0x410030` | `SaveDir` | savegame root other than `<game>\Savegame\` | Gate ×5 (on: `SaveDir` set); verify the load path uses one of these |
| 38 | `ZRenderWintel::HandleMessage` `0x6d0440` | hotkeys (F5/F9 `SaveMenuKeys`, F8 overlay, F10, F12) | `ModernHotkey` first; consumed keys do not reach the game | Before (answer 0, skip when consumed) |
| 39 | `ZWINDOW_IngameMenu::HandleMessage` `0x566640` | `SaveMenuKeys` | after the show message: the pending Save (2) / Load (3) button pressed | After |
| 40 | F10 HUD toggle (console `disableCUI` / `enableCUI`), F12 screenshot (renderer back buffer), F5/F9 (message send `0x43fce0`, registry `0x427970`) | - | game functions called | Call |

### Sound

| # | Original | Setting | Change | Form |
|---|---|---|---|---|
| 41 | import slot `0x70d01c` (`eax.dll` ordinal 6, `EAXDirectSoundCreate8`) | `Audio=OpenAL` | DSOAL (`dsoal.dll` → `dsoal-aldrv.dll`, OpenAL Soft) | Import (exists: `audio.cpp`) |

## Summary

| Form | Count |
|---|---|
| Import | 2 |
| Data | 1 |
| Patch | 3 settings (7 instructions) |
| Before | 7 |
| After | 4-6 (some "verify" may turn into Gate) |
| Gate | about 28 functions (10 of them the tiny pad-feedback and savegame functions) |
| Call | everything else in `src/modern/` |

Every Gate needs the reimplemented function in the mod: about 28 functions (with their small helpers: `Field` /
`At`, `CallVirtual`, `OrigFn`, a few engine structs). With the feature off they are never called, so the game runs
the original code there.
