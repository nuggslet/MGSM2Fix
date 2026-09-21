#pragma once

#include <cstdint>

namespace MGS1HUDCommon
{
    enum class Part
    {
        None,
        Primitive,
        Complete
    };

    struct Range
    {
        unsigned Start;
        unsigned Count;
        int Offset;
    };

    struct FontGlyph
    {
        char Character = 0;
        int Advance = 0;
        int Padding = 0;
    };

    inline FontGlyph MenuGlyph(uint32_t texture)
    {
        if (texture >> 16 != 0x7FFC) {
            return {};
        }
        const unsigned uv = texture & 0xFFFF;
        char character = 0;
        if (uv >= 0xED00 && uv <= 0xED96 && (uv - 0xED00) % 6 == 0) {
            character = static_cast<char>('A' + (uv - 0xED00) / 6);
        } else if (uv >= 0xE800 && uv <= 0xE836 && (uv - 0xE800) % 6 == 0) {
            character = static_cast<char>('0' + (uv - 0xE800) / 6);
        } else if (uv >= 0xE83C && uv <= 0xE87E && (uv - 0xE83C) % 6 == 0) {
            character = ".@:_!?+-/*{}"[(uv - 0xE83C) / 6];
        }
        if (!character) {
            return {};
        }
        const bool padded =
            character == 'I' || character == '.' || character == '@' || character == ':' || character == '!';
        return { character,
            padded || character == '{' || character == '}' ? 3
                : character == '_'                         ? 4
                                                           : 6,
            padded ? 1 : 0 };
    }

    inline bool FontSpace(int space)
    {
        return space == 0 || (space >= 4 && space % 2 == 0);
    }

    inline double HorizontalScale(unsigned mode, unsigned scaleX, unsigned scaleY)
    {
        if ((mode != 3 && mode != 7) || !scaleX || !scaleY) {
            return 0;
        }
        const double scale = mode == 7 ? .75 : static_cast<double>(scaleY) / scaleX;
        return scale > 0 && scale < 1 ? scale : 0;
    }

    inline unsigned FramebufferHeight(uint32_t bottom, int origin)
    {
        if (origin != 0 && origin != 320) {
            return 0;
        }
        const unsigned height = ((bottom >> 10) & 0x3FF) + 1;
        return (bottom & 0x3FF) == 319u + origin && (height == 224 || height == 240 || height == 256) ? height : 0;
    }

    inline uint32_t FramebufferBottom(unsigned height, int origin)
    {
        return 319u + origin + ((height - 1) << 10);
    }

    inline uint32_t XY(int x, int y)
    {
        return static_cast<uint16_t>(x) | (static_cast<uint32_t>(static_cast<uint16_t>(y)) << 16);
    }
} // namespace MGS1HUDCommon
