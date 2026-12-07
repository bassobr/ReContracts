// Central [ReContracts] configuration: one table for defaults, ranges, validation, CLI overrides and diagnostics.
#include "modern/config.h"
#include "log.h"
#include <windows.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

enum class Kind { Int, Text };

struct Entry {
    const char* key;
    Kind kind;
    const char* fallback;  // text, or the integer as text
    int minimum;
    int maximum;
    const char* description;
    const char* scope;
};

// Keep this table in sync with docs/MODERN.md. New keys are added here first; the parser validates every one.
const Entry kEntries[] = {
    {"Renderer", Kind::Text, "", 0, 0, "D3D (original) or Vulkan", "restart"},
    {"Resolution", Kind::Text, "", 0, 0, "WxH or auto (desktop mode)", "restart"},
    {"WindowMode", Kind::Text, "original", 0, 0, "original, fullscreen, borderless or windowed", "restart"},
    {"WindowSize", Kind::Text, "1280x720", 0, 0, "WxH for WindowMode=windowed with Resolution=auto", "restart"},
    {"WindowTopmost", Kind::Int, "1", 0, 1, "fullscreen window stays above other windows", "restart"},
    {"Monitor", Kind::Int, "0", 0, 16, "display N (Windows' numbering) for borderless / windowed and Resolution=auto; 0 primary", "restart"},
    {"DynamicResolutionMenu", Kind::Int, "1", 0, 1, "the graphics menu's five entries follow the display", "restart"},
    {"Upscaler", Kind::Text, "linear", 0, 0, "linear, bicubic or cas (present pass)", "restart"},
    {"RenderScale", Kind::Int, "100", 50, 200, "internal render resolution in percent (borderless; >100 supersamples)", "restart"},
    {"Sharpness", Kind::Int, "0", 0, 100, "CAS sharpening strength", "restart"},
    {"PostAA", Kind::Text, "off", 0, 0, "off or fxaa (present pass)", "restart"},
    {"TextureOverride", Kind::Int, "0", 0, 1, "load Textures\\<name>.png|tga|bmp beside the game over its textures", "restart"},
    {"TextureOverrideLog", Kind::Int, "0", 0, 1, "log every texture override lookup", "restart"},
    {"TextureOverrideMaxSize", Kind::Int, "4096", 64, 8192, "largest override texture edge", "restart"},
    {"TextureOverrideBudgetMB", Kind::Int, "512", 16, 2048, "CPU/GPU budget for override textures", "restart"},
    {"MSAA", Kind::Int, "0", 0, 8, "multisampling: 0, 2, 4 or 8", "restart"},
    {"Anisotropy", Kind::Int, "0", 0, 16, "anisotropic filtering 0..16", "restart"},
    {"VSync", Kind::Int, "-1", -1, 1, "-1 as the game asks, 0 off, 1 on", "restart"},
    {"FpsLimit", Kind::Int, "0", 0, 1000, "frame cap; 0 off", "restart"},
    {"FovMode", Kind::Text, "original", 0, 0, "original or auto (Hor+)", "restart"},
    {"FovScale", Kind::Int, "100", 10, 300, "field of view percent with FovMode=auto", "restart"},
    {"HudScale", Kind::Text, "100", 0, 0, "percent or auto", "restart"},
    {"MenuResolution", Kind::Text, "", 0, 0, "WxH offered by the graphics menu instead of the display mode", "restart"},
    {"DrawDistanceScale", Kind::Text, "1.0", 0, 0, "main camera far plane and fog (0.1..10)", "restart"},
    {"LodDistanceScale", Kind::Text, "1.0", 0, 0, "LOD switch distances (0.1..10)", "restart"},
    {"ShadowDistanceScale", Kind::Text, "1.0", 0, 0, "shadow range (0.1..10)", "restart"},
    {"ShadowMapSize", Kind::Int, "128", 128, 2048, "shadow map size, power of two", "restart"},
    {"MaxShadows", Kind::Int, "8", 1, 15, "shadow casters per frame", "restart"},
    {"ShadowFilter", Kind::Int, "0", 0, 1, "soft shadow maps (Vulkan)", "restart"},
    {"WeaponDepthFix", Kind::Int, "0", 0, 1, "fix: the depth of field leaves the first-person weapon sharp (PostFilterLOD 2)", "restart"},
    {"Gamepad", Kind::Int, "0", 0, 1, "SDL3 gamepad support", "restart"},
    {"GamepadLookSpeedX", Kind::Int, "220", 1, 2000, "look speed in degrees per second", "restart"},
    {"GamepadLookSpeedY", Kind::Int, "130", 1, 2000, "look speed in degrees per second", "restart"},
    {"GamepadLookDeadzone", Kind::Int, "12", 0, 50, "right stick deadzone in percent", "restart"},
    {"GamepadLookCurve", Kind::Int, "20", 10, 100, "response exponent x 10", "restart"},
    {"GamepadMoveDeadzone", Kind::Int, "25", 0, 50, "left stick deadzone in percent", "restart"},
    {"GamepadRunThreshold", Kind::Int, "90", 50, 100, "left stick run threshold in percent", "restart"},
    {"GamepadAimSlow", Kind::Int, "40", 5, 100, "look speed while AIM is held in percent", "restart"},
    {"GamepadHoldTime", Kind::Int, "500", 100, 2000, "milliseconds a control is held for its Hold_ binding", "restart"},
    {"GamepadRumble", Kind::Int, "100", 0, 200, "rumble strength in percent", "restart"},
    {"GamepadGyro", Kind::Int, "0", 0, 1, "use the pad's gyro for looking", "restart"},
    {"GamepadGyroSensitivity", Kind::Int, "100", 0, 500, "gyro look speed in percent", "restart"},
    {"GamepadGyroInvertY", Kind::Int, "0", 0, 1, "invert the gyro's pitch", "restart"},
    {"GamepadGyroAimOnly", Kind::Int, "0", 0, 1, "gyro only while aiming", "restart"},
    {"GamepadRumbleProbe", Kind::Text, "", 0, 0, "test aid: comma-separated effect numbers", "restart"},
    {"GamepadRumbleRaw", Kind::Int, "0", 0, 1, "test aid: SDL rumble instead of the game's", "restart"},
    {"GamepadDemo", Kind::Int, "0", 0, 30, "test aid: virtual pad demo stage", "restart"},
    {"Audio", Kind::Text, "", 0, 0, "OpenAL (DSOAL) or empty (original eax.dll)", "restart"},
    {"AudioLog", Kind::Int, "0", 0, 1, "DSOAL/OpenAL diagnostics", "restart"},
    {"AudioHRTF", Kind::Int, "0", 0, 1, "headphone 3D sound (OpenAL Soft's HRTF) with Audio=OpenAL", "restart"},
    {"SaveDir", Kind::Text, "", 0, 0, "save folder instead of <game>\\Save (absolute, relative to the game, or %ENV% path)", "restart"},
    {"SaveBackups", Kind::Int, "0", 0, 1, "a slot's .blap and .1-.3 rotated to .bak1..3 before a save over it", "restart"},
    {"SaveMenuKeys", Kind::Int, "0", 0, 1, "F5 / F9 open the game's Save / Load window", "restart"},
    {"OverlayStart", Kind::Int, "0", 0, 1, "test aid: open the settings overlay at the first present", "restart"},
    {"DebugRenderSwitch", Kind::Int, "0", 0, 16, "test aid: render switches after start", "restart"},
    {"DebugRenderSwitchMode", Kind::Text, "", 0, 0, "test aid: WxH for DebugRenderSwitch", "restart"},
    {"VulkanDebug", Kind::Int, "0", 0, 1, "SDL GPU validation", "restart"},
    {"VulkanShaders", Kind::Int, "1", 0, 1, "offer the game's shaders (0: fixed function only)", "restart"},
    {"VulkanTrace", Kind::Int, "-1", -1, 1000000, "log one frame's draws", "restart"},
    {"VulkanMenuDemo", Kind::Text, "", 0, 0, "test aid: virtual pad menu steps", "restart"},
    {"WidescreenTrace", Kind::Int, "0", 0, 1, "log every camera the view draws", "restart"},
    {"CrashDump", Kind::Int, "1", 0, 1, "write ReContracts-*.dmp on an unhandled exception", "start"},
    {"CrashDialog", Kind::Int, "0", 0, 1, "also show a message box after writing a crash dump", "start"},
    {"SafeModeOnCrash", Kind::Int, "1", 0, 1, "start the next run in safe mode after a crash", "start"},
    {"ConfigVersion", Kind::Int, "0", 0, 1000, "configuration schema version", "start"},
};

