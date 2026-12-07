#pragma once
// Renderer=Vulkan: Direct3D 8 (as the game's D3D renderer uses it) on SDL3 GPU. The game's own renderer code stays as
// it is; Direct3DCreate8 hands it these objects instead of d3d8.dll's. Draws are recorded per batch and replayed after
// one copy pass for everything the batch uploads (SDL GPU allows no copies inside a render pass).
#include "engine/drawing/_wintel/renderd3d/d3d8api.h"
#include "modern/vulkan/ffstate.h"
#include <SDL3/SDL.h>
#include <array>
#include <map>
#include <unordered_map>
#include <vector>

namespace vk8 {

constexpr HRESULT kInvalidCall = static_cast<HRESULT>(0x8876086c), kNotAvailable = static_cast<HRESULT>(0x8876086a);

// DllMain: with [ReContracts] Renderer=Vulkan the exe's Direct3DCreate8 import (0x70d464) leads here.
void InstallVulkanRenderer();
// Our IDirect3D8 (what the import slot leads to with Renderer=Vulkan; the self-tests make their own).
IDirect3D8* __stdcall Direct3DCreate8(UINT sdkVersion);
// The graphics menu's resolution of the display's width made the display's mode (InstallVulkanRenderer).
void OfferDisplayMode();
// VulkanTrace for the coming frame (test aids, any thread): its draws and clears logged.
void TraceNextFrame();

// --- the fixed-function vertex program (ff.vert, std140) ------------------------------------------------------------
struct alignas(16) VertexLight {
    float diffuse[4], specular[4], ambient[4];
    float position[4];     // view space; w: type (1 point, 2 spot, 3 directional)
    float direction[4];    // view space; w: range
    float attenuation[4];  // a0, a1, a2, falloff
    float spot[4];         // cos(theta / 2), cos(phi / 2)
};
struct alignas(16) VertexUniforms {
    float wvp[16], wv[16], normalMatrix[16], texMatrix[4][16];
    float viewport[4], depthRange[4];
    int32_t flags[4];      // kFlag*, vertex fog mode, light count, material sources (2 bits each)
    int32_t texGen[4][4];  // per stage: coordinate set, generation, transform count | projected << 8, set components
    float fog[4], ambient[4];
    float material[5][4];  // diffuse, ambient, specular, emissive, (power)
    VertexLight lights[kLights];
    int32_t program[4];    // x: the game's vertex shader (0: fixed function), y: its D3DCOLOR input registers
    float c[96][4];        // its constants (pushed only with a shader)
};
static_assert(sizeof(VertexUniforms) == 3120, "std140 layout of ff.vert");
constexpr uint32_t kFixedVertexUniforms = 1584;  // (without the constants)
enum VertexFlag : int32_t {
    kPretransformed = 1, kLighting = 2, kNormalize = 4, kSpecular = 8, kLocalViewer = 16, kColorVertex = 32,
    kHasNormal = 64, kHasDiffuse = 128, kHasSpecular = 256, kRangeFog = 512
};

// The device state the programs are made from (D3D8 numbering).
struct State {
    uint32_t rs[RS_COUNT];
    uint32_t tss[kStages][TSS_COUNT];
    D3DMATRIX world, view, projection, texture[kStages];
    D3DVIEWPORT8 viewport;
    D3DMATERIAL8 material;
    D3DLIGHT8 lights[kLights];
    bool lightOn[kLights];
};
void DefaultState(State& s, bool depth);
// The vertex program of a draw with this FVF.
void FillVertex(const State& s, uint32_t fvf, VertexUniforms& out);
// D3D8 sampler states of a stage as one key (see Core::Sampler).
uint64_t SamplerKey(const uint32_t* tss, int anisotropyOverride);

// --- resources ------------------------------------------------------------------------------------------------------
class Device;

// A texture's or standalone surface's pixels: the GPU texture and, for what the game locks, a copy in D3D layout.
struct Image {
    D3DFORMAT format = D3DFMT_UNKNOWN;
    TextureFormat gpuFormat{};
    UINT width = 0, height = 0, levels = 1;
    DWORD usage = 0;
    D3DPOOL pool = D3DPOOL_DEFAULT;
    bool depth = false;
    SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* gpu = nullptr;   // sampled / resolved
    SDL_GPUTexture* msaa = nullptr;  // the multisampled target resolved into gpu
    std::vector<std::vector<uint8_t>> shadow;  // per level, as the game wrote it
    uint32_t usedSerial = 0;         // the last batch that drew with it
    uint32_t lockedLevels = 0, readOnly = 0;

