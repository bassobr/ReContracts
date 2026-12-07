// The modern gamepad (gamepad.cpp) driven by an SDL3 virtual gamepad: input sequences -> the game keys held, the mouse
// move, the menu layer, losing the pad; and through the live action map to the game's actions.
#include "modern/gamepad.h"
#include "modern/overlay.h"
#include "modern/modern.h"
#include "modern/vulkan/d3d8vk.h"
#include "log.h"
#include "patcher.h"
#include "selftest.h"
#include "testing/fakeobject.h"
#include <SDL3/SDL.h>
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

namespace gamepadtest {
uint8_t* Sys() { return *reinterpret_cast<uint8_t**>(0x793ddc); }
template <typename T> T& Field(void* object, int32_t offset) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset); }

// What virtual pads' motors were told (SDL_RumbleGamepad reaches their Rumble callback only on a change): low, high.
struct Rumble {
    Uint16 low, high;
};
Rumble g_rumbles[32];
int g_rumbleCount;
bool SDLCALL Rumbled(void*, Uint16 low, Uint16 high) {
    if (g_rumbleCount < 32) g_rumbles[g_rumbleCount] = {low, high};
    return ++g_rumbleCount, true;
}

// A virtual gamepad with every SDL axis and button (its axes and buttons in SDL's order), and motors.
struct VirtualPad {
    SDL_JoystickID id = 0;
    SDL_Joystick* joystick = nullptr;
    bool Attach() {
        SDL_VirtualJoystickDesc desc;
        SDL_INIT_INTERFACE(&desc);
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
        desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        desc.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        desc.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        desc.name = "ReContracts test pad";
        desc.Rumble = Rumbled;
        id = SDL_AttachVirtualJoystick(&desc);
        joystick = id ? SDL_OpenJoystick(id) : nullptr;
        return joystick != nullptr;
    }
    void Detach() {
        if (joystick) SDL_CloseJoystick(joystick);
        if (id) SDL_DetachVirtualJoystick(id);
        joystick = nullptr, id = 0;
    }
};

// One input: sticks -1..1 (y up), triggers 0..1, buttons as SDL bits.
struct Input {
    float lx, ly, rx, ry, lt, rt;
    uint32_t buttons;
};
void Set(VirtualPad& pad, const Input& in) {
    auto stick = [](float v) { return static_cast<Sint16>(lrintf(fmaxf(-32768.0f, fminf(32767.0f, v * 32767.0f)))); };
    auto trigger = [](float v) { return static_cast<Sint16>(lrintf(v * 65535.0f - 32768.0f)); };
    SDL_SetJoystickVirtualAxis(pad.joystick, SDL_GAMEPAD_AXIS_LEFTX, stick(in.lx));
    SDL_SetJoystickVirtualAxis(pad.joystick, SDL_GAMEPAD_AXIS_LEFTY, stick(-in.ly));
    SDL_SetJoystickVirtualAxis(pad.joystick, SDL_GAMEPAD_AXIS_RIGHTX, stick(in.rx));
    SDL_SetJoystickVirtualAxis(pad.joystick, SDL_GAMEPAD_AXIS_RIGHTY, stick(-in.ry));
    SDL_SetJoystickVirtualAxis(pad.joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, trigger(in.lt));
    SDL_SetJoystickVirtualAxis(pad.joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, trigger(in.rt));
    for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) SDL_SetJoystickVirtualButton(pad.joystick, b, (in.buttons >> b & 1) != 0);
}
constexpr uint32_t B(SDL_GamepadButton b) { return 1u << b; }

// The game's key names held in a 260-key table, as "K_A+K_B" in table order.
void Held(const uint8_t* table, char* out, size_t size) {
    struct List {
        int32_t first;
        const char* name;
        const uint32_t* records;
        int32_t count;
    };
    const List* lists = reinterpret_cast<const List*>(0x7593d8);
    size_t n = 0;
    out[0] = 0;
    for (int32_t first = 0; lists->records; first += lists->count, ++lists)
        for (int32_t k = 0; k < lists->count; ++k)
            if (table[first + k])
                n += snprintf(out + n, n < size ? size - n : 0, "%s%s=%x", n ? "+" : "",
                              reinterpret_cast<const char*>(lists->records[3 * k]), table[first + k]);
}

// The live system's fields the pad writes or reads, kept and put back (the mouse sensitivities: the options' +0x138 /
// +0x13c, sys vf45).
uint8_t* Options() { return CallVirtual<uint8_t*>(Sys(), 45); }
uint32_t& Global(uint32_t address) { return *reinterpret_cast<uint32_t*>(address); }
struct KeptSys {  // (and the mouse's sum +0x7f1 / +0x7f5 with its last value 0x790418 / 0x79041c)
    uint32_t x, y, active, senseX, senseY, sumX, sumY, lastX, lastY;
    KeptSys()
        : x(Field<uint32_t>(Sys(), 0x7fd)), y(Field<uint32_t>(Sys(), 0x801)), active(Field<uint32_t>(Sys(), 0x1955)),
          senseX(Field<uint32_t>(Options(), 0x138)), senseY(Field<uint32_t>(Options(), 0x13c)), sumX(Field<uint32_t>(Sys(), 0x7f1)),
          sumY(Field<uint32_t>(Sys(), 0x7f5)), lastX(Global(0x790418)), lastY(Global(0x79041c)) {}
    ~KeptSys() {
        Field<uint32_t>(Sys(), 0x7fd) = x, Field<uint32_t>(Sys(), 0x801) = y, Field<uint32_t>(Sys(), 0x1955) = active;
        Field<uint32_t>(Options(), 0x138) = senseX, Field<uint32_t>(Options(), 0x13c) = senseY;
        Field<uint32_t>(Sys(), 0x7f1) = sumX, Field<uint32_t>(Sys(), 0x7f5) = sumY, Global(0x790418) = lastX, Global(0x79041c) = lastY;
    }
};
}  // namespace gamepadtest

