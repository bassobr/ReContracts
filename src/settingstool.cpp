// ReContractsSettings: ReContracts.ini in a window - the main settings by group, the presets, and the mod's own checks
// (configedit: as ReContractsConfig). Only changed values are written. Every key: ReContractsConfig --list.
// Mouse, keyboard (Tab, arrows, space, Enter, Esc) or a gamepad (SDL3, as the mod): up / down move between the
// fields, left / right change the value, A presses, Start saves, B closes, X / Y choose / write a preset; a message
// box answered with A (Enter) or B (Esc). Test aid: --pad-script "down,right,start" (a virtual pad, a step each 0.4 s).
// Started by Steam (SteamGameId set) or with --launcher it is the game's start window: Play (A / Start), Settings (Y,
// back here when closed), Quit (B). Play starts HitmanContracts.exe beside it with the other arguments and waits for
// it, so a Steam shortcut to this tool counts the game as running.
#include "configedit.h"
#include "log.h"
#include "modern/config.h"
#include <SDL3/SDL.h>
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='x86' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {
struct Row {
    const char* key;  // nullptr: a heading
    const char* label;
};
const Row kLeft[] = {
    {nullptr, "Display"},
    {"Renderer", "Renderer"},
    {"Resolution", "Resolution (auto / WxH)"},
    {"WindowMode", "Window mode"},
    {"Monitor", "Monitor (0: primary)"},
    {"FpsLimit", "Frame limit (fps)"},
    {"VSync", "VSync (-1: as the game)"},
    {"MSAA", "Multisampling"},
    {"Anisotropy", "Anisotropic filtering"},
    {"RenderScale", "Render scale (%)"},
    {"Upscaler", "Upscaler"},
    {"Sharpness", "Sharpness (0-100)"},
    {"PostAA", "Post anti-aliasing"},
    {nullptr, "Picture"},
    {"FovMode", "Field of view"},
    {"FovScale", "Field of view scale (%)"},
    {"HudScale", "HUD and menu scale"},
    {"DrawDistanceScale", "Draw distance"},
    {"LodDistanceScale", "Detail distance"},
    {"WeaponDepthFix", "Weapon before the sky (fix)"},
};
const Row kRight[] = {
    {nullptr, "Shadows and textures"},
    {"ShadowMapSize", "Shadow map size"},
    {"MaxShadows", "Shadows per frame"},
    {"ShadowDistanceScale", "Shadow distance"},
    {"ShadowFilter", "Soft shadows"},
    {"TextureOverride", "HD texture packs"},
    {nullptr, "Gamepad"},
    {"Gamepad", "Gamepad"},
    {"GamepadRumble", "Rumble (%)"},
    {"GamepadLookSpeedX", "Look speed sideways (deg/s)"},
    {"GamepadLookSpeedY", "Look speed up / down (deg/s)"},
    {"GamepadGyro", "Gyro aiming"},
    {"GamepadHoldTime", "Hold time (ms)"},
    {nullptr, "Sound"},
    {"Audio", "Audio (OpenAL: EAX / 3D)"},
    {"AudioHRTF", "Headphones (HRTF)"},
    {nullptr, "Saves and keys"},
    {"SaveBackups", "Save backups"},
    {"SaveMenuKeys", "F5 / F9: save / load"},
    {"SaveDir", "Save folder"},
};
const char* const kPresets[] = {"remaster", "deck", "ultrawide", "original"};

enum Kind { Check, Combo, Edit };
struct Field {
    ConfigKeyInfo info;  // (a copy: ConfigKeyAt fills one static record)
    Kind kind;
    HWND control;
    char loaded[260];
};
Field g_fields[64];
int g_count;
HWND g_window, g_status, g_preset, g_marker, g_first;  // (g_first: the focus at the start)
bool g_launcher;  // (the start window is up)
int g_choice;  // (what closed it: kPlay, kSettings, else Quit)
HANDLE g_game;  // (Play: the started game)
bool g_modal;  // (a message box is up: the pad answers it - A with g_yes, B with g_no)
int g_yes, g_no;
HFONT g_font, g_bold;
enum { kSave = 1, kReload, kClose, kPlay, kSettings, kPreset = 10, kApply, kFirstField = 100 };

const ConfigKeyInfo* Info(const char* key) {  // (valid until the next lookup)
    for (unsigned i = 0; i < ConfigKeyCount(); ++i)
        if (!_stricmp(ConfigKeyAt(i).key, key)) return &ConfigKeyAt(i);
    return nullptr;
}

HWND Make(const char* type, const char* text, DWORD style, int x, int y, int w, int h, int id, HFONT font = g_font) {
    HWND control = CreateWindowExA(!strcmp(type, "EDIT") ? WS_EX_CLIENTEDGE : 0, type, text, WS_CHILD | WS_VISIBLE | style, x,
                                   y, w, h, g_window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), nullptr, nullptr);
    SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return control;
}

