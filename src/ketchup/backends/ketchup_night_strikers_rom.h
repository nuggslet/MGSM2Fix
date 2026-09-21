#pragma once

#include "ketchup_cartridge.h"
#include "ketchup_snes_rom.h"

namespace Ketchup::NightStrikers
{
    enum class Console
    {
        SMS,
        NES,
        SNES
    };
    inline constexpr size_t ImageLimit = 2 * 1024 * 1024;

    struct Profile
    {
        Console console;
        std::string_view release, game, sourceSha256;
        size_t size;

        std::string_view Backend() const
        {
            switch (console) {
                case Console::SMS: return "sms-rom";
                case Console::NES: return "nes-rom";
                case Console::SNES: return "snes-rom";
            }
            throw std::invalid_argument("Unknown Night Strikers console");
        }
    };

    inline constexpr std::array Profiles { Profile { Console::SMS, "OpWolfSMS\\NORMAL", "operation-wolf-sms-pad",
                                               "8c6354ccf5d638bdf74118525b37f9ae7df90f44c08330b4c9d7caed74048f2e",
                                               262144 },
        Profile { Console::SMS, "OpWolfSMS\\ANALOG", "operation-wolf-sms-analog",
            "e400e19181080eae1003164eb2a7025a459d8df5f4b0dbeb8ef0c334e0aaf998", 262144 },
        Profile { Console::SMS, "SpaceGunSMS\\NORMAL", "space-gun-sms-pad",
            "119fb95699b92773815b0e03adf6939ceeba44e1a15e0db1c7525eb00373d433", 524288 },
        Profile { Console::SMS, "SpaceGunSMS\\ANALOG", "space-gun-sms-analog",
            "29541fba73bcccc1421791d997746423c4c049e3a0b96edf5527d9bbfbb4ae3d", 524288 },
        Profile { Console::NES, "OpWolfFC", "operation-wolf-nes-jp",
            "7e8e2452826899023ca8b1fac18583372e4f1b65159479298226ac8a327097c5", 262160 },
        Profile { Console::NES, "OpWolfFC", "operation-wolf-nes-us",
            "e474c7b592e48df62cdc6c053dbcc864c60be56b8186fb44b93f2dd2cb4abe9e", 262160 },
        Profile { Console::SNES, "OpThunderSFC", "operation-thunderbolt-snes",
            "5f00be905ef0d08aacab380d6c17e98e270b9cb7254ca282e2053407bf97585d", 1310720 } };

    inline uint16_t SMSChecksum(std::span<const unsigned char> bytes)
    {
        if (bytes.size() < 0x8000) {
            throw std::invalid_argument("Incomplete SMS header");
        }
        uint16_t sum = 0;
        for (size_t at = 0; at < bytes.size(); ++at) {
            if (at < 0x7FF0 || at >= 0x8000) {
                sum = static_cast<uint16_t>(sum + bytes[at]);
            }
        }
        return sum;
    }

    struct Identity
    {
        Profile profile;
        std::vector<unsigned char> header;

        size_t Limit() const
        {
            switch (profile.console) {
                case Console::SMS: return profile.size * 2;
                case Console::NES: return 16 + 0x40000 + 0x20000;
                case Console::SNES: return ImageLimit;
            }
            throw std::invalid_argument("Unknown Night Strikers console");
        }