// Input sequences on a virtual gamepad -> the keys held (play / menu layer), the mouse move, the triggers' threshold,
// the precise aim, the game inactive, the pad lost and found again.
SELFTEST_LATE(Gamepad_virtual_pad_keys) {
    using namespace gamepadtest;
    if (!Sys()) return snprintf(failure, failureSize, "needs the system"), false;
    if (!ModernSdlInit(SDL_INIT_GAMEPAD)) return snprintf(failure, failureSize, "SDL: %s", SDL_GetError()), false;
    VirtualPad pad;
    if (!pad.Attach()) return snprintf(failure, failureSize, "virtual pad: %s", SDL_GetError()), false;
    KeptSys kept;
    Field<uint32_t>(Sys(), 0x1955) = 1;
    Field<float>(Sys(), 0x7fd) = 0.0f, Field<float>(Sys(), 0x801) = 0.0f;
    struct Case {
        int menu;  // -2: the game inactive; 2: a menu with the inventory ring open
        Input in;
        const char* keys;
        float dx, dy;
        float mouseBefore;  // (what the game's own mouse wrote this frame; NAN: nothing written)
        float sense;        // (the game's mouse sensitivity, both axes; 0: 1)
    };
    constexpr float none = NAN;
    constexpr SDL_GamepadButton up = SDL_GAMEPAD_BUTTON_DPAD_UP;
    static const Case kCases[] = {
        {0, {}, "", 0, 0, none},
        {0, {0, 1}, "K_W=7f+K_LSHIFT=7f", 0, 0, none},
        {0, {0, 0.6f}, "K_W=7f", 0, 0, none},
        {0, {0, 0.2f}, "", 0, 0, none},  // (inside the dead zone)
        {0, {0.7071f, 0.7071f}, "K_W=7f+K_D=7f+K_LSHIFT=7f", 0, 0, none},
        {0, {0.207f, 0.773f}, "K_W=7f", 0, 0, none},  // (15 degrees off up)
        {0, {0.4f, 0.693f}, "K_W=7f+K_D=7f", 0, 0, none},  // (30 degrees)
        {0, {-0.95f, 0}, "K_A=7f+K_LSHIFT=7f", 0, 0, none},
        {0, {-0.5f, -0.5f}, "K_A=7f+K_S=7f", 0, 0, none},
        {0, {}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "K_E=7f+K_RETURN=7f", 0, 0, none},
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "K_E=7f+K_RETURN=7f", 0, 0, none},  // (held: still its play layer)
        {1, {}, "", 0, 0, none},
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "K_RETURN=7f", 0, 0, none},  // (pressed in a menu)
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH) | B(SDL_GAMEPAD_BUTTON_EAST)}, "K_RETURN=7f+K_SPACE=7f", 0, 0, none},
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_EAST)}, "K_SPACE=7f", 0, 0, none},
        {1, {}, "", 0, 0, none},
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_EAST)}, "K_ESCAPE=7f", 0, 0, none},
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_EAST) | B(up)}, "K_ESCAPE=7f+K_T=7f+K_UP=7f", 0, 0, none},  // (K_T: the ring)
        {1, {0, 0.6f}, "K_W=7f+K_UP=7f", 0, 0, none},  // (the left stick in a menu)
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_WEST)}, "K_R=7f", 0, 0, none},  // (no menu layer: as in play)
        {1, {}, "", 0, 0, none},
        {2, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_LEFT)}, "K_RIGHT=7f", 0, 0, none},  // (the ring: left / right swapped)
        {2, {}, "", 0, 0, none},
        {2, {-0.6f, 0}, "K_D=7f+K_RIGHT=7f", 0, 0, none},
        {2, {0.6f, 0}, "K_A=7f+K_LEFT=7f", 0, 0, none},
        {2, {}, "", 0, 0, none},
        {2, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_EAST)}, "K_T=7f", 0, 0, none},  // (the ring: b closes it, not K_ESCAPE)
        {2, {}, "", 0, 0, none},
        {2, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "K_G=7f", 0, 0, none},  // (drops)
        {2, {0, 0, 0, 0, 0, 0, B(up)}, "K_T=7f", 0, 0, none},  // (dpup closes it again)
        {2, {}, "", 0, 0, none},
        {2, {0, 0, 0, 0, 0, 0.5f}, "M_LBUTTON=7f", 0, 0, none},  // (no ring binding: the menu's, else play's - equips)
        {2, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "K_RETURN=7f", 0, 0, none},
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)}, "K_RIGHT=7f", 0, 0, none},  // (no ring: as it is)
        {0, {}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(up)}, "M_RBUTTON=7f", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)}, "K_ESCAPE=7f", 0, 0, none},
        {0, {}, "", 0, 0, none},
        // back: held 0.5 s the briefing (Hold_back K_B), let go earlier the map (K_M) tapped for two frames
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "K_B=7f", 0, 0, none},
        {0, {}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "", 0, 0, none},
        {0, {}, "K_M=7f", 0, 0, none},
        {0, {}, "K_M=7f", 0, 0, none},
        {0, {}, "", 0, 0, none},
        {1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_BACK)}, "K_M=7f", 0, 0, none},  // (in a menu: at once)
        {0, {}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0.2f}, "", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0.5f}, "M_LBUTTON=7f", 0, 0, none},
        {0, {0, 0, 0, 0, 0.5f, 0}, "", 0, 0, none},  // (the left trigger: no key, only aim)
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) | B(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)}, "M_WHEEL_UP=7f+M_WHEEL_DOWN=7f", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_LEFT_STICK) | B(SDL_GAMEPAD_BUTTON_RIGHT_STICK)}, "K_LCONTROL=7f+K_F1=7f", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_NORTH) | B(SDL_GAMEPAD_BUTTON_MISC1)}, "K_Q=7f+K_B=7f", 0, 0, none},
        {0, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN) | B(SDL_GAMEPAD_BUTTON_DPAD_LEFT) | B(SDL_GAMEPAD_BUTTON_DPAD_RIGHT)}, "K_G=7f+K_Z=7f+K_C=7f", 0, 0, none},
        // The right stick: 220 / 130 degrees per second at full tilt, 0.12 dead zone, squared; frames of 0.1 s; in
        // mouse counts at the game's sensitivity 1: 0.05 degrees a count sideways, 0.04 up and down.
        {0, {0, 0, 1, 0}, "", 440, 0, none},
        {0, {0, 0, 0, -0.56f}, "", 0, 81.25f, none},
        {0, {0, 0, 1, 0, 0.5f, 0}, "", 176, 0, none},  // (aiming: 40 %)
        {0, {0, 0, 0.08f, 0.08f}, "", 0, 0, none},     // (inside the dead zone)
        {0, {0, 0, 1, 0}, "", 445, 0, 5},              // (added to the game's own move)
        {0, {}, "", 0, 0, none},                       // (the last frame's left over: not the game's, so 0)
        {0, {0, 0, -1, 0}, "", -220, 0, none, 2},       // (the game's sensitivity 2: half the counts)
        {0, {0, 0, 0, 1}, "", 0, -162.5f, none, 2},
        {0, {0, 0, 0.5f, 0}, "", 164.1f, 0, none, 0.5f},  // (half tilt at sensitivity 0.5: 0.4318^2 x 22 / 0.025)
        {0, {}, "", 0, 0, none},
        {1, {0, 0, 1, 0}, "", 440, 0, none},  // (a menu: the move, not the sum - the menus' cursor)
        {-2, {0, 1, 1, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "", 0, 0, none},
    };
    int checked = 0;
    for (int pass = 0; pass < 2; ++pass) {  // (pass 1: the pad lost after the cases and found again)
        GamepadTestUse(false, 0, 0);
        GamepadTestUse(true, pad.id, 0);
        for (const Case& c : kCases) {
            g_selfTestStep[0] = pass, g_selfTestStep[1] = static_cast<unsigned>(&c - kCases);
            Field<uint32_t>(Sys(), 0x1955) = c.menu != -2;
            GamepadTestUse(true, pad.id, c.menu >= 1);
            GamepadInventoryRing(c.menu == 2);
            Set(pad, c.in);
            if (!std::isnan(c.mouseBefore)) Field<float>(Sys(), 0x7fd) = c.mouseBefore, Field<float>(Sys(), 0x801) = 0.0f;
            Field<float>(Options(), 0x138) = Field<float>(Options(), 0x13c) = c.sense ? c.sense : 1.0f;
            const float sumX = Field<float>(Sys(), 0x7f1), sumY = Field<float>(Sys(), 0x7f5);
            const float sinceX = sumX - *reinterpret_cast<float*>(0x790418), sinceY = sumY - *reinterpret_cast<float*>(0x79041c);
            GamepadStep(0.1f);
            uint8_t table[260];
            memset(table, 0x7f, sizeof table);
            GamepadKeys(table, sizeof table, false);
            for (uint8_t& v : table) v = v ? 0 : 0x40;  // (cleared: the keys the pad can hold)
            int cleared = 0;
            for (uint8_t v : table) cleared += v != 0;
            memset(table, 0, sizeof table);
            GamepadKeys(table, sizeof table, true);
            char got[256];
            Held(table, got, sizeof got);
            float dx = Field<float>(Sys(), 0x7fd), dy = Field<float>(Sys(), 0x801);
            auto off = [](float got, float expected) { return fabsf(got - expected) > 0.02f + 0.001f * fabsf(expected); };
            // In play the sum moved by the stick's part, its last value along (the game's next move unchanged).
            const bool play = c.menu == 0;
            float movedX = Field<float>(Sys(), 0x7f1) - sumX, movedY = Field<float>(Sys(), 0x7f5) - sumY;
            float wantX = play ? c.dx - (std::isnan(c.mouseBefore) ? 0.0f : c.mouseBefore) : 0.0f, wantY = play ? c.dy : 0.0f;
            bool sumOff = off(movedX, wantX) || off(movedY, wantY) ||
                          off(Field<float>(Sys(), 0x7f1) - *reinterpret_cast<float*>(0x790418), sinceX) ||
                          off(Field<float>(Sys(), 0x7f5) - *reinterpret_cast<float*>(0x79041c), sinceY);
            if (sumOff) {
                GamepadTestUse(false, 0, 0);
                pad.Detach();
                return snprintf(failure, failureSize, "pass %d case %d: the mouse's sum moved %g %g (expected %g %g)", pass,
                                static_cast<int>(&c - kCases), movedX, movedY, wantX, wantY),
                       false;
            }
            if (strcmp(got, c.keys) || off(dx, c.dx) || off(dy, c.dy) || cleared != 27) {
                GamepadTestUse(false, 0, 0);
                pad.Detach();
                return snprintf(failure, failureSize, "pass %d case %d: keys %s (expected %s), mouse %g %g (expected %g %g), %d keys cleared",
                                pass, static_cast<int>(&c - kCases), got, c.keys, dx, dy, c.dx, c.dy, cleared),
                       false;
            }
            ++checked;
        }
        if (pass) break;
        // Lost while held: everything let go; then a new pad (a new id) found by the next frame.
        Field<uint32_t>(Sys(), 0x1955) = 1;
        GamepadTestUse(true, pad.id, 0);
        Set(pad, {0, 1, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)});
        GamepadStep(0.1f);
        pad.Detach();
        GamepadStep(0.1f);
        uint8_t table[260] = {};
        GamepadKeys(table, sizeof table, true);
        char got[256];
        Held(table, got, sizeof got);
        if (*got) {
            GamepadTestUse(false, 0, 0);
            return snprintf(failure, failureSize, "lost pad still holds %s", got), false;
        }
        if (!pad.Attach()) return GamepadTestUse(false, 0, 0), snprintf(failure, failureSize, "virtual pad again: %s", SDL_GetError()), false;
        ++checked;
    }
    GamepadTestUse(false, 0, 0);
    pad.Detach();
    snprintf(failure, failureSize, "%d inputs as expected", checked);
    return true;
}

