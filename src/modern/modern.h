#pragma once
#include <cstdint>

// The modern paths (gamepad, GPU renderer, display options): off unless ReContracts.ini next to the game turns them on,
// so the game - and every differential test - runs as the original by default.

// [ReContracts] <key>=<int> in ReContracts.ini beside HitmanContracts.exe (read once per key and cached by the caller).
int ModernSetting(const char* key, int fallback);
// [ReContracts] <key>=<text> (e.g. Renderer=Vulkan) into out; "" when absent.
void ModernSettingText(const char* key, char* out, unsigned size);

// The graphics menu's resolution table was made to follow the display (Renderer=Vulkan, DynamicResolutionMenu=1):
// ZWINDOW_GraphicsMenu::ReadSettings then selects by width and height instead of the game's fixed widths.
bool MenuFollowsDisplay();

// FpsLimit=N (at most N frames a second; the game's logic runs per frame, its enemies aim wildly past 60): once per
// shown frame, waits until the frame's turn. Called by the Vulkan renderer's Present, else after the game's
// ZRenderD3D::Present (the original D3D8 path); ModernFramesPaced counts the calls so a frame is paced once.
void ModernPaceFrame();
uint64_t ModernFramesPaced();

// SDL3 brought up once for the given subsystems (SDL_INIT_GAMEPAD, SDL_INIT_VIDEO ...), shared by all modern parts.
// SDL never pumps the game's Win32 message loop (SDL_HINT_WINDOWS_ENABLE_MESSAGELOOP 0): the game's own loop stays in
// charge; callers update what they use (SDL_UpdateGamepads ...). False when SDL failed (logged).
bool ModernSdlInit(uint32_t subsystems);
