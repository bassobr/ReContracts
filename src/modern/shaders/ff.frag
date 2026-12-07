#version 450
// Direct3D 8 fixed-function pixel processing (Renderer=Vulkan): the texture stage cascade, specular add, fog and
// the alpha test, driven by vk8::FragmentUniforms (src/modern/vulkan/ffstate.h).
// Specialized: with SPECIAL = 1 the stage program of stages 0-3, the alpha function, specular, fog and the pixel
// shader come from the specialization constants below - the device writes their values into the SPIR-V (vk8::
// FragmentVariant) and the driver compiles each combination without the branches. SPECIAL = 0: all from uniforms.

layout(location = 0) in vec4 inDiffuse;
layout(location = 1) in vec4 inSpecular;
layout(location = 2) in vec4 inTex[4];
layout(location = 6) in float inFog;

layout(set = 2, binding = 0) uniform sampler2D tex0;
layout(set = 2, binding = 1) uniform sampler2D tex1;
layout(set = 2, binding = 2) uniform sampler2D tex2;
layout(set = 2, binding = 3) uniform sampler2D tex3;

layout(std140, set = 3, binding = 0) uniform FragmentUniforms {
    ivec4 colorOp[8];  // op, arg1, arg2, arg0
    ivec4 alphaOp[8];
    ivec4 result[8];   // x: into temp, y: texture bound
    vec4 bumpMat[8];
    vec4 bumpLum[8];
    vec4 tfactor;
    vec4 fogColor;
    vec4 fog;          // start, end, density, table mode
    ivec4 misc;        // alpha func, alpha reference, specular add, fog (0 off, 1 vertex, 2 table)
    ivec4 program;     // x: the game's pixel shader (0: the stage cascade)
};

layout(constant_id = 0) const int SPECIAL = 0;
// Per stage 0-3 (constant 1 + 9 x stage + field): colour op, arg1, arg2, arg0, alpha op, arg1, arg2, arg0,
// flags (1: into temp, 2: texture bound).
layout(constant_id = 1) const int c1 = 0;   layout(constant_id = 2) const int c2 = 0;
layout(constant_id = 3) const int c3 = 0;   layout(constant_id = 4) const int c4 = 0;
layout(constant_id = 5) const int c5 = 0;   layout(constant_id = 6) const int c6 = 0;
layout(constant_id = 7) const int c7 = 0;   layout(constant_id = 8) const int c8 = 0;
layout(constant_id = 9) const int c9 = 0;   layout(constant_id = 10) const int c10 = 0;
layout(constant_id = 11) const int c11 = 0; layout(constant_id = 12) const int c12 = 0;
layout(constant_id = 13) const int c13 = 0; layout(constant_id = 14) const int c14 = 0;
layout(constant_id = 15) const int c15 = 0; layout(constant_id = 16) const int c16 = 0;
layout(constant_id = 17) const int c17 = 0; layout(constant_id = 18) const int c18 = 0;
layout(constant_id = 19) const int c19 = 0; layout(constant_id = 20) const int c20 = 0;
layout(constant_id = 21) const int c21 = 0; layout(constant_id = 22) const int c22 = 0;
layout(constant_id = 23) const int c23 = 0; layout(constant_id = 24) const int c24 = 0;
layout(constant_id = 25) const int c25 = 0; layout(constant_id = 26) const int c26 = 0;
layout(constant_id = 27) const int c27 = 0; layout(constant_id = 28) const int c28 = 0;
layout(constant_id = 29) const int c29 = 0; layout(constant_id = 30) const int c30 = 0;
layout(constant_id = 31) const int c31 = 0; layout(constant_id = 32) const int c32 = 0;
layout(constant_id = 33) const int c33 = 0; layout(constant_id = 34) const int c34 = 0;
layout(constant_id = 35) const int c35 = 0; layout(constant_id = 36) const int c36 = 0;
layout(constant_id = 37) const int S_ALPHAFUNC = 8;
layout(constant_id = 38) const int S_SPECULAR = 0;
layout(constant_id = 39) const int S_FOG = 0;
layout(constant_id = 40) const int S_PROGRAM = 0;
layout(constant_id = 41) const int S_FOGTABLE = 0;
layout(constant_id = 42) const int S_SOFT = 0;  // stage 0 holds a shadow map to smooth (ShadowFilter=1)