// The same pad through the live action map (sys +0x1711): a test action set (kind 0) with "K_W", "K_LSHIFT" and the
// combination "K_W+K_LSHIFT"; the map's update (vf19) and IsOn (vf31) after each input. IsOn is the action's value
// (+0x41: the value of the last of its keys to change, unset until one does - so the sequence starts with all down);
// for the combination its down bit (+0x42 0x10: all its keys down) is asked instead.
namespace gamepadtest {
#pragma pack(push, 1)
struct Record {  // (as the game's own: name, kind, keys, not-keys, sequence, ..., flags)
    const char* name;
    uint32_t kind;
    const char* keys;
    const char* notKeys;
    uint32_t sequence, unknown, flags;
};
#pragma pack(pop)
const char* const kZero = reinterpret_cast<const char*>(0x759b3c);  // "0"
}  // namespace gamepadtest

SELFTEST_LATE(Gamepad_live_actions) {
    using namespace gamepadtest;
    if (!ModernSetting("Gamepad", 0)) return snprintf(failure, failureSize, "Gamepad=1 not set (no hooks): nothing to test"), true;
    void* map = Sys() ? Field<void*>(Sys(), 0x1711) : nullptr;
    if (!map) return snprintf(failure, failureSize, "needs the action map"), false;
    if (!ModernSdlInit(SDL_INIT_GAMEPAD)) return snprintf(failure, failureSize, "SDL: %s", SDL_GetError()), false;
    static Record records[] = {
        {"GPT_Walk", 0, "K_W", nullptr, 0, 0, 0},
        {"GPT_Run", 0, "K_LSHIFT", nullptr, 0, 0, 0},
        {"GPT_WalkRun", 0, "K_W+K_LSHIFT", nullptr, 0, 0, 0},
        {},
    };
    for (Record& r : records)
        if (r.name) r.notKeys = kZero;
    static FakeObject* definition = nullptr;  // (an action set's definition: vf0 its records, vf1 a flag)
    if (!definition) definition = new FakeObject({{0, 0}, {1, 0}}, 0x10);
    definition->returns[0] = reinterpret_cast<uint32_t>(records), definition->returns[1] = 0;
    VirtualPad pad;
    if (!pad.Attach()) return snprintf(failure, failureSize, "virtual pad: %s", SDL_GetError()), false;
    KeptSys kept;
    Field<uint32_t>(Sys(), 0x1955) = 1;
    const char* const set = "GamepadSelftest";
    CallVirtual<void>(map, 3, definition->Object(), set, 0u);
    struct Case {
        Input in;
        uint32_t on;  // bits: walk, run, both
    };
    static const Case kCases[] = {
        {{0, 1}, 7}, {{}, 0}, {{0, 0.6f}, 1}, {{0, 1}, 7}, {{0, 0.6f}, 1}, {{}, 0}, {{0.95f, 0}, 2}, {{}, 0},
    };
    GamepadTestUse(false, 0, 0);
    GamepadTestUse(true, pad.id, 0);
    char result[160] = "";
    int n = 0, i = 0;
    for (const Case& c : kCases) {
        g_selfTestStep[0] = i++;
        Set(pad, c.in);
        GamepadStep(0.0f);
        CallVirtual<uint32_t>(map, 19);
        uint32_t on = 0;
        for (int k = 0; k < 2; ++k) on |= (CallVirtual<uint32_t>(map, 31, records[k].name) & 0xff ? 1u : 0u) << k;
        // (the combination: its value is that of its last key to change; whether all are down is +0x42 bit 0x10)
        uint8_t* node = CallVirtual<uint8_t*>(map, 20, records[2].name);
        on |= node && Field<uint8_t*>(node, 4)[0x42] & 0x10 ? 4u : 0u;
        n += snprintf(result + n, sizeof result - n, "%s%x", n ? " " : "", on);
        if (on != c.on && !*failure) snprintf(failure, failureSize, "case %d: actions %x, expected %x", i - 1, on, c.on);
    }
    GamepadTestUse(false, 0, 0);
    CallVirtual<uint32_t>(map, 19);  // (the keys let go again)
    CallVirtual<void>(map, 5, set);
    pad.Detach();
    if (*failure) {
        size_t len = strlen(failure);
        snprintf(failure + len, failureSize - len, " (all: %s)", result);
        return false;
    }
    snprintf(failure, failureSize, "actions per input as expected: %s", result);
    return true;
}

