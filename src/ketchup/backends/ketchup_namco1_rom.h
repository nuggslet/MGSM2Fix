#pragma once

#include "ketchup_collection_rom.h"

namespace Ketchup::Namco1
{
    using CollectionCartridges::Compile;
    using CollectionCartridges::Console;
    using CollectionCartridges::Identity;
    using CollectionCartridges::Profile;
    inline constexpr size_t ImageLimit = 512 * 1024;
    inline constexpr std::string_view CompilerVersion = "Ketchup Namco Archives Vol.1 cartridges v1";

    inline constexpr std::array Profiles { Profile { Console::NES, "Namcot\\GAME000", "galaxian-nes-jp",
                                               "d3074c8be3267dc93e959d66da323ac0e199735d736d2a7fc3b4cef93d80d350",
                                               24592 },
        Profile { Console::NES, "Namcot\\GAME001", "pac-man-nes-jp",
            "4e9e26cca0573d77ed9c79f421146d233661aeafdbd1f3b9ce8499253d6d2c44", 24592 },
        Profile { Console::NES, "Namcot\\GAME002", "xevious-nes-jp",
            "c4f3d3b3d16d4ad5d8ae0d122e0d73a64f68b08dc9883157650049701cea5d28", 40976, false, true },
        Profile { Console::NES, "Namcot\\GAME003", "mappy-nes-jp",
            "d57df4d3a86e86a985577440acd327f29787214747898368e8fda0bd25c11359", 24592 },
        Profile { Console::NES, "Namcot\\GAME004", "dig-dug-nes-jp",
            "fdb54bcc884b90048b7c26b6f3a28917ea912f38017e88f16f7a4c0d03c7c0da", 24592 },
        Profile { Console::NES, "Namcot\\GAME005", "tower-of-druaga-nes-jp",
            "94950180d2f5fa118621e506abbbffa6e9db0bde9bb465faf174a73aac5f1927", 40976, false, true },
        Profile { Console::NES, "Namcot\\GAME006", "sky-kid-nes-jp",
            "65eea9d37e30ae3e07098a0d89bfc9cc4373064a855effac37b27a9493249b53", 65552 },
        Profile { Console::NES, "Namcot\\GAME007", "dragon-buster-nes-jp",
            "f67b0e50a639a9d00c08748ed47520013bdb05ef1c58fb34a1db80e3d0128cec", 163856 },
        Profile { Console::NES, "Namcot\\GAME008", "dragon-spirit-nes-us",
            "c8d38a140a9f12e888cddec90a51b6f2fbb3575f3e4ef7f348ab5f9021fd6a16", 262160 },
        Profile { Console::NES, "Namcot\\GAME009", "splatterhouse-wanpaku-graffiti-nes-jp",
            "0d4c65ffe86f8822ba7ecf02640236c9bda3c437e0b356a29d83ec23f4f509ff", 262160 },
        Profile { Console::NES, "Namcot\\GAME010", "pac-man-championship-edition-nes",
            "b5f72f34aea1c9d7ccdc9058580a2dfe795aaec26a67a1c0f5b333647891bbb0", 262160 } };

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
            inputs, baseline, identity, directory, CompilerVersion, "KTNM1001", cleanupError);
    }
} // namespace Ketchup::Namco1
