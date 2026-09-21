#pragma once

#include "ketchup_cartridge.h"

namespace Ketchup::MegaCD
{
    inline constexpr size_t SectorSize = 2048;
    inline constexpr size_t ArchiveLimit = 160 * 1024 * 1024;

    struct Profile
    {
        std::string_view filename, release, game, sourceSha256, baselineSha256;
        size_t size;
    };

    inline constexpr std::array Profiles {
        Profile { "jp_jp_night_striker_nologo_pad.mcd", "NightStrikerMCD\\NORMAL", "night-striker-megacd-pad",
            "02ddde38b3357b4d124dc48e863fb0f43dab23bfde98cde5bb26935ef312217c",
            "638bcd15a4474a8b38523d13d09cb75a2c38164ec73af1134037822906906c9a", 76188018 },
        Profile { "jp_jp_night_striker_nologo_analog.mcd", "NightStrikerMCD\\ANALOG",
            "night-striker-megacd-analog", "3733667524ce9fa97bba8611a944dc3bb1cccca2feff3fafa9ea1e3e8ef54c27",
            "ac9f400b7f023071356d289beb4e1c506776afbe2e8e9b95e8974db3b0af2767", 76188009 }
    };

    inline const Profile & Identify(std::span<const unsigned char> source, std::string_view filename)
    {
        const auto hash = Sha256Of(source);
        const auto found = std::find_if(Profiles.begin(), Profiles.end(), [&](const auto & profile) {
            return filename == profile.filename && source.size() == profile.size && hash == profile.sourceSha256;
        });
        if (found == Profiles.end()) {
            throw std::invalid_argument("Unsupported Mega-CD source SHA-256: " + hash);
        }
        return *found;
    }

    inline uint32_t Word(std::span<const unsigned char> bytes, size_t at)
    {
        if (at > bytes.size() || bytes.size() - at < 4) {
            throw std::invalid_argument("Truncated Mega-CD word");
        }
        return bytes[at] | (uint32_t { bytes[at + 1] } << 8) | (uint32_t { bytes[at + 2] } << 16)
            | (uint32_t { bytes[at + 3] } << 24);
    }

    inline void Put(std::span<unsigned char> bytes, size_t at, uint32_t value)
    {
        if (at > bytes.size() || bytes.size() - at < 4) {
            throw std::invalid_argument("Truncated Mega-CD output word");
        }
        for (size_t i = 0; i < 4; ++i) {
            bytes[at + i] = static_cast<unsigned char>(value >> (8 * i));
        }
    }

    inline void Crypt(std::span<unsigned char> bytes, uint32_t key, uint32_t nonce)
    {
        if (!key) {
            return;
        }
        uint32_t carry = nonce % 0xFFFFFF4E;
        for (size_t at = 0; at < bytes.size(); at += 4) {
            const uint64_t product = uint64_t { 0xFFFFFF4E } * key + carry;
            carry = static_cast<uint32_t>(product >> 32);
            auto x = static_cast<uint32_t>(product) + carry;
            if (x < carry) {
                ++x;
                ++carry;
            }
            key = 0xFFFFFFFE - x;
            for (size_t i = 0; i < 4 && at + i < bytes.size(); ++i) {
                bytes[at + i] ^= static_cast<unsigned char>(key >> (8 * i));
            }
        }
    }

    struct Layout
    {
        std::array<std::span<const unsigned char>, 5> members;
        std::vector<unsigned char> info, offs;
        std::vector<uint32_t> offsets;
        uint32_t key, sectors, blockSectors, dataBlocks, audioBlocks;
        size_t dataStart;
    };

