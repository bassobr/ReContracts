// The modern gamepad: SDL3 polled in the game's input frame, its controls held as game keys, the right stick as mouse.
#include "modern/gamepad.h"
#include "modern/modern.h"
#include "modern/overlay.h"
#include "log.h"
#include "patcher.h"
#include <SDL3/SDL.h>
#include <windows.h>
#include <xinput.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
template <typename T> T& Field(void* object, int32_t offset) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset); }
uint8_t* Sys() { return *reinterpret_cast<uint8_t**>(0x793ddc); }

// The controls: SDL's buttons, then the triggers, the left stick's four directions and its full tilt.
enum : int { kLeftTrigger = SDL_GAMEPAD_BUTTON_COUNT, kRightTrigger, kUp, kDown, kLeft, kRight, kRun, kControls };
constexpr uint32_t kTableSize = 0x200;  // (the game's tables hold 260 keys)

const char* ControlName(int c) {
    static const char* const kOthers[] = {"lefttrigger", "righttrigger", "up", "down", "left", "right", "run"};
    return c < SDL_GAMEPAD_BUTTON_COUNT ? SDL_GetGamepadStringForButton(static_cast<SDL_GamepadButton>(c)) : kOthers[c - kLeftTrigger];
}

// The default mapping {control, in play, in menus ("" = as in play), in the inventory ring ("" = as in menus)}; keys
// joined by '+', AIM = slower look. The ring (it pauses the scene) takes the game's own ring keys: K_T closes it
// (IS_CloseSelection2), K_G drops (IS_DropItem); the game turns it to the next item for the left arrow (AnalogLeft,
// SelectLeft), so left and right send each other's keys there.
// A control may also have a held binding (Hold_<control>, in play): then its play keys wait - let go before
// GamepadHoldTime they are tapped (two frames), held that long its held keys go down instead (back: the map; held,
// the briefing - for pads without a button of their own for it).
struct Default {
    int control;
    const char* play;
    const char* menu;
    const char* ring;
    const char* hold;
};
const Default kDefaults[] = {
    {SDL_GAMEPAD_BUTTON_SOUTH, "K_E+K_RETURN", "K_RETURN"},  // action / use (held: the action list); select
    {SDL_GAMEPAD_BUTTON_EAST, "K_SPACE", "K_ESCAPE", "K_T"}, // sneak; back; the ring closed
    {SDL_GAMEPAD_BUTTON_WEST, "K_R", ""},                    // reload
    {SDL_GAMEPAD_BUTTON_NORTH, "K_Q", ""},                   // holster / unholster
    {SDL_GAMEPAD_BUTTON_BACK, "K_M", "", "", "K_B"},         // map; held: briefing
    {SDL_GAMEPAD_BUTTON_START, "K_ESCAPE", ""},              // menu
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, "K_LCONTROL", ""},       // crouch
    {SDL_GAMEPAD_BUTTON_RIGHT_STICK, "K_F1", ""},            // first / third person
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "M_WHEEL_UP", ""},    // previous item, zoom in
    {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "M_WHEEL_DOWN", ""}, // next item, zoom out
    {SDL_GAMEPAD_BUTTON_DPAD_UP, "M_RBUTTON", "K_UP+K_T", "K_T"}, // inventory (closed again by K_T)
    {SDL_GAMEPAD_BUTTON_DPAD_DOWN, "K_G", "K_DOWN", "K_G"},  // drop
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, "K_Z", "K_LEFT", "K_RIGHT"},  // lean left
    {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "K_C", "K_RIGHT", "K_LEFT"},  // lean right
    {SDL_GAMEPAD_BUTTON_MISC1, "K_B", ""},                   // briefing
    {kLeftTrigger, "AIM", ""},                               // precise aiming
    {kRightTrigger, "M_LBUTTON", ""},                        // fire, equip
    {kUp, "K_W", "K_UP+K_W"},  // (menus: the arrows; W / S / A / D too, for screens that take them: the map)
    {kDown, "K_S", "K_DOWN+K_S"},
    {kLeft, "K_A", "K_LEFT+K_A", "K_RIGHT+K_D"},
    {kRight, "K_D", "K_RIGHT+K_D", "K_LEFT+K_A"},
    {kRun, "K_LSHIFT", ""},
};

