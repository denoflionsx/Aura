#pragma once

#include "host/settings.h"
#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#include <string>
#include <vector>

namespace host::settings {

struct GraphicsRow {
    enum Type { Choice, Toggle, Scale, Offset, Percent, RenderScale, Link, Shadows, Aspect, Preset };
    using Condition = const char* (*)(const RenderSettings&);
    using ChoiceTest = bool (*)(const RenderSettings&, int);

    PC_LocText Label;
    Type Kind;
    int (*Read)(const RenderSettings&);
    void (*Write)(RenderSettings&, int);
    std::vector<PC_LocText> Names;
    PC_LocText Hint {};
    Condition Disabled = nullptr;
    ChoiceTest Available = nullptr;
    int Min = 0, Max = 0, Step = 1;
    int Opens = PC_DT_PAGE_LIGHTING; // (Link)

    const char* Blocked(const RenderSettings& settings) const
    {
        return Disabled ? Disabled(settings) : nullptr;
    }

    bool Allows(const RenderSettings& settings, int choice) const
    {
        return !Available || Available(settings, choice);
    }

    const char* Help(const RenderSettings& settings) const
    {
        return Kind == Aspect && settings.aspect_mode == AspectMode::FreeAspect ? TRG("options.fill_the_window", "Fill the window") : PC_LocGameText(Hint);
    }

    std::string Text(const RenderSettings& settings) const;
    int Next(const RenderSettings& settings, int value, int direction) const;
};

int Graphics_Count(int page);
const GraphicsRow& Graphics_Option(int page, int index, const RenderSettings& settings);

} // namespace host::settings
