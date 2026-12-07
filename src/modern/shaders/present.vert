#version 450
// Renderer=Vulkan: one triangle over the viewport (the back buffer's place in the window) for the gamma pass.
layout(location = 0) out vec2 outUv;

void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    outUv = vec2(p.x, 1.0 - p.y);
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
