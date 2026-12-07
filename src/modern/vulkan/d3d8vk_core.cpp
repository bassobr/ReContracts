// Renderer=Vulkan: the SDL GPU side - device, window, batches (recorded draws replayed after their uploads),
// pipelines, samplers - and the pure translation of the vertex state (FillVertex).
#include "log.h"
#include "modern/modern.h"
#include "modern/vulkan/d3d8vk.h"
#include <cmath>
#include <cstring>

namespace vk8 {

static const uint32_t kVertexCode[] =
#include "ff.vert.inc"
    ;
static const uint32_t kFragmentCode[] =
#include "ff.frag.inc"
    ;
static const uint32_t kPresentVertexCode[] =
#include "present.vert.inc"
    ;
static const uint32_t kPresentFragmentCode[] =
#include "present.frag.inc"
    ;

Core& GetCore() {
    static Core core;
    return core;
}

static SDL_GPUShader* MakeShader(SDL_GPUDevice* gpu, const uint32_t* code, size_t size, SDL_GPUShaderStage stage,
                                 uint32_t samplers) {
    SDL_GPUShaderCreateInfo info{};
    info.code_size = size;
    info.code = reinterpret_cast<const Uint8*>(code);
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_samplers = samplers;
    info.num_uniform_buffers = 1;
    SDL_GPUShader* shader = SDL_CreateGPUShader(gpu, &info);
    if (!shader) Log("Vulkan: shader: %s", SDL_GetError());
    return shader;
}

bool Core::Open(HWND hwnd) {
    if (!ModernSdlInit(SDL_INIT_VIDEO)) return false;
    if (!gpu) {
        gpu = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, ModernSetting("VulkanDebug", 0) != 0, "vulkan");
        if (!gpu) {
            Log("Vulkan: SDL_CreateGPUDevice: %s", SDL_GetError());
            return false;
        }
        Log("Vulkan: SDL GPU device, driver %s", SDL_GetGPUDeviceDriver(gpu));
        vertexShader = MakeShader(gpu, kVertexCode, sizeof(kVertexCode), SDL_GPU_SHADERSTAGE_VERTEX, 0);
        fragmentShader = MakeShader(gpu, kFragmentCode, sizeof(kFragmentCode), SDL_GPU_SHADERSTAGE_FRAGMENT, kSamplers);
        if (!SDL_GPUTextureSupportsFormat(gpu, depthFormat, SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET))
            depthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT;
        SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, kTransferSize, 0};
        transfer = SDL_CreateGPUTransferBuffer(gpu, &t);
        SDL_GPUBufferCreateInfo b{SDL_GPU_BUFFERUSAGE_VERTEX | SDL_GPU_BUFFERUSAGE_INDEX, kTransferSize, 0};
        stream = SDL_CreateGPUBuffer(gpu, &b);
        b.size = 16;
        defaults = SDL_CreateGPUBuffer(gpu, &b);
        SDL_GPUTextureCreateInfo w{};
        w.type = SDL_GPU_TEXTURETYPE_2D;
        w.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        w.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        w.width = w.height = w.layer_count_or_depth = w.num_levels = 1;
        white = SDL_CreateGPUTexture(gpu, &w);
        if (!transfer || !stream || !defaults || !white || !vertexShader || !fragmentShader) {
            Log("Vulkan: device objects: %s", SDL_GetError());
            return false;
        }
        uint32_t offset;
        const float zero[4] = {0, 0, 0, 1};
        memcpy(UploadSpace(16, &offset), zero, 16);
        uploads.push_back({nullptr, defaults, nullptr, 0, 0, 0, offset, 16, 0});
        const uint32_t texel = 0xffffffff;
        memcpy(UploadSpace(4, &offset), &texel, 4);
        uploads.push_back({nullptr, nullptr, white, 0, 1, 1, offset, 4, 0});
        Flush();
    }
    return true;
}

// The game's window as SDL's, claimed for presenting - once it is visible: SDL takes its visibility from the window
// as it finds it and never learns of changes (its window procedure is taken out again, see below).
// The window let go (swapchain, surface, SDL's window) - while its HWND still exists: the device that presented to it
// is released before the game destroys the window (a render switch, 0x41c3c0).
void Core::Unclaim() {
    if (!window) return;
    Log("Vulkan: window %p let go%s", static_cast<void*>(hwnd), IsWindow(hwnd) ? "" : " (already destroyed)");
    Submit(true);
    SDL_ReleaseWindowFromGPUDevice(gpu, window);
    SDL_DestroyWindow(window);
    window = nullptr;
    hwnd = nullptr;
    if (presentPipeline) SDL_ReleaseGPUGraphicsPipeline(gpu, presentPipeline), presentPipeline = nullptr;  // (swapchain format)
    presentFormat = {};
}

