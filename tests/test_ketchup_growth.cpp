#include "../tools/ketchup_growth_fixture.h"
#include "ketchup_resource_fixture.h"

#include <iostream>
#include <set>

using namespace Ketchup;
using namespace Ketchup::GrowthFixture;
using namespace KetchupTests;

static void Require(bool condition, const char *message)
{
    if (!condition) throw std::runtime_error(message);
}

template<class Function> static void Reject(Function function)
{
    try { function(); }
    catch (const std::invalid_argument &) { return; }
    throw std::runtime_error("Invalid growth fixture accepted");
}

static std::vector<unsigned char> Pixels(std::span<const unsigned char> bytes, size_t &palette)
{
    std::vector<unsigned char> output;
    palette = 128;
    while (output.size() < 160 * 164)
    {
        const auto code = bytes[palette++];
        const size_t count = code > 0xC0 ? code - 0xC0 : 1;
        const auto value = code > 0xC0 ? bytes[palette++] : code;
        Require(count <= 160 * 164 - output.size(), "Output PCX run overflowed");
        output.insert(output.end(), count, value);
    }
    Require(bytes[palette] == 12 && palette + 769 <= bytes.size(), "Output palette was lost");
    return output;
}

static void TestGrowth()
{
    const auto original = Fixture();
    const auto grown = Build(original);
    Require(grown.size() >= original.size() + PayloadSize && grown.size() % PayloadSize == 0
        && Read(grown, 2, 2) == grown.size() / PayloadSize, "Stage growth/header threshold failed");
    auto header = std::vector<unsigned char>(grown.begin(), grown.begin() + PayloadSize);
    Put(header, 2, Read(original, 2, 2), 2);
    Put(header, 16, Read(original, 16));
    Require(std::equal(header.begin(), header.end(), original.begin()), "Unowned stage metadata changed");
    size_t oldAt = PayloadSize, newAt = PayloadSize;
    for (const auto i : {0u, 1u, 6u, 7u, 8u})
    {
        const size_t oldSize = Read(original, 4 + i * 8 + 4), newSize = Read(grown, 4 + i * 8 + 4);
        if (i != 1)
            Require(oldSize == newSize && std::equal(original.begin() + oldAt,
                original.begin() + oldAt + Padded(oldSize), grown.begin() + newAt),
                "Unrelated resource or alignment padding changed");
        oldAt += Padded(oldSize);
        newAt += Padded(newSize);
    }
    Require(oldAt == original.size() && newAt == grown.size(), "Repacked stage blocks do not close");
    const auto oldDar = std::span(original).subspan(2 * PayloadSize, Read(original, 16));
    const auto newDar = std::span(grown).subspan(2 * PayloadSize, Read(grown, 16));
    Require(std::equal(oldDar.begin(), oldDar.begin() + 16, newDar.begin()), "Leading DAR entry changed");
    Require(std::equal(oldDar.end() - 12, oldDar.end(), newDar.end() - 12), "Trailing DAR entry changed");
    const auto oldPcx = oldDar.subspan(20, Read(oldDar, 16));
    const auto newPcx = newDar.subspan(20, Read(newDar, 16));
    Require(newPcx.size() > oldPcx.size() && newPcx.size() % 4 == 0, "PCX growth/alignment failed");
    Require(std::equal(oldPcx.begin(), oldPcx.begin() + 128, newPcx.begin()), "PCX placement/header changed");
    size_t oldPalette, newPalette;
    const auto oldPixels = Pixels(oldPcx, oldPalette), newPixels = Pixels(newPcx, newPalette);
    Require(std::equal(oldPcx.begin() + oldPalette, oldPcx.begin() + oldPalette + 769,
        newPcx.begin() + newPalette), "Palette changed");
    std::set<unsigned char> pattern;
    for (size_t y = 0; y < 164; ++y)
        for (size_t x = 0; x < 160; ++x)
        {
            if (x < 8 || x >= 152 || y < 80 || y >= 156)
                Require(newPixels[y * 160 + x] == oldPixels[y * 160 + x], "Pixels outside the test panel changed");
            if (x > 8 && x < 151 && y >= 100 && y < 155) pattern.insert(newPixels[y * 160 + x]);
        }
    Require(newPixels[84 * 160 + 38] == 255 && newPixels[80 * 160 + 8] == 255
        && pattern.size() == 16, "Visible K2 GROW marker/calibration raster missing");
    Require(newPcx.size() - newPalette - 769 <= 3, "Unused trailing resource data added");
    Require(Build(original) == grown, "Growth fixture is nondeterministic");
    Reject([&] { Build(grown); });
}

static void TestRejections()
{
    auto stage = Fixture();
    stage.pop_back();
    Reject([&] { Build(stage); });
    stage = Fixture();
    stage[6] = 'x';
    Reject([&] { Build(stage); });
    stage = Fixture();
    stage[2 * PayloadSize + Read(stage, 16)] = 1;
    Reject([&] { Build(stage); });
    stage = Fixture();
    Put(stage, 4 + 3 * 8 + 4, 33);
    Reject([&] { Build(stage); });
    stage = Fixture();
    Put(stage, 4 + 4 * 8 + 4, 3);
    Reject([&] { Build(stage); });
    auto pcx = Cover();
    pcx[65] = 4;
    Reject([&] { GrowCover(pcx); });
    pcx = Cover();
    pcx.resize(129);
    Reject([&] { GrowCover(pcx); });
    pcx = Cover();
    pcx[pcx.size() - 1] = 1;
    Reject([&] { GrowCover(pcx); });
    pcx = Cover();
    pcx.insert(pcx.begin() + 128, {0xFF, 32});
    Reject([&] { GrowCover(pcx); });
    pcx = Cover();
    size_t palette;
    Pixels(pcx, palette);
    std::fill(pcx.begin() + palette + 1, pcx.begin() + palette + 769, static_cast<unsigned char>(0));
    Reject([&] { GrowCover(pcx); });
    std::vector<unsigned char> dar;
    Append(dar, 0xE625, Cover());
    Append(dar, 0xE625, Cover());
    Reject([&] { GrowDar(dar); });
    dar.resize(8);
    Put(dar, 4, 3);
    Reject([&] { GrowDar(dar); });
    Put(dar, 4, 4);
    Reject([&] { GrowDar(dar); });
    dar.clear();
    Append(dar, 0x1234, Cover());
    Reject([&] { GrowDar(dar); });
}

int main()
{
    try
    {
        TestGrowth();
        TestRejections();
        std::cout << "Ketchup G02 visible texture growth, resource preservation and rejection tests passed\n";
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
