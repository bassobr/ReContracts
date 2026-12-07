#pragma once
#include "engine/drawing/_wintel/renderd3d/d3d8api.h"
#include <cstddef>
#include <cstdint>

#pragma pack(push, 1)
// The renderer's dynamic buffers: filled front to back with NOOVERWRITE locks, DISCARD when full.
struct DynamicVertexBuffer {
    IDirect3DVertexBuffer8* buffer;
    uint32_t capacity;     // vertices
    uint32_t position;     // the next free vertex
    uint32_t discards;
    uint8_t locked;
    uint8_t discardNext;
    D3DVERTEXBUFFER_DESC desc;  // 0x12: as requested
};
static_assert(sizeof(DynamicVertexBuffer) == 0x2a, "operator new(0x2a) in CreateResources");
// A texture of the resource manager (m_pResources vf1) as the renderer uses it.
struct RenderTexture {  // a D3DTextures record (d3dtextures.h)
    uint16_t id;             // the bitmap's
    uint8_t flags;           // 0x02: the bitmap's byte at 0x29
    uint8_t unknown03;
    uint32_t unknown04;      // 0x04: 3 when registered
    uint32_t unknown08;      // 0x08: 0 when registered
    uint16_t width, height;  // 0x0c
    float offsetU, offsetV;  // 0x10: texture coordinate offset (1/width, 1/height when registered)
    float speedU, speedV;    // 0x18: added per second (scrolling textures)
    char name[0x18];         // 0x20: the end of the bitmap's
    IDirect3DBaseTexture8* texture;  // 0x38
    uint32_t* frames;        // 0x3c: an animated texture's {count, ids} (EngineAlloc)
    uint32_t unknown40;

    float CurrentOffsetV() const;  // 0x5ea120: the fractional part of the scrolled offset
};
static_assert(offsetof(RenderTexture, texture) == 0x38 && sizeof(RenderTexture) == 0x44, "RenderTexture layout");

// What SetProjectedLight (vf178) reads.
struct ProjectedLight {
    uint8_t unknown00[0x10];
    D3DMATRIX transforms[4];         // 0x10: [0..2] place the projected texture, [0] and [3] the falloff texture
    IDirect3DBaseTexture8* texture;  // 0x110
    uint8_t unknown114[4];
    float position[3];               // 0x118: of the point light
    float fadePosition[3];           // 0x124: the light fades with the camera's distance from it
    float range;                     // 0x130
};
static_assert(offsetof(ProjectedLight, range) == 0x130, "ProjectedLight layout");

struct DynamicIndexBuffer {
    IDirect3DIndexBuffer8* buffer;
    uint32_t capacity, position;  // indices
    uint8_t locked;
    uint8_t discardNext;
    D3DINDEXBUFFER_DESC desc;     // 0x0e: as requested
};
static_assert(sizeof(DynamicIndexBuffer) == 0x22, "operator new(0x22) in CreateResources");

