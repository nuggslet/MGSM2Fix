#pragma once

#include "ketchup_collection_rom.h"

namespace Ketchup::Contra
{
    using CollectionCartridges::Compile;
    using CollectionCartridges::Console;
    using CollectionCartridges::Identity;
    using CollectionCartridges::MDChecksum;
    using CollectionCartridges::Profile;
    using CollectionCartridges::ValidateActions;
    inline constexpr size_t ImageLimit = 4 * 1024 * 1024;
    inline constexpr std::string_view CompilerVersion = "Ketchup Contra cartridges v1";

    inline constexpr std::array Profiles { Profile { Console::NES, "ContraFcJAPAN", "contra-nes-jp",
                                               "b1bf9ab82ed7bf5e12375fa764552dea58771314f8aa0deed4fdf8aed10e0ac9",
                                               262160 },
        Profile { Console::NES, "ContraFcUSA", "contra-nes-us",
            "b7390984c8a2a542d9eeed368a96866900b32b51a198de5689cfadd2e3e8618b", 131088 },
        Profile { Console::NES, "SuperContraFc\\JAPAN", "super-contra-nes-jp",
            "c2824867a484c0f9f938f8d83c914f88c58747e03958753386b047d919f38b20", 262160 },
        Profile { Console::NES, "SuperContraFc\\USA", "super-c-nes-us",
            "86a2770cc83dcd81ecbbc6e57da6c6718c7de323214f22afc34070b745f58675", 262160 },
        Profile { Console::NES, "SuperContraFc\\EUROPE", "probotector-ii-nes-eu",
            "097da9313df921ed336febd58a142c69bffc542a0e284bb969e70b6c52cbe344", 262160 },
        Profile { Console::GB, "ContraGb\\JAPAN", "contra-gb-jp",
            "1f35e2a662b9379ad9bdae8b7495e4b58d12d3c29206bb6e1e461a4d8b5f994e", 131072 },
        Profile { Console::GB, "ContraGb\\USA", "operation-c-gb-us",
            "04f8df3ccd70e8c45f73e6c28c42e4f1ddb9c31e737c476f1a05fbb8971ec727", 131072 },
        Profile { Console::GB, "ContraGb\\EUROPE", "probotector-gb-eu",
            "682755bfcfa57d5c0cbe2e87091bdf0a2d321aac2dfaea349280457b7c9b5603", 131072 },
        Profile { Console::SNES, "ContraSpiritsSfc\\JAPAN", "contra-spirits-snes-jp",
            "c1ef49b641c899fb1aa7cffcae2058886758bbac07c3f4a5a54962bd34bc31df", 1048576 },
        Profile { Console::SNES, "ContraSpiritsSfc\\USA", "contra-iii-snes-us",
            "26c8e1009c39122217e45f4691dc6adf316baea0ea845ffdbcb08d9ad5618162", 1048576, true },
        Profile { Console::SNES, "ContraSpiritsSfc\\EUROPE", "super-probotector-snes-eu",
            "785e49cb4644472cf02e4d95e615cc632fed9911050de5df093e6c17c25dc696", 1048576 },
        Profile { Console::MD, "ContraTheHardcoreMd\\JAPAN", "contra-hard-corps-md-jp",
            "e5c876df871675bb86bd5a74917f046c60b3726ff422730f50a62617ad994c6b", 2097152 },
        Profile { Console::MD, "ContraTheHardcoreMd\\USA", "contra-hard-corps-md-us",
            "9e478ceb8f22a62194d4792b4febc80c644e7afe1a533b5d346f9868bbfa6353", 2097152 },
        Profile { Console::MD, "ContraTheHardcoreMd\\EUROPE", "probotector-md-eu",
            "cdc632a9c3eb3f0371f66edecc87dbe57cf1bf6f080224b4d3ed7b935e8b8783", 2097152 },
        Profile { Console::MD, "ProbotectorMd\\USA", "probotector-md-60hz",
            "631a274b7fb187f04f30c86947459c161a6c8b68172f1e518cdb1e68735c1ec6", 2097152 } };

    inline Identity Identify(std::span<const unsigned char> source, Console console)
    {
        return CollectionCartridges::Identify(source, console, Profiles);
    }

    inline void ValidateLayout(const Identity & identity, uint32_t flags)
    {
        if (identity.profile.console == Console::SNES && (flags & 0xFF) != (identity.profile.forceLoROM ? 1u : 0u)) {
            throw std::invalid_argument("Contra SNES constructor layout flag does not match the source profile");
        }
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
            inputs, baseline, identity, directory, CompilerVersion, "KTCON001", cleanupError);
    }
} // namespace Ketchup::Contra
