#pragma once

#include "ketchup_cartridge.h"
#include "ketchup_snes_rom.h"

namespace Ketchup::Advance
{
    enum class Console
    {
        GBA,
        SNES
    };
    inline constexpr size_t ImageLimit = 16 * 1024 * 1024;
    inline constexpr std::string_view CompilerVersion = "Ketchup Advance cartridges v1";

    struct Profile
    {
        Console console;
        std::string_view release, game, sourceSha256;
        size_t size;

        std::string_view Backend() const
        {
            switch (console) {
                case Console::GBA: return "gba-rom";
                case Console::SNES: return "snes-rom";
            }
            throw std::invalid_argument("Unknown Advance console");
        }
    };

    inline constexpr std::array Profiles { Profile { Console::GBA, "DracuraCircleofMoonGba\\EUROPE", "circle-of-the-moon-gba-eu",
                                               "086c9f17c03d56e82b04507c2f8c2947434643c0c377034c22560de68f52da18",
                                               8388608 },
        Profile { Console::GBA, "DracuraCircleofMoonGba\\JAPAN", "circle-of-the-moon-gba-jp",
            "bcef9c1207501a0aec07264915e9bedf5c9a422fc9094f2a47f749b075030ccf", 8388608 },
        Profile { Console::GBA, "DracuraCircleofMoonGba\\USA", "circle-of-the-moon-gba-us",
            "2ea06ceae0d1c6c2689551f8c596041e7aa42bd3264a22622385487977f4770e", 8388608 },
        Profile { Console::GBA, "CastleVaniaByakuyaGba\\EUROPE", "harmony-of-dissonance-gba-eu",
            "fd6bbbdb0f400888fe2acdef4b1cc9268ca271872e0409b0f50436a8ee37da28", 8388608 },
        Profile { Console::GBA, "CastleVaniaByakuyaGba\\JAPAN", "harmony-of-dissonance-gba-jp",
            "2606be0a3fae8f8f47331cf231bd98a991e1b656a7f51df0f162b2ae8161da6f", 8388608 },
        Profile { Console::GBA, "CastleVaniaByakuyaGba\\USA", "harmony-of-dissonance-gba-us",
            "ff27e065385994c427a89b8b4f1529aeafd484a1a08b7fed2859bf7e8e49c4fc", 8388608 },
        Profile { Console::GBA, "CastleVaniaAkatsukiGba\\EUROPE", "aria-of-sorrow-gba-eu",
            "9455154ac80b1554ee856531e10636cd7b6fbee6a2c4727fec4761966667383d", 8388608 },
        Profile { Console::GBA, "CastleVaniaAkatsukiGba\\JAPAN", "aria-of-sorrow-gba-jp",
            "25ccd1467ab3bc8bcc85096fc673c54dfa9a885ad09f96454c960a974916ddf9", 8388608 },
        Profile { Console::GBA, "CastleVaniaAkatsukiGba\\USA", "aria-of-sorrow-gba-us",
            "f80c131195ecd5845f83e8a51a5b63118b1ddce2ca66bff176b4e7b26c00763d", 8388608 },
        Profile { Console::SNES, "DracuraXXSfc\\JAPAN", "dracula-x-snes-jp",
            "8bcdf89363e18dfa1fd81f5fb7df9c5fcddfeb855c44f17afc6d7c44bdd4dc5e", 2097152 },
        Profile { Console::SNES, "DracuraXXSfc\\USA", "dracula-x-snes-us",
            "d93fe9fefd0d6d7fde06e2125e5618f5e2c3749163989b1fc0427a15ca8e208c", 2097152 },
        Profile { Console::SNES, "DracuraXXSfc\\EUROPE", "dracula-x-snes-eu",
            "a3f44c2db8877e11eaeb58ad7e6d1bb8f2e845fd06e8e036f0d8f3baf6df1981", 2097152 } };

    inline bool Flash1M(std::span<const unsigned char> bytes)
    {
        constexpr std::string_view signature = "FLASH1M_V";
        if (bytes.size() <= 16) {
            return false;
        }
        for (size_t at = 0; at < bytes.size() - 16; at += 4) {
            if (std::equal(signature.begin(), signature.end(), bytes.begin() + at)) {
                return true;
            }
        }
        return false;
    }

