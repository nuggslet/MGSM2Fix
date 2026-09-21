#pragma once

#include "mgs1_hud_common.h"

namespace MGS1HUDSubtitle
{
    using Part = MGS1HUDCommon::Part;

    struct Tracker
    {
        unsigned Stage = 0;
        unsigned Height = 0;
        int X = 0;

        void Reset() { *this = {}; }

        Part AcceptWord(uint32_t word, unsigned position, const uint32_t *fifo, uint32_t top, uint32_t bottom,
            uint32_t offset, int origin)
        {
            const unsigned height = MGS1HUDCommon::FramebufferHeight(bottom, origin);
            if (!height || position >= 16 || (top & 0xFFFFF) != static_cast<unsigned>(origin)
                || (offset & 0x3FFFFF) != static_cast<unsigned>(origin) || (Stage && Height != height)) {
                Reset();
                return Part::None;
            }
            if (!position && word == 0xE100041Fu) {
                if (Stage) {
                    Reset();
                    return Part::None;
                }
                Reset();
                Stage = 1;
                Height = height;
                return Part::None;
            }
            if (!Stage) {
                return Part::None;
            }
            const unsigned command = (position ? fifo[0] : word) >> 24;
            if (command != 0x64 || position > 3) {
                Reset();
                return Part::None;
            }
            if (position != 3) {
                return Part::None;
            }
            const auto xy = MGS1HUDCommon::XY;
            if (Stage == 1) {
                X = static_cast<int16_t>(fifo[1]);
            }
            const int y = static_cast<int>(height) - 32;
            const uint32_t expectedXY = Stage == 1 ? xy(X, y - 1)
                : Stage == 2                       ? xy(X, y + 1)
                : Stage == 3                       ? xy(X + 1, y)
                : Stage == 4                       ? xy(X - 1, y)
                                                   : xy(X, y);
            if (X < 1 || X > 318 || fifo[0] != (Stage == 5 ? 0x64808080u : 0x64000000u) || fifo[1] != expectedXY
                || fifo[2] != 0x7FBC0000u || word != 0x00120100u) {
                Reset();
                return Part::None;
            }
            if (++Stage == 6) {
                Reset();
                return Part::Complete;
            }
            return Part::Primitive;
        }
    };
} // namespace MGS1HUDSubtitle
