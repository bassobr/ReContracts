// Widescreen: Hor+ field of view and HUD scaling (see widescreen.h).
#include "modern/widescreen.h"
#include "log.h"
#include "modern/modern.h"
#include "patcher.h"
#include <cmath>
#include <cstring>
#include <initializer_list>

namespace {
template <typename T> T& At(const void* p, uint32_t offset) {
    return *reinterpret_cast<T*>(const_cast<uint8_t*>(static_cast<const uint8_t*>(p)) + offset);
}
int g_horPlus = -1;  // -1: not read yet
}  // namespace

bool WidescreenHorPlus() {
    if (g_horPlus < 0) {
        char mode[16];
        ModernSettingText("FovMode", mode, sizeof(mode));
        g_horPlus = _stricmp(mode, "auto") == 0;
    }
    return g_horPlus != 0;
}

int WidescreenExchangeHorPlus(int mode) {
    int old = g_horPlus;
    g_horPlus = mode;
    return old;
}

float WidescreenFovScale() {
    static const float scale = ModernSetting("FovScale", 100) / 100.0f;
    return scale > 0.1f && scale < 10.0f ? scale : 1.0f;
}

HorPlusView HorPlus(float fov, float zoom, float shown, float width, float height, float scale) {
    auto widen = [fov](double by) { return by == 1.0 ? fov : static_cast<float>(2.0 * atan(by * tan(0.5 * fov))); };
    HorPlusView v = {widen(scale), shown, widen(scale)};
    if (!(width > 0.0f && height > 0.0f && zoom > 0.0f && shown > 0.0f)) {
        v.zoom = zoom;
        return v;
    }
    float k = 0.75f * (width / height) * (zoom / shown);  // (float: exactly 1 for 4:3 sizes)
    if (k < 1.0f) k = 1.0f;  // narrower than 4:3: the horizontal view kept (the vertical one grows)
    v.fov = widen(static_cast<double>(k) * scale);
    return v;
}

void WidescreenSetView(uint8_t* camera, uint32_t nearBits, uint32_t farBits, int32_t width, int32_t height, float aspect) {
    uint32_t fovBits = At<uint32_t>(camera, 0x58);
    if (!WidescreenHorPlus() || (At<uint32_t>(camera, 0x44) & 1)) {
        CallVirtual<void>(camera, 97, fovBits, nearBits, farBits, width, height, aspect);
        return;
    }
    const float* area = &At<float>(camera, 0x16c);  // (vf86's)
    float zoom = At<float>(camera, 0x17c), shown = area[2] > 0.0f ? area[3] / area[2] : zoom;
    HorPlusView v = HorPlus(At<float>(camera, 0x58), zoom, shown, static_cast<float>(width), static_cast<float>(height),
                            WidescreenFovScale());
    At<float>(camera, 0x17c) = v.zoom;  // (vf97 takes the cull planes' height from it)
    CallVirtual<void>(camera, 97, v.fov, nearBits, farBits, width, height, aspect);
    At<uint32_t>(camera, 0x58) = fovBits;
    At<float>(camera, 0x17c) = zoom;
}

namespace {
float g_hudScaleForTest;  // (self-tests: a scale instead of the setting; 0 none)
}  // namespace

float WidescreenExchangeHudScale(float scale) {
    float old = g_hudScaleForTest;
    g_hudScaleForTest = scale;
    return old;
}

float WidescreenHudScale() {
    if (g_hudScaleForTest != 0.0f) return g_hudScaleForTest;
    static const int setting = [] {  // percent; -1: auto
        char text[16];
        ModernSettingText("HudScale", text, sizeof(text));
        return _stricmp(text, "auto") == 0 ? -1 : ModernSetting("HudScale", 100);
    }();
    if (setting >= 0) return setting >= 25 && setting <= 1600 ? setting / 100.0f : 1.0f;
    const uint8_t* sys = *reinterpret_cast<uint8_t* const*>(0x793ddc);
    float scale = sys ? At<int32_t>(sys, 0x75) / 768.0f : 1.0f;  // (auto: the screen height over 1024x768's)
    return scale >= 1.05f ? scale : 1.0f;
}

namespace {
bool FlatCamera(const uint8_t* camera) {  // (menus, cursor, inventory texts: flag 0x200000, 45 degrees)
    return (At<uint32_t>(camera, 0x44) & 0x200000) && fabsf(At<float>(camera, 0x58) - 0.785398185f) < 1e-3f;
}
}  // namespace

bool WidescreenZoomArea(const uint8_t* camera, float* area) {
    float s = WidescreenHudScale();
    if (s == 1.0f || !FlatCamera(camera)) return false;
    const float* own = &At<float>(camera, 0x16c);
    if (own[0] <= 0.0f && own[1] <= 0.0f && own[2] >= 1.0f && own[3] >= 1.0f) return false;
    float x = 0.5f + (own[0] - 0.5f) * s, y = 0.5f + (own[1] - 0.5f) * s, w = own[2] * s, h = own[3] * s;
    if (x < 0.0f || y < 0.0f || x + w > 1.0f || y + h > 1.0f) return false;
    area[0] = x, area[1] = y, area[2] = w, area[3] = h;
    return true;
}

