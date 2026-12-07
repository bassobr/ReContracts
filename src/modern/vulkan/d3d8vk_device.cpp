// Renderer=Vulkan: IDirect3D8 and IDirect3DDevice8 - the state the game sets, its draws recorded for the GPU.
#include "log.h"
#include "modern/config.h"
#include "modern/display.h"
#include "modern/modern.h"
#include "modern/overlay.h"
#include "modern/vulkan/d3d8vk.h"
#include <atomic>
#include <cfloat>
#include <cstdio>
#include <cstring>

namespace vk8 {

// The frame whose draws and clears are logged: VulkanTrace=<frame>, or the coming one from TraceNextFrame.
static std::atomic<uint32_t> g_traceFrame{0xffffffffu};
static uint32_t TraceFrame() {
    static const bool read = (g_traceFrame = static_cast<uint32_t>(ModernSetting("VulkanTrace", -1)), true);
    (void)read;
    return g_traceFrame;
}
void TraceNextFrame() {
    TraceFrame();
    g_traceFrame = GetCore().frames + 1;
}
// (the traced draw's first vertex on the CPU, when there: DrawPrimitive from a shadowed buffer, DrawPrimitiveUP)
static const uint8_t* g_traceVertex;

// --- IDirect3D8 -----------------------------------------------------------------------------------------------------
IDirect3D8* __stdcall Direct3DCreate8(UINT) { return new Direct3D; }

// [ReContracts] DebugRenderSwitch=N (any renderer, for tests): N render switches as the graphics menu brings them -
// the request flag sys+0x18a2 with the requested mode (+0x79 / +0x7d / +0x85 / +0x197e: the current one, or
// DebugRenderSwitchMode=WxH), taken by the next scene load (0x428620 -> sys vf18 = SysSwitchRender 0x41c3c0).
static DWORD WINAPI RequestRenderSwitches(void* count) {
    int switches = static_cast<int>(reinterpret_cast<intptr_t>(count));
    char mode[32];
    ModernSettingText("DebugRenderSwitchMode", mode, sizeof(mode));
    int width = 0, height = 0;
    sscanf(mode, "%dx%d", &width, &height);
    void* renderer = nullptr;
    for (int done = 0; done < switches;) {
        Sleep(10);
        auto* sys = *reinterpret_cast<uint8_t* volatile*>(0x793ddc);
        void* now = sys ? *reinterpret_cast<void* volatile*>(sys + 0x1719) : nullptr;
        if (!now || now == renderer || sys[0x18a2]) continue;  // (a renderer, a new one since the last request)
        auto field = [sys](int at) -> int32_t& { return *reinterpret_cast<int32_t*>(sys + at); };
        field(0x79) = width ? width : field(0x71), field(0x7d) = height ? height : field(0x75);
        field(0x85) = field(0x81), sys[0x197e] = sys[0x5c];
        sys[0x18a2] = 1;
        renderer = now;
        Log("DebugRenderSwitch: render switch %d requested (%dx%d)", ++done, field(0x79), field(0x7d));
    }
    return 0;
}

// Renderer=Auto: a cheap Vulkan probe before the game creates its window. Loading the loader is enough here; if the
// driver then fails in Device::Init, that path falls back to the system d3d8.dll (and logs it). Creating a full probe
// device this early is avoided: SDL's video/GPU init belongs to the game's window and its message loop.
static bool VulkanAvailable() {
    HMODULE loader = LoadLibraryA("vulkan-1.dll");
    if (!loader) {
        Log("Renderer=Auto: vulkan-1.dll not found");
        return false;
    }
    bool usable = GetProcAddress(loader, "vkCreateInstance") != nullptr;
    FreeLibrary(loader);
    if (!usable) Log("Renderer=Auto: vulkan-1.dll has no vkCreateInstance");
    return usable;
}

void InstallVulkanRenderer() {
    if (int switches = ModernSetting("DebugRenderSwitch", 0))
        CloseHandle(CreateThread(nullptr, 0, &RequestRenderSwitches, reinterpret_cast<void*>(static_cast<intptr_t>(switches)), 0, nullptr));
    char renderer[32];
    ModernSettingText("Renderer", renderer, sizeof(renderer));
    if (ConfigSafeMode()) {
        Log("Renderer: safe mode, using the original D3D8 path");
        return;
    }
    if (_stricmp(renderer, "Auto") == 0) {
        if (!VulkanAvailable()) {
            Log("Renderer=Auto: falling back to the original D3D8 path");
            return;
        }
        Log("Renderer=Auto: Vulkan is available");
    } else if (_stricmp(renderer, "Vulkan") != 0) {
        return;
    }
    auto** slot = reinterpret_cast<void**>(0x70d464);  // the exe's import of d3d8.dll's Direct3DCreate8
    DWORD old;
    VirtualProtect(slot, 4, PAGE_READWRITE, &old);
    *slot = reinterpret_cast<void*>(&Direct3DCreate8);
    VirtualProtect(slot, 4, old, &old);
    Log("Renderer=%s: Direct3D 8 on SDL GPU", _stricmp(renderer, "Auto") == 0 ? "Auto" : "Vulkan");
    OfferDisplayMode();
}

// The graphics menu's resolutions are a fixed table (0x78c820: {width, height, 32, 0} x 5, texts 0x76b700 ->
// "640x480".."1600x1200"). The game selects by width alone (ZWINDOW_GraphicsMenu::ReadSettings), so 1280x800 became
// 1280x1024 and 3440x1440 had no entry at all. With DynamicResolutionMenu=1 (default) entry 3 becomes the display's
// mode (or MenuResolution=WxH); the other four stay the game's. ReadSettings now matches width and height, so the
// entry is found for any display. DynamicResolutionMenu=0 keeps the old single-height patch.
bool g_menuFollowsDisplay = false;
void OfferDisplayMode() {
    char wanted[32];
    ModernSettingText("MenuResolution", wanted, sizeof(wanted));
    unsigned width = 0, height = 0;
    if (sscanf(wanted, "%ux%u", &width, &height) != 2) {
        DEVMODEA dm{};
        dm.dmSize = sizeof(dm);
        if (!EnumDisplaySettingsA(ModernMonitorDevice(), ENUM_CURRENT_SETTINGS, &dm)) return;
        width = dm.dmPelsWidth, height = dm.dmPelsHeight;
    }
    auto* modes = reinterpret_cast<uint32_t(*)[4]>(0x78c820);
    auto** texts = reinterpret_cast<char**>(0x76b700);
    char text[12];
    if (snprintf(text, sizeof(text), "%ux%u", width, height) >= 12) return;  // (each text has 12 bytes)
    if (ModernSetting("DynamicResolutionMenu", 1)) {
        modes[3][0] = width, modes[3][1] = height, modes[3][2] = 32, modes[3][3] = 0;
        strcpy(texts[3], text);
        g_menuFollowsDisplay = true;
        Log("Renderer=Vulkan: the graphics menu offers %s", text);
        return;
    }
    for (int i = 0; i < 5; ++i) {
        if (modes[i][0] != width || modes[i][1] == height) continue;
        modes[i][1] = height;
        strcpy(texts[i], text);
        Log("Renderer=Vulkan: the graphics menu offers %s", text);
        return;
    }
}

HRESULT Direct3D::QueryInterface(REFIID, void** out) {
    *out = this;
    AddRef();
    return S_OK;
}
ULONG Direct3D::Release() {
    ULONG n = --m_refs;
    if (!n) delete this;
    return n;
}

HRESULT Direct3D::GetAdapterIdentifier(UINT, DWORD, D3DADAPTER_IDENTIFIER8* id) {
    memset(id, 0, sizeof(*id));
    strcpy(id->Driver, "recontracts-vulkan");
    strcpy(id->Description, "ReContracts Vulkan (SDL GPU)");
    id->DriverVersion.QuadPart = 0x0006000e000a0001ll;
    return D3D_OK;
}

static bool DisplayMode(DWORD index, D3DDISPLAYMODE* mode) {
    DEVMODEA dm{};
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsA(ModernMonitorDevice(), index, &dm)) return false;
    mode->Width = dm.dmPelsWidth;
    mode->Height = dm.dmPelsHeight;
    mode->RefreshRate = dm.dmDisplayFrequency;
    mode->Format = dm.dmBitsPerPel == 16 ? D3DFMT_R5G6B5 : D3DFMT_X8R8G8B8;
    return dm.dmBitsPerPel == 16 || dm.dmBitsPerPel == 32;
}
UINT Direct3D::GetAdapterModeCount(UINT) {
    UINT n = 0;
    D3DDISPLAYMODE m;
    for (DWORD i = 0; i < 4096; ++i) {
        DEVMODEA dm{};
        dm.dmSize = sizeof(dm);
        if (!EnumDisplaySettingsA(ModernMonitorDevice(), i, &dm)) break;
        n += DisplayMode(i, &m);
    }
    return n;
}
HRESULT Direct3D::EnumAdapterModes(UINT, UINT mode, D3DDISPLAYMODE* out) {
    for (DWORD i = 0, n = 0; i < 4096; ++i) {
        DEVMODEA dm{};
        dm.dmSize = sizeof(dm);
        if (!EnumDisplaySettingsA(ModernMonitorDevice(), i, &dm)) break;
        if (DisplayMode(i, out) && n++ == mode) return D3D_OK;
    }
    return kInvalidCall;
}
HRESULT Direct3D::GetAdapterDisplayMode(UINT, D3DDISPLAYMODE* mode) {
    DisplayMode(ENUM_CURRENT_SETTINGS, mode);
    return D3D_OK;
}

