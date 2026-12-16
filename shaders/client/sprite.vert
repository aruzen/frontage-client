#version 450
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 texcoord;
layout(set = 0, binding = 0) uniform Frame { vec4 viewport; vec4 canvas; } frame;
layout(push_constant) uniform Draw {
    vec4 corners01;
    vec4 corners23;
    vec4 weights;
    vec4 tint;
    uvec4 meta;
} item;
layout(location = 0) out vec2 uv;
void main() {
    if (item.meta.y == 1u) {
        gl_Position = vec4(position * 2.0 - 1.0, 0.0, 1.0);
    } else {
        vec2 corners[4] = vec2[4](item.corners01.xy, item.corners01.zw, item.corners23.xy, item.corners23.zw);
        vec2 pixel = corners[gl_VertexIndex] * frame.canvas.x + frame.canvas.yz;
        float w = item.weights[gl_VertexIndex];
        // Keep clip w so ground textures interpolate in the plane of the board.
        gl_Position = vec4((pixel / frame.viewport.xy * 2.0 - 1.0) * w, 0.0, w);
    }
    uv = texcoord;
}