    bool Create(D3DFORMAT f, UINT w, UINT h, UINT l, DWORD u, D3DPOOL p, SDL_GPUSampleCount s);
    void Destroy();
    UINT Width(UINT level) const { return width >> level ? width >> level : 1; }
    UINT Height(UINT level) const { return height >> level ? height >> level : 1; }
    UINT Pitch(UINT level) const;
    UINT Rows(UINT level) const;  // rows of texels, or of 4x4 blocks
    HRESULT Lock(UINT level, D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags);
    HRESULT Unlock(UINT level);
    SDL_GPUTexture* Target() const { return msaa ? msaa : gpu; }
};

class Texture;

class Surface final : public IDirect3DSurface8 {
public:
    Surface(Device* device, Texture* container, Image* image, UINT level);  // a texture's level (counted by it)
    Surface(Device* device);                                               // standalone: owns `own`
    ~Surface();
    HRESULT __stdcall QueryInterface(REFIID, void**) override;
    ULONG __stdcall AddRef() override;
    ULONG __stdcall Release() override;
    HRESULT __stdcall GetDevice(IDirect3DDevice8** device) override;
    HRESULT __stdcall SetPrivateData(REFGUID, const void*, DWORD, DWORD) override { return E_NOTIMPL; }
    HRESULT __stdcall GetPrivateData(REFGUID, void*, DWORD*) override { return E_NOTIMPL; }
    HRESULT __stdcall FreePrivateData(REFGUID) override { return E_NOTIMPL; }
    HRESULT __stdcall GetContainer(REFIID iid, void** container) override;
    HRESULT __stdcall GetDesc(D3DSURFACE_DESC8* desc) override;
    HRESULT __stdcall LockRect(D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) override;
    HRESULT __stdcall UnlockRect() override;

    Device* m_device;
    Texture* m_container;
    Image* m_image;
    UINT m_level;
    Image m_own;
    ULONG m_refs = 1;
};

class Texture final : public IDirect3DTexture8 {
public:
    explicit Texture(Device* device) : m_device(device) {}
    ~Texture();
    HRESULT __stdcall QueryInterface(REFIID, void**) override;
    ULONG __stdcall AddRef() override { return ++m_refs; }
    ULONG __stdcall Release() override;
    HRESULT __stdcall GetDevice(IDirect3DDevice8** device) override;
    HRESULT __stdcall SetPrivateData(REFGUID, const void*, DWORD, DWORD) override { return E_NOTIMPL; }
    HRESULT __stdcall GetPrivateData(REFGUID, void*, DWORD*) override { return E_NOTIMPL; }
    HRESULT __stdcall FreePrivateData(REFGUID) override { return E_NOTIMPL; }
    DWORD __stdcall SetPriority(DWORD) override { return 0; }
    DWORD __stdcall GetPriority() override { return 0; }
    void __stdcall PreLoad() override {}
    D3DRESOURCETYPE __stdcall GetType() override { return D3DRTYPE_TEXTURE; }
    DWORD __stdcall SetLOD(DWORD) override { return 0; }
    DWORD __stdcall GetLOD() override { return 0; }
    DWORD __stdcall GetLevelCount() override { return m_image.levels; }
    HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) override;
    HRESULT __stdcall GetSurfaceLevel(UINT level, IDirect3DSurface8** surface) override;
    HRESULT __stdcall LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) override;
    HRESULT __stdcall UnlockRect(UINT level) override;
    HRESULT __stdcall AddDirtyRect(const RECT*) override { return D3D_OK; }

    Device* m_device;
    Image m_image;
    std::vector<Surface*> m_levels;
    ULONG m_refs = 1;
};

