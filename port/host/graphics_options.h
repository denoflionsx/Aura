#pragma once

#include "host/settings.h"
#include "include/pc_desktop.h"
#include "include/pc_loc.h"

#include <string>
#include <vector>

namespace host::settings {

struct GraphicsRow {
    enum Type { Choice, Toggle, Scale, Offset, Percent, Link, Shadows, Aspect, Preset };
    using Condition = const char* (*)(const RenderSettings&);

    PC_LocText Label;
    Type Kind;
    int (*Read)(const RenderSettings&);
    void (*Write)(RenderSettings&, int);
    std::vector<PC_LocText> Names;
    PC_LocText Hint {};
    int Min = 0, Max = 0, Step = 1;
    Condition Disabled = nullptr;

    const char* Blocked(const RenderSettings& settings) const
    {
        return Disabled ? Disabled(settings) : nullptr;
    }

    const char* Help(const RenderSettings& settings) const
    {
        return Kind == Aspect && settings.aspect_mode == AspectMode::FreeAspect ? TRG("options.fill_the_window", "Fill the window") : PC_LocGameText(Hint);
    }

    std::string Text(const RenderSettings& settings) const;
    int Next(int value, int direction) const;
};

int Graphics_Count(int page);
const GraphicsRow& Graphics_Option(int page, int index, const RenderSettings& settings);

} // namespace host::settings
