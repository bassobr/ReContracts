#pragma once

// Audio=OpenAL in ReContracts.ini: the exe's import of eax.dll's EAXDirectSoundCreate8 (slot 0x70d01c) pointed at
// DSOAL (dsoal.dll + dsoal-aldrv.dll beside the exe). Call once after the exe's imports are resolved and before the
// game's sound engine starts - DllMain in the DLL mode, after the import resolution in the exe mode.
void InstallModernAudio();
