#pragma once

#include <algorithm>
#include <array>
#include <string_view>

namespace MGS1Official
{
    enum class Group
    {
        ControllerIcons,
        StorageText,
        DiscPromptText,
        Achievements,
        CutsceneEffects,
        BitmapWidths,
        ControllerFontIcons,
        Count
    };
    inline constexpr std::array<std::string_view, 7> Keys { "ControllerIcons", "StorageText", "DiscPromptText",
        "Achievements", "CutsceneEffects", "BitmapWidths", "ControllerFontIcons" };
    struct Settings
    {
        std::array<bool, Keys.size()> enabled { true, true, true, true, true, true, true };
        bool AllEnabled() const
        {
            return std::all_of(enabled.begin(), enabled.end(), [](bool value) { return value; });
        }
    };

    template<class ReadValue>
    void ReadSettings(Settings & settings, ReadValue read)
    {
        for (size_t i = 0; i < Keys.size(); ++i) {
            read(Keys[i], settings.enabled[i]);
        }
    }
} // namespace MGS1Official