const Entry* Find(const char* key) {
    for (const Entry& e : kEntries)
        if (!strcmp(e.key, key)) return &e;
    return nullptr;
}

bool DynamicKey(const char* key) { return !strncmp(key, "Pad_", 4) || !strncmp(key, "Menu_", 5) || !strncmp(key, "Ring_", 5) || !strncmp(key, "Hold_", 5); }

char g_path[MAX_PATH];
bool g_initialized = false;
bool g_safe = false;
struct Override {
    char key[40];
    char value[128];
};
Override g_overrides[16];
int g_overrideCount = 0;
char g_loggedUnknown[16][40];
int g_loggedUnknownCount = 0;

void DefaultPath() {
    DWORD n = GetModuleFileNameA(nullptr, g_path, MAX_PATH);
    char* slash = n ? strrchr(g_path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : g_path, "ReContracts.ini");
}

void AddOverride(const char* key, const char* value) {
    if (g_overrideCount >= static_cast<int>(sizeof(g_overrides) / sizeof(g_overrides[0]))) return;
    Override& o = g_overrides[g_overrideCount++];
    strncpy(o.key, key, sizeof(o.key) - 1), o.key[sizeof(o.key) - 1] = 0;
    strncpy(o.value, value, sizeof(o.value) - 1), o.value[sizeof(o.value) - 1] = 0;
}