struct Config {
    int16_t keys[4][kControls][4];  // per layer (play, menu, ring, held in play) and control: key indices, -1 none
    uint64_t aim[4];                // the controls whose layer holds AIM
    bool set[4][kControls];         // a menu / ring / held layer of its own
    float holdTime;                 // seconds
    float lookX, lookY, lookDead, lookCurve, moveDead, run, aimSlow, rumble;
    bool gyro, gyroInvertY, gyroAimOnly;
    float gyroSensitivity;          // 1.0 = 1 rad/s -> 57.3 degrees/s
};

struct State {
    bool checked, on;
    SDL_Gamepad* pad;
    SDL_JoystickID only;  // (tests: this gamepad only)
    int menuForced;       // (tests: -1 asked of the game)
    uint64_t held, inMenu;  // controls held; those pressed in a menu
    uint64_t inRing;        // those pressed in the open inventory ring (a menu with a layer of its own)
    uint64_t holding;       // those pressed in play with a held binding (their play keys wait)
    uint64_t tap;           // those let go early: their play keys for two frames
    int tapFrames;
    float clock, pressedAt[kControls];  // (seconds of GamepadStep frames)
    uint64_t consumed;      // the overlay's: its chord, or held while it was open - nothing to the game until let go
    uint32_t navHeld;       // the overlay's navigation held (per entry of kNav), next repeat at navAt
    float navAt[8];
    bool ring;              // the ring open, as the interface last said (at frame ringFrame)
    uint32_t frame, ringFrame;
    bool loggedMenu;        // (the context last logged)
    float lastX, lastY;     // what the last frame left in sys +0x7fd / +0x801
    uint64_t ticks;
    Config config;
    alignas(4) uint8_t feedback[0x94];  // the game's force feedback object (vtable 0x70e7e4), without a joystick
    bool rumbling;                      // (the motors last told something)
    struct {                            // (the rumble going on, for its log line; the effects queued since the last)
        uint64_t since;
        int sends, fails;
        Uint16 low, high, sentLow, sentHigh;
        int32_t at;  // (the game's clock at the last change sent)
        char error[64];
        uint32_t kinds, refused;
    } rumble;
} g;

// A game key's index in the action maps' tables: the lists of 0x7593d8 ({first, name, records {name, id, shown}, count})
// one after another (0x408ec0 counts the first indices so). -1 unknown.
int KeyIndex(const char* name) {
    struct List {
        int32_t first;
        const char* name;
        const uint32_t* records;
        int32_t count;
    };
    const List* lists = reinterpret_cast<const List*>(0x7593d8);
    int32_t first = 0;
    for (; lists->records; first += lists->count, ++lists)
        for (int32_t k = 0; k < lists->count; ++k)
            if (const char* key = reinterpret_cast<const char*>(lists->records[3 * k]); key && !_stricmp(key, name)) return first + k;
    return -1;
}

void Parse(const char* setting, const char* text, int16_t* keys, uint64_t& aim, int control) {
    char copy[128];
    snprintf(copy, sizeof copy, "%s", text);
    int n = 0;
    for (char *part = copy, *end; *part; part = end) {
        end = part + strcspn(part, "+");
        if (*end) *end++ = 0;
        while (*part == ' ') ++part;
        for (char* tail = part + strlen(part); tail > part && tail[-1] == ' ';) *--tail = 0;
        if (!*part || !strcmp(part, "-")) continue;
        if (!_stricmp(part, "AIM")) aim |= 1ull << control;
        else if (int k = KeyIndex(part); k >= 0 && n < 4) keys[n++] = static_cast<int16_t>(k);
        else Log("gamepad: %s: no key %s", setting, part);
    }
}

