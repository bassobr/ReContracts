// Graphics beyond the game's menu (#23-#30 of docs/HOOK_INVENTORY.md): the original functions stay; only the
// constants they use are changed - an immediate, the address of a float constant, the far plane on its way to the view,
// the LOD table - and only for a key ReContracts.ini sets. Each change is the same arithmetic the decompilation-based
// build did inside those functions. The texture override is a hook.
#include "engine/drawing/_wintel/renderd3d/zrenderd3d.h"
#include "engine/drawing/zbitmap.h"
#include "log.h"
#include "mod/hooks.h"
#include "modern/graphics.h"
#include "modern/modern.h"
#include "modern/textures.h"
#include "patcher.h"
#include <cstring>

namespace {
float Constant(uint32_t address) { return *reinterpret_cast<const float*>(static_cast<uintptr_t>(address)); }

// #23 DrawDistanceScale: ZCAMERA_MainCameraControl::Update 0x4c18a0 hands the main view its far plane (camera +0x64
// x its +0x51, already rounded to a float on the stack) through vf76 at 0x4c1a06; that call comes here instead.
float g_farScale = 1.0f;
void __fastcall SetFarPlane(void* view, void*, float farPlane) { CallVirtual<void>(view, 76, farPlane * g_farScale); }

// #26-#28 ShadowDistanceScale: the constants the shadow functions read, scaled - 1000 (range) x s in
// WithinDetailRange 0x6b81a0 and ShadowPass 0x6b7d80 / SetProjectedLight 0x5ea350, the priority weight 0.21333 / s
// (ShadowPass), the fade 1/300 / s (SetProjectedLight).
float g_shadowRange, g_shadowWeight, g_lightFade;

void PatchOperand(uint32_t instruction, uint8_t modrm, uint32_t original, const float* replacement, const char* name) {
    uint8_t expected[6] = {0xd8, modrm}, bytes[6] = {0xd8, modrm};  // (fcomp / fsubr / fmul dword ptr [disp32])
    memcpy(expected + 2, &original, 4);
    uint32_t address = reinterpret_cast<uint32_t>(replacement);
    memcpy(bytes + 2, &address, 4);
    PatchBytes(instruction, expected, bytes, 6, name);
}

// #30 TextureOverride: D3DTextures::Register 0x5ef390 (vf4) - the record's head filled as the original fills it
// first (getters only), then a pack's file in place of the bitmap; otherwise the original, which fills it again.
void(__thiscall* g_register)(void*, ZBitmap*, RenderTexture*);
void __fastcall Register(uint8_t* textures, void*, ZBitmap* bitmap, RenderTexture* record) {
    const char* name = CallVirtual<const char*>(bitmap, 1);
    record->id = static_cast<uint16_t>(CallVirtual<uint32_t>(bitmap, 20));
    record->flags = static_cast<uint8_t>(CallVirtual<uint32_t>(bitmap, 12));
    const char* tail = name + (strlen(name) + 1 > 0x18 ? strlen(name) - 0x17 : 0);  // the end of a long name
    strncpy(record->name, tail, 0x18);
    record->name[0x17] = 0;
    record->unknown08 = 0, record->unknown04 = 3;
    int32_t width = CallVirtual<int32_t>(bitmap, 7), height = CallVirtual<int32_t>(bitmap, 8);
    record->offsetU = 1.0f / static_cast<float>(width), record->offsetV = 1.0f / static_cast<float>(height);
    record->width = static_cast<uint16_t>(width), record->height = static_cast<uint16_t>(height);
    auto* device = *reinterpret_cast<IDirect3DDevice8**>(textures + 0x22004);
    if (ApplyTextureOverride(bitmap, name, record, device)) return;
    g_register(textures, bitmap, record);
}
// D3DTextures::Clear 0x5ee8f0 (vf3: every record released - each scene load, the end): the overrides among its 0x800
// records (0x44 bytes from +4) leave the TextureOverrideBudgetMB count.
void(__thiscall* g_clearTextures)(void*);
void __fastcall ClearTextures(uint8_t* textures, void*) {
    g_clearTextures(textures);
    TextureOverridesReleased(textures + 4, textures + 4 + 0x800 * 0x44);
}

// #43 WeaponDepthFix. With the post filter's shaders (PostFilterLOD 2) the depth of field (ZPostFilterD3D::ZPass 0x5df3f0,
// mode 1) lays the blurred frame over the sharp one by a depth texture the scene was drawn into at the frame's start -
// without the first-person objects (the overlay list: weapon, arms), which come after. Where the sky is behind the
// weapon that texture says "far", so the weapon there was replaced by its blurred copy: the sky shone through the gun.
// The fix: (a) Render 0x5dcb20 pushes the depth before the overlay to 0.9999 instead of 0.95 (a screen quad with ZFUNC
// GREATER, `push 0x3f733333` with colour 0 at 0x5dcfc1 - the shader path, the trace showed - and 0x5ddbc5, the fixed
// function one, where it only keeps the overlay in front), so that afterwards it is that or more everywhere but on the
// overlay; (b) the depth of field's quad (DrawScreenQuad2 0x5dbb30, called only there) drawn at z 0.9998 with ZFUNC
// LESSEQUAL, so it leaves the overlay sharp - only in a frame that drew an overlay (its list count, ZPostFilter
// +0x1018) after the scene (+0x181c m_overlayFirst 0: the death look draws it first and into the depth texture itself).
// (Off the far plane: at exactly 1.0 the D3D8 path through DXVK left the sky dome sharp - the quads on the far plane
// are not dependable there. The depth of field's quad a step nearer than the overlay's, so that LESSEQUAL takes every
// pushed pixel whatever the rounding; the overlay itself lies far nearer than either.)
constexpr float kOverlayDepth = 0.9999f, kFieldDepth = 0.9998f;
void(__fastcall* g_quad2)(IDirect3DDevice8*, D3DCOLOR, float, float, float, float);
void __fastcall ScreenQuad2(IDirect3DDevice8* device, D3DCOLOR colour, float x, float y, float width, float height) {
    uint8_t* filter = *reinterpret_cast<uint8_t**>(0x7a1860);
    if (!filter || !*reinterpret_cast<uint32_t*>(filter + 0x1018) || filter[0x181c])
        return g_quad2(device, colour, x, y, width, height);
    auto* buffer = *reinterpret_cast<IDirect3DVertexBuffer8**>(0x7a1858);  // (the game's quad buffer 1, 4 x 36 bytes)
    struct Vertex {
        float x, y, z, rhw;
        D3DCOLOR colour;
        float u0, v0, u1, v1;
    };
    Vertex* v = nullptr;
    if (!buffer || buffer->Lock(0, 0, reinterpret_cast<BYTE**>(&v), D3DLOCK_DISCARD) < 0 || !v)
        return g_quad2(device, colour, x, y, width, height);
    float half = Constant(0x70e7ac);  // (0.5: D3D8's pixel centres)
    float left = x - half, top = y - half, right = x + width - half, bottom = y + height - half;
    v[0] = {left, top, kFieldDepth, 1.0f, colour, 0.0f, 0.0f, 0.0f, 0.0f};
    v[1] = {left, bottom, kFieldDepth, 1.0f, colour, 0.0f, 1.0f, 0.0f, 1.0f};
    v[2] = {right, top, kFieldDepth, 1.0f, colour, 1.0f, 0.0f, 1.0f, 0.0f};
    v[3] = {right, bottom, kFieldDepth, 1.0f, colour, 1.0f, 1.0f, 1.0f, 1.0f};
    buffer->Unlock();
    DWORD zEnable = 0, zWrite = 0, zFunc = 0;  // (put back as they were: the game caches ZWRITEENABLE and ZFUNC)
    device->GetRenderState(D3DRS_ZENABLE, &zEnable);
    device->GetRenderState(D3DRS_ZWRITEENABLE, &zWrite);
    device->GetRenderState(D3DRS_ZFUNC, &zFunc);
    device->SetRenderState(D3DRS_ZENABLE, 1);
    device->SetRenderState(D3DRS_ZWRITEENABLE, 0);
    device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    OrigFn<void(__fastcall*)(IDirect3DIndexBuffer8*, DWORD)>(0x5e24e0)(nullptr, 0);         // SetIndices
    OrigFn<void(__fastcall*)(DWORD, IDirect3DVertexBuffer8*, DWORD)>(0x5e24a0)(0, buffer, 36);  // SetStreamSource
    OrigFn<void(__fastcall*)(DWORD)>(0x5e2510)(0x244);                                       // SetVertexShader
    device->DrawPrimitive(D3DPT_TRIANGLESTRIP, 0, 2);
    OrigFn<void(__fastcall*)(DWORD, IDirect3DVertexBuffer8*, DWORD)>(0x5e24a0)(0, nullptr, 0);
    device->SetRenderState(D3DRS_ZENABLE, zEnable);
    device->SetRenderState(D3DRS_ZWRITEENABLE, zWrite);
    device->SetRenderState(D3DRS_ZFUNC, zFunc);
}
}  // namespace

