#include "mgs1_font.h"
#include <iostream>

using namespace Ketchup;

static void Require(bool value, const char *message)
{
    if (!value) throw std::runtime_error(message);
}

int main()
{
    try
    {
        std::array<RawSector, 4> sectors {};
        constexpr uint64_t font = PayloadSize + 1800;
        const auto put = [&](uint64_t at, unsigned char value) {
            sectors.at(static_cast<size_t>(at / PayloadSize))[PayloadOffset + at % PayloadSize] = value;
        };
        const std::array<unsigned char, 8> header {0, 0, 1, 0x88, 0, 0, 9, 2};
        for (size_t i = 0; i < header.size(); ++i) put(font + i, header[i]);
        const auto raw = [](uint64_t cooked) { return cooked / PayloadSize * RawSectorSize + PayloadOffset + cooked % PayloadSize; };
        const RawSectorReader read = [&](uint32_t sector) { return sectors.at(sector); };
        for (char character : {'e', 'p'})
        {
            const auto target = font + 8 + static_cast<unsigned>(character - 32) * 4;
            const unsigned char before = character == 'p' ? 0x28 : 8;
            const unsigned char after = character == 'p' ? 0x27 : 7;
            put(target, before);
            const auto edit = MGS1Font::BitmapWidthEdit(raw(target), std::array{after}, read);
            Require(edit && edit->character == character && edit->before == 8 && edit->after == 7,
                "Original eight-pixel glyph repacked as seven pixels was not identified");
            Require(!MGS1Font::BitmapWidthEdit(raw(target), std::array{before}, read),
                "Identical bitmap metrics were filtered");
            Require(!MGS1Font::BitmapWidthEdit(raw(target), std::array<unsigned char, 2>{after, 0}, read),
                "Compound font or mod patch was mistaken for a width-only registration");
            Require(!MGS1Font::BitmapWidthEdit(raw(target + 1), std::array{after}, read),
                "Glyph bitmap offset edit was mistaken for a row-width edit");
            Require(!MGS1Font::BitmapWidthEdit(raw(target), std::array<unsigned char, 1>{static_cast<unsigned char>(before ^ 0x10)}, read),
                "Vertical positioning without a width change was filtered");
        }
        const auto end = font + 8 + 95 * 4;
        put(end, 8);
        Require(MGS1Font::BitmapWidthEdit(raw(end), std::array<unsigned char, 1>{7}, read).has_value(),
            "Last ASCII font descriptor was omitted");
        Require(!MGS1Font::BitmapWidthEdit(raw(end + 4), std::array<unsigned char, 1>{7}, read),
            "Glyph pixel data outside the descriptor table was filtered");
        Require(!MGS1Font::BitmapWidthEdit(0, std::array<unsigned char, 1>{7}, read),
            "Raw sector header was interpreted as font metadata");
        Require(!MGS1Font::BitmapWidthEdit(PayloadOffset + PayloadSize, std::array<unsigned char, 1>{7}, read),
            "Raw sector tail was interpreted as font metadata");
        put(font + 7, 1);
        Require(!MGS1Font::BitmapWidthEdit(raw(end), std::array<unsigned char, 1>{7}, read),
            "Unrecognized font layout was filtered");
        std::cout << "Bitmap-font width compatibility and source-boundary tests passed\n";
        return 0;
    }
    catch (const std::exception &error) { std::cerr << error.what() << '\n'; return 1; }
}