HRESULT Direct3D::CheckDeviceFormat(UINT, D3DDEVTYPE, D3DFORMAT, DWORD usage, D3DRESOURCETYPE type, D3DFORMAT f) {
    if (usage & D3DUSAGE_DEPTHSTENCIL)
        return f == D3DFMT_D24S8 || f == D3DFMT_D24X8 || f == D3DFMT_D16 ? D3D_OK : kNotAvailable;
    if (usage & D3DUSAGE_RENDERTARGET) return f == D3DFMT_A8R8G8B8 || f == D3DFMT_X8R8G8B8 ? D3D_OK : kNotAvailable;
    if (type == D3DRTYPE_CUBETEXTURE || type == D3DRTYPE_VOLUMETEXTURE) return kNotAvailable;
    return FormatOf(f).gpu != SDL_GPU_TEXTUREFORMAT_INVALID ? D3D_OK : kNotAvailable;
}

HRESULT Direct3D::CheckDeviceMultiSampleType(UINT, D3DDEVTYPE, D3DFORMAT, BOOL, D3DMULTISAMPLE_TYPE m) {
    return m == 0 || m == 2 || m == 4 || m == 8 ? D3D_OK : kNotAvailable;
}

void FillCaps(D3DCAPS8& c) {
    memset(&c, 0, sizeof(c));
    c.DeviceType = D3DDEVTYPE_HAL;
    c.Caps2 = 0x20000 | 0x20000000;  // FULLSCREENGAMMA, DYNAMICTEXTURES
    c.PresentationIntervals = D3DPRESENT_INTERVAL_ONE | D3DPRESENT_INTERVAL_IMMEDIATE;
    c.DevCaps = 0x10 | 0x20 | 0x40 | 0x80 | 0x200 | 0x400 | 0x800 | 0x1000 | 0x2000 | 0x8000 |
                D3DDEVCAPS_HWTRANSFORMANDLIGHT | 0x80000;  // ... HWRASTERIZATION
    c.PrimitiveMiscCaps = 0x2 | 0x10 | 0x20 | 0x40 | 0x80 | 0x200 | 0x400 | 0x800;  // MASKZ, CULL*, COLORWRITE, TSSARGTEMP, BLENDOP
    c.RasterCaps = 0x1 | 0x10 | 0x80 | 0x100 | 0x2000 | 0x4000 | 0x10000 | 0x20000 | 0x100000 | 0x200000;
    c.ZCmpCaps = c.AlphaCmpCaps = 0xff;
    c.SrcBlendCaps = c.DestBlendCaps = 0x1fff;
    c.ShadeCaps = 0x8 | 0x200 | 0x4000 | 0x80000;
    c.TextureCaps = 0x1 | 0x4 | 0x40 | 0x400 | 0x4000;  // PERSPECTIVE, ALPHA, TEXREPEATNOTSCALEDBYSIZE, PROJECTED, MIPMAP
    c.TextureFilterCaps = 0x100 | 0x200 | 0x400 | 0x10000 | 0x20000 | 0x1000000 | 0x2000000 | 0x4000000;
    c.TextureAddressCaps = 0x1 | 0x2 | 0x4 | 0x10;  // WRAP, MIRROR, CLAMP, INDEPENDENTUV (no BORDER in SDL GPU)
    c.LineCaps = 0x1f;
    c.MaxTextureWidth = c.MaxTextureHeight = 4096;
    c.MaxTextureRepeat = 8192;
    c.MaxTextureAspectRatio = 4096;
    c.MaxAnisotropy = 16;
    c.MaxVertexW = 1e10f;
    c.GuardBandLeft = c.GuardBandTop = -8192.0f;
    c.GuardBandRight = c.GuardBandBottom = 8192.0f;
    c.StencilCaps = 0xff;
    c.FVFCaps = 8 | 0x80000;  // 8 coordinate sets, DONOTSTRIPELEMENTS
    // Every texture op but PREMODULATE and the bump-mapping ones (no signed formats yet).
    c.TextureOpCaps = 0x3ffffff & ~(0x10000u | 0x200000u | 0x400000u);
    c.MaxTextureBlendStages = kStages;
    c.MaxSimultaneousTextures = kSamplers;
    c.VertexProcessingCaps = 0x1 | 0x2 | 0x8 | 0x10 | 0x20;  // TEXGEN, MATERIALSOURCE7, DIRECTIONAL/POSITIONALLIGHTS, LOCALVIEWER
    c.MaxActiveLights = kLights;
    c.MaxPointSize = 1.0f;
    c.MaxPrimitiveCount = 0xfffff;
    c.MaxVertexIndex = 0xffffff;
    c.MaxStreams = 1;
    c.MaxStreamStride = 255;
    // vs.1.1 / ps.1.1: the game's own shaders (CreateVertexShader / CreatePixelShader) as programs of ff.vert / ff.frag.
    static const bool shaders = ModernSetting("VulkanShaders", 1) != 0;  // (0: the game's fixed-function paths)
    if (!shaders) return;
    c.VertexShaderVersion = 0xfffe0101;
    c.MaxVertexShaderConst = 96;
    c.PixelShaderVersion = 0xffff0101;
    c.MaxPixelShaderValue = 1.0f;
}

HRESULT Direct3D::GetDeviceCaps(UINT, D3DDEVTYPE, D3DCAPS8* caps) {
    FillCaps(*caps);
    return D3D_OK;
}

HMONITOR Direct3D::GetAdapterMonitor(UINT) { return ModernMonitor(nullptr); }

// The last resort when SDL GPU or the Vulkan device cannot be opened: a real device from the system's d3d8.dll.
// The system IDirect3D8 is kept for the process (devices may refer to their parent); this path is only taken after
// a logged failure, never in normal play.
static IDirect3DDevice8* CreateSystemDevice(UINT adapter, D3DDEVTYPE type, HWND focus, DWORD behavior,
                                            D3DPRESENT_PARAMETERS8* p) {
    static HMODULE module = LoadLibraryA("d3d8.dll");
    using Create = IDirect3D8*(__stdcall*)(UINT);
    static Create create = module ? reinterpret_cast<Create>(GetProcAddress(module, "Direct3DCreate8")) : nullptr;
    static IDirect3D8* system = create ? create(kD3DSdkVersion8) : nullptr;
    if (!system) return nullptr;
    IDirect3DDevice8* device = nullptr;
    return SUCCEEDED(system->CreateDevice(adapter, type, focus, behavior, p, &device)) ? device : nullptr;
}

