#include "ketchup_gradius_rom.h"

static void SetVSHeader(std::vector<unsigned char> &bytes, const Ketchup::Gradius::Profile &profile)
{
    if (profile.release != "VsGradius\\ARCADEVS") throw std::invalid_argument("Unknown VS Gradius fixture");
    constexpr std::array<unsigned char, 16> header {
        'N', 'E', 'S', 0x1A, 4, 8, 0xB1, 0x49, 0, 0, 0, 0, 0, 2, 0, 5
    };
    std::copy(header.begin(), header.end(), bytes.begin());
}

namespace TestedCollection = Ketchup::Gradius;
static void TestVSMetadata();
#define KETCHUP_CUSTOM_NES_HEADER SetVSHeader
#define KETCHUP_EXTRA_COLLECTION_CHECKS TestVSMetadata()
#include "ketchup_collection_checks.h"

static void TestVSMetadata()
{
    Fixture fixture(Ann::Profiles[0]);
    const auto grown = Grow(fixture.source, fixture.identity);
    Require(grown[4] == 8 && grown[5] == 8 && grown[7] == 0x49
        && grown[13] == 2 && grown[15] == 5, "VS Gradius growth lost its NES2/VS metadata");
    for (size_t at = 0; at < 16; ++at)
    {
        if (at == 4) continue;
        auto changed = grown;
        changed[at] ^= 1;
        const auto package = fixture.Package("changed-header", Bps(fixture.source, changed, Console::NES));
        Reject([&] { Ann::Compile(fixture.Inputs({package}), fixture.source, fixture.identity); });
    }
}
