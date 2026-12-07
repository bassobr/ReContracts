# Security Policy

ReContracts contains no game files, no telemetry and no network service. It is a `dinput8.dll` that the user's own
copy of Hitman: Contracts loads, plus a settings tool, a configuration tool and installers. At run time the mod reads
its settings (`ReContracts.ini`) and, optionally, the user's replacement textures, and writes its log, screenshots,
save backups and crash dumps next to the game.

## Reporting a vulnerability

Please use GitHub's private vulnerability reporting:

https://github.com/bassobr/ReContracts/security/advisories/new

Do not open public issues for security problems. This is a solo-maintained project; reports are handled on a
best-effort basis. Include the version (`VERSION`) or the commit (`git describe --tags --always`), the operating
system (or the Proton version), the GPU and driver, and the relevant part of `ReContracts.log`.

## Scope

- The mod DLL `dinput8.dll`, `ReContractsSettings.exe`, `ReContractsConfig.exe`, the installers
  (`install-windows.ps1`, `install-deck.sh`), the release packaging and workflows, and the files shipped beside them.
- The game itself (`HitmanContracts.exe` and its files) is supplied by the user and is out of scope.
- Third-party components (SDL3, MinHook, stb_image, DSOAL, OpenAL Soft) should be reported upstream as well; see
  `THIRD_PARTY_NOTICES.md`.

## Supported versions

Only the latest release and `main` are supported. There is no warranty; see `LICENSE`.

## Verifying a download

From 1.0.0 on - the first release built by the release workflow - every release lists `SHA256SUMS` of its files and
the zip carries a build provenance attestation (0.4.0-beta.1 was packaged by hand: its `SHA256SUMS` lists the files
inside the zip, and it has no attestation):

```sh
sha256sum -c SHA256SUMS
gh attestation verify ReContracts-v<version>-win32.zip -R bassobr/ReContracts
```
