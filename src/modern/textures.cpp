// Community HD texture packs: a name-based override in front of D3DTextures::Register. The game's texture name is
// stable per scene archive; a matching file in Assets\Textures (or Textures next to the game) replaces the colour
// texture. Bump maps and animated textures are left alone, and any error falls back to the original texture.
#include "modern/textures.h"
#include "engine/drawing/_wintel/renderd3d/d3d8api.h"
#include "engine/drawing/_wintel/renderd3d/zrenderd3d.h"
#include "engine/drawing/zbitmap.h"
#include "log.h"
#include "modern/modern.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"

namespace {
size_t g_usedBytes = 0;
std::map<const void*, size_t> g_recordBytes;  // (the override textures held by the game's records, for the budget)
bool g_loggedDirectory = false;

const char* BaseName(const char* name) {
    const char* base = name;
    for (const char* p = name; *p; ++p)
        if (*p == '\\' || *p == '/') base = p + 1;
    return base;
}

bool DirectoryOf(char* out, unsigned size) {
    DWORD n = GetModuleFileNameA(nullptr, out, size);
    char* slash = n ? strrchr(out, '\\') : nullptr;
    if (!slash) return false;
    *slash = 0;
    return true;
}

bool FileExists(const char* path) { return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES; }

// Assets\Textures in the exe layout, Textures next to the game in the DLL layout; the first existing candidate wins.
bool FindOverride(const char* name, char* out, unsigned size) {
    const char* file = BaseName(name);
    if (!*file || strstr(file, "..") || strchr(file, ':')) return false;
    char base[MAX_PATH];
    if (!DirectoryOf(base, sizeof base)) return false;
    char roots[2][MAX_PATH];
    snprintf(roots[0], sizeof roots[0], "%s\\Assets\\Textures", base);
    snprintf(roots[1], sizeof roots[1], "%s\\Textures", base);
    static const char* const kExtensions[] = {".png", ".tga", ".bmp"};
    if (!g_loggedDirectory) {
        Log("textures: looking in %s and %s", roots[0], roots[1]);
        g_loggedDirectory = true;
    }
    for (int r = 0; r < 2; ++r) {
        if (!FileExists(roots[r])) continue;
        for (const char* extension : kExtensions) {
            int length = snprintf(out, size, "%s\\%s%s", roots[r], file, extension);
            if (length > 0 && length < static_cast<int>(size) && FileExists(out)) return true;
        }
    }
    return false;
}

void Downsample(const unsigned char* source, int sw, int sh, unsigned char* target, int tw, int th) {
    for (int y = 0; y < th; ++y) {
        for (int x = 0; x < tw; ++x) {
            int sx = x * 2 < sw ? x * 2 : sw - 1, sy = y * 2 < sh ? y * 2 : sh - 1;
            int x1 = sx + 1 < sw ? sx + 1 : sx, y1 = sy + 1 < sh ? sy + 1 : sy;
            for (int c = 0; c < 4; ++c) {
                unsigned sum = source[(sy * sw + sx) * 4 + c] + source[(sy * sw + x1) * 4 + c] +
                               source[(y1 * sw + sx) * 4 + c] + source[(y1 * sw + x1) * 4 + c];
                target[(y * tw + x) * 4 + c] = static_cast<unsigned char>((sum + 2) / 4);
            }
        }
    }
}

bool UploadLevel(IDirect3DTexture8* texture, UINT level, const unsigned char* pixels, int width, int height) {
    D3DLOCKED_RECT locked{};
    if (FAILED(texture->LockRect(level, &locked, nullptr, 0))) return false;
    for (int y = 0; y < height; ++y)
        memcpy(static_cast<unsigned char*>(locked.pBits) + static_cast<size_t>(locked.Pitch) * y, pixels + static_cast<size_t>(width) * 4 * y,
               static_cast<size_t>(width) * 4);
    return SUCCEEDED(texture->UnlockRect(level));
}
}  // namespace

bool TextureOverrideEnabled() {
    static const bool enabled = ModernSetting("TextureOverride", 0) != 0;
    return enabled;
}

