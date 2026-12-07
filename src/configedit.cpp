#include "configedit.h"
#include "modern/config.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
const ConfigKeyInfo* Find(const char* key) {
    for (unsigned i = 0; i < ConfigKeyCount(); ++i)
        if (!_stricmp(ConfigKeyAt(i).key, key)) return &ConfigKeyAt(i);
    return nullptr;
}

struct Choices {
    const char* key;
    const char* values[6];
};
const Choices kChoices[] = {
    {"Renderer", {"Auto", "Vulkan", "D3D", "", nullptr}},
    {"WindowMode", {"original", "fullscreen", "borderless", "windowed", nullptr}},
    {"Upscaler", {"linear", "bicubic", "cas", nullptr}},
    {"PostAA", {"off", "fxaa", nullptr}},
    {"FovMode", {"original", "auto", nullptr}},
    {"Audio", {"", "OpenAL", nullptr}},
    {"MSAA", {"0", "2", "4", "8", nullptr}},
    {"VSync", {"-1", "0", "1", nullptr}},
};

bool Fail(char* error, unsigned size, const char* format, const char* a, const char* b = "") {
    snprintf(error, size, format, a, b);
    return false;
}

bool TextValueValid(const char* key, const char* value) {
    if (const char* const* choices = ConfigEditChoices(key)) {
        for (; *choices; ++choices)
            if (!_stricmp(value, *choices)) return true;
        return false;
    }
    if (!_stricmp(key, "HudScale")) {
        if (!_stricmp(value, "auto") || !*value) return true;
        char* end = nullptr;
        long v = strtol(value, &end, 10);
        return end != value && !*end && v >= 50 && v <= 500;
    }
    if (!_stricmp(key, "Resolution") || !_stricmp(key, "WindowSize") || !_stricmp(key, "MenuResolution")) {
        if (!*value || !_stricmp(value, "auto") || !_stricmp(value, "desktop")) return true;
        unsigned w = 0, h = 0;
        return sscanf(value, "%ux%u", &w, &h) == 2 && w >= 320 && h >= 240;
    }
    return true;
}
}  // namespace

const char* const* ConfigEditChoices(const char* key) {
    for (const Choices& c : kChoices)
        if (!_stricmp(c.key, key)) return c.values;
    return nullptr;
}

bool ConfigEditSet(const char* key, const char* value, char* error, unsigned size) {
    const ConfigKeyInfo* info = Find(key);
    if (!info) return Fail(error, size, "unknown key: %s", key);
    char text[32];
    if (!strcmp(info->type, "int")) {
        char* end = nullptr;
        // (decimal as the mod reads it - 08 is 8 - and hexadecimal only with 0x)
        bool hex = value[0] == '0' && (value[1] == 'x' || value[1] == 'X');
        long parsed = strtol(value, &end, hex ? 16 : 10);
        if (end == value) return Fail(error, size, "%s needs an integer", key);
        if (parsed < info->minimum) parsed = info->minimum;
        if (parsed > info->maximum) parsed = info->maximum;
        snprintf(text, sizeof text, "%ld", parsed);
        value = text;
    }
    if (!TextValueValid(key, value)) return Fail(error, size, "%s: invalid value \"%s\"", key, value);
    if (!WritePrivateProfileStringA("ReContracts", key, value, ConfigPath())) return Fail(error, size, "cannot write %s to %s", key, ConfigPath());
    return true;
}

bool ConfigEditPreset(const char* name, char* error, unsigned size) {
    struct Preset {
        const char* name;
        const char* settings;  // key=value;...
    };
    static const Preset kPresets[] = {
        {"original", "Renderer=D3D;Resolution=;WindowMode=original;Upscaler=linear;Sharpness=0;PostAA=off;MSAA=0;"
                     "Anisotropy=0;FovMode=original;HudScale=100;Gamepad=0;SaveBackups=0;Audio=;SaveMenuKeys=0;"
                     "WeaponDepthFix=0;ConfigVersion=2"},
        {"remaster", "Renderer=Auto;Resolution=auto;WindowMode=borderless;Upscaler=bicubic;Sharpness=20;PostAA=off;"
                     "MSAA=4;Anisotropy=16;FovMode=auto;HudScale=auto;Gamepad=1;GamepadRumble=100;SaveBackups=1;"
                     "FpsLimit=60;Audio=OpenAL;SaveMenuKeys=1;WeaponDepthFix=1;ConfigVersion=2"},
        {"deck", "Renderer=Auto;Resolution=auto;WindowMode=borderless;Upscaler=cas;Sharpness=30;PostAA=off;MSAA=4;"
                 "Anisotropy=16;FovMode=auto;HudScale=auto;Gamepad=1;GamepadRumble=100;SaveBackups=1;FpsLimit=60;"
                 "Audio=OpenAL;SaveMenuKeys=1;WeaponDepthFix=1;ConfigVersion=2"},
        {"ultrawide", "Renderer=Auto;Resolution=auto;WindowMode=borderless;Upscaler=bicubic;Sharpness=20;PostAA=off;"
                      "MSAA=4;Anisotropy=16;FovMode=auto;FovScale=100;HudScale=auto;Gamepad=1;GamepadRumble=100;"
                      "SaveBackups=1;FpsLimit=60;Audio=OpenAL;SaveMenuKeys=1;WeaponDepthFix=1;ConfigVersion=2"},
    };
    for (const Preset& p : kPresets) {
        if (_stricmp(p.name, name)) continue;
        char list[512];
        snprintf(list, sizeof list, "%s", p.settings);
        for (char* item = strtok(list, ";"); item; item = strtok(nullptr, ";")) {
            char* equals = strchr(item, '=');
            *equals = 0;
            if (!ConfigEditSet(item, equals + 1, error, size)) return false;
        }
        return true;
    }
    return Fail(error, size, "unknown preset: %s", name);
}
