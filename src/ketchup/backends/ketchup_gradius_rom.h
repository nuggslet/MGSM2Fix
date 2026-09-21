#pragma once

#include "ketchup_collection_rom.h"

namespace Ketchup::Gradius
{
    using CollectionCartridges::Compile;
    using CollectionCartridges::Console;
    using CollectionCartridges::Identity;
    using CollectionCartridges::Profile;
    inline constexpr size_t ImageLimit = 512 * 1024;
    inline constexpr std::string_view CompilerVersion = "Ketchup Gradius Origins VS cartridge v1";

    inline constexpr std::array Profiles { Profile { Console::NES, "VsGradius\\ARCADEVS", "vs-gradius-nes-us",
        "c07e0c8b17b7e4db5e2580251b1b42eaad4a62758486c7721c1047135c7f71c8", 131088 } };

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
            inputs, baseline, identity, directory, CompilerVersion, "KTGRD001", cleanupError);
    }
} // namespace Ketchup::Gradius
