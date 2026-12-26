#pragma once

#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#include <string>
#include <utility>
#include <vector>

namespace host::aura {

struct Option {
    std::string Label, Value;
    int Kind = PC_DT_CHOICE;
    const char* Hint = nullptr;
    int Opens = -1;

    bool Editable() const
    {
        return Opens < 0 && Kind != PC_DT_DISABLED && Kind != PC_DT_INFO;
    }
};

// The game thread edits these pages through the host's event pump.
struct Page {
    int Id = -1, Edit = -1, Direction = 0;
    Option Expected;
    std::vector<Option> Rows;
    std::vector<std::string> Path;
    size_t Depth = 0;
    bool Busy = false, Hidden = false;
    bool Entered = false, Applied = false;

    bool Toggle(const char* label, bool& value, const char* blocked = nullptr, const char* hint = nullptr);
    void Link(int page, const char* blocked = nullptr);

    bool Submenu(const std::string& label, bool enabled = true, const std::string& value = {}, const char* hint = nullptr)
    {
        if (Depth == Path.size()) {
            Add({ label, value, enabled ? PC_DT_ACTION : PC_DT_DISABLED, hint ? hint : TRG("options.open_group", "View this group of settings."), enabled ? Id : -1 });
            return false;
        }
        if (!enabled || Path[Depth] != label) {
            return false;
        }
        ++Depth;
        return true;
    }

    bool Add(Option option)
    {
        if (Depth != Path.size()) {
            return false;
        }
        Rows.push_back(std::move(option));
        const auto& row = Rows.back();
        if (Edit != static_cast<int>(Rows.size()) - 1 || !row.Editable() || row.Kind != Expected.Kind || row.Label != Expected.Label || row.Value != Expected.Value) {
            return false;
        }
        Applied = true;
        return true;
    }
};

void Enable();
bool Active();
bool Needs_Frame();
void Pump(void (*fill)(Page& page));
void Controls(Page& page);
void Interface(Page& page);
void Mod_Hotkeys(Page& page);

} // namespace host::aura