int Ask(const char* text, const char* title, UINT type) {
    UINT buttons = type & MB_TYPEMASK;
    g_yes = buttons == MB_YESNOCANCEL || buttons == MB_YESNO ? IDYES : IDOK;
    g_no = buttons == MB_OK ? IDOK : buttons == MB_YESNO ? IDNO : IDCANCEL;
    g_modal = true;
    int answer = MessageBoxA(g_window, text, title, type);
    g_modal = false;
    return answer;
}

const char* Shown(const char* value) { return *value ? value : "(original)"; }  // ("" in a chooser)

void Text(const Field& f, char* out, int size) {
    *out = 0;
    if (f.kind == Check) {
        snprintf(out, size, "%d", SendMessageA(f.control, BM_GETCHECK, 0, 0) == BST_CHECKED ? 1 : 0);
    } else if (f.kind == Combo) {
        LRESULT at = SendMessageA(f.control, CB_GETCURSEL, 0, 0);
        const char* const* choices = ConfigEditChoices(f.info.key);
        if (at >= 0) snprintf(out, size, "%s", choices[at]);
        else snprintf(out, size, "%s", f.loaded);  // (a value the chooser does not offer stays)
    } else {
        GetWindowTextA(f.control, out, size);
    }
}

void Load() {
    for (int i = 0; i < g_count; ++i) {
        Field& f = g_fields[i];
        GetPrivateProfileStringA("ReContracts", f.info.key, f.info.defaultText, f.loaded, sizeof f.loaded, ConfigPath());
        if (f.kind == Check) {
            SendMessageA(f.control, BM_SETCHECK, atoi(f.loaded) ? BST_CHECKED : BST_UNCHECKED, 0);
        } else if (f.kind == Combo) {
            int at = -1, n = 0;
            for (const char* const* c = ConfigEditChoices(f.info.key); *c; ++c, ++n)
                if (!_stricmp(*c, f.loaded)) at = n;
            SendMessageA(f.control, CB_SETCURSEL, at, 0);
        } else {
            SetWindowTextA(f.control, f.loaded);
        }
    }
}

int Changed() {
    int changed = 0;
    for (int i = 0; i < g_count; ++i) {
        char now[260];
        Text(g_fields[i], now, sizeof now);
        changed += strcmp(now, g_fields[i].loaded) != 0;
    }
    return changed;
}

void Status(const char* format, const char* a = "") {
    char text[512];
    snprintf(text, sizeof text, format, a);
    SetWindowTextA(g_status, text);
}

