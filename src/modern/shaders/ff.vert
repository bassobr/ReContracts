#version 450
// Direct3D 8 fixed-function vertex processing (Renderer=Vulkan): transform, lighting, vertex fog, texture coordinate
// generation and texture transforms, driven by the uniforms (vk8::VertexUniforms in src/modern/vulkan/d3d8vk.h).
// Matrices arrive as D3D stores them (row vectors), so GLSL's column-major M * v is D3D's v * M.

layout(location = 0) in vec4 inPosition;
layout(location = 1) in vec4 inNormal;
layout(location = 2) in vec4 inDiffuse;   // D3DCOLOR bytes b, g, r, a
layout(location = 3) in vec4 inSpecular;
layout(location = 4) in vec4 inTex0;
layout(location = 5) in vec4 inTex1;
layout(location = 6) in vec4 inTex2;
layout(location = 7) in vec4 inTex3;
layout(location = 8) in vec4 inTex4;
layout(location = 9) in vec4 inTex5;
layout(location = 10) in vec4 inTex6;
layout(location = 11) in vec4 inTex7;

struct Light {
    vec4 diffuse, specular, ambient;
    vec4 position;     // view space; w: type (1 point, 2 spot, 3 directional)
    vec4 direction;    // view space; w: range
    vec4 attenuation;  // a0, a1, a2, falloff
    vec4 spot;         // cos(theta / 2), cos(phi / 2)
};

layout(std140, set = 1, binding = 0) uniform VertexUniforms {
    mat4 wvp;
    mat4 wv;
    mat4 normalMatrix;
    mat4 texMatrix[4];
    vec4 viewport;     // pre-transformed vertices: x, y, 2 / width, 2 / height
    vec4 depthRange;   // min z, 1 / (max z - min z)
    ivec4 flags;       // x: kFlag* bits, y: vertex fog mode, z: light count, w: material sources (2 bits each)
    ivec4 texGen[4];   // per stage: coordinate set, generation, transform count | projected << 8, set's components
    vec4 fog;          // start, end, density
    vec4 ambient;
    vec4 material[5];  // diffuse, ambient, specular, emissive, (power)
    Light lights[8];
    ivec4 program;     // x: the game's vertex shader (0: fixed function), y: its D3DCOLOR input registers (bits)
    vec4 c[96];        // its constants (pushed only with a shader)
};

const int kPretransformed = 1, kLighting = 2, kNormalize = 4, kSpecular = 8, kLocalViewer = 16, kColorVertex = 32,
          kHasNormal = 64, kHasDiffuse = 128, kHasSpecular = 256, kRangeFog = 512, kFogOn = 1024;

layout(location = 0) out vec4 outDiffuse;
layout(location = 1) out vec4 outSpecular;
layout(location = 2) out vec4 outTex[4];
layout(location = 6) out float outFog;

vec4 texSet(int i) {
    switch (i) {
    case 0: return inTex0;
    case 1: return inTex1;
    case 2: return inTex2;
    case 3: return inTex3;
    case 4: return inTex4;
    case 5: return inTex5;
    case 6: return inTex6;
    default: return inTex7;
    }
}

// --- The game's vs.1.1 shaders: generated from its token streams by tools/d3dshader.py --glsl <address>. Input
// register n is location n (as the shader's declaration places it); D3DCOLOR registers arrive as (r, g, b, a).
vec4 r[12];
int a0;
vec4 oPos, oD[2], oT[4], oFog;

vec4 vreg(int n) {
    vec4 v;
    switch (n) {
    case 0: v = inPosition; break;
    case 1: v = inNormal; break;
    case 2: v = inDiffuse; break;
    case 3: v = inSpecular; break;
    default: v = texSet(n - 4); break;
    }
    return (program.y >> n & 1) != 0 ? v.zyxw : v;
}

