// Window, display options and keys (#6, #7, #38, #39 of docs/HOOK_INVENTORY.md).
#include "log.h"
#include "mod/hooks.h"
#include "modern/config.h"
#include "modern/display.h"
#include "modern/hotkeys.h"
#include "modern/modern.h"
#include "modern/savemenus.h"
#include "patcher.h"
#include <windows.h>
#include <cstring>

namespace {
template <typename T> T& Field(void* object, int32_t offset) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset); }
uint8_t* Sys() { return *reinterpret_cast<uint8_t**>(0x793ddc); }

// #6 SysReadWintelOptions 0x41d260: Resolution=auto, WindowMode, WindowSize applied to what the game has just read
// (its last step, 0x41f690, only opens the record / play files).
void(__fastcall* g_readOptions)(uint8_t*);
void __fastcall ReadOptions(uint8_t* sys) {
    g_readOptions(sys);
    ModernApplyDisplayOptions(sys);
}

// #7 ZRenderWintel::ApplyWindowMode 0x6d0f40 with a WindowMode: the original's own steps, with a borderless window over
// the monitor (no display mode change; the present pass scales the picture) and WindowTopmost for full screen.
void(__thiscall* g_applyWindowMode)(void*, const char*);
void __fastcall ApplyWindowMode(uint8_t* renderer, void*, const char* title) {
    const ModernWindowStyle windowStyle = ModernWindowStyleValue();
    if (windowStyle == ModernWindowStyle::Original) return g_applyWindowMode(renderer, title);
    HWND window = Field<HWND>(renderer, 0x121);
    int32_t screenWidth = GetSystemMetrics(SM_CXFULLSCREEN), screenHeight = GetSystemMetrics(SM_CYFULLSCREEN);
    int32_t desktopWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN), desktopHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (desktopWidth > screenWidth) screenWidth = desktopWidth;
    if (desktopHeight > screenHeight) screenHeight = desktopHeight;
    uint8_t* sys = Sys();
    auto field = [sys](uint32_t offset) -> int32_t& { return Field<int32_t>(sys, offset); };
    field(0x79) = field(0x71);
    field(0x7d) = field(0x75);
    MONITORINFO chosen{sizeof chosen};  // (Monitor=N: the window there - centred, at its corner in full screen)
    const bool onChosen = ModernMonitorDevice() && GetMonitorInfoA(ModernMonitor(window), &chosen);
    if (field(0x89) == -1) {
        field(0x89) = screenWidth / 2 - field(0x71) / 2;
        field(0x8d) = screenHeight / 2 - field(0x75) / 2;
        if (onChosen) {
            const RECT& work = chosen.rcWork;
            field(0x89) = (work.left + work.right) / 2 - field(0x71) / 2;
            field(0x8d) = (work.top + work.bottom) / 2 - field(0x75) / 2;
        }
    }
    bool fullScreen = sys[0x5c] != 0, borderless = !fullScreen && windowStyle == ModernWindowStyle::Borderless;
    const DWORD style = WS_POPUP | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
    DWORD exStyle = fullScreen ? WS_EX_TOPMOST : WS_EX_CLIENTEDGE;
    if (borderless || fullScreen) exStyle = ModernTopmost() ? WS_EX_TOPMOST : 0;
    RECT area;
    if (borderless) {
        MONITORINFO monitor{sizeof monitor};
        GetMonitorInfoA(ModernMonitor(window), &monitor);
        area = monitor.rcMonitor;
        Log("display: borderless window %ld,%ld %ldx%ld, topmost %d", area.left, area.top, area.right - area.left,
            area.bottom - area.top, exStyle == WS_EX_TOPMOST ? 1 : 0);
    } else {
        if (fullScreen) {
            area = {0, 0, field(0x71), field(0x75)};
            if (onChosen) OffsetRect(&area, chosen.rcMonitor.left, chosen.rcMonitor.top);
        } else {
            area = {field(0x89), field(0x8d), field(0x71) + field(0x89), field(0x75) + field(0x8d)};
        }
        AdjustWindowRectEx(&area, style, FALSE, exStyle);
    }
    SetWindowLongA(window, GWL_STYLE, style);
    SetWindowLongA(window, GWL_EXSTYLE, exStyle);
    MoveWindow(window, area.left, area.top, area.right - area.left, area.bottom - area.top, TRUE);
    // (WS_EX_TOPMOST only changes through SetWindowPos; SetWindowLong leaves it as it was)
    SetWindowPos(window, exStyle & WS_EX_TOPMOST ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    GetClientRect(window, &area);
    if (fullScreen || borderless) CallVirtual<void>(renderer, 55, field(0x71), field(0x75));
    else CallVirtual<void>(renderer, 55, area.right - area.left, area.bottom - area.top);
    SetWindowTextA(window, title);
    ShowWindow(window, SW_SHOW);
    SetForegroundWindow(window);
    GetWindowRect(window, &area);
    SetCursorPos((area.left + area.right) >> 1, (area.top + area.bottom) >> 1);
    Field<int32_t>(renderer, 0x6a) = (area.left + area.right) >> 1;  // (m_mouseX / m_mouseY)
    Field<int32_t>(renderer, 0x6e) = (area.top + area.bottom) >> 1;
    CallVirtual<void>(renderer, 34, 1u);
}

