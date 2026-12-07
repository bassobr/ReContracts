# Security policy

ReContracts contains no game assets, no telemetry and no network service.

## Reporting a vulnerability

Do not open a public issue. Use GitHub's private vulnerability reporting for this repository
(Security -> Report a vulnerability), or contact the repository owner directly. Include the affected version
(`VERSION`), the commit (`git describe --tags --always`), the operating system, the GPU/driver and the relevant part
of `ReContracts.log`.

## Scope

- The mod DLL `dinput8.dll`, `ReContractsSettings.exe`, `ReContractsConfig.exe`, the installers
  (`install-windows.ps1`, `install-deck.sh`), the release packaging scripts and the files shipped beside them.
- The game itself (`HitmanContracts.exe` and its files) is supplied by the user and is out of scope.
- Third-party components (SDL3, MinHook, stb_image, DSOAL, OpenAL Soft) should be reported upstream as well; see
  `THIRD_PARTY_NOTICES.md`.

## Supported versions

Only the latest `main` and the latest prepared release are supported. There is no warranty; see `LICENSE`.