void skinned() {  // 0x7762a8: up to four bones (matrices from c17, three rows each), four directional lights
    r[0].w = (vec4(greaterThanEqual(vreg(0), vreg(0)))).w;
    r[3] = vreg(2).zyxw * c[7].zzzz;
    a0 = int(floor(r[3].x));
    r[0].x = (vec4(dot(vreg(0), c[a0 + 17]))).x;
    r[0].y = (vec4(dot(vreg(0), c[a0 + 18]))).y;
    r[0].z = (vec4(dot(vreg(0), c[a0 + 19]))).z;
    r[0].xyz = (vreg(1).xxxx * r[0]).xyz;
    r[1].x = (vec4(dot((vreg(3)).xyz, (c[a0 + 17]).xyz))).x;
    r[1].y = (vec4(dot((vreg(3)).xyz, (c[a0 + 18]).xyz))).y;
    r[1].z = (vec4(dot((vreg(3)).xyz, (c[a0 + 19]).xyz))).z;
    r[1].xyz = (vreg(1).xxxx * r[1]).xyz;
    a0 = int(floor(r[3].y));
    r[2].x = (vec4(dot(vreg(0), c[a0 + 17]))).x;
    r[2].y = (vec4(dot(vreg(0), c[a0 + 18]))).y;
    r[2].z = (vec4(dot(vreg(0), c[a0 + 19]))).z;
    r[0].xyz = (vreg(1).yyyy * r[2] + r[0]).xyz;
    r[2].x = (vec4(dot((vreg(3)).xyz, (c[a0 + 17]).xyz))).x;
    r[2].y = (vec4(dot((vreg(3)).xyz, (c[a0 + 18]).xyz))).y;
    r[2].z = (vec4(dot((vreg(3)).xyz, (c[a0 + 19]).xyz))).z;
    r[1].xyz = (vreg(1).yyyy * r[2] + r[1]).xyz;
    a0 = int(floor(r[3].z));
    r[2].x = (vec4(dot(vreg(0), c[a0 + 17]))).x;
    r[2].y = (vec4(dot(vreg(0), c[a0 + 18]))).y;
    r[2].z = (vec4(dot(vreg(0), c[a0 + 19]))).z;
    r[0].xyz = (vreg(1).zzzz * r[2] + r[0]).xyz;
    r[2].x = (vec4(dot((vreg(3)).xyz, (c[a0 + 17]).xyz))).x;
    r[2].y = (vec4(dot((vreg(3)).xyz, (c[a0 + 18]).xyz))).y;
    r[2].z = (vec4(dot((vreg(3)).xyz, (c[a0 + 19]).xyz))).z;
    r[1].xyz = (vreg(1).zzzz * r[2] + r[1]).xyz;
    r[4].w = (vec4(dot(vreg(1), c[7].yyyx))).w;
    a0 = int(floor(r[3].w));
    r[2].x = (vec4(dot(vreg(0), c[a0 + 17]))).x;
    r[2].y = (vec4(dot(vreg(0), c[a0 + 18]))).y;
    r[2].z = (vec4(dot(vreg(0), c[a0 + 19]))).z;
    r[0].xyz = (r[4].wwww * r[2] + r[0]).xyz;
    r[2].x = (vec4(dot((vreg(3)).xyz, (c[a0 + 17]).xyz))).x;
    r[2].y = (vec4(dot((vreg(3)).xyz, (c[a0 + 18]).xyz))).y;
    r[2].z = (vec4(dot((vreg(3)).xyz, (c[a0 + 19]).xyz))).z;
    r[1].xyz = (r[4].wwww * r[2] + r[1]).xyz;
    oPos.x = (vec4(dot(r[0], c[0]))).x;
    oPos.y = (vec4(dot(r[0], c[1]))).y;
    oPos.z = (vec4(dot(r[0], c[2]))).z;
    oPos.w = (vec4(dot(r[0], c[3]))).w;
    r[5].x = (vec4(dot(r[0], c[2]))).x;
    r[0].x = (-r[5].xxxx + c[95].xxxx).x;
    oFog.x = (r[0].xxxx * c[95].yyyy).x;
    r[2].x = (vec4(dot((r[1]).xyz, (c[8]).xyz))).x;
    r[2].y = (vec4(dot((r[1]).xyz, (c[10]).xyz))).y;
    r[2].z = (vec4(dot((r[1]).xyz, (c[12]).xyz))).z;
    r[2].w = (vec4(dot((r[1]).xyz, (c[14]).xyz))).w;
    r[2] = max(r[2], c[7].wwww);
    r[0].xyz = (r[2].xxxx * c[9]).xyz;
    r[1] = r[0] * vreg(4);
    r[0].xyz = (r[2].yyyy * c[11]).xyz;
    r[1] = r[0] * vreg(4) + r[1];
    r[0].xyz = (r[2].zzzz * c[13]).xyz;
    r[1] = r[0] * vreg(4) + r[1];
    r[0].xyz = (r[2].wwww * c[15]).xyz;
    r[1] = r[0] * vreg(4) + r[1];
    oD[0] = r[1] + c[16];
    oT[0].xy = (vreg(5)).xy;
}

