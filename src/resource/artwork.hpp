#pragma once
#include <string>
#include <string_view>

namespace frontage {
const std::string* artwork(std::string_view key);
std::string artwork_or(std::string_view key, std::string_view fallback);
}
