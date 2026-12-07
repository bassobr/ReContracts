// Window mode and resolution policy: Resolution=auto, WindowMode, WindowSize, WindowTopmost. The game's own
// Resolution/Window options stay the default; these keys only take over when they are present.
#include "modern/display.h"
#include "modern/modern.h"
#include "log.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace {
ModernWindowStyle Style() {
    static const ModernWindowStyle style = [] {
        char text[32];
        ModernSettingText("WindowMode", text, sizeof text);
        if (!_stricmp(text, "fullscreen")) return ModernWindowStyle::Fullscreen;
        if (!_stricmp(text, "borderless")) return ModernWindowStyle::Borderless;
        if (!_stricmp(text, "windowed")) return ModernWindowStyle::Windowed;
        if (*text) Log("display: unknown WindowMode \"%s\", using the game's", text);
        return ModernWindowStyle::Original;
    }();
    return style;
}

bool ParseSize(const char* text, int& width, int& height) {
    if (!text || !*text) return false;
    unsigned w = 0, h = 0;
    if (sscanf(text, "%ux%u", &w, &h) != 2 && sscanf(text, "%uX%u", &w, &h) != 2) return false;
    if (!w || !h || w > 16384 || h > 16384) return false;
    width = static_cast<int>(w), height = static_cast<int>(h);
    return true;
}

BOOL CALLBACK MatchDisplay(HMONITOR monitor, HDC, LPRECT, LPARAM data) {
    auto* find = reinterpret_cast<std::pair<int, HMONITOR>*>(data);
    MONITORINFOEXA info{};
    info.cbSize = sizeof info;
    if (!GetMonitorInfoA(monitor, &info) || _strnicmp(info.szDevice, "\\\\.\\DISPLAY", 11) || atoi(info.szDevice + 11) != find->first)
        return TRUE;
    find->second = monitor;
    return FALSE;
}

struct Chosen {
    HMONITOR monitor;
    char device[CCHDEVICENAME];
};
const Chosen& Choice() {
    static const Chosen chosen = [] {
        Chosen c{};
        int n = ModernSetting("Monitor", 0);
        if (n <= 0) return c;
        MONITORINFOEXA info{};
        info.cbSize = sizeof info;
        HMONITOR monitor = ModernFindMonitor(n);
        if (!monitor || !GetMonitorInfoA(monitor, &info)) {
            Log("display: Monitor=%d - no such display, the primary", n);
            return c;
        }
        c.monitor = monitor;
        strcpy(c.device, info.szDevice);
        const RECT& r = info.rcMonitor;
        Log("display: Monitor=%d: %s at %ld,%ld %ldx%ld", n, info.szDevice, r.left, r.top, r.right - r.left, r.bottom - r.top);
        return c;
    }();
    return chosen;
}

void DesktopSize(int& width, int& height) {
    DEVMODEA mode{};
    mode.dmSize = sizeof mode;
    if (EnumDisplaySettingsA(ModernMonitorDevice(), ENUM_CURRENT_SETTINGS, &mode)) {
        width = static_cast<int>(mode.dmPelsWidth), height = static_cast<int>(mode.dmPelsHeight);
    } else {
        width = GetSystemMetrics(SM_CXSCREEN), height = GetSystemMetrics(SM_CYSCREEN);
    }
    if (width < 320) width = 640;
    if (height < 240) height = 480;
}
}  // namespace

HMONITOR ModernFindMonitor(int n) {
    std::pair<int, HMONITOR> find{n, nullptr};
    EnumDisplayMonitors(nullptr, nullptr, MatchDisplay, reinterpret_cast<LPARAM>(&find));
    return find.second;
}

HMONITOR ModernMonitor(HWND window) {
    if (Choice().monitor) return Choice().monitor;
    return window ? MonitorFromWindow(window, MONITOR_DEFAULTTOPRIMARY) : MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
}

const char* ModernMonitorDevice() { return Choice().monitor ? Choice().device : nullptr; }

ModernWindowStyle ModernWindowStyleValue() { return Style(); }
bool ModernBorderless() { return Style() == ModernWindowStyle::Borderless; }
bool ModernTopmost() {
    char text[8];
    ModernSettingText("WindowTopmost", text, sizeof text);
    if (*text) return atoi(text) != 0;
    // The original full-screen window is topmost; a borderless window is not, so Alt-Tab and other windows work.
    return !ModernBorderless();
}

void ModernApplyDisplayOptions(uint8_t* sys) {
    auto field = [sys](int at) -> int32_t& { return *reinterpret_cast<int32_t*>(sys + at); };
    ModernWindowStyle style = Style();
    char resolution[32];
    ModernSettingText("Resolution", resolution, sizeof resolution);

    if (style == ModernWindowStyle::Fullscreen) sys[0x5c] = 1;
    else if (style == ModernWindowStyle::Borderless || style == ModernWindowStyle::Windowed) sys[0x5c] = 0;

    int width = 0, height = 0;
    bool explicitSize = ParseSize(resolution, width, height);
    bool automatic = !_stricmp(resolution, "auto") || !_stricmp(resolution, "desktop");
    if (automatic) {
        if (style == ModernWindowStyle::Windowed || (style == ModernWindowStyle::Original && !sys[0x5c])) {
            char window[32];
            ModernSettingText("WindowSize", window, sizeof window);
            if (!ParseSize(window, width, height)) {
                int desktopWidth, desktopHeight;
                DesktopSize(desktopWidth, desktopHeight);
                width = desktopWidth < 1280 ? desktopWidth : 1280;
                height = desktopHeight < 720 ? desktopHeight : 720;
            }
        } else {
            DesktopSize(width, height);
        }
    }
    if (explicitSize || automatic) {
        // RenderScale only changes the internal picture in borderless mode: the window stays the monitor, the present
        // pass upscales (or downsamples a supersampled picture). The original D3D8 renderer keeps its window size.
        char renderer[16];
        ModernSettingText("Renderer", renderer, sizeof renderer);
        bool vulkan = !_stricmp(renderer, "Vulkan") || !_stricmp(renderer, "Auto");
        if (automatic && style == ModernWindowStyle::Borderless && vulkan) {
            int scale = ModernSetting("RenderScale", 100);
            if (scale != 100) {
                width = width * scale / 100;
                height = height * scale / 100;
                if (width < 320) width = 320;
                if (height < 240) height = 240;
                if (width > 16384) width = 16384;
                if (height > 16384) height = 16384;
                Log("display: RenderScale %d%% -> %dx%d", scale, width, height);
            }
        }
        field(0x71) = width;
        field(0x75) = height;
        Log("display: WindowMode=%s, Resolution=%s (%dx%d)", style == ModernWindowStyle::Fullscreen ? "fullscreen"
              : style == ModernWindowStyle::Borderless ? "borderless"
              : style == ModernWindowStyle::Windowed ? "windowed" : "original",
            automatic ? "auto" : "explicit", width, height);
    } else if (*resolution) {
        Log("display: Resolution \"%s\" is not WxH or auto, using the game's", resolution);
    }
}
