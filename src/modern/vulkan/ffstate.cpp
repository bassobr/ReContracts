#include "modern/vulkan/ffstate.h"
#include <cstring>

namespace vk8 {

VertexLayout LayoutOf(uint32_t fvf) {
    VertexLayout l;
    for (uint32_t& o : l.offset) o = VertexLayout::kMissing;
    uint32_t at = 0;
    uint32_t position = fvf & FVF_POSITION_MASK;
    if (position == FVF_XYZRHW) {
        l.offset[LOC_POSITION] = 0, l.format[LOC_POSITION] = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, at = 16;
    } else if (position) {  // XYZ, then XYZB1..5: blend weights the device does not use (no vertex blending)
        l.offset[LOC_POSITION] = 0, l.format[LOC_POSITION] = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
        at = 12 + (position >= 6 ? (position - 4) / 2 * 4 : 0);
    }
    if (fvf & FVF_NORMAL) l.offset[LOC_NORMAL] = at, l.format[LOC_NORMAL] = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, at += 12;
    if (fvf & FVF_PSIZE) at += 4;
    if (fvf & FVF_DIFFUSE) l.offset[LOC_DIFFUSE] = at, l.format[LOC_DIFFUSE] = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, at += 4;
    if (fvf & FVF_SPECULAR) l.offset[LOC_SPECULAR] = at, l.format[LOC_SPECULAR] = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, at += 4;
    uint32_t sets = (fvf & FVF_TEXCOUNT_MASK) >> FVF_TEXCOUNT_SHIFT;
    for (uint32_t i = 0; i < sets && i < 8; ++i) {
        static const uint8_t kComponents[4] = {2, 3, 4, 1};  // D3DFVF_TEXTUREFORMAT2/3/4/1
        uint8_t n = kComponents[(fvf >> (16 + 2 * i)) & 3];
        static const SDL_GPUVertexElementFormat kFormats[5] = {
            SDL_GPU_VERTEXELEMENTFORMAT_INVALID, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2,
            SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4};
        l.offset[LOC_TEX0 + i] = at, l.format[LOC_TEX0 + i] = kFormats[n], l.texComponents[i] = n;
        at += 4 * n;
    }
    l.stride = at;
    return l;
}

bool DeclarationLayout(const uint32_t* t, VertexLayout& l, uint32_t& colorRegisters) {
    l = VertexLayout{};
    colorRegisters = 0;
    for (uint32_t& o : l.offset) o = VertexLayout::kMissing;
    static const SDL_GPUVertexElementFormat kFormats[5] = {
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3,
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM};
    static const uint8_t kSizes[5] = {4, 8, 12, 16, 4};
    for (; *t != 0xffffffff; ++t) {
        if (*t == 0x20000000) continue;  // D3DVSD_STREAM(0)
        uint32_t reg = *t & 0x1f, type = *t >> 16 & 0xf;
        if (*t >> 28 != 4 || reg >= LOC_COUNT || type > 4) return false;  // (beyond what the game declares)
        l.offset[reg] = l.stride;
        l.format[reg] = kFormats[type];
        l.stride += kSizes[type];
        if (type == 4) colorRegisters |= 1u << reg;
    }
    return l.stride != 0;
}

bool PipelineKey::operator==(const PipelineKey& o) const { return memcmp(this, &o, sizeof(*this)) == 0; }

uint32_t HashKey(const PipelineKey& key) {
    const auto* p = reinterpret_cast<const uint8_t*>(&key);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof(key); ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

SDL_GPUBlendFactor BlendFactor(uint32_t b) {
    switch (b) {
    case 1: return SDL_GPU_BLENDFACTOR_ZERO;
    case 2: return SDL_GPU_BLENDFACTOR_ONE;
    case 3: return SDL_GPU_BLENDFACTOR_SRC_COLOR;
    case 4: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR;
    case 5: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    case 6: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    case 7: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
    case 8: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
    case 9: return SDL_GPU_BLENDFACTOR_DST_COLOR;
    case 10: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR;
    case 11: return SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE;
    default: return SDL_GPU_BLENDFACTOR_ONE;
    }
}

SDL_GPUCompareOp CompareOp(uint32_t c) {  // D3DCMP_NEVER..ALWAYS = 1..8, SDL's order too
    return c >= 1 && c <= 8 ? static_cast<SDL_GPUCompareOp>(c) : SDL_GPU_COMPAREOP_ALWAYS;
}

static SDL_GPUStencilOp StencilOp(uint32_t s) {  // D3DSTENCILOP_KEEP..DECR = 1..8, SDL's order too
    return s >= 1 && s <= 8 ? static_cast<SDL_GPUStencilOp>(s) : SDL_GPU_STENCILOP_KEEP;
}

SDL_GPUPrimitiveType PrimitiveType(uint32_t p) {
    switch (p) {
    case PT_POINTLIST: return SDL_GPU_PRIMITIVETYPE_POINTLIST;
    case PT_LINELIST: return SDL_GPU_PRIMITIVETYPE_LINELIST;
    case PT_LINESTRIP: return SDL_GPU_PRIMITIVETYPE_LINESTRIP;
    case PT_TRIANGLESTRIP: return SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    default: return SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;  // lists, and fans once made lists
    }
}

uint32_t VertexCount(uint32_t p, uint32_t n) {
    switch (p) {
    case PT_POINTLIST: return n;
    case PT_LINELIST: return 2 * n;
    case PT_LINESTRIP: return n + 1;
    case PT_TRIANGLELIST: return 3 * n;
    case PT_TRIANGLESTRIP:
    case PT_TRIANGLEFAN: return n + 2;
    default: return 0;
    }
}

void FanToList(const uint16_t* indices, uint32_t n, uint16_t* out) {
    for (uint32_t i = 1; i + 1 < n; ++i) {
        *out++ = indices ? indices[0] : 0;
        *out++ = indices ? indices[i] : static_cast<uint16_t>(i);
        *out++ = indices ? indices[i + 1] : static_cast<uint16_t>(i + 1);
    }
}

// ponytail: D3D8 left the ZBIAS step to the driver; 84 units of 2^-24 per step (d8vk's 5e-6 of the depth range).
float DepthBiasUnits(uint32_t zbias) { return -static_cast<float>(zbias > 16 ? 16 : zbias) * 5e-6f * 16777216.0f; }

PipelineKey KeyFor(const uint32_t* rs, uint32_t fvf, uint32_t prim, bool hasDepth, SDL_GPUTextureFormat color,
                   SDL_GPUTextureFormat depth, SDL_GPUSampleCount samples) {
    PipelineKey k;
    memset(&k, 0, sizeof(k));
    k.fvf = fvf;
    k.primitive = static_cast<uint8_t>(PrimitiveType(prim));
    k.fill = rs[RS_FILLMODE] == 1 || rs[RS_FILLMODE] == 2;  // point (no point fill in SDL) / wireframe: lines
    // D3DCULL_NONE 1, CW 2, CCW 3: the winding (on the target) that is culled.
    k.cullMode = rs[RS_CULLMODE] == 2 || rs[RS_CULLMODE] == 3;
    k.cullFront = rs[RS_CULLMODE] == 2;  // CW culled: counter-clockwise is the front
    if (hasDepth) {
        k.depthTest = rs[RS_ZENABLE] != 0;
        k.depthWrite = k.depthTest && rs[RS_ZWRITEENABLE] != 0;
        k.depthCompare = static_cast<uint8_t>(CompareOp(rs[RS_ZFUNC]));
        k.depthBias = static_cast<uint8_t>(rs[RS_ZBIAS] > 16 ? 16 : rs[RS_ZBIAS]);
        k.stencil = rs[RS_STENCILENABLE] != 0;
        if (k.stencil) {
            k.stencilCompare = static_cast<uint8_t>(CompareOp(rs[RS_STENCILFUNC]));
            k.stencilFail = static_cast<uint8_t>(StencilOp(rs[RS_STENCILFAIL]));
            k.stencilDepthFail = static_cast<uint8_t>(StencilOp(rs[RS_STENCILZFAIL]));
            k.stencilPass = static_cast<uint8_t>(StencilOp(rs[RS_STENCILPASS]));
            k.stencilRead = static_cast<uint8_t>(rs[RS_STENCILMASK]);
            k.stencilWrite = static_cast<uint8_t>(rs[RS_STENCILWRITEMASK]);
        }
    }
    k.blend = rs[RS_ALPHABLENDENABLE] != 0;
    if (k.blend) {
        uint32_t src = rs[RS_SRCBLEND], dst = rs[RS_DESTBLEND];
        if (src == 12) src = 5, dst = 6;       // BOTHSRCALPHA
        else if (src == 13) src = 6, dst = 5;  // BOTHINVSRCALPHA
        k.srcBlend = k.srcAlpha = static_cast<uint8_t>(BlendFactor(src));
        k.dstBlend = k.dstAlpha = static_cast<uint8_t>(BlendFactor(dst));
        // Colour factors on alpha act as their alpha counterparts (as D3D blends alpha with the same factors).
        auto alphaOf = [](uint8_t f) -> uint8_t {
            switch (f) {
            case SDL_GPU_BLENDFACTOR_SRC_COLOR: return SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            case SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_COLOR: return SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            case SDL_GPU_BLENDFACTOR_DST_COLOR: return SDL_GPU_BLENDFACTOR_DST_ALPHA;
            case SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_COLOR: return SDL_GPU_BLENDFACTOR_ONE_MINUS_DST_ALPHA;
            case SDL_GPU_BLENDFACTOR_SRC_ALPHA_SATURATE: return SDL_GPU_BLENDFACTOR_ONE;
            default: return f;
            }
        };
        k.srcAlpha = alphaOf(k.srcAlpha), k.dstAlpha = alphaOf(k.dstAlpha);
        uint32_t op = rs[RS_BLENDOP];
        k.blendOp = static_cast<uint8_t>(op >= 1 && op <= 5 ? op : 1);  // D3DBLENDOP_ADD..MAX = SDL's 1..5
    }
    // D3DCOLORWRITEENABLE: red 1, green 2, blue 4, alpha 8 = SDL's bits.
    k.writeMask = static_cast<uint8_t>(rs[RS_COLORWRITEENABLE] & 0xf);
    k.colorFormat = static_cast<uint8_t>(color);
    k.depthFormat = static_cast<uint8_t>(hasDepth ? depth : SDL_GPU_TEXTUREFORMAT_INVALID);
    k.samples = static_cast<uint8_t>(samples);
    return k;
}

void Describe(const PipelineKey& k, SDL_GPUGraphicsPipelineCreateInfo& info, SDL_GPUColorTargetDescription& target) {
    info.primitive_type = static_cast<SDL_GPUPrimitiveType>(k.primitive);
    auto& r = info.rasterizer_state;
    r.fill_mode = k.fill ? SDL_GPU_FILLMODE_LINE : SDL_GPU_FILLMODE_FILL;
    r.cull_mode = k.cullMode ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
    r.front_face = k.cullFront ? SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE : SDL_GPU_FRONTFACE_CLOCKWISE;
    r.enable_depth_clip = true;
    if (k.depthBias) {
        r.enable_depth_bias = true;
        r.depth_bias_constant_factor = DepthBiasUnits(k.depthBias);
    }
    info.multisample_state.sample_count = static_cast<SDL_GPUSampleCount>(k.samples);
    auto& d = info.depth_stencil_state;
    d.enable_depth_test = k.depthTest != 0;
    d.enable_depth_write = k.depthWrite != 0;
    d.compare_op = k.depthTest ? static_cast<SDL_GPUCompareOp>(k.depthCompare) : SDL_GPU_COMPAREOP_ALWAYS;
    d.enable_stencil_test = k.stencil != 0;
    if (k.stencil) {
        SDL_GPUStencilOpState s;
        s.fail_op = static_cast<SDL_GPUStencilOp>(k.stencilFail);
        s.pass_op = static_cast<SDL_GPUStencilOp>(k.stencilPass);
        s.depth_fail_op = static_cast<SDL_GPUStencilOp>(k.stencilDepthFail);
        s.compare_op = static_cast<SDL_GPUCompareOp>(k.stencilCompare);
        d.front_stencil_state = d.back_stencil_state = s;
        d.compare_mask = k.stencilRead;
        d.write_mask = k.stencilWrite;
    }
    target.format = static_cast<SDL_GPUTextureFormat>(k.colorFormat);
    auto& b = target.blend_state;
    b.enable_blend = k.blend != 0;
    if (k.blend) {
        b.src_color_blendfactor = static_cast<SDL_GPUBlendFactor>(k.srcBlend);
        b.dst_color_blendfactor = static_cast<SDL_GPUBlendFactor>(k.dstBlend);
        b.src_alpha_blendfactor = static_cast<SDL_GPUBlendFactor>(k.srcAlpha);
        b.dst_alpha_blendfactor = static_cast<SDL_GPUBlendFactor>(k.dstAlpha);
        b.color_blend_op = b.alpha_blend_op = static_cast<SDL_GPUBlendOp>(k.blendOp);
    }
    b.enable_color_write_mask = true;
    b.color_write_mask = k.writeMask;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    info.target_info.has_depth_stencil_target = k.depthFormat != SDL_GPU_TEXTUREFORMAT_INVALID;
    info.target_info.depth_stencil_format = static_cast<SDL_GPUTextureFormat>(k.depthFormat);
}

TextureFormat FormatOf(uint32_t f) {
    switch (f) {
    case 21: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 4, false, CONVERT_NONE};      // A8R8G8B8
    case 22: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 4, false, CONVERT_X8R8G8B8};  // X8R8G8B8
    case 23: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 2, false, CONVERT_R5G6B5};    // R5G6B5
    case 24: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 2, false, CONVERT_X1R5G5B5};  // X1R5G5B5
    case 25: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 2, false, CONVERT_A1R5G5B5};  // A1R5G5B5
    case 26: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 2, false, CONVERT_A4R4G4B4};  // A4R4G4B4
    case 28: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 1, false, CONVERT_A8};        // A8
    case 50: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 1, false, CONVERT_L8};        // L8
    case 51: return {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 2, false, CONVERT_A8L8};      // A8L8
    case 0x31545844: return {SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM, 8, true, CONVERT_NONE};   // DXT1
    case 0x32545844:                                                                          // DXT2 (premultiplied)
    case 0x33545844: return {SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM, 16, true, CONVERT_NONE};  // DXT3
    case 0x34545844:                                                                          // DXT4
    case 0x35545844: return {SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM, 16, true, CONVERT_NONE};  // DXT5
    default: return {SDL_GPU_TEXTUREFORMAT_INVALID, 0, false, CONVERT_NONE};
    }
}