// Vertex and index buffers: a copy in memory (what Lock hands out); static ones also live on the GPU, dynamic ones
// are streamed with each draw.
struct BufferData {
    UINT size = 0;
    DWORD usage = 0, fvf = 0;
    D3DFORMAT format = D3DFMT_UNKNOWN;
    D3DPOOL pool = D3DPOOL_DEFAULT;
    std::vector<uint8_t> shadow;
    SDL_GPUBuffer* gpu = nullptr;
    UINT dirtyLo = 0, dirtyHi = 0;
    uint32_t usedSerial = 0;
    UINT lockLo = 0, lockHi = 0;  // the range locked (dirty once unlocked)
    bool Streamed() const { return gpu == nullptr; }
    HRESULT Lock(UINT offset, UINT size, BYTE** data, DWORD flags);
    HRESULT Unlock();
};

template <class I> class Buffer final : public I {
public:
    explicit Buffer(Device* device) : m_device(device) {}
    ~Buffer();
    HRESULT __stdcall QueryInterface(REFIID, void**) override;
    ULONG __stdcall AddRef() override { return ++m_refs; }
    ULONG __stdcall Release() override {
        ULONG n = --m_refs;
        if (!n) delete this;
        return n;
    }
    HRESULT __stdcall GetDevice(IDirect3DDevice8** device) override;
    HRESULT __stdcall SetPrivateData(REFGUID, const void*, DWORD, DWORD) override { return E_NOTIMPL; }
    HRESULT __stdcall GetPrivateData(REFGUID, void*, DWORD*) override { return E_NOTIMPL; }
    HRESULT __stdcall FreePrivateData(REFGUID) override { return E_NOTIMPL; }
    DWORD __stdcall SetPriority(DWORD) override { return 0; }
    DWORD __stdcall GetPriority() override { return 0; }
    void __stdcall PreLoad() override {}
    D3DRESOURCETYPE __stdcall GetType() override;
    HRESULT __stdcall Lock(UINT offset, UINT size, BYTE** data, DWORD flags) override { return m_data.Lock(offset, size, data, flags); }
    HRESULT __stdcall Unlock() override { return m_data.Unlock(); }
    HRESULT __stdcall GetDesc(typename std::conditional<std::is_same<I, IDirect3DVertexBuffer8>::value, D3DVERTEXBUFFER_DESC,
                                                        D3DINDEXBUFFER_DESC>::type* desc) override;

    Device* m_device;
    BufferData m_data;
    ULONG m_refs = 1;
};
bool CreateBuffer(BufferData& b, UINT length, DWORD usage, D3DPOOL pool, bool index);
using VertexBuffer = Buffer<IDirect3DVertexBuffer8>;
using IndexBuffer = Buffer<IDirect3DIndexBuffer8>;