bool Core::Claim(HWND hwnd, SDL_GPUPresentMode mode) {
    if (window && this->hwnd != hwnd) Unclaim();
    if (!window) {
        if (!IsWindowVisible(hwnd)) return false;
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, hwnd);
        SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_VULKAN_BOOLEAN, true);
        LONG_PTR procedure = GetWindowLongPtrA(hwnd, GWLP_WNDPROC);
        window = SDL_CreateWindowWithProperties(props);
        SDL_DestroyProperties(props);
        // SDL hooks its window procedure in front of the game's: taken out again (it pins the size of a window it
        // thinks fixed and queues events nobody reads). Size changes are checked at Present.
        SetWindowLongPtrA(hwnd, GWLP_WNDPROC, procedure);
        if (!window || !SDL_ClaimWindowForGPUDevice(gpu, window)) {
            Log("Vulkan: the game's window: %s", SDL_GetError());
            if (window) SDL_DestroyWindow(window);
            window = nullptr;
            return false;
        }
        this->hwnd = hwnd;
        presentMode = SDL_GPU_PRESENTMODE_VSYNC;
        swapchainWidth = swapchainHeight = 0;
    }
    // A size change of the window (SDL does not see its messages) or another present mode: the swapchain made anew.
    RECT client{};
    GetClientRect(hwnd, &client);
    if (mode != presentMode || static_cast<Uint32>(client.right) != swapchainWidth ||
        static_cast<Uint32>(client.bottom) != swapchainHeight) {
        if (mode != SDL_GPU_PRESENTMODE_VSYNC && !SDL_WindowSupportsGPUPresentMode(gpu, window, mode))
            mode = SDL_GPU_PRESENTMODE_MAILBOX;
        bool done = SDL_SetGPUSwapchainParameters(gpu, window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, mode);
        Log("Vulkan: window %p %ldx%ld, present mode %d%s%s", static_cast<void*>(hwnd), client.right, client.bottom, mode,
            done ? "" : " failed: ", done ? "" : SDL_GetError());
        presentMode = mode, swapchainWidth = client.right, swapchainHeight = client.bottom;
    }
    return true;
}

// The game's gamma ramp as a 256 x 1 lookup (8 bits per channel); none while it is the identity.
void Core::SetRamp(const D3DGAMMARAMP& r) {
    bool identity = true;
    for (int i = 0; i < 256 && identity; ++i)
        identity = r.red[i] >> 8 == i && r.green[i] >> 8 == i && r.blue[i] >> 8 == i;
    if (identity) {
        Release(ramp);
        ramp = nullptr;
        return;
    }
    if (!ramp) {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = 256, info.height = info.layer_count_or_depth = info.num_levels = 1;
        ramp = SDL_CreateGPUTexture(gpu, &info);
        if (!ramp) return;
    }
    uint32_t offset;
    auto* texels = reinterpret_cast<uint32_t*>(UploadSpace(1024, &offset));
    if (!texels) return;
    for (int i = 0; i < 256; ++i) texels[i] = 0xff000000u | (r.red[i] >> 8) << 16 | (r.green[i] >> 8) << 8 | r.blue[i] >> 8;
    uploads.push_back({nullptr, nullptr, ramp, 0, 256, 1, offset, 1024, 0});
}

// The back buffer into `place` of the swapchain image: upscale, sharpen and/or apply the gamma ramp. One pass for all
// three; the plain SDL blit stays for the fast path (linear, no ramp, no sharpening).
bool Core::PresentPass(SDL_GPUCommandBuffer* c, SDL_GPUTexture* swapchain, SDL_GPUTexture* back, UINT backWidth,
                       UINT backHeight, const SDL_GPUViewport& place, int mode, float sharpness, bool gamma) {
    if (!gpu || !c || !swapchain || !back) return false;
    static bool logged = false;
    if (!logged) {
        Log("Vulkan: present pass mode %d, gamma %d", mode, gamma ? 1 : 0);
        logged = true;
    }
    SDL_GPUTextureFormat format = SDL_GetGPUSwapchainTextureFormat(gpu, window);
    if (presentPipeline && presentFormat != format) {
        SDL_ReleaseGPUGraphicsPipeline(gpu, presentPipeline);
        presentPipeline = nullptr;
    }
    if (!presentPipeline) {
        if (!presentVertex)
            presentVertex = MakeShader(gpu, kPresentVertexCode, sizeof(kPresentVertexCode), SDL_GPU_SHADERSTAGE_VERTEX, 0);
        if (!presentFragment)
            presentFragment = MakeShader(gpu, kPresentFragmentCode, sizeof(kPresentFragmentCode), SDL_GPU_SHADERSTAGE_FRAGMENT, 2);
        SDL_GPUColorTargetDescription target{};
        target.format = format;
        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = presentVertex, info.fragment_shader = presentFragment;
        info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        if (presentVertex && presentFragment) presentPipeline = SDL_CreateGPUGraphicsPipeline(gpu, &info);
        if (!presentPipeline) {
            Log("Vulkan: present pass: %s", SDL_GetError());
            return false;
        }
        presentFormat = format;
    }
    SDL_GPUColorTargetInfo color{};
    color.texture = swapchain;
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.clear_color = {0, 0, 0, 1};
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &color, 1, nullptr);
    if (!pass) return false;
    SDL_BindGPUGraphicsPipeline(pass, presentPipeline);
    SDL_SetGPUViewport(pass, &place);
    SDL_GPUTextureSamplerBinding bindings[2] = {{back, Sampler(2 | 2 << 3 | 3 << 9 | 3 << 12)},   // linear, clamped
                                                 {ramp ? ramp : white, Sampler(1 | 1 << 3 | 3 << 9 | 3 << 12)}};  // point, clamped
    SDL_BindGPUFragmentSamplers(pass, 0, bindings, 2);
    struct {
        float sourceSize[4];
        float params[4];
    } u = {{static_cast<float>(backWidth), static_cast<float>(backHeight), 1.0f / static_cast<float>(backWidth),
            1.0f / static_cast<float>(backHeight)},
           {static_cast<float>(mode), sharpness, gamma ? 1.0f : 0.0f, 0.0f}};
    SDL_PushGPUFragmentUniformData(c, 0, &u, sizeof u);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    return true;
}