// Field f (0-8) of stage s (0-3) as specialized.
int special(int s, int f) {
    switch (s * 9 + f) {
    case 0: return c1;   case 1: return c2;   case 2: return c3;   case 3: return c4;   case 4: return c5;
    case 5: return c6;   case 6: return c7;   case 7: return c8;   case 8: return c9;   case 9: return c10;
    case 10: return c11; case 11: return c12; case 12: return c13; case 13: return c14; case 14: return c15;
    case 15: return c16; case 16: return c17; case 17: return c18; case 18: return c19; case 19: return c20;
    case 20: return c21; case 21: return c22; case 22: return c23; case 23: return c24; case 24: return c25;
    case 25: return c26; case 26: return c27; case 27: return c28; case 28: return c29; case 29: return c30;
    case 30: return c31; case 31: return c32; case 32: return c33; case 33: return c34; case 34: return c35;
    default: return c36;
    }
}
ivec4 colorOpOf(int i) {
    return SPECIAL != 0 ? ivec4(special(i, 0), special(i, 1), special(i, 2), special(i, 3)) : colorOp[i];
}
ivec4 alphaOpOf(int i) {
    return SPECIAL != 0 ? ivec4(special(i, 4), special(i, 5), special(i, 6), special(i, 7)) : alphaOp[i];
}
ivec2 resultOf(int i) {
    return SPECIAL != 0 ? ivec2(special(i, 8) & 1, special(i, 8) >> 1) : result[i].xy;
}
int alphaFunc() { return SPECIAL != 0 ? S_ALPHAFUNC : misc.x; }
int specularAdd() { return SPECIAL != 0 ? S_SPECULAR : misc.z; }
int fogMode() { return SPECIAL != 0 ? S_FOG : misc.w; }
int pixelProgram() { return SPECIAL != 0 ? S_PROGRAM : program.x; }
int fogTable() { return SPECIAL != 0 ? S_FOGTABLE : int(fog.w); }

layout(location = 0) out vec4 outColor;

vec4 sampleStage(int i, vec2 uv) {
    switch (i) {
    case 0: return texture(tex0, uv);
    case 1: return texture(tex1, uv);
    case 2: return texture(tex2, uv);
    default: return texture(tex3, uv);
    }
}

// The shadow map on stage 0 smoothed (ShadowFilter=1, specialized S_SOFT only): 12 bilinear taps on a disc of one
// texel of a map larger than the original 128 x 128 (ShadowMapSize) - the stair steps of the magnified map softened,
// its detail kept. (A disc of 1.5 / 128 of the map blurred the Hitman's shadow on a wall in C02-1 away; one texel of a
// 128 map still paled it.) Kept out of the stage loop: inside it (a per-stage flag) it cost the Deck 90 -> 37 fps in
// every draw, filter on or off.
vec4 sampleSoft0(vec2 uv) {
    const vec2 taps[12] = vec2[](vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696, 0.457), vec2(-0.203, 0.621),
                                 vec2(0.962, -0.195), vec2(0.473, -0.480), vec2(0.519, 0.767), vec2(0.185, -0.893),
                                 vec2(0.507, 0.064), vec2(0.896, 0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));
    vec2 texel = 1.0 / vec2(textureSize(tex0, 0));
    if (texel.x >= 1.0 / 128.0) return texture(tex0, uv);  // (the original 128 map: the disc lightened thin shadows)
    vec4 sum = vec4(0.0);
    for (int k = 0; k < 12; ++k) sum += texture(tex0, uv + taps[k] * texel);
    return sum / 12.0;
}

// D3DTA_*: diffuse 0, current 1, texture 2, tfactor 3, specular 4, temp 5; complement 0x10, alpha replicate 0x20.
vec4 argument(int a, vec4 current, vec4 texel, vec4 temp) {
    vec4 v;
    switch (a & 15) {
    case 0: v = inDiffuse; break;
    case 2: v = texel; break;
    case 3: v = tfactor; break;
    case 4: v = inSpecular; break;
    case 5: v = temp; break;
    default: v = current; break;
    }
    if ((a & 0x20) != 0) v = v.aaaa;
    if ((a & 0x10) != 0) v = 1.0 - v;
    return v;
}