HRESULT Direct3D::CreateDevice(UINT adapter, D3DDEVTYPE type, HWND focus, DWORD behavior, D3DPRESENT_PARAMETERS8* p,
                               IDirect3DDevice8** out) {
    *out = nullptr;
    // As d3d8.dll: the calling thread's x87 to single precision (24-bit) unless FPU_PRESERVE - the game (and every
    // reimplementation of its float code) runs that way under Direct3D.
    if (!(behavior & 0x2)) _control87(_PC_24, _MCW_PC);
    auto* device = new Device(this, p->hDeviceWindow ? p->hDeviceWindow : focus, behavior);
    if (!device->Init(p)) {
        device->Release();
        if (IDirect3DDevice8* fallback = CreateSystemDevice(adapter, type, p->hDeviceWindow ? p->hDeviceWindow : focus,
                                                           behavior, p)) {
            Log("Vulkan: device creation failed, falling back to the system d3d8.dll");
            *out = fallback;
            return D3D_OK;
        }
        return kNotAvailable;
    }
    *out = device;
    return D3D_OK;
}

// --- the device -----------------------------------------------------------------------------------------------------
Device::Device(Direct3D* d3d, HWND window, DWORD behavior) : m_d3d(d3d), m_window(window), m_behavior(behavior) {
    m_d3d->AddRef();
}

Device::~Device() {
    Core& core = GetCore();
    if (core.hwnd == m_window) core.Unclaim();  // (before the game destroys the window)
    core.Submit(true);
    for (IDirect3DBaseTexture8*& t : m_textures)
        if (t) t->Release(), t = nullptr;
    if (m_stream) m_stream->Release();
    if (m_indices) m_indices->Release();
    if (m_target) m_target->Release();
    if (m_depth) m_depth->Release();
    if (m_backBuffer) m_backBuffer->Release();
    if (m_autoDepth) m_autoDepth->Release();
    m_d3d->Release();
}

HRESULT Device::QueryInterface(REFIID, void** out) {
    *out = this;
    AddRef();
    return S_OK;
}
ULONG Device::Release() {
    ULONG n = --m_refs;
    if (!n) delete this;
    return n;
}

static SDL_GPUSampleCount SampleCount(UINT samples) {
    return samples >= 8 ? SDL_GPU_SAMPLECOUNT_8 : samples >= 4 ? SDL_GPU_SAMPLECOUNT_4 : samples >= 2 ? SDL_GPU_SAMPLECOUNT_2
                                                                                          : SDL_GPU_SAMPLECOUNT_1;
}

// [ReContracts] MSAA=2/4/8: every render target (the game draws its scene into textures) and depth buffer
// multisampled alike, resolved at the end of each pass. The most the GPU takes for both formats.
static SDL_GPUSampleCount SettingSamples(D3DMULTISAMPLE_TYPE requested) {
    static const int setting = ModernSetting("MSAA", 0);
    SDL_GPUSampleCount s = SampleCount(setting > static_cast<int>(requested) ? setting : requested);
    Core& core = GetCore();
    while (s != SDL_GPU_SAMPLECOUNT_1 &&
           !(SDL_GPUTextureSupportsSampleCount(core.gpu, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, s) &&
             SDL_GPUTextureSupportsSampleCount(core.gpu, core.depthFormat, s)))
        s = static_cast<SDL_GPUSampleCount>(s - 1);
    return s;
}

bool Device::Init(D3DPRESENT_PARAMETERS8* p) {
    Core& core = GetCore();
    if (!core.Open(m_window)) return false;
    m_present = *p;
    if (!m_present.BackBufferWidth || !m_present.BackBufferHeight) {
        RECT r;
        GetClientRect(m_window, &r);
        m_present.BackBufferWidth = r.right ? r.right : 640;
        m_present.BackBufferHeight = r.bottom ? r.bottom : 480;
    }
    if (m_present.BackBufferFormat == D3DFMT_UNKNOWN) m_present.BackBufferFormat = D3DFMT_X8R8G8B8;
    UINT w = m_present.BackBufferWidth, h = m_present.BackBufferHeight;
    SDL_GPUSampleCount samples = SettingSamples(m_present.MultiSampleType);
    m_backBuffer = new Surface(this);
    if (!m_backBuffer->m_own.Create(m_present.BackBufferFormat, w, h, 1, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, samples))
        return false;
    if (m_present.EnableAutoDepthStencil) {
        m_autoDepth = new Surface(this);
        if (!m_autoDepth->m_own.Create(m_present.AutoDepthStencilFormat, w, h, 1, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT,
                                       samples))
            return false;
    }
    bool vsync = m_present.Windowed ? m_present.SwapEffect == D3DSWAPEFFECT_COPY_VSYNC
                                    : m_present.FullScreen_PresentationInterval != D3DPRESENT_INTERVAL_IMMEDIATE;
    if (!m_present.Windowed) {  // full screen without a display mode change: the window over the whole monitor
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoA(ModernMonitor(m_window), &monitor);
        const RECT& r = monitor.rcMonitor;
        SetWindowPos(m_window, ModernTopmost() ? HWND_TOPMOST : HWND_NOTOPMOST, r.left, r.top, r.right - r.left,
                     r.bottom - r.top, SWP_NOACTIVATE);
        RECT now{};
        GetClientRect(m_window, &now);
        Log("Vulkan: monitor %ld,%ld %ldx%ld, window client now %ldx%ld", r.left, r.top, r.right - r.left,
            r.bottom - r.top, now.right, now.bottom);
    }
    static const int vsyncSetting = ModernSetting("VSync", -1);  // (-1: as the game asks)
    if (vsyncSetting >= 0) vsync = vsyncSetting != 0;
    m_presentMode = vsync ? SDL_GPU_PRESENTMODE_VSYNC : SDL_GPU_PRESENTMODE_IMMEDIATE;
    Log("Vulkan: device %ux%u, %s, depth %d, %d samples, vsync %d", w, h, m_present.Windowed ? "windowed" : "full screen",
        m_present.AutoDepthStencilFormat, 1 << samples, vsync);
    ResetState();
    return true;
}

void Device::ResetState() {
    DefaultState(m_state, m_autoDepth != nullptr);
    for (IDirect3DBaseTexture8*& t : m_textures)
        if (t) t->Release(), t = nullptr;
    if (m_stream) m_stream->Release(), m_stream = nullptr;
    if (m_indices) m_indices->Release(), m_indices = nullptr;
    m_shader = m_pixelShader = 0;
    SetRenderTarget(m_backBuffer, m_autoDepth);
}

HRESULT Device::GetDirect3D(IDirect3D8** d3d) {
    *d3d = m_d3d;
    m_d3d->AddRef();
    return D3D_OK;
}
HRESULT Device::GetDeviceCaps(D3DCAPS8* caps) {
    FillCaps(*caps);
    return D3D_OK;
}
HRESULT Device::GetDisplayMode(D3DDISPLAYMODE* mode) {
    if (m_present.Windowed) return m_d3d->GetAdapterDisplayMode(0, mode);
    *mode = {m_present.BackBufferWidth, m_present.BackBufferHeight, 60, D3DFMT_X8R8G8B8};
    return D3D_OK;
}
HRESULT Device::GetCreationParameters(D3DDEVICE_CREATION_PARAMETERS* p) {
    *p = {0, D3DDEVTYPE_HAL, m_window, m_behavior};
    return D3D_OK;
}
HRESULT Device::CreateAdditionalSwapChain(D3DPRESENT_PARAMETERS8*, IDirect3DSwapChain8**) { return kInvalidCall; }

HRESULT Device::Reset(D3DPRESENT_PARAMETERS8* p) {
    GetCore().Submit(true);
    if (m_target) m_target->Release(), m_target = nullptr;
    if (m_depth) m_depth->Release(), m_depth = nullptr;
    if (m_backBuffer) m_backBuffer->Release(), m_backBuffer = nullptr;
    if (m_autoDepth) m_autoDepth->Release(), m_autoDepth = nullptr;
    return Init(p) ? D3D_OK : kInvalidCall;
}

