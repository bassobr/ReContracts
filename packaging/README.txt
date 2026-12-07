ReContracts @VERSION@
==================

This package contains no game files. It is a mod for your own legally acquired installation of
Hitman: Contracts (GOG build of 29 April 2004) and changes none of its files.

Install (Windows): run
    powershell -ExecutionPolicy Bypass -File .\install-windows.ps1
or copy dinput8.dll, dsoal.dll, dsoal-aldrv.dll, ReContractsConfig.exe, ReContractsSettings.exe and
ReContracts.ini next to HitmanContracts.exe. Then start the game as usual.

Install (Steam Deck / Linux): run sh ./install-deck.sh, then set the game's Steam launch options to
    WINEDLLOVERRIDES="dinput8=n,b" %command%

Settings: ReContractsSettings.exe next to the game (the main settings and presets in a window), or
ReContracts.ini itself (ReContractsConfig.exe --list shows every key). As a Steam shortcut's target it is a start
window with Play and Settings (INSTALL.md, Steam Deck).
Remove the mod: install-windows.ps1 -Uninstall / install-deck.sh --uninstall, or delete those files.

The programs are not code-signed. If Windows SmartScreen warns ("Windows protected your PC"), choose
More info -> Run anyway. SHA256SUMS lists the checksum of every file in this package.

Read INSTALL.md for the settings, keys, saves, texture packs, Steam Deck and troubleshooting.
ReContracts is MIT-licensed. Legal notes: LICENSE, THIRD_PARTY_NOTICES.md, docs/LEGAL.md.
https://github.com/bassobr/ReContracts
