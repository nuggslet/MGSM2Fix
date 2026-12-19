#pragma once

#include "ketchup_package.h"
#include "ketchup_output.h"

namespace Ketchup::CartridgePatches
{
    struct CachedBuild
    {
        std::vector<unsigned char> image;
        bool hit;
    };

    template<class Build, class Check, class CleanupError>
    CachedBuild BuildOrLoad(size_t baselineSize, const std::filesystem::path & path, std::string_view key,
        std::string_view magic, size_t limit, Build build, Check check, CleanupError cleanupError)
    {
        if (magic.size() != 8 || key.size() != 64 || baselineSize > limit) {
            throw std::invalid_argument("Invalid cartridge cache contract");
        }
        const bool hit = std::filesystem::exists(path);
        std::vector<unsigned char> bytes;
        if (hit) {
            bytes = Packages::ReadBytes(path, limit + 136);
        } else {
            const auto image = build();
            const auto digest = Sha256Of(image);
            bytes.assign(magic.begin(), magic.end());
            bytes.insert(bytes.end(), key.begin(), key.end());
            bytes.insert(bytes.end(), digest.begin(), digest.end());
            bytes.insert(bytes.end(), image.begin(), image.end());
        }
        if (bytes.size() < 136 + baselineSize || bytes.size() > 136 + limit
            || !std::equal(magic.begin(), magic.end(), bytes.begin())
            || std::string_view(reinterpret_cast<const char *>(bytes.data() + 8), 64) != key) {
            throw std::invalid_argument("Invalid cartridge cache header/key/length");
        }
        const auto image = std::span<const unsigned char>(bytes).subspan(136);
        if (std::string(bytes.begin() + 72, bytes.begin() + 136) != Sha256Of(image)) {
            throw std::invalid_argument("Cartridge cache checksum mismatch");
        }
        check(image);
        if (!hit) {
            std::filesystem::create_directories(path.parent_path());
            WriteNewFile(path, bytes, cleanupError);
        }
        return { { image.begin(), image.end() }, hit };
    }

    template<class Build, class Check, class CleanupError>
    CachedBuild BuildOrLoad(std::span<const unsigned char> baseline, const std::filesystem::path & path,
        std::string_view key, std::string_view magic, size_t limit, Build build, Check check, CleanupError cleanupError)
    {
        return BuildOrLoad(baseline.size(), path, key, magic, limit, build, check, cleanupError);
    }

    struct BinaryActions
    {
        std::string_view id;
        std::span<const Packages::BinaryPatch> patches;
    };

    template<class CheckSize>
    std::vector<unsigned char> CompileActions(std::span<const BinaryActions> actions, const Packages::Inputs & inputs,
        std::span<const unsigned char> baseline, size_t limit, CheckSize checkSize, Packages::BinaryBudget & budget)
    {
        std::vector<unsigned char> output(baseline.begin(), baseline.end());
        std::vector<bool> combined(baseline.size());
        for (const auto & package : actions) {
            std::vector<unsigned char> current(baseline.begin(), baseline.end());
            std::vector<bool> touched(baseline.size());
            for (const auto & patch : package.patches) {
                const PatchSource source { current.size(), [&](uint64_t offset, std::span<unsigned char> bytes) {
                                              std::copy_n(current.begin() + static_cast<size_t>(offset), bytes.size(),
                                                  bytes.begin());
                                          } };
                const auto decoded = DecodePatch(patch.format, inputs.assets.at(patch.file), &source, {}, limit);
                auto size = decoded.targetSize.value_or(current.size());
                // IPS has no target size: as with other IPS patchers, writes past the end grow the image.
                if (!decoded.targetSize && (patch.format == PatchFormat::Ips || patch.format == PatchFormat::Ips32)) {
                    for (const auto & write : decoded.writes) {
                        if (write.offset > limit || write.bytes.size() > limit - write.offset) {
                            throw std::invalid_argument("Cartridge patches cannot shrink or exceed the backend image limit");
                        }
                        size = (std::max)(size, write.offset + write.bytes.size());
                    }
                }
                if (size < current.size() || size > limit) {
                    throw std::invalid_argument("Cartridge patches cannot shrink or exceed the backend image limit");
                }
                checkSize(size);
                if (size > baseline.size() && inputs.packages.size() != 1) {
                    throw std::invalid_argument("Cartridge growth currently requires exactly one enabled package");
                }
                budget.Check(decoded, size);
                if (!decoded.rawImage) {
                    throw std::invalid_argument(
                        "Cartridge packages do not accept PPF GI images: " + std::string(package.id));
                }
                if (!decoded.blockCheck.empty()) {
                    constexpr size_t offset = 0x9320;
                    if (offset > current.size() || decoded.blockCheck.size() > current.size() - offset
                        || !std::equal(
                            decoded.blockCheck.begin(), decoded.blockCheck.end(), current.begin() + offset)) {
                        throw std::invalid_argument("Cartridge PPF source block mismatch: " + std::string(package.id));
                    }
                }
                current.resize(static_cast<size_t>(size));
                touched.resize(current.size());
                for (const auto & write : decoded.writes) {
                    ForEachChange(decoded, write, source, [&](uint64_t at, std::span<const unsigned char> bytes) {
                        const auto offset = static_cast<size_t>(at);
                        std::copy(bytes.begin(), bytes.end(), current.begin() + offset);
                        std::fill_n(touched.begin() + offset, bytes.size(), true);
                    });
                }
            }
            output.resize(current.size());
            combined.resize(current.size());
            for (size_t at = 0; at < current.size(); ++at) {
                if (touched[at]) {
                    if (combined[at] && output[at] != current[at]) {
                        throw std::invalid_argument("Conflicting cartridge writes in package " + std::string(package.id)
                            + " near " + std::to_string(at));
                    }
                    output[at] = current[at];
                    combined[at] = true;
                }
            }
        }
        return output;
    }

    template<class CheckSize>
    std::vector<unsigned char> Compile(
        const Packages::Inputs & inputs, std::span<const unsigned char> baseline, size_t limit, CheckSize checkSize)
    {
        std::vector<BinaryActions> actions;
        for (const auto & package : inputs.packages) {
            if (!package.resources.empty() || !package.bundleResources.empty() || !package.files.empty()
                || package.dsText) {
                throw std::invalid_argument("Cartridge packages require binary patch actions: " + package.id);
            }
            actions.push_back({ package.id, package.patches });
        }
        Packages::BinaryBudget budget;
        return CompileActions(actions, inputs, baseline, limit, checkSize, budget);
    }
} // namespace Ketchup::CartridgePatches
