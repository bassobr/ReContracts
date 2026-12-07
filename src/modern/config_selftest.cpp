// The modern configuration table: every documented key is present, ranges are sane, and the live values are the
// ones the features use. Device-independent; runs in the early self-test phase.
#include "modern/config.h"
#include "modern/display.h"
#include "modern/graphics.h"
#include "modern/modern.h"
#include "selftest.h"
#include <cstdio>
#include <cstring>

SELFTEST(Modern_config_table_and_clamping) {
    ConfigInit();
    const char* path = ConfigPath();
    if (!path || !*path) return snprintf(failure, failureSize, "no config path"), false;
    unsigned count = ConfigKeyCount();
    if (count < 20) return snprintf(failure, failureSize, "only %u keys", count), false;
    for (unsigned i = 0; i < count; ++i) {
        const ConfigKeyInfo& key = ConfigKeyAt(i);
        if (!key.key || !*key.key || !key.type || !key.defaultText || !key.description || !key.scope)
            return snprintf(failure, failureSize, "key %u incomplete", i), false;
        if (strcmp(key.type, "int") && strcmp(key.type, "text"))
            return snprintf(failure, failureSize, "key %s has type %s", key.key, key.type), false;
        if (!strcmp(key.type, "int") && key.minimum > key.maximum)
            return snprintf(failure, failureSize, "key %s has range %d..%d", key.key, key.minimum, key.maximum), false;
    }
    int msaa = ModernSetting("MSAA", 0);
    if (msaa < 0 || msaa > 8) return snprintf(failure, failureSize, "MSAA %d outside 0..8", msaa), false;
    int sharpness = ModernSetting("Sharpness", 0);
    if (sharpness < 0 || sharpness > 100) return snprintf(failure, failureSize, "Sharpness %d", sharpness), false;
    int topmost = ModernSetting("WindowTopmost", 1);
    if (topmost != 0 && topmost != 1) return snprintf(failure, failureSize, "WindowTopmost %d", topmost), false;
    if (GraphicsScaleOf("0", 1.0f) != 1.0f) return snprintf(failure, failureSize, "GraphicsScaleOf(0)"), false;
    if (GraphicsScaleOf("99", 1.0f) != 10.0f) return snprintf(failure, failureSize, "GraphicsScaleOf(99)"), false;
    if (GraphicsScaleOf("0.05", 1.0f) != 0.1f) return snprintf(failure, failureSize, "GraphicsScaleOf(0.05)"), false;
    if (GraphicsScaleOf("x", 0.75f) != 0.75f) return snprintf(failure, failureSize, "GraphicsScaleOf(x)"), false;
    ModernWindowStyle style = ModernWindowStyleValue();
    if (style < ModernWindowStyle::Original || style > ModernWindowStyle::Windowed)
        return snprintf(failure, failureSize, "window style %d", static_cast<int>(style)), false;
    snprintf(failure, failureSize, "%u keys, MSAA %d, Sharpness %d, style %d, path %s", count, msaa, sharpness,
             static_cast<int>(style), path);
    return true;
}
