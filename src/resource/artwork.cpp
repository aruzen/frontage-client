#include "artwork.hpp"
#include "../global.hpp"
#include <frontage_json.hpp>
#include <fstream>
#include <map>
#include <stdexcept>

namespace frontage {
const std::string* artwork(std::string_view key) {
    static const auto paths = [] {
        std::map<std::string, std::string, std::less<>> result;
        const auto resources = utf8_path(FRONTAGE_SOURCE_DIR) / "resource";
        const auto filename = resources / "image/generated/catalogue.json";
        if (!std::filesystem::is_regular_file(filename)) return result;
        std::ifstream stream(filename);
        const auto catalogue = nlohmann::json::parse(stream);
        if (catalogue.at("version") != 1 || !catalogue.at("assets").is_object())
            throw std::runtime_error("Unsupported artwork catalogue");
        for (const auto& [name, value] : catalogue.at("assets").items()) {
            const auto relative = value.get<std::string>();
            const auto path = utf8_path(relative);
            if (path.has_root_path()) throw std::runtime_error("Artwork paths must be relative to resources");
            for (const auto& part : path)
                if (part == "..") throw std::runtime_error("Artwork path leaves resource directory");
            if (!std::filesystem::is_regular_file(resources / path))
                throw std::runtime_error("Missing artwork: " + relative);
            result.emplace(name, relative);
        }
        return result;
    }();
    const auto found = paths.find(key);
    return found == paths.end() ? nullptr : &found->second;
}
std::string artwork_or(std::string_view key, std::string_view fallback) {
    if (const auto* path = artwork(key)) return *path;
    return std::string(fallback);
}
}
