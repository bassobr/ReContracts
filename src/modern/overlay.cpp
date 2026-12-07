// F8 settings overlay: a small SDL_GPU 2D layer over the Vulkan present. The font atlas is rendered once with GDI
// (no font file, no extra dependency); the key table and validation are the same as ReContractsConfig.exe.
#include "modern/overlay.h"
#include "log.h"
#include "modern/config.h"
#include "modern/modern.h"
#include "modern/vulkan/d3d8vk.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
const uint32_t kVertexCode[] =
#include "overlay.vert.inc"
    ;
const uint32_t kFragmentCode[] =
#include "overlay.frag.inc"
    ;

struct Vertex {
    float x, y, u, v;
    float r, g, b, a;
};

struct Choice {
    const char* key;
    const char* values[4];
};

const Choice kChoices[] = {
    {"Renderer", {"D3D", "Vulkan", "Auto", nullptr}},
    {"WindowMode", {"original", "fullscreen", "borderless", "windowed"}},
    {"Upscaler", {"linear", "bicubic", "cas", nullptr}},
    {"PostAA", {"off", "fxaa", nullptr}},
    {"FovMode", {"original", "auto", nullptr}},
    {"Audio", {"", "OpenAL", nullptr}},
    {"HudScale", {"auto", "100", "150", "200"}},
};

struct State {
    bool open = false;
    bool initialized = false;
    int selected = 0;
    int page = 0;
    char status[96] = "";
    bool statusRestart = false;
    std::vector<int> keys;

    SDL_GPUDevice* gpu = nullptr;
    SDL_GPUTextureFormat format = SDL_GPU_TEXTUREFORMAT_INVALID;
    SDL_GPUTexture* font = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    SDL_GPUGraphicsPipeline* pipeline = nullptr;
    SDL_GPUBuffer* vbo = nullptr;
    SDL_GPUTransferBuffer* upload = nullptr;
    Uint32 capacity = 0;
    std::vector<Vertex> vertices;
    float width = 1, height = 1, scale = 1;
};
State g;

bool Hidden(const char* key) {
    static const char* const kHidden[] = {"ConfigVersion", "OverlayStart", "DebugRenderSwitch", "DebugRenderSwitchMode",
                                          "VulkanDebug", "VulkanShaders", "VulkanTrace", "VulkanMenuDemo", "GamepadDemo",
                                          "GamepadRumbleProbe", "GamepadRumbleRaw", "WidescreenTrace"};
    for (const char* hidden : kHidden)
        if (!_stricmp(key, hidden)) return true;
    return false;
}

void BuildKeys() {
    if (!g.keys.empty()) return;
    for (unsigned i = 0; i < ConfigKeyCount(); ++i)
        if (!Hidden(ConfigKeyAt(i).key)) g.keys.push_back(static_cast<int>(i));
}

const ConfigKeyInfo* SelectedKey() {
    BuildKeys();
    if (g.keys.empty()) return nullptr;
    g.selected = std::max(0, std::min(g.selected, static_cast<int>(g.keys.size()) - 1));
    return &ConfigKeyAt(static_cast<unsigned>(g.keys[g.selected]));
}

template <typename T> void Add(T& vertices, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
                               const float* color) {
    float nx0 = x * 2.0f / g.width - 1.0f, nx1 = (x + w) * 2.0f / g.width - 1.0f;
    float ny0 = 1.0f - y * 2.0f / g.height, ny1 = 1.0f - (y + h) * 2.0f / g.height;
    Vertex a{nx0, ny0, u0, v0, color[0], color[1], color[2], color[3]};
    Vertex b{nx1, ny0, u1, v0, color[0], color[1], color[2], color[3]};
    Vertex c{nx1, ny1, u1, v1, color[0], color[1], color[2], color[3]};
    Vertex d{nx0, ny1, u0, v1, color[0], color[1], color[2], color[3]};
    vertices.push_back(a), vertices.push_back(b), vertices.push_back(c);
    vertices.push_back(a), vertices.push_back(c), vertices.push_back(d);
}

void Rect(float x, float y, float w, float h, const float* color) {
    const float u = 252.0f / 256.0f, v = 252.0f / 256.0f;
    Add(g.vertices, x, y, w, h, u, v, u + 1.0f / 256.0f, v + 1.0f / 256.0f, color);
}

