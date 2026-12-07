// Save games (#36 / #37 of docs/HOOK_INVENTORY.md). The PC game keeps a slot as <save folder>\<slot>.blap (Profile's
// SaveFile 0x575670) with its sections <slot>.1 .. .3 (the section store), the folder from the system's vf70 0x4142a0
// (<game>\Save). SaveDir puts that folder elsewhere; SaveBackups keeps a slot's four files as .bak1..3 before the game
// saves over them. (ZSysFile's Savegame\<name>\savedata.bin functions are not the PC game's saves.)
#include "log.h"
#include "mod/hooks.h"
#include "modern/modern.h"
#include "modern/saves.h"
#include "patcher.h"
#include <cstdio>
#include <cstring>

namespace {
uint8_t* Sys() { return *reinterpret_cast<uint8_t**>(0x793ddc); }
const char* CStr(void* text) { return OrigFn<const char*(__thiscall*)(void*)>(0x60a200)(text); }  // (ZString)
const char* GameDirectory() { return CStr(Sys() + 0x12d); }

// sys vf70 0x4142a0: the save folder made in `out` (a ZString; no trailing backslash) - SaveDir's.
void* __fastcall SaveFolder(void*, void*, void* out) {
    char root[0x104];
    ModernSaveRoot(GameDirectory(), root, sizeof root);
    size_t n = strlen(root);
    if (n && (root[n - 1] == '\\' || root[n - 1] == '/')) root[n - 1] = 0;
    OrigFn<void(__thiscall*)(void*, const char*)>(0x609f90)(out, root);  // (ZString from a text)
    return out;
}

// ZEngineDataBase::SaveGame 0x4218b0 (a save's first write, the sections; the profile's .blap follows): the slot's
// files as they are now rotated into .bak1..3 first.
uint8_t(__thiscall* g_saveGame)(void*, uint32_t);
uint8_t __fastcall SaveGame(void* database, void*, uint32_t slot) {
    alignas(4) uint8_t text[0x80];  // (vf70's ZString)
    const char* folder = CStr(CallVirtual<void*>(Sys(), 70, text));
    char file[0x104];
    snprintf(file, sizeof file, "%s\\%u.blap", folder, slot);
    ModernBackupSave(file);
    for (int section = 1; section <= 3; ++section) {
        snprintf(file, sizeof file, "%s\\%u.%d", folder, slot, section);
        ModernBackupSave(file);
    }
    OrigFn<void(__thiscall*)(void*)>(0x609f00)(text);  // (its destructor)
    return g_saveGame(database, slot);
}
}  // namespace

void AddSaveHooks() {
    char saveDir[260];
    ModernSettingText("SaveDir", saveDir, sizeof(saveDir));
    void* unused = nullptr;  // (SaveFolder never calls the original)
    if (*saveDir) AddHook(0x4142a0, &SaveFolder, &unused, "sys vf70 (save folder)");
    if (ModernSetting("SaveBackups", 0)) AddHook(0x4218b0, &SaveGame, &g_saveGame, "ZEngineDataBase::SaveGame");
}
