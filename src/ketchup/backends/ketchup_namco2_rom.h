#pragma once

#include "ketchup_collection_rom.h"

namespace Ketchup::Namco2
{
    using CollectionCartridges::Compile;
    using CollectionCartridges::Console;
    using CollectionCartridges::Identity;
    using CollectionCartridges::Profile;
    inline constexpr size_t ImageLimit = 512 * 1024;
    inline constexpr std::string_view CompilerVersion = "Ketchup Namco Archives Vol.2 cartridges v1";

    inline constexpr std::array Profiles { Profile { Console::NES, "Namcot\\GAME000", "galaga-nes-jp",
                                               "c853aaa77dd5f4c4d85cf7fa5028fe0f6102aa736ddb7d81a7381d7d148e9325",
                                               24592 },
        Profile { Console::NES, "Namcot\\GAME001", "battle-city-nes-jp",
            "95231e00d66b5c718f9832fc9850564f21662bad2da7b08e2f80be88f1cd2005", 24592 },
        Profile { Console::NES, "Namcot\\GAME002", "pac-land-nes-jp",
            "a6913a167a24cf433a867f0b3cdc2948cbb433920c1c9583c98876848bc6325b", 40976, false, true },
        Profile { Console::NES, "Namcot\\GAME003", "dig-dug-ii-nes-jp",
            "00825457cc143cdad7e288bf3591248c88898f2806cfa443c74b0b8ab138cd38", 40976, false, true },
        Profile { Console::NES, "Namcot\\GAME004", "super-xevious-nes-jp",
            "479622e78926a0a475e84615b792b95e633031b9bb28842f6071ffbe1b0c3db3", 163856 },
        Profile { Console::NES, "Namcot\\GAME005", "mappy-land-nes-jp",
            "7358d3fe08acedff3534b7211a0770cc66c7a3ba363c26b744425faeeb9088a2", 163856 },
        Profile { Console::NES, "Namcot\\GAME006", "legacy-of-the-wizard-nes-us",
            "18d7c43781a9a88c24e1490d70901668dccfe4e9ffdb426e5df5a2b6908625c5", 196624 },
        Profile { Console::NES, "Namcot\\GAME007", "rolling-thunder-nes-jp",
            "d9db6b2f74485c7d1148c09dd0de27d1aac27edb7addc96572bc774e668f9c4f", 262160 },
        Profile { Console::NES, "Namcot\\GAME008", "dragon-buster-ii-nes-jp",
            "39d02cf358e94f6433d78c27c9e7c99ce2a370294d9e3b1267e6d09f28cd593b", 196624 },
        Profile { Console::NES, "Namcot\\GAME009", "mendel-palace-nes-us",
            "8f088a40b067e9b941ea4defe2c20448df2930ccb68ec4e8c3734cdccb5a9f22", 262160 },
        Profile { Console::NES, "Namcot\\GAME010", "gaplus-nes",
            "2f66a8787c042ea8fed0023ebda73a6a9150bad905ce0a6517e5122c7f25c595", 262160 } };

    inline Identity Identify(std::span<const unsigned char> source, Console console)
    {
        return CollectionCartridges::Identify(source, console, Profiles);
    }

    inline std::string CacheKey(const Packages::Inputs & inputs)
    {
        return CollectionCartridges::CacheKey(inputs, CompilerVersion);
    }

    template<class CleanupError>
    CartridgePatches::CachedBuild BuildOrLoad(const Packages::Inputs & inputs, std::span<const unsigned char> baseline,
        const Identity & identity, const std::filesystem::path & directory, CleanupError cleanupError)
    {
        return CollectionCartridges::BuildOrLoad(
            inputs, baseline, identity, directory, CompilerVersion, "KTNM2001", cleanupError);
    }
} // namespace Ketchup::Namco2
