#pragma once

// Save-game location and backups. The PC game saves a slot as <game>\Save\<slot>.blap + <slot>.1 .. .3; SaveDir
// replaces that folder.
// With SaveDir a path can be absolute, relative to the game directory, or use %ENV% variables; the folder is created
// on demand and falls back to %LOCALAPPDATA%\ReContracts\Savegame if the requested path is not writable.

// `gameDirectory` is the game's folder including its trailing backslash. The result ends with a backslash.
void ModernSaveRoot(const char* gameDirectory, char* out, unsigned size);
// Copies the current `file` to .bak1, rotating .bak1..bak2 and .bak2..bak3 first (SaveBackups=1).
void ModernBackupSave(const char* file);