// Present pass policy: PostAA=fxaa wins over the upscaler (one pass); otherwise linear/bicubic/CAS. Sharpness on a
// linear upscale becomes CAS, which is the same 9-tap filter at native resolution.
static int PresentMode() {
    static const int mode = [] {
        char aa[16];
        ModernSettingText("PostAA", aa, sizeof aa);
        if (*aa && _stricmp(aa, "off") != 0) {
            if (!_stricmp(aa, "fxaa")) return 3;
            Log("Vulkan: unknown PostAA \"%s\", using off", aa);
        }
        char upscaler[16];
        ModernSettingText("Upscaler", upscaler, sizeof upscaler);
        int m = 0;
        if (!*upscaler || !_stricmp(upscaler, "linear")) m = 0;
        else if (!_stricmp(upscaler, "bicubic")) m = 1;
        else if (!_stricmp(upscaler, "cas")) m = 2;
        else Log("Vulkan: unknown Upscaler \"%s\", using linear", upscaler);
        if (m == 0 && ModernSetting("Sharpness", 0) > 0) m = 2;
        if (m) Log("Vulkan: present pass %s", m == 1 ? "bicubic" : m == 2 ? "CAS" : "FXAA");
        return m;
    }();
    return mode;
}

static float PresentSharpness() {
    static const float sharpness = static_cast<float>(ModernSetting("Sharpness", 0)) / 100.0f;
    return sharpness;
}

HRESULT Device::Present(const RECT*, const RECT*, HWND, const RGNDATA*) {
    Core& core = GetCore();
    core.Flush();
    SDL_GPUCommandBuffer* cmd = core.Cmd();
    SDL_GPUTexture* swapchain = nullptr;
    Uint32 sw = 0, sh = 0;
    bool acquired;
    {
        Core::Timed timed{core.waitTicks};
        acquired = cmd && core.Claim(m_window, m_presentMode) &&
                   SDL_WaitAndAcquireGPUSwapchainTexture(cmd, core.window, &swapchain, &sw, &sh);
    }
    if (acquired && swapchain) {
        static const bool overlayStartRequested = ModernSetting("OverlayStart", 0) != 0;
        static bool overlayStarted = false;
        if (overlayStartRequested && !overlayStarted) {
            overlayStarted = true;
            OverlayKey(WM_KEYDOWN, VK_F8, 0);
        }
        ++core.presented;
        const Image& back = m_backBuffer->m_own;
        static Uint32 loggedW, loggedH;
        if (sw != loggedW || sh != loggedH) {
            loggedW = sw, loggedH = sh;
            Log("Vulkan: swapchain %ux%u, back buffer %ux%u", sw, sh, back.width, back.height);
        }
        // The back buffer scaled to the window, its aspect kept (bars where they differ).
        Uint32 w = sw, h = static_cast<Uint32>(static_cast<uint64_t>(sw) * back.height / back.width);
        if (h > sh) h = sh, w = static_cast<Uint32>(static_cast<uint64_t>(sh) * back.width / back.height);
        SDL_GPUViewport place = {static_cast<float>((sw - w) / 2), static_cast<float>((sh - h) / 2), static_cast<float>(w),
                                 static_cast<float>(h), 0.0f, 1.0f};
        const int mode = PresentMode();
        const bool gamma = core.ramp != nullptr;
        bool presentedByPass = false;
        if (gamma || mode != 0)
            presentedByPass = core.PresentPass(cmd, swapchain, back.gpu, back.width, back.height, place, mode,
                                               PresentSharpness(), gamma);
        if (!presentedByPass) {
            SDL_GPUBlitInfo blit{};
            blit.source = {back.gpu, 0, 0, 0, 0, back.width, back.height};
            blit.destination = {swapchain, 0, 0, (sw - w) / 2, (sh - h) / 2, w, h};
            blit.load_op = SDL_GPU_LOADOP_CLEAR;
            blit.clear_color = {0, 0, 0, 1};
            blit.filter = w == back.width && h == back.height ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(cmd, &blit);
        }
        OverlayRender(cmd, swapchain, SDL_GetGPUSwapchainTextureFormat(core.gpu, core.window), sw, sh);
    }
    core.Submit(false);
    ModernPaceFrame();  // (FpsLimit, where VSync does not hold the game back)
    static Uint64 since = SDL_GetTicks();
    static uint32_t batches = 0;
    if (++core.frames % 600 == 0) {
        Uint64 now = SDL_GetTicks();
        double ms = 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency()) / 600.0;  // (per frame)
        Log("Vulkan: frame %u, %.1f fps, %u shown, %.1f batches, %.0f draws, ms per frame: record %.2f replay %.2f "
            "wait %.2f; %zu pipelines, %zu samplers%s%s",
            core.frames, 600000.0 / static_cast<double>(now - since + 1), core.presented, (core.flushes - batches) / 600.0,
            core.drawCount / 600.0, core.recordTicks * ms, core.replayTicks * ms, core.waitTicks * ms, core.pipelines.size(),
            core.samplers.size(), core.window ? "" : ", no window: ", core.window ? "" : SDL_GetError());
        core.presented = 0;
        core.recordTicks = core.replayTicks = core.waitTicks = core.drawCount = 0;
        since = now, batches = core.flushes;
    }
    return D3D_OK;
}

HRESULT Device::GetBackBuffer(UINT, D3DBACKBUFFER_TYPE, IDirect3DSurface8** out) {
    *out = m_backBuffer;
    m_backBuffer->AddRef();
    return D3D_OK;
}
HRESULT Device::GetRasterStatus(D3DRASTER_STATUS* s) {
    s->InVBlank = FALSE;
    s->ScanLine = 0;
    return D3D_OK;
}
// Applied in full screen only, as D3D8 does (the game's brightness option).
void Device::SetGammaRamp(DWORD, const D3DGAMMARAMP* ramp) {
    m_gamma = *ramp;
    GetCore().SetRamp(*ramp);
}
void Device::GetGammaRamp(D3DGAMMARAMP* ramp) { *ramp = m_gamma; }

HRESULT Device::CreateTexture(UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                              IDirect3DTexture8** out) {
    auto* t = new Texture(this);
    SDL_GPUSampleCount samples = usage & D3DUSAGE_RENDERTARGET ? SettingSamples(D3DMULTISAMPLE_NONE) : SDL_GPU_SAMPLECOUNT_1;
    if (!t->m_image.Create(format, w, h, levels, usage, pool, samples)) {
        t->Release();
        *out = nullptr;
        return kInvalidCall;
    }
    *out = t;
    return D3D_OK;
}
HRESULT Device::CreateVolumeTexture(UINT, UINT, UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DVolumeTexture8**) {
    return kInvalidCall;
}
HRESULT Device::CreateCubeTexture(UINT, UINT, DWORD, D3DFORMAT, D3DPOOL, IDirect3DCubeTexture8**) { return kInvalidCall; }

HRESULT Device::CreateVertexBuffer(UINT length, DWORD usage, DWORD fvf, D3DPOOL pool, IDirect3DVertexBuffer8** out) {
    auto* b = new VertexBuffer(this);
    b->m_data.fvf = fvf;
    if (!CreateBuffer(b->m_data, length, usage, pool, false)) {
        b->Release();
        *out = nullptr;
        return kInvalidCall;
    }
    *out = b;
    return D3D_OK;
}
HRESULT Device::CreateIndexBuffer(UINT length, DWORD usage, D3DFORMAT format, D3DPOOL pool, IDirect3DIndexBuffer8** out) {
    auto* b = new IndexBuffer(this);
    b->m_data.format = format;
    if (!CreateBuffer(b->m_data, length, usage, pool, true)) {
        b->Release();
        *out = nullptr;
        return kInvalidCall;
    }
    *out = b;
    return D3D_OK;
}

