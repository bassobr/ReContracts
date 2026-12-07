// Audio=OpenAL: the game's own DirectSound 3D + EAX 3.0 path on DSOAL (dsoal.dll, DirectSound on OpenAL) and OpenAL
// Soft (dsoal-aldrv.dll, EAX emulated on EFX) - EAX reverb without EAX hardware: Windows, Proton..
#include "modern/audio.h"
#include "log.h"
#include "modern/modern.h"
#include <windows.h>
#include <cstring>

namespace {
using Create8 = HRESULT(WINAPI*)(const GUID*, void**, void*);
Create8 g_eaxCreate;  // eax.dll's EAXDirectSoundCreate8, the import replaced

// <the exe's directory>\name (as ReContracts.ini: GetModuleFileName of the process, not the game's shim).
void Beside(const char* name, char (&path)[MAX_PATH]) {
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : path, name);
}

// AudioLog=1: DSOAL's warnings and OpenAL Soft's trace with every EAX reverb commit (the EFX values it made) into
// ReContracts-dsoal.log / ReContracts-openal.log - set before the libraries load (their CRTs read it then).
void LogEnvironment() {
    char path[MAX_PATH];
    auto set = [&path](const char* key, const char* value) {
        if (!GetEnvironmentVariableA(key, nullptr, 0)) SetEnvironmentVariableA(key, value);
    };
    Beside("ReContracts-dsoal.log", path);
    set("DSOAL_LOGFILE", path);
    set("DSOAL_LOGLEVEL", "2");
    Beside("ReContracts-openal.log", path);
    set("ALSOFT_LOGFILE", path);
    set("ALSOFT_LOGLEVEL", "3");
    set("ALSOFT_EAX_TRACE_COMMITS", "1");
}

// AudioHRTF=1: OpenAL Soft's HRTF (its built-in data set) for headphones - a config file in %TEMP% named by
// ALSOFT_CONF, which OpenAL Soft reads after its own (alsoft.ini); an ALSOFT_CONF of the user's is left alone.
void HrtfEnvironment() {
    if (GetEnvironmentVariableA("ALSOFT_CONF", nullptr, 0)) return Log("AudioHRTF: ALSOFT_CONF set already - left as it is");
    char path[MAX_PATH];
    DWORD n = GetTempPathA(MAX_PATH, path);
    if (!n || n + 32 >= MAX_PATH) return Log("AudioHRTF: no temp folder");
    strcat(path, "ReContracts-openal-hrtf.conf");
    HANDLE file = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return Log("AudioHRTF: %s not written (error %lu)", path, GetLastError());
    static const char kConfig[] = "[general]\r\nstereo-mode = headphones\r\nstereo-encoding = hrtf\r\n";
    DWORD written = 0;
    bool ok = WriteFile(file, kConfig, sizeof(kConfig) - 1, &written, nullptr) && written == sizeof(kConfig) - 1;
    CloseHandle(file);
    if (!ok) return Log("AudioHRTF: %s not written", path);
    SetEnvironmentVariableA("ALSOFT_CONF", path);
    Log("AudioHRTF: OpenAL Soft's HRTF on (%s)", path);
}

// The game creates its device twice (the driver probe, then the synth): DSOAL from the first call on; eax.dll's (the
// original's) when DSOAL or OpenAL Soft is missing.
HRESULT WINAPI CreateOnOpenAL(const GUID* device, void** out, void* outer) {
    static const Create8 dsoal = [] {
        if (ModernSetting("AudioLog", 0)) LogEnvironment();
        if (ModernSetting("AudioHRTF", 0)) HrtfEnvironment();
        char path[MAX_PATH];
        Beside("dsoal.dll", path);
        HMODULE dll = LoadLibraryA(path);  // (loads dsoal-aldrv.dll beside it, or fails)
        auto create = dll ? reinterpret_cast<Create8>(GetProcAddress(dll, "DirectSoundCreate8")) : nullptr;
        if (create) Log("Audio=OpenAL: DirectSound 3D and EAX on %s", path);
        else Log("Audio=OpenAL: %s not loaded (error %lu, needs dsoal-aldrv.dll beside it) - the original's DirectSound",
                 path, GetLastError());
        return create;
    }();
    const uint8_t* info = reinterpret_cast<const uint8_t*>(0x7c7628);  // DirectSound's driver info (the probe's)
    Log("Audio=OpenAL: device created (driver so far: %d voices, hardware %d, EAX %d)",
        *reinterpret_cast<const int32_t*>(info + 0xc4), info[0xc9], info[0xc8]);
    return (dsoal ? dsoal : g_eaxCreate)(device, out, outer);
}
}  // namespace

void InstallModernAudio() {
    char audio[16];
    ModernSettingText("Audio", audio, sizeof(audio));
    if (_stricmp(audio, "OpenAL") != 0) return;
    auto** slot = reinterpret_cast<void**>(0x70d01c);  // the exe's import of eax.dll's EAXDirectSoundCreate8 (ordinal 6)
    DWORD old;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    g_eaxCreate = reinterpret_cast<Create8>(*slot);
    *slot = reinterpret_cast<void*>(&CreateOnOpenAL);
    VirtualProtect(slot, 4, old, &old);
}