// --- the GPU side: one SDL GPU device for the process, the batch being recorded -----------------------------------
struct DrawCmd {
    SDL_GPUGraphicsPipeline* pipeline;
    SDL_GPUBuffer* vertexBuffer;  // null: the batch's stream buffer
    uint32_t vertexOffset;
    SDL_GPUBuffer* indexBuffer;   // null with indexSize: the stream buffer
    uint32_t indexOffset;
    uint8_t indexSize;            // 0: not indexed, 2 or 4
    uint8_t stencilRef;
    int32_t vertexUniforms, fragmentUniforms;  // offsets into Core::uniforms, -1: as pushed before
    uint32_t vertexSize;                       // bytes of vertex uniforms pushed (without a shader: no constants)
    SDL_GPUTextureSamplerBinding textures[kSamplers];
    SDL_GPUViewport viewport;
    SDL_Rect scissor;
    uint32_t count, first;
    int32_t baseVertex;
};
struct PassCmd {
    SDL_GPUTexture *color, *resolve, *depth;
    SDL_GPULoadOp colorLoad, depthLoad, stencilLoad;
    SDL_FColor clearColor;
    float clearDepth;
    uint8_t clearStencil;
    size_t firstDraw;
};
struct Upload {
    SDL_GPUTransferBuffer* from;  // null: the batch's transfer buffer
    SDL_GPUBuffer* buffer;    // or:
    SDL_GPUTexture* texture;
    uint32_t level, width, height;
    uint32_t source, size;    // in the transfer buffer
    uint32_t destination;     // buffer offset
};

struct Core {
    SDL_GPUDevice* gpu = nullptr;
    SDL_Window* window = nullptr;
    HWND hwnd = nullptr;
    SDL_GPUShader *vertexShader = nullptr, *fragmentShader = nullptr;
    SDL_GPUTexture* white = nullptr;
    SDL_GPUTexture* ramp = nullptr;                 // the gamma ramp (256 x 1), null: none set (identity)
    SDL_GPUGraphicsPipeline* presentPipeline = nullptr;  // upscale / sharpen / gamma into the swapchain
    SDL_GPUTextureFormat presentFormat{};                // the swapchain format the pipeline was made for
    SDL_GPUShader* presentVertex = nullptr;
    SDL_GPUShader* presentFragment = nullptr;
    void SetRamp(const D3DGAMMARAMP& ramp);
    // mode: 0 linear, 1 bicubic, 2 CAS, 3 FXAA; sharpness 0..1; gamma applies the ramp (or is ignored if none).
    bool PresentPass(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* swapchain, SDL_GPUTexture* back, UINT backWidth,
                     UINT backHeight, const SDL_GPUViewport& place, int mode, float sharpness, bool gamma);
    SDL_GPUBuffer* defaults = nullptr;  // the one vertex attributes an FVF lacks read
    SDL_GPUTextureFormat depthFormat = SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT;
    struct KeyHash { size_t operator()(const PipelineKey& k) const { return HashKey(k); } };
    std::unordered_map<PipelineKey, SDL_GPUGraphicsPipeline*, KeyHash> pipelines;
    std::unordered_map<uint64_t, SDL_GPUSampler*> samplers;
    SDL_GPUCommandBuffer* cmd = nullptr;

    // The batch being recorded.
    uint32_t serial = 1;
    std::vector<PassCmd> passes;
    std::vector<DrawCmd> draws;
    std::vector<uint8_t> uniforms;
    std::vector<Upload> uploads;
    std::vector<SDL_GPUTexture*> deadTextures;  // released once the batch is replayed
    std::vector<SDL_GPUBuffer*> deadBuffers;
    std::vector<SDL_GPUTransferBuffer*> deadTransfers;
    SDL_GPUTransferBuffer* transfer = nullptr;  // streamed vertices / indices from the front, uploads from the back
    SDL_GPUBuffer* stream = nullptr;
    uint8_t* mapped = nullptr;
    uint32_t streamUsed = 0, uploadUsed = 0;
    static constexpr uint32_t kTransferSize = 8 << 20;
    bool uniformsValid = false;  // what the last recorded draw pushed (again with each pass)
    VertexUniforms lastVertex;
    uint32_t lastVertexSize = 0;
    FragmentUniforms lastFragment;
    uint32_t frames = 0, flushes = 0, presented = 0;
    Uint64 recordTicks = 0, replayTicks = 0, waitTicks = 0, drawCount = 0;  // (the fps line: where the time goes)
    struct Timed {
        Uint64& sum;
        Uint64 start = SDL_GetPerformanceCounter();
        ~Timed() { sum += SDL_GetPerformanceCounter() - start; }
    };

