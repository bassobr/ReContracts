#version 450
// Renderer=Vulkan: the back buffer to the swapchain. One pass for the game's gamma ramp (SetGammaRamp), optional
// upscaling (linear / Catmull-Rom bicubic / contrast-adaptive sharpening) and optional FXAA. The pass is only used
// when one of them is active; otherwise Core::Present keeps the fast SDL blit.
layout(location = 0) in vec2 inUv;
layout(set = 2, binding = 0) uniform sampler2D backBuffer;
layout(set = 2, binding = 1) uniform sampler2D ramp;
layout(std140, set = 3, binding = 0) uniform PresentUniforms {
    vec4 sourceSize;  // width, height, 1/width, 1/height
    vec4 params;      // x: upscaler (0 linear, 1 bicubic, 2 cas, 3 fxaa), y: sharpness 0..1, z: gamma, w: unused
};
layout(location = 0) out vec4 outColor;

vec3 linearSample(vec2 uv) { return texture(backBuffer, uv).rgb; }

vec4 cubicWeights(float v) {
    vec4 n = vec4(1.0, 2.0, 3.0, 4.0) - v;
    vec4 s = n * n * n;
    float x = s.x;
    float y = s.y - 4.0 * s.x;
    float z = s.z - 4.0 * s.y + 6.0 * s.x;
    float w = 6.0 - x - y - z;
    return vec4(x, y, z, w) * (1.0 / 6.0);
}

// Catmull-Rom, 4x4 taps in source space. Sharper than the linear blit without ringing at the game's texture edges.
vec3 bicubic(vec2 uv) {
    vec2 coord = uv * sourceSize.xy - 0.5;
    vec2 base = floor(coord);
    vec2 f = coord - base;
    vec4 wx = cubicWeights(f.x);
    vec4 wy = cubicWeights(f.y);
    vec3 sum = vec3(0.0);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 4; ++x) {
            vec2 tap = (base + vec2(float(x - 1), float(y - 1)) + 0.5) * sourceSize.zw;
            sum += texture(backBuffer, tap).rgb * wx[x] * wy[y];
        }
    }
    return sum;
}

// Contrast-adaptive sharpening after the upscale. The adaptive weight suppresses halos on flat sky/walls while
// keeping edges crisp; sharpness 0 disables it.
vec3 cas(vec2 uv) {
    vec2 t = sourceSize.zw;
    vec3 a = linearSample(uv + vec2(-t.x, -t.y));
    vec3 b = linearSample(uv + vec2(0.0, -t.y));
    vec3 c = linearSample(uv + vec2(t.x, -t.y));
    vec3 d = linearSample(uv + vec2(-t.x, 0.0));
    vec3 e = linearSample(uv);
    vec3 f = linearSample(uv + vec2(t.x, 0.0));
    vec3 g = linearSample(uv + vec2(-t.x, t.y));
    vec3 h = linearSample(uv + vec2(0.0, t.y));
    vec3 i = linearSample(uv + vec2(t.x, t.y));
    vec3 mn = min(min(min(a, b), min(c, d)), min(min(f, g), min(h, min(i, e))));
    vec3 mx = max(max(max(a, b), max(c, d)), max(max(f, g), max(h, max(i, e))));
    vec3 amp = clamp(min(mn, vec3(1.0) - mx) / max(mx, vec3(1.0 / 255.0)), 0.0, 1.0);
    float amount = clamp(params.y, 0.0, 1.0) * dot(amp, vec3(1.0 / 3.0));
    float w = -0.125 * amount;
    vec3 result = (a + b + c + d + f + g + h + i) * w + e * (1.0 - 8.0 * w);
    return clamp(result, 0.0, 1.0);
}

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

// FXAA 3.11-style luma edge search. Used for alpha-tested geometry, which MSAA does not cover.
vec3 fxaa(vec2 uv) {
    vec2 t = sourceSize.zw;
    vec3 rgbM = linearSample(uv);
    vec3 rgbNW = linearSample(uv + vec2(-t.x, -t.y));
    vec3 rgbNE = linearSample(uv + vec2(t.x, -t.y));
    vec3 rgbSW = linearSample(uv + vec2(-t.x, t.y));
    vec3 rgbSE = linearSample(uv + vec2(t.x, t.y));
    float lM = luma(rgbM), lNW = luma(rgbNW), lNE = luma(rgbNE), lSW = luma(rgbSW), lSE = luma(rgbSE);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) return rgbM;
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * 0.03125, 0.0078125);
    float rcp = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcp, vec2(-8.0), vec2(8.0)) * t;
    vec3 rgbA = 0.5 * (linearSample(uv + dir * (1.0 / 3.0 - 0.5)) + linearSample(uv + dir * (2.0 / 3.0 - 0.5)));
    vec3 rgbB = rgbA * 0.5 + 0.25 * (linearSample(uv + dir * -0.5) + linearSample(uv + dir * 0.5));
    float lB = luma(rgbB);
    return (lB < lMin || lB > lMax) ? rgbA : rgbB;
}

float through(float v, int channel) { return texture(ramp, vec2((v * 255.0 + 0.5) / 256.0, 0.5))[channel]; }

void main() {
    int mode = int(params.x + 0.5);
    vec3 c;
    if (mode == 1) c = bicubic(inUv);
    else if (mode == 2) c = cas(inUv);
    else if (mode == 3) c = fxaa(inUv);
    else c = linearSample(inUv);
    if (params.z > 0.5) c = vec3(through(c.r, 0), through(c.g, 1), through(c.b, 2));
    outColor = vec4(c, 1.0);
}
