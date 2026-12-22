#pragma once

#include <filesystem>
#include <string>
#include <vector>

void PC_LocLoadLanguage(const std::string& id, const std::vector<std::filesystem::path>& paths);
const std::vector<unsigned char>& PC_LocFont();
