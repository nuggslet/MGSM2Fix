#include "ketchup_namco2_rom.h"
#include "ketchup_namco1_rom.h"

static void SetNamcoHeader(std::vector<unsigned char> &bytes, const Ketchup::Namco2::Profile &profile)
{
    const auto &profiles = Ketchup::Namco2::Profiles;
    const auto found = std::find_if(profiles.begin(), profiles.end(), [&](const auto &p) {
        return p.release == profile.release;
    });
    if (found == profiles.end()) throw std::invalid_argument("Unknown Namco fixture");
    constexpr std::array<std::array<unsigned char, 6>, 11> fields {{
        {1, 1, 0x00, 0x00, 0, 2},
        {1, 1, 0x00, 0x00, 0, 2},
        {2, 1, 0x01, 0x00, 0, 2},
        {2, 1, 0x01, 0x00, 0, 2},
        {8, 4, 0x40, 0x00, 0, 2},
        {8, 4, 0x41, 0x08, 0, 0},
        {8, 8, 0x40, 0x00, 0, 0},
        {8, 16, 0x30, 0x10, 0, 2},
        {8, 8, 0x81, 0x50, 0, 2},
        {8, 16, 0x40, 0x00, 0, 0},
        {8, 16, 0x42, 0x00, 0, 0}
    }};
    std::copy_n("NES\x1A", 4, bytes.begin());
    std::copy(fields[static_cast<size_t>(found - profiles.begin())].begin(),
        fields[static_cast<size_t>(found - profiles.begin())].end(), bytes.begin() + 4);
}

namespace TestedCollection = Ketchup::Namco2;
static void TestVolumeIsolation();
#define KETCHUP_CUSTOM_NES_HEADER SetNamcoHeader
#define KETCHUP_EXTRA_COLLECTION_CHECKS TestVolumeIsolation()
#include "ketchup_collection_checks.h"

static void TestVolumeIsolation()
{
    Ketchup::Packages::Inputs inputs;
    inputs.key = std::string(64, '5');
    Require(Ketchup::Namco1::CacheKey(inputs) != Ketchup::Namco2::CacheKey(inputs),
        "Namco volumes share a compiler/cache identity");
    // Both volumes name their mod folders Namcot\GAMExxx; only the source pins must differ.
    for (const auto &profile : Ketchup::Namco2::Profiles)
        Require(std::none_of(Ketchup::Namco1::Profiles.begin(), Ketchup::Namco1::Profiles.end(),
            [&](const auto &other) { return profile.sourceSha256 == other.sourceSha256; }),
            "Namco Vol.2 uses a Vol.1 source pin");
}