    bool Open(HWND window);
    bool Claim(HWND window, SDL_GPUPresentMode mode);  // (the swapchain follows the window's size)
    void Unclaim();
    SDL_GPUPresentMode presentMode = SDL_GPU_PRESENTMODE_VSYNC;
    Uint32 swapchainWidth = 0, swapchainHeight = 0;
    SDL_GPUCommandBuffer* Cmd();
    // Room in the transfer buffer: a stream offset (16-aligned) or an upload offset; may replay the batch first.
    uint32_t Stream(const void* data, uint32_t size);
    uint8_t* StreamSpace(uint32_t size, uint32_t* offset);
    // Room for one draw's streams together (its vertices, then its indices): the batch submitted first when they do
    // not both fit, so that no overflow between them leaves the vertices behind in the batch before.
    void ReserveStream(uint32_t size);
    uint8_t* UploadSpace(uint32_t size, uint32_t* offset);
    void Flush();          // replays the batch (submits nothing)
    void Submit(bool wait);
    void PushUniforms(const VertexUniforms& vertex, uint32_t vertexSize, const FragmentUniforms& fragment, DrawCmd& draw);
    void UploadImage(Image* image, UINT level);
    void UploadBuffer(BufferData* buffer, UINT offset, UINT size);
    void Readback(Image* image, UINT level);
    SDL_GPUGraphicsPipeline* Pipeline(const PipelineKey& key, const VertexLayout& layout);
    // The ff.frag specialized for this stage program (an index into fragmentShaders; 0: the generic shader).
    uint16_t FragmentVariant(const FragmentUniforms& u);
    std::vector<SDL_GPUShader*> fragmentShaders;
    std::map<std::array<int32_t, kFragmentSpecs>, uint16_t> fragmentVariants;
    SDL_GPUSampler* Sampler(uint64_t key);
    void Release(SDL_GPUTexture* t) { if (t) deadTextures.push_back(t); }
    void Release(SDL_GPUBuffer* b) { if (b) deadBuffers.push_back(b); }
};
Core& GetCore();

// --- the device -----------------------------------------------------------------------------------------------------
class Direct3D final : public IDirect3D8 {
public:
    HRESULT __stdcall QueryInterface(REFIID, void**) override;
    ULONG __stdcall AddRef() override { return ++m_refs; }
    ULONG __stdcall Release() override;
    HRESULT __stdcall RegisterSoftwareDevice(void*) override { return kInvalidCall; }
    UINT __stdcall GetAdapterCount() override { return 1; }
    HRESULT __stdcall GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER8* identifier) override;
    UINT __stdcall GetAdapterModeCount(UINT adapter) override;
    HRESULT __stdcall EnumAdapterModes(UINT adapter, UINT mode, D3DDISPLAYMODE* displayMode) override;
    HRESULT __stdcall GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* displayMode) override;
    HRESULT __stdcall CheckDeviceType(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, BOOL) override { return D3D_OK; }
    HRESULT __stdcall CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, DWORD usage,
                                        D3DRESOURCETYPE resourceType, D3DFORMAT checkFormat) override;
    HRESULT __stdcall CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT surfaceFormat, BOOL windowed,
                                                 D3DMULTISAMPLE_TYPE multiSample) override;
    HRESULT __stdcall CheckDepthStencilMatch(UINT, D3DDEVTYPE, D3DFORMAT, D3DFORMAT, D3DFORMAT) override { return D3D_OK; }
    HRESULT __stdcall GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS8* caps) override;
    HMONITOR __stdcall GetAdapterMonitor(UINT) override;
    HRESULT __stdcall CreateDevice(UINT adapter, D3DDEVTYPE type, HWND focusWindow, DWORD behaviorFlags,
                                   D3DPRESENT_PARAMETERS8* parameters, IDirect3DDevice8** device) override;
    ULONG m_refs = 1;
};
void FillCaps(D3DCAPS8& caps);