static HRESULT NewSurface(Device* device, UINT w, UINT h, D3DFORMAT f, DWORD usage, D3DPOOL pool, SDL_GPUSampleCount s,
                          IDirect3DSurface8** out) {
    auto* surface = new Surface(device);
    if (!surface->m_own.Create(f, w, h, 1, usage, pool, s)) {
        surface->Release();
        *out = nullptr;
        return kInvalidCall;
    }
    *out = surface;
    return D3D_OK;
}
HRESULT Device::CreateRenderTarget(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, BOOL, IDirect3DSurface8** out) {
    return NewSurface(this, w, h, f, D3DUSAGE_RENDERTARGET, D3DPOOL_DEFAULT, SampleCount(m), out);
}
HRESULT Device::CreateDepthStencilSurface(UINT w, UINT h, D3DFORMAT f, D3DMULTISAMPLE_TYPE m, IDirect3DSurface8** out) {
    return NewSurface(this, w, h, f, D3DUSAGE_DEPTHSTENCIL, D3DPOOL_DEFAULT, SampleCount(m), out);
}
HRESULT Device::CreateImageSurface(UINT w, UINT h, D3DFORMAT f, IDirect3DSurface8** out) {
    return NewSurface(this, w, h, f, 0, D3DPOOL_SYSTEMMEM, SDL_GPU_SAMPLECOUNT_1, out);
}

// Whole surfaces of the same size and format on the GPU (all the game asks for: the scene copy without
// render-to-texture).
HRESULT Device::CopyRects(IDirect3DSurface8* source, const RECT* rects, UINT count, IDirect3DSurface8* destination,
                          const POINT*) {
    auto* s = static_cast<Surface*>(source);
    auto* d = static_cast<Surface*>(destination);
    UINT w = s->m_image->Width(s->m_level), h = s->m_image->Height(s->m_level);
    if (count || rects || !s->m_image->gpu || !d->m_image->gpu || w != d->m_image->Width(d->m_level) ||
        h != d->m_image->Height(d->m_level)) {
        static bool logged;
        if (!logged) logged = true, Log("Vulkan: CopyRects of this kind not supported");
        return kInvalidCall;
    }
    Core& core = GetCore();
    core.Flush();
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(core.Cmd());
    SDL_GPUTextureLocation from{s->m_image->gpu, s->m_level, 0, 0, 0, 0}, to{d->m_image->gpu, d->m_level, 0, 0, 0, 0};
    SDL_CopyGPUTextureToTexture(copy, &from, &to, w, h, 1, false);
    SDL_EndGPUCopyPass(copy);
    return D3D_OK;
}
HRESULT Device::UpdateTexture(IDirect3DBaseTexture8*, IDirect3DBaseTexture8*) { return kInvalidCall; }
HRESULT Device::GetFrontBuffer(IDirect3DSurface8*) { return kInvalidCall; }

HRESULT Device::SetRenderTarget(IDirect3DSurface8* target, IDirect3DSurface8* depth) {
    if (target) {
        target->AddRef();
        if (m_target) m_target->Release();
        m_target = static_cast<Surface*>(target);
    }
    if (depth) depth->AddRef();
    if (m_depth) m_depth->Release();
    m_depth = static_cast<Surface*>(depth);
    if (!m_target) return D3D_OK;
    Image& i = *m_target->m_image;
    m_state.viewport = {0, 0, i.Width(m_target->m_level), i.Height(m_target->m_level), 0.0f, 1.0f};
    return D3D_OK;
}
HRESULT Device::GetRenderTarget(IDirect3DSurface8** out) {
    *out = m_target;
    if (m_target) m_target->AddRef();
    return m_target ? D3D_OK : kInvalidCall;
}
HRESULT Device::GetDepthStencilSurface(IDirect3DSurface8** out) {
    *out = m_depth;
    if (m_depth) m_depth->AddRef();
    return m_depth ? D3D_OK : kNotAvailable;
}

// The pass that draws into the current targets (a new one when they changed or the batch was replayed).
void Device::UseTarget() {
    Core& core = GetCore();
    Image* color = m_target->m_image;
    Image* depth = m_depth ? m_depth->m_image : nullptr;
    SDL_GPUTexture* depthTexture = depth ? depth->gpu : nullptr;
    color->usedSerial = core.serial;
    if (depth) depth->usedSerial = core.serial;
    if (!core.passes.empty() && core.passes.back().color == color->Target() && core.passes.back().depth == depthTexture)
        return;
    core.passes.push_back({color->Target(), color->msaa ? color->gpu : nullptr, depthTexture, SDL_GPU_LOADOP_LOAD,
                           SDL_GPU_LOADOP_LOAD, SDL_GPU_LOADOP_LOAD, {0, 0, 0, 0}, 1.0f, 0, core.draws.size()});
    core.uniformsValid = false;
    m_scissor = {0, 0, static_cast<int>(color->Width(m_target->m_level)), static_cast<int>(color->Height(m_target->m_level))};
}

HRESULT Device::Clear(DWORD count, const D3DRECT* rects, DWORD flags, D3DCOLOR color, float z, DWORD stencil) {
    if (!m_target) return kInvalidCall;
    if (!m_depth) flags &= D3DCLEAR_TARGET;
    if (!flags) return D3D_OK;
    UseTarget();
    Core& core = GetCore();
    PassCmd& pass = core.passes.back();
    const D3DVIEWPORT8& v = m_state.viewport;
    if (core.frames == TraceFrame())
        Log("trace: clear flags %x z %g colour %08x rects %u vp %u,%u %ux%u depth %g..%g after draw %u", flags, z, color,
            count, v.X, v.Y, v.Width, v.Height, v.MinZ, v.MaxZ, static_cast<unsigned>(core.draws.size()));
    SDL_Rect full = m_scissor;
    bool whole = v.X == 0 && v.Y == 0 && static_cast<int>(v.Width) == full.w && static_cast<int>(v.Height) == full.h;
    SDL_FColor c = {(color >> 16 & 255) / 255.0f, (color >> 8 & 255) / 255.0f, (color & 255) / 255.0f, (color >> 24) / 255.0f};
    if (pass.firstDraw == core.draws.size() && whole && (!count || !rects)) {  // nothing drawn into this pass yet
        if (flags & D3DCLEAR_TARGET) pass.colorLoad = SDL_GPU_LOADOP_CLEAR, pass.clearColor = c;
        if (flags & D3DCLEAR_ZBUFFER) pass.depthLoad = SDL_GPU_LOADOP_CLEAR, pass.clearDepth = z;
        if (flags & D3DCLEAR_STENCIL) pass.stencilLoad = SDL_GPU_LOADOP_CLEAR, pass.clearStencil = static_cast<uint8_t>(stencil);
        return D3D_OK;
    }
    // Otherwise a quad over the target (pre-transformed, z as given), cut to each rectangle and the viewport.
    State saved = m_state;
    DWORD shader = m_shader, pixelShader = m_pixelShader;
    m_pixelShader = 0;  // (the quad's colour is its diffuse, not what a game pixel shader still bound would make of it)
    uint32_t* rs = m_state.rs;
    bool depth = (flags & D3DCLEAR_ZBUFFER) != 0, stencilToo = (flags & D3DCLEAR_STENCIL) != 0;
    rs[RS_ZENABLE] = depth;
    rs[RS_ZFUNC] = 8;
    rs[RS_ZWRITEENABLE] = depth;
    rs[RS_STENCILENABLE] = stencilToo;
    rs[RS_STENCILFUNC] = 8;
    rs[RS_STENCILFAIL] = rs[RS_STENCILZFAIL] = rs[RS_STENCILPASS] = 3;  // REPLACE
    rs[RS_STENCILWRITEMASK] = 0xff;
    rs[RS_STENCILREF] = stencil;
    rs[RS_ALPHABLENDENABLE] = rs[RS_ALPHATESTENABLE] = rs[RS_FOGENABLE] = rs[RS_SPECULARENABLE] = rs[RS_ZBIAS] = 0;
    rs[RS_CULLMODE] = 1;
    rs[RS_FILLMODE] = 3;
    rs[RS_COLORWRITEENABLE] = flags & D3DCLEAR_TARGET ? 0xf : 0;
    uint32_t* t = m_state.tss[0];
    t[TSS_COLOROP] = t[TSS_ALPHAOP] = TOP_SELECTARG1;
    t[TSS_COLORARG1] = t[TSS_ALPHAARG1] = TA_DIFFUSE;
    t[TSS_RESULTARG] = TA_CURRENT;
    m_state.tss[1][TSS_COLOROP] = TOP_DISABLE;
    m_state.viewport = {0, 0, static_cast<DWORD>(full.w), static_cast<DWORD>(full.h), 0.0f, 1.0f};
    m_shader = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;
    struct { float x, y, z, rhw; D3DCOLOR c; } quad[4] = {
        {0, 0, z, 1, color}, {static_cast<float>(full.w), 0, z, 1, color},
        {0, static_cast<float>(full.h), z, 1, color}, {static_cast<float>(full.w), static_cast<float>(full.h), z, 1, color}};
    D3DRECT viewportRect = {static_cast<LONG>(v.X), static_cast<LONG>(v.Y), static_cast<LONG>(v.X + v.Width),
                            static_cast<LONG>(v.Y + v.Height)};
    DWORD n = count && rects ? count : 1;
    for (DWORD i = 0; i < n; ++i) {
        const D3DRECT& r = count && rects ? rects[i] : viewportRect;
        LONG x1 = r.x1 > viewportRect.x1 ? r.x1 : viewportRect.x1, y1 = r.y1 > viewportRect.y1 ? r.y1 : viewportRect.y1;
        LONG x2 = r.x2 < viewportRect.x2 ? r.x2 : viewportRect.x2, y2 = r.y2 < viewportRect.y2 ? r.y2 : viewportRect.y2;
        if (x2 > full.w) x2 = full.w;
        if (y2 > full.h) y2 = full.h;
        if (x1 < 0) x1 = 0;
        if (y1 < 0) y1 = 0;
        if (x2 <= x1 || y2 <= y1) continue;
        SDL_Rect keep = m_scissor;
        m_scissor = {x1, y1, x2 - x1, y2 - y1};
        DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
        m_scissor = keep;
    }
    m_state = saved;
    m_shader = shader;
    m_pixelShader = pixelShader;
    return D3D_OK;
}

