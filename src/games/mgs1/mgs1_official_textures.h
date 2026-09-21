#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace MGS1OfficialTextures
{
    enum class Group
    {
        Text,
        MenuArtwork,
        ControllerPrompts,
        Count
    };

    inline constexpr std::array<std::string_view, 3> Keys {
        "Text", "MenuArtwork", "ControllerPrompts"
    };

    // The collection's eleven MGS1 texture tables contain 559 unique IDs.
    // Everything not in one of the two graphical exception sets is text:
    // labels, captions, credits, narrative cards and similar text artwork.
    inline constexpr size_t ObservedIds = 559;
    inline constexpr std::array<uint32_t, 9> MenuArtworkIds {
        0x26F0, // op_title
        0x3528, // op_back_l
        0x352E, // op_back_r
        0x36D3, // op_konami_l
        0x36D9, // op_konami_r
        0x3F37, // MG_SOLID
        0x4349, // op_kcej_l
        0x434F, // op_kcej_r
        0xC76A, // op_snake_cut
    };
    inline constexpr std::array<uint32_t, 3> ControllerPromptIds {
        0x177B, // goumon; confirm/cancel variant
        0xAB42, // op_p_start; controller-specific start prompt
        0xAC92, // bomb1_fl; direct controller glyph
    };

    inline Group Classify(uint32_t id)
    {
        if (std::binary_search(MenuArtworkIds.begin(), MenuArtworkIds.end(), id)) {
            return Group::MenuArtwork;
        }
        if (std::binary_search(ControllerPromptIds.begin(), ControllerPromptIds.end(), id)) {
            return Group::ControllerPrompts;
        }
        return Group::Text;
    }

    struct Settings
    {
        std::array<bool, Keys.size()> enabled { true, true, true };

        bool AllEnabled() const
        {
            return std::all_of(enabled.begin(), enabled.end(), [](bool value) { return value; });
        }
    };

    template<class ReadValue>
    void ReadSettings(Settings &settings, ReadValue read)
    {
        for (size_t i = 0; i < Keys.size(); ++i) {
            read(Keys[i], settings.enabled[i]);
        }
    }

    inline bool Enabled(const Settings &settings, uint32_t id)
    {
        return settings.enabled.at(static_cast<size_t>(Classify(id)));
    }
} // namespace MGS1OfficialTextures
