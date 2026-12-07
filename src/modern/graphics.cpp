// Graphics settings beyond the game's menu limits (graphics.h); the hooks that use them live beside the engine code.
#include "modern/graphics.h"
#include "log.h"
#include "modern/modern.h"
#include <cstdlib>

float GraphicsScaleOf(const char* text, float fallback) {
    char* end;
    double value = strtod(text, &end);
    if (end == text || !(value > 0.0)) return fallback;
    return static_cast<float>(value < 0.1 ? 0.1 : value > 10.0 ? 10.0 : value);
}

uint32_t ShadowMapSizeOf(int value) {
    uint32_t size = 128;
    while (size < 2048 && static_cast<int>(size) < value) size *= 2;
    return size;
}

namespace {
float Scale(const char* key) {
    char text[32];
    ModernSettingText(key, text, sizeof text);
    float scale = GraphicsScaleOf(text, 1.0f);
    if (scale != 1.0f) Log("graphics: %s %.3f", key, static_cast<double>(scale));
    return scale;
}
}  // namespace

float DrawDistanceScale() {
    static const float scale = Scale("DrawDistanceScale");
    return scale;
}

float LodDistanceScale() {
    static const float scale = Scale("LodDistanceScale");
    return scale;
}

float ShadowDistanceScale() {
    static const float scale = Scale("ShadowDistanceScale");
    return scale;
}

uint32_t ShadowMapSize() {
    static const uint32_t size = [] {
        uint32_t s = ShadowMapSizeOf(ModernSetting("ShadowMapSize", 128));
        if (s != 128) Log("graphics: ShadowMapSize %u", s);
        return s;
    }();
    return size;
}

int32_t MaxShadows() {
    static const int32_t count = [] {
        int32_t n = ModernSetting("MaxShadows", 8);
        n = n < 1 ? 1 : n > 15 ? 15 : n;  // (the shadow pass picks into 15 slots)
        if (n != 8) Log("graphics: MaxShadows %d", n);
        return n;
    }();
    return count;
}
