#!/bin/sh
# Release notes for GitHub: the version's section of CHANGELOG.md, how to install, how to verify the download.
#   sh tools/release_notes.sh <version> [<previous tag>] > notes.md
ver="$1"; prev="$2"
{
  echo "## What's new"
  echo
  awk -v v="$ver" '$0 == "## " v || index($0, "## " v " ") == 1 {f=1; next} f && /^## / {exit} f' CHANGELOG.md | sed '/./,$!d'
  echo
  echo "## Install"
  echo
  echo "You need your own copy of Hitman: Contracts, the **GOG build of 29 April 2004**; nothing of the game is included."
  echo "Unpack \`ReContracts-v${ver}-win32.zip\` and run its installer: \`install-windows.ps1\` on Windows,"
  echo "\`install-deck.sh\` on the Steam Deck / Linux (then the launch option \`WINEDLLOVERRIDES=\"dinput8=n,b\" %command%\`)."
  echo "Updating keeps your \`ReContracts.ini\`. Settings: \`ReContractsSettings.exe\` next to the game, or **F8** in the game (Vulkan renderer)."
  echo "See \`INSTALL.md\` in the zip for details."
  echo
  echo "The programs are not code-signed: if Windows SmartScreen warns, choose *More info* -> *Run anyway*."
  echo
  echo "## Verify the download"
  echo
  echo '```'
  echo "sha256sum -c SHA256SUMS"
  echo "gh attestation verify ReContracts-v${ver}-win32.zip -R bassobr/ReContracts"
  echo '```'
  echo
  echo "The \`*-source.tar.gz\` files and \`OpenAL-Soft-patch.cmake\` are the complete source of the two LGPL audio DLLs"
  echo "(\`dsoal.dll\`, \`dsoal-aldrv.dll\`); you do not need them to play."
  if [ -n "$prev" ]; then echo; echo "**Full changelog**: https://github.com/bassobr/ReContracts/compare/${prev}...v${ver}"; fi
}
