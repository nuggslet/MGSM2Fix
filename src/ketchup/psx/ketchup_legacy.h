#pragma once

#include "ketchup_cache.h"
#include "ketchup_inventory.h"
#include "ketchup_source.h"

namespace Ketchup::Legacy
{
    using Bytes = std::vector<unsigned char>;

    struct Selection
    {
        PatchFormat format;
        std::filesystem::path path;
        std::map<uint64_t, unsigned char> overrides;
        std::string group;
    };

    struct Input
    {
        PatchFormat format;
        Bytes bytes;
        std::string label;
        std::map<uint64_t, unsigned char> overrides;
        std::string group;
    };

    struct Layout
    {
        SourceCatalog iso;
        std::map<std::string, SourceFile> stages;
        std::vector<bool> live;
        std::vector<bool> dummyLive;
        std::vector<Bytes> buildOrders;
        Bytes table;
    };

    std::vector<Input> LoadSelections(const std::vector<Selection> & selected);
    SectorPlan PpfWrites(const Input & input, const PatchSource & source);
    bool UsesPpfBaseline(std::span<const Input> inputs, const std::vector<Packages::Package> & packages,
        const std::string & baselineSha256, std::span<const std::string> unpatched = {});
    PatchSource RawSource(uint32_t geometry, RawSectorReader read);
    Bytes AlignModel(std::span<const unsigned char> model);
    Bytes AlignStage(Bytes stage);
    Layout ReadLayout(uint32_t geometry, const RawSectorReader & read, bool allowDummy = false);
    Packages::Inputs Infer(std::span<Input> patches, uint32_t geometry, const RawSectorReader & read,
        std::span<const unsigned char> baseline, const std::string & key, const Packages::Inputs & packages = {});
    std::string Key(std::span<const Input> inputs, const std::string & source, std::span<const unsigned char> baseline,
        std::string_view packageKey = {}, std::string_view provenance = {});

    template<class CleanupError>
    Packages::CachedBuild BuildOrLoad(std::vector<Input> inputs, uint32_t geometry, const RawSectorReader & read,
        const std::string & sourceSha256, std::span<const unsigned char> baseline, std::span<const unsigned char> block,
        const std::filesystem::path & directory, CleanupError cleanupError, const Packages::Inputs & packages = {},
        std::string_view provenance = {}, bool proveHit = true)
    {
        const auto key = Key(inputs, sourceSha256, baseline, packages.key, provenance);
        const auto path = directory / (key + ".ktlegacy");
        const bool hit = std::filesystem::exists(path);
        auto bytes = hit
            ? Packages::ReadBytes(path)
            : Packages::EncodeCache(Packages::Compile(Infer(inputs, geometry, read, baseline, key, packages), geometry,
                                        read, baseline, block),
                  key);
        auto prepared = Packages::DecodeCache(bytes, key, uint64_t { geometry } * RawSectorSize);
        // See Packages::BuildOrLoad: a checksummed hit was read back when it was written.
        auto proof =
            hit && !proveHit ? SectorPlan {} : Packages::Verify(prepared, geometry, read, baseline, block);
        if (!hit) {
            std::filesystem::create_directories(directory);
            WriteNewFile(path, bytes, cleanupError);
        }
        return { std::move(prepared), std::move(proof), hit };
    }
} // namespace Ketchup::Legacy