const char* OverrideOf(const char* key) {
    for (int i = 0; i < g_overrideCount; ++i)
        if (!_stricmp(g_overrides[i].key, key)) return g_overrides[i].value;
    return nullptr;
}

void RawText(const char* key, char* out, unsigned size) {
    if (const char* o = OverrideOf(key)) {
        strncpy(out, o, size - 1), out[size - 1] = 0;
        return;
    }
    GetPrivateProfileStringA("ReContracts", key, "", out, size, g_path);
}

int ParseInt(const char* text, int fallback) {
    if (!text || !*text) return fallback;
    char* end = nullptr;
    // (decimal - a leading zero is not octal: 08 is 8 - and hexadecimal only with 0x)
    const char* digits = text;
    while (*digits == ' ' || *digits == '\t') ++digits;
    bool hex = (digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) ||
               ((digits[0] == '-' || digits[0] == '+') && digits[1] == '0' && (digits[2] == 'x' || digits[2] == 'X'));
    long value = strtol(text, &end, hex ? 16 : 10);
    if (end == text) return fallback;
    return static_cast<int>(value);
}

void LogUnknown(const char* key) {
    if (DynamicKey(key)) return;
    for (int i = 0; i < g_loggedUnknownCount; ++i)
        if (!strcmp(g_loggedUnknown[i], key)) return;
    if (g_loggedUnknownCount < static_cast<int>(sizeof(g_loggedUnknown) / sizeof(g_loggedUnknown[0])))
        strncpy(g_loggedUnknown[g_loggedUnknownCount++], key, sizeof(g_loggedUnknown[0]) - 1);
    Log("config: unknown key \"%s\" is ignored by the modern paths", key);
}

