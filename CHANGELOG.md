# Changelog

## 1.0.1 (not released)

- **Steam release:** checked against the Steam version of Hitman: Contracts (app 247430). It is a later build
  (December 2013) with all of the game's code at other addresses, so the mod stays off with it, as designed - the
  game runs unchanged, `ReContracts.log` says so. The installers no longer pick it by mistake: without a game folder
  given they prefer an installation with the supported GOG build (the Steam Deck installer looked in Steam's folder
  first), and they warn when the chosen one is another build.

## 1.0.0 (2026-12-07)

The first stable release: the fixes of a code review of every source file, and releases built, checked and attested
by GitHub Actions.

- **Full screen in the right place:** with `WindowMode=fullscreen` and no `Monitor=N`, the window took the windowed
  mode's position instead of the screen's corner, so the picture could sit shifted or partly on another monitor.
- **`WindowTopmost` works:** it never changed anything (Windows ignores that style through SetWindowLong), and the
  Vulkan renderer made every full-screen window topmost whatever the setting said.
- **Safe mode after a crash:** `ReContractsSettings.exe` (the Steam start window) and `ReContractsConfig.exe` removed
  the crash marker before the game could see it, so the next start ran the failing settings again instead of safe
  mode. Only the game reads the marker now.
- **Vulkan renderer, rare garbled geometry:** when the transfer buffer filled up between a draw's vertices and its
  indices (most likely while a level loads), the draw's vertices were lost. A draw now reserves room for both.
- **Vulkan renderer, partial clears:** a clear of part of the screen went through a game pixel shader that was still
  bound, filling the area with texture colours instead of the clear colour.
- **HD texture packs across levels:** `TextureOverrideBudgetMB` counted every override ever loaded, so after a few
  levels every override was refused. The textures the game frees at a scene load now leave the count.
- **F8 overlay:** `ShadowMapSize` and `Anisotropy` step through their valid values (128 ... 2048, 0 / 2 / 4 / 8 / 16);
  shadow maps could not be made smaller there before. Settings the game reads at start are marked as needing a
  restart - the overlay said several of them applied at once.
- **`SaveDir` that cannot be created:** saves fall back to the user's local application data, then to the game's own
  `Save` folder (before: a `Savegame` folder the game does not use, or the unusable path itself without
  `LOCALAPPDATA`, as under some Proton prefixes).
- **Integer settings are decimal:** `08` was read as 0 and `010` as 8; hexadecimal still works with `0x`.
- **Releases:** built by GitHub Actions from the version tag, with `SHA256SUMS` of the release files and a build
  provenance attestation (`gh attestation verify`); the package is now `ReContracts-v<version>-win32.zip`.

## 0.4.0-beta.1 (2026-12-07) - first public release

The features as a mod DLL: `dinput8.dll` next to the unchanged `HitmanContracts.exe`. The game's own code runs
everywhere except at the hooked places (docs/HOOK_INVENTORY.md). The features were first built inside the author's
reimplementation of the game, as its own executable (unpublished versions 0.1 to 0.3); the lists below name what
changed against those.

### Added
- Gamepad: Back + Start opens the in-game settings overlay (Vulkan) and the pad drives it (dpad / stick, A, LB / RB,
  B closes); the game gets nothing from the pad meanwhile.
- `ReContractsSettings.exe`: the main settings in a window - grouped, described, the presets; writes only what
  changed, checked as the mod reads it (one code path with ReContractsConfig). Mouse, keyboard or gamepad (SDL3:
  up / down, left / right, A, Start saves, B closes, X / Y presets; message boxes answered by A / B). The presets
  also set `SaveMenuKeys`.
- `ReContractsSettings.exe` as the game's start window: started by Steam (or with `--launcher`) it offers Play,
  Settings and Quit, pad-operable; Play starts `HitmanContracts.exe` with the launch options and waits for it. On the
  Steam Deck one shortcut gives the game and its settings.
- Gamepad: a layer of its own in the inventory ring (`Ring_<control>`): b closes it, dpdown drops the item, left /
  right as on screen.
- Gamepad: held bindings (`Hold_<control>`, `GamepadHoldTime`); back held opens the briefing (pads without a Share
  button, the Steam Deck), pressed briefly the map as before.
- `Monitor=N`: the game on Windows' display N (borderless / windowed, the Vulkan renderer's full screen,
  `Resolution=auto`, the graphics menu's modes).
- `AudioHRTF=1`: headphone 3D sound through OpenAL Soft's HRTF (with `Audio=OpenAL`).
- `WeaponDepthFix=1` (on in the package's settings and the presets but `original`): a fix of the original game - with
  its highest post filter (`PostFilterLOD 2`) the depth of field took the first-person weapon for the sky behind it
  and blurred it: looking up, the gun's upper parts showed bluish, as if the sky shone through. The depth of field
  now leaves the weapon and arms sharp. Any renderer.

### Changed
- Install: copy the mod next to the game (`install-windows.ps1`, `install-deck.sh`, with uninstall); Proton needs the
  launch option `WINEDLLOVERRIDES="dinput8=n,b" %command%`.
- Without `ReContracts.ini` the mod installs nothing (0 hooks); the keys F8 / F10 / F12 need an ini.
- MinHook 1.3.4 (BSD-2-Clause) for the detours.
- Self-tests: a test build of the mod (`build/tests/dinput8.dll`, `tools/selftests.sh`) runs the features' 20
  self-tests in the game (Windows, `--deck` on the Steam Deck); the release DLL has none.

### Fixed
- `FpsLimit` now paces every renderer: with `Renderer=Auto` fallen back to the original D3D8 path (no Vulkan driver)
  the game ran uncapped on fast monitors (its enemies aim wildly past 60 fps).
- `HudScale`: the load menu's list of saves showed only a narrow strip at 3440x1440 - a 2D camera drawing into part of
  the screen now gets its viewport as large as the zoomed menu has it.
- `FpsLimit=60` in the package's settings and the Deck's (was 90 there, none elsewhere): above 60 fps the game's
  enemies aim wildly - its logic runs per frame (seen at 120 Hz with VSync).
- Gamepad: dpup closes the inventory ring again without choosing an item (the ring pauses the scene, so the pad sends
  the menu keys there: now K_UP+K_T, K_T being the ring's second close key); the right stick aims the sniper scope up
  and down too (the scope reads the mouse's sum, not its move); left / right in the ring no longer turn it the other
  way (the game's left arrow means the next item there).
- `SaveDir` and `SaveBackups` now act on the game's real saves (`Save\<slot>.blap` with `.1` .. `.3`); before they hooked
  functions the PC game does not use and had no effect.

### Known limitations
- Only the GOG build of 29 April 2004 is accepted (timestamp `0x4091141b`, `SizeOfImage 0x4c4000`); with another build
  the mod stays off and the game runs unchanged.
- Windows 32-bit DLLs; on the Steam Deck / Linux through Proton (launch option `WINEDLLOVERRIDES="dinput8=n,b"`).
- The original game alone ends at once in its own fullscreen mode on devices whose driver offers no 1024x768 (seen on
  the ROG Ally X); `Resolution=auto` (the package's setting) avoids it.
- The graphics menu names only its five resolutions; other display widths (3440) render correctly but are not named.
- The Steam Deck's haptics are weak: rumble works but is subtle.
- No code signing: Windows SmartScreen may warn about the settings tool.