bool Save() {
    int written = 0;
    for (int i = 0; i < g_count; ++i) {
        Field& f = g_fields[i];
        char now[260], error[300];
        Text(f, now, sizeof now);
        if (!strcmp(now, f.loaded)) continue;
        if (!ConfigEditSet(f.info.key, now, error, sizeof error)) {
            Ask( error, "Not saved", MB_ICONWARNING);
            SetFocus(f.control);
            return false;
        }
        ++written;
    }
    Load();  // (clamped values shown as written)
    char text[MAX_PATH + 64];
    if (written) snprintf(text, sizeof text, "Saved %d setting(s) to %s", written, ConfigPath());
    else snprintf(text, sizeof text, "Nothing changed (%s)", ConfigPath());
    SetWindowTextA(g_status, text);
    return true;
}

void ApplyPreset() {
    LRESULT at = SendMessageA(g_preset, CB_GETCURSEL, 0, 0);
    if (at < 0) return;
    char question[256], error[300];
    snprintf(question, sizeof question, "Write the preset \"%s\" into ReContracts.ini?\nIts settings replace yours; others stay.",
             kPresets[at]);
    if (Ask( question, "Preset", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    if (!ConfigEditPreset(kPresets[at], error, sizeof error)) {
        Ask( error, "Preset not written", MB_ICONWARNING);
        return;
    }
    Load();
    Status("Preset \"%s\" written to the file", kPresets[at]);
}

// The marker before the control with the focus (seen from the couch).
void Mark(HWND control) {
    RECT r;
    GetWindowRect(control, &r);
    MapWindowPoints(nullptr, g_window, reinterpret_cast<POINT*>(&r), 2);
    SetWindowPos(g_marker, nullptr, r.left - (r.bottom - r.top), r.top, r.bottom - r.top, r.bottom - r.top, SWP_NOZORDER | SWP_SHOWWINDOW);
    InvalidateRect(g_window, nullptr, TRUE);
}

void Describe(int id) {
    if (HWND control = GetDlgItem(g_window, id)) Mark(control);
    if (id < kFirstField || id >= kFirstField + g_count) return;
    const ConfigKeyInfo* info = &g_fields[id - kFirstField].info;
    char text[512];
    snprintf(text, sizeof text, "%s: %s (default %s)", info->key, info->description, Shown(info->defaultText));
    SetWindowTextA(g_status, text);
}

void Build(int dpi) {
    auto px = [dpi](int v) { return MulDiv(v, dpi, 96); };
    const int row = px(27), labelWidth = px(200), controlWidth = px(170), column = px(16) + labelWidth + controlWidth + px(30);
    char path[MAX_PATH + 32];
    snprintf(path, sizeof path, "Settings file: %s", ConfigPath());
    Make("STATIC", path, SS_LEFT | SS_PATHELLIPSIS, px(16), px(14), 2 * column - px(32), px(20), 0);
    Make("STATIC", "Preset:", SS_LEFT, px(16), px(46), px(60), px(20), 0);
    g_preset = Make("COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, px(80), px(42), px(150), px(200), kPreset);
    for (const char* p : kPresets) SendMessageA(g_preset, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p));
    SendMessageA(g_preset, CB_SETCURSEL, 0, 0);
    Make("BUTTON", "Apply preset", BS_PUSHBUTTON | BS_NOTIFY | WS_TABSTOP, px(240), px(41), px(120), px(26), kApply);
    int bottom = 0;
    for (int side = 0; side < 2; ++side) {
        const Row* rows = side ? kRight : kLeft;
        int count = side ? static_cast<int>(sizeof kRight / sizeof *kRight) : static_cast<int>(sizeof kLeft / sizeof *kLeft);
        int x = px(16) + side * column, y = px(84);
        for (int i = 0; i < count; ++i, y += row) {
            if (!rows[i].key) {
                Make("STATIC", rows[i].label, SS_LEFT, x, y + px(6), labelWidth + controlWidth, px(20), 0, g_bold);
                continue;
            }
            const ConfigKeyInfo* info = Info(rows[i].key);
            if (!info || g_count >= 64) continue;
            Field& f = g_fields[g_count];
            f.info = *info;
            int id = kFirstField + g_count++;
            Make("STATIC", rows[i].label, SS_LEFT, x + px(8), y + px(4), labelWidth - px(8), px(20), 0);
            if (!strcmp(info->type, "int") && info->minimum == 0 && info->maximum == 1) {
                f.kind = Check;
                f.control = Make("BUTTON", "", BS_AUTOCHECKBOX | BS_NOTIFY | WS_TABSTOP, x + labelWidth, y + px(2), px(24), px(22), id);
            } else if (const char* const* choices = ConfigEditChoices(info->key)) {
                f.kind = Combo;
                f.control = Make("COMBOBOX", "", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x + labelWidth, y, controlWidth, px(200), id);
                for (; *choices; ++choices) SendMessageA(f.control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Shown(*choices)));
            } else {
                f.kind = Edit;
                f.control = Make("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, x + labelWidth, y + px(1), controlWidth, px(23), id);
            }
        }
        if (y > bottom) bottom = y;
    }
    bottom += px(12);
    g_status = Make("STATIC", "", SS_LEFT | SS_ENDELLIPSIS | SS_SUNKEN, px(16), bottom, 2 * column - px(32), px(22), 0);
    bottom += px(36);
    Make("BUTTON", "Save", BS_DEFPUSHBUTTON | BS_NOTIFY | WS_TABSTOP, 2 * column - px(16) - 3 * px(110), bottom, px(100), px(28), kSave);
    Make("BUTTON", "Reload", BS_PUSHBUTTON | BS_NOTIFY | WS_TABSTOP, 2 * column - px(16) - 2 * px(110), bottom, px(100), px(28), kReload);
    Make("BUTTON", "Close", BS_PUSHBUTTON | BS_NOTIFY | WS_TABSTOP, 2 * column - px(16) - px(110), bottom, px(100), px(28), kClose);
    g_marker = Make("STATIC", ">", SS_CENTER | SS_CENTERIMAGE, 0, 0, px(20), px(20), 0, g_bold);
    ShowWindow(g_marker, SW_HIDE);
    RECT size = {0, 0, 2 * column, bottom + px(44)};
    AdjustWindowRect(&size, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    SetWindowPos(g_window, nullptr, 0, 0, size.right - size.left, size.bottom - size.top, SWP_NOMOVE | SWP_NOZORDER);
    Load();
    Status("Settings take effect at the game's next start. Select a field for its description.");
    g_first = g_count ? g_fields[0].control : nullptr;  // (a place to start from, marked)
}

void BuildLauncher(int dpi) {
    auto px = [dpi](int v) { return MulDiv(v, dpi, 96); };
    Make("STATIC", "Hitman: Contracts", SS_CENTER, px(16), px(16), px(268), px(20), 0, g_bold);
    Make("STATIC", "with ReContracts", SS_CENTER, px(16), px(38), px(268), px(20), 0);
    g_first = Make("BUTTON", "Play", BS_DEFPUSHBUTTON | BS_NOTIFY | WS_TABSTOP, px(50), px(72), px(200), px(34), kPlay);
    Make("BUTTON", "Settings", BS_PUSHBUTTON | BS_NOTIFY | WS_TABSTOP, px(50), px(114), px(200), px(34), kSettings);
    Make("BUTTON", "Quit", BS_PUSHBUTTON | BS_NOTIFY | WS_TABSTOP, px(50), px(156), px(200), px(34), kClose);
    Make("STATIC", "A: select    Y: settings    B: quit", SS_CENTER, px(16), px(204), px(268), px(20), 0);
    g_marker = Make("STATIC", ">", SS_CENTER | SS_CENTERIMAGE, 0, 0, px(20), px(20), 0, g_bold);
    ShowWindow(g_marker, SW_HIDE);
    RECT size = {0, 0, px(300), px(236)};
    AdjustWindowRect(&size, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    SetWindowPos(g_window, nullptr, 0, 0, size.right - size.left, size.bottom - size.top, SWP_NOMOVE | SWP_NOZORDER);
}

void ToolDir(char* dir) {  // (MAX_PATH chars)
    DWORD n = GetModuleFileNameA(nullptr, dir, MAX_PATH);
    char* slash = n ? strrchr(dir, '\\') : nullptr;
    if (slash) *slash = 0;
}

// HitmanContracts.exe beside this tool, with this tool's arguments but its own (Steam's launch options reach the game).
bool StartGame() {
    char dir[MAX_PATH], line[4096];
    ToolDir(dir);
    int at = snprintf(line, sizeof line, "\"%s\\HitmanContracts.exe\"", dir);
    for (int i = 1; i < __argc && at < static_cast<int>(sizeof line); ++i) {
        if (!strcmp(__argv[i], "--launcher")) continue;
        if (!strcmp(__argv[i], "--pad-script")) {
            ++i;
            continue;
        }
        at += snprintf(line + at, sizeof line - at, " \"%s\"", __argv[i]);
    }
    STARTUPINFOA startup{};
    startup.cb = sizeof startup;
    PROCESS_INFORMATION process;
    if (at >= static_cast<int>(sizeof line) || !CreateProcessA(nullptr, line, nullptr, nullptr, FALSE, 0, nullptr, dir, &startup, &process)) {
        DWORD error = GetLastError();
        char text[MAX_PATH + 64];
        snprintf(text, sizeof text, "Cannot start the game:\n%s\\HitmanContracts.exe", dir);
        Log("launcher: cannot start %s (error %lu)", line, error);
        Ask(text, "ReContracts", MB_ICONWARNING);
        return false;
    }
    Log("launcher: started %s", line);
    CloseHandle(process.hThread);
    g_game = process.hProcess;
    return true;
}

bool MayClose() {
    if (!Changed()) return true;
    int answer = Ask( "Save the changes?", "ReContracts settings", MB_YESNOCANCEL | MB_ICONQUESTION);
    return answer == IDNO || (answer == IDYES && Save());
}

// The gamepad: polled every 16 ms (SDL3; the first pad, or the test aid's virtual one).
SDL_Gamepad* g_pad;
SDL_JoystickID g_only;  // (--pad-script's virtual pad)
uint32_t g_held;
Uint64 g_repeatAt[16];
struct Script {
    char steps[256];
    char* next;
    Uint64 at;
    int down = -1;
    bool active;
} g_script;
enum PadButton { kPadUp, kPadDown, kPadLeft, kPadRight, kPadA, kPadB, kPadX, kPadY, kPadStart, kPadButtons };

// A field's value one step on: a chooser's next entry, a check box toggled, a number by a step of its range (shadow
// map sizes by powers of two), the distance scales by 0.5, HudScale and Resolution through their usual values.
void Step(Field& f, int delta) {
    if (f.kind == Check) {
        SendMessageA(f.control, BM_SETCHECK, SendMessageA(f.control, BM_GETCHECK, 0, 0) == BST_CHECKED ? BST_UNCHECKED : BST_CHECKED, 0);
        return;
    }
    if (f.kind == Combo) {
        LRESULT count = SendMessageA(f.control, CB_GETCOUNT, 0, 0), at = SendMessageA(f.control, CB_GETCURSEL, 0, 0);
        at = at < 0 ? 0 : (at + delta + count) % count;
        SendMessageA(f.control, CB_SETCURSEL, at, 0);
        return;
    }
    char text[64];
    GetWindowTextA(f.control, text, sizeof text);
    auto cycle = [&](const char* const* values, int count) {
        int at = -1;
        for (int i = 0; i < count; ++i)
            if (!_stricmp(values[i], text)) at = i;
        snprintf(text, sizeof text, "%s", values[at < 0 ? 0 : (at + delta + count) % count]);
    };
    if (!_stricmp(f.info.key, "HudScale")) {
        static const char* const kScales[] = {"auto", "100", "125", "150", "175", "200"};
        cycle(kScales, 6);
    } else if (!_stricmp(f.info.key, "Resolution")) {
        static const char* const kModes[] = {"auto", ""};
        cycle(kModes, 2);
    } else if (strstr(f.info.key, "DistanceScale")) {
        double v = atof(text) + 0.5 * delta;
        snprintf(text, sizeof text, "%.1f", v < 0.5 ? 0.5 : v > 10.0 ? 10.0 : v);
    } else if (!strcmp(f.info.type, "int")) {
        int v = atoi(text), range = f.info.maximum - f.info.minimum;
        if (!_stricmp(f.info.key, "ShadowMapSize")) v = delta > 0 ? v * 2 : v / 2;
        else v += delta * (range <= 20 ? 1 : range <= 300 ? 5 : 10);
        snprintf(text, sizeof text, "%d", v < f.info.minimum ? f.info.minimum : v > f.info.maximum ? f.info.maximum : v);
    } else {
        return;  // (free text, e.g. the save folder: the keyboard's)
    }
    SetWindowTextA(f.control, text);
}

Field* Focused() {
    HWND focus = GetFocus();
    for (int i = 0; i < g_count; ++i)
        if (g_fields[i].control == focus) return &g_fields[i];
    return nullptr;
}

void Press(int button) {
    if (g_modal) {  // (the message box: A yes / OK, B cancel - told directly, whichever window has the keys)
        HWND box = GetLastActivePopup(g_window);
        if (box == g_window || (button != kPadA && button != kPadB)) return;
        int id = button == kPadA ? g_yes : g_no;
        Log("pad: message box answered %d", id);
        PostMessageA(box, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(box, id)));
        return;
    }
    HWND focus = GetFocus();
    Field* field = Focused();
    switch (button) {
    case kPadUp:
    case kPadDown:
        if (HWND next = GetNextDlgTabItem(g_window, focus, button == kPadUp)) SetFocus(next);
        break;
    case kPadLeft:
    case kPadRight:
        if (field) Step(*field, button == kPadLeft ? -1 : 1);
        else if (focus == g_preset) SendMessageA(g_preset, CB_SETCURSEL, (SendMessageA(g_preset, CB_GETCURSEL, 0, 0) + (button == kPadLeft ? 3 : 1)) % 4, 0);
        break;
    case kPadA:
        if (field) Step(*field, 1);
        else if (focus && GetDlgCtrlID(focus) < kFirstField && SendMessageA(focus, WM_GETDLGCODE, 0, 0) & (DLGC_BUTTON | DLGC_DEFPUSHBUTTON | DLGC_UNDEFPUSHBUTTON))
            SendMessageA(focus, BM_CLICK, 0, 0);
        break;
    case kPadStart: SendMessageA(g_window, WM_COMMAND, MAKEWPARAM(g_launcher ? kPlay : kSave, BN_CLICKED), 0); break;
    case kPadB: SendMessageA(g_window, WM_COMMAND, MAKEWPARAM(kClose, BN_CLICKED), 0); break;
    case kPadX:
        if (!g_launcher) SendMessageA(g_preset, CB_SETCURSEL, (SendMessageA(g_preset, CB_GETCURSEL, 0, 0) + 1) % 4, 0), SetFocus(g_preset);
        break;
    case kPadY: SendMessageA(g_window, WM_COMMAND, MAKEWPARAM(g_launcher ? kSettings : kApply, BN_CLICKED), 0); break;
    }
}

void PadTick() {
    SDL_UpdateGamepads();
    if (g_pad && !SDL_GamepadConnected(g_pad)) SDL_CloseGamepad(g_pad), g_pad = nullptr;
    if (!g_pad) {
        int n = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&n);
        for (int i = 0; i < n && !g_pad; ++i)
            if (!g_only || ids[i] == g_only) g_pad = SDL_OpenGamepad(ids[i]);
        SDL_free(ids);
    }
    if (g_script.active && SDL_GetTicks() >= g_script.at) {  // (the test aid: each step held 150 ms, 250 ms apart)
        static const char* const kNames[] = {"up", "down", "left", "right", "a", "b", "x", "y", "start"};
        static const SDL_GamepadButton kSdl[] = {SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                                                 SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
                                                 SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_START};
        SDL_Joystick* stick = SDL_GetJoystickFromID(g_only);
        if (g_script.down >= 0) {
            SDL_SetJoystickVirtualButton(stick, kSdl[g_script.down], false);
            g_script.down = -1;
            g_script.at = SDL_GetTicks() + 250;
            g_script.active = g_script.next != nullptr;
        } else if (g_script.next) {
            char* step = g_script.next;
            char* end = step + strcspn(step, ",");
            g_script.next = *end ? end + 1 : nullptr;
            *end = 0;
            for (int i = 0; i < kPadButtons; ++i)
                if (!strcmp(step, kNames[i])) g_script.down = i;
            if (g_script.down >= 0) SDL_SetJoystickVirtualButton(stick, kSdl[g_script.down], true);
            g_script.at = SDL_GetTicks() + 150;
        }
    }
    if (!g_pad) return;
    auto axis = [](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(g_pad, a) / 32767.0f; };
    auto button = [](SDL_GamepadButton b) { return SDL_GetGamepadButton(g_pad, b); };
    float x = axis(SDL_GAMEPAD_AXIS_LEFTX), y = axis(SDL_GAMEPAD_AXIS_LEFTY);
    bool states[kPadButtons] = {button(SDL_GAMEPAD_BUTTON_DPAD_UP) || y < -0.6f, button(SDL_GAMEPAD_BUTTON_DPAD_DOWN) || y > 0.6f,
                             button(SDL_GAMEPAD_BUTTON_DPAD_LEFT) || x < -0.6f, button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) || x > 0.6f,
                             button(SDL_GAMEPAD_BUTTON_SOUTH), button(SDL_GAMEPAD_BUTTON_EAST), button(SDL_GAMEPAD_BUTTON_WEST),
                             button(SDL_GAMEPAD_BUTTON_NORTH), button(SDL_GAMEPAD_BUTTON_START)};
    Uint64 now = SDL_GetTicks();
    for (int i = 0; i < kPadButtons; ++i) {
        bool was = g_held >> i & 1;
        // (held noted first: a press may open a message box, whose loop ticks here again - not a second press)
        g_held = states[i] ? g_held | 1u << i : g_held & ~(1u << i);
        if (states[i] && (!was || (i <= kPadRight && now >= g_repeatAt[i]))) {  // (directions repeat: 400 ms, then 100)
            g_repeatAt[i] = now + (was ? 100 : 400);
            Press(i);
        }
    }
}

LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_COMMAND: {
        int id = LOWORD(wParam), code = HIWORD(wParam);
        if (code == EN_SETFOCUS || code == CBN_SETFOCUS || code == BN_SETFOCUS) Describe(id);
        if (code != BN_CLICKED) return 0;
        if (id == kSave) Save();
        if (id == kReload) Load(), Status("Reloaded %s", ConfigPath());
        if (id == kApply) ApplyPreset();
        if ((id == kPlay && StartGame()) || id == kSettings) g_choice = id, DestroyWindow(window);
        if ((id == kClose || id == IDCANCEL) && MayClose()) DestroyWindow(window);
        return 0;
    }
    case WM_TIMER:
        PadTick();
        return 0;
    case WM_CTLCOLORSTATIC:
        SetBkMode(reinterpret_cast<HDC>(wParam), TRANSPARENT);
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_BTNFACE));
    case WM_CLOSE:
        if (MayClose()) DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, message, wParam, lParam);
}

