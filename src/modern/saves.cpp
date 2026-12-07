// Save folder and backups. The PC game keeps its saves in <game>\Save (sys vf70); SaveDir puts that folder elsewhere
// (src/mod/save_hooks.cpp), SaveBackups keeps the previous files before an overwrite.
#include "modern/saves.h"
#include "modern/modern.h"
#include "log.h"
#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace {
bool Absolute(const char* path) {
    return (isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':') || path[0] == '\\' || path[0] == '/';
}

bool MakeDirectories(char* path) {
    // Create every component, so %USERPROFILE%\Documents\ReContracts\Savegame works on a fresh profile.
    for (char* p = path + 1; *p; ++p) {
        if (*p != '\\' && *p != '/') continue;
        char saved = *p;
        *p = 0;
        CreateDirectoryA(path, nullptr);
        *p = saved;
    }
    if (CreateDirectoryA(path, nullptr)) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

void WithTrailingSlash(char* path, unsigned size) {
    size_t length = strlen(path);
    if (length && path[length - 1] != '\\' && path[length - 1] != '/' && length + 1 < size) {
        path[length] = '\\';
        path[length + 1] = 0;
    }
}

}  // namespace

void ModernSaveRoot(const char* gameDirectory, char* out, unsigned size) {
    if (!out || !size) return;
    char configured[260];
    ModernSettingText("SaveDir", configured, sizeof configured);
    char root[260];
    if (*configured) {
        char expanded[260];
        ExpandEnvironmentStringsA(configured, expanded, sizeof expanded);
        if (Absolute(expanded)) snprintf(root, sizeof root, "%s", expanded);
        else snprintf(root, sizeof root, "%s%s", gameDirectory ? gameDirectory : "", expanded);
    } else {
        snprintf(root, sizeof root, "%sSave", gameDirectory ? gameDirectory : "");  // (the game's own: sys vf70)
    }
    WithTrailingSlash(root, sizeof root);
    static bool logged = false;
    if (!MakeDirectories(root)) {
        // A read-only or missing parent: fall back to the user's local application data, then to the game's own save
        // folder (<game>\Save) - never a folder the game cannot write.
        char local[MAX_PATH] = "", fallback[260] = "";
        if (GetEnvironmentVariableA("LOCALAPPDATA", local, sizeof local)) {
            snprintf(fallback, sizeof fallback, "%s\\ReContracts\\Savegame", local);
            WithTrailingSlash(fallback, sizeof fallback);
            if (!MakeDirectories(fallback)) fallback[0] = 0;
        }
        if (!*fallback) {
            snprintf(fallback, sizeof fallback, "%sSave", gameDirectory ? gameDirectory : "");
            WithTrailingSlash(fallback, sizeof fallback);
        }
        Log("saves: SaveDir \"%s\" not writable, using %s", configured, fallback);
        snprintf(root, sizeof root, "%s", fallback);
    }
    if (strlen(root) >= size) {
        Log("saves: path too long, truncating: %s", root);
        root[size - 1] = 0;
    }
    strcpy(out, root);
    if (!logged) {
        Log("saves: directory %s%s", root, *configured ? " (SaveDir)" : "");
        logged = true;
    }
}

void ModernBackupSave(const char* file) {
    if (!file || !*file || ModernSetting("SaveBackups", 1) == 0) return;
    if (GetFileAttributesA(file) == INVALID_FILE_ATTRIBUTES) return;
    char backup[260];
    for (int i = 3; i >= 2; --i) {
        char from[260];
        snprintf(from, sizeof from, "%s.bak%d", file, i - 1);
        snprintf(backup, sizeof backup, "%s.bak%d", file, i);
        MoveFileExA(from, backup, MOVEFILE_REPLACE_EXISTING);
    }
    snprintf(backup, sizeof backup, "%s.bak1", file);
    if (CopyFileA(file, backup, FALSE)) Log("saves: backup %s", backup);
}
