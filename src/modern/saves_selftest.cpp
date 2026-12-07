// Save backups: three generations rotate before the new savedata.bin is written. Uses a temporary directory, no
// game state; runs in the early phase.
#include "modern/modern.h"
#include "modern/saves.h"
#include "selftest.h"
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace {
bool Write(const char* path, const char* text) {
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(file, text, static_cast<DWORD>(strlen(text)), &written, nullptr) && written == strlen(text);
    CloseHandle(file);
    return ok;
}
bool Has(const char* path, const char* text) {
    char buffer[64] = "";
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD read = 0;
    ReadFile(file, buffer, sizeof buffer - 1, &read, nullptr);
    CloseHandle(file);
    buffer[read] = 0;
    return !strcmp(buffer, text);
}
void Remove(const char* path) { DeleteFileA(path); }
}  // namespace

SELFTEST(Modern_save_backup_rotates) {
    if (ModernSetting("SaveBackups", 1) == 0)
        return snprintf(failure, failureSize, "SaveBackups=0: nothing to test"), true;
    char directory[MAX_PATH];
    DWORD n = GetTempPathA(MAX_PATH, directory);
    if (!n || n + 32 >= MAX_PATH) return snprintf(failure, failureSize, "no temp path"), false;
    snprintf(directory + n, MAX_PATH - n, "ReContractsSave%d", static_cast<int>(GetCurrentProcessId()));
    CreateDirectoryA(directory, nullptr);
    char file[MAX_PATH], bak1[MAX_PATH], bak2[MAX_PATH], bak3[MAX_PATH];
    snprintf(file, sizeof file, "%s\\savedata.bin", directory);
    snprintf(bak1, sizeof bak1, "%s.bak1", file);
    snprintf(bak2, sizeof bak2, "%s.bak2", file);
    snprintf(bak3, sizeof bak3, "%s.bak3", file);
    Remove(file), Remove(bak1), Remove(bak2), Remove(bak3);
    bool ok = Write(file, "one");
    ModernBackupSave(file);
    ok = ok && Has(bak1, "one") && !Has(bak2, "one");
    Write(file, "two");
    ModernBackupSave(file);
    ok = ok && Has(bak1, "two") && Has(bak2, "one");
    Write(file, "three");
    ModernBackupSave(file);
    ok = ok && Has(bak1, "three") && Has(bak2, "two") && Has(bak3, "one");
    Remove(file), Remove(bak1), Remove(bak2), Remove(bak3);
    RemoveDirectoryA(directory);
    if (!ok) return snprintf(failure, failureSize, "rotation did not produce three generations"), false;
    snprintf(failure, failureSize, "three saves produced .bak1..3 in order");
    return true;
}
