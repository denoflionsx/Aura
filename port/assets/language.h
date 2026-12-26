#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

struct PcTextTable;
struct PcTextField;

namespace assets {

std::string language_text(std::string_view id, std::string_view table);
const std::string& language_disc(); // the region of the mounted game ("english", "pal", "japanese", "korean"), once prepared
bool language_prepare(const std::vector<std::string>& discs);
void language_start(const std::string& name, void (*refresh)());
struct LanguageOption {
    const std::string& id;
    const std::string& name;
    bool selected;
};

size_t language_count();
LanguageOption language_option(size_t index);
const std::string& language_name();
void language_request(const std::string& id);
void language_poll();
const std::string& language_step(int direction);
const std::string& language_pictures();

const std::vector<PcTextField>& text_fields(const std::string& type);
size_t text_type_size(const std::string& type);
void text_tables(const std::function<void(const std::string& unit, const PcTextTable&)>& visit);

} // namespace assets