void LoadConfig(bool ini) {
    Config& c = g.config;
    memset(c.keys, 0xff, sizeof c.keys);
    c.aim[0] = c.aim[1] = c.aim[2] = c.aim[3] = 0;
    static const char* const kLayers[4] = {"Pad", "Menu", "Ring", "Hold"};
    for (int control = 0; control < kControls; ++control) {
        const char* defaults[4] = {"", "", "", ""};
        for (const Default& d : kDefaults)
            if (d.control == control) defaults[0] = d.play, defaults[1] = d.menu, defaults[2] = d.ring ? d.ring : "", defaults[3] = d.hold ? d.hold : "";
        for (int layer = 0; layer < 4; ++layer) {
            char setting[40], text[128] = "";
            snprintf(setting, sizeof setting, "%s_%s", kLayers[layer], ControlName(control));
            if (ini) ModernSettingText(setting, text, sizeof text);  // (missing or empty: the default; "-": none)
            if (!*text) snprintf(text, sizeof text, "%s", defaults[layer]);
            Parse(setting, text, c.keys[layer][control], c.aim[layer], control);
            c.set[layer][control] = *text != 0;
        }
    }
    auto number = [ini](const char* key, int fallback) { return ini ? ModernSetting(key, fallback) : fallback; };
    c.lookX = static_cast<float>(number("GamepadLookSpeedX", 220));  // (degrees per second at full tilt)
    c.lookY = static_cast<float>(number("GamepadLookSpeedY", 130));
    c.lookDead = number("GamepadLookDeadzone", 12) / 100.0f;
    c.lookCurve = number("GamepadLookCurve", 20) / 10.0f;
    c.moveDead = number("GamepadMoveDeadzone", 25) / 100.0f;
    c.run = number("GamepadRunThreshold", 90) / 100.0f;
    c.aimSlow = number("GamepadAimSlow", 40) / 100.0f;
    c.holdTime = number("GamepadHoldTime", 500) / 1000.0f;
    c.rumble = static_cast<float>(SDL_clamp(number("GamepadRumble", 100), 0, 200)) / 100.0f;
    c.gyro = number("GamepadGyro", 0) != 0;
    c.gyroSensitivity = number("GamepadGyroSensitivity", 100) / 100.0f;
    c.gyroInvertY = number("GamepadGyroInvertY", 0) != 0;
    c.gyroAimOnly = number("GamepadGyroAimOnly", 0) != 0;
}

bool Start(bool ini) {
    LoadConfig(ini);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");  // (else SDL asks for the focus of windows of its own)
    if (!ModernSdlInit(SDL_INIT_GAMEPAD)) return false;
    SDL_SetJoystickEventsEnabled(false);  // (polled: nothing queues up unread)
    SDL_SetGamepadEventsEnabled(false);
    OrigFn<void*(__thiscall*)(void*, void*)>(0x410e90)(g.feedback, nullptr);  // (its joystick never asked: see Vibrate)
    g.on = true;
    return true;
}

