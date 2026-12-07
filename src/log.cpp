#include "log.h"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace {
FILE* g_file = nullptr;
bool g_opened = false;
char g_name[64] = "ReContracts.log";

FILE* Open() {
    if (g_opened) return g_file;
    g_opened = true;
    if (!*g_name) return nullptr;
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : path, g_name);
    g_file = fopen(path, "w");
    return g_file;
}
}  // namespace

void LogSetFile(const char* name) {
    if (g_file) fclose(g_file);
    g_file = nullptr;
    g_opened = false;
    strncpy(g_name, name ? name : "ReContracts.log", sizeof(g_name) - 1);
    g_name[sizeof(g_name) - 1] = 0;
}

void Log(const char* fmt, ...) {
    FILE* file = Open();
    if (!file) return;
    va_list args;
    va_start(args, fmt);
    vfprintf(file, fmt, args);
    va_end(args);
    fputc('\n', file);
    fflush(file);
}
