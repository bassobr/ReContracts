# ReContracts - installation

The mod is a `dinput8.dll` that the unchanged *Hitman: Contracts* (GOG build of 29 April 2004) loads from its own
folder. It contains **no game files** and changes none of them; you need your own legally acquired copy of the game.

## Requirements

- Windows 10/11 (64-bit; the game is 32-bit) or a Steam Deck / Linux with Proton.
- The **GOG build** of Hitman: Contracts from 29 April 2004. The mod checks it at start (timestamp `0x4091141b`, image
  size `0x4c4000`); with another build it stays off and the game runs unchanged. The Steam release (app 247430) is
  such another build - a rebuild of December 2013 (timestamp `0x52b2d458`) with all of the game's code at other
  addresses - and is not supported; the installers warn when they find it and prefer a GOG installation.
- A Vulkan-capable GPU and driver is recommended; the default `Renderer=Auto` falls back to the original D3D8 path and
  logs it if Vulkan is unavailable.

## Files

```
<your game folder>\
  HitmanContracts.exe        (the game, unchanged)
  ...                        (the rest of your installation)
  dinput8.dll                <- the mod
  dsoal.dll                  <- EAX / 3D sound (optional, Audio=OpenAL)
  dsoal-aldrv.dll
  ReContractsSettings.exe    <- the settings in a window (optional)
  ReContractsConfig.exe      <- edits / checks ReContracts.ini on the command line (optional)
  ReContracts.ini            <- the mod's settings
  ReContracts.log            (written at every start)
  Screenshots\               (F12)
  Textures\                  (optional: your HD texture pack)
```

## Install

### Windows