// The game's vibration now on the pad's motors: its feedback object's beat (vf1 0x410fc0) without the joystick - the
// expired effects dropped (0x411350; first, so that one that ran out while the beat was held shows no waveform past
// its end), each started one's level (vf4) and their highest (vf5: +0x88 / +0x8c) - while the game is active, its
// option VibrationMode is on (vf7; the original asks the input system's +0x28, which only the controls menu sets) and
// the scene is not paused unless +0x90 lets it. The game sets only level 1, meant for the DualShock's large motor: the
// low-frequency one; level 2 the high. x GamepadRumble; SDL skips repeats and stops on its own 250 ms after the last.
void Vibrate(bool active) {
    uint8_t* ff = g.feedback;
    uint8_t* scene = Sys() ? Field<uint8_t*>(Sys(), 0xa5) : nullptr;
    bool paused = scene && (scene[0xbb0] || scene[0xbb1]);
    float low = 0.0f, high = 0.0f;
    if (active && Field<int32_t>(ff, 0x80) && CallVirtual<uint8_t>(ff, 7) && (!paused || ff[0x90])) {
        OrigFn<void(__thiscall*)(void*)>(0x411350)(ff);
        CallVirtual<void>(ff, 4);
        CallVirtual<void>(ff, 5);
        low = Field<float>(ff, 0x88), high = Field<float>(ff, 0x8c);
    }
    auto motor = [](float level) { return static_cast<Uint16>(fminf(fmaxf(level * g.config.rumble, 0.0f), 1.0f) * 65535.0f); };
    Uint16 lo = motor(low), hi = motor(high);
    // (a change while rumbling held for 50 ms of the game's clock: a waveform changes the motors every frame - 120
    // times a second - more than a pad over Bluetooth takes; repeats SDL skips, they only keep the rumble going)
    int32_t clock = Sys() ? Field<int32_t>(Sys(), 0x14) : 0;
    if (lo && g.rumbling && static_cast<uint32_t>(clock - g.rumble.at) < 51) lo = g.rumble.sentLow, hi = g.rumble.sentHigh;
    else if (lo != g.rumble.sentLow || hi != g.rumble.sentHigh) g.rumble.at = clock;
    g.rumble.sentLow = lo, g.rumble.sentHigh = hi;
    if (g.pad && (lo || hi || g.rumbling)) {
        bool sent = SDL_RumbleGamepad(g.pad, lo, hi, 250);
        auto& r = g.rumble;  // (a line per rumble when it ends: its peak, length, sends, failures and the effects)
        if (!g.rumbling) r.since = SDL_GetTicks(), r.sends = r.fails = 0, r.low = r.high = 0, r.error[0] = 0;
        ++r.sends, r.low = lo > r.low ? lo : r.low, r.high = hi > r.high ? hi : r.high;
        if (!sent) ++r.fails, snprintf(r.error, sizeof r.error, "%s", SDL_GetError());
        if (!lo && !hi) {
            Log("gamepad: rumble %u / %u for %u ms (%d sends, %d failed%s%s; effects 0x%x, %u refused)", r.low, r.high,
                static_cast<unsigned>(SDL_GetTicks() - r.since), r.sends, r.fails, r.fails ? ": " : "", r.error, r.kinds, r.refused);
            r.kinds = r.refused = 0;
        }
    }
    g.rumbling = lo || hi;
}

// The stick's deflection past the dead zone, 0..1 rescaled; (x, y) made its direction.
float Beyond(float& x, float& y, float dead) {
    float m = sqrtf(x * x + y * y);
    if (m <= dead || m <= 0.0f) return x = y = 0.0f, 0.0f;
    x /= m, y /= m;
    return (fminf(m, 1.0f) - dead) / (1.0f - dead);
}

// Menus: the scene paused (+0xbb0 / +0xbb1: the in-game menu, the inventory ring, ...) or neither the Hitman's
// controls nor the scope's on (vf28 of the action map asks for a set by name: the main menus, loading; the scope
// camera makes ScopeControl off and switches it on only while aiming through it).
bool MenuContext() {
    if (g.menuForced >= 0) return g.menuForced != 0;
    uint8_t* scene = Sys() ? Field<uint8_t*>(Sys(), 0xa5) : nullptr;
    if (scene && (scene[0xbb0] || scene[0xbb1])) return true;
    void* map = Sys() ? Field<void*>(Sys(), 0x1711) : nullptr;
    return !map || !(CallVirtual<uint8_t>(map, 28, "HitmanControl") || CallVirtual<uint8_t>(map, 28, "ScopeControl"));
}

void EnableGyro();

