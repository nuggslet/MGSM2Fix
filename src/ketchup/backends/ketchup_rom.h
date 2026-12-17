#pragma once

#include "ketchup_cartridge.h"
#include "ketchup_output.h"
#include <bit>

namespace Ketchup::Cartridges
{
    inline constexpr size_t ImageLimit = 8 * 1024 * 1024;
    inline constexpr size_t HeaderStart = 0x100, HeaderEnd = 0x14D;
    inline constexpr std::string_view CompilerVersion = "Ketchup gb-rom v3 native trap relocations";
    // Ghost Babel's Japanese and European cartridges, by mod folder below mods\.
    inline constexpr std::array<std::string_view, 2> Releases { "MGBC2_GhostBabel\\GhostBabel_JP",
        "MGBC2_GhostBabel\\GhostBabel_EU" };

    inline unsigned char HeaderChecksum(std::span<const unsigned char> bytes)
    {
        if (bytes.size() < 0x150) {
            throw std::invalid_argument("Truncated cartridge checksum input");
        }
        unsigned char checksum = 0;
        for (size_t at = 0x134; at <= 0x14C; ++at) {
            checksum = static_cast<unsigned char>(checksum - bytes[at] - 1);
        }
        return checksum;
    }

    inline uint16_t GlobalChecksum(std::span<const unsigned char> bytes)
    {
        if (bytes.size() < 0x150) {
            throw std::invalid_argument("Truncated cartridge checksum input");
        }
        uint16_t checksum = 0;
        for (size_t at = 0; at < bytes.size(); ++at) {
            if (at != 0x14E && at != 0x14F) {
                checksum = static_cast<uint16_t>(checksum + bytes[at]);
            }
        }
        return checksum;
    }

    inline void ValidateImage(std::span<const unsigned char> bytes)
    {
        if (bytes.size() < 0x8000 || bytes.size() > ImageLimit) {
            throw std::invalid_argument("Cartridge must contain 32 KiB to 8 MiB");
        }
        const auto code = bytes[0x148];
        const size_t size = code <= 8 ? size_t { 0x8000 } << code
            : code == 0x52            ? 72 * 0x4000
            : code == 0x53            ? 80 * 0x4000
            : code == 0x54            ? 96 * 0x4000
                                      : 0;
        if (bytes.size() != size) {
            throw std::invalid_argument("Cartridge length does not match its ROM-size header");
        }
    }

    struct Identity
    {
        std::string release, game, sourceSha256;
        size_t size;
        std::array<unsigned char, HeaderEnd - HeaderStart> header;

        void Check(std::span<const unsigned char> bytes) const
        {
            ValidateImage(bytes);
            if (bytes.size() != size || !std::equal(header.begin(), header.end(), bytes.begin() + HeaderStart)) {
                throw std::invalid_argument("Cartridge packages cannot resize or change the boot/cartridge header");
            }
        }

        void CheckOutput(std::span<const unsigned char> bytes) const
        {
            if (bytes.size() == size) {
                Check(bytes);
                return;
            }
            ValidateImage(bytes);
            if (size < 0x8000 || bytes.size() < size || !std::has_single_bit(size) || !std::has_single_bit(bytes.size())
                || header[0x147 - HeaderStart] != 0x1B) {
                throw std::invalid_argument("Cartridge growth requires a larger power-of-two MBC5 image up to 8 MiB");
            }
            for (size_t at = HeaderStart; at < HeaderEnd; ++at) {
                if (at != 0x148 && bytes[at] != header[at - HeaderStart]) {
                    throw std::invalid_argument("Cartridge growth may change only the ROM-size header byte");
                }
            }
            const auto checksum = GlobalChecksum(bytes);
            if (bytes[0x14D] != HeaderChecksum(bytes) || bytes[0x14E] != static_cast<unsigned char>(checksum >> 8)
                || bytes[0x14F] != static_cast<unsigned char>(checksum)) {
                throw std::invalid_argument("Expanded cartridges require correct header and global checksums");
            }
        }
    };

    inline Identity Identify(std::span<const unsigned char> original)
    {
        ValidateImage(original);
        const auto id = original[0x14E] | (unsigned { original[0x14F] } << 8);
        if (original[0x147] != 0x1B || (id != 0x565E && id != 0x7499)) {
            throw std::invalid_argument("Unsupported Ghost Babel cartridge identity or mapper");
        }
        Identity result { std::string(Releases[id == 0x565E ? 0 : 1]), id == 0x565E ? "ghost-babel-gb-jp" : "ghost-babel-gb-eu",
            Sha256Of(original), original.size(), {} };
        std::copy_n(original.begin() + HeaderStart, result.header.size(), result.header.begin());
        return result;
    }

