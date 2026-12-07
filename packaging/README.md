# Packaging

`packaging/package.sh` builds `dist/ReContracts-<VERSION>.zip` from `build/` and the tracked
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

After the package is verified and `docs/RELEASE_CHECKLIST.md` is done:

```sh
VERSION=$(cat VERSION)
packaging/lgpl-sources.sh         # DSOAL / OpenAL Soft sources (LGPL) into dist/, checked against CMakeLists.txt
git tag -a v$VERSION -m "ReContracts $VERSION"
git push origin v$VERSION
gh release create v$VERSION --draft --title "ReContracts $VERSION" --notes-file <release notes> \
  dist/ReContracts-$VERSION.zip dist/ReContracts-$VERSION/SHA256SUMS \
  dist/dsoal-*-source.tar.gz dist/openal-soft-*-source.tar.gz dist/OpenAL-Soft-patch.cmake
```

Review the draft on GitHub, then publish it (`gh release edit v$VERSION --draft=false`). The release notes: the
version's section of `CHANGELOG.md`, the supported GOG build, "bring your own copy", the SmartScreen note.
