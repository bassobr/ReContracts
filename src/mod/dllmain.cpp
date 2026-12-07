// The mod's entry: loaded by the unchanged HitmanContracts.exe as its DirectInput 8 import (dinput8.dll next to the
// game), before the game's entry point runs. It forwards DirectInput8Create to the system's copy and switches on the
// features ReContracts.ini asks for; without the ini the game runs as the original.
#include "log.h"
#include "mod/hooks.h"
#include "modern/audio.h"
#include "modern/config.h"
#include "modern/crash.h"
#include "modern/vulkan/d3d8vk.h"
#include <windows.h>
#include <unknwn.h>
#include <cstring>
#ifdef RECONTRACTS_SELFTESTS
#include "selftest.h"
#endif

namespace {
// Addresses are only valid for this exact build (GOG, "Apr 29 2004 16:41:15").
constexpr uintptr_t kImageBase = 0x400000;
constexpr DWORD kTimeDateStamp = 0x4091141b;
constexpr DWORD kSizeOfImage = 0x4c4000;

bool IsSupportedExecutable() {
    auto* image = reinterpret_cast<const uint8_t*>(GetModuleHandleA(nullptr));
    if (reinterpret_cast<uintptr_t>(image) != kImageBase) return false;
    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(image + dos->e_lfanew);
    return dos->e_magic == IMAGE_DOS_SIGNATURE && nt->Signature == IMAGE_NT_SIGNATURE && nt->OptionalHeader.ImageBase == kImageBase &&
           nt->FileHeader.TimeDateStamp == kTimeDateStamp && nt->OptionalHeader.SizeOfImage == kSizeOfImage;
}

}  // namespace

// The game imports only this from DINPUT8.dll; forward it to the system copy.
extern "C" HRESULT WINAPI DirectInput8Create(HINSTANCE inst, DWORD version, const IID& iid, void** out, IUnknown* outer) {
    using Fn = HRESULT(WINAPI*)(HINSTANCE, DWORD, const IID&, void**, IUnknown*);
    static Fn real = [] {
        char path[MAX_PATH];
        UINT n = GetSystemDirectoryA(path, MAX_PATH);
        if (n == 0 || n + sizeof("\\dinput8.dll") > MAX_PATH) return Fn{};
        strcat(path, "\\dinput8.dll");
        HMODULE dll = LoadLibraryA(path);
        return dll ? reinterpret_cast<Fn>(GetProcAddress(dll, "DirectInput8Create")) : Fn{};
    }();
#ifdef RECONTRACTS_SELFTESTS
    RunSelfTestsIfRequested();  // (the game's CRT and systems are up by its first call)
#endif
    if (!real) {
        Log("DirectInput8Create: system dinput8.dll not found");
        return E_FAIL;
    }
    return real(inst, version, iid, out, outer);
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    if (!IsSupportedExecutable()) {
        Log("unsupported HitmanContracts.exe build: the mod stays off");
        return TRUE;
    }
    ConfigInit();  // command line, ReContracts.ini, validation, effective values (before any feature reads one)
    // (with settings: real pixels, as Windows' HIGHDPIAWARE layer gives them - else, on a scaled desktop, the borderless
    // window, Resolution=auto and the cursor see the virtualised smaller screen)
    if (GetFileAttributesA(ConfigPath()) != INVALID_FILE_ATTRIBUTES) SetProcessDPIAware();
    InstallCrashHandler();
    vk8::InstallVulkanRenderer();  // (only with Renderer=Vulkan / Auto)
    InstallModernAudio();  // (only with Audio=OpenAL)
    AddGamepadHooks();  // (only with Gamepad=1)
    AddGraphicsHooks();  // (each only with its key)
    AddWidescreenHooks();  // (only with FovMode=auto or HudScale)
    AddSaveHooks();  // (SaveDir, SaveBackups)
    AddWindowHooks();  // (keys with a ReContracts.ini; display options and WindowMode with their keys)
#ifdef RECONTRACTS_SELFTESTS
    AddFrameHooks(SelfTestsRequested() ? &RunLateSelfTestsWhenDue : nullptr);  // (the late self-tests count the frames)
#else
    AddFrameHooks(nullptr);  // (FpsLimit on the original D3D8 path)
#endif
    int hooks = EnableHooks();
    Log("ReContracts mod: %d hooks, %d patches in place", hooks, PatchCount());
    return TRUE;
}