// The settings overlay from the pad: back+start (back first, as one holds it) is the game's for neither (no K_ESCAPE,
// back's map not tapped when let go) and opens the overlay where it can (the Vulkan renderer's); while open the pad
// goes to it (the stick, the dpad: nothing to the game - only selecting, no value written), b closes it; then start
// alone is the game's K_ESCAPE again.
SELFTEST_LATE(Gamepad_overlay_chord) {
    using namespace gamepadtest;
    if (!Sys()) return snprintf(failure, failureSize, "needs the system"), false;
    if (!ModernSdlInit(SDL_INIT_GAMEPAD)) return snprintf(failure, failureSize, "SDL: %s", SDL_GetError()), false;
    VirtualPad pad;
    if (!pad.Attach()) return snprintf(failure, failureSize, "virtual pad: %s", SDL_GetError()), false;
    KeptSys kept;
    Field<uint32_t>(Sys(), 0x1955) = 1;
    GamepadTestUse(false, 0, 0);
    GamepadTestUse(true, pad.id, 0);
    const bool overlay = OverlaySupported();
    if (OverlayIsOpen()) OverlayKey(WM_KEYDOWN, VK_F8, 0);  // (closed to begin with)
    struct Step {
        Input in;
        const char* keys;
        int open;  // 1 open, 0 closed (where the overlay is supported)
        bool overlayOnly;  // (a step for the open overlay: left out where it cannot open)
    };
    const uint32_t back = B(SDL_GAMEPAD_BUTTON_BACK), start = B(SDL_GAMEPAD_BUTTON_START);
    const Step kSteps[] = {
        {{0, 0, 0, 0, 0, 0, back}, "", 0, false},              // (back waits: its held binding)
        {{0, 0, 0, 0, 0, 0, back | start}, "", 1, false},      // the chord: the overlay
        {{0, 0, 0, 0, 0, 0, start}, "", 1, false},             // (back let go: no map tapped)
        {{}, "", 1, false},
        {{0, -1, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "", 1, true},  // (selects in the overlay, not the game's)
        {{}, "", 1, true},
        {{0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_EAST)}, "", 0, true},   // b closes it
        {{}, "", 0, false},
        {{}, "", 0, false},
        {{0, 0, 0, 0, 0, 0, start}, "K_ESCAPE=7f", 0, false},  // the game's again
    };
    char failed[160] = "";
    for (const Step& step : kSteps) {
        if (step.overlayOnly && !overlay) continue;
        Set(pad, step.in);
        GamepadStep(0.1f);
        uint8_t table[260] = {};
        GamepadKeys(table, sizeof table, true);
        char got[128];
        Held(table, got, sizeof got);
        int open = OverlayIsOpen();
        if (strcmp(got, step.keys) || (overlay && step.open >= 0 && open != step.open)) {
            snprintf(failed, sizeof failed, "step %d: keys %s (expected %s), overlay %d (expected %d)",
                     static_cast<int>(&step - kSteps), got, step.keys, open, step.open);
            break;
        }
    }
    if (OverlayIsOpen()) OverlayKey(WM_KEYDOWN, VK_F8, 0);
    Set(pad, {});
    GamepadStep(0.1f);
    GamepadTestUse(false, 0, 0);
    pad.Detach();
    if (*failed) return snprintf(failure, failureSize, "%s", failed), false;
    snprintf(failure, failureSize, "chord, overlay driven, b closed, start the game's again (overlay %s)",
             overlay ? "shown" : "not supported here: keys only");
    return true;
}

