#pragma once
// Direct3D 8 interfaces as the game uses them (d3d8.dll, D3D_SDK_VERSION 120). The current Windows SDK has no d3d8.h,
// so they are declared here in vtable order; structures whose layout D3D9 kept come from d3d9types.h, the others are
// defined below. Interface pointers are only ever obtained from d3d8.dll.
#include <windows.h>
#include <unknwn.h>
#include <d3d9types.h>

struct IDirect3DDevice8;
struct IDirect3DSurface8;
struct IDirect3DBaseTexture8;
struct IDirect3DTexture8;
struct IDirect3DVolumeTexture8;
struct IDirect3DCubeTexture8;
struct IDirect3DVertexBuffer8;
struct IDirect3DIndexBuffer8;
struct IDirect3DSwapChain8;

constexpr UINT kD3DSdkVersion8 = 120;

// Constants from d3d8.h / d3d8caps.h that d3d9types.h does not carry.
constexpr HRESULT D3D_OK = S_OK;
constexpr DWORD D3DDEVCAPS_HWTRANSFORMANDLIGHT = 0x10000;
constexpr DWORD D3DCREATE_SOFTWARE_VERTEXPROCESSING = 0x20, D3DCREATE_HARDWARE_VERTEXPROCESSING = 0x40;
constexpr DWORD D3DPTEXTURECAPS_POW2 = 0x2, D3DPTEXTURECAPS_NONPOW2CONDITIONAL = 0x100, D3DPTADDRESSCAPS_BORDER = 0x8;
constexpr UINT D3DPRESENT_INTERVAL_ONE = 1, D3DPRESENT_INTERVAL_IMMEDIATE = 0x80000000;
constexpr D3DSWAPEFFECT D3DSWAPEFFECT_COPY_VSYNC = static_cast<D3DSWAPEFFECT>(4);  // removed in D3D9

typedef D3DVIEWPORT9 D3DVIEWPORT8;
typedef D3DMATERIAL9 D3DMATERIAL8;
typedef D3DLIGHT9 D3DLIGHT8;
typedef D3DCLIPSTATUS9 D3DCLIPSTATUS8;

#pragma pack(push, 4)
struct D3DCAPS8 {
    D3DDEVTYPE DeviceType;
    UINT AdapterOrdinal;
    DWORD Caps, Caps2, Caps3, PresentationIntervals, CursorCaps, DevCaps, PrimitiveMiscCaps, RasterCaps, ZCmpCaps,
        SrcBlendCaps, DestBlendCaps, AlphaCmpCaps, ShadeCaps, TextureCaps, TextureFilterCaps, CubeTextureFilterCaps,
        VolumeTextureFilterCaps, TextureAddressCaps, VolumeTextureAddressCaps, LineCaps, MaxTextureWidth,
        MaxTextureHeight, MaxVolumeExtent, MaxTextureRepeat, MaxTextureAspectRatio, MaxAnisotropy;
    float MaxVertexW, GuardBandLeft, GuardBandTop, GuardBandRight, GuardBandBottom, ExtentsAdjust;
    DWORD StencilCaps, FVFCaps, TextureOpCaps, MaxTextureBlendStages, MaxSimultaneousTextures, VertexProcessingCaps,
        MaxActiveLights, MaxUserClipPlanes, MaxVertexBlendMatrices, MaxVertexBlendMatrixIndex;
    float MaxPointSize;
    DWORD MaxPrimitiveCount, MaxVertexIndex, MaxStreams, MaxStreamStride, VertexShaderVersion, MaxVertexShaderConst,
        PixelShaderVersion;
    float MaxPixelShaderValue;
};
static_assert(sizeof(D3DCAPS8) == 0xd4, "D3DCAPS8");

struct D3DPRESENT_PARAMETERS8 {
    UINT BackBufferWidth, BackBufferHeight;
    D3DFORMAT BackBufferFormat;
    UINT BackBufferCount;
    D3DMULTISAMPLE_TYPE MultiSampleType;
    D3DSWAPEFFECT SwapEffect;
    HWND hDeviceWindow;
    BOOL Windowed, EnableAutoDepthStencil;
    D3DFORMAT AutoDepthStencilFormat;
    DWORD Flags;
    UINT FullScreen_RefreshRateInHz, FullScreen_PresentationInterval;
};
static_assert(sizeof(D3DPRESENT_PARAMETERS8) == 0x34, "D3DPRESENT_PARAMETERS8");

