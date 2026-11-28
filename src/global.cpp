#include "global.hpp"
#include <stdexcept>

namespace frontage {
std::filesystem::path utf8_path(std::string_view value) {
    return std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(value.data()), value.size()));
}
std::filesystem::path asset_path(std::string_view relative) {
    const auto path = utf8_path(FRONTAGE_SOURCE_DIR) / "resource" / utf8_path(relative);
    if (!std::filesystem::is_regular_file(path))
        throw std::runtime_error("Missing resource: " + path.string());
    return path;
}
std::filesystem::path shader_path(std::string_view relative) {
    return utf8_path(FRONTAGE_SHADER_DIR) / relative;
}
}