// The layer asked of the live game: a press while the scene (sys +0xa5) is paused (+0xbb0 or +0xbb1, set for the test
// and put back) is a menu press (a: K_RETURN only); unpaused it is one exactly when the action set HitmanControl is off.
// Unpaused with the scope's set ScopeControl on (the game's own vf26 / vf27, switched on for the test when off and off
// again; HitmanControl switched off for it the same way) it is a play press - in a level without a scope camera (no
// such set) a menu press.
SELFTEST_LATE(Gamepad_menu_context) {
    using namespace gamepadtest;
    uint8_t* scene = Sys() ? Field<uint8_t*>(Sys(), 0xa5) : nullptr;
    void* map = Sys() ? Field<void*>(Sys(), 0x1711) : nullptr;
    if (!scene || !map) return snprintf(failure, failureSize, "needs the scene and the action map"), false;
    if (!ModernSdlInit(SDL_INIT_GAMEPAD)) return snprintf(failure, failureSize, "SDL: %s", SDL_GetError()), false;
    VirtualPad pad;
    if (!pad.Attach()) return snprintf(failure, failureSize, "virtual pad: %s", SDL_GetError()), false;
    KeptSys kept;
    uint8_t pause[2] = {scene[0xbb0], scene[0xbb1]};
    Field<uint32_t>(Sys(), 0x1955) = 1;
    bool hitman = CallVirtual<uint8_t>(map, 28, "HitmanControl") != 0;
    GamepadTestUse(false, 0, 0);
    GamepadTestUse(true, pad.id, -1);
    char got[5][64] = {};
    bool scope = false;
    for (int k = 0; k < 5; ++k) {  // unpaused, paused A, paused B, unpaused, unpaused in the scope without HitmanControl
        scene[0xbb0] = k == 1, scene[0xbb1] = k == 2;
        bool switched = k == 4 && !CallVirtual<uint8_t>(map, 28, "ScopeControl"), hitmanOff = k == 4 && hitman;
        if (switched) CallVirtual<void>(map, 26, "ScopeControl");
        if (hitmanOff) CallVirtual<void>(map, 27, "HitmanControl");
        if (k == 4) scope = CallVirtual<uint8_t>(map, 28, "ScopeControl") != 0;
        Set(pad, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)});
        GamepadStep(0.0f);
        uint8_t table[260] = {};
        GamepadKeys(table, sizeof table, true);
        Held(table, got[k], sizeof got[k]);
        Set(pad, {});
        GamepadStep(0.0f);
        if (hitmanOff) CallVirtual<void>(map, 26, "HitmanControl");
        if (switched) CallVirtual<void>(map, 27, "ScopeControl");
    }
    scene[0xbb0] = pause[0], scene[0xbb1] = pause[1];
    GamepadTestUse(false, 0, 0);
    pad.Detach();
    const char* play = hitman ? "K_E=7f+K_RETURN=7f" : "K_RETURN=7f";
    const char* expected[5] = {play, "K_RETURN=7f", "K_RETURN=7f", play, scope ? "K_E=7f+K_RETURN=7f" : "K_RETURN=7f"};
    for (int k = 0; k < 5; ++k)
        if (strcmp(got[k], expected[k])) return snprintf(failure, failureSize, "case %d: %s, expected %s", k, got[k], expected[k]), false;
    snprintf(failure, failureSize, "as expected (HitmanControl %s now; the scope's set %s)", hitman ? "on" : "off",
             scope ? "tested" : "not in this level");
    return true;
}

// The game's vibration through its own entries (the live input system 0x793de0: vf15 an effect, vf14 one later, vf16
// / vf21 stopped, 0x410c00 let through while paused) and its waveforms on the game's clock (sys +0x14, 1/1024 s; set
// per step and put back) -> what the virtual pad's motors are told: the low-frequency motor at the effect's level (highbump 1 x cos,
// lowbump 0.5, mediumbump 0.75, lowrumble 0.25 x sin over 3 s), once 0 when it ends; nothing with the game's option
// VibrationMode off (kept and put back), the game inactive, or the scene paused unless let through.
SELFTEST_LATE(Gamepad_rumble) {
    using namespace gamepadtest;
    if (!ModernSetting("Gamepad", 0)) return snprintf(failure, failureSize, "Gamepad=1 not set (no hooks): nothing to test"), true;
    void* input = *reinterpret_cast<void**>(0x793de0);
    uint8_t* scene = Sys() ? Field<uint8_t*>(Sys(), 0xa5) : nullptr;
    if (!input || !scene) return snprintf(failure, failureSize, "needs the input system and the scene"), false;
    if (!ModernSdlInit(SDL_INIT_GAMEPAD)) return snprintf(failure, failureSize, "SDL: %s", SDL_GetError()), false;
    VirtualPad pad;
    if (!pad.Attach()) return snprintf(failure, failureSize, "virtual pad: %s", SDL_GetError()), false;
    KeptSys kept;
    int32_t clock = Field<int32_t>(Sys(), 0x14);
    uint8_t pause[2] = {scene[0xbb0], scene[0xbb1]};
    auto option = [](uint32_t on) { OrigFn<void(__thiscall*)(void*, const char*, uint32_t)>(0x405a30)(Options(), "VibrationMode", on); };
    uint32_t vibration = CallVirtual<uint32_t>(Options(), 22, "VibrationMode", 0u);
    struct Step {
        int what, value;  // 1 effect (vf15), 2 stop (vf16), 3 stop all (vf21), 4 while paused (0x410c00), 5 the scene
                          // paused, 6 the option, 7 the game active, 8 an effect 1 s later (vf14)
        int32_t at;       // the clock (ticks after the start)
        int32_t low;      // the low motor told (-1: nothing told; the high one always 0)
    };
    static const Step kSteps[] = {
        {6, 1, 0, -1},       {1, 3, 0, 65535},    {0, 0, 102, 46205},  {0, 0, 205, 0},      {0, 0, 300, -1},
        {1, 1, 1000, 32767}, {5, 1, 1000, 0},     {4, 2, 1000, 32767}, {4, 0, 1000, 0},     {5, 0, 1000, 32767},
        {2, 0, 1000, 0},     {1, 2, 2000, 49151}, {3, 0, 2000, 0},     {7, 0, 3000, -1},    {1, 3, 3000, -1},
        {7, 1, 3000, 65535}, {2, 0, 3000, 0},     {6, 0, 4000, -1},    {1, 3, 4000, -1},    {6, 1, 4000, -1},
        {1, 4, 5000, -1},    {0, 0, 6536, 16383}, {0, 0, 8200, 0},      {8, 3, 9000, -1},    {0, 0, 10024, 65535},
        {0, 0, 10300, 0},
    };
    Field<uint32_t>(Sys(), 0x1955) = 1;
    scene[0xbb0] = scene[0xbb1] = 0;
    GamepadTestUse(false, 0, 0);
    GamepadTestUse(true, pad.id, 0);
    char got[512] = "";
    int n = 0;
    for (const Step& s : kSteps) {
        int i = static_cast<int>(&s - kSteps);
        g_selfTestStep[0] = i;
        Field<int32_t>(Sys(), 0x14) = 0x40000 + s.at;
        uint32_t sent = 1;
        switch (s.what) {
        case 1: sent = CallVirtual<uint8_t>(input, 15, 0u, static_cast<uint32_t>(s.value)); break;
        case 2: sent = CallVirtual<uint8_t>(input, 16, 0u); break;
        case 3: CallVirtual<void>(input, 21); break;
        case 4: sent = OrigFn<uint8_t(__thiscall*)(void*, uint32_t, uint32_t)>(0x410c00)(input, 0u, static_cast<uint32_t>(s.value)); break;
        case 5: scene[0xbb0] = static_cast<uint8_t>(s.value); break;
        case 6: option(static_cast<uint32_t>(s.value)); break;
        case 7: Field<uint32_t>(Sys(), 0x1955) = static_cast<uint32_t>(s.value); break;
        case 8: sent = CallVirtual<uint8_t>(input, 14, 0u, static_cast<uint32_t>(s.value), 1.0f, 1.0f); break;
        }
        g_rumbleCount = 0;
        GamepadStep(0.0f);
        int32_t low = g_rumbleCount ? g_rumbles[0].low : -1;
        n += snprintf(got + n, n < 512 ? 512 - n : 0, "%s%d", i ? " " : "", static_cast<int>(low));
        bool wrong = (sent & 0xff) != 1 || g_rumbleCount > 1 || (g_rumbleCount && g_rumbles[0].high) || (low < 0) != (s.low < 0) || abs(low - s.low) > 400;
        if (wrong && !*failure)
            snprintf(failure, failureSize, "step %d: %d calls, low %d high %d (expected %d), sent %u", i, g_rumbleCount, static_cast<int>(low),
                     g_rumbleCount ? g_rumbles[0].high : 0, static_cast<int>(s.low), sent & 0xff);
    }
    GamepadTestUse(false, 0, 0);
    pad.Detach();
    option(vibration);
    Field<int32_t>(Sys(), 0x14) = clock;
    scene[0xbb0] = pause[0], scene[0xbb1] = pause[1];
    size_t len = strlen(failure);
    snprintf(failure + len, failureSize - len, "%s%s", len ? " - all: " : "motors told as expected: ", got);
    return !len;
}