struct D3DADAPTER_IDENTIFIER8 {
    char Driver[512], Description[512];
    LARGE_INTEGER DriverVersion;
    DWORD VendorId, DeviceId, SubSysId, Revision;
    GUID DeviceIdentifier;
    DWORD WHQLLevel;
};

struct D3DSURFACE_DESC8 {
    D3DFORMAT Format;
    D3DRESOURCETYPE Type;
    DWORD Usage;
    D3DPOOL Pool;
    UINT Size;
    D3DMULTISAMPLE_TYPE MultiSampleType;
    UINT Width, Height;
};
#pragma pack(pop)

struct IDirect3D8 : IUnknown {
    virtual HRESULT __stdcall RegisterSoftwareDevice(void* initialize) = 0;
    virtual UINT __stdcall GetAdapterCount() = 0;
    virtual HRESULT __stdcall GetAdapterIdentifier(UINT adapter, DWORD flags, D3DADAPTER_IDENTIFIER8* identifier) = 0;
    virtual UINT __stdcall GetAdapterModeCount(UINT adapter) = 0;
    virtual HRESULT __stdcall EnumAdapterModes(UINT adapter, UINT mode, D3DDISPLAYMODE* displayMode) = 0;
    virtual HRESULT __stdcall GetAdapterDisplayMode(UINT adapter, D3DDISPLAYMODE* displayMode) = 0;
    virtual HRESULT __stdcall CheckDeviceType(UINT adapter, D3DDEVTYPE type, D3DFORMAT displayFormat,
                                              D3DFORMAT backBufferFormat, BOOL windowed) = 0;
    virtual HRESULT __stdcall CheckDeviceFormat(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat, DWORD usage,
                                                D3DRESOURCETYPE resourceType, D3DFORMAT checkFormat) = 0;
    virtual HRESULT __stdcall CheckDeviceMultiSampleType(UINT adapter, D3DDEVTYPE type, D3DFORMAT surfaceFormat,
                                                         BOOL windowed, D3DMULTISAMPLE_TYPE multiSample) = 0;
    virtual HRESULT __stdcall CheckDepthStencilMatch(UINT adapter, D3DDEVTYPE type, D3DFORMAT adapterFormat,
                                                     D3DFORMAT renderTargetFormat, D3DFORMAT depthStencilFormat) = 0;
    virtual HRESULT __stdcall GetDeviceCaps(UINT adapter, D3DDEVTYPE type, D3DCAPS8* caps) = 0;
    virtual HMONITOR __stdcall GetAdapterMonitor(UINT adapter) = 0;
    virtual HRESULT __stdcall CreateDevice(UINT adapter, D3DDEVTYPE type, HWND focusWindow, DWORD behaviorFlags,
                                           D3DPRESENT_PARAMETERS8* parameters, IDirect3DDevice8** device) = 0;
};

