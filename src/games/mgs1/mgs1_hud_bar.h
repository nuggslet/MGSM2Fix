#pragma once

#include "mgs1_hud_common.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace MGS1HUDBar
{
    using Part = MGS1HUDCommon::Part;

    enum class Kind
    {
        None,
        Life,
        Oxygen,
        Meryl,
        Mantis,
        Gunner,
        Baker,
        Ocelot,
        Ninja,
        Wolf,
        Hind,
        Raven,
        Rex,
        Liquid,
        Time,
        Ammo,
        AmmoReload,
        Unknown
    };

    struct Label
    {
        const char *Name;
        std::string_view Text;
    };

    inline constexpr std::array Labels { Label { "none", {} }, Label { "life", "LIFE" }, Label { "oxygen", "O2" },
        Label { "meryl", "MERYL" }, Label { "mantis", "MANTIS" }, Label { "gunner", "GUNNER" },
        Label { "baker", "BAKER" }, Label { "ocelot", "OCELOT" }, Label { "ninja", "NINJA" }, Label { "wolf", "WOLF" },
        Label { "hind", "HIND" }, Label { "raven", "RAVEN" }, Label { "mg_rex", "MG-REX" },
        Label { "liquid", "LIQUID" }, Label { "time", "TIME" }, Label { "ocelot_ammo", {} },
        Label { "ocelot_reload", {} }, Label { "status_bar", {} } };
    static_assert(Labels.size() == static_cast<size_t>(Kind::Unknown) + 1);

    struct Tracker
    {
        static constexpr unsigned MaxWidth = 320 - 16 - 1;
        unsigned Stage = 0;
        unsigned Width = 0;
        unsigned Fill = 0;
        unsigned FrameHeight = 7;
        int Y = 0;
        int Left = 16;
        int TextEdge = 0;
        unsigned TextSize = 0;
        std::array<char, 128> Text {};
        uint32_t TextColor = 0;
        bool DamageSeen = false;
        // Names describe completed captures; they do not select a rendering signature.
        Kind Identity = Kind::None;
        unsigned AmmoSpent = 0;
        bool AmmoSwitch = false;
        uint32_t AmmoTexture = 0;
        unsigned Height = 256;

        void Reset() { *this = {}; }

        const Label & Description() const { return Labels[static_cast<size_t>(Identity)]; }

        Kind TextIdentity() const
        {
            for (size_t index = 1; index < Labels.size(); ++index) {
                const auto text = Labels[index].Text;
                if (text.size() == TextSize && !text.empty() && std::equal(text.rbegin(), text.rend(), Text.begin())) {
                    return static_cast<Kind>(index);
                }
            }
            return Kind::Unknown;
        }

        bool IsAmmo() const { return Identity == Kind::Ammo || Identity == Kind::AmmoReload; }

        static bool AmmoSprite(const std::array<uint32_t, 8> & packet, unsigned index)
        {
            return index < 6 && packet[0] == 0x64808080u && packet[1] == MGS1HUDCommon::XY(178 - 6 * index, 28)
                && (packet[2] == 0x3B3EF1D8u || packet[2] == 0x3B3F12E4u || packet[2] == 0x3B3DF334u)
                && packet[3] == 0x000C0006u;
        }

        Part AcceptWord(uint32_t word, unsigned position, const uint32_t *fifo, uint32_t top, uint32_t bottom,
            uint32_t offset, int origin)
        {
            const unsigned height = MGS1HUDCommon::FramebufferHeight(bottom, origin);
            if (position >= 16 || (top & 0xFFFFF) != static_cast<unsigned>(origin) || !height
                || (Stage && Height != height) || (offset & 0x3FFFFF) != static_cast<unsigned>(origin)) {
                Reset();
                return Part::None;
            }
            Height = height;
            const unsigned command = (position ? fifo[0] : word) >> 24;
            const unsigned length = command == 0x38  ? 8
                : command == 0x64                    ? 4
                : command == 0x60 || command == 0x62 ? 3
                                                     : 1;
            if (position + 1 != length) {
                return Part::None;
            }
            std::array<uint32_t, 8> packet {};
            std::copy_n(fifo, position, packet.begin());
            packet[position] = word;
            return Accept(packet);
        }

        Part Accept(const std::array<uint32_t, 8> & packet, int left = 16, std::optional<int> y = std::nullopt)
        {
            if (!Stage) {
                if (left == 16 && !y && AmmoSprite(packet, 0)) {
                    const unsigned height = Height;
                    Reset();
                    Height = height;
                    Identity = packet[2] == 0x3B3DF334u ? Kind::AmmoReload : Kind::Ammo;
                    AmmoSpent = packet[2] == 0x3B3F12E4u ? 1 : 0;
                    AmmoTexture = AmmoSpent ? 0 : packet[2];
                    Stage = 1;
                    return Part::Primitive;
                }
                const int x = static_cast<int16_t>(packet[1]);
                const int top = static_cast<int16_t>(packet[1] >> 16);
                if (packet[0] != 0x60000000u || (packet[2] != 0x00060001u && packet[2] != 0x00070001u) || left < 1
                    || x <= left || x >= 320 || (y ? top != *y : top < -40 || top > 40 || top % 4 != 0)) {
                    return Part::None;
                }
                const unsigned height = Height;
                Reset();
                Height = height;
                Left = left;
                Width = x - left;
                FrameHeight = packet[2] >> 16;
                Y = top;
                Stage = 1;
                return Part::Primitive;
            }
            if (IsAmmo()) {
                if (packet[0] == 0xE100021Bu && AmmoSpent == Stage && !AmmoSwitch) {
                    AmmoSwitch = true;
                    return Part::None;
                }
                const bool spent = packet[2] == 0x3B3F12E4u;
                if (!AmmoSprite(packet, Stage)
                    || (spent ? AmmoSwitch || AmmoSpent != Stage
                              : (AmmoSpent && !AmmoSwitch) || (AmmoTexture && AmmoTexture != packet[2]))) {
                    Reset();
                    return Part::None;
                }
                AmmoSpent += spent;
                if (!spent) {
                    AmmoTexture = packet[2];
                    Identity = packet[2] == 0x3B3DF334u ? Kind::AmmoReload : Kind::Ammo;
                }
                if (++Stage == 6) {
                    const unsigned spentRounds = AmmoSpent;
                    const Kind identity = Identity;
                    Reset();
                    Identity = identity;
                    AmmoSpent = spentRounds;
                    return Part::Complete;
                }
                return Part::Primitive;
            }
            bool valid = false;
            const int frameBottom = Y + static_cast<int>(FrameHeight) - 1;
            switch (Stage) {
                case 1:
                    valid = packet[0] == 0x60000000u && packet[1] == MGS1HUDCommon::XY(Left, frameBottom)
                        && packet[2] == 0x00010000u + Width;
                    break;
                case 2:
                    valid = packet[0] == 0x60000000u && packet[1] == MGS1HUDCommon::XY(Left, Y)
                        && packet[2] == 0x00010000u + Width;
                    break;
                case 3:
                    valid = packet[0] == 0x60000000u && packet[1] == MGS1HUDCommon::XY(Left - 1, Y)
                        && packet[2] == (FrameHeight << 16) + 1;
                    break;
                case 4:
                    valid = packet[0] == 0x62181800u && packet[1] == MGS1HUDCommon::XY(Left, Y + 1)
                        && packet[2] == ((FrameHeight - 2) << 16) + Width;
                    break;
                case 5:
                {
                    const int right = static_cast<int16_t>(packet[3]);
                    Fill = right >= Left ? right - Left : Width + 2;
                    const uint32_t first = packet[0] & 0xFFFFFF;
                    const uint32_t last = packet[2] & 0xFFFFFF;
                    const unsigned r = last & 0xFF, g = (last >> 8) & 0xFF, b = last >> 16;
                    const unsigned lifeFill = (std::min)(Fill, 129u);
                    const uint32_t lifeColor = (16 + 15 * lifeFill / 128) | ((143 + 80 * lifeFill / 128) << 8)
                        | ((127 - 64 * lifeFill / 128) << 16);
                    const bool palette = (first == 0x7F8F10 && Fill <= 129 && last == lifeColor)
                        || (first == 0x5FBF1F && last == first)
                        || (first == 0xC03F1F && r == 31 && g >= 63 && g <= 127 && b >= 192)
                        || (first == 0x9F6F10 && r >= 16 && r <= 31 && g >= 111
                            && ((g <= 223 && b >= 127 && b <= 159) || (g <= 175 && b >= 159 && b <= 163)));
                    // max / 8 frames and (now + 7) / 8 fills can differ by one pixel.
                    valid = packet[0] >> 24 == 0x38 && Fill <= Width + 1 && palette
                        && packet[1] == MGS1HUDCommon::XY(Left, Y + 1) && packet[3] == MGS1HUDCommon::XY(right, Y + 1)
                        && packet[5] == MGS1HUDCommon::XY(Left, frameBottom)
                        && packet[7] == MGS1HUDCommon::XY(right, frameBottom) && (packet[4] & 0xFFFFFF) == first
                        && (packet[6] & 0xFFFFFF) == last;
                    break;
                }
                case 6:
                    if (packet[0] == 0x600000C8u) {
                        const int left = static_cast<int16_t>(packet[1]);
                        const unsigned width = packet[2] & 0xFFFF;
                        valid = !DamageSeen && left >= Left && left <= Left + static_cast<int>(Fill)
                            && left + 1 >= Left + static_cast<int>(Fill) && left + width <= Left + Width
                            && packet[1] == MGS1HUDCommon::XY(left, Y + 1) && (packet[2] >> 16) == FrameHeight - 2;
                        if (valid) {
                            DamageSeen = true;
                            return Part::Primitive;
                        }
                    } else {
                        const unsigned width = packet[2] & 0xFFFF;
                        valid = packet[0] == 0x62000000u && packet[1] == MGS1HUDCommon::XY(Left + 3, Y + 3)
                            && packet[2] >> 16 == 7 && width >= 5 && static_cast<int>(width) <= 317 - Left;
                        TextEdge = Left + static_cast<int>(width) + 2;
                    }
                    break;
                default:
                {
                    const auto glyph = MGS1HUDCommon::MenuGlyph(packet[2]);
                    const int x = static_cast<int16_t>(packet[1]);
                    const int space = TextEdge - x - glyph.Advance;
                    if (!TextSize) {
                        TextColor = packet[0];
                    }
                    valid = glyph.Character && (TextColor == 0x64FFFFFFu || TextColor == 0x643030FFu)
                        && packet[0] == TextColor && packet[1] == MGS1HUDCommon::XY(x, Y + 4)
                        && x - glyph.Padding >= Left + 4 && x + 6 <= 320 && packet[3] == 0x00050006u
                        && (TextSize || space == 0) && MGS1HUDCommon::FontSpace(space)
                        && TextSize + (space ? 2u : 1u) <= Text.size();
                    if (valid) {
                        if (space) {
                            Text[TextSize++] = ' ';
                        }
                        Text[TextSize++] = glyph.Character;
                        TextEdge = x - glyph.Padding;
                        if (TextEdge == Left + 4) {
                            const Kind identity = TextIdentity();
                            Reset();
                            Identity = identity;
                            return Part::Complete;
                        }
                    }
                    break;
                }
            }
            if (!valid) {
                Reset();
                return Part::None;
            }
            ++Stage;
            return Part::Primitive;
        }

        template<class Vertex>
        static bool TransformGroup(Vertex *vertices, unsigned length, std::span<const MGS1HUDCommon::Range> ranges,
            double scale, int anchor = 0)
        {
            if (!vertices || ranges.empty() || !std::isfinite(scale) || scale <= 0 || scale > 1 || anchor < 0
                || anchor > 320) {
                return false;
            }
            unsigned end = ranges.front().Start;
            for (const auto & range : ranges) {
                if (!range.Count || range.Start != end || range.Start > length || range.Count > length - range.Start
                    || range.Offset != 0) {
                    return false;
                }
                for (unsigned index = range.Start; index < range.Start + range.Count; ++index) {
                    const auto mapped = std::lround(anchor * 16 + (vertices[index].X - anchor * 16) * scale);
                    if (mapped < std::numeric_limits<short>::min() || mapped > std::numeric_limits<short>::max()) {
                        return false;
                    }
                }
                end += range.Count;
            }
            for (const auto & range : ranges) {
                for (unsigned index = range.Start; index < range.Start + range.Count; ++index) {
                    vertices[index].X =
                        static_cast<short>(std::lround(anchor * 16 + (vertices[index].X - anchor * 16) * scale));
                }
            }
            return true;
        }
    };
} // namespace MGS1HUDBar