// #38 ZRenderWintel::HandleMessage 0x6d0440: the keys of the mod first (F8 overlay, F10 HUD, F12 screenshot, F5 / F9
// with SaveMenuKeys); a key they take does not reach the game.
LRESULT(__thiscall* g_handleMessage)(void*, UINT, WPARAM, LPARAM);
LRESULT __fastcall HandleMessage(void* renderer, void*, UINT message, WPARAM wParam, LPARAM lParam) {
    if (ModernHotkey(message, wParam, lParam)) return 0;
    return g_handleMessage(renderer, message, wParam, lParam);
}

// #39 ZWINDOW_IngameMenu::HandleMessage 0x566640: after the show message F5 / F9 sent, their button pressed.
uint32_t(__thiscall* g_ingameMessage)(void*, uint32_t, uint32_t);
uint32_t __fastcall IngameMessage(void* menu, void*, uint32_t message, uint32_t data) {
    uint32_t result = g_ingameMessage(menu, message, data);
    IngameMenuHandled(menu);
    return result;
}

}  // namespace

// #5 ZWINDOW_GraphicsMenu::ReadSettings 0x571e40, its resolution item (case 13 at 0x57221c): with the table following
// the display (Renderer=Vulkan, DynamicResolutionMenu) the entry of the current width and height, else the desktop's
// (RenderScale makes the picture another size), else the first of its width; -1: none (nothing selected).
extern "C" int32_t __cdecl ResolutionEntry() {
    const auto* modes = reinterpret_cast<const uint32_t*>(0x78c820);  // ({width, height, 32, 0} x 5)
    int32_t width = Field<int32_t>(Sys(), 0x79), height = Field<int32_t>(Sys(), 0x7d);
    int32_t selected = -1, sameWidth = -1;
    for (int32_t i = 0; i < 5; ++i) {
        if (static_cast<int32_t>(modes[4 * i]) != width) continue;
        if (sameWidth < 0) sameWidth = i;
        if (height > 0 && static_cast<int32_t>(modes[4 * i + 1]) == height) selected = i;
    }
    if (selected < 0) {
        DEVMODEA desktop{};
        desktop.dmSize = sizeof desktop;
        if (EnumDisplaySettingsA(ModernMonitorDevice(), ENUM_CURRENT_SETTINGS, &desktop))
            for (int32_t i = 0; i < 5; ++i)
                if (modes[4 * i] == desktop.dmPelsWidth && modes[4 * i + 1] == desktop.dmPelsHeight) {
                    selected = i;
                    break;
                }
    }
    return selected < 0 ? sameWidth : selected;
}
__declspec(naked) void ResolutionEntryThunk() {  // eax: the entry or -1; every other register kept
    __asm {
        push ecx
        push edx
        call ResolutionEntry
        pop edx
        pop ecx
        ret
    }
}

namespace {
bool Set(const char* key) {
    char text[32];
    ModernSettingText(key, text, sizeof(text));
    return *text != 0;
}
}  // namespace

void AddWindowHooks() {
    // (keys and windows only with a ReContracts.ini: without it the game stays the original)
    if (GetFileAttributesA(ConfigPath()) == INVALID_FILE_ATTRIBUTES) return;
    AddHook(0x6d0440, &HandleMessage, &g_handleMessage, "ZRenderWintel::HandleMessage");
    if (ModernSetting("SaveMenuKeys", 0)) AddHook(0x566640, &IngameMessage, &g_ingameMessage, "ZWINDOW_IngameMenu::HandleMessage");
    if (Set("Resolution") || Set("WindowMode") || Set("WindowSize")) AddHook(0x41d260, &ReadOptions, &g_readOptions, "SysReadWintelOptions");
    if (ModernWindowStyleValue() != ModernWindowStyle::Original)
        AddHook(0x6d0f40, &ApplyWindowMode, &g_applyWindowMode, "ZRenderWintel::ApplyWindowMode");
    if (MenuFollowsDisplay()) {  // (set by the Vulkan renderer's OfferDisplayMode, before the hooks are added)
        // mov eax, [0x793ddc]; mov eax, [eax + 0x79]; cmp eax, 0x400; jg ... ->
        // call ResolutionEntryThunk; test eax, eax; jl <end of case 0x572294>; push 1; push eax; jmp <select 0x57228a>; nop
        const uint8_t original[15] = {0xa1, 0xdc, 0x3d, 0x79, 0x00, 0x8b, 0x40, 0x79, 0x3d, 0x00, 0x04, 0x00, 0x00, 0x7f, 0x2a};
        uint8_t bytes[15] = {0xe8, 0, 0, 0, 0, 0x85, 0xc0, 0x7c, 0x6f, 0x6a, 0x01, 0x50, 0xeb, 0x60, 0x90};
        int32_t relative = static_cast<int32_t>(reinterpret_cast<uint32_t>(&ResolutionEntryThunk) - (0x57221c + 5));
        memcpy(bytes + 1, &relative, 4);
        PatchBytes(0x57221c, original, bytes, 15, "graphics menu (resolution entry by width and height)");
    }
}
