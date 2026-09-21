#pragma once

#include "ketchup_collection_rom.h"

namespace Ketchup::Anniversary
{
    using CollectionCartridges::Compile;
    using CollectionCartridges::Console;
    using CollectionCartridges::Identity;
    using CollectionCartridges::MDChecksum;
    using CollectionCartridges::Profile;
    using CollectionCartridges::ValidateActions;
    inline constexpr size_t ImageLimit = 2 * 1024 * 1024;
    inline constexpr std::string_view CompilerVersion = "Ketchup Anniversary cartridges v1";

    inline constexpr std::array Profiles { Profile { Console::NES, "AkumajouDraculaFc\\JAPAN", "castlevania-nes-jp",
                                               "53ee5766e8e339119ff0a9ffcbdb41be5b6751f78534c7411ec32936a4942c5d",
                                               131088 },
        Profile { Console::NES, "AkumajouDraculaFc\\USA", "castlevania-nes-us",
            "7bbc6aaab52392885a2e3d560e2287c38bfb3ed33ff02c674fd77f03cb53f32e", 131088 },
        Profile { Console::NES, "AkumajouDracula2Fc", "simons-quest-nes-us",
            "0a0720b922998f2e71a30b0df34cc20ba8bfe99d524268e3f0789d03829e2591", 262160 },
        Profile { Console::NES, "AkumajouDensetsuFc\\JAPAN", "castlevania-iii-nes-jp",
            "bd00af8d2655b44f523ed660c4b9e93cd85e54a3f6fb43df5387677871da2aa1", 393232 },
        Profile { Console::NES, "AkumajouDensetsuFc\\USA", "castlevania-iii-nes-us",
            "69a5d1a2c73b62047768279defb747988ec86d390bf515a549c0d05ca046f5fa", 393232 },
        Profile { Console::NES, "BokuDraculaKunFc\\JAPAN", "kid-dracula-nes-jp",
            "f77936844c5aba40669b4f215b8aa195e210119a775a4962a5754e63c49b51c2", 262160 },
        Profile { Console::NES, "BokuDraculaKunFc\\USA", "kid-dracula-nes-us",
            "e88b221cf86c5fa557f25b8e3394c2bb10b5a80c941f06a7a840820730dadc2d", 262160 },
        Profile { Console::GB, "DraculaDensetsuGb\\JAPAN", "castlevania-adventure-gb-jp",
            "25993957bf62faa8975c90f8f257e47794e586f1b246bc7e198961bb9908e356", 65536 },
        Profile { Console::GB, "DraculaDensetsuGb\\USA", "castlevania-adventure-gb-us",
            "90aed8b6412ba0611011166bae741eb4da47956862de4e537edfb3872f17c4ee", 65536 },
        Profile { Console::GB, "DraculaDensetsu2Gb\\JAPAN", "belmonts-revenge-gb-jp",
            "10e242a5032349c824e13b39c6fef0fc84d7abe0dbcd8d04fbc8d2024832db7c", 131072 },
        Profile { Console::GB, "DraculaDensetsu2Gb\\USA", "belmonts-revenge-gb-us",
            "61921f74b03f4196e03d4b327fe763ac68beb48b2506f1d8f87dedfecc16d59b", 131072 },
        Profile { Console::SNES, "AkumajouDraculaSfc\\JAPAN", "super-castlevania-iv-snes-jp",
            "2cedc3df5045b63421492c643f8501ab5ea6857ad3abfe791941288c6bce78e7", 1048576 },
        Profile { Console::SNES, "AkumajouDraculaSfc\\USA", "super-castlevania-iv-snes-us",
            "20c9c8a562f28c8d97498651928269dcdb44a1206d5f8e17b26cd76913a58984", 1048576 },
        Profile { Console::MD, "VampireKillerMd\\JAPAN", "bloodlines-md-jp",
            "8b54eb77b0b56f32b6df458a183b65b4c0bcb8bf48b2f19c43ab805b7e2ab3da", 1048576 },
        Profile { Console::MD, "VampireKillerMd\\USA", "bloodlines-md-us",
            "2261380fe1b254cef772db3dd2fe4481dab7b1757f13e7bd73b742ecc1814648", 1048576 } };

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
            inputs, baseline, identity, directory, CompilerVersion, "KTANN001", cleanupError);
    }
} // namespace Ketchup::Anniversary
