// Renderer=Vulkan: textures, surfaces, vertex and index buffers. What the game locks lives in memory in D3D layout
// (as D3D8's managed pool keeps it) and reaches the GPU with the next batch's copy pass.
#include "log.h"
#include "modern/vulkan/d3d8vk.h"
#include <cstring>

namespace vk8 {

static bool IsDepth(D3DFORMAT f) { return f >= D3DFMT_D16_LOCKABLE && f <= D3DFMT_D16; }

bool Image::Create(D3DFORMAT f, UINT w, UINT h, UINT l, DWORD u, D3DPOOL p, SDL_GPUSampleCount s) {
    Core& core = GetCore();
    format = f, width = w ? w : 1, height = h ? h : 1, usage = u, pool = p, samples = s;
    depth = IsDepth(f) || (u & D3DUSAGE_DEPTHSTENCIL);
    gpuFormat = depth ? TextureFormat{core.depthFormat, 4, false, CONVERT_NONE} : FormatOf(f);
    if ((u & D3DUSAGE_RENDERTARGET) && !depth) gpuFormat = {SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM, 4, false, CONVERT_NONE};
    if (gpuFormat.gpu == SDL_GPU_TEXTUREFORMAT_INVALID) return false;
    UINT chain = 1;
    while ((width >> chain) || (height >> chain)) ++chain;
    levels = (u & (D3DUSAGE_RENDERTARGET | D3DUSAGE_DEPTHSTENCIL)) || depth ? 1 : (!l || l > chain ? chain : l);
    shadow.assign(levels, {});
    if (p == D3DPOOL_SYSTEMMEM || p == D3DPOOL_SCRATCH) return true;  // (memory only)
    SDL_GPUTextureCreateInfo info{};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = gpuFormat.gpu;
    info.width = width, info.height = height, info.layer_count_or_depth = 1, info.num_levels = levels;
    if (depth) {
        info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        info.sample_count = s;
    } else {
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | (u & D3DUSAGE_RENDERTARGET ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0);
    }
    gpu = SDL_CreateGPUTexture(core.gpu, &info);
    if (gpu && !depth && s != SDL_GPU_SAMPLECOUNT_1) {
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.sample_count = s;
        msaa = SDL_CreateGPUTexture(core.gpu, &info);
    }
    if (!gpu || (s != SDL_GPU_SAMPLECOUNT_1 && !depth && !msaa)) {
        Log("Vulkan: texture %ux%u format %d: %s", width, height, f, SDL_GetError());
        Destroy();
        return false;
    }
    return true;
}

void Image::Destroy() {
    Core& core = GetCore();
    core.Release(gpu);
    core.Release(msaa);
    gpu = msaa = nullptr;
    shadow.clear();
}

UINT Image::Pitch(UINT level) const {
    UINT w = Width(level);
    return gpuFormat.compressed ? ((w + 3) / 4) * gpuFormat.blockBytes : w * gpuFormat.blockBytes;
}

UINT Image::Rows(UINT level) const { return gpuFormat.compressed ? (Height(level) + 3) / 4 : Height(level); }

HRESULT Image::Lock(UINT level, D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) {
    if (level >= levels || depth || !locked) return kInvalidCall;
    Core& core = GetCore();
    if ((usage & D3DUSAGE_RENDERTARGET) && gpu && !(flags & D3DLOCK_DISCARD)) {
        core.Readback(this, level);  // (screenshots: the back buffer)
    } else if (usedSerial == core.serial) {
        core.Flush();  // the batch drew with the texels as they are
    }
    auto& s = shadow[level];
    if (s.empty()) s.assign(Pitch(level) * Rows(level), 0);
    UINT offset = 0;
    if (rect) {
        offset = gpuFormat.compressed ? (rect->top / 4) * Pitch(level) + (rect->left / 4) * gpuFormat.blockBytes
                                      : rect->top * Pitch(level) + rect->left * gpuFormat.blockBytes;
    }
    locked->pBits = s.data() + offset;
    locked->Pitch = static_cast<INT>(Pitch(level));
    lockedLevels |= 1u << level;
    if (flags & D3DLOCK_READONLY) readOnly |= 1u << level;
    return D3D_OK;
}

HRESULT Image::Unlock(UINT level) {
    if (level >= levels || !(lockedLevels & 1u << level)) return kInvalidCall;
    lockedLevels &= ~(1u << level);
    if (readOnly & 1u << level) readOnly &= ~(1u << level);
    else GetCore().UploadImage(this, level);
    return D3D_OK;
}

// --- surfaces -------------------------------------------------------------------------------------------------------
Surface::Surface(Device* device, Texture* container, Image* image, UINT level)
    : m_device(device), m_container(container), m_image(image), m_level(level) {}
Surface::Surface(Device* device) : m_device(device), m_container(nullptr), m_image(&m_own), m_level(0) {}
Surface::~Surface() { m_own.Destroy(); }

HRESULT Surface::QueryInterface(REFIID, void** out) {
    *out = this;
    AddRef();
    return S_OK;
}
ULONG Surface::AddRef() { return m_container ? m_container->AddRef() : ++m_refs; }
ULONG Surface::Release() {
    if (m_container) return m_container->Release();
    ULONG n = --m_refs;
    if (!n) delete this;
    return n;
}
HRESULT Surface::GetDevice(IDirect3DDevice8** device) {
    *device = m_device;
    m_device->AddRef();
    return D3D_OK;
}
HRESULT Surface::GetContainer(REFIID, void** container) {
    if (!m_container) return E_NOINTERFACE;
    *container = static_cast<IDirect3DTexture8*>(m_container);
    m_container->AddRef();
    return D3D_OK;
}
HRESULT Surface::GetDesc(D3DSURFACE_DESC8* d) {
    const Image& i = *m_image;
    d->Format = i.format;
    d->Type = D3DRTYPE_SURFACE;
    d->Usage = i.usage;
    d->Pool = i.pool;
    d->Size = i.Pitch(m_level) * i.Rows(m_level);
    // (textures are never multisampled in D3D8, whatever MSAA= makes of their render targets)
    d->MultiSampleType = static_cast<D3DMULTISAMPLE_TYPE>(m_container || i.samples == SDL_GPU_SAMPLECOUNT_1 ? 0 : 1 << i.samples);
    d->Width = i.Width(m_level);
    d->Height = i.Height(m_level);
    return D3D_OK;
}
HRESULT Surface::LockRect(D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) { return m_image->Lock(m_level, locked, rect, flags); }
HRESULT Surface::UnlockRect() { return m_image->Unlock(m_level); }

// --- textures -------------------------------------------------------------------------------------------------------
Texture::~Texture() {
    for (Surface* s : m_levels) delete s;
    m_image.Destroy();
}
HRESULT Texture::QueryInterface(REFIID, void** out) {
    *out = this;
    AddRef();
    return S_OK;
}
ULONG Texture::Release() {
    ULONG n = --m_refs;
    if (!n) delete this;
    return n;
}
HRESULT Texture::GetDevice(IDirect3DDevice8** device) {
    *device = m_device;
    m_device->AddRef();
    return D3D_OK;
}
HRESULT Texture::GetLevelDesc(UINT level, D3DSURFACE_DESC8* desc) {
    IDirect3DSurface8* s;
    if (GetSurfaceLevel(level, &s) != D3D_OK) return kInvalidCall;
    s->GetDesc(desc);
    s->Release();
    return D3D_OK;
}
HRESULT Texture::GetSurfaceLevel(UINT level, IDirect3DSurface8** surface) {
    if (level >= m_image.levels) return kInvalidCall;
    if (m_levels.empty()) m_levels.assign(m_image.levels, nullptr);
    if (!m_levels[level]) m_levels[level] = new Surface(m_device, this, &m_image, level);
    *surface = m_levels[level];
    AddRef();
    return D3D_OK;
}
HRESULT Texture::LockRect(UINT level, D3DLOCKED_RECT* locked, const RECT* rect, DWORD flags) {
    return m_image.Lock(level, locked, rect, flags);
}
HRESULT Texture::UnlockRect(UINT level) { return m_image.Unlock(level); }

// --- buffers --------------------------------------------------------------------------------------------------------
HRESULT BufferData::Lock(UINT offset, UINT n, BYTE** data, DWORD) {
    if (offset > size) return kInvalidCall;
    if (!n || offset + n > size) n = size - offset;
    Core& core = GetCore();
    if (!Streamed() && usedSerial == core.serial) core.Flush();  // the batch drew with the bytes as they are
    *data = shadow.data() + offset;
    lockLo = offset, lockHi = offset + n;
    return D3D_OK;
}

HRESULT BufferData::Unlock() {
    if (!Streamed() && lockHi > lockLo) GetCore().UploadBuffer(this, lockLo, lockHi - lockLo);
    lockLo = lockHi = 0;
    return D3D_OK;
}

template <class I> Buffer<I>::~Buffer() { GetCore().Release(m_data.gpu); }
template <class I> HRESULT Buffer<I>::QueryInterface(REFIID, void** out) {
    *out = this;
    AddRef();
    return S_OK;
}
template <class I> HRESULT Buffer<I>::GetDevice(IDirect3DDevice8** device) {
    *device = m_device;
    m_device->AddRef();
    return D3D_OK;
}
template <> D3DRESOURCETYPE VertexBuffer::GetType() { return D3DRTYPE_VERTEXBUFFER; }
template <> D3DRESOURCETYPE IndexBuffer::GetType() { return D3DRTYPE_INDEXBUFFER; }
template <> HRESULT VertexBuffer::GetDesc(D3DVERTEXBUFFER_DESC* d) {
    *d = {D3DFMT_VERTEXDATA, D3DRTYPE_VERTEXBUFFER, m_data.usage, m_data.pool, m_data.size, m_data.fvf};
    return D3D_OK;
}
template <> HRESULT IndexBuffer::GetDesc(D3DINDEXBUFFER_DESC* d) {
    *d = {m_data.format, D3DRTYPE_INDEXBUFFER, m_data.usage, m_data.pool, m_data.size};
    return D3D_OK;
}
template class Buffer<IDirect3DVertexBuffer8>;
template class Buffer<IDirect3DIndexBuffer8>;

// A buffer of `length` bytes: streamed with each draw when dynamic (or in system memory), else on the GPU too.
bool CreateBuffer(BufferData& b, UINT length, DWORD usage, D3DPOOL pool, bool index) {
    b.size = length, b.usage = usage, b.pool = pool;
    b.shadow.assign(length, 0);
    if ((usage & D3DUSAGE_DYNAMIC) || pool == D3DPOOL_SYSTEMMEM) return true;
    SDL_GPUBufferCreateInfo info{index ? SDL_GPU_BUFFERUSAGE_INDEX : SDL_GPU_BUFFERUSAGE_VERTEX, (length + 3) & ~3u, 0};
    b.gpu = SDL_CreateGPUBuffer(GetCore().gpu, &info);
    if (!b.gpu) Log("Vulkan: buffer of %u bytes: %s", length, SDL_GetError());
    return b.gpu != nullptr;
}

}  // namespace vk8