void weatherPoints() {  // 0x778618
    oD[0] = c[13];
    r[0].xyz = (c[7]).xyz;
    r[2].xyz = (r[0].xyzz * vreg(0).xxxx + c[11].xyzz).xyz;
    r[0].xyz = (c[6]).xyz;
    r[1].xyz = (r[0].xyzz * vreg(0).xxxx + c[10].xyzz).xyz;
    r[0].xyz = (r[2].xyzz + -r[1].xyzz).xyz;
    r[3].xyz = (r[0].xyzz * vreg(0).zzzz + r[1].xyzz).xyz;
    r[0].xyz = (c[5]).xyz;
    r[2].xyz = (r[0].xyzz * vreg(0).xxxx + c[9].xyzz).xyz;
    r[0].xyz = (c[4]).xyz;
    r[1].xyz = (r[0].xyzz * vreg(0).xxxx + c[8].xyzz).xyz;
    r[0].xyz = (r[2].xyzz + -r[1].xyzz).xyz;
    r[1].xyz = (r[0].xyzz * vreg(0).zzzz + r[1].xyzz).xyz;
    r[0].xyz = (r[3].xyzz + -r[1].xyzz).xyz;
    r[0].xyz = (r[0].xyzz * vreg(0).yyyy + r[1].xyzz).xyz;
    r[0].w = (c[16].xxxx).w;
    r[3].x = (vec4(dot(c[0], r[0]))).x;
    r[3].y = (vec4(dot(c[1], r[0]))).y;
    r[3].z = (vec4(dot(c[2], r[0]))).z;
    r[3].w = (vec4(dot(c[3], r[0]))).w;
    r[0].y = (vec4(lessThan(c[14].xxxx, r[3].zzzz))).y;
    r[0].x = (c[16].xxxx + -r[0].yyyy).x;
    r[0].x = (r[0].xxxx * c[16].xxxx).x;
    r[2].x = (r[0].yyyy * c[16].zzzz + r[0].xxxx).x;
    r[1] = vreg(2) + -c[16].yyzz;
    r[0].x = (vreg(1).xxxx * c[16].wwww).x;
    r[0] = r[1] * r[0].xxxx;
    r[0] = r[0] * c[16].xxzz;
    r[0] = r[0] * r[2].xxxx;
    oPos = r[0] * c[15] + r[3];
    oT[0].x = (vreg(2).zzzz).x;
    oT[0].y = (c[16].xxxx + -vreg(2).yyyy).y;
    r[0].x = (c[12].xxxx + -r[3].zzzz).x;
    oFog = r[0].xxxx * c[12].yyyy;
}