HRESULT Device::SetTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) {
    switch (static_cast<uint32_t>(state)) {
    case TS_VIEW: m_state.view = *m; break;
    case TS_PROJECTION: m_state.projection = *m; break;
    case TS_WORLD: m_state.world = *m; break;
    default:
        if (static_cast<uint32_t>(state) - TS_TEXTURE0 < kStages) m_state.texture[state - TS_TEXTURE0] = *m;
    }
    return D3D_OK;
}
HRESULT Device::GetTransform(D3DTRANSFORMSTATETYPE state, D3DMATRIX* m) {
    switch (static_cast<uint32_t>(state)) {
    case TS_VIEW: *m = m_state.view; break;
    case TS_PROJECTION: *m = m_state.projection; break;
    case TS_WORLD: *m = m_state.world; break;
    default:
        if (static_cast<uint32_t>(state) - TS_TEXTURE0 >= kStages) return kInvalidCall;
        *m = m_state.texture[state - TS_TEXTURE0];
    }
    return D3D_OK;
}
HRESULT Device::MultiplyTransform(D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) {
    D3DMATRIX current, r;
    if (GetTransform(state, &current) != D3D_OK) return kInvalidCall;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r.m[i][j] = current.m[i][0] * m->m[0][j] + current.m[i][1] * m->m[1][j] + current.m[i][2] * m->m[2][j] +
                        current.m[i][3] * m->m[3][j];
    return SetTransform(state, &r);
}
HRESULT Device::SetViewport(const D3DVIEWPORT8* v) {
    m_state.viewport = *v;
    return D3D_OK;
}
HRESULT Device::GetViewport(D3DVIEWPORT8* v) {
    *v = m_state.viewport;
    return D3D_OK;
}
HRESULT Device::SetMaterial(const D3DMATERIAL8* m) {
    m_state.material = *m;
    return D3D_OK;
}
HRESULT Device::GetMaterial(D3DMATERIAL8* m) {
    *m = m_state.material;
    return D3D_OK;
}
HRESULT Device::SetLight(DWORD i, const D3DLIGHT8* l) {
    if (i >= kLights) return D3D_OK;  // ponytail: the game uses 8 at most
    m_state.lights[i] = *l;
    return D3D_OK;
}
HRESULT Device::GetLight(DWORD i, D3DLIGHT8* l) {
    if (i >= kLights) return kInvalidCall;
    *l = m_state.lights[i];
    return D3D_OK;
}
HRESULT Device::LightEnable(DWORD i, BOOL on) {
    if (i < kLights) m_state.lightOn[i] = on != 0;
    return D3D_OK;
}
HRESULT Device::GetLightEnable(DWORD i, BOOL* on) {
    if (i >= kLights) return kInvalidCall;
    *on = m_state.lightOn[i];
    return D3D_OK;
}
HRESULT Device::SetRenderState(DWORD state, DWORD value) {
    if (state < RS_COUNT) m_state.rs[state] = value;
    return D3D_OK;
}
HRESULT Device::GetRenderState(DWORD state, DWORD* value) {
    if (state >= RS_COUNT) return kInvalidCall;
    *value = m_state.rs[state];
    return D3D_OK;
}
HRESULT Device::GetTexture(DWORD stage, IDirect3DBaseTexture8** out) {
    if (stage >= kStages) return kInvalidCall;
    *out = m_textures[stage];
    if (*out) (*out)->AddRef();
    return D3D_OK;
}
HRESULT Device::SetTexture(DWORD stage, IDirect3DBaseTexture8* texture) {
    if (stage >= kStages) return kInvalidCall;
    if (texture) texture->AddRef();
    if (m_textures[stage]) m_textures[stage]->Release();
    m_textures[stage] = texture;
    return D3D_OK;
}
HRESULT Device::GetTextureStageState(DWORD stage, DWORD type, DWORD* value) {
    if (stage >= kStages || type >= TSS_COUNT) return kInvalidCall;
    *value = m_state.tss[stage][type];
    return D3D_OK;
}
HRESULT Device::SetTextureStageState(DWORD stage, DWORD type, DWORD value) {
    if (stage < kStages && type < TSS_COUNT) m_state.tss[stage][type] = value;
    return D3D_OK;
}
HRESULT Device::ValidateDevice(DWORD* passes) {
    *passes = 1;
    return D3D_OK;
}