// The settings overlay (F8, Vulkan) from the pad: back+start (in any context) opens and closes it; while it is open the
// pad drives it - up / down select, left / right (and a) change, the shoulders page, b closes - held with repeats, and
// the game gets nothing from the pad (the chord and anything held then count only once let go).
constexpr uint64_t Bit(int control) { return 1ull << control; }
const uint64_t kChord = Bit(SDL_GAMEPAD_BUTTON_BACK) | Bit(SDL_GAMEPAD_BUTTON_START);
const struct {
    uint64_t controls;
    WPARAM key;
} kNav[] = {
    {Bit(SDL_GAMEPAD_BUTTON_DPAD_UP) | Bit(kUp), VK_UP},
    {Bit(SDL_GAMEPAD_BUTTON_DPAD_DOWN) | Bit(kDown), VK_DOWN},
    {Bit(SDL_GAMEPAD_BUTTON_DPAD_LEFT) | Bit(kLeft), VK_LEFT},
    {Bit(SDL_GAMEPAD_BUTTON_DPAD_RIGHT) | Bit(kRight) | Bit(SDL_GAMEPAD_BUTTON_SOUTH), VK_RIGHT},
    {Bit(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), VK_PRIOR},
    {Bit(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), VK_NEXT},
    {Bit(SDL_GAMEPAD_BUTTON_EAST), VK_ESCAPE},
};

void OverlayPad(uint64_t now) {
    for (uint32_t i = 0; i < sizeof kNav / sizeof *kNav; ++i) {
        bool down = (now & kNav[i].controls) != 0, was = g.navHeld >> i & 1;
        if (down && (!was || g.clock >= g.navAt[i])) {
            OverlayKey(WM_KEYDOWN, kNav[i].key, 0);
            g.navAt[i] = g.clock + (was ? 0.1f : 0.4f);  // (first repeat after 0.4 s, then every 0.1 s)
        }
        g.navHeld = down ? g.navHeld | 1u << i : g.navHeld & ~(1u << i);
    }
}

// A control's held binding due (GamepadHoldTime since its press; a millisecond's slack for the summed frame times).
bool HeldLongEnough(int control) { return g.clock - g.pressedAt[control] >= g.config.holdTime - 0.001f; }

void Open() {
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    for (int i = 0; i < n && !g.pad; ++i)
        if (!g.only || ids[i] == g.only)
            if ((g.pad = SDL_OpenGamepad(ids[i]))) {
                bool motors = SDL_GetBooleanProperty(SDL_GetGamepadProperties(g.pad), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
                static const char* const kConnection[] = {"?", "wired", "wireless"};
                SDL_JoystickConnectionState how = SDL_GetGamepadConnectionState(g.pad);
                Log("gamepad: %s (%s)%s, %s, %s, %04x:%04x%s", SDL_GetGamepadName(g.pad), SDL_GetGamepadStringForType(SDL_GetGamepadType(g.pad)),
                    motors ? ", rumble" : "", how >= 0 && how <= 2 ? kConnection[how] : "?", SDL_GetGamepadPath(g.pad) ? SDL_GetGamepadPath(g.pad) : "-",
                    SDL_GetGamepadVendor(g.pad), SDL_GetGamepadProduct(g.pad), SDL_GetGamepadSteamHandle(g.pad) ? ", Steam Input" : "");
                unsigned user;  // (XInput: what the system says of the pad's motors - Wine says "sent" without them)
                if (const char* path = SDL_GetGamepadPath(g.pad); path && sscanf(path, "XInput#%u", &user) == 1)
                    if (HMODULE xinput = GetModuleHandleA("xinput1_4.dll") ? GetModuleHandleA("xinput1_4.dll") : LoadLibraryA("xinput1_4.dll"))
                        if (auto caps = reinterpret_cast<DWORD(WINAPI*)(DWORD, DWORD, XINPUT_CAPABILITIES*)>(GetProcAddress(xinput, "XInputGetCapabilities"))) {
                            XINPUT_CAPABILITIES c = {};
                            DWORD result = caps(user, 0, &c);
                            Log("gamepad: XInput %u: %lu, type %u/%u, flags 0x%x, motors %u / %u", user, result, c.Type, c.SubType, c.Flags,
                                c.Vibration.wLeftMotorSpeed, c.Vibration.wRightMotorSpeed);
                        }
                for (int k = 0; k < n; ++k)  // (the others SDL sees, for the log)
                    if (ids[k] != ids[i])
                        Log("gamepad: also %s (%s), %s", SDL_GetGamepadNameForID(ids[k]), SDL_GetGamepadStringForType(SDL_GetGamepadTypeForID(ids[k])),
                            SDL_GetGamepadPathForID(ids[k]) ? SDL_GetGamepadPathForID(ids[k]) : "-");
                EnableGyro();
            }
    SDL_free(ids);
}

void Close() {
    if (g.pad) SDL_CloseGamepad(g.pad);
    g.pad = nullptr;
}

void EnableGyro() {
    if (!g.pad || !g.config.gyro) return;
    if (SDL_SetGamepadSensorEnabled(g.pad, SDL_SENSOR_GYRO, true))
        Log("gamepad: gyro enabled");
    else
        Log("gamepad: no gyro: %s", SDL_GetError());
}
}  // namespace