// A window (the settings or the start window) until it is closed; the gamepad polled meanwhile.
void Run(HINSTANCE instance, int show, const char* title, void (*build)(int dpi), bool pad) {
    g_count = 0;
    g_window = CreateWindowExA(0, "ReContractsSettings", title, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                               CW_USEDEFAULT, CW_USEDEFAULT, 800, 600, nullptr, nullptr, instance, nullptr);
    HDC screen = GetDC(nullptr);
    int dpi = GetDeviceCaps(screen, LOGPIXELSY);
    ReleaseDC(nullptr, screen);
    build(dpi > 0 ? dpi : 96);
    if (pad) SetTimer(g_window, 1, 16, nullptr);
    ShowWindow(g_window, show);
    if (g_first) SetFocus(g_first);
    MSG message;
    while (GetMessageA(&message, nullptr, 0, 0) > 0)
        if (!IsDialogMessageA(g_window, &message)) {
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
}
}  // namespace

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int show) {
    SetProcessDPIAware();
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    bool pad = SDL_Init(SDL_INIT_GAMEPAD);
    LogSetFile("ReContractsSettings.log");  // (never the game's ReContracts.log)
    ConfigInit();  // (--config FILE as ReContractsConfig)
    NONCLIENTMETRICSA metrics{};
    metrics.cbSize = sizeof metrics;
    SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0);
    g_font = CreateFontIndirectA(&metrics.lfMessageFont);
    metrics.lfMessageFont.lfWeight = FW_BOLD;
    g_bold = CreateFontIndirectA(&metrics.lfMessageFont);
    WNDCLASSEXA type{};
    type.cbSize = sizeof type;
    type.lpfnWndProc = Proc;
    type.hInstance = instance;
    type.hCursor = LoadCursor(nullptr, IDC_ARROW);
    type.hbrBackground = GetSysColorBrush(COLOR_BTNFACE);
    type.lpszClassName = "ReContractsSettings";
    type.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    RegisterClassExA(&type);
    bool launcher = getenv("SteamGameId") != nullptr;
    for (int i = 1; i < __argc; ++i) {
        if (!strcmp(__argv[i], "--launcher")) launcher = true;
        if (pad && i + 1 < __argc && !strcmp(__argv[i], "--pad-script")) {  // (test aid: a virtual pad plays the steps)
            SDL_VirtualJoystickDesc desc;
            SDL_INIT_INTERFACE(&desc);
            desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
            desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            desc.name = "ReContracts settings script pad";
            g_only = SDL_AttachVirtualJoystick(&desc);
            SDL_OpenJoystick(g_only);
            snprintf(g_script.steps, sizeof g_script.steps, "%s", __argv[i + 1]);
            g_script.next = g_script.steps;
            g_script.at = SDL_GetTicks() + 1500;
            g_script.active = true;
        }
    }
    Log("ReContractsSettings: %s", launcher ? "start window" : "settings");
    char autoplay[MAX_PATH + 32];  // (test aid: ReContracts.autoplay beside the tool, tools/deck.sh --steam - Play at once)
    ToolDir(autoplay);
    strcat(autoplay, "\\ReContracts.autoplay");
    if (launcher && GetFileAttributesA(autoplay) != INVALID_FILE_ATTRIBUTES && StartGame()) Log("launcher: ReContracts.autoplay");
    else for (;;) {
        if (launcher) {
            g_launcher = true, g_choice = 0;
            Run(instance, show, "ReContracts", BuildLauncher, pad);
            g_launcher = false;
            if (g_choice != kSettings) break;
        }
        Run(instance, show, "ReContracts - Settings", Build, pad);
        if (!launcher) break;
    }
    if (!g_game) return 0;
    SDL_Quit();  // (the pad is the game's now)
    WaitForSingleObject(g_game, INFINITE);
    DWORD code = 0;
    GetExitCodeProcess(g_game, &code);
    Log("launcher: the game ended (exit code %lu)", code);
    return static_cast<int>(code);
}
