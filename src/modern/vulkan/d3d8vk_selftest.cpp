// Renderer=Vulkan on the device: a device made, used and let go with its window, and again on a new window - as the
// game's render switch (0x41c3c0) does (graphics options left: renderer released, window destroyed, both made anew).
// And a menu walk for device runs without hands (VulkanMenuDemo=...).
#include "log.h"
#include "modern/gamepad.h"
#include "modern/modern.h"
#include "modern/vulkan/d3d8vk.h"
#include "selftest.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace vk8;

// (Renderer=Vulkan, or Auto with a Vulkan loader: InstallVulkanRenderer put Direct3DCreate8 into the exe's import)
static bool VulkanConfigured() { return *reinterpret_cast<void**>(0x70d464) == reinterpret_cast<void*>(&Direct3DCreate8); }

// Three rounds: a window, a device on it, cleared and presented, the clear colour read back from the back buffer,
// the device released (the core lets the window go at once, while it still exists), the window destroyed.
SELFTEST(Vulkan_device_remade_on_a_new_window) {
    if (!VulkanConfigured()) return snprintf(failure, failureSize, "the Vulkan renderer is off: nothing to do"), true;
    Core& core = GetCore();
    IDirect3D8* d3d = Direct3DCreate8(kD3DSdkVersion8);
    for (int round = 0; round < 3; ++round) {
        UINT w = 256 + 64 * round, h = 192;
        HWND window = CreateWindowExA(0, "STATIC", "vk8 test", WS_POPUP | WS_VISIBLE, 0, 0, static_cast<int>(w),
                                      static_cast<int>(h), nullptr, nullptr, nullptr, nullptr);
        D3DPRESENT_PARAMETERS8 p{};
        p.BackBufferWidth = w, p.BackBufferHeight = h, p.BackBufferFormat = D3DFMT_A8R8G8B8, p.BackBufferCount = 1;
        p.SwapEffect = D3DSWAPEFFECT_DISCARD, p.hDeviceWindow = window, p.Windowed = TRUE;
        p.EnableAutoDepthStencil = TRUE, p.AutoDepthStencilFormat = D3DFMT_D24S8;
        IDirect3DDevice8* device = nullptr;
        // (FPU_PRESERVE: the x87 of the game's thread stays as it is)
        if (d3d->CreateDevice(0, D3DDEVTYPE_HAL, window, D3DCREATE_HARDWARE_VERTEXPROCESSING | 0x2, &p, &device) != D3D_OK) {
            DestroyWindow(window);
            d3d->Release();
            return snprintf(failure, failureSize, "round %d: CreateDevice failed", round), false;
        }
        D3DCOLOR colour = 0xff102030u + static_cast<D3DCOLOR>(round) * 0x010101u;
        bool presented = true;
        for (int frame = 0; frame < 3; ++frame) {
            device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, colour, 1.0f, 0);
            presented &= device->Present(nullptr, nullptr, nullptr, nullptr) == D3D_OK;
        }
        bool claimed = core.window != nullptr && core.hwnd == window;
        device->Clear(0, nullptr, D3DCLEAR_TARGET, colour, 1.0f, 0);
        IDirect3DSurface8* back = nullptr;
        device->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &back);
        D3DLOCKED_RECT locked{};
        uint32_t pixel = 0;
        if (back && back->LockRect(&locked, nullptr, D3DLOCK_READONLY) == D3D_OK) {
            memcpy(&pixel, static_cast<uint8_t*>(locked.pBits) + locked.Pitch * (h / 2) + 4 * (w / 2), 4);
            back->UnlockRect();
        }
        if (back) back->Release();
        device->Release();
        bool released = core.window == nullptr && IsWindow(window);
        DestroyWindow(window);
        if (!presented || !claimed || pixel != colour || !released) {
            d3d->Release();
            return snprintf(failure, failureSize, "round %d: presented %d, window taken %d, pixel %08x (cleared %08x), let go %d",
                            round, presented, claimed, pixel, static_cast<uint32_t>(colour), released), false;
        }
    }
    d3d->Release();
    snprintf(failure, failureSize, "3 devices on 3 windows: presented, read back, let go with their windows");
    return true;
}

