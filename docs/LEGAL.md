# Legal notes

This is not legal advice; it describes how ReContracts is set up.

## No game files

- The repository and the release packages contain **no** files from Hitman: Contracts: no executable, scenes, movies,
  textures, sounds, DLLs or extracted data.
- Users supply their own legally acquired copy (the GOG build of 29 April 2004). The mod goes beside its
  `HitmanContracts.exe` and changes none of its files on disk; its changes exist only in memory while the game runs,
  and only for the features `ReContracts.ini` turns on.
- The build check rejects other versions of the game; it does not grant any rights.

## The mod itself

- ReContracts is its author's own code under the MIT licence (`LICENSE`). Its hooks name addresses of the game's
  functions and data, and a few places are rewritten from their reverse-engineered behaviour - the usual model of
  fix and enhancement mods for older PC games.
- Reverse engineering and the distribution of mods may be restricted by the game's licence and by local law; users and
  contributors are responsible for their own use.
- Not affiliated with or endorsed by IO Interactive, Eidos, Square Enix or GOG. "Hitman" is named only to identify the
  game the mod works with; no logos, cover art or other marks of the game are used.

## Third-party components

- SDL3 (zlib), MinHook 1.3.4 with HDE32 (BSD), stb_image 2.30 (public domain / MIT): statically linked into the mod.
- DSOAL (LGPL-2.1) and OpenAL Soft 1.25.2 (LGPL-2.0): the separate, replaceable `dsoal.dll` and `dsoal-aldrv.dll`.
  Their complete corresponding source (upstream archives, plus the build-only patch for OpenAL Soft) is attached to
  every GitHub release.
- Details: `THIRD_PARTY_NOTICES.md`, licence texts in `licenses/`.

## Rights holders

A rights holder who objects to the project can contact the maintainer through GitHub (an issue, or GitHub's private
reporting under Security). The repository will then be taken offline while the request is looked at.
