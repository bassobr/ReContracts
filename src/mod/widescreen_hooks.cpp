// Widescreen and HUD scaling (#8-#22 of docs/HOOK_INVENTORY.md) on the original functions: entry hooks where the
// change sits at a function's start or end; in the middle of a function the one call or the few instructions there
// redirected to a small function, the original's code around them unchanged. Installed only with FovMode=auto or
// HudScale set; the widescreen functions keep the game's values for whatever is off.
#include "log.h"
#include "mod/hooks.h"
#include "modern/modern.h"
#include "modern/widescreen.h"
#include "patcher.h"
#include <cmath>
#include <cstring>

namespace {
template <typename T> T& Field(void* object, int32_t offset) { return *reinterpret_cast<T*>(static_cast<uint8_t*>(object) + offset); }
uint8_t* Sys() { return *reinterpret_cast<uint8_t**>(0x793ddc); }

// A 6-byte `call dword ptr [reg + disp32]` (FF modrm disp32) made a direct call (`call rel32`, nop) to `to`.
void RedirectCall(uint32_t at, uint8_t modrm, uint32_t slot, const void* to, const char* name) {
    uint8_t expected[6] = {0xff, modrm}, bytes[6] = {0xe8, 0, 0, 0, 0, 0x90};
    memcpy(expected + 2, &slot, 4);
    int32_t relative = static_cast<int32_t>(reinterpret_cast<uint32_t>(to) - (at + 5));
    memcpy(bytes + 1, &relative, 4);
    PatchBytes(at, expected, bytes, 6, name);
}
// A `call rel32` to `from` made one to `to`.
void Retarget(uint32_t at, uint32_t from, const void* to, const char* name) {
    uint8_t expected[5] = {0xe8}, bytes[5] = {0xe8};
    int32_t old = static_cast<int32_t>(from - (at + 5)), relative = static_cast<int32_t>(reinterpret_cast<uint32_t>(to) - (at + 5));
    memcpy(expected + 1, &old, 4), memcpy(bytes + 1, &relative, 4);
    PatchBytes(at, expected, bytes, 5, name);
}

// #8 ZRenderWintel::AspectRatio 0x6ce7d0 (vf57): Hor+ has square pixels.
float(__thiscall* g_aspectRatio)(void*);
float __fastcall AspectRatio(void* renderer) { return WidescreenHorPlus() ? 1.0f : g_aspectRatio(renderer); }

// #10 ZViewBase::CameraVisibility 0x6bfde0: its call of the camera's vf97 (at 0x6bfe42) with the Hor+ view.
void __fastcall SetView(uint8_t* camera, void*, uint32_t, uint32_t nearBits, uint32_t farBits, int32_t width, int32_t height, float aspect) {
    WidescreenTraceCamera(camera, width, height, aspect);
    WidescreenSetView(camera, nearBits, farBits, width, height, aspect);
}
}  // namespace

// #11 ZViewBase::TraverseRooms 0x6c01c0 loads half its frustum's field of view (`fld [edx + 0x104]`, `fmul 0.5`) for
// the level-of-detail tangent (fptan, inline): the thunk leaves the half angle of the level-of-detail view there.
extern "C" float __cdecl LodHalfAngle(const uint8_t* frustum) {
    float half = Field<float>(const_cast<uint8_t*>(frustum), 0x104) * 0.5f;  // (exact, as the x87's)
    if (!WidescreenHorPlus()) return half;
    return static_cast<float>(atan(WidescreenLodTangent(frustum, tan(static_cast<double>(half)))));
}
__declspec(naked) void LodHalfAngleThunk() {  // edx: the frustum; every register kept, the result on the x87 stack
    __asm {
        push eax
        push ecx
        push edx
        push edx
        call LodHalfAngle
        add esp, 4
        pop edx
        pop ecx
        pop eax
        ret
    }
}

// #15 / #16 ZFRAME::Build 0x4bb510 / ZCUSTOMFRAME::BuildCustom 0x4bbc30 cut their width with _ftol 0x5fc610: the width
// a frame across the screen keeps with HudScale.
extern "C" int32_t __cdecl FrameWidthOf(int32_t width) { return WidescreenFrameWidth(width); }
__declspec(naked) void FrameWidthFtol() {
    __asm {
        mov eax, 0x5fc610
        call eax
        push ecx
        push edx
        push eax
        call FrameWidthOf
        add esp, 4
        pop edx
        pop ecx
        ret
    }
}

