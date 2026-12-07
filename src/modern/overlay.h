#pragma once
#include <SDL3/SDL.h>
#include <windows.h>

// In-game settings overlay (F8, or back+start on the gamepad: gamepad.cpp) over the Vulkan present; the central
// ReContracts key table is the source of defaults/ranges, and changes are written to ReContracts.ini immediately.
bool OverlayKey(UINT message, WPARAM key, LPARAM flags);  // true: consumed
bool OverlayIsOpen();
bool OverlaySupported();  // a claimed Vulkan window/present (D3D8 has no overlay)
void OverlayRender(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target, SDL_GPUTextureFormat format, Uint32 width,
                   Uint32 height);
