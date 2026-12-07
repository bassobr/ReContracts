#pragma once
#include "engine/drawing/_wintel/renderd3d/d3d8api.h"
#include <cstdint>

#pragma pack(push, 1)
// The D3D renderer's static geometry stores (class names unknown; code 0x5e2bf0-0x5e2f80): one vertex buffer
// (ZRenderD3D +0x13ba: 0x20000 x 0x24 bytes, +0x13be: 0x8000 x 0x34 for vertex shaders) and one index buffer
// (+0x13c6: 0x40000 x 2) in the default pool, whose ranges the D3D draw base's offset heaps hand out. Users lock the
// whole buffer once (vf1(0, 0)) and keep the pointer in the store. Also the render-target textures (+0x13ca, 0x80x80).
struct D3DVertexStore {  // vtable 0x72b0ec, base 0x72b0f8
    void* m_vtable;
    uint32_t m_count;                   // 0x04
    uint32_t m_stride;                  // 0x08
    uint32_t m_fvf;                     // 0x0c: kept, the buffer is made without one
    uint32_t m_10;
    uint8_t m_14[0x18];
    IDirect3DVertexBuffer8* m_buffer;   // 0x2c
    uint8_t* m_locked;                  // 0x30: the users' cache

    D3DVertexStore* Construct(uint32_t count, uint32_t stride, uint32_t fvf, IDirect3DDevice8* device, DWORD usage);  // 0x5e2cb0
    void Destruct();                    // 0x5e2d80: released (no null check)
    uint8_t* Lock(UINT offset, UINT size);  // vf1: flags 0; a failed lock returns `size` (its stack slot)
    HRESULT Unlock();                   // vf2
    D3DVertexStore* DeleteBase(uint8_t flags);  // 0x5e2d40: the base's (vtable 0x72b0f8) deleting destructor
};

struct D3DIndexStore {  // vtable 0x72b0fc, base 0x72b108
    void* m_vtable;
    uint32_t m_count;                   // 0x04
    uint32_t m_stride;                  // 0x08
    uint32_t m_0c;
    uint32_t m_10;
    IDirect3DIndexBuffer8* m_buffer;    // 0x14
    uint8_t* m_locked;                  // 0x18

    D3DIndexStore* Construct(uint32_t count, uint32_t stride, uint32_t unused, IDirect3DDevice8* device, DWORD usage);  // 0x5e2e10: 16-bit, write-only
    void Destruct();                    // 0x5e2ee0
    uint8_t* Lock(UINT offset, UINT size);  // vf1
    HRESULT Unlock();                   // vf2
    D3DIndexStore* DeleteBase(uint8_t flags);  // 0x5e2ea0
};

struct D3DRenderTarget {  // vtable 0x72b0e8, 0x134 bytes
    void* m_vtable;
    UINT m_width;                       // 0x04
    UINT m_height;                      // 0x08
    IDirect3DDevice8* m_device;         // 0x0c
    // As a shadow map (ZDrawBaseD3D::RenderShadow): the light's view of the caster.
    D3DMATRIX m_textureMatrix;          // 0x10: clip space to texture coordinates
    D3DMATRIX m_projection;             // 0x50
    D3DMATRIX m_view;                   // 0x90: from the light at the caster
    D3DMATRIX m_sideView;               // 0xd0: across the light's direction, 25 units back
    IDirect3DTexture8* m_texture;       // 0x110: a render target, else a plain texture
    uint32_t m_114;
    float m_lightPosition[3];           // 0x118
    float m_centre[3];                  // 0x124: the caster's
    float m_range;                      // 0x130

    D3DRenderTarget* Construct(IDirect3DDevice8* device, D3DFORMAT format, UINT width, UINT height);  // 0x5e2bf0
    void Destruct();                    // 0x5e2c90
};
#pragma pack(pop)
static_assert(sizeof(D3DVertexStore) == 0x34 && sizeof(D3DIndexStore) == 0x1c && sizeof(D3DRenderTarget) == 0x134,
              "store layouts");