// For a device run with a real pad (ReContracts.ini Gamepad=1 and GamepadRumbleProbe=<kind>[,<kind>...], up to 5;
// tools/deck.sh --steam): the game's option VibrationMode as the run found it (with Gamepad=1 on unless
// GamepadRumble=0: input +0x28 the same) logged and, when off, turned on as the controls menu does (0x405a30 and input
// vf20(1); the game writes it into its ini when it exits), then the effects queued through the input system 4 s apart
// (vf14, seconds later), let through while the scene is paused (0x410c00: the intro is) until the last has ended. The
// pad plays them in the following frames (a log line "gamepad: rumble ..." each). Without GamepadRumbleProbe: nothing.
namespace gamepadtest {
int g_probeSeconds;
}
SELFTEST_LATE(Gamepad_probe_rumble) {
    using namespace gamepadtest;
    char kinds[64];
    ModernSettingText("GamepadRumbleProbe", kinds, sizeof kinds);
    if (!*kinds) return snprintf(failure, failureSize, "no GamepadRumbleProbe in ReContracts.ini: nothing played"), true;
    void* input = *reinterpret_cast<void**>(0x793de0);
    if (!input || !Options()) return snprintf(failure, failureSize, "needs the input system and the options"), false;
    uint32_t option = CallVirtual<uint32_t>(Options(), 22, "VibrationMode", 0u);
    uint32_t flag = Field<uint8_t>(input, 0x28);
    if (!option) {
        OrigFn<void(__thiscall*)(void*, const char*, uint32_t)>(0x405a30)(Options(), "VibrationMode", 1u);
        CallVirtual<void>(input, 20, 1u);
    }
    OrigFn<uint8_t(__thiscall*)(void*, uint32_t, uint32_t)>(0x410c00)(input, 0u, 1u);  // (paused too: the intro is)
    int n = 0, queued = 0;
    for (char* at = kinds; *at && n < 5; ++n) {
        uint32_t kind = strtoul(at, &at, 10);
        queued += CallVirtual<uint8_t>(input, 14, 0u, kind, 4.0f * n, 1.0f) & 1;
        at += strspn(at, ", ");
    }
    g_probeSeconds = 4 * n + 6;
    // (what gates it, every 2 s: the game's clock, the scene paused, the game active; let through until the end)
    auto watch = [](void*) -> DWORD {
        for (int i = 0; i <= g_probeSeconds / 2; ++i, Sleep(2000)) {
            uint8_t* scene = Field<uint8_t*>(Sys(), 0xa5);
            Log("gamepad probe: clock %d, paused %u %u, active %u", Field<int32_t>(Sys(), 0x14), scene ? scene[0xbb0] : 9,
                scene ? scene[0xbb1] : 9, Field<uint32_t>(Sys(), 0x1955));
        }
        OrigFn<uint8_t(__thiscall*)(void*, uint32_t, uint32_t)>(0x410c00)(*reinterpret_cast<void**>(0x793de0), 0u, 0u);
        return 0;
    };
    if (HANDLE thread = CreateThread(nullptr, 0, watch, nullptr, 0, nullptr)) CloseHandle(thread);
    SYSTEMTIME now;
    GetLocalTime(&now);
    Log("gamepad probe: effects %s from %02u:%02u:%02u, 4 s apart", kinds, now.wHour, now.wMinute, now.wSecond);
    snprintf(failure, failureSize, "VibrationMode %u at the start (input +0x28 %u), effects %s queued: %d of %d", option, flag, kinds, queued, n);
    return queued == n;
}