void Text(float x, float y, const char* text, const float* color) {
    if (!text) return;
    const float charW = 18.0f * g.scale, charH = 16.0f * g.scale;
    for (int i = 0; text[i]; ++i) {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 32 || c > 126) c = '?';
        int index = c - 32, col = index % 10, row = index / 10;
        float u0 = (col * 25.0f + 2.0f) / 256.0f, v0 = (row * 24.0f + 2.0f) / 256.0f;
        Add(g.vertices, x + i * charW, y, charW, charH, u0, v0, u0 + 21.0f / 256.0f, v0 + 16.0f / 256.0f, color);
    }
}

void ValueOf(const ConfigKeyInfo& info, char* out, unsigned size) {
    if (!strcmp(info.type, "int")) {
        int fallback = atoi(info.defaultText);
        snprintf(out, size, "%d", ModernSetting(info.key, fallback));
    } else {
        ModernSettingText(info.key, out, size);
        if (!*out) snprintf(out, size, "%s", *info.defaultText ? info.defaultText : "(empty)");
    }
}

bool ApplyTextChoice(const ConfigKeyInfo& info, int delta) {
    for (const Choice& choice : kChoices) {
        if (_stricmp(choice.key, info.key)) continue;
        int count = 0;
        while (count < 4 && choice.values[count]) ++count;
        char current[64];
        ModernSettingText(info.key, current, sizeof current);
        int at = 0;
        for (int i = 0; i < count; ++i)
            if (!_stricmp(choice.values[i], current)) at = i;
        at = (at + delta + count) % count;
        if (WritePrivateProfileStringA("ReContracts", info.key, choice.values[at], ConfigPath())) {
            snprintf(g.status, sizeof g.status, "%s = %s", info.key, *choice.values[at] ? choice.values[at] : "(empty)");
            g.statusRestart = strcmp(info.scope, "live") != 0;
            Log("overlay: %s", g.status);
            return true;
        }
        return false;
    }
    return false;
}

bool Change(int delta) {
    const ConfigKeyInfo* info = SelectedKey();
    if (!info) return false;
    if (!strcmp(info->type, "int")) {
        int value = ModernSetting(info->key, atoi(info->defaultText));
        // (keys with a fixed set of values step through it: the nearest one at or below the current value, then on)
        static const int kSamples[] = {0, 2, 4, 8}, kAnisotropy[] = {0, 2, 4, 8, 16}, kShadowMaps[] = {128, 256, 512, 1024, 2048};
        const int* table = nullptr;
        int count = 0;
        if (!_stricmp(info->key, "MSAA")) table = kSamples, count = 4;
        else if (!_stricmp(info->key, "Anisotropy")) table = kAnisotropy, count = 5;
        else if (!_stricmp(info->key, "ShadowMapSize")) table = kShadowMaps, count = 5;
        if (table) {
            int at = 0;
            for (int i = 0; i < count; ++i) if (table[i] <= value) at = i;
            at = (at + delta + count) % count;
            value = table[at];
            char text[16];
            snprintf(text, sizeof text, "%d", value);
            if (WritePrivateProfileStringA("ReContracts", info->key, text, ConfigPath())) {
                snprintf(g.status, sizeof g.status, "%s = %d", info->key, value);
                g.statusRestart = strcmp(info->scope, "live") != 0;
                Log("overlay: %s", g.status);
                return true;
            }
            return false;
        }
        value = std::max(info->minimum, std::min(info->maximum, value + delta));
        char text[16];
        snprintf(text, sizeof text, "%d", value);
        if (WritePrivateProfileStringA("ReContracts", info->key, text, ConfigPath())) {
            snprintf(g.status, sizeof g.status, "%s = %d", info->key, value);
            g.statusRestart = strcmp(info->scope, "live") != 0;
            Log("overlay: %s", g.status);
            return true;
        }
        return false;
    }
    return ApplyTextChoice(*info, delta);
}