static uint32_t Expand(uint32_t v, int bits) { return bits == 1 ? (v ? 255 : 0) : (v << (8 - bits)) | (v >> (2 * bits - 8)); }

void ConvertRow(uint8_t convert, const uint8_t* s, uint32_t width, uint32_t* out) {
    auto* s16 = reinterpret_cast<const uint16_t*>(s);
    auto* s32 = reinterpret_cast<const uint32_t*>(s);
    for (uint32_t x = 0; x < width; ++x) {
        uint32_t a = 255, r, g, b;
        switch (convert) {
        case CONVERT_X8R8G8B8: out[x] = s32[x] | 0xff000000; continue;
        case CONVERT_R5G6B5: r = Expand(s16[x] >> 11, 5), g = Expand(s16[x] >> 5 & 63, 6), b = Expand(s16[x] & 31, 5); break;
        case CONVERT_A1R5G5B5: a = s16[x] & 0x8000 ? 255 : 0; [[fallthrough]];
        case CONVERT_X1R5G5B5: r = Expand(s16[x] >> 10 & 31, 5), g = Expand(s16[x] >> 5 & 31, 5), b = Expand(s16[x] & 31, 5); break;
        case CONVERT_A4R4G4B4:
            a = (s16[x] >> 12) * 17, r = (s16[x] >> 8 & 15) * 17, g = (s16[x] >> 4 & 15) * 17, b = (s16[x] & 15) * 17;
            break;
        case CONVERT_L8: r = g = b = s[x]; break;
        case CONVERT_A8: r = g = b = 0, a = s[x]; break;  // D3D: A8 samples as (0, 0, 0, a)
        case CONVERT_A8L8: r = g = b = s[2 * x], a = s[2 * x + 1]; break;
        default: out[x] = s32[x]; continue;
        }
        out[x] = a << 24 | r << 16 | g << 8 | b;
    }
}

