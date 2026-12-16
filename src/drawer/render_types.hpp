#pragma once
#include "../resource/image.hpp"
#include <VSL/utils/typed_pipeline.hpp>
#include <array>

namespace frontage {
struct Rect {
    float x, y, width, height;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + width && py < y + height; }
};
struct Color { float r = 1, g = 1, b = 1, a = 1; };
struct ProjectedPoint { float x, y, w = 1; };
// Ordered top-left, bottom-left, bottom-right, top-right in the texture.
using Quad = std::array<ProjectedPoint, 4>;
struct Vertex { float position[2]; float uv[2]; };
struct FrameUniform { float viewport[4]; float canvas[4]; };
struct DrawParameters { float corners01[4]; float corners23[4]; float weights[4]; float tint[4]; std::uint32_t meta[4]; };
using VertexRecord = typed::VertexRecord<Vertex, VSL_VERTEX_MEMBER(Vertex, position), VSL_VERTEX_MEMBER(Vertex, uv)>;
using VertexInput = typed::TypedVertexInput<VertexRecord::Binding<0>>;
using FrameLayout = typed::BlockRecord<FrameUniform, VSL_BLOCK_MEMBER(FrameUniform, viewport), VSL_BLOCK_MEMBER(FrameUniform, canvas)>;
using FrameSet = typed::DescriptorSet<0, typed::UniformBinding<0, FrameLayout, vsl::ShaderFlag::VERTEX>>;
using Resources = typed::ResourceSchema<FrameSet, TextureSet>;
using DrawLayout = typed::BlockRecord<DrawParameters, VSL_BLOCK_MEMBER(DrawParameters, corners01),
    VSL_BLOCK_MEMBER(DrawParameters, corners23), VSL_BLOCK_MEMBER(DrawParameters, weights),
    VSL_BLOCK_MEMBER(DrawParameters, tint), VSL_BLOCK_MEMBER(DrawParameters, meta)>;
using Pushes = typed::PushSchema<typed::PushRange<DrawLayout, vsl::ShaderFlag::VERTEX | vsl::ShaderFlag::FRAGMENT>>;
using SpritePipeline = typed::TypedGraphicsPipeline<VertexInput, Resources, Pushes>;
}