SDL_GPUCommandBuffer* Core::Cmd() {
    if (!cmd) cmd = SDL_AcquireGPUCommandBuffer(gpu);
    return cmd;
}

uint8_t* Core::StreamSpace(uint32_t size, uint32_t* offset) {
    uint32_t at = (streamUsed + 15) & ~15u;
    if (at + size > kTransferSize - uploadUsed) {
        // ponytail: a full transfer buffer (level loads) waits for the GPU, bounding what stays mapped (32-bit process).
        Submit(true);
        at = 0;
        if (size > kTransferSize) return nullptr;
    }
    if (!mapped) mapped = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(gpu, transfer, true));
    if (!mapped) return nullptr;
    streamUsed = at + size;
    *offset = at;
    return mapped + at;
}

void Core::ReserveStream(uint32_t size) {
    uint32_t at = (streamUsed + 15) & ~15u;
    if (at + size + 32 > kTransferSize - uploadUsed) Submit(true);  // (+32: the alignment of the streams after the first)
}

uint32_t Core::Stream(const void* data, uint32_t size) {
    uint32_t offset = 0;
    if (uint8_t* p = StreamSpace(size, &offset)) memcpy(p, data, size);
    return offset;
}

uint8_t* Core::UploadSpace(uint32_t size, uint32_t* offset) {
    uint32_t need = (size + 15) & ~15u;
    if (need > kTransferSize / 4) return nullptr;  // (the caller takes a transfer buffer of its own)
    if (((streamUsed + 15) & ~15u) + uploadUsed + need > kTransferSize) Submit(true);
    if (!mapped) mapped = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(gpu, transfer, true));
    if (!mapped) return nullptr;
    uploadUsed += need;
    *offset = kTransferSize - uploadUsed;
    return mapped + *offset;
}

// The texels of one level as the GPU takes them (converted to B8G8R8A8 where the format needs it).
void Core::UploadImage(Image* image, UINT level) {
    if (!image->gpu || level >= image->shadow.size() || image->shadow[level].empty()) return;
    UINT w = image->Width(level), h = image->Height(level), pitch = image->Pitch(level), rows = image->Rows(level);
    const uint8_t* source = image->shadow[level].data();
    uint8_t convert = image->gpuFormat.convert;
    uint32_t size = convert ? w * h * 4 : pitch * rows;
    uint32_t offset = 0;
    SDL_GPUTransferBuffer* own = nullptr;
    uint8_t* out = UploadSpace(size, &offset);
    if (!out) {
        SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, size, 0};
        own = SDL_CreateGPUTransferBuffer(gpu, &t);
        out = own ? static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(gpu, own, false)) : nullptr;
        if (!out) {
            Log("Vulkan: upload of %ux%u: %s", w, h, SDL_GetError());
            return;
        }
    }
    if (convert) {
        for (UINT y = 0; y < h; ++y) ConvertRow(convert, source + y * pitch, w, reinterpret_cast<uint32_t*>(out) + y * w);
    } else {
        memcpy(out, source, size);
    }
    if (own) {
        SDL_UnmapGPUTransferBuffer(gpu, own);
        deadTransfers.push_back(own);
    }
    uploads.push_back({own, nullptr, image->gpu, level, w, h, offset, size, 0});
}