// The Direct3D 8 renderer (class name assumed: ZRenderD3D, from "ZExceptionRenderD3D" and the source path
// engine/drawing/_wintel/renderd3d). Created by the RenderD3D module (0x5e2820), reachable as g_pSysInterface+0x1719.
// Derives from the shared renderer base (vtable 0x73dd30, code around 0x6ca000-0x6d4000; ZRenderWintel?), whose
// fields below 0x121 are only partly known. 0x14f2 bytes; vtable 0x72b110 (180 slots).
struct ZRenderD3D {
    void* m_vtable;                     // 0x0000
    uint8_t m_base04[0x12];
    uint8_t m_16;                       // 0x0016: textures 4x as bright while option +0x7b (float) is below 1
    uint8_t m_base17[5];
    int32_t m_refreshRate;              // 0x001c: of the desktop mode, Hz
    uint8_t m_offscreen;                // 0x0020: between BeginOffscreen and EndOffscreen; SetMaterial does nothing
    uint8_t m_base21[8];
    void* m_camera;                     // 0x0029: vf19 transforms a point into its space; +8 its placement
    uint8_t m_base2d[8];
    uint8_t m_initialized;              // 0x0035: the device exists
    int32_t m_primitivesDrawn;          // 0x0036: statistics
    uint8_t m_base3a[0x28];
    float m_pointerX, m_pointerY;       // 0x0062: where DrawPointer puts its 16x16 sprite (-1..1 doubled)
    uint8_t m_base6a[0x1a];
    uint8_t m_stereo;                   // 0x0084: SetViewport splits the target (and breaks into the debugger)
    uint8_t m_base85;
    int32_t m_viewWidth;                // 0x0086
    int32_t m_viewHeight;               // 0x008a
    uint8_t m_base8e[0x10];
    void* m_pTextures;                  // 0x009e: shared texture manager (global 0x7a1bb4, 0xc4a8 bytes)
    uint8_t m_baseA2[0x40];
    int32_t m_fullLight;                // 0x00e2: the projected light ignores the camera distance
    uint8_t m_baseE6[0x3b];
    HWND m_window;                      // 0x0121
    uint8_t m_d3d125[0x1024];
    int32_t m_1149;                     // 0x1149: bit 0 texturing, bit 1 modulate (else the texture alone);
                                        // 1 while SetMaterial runs for the shadow passes
    int32_t m_114d;                     // 0x114d: 1 between the shadow volume and shadow quad passes
    uint8_t m_d3d1151;
    uint8_t m_cullFlipped;              // 0x1152
    uint8_t m_d3d1153[0x9d];
    uint8_t m_frameRates[128];          // 0x11f0: frames per second, a ring for the graph (vf181)
    int32_t m_frameRateIndex;           // 0x1270
    uint8_t m_d3d1274[4];
    float m_weatherMultiplier;          // 0x1278: option "WeatherMultiplier"
    uint8_t m_d3d127c[5];
    uint8_t m_sse;                      // 0x1281
    uint8_t m_d3d1282[0x10];
    uint8_t m_1292;                     // 0x1292: SetMaterial writes only alpha (MODULATE2X), ignoring the material
    uint8_t m_1293;                     // 0x1293: SetMaterial clears alpha after setting up the material
    uint8_t m_matroxG400;               // 0x1294: vendor 0x102b, device 0x527
    D3DCAPS8 m_caps;                    // 0x1295
    IDirect3DDevice8* m_device;         // 0x1369
    D3DPRESENT_PARAMETERS8 m_present;   // 0x136d
    UINT m_adapter;                     // 0x13a1: option "Adapter"
    void* m_pResources;                 // 0x13a5: texture/shader factory (0x2203c bytes, ctor 0x5ee460)
    uint8_t m_pow2Textures;             // 0x13a9: no non-power-of-two textures
    uint8_t m_hwTnL;                    // 0x13aa
    uint8_t m_inScene;                  // 0x13ab: BeginFrame succeeded
    uint8_t m_vertexShaders;            // 0x13ac: vs 1.1+, hardware T&L, not "DisableVertexShader"
    uint8_t m_pixelShaders;             // 0x13ad
    uint8_t m_stencil;                  // 0x13ae: depth format with stencil
    uint8_t m_13af;
    uint8_t m_mmx;                      // 0x13b0
    uint8_t m_13b1;
    DynamicVertexBuffer* m_pVertexBuffer0;  // 0x13b2: 0x24-byte vertices (FVF 0x152) for DrawIndexed
    DynamicIndexBuffer* m_pIndexBuffer;     // 0x13b6
    void* m_p13ba;                      // 0x13ba
    void* m_p13be;                      // 0x13be
    DynamicVertexBuffer* m_pVertexBuffer1;  // 0x13c2
    void* m_p13c6;                      // 0x13c6
    void* m_p13ca[2];                   // 0x13ca
    IDirect3DSurface8* m_offscreenTarget;  // 0x13d2: the render target / depth buffer before BeginOffscreen
    IDirect3DSurface8* m_offscreenDepth;   // 0x13d6
    IUnknown* m_p13da;                  // 0x13da: pixel shader path only; EndFrame can overlay it (g_7a1bac)
    IUnknown* m_p13de;                  // 0x13de
    IUnknown* m_p13e2;                  // 0x13e2: render-to-texture path (non-pow2 textures)
    IUnknown* m_p13e6;                  // 0x13e6: IDirect3DSurface8, the frame target
    IUnknown* m_p13ea;
    IUnknown* m_p13ee;                  // 0x13ee: IDirect3DSurface8, the frame target while SysInterface+0x5d is set
    IUnknown* m_p13f2;
    IDirect3DTexture8* m_frameTexture;  // 0x13f6: managed texture the CPU writes frames into (videos?)
    IDirect3DSurface8* m_frameTarget;   // 0x13fa: the render target / depth buffer BeginFrame replaced
    IDirect3DSurface8* m_frameDepth;    // 0x13fe
    int32_t m_1402;                     // 0x1402: -1 after a state reset
    int32_t m_1406;
    int32_t m_140a;
    float m_projection[16];             // 0x140e: last projection matrix given to the device
    float m_view[16];                   // 0x144e: last view and world matrices given to the device
    float m_world[16];                  // 0x148e
    int32_t m_14ce;                     // 0x14ce: 8, 0 on SiS
    uint8_t m_d3d14d2[4];
    float m_depthBias;                  // 0x14d6: below 1 pulls geometry towards the camera (SetDepthBias)
    DWORD m_vertexShader14da;           // 0x14da
    uint8_t m_d3d14de[0xc];
    void* m_pStereo;                    // 0x14ea: console variable r_stereo
    void* m_pStereoSeparation;          // 0x14ee: console variable r_stereo_separation