// For a device run with a real pad (ReContracts.ini Gamepad=1 and GamepadRumbleRaw=1): SDL's rumble straight from a
// thread, past the game's queue, 5 s apart from the moment the test runs (wall times logged) - 1 the low motor at full
// for 2 s in one call, 2 both motors in one call, 3 the low motor changed every 16 ms for 2 s (as the game's waveforms
// are sent), 4 the low motor changed every 100 ms for 2 s. What a hand feels tells which way the pad takes rumble.
namespace gamepadtest {
DWORD __stdcall RawRumbles(void*) {
    int n = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&n);
    SDL_Gamepad* pad = n ? SDL_OpenGamepad(ids[0]) : nullptr;  // (the module's, counted once more)
    SDL_free(ids);
    if (!pad) return Log("gamepad raw: no pad"), 0;
    for (int variant = 1; variant <= 4; ++variant) {
        SYSTEMTIME now;
        GetLocalTime(&now);
        int sends = 0, failed = 0;
        auto rumble = [&](Uint16 low, Uint16 high, Uint32 ms) { ++sends, failed += !SDL_RumbleGamepad(pad, low, high, ms); };
        if (variant <= 2) rumble(0xffff, variant == 2 ? 0xffff : 0, 2000), Sleep(2000);
        else
            for (int t = 0, step = variant == 3 ? 16 : 100; t < 2000; t += step) rumble(t / step % 2 ? 0xfffe : 0xffff, 0, 250), Sleep(step);
        rumble(0, 0, 0);
        Log("gamepad raw: %d at %02u:%02u:%02u, 2 s, %d sends, %d failed%s%s", variant, now.wHour, now.wMinute, now.wSecond, sends, failed,
            failed ? ": " : "", failed ? SDL_GetError() : "");
        Sleep(3000);
    }
    SDL_CloseGamepad(pad);
    return 0;
}
}  // namespace gamepadtest

SELFTEST_LATE(Gamepad_probe_raw) {
    using namespace gamepadtest;
    if (!ModernSetting("GamepadRumbleRaw", 0)) return snprintf(failure, failureSize, "no GamepadRumbleRaw in ReContracts.ini: nothing played"), true;
    if (HANDLE thread = CreateThread(nullptr, 0, RawRumbles, nullptr, 0, nullptr)) CloseHandle(thread);
    snprintf(failure, failureSize, "four rumbles playing");
    return true;
}

// For a device run without hands on the pad (tools/deck.sh --selftest --skip "+Gamepad_demo" --ini with
// GamepadDemo=<stage>): a virtual pad, made the module's, played by a thread on a timeline in real seconds while the
// game goes on - stage 1 skips the intro (start), 2 also runs forward (C01-1: to a door), 3 also opens it (a), 4 also
// walks and turns the camera, 5 also opens the in-game menu and moves down in it; 6 measures the turn (below); 9..11 the main menu. The
// screenshot at the run's end shows the outcome. Without GamepadDemo: nothing.
namespace gamepadtest {
struct Step {
    float at;
    int stage;
    Input in;
    const char* what;
};
const Step kDemo[] = {
    {0.0f, 1, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)}, "start (skip the intro)"},
    {0.4f, 1, {}, "release"},
    {8.0f, 2, {0, 1}, "left stick up (run)"},
    {12.5f, 2, {}, "release"},
    {13.0f, 3, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "a (action)"},
    {13.3f, 3, {}, "release"},
    {15.0f, 4, {0, 0.6f, 1, 0}, "left stick half up, right stick right (walk, turn)"},
    {16.5f, 4, {}, "release"},
    {17.5f, 5, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)}, "start (menu)"},
    {17.8f, 5, {}, "release"},
    {19.0f, 5, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"},
    {19.3f, 5, {}, "release"},
    {20.0f, 5, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"},
    {20.3f, 5, {}, "release"},
    // The main menu (scene AllLevels\Logos.gms): the movies skipped (start = K_ESCAPE: the logos' ZVIDEOKEYS take
    // only ZW_CANCEL), 9 then twice down, 10 also a (select), 11 also b (back).
    {0.5f, 9, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)}, "start (skip)"}, {0.8f, 9, {}, "release"},
    {4.0f, 9, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)}, "start (skip)"}, {4.3f, 9, {}, "release"},
    {8.0f, 9, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)}, "start (skip)"}, {8.3f, 9, {}, "release"},
    {24.0f, 9, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"},
    {24.3f, 9, {}, "release"},
    {25.0f, 9, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"},
    {25.3f, 9, {}, "release"},
    {26.5f, 10, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "a (select)"},
    {26.8f, 10, {}, "release"},
    {29.0f, 11, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_EAST)}, "b (back)"},
    {29.3f, 11, {}, "release"},
    // 12 also four down from "Quit" (Start, Load, Training, Options) and a: the options.
    {31.0f, 12, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"}, {31.3f, 12, {}, "release"},
    {32.0f, 12, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"}, {32.3f, 12, {}, "release"},
    {33.0f, 12, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"}, {33.3f, 12, {}, "release"},
    {34.0f, 12, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"}, {34.3f, 12, {}, "release"},
    {35.5f, 12, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "a (options)"}, {35.8f, 12, {}, "release"},
    // 13 also three down from "Back" (Graphics, Sound, Control setup) and a: the controls, with "Vibration".
    {38.0f, 13, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"}, {38.3f, 13, {}, "release"},
    {39.0f, 13, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"}, {39.3f, 13, {}, "release"},
    {40.0f, 13, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN)}, "dpad down"}, {40.3f, 13, {}, "release"},
    {41.5f, 13, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_SOUTH)}, "a (control setup)"}, {41.8f, 13, {}, "release"},
};
// Stages 20 / 21 (a level with sky, e.g. C01-2): the intro skipped, the gun drawn, 20 in first person (21 stays in
// third, to compare), the right stick up to look at the sky; then the coming frame's draws traced (VulkanTrace).
struct SkyStep {
    float at;
    bool firstPersonOnly;
    Input in;
    const char* what;
};
const SkyStep kSky[] = {
    {0.0f, false, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)}, "start (skip the intro)"},
    {0.4f, false, {}, "release"},
    {6.0f, false, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_NORTH)}, "y (draw the gun)"},
    {6.3f, false, {}, "release"},
    {8.0f, true, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_RIGHT_STICK)}, "right stick press (first person)"},
    {8.3f, true, {}, "release"},
    {9.5f, false, {0, 0, 0, 1}, "right stick up (look up)"},
    {10.3f, false, {}, "release"},
    {12.0f, false, {}, "trace the coming frame"},
};
VirtualPad g_demoPad;
int g_demoStage;
// Stage 6 (C01-1, no screen needed): the intro skipped, then the right stick held right at full and at 0.6 tilt for 3 s
// each while the player's rotation (its node, ZGEOM +8: 9 floats) is sampled every 20 ms - the angle between samples
// (acos((trace(A^T B) - 1) / 2)) summed; logged in degrees per second over the last 2 s with the game's sensitivity.
void MeasureTurn() {
    auto player = [] {
        uint8_t* gameData = *reinterpret_cast<uint8_t**>(0x793e04);
        uint8_t* live = gameData ? *reinterpret_cast<uint8_t**>(gameData + 8) : nullptr;
        return live && *reinterpret_cast<const uint32_t*>(live) == 0x723d80 ? live : nullptr;
    };
    // (the intro skipped once; then the left stick pushed for 0.5 s every 3 s until the player moves, 90 s at most)
    Set(g_demoPad, {0, 0, 0, 0, 0, 0, B(SDL_GAMEPAD_BUTTON_START)});
    Sleep(300);
    Set(g_demoPad, {});
    for (int i = 0; i < 30; ++i) {
        Sleep(2500);
        uint8_t* hitman = player();
        if (!hitman) continue;
        const float* at = Field<const float*>(hitman, 8) + 9;
        float from[3] = {at[0], at[1], at[2]};
        Set(g_demoPad, {0, 1});
        Sleep(500);
        Set(g_demoPad, {});
        if (from[0] != at[0] || from[1] != at[1] || from[2] != at[2]) {
            Log("gamepad measure: the player moves after %d s", 3 * i + 3);
            break;
        }
    }
    Sleep(1500);
    uint8_t* options = Options();
    uint8_t* scene = Field<uint8_t*>(Sys(), 0xa5);
    Log("gamepad measure: the game's mouse sensitivity %g / %g; active %u, paused %u %u, HitmanControl %u, player %p",
        Field<float>(options, 0x138), Field<float>(options, 0x13c), Field<uint32_t>(Sys(), 0x1955), scene[0xbb0], scene[0xbb1],
        CallVirtual<uint8_t>(Field<void*>(Sys(), 0x1711), 28, "HitmanControl"), player());
    if (uint8_t* hitman = player()) {  // (walking: does the player take the pad at all)
        const float* at = Field<const float*>(hitman, 8) + 9;
        float from[3] = {at[0], at[1], at[2]};
        Set(g_demoPad, {0, 1});
        Sleep(1500);
        Set(g_demoPad, {});
        Log("gamepad measure: left stick up 1.5 s: moved %.1f", sqrtf((at[0] - from[0]) * (at[0] - from[0]) + (at[1] - from[1]) * (at[1] - from[1]) + (at[2] - from[2]) * (at[2] - from[2])));
        Sleep(1000);
    }
    for (float tilt : {1.0f, 0.6f}) {
        uint8_t* hitman = player();
        if (!hitman) return Log("gamepad measure: no player");
        const float* m = Field<const float*>(hitman, 8);
        float before[9], now[9];
        memcpy(before, m, sizeof before);
        Set(g_demoPad, {0, 0, tilt, 0});
        double turned = 0.0, steady = 0.0, counts = 0.0, rate = 0.0;
        int turning = 0;
        for (int i = 1; i <= 150; ++i) {
            Sleep(20);
            counts += Field<float>(Sys(), 0x7fd);  // (a sample of the mouse move per 20 ms)
            // (the game's own turn: +0xe07 degrees per 1/60 s while +0x47c has 0x40 / 0x20 - ZHM2TurnControl)
            if (Field<uint32_t>(hitman, 0x47c) & 0x60) ++turning;
            rate += Field<float>(hitman, 0xe07);
            memcpy(now, m, sizeof now);
            double trace = 0.0;
            for (int k = 0; k < 9; ++k) trace += static_cast<double>(before[k]) * now[k];
            double angle = acos(fmax(-1.0, fmin(1.0, (trace - 1.0) / 2.0))) * 57.29577951308232;
            turned += angle;
            if (i > 50) steady += angle;
            memcpy(before, now, sizeof before);
        }
        Set(g_demoPad, {});
        Log("gamepad measure: right stick %.1f: %.1f degrees in 3 s, %.1f degrees per second over the last 2 s (mouse "
            "move samples summed %.0f; the game's turn rate x 60: %.1f degrees per second, turning in %d of 150 samples)",
            tilt, turned, steady / 2.0, counts, rate / 150.0 * 60.0, turning);
        Sleep(1500);
    }
}