    inline Layout Parse(std::span<const unsigned char> bytes)
    {
        if (bytes.size() > ArchiveLimit || Word(bytes, 0) || Word(bytes, 4) != 0x4443454D) {
            throw std::invalid_argument("Unsupported Mega-CD container");
        }
        constexpr std::array<std::string_view, 5> names { "arch", "info", "bios", "offs", "audz" };
        Layout result {};
        size_t at = 8;
        for (size_t i = 0; i < names.size(); ++i) {
            if (at > bytes.size() || bytes.size() - at < 8
                || !std::equal(names[i].begin(), names[i].end(), bytes.begin() + at)) {
                throw std::invalid_argument("Invalid Mega-CD member order");
            }
            const size_t size = Word(bytes, at + 4);
            at += 8;
            if (size > bytes.size() - at) {
                throw std::invalid_argument("Truncated Mega-CD member");
            }
            result.members[i] = bytes.subspan(at, size);
            at += size;
        }
        constexpr std::array<unsigned char, 7> arch { 'm', 'e', 'g', 'a', 'c', 'd', 0 };
        if (!std::ranges::equal(result.members[0], arch) || result.members[2].size() != 0x20000 || Word(bytes, at)
            || bytes.size() - at < 5 || result.members[1].size() < 20 || result.members[3].size() < 24) {
            throw std::invalid_argument("Invalid Mega-CD archive geometry");
        }
        result.dataStart = at + 4;
        result.key = Word(result.members[1], result.members[1].size() - 4);
        result.info.assign(result.members[1].begin(), result.members[1].end());
        Crypt(result.info, result.key, static_cast<uint32_t>(result.info.size()));
        result.info.resize(result.info.size() - 4);
        const auto tracks = Word(result.info, 0);
        if (!tracks || tracks > 100 || result.info.size() != 4 + size_t { tracks } * 12) {
            throw std::invalid_argument("Invalid Mega-CD track table");
        }
        uint64_t position = 0;
        for (size_t i = 0; i < tracks; ++i) {
            const size_t base = 4 + i * 12;
            const auto flags = Word(result.info, base);
            const auto size = Word(result.info, base + 8);
            if (flags != (i ? 0x80000000 : 0) || !size || Word(result.info, base + 4) != position) {
                throw std::invalid_argument("Mega-CD requires one leading data track and contiguous audio tracks");
            }
            position += size;
            if (position > UINT32_MAX) {
                throw std::invalid_argument("Mega-CD track length overflow");
            }
        }
        result.sectors = Word(result.info, 12);
        result.offs.assign(result.members[3].begin(), result.members[3].end());
        Crypt(result.offs, result.key, static_cast<uint32_t>(result.offs.size()));
        result.blockSectors = Word(result.offs, 4);
        result.dataBlocks = Word(result.offs, 8);
        result.audioBlocks = Word(result.offs, 12);
        if (Word(result.offs, 0) != result.sectors || result.blockSectors != 128
            || result.dataBlocks != (uint64_t { result.sectors } + 127) / 128 || !result.audioBlocks
            || uint64_t { result.sectors } * SectorSize > 32 * 1024 * 1024
            || uint64_t { 20 } + 4 * (uint64_t { result.dataBlocks } + result.audioBlocks) != result.offs.size()) {
            throw std::invalid_argument("Invalid Mega-CD block table");
        }
        for (size_t i = 0; i <= size_t { result.dataBlocks } + result.audioBlocks; ++i) {
            const auto offset = Word(result.offs, 16 + 4 * i);
            if (offset > bytes.size() || (!i && offset != result.dataStart)
                || (i
                    && (offset < result.offsets.back()
                        || (i <= result.dataBlocks && offset == result.offsets.back())))) {
                throw std::invalid_argument("Invalid Mega-CD stream offset");
            }
            result.offsets.push_back(offset);
        }
        if (result.offsets.back() != bytes.size()) {
            throw std::invalid_argument("Mega-CD stream end mismatch");
        }
        return result;
    }

    template<class Decompress>
    std::vector<unsigned char> Decode(
        std::span<const unsigned char> archive, const Layout & layout, Decompress decompress)
    {
        std::vector<unsigned char> data(size_t { layout.sectors } * SectorSize);
        for (uint32_t i = 0; i < layout.dataBlocks; ++i) {
            const auto encoded = archive.subspan(layout.offsets[i], layout.offsets[i + 1] - layout.offsets[i]);
            std::vector<unsigned char> block(encoded.begin(), encoded.end());
            Crypt(block, layout.key, i | 0x10000);
            const size_t at = size_t { i } * layout.blockSectors * SectorSize;
            const auto output =
                std::span(data).subspan(at, (std::min)(data.size() - at, size_t { layout.blockSectors } * SectorSize));
            if (decompress(block, output) != output.size()) {
                throw std::runtime_error("Mega-CD data block decompression length mismatch");
            }
        }
        return data;
    }