void WidescreenFrustum(uint8_t* frustum, const uint8_t* camera) {
    uint32_t flags = At<uint32_t>(camera, 0x44);
    if (flags & 1) return;
    if (WidescreenHorPlus()) {
        const float* area = &At<float>(frustum, 0x114);
        float zoom = At<float>(frustum, 0x124), shown = area[2] > 0.0f ? area[3] / area[2] : zoom;
        HorPlusView v = HorPlus(At<float>(frustum, 0x104), zoom, shown, At<float>(camera, 0x4c), At<float>(camera, 0x50),
                                WidescreenFovScale());
        At<float>(frustum, 0x104) = v.fov;
        At<float>(frustum, 0x124) = v.zoom;
    }
    float hud = WidescreenHudScale();
    // The flat 2D cameras (flag 0x200000, 45 degrees: menus, cursor, inventory texts) zoomed about the middle - one
    // that draws into part of the screen by its larger viewport instead (WidescreenZoomArea); 3D interface cameras (the
    // item ring 0.317, the weapon viewer) frame their objects by themselves.
    float area[4];
    if (FlatCamera(camera) && hud != 1.0f && !WidescreenZoomArea(camera, area))
        At<float>(frustum, 0x104) = static_cast<float>(2.0 * atan(tan(0.5 * At<float>(frustum, 0x104)) / hud));
}

double WidescreenLodTangent(const uint8_t* frustum, double tangent) {
    if (!WidescreenHorPlus()) return tangent;
    double k = 0.75 * At<float>(frustum, 0x110);  // (the camera's +0x3c: width / height with vf57 = 1)
    return k > 1.0 ? tangent / k : tangent;
}

bool WidescreenLetterbox(float bar43, int32_t width, int32_t height, float* bar) {
    if (!WidescreenHorPlus() || width <= 0 || height <= 0 || width * 3 == height * 4) return false;
    float band = (4.0f / 3.0f) / (1.0f - 2.0f * bar43);  // the band's aspect at 4:3
    float b = 0.5f * (1.0f - static_cast<float>(width) / static_cast<float>(height) / band);
    *bar = b > 0.0f ? b : 0.0f;
    return true;
}

int32_t WidescreenLayoutSize(int32_t size) {
    float s = WidescreenHudScale();
    return s == 1.0f ? size : static_cast<int32_t>(static_cast<float>(size) / s);
}

int32_t WidescreenFrameWidth(int32_t width) {
    float s = WidescreenHudScale();
    const uint8_t* sys = *reinterpret_cast<uint8_t* const*>(0x793ddc);
    if (s == 1.0f || width <= 640 || !sys) return width;
    int32_t narrower = width - static_cast<int32_t>(static_cast<float>(At<int32_t>(sys, 0x71)) * (1.0f - 1.0f / s));
    return narrower > 640 ? narrower : 640;
}

void WidescreenCursorRange(float* low, float* highX, float* highY) {
    float s = WidescreenHudScale();
    if (s == 1.0f) return;
    float cx = *highX * 0.5f, cy = *highY * 0.5f;
    low[0] = cx - cx / s, low[1] = cy - cy / s;
    *highX = cx + cx / s, *highY = cy + cy / s;
}

static int TraceFlags() {
    static const int trace = ModernSetting("WidescreenTrace", 0);
    return trace;
}

namespace {
// The layout edge a point keeps under HudScale: left / right of the centred 640 x 480 block (above / below it) that
// edge, inside it the middle.
float Edge(float v, float size, float block) {
    return v < 0.5f * (size - block) ? 0.0f : v > 0.5f * (size + block) ? size : 0.5f * size;
}
const void* g_cursor;    // ZWINDOWS' cursor geom (SetCursor)
const void* g_parts[8];  // the HUD's parts (ZOnScreenDisplay::Init)
int g_partCount;
bool Under(const void* object, const void* const* set, int count) {
    const void* parent = object;
    for (int up = 0; up < 6 && parent; ++up, parent = CallVirtual<void*>(const_cast<void*>(parent), 7))
        for (int i = 0; i < count; ++i)
            if (parent == set[i]) return true;
    return false;
}
}  // namespace

void GuiAnchor(double zoom, float* position, float width, float height) {
    if (!(zoom > 1.001 || zoom < 0.999)) return;
    float move = static_cast<float>(1.0 / zoom - 1.0);
    position[0] += (Edge(position[0], width, 640.0f) - 0.5f * width) * move;
    position[1] += (Edge(position[1], height, 480.0f) - 0.5f * height) * move;
}

void HudZoom(float scale, float* position, float width, float height) {
    position[0] = Edge(position[0], width, 640.0f) * (1.0f - scale) + scale * position[0];
    position[1] = Edge(position[1], height, 480.0f) * (1.0f - scale) + scale * position[1];
}

void WidescreenCursorObject(const void* geom) { g_cursor = geom; }