// --safe-mode still parses the file (so the log can show it) but every getter returns the original value.
// --config PATH uses an absolute path so it survives the change into Assets\.
// --windowed / --resolution WxH are one-shot overrides for test runs and shortcuts.
void ResolveConfigPath(const char* value) {
    if (!value || !*value) return;
    char full[MAX_PATH];
    if (value[1] == ':' || value[0] == '\\' || value[0] == '/') {
        if (GetFullPathNameA(value, MAX_PATH, full, nullptr)) strcpy(g_path, full);
        return;
    }
    // Relative to the program (not to Assets\, which the exe mode changes into before StartReContracts).
    char base[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, base, MAX_PATH);
    char* slash = n ? strrchr(base, '\\') : nullptr;
    if (!slash) return;
    *slash = 0;
    char combined[MAX_PATH];
    snprintf(combined, sizeof combined, "%s\\%s", base, value);
    if (GetFullPathNameA(combined, MAX_PATH, full, nullptr)) strcpy(g_path, full);
}

void ParseCommandLine() {
    const char* command = GetCommandLineA();
    char token[512];
    int at = 0;
    auto word = [&](char* out, unsigned size) {
        while (command[at] == ' ' || command[at] == '\t') ++at;
        bool quoted = command[at] == '"';
        if (quoted) ++at;
        unsigned n = 0;
        while (command[at] && (quoted ? command[at] != '"' : command[at] != ' ' && command[at] != '\t')) {
            if (n + 1 < size) out[n++] = command[at];
            ++at;
        }
        if (quoted && command[at] == '"') ++at;
        out[n] = 0;
        return n != 0;
    };
    word(token, sizeof token);  // program
    while (word(token, sizeof token)) {
        if (!_stricmp(token, "--safe-mode") || !_stricmp(token, "-safe")) {
            g_safe = true;
        } else if (!_stricmp(token, "--windowed")) {
            AddOverride("WindowMode", "windowed");
        } else if (!_strnicmp(token, "--resolution=", 13)) {
            AddOverride("Resolution", token + 13);
        } else if (!_stricmp(token, "--resolution")) {
            if (word(token, sizeof token)) AddOverride("Resolution", token);
        } else if (!_strnicmp(token, "--config=", 9)) {
            ResolveConfigPath(token + 9);
        } else if (!_stricmp(token, "--config")) {
            if (word(token, sizeof token)) ResolveConfigPath(token);
        }
    }
}

void DumpKnown() {
    Log("config: effective values from %s%s", g_path, g_safe ? " (safe mode: modern paths off)" : "");
    for (const Entry& e : kEntries) {
        char text[128];
        RawText(e.key, text, sizeof text);
        if (e.kind == Kind::Int) {
            int value = ParseInt(text, ParseInt(e.fallback, 0));
            if (value < e.minimum) value = e.minimum;
            if (value > e.maximum) value = e.maximum;
            Log("config: %s=%d", e.key, value);
        } else if (*text) {
            Log("config: %s=%s", e.key, text);
        } else if (*e.fallback) {
            Log("config: %s=%s (default)", e.key, e.fallback);
        } else {
            Log("config: %s=(empty)", e.key);
        }
    }
}

void CheckUnknown() {
    char section[64 * 1024];
    DWORD n = GetPrivateProfileSectionA("ReContracts", section, sizeof section, g_path);
    for (DWORD i = 0; i < n;) {
        const char* line = section + i;
        size_t length = strlen(line);
        i += static_cast<DWORD>(length) + 1;
        const char* equals = strchr(line, '=');
        if (!equals) continue;
        char key[64];
        size_t keyLength = static_cast<size_t>(equals - line);
        if (keyLength >= sizeof key) keyLength = sizeof key - 1;
        memcpy(key, line, keyLength), key[keyLength] = 0;
        if (!Find(key) && !DynamicKey(key)) LogUnknown(key);
    }
}