void weather() {  // 0x778df0
    oD[0] = c[17];
    oT[0].xy = (vreg(2).zyzz).xy;
    r[5] = vreg(0);
    r[0].xyz = (r[5].xyzz + vreg(1).xyzz).xyz;
    r[4].xyz = (c[11]).xyz;
    r[1].xyz = (r[4].xyzz * r[0].xxxx + c[15].xyzz).xyz;
    r[3].xyz = (c[10]).xyz;
    r[2].xyz = (r[3].xyzz * r[0].xxxx + c[14].xyzz).xyz;
    r[1].xyz = (r[1].xyzz + -r[2].xyzz).xyz;
    r[8].xyz = (r[1].xyzz * r[0].zzzz + r[2].xyzz).xyz;
    r[2].xyz = (c[9]).xyz;
    r[6].xyz = (r[2].xyzz * r[0].xxxx + c[13].xyzz).xyz;
    r[1].xyz = (c[8]).xyz;
    r[7].xyz = (r[1].xyzz * r[0].xxxx + c[12].xyzz).xyz;
    r[6].xyz = (r[6].xyzz + -r[7].xyzz).xyz;
    r[7].xyz = (r[6].xyzz * r[0].zzzz + r[7].xyzz).xyz;
    r[6].xyz = (r[8].xyzz + -r[7].xyzz).xyz;
    r[0].xyz = (r[6].xyzz * r[0].yyyy + r[7].xyzz).xyz;
    r[6].xyz = (r[4].xyzz * r[5].xxxx + c[15].xyzz).xyz;
    r[4].xyz = (r[3].xyzz * r[5].xxxx + c[14].xyzz).xyz;
    r[3].xyz = (r[6].xyzz + -r[4].xyzz).xyz;
    r[4].xyz = (r[3].xyzz * r[5].zzzz + r[4].xyzz).xyz;
    r[3].xyz = (r[2].xyzz * r[5].xxxx + c[13].xyzz).xyz;
    r[2].xyz = (r[1].xyzz * r[5].xxxx + c[12].xyzz).xyz;
    r[1].xyz = (r[3].xyzz + -r[2].xyzz).xyz;
    r[2].xyz = (r[1].xyzz * r[5].zzzz + r[2].xyzz).xyz;
    r[1].xyz = (r[4].xyzz + -r[2].xyzz).xyz;
    r[3] = r[1].xyzz * r[5].yyyy + r[2].xyzz;
    r[0].xyz = (r[0].xyzz + -r[3].xyzz).xyz;
    r[2].x = (vec4(dot((c[0].xyzz).xyz, (r[0].xyzz).xyz))).x;
    r[3].w = (c[20].xxxx).w;
    r[2].y = (vec4(dot((c[1].xyzz).xyz, (r[0].xyzz).xyz))).y;
    r[2].z = (vec4(dot((c[2].xyzz).xyz, (r[0].xyzz).xyz))).z;
    r[1].x = (vec4(dot(c[0], r[3]))).x;
    r[1].y = (vec4(dot(c[1], r[3]))).y;
    r[1].z = (vec4(dot(c[2], r[3]))).z;
    r[0].xyz = (r[1].zxyy * r[2].yzxx).xyz;
    r[0].yzw = (r[1].yyzx * r[2].zzxy + -r[0].xxyz).yzw;
    r[0].x = (vec4(dot((r[0].yzww).xyz, (r[0].yzww).xyz))).x;
    r[0].x = (vec4(inversesqrt(abs(r[0].x)))).x;
    r[0].xyz = (r[0].xxxx * r[0].yzww).xyz;
    r[0].yzw = (r[0].xxyz * vreg(1).wwww).yzw;
    r[0].x = (vreg(2).yyyy + -c[20].yyyy).x;
    r[0].yzw = (r[0].xxxx * r[0].yyzw).yzw;
    r[0].x = (vreg(2).xxxx + -c[20].yyyy).x;
    r[0].xyz = (r[0].xxxx * r[2].xyzz + r[0].yzww).xyz;
    r[0].xyz = (r[1].xyzz + r[0].xyzz).xyz;
    r[0].w = (r[5].wwww).w;
    r[1].x = (vec4(dot(c[4], r[0]))).x;
    r[1].y = (vec4(dot(c[5], r[0]))).y;
    r[1].z = (vec4(dot(c[6], r[0]))).z;
    r[1].w = (vec4(dot(c[7], r[0]))).w;
    r[0].y = (vec4(lessThan(c[18].xxxx, r[1].zzzz))).y;
    r[0].x = (c[20].xxxx + -r[0].yyyy).x;
    r[0].x = (r[0].xxxx * c[20].xxxx).x;
    r[0].x = (r[0].yyyy * c[20].zzzz + r[0].xxxx).x;
    r[0] = r[1] * r[0].xxxx;
    oPos = r[0] * c[19];
    r[0].x = (c[16].xxxx + -r[1].zzzz).x;
    oFog = r[0].xxxx * c[16].yyyy;
}

