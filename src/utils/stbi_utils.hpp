#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <stb_image.h>

namespace utils {

enum class ResizeType : std::uint8_t {
    Nearest,
    Linear,
    Lanczos
};

struct StbiImage {
    stbi_uc *data = nullptr;
    size_t width = 0;
    size_t height = 0;
    size_t channel = 0;

    StbiImage() = default;
    explicit StbiImage(const std::string &file_path, std::optional<size_t> desire_channel = STBI_rgb_alpha);
    StbiImage(stbi_uc *data, size_t width, size_t height, size_t channel);

    StbiImage(const StbiImage &other) = delete;
    StbiImage &operator=(const StbiImage &other) = delete;
    StbiImage(StbiImage &&other) noexcept;
    StbiImage &operator=(StbiImage &&other) noexcept;

    ~StbiImage();

    bool blit(const StbiImage &src, size_t xoffset = 0, size_t yoffset = 0);
    StbiImage copy() const;
    StbiImage resize(double m, ResizeType type = ResizeType::Linear) const;
    StbiImage resize(size_t width, size_t height, ResizeType type = ResizeType::Linear) const;
    StbiImage resize_nearest(size_t width, size_t height) const;
    StbiImage resize_linear(size_t width, size_t height) const;
    StbiImage resize_lanczos(size_t width, size_t height) const;
};

}
