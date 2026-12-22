#include "pc_credits.h"
#include "assets/ccs.h"
#include "assets/json.h"
#include "source/srdata.h"
#include "source/srdata4.h"
#include <deque>
#include <stdexcept>
#include <string>
#include <vector>

struct PcCredits::Data {
    std::deque<std::string> labels;
    std::deque<std::vector<ccSRData>> rows;
    std::vector<ccSRDataGrp> pages[3];
    std::vector<StfRoll4Text> scroll[2];
};

static void Require(bool valid)
{
    if (!valid) {
        throw std::runtime_error("Invalid credits");
    }
}

void PcCredits::Load(const assets::Json& credits)
{
    Require(credits.is_object());
    auto loaded = std::make_shared<Data>();
    auto label = [&](const assets::Json& text) {
        std::string& value = loaded->labels.emplace_back();
        Require(text.is_string() && assets::encode_game_text(text.str(), &value));
        return value.c_str();
    };
    for (const auto& [key, entries] : credits.members()) {
        Require(entries.is_array() && entries.size());
        if (key == "4" || key == "end") {
            auto& roll = loaded->scroll[key == "end"];
            for (const auto& row : entries.items()) {
                Require(row.is_array() && row.size() == 2 && row[0].is_number());
                roll.push_back({ static_cast<float>(row[0].as_double()), 0.0f, label(row[1]) });
            }
            roll.push_back({ -1.0f, -1.0f, nullptr });
            continue;
        }
        Require(key == "1" || key == "2" || key == "3");
        auto& pages = loaded->pages[key[0] - '1'];
        for (const auto& page : entries.items()) {
            Require(page.is_array() && page.size() == 2 && page[0].is_string() && page[1].is_array());
            const auto& background = page[0].str();
            Require(background.compare(0, 4, "TEX_") == 0 && background.size() < 32 && background.find('\0') == std::string::npos);
            auto& rows = loaded->rows.emplace_back();
            for (const auto& row : page[1].items()) {
                Require(row.is_array() && row.size() == 3 && row[0].is_int() && row[1].is_int());
                const auto x = row[0].as_int();
                const auto y = row[1].as_int();
                Require(x >= -2 && x <= 41 && y >= -2 && y <= 18);
                rows.push_back({ static_cast<int>(x), static_cast<int>(y), label(row[2]) });
            }
            pages.push_back({ rows.empty() ? nullptr : rows.data(), rows.empty() ? 1 : static_cast<int>(rows.size()), label(page[0]) });
        }
        pages.push_back({});
    }
    data = std::move(loaded);
}

ccSRDataGrp* PcCredits::Pages(int volume) const
{
    if (!data || volume < 1 || volume > 3 || data->pages[volume - 1].empty()) {
        return nullptr;
    }
    return data->pages[volume - 1].data();
}

const StfRoll4Text* PcCredits::Roll(bool ending) const
{
    return data && !data->scroll[ending].empty() ? data->scroll[ending].data() : nullptr;
}
