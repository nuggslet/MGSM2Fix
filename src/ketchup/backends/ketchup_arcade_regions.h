#pragma once

#include "ketchup_cartridge.h"

namespace Ketchup::Arcade
{
    using Bytes = std::vector<unsigned char>;
    using Regions = std::map<std::string, Bytes>;
    struct ArchiveMember
    {
        std::string name;
        Bytes bytes;
    };
    enum class Cpu
    {
        M68020,
        M68k,
        R3000,
        Count
    };
    inline constexpr size_t CpuCount = static_cast<size_t>(Cpu::Count);
    // Preserve the initial region contract's identifiers for existing packages/caches.
    inline constexpr std::string_view CompilerVersion = "Ketchup Rayz fixed regions v1 generic CPUs";

    struct Region
    {
        std::string_view name, sha256;
        size_t bytes;
        Cpu cpu = Cpu::Count;
    };

    struct Title
    {
        std::string_view directory, game, arch;
        std::span<const Region> regions;
    };

    std::string Identity(const Title & title);
    std::set<std::string> Targets(const Packages::Inputs & inputs, const Title & title);
    size_t CheckLengths(const Title & title, const Regions & regions);
    Bytes Pack(const Title & title, const Regions & regions);
    Regions Unpack(const Title & title, std::span<const unsigned char> bytes);
    void CheckSources(const Title & title, const Regions & source);
    Bytes Compile(const Packages::Inputs & inputs, const Title & title, const Regions & source);
    Bytes StoredArchive(const Title & title, const Regions & regions, std::span<const ArchiveMember> members = {});

    struct Prepared
    {
        Regions regions;
        std::array<bool, CpuCount> generic {};
        bool hit;
    };

    template<class CleanupError, class Policy = std::nullptr_t>
    Prepared BuildOrLoad(const Packages::Inputs & inputs, const Title & title, const Regions & source,
        const std::filesystem::path & directory, CleanupError cleanupError, Policy policy = nullptr)
    {
        const auto targets = Targets(inputs, title);
        CheckSources(title, source);
        const auto size = CheckLengths(title, source);
        const auto text = std::string(CompilerVersion) + ":" + Identity(title) + ":" + NormalizeSha256(inputs.key);
        const auto key = Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
        Regions output;
        const auto validate = [&](std::span<const unsigned char> bytes) {
            output = Unpack(title, bytes);
            for (const auto & region : title.regions) {
                if (!targets.contains("/" + std::string(region.name))
                    && output.at(std::string(region.name)) != source.at(std::string(region.name))) {
                    throw std::invalid_argument("Rayz cache changed an unselected region");
                }
            }
            if constexpr (!std::is_same_v<Policy, std::nullptr_t>) {
                policy(std::as_const(output));
            }
        };
        auto build = CartridgePatches::BuildOrLoad(
            size, directory / (key + ".ktarc"), key, "KTRAY001", size, [&] { return Compile(inputs, title, source); },
            validate, cleanupError);
        Prepared prepared { std::move(output), {}, build.hit };
        for (const auto & region : title.regions) {
            if (region.cpu != Cpu::Count
                && prepared.regions.at(std::string(region.name)) != source.at(std::string(region.name))) {
                prepared.generic[static_cast<size_t>(region.cpu)] = true;
            }
        }
        return prepared;
    }
} // namespace Ketchup::Arcade