// The game's shaders, known by where their tokens lie in the exe (this DLL runs with that one build only), as the
// programs of ff.vert / ff.frag. Declarations: D3DVSD_STREAM(0), D3DVSD_REG(register, type)..., D3DVSD_END.
HRESULT Device::CreateVertexShader(const DWORD* declaration, const DWORD* function, DWORD* handle, DWORD) {
    *handle = 0;
    auto at = reinterpret_cast<uintptr_t>(function);
    int32_t program = at == 0x7762a8 ? 1 : at == 0x778618 ? 2 : at == 0x778df0 ? 3 : at == 0x77a580 ? 4 : 0;
    VertexShader shader{program, 0, {}};
    if (!program || !declaration ||
        !DeclarationLayout(reinterpret_cast<const uint32_t*>(declaration), shader.layout, shader.colorRegisters)) {
        Log("Vulkan: vertex shader at %p not known", function);
        return kInvalidCall;
    }
    m_vertexShaders.push_back(shader);
    *handle = static_cast<DWORD>(m_vertexShaders.size() - 1) * 2 + 1;
    return D3D_OK;
}
HRESULT Device::SetVertexShaderConstant(DWORD reg, const void* data, DWORD count) {
    if (reg >= 96) return kInvalidCall;
    memcpy(m_vsConstants[reg], data, 16 * (reg + count > 96 ? 96 - reg : count));
    return D3D_OK;
}
HRESULT Device::SetVertexShader(DWORD handle) {
    m_shader = handle;
    return D3D_OK;
}
HRESULT Device::GetVertexShader(DWORD* handle) {
    *handle = m_shader;
    return D3D_OK;
}
HRESULT Device::CreatePixelShader(const DWORD* function, DWORD* handle) {
    static const uintptr_t kKnown[] = {0x775938, 0x775c88, 0x775ac8, 0x775e28, 0x776078, 0x776178};  // ff.frag 1-6
    for (DWORD i = 0; i < 6; ++i)
        if (reinterpret_cast<uintptr_t>(function) == kKnown[i]) return *handle = i + 1, D3D_OK;
    Log("Vulkan: pixel shader at %p not known", function);
    *handle = 0;
    return kInvalidCall;
}
HRESULT Device::SetPixelShader(DWORD handle) {
    m_pixelShader = handle;
    return D3D_OK;
}
HRESULT Device::GetPixelShader(DWORD* handle) {
    *handle = m_pixelShader;
    return D3D_OK;
}
HRESULT Device::SetStreamSource(UINT stream, IDirect3DVertexBuffer8* buffer, UINT stride) {
    if (stream) return D3D_OK;  // (one stream: no vertex shaders)
    if (buffer) buffer->AddRef();
    if (m_stream) m_stream->Release();
    m_stream = static_cast<VertexBuffer*>(buffer);
    m_stride = stride;
    return D3D_OK;
}
HRESULT Device::GetStreamSource(UINT stream, IDirect3DVertexBuffer8** buffer, UINT* stride) {
    *buffer = stream ? nullptr : m_stream;
    if (*buffer) (*buffer)->AddRef();
    *stride = stream ? 0 : m_stride;
    return D3D_OK;
}
HRESULT Device::SetIndices(IDirect3DIndexBuffer8* buffer, UINT baseVertex) {
    if (buffer) buffer->AddRef();
    if (m_indices) m_indices->Release();
    m_indices = static_cast<IndexBuffer*>(buffer);
    m_baseVertex = baseVertex;
    return D3D_OK;
}
HRESULT Device::GetIndices(IDirect3DIndexBuffer8** buffer, UINT* baseVertex) {
    *buffer = m_indices;
    if (m_indices) m_indices->AddRef();
    *baseVertex = m_baseVertex;
    return D3D_OK;
}

// --- draws ----------------------------------------------------------------------------------------------------------
// The vertex layout of the FVF code or the vertex shader set (stride 0: none to draw with).
VertexLayout Device::Layout() const {
    if (!(m_shader & 1)) return LayoutOf(m_shader);
    if (m_shader / 2 < m_vertexShaders.size()) return m_vertexShaders[m_shader / 2].layout;
    return VertexLayout{};
}

// Pipelines take the layout's own vertex size as the stride.
bool Device::StrideFits(uint32_t stride) const {
    uint32_t own = Layout().stride;
    if (own == stride) return true;
    static uint32_t logged;
    if (logged++ < 8) Log("Vulkan: stride %u for shader %x (%u) - draw skipped", stride, m_shader, own);
    return false;
}

// The bytes StreamFan streams for a fan of n vertices.
static uint32_t FanBytes(uint8_t size, uint32_t n) { return 3 * (n - 2) * (size == 4 ? 4 : 2); }

void Device::StreamFan(const void* indices, uint8_t size, uint32_t n, DrawCmd& d) {
    Core& core = GetCore();
    uint32_t count = 3 * (n - 2);
    uint8_t* out = core.StreamSpace(count * (size == 4 ? 4 : 2), &d.indexOffset);
    if (!out) return;
    if (size == 4) {
        auto* in = static_cast<const uint32_t*>(indices);
        auto* o = reinterpret_cast<uint32_t*>(out);
        for (uint32_t i = 1; i + 1 < n; ++i) *o++ = in[0], *o++ = in[i], *o++ = in[i + 1];
    } else {
        FanToList(static_cast<const uint16_t*>(indices), n, reinterpret_cast<uint16_t*>(out));
    }
    d.indexBuffer = nullptr;
    d.indexSize = size == 4 ? 4 : 2;
    d.count = count;
    d.first = 0;
}

void Device::Record(uint32_t prim, DrawCmd& d) {
    Core::Timed timed{GetCore().recordTicks};
    Core& core = GetCore();
    uint32_t fvf = m_shader;  // (or a vertex shader handle: odd)
    const uint8_t* traceVertex = g_traceVertex;  // (one draw's: taken, so no later draw sees it)
    g_traceVertex = nullptr;
    VertexLayout layout = Layout();
    if (!m_target || !d.count || !layout.stride || !(layout.offset[LOC_POSITION] != VertexLayout::kMissing)) return;
    UseTarget();
    const Image& target = *m_target->m_image;
    PipelineKey key = KeyFor(m_state.rs, fvf, prim, m_depth != nullptr, SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM,
                             core.depthFormat, target.samples);
    uint32_t bound = 0, targets = 0;
    static int anisotropy = ModernSetting("Anisotropy", 0);
    for (int i = 0; i < kSamplers; ++i) {
        auto* t = static_cast<Texture*>(m_textures[i]);
        if (t && t->m_image.gpu) {
            d.textures[i] = {t->m_image.gpu, core.Sampler(SamplerKey(m_state.tss[i], anisotropy))};
            t->m_image.usedSerial = core.serial;
            bound |= 1u << i;
            if (t->m_image.usage & D3DUSAGE_RENDERTARGET) targets |= 1u << i;
        } else {
            d.textures[i] = {core.white, core.Sampler(SamplerKey(m_state.tss[i], 0))};
        }
    }
    FragmentUniforms fragment;
    FillFragment(m_state.tss, m_state.rs, bound, fragment);
    static const bool softShadows = ModernSetting("ShadowFilter", 0) != 0;  // (modern: soft shadow maps)
    if (softShadows && ShadowMapStages(m_state.tss, targets) & 1) fragment.result[0][2] = 1;  // (SetProjectedLight: stage 0)
    fragment.program[0] = static_cast<int32_t>(m_pixelShader);
    key.variant = core.FragmentVariant(fragment);
    d.pipeline = core.Pipeline(key, layout);
    if (!d.pipeline) return;
    static VertexUniforms vertex;  // (3 KB: not on the game's stack)
    uint32_t vertexSize = kFixedVertexUniforms;
    if (fvf & 1) {
        FillVertex(m_state, 0, vertex);
        const VertexShader& shader = m_vertexShaders[fvf / 2];
        vertex.program[0] = shader.program;
        vertex.program[1] = static_cast<int32_t>(shader.colorRegisters);
        memcpy(vertex.c, m_vsConstants, sizeof(vertex.c));
        vertexSize = sizeof(VertexUniforms);
    } else {
        FillVertex(m_state, fvf, vertex);
    }
    if (core.frames == TraceFrame()) {
        char stages[160];
        int n = 0;
        for (int i = 0; i < kSamplers && n < 150; ++i) {
            auto* t = static_cast<Texture*>(m_textures[i]);
            const uint32_t* s = m_state.tss[i];
            n += snprintf(stages + n, sizeof(stages) - n, " [%ux%u f%d op%u/%u tci%x ttff%x a%u%u]", t ? t->m_image.width : 0,
                          t ? t->m_image.height : 0, t ? t->m_image.format : 0, s[TSS_COLOROP], s[TSS_ALPHAOP],
                          s[TSS_TEXCOORDINDEX], s[TSS_TEXTURETRANSFORMFLAGS], s[TSS_ADDRESSU], s[TSS_ADDRESSV]);
        }
        Log("trace: prim %u n %u shader %x ps %u target %ux%u%s blend %u %u/%u zt %u zw %u at %u cw %x vp %u,%u %ux%u%s", prim,
            d.count, m_shader, m_pixelShader, target.width, target.height, m_target->m_image == &m_backBuffer->m_own ? " back" : "",
            m_state.rs[RS_ALPHABLENDENABLE], m_state.rs[RS_SRCBLEND], m_state.rs[RS_DESTBLEND], key.depthTest, key.depthWrite,
            m_state.rs[RS_ALPHATESTENABLE], m_state.rs[RS_COLORWRITEENABLE], m_state.viewport.X, m_state.viewport.Y,
            m_state.viewport.Width, m_state.viewport.Height, stages);
        const uint32_t* r = m_state.rs;
        Log("trace:   fog %u table %u vertex %u range %u %g..%g colour %08x light %u lights %d amb %08x spec %u proj34 %g",
            r[RS_FOGENABLE], r[RS_FOGTABLEMODE], r[RS_FOGVERTEXMODE], r[RS_RANGEFOGENABLE], vertex.fog[0], vertex.fog[1],
            r[RS_FOGCOLOR], r[RS_LIGHTING], vertex.flags[2], r[RS_AMBIENT], r[RS_SPECULARENABLE], m_state.projection._34);
        Log("trace:   zfunc %u zbias %u depth %g..%g cull %u proj33 %g proj43 %g stencil %u", r[RS_ZFUNC], r[RS_ZBIAS],
            m_state.viewport.MinZ, m_state.viewport.MaxZ, r[RS_CULLMODE], m_state.projection._33, m_state.projection._43,
            r[RS_STENCILENABLE]);
        const PassCmd& pass = core.passes.back();
        const float* v0 = reinterpret_cast<const float*>(traceVertex);
        bool rhw = (fvf & 1) == 0 && (fvf & FVF_POSITION_MASK) == FVF_XYZRHW && v0;
        Log("trace:   pass colour %p resolve %p depth %p (draw %u of the batch)%s%g %g %g %g", static_cast<void*>(pass.color),
            static_cast<void*>(pass.resolve), static_cast<void*>(pass.depth), static_cast<unsigned>(core.draws.size()),
            rhw ? " first vertex xyz rhw " : "", rhw ? v0[0] : 0.0, rhw ? v0[1] : 0.0, rhw ? v0[2] : 0.0, rhw ? v0[3] : 0.0);
    }
    core.PushUniforms(vertex, vertexSize, fragment, d);
    const D3DVIEWPORT8& v = m_state.viewport;
    // D3D8 puts pixel centres on integer coordinates, Vulkan half way between: the viewport half a pixel on.
    d.viewport = {static_cast<float>(v.X) + 0.5f, static_cast<float>(v.Y) + 0.5f, static_cast<float>(v.Width),
                  static_cast<float>(v.Height), v.MinZ, v.MaxZ};
    d.scissor = m_scissor;
    d.stencilRef = static_cast<uint8_t>(m_state.rs[RS_STENCILREF]);
    core.draws.push_back(d);
}

