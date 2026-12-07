# Packaging

`packaging/package.sh` builds `dist/ReContracts-v<VERSION>-win32.zip` from `build/` and the tracked
release files. It copies **no game files**: only `dinput8.dll`, the settings and configuration tools, the two DSOAL DLLs, the default
`ReContracts.ini`, the installers, the documentation / licences and checksums.

## Build and package

```sh
cmake --build build
packaging/package.sh
packaging/verify-package.sh
```

`package.sh` refuses a dirty working tree; use `--allow-dirty` only for a local test. The version comes from
`VERSION`; the package name and `VERSION` file must agree.

## Release

Releases are built by GitHub Actions (`.github/workflows/release.yml`) from a version tag. After
`docs/RELEASE_CHECKLIST.md` is done (VERSION and the CHANGELOG.md section for the version committed on `main`, CI
green):

```sh
VERSION=$(cat VERSION)
git tag -a v$VERSION -m "ReContracts $VERSION"
git push origin v$VERSION
```

The workflow checks that the tag matches `VERSION`, builds with the pinned toolchain, packages and verifies,
fetches the LGPL sources (`packaging/lgpl-sources.sh`), writes `SHA256SUMS` over the release files, attests the
zip's build provenance and creates a **draft** release with the notes from `tools/release_notes.sh` (the version's
CHANGELOG.md section, install and verify instructions). A version with a suffix (`0.5.0-beta.1`) becomes a
pre-release. Review the draft on GitHub, then publish it: `gh release edit v$VERSION --draft=false`. Release tags
are protected: a pushed tag cannot be moved or deleted.

`packaging/package.sh`, `packaging/verify-package.sh` and `packaging/lgpl-sources.sh` also run locally.