void FillFragment(const uint32_t (*tss)[TSS_COUNT], const uint32_t* rs, uint32_t boundMask, FragmentUniforms& u) {
    memset(&u, 0, sizeof(u));
    for (int i = 0; i < kStages; ++i) {
        const uint32_t* t = tss[i];
        u.colorOp[i][0] = static_cast<int32_t>(t[TSS_COLOROP]);
        u.colorOp[i][1] = static_cast<int32_t>(t[TSS_COLORARG1]);
        u.colorOp[i][2] = static_cast<int32_t>(t[TSS_COLORARG2]);
        u.colorOp[i][3] = static_cast<int32_t>(t[TSS_COLORARG0]);
        u.alphaOp[i][0] = static_cast<int32_t>(t[TSS_ALPHAOP]);
        u.alphaOp[i][1] = static_cast<int32_t>(t[TSS_ALPHAARG1]);
        u.alphaOp[i][2] = static_cast<int32_t>(t[TSS_ALPHAARG2]);
        u.alphaOp[i][3] = static_cast<int32_t>(t[TSS_ALPHAARG0]);
        u.result[i][0] = t[TSS_RESULTARG] == TA_TEMP ? 1 : 0;
        u.result[i][1] = (boundMask >> i) & 1;
        for (int j = 0; j < 4; ++j) memcpy(&u.bumpMat[i][j], &t[TSS_BUMPENVMAT00 + j], 4);
        memcpy(&u.bumpLum[i][0], &t[TSS_BUMPENVLSCALE], 4);
        memcpy(&u.bumpLum[i][1], &t[TSS_BUMPENVLOFFSET], 4);
        if (t[TSS_COLOROP] == TOP_DISABLE) break;  // (later stages stay zero: op 0 ends the loop too)
    }
    auto colour = [](uint32_t c, float* out) {
        out[0] = (c >> 16 & 255) / 255.0f, out[1] = (c >> 8 & 255) / 255.0f, out[2] = (c & 255) / 255.0f;
        out[3] = (c >> 24) / 255.0f;
    };
    colour(rs[RS_TEXTUREFACTOR], u.tfactor);
    colour(rs[RS_FOGCOLOR], u.fogColor);
    memcpy(&u.fog[0], &rs[RS_FOGSTART], 4);
    memcpy(&u.fog[1], &rs[RS_FOGEND], 4);
    memcpy(&u.fog[2], &rs[RS_FOGDENSITY], 4);
    u.fog[3] = static_cast<float>(rs[RS_FOGTABLEMODE]);
    u.misc[0] = rs[RS_ALPHATESTENABLE] ? static_cast<int32_t>(rs[RS_ALPHAFUNC]) : 8;
    u.misc[1] = static_cast<int32_t>(rs[RS_ALPHAREF] & 255);
    u.misc[2] = rs[RS_SPECULARENABLE] != 0;
    u.misc[3] = !rs[RS_FOGENABLE] ? 0 : rs[RS_FOGTABLEMODE] ? 2 : 1;
}