// One D3DTOP on (a1, a2, a0); `d`, `t`, `c` the diffuse, texture and current values for the blend ops.
vec4 operate(int op, vec4 a1, vec4 a2, vec4 a0, vec4 d, vec4 t, vec4 c) {
    switch (op) {
    case 2: return a1;
    case 3: return a2;
    case 4: return a1 * a2;
    case 5: return 2.0 * a1 * a2;
    case 6: return 4.0 * a1 * a2;
    case 7: return a1 + a2;
    case 8: return a1 + a2 - 0.5;
    case 9: return 2.0 * (a1 + a2 - 0.5);
    case 10: return a1 - a2;
    case 11: return a1 + a2 - a1 * a2;
    case 12: return mix(a2, a1, d.a);
    case 13: return mix(a2, a1, t.a);
    case 14: return mix(a2, a1, tfactor.a);
    case 15: return a1 + a2 * (1.0 - t.a);
    case 16: return mix(a2, a1, c.a);
    case 18: return vec4(a1.rgb + a1.a * a2.rgb, a1.a);                  // MODULATEALPHA_ADDCOLOR
    case 19: return vec4(a1.rgb * a2.rgb + a1.a, a1.a * a2.a);           // MODULATECOLOR_ADDALPHA
    case 20: return vec4((1.0 - a1.a) * a2.rgb + a1.rgb, a1.a);          // MODULATEINVALPHA_ADDCOLOR
    case 21: return vec4((1.0 - a1.rgb) * a2.rgb + a1.a, a1.a * a2.a);   // MODULATEINVCOLOR_ADDALPHA
    case 24: return vec4(clamp(4.0 * dot(a1.rgb - 0.5, a2.rgb - 0.5), 0.0, 1.0));
    case 25: return a0 + a1 * a2;     // MULTIPLYADD: arg0 + arg1 x arg2
    case 26: return mix(a2, a1, a0);  // LERP: arg0 x arg1 + (1 - arg0) x arg2
    default: return a1;  // PREMODULATE and the bump ops pass their first argument
    }
}

bool alphaPasses(int func, float alpha) {
    int a = int(alpha * 255.0 + 0.5), ref = misc.y;
    switch (func) {
    case 1: return false;
    case 2: return a < ref;
    case 3: return a == ref;
    case 4: return a <= ref;
    case 5: return a > ref;
    case 6: return a != ref;
    case 7: return a >= ref;
    default: return true;
    }
}

// The game's ps.1.1 shaders (its post filter; tools/d3dshader.py shows them): tex tN samples stage N at its
// coordinates, texreg2ar / texreg2gb at (a, r) / (g, b) of another register; registers hold [-1, 1].
vec4 tex(int i) { return sampleStage(i, inTex[i].xy / inTex[i].w); }
vec4 sat1(vec4 v) { return clamp(v, -1.0, 1.0); }

vec4 gameShader(int p) {
    vec4 t0 = tex(0), r0;
    switch (p) {
    case 1: {  // 0x775938 z
        vec4 t1 = tex(1), t2 = texture(tex2, t1.gb);
        r0 = vec4(t0.rgb, t2.b);
        break;
    }
    case 2: {  // 0x775c88 curve2: the colour through three tables, alpha kept
        vec4 t1 = texture(tex1, t0.ar), t2 = texture(tex2, t0.gb), t3 = texture(tex3, t0.gb);
        r0 = vec4(sat1(sat1(t1 + t3) + t2).rgb, t0.a);
        break;
    }
    case 3: {  // 0x775ac8 curve: the same, alpha from the vertex colour
        vec4 t1 = texture(tex1, t0.ar), t2 = texture(tex2, t0.gb), t3 = texture(tex3, t0.gb);
        r0 = vec4(sat1(sat1(t1 + t3) + t2).rgb, inDiffuse.a);
        break;
    }
    case 4: {  // 0x775e28 offset: red, green and blue from three lookups, times the vertex colour
        vec4 t1 = tex(1), t2 = tex(2);
        r0 = inDiffuse * vec4(t0.r, t1.g, t2.b, 0.0);
        break;
    }
    case 5: {  // 0x776078 finish
        float a = texture(tex1, t0.ar).a;
        r0 = vec4(vec3(a), a * 0.5);
        break;
    }
    default:  // 0x776178 finishRamp
        r0 = vec4(clamp(dot(t0.rgb, t0.rgb), -1.0, 1.0));
        break;
    }
    return clamp(r0, 0.0, 1.0);
}

