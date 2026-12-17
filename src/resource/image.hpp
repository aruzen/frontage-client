//
// Created by morimoto_hibiki on 2025/12/15.
//

#ifndef FRONTAGE_CLIENT_IMAGE_HPP
#define FRONTAGE_CLIENT_IMAGE_HPP


#include <VSL/vsl.hpp>
#include <AHO/engine.hpp>
#include <AHO/engine/standard_engine.hpp>

#include "../utils/bitmap_text.hpp"

namespace utils {
    struct StbiImage;
}

struct Image {
    struct Context {
        aho::StandardEngine engine;
        vsl::graphic_resource::BindingLayout texture_binding_layout;
        vsl::graphic_resource::Pool texture_pool;
    };

    static Context make_context(std::optional<aho::StandardEngine> engine);

    static std::optional<Context>& init_contxt(std::optional<aho::StandardEngine> engine = std::nullopt, bool clean = false);

    static Context& get_context();

    std::string name;
    uint32_t channel, width, height;
    vsl::graphic_resource::Resource resource;
    vsl::ImageAccessor image;
    vsl::SamplerAccessor sampler;

    Image(const std::string &name, const std::string &file);

    Image(const std::string &name, const utils::StbiImage &image);

    Image(const std::string &name, utils::Bitmap bitmap);

    Image(const std::string &name, size_t width, size_t height, size_t channel, unsigned char *buf);

    void update(const std::string& file_name);

    void update(const utils::StbiImage& image);

    void update(const utils::Bitmap& bitmap);

    void update(size_t width, size_t height, size_t channel, unsigned char *buf);

    aho::d2::VectorI size();
};

struct ImageArray {
    std::string name;
    uint32_t channel, width, height;
    vsl::graphic_resource::Resource resource;
    vsl::ImageAccessor image;
    vsl::SamplerAccessor sampler;

    ImageArray(const std::string &name, std::initializer_list<std::string> files)
            : ImageArray(name, std::vector(files.begin(), files.end())) {};

    ImageArray(const std::string &name, std::vector<std::string> file);

    ImageArray(const std::string &name, const std::vector<utils::StbiImage> &images);

    ImageArray(const std::string &name, std::vector<utils::Bitmap> bitmap);

    ImageArray(const std::string &name, size_t width, size_t height, size_t channel, size_t count,
               std::vector<unsigned char *> bufs);

    void update(std::vector<std::string> file_name);

    void update(const std::vector<utils::StbiImage> &images);

    void update(std::vector<utils::Bitmap> bitmap);

    void update(size_t width, size_t height, size_t channel, size_t count, std::vector<unsigned char *> buf);

    void update(const std::string &file_name);

    void update(const utils::Bitmap &bitmap);

    void update(size_t width, size_t height, size_t channel, size_t target, unsigned char *buf);

    aho::d2::VectorI size();
};



#endif //FRONTAGE_CLIENT_IMAGE_HPP
