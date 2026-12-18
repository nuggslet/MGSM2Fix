#include "psx_resolution.h"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace PSXResolution;

namespace
{
    void Expect(Size actual, int width, int height, const std::string & what)
    {
        if (actual.Width != width || actual.Height != height) {
            throw std::runtime_error(what + ": got " + std::to_string(actual.Width) + "x" + std::to_string(actual.Height)
                                     + ", expected " + std::to_string(width) + "x" + std::to_string(height));
        }
    }

    void Expect(Ratio actual, int64_t num, int64_t den, const std::string & what)
    {
        if (actual.Num * den != num * actual.Den) {
            throw std::runtime_error(what + ": got " + std::to_string(actual.Num) + "/" + std::to_string(actual.Den));
        }
    }
}

int main()
{
    try {
        // Without widescreen the game's own sizing is unchanged.
        Expect(Fit(320, 240, 1920, {}, OriginalLimit), 2560, 1920, "4:3 max");
        Expect(Fit(320, 240, 2400, {}, OriginalLimit), 2730, 2048, "4:3 height limit");
        Expect(Fit(640, 240, 1920, {}, OriginalLimit), 3072, 1152, "4:3 width limit");
        Expect(Limit(0, {}), 3072, 2048, "4:3 allocation");

        // Widescreen widens the picture to the screen's shape.
        Expect(Stretch(true, 3, 4, 3), 4, 3, "16:9 auto");
        Expect(Stretch(true, 7, 0, 0), 4, 3, "16:9 fixed");
        Expect(Stretch(false, 3, 4, 3), 1, 1, "widescreen off");
        Expect(Stretch(true, 3, 3, 4), 1, 1, "screen narrower than 4:3");
        Expect(Stretch(true, 3, 0, 0), 1, 1, "screen unknown");

        const auto wide = Limit(0, { 4, 3 });
        Expect(wide, 4096, 2048, "16:9 allocation");
        Expect(Fit(320, 240, 1920, { 4, 3 }, wide), 3413, 1920, "16:9 max");
        Expect(Fit(320, 240, 1920, { 8, 3 }, wide), 4096, 1152, "32:9 shrinks to fit");

        // A larger internal height is honoured up to the cap.
        Expect(Limit(4320, {}), 6480, 4320, "taller allocation");
        Expect(Limit(20000, { 4, 3 }), 16384, 8192, "allocation cap");
        Expect(Fit(320, 240, 4320, {}, Limit(4320, {})), 5760, 4320, "taller picture");
    } catch (const std::exception & error) {
        std::cerr << "test_psx_resolution failed: " << error.what() << "\n";
        return 1;
    }

    std::cout << "test_psx_resolution passed\n";
    return 0;
}
