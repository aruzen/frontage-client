#include "image.hpp"
#include <AHO/image_readback.hpp>
#include <AHO/x/command/texture_update.hpp>
#include <AHO/x/resource/typed_texture.hpp>
#include <VSL/vulkan/phase.hpp>
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>

namespace frontage {
Image::Image(const aho::RenderContext& context, const std::filesystem::path& file)
    : _descriptor(context.device(), context.descriptor_manager()) {
    // Reading bytes via filesystem::path also supports Japanese filenames on Windows.
    std::ifstream stream(file, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot open image: " + file.string());
    const std::vector<unsigned char> encoded((std::istreambuf_iterator<char>(stream)), {});
    if (encoded.empty() || encoded.size() > size_t(std::numeric_limits<int>::max()))
        throw std::runtime_error("Invalid image file: " + file.string());
    int width = 0, height = 0, channels = 0;
    std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(encoded.data(), int(encoded.size()), &width, &height, &channels, STBI_rgb_alpha), stbi_image_free);
    if (!pixels || width <= 0 || height <= 0)
        throw std::runtime_error("Cannot decode image: " + file.string());
    upload(context, unsigned(width), unsigned(height), {pixels.get(), size_t(width) * height * 4});
}
Image::Image(const aho::RenderContext& context, const utils::Bitmap& bitmap)
    : _descriptor(context.device(), context.descriptor_manager()) {
    if (bitmap.width <= 0 || bitmap.height <= 0 || bitmap.pixels.size() != size_t(bitmap.width) * bitmap.height)
        throw std::invalid_argument("Invalid text bitmap");
    std::vector<unsigned char> rgba(bitmap.pixels.size() * 4, 255);
    for (size_t i = 0; i < bitmap.pixels.size(); ++i) rgba[i * 4 + 3] = bitmap.pixels[i];
    upload(context, unsigned(bitmap.width), unsigned(bitmap.height), rgba);
}
Image::Image(const aho::RenderContext& context, unsigned width, unsigned height, std::span<const unsigned char> rgba)
    : _descriptor(context.device(), context.descriptor_manager()) {
    upload(context, width, height, rgba);
}
void Image::upload(const aho::RenderContext& context, unsigned width, unsigned height, std::span<const unsigned char> rgba) {
    if (!width || !height || rgba.size() != size_t(width) * height * 4)
        throw std::invalid_argument("RGBA upload size does not match image dimensions");
    _width = width; _height = height;
    _sampler = vsl::Sampler(context.device(), vsl::SamplingMode::LINEAR, vsl::EdgeMode::CLAMP_TO_EDGE);
    _texture.emplace(context.device(), width, height, vsl::data_format::SRGB8_RGBA);
    aho::resource::Buffer<aho::resource::BufferType::GENERAL> pixels;
    pixels.assign(std::as_bytes(rgba));
    auto phase = context.commands().start_phase<vsl::ComputePhase>();
    phase << _texture->update(pixels);
    const auto completion = phase.completion();
    if (phase.submit() != vsl::ComputePhase::SubmitResult::SUCCESS || !completion.wait())
        throw std::runtime_error("Texture upload did not complete");
    _descriptor.write<0>(aho::x::resource::typed_texture(*_texture, _sampler));
}
void save_png(const std::filesystem::path& path, const aho::ImagePixels& pixels) {
    if (pixels.format != vsl::data_format::SRGB8_RGBA && pixels.format != vsl::data_format::UNSIGNED_NORMALIZED8_RGBA)
        throw std::invalid_argument("PNG export expects RGBA8 pixels");
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
    std::ofstream stream(path, std::ios::binary);
    if (!stream) throw std::runtime_error("Cannot create screenshot: " + path.string());
    const auto write = [](void* output, void* bytes, int count) {
        static_cast<std::ofstream*>(output)->write(static_cast<const char*>(bytes), count);
    };
    if (!stbi_write_png_to_func(write, &stream, int(pixels.width), int(pixels.height), 4, pixels.bytes.data(), int(pixels.row_stride)) || !stream)
        throw std::runtime_error("Cannot write screenshot: " + path.string());
}
}