struct IDirect3DDevice8 : IUnknown {
    virtual HRESULT __stdcall TestCooperativeLevel() = 0;                                  // 3
    virtual UINT __stdcall GetAvailableTextureMem() = 0;
    virtual HRESULT __stdcall ResourceManagerDiscardBytes(DWORD bytes) = 0;
    virtual HRESULT __stdcall GetDirect3D(IDirect3D8** d3d) = 0;
    virtual HRESULT __stdcall GetDeviceCaps(D3DCAPS8* caps) = 0;
    virtual HRESULT __stdcall GetDisplayMode(D3DDISPLAYMODE* mode) = 0;
    virtual HRESULT __stdcall GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* parameters) = 0;
    virtual HRESULT __stdcall SetCursorProperties(UINT xHotSpot, UINT yHotSpot, IDirect3DSurface8* bitmap) = 0;  // 10
    virtual void __stdcall SetCursorPosition(UINT x, UINT y, DWORD flags) = 0;
    virtual BOOL __stdcall ShowCursor(BOOL show) = 0;
    virtual HRESULT __stdcall CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS8* parameters, IDirect3DSwapChain8** swapChain) = 0;
    virtual HRESULT __stdcall Reset(D3DPRESENT_PARAMETERS8* parameters) = 0;
    virtual HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* dirty) = 0;  // 15
    virtual HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** backBuffer) = 0;
    virtual HRESULT __stdcall GetRasterStatus(D3DRASTER_STATUS* status) = 0;
    virtual void __stdcall SetGammaRamp(DWORD flags, const D3DGAMMARAMP* ramp) = 0;
    virtual void __stdcall GetGammaRamp(D3DGAMMARAMP* ramp) = 0;
    virtual HRESULT __stdcall CreateTexture(UINT width, UINT height, UINT levels, DWORD usage, D3DFORMAT format,
                                            D3DPOOL pool, IDirect3DTexture8** texture) = 0;  // 20
    virtual HRESULT __stdcall CreateVolumeTexture(UINT width, UINT height, UINT depth, UINT levels, DWORD usage,
                                                  D3DFORMAT format, D3DPOOL pool, IDirect3DVolumeTexture8** texture) = 0;
    virtual HRESULT __stdcall CreateCubeTexture(UINT edge, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                                IDirect3DCubeTexture8** texture) = 0;
    virtual HRESULT __stdcall CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool,
                                                 IDirect3DVertexBuffer8** buffer) = 0;
    virtual HRESULT __stdcall CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                                IDirect3DIndexBuffer8** buffer) = 0;
    virtual HRESULT __stdcall CreateRenderTarget(UINT width, UINT height, D3DFORMAT format, D3DMULTISAMPLE_TYPE multiSample,
                                                 BOOL lockable, IDirect3DSurface8** surface) = 0;  // 25
    virtual HRESULT __stdcall CreateDepthStencilSurface(UINT width, UINT height, D3DFORMAT format,
                                                        D3DMULTISAMPLE_TYPE multiSample, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall CreateImageSurface(UINT width, UINT height, D3DFORMAT format, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall CopyRects(IDirect3DSurface8* source, const RECT* rects, UINT count,
                                        IDirect3DSurface8* destination, const POINT* points) = 0;
    virtual HRESULT __stdcall UpdateTexture(IDirect3DBaseTexture8* source, IDirect3DBaseTexture8* destination) = 0;
    virtual HRESULT __stdcall GetFrontBuffer(IDirect3DSurface8* destination) = 0;  // 30
    virtual HRESULT __stdcall SetRenderTarget(IDirect3DSurface8* renderTarget, IDirect3DSurface8* depthStencil) = 0;
    virtual HRESULT __stdcall GetRenderTarget(IDirect3DSurface8** renderTarget) = 0;
    virtual HRESULT __stdcall GetDepthStencilSurface(IDirect3DSurface8** depthStencil) = 0;
    virtual HRESULT __stdcall BeginScene() = 0;
    virtual HRESULT __stdcall EndScene() = 0;  // 35
    virtual HRESULT __stdcall Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) = 0;
    virtual HRESULT __stdcall SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* matrix) = 0;
    virtual HRESULT __stdcall GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* matrix) = 0;
    virtual HRESULT __stdcall MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* matrix) = 0;
    virtual HRESULT __stdcall SetViewport(const D3DVIEWPORT8* viewport) = 0;  // 40
    virtual HRESULT __stdcall GetViewport(D3DVIEWPORT8* viewport) = 0;
    virtual HRESULT __stdcall SetMaterial(const D3DMATERIAL8* material) = 0;
    virtual HRESULT __stdcall GetMaterial(D3DMATERIAL8* material) = 0;
    virtual HRESULT __stdcall SetLight(DWORD index, const D3DLIGHT8* light) = 0;
    virtual HRESULT __stdcall GetLight(DWORD index, D3DLIGHT8* light) = 0;  // 45
    virtual HRESULT __stdcall LightEnable(DWORD index, BOOL enable) = 0;
    virtual HRESULT __stdcall GetLightEnable(DWORD index, BOOL* enable) = 0;
    virtual HRESULT __stdcall SetClipPlane(DWORD index, const float* plane) = 0;
    virtual HRESULT __stdcall GetClipPlane(DWORD index, float* plane) = 0;
    virtual HRESULT __stdcall SetRenderState(DWORD state, DWORD value) = 0;  // 50 (D3D8 render state numbers)
    virtual HRESULT __stdcall GetRenderState(DWORD state, DWORD* value) = 0;
    virtual HRESULT __stdcall BeginStateBlock() = 0;
    virtual HRESULT __stdcall EndStateBlock(DWORD* token) = 0;
    virtual HRESULT __stdcall ApplyStateBlock(DWORD token) = 0;
    virtual HRESULT __stdcall CaptureStateBlock(DWORD token) = 0;  // 55
    virtual HRESULT __stdcall DeleteStateBlock(DWORD token) = 0;
    virtual HRESULT __stdcall CreateStateBlock(D3DSTATEBLOCKTYPE type, DWORD* token) = 0;
    virtual HRESULT __stdcall SetClipStatus(const D3DCLIPSTATUS8* status) = 0;
    virtual HRESULT __stdcall GetClipStatus(D3DCLIPSTATUS8* status) = 0;
    virtual HRESULT __stdcall GetTexture(DWORD stage, IDirect3DBaseTexture8** texture) = 0;  // 60
    virtual HRESULT __stdcall SetTexture(DWORD stage, IDirect3DBaseTexture8* texture) = 0;
    virtual HRESULT __stdcall GetTextureStageState(DWORD stage, DWORD type, DWORD* value) = 0;
    virtual HRESULT __stdcall SetTextureStageState(DWORD stage, DWORD type, DWORD value) = 0;  // D3D8 numbers (incl. sampler states)
    virtual HRESULT __stdcall ValidateDevice(DWORD* passes) = 0;
    virtual HRESULT __stdcall GetInfo(DWORD id, void* info, DWORD size) = 0;  // 65
    virtual HRESULT __stdcall SetPaletteEntries(UINT palette, const PALETTEENTRY* entries) = 0;
    virtual HRESULT __stdcall GetPaletteEntries(UINT palette, PALETTEENTRY* entries) = 0;
    virtual HRESULT __stdcall SetCurrentTexturePalette(UINT palette) = 0;
    virtual HRESULT __stdcall GetCurrentTexturePalette(UINT* palette) = 0;
    virtual HRESULT __stdcall DrawPrimitive(D3DPRIMITIVETYPE type, UINT startVertex, UINT count) = 0;  // 70
    virtual HRESULT __stdcall DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT startIndex,
                                                   UINT count) = 0;
    virtual HRESULT __stdcall DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride) = 0;
    virtual HRESULT __stdcall DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertexCount, UINT count,
                                                     const void* indices, D3DFORMAT indexFormat, const void* vertices,
                                                     UINT stride) = 0;
    virtual HRESULT __stdcall ProcessVertices(UINT sourceStart, UINT destinationIndex, UINT count,
                                              IDirect3DVertexBuffer8* destination, DWORD flags) = 0;
    virtual HRESULT __stdcall CreateVertexShader(const DWORD* declaration, const DWORD* function, DWORD* handle,
                                                 DWORD usage) = 0;  // 75
    virtual HRESULT __stdcall SetVertexShader(DWORD handle) = 0;  // a shader handle or an FVF code
    virtual HRESULT __stdcall GetVertexShader(DWORD* handle) = 0;
    virtual HRESULT __stdcall DeleteVertexShader(DWORD handle) = 0;
    virtual HRESULT __stdcall SetVertexShaderConstant(DWORD reg, const void* data, DWORD count) = 0;
    virtual HRESULT __stdcall GetVertexShaderConstant(DWORD reg, void* data, DWORD count) = 0;  // 80
    virtual HRESULT __stdcall GetVertexShaderDeclaration(DWORD handle, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall GetVertexShaderFunction(DWORD handle, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall SetStreamSource(UINT stream, IDirect3DVertexBuffer8* buffer, UINT stride) = 0;
    virtual HRESULT __stdcall GetStreamSource(UINT stream, IDirect3DVertexBuffer8** buffer, UINT* stride) = 0;
    virtual HRESULT __stdcall SetIndices(IDirect3DIndexBuffer8* buffer, UINT baseVertex) = 0;  // 85
    virtual HRESULT __stdcall GetIndices(IDirect3DIndexBuffer8** buffer, UINT* baseVertex) = 0;
    virtual HRESULT __stdcall CreatePixelShader(const DWORD* function, DWORD* handle) = 0;
    virtual HRESULT __stdcall SetPixelShader(DWORD handle) = 0;
    virtual HRESULT __stdcall GetPixelShader(DWORD* handle) = 0;
    virtual HRESULT __stdcall DeletePixelShader(DWORD handle) = 0;  // 90
    virtual HRESULT __stdcall SetPixelShaderConstant(DWORD reg, const void* data, DWORD count) = 0;
    virtual HRESULT __stdcall GetPixelShaderConstant(DWORD reg, void* data, DWORD count) = 0;
    virtual HRESULT __stdcall GetPixelShaderFunction(DWORD handle, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall DrawRectPatch(UINT handle, const float* segments, const void* info) = 0;
    virtual HRESULT __stdcall DrawTriPatch(UINT handle, const float* segments, const void* info) = 0;  // 95
    virtual HRESULT __stdcall DeletePatch(UINT handle) = 0;
};

struct IDirect3DResource8 : IUnknown {
    virtual HRESULT __stdcall GetDevice(IDirect3DDevice8** device) = 0;
    virtual HRESULT __stdcall SetPrivateData(REFGUID guid, const void* data, DWORD size, DWORD flags) = 0;
    virtual HRESULT __stdcall GetPrivateData(REFGUID guid, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall FreePrivateData(REFGUID guid) = 0;
    virtual DWORD __stdcall SetPriority(DWORD priority) = 0;
    virtual DWORD __stdcall GetPriority() = 0;
    virtual void __stdcall PreLoad() = 0;
    virtual D3DRESOURCETYPE __stdcall GetType() = 0;
};

struct IDirect3DBaseTexture8 : IDirect3DResource8 {
    virtual DWORD __stdcall SetLOD(DWORD lod) = 0;
    virtual DWORD __stdcall GetLOD() = 0;
    virtual DWORD __stdcall GetLevelCount() = 0;
};

struct IDirect3DTexture8 : IDirect3DBaseTexture8 {
    virtual HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) = 0;
    virtual HRESULT __stdcall GetSurfaceLevel(UINT level, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockRect(UINT level) = 0;
    virtual HRESULT __stdcall AddDirtyRect(const RECT* rect) = 0;
};

struct IDirect3DCubeTexture8 : IDirect3DBaseTexture8 {
    virtual HRESULT __stdcall GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) = 0;
    virtual HRESULT __stdcall GetCubeMapSurface(D3DCUBEMAP_FACES face, UINT level, IDirect3DSurface8** surface) = 0;
    virtual HRESULT __stdcall LockRect(D3DCUBEMAP_FACES face, UINT level, D3DLOCKED_RECT* locked, const RECT* rect,
                                       DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockRect(D3DCUBEMAP_FACES face, UINT level) = 0;
    virtual HRESULT __stdcall AddDirtyRect(D3DCUBEMAP_FACES face, const RECT* rect) = 0;
};

struct IDirect3DVertexBuffer8 : IDirect3DResource8 {
    virtual HRESULT __stdcall Lock(UINT offset, UINT size, BYTE** data, DWORD flags) = 0;
    virtual HRESULT __stdcall Unlock() = 0;
    virtual HRESULT __stdcall GetDesc(D3DVERTEXBUFFER_DESC* desc) = 0;
};

struct IDirect3DIndexBuffer8 : IDirect3DResource8 {
    virtual HRESULT __stdcall Lock(UINT offset, UINT size, BYTE** data, DWORD flags) = 0;
    virtual HRESULT __stdcall Unlock() = 0;
    virtual HRESULT __stdcall GetDesc(D3DINDEXBUFFER_DESC* desc) = 0;
};

struct IDirect3DSurface8 : IUnknown {
    virtual HRESULT __stdcall GetDevice(IDirect3DDevice8** device) = 0;
    virtual HRESULT __stdcall SetPrivateData(REFGUID guid, const void* data, DWORD size, DWORD flags) = 0;
    virtual HRESULT __stdcall GetPrivateData(REFGUID guid, void* data, DWORD* size) = 0;
    virtual HRESULT __stdcall FreePrivateData(REFGUID guid) = 0;
    virtual HRESULT __stdcall GetContainer(REFIID iid, void** container) = 0;
    virtual HRESULT __stdcall GetDesc(D3DSURFACE_DESC8* desc) = 0;
    virtual HRESULT __stdcall LockRect(D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) = 0;
    virtual HRESULT __stdcall UnlockRect() = 0;
};

struct IDirect3DSwapChain8 : IUnknown {
    virtual HRESULT __stdcall Present(const RECT* source, const RECT* destination, HWND window, const RGNDATA* dirty) = 0;
    virtual HRESULT __stdcall GetBackBuffer(UINT index, D3DBACKBUFFER_TYPE type, IDirect3DSurface8** backBuffer) = 0;
};
