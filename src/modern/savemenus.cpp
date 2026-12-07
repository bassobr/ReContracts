// F5 / F9 (SaveMenuKeys=1): the game's own Save / Load window, opened as its in-game menu's buttons 2 / 3 open them -
// the menu told MSG_SHOWINGAMEMENU (as the level controls tell it on Esc), which it handles at once; the button is
// pressed in that handling. Saving and loading stay the game's: a direct call into its save sequence asserts, and
// StartSave on a closed Save window does nothing.
#include "modern/savemenus.h"
#include "log.h"
#include "patcher.h"
#include <cstdint>

namespace {
uint32_t g_pending = 0;  // (the in-game menu's button to press while it handles the show message)
uint8_t* Sys() { return *reinterpret_cast<uint8_t**>(0x793ddc); }
const char* Text(uint32_t address) { return reinterpret_cast<const char*>(address); }
}  // namespace

bool OpenSaveWindow(bool load) {
    uint8_t* scene = Sys() ? *reinterpret_cast<uint8_t**>(Sys() + 0xa5) : nullptr;
    const char* what = load ? "Load" : "Save";
    uint32_t handle = 0;
    if (scene) CallVirtual<void>(OrigFn<void*(__thiscall*)(void*)>(0x427970)(scene), 34, Text(0x765c70), &handle);  // "rINGAMEMENU"
    if (!handle) return Log("F5/F9: no in-game menu here (%s)", what), false;
    uint32_t id = OrigFn<uint32_t(__thiscall*)(void*, const char*, uint32_t)>(0x425ee0)(scene, Text(0x765c5c), 0u);  // "MSG_SHOWINGAMEMENU"
    g_pending = load ? 3 : 2;
    OrigFn<void(__thiscall*)(void*, uint32_t, uint32_t, uint32_t)>(0x43fce0)(OrigFn<void*(__thiscall*)(void*, uint32_t)>(0x4299a0)(scene, handle), handle, id, 1u);
    bool taken = g_pending == 0;
    g_pending = 0;  // (not handled now: never pressed later by surprise)
    Log("F5/F9: %s window %s", what, taken ? "opened" : "not opened (the in-game menu did not take the message)");
    return taken;
}

void IngameMenuHandled(void* menu) {
    if (!g_pending) return;
    uint32_t button = g_pending;
    g_pending = 0;
    CallVirtual<uint8_t>(menu, 33, button);  // (ZWINDOW_IngameMenu::Pressed)
}
