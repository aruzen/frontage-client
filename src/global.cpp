#include "global.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>
#ifdef _WIN32
#include <Windows.h>
#include <commdlg.h>
#else
#include <mach-o/dyld.h>
#include <vector>
#endif

namespace frontage {
const std::filesystem::path& executable_directory() {
    static const auto path = [] {
#ifdef _WIN32
        for (DWORD capacity = 512; capacity <= 32768; capacity *= 2) {
            std::wstring buffer(capacity, L'\0');
            const auto size = GetModuleFileNameW(nullptr, buffer.data(), capacity);
            if (size == 0) break;
            if (size < capacity) {
                buffer.resize(size);
                return std::filesystem::path(buffer).parent_path();
            }
        }
#else
        uint32_t capacity = 0;
        _NSGetExecutablePath(nullptr, &capacity);
        std::vector<char> buffer(capacity);
        if (_NSGetExecutablePath(buffer.data(), &capacity) == 0)
            return std::filesystem::canonical(buffer.data()).parent_path();
#endif
        throw std::runtime_error("Cannot locate the Frontage executable");
    }();
    return path;
}
namespace {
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
#ifdef _WIN32
namespace {
std::filesystem::path choose_file(bool save, const wchar_t* filter) {
    std::array<wchar_t, 32768> filename{};
    if (save) std::ranges::copy(L"frontage-replay.jsonl", filename.begin());
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = GetActiveWindow();
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = filename.data();
    dialog.nMaxFile = DWORD(filename.size());
    dialog.lpstrDefExt = L"jsonl";
    dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) return filename.data();
    if (CommDlgExtendedError() != 0) throw std::runtime_error("ファイル選択画面を開けませんでした");
    return {};
}
}
std::filesystem::path choose_replay_file(bool save) {
    return choose_file(save, L"Frontage リプレイ (*.jsonl)\0*.jsonl\0すべてのファイル (*.*)\0*.*\0");
}
std::filesystem::path choose_deck_file() {
    return choose_file(false, L"デッキまたはストーリーのリプレイ (*.json;*.jsonl)\0*.json;*.jsonl\0すべてのファイル (*.*)\0*.*\0");
}
#endif
}
