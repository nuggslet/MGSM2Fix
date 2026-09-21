#pragma once

#include "ketchup_rom.h"
#include "ketchup_snes_rom.h"

namespace Ketchup::CollectionCartridges
{
    enum class Console
    {
        NES,
        GB,
        SNES,
        MD
    };

    struct Profile
    {
        Console console;
        std::string_view release, game, sourceSha256;
        size_t size;
        bool forceLoROM = false;
        bool fixedSize = false;

        std::string_view Backend() const
        {
            switch (console) {
                case Console::NES: return "nes-rom";
                case Console::GB: return "gb-rom";
                case Console::SNES: return "snes-rom";
                case Console::MD: return "md-rom";
            }
            throw std::invalid_argument("Unknown collection console");
        }
    };

    inline uint16_t MDChecksum(std::span<const unsigned char> bytes)
    {
        if (bytes.size() < 0x200 || (bytes.size() & 1)) {
            throw std::invalid_argument("Invalid Mega Drive checksum input");
        }
        uint16_t sum = 0;
        for (size_t at = 0x200; at < bytes.size(); at += 2) {
            sum = static_cast<uint16_t>(sum + (unsigned { bytes[at] } << 8) + bytes[at + 1]);
        }
        return sum;
    }

    struct Identity
    {
        Profile profile;
        size_t headerStart;
        std::vector<unsigned char> header;

        size_t Limit() const
        {
            if (profile.fixedSize) {
                return profile.size;
            }
            if (profile.console == Console::NES) {
                return profile.size + size_t { header[4] } * 0x4000;
            }
            return profile.size * 2;
        }

        void CheckOutput(std::span<const unsigned char> bytes) const
        {
            if (bytes.size() != profile.size && bytes.size() != Limit()) {
                throw std::invalid_argument("Collection cartridges may preserve size or double the original ROM/PRG");
            }
            const bool grown = bytes.size() > profile.size;
            for (size_t at = 0; at < header.size(); ++at) {
                const auto offset = headerStart + at;
                bool mutableByte = false;
                switch (profile.console) {
                    case Console::NES: mutableByte = offset == 4; break;
                    case Console::GB: mutableByte = offset >= 0x14D || offset == 0x148; break;
                    case Console::SNES: mutableByte = offset == 0x7FD7 || offset >= 0x7FDC; break;
                    case Console::MD:
                        mutableByte = offset == 0x18E || offset == 0x18F || (offset >= 0x1A4 && offset <= 0x1A7);
                        break;
                }
                if (!mutableByte && bytes[offset] != header[at]) {
                    throw std::invalid_argument("Collection cartridge mapper/boot/save header changed");
                }
            }
            switch (profile.console) {
                case Console::NES:
                    if (bytes[4] != header[4] * (grown ? 2 : 1)) {
                        throw std::invalid_argument("NES PRG length does not match the header");
                    }
                    break;
                case Console::GB:
                    Cartridges::ValidateImage(bytes);
                    if (grown
                        && (bytes[0x14D] != Cartridges::HeaderChecksum(bytes)
                            || ((unsigned { bytes[0x14E] } << 8) | bytes[0x14F])
                                != Cartridges::GlobalChecksum(bytes))) {
                        throw std::invalid_argument("Expanded GB image requires valid checksums");
                    }
                    break;
                case Console::SNES: SNES::ValidateLoROM(bytes, grown, profile.forceLoROM); break;
                case Console::MD:
                {
                    uint32_t end = 0;
                    for (size_t at = 0x1A4; at < 0x1A8; ++at) {
                        end = (end << 8) | bytes[at];
                    }
                    if (end != bytes.size() - 1) {
                        throw std::invalid_argument("Mega Drive ROM-end header does not match the image");
                    }
                    if (grown && ((unsigned { bytes[0x18E] } << 8) | bytes[0x18F]) != MDChecksum(bytes)) {
                        throw std::invalid_argument("Expanded Mega Drive image requires a valid checksum");
                    }
                    break;
                }
            }
        }
    };

    inline Identity Identify(std::span<const unsigned char> source, Console console, std::span<const Profile> profiles)
    {
        const auto hash = Sha256Of(source);
        const auto found = std::find_if(profiles.begin(), profiles.end(), [&](const auto & profile) {
            return profile.console == console && profile.size == source.size() && profile.sourceSha256 == hash;
        });
        if (found == profiles.end()) {
            throw std::invalid_argument("Unsupported collection cartridge SHA-256: " + hash);
        }
        const size_t start = console == Console::NES ? 0
            : console == Console::GB                 ? 0x100
            : console == Console::SNES               ? 0x7FC0
                                                     : 0x100;
        const size_t size = console == Console::NES ? 16
            : console == Console::GB                ? 0x50
            : console == Console::SNES              ? 0x20
                                                    : 0x100;
        Identity identity { *found, start, { source.begin() + start, source.begin() + start + size } };
        identity.CheckOutput(source);
        return identity;
    }

    inline void ValidateActions(const Packages::Inputs & inputs, const Identity & identity)
    {
        for (const auto & package : inputs.packages) {
            if (package.backend != identity.profile.Backend() || !package.resources.empty()
                || !package.bundleResources.empty() || !package.files.empty() || package.dsText
                || package.nativeTrapBanks) {
                throw std::invalid_argument("Collection cartridges accept only binary cartridge patch actions");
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
                throw std::invalid_argument("Collection cartridge growth requires the verified doubled geometry");
            }
        });
        identity.CheckOutput(output);
        return output;
    }

    inline std::string CacheKey(const Packages::Inputs & inputs, std::string_view compilerVersion)
    {
        const auto text = std::string(compilerVersion) + ":" + NormalizeSha256(inputs.key);
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    template<class CleanupError>
    CartridgePatches::CachedBuild BuildOrLoad(const Packages::Inputs & inputs, std::span<const unsigned char> baseline,
        const Identity & identity, const std::filesystem::path & directory, std::string_view compilerVersion,
        std::string_view magic, CleanupError cleanupError)
    {
        ValidateActions(inputs, identity);
        identity.CheckOutput(baseline);
        const auto key = CacheKey(inputs, compilerVersion);
        return CartridgePatches::BuildOrLoad(
            baseline, directory / (key + ".ktcart"), key, magic, identity.Limit(),
            [&] { return Compile(inputs, baseline, identity); },
            [&](const auto image) {
                identity.CheckOutput(image);
                if (image.size() > baseline.size() && inputs.packages.size() != 1) {
                    throw std::invalid_argument("Cartridge growth requires exactly one enabled package");
                }
            },
            cleanupError);
    }
} // namespace Ketchup::CollectionCartridges
