#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace assets {

void import_artwork(const std::string& base, const std::vector<std::string>& paths);
const std::string& select_artwork(const std::string& id, const std::vector<std::filesystem::path>& inherited, const std::vector<std::filesystem::path>& overrides);
const std::string& artwork_language();

} // namespace assets
