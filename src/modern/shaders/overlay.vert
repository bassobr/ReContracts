#version 450
// In-game settings overlay: screen-space quads (NDC already) with a font atlas UV.
layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec2 inUv;
layout(location = 2) in vec4 inColor;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 color;

void main() {
    uv = inUv;
    color = inColor;
    gl_Position = vec4(inPosition, 0.0, 1.0);
}