void AddGraphicsHooks() {
    if (float scale = DrawDistanceScale(); scale != 1.0f) {
        g_farScale = scale;
        const uint8_t call[6] = {0xff, 0x90, 0x30, 0x01, 0x00, 0x00};  // call dword ptr [eax + 0x130]
        uint8_t direct[6] = {0xe8, 0, 0, 0, 0, 0x90};
        int32_t relative = static_cast<int32_t>(reinterpret_cast<uint32_t>(&SetFarPlane) - (0x4c1a06 + 5));
        memcpy(direct + 1, &relative, 4);
        PatchBytes(0x4c1a06, call, direct, 6, "DrawDistanceScale (main view's far plane)");
    }
    // #24 LodDistanceScale: ZRender::Vf12 0x6ca710 compares against this table only (LevelOfDetail rows 0..2, 8 each).
    if (float scale = LodDistanceScale(); scale != 1.0f) {
        static const float kTable[24] = {0.5f, 1, 2, 4, 8, 16, 32, 128, 3, 6, 12, 24, 48, 96, 192, 384, 6, 12, 24, 48, 96, 192, 384, 384};
        float scaled[24];
        for (int i = 0; i < 24; ++i) scaled[i] = kTable[i] * scale;
        PatchBytes(0x73da50, kTable, scaled, sizeof scaled, "LodDistanceScale (LOD table 0x73da50)");
    }
    // #25 MaxShadows: ShadowPass's caster limit without its flag +7 (`mov dword ptr [esp + 0x18], 8` at 0x6b7ea9).
    if (int32_t n = MaxShadows(); n != 8) {
        const uint8_t limit[8] = {0xc7, 0x44, 0x24, 0x18, 0x08, 0, 0, 0};
        uint8_t bytes[8];
        memcpy(bytes, limit, 4), memcpy(bytes + 4, &n, 4);
        PatchBytes(0x6b7ea9, limit, bytes, 8, "MaxShadows (ShadowPass limit)");
    }
    // #29 ShadowMapSize: CreateResources 0x5e4400 makes both shadow maps through one call (`push 0x80` x2 at
    // 0x5e4774 / 0x5e4779); the other 128x128 there (0x5e4896) is the 8x8 font, left alone.
    if (uint32_t size = ShadowMapSize(); size != 128) {
        const uint8_t push[5] = {0x68, 0x80, 0, 0, 0};
        uint8_t bytes[5] = {0x68};
        memcpy(bytes + 1, &size, 4);
        PatchBytes(0x5e4774, push, bytes, 5, "ShadowMapSize (height)");
        PatchBytes(0x5e4779, push, bytes, 5, "ShadowMapSize (width)");
    }
    if (float scale = ShadowDistanceScale(); scale != 1.0f) {
        g_shadowRange = Constant(0x71290c) * scale, g_shadowWeight = Constant(0x73d5a8) / scale, g_lightFade = Constant(0x72b3fc) / scale;
        PatchOperand(0x6b81e5, 0x1d, 0x71290c, &g_shadowRange, "ShadowDistanceScale (WithinDetailRange, LOD distance)");
        PatchOperand(0x6b8205, 0x1d, 0x71290c, &g_shadowRange, "ShadowDistanceScale (WithinDetailRange, view distance)");
        PatchOperand(0x6b7f46, 0x2d, 0x71290c, &g_shadowRange, "ShadowDistanceScale (ShadowPass range)");
        PatchOperand(0x6b7f4c, 0x0d, 0x73d5a8, &g_shadowWeight, "ShadowDistanceScale (ShadowPass weight)");
        PatchOperand(0x5ea8f6, 0x2d, 0x71290c, &g_shadowRange, "ShadowDistanceScale (SetProjectedLight range)");
        PatchOperand(0x5ea8fc, 0x0d, 0x72b3fc, &g_lightFade, "ShadowDistanceScale (SetProjectedLight fade)");
    }
    if (ModernSetting("TextureOverride", 0)) {
        AddHook(0x5ef390, &Register, &g_register, "D3DTextures::Register");
        AddHook(0x5ee8f0, &ClearTextures, &g_clearTextures, "D3DTextures::Clear");
    }
    // #43 WeaponDepthFix (above): both overlay depth quads at 0.9999 (the target copy's 0.95 at 0x5dd6d0, colour
    // 0xff000000, without depth test, stays) and the depth of field's quad depth-tested.
    if (ModernSetting("WeaponDepthFix", 0)) {
        const uint8_t push95[5] = {0x68, 0x33, 0x33, 0x73, 0x3f};
        uint8_t pushDepth[5] = {0x68};
        memcpy(pushDepth + 1, &kOverlayDepth, 4);
        bool shaders = PatchBytes(0x5dcfc1, push95, pushDepth, 5, "WeaponDepthFix (overlay depth, post filter shaders)");
        PatchBytes(0x5ddbc5, push95, pushDepth, 5, "WeaponDepthFix (overlay depth, fixed function)");
        if (shaders) AddHook(0x5dbb30, &ScreenQuad2, &g_quad2, "DrawScreenQuad2 (WeaponDepthFix)");
    }
}