void fade() {  // 0x77a580: a distance / angle fade into the colour's alpha
    oT[0].x = (vec4(dot(c[5], vreg(3)))).x;
    oT[0].y = (vec4(dot(c[6], vreg(3)))).y;
    r[0].x = (vec4(dot(c[0], vreg(0)))).x;
    r[0].y = (vec4(dot(c[1], vreg(0)))).y;
    r[0].z = (vec4(dot(c[2], vreg(0)))).z;
    r[0].w = (vec4(dot(c[3], vreg(0)))).w;
    oFog.x = (r[0].zzzz).x;
    oPos = r[0];
    r[4].x = (vec4(dot((c[0]).xyz, (vreg(1)).xyz))).x;
    r[4].y = (vec4(dot((c[1]).xyz, (vreg(1)).xyz))).y;
    r[4].z = (vec4(dot((c[2]).xyz, (vreg(1)).xyz))).z;
    r[1].y = (vec4(dot((r[0]).xyz, (r[0]).xyz))).y;
    r[1].w = (vec4(inversesqrt(abs(r[1].y)))).w;
    r[1].yz = (vec4(1.0 / r[1].w)).yz;
    r[1].x = (vec4(dot((r[4]).xyz, (-r[0]).xyz))).x;
    r[1].x = (r[1].xxxx * r[1].wwww).x;
    r[1] = r[1].xyzz * c[9];
    r[1] = r[1] + c[10];
    r[1] = min(r[1], c[4].yyyy);
    r[1] = max(c[4].xxxx, r[1]);
    r[2].xy = (r[1].xyyy * r[1].xzzz).xy;
    r[2].z = (c[4].zzzz + -r[1].xxxx).z;
    r[2].x = (r[2].xxxx * r[2].zzzz).x;
    r[2].x = (r[2].xxxx * c[4].wwww).x;
    r[3].xy = (c[4].yyyy + -r[2].xyyy).xy;
    r[2].xy = (c[11].zwww * r[2].xyyy).xy;
    r[2].xy = (r[3].xyyy * c[11].xyyy + r[2].xyyy).xy;
    oD[0].xyz = (vreg(2)).xyz;
    r[2].w = (r[2].xxxx * r[2].yyyy).w;
    oD[0].w = (vreg(2).wwww * r[2].wwww).w;
}

bool gameShader() {
    if (program.x == 0) return false;
    for (int i = 0; i < 12; ++i) r[i] = vec4(0.0);
    a0 = 0;
    oPos = vec4(0.0, 0.0, 0.0, 1.0);
    oD[0] = vec4(1.0), oD[1] = vec4(0.0);
    for (int i = 0; i < 4; ++i) oT[i] = vec4(0.0, 0.0, 0.0, 1.0);
    oFog = vec4(1.0);
    switch (program.x) {
    case 1: skinned(); break;
    case 2: weatherPoints(); break;
    case 3: weather(); break;
    default: fade(); break;
    }
    gl_Position = oPos;
    outDiffuse = clamp(oD[0], 0.0, 1.0);
    outSpecular = clamp(oD[1], 0.0, 1.0);
    for (int i = 0; i < 4; ++i) outTex[i] = oT[i];
    outFog = clamp(oFog.x, 0.0, 1.0);
    return true;
}

// D3DMCS_MATERIAL 0, COLOR1 1, COLOR2 2 (the vertex colour when the vertex has it and COLORVERTEX is on).
vec4 source(int which, vec4 diffuse, vec4 specular) {
    int s = (flags.w >> (2 * which)) & 3;
    if ((flags.x & kColorVertex) != 0) {
        if (s == 1 && (flags.x & kHasDiffuse) != 0) return diffuse;
        if (s == 2 && (flags.x & kHasSpecular) != 0) return specular;
    }
    return material[which];
}