void GamepadStep(float seconds) {
    SDL_UpdateGamepads();
    if (g.pad && !SDL_GamepadConnected(g.pad)) {
        Log("gamepad: lost");
        Close();
    }
    if (!g.pad) Open();
    const Config& c = g.config;
    uint64_t now = 0;
    float dx = 0.0f, dy = 0.0f;
    bool active = Sys() && Field<uint32_t>(Sys(), 0x1955);
    if (g.pad && active) {  // (the game inactive: no input, as its keyboard)
        auto axis = [](SDL_GamepadAxis a) { return SDL_GetGamepadAxis(g.pad, a) / 32767.0f; };
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b)
            if (SDL_GetGamepadButton(g.pad, static_cast<SDL_GamepadButton>(b))) now |= 1ull << b;
        if (axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 0.3f) now |= 1ull << kLeftTrigger;
        if (axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 0.3f) now |= 1ull << kRightTrigger;
        float x = axis(SDL_GAMEPAD_AXIS_LEFTX), y = -axis(SDL_GAMEPAD_AXIS_LEFTY);
        bool full = sqrtf(x * x + y * y) >= c.run;
        if (Beyond(x, y, c.moveDead) > 0.0f) {
            const float k = 0.3827f;  // sin 22.5 degrees: eight directions
            now |= (y > k ? 1ull << kUp : 0) | (y < -k ? 1ull << kDown : 0) | (x < -k ? 1ull << kLeft : 0) | (x > k ? 1ull << kRight : 0);
            if (full) now |= 1ull << kRun;
        }
        x = axis(SDL_GAMEPAD_AXIS_RIGHTX), y = axis(SDL_GAMEPAD_AXIS_RIGHTY);
        float m = powf(Beyond(x, y, c.lookDead), c.lookCurve) * seconds;
        uint64_t aiming = (now & ~g.inMenu & c.aim[0]) | (now & g.inMenu & ~g.inRing & c.aim[1]) | (now & g.inRing & c.aim[2]);
        if (aiming) m *= c.aimSlow;
        // Degrees to mouse counts: the game turns a count by its mouse sensitivity (the options' +0x138 / +0x13c)
        // times 0.05 degrees sideways (the Hitman's turn, ZHM2TurnControl: x 0.05 per 1/60 s) and 0.04 up and down
        // (the cameras' LookInput x 0.04; the first-person 0.0375); counts stay fractional (floats) frame to frame.
        uint8_t* options = CallVirtual<uint8_t*>(Sys(), 45);
        float senseX = options ? Field<float>(options, 0x138) : 1.0f, senseY = options ? Field<float>(options, 0x13c) : 1.0f;
        dx = x * m * c.lookX / (0.05f * (senseX > 0.01f ? senseX : 1.0f));
        dy = y * m * c.lookY / (0.04f * (senseY > 0.01f ? senseY : 1.0f));
        if (c.gyro && (!c.gyroAimOnly || aiming)) {
            float gyro[3];
            if (SDL_GetGamepadSensorData(g.pad, SDL_SENSOR_GYRO, gyro, 3)) {
                // rad/s -> degrees/s (y yaw, x pitch; the pad held normally). The same degrees-to-counts conversion
                // as the stick, so the game's mouse sensitivity stays in charge.
                const float scale = 57.2957795f * c.gyroSensitivity;
                float yaw = gyro[1] * scale;
                float pitch = gyro[0] * scale * (c.gyroInvertY ? -1.0f : 1.0f);
                dx += yaw * seconds / (0.05f * (senseX > 0.01f ? senseX : 1.0f));
                dy += pitch * seconds / (0.04f * (senseY > 0.01f ? senseY : 1.0f));
            }
        }
    }
    ++g.frame;
    g.clock += seconds;
    g.consumed &= now;  // (let go: the game's again)
    if ((now & kChord) == kChord && (now & ~g.held & ~g.consumed & kChord)) {
        OverlayKey(WM_KEYDOWN, VK_F8, 0);  // (toggles; without the Vulkan renderer logged)
        g.consumed |= now;
        g.holding &= ~kChord;  // (back's held / tapped binding dropped)
    }
    if (OverlayIsOpen()) {
        OverlayPad(now & ~(g.consumed & kChord));
        g.consumed |= now;
        dx = dy = 0.0f;
    } else {
        g.navHeld = 0;
    }
    now &= ~g.consumed;
    if (g.tap && --g.tapFrames <= 0) g.tap = 0;
    for (uint64_t early = g.held & ~now & g.holding; early; early &= early - 1) {
        int control = static_cast<int>(__builtin_ctzll(early));
        if (!HeldLongEnough(control)) g.tap |= 1ull << control, g.tapFrames = 2;
    }
    g.holding &= now;
    if (uint64_t pressed = now & ~g.held) {  // (a control's layer is the one it was pressed in)
        bool menu = MenuContext();
        if (menu) g.inMenu |= pressed;
        else g.inMenu &= ~pressed;
        // (the interface's word counts while it updates: this frame or the last - none after a level ends)
        if (menu && g.ring && g.frame - g.ringFrame <= 2) g.inRing |= pressed;
        else g.inRing &= ~pressed;
        for (uint64_t each = pressed; each; each &= each - 1) {
            int control = static_cast<int>(__builtin_ctzll(each));
            g.pressedAt[control] = g.clock;
            if (!menu && c.set[3][control]) g.holding |= 1ull << control;
        }
        if (menu != g.loggedMenu) Log("gamepad: %s", menu ? "menu" : "play");
        g.loggedMenu = menu;
    }
    g.held = now;
    if (uint8_t* s = Sys()) {
        float& x = Field<float>(s, 0x7fd);
        float& y = Field<float>(s, 0x801);
        if (x == g.lastX) x = 0.0f;  // (not rewritten by the game this frame: still ours)
        if (y == g.lastY) y = 0.0f;
        g.lastX = x += dx, g.lastY = y += dy;
        // Outside menus the mouse's sum (+0x7f1 / +0x7f5) moves too, for what reads its change: the scope's aim
        // (0x4f3c00; up and down only from there), the free look through a keyhole. Its last value (0x790418 / 0x79041c: ZSysInput
        // vf9 0x4105f0 makes the next frame's move from the sum's change since) along, so that move stays the mouse's.
        // (Menus left alone: their cursor follows the sum, ZWINDOWS vf126 0x4b7810.)
        if ((dx != 0.0f || dy != 0.0f) && !MenuContext()) {
            Field<float>(s, 0x7f1) += dx, Field<float>(s, 0x7f5) += dy;
            *reinterpret_cast<float*>(0x790418) += dx, *reinterpret_cast<float*>(0x79041c) += dy;
        }
    }
    Vibrate(active);
}

