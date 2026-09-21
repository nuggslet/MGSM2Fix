#include "ketchup_arcade_regions.h"

namespace Ketchup::Arcade
{
    std::string Identity(const Title & title)
    {
        std::string text = "Ketchup Rayz regions v1\n" + std::string(title.game) + "\n";
        for (const auto & region : title.regions) {
            text +=
                std::string(region.name) + ":" + std::to_string(region.bytes) + ":" + std::string(region.sha256) + "\n";
        }
        return Sha256Of(std::span(reinterpret_cast<const unsigned char *>(text.data()), text.size()));
    }

    std::set<std::string> Targets(const Packages::Inputs & inputs, const Title & title)
    {
        const auto identity = Identity(title);
        std::set<std::string> targets;
        if (inputs.packages.empty()) {
            throw std::invalid_argument("Rayz requires enabled packages");
        }
        for (const auto & package : inputs.packages) {
            if (package.backend != "arcade-roms" || package.game != title.game || package.sourceSha256 != identity
                || package.baselineSha256 != identity || !package.patches.empty() || !package.resources.empty()
                || !package.files.empty() || package.dsText || package.nativeTrapBanks
                || package.bundleResources.empty()) {
                throw std::invalid_argument("Rayz requires source-pinned fixed region actions for one title");
            }
            for (const auto & edit : package.bundleResources) {
                const auto region = std::find_if(title.regions.begin(), title.regions.end(),
                    [&](const auto & item) { return edit.path == "/" + std::string(item.name); });
                if (region == title.regions.end() || edit.patches.empty()
                    || edit.growth != Packages::BundleGrowth::Fixed) {
                    throw std::invalid_argument("Unsupported Rayz region or growth action");
                }
                targets.insert(edit.path);
            }
        }
        return targets;
    }

    size_t CheckLengths(const Title & title, const Regions & regions)
    {
        if (regions.size() != title.regions.size()) {
            throw std::invalid_argument("Incomplete Rayz region set");
        }
        size_t size = 0;
        for (const auto & region : title.regions) {
            const auto & source = regions.at(std::string(region.name));
            if (source.size() != region.bytes || source.size() > Packages::AssetLimit - size) {
                throw std::invalid_argument("Rayz regions must preserve their verified lengths");
            }
            size += source.size();
        }
        return size;
    }

    Bytes Pack(const Title & title, const Regions & regions)
    {
        Bytes bytes;
        bytes.reserve(CheckLengths(title, regions));
        for (const auto & region : title.regions) {
            const auto & source = regions.at(std::string(region.name));
            bytes.insert(bytes.end(), source.begin(), source.end());
        }
        return bytes;
    }

    Regions Unpack(const Title & title, std::span<const unsigned char> bytes)
    {
        Regions regions;
        for (const auto & region : title.regions) {
            if (region.bytes > bytes.size()) {
                throw std::invalid_argument("Truncated Rayz region cache");
            }
            regions.emplace(region.name, Bytes(bytes.begin(), bytes.begin() + region.bytes));
            bytes = bytes.subspan(region.bytes);
        }
        if (!bytes.empty()) {
            throw std::invalid_argument("Unexpected Rayz region cache tail");
        }
        return regions;
    }

    void CheckSources(const Title & title, const Regions & source)
    {
        CheckLengths(title, source);
        for (const auto & region : title.regions) {
            if (Sha256Of(source.at(std::string(region.name))) != region.sha256) {
                throw std::invalid_argument("Rayz native source mismatch: " + std::string(region.name));
            }
        }
    }

    Bytes Compile(const Packages::Inputs & inputs, const Title & title, const Regions & source)
    {
        Targets(inputs, title);
        CheckSources(title, source);
        Regions output;
        Packages::BinaryBudget budget;
        for (const auto & region : title.regions) {
            std::vector<CartridgePatches::BinaryActions> actions;
            for (const auto & package : inputs.packages) {
                for (const auto & edit : package.bundleResources) {
                    if (edit.path == "/" + std::string(region.name)) {
                        actions.push_back({ package.id, edit.patches });
                    }
                }
            }
            output.emplace(region.name,
                CartridgePatches::CompileActions(
                    actions, inputs, source.at(std::string(region.name)), region.bytes,
                    [&](uint64_t size) {
                        if (size != region.bytes) {
                            throw std::invalid_argument("Rayz region growth/shrink is unsupported");
                        }
                    },
                    budget));
        }
        return Pack(title, output);
    }

