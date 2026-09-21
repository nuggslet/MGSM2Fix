#pragma once

#include "ketchup_arcade_regions.h"

namespace Ketchup::Darius
{
    inline constexpr std::array OldRegions { Arcade::Region { "main.bin",
                                                 "0eec7341ef29f6c403c8c3b4717b308570458c7dfe965757b86e154f35ea90c1",
                                                 393216, Arcade::Cpu::M68k },
        Arcade::Region { "sub.bin", "595beac58eac99df44ed812445f7f0c9393b0bcbfa85023ea64a5f36b985ce4c", 262144,
            Arcade::Cpu::M68k } };
    inline constexpr std::array NewRegions { Arcade::Region { "main.bin",
                                                 "1c85e552c99a6be006f18b22b8556b496c925a865609ad6fd039ecbf5ed5b62e",
                                                 393216, Arcade::Cpu::M68k },
        Arcade::Region { "sub.bin", "6b6faf5244c56b0b01ee8c10ac188bc16e0d97005f89d208861fbe14adf34567", 262144,
            Arcade::Cpu::M68k } };
    inline constexpr std::array ExtraRegions { Arcade::Region { "main.bin",
                                                   "b998ad6cd2146c73829e4e847c6b21e0e977f0db3ace3a479eb9404719200b96",
                                                   393216, Arcade::Cpu::M68k },
        Arcade::Region { "sub.bin", "f63666d2997596ba03d719b0c33b0ac4a8d24840348d9654202f3ee87d0a87b9", 262144,
            Arcade::Cpu::M68k } };
    inline constexpr std::array Darius2Regions { Arcade::Region {
        "main.bin", "ed4d37ae1a595a63ac72b2eb84573b8ff723c07a64ab98bd8239fd05d04da2da", 524288, Arcade::Cpu::M68k } };
    inline constexpr std::array InvincibleRegions { Arcade::Region {
        "main.bin", "54bb9bd649c15c15e669a28146bddc4f7cb755481e3554b518bda57aa49ef127", 524288, Arcade::Cpu::M68k } };
    inline constexpr std::array Sagaia1Regions { Arcade::Region {
        "main.bin", "e7222d28f8e91a2f48f93757778ddf5fdb6c7370d7d8613db5dbf769f3121f29", 524288, Arcade::Cpu::M68k } };
    inline constexpr std::array Sagaia2Regions { Arcade::Region {
        "main.bin", "87a8da21507c293f7f3976fea950bdf258508a171b29387a66eefbdf2d20ef75", 524288, Arcade::Cpu::M68k } };
    inline constexpr std::array GaidenRegions { Arcade::Region { "cpu.bin",
                                                    "eeb6c8103ddc167a64cb9cb663e5534309dc488ce408699da7a58d294d630c39",
                                                    2097152, Arcade::Cpu::M68020 },
        Arcade::Region {
            "sub.bin", "2e532abde16155499e89f647b5fece503bf583f01691346d1bdc96f0307ae360", 524288, Arcade::Cpu::M68k },
        Arcade::Region { "spr1.bin", "c8fe54ee9ced1bf09a304790fe1c5f010b08950c182136b5691f39631078e67d", 6291456 },
        Arcade::Region { "spr2.bin", "b01da752ea37e33f378044d4aa5d042e0bbcceb7306ede6cde7440d96c2d6045", 6291456 },
        Arcade::Region { "pcm.bin", "4148ca07826fc1236df9b212c01662ac63ceba5f5729bcfcc2d07f652ec2c189", 4194304 } };
    inline constexpr size_t Gaiden = 8;
    inline constexpr std::array Titles { Arcade::Title { "Darius\\ARCADE_OLD", "darius-arcade-old", "darius", OldRegions },
        Arcade::Title { "Darius\\ARCADE_NEW", "darius-arcade-new", "darius", NewRegions },
        Arcade::Title { "Darius\\ARCADE_EX", "darius-arcade-extra", "darius", ExtraRegions },
        Arcade::Title { "Darius2\\ARCADE2V1", "darius-ii-arcade-v1", "darius2", Darius2Regions },
        Arcade::Title { "Darius2\\ARCADE2V2", "darius-ii-arcade-v2", "darius2", Darius2Regions },
        Arcade::Title { "Darius2\\ARCADE2V2INV", "darius-ii-arcade-invincible", "darius2", InvincibleRegions },
        Arcade::Title { "Darius2OverSea\\ARCADE2_UEV1", "sagaia-arcade-v1", "darius2", Sagaia1Regions },
        Arcade::Title { "Darius2OverSea\\ARCADE2_UEV2", "sagaia-arcade-v2", "darius2", Sagaia2Regions },
        Arcade::Title { "DariusGaiden\\F3", "darius-gaiden-arcade", "f3", GaidenRegions } };
    inline constexpr std::array<int, 8> ExtraInfo { 0, 1, 2, 0, 1, 5, 2, 3 };
    inline constexpr std::array<std::array<uintptr_t, 2>, 8> SourceRvas { { { 0x344270, 0x2A3E70 },
        { 0x444270, 0x3E4270 }, { 0x2E4270, 0x3A4270 }, { 0x6D05E0, 0 }, { 0x6D05E0, 0 }, { 0x9909E0, 0 },
        { 0x7D09E0, 0 }, { 0x8909E0, 0 } } };