void Core::UploadBuffer(BufferData* buffer, UINT offset, UINT size) {
    if (!buffer->gpu || !size) return;
    for (UINT done = 0; done < size;) {  // (in pieces the transfer buffer takes)
        UINT n = size - done < kTransferSize / 4 ? size - done : kTransferSize / 4;
        uint32_t at = 0;
        uint8_t* out = UploadSpace(n, &at);
        if (!out) return;
        memcpy(out, buffer->shadow.data() + offset + done, n);
        uploads.push_back({nullptr, buffer->gpu, nullptr, 0, 0, 0, at, n, offset + done});
        done += n;
    }
}

void Core::PushUniforms(const VertexUniforms& vertex, uint32_t vertexSize, const FragmentUniforms& fragment, DrawCmd& d) {
    d.vertexUniforms = d.fragmentUniforms = -1;
    d.vertexSize = vertexSize;
    auto push = [&](const void* data, size_t size) {
        int32_t at = static_cast<int32_t>(uniforms.size());
        uniforms.resize(uniforms.size() + size);
        memcpy(uniforms.data() + at, data, size);
        return at;
    };
    if (!uniformsValid || vertexSize != lastVertexSize || memcmp(&vertex, &lastVertex, vertexSize)) {
        d.vertexUniforms = push(&vertex, vertexSize);
        memcpy(&lastVertex, &vertex, vertexSize);
        lastVertexSize = vertexSize;
    }
    if (!uniformsValid || memcmp(&fragment, &lastFragment, sizeof(fragment))) {
        d.fragmentUniforms = push(&fragment, sizeof(fragment));
        lastFragment = fragment;
    }
    uniformsValid = true;
}

void Core::Flush() {
    Timed timed{replayTicks};
    drawCount += draws.size();
    if (mapped) {
        SDL_UnmapGPUTransferBuffer(gpu, transfer);
        mapped = nullptr;
    }
    if (!passes.empty() || !uploads.empty() || streamUsed) {
        SDL_GPUCommandBuffer* c = Cmd();
        if (streamUsed || !uploads.empty()) {
            SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(c);
            if (streamUsed) {
                SDL_GPUTransferBufferLocation from{transfer, 0};
                SDL_GPUBufferRegion to{stream, 0, streamUsed};
                SDL_UploadToGPUBuffer(copy, &from, &to, true);
            }
            for (const Upload& u : uploads) {
                SDL_GPUTransferBuffer* t = u.from ? u.from : transfer;
                if (u.buffer) {
                    SDL_GPUTransferBufferLocation from{t, u.source};
                    SDL_GPUBufferRegion to{u.buffer, u.destination, u.size};
                    SDL_UploadToGPUBuffer(copy, &from, &to, false);
                } else {
                    SDL_GPUTextureTransferInfo from{t, u.source, 0, 0};
                    SDL_GPUTextureRegion to{u.texture, u.level, 0, 0, 0, 0, u.width, u.height, 1};
                    SDL_UploadToGPUTexture(copy, &from, &to, false);
                }
            }
            SDL_EndGPUCopyPass(copy);
        }
        for (size_t i = 0; i < passes.size(); ++i) {
            const PassCmd& p = passes[i];
            size_t end = i + 1 < passes.size() ? passes[i + 1].firstDraw : draws.size();
            SDL_GPUColorTargetInfo color{};
            color.texture = p.color;
            color.load_op = p.colorLoad;
            color.clear_color = p.clearColor;
            color.store_op = p.resolve ? SDL_GPU_STOREOP_RESOLVE_AND_STORE : SDL_GPU_STOREOP_STORE;
            color.resolve_texture = p.resolve;
            SDL_GPUDepthStencilTargetInfo depth{};
            depth.texture = p.depth;
            depth.load_op = p.depthLoad;
            depth.store_op = SDL_GPU_STOREOP_STORE;
            depth.stencil_load_op = p.stencilLoad;
            depth.stencil_store_op = SDL_GPU_STOREOP_STORE;
            depth.clear_depth = p.clearDepth;
            depth.clear_stencil = p.clearStencil;
            SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(c, &color, 1, p.depth ? &depth : nullptr);
            if (!pass) {
                Log("Vulkan: render pass: %s", SDL_GetError());
                continue;
            }
            SDL_GPUGraphicsPipeline* bound = nullptr;
            for (size_t j = p.firstDraw; j < end; ++j) {
                const DrawCmd& d = draws[j];
                if (d.pipeline != bound) SDL_BindGPUGraphicsPipeline(pass, bound = d.pipeline);
                SDL_SetGPUViewport(pass, &d.viewport);
                SDL_SetGPUScissor(pass, &d.scissor);
                SDL_SetGPUStencilReference(pass, d.stencilRef);
                SDL_GPUBufferBinding vertices[2] = {{d.vertexBuffer ? d.vertexBuffer : stream, d.vertexOffset}, {defaults, 0}};
                SDL_BindGPUVertexBuffers(pass, 0, vertices, 2);
                if (d.indexSize) {
                    SDL_GPUBufferBinding indices{d.indexBuffer ? d.indexBuffer : stream, d.indexOffset};
                    SDL_BindGPUIndexBuffer(pass, &indices,
                                           d.indexSize == 4 ? SDL_GPU_INDEXELEMENTSIZE_32BIT : SDL_GPU_INDEXELEMENTSIZE_16BIT);
                }
                SDL_BindGPUFragmentSamplers(pass, 0, d.textures, kSamplers);
                if (d.vertexUniforms >= 0) SDL_PushGPUVertexUniformData(c, 0, uniforms.data() + d.vertexUniforms, d.vertexSize);
                if (d.fragmentUniforms >= 0)
                    SDL_PushGPUFragmentUniformData(c, 0, uniforms.data() + d.fragmentUniforms, sizeof(FragmentUniforms));
                if (d.indexSize) SDL_DrawGPUIndexedPrimitives(pass, d.count, 1, d.first, d.baseVertex, 0);
                else SDL_DrawGPUPrimitives(pass, d.count, 1, d.first, 0);
            }
            SDL_EndGPURenderPass(pass);
        }
        ++flushes;
    }
    passes.clear();
    draws.clear();
    uniforms.clear();
    uploads.clear();
    streamUsed = uploadUsed = 0;
    uniformsValid = false;
    for (SDL_GPUTexture* t : deadTextures) SDL_ReleaseGPUTexture(gpu, t);
    for (SDL_GPUBuffer* b : deadBuffers) SDL_ReleaseGPUBuffer(gpu, b);
    for (SDL_GPUTransferBuffer* t : deadTransfers) SDL_ReleaseGPUTransferBuffer(gpu, t);
    deadTextures.clear();
    deadBuffers.clear();
    deadTransfers.clear();
    ++serial;
}

