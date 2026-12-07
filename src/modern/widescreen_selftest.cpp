// Widescreen (widescreen.cpp): the Hor+ field of view through the D3D renderer's projection (0x5e6340) for screens of
// every common aspect, letterboxed cameras, and the camera / frustum wiring (vf97, Frustum::FromCamera 0x623720).
#include "modern/widescreen.h"
#include "engine/drawing/_wintel/renderd3d/d3d8api.h"
#include "patcher.h"
#include "selftest.h"
#include "testing/fakeobject.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace widescreentest {
float g_v;
float __fastcall Aspect(void*, void*) { return g_v; }  // the renderer's vf57
float g_zoom;
float __fastcall Zoom(void*, void*) { return g_zoom; }  // camera vf88
float g_area[4];
void __fastcall Area(void*, void*, float* out) { memcpy(out, g_area, sizeof(g_area)); }  // camera vf86
uint32_t Bits(float v) {
    uint32_t b;
    memcpy(&b, &v, 4);
    return b;
}
float Float(uint32_t b) {
    float v;
    memcpy(&v, &b, 4);
    return v;
}
bool Near(float a, float b) { return fabsf(a - b) <= 2e-5f * fabsf(b); }

// The projection 0x5e6340 of a camera (fov, zoom) over the whole width x height target, the renderer's vf57 = v.
D3DMATRIX Projection(FakeObject& renderer, float fov, float zoom, int32_t width, int32_t height, float v) {
    alignas(4) uint8_t frustum[0x140] = {};
    auto field = [&](uint32_t offset) -> float& { return *reinterpret_cast<float*>(frustum + offset); };
    field(0xfc) = 10.0f, field(0x100) = 30000.0f, field(0x104) = fov, field(0x124) = zoom;
    renderer.returns[53] = static_cast<uint32_t>(width);
    renderer.returns[54] = static_cast<uint32_t>(height);
    g_v = v;
    const int32_t rect[4] = {0, 0, width, height};
    D3DMATRIX m;
    OrigFn<void(__thiscall*)(void*, D3DMATRIX*, const uint8_t*, const int32_t*, uint32_t)>(0x5e6340)(renderer.Object(), &m, frustum, rect, 0);
    return m;
}
}  // namespace widescreentest