void GamepadVibrationOption() {
    void* input = *reinterpret_cast<void**>(0x793de0);
    if (input && ModernSetting("Gamepad", 0)) CallVirtual<void>(input, 20, static_cast<uint32_t>(ModernSetting("GamepadRumble", 100) > 0));
}

bool GamepadFeedback(uint32_t code, uint32_t value) {
    if (!g.on) return false;
    const float* effect = reinterpret_cast<const float*>(value);  // (0x40001: {kind, seconds, strength})
    uint32_t kind = code == 0x40001 ? *reinterpret_cast<const uint32_t*>(value) : value;
    if (code == 0x40000 || code == 0x40001) {  // (vf2 0x411080, as 0x412ff0 meant it)
        bool queued = code == 0x40000 ? CallVirtual<uint8_t>(g.feedback, 2, kind, 0.0f, 1.0f) : CallVirtual<uint8_t>(g.feedback, 2, kind, effect[1], effect[2]);
        if (queued) {
            g.rumble.kinds |= kind < 32 ? 1u << kind : 0u;
            // (its two levels zeroed: vf4 sets them only once it has started, vf5 takes every entry's - a later one in
            // a slot used before showed that one's last level until then)
            memset(g.feedback + 8 + 0x18 * (Field<int32_t>(g.feedback, 0x80) - 1) + 0x10, 0, 8);
        }
        else if (!g.rumble.refused++) Log("gamepad: effect %u refused (VibrationMode off or 5 queued)", kind);
    }
    if (code == 0x40004) Field<int32_t>(g.feedback, 0x80) = 0;                     // (vf3 without its joystick)
    if (code == 0x40005) g.feedback[0x90] = value != 0;
    return true;
}

