#pragma once
#include <windows.h>

// Modern hotkeys at the game's window procedure: F12 screenshot, F10 HUD/menu overlay. Returns true when the key was
// consumed (the game must not also see it). Only WM_KEYDOWN/WM_SYSKEYDOWN are handled; auto-repeat is consumed but
// does not toggle twice.
bool ModernHotkey(UINT message, WPARAM key, LPARAM flags);