SELFTEST_LATE(Widescreen_hor_plus_projection) {
    using namespace widescreentest;
    static FakeObject renderer{{{53, 0}, {54, 0}}, 0x100};
    renderer.Reset();
    renderer.Override(57, reinterpret_cast<const void*>(&Aspect));
    int checks = 0;
    auto fail = [&](const char* what, int width, int height, float got, float want) {
        snprintf(failure, failureSize, "%s at %dx%d: %.7g, want %.7g", what, width, height, got, want);
        return false;
    };
    const float kFovs[] = {1.1764f, 0.7854f, 0.2f, 1.9f};  // (67.4 degrees: the game's default; the scope's narrow ones)
    // 4:3 sizes: the field of view untouched, bit for bit (and the original's full-screen vf57 is 1 there too).
    for (float fov : kFovs)
        for (auto& s : {std::pair<int, int>{640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1600, 1200}}) {
            HorPlusView v = HorPlus(fov, 1.0f, 1.0f, static_cast<float>(s.first), static_cast<float>(s.second), 1.0f);
            if (Bits(v.fov) != Bits(fov) || Bits(v.lod) != Bits(fov) || v.zoom != 1.0f) return fail("4:3 fov", s.first, s.second, v.fov, fov);
            ++checks;
        }
    // Wider screens: the vertical scale (m22) that of 4:3, square pixels (m11 / m22 = height / width); 5:4 keeps 4:3's
    // horizontal scale instead. Original (vf57 = width / height x 3/4): m11 always m22 x 3/4 - stretched.
    const std::pair<int, int> kScreens[] = {{1280, 720}, {1920, 1080}, {3840, 2160}, {1280, 800}, {1680, 1050},
                                            {2560, 1080}, {3440, 1440}, {5120, 1440}, {1280, 1024}};
    for (float fov : kFovs) {
        D3DMATRIX base = Projection(renderer, fov, 1.0f, 1024, 768, 1.0f);
        for (auto& s : kScreens) {
            float w = static_cast<float>(s.first), h = static_cast<float>(s.second);
            HorPlusView v = HorPlus(fov, 1.0f, 1.0f, w, h, 1.0f);
            D3DMATRIX m = Projection(renderer, v.fov, v.zoom, s.first, s.second, 1.0f);
            if (Bits(v.lod) != Bits(fov)) return fail("lod fov", s.first, s.second, v.lod, fov);
            if (w * 3 > h * 4 && !Near(m._22, base._22)) return fail("vertical scale", s.first, s.second, m._22, base._22);
            if (w * 3 < h * 4 && !Near(m._11, base._11)) return fail("5:4 horizontal scale", s.first, s.second, m._11, base._11);
            if (!Near(m._11 * w, m._22 * h)) return fail("square pixels", s.first, s.second, m._11 * w / h, m._22);
            D3DMATRIX original = Projection(renderer, fov, 1.0f, s.first, s.second, w / h * 0.75f);
            if (!Near(original._11, base._11) || !Near(original._22, base._22)) return fail("original 4:3 frustum", s.first, s.second, original._22, base._22);
            checks += 4;
        }
    }
    // FovScale: both scales over the tangent's factor, at 4:3 and 16:9.
    for (float scale : {0.9f, 1.25f}) {
        D3DMATRIX base = Projection(renderer, 1.1764f, 1.0f, 1024, 768, 1.0f);
        HorPlusView v = HorPlus(1.1764f, 1.0f, 1.0f, 1920.0f, 1080.0f, scale);
        D3DMATRIX m = Projection(renderer, v.fov, v.zoom, 1920, 1080, 1.0f);
        if (!Near(m._22 * scale, base._22)) return fail("FovScale vertical", 1920, 1080, m._22 * scale, base._22);
        if (!Near(tanf(0.5f * v.lod), tanf(0.5f * 1.1764f) * scale)) return fail("FovScale lod", 1920, 1080, v.lod, scale);
        checks += 2;
    }

    // Letterbox (bars 0.125 at 4:3: a 16:9 band): the band's vertical scale as at 4:3 and square pixels; bars down to
    // none at 16:9, Hor+ in the band beyond.
    int old = WidescreenExchangeHorPlus(1);
    bool ok = true;
    for (float fov : kFovs) {
        D3DMATRIX band = Projection(renderer, fov, 0.75f, 1024, 768, 1.0f);
        float bar = -1.0f;
        if (WidescreenLetterbox(0.125f, 1024, 768, &bar)) ok = fail("letterbox at 4:3", 1024, 768, bar, -1.0f);
        for (auto& s : kScreens) {
            if (!ok) break;
            float w = static_cast<float>(s.first), h = static_cast<float>(s.second);
            if (!WidescreenLetterbox(0.125f, s.first, s.second, &bar)) {
                ok = fail("letterbox off", s.first, s.second, 0.0f, 1.0f);
                break;
            }
            float shown = 1.0f - 2.0f * bar, want = w / h >= 16.0f / 9.0f ? 0.0f : 0.5f * (1.0f - w / h * 9.0f / 16.0f);
            if (fabsf(bar - want) > 1e-6f) ok = fail("bar", s.first, s.second, bar, want);
            HorPlusView v = HorPlus(fov, 0.75f, shown, w, h, 1.0f);
            D3DMATRIX m = Projection(renderer, v.fov, v.zoom, s.first, s.second, 1.0f);
            if (ok && w * 3 > h * 4 && !Near(m._22, band._22)) ok = fail("band vertical scale", s.first, s.second, m._22, band._22);
            if (ok && !Near(m._11 * w, m._22 * h * shown)) ok = fail("band square pixels", s.first, s.second, m._11, m._22);
            checks += 3;
        }
        if (!ok) break;
    }

    // The wiring: vf97 gets the widened field of view and the area's zoom, the camera keeps its own; the frustum takes
    // the widened one, the level of detail (TraverseRooms) the tangent before the widening.
    // (FromCamera's hook is in only with FovMode / HudScale - MinHook's jump at its start: else the vf97 part alone)
    static FakeObject camera{{{16, 2}, {97, 6}}, 0x400};
    const bool fromCameraHooked = *reinterpret_cast<const uint8_t*>(0x623720) == 0xe9;
    if (ok) {
        camera.Reset();
        camera.Override(86, reinterpret_cast<const void*>(&Area));
        camera.Override(88, reinterpret_cast<const void*>(&Zoom));
        auto field = [&](uint32_t offset) -> float& { return *reinterpret_cast<float*>(static_cast<uint8_t*>(camera.Object()) + offset); };
        field(0x58) = 1.1764f, field(0x60) = 1.0f, field(0x64) = 30000.0f;
        const float area[4] = {0.0f, 0.05f, 1.0f, 0.9f};  // (16:10 letterbox)
        memcpy(&field(0x16c), area, sizeof(area));
        field(0x17c) = 0.75f;
        WidescreenSetView(static_cast<uint8_t*>(camera.Object()), Bits(1.0f), Bits(30000.0f), 1280, 800, 1.0f);
        HorPlusView want = HorPlus(1.1764f, 0.75f, 0.9f, 1280.0f, 800.0f, WidescreenFovScale());
        if (camera.calls.size() != 7 || camera.calls[0] != 0xca11 + 97 || camera.calls[1] != Bits(want.fov) || camera.calls[4] != 1280 ||
            camera.calls[5] != 800 || field(0x58) != 1.1764f || field(0x17c) != 0.75f)
            ok = fail("vf97 wiring", 1280, 800, camera.calls.size() > 1 ? Float(camera.calls[1]) : 0.0f, want.fov);
        checks += 1;
    }
    if (ok && fromCameraHooked) {
        // FromCamera after vf97 (which the stand-in did not run: its rectangle set by hand) at 21:9, full screen.
        auto field = [&](uint32_t offset) -> float& { return *reinterpret_cast<float*>(static_cast<uint8_t*>(camera.Object()) + offset); };
        field(0x4c) = 3440.0f, field(0x50) = 1440.0f;
        g_area[0] = g_area[1] = 0.0f, g_area[2] = g_area[3] = 1.0f;
        g_zoom = 1.0f;
        alignas(4) uint8_t frustum[0x140] = {};
        OrigFn<void(__thiscall*)(void*, void*)>(0x623720)(frustum, camera.Object());
        HorPlusView want = HorPlus(1.1764f, 1.0f, 1.0f, 3440.0f, 1440.0f, WidescreenFovScale());
        float got = *reinterpret_cast<float*>(frustum + 0x104);
        if (ok && Bits(got) != Bits(want.fov)) ok = fail("frustum fov", 3440, 1440, got, want.fov);
        *reinterpret_cast<float*>(frustum + 0x110) = 3440.0f / 1440.0f;  // (vf97's +0x3c with vf57 = 1)
        double lod = WidescreenLodTangent(frustum, tan(0.5 * got));
        if (ok && fabs(lod / tan(0.5 * want.lod) - 1.0) > 1e-5) ok = fail("lod tangent", 3440, 1440, static_cast<float>(lod), tanf(0.5f * want.lod));
        checks += 2;
    }
    WidescreenExchangeHorPlus(old);

    // HudScale's anchoring at 3440x1440 zoomed 3x about the middle: a point keeps its place by its edge outside the
    // centred 640 x 480 block, by the middle inside it (zoomed there: middle + 3 (p - middle)).
    struct AnchorCase { float x, y, wantX, wantY; };
    const AnchorCase kAnchors[] = {{22.0f, 1390.0f, 66.0f, 1290.0f},      // bottom left: 3 x 22 from the left, 3 x 50 up
                                   {3398.0f, 30.0f, 3314.0f, 90.0f},      // top right
                                   {1720.0f, 720.0f, 1720.0f, 720.0f},    // the middle stays
                                   {1500.0f, 600.0f, 1060.0f, 360.0f}};   // inside the block: zoomed about the middle
    for (const AnchorCase& a : kAnchors) {
        if (!ok) break;
        float p[2] = {a.x, a.y};
        GuiAnchor(3.0, p, 3440.0f, 1440.0f);
        float shown[2] = {1720.0f + 3.0f * (p[0] - 1720.0f), 720.0f + 3.0f * (p[1] - 720.0f)};
        if (fabsf(shown[0] - a.wantX) > 0.01f || fabsf(shown[1] - a.wantY) > 0.01f) ok = fail("anchor", static_cast<int>(a.x), static_cast<int>(a.y), shown[0], a.wantX);
        ++checks;
    }
    // The HUD at 3440x1440 with s = 1.875 (its own layout 1834.67 x 768): its action display point (189, 765) as a real
    // layout point (189, 1437) and that placed larger by its edge (HudZoom) lands where the HUD shows the point:
    // s x (189, 765). A right / top one and a middle one likewise.
    struct HudCase { float x, y; };
    const HudCase kHud[] = {{189.0f, 765.0f}, {1792.0f, 30.0f}, {917.0f, 384.0f}, {600.0f, 700.0f}};
    const float hudScale = 1.875f, hudWidth = 3440.0f / 1.875f, hudHeight = 768.0f;
    for (const HudCase& h : kHud) {
        if (!ok) break;
        float x = h.x, y = h.y;
        HudToLayout(hudScale, &x, &y, hudWidth, hudHeight);
        float p[2] = {x, y};
        HudZoom(hudScale, p, 3440.0f, 1440.0f);
        if (fabsf(p[0] - h.x * hudScale) > 0.05f || fabsf(p[1] - h.y * hudScale) > 0.05f)
            ok = fail("HUD part", static_cast<int>(h.x), static_cast<int>(h.y), p[0], h.x * hudScale);
        ++checks;
    }
    // ZWINOBJ::Place's step with HudScale 1.875 at 3440x1440 (WidescreenGuiAnchor): a menu object outside the block in
    // the zoomed 2D camera moves to keep its edge, the cursor (and an object under it) does not - the windows' hit test
    // asks about its layout point (the user's mouse could not reach the menu); a HUD part (under the WeaponAmmo geom)
    // drawn by the unzoomed game camera goes where the larger HUD has its place, by its edge; an object of another
    // unzoomed camera is left alone.
    if (ok) {
        static FakeObject cursorGeom{{{7, 0}}, 0x40}, underCursor{{{7, 0}}, 0x40}, partGeom{{{7, 0}}, 0x40},
            partText{{{7, 0}}, 0x40}, menuText{{{7, 0}}, 0x40};
        for (FakeObject* f : {&cursorGeom, &underCursor, &partGeom, &partText, &menuText}) f->Reset();
        underCursor.returns[7] = reinterpret_cast<uint32_t>(cursorGeom.Object());
        partText.returns[7] = reinterpret_cast<uint32_t>(partGeom.Object());
        alignas(4) uint8_t zoomed[0x140] = {}, plain[0x140] = {};
        auto frustumOf = [](uint8_t* f, float zoom) {
            *reinterpret_cast<float*>(f + 0x104) = 2.0f * atanf(tanf(0.5f * 0.7854f) / zoom);  // (the projection's)
            *reinterpret_cast<float*>(f + 0x108) = 0.5f / tanf(0.5f * 0.7854f);              // (the conversions')
        };
        frustumOf(zoomed, 1.875f), frustumOf(plain, 1.0f);
        float oldScale = WidescreenExchangeHudScale(1.875f);
        WidescreenCursorObject(cursorGeom.Object());
        void* const parts[] = {partGeom.Object()};
        WidescreenHudParts(parts, 1);
        auto place = [&](FakeObject& o, uint8_t* frustum, float x, float y, float wantX, float wantY, const char* what) {
            float p[2] = {x, y};
            WidescreenGuiAnchor(o.Object(), frustum, p, 3440.0f, 1440.0f);
            if (ok && (fabsf(p[0] - wantX) > 0.05f || fabsf(p[1] - wantY) > 0.05f))
                ok = fail(what, static_cast<int>(x), static_cast<int>(y), p[0], wantX);
            ++checks;
        };
        float menu[2] = {22.0f, 1390.0f};
        GuiAnchor(1.875, menu, 3440.0f, 1440.0f);
        place(menuText, zoomed, 22.0f, 1390.0f, menu[0], menu[1], "menu object anchored");
        place(cursorGeom, zoomed, 900.0f, 400.0f, 900.0f, 400.0f, "cursor not anchored");
        place(underCursor, zoomed, 905.0f, 404.0f, 905.0f, 404.0f, "cursor sprite not anchored");
        place(partText, plain, 3374.0f, 1403.0f, 3440.0f + 1.875f * (3374.0f - 3440.0f), 1440.0f + 1.875f * (1403.0f - 1440.0f),
              "HUD part where the larger HUD has it");
        place(menuText, plain, 3374.0f, 1403.0f, 3374.0f, 1403.0f, "other unzoomed object");
        WidescreenHudParts(nullptr, 0);
        WidescreenCursorObject(nullptr);
        WidescreenExchangeHudScale(oldScale);
    }
    // A menu list's own 2D camera (the load menu's at 3440x1440: area x 0.4241, y 0.4139, w 0.1599, h 0.1174) under
    // HudScale 1.875: its viewport 1.875 times as large about the middle; the whole screen, a 3D camera, an area the
    // larger one would push past the edge and no HudScale keep theirs.
    if (ok) {
        alignas(4) uint8_t camera[0x180] = {};
        auto set = [&](uint32_t flags, float fov, float x, float y, float w, float h) {
            memcpy(camera + 0x44, &flags, 4), memcpy(camera + 0x58, &fov, 4);
            const float area[4] = {x, y, w, h};
            memcpy(camera + 0x16c, area, sizeof(area));
        };
        float oldScale = WidescreenExchangeHudScale(1.875f), area[4];
        set(0x298020, 0.785398185f, 0.4241f, 0.4139f, 0.1599f, 0.1174f);
        bool zoomed = WidescreenZoomArea(camera, area);
        const float want[4] = {0.5f - 0.0759f * 1.875f, 0.5f - 0.0861f * 1.875f, 0.1599f * 1.875f, 0.1174f * 1.875f};
        for (int i = 0; i < 4 && ok; ++i)
            if (!zoomed || fabsf(area[i] - want[i]) > 1e-5f) ok = fail("list viewport", i, zoomed, area[i], want[i]);
        set(0x298020, 0.785398185f, 0.0f, 0.0f, 1.0f, 1.0f);
        if (ok && WidescreenZoomArea(camera, area)) ok = fail("whole screen kept", 0, 0, 1.0f, 0.0f);
        set(0xc00020, 1.1764f, 0.4241f, 0.4139f, 0.1599f, 0.1174f);
        if (ok && WidescreenZoomArea(camera, area)) ok = fail("3D camera kept", 0, 0, 1.0f, 0.0f);
        set(0x298020, 0.785398185f, 0.1f, 0.1f, 0.8f, 0.8f);
        if (ok && WidescreenZoomArea(camera, area)) ok = fail("past the edge kept", 0, 0, 1.0f, 0.0f);
        WidescreenExchangeHudScale(1.0f);
        set(0x298020, 0.785398185f, 0.4241f, 0.4139f, 0.1599f, 0.1174f);
        if (ok && WidescreenZoomArea(camera, area)) ok = fail("no HudScale kept", 0, 0, 1.0f, 0.0f);
        WidescreenExchangeHudScale(oldScale);
        checks += 5;
    }
    if (!ok) return false;
    snprintf(failure, failureSize, "%d checks (4:3 untouched, Hor+ vertical scale and square pixels at %d sizes, FovScale, "
             "letterbox bands, vf97%s wiring, HudScale anchors, HUD parts, cursor and part placement, list viewports)", checks,
             static_cast<int>(sizeof(kScreens) / sizeof(kScreens[0])), fromCameraHooked ? " / frustum" : " (no FromCamera hook)");
    return true;
}