Unpack the package anywhere and run in PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 -GameDir "C:\GOG Games\Hitman Contracts"
```

Without `-GameDir` the script looks in the usual GOG / Steam folders. It copies the files above next to
`HitmanContracts.exe`, keeps an existing foreign `dinput8.dll` as `dinput8.dll.before-mod`, and writes
`ReContracts.ini` only if there is none. `-DryRun` shows what it would do.

Manually: copy `dinput8.dll`, `dsoal.dll`, `dsoal-aldrv.dll`, `ReContractsSettings.exe`, `ReContractsConfig.exe` and
`ReContracts.ini` next to `HitmanContracts.exe`.

Then start the game as always (GOG Galaxy, Steam, or `HitmanContracts.exe`). `ReContracts.log` next to the game shows
`ReContracts mod: N hooks, M patches in place`.

The files are **not code-signed**. Windows may block the downloaded zip's scripts or programs: if PowerShell refuses
the installer, right-click the zip before unpacking -> *Properties* -> *Unblock*. When SmartScreen shows "Windows
protected your PC" for `ReContractsSettings.exe` or `ReContractsConfig.exe`, choose *More info* -> *Run anyway*.
`SHA256SUMS` in the package lists the checksum of every file; compare with `Get-FileHash <file>` if in doubt.

### Steam Deck / Linux

Copy the package to the Deck and run:

```sh
sh ./install-deck.sh --game-dir "$HOME/Games/HitmanContracts"
```

It copies the files next to `HitmanContracts.exe` and writes the Deck settings (the package's with CAS sharpening).
Then set the game's launch options in Steam (also for a non-Steam shortcut of the GOG game):

```
WINEDLLOVERRIDES="dinput8=n,b" %command%
```

Proton 10 (tested), Steam Input on for the game; `Gamepad=1` is already set. With `Renderer=Auto` no DXVK option is
needed; for `Renderer=D3D` add `PROTON_DXVK_D3D8=1`.

A start window with Play and Settings: set the shortcut's target to `ReContractsSettings.exe` in the game folder
(Properties - Shortcut - Target; the launch options stay). Started by Steam it shows Play (A or Start), Settings (Y;
back to the start window when closed) and Quit (B); Play starts the game with the launch options, and Steam counts it
as running until the game ends. The shortcut keeps its name, so its controller layout and play time stay.

## Settings

`ReContractsSettings.exe` next to the game edits the main settings in a window: grouped (display, picture,
shadows, gamepad, sound, saves), a description of the selected one, the presets (remaster, deck, ultrawide,
original); it writes only what you changed, checked as the mod reads it. Mouse, keyboard or gamepad: up / down move
between the fields, left / right (or A) change the value, Start saves, B closes, X / Y choose / write a preset; a
question is answered with A (yes / OK) or B. On the Steam Deck point the game's shortcut at it for a start window
with Play and Settings (above; also `--launcher` outside Steam), or change settings in the game with the overlay
(Back + Start, below). Or edit `ReContracts.ini` next to the game itself. The
package's defaults:

```
[ReContracts]
ConfigVersion=2
Renderer=Auto
Resolution=auto
WindowMode=borderless
Upscaler=linear
Sharpness=0
PostAA=off
MSAA=4
Anisotropy=16
SaveBackups=1
FovMode=auto
HudScale=auto
Gamepad=1
GamepadRumble=100
Audio=OpenAL
SaveMenuKeys=1
FpsLimit=60
WeaponDepthFix=1
```

- `Renderer=Auto`: Vulkan when available, else the original D3D8 path (logged). `Renderer=Vulkan` / `Renderer=D3D`
  force one. `MSAA=2|4|8`, `Anisotropy=2..16`, `VSync`: Vulkan. `FpsLimit` (every renderer): keep 60 - the game's
  logic runs per frame, and above 60 fps the enemies' aim goes wild.
- `Resolution=auto`: the monitor's mode. `WindowMode=original|fullscreen|borderless|windowed`; `borderless` covers the
  monitor without a display mode change. `Monitor=N`: on Windows' display N (0: the primary). `RenderScale=50..200`,
  `Upscaler=linear|bicubic|cas`, `Sharpness=0..100`, `PostAA=off|fxaa`: the present pass (borderless).
- `FovMode=auto`: Hor+ widescreen (`FovScale` in percent); `HudScale=auto|<percent>`: larger HUD and menus.
- `DrawDistanceScale`, `LodDistanceScale`, `ShadowMapSize`, `MaxShadows`, `ShadowDistanceScale`, `ShadowFilter`:
  graphics beyond the game's menu.
- `WeaponDepthFix=1`: a fix of the original - with the game's highest post filter (`PostFilterLOD 2`) its depth of
  field blurred the first-person weapon in front of the sky (the gun looked see-through, bluish); with the key the
  weapon and arms stay sharp.
- `Gamepad=1`: SDL3 gamepad with rumble (`GamepadRumble=0..200`); `GamepadGyro=1` for gyro aiming.
- `Audio=OpenAL`: EAX 3 / 3D sound through `dsoal.dll` + `dsoal-aldrv.dll` (needs `UseEAX 1` in the game's ini, the
  default). `AudioHRTF=1`: 3D sound for headphones (HRTF).
- `SaveMenuKeys=1`, `SaveBackups=1`, `SaveDir=`: see below. `TextureOverride=1`: HD texture packs.
- Without `ReContracts.ini` the mod changes nothing (the game runs as the original); a feature whose key is missing
  stays original. `ReContractsConfig.exe --list` shows every key with its value and default; `--preset original`
  writes the original behaviour. `docs/MODERN.md` in the source describes each key.

The game's own settings (resolution, details, subtitles, volume) stay in its `HitmanContracts.ini` and its menus.

### Keys and safe mode

With a `ReContracts.ini`:

- **F12**: screenshot into `Screenshots\recontracts_NNNN.bmp`.
- **F10**: HUD and menu overlays off / on.
- **F8**, on the gamepad **Back + Start** (hold Back, press Start): settings overlay (Vulkan; Up/Down, Left/Right,
  PgUp/PgDn, Esc - on the pad dpad or left stick, A, LB/RB, B).
- **F5 / F9** (`SaveMenuKeys=1`): the game's Save / Load window from play.
- `HitmanContracts.exe --safe-mode` ignores every key of the mod for one start (original renderer). After a crash the
  next start is in safe mode once (`SafeModeOnCrash=0` turns that off; delete `ReContracts.crashed` to skip it).

### HD texture packs

`TextureOverride=1`, files named after the game's textures in `Textures\` next to the game (`.png`, `.tga`, `.bmp`).
`TextureOverrideLog=1` lists the names in `ReContracts.log`. Only colour textures are replaced. Build a pack from your
own copy of the game; do not redistribute game assets.

## Saves

The game keeps a save slot as `Save\<slot>.blap` with `<slot>.1` .. `<slot>.3` in its folder.

- `SaveDir=` puts that folder elsewhere (absolute, relative to the game folder, or with `%ENV%` variables); if it is not
  writable, `%LOCALAPPDATA%\ReContracts\Savegame` is used and logged. Copy existing saves over yourself.
- `SaveBackups=1`: before the game saves over a slot, its four files are kept as `.bak1` (older ones rotate to `.bak2`,
  `.bak3`). Saving into a new slot needs no backup.

## Troubleshooting

- **No `ReContracts.log` next to the game**: the DLL is not loaded. On Windows check that `dinput8.dll` is in the
  folder of `HitmanContracts.exe`; under Proton set the `WINEDLLOVERRIDES` launch option.
- **`unsupported HitmanContracts.exe build`** in the log: another version of the game; the mod stays off.
- **Black screen or crash with Vulkan**: update the GPU driver; start with `--safe-mode` or set `Renderer=D3D`.
- **No reverb**: `Audio=OpenAL`, `UseEAX 1`, both `dsoal*.dll` next to the game; `AudioLog=1` writes
  `ReContracts-openal.log` and `ReContracts-dsoal.log`.
- **A setting has no effect**: the `config:` lines at the top of `ReContracts.log` show the effective values, unknown
  keys and clamps; the `patch:` / `hooks:` lines show what was applied (a `not applied` line means the game's bytes
  differ from the supported build).
- **Crash**: with `CrashDump=1` (default) a `ReContracts-*.dmp` is written next to the game; include it, the log, the
  game's `error.log`, OS and GPU / driver in a report.

## Uninstall

`install-windows.ps1 -Uninstall` / `install-deck.sh --uninstall`, or delete `dinput8.dll`, `dsoal.dll`,
`dsoal-aldrv.dll`, `ReContractsSettings.exe` and `ReContractsConfig.exe` (and `ReContracts.ini` if you no longer need
it). Remove the launch option in Steam. The game's own files were never changed.

## Legal

This package contains no game assets and is not affiliated with or endorsed by IO Interactive, Eidos, Square Enix or
GOG. You must own a legal copy of Hitman: Contracts. ReContracts is MIT-licensed (`LICENSE`); third-party
components: `THIRD_PARTY_NOTICES.md` and `licenses/` (the sources of the LGPL audio DLLs are attached to every
release on GitHub). See also `docs/LEGAL.md`.
