#include "texture.hpp"
#include "../global.hpp"
#include <VSL/utils/typed_frame_resources.hpp>
#include <VSL/vulkan/commands/render_pass_begin.hpp>
#include <VSL/vulkan/commands/render_pass_end.hpp>
#include <VSL/vulkan/stages/color_blend.hpp>
#include <VSL/vulkan/stages/dynamic_state.hpp>
#include <VSL/vulkan/stages/input_assembly.hpp>
#include <VSL/vulkan/stages/multisample.hpp>
#include <VSL/vulkan/stages/rasterization.hpp>
#include <VSL/vulkan/stages/shader_group.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <stdexcept>
#include <vector>

namespace frontage {
namespace {
constexpr std::array<Vertex, 4> QUAD{{{{0, 0}, {0, 0}}, {{0, 1}, {0, 1}},
                                    {{1, 1}, {1, 1}}, {{1, 0}, {1, 0}}}};
constexpr std::array<std::uint16_t, 6> INDICES{0, 1, 2, 2, 3, 0};
vsl::RenderPass make_pass(const aho::RenderContext& context) {
    vsl::RenderPassDescription description;
    description.add_color({.format = vsl::data_format::SRGB8_RGBA,
        .final_layout = vsl::ImageLayout::SHADER_READ_ONLY_OPTIMAL});
    description.add_color({.format = vsl::data_format::UNSIGNED_INT,
        .final_layout = vsl::ImageLayout::GENERAL});
    return {context.device(), std::move(description)};
}
struct RenderFrame {
    typed::TypedUniformBuffer<FrameLayout> uniform;
    typed::TypedDescriptorSet<FrameSet> descriptor;
    vsl::Image<vsl::ImageType::COLOR_ATTACHMENT | vsl::ImageType::SAMPLED | vsl::ImageType::TRANSFER_SRC> color;
    vsl::Image<vsl::ImageType::COLOR_ATTACHMENT | vsl::ImageType::TRANSFER_SRC> ids;
    vsl::Sampler sampler;
    typed::TypedDescriptorSet<TextureSet> display;
    vsl::FrameBuffer target;
    RenderFrame(const aho::RenderContext& context, vsl::RenderPass pass, unsigned width, unsigned height)
        : uniform(context.device(), FrameUniform{}),
          descriptor(context.device(), context.descriptor_manager()),
          color(context.device(), width, height, vsl::data_format::SRGB8_RGBA),
          ids(context.device(), width, height, vsl::data_format::UNSIGNED_INT),
          sampler(context.device(), vsl::SamplingMode::LINEAR, vsl::EdgeMode::CLAMP_TO_EDGE), display(context.device(), context.descriptor_manager()),
          target(pass, width, height, {color, ids}) {
        descriptor.write<0>(uniform);
        display.write<0>(typed::TypedTexture(color, sampler));
    }
};
struct Item {
    const Image* image;
    Quad quad;
    Color tint;
    unsigned id;
    std::optional<Rect> clip;
};
DrawParameters parameters(const Quad& quad, Color tint, unsigned id = 0, bool present = false) {
    return {{quad[0].x, quad[0].y, quad[1].x, quad[1].y}, {quad[2].x, quad[2].y, quad[3].x, quad[3].y},
        {quad[0].w, quad[1].w, quad[2].w, quad[3].w}, {tint.r, tint.g, tint.b, tint.a},
        {id, present ? 1u : 0u, 0, 0}};
}
}

struct Renderer::Impl {
    aho::Window window;
    aho::RenderContext context;
    vsl::CommandManager commands;
    typed::TypedVertexBuffer<Vertex> vertices;
    typed::TypedIndexBuffer<std::uint16_t> indices;
    vsl::RenderPass pass;
    vsl::Shader<vsl::ShaderType::VERTEX> vertex;
    vsl::Shader<vsl::ShaderType::FRAGMENT> fragment, present;
    std::optional<SpritePipeline> pipeline, presentation;
    std::unique_ptr<typed::TypedFrameResources<RenderFrame>> frames;
    aho::ImageReadback reader;
    std::shared_ptr<aho::window::WindowResizeHookPlugin> resize;
    vsl::data_format::Format presentation_format = vsl::data_format::UNDEFINED;
    std::map<std::string, std::unique_ptr<Image>> images, texts;
    std::unique_ptr<Image> white;
    std::vector<Item> items;
    unsigned width = 0, height = 0;
    float scale = 1, offset_x = 0, offset_y = 0;
    size_t generation = 0;