void CrashMarkerPath(char (&path)[MAX_PATH]) {
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : path, "ReContracts.crashed");
}

// A dump from the previous run is a strong hint that the modern path (often the Vulkan driver) failed. One safe-mode
// start makes recovery possible without editing the ini; the marker is removed so the following start is normal.
// Only in the game: ReContractsSettings (the Steam start window) and ReContractsConfig read the same ini from the same
// folder, and must leave the marker for the game's next start rather than take its safe mode for themselves.
void CheckCrashMarker() {
    char marker[MAX_PATH];
    CrashMarkerPath(marker);
    char program[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, program, MAX_PATH);
    const char* name = n ? strrchr(program, '\\') : nullptr;
    if (!n || _stricmp(name ? name + 1 : program, "HitmanContracts.exe") != 0) return;
    if (GetFileAttributesA(marker) == INVALID_FILE_ATTRIBUTES) return;
    if (GetPrivateProfileIntA("ReContracts", "SafeModeOnCrash", 1, g_path) != 0) {
        g_safe = true;
        Log("config: a previous run crashed; starting in safe mode (SafeModeOnCrash=0 disables this)");
    }
    DeleteFileA(marker);
}

void Migrate() {
    char version[32];
    RawText("ConfigVersion", version, sizeof version);
    if (!*version) {
        Log("config: no ConfigVersion; assuming an old ReContracts.ini (current schema is 2)");
        Log("config: GamepadLookSpeedX/Y changed from mouse counts/s to degrees/s on 2026-10-25 - re-check them");
        return;
    }
    int v = ParseInt(version, 0);
    if (v < 2) Log("config: ConfigVersion %d is old; GamepadLookSpeedX/Y are degrees/s since schema 2", v);
}

}  // namespace

void ConfigInit() {
    if (g_initialized) return;
    g_initialized = true;
    g_path[0] = 0;
    ParseCommandLine();
    if (!g_path[0]) DefaultPath();
    CheckCrashMarker();
    Migrate();
    DumpKnown();
    CheckUnknown();
}

void ConfigDump() {
    ConfigInit();
    DumpKnown();
}

const char* ConfigPath() {
    ConfigInit();
    return g_path;
}

bool ConfigSafeMode() {
    ConfigInit();
    return g_safe;
}

int ModernSetting(const char* key, int fallback) {
    ConfigInit();
    if (g_safe) return fallback;
    const Entry* e = Find(key);
    char text[128];
    RawText(key, text, sizeof text);
    if (!e) {
        if (!DynamicKey(key)) LogUnknown(key);
        return ParseInt(text, fallback);
    }
    int value = ParseInt(text, ParseInt(e->fallback, fallback));
    if (e->kind == Kind::Int) {
        int clamped = value;
        if (clamped < e->minimum) clamped = e->minimum;
        if (clamped > e->maximum) clamped = e->maximum;
        if (clamped != value) Log("config: %s=%d outside %d..%d, using %d", key, value, e->minimum, e->maximum, clamped);
        value = clamped;
    }
    return value;
}

void ModernSettingText(const char* key, char* out, unsigned size) {
    ConfigInit();
    if (g_safe) {
        if (size) out[0] = 0;
        return;
    }
    RawText(key, out, size);
    if (!Find(key) && !DynamicKey(key)) LogUnknown(key);
}

unsigned ConfigKeyCount() { return static_cast<unsigned>(sizeof(kEntries) / sizeof(kEntries[0])); }

const ConfigKeyInfo& ConfigKeyAt(unsigned index) {
    static ConfigKeyInfo info;
    const Entry& e = kEntries[index < ConfigKeyCount() ? index : 0];
    info.key = e.key;
    info.type = e.kind == Kind::Int ? "int" : "text";
    info.defaultText = e.fallback;
    info.minimum = e.minimum;
    info.maximum = e.maximum;
    info.description = e.description;
    info.scope = e.scope;
    return info;
}