// #21 ZWINGROUP_ItemCircle::Turn 0x56a970 tilts the item ring by the screen height (`mov eax, [0x793ddc]`,
// `mov ecx, [eax + 0x75]` at 0x56a986): the zoomed screen's height with HudScale; eax / ecx as those two leave them.
extern "C" int32_t __cdecl RingHeightOf(int32_t height) { return WidescreenLayoutSize(height); }
__declspec(naked) void RingHeightThunk() {
    __asm {
        push edx
        mov eax, 0x793ddc
        mov eax, dword ptr [eax]
        push dword ptr [eax + 0x75]
        call RingHeightOf
        add esp, 4
        mov ecx, eax
        mov eax, 0x793ddc
        mov eax, dword ptr [eax]
        pop edx
        ret
    }
}

namespace {
// #41 ZViewDraw::SetViewportFor 0x6bb180 (the viewport for a camera's area, renderer vf73 on the view's rectangle
// +0x2007d; the fractions in 0x7d05f4 returned): HudScale's 2D cameras that draw into part of the screen (the load
// menu's list) set again to that part as large as the zoomed menu has it (WidescreenZoomArea).
float*(__thiscall* g_setViewportFor)(void*, uint8_t*);
float* __fastcall SetViewportFor(uint8_t* view, void*, uint8_t* camera) {
    float* fractions = g_setViewportFor(view, camera);
    float area[4];
    if (!(Field<uint32_t>(camera, 0x44) & 0x800000) && WidescreenZoomArea(camera, area)) {
        const int32_t* rect = &Field<int32_t>(view, 0x2007d);
        float width = static_cast<float>(rect[2] - rect[0]), height = static_cast<float>(rect[3] - rect[1]);
        CallVirtual<void>(Field<void*>(view, 0x2006d), 73, rect[0] + width * area[0], rect[1] + height * area[1],
                          width * area[2], height * area[3]);
        memcpy(fractions, area, sizeof(area));
    }
    return fractions;
}

// #12 Frustum::FromCamera 0x623720: the Hor+ field of view and the 2D cameras' HudScale zoom on the result.
void*(__thiscall* g_fromCamera)(void*, void*);
void* __fastcall FromCamera(uint8_t* frustum, void*, uint8_t* camera) {
    void* result = g_fromCamera(frustum, camera);
    WidescreenFrustum(frustum, camera);
    return result;
}

// #13 ZCAMERA::Load 0x436cd0: a letterboxed camera's area (vf85, at 0x436e71 for mode 1 and 0x436f0b for mode 2) with
// the bars of its 4:3 band on the wide screen, and its +0x17c (the 4:3 picture height) for vf97.
float OneLessTwice(float bar) { return 1.0f - (bar + bar); }
void Letterboxed(uint8_t* camera, float* area, float bar43) {
    float shown;
    bool horPlus = WidescreenLetterbox(bar43, Field<int32_t>(Sys(), 0x71), Field<int32_t>(Sys(), 0x75), &shown);
    if (horPlus) area[1] = shown, area[3] = OneLessTwice(shown);
    CallVirtual<void>(camera, 85, area);
    if (horPlus) Field<float>(camera, 0x17c) = OneLessTwice(bar43);
}
void __fastcall LetterboxMode1(uint8_t* camera, void*, float* area) { Letterboxed(camera, area, 0.125f); }
void __fastcall LetterboxMode2(uint8_t* camera, void*, float* area) { Letterboxed(camera, area, area[1]); }

// #17 ZOnScreenDisplay::Init 0x5878c0: the HUD laid out on a screen HudScale times smaller (the rest of Init does not
// read +0xc50 / +0xc54 / +0xc90), its parts handed over.
void(__thiscall* g_osdInit)(void*);
uint8_t* g_osd;
void __fastcall OsdInit(uint8_t* osd) {
    g_osdInit(osd);
    g_osd = osd;
    if (float scale = WidescreenHudScale(); scale != 1.0f) {
        float margin = Field<float>(osd, 0xc54) - Field<float>(osd, 0xc90);  // (the bottom row's, from the constructor)
        Field<float>(osd, 0xc50) /= scale, Field<float>(osd, 0xc54) /= scale;
        Field<float>(osd, 0xc90) = Field<float>(osd, 0xc54) - margin;
    }
    auto geomOf = [](void* rout) { return rout ? Field<void*>(rout, 4) : nullptr; };
    void* const parts[] = {geomOf(Field<void*>(osd, 0xc8c)), geomOf(Field<void*>(osd, 0xca3)), geomOf(Field<void*>(osd, 0xce5)),
                           Field<void*>(osd, 0xcf9), Field<void*>(osd, 0xd0d)};
    WidescreenHudParts(parts, 5);
}

// #18 ZOnScreenDisplay::Layout 0x5888c0: the action display's place (its vf66 at 0x588bfa) in the real layout.
void __fastcall PlaceActionDisplay(void* part, void*, float x, float y) {
    if (g_osd) WidescreenHudToLayout(&x, &y, Field<float>(g_osd, 0xc50), Field<float>(g_osd, 0xc54));
    CallVirtual<void>(part, 66, x, y);
}

// #19 ZWINDOWS::SetCursor 0x4b7970: the cursor kept in the part of the layout the zoomed screen shows (inside the
// original's 0 .. screen, so its own clamping changes nothing), its object never anchored.
uint32_t(__thiscall* g_setCursor)(void*, const float*);
uint32_t __fastcall SetCursor(uint8_t* windows, void*, const float* at) {
    float width = static_cast<float>(Field<int32_t>(Sys(), 0x71)), height = static_cast<float>(Field<int32_t>(Sys(), 0x75));
    float low[2] = {0.0f, 0.0f};
    WidescreenCursorRange(low, &width, &height);
    float cursor[2] = {at[0], at[1]};
    if (cursor[0] > width) cursor[0] = width;
    if (cursor[1] > height) cursor[1] = height;
    if (cursor[0] < low[0]) cursor[0] = low[0];
    if (cursor[1] < low[1]) cursor[1] = low[1];
    WidescreenCursorObject(OrigFn<uint8_t*(__thiscall*)(void*, uint32_t)>(0x4299a0)(Field<uint8_t*>(Sys(), 0xa5), Field<uint32_t>(windows, 0x58)));
    uint32_t result = g_setCursor(windows, cursor);
    float shown[2] = {Field<float>(windows, 0x5c), Field<float>(windows, 0x60)};
    WidescreenTraceCursor(shown, result);
    return result;
}

// #20 ZWINGROUP_ActionDisplay::Update 0x54f060: its lines' heights (+0x26a8 + 0xc i, written in both of its branches
// and not read again there) moved by the nudge that keeps the text centred in the larger ACTION bar.
void(__thiscall* g_actionUpdate)(void*);
void __fastcall ActionDisplayUpdate(uint8_t* display) {
    bool writes = !Field<uint8_t>(display, 0x2702) || !Field<uint8_t>(display, 0x2704);
    g_actionUpdate(display);
    const float nudge = (WidescreenHudScale() - 1.0f) * 5.0f;
    if (!writes || nudge == 0.0f) return;
    uint32_t n = Field<uint32_t>(display, 0x2684) < Field<uint32_t>(display, 0x26f8) ? Field<uint32_t>(display, 0x2684) : Field<uint32_t>(display, 0x26f8);
    for (uint32_t i = 0; i < n; ++i) Field<float>(display, 0x26a8 + 0xc * static_cast<int32_t>(i)) += nudge;
}

// #22 ZWINOBJ::Place 0x4b4660 (2D objects' vf77): the object's position moved by its edge anchor before the original
// places it (it copies the position first; its area is draw vf0 / vf1 x the frustum's area 0x623c70, as computed here).
uint32_t(__thiscall* g_place)(void*, void*, void*, const float*, const float*, float*, float*, float*);
uint32_t __fastcall Place(uint8_t* object, void*, void* draw, void* frustum, const float* rotation, const float* position, float* placed,
                          float* scale, float* rotationOut) {
    if (WidescreenHudScale() == 1.0f) return g_place(object, draw, frustum, rotation, position, placed, scale, rotationOut);
    float area[4];
    OrigFn<void(__thiscall*)(void*, float*)>(0x623c70)(frustum, area);
    float width = static_cast<float>(CallVirtual<int32_t>(draw, 0)) * area[2];
    float height = static_cast<float>(CallVirtual<int32_t>(draw, 1)) * area[3];
    float moved[3] = {position[0], position[1], position[2]};
    WidescreenGuiAnchor(object, frustum, moved, width, height);
    return g_place(object, draw, frustum, rotation, moved, placed, scale, rotationOut);
}
}  // namespace

