#pragma once
#include <cstdint>

// The modern gamepad (SDL3; settings in docs/MODERN.md): off unless ReContracts.ini says Gamepad=1. The pad acts
// through the game's own inputs - each button and stick direction holds the game keys it is bound to (K_..., M_...,
// GC_... names) in every action map's key table, so the game's bindings and menus apply; the right stick moves the
// mouse (sys +0x7fd / +0x801). Keyboard and mouse keep working beside it.

// Once per input frame (from InputPadKeys 0x411f90, game thread): the pad polled (SDL_UpdateGamepads, no events),
// opened when one appears and let go when it is lost, its controls read, the right stick's look added to the mouse.
void GamepadFrame();
// In an action map's update (0x408aa0) around its devices: before them (raise false) the keys the pad can hold
// cleared - their devices rewrite them - and after them (raise true) the held ones set (0x7f).
void GamepadKeys(uint8_t* table, uint32_t count, bool raise);

// Each frame from the in-game interface's update (ZWINGROUP_CUI 0x559ae0): whether its inventory ring is open. The
// ring pauses the scene - a menu for the pad - and a control pressed there takes the ring's layer (Ring_<control>:
// b closes it, dpdown drops, left / right swapped - the game turns it to the next item for the left arrow).
void GamepadInventoryRing(bool open);

// The game's vibration of its pad 0 (the input system's pad feedback, zsysinput.cpp; the joystick's vf7 codes):
// 0x40000 an effect of kind `value` queued (the game's own queue and waveforms, when its option VibrationMode is on),
// 0x40001 one of {kind, seconds later, strength} at `value`,
// 0x40004 all stopped, 0x40005 effects let through while the scene is paused (`value` != 0: the controls menu). Played
// by GamepadFrame on the pad's motors (x GamepadRumble %). False when the modern pad is off: the original way then.
bool GamepadFeedback(uint32_t code, uint32_t value);
// From SysInit (0x41c820) right before the option store is made (sys vf46), with Gamepad=1: the input system's
// vibration flag (+0x28, vf20) on unless GamepadRumble=0. The store takes that flag as the option VibrationMode (and
// writes it into the game's ini) - left at the constructor's 0, the PC game has it off at every start, whatever its
// ini says, and its menus offer no switch for it.
void GamepadVibrationOption();

// For the self-tests: on with the default mapping (the ini not read), SDL's gamepad `pad` (0: the first found) and
// `menu` -1 (asked of the game) or 0 / 1; off again (everything let go; the ini is read again on the next frame).
void GamepadTestUse(bool on, uint32_t pad, int menu);
// One frame with a fixed frame time (GamepadFrame measures it).
void GamepadStep(float seconds);