void Core::Submit(bool wait) {
    Flush();
    if (!cmd) return;
    if (wait) {
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        if (fence) {
            SDL_WaitForGPUFences(gpu, true, &fence, 1);
            SDL_ReleaseGPUFence(gpu, fence);
        }
    } else {
        SDL_SubmitGPUCommandBuffer(cmd);
    }
    cmd = nullptr;
}

// A level of a GPU-written texture back into its copy in memory (B8G8R8A8 = A8R8G8B8 / X8R8G8B8).
void Core::Readback(Image* image, UINT level) {
    UINT w = image->Width(level), h = image->Height(level);
    Flush();
    SDL_GPUTransferBufferCreateInfo t{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, w * h * 4, 0};
    SDL_GPUTransferBuffer* down = SDL_CreateGPUTransferBuffer(gpu, &t);
    if (!down) return;
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(Cmd());
    SDL_GPUTextureRegion from{image->gpu, level, 0, 0, 0, 0, w, h, 1};
    SDL_GPUTextureTransferInfo to{down, 0, 0, 0};
    SDL_DownloadFromGPUTexture(copy, &from, &to);
    SDL_EndGPUCopyPass(copy);
    Submit(true);
    auto& shadow = image->shadow[level];
    shadow.resize(image->Pitch(level) * image->Rows(level));
    if (auto* p = static_cast<const uint8_t*>(SDL_MapGPUTransferBuffer(gpu, down, false))) {
        if (image->Pitch(level) == w * 4) memcpy(shadow.data(), p, w * h * 4);
        SDL_UnmapGPUTransferBuffer(gpu, down);
    }
    SDL_ReleaseGPUTransferBuffer(gpu, down);
}

uint16_t Core::FragmentVariant(const FragmentUniforms& u) {
    std::array<int32_t, kFragmentSpecs> values;
    if (!FragmentSpecialization(u, values.data())) return 0;
    auto found = fragmentVariants.find(values);
    if (found != fragmentVariants.end()) return found->second;
    if (fragmentShaders.empty()) fragmentShaders.push_back(fragmentShader);  // (variant 0: the generic one)
    uint16_t id = 0;
    if (fragmentShaders.size() < 4096) {
        std::vector<uint32_t> code(kFragmentCode, kFragmentCode + sizeof(kFragmentCode) / 4);
        SpecializeSpirv(code.data(), code.size(), values.data(), kFragmentSpecs);
        if (SDL_GPUShader* s = MakeShader(gpu, code.data(), code.size() * 4, SDL_GPU_SHADERSTAGE_FRAGMENT, kSamplers)) {
            id = static_cast<uint16_t>(fragmentShaders.size());
            fragmentShaders.push_back(s);
        }
    }
    fragmentVariants[values] = id;
    return id;
}

