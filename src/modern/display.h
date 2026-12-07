#pragma once
#include <windows.h>
#include <cstdint>

// Display/window policy for the modern paths. The game's own HitmanContracts.ini still works; these keys only
// override it when present. All functions are cheap and cached after the first call.
enum class ModernWindowStyle { Original, Fullscreen, Borderless, Windowed };

ModernWindowStyle ModernWindowStyleValue();
bool ModernBorderless();   // WindowMode=borderless
bool ModernTopmost();      // WindowTopmost (default 1)

// Monitor=N: Windows' display N (device \\.\DISPLAYN) for the borderless / windowed window, Resolution=auto, the Vulkan
// renderer's full screen and the graphics menu's modes; 0, or no such display: the primary (logged once). The
// original D3D8 renderer's exclusive full screen stays on the primary (its adapter). Without a choice: `window`'s
// monitor (nullptr: the primary).
HMONITOR ModernMonitor(HWND window);
const char* ModernMonitorDevice();  // the chosen display's device for EnumDisplaySettingsA; nullptr: the primary
HMONITOR ModernFindMonitor(int n);  // display N's monitor, nullptr when there is none

// Called at the end of SysReadWintelOptions (src/engine/system/zcore41.cpp): sets the game's resolution fields
// +0x71/+0x75 and its full-screen flag +0x5c before the window and the renderer are created.
void ModernApplyDisplayOptions(uint8_t* sys);