void AddWidescreenHooks() {
    char hud[16];
    ModernSettingText("HudScale", hud, sizeof(hud));
    const bool horPlus = WidescreenHorPlus(), hudScale = *hud && strcmp(hud, "100") != 0;
    if (!horPlus && !hudScale) return;
    AddHook(0x623720, &FromCamera, &g_fromCamera, "Frustum::FromCamera");
    if (horPlus) {
        AddHook(0x6ce7d0, &AspectRatio, &g_aspectRatio, "ZRenderWintel::AspectRatio");
        const uint8_t below[2] = {0x72, 0x09}, never[2] = {0xeb, 0x09};  // (ZRenderD3D::Init: aspect >= 3:1 -> wide mode)
        PatchBytes(0x5e3feb, below, never, 2, "FovMode (not the game's three-screen mode)");
        RedirectCall(0x6bfe42, 0x93, 0x184, reinterpret_cast<const void*>(&SetView), "FovMode (camera vf97)");
        const uint8_t load[13] = {0xd9, 0x82, 0x04, 0x01, 0x00, 0x00, 0x53, 0xd8, 0x0d, 0xac, 0xe7, 0x70, 0x00};
        uint8_t lod[13] = {0x53, 0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};  // push ebx; call; nops
        int32_t relative = static_cast<int32_t>(reinterpret_cast<uint32_t>(&LodHalfAngleThunk) - (0x6c01d2 + 5));
        memcpy(lod + 2, &relative, 4);
        PatchBytes(0x6c01d1, load, lod, 13, "FovMode (level-of-detail angle)");
        RedirectCall(0x436e71, 0x92, 0x154, reinterpret_cast<const void*>(&LetterboxMode1), "FovMode (letterbox, mode 1)");
        RedirectCall(0x436f0b, 0x92, 0x154, reinterpret_cast<const void*>(&LetterboxMode2), "FovMode (letterbox, mode 2)");
    }
    if (hudScale) {
        Retarget(0x4bb677, 0x5fc610, reinterpret_cast<const void*>(&FrameWidthFtol), "HudScale (ZFRAME width)");
        Retarget(0x4bbdba, 0x5fc610, reinterpret_cast<const void*>(&FrameWidthFtol), "HudScale (ZCUSTOMFRAME width)");
        AddHook(0x5878c0, &OsdInit, &g_osdInit, "ZOnScreenDisplay::Init");
        RedirectCall(0x588bfa, 0x92, 0x108, reinterpret_cast<const void*>(&PlaceActionDisplay), "HudScale (action display place)");
        AddHook(0x4b7970, &SetCursor, &g_setCursor, "ZWINDOWS::SetCursor");
        AddHook(0x54f060, &ActionDisplayUpdate, &g_actionUpdate, "ZWINGROUP_ActionDisplay::Update");
        const uint8_t height[8] = {0xa1, 0xdc, 0x3d, 0x79, 0x00, 0x8b, 0x48, 0x75};
        uint8_t ring[8] = {0xe8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
        int32_t relative = static_cast<int32_t>(reinterpret_cast<uint32_t>(&RingHeightThunk) - (0x56a986 + 5));
        memcpy(ring + 1, &relative, 4);
        PatchBytes(0x56a986, height, ring, 8, "HudScale (item ring tilt)");
        AddHook(0x4b4660, &Place, &g_place, "ZWINOBJ::Place");
        AddHook(0x6bb180, &SetViewportFor, &g_setViewportFor, "ZViewDraw::SetViewportFor");
    }
}
