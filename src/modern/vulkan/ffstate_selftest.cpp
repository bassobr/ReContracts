// Renderer=Vulkan: the deterministic part - D3D8 state to SDL GPU terms (ffstate.cpp, FillVertex / SamplerKey in
// d3d8vk_core.cpp) - against values worked out by hand from the D3D8 documentation.
#include "modern/vulkan/d3d8vk.h"
#include "selftest.h"
#include <cmath>
#include <cstdio>
#include <cstring>

using namespace vk8;

namespace {
#define VK_CHECK(cond)                                                                         \
    do {                                                                                       \
        if (!(cond)) {                                                                         \
            snprintf(failure, failureSize, "line %d: %s", __LINE__, #cond);                    \
            return false;                                                                      \
        }                                                                                      \
    } while (0)

uint32_t FloatBits(float f) {
    uint32_t v;
    memcpy(&v, &f, 4);
    return v;
}
}  // namespace

SELFTEST(VulkanFF_layouts_and_formats) {
    VertexLayout l = LayoutOf(0x152);  // XYZ | NORMAL | DIFFUSE | TEX1: the game's mesh vertex
    VK_CHECK(l.stride == 36 && l.offset[LOC_POSITION] == 0 && l.offset[LOC_NORMAL] == 12 && l.offset[LOC_DIFFUSE] == 24);
    VK_CHECK(l.offset[LOC_TEX0] == 28 && l.format[LOC_TEX0] == SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2 && l.texComponents[0] == 2);
    VK_CHECK(l.offset[LOC_SPECULAR] == VertexLayout::kMissing && l.offset[LOC_TEX0 + 1] == VertexLayout::kMissing);
    l = LayoutOf(0x144);  // XYZRHW | DIFFUSE | TEX1
    VK_CHECK(l.stride == 28 && l.format[LOC_POSITION] == SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4 && l.offset[LOC_DIFFUSE] == 16);
    l = LayoutOf(0x8 | 0x40 | 0x200 | 1 << 18);  // XYZB2 | DIFFUSE | TEX2, set 1 three floats
    VK_CHECK(l.offset[LOC_DIFFUSE] == 20 && l.offset[LOC_TEX0] == 24 && l.offset[LOC_TEX0 + 1] == 32 && l.stride == 44);
    VK_CHECK(l.texComponents[1] == 3 && l.format[LOC_TEX0 + 1] == SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3);
    // The skinned-mesh declaration of ZRenderD3D::CreateResources: position, weights, bone bytes, normal, colour, uv.
    const uint32_t declaration[] = {0x20000000, 0x40020000, 0x40020001, 0x40040002, 0x40020003, 0x40040004,
                                    0x40010005, 0xffffffff};
    uint32_t colors = 0;
    VK_CHECK(DeclarationLayout(declaration, l, colors) && l.stride == 52 && colors == (1u << 2 | 1u << 4));
    VK_CHECK(l.offset[2] == 24 && l.format[2] == SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM && l.offset[5] == 44 &&
             l.format[5] == SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2 && l.offset[6] == VertexLayout::kMissing);
    const uint32_t skip[] = {0x20000000, 0x50000002, 0xffffffff};  // (D3DVSD_SKIP: not taken)
    VK_CHECK(!DeclarationLayout(skip, l, colors));

    VK_CHECK(FormatOf(D3DFMT_DXT1).gpu == SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM && FormatOf(D3DFMT_DXT1).blockBytes == 8);
    VK_CHECK(FormatOf(D3DFMT_DXT5).gpu == SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM && FormatOf(D3DFMT_DXT5).compressed);
    VK_CHECK(FormatOf(D3DFMT_V8U8).gpu == SDL_GPU_TEXTUREFORMAT_INVALID);
    struct { D3DFORMAT format; uint32_t in, out; } rows[] = {
        {D3DFMT_R5G6B5, 0xf800, 0xffff0000},   {D3DFMT_R5G6B5, 0x07e0, 0xff00ff00},   {D3DFMT_A1R5G5B5, 0x7c00, 0x00ff0000},
        {D3DFMT_A1R5G5B5, 0x83e0, 0xff00ff00}, {D3DFMT_X1R5G5B5, 0x001f, 0xff0000ff}, {D3DFMT_A4R4G4B4, 0xf0f0, 0xff00ff00},
        {D3DFMT_L8, 0x80, 0xff808080},         {D3DFMT_A8, 0x40, 0x40000000},         {D3DFMT_A8L8, 0x2010, 0x20101010},
        {D3DFMT_X8R8G8B8, 0x00123456, 0xff123456}, {D3DFMT_R5G6B5, 0x8410, 0xff848284}};
    for (auto& r : rows) {
        uint32_t out = 0;
        ConvertRow(FormatOf(r.format).convert, reinterpret_cast<const uint8_t*>(&r.in), 1, &out);
        if (out != r.out) {
            snprintf(failure, failureSize, "format %d: %x -> %x, expected %x", r.format, r.in, out, r.out);
            return false;
        }
    }
    uint16_t fan[3 * 3], fanIn[5] = {7, 8, 9, 10, 11};
    FanToList(nullptr, 5, fan);
    VK_CHECK(fan[0] == 0 && fan[1] == 1 && fan[2] == 2 && fan[3] == 0 && fan[5] == 3 && fan[8] == 4);
    FanToList(fanIn, 5, fan);
    VK_CHECK(fan[0] == 7 && fan[4] == 9 && fan[7] == 10 && fan[8] == 11);
    VK_CHECK(VertexCount(PT_TRIANGLESTRIP, 2) == 4 && VertexCount(PT_LINESTRIP, 3) == 4 && VertexCount(PT_TRIANGLELIST, 3) == 9);
    snprintf(failure, failureSize, "layouts, 11 conversions, fans");
    return true;
}

SELFTEST(VulkanFF_pipeline_keys) {
    static State s;
    DefaultState(s, true);
    auto key = [&](bool depth) {
        return KeyFor(s.rs, 0x152, PT_TRIANGLELIST, depth, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
                      SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT, SDL_GPU_SAMPLECOUNT_1);
    };
    PipelineKey k = key(true);  // D3D8 defaults: z test LESSEQUAL with writes, CCW culled, no blending
    VK_CHECK(k.depthTest && k.depthWrite && k.depthCompare == SDL_GPU_COMPAREOP_LESS_OR_EQUAL && !k.stencil);
    VK_CHECK(k.cullMode && !k.cullFront && !k.blend && k.writeMask == 0xf && k.fill == 0);
    VK_CHECK(k.primitive == SDL_GPU_PRIMITIVETYPE_TRIANGLELIST && k.depthFormat == SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT);
    VK_CHECK(!key(false).depthTest && key(false).depthFormat == SDL_GPU_TEXTUREFORMAT_INVALID);
    VK_CHECK(HashKey(k) == HashKey(key(true)) && k == key(true) && !(k == key(false)));
    s.rs[RS_ALPHABLENDENABLE] = 1, s.rs[RS_SRCBLEND] = 12;  // BOTHSRCALPHA
    k = key(true);
    VK_CHECK(k.blend && k.srcBlend == SDL_GPU_BLENDFACTOR_SRC_ALPHA && k.dstBlend == SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA);
    s.rs[RS_SRCBLEND] = 9, s.rs[RS_DESTBLEND] = 1, s.rs[RS_BLENDOP] = 3;  // DESTCOLOR, ZERO, REVSUBTRACT
    k = key(true);
    VK_CHECK(k.srcBlend == SDL_GPU_BLENDFACTOR_DST_COLOR && k.srcAlpha == SDL_GPU_BLENDFACTOR_DST_ALPHA &&
             k.dstBlend == SDL_GPU_BLENDFACTOR_ZERO && k.blendOp == SDL_GPU_BLENDOP_REVERSE_SUBTRACT);
    s.rs[RS_CULLMODE] = 2, s.rs[RS_ZWRITEENABLE] = 0, s.rs[RS_COLORWRITEENABLE] = 7, s.rs[RS_ZBIAS] = 3;
    s.rs[RS_STENCILENABLE] = 1, s.rs[RS_STENCILFUNC] = 6, s.rs[RS_STENCILZFAIL] = 7, s.rs[RS_STENCILWRITEMASK] = 0x1ff;
    k = key(true);
    VK_CHECK(k.cullFront && !k.depthWrite && k.writeMask == 7 && k.depthBias == 3 && k.stencil);
    VK_CHECK(k.stencilCompare == SDL_GPU_COMPAREOP_NOT_EQUAL && k.stencilDepthFail == SDL_GPU_STENCILOP_INCREMENT_AND_WRAP &&
             k.stencilWrite == 0xff);
    SDL_GPUGraphicsPipelineCreateInfo info{};
    SDL_GPUColorTargetDescription target{};
    Describe(k, info, target);
    VK_CHECK(info.rasterizer_state.cull_mode == SDL_GPU_CULLMODE_BACK &&
             info.rasterizer_state.front_face == SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE);
    VK_CHECK(info.rasterizer_state.enable_depth_bias && info.rasterizer_state.depth_bias_constant_factor < 0.0f);
    VK_CHECK(info.depth_stencil_state.enable_stencil_test && info.depth_stencil_state.back_stencil_state.compare_op ==
                                                                 SDL_GPU_COMPAREOP_NOT_EQUAL);
    VK_CHECK(target.blend_state.enable_blend && target.blend_state.color_write_mask == 7 && info.target_info.has_depth_stencil_target);
    snprintf(failure, failureSize, "defaults, blend, cull, stencil, bias");
    return true;
}

SELFTEST(VulkanFF_stage_and_vertex_programs) {
    static State s;
    DefaultState(s, true);
    s.rs[RS_TEXTUREFACTOR] = 0x80ff0000;
    s.rs[RS_ALPHATESTENABLE] = 1, s.rs[RS_ALPHAFUNC] = 7, s.rs[RS_ALPHAREF] = 0x180;
    s.rs[RS_FOGENABLE] = 1, s.rs[RS_FOGTABLEMODE] = 3;
    s.tss[0][TSS_RESULTARG] = TA_TEMP;
    static FragmentUniforms f;
    FillFragment(s.tss, s.rs, 1, f);
    VK_CHECK(f.colorOp[0][0] == TOP_MODULATE && f.colorOp[0][1] == TA_TEXTURE && f.colorOp[0][2] == TA_CURRENT);
    VK_CHECK(f.alphaOp[0][0] == TOP_SELECTARG1 && f.colorOp[1][0] == TOP_DISABLE && f.colorOp[2][0] == 0);
    VK_CHECK(f.result[0][0] == 1 && f.result[0][1] == 1 && f.result[1][1] == 0);
    VK_CHECK(f.tfactor[0] == 1.0f && f.tfactor[1] == 0.0f && std::fabs(f.tfactor[3] - 128 / 255.0f) < 1e-6f);
    VK_CHECK(f.misc[0] == 7 && f.misc[1] == 0x80 && f.misc[2] == 0 && f.misc[3] == 2 && f.fog[3] == 3.0f && f.fog[1] == 1.0f);

    // Vertex program: world = scale 2 then move (1, 2, 3); view moves by (0, 0, 10); projection identity.
    s.world._11 = s.world._22 = s.world._33 = 2.0f;
    s.world._41 = 1, s.world._42 = 2, s.world._43 = 3;
    s.view._43 = 10;
    s.viewport = {10, 20, 640, 480, 0.25f, 0.75f};
    s.lightOn[1] = s.lightOn[5] = true;
    s.lights[5].Type = D3DLIGHT_DIRECTIONAL;
    s.lights[5].Direction = {0, 0, 1};
    s.lights[5].Theta = 0, s.lights[5].Phi = 3.14159265f;
    s.lights[1].Type = D3DLIGHT_POINT;
    s.lights[1].Position = {1, 1, 1};
    s.lights[1].Range = 50;
    s.tss[1][TSS_TEXCOORDINDEX] = 0x10001;          // camera space normal (set 1)
    s.tss[0][TSS_TEXTURETRANSFORMFLAGS] = 2 | 256;   // COUNT2 | PROJECTED
    static VertexUniforms v;
    FillVertex(s, 0x152, v);
    VK_CHECK(v.wvp[12] == 1 && v.wvp[13] == 2 && v.wvp[14] == 13 && v.wvp[15] == 1 && v.wvp[0] == 2);
    VK_CHECK(v.wv[14] == 13 && std::fabs(v.normalMatrix[0] - 0.5f) < 1e-6f && v.normalMatrix[1] == 0 && v.normalMatrix[15] == 1);
    VK_CHECK(v.flags[0] == (kLighting | kLocalViewer | kColorVertex | kHasNormal | kHasDiffuse) && v.flags[1] == 0);
    VK_CHECK(v.flags[2] == 2 && v.flags[3] == (1 | 2 << 4));  // diffuse COLOR1, specular COLOR2
    VK_CHECK(v.lights[0].position[3] == 1 && v.lights[0].position[2] == 11 && v.lights[0].direction[3] == 50);
    VK_CHECK(v.lights[1].position[3] == 3 && v.lights[1].direction[2] == 1 && std::fabs(v.lights[1].spot[1]) < 1e-3f);
    VK_CHECK(v.texGen[1][0] == 1 && v.texGen[1][1] == 1 && v.texGen[1][3] == 0 && v.texGen[0][2] == 258 && v.texGen[0][3] == 2);
    VK_CHECK(v.viewport[0] == 10 && v.viewport[1] == 20 && v.viewport[2] == 2.0f / 640 && v.depthRange[1] == 2.0f);
    s.rs[RS_FOGTABLEMODE] = 0, s.rs[RS_FOGVERTEXMODE] = 3, s.rs[RS_FOGSTART] = FloatBits(5.0f);
    FillVertex(s, 0x144, v);
    VK_CHECK(v.flags[0] == (kPretransformed | kLocalViewer | kColorVertex | kHasDiffuse) && v.flags[1] == 3 && v.fog[0] == 5.0f);

    // ff.frag specialized: the default program (stage 0 MODULATE texture x current, alpha SELECTARG1, stage 1 off).
    static State d;
    DefaultState(d, true);
    FillFragment(d.tss, d.rs, 1, f);
    int32_t spec[kFragmentSpecs];
    VK_CHECK(FragmentSpecialization(f, spec) && spec[0] == 1 && spec[1] == TOP_MODULATE && spec[2] == TA_TEXTURE);
    VK_CHECK(spec[5] == TOP_SELECTARG1 && spec[9] == 2 && spec[10] == TOP_DISABLE && spec[11] == 0 && spec[37] == 8);
    // A shadow map (ShadowFilter): stage 0 a render target at projected camera-space positions, as SetProjectedLight.
    d.tss[0][TSS_TEXCOORDINDEX] = 0x20000, d.tss[0][TSS_TEXTURETRANSFORMFLAGS] = 3 | 256;
    d.tss[1][TSS_TEXCOORDINDEX] = 0x20001, d.tss[1][TSS_TEXTURETRANSFORMFLAGS] = 3 | 256;  // (the clip texture)
    VK_CHECK(ShadowMapStages(d.tss, 1) == 1 && ShadowMapStages(d.tss, 2) == 2 && ShadowMapStages(d.tss, 0) == 0);
    d.tss[0][TSS_TEXTURETRANSFORMFLAGS] = 3;
    VK_CHECK(ShadowMapStages(d.tss, 1) == 0);
    f.result[0][2] = 1;
    VK_CHECK(FragmentSpecialization(f, spec) && spec[9] == 2 && spec[42] == 1);
    f.colorOp[4][0] = TOP_MODULATE;
    VK_CHECK(!FragmentSpecialization(f, spec));  // (a fifth stage: the generic shader)
    // OpDecorate %5 SpecId 3; OpSpecConstant %2 %5 7 -> 42.
    uint32_t spirv[] = {0x07230203, 0x10000, 0, 6, 0, 71 | 4 << 16, 5, 1, 3, 50 | 4 << 16, 2, 5, 7};
    int32_t values[4] = {0, 0, 0, 42};
    VK_CHECK(SpecializeSpirv(spirv, 13, values, 4) && spirv[12] == 42);
    uint32_t t[TSS_COUNT] = {};
    memcpy(t, s.tss[0], sizeof(t));
    t[TSS_MINFILTER] = 2, t[TSS_MAGFILTER] = 2, t[TSS_MIPFILTER] = 2, t[TSS_ADDRESSU] = 3;
    uint64_t plain = SamplerKey(t, 0), anisotropic = SamplerKey(t, 8);
    VK_CHECK((plain & 7) == 2 && (anisotropic & 7) == 3 && (anisotropic >> 15 & 31) == 8 && (plain >> 9 & 7) == 3);
    t[TSS_MINFILTER] = 1;
    VK_CHECK(SamplerKey(t, 8) == SamplerKey(t, 0));  // (point sampling stays as it is)
    snprintf(failure, failureSize, "stage program, vertex program (matrices, lights, texgen, fog), samplers");
    return true;
}
