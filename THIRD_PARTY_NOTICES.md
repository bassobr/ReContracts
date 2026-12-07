# Third-party notices

ReContracts (`dinput8.dll`, `ReContractsSettings.exe`, `ReContractsConfig.exe`) is built with, or ships beside it, the
following third-party components. The full licence texts are in `licenses/`.

## SDL3 3.4.18

- Upstream: <https://github.com/libsdl-org/SDL>, release 3.4.18.
- Licence: zlib (`licenses/SDL3-zlib.txt`), statically linked into `dinput8.dll`.
- Built from the upstream release; no SDL source changes are made by this repository.

## DSOAL (pinned commit)

- Upstream: <https://github.com/kcat/dsoal>, commit `e11128250439d586483ee6598d1670ab52ab5e37`.
- Licence: LGPL-2.1 (`licenses/DSOAL-LGPL-2.1.txt`), shipped as the separate `dsoal.dll`.
- Built unmodified from the pinned source with the toolchain of this repository. The complete corresponding source is
  the upstream commit above, attached to every GitHub release of ReContracts as `dsoal-<commit>-source.tar.gz`; the
  build recipe is in `CMakeLists.txt`.

## OpenAL Soft 1.25.2

- Upstream: <https://github.com/kcat/openal-soft>, release 1.25.2.
- Licence: GNU Library General Public License version 2 (`licenses/OpenAL-Soft-LGPL-2.0.txt`), shipped as the
  separate `dsoal-aldrv.dll`.
- Built from the upstream release with one build-only source change, `licenses/OpenAL-Soft-patch.cmake` (disables a
  clang x86 `nonblocking` attribute that breaks the MSVC STL under clang-cl). The patch is included here; the
  complete corresponding source is the upstream archive plus this patch, both attached to every GitHub release of
  ReContracts (`openal-soft-1.25.2-source.tar.gz`, `OpenAL-Soft-patch.cmake`). The build recipe is in `CMakeLists.txt`.
- `dsoal.dll` and `dsoal-aldrv.dll` are separate, replaceable DLLs; they are not statically linked into
  `dinput8.dll`.

## stb_image 2.30

- Upstream: <https://github.com/nothings/stb>, `stb_image.h` 2.30.
- Licence: public domain / MIT (dual, `licenses/stb_image-public-domain.txt`), statically linked into
  `dinput8.dll` for the optional texture override (PNG/TGA/BMP user textures).
- Only `stb_image.h` is used; no other stb headers are vendored.

## MinHook 1.3.4

- Upstream: <https://github.com/TsudaKageyu/minhook>, release 1.3.4, with the Hacker Disassembler Engine 32 (HDE32).
- Licence: BSD-2-Clause, HDE32 BSD (`licenses/MinHook-BSD-2.txt`, both texts), statically linked into `dinput8.dll` for
  its detours on the game's functions.
- Built unmodified from the upstream release (`CMakeLists.txt`).

## Hitman: Contracts

- The game, its executable, scenes, movies, textures, sounds, DLLs and all other game files are **not** part of this
  repository or its release packages.
- Hitman: Contracts and its assets are the property of their respective owners. Users must supply their own legally
  acquired copy; the mod is installed beside its `HitmanContracts.exe` and changes none of its files.
- See `LICENSE` and `docs/LEGAL.md` for the project's own terms and the legal caveats.
