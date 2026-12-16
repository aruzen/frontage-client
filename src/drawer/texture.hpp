#pragma once
#include "render_types.hpp"
#include <AHO/drawer/draw_phase.hpp>
#include <AHO/image_readback.hpp>
#include <memory>
#include <optional>
#include <string>

namespace frontage {
struct PickRequest { unsigned x, y; bool click = false; };
struct RenderResult {
    bool submitted = false;
    std::optional<aho::ImageReadbackTicket> pick;
    std::optional<aho::ImageReadbackTicket> capture;
};
class Renderer {
public:
    explicit Renderer(aho::Window window);
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    void clear();
    const Image& image(const std::string& resource);
    void sprite(const Image& image, Rect rect, Color tint = {}, unsigned id = 0,
                std::optional<Rect> clip = std::nullopt);
    void sprite_quad(const Image& image, const Quad& quad, Color tint = {}, unsigned id = 0,
                     std::optional<Rect> clip = std::nullopt);
    void fill_quad(const Quad& quad, Color color, unsigned id = 0, std::optional<Rect> clip = std::nullopt);
    void fill(Rect rect, Color color, unsigned id = 0, std::optional<Rect> clip = std::nullopt);
    void outline(Rect rect, Color color, float thickness = 1, unsigned id = 0, std::optional<Rect> clip = std::nullopt);
    void text(const std::string& message, float x, float y, float size, Color tint = {}, unsigned id = 0,
              bool centered = false, bool mono = false);
    void button(Rect rect, const std::string& label, unsigned id, unsigned hovered, bool primary = false);
    RenderResult render(aho::engine::GraphicalEngine& engine, std::optional<PickRequest> pick = std::nullopt, bool capture = false);
    std::pair<float, float> canvas_to_pixel(float x, float y) const;
    std::pair<float, float> pixel_to_canvas(float x, float y) const;
    std::pair<unsigned, unsigned> extent() const;
    size_t frame_count() const;
    size_t generation() const;
private:
    struct Impl;
    std::unique_ptr<Impl> _impl;
};
unsigned read_id(const aho::ImageReadbackTicket& ticket);
}