// The graphics menu's resolution table after OfferDisplayMode (DllMain): with DynamicResolutionMenu=1 entry 3 is
// the display's mode (or MenuResolution's) and the other four stay the game's; with 0 the old single-height patch.
SELFTEST(Vulkan_menu_offers_the_display_mode) {
    if (!VulkanConfigured()) return snprintf(failure, failureSize, "the Vulkan renderer is off: nothing to do"), true;
    char wanted[32];
    ModernSettingText("MenuResolution", wanted, sizeof(wanted));
    unsigned width = 0, height = 0;
    if (sscanf(wanted, "%ux%u", &width, &height) != 2) {
        DEVMODEA dm{};
        dm.dmSize = sizeof(dm);
        EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &dm);
        width = dm.dmPelsWidth, height = dm.dmPelsHeight;
    }
    static const unsigned kGame[5][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 1024}, {1600, 1200}};
    const bool dynamicMenu = ModernSetting("DynamicResolutionMenu", 1) != 0;
    auto* modes = reinterpret_cast<const uint32_t(*)[4]>(0x78c820);
    auto* texts = reinterpret_cast<const char* const*>(0x76b700);
    int offered = -1;
    for (int i = 0; i < 5; ++i) {
        unsigned w = dynamicMenu ? (i == 3 ? width : kGame[i][0]) : kGame[i][0];
        unsigned h = dynamicMenu ? (i == 3 ? height : kGame[i][1]) : (kGame[i][0] == width ? height : kGame[i][1]);
        char text[16];
        snprintf(text, sizeof(text), "%ux%u", w, h);
        if (modes[i][0] != w || modes[i][1] != h || modes[i][2] != 32 || strcmp(texts[i], text))
            return snprintf(failure, failureSize, "entry %d: %ux%u '%s', expected %s (dynamic %d)", i, modes[i][0],
                            modes[i][1], texts[i], text, dynamicMenu), false;
        if (modes[i][0] == width) offered = i;
    }
    if (dynamicMenu) offered = 3;  // (the display's mode, even when one of the game's entries has the same width)
    snprintf(failure, failureSize, "display %ux%u: %s (dynamic menu %d)", width, height,
             offered < 0 ? "no entry of its width" : texts[offered], dynamicMenu);
    return true;
}

// For device runs without hands: VulkanMenuDemo=start@0.5,down@24,back+start@26,... - a virtual pad (made the gamepad
// module's, as Gamepad_demo_timeline does) pressing each button (or buttons together) at its second after the late
// tests (held 0.25 s).
namespace vk8test {
struct Press {
    uint32_t buttons;
    float at;
};
Press g_presses[64];
int g_count;
SDL_Joystick* g_pad;
DWORD __stdcall MenuDemo(void*) {
    ULONGLONG start = GetTickCount64();
    for (int i = 0; i < g_count; ++i) {
        while (GetTickCount64() - start < static_cast<ULONGLONG>(g_presses[i].at * 1000.0f)) Sleep(10);
        for (int b = 0; b < 32; ++b)
            if (g_presses[i].buttons >> b & 1) SDL_SetJoystickVirtualButton(g_pad, b, true);
        Sleep(250);
        for (int b = 0; b < 32; ++b)
            if (g_presses[i].buttons >> b & 1) SDL_SetJoystickVirtualButton(g_pad, b, false);
        Log("vulkan menu demo: %.1f s buttons 0x%x", g_presses[i].at, g_presses[i].buttons);
    }
    return 0;
}
}  // namespace vk8test

SELFTEST_LATE(Vulkan_menu_demo) {
    using namespace vk8test;
    char steps[512];
    ModernSettingText("VulkanMenuDemo", steps, sizeof(steps));
    if (!steps[0]) return snprintf(failure, failureSize, "no VulkanMenuDemo in ReContracts.ini: nothing played"), true;
    static const struct { const char* name; SDL_GamepadButton button; } kNames[] = {
        {"a", SDL_GAMEPAD_BUTTON_SOUTH}, {"b", SDL_GAMEPAD_BUTTON_EAST}, {"x", SDL_GAMEPAD_BUTTON_WEST},
        {"y", SDL_GAMEPAD_BUTTON_NORTH}, {"start", SDL_GAMEPAD_BUTTON_START}, {"back", SDL_GAMEPAD_BUTTON_BACK},
        {"up", SDL_GAMEPAD_BUTTON_DPAD_UP}, {"down", SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {"left", SDL_GAMEPAD_BUTTON_DPAD_LEFT},
        {"right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT}};
    g_count = 0;
    for (char* item = strtok(steps, ","); item && g_count < 64; item = strtok(nullptr, ",")) {
        char* at = strchr(item, '@');
        if (!at) continue;
        *at = 0;
        uint32_t buttons = 0;
        for (char* name = item; *name;) {
            char* end = name + strcspn(name, "+");
            char saved = *end;
            *end = 0;
            for (const auto& n : kNames)
                if (!strcmp(name, n.name)) buttons |= 1u << n.button;
            name = saved ? end + 1 : end;
        }
        if (buttons) g_presses[g_count++] = {buttons, static_cast<float>(atof(at + 1))};
    }
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "ReContracts menu demo pad";
    SDL_JoystickID id = ModernSdlInit(SDL_INIT_GAMEPAD) ? SDL_AttachVirtualJoystick(&desc) : 0;
    g_pad = id ? SDL_OpenJoystick(id) : nullptr;
    if (!g_pad) return snprintf(failure, failureSize, "virtual pad: %s", SDL_GetError()), false;
    GamepadTestUse(true, id, -1);
    if (HANDLE thread = CreateThread(nullptr, 0, MenuDemo, nullptr, 0, nullptr)) CloseHandle(thread);
    snprintf(failure, failureSize, "%d presses playing", g_count);
    return true;
}
