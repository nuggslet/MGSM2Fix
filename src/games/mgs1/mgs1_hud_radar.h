#pragma once

#include "mgs1_hud_common.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <span>

namespace MGS1HUDRadar
{
    enum class Part
    {
        None,
        Interior,
        Border
    };

    struct Tracker
    {
        bool Seen = false;
        bool StatusPanel = false;
        bool Transition = false;
        bool SweepSeen = false;
        unsigned Split = 0;
        unsigned SliceChange = 0;
        unsigned Restore = 0;
        unsigned Border = 0;
        unsigned Height = 256;

        void Reset() { *this = {}; }

        Part AcceptWord(uint32_t word, unsigned position, const uint32_t *fifo, uint32_t top, uint32_t bottom,
            uint32_t offset, int origin)
        {
            if (position >= 16) {
                Reset();
                return Part::None;
            }
            const auto command = (position ? fifo[0] : word) >> 24;
            unsigned length = 0;
            switch (command) {
                case 0x2E: length = 9; break;
                case 0x3A: length = 8; break;
                case 0x4E: length = 6; break;
                case 0x40:
                case 0x42:
                case 0x60:
                case 0x62: length = 3; break;
                case 0x66: length = 4; break;
                case 0x68: length = 2; break;
                case 0xE1:
                case 0xE2:
                case 0xE3:
                case 0xE4:
                case 0xE5:
                case 0xE6: length = 1; break;
                default: Reset(); return Part::None;
            }
            if (command == 0x4E && word == 0x55555555u && position + 1 != length) {
                Reset();
                return Part::None;
            }
            if (position + 1 != length) {
                return Part::None;
            }
            if (command == 0x2E || command == 0x4E) {
                bool valid = Seen && StatusPanel && !Transition;
                for (unsigned vertex = 0; vertex < 4; ++vertex) {
                    const auto coordinate = fifo[command == 0x2E ? 1 + vertex * 2 : 1 + vertex];
                    const auto x = static_cast<int16_t>(coordinate & 0xFFFF);
                    const auto y = static_cast<int16_t>(coordinate >> 16);
                    valid = valid && x >= -34 && x <= 37 && y >= -26 && y <= 25;
                }
                if (!valid || (command == 0x4E && word != 0x55555555u)) {
                    Reset();
                    return Part::None;
                }
            }
            std::array<uint32_t, 3> packet {};
            std::copy_n(fifo, std::min(position, 3u), packet.begin());
            if (position < packet.size()) {
                packet[position] = word;
            }
            return Accept(packet, top, bottom, offset, origin);
        }

        Part Accept(const std::array<uint32_t, 3> & packet, uint32_t top, uint32_t bottom, uint32_t offset, int origin)
        {
            const auto command = packet[0] >> 24;
            const auto normalTop = 235u + origin + (16u << 10);
            const auto normalBottom = 303u + origin + (67u << 10);
            const auto normalOffset = 269u + origin + (42u << 11);
            const unsigned left = (top & 0x3FF) - origin;
            const unsigned right = (bottom & 0x3FF) - origin;
            const bool radarOffset = (offset & 0x3FFFFF) == normalOffset;
            const bool radarArea = ((top >> 10) & 0x3FF) == 16 && ((bottom >> 10) & 0x3FF) == 67 && left >= 235
                && left <= 304 && right >= 234 && right <= 303 && left <= right + 1;
            const bool fullArea = (top & 0xFFFFF) == normalTop && (bottom & 0xFFFFF) == normalBottom;
            const bool interior = radarOffset && radarArea
                && ((!Transition && fullArea)
                    || (Transition
                        && ((SliceChange == 0 && left == 235 && right + 1 == Split)
                            || (SliceChange >= 2 && left == Split && right == 303)))
                    || (!Seen && left == 235 && right < 303));
            if (Seen && SweepSeen && radarOffset && Restore == 0) {
                if (SliceChange == 0 && packet[0] == 0xE3000000u + origin + Split + (16u << 10)) {
                    Transition = true;
                    SliceChange = 1;
                    return Part::None;
                }
                if (SliceChange == 1 && (top & 0xFFFFF) == origin + Split + (16u << 10)
                    && packet[0] == 0xE4000000u + origin + 303 + (67u << 10)) {
                    SliceChange = 2;
                    return Part::None;
                }
            }
            if (interior
                && (command == 0x2E || command == 0x3A || command == 0x40 || command == 0x42 || command == 0x4E
                    || command == 0x62 || command == 0x66 || command == 0x68)) {
                constexpr std::array<uint32_t, 3> background { 0x62181800u, 0xFFE6FFDEu, 0x00340045u };
                constexpr std::array<uint32_t, 3> alertBackground { 0x620000DEu, 0xFFE6FFDEu, 0x00340045u };
                constexpr std::array<uint32_t, 3> evasionBackground { 0x62006E6Eu, 0xFFE6FFDEu, 0x00340045u };
                constexpr std::array<uint32_t, 3> jammingBackground { 0x6248A000u, 0xFFE6FFDEu, 0x00340045u };
                if (!Seen) {
                    if (packet != background && packet != alertBackground && packet != evasionBackground
                        && packet != jammingBackground) {
                        Reset();
                        return Part::None;
                    }
                    StatusPanel = packet != background;
                    if (!fullArea) {
                        if (StatusPanel) {
                            Reset();
                            return Part::None;
                        }
                        Transition = true;
                        Split = right + 1;
                    }
                }
                if (Transition && SliceChange == 2) {
                    if (packet != background) {
                        Reset();
                        return Part::None;
                    }
                    StatusPanel = true;
                    SliceChange = 3;
                }
                if (Transition && !StatusPanel && command == 0x3A) {
                    const unsigned sweepPosition =
                        0xFFE60000u | static_cast<uint16_t>(static_cast<int>(Split) - 269 - 24);
                    if (packet[0] == 0x3A000000u && packet[1] == sweepPosition && packet[2] == 0x0048A000u) {
                        if (SweepSeen) {
                            Reset();
                            return Part::None;
                        }
                        SweepSeen = true;
                    }
                }
                if (!Transition && !StatusPanel && command == 0x3A && packet[0] == 0x3A000000u
                    && packet[1] == 0xFFE6000Bu && packet[2] == 0x0048A000u) {
                    SweepSeen = true;
                    Split = 304;
                }
                if ((StatusPanel && command != 0x2E && command != 0x42 && command != 0x4E && command != 0x62
                        && command != 0x66)
                    || (!StatusPanel
                        && (command == 0x2E || command == 0x42 || command == 0x4E || command == 0x66
                            || (command == 0x62 && packet != background)))) {
                    Reset();
                    return Part::None;
                }
                Seen = true;
                Restore = Border = 0;
                return Part::Interior;
            }
            if (interior && (command == 0xE1 || command == 0xE2 || command == 0xE6)) {
                return Part::None;
            }

            if (Seen && Restore == 1 && command == 0xE4) {
                const unsigned height = MGS1HUDCommon::FramebufferHeight(packet[0], origin);
                if (height) {
                    Height = height;
                }
            }
            const std::array<uint32_t, 6> restore = { 0xE3000000u + origin,
                0xE4000000u + MGS1HUDCommon::FramebufferBottom(Height, origin), 0xE5000000u + origin, 0xE100021Fu,
                0xE2000000u, 0xE6000000u };
            if (Seen && (!Transition || (SweepSeen && SliceChange == 3)) && Restore < restore.size()
                && packet[0] == restore[Restore]) {
                ++Restore;
                return Part::None;
            }
            constexpr std::array<std::array<uint32_t, 3>, 4> borders = { { { 0x60000000u, 0x004400EAu, 0x00010046u },
                { 0x60000000u, 0x000F0130u, 0x00360001u }, { 0x60000000u, 0x000F00EAu, 0x00010046u },
                { 0x60000000u, 0x000F00EAu, 0x00350001u } } };
            if (Seen && Restore == restore.size() && Border < borders.size() && packet == borders[Border]
                && (top & 0xFFFFF) == static_cast<unsigned>(origin)
                && (bottom & 0xFFFFF) == MGS1HUDCommon::FramebufferBottom(Height, origin)
                && (offset & 0x3FFFFF) == static_cast<unsigned>(origin)) {
                if (++Border == borders.size()) {
                    Reset();
                }
                return Part::Border;
            }
            Reset();
            return Part::None;
        }
    };