SDL_GPUGraphicsPipeline* Core::Pipeline(const PipelineKey& key, const VertexLayout& l) {
    auto found = pipelines.find(key);
    if (found != pipelines.end()) return found->second;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    SDL_GPUColorTargetDescription target{};
    Describe(key, info, target);
    info.vertex_shader = vertexShader;
    info.fragment_shader = key.variant < fragmentShaders.size() ? fragmentShaders[key.variant] : fragmentShader;

    SDL_GPUVertexBufferDescription buffers[2] = {{0, l.stride, SDL_GPU_VERTEXINPUTRATE_VERTEX, 0},
                                                 {1, 16, SDL_GPU_VERTEXINPUTRATE_INSTANCE, 0}};
    SDL_GPUVertexAttribute attributes[LOC_COUNT];
    for (uint32_t i = 0; i < LOC_COUNT; ++i) {
        if (l.offset[i] == VertexLayout::kMissing) attributes[i] = {i, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 0};
        else attributes[i] = {i, 0, l.format[i], l.offset[i]};
    }
    info.vertex_input_state = {buffers, 2, attributes, LOC_COUNT};
    SDL_GPUGraphicsPipeline* p = SDL_CreateGPUGraphicsPipeline(gpu, &info);
    if (!p) Log("Vulkan: pipeline (fvf %x, primitive %u): %s", key.fvf, key.primitive, SDL_GetError());
    pipelines[key] = p;
    return p;
}

uint64_t SamplerKey(const uint32_t* t, int anisotropy) {
    uint32_t minFilter = t[TSS_MINFILTER] & 7, magFilter = t[TSS_MAGFILTER] & 7, maxAniso = t[TSS_MAXANISOTROPY];
    if (anisotropy > 1 && minFilter >= 2) minFilter = 3, maxAniso = static_cast<uint32_t>(anisotropy);  // (setting)
    uint64_t k = minFilter | magFilter << 3 | (t[TSS_MIPFILTER] & 7) << 6 | (t[TSS_ADDRESSU] & 7) << 9 |
                 (t[TSS_ADDRESSV] & 7) << 12 | (maxAniso > 16 ? 16 : maxAniso) << 15 |
                 (t[TSS_MAXMIPLEVEL] > 15 ? 15 : t[TSS_MAXMIPLEVEL]) << 20;
    return k | static_cast<uint64_t>(t[TSS_MIPMAPLODBIAS]) << 32;
}

SDL_GPUSampler* Core::Sampler(uint64_t k) {
    auto found = samplers.find(k);
    if (found != samplers.end()) return found->second;
    auto filter = [](uint64_t f) { return f >= 2 ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST; };
    auto address = [](uint64_t a) {
        switch (a) {
        case 2: return SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT;
        case 3:
        case 4:  // BORDER (not in SDL GPU; not in the caps either)
        case 5: return SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        default: return SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        }
    };
    uint64_t minFilter = k & 7, magFilter = k >> 3 & 7, mip = k >> 6 & 7, aniso = k >> 15 & 31, maxMip = k >> 20 & 15;
    uint32_t bias = static_cast<uint32_t>(k >> 32);
    SDL_GPUSamplerCreateInfo info{};
    info.min_filter = filter(minFilter);
    info.mag_filter = filter(magFilter);
    info.mipmap_mode = mip == 2 ? SDL_GPU_SAMPLERMIPMAPMODE_LINEAR : SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    info.address_mode_u = address(k >> 9 & 7);
    info.address_mode_v = address(k >> 12 & 7);
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
    memcpy(&info.mip_lod_bias, &bias, 4);
    info.min_lod = static_cast<float>(maxMip);
    info.max_lod = mip ? 1000.0f : static_cast<float>(maxMip);  // MIPFILTER NONE: the top level only
    info.enable_anisotropy = (minFilter == 3 || magFilter == 3) && aniso > 1;
    info.max_anisotropy = static_cast<float>(aniso);
    SDL_GPUSampler* s = SDL_CreateGPUSampler(gpu, &info);
    if (!s) Log("Vulkan: sampler: %s", SDL_GetError());
    samplers[k] = s;
    return s;
}

// --- state ----------------------------------------------------------------------------------------------------------
static float Bits(uint32_t v) {
    float f;
    memcpy(&f, &v, 4);
    return f;
}
static uint32_t BitsOf(float f) {
    uint32_t v;
    memcpy(&v, &f, 4);
    return v;
}
static void Identity(D3DMATRIX& m) {
    memset(&m, 0, sizeof(m));
    m._11 = m._22 = m._33 = m._44 = 1.0f;
}