uint32_t ShadowMapStages(const uint32_t (*tss)[TSS_COUNT], uint32_t targetMask) {
    uint32_t stages = 0;
    for (int i = 0; i < kSamplers; ++i)
        if (targetMask >> i & 1 && tss[i][TSS_TEXCOORDINDEX] >> 16 == 2 && tss[i][TSS_TEXTURETRANSFORMFLAGS] & 256)
            stages |= 1u << i;  // (D3DTSS_TCI_CAMERASPACEPOSITION, D3DTTFF_PROJECTED)
    return stages;
}

bool FragmentSpecialization(const FragmentUniforms& u, int32_t* out) {
    memset(out, 0, kFragmentSpecs * sizeof(int32_t));
    if (u.colorOp[4][0] > TOP_DISABLE) return false;  // (stages 4-7: the generic shader)
    out[0] = 1;
    for (int s = 0; s < 4; ++s) {
        int32_t* f = out + 1 + 9 * s;
        if (u.colorOp[s][0] <= TOP_DISABLE) {  // the cascade ends here; later stages stay 0
            f[0] = u.colorOp[s][0];
            break;
        }
        for (int j = 0; j < 4; ++j) f[j] = u.colorOp[s][j], f[4 + j] = u.alphaOp[s][j];
        f[8] = (u.result[s][0] ? 1 : 0) | (u.result[s][1] ? 2 : 0);
    }
    out[37] = u.misc[0];
    out[38] = u.misc[2];
    out[39] = u.misc[3];
    out[40] = u.program[0];
    out[41] = static_cast<int32_t>(u.fog[3]);
    out[42] = u.result[0][2] ? 1 : 0;  // (ShadowFilter: stage 0 a shadow map)
    return true;
}

bool SpecializeSpirv(uint32_t* w, size_t count, const int32_t* values, int n) {
    if (count < 5 || w[0] != 0x07230203) return false;
    uint32_t specOf[4096];  // result id -> constant_id + 1 (ids are small in our shaders)
    memset(specOf, 0, sizeof(specOf));
    for (size_t i = 5; i < count;) {
        uint32_t op = w[i] & 0xffff, words = w[i] >> 16;
        if (!words) return false;
        if (op == 71 && words >= 4 && w[i + 2] == 1 && w[i + 1] < 4096) specOf[w[i + 1]] = w[i + 3] + 1;  // OpDecorate SpecId
        if (op == 50 && words == 4 && w[i + 2] < 4096 && specOf[w[i + 2]]) {  // OpSpecConstant %type %id literal
            uint32_t id = specOf[w[i + 2]] - 1;
            if (static_cast<int>(id) < n) w[i + 3] = static_cast<uint32_t>(values[id]);
        }
        i += words;
    }
    return true;
}

}  // namespace vk8