void WidescreenHudParts(void* const* parts, int count) {
    if (TraceFlags() & 2)
        Log("widescreen: HUD parts %p %p %p %p %p", count > 0 ? parts[0] : nullptr, count > 1 ? parts[1] : nullptr,
            count > 2 ? parts[2] : nullptr, count > 3 ? parts[3] : nullptr, count > 4 ? parts[4] : nullptr);
    g_partCount = 0;
    for (int i = 0; i < count && g_partCount < 8; ++i)
        if (parts[i]) g_parts[g_partCount++] = parts[i];
}

void WidescreenGuiAnchor(const void* object, const void* frustum, float* position, float width, float height) {
    float s = WidescreenHudScale();
    if (s == 1.0f) return;
    double zoom = 1.0 / (2.0 * At<float>(frustum, 0x108) * tan(0.5 * At<float>(frustum, 0x104)));
    if (zoom > 1.001 || zoom < 0.999) {
        // The cursor stays where the layout has it (zoomed about the middle like everything the hit test sees): moved
        // to an edge it would jump away from the point the windows are asked about.
        if (!Under(object, &g_cursor, 1)) GuiAnchor(zoom, position, width, height);
        return;
    }
    // The HUD's parts are drawn with the HUD by the game camera (no zoom; their glyphs keep their pixel size): put
    // where the larger HUD has their place, by their edge.
    if (g_partCount && Under(object, g_parts, g_partCount)) HudZoom(s, position, width, height);
}

void HudToLayout(float scale, float* x, float* y, float width, float height) {
    *x += Edge(*x, width, 640.0f) * (scale - 1.0f);  // (width, height: the HUD's smaller screen; the real one is s times)
    *y += Edge(*y, height, 480.0f) * (scale - 1.0f);
}

void WidescreenHudToLayout(float* x, float* y, float width, float height) {
    if (float s = WidescreenHudScale(); s != 1.0f) HudToLayout(s, x, y, width, height);
}


void WidescreenTracePlace(const void* object, const float* position, float width, float height, const void* frustum) {
    if (!(TraceFlags() & 2)) return;
    static const void* seen[512];
    static int count;
    for (int i = 0; i < count; ++i)
        if (seen[i] == object) return;
    if (count == 512) return;
    seen[count++] = object;
    double zoom = 1.0 / (2.0 * At<float>(frustum, 0x108) * tan(0.5 * At<float>(frustum, 0x104)));
    const void* up[6] = {};
    const void* parent = object;
    for (int i = 0; i < 6 && parent; ++i) up[i] = parent = CallVirtual<void*>(const_cast<void*>(parent), 7);
    Log("widescreen: place %p vtable %08x at %.1f %.1f %.1f of %.0fx%.0f zoom %.3f up %p %p %p %p %p %p", object,
        At<uint32_t>(object, 0), position[0], position[1], position[2], width, height, zoom, up[0], up[1], up[2], up[3],
        up[4], up[5]);
}

void WidescreenTraceCursor(const float* cursor, uint32_t result) {
    if (!(TraceFlags() & 4)) return;
    static uint32_t last = 0xffffffffu, lines;
    static float at[2];
    if (result == last && fabsf(cursor[0] - at[0]) + fabsf(cursor[1] - at[1]) < 20.0f) return;
    if (++lines > 400) return;
    last = result, at[0] = cursor[0], at[1] = cursor[1];
    Log("widescreen: cursor %.1f %.1f hit %08x", cursor[0], cursor[1], result);
}

void WidescreenTraceCamera(const uint8_t* camera, int32_t width, int32_t height, float aspect) {
    if (!(TraceFlags() & 1)) return;
    struct Seen {
        const uint8_t* camera;
        uint32_t hash;
    };
    static Seen seen[64];
    static int count;
    uint32_t hash = 2166136261u;
    auto mix = [&](uint32_t v) { hash = (hash ^ v) * 16777619u; };
    for (uint32_t off : {0x2cu, 0x44u, 0x58u, 0x16cu, 0x170u, 0x174u, 0x178u, 0x17cu}) mix(At<uint32_t>(camera, off));
    mix(static_cast<uint32_t>(width)), mix(static_cast<uint32_t>(height));
    int i = 0;
    while (i < count && seen[i].camera != camera) ++i;
    if (i < count && seen[i].hash == hash) return;
    if (i == count && count < 64) ++count;
    if (i < 64) seen[i] = {camera, hash};
    Log("widescreen: camera %p vtable %08x kind %d flags %08x prio %d fov %.4f zoom %.4f area %.4f %.4f %.4f %.4f "
        "rect %dx%d V %.4f near %.2f far %.1f",
        camera, At<uint32_t>(camera, 0), At<int32_t>(camera, 0x2c), At<uint32_t>(camera, 0x44), At<int32_t>(camera, 0x48),
        At<float>(camera, 0x58), At<float>(camera, 0x17c), At<float>(camera, 0x16c), At<float>(camera, 0x170),
        At<float>(camera, 0x174), At<float>(camera, 0x178), width, height, aspect, At<float>(camera, 0x60),
        At<float>(camera, 0x64));
}