HRESULT Device::DrawPrimitive(D3DPRIMITIVETYPE type, UINT start, UINT count) {
    if (!m_stream) return kInvalidCall;
    uint32_t n = VertexCount(type, count);
    if (!n || !StrideFits(m_stride)) return D3D_OK;
    BufferData& v = m_stream->m_data;
    if (static_cast<uint64_t>(start + n) * m_stride > v.size) return kInvalidCall;
    Core& core = GetCore();
    DrawCmd d{};
    uint32_t first = start;
    g_traceVertex = v.shadow.size() >= (start + 1) * m_stride ? v.shadow.data() + start * m_stride : nullptr;
    if (v.Streamed()) {
        if (type == D3DPT_TRIANGLEFAN) core.ReserveStream(n * m_stride + FanBytes(2, n));
        d.vertexOffset = core.Stream(v.shadow.data() + start * m_stride, n * m_stride);
        first = 0;
    } else {
        d.vertexBuffer = v.gpu;
        v.usedSerial = core.serial;
    }
    if (type == D3DPT_TRIANGLEFAN) {
        StreamFan(nullptr, 2, n, d);
        d.baseVertex = static_cast<int32_t>(first);
        Record(PT_TRIANGLELIST, d);
    } else {
        d.count = n;
        d.first = first;
        Record(type, d);
    }
    return D3D_OK;
}

HRESULT Device::DrawIndexedPrimitive(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertices, UINT startIndex, UINT count) {
    if (!m_stream || !m_indices) return kInvalidCall;
    uint32_t n = VertexCount(type, count);
    if (!n || !StrideFits(m_stride)) return D3D_OK;
    BufferData& v = m_stream->m_data;
    BufferData& ib = m_indices->m_data;
    uint8_t size = ib.format == D3DFMT_INDEX32 ? 4 : 2;
    if (static_cast<uint64_t>(startIndex + n) * size > ib.size) return kInvalidCall;
    Core& core = GetCore();
    DrawCmd d{};
    if (v.Streamed()) {
        uint32_t from = m_baseVertex + minIndex;
        if (static_cast<uint64_t>(from + vertices) * m_stride > v.size) return kInvalidCall;
        core.ReserveStream(vertices * m_stride +
                           (type == D3DPT_TRIANGLEFAN ? FanBytes(size, n) : ib.Streamed() ? n * size : 0));
        d.vertexOffset = core.Stream(v.shadow.data() + from * m_stride, vertices * m_stride);
        d.baseVertex = -static_cast<int32_t>(minIndex);
    } else {
        d.vertexBuffer = v.gpu;
        d.baseVertex = static_cast<int32_t>(m_baseVertex);
        v.usedSerial = core.serial;
    }
    const uint8_t* indices = ib.shadow.data() + startIndex * size;
    if (type == D3DPT_TRIANGLEFAN) {
        StreamFan(indices, size, n, d);
        Record(PT_TRIANGLELIST, d);
        return D3D_OK;
    }
    d.indexSize = size;
    d.count = n;
    if (ib.Streamed()) {
        d.indexOffset = core.Stream(indices, n * size);
    } else {
        d.indexBuffer = ib.gpu;
        d.first = startIndex;
        ib.usedSerial = core.serial;
    }
    Record(type, d);
    return D3D_OK;
}

HRESULT Device::DrawPrimitiveUP(D3DPRIMITIVETYPE type, UINT count, const void* vertices, UINT stride) {
    uint32_t n = VertexCount(type, count);
    if (!n || !vertices || !StrideFits(stride)) return D3D_OK;
    DrawCmd d{};
    if (type == D3DPT_TRIANGLEFAN) GetCore().ReserveStream(n * stride + FanBytes(2, n));
    d.vertexOffset = GetCore().Stream(vertices, n * stride);
    g_traceVertex = static_cast<const uint8_t*>(vertices);
    if (type == D3DPT_TRIANGLEFAN) {
        StreamFan(nullptr, 2, n, d);
        Record(PT_TRIANGLELIST, d);
    } else {
        d.count = n;
        Record(type, d);
    }
    return D3D_OK;
}

HRESULT Device::DrawIndexedPrimitiveUP(D3DPRIMITIVETYPE type, UINT minIndex, UINT vertexCount, UINT count,
                                       const void* indices, D3DFORMAT format, const void* vertices, UINT stride) {
    uint32_t n = VertexCount(type, count);
    if (!n || !vertices || !indices || !StrideFits(stride)) return D3D_OK;
    Core& core = GetCore();
    uint8_t size = format == D3DFMT_INDEX32 ? 4 : 2;
    DrawCmd d{};
    core.ReserveStream(vertexCount * stride + (type == D3DPT_TRIANGLEFAN ? FanBytes(size, n) : n * size));
    d.vertexOffset = core.Stream(static_cast<const uint8_t*>(vertices) + minIndex * stride, vertexCount * stride);
    d.baseVertex = -static_cast<int32_t>(minIndex);
    if (type == D3DPT_TRIANGLEFAN) {
        StreamFan(indices, size, n, d);
        Record(PT_TRIANGLELIST, d);
        return D3D_OK;
    }
    d.indexSize = size;
    d.count = n;
    d.indexOffset = core.Stream(indices, n * size);
    Record(type, d);
    return D3D_OK;
}

}  // namespace vk8

bool MenuFollowsDisplay() { return vk8::g_menuFollowsDisplay; }
