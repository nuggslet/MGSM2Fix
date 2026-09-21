#pragma once

#include "ketchup_cartridge.h"
#include "ketchup_cache.h"
#include "ketchup_disc_view.h"
#include "ketchup_arcade_regions.h"

namespace Ketchup::GDarius
{
    inline constexpr std::array ArcadeRegions { Arcade::Region { "ram.le32.bin",
                                                    "85cf9c3694c1bbe027e2c5754ff32f6c746a489a2b5dff7c0b35da543a0a06bd",
                                                    4194304, Arcade::Cpu::R3000 },
        Arcade::Region { "rom.le32.bin", "5aad116231d72394ed943ce5c602eeec97e4296bc0ba868fd604cfc4e7e8c6c4", 16777216,
            Arcade::Cpu::R3000 } };
    inline constexpr std::array ArcadeV2Regions {
        Arcade::Region { "ram.le32.bin", "b04295416f036eaff9909db385738f312aaa6c90360ac92a74c258b1687f4583", 4194304,
            Arcade::Cpu::R3000 },
        Arcade::Region { "rom.le32.bin", "83138ff38e414cf9723bc55f3f7912ce74b64f480c6e1e5f5d88e6e1051349f4", 16777216,
            Arcade::Cpu::R3000 }
    };
    inline constexpr std::array ArcadeTitles { Arcade::Title { "GDarius\\ARCADE", "g-darius-arcade", "fx", ArcadeRegions },
        Arcade::Title { "GDarius\\ARCADEV2", "g-darius-arcade-v2", "fx", ArcadeV2Regions },
        Arcade::Title { "GDarius\\EXHIBITION", "g-darius-arcade-exhibition", "fx", ArcadeRegions } };
    inline constexpr std::array<std::string_view, 2> ArcadeArchiveHashes {
        "1c2bd87b97b762c70e612a7fe8a79dd06d08b75b6b5aa8b60059be6a77da1f81",
        "fd739336df70af3d6cb4056a9bc7763141b2b3c43db33f494b3ae336f6a99745"
    };

    inline size_t ArcadeRoute(std::string_view sourceHash, int extraInfo)
    {
        if (extraInfo < 0 || extraInfo > 2) {
            throw std::invalid_argument("Unsupported G-Darius arcade extra_info");
        }
        const auto source = std::find(ArcadeArchiveHashes.begin(), ArcadeArchiveHashes.end(), sourceHash);
        if (source == ArcadeArchiveHashes.end()) {
            throw std::invalid_argument("Unsupported G-Darius arcade archive SHA-256");
        }
        const auto index = static_cast<size_t>(source - ArcadeArchiveHashes.begin());
        if (extraInfo != 2) {
            return index;
        }
        if (index != 0) {
            throw std::invalid_argument("Exhibition requires the original arcade source");
        }
        return 2;
    }

    inline constexpr size_t RamSize = 2 * 1024 * 1024;
    inline constexpr uint32_t DiscSectors = 303682;
    inline constexpr std::string_view RamHash = "bef40eaff191191aaf08a18c31e16b2583eaa8fad16051ff814ab5b39621a672";
    inline constexpr std::string_view DiscHash = "082a249d4b789d098057bdeaf0f1eaa9360ee0895410ecb84346e72f86f7a608";
    inline constexpr std::string_view CompilerVersion = "Ketchup G-Darius consumer PSX v1";
    inline constexpr const char *Boot = "/SLPS_013.48;1";

    inline void IdentifyRam(std::span<const unsigned char> bytes)
    {
        if (bytes.size() != RamSize || Sha256Of(bytes) != RamHash) {
            throw std::invalid_argument("Unsupported G-Darius consumer boot-RAM source");
        }
    }

    inline void CheckActions(const Packages::Inputs & inputs)
    {
        for (const auto & package : inputs.packages) {
            if (package.patches.empty() || !package.resources.empty() || !package.bundleResources.empty()
                || !package.files.empty() || package.dsText || package.nativeTrapBanks) {
                throw std::invalid_argument(
                    "G-Darius requires binary patches, not resource/file/trap actions: " + package.id);
            }
        }
    }