bool ApplyTextureOverride(ZBitmap*, const char* name, RenderTexture* record, IDirect3DDevice8* device) {
    if (!TextureOverrideEnabled() || !name || !*name || !record || !device) return false;
    if (record->texture) return false;
    if (record->flags & 0x90) return false;  // 0x10 bump map, 0x80 animated: different semantics
    char path[MAX_PATH];
    const bool log = ModernSetting("TextureOverrideLog", 0) != 0;
    if (!FindOverride(name, path, sizeof path)) {
        if (log) Log("textures: no override for %s", name);
        return false;
    }
    int width = 0, height = 0, channels = 0;
    unsigned char* pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels || width <= 0 || height <= 0) {
        Log("textures: cannot read %s", path);
        if (pixels) stbi_image_free(pixels);
        return false;
    }
    const int maxSize = ModernSetting("TextureOverrideMaxSize", 4096);
    int targetWidth = width, targetHeight = height;
    if (targetWidth > maxSize || targetHeight > maxSize) {
        double scale = static_cast<double>(maxSize) / (targetWidth > targetHeight ? targetWidth : targetHeight);
        targetWidth = targetWidth * scale < 1 ? 1 : static_cast<int>(targetWidth * scale);
        targetHeight = targetHeight * scale < 1 ? 1 : static_cast<int>(targetHeight * scale);
        std::vector<unsigned char> resized(static_cast<size_t>(targetWidth) * targetHeight * 4);
        // Nearest-neighbour fallback when a pack exceeds TextureOverrideMaxSize (keeps the code path small).
        for (int y = 0; y < targetHeight; ++y) {
            int sy = y * height / targetHeight;
            for (int x = 0; x < targetWidth; ++x) {
                int sx = x * width / targetWidth;
                memcpy(&resized[(static_cast<size_t>(y) * targetWidth + x) * 4], &pixels[(static_cast<size_t>(sy) * width + sx) * 4], 4);
            }
        }
        stbi_image_free(pixels);
        pixels = static_cast<unsigned char*>(malloc(resized.size()));
        if (!pixels) return false;
        memcpy(pixels, resized.data(), resized.size());
        width = targetWidth, height = targetHeight;
    }
    const size_t estimate = static_cast<size_t>(width) * height * 4 * 4 / 3;  // + mip chain
    const size_t budget = static_cast<size_t>(ModernSetting("TextureOverrideBudgetMB", 512)) << 20;
    if (g_usedBytes + estimate > budget) {
        Log("textures: budget exceeded for %s (%zu MB used), keeping the original", name, g_usedBytes >> 20);
        stbi_image_free(pixels);
        return false;
    }
    int levels = 1;
    while ((width >> levels) || (height >> levels)) ++levels;
    IDirect3DTexture8* texture = nullptr;
    if (FAILED(device->CreateTexture(width, height, levels, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &texture)) || !texture) {
        Log("textures: CreateTexture %dx%d failed for %s", width, height, name);
        stbi_image_free(pixels);
        return false;
    }
    std::vector<unsigned char> level(static_cast<size_t>(width) * height * 4);
    memcpy(level.data(), pixels, level.size());
    stbi_image_free(pixels);
    int levelWidth = width, levelHeight = height;
    for (int i = 0; i < levels; ++i) {
        if (!UploadLevel(texture, static_cast<UINT>(i), level.data(), levelWidth, levelHeight)) {
            Log("textures: upload level %d failed for %s", i, name);
            texture->Release();
            return false;
        }
        if (i + 1 < levels) {
            int nextWidth = levelWidth > 1 ? levelWidth / 2 : 1;
            int nextHeight = levelHeight > 1 ? levelHeight / 2 : 1;
            std::vector<unsigned char> next(static_cast<size_t>(nextWidth) * nextHeight * 4);
            Downsample(level.data(), levelWidth, levelHeight, next.data(), nextWidth, nextHeight);
            level.swap(next);
            levelWidth = nextWidth, levelHeight = nextHeight;
        }
    }
    record->texture = texture;
    record->width = static_cast<uint16_t>(width);
    record->height = static_cast<uint16_t>(height);
    record->offsetU = 1.0f / static_cast<float>(width);
    record->offsetV = 1.0f / static_cast<float>(height);
    g_usedBytes += estimate;
    g_recordBytes[record] = estimate;  // (a record takes an override only while empty: Clear released the last one)
    Log("textures: override %s -> %s (%dx%d, %d mips, %zu MB)", name, path, width, height, levels, g_usedBytes >> 20);
    return true;
}

void TextureOverridesReleased(const void* first, const void* end) {
    for (auto it = g_recordBytes.lower_bound(first); it != g_recordBytes.end() && it->first < end;) {
        g_usedBytes -= it->second < g_usedBytes ? it->second : g_usedBytes;
        it = g_recordBytes.erase(it);
    }
}
