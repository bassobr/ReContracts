// A last-resort crash dump for end users: ReContracts-YYYYMMDD-HHMMSS.dmp next to the program. The dump is written
// through the system's dbghelp.dll (loaded at crash time, no link dependency); no network, no telemetry.
#include "modern/crash.h"
#include "log.h"
#include "modern/modern.h"
#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstring>

namespace {
volatile LONG g_handling = 0;

LONG WINAPI CrashFilter(EXCEPTION_POINTERS* exception) {
    if (InterlockedExchange(&g_handling, 1)) return EXCEPTION_CONTINUE_SEARCH;
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    if (!slash) return EXCEPTION_CONTINUE_SEARCH;
    *slash = 0;
    SYSTEMTIME now{};
    GetLocalTime(&now);
    char dump[MAX_PATH];
    snprintf(dump, sizeof dump, "%s\\ReContracts-%04u%02u%02u-%02u%02u%02u.dmp", path, now.wYear, now.wMonth, now.wDay,
             now.wHour, now.wMinute, now.wSecond);
    if (GetFileAttributesA(dump) != INVALID_FILE_ATTRIBUTES) {
        // Two crashes in the same second: keep the older file, this one gets the process id.
        snprintf(dump, sizeof dump, "%s\\ReContracts-%04u%02u%02u-%02u%02u%02u-%lu.dmp", path, now.wYear, now.wMonth,
                 now.wDay, now.wHour, now.wMinute, now.wSecond, GetCurrentProcessId());
    }
    HMODULE dbghelp = LoadLibraryA("dbghelp.dll");
    using WriteDump = BOOL(WINAPI*)(HANDLE, DWORD, HANDLE, MINIDUMP_TYPE, PMINIDUMP_EXCEPTION_INFORMATION,
                                   PMINIDUMP_USER_STREAM_INFORMATION, PMINIDUMP_CALLBACK_INFORMATION);
    auto write = dbghelp ? reinterpret_cast<WriteDump>(GetProcAddress(dbghelp, "MiniDumpWriteDump")) : nullptr;
    bool written = false;
    if (write) {
        HANDLE file = CreateFileA(dump, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION info{};
            info.ThreadId = GetCurrentThreadId();
            info.ExceptionPointers = exception;
            info.ClientPointers = FALSE;
            written = write(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &info, nullptr, nullptr) != FALSE;
            CloseHandle(file);
        }
    }
    if (written) Log("crash: dump written to %s", dump);
    else Log("crash: could not write a dump (dbghelp %s, error %lu)", dbghelp ? "loaded" : "missing", GetLastError());
    if (dbghelp) FreeLibrary(dbghelp);
    // A marker for the next start's one-shot safe mode.
    char marker[MAX_PATH];
    snprintf(marker, sizeof marker, "%s\\ReContracts.crashed", path);
    HANDLE flag = CreateFileA(marker, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (flag != INVALID_HANDLE_VALUE) {
        DWORD code = exception && exception->ExceptionRecord ? exception->ExceptionRecord->ExceptionCode : 0;
        DWORD writtenBytes = 0;
        WriteFile(flag, &code, sizeof code, &writtenBytes, nullptr);
        CloseHandle(flag);
    }
    if (ModernSetting("CrashDialog", 0)) {
        char text[1024];
        snprintf(text, sizeof text, "ReContracts crashed.\n\n%s\n\n%s", written ? "A crash dump was written to:" : "No crash dump could be written:",
                 written ? dump : "see ReContracts.log");
        MessageBoxA(nullptr, text, "ReContracts", MB_OK | MB_ICONERROR);
    }
    return EXCEPTION_CONTINUE_SEARCH;  // (the system/WER still sees the exception)
}
}  // namespace

void InstallCrashHandler() {
    if (!ModernSetting("CrashDump", 1)) return;
    SetUnhandledExceptionFilter(CrashFilter);
    Log("crash: unhandled-exception dump enabled");
}
