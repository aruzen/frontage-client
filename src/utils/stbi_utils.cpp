//
// Created by morimoto_hibiki on 2026/01/07.
//

#include "stbi_utils.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

namespace utils {
    StbiImage::StbiImage(const std::string &file_path, std::optional<size_t> desire_channel) {
        if (!std::filesystem::exists(file_path))
            throw std::runtime_error("error: not found. : " + file_path);;
        int w = 0;
        int h = 0;
        int c = 0;
        if (desire_channel && *desire_channel == 0) return;
        data = stbi_load(file_path.c_str(), &w, &h, &c, desire_channel ? static_cast<int>(*desire_channel) : 0);
        if (data) {
            width = static_cast<size_t>(w);
            height = static_cast<size_t>(h);
            channel = desire_channel ? *desire_channel : static_cast<size_t>(c);
        } else {
            throw std::runtime_error("error: not found. : " + file_path);
        }
    }

    StbiImage::StbiImage(stbi_uc *data, size_t width, size_t height, size_t channel)
            : data(data), width(width), height(height), channel(channel) {}

    StbiImage::StbiImage(StbiImage &&other) noexcept {
        data = other.data;
        width = other.width;
        height = other.height;
        channel = other.channel;
        other.data = nullptr;
        other.width = 0;
        other.height = 0;
        other.channel = 0;
    }

    StbiImage &StbiImage::operator=(StbiImage &&other) noexcept {
        if (this == &other) return *this;
        if (data) stbi_image_free(data);
        data = other.data;
        width = other.width;
        height = other.height;
        channel = other.channel;
        other.data = nullptr;
        other.width = 0;
        other.height = 0;
        other.channel = 0;
        return *this;
    }

    StbiImage::~StbiImage() {
        if (data)
            stbi_image_free(data);
    }

    namespace {

        inline stbi_uc clamp_byte(double v) {
            if (v <= 0.0) return 0;
            if (v >= 255.0) return 255;
            return static_cast<stbi_uc>(v + 0.5);
        }

        inline double sinc(double x) {
            if (x == 0.0) return 1.0;
            const double pix = std::acos(-1.0) * x;
            return std::sin(pix) / pix;
        }

        inline double lanczos(double x, int a) {
            if (x <= -a || x >= a) return 0.0;
            return sinc(x) * sinc(x / static_cast<double>(a));
        }

        inline void accumulate_sample(const stbi_uc *src, size_t channel, bool has_alpha, size_t alpha_index,
                                      double weight, double &sum_w, double &sum_alpha, std::vector<double> &sum_c) {
            sum_w += weight;
            if (has_alpha) {
                const double alpha = static_cast<double>(src[alpha_index]) / 255.0;
                sum_alpha += weight * alpha;
                if (channel == 2) {
                    sum_c[0] += weight * (static_cast<double>(src[0]) / 255.0) * alpha;
                } else {
                    for (size_t c = 0; c < channel; ++c) {
                        if (c == alpha_index) continue;
                        sum_c[c] += weight * (static_cast<double>(src[c]) / 255.0) * alpha;
                    }
                }
            } else {
                for (size_t c = 0; c < channel; ++c)
                    sum_c[c] += weight * (static_cast<double>(src[c]) / 255.0);
            }
        }

        inline void write_out(stbi_uc *dst, size_t channel, bool has_alpha, size_t alpha_index,
                              double sum_w, double sum_alpha, const std::vector<double> &sum_c) {
            if (sum_w == 0.0) {
                for (size_t c = 0; c < channel; ++c) dst[c] = 0;
                return;
            }
            if (has_alpha) {
                const double alpha = sum_alpha / sum_w;
                if (channel == 2) {
                    const double g = (alpha > 0.0) ? (sum_c[0] / sum_w) / alpha : 0.0;
                    dst[0] = clamp_byte(g * 255.0);
                    dst[1] = clamp_byte(alpha * 255.0);
                } else {
                    for (size_t c = 0; c < channel; ++c) {
                        if (c == alpha_index) continue;
                        const double v = (alpha > 0.0) ? (sum_c[c] / sum_w) / alpha : 0.0;
                        dst[c] = clamp_byte(v * 255.0);
                    }
                    dst[alpha_index] = clamp_byte(alpha * 255.0);
                }
            } else {
                for (size_t c = 0; c < channel; ++c) {
                    const double v = (sum_c[c] / sum_w) * 255.0;
                    dst[c] = clamp_byte(v);
                }
            }
        }
    }

