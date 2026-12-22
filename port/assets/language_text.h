#pragma once

#include "assets/iso.h"

#include <array>
#include <map>

namespace assets {

std::string Decode_Language_Text(const std::string& raw, const std::string& language);
std::map<std::string, std::string> Extract_Language_Text(const std::string& region, std::array<IsoImage, 4>& discs);

} // namespace assets