    inline size_t Route(std::string_view arch, int extraInfo)
    {
        for (size_t i = 0; i < ExtraInfo.size(); ++i) {
            if (Titles[i].arch == arch && ExtraInfo[i] == extraInfo) {
                return i;
            }
        }
        throw std::invalid_argument("Unsupported Darius native architecture/extra_info");
    }

    inline std::array<std::pair<size_t, size_t>, 3> NativeFixups(int extraInfo)
    {
        switch (extraInfo) {
            case 0:
            case 1:
            case 5: return { { { 0x11C0, 2 }, { 0xBA0A, 4 }, { 0xBA64, 4 } } };
            case 2: return { { { 0x11C0, 2 }, { 0xB9DC, 4 }, { 0xBA36, 4 } } };
            case 3: return { { { 0x11C0, 2 }, { 0xB9E0, 4 }, { 0xBA4A, 4 } } };
            default: throw std::invalid_argument("Unsupported Darius II native fixup mode");
        }
    }

    inline Arcade::Bytes SwapWords(std::span<const unsigned char> bytes)
    {
        if (bytes.size() % 2) {
            throw std::invalid_argument("Darius program region must contain complete words");
        }
        Arcade::Bytes result(bytes.size());
        for (size_t i = 0; i < bytes.size(); i += 2) {
            result[i] = bytes[i + 1];
            result[i + 1] = bytes[i];
        }
        return result;
    }

    using Buffers = std::map<std::string, std::span<unsigned char>>;
    inline void Publish(const Arcade::Title & title, int extraInfo, const Arcade::Regions & prepared,
        const std::set<std::string> & targets, const Buffers & buffers)
    {
        Arcade::CheckLengths(title, prepared);
        Arcade::Regions source;
        for (const auto & region : title.regions) {
            source.emplace(region.name, SwapWords(buffers.at(std::string(region.name))));
        }
        Arcade::CheckSources(title, source);
        if (title.arch == "darius2") {
            const auto & original = source.at("main.bin");
            const auto & output = prepared.at("main.bin");
            for (const auto & [offset, length] : NativeFixups(extraInfo)) {
                if (offset > original.size() || length > original.size() - offset
                    || !std::equal(
                        original.begin() + offset, original.begin() + offset + length, output.begin() + offset)) {
                    throw std::invalid_argument("Darius II patch conflicts with a required native boot fixup");
                }
            }
        }
        for (const auto & region : title.regions) {
            if (targets.contains("/" + std::string(region.name))) {
                const auto & bytes = prepared.at(std::string(region.name));
                const auto destination = buffers.at(std::string(region.name));
                for (size_t i = 0; i < bytes.size(); i += 2) {
                    destination[i] = bytes[i + 1];
                    destination[i + 1] = bytes[i];
                }
            }
        }
    }
} // namespace Ketchup::Darius
