#include "global.hpp"
#include <stdexcept>
#ifdef FRONTAGE_PORTABLE
#include <Windows.h>
#endif

namespace frontage {
namespace {
#ifdef FRONTAGE_PORTABLE
const std::filesystem::path& executable_directory() {
    static const auto path = [] {
        for (DWORD capacity = 512; capacity <= 32768; capacity *= 2) {
            std::wstring buffer(capacity, L'\0');
            const auto size = GetModuleFileNameW(nullptr, buffer.data(), capacity);
            if (size == 0) break;
            if (size < capacity) {
                buffer.resize(size);
                return std::filesystem::path(buffer).parent_path();
            }
        }
        throw std::runtime_error("Cannot locate the Frontage executable");
    }();
    return path;
}
#endif
const std::filesystem::path& shader_directory() {
#ifdef FRONTAGE_PORTABLE
    static const auto path = executable_directory() / "shaders";
#else
    static const auto path = utf8_path(FRONTAGE_SHADER_DIR);
#endif
    return path;
}
}
std::filesystem::path utf8_path(std::string_view value) {
    return std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(value.data()), value.size()));
}
const std::filesystem::path& resource_directory() {
#ifdef FRONTAGE_PORTABLE
    static const auto path = executable_directory() / "resource";
#else
    static const auto path = utf8_path(FRONTAGE_SOURCE_DIR) / "resource";
#endif
    return path;
}
std::filesystem::path asset_path(std::string_view relative) {
    const auto path = resource_directory() / utf8_path(relative);
    if (!std::filesystem::is_regular_file(path))
        throw std::runtime_error("Missing resource: " + path.string());
    return path;
}
std::filesystem::path shader_path(std::string_view relative) {
    return shader_directory() / utf8_path(relative);
}
std::filesystem::path screenshot_path() {
    return shader_directory().parent_path() / "screenshots/frontage.png";
}
}
