# Roadmap: ReContracts

The mod DLL (`dinput8.dll`) next to the unchanged original game: every feature an opt-in key of `ReContracts.ini`,
the original behaviour without it. Releases: `CHANGELOG.md`.

## Where it stands (0.4.0-beta.1, the first public release)

- Features: Vulkan renderer for the game's D3D8 path (MSAA, anisotropy, render scale, FXAA / CAS, borderless and
  windowed), Hor+ widescreen and HUD scaling, graphics beyond the menu, EAX through DSOAL + OpenAL Soft (HRTF),
  SDL3 gamepad with rumble and gyro, settings overlay (F8 / Back + Start), the settings window and start window
  (`ReContractsSettings.exe`), save menus on F5 / F9, save backups, crash dumps and safe mode, installers for
  Windows and the Steam Deck. `WeaponDepthFix` fixes the original's depth of field blurring the first-person weapon.
- How each feature reaches into the game: `docs/HOOK_INVENTORY.md`; every setting: `docs/MODERN.md`.
- Checked on 2026-12-07: Windows 11 (ROG Ally X, AMD, 1920x1080) and the Steam Deck
  (Proton 10) - all 24 self-tests without `ReContracts.ini` and with the package's; on Windows the release DLL
  without it: 0 hooks, 0 patches. On the Deck C01-2 played through the Steam shortcut with the start window, the
  gamepad and maximum game graphics.

## Next

1. Tests beyond the two devices so far: a level played on Windows with saves and the keys; install and uninstall on
   a clean Windows (a foreign `dinput8.dll` kept and restored); more GPUs, resolutions and pads (the matrix in
   `docs/RELEASE_CHECKLIST.md`).
2. Feedback from players: issues on GitHub.

## Known open points of the features

- The graphics menu's five-entry resolution table: displays whose width is not in it (3440) render correctly but the
  menu does not name the mode.
- `Gamepad_probe_raw` (a test-only rumble probe) can log a foreign-module fault on the Deck; normal play is clean.
- The original game alone, without the mod's `Resolution=auto`, ends at once on devices whose driver offers no
  1024x768 (seen on the ROG Ally X).

## Rules

- Modern features are settings in `ReContracts.ini`; without a key the game runs its original code there.
- Third-party code only under a licence that allows publishing (zlib / MIT / BSD; LGPL only as a separate DLL).
- Device tests through `tools/wintest.sh` / `tools/selftests.sh` (Windows: `RECONTRACTS_WIN_HOST`,
  `RECONTRACTS_WIN_USER`) and `tools/deck.sh` (`RECONTRACTS_DECK_HOST`), one run per device at a time; the Deck only
  when its owner has freed it (deck.sh ends a running game).
