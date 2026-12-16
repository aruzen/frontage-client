#pragma once
#include <filesystem>
#include <string_view>

namespace frontage {
inline constexpr float CANVAS_WIDTH = 1280;
inline constexpr float CANVAS_HEIGHT = 800;
std::filesystem::path utf8_path(std::string_view value);
const std::filesystem::path& executable_directory();
const std::filesystem::path& resource_directory();
std::filesystem::path asset_path(std::string_view relative);
std::filesystem::path shader_path(std::string_view relative);
std::filesystem::path screenshot_path();
std::filesystem::path choose_replay_file(bool save);
std::filesystem::path choose_deck_file();
}