    inline std::string CacheKey(const Packages::Inputs & inputs, std::string_view surface)
    {
        const auto text = std::string(CompilerVersion) + ";" + std::string(surface) + ";" + NormalizeSha256(inputs.key);
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    inline void CheckRamSize(uint64_t size)
    {
        if (size != RamSize) {
            throw std::invalid_argument("G-Darius boot RAM must remain exactly 2 MiB");
        }
    }

    template<class CleanupError>
    CartridgePatches::CachedBuild BuildRam(const Packages::Inputs & inputs, std::span<const unsigned char> source,
        const std::filesystem::path & directory, CleanupError cleanupError)
    {
        CheckActions(inputs);
        CheckRamSize(source.size());
        const auto key = CacheKey(inputs, "ram");
        return CartridgePatches::BuildOrLoad(
            source, directory / (key + ".ktram"), key, "KTGDR001", RamSize,
            [&] { return CartridgePatches::Compile(inputs, source, RamSize, CheckRamSize); },
            [](auto bytes) { CheckRamSize(bytes.size()); }, cleanupError);
    }

    inline RawSector ReadRaw(const PatchSource & source, uint32_t sector)
    {
        RawSector raw;
        source.Read(uint64_t { sector } * RawSectorSize, raw);
        return raw;
    }

    inline void CheckDisc(const PatchSource & source, uint64_t size, const RawSectorReader & read)
    {
        if (!source.size || source.size % RawSectorSize || size != source.size || source.size > DeltaImageLimit) {
            throw std::invalid_argument("G-Darius disc patches must retain the original complete raw track");
        }
        const auto geometry = static_cast<uint32_t>(source.size / RawSectorSize);
        const auto original =
            StageSource::ReadIso(geometry, [&](uint32_t sector) { return ReadRaw(source, sector); }, false);
        const auto target = StageSource::ReadIso(geometry, read, false);
        for (const auto & [path, file] : target.files) {
            const auto end = uint64_t { file.first } + (uint64_t { file.size } + PayloadSize - 1) / PayloadSize;
            if (end <= geometry) {
                continue;
            }
            const auto old = original.files.find(path);
            // The native rip omits DUMMY.WAV but retains its original ISO record.
            if (old == original.files.end() || old->second.first != file.first || old->second.size != file.size) {
                throw std::invalid_argument("G-Darius patches cannot publish new out-of-track ISO allocations");
            }
        }
        // The washed executable header is stripped; native boot uses a separate RAM snapshot.
        for (const auto *path : { Boot, "/SYSTEM.CNF;1" }) {
            const auto old = original.files.find(path), next = target.files.find(path);
            if (old == original.files.end() || next == target.files.end() || old->second.first != next->second.first
                || old->second.size != next->second.size) {
                throw std::invalid_argument("G-Darius disc patches cannot move/resize the boot files");
            }
            for (uint64_t at = 0; at < old->second.size; at += PayloadSize) {
                const auto sector = old->second.first + static_cast<uint32_t>(at / PayloadSize);
                const auto before = ReadRaw(source, sector), after = read(sector);
                const auto count = static_cast<size_t>((std::min)(uint64_t { PayloadSize }, old->second.size - at));
                if (!std::equal(before.begin() + PayloadOffset, before.begin() + PayloadOffset + count,
                        after.begin() + PayloadOffset)) {
                    throw std::invalid_argument("G-Darius boot-file edits require the separate boot-RAM target");
                }
            }
        }
    }

    struct Disc
    {
        SectorPlan plan;
        std::optional<DiscView> view;
        DiscView::Buffers storage;
        size_t extents = 0, literals = 0;
        bool hit = false;

        unsigned char *Read(size_t slot, uint32_t sector, std::span<const unsigned char, RawSectorSize> native)
        {
            if (slot >= storage.bytes.size()) {
                throw std::out_of_range("Invalid G-Darius native sector slot");
            }
            if (view) {
                return view->Read(slot, sector, native, plan, storage);
            }
            auto & bytes = storage.bytes[slot];
            std::copy(native.begin(), native.end(), bytes.begin());
            plan.Apply(sector, bytes);
            return bytes.data();
        }
    };

    template<class CleanupError>
    Disc BuildDisc(const Packages::Inputs & inputs, PatchSource source, const std::filesystem::path & directory,
        CleanupError cleanupError)
    {
        CheckActions(inputs);
        const bool whole = std::any_of(inputs.packages.begin(), inputs.packages.end(), [](const auto & package) {
            return std::any_of(package.patches.begin(), package.patches.end(),
                [](const auto & patch) { return patch.format == PatchFormat::Xdelta; });
        });
        if (whole && (inputs.packages.size() != 1 || inputs.packages.front().patches.size() != 1)) {
            throw std::invalid_argument("G-Darius whole-track xdelta requires one package with one patch");
        }
        const auto key = CacheKey(inputs, "disc");
        const auto path = directory / (key + (whole ? ".ktcopy" : ".ktplan"));
        Disc result;
        result.hit = std::filesystem::exists(path);
        std::vector<unsigned char> bytes;
        if (whole) {
            auto copy = result.hit
                ? CopyImage::Decode(Packages::ReadBytes(path), key, source.size)
                : DecodeDiscXdelta(inputs.assets.at(inputs.packages.front().patches.front().file), source);
            CheckDisc(source, copy.Size(), [&](uint32_t sector) {
                RawSector raw;
                copy.Read(source, uint64_t { sector } * RawSectorSize, raw);
                return raw;
            });
            result.extents = copy.ExtentCount();
            result.literals = copy.LiteralBytes();
            if (!result.hit) {
                bytes = copy.Encode(key);
            }
            result.view.emplace(std::move(copy), std::move(source));
        } else {
            if (result.hit) {
                bytes = Packages::ReadBytes(path);
            } else {
                std::array<unsigned char, 1024> block;
                source.Read(0x9320, block);
                bytes =
                    Packages::EncodeCache({ Packages::BinaryWrites(inputs, source.size, block, &source), {}, {} }, key);
            }
            auto decoded = Packages::DecodeCache(bytes, key, source.size);
            if (!decoded.stages.empty() || !decoded.files.empty()) {
                throw std::invalid_argument("Unexpected G-Darius cache resource tables");
            }
            result.plan = std::move(decoded.plan);
            CheckDisc(source, source.size, [&](uint32_t sector) {
                auto raw = ReadRaw(source, sector);
                result.plan.Apply(sector, raw);
                return raw;
            });
        }
        if (!result.hit) {
            std::filesystem::create_directories(directory);
            WriteNewFile(path, bytes, cleanupError);
        }
        return result;
    }
} // namespace Ketchup::GDarius