bool Ensure(SDL_GPUDevice* gpu, SDL_GPUTextureFormat format) {
    if (!gpu) return false;
    if (g.pipeline && g.format == format && g.font && g.sampler) return true;
    if (g.pipeline && g.format != format) SDL_ReleaseGPUGraphicsPipeline(g.gpu, g.pipeline), g.pipeline = nullptr;
    g.gpu = gpu;
    if (!g.font) {
        // A 256x256 atlas: 10x10 cells of 25x24 pixels, plus an opaque white cell at the bottom-right.
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = 256, bmi.bmiHeader.biHeight = -256, bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32, bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP bitmap = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HFONT font = CreateFontA(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, "Consolas");
        if (!font) font = CreateFontA(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS,
                                      CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, FIXED_PITCH | FF_MODERN, "Courier New");
        if (!dc || !bitmap || !bits || !font) {
            if (font) DeleteObject(font);
            if (bitmap) DeleteObject(bitmap);
            if (dc) DeleteDC(dc);
            Log("overlay: no GDI font atlas");
            return false;
        }
        HGDIOBJ old = SelectObject(dc, bitmap);
        HGDIOBJ oldFont = SelectObject(dc, font);
        memset(bits, 0, 256 * 256 * 4);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        for (int c = 32; c <= 126; ++c) {
            int index = c - 32, col = index % 10, row = index / 10;
            char ch = static_cast<char>(c);
            TextOutA(dc, col * 25 + 2, row * 24 + 2, &ch, 1);
        }
        for (int y = 248; y < 256; ++y)
            for (int x = 248; x < 256; ++x) *reinterpret_cast<uint32_t*>(static_cast<uint8_t*>(bits) + y * 1024 + x * 4) = 0xffffffff;
        std::vector<uint8_t> rgba(256 * 256 * 4);
        for (int i = 0; i < 256 * 256; ++i) {
            uint32_t p = reinterpret_cast<uint32_t*>(bits)[i];
            uint8_t r = static_cast<uint8_t>(p >> 16), g = static_cast<uint8_t>(p >> 8), b = static_cast<uint8_t>(p);
            uint8_t alpha = r > g && r > b ? r : g > b ? g : b;
            rgba[i * 4] = 255, rgba[i * 4 + 1] = 255, rgba[i * 4 + 2] = 255, rgba[i * 4 + 3] = alpha;
        }
        SelectObject(dc, oldFont);
        SelectObject(dc, old);
        DeleteObject(font);
        DeleteObject(bitmap);
        DeleteDC(dc);
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = info.height = 256;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        g.font = SDL_CreateGPUTexture(gpu, &info);
        if (!g.font) {
            Log("overlay: font texture: %s", SDL_GetError());
            return false;
        }
        SDL_GPUTransferBufferCreateInfo transfer{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, 256 * 256 * 4, 0};
        SDL_GPUTransferBuffer* upload = SDL_CreateGPUTransferBuffer(gpu, &transfer);
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu);
        uint8_t* mapped = upload && cmd ? static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(gpu, upload, false)) : nullptr;
        if (!mapped) {
            Log("overlay: font upload: %s", SDL_GetError());
            if (upload) SDL_ReleaseGPUTransferBuffer(gpu, upload);
            if (cmd) SDL_SubmitGPUCommandBuffer(cmd);
            return false;
        }
        memcpy(mapped, rgba.data(), rgba.size());
        SDL_UnmapGPUTransferBuffer(gpu, upload);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo from{upload, 0, 0, 0};
        SDL_GPUTextureRegion to{g.font, 0, 0, 0, 0, 0, 256, 256, 1};
        SDL_UploadToGPUTexture(copy, &from, &to, true);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        if (fence) SDL_WaitForGPUFences(gpu, true, &fence, 1), SDL_ReleaseGPUFence(gpu, fence);
        SDL_ReleaseGPUTransferBuffer(gpu, upload);
        SDL_GPUSamplerCreateInfo sampler{};
        sampler.min_filter = sampler.mag_filter = SDL_GPU_FILTER_NEAREST;
        sampler.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
        sampler.address_mode_u = sampler.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        sampler.max_lod = 0;
        g.sampler = SDL_CreateGPUSampler(gpu, &sampler);
        if (!g.sampler) return false;
    }
    SDL_GPUShaderCreateInfo vsInfo{};
    vsInfo.code = reinterpret_cast<const Uint8*>(kVertexCode);
    vsInfo.code_size = sizeof kVertexCode;
    vsInfo.entrypoint = "main";
    vsInfo.format = SDL_GPU_SHADERFORMAT_SPIRV;
    vsInfo.stage = SDL_GPU_SHADERSTAGE_VERTEX;
    SDL_GPUShaderCreateInfo fsInfo{};
    fsInfo.code = reinterpret_cast<const Uint8*>(kFragmentCode);
    fsInfo.code_size = sizeof kFragmentCode;
    fsInfo.entrypoint = "main";
    fsInfo.format = SDL_GPU_SHADERFORMAT_SPIRV;
    fsInfo.stage = SDL_GPU_SHADERSTAGE_FRAGMENT;
    fsInfo.num_samplers = 1;
    SDL_GPUShader* vs = SDL_CreateGPUShader(gpu, &vsInfo);
    SDL_GPUShader* fs = SDL_CreateGPUShader(gpu, &fsInfo);
    SDL_GPUVertexBufferDescription buffer{};
    buffer.slot = 0, buffer.pitch = sizeof(Vertex), buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    SDL_GPUVertexAttribute attributes[3] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, x)},
        {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, offsetof(Vertex, u)},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, offsetof(Vertex, r)},
    };
    SDL_GPUColorTargetDescription target{};
    target.format = format;
    target.blend_state.enable_blend = true;
    target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    target.blend_state.enable_color_write_mask = true;
    target.blend_state.color_write_mask = SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B |
                                          SDL_GPU_COLORCOMPONENT_A;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vs;
    info.fragment_shader = fs;
    info.vertex_input_state.vertex_buffer_descriptions = &buffer;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attributes;
    info.vertex_input_state.num_vertex_attributes = 3;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    g.pipeline = vs && fs ? SDL_CreateGPUGraphicsPipeline(gpu, &info) : nullptr;
    if (vs) SDL_ReleaseGPUShader(gpu, vs);
    if (fs) SDL_ReleaseGPUShader(gpu, fs);
    g.format = format;
    if (!g.pipeline) Log("overlay: pipeline: %s", SDL_GetError());
    return g.pipeline != nullptr;
}

