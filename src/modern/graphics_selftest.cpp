// The graphics settings (graphics.cpp): the parsing against values worked out by hand, and in the running game the
// LOD table and the shadow maps as the settings ask (with a ReContracts.ini: tools/wintest.sh --ini).
#include "modern/graphics.h"
#include "engine/drawing/_wintel/renderd3d/d3dstores.h"
#include "engine/drawing/_wintel/renderd3d/zrenderd3d.h"
#include "modern/modern.h"
#include "selftest.h"
#include <cstdio>
#include <cstring>

SELFTEST_LATE(Graphics_live_lod_table_and_shadow_maps) {
    uint8_t* sys = *reinterpret_cast<uint8_t**>(0x793ddc);
    auto* renderer = *reinterpret_cast<ZRenderD3D**>(sys + 0x1719);
    if (!renderer || *reinterpret_cast<void**>(renderer) != reinterpret_cast<void*>(0x72b110)) {
        snprintf(failure, failureSize, "no D3D renderer");
        return false;
    }
    // ZRender::Vf12's table: per distance step the first threshold of the LevelOfDetail row (x the scale) not below it.
    const uint8_t* table = *reinterpret_cast<uint8_t**>(reinterpret_cast<uint8_t*>(renderer) + 0x10);
    int32_t row = *reinterpret_cast<int32_t*>(sys + 0xa1);
    const float* thresholds = reinterpret_cast<const float*>(0x73da50) + 8 * row;
    uint32_t count = *reinterpret_cast<const uint32_t*>(0x78bc98), later = 0;
    for (uint32_t i = 0; i < count; ++i) {
        float value = static_cast<float>(i + 1);
        uint32_t k = 0, original = 0;
        while (k < 8 && !(value <= thresholds[k] * LodDistanceScale())) ++k;
        while (original < 8 && !(value <= thresholds[original])) ++original;
        if (table[i] != (k < 8 ? k : 7)) {
            snprintf(failure, failureSize, "LOD step %u: level %u, wanted %u", i, table[i], k < 8 ? k : 7);
            return false;
        }
        later += table[i] != (original < 8 ? original : 7);
    }
    // The two shadow maps: ShadowMapSize square, their textures that large.
    for (void* t : renderer->m_p13ca) {
        auto* target = static_cast<D3DRenderTarget*>(t);
        D3DSURFACE_DESC8 desc = {};
        if (!target || !target->m_texture || target->m_texture->GetLevelDesc(0, &desc) < 0 || target->m_width != ShadowMapSize() ||
            target->m_height != ShadowMapSize() || desc.Width != ShadowMapSize() || desc.Height != ShadowMapSize()) {
            snprintf(failure, failureSize, "shadow map %ux%u (texture %ux%u), wanted %u", target ? target->m_width : 0,
                     target ? target->m_height : 0, desc.Width, desc.Height, ShadowMapSize());
            return false;
        }
    }
    snprintf(failure, failureSize, "LevelOfDetail %d x %.2f: %u of %u steps differ from the original's; shadow maps %u",
             row, static_cast<double>(LodDistanceScale()), later, count, ShadowMapSize());
    return true;
}

// WeaponDepthFix: the post filter's two overlay depth quads at 0.9999 (the original's 0.95 without the key) and
// DrawScreenQuad2 detoured (its first byte a jmp); the target copy keeps 0.95 either way.
SELFTEST_LATE(Graphics_weapon_depth_fix) {
    auto depth = [](uint32_t push) {
        float z;
        memcpy(&z, reinterpret_cast<const void*>(push + 1), 4);
        return z;
    };
    bool on = ModernSetting("WeaponDepthFix", 0) != 0;
    float wanted = on ? 0.9999f : 0.95f;
    const uint32_t pushes[2] = {0x5dcfc1, 0x5ddbc5};
    for (uint32_t push : pushes)
        if (*reinterpret_cast<const uint8_t*>(push) != 0x68 || depth(push) != wanted)
            return snprintf(failure, failureSize, "overlay depth quad at %#x: %g, wanted %g", push,
                            static_cast<double>(depth(push)), static_cast<double>(wanted)), false;
    if (depth(0x5dd6d0) != 0.95f) return snprintf(failure, failureSize, "target copy at 0x5dd6d0 changed"), false;
    bool hooked = *reinterpret_cast<const uint8_t*>(0x5dbb30) == 0xe9;
    if (hooked != on) return snprintf(failure, failureSize, "DrawScreenQuad2 %s", hooked ? "hooked without the key" : "not hooked"), false;
    snprintf(failure, failureSize, "overlay depth %g, depth of field quad %s", static_cast<double>(wanted),
             on ? "depth-tested" : "original");
    return true;
}

SELFTEST(Graphics_settings_parse_and_clamp) {
    struct { const char* text; float scale; } scales[] = {
        {"", 1.0f}, {"abc", 1.0f}, {"0", 1.0f}, {"-2", 1.0f}, {"2", 2.0f}, {"1.5", 1.5f}, {"0.05", 0.1f}, {"50", 10.0f},
        {" 3", 3.0f}, {"4x", 4.0f}};
    for (const auto& s : scales) {
        float got = GraphicsScaleOf(s.text, 1.0f);
        if (got != s.scale) {
            snprintf(failure, failureSize, "scale \"%s\": %g, wanted %g", s.text, static_cast<double>(got), static_cast<double>(s.scale));
            return false;
        }
    }
    struct { int value; uint32_t size; } sizes[] = {{-1, 128}, {0, 128}, {128, 128}, {129, 256}, {512, 512}, {1000, 1024}, {4096, 2048}};
    for (const auto& s : sizes) {
        if (ShadowMapSizeOf(s.value) != s.size) {
            snprintf(failure, failureSize, "shadow map %d: %u, wanted %u", s.value, ShadowMapSizeOf(s.value), s.size);
            return false;
        }
    }
    snprintf(failure, failureSize, "%u scales, %u sizes", static_cast<unsigned>(sizeof scales / sizeof *scales),
             static_cast<unsigned>(sizeof sizes / sizeof *sizes));
    return true;
}