    bool StbiImage::blit(const StbiImage &src, size_t xoffset, size_t yoffset) {
        if (!data || !src.data) return false;
        if (channel != src.channel) return false;
        if (xoffset >= width || yoffset >= height) return false;

        const size_t copy_width = std::min(src.width, width - xoffset);
        const size_t copy_height = std::min(src.height, height - yoffset);
        if (copy_width == 0 || copy_height == 0) return false;

        const bool has_alpha = (channel == 2 || channel == 4);
        const size_t alpha_index = (channel == 2) ? 1 : 3;
        if (!has_alpha) {
            const size_t row_bytes = copy_width * channel;
            for (size_t y = 0; y < copy_height; ++y) {
                auto *dst_row = data + ((y + yoffset) * width + xoffset) * channel;
                const auto *src_row = src.data + (y * src.width) * src.channel;
                std::memcpy(dst_row, src_row, row_bytes);
            }
            return true;
        }

        for (size_t y = 0; y < copy_height; ++y) {
            auto *dst_row = data + ((y + yoffset) * width + xoffset) * channel;
            const auto *src_row = src.data + (y * src.width) * src.channel;
            for (size_t x = 0; x < copy_width; ++x) {
                auto *dst_px = dst_row + x * channel;
                const auto *src_px = src_row + x * channel;

                const double sa = static_cast<double>(src_px[alpha_index]) / 255.0;
                const double da = static_cast<double>(dst_px[alpha_index]) / 255.0;
                const double out_a = sa + da * (1.0 - sa);

                if (out_a <= 0.0) {
                    for (size_t c = 0; c < channel; ++c) dst_px[c] = 0;
                    continue;
                }

                if (channel == 2) {
                    const double sc = static_cast<double>(src_px[0]) / 255.0;
                    const double dc = static_cast<double>(dst_px[0]) / 255.0;
                    const double out_c = (sc * sa + dc * da * (1.0 - sa)) / out_a;
                    dst_px[0] = clamp_byte(out_c * 255.0);
                    dst_px[1] = clamp_byte(out_a * 255.0);
                } else {
                    for (size_t c = 0; c < channel; ++c) {
                        if (c == alpha_index) continue;
                        const double sc = static_cast<double>(src_px[c]) / 255.0;
                        const double dc = static_cast<double>(dst_px[c]) / 255.0;
                        const double out_c = (sc * sa + dc * da * (1.0 - sa)) / out_a;
                        dst_px[c] = clamp_byte(out_c * 255.0);
                    }
                    dst_px[alpha_index] = clamp_byte(out_a * 255.0);
                }
            }
        }
        return true;
    }

    StbiImage StbiImage::copy() const {
        StbiImage out{};
        if (!data || width == 0 || height == 0 || channel == 0) return out;
        if (width > (std::numeric_limits<size_t>::max)() / height) return out;
        const size_t pixels = width * height;
        if (channel > (std::numeric_limits<size_t>::max)() / pixels) return out;
        const size_t bytes = pixels * channel;

        auto *buf = static_cast<stbi_uc *>(malloc(bytes));
        if (!buf) return out;
        std::memcpy(buf, data, bytes);

        out = std::move(StbiImage(buf, width, height, channel));
        return out;
    }

    StbiImage StbiImage::resize(double m, ResizeType type) const {
        if (m <= 0.0) return {};
        const size_t new_w = std::max<size_t>(1, static_cast<size_t>(std::llround(static_cast<double>(width) * m)));
        const size_t new_h = std::max<size_t>(1, static_cast<size_t>(std::llround(static_cast<double>(height) * m)));
        return resize(new_w, new_h, type);
    }