// Stage 22 (hands on the real pad, no virtual one): ReContracts.trace next to the game, made from outside (ssh),
// traces the coming frame (VulkanTrace) and is removed - a frame of the moment a tester shows.
DWORD __stdcall TraceOnRequest(void*) {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = n ? strrchr(path, '\\') : nullptr;
    strcpy(slash ? slash + 1 : path, "ReContracts.trace");
    Log("gamepad demo: ReContracts.trace traces the coming frame");
    for (;;) {
        Sleep(200);
        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) continue;
        DeleteFileA(path);
        vk8::TraceNextFrame();
        Log("gamepad demo: trace requested");
    }
}

DWORD __stdcall DemoThread(void*) {
    ULONGLONG start = GetTickCount64();
    Log("gamepad demo: started at %.1f s", clock() / static_cast<float>(CLOCKS_PER_SEC));
    if (g_demoStage == 6) return MeasureTurn(), 0;
    if (g_demoStage >= 20) {
        for (const SkyStep& s : kSky) {
            if (s.firstPersonOnly && g_demoStage != 20) continue;
            while (GetTickCount64() - start < static_cast<ULONGLONG>(s.at * 1000.0f)) Sleep(10);
            Set(g_demoPad, s.in);
            if (&s == &kSky[sizeof(kSky) / sizeof(kSky[0]) - 1]) vk8::TraceNextFrame();
            Log("gamepad demo: %.1f s %s", s.at, s.what);
        }
        return 0;
    }
    for (const Step& s : kDemo) {
        if (s.stage > g_demoStage || (s.stage >= 9) != (g_demoStage >= 9)) continue;
        while (GetTickCount64() - start < static_cast<ULONGLONG>(s.at * 1000.0f)) Sleep(10);
        Set(g_demoPad, s.in);
        Log("gamepad demo: %.1f s %s", s.at, s.what);
    }
    return 0;
}
}  // namespace gamepadtest

SELFTEST_LATE(Gamepad_demo_timeline) {
    using namespace gamepadtest;
    g_demoStage = ModernSetting("GamepadDemo", 0);
    if (!g_demoStage) return snprintf(failure, failureSize, "no GamepadDemo in ReContracts.ini: nothing played"), true;
    if (g_demoStage == 22) {
        if (HANDLE thread = CreateThread(nullptr, 0, TraceOnRequest, nullptr, 0, nullptr)) CloseHandle(thread);
        return snprintf(failure, failureSize, "stage 22: traces on request"), true;
    }
    if (!ModernSdlInit(SDL_INIT_GAMEPAD) || !g_demoPad.Attach()) return snprintf(failure, failureSize, "virtual pad: %s", SDL_GetError()), false;
    GamepadTestUse(true, g_demoPad.id, -1);
    if (HANDLE thread = CreateThread(nullptr, 0, DemoThread, nullptr, 0, nullptr)) CloseHandle(thread);
    snprintf(failure, failureSize, "stage %d playing", g_demoStage);
    return true;
}