bool UploadVertices(SDL_GPUCommandBuffer* cmd, size_t bytes) {
    if (!g.vbo || g.capacity < bytes) {
        if (g.vbo) SDL_ReleaseGPUBuffer(g.gpu, g.vbo);
        if (g.upload) SDL_ReleaseGPUTransferBuffer(g.gpu, g.upload);
        Uint32 capacity = static_cast<Uint32>(std::max<size_t>(bytes + bytes / 2, 64 * 1024));
        SDL_GPUBufferCreateInfo buffer{SDL_GPU_BUFFERUSAGE_VERTEX, capacity, 0};
        g.vbo = SDL_CreateGPUBuffer(g.gpu, &buffer);
        SDL_GPUTransferBufferCreateInfo transfer{SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, capacity, 0};
        g.upload = SDL_CreateGPUTransferBuffer(g.gpu, &transfer);
        g.capacity = capacity;
        if (!g.vbo || !g.upload) return false;
    }
    uint8_t* mapped = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(g.gpu, g.upload, true));
    if (!mapped) return false;
    memcpy(mapped, g.vertices.data(), bytes);
    SDL_UnmapGPUTransferBuffer(g.gpu, g.upload);
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation from{g.upload, 0};
    SDL_GPUBufferRegion to{g.vbo, 0, static_cast<Uint32>(bytes)};
    SDL_UploadToGPUBuffer(copy, &from, &to, true);
    SDL_EndGPUCopyPass(copy);
    return true;
}

void Build() {
    BuildKeys();
    g.vertices.clear();
    g.scale = g.height >= 1800 ? 3.0f : g.height >= 1200 ? 2.0f : 1.0f;
    const float s = g.scale;
    const float panelX = 30 * s, panelY = 30 * s;
    const float panelW = g.width - 60 * s, panelH = g.height - 60 * s;
    const float white[4] = {0.03f, 0.03f, 0.05f, 0.93f};
    const float textColor[4] = {0.92f, 0.92f, 0.94f, 1.0f};
    const float dim[4] = {0.65f, 0.68f, 0.72f, 1.0f};
    const float valueColor[4] = {1.0f, 0.85f, 0.45f, 1.0f};
    const float selected[4] = {0.18f, 0.32f, 0.52f, 0.85f};
    const float lineH = 22 * s;
    Rect(panelX, panelY, panelW, panelH, white);
    char header[192];
    snprintf(header, sizeof header, "RECONTRACTS  F8/BACK+START/B close  UP/DOWN  LEFT/RIGHT/A  LB/RB");  // (fits 1280)
    Text(panelX + 20 * s, panelY + 14 * s, header, textColor);
    const int pageSize = std::max(5, std::min(22, static_cast<int>((panelH - 110 * s) / lineH)));
    if (g.keys.empty()) return;
    g.selected = std::max(0, std::min(g.selected, static_cast<int>(g.keys.size()) - 1));
    g.page = g.selected / pageSize;
    const int first = g.page * pageSize;
    const int pages = (static_cast<int>(g.keys.size()) + pageSize - 1) / pageSize;
    for (int row = 0; row < pageSize && first + row < static_cast<int>(g.keys.size()); ++row) {
        int index = g.keys[first + row];
        const ConfigKeyInfo& info = ConfigKeyAt(static_cast<unsigned>(index));
        float y = panelY + 50 * s + row * lineH;
        if (first + row == g.selected) Rect(panelX + 12 * s, y - 2 * s, panelW - 24 * s, lineH, selected);
        char value[96];
        ValueOf(info, value, sizeof value);
        char line[192];
        snprintf(line, sizeof line, "%s%s = %s%s", first + row == g.selected ? "> " : "  ", info.key, value,
                 strcmp(info.scope, "live") ? " *" : "");
        Text(panelX + 24 * s, y, line, first + row == g.selected ? valueColor : textColor);
    }
    char footer[192];
    snprintf(footer, sizeof footer, "PAGE %d/%d   %s   * after restart", g.page + 1, pages,
             g.status[0] ? g.status : "changes go to ReContracts.ini");
    Text(panelX + 20 * s, panelY + panelH - 28 * s, footer, g.statusRestart ? valueColor : dim);
}
}  // namespace