void DefaultState(State& s, bool depth) {
    memset(&s, 0, sizeof(s));
    uint32_t* r = s.rs;
    r[RS_ZENABLE] = depth;
    r[RS_FILLMODE] = 3;
    r[RS_SHADEMODE] = 2;
    r[RS_ZWRITEENABLE] = 1;
    r[16] = 1;  // LASTPIXEL
    r[RS_SRCBLEND] = 2;
    r[RS_DESTBLEND] = 1;
    r[RS_CULLMODE] = 3;
    r[RS_ZFUNC] = 4;
    r[RS_ALPHAFUNC] = 8;
    r[RS_FOGEND] = BitsOf(1.0f);
    r[RS_FOGDENSITY] = BitsOf(1.0f);
    r[RS_STENCILFAIL] = r[RS_STENCILZFAIL] = r[RS_STENCILPASS] = 1;
    r[RS_STENCILFUNC] = 8;
    r[RS_STENCILMASK] = r[RS_STENCILWRITEMASK] = 0xffffffff;
    r[RS_TEXTUREFACTOR] = 0xffffffff;
    r[136] = 1;  // CLIPPING
    r[RS_LIGHTING] = 1;
    r[RS_COLORVERTEX] = 1;
    r[RS_LOCALVIEWER] = 1;
    r[RS_DIFFUSEMATERIALSOURCE] = 1;
    r[RS_SPECULARMATERIALSOURCE] = 2;
    r[154] = BitsOf(1.0f);  // POINTSIZE
    r[155] = BitsOf(1.0f);  // POINTSIZE_MIN
    r[158] = BitsOf(1.0f);  // POINTSCALE_A
    r[161] = 1;             // MULTISAMPLEANTIALIAS
    r[162] = 0xffffffff;    // MULTISAMPLEMASK
    r[166] = BitsOf(64.0f); // POINTSIZE_MAX
    r[RS_COLORWRITEENABLE] = 0xf;
    r[RS_BLENDOP] = 1;
    for (int i = 0; i < kStages; ++i) {
        uint32_t* t = s.tss[i];
        t[TSS_COLOROP] = i ? TOP_DISABLE : TOP_MODULATE;
        t[TSS_COLORARG1] = t[TSS_ALPHAARG1] = TA_TEXTURE;
        t[TSS_COLORARG2] = t[TSS_ALPHAARG2] = TA_CURRENT;
        t[TSS_ALPHAOP] = i ? TOP_DISABLE : TOP_SELECTARG1;
        t[TSS_TEXCOORDINDEX] = i;
        t[TSS_ADDRESSU] = t[TSS_ADDRESSV] = t[TSS_ADDRESSW] = 1;
        t[TSS_MAGFILTER] = t[TSS_MINFILTER] = 1;
        t[TSS_MAXANISOTROPY] = 1;
        t[TSS_COLORARG0] = t[TSS_ALPHAARG0] = t[TSS_RESULTARG] = TA_CURRENT;
        Identity(s.texture[i]);
    }
    Identity(s.world);
    Identity(s.view);
    Identity(s.projection);
    s.viewport.MaxZ = 1.0f;
}

static void Multiply(const D3DMATRIX& a, const D3DMATRIX& b, D3DMATRIX& out) {
    D3DMATRIX r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j] + a.m[i][3] * b.m[3][j];
    out = r;
}

static void Colour(const D3DCOLORVALUE& c, float* out) { out[0] = c.r, out[1] = c.g, out[2] = c.b, out[3] = c.a; }

