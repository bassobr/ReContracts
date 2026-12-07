#pragma once
// Renderer=Vulkan: the translation of Direct3D 8 fixed-function state into SDL GPU terms - pure functions (no device),
// covered by ffstate_selftest.cpp. D3D8 numbers are written out here: the SDK's d3d9types.h differs for render and
// texture stage states (D3D8 keeps the sampler states among the stage states).
#include <SDL3/SDL_gpu.h>
#include <cstdint>

namespace vk8 {

// D3D8 render states (D3DRENDERSTATETYPE, d3d8types.h).
enum Rs : uint32_t {
    RS_ZENABLE = 7, RS_FILLMODE = 8, RS_SHADEMODE = 9, RS_ZWRITEENABLE = 14, RS_ALPHATESTENABLE = 15,
    RS_SRCBLEND = 19, RS_DESTBLEND = 20, RS_CULLMODE = 22, RS_ZFUNC = 23, RS_ALPHAREF = 24, RS_ALPHAFUNC = 25,
    RS_DITHERENABLE = 26, RS_ALPHABLENDENABLE = 27, RS_FOGENABLE = 28, RS_SPECULARENABLE = 29, RS_FOGCOLOR = 34,
    RS_FOGTABLEMODE = 35, RS_FOGSTART = 36, RS_FOGEND = 37, RS_FOGDENSITY = 38, RS_ZBIAS = 47, RS_RANGEFOGENABLE = 48,
    RS_STENCILENABLE = 52, RS_STENCILFAIL = 53, RS_STENCILZFAIL = 54, RS_STENCILPASS = 55, RS_STENCILFUNC = 56,
    RS_STENCILREF = 57, RS_STENCILMASK = 58, RS_STENCILWRITEMASK = 59, RS_TEXTUREFACTOR = 60, RS_LIGHTING = 137,
    RS_AMBIENT = 139, RS_FOGVERTEXMODE = 140, RS_COLORVERTEX = 141, RS_LOCALVIEWER = 142, RS_NORMALIZENORMALS = 143,
    RS_DIFFUSEMATERIALSOURCE = 145, RS_SPECULARMATERIALSOURCE = 146, RS_AMBIENTMATERIALSOURCE = 147,
    RS_EMISSIVEMATERIALSOURCE = 148, RS_COLORWRITEENABLE = 168, RS_BLENDOP = 171, RS_COUNT = 256
};
// D3D8 texture stage states (D3DTEXTURESTAGESTATETYPE incl. the sampler states).
enum Tss : uint32_t {
    TSS_COLOROP = 1, TSS_COLORARG1, TSS_COLORARG2, TSS_ALPHAOP, TSS_ALPHAARG1, TSS_ALPHAARG2, TSS_BUMPENVMAT00,
    TSS_BUMPENVMAT01, TSS_BUMPENVMAT10, TSS_BUMPENVMAT11, TSS_TEXCOORDINDEX, TSS_ADDRESSU = 13, TSS_ADDRESSV,
    TSS_BORDERCOLOR, TSS_MAGFILTER, TSS_MINFILTER, TSS_MIPFILTER, TSS_MIPMAPLODBIAS, TSS_MAXMIPLEVEL,
    TSS_MAXANISOTROPY, TSS_BUMPENVLSCALE, TSS_BUMPENVLOFFSET, TSS_TEXTURETRANSFORMFLAGS, TSS_ADDRESSW,
    TSS_COLORARG0, TSS_ALPHAARG0, TSS_RESULTARG, TSS_COUNT = 32
};
enum Top : uint32_t {
    TOP_DISABLE = 1, TOP_SELECTARG1, TOP_SELECTARG2, TOP_MODULATE, TOP_MODULATE2X, TOP_MODULATE4X, TOP_ADD,
    TOP_ADDSIGNED, TOP_ADDSIGNED2X, TOP_SUBTRACT, TOP_ADDSMOOTH, TOP_BLENDDIFFUSEALPHA, TOP_BLENDTEXTUREALPHA,
    TOP_BLENDFACTORALPHA, TOP_BLENDTEXTUREALPHAPM, TOP_BLENDCURRENTALPHA, TOP_PREMODULATE,
    TOP_MODULATEALPHA_ADDCOLOR, TOP_MODULATECOLOR_ADDALPHA, TOP_MODULATEINVALPHA_ADDCOLOR,
    TOP_MODULATEINVCOLOR_ADDALPHA, TOP_BUMPENVMAP, TOP_BUMPENVMAPLUMINANCE, TOP_DOTPRODUCT3, TOP_MULTIPLYADD, TOP_LERP
};
enum Ta : uint32_t { TA_DIFFUSE = 0, TA_CURRENT, TA_TEXTURE, TA_TFACTOR, TA_SPECULAR, TA_TEMP };
// D3DTRANSFORMSTATETYPE
enum Ts : uint32_t { TS_VIEW = 2, TS_PROJECTION = 3, TS_TEXTURE0 = 16, TS_WORLD = 256 };
// D3DFVF
enum Fvf : uint32_t {
    FVF_POSITION_MASK = 0xe, FVF_XYZ = 0x2, FVF_XYZRHW = 0x4, FVF_NORMAL = 0x10, FVF_PSIZE = 0x20, FVF_DIFFUSE = 0x40,
    FVF_SPECULAR = 0x80, FVF_TEXCOUNT_MASK = 0xf00, FVF_TEXCOUNT_SHIFT = 8, FVF_LASTBETA_UBYTE4 = 0x1000
};
enum Prim : uint32_t { PT_POINTLIST = 1, PT_LINELIST, PT_LINESTRIP, PT_TRIANGLELIST, PT_TRIANGLESTRIP, PT_TRIANGLEFAN };

constexpr int kStages = 8;    // texture blend stages
constexpr int kSamplers = 4;  // stages that may hold a texture (MaxSimultaneousTextures)
constexpr int kLights = 8;

// The vertex shader's input locations (ff.vert); attributes an FVF lacks read the defaults buffer (slot 1).
enum Location : uint32_t { LOC_POSITION, LOC_NORMAL, LOC_DIFFUSE, LOC_SPECULAR, LOC_TEX0, LOC_COUNT = LOC_TEX0 + 8 };

struct VertexLayout {
    uint32_t stride = 0;
    uint32_t offset[LOC_COUNT] = {};    // byte offset in the vertex, or kMissing
    SDL_GPUVertexElementFormat format[LOC_COUNT] = {};
    uint8_t texComponents[8] = {};      // per texture coordinate set: 1-4, 0 when absent
    static constexpr uint32_t kMissing = 0xffffffff;
};
// The layout an FVF code describes (position, blend weights, normal, point size, diffuse, specular, texture sets).
VertexLayout LayoutOf(uint32_t fvf);
// The layout a vertex shader declaration describes (D3DVSD_STREAM(0), D3DVSD_REG(n, FLOAT1-4 / D3DCOLOR)...,
// D3DVSD_END): register n at location n; `colorRegisters` the D3DCOLOR ones. False for anything else.
bool DeclarationLayout(const uint32_t* declaration, VertexLayout& out, uint32_t& colorRegisters);

// Everything a pipeline bakes in, gathered from the render states and the draw (one hash map entry per value).
#pragma pack(push, 1)
struct PipelineKey {
    uint32_t fvf;
    uint8_t primitive;  // SDL_GPUPrimitiveType
    uint8_t fill, cullMode, cullFront;
    uint8_t depthTest, depthWrite, depthCompare, depthBias;
    uint8_t blend, srcBlend, dstBlend, blendOp, srcAlpha, dstAlpha, writeMask;
    uint8_t stencil, stencilCompare, stencilFail, stencilDepthFail, stencilPass, stencilRead, stencilWrite;
    uint8_t colorFormat, depthFormat, samples;
    uint16_t variant;   // the fragment shader variant (Core::FragmentVariant; 0: generic)
    uint8_t pad;
    bool operator==(const PipelineKey& o) const;
};
#pragma pack(pop)
static_assert(sizeof(PipelineKey) == 32, "PipelineKey stays a flat 32 bytes");
uint32_t HashKey(const PipelineKey& key);

// The key for a draw: `rs` the 256 render states, `prim` a D3D primitive type (fans become lists beforehand),
// `hasDepth` whether a depth-stencil target is bound.
PipelineKey KeyFor(const uint32_t* rs, uint32_t fvf, uint32_t prim, bool hasDepth, SDL_GPUTextureFormat color,
                   SDL_GPUTextureFormat depth, SDL_GPUSampleCount samples);
// The pipeline description of a key (shaders, vertex input and targets filled in by the caller).
void Describe(const PipelineKey& key, SDL_GPUGraphicsPipelineCreateInfo& info, SDL_GPUColorTargetDescription& target);

SDL_GPUBlendFactor BlendFactor(uint32_t d3dBlend);
SDL_GPUCompareOp CompareOp(uint32_t d3dCmp);
SDL_GPUPrimitiveType PrimitiveType(uint32_t d3dPrim);
// Vertices `count` primitives of a D3D type use.
uint32_t VertexCount(uint32_t d3dPrim, uint32_t count);
// A triangle fan of `n` vertices as a list: 3 (n - 2) indices (through `indices` when given, else 0..n-1).
void FanToList(const uint16_t* indices, uint32_t n, uint16_t* out);
// D3D8 ZBIAS (0-16) as a constant depth bias in units of a 24-bit depth buffer.
float DepthBiasUnits(uint32_t zbias);

// Texture formats (D3DFORMAT) the device takes, and how their texels reach the GPU.
struct TextureFormat {
    SDL_GPUTextureFormat gpu;  // INVALID: not supported
    uint8_t blockBytes;        // bytes per texel, or per 4x4 block when compressed
    bool compressed;
    uint8_t convert;           // Convert* below: 0 copy as is
};
enum Convert : uint8_t { CONVERT_NONE, CONVERT_X8R8G8B8, CONVERT_R5G6B5, CONVERT_X1R5G5B5, CONVERT_A1R5G5B5,
                         CONVERT_A4R4G4B4, CONVERT_L8, CONVERT_A8, CONVERT_A8L8 };
TextureFormat FormatOf(uint32_t d3dFormat);
// One row of `width` texels converted to B8G8R8A8 (for formats with a convert step).
void ConvertRow(uint8_t convert, const uint8_t* source, uint32_t width, uint32_t* out);

// The fragment shader's stage program (ff.frag), std140: what the texture stages compute.
struct alignas(16) FragmentUniforms {
    int32_t colorOp[kStages][4];  // op, arg1, arg2, arg0
    int32_t alphaOp[kStages][4];
    int32_t result[kStages][4];   // x: RESULTARG (current / temp); y: texture bound (else 0,0,0,1); [0].z: ShadowFilter (only as S_SOFT)
    float bumpMat[kStages][4];
    float bumpLum[kStages][4];    // scale, offset
    float tfactor[4];
    float fogColor[4];
    float fog[4];                 // start, end, density, table mode
    int32_t misc[4];              // alpha func (8 = always), alpha reference 0-255, specular add, fog: 0 / 1 vertex / 2 table
    int32_t program[4];           // x: the game's pixel shader (0: the stage cascade)
};
static_assert(sizeof(FragmentUniforms) == 5 * 8 * 16 + 5 * 16, "std140 layout of ff.frag");
// The stage program from the stage states [stage][32], TEXTUREFACTOR & co. from the render states.
void FillFragment(const uint32_t (*tss)[TSS_COUNT], const uint32_t* rs, uint32_t boundMask, FragmentUniforms& out);

// The stages that sample a shadow map as the game's receivers do (ZRenderD3D::SetProjectedLight): a render-target
// texture (bit i of `targetMask`) at camera-space positions through a projected texture transform.
uint32_t ShadowMapStages(const uint32_t (*tss)[TSS_COUNT], uint32_t targetMask);

// ff.frag specialized (its constant_id 0-42, see there) for the stage program in `u`; false when stages past 3 are
// in use (then the generic shader).
constexpr int kFragmentSpecs = 43;
bool FragmentSpecialization(const FragmentUniforms& u, int32_t* out);  // (kFragmentSpecs values)
// Sets the default values of a SPIR-V module's specialization constants (constant_id i = values[i]) - the driver then
// compiles that combination as constants. False when the module is not SPIR-V.
bool SpecializeSpirv(uint32_t* words, size_t count, const int32_t* values, int n);

}  // namespace vk8