    StbiImage StbiImage::resize(size_t dst_w, size_t dst_h, ResizeType type) const {
        switch (type) {
            case ResizeType::Nearest:
                return resize_nearest(dst_w, dst_h);
            case ResizeType::Linear:
                return resize_linear(dst_w, dst_h);
            case ResizeType::Lanczos:
                return resize_lanczos(dst_w, dst_h);
        }
        return {};
    }

    StbiImage StbiImage::resize_nearest(size_t dst_w, size_t dst_h) const {
        StbiImage out{};
        if (!data || width == 0 || height == 0 || channel == 0) return out;
        if (dst_w == 0 || dst_h == 0) return out;
        if (dst_w == width && dst_h == height) return copy();

        if (dst_w > (std::numeric_limits<size_t>::max)() / dst_h) return out;
        const size_t pixels = dst_w * dst_h;
        if (channel > (std::numeric_limits<size_t>::max)() / pixels) return out;
        const size_t bytes = pixels * channel;

        auto *buf = static_cast<stbi_uc *>(malloc(bytes));
        if (!buf) return out;
        out = StbiImage(buf, dst_w, dst_h, channel);

        const double scale_x = static_cast<double>(width) / static_cast<double>(dst_w);
        const double scale_y = static_cast<double>(height) / static_cast<double>(dst_h);
        for (size_t y = 0; y < dst_h; ++y) {
            const size_t sy = std::min(height - 1, static_cast<size_t>(y * scale_y));
            for (size_t x = 0; x < dst_w; ++x) {
                const size_t sx = std::min(width - 1, static_cast<size_t>(x * scale_x));
                const auto *src_px = data + (sy * width + sx) * channel;
                auto *dst_px = buf + (y * dst_w + x) * channel;
                std::memcpy(dst_px, src_px, channel);
            }
        }
        return out;
    }

    StbiImage StbiImage::resize_linear(size_t dst_w, size_t dst_h) const {
        StbiImage out{};
        if (!data || width == 0 || height == 0 || channel == 0) return out;
        if (dst_w == 0 || dst_h == 0) return out;
        if (dst_w == width && dst_h == height) return copy();

        if (dst_w > (std::numeric_limits<size_t>::max)() / dst_h) return out;
        const size_t pixels = dst_w * dst_h;
        if (channel > (std::numeric_limits<size_t>::max)() / pixels) return out;
        const size_t bytes = pixels * channel;

        auto *buf = static_cast<stbi_uc *>(malloc(bytes));
        if (!buf) return out;
        out = StbiImage(buf, dst_w, dst_h, channel);

        const bool has_alpha = (channel == 2 || channel == 4);
        const size_t alpha_index = (channel == 2) ? 1 : 3;

        const double scale_x = static_cast<double>(width) / static_cast<double>(dst_w);
        const double scale_y = static_cast<double>(height) / static_cast<double>(dst_h);

        std::vector<double> sum_c(channel);
        for (size_t y = 0; y < dst_h; ++y) {
            const double src_y = (static_cast<double>(y) + 0.5) * scale_y - 0.5;
            const int y0 = static_cast<int>(std::floor(src_y));
            const int y1 = y0 + 1;
            const double fy = src_y - static_cast<double>(y0);
            for (size_t x = 0; x < dst_w; ++x) {
                const double src_x = (static_cast<double>(x) + 0.5) * scale_x - 0.5;
                const int x0 = static_cast<int>(std::floor(src_x));
                const int x1 = x0 + 1;
                const double fx = src_x - static_cast<double>(x0);

                std::fill(sum_c.begin(), sum_c.end(), 0.0);
                double sum_w = 0.0;
                double sum_alpha = 0.0;

                const double w00 = (1.0 - fx) * (1.0 - fy);
                const double w10 = fx * (1.0 - fy);
                const double w01 = (1.0 - fx) * fy;
                const double w11 = fx * fy;

                const int sx0 = std::clamp(x0, 0, static_cast<int>(width) - 1);
                const int sx1 = std::clamp(x1, 0, static_cast<int>(width) - 1);
                const int sy0 = std::clamp(y0, 0, static_cast<int>(height) - 1);
                const int sy1 = std::clamp(y1, 0, static_cast<int>(height) - 1);

                const auto *p00 = data + (static_cast<size_t>(sy0) * width + static_cast<size_t>(sx0)) * channel;
                const auto *p10 = data + (static_cast<size_t>(sy0) * width + static_cast<size_t>(sx1)) * channel;
                const auto *p01 = data + (static_cast<size_t>(sy1) * width + static_cast<size_t>(sx0)) * channel;
                const auto *p11 = data + (static_cast<size_t>(sy1) * width + static_cast<size_t>(sx1)) * channel;

                accumulate_sample(p00, channel, has_alpha, alpha_index, w00, sum_w, sum_alpha, sum_c);
                accumulate_sample(p10, channel, has_alpha, alpha_index, w10, sum_w, sum_alpha, sum_c);
                accumulate_sample(p01, channel, has_alpha, alpha_index, w01, sum_w, sum_alpha, sum_c);
                accumulate_sample(p11, channel, has_alpha, alpha_index, w11, sum_w, sum_alpha, sum_c);

                auto *dst_px = buf + (y * dst_w + x) * channel;
                write_out(dst_px, channel, has_alpha, alpha_index, sum_w, sum_alpha, sum_c);
            }
        }
        return out;
    }