    // 0x5e3370 (the base class takes the first two arguments); shares the texture manager 0x7a1bb4 between
    // renderers and registers the console variables r_stereo and r_stereo_separation.
    ZRenderD3D* Construct(void* base, HWND window, uint32_t unused);
    void Destruct();                         // 0x5e3620
    void ReleaseDevice();                    // vf2
    bool BeginFrame();                       // vf9: targets the frame surface (render-to-texture), BeginScene
    // vf10: copies the frame surface to the back buffer (or composites the stereo eyes), EndScene, next eye.
    bool EndFrame();
    void CompositeStereo(float width, float height);  // part of EndFrame (inline in the original)
    void SaveScreenshot(const char* path);   // vf36: .tga, .bmp or the base class format
    void ApplyStateCache();                  // vf75: the cached states to the device
    void ResetStateCache();                  // vf76: cache defaults, then vf75 applies them
    // vf79: off-centre perspective projection; `unsupported` breaks into the debugger and uses garbage.
    void SetFrustum(float left, float right, float bottom, float top, float zNear, float zFar, uint8_t unsupported);
    void SetFogRange(float start, float end, D3DCOLOR color);  // vf81
    void BeginOffscreen();                   // vf97: remembers the render target, resets the state cache
    void EndOffscreen();                     // vf99
    void SetOption(int32_t option, int32_t value);  // vf112: 1 anisotropy, 2 multisampling, 8 trilinear, ...
    void SetGamma(float gamma);              // vf118
    void Open(HWND window);                  // vf172: title, Init, desktop refresh rate
    void BindDevice();                       // vf174: g_device = m_device
    void* Resources();                       // vf173 (0x5e35c0): m_pResources
    void SetProjection(const float* matrix); // 0x5e6600: cached SetTransform(PROJECTION); null: 0x7a1888
    void DrawWeatherShaded(const float* rotation, const float* translation, const uint8_t* system);  // 0x5ebf60 (d3dweather.cpp)
    // 0x5e6340 (d3dprojection.cpp): a camera's projection for a rectangle of the target (the D3D view's vf39);
    // infinite: without a far plane.
    void Projection(D3DMATRIX* out, const uint8_t* camera, const int32_t* rect, uint8_t infinite);
    void SetView(const float* matrix);       // 0x5e6650: cached; shifted per eye while stereo (SysInterface+0x5d)
    void SetWorld(const float* matrix);      // 0x5e6710: cached
    // vf80: world = 3x3 rotation (rows reversed) at `position`, moved `pullBack` towards the origin; view reset.
    // Without hardware z-bias (or above factor 1) a depth bias scales the whole transform instead.
    void SetObjectTransform(const float* rotation, const float* position, float pullBack, uint32_t unused);
    // 0x5eb9b0: three directional lights {direction, pad, diffuse rgba} (0x20 bytes each) shining against their
    // direction, then the ambient colour (on light 2); lights without colour are switched off, light 3 always.
    void SetLights(const float* lights);
    void SetDepthBias(float factor);
    // vf68: the 16x16 sprite 0x7a1950 at m_pointerX/Y, through identity transforms (the mouse pointer?).
    void DrawPointer(uint32_t unused);
    // vf27: `rows` lines of `columns` characters each (no terminators) in the font texture 0x7a1908, top down from
    // the top of the screen, cell size from vf60/vf61; rows below the bottom margin are skipped.
    void DrawConsoleText(const char* text, int32_t columns, int32_t rows);
    // vf33: the console (g_pSysInterface vf92) over the top `openness` (its vf14) of the screen: dark background,
    // its lines bottom up (vf2(-row)), a blinking '_' after the input line.
    void DrawConsole();
    // vf178: a texture projected from the light in camera space (border clamped), modulated by a falloff texture
    // (0x7a1ba0) on stage 1, lit by a point light that fades out between 700 and 1000 units from the camera; or off.
    void SetProjectedLight(uint8_t enable, const ProjectedLight* light);
    // vf180: environment map (camera space normals, scrolling, on stage 1) bumped by a bump map on stage 0
    // (BUMPENVMAP[LUMINANCE]); without bump mapping (option +0x74) the environment map is only modulated, its
    // strength through the texture factor alpha. Or off.
    void SetBumpedEnvironment(uint8_t enable, uint32_t environment, uint32_t bump, float strength, float bumpScale,
                              float luminanceScale, float luminanceOffset, uint32_t environmentVariant,
                              uint32_t bumpVariant);
    void DrawGlyph(char c, float x, float y, float cellWidth, float cellHeight);  // inline in the original
    // vf93: a whole frame with the loading bar (SysInterface floats +0x7b1.. x, y, width, height in 0..1), its right
    // end coloured between `empty` and `full`; skipped for changes below 0.05.
    void DrawProgressBar(float progress, D3DCOLOR empty, D3DCOLOR full);         // 0x5e67e0: ZBIAS from (1 - factor), 0 above 1; 0.99 gives 16
    void DrawFrameRateGraph();               // vf181: with option +0x7a, the last 128 frame rates as lines
    // vf175: with option +0x76 collects the allocator's free ranges and does nothing with them.
    void VisitFreeRanges(uint32_t, uint32_t, uint32_t, struct ZOffsetAlloc* allocator, uint32_t);
    void SetViewport(float x, float y, float width, float height);  // vf73: clipped to the render target
    void Clear(uint8_t flags, D3DCOLOR color);  // vf74: 1 target, 2 depth (and stencil)
    void SetDepthWrite(uint8_t enable);         // vf82
    void SetDepthTest(uint8_t enable);          // vf83: LESSEQUAL or ALWAYS
    void Capabilities(uint32_t* out);           // vf111: [0] feature bits, [1] multisample types
    bool SetFog(uint8_t enable);                // vf114: returns whether fog was allowed before
    void SetCullFlipped(uint8_t flipped);       // vf122
    bool CreateFrameTexture(UINT width, UINT height);  // vf123
    void ReleaseFrameTexture();                 // vf124
    // vf125/vf128: lock the frame texture / back buffer; out: pitch and size (of `rect` if given). Returns the bits.
    void* LockFrame(int32_t* pitch, int32_t* width, int32_t* height, const RECT* rect);
    void UnlockFrame(void* bits);               // vf126
    void ShowFrameTexture();                    // vf127: the frame texture letterboxed into the frame target
    void* LockBackBuffer(int32_t* pitch, int32_t* width, int32_t* height, const RECT* rect);
    void UnlockBackBuffer(void* bits);          // vf129
    // Stencil shadows: vf130 clears and enables the stencil buffer (false without one), vf131 starts the shadow
    // volumes (stencil REPLACE, solid fill), vf132 switches to drawing where the stencil matches, vf133 draws the
    // full-screen shadow quad, vf134 disables the stencil test again.
    bool BeginStencilShadows();
    void BeginShadowVolumes();
    void EndShadowVolumes();
    bool DrawShadowQuad();
    void EndStencilShadows();
    void SetMaterial80000();                    // vf135
    // 0x5e9d20: binds the texture to stage 0, modulated (2x if `brighten`) unless m_1149 bit 1 is clear, and
    // scrolls it through the texture matrix.
    void SetTextureLayer(const RenderTexture* texture, uint8_t brighten);
    void SelectTexture(uint32_t id, uint32_t variant, uint8_t brighten);  // vf177: id 0 or 0x800: the default
    // vf179: camera-space reflection on stage 0 (alpha into the texture factor), or off.
    void SetReflection(uint8_t enable, uint32_t id, float alpha, uint32_t variant);
    // vf164: textured quads with colour/2 (for MODULATE2X); with `corners` the sprites are {centre xyz, size, u0, u1}
    // and every quad is centre + size * corner, without them {4 corners xyz, u0, u1}. v runs 0 to 1.
    void DrawSprites(const float* sprites, uint32_t count, const float (*corners)[3], D3DCOLOR color);
    void DrawQuadList(uint32_t count, uint32_t baseVertex);  // 0x5ebb00: `count` quads of 4 vertices each
    // vf162: 0 strip, 1 fan, 2 list, 3 line strip, 4 lines; vertices of 0x24 bytes (FVF 0x152), 16-bit indices.
    void DrawIndexed(uint32_t type, const void* vertices, uint32_t vertexCount, const uint16_t* indices,
                     uint32_t indexCount);
    // vf176: blend, alpha test, depth, culling, fog colour and texture clamping for `flags` (see MaterialFlag);
    // with m_1149 clear only the shadow mask's texture factor.
    void SetMaterial(uint32_t flags, D3DCOLOR color, uint32_t alphaReference);
    IDirect3DSurface8* FrameTarget();           // 0x5e5220
    IDirect3DBaseTexture8* FrameTargetTexture();  // 0x5e51f0: the texture of FrameTarget
    void Shutdown();                         // vf1 body 0x5e4020 (called by the base)
    void Present();                          // vf20: recovers a lost device
    float AspectRatio();                     // vf56
    uint32_t SysInterfaceA1();               // vf72
    void SetResolution(int32_t width, int32_t height);  // vf157
    void Init();                             // vf165: creates the device
    void ReleaseResources();                 // 0x5e4150: before Reset / Shutdown
    void CreateResources();                  // 0x5e4400: after device creation / Reset
    static bool HasMmx();                    // 0x5e2ba0
    static int HasSse();                     // 0x5e2bc0
};
// Shared with ZRenderOpenGL (renderopengl/zrenderopengl.cpp): vf118's ramp (the base's 0x6d3cc0 first, then
// pow(i / 256, gamma) x 65535 clamped) and vf172's opening (the OpenGL one's vf171): window, title (the system
// interface's, else `defaultTitle`) through the base's 0x6d0f40, vf165, the desktop's refresh rate into +0x1c.
void MakeGammaRamp(void* renderer, float gamma, D3DGAMMARAMP* ramp);
void OpenRenderer(void* renderer, HWND window, const char* defaultTitle);
// vf36's writer by the path's extension (.tga 0x6330e0, .bmp 0x632eb0, else the base class's JPEG 0x6ce290).
void SaveImageByExtension(const char* path, const void* pixels, uint32_t width, uint32_t height);
#pragma pack(pop)
static_assert(sizeof(ZRenderD3D) == 0x14f2, "operator new(0x14f2) in 0x5e2820");
static_assert(offsetof(ZRenderD3D, m_cullFlipped) == 0x1152 && offsetof(ZRenderD3D, m_stereo) == 0x84 &&
              offsetof(ZRenderD3D, m_caps) == 0x1295 && offsetof(ZRenderD3D, m_present) == 0x136d &&
              offsetof(ZRenderD3D, m_p13f2) == 0x13f2 && offsetof(ZRenderD3D, m_vertexShader14da) == 0x14da &&
              offsetof(ZRenderD3D, m_114d) == 0x114d && offsetof(ZRenderD3D, m_frameTexture) == 0x13f6 &&
              offsetof(ZRenderD3D, m_offscreen) == 0x20 && offsetof(ZRenderD3D, m_world) == 0x148e,
              "ZRenderD3D layout");
