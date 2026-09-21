#include "ketchup_contra_rom.h"

static void CheckNativeLayoutFlags()
{
    for (const auto &profile : Ketchup::Contra::Profiles)
    {
        const Ketchup::Contra::Identity identity {profile, 0, {}};
        const uint32_t flags = profile.forceLoROM ? 1 : 0;
        Ketchup::Contra::ValidateLayout(identity, flags | 0x1F00);
        if (profile.console == Ketchup::Contra::Console::SNES)
        {
            bool rejected = false;
            try { Ketchup::Contra::ValidateLayout(identity, flags ^ 1); }
            catch (const std::invalid_argument &) { rejected = true; }
            if (!rejected) throw std::runtime_error("Wrong native SNES layout flags accepted");
        }
    }
    bool rejected = false;
    try { Ketchup::SNES::ValidateLoROM({}, false, true); }
    catch (const std::invalid_argument &) { rejected = true; }
    if (!rejected) throw std::runtime_error("Truncated forced-LoROM image accepted");
}

namespace TestedCollection = Ketchup::Contra;
#define KETCHUP_EXTRA_COLLECTION_CHECKS CheckNativeLayoutFlags()
#include "ketchup_collection_checks.h"