void FillVertex(const State& s, uint32_t fvf, VertexUniforms& u) {
    memset(&u, 0, sizeof(u));
    const uint32_t* rs = s.rs;
    D3DMATRIX wv, wvp;
    Multiply(s.world, s.view, wv);
    Multiply(wv, s.projection, wvp);
    memcpy(u.wvp, &wvp, 64);
    memcpy(u.wv, &wv, 64);
    // Normals: n * inverse(WV)^T over the upper 3x3 (cofactors / determinant).
    const auto& a = wv.m;
    float c[3][3] = {{a[1][1] * a[2][2] - a[1][2] * a[2][1], a[1][2] * a[2][0] - a[1][0] * a[2][2], a[1][0] * a[2][1] - a[1][1] * a[2][0]},
                     {a[0][2] * a[2][1] - a[0][1] * a[2][2], a[0][0] * a[2][2] - a[0][2] * a[2][0], a[0][1] * a[2][0] - a[0][0] * a[2][1]},
                     {a[0][1] * a[1][2] - a[0][2] * a[1][1], a[0][2] * a[1][0] - a[0][0] * a[1][2], a[0][0] * a[1][1] - a[0][1] * a[1][0]}};
    float det = a[0][0] * c[0][0] + a[0][1] * c[0][1] + a[0][2] * c[0][2];
    float inv = det != 0.0f ? 1.0f / det : 0.0f;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) u.normalMatrix[i * 4 + j] = c[i][j] * inv;  // (cofactor matrix = inverse transposed)
    u.normalMatrix[15] = 1.0f;
    for (int i = 0; i < 4; ++i) memcpy(u.texMatrix[i], &s.texture[i], 64);
    const D3DVIEWPORT8& v = s.viewport;
    u.viewport[0] = static_cast<float>(v.X), u.viewport[1] = static_cast<float>(v.Y);
    u.viewport[2] = v.Width ? 2.0f / static_cast<float>(v.Width) : 0.0f;
    u.viewport[3] = v.Height ? 2.0f / static_cast<float>(v.Height) : 0.0f;
    u.depthRange[0] = v.MinZ;
    u.depthRange[1] = v.MaxZ != v.MinZ ? 1.0f / (v.MaxZ - v.MinZ) : 1.0f;
    bool pretransformed = (fvf & FVF_POSITION_MASK) == FVF_XYZRHW;
    int32_t f = 0;
    if (pretransformed) f |= kPretransformed;
    else if (rs[RS_LIGHTING]) f |= kLighting;
    if (rs[RS_NORMALIZENORMALS]) f |= kNormalize;
    if (rs[RS_SPECULARENABLE]) f |= kSpecular;
    if (rs[RS_LOCALVIEWER]) f |= kLocalViewer;
    if (rs[RS_COLORVERTEX]) f |= kColorVertex;
    if (fvf & FVF_NORMAL) f |= kHasNormal;
    if (fvf & FVF_DIFFUSE) f |= kHasDiffuse;
    if (fvf & FVF_SPECULAR) f |= kHasSpecular;
    if (rs[RS_RANGEFOGENABLE]) f |= kRangeFog;
    u.flags[0] = f;
    u.flags[1] = rs[RS_FOGENABLE] && !rs[RS_FOGTABLEMODE] ? static_cast<int32_t>(rs[RS_FOGVERTEXMODE] & 3) : 0;
    u.flags[3] = static_cast<int32_t>((rs[RS_DIFFUSEMATERIALSOURCE] & 3) | (rs[RS_AMBIENTMATERIALSOURCE] & 3) << 2 |
                                      (rs[RS_SPECULARMATERIALSOURCE] & 3) << 4 | (rs[RS_EMISSIVEMATERIALSOURCE] & 3) << 6);
    VertexLayout layout = LayoutOf(fvf);
    for (int i = 0; i < 4; ++i) {
        uint32_t index = s.tss[i][TSS_TEXCOORDINDEX], set = index & 7;
        u.texGen[i][0] = static_cast<int32_t>(set);
        u.texGen[i][1] = static_cast<int32_t>(index >> 16 & 3);
        u.texGen[i][2] = static_cast<int32_t>(s.tss[i][TSS_TEXTURETRANSFORMFLAGS] & 0x1ff);
        u.texGen[i][3] = layout.texComponents[set];
    }
    u.fog[0] = Bits(rs[RS_FOGSTART]), u.fog[1] = Bits(rs[RS_FOGEND]), u.fog[2] = Bits(rs[RS_FOGDENSITY]);
    uint32_t ambient = rs[RS_AMBIENT];
    u.ambient[0] = (ambient >> 16 & 255) / 255.0f, u.ambient[1] = (ambient >> 8 & 255) / 255.0f;
    u.ambient[2] = (ambient & 255) / 255.0f, u.ambient[3] = (ambient >> 24) / 255.0f;
    Colour(s.material.Diffuse, u.material[0]);
    Colour(s.material.Ambient, u.material[1]);
    Colour(s.material.Specular, u.material[2]);
    Colour(s.material.Emissive, u.material[3]);
    u.material[4][0] = s.material.Power;
    int n = 0;
    for (int i = 0; i < kLights; ++i) {
        if (!s.lightOn[i]) continue;
        const D3DLIGHT8& l = s.lights[i];
        VertexLight& o = u.lights[n++];
        Colour(l.Diffuse, o.diffuse);
        Colour(l.Specular, o.specular);
        Colour(l.Ambient, o.ambient);
        const auto& m = s.view.m;
        for (int j = 0; j < 3; ++j) {
            o.position[j] = l.Position.x * m[0][j] + l.Position.y * m[1][j] + l.Position.z * m[2][j] + m[3][j];
            o.direction[j] = l.Direction.x * m[0][j] + l.Direction.y * m[1][j] + l.Direction.z * m[2][j];
        }
        o.position[3] = static_cast<float>(l.Type);
        o.direction[3] = l.Range;
        o.attenuation[0] = l.Attenuation0, o.attenuation[1] = l.Attenuation1, o.attenuation[2] = l.Attenuation2;
        o.attenuation[3] = l.Falloff;
        o.spot[0] = cosf(l.Theta * 0.5f), o.spot[1] = cosf(l.Phi * 0.5f);
    }
    u.flags[2] = n;
}

}  // namespace vk8
