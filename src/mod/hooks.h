#pragma once
#include <cstddef>
#include <cstdint>

// Detours on the game's original functions (MinHook): the detour runs instead of the function and can call the
// original through the trampoline stored in `original`. Hooks are collected first and switched on together.

// One detour at `address` (a function entry of HitmanContracts.exe). False (logged) when MinHook refuses it.
bool AddHook(uint32_t address, void* detour, void** original, const char* name);
// Typed form: AddHook(0x6ce7d0, &AspectRatioDetour, &g_aspectRatio, "ZRenderWintel::AspectRatio"). A __thiscall
// original takes a __fastcall detour with an unused second (edx) parameter, so the two types may differ.
template <typename D, typename O> bool AddHook(uint32_t address, D detour, O* original, const char* name) {
    return AddHook(address, reinterpret_cast<void*>(detour), reinterpret_cast<void**>(original), name);
}
// Every added hook switched on; the count of hooks in place.
int EnableHooks();
// The count of patches applied.
int PatchCount();
// A few bytes of the game changed (an immediate, an operand's address, a call, a data table) after checking that
// they are what this build has there; false (logged) otherwise, and nothing is written.
bool PatchBytes(uint32_t address, const void* expected, const void* bytes, size_t size, const char* name);

// The hooks of each feature, added only when ReContracts.ini turns the feature on.
void AddGamepadHooks();
void AddGraphicsHooks();
void AddWidescreenHooks();
void AddWindowHooks();
void AddSaveHooks();
// FpsLimit on the original D3D8 path; `beforeFrame` (the test build's late self-tests) called at each frame's start.
void AddFrameHooks(void (*beforeFrame)());
