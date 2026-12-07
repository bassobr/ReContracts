# Release checklist

Use this before every release.

## 0. Ground rules (decided 2026-12-07)

- Public repository and public binary release on GitHub; MIT licence (`LICENSE`); no code signing (SmartScreen is
  explained in `README.md` and `INSTALL.md`); requests of rights holders through GitHub - the repository is taken
  offline while they are looked at (`docs/LEGAL.md`).
- Every release: no game files or extracted assets in the package (`packaging/verify-package.sh` passes);
  `LICENSE`, `THIRD_PARTY_NOTICES.md`, `licenses/` current; the LGPL sources of DSOAL and OpenAL Soft (upstream
  archives, OpenAL Soft's build patch) attached to the release.

## 1. Code and repository

- [ ] Working tree clean; `git status` empty.
- [ ] `main` = `origin/main`.
- [ ] `VERSION` updated; `CHANGELOG.md` has the release entry; release tag prepared.
- [ ] On the release commit, Windows and the Steam Deck: without `ReContracts.ini` 0 hooks and the original picture;
  with the package's settings every `patch:` applied (no `not applied` / `not hooked` line), a level played with
  gamepad, saves and the keys; no `fault` line, no crash dump.

## 2. Package

- [ ] `packaging/package.sh` on a clean tree; output in `dist/`.
- [ ] `packaging/verify-package.sh dist/ReContracts-v<version>-win32.zip` passes.
- [ ] Package contains:
  - `dinput8.dll`, `ReContractsSettings.exe`, `ReContractsConfig.exe`, `ReContracts.ini`, `install-windows.ps1`,
    `install-deck.sh`,
    `README.txt`, `INSTALL.md`, `CHANGELOG.md`, `LICENSE`, `THIRD_PARTY_NOTICES.md`, `licenses/`, `dsoal.dll`,
    `dsoal-aldrv.dll`, `SHA256SUMS`.
  - No `HitmanContracts.exe`, no scenes/movies/game DLLs, no maps/logs/test output.
- [ ] `SHA256SUMS` verified after extraction.
- [ ] Package size and contents reviewed manually.

## 3. Clean-machine test matrix

| Area | Cases |
|---|---|
| OS | Windows 10 22H2, Windows 11 (fresh VM without dev tools) |
| GPU | NVIDIA, AMD, Intel integrated; Vulkan driver current |
| Resolution | 1920x1080, 2560x1440, 3440x1440, 3840x2160; 16:9, 16:10, 21:9, 4:3 |
| Renderer | `Renderer=Vulkan` and original D3D8 fallback |
| Game | Fresh GOG install, existing saves, wrong build (the mod stays off, log line) |
| Input | Keyboard/mouse, Xbox pad, PlayStation pad, Steam Deck/Steam Input; F10/F12 hotkeys |
| Audio | Stereo/5.1/7.1, `Audio=OpenAL` on/off, `UseEAX` 1/0 |
| Modern display | `Resolution=auto`, borderless/windowed, `RenderScale` 50/200, `Upscaler` linear/bicubic/cas, FXAA |
| Renderer fallback | `Renderer=Auto` with Vulkan present and with Vulkan disabled/`--safe-mode` |
| Saves | New save, load, overwrite (backup `.bak1..3`), custom `SaveDir`, F5 / F9 |
| Texture override | One colour texture replaced by a user PNG/TGA; no pack leaves the original bit-identical |
| Deck | Steam launch option `WINEDLLOVERRIDES`, Proton 10, Vulkan and D3D fallback, sleep/resume |
| Security | SmartScreen, Defender/third-party AV, no false-positive crash |

- [ ] No test uses the developer's `C:\ReContracts` layout except where explicitly documented.
- [ ] Install and uninstall scripts checked on a clean machine (a foreign `dinput8.dll` kept and restored).

## 4. Signing and distribution

- [ ] Release notes include known limitations and the exact supported GOG build.
- [ ] Download page/README states: no game files; bring your own copy; not affiliated.
- [ ] `VERSION`, tag and package name agree.
- [ ] Tag `v<VERSION>` pushed; the Release workflow created a draft release (zip, LGPL sources, `SHA256SUMS`,
  provenance attestation, notes from `CHANGELOG.md`); the draft reviewed on GitHub, then published
  (`gh release edit v<VERSION> --draft=false`).

## 5. Post-release

- [ ] Tag and release assets archived.
- [ ] `CHANGELOG.md` next version started.
- [ ] Support instructions (log/error.log/version) checked.
- [ ] Known-issues list updated.