void main() {
    gl_PointSize = 1.0;
    if (gameShader()) return;
    vec4 diffuse = (flags.x & kHasDiffuse) != 0 ? inDiffuse.zyxw : vec4(1.0);
    vec4 specular = (flags.x & kHasSpecular) != 0 ? inSpecular.zyxw : vec4(0.0);
    vec3 eye = vec3(0.0);
    vec3 normal = vec3(0.0);
    if ((flags.x & kPretransformed) != 0) {
        // Screen x, y, z and 1/w: undone into clip space against the viewport (the rasterizer redoes it).
        float w = inPosition.w > 0.0 ? 1.0 / inPosition.w : 1.0;
        vec2 ndc = vec2((inPosition.x - viewport.x) * viewport.z - 1.0, 1.0 - (inPosition.y - viewport.y) * viewport.w);
        gl_Position = vec4(ndc, (inPosition.z - depthRange.x) * depthRange.y, 1.0) * w;
        outFog = specular.a;  // pre-transformed: the fog factor comes with the vertex
    } else {
        vec4 position = vec4(inPosition.xyz, 1.0);
        gl_Position = wvp * position;
        eye = (wv * position).xyz;
        if ((flags.x & kHasNormal) != 0) {
            normal = mat3(normalMatrix) * inNormal.xyz;
            if ((flags.x & kNormalize) != 0 && dot(normal, normal) > 0.0) normal = normalize(normal);
        }
        if ((flags.x & kLighting) != 0) {
            vec3 diffuseSum = vec3(0.0), ambientSum = vec3(0.0), specularSum = vec3(0.0);
            vec3 toViewer = (flags.x & kLocalViewer) != 0 ? -normalize(eye) : vec3(0.0, 0.0, -1.0);
            for (int i = 0; i < flags.z; ++i) {
                Light l = lights[i];
                vec3 toLight;
                float attenuation = 1.0;
                if (l.position.w == 3.0) {
                    toLight = -normalize(l.direction.xyz);
                } else {
                    vec3 d = l.position.xyz - eye;
                    float distance = length(d);
                    if (distance > l.direction.w) continue;
                    toLight = d / distance;
                    attenuation = 1.0 / (l.attenuation.x + l.attenuation.y * distance + l.attenuation.z * distance * distance);
                    if (l.position.w == 2.0) {
                        float rho = dot(-toLight, normalize(l.direction.xyz));
                        if (rho <= l.spot.y) attenuation = 0.0;
                        else if (rho <= l.spot.x)
                            attenuation *= pow((rho - l.spot.y) / max(l.spot.x - l.spot.y, 1e-6), l.attenuation.w);
                    }
                }
                ambientSum += attenuation * l.ambient.rgb;
                float lambert = dot(normal, toLight);
                if (lambert > 0.0) {
                    diffuseSum += attenuation * lambert * l.diffuse.rgb;
                    if ((flags.x & kSpecular) != 0) {
                        float h = dot(normal, normalize(toLight + toViewer));
                        if (h > 0.0) specularSum += attenuation * pow(h, material[4].x) * l.specular.rgb;
                    }
                }
            }
            vec4 md = source(0, diffuse, specular), ma = source(1, diffuse, specular);
            vec4 ms = source(2, diffuse, specular), me = source(3, diffuse, specular);
            vec3 lit = md.rgb * diffuseSum + ma.rgb * (ambient.rgb + ambientSum) + me.rgb;
            specular = vec4(clamp(ms.rgb * specularSum, 0.0, 1.0), clamp(ms.a, 0.0, 1.0));
            diffuse = vec4(clamp(lit, 0.0, 1.0), clamp(md.a, 0.0, 1.0));
        }
        // Vertex fog (D3DFOG_EXP 1, EXP2 2, LINEAR 3) over eye depth or distance; without a mode, specular alpha.
        float distance = (flags.x & kRangeFog) != 0 ? length(eye) : abs(eye.z);
        if (flags.y == 3) outFog = (fog.y - distance) / (fog.y - fog.x);
        else if (flags.y == 1) outFog = exp(-distance * fog.z);
        else if (flags.y == 2) outFog = exp(-(distance * fog.z) * (distance * fog.z));
        else outFog = specular.a;
        outFog = clamp(outFog, 0.0, 1.0);
    }
    outDiffuse = diffuse;
    outSpecular = specular;
    for (int i = 0; i < 4; ++i) {
        ivec4 g = texGen[i];
        vec4 tc;
        // Generated coordinates (D3DTSS_TCI_CAMERASPACENORMAL 1, POSITION 2, REFLECTIONVECTOR 3) are 3D; given ones
        // are padded with 1 after their last component (D3D: a 2D set transforms as (u, v, 1, 0)).
        if (g.y == 1) tc = vec4(normal, 1.0);
        else if (g.y == 2) tc = vec4(eye, 1.0);
        else if (g.y == 3) { vec3 e = normalize(eye); tc = vec4(e - 2.0 * dot(normal, e) * normal, 1.0); }
        else {
            tc = texSet(g.x);
            if (g.w == 1) tc = vec4(tc.x, 1.0, 0.0, 0.0);
            else if (g.w == 2) tc = vec4(tc.xy, 1.0, 0.0);
            else if (g.w == 3) tc = vec4(tc.xyz, 1.0);
        }
        int count = g.z & 255;
        if (count != 0 && (flags.x & kPretransformed) == 0) {
            tc = texMatrix[i] * tc;
            // Projected: divided by the last counted component in the fragment shader (q goes to w).
            if ((g.z & 256) != 0) tc = vec4(tc.xy, 0.0, count == 2 ? tc.y : count == 3 ? tc.z : tc.w);
            else tc.w = 1.0;
        } else {
            tc.w = 1.0;
        }
        outTex[i] = tc;
    }
}
