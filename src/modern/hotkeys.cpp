// F12 screenshot and F10 HUD toggle at the game's window procedure. Both use the game's own paths: the renderer's
// SaveScreenshot slot (the Vulkan device reads the back buffer back) and the registry's disableCUI/enableCUI.
#include "modern/hotkeys.h"
#include "log.h"
#include "modern/modern.h"
#include "modern/overlay.h"
#include "modern/savemenus.h"
#include "patcher.h"
#include <cstdio>
#include <cstring>

namespace {
bool g_hudHidden = false;

uint8_t* Sys() { return *reinterpret_cast<uint8_t**>(0x793ddc); }

void Screenshot() {
    uint8_t* sys = Sys();
    if (!sys) return;
    auto* renderer = *reinterpret_cast<void**>(sys + 0x1719);
    if (!renderer) {
        Log("hotkey: screenshot without a renderer");
        return;
    }
    char directory[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, directory, MAX_PATH);
    char* slash = n ? strrchr(directory, '\\') : nullptr;
    if (!slash) return;
    strcpy(slash + 1, "Screenshots");
    CreateDirectoryA(directory, nullptr);
    char path[MAX_PATH];
    for (int i = 0; i < 10000; ++i) {
        int length = snprintf(path, sizeof path, "%s\\recontracts_%04d.bmp", directory, i);
        if (length <= 0 || length >= static_cast<int>(sizeof path)) return;
        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) break;
    }
    // The renderer's vf36 (ZRenderD3D::SaveScreenshot): back buffer, rows top first, .bmp writer by extension.
    CallVirtual<void>(renderer, 36, static_cast<const char*>(path));
    Log("hotkey: screenshot %s", path);
}
}  // namespace

// The console's disableCUI / enableCUI (0x75b4d0 / 0x75b4b8) as one call: the HUD and menu overlays hidden/shown. The
// scene is sys+0xa5 and its root +0xad8; the CUI entry is looked up and the command index passed as the original does.
void ToggleCui(bool visible) {
    uint8_t* scene = *reinterpret_cast<uint8_t**>(Sys() + 0xa5);
    if (!scene) return;
    uint32_t value = 0;
    CallVirtual<void>(OrigFn<void*(__thiscall*)(void*)>(0x427970)(scene), 34, "CUI", &value);
    void* root = *reinterpret_cast<void**>(scene + 0xad8);
    if (!root) return;
    uint32_t index = OrigFn<uint32_t(__thiscall*)(void*, const char*, uint32_t)>(0x425ee0)(
        scene, visible ? "enableCUI" : "disableCUI", 0);
    OrigFn<void(__thiscall*)(void*, uint32_t, uint32_t, uint32_t)>(0x43fce0)(root, value, index, 0);
    Log("hotkey: CUI %s", visible ? "shown" : "hidden");
}

bool ModernHotkey(UINT message, WPARAM key, LPARAM flags) {
    if (message != WM_KEYDOWN && message != WM_SYSKEYDOWN) return false;
    if (OverlayKey(message, key, flags)) return true;
    static const bool saveKeys = ModernSetting("SaveMenuKeys", 0) != 0;  // (off, the default: F5/F9 stay the game's)
    const bool quick = saveKeys && (key == VK_F5 || key == VK_F9);
    if (key != VK_F12 && key != VK_F10 && !quick) return false;
    if (flags & 0x40000000) return true;  // auto-repeat of our keys: consume, do not act twice
    if (key == VK_F5 || key == VK_F9) {
        OpenSaveWindow(key == VK_F9);
        return true;
    }
    if (key == VK_F12) {
        Screenshot();
        return true;
    }
    if (key == VK_F10) {
        g_hudHidden = !g_hudHidden;
        ToggleCui(!g_hudHidden);
        return true;
    }
    return false;
}
