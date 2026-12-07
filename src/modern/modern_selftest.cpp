// The shared frame limiter (modern.cpp) and the display lookup (display.cpp).

// With FpsLimit=N, 13 paced frames in a row take at least 12 frame times.
#include "modern/display.h"
#include "modern/modern.h"
#include "selftest.h"
#include <SDL3/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

SELFTEST_LATE(Modern_frame_pacing) {
    const int limit = ModernSetting("FpsLimit", 0);
    if (limit <= 0) return snprintf(failure, failureSize, "FpsLimit not set: nothing to test"), true;
    uint64_t counted = ModernFramesPaced();
    ModernPaceFrame();  // (the next frame's turn from now on)
    Uint64 start = SDL_GetTicksNS();
    for (int i = 0; i < 12; ++i) ModernPaceFrame();
    double seconds = static_cast<double>(SDL_GetTicksNS() - start) * 1e-9, want = 12.0 / limit;
    if (ModernFramesPaced() != counted + 13) return snprintf(failure, failureSize, "frames counted %llu, expected 13",
                                                             static_cast<unsigned long long>(ModernFramesPaced() - counted)), false;
    if (seconds < want * 0.95 || seconds > want + 0.25)
        return snprintf(failure, failureSize, "12 frames at FpsLimit=%d took %.3f s, expected %.3f", limit, seconds, want), false;
    snprintf(failure, failureSize, "12 frames at FpsLimit=%d in %.3f s", limit, seconds);
    return true;
}

// Monitor=N (display.cpp): the primary display found by its own number (its device \\.\DISPLAYN), no display 99.
SELFTEST(Modern_monitor_lookup) {
    HMONITOR primary = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXA info{};
    info.cbSize = sizeof info;
    if (!GetMonitorInfoA(primary, &info)) return snprintf(failure, failureSize, "no primary display"), false;
    int n = atoi(info.szDevice + strcspn(info.szDevice, "0123456789"));
    if (ModernFindMonitor(n) != primary) return snprintf(failure, failureSize, "%s not found as display %d", info.szDevice, n), false;
    if (ModernFindMonitor(99)) return snprintf(failure, failureSize, "a display 99"), false;
    snprintf(failure, failureSize, "primary %s is display %d", info.szDevice, n);
    return true;
}