void GamepadFrame() {
    if (!g.checked) {
        g.checked = true;
        g.menuForced = -1;
        if (ModernSetting("Gamepad", 0)) Start(true);
    }
    if (!g.on) return;
    uint64_t now = SDL_GetTicksNS();
    float seconds = g.ticks ? fminf((now - g.ticks) * 1e-9f, 0.1f) : 0.0f;
    g.ticks = now;
    GamepadStep(seconds);
}

void GamepadInventoryRing(bool open) {
    g.ring = open;
    g.ringFrame = g.frame;
}

void GamepadKeys(uint8_t* table, uint32_t count, bool raise) {
    if (!g.on) return;
    const Config& c = g.config;
    for (int control = 0; control < kControls; ++control) {
        uint64_t bit = 1ull << control;
        if (raise && !((g.held | g.tap) & bit)) continue;
        // (the ring's layer, else the menu's, else play - each where it has keys of its own; a held binding's control
        // still held: nothing before its time, then its held keys)
        int layer = g.inRing & bit && c.set[2][control] ? 2 : g.inMenu & bit && c.set[1][control] ? 1 : 0;
        if (raise && g.held & g.holding & bit) {
            if (!HeldLongEnough(control)) continue;
            layer = 3;
        }
        for (int l = raise ? layer : 0; l <= (raise ? layer : 3); ++l)
            for (int16_t k : c.keys[l][control])
                if (k >= 0 && static_cast<uint32_t>(k) < count && static_cast<uint32_t>(k) < kTableSize) table[k] = raise ? 0x7f : 0;
    }
}

void GamepadTestUse(bool on, uint32_t pad, int menu) {
    if (on && g.on && g.only == pad) {  // (already: only the context changes)
        g.menuForced = menu;
        return;
    }
    Close();
    g = State{};
    if (!on) return;
    g.checked = true;
    if (!Start(false)) return;
    g.only = pad;
    g.menuForced = menu;
}