    explicit Impl(aho::Window window)
        : window(std::move(window)), context(this->window.render_context()), commands(context.commands()),
          vertices(context.device(), QUAD), indices(context.device(), INDICES), pass(make_pass(context)),
          vertex(context.device(), shader_path("sprite.vert.spv")),
          fragment(context.device(), shader_path("sprite.frag.spv")),
          present(context.device(), shader_path("present.frag.spv")),
          reader(context.commands(), 4, 6) {
        const std::array<unsigned char, 4> pixel{255, 255, 255, 255};
        white = std::make_unique<Image>(context, 1, 1, pixel);
        namespace pl = vsl::pipeline_layout;
        pipeline.emplace(context.device(), pass, pl::ShaderGroup("frontage sprites", {vertex, fragment}),
            pl::ColorBlend(std::vector<pl::ColorBlendAttachment>{{},
                {.enabled = false, .write_mask = pl::ColorWriteMask::R}}),
            pl::InputAssembly{}, pl::Rasterization{pl::CullingMode::NONE}, pl::Multisample{},
            pl::DynamicState{}, vsl::Viewport{}, vsl::Scissor{});
        rebuild();
        resize = this->window.add_plugin<aho::window::WindowResizeHookPlugin>([this](aho::Window*) { rebuild(); });
    }
    ~Impl() {
        window.remove_plugin(resize);
        try { commands.wait_idle(); } catch (...) {}
    }
    void rebuild() {
        const auto extent = context.scissor();
        if (!extent.width || !extent.height) return;
        if (!frames || width != extent.width || height != extent.height) {
            width = extent.width; height = extent.height;
            scale = std::min(float(width) / CANVAS_WIDTH, float(height) / CANVAS_HEIGHT);
            offset_x = (float(width) - CANVAS_WIDTH * scale) * .5f;
            offset_y = (float(height) - CANVAS_HEIGHT * scale) * .5f;
            frames = std::make_unique<typed::TypedFrameResources<RenderFrame>>(context.commands(),
                [this](size_t) { return RenderFrame(context, pass, width, height); });
        }
        if (!presentation || presentation_format != context.format()) {
            namespace pl = vsl::pipeline_layout;
            presentation.emplace(context.device(), context.render_pass(),
                pl::ShaderGroup("frontage presentation", {vertex, present}), pl::ColorBlend{pl::ColorBlendAttachment{.enabled = false}},
                pl::InputAssembly{}, pl::Rasterization{pl::CullingMode::NONE}, pl::Multisample{},
                pl::DynamicState{}, vsl::Viewport{}, vsl::Scissor{});
            presentation_format = context.format();
        }
        ++generation;
    }
    vsl::Scissor scissor(const std::optional<Rect>& clip) const {
        if (!clip) return context.scissor();
        const auto left = std::clamp(int(std::floor(clip->x * scale + offset_x)), 0, int(width));
        const auto top = std::clamp(int(std::floor(clip->y * scale + offset_y)), 0, int(height));
        const auto right = std::clamp(int(std::ceil((clip->x + clip->width) * scale + offset_x)), left, int(width));
        const auto bottom = std::clamp(int(std::ceil((clip->y + clip->height) * scale + offset_y)), top, int(height));
        return {float(left), float(top), float(right - left), float(bottom - top)};
    }
};

Renderer::Renderer(aho::Window window) : _impl(std::make_unique<Impl>(std::move(window))) {}
Renderer::~Renderer() = default;
void Renderer::clear() {
    _impl->items.clear();
    // Dynamic labels remain bounded; previously submitted draws retain their GPU resources.
    if (_impl->texts.size() > 256) _impl->texts.clear();
}
const Image& Renderer::image(const std::string& resource) {
    auto& image = _impl->images[resource];
    if (!image) image = std::make_unique<Image>(_impl->context, asset_path(resource));
    return *image;
}
void Renderer::sprite(const Image& image, Rect rect, Color tint, unsigned id, std::optional<Rect> clip) {
    if (rect.width <= 0 || rect.height <= 0) return;
    const float right = rect.x + rect.width;
    const float bottom = rect.y + rect.height;
    sprite_quad(image, {{{rect.x, rect.y}, {rect.x, bottom}, {right, bottom}, {right, rect.y}}}, tint, id, clip);
}
void Renderer::sprite_quad(const Image& image, const Quad& quad, Color tint, unsigned id, std::optional<Rect> clip) {
    _impl->items.push_back({&image, quad, tint, id, clip});
}
void Renderer::fill_quad(const Quad& quad, Color color, unsigned id, std::optional<Rect> clip) {
    sprite_quad(*_impl->white, quad, color, id, clip);
}
void Renderer::fill(Rect rect, Color color, unsigned id, std::optional<Rect> clip) {
    sprite(*_impl->white, rect, color, id, clip);
}
void Renderer::outline(Rect r, Color color, float thickness, unsigned id, std::optional<Rect> clip) {
    fill({r.x, r.y, r.width, thickness}, color, id, clip);
    fill({r.x, r.y + r.height - thickness, r.width, thickness}, color, id, clip);
    fill({r.x, r.y, thickness, r.height}, color, id, clip);
    fill({r.x + r.width - thickness, r.y, thickness, r.height}, color, id, clip);
}
void Renderer::text(const std::string& message, float x, float y, float size, Color tint, unsigned id, bool centered, bool mono) {
    const auto key = (mono ? "mono:" : "jp:") + message;
    auto& texture = _impl->texts[key];
    if (!texture) {
        utils::Bitmap bitmap;
        std::string error;
        const auto font = asset_path(mono ? "font/VT323-Regular.ttf" : "font/HannariMincho-Regular.ttf");
        if (!utils::RenderTextBitmap(font, message, 64, bitmap, 4, &error))
            throw std::runtime_error("Text rendering failed: " + error);
        texture = std::make_unique<Image>(_impl->context, bitmap);
    }
    const float ratio = size / 64;
    const float width = texture->width() * ratio;
    sprite(*texture, {centered ? x - width / 2 : x, y, width, texture->height() * ratio}, tint, id);
}
void Renderer::button(Rect rect, const std::string& label, unsigned id, unsigned hovered, bool primary) {
    const bool active = id == hovered;
    const Color border = active ? Color{1, .77f, .36f, 1} : Color{.35f, .31f, .22f, 1};
    fill({rect.x + 3, rect.y + 4, rect.width, rect.height}, {0, 0, 0, .3f}, id);
    fill(rect, primary ? (active ? Color{.38f, .24f, .09f, 1} : Color{.23f, .14f, .065f, 1})
                       : (active ? Color{.10f, .15f, .18f, 1} : Color{.045f, .075f, .095f, 1}), id);
    outline(rect, border, 1, id);
    text(label, rect.x + rect.width / 2, rect.y + (rect.height - 24) / 2 - 2, 24,
         primary ? Color{1, .84f, .53f, 1} : Color{.8f, .86f, .85f, 1}, id, true);
}
RenderResult Renderer::render(aho::engine::GraphicalEngine& engine, std::optional<PickRequest> pick, bool capture) {
    RenderResult result;
    auto& d = *_impl;
    const auto size = d.window.frame_size();
    if (size.value.x.value <= 0 || size.value.y.value <= 0) return result;
    aho::DrawPhase phase(engine, [](auto&) {});
    if (phase.state != vsl::ComputePhase::State::WAIT_SUBMIT) return result;
    d.frames->update(phase, [&](RenderFrame& frame) {
        const FrameUniform uniform{{float(d.width), float(d.height), 0, 0}, {d.scale, d.offset_x, d.offset_y, 0}};
        frame.uniform.copy(std::span(&uniform, 1));
    });
    const auto& frame = d.frames->get(phase);
    phase << vsl::command::RenderPassBegin(frame.target, {vsl::ClearColor{.018f, .027f, .035f, 1}, vsl::ClearUint{}})
          << d.context.viewport();
    for (const auto& item : d.items) {
        const auto scissor = d.scissor(item.clip);
        if (!scissor.width || !scissor.height) continue;
        auto draw = d.pipeline->bind_vertices(d.vertices).bind_resources(frame.descriptor, item.image->descriptor())
            .push_constants(Pushes::Values(parameters(item.quad, item.tint, item.id)))
            .draw_indexed(d.indices, INDICES.size());
        phase << scissor << draw;
    }
    phase << vsl::command::RenderPassEnd{};
    if (pick && pick->x < d.width && pick->y < d.height) {
        result.pick = d.reader.record(phase, frame.ids, vsl::ImageLayout::GENERAL, {pick->x, pick->y, 1, 1});
        if (!result.pick && pick->click) throw std::runtime_error("No readback slot available for a click");
    }
    if (capture) {
        result.capture = d.reader.record(phase, frame.color, vsl::ImageLayout::SHADER_READ_ONLY_OPTIMAL);
        if (!result.capture) throw std::runtime_error("No readback slot available for screenshot");
    }
    // AHO exposes the default framebuffer through WindowData; context resolves the current render pass.
    phase << vsl::command::RenderPassBegin(d.context.render_pass(), d.window.data2->frame_buffer)
          << d.context.viewport() << d.context.scissor()
          << d.presentation->bind_vertices(d.vertices).bind_resources(frame.descriptor, frame.display)
                 .push_constants(Pushes::Values(parameters(Quad{}, {}, 0, true)))
                 .draw_indexed(d.indices, INDICES.size());
    const auto submitted = phase.submit();
    if (submitted == vsl::ComputePhase::SubmitResult::WANT_RECREATE_SWAPCHAIN) return {};
    if (submitted != vsl::ComputePhase::SubmitResult::SUCCESS) throw std::runtime_error("Frame submission failed");
    result.submitted = true;
    return result;
}
std::pair<float, float> Renderer::canvas_to_pixel(float x, float y) const {
    return {x * _impl->scale + _impl->offset_x, y * _impl->scale + _impl->offset_y};
}
std::pair<float, float> Renderer::pixel_to_canvas(float x, float y) const {
    return {(x - _impl->offset_x) / _impl->scale, (y - _impl->offset_y) / _impl->scale};
}
std::pair<unsigned, unsigned> Renderer::extent() const { return {_impl->width, _impl->height}; }
size_t Renderer::frame_count() const { return _impl->frames->frame_count(); }
size_t Renderer::generation() const { return _impl->generation; }
unsigned read_id(const aho::ImageReadbackTicket& ticket) {
    const auto pixels = ticket.read();
    if (pixels.bytes.size() != sizeof(std::uint32_t)) throw std::runtime_error("Invalid picking result size");
    std::uint32_t id;
    std::memcpy(&id, pixels.bytes.data(), sizeof(id));
    return id;
}
}
