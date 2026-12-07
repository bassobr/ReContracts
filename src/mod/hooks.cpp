#include "mod/hooks.h"
#include "log.h"
#include <MinHook.h>
#include <windows.h>
#include <cstring>

namespace {
bool Initialised() {
    static const MH_STATUS status = MH_Initialize();
    if (status != MH_OK) Log("hooks: MinHook could not start (%s)", MH_StatusToString(status));
    return status == MH_OK;
}
int g_added = 0, g_patched = 0;
}  // namespace

bool AddHook(uint32_t address, void* detour, void** original, const char* name) {
    if (!Initialised()) return false;
    MH_STATUS status = MH_CreateHook(reinterpret_cast<void*>(static_cast<uintptr_t>(address)), detour, original);
    if (status != MH_OK) return Log("hooks: %s (0x%x) not hooked: %s", name, address, MH_StatusToString(status)), false;
    ++g_added;
    return true;
}

bool PatchBytes(uint32_t address, const void* expected, const void* bytes, size_t size, const char* name) {
    auto* at = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(address));
    if (memcmp(at, expected, size)) return Log("patch: %s (0x%x) not applied: other bytes there", name, address), false;
    DWORD old;
    if (!VirtualProtect(at, size, PAGE_EXECUTE_READWRITE, &old)) return Log("patch: %s (0x%x) not writable", name, address), false;
    memcpy(at, bytes, size);
    VirtualProtect(at, size, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, size);
    Log("patch: %s", name);
    ++g_patched;
    return true;
}

int PatchCount() { return g_patched; }

int EnableHooks() {
    if (!Initialised()) return 0;
    if (!g_added) return 0;
    MH_STATUS status = MH_EnableHook(MH_ALL_HOOKS);
    if (status != MH_OK) return Log("hooks: not switched on: %s", MH_StatusToString(status)), 0;
    return g_added;
}
