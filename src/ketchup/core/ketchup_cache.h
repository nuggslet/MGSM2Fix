#pragma once

#include "ketchup_package.h"
#include "ketchup_output.h"
#include "ketchup_recipe.h"
#include "ketchup_ppf_write.h"

namespace Ketchup::Packages
{
    void AppendNumber(std::vector<unsigned char> & bytes, uint64_t value, size_t count);
    std::vector<unsigned char> EncodeCache(const Prepared & prepared, const std::string & key);
    Prepared DecodeCache(std::span<const unsigned char> bytes, const std::string & expectedKey, uint64_t imageBytes);

    struct CachedBuild
    {
        Prepared prepared;
        SectorPlan proof;
        bool hit;
    };

    template<class CleanupError>
    CachedBuild BuildOrLoad(const Inputs & inputs, uint32_t geometry, const RawSectorReader & read,
        std::span<const unsigned char> baseline, std::span<const unsigned char> block,
        const std::filesystem::path & directory, CleanupError cleanupError, bool proveHit = true)
    {
        const auto path = directory / (NormalizeSha256(inputs.key) + ".ktplan");
        const bool hit = std::filesystem::exists(path);
        auto bytes = hit ? ReadBytes(path) : EncodeCache(Compile(inputs, geometry, read, baseline, block), inputs.key);
        auto prepared = DecodeCache(bytes, inputs.key, uint64_t { geometry } * RawSectorSize);
        std::set<std::string> expectedStages;
        for (const auto & package : inputs.packages) {
            for (const auto & edit : package.resources) {
                expectedStages.insert(edit.stage);
            }
        }
        if (prepared.stages.size() != expectedStages.size()
            || std::any_of(expectedStages.begin(), expectedStages.end(),
                [&](const auto & name) { return !prepared.stages.contains(name); })) {
            throw std::invalid_argument("Prepared cache stage table does not match selected package resources");
        }
        std::map<std::string, std::string> expectedFiles;
        for (const auto & package : inputs.packages) {
            for (const auto & file : package.files) {
                expectedFiles.emplace(file.path, file.targetSha256);
            }
        }
        if (prepared.files != expectedFiles) {
            throw std::invalid_argument("Prepared cache ISO file table does not match selected packages");
        }
        // A hit was read back when it was written, under a key covering the compiler, source,
        // baseline and every asset, and its checksum is verified above. Only redo it for a proof.
        auto proof = hit && !proveHit ? SectorPlan {} : Verify(prepared, geometry, read, baseline, block);
        if (!hit) {
            std::filesystem::create_directories(directory);
            WriteNewFile(path, bytes, cleanupError);
        }
        return { std::move(prepared), std::move(proof), hit };
    }
} // namespace Ketchup::Packages