class Device final : public IDirect3DDevice8 {
public:
    Device(Direct3D* d3d, HWND window, DWORD behavior);
    ~Device();
    bool Init(D3DPRESENT_PARAMETERS8* parameters);
    // IUnknown
    HRESULT __stdcall QueryInterface(REFIID, void**) override;
    ULONG __stdcall AddRef() override { return ++m_refs; }
    ULONG __stdcall Release() override;
    // IDirect3DDevice8
    HRESULT __stdcall TestCooperativeLevel() override { return D3D_OK; }
    UINT __stdcall GetAvailableTextureMem() override { return 512u << 20; }
    HRESULT __stdcall ResourceManagerDiscardBytes(DWORD) override { return D3D_OK; }
    HRESULT __stdcall GetDirect3D(IDirect3D8** d3d) override;
    HRESULT __stdcall GetDeviceCaps(D3DCAPS8* caps) override;
    HRESULT __stdcall GetDisplayMode(D3DDISPLAYMODE* mode) override;
    HRESULT __stdcall GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) override;
    HRESULT __stdcall SetCursorProperties(UINT, UINT, IDirect3DSurface8*) override { return D3D_OK; }
    void __stdcall SetCursorPosition(UINT, UINT, DWORD) override {}
    BOOL __stdcall ShowCursor(BOOL) override { return FALSE; }
    HRESULT __stdcall CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS8*, IDirect3DSwapChain8**) override;
    HRESULT __stdcall Reset(D3DPRESENT_PARAMETERS8* parameters) override;
    HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* dirty) override;
    HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** backBuffer) override;
    HRESULT __stdcall GetRasterStatus(D3DRASTER_STATUS* status) override;
    void __stdcall SetGammaRamp(DWORD flags, const D3DGAMMARAMP* ramp) override;
    void __stdcall GetGammaRamp(D3DGAMMARAMP* ramp) override;
    HRESULT __stdcall CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                    IDirect3DTexture8** texture) override;
    HRESULT __stdcall CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture8**) override;
    HRESULT __stdcall CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture8**) override;
    HRESULT __stdcall CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool,
                                         IDirect3DVertexBuffer8** buffer) override;
    HRESULT __stdcall CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                        IDirect3DIndexBuffer8** buffer) override;
    HRESULT __stdcall CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multiSample,
                                         BOOL lockable, IDirect3DSurface8** surface) override;
    HRESULT __stdcall CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multiSample,
                                                IDirect3DSurface8** surface) override;
    HRESULT __stdcall CreateImageSurface(UINT width, UINT height, D3DFORMAT format, IDirect3DSurface8** surface) override;
    HRESULT __stdcall CopyRects(IDirect3DSurface8* source, const RECT* rects, UINT count, IDirect3DSurface8* destination,
                                const POINT* points) override;
    HRESULT __stdcall UpdateTexture(IDirect3DBaseTexture8* source, IDirect3DBaseTexture8* destination) override;
    HRESULT __stdcall GetFrontBuffer(IDirect3DSurface8* destination) override;
    HRESULT __stdcall SetRenderTarget(IDirect3DSurface8* renderTarget, IDirect3DSurface8* depthStencil) override;
    HRESULT __stdcall GetRenderTarget(IDirect3DSurface8** renderTarget) override;
    HRESULT __stdcall GetDepthStencilSurface(IDirect3DSurface8** depthStencil) override;
    HRESULT __stdcall BeginScene() override { return D3D_OK; }
    HRESULT __stdcall EndScene() override { return D3D_OK; }
    HRESULT __stdcall Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) override;
    HRESULT __stdcall SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* matrix) override;
    HRESULT __stdcall GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* matrix) override;
    HRESULT __stdcall MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* matrix) override;
    HRESULT __stdcall SetViewport(const D3DVIEWPORT8* viewport) override;
    HRESULT __stdcall GetViewport(D3DVIEWPORT8* viewport) override;
    HRESULT __stdcall SetMaterial(const D3DMATERIAL8* material) override;
    HRESULT __stdcall GetMaterial(D3DMATERIAL8* material) override;
    HRESULT __stdcall SetLight(DWORD index, const D3DLIGHT8* light) override;
    HRESULT __stdcall GetLight(DWORD index, D3DLIGHT8* light) override;
    HRESULT __stdcall LightEnable(DWORD index, BOOL enable) override;
    HRESULT __stdcall GetLightEnable(DWORD index, BOOL* enable) override;
    HRESULT __stdcall SetClipPlane(DWORD, const float*) override { return D3D_OK; }
    HRESULT __stdcall GetClipPlane(DWORD, float*) override { return kInvalidCall; }
    HRESULT __stdcall SetRenderState(DWORD state, DWORD value) override;
    HRESULT __stdcall GetRenderState(DWORD state, DWORD* value) override;
    HRESULT __stdcall BeginStateBlock() override { return kInvalidCall; }
    HRESULT __stdcall EndStateBlock(DWORD*) override { return kInvalidCall; }
    HRESULT __stdcall ApplyStateBlock(DWORD) override { return kInvalidCall; }
    HRESULT __stdcall CaptureStateBlock(DWORD) override { return kInvalidCall; }
    HRESULT __stdcall DeleteStateBlock(DWORD) override { return kInvalidCall; }
    HRESULT __stdcall CreateStateBlock(D3DSTATEBLOCKTYPE, DWORD*) override { return kInvalidCall; }
    HRESULT __stdcall SetClipStatus(const D3DCLIPSTATUS8*) override { return D3D_OK; }
    HRESULT __stdcall GetClipStatus(D3DCLIPSTATUS8*) override { return kInvalidCall; }
    HRESULT __stdcall GetTexture(DWORD stage, IDirect3DBaseTexture8** texture) override;
    HRESULT __stdcall SetTexture(DWORD stage, IDirect3DBaseTexture8* texture) override;
    HRESULT __stdcall GetTextureStageState(DWORD stage, DWORD type, DWORD* value) override;
    HRESULT __stdcall SetTextureStageState(DWORD stage, DWORD type, DWORD value) override;
    HRESULT __stdcall ValidateDevice(DWORD* passes) override;
    HRESULT __stdcall GetInfo(DWORD, void*, DWORD) override { return S_FALSE; }
    HRESULT __stdcall SetPaletteEntries(UINT, const PALETTEENTRY*) override { return D3D_OK; }
    HRESULT __stdcall GetPaletteEntries(UINT, PALETTEENTRY*) override { return kInvalidCall; }
    HRESULT __stdcall SetCurrentTexturePalette(UINT) override { return D3D_OK; }
    HRESULT __stdcall GetCurrentTexturePalette(UINT*) override { return kInvalidCall; }
    HRESULT __stdcall DrawPrimitive(D3DPRIMITIVETYPE type, UINT startVertex, UINT count) override;
    HRESULT __stdcall DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT startIndex,
                                           UINT count) override;
    HRESULT __stdcall DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride) override;
    HRESULT __stdcall DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertexCount, UINT count,
                                             const void* indices, D3DFORMAT indexFormat, const void* vertices,
                                             UINT stride) override;
    HRESULT __stdcall ProcessVertices(UINT, UINT, UINT, IDirect3DVertexBuffer8*, DWORD) override { return kInvalidCall; }
    HRESULT __stdcall CreateVertexShader(const DWORD* declaration, const DWORD* function, DWORD* handle, DWORD usage) override;
    HRESULT __stdcall SetVertexShader(DWORD handle) override;
    HRESULT __stdcall GetVertexShader(DWORD* handle) override;
    HRESULT __stdcall DeleteVertexShader(DWORD) override { return D3D_OK; }
    HRESULT __stdcall SetVertexShaderConstant(DWORD reg, const void* data, DWORD count) override;
    HRESULT __stdcall GetVertexShaderConstant(DWORD, void*, DWORD) override { return kInvalidCall; }
    HRESULT __stdcall GetVertexShaderDeclaration(DWORD, void*, DWORD*) override { return kInvalidCall; }
    HRESULT __stdcall GetVertexShaderFunction(DWORD, void*, DWORD*) override { return kInvalidCall; }
    HRESULT __stdcall SetStreamSource(UINT stream, IDirect3DVertexBuffer8* buffer, UINT stride) override;
    HRESULT __stdcall GetStreamSource(UINT stream, IDirect3DVertexBuffer8** buffer, UINT* stride) override;
    HRESULT __stdcall SetIndices(IDirect3DIndexBuffer8* buffer, UINT baseVertex) override;
    HRESULT __stdcall GetIndices(IDirect3DIndexBuffer8** buffer, UINT* baseVertex) override;
    HRESULT __stdcall CreatePixelShader(const DWORD* function, DWORD* handle) override;
    HRESULT __stdcall SetPixelShader(DWORD handle) override;
    HRESULT __stdcall GetPixelShader(DWORD* handle) override;
    HRESULT __stdcall DeletePixelShader(DWORD) override { return D3D_OK; }
    HRESULT __stdcall SetPixelShaderConstant(DWORD, const void*, DWORD) override { return D3D_OK; }
    HRESULT __stdcall GetPixelShaderConstant(DWORD, void*, DWORD) override { return kInvalidCall; }
    HRESULT __stdcall GetPixelShaderFunction(DWORD, void*, DWORD*) override { return kInvalidCall; }
    HRESULT __stdcall DrawRectPatch(UINT, const float*, const void*) override { return kInvalidCall; }
    HRESULT __stdcall DrawTriPatch(UINT, const float*, const void*) override { return kInvalidCall; }
    HRESULT __stdcall DeletePatch(UINT) override { return D3D_OK; }

    // Records a draw whose vertex / index source fields of `d` are set (D3D primitive type: fans already lists).
    void Record(uint32_t prim, DrawCmd& d);
    // A fan of n vertices (through `indices` of `size` bytes each, or 0..n-1) streamed as a list into `d`.
    void StreamFan(const void* indices, uint8_t size, uint32_t n, DrawCmd& d);
    VertexLayout Layout() const;
    bool StrideFits(uint32_t stride) const;
    void UseTarget();
    void ResetState();

    Direct3D* m_d3d;
    HWND m_window;
    DWORD m_behavior;
    ULONG m_refs = 1;
    D3DPRESENT_PARAMETERS8 m_present{};
    State m_state;
    IDirect3DBaseTexture8* m_textures[kStages] = {};
    VertexBuffer* m_stream = nullptr;
    UINT m_stride = 0;
    IndexBuffer* m_indices = nullptr;
    UINT m_baseVertex = 0;
    DWORD m_shader = 0, m_pixelShader = 0;  // an FVF code or a vertex shader handle (odd); a pixel shader program
    struct VertexShader {
        int32_t program;          // in ff.vert
        uint32_t colorRegisters;  // D3DCOLOR inputs (bits)
        VertexLayout layout;      // from its declaration: register n at location n
    };
    std::vector<VertexShader> m_vertexShaders;  // handle = index * 2 + 1
    float m_vsConstants[96][4] = {};
    Surface* m_backBuffer = nullptr;
    Surface* m_autoDepth = nullptr;
    Surface* m_target = nullptr;
    Surface* m_depth = nullptr;
    SDL_Rect m_scissor{};
    SDL_GPUPresentMode m_presentMode = SDL_GPU_PRESENTMODE_VSYNC;
    D3DGAMMARAMP m_gamma{};
};

}  // namespace vk8
