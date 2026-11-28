#pragma once
#include <AHO/render_context.hpp>
#include <AHO/image_readback.hpp>
#include <VSL/utils/typed_resources.hpp>
#include <AHO/x/resource/texture.hpp>
#include "../utils/bitmap_text.hpp"
#include <filesystem>
#include <span>

namespace frontage {
namespace typed = vsl::typed;
using TextureSet = typed::DescriptorSet<1, typed::TextureBinding<0, vsl::ShaderFlag::FRAGMENT>>;

class Image {
public:
    Image(const aho::RenderContext& context, const std::filesystem::path& file);
    Image(const aho::RenderContext& context, const utils::Bitmap& bitmap);
    Image(const aho::RenderContext& context, unsigned width, unsigned height, std::span<const unsigned char> rgba);
    unsigned width() const { return _width; }
    unsigned height() const { return _height; }
    const typed::TypedDescriptorSet<TextureSet>& descriptor() const { return _descriptor; }
private:
    unsigned _width = 0, _height = 0;
    std::optional<aho::x::resource::Texture> _texture;
    vsl::SamplerAccessor _sampler;
    typed::TypedDescriptorSet<TextureSet> _descriptor;
    void upload(const aho::RenderContext& context, unsigned width, unsigned height, std::span<const unsigned char> rgba);
};
void save_png(const std::filesystem::path& path, const aho::ImagePixels& pixels);
}
