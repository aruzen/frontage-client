#version 450
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 texcoord;
layout(set = 0, binding = 0) uniform Frame { vec4 viewport; vec4 canvas; } frame;
layout(push_constant) uniform Draw { vec4 rect; vec4 tint; vec4 uv; uvec4 meta; } item;
layout(location = 0) out vec2 uv;
void main() {
    vec2 pixel = item.rect.xy + position * item.rect.zw;
    pixel = pixel * frame.canvas.x + frame.canvas.yz;
    gl_Position = item.meta.y == 1u ? vec4(position * 2.0 - 1.0, 0.0, 1.0)
        : vec4(pixel / frame.viewport.xy * 2.0 - 1.0, 0.0, 1.0);
    uv = item.uv.xy + texcoord * item.uv.zw;
}
