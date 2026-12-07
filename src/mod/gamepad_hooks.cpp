// Hooks #31-#35 of docs/HOOK_INVENTORY.md: the modern gamepad (Gamepad=1) in the game's input frame, its action maps'
// key tables, its joystick set-up, its pad vibration and its vibration option. Without Gamepad=1 nothing is hooked.
#include "log.h"
#include "mod/hooks.h"
#include "modern/gamepad.h"
#include "modern/modern.h"
#include "patcher.h"
#include <cstdint>
#include <cstring>

namespace {
template <typename T> T& Field(void* object, int32_t offset) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset); }

// #31 InputPadKeys 0x411f90 (once per input frame): the pad polled first; its look is added to the mouse move.
void(__fastcall* g_inputPadKeys)(void*);
void __fastcall InputPadKeys(void* input) {
    GamepadFrame();
    g_inputPadKeys(input);
}

// #32 ActionMapUpdate 0x408aa0: the keys the pad can hold cleared before the map's devices write theirs (its start
// reads no key), and the held ones set after the last of its four pad reads 0x408850 (pad 3; only called there).
uint32_t(__fastcall* g_actionMapUpdate)(uint8_t*);
uint32_t __fastcall ActionMapUpdate(uint8_t* map) {
    GamepadKeys(Field<uint8_t*>(map, 0x1324), Field<uint32_t>(map, 0x1218), false);
    return g_actionMapUpdate(map);
}
void(__thiscall* g_readPad)(void*, uint32_t, uint32_t);
void __fastcall ReadPad(uint8_t* map, void*, uint32_t pad, uint32_t bindings) {
    g_readPad(map, pad, bindings);
    if (pad == 3) GamepadKeys(Field<uint8_t*>(map, 0x1324), Field<uint32_t>(map, 0x1218), true);
}

// #33 JoystickOpen 0x412ac0: the pad is SDL's - as the original up to its CreateDevice, then "no joystick".
uint8_t __fastcall JoystickOpen(uint8_t* joystick, void*, void*) {
    CallVirtual<void>(Field<void*>(joystick, 0xc6), 0, 0u);
    Field<void*>(joystick, 0x12) = nullptr;
    return 0;
}

// #34 the input system's pad vibration: pad 0 to the modern pad (GamepadFeedback, which plays the game's own queue on
// its motors); other pads as the original (which hands them to its DirectInput joysticks).
uint8_t(__thiscall* g_padEffect)(void*, uint32_t, uint32_t);
uint8_t __fastcall PadEffect(void* input, void*, uint32_t pad, uint32_t kind) {
    if (!pad && GamepadFeedback(0x40000, kind)) return 1;
    return g_padEffect(input, pad, kind);
}
uint8_t(__thiscall* g_padEffectAt)(void*, uint32_t, uint32_t, float, float);
uint8_t __fastcall PadEffectAt(void* input, void*, uint32_t pad, uint32_t kind, float seconds, float strength) {
    uint32_t effect[3] = {kind};
    memcpy(effect + 1, &seconds, 4), memcpy(effect + 2, &strength, 4);
    if (!pad && GamepadFeedback(0x40001, reinterpret_cast<uint32_t>(effect))) return 1;
    return g_padEffectAt(input, pad, kind, seconds, strength);
}
uint8_t(__thiscall* g_padStop)(void*, uint32_t);
uint8_t __fastcall PadStop(void* input, void*, uint32_t pad) {
    if (!pad && GamepadFeedback(0x40004, 0)) return 1;
    return g_padStop(input, pad);
}
uint8_t(__thiscall* g_padWhilePaused)(void*, uint32_t, uint32_t);
uint8_t __fastcall PadWhilePaused(void* input, void*, uint32_t pad, uint32_t on) {
    if (!pad && GamepadFeedback(0x40005, on)) return 1;
    return g_padWhilePaused(input, pad, on);
}
void(__thiscall* g_padsStop)(void*);
void __fastcall PadsStop(void* input) {
    GamepadFeedback(0x40004, 0);  // (the modern pad is no joystick of the list)
    g_padsStop(input);
}

// #40 ZWINGROUP_CUI::Update 0x559ae0 (vf29, each frame while the in-game interface lives, paused too): whether its
// inventory ring is open (+0xcaa bit 2) - the pad mirrors left / right there.
void(__thiscall* g_cuiUpdate)(void*);
void __fastcall CuiUpdate(uint8_t* cui) {
    GamepadInventoryRing((cui[0xcaa] & 2) != 0);
    g_cuiUpdate(cui);
}

// #35 the vibration option: set right before SysInit 0x41c820 makes the option store (sys vf46 0x41ee80, the system
// interface's vtable 0x70eac8), which takes the input system's flag as VibrationMode.
void(__thiscall* g_makeOptions)(void*);
void __fastcall MakeOptions(void* sys) {
    GamepadVibrationOption();
    g_makeOptions(sys);
}
}  // namespace

void AddGamepadHooks() {
    if (!ModernSetting("Gamepad", 0)) return;
    AddHook(0x411f90, &InputPadKeys, &g_inputPadKeys, "InputPadKeys");
    AddHook(0x408aa0, &ActionMapUpdate, &g_actionMapUpdate, "ActionMapUpdate");
    AddHook(0x408850, &ReadPad, &g_readPad, "ActionMap pad read");
    uint8_t(__fastcall* unused)(uint8_t*, void*, void*) = nullptr;  // (never calls the original)
    AddHook(0x412ac0, &JoystickOpen, &unused, "JoystickOpen");
    AddHook(0x410b50, &PadEffect, &g_padEffect, "ZSysInput::PadEffect");
    AddHook(0x410b80, &PadEffectAt, &g_padEffectAt, "ZSysInput::PadEffectAt");
    AddHook(0x410bd0, &PadStop, &g_padStop, "ZSysInput::PadStop");
    AddHook(0x410c00, &PadWhilePaused, &g_padWhilePaused, "ZSysInput::PadWhilePaused");
    AddHook(0x410c80, &PadsStop, &g_padsStop, "ZSysInput::PadsStop");
    AddHook(0x41ee80, &MakeOptions, &g_makeOptions, "sys vf46 (option store)");
    AddHook(0x559ae0, &CuiUpdate, &g_cuiUpdate, "ZWINGROUP_CUI::Update");
}