    struct Identity
    {
        Profile profile;
        size_t headerStart;
        std::vector<unsigned char> header;
        bool flash1M;

        size_t Limit() const { return profile.size * 2; }

        void CheckOutput(std::span<const unsigned char> bytes) const
        {
            if (bytes.size() != profile.size && bytes.size() != Limit()) {
                throw std::invalid_argument("Advance cartridges may preserve size or double the original ROM");
            }
            for (size_t at = 0; at < header.size(); ++at) {
                const auto offset = headerStart + at;
                const bool mutableByte = profile.console == Console::SNES && (offset == 0x7FD7 || offset >= 0x7FDC);
                if (!mutableByte && bytes[offset] != header[at]) {
                    throw std::invalid_argument("Advance cartridge boot/save header changed");
                }
            }
            if (profile.console == Console::SNES) {
                SNES::ValidateLoROM(bytes, bytes.size() > profile.size);
            } else if (Flash1M(bytes) != flash1M) {
                throw std::invalid_argument("GBA output changes native FLASH1M save-hardware detection");
            }
        }
    };

    inline Identity Identify(std::span<const unsigned char> source, Console console)
    {
        const auto hash = Sha256Of(source);
        const auto found = std::find_if(Profiles.begin(), Profiles.end(), [&](const auto & profile) {
            return profile.console == console && profile.size == source.size() && profile.sourceSha256 == hash;
        });
        if (found == Profiles.end()) {
            throw std::invalid_argument("Unsupported Advance cartridge SHA-256: " + hash);
        }
        const size_t start = console == Console::GBA ? 4 : 0x7FC0;
        const size_t length = console == Console::GBA ? 0xBC : 0x20;
        Identity identity { *found, start, { source.begin() + start, source.begin() + start + length },
            console == Console::GBA && Flash1M(source) };
        identity.CheckOutput(source);
        return identity;
    }

    inline void ValidateActions(const Packages::Inputs & inputs, const Identity & identity)
    {
        for (const auto & package : inputs.packages) {
            if (package.backend != identity.profile.Backend() || !package.resources.empty()
                || !package.bundleResources.empty() || !package.files.empty() || package.dsText
                || package.nativeTrapBanks) {
                throw std::invalid_argument("Advance cartridges accept only binary cartridge patch actions");
            }
        }
    }

    inline std::vector<unsigned char> Compile(
        const Packages::Inputs & inputs, std::span<const unsigned char> baseline, const Identity & identity)
    {
        ValidateActions(inputs, identity);
        identity.CheckOutput(baseline);
        auto output = CartridgePatches::Compile(inputs, baseline, identity.Limit(), [&](uint64_t size) {
            if (size != baseline.size() && size != identity.Limit()) {
                throw std::invalid_argument("Advance cartridge growth requires the doubled geometry");
            }
        });
        identity.CheckOutput(output);
        return output;
    }

    inline std::string CacheKey(const Packages::Inputs & inputs)
    {
        const auto text = std::string(CompilerVersion) + ":" + NormalizeSha256(inputs.key);
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    template<class CleanupError>
    CartridgePatches::CachedBuild BuildOrLoad(const Packages::Inputs & inputs, std::span<const unsigned char> baseline,
        const Identity & identity, const std::filesystem::path & directory, CleanupError cleanupError)
    {
        ValidateActions(inputs, identity);
        identity.CheckOutput(baseline);
        const auto key = CacheKey(inputs);
        return CartridgePatches::BuildOrLoad(
            baseline, directory / (key + ".ktcart"), key, "KTADV001", identity.Limit(),
            [&] { return Compile(inputs, baseline, identity); },
            [&](const auto image) {
                identity.CheckOutput(image);
                if (image.size() > baseline.size() && inputs.packages.size() != 1) {
                    throw std::invalid_argument("Cartridge growth requires exactly one enabled package");
                }
            },
            cleanupError);
    }
} // namespace Ketchup::Advance