    inline std::vector<unsigned char> StoreFrame(std::span<const unsigned char> data)
    {
        if (data.empty() || data.size() > 128 * SectorSize) {
            throw std::invalid_argument("Unsupported Mega-CD stored frame size");
        }
        std::vector<unsigned char> result { 0x28, 0xB5, 0x2F, 0xFD, 0xA0, 0, 0, 0, 0 };
        Put(result, 5, static_cast<uint32_t>(data.size()));
        // Raw Zstandard blocks avoid another encoder dependency; unchanged frames remain compressed.
        for (size_t at = 0; at < data.size(); at += 0x20000) {
            const auto part = data.subspan(at, (std::min)(size_t { 0x20000 }, data.size() - at));
            const uint32_t header = static_cast<uint32_t>(part.size() << 3) | (at + part.size() == data.size());
            for (size_t i = 0; i < 3; ++i) {
                result.push_back(static_cast<unsigned char>(header >> (8 * i)));
            }
            result.insert(result.end(), part.begin(), part.end());
        }
        return result;
    }

    inline void CheckPreserved(std::span<const unsigned char> source, const Layout & before,
        std::span<const unsigned char> output, const Layout & after)
    {
        if (after.key != before.key || after.sectors < before.sectors || after.sectors > uint64_t { before.sectors } * 2
            || after.audioBlocks != before.audioBlocks || after.info.size() != before.info.size()
            || after.blockSectors != before.blockSectors || !std::ranges::equal(before.members[2], after.members[2])
            || !std::ranges::equal(before.members[4], after.members[4])) {
            throw std::invalid_argument("Mega-CD output changes BIOS, audio, or supported disc geometry");
        }
        for (size_t at = 16; at < before.info.size(); at += 12) {
            if (Word(before.info, at) != Word(after.info, at)
                || Word(before.info, at + 8) != Word(after.info, at + 8)) {
                throw std::invalid_argument("Mega-CD audio track identity/length changed");
            }
        }
        const auto oldStart = before.offsets[before.dataBlocks], newStart = after.offsets[after.dataBlocks];
        for (size_t i = 0; i <= before.audioBlocks; ++i) {
            if (before.offsets[before.dataBlocks + i] - oldStart != after.offsets[after.dataBlocks + i] - newStart) {
                throw std::invalid_argument("Mega-CD audio block lengths changed");
            }
        }
        if (!std::ranges::equal(source.subspan(oldStart), output.subspan(newStart))) {
            throw std::invalid_argument("Mega-CD encoded audio stream changed");
        }
    }

    inline std::vector<unsigned char> Rebuild(std::span<const unsigned char> source, const Layout & layout,
        std::span<const unsigned char> baseline, std::span<const unsigned char> data)
    {
        if (baseline.size() != size_t { layout.sectors } * SectorSize || data.size() < baseline.size()
            || data.size() > baseline.size() * 2 || data.size() % SectorSize) {
            throw std::invalid_argument(
                "Mega-CD data track cannot shrink, exceed doubled capacity, or contain partial sectors");
        }
        const auto sectors = static_cast<uint32_t>(data.size() / SectorSize);
        const auto count = (sectors + 127) / 128;
        auto info = layout.info;
        Put(info, 12, sectors);
        for (size_t at = 20; at < info.size(); at += 12) {
            Put(info, at, Word(info, at) + sectors - layout.sectors);
        }
        info.resize(info.size() + 4);
        Crypt(info, layout.key, static_cast<uint32_t>(info.size()));
        Put(info, info.size() - 4, layout.key);
        std::vector<unsigned char> offs(20 + 4 * (size_t { count } + layout.audioBlocks));
        Put(offs, 0, sectors);
        Put(offs, 4, 128);
        Put(offs, 8, count);
        Put(offs, 12, layout.audioBlocks);
        std::vector<unsigned char> image { 0, 0, 0, 0, 'M', 'E', 'C', 'D' };
        constexpr std::array<std::string_view, 5> names { "arch", "info", "bios", "offs", "audz" };
        size_t offsStart = 0;
        for (size_t i = 0; i < names.size(); ++i) {
            const auto member = i == 1 ? std::span<const unsigned char>(info)
                : i == 3               ? std::span<const unsigned char>(offs)
                                       : layout.members[i];
            image.insert(image.end(), names[i].begin(), names[i].end());
            const auto at = image.size();
            image.resize(at + 4);
            Put(image, at, static_cast<uint32_t>(member.size()));
            if (i == 3) {
                offsStart = image.size();
            }
            image.insert(image.end(), member.begin(), member.end());
        }
        image.resize(image.size() + 4);
        Put(offs, 16, static_cast<uint32_t>(image.size()));
        for (uint32_t i = 0; i < count; ++i) {
            const size_t at = size_t { i } * 128 * SectorSize;
            const auto part = data.subspan(at, (std::min)(size_t { 128 } * SectorSize, data.size() - at));
            if (at < baseline.size() && part.size() <= baseline.size() - at
                && std::ranges::equal(part, baseline.subspan(at, part.size()))
                && (i + 1 < layout.dataBlocks || part.size() == baseline.size() - at)) {
                const auto encoded = source.subspan(layout.offsets[i], layout.offsets[i + 1] - layout.offsets[i]);
                image.insert(image.end(), encoded.begin(), encoded.end());
            } else {
                auto encoded = StoreFrame(part);
                Crypt(encoded, layout.key, i | 0x10000);
                image.insert(image.end(), encoded.begin(), encoded.end());
            }
            Put(offs, 20 + size_t { i } * 4, static_cast<uint32_t>(image.size()));
        }
        const auto audioStart = layout.offsets[layout.dataBlocks];
        const auto newStart = static_cast<uint32_t>(image.size());
        image.insert(image.end(), source.begin() + audioStart, source.end());
        for (size_t i = 1; i <= layout.audioBlocks; ++i) {
            Put(offs, 16 + (size_t { count } + i) * 4, newStart + layout.offsets[layout.dataBlocks + i] - audioStart);
        }
        Crypt(offs, layout.key, static_cast<uint32_t>(offs.size()));
        std::copy(offs.begin(), offs.end(), image.begin() + offsStart);
        CheckPreserved(source, layout, image, Parse(image));
        return image;
    }

