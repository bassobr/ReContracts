# Contributing to ReContracts

Thanks for your interest. Bug reports with a `ReContracts.log` help the most - please use the issue templates.

## Ground rules

- **No game files.** Do not add or attach anything from Hitman: Contracts (executables, scenes, textures, sounds,
  extracted data). Texture packs and the like belong to their authors' own distribution, built from their own copy.
- **Opt-in.** Every feature is a key in `ReContracts.ini`; without the key the game runs its original code there.
  Name the key, its default (the original behaviour) and its range in `src/modern/config.cpp`, and describe it in
  `docs/MODERN.md`.
- **Hooks are documented.** A new hook or byte patch on the game gets a row in `docs/HOOK_INVENTORY.md` (original
  address, setting, change, form). Byte patches check the bytes they expect before writing (`PatchBytes`).
- **Self-tests.** A feature comes with a self-test in `src/modern/*_selftest.cpp` that runs in the game with the test
  build (`build/tests/dinput8.dll`) - with the feature off it must leave the original alone.
- **English** in code, comments, documentation and commit messages.
- **Licences.** Your contribution is under the MIT licence (`LICENSE`). Third-party code only under a licence that
  allows this (zlib / MIT / BSD; LGPL only as a separate DLL), listed in `THIRD_PARTY_NOTICES.md` with its text in
  `licenses/`.

## Building and testing

See "Build from source" in `README.md`. Before a pull request:

```sh
cmake --build build
tools/selftests.sh            # on a Windows test device (RECONTRACTS_WIN_HOST / RECONTRACTS_WIN_USER)
tools/selftests.sh --deck     # or on a Steam Deck (RECONTRACTS_DECK_HOST)
```

Both runs - without `ReContracts.ini` and with the package's - must report all self-tests passed. Say in the pull
request what you tested it on (device, GPU, resolution, renderer).
