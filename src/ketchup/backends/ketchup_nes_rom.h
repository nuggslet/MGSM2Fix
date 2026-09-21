#pragma once

#include "ketchup_cartridge.h"
#include "ketchup_output.h"
#include <bit>

namespace Ketchup::NES
{
    inline constexpr size_t HeaderSize = 16, PrgLimit = 256 * 1024, ChrLimit = 128 * 1024;
    inline constexpr size_t ImageLimit = HeaderSize + PrgLimit + ChrLimit;
    inline constexpr std::string_view CompilerVersion = "Ketchup nes-rom v1 BC1 PRG growth";

    struct Layout
    {
        size_t prg, chr;
        unsigned mapper;
    };

    inline Layout ParseLayout(std::span<const unsigned char> header)
    {
        if (header.size() < HeaderSize || header[0] != 'N' || header[1] != 'E' || header[2] != 'S' || header[3] != 0x1A
            || (header[6] & 0x0C) || (header[7] & 3) || (header[7] & 0x0C) == 0x0C) {
            throw std::invalid_argument("NES packages require a trainer-free standard cartridge header");
        }
        const Layout layout { size_t { header[4] } * 0x4000, size_t { header[5] } * 0x2000,
            unsigned(header[6] >> 4) | unsigned(header[7] & 0xF0) };
        if (!std::has_single_bit(layout.prg) || layout.prg < 0x4000 || layout.prg > PrgLimit || layout.chr > ChrLimit
            || (layout.chr && !std::has_single_bit(layout.chr)) || (layout.mapper != 1 && layout.mapper != 2)
            || (layout.mapper == 2 && layout.chr) || ((header[7] & 0x0C) == 8 && ((header[8] & 0x0F) || header[9]))) {
            throw std::invalid_argument("Unsupported BC1 NES mapper or PRG/CHR geometry");
        }
        return layout;
    }

    inline Layout ValidateImage(std::span<const unsigned char> bytes)
    {
        const auto layout = ParseLayout(bytes);
        if (bytes.size() != HeaderSize + layout.prg + layout.chr) {
            throw std::invalid_argument("NES image length does not match the cartridge header");
        }
        return layout;
    }

    struct Profile
    {
        std::string_view release, game, sourceSha256;
    };

    inline constexpr std::array Profiles { Profile { "MetalGearBonus\\MetalGear_fc", "metal-gear-nes-jp",
                                               "bd3dad68cbca73e4413673882a3cb9603a9b8f1569ef403097e49530aad994eb" },
        Profile {
            "MetalGearBonus\\MetalGear_nes", "metal-gear-nes-us", "cd97b0b05f6bd287dc15f1475fc85b39cee07e1f501c7377454603ca3b3b1a5a" },
        Profile {
            "MetalGearBonus\\SnakeRev_nes", "snakes-revenge-nes", "247af5dfce6941877e3a8d8a4c8e0f39d19496c886d6b9586021bd2a898c9327" } };

    struct Identity
    {
        Profile profile;
        std::array<unsigned char, HeaderSize> header;

        void CheckOutput(std::span<const unsigned char> bytes) const
        {
            const auto original = ParseLayout(header), output = ValidateImage(bytes);
            if (output.prg < original.prg || output.chr != original.chr) {
                throw std::invalid_argument(
                    "NES packages may grow PRG only; CHR and save layout must remain unchanged");
            }
            for (size_t at = 0; at < HeaderSize; ++at) {
                if (at != 4 && bytes[at] != header[at]) {
                    throw std::invalid_argument("NES packages may change only the PRG-size header byte");
                }
            }
        }
    };

    inline Identity Identify(std::span<const unsigned char> original)
    {
        ValidateImage(original);
        const auto hash = Sha256Of(original);
        const auto profile = std::find_if(
            Profiles.begin(), Profiles.end(), [&](const auto & entry) { return entry.sourceSha256 == hash; });
        if (profile == Profiles.end()) {
            throw std::invalid_argument("Unsupported BC1 NES source SHA-256: " + hash);
        }
        Identity identity { *profile, {} };
        std::copy_n(original.begin(), HeaderSize, identity.header.begin());
        return identity;
    }

    inline void ValidateActions(const Packages::Inputs & inputs)
    {
        for (const auto & package : inputs.packages) {
            if (package.backend != "nes-rom" || !package.resources.empty() || !package.files.empty()
                || !package.bundleResources.empty() || package.dsText || package.nativeTrapBanks) {
                throw std::invalid_argument("NES packages support only cartridge binary actions: " + package.id);
            }
        }
    }

    inline std::vector<unsigned char> Compile(
        const Packages::Inputs & inputs, std::span<const unsigned char> baseline, const Identity & identity)
    {
        ValidateActions(inputs);
        identity.CheckOutput(baseline);
        auto output = CartridgePatches::Compile(inputs, baseline, ImageLimit, [](uint64_t) {});
        identity.CheckOutput(output);
        return output;
    }

    inline std::string CacheKey(const Packages::Inputs & inputs)
    {
        const auto text = std::string(CompilerVersion) + ":" + NormalizeSha256(inputs.key);
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    using CachedBuild = CartridgePatches::CachedBuild;

    template<class CleanupError>
    CachedBuild BuildOrLoad(const Packages::Inputs & inputs, std::span<const unsigned char> baseline,
        const Identity & identity, const std::filesystem::path & directory, CleanupError cleanupError)
    {
        ValidateActions(inputs);
        identity.CheckOutput(baseline);
        const auto key = CacheKey(inputs);
        const auto path = directory / (key + ".ktnes");
        return CartridgePatches::BuildOrLoad(
            baseline, path, key, "KTNES001", ImageLimit, [&] { return Compile(inputs, baseline, identity); },
            [&](const auto image) {
                identity.CheckOutput(image);
                if (image.size() > baseline.size() && inputs.packages.size() != 1) {
                    throw std::invalid_argument("NES PRG growth requires exactly one enabled package");
                }
            },
            cleanupError);
    }
} // namespace Ketchup::NES