    inline void ValidateActions(const Packages::Inputs & inputs)
    {
        for (const auto & package : inputs.packages) {
            if (package.backend != "megacd-disc" || !package.resources.empty() || !package.bundleResources.empty()
                || !package.files.empty() || package.dsText || package.nativeTrapBanks) {
                throw std::invalid_argument("Mega-CD accepts binary patches to the decoded 2048-byte data track");
            }
        }
    }

    inline std::vector<unsigned char> Compile(const Packages::Inputs & inputs, std::span<const unsigned char> baseline)
    {
        ValidateActions(inputs);
        return CartridgePatches::Compile(inputs, baseline, baseline.size() * 2, [&](uint64_t size) {
            if (size % SectorSize) {
                throw std::invalid_argument("Mega-CD patches require complete 2048-byte sectors");
            }
        });
    }

    struct CachedFile
    {
        std::filesystem::path path;
        bool hit;
        size_t size;
        std::string digest;
    };

    template<class Decompress, class CleanupError>
    CachedFile BuildOrLoad(const Packages::Inputs & inputs, std::span<const unsigned char> source,
        const Layout & layout, std::span<const unsigned char> baseline, const Profile & profile,
        const std::filesystem::path & directory, Decompress decompress, CleanupError cleanupError)
    {
        ValidateActions(inputs);
        const auto text = "Ketchup Mega-CD data track v1:" + NormalizeSha256(inputs.key);
        const auto key = Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
        const auto path = directory / key / profile.filename, metadata = directory / (key + ".ktmcd");
        const bool hit = std::filesystem::exists(path);
        if (hit != std::filesystem::exists(metadata)) {
            throw std::invalid_argument("Incomplete Mega-CD cache transaction");
        }
        std::vector<unsigned char> image, header;
        if (hit) {
            header = Packages::ReadBytes(metadata, 136);
            image = Packages::ReadBytes(path, ArchiveLimit);
        } else {
            image = Rebuild(source, layout, baseline, Compile(inputs, baseline));
            header = { 'K', 'T', 'M', 'C', 'D', '0', '0', '1' };
            header.insert(header.end(), key.begin(), key.end());
            const auto digest = Sha256Of(image);
            header.insert(header.end(), digest.begin(), digest.end());
        }
        const auto digest = Sha256Of(image);
        if (header.size() != 136 || std::string(header.begin(), header.begin() + 8) != "KTMCD001"
            || std::string(header.begin() + 8, header.begin() + 72) != key
            || std::string(header.begin() + 72, header.end()) != digest) {
            throw std::invalid_argument("Invalid Mega-CD cache key/checksum");
        }
        const auto output = Parse(image);
        CheckPreserved(source, layout, image, output);
        if (output.sectors > layout.sectors && inputs.packages.size() != 1) {
            throw std::invalid_argument("Mega-CD growth requires exactly one enabled package");
        }
        Decode(image, output, decompress);
        if (!hit) {
            std::filesystem::create_directories(path.parent_path());
            WriteNewFile(path, image, cleanupError);
            WriteNewFile(metadata, header, cleanupError);
        }
        return { path, hit, image.size(), digest };
    }
} // namespace Ketchup::MegaCD
