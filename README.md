# ReContracts

A modernisation mod for **Hitman: Contracts** (PC, GOG build of 29 April 2004): one DLL (`dinput8.dll`) that the
unchanged original game loads from its folder. Vulkan rendering, widescreen, gamepad with rumble, EAX sound without
EAX hardware, and more - each feature opt-in, the original game untouched on disk.

**ReContracts contains no game files. You need your own copy of Hitman: Contracts.**

## Features

All opt-in through `ReContracts.ini` (the release package brings sensible defaults); without a key the game behaves
as the original.

- **Rendering:** a Vulkan renderer for the game's Direct3D 8 path (SDL3 GPU) - MSAA, anisotropic filtering, VSync,
  FPS limit, render scale, FXAA, CAS sharpening, borderless and windowed modes, an in-game settings overlay (F8, or
  Back + Start on the gamepad).
- **Widescreen:** Hor+ field of view for any aspect ratio, HUD and menu scaling for high resolutions.
- **Graphics beyond the menu:** draw and LOD distance, shadow map size, shadow casters, shadow distance, soft shadows;
  texture overrides for HD packs.
- **Sound:** EAX 3 reverb and occlusion without EAX hardware through DSOAL + OpenAL Soft, optional HRTF for
  headphones.
- **Controls:** gamepads through SDL3 on the game's own bindings (Xbox, PlayStation, Switch, Steam Deck), look speed in
  degrees per second, rumble from the game's vibration effects, gyro aiming.
- **Comfort:** F5 / F9 open the game's Save / Load window, F10 hides the HUD, F12 takes a screenshot; save backups,
  crash dumps and a safe mode; a settings window that doubles as a start window (Play / Settings / Quit, gamepad
  operable) - handy on the Steam Deck.
- **Fixes of the original:** the game starts on displays without a 1024x768 mode (`Resolution=auto`); with the
  highest post filter the first-person weapon is no longer blurred into the sky (`WeaponDepthFix`).

## Requirements

- Hitman: Contracts, **GOG build** of 29 April 2004. The mod checks the build at start; with another one it stays off
  and the game runs unchanged. **The Steam release is not supported:** it is a later build (December 2013) with all of
  the game's code in other places.
- Windows 10/11, or a Steam Deck / Linux with Proton 10. A Vulkan-capable GPU is recommended; without Vulkan the mod
  falls back to the game's original Direct3D 8 path.

## Install

Download `ReContracts-v<version>-win32.zip` from the [releases](../../releases) and follow [INSTALL.md](INSTALL.md). In
short:

- **Windows:** unpack, then `powershell -ExecutionPolicy Bypass -File .\install-windows.ps1 -GameDir "C:\GOG Games\Hitman Contracts"`.
- **Steam Deck / Linux:** `sh ./install-deck.sh --game-dir "$HOME/Games/HitmanContracts"`, then the launch option
  `WINEDLLOVERRIDES="dinput8=n,b" %command%` on the game's (non-Steam) shortcut.

The binaries are **not code-signed**. Windows SmartScreen may warn when you first start `ReContractsSettings.exe` or
`ReContractsConfig.exe` ("Windows protected your PC" - *More info* -> *Run anyway*). Each release lists the SHA-256
of its files (`SHA256SUMS`), and from 1.0.0 on (the first release built by the release workflow) the zip carries a build
provenance attestation
(`gh attestation verify ReContracts-v<version>-win32.zip -R bassobr/ReContracts`) - see [SECURITY.md](SECURITY.md).

Settings: `ReContractsSettings.exe` next to the game, the in-game overlay, or `ReContracts.ini` by hand - every key
is described in [docs/MODERN.md](docs/MODERN.md). Known limitations: [CHANGELOG.md](CHANGELOG.md).

## Build from source

The mod is a 32-bit Windows build. On macOS (Apple silicon) `tools/setup-toolchain.sh` puts LLVM (clang-cl), CMake,
Ninja, `glslc` and the Windows SDK / CRT (through xwin, accepting Microsoft's licence) into `.toolchain/` inside the
repository; `rm -rf .toolchain` removes all of it. Elsewhere use any clang-cl or MSVC toolchain for x86 Windows.

```sh
tools/setup-toolchain.sh          # once
. .toolchain/env.sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/clang-cl-xwin-x86.cmake
cmake --build build
packaging/package.sh              # dist/ReContracts-v<version>-win32.zip
```

The build also makes `build/tests/dinput8.dll`, the mod with the features' self-tests (`src/modern/*_selftest.cpp`).
`tools/selftests.sh` runs them in the game on a Windows device over SSH (`RECONTRACTS_WIN_HOST`,
`RECONTRACTS_WIN_USER`) or with `--deck` on a Steam Deck (`RECONTRACTS_DECK_HOST`), without `ReContracts.ini` and
with the package's.

## Documentation

- [INSTALL.md](INSTALL.md): installation, settings, troubleshooting.
- [docs/MODERN.md](docs/MODERN.md): every setting and how each feature works.
- [docs/HOOK_INVENTORY.md](docs/HOOK_INVENTORY.md): every place the mod hooks or patches the game.
- [CHANGELOG.md](CHANGELOG.md), [docs/ROADMAP.md](docs/ROADMAP.md): releases and what is next.
- [docs/RELEASE_CHECKLIST.md](docs/RELEASE_CHECKLIST.md), `packaging/`: how a release is made.
- [CONTRIBUTING.md](CONTRIBUTING.md): bug reports, the ground rules for changes, building and testing.

## Licence and legal

ReContracts is released under the [MIT licence](LICENSE). Third-party components keep their own licences
([THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), `licenses/`); the sources of the LGPL audio DLLs are attached to
every release.

Not affiliated with or endorsed by IO Interactive, Eidos, Square Enix or GOG. "Hitman" is named only to identify the
game the mod works with. See [docs/LEGAL.md](docs/LEGAL.md); security reports: [SECURITY.md](SECURITY.md).
