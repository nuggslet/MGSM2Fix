#include "ketchup_namco1_rom.h"

static void SetNamcoHeader(std::vector<unsigned char> &bytes, const Ketchup::Namco1::Profile &profile)
{
    const auto &profiles = Ketchup::Namco1::Profiles;
    const auto found = std::find_if(profiles.begin(), profiles.end(), [&](const auto &p) {
        return p.release == profile.release;
    });
    if (found == profiles.end()) throw std::invalid_argument("Unknown Namco fixture");
    constexpr std::array<std::array<unsigned char, 6>, 11> fields {{
        {1, 1, 0x00, 0x00, 0, 0},
        {1, 1, 0x00, 0x00, 0, 2},
        {2, 1, 0x00, 0x00, 0, 2},
        {1, 1, 0x01, 0x00, 0, 2},
        {1, 1, 0x00, 0x00, 0, 2},
        {2, 1, 0x01, 0x00, 0, 2},
        {2, 4, 0x41, 0x08, 0, 0},
        {8, 4, 0xF1, 0x50, 0, 2},
        {8, 16, 0x40, 0x00, 0, 0},
        {8, 16, 0x31, 0x10, 0, 2},
        {8, 16, 0x33, 0x10, 0, 0}
    }};
    std::copy_n("NES\x1A", 4, bytes.begin());
    std::copy(fields[static_cast<size_t>(found - profiles.begin())].begin(),
        fields[static_cast<size_t>(found - profiles.begin())].end(), bytes.begin() + 4);
}

namespace TestedCollection = Ketchup::Namco1;
#define KETCHUP_CUSTOM_NES_HEADER SetNamcoHeader
#include "ketchup_collection_checks.h"