    inline void ValidateActions(const Packages::Inputs & inputs)
    {
        for (const auto & package : inputs.packages) {
            if (!package.resources.empty() || !package.bundleResources.empty() || package.dsText) {
                throw std::invalid_argument("Cartridge packages do not support PSX resource edits: " + package.id);
            }
        }
    }

    inline void ValidateTrapBanks(
        std::span<const Packages::NativeTrapBank> banks, size_t originalSize, size_t outputSize)
    {
        std::set<uint16_t> targets;
        for (const auto & bank : banks) {
            if (size_t { bank.source } >= originalSize / 0x4000 || size_t { bank.target } < originalSize / 0x4000
                || size_t { bank.target } >= outputSize / 0x4000 || !targets.insert(bank.target).second) {
                throw std::invalid_argument("Native traps must map original banks to unique appended banks");
            }
        }
    }

    inline void ValidateOutputActions(const Packages::Inputs & inputs, size_t originalSize, size_t outputSize)
    {
        if (outputSize > originalSize && (inputs.packages.size() != 1 || !inputs.packages[0].nativeTrapBanks)) {
            throw std::invalid_argument("Expanded GB packages require exactly one package declaring native_trap_banks; "
                                        "use an empty array only when no native traps are relocated");
        }
        for (const auto & package : inputs.packages) {
            if (package.nativeTrapBanks) {
                ValidateTrapBanks(*package.nativeTrapBanks, originalSize, outputSize);
            }
        }
    }

    inline std::vector<unsigned char> Compile(const Packages::Inputs & inputs, std::span<const unsigned char> baseline)
    {
        ValidateActions(inputs);
        ValidateImage(baseline);
        auto output = CartridgePatches::Compile(inputs, baseline, ImageLimit, [&](uint64_t size) {
            if (size != baseline.size() && !std::has_single_bit(size)) {
                throw std::invalid_argument("Cartridge patches may only preserve size or grow to a power of two");
            }
        });
        ValidateOutputActions(inputs, baseline.size(), output.size());
        return output;
    }

    inline std::string CacheKey(const Packages::Inputs & inputs)
    {
        const auto text = std::string(CompilerVersion) + ":" + NormalizeSha256(inputs.key);
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    inline std::vector<unsigned char> EncodeCache(std::span<const unsigned char> image, const std::string & key)
    {
        ValidateImage(image);
        constexpr std::string_view magic = "KTROM001";
        const auto normalized = NormalizeSha256(key), digest = Sha256Of(image);
        std::vector<unsigned char> bytes(magic.begin(), magic.end());
        bytes.insert(bytes.end(), normalized.begin(), normalized.end());
        bytes.insert(bytes.end(), digest.begin(), digest.end());
        bytes.insert(bytes.end(), image.begin(), image.end());
        return bytes;
    }

    inline std::vector<unsigned char> DecodeCache(
        std::span<const unsigned char> bytes, const std::string & key, const Identity & identity)
    {
        constexpr std::string_view magic = "KTROM001";
        if (identity.size < 0x8000 || identity.size > ImageLimit || bytes.size() < 136 + identity.size
            || bytes.size() > 136 + ImageLimit || !std::equal(magic.begin(), magic.end(), bytes.begin())) {
            throw std::invalid_argument("Invalid cartridge cache header/length");
        }
        const auto image = bytes.subspan(136);
        if (std::string(bytes.begin() + 8, bytes.begin() + 72) != NormalizeSha256(key)
            || std::string(bytes.begin() + 72, bytes.begin() + 136) != Sha256Of(image)) {
            throw std::invalid_argument("Cartridge cache key/checksum mismatch");
        }
        identity.CheckOutput(image);
        return { image.begin(), image.end() };
    }

    struct CachedBuild
    {
        std::vector<unsigned char> image;
        bool hit;
    };

    template<class CleanupError>
    CachedBuild BuildOrLoad(const Packages::Inputs & inputs, std::span<const unsigned char> baseline,
        const Identity & identity, const std::filesystem::path & directory, CleanupError cleanupError)
    {
        ValidateActions(inputs);
        identity.Check(baseline);
        const auto key = CacheKey(inputs);
        const auto path = directory / (key + ".ktrom");
        const bool hit = std::filesystem::exists(path);
        auto bytes = hit ? Packages::ReadBytes(path, ImageLimit + 136) : EncodeCache(Compile(inputs, baseline), key);
        auto image = DecodeCache(bytes, key, identity);
        ValidateOutputActions(inputs, baseline.size(), image.size());
        if (!hit) {
            std::filesystem::create_directories(directory);
            WriteNewFile(path, bytes, cleanupError);
        }
        return { std::move(image), hit };
    }
} // namespace Ketchup::Cartridges