vec4 fixedFunction() {
    vec4 current = inDiffuse, temp = vec4(0.0);
    vec2 bump = vec2(0.0);
    float luminance = 1.0;
    vec4 soft0 = vec4(0.0);
    if (S_SOFT != 0) soft0 = sampleSoft0(inTex[0].xy / inTex[0].w);
    for (int i = 0; i < (SPECIAL != 0 ? 4 : 8); ++i) {  // (specialized: a constant count the driver unrolls)
        ivec4 cops = colorOpOf(i);
        int cop = cops.x;
        if (cop <= 1) break;  // DISABLE ends the cascade
        ivec2 res = resultOf(i);
        vec4 texel = vec4(0.0, 0.0, 0.0, 1.0);
        if (i < 4 && res.y != 0) {
            vec4 tc = inTex[i];
            vec2 uv = tc.xy / tc.w + bump;
            if (S_SOFT != 0 && i == 0) texel = soft0;
            else texel = sampleStage(i, uv);
            texel.rgb *= luminance;
        }
        bump = vec2(0.0);
        luminance = 1.0;
        if (cop == 22 || cop == 23) {  // BUMPENVMAP(LUMINANCE): this stage's du, dv steer the next stage's lookup
            vec2 duv = texel.xy;
            bump = vec2(dot(duv, bumpMat[i].xz), dot(duv, bumpMat[i].yw));
            if (cop == 23) luminance = clamp(texel.z * bumpLum[i].x + bumpLum[i].y, 0.0, 1.0);
            continue;
        }
        vec4 a1 = argument(cops.y, current, texel, temp);
        vec4 a2 = argument(cops.z, current, texel, temp);
        vec4 a0 = argument(cops.w, current, texel, temp);
        vec3 rgb = operate(cop, a1, a2, a0, inDiffuse, texel, current).rgb;
        float alpha = current.a;
        ivec4 aops = alphaOpOf(i);
        if (cop == 24) {
            alpha = rgb.r;  // DOTPRODUCT3 replicates into alpha too
        } else if (aops.x > 1) {
            vec4 b1 = argument(aops.y, current, texel, temp);
            vec4 b2 = argument(aops.z, current, texel, temp);
            vec4 b0 = argument(aops.w, current, texel, temp);
            alpha = operate(aops.x, b1.aaaa, b2.aaaa, b0.aaaa, inDiffuse, texel, current).a;
        }
        vec4 value = clamp(vec4(rgb, alpha), 0.0, 1.0);
        if (res.x != 0) temp = value;
        else current = value;
    }
    if (specularAdd() != 0) current.rgb = clamp(current.rgb + inSpecular.rgb, 0.0, 1.0);
    return current;
}

void main() {
    int p = pixelProgram();
    vec4 current = p != 0 ? gameShader(p) : fixedFunction();
    int fogging = fogMode();
    if (fogging != 0) {
        float f = inFog;
        if (fogging == 2) {  // table fog over the pixel's depth (w for perspective projections)
            float d = gl_FragCoord.w != 1.0 ? 1.0 / gl_FragCoord.w : gl_FragCoord.z;
            int table = fogTable();
            if (table == 3) f = (fog.y - d) / (fog.y - fog.x);
            else if (table == 1) f = exp(-d * fog.z);
            else f = exp(-(d * fog.z) * (d * fog.z));
            f = clamp(f, 0.0, 1.0);
        }
        current.rgb = mix(fogColor.rgb, current.rgb, f);
    }
    if (!alphaPasses(alphaFunc(), current.a)) discard;
    outColor = current;
}