    StbiImage StbiImage::resize_lanczos(size_t dst_w, size_t dst_h) const {
        StbiImage out{};
        if (!data || width == 0 || height == 0 || channel == 0) return out;
        if (dst_w == 0 || dst_h == 0) return out;
        if (dst_w == width && dst_h == height) return copy();

        if (dst_w > (std::numeric_limits<size_t>::max)() / dst_h) return out;
        const size_t pixels = dst_w * dst_h;
        if (channel > (std::numeric_limits<size_t>::max)() / pixels) return out;
        const size_t bytes = pixels * channel;

        auto *buf = static_cast<stbi_uc *>(malloc(bytes));
        if (!buf) return out;
        out = StbiImage(buf, dst_w, dst_h, channel);

        const bool has_alpha = (channel == 2 || channel == 4);
        const size_t alpha_index = (channel == 2) ? 1 : 3;

        const double scale_x = static_cast<double>(width) / static_cast<double>(dst_w);
        const double scale_y = static_cast<double>(height) / static_cast<double>(dst_h);

        const int lanczos_a = 3;

        std::vector<double> sum_c(channel);
        for (size_t y = 0; y < dst_h; ++y) {
            const double src_y = (static_cast<double>(y) + 0.5) * scale_y - 0.5;
            const int y0 = static_cast<int>(std::floor(src_y));
            for (size_t x = 0; x < dst_w; ++x) {
                const double src_x = (static_cast<double>(x) + 0.5) * scale_x - 0.5;
                const int x0 = static_cast<int>(std::floor(src_x));

                std::fill(sum_c.begin(), sum_c.end(), 0.0);
                double sum_w = 0.0;
                double sum_alpha = 0.0;

                const int ix0 = x0 - lanczos_a + 1;
                const int ix1 = x0 + lanczos_a;
                const int iy0 = y0 - lanczos_a + 1;
                const int iy1 = y0 + lanczos_a;

                for (int iy = iy0; iy <= iy1; ++iy) {
                    if (iy < 0 || iy >= static_cast<int>(height)) continue;
                    const double wy = lanczos(src_y - static_cast<double>(iy), lanczos_a);
                    if (wy == 0.0) continue;
                    for (int ix = ix0; ix <= ix1; ++ix) {
                        if (ix < 0 || ix >= static_cast<int>(width)) continue;
                        const double wx = lanczos(src_x - static_cast<double>(ix), lanczos_a);
                        const double w = wx * wy;
                        if (w == 0.0) continue;
                        const auto *p = data + (static_cast<size_t>(iy) * width + static_cast<size_t>(ix)) * channel;
                        accumulate_sample(p, channel, has_alpha, alpha_index, w, sum_w, sum_alpha, sum_c);
                    }
                }

                auto *dst_px = buf + (y * dst_w + x) * channel;
                write_out(dst_px, channel, has_alpha, alpha_index, sum_w, sum_alpha, sum_c);
            }
        }
        return out;
    }
}
