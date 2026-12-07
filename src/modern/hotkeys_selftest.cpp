// Hotkey dispatch: F10 toggles the CUI and F12 asks the renderer for a screenshot. The test calls the same entry the
// window procedure calls, so a broken dispatch (or a missing scene/renderer guard) shows up here.
#include "modern/hotkeys.h"
#include "modern/modern.h"
#include "selftest.h"
#include <windows.h>
#include <cstdio>

SELFTEST_LATE(Modern_hotkeys_dispatch) {
    bool hide = ModernHotkey(WM_KEYDOWN, VK_F10, 0);
    bool show = ModernHotkey(WM_KEYDOWN, VK_F10, 0);
    bool repeat = ModernHotkey(WM_KEYDOWN, VK_F10, 0x40000000);  // auto-repeat: consumed, not toggled
    bool shot = ModernHotkey(WM_KEYDOWN, VK_F12, 0);
    bool other = ModernHotkey(WM_KEYDOWN, VK_F1, 0) || ModernHotkey(WM_KEYDOWN, VK_F1, 0x40000000) ||
                 (!ModernSetting("SaveMenuKeys", 0) && ModernHotkey(WM_KEYDOWN, VK_F5, 0));  // (F5 the game's without it)
    if (!hide || !show || !repeat || !shot || other)
        return snprintf(failure, failureSize, "F10 hide %d show %d repeat %d F12 %d F1 %d", hide, show, repeat, shot, other),
               false;
    snprintf(failure, failureSize, "F10 toggled twice, auto-repeat consumed, F12 dispatched, F1 (and its repeat) and, without SaveMenuKeys, F5 left to the game");
    return true;
}