    inline double MapX(double position, double scale)
    {
        return 320.0 + (position - 320.0) * scale;
    }

    inline int VertexX(int position, double scale, int offset = 0)
    {
        return static_cast<int>(std::lround((MapX(position / 16.0 + offset, scale) - offset) * 16.0));
    }

    inline std::array<int, 2> ClipX(int left, int width, double scale)
    {
        const auto begin = static_cast<int>(std::floor(MapX(left, scale)));
        if (!width) {
            return { begin, 0 };
        }
        const auto end = static_cast<int>(std::ceil(MapX(left + width, scale)));
        return { begin, end - begin };
    }

    struct Clip
    {
        unsigned Start;
        unsigned Left;
        unsigned Width;
    };

    template<typename Vertex>
    bool TransformGroup(Vertex *vertices, unsigned length, std::span<const MGS1HUDCommon::Range> ranges,
        uint32_t *commands, unsigned commandLength, std::span<const Clip> clips, double scale)
    {
        if (!vertices || !commands || ranges.empty() || clips.empty() || !std::isfinite(scale) || scale <= 0
            || scale > 1) {
            return false;
        }
        unsigned previousClipEnd = 0;
        for (const auto & clip : clips) {
            if (clip.Start < previousClipEnd || clip.Start > commandLength || commandLength - clip.Start < 5
                || clip.Left < 235 || clip.Left > 304 || clip.Width > 304 - clip.Left) {
                return false;
            }
            previousClipEnd = clip.Start + 5;
            const auto *record = commands + clip.Start;
            if (record[0] != 4 || record[1] != clip.Left || record[2] != 16 || record[3] != clip.Width
                || record[4] != 52) {
                return false;
            }
        }
        unsigned previousEnd = ranges.front().Start;
        for (const auto & range : ranges) {
            if (!range.Count || range.Start != previousEnd || range.Start > length
                || range.Count > length - range.Start) {
                return false;
            }
            previousEnd = range.Start + range.Count;
            for (unsigned index = range.Start; index < previousEnd; ++index) {
                const int mapped = VertexX(vertices[index].X, scale, range.Offset);
                if (mapped < std::numeric_limits<short>::min() || mapped > std::numeric_limits<short>::max()) {
                    return false;
                }
            }
        }
        for (const auto & range : ranges) {
            for (unsigned index = range.Start; index < range.Start + range.Count; ++index) {
                vertices[index].X = static_cast<short>(VertexX(vertices[index].X, scale, range.Offset));
            }
        }
        for (const auto & clip : clips) {
            const auto mapped = ClipX(clip.Left, clip.Width, scale);
            commands[clip.Start + 1] = mapped[0];
            commands[clip.Start + 3] = mapped[1];
        }
        return true;
    }

} // namespace MGS1HUDRadar