        void CheckOutput(std::span<const unsigned char> bytes) const
        {
            if (bytes.size() != profile.size && bytes.size() != Limit()) {
                throw std::invalid_argument("Unsupported Night Strikers cartridge geometry");
            }
            const bool grown = bytes.size() > profile.size;
            const size_t start = profile.console == Console::SMS ? 0x7FF0
                : profile.console == Console::SNES               ? 0xFFC0
                                                                 : 0;
            for (size_t at = 0; at < header.size(); ++at) {
                const bool mutableByte = profile.console == Console::SMS ? at == 10 || at == 11 || at == 15
                    : profile.console == Console::NES                    ? at == 4
                                                                         : at >= 0x1C;
                if (!mutableByte && bytes[start + at] != header[at]) {
                    throw std::invalid_argument("Night Strikers cartridge identity/mapper/save header changed");
                }
            }
            switch (profile.console) {
                case Console::SMS:
                {
                    constexpr std::string_view signature = "TMR SEGA";
                    const auto capacity = static_cast<unsigned char>(std::countr_zero(bytes.size()) - 18);
                    const auto declared = bytes[0x7FFF] & 15;
                    if (!std::equal(signature.begin(), signature.end(), bytes.begin() + start)
                        || (bytes[0x7FFF] & 0xF0) != (header[15] & 0xF0)
                        || (declared != capacity && (grown || declared != (header[15] & 15)))) {
                        throw std::invalid_argument("SMS region/capacity header mismatch");
                    }
                    if (grown && (bytes[0x7FFA] | (unsigned { bytes[0x7FFB] } << 8)) != SMSChecksum(bytes)) {
                        throw std::invalid_argument("Expanded SMS image requires a valid checksum");
                    }
                    break;
                }
                case Console::NES:
                    if (bytes[4] != (grown ? 16 : 8) || bytes[5] != 16
                        || bytes.size() != 16 + size_t { bytes[4] } * 0x4000 + size_t { bytes[5] } * 0x2000) {
                        throw std::invalid_argument("NES growth must double PRG and preserve CHR geometry");
                    }
                    break;
                case Console::SNES:
                    if (!SNES::Header(bytes, 0x8000) || SNES::Header(bytes, 0) || SNES::Header(bytes, bytes.size() / 2)
                        || bytes[0xFFD5] != 0x31 || bytes[0xFFD7] != 11) {
                        throw std::invalid_argument("Thunderbolt must remain unambiguous non-interleaved HiROM");
                    }
                    if (grown) {
                        const auto sum = SNES::Checksum(bytes, 0xFFC0);
                        if ((bytes[0xFFDC] | (unsigned { bytes[0xFFDD] } << 8)) != (unsigned { sum } ^ 0xFFFFu)
                            || (bytes[0xFFDE] | (unsigned { bytes[0xFFDF] } << 8)) != sum) {
                            throw std::invalid_argument("Expanded HiROM requires valid checksums");
                        }
                    }
                    break;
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
            throw std::invalid_argument("Unsupported Night Strikers cartridge SHA-256: " + hash);
        }
        const size_t start = console == Console::SMS ? 0x7FF0 : console == Console::SNES ? 0xFFC0 : 0;
        const size_t size = console == Console::SNES ? 0x20 : 16;
        Identity identity { *found, { source.begin() + start, source.begin() + start + size } };
        identity.CheckOutput(source);
        return identity;
    }

    inline void ValidateActions(const Packages::Inputs & inputs, const Identity & identity)
    {
        for (const auto & package : inputs.packages) {
            if (package.backend != identity.profile.Backend() || !package.resources.empty()
                || !package.bundleResources.empty() || !package.files.empty() || package.dsText
                || package.nativeTrapBanks) {
                throw std::invalid_argument("Night Strikers cartridges accept only binary cartridge patches");
            }
        }
    }

    inline std::vector<unsigned char> Compile(
        const Packages::Inputs & inputs, std::span<const unsigned char> baseline, const Identity & identity)
    {
        ValidateActions(inputs, identity);
        identity.CheckOutput(baseline);
        auto image = CartridgePatches::Compile(inputs, baseline, identity.Limit(), [&](uint64_t size) {
            if (size != baseline.size() && size != identity.Limit()) {
                throw std::invalid_argument("Night Strikers cartridge growth requires the supported final geometry");
            }
        });
        identity.CheckOutput(image);
        return image;
    }

    inline std::string CacheKey(const Packages::Inputs & inputs)
    {
        const auto text = "Ketchup Night Strikers cartridges v1:" + NormalizeSha256(inputs.key);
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
            baseline, directory / (key + ".ktcart"), key, "KTNGT001", identity.Limit(),
            [&] { return Compile(inputs, baseline, identity); },
            [&](const auto image) {
                identity.CheckOutput(image);
                if (image.size() > baseline.size() && inputs.packages.size() != 1) {
                    throw std::invalid_argument("Cartridge growth requires exactly one enabled package");
                }
            },
            cleanupError);
    }
} // namespace Ketchup::NightStrikers