bool OverlaySupported() {
    vk8::Core& core = vk8::GetCore();
    return core.gpu != nullptr && core.window != nullptr;
}

bool OverlayIsOpen() { return g.open; }

bool OverlayKey(UINT message, WPARAM key, LPARAM flags) {
    if (message != WM_KEYDOWN && message != WM_SYSKEYDOWN) return false;
    if ((flags & 0x40000000) && (g.open || key == VK_F8)) return true;  // auto-repeat: no second toggle/action
    if (key == VK_F8) {
        if (!g.open && !OverlaySupported()) {
            Log("overlay: needs the Vulkan renderer and a claimed window");
            return true;
        }
        g.open = !g.open;
        if (g.open) {
            BuildKeys();
            g.selected = 0;
            g.page = 0;
            g.status[0] = 0;
            Log("overlay: opened");
        } else {
            Log("overlay: closed");
        }
        return true;
    }
    if (!g.open) return false;
    if (flags & 0x40000000) return true;
    BuildKeys();
    if (g.keys.empty()) return true;
    int pageSize = 20;
    if (key == VK_ESCAPE) {
        g.open = false;
        Log("overlay: closed");
    } else if (key == VK_UP) {
        g.selected = (g.selected + static_cast<int>(g.keys.size()) - 1) % static_cast<int>(g.keys.size());
    } else if (key == VK_DOWN) {
        g.selected = (g.selected + 1) % static_cast<int>(g.keys.size());
    } else if (key == VK_PRIOR) {
        g.selected = std::max(0, g.selected - pageSize);
    } else if (key == VK_NEXT) {
        g.selected = std::min(static_cast<int>(g.keys.size()) - 1, g.selected + pageSize);
    } else if (key == VK_LEFT) {
        Change(-1);
    } else if (key == VK_RIGHT) {
        Change(1);
    }
    return true;  // the game must not act on navigation keys while the overlay is open
}

void OverlayRender(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target, SDL_GPUTextureFormat format, Uint32 width,
                   Uint32 height) {
    if (!g.open || !cmd || !target || !width || !height) return;
    g.width = static_cast<float>(width), g.height = static_cast<float>(height);
    vk8::Core& core = vk8::GetCore();
    if (!Ensure(core.gpu, format)) return;
    Build();
    if (g.vertices.empty()) return;
    size_t bytes = g.vertices.size() * sizeof(Vertex);
    if (!UploadVertices(cmd, bytes)) return;
    SDL_GPUColorTargetInfo color{};
    color.texture = target;
    color.load_op = SDL_GPU_LOADOP_LOAD;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &color, 1, nullptr);
    if (!pass) return;
    SDL_GPUViewport viewport{0, 0, static_cast<float>(width), static_cast<float>(height), 0, 1};
    SDL_SetGPUViewport(pass, &viewport);
    SDL_BindGPUGraphicsPipeline(pass, g.pipeline);
    SDL_GPUBufferBinding binding{g.vbo, 0};
    SDL_BindGPUVertexBuffers(pass, 0, &binding, 1);
    SDL_GPUTextureSamplerBinding texture{g.font, g.sampler};
    SDL_BindGPUFragmentSamplers(pass, 0, &texture, 1);
    SDL_DrawGPUPrimitives(pass, static_cast<Uint32>(g.vertices.size()), 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}
