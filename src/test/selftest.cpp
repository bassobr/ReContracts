#include "selftest.h"
#include "log.h"
#include "patcher.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <malloc.h>
#include <cstring>
#include <string>
#include <vector>

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace {
uintptr_t MapBase() { return 0x10000000; }  // (the linker's default DLL base, as in dinput8.map)

struct SelfTest { const char* name; SelfTestFn fn; int phase; };
std::vector<SelfTest>& Tests() { static std::vector<SelfTest> tests; return tests; }

// A crashing test would end in the game's own exception handler, without a name: report it as a failure instead.
// (Engine state it swapped out stays swapped, so the run after it is suspect.)
bool RunGuarded(SelfTestFn fn, char* failure, size_t size) {
    EXCEPTION_RECORD record = {};
    g_selfTestStep[0] = g_selfTestStep[1] = ~0u;
    __try {
        return fn(failure, size);
    } __except (record = *GetExceptionInformation()->ExceptionRecord, EXCEPTION_EXECUTE_HANDLER) {
        if (record.ExceptionCode == EXCEPTION_STACK_OVERFLOW) _resetstkoflw();  // (its guard page back)
        // In this DLL: also the address as in its map file (MapBase).
        uintptr_t at = reinterpret_cast<uintptr_t>(record.ExceptionAddress), base = reinterpret_cast<uintptr_t>(&__ImageBase);
        uintptr_t image = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + __ImageBase.e_lfanew)->OptionalHeader.SizeOfImage;
        uintptr_t mapped = at - base < image ? at - base + MapBase() : 0;
        int n = snprintf(failure, size, "CRASH 0x%08lx at %p (map %08x; reading/writing %p)", record.ExceptionCode, record.ExceptionAddress,
                         static_cast<unsigned>(mapped), record.NumberParameters > 1 ? reinterpret_cast<void*>(record.ExceptionInformation[1]) : nullptr);
        if (g_selfTestStep[0] != ~0u && n > 0 && static_cast<size_t>(n) < size)
            snprintf(failure + n, size - n, " at step %u/%x", g_selfTestStep[0], g_selfTestStep[1]);
        return false;
    }
}

bool g_running;
int g_frames;  // (presented frames so far, while self-tests are requested)

// ReContracts.skiptests next to the game: test name prefixes, one per line, left out (bisecting a test that corrupts
// what later ones use, without a rebuild); lines "+prefix" instead run only the tests with one of those prefixes.
std::vector<std::string> SkippedTests() {
    std::vector<std::string> out;
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : path, "ReContracts.skiptests");
    if (FILE* f = fopen(path, "r")) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            line[strcspn(line, "\r\n")] = 0;
            if (*line) out.emplace_back(line);
        }
        fclose(f);
    }
    return out;
}

// A CRT function handed an invalid parameter ends the process at once (fail-fast, no name): logged with the stack
// (map file addresses) and raised as an exception instead - the test fails, the run goes on.
void __cdecl OnInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
    void* frames[12];
    USHORT n = CaptureStackBackTrace(1, 12, frames, nullptr);
    uintptr_t base = reinterpret_cast<uintptr_t>(&__ImageBase);
    uintptr_t image = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + __ImageBase.e_lfanew)->OptionalHeader.SizeOfImage;
    char text[256];
    int used = snprintf(text, sizeof(text), "invalid CRT parameter, stack (map):");
    for (USHORT i = 0; i < n && used < static_cast<int>(sizeof(text)) - 12; ++i) {
        uintptr_t at = reinterpret_cast<uintptr_t>(frames[i]);
        used += snprintf(text + used, sizeof(text) - used, " %08x", static_cast<unsigned>(at - base < image ? at - base + MapBase() : at));
    }
    Log("%s", text);
    RaiseException(0xe0000bad, 0, 0, nullptr);
}

void Run(int phase) {
    g_running = true;
    _set_invalid_parameter_handler(&OnInvalidParameter);
    int run = 0, failed = 0;
    static const std::vector<std::string> skipped = SkippedTests();
    for (const SelfTest& t : Tests()) {
        if (t.phase != phase) continue;
        bool skip = false, only = false, listed = false;
        for (const std::string& prefix : skipped) {
            if (prefix[0] == '+') only = true, listed |= strncmp(t.name, prefix.c_str() + 1, prefix.size() - 1) == 0;
            else skip |= strncmp(t.name, prefix.c_str(), prefix.size()) == 0;
        }
        if (skip || (only && !listed)) continue;
        char failure[512] = "";
        bool ok = RunGuarded(t.fn, failure, sizeof(failure));
        ++run;
        failed += !ok;
        Log("selftest %s: %s %s", t.name, ok ? "ok" : "FAIL", failure);
    }
    Log("%s: %d run, %d failed", phase ? "late selftests" : "selftests", run, failed);
    g_running = false;
}
}

SelfTestRegistrar::SelfTestRegistrar(const char* name, SelfTestFn fn, int phase) { Tests().push_back({name, fn, phase}); }

namespace {
bool FlagFileExists(const char* name) {  // next to HitmanContracts.exe
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : path, name);
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

BOOL CALLBACK CloseOwnWindow(HWND window, LPARAM) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    if (process == GetCurrentProcessId() && IsWindowVisible(window)) PostMessageA(window, WM_CLOSE, 0, 0);
    return TRUE;
}
}

bool SelfTestsRequested() { return FlagFileExists("ReContracts.selftest"); }

bool SelfTestRunning() { return g_running; }
int SelfTestFrame() { return g_frames; }

void RunSelfTestsIfRequested() {
    static bool done = false;
    if (done || !SelfTestsRequested()) return;
    done = true;
    Run(0);
}

void RunLateSelfTestsWhenDue() {
    static const bool requested = SelfTestsRequested();
    if (!requested || ++g_frames != kLateSelfTestFrame) return;
    Run(1);
    if (FlagFileExists("ReContracts.quit")) {  // and then leave the game the normal way, to test shutting down
        Log("closing the game window");
        EnumWindows(CloseOwnWindow, 0);
    }
}
