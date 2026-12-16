#version 450
layout(set = 1, binding = 0) uniform sampler2D image;
layout(push_constant) uniform Draw {
    vec4 corners01;
    vec4 corners23;
    vec4 weights;
    vec4 tint;
    uvec4 meta;
} item;
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;
layout(location = 1) out uint object_id;
void main() {
    color = texture(image, uv) * item.tint;
    if (color.a < 0.01) discard;
    object_id = item.meta.x;
}