    Bytes StoredArchive(const Title & title, const Regions & regions, std::span<const ArchiveMember> members)
    {
        CheckLengths(title, regions);
        std::vector<ArchiveMember> canonical;
        if (members.empty()) {
            canonical.push_back({ "arch", Bytes(title.arch.begin(), title.arch.end()) });
            for (const auto & region : title.regions) {
                canonical.push_back({ std::string(region.name), {} });
            }
            members = canonical;
        }
        if (members.size() > 512) {
            throw std::invalid_argument("Excessive F3 archive entry count");
        }
        size_t payloadSize = 0, overhead = 22;
        std::set<std::string> seen;
        for (const auto & entry : members) {
            if (entry.name.empty() || entry.name.size() > UINT16_MAX) {
                throw std::invalid_argument("Invalid F3 archive member name");
            }
            const auto region = regions.find(entry.name);
            const auto size = region == regions.end() ? entry.bytes.size() : region->second.size();
            if (size > Packages::AssetLimit - payloadSize) {
                throw std::invalid_argument("F3 archive exceeds decoded source budget");
            }
            payloadSize += size;
            overhead += 76 + 2 * entry.name.size();
            if (region != regions.end() && !seen.insert(entry.name).second) {
                throw std::invalid_argument("Duplicate F3 publication region");
            }
        }
        if (seen.size() != regions.size()) {
            throw std::invalid_argument("Incomplete F3 publication region set");
        }
        Bytes output, index;
        output.reserve(payloadSize + overhead);
        const auto word = [](Bytes & out, uint32_t value, size_t count) {
            for (size_t i = 0; i < count; ++i) {
                out.push_back(static_cast<unsigned char>(value >> (8 * i)));
            }
        };
        const auto member = [&](std::string_view name, std::span<const unsigned char> bytes) {
            const auto offset = static_cast<uint32_t>(output.size()), size = static_cast<uint32_t>(bytes.size());
            const auto crc = Crc32(bytes);
            word(output, 0x04034B50, 4);
            word(output, 20, 2);
            word(output, 0, 4);
            word(output, 0, 4);
            word(output, crc, 4);
            word(output, size, 4);
            word(output, size, 4);
            word(output, static_cast<uint32_t>(name.size()), 2);
            word(output, 0, 2);
            output.insert(output.end(), name.begin(), name.end());
            output.insert(output.end(), bytes.begin(), bytes.end());
            word(index, 0x02014B50, 4);
            word(index, 20, 2);
            word(index, 20, 2);
            word(index, 0, 4);
            word(index, 0, 4);
            word(index, crc, 4);
            word(index, size, 4);
            word(index, size, 4);
            word(index, static_cast<uint32_t>(name.size()), 2);
            for (size_t i = 0; i < 4; ++i) {
                word(index, 0, 2);
            }
            word(index, 0, 4);
            word(index, offset, 4);
            index.insert(index.end(), name.begin(), name.end());
        };
        for (const auto & entry : members) {
            const auto region = regions.find(entry.name);
            member(entry.name, region == regions.end() ? entry.bytes : region->second);
        }
        const auto offset = static_cast<uint32_t>(output.size()), size = static_cast<uint32_t>(index.size());
        output.insert(output.end(), index.begin(), index.end());
        word(output, 0x06054B50, 4);
        word(output, 0, 4);
        word(output, static_cast<uint32_t>(members.size()), 2);
        word(output, static_cast<uint32_t>(members.size()), 2);
        word(output, size, 4);
        word(output, offset, 4);
        word(output, 0, 2);
        return output;
    }
} // namespace Ketchup::Arcade
